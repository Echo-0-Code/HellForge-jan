using System.Text;

namespace HellForge.Core.GameData;

// A built package: its key, and the size and time of its files.
sealed record BuiltPackage(string Key, List<string> Stamps);

// The packages of a mod that a new version leaves as they were: linked from the earlier build's folder instead of built
// again. A pack with a package per boss or vehicle then builds the one that changed.
static class KeptPackages
{
    // A package's archive and both sidecars, which a package always has.
    static string[] Files(string name) => [name, name + ".gpu_resources", name + ".stream"];

    // A key for each package that is built from its own lines and files alone, by its archive's name.
    public static Dictionary<string, string> Keys(DataSpec spec, string modFolder, string build)
    {
        var keys = new Dictionary<string, string>(StringComparer.Ordinal);
        foreach (var patch in spec.Patches)
        {
            if (patch is not { Package: { } package, Source: { } source }) continue;
            var text = new StringBuilder("package\n").Append(build).Append(source.Text).Append('\n');
            foreach (var input in source.Inputs) text.Append(input).Append(' ').Append(ModDataCache.FileHash(Path.Combine(modFolder, input))).Append('\n');
            keys[ModDataBuilder.PackageFile(package)] = ModDataCache.Hex(text);
        }
        return keys;
    }

    // The earlier build's folder of each package with the same key. One whose files have another size or time than its build
    // left is not taken: staged files are links to them, so something written over one of those changed them too.
    public static Dictionary<string, string> Find(IReadOnlyDictionary<string, string> keys, IEnumerable<(string Folder, IReadOnlyDictionary<string, BuiltPackage> Packages)> earlier,
        Action<string>? log)
    {
        var kept = earlier.SelectMany(e => e.Packages.Where(p => keys.GetValueOrDefault(p.Key) == p.Value.Key && Stamps(e.Folder, p.Key) is { } now && now.SequenceEqual(p.Value.Stamps))
            .Select(p => (Name: p.Key, e.Folder))).DistinctBy(p => p.Name).ToDictionary(p => p.Name, p => p.Folder, StringComparer.Ordinal);
        if (kept.Count > 0) log?.Invoke($"{kept.Count} of {keys.Count} packages are unchanged and kept.");
        return kept;
    }

    public static List<string> Place(IReadOnlyDictionary<string, string> kept, string output)
    {
        var placed = new List<string>();
        foreach (var (name, folder) in kept)
            foreach (var file in Files(name))
            {
                FileLinks.LinkOrCopy(Path.Combine(folder, file), Path.Combine(output, file), link: true);
                placed.Add(file);
            }
        return placed;
    }

    public static Dictionary<string, BuiltPackage> Record(IReadOnlyDictionary<string, string> keys, string folder) =>
        keys.Where(k => Stamps(folder, k.Key) != null).ToDictionary(k => k.Key, k => new BuiltPackage(k.Value, Stamps(folder, k.Key)!));

    static List<string>? Stamps(string folder, string name)
    {
        var files = Files(name).Select(f => new FileInfo(Path.Combine(folder, f))).ToList();
        return files.All(f => f.Exists) ? [.. files.Select(f => FormattableString.Invariant($"{f.Length} {f.LastWriteTimeUtc.Ticks}"))] : null;
    }
}
