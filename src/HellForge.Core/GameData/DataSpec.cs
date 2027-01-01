using System.Globalization;
using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace HellForge.Core.GameData;

// A mod's data spec, hellforge-data.json in its folder: the game data patches HellForge generates for the mod from the
// player's own game files (ModDataBuilder), so a mod never ships game bytes. Each patch lists the archives it patches
// (the bundles that load with what it adds) and its resources:
//   copy     a game resource under the mod's own name, optionally edited: references replaced, colour curves,
//            material colours, a colour lookup texture recoloured;
//   include  game resources unchanged under their own names (what a copy needs loaded with it);
//   icon, texture, sounds  a stratagem icon, a texture (TextureImage) or a sound bank (SoundBank) from the mod's files.
// A copy or include reads the player's game copy, or with "source": "steam" the newer build of the player's own Steam install,
// or with "source": {"build": ...} a past build's (cut content), fetched from Steam once (BuildResources). An include from Steam or a past build must be new to the copy.
//   mesh     (on a unit copy) the mod's own geometry from an OBJ in the mod folder, in every render and shadow mesh.
// docs/modding/data.md "Data specs" describes the format.
public sealed record DataSpec(IReadOnlyList<DataPatch> Patches, IReadOnlyList<string> Inputs)
{
    public bool UsesSteam => Patches.Any(p => p.Resources.Any(r => r.Steam));
    // The other mods whose own patches it edits (DataPatch.Mod), in order.
    public IReadOnlyList<string> Mods => [.. Patches.Select(p => p.Mod).OfType<string>().Distinct().Order(StringComparer.Ordinal)];
    // The past builds its resources come from ("<depot>:<manifest>", AssetMigration.GameBuilds), in order.
    public IReadOnlyList<string> Builds => [.. Patches.SelectMany(p => p.Resources).Select(r => r.Build).OfType<string>().Distinct().Order(StringComparer.Ordinal)];
    // Weapon paints declared as data (DataPaint); their colour tables are a package patch of Patches.
    public IReadOnlyList<DataPaint> Paints { get; init; } = [];
}
// A patch for game archives, or (Package) a package of the mod's own: a whole archive of its own id, loaded at session
// start or only when asked for (load_package, or a record that names it).
// With Mod, a patch of edits to resources another mod ships (ModPatches): written for each bundle that mod ships them in
// and staged right after that mod's own patches, so it stands for that mod's version whatever the load order.
public sealed record DataPatch(IReadOnlyList<string> Archives, IReadOnlyList<DataResource> Resources, ModDataPackage? Package = null)
{
    public string? Mod { get; init; }
}
public sealed record ModDataPackage(string Name, ulong Id, bool Session);
public abstract record DataResource(string Where)
{
    public bool Steam { get; init; }
    // A past build it is read from (BuildResources), or null.
    public string? Build { get; init; }
    // Another mod whose own patches it is read from (an edit's "source": {"mod": ...}), or null.
    public string? Mod { get; init; }
}
public sealed record CopyResource(string Where, ulong Type, ulong From, string Name, IReadOnlyDictionary<int, ulong> Expect,
    IReadOnlyList<Replacement> Replace, CurveEdit? Curves, IReadOnlyDictionary<uint, double[]>? Colours, ResourceEdits.LutRecolour? Lut, MeshFile? Mesh = null,
    IReadOnlyDictionary<uint, ulong>? Textures = null, IReadOnlyList<ShaderFile>? Shaders = null) : DataResource(Where)
{
    // A unit copy's own physics instead of its base's (UnitJoints.cs PhysicsSpec), and joints moved to new rest
    // positions in the unit's space, by name ("#" and the hash for a joint the game names only by hash).
    public PhysicsSpec? Physics { get; init; }
    public IReadOnlyDictionary<string, double[]>? Joints { get; init; }
    // Joints given a new parent ("joints": {"name": {"at": [x, y, z], "parent": "boss"}}): a joint the game animates
    // keeps its old parent's pose, so a part that must follow the body hangs from a joint the clips leave alone.
    public IReadOnlyDictionary<string, string>? JointParents { get; init; }
    // Joints whose move the base's clips follow ({"at": [x, y, z], "clips": true}): a turret's elevation, which its
    // aim clip would otherwise hold at the base's pivot.
    public IReadOnlySet<string>? ClipJoints { get; init; }
    // Joints turned about the unit's X, Y and Z axes ("rot", degrees), with everything below them.
    public IReadOnlyDictionary<string, double[]>? JointTurns { get; init; }
    // Pieces of its own meshes left out: those a cut box holds, and with keep boxes those none of them holds (UnitRig.Cut).
    public IReadOnlyList<UnitRig.Box>? Cut { get; init; }
    public IReadOnlyList<UnitRig.Box>? Keep { get; init; }
    // Edits of its slots and meshes, as an edit of a game unit makes them (EditResource).
    public EditResource? Unit { get; init; }
}
// A unit copy's own geometry: an OBJ in the mod folder (UnitMesh), scaled, Y-up or the game's Z-up; with UnitSpace its
// coordinates are the unit's own (the frame its joints and attach points are in), otherwise its render mesh's.
// With Parts, each object of the OBJ rides the unit joint it is named after, in the unit's own space (UnitMesh).
// DetailUv: units a metre of a second UV set made for it (0: none, the OBJ's own UVs in every set).
public sealed record MeshFile(string Obj, double Scale, bool YUp, bool UnitSpace = false, bool Parts = false, double CullMargin = 0, double DetailUv = 0);
// A material copy's own code for a shader stage: the stage's offset in the GPU part, a compiled shader in the mod folder, and
// for a shader host's stage what the game's stage must be.
public sealed record ShaderFile(int Offset, string Dxbc, HostStage? Host = null);
public sealed record IncludeResources(string Where, ulong Type, IReadOnlyList<ulong> Ids) : DataResource(Where);
// A game resource edited in place: each stage is the signed DXBC container at At in the GPU part, which must carry Digest,
// with bytes set at offsets inside the container. A texture edit can instead add layers (PNGs in the mod folder) after
// the game's own, so an array texture such as the weapons' camouflage tiler keeps its layers and gains more. A unit edit
// can instead rename material slots (UnitSlots), so a weapon body on a slot of its own takes the game's paints. A xaml
// edit puts text into a game view at anchors that occur once (XamlText), such as a tab added to a tab control.
public sealed record EditResource(string Where, ulong Type, ulong Id, IReadOnlyList<StageEdit> Stages, IReadOnlyList<BytesEdit> Bytes, GpuPin? Gpu,
    IReadOnlyList<string>? Layers = null, IReadOnlyDictionary<uint, uint>? Slots = null, IReadOnlyList<XamlInsert>? Xaml = null) : DataResource(Where)
{
    // A unit edit can also rig parts of its meshes onto joints of its own (UnitRig), so code can turn them, erase
    // triangles (UnitRig.Erase) to open a hole in it, and move pieces to visibility tiles of their own (UnitTiles).
    public IReadOnlyList<UnitRig.Entry>? Rig { get; init; }
    public IReadOnlyList<UnitRig.Box>? Erase { get; init; }
    public IReadOnlyList<UnitTiles.Entry>? Tiles { get; init; }
    // A texture edit's layers of the game's own replaced, by number: a PNG in the mod folder each.
    public IReadOnlyDictionary<int, string>? Replaced { get; init; }
    public bool EditsMeshes => Rig != null || Erase != null || Tiles != null;
}
public enum XamlPlace { After, Before, Replace }
public sealed record XamlInsert(string Anchor, string Text, XamlPlace Place = XamlPlace.After);
public sealed record StageEdit(int At, byte[] Digest, IReadOnlyList<(int Offset, byte[] Bytes)> Set);
// Main: in the resource's main part instead of its GPU part.
public sealed record BytesEdit(int At, byte[] Expect, byte[] Set, bool Main = false);
public sealed record GpuPin(int? Size, byte[]? Sha256);
public sealed record IconResource(string Where, string Name, string Png, string Prepare) : DataResource(Where);
// A compiled shader in a named host (mappings/shader-hosts.json), under the mod's name; Mesh for a host that draws one.
public sealed record ShaderResource(string Where, string Host, string Name, string Dxbc, MeshFile? Mesh) : DataResource(Where);
// A texture of the mod's own: one PNG per layer (more than one is an array texture), its format and category.
public sealed record TextureResource(string Where, string Name, IReadOnlyList<string> Pngs, string Format, uint Category) : DataResource(Where);
// A unit's own animations from a JSON file in the mod folder (AnimationSet): its bones, clips and state machine, built for
// the unit copy named Unit in the same patch, which then uses them.
public sealed record AnimationsResource(string Where, string File, string Unit) : DataResource(Where);
// A unit of the mod's own from a glTF model (ModelUnit): materials by the model's material names, LOD sizes (null: the
// weapons' own), and optionally a game unit whose physics it takes under its name (OwnPhysics: a file made from that
// unit's, or edits on it), one whose animations it plays, one whose ragdoll profile it takes under its name, and metres
// its cull boxes grow by each way. Tiles: its first UV set's u carries visibility tiles.
public sealed record ModelResource(string Where, string Name, string File, IReadOnlyDictionary<string, ulong> Materials, IReadOnlyList<double>? LodSizes,
    ulong? Physics, ulong? AnimationsFrom, ulong? Ragdoll = null, double CullMargin = 0, PhysicsSpec? OwnPhysics = null, bool Tiles = false,
    ClipsSpec? Clips = null) : DataResource(Where);
// A sound bank of the mod's own: its events from WAVs in the mod folder, under a copy of a game bank's mixer.
public sealed record SoundsResource(string Where, string Name, IReadOnlyList<SoundFile> Sounds, ulong MixerBank, uint Mixer) : DataResource(Where);
// Wavs: one, or several the event picks from at random.
public sealed record SoundFile(string Event, IReadOnlyList<string> Wavs, double Gain, IReadOnlyList<string>? Stops = null, bool Loop = false,
    IReadOnlyList<string>? Plays = null, IReadOnlyList<SoundCurve>? Curves = null);
// SDK 69: a sound's pitch (cents) or volume (dB) along a game parameter, such as vehicle_rpm, linear between points.
public sealed record SoundCurve(string Parameter, string Property, IReadOnlyList<(double X, double Y)> Points);
public sealed record Replacement(ulong From, ulong To, IReadOnlyList<int>? At);
// Colour curve keys recoloured by a preset or towards a colour; Keys, if given, is how many keys must change. Any: every
// key at least 2 bright (a green gas, a white smoke), not only the warm ones.
// Brightness: a factor on the colours, after the recolouring if there is one.
public sealed record CurveEdit(string? Preset, double[]? Colour, int? Keys, bool Any = false, double Brightness = 1);

