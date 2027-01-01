using System.Security.Cryptography;
using System.Text;
using System.Text.Json;

namespace HellForge.Core.GameData;

// Builds a mod's data spec (DataSpecs) from the game's own data into patch files, in the game's mod format:
// <archive>.patch_<n> with its .gpu_resources and, when a resource has one, .stream. Each patch of the spec becomes one
// archive written for every bundle it names (n counts that bundle's earlier patches in the spec). Every resource the spec
// names is looked up first and all missing ones are reported together; nothing is written then.
public static class ModDataBuilder
{
    // Part of the cache key and the modlist digest: raise it whenever the same spec would build different bytes.
    // 2: a unit copy takes its base's physics under its own name; 3: and the physics names that unit inside it too;
    // 4: material colours land where the values are (no 16-byte rounding), and resources can come from Steam's install
    // (a spec without a past build's resources builds the same bytes as with 4, so the version stays);
    // 5: four-joint skin weights, the BC7 start axis, and edits read from the patch archive's copy;
    // 6: sound stop events, model lights, unit meshes and the joint slots their clips follow
    // 7: meshes that are drawn and cast the shadow in one (a tank gun's nearest LOD) take the mod's geometry too
    // 8: meshes of one vertex stream share equal vertices
    // 9: every mod's edits of a game resource in each of their copies; a model plays the animations its unit's header names
    // 10: one edit of each other mod in a copy, not each of its archives' edits
    public const int Version = 10;

    // Where a physics resource names its unit (after the type hash at +0): the havok layer files physics by the name at
    // +0x08, not the archive's, and a unit finds its bodies by its own name there (exe 0x7EDE60, 0x788E90); +0x38 and
    // +0x40 repeat it. Every one of the game's 4821 physics resources is laid out so.
    static readonly int[] PhysicsNames = [0x08, 0x38, 0x40];

    // A spec's patches of another mod's resources (DataPatch.Mod) are written under <output>/after/<that mod's id>/, which
    // staging places right after that mod's own patches. Such a patch is left out, with a line in notes, when that mod is
    // not among mods or no longer ships what it edits the way the edit expects; the rest of the spec still builds.
    public const string AfterFolder = "after";

    // What a build takes from the session's other mods: their patches a spec may edit, and the stacked layers (LayerStack)
    // seen by this mod; without layers, the mod's own. Kept: packages an earlier build made the same (KeptPackages.Find), not
    // built again.
    public sealed record SessionMods(IReadOnlyDictionary<string, ModPatches>? Patches, LayerStack? Layers = null)
    {
        internal IReadOnlyDictionary<string, string> Kept { get; init; } = new Dictionary<string, string>();
    }

