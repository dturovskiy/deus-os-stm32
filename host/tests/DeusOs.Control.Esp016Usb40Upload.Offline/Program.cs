using System.Buffers.Binary;
using System.Security.Cryptography;
using DeusOs.Control.Core;

/// <summary>
/// Strict synthetic STM32 EP4 oracle for SOURCE-ONLY Host USB40 contract.
/// This is NOT the ARM firmware and never opens a device. Requires exact
/// locally supplied pinned stock text/data and OPEN_STA432 app assets.
/// </summary>
static class Esp016Usb40UploadOffline
{
    private static int _checks;
    private static void Need(bool condition, string why)
    {
        if (!condition) throw new Exception("ESP016_USB40_UPLOAD_TEST_FAIL:" + why);
        ++_checks;
    }

    private sealed class SyntheticStm32(
        ReadOnlyMemory<byte> exactText,
        ReadOnlyMemory<byte> exactData,
        ReadOnlyMemory<byte> exactApp) : IDeviceTransport
    {
        public string Locator => "SYNTHETIC_NO_USB_DEVICE";
        public bool CorruptAtFirstFlash;
        public int Requests, FlashBlocks, PreflightBytes, CompletedRomSteps;
        public bool HasFlashBegin, HasFinalMd5;
        public int WritesAfterFault;
        public bool Fault;
        public ushort NextSeq = 1;
        public readonly List<byte> PendingMem = [];
        public readonly List<byte> PendingFlash = [];
        private byte[] _reply = [];
        private int _replyOffset;
        private int _phase = 2;
        private int _flashCommand;
        private readonly IncrementalHash _preflight = IncrementalHash.CreateHash(
            HashAlgorithmName.SHA256);

        public ValueTask DisposeAsync()
        {
            _preflight.Dispose();
            return ValueTask.CompletedTask;
        }

        public ValueTask WriteAsync(ReadOnlyMemory<byte> data,
            CancellationToken ct)
        {
            ct.ThrowIfCancellationRequested();
            if (Fault) { ++WritesAfterFault; throw new IOException(
                "synthetic session already faulted"); }
            Need(_replyOffset == _reply.Length, "no outstanding USB response");
            ReadOnlySpan<byte> frame = data.Span;
            Need(frame.Length is >= 12 and <= 52, "frame length");
            Need(frame[0] == 0xD5 && frame[1] == 0x16 &&
                frame[2] == 2 && frame[7] == 0, "frame header");
            int n = frame[6];
            Need(frame.Length == n + 12, "USB40 exact frame size");
            Need(BinaryPrimitives.ReadUInt16LittleEndian(frame.Slice(4,2))
                == NextSeq, "monotonic sequence");
            Need(BinaryPrimitives.ReadUInt16LittleEndian(frame.Slice(8,2))
                == 0x1632, "fixed local tag");
            Need(Esp016Usb40Wire.Crc16(frame[..^2]) ==
                BinaryPrimitives.ReadUInt16LittleEndian(frame[^2..]),
                "frame CRC16");
            var op = (Esp016Usb40Operation)frame[3];
            var payload = frame.Slice(10,n);
            byte status = 0;
            ++Requests;
            switch(op)
            {
                case Esp016Usb40Operation.Status:
                    Need(n==0, "status payload");
                    if (_phase == 4)
                        _phase = CompletedRomSteps == 7 ? 5 : 2;
                    else if (_phase == 7)
                        _phase = HasFinalMd5 ? 8 : 6;
                    break;

                case Esp016Usb40Operation.MemBegin:
                    Need(n==0 && _phase==2 &&
                        CompletedRomSteps<7, "MEM_BEGIN phase");
                    _phase=3;
                    break;

                case Esp016Usb40Operation.MemData:
                    Need(n is >=1 and <=40 && _phase==3,
                        "MEM_DATA phase");
                    PendingMem.AddRange(payload.ToArray());
                    if (payload[^1] != 0xC0) status=1;
                    else
                    {
                        ValidateMem(PendingMem.ToArray());
                        PendingMem.Clear();
                        ++CompletedRomSteps;
                        _phase=4;
                    }
                    break;

                case Esp016Usb40Operation.AppPreflight:
                    Need(n is >=1 and <=40 && _phase==5 &&
                        !HasFlashBegin,"preflight phase");
                    PreflightBytes += n;
                    Need(PreflightBytes<=exactApp.Length,"preflight overflow");
                    Need(payload.SequenceEqual(
                        exactApp.Span.Slice(PreflightBytes-n,n)),
                        "exact raw image bytes");
                    _preflight.AppendData(payload);
                    if (PreflightBytes != exactApp.Length) status=1;
                    else
                    {
                        Need(_preflight.GetHashAndReset().AsSpan()
                            .SequenceEqual(SHA256.HashData(exactApp.Span)),
                            "full profile preflight SHA256");
                        _phase=6;
                    }
                    break;

                case Esp016Usb40Operation.FlashData:
                    Need(n is >=1 and <=40 && _phase==6 &&
                        PreflightBytes==exactApp.Length,
                        "FLASH_DATA after exact preflight");
                    PendingFlash.AddRange(payload.ToArray());
                    if(payload[^1] != 0xC0)status=1;
                    else
                    {
                        ValidateFlash(PendingFlash.ToArray());
                        PendingFlash.Clear();
                        ++_flashCommand;
                        _phase=7;
                    }
                    break;

                default: throw new Exception("host sent unknown USB40 op");
            }
            byte[] r=new byte[14];
            r[0]=0xD5;r[1]=0x16;r[2]=2;r[3]=(byte)op;
            r[4]=status;r[5]=checked((byte)_phase);
            BinaryPrimitives.WriteUInt16LittleEndian(r.AsSpan(6,2),NextSeq);
            BinaryPrimitives.WriteUInt16LittleEndian(r.AsSpan(8,2),
                checked((ushort)(NextSeq+1)));
            r[10]=(byte)(_phase==8?2:1);
            BinaryPrimitives.WriteUInt16LittleEndian(r.AsSpan(12,2),
                Esp016Usb40Wire.Crc16(r.AsSpan(0,12)));
            if(CorruptAtFirstFlash && op==Esp016Usb40Operation.FlashData)
            {
                CorruptAtFirstFlash=false;
                r[12]^=0x40;
                Fault=true;
            }
            _reply=r;_replyOffset=0;
            ++NextSeq;
            return ValueTask.CompletedTask;
        }

        public ValueTask<int> ReadAsync(Memory<byte> buffer,
            CancellationToken ct)
        {
            ct.ThrowIfCancellationRequested();
            int count=Math.Min(Math.Min(3,buffer.Length),
                _reply.Length-_replyOffset);
            if(count==0)return ValueTask.FromResult(0);
            _reply.AsSpan(_replyOffset,count).CopyTo(buffer.Span);
            _replyOffset+=count;
            return ValueTask.FromResult(count);
        }

        private static byte[] Decode(byte[] slip)
        {
            Need(slip.Length>=2 && slip[0]==0xC0 &&
                slip[^1]==0xC0,"bounded SLIP");
            return EspRomSlip.DecodeOne(slip);
        }

        private static void Header(ReadOnlySpan<byte> raw,byte op,
            int body)
        {
            Need(raw.Length==body+8 && raw[0]==0 && raw[1]==op &&
                BinaryPrimitives.ReadUInt16LittleEndian(raw.Slice(2,2))
                    ==body,"exact ROM opcode/body length");
        }

        private void ValidateMem(byte[] slip)
        {
            byte[] raw=Decode(slip);
            int step=CompletedRomSteps;
            if(step==0 || step==4)
            {
                Header(raw,5,16);
                uint length=(uint)(step==0?7808:904);
                uint count=(uint)(step==0?3:1);
                uint address=step==0?0x4010D000u:0x3FFFACA8u;
                Need(BinaryPrimitives.ReadUInt32LittleEndian(raw.AsSpan(8,4))
                    ==length,"MEM_BEGIN length");
                Need(BinaryPrimitives.ReadUInt32LittleEndian(raw.AsSpan(12,4))
                    ==count,"MEM_BEGIN count");
                Need(BinaryPrimitives.ReadUInt32LittleEndian(raw.AsSpan(16,4))
                    ==3072,"MEM_BEGIN packet");
                Need(BinaryPrimitives.ReadUInt32LittleEndian(raw.AsSpan(20,4))
                    ==address,"MEM_BEGIN RAM address");
                return;
            }
            if(step==6)
            {
                Header(raw,6,8);
                Need(BinaryPrimitives.ReadUInt32LittleEndian(raw.AsSpan(8,4))
                    ==0,"MEM_END must execute stub");
                Need(BinaryPrimitives.ReadUInt32LittleEndian(raw.AsSpan(12,4))
                    ==0x4010D004u,"MEM_END exact entrypoint");
                return;
            }
            Need(step is 1 or 2 or 3 or 5, "exact seven ROM commands");
            ReadOnlySpan<byte> region=step==5?exactData.Span:exactText.Span;
            int index=step==5?0:step-1;
            int offset=index*3072;
            int n=Math.Min(3072,region.Length-offset);
            Header(raw,7,16+n);
            Need(BinaryPrimitives.ReadUInt32LittleEndian(raw.AsSpan(8,4))
                ==(uint)n,"MEM_DATA body");
            Need(BinaryPrimitives.ReadUInt32LittleEndian(raw.AsSpan(12,4))
                ==(uint)index,"MEM_DATA block seq");
            Need(raw.AsSpan(24,n).SequenceEqual(region.Slice(offset,n)),
                "exact pinned ROM stub segment");
            uint xor=0xEF;
            foreach(byte b in raw.AsSpan(24,n))xor^=b;
            Need(BinaryPrimitives.ReadUInt32LittleEndian(raw.AsSpan(4,4))
                ==xor,"MEM_DATA XOR");
        }

        private void ValidateFlash(byte[] slip)
        {
            byte[] raw=Decode(slip);
            if(_flashCommand==0)
            {
                Header(raw,2,16);
                Need(BinaryPrimitives.ReadUInt32LittleEndian(raw.AsSpan(8,4))
                    ==441360,"FLASH_BEGIN erase size");
                Need(BinaryPrimitives.ReadUInt32LittleEndian(raw.AsSpan(12,4))
                    ==432,"FLASH_BEGIN blocks");
                Need(BinaryPrimitives.ReadUInt32LittleEndian(raw.AsSpan(16,4))
                    ==1024,"FLASH_BEGIN block size");
                Need(BinaryPrimitives.ReadUInt32LittleEndian(raw.AsSpan(20,4))
                    ==0x10000,"FLASH_BEGIN app-only offset");
                HasFlashBegin=true;
                return;
            }
            if(_flashCommand<=432)
            {
                Header(raw,3,1040);
                int block=_flashCommand-1;
                Need(BinaryPrimitives.ReadUInt32LittleEndian(raw.AsSpan(8,4))
                    ==1024,"FLASH_DATA length");
                Need(BinaryPrimitives.ReadUInt32LittleEndian(raw.AsSpan(12,4))
                    ==(uint)block,"FLASH_DATA sequence");
                int start=block*1024;
                int actual=Math.Min(1024,exactApp.Length-start);
                Need(raw.AsSpan(24,actual).SequenceEqual(
                    exactApp.Span.Slice(start,actual)),
                    "exact OPEN_STA432 block");
                for(int i=24+actual;i<24+1024;i++)
                    Need(raw[i]==0xFF,"last block FF pad");
                uint xor=0xEF;
                foreach(byte b in raw.AsSpan(24,1024))xor^=b;
                Need(BinaryPrimitives.ReadUInt32LittleEndian(raw.AsSpan(4,4))
                    ==xor,"FLASH_DATA XOR");
                ++FlashBlocks;
                return;
            }
            if(_flashCommand==433)
            {
                Header(raw,4,4);
                Need(BinaryPrimitives.ReadUInt32LittleEndian(raw.AsSpan(8,4))
                    ==1,"FLASH_END does NOT reboot");
                return;
            }
            Need(_flashCommand==434,"single final MD5");
            Header(raw,0x13,16);
            Need(BinaryPrimitives.ReadUInt32LittleEndian(raw.AsSpan(8,4))
                ==0x10000,"MD5 exact app offset");
            Need(BinaryPrimitives.ReadUInt32LittleEndian(raw.AsSpan(12,4))
                ==441360,"MD5 exact app size");
            HasFinalMd5=true;
        }
    }