public static partial class DataSpecs
{
    public const string FileName = "hellforge-data.json";
    public const string WarmToBlue = "warm-to-blue";

    [GeneratedRegex("^[0-9a-f]{16}$")]
    private static partial Regex ArchiveName();

    [GeneratedRegex("^[A-Za-z0-9_.-]+(/[A-Za-z0-9_.-]+)+$")]
    private static partial Regex ResourceName();

    [GeneratedRegex("^0x[0-9A-Fa-f]{1,16}$")]
    private static partial Regex Hash64();

    [GeneratedRegex("^0x[0-9A-Fa-f]{1,8}$")]
    private static partial Regex Hash32();

    [GeneratedRegex("^[A-Za-z0-9_]{1,100}$")]
    private static partial Regex EventName();

    [GeneratedRegex("^#[0-9A-Fa-f]{6}$")]
    private static partial Regex HexColour();

    // The resource types a spec may copy and stay content for mod sync (ModSets.ClassOf), each with the one edit HellForge
    // reviewed for it: a unit's mesh (and its physics), a material's colours and textures, a texture's colour lookup, an effect's
    // colour curves. An include also takes the game's sound banks: it adds the game's own bytes unchanged.
    static readonly HashSet<ulong> CopiedTypes = [ResourceTypes.Unit, ResourceTypes.Material, ResourceTypes.Texture, ResourceTypes.Particles];
    static readonly HashSet<ulong> IncludedTypes = [.. CopiedTypes, ResourceTypes.WwiseBank, ResourceTypes.WwiseDependency];

    // Whether HellForge checks everything the spec builds, so mod sync may take it from any host: no "replace" (it writes
    // any 8 bytes over any value at any offset), only the types above (never lua), and each edit only on its own type.
    // Icons and textures are always checked: HellForge encodes their PNGs itself. Animations too: HellForge encodes
    // every value of them itself, in range. Null: checked; otherwise why not.
    public static string? Unchecked(DataSpec spec)
    {
        foreach (var resource in spec.Patches.SelectMany(p => p.Resources))
            switch (resource)
            {
                case IncludeResources include when !IncludedTypes.Contains(include.Type):
                    return $"{include.Where} includes {ResourceTypes.Describe(include.Type)} resources";
                case CopyResource copy when !CopiedTypes.Contains(copy.Type):
                    return $"{copy.Where} copies a {ResourceTypes.Describe(copy.Type)} resource";
                case CopyResource copy when copy.Replace.Count > 0:
                    return $"{copy.Where} replaces values (\"replace\")";
                case CopyResource { Physics: not null } copy:
                    return $"{copy.Where} brings its own physics";
                case ModelResource { OwnPhysics: not null } model:
                    return $"{model.Where} brings its own physics";
                case CopyResource { Shaders.Count: > 0 } copy:
                    return $"{copy.Where} brings its own shader code";
                case ShaderResource shader:
                    return $"{shader.Where} brings its own shader code";
                case EditResource { Mod: { } mod } edit:
                    return $"{edit.Where} edits {mod}'s {ResourceTypes.Describe(edit.Type)} 0x{edit.Id:X16} in place";
                case EditResource edit:
                    return $"{edit.Where} edits the game's {ResourceTypes.Describe(edit.Type)} 0x{edit.Id:X16} in place";
                case CopyResource copy when copy.Curves != null && copy.Type != ResourceTypes.Particles || copy.Colours != null && copy.Type != ResourceTypes.Material ||
                    copy.Lut != null && copy.Type != ResourceTypes.Texture || copy.Textures != null && copy.Type != ResourceTypes.Material:
                    return $"{copy.Where} edits a {ResourceTypes.Describe(copy.Type)} resource as another type";
            }
        return null;
    }

    // The spec of a mod folder, or null when it has none. Its structure and input files are checked here; whether the
    // game has what it names is checked when it is built.
    public static DataSpec? Load(string folder)
    {
        var path = Path.Combine(folder, FileName);
        if (!File.Exists(path)) return null;
        try
        {
            using var document = JsonDocument.Parse(File.ReadAllText(path));
            return Parse(document.RootElement, folder);
        }
        catch (JsonException error) { throw new InvalidDataException($"{FileName}: {error.Message}"); }
        catch (InvalidDataException error) { throw new InvalidDataException($"{FileName}: {error.Message}"); }
    }

    // A spec from its text alone, its input files not looked for (folder null): what mod sync reads of a download before
    // its other files (ModSets.Declared).
    public static DataSpec FromJson(string json)
    {
        try
        {
            using var document = JsonDocument.Parse(json);
            return Parse(document.RootElement, null);
        }
        catch (JsonException error) { throw new InvalidDataException($"{FileName}: {error.Message}"); }
    }

    static DataSpec Parse(JsonElement root, string? folder)
    {
        Fields(root, "", "format", "patches", "paints");
        if (!root.TryGetProperty("format", out var format) || format.ValueKind != JsonValueKind.Number || !format.TryGetInt32(out var version) || version != 1)
            throw new InvalidDataException("format must be 1.");
        var patches = new List<DataPatch>();
        var inputs = new SortedSet<string>(StringComparer.Ordinal);
        var p = 0;
        var (paints, paintPatch) = ReadPaints(root);
        foreach (var patch in paintPatch != null && !root.TryGetProperty("patches", out _) ? [] : Items(root, "patches", ""))
        {
            var at = $"patches[{p++}]";
            Fields(patch, at, "archives", "package", "load", "resources");
            var resources = new List<DataResource>();
            var r = 0;
            foreach (var resource in Items(patch, "resources", at))
                resources.Add(Resource(resource, $"{at}.resources[{r++}]", folder, inputs));
            if (resources.Count == 0) throw new InvalidDataException($"{at}: resources are missing.");
            if (ModPatch(patch, at, resources) is { } modPatch) { patches.Add(modPatch); continue; }
            var package = ReadPackage(patch, at);
            var archives = package != null ? [] : ReadArchives(patch, at);
            patches.Add(new(archives, resources, package));
        }
        if (paintPatch != null) patches.Add(paintPatch);
        if (patches.Count == 0) throw new InvalidDataException("patches are missing.");
        if (patches.Where(x => x.Package != null).GroupBy(x => x.Package!.Id).FirstOrDefault(g => g.Count() > 1) is { } twice)
            throw new InvalidDataException($"package {twice.First().Package!.Name} is named by two patches.");
        return new(patches, [.. inputs]) { Paints = paints };
    }

    // A patch of edits to another mod's resources, or null for any other. Its bundles are where that mod ships what it
    // edits, so it names none.
    static DataPatch? ModPatch(JsonElement patch, string at, List<DataResource> resources)
    {
        if (resources.FirstOrDefault(x => x.Mod != null)?.Mod is not { } mod) return null;
        if (resources.Any(x => x is not EditResource || x.Mod != mod))
            throw new InvalidDataException($"{at}: a patch with an edit of another mod's resource holds only edits of that one mod's resources.");
        if (patch.TryGetProperty("archives", out _) || patch.TryGetProperty("package", out _) || patch.TryGetProperty("load", out _))
            throw new InvalidDataException($"{at}: a patch of another mod's resources takes no archives or package: it goes where that mod ships them.");
        return new([], resources) { Mod = mod };
    }

    static List<string> ReadArchives(JsonElement patch, string at)
    {
        var archives = Items(patch, "archives", at).Select(a => a.ValueKind == JsonValueKind.String && ArchiveName().IsMatch(a.GetString()!)
            ? a.GetString()! : throw new InvalidDataException($"{at}: an archive is 16 lowercase hex digits, such as \"dbd9381f9ea9788f\".")).ToList();
        return archives.Count > 0 && archives.Distinct().Count() == archives.Count ? archives : throw new InvalidDataException($"{at}: archives are missing or repeated.");
    }

    // "package": the mod's own package by name (exactly one of it and "archives"), "load": "session" (the default) or
    // "request". Its id must not be a 16-hex-digit name of the game's that a hash could meet, so it is the name's hash.
    static ModDataPackage? ReadPackage(JsonElement patch, string at)
    {
        var has = patch.TryGetProperty("package", out _);
        if (has == patch.TryGetProperty("archives", out _)) throw new InvalidDataException($"{at}: a patch has exactly one of archives or package.");
        if (!has)
        {
            if (patch.TryGetProperty("load", out _)) throw new InvalidDataException($"{at}: load is for a package.");
            return null;
        }
        var name = Text(patch, "package", at);
        if (name.Length > 200 || !ResourceName().IsMatch(name)) throw new InvalidDataException($"{at}: package is the mod's own package path, such as \"you/your_mod/rifle\".");
        var load = patch.TryGetProperty("load", out _) ? Text(patch, "load", at) : "session";
        if (load is not ("session" or "request")) throw new InvalidDataException($"{at}: load is session or request.");
        return new(name, EngineHash.Murmur64A(Encoding.UTF8.GetBytes(name)), load == "session");
    }

    static DataResource Resource(JsonElement e, string at, string? folder, ISet<string> inputs)
    {
        if (e.ValueKind != JsonValueKind.Object) throw new InvalidDataException($"{at}: a resource is an object.");
        var kinds = new[] { "copy", "include", "icon", "texture", "animations", "model", "sounds", "edit" }.Where(k => e.TryGetProperty(k, out _)).ToList();
        if (kinds.Count == 0 && e.TryGetProperty("shader", out _)) return ReadShader(e, at, folder, inputs);
        if (kinds.Count != 1) throw new InvalidDataException($"{at}: a resource has exactly one of copy, include, icon, texture, animations, model, sounds, edit or shader.");
        switch (kinds[0])
        {
            case "include": return ReadInclude(e, at);
            case "icon": return ReadIcon(e, at, folder, inputs);
            case "texture": return ReadTexture(e, at, folder, inputs);
            case "animations": return ReadAnimations(e, at, folder, inputs);
            case "model": return ReadModel(e, at, folder, inputs);
            case "sounds": return ReadSounds(e, at, folder, inputs);
            case "edit": return ReadEdit(e, at, folder, inputs);
        }
        return ReadCopy(e, at, folder, inputs);
    }

    static IncludeResources ReadInclude(JsonElement e, string at)
    {
        Fields(e, at, "type", "include", "source");
        var ids = Items(e, "include", at).Select(id => Id(id, $"{at}.include")).ToList();
        if (ids.Count == 0) throw new InvalidDataException($"{at}: include lists no resources.");
        var (steam, build) = Source(e, at);
        return new IncludeResources(at, Type(e, at), ids) { Steam = steam, Build = build };
    }

