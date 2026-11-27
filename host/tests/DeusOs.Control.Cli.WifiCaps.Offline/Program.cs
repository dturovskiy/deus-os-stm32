using System.Text;
using DeusOs.Control.Core;
using DeusOs.Control.Cli;

static class WifiCapsBusyOfflineTests
{
    private static int passed;
    private static RpcResult Result(byte domain, byte code, string output = "") =>
        new(0x0028, 1, 0, (uint)Encoding.UTF8.GetByteCount(output),
            domain, code, Encoding.UTF8.GetBytes(output));
    private static readonly RpcResult Busy = Result(0, 3);
    private static readonly RpcResult Success = Result(0, 0, "NODE_WIFI_QUEUED=0x00000005");
    private static RpcResult Node(bool ready, string? pending) =>
        Result(0, 0,
            $"NODE_READY=0x{(ready ? 1 : 0):X8} " +
            (pending is null ? "" : $"NODE_PENDING={pending}"));
    private static void Check(bool condition, string name)
    {
        if (!condition) throw new Exception("WIFI_CAPS_OFFLINE_FAIL " + name);
    }

    private static async Task Verify(
        string name, string action,
        RpcResult[] commands, RpcResult[] nodes,
        int expectedSubmits, int expectedReads, int expectedWaits,
        byte expectedDomain, byte expectedCode, bool mustThrow = false)
    {
        var queue = new Queue<RpcResult>(commands);
        var snapshots = new Queue<RpcResult>(nodes);
        var submits = 0;
        var reads = 0;
        var waits = 0;
        async Task<RpcResult> Submit()
        {
            ++submits;
            Check(queue.Count > 0, name + " unexpected resend");
            return await Task.FromResult(queue.Dequeue());
        }
        async Task<RpcResult> ReadNode()
        {
            ++reads;
            Check(snapshots.Count > 0, name + " unexpected status probe");
            return await Task.FromResult(snapshots.Dequeue());
        }
        Task Wait()
        {
            ++waits;
            return Task.CompletedTask;
        }

        var didThrow = false;
        try
        {
            var response = await WifiCapsBusyAdmission.SubmitAsync(
                action, Submit, ReadNode, Wait);
            Check(response.StatusDomain == expectedDomain &&
                  response.StatusCode == expectedCode,
                  name + " terminal status");
        }
        catch (InvalidOperationException) when (mustThrow)
        {
            didThrow = true;
        }
        Check(didThrow == mustThrow, name + " fail-close");
        Check(submits == expectedSubmits && reads == expectedReads &&
              waits == expectedWaits && queue.Count == 0 &&
              snapshots.Count == 0, name + " bounded call counts");
        Console.WriteLine($"WIFI_CAPS_HOST_REGRESSION={name}:PASS SUBMITS={submits} " +
                          $"READS={reads} WAITS={waits}");
        ++passed;
    }

    public static async Task<int> Main()
    {
        await Verify("FIRST_CAPS_OK", "caps",
            [Success], [], 1, 0, 0, 0, 0);
        await Verify("BUSY_READY_IDLE_SUCCESS", "caps",
            [Busy, Success], [Node(true, "0x00000000")],
            2, 1, 1, 0, 0);
        await Verify("BUSY_PING_PENDING_THEN_IDLE", "caps",
            [Busy, Success], [Node(true, "0x00000001"),
                              Node(true, "0x00000000")],
            2, 2, 2, 0, 0);
        await Verify("MAX_THREE_CAPS_RETRIES", "caps",
            [Busy, Busy, Busy, Busy],
            [Node(true, "0x00000000"), Node(true, "0x00000000"),
             Node(true, "0x00000000")], 4, 3, 3, 0, 3);
        await Verify("MAX_THREE_PENDING_POLLS_NO_RESUBMIT", "caps",
            [Busy], [Node(true, "0x00000001"),
                     Node(true, "0x00000001"), Node(true, "0x00000001")],
            1, 3, 3, 0, 3);
        await Verify("LOST_READY_FAIL_CLOSE", "caps",
            [Busy], [Node(false, "0x00000000")],
            1, 1, 1, 0, 0, mustThrow:true);
        await Verify("MALFORMED_PENDING_FAIL_CLOSE", "caps",
            [Busy], [Node(true, null)], 1, 1, 1, 0, 0, mustThrow:true);
        await Verify("FAILED_STATUS_FAIL_CLOSE", "caps",
            [Busy], [Result(0, 4)], 1, 1, 1, 0, 0, mustThrow:true);
        await Verify("SCAN_START_NEVER_RETRIED", "scan",
            [Busy], [], 1, 0, 0, 0, 3);
        await Verify("STATUS_NEVER_RETRIED", "status",
            [Busy], [], 1, 0, 0, 0, 3);
        await Verify("AP_PAGE_NEVER_RETRIED", "page",
            [Busy], [], 1, 0, 0, 0, 3);
        await Verify("NONBUSY_COMMAND_ERROR_NOT_RETRIED", "caps",
            [Result(0, 2)], [], 1, 0, 0, 0, 2);
        await Verify("PROTOCOL_ERROR_NOT_RETRIED", "caps",
            [Result(1, 3)], [], 1, 0, 0, 1, 3);
        Console.WriteLine($"ESP016_N24_WIFI_CAPS_BUSY_HOST_DYNAMIC_TESTS={passed}/13 PASS_NO_DEVICE_NO_RADIO_NO_FLASH");
        return 0;
    }
}
