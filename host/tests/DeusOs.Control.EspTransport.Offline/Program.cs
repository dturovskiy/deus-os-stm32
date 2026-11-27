using System.Buffers.Binary;
using System.Security.Cryptography;
using System.Text.Json;
using DeusOs.Control.Core;

internal static class Program
{
    private static int _passed;
    private static bool _openSta;
    private static int BlocksFor(byte[] image) =>
        (image.Length + Esp8266AppOnlyFlashGate.WriteBlockBytes - 1) /
        Esp8266AppOnlyFlashGate.WriteBlockBytes;
    private static void Check(bool ok, string label)
    {
        if (!ok) throw new InvalidOperationException("ESP016_STM32_TRANSPORT_TEST_FAIL:"+label);
    }
    private static void Pass(string label)
    {
        ++_passed; Console.WriteLine("ESP016_STM32_FLASH_TXN="+label+":PASS");
    }

    private sealed class FakeBridge : IEsp8266Usb40RomChannel
    {
        private readonly byte[] _expected;
        private readonly byte[] _chip;
        private readonly Queue<byte> _response = new();
        private readonly List<byte> _command = new();
        public bool MemEndAck = true;
        public bool SilentFirstSync;
        public bool PartialFirstSync;
        public bool Md5Corrupt;
        public bool DuplicateFirstDataAck;
        public bool DropFirstMemAck;
        public bool BadFirstMemReply;
        public int WriteFragments;
        public int MaxFragment;
        public int Commands;
        public int DataBlocks;
        public int RomSyncCommands;
        public int FlashEndCommands;
        public int Md5Commands;
        public int ReadChunks;
        private bool _dropDone;
        private bool _duplicateDone;
        public FakeBridge(byte[] image)
        {
            _expected=image;_chip=new byte[image.Length];
        }

