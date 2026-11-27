using System.Buffers.Binary;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using DeusOs.Control.Core;

internal static class Program
{
    private static void Need(bool ok, string reason)
    {
        if (!ok) throw new InvalidOperationException(reason);
    }

    // All IO terminates in a private C fixture. No actual USB/serial handle.
    private sealed class Native : IDeviceTransport
    {
        [DllImport("esp016_test_bridge", CallingConvention=CallingConvention.Cdecl)]
        private static extern IntPtr esp016_test_create(byte[] text, byte[] data,
            byte[] app, byte[] md5, uint mode);
        [DllImport("esp016_test_bridge", CallingConvention=CallingConvention.Cdecl)]
        private static extern int esp016_test_request(IntPtr ptr, byte[] input,
            uint n, [Out] byte[] reply);
        [DllImport("esp016_test_bridge", CallingConvention=CallingConvention.Cdecl)]
        private static extern uint esp016_test_metric(IntPtr ptr,uint key);
        [DllImport("esp016_test_bridge", CallingConvention=CallingConvention.Cdecl)]
        private static extern void esp016_test_destroy(IntPtr ptr);

        private IntPtr _ptr;
        private byte[] _reply = [];
        private int _read;
        private readonly int _mode;
        private bool _mutated;
        public string Locator => "OFFLINE_REAL_C_USB40_GATE";
        public Native(byte[] text,byte[] data,byte[] app,int mode)
        {
            _mode=mode;
            _ptr=esp016_test_create(text,data,app,MD5.HashData(app),
                mode==1?1u:0u);
            Need(_ptr!=IntPtr.Zero,"C fixture initialization");
        }
        public uint Metric(uint key)=>esp016_test_metric(_ptr,key);
        public ValueTask WriteAsync(ReadOnlyMemory<byte> buffer,
            CancellationToken cancellationToken)
        {
            cancellationToken.ThrowIfCancellationRequested();
            Need(_ptr!=IntPtr.Zero && _read==_reply.Length,"inflight C fixture");
            byte[] raw=buffer.ToArray();
            // Mutate a test-only wire frame, never production source/assets.
            // Mode 2: correct envelope CRC but wrong full app SHA.
            // Mode 3: wrong envelope CRC, must fail before any Flash UART.
            // Mode 4: preserve XOR and CRC, mutate two DATA bytes before
            // final block authentication; deny before UART transmission.
            if (!_mutated && _mode==2 && raw[3]==0x22)
            {
                raw[10]^=1; _mutated=true; FixCrc(raw);
            }
            if (!_mutated && _mode==3 && raw[3]==0x23)
            {
                raw[^1]^=1; _mutated=true;
            }
            if (!_mutated && _mode==4 && raw[3]==0x23 && Metric(3)==1
                && raw[6]==40)
            {
                // Find two non-escaped bytes inside the first block's data
                // region (after its header), avoiding SLIP delimiters.
                var indices=new List<int>();
                for(int i=35;i<50;i++)
                {
                    byte v=raw[i];
                    if(v is 0xc0 or 0xdb || raw[i-1]==0xdb ||
                        (byte)(v^1) is 0xc0 or 0xdb) continue;
                    indices.Add(i);
                }
                Need(indices.Count>=2,"mutation fixture suitable bytes");
                raw[indices[0]]^=1; raw[indices[1]]^=1;
                _mutated=true; FixCrc(raw);
            }
            var output=new byte[14];
            int n=esp016_test_request(_ptr,raw,(uint)raw.Length,output);
            if(n!=14) throw new IOException(
                $"C gate denied request {Metric(6)}, op={raw[3]:X2}, session={Metric(0)}, ingress={Metric(1)}, mem={Metric(2)}, flash={Metric(3)}, blocks={Metric(4)}, uart={Metric(8)}");
            _reply=output;_read=0;
            return ValueTask.CompletedTask;
        }
        private static void FixCrc(byte[] raw)=>
            BinaryPrimitives.WriteUInt16LittleEndian(raw.AsSpan(raw.Length-2),
                Esp016Usb40Wire.Crc16(raw.AsSpan(0,raw.Length-2)));
        public ValueTask<int> ReadAsync(Memory<byte> buffer,
            CancellationToken cancellationToken)
        {
            cancellationToken.ThrowIfCancellationRequested();
            int n=Math.Min(Math.Min(buffer.Length,5),_reply.Length-_read);
            _reply.AsSpan(_read,n).CopyTo(buffer.Span);_read+=n;
            return ValueTask.FromResult(n);
        }
        public ValueTask DisposeAsync()
        {
            if(_ptr!=IntPtr.Zero){esp016_test_destroy(_ptr);_ptr=IntPtr.Zero;}
            return ValueTask.CompletedTask;
        }
    }

