using System.Text.Json;
using System.Text.Json.Nodes;

namespace HellForge.Core;

// The Mods page's settings: <installation>/mods/hellforge-mods.json {"format":1,"disabled":[ids],"order":[ids],"packs":{...},
// "blocked":[ids],"trusted":[TrustedMod],"share":true,"showEditedStats":false,"listPublic":true,"hostStats":false}. Mods are on by default, so a mod
// dropped into the folder loads without any setup.
public static partial class ModSettings
{
    public const string FileName = "hellforge-mods.json";
    // The switches of installations from before the rename, read until the next change writes FileName.
    public const string LegacyFileName = "bts-mods.json";

    // What this process wrote last: the Mods page tells its own saves from another program's (HellForge.Cli, a mod manager) by it.
    public static string? LastWritten { get; private set; }

    // Disabled: the mods switched off, by id. Order: top first; the bottom mod loads first, as in the community's managers.
    // Choices: each cosmetic pack's choice. A switch's value here is its default (Settings).
    public sealed record State(HashSet<string> Disabled, List<string> Order, Dictionary<string, CosmeticPacks.Choice> Choices)
    {
        public State() : this(new(StringComparer.Ordinal), [], new(StringComparer.Ordinal)) { }

        // Mods whose lobbies the player never wants to see or join (ModSyncPlan).
        public HashSet<string> Blocked { get; } = new(StringComparer.Ordinal);
        // Mods the player trusted on mod sync's prompt (TRUST), each by its exact content: they download as the verified
        // list's do (ModSyncPlan), some of them only in a sandboxed session (TrustedMod.SandboxOnly).
        public List<TrustedMod> Trusted { get; } = [];
        public bool Trusts(string id, string hash, bool sandboxed = false) => Trusted.Any(t => t.Id == id && t.Hash == hash && (sandboxed || !t.SandboxOnly));
        // Hosting: whether joiners may download this player's mods.
        public bool Share { get; set; } = true;
        // The Galactic Map: whether lobbies whose host plays with edited stats (which joiners take) are shown.
        public bool ShowEditedStats { get; set; }
        // Whether this player's Public lobby is listed for other HellForge players. Off, it still admits whoever reaches
        // it, but no stranger can find it.
        public bool ListPublic { get; set; } = true;
        // Hosting: whether friends play with this player's editor changes (Local Stats, mod content values and arm swaps)
        // instead of their own (StatsShare).
        public bool HostStats { get; set; }
        // Experimental: a session's mods may change while the game runs (LiveMods). Off, every change waits for a restart.
        public bool LiveChanges { get; set; }
        public bool SkipIncompatibleLua { get; set; } = true;
        // Null: never chosen, so the sandbox decides (StrangersEffective).
        public bool? PlayWithStrangers { get; set; }
        // The first session that ran with strangers on by default showed its warning, in the launcher's Play page.
        public bool StrangersWarned { get; set; }
        // Forge Credits (the game's Super Credits pickup) in this share, 0 to 100, of the random loot caches at points of
        // interest; null is HellForge's (DefaultForgeCreditChance). The loader applies it to every mission's loot roll
        // (forge_credits.c).
        public int? ForgeCreditChance { get; set; }
        // The Mods page's offer to bring over a kept version's mod list (KeptVersions.ImportSources) was taken or dismissed.
        public bool ImportDone { get; set; }
        // The modpack whose switches Disabled holds (Modpacks.cs), or null for the default one. While a named pack is on,
        // DefaultDisabled keeps the default pack's switches for the way back.
        public string? Modpack { get; set; }
        public HashSet<string>? DefaultDisabled { get; set; }
        // The mods installed when the default pack was left: one installed later starts off in it (Modpacks.cs).
        public HashSet<string>? DefaultKnown { get; set; }
    }

    // One key of the file. Read is called only when the key is there, and leaves the state alone when the value is of the
    // wrong kind. Write's null leaves the key out.
    sealed record Setting(string Key, Action<JsonElement, State> Read, Func<State, JsonNode?> Write);

