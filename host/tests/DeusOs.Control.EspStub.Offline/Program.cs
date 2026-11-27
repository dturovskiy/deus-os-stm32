using DeusOs.Control.Core;
using System.Buffers.Binary;
using System.Security.Cryptography;
using System.Text.Json;

internal static class StubNativeOfflineTests
{
    private static int passed;
    private static byte[] text = [], data = [];
    private static void Ensure(bool b,string why)
    {
        if(!b)throw new Exception("STUB_NATIVE_TEST_FAIL:"+why);
    }
    private static void Pass(string label)
    {
        Console.WriteLine("STUB_RAM_PROTOCOL="+label+":PASS");
        ++passed;
    }
    private static void Reject(string label,Action action,Esp8266PinnedStubUploadGate? g=null)
    {
        try{action();}
        catch(InvalidOperationException)
        {
            if(g is not null)Ensure(g.Faulted,label+" poison");
            Pass(label);return;
        }
        throw new Exception("STUB_NATIVE_TEST_UNSAFE_ACCEPT:"+label);
    }
    private static Esp8266PinnedStubUploadGate Gate() => new(text,data);
    private static byte[] RomSync() =>
        EspRomSlip.Encode([1,8,2,0,0,0,0,0,0,0]);
    private static byte[] Ack(byte op) =>
        EspRomSlip.Encode([1,op,2,0,0,0,0,0,0,0]);
    private static byte[] Ohai() =>
        EspRomSlip.Encode([(byte)'O',(byte)'H',(byte)'A',(byte)'I']);
    private static byte Op(int n) => n switch
    {
        0 or 4 => 5, 6 => 6, _ => 7
    };
    private static uint U32(ReadOnlySpan<byte> p,int o) =>
        BinaryPrimitives.ReadUInt32LittleEndian(p.Slice(o,4));