        private static uint U32(ReadOnlySpan<byte> s,int off) =>
            BinaryPrimitives.ReadUInt32LittleEndian(s.Slice(off,4));
        private void Reply(byte opcode,ReadOnlySpan<byte> extra=default)
        {
            var raw=new byte[10+extra.Length];
            raw[0]=1;raw[1]=opcode;
            BinaryPrimitives.WriteUInt16LittleEndian(raw.AsSpan(2,2),
                checked((ushort)(2+extra.Length)));
            extra.CopyTo(raw.AsSpan(8));
            // trailing status and error already zero
            Push(EspRomSlip.Encode(raw));
        }
        private void Push(ReadOnlySpan<byte> bytes)
        {
            foreach (byte b in bytes) _response.Enqueue(b);
        }
        private void Handle(ReadOnlySpan<byte> slip)
        {
            byte[] raw=EspRomSlip.DecodeOne(slip);
            Check(raw.Length>=8 && raw[0]==0,"host command format");
            byte op=raw[1];
            var declared=BinaryPrimitives.ReadUInt16LittleEndian(raw.AsSpan(2,2));
            Check(raw.Length==8+declared,"exact host length");
            var payload=raw.AsSpan(8);
            ++Commands;
            switch(op)
            {
                case 8: // known historical second-SYNC case, same ROM reset
                    int attempt=++RomSyncCommands;
                    Check((attempt==1 || (attempt==2 &&
                           (SilentFirstSync || PartialFirstSync))) &&
                          slip.Length==46,"max two bounded sync");
                    if(attempt==1 && SilentFirstSync)break;
                    if(attempt==1 && PartialFirstSync)
                    {
                        Push([(byte)0xC0,(byte)0x01]);
                        break;
                    }
                    for(int i=0;i<8;i++)Reply(8);
                    break;
                case 5: // MEM_BEGIN exact stock address/length, no Flash
                    Check(payload.Length==16,"MEM_BEGIN length");
                    Check((U32(payload,12)==0x4010D000 &&
                        U32(payload,0)==7808 &&
                        U32(payload,4)==3 &&
                        U32(payload,8)==3072) ||
                        (U32(payload,12)==0x3FFFACA8 &&
                         U32(payload,0)==904 && U32(payload,4)==1 &&
                         U32(payload,8)==3072),"MEM_BEGIN bytes");
                    if(DropFirstMemAck && !_dropDone) {_dropDone=true;break;}
                    if(BadFirstMemReply && !_dropDone)
                    {
                        _dropDone=true;Reply(7);break;
                    }
                    Reply(5);
                    break;
                case 7: // MEM_DATA SHA gate owns exact stock data
                    Check(payload.Length>=16 && payload.Length<=16+3072,
                        "MEM_DATA bound");
                    Reply(7);break;
                case 6:
                    Check(payload.Length==8 && U32(payload,0)==0 &&
                          U32(payload,4)==0x4010D004,"MEM_END entry");
                    if(MemEndAck)Reply(6);
                    Push(EspRomSlip.Encode([(byte)'O',(byte)'H',(byte)'A',(byte)'I']));
                    break;
                case 2:
                    Check(payload.Length==16 &&
                          U32(payload,0)==(uint)_chip.Length &&
                          U32(payload,4)==(uint)BlocksFor(_chip) &&
                          U32(payload,8)==1024 &&
                          U32(payload,12)==0x10000,"FLASH_BEGIN app-only range");
                    Reply(2);break;
                case 3:
                    Check(payload.Length==16+1024 &&
                          U32(payload,0)==1024 &&
                          U32(payload,4)==(uint)DataBlocks,"FLASH_DATA sequence");
                    int offset=DataBlocks*1024;
                    int length=Math.Min(1024,_chip.Length-offset);
                    Check(length>0 && payload.Slice(16,length)
                         .SequenceEqual(_expected.AsSpan(offset,length)),
                          "FLASH_DATA source-locked exact bytes");
                    if(length<1024)
                        Check(payload.Slice(16+length).ToArray().All(x=>x==0xFF),
                              "FLASH_DATA pad");
                    payload.Slice(16,length).CopyTo(_chip.AsSpan(offset));
                    ++DataBlocks;
                    Reply(3);
                    if(DuplicateFirstDataAck && !_duplicateDone)
                    {
                        _duplicateDone=true;
                        Reply(3); // must STOP before transmitting next UART frame
                    }
                    break;
                case 4:
                    Check(payload.Length==4 && U32(payload,0)==1 &&
                          DataBlocks==BlocksFor(_chip),
                          "FLASH_END after exact pinned blocks without reset");
                    ++FlashEndCommands;
                    Reply(4);
                    break;
                case 0x13:
                    Check(payload.Length==16 && U32(payload,0)==0x10000 &&
                          U32(payload,4)==_chip.Length &&
                          U32(payload,8)==0 && U32(payload,12)==0,
                          "on chip MD5 exact app range");
                    ++Md5Commands;
                    byte[] digest=MD5.HashData(_chip);
                    if(Md5Corrupt) digest[0]^=1;
                    Reply(0x13,digest);
                    break;
                default:
                    throw new InvalidOperationException("UNEXPECTED_ESP_OPCODE_"+op);
            }
        }
        public Task Write40Async(ReadOnlyMemory<byte> fragment,
            CancellationToken cancellationToken)
        {
            cancellationToken.ThrowIfCancellationRequested();
            Check(fragment.Length is >=1 and <=40,"USB40 TX fragment");
            ++WriteFragments;
            MaxFragment=Math.Max(MaxFragment,fragment.Length);
            foreach(byte b in fragment.Span)
            {
                if(_command.Count==0)Check(b==0xC0,"SLIP TX prefix");
                _command.Add(b);
                if(b==0xC0 && _command.Count>1)
                {
                    Handle(_command.ToArray());
                    _command.Clear();
                }
            }
            return Task.CompletedTask;
        }
        public Task<byte[]> Read40Async(CancellationToken cancellationToken)
        {
            cancellationToken.ThrowIfCancellationRequested();
            ++ReadChunks;
            var data=new byte[Math.Min(40,_response.Count)];
            for(int i=0;i<data.Length;++i)data[i]=_response.Dequeue();
            return Task.FromResult(data);
        }
    }
    /// <summary>STM32 USB 0x05/0x87 frame-codec transport, no hardware.</summary>
    private sealed class FakeStm32UsbTransport(FakeBridge chip,
        bool permitGeneric = true, int maxResponseRead = 512)
        : IDeviceTransport
    {
        private readonly BinaryFrameDecoder _decoder = new();
        private readonly Queue<byte> _responses = new();
        private uint _session;
        private ushort _sequence;
        private bool _opened;
        public int Frames;
        public int GenericOpens;
        public int RxOperations;
        public int TxOperations;
        public bool Closed;
        public string Locator => "OFFLINE_ONLY_FAKE_STM32";

        public async ValueTask WriteAsync(ReadOnlyMemory<byte> bytes,
            CancellationToken ct)
        {
            ct.ThrowIfCancellationRequested();
            var decoded = _decoder.Feed(bytes.Span);
            Check(decoded.Errors.Count==0 && decoded.Frames.Count==1,
                  "outer frame fully CRC-valid");
            var f=decoded.Frames[0];
            Check(f.Type==FrameType.EspBridgeRequest && f.RequestId!=0,
                  "bridge outer request shape");
            var p=f.Payload;
            Check(p.Length>=8,"bridge payload header");
            var op=(EspBridgeOperation)p[0];
            uint sid=BinaryPrimitives.ReadUInt32LittleEndian(p.AsSpan(1,4));
            ushort seq=BinaryPrimitives.ReadUInt16LittleEndian(p.AsSpan(5,2));
            byte n=p[7];
            Check(p.Length==8+n,"bridge payload data length");
            EspBridgeStatus status=EspBridgeStatus.Denied;
            byte[] outData=[];
            if(op==EspBridgeOperation.Open && seq==0 &&
                !_opened && sid!=0 && permitGeneric)
            {
                _opened=true;_session=sid;_sequence=0;
                ++GenericOpens;
                status=EspBridgeStatus.Ok;
            }
            else if(_opened && sid==_session &&
                    seq==(ushort)(_sequence+1))
            {
                switch(op)
                {
                    case EspBridgeOperation.Tx when n is >=1 and <=40:
                        await chip.Write40Async(p.AsMemory(8,n),ct);
                        status=EspBridgeStatus.Ok;
                        ++TxOperations;
                        break;
                    case EspBridgeOperation.Rx when n==0:
                        outData=await chip.Read40Async(ct);
                        status=EspBridgeStatus.Ok;
                        ++RxOperations;
                        break;
                    case EspBridgeOperation.Close when n==0:
                        status=EspBridgeStatus.Ok;
                        _opened=false;Closed=true;
                        break;
                }
                if(status==EspBridgeStatus.Ok) _sequence=seq;
            }
            // The strict read-only ROM-only modes are NOT a Flash tunnel.
            Check(op!=EspBridgeOperation.OpenRomSyncOnly &&
                  op!=EspBridgeOperation.OpenRomSyncTrainOnly ||
                  status==EspBridgeStatus.Denied,
                  "ROM-only bridge never accepts generic upload");
            var response=new byte[9+outData.Length];
            response[0]=(byte)op;
            BinaryPrimitives.WriteUInt32LittleEndian(response.AsSpan(1,4),sid);
            BinaryPrimitives.WriteUInt16LittleEndian(response.AsSpan(5,2),seq);
            response[7]=(byte)status;
            response[8]=checked((byte)outData.Length);
            outData.CopyTo(response.AsSpan(9));
            byte[] wire=BinaryFrameCodec.Encode(
                FrameType.EspBridgeResponse,0,f.RequestId,response);
            foreach(byte b in wire)_responses.Enqueue(b);
            ++Frames;
        }

        public ValueTask<int> ReadAsync(Memory<byte> dest,
            CancellationToken ct)
        {
            ct.ThrowIfCancellationRequested();
            int n=Math.Min(dest.Length,Math.Min(maxResponseRead,
                                               _responses.Count));
            for(int i=0;i<n;i++)dest.Span[i]=_responses.Dequeue();
            return ValueTask.FromResult(n);
        }

        public ValueTask DisposeAsync()
        {
            Check(_responses.Count==0,"no stale USB response");
            return ValueTask.CompletedTask;
        }
    }

