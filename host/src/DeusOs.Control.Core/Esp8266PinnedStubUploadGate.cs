using System.Buffers.Binary;
using System.Security.Cryptography;

namespace DeusOs.Control.Core;

/// <summary>
/// SOURCE-ONLY precise ESP8266 ROM RAM-stub uploader command plan.
/// It sends nothing, resets nothing and cannot authorize hardware.
/// Pinned to Debian esptool 4.7 exact ESP8266 stock stub segments.
/// ROM max RAM block 0x1800, Host ROM SLIP packet cap 4096.
/// Therefore we deliberately use 3072-byte blocks (never vendor 6144),
/// avoiding implicit enlargement of the previously accepted parser cap.
/// ACK is mandatory for every MEM_BEGIN/MEM_DATA. MEM_END may lose its
/// ROM ACK when stub starts, but the exact SLIP "OHAI" is mandatory.
/// </summary>
public sealed class Esp8266PinnedStubUploadGate : IDisposable
{
    public const int TextBytes = 7808;
    public const int DataBytes = 904;
    public const uint TextAddress = 0x4010D000;
    public const uint DataAddress = 0x3FFFACA8;
    public const uint Entry = 0x4010D004;
    public const int BlockBytes = 3072; // 3072+16+8=3096 <=4096
    public const int CommandCount = 7;
    public const string TextSha256 =
        "d63424e175b1c09045cfc1696ac12a72ab31d2d0e50d0abf39522e615e5810ca";
    public const string DataSha256 =
        "40b74bbfe69fe4fb6819d51cf15dafbd0f155d075027f5cb83a30a77f2cfa764";

    private enum State { NeedSync, Ready, AwaitAck, AwaitOhai, Done, Fault }
    private readonly byte[] _text, _data;
    private State _state = State.NeedSync;
    private int _next;
    private int _romSyncReplies;
    private bool _memEndAckSeen;
    private bool _disposed;

    public bool Complete => _state == State.Done;
    public bool Faulted => _state == State.Fault;
    public int AcknowledgedSteps => _next;
    public int RomSyncReplies => _romSyncReplies;
    public string RecoveryDisposition => _state == State.Done
        ? "STUB_OHAI_ACCEPTED_NO_FLASH"
        : _state == State.NeedSync ? "NO_MEM_COMMAND_SENT"
        : "ROM_MAINTENANCE_HOLD_NO_AUTOMATIC_RETRY_OR_RESET";

    public Esp8266PinnedStubUploadGate(ReadOnlySpan<byte> text, ReadOnlySpan<byte> data)
    {
        if (text.Length != TextBytes || data.Length != DataBytes ||
            !CryptographicOperations.FixedTimeEquals(
                SHA256.HashData(text), Convert.FromHexString(TextSha256)) ||
            !CryptographicOperations.FixedTimeEquals(
                SHA256.HashData(data), Convert.FromHexString(DataSha256)))
            throw new InvalidOperationException("ESP8266 stock ROM stub SHA/size mismatch");
        _text = text.ToArray();
        _data = data.ToArray();
    }

    private InvalidOperationException Poison(string reason)
    {
        _state = State.Fault;
        return new InvalidOperationException(
            "ESP ROM stub upload uncertainty: " + reason +
            "; no retry, no ESP reset or Flash");
    }

    public void AcceptRomSync(ReadOnlySpan<byte> slipResponse)
    {
        if (_disposed || _state != State.NeedSync)
            throw Poison("ROM SYNC duplicate/out of phase");
        try
        {
            if (!EspRomSlip.IsSyncResponse(EspRomSlip.DecodeOne(slipResponse)))
                throw Poison("not a valid ROM SYNC reply");
        }
        catch (FormatException) { throw Poison("invalid ROM SYNC SLIP"); }
        // Real esptool v4.7 loader.sync() consumes one response and
        // seven further ROM SYNC responses. Do not start RAM upload
        // while stale SYNC replies may still be queued in RX256.
        if (++_romSyncReplies == 8)
            _state = State.Ready;
    }

    private static byte[] U32x4(uint size, uint count, uint blockSize, uint address)
    {
        var payload = new byte[16];
        BinaryPrimitives.WriteUInt32LittleEndian(payload.AsSpan(0, 4), size);
        BinaryPrimitives.WriteUInt32LittleEndian(payload.AsSpan(4, 4), count);
        BinaryPrimitives.WriteUInt32LittleEndian(payload.AsSpan(8, 4), blockSize);
        BinaryPrimitives.WriteUInt32LittleEndian(payload.AsSpan(12, 4), address);
        return payload;
    }