    private static void VerifyCommand(int index,byte[] command)
    {
        var decoded=EspRomSlip.DecodeOne(command);
        Ensure(decoded.Length <= EspRomSlip.MaxPacketBytes,
            "per-packet ROM cap");
        Ensure(decoded[0]==0 && decoded[1]==Op(index),"opcode");
        Ensure(BinaryPrimitives.ReadUInt16LittleEndian(decoded.AsSpan(2,2))==
            decoded.Length-8,"declared outgoing length");
        if(index==0 || index==4)
        {
            Ensure(decoded.Length==24,"begin payload");
            Ensure(U32(decoded,8)==(index==0?7808u:904u),"segment length");
            Ensure(U32(decoded,12)==(index==0?3u:1u),"block counts");
            Ensure(U32(decoded,16)==3072u,"ROM request smaller block");
            Ensure(U32(decoded,20)==(index==0?0x4010D000u:0x3FFFACA8u),"ROM mapping");
        }
        else if(index==6)
        {
            Ensure(decoded.Length==16 && U32(decoded,8)==0 &&
                U32(decoded,12)==0x4010D004,"memend execution entry");
        }
        else
        {
            int chunk=index is 1 or 2 or 3 ? index-1 : 0;
            byte[] segment=index==5?data:text;
            int expectedLen=Math.Min(3072,segment.Length-chunk*3072);
            Ensure(decoded.Length==24+expectedLen,"DATA exact lengths");
            Ensure(U32(decoded,8)==expectedLen && U32(decoded,12)==(uint)chunk,
                "MEM_DATA len/seq");
            Ensure(U32(decoded,16)==0 && U32(decoded,20)==0,
                "MEM_DATA reserved zero");
            Ensure(decoded.AsSpan(24).SequenceEqual(
                segment.AsSpan(chunk*3072,expectedLen)),"exact pinned stub data");
            uint checksum=0xEF;
            foreach(var b in segment.AsSpan(chunk*3072,expectedLen))
                checksum^=b;
            Ensure(U32(decoded,4)==checksum,"RAM block XOR");
        }
        foreach(var frag in Esp8266AppOnlyFlashGate.SplitForUsb(command))
            Ensure(frag.Length is >=1 and <=40,"USB fragment bounded40");
    }
    private static void AcceptEightSync(Esp8266PinnedStubUploadGate g)
    {
        for (int i=0;i<8;i++)
            g.AcceptRomSync(RomSync());
        Ensure(g.RomSyncReplies==8,"exactly 8 ROM sync responses");
    }
    private static void Full(bool memEndAck)
    {
        using var g=Gate();
        AcceptEightSync(g);
        for(int i=0;i<Esp8266PinnedStubUploadGate.CommandCount;i++)
        {
            var command=g.NextRomMemCommand();
            VerifyCommand(i,command);
            if(i!=6 || memEndAck)g.AcceptRomAck(Ack(Op(i)));
        }
        g.AcceptStubOhai(Ohai());
        Ensure(g.Complete && !g.Faulted && g.AcknowledgedSteps==7,
            "RAM stub OHAI completion");
    }
    private static void BeforeMemEnd(Esp8266PinnedStubUploadGate g)
    {
        AcceptEightSync(g);
        for(int i=0;i<6;i++)
        {
            g.NextRomMemCommand();g.AcceptRomAck(Ack(Op(i)));
        }
    }
    public static int Main(string[] args)
    {
        Ensure(args.Length==1 && File.Exists(args[0]),"pinned esptool stub path");
        using(var json=JsonDocument.Parse(File.ReadAllText(args[0])))
        {
            var root=json.RootElement;
            text=Convert.FromBase64String(root.GetProperty("text").GetString()!);
            data=Convert.FromBase64String(root.GetProperty("data").GetString()!);
            Ensure(root.GetProperty("text_start").GetUInt32()==
                Esp8266PinnedStubUploadGate.TextAddress,"text start");
            Ensure(root.GetProperty("data_start").GetUInt32()==
                Esp8266PinnedStubUploadGate.DataAddress,"data start");
            Ensure(root.GetProperty("entry").GetUInt32()==
                Esp8266PinnedStubUploadGate.Entry,"entry");
        }
        Ensure(text.Length==7808 && data.Length==904,"segment sizes");
        Ensure(Convert.ToHexString(SHA256.HashData(text)).ToLowerInvariant()==
            Esp8266PinnedStubUploadGate.TextSha256,"pinned text");
        Ensure(Convert.ToHexString(SHA256.HashData(data)).ToLowerInvariant()==
            Esp8266PinnedStubUploadGate.DataSha256,"pinned data");
        Pass("EXACT_DEBIAN_STUB_8266_BYTES_AND_ENTRY_SHA");

        Full(memEndAck:true);
        Pass("FULL_7_ROM_MEM_STEPS_WITH_MEMEND_ACK_AND_OHAI");
        Full(memEndAck:false);
        Pass("ROM_MEMEND_ACK_MAY_DROP_BUT_OHAI_IS_REQUIRED");

        using(var g=Gate())
            Reject("NOT_SYNCED_CANNOT_UPLOAD_RAM",
                ()=>g.NextRomMemCommand(),g);
        using(var g=Gate())
            Reject("MALFORMED_SYNC_DENIED",
                ()=>g.AcceptRomSync(EspRomSlip.Encode([1,7,2,0,0,0,0,0,0,0])),g);
        using(var g=Gate())
        {
            g.AcceptRomSync(RomSync());
            Reject("PREMATURE_MEM_BEFORE_ALL_8_SYNC_REPLIES",
                ()=>g.NextRomMemCommand(),g);
        }
        using(var g=Gate())
        {
            AcceptEightSync(g);
            Reject("EXTRA_NINTH_ROM_SYNC_DENIED",
                ()=>g.AcceptRomSync(RomSync()),g);
        }
        using(var g=Gate())
        {
            AcceptEightSync(g);
            g.NextRomMemCommand();
            Reject("MEM_BEGIN_TX_REPLAY_DENIED",()=>g.NextRomMemCommand(),g);
        }
        using(var g=Gate())
        {
            AcceptEightSync(g);
            g.NextRomMemCommand();
            Reject("WRONG_MEM_ACK_OPCODE_DENIED",()=>g.AcceptRomAck(Ack(7)),g);
        }
        using(var g=Gate())
        {
            AcceptEightSync(g);
            g.NextRomMemCommand();
            Reject("ROM_MEM_ERROR_STATUS_DENIED",()=>
                g.AcceptRomAck(EspRomSlip.Encode([1,5,2,0,0,0,0,0,1,4])),g);
        }
        using(var g=Gate())
        {
            AcceptEightSync(g);
            g.NextRomMemCommand();
            Reject("ROM_MEM_REPLY_DECLARED_LENGTH_MISMATCH",()=>
                g.AcceptRomAck(EspRomSlip.Encode([1,5,3,0,0,0,0,0,0,0])),g);
        }
        using(var g=Gate())
        {
            BeforeMemEnd(g);
            Reject("PREMATURE_STUB_OHAI_DENIED",()=>g.AcceptStubOhai(Ohai()),g);
        }
        using(var g=Gate())
        {
            BeforeMemEnd(g);
            g.NextRomMemCommand();
            g.AcceptRomAck(Ack(6));
            Reject("DUPLICATE_MEMEND_ACK_DENIED",()=>g.AcceptRomAck(Ack(6)),g);
        }
        using(var g=Gate())
        {
            BeforeMemEnd(g);
            g.NextRomMemCommand();
            Reject("WRONG_STUB_OHAI_DENIED",()=>g.AcceptStubOhai(
                EspRomSlip.Encode([(byte)'B',(byte)'A',(byte)'D'])),g);
        }
        using(var g=Gate())
        {
            BeforeMemEnd(g);
            g.NextRomMemCommand();
            g.AbortUncertain();
            Reject("MEMEND_TIMEOUT_NEVER_AUTO_RETRY",()=>g.NextRomMemCommand(),g);
        }
        using(var g=Gate())
        {
            AcceptEightSync(g);
            g.NextRomMemCommand();
            g.AbortUncertain();
            Reject("USB_INTERRUPTED_RAM_UPLOAD_STICKY",()=>
                g.AcceptRomAck(Ack(5)),g);
        }
        {
            var bad=(byte[])text.Clone();bad[5000]^=1;
            Reject("STUB_TEXT_CORRUPTION_REJECTED",()=>
            {using var g=new Esp8266PinnedStubUploadGate(bad,data);});
        }
        {
            var bad=(byte[])data.Clone();bad[300]^=1;
            Reject("STUB_DATA_CORRUPTION_REJECTED",()=>
            {using var g=new Esp8266PinnedStubUploadGate(text,bad);});
        }
        Console.WriteLine("ESP016_PINNED_8266_STUB_ROM_UPLOAD_NATIVE_OFFLINE="+
            passed+"/18 PASS_NO_USB_UART_GPIO_ROM_FLASH_RF");
        return 0;
    }
}