    private static async Task Run(ReadOnlyMemory<byte> text,
        ReadOnlyMemory<byte> data, ReadOnlyMemory<byte> app)
    {
        var fake=new SyntheticStm32(text,data,app);
        var chan=new Esp016Usb40Client(fake,0x1632);
        var txn=new Esp016Usb40OpenSta432Transaction(chan,
            text.Span,data.Span,app.Span,maxPolls:3,pollDelayMs:0);
        string result=await txn.ExecuteOnceAsync();
        Need(result=="STM32_REPORTED_APP_ONLY_ON_CHIP_MD5_ACCEPTED_NO_RESET",
            "bounded final report");
        Need(txn.Completed && !txn.Faulted && !chan.Faulted,
            "transaction completed");
        Need(fake.CompletedRomSteps==7 && fake.FlashBlocks==432 &&
            fake.PreflightBytes==441360 && fake.HasFlashBegin &&
            fake.HasFinalMd5 && fake.WritesAfterFault==0,
            "exact seven ROM and 432 app commands");
        Console.WriteLine("ESP016_USB40_OPENSTA432_SYNTHETIC_7_ROM_432_APP:PASS");
        try { await txn.ExecuteOnceAsync(); }
        catch(InvalidOperationException) { Console.WriteLine(
            "ESP016_USB40_OPENSTA432_REPLAY_DENIED:PASS"); return; }
        throw new Exception("one-shot upload replay allowed");
    }