    static AnimationsResource ReadAnimations(JsonElement e, string at, string? folder, ISet<string> inputs)
    {
        Fields(e, at, "animations", "unit");
        var file = Text(e, "animations", at).Replace('\\', '/');
        if (Path.IsPathRooted(file) || file.Split('/').Any(part => part is "" or "." or "..") || !file.EndsWith(".json", StringComparison.OrdinalIgnoreCase))
            throw new InvalidDataException($"{at}: animations is a .json file in the mod folder, such as \"animations/my_gun.json\".");
        if (folder != null && !File.Exists(Path.Combine(folder, file))) throw new InvalidDataException($"{at}: {file} is missing.");
        var unit = Text(e, "unit", at);
        if (unit.Length == 0) throw new InvalidDataException($"{at}: unit names the unit copy the animations are for.");
        inputs.Add(file);
        return new AnimationsResource(at, file, unit);
    }

    static IconResource ReadIcon(JsonElement e, string at, string? folder, ISet<string> inputs)
    {
        Fields(e, at, "icon", "name", "prepare");
        var png = Text(e, "icon", at).Replace('\\', '/');
        if (Path.IsPathRooted(png) || png.Split('/').Any(part => part is "" or "." or "..") || !png.EndsWith(".png", StringComparison.OrdinalIgnoreCase))
            throw new InvalidDataException($"{at}: icon is a .png file in the mod folder, such as \"icons/my_stratagem.png\".");
        if (folder != null && !File.Exists(Path.Combine(folder, png))) throw new InvalidDataException($"{at}: {png} is missing.");
        var prepare = e.TryGetProperty("prepare", out _) ? Text(e, "prepare", at) : "raw";
        if (prepare is not ("raw" or "auto" or "image")) throw new InvalidDataException($"{at}: prepare is raw, auto or image.");
        inputs.Add(png);
        return new IconResource(at, Name(e, at), png, prepare);
    }

    static TextureResource ReadTexture(JsonElement e, string at, string? folder, ISet<string> inputs)
    {
        Fields(e, at, "texture", "name", "format", "category");
        var texture = Property(e, "texture", at);
        var pngs = (texture.ValueKind == JsonValueKind.Array ? texture.EnumerateArray().ToList() : [texture])
            .Select(p => p.ValueKind == JsonValueKind.String ? p.GetString()!.Replace('\\', '/') : "").ToList();
        if (pngs.Count == 0 || pngs.Any(p => !InModFolder(p) || !p.EndsWith(".png", StringComparison.OrdinalIgnoreCase)))
            throw new InvalidDataException($"{at}: texture is a .png file in the mod folder, or a list of them for an array texture.");
        foreach (var png in pngs)
        {
            if (folder != null && !File.Exists(Path.Combine(folder, png))) throw new InvalidDataException($"{at}: {png} is missing.");
            inputs.Add(png);
        }
        var format = Text(e, "format", at);
        if (!TextureImage.Formats.ContainsKey(format)) throw new InvalidDataException($"{at}: format is {string.Join(", ", TextureImage.Formats.Keys)}.");
        var category = 0u;
        if (e.TryGetProperty("category", out _))
        {
            var name = Text(e, "category", at);
            category = Hash32().IsMatch(name) ? uint.Parse(name[2..], NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture)
                : name.Length > 0 ? TextureImage.Category(name) : throw new InvalidDataException($"{at}: category is a name, such as normal, or 0x<8 hex digits>.");
        }
        return new TextureResource(at, Name(e, at), pngs, format, category);
    }

    static SoundsResource ReadSounds(JsonElement e, string at, string? folder, ISet<string> inputs)
    {
        Fields(e, at, "sounds", "name", "mixer_bank", "mixer");
        var sounds = Items(e, "sounds", at).Select((s, i) => ReadSound(s, $"{at}.sounds[{i}]", folder, inputs)).ToList();
        if (sounds.Count == 0) throw new InvalidDataException($"{at}: sounds lists no sounds.");
        var mixer = Text(e, "mixer", at);
        if (!Hash32().IsMatch(mixer)) throw new InvalidDataException($"{at}: mixer is an actor-mixer of mixer_bank, 0x<8 hex digits>.");
        return new SoundsResource(at, Name(e, at), sounds, Id(Property(e, "mixer_bank", at), $"{at}.mixer_bank"),
            uint.Parse(mixer[2..], NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture));
    }

    static SoundFile ReadSound(JsonElement s, string at, string? folder, ISet<string> inputs)
    {
        Fields(s, at, "event", "wav", "gain", "stops", "loop", "plays", "curves");
        var name = Text(s, "event", at);
        if (!EventName().IsMatch(name)) throw new InvalidDataException($"{at}: event is a name of letters, digits and _ (up to 100), prefixed with yours.");
        var wavs = Property(s, "wav", at) is { ValueKind: JsonValueKind.Array } ? Items(s, "wav", at).Select(w => Wav(w, at, folder)).ToList() : [Wav(Property(s, "wav", at), at, folder)];
        if (wavs.Count is 0 or > MaxWavs) throw new InvalidDataException($"{at}: wav lists 1 to {MaxWavs} files.");
        inputs.UnionWith(wavs);
        var gain = s.TryGetProperty("gain", out var g) && g.ValueKind == JsonValueKind.Number ? g.GetDouble() : s.TryGetProperty("gain", out _) ? double.NaN : 0;
        if (!double.IsFinite(gain) || gain is < -96 or > 24) throw new InvalidDataException($"{at}: gain is a number of dB, -96 to 24.");
        var stops = OtherSounds(s, "stops", at);
        var loop = s.TryGetProperty("loop", out var l) && (l.ValueKind is JsonValueKind.True or JsonValueKind.False ? l.GetBoolean()
            : throw new InvalidDataException($"{at}: loop is true or false."));
        var plays = OtherSounds(s, "plays", at);
        var curves = s.TryGetProperty("curves", out _) ? Items(s, "curves", at).Select((c, i) => ReadCurve(c, $"{at}.curves[{i}]")).ToList() : null;
        return new SoundFile(name, wavs, gain, stops, loop, plays, curves);
    }

    const int MaxWavs = 32;

    static string Wav(JsonElement e, string at, string? folder)
    {
        var wav = (e.ValueKind == JsonValueKind.String ? e.GetString()! : "").Replace('\\', '/');
        if (!InModFolder(wav) || !wav.EndsWith(".wav", StringComparison.OrdinalIgnoreCase)) throw new InvalidDataException($"{at}: wav is a .wav file in the mod folder, or a list of them.");
        return folder == null || File.Exists(Path.Combine(folder, wav)) ? wav : throw new InvalidDataException($"{at}: {wav} is missing.");
    }

    static List<string>? OtherSounds(JsonElement s, string field, string at) => s.TryGetProperty(field, out _)
        ? Items(s, field, at).Select(v => v.ValueKind == JsonValueKind.String && EventName().IsMatch(v.GetString()!) ? v.GetString()!
            : throw new InvalidDataException($"{at}: {field} lists event names of this bank's other sounds.")).ToList()
        : null;

    // {"parameter": "vehicle_rpm", "property": "pitch", "points": [[0, -1200], [10000, 1200]]}: x ascending, 2 to 32 points;
    // pitch in cents (-2400 .. 2400), volume in dB (-96 .. 24).
    static SoundCurve ReadCurve(JsonElement c, string at)
    {
        Fields(c, at, "parameter", "property", "points");
        var parameter = Text(c, "parameter", at);
        if (!EventName().IsMatch(parameter)) throw new InvalidDataException($"{at}: parameter is a game parameter's name, such as vehicle_rpm.");
        var property = Text(c, "property", at);
        var (lo, hi) = property switch
        {
            "pitch" => (-2400.0, 2400.0),
            "volume" => (-96.0, 24.0),
            _ => throw new InvalidDataException($"{at}: property is pitch or volume."),
        };
        var points = Items(c, "points", at).Select(p => p.ValueKind == JsonValueKind.Array && p.GetArrayLength() == 2 &&
            p[0].ValueKind == JsonValueKind.Number && p[1].ValueKind == JsonValueKind.Number ? (p[0].GetDouble(), p[1].GetDouble())
            : throw new InvalidDataException($"{at}: points are [x, y] pairs of numbers.")).ToList();
        if (points.Count is < 2 or > 32) throw new InvalidDataException($"{at}: points lists 2 to 32 [x, y] pairs.");
        for (var i = 0; i < points.Count; i++)
        {
            if (!double.IsFinite(points[i].Item1) || !double.IsFinite(points[i].Item2) || points[i].Item2 < lo || points[i].Item2 > hi)
                throw new InvalidDataException($"{at}: a {property} point's y is {lo} to {hi}.");
            if (i > 0 && points[i].Item1 <= points[i - 1].Item1) throw new InvalidDataException($"{at}: the points' x rise.");
        }
        return new SoundCurve(parameter, property, points);
    }

    static ModelResource ReadModel(JsonElement e, string at, string? folder, ISet<string> inputs)
    {
        Fields(e, at, "model", "name", "materials", "lods", "physics", "animationsFrom", "ragdoll", "cullMargin", "tiles", "clips");
        var file = ModelFile(e, "model", at, folder, inputs);
        var materials = Object(Property(e, "materials", at), $"{at}.materials").ToDictionary(m => m.Name, m => Id(m.Value, $"{at}.materials.{m.Name}"));
        if (materials.Count == 0) throw new InvalidDataException($"{at}: materials names a material resource for each of the model's materials.");
        var lods = e.TryGetProperty("lods", out _) ? Items(e, "lods", at).Select(v => v.ValueKind == JsonValueKind.Number && v.GetDouble() is > 0 and <= 100 ? v.GetDouble()
            : throw new InvalidDataException($"{at}: lods are the share of the screen at which each LOD starts, such as [1, 0.5, 0.25].")).ToList() : null;
        var (physics, own) = ModelPhysics(e, at, folder, inputs);
        ulong? animations = e.TryGetProperty("animationsFrom", out var a) ? Id(a, $"{at}.animationsFrom") : null;
        ulong? ragdoll = e.TryGetProperty("ragdoll", out var r) ? Id(r, $"{at}.ragdoll") : null;
        var clips = ModelClips(e, at, folder, inputs);
        if (clips != null && animations == null) throw new InvalidDataException($"{at}: clips replace the clips of an \"animationsFrom\" unit; name it.");
        return new ModelResource(at, Name(e, at), file, materials, lods, physics, animations, ragdoll, CullMargin(e, at), own, Flag(e, "tiles", at), clips);
    }

    // A glTF file of the mod's: it and its buffers are inputs of the build.
    static string ModelFile(JsonElement e, string field, string at, string? folder, ICollection<string> inputs)
    {
        var file = Text(e, field, at).Replace('\\', '/');
        if (!InModFolder(file) || !(file.EndsWith(".glb", StringComparison.OrdinalIgnoreCase) || file.EndsWith(".gltf", StringComparison.OrdinalIgnoreCase)))
            throw new InvalidDataException($"{at}: {field} is a .glb or .gltf file in the mod folder, such as \"models/rifle.glb\".");
        if (folder != null && !File.Exists(Path.Combine(folder, file))) throw new InvalidDataException($"{at}: {file} is missing.");
        inputs.Add(file);
        if (folder != null) foreach (var buffer in ModelBuffers(folder, file, at)) inputs.Add(buffer);
        return file;
    }

