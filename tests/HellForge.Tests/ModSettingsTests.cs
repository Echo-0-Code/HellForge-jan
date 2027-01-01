using System.Text.Json.Nodes;
using HellForge.Core;

// hellforge-mods.json and the module it is written through (SafeFile): every setting's key, value and place in the file
// are what older versions and the native broker read, and two programs changing settings at once lose neither change.
static class ModSettingsTests
{
    const string Defaults = """
        {
          "format": 1,
          "disabled": [],
          "order": [],
          "packs": {},
          "blocked": [],
          "trusted": [],
          "share": true,
          "showEditedStats": false,
          "listPublic": true,
          "hostStats": false
        }

        """;

    const string Everything = """
        {
          "format": 1,
          "disabled": [
            "c.mod"
          ],
          "order": [
            "b.mod",
            "a.mod"
          ],
          "packs": {
            "a.pack": {
              "off": [
                "x",
                "y"
              ],
              "sub": {
                "k": "v"
              }
            }
          },
          "blocked": [
            "bad.mod"
          ],
          "trusted": [
            {
              "id": "t.mod",
              "hash": "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",
              "name": "T",
              "version": "1",
              "from": "Host",
              "since": "2026-01-01T00:00:00Z",
              "stranger": true
            }
          ],
          "share": false,
          "showEditedStats": true,
          "listPublic": false,
          "hostStats": true,
          "strangers": "off",
          "liveChanges": true,
          "skipIncompatibleLua": false,
          "strangersWarned": true,
          "forgeCreditChance": 55,
          "importDone": true,
          "modpack": "Gaming",
          "defaultDisabled": [
            "a.mod"
          ],
          "defaultKnown": []
        }

        """;

    static string Text(string mods) => File.ReadAllText(Path.Combine(mods, ModSettings.FileName)).ReplaceLineEndings("\n");
    static void Put(string mods, string text) => File.WriteAllText(Path.Combine(mods, ModSettings.FileName), text);

    static void SetEverything(string mods)
    {
        ModSettings.SetEnabled(mods, "a.mod", false);
        ModSettings.CreateModpack(mods, "Gaming");
        ModSettings.SetEnabled(mods, "c.mod", false);
        ModSettings.SetOrder(mods, ["b.mod", "a.mod", "b.mod"]);
        ModSettings.SetChoice(mods, "a.pack", new CosmeticPacks.Choice(new HashSet<string> { "y", "x" }, new Dictionary<string, string> { ["k"] = "v" }));
        ModSettings.SetBlocked(mods, "bad.mod", true);
        ModSettings.SetTrusted(mods, new TrustedMod("t.mod", string.Concat(Enumerable.Repeat("0123456789abcdef", 4)), "T", "1", "Host", "2026-01-01T00:00:00Z", Stranger: true));
        ModSettings.SetShare(mods, false);
        ModSettings.SetShowEditedStats(mods, true);
        ModSettings.SetListPublic(mods, false);
        ModSettings.SetHostStats(mods, true);
        ModSettings.SetPlayWithStrangers(mods, false);
        ModSettings.SetLiveChanges(mods, true);
        ModSettings.SetSkipIncompatibleLua(mods, false);
        ModSettings.SetStrangersWarned(mods);
        ModSettings.SetForgeCreditChance(mods, 55);
        ModSettings.SetImportDone(mods);
    }