    private static async Task FullOuterUsbBridgeAsync(
        byte[] text,byte[] data,byte[] app)
    {
        var fake=new FakeBridge(app);
        var physical=new FakeStm32UsbTransport(fake);
        await using var client=new EspBridgeClient(physical);
        await client.OpenAsync(0x16320001);
        var channel=new Esp8266OpenBridgeChannel(client);
        var transaction=new Esp8266Stm32AppFlashTransaction(
            channel,4,0,openStaImage:_openSta);
        string result=await transaction.ExecuteOnceAsync(text,data,app);
        Check(result=="APP_ONLY_ON_CHIP_MD5_ACCEPTED_NO_RESET" &&
              transaction.Completed && !transaction.Faulted,
              "full real bridge-client source integrated");
        await client.CloseAsync();
        Console.WriteLine("REAL_BRIDGE_FRAMES="+physical.Frames+
                          " TX="+physical.TxOperations+
                          " RX="+physical.RxOperations+
                          " APP_BLOCKS="+fake.DataBlocks);
        Check(physical.Closed && physical.GenericOpens==1 &&
              physical.TxOperations>11000 &&
              physical.RxOperations>=Esp8266AppOnlyFlashGate.BlockCount &&
              physical.Frames==physical.TxOperations+
                               physical.RxOperations+2 &&
              fake.DataBlocks==BlocksFor(app) && fake.Md5Commands==1,
              "real binary frame CRC/session/sequence full envelope");
        Pass("REAL_ESP_BRIDGE_CLIENT_USB_FRAME_CRC_SEQUENCE_TO_STUB_MD5");

        var deniedFake=new FakeBridge(app);
        var deniedTransport=new FakeStm32UsbTransport(deniedFake,false,7);
        await using var deniedClient=new EspBridgeClient(deniedTransport);
        try
        {
            await deniedClient.OpenAsync(0x16320002);
            throw new Exception("unauthorized USB bridge OPEN accepted");
        }
        catch(DeusHostException)
        {
            Check(deniedTransport.Frames==1 &&
                  deniedTransport.TxOperations==0 &&
                  deniedFake.Commands==0 &&
                  deniedTransport.GenericOpens==0,
                  "unqualified open sends no ESP bytes");
            Pass("GENERIC_BRIDGE_OPEN_DENY_NO_UART_OR_ROM_OR_FLASH");
        }
    }