    // "clips": {"file": "<glb, default the model>", "replace": {"<game clip id>": "<glb animation>"},
    //           "add": {"<event>": {"clip": "<glb animation>", "loop": false, "hold": false, "blend": 0.2,
    //           "then": "<event>", "joints": ["<joint>"]}}}
    static ClipsSpec? ModelClips(JsonElement e, string at, string? folder, ICollection<string> inputs)
    {
        if (!e.TryGetProperty("clips", out var c)) return null;
        var where = $"{at}.clips";
        Fields(c, where, "file", "replace", "add");
        var replace = c.TryGetProperty("replace", out var r) ? ReplacedClips(r, $"{where}.replace") : [];
        var add = c.TryGetProperty("add", out var a) ? Object(a, $"{where}.add").Select(p => AddedClip(p.Name, p.Value, $"{where}.add.{p.Name}")).ToList() : [];
        var file = c.TryGetProperty("file", out _) ? ModelFile(c, "file", where, folder, inputs) : null;
        return replace.Count + add.Count > 0 ? new(replace, add, file) : throw new InvalidDataException($"{where} names nothing to replace or add.");
    }

    static Dictionary<ulong, ClipUse> ReplacedClips(JsonElement r, string where)
    {
        var replace = new Dictionary<ulong, ClipUse>();
        foreach (var p in Object(r, where))
        {
            var here = $"{where}.{p.Name}";
            if (!replace.TryAdd(Id(p.Name, here), UsedClip(p.Value, here))) throw new InvalidDataException($"{where} names {p.Name} twice.");
        }
        return replace;
    }

    // "<animation>", or {"clip": "<animation>", "seconds": 0.8} to play it in that time
    static ClipUse UsedClip(JsonElement v, string at)
    {
        if (v.ValueKind != JsonValueKind.Object) return new(AnimationName(v, at));
        Fields(v, at, "clip", "seconds");
        var seconds = !v.TryGetProperty("seconds", out var s) ? (double?)null : s.ValueKind == JsonValueKind.Number && s.GetDouble() is > 0 and <= 600 ? s.GetDouble()
            : throw new InvalidDataException($"{at}.seconds is more than 0 and at most 600.");
        return new(AnimationName(Property(v, "clip", at), $"{at}.clip"), seconds);
    }

    static ExtraClip AddedClip(string name, JsonElement v, string at)
    {
        if (name == GameData.ModelClips.Off) throw new InvalidDataException($"{at}: that event already ends an added clip.");
        Fields(v, at, "clip", "loop", "blend", "hold", "then", "joints");
        var blend = !v.TryGetProperty("blend", out var b) ? 0.2 : b.ValueKind == JsonValueKind.Number && b.GetDouble() is >= 0 and <= 10 ? b.GetDouble()
            : throw new InvalidDataException($"{at}.blend is 0 to 10 seconds.");
        var joints = !v.TryGetProperty("joints", out _) ? null
            : Items(v, "joints", at).Select(j => j.ValueKind == JsonValueKind.String && j.GetString() is { Length: > 0 } s ? s : throw new InvalidDataException($"{at}.joints lists joints by name.")).ToList();
        if (joints is { Count: 0 }) throw new InvalidDataException($"{at}.joints lists nothing.");
        return new(name, AnimationName(Property(v, "clip", at), $"{at}.clip"), Flag(v, "loop", at), (float)blend, Flag(v, "hold", at))
            { Then = v.TryGetProperty("then", out _) ? Text(v, "then", at) : null, Joints = joints };
    }

    static string AnimationName(JsonElement v, string at) =>
        v.ValueKind == JsonValueKind.String && v.GetString() is { Length: > 0 } s ? s : throw new InvalidDataException($"{at} names an animation of the model.");

    // A model's "physics": a game unit's id, or {"from": id, "file" or "bytes"} for physics of its own made from that unit's.
    static (ulong?, PhysicsSpec?) ModelPhysics(JsonElement e, string at, string? folder, ISet<string> inputs)
    {
        if (!e.TryGetProperty("physics", out var p)) return (null, null);
        if (p.ValueKind != JsonValueKind.Object) return (Id(p, $"{at}.physics"), null);
        return (Id(Property(p, "from", $"{at}.physics"), $"{at}.physics.from"), PhysicsObject(p, $"{at}.physics", folder, inputs, "from"));
    }

    static bool Flag(JsonElement e, string name, string at)
    {
        if (!e.TryGetProperty(name, out var flag)) return false;
        return flag.ValueKind is JsonValueKind.True or JsonValueKind.False ? flag.GetBoolean() : throw new InvalidDataException($"{at}: {name} is true or false.");
    }

    static double CullMargin(JsonElement e, string at)
    {
        if (!e.TryGetProperty("cullMargin", out var c)) return 0;
        return c.ValueKind == JsonValueKind.Number && c.GetDouble() is > 0 and <= 50 ? c.GetDouble()
            : throw new InvalidDataException($"{at}: cullMargin is the metres the model's cull boxes grow by each way, above 0 and at most 50.");
    }

    // A path in the mod folder: relative, without . or .. parts.
    internal static bool InModFolder(string path) => !Path.IsPathRooted(path) && !path.Split('/').Any(part => part is "" or "." or "..");

    // A .gltf file's buffer files, as mod-folder paths (they count toward the spec like the model).
    internal static List<string> ModelBuffers(string folder, string file, string at)
    {
        if (!file.EndsWith(".gltf", StringComparison.OrdinalIgnoreCase)) return [];
        var dir = Path.GetDirectoryName(file)?.Replace('\\', '/') ?? "";
        var list = new List<string>();
        foreach (var uri in Gltf.ExternalFiles(File.ReadAllBytes(Path.Combine(folder, file))))
        {
            var path = (dir.Length > 0 ? dir + "/" : "") + uri.Replace('\\', '/');
            if (!InModFolder(path) || !File.Exists(Path.Combine(folder, path))) throw new InvalidDataException($"{at}: the model's buffer {uri} is not a file beside it in the mod folder.");
            list.Add(path);
        }
        return list;
    }

    // A copy, its edits read in the spec's order.
    static CopyResource ReadCopy(JsonElement e, string at, string? folder, ISet<string> inputs)
    {
        Fields(e, at, "type", "copy", "name", "expect", "replace", "curves", "colours", "textures", "lut", "mesh", "shader", "source", "physics", "joints", "cut", "keep",
            "rig", "erase", "tiles", "slots");
        var type = Type(e, at);
        var expect = ReadExpect(e, at);
        var replace = ReadReplace(e, at);
        var curves = ReadCurves(e, at);
        var colours = ReadColours(e, at);
        var textures = ReadTextures(e, at);
        var lut = ReadLut(e, at);
        var mesh = ReadMesh(e, at, type, folder, inputs);
        var shaders = ReadShaders(e, at, type, folder, inputs);
        var cut = ReadBoxes(e, "cut", at, type);
        var keep = ReadBoxes(e, "keep", at, type);
        if ((cut != null || keep != null) && mesh != null) throw new InvalidDataException($"{at}: cut and keep are for the unit's own meshes, not a mesh of yours.");
        var unit = ReadUnitEdits(e, at, type);
        if (unit != null && mesh != null) throw new InvalidDataException($"{at}: rig, erase, tiles and slots are for the unit's own meshes, not a mesh of yours.");
        var (steam, build) = Source(e, at);
        var physics = ReadPhysics(e, at, type, folder, inputs);
        var joints = ReadJoints(e, at, type);
        return new CopyResource(at, type, Id(Property(e, "copy", at), at), Name(e, at), expect, replace, curves, colours, lut, mesh, textures, shaders)
            { Steam = steam, Build = build, Physics = physics, Joints = joints?.Item1, JointParents = joints is { Item2.Count: > 0 } j ? j.Item2 : null,
              ClipJoints = joints is { Item3.Count: > 0 } c ? c.Item3 : null, JointTurns = joints is { Item4.Count: > 0 } t ? t.Item4 : null,
              Cut = cut, Keep = keep, Unit = unit };
    }

    // What an edit of a game unit takes, on a copy: "slots", and "rig", "erase" and "tiles".
    static EditResource? ReadUnitEdits(JsonElement e, string at, ulong type)
    {
        var slots = e.TryGetProperty("slots", out var slotSpec) ? Slots(slotSpec, at) : null;
        var meshes = new[] { "rig", "erase", "tiles" }.Any(f => e.TryGetProperty(f, out _));
        if (slots == null && !meshes) return null;
        if (type != ResourceTypes.Unit) throw new InvalidDataException($"{at}: slots, rig, erase and tiles are for a unit.");
        return (meshes ? MeshEdits(e, at, 0) : new EditResource(at, type, 0, [], [], null)) with { Slots = slots };
    }

    // "cut" or "keep": [{ "in", "box": [x0, y0, z0, x1, y1, z1] }], boxes in a joint's frame (UnitRig.Cut).
    static List<UnitRig.Box>? ReadBoxes(JsonElement e, string field, string at, ulong type)
    {
        if (!e.TryGetProperty(field, out _)) return null;
        if (type != ResourceTypes.Unit) throw new InvalidDataException($"{at}: {field} is for a unit{(field == "erase" ? "" : " copy")}.");
        var boxes = new List<UnitRig.Box>();
        var i = 0;
        foreach (var item in Items(e, field, at))
        {
            var where = $"{at}.{field}[{i++}]";
            Fields(item, where, "in", "box");
            var (lo, hi) = ReadBox(item, where);
            boxes.Add(new(JointName(Text(item, "in", where), $"{where}.in"), lo, hi));
        }
        if (boxes.Count == 0) throw new InvalidDataException($"{at}: {field} lists nothing.");
        return boxes;
    }

    static (double[] Lo, double[] Hi) ReadBox(JsonElement item, string where)
    {
        var box = Items(item, "box", where).Select(v => v.ValueKind == JsonValueKind.Number ? v.GetDouble() : double.NaN).ToArray();
        if (box.Length != 6 || box.Any(double.IsNaN) || box[0] > box[3] || box[1] > box[4] || box[2] > box[5])
            throw new InvalidDataException($"{where}: box is [x0, y0, z0, x1, y1, z1], each low corner value at most the high one.");
        return (box[..3], box[3..]);
    }

