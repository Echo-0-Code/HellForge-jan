using System.Collections.Concurrent;
using System.Text.Json;
using HellForge.LocalBackend;
using HellForge.LocalBackend.Multiplayer;

// The Steam link signs in to Steam only after the game, so that Steam's game recording starts with the game and keeps its
// sound. A library that does not exist stands for Steam: the link touches it only when it signs in. Needs no catalogue.
static class SteamJoinTests
{
    public static void Run()
    {
        const ulong account = 76561197960265729;
        var missing = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N"), "steam_api64.dll");
        var log = new ConcurrentQueue<string>();
        bool Logged(string start) => log.Any(l => l.StartsWith(start, StringComparison.Ordinal));
        void Check(bool condition, string message)
        {
            if (!condition) throw new InvalidDataException("Steam join: " + message + " Log: " + string.Join(" | ", log));
        }

        var signIn = new TaskCompletionSource();
        using (var link = new SteamPeerTransport(missing, log.Enqueue) { Account = account, GameSignIn = signIn.Task })
        {
            link.Start();
            Check(link.LocalId == account, "the account is not this machine's id before the game signs in.");
            Thread.Sleep(200);
            Check(!Logged("Co-op over Steam is off"), "Steam was used before the game signed in.");
            signIn.SetResult();
            Check(SpinWait.SpinUntil(() => Logged("Co-op over Steam is off"), TimeSpan.FromSeconds(10)), "the game's sign-in did not start the link.");
        }

        using (var link = new SteamPeerTransport(missing, log.Enqueue) { Account = account, GameSignIn = new TaskCompletionSource().Task })
        {
            link.Start();
            var closing = System.Diagnostics.Stopwatch.StartNew();
            link.Dispose();
            Check(closing.Elapsed < TimeSpan.FromSeconds(4), "a session whose game never signed in does not end at once.");
        }

        using (var link = new SteamPeerTransport(missing, log.Enqueue) { GameSignIn = new TaskCompletionSource().Task })
        {
            var refused = false;
            try { link.Start(); }
            catch (IOException) { refused = true; }
            Check(refused, "without a known account the link must start, and fail, at once.");
        }

        var signedIn = 0;
        var playFab = new PlayFabService { SignedIn = () => signedIn++ };
        var ticket = new byte[52];
        BitConverter.GetBytes(20u).CopyTo(ticket, 0);
        BitConverter.GetBytes(account).CopyTo(ticket, 12);
        using var bad = JsonDocument.Parse("{\"SteamTicket\":\"00\"}");
        playFab.Handle("/playfab/Client/LoginWithSteam", bad.RootElement);
        Check(signedIn == 0, "a refused login counted as the game signing in.");
        using var good = JsonDocument.Parse($"{{\"SteamTicket\":\"{Convert.ToHexString(ticket)}\"}}");
        playFab.Handle("/playfab/Client/LoginWithSteam", good.RootElement);
        Check(signedIn == 1, "the game's login did not say that it signed in.");
    }
}
