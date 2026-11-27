namespace DeusOs.Control.Core;

/// <summary>
/// One strict ESP8266 ROM/stub reply from 1..40 byte STM32 USB chunks.
/// Pure bounded parser; no USB, UART, GPIO, ROM, Flash or RF side effects.
/// A bulk stock 4096-byte READ_FLASH frame cannot pass this gate.
/// </summary>
public sealed class Esp8266SmallReplyFramer
{
    public const int MaxUsbChunk = 40;
    public const int MaxDecoded = 96;
    public const int MaxWire = 2 * MaxDecoded + 2; // 194 < USART2 RX256

    private readonly byte[] _buffer = new byte[MaxWire];
    private int _length;
    private bool _complete;
    private bool _fault;
    private bool _taken;

    public bool Complete => _complete && !_fault;
    public bool Faulted => _fault;
    public int WireBytes => _length;

    private InvalidOperationException Stop(string cause)
    {
        _fault = true;
        return new InvalidOperationException(
            "ESP small SLIP response uncertainty: " + cause +
            "; no automatic response/Flash replay");
    }

    public bool Feed(ReadOnlySpan<byte> usbChunk)
    {
        if (_fault || _complete || _taken)
            throw Stop("extra/replayed response bytes");
        if (usbChunk.Length is < 1 or > MaxUsbChunk)
            throw Stop("invalid USB40 fragment");
        for (int i = 0; i < usbChunk.Length; ++i)
        {
            if (_complete)
                throw Stop("second frame or trailing bytes");
            var b = usbChunk[i];
            if (_length == 0 && b != 0xC0)
                throw Stop("missing SLIP start");
            if (_length >= MaxWire)
                throw Stop("SLIP RX256 bound");
            _buffer[_length++] = b;
            if (b != 0xC0 || _length == 1)
                continue;
            try
            {
                var decoded = EspRomSlip.DecodeOne(
                    _buffer.AsSpan(0, _length));
                if (decoded.Length > MaxDecoded)
                    throw Stop("decoded response exceeds 96B");
            }
            catch (FormatException)
            {
                throw Stop("invalid SLIP escape or inner delimiter");
            }
            _complete = true;
        }
        return _complete;
    }

    public byte[] Take()
    {
        if (_fault || !_complete || _taken)
            throw Stop("premature/duplicate frame retrieval");
        _taken = true;
        return _buffer.AsSpan(0, _length).ToArray();
    }

    public void AbortUncertain() => _fault = true;
}