    // A shader in a host, which says what else the resource needs.
    static ShaderResource ReadShader(JsonElement e, string at, string? folder, ISet<string> inputs)
    {
        Fields(e, at, "shader", "name", "dxbc", "mesh");
        var name = Text(e, "shader", at);
        var hosts = ShaderHosts.Current.Hosts;
        if (!hosts.TryGetValue(name, out var host)) throw new InvalidDataException($"{at}: shader is a host: {string.Join(", ", hosts.Keys)}.");
        var mesh = ReadMesh(e, at, ResourceTypes.Unit, folder, inputs);
        if (host.Mesh && mesh == null) throw new InvalidDataException($"{at}: the {name} host draws a mesh: give it one, as \"mesh\": {{\"obj\": \"models/shape.obj\"}}.");
        if (!host.Mesh && mesh != null) throw new InvalidDataException($"{at}: the {name} host draws inside its box and takes no mesh.");
        return new ShaderResource(at, name, Name(e, at), Dxbc(e, at, folder, inputs), mesh);
    }

    // A compiled shader in the mod folder, an input of the build.
    static string Dxbc(JsonElement e, string at, string? folder, ISet<string> inputs)
    {
        var dxbc = Text(e, "dxbc", at).Replace('\\', '/');
        if (Path.IsPathRooted(dxbc) || dxbc.Split('/').Any(part => part is "" or "." or "..") || !dxbc.EndsWith(".dxbc", StringComparison.OrdinalIgnoreCase))
            throw new InvalidDataException($"{at}: dxbc is a .dxbc file in the mod folder, such as \"shaders/rings.dxbc\".");
        if (folder != null && !File.Exists(Path.Combine(folder, dxbc))) throw new InvalidDataException($"{at}: {dxbc} is missing.");
        inputs.Add(dxbc);
        return dxbc;
    }

    static List<ShaderFile>? ReadShaders(JsonElement e, string at, ulong type, string? folder, ISet<string> inputs)
    {
        if (!e.TryGetProperty("shader", out var list)) return null;
        if (type != ResourceTypes.Material) throw new InvalidDataException($"{at}.shader: only a material has shaders.");
        if (list.ValueKind != JsonValueKind.Array) throw new InvalidDataException($"{at}.shader: a list of stages.");
        var shaders = new List<ShaderFile>();
        foreach (var stage in list.EnumerateArray())
        {
            Fields(stage, $"{at}.shader", "offset", "dxbc");
            shaders.Add(new(Offset(Text(stage, "offset", $"{at}.shader"), $"{at}.shader"), Dxbc(stage, $"{at}.shader", folder, inputs)));
        }
        return shaders;
    }

    static Dictionary<int, ulong> ReadExpect(JsonElement e, string at)
    {
        var expect = new Dictionary<int, ulong>();
        if (e.TryGetProperty("expect", out var pins))
            foreach (var pin in Object(pins, $"{at}.expect"))
                expect[Offset(pin.Name, $"{at}.expect")] = Id(pin.Value, $"{at}.expect");
        return expect;
    }

    static List<Replacement> ReadReplace(JsonElement e, string at)
    {
        var replace = new List<Replacement>();
        if (!e.TryGetProperty("replace", out var replacements)) return replace;
        if (replacements.ValueKind != JsonValueKind.Array) throw new InvalidDataException($"{at}: replace is a list.");
        foreach (var item in replacements.EnumerateArray())
        {
            Fields(item, $"{at}.replace", "from", "to", "at");
            List<int>? offsets = null;
            if (item.TryGetProperty("at", out var list))
                offsets = Items(item, "at", $"{at}.replace").Select(o => o.ValueKind == JsonValueKind.String ? Offset(o.GetString()!, $"{at}.replace")
                    : throw new InvalidDataException($"{at}.replace: at lists offsets such as \"0x2E44\".")).ToList();
            replace.Add(new(Id(Property(item, "from", $"{at}.replace"), $"{at}.replace"), Id(Property(item, "to", $"{at}.replace"), $"{at}.replace"), offsets));
        }
        return replace;
    }

    static double Brightness(JsonElement e, string at) =>
        !e.TryGetProperty("brightness", out var by) ? 1 : by.ValueKind == JsonValueKind.Number && by.GetDouble() is > 0 and <= 100 ? by.GetDouble()
            : throw new InvalidDataException($"{at}: brightness is a factor above 0 and at most 100.");

    static int? CurveKeys(JsonElement e, string at) =>
        !e.TryGetProperty("keys", out var k) ? null : k.ValueKind == JsonValueKind.Number && k.TryGetInt32(out var n) && n > 0 ? n
            : throw new InvalidDataException($"{at}: keys is a positive count.");

    static CurveEdit? ReadCurves(JsonElement e, string at)
    {
        if (!e.TryGetProperty("curves", out var curveSpec)) return null;
        Fields(curveSpec, $"{at}.curves", "preset", "colour", "keys", "match", "brightness");
        var preset = curveSpec.TryGetProperty("preset", out _) ? Text(curveSpec, "preset", $"{at}.curves") : null;
        var colour = curveSpec.TryGetProperty("colour", out var c) ? Colour(c, $"{at}.curves") : null;
        var brightness = Brightness(curveSpec, $"{at}.curves");
        if (preset != null ? colour != null : colour == null && brightness == 1) throw new InvalidDataException($"{at}.curves: give a preset or a colour, a brightness, or both.");
        if (preset != null && preset != WarmToBlue) throw new InvalidDataException($"{at}.curves: the preset is \"{WarmToBlue}\".");
        if (colour != null && colour.Max() <= 0) throw new InvalidDataException($"{at}.curves: the colour cannot be black.");
        var keys = CurveKeys(curveSpec, $"{at}.curves");
        var match = curveSpec.TryGetProperty("match", out _) ? Text(curveSpec, "match", $"{at}.curves") : preset == null && colour == null ? "any" : "warm";
        if (match is not ("warm" or "any")) throw new InvalidDataException($"{at}.curves: match is \"warm\" or \"any\".");
        return new(preset, colour, keys, match == "any", brightness);
    }

    // {slot: texture}: a slot by name (base_data) or 0x<8 hex digits>, a texture by resource name or 0x id.
    static Dictionary<uint, ulong>? ReadTextures(JsonElement e, string at)
    {
        if (!e.TryGetProperty("textures", out var spec)) return null;
        var textures = new Dictionary<uint, ulong>();
        foreach (var item in Object(spec, $"{at}.textures"))
            textures[Hash32().IsMatch(item.Name) ? uint.Parse(item.Name[2..], NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture)
                : item.Name.Length > 0 ? EngineHash.Id32(item.Name) : throw new InvalidDataException($"{at}.textures: a slot is 0x<8 hex digits> or a name.")]
                = Id(item.Value, $"{at}.textures.{item.Name}");
        return textures.Count > 0 ? textures : throw new InvalidDataException($"{at}: textures is empty.");
    }

    static Dictionary<uint, double[]>? ReadColours(JsonElement e, string at)
    {
        if (!e.TryGetProperty("colours", out var colourSpec)) return null;
        Dictionary<uint, double[]> colours = [];
        foreach (var item in Object(colourSpec, $"{at}.colours"))
            colours[Hash32().IsMatch(item.Name) ? uint.Parse(item.Name[2..], NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture)
                : item.Name.Length > 0 ? EngineHash.Id32(item.Name) : throw new InvalidDataException($"{at}.colours: a parameter is 0x<8 hex digits> or a name.")]
                = Colour(item.Value, $"{at}.colours");
        if (colours.Count == 0) throw new InvalidDataException($"{at}: colours is empty.");
        return colours;
    }

    static ResourceEdits.LutRecolour? ReadLut(JsonElement e, string at)
    {
        if (!e.TryGetProperty("lut", out var lutSpec)) return null;
        Fields(lutSpec, $"{at}.lut", "zonesFrom", "tint", "columns", "rows");
        int? zonesFrom = lutSpec.TryGetProperty("zonesFrom", out var z) ? (z.ValueKind == JsonValueKind.Number && z.TryGetInt32(out var row) && row >= 0 ? row : throw new InvalidDataException($"{at}.lut: zonesFrom is a row number.")) : null;
        var layers = new Dictionary<(int Row, int Column), string>();
        var columns = lutSpec.TryGetProperty("columns", out var cs) ? Cells(cs, $"{at}.lut.columns", -1, layers) : [];
        var rows = new Dictionary<int, IReadOnlyDictionary<int, double[]>>();
        if (lutSpec.TryGetProperty("rows", out var rs))
            foreach (var item in Object(rs, $"{at}.lut.rows"))
            {
                var y = Index(item.Name, $"{at}.lut.rows");
                rows[y] = Cells(item.Value, $"{at}.lut.rows", y, layers);
            }
        var tint = lutSpec.TryGetProperty("tint", out var ts) ? Object(ts, $"{at}.lut.tint").ToDictionary(t => Index(t.Name, $"{at}.lut.tint"), t => Colour(t.Value, $"{at}.lut.tint")) : null;
        return new(zonesFrom, columns, rows, layers.Count > 0 ? layers : null) { Tint = tint };
    }

    static MeshFile? ReadMesh(JsonElement e, string at, ulong type, string? folder, ISet<string> inputs)
    {
        if (!e.TryGetProperty("mesh", out var meshSpec)) return null;
        if (type != ResourceTypes.Unit) throw new InvalidDataException($"{at}: mesh is for a unit copy.");
        Fields(meshSpec, $"{at}.mesh", "obj", "scale", "yUp", "unitSpace", "parts", "cullMargin", "detailUv");
        var obj = MeshObj(meshSpec, $"{at}.mesh", folder);
        var scale = meshSpec.TryGetProperty("scale", out var sc) ? (sc.ValueKind == JsonValueKind.Number && sc.GetDouble() is > 0 and < 1000 and var v ? v : throw new InvalidDataException($"{at}.mesh: scale is a positive number.")) : 1.0;
        var yUp = !meshSpec.TryGetProperty("yUp", out var up) || (up.ValueKind is JsonValueKind.True or JsonValueKind.False ? up.GetBoolean() : throw new InvalidDataException($"{at}.mesh: yUp is true or false."));
        var unitSpace = meshSpec.TryGetProperty("unitSpace", out var us) && (us.ValueKind is JsonValueKind.True or JsonValueKind.False ? us.GetBoolean() : throw new InvalidDataException($"{at}.mesh: unitSpace is true or false."));
        var parts = meshSpec.TryGetProperty("parts", out var pa) && (pa.ValueKind is JsonValueKind.True or JsonValueKind.False ? pa.GetBoolean() : throw new InvalidDataException($"{at}.mesh: parts is true or false."));
        inputs.Add(obj);
        var margin = CullMargin(meshSpec, $"{at}.mesh");
        if (margin > 0 && !parts) throw new InvalidDataException($"{at}.mesh: cullMargin is for a mesh in parts.");
        return new(obj, scale, yUp, unitSpace, parts, margin, DetailUv(meshSpec, $"{at}.mesh"));
    }