    public static List<string> Build(DataSpec spec, string modFolder, GameDataReader game, string output, GameDataReader? steam = null,
        SessionMods? session = null, List<string>? notes = null)
    {
        var mods = session?.Patches;
        var layers = session?.Layers ?? LayerStack.Of([("", modFolder, spec)]);
        var self = layers.Self;
        if (spec.Patches.Any(p => p.Resources.Any(r => r is ShaderResource))) spec = ShaderHosts.Current.Expand(spec);
        if (spec.UsesSteam && steam == null) throw new InvalidDataException("it takes resources from HELLDIVERS 2 as Steam has it installed, and Steam's copy was not found.");
        var (found, foundSteam) = FindSources(spec, game, steam);
        var past = PastSources(spec, modFolder, game);
        var read = new Dictionary<(ResourceKey, string), ResourceParts>();
        Dictionary<ResourceKey, List<GameDataReader.Location>>? everyCopy = null;
        var parents = new Dictionary<ulong, byte[]?>();
        // where a resource is read: the game copy ("game"), Steam's install ("steam") or a past build's label
        static string From(DataResource r) => r.Build ?? (r.Steam ? "steam" : "game");
        ResourceParts Read(ResourceKey key, string from)
        {
            if (read.TryGetValue((key, from), out var parts)) return parts;
            parts = from switch { "game" => game.Read(found[key]), "steam" => steam!.Read(foundSteam[key]), _ => past[(from, key)]! };
            if (from != "game" && key.Type == ResourceTypes.Material) parts = InGameLayout(key, parts);
            return read[(key, from)] = parts;
        }
        // A material from Steam's newer build, in the layout of its shader as the game copy has it (the shader's parameters
        // can change between builds); a material whose shader the game copy lacks stays as it is.
        ResourceParts InGameLayout(ResourceKey key, ResourceParts parts)
        {
            if (parts.Main.Length < 0x20 || BitConverter.ToUInt64(parts.Main, 0x18) is not (not 0 and var parent)) return parts;
            if (!parents.TryGetValue(parent, out var shader))
            {
                var at = game.Find([new(ResourceTypes.Material, parent)]);
                parents[parent] = shader = at.Count == 1 ? game.Read(at.Values.First()).Main : null;
            }
            if (shader == null) return parts;
            try { return parts with { Main = ResourceEdits.MaterialInLayout(parts.Main, shader) }; }
            catch (InvalidDataException error) { throw new InvalidDataException($"{key} (Steam): {error.Message}"); }
        }
        bool Has(ResourceKey key, string from) => from switch { "game" => found.ContainsKey(key), "steam" => foundSteam.ContainsKey(key), _ => past.GetValueOrDefault((from, key)) != null };
        // Has, looking up a game or Steam resource the spec does not name (a unit's animations) on first use.
        bool Fetch(ResourceKey key, string from)
        {
            if (Has(key, from) || from is not ("game" or "steam")) return Has(key, from);
            var (reader, into) = from == "game" ? (game, found) : (steam!, foundSteam);
            foreach (var (k, at) in reader.Find([key])) into[k] = at;
            return Has(key, from);
        }

        // A patch's resources: its includes, icons and copies, each key once.
        Dictionary<ResourceKey, ResourceParts> PatchResources(DataPatch patch, HashSet<ResourceKey> added)
        {
            var resources = new Dictionary<ResourceKey, ResourceParts>();
            foreach (var resource in patch.Resources)
                switch (resource)
                {
                    case IncludeResources include:
                        foreach (var id in include.Ids) AddResource(resources, include.Where, new(include.Type, id), Read(new(include.Type, id), From(include)));
                        break;
                    case IconResource icon:
                        foreach (var (key, parts) in IconImage.Family(File.ReadAllBytes(Path.Combine(modFolder, icon.Png)), Hash(icon.Name), icon.Prepare))
                        {
                            AddResource(resources, icon.Where, key, parts);
                            added.Add(key);
                        }
                        break;
                    case TextureResource texture:
                        AddTexture(resources, texture, added);
                        break;
                    case CopyResource copy:
                        AddCopy(resources, copy, added);
                        break;
                    case ModelResource model:
                        AddModel(resources, model, added);
                        break;
                    case SoundsResource sounds:
                        AddSounds(resources, sounds, added);
                        break;
                    case EditResource edit:
                        AddEdit(resources, edit, patch.Archives);
                        break;
                }
            foreach (var animations in patch.Resources.OfType<AnimationsResource>())
                AddAnimations(resources, animations, added);
            return resources;
        }
        // A game resource under its own key, so the patch takes its place; not in `added`: standing for the game's is its purpose.
        void AddEdit(Dictionary<ResourceKey, ResourceParts> resources, EditResource edit, IReadOnlyList<string> archives)
        {
            var key = new ResourceKey(edit.Type, edit.Id);
            AddResource(resources, edit.Where, key, EditedByAll(edit, EditBase(key, From(edit), archives), modFolder, layers, archives, notes));
        }
        // An edit of a game resource starts from the copy in the archive its patch replaces it in: packages carry their own
        // copies, and the first in name order (Find) can be an older one (a view with the resource keys of an earlier build,
        // whose edited copy lost the screen's icons). Without a copy there, the first.
        ResourceParts EditBase(ResourceKey key, string from, IReadOnlyList<string> archives)
        {
            if (from != "game" || archives.Count == 0) return Read(key, from);
            everyCopy ??= game.FindEvery(spec.Patches.SelectMany(p => p.Resources).OfType<EditResource>().Where(e => From(e) == "game")
                .Select(e => new ResourceKey(e.Type, e.Id)));
            var copies = everyCopy.GetValueOrDefault(key) ?? [];
            if (archives.Select(a => copies.FirstOrDefault(c => c.Archive == a)).FirstOrDefault(c => c != null) is not { } at || at == found[key]) return Read(key, from);
            var label = "game:" + at.Archive;
            if (read.TryGetValue((key, label), out var parts)) return parts;
            return read[(key, label)] = game.Read(at);
        }
        // A unit copy's own animations: its bones and state machine under the unit's name, its clips beside it, and the
        // unit pointed at them (header +0x08 bones, +0x20 state machine).
        void AddAnimations(Dictionary<ResourceKey, ResourceParts> resources, AnimationsResource a, HashSet<ResourceKey> added)
        {
            var name = Hash(a.Unit);
            var unitKey = new ResourceKey(ResourceTypes.Unit, name);
            if (!resources.TryGetValue(unitKey, out var unit))
                throw new InvalidDataException($"{a.Where}: unit {a.Unit} is not a unit copy in this patch; copy a unit under that name first.");
            AnimationSet.Built set;
            try { set = AnimationSet.Build(File.ReadAllText(Path.Combine(modFolder, a.File)), a.Unit, AnimationSet.UnitJoints(unit.Main)); }
            catch (Exception error) when (error is InvalidDataException or System.Text.Json.JsonException) { throw new InvalidDataException($"{a.Where} ({a.File}): {error.Message}"); }
            var main = unit.Main.ToArray();
            BitConverter.TryWriteBytes(main.AsSpan(0x08), name);
            BitConverter.TryWriteBytes(main.AsSpan(0x20), name);
            resources[unitKey] = unit with { Main = main };
            void Add(ResourceKey key, byte[] data)
            {
                AddResource(resources, a.Where, key, new(data, [], []));
                added.Add(key);
            }
            Add(new(ResourceTypes.Bones, name), set.Bones);
            Add(new(ResourceTypes.StateMachine, name), set.Machine);
            foreach (var (clip, data) in set.Clips) Add(new(ResourceTypes.Animation, Hash(AnimationSet.ClipName(a.Unit, clip))), data);
        }

        // A copy under its own name, edited, and a unit copy's physics under that name too.
        void AddCopy(Dictionary<ResourceKey, ResourceParts> resources, CopyResource copy, HashSet<ResourceKey> added)
        {
            var copied = new ResourceKey(copy.Type, Hash(copy.Name));
            try { if (copy.Lut is { } lut) copy = copy with { Lut = lut.WithLayers(LayerNumber) }; }
            catch (InvalidDataException error) { throw new InvalidDataException($"{copy.Where}.lut: {error.Message}"); }
            try { AddResource(resources, copy.Where, copied, Edit(copy, Read(new(copy.Type, copy.From), From(copy)), modFolder)); }
            catch (InvalidDataException error) when (!error.Message.StartsWith(copy.Where, StringComparison.Ordinal))
            {
                throw new InvalidDataException($"{copy.Where} ({ResourceTypes.Describe(copy.Type)} 0x{copy.From:X16}): {error.Message}");
            }
            added.Add(copied);
            CarryMovedBones(resources, copy, copied, added);
            var physics = new ResourceKey(ResourceTypes.Physics, copy.From);
            if (copy.Type == ResourceTypes.Unit && copy.Physics is { } own)
            {
                var parts = OwnPhysics(own, copy.From, physics, From(copy), $"{copy.Where}.physics");
                var named = new ResourceKey(ResourceTypes.Physics, copied.Name);
                AddResource(resources, copy.Where, named, RenamePhysics(parts, copy.From, copied.Name));
                added.Add(named);
            }
            else if (copy.Type == ResourceTypes.Unit && Has(physics, From(copy)))
            {
                var named = new ResourceKey(ResourceTypes.Physics, copied.Name);
                AddResource(resources, copy.Where, named, RenamePhysics(Read(physics, From(copy)), copy.From, copied.Name));
                added.Add(named);
            }
        }

        // The base's clips hold the rest pose of every joint they animate, so a moved one (a tank gun's elevation) would be
        // drawn where they put it. The copy gets the base's animations under its own name, those joints' positions shifted.
        void CarryMovedBones(Dictionary<ResourceKey, ResourceParts> resources, CopyResource copy, ResourceKey copied, HashSet<ResourceKey> added)
        {
            if (copy.Type != ResourceTypes.Unit || copy.ClipJoints == null || spec.Patches.SelectMany(p => p.Resources).OfType<AnimationsResource>().Any(a => a.Unit == copy.Name)) return;
            try { CarryClips(resources, copy, copied, added); }
            catch (InvalidDataException error) { throw new InvalidDataException($"{copy.Where}.joints: {error.Message}"); }
        }
        void CarryClips(Dictionary<ResourceKey, ResourceParts> resources, CopyResource copy, ResourceKey copied, HashSet<ResourceKey> added)
        {
            var baseMain = Read(new(ResourceTypes.Unit, copy.From), From(copy)).Main;
            ulong bonesId = BitConverter.ToUInt64(baseMain, 0x08), machineId = BitConverter.ToUInt64(baseMain, 0x20);
            var bonesKey = new ResourceKey(ResourceTypes.Bones, bonesId);
            var machineKey = new ResourceKey(ResourceTypes.StateMachine, machineId);
            if (bonesId == 0 || machineId == 0 || !Fetch(bonesKey, From(copy)) || !Fetch(machineKey, From(copy)))
                throw new InvalidDataException("clips: the base unit has no animations.");
            var bonesData = Read(bonesKey, From(copy)).Main;
            var names = AnimationBones.Read(bonesData).Names;
            var main = resources[copied].Main.ToArray();
            var shifts = ClipShifts(copy.ClipJoints!, names, baseMain, main);
            if (shifts.Count == 0) return;
            var name = copied.Name;
            var machine = AnimationStateMachine.Read(Read(machineKey, From(copy)).Main);
            var renamed = machine.Layers.SelectMany(l => l.States).SelectMany(s => s.Clips).Distinct()
                .ToDictionary(c => c, c => Hash(AnimationSet.ClipName(copy.Name, $"{c:x16}")));
            void Add(ResourceKey key, byte[] data)
            {
                AddResource(resources, copy.Where, key, new(data, [], []));
                added.Add(key);
            }
            foreach (var (from, to) in renamed)
                if (!Fetch(new(ResourceTypes.Animation, from), From(copy))) throw new InvalidDataException($"the base's clip 0x{from:X16} was not found.");
            foreach (var (from, to) in renamed)
                Add(new(ResourceTypes.Animation, to), AnimationClip.Write(AnimationClip.Shift(AnimationClip.Read(Read(new(ResourceTypes.Animation, from), From(copy)).Main), shifts)));
            machine = machine with { Layers = [.. machine.Layers.Select(l => l with { States = [.. l.States.Select(s => s with { Clips = [.. s.Clips.Select(c => renamed[c])] })] })] };
            Add(new(ResourceTypes.Bones, name), bonesData);
            Add(new(ResourceTypes.StateMachine, name), AnimationStateMachine.Write(machine));
            BitConverter.TryWriteBytes(main.AsSpan(0x08), name);
            BitConverter.TryWriteBytes(main.AsSpan(0x20), name);
            resources[copied] = resources[copied] with { Main = main };
        }

        // A model's own clips on a game unit's animations (ModelClips): its bones, state machine and clips under its name.
        void AddModelClips(Dictionary<ResourceKey, ResourceParts> resources, ModelResource model, ClipsSpec clips, ulong name,
            UnitWriter.Model unit, IReadOnlyList<Gltf.Animation> animations, HashSet<ResourceKey> added)
        {
            var of = model.AnimationsFrom!.Value;
            var unitKey = new ResourceKey(ResourceTypes.Unit, of);
            if (!Fetch(unitKey, "game")) throw new InvalidDataException($"\"animationsFrom\" names a game unit here (one that plays the rig, not the rig's own id): there is no unit 0x{of:X16}.");
            var baseMain = Read(unitKey, "game").Main;
            // the ids in the unit's header, not its name: units may share a rig
            ulong bonesId = BitConverter.ToUInt64(baseMain, 0x08), machineId = BitConverter.ToUInt64(baseMain, 0x20);
            var bonesKey = new ResourceKey(ResourceTypes.Bones, bonesId);
            var machineKey = new ResourceKey(ResourceTypes.StateMachine, machineId);
            if (bonesId == 0 || machineId == 0 || !Fetch(bonesKey, "game") || !Fetch(machineKey, "game"))
                throw new InvalidDataException($"unit 0x{of:X16} has no animations.");
            var machine = Read(machineKey, "game").Main;
            var ids = ModelClips.States(machine).SelectMany(s => s.Clips).Select(c => c.Clip).Distinct().ToList();
            var sought = ids.Select(c => new ResourceKey(ResourceTypes.Animation, c)).Where(k => !Has(k, "game")).ToList();
            if (sought.Count > 0)
                foreach (var (k, at) in game.Find(sought)) found[k] = at;
            var data = ids.ToDictionary(c => c, c => Read(new(ResourceTypes.Animation, c), "game").Main);

            var parts = resources[new(ResourceTypes.Unit, name)];
            var main = parts.Main.ToArray();
            var built = ModelClips.Build(model.Name, clips, unit, main, new(baseMain, Read(bonesKey, "game").Main, machine, data), animations);
            void Add(ResourceKey key, byte[] bytes)
            {
                AddResource(resources, model.Where, key, new(bytes, [], []));
                added.Add(key);
            }
            foreach (var (id, bytes) in built.Clips) Add(new(ResourceTypes.Animation, id), bytes);
            Add(new(ResourceTypes.Bones, name), built.Bones);
            Add(new(ResourceTypes.StateMachine, name), built.Machine);
        }

        void AddTexture(Dictionary<ResourceKey, ResourceParts> resources, TextureResource texture, HashSet<ResourceKey> added)
        {
            var key = new ResourceKey(ResourceTypes.Texture, Hash(texture.Name));
            ResourceParts parts;
            try { parts = TextureImage.Build([.. texture.Pngs.Select(p => File.ReadAllBytes(Path.Combine(modFolder, p)))], texture.Format, texture.Category); }
            catch (InvalidDataException error) { throw new InvalidDataException($"{texture.Where} ({texture.Pngs[0]}): {error.Message}"); }
            AddResource(resources, texture.Where, key, parts);
            added.Add(key);
        }

        // A sound bank and its dependency resource under the bank's name; its mixer comes from the player's game bank.
        void AddSounds(Dictionary<ResourceKey, ResourceParts> resources, SoundsResource sounds, HashSet<ResourceKey> added)
        {
            var mixerBank = Read(new(ResourceTypes.WwiseBank, sounds.MixerBank), "game").Main;
            (byte[] Bank, byte[] Dependency) built;
            try { built = SoundBank.Build(sounds.Name, [.. sounds.Sounds.Select(Sound)], mixerBank, sounds.Mixer); }
            catch (InvalidDataException error) { throw new InvalidDataException($"{sounds.Where}: {error.Message}"); }
            foreach (var (type, data) in new[] { (ResourceTypes.WwiseBank, built.Bank), (ResourceTypes.WwiseDependency, built.Dependency) })
            {
                var key = new ResourceKey(type, Hash(sounds.Name));
                AddResource(resources, sounds.Where, key, new(data, [], []));
                added.Add(key);
            }

            SoundBank.Sound Sound(SoundFile s)
            {
                var wavs = s.Wavs.Select(w => File.ReadAllBytes(Path.Combine(modFolder, w))).ToList();
                return new(s.Event, wavs[0], s.Gain, s.Stops, s.Loop, s.Plays, s.Curves) { Others = wavs[1..] };
            }
        }

        // A unit written from the mod's glTF model, and the physics of the game unit it names under its name.
        void AddModel(Dictionary<ResourceKey, ResourceParts> resources, ModelResource model, HashSet<ResourceKey> added)
        {
            var key = new ResourceKey(ResourceTypes.Unit, Hash(model.Name));
            // with its own clips the unit's bones and state machine are its own, written below; else it plays the game unit's
            var animated = model.AnimationsFrom is { } of && model.Clips == null ? GameRig(of, model.Where) : null;
            var (written, unit, animations) = BuildModel(model, modFolder, animated);
            AddResource(resources, model.Where, key, written);
            added.Add(key);
            if (model.Clips is { } clips)
                try { AddModelClips(resources, model, clips, key.Name, unit, animations, added); }
                catch (InvalidDataException error) { throw new InvalidDataException($"{model.Where}.clips: {error.Message}"); }
            if (model.Ragdoll is { } ragdollOf)
            {
                var ownRagdoll = new ResourceKey(ResourceTypes.RagdollProfile, key.Name);
                AddResource(resources, model.Where, ownRagdoll, RenameRagdoll(Read(new(ResourceTypes.RagdollProfile, ragdollOf), "game"), ragdollOf, key.Name, model.Where));
                added.Add(ownRagdoll);
            }
            if (model.Physics is not { } from) return;
            var physics = new ResourceKey(ResourceTypes.Physics, from);
            if (model.OwnPhysics == null && !Has(physics, "game")) throw new InvalidDataException($"{model.Where}: unit 0x{from:X16} has no physics in the game data.");
            var parts = model.OwnPhysics is { } own ? OwnPhysics(own, from, physics, "game", $"{model.Where}.physics") : Read(physics, "game");
            var named = new ResourceKey(ResourceTypes.Physics, key.Name);
            AddResource(resources, model.Where, named, RenamePhysics(parts, from, key.Name));
            added.Add(named);
        }

        // A game unit with the bones and the state machine its header names: units may share a rig.
        PlayedRig GameRig(ulong of, string where)
        {
            var main = Read(new(ResourceTypes.Unit, of), "game").Main;
            ulong bones = BitConverter.ToUInt64(main, 0x08), machine = BitConverter.ToUInt64(main, 0x20);
            if (bones == 0 || machine == 0 || !Fetch(new(ResourceTypes.Bones, bones), "game") || !Fetch(new(ResourceTypes.StateMachine, machine), "game"))
                throw new InvalidDataException($"{where}: unit 0x{of:X16} has no animations.");
            return new(main, Read(new(ResourceTypes.Bones, bones), "game").Main, bones, machine);
        }

        // Physics of a unit's own (a copy's or a model's): a file made from `from`'s physics, or edits on that physics.
        ResourceParts OwnPhysics(PhysicsSpec own, ulong from, ResourceKey physics, string source, string where)
        {
            try
            {
                if (own.File is { } file) return new(PhysicsEdits.Check(File.ReadAllBytes(Path.Combine(modFolder, file)), from, file), [], []);
                if (!Has(physics, source)) throw new InvalidDataException($"unit 0x{from:X16} has no physics to edit.");
                var read = Read(physics, source);
                return read with { Main = PhysicsEdits.Apply(read.Main, own.Bytes) };
            }
            catch (InvalidDataException error) { throw new InvalidDataException($"{where}: {error.Message}"); }
        }

        // A patch of another mod's resources, one archive for each bundle that mod ships any of them in; each resource only
        // where the mod ships it, edited from that copy.
        List<(IReadOnlyList<string> Archives, bool Whole, byte[] Archive, byte[] Gpu, byte[] Stream)> ModPatch(DataPatch patch, ModPatches source)
        {
            var bundles = new SortedDictionary<string, Dictionary<ResourceKey, ResourceParts>>(StringComparer.Ordinal);
            foreach (var edit in patch.Resources.Cast<EditResource>())
            {
                var key = new ResourceKey(edit.Type, edit.Id);
                var copies = source.Find(key);
                if (copies.Count == 0) throw new InvalidDataException($"{edit.Where}: {source.Id} does not ship {key}.");
                foreach (var (bundle, parts) in copies)
                {
                    if (!bundles.TryGetValue(bundle, out var resources)) bundles[bundle] = resources = [];
                    AddResource(resources, edit.Where, key, Edited(edit, parts, modFolder));
                }
            }
            return [.. bundles.Select(b =>
            {
                var (archive, gpu, stream) = ResourceArchive.Write(b.Value);
                return ((IReadOnlyList<string>)[b.Key], false, archive, gpu, stream);
            })];
        }

        var after = new Dictionary<string, List<(IReadOnlyList<string> Archives, bool Whole, byte[] Archive, byte[] Gpu, byte[] Stream)>>(StringComparer.Ordinal);
        // Left out whole, with the reason in notes, when it cannot be built: the rest of the spec does not wait on another mod.
        void AddModPatch(int p, DataPatch patch, string id)
        {
            if (mods?.GetValueOrDefault(id) is not { } source) { notes?.Add($"patches[{p}] is left out: {id} is not enabled."); return; }
            try
            {
                var archives = ModPatch(patch, source);
                if (!after.TryGetValue(id, out var list)) after[id] = list = [];
                list.AddRange(archives);
            }
            catch (Exception error) when (error is InvalidDataException or IOException) { notes?.Add($"patches[{p}] is left out: {error.Message}"); }
        }

        // A named layer's number on this machine: the game texture's own layers, then the stack's before it.
        var gameLayers = new Dictionary<ulong, int>();
        int LayerNumber(string name)
        {
            var (texture, stacked) = layers.Find(name);
            if (!gameLayers.TryGetValue(texture, out var count))
            {
                var at = game.Find([new(ResourceTypes.Texture, texture)]);
                if (at.Count == 0) throw new InvalidDataException($"layer \"{name}\" is added to texture 0x{texture:X16}, which is not in the game data.");
                gameLayers[texture] = count = TextureImage.LayerCount(game.Read(at.Values.First()).Main);
            }
            return count + stacked;
        }

        var built = new List<(IReadOnlyList<string> Archives, bool Whole, byte[] Archive, byte[] Gpu, byte[] Stream)>();
        var added = new HashSet<ResourceKey>();
        var kept = session?.Kept ?? new Dictionary<string, string>();
        for (var p = 0; p < spec.Patches.Count; p++)
        {
            var patch = spec.Patches[p];
            if (patch.Package is { } same && kept.ContainsKey(PackageFile(same))) continue;
            if (patch.Mod is { } id) { AddModPatch(p, patch, id); continue; }
            var (archive, gpu, stream) = ResourceArchive.Write(PatchResources(patch, added));
            built.Add((patch.Package is { } package ? [PackageFile(package)] : patch.Archives, patch.Package != null, archive, gpu, stream));
        }
        var shipped = spec.Patches.Select(p => p.Package).OfType<ModDataPackage>().Where(p => game.HasArchive(PackageFile(p))).Select(p => p.Name).ToList();
        if (shipped.Count > 0) throw new InvalidDataException("these packages' ids are archives of the game; name them otherwise: " + string.Join(", ", shipped) + ".");
        // What a mod adds has a name of its own: a copy or icon may not stand in for one of the game's resources.
        var taken = game.Find(added).Keys.Select(k => k.ToString()).Order(StringComparer.Ordinal).ToList();
        if (taken.Count > 0) throw new InvalidDataException("these names are the game's own resources; give them names of the mod's: " + string.Join(", ", taken) + ".");
        var files = WriteFiles(output, built);
        files.AddRange(KeptPackages.Place(kept, output));
        foreach (var (id, archives) in after)
            files.AddRange(WriteFiles(Path.Combine(output, AfterFolder, id), archives).Select(f => $"{AfterFolder}/{id}/{f}"));
        return files;
    }