    private static async Task RunBadCrc(ReadOnlyMemory<byte> text,
        ReadOnlyMemory<byte> data, ReadOnlyMemory<byte> app)
    {
        var fake=new SyntheticStm32(text,data,app) {
            CorruptAtFirstFlash=true
        };
        var chan=new Esp016Usb40Client(fake,0x1632);
        var txn=new Esp016Usb40OpenSta432Transaction(chan,
            text.Span,data.Span,app.Span,maxPolls:3,pollDelayMs:0);
        try { await txn.ExecuteOnceAsync(); }
        catch(InvalidOperationException)
        {
            Need(txn.Faulted && chan.Faulted && !txn.Completed &&
                fake.HasFlashBegin && fake.FlashBlocks==0 &&
                fake.WritesAfterFault==0,"CRC failure prevents replay");
            Console.WriteLine(
                "ESP016_USB40_OPENSTA432_CRC_FAIL_CLOSED:PASS");
            return;
        }
        throw new Exception("corrupt response accepted");
    }


    /// <summary>
    /// Host must not race two independent one-shot transactions, even
    /// when the first Status USB write has not completed yet.
    /// </summary>
    private sealed class GatedTransport : IDeviceTransport
    {
        public string Locator => "SYNTHETIC_BLOCKED_FIRST_WRITE";
        private readonly TaskCompletionSource<bool> _entered = new(
            TaskCreationOptions.RunContinuationsAsynchronously);
        private readonly TaskCompletionSource<bool> _release = new(
            TaskCreationOptions.RunContinuationsAsynchronously);
        public Task Entered => _entered.Task;
        public int Writes;
        public void Release() => _release.TrySetResult(true);

