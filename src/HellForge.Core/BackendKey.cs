using System.Security.Cryptography;
using System.Text;

namespace HellForge.Core;

// The key a session's backend asks for on its own routes (/hellforge/*), new for each session: loopback alone lets every
// program and every Windows user of this PC call them. The session runner makes it and hands it on in its environment to
// the backend and to mods-stage, which writes it into the mod loader's plan. Launchers read it from <run>/backend/ready.json.
// The game's own services (sign-in, missions) take no key, since the game cannot send one.
public static class BackendKey
{
    public const string Variable = "HELLFORGE_BACKEND_KEY", Header = "X-HellForge-Key";

    public static string New() => Convert.ToHexStringLower(RandomNumberGenerator.GetBytes(32));

    public static bool IsKey(string? key) => key is { Length: 64 } && key.All(char.IsAsciiHexDigitLower);

    // The session's key as its runner handed it on; null outside a session.
    public static string? OfSession => Environment.GetEnvironmentVariable(Variable) is var key && IsKey(key) ? key : null;

    public static bool Matches(string key, string? given) =>
        given != null && CryptographicOperations.FixedTimeEquals(Encoding.UTF8.GetBytes(key), Encoding.UTF8.GetBytes(given));

    // The mod loader plan's line (native/mod-loader/paid_guard.c); nothing without a key.
    public static string PlanLine(string? key) => IsKey(key) ? "backend_key\t" + key + "\n" : "";
}
