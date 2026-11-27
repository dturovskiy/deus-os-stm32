using DeusOs.Control.Core;

static class SmallReplyTests
{
    private static int passed;
    private static void Check(bool value,string message)
    {
        if (!value) throw new Exception("SMALL_REPLY_TEST_FAIL:"+message);
    }
    private static void Pass(string label)
    {
        Console.WriteLine("ESP_ROM_SMALL_REPLY="+label+":PASS");
        ++passed;
    }
    private static void Reject(string label, Action action,
        Esp8266SmallReplyFramer f)
    {
        try { action(); }
        catch (InvalidOperationException)
        {
            Check(f.Faulted,label+" must latch uncertainty");
            Pass(label);
            return;
        }
        throw new Exception("SMALL_REPLY_ACCEPTED_BAD:"+label);
    }
    private static byte[] One(ReadOnlySpan<byte> bytes) =>
        EspRomSlip.Encode(bytes);
    private static void FeedOneByteAtATime(Esp8266SmallReplyFramer f,
        ReadOnlySpan<byte> bytes)
    {
        for(int i=0;i<bytes.Length;i++)
            Check(f.Feed(bytes.Slice(i,1))==(i==bytes.Length-1),
                  "fragment completion");
    }
    public static void Run()
    {
        var raw=new byte[]{1,0x13,18,0,0,0,0,0,0xC0,0xDB,2,3,4,5,6,7,
            8,9,10,11,12,13,14,15,0,0};
        var wire=One(raw);
        {
            var f=new Esp8266SmallReplyFramer();
            Check(f.Feed(wire) && f.Complete,"one shot");
            Check(f.Take().SequenceEqual(wire),"same bytes");
            Pass("ONE_CHUNK_EXACT_ESCAPED_BYTES");
        }
        {
            var f=new Esp8266SmallReplyFramer();
            FeedOneByteAtATime(f,wire);
            Check(f.Take().SequenceEqual(wire),"fragmented exact");
            Pass("ESCAPE_ACROSS_SINGLE_BYTE_USB_BOUNDARY");
        }
        {
            var f=new Esp8266SmallReplyFramer();
            for(int i=0;i<wire.Length;i+=11)
                f.Feed(wire.AsSpan(i,Math.Min(11,wire.Length-i)));
            Check(f.Complete && f.Take().SequenceEqual(wire),"USB partials");
            Pass("MULTI_USB_FRAGMENT_ASSEMBLY");
        }
        {
            var all=One(Enumerable.Repeat((byte)0xC0,96).ToArray());
            Check(all.Length==194,"max escaped bound");
            var f=new Esp8266SmallReplyFramer();
            for(int i=0;i<all.Length;i+=40)
                f.Feed(all.AsSpan(i,Math.Min(40,all.Length-i)));
            Check(f.Complete && f.Take().SequenceEqual(all),"max escaped accepted");
            Pass("MAX_194_WIRE_LESS_THAN_UART_RX256");
        }
        {
            var f=new Esp8266SmallReplyFramer();
            var tooBig=One(Enumerable.Repeat((byte)0x66,97).ToArray());
            Reject("OVERSIZED_97_DECODED_REJECTED",()=>
            {
                for(int i=0;i<tooBig.Length;i+=40)
                    f.Feed(tooBig.AsSpan(i,Math.Min(40,tooBig.Length-i)));
            },f);
        }
        {
            var f=new Esp8266SmallReplyFramer();
            Reject("USB_FRAGMENT_OVER40_DENIED",
                ()=>f.Feed(Enumerable.Repeat((byte)0x55,41).ToArray()),f);
        }
        {
            var f=new Esp8266SmallReplyFramer();
            Reject("WRONG_SLIP_START_DENIED",()=>f.Feed([1,2,3]),f);
        }
        {
            var f=new Esp8266SmallReplyFramer();
            Reject("INVALID_SLIP_ESCAPE_DENIED",()=>f.Feed([0xC0,0xDB,0x55,0xC0]),f);
        }
        {
            var f=new Esp8266SmallReplyFramer();
            Reject("EMPTY_SLIP_FRAME_DENIED",()=>f.Feed([0xC0,0xC0]),f);
        }
        {
            var f=new Esp8266SmallReplyFramer();
            var together=One([1,2]).Concat(One([3,4])).ToArray();
            Reject("SECOND_REPLY_IN_SAME_USB_FRAME_DENIED",()=>f.Feed(together),f);
        }
        {
            var f=new Esp8266SmallReplyFramer();
            f.Feed(One([1,2]));
            Reject("LATE_FRAME_AFTER_COMPLETE_DENIED",()=>f.Feed(One([3,4])),f);
        }
        {
            var f=new Esp8266SmallReplyFramer();
            f.Feed([0xC0,0xDB]);
            Reject("PREMATURE_TAKE_DENIED",()=>f.Take(),f);
        }
        {
            var f=new Esp8266SmallReplyFramer();
            f.Feed([0xC0,0x21]);
            f.AbortUncertain();
            Reject("TIMEOUT_STICKY_DENIES_MORE_BYTES",()=>f.Feed([0xC0]),f);
        }
        {
            var f=new Esp8266SmallReplyFramer();
            f.Feed(One([1,2]));
            f.Take();
            Reject("DUPLICATE_TAKE_DENIED",()=>f.Take(),f);
        }
        {
            var f=new Esp8266SmallReplyFramer();
            Reject("EMPTY_USB_CHUNK_DENIED",()=>f.Feed([]),f);
        }
        Console.WriteLine("ESP016_STM32_USB40_SMALL_REPLY_NATIVE_OFFLINE="+
            passed+"/15 PASS_NO_DEVICE_NO_FLASH_RF");
    }
}
