using System.Globalization;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace HellForge.LocalBackend;

// Co-op reward delivery: each guest gets what the mission paid by the host's report and reward rules, which a guest's
// backend never sees.
public sealed class MissionRewardRelay
{
    // What a mission is worth to each player: its experience (a weapon's too), the operation's bonus, and the amounts of
    // MissionService.CompletionItems in their order.
    internal sealed record Payout(long Xp, long OperationXp, long[] Items)
    {
        internal bool Valid => Items is { } items && items.Length == MissionService.CompletionItems.Length &&
            items.Append(Xp).Append(OperationXp).All(n => n is >= 0 and <= uint.MaxValue);

        // The most one mission pays a guest, whatever its host sends: 20 times the highest mission's experience, a full
        // wallet of requisition, medals or samples, and 1,000 Forge Credits. A host's own reward edits up to this still count.
        const long MostXp = 50_000;
        static long Most(uint item) => item switch
        {
            MissionService.RequisitionMixId => 50_000,
            MissionService.MedalsMixId => 250,
            Result.CommonId => 500,
            Result.RareId => 250,
            Result.SuperId => 100,
            _ => 1_000
        };
        internal Payout Limited() => new(Math.Min(Xp, MostXp), Math.Min(OperationXp, MostXp),
            [.. MissionService.CompletionItems.Zip(Items, (item, amount) => Math.Min(amount, Most(item.Id)))]);

        // The flat schedule, for a delivery without a payout of its own.
        internal static Payout Flat(Result result) => new(MissionService.Rewards.Experience(result.Difficulty, result.Success, result.Objectives), 0,
            [.. MissionService.CompletionItems.Select(item => !result.Success ? 0 : item.Id switch
            {
                MissionService.RequisitionMixId => MissionService.Rewards.Requisition(result.Difficulty),
                MissionService.MedalsMixId => MissionService.Rewards.Medals(result.Difficulty),
                _ => 0
            })]);
    }

    internal static MissionRewardOutbox.Delivery[] Priced(MissionRewardOutbox.Delivery[] deliveries, Payout payout) =>
        [.. deliveries.Select(d => d with { Result = d.Result with { Payout = payout } })];

    internal sealed record Result(string Mission, int Difficulty, bool Success, int Objectives, long Common, long Rare, long Super, uint[]? Packages = null,
        Payout? Payout = null)
    {
        internal const uint CommonId = 0xEDF6EAF5, RareId = 0xB1ED1C41, SuperId = 0xDAC0E9DB;
        // The most samples one delivery carries. A guest's backend refuses more, so a bigger haul is sent as this much.
        internal const int MostCommon = 500, MostRare = 250, MostSuper = 100;
        internal bool Valid => Guid.TryParseExact(Mission, "D", out var id) && id != Guid.Empty && id.ToString("D") == Mission &&
            Difficulty is >= 1 and <= 11 && Objectives is >= 0 and <= 20 &&
            (Payout == null || Payout.Valid) && Common is >= 0 and <= MostCommon && Rare is >= 0 and <= MostRare && Super is >= 0 and <= MostSuper &&
            (Packages == null || Packages.Length <= MissionService.MaxPackageUpdates && !Packages.Contains(0u) &&
                Packages.Distinct().Count() == Packages.Length);

        internal bool? Credit(ProfileStore store, ulong recipient, List<MasteryTrack> tracks, List<WeaponMastery.Earned> updates)
        {
            using var guard = MissionRewardOutbox.LockProfiles(store, out var profiles);
            if (profiles != null && MissionRewardOutbox.OtherReceipt(profiles, store.FilePath!, Mission, recipient) is { } known)
                return known ? false : null;
            var pay = Payout ?? MissionRewardRelay.Payout.Flat(this);
            var items = new Dictionary<uint, long> { [CommonId] = Common, [RareId] = Rare, [SuperId] = Super };
            foreach (var (item, amount) in MissionService.CompletionItems.Zip(pay.Items)) items[item.Id] = items.GetValueOrDefault(item.Id) + amount;
            return store.ApplyMissionRewards(pay.Xp + pay.OperationXp, items, Mission, (progress, inventory) =>
            {
                foreach (var track in tracks)
                    updates.Add(WeaponMastery.Earn(track, progress, inventory, pay.Xp, id => store.Grantable(id, inventory)));
                MissionRewardOutbox.Record(progress, Mission, recipient);
                DeferredMastery.Remember(progress, Mission, Packages ?? [], tracks, pay.Xp);
            });
        }
    }

    internal Action<string>? Started;
    internal Action<ProfileStore>? Recover;
    internal Func<string, ulong, ulong, bool>? Observed;
    internal Func<ulong, ProfileStore?>? Store;
    internal Func<ulong, ulong, bool>? Eligible;
    internal record Display(ulong Account, WeaponMastery.Earned Weapon);
    internal Func<MissionRewardOutbox.Delivery[], List<Display>>? Paid;
    internal Func<string, ulong, string?>? RecipientProfile;
    internal Func<ulong, Result, List<WeaponMastery.Earned>, bool?>? Credit;

    internal MissionRewardOutbox.Delivery[] Prepare(JsonElement body, ulong host, string? mission,
        int difficulty, bool success, int objectives, Dictionary<uint, long> grants)
    {
        if (host == 0 || Eligible == null || mission == null || body.ValueKind != JsonValueKind.Object ||
            !body.TryGetProperty("participants", out var players) || players.ValueKind != JsonValueKind.Array ||
            players.GetArrayLength() is < 2 or > 16) return [];
        var roster = new Dictionary<ulong, JsonElement>();
        foreach (var player in players.EnumerateArray())
            if (player.ValueKind != JsonValueKind.Object || !player.TryGetProperty("platformAccountId", out var account) ||
                account.ValueKind != JsonValueKind.String ||
                !ulong.TryParse(account.GetString(), NumberStyles.None, CultureInfo.InvariantCulture, out var id) ||
                id == 0 || !roster.TryAdd(id, player)) return [];
        var result = new Result(mission, difficulty, success, Math.Min(objectives, 20),
            Math.Min(grants.GetValueOrDefault(Result.CommonId), Result.MostCommon), Math.Min(grants.GetValueOrDefault(Result.RareId), Result.MostRare),
            Math.Min(grants.GetValueOrDefault(Result.SuperId), Result.MostSuper));
        if (!roster.ContainsKey(host) || !result.Valid) return [];
        var until = DateTime.UtcNow.AddDays(30);
        var deliveries = new List<MissionRewardOutbox.Delivery>();
        foreach (var (id, player) in roster)
        {
            if (id == host || (!Eligible(host, id) && Observed?.Invoke(mission, host, id) != true)) continue;
            var packages = MissionService.ReportedPackages(player).Distinct().Take(MissionService.MaxPackageUpdates).ToArray();
            var recipientProfileId = RecipientProfile?.Invoke(mission, id);
            if (!CoopProfileIdentity.ValidId(recipientProfileId)) recipientProfileId = null;
            deliveries.Add(new(host, id, result with { Packages = packages }, until, recipientProfileId));
        }
        return deliveries.ToArray();
    }
}