    public static void Register(Action<string, Action> test, Action<bool, string> check, string root)
    {
        string Folder(string name) => Directory.CreateDirectory(Path.Combine(root, "mod-settings", name)).FullName;

        test("Mod settings: the file holds every setting under its key, in its place", () =>
        {
            var mods = Folder("format");
            ModSettings.SetShare(mods, true);
            check(Text(mods) == Defaults.ReplaceLineEndings("\n"), "The defaults are written otherwise:\n" + Text(mods));
            SetEverything(mods);
            check(Text(mods) == Everything.ReplaceLineEndings("\n"), "The settings are written otherwise:\n" + Text(mods));
            ModSettings.SetShare(mods, false); // everything read is written back
            check(Text(mods) == Everything.ReplaceLineEndings("\n"), "A setting was lost by the next save:\n" + Text(mods));
        });

        test("Mod settings: a value of the wrong kind leaves that setting alone at its default", () =>
        {
            var mods = Folder("wrong-kind");
            Put(mods, """
                {"disabled":"a","order":{},"packs":[],"blocked":[1],"trusted":[{"id":"no hash"}],"share":0,"showEditedStats":"true","listPublic":null,
                "hostStats":1,"strangers":"maybe","playWithStrangers":true,"liveChanges":[],"skipIncompatibleLua":"false","strangersWarned":1,
                "forgeCreditChance":101,"importDone":"yes","modpack":"no/name","defaultDisabled":["a"]}
                """);
            ModSettings.SetShare(mods, true);
            check(Text(mods) == Defaults.ReplaceLineEndings("\n"), "Wrong values were taken:\n" + Text(mods));
            Put(mods, """{"playWithStrangers":true}""");
            check(ModSettings.PlayWithStrangers(mods) == true, "The old stranger switch lost its value.");
            Put(mods, """{"modpack":"Gaming"}""");
            check(ModSettings.Read(mods) is { Modpack: "Gaming", DefaultDisabled.Count: 0, DefaultKnown: null }, "A modpack without the default one's switches is read otherwise.");
        });

        test("Mod settings: changes made at the same time are all kept", () =>
        {
            var mods = Folder("parallel");
            Parallel.For(0, 60, new ParallelOptions { MaxDegreeOfParallelism = 6 }, i =>
            {
                if (i % 2 == 0) ModSettings.SetBlocked(mods, $"blocked.{i}", true);
                else ModSettings.SetEnabled(mods, $"off.{i}", false);
            });
            var state = ModSettings.Read(mods);
            check(state.Blocked.Count == 30 && state.Disabled.Count == 30, $"{60 - state.Blocked.Count - state.Disabled.Count} changes were lost.");
            check(Directory.GetFiles(mods).Select(Path.GetFileName).Order(StringComparer.Ordinal)
                .SequenceEqual([SafeFile.LockName(ModSettings.FileName), ModSettings.FileName]), "Temporary files were left: " + string.Join(", ", Directory.GetFiles(mods)));
            check(ModsHold.Writable(SafeFile.LockName(ModSettings.FileName)) && ModsHold.Writable(ModSettings.FileName + "." + Guid.NewGuid().ToString("N") + ".tmp"),
                "A session's hold on the mods folder stops the settings from being saved.");
        });

        test("Mod settings: a change that fails or has nothing to say writes nothing", () =>
        {
            var mods = Folder("nothing");
            ModSettings.SetShare(mods, false);
            var written = Text(mods);
            ModSettings.RenameId(mods, "no.such", "other");
            try { ModSettings.SwitchModpack(mods, "Missing"); check(false, "A missing modpack was taken."); }
            catch (FileNotFoundException) { }
            try { ModSettings.SetForgeCreditChance(mods, 101); check(false, "A chance over 100 was taken."); }
            catch (InvalidDataException) { }
            check(Text(mods) == written, "The settings changed.");
            Put(mods, "{ not json");
            ModSettings.SetShare(mods, true); // also: the failed changes let go of the lock
            check(File.ReadAllText(Path.Combine(mods, ModSettings.FileName + ".unreadable")) == "{ not json", "A malformed file was not kept.");
        });

        test("Safe file: a failed write keeps the old file and leaves nothing behind", () =>
        {
            var folder = Folder("safe-file");
            var path = Path.Combine(folder, "a.txt");
            SafeFile.Write(path, "old");
            try { SafeFile.Write(path, [1], _ => throw new IOException("no rights")); check(false, "The failure was hidden."); }
            catch (IOException) { }
            check(File.ReadAllText(path) == "old" && Directory.GetFiles(folder).Length == 1, "The old file or a temporary one is wrong.");
            SafeFile.Copy(path, Path.Combine(folder, "new", "b.txt"));
            check(File.ReadAllText(Path.Combine(folder, "new", "b.txt")) == "old", "The copy differs.");
            check(File.ReadAllBytes(path) is [(byte)'o', ..], "A byte order mark was written.");
        });
    }
}
