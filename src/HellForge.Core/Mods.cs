using System.Buffers.Binary;
using System.Globalization;
using System.IO.Compression;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Text.RegularExpressions;
using HellForge.Core.AssetMigration;
using HellForge.Core.GameData;

namespace HellForge.Core;

public static partial class ModCatalog
{
    public const string ManifestName = "hellforge-mod.json";
    // The manifest name of mods made before the rename (HD2 Beyond The Stars), still read.
    public const string LegacyManifestName = "bts-mod.json";

    // A folder's manifest, under the current or the legacy name; null when it has none.
    public static string? ManifestIn(string folder) =>
        File.Exists(Path.Combine(folder, ManifestName)) ? Path.Combine(folder, ManifestName)
        : File.Exists(Path.Combine(folder, LegacyManifestName)) ? Path.Combine(folder, LegacyManifestName) : null;
    // The mod SDK version this HellForge provides (native/mod-sdk/hellforge_mod.h).
    public const int SdkVersion = 124;

    [GeneratedRegex("^[A-Za-z0-9_.-]{1,64}\\.dll$")]
    private static partial Regex DllName();

    [GeneratedRegex("^[a-z0-9][a-z0-9._-]{0,63}$")]
    private static partial Regex ModId();
    public static bool IsModId(string id) => ModId().IsMatch(id);

    // A mod's web address ("url" in its manifest; a mod set's entry from a host): https:// only, at most MaxUrl characters,
    // a host name with a dot and the default port, and nothing a browser or the shell could read as something else (no user
    // name or password, spaces, quotes, backslashes, control or non-ASCII characters). The address as given, or null.
    public const int MaxUrl = 200;
    public static string? WebAddress(string? text)
    {
        if (text == null || text.Length is < 12 or > MaxUrl || !text.StartsWith("https://", StringComparison.Ordinal)) return null;
        if (text.Any(c => c <= ' ' || c >= 0x7F || c is '"' or '\\' or '\'' or '<' or '>' or '`' or '^' or '{' or '}' or '|')) return null;
        return Uri.TryCreate(text, UriKind.Absolute, out var uri) && uri.Scheme == Uri.UriSchemeHttps && uri.HostNameType == UriHostNameType.Dns &&
            uri.Host.Contains('.') && uri.UserInfo.Length == 0 && uri.IsDefaultPort ? text : null;
    }

    [GeneratedRegex("^[0-9a-f]{16}\\.patch_([0-9]{1,4})(\\.gpu_resources|\\.stream)?$")]
    public static partial Regex PatchFile();

    // A package's archive (a data spec's "package"), or a live change's hot package: data/<16 hex> and its sidecars.
    [GeneratedRegex("^[0-9a-f]{16}(\\.gpu_resources|\\.stream)?$")]
    public static partial Regex PackageFile();

    [GeneratedRegex("^[a-z0-9_]{1,64}$")]
    private static partial Regex FieldTypeName();

    // Lua mods (HD2Runtime, Bingus Shared Loader and the mods made for them) ship as game patches holding a lua resource.
    // HellForge stages them like any patch; HD2Runtime runs on HellForge's Lua bridge there (docs/lua-bridge.md), so its
    // mods' changes are HellForge live edits. They are the player's own: client-only, never in the modlist code.

