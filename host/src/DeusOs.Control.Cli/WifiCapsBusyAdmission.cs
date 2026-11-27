using DeusOs.Control.Core;

namespace DeusOs.Control.Cli;

/// <summary>
/// Bounded admission of idempotent Wi-Fi CAPS after local STM32
/// CommandService BUSY (domain=0/status=3). Pure host scheduling:
/// no USB/NodeLink side effects beyond caller-provided delegates.
/// Never retries Wi-Fi SCAN_START, status, page, HELLO, or RESET.
/// </summary>
internal static class WifiCapsBusyAdmission
{
    private const int MaximumCapsResubmits = 3;

    internal static async Task<RpcResult> SubmitAsync(
        string action,
        Func<Task<RpcResult>> submit,
        Func<Task<RpcResult>> readNode,
        Func<Task> wait)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(action);
        ArgumentNullException.ThrowIfNull(submit);
        ArgumentNullException.ThrowIfNull(readNode);
        ArgumentNullException.ThrowIfNull(wait);

        var result = await submit();
        for (var attempt = 0;
             action == "caps" &&
             result.StatusDomain == 0 && result.StatusCode == 3 &&
             attempt < MaximumCapsResubmits;
             ++attempt)
        {
            await wait();
            var node = await readNode();
            if (!node.IsSuccess)
                throw new InvalidOperationException(
                    "Wi-Fi CAPS BUSY: passive Node status RPC failed. No retry.");

            var snapshot = node.OutputText;
            if (!snapshot.Contains(
                    "NODE_READY=0x00000001", StringComparison.Ordinal))
                throw new InvalidOperationException(
                    "Wi-Fi CAPS BUSY: Node not READY. No implicit HELLO.");
            if (snapshot.Contains(
                    "NODE_PENDING=0x00000001", StringComparison.Ordinal))
                continue;
            if (!snapshot.Contains(
                    "NODE_PENDING=0x00000000", StringComparison.Ordinal))
                throw new InvalidOperationException(
                    "Wi-Fi CAPS BUSY: invalid pending status. No retry.");

            // Exact idempotent CAPS only, after READY1 and PENDING0.
            result = await submit();
        }

        return result;
    }
}
