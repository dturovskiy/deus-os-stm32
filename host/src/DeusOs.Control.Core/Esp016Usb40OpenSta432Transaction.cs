using System.Buffers.Binary;
using System.Security.Cryptography;
using System.Threading;

namespace DeusOs.Control.Core;

/// <summary>
/// Source-only, offline-constructible HOST sequencer for an ALREADY
/// board-local-authorized STM32 USB40 maintenance session.
/// This cannot start ROM, select ESP GPIO0/EN, sign a firmware or open USB.
/// It requires independently verified signed STM32 firmware and physical
/// owner/electrical/rollback attestations from a privileged caller.
/// The USB40 frame tag is NOT a credential. No generic 0x05 bridge reuse.
/// </summary>
public sealed class Esp016Usb40OpenSta432Transaction
{
    private const int FullImageBytes = Esp8266AppOnlyFlashGate.OpenStaImageBytes;
    private const int BlockSize = Esp8266AppOnlyFlashGate.WriteBlockBytes;
    private const int BlockCount = Esp8266AppOnlyFlashGate.OpenStaBlockCount;
    private const int StubTextBytes = Esp8266PinnedStubUploadGate.TextBytes;
    private const int StubDataBytes = Esp8266PinnedStubUploadGate.DataBytes;
    private const int StubBlock = Esp8266PinnedStubUploadGate.BlockBytes;

    private readonly Esp016Usb40Client _channel;
    private readonly byte[] _text;
    private readonly byte[] _data;
    private readonly byte[] _image;
    private readonly int _maxPolls;
    private readonly int _pollDelayMs;
    private int _started;
    private bool _faulted;
    private bool _completed;
    public bool Started => Volatile.Read(ref _started) != 0;
    public bool Faulted => _faulted;
    public bool Completed => _completed;

    public Esp016Usb40OpenSta432Transaction(Esp016Usb40Client channel,
        ReadOnlySpan<byte> exactStubText,
        ReadOnlySpan<byte> exactStubData,
        ReadOnlySpan<byte> exactOpenSta432,
        int maxPolls = 400, int pollDelayMs = 15)
    {
        _channel = channel ?? throw new ArgumentNullException(nameof(channel));
        if (maxPolls is < 1 or > 1000 || pollDelayMs is < 0 or > 100)
            throw new ArgumentOutOfRangeException(nameof(maxPolls));
        if (exactStubText.Length != StubTextBytes ||
            exactStubData.Length != StubDataBytes ||
            !CryptographicOperations.FixedTimeEquals(
                SHA256.HashData(exactStubText),
                Convert.FromHexString(Esp8266PinnedStubUploadGate.TextSha256)) ||
            !CryptographicOperations.FixedTimeEquals(
                SHA256.HashData(exactStubData),
                Convert.FromHexString(Esp8266PinnedStubUploadGate.DataSha256)))
            throw new InvalidOperationException(
                "exact pinned stock ESP8266 RAM stub text/data required");
        // Reuse the verified exact app SHA/header/range gate, NOT an
        // untrusted device-provided digest or a runtime profile selector.
        using (var checkedGate = new Esp8266AppOnlyFlashGate(
            exactOpenSta432, openStaImage: true))
        {
            if (checkedGate.ExpectedBlockCount != BlockCount)
                throw new InvalidOperationException(
                    "OPEN_STA432 fixed block count drift");
        }
        _text = exactStubText.ToArray();
        _data = exactStubData.ToArray();
        _image = exactOpenSta432.ToArray();
        _maxPolls = maxPolls;
        _pollDelayMs = pollDelayMs;
    }

    private static byte[] U32(uint first, uint second,
        uint third, uint fourth)
    {
        var p = new byte[16];
        BinaryPrimitives.WriteUInt32LittleEndian(p.AsSpan(0, 4), first);
        BinaryPrimitives.WriteUInt32LittleEndian(p.AsSpan(4, 4), second);
        BinaryPrimitives.WriteUInt32LittleEndian(p.AsSpan(8, 4), third);
        BinaryPrimitives.WriteUInt32LittleEndian(p.AsSpan(12, 4), fourth);
        return p;
    }

