using System.Buffers.Binary;
using System.Security.Cryptography;
using DeusOs.Control.Core;

static class AppFlashGateOffline
{
    private static int passed;
    private static void Ok(bool condition,string name)
    {
        if(!condition) throw new Exception("ESP_APP_FLASH_GUARD_TEST_FAIL:"+name);
    }
    private static void Pass(string name)
    {
        Console.WriteLine("APP_FLASH_GUARD="+name+":PASS");
        ++passed;
    }
    private static byte[] Reply(byte opcode, ReadOnlySpan<byte> extra=default,
        byte status=0, byte reason=0)
    {
        var raw=new byte[8+extra.Length+2];
        raw[0]=1;raw[1]=opcode;
        BinaryPrimitives.WriteUInt16LittleEndian(raw.AsSpan(2,2),
            (ushort)(extra.Length+2));
        extra.CopyTo(raw.AsSpan(8));
        raw[^2]=status;raw[^1]=reason;
        return EspRomSlip.Encode(raw);
    }
    private static void Reject(string name,Action action, Esp8266AppOnlyFlashGate? gate=null)
    {
        try { action(); }
        catch (InvalidOperationException)
        {
            if(gate is not null) Ok(gate.Faulted,name+" faulted");
            Pass(name);
            return;
        }
        throw new Exception("ESP_APP_FLASH_GUARD_FAILED_OPEN:"+name);
    }
    private static byte[] Decode(byte[] encoded) => EspRomSlip.DecodeOne(encoded);