    // A game resource with every mod's edits of it, in load order: whichever mod's copy the game loads holds them all. This
    // mod's stand in any case. Another's that does not fit on those before it (both change one place) is left out, with a
    // note; where this mod's does not fit on the others, its own stands alone and the later mod's copy wins.
    static ResourceParts EditedByAll(EditResource edit, ResourceParts game, string modFolder, LayerStack layers, IReadOnlyList<string> archives, List<string>? notes)
    {
        var all = layers.EditsIn(new(edit.Type, edit.Id), archives);
        ResourceParts Alone() => Edited(edit, game, modFolder, layers.For(edit.Id), layers.Self);
        if (edit.Mod != null || all.All(e => e.Mod == layers.Self)) return Alone();
        var made = game;
        // added layers alone are the stack's, below
        var steps = all.Select(e => (e.Mod, e.Folder, Edit: e.Mod == layers.Self ? edit : e.Resource))
            .Where(s => s.Edit.Layers == null || s.Edit.Replaced != null);
        foreach (var (mod, folder, step) in steps)
        {
            try { made = Edited(step with { Layers = null }, made, folder, pinned: game); }
            catch (Exception error) when (error is InvalidDataException or IOException)
            {
                if (mod == layers.Self) { notes?.Add($"{edit.Where}: it does not fit on the other mods' edits of the same resource, so this mod's stand without them: {error.Message}"); return Alone(); }
                notes?.Add($"{edit.Where}: {mod}'s edit of the same resource is left out of this mod's: {error.Message}");
            }
        }
        return layers.For(edit.Id).Count == 0 ? made
            : Edited(new EditResource(edit.Where, edit.Type, edit.Id, [], [], null, []), made, modFolder, layers.For(edit.Id), layers.Self);
    }

