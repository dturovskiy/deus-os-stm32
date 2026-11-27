using System.Buffers.Binary;
using System.Security.Cryptography;

namespace DeusOs.Control.Core;

/// <summary>
/// PURE OFFLINE ESP8266 app-only SPI Flash command gate.
/// Builds exact, source-pinned, ordered ROM/stub command bytes but NEVER
/// opens USB, enters ESP ROM, asserts EN/GPIO0, erases, or sends UART.
/// Physical use requires a separately qualified STM32-owned bridge,
/// SHA-audited RAM stub, electrical checks and a fresh owner action.
/// No retry/resume after any ambiguous response. Only one app at 0x10000.
/// </summary>
public sealed class Esp8266AppOnlyFlashGate : IDisposable
{
    public const uint AppOffset = 0x10000;
    public const uint ChipBytes = 0x100000;
    public const int ImageBytes = 436448;
    public const int WriteBlockBytes = 1024;
    public const int UsbPayloadBytes = 40;
    public const int UartRxCapacity = 256;
    public const int BlockCount = (ImageBytes + WriteBlockBytes - 1) / WriteBlockBytes;
    public const string ImageSha256 =
        "541fb4f3a102685611e839a21f689098392c74542edc53b88c4128eb2fe82070";
    // Independently built source-locked ESP01-016 OPEN-AP STA prototype.
    // This is NOT a physical installation permit. Allow only when caller
    // explicitly selects this exact new image profile, never by size alone.
    public const int OpenStaImageBytes = 441360;
    public const int OpenStaBlockCount =
        (OpenStaImageBytes + WriteBlockBytes - 1) / WriteBlockBytes;
    public const string OpenStaImageSha256 =
        "7b5eed0eebbb05aa35e0ecce35589def7f2f4fdf222565961fbef13971c250af";

    private enum Phase
    {
        BeginReady, BeginReply, BlockReady, BlockReply,
        EndReady, EndReply, Md5Ready, Md5Reply, Complete, Fault
    }

    private readonly byte[] _image;
    private readonly byte[] _localMd5;
    private readonly int _expectedBytes;
    private readonly int _expectedBlocks;
    public int ExpectedBlockCount => _expectedBlocks;
    private Phase _phase = Phase.BeginReady;
    private int _nextBlock;
    private byte _waitingOpcode;
    private bool _disposed;

    public int AcceptedBlocks => _nextBlock; // ACKed, NOT durable Flash proof.
    public bool Completed => _phase == Phase.Complete;
    public bool Faulted => _phase == Phase.Fault;
    public string RecoveryDisposition =>
        _phase == Phase.Complete ? "APP_ONLY_DIGEST_ACCEPTED" :
        _phase == Phase.BeginReady ? "NO_ESP_COMMAND_SENT" :
        "HOLD_ESP_ROM_NO_AUTOMATIC_REBOOT_OR_RETRY";

    public Esp8266AppOnlyFlashGate(ReadOnlySpan<byte> image,
                                    bool openStaImage = false)
    {
        int bytes = openStaImage ? OpenStaImageBytes : ImageBytes;
        int blocks = openStaImage ? OpenStaBlockCount : BlockCount;
        string pinnedSha = openStaImage ? OpenStaImageSha256 : ImageSha256;
        byte entryLow = openStaImage ? (byte)0xE8 : (byte)0xCC;
        if (image.Length != bytes ||
            !SHA256.HashData(image).AsSpan().SequenceEqual(
                Convert.FromHexString(pinnedSha)) ||
            AppOffset + (uint)bytes > ChipBytes ||
            blocks > ushort.MaxValue)
            throw new InvalidOperationException("ESP app bytes, SHA or bounded range mismatch");
        // Explicit entry address pin is required, not just a valid 0xE9
        // image header. GPIO/Flash boot segments remain original stock.
        if (image[0] != 0xE9 || image[1] != 5 ||
            image[2] != 2 || image[4] != entryLow ||
            image[5] != 0x19 || image[6] != 0x21 ||
            image[7] != 0x40)
            throw new InvalidOperationException("ESP image magic/segments/DIO/entry drift");
        _expectedBytes=bytes;
        _expectedBlocks=blocks;
        _image=image.ToArray();
        _localMd5=MD5.HashData(_image);
    }

