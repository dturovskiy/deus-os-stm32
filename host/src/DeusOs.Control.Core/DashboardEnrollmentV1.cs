using System.Buffers.Binary;
using System.Security.Cryptography;

namespace DeusOs.Control.Core;

/// <summary>
/// One-use Dashboard transcript for a fresh physically trusted setup KX.
/// Consume Host-RX (ESP-TX), not the AP password key. No wire I/O, peer
/// authentication against a substituted wired peer, or browser trust import.
/// The caller owns the trusted clock, expected lease and actual enrollment.
/// </summary>
public sealed class DashboardEnrollmentV1 : IDisposable
{
    private readonly byte[] root = new byte[32];
    private readonly byte[] offer = new byte[32];
    private readonly byte[] utc = new byte[8];
    private readonly byte[] fingerprint = new byte[32];
    private int phase;

    public DashboardEnrollmentV1(Span<byte> freshRoot, ReadOnlySpan<byte> receivedOffer,
        ReadOnlySpan<byte> expectedLease, ulong trustedUtc)
    {
        try
        {
            if (freshRoot.Length != 32 || receivedOffer.Length != 32 ||
                expectedLease.Length != 16 || !Nonflat(freshRoot) ||
                !Nonflat(receivedOffer[..16]) ||
                !CryptographicOperations.FixedTimeEquals(receivedOffer[16..], expectedLease) ||
                BinaryPrimitives.ReadUInt32BigEndian(expectedLease[12..]) == 0 ||
                trustedUtc < 1577837100UL || trustedUtc >= 4102358400UL)
                throw new ArgumentException("Invalid Dashboard enrollment input.");
            freshRoot.CopyTo(root);
            receivedOffer.CopyTo(offer);
            BinaryPrimitives.WriteUInt64BigEndian(utc, trustedUtc);
            phase = 1;
        }
        finally { CryptographicOperations.ZeroMemory(freshRoot); }
    }

    private static bool Nonflat(ReadOnlySpan<byte> bytes)
    {
        if (bytes.IsEmpty) return false;
        byte diff = 0;
        foreach (byte b in bytes) diff |= (byte)(b ^ bytes[0]);
        return diff != 0;
    }

    private void Tag(ReadOnlySpan<byte> label, bool includeFingerprint, Span<byte> result)
    {
        Span<byte> input = stackalloc byte[100];
        try
        {
            label.CopyTo(input);
            offer.CopyTo(input[label.Length..]);
            utc.CopyTo(input[(label.Length + 32)..]);
            int length = label.Length + 40;
            if (includeFingerprint)
            {
                fingerprint.CopyTo(input[length..]);
                length += 32;
            }
            HMACSHA256.HashData(root, input[..length], result);
        }
        finally { CryptographicOperations.ZeroMemory(input); }
    }

    public byte[] CreateTimeMessage()
    {
        if (phase != 1) throw new InvalidOperationException("Time proof unavailable.");
        byte[] message = new byte[40];
        utc.CopyTo(message, 0);
        Tag("DEUS-DASH-V1/time"u8, false, message.AsSpan(8));
        phase = 2;
        return message;
    }

    /// <summary>Authenticate exact DER bytes before any local trust decision.</summary>
    public bool VerifyCertificate(ReadOnlySpan<byte> der, ReadOnlySpan<byte> proof)
    {
        if (phase != 2) return false;
        Span<byte> expected = stackalloc byte[32];
        try
        {
            if (der.IsEmpty || der.Length > 1024 || proof.Length != 64)
            {
                Dispose();
                return false;
            }
            SHA256.HashData(der, fingerprint);
            Tag("DEUS-DASH-V1/device"u8, true, expected);
            if (!CryptographicOperations.FixedTimeEquals(fingerprint, proof[..32]) ||
                !CryptographicOperations.FixedTimeEquals(expected, proof[32..]))
            {
                Dispose();
                return false;
            }
            phase = 3;
            return true;
        }
        finally { CryptographicOperations.ZeroMemory(expected); }
    }

    /// <summary>
    /// Call only after trusted local enrollment of the verified DER. The caller
    /// supplies that enrolled fingerprint and owns wiping the 16-byte password.
    /// No password or KX root is part of the returned confirmation message.
    /// </summary>
    public bool ConfirmEnrolledCertificate(ReadOnlySpan<byte> enrolledFingerprint,
        Span<byte> confirmation, Span<byte> password)
    {
        CryptographicOperations.ZeroMemory(confirmation);
        CryptographicOperations.ZeroMemory(password);
        Span<byte> derived = stackalloc byte[32];
        try
        {
            if (phase != 3 || confirmation.Length != 32 || password.Length != 16 ||
                enrolledFingerprint.Length != 32 ||
                !CryptographicOperations.FixedTimeEquals(fingerprint, enrolledFingerprint))
                return false;
            Tag("DEUS-DASH-V1/confirm"u8, true, confirmation);
            Tag("DEUS-DASH-V1/password"u8, true, derived);
            derived[..16].CopyTo(password);
            return true;
        }
        finally
        {
            CryptographicOperations.ZeroMemory(derived);
            Dispose();
        }
    }

    public void Dispose()
    {
        CryptographicOperations.ZeroMemory(root);
        CryptographicOperations.ZeroMemory(offer);
        CryptographicOperations.ZeroMemory(utc);
        CryptographicOperations.ZeroMemory(fingerprint);
        phase = 0;
    }
}
