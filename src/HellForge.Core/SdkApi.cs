using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace HellForge.Core;

// One call of the mod SDK's table: the SDK it came with, and the loader's function behind it.
public sealed record SdkCall(string Name, int Sdk, string Function);

// The mod SDK's table of calls (mappings/api.json), in HfApi's order, to the loader's table native/mod-loader/api_init.h
// and every place that names the SDK's version. Mods already built read the table by place, so a call keeps its place.
public sealed partial class SdkApi
{
    public const string File = "api.json";
    public const string TableFile = "native/mod-loader/api_init.h";
    const string HeaderPath = "native/mod-sdk/hellforge_mod.h";
    const string ProviderPath = "native/mod-sdk/hellforge_provider.h";

    // The files that name the SDK's version, and the text before the number.
    static readonly (string Path, string Before)[] VersionPlaces =
    [
        (HeaderPath, "#define HF_MOD_SDK_VERSION "),
        ("src/HellForge.Core/Mods.cs", "public const int SdkVersion = "),
        ("templates/c-mod/hellforge-mod.json", "\"sdk\": "),
    ];

    public int Sdk { get; }
    public string Note { get; }
    public IReadOnlyList<SdkCall> Calls { get; }
    SdkApi(int sdk, string note, IReadOnlyList<SdkCall> calls) { Sdk = sdk; Note = note; Calls = calls; }

    public static SdkApi? Load(string folder)
    {
        var path = Path.Combine(folder, File);
        if (!System.IO.File.Exists(path)) return null;
        try { return Parse(System.IO.File.ReadAllText(path)); }
        catch (JsonException error) { throw new InvalidDataException($"mappings/{File}: {error.Message}"); }
    }

    public static SdkApi Parse(string json)
    {
        using var document = JsonDocument.Parse(json);
        var root = document.RootElement;
        if (root.GetProperty("format").GetInt32() != 1) throw new InvalidDataException("mappings/api.json: format must be 1.");
        var sdk = root.GetProperty("sdk").GetInt32();
        var calls = new List<SdkCall>();
        var names = new HashSet<string>(StringComparer.Ordinal);
        foreach (var row in root.GetProperty("calls").EnumerateArray())
        {
            var call = ParseCall(row);
            if (!names.Add(call.Name)) throw new InvalidDataException($"mappings/api.json: {call.Name} twice.");
            if (call.Sdk > sdk || call.Sdk < (calls.Count > 0 ? calls[^1].Sdk : 1))
                throw new InvalidDataException($"mappings/api.json: {call.Name}: sdk {call.Sdk} is lower than the call's before it, or higher than the SDK's {sdk}.");
            calls.Add(call);
        }
        return new SdkApi(sdk, root.TryGetProperty("note", out var note) ? note.GetString() ?? "" : "", calls);
    }

    static SdkCall ParseCall(JsonElement row)
    {
        var name = row.GetProperty("name").GetString() ?? "";
        var function = row.TryGetProperty("function", out var f) ? f.GetString() ?? "" : DefaultFunction(name);
        if (!CName().IsMatch(name) || !CName().IsMatch(function))
            throw new InvalidDataException($"mappings/api.json: {name}: the name and the function must be C identifiers.");
        return new SdkCall(name, row.GetProperty("sdk").GetInt32(), function);
    }

    // add_arc: ApiAddArc.
    static string DefaultFunction(string name) =>
        "Api" + string.Concat(name.Split('_', StringSplitOptions.RemoveEmptyEntries).Select(w => char.ToUpperInvariant(w[0]) + w[1..]));

    // HfApi's calls in the header's order.
    public static IReadOnlyList<string> Slots(string header, string provider)
    {
        var table = Table().Match(header);
        if (!table.Success) throw new InvalidDataException("hellforge_mod.h has no HfApi table.");
        var members = table.Groups[1].Value.Replace("HF_PROVIDER_API_FIELDS", ProviderFields().Match(provider).Groups[1].Value.Replace("\\\n", "\n"));
        var slots = new List<string>();
        foreach (var member in Comment().Replace(members, " ").Split(';', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries).Skip(2))
        {
            if (Pointer().Match(member) is { Success: true } pointer) slots.Add(pointer.Groups[1].Value);
            else if (Typed().Match(member) is { Success: true } typed) slots.AddRange(typed.Groups[1].Value.Split(',', StringSplitOptions.TrimEntries));
            else throw new InvalidDataException($"hellforge_mod.h: HfApi's member \"{member}\" is not a function.");
        }
        return slots;
    }

