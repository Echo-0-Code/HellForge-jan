using System.Buffers.Binary;
using System.Numerics;

namespace HellForge.Core.GameData;

// A model's own clips on a game unit's animations (a data spec's "clips"; docs/modding/models.md). The unit gets the
// game unit's bones and state machine under its own name, so the game's AI drives it:
//   - a replaced clip plays the model's own animation, with the game clip's events spread over its length
//   - every other clip keeps the game's keys, joints moved by the models' rest poses; one that adds onto another keeps its own
//   - the model's joints that the unit has none of, and that an animation moves, are appended to the bones
//   - each added clip is a state of one more layer on top, played by its event and left at its end or by "clips_off";
//     one that does not hold and has no root keys masks the root off, so the walk under it keeps moving the unit;
//     one with joints of its own leaves every other joint to what plays under it
// The state machine stays the game's bytes but for clip ids and additions at the end.
// Hold: stay on the last frame at the clip's end instead of going back, such as a death.
public sealed record ExtraClip(string Event, string Clip, bool Loop, float Blend, bool Hold = false)
{
    // The event whose clip follows at this one's end; null for none.
    public string? Then { get; init; }
    // The joints it moves, each with everything below it; null for every joint.
    public IReadOnlyList<string>? Joints { get; init; }
}
// Seconds: how long the clip lasts in the game, its keys stretched to that; null for the animation's own length.
public sealed record ClipUse(string Clip, double? Seconds = null);
// File: the glTF file the animations are read from; null for the model's own.
public sealed record ClipsSpec(IReadOnlyDictionary<ulong, ClipUse> Replace, IReadOnlyList<ExtraClip> Add, string? File = null);

public static partial class ModelClips
{
    public const string Off = "clips_off";

    public sealed record Built(byte[] Bones, byte[] Machine, IReadOnlyDictionary<ulong, byte[]> Clips);
    public sealed record StateClips(int Additive, IReadOnlyList<(int At, ulong Clip)> Clips);

    // Every state's clip ids and where each stands in the file.
    public static List<StateClips> States(byte[] d)
    {
        var lo = Int(d, 8);
        var list = new List<StateClips>();
        for (var l = 0; l < Int(d, lo); l++)
        {
            var layer = lo + Int(d, lo + 4 + 4 * l);
            for (var k = 0; k < Int(d, layer + 8); k++)
            {
                var s = layer + Int(d, layer + 12 + 4 * k);
                var (n, at) = (Int(d, s + 0x0C), s + Int(d, s + 0x10));
                list.Add(new(Int(d, s + 0x24), Enumerable.Range(0, n).Select(i => (at + 8 * i, BinaryPrimitives.ReadUInt64LittleEndian(d.AsSpan(at + 8 * i)))).ToList()));
            }
        }
        return list;
    }

    // The animated unit: the game's (its unit, bones, state machine and every clip that names) and the model built for it.
    public sealed record Source(byte[] BaseUnit, byte[] Bones, byte[] Machine, IReadOnlyDictionary<ulong, byte[]> Clips);

    // name: the model's unit; main: its built resource.
    public static Built Build(string name, ClipsSpec spec, UnitWriter.Model unit, byte[] main, Source game, IReadOnlyList<Gltf.Animation> animations)
    {
        var states = States(game.Machine);
        var used = states.SelectMany(s => s.Clips).Select(c => c.Clip).ToHashSet();
        // clips of states that play a whole pose; the rest add their keys onto one, as offsets from no change at all
        var whole = states.Where(s => s.Additive == 0).SelectMany(s => s.Clips).Select(c => c.Clip).ToHashSet();
        var byName = animations.ToDictionary(a => a.Name);
        CheckNames(spec, used, whole, byName);

        var bones = AnimationBones.Read(game.Bones);
        var rig = new Rig(unit, bones.Names, spec.Replace.Values.Select(u => u.Clip).Concat(spec.Add.Select(a => a.Clip)).Distinct().SelectMany(c => byName[c].Tracks));
        var shifts = Shifts(bones.Names, game.BaseUnit, main);

        var renamed = new Dictionary<ulong, ulong>();
        var made = new Dictionary<ulong, byte[]>();
        foreach (var id in used)
        {
            var was = AnimationClip.Read(game.Clips.TryGetValue(id, out var data) ? data : throw new InvalidDataException($"the unit's clip 0x{id:X16} was not found."));
            var to = Hash(AnimationSet.ClipName(name, $"{id:x16}"));
            renamed[id] = to;
            made[to] = AnimationClip.Write(spec.Replace.TryGetValue(id, out var own) ? rig.Replaced(was, byName[own.Clip], own.Seconds)
                : whole.Contains(id) ? rig.Grown(AnimationClip.Shift(was, shifts), pose: true) : rig.Grown(was, pose: false));
        }

        var machine = (byte[])game.Machine.Clone();
        foreach (var (at, clip) in states.SelectMany(s => s.Clips)) BinaryPrimitives.WriteUInt64LittleEndian(machine.AsSpan(at), renamed[clip]);
        var (extra, masks) = Added(name, spec, rig, byName, made);
        machine = Masks(machine, rig, masks, out var firstMask);
        if (extra.Count > 0) machine = AddLayer(machine, [.. extra.Select(e => (e.Spec, e.Clip, e.Mask < 0 ? -1 : firstMask + e.Mask))]);

        // every bone at every distance: a long wing that froze far off would show
        var counts = rig.Added > 0 ? bones.LodCounts.Select(_ => (uint)rig.Names.Count).ToList() : bones.LodCounts;
        return new(AnimationBones.Write(new(rig.Names, bones.Lod, counts)), machine, made);
    }

