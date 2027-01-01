using System.ComponentModel;
using System.Runtime.InteropServices;
using System.Runtime.Versioning;

namespace HellForge.Core;

// Files with a secret in them, such as a saved Steam sign-in. Only the user may read them, and on Windows a sandboxed
// game may not either: low integrity alone stops writing, not reading, so the file carries a label that refuses reads
// from below ("no read up"). Encrypting for the Windows user would not help, since the sandboxed game runs as that user.
public static class PrivateFile
{
    const string NoReadUp = "S:(ML;;NWNR;;;ME)";
    const uint Label = 0x10;

    static string AppData(string folder) => Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), folder, "steam-login.json");
    public static string SteamLogin { get; } = AppData("HellForge");
    public static string MigratorSteamLogin { get; } = AppData("hellforge-migrator");

    // Replaces a file whole. The content is written only once the new file is closed to everyone else, so nobody can have
    // opened it before.
    public static void Replace(string path, ReadOnlySpan<byte> content)
    {
        var folder = Path.GetDirectoryName(Path.GetFullPath(path))!;
        if (OperatingSystem.IsWindows()) Directory.CreateDirectory(folder);
        else Directory.CreateDirectory(folder, UnixFileMode.UserRead | UnixFileMode.UserWrite | UnixFileMode.UserExecute);
        var temporary = path + $".{Guid.NewGuid():N}.tmp";
        var options = new FileStreamOptions { Mode = FileMode.CreateNew, Access = FileAccess.Write, Share = FileShare.None };
        if (!OperatingSystem.IsWindows()) options.UnixCreateMode = UnixFileMode.UserRead | UnixFileMode.UserWrite;
        try
        {
            new FileStream(temporary, options).Dispose();
            HideFromSandbox(temporary);
            using (var stream = new FileStream(temporary, FileMode.Open, FileAccess.Write, FileShare.None)) stream.Write(content);
            File.Move(temporary, path, overwrite: true);
        }
        finally
        {
            if (File.Exists(temporary)) File.Delete(temporary);
        }
    }

    // Labels a file written before HellForge did so, or by another tool. Nothing to do without the file, or on Linux, where
    // the sandbox has no home folder. Throws when Windows refuses.
    public static void HideFromSandbox(string path)
    {
        if (!OperatingSystem.IsWindows() || !File.Exists(path) || IsHidden(path)) return;
        if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(NoReadUp, 1, out var descriptor, out _)) throw new Win32Exception();
        try
        {
            if (!SetFileSecurityW(path, Label, descriptor)) throw new Win32Exception();
        }
        finally { LocalFree(descriptor); }
    }

    // Whether a low-integrity process is refused this file.
    [SupportedOSPlatform("windows")]
    internal static bool IsHidden(string path)
    {
        GetFileSecurityW(path, Label, 0, 0, out var size);
        if (size == 0) return false;
        var descriptor = Marshal.AllocHGlobal((int)size);
        try
        {
            if (!GetFileSecurityW(path, Label, descriptor, size, out _) ||
                !ConvertSecurityDescriptorToStringSecurityDescriptorW(descriptor, 1, Label, out var text, out _)) return false;
            try { return Marshal.PtrToStringUni(text) is { } label && label.Contains("NR", StringComparison.Ordinal) && label.EndsWith(";;;ME)", StringComparison.Ordinal); }
            finally { LocalFree(text); }
        }
        finally { Marshal.FreeHGlobal(descriptor); }
    }

    [DllImport("advapi32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    static extern bool ConvertStringSecurityDescriptorToSecurityDescriptorW(string text, uint revision, out nint descriptor, out uint size);

    [DllImport("advapi32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    static extern bool ConvertSecurityDescriptorToStringSecurityDescriptorW(nint descriptor, uint revision, uint information, out nint text, out uint length);

    [DllImport("advapi32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    static extern bool SetFileSecurityW(string path, uint information, nint descriptor);

    [DllImport("advapi32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    static extern bool GetFileSecurityW(string path, uint information, nint descriptor, uint length, out uint needed);

    [DllImport("kernel32.dll")]
    static extern nint LocalFree(nint memory);
}