    private static byte[] RomCommand(byte opcode, byte[] payload,
        uint checksum = 0)
    {
        if (payload.Length > 16 + StubBlock)
            throw new InvalidOperationException("out-of-range ROM or Flash command");
        var packet = new byte[8 + payload.Length];
        packet[1] = opcode;
        BinaryPrimitives.WriteUInt16LittleEndian(packet.AsSpan(2, 2),
            checked((ushort)payload.Length));
        BinaryPrimitives.WriteUInt32LittleEndian(packet.AsSpan(4, 4),
            checksum);
        payload.CopyTo(packet.AsSpan(8));
        return EspRomSlip.Encode(packet);
    }

    private static uint XorBytes(ReadOnlySpan<byte> bytes)
    {
        uint xor = 0xEFu;
        foreach (byte b in bytes) xor ^= b;
        return xor;
    }

    /// <summary>
    /// Pure exact ROM MEM plan; does NOT infer ACK or modify session.
    /// Steps: text begin, three text data, data begin, data data,
    /// RAM execution (only after STM32's own full SHA256 verification).
    /// </summary>
    internal byte[] BuildMemCommand(int step)
    {
        if (step == 0)
            return RomCommand(0x05, U32(
                StubTextBytes, 3u, StubBlock,
                Esp8266PinnedStubUploadGate.TextAddress));
        if (step == 4)
            return RomCommand(0x05, U32(
                StubDataBytes, 1u, StubBlock,
                Esp8266PinnedStubUploadGate.DataAddress));
        if (step == 6)
            return RomCommand(0x06, U32(0u,
                Esp8266PinnedStubUploadGate.Entry, 0u, 0u)[..8]);
        if (step is not (1 or 2 or 3 or 5))
            throw new ArgumentOutOfRangeException(nameof(step));
        var segment = step == 5 ? _data : _text;
        int index = step == 5 ? 0 : step - 1;
        int start = index * StubBlock;
        int length = Math.Min(StubBlock, segment.Length - start);
        if (length <= 0) throw new InvalidOperationException(
            "MEM block beyond trusted stock stub");
        var payload = new byte[16 + length];
        BinaryPrimitives.WriteUInt32LittleEndian(payload.AsSpan(0, 4),
            checked((uint)length));
        BinaryPrimitives.WriteUInt32LittleEndian(payload.AsSpan(4, 4),
            checked((uint)index));
        segment.AsSpan(start, length).CopyTo(payload.AsSpan(16));
        return RomCommand(0x07, payload, XorBytes(payload.AsSpan(16)));
    }

    private byte[] BuildFlashCommand(int phase, int block = 0)
    {
        if (phase == 0)
            return RomCommand(0x02, U32(
                FullImageBytes, BlockCount, BlockSize,
                Esp8266AppOnlyFlashGate.AppOffset));
        if (phase == 2)
            return RomCommand(0x04, [1, 0, 0, 0]);
        if (phase == 3)
            return RomCommand(0x13, U32(
                Esp8266AppOnlyFlashGate.AppOffset, FullImageBytes,
                0, 0));
        if (phase != 1 || block < 0 || block >= BlockCount)
            throw new ArgumentOutOfRangeException(nameof(phase));
        var payload = new byte[16 + BlockSize];
        BinaryPrimitives.WriteUInt32LittleEndian(payload.AsSpan(0, 4),
            BlockSize);
        BinaryPrimitives.WriteUInt32LittleEndian(payload.AsSpan(4, 4),
            checked((uint)block));
        int start = block * BlockSize;
        int count = Math.Min(BlockSize, _image.Length - start);
        _image.AsSpan(start, count).CopyTo(payload.AsSpan(16));
        if (count < BlockSize)
            payload.AsSpan(16 + count).Fill(0xFF);
        return RomCommand(0x03, payload, XorBytes(payload.AsSpan(16)));
    }

    private static void Need(Esp016Usb40Reply reply,
        Esp016Usb40Operation op, int phase, int status, int flags = 1)
    {
        if (reply.Operation != op || reply.SessionPhase != phase ||
            reply.Status != status || reply.Flags != flags)
            throw new InvalidOperationException(
                $"STM32 USB40 phase or ACK disagreement at {op}: phase={reply.SessionPhase}, status={reply.Status}, flags={reply.Flags}");
    }

    private async Task<Esp016Usb40Reply> Call(
        Esp016Usb40Operation op, ReadOnlyMemory<byte> data,
        CancellationToken ct) =>
        await _channel.RequestOnceAsync(op, data, ct);