    static double DetailUv(JsonElement meshSpec, string at)
    {
        if (!meshSpec.TryGetProperty("detailUv", out var units)) return 0;
        return units.ValueKind == JsonValueKind.Number && units.GetDouble() is >= 0.01 and <= 16 and var v ? v
            : throw new InvalidDataException($"{at}: detailUv is the second UV set's units a metre (0.01 to 16).");
    }

    static string MeshObj(JsonElement meshSpec, string at, string? folder)
    {
        var obj = Text(meshSpec, "obj", $"{at}").Replace('\\', '/');
        if (Path.IsPathRooted(obj) || obj.Split('/').Any(part => part is "" or "." or "..") || !obj.EndsWith(".obj", StringComparison.OrdinalIgnoreCase))
            throw new InvalidDataException($"{at}: obj is an .obj file in the mod folder, such as \"models/cube.obj\".");
        if (folder != null && !File.Exists(Path.Combine(folder, obj))) throw new InvalidDataException($"{at}: {obj} is missing.");
        return obj;
    }

    // "physics": {"file": "physics/quad.physics"} (a whole physics resource made from the copy's base) or
    // {"bytes": [{"at", "expect", "set"}]} (edits on the copy of the base's physics). Only on a unit copy.
    static PhysicsSpec? ReadPhysics(JsonElement e, string at, ulong type, string? folder, ISet<string> inputs)
    {
        if (!e.TryGetProperty("physics", out var spec)) return null;
        if (type != ResourceTypes.Unit) throw new InvalidDataException($"{at}: physics is for a unit copy.");
        if (spec.ValueKind != JsonValueKind.Object) throw new InvalidDataException($"{at}.physics: an object with file or bytes.");
        return PhysicsObject(spec, $"{at}.physics", folder, inputs);
    }

    // A physics object's file or bytes (a model's names the unit they are made from in "from" too).
    static PhysicsSpec PhysicsObject(JsonElement spec, string at, string? folder, ISet<string> inputs, params string[] more)
    {
        Fields(spec, at, ["file", "bytes", .. more]);
        var hasFile = spec.TryGetProperty("file", out _);
        var hasBytes = spec.TryGetProperty("bytes", out _);
        if (hasFile == hasBytes) throw new InvalidDataException($"{at}: give file or bytes, not both.");
        if (hasBytes) return new(null, ReadBytes(spec, at));
        var file = Text(spec, "file", at).Replace('\\', '/');
        if (Path.IsPathRooted(file) || file.Split('/').Any(part => part is "" or "." or ".."))
            throw new InvalidDataException($"{at}: file is a file in the mod folder, such as \"physics/quad.physics\".");
        if (folder != null && !File.Exists(Path.Combine(folder, file))) throw new InvalidDataException($"{at}: {file} is missing.");
        inputs.Add(file);
        return new(file, []);
    }

    // "joints": {"attach_driver": [x, y, z], "#cf12eb4f": [x, y, z], "l_rear_rotation": {"at": [x, y, z], "parent": "boss"}}:
    // rest positions in the unit's own space (metres), and for a joint given as an object, optionally a new parent and a
    // turn ("rot", degrees); with a turn alone it stays where it is.
    static (Dictionary<string, double[]>, Dictionary<string, string>, HashSet<string>, Dictionary<string, double[]>)? ReadJoints(JsonElement e, string at, ulong type)
    {
        if (!e.TryGetProperty("joints", out var spec)) return null;
        if (type != ResourceTypes.Unit) throw new InvalidDataException($"{at}: joints is for a unit copy.");
        var joints = new Dictionary<string, double[]>();
        var parents = new Dictionary<string, string>();
        var clips = new HashSet<string>();
        var turns = new Dictionary<string, double[]>();
        foreach (var joint in Object(spec, $"{at}.joints"))
        {
            var where = $"{at}.joints.{joint.Name}";
            if (joint.Name.Length is 0 or > 100) throw new InvalidDataException($"{where}: a joint's name, or # and its 8-digit hash.");
            var (xyz, parent, follow, turn) = ReadJoint(joint.Value, where);
            if (xyz != null) joints[joint.Name] = xyz;
            if (turn != null) turns[joint.Name] = turn;
            if (parent != null) parents[joint.Name] = parent;
            if (follow) clips.Add(joint.Name);
        }
        if (joints.Count + turns.Count == 0) throw new InvalidDataException($"{at}.joints names no joint.");
        return (joints, parents, clips, turns);
    }

    // One joint: [x, y, z], or {"at": [x, y, z], "parent": "<joint>", "clips": true} or {"rot": [x, y, z]}, or both.
    static (double[]? At, string? Parent, bool Clips, double[]? Turn) ReadJoint(JsonElement v, string where)
    {
        if (v.ValueKind != JsonValueKind.Object) return (Position(v, where), null, false, null);
        Fields(v, where, "at", "parent", "clips", "rot");
        var follow = false;
        if (v.TryGetProperty("clips", out var clips))
            follow = clips.ValueKind switch { JsonValueKind.True => true, JsonValueKind.False => false, _ => throw new InvalidDataException($"{where}.clips: true or false.") };
        string? name = null;
        if (v.TryGetProperty("parent", out var parent))
        {
            name = parent.ValueKind == JsonValueKind.String ? parent.GetString() : null;
            if (name is not { Length: > 0 and <= 100 }) throw new InvalidDataException($"{where}.parent: a joint's name, or # and its 8-digit hash.");
        }
        var turn = v.TryGetProperty("rot", out var rot) ? Turn(rot, where) : null;
        if (follow && turn != null) throw new InvalidDataException($"{where}: the base's clips follow a move (clips), not a turn (rot).");
        if (v.TryGetProperty("at", out var position)) return (Position(position, where), name, follow, turn);
        return turn != null && name == null && !follow ? (null, null, false, turn) : throw new InvalidDataException($"{where}: at [x, y, z] is required, or rot alone.");
    }

    static double[] Turn(JsonElement v, string where)
    {
        var degrees = v.ValueKind == JsonValueKind.Array ? v.EnumerateArray().Select(x => x.ValueKind == JsonValueKind.Number ? x.GetDouble() : double.NaN).ToArray() : [];
        return degrees.Length == 3 && degrees.All(x => Math.Abs(x) <= 360) ? degrees
            : throw new InvalidDataException($"{where}: rot is [x, y, z] in degrees about the unit's axes, each within 360.");
    }

    static double[] Position(JsonElement v, string where)
    {
        if (v.ValueKind != JsonValueKind.Array || v.GetArrayLength() != 3 || v.EnumerateArray().Any(x => x.ValueKind != JsonValueKind.Number))
            throw new InvalidDataException($"{where}: a position [x, y, z] in metres.");
        var xyz = v.EnumerateArray().Select(x => x.GetDouble()).ToArray();
        if (xyz.Any(x => !double.IsFinite(x) || Math.Abs(x) > 100)) throw new InvalidDataException($"{where}: each coordinate is within 100 m of the unit's origin.");
        return xyz;
    }

    // "source": "game" (the default), "steam", or {"build": "<depot>:<manifest>"} / {"build": "yyyy-MM-dd"} (the build of
    // that day, from the depot history HellForge ships): from Steam's install, or the past build it names.
    static (bool Steam, string? Build) Source(JsonElement e, string at)
    {
        if (!e.TryGetProperty("source", out var source)) return (false, null);
        if (source.ValueKind == JsonValueKind.Object)
        {
            Fields(source, $"{at}.source", "build");
            return (false, PastBuild(Text(source, "build", $"{at}.source"), $"{at}.source"));
        }
        return Text(e, "source", at) switch
        {
            "game" => (false, null),
            "steam" => (true, null),
            _ => throw new InvalidDataException($"{at}: source is \"game\" (the game copy, the default), \"steam\" (the game as Steam has it installed) or {{\"build\": ...}} (a past build)."),
        };
    }

    // A past build by its data manifest ("553853:<manifest>") or by day ("2024-03-01": the manifest Steam published last on
    // or before that day, UTC), as its label.
    static string PastBuild(string text, string at)
    {
        var history = AssetMigration.DepotHistory.Embedded(AssetMigration.GameBuilds.DataDepot);
        if (DateTime.TryParseExact(text, "yyyy-MM-dd", CultureInfo.InvariantCulture, DateTimeStyles.AssumeUniversal | DateTimeStyles.AdjustToUniversal, out var day))
            return history.Where(h => h.Time < day.AddDays(1) && h.Branch == null).MaxBy(h => h.Time) is { } h
                ? AssetMigration.GameBuilds.Label(AssetMigration.GameBuilds.DataDepot, h.Manifest.ToString())
                : throw new InvalidDataException($"{at}: no build of the game is older than {text}.");
        var parts = text.Split(':');
        if (parts.Length == 2 && parts[0] == AssetMigration.GameBuilds.DataDepot.ToString() && ulong.TryParse(parts[1], NumberStyles.None, CultureInfo.InvariantCulture, out var manifest) &&
            history.Any(h => h.Manifest == manifest))
            return text;
        throw new InvalidDataException($"{at}: build is a day (\"2024-03-01\") or a data manifest of the game (\"553853:<manifest>\", as an asset report names it).");
    }

    static Dictionary<int, double[]> Cells(JsonElement e, string at, int row, Dictionary<(int Row, int Column), string> layers) =>
        Object(e, at).ToDictionary(item => Index(item.Name, at), item => LutCell(item.Value, at, (row, Index(item.Name, at)), layers));

    // A lookup texture's cell: a colour, or [r, g, b, a] to set all four of its 16-bit floats. The fourth value and
    // negative ones are data the shader reads (such as column 21's camouflage layer, or -1 for none), so any value a
    // half float holds is taken. A fourth value that is text names a layer (LayerStack), whose number is set at build.
    static double[] LutCell(JsonElement e, string at, (int Row, int Column) cell, Dictionary<(int Row, int Column), string> layers)
    {
        if (e.ValueKind == JsonValueKind.String) return Colour(e, at);
        var items = e.ValueKind == JsonValueKind.Array ? e.EnumerateArray().ToList() : [];
        if (items.Count == 4 && items[3].ValueKind == JsonValueKind.String)
        {
            var name = items[3].GetString()!.Replace('\\', '/');
            if (!name.EndsWith(".png", StringComparison.OrdinalIgnoreCase) || !InModFolder(name[(name.IndexOf(':', StringComparison.Ordinal) + 1)..]))
                throw new InvalidDataException($"{at}: a layer is named by its .png, as a layers edit lists it (\"<mod id>:<png>\" for another mod's).");
            layers[cell] = name;
            items[3] = JsonDocument.Parse("0").RootElement;
        }
        if (items.Count is not (3 or 4) || !items.All(v => v.ValueKind == JsonValueKind.Number))
            throw new InvalidDataException($"{at}: a cell is [r, g, b], [r, g, b, a], [r, g, b, \"<layer>.png\"] or \"#RRGGBB\".");
        var values = items.Select(v => v.GetDouble()).ToArray();
        return values.All(v => double.IsFinite(v) && Math.Abs(v) <= 65504) ? values
            : throw new InvalidDataException($"{at}: a cell's values are numbers from -65504 to 65504.");
    }

