using System.Diagnostics;

namespace HellForge.Core;

// How long each step of starting a session takes, one "timing:" line per step, so a slow start can be read from the
// session's logs (ai-shared load-times) instead of guessed from file times. A step's time runs from the step before.
public sealed class StepClock(Action<string> write)
{
    readonly Stopwatch clock = Stopwatch.StartNew();
    long last;

    public void Mark(string step)
    {
        var now = clock.ElapsedMilliseconds;
        write($"timing: {step} {now - last} ms (at {now} ms)");
        last = now;
    }
}
