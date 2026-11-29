using HellForge.Core;

namespace HellForge.Session;

// run/timings.txt, not session.log: the steps' times are for load-time analysis, not for the player.
sealed partial class PlaySession
{
    StepClock? steps;

    void StartStepClock()
    {
        var timings = Path.Combine(run, "timings.txt");
        steps = new StepClock(line =>
        {
            try { File.AppendAllText(timings, DateTime.UtcNow.ToString("HH:mm:ss.fff ") + line + "\n"); }
            catch (IOException) { }
        });
    }

    void Step(string name) => steps?.Mark(name);
}