    // This table with the header's new calls at its end, as of this SDK. Any other difference would break built mods.
    public SdkApi With(IReadOnlyList<string> slots)
    {
        for (var i = 0; i < Calls.Count; i++)
            if (i >= slots.Count || slots[i] != Calls[i].Name)
                throw new InvalidDataException($"hellforge_mod.h: HfApi has {(i < slots.Count ? slots[i] : "nothing")} where built mods call {Calls[i].Name} " +
                    "(mappings/api.json). Calls keep their name and place; add new ones at the end.");
        var added = slots.Skip(Calls.Count).Select(name => new SdkCall(name, Sdk, DefaultFunction(name)));
        return Parse(new SdkApi(Sdk, Note, [.. Calls, .. added]).ToJson());
    }

    public string ToJson()
    {
        var rows = Calls.Select(c => $"    {{\"name\": \"{c.Name}\", \"sdk\": {c.Sdk}" +
            (c.Function == DefaultFunction(c.Name) ? "}" : $", \"function\": \"{c.Function}\"}}"));
        return $"{{\n  \"format\": 1,\n  \"sdk\": {Sdk},\n  \"note\": {JsonSerializer.Serialize(Note, Plain)},\n  \"calls\": [\n{string.Join(",\n", rows)}\n  ]\n}}\n";
    }

    static readonly JsonSerializerOptions Plain = new() { Encoder = System.Text.Encodings.Web.JavaScriptEncoder.UnsafeRelaxedJsonEscaping };

    // The loader's table. Every call by name, and its place in the table checked by the compiler.
    public string LoaderTable()
    {
        var s = new StringBuilder();
        s.Append("/* The SDK's table of functions, handed to every mod (mappings/api.json). Generated by `hellforge sdk-headers`; do not\n");
        s.Append(" * edit. Included by hellforge_modloader.c. */\n#define API_PLACE(call, at) _Static_assert(offsetof(HfApi, call) == (at), \"built mods call \" #call \" at \" #at)\n");
        for (var i = 0; i < Calls.Count; i++) s.Append($"API_PLACE({Calls[i].Name}, {8 + 8 * i});\n");
        s.Append($"_Static_assert(sizeof(HfApi) == {8 + 8 * Calls.Count}, \"a call of HfApi is not in mappings/api.json: run sdk-headers\");\n#undef API_PLACE\n");
        s.Append("static const HfApi kApi = {\n    .version = HF_MOD_SDK_VERSION,\n    .size = sizeof(HfApi),\n");
        foreach (var call in Calls) s.Append($"    .{call.Name} = {call.Function},\n");
        return s.Append("};\nstatic void ApiInit(void) { g_api = kApi; }\n").ToString();
    }

    // Every file of the repository that the table writes, by repository-relative path.
    public IReadOnlyDictionary<string, string> Generate(string repository)
    {
        string Text(string path) => System.IO.File.ReadAllText(Path.Combine(repository, path)).ReplaceLineEndings("\n");
        var table = With(Slots(Text(HeaderPath), Text(ProviderPath)));
        var files = new Dictionary<string, string> { [$"mappings/{File}"] = table.ToJson(), [TableFile] = table.LoaderTable() };
        foreach (var (path, before) in VersionPlaces) files[path] = WithVersion(path, Text(path), before, Sdk);
        return files;
    }

    public static string WithVersion(string path, string text, string before, int sdk)
    {
        var version = new Regex($"(?<={Regex.Escape(before)})[0-9]+");
        if (version.Count(text) != 1) throw new InvalidDataException($"{path}: \"{before}<number>\" must stand there once.");
        return version.Replace(text, sdk.ToString(System.Globalization.CultureInfo.InvariantCulture));
    }

    [GeneratedRegex("^[A-Za-z_][A-Za-z0-9_]{0,62}$")]
    private static partial Regex CName();
    [GeneratedRegex(@"typedef struct HfApi\n\{\n(.*?)\n\} HfApi;", RegexOptions.Singleline)]
    private static partial Regex Table();
    [GeneratedRegex(@"#define HF_PROVIDER_API_FIELDS \\\n(.*?[^\\])\n", RegexOptions.Singleline)]
    private static partial Regex ProviderFields();
    [GeneratedRegex(@"/\*.*?\*/", RegexOptions.Singleline)]
    private static partial Regex Comment();
    [GeneratedRegex(@"\(\*(\w+)\)\s*\(")]
    private static partial Regex Pointer();
    [GeneratedRegex(@"^Hf\w+ (\w+(?:\s*,\s*\w+)*)$")]
    private static partial Regex Typed();
}
