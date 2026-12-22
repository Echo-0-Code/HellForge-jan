using System.Text.Json;

namespace HellForge.Core;

// Prebuilt mod DLLs and the two HellForges: a DLL holds places in the loader's function table, and after LastSharedSdk
// the same place is another function in upstream's.
public static class ModFork
{
    public const int LastSharedSdk = 20;
    // what the manifest's "code" says ("fork") of a later DLL built with this HellForge's SDK
    public const string Name = "hellforge-jan";

    public static void Check(JsonElement code, string dll, int sdk)
    {
        if (sdk <= LastSharedSdk || (code.TryGetProperty("fork", out var fork) && fork.ValueKind == JsonValueKind.String && fork.GetString() == Name)) return;
        throw new InvalidDataException($"{dll} was built for SDK {sdk}. After SDK {LastSharedSdk} this HellForge's functions differ from upstream HellForge's, " +
            $"so it loads only the mod's sources, or a DLL built for it (\"fork\": \"{Name}\" in \"code\").");
    }
}
