using System.Buffers.Binary;
using System.Text;
using HellForge.Core;
using HellForge.Core.GameData;

// Sound banks of a mod's own (SoundBank, a data spec's "sounds") against a synthetic game bank with a root mixer, the
// attenuation it names, a mixer nested under it and one with an output bus of its own, laid out as the game's version 154 banks are.
static class SoundBankTests
{
    const uint Attenuation = 0x0F1679CE, Root = 0x2D200575, Nested = 0x3958659E, Heard = 0x2E3A07FE, Bus = 0x78DBF1F3, HeardBus = 0xD6E9BE4B;

    public static void Register(Action<string, Action> test, Action<bool, string> check, Action<Action> reject, string root)
    {
        test("A sound bank is the game's bank version: header key, PCM sounds under a copy of a root mixer, events by name", () =>
        {
            var (bank, dep) = SoundBank.Build("test/mod/rifle_sounds", [new("test_rifle_fire", Wav(1, 48000, 16), -3), new("test_rifle_click", Wav(2, 44100, 16), 0)],
                GameBank(), Root);
            uint U32(byte[] b, int at) => BinaryPrimitives.ReadUInt32LittleEndian(b.AsSpan(at));
            check(U32(bank, 0) == 0x78A3F4A5 && U32(bank, 4) == bank.Length - 16 && BinaryPrimitives.ReadUInt64LittleEndian(bank.AsSpan(8)) == EngineHash.Murmur64A("test/mod/rifle_sounds"u8),
                "The Stingray header is not {magic, size, name}.");
            check(Encoding.ASCII.GetString(bank, 16, 4) == "BKHD" && (U32(bank, 0x18) ^ 0x9211BCAC) == 154 && (U32(bank, 0x1C) ^ 0xA3107038) == SoundBank.Id("test/mod/rifle_sounds") &&
                (U32(bank, 0x20) ^ 0xC9CF6298) == SoundBank.Id("SFX"), "The header is not version 154 with the bank's id under the plugin's key.");
            var objects = SoundBank.Objects(bank);
            check(objects.Select(o => o.Type).SequenceEqual(new byte[] { 14, 2, 2, 7, 3, 3, 3, 3, 4, 4, 4, 4 }), "Not attenuation, sounds, mixer, actions, events: " + string.Join(",", objects.Select(o => o.Type)));
            var mixer = objects.Single(o => o.Type == 7);
            var sounds = objects.Where(o => o.Type == 2).ToList();
            check(objects[0].Id == Attenuation && mixer.Id == SoundBank.Id("test/mod/rifle_sounds/mixer") && U32(mixer.Data, 4) == Bus && U32(mixer.Data, 8) == 0,
                "The mixer copy lost its bus, gained a parent, or its attenuation is missing.");
            var children = mixer.Data.AsSpan(mixer.Data.Length - 12);
            check(BinaryPrimitives.ReadUInt32LittleEndian(children) == 2 && sounds.All(s => U32(s.Data, 0) == 0x00010001 && U32(s.Data, 26) == mixer.Id) &&
                BinaryPrimitives.ReadUInt32LittleEndian(children[4..]) == sounds[0].Id, "The sounds are not PCM children of the mixer.");
            check(sounds[0].Data[31] == 1 && sounds[0].Data[32] == 0x05 && BitConverter.ToSingle(sounds[0].Data, 33) == -3f && sounds[1].Data[31] == 0, "The gain is not make-up gain.");
            var events = objects.Where(o => o.Type == 4).Select(o => o.Id).ToList();
            check(events.SequenceEqual(new[] { SoundBank.Id("test_rifle_fire"), SoundBank.Id("TEST_RIFLE_CLICK"), SoundBank.Id("test_rifle_fire_stop"), SoundBank.Id("test_rifle_click_stop") }),
                "Event ids are not their names' short ids, each with a stop event.");
            var actions = objects.Where(o => o.Type == 3).ToList();
            check(actions.Take(2).All(a => a.Data[0] == 3 && a.Data[1] == 4 && U32(a.Data, 10) == SoundBank.Id("test/mod/rifle_sounds")), "An action is not a Play in this bank.");
            check(actions.Skip(2).Select(a => (a.Data[0], a.Data[1], U32(a.Data, 2), a.Data.Length)).SequenceEqual(new[] { ((byte)3, (byte)1, sounds[0].Id, 12), ((byte)3, (byte)1, sounds[1].Id, 12) }),
                "The stop actions are not Stop_E_O on each sound.");
            var stopEvent = objects.Single(o => o.Id == SoundBank.Id("test_rifle_fire_stop"));
            check(stopEvent.Data.Length == 5 && stopEvent.Data[0] == 1 && U32(stopEvent.Data, 1) == actions[2].Id, "The stop event does not run the sound's stop action.");

            var (chained, _) = SoundBank.Build("test/mod/b", [new("a", Wav(1, 48000, 16), 0), new("b", Wav(1, 48000, 16), 0, ["a"])], GameBank(), Root);
            var release = SoundBank.Objects(chained).Single(o => o.Id == SoundBank.Id("b"));
            check(release.Data[0] == 2 && U32(release.Data, 1) == SoundBank.Id("a/stop") && U32(release.Data, 5) == SoundBank.Id("b/play"), "A sound's stops do not run before its play.");
            check(Encoding.ASCII.GetString(dep, 8, dep.Length - 9) == "test/mod/rifle_sounds" && U32(dep, 4) == dep.Length - 8 && dep[^1] == 0, "The dependency does not name the bank.");
            var data = Chunk(bank, "DATA");
            check(Encoding.ASCII.GetString(data, 0, 4) == "RIFF" && BinaryPrimitives.ReadUInt16LittleEndian(data.AsSpan(20)) == 0xFFFE &&
                (U32(data, 40) == 0x4101 || U32(data, 40) == 0x3102), "The media is not a Wwise PCM file with its channel configuration.");

            // the game's sounds are heard on nested mixers' buses: the copy keeps the bus and drops the parent, which this bank lacks
            var (nested, _) = SoundBank.Build("test/mod/b", [new("a", Wav(1, 48000, 16), 0)], GameBank(), Heard);
            var heard = SoundBank.Objects(nested).Single(o => o.Type == 7);
            check(U32(heard.Data, 4) == HeardBus && U32(heard.Data, 8) == 0 && U32(heard.Data, heard.Data.Length - 8) == 1 && U32(heard.Data, heard.Data.Length - 4) == SoundBank.Id("a/sound"),
                "A nested mixer's copy lost its bus or kept the game's parent.");

            reject(() => SoundBank.Build("test/mod/b", [new("a", Wav(1, 48000, 16), 0)], GameBank(), Nested));
            reject(() => SoundBank.Build("test/mod/b", [new("a", Wav(1, 48000, 16), 0)], GameBank(), 0x1234));
            reject(() => SoundBank.Build("test/mod/b", [new("a", Wav(1, 48000, 8), 0)], GameBank(), Root));
            reject(() => SoundBank.Build("test/mod/b", [new("a", Wav(1, 48000, 16), 0), new("A", Wav(1, 48000, 16), 0)], GameBank(), Root));
            reject(() => SoundBank.Build("test/mod/b", [new("a", Wav(1, 48000, 16), 0)], GameBank(attenuation: false), Root));
            reject(() => SoundBank.Build("test/mod/b", [new("a", Wav(1, 48000, 16), 0, ["c"])], GameBank(), Root));
            reject(() => SoundBank.Build("test/mod/b", [new("a", Wav(1, 48000, 16), 0, ["a"])], GameBank(), Root));
            reject(() => SoundBank.Build("test/mod/b", [new("a", Wav(1, 48000, 16), 0), new("a_stop", Wav(1, 48000, 16), 0)], GameBank(), Root));
        });

        test("A data spec's sounds build a bank and its dependency from the mod's WAVs, with a game bank's mixer", () =>
        {
            var game = Path.Combine(root, "sound-game");
            var archive = ResourceArchive.Write(new Dictionary<ResourceKey, ResourceParts>
            {
                [new(ResourceTypes.WwiseBank, EngineHash.Murmur64A("content/audio/test_weapon"u8))] = new(GameBank(), [], []),
            });
            DataBuilderTests.WriteBundles(game, new Dictionary<string, byte[]> { ["1111111111111111"] = archive.Archive, ["1111111111111111.stream"] = archive.Stream });
            var mod = Directory.CreateDirectory(Path.Combine(root, "sound-mod", "sounds")).Parent!.FullName;
            File.WriteAllBytes(Path.Combine(mod, "sounds", "fire.wav"), Wav(1, 48000, 16));
            DataSpec Spec(string sounds)
            {
                File.WriteAllText(Path.Combine(mod, DataSpecs.FileName), $$"""{"format":1,"patches":[{"archives":["1111111111111111"],"resources":[{{sounds}}]}]}""");
                return DataSpecs.Load(mod)!;
            }
            var spec = Spec("""{"sounds":[{"event":"test_rifle_fire","wav":"sounds/fire.wav","gain":-6}],"name":"test/mod/rifle_sounds","mixer_bank":"content/audio/test_weapon","mixer":"0x2D200575"}""");
            check(spec.Inputs.Contains("sounds/fire.wav") && spec.Patches[0].Resources[0] is SoundsResource { Mixer: Root, Sounds: [{ Gain: -6 }] }, "The sounds are not part of the spec.");
            foreach (var (bad, reason) in new[] {
                ("""{"sounds":[{"event":"a b","wav":"sounds/fire.wav"}],"name":"test/mod/s","mixer_bank":"x/y","mixer":"0x1"}""", "event is a name"),
                ("""{"sounds":[{"event":"a","wav":"sounds/none.wav"}],"name":"test/mod/s","mixer_bank":"x/y","mixer":"0x1"}""", "is missing"),
                ("""{"sounds":[{"event":"a","wav":[]}],"name":"test/mod/s","mixer_bank":"x/y","mixer":"0x1"}""", "wav lists 1 to 32"),
                ("""{"sounds":[{"event":"a","wav":["sounds/fire.wav",3]}],"name":"test/mod/s","mixer_bank":"x/y","mixer":"0x1"}""", "wav is a .wav"),
                ("""{"sounds":[{"event":"a","wav":"sounds/fire.wav","gain":40}],"name":"test/mod/s","mixer_bank":"x/y","mixer":"0x1"}""", "gain"),
                ("""{"sounds":[],"name":"test/mod/s","mixer_bank":"x/y","mixer":"0x1"}""", "no sounds"),
                ("""{"sounds":[{"event":"a","wav":"sounds/fire.wav","stops":[3]}],"name":"test/mod/s","mixer_bank":"x/y","mixer":"0x1"}""", "stops lists"),
                ("""{"sounds":[{"event":"a","wav":"sounds/fire.wav"}],"name":"test/mod/s","mixer_bank":"x/y","mixer":"root"}""", "mixer is") })
            {
                try { Spec(bad); throw new Exception("Accepted: " + bad); }
                catch (InvalidDataException error) { check(error.Message.Contains(reason), "Refused for another reason: " + error.Message); }
            }

            using var reader = new GameDataReader(game);
            var output = Path.Combine(root, "sound-out");
            ModDataBuilder.Build(spec, mod, reader, output);
            var built = ResourceArchive.Read(File.ReadAllBytes(Path.Combine(output, "1111111111111111.patch_0")), [], []);
            var name = EngineHash.Murmur64A("test/mod/rifle_sounds"u8);
            check(built.TryGetValue(new(ResourceTypes.WwiseBank, name), out var bank) && SoundBank.Objects(bank.Main).Count(o => o.Type == 4) == 2 &&
                built.ContainsKey(new(ResourceTypes.WwiseDependency, name)), "The patch lacks the bank or its dependency.");
        });

        test("An event with several WAVs plays one of them at random: a random container between the mixer and its sounds", () =>
        {
            var (bank, _) = SoundBank.Build("test/mod/b", [new("a", Wav(1, 48000, 16), -3, Loop: true, Curves: [new("vehicle_rpm", "pitch", [(0, 0), (1, 1)])])
                { Others = [Wav(2, 48000, 16), Wav(1, 44100, 16)] }], GameBank(), Root);
            var objects = SoundBank.Objects(bank);
            check(objects.Select(o => o.Type).SequenceEqual(new byte[] { 14, 2, 2, 2, 5, 7, 3, 3, 4, 4 }), "Not sounds, their container, the mixer: " + string.Join(",", objects.Select(o => o.Type)));
            var sounds = objects.Where(o => o.Type == 2).ToList();
            var random = objects.Single(o => o.Type == 5);
            var mixer = objects.Single(o => o.Type == 7);
            uint U32(byte[] b, int at) => BinaryPrimitives.ReadUInt32LittleEndian(b.AsSpan(at));
            check(random.Id == SoundBank.Id("a/sound") && sounds.All(s => U32(s.Data, 26) == random.Id) && U32(random.Data, 8) == mixer.Id && U32(mixer.Data, mixer.Data.Length - 4) == random.Id,
                "The sounds are not the container's children, or it is not the mixer's.");
            check(objects.Where(o => o.Type == 3).All(a => U32(a.Data, 2) == random.Id), "The play or stop does not act on the container.");
            // v154 CAkRanSeqCntr after the node: u16 loops {1, 0, 0}, f32 transition {1000, 0, 0}, u16 avoid 1, modes, flags,
            // children, then the playlist
            var own = random.Data.AsSpan(SoundBank.MixerNodeEnd(random.Data)).ToArray();
            check(own.Length == 24 + 4 + 12 + 2 + 24 && Convert.ToHexString(own[..24]) == "010000000000" + "00007A4400000000" + "00000000" + "0100" + "00000012", "The container's settings: " + Convert.ToHexString(own[..24]));
            check(U32(own, 24) == 3 && sounds.Select((s, i) => U32(own, 28 + 4 * i) == s.Id && U32(own, 42 + 8 * i) == s.Id && U32(own, 46 + 8 * i) == 50000).All(x => x) &&
                BinaryPrimitives.ReadUInt16LittleEndian(own.AsSpan(40)) == 3, "The container does not list its sounds twice, with even weights.");
        });

        test("The loader plan names each sound bank with the package or game archive that holds it", () =>
        {
            var mods = Path.Combine(root, "sound-plan-mods");
            var mod = Directory.CreateDirectory(Path.Combine(mods, "bank-mod", "sounds")).Parent!.FullName;
            File.WriteAllBytes(Path.Combine(mod, "sounds", "fire.wav"), Wav(1, 48000, 16));
            File.WriteAllText(Path.Combine(mod, ModCatalog.ManifestName), """{"format":1,"id":"test.banks","name":"Banks","version":"1"}""");
            const string sounds = """{"sounds":[{"event":"test_fire","wav":"sounds/fire.wav"}],"name":"test/mod/own_sounds","mixer_bank":"x/y","mixer":"0x1"}""";
            File.WriteAllText(Path.Combine(mod, DataSpecs.FileName), $$"""{"format":1,"patches":[{"package":"test/mod/pkg","resources":[{{sounds}}]},{"archives":["1111111111111111"],"resources":[{{sounds.Replace("own_sounds", "game_sounds")}}]}]}""");
            var loaded = ModCatalog.Load(mods).Mods.Single();
            var own = EngineHash.Murmur64A("test/mod/own_sounds"u8);
            var inGame = EngineHash.Murmur64A("test/mod/game_sounds"u8);
            check(loaded.SoundBanks.SequenceEqual([(EngineHash.Murmur64A("test/mod/pkg"u8), own), (0x1111111111111111ul, inGame)]) && loaded.NeedsLoader,
                "The banks are not read with their packages.");
            var plan = ModLoaderPlan.Text([loaded], Path.Combine(root, "sound-plan"), EntityProfile.Current, "25480438");
            check(plan.Contains($"bank\ttest.banks\t{EngineHash.Murmur64A("test/mod/pkg"u8):x16}\t{own:x16}\n") &&
                plan.Contains($"bank\ttest.banks\t1111111111111111\t{inGame:x16}\n"), "The plan does not name the banks: " + plan);
        });
    }

