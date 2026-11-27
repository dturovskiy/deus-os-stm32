using System.Buffers.Binary;
using System.Threading;

namespace DeusOs.Control.Core;

/// <summary>
/// Raw STM32 ESP01-016 maintenance EP4 wire (D5 16 02), NOT generic
/// EspBridgeClient 0x05/0x87 RPC. The STM32 admits ROM only from its
/// independent physical board-local authority; Host never sends OPEN.
/// The tag is an anti-mixup discriminator, NOT an owner credential.
/// </summary>
public enum Esp016Usb40Operation : byte
{
    Status = 0x01, MemBegin = 0x20, MemData = 0x21,
    AppPreflight = 0x22, FlashData = 0x23
}

public sealed record Esp016Usb40Reply(
    Esp016Usb40Operation Operation, byte Status, byte SessionPhase,
    ushort Sequence, ushort NextSequence, byte Flags);

public static class Esp016Usb40Wire
{
    public const int PayloadMax = 40;
    public const int RequestHeaderBytes = 10;
    public const int ReplyBytes = 14;
    public const byte Magic0 = 0xD5, Magic1 = 0x16, Version = 0x02;

    public static ushort Crc16(ReadOnlySpan<byte> bytes)
    {
        ushort crc = 0xFFFF;
        foreach (byte b in bytes)
        {
            crc ^= b;
            for (int i = 0; i < 8; ++i)
                crc = (ushort)((crc & 1) != 0
                    ? (crc >> 1) ^ 0xA001 : crc >> 1);
        }
        return crc;
    }

    public static byte[] EncodeRequest(
        Esp016Usb40Operation op, ushort sequence, ushort localTag,
        ReadOnlySpan<byte> payload)
    {
        bool validShape = op switch
        {
            Esp016Usb40Operation.Status or
            Esp016Usb40Operation.MemBegin => payload.Length == 0,
            Esp016Usb40Operation.MemData or
            Esp016Usb40Operation.AppPreflight or
            Esp016Usb40Operation.FlashData =>
                payload.Length >= 1 && payload.Length <= PayloadMax,
            _ => false
        };
        if (!validShape || sequence is 0 or ushort.MaxValue ||
            localTag == 0)
            throw new ArgumentException("invalid STM32 USB40 request shape");
        byte[] frame = new byte[RequestHeaderBytes + payload.Length + 2];
        frame[0] = Magic0;
        frame[1] = Magic1;
        frame[2] = Version;
        frame[3] = (byte)op;
        BinaryPrimitives.WriteUInt16LittleEndian(frame.AsSpan(4, 2),
            sequence);
        frame[6] = (byte)payload.Length;
        frame[7] = 0;
        BinaryPrimitives.WriteUInt16LittleEndian(frame.AsSpan(8, 2),
            localTag);
        payload.CopyTo(frame.AsSpan(RequestHeaderBytes));
        BinaryPrimitives.WriteUInt16LittleEndian(
            frame.AsSpan(frame.Length - 2, 2),
            Crc16(frame.AsSpan(0, frame.Length - 2)));
        return frame;
    }

    public static Esp016Usb40Reply DecodeReply(
        ReadOnlySpan<byte> frame, Esp016Usb40Operation expectedOperation,
        ushort expectedSequence)
    {
        if (frame.Length != ReplyBytes ||
            expectedSequence is 0 or ushort.MaxValue ||
            frame[0] != Magic0 || frame[1] != Magic1 ||
            frame[2] != Version || frame[3] != (byte)expectedOperation ||
            frame[4] > 1 || frame[5] > 9 ||
            BinaryPrimitives.ReadUInt16LittleEndian(frame.Slice(6, 2))
                != expectedSequence ||
            BinaryPrimitives.ReadUInt16LittleEndian(frame.Slice(8, 2))
                != expectedSequence + 1 ||
            frame[10] is not (1 or 2) || frame[11] != 0 ||
            BinaryPrimitives.ReadUInt16LittleEndian(frame.Slice(12, 2))
                != Crc16(frame.Slice(0, 12)))
            throw new InvalidOperationException(
                "USB40 reply CRC/operation/sequence/phase/flags mismatch");
        return new Esp016Usb40Reply(
            expectedOperation, frame[4], frame[5], expectedSequence,
            (ushort)(expectedSequence + 1), frame[10]);
    }
}

/// <summary>
/// One-inflight raw EP4 request transport, already exclusively opened.
/// Never authorizes ROM/Flash, changes GPIO or opens device on its own.
/// A short/extra/CRC-invalid reply or cancellation permanently faults
/// this instance: no uncertain request can be replayed.
/// </summary>
public sealed class Esp016Usb40Client
{
    private readonly IDeviceTransport _transport;
    private readonly ushort _tag;
    private ushort _next = 1;
    private int _busy;
    private bool _faulted;
    public bool Faulted => _faulted;

    public Esp016Usb40Client(IDeviceTransport transport, ushort localTag)
    {
        _transport = transport ??
            throw new ArgumentNullException(nameof(transport));
        if (localTag == 0)
            throw new ArgumentOutOfRangeException(nameof(localTag));
        _tag = localTag;
    }

    public async Task<Esp016Usb40Reply> RequestOnceAsync(
        Esp016Usb40Operation op, ReadOnlyMemory<byte> payload,
        CancellationToken cancellationToken = default)
    {
        if (_faulted || _next == ushort.MaxValue)
            throw new InvalidOperationException("terminal USB40 session");
        if (Interlocked.CompareExchange(ref _busy, 1, 0) != 0)
            throw new InvalidOperationException(
                "concurrent USB40 request prohibited");
        try
        {
            cancellationToken.ThrowIfCancellationRequested();
            ushort seq = _next;
            byte[] req = Esp016Usb40Wire.EncodeRequest(
                op, seq, _tag, payload.Span);
            _next = (ushort)(seq + 1); // consume before any possible partial IO
            await _transport.WriteAsync(req, cancellationToken);
            var reply = new byte[Esp016Usb40Wire.ReplyBytes];
            int received = 0;
            while (received < reply.Length)
            {
                byte[] fragment = new byte[64];
                int count = await _transport.ReadAsync(fragment,
                    cancellationToken);
                if (count <= 0 || count > reply.Length - received)
                    throw new InvalidOperationException(
                        "USB40 missing/extra response bytes: uncertain");
                fragment.AsSpan(0, count)
                    .CopyTo(reply.AsSpan(received));
                received += count;
            }
            return Esp016Usb40Wire.DecodeReply(reply, op, seq);
        }
        catch
        {
            _faulted = true;
            throw;
        }
        finally
        {
            Volatile.Write(ref _busy, 0);
        }
    }
}