    private InvalidOperationException Poison(string description)
    {
        _phase = Phase.Fault;
        return new InvalidOperationException(
            "ESP app-only irreversible/uncertain step: " +
            description + "; HOLD ROM, no automatic retry/reboot");
    }

    private void Require(Phase required)
    {
        if (_disposed || _phase != required)
            throw Poison("command out of phase or attempted replay");
    }

    private static byte[] MakeCommand(byte opcode, byte[] payload, uint checksum = 0)
    {
        if (payload.Length > 16 + WriteBlockBytes)
            throw new ArgumentOutOfRangeException(nameof(payload));
        var packet = new byte[8 + payload.Length];
        packet[1] = opcode; // ESP8266 0x00 host request marker.
        BinaryPrimitives.WriteUInt16LittleEndian(packet.AsSpan(2, 2),
            checked((ushort)payload.Length));
        BinaryPrimitives.WriteUInt32LittleEndian(packet.AsSpan(4, 4), checksum);
        payload.CopyTo(packet, 8);
        return EspRomSlip.Encode(packet);
    }

    private static byte[] U32x4(uint a, uint b, uint c, uint d)
    {
        var data = new byte[16];
        BinaryPrimitives.WriteUInt32LittleEndian(data.AsSpan(0, 4), a);
        BinaryPrimitives.WriteUInt32LittleEndian(data.AsSpan(4, 4), b);
        BinaryPrimitives.WriteUInt32LittleEndian(data.AsSpan(8, 4), c);
        BinaryPrimitives.WriteUInt32LittleEndian(data.AsSpan(12, 4), d);
        return data;
    }

    // ESP8266 stub FLASH_BEGIN: erase_size, block_count, block_size, offset.
    // Exact byte span ensures the only possible erase begins at 0x10000.
    public byte[] BeginAppOnly()
    {
        Require(Phase.BeginReady);
        _waitingOpcode = 0x02;
        _phase = Phase.BeginReply;
        return MakeCommand(0x02, U32x4(
            (uint)_expectedBytes, (uint)_expectedBlocks,
            WriteBlockBytes, AppOffset));
    }

    public byte[] NextDataBlock()
    {
        Require(Phase.BlockReady);
        if (_nextBlock >= _expectedBlocks)
            throw Poison("extra block after expected app length");
        var offset = _nextBlock * WriteBlockBytes;
        var length = Math.Min(WriteBlockBytes, _expectedBytes - offset);
        var payload = new byte[16 + WriteBlockBytes];
        BinaryPrimitives.WriteUInt32LittleEndian(payload.AsSpan(0, 4),
            WriteBlockBytes);
        BinaryPrimitives.WriteUInt32LittleEndian(payload.AsSpan(4, 4),
            checked((uint)_nextBlock));
        _image.AsSpan(offset, length).CopyTo(payload.AsSpan(16));
        if (length < WriteBlockBytes)
            payload.AsSpan(16 + length, WriteBlockBytes - length).Fill(0xFF);
        uint xor = 0xEF;
        foreach (byte b in payload.AsSpan(16))
            xor ^= b;
        _waitingOpcode = 0x03;
        _phase = Phase.BlockReply;
        return MakeCommand(0x03, payload, xor);
    }

    // Explicit leave of flash mode; do NOT reboot the ESP.
    public byte[] EndWithoutReboot()
    {
        Require(Phase.EndReady);
        var payload = new byte[4];
        BinaryPrimitives.WriteUInt32LittleEndian(payload, 1u);
        _waitingOpcode = 0x04;
        _phase = Phase.EndReply;
        return MakeCommand(0x04, payload);
    }