    /// <summary>
    /// Poll only STATUS with finite budget. These packets do NOT retransmit
    /// RAM or Flash bytes and cannot change GPIO. No same-session ROM retry.
    /// </summary>
    private async Task WaitPhase(byte expected, CancellationToken ct)
    {
        for (int i = 0; i < _maxPolls; ++i)
        {
            var reply = await Call(Esp016Usb40Operation.Status,
                ReadOnlyMemory<byte>.Empty, ct);
            if (reply.Status != 0 || reply.SessionPhase == 9)
                throw new InvalidOperationException("STM32 session FAULT");
            if (reply.SessionPhase == expected)
            {
                if (reply.Flags != (expected == 8 ? 2 : 1))
                    throw new InvalidOperationException(
                        "STM32 session flag mismatch");
                return;
            }
            bool allowedPending = (expected, reply.SessionPhase) switch
            {
                (2, 1 or 4) => true, // ROM SYNC or awaited MEM ACK
                (5, 4) => true,      // MEM_END/OHAI pending
                (6, 7) => true,      // awaited stub FLASH reply
                (8, 7) => true,      // on-chip MD5 pending
                _ => false
            };
            if (!allowedPending)
                throw new InvalidOperationException(
                    "STM32 session phase not an allowed predecessor");
            if (_pollDelayMs > 0)
                await Task.Delay(_pollDelayMs, ct);
        }
        throw new InvalidOperationException(
            "STM32 phase did not advance within bounded status window");
    }

    private async Task Stream(Esp016Usb40Operation op,
        ReadOnlyMemory<byte> bytes, byte beforePhase,
        byte afterPhase, CancellationToken ct)
    {
        if (bytes.IsEmpty)
            throw new InvalidOperationException("zero stream prohibited");
        int off = 0;
        while (off < bytes.Length)
        {
            int n = Math.Min(Esp016Usb40Wire.PayloadMax,
                bytes.Length - off);
            off += n;
            var reply = await Call(op, bytes.Slice(off - n, n), ct);
            bool final = off == bytes.Length;
            Need(reply, op, final ? afterPhase : beforePhase,
                final ? 0 : 1);
        }
    }

    /// <summary>
    /// Full OPEN_STA432 only. A CREDENTIAL-FREE Host frame cannot
    /// authorize ROM: the independently admitted STM32 has already
    /// sent immutable SYNC and verified ROM responses. NO USB OPEN.
    /// Returns only if STM32's app gate reached DONE after on-chip MD5,
    /// not on any FLASH_DATA ACK. No automatic ESP reset or RF join.
    /// </summary>
    public async Task<string> ExecuteOnceAsync(
        CancellationToken cancellationToken = default)
    {
        if (_faulted || _completed ||
            Interlocked.CompareExchange(ref _started, 1, 0) != 0)
            throw new InvalidOperationException(
                "one-shot or concurrent ESP maintenance transaction forbidden");
        try
        {
            await WaitPhase(2, cancellationToken); // STM32 8x ROM SYNC
            for (int step = 0; step < 7; ++step)
            {
                var begin = await Call(Esp016Usb40Operation.MemBegin,
                    ReadOnlyMemory<byte>.Empty, cancellationToken);
                Need(begin, Esp016Usb40Operation.MemBegin, 3, 0);
                await Stream(Esp016Usb40Operation.MemData,
                    BuildMemCommand(step), 3, 4, cancellationToken);
                await WaitPhase((byte)(step == 6 ? 5 : 2),
                    cancellationToken);
            }
            // Full image SHA preflight BEFORE FLASH_BEGIN/erase.
            await Stream(Esp016Usb40Operation.AppPreflight,
                _image, 5, 6, cancellationToken);
            await Stream(Esp016Usb40Operation.FlashData,
                BuildFlashCommand(0), 6, 7, cancellationToken);
            await WaitPhase(6, cancellationToken);
            for (int block = 0; block < BlockCount; ++block)
            {
                await Stream(Esp016Usb40Operation.FlashData,
                    BuildFlashCommand(1, block), 6, 7, cancellationToken);
                await WaitPhase(6, cancellationToken);
            }
            await Stream(Esp016Usb40Operation.FlashData,
                BuildFlashCommand(2), 6, 7, cancellationToken);
            await WaitPhase(6, cancellationToken);
            await Stream(Esp016Usb40Operation.FlashData,
                BuildFlashCommand(3), 6, 7, cancellationToken);
            await WaitPhase(8, cancellationToken);
            _completed = true;
            return "STM32_REPORTED_APP_ONLY_ON_CHIP_MD5_ACCEPTED_NO_RESET";
        }
        catch
        {
            _faulted = true; // hardware state uncertain: never replay
            throw;
        }
    }
}