    // An edit applied to the resource it edits (the game's, or another mod's copy). stacked: the session's layers on a game
    // texture (LayerStack); without them, the edit's own. pinned: the game's own resource, where source has other edits.
    static ResourceParts Edited(EditResource edit, ResourceParts source, string modFolder, IReadOnlyList<LayerStack.Layer>? stacked = null, string self = "",
        ResourceParts? pinned = null)
    {
        if (edit.Layers != null || edit.Replaced != null)
        {
            var layers = stacked is { Count: > 0 } ? stacked : [.. (edit.Layers ?? []).Select(p => new LayerStack.Layer(self, modFolder, p))];
            try
            {
                return TextureImage.EditLayers(source, [.. layers.Select(l => File.ReadAllBytes(Path.Combine(l.Folder, l.Png)))],
                    (edit.Replaced ?? new Dictionary<int, string>()).ToDictionary(r => r.Key, r => File.ReadAllBytes(Path.Combine(modFolder, r.Value))));
            }
            catch (InvalidDataException error)
            {
                var mods = string.Join(", ", layers.Select(l => l.Mod).Where(m => m.Length > 0 && m != self).Distinct());
                throw new InvalidDataException($"{edit.Where} (texture 0x{edit.Id:X16}{(mods.Length > 0 ? ", with the layers of " + mods : "")}): {error.Message}");
            }
        }
        if (edit.Slots != null || edit.EditsMeshes)
        {
            try { return EditUnit(source, edit); }
            catch (InvalidDataException error) { throw new InvalidDataException($"{edit.Where} (unit 0x{edit.Id:X16}): {error.Message}"); }
        }
        if (edit.Xaml != null)
        {
            try { return source with { Main = XamlText.Insert(source.Main, edit.Xaml) }; }
            catch (InvalidDataException error) { throw new InvalidDataException($"{edit.Where} (xaml 0x{edit.Id:X16}): {error.Message}"); }
        }
        try
        {
            ShaderSplice.Pinned((pinned ?? source).Gpu, edit.Gpu);
            return source with { Main = ResourceEdits.SetBytes(source.Main, edit.Bytes), Gpu = ShaderSplice.EditBytes(ShaderSplice.EditStages(source.Gpu, edit.Stages), [.. edit.Bytes.Where(b => !b.Main)]) };
        }
        catch (InvalidDataException error) when (!error.Message.StartsWith(edit.Where, StringComparison.Ordinal))
        {
            throw new InvalidDataException($"{edit.Where} ({ResourceTypes.Describe(edit.Type)} 0x{edit.Id:X16}): {error.Message}");
        }
    }