    private static async Task PositiveAsync(byte[] text,byte[] data,
        byte[] app,bool memEndAck)
    {
        var channel=new FakeBridge(app){MemEndAck=memEndAck};
        var txn=new Esp8266Stm32AppFlashTransaction(
            channel,4,0,openStaImage:_openSta);
        Check(!txn.Started && !txn.Completed && !txn.Faulted,
            "constructor no physical I/O");
        string result=await txn.ExecuteOnceAsync(text,data,app);
        Check(result=="APP_ONLY_ON_CHIP_MD5_ACCEPTED_NO_RESET","MD5 committed result");
        Check(txn.Started && txn.Completed && !txn.Faulted,
            "positive complete");
        Check(channel.RomSyncCommands==1 &&
              channel.DataBlocks==BlocksFor(app) &&
              channel.FlashEndCommands==1 && channel.Md5Commands==1,
              "exact firmware command envelope");
        Check(channel.MaxFragment<=40 && channel.WriteFragments>11000,
              "fragments bounded and all data delivered");
        Pass(memEndAck?"FULL_STM32_USB40_MEMEND_ACK_AND_OHAI_MD5":
            "FULL_STM32_USB40_OHAI_WITHOUT_MEMEND_ACK_MD5");
        try { await txn.ExecuteOnceAsync(text,data,app); }
        catch(InvalidOperationException)
        { Pass("COMPLETE_TRANSACTION_NEVER_REPLAYED"); return; }
        throw new Exception("transaction replay was allowed");
    }
    private static async Task BoundedSyncTrainAsync(
        byte[] text,byte[] data,byte[] image)
    {
        var fake=new FakeBridge(image){SilentFirstSync=true};
        var txn=new Esp8266Stm32AppFlashTransaction(
            fake, maxEmptyPolls:2,pollDelayMs:0,maxRomSyncTransmissions:2,
            openStaImage:_openSta);
        var result=await txn.ExecuteOnceAsync(text,data,image);
        Check(result=="APP_ONLY_ON_CHIP_MD5_ACCEPTED_NO_RESET" &&
              txn.Completed && fake.RomSyncCommands==2 &&
              fake.DataBlocks==BlocksFor(image),
              "historical second SYNC train success");
        Pass("PHYSICAL_HISTORICAL_SECOND_SYNC_ZERO_RX_ONLY_SUCCEEDS");

        fake=new FakeBridge(image){SilentFirstSync=true};
        txn=new Esp8266Stm32AppFlashTransaction(
            fake,2,0,openStaImage:_openSta);
        try { await txn.ExecuteOnceAsync(text,data,image); }
        catch(InvalidOperationException)
        {
            Check(txn.Faulted && fake.RomSyncCommands==1 &&
                  fake.DataBlocks==0,
                  "second SYNC disabled by default");
            Pass("SECOND_SYNC_IS_EXPLICIT_NOT_AUTO_DEFAULT");
        }

        fake=new FakeBridge(image){PartialFirstSync=true};
        txn=new Esp8266Stm32AppFlashTransaction(
            fake,2,0,2,openStaImage:_openSta);
        try { await txn.ExecuteOnceAsync(text,data,image); }
        catch(InvalidOperationException)
        {
            Check(txn.Faulted && fake.RomSyncCommands==1 &&
                  fake.DataBlocks==0,
                  "partial first response must block even read-only second SYNC");
            Pass("PARTIAL_ROM_RX_STICKY_NO_SECOND_SYNC_OR_FLASH");
            return;
        }
        throw new Exception("partial ROM response falsely accepted");
    }

