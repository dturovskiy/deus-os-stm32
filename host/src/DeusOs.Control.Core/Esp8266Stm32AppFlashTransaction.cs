using System.Security.Cryptography;

namespace DeusOs.Control.Core;

/// <summary>
/// Exact transport boundary used by an independently authorized STM32-owned
/// ESP ROM transaction. No discovery, USB OPEN, GPIO, reset, credential
/// or Flash side effect occurs when constructing this class.
/// WriteAsync MUST await the response for one immutable USB40 fragment.
/// </summary>
public interface IEsp8266Usb40RomChannel
{
    Task Write40Async(ReadOnlyMemory<byte> data, CancellationToken cancellationToken);
    Task<byte[]> Read40Async(CancellationToken cancellationToken);
}

/// <summary>Adapter only for an ALREADY-open exclusive STM32 ESP bridge.</summary>
public sealed class Esp8266OpenBridgeChannel(EspBridgeClient bridge)
    : IEsp8266Usb40RomChannel
{
    public Task Write40Async(ReadOnlyMemory<byte> data, CancellationToken ct)
    {
        if (!bridge.IsOpen || data.Length is < 1 or > 40)
            throw new InvalidOperationException("exclusive STM32 UART bridge not admitted");
        return bridge.WriteAsync(data, ct);
    }
    public Task<byte[]> Read40Async(CancellationToken ct)
    {
        if (!bridge.IsOpen)
            throw new InvalidOperationException("exclusive STM32 UART bridge not admitted");
        return bridge.ReadAsync(ct);
    }
}

/// <summary>
/// OFFLINE-TESTABLE, exact-image app-only transaction COMPOSITOR.
///
/// Prerequisites enforced by an independent privileged caller (NOT here):
/// distinct physical owner GO; verified STM32 firmware SourceTree & device
/// identity; qualified ESP 3.3V/EN/GPIO0/straps; immutable stock recovery;
/// a new one-shot marker before any ROM transition; exactly one exclusive
/// generic bridge OPEN after a qualified ESP ROM boot. This class never
/// opens/closes the bridge, resets GPIO, or retries after uncertainty.
///
/// Only exact accepted esptool4.7 ROM stub bytes and exact Wi-Fi image
/// are admitted by the underlying immutable SHA gates. No bulk READ_FLASH:
/// all RX responses <=96 decoded bytes, <=194 SLIP bytes < RX256 ring.
/// WARNING: a stub FLASH_DATA ACK is NOT on-chip durability proof;
/// transaction is complete only after stub FLASH_END AND matching MD5.
/// </summary>
public sealed class Esp8266Stm32AppFlashTransaction
{
    private readonly IEsp8266Usb40RomChannel _channel;
    private readonly int _maxEmptyPolls;
    private readonly int _pollDelayMs;
    private readonly int _maxRomSyncTransmissions;
    private readonly bool _openStaImage;
    private readonly Queue<byte[]> _frames = new();
    private Esp8266SmallReplyFramer _current = new();
    private bool _started;
    private bool _faulted;
    private bool _completed;

    public bool Faulted => _faulted;
    public bool Completed => _completed;
    public bool Started => _started;

    public Esp8266Stm32AppFlashTransaction(
        IEsp8266Usb40RomChannel channel,
        int maxEmptyPolls = 40,
        int pollDelayMs = 15,
        int maxRomSyncTransmissions = 1,
        bool openStaImage = false)
    {
        _channel = channel ?? throw new ArgumentNullException(nameof(channel));
        if (maxEmptyPolls is < 1 or > 400 || pollDelayMs is < 0 or > 100 ||
            maxRomSyncTransmissions is < 1 or > 2)
            throw new ArgumentOutOfRangeException(nameof(maxEmptyPolls));
        _maxEmptyPolls = maxEmptyPolls;
        _pollDelayMs = pollDelayMs;
        _maxRomSyncTransmissions = maxRomSyncTransmissions;
        _openStaImage = openStaImage;
    }

    private async Task WriteOneAsync(ReadOnlyMemory<byte> slip,
        CancellationToken ct)
    {
        if (slip.IsEmpty) throw new InvalidOperationException("empty command forbidden");
        if (_frames.Count != 0 || _current.WireBytes != 0)
            throw new InvalidOperationException("unclaimed or partial prior ROM reply before next UART TX");
        foreach (byte[] chunk in Esp8266AppOnlyFlashGate.SplitForUsb(slip))
        {
            ct.ThrowIfCancellationRequested();
            await _channel.Write40Async(chunk, ct);
        }
    }

    private void Feed(ReadOnlySpan<byte> chunk)
    {
        if (chunk.Length is < 1 or > Esp8266SmallReplyFramer.MaxUsbChunk)
            throw new InvalidOperationException("invalid ROM USB40 RX size");
        // Several SYNC ACKs, and MEM_END ACK + OHAI, can share one
        // 40-byte USB RX chunk. Never lose trailing bytes or reinterpret
        // them as belonging to a fresh command.
        for (int i = 0; i < chunk.Length; ++i)
        {
            if (_current.Feed(chunk.Slice(i, 1)))
            {
                _frames.Enqueue(_current.Take());
                if (_frames.Count > 8)
                    throw new InvalidOperationException("unclaimed ROM response overflow");
                _current = new Esp8266SmallReplyFramer();
            }
        }
    }

