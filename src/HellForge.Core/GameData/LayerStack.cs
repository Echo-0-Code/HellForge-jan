using System.Security.Cryptography;
using System.Text;

namespace HellForge.Core.GameData;

// The layers every mod of a session adds to game array textures (a texture edit with "layers"), stacked in load order.
// Each mod's copy of such a texture holds the whole stack, so whichever mod's copy the game loads, every mod's shapes
// are there at the same numbers. A paint names a layer instead of a number ("<png>" for its own mod's, "<mod id>:<png>"
// for another's) and is built with the number the layer has on this machine: players' load orders may differ.
public sealed class LayerStack
{
    public sealed record Layer(string Mod, string Folder, string Png);

    // One of a mod's edits of a game resource: several mods' stand in each of their copies of it, in load order.
    public sealed record Edit(string Mod, string Folder, EditResource Resource);

    readonly Dictionary<ulong, List<Layer>> byTexture;
    readonly Dictionary<ResourceKey, List<Edit>> edits;

    LayerStack(Dictionary<ulong, List<Layer>> layers, Dictionary<ResourceKey, List<Edit>> edits, string self) => (byTexture, this.edits, Self) = (layers, edits, self);

    // The mod whose spec is built: its own layers are named without its id.
    public string Self { get; }

    public LayerStack Seen(string self) => new(byTexture, edits, self);

    // The stack of mods in load order: each mod's layers for a game texture once, in the order its spec lists them (an
    // edit of another mod's copy keeps its own layers).
    public static LayerStack Of(IEnumerable<(string Mod, string Folder, DataSpec Spec)> mods)
    {
        var stack = new LayerStack([], [], "");
        foreach (var (mod, folder, spec) in mods)
            foreach (var edit in GameEdits(spec))
            {
                if (!stack.edits.TryGetValue(new(edit.Type, edit.Id), out var list)) stack.edits[new(edit.Type, edit.Id)] = list = [];
                list.Add(new(mod, folder, edit));
                if (edit.Layers != null) stack.AddLayers(mod, folder, edit.Id, edit.Layers);
            }
        return stack;
    }

    void AddLayers(string mod, string folder, ulong texture, IReadOnlyList<string> pngs)
    {
        if (!byTexture.TryGetValue(texture, out var layers)) byTexture[texture] = layers = [];
        foreach (var png in pngs)
            if (!layers.Any(l => l.Mod == mod && l.Png == png)) layers.Add(new(mod, folder, png));
    }

    static IEnumerable<EditResource> GameEdits(DataSpec spec) => spec.Patches.Where(p => p.Mod == null).SelectMany(p => p.Resources).OfType<EditResource>();

    // The game resources a spec edits: its copies of them depend on the other mods' edits of the same ones.
    public static IReadOnlySet<ResourceKey> Edited(DataSpec spec) => GameEdits(spec).Select(e => new ResourceKey(e.Type, e.Id)).ToHashSet();

    // Every mod's edits of a game resource, in load order.
    public IReadOnlyList<Edit> EditsOf(ResourceKey key) => edits.TryGetValue(key, out var list) ? list : [];

    // For the data cache key: the other mods that edit a resource this spec edits, by their specs and input files.
    public string EditStamp(DataSpec spec)
    {
        var text = new StringBuilder();
        foreach (var key in Edited(spec).OrderBy(k => k.Type).ThenBy(k => k.Name).Where(k => EditsOf(k).Any(e => e.Mod != Self)))
            foreach (var mod in EditsOf(key).DistinctBy(e => e.Mod))
                text.Append("edits ").Append(key).Append(' ').Append(mod.Mod).Append(' ').Append(mod.Mod == Self ? "" : FolderStamp(mod)).Append('\n');
        return text.ToString();
    }

    // The mod's spec and the PNGs its edits replace layers with (added ones are in Stamp).
    static string FolderStamp(Edit edit) => string.Join(' ', (edit.Resource.Replaced?.Values ?? []).Prepend(DataSpecs.FileName).Distinct().Select(f => FileHash(Path.Combine(edit.Folder, f))));

    static string FileHash(string path)
    {
        using var stream = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
        return Convert.ToHexStringLower(SHA256.HashData(stream));
    }

    public static bool Adds(DataSpec spec) => spec.Patches.SelectMany(p => p.Resources).Any(r => r is EditResource { Layers: not null });

    // Whether a spec adds layers or names one, so its build depends on the other mods' layers.
    public static bool Uses(DataSpec spec) => spec.Patches.SelectMany(p => p.Resources)
        .Any(r => r is EditResource { Layers: not null } || r is CopyResource { Lut.Layers.Count: > 0 });

    public IReadOnlyList<Layer> For(ulong texture) => byTexture.TryGetValue(texture, out var layers) ? layers : [];

    // A layer name as Self's spec writes it: the texture it is added to and its place after the game's layers.
    public (ulong Texture, int Added) Find(string name)
    {
        var self = Self;
        var split = name.IndexOf(':', StringComparison.Ordinal);
        var (mod, png) = split > 0 ? (name[..split], name[(split + 1)..]) : (self, name);
        var found = byTexture.SelectMany(t => t.Value.Select((l, i) => (Texture: t.Key, Added: i, Layer: l))).Where(x => x.Layer.Mod == mod && x.Layer.Png == png).ToList();
        if (found.Count == 0) throw new InvalidDataException($"layer \"{name}\" is not added by {(mod.Length > 0 ? mod : "the mod")} in this session.");
        if (found.Select(f => f.Texture).Distinct().Count() > 1) throw new InvalidDataException($"layer \"{name}\" is added to more than one texture.");
        return (found[0].Texture, found[0].Added);
    }

    // For the data cache key: every stacked layer with its file's hash, so a change to any mod's layers rebuilds.
    public string Stamp()
    {
        var text = new StringBuilder();
        foreach (var (texture, layers) in byTexture.OrderBy(t => t.Key))
            foreach (var layer in layers)
                text.Append("layer ").Append(texture.ToString("x16", System.Globalization.CultureInfo.InvariantCulture)).Append(' ').Append(layer.Mod).Append(' ')
                    .Append(layer.Png).Append(' ').Append(FileHash(Path.Combine(layer.Folder, layer.Png))).Append('\n');
        return text.ToString();
    }
}