    // The whole file, in its order; reading goes down the same list. A new setting is a property of State and a row here.
    static readonly Setting[] Settings =
    [
        new("format", (_, _) => { }, _ => 1),
        Ids("disabled", s => s.Disabled),
        new("order", ReadOrder, s => Texts(s.Order)),
        new("packs", ReadPacks, s => Packs(s.Choices)),
        Ids("blocked", s => s.Blocked),
        new("trusted", ReadTrusted, s => new JsonArray([.. s.Trusted.Select(t => (JsonNode?)t.ToJson())])),
        Switch("share", s => s.Share, (s, on) => s.Share = on, always: true),
        Switch("showEditedStats", s => s.ShowEditedStats, (s, on) => s.ShowEditedStats = on, always: true),
        Switch("listPublic", s => s.ListPublic, (s, on) => s.ListPublic = on, always: true),
        Switch("hostStats", s => s.HostStats, (s, on) => s.HostStats = on, always: true),
        // The key before "strangers", read but never written: true was a deliberate on. Old versions wrote false for
        // everyone who saved any setting, so it cannot tell "off" from "never chosen", and off is the side that cannot let
        // a stranger in unasked.
        new("playWithStrangers", (value, s) => s.PlayWithStrangers = Flag(value), _ => null),
        // Left out until the player chooses, so the sandbox's default applies. Any value here wins over the old key's.
        new("strangers", (value, s) => s.PlayWithStrangers = Text(value) switch { "on" => true, "off" => false, _ => null },
            s => s.PlayWithStrangers is { } chosen ? chosen ? "on" : "off" : null),
        Switch("liveChanges", s => s.LiveChanges, (s, on) => s.LiveChanges = on),
        Switch("skipIncompatibleLua", s => s.SkipIncompatibleLua, (s, on) => s.SkipIncompatibleLua = on),
        Switch("strangersWarned", s => s.StrangersWarned, (s, on) => s.StrangersWarned = on),
        new("forgeCreditChance", ReadForgeCredits, s => s.ForgeCreditChance),
        Switch("importDone", s => s.ImportDone, (s, on) => s.ImportDone = on),
        new("modpack", ReadModpackName, s => s.Modpack),
        // The two below count only under a named pack, whose row is read first.
        new("defaultDisabled", (value, s) => { if (s.Modpack != null) AddTexts(value, s.DefaultDisabled!); },
            s => s.Modpack != null ? SortedTexts(s.DefaultDisabled ?? []) : null),
        new("defaultKnown", (value, s) => { if (s.Modpack != null && value.ValueKind == JsonValueKind.Array) AddTexts(value, s.DefaultKnown = new(StringComparer.Ordinal)); },
            s => s.Modpack != null && s.DefaultKnown != null ? SortedTexts(s.DefaultKnown) : null)
    ];

    static Setting Ids(string key, Func<State, HashSet<string>> ids) => new(key, (value, s) => AddTexts(value, ids(s)), s => SortedTexts(ids(s)));

    // A switch is written always, or only when it is not at its default (State's).
    static Setting Switch(string key, Func<State, bool> get, Action<State, bool> set, bool always = false)
    {
        var byDefault = get(new State());
        return new(key, (value, s) => { if (Flag(value) is { } on) set(s, on); }, s => always || get(s) != byDefault ? get(s) : null);
    }

    static bool? Flag(JsonElement value) => value.ValueKind switch { JsonValueKind.True => true, JsonValueKind.False => false, _ => null };
    static string? Text(JsonElement value) => value.ValueKind == JsonValueKind.String ? value.GetString() : null;

    // HellForge's share of loot caches that hold Forge Credits: the game's 20 % for Super Credits, raised for a nicer
    // progression (they open warbonds).
    public const int DefaultForgeCreditChance = 30;

    public static State Read(string modsFolder) => Read(modsFolder, forChange: false);

    // For display a file that cannot be read gives the defaults. For a change, which writes the whole state back, that
    // would wipe the player's choices: a file in use fails the change, and a malformed one is first kept beside it.
    static State Read(string modsFolder, bool forChange)
    {
        var path = Path.Combine(modsFolder, FileName);
        if (!File.Exists(path)) path = Path.Combine(modsFolder, LegacyFileName);
        var state = new State();
        try
        {
            if (!File.Exists(path)) return state;
            using var document = JsonDocument.Parse(File.ReadAllText(path));
            foreach (var setting in Settings)
                if (document.RootElement.TryGetProperty(setting.Key, out var value)) setting.Read(value, state);
        }
        catch (IOException) when (!forChange) { }
        catch (Exception error) when (error is JsonException or InvalidOperationException)
        {
            if (forChange) File.Copy(path, Path.Combine(modsFolder, FileName + ".unreadable"), overwrite: true);
        }
        return state;
    }

