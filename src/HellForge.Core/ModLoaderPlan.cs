using System.Buffers.Binary;
using System.Globalization;
using System.Text;
using HellForge.Core.AssetMigration;
using HellForge.Core.GameData;

namespace HellForge.Core;

// The plan the HellForge mod loader (native/mod-loader) reads: the build's pins, the entity profile and the code mods in
// load order, as tab-separated lines (no JSON parser in the loader). Written per session next to its logs.
public static class ModLoaderPlan
{
    // [[helldivers2.exe+0x1A10268]] is the engine's loaded network configuration (HD2Runtime deposit-limit research).
    const string NetworkConfig = "helldivers2.exe\t1a10268";

    // forgeCreditChance: the share of loot caches that hold Forge Credits (ModSettings.ForgeCreditChance, else its default),
    // null to leave the game's loot roll alone.
    // warbonds: the session's mod warbonds (ModWarbonds), for their entries in the game's warbond table.
    // backendPort: where the session's backend listens, so the loader's paid-item guard can ask it (paid_guard.c).
    public static string Text(IReadOnlyList<ModManifest> codeMods, string logs, EntityProfile profile, string buildId, int? forgeCreditChance = null,
        IReadOnlyList<ModWarbonds.Warbond>? warbonds = null, int? backendPort = null)
    {
        var lines = new List<string> { "build\t" + buildId, "logs\t" + Field(logs), "network_config\t" + NetworkConfig,
            $"entity_region\t{profile.EntityRegionSize}\t{profile.MapHeader.ToLowerInvariant()}" };
        if (backendPort is > 0 and <= 65535) lines.Add(FormattableString.Invariant($"backend_port\t{backendPort}"));
        foreach (var (name, c) in profile.Components.OrderBy(c => c.Key, StringComparer.Ordinal))
            lines.Add($"component\t{name}\t{c.Offset}\t{c.Header.ToLowerInvariant()}\t{c.Index}\t{c.Indices}\t{c.Records}\t{c.RecordOffset}\t{c.Stride}");
        lines.Add("stats_schema\t" + StatsSchema.Fingerprint);
        foreach (var key in StatsSchema.Observed) lines.Add("observe\t" + key);
        if (forgeCreditChance is { } chance) lines.Add(FormattableString.Invariant($"forge_credits_chance\t{Math.Clamp(chance, 0, 100)}"));
        lines.AddRange(ModWarbonds.PlanLines(warbonds ?? []));
        // in the order given, a session's load order (ModCatalog.LoadOrder): code loads and stats apply in it, the last winning
        var mods = codeMods.Where(m => m.Enabled && m.NeedsLoader).ToList();
        // a pack of weapons has a package per weapon; the loader's table (PKG_MOD_KNOWN, 2048) also holds the patched game packages
        if (mods.Count > 64 || mods.Sum(m => m.Packages.Count) > 1024)
            throw new InvalidDataException("Mod loader plan exceeds its mod or package capacity.");
        if (mods.Sum(m => StatsData.Edits(m).Count()) is var statEdits && statEdits > StatsData.MaxEdits)
            throw new InvalidDataException($"The mods' stats edits add up to {statEdits}, over the {StatsData.MaxEdits} a session takes.");
        foreach (var mod in mods) lines.AddRange(ModLines(mod));
        if (Encoding.UTF8.GetByteCount(string.Join("\n", lines)) >= (16 << 20) - 1) throw new InvalidDataException("Mod loader plan exceeds 16 MiB.");
        return string.Join("\n", lines) + "\n";
    }

    // A network field type edit's fields after "nettype" in the plan (and after a live change's "modnet"), the mod id first:
    // the type's name, the kind and width it must have now, its minimum, and the width the mod asks.
    public static string[] NetFields(ModManifest mod, NetworkFieldTypeEdit t)
    {
        var invariant = CultureInfo.InvariantCulture;
        if (t.Name.Contains('\t') || t.Name.Contains('\n') || t.Name.Contains('\r')) throw new InvalidDataException("A network field type's name contains a tab or line break.");
        return [mod.Id, t.Name, t.ExpectKind.ToString(invariant), t.ExpectBits.ToString(invariant), t.ExpectMin.ToString(invariant), t.Bits.ToString(invariant)];
    }

    // A stats edit's fields after "stat" in the plan (and after a live change's "modstat"), the mod id first.
    public static string[] StatFields(ModManifest mod, StatsEdit e)
    {
        static string Field(string value) => value.Contains('\t') || value.Contains('\n') || value.Contains('\r')
            ? throw new InvalidDataException("A stats label contains a tab or line break.") : value;
        var invariant = CultureInfo.InvariantCulture;
        // a mod's content by name: "@<name>" for the row, "@<p|d|e>=<name>" for a reference (native stats.c numbers them)
        return [mod.Id, e.Kind, e.Component.Length == 0 ? "-" : e.Component, e.Resource.ToString("X16", invariant),
            e.RecordName != null ? "@" + Field(e.RecordName) : e.Record.ToString(invariant),
            e.Offset.ToString(invariant), e.Storage, e.ValueName != null ? $"@{e.ValueKind}={Field(e.ValueName)}" : e.Value.ToString("X8", invariant),
            e.Expect.HasValue ? e.Expect.Value.ToString("X8", invariant) : "-",
            e.Own ? "1" : "0", e.Shared ? "1" : "0", e.Unverified ? "1" : "0", Field(e.Label)];
    }

    // A mod's lines of the plan: the mod ("live": SDK 16, it may be taken out while the game runs), a code mod's version,
    // its stats edits, its network field types, its own packages, the game packages it patches and the icons it builds.
    static IEnumerable<string> ModLines(ModManifest mod)
    {
        if (mod.HasCode && mod.DllPath == null) throw new InvalidDataException($"{mod.Id} is a source mod that was not built for this session.");
        yield return $"mod\t{mod.Id}\t{Field(mod.Folder)}\t{(mod.HasCode ? Field(mod.DllPath!) : "-")}{(mod.HasCode && mod.Live ? "\tlive" : "")}";
        // a code mod's version, for modloader.log beside its DLL's SHA-256 (older loaders skip the line)
        if (mod.HasCode && OneLine(mod.Version) is { Length: > 0 } version) yield return $"mod_version\t{mod.Id}\t{version}";
        foreach (var e in StatsData.Edits(mod)) yield return "stat\t" + string.Join('\t', StatFields(mod, e));
        foreach (var t in mod.NetworkFieldTypes) yield return "nettype\t" + string.Join('\t', NetFields(mod, t));
        foreach (var p in mod.Packages) yield return $"package\t{mod.Id}\t{p.Id:x16}\t{(p.Session ? "session" : "request")}";
        foreach (var a in mod.PatchedArchives) yield return $"archive\t{mod.Id}\t{a:x16}";
        foreach (var (package, bank) in mod.SoundBanks) yield return $"bank\t{mod.Id}\t{package:x16}\t{bank:x16}";
        foreach (var i in mod.Icons) yield return $"icon\t{mod.Id}\t{i:x16}";
        foreach (var paint in mod.Paints) yield return paint.PlanLine(mod.Id);
    }

    static string Field(string value) => value.Contains('\t') || value.Contains('\n') || value.Contains('\r')
        ? throw new InvalidDataException("A path in the mod loader plan contains a tab or line break.") : value;

    // free text, on one line of at most 63 characters (the loader's room)
    static string OneLine(string value)
    {
        var line = new string([.. value.Select(c => char.IsControl(c) ? ' ' : c)]).Trim();
        return line.Length > 63 ? line[..63] : line;
    }
}
