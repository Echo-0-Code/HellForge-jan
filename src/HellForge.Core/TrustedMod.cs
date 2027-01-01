using System.Text.Json;
using System.Text.Json.Nodes;

namespace HellForge.Core;

// A mod the player trusted on mod sync's prompt: its id and content hash (ModSets.ContentHash: that exact content, no
// other version or bytes), its name and version as the host listed them, the player who hosted it (their name, then their
// SteamID64), when (UTC, ISO 8601), whether that host was not a Steam friend (Stranger, "stranger": true: trusted in a
// sandboxed session, and counted only in one), and whether it was trusted on a sandboxed game's own prompt (Sandboxed,
// "sandboxed": true): code in that game can send the prompt's answer as well as the player, so such a trust counts only
// where that code could already run, in a sandboxed session; the launcher's prompt, outside the sandbox, gives a whole
// one. In hellforge-mods.json's "trusted"; an entry that is malformed is left out.
public sealed record TrustedMod(string Id, string Hash, string Name, string Version, string From, string Since, bool Stranger = false, bool Sandboxed = false)
{
    // Counts only in a sandboxed session (ModSettings.State.Trusts).
    public bool SandboxOnly => Stranger || Sandboxed;

    public JsonObject ToJson()
    {
        var json = new JsonObject { ["id"] = Id, ["hash"] = Hash, ["name"] = Name, ["version"] = Version, ["from"] = From, ["since"] = Since };
        if (Stranger) json["stranger"] = true;
        if (Sandboxed) json["sandboxed"] = true;
        return json;
    }

    public static TrustedMod? Read(JsonElement e)
    {
        if (e.ValueKind != JsonValueKind.Object) return null;
        string Text(string name, int max) => e.TryGetProperty(name, out var v) && v.ValueKind == JsonValueKind.String && v.GetString()!.Length <= max &&
            !v.GetString()!.Any(char.IsControl) ? v.GetString()! : "";
        var mod = new TrustedMod(Text("id", 64), Text("hash", 64), Text("name", 80), Text("version", 32), Text("from", 120), Text("since", 40),
            e.TryGetProperty("stranger", out var stranger) && stranger.ValueKind == JsonValueKind.True,
            e.TryGetProperty("sandboxed", out var sandboxed) && sandboxed.ValueKind == JsonValueKind.True);
        return ModCatalog.IsModId(mod.Id) && ModSets.Hex(mod.Hash, 64) ? mod : null;
    }
}
