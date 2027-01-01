using System.IO.Compression;
using System.Security.Cryptography;
using System.Text.Json;

namespace HellForge.Core;

// Mods kept as zips: each <mods>/<name>.zip is unpacked into <mods>/.unpacked/<name>-<content hash> (once per content)
// and loaded from there; the mod may be wherever ModSources finds it (in wrapper folders, in a zip inside it). A zip removed
// or replaced takes its unpacked copy with it at the next load (a copy still in use, such as a code mod's DLL in a
// running game, is removed at a later load). No entry may be written outside the unpacked folder, and no zip may unpack
// to more than OtherArchives allows.
public static class ModArchives
{
    public const string UnpackedFolder = ".unpacked";

    public static List<(string Archive, string? Root, string? Problem)> Sync(string modsFolder)
    {
        var results = new List<(string, string?, string?)>();
        var cache = Path.Combine(modsFolder, UnpackedFolder);
        var keep = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        var archives = Directory.GetFiles(modsFolder, "*.zip").Order(StringComparer.OrdinalIgnoreCase).ToList();
        foreach (var archive in archives)
        {
            try
            {
                var target = UnpackedFolderOf(cache, archive);
                keep.Add(Path.GetFileName(target));
                // a copy holding only a zip: unpacked by a HellForge that left zips inside zips closed (OpenInner)
                if (Directory.Exists(target) && ModSources.Search(target) is [{ Zip: true }]) Directory.Delete(target, recursive: true);
                if (!Directory.Exists(target)) Unpack(archive, target);
                results.Add((archive, ManifestRoot(target), null));
            }
            catch (Exception error) when (error is InvalidDataException or IOException or UnauthorizedAccessException) { results.Add((archive, null, error.Message)); }
        }
        if (archives.Count > 0) SaveHashes(cache, archives);
        RemoveStale(cache, keep);
        return results;
    }

    // The unpacked copies of zips no longer in the mods folder.
    static void RemoveStale(string cache, HashSet<string> keep)
    {
        foreach (var stale in Directory.Exists(cache) ? Directory.GetDirectories(cache).Where(d => !keep.Contains(Path.GetFileName(d)) && !Unpacking(d)) : [])
            try { Directory.Delete(stale, recursive: true); } catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
    }

