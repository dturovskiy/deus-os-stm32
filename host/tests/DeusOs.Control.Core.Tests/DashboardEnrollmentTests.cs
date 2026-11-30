using System.Security.Cryptography;
using DeusOs.Control.Core;
using Xunit;

namespace DeusOs.Control.Core.Tests;

public sealed class DashboardEnrollmentTests
{
    // Synthetic cross-language known-answer vector, never a live root.
    private static byte[] Root() => Enumerable.Range(1, 32).Select(i => (byte)i).ToArray();
    private static byte[] Offer() => Convert.FromHexString("000102030405060708090a0b0c0d0e0f7f000001ff0000007f00000100000007");
    private static byte[] Der() => "synthetic certificate vector only"u8.ToArray();
    private static byte[] Proof() => Convert.FromHexString(
        "d6635f8f2742d026d8c9738d1740e9bcd6d709c27c67dd7c2c886ee220cde5e3" +
        "0a7837d8c9adbf11b4147b098abfcf96bde0e9efb63cb3c6d0f1898efcf0c8df");

    [Fact]
    public void CrossLanguageKnownAnswerAndOneUse()
    {
        byte[] root = Root(), offer = Offer(), proof = Proof();
        using var enrollment = new DashboardEnrollmentV1(root, offer, offer.AsSpan(16), 1795996800);
        Assert.All(root, b => Assert.Equal((byte)0, b));
        Assert.Equal("000000006B0CBC80515B2C6A7BC871B2CE45D6689210F5A15F730A98824C91BDB3678EE3E6B42EAE",
            Convert.ToHexString(enrollment.CreateTimeMessage()));
        Assert.Throws<InvalidOperationException>(() => enrollment.CreateTimeMessage());
        Assert.True(enrollment.VerifyCertificate(Der(), proof));
        byte[] confirm = new byte[32], password = new byte[16];
        Assert.True(enrollment.ConfirmEnrolledCertificate(proof.AsSpan(0, 32), confirm, password));
        Assert.Equal("250914F6DA9F7D299C63BBEDA4109B602AC53BBFF11A21F05EC27AEF5F23D902", Convert.ToHexString(confirm));
        Assert.Equal("BAC4118BC26700ABBDDE203FE910EE69", Convert.ToHexString(password));
        Assert.False(enrollment.ConfirmEnrolledCertificate(proof.AsSpan(0, 32), confirm, password));
        Assert.All(confirm, b => Assert.Equal((byte)0, b));
        Assert.All(password, b => Assert.Equal((byte)0, b));
    }

    [Fact]
    public void EveryProofByteAndChangedCertificateAreRejected()
    {
        for (int i = 0; i <= 64; i++)
        {
            byte[] root = Root(), offer = Offer(), proof = Proof(), der = Der();
            using var enrollment = new DashboardEnrollmentV1(root, offer, offer.AsSpan(16), 1795996800);
            enrollment.CreateTimeMessage();
            if (i == 64) der[0] ^= 1;
            else proof[i] ^= 1;
            Assert.False(enrollment.VerifyCertificate(der, proof));
            Assert.False(enrollment.VerifyCertificate(Der(), Proof()));
        }
    }

    [Fact]
    public void LeaseAndTimeMismatchConsumeRoot()
    {
        byte[] root = Root(), offer = Offer(), lease = offer[16..];
        lease[0] ^= 1;
        Assert.Throws<ArgumentException>(() => new DashboardEnrollmentV1(root, offer, lease, 1795996800));
        Assert.All(root, b => Assert.Equal((byte)0, b));
        root = Root();
        Assert.Throws<ArgumentException>(() => new DashboardEnrollmentV1(root, offer, offer.AsSpan(16), 0));
        Assert.All(root, b => Assert.Equal((byte)0, b));
    }

    [Fact]
    public void ConfirmationRequiresVerifiedAndEnrolledLeaf()
    {
        byte[] root = Root(), offer = Offer(), proof = Proof();
        using var enrollment = new DashboardEnrollmentV1(root, offer, offer.AsSpan(16), 1795996800);
        enrollment.CreateTimeMessage();
        Assert.True(enrollment.VerifyCertificate(Der(), proof));
        byte[] wrong = SHA256.HashData("wrong leaf"u8), confirm = new byte[32], password = new byte[16];
        Array.Fill(confirm, (byte)0xFF); Array.Fill(password, (byte)0xFF);
        Assert.False(enrollment.ConfirmEnrolledCertificate(wrong, confirm, password));
        Assert.All(confirm, b => Assert.Equal((byte)0, b));
        Assert.All(password, b => Assert.Equal((byte)0, b));
        Assert.False(enrollment.ConfirmEnrolledCertificate(proof.AsSpan(0, 32), confirm, password));
    }
}
