using Avalonia.Threading;
using HellForge.Core;

namespace HellForge.Launcher;

// Turning co-op over Steam relays on while a Linux session runs (CoopRelaysSwitch).
public partial class MainWindow
{
    // Linux: the game's lobby browser asked to turn co-op over Steam relays on (the session's backend wrote the ask in its
    // folder; CoopRelaysSwitch). The launcher, outside the session's network namespace, opens it (hf-coop-relays.sh),
    // keeps the switch on and answers. Any mod in the game can send that ask, so the player confirms it in this window
    // first; the game is told to ask again, since alt-tabbing here takes longer than it waits. One at a time.
    bool coopRelaysBusy, coopRelaysConfirmed;
    void ServeCoopRelays(string run)
    {
        if (!OperatingSystem.IsLinux() || coopRelaysBusy || paths.InstallRoot is not { } install) return;
        var backend = Path.Combine(run, "backend");
        if (!CoopRelaysSwitch.TakeRequest(backend)) return;
        if (!coopRelaysConfirmed && SteamUdpBox.IsChecked != true)
        {
            try { CoopRelaysSwitch.WriteAnswer(backend, false, "HellForge's launcher window asks you to confirm it first. Confirm there, then try again"); }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException) { Append("Could not answer the session: " + error.Message, Orange); }
            _ = ConfirmCoopRelaysAsync();
            return;
        }
        (coopRelaysBusy, coopRelaysConfirmed) = (true, false);
        Append("The game's lobby browser asked to turn co-op over Steam relays on; opening it for this session...", LauncherLine);
        ProfileStore.SaveSteamUdp(paths, true);
        SteamUdpBox.IsChecked = true;
        _ = Task.Run(() =>
        {
            var (open, message, log) = CoopRelaysSwitch.TurnOn(install, TimeSpan.FromSeconds(50));
            var answer = open ? "" : message + ". It is on from the next session: STOP, then PLAY, to join";
            try { CoopRelaysSwitch.WriteAnswer(backend, open, answer); }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException) { log += "\nCould not answer the session: " + error.Message; }
            Dispatcher.UIThread.Post(() =>
            {
                coopRelaysBusy = false;
                foreach (var line in log.Split('\n', StringSplitOptions.RemoveEmptyEntries)) Append(line, LauncherLine);
                Append(open ? "Co-op over Steam relays is on for this session (UDP to Valve's relays only) and stays on (Settings > Multiplayer)."
                    : "Co-op over Steam relays could not open in this session: " + message + ". It is on from the next session.", open ? LauncherLine : Orange);
            });
        });
    }

    async Task ConfirmCoopRelaysAsync()
    {
        if (ConfirmOverlay.IsVisible) return;
        ConfirmTitle.Text = "Turn on co-op over Steam relays?";
        ConfirmText.Text = "The game asked for it, so that you can join other players. It lets this session's network reach Valve's relay " +
            "servers over UDP, and no other address. It stays on until you turn it off in Settings > Multiplayer. If you did not ask for this in " +
            "the game, a mod did: choose Not now.";
        (ConfirmCancel.Content, ConfirmStop.Content) = ("Not now", "Turn on");
        ConfirmButtons.IsVisible = true;
        ConfirmOverlay.IsVisible = true;
        confirm = new TaskCompletionSource<bool>();
        coopRelaysConfirmed = await confirm.Task;
        ConfirmOverlay.IsVisible = false;
        if (coopRelaysConfirmed) Append("Confirmed. Choose it in the game's lobby browser again to open it for this session.", LauncherLine);
    }
}
