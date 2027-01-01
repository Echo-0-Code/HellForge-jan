using System.Text.Json;
using System.Text.Json.Nodes;
using HellForge.Core;

namespace HellForge.LocalBackend;

// A code mod's spend or grant of the player's currency (SDK spend_currency, grant_currency; native/mod-loader/currency.c).
// The profile changes here first and the loader changes the game's own copy after, so the shown and saved balances stay
// equal. Only the currencies a mod's warbond may price in: never Super Credits, so no grant reaches paid content.
public static class CurrencySpend
{
    public const string Path = "/hellforge/spend", GrantPath = "/hellforge/grant";
    public const long MaxAmount = ModWarbonds.MaxCost;
    const int MaxText = 128;

    // The last answers by the loader's request name. A loader that got no answer asks again, and hears what was done the first time.
    const int MaxAnswers = 64;
    static readonly Dictionary<(ProfileStore, string), (int, JsonNode, string)> answers = [];
    static readonly Queue<(ProfileStore, string)> answered = [];

    static (int Status, JsonNode Reply, string Outcome) Once(ProfileStore? profile, JsonElement body, Func<(int, JsonNode, string)> handle)
    {
        if (profile == null || body.ValueKind != JsonValueKind.Object || !Text(body, "request")) return handle();
        var key = (profile, body.GetProperty("request").GetString()!);
        // held while the profile is saved, so a second ask waits for the first one's answer
        lock (answers)
        {
            if (!answers.TryGetValue(key, out var answer))
            {
                answers[key] = answer = handle();
                answered.Enqueue(key);
                if (answered.Count > MaxAnswers) answers.Remove(answered.Dequeue());
            }
            return (answer.Item1, answer.Item2.DeepClone(), answer.Item3);
        }
    }

    // POST {"mod", "currency" (a mixId), "amount", "reason", "request" (optional)}: {"result": "spent" or "too_little", "balance"}.
    public static (int Status, JsonNode Reply, string Outcome) Handle(ProfileStore? profile, JsonElement body) =>
        Once(profile, body, () => Take(profile, body));

    static (int Status, JsonNode Reply, string Outcome) Take(ProfileStore? profile, JsonElement body)
    {
        if (profile == null) return (409, Problem("HELLFORGE_NO_PROFILE"), "currency_spend_unavailable");
        if (Request(body) is not { } request) return (400, Problem("HELLFORGE_BAD_SPEND"), "currency_spend_refused");
        var result = "too_little";
        long balance = 0;
        profile.TryChange((_, inventory) =>
        {
            balance = ProfileStore.Held(inventory, request.Currency);
            if (balance < request.Amount) return false;
            balance += ProfileStore.AddItem(inventory, request.Currency, -request.Amount);
            result = "spent";
            return true;
        });
        return (200, new JsonObject { ["result"] = result, ["balance"] = balance }, "currency_" + result);
    }

    // POST the same body: {"result": "granted", "added" (less than asked at the item's cap), "balance"}.
    public static (int Status, JsonNode Reply, string Outcome) HandleGrant(ProfileStore? profile, JsonElement body) =>
        Once(profile, body, () => Grant(profile, body));

    static (int Status, JsonNode Reply, string Outcome) Grant(ProfileStore? profile, JsonElement body)
    {
        if (profile == null) return (409, Problem("HELLFORGE_NO_PROFILE"), "currency_grant_unavailable");
        if (Request(body) is not { } request) return (400, Problem("HELLFORGE_BAD_GRANT"), "currency_grant_refused");
        long added = 0, balance = 0;
        profile.TryChange((_, inventory) =>
        {
            added = ProfileStore.AddItem(inventory, request.Currency, request.Amount);
            balance = ProfileStore.Held(inventory, request.Currency);
            return true;
        });
        return (200, new JsonObject { ["result"] = "granted", ["added"] = added, ["balance"] = balance }, "currency_granted");
    }

    readonly record struct Spend(uint Currency, long Amount);

    // A well-formed request for a currency mods may spend, or null.
    static Spend? Request(JsonElement body)
    {
        if (body.ValueKind != JsonValueKind.Object ||
            !body.TryGetProperty("currency", out var currency) || !currency.TryGetUInt32(out var mixId) ||
            !body.TryGetProperty("amount", out var amount) || !amount.TryGetInt64(out var taken) ||
            !Text(body, "mod") || !Text(body, "reason"))
            return null;
        if (taken < 1 || taken > MaxAmount || !ModWarbonds.Currencies.Values.Contains(mixId)) return null;
        return new Spend(mixId, taken);
    }

    static bool Text(JsonElement body, string name) =>
        body.TryGetProperty(name, out var value) && value.ValueKind == JsonValueKind.String && value.GetString()!.Length is > 0 and <= MaxText;

    static JsonObject Problem(string code) => new() { ["errorCode"] = code };
}