    public byte[] RequestOnChipMd5()
    {
        Require(Phase.Md5Ready);
        _waitingOpcode = 0x13;
        _phase = Phase.Md5Reply;
        // Requires a separately attested ESP8266 RAM-stub: ROM lacks MD5.
        return MakeCommand(0x13,
            U32x4(AppOffset, (uint)_expectedBytes, 0u, 0u));
    }

    /// <summary>
    /// Consume exactly one complete, SLIP-decoded ROM/stub response to
    /// the last request. The caller must prove UART ring/error-free
    /// delivery, frame ownership, response freshness and timeout.
    /// Stub FLASH_DATA ACKs are not Flash durability proof; final MD5 is.
    /// </summary>
    public void AcceptSlipReply(ReadOnlySpan<byte> slip)
    {
        if (_disposed || _phase is not (
            Phase.BeginReply or Phase.BlockReply or
            Phase.EndReply or Phase.Md5Reply))
            throw Poison("unexpected, duplicate or out-of-order response");

        byte[] decoded;
        try { decoded = EspRomSlip.DecodeOne(slip); }
        catch (Exception ex) when (ex is FormatException or ArgumentException)
        { throw Poison("malformed SLIP"); }

        if (decoded.Length < 10 || decoded[0] != 1 ||
            decoded[1] != _waitingOpcode ||
            BinaryPrimitives.ReadUInt16LittleEndian(
                decoded.AsSpan(2, 2)) != decoded.Length - 8)
            throw Poison("wrong ROM direction/opcode/declared reply length");
        // Genuine Debian ESP8266 stub_flasher.c explicitly sets
        // len_ret=2 for ordinary status, len_ret=18 for Flash MD5.
        // ESP8266 esptool uses the final two bytes as status and reason.
        // Do not accept data with a nonzero reason even if status is zero.
        if (decoded[^2] != 0 || decoded[^1] != 0)
            throw Poison("ESP ROM/stub reported failure");
        if (_phase == Phase.Md5Reply)
        {
            if (decoded.Length != 8 + 16 + 2 ||
                !CryptographicOperations.FixedTimeEquals(
                    decoded.AsSpan(8, 16), _localMd5))
                throw Poison("on-chip digest mismatch");
            _phase = Phase.Complete;
        }
        else
        {
            if (decoded.Length != 10)
                throw Poison("unexpected ESP response extra bytes");
            switch (_phase)
            {
                case Phase.BeginReply:
                    _phase = Phase.BlockReady;
                    break;
                case Phase.BlockReply:
                    ++_nextBlock;
                    _phase = _nextBlock == _expectedBlocks ?
                        Phase.EndReady : Phase.BlockReady;
                    break;
                case Phase.EndReply:
                    _phase = Phase.Md5Ready;
                    break;
            }
        }
    }

    public void AbortUncertain()
    {
        if (_phase != Phase.Complete)
            _phase = Phase.Fault;
    }

    // USB 0x05 bridge accepts 1..40 data bytes; one-shot packet ordering
    // remains in the caller, which must await every ACK before next command.
    public static IEnumerable<byte[]> SplitForUsb(ReadOnlyMemory<byte> slip)
    {
        if (slip.IsEmpty)
            throw new ArgumentException("empty ESP SLIP command");
        for (int i = 0; i < slip.Length; i += UsbPayloadBytes)
            yield return slip.Slice(i,
                Math.Min(UsbPayloadBytes, slip.Length - i)).ToArray();
    }

    public void Dispose()
    {
        if (_disposed) return;
        _disposed = true;
        if (_phase != Phase.Complete)
            _phase = Phase.Fault;
        CryptographicOperations.ZeroMemory(_image);
        CryptographicOperations.ZeroMemory(_localMd5);
    }
}