    static int Index(string text, string at) =>
        int.TryParse(text, NumberStyles.None, CultureInfo.InvariantCulture, out var index) && index < 256 ? index
            : throw new InvalidDataException($"{at}: {text} is not a row or column number.");

    // A resource or reference: 0x<hash> or its name.
    static ulong Id(JsonElement e, string at) => Id(e.ValueKind == JsonValueKind.String ? e.GetString()! : "", at);

    static ulong Id(string text, string at)
    {
        if (Hash64().IsMatch(text)) return ulong.Parse(text[2..], NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture);
        if (text.Length == 0 || text.StartsWith("0x", StringComparison.OrdinalIgnoreCase))
            throw new InvalidDataException($"{at}: a resource is 0x<up to 16 hex digits> or its name.");
        return EngineHash.Murmur64A(Encoding.UTF8.GetBytes(text));
    }

    // An edit in place: shader stages, each pinned by the game container's digest, and bytes outside the stages, each
    // pinned by the game's own bytes there, so another game build or a wrong offset is refused before anything is written.
    static EditResource ReadEdit(JsonElement e, string at, string? folder, ISet<string> inputs)
    {
        Fields(e, at, "type", "edit", "gpu", "stages", "bytes", "layers", "replace", "slots", "insert", "rig", "erase", "tiles", "source");
        string[][] kinds = [["layers", "replace"], ["slots"], ["insert"], ["rig", "erase", "tiles"]];
        if (kinds.Count(k => k.Any(f => e.TryGetProperty(f, out _))) > 1)
            throw new InvalidDataException($"{at}: layers with replace, slots, insert, and rig with erase and tiles are each an edit of their own.");
        var mod = EditSource(e, at);
        if (kinds[0].Any(f => e.TryGetProperty(f, out _))) return ReadLayers(e, at, folder, inputs) with { Mod = mod };
        if (e.TryGetProperty("slots", out _)) return ReadSlots(e, at) with { Mod = mod };
        if (e.TryGetProperty("insert", out var insertSpec)) return ReadXaml(e, insertSpec, at) with { Mod = mod };
        if (kinds[3].Any(f => e.TryGetProperty(f, out _))) return ReadRig(e, at) with { Mod = mod };
        var stages = e.TryGetProperty("stages", out _) ? ReadStages(e, at) : [];
        var bytes = e.TryGetProperty("bytes", out _) ? ReadBytes(e, at) : [];
        if (stages.Count == 0 && bytes.Count == 0) throw new InvalidDataException($"{at}: an edit needs stages or bytes.");
        return new EditResource(at, Type(e, at), Id(Property(e, "edit", at), at), stages, bytes, e.TryGetProperty("gpu", out var gpu) ? ReadGpuPin(gpu, $"{at}.gpu") : null) { Mod = mod };
    }

    // An edit's "source": {"mod": "<id>"}, another mod whose own patch files ship the resource; without it, the game's.
    static string? EditSource(JsonElement e, string at)
    {
        if (!e.TryGetProperty("source", out var source)) return null;
        if (source.ValueKind != JsonValueKind.Object) throw new InvalidDataException($"{at}: an edit's source is {{\"mod\": \"<mod id>\"}}, another mod that ships the resource.");
        Fields(source, $"{at}.source", "mod");
        var id = Text(source, "mod", $"{at}.source");
        return ModCatalog.IsModId(id) ? id : throw new InvalidDataException($"{at}.source: mod is a mod's id, such as \"author.mod-name\".");
    }

    // "layers": PNGs in the mod folder added after a game array texture's own layers, and "replace":
    // {"<layer>": "<png>"}, layers of its own replaced, 0 in a texture that is no array (TextureImage.EditLayers).
    static EditResource ReadLayers(JsonElement e, string at, string? folder, ISet<string> inputs)
    {
        if (e.TryGetProperty("stages", out _) || e.TryGetProperty("bytes", out _) || e.TryGetProperty("gpu", out _))
            throw new InvalidDataException($"{at}: layers and replace are an edit of their own, without stages, bytes or gpu.");
        if (Type(e, at) != ResourceTypes.Texture) throw new InvalidDataException($"{at}: layers and replace are for a texture edit.");
        string Png(JsonElement p, string where)
        {
            var png = p.ValueKind == JsonValueKind.String ? p.GetString()!.Replace('\\', '/') : "";
            if (!InModFolder(png) || !png.EndsWith(".png", StringComparison.OrdinalIgnoreCase)) throw new InvalidDataException($"{where} names .png files in the mod folder, one per layer.");
            if (folder != null && !File.Exists(Path.Combine(folder, png))) throw new InvalidDataException($"{at}: {png} is missing.");
            inputs.Add(png);
            return png;
        }
        var pngs = e.TryGetProperty("layers", out _) ? Items(e, "layers", at).Select(p => Png(p, $"{at}.layers")).ToList() : null;
        var replaced = e.TryGetProperty("replace", out var r) ? Object(r, $"{at}.replace").ToDictionary(p => Layer(p.Name, $"{at}.replace"), p => Png(p.Value, $"{at}.replace")) : null;
        if (pngs is { Count: 0 } || replaced is { Count: 0 }) throw new InvalidDataException($"{at}: layers and replace name at least one .png file.");
        return new EditResource(at, ResourceTypes.Texture, Id(Property(e, "edit", at), at), [], [], null, pngs) { Replaced = replaced };
    }

    static int Layer(string text, string at) =>
        int.TryParse(text, NumberStyles.None, CultureInfo.InvariantCulture, out var layer) && layer < 2048 ? layer
            : throw new InvalidDataException($"{at}: {text} is not a layer's number.");

    static EditResource ReadSlots(JsonElement e, string at)
    {
        if (e.TryGetProperty("stages", out _) || e.TryGetProperty("bytes", out _) || e.TryGetProperty("gpu", out _))
            throw new InvalidDataException($"{at}: slots is an edit of its own, without stages, bytes or gpu.");
        if (Type(e, at) != ResourceTypes.Unit) throw new InvalidDataException($"{at}: slots is for a unit.");
        return new EditResource(at, ResourceTypes.Unit, Id(Property(e, "edit", at), at), [], [], null, Slots: Slots(Property(e, "slots", at), at));
    }

    // "slots": {from: to}, each a material slot by name or 0x<8 hex digits>.
    static Dictionary<uint, uint> Slots(JsonElement slotSpec, string at)
    {
        var slots = new Dictionary<uint, uint>();
        foreach (var item in Object(slotSpec, $"{at}.slots"))
        {
            var to = item.Value.ValueKind == JsonValueKind.String ? item.Value.GetString()! : "";
            if (!slots.TryAdd(Slot(item.Name, $"{at}.slots"), Slot(to, $"{at}.slots.{item.Name}")))
                throw new InvalidDataException($"{at}.slots: {item.Name} is listed twice.");
        }
        if (slots.Count == 0) throw new InvalidDataException($"{at}: slots is empty.");
        if (slots.Values.Distinct().Count() != slots.Count) throw new InvalidDataException($"{at}: two slots take one id.");
        return slots;
    }

    // "insert": [{"after", "before" or "replace": "<text in the view>", "text": "<XAML>"}], applied in order.
    static EditResource ReadXaml(JsonElement e, JsonElement insertSpec, string at)
    {
        if (e.TryGetProperty("stages", out _) || e.TryGetProperty("bytes", out _) || e.TryGetProperty("gpu", out _))
            throw new InvalidDataException($"{at}: insert is an edit of its own, without stages, bytes or gpu.");
        if (Type(e, at) != ResourceTypes.Xaml) throw new InvalidDataException($"{at}: insert is for a xaml edit.");
        var inserts = new List<XamlInsert>();
        var items = insertSpec.ValueKind == JsonValueKind.Array ? insertSpec.EnumerateArray().ToList() : [];
        for (var i = 0; i < items.Count; i++)
        {
            var where = $"{at}.insert[{i}]";
            if (items[i].ValueKind != JsonValueKind.Object) throw new InvalidDataException($"{where}: an insert is {{\"after\", \"before\" or \"replace\": ..., \"text\": ...}}.");
            inserts.Add(ReadInsert(items[i], where));
        }
        if (inserts.Count == 0) throw new InvalidDataException($"{at}: insert is a list of {{\"after\": ..., \"text\": ...}}.");
        return new EditResource(at, ResourceTypes.Xaml, Id(Property(e, "edit", at), at), [], [], null, Xaml: inserts);
    }

    static XamlInsert ReadInsert(JsonElement item, string where)
    {
        Fields(item, where, "after", "before", "replace", "text");
        var places = Enum.GetValues<XamlPlace>().Where(p => item.TryGetProperty(p.ToString().ToLowerInvariant(), out _)).ToList();
        if (places.Count != 1) throw new InvalidDataException($"{where}: give one of after, before and replace.");
        var anchor = Text(item, places[0].ToString().ToLowerInvariant(), where);
        var text = Text(item, "text", where);
        if (anchor.Length == 0 || (text.Length == 0 && places[0] != XamlPlace.Replace)) throw new InvalidDataException($"{where}: the view's text and the new text are not empty.");
        return new(anchor, text, places[0]);
    }

    static uint Slot(string text, string at) =>
        Hash32().IsMatch(text) ? uint.Parse(text[2..], NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture)
            : text.Length > 0 && !text.StartsWith("0x", StringComparison.OrdinalIgnoreCase) ? EngineHash.Id32(text)
            : throw new InvalidDataException($"{at}: a slot is 0x<8 hex digits> or a name.");

    // "rig": [{ "joint", "in", "box": [x0, y0, z0, x1, y1, z1] }]: joints and spaces by name (0x<8 hex digits> or text), a
    // box in the space joint's frame. Its own edit: stages and bytes pin offsets, which a rig moves.
    static EditResource ReadRig(JsonElement e, string at)
    {
        if (e.TryGetProperty("stages", out _) || e.TryGetProperty("bytes", out _) || e.TryGetProperty("gpu", out _))
            throw new InvalidDataException($"{at}: rig, erase and tiles are an edit of their own, without stages, bytes or gpu.");
        if (Type(e, at) != ResourceTypes.Unit) throw new InvalidDataException($"{at}: rig, erase and tiles are for a unit.");
        return MeshEdits(e, at, Id(Property(e, "edit", at), at));
    }

