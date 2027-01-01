using HellForge.Core.GameData;

namespace HellForge.Core;

// A HellForge mod: a folder in <installation>/mods with a hellforge-mod.json manifest, or a .zip of one (ModArchives), and optionally
//   code    a DLL written against the HellForge mod SDK (native/mod-sdk/hellforge_mod.h), loaded into the game by the mod loader;
//   data/   the game's own mod format (<bundle>.patch_<n>, .gpu_resources, .stream), staged into game/data per session;
//   hellforge-data.json  a data spec: patches HellForge builds from the player's own game data and stages like data/, so the mod ships no game bytes (GameData/ModDataBuilder.cs);
//   hellforge-recipe.json  the author's patch files as a recipe that rebuilds the game's bytes in them from the player's game (ModAssets.cs);
//   native  engine edits HellForge applies in the running game's memory (docs/modding/data.md "Native edits in the manifest"):
//     networkFieldTypes  widen a named network field type (only widen; kind, bits and min must be as expected);
//     componentWrites    set u32 fields of an entity's component record, only from their expected vanilla value.
// A gameplay mod changes how the game plays; friends must run the same shared gameplay mods to play together, while a
// per-player one (stats, and later client-only data) each player keeps their own.
public sealed record NetworkFieldTypeEdit(string Name, int ExpectKind, int ExpectBits, int ExpectMin, int Bits);
public sealed record ComponentFieldEdit(string Name, int Offset, uint Expect, uint Value);
public sealed record ComponentWrite(string Component, ulong Resource, IReadOnlyList<ComponentFieldEdit> Fields);

// Whether friends need the same copy of a gameplay mod (Shared: it changes what every machine sees or needs) or each
// player runs their own (PerPlayer: stats and client-only content, which co-op leaves to each machine).
public enum CoopTier { Shared, PerPlayer }