    public static int Main(string[] args)
    {
        Ok(args.Length==1 && File.Exists(args[0]),"candidate path required");
        byte[] img=File.ReadAllBytes(args[0]);
        Ok(img.Length==Esp8266AppOnlyFlashGate.ImageBytes,"image size");
        using(var full=new Esp8266AppOnlyFlashGate(img))
        {
            Ok(full.AcceptedBlocks==0 && !full.Completed,"new state");
            var begin=Decode(full.BeginAppOnly());
            Ok(begin[0]==0 && begin[1]==2 && begin.Length==24,"flash begin opcode");
            Ok(BinaryPrimitives.ReadUInt32LittleEndian(begin.AsSpan(8,4))==
                Esp8266AppOnlyFlashGate.ImageBytes,"erase span");
            Ok(BinaryPrimitives.ReadUInt32LittleEndian(begin.AsSpan(12,4))==
                Esp8266AppOnlyFlashGate.BlockCount,"number of blocks");
            Ok(BinaryPrimitives.ReadUInt32LittleEndian(begin.AsSpan(16,4))==
                Esp8266AppOnlyFlashGate.WriteBlockBytes,"block bytes");
            Ok(BinaryPrimitives.ReadUInt32LittleEndian(begin.AsSpan(20,4))==
                Esp8266AppOnlyFlashGate.AppOffset,"app only offset");
            full.AcceptSlipReply(Reply(2));
            Pass("ONLY_APP_OFFSET_0X10000_FLASH_BEGIN");

            var chunks=Esp8266AppOnlyFlashGate.SplitForUsb(begin).ToArray();
            Ok(chunks.Length==1 && chunks[0].Length<=40,"start command USB chunks");
            Pass("USB_TX_CHUNKS_MAX40");
            long totalUsbChunks=chunks.Length;
            var padded=0;
            for(int idx=0;idx<Esp8266AppOnlyFlashGate.BlockCount;idx++)
            {
                byte[] wire=full.NextDataBlock();
                byte[] packet=Decode(wire);
                Ok(packet.Length==8+16+1024 && packet[0]==0 && packet[1]==3,
                    "DATA opcode length");
                int seq=(int)BinaryPrimitives.ReadUInt32LittleEndian(packet.AsSpan(12,4));
                Ok(seq==idx,"block sequence monotonic");
                Ok(BinaryPrimitives.ReadUInt32LittleEndian(packet.AsSpan(8,4))==
                    1024,"block length repeated");
                int start=idx*1024;
                int real=Math.Min(1024,img.Length-start);
                Ok(packet.AsSpan(24,real).SequenceEqual(img.AsSpan(start,real)),
                    "block equals exact trusted image");
                if(real<1024)
                {
                    Ok(packet.AsSpan(24+real,1024-real).ToArray().All(b=>b==0xFF),
                        "last block pad");
                    padded+=1024-real;
                }
                uint xor=0xEF;
                foreach(byte b in packet.AsSpan(24,1024)) xor^=b;
                Ok(BinaryPrimitives.ReadUInt32LittleEndian(packet.AsSpan(4,4))==xor,
                    "checksum");
                foreach(var frag in Esp8266AppOnlyFlashGate.SplitForUsb(wire))
                {
                    Ok(frag.Length is >=1 and <=40,"USB fragment length");
                    totalUsbChunks++;
                }
                full.AcceptSlipReply(Reply(3));
                Ok(full.AcceptedBlocks==idx+1,"ack index progress");
            }
            Pass("ALL_427_SOURCE_IMAGE_BLOCKS_SEQ_XOR_AND_FF_PAD");
            Ok(full.AcceptedBlocks==427 && padded==800,"last pad");
            var end=Decode(full.EndWithoutReboot());
            Ok(end[1]==4 && BinaryPrimitives.ReadUInt32LittleEndian(
                end.AsSpan(8,4))==1u,"end must not reboot");
            full.AcceptSlipReply(Reply(4));
            Pass("FLASH_END_WITHOUT_ESP_REBOOT");

            var md5Request=Decode(full.RequestOnChipMd5());
            Ok(md5Request[1]==0x13 && md5Request.Length==24,"md5 opcode");
            Ok(BinaryPrimitives.ReadUInt32LittleEndian(md5Request.AsSpan(8,4))==
                Esp8266AppOnlyFlashGate.AppOffset,"md5 restricted start");
            Ok(BinaryPrimitives.ReadUInt32LittleEndian(md5Request.AsSpan(12,4))==
                img.Length,"md5 exact image bytes");
            var md5=MD5.HashData(img);
            full.AcceptSlipReply(Reply(0x13,md5));
            Ok(full.Completed && !full.Faulted,"md5 completed");
            Pass("INDEPENDENT_MD5_RESPONSE_FINAL_GATE_MOCK");
            Ok(totalUsbChunks>10000 && totalUsbChunks<16000 &&
               totalUsbChunks+2<65535,"bridge sequence width");
            Console.WriteLine("USB40_CHUNKS_SIMULATED="+totalUsbChunks);
            Pass("USB40_CHUNKS_WITHIN_16BIT_BRIDGE_SEQUENCE");
            Reject("COMPLETED_TRANSACTION_NO_REPLAY",()=>full.BeginAppOnly(),full);
        }

        using(var g=new Esp8266AppOnlyFlashGate(img))
            Reject("UNAUTHORIZED_SKIP_FLASH_BEGIN",()=>g.NextDataBlock(),g);
        using(var g=new Esp8266AppOnlyFlashGate(img))
        {
            g.BeginAppOnly();
            Reject("BEGIN_REPLAY_BEFORE_REPLY",()=>g.BeginAppOnly(),g);
        }
        using(var g=new Esp8266AppOnlyFlashGate(img))
        {
            g.BeginAppOnly();
            Reject("WRONG_REPLY_OPCODE",()=>g.AcceptSlipReply(Reply(3)),g);
        }
        using(var g=new Esp8266AppOnlyFlashGate(img))
        {
            g.BeginAppOnly();
            Reject("ESP_STATUS_ERROR",()=>g.AcceptSlipReply(Reply(2,status:1,reason:9)),g);
        }
        using(var g=new Esp8266AppOnlyFlashGate(img))
        {
            g.BeginAppOnly();
            Reject("REPLY_MALFORMED_SLIP",()=>g.AcceptSlipReply([1,2,3]),g);
        }
        using(var g=new Esp8266AppOnlyFlashGate(img))
        {
            g.BeginAppOnly();g.AcceptSlipReply(Reply(2));
            g.NextDataBlock();
            Reject("MISSING_ACK_NEXT_BLOCK_DENIED",()=>g.NextDataBlock(),g);
        }
        using(var g=new Esp8266AppOnlyFlashGate(img))
        {
            g.BeginAppOnly();g.AcceptSlipReply(Reply(2));
            g.NextDataBlock();g.AcceptSlipReply(Reply(3));
            Reject("DUPLICATE_DATA_ACK_DENIED",()=>g.AcceptSlipReply(Reply(3)),g);
        }
        using(var g=new Esp8266AppOnlyFlashGate(img))
        {
            g.BeginAppOnly();g.AcceptSlipReply(Reply(2));
            g.AbortUncertain();
            Ok(g.RecoveryDisposition.StartsWith("HOLD_ESP_ROM"),"uncertainty disposition");
            Reject("AMBIGUITY_STICKY_NO_AUTO_RESTART",()=>g.NextDataBlock(),g);
        }
        using(var g=new Esp8266AppOnlyFlashGate(img))
        {
            g.BeginAppOnly();g.AcceptSlipReply(Reply(2));
            Reject("PREMATURE_ONCHIP_MD5_DENIED",()=>g.RequestOnChipMd5(),g);
        }
        {
            byte[] wrong=(byte[])img.Clone();wrong[1999]^=1;
            Reject("CANDIDATE_SHA_TAMPER_REJECTED",
                ()=>{using var no=new Esp8266AppOnlyFlashGate(wrong);});
        }
        {
            byte[] wrong=img.AsSpan(0,img.Length-1).ToArray();
            Reject("TRUNCATED_CANDIDATE_REJECTED",
                ()=>{using var no=new Esp8266AppOnlyFlashGate(wrong);});
        }
        using(var g=new Esp8266AppOnlyFlashGate(img))
        {
            g.BeginAppOnly();
            var bad=Decode(Reply(2));
            bad[2]=3; // status payload really 2 bytes; deny claimed length 3
            Reject("STUB_REPLY_DECLARED_LENGTH_MISMATCH",
                ()=>g.AcceptSlipReply(EspRomSlip.Encode(bad)),g);
        }
        using(var g=new Esp8266AppOnlyFlashGate(img))
        {
            g.BeginAppOnly();g.AcceptSlipReply(Reply(2));
            for(int i=0;i<Esp8266AppOnlyFlashGate.BlockCount;i++)
            {
                g.NextDataBlock();g.AcceptSlipReply(Reply(3));
            }
            g.EndWithoutReboot();g.AcceptSlipReply(Reply(4));
            g.RequestOnChipMd5();
            var bad=MD5.HashData(img);bad[0]^=1;
            Reject("ON_CHIP_MD5_MISMATCH_FAILS_CLOSED",
                ()=>g.AcceptSlipReply(Reply(0x13,bad)),g);
            Ok(g.RecoveryDisposition.StartsWith("HOLD_ESP_ROM"),
               "MD5 mismatch never auto reboots");
        }
        Console.WriteLine("ESP016_APP_ONLY_FLASH_GUARD_NATIVE_OFFLINE="+
            passed+"/20 PASS_NO_HARDWARE_NO_FLASH_NO_RF");
        SmallReplyTests.Run();
        return 0;
    }
}