    static EditResource MeshEdits(JsonElement e, string at, ulong id)
    {
        var entries = new List<UnitRig.Entry>();
        var i = 0;
        var erase = e.TryGetProperty("erase", out _) ? ReadBoxes(e, "erase", at, ResourceTypes.Unit) : null;
        var tiles = e.TryGetProperty("tiles", out _) ? ReadTiles(e, at) : null;
        var edit = new EditResource(at, ResourceTypes.Unit, id, [], [], null) { Erase = erase, Tiles = tiles };
        if (!e.TryGetProperty("rig", out _)) return edit;
        foreach (var item in Items(e, "rig", at))
        {
            var where = $"{at}.rig[{i++}]";
            Fields(item, where, "joint", "in", "box");
            var (lo, hi) = ReadBox(item, where);
            entries.Add(new(JointName(Text(item, "joint", where), $"{where}.joint"), JointName(Text(item, "in", where), $"{where}.in"), lo, hi));
        }
        if (entries.Count == 0) throw new InvalidDataException($"{at}: rig lists nothing.");
        return edit with { Rig = entries };
    }

    // "tiles": [{ "from", "to", "joints": [...] }]: visibility tiles 0 to 31, joints by name (UnitTiles); no joints moves
    // the whole tile.
    static List<UnitTiles.Entry> ReadTiles(JsonElement e, string at)
    {
        var tiles = new List<UnitTiles.Entry>();
        var i = 0;
        foreach (var item in Items(e, "tiles", at))
        {
            var where = $"{at}.tiles[{i++}]";
            Fields(item, where, "from", "to", "joints");
            int Tile(string field) => item.TryGetProperty(field, out var v) && v.ValueKind == JsonValueKind.Number && v.TryGetInt32(out var t) && t is >= 0 and <= 31
                ? t : throw new InvalidDataException($"{where}: {field} is a tile, 0 to 31.");
            var joints = !item.TryGetProperty("joints", out _) ? []
                : Items(item, "joints", where).Select((j, q) => JointName(j.ValueKind == JsonValueKind.String ? j.GetString()! : "", $"{where}.joints[{q}]")).ToList();
            if (item.TryGetProperty("joints", out _) && joints.Count == 0) throw new InvalidDataException($"{where}: joints lists nothing.");
            tiles.Add(new(Tile("from"), Tile("to"), joints));
        }
        if (tiles.Count == 0) throw new InvalidDataException($"{at}: tiles lists nothing.");
        return tiles;
    }

    static uint JointName(string text, string at) =>
        Hash32().IsMatch(text) ? uint.Parse(text[2..], NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture)
            : text.Length > 0 && !text.StartsWith("0x", StringComparison.OrdinalIgnoreCase) ? UnitJoints.Hash(text)
            : throw new InvalidDataException($"{at}: a joint is its name, or 0x or # and its 8 hex digits.");

    // "gpu": { "size", "sha256" }: the whole GPU part as the spec was written for. Offsets that are right on one build can
    // land in a moved table on the next, where each expect alone may still match.
    static GpuPin ReadGpuPin(JsonElement e, string at)
    {
        Fields(e, at, "size", "sha256");
        int? size = e.TryGetProperty("size", out var s) ? (s.ValueKind == JsonValueKind.Number && s.TryGetInt32(out var n) && n > 0 ? n : throw new InvalidDataException($"{at}: size is the GPU part's length in bytes.")) : null;
        byte[]? sha = e.TryGetProperty("sha256", out _) ? HexBytes(Text(e, "sha256", at), $"{at}.sha256") : null;
        if (sha != null && sha.Length != 32) throw new InvalidDataException($"{at}: sha256 is the GPU part's SHA-256 (64 hex digits).");
        if (size == null && sha == null) throw new InvalidDataException($"{at}: pin size, sha256 or both.");
        return new(size, sha);
    }

    static List<StageEdit> ReadStages(JsonElement e, string at)
    {
        var stages = new List<StageEdit>();
        var s = 0;
        foreach (var stage in Items(e, "stages", at))
        {
            var where = $"{at}.stages[{s++}]";
            Fields(stage, where, "at", "digest", "set");
            var digest = HexBytes(Text(stage, "digest", where), $"{where}.digest");
            if (digest.Length != 16) throw new InvalidDataException($"{where}: digest is the game container's 16-byte digest (32 hex digits, bytes 4..19).");
            var set = Object(Property(stage, "set", where), $"{where}.set").Select(item => (Offset(item.Name, $"{where}.set"),
                HexBytes(item.Value.ValueKind == JsonValueKind.String ? item.Value.GetString()! : "", $"{where}.set"))).OrderBy(x => x.Item1).ToList();
            if (set.Count == 0) throw new InvalidDataException($"{where}: set changes nothing.");
            for (var i = 1; i < set.Count; i++)
                if (set[i - 1].Item1 + set[i - 1].Item2.Length > set[i].Item1) throw new InvalidDataException($"{where}: set writes 0x{set[i].Item1:X} twice.");
            stages.Add(new(Offset(Text(stage, "at", where), where), digest, set));
        }
        if (stages.Count == 0) throw new InvalidDataException($"{at}: stages lists nothing.");
        if (stages.Select(x => x.At).Distinct().Count() != stages.Count) throw new InvalidDataException($"{at}: a stage is listed twice.");
        return stages;
    }

    // "bytes": [{ "at", "expect", "set", "part" }], part "gpu" (the default) or "main": expect is what the game has there, set the same number of bytes in its place.
    static List<BytesEdit> ReadBytes(JsonElement e, string at)
    {
        var bytes = new List<BytesEdit>();
        var b = 0;
        foreach (var item in Items(e, "bytes", at))
        {
            var where = $"{at}.bytes[{b++}]";
            Fields(item, where, "at", "expect", "set", "part");
            var part = item.TryGetProperty("part", out _) ? Text(item, "part", where) : "gpu";
            if (part is not ("gpu" or "main")) throw new InvalidDataException($"{where}: part is \"gpu\" or \"main\".");
            var expect = HexBytes(Text(item, "expect", where), $"{where}.expect");
            var set = HexBytes(Text(item, "set", where), $"{where}.set");
            if (expect.Length != set.Length) throw new InvalidDataException($"{where}: expect has {expect.Length} bytes and set {set.Length}: they must be as long.");
            bytes.Add(new(Offset(Text(item, "at", where), where), expect, set, part == "main"));
        }
        if (bytes.Count == 0) throw new InvalidDataException($"{at}: bytes lists nothing.");
        var sorted = bytes.Select((x, i) => (x.At, x.Set.Length, x.Main, Index: i)).OrderBy(x => x.Main).ThenBy(x => x.At).ToList();
        for (var i = 1; i < sorted.Count; i++)
            if (sorted[i - 1].Main == sorted[i].Main && sorted[i - 1].At + sorted[i - 1].Length > sorted[i].At)
                throw new InvalidDataException($"{at}: bytes[{sorted[i - 1].Index}] and bytes[{sorted[i].Index}] both write 0x{sorted[i].At:X}.");
        return bytes;
    }

    static byte[] HexBytes(string text, string at) =>
        text.Length > 0 && text.Length % 2 == 0 && text.All(Uri.IsHexDigit) ? Convert.FromHexString(text)
            : throw new InvalidDataException($"{at}: {(text.Length > 40 ? text[..40] + "..." : text)} is not bytes as hex digits, such as \"0B000032\".");

    static ulong Type(JsonElement e, string at)
    {
        var text = Text(e, "type", at);
        return Hash64().IsMatch(text) ? ulong.Parse(text[2..], NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture)
            : text.Length is > 0 and <= 64 ? ResourceTypes.Hash(text) : throw new InvalidDataException($"{at}: type is a name such as \"material\" or 0x<hash>.");
    }

    // A mod's own resource name: a path, prefixed with the author and mod (you/your_mod/...).
    static string Name(JsonElement e, string at)
    {
        var name = Text(e, "name", at);
        return name.Length <= 200 && ResourceName().IsMatch(name) ? name
            : throw new InvalidDataException($"{at}: name is the mod's own resource path, such as \"you/your_mod/rifle\".");
    }

    // An RGB colour: [r, g, b] (as the game stores it) or "#RRGGBB" (0..1).
    static double[] Colour(JsonElement e, string at)
    {
        if (e.ValueKind == JsonValueKind.String && HexColour().IsMatch(e.GetString()!))
            return [.. Enumerable.Range(0, 3).Select(c => int.Parse(e.GetString()!.AsSpan(1 + 2 * c, 2), NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture) / 255.0)];
        if (e.ValueKind == JsonValueKind.Array && e.GetArrayLength() == 3 && e.EnumerateArray().All(v => v.ValueKind == JsonValueKind.Number))
        {
            var rgb = e.EnumerateArray().Select(v => v.GetDouble()).ToArray();
            if (rgb.All(v => double.IsFinite(v) && v is >= 0 and <= 1024)) return rgb;
        }
        throw new InvalidDataException($"{at}: a colour is [r, g, b] or \"#RRGGBB\".");
    }

    static int Offset(string text, string at) =>
        text.StartsWith("0x", StringComparison.Ordinal) && int.TryParse(text.AsSpan(2), NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture, out var offset) && offset >= 0
            ? offset : throw new InvalidDataException($"{at}: {text} is not an offset such as \"0x2E44\".");

    static void Fields(JsonElement e, string at, params string[] allowed)
    {
        if (e.ValueKind != JsonValueKind.Object) throw new InvalidDataException($"{at}: expected an object.");
        foreach (var property in e.EnumerateObject())
            if (!allowed.Contains(property.Name)) throw new InvalidDataException($"{(at.Length > 0 ? at + ": " : "")}unknown field {property.Name}.");
    }

    static JsonElement Property(JsonElement e, string name, string at) =>
        e.TryGetProperty(name, out var value) ? value : throw new InvalidDataException($"{at}: {name} is required.");

    static string Text(JsonElement e, string name, string at) =>
        Property(e, name, at) is { ValueKind: JsonValueKind.String } value ? value.GetString()! : throw new InvalidDataException($"{at}: {name} must be text.");

    static IEnumerable<JsonElement> Items(JsonElement e, string name, string at) =>
        Property(e, name, at) is { ValueKind: JsonValueKind.Array } value ? value.EnumerateArray() : throw new InvalidDataException($"{(at.Length > 0 ? at + ": " : "")}{name} must be a list.");

    static IEnumerable<JsonProperty> Object(JsonElement e, string at) =>
        e.ValueKind == JsonValueKind.Object ? e.EnumerateObject() : throw new InvalidDataException($"{at}: expected an object.");
}