    private async Task<byte[]?> ReadOneOrCompleteSilenceAsync(CancellationToken ct)
    {
        if (_frames.TryDequeue(out var queued))
            return queued;
        bool receivedAnyByte = false;
        for (int i = 0; i < _maxEmptyPolls; ++i)
        {
            ct.ThrowIfCancellationRequested();
            byte[] part = await _channel.Read40Async(ct);
            if (part.Length != 0)
            {
                receivedAnyByte = true;
                Feed(part);
                if (_frames.TryDequeue(out var frame))
                    return frame;
            }
            else if (_pollDelayMs != 0)
            {
                await Task.Delay(_pollDelayMs, ct);
            }
        }
        if (receivedAnyByte || _current.WireBytes != 0 || _frames.Count != 0)
            throw new InvalidOperationException(
                "partial ESP ROM/stub RX: uncertain, no SYNC/Flash replay");
        return null; // exact zero-byte silence only, not an RX timeout with data
    }

    private async Task<byte[]> ReadOneAsync(CancellationToken ct)
        => await ReadOneOrCompleteSilenceAsync(ct)
            ?? throw new InvalidOperationException(
                "ESP ROM/stub response completely silent; stop, no retry");

    private static bool IsMemEndAck(byte[] slip)
    {
        byte[] decoded;
        try { decoded = EspRomSlip.DecodeOne(slip); }
        catch (FormatException) { return false; }
        return decoded.Length == 10 && decoded[0] == 1 && decoded[1] == 6;
    }

    /// <summary>
    /// Performs exactly one ROM SYNC, eight required replies, seven RAM
    /// upload commands, exact app-only begin/427 blocks/end and 16B MD5.
    /// Returns only after on-chip MD5 equality. Never retries, resets,
    /// closes USB, erases another range, or sends another ROM SYNC.
    /// </summary>
    public async Task<string> ExecuteOnceAsync(ReadOnlyMemory<byte> stockStubText,
        ReadOnlyMemory<byte> stockStubData,
        ReadOnlyMemory<byte> exactWifiApp,
        CancellationToken cancellationToken = default)
    {
        if (_started || _faulted || _completed)
            throw new InvalidOperationException("one-shot ESP transaction replay denied");
        _started = true;
        using var stub = new Esp8266PinnedStubUploadGate(
            stockStubText.Span, stockStubData.Span);
        using var app = new Esp8266AppOnlyFlashGate(
            exactWifiApp.Span, _openStaImage);
        try
        {
            // The separate authorized caller already entered ESP ROM and
            // settled GPIO/EN. Not even one ROM byte is sent in constructor.
            // The original physical normal23 ROM response arrived only
            // after the second SYNC in the SAME reset session. This mode
            // remains disabled by default. The caller must independently
            // authorize the 2-SYNC bounded read-only train and attest ROM
            // entry. Never repeat on a partial/late/invalid response.
            byte[]? firstSyncReply = null;
            for (int n = 0; n < _maxRomSyncTransmissions; ++n)
            {
                await WriteOneAsync(EspRomSlip.BuildReadOnlySyncRequest(),
                                    cancellationToken);
                firstSyncReply =
                    await ReadOneOrCompleteSilenceAsync(cancellationToken);
                if (firstSyncReply is not null) break;
            }
            if (firstSyncReply is null)
                throw new InvalidOperationException(
                    "ROM SYNC train was completely silent, no further retry");
            stub.AcceptRomSync(firstSyncReply);
            for (int n = 1; n < 8; ++n)
                stub.AcceptRomSync(await ReadOneAsync(cancellationToken));

            for (int n = 0; n < Esp8266PinnedStubUploadGate.CommandCount; ++n)
            {
                await WriteOneAsync(stub.NextRomMemCommand(), cancellationToken);
                var response = await ReadOneAsync(cancellationToken);
                if (n < 6)
                {
                    stub.AcceptRomAck(response);
                }
                else
                {
                    if (IsMemEndAck(response))
                    {
                        stub.AcceptRomAck(response);
                        stub.AcceptStubOhai(await ReadOneAsync(cancellationToken));
                    }
                    else
                    {
                        // MEM_END may not get its ROM ACK. OHAI is mandatory.
                        stub.AcceptStubOhai(response);
                    }
                }
            }
            if (!stub.Complete)
                throw new InvalidOperationException("RAM stub OHAI not proven");

            await WriteOneAsync(app.BeginAppOnly(), cancellationToken);
            app.AcceptSlipReply(await ReadOneAsync(cancellationToken));
            for (int n = 0; n < app.ExpectedBlockCount; ++n)
            {
                await WriteOneAsync(app.NextDataBlock(), cancellationToken);
                app.AcceptSlipReply(await ReadOneAsync(cancellationToken));
            }
            await WriteOneAsync(app.EndWithoutReboot(), cancellationToken);
            app.AcceptSlipReply(await ReadOneAsync(cancellationToken));
            await WriteOneAsync(app.RequestOnChipMd5(), cancellationToken);
            app.AcceptSlipReply(await ReadOneAsync(cancellationToken));
            if (!app.Completed || _frames.Count != 0 || _current.WireBytes != 0)
                throw new InvalidOperationException(
                    "ESP digest or pending trailing reply not accepted");
            _completed = true;
            return "APP_ONLY_ON_CHIP_MD5_ACCEPTED_NO_RESET";
        }
        catch
        {
            stub.AbortUncertain();
            app.AbortUncertain();
            _faulted = true;
            throw; // caller MUST hold uncertain ROM, no auto-retry/reboot
        }
    }
}