    // A 16-bit or 8-bit PCM WAV of a decaying tone.
    static byte[] Wav(int channels, int rate, int bits)
    {
        var frames = rate / 50;
        using var m = new MemoryStream();
        using var w = new BinaryWriter(m);
        var size = frames * channels * bits / 8;
        w.Write("RIFF"u8); w.Write(36 + size); w.Write("WAVEfmt "u8); w.Write(16); w.Write((short)1); w.Write((short)channels); w.Write(rate);
        w.Write(rate * channels * bits / 8); w.Write((short)(channels * bits / 8)); w.Write((short)bits); w.Write("data"u8); w.Write(size);
        for (var i = 0; i < frames * channels; i++)
            if (bits == 16) w.Write((short)(8000 * Math.Sin(i * 0.05) * (1 - (double)i / (frames * channels))));
            else w.Write((byte)(128 + 60 * Math.Sin(i * 0.05)));
        return m.ToArray();
    }

    static byte[] Chunk(byte[] bank, string tag)
    {
        for (var at = 16; at + 8 <= bank.Length; at += 8 + BinaryPrimitives.ReadInt32LittleEndian(bank.AsSpan(at + 4)))
            if (Encoding.ASCII.GetString(bank, at, 4) == tag) return bank.AsSpan(at + 8, BinaryPrimitives.ReadInt32LittleEndian(bank.AsSpan(at + 4))).ToArray();
        throw new InvalidDataException("no " + tag);
    }

