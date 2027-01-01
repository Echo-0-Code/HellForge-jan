using System.Collections.Concurrent;
using System.Security.Cryptography;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace HellForge.Core;

// SHA-256 of big files that seldom change (a folder mod's models and textures), kept while a file's size and time are
// unchanged. Every start of a session and every change of the Mods page reads these hashes, and a pack can hold gigabytes.
// For comparing and caching only: what checks a download (ModSync) hashes the bytes themselves.
public static class FileHashes
{
    internal const string StoreName = ".file-hashes.json";
    // smaller files are hashed as fast as they are looked up
    const long Smallest = 256 * 1024;
    // a file written again within one tick of the clock keeps its time, so a fresh one is not kept
    static readonly TimeSpan Settled = TimeSpan.FromSeconds(3);

    sealed record Known(long Length, long Written, string Hash);
    sealed class Store { public readonly ConcurrentDictionary<string, Known> Files = new(StringComparer.OrdinalIgnoreCase); public volatile bool Changed; }
    static readonly ConcurrentDictionary<string, Lazy<Store>> stores = new(StringComparer.OrdinalIgnoreCase);

    // The file's SHA-256 in upper case hex.
    public static string Sha256(string path)
    {
        var info = new FileInfo(path);
        if (!info.Exists || info.Length < Smallest || Cache(info) is not { } cache) return Read(path);
        var store = stores.GetOrAdd(cache, c => new(() => Load(c))).Value;
        if (store.Files.TryGetValue(info.FullName, out var known) && known.Length == info.Length && known.Written == info.LastWriteTimeUtc.Ticks) return known.Hash;
        var hash = Read(path);
        var after = new FileInfo(path);
        if (after.Exists && after.Length == info.Length && after.LastWriteTimeUtc == info.LastWriteTimeUtc && DateTime.UtcNow - after.LastWriteTimeUtc > Settled)
        {
            store.Files[info.FullName] = new(info.Length, info.LastWriteTimeUtc.Ticks, hash);
            store.Changed = true;
        }
        return hash;
    }

    // Writes what was hashed since the last save beside the unpacked zips, for the next process.
    public static void Save()
    {
        foreach (var (cache, lazy) in stores)
        {
            if (!lazy.IsValueCreated || !lazy.Value.Changed) continue;
            lazy.Value.Changed = false;
            var saved = new JsonObject();
            foreach (var (path, known) in lazy.Value.Files.Where(f => File.Exists(f.Key)))
                saved[path] = new JsonObject { ["length"] = known.Length, ["written"] = known.Written, ["hash"] = known.Hash };
            ModArchives.WriteWhole(Path.Combine(cache, StoreName), saved.ToJsonString());
        }
    }

    // The mods folder's .unpacked that a mod's file belongs to; null for a file elsewhere, which is not kept.
    static string? Cache(FileInfo file)
    {
        for (var (folder, depth) = (file.Directory, 0); folder != null && depth < 12; (folder, depth) = (folder.Parent, depth + 1))
        {
            if (string.Equals(folder.Name, ModArchives.UnpackedFolder, StringComparison.OrdinalIgnoreCase)) return folder.FullName;
            var beside = Path.Combine(folder.FullName, ModArchives.UnpackedFolder);
            if (Directory.Exists(beside)) return beside;
        }
        return null;
    }

    static Store Load(string cache)
    {
        var store = new Store();
        try
        {
            if (JsonNode.Parse(File.ReadAllText(Path.Combine(cache, StoreName))) is not JsonObject saved) return store;
            foreach (var (path, entry) in saved)
                if (entry is JsonObject e && (long?)e["length"] is long length && (long?)e["written"] is long written && (string?)e["hash"] is { Length: 64 } hash)
                    store.Files[path] = new(length, written, hash);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or JsonException or InvalidOperationException or FormatException) { }
        return store;
    }

    static string Read(string path)
    {
        using var stream = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete, 1 << 20);
        return Convert.ToHexString(SHA256.HashData(stream));
    }
}