    // A patch file (<archive>.patch_<n>) whose resource table lists the lua type. Only the table at its start is read.
    public static bool HoldsLua(string patchFile)
    {
        var head = new byte[72 + 32 * 256];
        int read;
        using (var stream = new FileStream(patchFile, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
            read = stream.ReadAtLeast(head, head.Length, throwOnEndOfStream: false);
        if (read < 72) return false;
        var types = BinaryPrimitives.ReadInt32LittleEndian(head.AsSpan(4));
        for (var t = 0; t < types && 72 + 32 * t + 32 <= read; t++)
            if (BinaryPrimitives.ReadUInt64LittleEndian(head.AsSpan(72 + 32 * t + 8)) == ResourceTypes.Lua) return true;
        return false;
    }

    // Every mod folder with a manifest, by id, with its on/off state. Mods that fail validation are reported, not
    // listed. Only enabled mods are checked against each other and loaded (Active).
    public static (List<ModManifest> Mods, List<string> Problems) Load(string modsFolder, EntityProfile? profile = null)
    {
        var mods = new List<ModManifest>();
        var problems = new List<string>();
        if (!Directory.Exists(modsFolder)) return (mods, problems);
        profile ??= EntityProfile.Current;
        var (folders, folderProblems) = ModSources.InModsFolder(modsFolder);
        problems.AddRange(folderProblems);
        var sources = folders.Select(folder => (Folder: folder, Archive: (string?)null)).ToList();
        foreach (var (archive, root, problem) in ModArchives.Sync(modsFolder))
            if (problem != null) problems.Add($"{Path.GetFileName(archive)}: {problem}");
            else sources.Add((root!, Path.GetFileName(archive)));
        var settings = ModSettings.Read(modsFolder);
        foreach (var (folder, archive) in sources)
        {
            try { mods.Add(LoadOne(folder, archive, settings, profile)); }
            catch (Exception error) when (error is InvalidDataException or JsonException or IOException)
            {
                problems.Add($"{archive ?? Path.GetRelativePath(modsFolder, folder)}: {error.Message}");
            }
        }
        foreach (var duplicate in mods.GroupBy(m => m.Id).Where(g => g.Count() > 1))
            problems.Add($"Two mods use the id {duplicate.Key}; neither is loaded.");
        // Collected first: RemoveAll compacts the list as it goes, so counting inside it misses a later copy.
        var twice = mods.GroupBy(m => m.Id).Where(g => g.Count() > 1).Select(g => g.Key).ToHashSet();
        mods.RemoveAll(m => twice.Contains(m.Id));
        // Network configuration conflicts retain their existing behavior. Stats follow mod order, last edit wins.
        RemoveNativeConflicts(mods, problems);
        var ordered = Ordered(mods, settings.Order);
        StatsConflicts(ordered, problems);
        problems.AddRange(LuaRuntimes.Problems(ordered.Where(m => m.Enabled)));
        problems.AddRange(ordered.Where(m => m.Unsupported != null).Select(m => $"{m.Name}: {m.Unsupported}"));
        return (ordered, problems);
    }

    // A mod folder (or a cosmetic pack, with its saved choice), from the zip archive when it was unpacked from one, and
    // switched off when the Mods page has it off.
    static ModManifest LoadOne(string folder, string? archive, ModSettings.State settings, EntityProfile profile)
    {
        ModManifest mod;
        if (ManifestIn(folder) == null)
        {
            mod = CosmeticPacks.Parse(folder, CosmeticPacks.Choice.Default);
            if (settings.Choices.TryGetValue(mod.Id, out var choice)) mod = CosmeticPacks.Parse(folder, choice);
        }
        else mod = Parse(folder, profile);
        mod = mod with { Archive = archive };
        if (mod.Pack != null && ModAssets.Read(folder) is { HasRecipe: true } packAssets)
            mod = mod with { AssetOutputs = packAssets.Outputs, AssetsPending = packAssets.Pending };
        if (LuaRuntimes.IsEditor(folder)) return mod with { Enabled = false, Unsupported = LuaRuntimes.EditorUnsupported };
        // Local Stats (the in-game editor's saved changes) is always on: the Mods page does not list it
        return settings.Disabled.Contains(mod.Id) && mod.Id != LocalStatsId ? mod with { Enabled = false } : mod;
    }

    // Of two enabled mods that edit the same native value, the second by id is not loaded.
    static void RemoveNativeConflicts(List<ModManifest> mods, List<string> problems)
    {
        var claimed = new Dictionary<string, string>(StringComparer.Ordinal);
        foreach (var mod in mods.Where(m => m.Enabled).OrderBy(m => m.Id, StringComparer.Ordinal).ToList())
        {
            var keys = mod.NetworkFieldTypes.Select(t => "type:" + t.Name).ToList();
            var conflict = keys.FirstOrDefault(claimed.ContainsKey);
            if (conflict != null)
            {
                problems.Add($"{mod.Id} edits the same native value as {claimed[conflict]}; it is not loaded.");
                mods.Remove(mod);
                continue;
            }
            foreach (var key in keys) claimed[key] = mod.Id;
        }
    }

    // Stats two enabled mods both edit: reported, the one that loads later applying.
    static void StatsConflicts(List<ModManifest> ordered, List<string> problems)
    {
        var claimed = new Dictionary<string, string>(StringComparer.Ordinal);
        foreach (var mod in LoadOrder(ordered).Where(m => m.Enabled))
            foreach (var edit in StatsData.Edits(mod))
            {
                var key = StatsData.ConflictKey(edit);
                if (claimed.TryGetValue(key, out var previous))
                    problems.Add($"{mod.Id}: stats conflict on {edit.Label} with {previous}; {mod.Id} applies later.");
                claimed[key] = mod.Id;
            }
    }

    // The Mods page's order, top first: the gameplay mods, then the cosmetic ones, each in the saved order; mods new to it
    // go to the top of their group (by id). The bottom mod loads first (LoadOrder), as in the community's managers. Local
    // Stats (the in-game editor's saved changes) stays on top: what the player edits applies last.
    public static List<ModManifest> Ordered(IEnumerable<ModManifest> mods, IReadOnlyList<string> topFirst)
    {
        var index = topFirst.Select((id, i) => (id, i)).GroupBy(x => x.id).ToDictionary(g => g.Key, g => g.First().i, StringComparer.Ordinal);
        return mods.OrderBy(m => m.Cosmetic).ThenBy(m => m.Id != LocalStatsId).ThenBy(m => index.ContainsKey(m.Id)).ThenBy(m => index.GetValueOrDefault(m.Id))
            .ThenBy(m => m.Id, StringComparer.Ordinal).ToList();
    }

    // The order a session loads and stages mods in: the Mods page's from the bottom up (the top mod's data wins, and its
    // code loads last).
    public static List<ModManifest> LoadOrder(IEnumerable<ModManifest> topFirst) => topFirst.Reverse().ToList();

    public static List<ModManifest> Active(IEnumerable<ModManifest> mods) => mods.Where(m => m.Enabled).ToList();

    // A manifest of the wrong shape (a value of another JSON kind where an object, list or number belongs) is an
    // InvalidDataException, as any other bad manifest: a downloaded one comes from another machine (mod sync).
    public static ModManifest Parse(string folder, EntityProfile profile)
    {
        try { return ParseManifest(folder, profile); }
        catch (Exception error) when (error is InvalidOperationException or KeyNotFoundException or FormatException or OverflowException)
        {
            throw new InvalidDataException("the manifest is malformed: " + error.Message);
        }
    }

    static ModManifest ParseManifest(string folder, EntityProfile profile)
    {
        using var document = JsonDocument.Parse(File.ReadAllText(ManifestIn(folder) ?? Path.Combine(folder, ManifestName)));
        var root = document.RootElement;
        if (root.ValueKind != JsonValueKind.Object) throw new InvalidDataException("the manifest is not a JSON object.");
        var (id, name, version) = ReadIdentity(root);
        var description = root.TryGetProperty("description", out var text) && text.ValueKind == JsonValueKind.String ? text.GetString()! : "";
        var gameplay = !root.TryGetProperty("gameplay", out var flag) || flag.ValueKind != JsonValueKind.False;

        var (types, writes) = ReadNative(root, profile);
        var (code, source, live) = ReadCode(root, folder);
        var (data, lua) = ReadDataFiles(folder);
        var assets = WithRecipeData(folder, data);
        // A data spec is checked here; what it names in the game data when it is built (ModDataCache).
        var dataSpec = DataSpecs.Load(folder);
        var spec = dataSpec != null;
        var stats = StatsData.Load(folder, profile);
        if (stats.Count > 0 || writes.Count > 0) gameplay = true;
        // A mod of Lua patches alone is the player's own: client-only, outside the modlist code.
        else if (lua && code == null && types.Count == 0 && !spec) gameplay = false;
        var warbonds = File.Exists(Path.Combine(folder, ModWarbonds.FileName)); /* its warbonds (ModWarbonds.Load) */
        if (types.Count == 0 && writes.Count == 0 && data.Count == 0 && code == null && !spec && stats.Count == 0 && !warbonds) throw new InvalidDataException("The mod changes nothing.");
        var icon = ReadIcon(root, folder);
        // "url": where players get the mod; one that is not an https:// address (WebAddress) is left out
        var url = root.TryGetProperty("url", out var urlElement) && urlElement.ValueKind == JsonValueKind.String ? WebAddress(urlElement.GetString()) : null;
        var manifest = new ModManifest(id, name, version, description, gameplay, Path.GetFullPath(folder), types, writes, data)
            { CodeDll = code, HasSource = source, Live = live, HasDataSpec = spec, Packages = dataSpec?.Patches.Select(p => p.Package).OfType<ModDataPackage>().ToList() ?? [], Paints = dataSpec?.Paints ?? [], PatchedArchives = dataSpec?.Patches.SelectMany(p => p.Archives).Distinct().Select(a => Convert.ToUInt64(a, 16)).ToList() ?? [], SoundBanks = dataSpec == null ? [] : SoundBanksOf(dataSpec), Icons = dataSpec?.Patches.SelectMany(p => p.Resources).OfType<IconResource>().Select(i => EngineHash.Murmur64A(Encoding.UTF8.GetBytes(i.Name))).Distinct().ToList() ?? [], UncheckedSpec = dataSpec == null ? null : DataSpecs.Unchecked(dataSpec), Stats = stats, Icon = icon, Lua = lua, Url = url,
              CoopLevel = ReadCoopLevel(root), Premium = PremiumList(root), Needs = ModNeeds.Read(root, id), AssetOutputs = assets.Outputs, AssetsPending = assets.Pending ?? PastBuildsPending(folder, dataSpec) };
        return manifest with { Coop = DecideTier(root, manifest, new(code, source, data, lua, spec, stats, types, writes)) };
    }

    // The changes a tier is read from, so DecideTier keeps a short argument list.
    readonly record struct TierFacts(string? Code, bool Source, IReadOnlyList<string> Data, bool Lua, bool Spec,
        IReadOnlyList<StatsEdit> Stats, IReadOnlyList<NetworkFieldTypeEdit> Types, IReadOnlyList<ComponentWrite> Writes);

    // The tier the manifest says, or the one its changes decide: a stat mod's edits are per player already
    // (docs/multiplayer.md "Stats in co-op"), so the same edits in a mod are the player's own too. A data patch whose every
    // resource is client-only (a texture, material, sound, font or strings) is too; anything else is shared. The wire
    // carries network field types to every machine, and a data spec's resources are numbered alike on every machine: a mod
    // with either cannot be the player's own.
    static CoopTier DecideTier(JsonElement root, ModManifest mod, TierFacts facts)
    {
        // A rearm tick is not the player's own: every machine refills every player's uses (native/mod-loader/stratagem_rearm.c),
        // so the squad needs the same mod. Local Stats stays each player's (a host may share theirs).
        var rearms = mod.Id != LocalStatsId && facts.Stats.Any(s => s.Kind == "StratagemRearm");
        var statsOnly = facts.Stats.Count > 0 && facts.Code == null && !facts.Source && !facts.Lua && facts.Data.Count == 0 && !facts.Spec &&
            facts.Types.Count == 0 && facts.Writes.Count == 0 && !rearms;
        var dataOnly = facts.Data.Count > 0 && facts.Code == null && !facts.Source && !facts.Lua && !facts.Spec &&
            facts.Stats.Count == 0 && facts.Types.Count == 0 && facts.Writes.Count == 0;
        var tier = ReadCoop(root) ?? (statsOnly || dataOnly && ClientOnlyPatches(mod) ? CoopTier.PerPlayer : CoopTier.Shared);
        if (tier == CoopTier.PerPlayer && facts.Types.Count > 0)
            throw new InvalidDataException("coop is per-player, but native.networkFieldTypes change the network for every player.");
        if (tier == CoopTier.PerPlayer && facts.Spec)
            throw new InvalidDataException("coop is per-player, but its data spec (hellforge-data.json) adds resources every machine numbers alike.");
        return tier;
    }

    // Each sound bank of a data spec with the package that holds it: the patch's own package, else each game archive
    // it patches.
    static List<(ulong Package, ulong Bank)> SoundBanksOf(DataSpec spec) => [.. spec.Patches.SelectMany(p =>
        p.Resources.OfType<SoundsResource>().SelectMany(s => (p.Package is { } own ? [own.Id] : p.Archives.Select(a => Convert.ToUInt64(a, 16)))
            .Select(package => (package, EngineHash.Murmur64A(Encoding.UTF8.GetBytes(s.Name)))))).Distinct()];

    // The resource types a client may see differently without splitting the players: pictures, sounds, fonts and text.
    static readonly HashSet<ulong> ClientOnlyTypes = [ResourceTypes.Texture, ResourceTypes.Material, ResourceTypes.Hash("wwise_bank"),
        ResourceTypes.Hash("wwise_stream"), ResourceTypes.Hash("wwise_dep"), ResourceTypes.Hash("wwise_metadata"),
        ResourceTypes.Hash("wwise_properties"), ResourceTypes.Hash("font"), ResourceTypes.Hash("strings")];

    // Answers kept by the data files' names, sizes and write times: hashing the mod's content on every catalogue load
    // would cost more than the patch read it saves.
    static readonly System.Collections.Concurrent.ConcurrentDictionary<string, bool> clientOnlyPatches = new(StringComparer.Ordinal);

    // Whether every resource of every data/ patch is one the client alone sees. A patch that cannot be read, has no
    // resources or holds any other type makes the mod shared.
    static bool ClientOnlyPatches(ModManifest mod)
    {
        // a recipe's patches are not there to read until they are rebuilt; asked again then
        if (mod.AssetsPending != null) return false;
        string key;
        try
        {
            var folder = Path.Combine(mod.Folder, "data");
            key = folder + "|" + string.Join("|", mod.DataFiles.Order(StringComparer.Ordinal).Select(name =>
            {
                var info = new FileInfo(Path.Combine(folder, name));
                return $"{name}:{info.Length}:{info.LastWriteTimeUtc.Ticks}";
            }));
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or ArgumentException)
        {
            return false;
        }
        if (clientOnlyPatches.TryGetValue(key, out var known)) return known;
        var result = PatchesAreClientOnly(mod);
        clientOnlyPatches[key] = result;
        return result;
    }

    static bool PatchesAreClientOnly(ModManifest mod)
    {
        var folder = Path.Combine(mod.Folder, "data");
        var patches = mod.DataFiles.Where(f => PatchFile().Match(f) is { Success: true } match && match.Groups[2].Length == 0).ToList();
        if (patches.Count == 0) return false;
        foreach (var name in patches)
        {
            try
            {
                var archive = ReadShared(Path.Combine(folder, name));
                var gpuPath = Path.Combine(folder, name + ".gpu_resources");
                var streamPath = Path.Combine(folder, name + ".stream");
                var gpu = File.Exists(gpuPath) ? ReadShared(gpuPath) : Array.Empty<byte>();
                var stream = File.Exists(streamPath) ? ReadShared(streamPath) : Array.Empty<byte>();
                var resources = ResourceArchive.Read(archive, gpu, stream);
                if (resources.Count == 0 || resources.Keys.Any(key => !ClientOnlyTypes.Contains(key.Type))) return false;
            }
            catch (Exception error) when (error is InvalidDataException or IOException or UnauthorizedAccessException or ArgumentException or OverflowException or IndexOutOfRangeException)
            {
                return false;
            }
        }
        return true;
    }

    // The manifest's "coop": shared or per-player, or null when it does not say (the mod's changes decide).
    static CoopTier? ReadCoop(JsonElement root)
    {
        if (!root.TryGetProperty("coop", out var value)) return null;
        if (value.ValueKind != JsonValueKind.String) throw new InvalidDataException("coop must be \"shared\" or \"per-player\".");
        return value.GetString() switch
        {
            "shared" => CoopTier.Shared,
            "per-player" => CoopTier.PerPlayer,
            _ => throw new InvalidDataException("coop must be \"shared\" or \"per-player\".")
        };
    }

    // The manifest's "coopLevel": a non-negative integer other machines' copies are compared by, or null
    // when the mod does not say (then its files are compared).
    static int? ReadCoopLevel(JsonElement root)
    {
        if (!root.TryGetProperty("coopLevel", out var value)) return null;
        if (value.ValueKind != JsonValueKind.Number || !value.TryGetInt32(out var level) || level < 0)
            throw new InvalidDataException("coopLevel must be a whole number of zero or more.");
        return level;
    }

    // "premium": the premium content the mod recreates or builds on (PremiumContent), each entry once.
    static List<string> PremiumList(JsonElement root)
    {
        if (!root.TryGetProperty("premium", out var list)) return [];
        if (list.ValueKind != JsonValueKind.Array) throw new InvalidDataException("premium must be a list such as [\"dlc:super-citizen-edition\"].");
        var entries = list.EnumerateArray()
            .Select(entry => entry.ValueKind == JsonValueKind.String ? PremiumContent.Normalize(entry.GetString()!) : throw new InvalidDataException("premium entries are text."))
            .Distinct(StringComparer.Ordinal).ToList();
        return entries.Sum(PremiumContent.Weight) <= PremiumContent.MaxEntries ? entries
            : throw new InvalidDataException($"premium lists at most {PremiumContent.MaxEntries} entries, each entry of an any: counted.");
    }

    // The manifest's format, id, name and version.
    static (string Id, string Name, string Version) ReadIdentity(JsonElement root)
    {
        if (Integer(root, "format") != 1) throw new InvalidDataException("format must be 1.");
        var id = Text(root, "id");
        if (!ModId().IsMatch(id)) throw new InvalidDataException("id must be 1-64 lowercase letters, digits, '.', '_' or '-'.");
        var name = Text(root, "name");
        var version = Text(root, "version");
        if (name.Length is 0 or > 80 || version.Length is 0 or > 32) throw new InvalidDataException("name and version are required.");
        return (id, name, version);
    }

    // The manifest's native edits: the network field types it widens and its component writes.
    static (List<NetworkFieldTypeEdit> Types, List<ComponentWrite> Writes) ReadNative(JsonElement root, EntityProfile profile)
    {
        var types = new List<NetworkFieldTypeEdit>();
        var writes = new List<ComponentWrite>();
        if (!root.TryGetProperty("native", out var native)) return (types, writes);
        if (native.ValueKind != JsonValueKind.Object) throw new InvalidDataException("native must be an object.");
        if (native.TryGetProperty("networkFieldTypes", out var list))
            foreach (var item in Items(list, "native.networkFieldTypes")) types.Add(ReadFieldType(item));
        if (native.TryGetProperty("componentWrites", out var components))
            foreach (var item in Items(components, "native.componentWrites")) writes.Add(ReadComponentWrite(item, profile));
        return (types, writes);
    }

    static NetworkFieldTypeEdit ReadFieldType(JsonElement item)
    {
        var typeName = Text(item, "name");
        if (!FieldTypeName().IsMatch(typeName)) throw new InvalidDataException("A network field type name is malformed.");
        var expect = item.TryGetProperty("expect", out var pinned) && pinned.ValueKind == JsonValueKind.Object ? pinned
            : throw new InvalidDataException($"{typeName}: expect is required.");
        var edit = new NetworkFieldTypeEdit(typeName, Integer(expect, "kind"), Integer(expect, "bits"), Integer(expect, "min"), Integer(item, "bits"));
        // Only an integer field may be widened, never past 31 bits (32-bit ints are not range checked).
        if (edit.ExpectKind != 1 || edit.ExpectBits is < 1 or > 31 || edit.Bits <= edit.ExpectBits || edit.Bits > 31)
            throw new InvalidDataException($"{typeName}: only an integer type can be widened, to at most 31 bits.");
        return edit;
    }

    static ComponentWrite ReadComponentWrite(JsonElement item, EntityProfile profile)
    {
        var component = Text(item, "component");
        if (!profile.Components.TryGetValue(component, out var schema))
            throw new InvalidDataException($"{component} is not a component HellForge can edit for this game build.");
        var resourceText = Text(item, "resource");
        if (!resourceText.StartsWith("0x", StringComparison.Ordinal) ||
            !ulong.TryParse(resourceText[2..], NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture, out var resource) || resource == 0)
            throw new InvalidDataException("A component write needs a resource like 0x056DE1C5E21E723E.");
        var fields = new List<ComponentFieldEdit>();
        foreach (var field in Items(item.TryGetProperty("fields", out var listed) ? listed : default, component + " fields"))
        {
            var edit = new ComponentFieldEdit(Text(field, "name"), Integer(field, "offset"), (uint)Integer(field, "expect"), (uint)Integer(field, "value"));
            if (edit.Offset < 0 || edit.Offset % 4 != 0 || edit.Offset + 4 > schema.Stride)
                throw new InvalidDataException($"{component} field {edit.Name}: offset outside the record.");
            fields.Add(edit);
        }
        if (fields.Count == 0 || fields.Select(f => f.Offset).Distinct().Count() != fields.Count)
            throw new InvalidDataException($"{component}: fields are missing or repeated.");
        return new ComponentWrite(component, resource, fields);
    }

    // The manifest's code DLL, whether HellForge builds it from the mod's sources, and whether it may change while the game
    // runs ("live"); (null, false, false) without one.
    static (string? Code, bool Source, bool Live) ReadCode(JsonElement root, string folder)
    {
        if (!root.TryGetProperty("code", out var codeElement)) return (null, false, false);
        var dll = Text(codeElement, "dll");
        var sdk = Integer(codeElement, "sdk");
        // "live": true says the mod may be set up and taken out while the game runs, which SDK 16 defines
        var live = sdk >= 16 && codeElement.TryGetProperty("live", out var liveElement) && liveElement.ValueKind == JsonValueKind.True;
        if (sdk < 1 || sdk > SdkVersion) throw new InvalidDataException($"needs HellForge mod SDK {sdk}; this HellForge provides SDK {SdkVersion}.");
        if (!DllName().IsMatch(dll)) throw new InvalidDataException("code.dll must be a DLL file name in the mod folder.");
        // A mod with its sources is built by HellForge (ModBuilds); "prebuilt": true keeps a shipped DLL instead.
        var prebuilt = codeElement.TryGetProperty("prebuilt", out var keep) && keep.ValueKind == JsonValueKind.True;
        var source = !prebuilt && ModKit.Sources(folder).Count > 0;
        if (!source)
        {
            if (!File.Exists(Path.Combine(folder, dll))) throw new InvalidDataException($"{dll} is missing, and the mod has no sources (src/*.c or *.cpp) to build it from.");
            ModFork.Check(codeElement, dll, sdk);
            // A prebuilt DLL names the game build it was made for; one made for another build is refused.
            if (codeElement.TryGetProperty("game", out var game) && game.ValueKind == JsonValueKind.String && game.GetString() != SupportedBuild.Current.BuildId)
                throw new InvalidDataException($"{dll} was built for game build {game.GetString()}; HellForge runs build {SupportedBuild.Current.BuildId}. Ask its author for a new build.");
        }
        return (dll, source, live);
    }

    // The mod's data/ patch files, in order, and whether one of them holds Lua.
    // Why a data spec that takes resources from past builds cannot be built yet (they are not fetched), or null.
    static string? PastBuildsPending(string folder, DataSpec? spec)
    {
        if (spec == null || spec.Builds.Count == 0) return null;
        var missing = BuildResources.Missing(folder, spec);
        return missing.Count == 0 ? null
            : $"its data spec takes resources from {(missing.Count == 1 ? "a past build" : $"{missing.Count} past builds")} of the game that are not fetched yet ({string.Join(", ", missing)})";
    }

    // A recipe's game patch files (ModAssets) count as the mod's data before they are rebuilt: they are rebuilt before it
    // loads. Adds its data/ files to data, in order; the recipe's state.
    static ModAssets.Info WithRecipeData(string folder, List<string> data)
    {
        var assets = ModAssets.Read(folder);
        foreach (var output in assets.Outputs.Where(o => o.StartsWith("data/", StringComparison.Ordinal) && o.IndexOf('/', 5) < 0))
            if (!data.Contains(output[5..])) data.Add(output[5..]);
        data.Sort(StringComparer.Ordinal);
        return assets;
    }

    static (List<string> Data, bool Lua) ReadDataFiles(string folder)
    {
        var data = new List<string>();
        var lua = false;
        var dataFolder = Path.Combine(folder, "data");
        if (!Directory.Exists(dataFolder)) return (data, lua);
        foreach (var file in Directory.GetFiles(dataFolder).Order(StringComparer.Ordinal))
        {
            var fileName = Path.GetFileName(file);
            if (!PatchFile().IsMatch(fileName)) throw new InvalidDataException($"data/{fileName} is not a game patch file.");
            if (PatchFile().Match(fileName).Groups[2].Length == 0 && HoldsLua(file)) lua = true;
            data.Add(fileName);
        }
        return (data, lua);
    }

    // "icon": a PNG or JPEG in the mod folder, for the Mods page; one that is missing or outside the folder is left out
    static string? ReadIcon(JsonElement root, string folder)
    {
        if (!(root.TryGetProperty("icon", out var iconElement) && iconElement.ValueKind == JsonValueKind.String && iconElement.GetString() is { Length: > 0 } iconPath))
            return null;
        var full = Path.GetFullPath(Path.Combine(folder, iconPath.Replace('\\', '/')));
        return LocalInstall.Within(full, folder) && File.Exists(full) ? full : null;
    }

    // What friends compare before playing together: every gameplay mod's id, version and exact files. "none" without any.
    // Editor and build leftovers (dot folders and files such as .idea, *.user, a CMake build folder) are not part of it.
    // Nor is data generated from a spec (it is kept outside the mod folder): the spec is, with the data builder's version;
    // with the supported game build, which every player has, they determine the generated bytes.
    // Nor are the files a bundled mod keeps for its player (BundledMods.ShippedFiles: the in-game editor's settings, presets,
    // icons and fonts). Nor are the files a zipped mod writes into its unpacked folder (ModArchives.Shipped: its zip's files
    // are what counts, so a mod saving key bindings or a cache beside itself does not split friends). Nor is the Local Stats mod (the editors' saved changes): in co-op everyone plays with the host's (the
    // backend shares them), so friends with different saved changes still play together.
    public const string LocalStatsId = "zz.local.stats";
    public static string Digest(IEnumerable<ModManifest> mods) => Modlist(mods).Digest;

    // The digest, and its mods one by one so a refused join can say which differ (ModlistDiff): each gameplay mod's id,
    // name, version and a hash of its part of the digest.
    public static (string Digest, List<ModFingerprint> Mods) Modlist(IEnumerable<ModManifest> mods)
    {
        var compared = Compared(mods).Select(m => (m.Mod, Lines: ModSets.MatchLines(m.Mod, m.Lines))).ToList();
        var digest = ModSet.DigestOf(string.Concat(compared.Select(m => m.Lines)));
        return (digest, [.. compared.Select(m => new ModFingerprint(m.Mod.Id, m.Mod.Name, m.Mod.Version,
            Convert.ToHexString(SHA256.HashData(Encoding.UTF8.GetBytes(m.Lines)))[..16].ToLowerInvariant()))]);
    }

    // Each compared mod with its counted files (ModSets.Files) and its lines (ModSets.Block): the digest and the
    // fingerprints come from these lines, and mod sync's content hash is their SHA-256 (ModSets.Hash).
    internal static IEnumerable<(ModManifest Mod, List<ModFile> Files, string Lines)> Compared(IEnumerable<ModManifest> mods)
    {
        // by id, whatever the load order: friends need the same gameplay mods, not the same order. A different order is
        // the players' to sort out (which mod wins a conflict); what mods add is numbered by mod id, the same for everyone.
        foreach (var mod in mods.Where(Counted).OrderBy(m => m.Id, StringComparer.Ordinal))
        {
            var files = ModSets.Files(mod);
            yield return (mod, files, ModSets.Block(mod, files));
        }
    }

    // The mods the digest counts: shared gameplay mods except Local Stats. A per-player mod is each player's own, like the
    // stats edits it makes.
    public static bool Counted(ModManifest mod) => mod.Gameplay && mod.Id != LocalStatsId && Tier(mod) == CoopTier.Shared;

    // Whether friends need the same copy of a mod (CoopTier), as its manifest says or its changes decide (ParseManifest).
    public static CoopTier Tier(ModManifest mod) => mod.Coop;

    // The files the digest counts in a mod (relative, '/'), in order, with the SHA-256 it takes from the mod's zip (null:
    // read the file). A zipped mod by what its zip ships, not the files it writes into its unpacked folder as it runs (key
    // bindings, a cache: each player's own); a zip that cannot be read again is compared by its folder. A bundled mod (the
    // in-game editor) by the files HellForge ships for it, not what the player saved beside them. A source mod by its
    // sources: the DLL in its folder (an IDE's build) is not what loads (ModBuilds).
    // Every other file counts, documentation and pictures too: HellForge 0.3 (hellforge-mp-8) hashes them, and synced
    // copies and trusted entries are kept by this hash, so leaving them out would split 0.3 players and orphan both.
    internal static IEnumerable<(string Path, string? Sha256)> DigestFiles(ModManifest mod)
    {
        var zipped = mod.Archive != null ? ModArchives.Shipped(mod.Archive, mod.Folder) : null;
        var shipped = BundledMods.ShippedFiles(mod.Folder);
        var files = zipped?.Keys ?? Directory.GetFiles(mod.Folder, "*", SearchOption.AllDirectories).Select(f => Path.GetRelativePath(mod.Folder, f).Replace('\\', '/'));
        // the files a recipe rebuilds are the game's: the recipe counts for them (its SHA-256s pin every byte)
        var rebuilt = mod.AssetOutputs.Count == 0 ? null : mod.AssetOutputs.ToHashSet(StringComparer.OrdinalIgnoreCase);
        return files.Where(f => !IsWorkspaceFile(f))
            .Where(f => rebuilt == null || !rebuilt.Contains(f))
            .Where(f => shipped == null || shipped.Contains(f))
            .Where(f => !mod.HasSource || !SourceBuildOutput(mod, f))
            .Order(StringComparer.Ordinal)
            .Select(f => (f, zipped?[f]));
    }

    internal static bool SourceBuildOutput(ModManifest mod, string relative) =>
        relative == mod.CodeDll || relative.EndsWith(".lib", StringComparison.OrdinalIgnoreCase) || relative.EndsWith(".pdb", StringComparison.OrdinalIgnoreCase);

    // A mod's file, read while another program may have it open (a spreadsheet kept beside the mod, open in Excel:
    // File.ReadAllBytes is refused then, issue 18).
    internal static byte[] ReadShared(string path)
    {
        using var stream = OpenShared(path);
        var bytes = new byte[stream.Length];
        stream.ReadExactly(bytes);
        return bytes;
    }

    internal static FileStream OpenShared(string path) => new(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);

    // An editor's files, not the mod's: dot files and folders, an IDE's build folder and user settings, and Office's lock
    // (~$name) and temporary (.tmp) files, which it holds open with no sharing at all.
    internal static bool IsWorkspaceFile(string relative)
    {
        var parts = relative.Split('/');
        return parts.Any(p => p.StartsWith('.') || p.StartsWith("~$", StringComparison.Ordinal)) || parts[0] == "build" ||
            relative.EndsWith(".user", StringComparison.OrdinalIgnoreCase) || relative.EndsWith(".tmp", StringComparison.OrdinalIgnoreCase);
    }

    // A list's items, each an object.
    static IEnumerable<JsonElement> Items(JsonElement list, string name) =>
        list.ValueKind == JsonValueKind.Array && list.EnumerateArray().All(i => i.ValueKind == JsonValueKind.Object) ? list.EnumerateArray()
            : throw new InvalidDataException($"{name} must be a list of objects.");

    static string Text(JsonElement element, string name) =>
        element.ValueKind == JsonValueKind.Object && element.TryGetProperty(name, out var value) && value.ValueKind == JsonValueKind.String
            ? value.GetString()! : throw new InvalidDataException($"{name} is required.");

    static int Integer(JsonElement element, string name) =>
        element.ValueKind == JsonValueKind.Object && element.TryGetProperty(name, out var value) && value.ValueKind == JsonValueKind.Number && value.TryGetInt64(out var number) && number is >= int.MinValue and <= uint.MaxValue
            ? unchecked((int)number) : throw new InvalidDataException($"{name} must be an integer.");
}

// Mods kept as zips: each <mods>/<name>.zip is unpacked into <mods>/.unpacked/<name>-<content hash> (once per content)
// and loaded from there; the mod may be wherever ModSources finds it (in wrapper folders, in a zip inside it). A zip removed
// or replaced takes its unpacked copy with it at the next load (a copy still in use, such as a code mod's DLL in a
// running game, is removed at a later load). No entry may be written outside the unpacked folder (no absolute or parent
// paths); a zip's size is the player's business.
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
    static void WriteWhole(string path, string text)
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
            foreach (var name in new[] { HashesName, ShippedName })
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
