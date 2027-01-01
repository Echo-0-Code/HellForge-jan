using System.Text;

namespace HellForge.Core;

// Files HellForge replaces whole: a reader, a crash or a power cut sees the old contents or the new ones, never half.
public static class SafeFile
{
    // How long Lock waits for another change of the same file. One takes milliseconds; the wait may be on the launcher's UI.
    static readonly TimeSpan LockWait = TimeSpan.FromSeconds(3);

    public static void Write(string path, string text) => Write(path, new UTF8Encoding(false).GetBytes(text));

    // prepare: called with the finished temporary file, before it takes the file's place (its access rights, say).
    public static void Write(string path, byte[] contents, Action<string>? prepare = null) => Replace(path, file => file.Write(contents), prepare);

    public static void Copy(string from, string to)
    {
        using var source = new FileStream(from, FileMode.Open, FileAccess.Read, FileShare.Read);
        Replace(to, source.CopyTo);
    }

    // The temporary file has a name of its own, as another process may write the same file now. ModsHold.Bare knows the form.
    static void Replace(string path, Action<Stream> write, Action<string>? prepare = null)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(path))!);
        var temporary = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
        try
        {
            using (var file = new FileStream(temporary, FileMode.CreateNew, FileAccess.Write, FileShare.None))
            {
                write(file);
                file.Flush(flushToDisk: true);
            }
            prepare?.Invoke(temporary);
            File.Move(temporary, path, overwrite: true);
        }
        finally { File.Delete(temporary); }
    }

    public static string LockName(string fileName) => "." + fileName + ".lock";

    // Held from the read to the write of a change, so that another program's or thread's change is not lost in between.
    // The lock file stays: deleting it would let two programs hold a lock of the same name.
    public static IDisposable Lock(string path)
    {
        var folder = Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(path))!).FullName;
        var file = Path.Combine(folder, LockName(Path.GetFileName(path)));
        var start = Environment.TickCount64;
        while (true)
        {
            try { return new FileStream(file, FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.None); }
            // the plain IOException is a sharing violation; its subclasses (no folder, too long a path) do not pass by waiting
            catch (IOException error) when (error.GetType() == typeof(IOException))
            {
                if (Environment.TickCount64 - start > LockWait.TotalMilliseconds)
                    throw new IOException($"{Path.GetFileName(path)} is being changed by another program; try again.", error);
                Thread.Sleep(15);
            }
        }
    }
}
