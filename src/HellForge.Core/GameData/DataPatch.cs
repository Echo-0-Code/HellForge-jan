using System.Text.Json;

namespace HellForge.Core.GameData;

// A patch for game archives, or (Package) a package of the mod's own: a whole archive of its own id, loaded at session
// start or only when asked for (load_package, or a record that names it).
// With Mod, a patch of edits to resources another mod ships (ModPatches): written for each bundle that mod ships them in
// and staged right after that mod's own patches, so it stands for that mod's version whatever the load order.
public sealed record DataPatch(IReadOnlyList<string> Archives, IReadOnlyList<DataResource> Resources, ModDataPackage? Package = null)
{
    public string? Mod { get; init; }
    // What the data cache knows a package by; null for a patch it builds every time.
    public PatchSource? Source { get; init; }
}
public sealed record ModDataPackage(string Name, ulong Id, bool Session);

// What a package is built from: its part of the spec as written, and the mod files that part names.
public sealed record PatchSource(string Text, IReadOnlyList<string> Inputs)
{
    // Null for a patch whose bytes hang on more than these.
    internal static PatchSource? Of(JsonElement patch, ModDataPackage? package, IReadOnlyList<DataResource> resources, IEnumerable<string> inputs) =>
        package != null && resources.All(StandsAlone) ? new(patch.GetRawText(), [.. inputs]) : null;

    // Not an edit (other mods' edits join it), a stacked layer's number, a resource from Steam or a past build, or a shader
    // (its host is HellForge's).
    static bool StandsAlone(DataResource resource) => resource is not (EditResource or ShaderResource or CopyResource { Lut.Layers.Count: > 0 }) &&
        resource is { Steam: false, Build: null, Mod: null };
}