    // Where each resource the spec reads is, in the game copy and in Steam's install. Every missing one is reported
    // together; nothing is read until all are found.
    static (Dictionary<ResourceKey, GameDataReader.Location> Game, Dictionary<ResourceKey, GameDataReader.Location> Steam) FindSources(DataSpec spec,
        GameDataReader game, GameDataReader? steam)
    {
        HashSet<ResourceKey> Sources(bool fromSteam) => spec.Patches.SelectMany(p => p.Resources).Where(r => r.Build == null && r.Mod == null && r.Steam == fromSteam).SelectMany(r => r switch
        {
            // a unit copy's physics too, if it has one: the engine finds a unit's physics by the unit's name (its header names
            // its bones and state machine), so a copy without it gets a default body (a sentry: a huge box, and no aim)
            CopyResource copy => copy.Type == ResourceTypes.Unit ? [new ResourceKey(copy.Type, copy.From), new ResourceKey(ResourceTypes.Physics, copy.From)]
                : [new ResourceKey(copy.Type, copy.From)],
            IncludeResources include => include.Ids.Select(id => new ResourceKey(include.Type, id)),
            ModelResource model => ModelSources(model),
            SoundsResource sounds => [new ResourceKey(ResourceTypes.WwiseBank, sounds.MixerBank)],
            EditResource edit => [new ResourceKey(edit.Type, edit.Id)],
            _ => []
        }).ToHashSet();
        // a unit's physics may be missing, unlike physics the spec names itself
        var named = spec.Patches.SelectMany(p => p.Resources).Where(r => r.Build == null && r.Mod == null).SelectMany(r => r switch
        {
            CopyResource copy => [(copy.Steam, new ResourceKey(copy.Type, copy.From))],
            IncludeResources include => include.Ids.Select(id => (include.Steam, new ResourceKey(include.Type, id))),
            EditResource edit => [(edit.Steam, new ResourceKey(edit.Type, edit.Id))],
            _ => Enumerable.Empty<(bool, ResourceKey)>(),
        }).ToHashSet();
        bool Needed(ResourceKey key, bool fromSteam) => key.Type != ResourceTypes.Physics || named.Contains((fromSteam, key));
        var gameSources = Sources(false);
        var steamSources = Sources(true);
        var found = game.Find(gameSources);
        var foundSteam = steam?.Find(steamSources) ?? [];
        var missing = gameSources.Where(k => !found.ContainsKey(k) && Needed(k, false)).Select(k => k.ToString())
            .Concat(steamSources.Where(k => !foundSteam.ContainsKey(k) && Needed(k, true)).Select(k => $"{k} (Steam)"))
            .Order(StringComparer.Ordinal).ToList();
        if (missing.Count > 0) throw new InvalidDataException("not in the game data: " + string.Join(", ", missing) + ".");
        // An include from Steam stands under its own name, so it may not replace a resource the game copy has (that one's
        // bytes can differ between the builds): such a resource is included from the game.
        var steamIncludes = spec.Patches.SelectMany(p => p.Resources).OfType<IncludeResources>().Where(i => i.Steam)
            .SelectMany(i => i.Ids.Select(id => new ResourceKey(i.Type, id)));
        var shadowed = game.Find(steamIncludes).Keys.Select(k => k.ToString()).Order(StringComparer.Ordinal).ToList();
        if (shadowed.Count > 0) throw new InvalidDataException("the game copy has these already; include them from the game, not Steam: " + string.Join(", ", shadowed) + ".");
        var archives = spec.Patches.SelectMany(p => p.Archives).Distinct().Where(a => !game.HasArchive(a)).ToList();
        if (archives.Count > 0) throw new InvalidDataException("the game has no archive " + string.Join(", ", archives) + ".");
        return (found, foundSteam);
    }

    // The resources the spec takes from past builds, from the mod's folder (BuildResources), by build and key: null for one
    // that build does not have (a unit's physics only; any other is reported missing). An include from a past build must
    // be new to the game copy, as one from Steam must.
    static Dictionary<(string Build, ResourceKey Key), ResourceParts?> PastSources(DataSpec spec, string modFolder, GameDataReader game)
    {
        var past = new Dictionary<(string, ResourceKey), ResourceParts?>();
        var missing = new List<string>();
        foreach (var (build, keys) in BuildResources.Wanted(spec))
            foreach (var key in keys)
            {
                var parts = BuildResources.Read(modFolder, build, key);
                past[(build, key)] = parts;
                if (parts == null && key.Type != ResourceTypes.Physics) missing.Add($"{key} (build {build})");
            }
        if (missing.Count > 0) throw new InvalidDataException("not in the build named: " + string.Join(", ", missing.Order(StringComparer.Ordinal)) + ".");
        var includes = spec.Patches.SelectMany(p => p.Resources).OfType<IncludeResources>().Where(i => i.Build != null)
            .SelectMany(i => i.Ids.Select(id => new ResourceKey(i.Type, id)));
        var shadowed = game.Find(includes).Keys.Select(k => k.ToString()).Order(StringComparer.Ordinal).ToList();
        if (shadowed.Count > 0) throw new InvalidDataException("the game copy has these already; include them from the game, not a past build: " + string.Join(", ", shadowed) + ".");
        return past;
    }

    // Each followed bone's move in its parent's space, by its index in the clips.
    static Dictionary<int, double[]> ClipShifts(IReadOnlySet<string> follow, IReadOnlyList<string> names, byte[] baseMain, byte[] main)
    {
        if (follow.FirstOrDefault(j => !names.Any(n => AnimationBones.Thin(n) == UnitJoints.Hash(j))) is { } loose)
            throw new InvalidDataException($"{loose}.clips: the base's clips do not move {loose}.");
        var hashes = follow.Select(UnitJoints.Hash).ToHashSet();
        var (before, after) = (UnitJoints.LocalTranslations(baseMain), UnitJoints.LocalTranslations(main));
        var shifts = new Dictionary<int, double[]>();
        for (var b = 0; b < names.Count; b++)
        {
            var hash = AnimationBones.Thin(names[b]);
            if (!hashes.Contains(hash) || !before.TryGetValue(hash, out var was) || !after.TryGetValue(hash, out var now)) continue;
            double[] d = [now[0] - was[0], now[1] - was[1], now[2] - was[2]];
            if (d.Any(x => Math.Abs(x) > 1e-5)) shifts[b] = d;
        }
        return shifts;
    }

    // A resource into a patch; a key it has already must come with the same bytes.
    // What a model reads from the game: the physics it names (its absence is reported by the model) and the bones and
    // state machine of the unit whose animations it plays.
    static IEnumerable<ResourceKey> ModelSources(ModelResource model)
    {
        if (model.Physics is { } physics) yield return new(ResourceTypes.Physics, physics);
        if (model.Ragdoll is { } ragdoll) yield return new(ResourceTypes.RagdollProfile, ragdoll);
        if (model.AnimationsFrom is not { } of) yield break;
        yield return new(ResourceTypes.Unit, of);   // its header names what else is read
    }

    sealed record PlayedRig(byte[] Unit, byte[] Bones, ulong BonesId, ulong MachineId);