    // Another load's unpack in progress (Unpack's staging folder): the launcher's page and Add mods read the mods folder at
    // the same time, and one deleting the other's staging left an installed mod unloaded, so an update went in beside it.
    static bool Unpacking(string folder)
    {
        try { return Path.GetFileName(folder).Contains(".partial-", StringComparison.Ordinal) && DateTime.UtcNow - Directory.GetLastWriteTimeUtc(folder) < TimeSpan.FromHours(1); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { return true; }
    }

    // Where a zip of the mods folder is unpacked: <cache>/<zip name>-<content hash> (cache: the mods folder's .unpacked).
    internal static string UnpackedFolderOf(string cache, string archive)
    {
        LoadHashes(cache);
        return Path.Combine(cache, Path.GetFileNameWithoutExtension(archive) + "-" + ContentHash(archive));
    }

    // A zip's content hash, kept while its size and time are unchanged: the Mods page loads the mods on every change, and
    // hashing a pack of hundreds of MB each time made it lag. Kept across runs too (mods/.unpacked/.zip-hashes.json): the
    // launcher and each session's mod staging are new processes, and read every zip again (678 MB on a tester's PC).
    static readonly System.Collections.Concurrent.ConcurrentDictionary<string, (long Length, DateTime Written, string Hash)> hashes = new(StringComparer.OrdinalIgnoreCase);
    const string HashesName = ".zip-hashes.json";
    static readonly HashSet<string> hashesLoaded = new(StringComparer.OrdinalIgnoreCase);

    static string ContentHash(string archive)
    {
        var info = new FileInfo(archive);
        if (hashes.TryGetValue(info.FullName, out var known) && known.Length == info.Length && known.Written == info.LastWriteTimeUtc) return known.Hash;
        string hash;
        using (var stream = File.OpenRead(archive)) hash = Convert.ToHexStringLower(SHA256.HashData(stream))[..12];
        hashes[info.FullName] = (info.Length, info.LastWriteTimeUtc, hash);
        return hash;
    }

    // The saved hashes of the zips in a mods folder, read once per process (a broken or missing file: none).
    static void LoadHashes(string cache)
    {
        lock (hashesLoaded) if (!hashesLoaded.Add(cache)) return;
        RemoveLeftPartials(cache);
        try
        {
            if (System.Text.Json.Nodes.JsonNode.Parse(File.ReadAllText(Path.Combine(cache, HashesName))) is not System.Text.Json.Nodes.JsonObject saved) return;
            foreach (var (path, entry) in saved)
                if (entry is System.Text.Json.Nodes.JsonObject e && (long?)e["length"] is long length && (long?)e["written"] is long written && (string?)e["hash"] is { Length: 12 } hash)
                    hashes.TryAdd(path, (length, new DateTime(written, DateTimeKind.Utc), hash));
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or JsonException or InvalidOperationException or FormatException) { }
    }

    // The hashes of the zips there now, written whole (another process writing at the same time: the last one stays).
    static void SaveHashes(string cache, IEnumerable<string> archives)
    {
        var saved = new System.Text.Json.Nodes.JsonObject();
        foreach (var archive in archives)
            if (hashes.TryGetValue(Path.GetFullPath(archive), out var known))
                saved[Path.GetFullPath(archive)] = new System.Text.Json.Nodes.JsonObject { ["length"] = known.Length, ["written"] = known.Written.Ticks, ["hash"] = known.Hash };
        try { Directory.CreateDirectory(cache); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { return; }
        WriteWhole(Path.Combine(cache, HashesName), saved.ToJsonString());
    }

    // A cache file written whole through a partial of its own, as another process may write it at the same time (the last
    // one stays). Best effort: when another process holds the file, it keeps its old contents and the partial goes. Each
    // failed write left its partial: a launcher listing the mods every 5 s while it held the file made 720 an hour (#331).
    internal static void WriteWhole(string path, string text)
    {
        var partial = path + "." + Guid.NewGuid().ToString("N")[..8] + PartialSuffix;
        try
        {
            File.WriteAllText(partial, text);
            File.Move(partial, path, overwrite: true);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
        finally
        {
            try { File.Delete(partial); }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
        }
    }

    const string PartialSuffix = ".partial";

    // The cache files' partials that earlier HellForge versions left behind (#331), once per process. Only those older than
    // a minute: a younger one may be another process's write in progress.
    static void RemoveLeftPartials(string cache)
    {
        try
        {
            if (!Directory.Exists(cache)) return;
            foreach (var name in new[] { HashesName, ShippedName, FileHashes.StoreName })
                foreach (var partial in Directory.EnumerateFiles(cache, name + ".*" + PartialSuffix))
                    if (DateTime.UtcNow - File.GetLastWriteTimeUtc(partial) > TimeSpan.FromMinutes(1)) File.Delete(partial);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
    }

    // The files a zipped mod ships, by their path in its folder (the one holding its manifest), with their SHA-256: what
    // friends compare (ModCatalog.Digest), whatever the mod writes into its unpacked folder as it runs. Kept while the
    // zip's size and time are unchanged. Null when the zip cannot be read.
    static readonly System.Collections.Concurrent.ConcurrentDictionary<string, (long Length, DateTime Written, IReadOnlyDictionary<string, string> Files)> shipped = new(StringComparer.OrdinalIgnoreCase);

    // archive: the zip's name in the mods folder (ModManifest.Archive); folder: the mod's, in mods/.unpacked. The files
    // come from the zip they are in (a zip inside it, for a zip of a zip: ModSources.ReadZip), by their path in the mod's
    // folder, as the mod zipped on its own gives them. Null too when that zip's mod is not this folder.
    internal static IReadOnlyDictionary<string, string>? Shipped(string archive, string folder)
    {
        // the folder's place in its unpacked copy (mods/.unpacked/<zip>-<hash>): its place in the zip it came from
        var full = Path.TrimEndingDirectorySeparator(Path.GetFullPath(folder));
        static bool InCache(string path) => string.Equals(Path.GetFileName(Path.GetDirectoryName(path)), UnpackedFolder, StringComparison.OrdinalIgnoreCase);
        string? root = full;
        for (var depth = 0; root != null && !InCache(root); depth++) root = depth < ModSources.MaxDepth ? Path.GetDirectoryName(root) : null;
        if (root == null) return null;
        var relative = root == full ? "" : Path.GetRelativePath(root, full).Replace('\\', '/');
        var cache = Path.GetDirectoryName(root)!;
        var info = new FileInfo(Path.Combine(Path.GetDirectoryName(cache)!, archive));
        var key = info.FullName + "|" + full;
        LoadShipped(cache);
        if (shipped.TryGetValue(key, out var known) && known.Length == info.Length && known.Written == info.LastWriteTimeUtc) return known.Files;
        try
        {
            var files = ModSources.ReadZip(info.FullName, level =>
            {
                if (level.Path != relative) return null;
                var hashed = new Dictionary<string, string>(StringComparer.Ordinal);
                foreach (var (name, entry) in level.Shipped())
                {
                    using var stream = entry.Open();
                    hashed[name] = Convert.ToHexString(SHA256.HashData(stream));
                }
                return hashed;
            });
            if (files == null) return null;
            shipped[key] = (info.Length, info.LastWriteTimeUtc, files);
            SaveShipped(cache);
            return files;
        }
        catch (Exception error) when (error is InvalidDataException or IOException or UnauthorizedAccessException) { return null; }
    }

    // The files zipped mods ship, kept across runs (mods/.unpacked/.zip-files.json) as the zips' hashes are: each session
    // start computed the modlist code by decompressing every gameplay zip again (127 MB for one of a tester's mods).
    const string ShippedName = ".zip-files.json";
    static readonly HashSet<string> shippedLoaded = new(StringComparer.OrdinalIgnoreCase);

    static void LoadShipped(string cache)
    {
        lock (shippedLoaded) if (!shippedLoaded.Add(cache)) return;
        try
        {
            if (System.Text.Json.Nodes.JsonNode.Parse(File.ReadAllText(Path.Combine(cache, ShippedName))) is not System.Text.Json.Nodes.JsonObject saved) return;
            foreach (var (key, entry) in saved)
                if (entry is System.Text.Json.Nodes.JsonObject e && (long?)e["length"] is long length && (long?)e["written"] is long written &&
                    e["files"] is System.Text.Json.Nodes.JsonObject list)
                    shipped.TryAdd(key, (length, new DateTime(written, DateTimeKind.Utc),
                        list.Where(f => f.Value is not null).ToDictionary(f => f.Key, f => (string)f.Value!, StringComparer.Ordinal)));
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or JsonException or InvalidOperationException or FormatException) { }
    }

    // The zips of this mods folder that still are there, written whole.
    static void SaveShipped(string cache)
    {
        var mods = Path.GetDirectoryName(cache)! + Path.DirectorySeparatorChar;
        var saved = new System.Text.Json.Nodes.JsonObject();
        foreach (var (key, entry) in shipped)
        {
            var zip = key[..key.IndexOf('|')];
            if (!zip.StartsWith(mods, StringComparison.OrdinalIgnoreCase) || !File.Exists(zip)) continue;
            var files = new System.Text.Json.Nodes.JsonObject();
            foreach (var (name, hash) in entry.Files) files[name] = hash;
            saved[key] = new System.Text.Json.Nodes.JsonObject { ["length"] = entry.Length, ["written"] = entry.Written.Ticks, ["files"] = files };
        }
        WriteWhole(Path.Combine(cache, ShippedName), saved.ToJsonString());
    }

    // The zip's files in target, with the zips inside it opened (OpenInner).
    internal static void Unpack(string archive, string target)
    {
        // A staging folder of its own, so the launcher and a starting session can unpack the same zip at once.
        var staging = target + ".partial-" + Guid.NewGuid().ToString("N")[..8];
        try
        {
            Extract(archive, staging, "the zip");
            OpenInner(staging);
            try { Directory.Move(staging, target); }
            catch (IOException) when (Directory.Exists(target)) { Directory.Delete(staging, recursive: true); }
        }
        catch
        {
            try { Directory.Delete(staging, recursive: true); } catch (IOException) { }
            throw;
        }
    }

    // No entry may land outside destination: no absolute or parent paths. At most OtherArchives' files and bytes, as for a
    // .rar or .7z: a few kilobytes of zip can unpack to more than the drive holds. label names the zip in a refusal.
    static void Extract(string archive, string destination, string label)
    {
        using var zip = ZipFile.OpenRead(archive);
        var root = Path.GetFullPath(destination) + Path.DirectorySeparatorChar;
        Directory.CreateDirectory(destination);
        foreach (var entry in OtherArchives.Within(zip, label))
        {
            var name = entry.FullName.Replace('\\', '/');
            if (name.StartsWith('/') || name.Contains(':') || name.Split('/').Any(part => part == ".."))
                throw new InvalidDataException($"{label} contains an unsafe path ({entry.FullName}).");
            var path = Path.GetFullPath(Path.Combine(destination, name));
            if (!path.StartsWith(root, StringComparison.OrdinalIgnoreCase))
                throw new InvalidDataException($"{label} contains an unsafe path ({entry.FullName}).");
            if (name.EndsWith('/')) { Directory.CreateDirectory(path); continue; }
            Directory.CreateDirectory(Path.GetDirectoryName(path)!);
            entry.ExtractToFile(path, overwrite: false);
        }
    }

    // A zip inside the unpacked archive opened in its place, while the archive holds no mod but that zip (ModSources):
    // a download that zips the mod's zip again. MaxInnerZips deep at most.
    internal static void OpenInner(string folder)
    {
        for (var opened = 0; ModSources.Search(folder) is [{ Zip: true } inner]; opened++)
        {
            if (opened == ModSources.MaxInnerZips)
                throw new InvalidDataException($"it holds zips inside zips more than {ModSources.MaxInnerZips} deep ({inner.Path}): unpack them, and add the mod's own zip or folder.");
            var next = folder + ".inner-" + Guid.NewGuid().ToString("N")[..8];
            try { Extract(ModSources.PathIn(folder, inner.Path), next, $"the zip inside it ({inner.Path})"); }
            catch
            {
                try { if (Directory.Exists(next)) Directory.Delete(next, recursive: true); } catch (IOException) { }
                throw;
            }
            Directory.Delete(folder, recursive: true);
            Directory.Move(next, folder);
        }
    }

    // The folder of the mod the unpacked archive holds (ModSources); else why it holds none, or more than one.
    internal static string ManifestRoot(string unpacked)
    {
        var found = ModSources.Search(unpacked);
        if (found is [{ Zip: false } mod]) return ModSources.PathIn(unpacked, mod.Path);
        if (found.Count > 1) throw new InvalidDataException(ModSources.SeveralReason(found));
        if (found is [{ Zip: true } zip]) throw new InvalidDataException($"it holds {zip.Path}, a zip, and no mod.");
        throw new InvalidDataException(ModSources.Wrappers(unpacked).Select(NotAModReason).FirstOrDefault(reason => reason != null) ?? ModSources.NoModReason);
    }

    // Why an archive that holds no mod was added, when it is a known kind of not-a-mod: HD2Runtime's mod template (a
    // starter for writing HD2Runtime mods, which players took for HD2Runtime itself: 0.1.8 reports), or an HD2Runtime
    // mod's unbuilt sources. Null when it is neither.
    internal static string? NotAModReason(string folder)
    {
        var descriptor = Path.Combine(folder, "hd2runtime.json");
        if (!File.Exists(descriptor) || CosmeticPacks.IsPack(folder)) return null;
        string name = "", guid = "";
        try
        {
            using var document = JsonDocument.Parse(File.ReadAllText(descriptor));
            if (document.RootElement.TryGetProperty("name", out var n) && n.ValueKind == JsonValueKind.String) name = n.GetString()!;
            if (document.RootElement.TryGetProperty("guid", out var g) && g.ValueKind == JsonValueKind.String) guid = g.GetString()!;
        }
        catch (Exception error) when (error is JsonException or IOException) { }
        if (guid == "auto" || name == "My HD2 Mod")
            return "this is HD2Runtime's mod template, a starter for writing HD2Runtime mods, not a mod to play. To run HD2Runtime, add " +
                "its runtime zip (HD2Runtime-<version>-runtime.zip) and Bingus Shared Loader instead.";
        return $"this is the source of an HD2Runtime mod{(name.Length > 0 ? $" ({name})" : "")}, not a built one: add the mod's released zip (with " +
            $"{CosmeticPacks.ManifestName}), or build it with its build.cmd first.";
    }
}