    // A game bank: its attenuation, a root mixer (no parent, its own bus, the attenuation as property 0x4B, one
    // game-parameter curve), a mixer nested under it with no bus of its own, and one with.
    static byte[] GameBank(bool attenuation = true)
    {
        static byte[] Mixer(uint bus, uint parent, bool curve)
        {
            using var m = new MemoryStream();
            using var w = new BinaryWriter(m);
            w.Write(0); w.Write(bus); w.Write(parent); w.Write((byte)0);
            w.Write((byte)1); w.Write((byte)0x4B); w.Write(Attenuation);
            w.Write((byte)0); w.Write((byte)0x03); w.Write((byte)0x01); w.Write((byte)0); w.Write(0);
            w.Write(new byte[] { 0, 1, 0, 0, 3, 0 });
            w.Write((byte)0); w.Write((byte)0);
            w.Write((ushort)(curve ? 1 : 0));
            if (curve) { w.Write(0x11111111); w.Write((byte)0); w.Write((byte)0); w.Write((byte)5); w.Write(0x22222222); w.Write((byte)0); w.Write((ushort)1); w.Write(0f); w.Write(1f); w.Write(4); }
            w.Write(1); w.Write(parent == 0 ? Nested : 0x44444444u);
            return m.ToArray();
        }
        var objects = new List<(byte, uint, byte[])> { (7, Root, Mixer(Bus, 0, true)), (7, Nested, Mixer(0, Root, false)), (7, Heard, Mixer(HeardBus, Root, true)) };
        if (attenuation) objects.Insert(0, (14, Attenuation, Enumerable.Repeat((byte)0x5A, 40).ToArray()));
        using var hirc = new MemoryStream();
        hirc.Write(BitConverter.GetBytes(objects.Count));
        foreach (var (type, id, data) in objects) { hirc.WriteByte(type); hirc.Write(BitConverter.GetBytes(data.Length + 4)); hirc.Write(BitConverter.GetBytes(id)); hirc.Write(data); }
        using var body = new MemoryStream();
        body.Write("BKHD"u8); body.Write(BitConverter.GetBytes(44)); body.Write(new byte[44]);
        body.Write("HIRC"u8); body.Write(BitConverter.GetBytes((int)hirc.Length)); body.Write(hirc.ToArray());
        return [.. BitConverter.GetBytes(0x78A3F4A5u), .. BitConverter.GetBytes((uint)body.Length), .. BitConverter.GetBytes(0x5555ul), .. body.ToArray()];
    }
}