    // A model's unit; a mistake in the file is reported with the resource and the file.
    static (ResourceParts Parts, UnitWriter.Model Unit, IReadOnlyList<Gltf.Animation> Animations) BuildModel(ModelResource model, string modFolder, PlayedRig? animated)
    {
        try
        {
            var dir = Path.GetDirectoryName(model.File) ?? "";
            var file = File.ReadAllBytes(Path.Combine(modFolder, model.File));
            byte[] Buffer(string uri) => DataSpecs.InModFolder(Path.Combine(dir, uri).Replace('\\', '/'))
                ? File.ReadAllBytes(Path.Combine(modFolder, dir, uri)) : throw new InvalidDataException($"buffer {uri} is outside the mod folder.");
            var nodes = Gltf.Read(file, Buffer);
            var (bones, machine) = model.Clips != null ? (Hash(model.Name), Hash(model.Name)) : (animated?.BonesId ?? 0, animated?.MachineId ?? 0);
            var unit = ModelUnit.Build(nodes, model.Materials, model.LodSizes, bones, machine) with { CullMargin = model.CullMargin, Tiles = model.Tiles };
            if (animated is { } a) ModelUnit.CheckAnimations(unit, a.Unit, a.Bones);
            var (main, gpu) = UnitWriter.Write(unit);
            var clips = model.Clips == null ? [] : model.Clips.File is not { } other ? Gltf.ReadAnimations(file, Buffer)
                : ReadClips(modFolder, other);
            return (new(main, gpu, []), unit, clips);
        }
        catch (Exception error) when (error is InvalidDataException or System.Text.Json.JsonException or KeyNotFoundException or InvalidOperationException or FormatException
            or ArgumentOutOfRangeException or IndexOutOfRangeException or IOException)
        {
            throw new InvalidDataException($"{model.Where} ({model.File}): {error.Message}");
        }
    }

    // The animations of a glTF file of the mod's, its buffers beside it.
    static List<Gltf.Animation> ReadClips(string modFolder, string file)
    {
        var dir = Path.GetDirectoryName(file) ?? "";
        return Gltf.ReadAnimations(File.ReadAllBytes(Path.Combine(modFolder, file)), uri =>
            DataSpecs.InModFolder(Path.Combine(dir, uri).Replace('\\', '/')) ? File.ReadAllBytes(Path.Combine(modFolder, dir, uri)) : throw new InvalidDataException($"buffer {uri} is outside the mod folder."));
    }

    static void AddResource(Dictionary<ResourceKey, ResourceParts> resources, string where, ResourceKey key, ResourceParts parts)
    {
        if (resources.TryGetValue(key, out var other) && !(other.Main.AsSpan().SequenceEqual(parts.Main)
            && other.Gpu.AsSpan().SequenceEqual(parts.Gpu) && other.Stream.AsSpan().SequenceEqual(parts.Stream)))
            throw new InvalidDataException($"{where}: the patch already has a different {key}.");
        resources[key] = parts;
    }

    // A package's archive: data/<its id>, as the game names its own loose archives.
    public static string PackageFile(ModDataPackage package) => package.Id.ToString("x16", System.Globalization.CultureInfo.InvariantCulture);

    // Each patch written for each archive it names, numbered per archive in the spec's order, and each package as its
    // whole archive: the file names.
    static List<string> WriteFiles(string output, List<(IReadOnlyList<string> Archives, bool Whole, byte[] Archive, byte[] Gpu, byte[] Stream)> built)
    {
        Directory.CreateDirectory(output);
        var files = new List<string>();
        var next = new Dictionary<string, int>(StringComparer.Ordinal);
        foreach (var (targets, whole, archive, gpu, stream) in built)
            foreach (var target in targets)
            {
                var name = whole ? target : $"{target}.patch_{next.GetValueOrDefault(target)}";
                next[target] = next.GetValueOrDefault(target) + 1;
                File.WriteAllBytes(Path.Combine(output, name), archive);
                File.WriteAllBytes(Path.Combine(output, name + ".gpu_resources"), gpu);
                files.AddRange([name, name + ".gpu_resources"]);
                if (stream.Length == 0 && !whole) continue; /* a package's archive always has one: the engine crashes when it cannot open it */
                File.WriteAllBytes(Path.Combine(output, name + ".stream"), stream);
                files.Add(name + ".stream");
            }
        return files;
    }

    // A unit's physics for its copy: the copy's name where the base's stands (a sentry with the base's name there gets no
    // bodies at all: no aim, and a default field for collision).
    // A ragdoll profile names its unit after its type and again in its header and in each body (the Maxigun's feed belt:
    // 16 times), and the engine pairs them by that name. Every aligned copy of the name becomes the model's.
    static ResourceParts RenameRagdoll(ResourceParts source, ulong from, ulong to, string where)
    {
        var main = source.Main.ToArray();
        if (main.Length < 0x30 || BitConverter.ToUInt64(main, 0) != ResourceTypes.RagdollProfile || BitConverter.ToUInt64(main, 0x08) != from)
            throw new InvalidDataException($"{where}: the ragdoll profile of 0x{from:X16} is not laid out as reviewed (type, then its unit's name).");
        for (var at = 0; at + 8 <= main.Length; at += 8)
            if (BitConverter.ToUInt64(main, at) == from) BitConverter.TryWriteBytes(main.AsSpan(at), to);
        return new(main, source.Gpu, source.Stream);
    }

    static ResourceParts RenamePhysics(ResourceParts source, ulong from, ulong to)
    {
        var main = source.Main.ToArray();
        if (main.Length < 0x48 || BitConverter.ToUInt64(main, 0) != ResourceTypes.Physics || BitConverter.ToUInt64(main, 0x08) != from)
            throw new InvalidDataException($"the physics of 0x{from:X16} is not laid out as reviewed (type, then its unit's name).");
        foreach (var at in PhysicsNames)
            if (BitConverter.ToUInt64(main, at) == from) BitConverter.TryWriteBytes(main.AsSpan(at), to);
        return new(main, source.Gpu, source.Stream);
    }

    static ResourceParts Edit(CopyResource copy, ResourceParts source, string modFolder)
    {
        var main = source.Main.ToArray();
        var gpu = source.Gpu;
        foreach (var (offset, value) in copy.Expect)
            if ((long)offset + 8 > main.Length || BitConverter.ToUInt64(main, offset) != value)
                throw new InvalidDataException($"0x{offset:X} does not hold 0x{value:X16}: not the resource the spec was written for.");
        foreach (var replace in copy.Replace) ResourceEdits.Replace(main, replace.From, replace.To, replace.At);
        if (copy.Curves is { } curves) EditCurves(main, curves);
        if (copy.Colours != null) ResourceEdits.SetMaterialColours(main, copy.Colours);
        if (copy.Textures != null) ResourceEdits.SetMaterialTextures(main, copy.Textures);
        if (copy.Lut != null) gpu = ResourceEdits.RecolourLut(main, gpu, copy.Lut);
        if (copy.Shaders is { Count: > 0 } shaders)
        {
            foreach (var shader in shaders) shader.Host?.Check(gpu);
            gpu = ShaderSplice.ApplyAll(gpu, shaders.Select(s => (s.Offset, File.ReadAllBytes(Path.Combine(modFolder, s.Dxbc)), s.Dxbc)).ToList());
            ShaderSplice.RenameMaterial(gpu, Hash(copy.Name));
            ShaderSplice.RenameTemplates(gpu, Hash(copy.Name));
        }
        gpu = Cut(main, gpu, source.Stream, copy); // before the joints move: its boxes are in the base's frames
        if (copy.Unit is { } unit) (main, gpu, _) = EditUnit(new(main, gpu, source.Stream), unit);
        if (copy.Joints is { } joints) UnitJoints.Move(main, joints, copy.JointParents, copy.JointTurns);
        return copy.Mesh is { } mesh ? ReplaceMesh(mesh, main, gpu, source.Stream, modFolder) : new(main, gpu, source.Stream);
    }

