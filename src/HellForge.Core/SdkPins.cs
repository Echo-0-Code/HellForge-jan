using System.Globalization;
using System.Text;
using System.Text.Json;

namespace HellForge.Core;

// One reviewed place in the game's code that HellForge's own files check before they hook, patch or read through it:
// a function's first bytes, or an instruction inside one (mappings/pins.json).
public sealed record SdkPin(string Name, string Module, uint Rva, string Code, string Meaning, string Define = "");

// The places one feature relies on, checked together (pin_sets.c). Moved: a displacement in game.dll's code that a mod may
// move (moved_fields.c) counts as reviewed when its field says so; only for a feature that reads the field's place there.
public sealed record SdkPinSet(string Name, string File, bool Moved, IReadOnlyList<SdkPin> Pins);

// HellForge's own pins (mappings/pins.json) to the loader's tables sdk_pins.h and sdk_pin_sets.h: one place per game
// build for every address the loader's files prove, next to functions.json and globals.json. Not part of the mod SDK.
public sealed class SdkPins
{
    public const string File = "pins.json";
    public const string HeaderFile = "native/mod-loader/sdk_pins.h";
    public const string SetsFile = "native/mod-loader/sdk_pin_sets.h";
    // What the loader reads at once for a pin (PIN_BYTES in pin_sets.c).
    public const int MaxBytes = 512;
    static readonly string[] Modules = ["game.dll", "helldivers2.exe"];

    public string Build { get; }
    public IReadOnlyList<SdkPin> Pins { get; }
    public IReadOnlyList<SdkPinSet> Sets { get; }
    SdkPins(string build, IReadOnlyList<SdkPin> pins, IReadOnlyList<SdkPinSet> sets) { Build = build; Pins = pins; Sets = sets; }

    public static SdkPins? Load(string folder)
    {
        var path = Path.Combine(folder, File);
        if (!System.IO.File.Exists(path)) return null;
        try { return Parse(System.IO.File.ReadAllText(path)); }
        catch (JsonException error) { throw new InvalidDataException($"mappings/{File}: {error.Message}"); }
    }

    public static SdkPins Parse(string json)
    {
        using var doc = JsonDocument.Parse(json);
        var root = doc.RootElement;
        if (root.GetProperty("format").GetInt32() != 1) throw new InvalidDataException("mappings/pins.json: format must be 1.");
        var build = root.GetProperty("build").GetString() ?? throw new InvalidDataException("mappings/pins.json: no build.");
        var list = new List<SdkPin>();
        var names = new HashSet<string>(StringComparer.Ordinal);
        foreach (var entry in root.GetProperty("pins").EnumerateObject())
        {
            CheckName(entry.Name);
            var pin = ParsePin(entry.Name, entry.Value);
            if (pin.Code.Length > 256 * 3) throw new InvalidDataException($"mappings/pins.json: {entry.Name}: a pin of its own has at most 256 bytes (ParsePattern).");
            if (!names.Add(pin.Name)) throw new InvalidDataException($"mappings/pins.json: {pin.Name} twice.");
            list.Add(pin);
        }
        var sets = new List<SdkPinSet>();
        if (root.TryGetProperty("sets", out var groups))
            foreach (var entry in groups.EnumerateObject())
            {
                CheckName(entry.Name);
                if (sets.Any(s => s.Name == entry.Name)) throw new InvalidDataException($"mappings/pins.json: set {entry.Name} twice.");
                sets.Add(ParseSet(entry.Name, entry.Value));
            }
        return new SdkPins(build, list, sets);
    }

    static void CheckName(string name)
    {
        if (name.Length is 0 or > 63 || !(char.IsAsciiLetter(name[0]) || name[0] == '_') || !name.All(c => char.IsAsciiLetterOrDigit(c) || c == '_'))
            throw new InvalidDataException($"mappings/pins.json: {name}: a C identifier of 63 characters at most.");
    }

    static SdkPinSet ParseSet(string name, JsonElement v)
    {
        var moved = v.TryGetProperty("moved", out var m) && m.GetBoolean();
        var pins = v.GetProperty("pins").EnumerateArray().Select((pin, i) => ParsePin($"{name}[{i}]", pin)).ToList();
        if (pins.Count == 0) throw new InvalidDataException($"mappings/pins.json: set {name} has no pins.");
        // the moved fields' check reads 256 bytes and knows no wildcard (MfPinState)
        if (moved && pins.Any(p => p.Module == "game.dll" && (p.Code.Contains('?') || p.Code.Length > 256 * 3)))
            throw new InvalidDataException($"mappings/pins.json: set {name}: a pin of moved code has at most 256 bytes and no ??.");
        return new SdkPinSet(name, v.TryGetProperty("file", out var file) ? file.GetString() ?? "" : "", moved, pins);
    }

