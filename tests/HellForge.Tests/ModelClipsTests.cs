using System.Text;
using HellForge.Core;
using HellForge.Core.GameData;

static class ModelClipsTests
{
    public static void Register(Action<string, Action> test, Action<bool, string> check, Action<Action> reject, string root)
    {
        test("Model clips: a model's animations on a game unit's state machine", () =>
        {
            var box = new (string, double[], double[])[] { ("Body", [-0.1, -0.1, -0.1], [0.1, 0.1, 0.1]) };
            var materials = new Dictionary<string, ulong> { ["Body"] = 0x1111 };
            UnitWriter.Model Model(params DataBuilderTests.GlbNode[] nodes) => ModelUnit.Build(Gltf.Read(DataBuilderTests.Glb(nodes), _ => []), materials, null);
            // the Glb helper takes the game's axes (Z up)
            var baseUnit = UnitWriter.Write(Model(new("body", -1, [0, 0, 0], box), new("arm", 0, [0, 1, 0], []))).Main;
            var unit = Model(new("body", -1, [0, 0, 0], box), new("arm", 0, [0, 2, 0], []), new("sac", 1, [0, 1, 0], []));
            var main = UnitWriter.Write(unit).Main;

            var bones = AnimationBones.Write(AnimationBones.For(["body", "arm"]));
            var none = AnimationClip.Quantize([0.0, 0, 0]);
            var identity = AnimationClip.QuantizeRotation([0, 0, 0, 1]);
            AnimationClip.Pose Pose(double z, double scale) => new(AnimationClip.Quantize([0, 0, z]), identity, AnimationClip.Quantize([scale, scale, scale]));
            var walk = new AnimationClip.Clip(1, [Pose(0, 1), Pose(0, 1), Pose(0, 1), Pose(1, 1)],
                [new(AnimationClip.Channel.Position, 3, 500, AnimationClip.Quantize([0.0, 0, 1.25]), 0)], [new(0.5f, AnimationBones.Thin("step"))]);
            var lean = new AnimationClip.Clip(1, [Pose(0, 0), Pose(0, 0), Pose(0, 0), Pose(0, 0)], [], []);
            var clips = new Dictionary<ulong, byte[]> { [0xA] = AnimationClip.Write(walk), [0xB] = AnimationClip.Write(lean) };

            AnimationStateMachine.State State(string name, ulong clip, bool additive, int mask) =>
                new(Hash(name), 0, [clip], [1f], true, additive, [], [], [], 0, 0, AnimationStateMachine.Speed(1), [], [], mask);
            var machine = AnimationStateMachine.Write(new(1, [new(0, [State("walk", 0xA, false, 0), State("lean", 0xB, true, -1)])], [], [], [[1f, 1f, 0.5f, 0.25f]]));

            // glTF is Y-up: "gallop" moves the sac, "call" the body; times 0, 1, 2 s
            var data = new MemoryStream();
            foreach (var v in new float[] { 0, 1, 2, 0, 1, 0, 0, 1.5f, 0, 0, 1, 0, 0, 0, 0, 0, 0.5f, 0, 0, 0, 0 }) data.Write(BitConverter.GetBytes(v));
            var gltf = Encoding.UTF8.GetBytes("""
                {"asset": {"version": "2.0"}, "nodes": [{"name": "body"}, {"name": "sac"}],
                 "buffers": [{"uri": "a.bin", "byteLength": 84}], "bufferViews": [{"buffer": 0, "byteOffset": 0, "byteLength": 84}],
                 "accessors": [{"bufferView": 0, "componentType": 5126, "type": "SCALAR", "count": 3},
                               {"bufferView": 0, "byteOffset": 12, "componentType": 5126, "type": "VEC3", "count": 3},
                               {"bufferView": 0, "byteOffset": 48, "componentType": 5126, "type": "VEC3", "count": 3}],
                 "animations": [{"name": "gallop", "samplers": [{"input": 0, "output": 1}], "channels": [{"sampler": 0, "target": {"node": 1, "path": "translation"}}]},
                                {"name": "call", "samplers": [{"input": 0, "output": 2}], "channels": [{"sampler": 0, "target": {"node": 0, "path": "translation"}}]}]}
                """);
            var animations = Gltf.ReadAnimations(gltf, _ => data.ToArray());
            check(animations.Select(a => (a.Name, a.Length)).SequenceEqual([("gallop", 2.0), ("call", 2.0)]), "The animations do not read.");

            var game = new ModelClips.Source(baseUnit, bones, machine, clips);
            var spec = new ClipsSpec(new Dictionary<ulong, ClipUse> { [0xA] = new("gallop", 0.5) }, [new("roar", "call", false, 0.2f), new("die", "gallop", false, 0.1f, Hold: true)]);
            var built = ModelClips.Build("test/mod/bug", spec, unit, main, game, animations);

            var grown = AnimationBones.Read(built.Bones);
            check(grown.Names.Count == 5 && grown.Names[4] == "sac" && grown.LodCounts.All(c => c == 5), "The sac is not a bone at every distance.");
            ulong Id(string clip) => Hash(AnimationSet.ClipName("test/mod/bug", clip));
            var replaced = AnimationClip.Read(built.Clips[Id("000000000000000a")]);
            check(replaced.Length == 0.5f && replaced.Triggers.Single().Time == 0.25f, "The replaced clip does not last as asked, its event with it.");
            check(Math.Abs(AnimationClip.Dequantize(replaced.Rest[3].Position[1]) - 2) < 1e-3 && replaced.Keys.Where(k => k.Bone == 4).Select(k => k.Ms).SequenceEqual([0, 250, 500]),
                "The replaced clip does not hold the model's rest pose and the animation's keys.");
            var kept = AnimationClip.Read(built.Clips[Id("000000000000000b")]);
            check(kept.Rest.Count == 5 && kept.Rest[4].Scale.SequenceEqual(none) && kept.Rest[3].Position.SequenceEqual(none), "A clip that adds onto another moved.");

            var after = AnimationStateMachine.Read(built.Machine);
            check(after.Layers.Count == 2 && after.Layers[0].States.Select(s => s.Clips[0]).SequenceEqual([Id("000000000000000a"), Id("000000000000000b")]),
                "The states do not play the unit's own clips.");
            check(after.Masks[0].SequenceEqual([1f, 1f, 0.5f, 0.25f, 0.25f]), "The new bone does not weigh as the joint it hangs on.");
            var (empty, roar) = (after.Layers[1].States[0], after.Layers[1].States[1]);
            check(empty.Type == 1 && roar.Clips.Single() == Id("call") && !roar.Loop && roar.EmitEnd == AnimationBones.Thin("roar_end") &&
                roar.Events.Any(e => e.Event == AnimationBones.Thin(ModelClips.Off) && roar.Links[e.Link].Target == 0) &&
                empty.Events.Any(e => e.Event == AnimationBones.Thin("roar") && empty.Links[e.Link].Target == 1), "The added clip is not played by its event and left again.");
            var die = after.Layers[1].States[2];
            check(!die.Loop && die.Events.All(e => die.Links[e.Link].Target != 0 || e.Event == AnimationBones.Thin(ModelClips.Off)), "A held clip leaves at its end.");
            check(after.Masks.Count == 2 && after.Masks[1].SequenceEqual([0f, 1f, 1f, 1f, 1f]) && roar.BlendMask == 1 && die.BlendMask == -1,
                "A clip that leaves the root alone does not leave it to the layers under it, or a held one does.");
            check(after.Events.SequenceEqual(after.Events.Order()) && after.Events.Contains(AnimationBones.Thin("roar")), "The machine's events are not all listed, sorted.");

            ClipsSpec? Parsed(string fields) => DataSpecs.FromJson($$"""
                {"format":1,"patches":[{"archives":["9ba626afa44a3aa3"],"resources":[{"model":"m.glb","name":"test/mod/bug","materials":{"Body":"0x1111"},{{fields}}}]}]}
                """).Patches[0].Resources.OfType<ModelResource>().Single().Clips;
            var parsed = Parsed("""
                "animationsFrom":"0x2222","clips":{"file":"a.glb","replace":{"0x000000000000000A":"gallop","0x000000000000000B":{"clip":"gallop","seconds":0.8}},"add":{"roar":{"clip":"call","loop":true},"die":{"clip":"fall","hold":true}}}
                """)!;
            check(parsed.File == "a.glb" && parsed.Replace[0xA] == new ClipUse("gallop") && parsed.Replace[11] == new ClipUse("gallop", 0.8) && parsed.Add.SequenceEqual([new("roar", "call", true, 0.2f), new ExtraClip("die", "fall", false, 0.2f, true)]),
                "A spec's clips do not read.");
            reject(() => Parsed("""
                "clips":{"replace":{"0xA":"gallop"}}
                """)); // no animationsFrom
            reject(() => Parsed("""
                "animationsFrom":"0x2222","clips":{}
                """));
            reject(() => Parsed("""
                "animationsFrom":"0x2222","clips":{"add":{"clips_off":{"clip":"call"}}}
                """));

            reject(() => ModelClips.Build("test/mod/bug", spec with { Replace = new Dictionary<ulong, ClipUse> { [0xB] = new("gallop") } }, unit, main, game, animations));
            reject(() => ModelClips.Build("test/mod/bug", spec with { Replace = new Dictionary<ulong, ClipUse> { [0xC] = new("gallop") } }, unit, main, game, animations));
            reject(() => ModelClips.Build("test/mod/bug", spec with { Replace = new Dictionary<ulong, ClipUse> { [0xA] = new("trot") } }, unit, main, game, animations));

            var chained = Parsed("""
                "animationsFrom":"0x2222","clips":{"add":{"open":{"clip":"call","then":"stay","joints":["spine"]},"stay":{"clip":"call","loop":true}}}
                """)!;
            check(chained.Add[0] is { Then: "stay", Joints: ["spine"] }, "An added clip's then and joints do not parse.");
            foreach (var add in new ExtraClip[][] { [new("a", "call", false, 0), new("a_end", "call", false, 0)], [new("a", "call", false, 0) { Then = "b" }],
                [new("a", "call", true, 0) { Then = "a" }], [new("a", "call", false, 0) { Joints = ["no_such_joint"] }] })
                reject(() => ModelClips.Build("test/mod/bug", spec with { Add = add }, unit, main, game, animations));
            var upper = new ExtraClip("a", "call", false, 0.2f) { Then = "b", Joints = [unit.Joints[^1].Name] };
            var chain = AnimationStateMachine.Read(ModelClips.Build("test/mod/bug", spec with { Add = [upper, new("b", "call", false, 0.2f)] }, unit, main, game, animations).Machine);
            var first = chain.Layers[1].States[1];
            check(chain.Masks.Count == 3 && chain.Masks[first.BlendMask].Count(w => w == 1) is > 0 and < 5 && chain.Layers[1].States[2].BlendMask != first.BlendMask &&
                first.Events.Any(e => e.Event == AnimationBones.Thin("a_end") && first.Links[e.Link].Target == 2), "A clip with joints and then does not mask the rest or go on to the next.");

            var root = new Gltf.Animation("stand", 2, [new("StingrayEntityRoot", "translation", [0, 2], [[0, 0, 0], [0, 0, 0]], false)]);
            var far = walk with { Rest = [walk.Rest[0] with { Position = [], Far = [0, 12, 0] }, .. walk.Rest.Skip(1)] };
            var held = ModelClips.Build("test/mod/bug", new ClipsSpec(new Dictionary<ulong, ClipUse> { [0xA] = new("stand") }, []), unit, main,
                game with { Clips = new Dictionary<ulong, byte[]> { [0xA] = AnimationClip.Write(far), [0xB] = clips[0xB] } }, [root]);
            check(AnimationClip.Read(held.Clips[Id("000000000000000a")]).Keys.Any(k => k.Bone == 0 && k.Ms == 0), "A root held still away from a float rest pose has no key.");

            var march = new Gltf.Animation("march", 2, [new("StingrayEntityRoot", "translation", [0, 2], [[0, 0, 0], [0, 0, -3]], false)]);
            var marching = ModelClips.Build("test/mod/bug", spec with { Add = [new("march", "march", true, 0.2f)] }, unit, main, game, [.. animations, march]);
            var walking = AnimationStateMachine.Read(marching.Machine);
            check(walking.Masks.Count == 1 && walking.Layers[1].States[1].BlendMask == -1, "A clip that moves the root does not keep it.");

            // a STEP track jumps at its key, a pose takes "seconds" or the game clip's length
            AnimationClip.Clip Put(Gltf.Animation animation, double? seconds, Dictionary<ulong, byte[]>? with = null) => AnimationClip.Read(ModelClips.Build("test/mod/bug",
                new ClipsSpec(new Dictionary<ulong, ClipUse> { [0xA] = new(animation.Name, seconds) }, []), unit, main, game with { Clips = with ?? clips }, [animation])
                .Clips[Id("000000000000000a")]);
            var jaw = Put(new Gltf.Animation("jaw", 2, [new("sac", "translation", [0, 1, 2], [[0, 1, 0], [0, 2, 0], [0, 2, 0]], true)]), null).Keys.Where(k => k.Bone == 4).ToList();
            check(jaw.Select(k => k.Ms).SequenceEqual([0, 999, 1000, 2000]) && jaw[0].Vector!.SequenceEqual(jaw[1].Vector!) && !jaw[1].Vector!.SequenceEqual(jaw[2].Vector!),
                "A STEP track blends to its next value: " + string.Join(", ", jaw.Select(k => k.Ms)));
            var pose = new Gltf.Animation("pose", 0, [new("sac", "translation", [0], [[0, 2, 0]], false)]);
            check(Put(pose, 2).Length == 2 && Put(pose, 2).Triggers.Single().Time == 1 && Put(pose, null).Length == 1 && Put(pose, null).Triggers.Single().Time == 0.5f,
                "A pose does not last as asked, or as long as the clip it replaces.");
        });
        test("Animation clips: float positions and value tracks read, write back and move", () =>
        {
            var file = FarClip();
            var clip = AnimationClip.Read(file);
            check(AnimationClip.Metres(clip.Rest[0]).SequenceEqual([0.0, 12, 0]) && clip.Rest[1].Far == null, "The float rest pose does not read.");
            check(clip.Keys.Select(k => (k.Bone, k.Far?[1], k.Ms)).SequenceEqual([(0, null, 500), (0, 13f, 750)]), "A bone's float and quantized keys do not read as one curve.");
            check(clip.Tracks!.Single() == new AnimationClip.Track(0x1122334455667788, 0.25f) && clip.TrackKeys!.Single() is { Track: 0, Seconds: 0.5f, Value: 1 },
                "The value track does not read.");
            check(AnimationClip.Write(clip).SequenceEqual(file), "The clip does not write back as it was.");

            var moved = AnimationClip.Read(AnimationClip.Write(AnimationClip.Shift(clip, new Dictionary<int, double[]> { [0] = [0, 1, 0] })));
            check(AnimationClip.Metres(moved.Rest[0])[1] == 13 && moved.Keys[1].Far![1] == 14, "A float position does not move.");
            reject(() => AnimationClip.Shift(clip, new Dictionary<int, double[]> { [1] = [0, 11, 0] }));
        });
    }