    // The list's texts, if it is a list, into a set.
    static void AddTexts(JsonElement list, HashSet<string> into)
    {
        if (list.ValueKind == JsonValueKind.Array)
            foreach (var e in list.EnumerateArray()) if (Text(e) is { } text) into.Add(text);
    }

    static JsonArray Texts(IEnumerable<string> texts) => new([.. texts.Select(text => (JsonNode?)text)]);
    static JsonArray SortedTexts(IEnumerable<string> texts) => Texts(texts.Order(StringComparer.Ordinal));

    static void ReadTrusted(JsonElement trusted, State state)
    {
        if (trusted.ValueKind == JsonValueKind.Array)
            foreach (var e in trusted.EnumerateArray())
                if (TrustedMod.Read(e) is { } mod && !state.Trusted.Any(t => t.Id == mod.Id && t.Hash == mod.Hash)) state.Trusted.Add(mod);
    }

    static void ReadForgeCredits(JsonElement chance, State state)
    {
        if (chance.ValueKind == JsonValueKind.Number && chance.TryGetInt32(out var percent) && percent is >= 0 and <= 100) state.ForgeCreditChance = percent;
    }

    static void ReadOrder(JsonElement order, State state)
    {
        if (order.ValueKind == JsonValueKind.Array)
            foreach (var e in order.EnumerateArray()) if (Text(e) is { } id && !state.Order.Contains(id)) state.Order.Add(id);
    }

    static void ReadPacks(JsonElement packs, State state)
    {
        if (packs.ValueKind == JsonValueKind.Object)
            foreach (var pack in packs.EnumerateObject()) state.Choices[pack.Name] = ReadChoice(pack.Value);
    }

    static JsonObject Packs(Dictionary<string, CosmeticPacks.Choice> choices) =>
        new(choices.OrderBy(c => c.Key, StringComparer.Ordinal).Select(c => KeyValuePair.Create(c.Key, (JsonNode?)new JsonObject
        {
            ["off"] = SortedTexts(c.Value.Off),
            ["sub"] = new JsonObject(c.Value.Sub.OrderBy(sub => sub.Key, StringComparer.Ordinal).Select(sub => KeyValuePair.Create(sub.Key, (JsonNode?)sub.Value)))
        })));

    // A cosmetic pack's choice: its options switched off, and each option's sub-option.
    static CosmeticPacks.Choice ReadChoice(JsonElement pack)
    {
        var off = pack.TryGetProperty("off", out var o) && o.ValueKind == JsonValueKind.Array
            ? o.EnumerateArray().Where(x => x.ValueKind == JsonValueKind.String).Select(x => x.GetString()!).ToHashSet(StringComparer.Ordinal) : [];
        var sub = new Dictionary<string, string>(StringComparer.Ordinal);
        if (pack.TryGetProperty("sub", out var s) && s.ValueKind == JsonValueKind.Object)
            foreach (var item in s.EnumerateObject()) if (item.Value.ValueKind == JsonValueKind.String) sub[item.Name] = item.Value.GetString()!;
        return new(off, sub);
    }

    public static HashSet<string> Disabled(string modsFolder) => Read(modsFolder).Disabled;

    public static void SetEnabled(string modsFolder, string id, bool enabled) => SetEnabled(modsFolder, [id], enabled);

    // Several mods with one write (ModBatch.Switch).
    public static void SetEnabled(string modsFolder, IEnumerable<string> ids, bool enabled) => Change(modsFolder, state =>
    {
        foreach (var id in ids)
            if (enabled) state.Disabled.Remove(id);
            else state.Disabled.Add(id);
    });

    // The Mods page's order, top first.
    public static void SetOrder(string modsFolder, IEnumerable<string> topFirst) => Change(modsFolder, state =>
    {
        state.Order.Clear();
        state.Order.AddRange(topFirst.Distinct(StringComparer.Ordinal));
    });

    public static void SetChoice(string modsFolder, string id, CosmeticPacks.Choice choice) => Change(modsFolder, state => state.Choices[id] = choice);