    static ResourceParts ReplaceMesh(MeshFile mesh, byte[] main, byte[] gpu, byte[] stream, string modFolder)
    {
        if (stream.Length != 0) throw new InvalidDataException("the model streams part of itself; HellForge cannot replace its mesh yet.");
        try
        {
            var obj = UnitMesh.ReadObj(File.ReadAllText(Path.Combine(modFolder, mesh.Obj)), mesh.Scale, mesh.YUp, mesh.Parts);
            if (mesh.DetailUv > 0) obj = UnitMesh.WithDetailUvs(obj, mesh.DetailUv);
            var (meshMain, meshGpu) = UnitMesh.Replace(main, gpu, obj, mesh.UnitSpace, mesh.CullMargin);
            return new(meshMain, meshGpu, stream);
        }
        catch (InvalidDataException error) { throw new InvalidDataException($"{mesh.Obj}: {error.Message}"); }
    }

    // A unit edit's slots, its erase, tiles, then its rig: erased triangles are gone before the rig sorts pieces into its boxes.
    static ResourceParts EditUnit(ResourceParts source, EditResource edit)
    {
        if (edit.Slots != null) source = source with { Main = UnitSlots.Rename(source.Main, edit.Slots) };
        if (!edit.EditsMeshes) return source;
        if (source.Stream.Length != 0) throw new InvalidDataException("the model streams part of itself; HellForge cannot edit its meshes yet.");
        var (main, gpu) = (source.Main, source.Gpu);
        if (edit.Erase != null)
        {
            (gpu, var taken) = UnitRig.Erase(main, gpu, edit.Erase);
            var none = Array.FindIndex(taken, t => t == 0);
            if (none >= 0) throw new InvalidDataException($"erase[{none}]'s box holds no whole triangle of the unit's meshes.");
        }
        if (edit.Tiles != null)
        {
            (gpu, var moved) = UnitTiles.Apply(main, gpu, edit.Tiles);
            var none = Array.FindIndex(moved, m => m == 0);
            if (none >= 0) throw new InvalidDataException($"tiles[{none}] moves no piece of the unit's meshes.");
        }
        if (edit.Rig != null)
        {
            (main, gpu, var moved) = UnitRig.Apply(main, gpu, edit.Rig);
            var empty = Array.FindIndex(moved, m => m == 0);
            if (empty >= 0) throw new InvalidDataException($"rig[{empty}]'s box holds no whole piece of the unit's meshes.");
        }
        return source with { Main = main, Gpu = gpu };
    }

    static byte[] Cut(byte[] main, byte[] gpu, byte[] stream, CopyResource copy)
    {
        if (copy.Cut == null && copy.Keep == null) return gpu;
        if (stream.Length != 0) throw new InvalidDataException("the model streams part of itself; HellForge cannot cut its meshes yet.");
        var (cut, keep) = (copy.Cut ?? [], copy.Keep ?? []);
        var (result, taken) = UnitRig.Cut(main, gpu, cut, keep);
        var empty = Array.FindIndex(taken, t => t == 0);
        if (empty < 0) return result;
        throw new InvalidDataException(empty < cut.Count ? $"cut[{empty}]'s box holds no whole piece of the unit's meshes."
            : $"keep[{empty - cut.Count}]'s box holds no whole piece of the unit's meshes.");
    }

    // The warm (or with match any, all) colour curve keys recoloured, as many as the spec says when it says.
    static void EditCurves(byte[] main, CurveEdit curves)
    {
        var recolour = curves.Preset == DataSpecs.WarmToBlue ? ResourceEdits.WarmToBlue : curves.Colour != null ? ResourceEdits.TowardsColour(curves.Colour) : null;
        var changed = ResourceEdits.RecolourCurves(main, recolour != null && curves.Brightness == 1 ? recolour : ResourceEdits.Brighter(recolour, curves.Brightness), curves.Any);
        if (changed == 0 || (curves.Keys is { } keys && changed != keys))
            throw new InvalidDataException($"{changed} {(curves.Any ? "" : "warm ")}colour curve keys found{(curves.Keys is { } k ? $", {k} expected" : "")}.");
    }

    static ulong Hash(string name) => EngineHash.Murmur64A(Encoding.UTF8.GetBytes(name));
}

// Generated mod data for sessions: <installation>/temp/mod-data/<mod id>/<key>/, built from the installation's game copy
// when a session stages mods and reused while the key holds. The key covers the builder version, the supported game build,
// the game's bundles.nxa (which changes with any game data), the spec and its input files; a mod's older keys are removed
// when a new one is built. The cache is outside the mod folder, so it is never zipped or shared with the mod and never
// counted in the modlist code (the spec is, with the builder version; ModCatalog.Digest). A spec that edits other mods'
// resources keys on those mods' patch files too (ModPatches.Stamp), so their new versions build it again.
public static class ModDataCache
{
    const string Record = "hellforge-data-build.json";

    public static string Folder(InstallLayout install) => Path.Combine(install.Temp, "mod-data");

    // The mods with their generated data (GeneratedData), and why any could not be built; those are left out. loaded: the
    // session's mods whose own patches a spec may edit (by default mods); a patch of one not among them is left out.
    public static (List<ModManifest> Mods, List<string> Problems) Prepare(InstallLayout install, IReadOnlyList<ModManifest> mods, Action<string>? log = null,
        IReadOnlyList<ModManifest>? loaded = null)
    {
        var ready = new List<ModManifest>();
        var problems = new List<string>();
        GameDataReader? game = null;
        var layers = Layers(loaded ?? mods);
        try
        {
            foreach (var mod in mods)
            {
                if (!mod.HasDataSpec) { ready.Add(mod); continue; }
                try
                {
                    var data = Ensure(install, mod, () => game ??= new GameDataReader(Path.Combine(install.Game, "data")), log, loaded ?? mods, layers);
                    // the mod loads; only those patches stay out, and the Mods page says why
                    problems.AddRange(data.Notes.Select(n => $"{mod.Archive ?? Path.GetFileName(mod.Folder)}: {n}"));
                    ready.Add(mod with { GeneratedData = data.Folder });
                }
                catch (Exception error) when (error is InvalidDataException or IOException or UnauthorizedAccessException or ArgumentException)
                {
                    problems.Add($"{mod.Archive ?? Path.GetFileName(mod.Folder)}: its data could not be built: {error.Message}");
                }
            }
        }
        finally { game?.Dispose(); }
        return (ready, problems);
    }

    // The layers the session's data mods add, in load order; a spec that does not load is reported when its mod is built.
    public static LayerStack Layers(IReadOnlyList<ModManifest> mods)
    {
        var specs = new List<(string, string, DataSpec)>();
        foreach (var mod in mods.Where(m => m.HasDataSpec))
            try { if (DataSpecs.Load(mod.Folder) is { } spec) specs.Add((mod.Id, mod.Folder, spec)); }
            catch (Exception error) when (error is InvalidDataException or IOException or UnauthorizedAccessException or JsonException) { }
        return LayerStack.Of(specs);
    }

    // The mods that stay in a live change but whose data must be sent again: those built with stacked layers' numbers, when
    // the change may move them. What a replaced version added is not known any more, so its data counts as layers.
    public static IReadOnlyList<string> Restacked(LiveModPlan plan)
    {
        static DataSpec? Spec(string folder, out bool known)
        {
            known = Directory.Exists(folder);
            try { return known ? DataSpecs.Load(folder) : null; }
            catch (Exception error) when (error is InvalidDataException or IOException or UnauthorizedAccessException or JsonException) { known = false; return null; }
        }
        static bool Adds(string folder) => Spec(folder, out var known) is { } spec ? LayerStack.Adds(spec) : !known;
        var moved = plan.Changes.Any(c => (c.Mod is { HasDataSpec: true } mod && Adds(mod.Folder)) ||
            (c.Was is { Data: true } was && (c.Action == LiveModAction.Replace || Adds(was.Folder))));
        // what a mod that leaves, comes or changes edits is in the others' copies too (a replaced version's edits that the new
        // one no longer has go with the next build)
        var edited = plan.Changes.SelectMany(c => new[] { c.Mod is { HasDataSpec: true } mod ? mod.Folder : null, c.Was is { Data: true } was ? was.Folder : null })
            .OfType<string>().Distinct(StringComparer.Ordinal).Select(f => Spec(f, out _)).OfType<DataSpec>().SelectMany(LayerStack.Edited).ToHashSet();
        if (!moved && edited.Count == 0) return [];
        var changing = plan.Changes.Select(c => c.Id).ToHashSet(StringComparer.Ordinal);
        return [.. plan.Target.Where(m => m.HasDataSpec && !changing.Contains(m.Id) && Spec(m.Folder, out _) is { } spec &&
            ((moved && LayerStack.Uses(spec)) || LayerStack.Edited(spec).Overlaps(edited))).Select(m => m.Id)];
    }