public sealed record ModManifest(string Id, string Name, string Version, string Description, bool Gameplay, string Folder,
    IReadOnlyList<NetworkFieldTypeEdit> NetworkFieldTypes, IReadOnlyList<ComponentWrite> ComponentWrites, IReadOnlyList<string> DataFiles)
{
    public bool HasNative => NetworkFieldTypes.Count > 0 || ComponentWrites.Count > 0;
    // The mod's code DLL (a file name in its folder), loaded by the HellForge mod loader.
    public string? CodeDll { get; init; }
    public bool HasCode => CodeDll != null;
    // A source mod (C or C++ under src/): HellForge builds it before each session (ModBuilds) and loads that build, BuiltDll;
    // a prebuilt mod's DLL is the one in its folder.
    public bool HasSource { get; init; }
    public string? BuiltDll { get; init; }
    public string? DllPath => BuiltDll ?? (CodeDll != null && !HasSource ? Path.Combine(Folder, CodeDll) : null);
    // Its code may be set up and taken out while the game runs (the manifest's "code": {"live": true}, SDK 16): a live
    // change of the session's mods takes it without a restart (LiveModPlan).
    public bool Live { get; init; }
    public IReadOnlyList<StatsEdit> Stats { get; init; } = [];
    // The in-game loader applies its code, stats and component writes, and its network field types (its nettype lines).
    public bool NeedsLoader => HasCode || Stats.Count > 0 || ComponentWrites.Count > 0 || NetworkFieldTypes.Count > 0 || Packages.Count > 0 || SoundBanks.Count > 0;
    // Off in the installation's hellforge-mods.json (the launcher's Mods page): listed, but not loaded.
    public bool Enabled { get; init; } = true;
    // The zip in the mods folder this mod was unpacked from (its Folder is then under mods/.unpacked), or null.
    public string? Archive { get; init; }
    // The mod has a data spec (hellforge-data.json), whose patches are generated per installation (ModDataCache).
    public bool HasDataSpec { get; init; }
    // Its data spec's own packages, which the loader may load (the plan's package lines).
    public IReadOnlyList<ModDataPackage> Packages { get; init; } = [];
    // The game packages its data spec patches ("archives"): real packages its code may need resident, so load_package
    // takes them too (the plan's archive lines), not only the catalogue's.
    public IReadOnlyList<ulong> PatchedArchives { get; init; } = [];
    // Its data spec's sound banks, by the package or game archive that holds each: the loader loads a bank into Wwise
    // once that package is resident (the plan's bank lines).
    public IReadOnlyList<(ulong Package, ulong Bank)> SoundBanks { get; init; } = [];
    // The icons its data spec builds (texture and GUI material, by name hash): the only icons the loader lets its code name.
    public IReadOnlyList<ulong> Icons { get; init; } = [];
    // Its data spec's weapon paints (DataPaint), which the loader adds for it.
    public IReadOnlyList<DataPaint> Paints { get; init; } = [];
    // Why HellForge does not check all of the data spec's output (DataSpecs.Unchecked: a "replace", or a type outside the
    // reviewed ones), or null: mod sync takes such a spec as raw data (ModSets.ClassOf).
    public string? UncheckedSpec { get; init; }
    // The folder of the spec's generated patches for this session, set by ModDataCache.Prepare.
    public string? GeneratedData { get; init; }
    // A cosmetic pack (CosmeticPacks): its options, the player's choice, and the folders that choice stages.
    public CosmeticPacks.Pack? Pack { get; init; }
    public CosmeticPacks.Choice PackChoice { get; init; } = CosmeticPacks.Choice.Default;
    public IReadOnlyList<string> PackFolders { get; init; } = [];
    // The Mods page's groups: gameplay mods (friends need the same ones; the same order is up to them) and cosmetic ones.
    public bool Cosmetic => !Gameplay;
    // Whether friends need the same copy (CoopTier.Shared) or each player keeps their own (CoopTier.PerPlayer), from the
    // manifest's "coop" or what the mod changes (ModCatalog.Tier).
    public CoopTier Coop { get; init; } = CoopTier.Shared;
    // The mod's co-op level: changes other machines see or need raise it (the manifest's "coopLevel"). Copies of a mod with
    // the same level play together whatever their files (ModSets.MatchLines); one without it is compared by its files.
    public int? CoopLevel { get; init; }
    // The picture the Mods page shows for it (a manifest's "icon", a pack's IconPath): a file in its folder, or null.
    public string? Icon { get; init; }
    // A patch of it holds Lua scripts (ModCatalog.HoldsLua): an HD2Runtime or Bingus Shared Loader mod, or one made for them.
    public bool Lua { get; init; }
    // Where players get it (the manifest's "url", an https:// address: ModCatalog.WebAddress), or null. The Mods page links
    // it, and mod sync's prompt offers it (GET IT) to a joiner who has to install the mod themselves.
    public string? Url { get; init; }
    // Arrowhead's premium content the mod builds on (the manifest's "premium", PremiumContent entries): a player who does
    // not own all of it gets none of the mod's weapons and stratagems, and a cosmetic mod is not loaded for them.
    public IReadOnlyList<string> Premium { get; init; } = [];
    // The game patch files its recipe makes (hellforge-recipe.json, ModAssets), relative to its folder: rebuilt from the
    // player's game, never counted or shared as the mod's files. AssetsPending says why they are not in place yet (the mod
    // does not load until they are), or null.
    public IReadOnlyList<string> AssetOutputs { get; init; } = [];
    public string? AssetsPending { get; init; }
    // Why HellForge never loads it (LuaRuntimes.EditorUnsupported: HD2R Editor), or null. Such a mod stays listed but off,
    // whatever the Mods page's switch says.
    public string? Unsupported { get; init; }
    // The manifest's "requires", "loadAfter" and "loadBefore": warnings only (ModDependencies), outside the modlist code.
    public ModNeeds Needs { get; init; } = ModNeeds.None;
}