    // Two bones over one second as the game writes them: bone 0 rests and at last stands past 10 m, a value track beside.
    static byte[] FarClip()
    {
        var o = new MemoryStream();
        var w = new BinaryWriter(o);
        void Floats(params float[] v) { foreach (var x in v) w.Write(x); }
        void Words(params ushort[] v) { foreach (var x in v) w.Write(x); }
        var still = AnimationClip.QuantizeRotation([0, 0, 0, 1]);
        var (zero, one) = (AnimationClip.Quantize(0), AnimationClip.Quantize(1));
        w.Write(0u); w.Write(2u); w.Write(1f); w.Write(0u); w.Write(1u); w.Write(0u); w.Write(0x1122334455667788UL);
        Words(1, 0x3E); // six channel bits, bone 0's position floats
        Floats(0, 12, 0); w.Write(still); Words(one, one, one);
        Words(zero, zero, zero); w.Write(still); Words(one, one, one);
        w.Write(0.25f);
        Words(7, 0, 0); Floats(0.5f, 1);
        Words(2 << 14, 500, zero, zero, zero);
        Words(2); w.Write(AnimationBones.Thin("step")); w.Write(0.5f); // after the key, not where its time alone puts it
        Words(4, 0, 0); Floats(0.75f, 0, 13, 0);
        Words(3); w.Write((uint)o.Length);
        var body = o.ToArray();
        byte[] file = [.. body, .. body];
        BitConverter.GetBytes(file.Length).CopyTo(file, 12);
        return file;
    }

    static ulong Hash(string name) => EngineHash.Murmur64A(Encoding.UTF8.GetBytes(name));
}