    private static async Task Test(byte[] text,byte[] data,byte[] app,int mode)
    {
        await using var transport=new Native(text,data,app,mode);
        var channel=new Esp016Usb40Client(transport,0x1632);
        var tx=new Esp016Usb40OpenSta432Transaction(channel,text,data,app,
            maxPolls:3,pollDelayMs:0);
        if(mode==0)
        {
            string result=await tx.ExecuteOnceAsync();
            Need(result=="STM32_REPORTED_APP_ONLY_ON_CHIP_MD5_ACCEPTED_NO_RESET"
                && tx.Completed && !tx.Faulted && !channel.Faulted,"Host done");
            Need(transport.Metric(0)==8 && transport.Metric(1)==2 &&
                transport.Metric(2)==7 && transport.Metric(3)==435 &&
                transport.Metric(4)==432 && transport.Metric(5)==441360 &&
                transport.Metric(11)==441360 && transport.Metric(12)==1 &&
                transport.Metric(13)==432 && transport.Metric(14)==1 &&
                transport.Metric(15)==transport.Metric(6)+1 &&
                transport.Metric(6)<65535,"C gate complete, pinned bytes");
            uint requests=transport.Metric(6);
            try { await tx.ExecuteOnceAsync(); throw new Exception("replay allowed"); }
            catch(InvalidOperationException) { }
            Need(transport.Metric(6)==requests,"replay sent bytes");
            Console.WriteLine($"PASS_CSHARP_REAL_C_OPENSTA432 requests={requests} statuses={transport.Metric(7)} uart_writes={transport.Metric(8)} uart_bytes={transport.Metric(9)} mock_replies={transport.Metric(10)} mem=7 blocks=432 app=441360 sha_verified=1");
            return;
        }
        try { await tx.ExecuteOnceAsync(); throw new Exception("negative accepted"); }
        catch(IOException error)
        {
            Need(tx.Faulted && channel.Faulted && !tx.Completed &&
                transport.Metric(0)==9 && transport.Metric(1)==3,"sticky fault");
            uint expectedFlash=mode==1?435u:mode==4?1u:0u;
            Need(transport.Metric(3)==expectedFlash &&
                transport.Metric(4)==(mode==1?432u:0u),
                "unexpected UART Flash packet after denied operation");
            uint requests=transport.Metric(6),writes=transport.Metric(8);
            try { await tx.ExecuteOnceAsync(); throw new Exception("negative replay allowed"); }
            catch(InvalidOperationException) { }
            Need(transport.Metric(6)==requests && transport.Metric(8)==writes,
                "negative replay sent bytes");
            Console.WriteLine($"PASS_CSHARP_REAL_C_NEGATIVE mode={mode} requests={requests} flash_packets={expectedFlash} uart_writes={writes} {error.Message}");
        }
    }

    public static async Task<int> Main(string[] args)
    {
        Need(args.Length==3,"text data app fixture paths required");
        byte[] text=File.ReadAllBytes(args[0]),data=File.ReadAllBytes(args[1]),
            app=File.ReadAllBytes(args[2]);
        Need(text.Length==7808 && data.Length==904 && app.Length==441360,
            "native fixture lengths");
        for(int mode=0;mode<=4;mode++) await Test(text,data,app,mode);
        Console.WriteLine("ESP016_NATIVE_CSHARP_REAL_C_BRIDGE_5_CASES_PASS_NO_DEVICE");
        return 0;
    }
}