    // The added clips, each written to `made`, with its own blend mask's place in the masks: -1 for none.
    static (List<(ExtraClip Spec, ulong Clip, int Mask)> Extra, List<List<float>> Masks) Added(string name, ClipsSpec spec, Rig rig, Dictionary<string, Gltf.Animation> byName,
        Dictionary<ulong, byte[]> made)
    {
        var extra = new List<(ExtraClip Spec, ulong Clip, int Mask)>();
        var masks = new List<List<float>>();
        var root = rig.Names.IndexOf(ModelUnit.Root);
        foreach (var add in spec.Add)
        {
            var to = Hash(AnimationSet.ClipName(name, add.Clip));
            var clip = rig.Own(byName[add.Clip], null, [], []);
            made[to] = AnimationClip.Write(clip);
            var own = add.Joints != null ? rig.Below(add.Joints) : root < 0 || add.Hold || clip.Keys.Any(k => k.Bone == root) ? null : rig.AllBut(root);
            var mask = own == null ? -1 : masks.FindIndex(m => m.SequenceEqual(own));
            if (own != null && mask < 0) { mask = masks.Count; masks.Add(own); }
            extra.Add((add, to, mask));
        }
        return (extra, masks);
    }

    static void CheckNames(ClipsSpec spec, HashSet<ulong> used, HashSet<ulong> whole, Dictionary<string, Gltf.Animation> animations)
    {
        CheckEvents(spec.Add);
        foreach (var id in spec.Replace.Keys)
        {
            if (!used.Contains(id)) throw new InvalidDataException($"the unit's state machine plays no clip 0x{id:X16}.");
            if (!whole.Contains(id)) throw new InvalidDataException($"clip 0x{id:X16} only adds onto another; a whole pose cannot replace it.");
        }
        foreach (var clip in spec.Replace.Values.Select(u => u.Clip).Concat(spec.Add.Select(a => a.Clip)))
            if (!animations.ContainsKey(clip)) throw new InvalidDataException($"the model has no animation {clip}.");
    }

    // A clip's end is the event "<event>_end": another clip's event of that name would stand twice in one state.
    static void CheckEvents(IReadOnlyList<ExtraClip> add)
    {
        foreach (var clip in add)
        {
            if (add.Any(other => other.Event == clip.Event + "_end"))
                throw new InvalidDataException($"{clip.Event}_end is the end of the added clip {clip.Event}; name that event otherwise, or play its clip with \"then\".");
            if (clip.Then == null) continue;
            if (clip.Loop || clip.Hold) throw new InvalidDataException($"the added clip {clip.Event} loops or holds, so nothing plays then.");
            if (!add.Any(other => other.Event == clip.Then)) throw new InvalidDataException($"the added clip {clip.Event} names {clip.Then} as next, which is no added clip's event.");
        }
    }

    // How far each of the unit's joints stands from where the game's unit has it.
    static Dictionary<int, double[]> Shifts(IReadOnlyList<string> names, byte[] baseUnit, byte[] main)
    {
        var (before, after) = (UnitJoints.LocalTranslations(baseUnit), UnitJoints.LocalTranslations(main));
        var shifts = new Dictionary<int, double[]>();
        for (var b = 0; b < names.Count; b++)
        {
            var hash = AnimationBones.Thin(names[b]);
            if (!before.TryGetValue(hash, out var was) || !after.TryGetValue(hash, out var now) || !Fits(now)) continue;
            double[] d = [now[0] - was[0], now[1] - was[1], now[2] - was[2]];
            if (d.Any(x => Math.Abs(x) > 1e-4)) shifts[b] = d;
        }
        return shifts;
    }

    // A clip holds positions to 10 m from the parent. A joint further out (a look target far ahead) keeps the game's place.
    static bool Fits(double[] translation) => translation.All(x => Math.Abs(x) <= 10);

    static uint Event(string name) => AnimationBones.Thin(name);
    static ulong Hash(string name) => EngineHash.Murmur64A(System.Text.Encoding.UTF8.GetBytes(name));
    static int Int(byte[] d, int at) =>
        at >= 0 && at + 4 <= d.Length ? BinaryPrimitives.ReadInt32LittleEndian(d.AsSpan(at)) : throw new InvalidDataException("the unit's state machine ends early.");
}
