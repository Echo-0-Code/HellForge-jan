using System.Text.Json;

namespace HellForge.Core;

// Where the game keeps entity component records, for the supported build (entity-profile.json, exported from
// HD2Runtime's reviewed schema by scripts/ExportEntityProfile.py).
public sealed record ComponentSchema(long Offset, string Header, int Index, int Indices, int Records, int RecordOffset, int Stride, uint Type);
public sealed record EntityProfile(string ExeSha256, string GameDllSha256, long EntityRegionSize, string MapHeader, int MapRows,
    IReadOnlyDictionary<string, ComponentSchema> Components)
{
    static readonly Lazy<EntityProfile> current = new(() =>
    {
        using var stream = typeof(EntityProfile).Assembly.GetManifestResourceStream("HellForge.Core.entity-profile.json")
            ?? throw new InvalidDataException("The entity profile is not embedded.");
        return JsonSerializer.Deserialize(stream, CoreJson.Default.EntityProfile)
            ?? throw new InvalidDataException("The entity profile is empty.");
    });
    public static EntityProfile Current => current.Value;
}