    private static async Task NegativeAsync(byte[] text,byte[] data,
        byte[] app,string label,Action<FakeBridge> configure,
        bool expectFlash)
    {
        var fake=new FakeBridge(app);
        configure(fake);
        var txn=new Esp8266Stm32AppFlashTransaction(
            fake,4,0,openStaImage:_openSta);
        try { await txn.ExecuteOnceAsync(text,data,app); }
        catch(InvalidOperationException)
        {
            Check(txn.Faulted && !txn.Completed,label+" poisoned");
            Check(expectFlash || fake.DataBlocks==0,label+" no Flash");
            Pass(label);
            return;
        }
        throw new Exception(label+": unexpected PASS");
    }
    public static async Task<int> Main(string[] args)
    {
        Check((args.Length==2 || (args.Length==3 && args[2]=="--open-sta")) &&
              File.Exists(args[0]) && File.Exists(args[1]),
              "exact image+stub and optional profile argument required");
        _openSta=args.Length==3;
        byte[] image=File.ReadAllBytes(args[0]);
        int expectedBytes=_openSta ?
            Esp8266AppOnlyFlashGate.OpenStaImageBytes :
            Esp8266AppOnlyFlashGate.ImageBytes;
        string expectedSha=_openSta ?
            Esp8266AppOnlyFlashGate.OpenStaImageSha256 :
            Esp8266AppOnlyFlashGate.ImageSha256;
        Check(image.Length==expectedBytes &&
              Convert.ToHexString(SHA256.HashData(image)).Equals(
                  expectedSha,StringComparison.OrdinalIgnoreCase),
              "candidate exact approved-profile SHA");
        using var stubDoc=JsonDocument.Parse(File.ReadAllText(args[1]));
        var root=stubDoc.RootElement;
        byte[] text=Convert.FromBase64String(root.GetProperty("text").GetString()!);
        byte[] data=Convert.FromBase64String(root.GetProperty("data").GetString()!);
        Check(text.Length==Esp8266PinnedStubUploadGate.TextBytes &&
              data.Length==Esp8266PinnedStubUploadGate.DataBytes &&
              Convert.ToHexString(SHA256.HashData(text)).Equals(
                  Esp8266PinnedStubUploadGate.TextSha256,
                  StringComparison.OrdinalIgnoreCase) &&
              Convert.ToHexString(SHA256.HashData(data)).Equals(
                  Esp8266PinnedStubUploadGate.DataSha256,
                  StringComparison.OrdinalIgnoreCase),
              "exact official stock esptool stub SHA");
        Pass("EXACT_WIFI_APP_AND_STOCK_ROM_STUB_IDENTITIES");

        await PositiveAsync(text,data,image,true);
        await FullOuterUsbBridgeAsync(text,data,image);
        await BoundedSyncTrainAsync(text,data,image);
        await PositiveAsync(text,data,image,false);
        await NegativeAsync(text,data,image,
            "MD5_MISMATCH_FAULT_NO_REBOOT",
            f=>f.Md5Corrupt=true,true);
        await NegativeAsync(text,data,image,
            "RAM_ACK_MISSING_NO_FLASH",
            f=>f.DropFirstMemAck=true,false);
        await NegativeAsync(text,data,image,
            "RAM_ACK_WRONG_OPCODE_NO_FLASH",
            f=>f.BadFirstMemReply=true,false);
        await NegativeAsync(text,data,image,
            "EXTRA_DUPLICATE_FLASH_ACK_DENIED_BEFORE_NEXT_TX",
            f=>f.DuplicateFirstDataAck=true,true);
        Console.WriteLine("ESP016_STM32_APPFLASH_COMPOSITION="+
                          _passed+" TESTS PASS_OFFLINE_ONLY_NO_DEVICE");
        return 0;
    }
}