    private static byte[] Command(byte op, ReadOnlySpan<byte> payload, uint checksum=0)
    {
        var raw = new byte[8 + payload.Length];
        raw[1] = op;
        BinaryPrimitives.WriteUInt16LittleEndian(raw.AsSpan(2, 2),
            checked((ushort)payload.Length));
        BinaryPrimitives.WriteUInt32LittleEndian(raw.AsSpan(4, 4), checksum);
        payload.CopyTo(raw.AsSpan(8));
        if (raw.Length > EspRomSlip.MaxPacketBytes)
            throw new InvalidOperationException("ROM upload packet exceeds Host SLIP cap");
        return EspRomSlip.Encode(raw);
    }

    /// <summary>
    /// Exactly seven ordered MEM commands: text BEGIN, text DATA x3,
    /// data BEGIN, data DATA x1, MEM_END to execute stub. Never Flash.
    /// </summary>
    public byte[] NextRomMemCommand()
    {
        if (_disposed || _state != State.Ready || _next >= CommandCount)
            throw Poison("duplicate/extra/out of order MEM command");

        byte[] result;
        if (_next == 0)
            result = Command(0x05, U32x4(
                TextBytes, 3u, BlockBytes, TextAddress));
        else if (_next == 4)
            result = Command(0x05, U32x4(
                DataBytes, 1u, BlockBytes, DataAddress));
        else if (_next == 6)
        {
            var payload = new byte[8];
            // mem_finish(entrypoint): execute because first word is zero.
            BinaryPrimitives.WriteUInt32LittleEndian(payload.AsSpan(4, 4), Entry);
            result = Command(0x06, payload);
        }
        else
        {
            bool isText = _next <= 3;
            int block = isText ? _next - 1 : 0;
            ReadOnlySpan<byte> segment = isText ? _text : _data;
            int start = block * BlockBytes;
            int len = Math.Min(BlockBytes, segment.Length - start);
            var payload = new byte[16 + len];
            BinaryPrimitives.WriteUInt32LittleEndian(payload.AsSpan(0, 4), checked((uint)len));
            BinaryPrimitives.WriteUInt32LittleEndian(payload.AsSpan(4, 4), checked((uint)block));
            segment.Slice(start, len).CopyTo(payload.AsSpan(16));
            uint checksum = 0xEF;
            foreach (var b in payload.AsSpan(16)) checksum ^= b;
            result = Command(0x07, payload, checksum);
        }
        _state = _next == 6 ? State.AwaitOhai : State.AwaitAck;
        return result;
    }

    public void AcceptRomAck(ReadOnlySpan<byte> slipResponse)
    {
        if (_disposed || _state is not (State.AwaitAck or State.AwaitOhai))
            throw Poison("unexpected ROM MEM ACK");
        byte[] decoded;
        try { decoded = EspRomSlip.DecodeOne(slipResponse); }
        catch (FormatException) { throw Poison("bad ROM ACK SLIP"); }
        byte op = _next == 0 || _next == 4 ? (byte)0x05 :
            _next == 6 ? (byte)0x06 : (byte)0x07;
        // ESP8266 ROM uses standard status+reason 2-byte slot.
        if (decoded.Length != 10 || decoded[0] != 1 ||
            decoded[1] != op ||
            BinaryPrimitives.ReadUInt16LittleEndian(decoded.AsSpan(2, 2)) != 2 ||
            decoded[8] != 0 || decoded[9] != 0)
            throw Poison("ROM MEM ACK opcode/length/status mismatch");
        if (_state == State.AwaitAck)
        {
            ++_next;
            _state = State.Ready;
        }
        else
        {
            if (_memEndAckSeen)
                throw Poison("duplicate MEM_END ACK");
            _memEndAckSeen = true;
        }
        // MEM_END ACK may precede OHAI. OHAI itself is mandatory.
    }

    public void AcceptStubOhai(ReadOnlySpan<byte> slipResponse)
    {
        if (_disposed || _state != State.AwaitOhai || _next != 6)
            throw Poison("OHAI before successful RAM load/MEM_END");
        byte[] decoded;
        try { decoded = EspRomSlip.DecodeOne(slipResponse); }
        catch (FormatException) { throw Poison("bad OHAI SLIP"); }
        if (decoded.Length != 4 || decoded[0] != (byte)'O' ||
            decoded[1] != (byte)'H' || decoded[2] != (byte)'A' ||
            decoded[3] != (byte)'I')
            throw Poison("missing exact OHAI");
        _next = 7;
        _state = State.Done;
    }

    public void AbortUncertain()
    {
        if (_state != State.Done) _state = State.Fault;
    }

    public void Dispose()
    {
        if (_disposed) return;
        _disposed = true;
        if (_state != State.Done) _state = State.Fault;
        CryptographicOperations.ZeroMemory(_text);
        CryptographicOperations.ZeroMemory(_data);
    }
}