    static SdkPin ParsePin(string name, JsonElement v)
    {
        var where = $"mappings/pins.json: {name}";
        var module = v.TryGetProperty("module", out var m) ? m.GetString() ?? "" : "game.dll";
        if (!Modules.Contains(module)) throw new InvalidDataException($"{where}: module {module} is not game.dll or helldivers2.exe.");
        var rvaText = v.GetProperty("rva").GetString() ?? "";
        if (!rvaText.StartsWith("0x", StringComparison.Ordinal) ||
            !uint.TryParse(rvaText[2..], NumberStyles.HexNumber, CultureInfo.InvariantCulture, out var rva) || rva == 0)
            throw new InvalidDataException($"{where}: rva must be a hex number (0x...).");
        var bytes = (v.GetProperty("code").GetString() ?? "").Split(' ', StringSplitOptions.RemoveEmptyEntries).Select(b => b.ToUpperInvariant()).ToList();
        if (bytes.Count is 0 or > MaxBytes || bytes.Any(b => b != "??" && !(b.Length == 2 && b.All(char.IsAsciiHexDigit))) || bytes.All(b => b == "??"))
            throw new InvalidDataException($"{where}: code must be 1 to {MaxBytes} bytes (two hex digits or ?? each, one fixed at least).");
        var meaning = v.TryGetProperty("meaning", out var mean) ? mean.GetString() ?? "" : "";
        var define = v.TryGetProperty("define", out var d) ? d.GetString() ?? "" : "";
        if (define.Length > 0) CheckName(define);
        return new SdkPin(name, module, rva, string.Join(' ', bytes), meaning, define);
    }

    public IReadOnlyDictionary<string, string> Generate()
    {
        var s = new StringBuilder();
        s.Append($"/* HellForge's own pins, for game build {Build}: the reviewed code its files check before they hook, patch or read\n");
        s.Append(" * through it (mappings/pins.json). Generated by `hellforge sdk-headers`; do not edit. Included by mapped.c. */\n");
        s.Append($"#define SDK_PINS_BUILD \"{Build}\"\n");
        s.Append(Defines());
        s.Append("static const SdkPin kSdkPins[] = {\n");
        foreach (var p in Pins) s.Append($"    {{\"{p.Name}\", \"{p.Module}\", 0x{p.Rva:X}u, \"{p.Code}\"}},\n");
        s.Append("    {0},\n};\n");
        for (var i = 0; i < Pins.Count; i++) s.Append($"#define SDK_PIN_{Pins[i].Name} {i}\n");
        return new Dictionary<string, string>
        {
            [HeaderFile] = s.ToString().ReplaceLineEndings("\n"),
            [SetsFile] = SetsTable().ReplaceLineEndings("\n"),
        };
    }

    string SetsTable()
    {
        var s = new StringBuilder();
        s.Append($"/* The pins each feature checks together, for game build {Build}, one set after the other (mappings/pins.json).\n");
        s.Append(" * Generated by `hellforge sdk-headers`; do not edit. Included by mapped.c. */\nstatic const SdkPin kSdkSetPins[] = {\n");
        foreach (var p in Sets.SelectMany(set => set.Pins))
            s.Append($"    {{{Text(p.Meaning.Length > 0 ? p.Meaning : $"{p.Module}+0x{p.Rva:X}")}, \"{p.Module}\", 0x{p.Rva:X}u, \"{p.Code}\"}},\n");
        s.Append("    {0},\n};\nstatic const SdkPinSet kSdkPinSets[] = {\n");
        var first = 0;
        foreach (var set in Sets)
        {
            s.Append($"    {{\"{set.Name}\", {first}, {set.Pins.Count}, {(set.Moved ? 1 : 0)}}}, /* {set.File} */\n");
            first += set.Pins.Count;
        }
        s.Append("    {0},\n};\n");
        for (var i = 0; i < Sets.Count; i++) s.Append($"#define SDK_PINS_{Sets[i].Name} {i}\n");
        s.Append($"#define SDK_PIN_SETS {Sets.Count}\n");
        return s.ToString();
    }

    // The places the loader's files also name, to hook or call them: a new build moves the place and its check together.
    string Defines()
    {
        var places = Pins.Concat(Sets.SelectMany(set => set.Pins)).Where(p => p.Define.Length > 0).GroupBy(p => p.Define, StringComparer.Ordinal).ToList();
        if (places.Find(g => g.Select(p => (p.Module, p.Rva)).Distinct().Count() > 1) is { } two)
            throw new InvalidDataException($"mappings/pins.json: {two.Key} names two places.");
        return string.Concat(places.OrderBy(g => g.Key, StringComparer.Ordinal).Select(g => $"#define {g.Key} 0x{g.First().Rva:X}u\n"));
    }

    static string Text(string text) => "\"" + text.Replace("\\", "\\\\").Replace("\"", "\\\"") + "\"";
}