        public async ValueTask WriteAsync(ReadOnlyMemory<byte> frame,
            CancellationToken cancellationToken)
        {
            ++Writes;
            _entered.TrySetResult(true);
            await _release.Task.WaitAsync(cancellationToken);
        }

        public ValueTask<int> ReadAsync(Memory<byte> buffer,
            CancellationToken cancellationToken) =>
            throw new IOException("synthetic USB reply transport uncertainty");

        public ValueTask DisposeAsync() => ValueTask.CompletedTask;
    }

    private static async Task RunConcurrent(ReadOnlyMemory<byte> text,
        ReadOnlyMemory<byte> data, ReadOnlyMemory<byte> app)
    {
        var fake = new GatedTransport();
        var client = new Esp016Usb40Client(fake, 0x1632);
        var txn = new Esp016Usb40OpenSta432Transaction(
            client, text.Span, data.Span, app.Span,
            maxPolls: 3, pollDelayMs: 0);
        Task<string> first = txn.ExecuteOnceAsync();
        await fake.Entered; // First USB Status write still in flight.
        bool denied = false;
        try { await txn.ExecuteOnceAsync(); }
        catch (InvalidOperationException) { denied = true; }
        Need(denied && txn.Started && !txn.Completed &&
            fake.Writes == 1, "concurrent one-shot start denied");
        fake.Release();
        try { await first; }
        catch (IOException)
        {
            Need(txn.Faulted && client.Faulted &&
                fake.Writes == 1, "first uncertain write terminal");
            Console.WriteLine(
                "ESP016_USB40_OPENSTA432_CONCURRENT_START_FAIL_CLOSED:PASS");
            return;
        }
        throw new Exception("first uncertain USB write accepted");
    }

    public static async Task<int> Main(string[] args)
    {
        if(args.Length!=3 || !args.All(File.Exists))
            throw new ArgumentException(
                "usage: <exact pinned stock text7808> <data904> <OPEN_STA432 441360B>");
        byte[] text=File.ReadAllBytes(args[0]);
        byte[] data=File.ReadAllBytes(args[1]);
        byte[] app=File.ReadAllBytes(args[2]);
        Need(text.Length==7808 && data.Length==904 &&
            app.Length==441360,"exact asset lengths");
        // Both positive and injected-negative runs are entirely synthetic.
        await Run(text,data,app);
        await RunBadCrc(text,data,app);
        await RunConcurrent(text,data,app);
        Console.WriteLine("ESP016_USB40_UPLOAD_OFFLINE_ASSERTIONS="+_checks+
            ":PASS_NO_DEVICE");
        return 0;
    }
}
