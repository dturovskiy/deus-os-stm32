using System.Buffers.Binary;
using DeusOs.Control.Core;

static class Esp016Usb40Offline
{
    private static int _passed;
    private static void Check(bool ok, string label)
    {
        if (!ok) throw new Exception("ESP016_USB40_TEST_FAIL:" + label);
    }
    private static void Pass(string label)
    {
        ++_passed;
        Console.WriteLine("ESP016_USB40=" + label + ":PASS");
    }
    private static void MustReject(string label, Action action)
    {
        try { action(); }
        catch (ArgumentException) { Pass(label); return; }
        catch (InvalidOperationException) { Pass(label); return; }
        throw new Exception("ESP016_USB40_FAILED_OPEN:" + label);
    }
    private static byte[] Reply(Esp016Usb40Operation op, ushort seq,
        byte status = 0, byte phase = 2, byte flags = 1)
    {
        byte[] r = new byte[14];
        r[0] = 0xD5; r[1] = 0x16; r[2] = 2; r[3] = (byte)op;
        r[4] = status; r[5] = phase;
        BinaryPrimitives.WriteUInt16LittleEndian(r.AsSpan(6), seq);
        BinaryPrimitives.WriteUInt16LittleEndian(r.AsSpan(8),
            (ushort)(seq + 1));
        r[10] = flags;
        BinaryPrimitives.WriteUInt16LittleEndian(r.AsSpan(12),
            Esp016Usb40Wire.Crc16(r.AsSpan(0, 12)));
        return r;
    }
    private static void Codec()
    {
        var ops = new [] {
            Esp016Usb40Operation.Status, Esp016Usb40Operation.MemBegin,
            Esp016Usb40Operation.MemData,
            Esp016Usb40Operation.AppPreflight,
            Esp016Usb40Operation.FlashData };
        foreach (var op in ops)
        {
            int n = op is Esp016Usb40Operation.Status or
                Esp016Usb40Operation.MemBegin ? 0 : 40;
            byte[] payload = Enumerable.Range(0,n)
                .Select(i => (byte)i).ToArray();
            byte[] frame=Esp016Usb40Wire.EncodeRequest(
                op,1,0x1601,payload);
            Check(frame.Length==12+n,op+" length");
            Check(frame[0]==0xD5&&frame[1]==0x16&&frame[2]==2,
                op+" header");
            Check(frame[3]==(byte)op && frame[6]==n && frame[7]==0,
                op+" operation");
            Check(BinaryPrimitives.ReadUInt16LittleEndian(
                frame.AsSpan(4))==1,op+" seq");
            Check(BinaryPrimitives.ReadUInt16LittleEndian(
                frame.AsSpan(8))==0x1601,op+" tag");
            Check(frame.AsSpan(10,n).SequenceEqual(payload),
                op+" body");
            Check(BinaryPrimitives.ReadUInt16LittleEndian(
                frame.AsSpan(10+n)) ==
                Esp016Usb40Wire.Crc16(frame.AsSpan(0,10+n)),
                op+" CRC");
        }
        Pass("ALL_FIVE_OPS_EXACT_FRAME_CRC");
        MustReject("SEQUENCE_ZERO_DENIED",()=>
            Esp016Usb40Wire.EncodeRequest(Esp016Usb40Operation.Status,0,
                0x1601,[]));
        MustReject("SEQUENCE_WRAP_DENIED",()=>
            Esp016Usb40Wire.EncodeRequest(Esp016Usb40Operation.Status,
                ushort.MaxValue,0x1601,[]));
        MustReject("ZERO_TAG_DENIED",()=>
            Esp016Usb40Wire.EncodeRequest(Esp016Usb40Operation.Status,1,
                0,[]));
        MustReject("HOST_OPEN_NOT_SUPPORTED",()=>
            Esp016Usb40Wire.EncodeRequest((Esp016Usb40Operation)0x05,
                1,0x1601,[]));
        MustReject("STATUS_WITH_PAYLOAD_DENIED",()=>
            Esp016Usb40Wire.EncodeRequest(Esp016Usb40Operation.Status,
                1,0x1601,[0x01]));
        MustReject("DATA_EMPTY_DENIED",()=>
            Esp016Usb40Wire.EncodeRequest(Esp016Usb40Operation.MemData,
                1,0x1601,[]));
        MustReject("PAYLOAD_41_DENIED",()=>
            Esp016Usb40Wire.EncodeRequest(Esp016Usb40Operation.FlashData,
                1,0x1601,new byte[41]));
        byte[] ok=Reply(Esp016Usb40Operation.Status,3);
        var result=Esp016Usb40Wire.DecodeReply(
            ok,Esp016Usb40Operation.Status,3);
        Check(result.NextSequence==4 && result.SessionPhase==2 &&
            result.Status==0, "reply fields");
        Pass("REPLY_STRICT_DECODE_PASS");
        void Mutate(int index,byte value,string name)
        {
            var bad=(byte[])ok.Clone();
            bad[index]=value;
            MustReject(name,()=>Esp016Usb40Wire.DecodeReply(
                bad,Esp016Usb40Operation.Status,3));
        }
        Mutate(0,0xAA,"REPLY_MAGIC");
        Mutate(2,1,"REPLY_VERSION");
        Mutate(3,0x23,"REPLY_OPCODE");
        Mutate(4,2,"REPLY_STATUS");
        Mutate(5,10,"REPLY_PHASE");
        Mutate(6,4,"REPLY_SEQUENCE");
        Mutate(8,5,"REPLY_NEXT_SEQUENCE");
        Mutate(10,3,"REPLY_FLAGS");
        Mutate(11,1,"REPLY_RESERVED");
        Mutate(12,0,"REPLY_CRC16");
        MustReject("REPLY_TRUNCATED",()=>
            Esp016Usb40Wire.DecodeReply(ok.AsSpan(0,13),
                Esp016Usb40Operation.Status,3));
    }

