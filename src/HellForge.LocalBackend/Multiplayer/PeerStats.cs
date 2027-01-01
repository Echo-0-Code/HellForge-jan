using System.Globalization;
using HellForge.Core;

namespace HellForge.LocalBackend.Multiplayer;

// What a player may share of their stats (AssetShare's "rounds" and "deploys"). The mod loader writes each value as four
// raw bytes into the copies of a row it makes for that player, so an entry has to name a field the stats schema has, of
// that row or record, with a value that field can hold. Checked on both sides: what this machine sends, and what it is sent.
public static class PeerStats
{
    // Bounds for a field whose range was never reviewed: the value is brought into them, not refused.
    const float Largest = 1_000_000;
    const uint HighestArmor = 10, MostPellets = 128;

    // By table or component letter, row id or entity resource, and offset.
    static readonly Lazy<Dictionary<(char Table, ulong Row, int Offset), StatsField[]>> Known = new(() =>
        StatsSchema.Current.Targets.Values.SelectMany(c => c.Values).SelectMany(t => t.Fields.Values)
            .Select(f => (Key: Key(f), Field: f)).Where(f => f.Key != null)
            .GroupBy(f => f.Key!.Value, f => f.Field).ToDictionary(g => g.Key, g => g.Distinct().ToArray()));

    static (char, ulong, int)? Key(StatsField f) => f.Storage is not ("u32" or "i32" or "f32") ? null : f.Kind switch
    {
        "ProjectileSettings" when f.Record > 0 => ('P', (ulong)f.Record, f.Offset),
        "DamageInfo" when f.Record > 0 => ('D', (ulong)f.Record, f.Offset),
        "component" when AssetShare.DeployRecords.TryGetValue(f.Component, out var letter) =>
            (letter, ulong.Parse(f.Resource.AsSpan(2), NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture), f.Offset),
        _ => null,
    };

    // The value to use for a field, null when there is no such field or it cannot hold the value.
    public static uint? Value(char table, ulong row, int offset, uint bits)
    {
        if (!Known.Value.TryGetValue((table, row, offset), out var fields)) return null;
        foreach (var field in fields) // an address several pages show may have several ranges
            if (Fits(field, bits)) return bits;
        return fields.Where(f => f.Min == null && f.Max == null && f.Options.ValueKind != System.Text.Json.JsonValueKind.Array)
            .Select(f => Bounded(table, f, bits)).FirstOrDefault(v => v != null);
    }

    static double Number(StatsField field, uint bits) => field.Storage switch
    {
        "f32" => BitConverter.UInt32BitsToSingle(bits),
        "i32" => unchecked((int)bits),
        _ => bits,
    };

    static bool Fits(StatsField field, uint bits)
    {
        var number = Number(field, bits);
        if (!double.IsFinite(number)) return false;
        if (field.Options.ValueKind == System.Text.Json.JsonValueKind.Array) return field.Choices.Any(c => c.Value == number);
        return (field.Min != null || field.Max != null) && number >= (field.Min ?? -Largest) && number <= (field.Max ?? Largest);
    }

    static uint? Bounded(char table, StatsField field, uint bits)
    {
        if (field.Storage == "f32")
        {
            var number = BitConverter.UInt32BitsToSingle(bits);
            return float.IsFinite(number) ? BitConverter.SingleToUInt32Bits(Math.Clamp(number, -Largest, Largest)) : null;
        }
        if (field.Storage == "i32") return (uint)Math.Clamp(unchecked((int)bits), 0, (int)Largest);
        // armour is compared up to 10, so a higher number means the same as 10
        var most = table == 'H' || table == 'D' && field.Offset is >= 0x0C and <= 0x18 ? HighestArmor : table == 'P' && field.Offset == 0x1C ? MostPellets : (uint)Largest;
        return Math.Min(bits, most);
    }

    // A well-formed "rounds" or "deploys" list (with peers: "<peer hex>=<entries>", comma separated) without the entries
    // no field takes; refused: how many those were.
    public static string Filter(string list, bool peers, out int refused)
    {
        refused = 0;
        if (list == "-") return list;
        var kept = new List<string>();
        foreach (var group in peers ? list.Split(',') : [list])
        {
            var at = peers ? group.IndexOf('=') + 1 : 0;
            var entries = new List<string>();
            foreach (var entry in group[at..].Split(';'))
                if (Entry(entry) is { } fine) entries.Add(fine);
                else refused++;
            if (entries.Count > 0) kept.Add(group[..at] + string.Join(';', entries));
        }
        return kept.Count == 0 ? "-" : string.Join(',', kept);
    }

    // "P<type>+<offset>=<bits>", "D<id>+<offset>=<bits>" or "E<resource>/<letter>+<offset>=<bits>", as AssetShare checked its form.
    static string? Entry(string entry)
    {
        var inv = CultureInfo.InvariantCulture;
        int plus = entry.IndexOf('+'), equals = entry.IndexOf('=');
        var table = entry[0] == 'E' ? entry[plus - 1] : entry[0];
        var row = entry[0] == 'E' ? ulong.Parse(entry.AsSpan(1, plus - 3), NumberStyles.AllowHexSpecifier, inv) : ulong.Parse(entry.AsSpan(1, plus - 1), NumberStyles.None, inv);
        var offset = int.Parse(entry.AsSpan(plus + 1, equals - plus - 1), NumberStyles.AllowHexSpecifier, inv);
        var bits = uint.Parse(entry.AsSpan(equals + 1), NumberStyles.AllowHexSpecifier, inv);
        return Value(table, row, offset, bits) is { } value ? entry[..(equals + 1)] + value.ToString("x", inv) : null;
    }
}