    // A mod whose id changed (a zipped pack without a name of its own, unpacked into a folder: ModInstaller) keeps its
    // switch, its place in the order and its pack choice. Nothing changes when the new id has settings of its own already.
    public static void RenameId(string modsFolder, string from, string to) => ChangeIf(modsFolder, state =>
    {
        if (from == to || state.Disabled.Contains(to) || state.Order.Contains(to) || state.Choices.ContainsKey(to)) return false;
        var off = state.Disabled.Remove(from);
        if (off) state.Disabled.Add(to);
        var at = state.Order.IndexOf(from);
        if (at >= 0) state.Order[at] = to;
        var chosen = state.Choices.Remove(from, out var choice);
        if (chosen) state.Choices[to] = choice!;
        return off || at >= 0 || chosen;
    });

    // Mod sync's blocklist: a lobby running a blocked mod is hidden and never joined (ModSyncPlan).
    public static void SetBlocked(string modsFolder, string id, bool blocked) => Change(modsFolder, state =>
    {
        if (blocked) state.Blocked.Add(id);
        else state.Blocked.Remove(id);
    });

    // Mod sync's trusted mods: one the player trusted (that exact content) downloads as a verified one does (a stranger's
    // only while sandboxed); untrusted (the Mods page), it is the player's to install again.
    // A trust of the same content that counts everywhere stays as it is: trusting it again where it would count only
    // sandboxed (a stranger host, a sandboxed game's prompt) does not narrow it.
    public static void SetTrusted(string modsFolder, TrustedMod mod) => Change(modsFolder, state =>
    {
        if (mod.SandboxOnly && state.Trusted.Any(t => t.Id == mod.Id && t.Hash == mod.Hash && !t.SandboxOnly)) return;
        state.Trusted.RemoveAll(t => t.Id == mod.Id && t.Hash == mod.Hash);
        state.Trusted.Add(mod);
    });

    public static void Untrust(string modsFolder, string id, string hash) => Change(modsFolder, state => state.Trusted.RemoveAll(t => t.Id == id && t.Hash == hash));

    // Hosting: whether joiners who lack this player's mods may download them from this machine.
    public static void SetShare(string modsFolder, bool share) => Change(modsFolder, state => state.Share = share);

    // The Galactic Map: whether public lobbies whose host plays with edited stats are shown.
    public static void SetShowEditedStats(string modsFolder, bool show) => Change(modsFolder, state => state.ShowEditedStats = show);

    // Hosting: whether this player's Public lobbies are listed on other HellForge players' Galactic Map.
    public static void SetListPublic(string modsFolder, bool list) => Change(modsFolder, state => state.ListPublic = list);
    // Hosting: whether friends play with this player's editor changes instead of their own.
    public static void SetHostStats(string modsFolder, bool host) => Change(modsFolder, state => state.HostStats = host);

    // null: the game's own odds.
    public static void SetForgeCreditChance(string modsFolder, int? percent) => Change(modsFolder, state =>
        state.ForgeCreditChance = percent is null or (>= 0 and <= 100) ? percent : throw new InvalidDataException("A Forge Credits chance is 0 to 100."));
    public static int? ForgeCreditChance(string modsFolder) => Read(modsFolder).ForgeCreditChance;

    static void Change(string modsFolder, Action<State> change) => ChangeIf(modsFolder, state => { change(state); return true; });

    // Reads the settings, changes them and writes them back, as one step for every program that changes them. change
    // answers whether there is anything to write. Not an overload of Change: "state => state.Share = share" would bind to it,
    // and switching something off would write nothing.
    static void ChangeIf(string modsFolder, Func<State, bool> change)
    {
        var path = Path.Combine(modsFolder, FileName);
        using var held = SafeFile.Lock(path);
        var state = Read(modsFolder, forChange: true);
        if (!change(state)) return;
        // The pack in use is saved with every change, so its own file always shows its switches.
        if (state.Modpack != null) WriteModpack(modsFolder, state.Modpack, state.Disabled, null);
        var root = new JsonObject();
        foreach (var setting in Settings)
            if (setting.Write(state) is { } value) root[setting.Key] = value;
        var text = root.ToJsonString(new JsonSerializerOptions { WriteIndented = true }) + "\n";
        LastWritten = text;
        SafeFile.Write(path, text);
        File.Delete(Path.Combine(modsFolder, LegacyFileName));
    }
}