    private sealed class SimTransport : IDeviceTransport
    {
        public string Locator=>"synthetic-no-device";
        public readonly List<byte[]> Writes = [];
        public int BadReply;
        public bool ThrowWrite;
        public int MaxReadPart=5;
        private byte[]? _reply;
        private int _cursor;
        public ValueTask WriteAsync(ReadOnlyMemory<byte> bytes,
            CancellationToken ct)
        {
            ct.ThrowIfCancellationRequested();
            if(ThrowWrite)throw new IOException("synthetic write error");
            var b=bytes.ToArray();
            Writes.Add(b);
            var op=(Esp016Usb40Operation)b[3];
            ushort seq=BinaryPrimitives.ReadUInt16LittleEndian(b.AsSpan(4));
            _reply=Reply(op,seq);
            _cursor=0;
            if(BadReply==1) _reply[12] ^= 1;
            if(BadReply==2) Array.Resize(ref _reply,17);
            if(BadReply==3) _reply=[];
            return ValueTask.CompletedTask;
        }
        public ValueTask<int> ReadAsync(Memory<byte> buffer,
            CancellationToken ct)
        {
            ct.ThrowIfCancellationRequested();
            Check(_reply!=null,"response not armed");
            int size=Math.Min(Math.Min(buffer.Length,MaxReadPart),
                _reply!.Length-_cursor);
            if(size>0) _reply.AsSpan(_cursor,size).CopyTo(buffer.Span);
            _cursor+=size;
            return ValueTask.FromResult(size);
        }
        public ValueTask DisposeAsync()=>ValueTask.CompletedTask;
    }
    private static async Task Transport()
    {
        var t=new SimTransport();
        var client=new Esp016Usb40Client(t,0x1601);
        var r=await client.RequestOnceAsync(
            Esp016Usb40Operation.Status,ReadOnlyMemory<byte>.Empty);
        Check(r.Sequence==1 && r.NextSequence==2 &&
            t.Writes.Count==1&&!client.Faulted,"first");
        r=await client.RequestOnceAsync(Esp016Usb40Operation.MemData,
            new byte[]{1,2,3});
        Check(r.Sequence==2&&t.Writes.Count==2&&!client.Faulted,
            "second");
        Pass("SPLIT_REPLY_EXACT_ONE_INFLIGHT");
        var failing=new SimTransport{BadReply=1};
        var c=new Esp016Usb40Client(failing,0x1601);
        try{await c.RequestOnceAsync(
            Esp016Usb40Operation.Status,ReadOnlyMemory<byte>.Empty);}
        catch(InvalidOperationException){}
        Check(c.Faulted && failing.Writes.Count==1,"bad CRC faults");
        MustReject("INVALID_CRC_NO_REPLAY",()=>c.RequestOnceAsync(
            Esp016Usb40Operation.Status,ReadOnlyMemory<byte>.Empty)
            .GetAwaiter().GetResult());
        Check(failing.Writes.Count==1,"no repeat");
        foreach(int fault in new[]{2,3})
        {
            var bad=new SimTransport{BadReply=fault,MaxReadPart=64};
            var cc=new Esp016Usb40Client(bad,0x1601);
            try{await cc.RequestOnceAsync(
                Esp016Usb40Operation.Status,ReadOnlyMemory<byte>.Empty);}
            catch(InvalidOperationException){}
            Check(cc.Faulted&&bad.Writes.Count==1,
                "surplus or zero faults");
        }
        Pass("SHORT_SURPLUS_AND_CLOSED_FAULT_STICKY");
        var write=new SimTransport{ThrowWrite=true};
        var wc=new Esp016Usb40Client(write,0x1601);
        try{await wc.RequestOnceAsync(Esp016Usb40Operation.Status,
                ReadOnlyMemory<byte>.Empty);}
        catch(IOException){}
        Check(wc.Faulted && write.Writes.Count==0,
            "write uncertainty latched");
        Pass("WRITE_ERROR_STICKY_NO_RETRY");
        var ct=new CancellationTokenSource();
        ct.Cancel();
        var cancelled=new Esp016Usb40Client(new SimTransport(),0x1601);
        try{await cancelled.RequestOnceAsync(
            Esp016Usb40Operation.Status,ReadOnlyMemory<byte>.Empty,
            ct.Token);}
        catch(OperationCanceledException){}
        Check(cancelled.Faulted,"cancellation sticky");
        Pass("CANCEL_STICKY_NO_DEVICE");
    }
    public static async Task<int> Main()
    {
        Codec();
        await Transport();
        Console.WriteLine("ESP016_USB40_OFFLINE_CASES="+_passed+":PASS");
        return 0;
    }
}