    // The folder of a mod's generated patches, built first when there is none for the current key. loaded: the mods whose
    // own patches the spec may edit; Notes: the patches left out, and why. layers: the session's (LayerStack); without
    // it, the mod's own layers only.
    public static (string Folder, IReadOnlyList<string> Files, bool Built, IReadOnlyList<string> Notes) Ensure(InstallLayout install, ModManifest mod, Func<GameDataReader> game,
        Action<string>? log = null, IReadOnlyList<ModManifest>? loaded = null, LayerStack? layers = null)
    {
        var spec = DataSpecs.Load(mod.Folder) ?? throw new InvalidDataException($"{DataSpecs.FileName} is missing.");
        var steamData = spec.UsesSteam ? SteamData() : null;
        var sources = spec.Mods.Select(id => loaded?.FirstOrDefault(m => m.Id == id && m.Id != mod.Id)).OfType<ModManifest>().ToDictionary(m => m.Id, StringComparer.Ordinal);
        layers = (layers ?? LayerStack.Of([(mod.Id, mod.Folder, spec)])).Seen(mod.Id);
        var key = Key(spec, mod.Folder, Path.Combine(install.Game, "data"), steamData, sources, (LayerStack.Uses(spec) ? layers.Stamp() : "") + layers.EditStamp(spec));
        var cache = Path.Combine(Folder(install), mod.Id);
        var target = Path.Combine(cache, key);
        FileHashes.Save();
        if (Recorded(target) is { Files: not null } record) return (target, record.Files, false, record.Notes ?? []);
        log?.Invoke($"Building the data of {mod.Id} from the game data...");
        var staging = target + ".partial-" + Guid.NewGuid().ToString("N")[..8];
        try
        {
            using var steam = steamData == null ? null : new GameDataReader(steamData);
            var notes = new List<string>();
            var packages = KeptPackages.Keys(spec, mod.Folder, BuildText(Path.Combine(install.Game, "data")));
            var kept = KeptPackages.Find(packages, Earlier(cache), log);
            var files = ModDataBuilder.Build(spec, mod.Folder, game(), staging, steam, new(sources.ToDictionary(s => s.Key, s => new ModPatches(s.Value), StringComparer.Ordinal), layers) { Kept = kept }, notes);
            foreach (var note in notes) log?.Invoke($"{mod.Id}: {note}");
            File.WriteAllText(Path.Combine(staging, Record), JsonSerializer.Serialize(new BuildRecord(ModDataBuilder.Version, key, mod.Id, files, notes)
                { Packages = KeptPackages.Record(packages, staging) },
                new JsonSerializerOptions { WriteIndented = true, PropertyNamingPolicy = JsonNamingPolicy.CamelCase }) + "\n");
            try { Directory.Move(staging, target); }
            catch (IOException) when (Directory.Exists(target)) { Directory.Delete(staging, recursive: true); }
            foreach (var stale in Directory.GetDirectories(cache).Where(d => Stale(d, target)))
                try { Directory.Delete(stale, recursive: true); }
                catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
            return (target, files, true, notes);
        }
        catch
        {
            try { if (Directory.Exists(staging)) Directory.Delete(staging, recursive: true); } catch (IOException) { }
            throw;
        }
    }

    // The record of a built folder, or null with none. A record cut short (power loss) is no record: its folder is
    // deleted, so it is built again instead of failing every start.
    static BuildRecord? Recorded(string target)
    {
        if (!File.Exists(Path.Combine(target, Record))) return null;
        BuildRecord? record = null;
        try { record = JsonSerializer.Deserialize<BuildRecord>(File.ReadAllText(Path.Combine(target, Record)), new JsonSerializerOptions { PropertyNameCaseInsensitive = true }); }
        catch (JsonException) { }
        if (record?.Files == null) Directory.Delete(target, recursive: true);
        return record;
    }

    // Another build's staging folder is in use unless it is old: one that died is cleared on a later build.
    static bool Stale(string folder, string target) =>
        !string.Equals(folder, target, StringComparison.OrdinalIgnoreCase) &&
        (!Path.GetFileName(folder).Contains(".partial-", StringComparison.Ordinal) || Directory.GetLastWriteTimeUtc(folder) < DateTime.UtcNow.AddHours(-1));

    // Steam's data folder, for a spec with resources from Steam; the build cannot be made without it.
    static string SteamData()
    {
        var steam = SteamLocator.FindGame() ?? throw new InvalidDataException("it takes resources from HELLDIVERS 2 in Steam, and Steam does not have the game installed.");
        return Path.Combine(steam.Report.Source, "data");
    }

    // Packages: each one's own key, by its archive's name, so the next version of the mod keeps those it did not change.
    sealed record BuildRecord(int Builder, string Key, string Mod, List<string> Files, List<string>? Notes)
    {
        public Dictionary<string, BuiltPackage>? Packages { get; init; }
    }

    // The cache's builds of other versions of the mod, with what each recorded of its packages.
    static IEnumerable<(string Folder, IReadOnlyDictionary<string, BuiltPackage> Packages)> Earlier(string cache) =>
        (Directory.Exists(cache) ? Directory.GetDirectories(cache) : [])
            .Where(d => !Path.GetFileName(d).Contains(".partial-", StringComparison.Ordinal))
            .Select(d => (d, (IReadOnlyDictionary<string, BuiltPackage>)(Recorded(d)?.Packages ?? [])));

    // What every key holds of the builder and the game copy.
    static string BuildText(string gameData) => $"builder {ModDataBuilder.Version}\nbuild {SupportedBuild.Current.BuildId}\n" +
        $"index {FileHash(Path.Combine(gameData, GameDataReader.IndexFile))}\n";

    internal static string Hex(StringBuilder text) => Convert.ToHexStringLower(SHA256.HashData(Encoding.UTF8.GetBytes(text.ToString())))[..16];

    // layers: the stacked layers' stamp (LayerStack.Stamp), for a spec whose build depends on other mods' layers.
    public static string Key(DataSpec spec, string modFolder, string gameData, string? steamData = null, IReadOnlyDictionary<string, ModManifest>? sources = null,
        string? layers = null)
    {
        var text = new StringBuilder();
        text.Append(BuildText(gameData));
        if (steamData != null) text.Append("steam index ").Append(FileHash(Path.Combine(steamData, GameDataReader.IndexFile))).Append('\n');
        text.Append("spec ").Append(FileHash(Path.Combine(modFolder, DataSpecs.FileName))).Append('\n');
        if (spec.Builds.Count > 0) text.Append(BuildResources.Stamp(modFolder, spec));
        foreach (var input in spec.Inputs) text.Append(input).Append(' ').Append(FileHash(Path.Combine(modFolder, input))).Append('\n');
        foreach (var id in spec.Mods)
            text.Append("mod ").Append(id).Append(' ').Append(sources?.GetValueOrDefault(id) is { } source ? ModPatches.Stamp(source) : "absent").Append('\n');
        if (layers != null) text.Append(layers);
        return Hex(text);
    }

    internal static string FileHash(string path) => FileHashes.Sha256(path).ToLowerInvariant();
}
