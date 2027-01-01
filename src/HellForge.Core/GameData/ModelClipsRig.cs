namespace HellForge.Core.GameData;

// The clips' side of ModelClips: the unit's bones and what each clip holds for them.
public static partial class ModelClips
{
    // The model's joints as bones: the game unit's, then the model's animated ones it lacks.
    sealed class Rig
    {
        readonly UnitWriter.Model unit;
        readonly Dictionary<uint, int> joints = [];
        readonly Dictionary<uint, int> index = [];
        readonly int gameBones;
        public List<string> Names { get; }
        public int Added => Names.Count - gameBones;

        public Rig(UnitWriter.Model unit, IReadOnlyList<string> game, IEnumerable<Gltf.Track> animated)
        {
            this.unit = unit;
            gameBones = game.Count;
            Names = [.. game];
            for (var i = 0; i < unit.Joints.Count; i++) joints.TryAdd(AnimationBones.Thin(unit.Joints[i].Name), i);
            foreach (var n in game) index.TryAdd(AnimationBones.Thin(n), index.Count);
            foreach (var track in animated)
            {
                var hash = AnimationBones.Thin(track.Node);
                if (index.ContainsKey(hash)) continue;
                if (!joints.ContainsKey(hash)) throw new InvalidDataException($"an animation moves {track.Node}, which the model has no joint for.");
                index[hash] = Names.Count;
                Names.Add(track.Node);
            }
        }

        // A blend mask of every bone but one.
        public List<float> AllBut(int bone) => [.. Enumerable.Range(0, Names.Count).Select(b => b == bone ? 0f : 1f)];

        // A blend mask of the joints named and every bone below them.
        public List<float> Below(IReadOnlyList<string> names)
        {
            var tops = names.Select(n => joints.TryGetValue(AnimationBones.Thin(n), out var j) ? j
                : throw new InvalidDataException($"an added clip's joints name {n}, which the model has no joint for.")).ToHashSet();
            bool Under(int bone)
            {
                for (var j = joints.GetValueOrDefault(AnimationBones.Thin(Names[bone]), -1); j >= 0; j = j > 0 ? unit.Joints[j].Parent : -1)
                    if (tops.Contains(j)) return true;
                return false;
            }
            List<float> mask = [.. Enumerable.Range(0, Names.Count).Select(b => Under(b) ? 1f : 0f)];
            return mask.Contains(1f) ? mask : throw new InvalidDataException($"an added clip's joints ({string.Join(", ", names)}) move none of the unit's bones.");
        }

        // The game bone a new one hangs under (the nearest joint above it that the game unit has), or -1.
        public int Above(int bone)
        {
            for (var j = joints[AnimationBones.Thin(Names[bone])]; j > 0; j = unit.Joints[j].Parent)
                if (index.TryGetValue(AnimationBones.Thin(unit.Joints[j].Name), out var b) && b < gameBones) return b;
            return -1;
        }

        UnitWriter.Joint? Joint(int bone) =>
            joints.TryGetValue(AnimationBones.Thin(Names[bone]), out var j) && unit.Joints[j].Name != ModelUnit.Root ? unit.Joints[j] : null;

        AnimationClip.Pose? Rest(int bone) => Joint(bone) is { } u && Fits(u.Translation)
            ? new(AnimationClip.Quantize(u.Translation), AnimationClip.QuantizeRotation(u.Rotation), AnimationClip.Quantize(u.Scale)) : null;

        static AnimationClip.Pose Still(double scale) =>
            new(AnimationClip.Quantize([0.0, 0, 0]), AnimationClip.QuantizeRotation([0, 0, 0, 1]), AnimationClip.Quantize([scale, scale, scale]));

        // A game clip with the new bones: at rest in a whole pose, adding nothing in one that adds onto another.
        public AnimationClip.Clip Grown(AnimationClip.Clip clip, bool pose) => clip with
        {
            Rest = [.. clip.Rest, .. Enumerable.Range(clip.Rest.Count, Math.Max(0, Names.Count - clip.Rest.Count)).Select(b => pose ? Rest(b) ?? Still(1) : Still(0))],
        };

        // The model's animation in a game clip's place, the game clip's events spread over its length.
        public AnimationClip.Clip Replaced(AnimationClip.Clip was, Gltf.Animation a, double? seconds)
        {
            // a pose (all its keys at 0 s) without "seconds" lasts as long as the clip it replaces
            if (a.Length <= 0) seconds ??= was.Length;
            var stretch = was.Length > 0 ? (float)(seconds ?? a.Length) / was.Length : 1;
            return Own(a, seconds, was.Rest, [.. was.Triggers.Select(t => t with { Time = t.Time * stretch })]) with
            {
                Tracks = was.Tracks,
                TrackKeys = was.TrackKeys?.Select(k => k with { Seconds = k.Seconds * stretch }).ToList(),
            };
        }

        public AnimationClip.Clip Own(Gltf.Animation a, double? seconds, IReadOnlyList<AnimationClip.Pose> rest, IReadOnlyList<AnimationClip.Trigger> triggers)
        {
            var stretch = seconds is { } s && a.Length > 0 ? s / a.Length : 1;
            var length = (float)Math.Round(Math.Max(seconds ?? a.Length, 1e-3), 3);
            var whole = Enumerable.Range(0, Names.Count).Select(b => Rest(b) ?? (b < rest.Count ? rest[b] : Still(1))).ToList();
            var keys = new List<AnimationClip.Key>();
            foreach (var t in a.Tracks)
            {
                var bone = index[AnimationBones.Thin(t.Node)];
                if (t.Path == "translation" && Joint(bone) is { } joint && !Fits(joint.Translation)) continue;
                var at = t.Times.Select(x => Math.Clamp((int)Math.Round(x * stretch * 1000), 0, (int)Math.Floor(length * 1000))).ToArray();
                keys.AddRange(Keys(t, bone, at, whole[bone]));
            }
            return new(length, whole, [.. keys.GroupBy(k => (k.Channel, k.Bone)).SelectMany(g => g)], triggers);
        }
    }

    // A track's keys: none where it stays at rest, one where it holds still elsewhere, and otherwise those that a straight
    // line between their neighbours would miss (1 mm, 0.1 %, 0.1 degrees). at: each sample's time in ms.
    static IEnumerable<AnimationClip.Key> Keys(Gltf.Track t, int bone, int[] at, AnimationClip.Pose rest)
    {
        var channel = t.Path == "translation" ? AnimationClip.Channel.Position : t.Path == "scale" ? AnimationClip.Channel.Scale : AnimationClip.Channel.Rotation;
        var values = GameAxes(t.Values, channel);
        var tolerance = channel == AnimationClip.Channel.Rotation ? 0.0009 : 0.001;
        var kept = Kept(values, t.Times, t.Step, tolerance);
        if (kept.All(i => Near(values[i], values[0], tolerance)))
        {
            if (Near(values[0], AtRest(rest, channel), tolerance)) yield break;
            kept = [0];
        }
        var last = -1;
        foreach (var i in kept)
        {
            if (at[i] <= last) continue;
            // the game blends from key to key, so a STEP track holds its value up to the change
            if (t.Step && at[i] - 1 > last && last >= 0 && !Near(values[i], values[i - 1], tolerance)) yield return Key(at[i] - 1, values[i - 1]);
            last = at[i];
            yield return Key(at[i], values[i]);
        }

        AnimationClip.Key Key(int ms, double[] value) => channel == AnimationClip.Channel.Rotation
            ? new(channel, bone, ms, null, AnimationClip.QuantizeRotation(value)) : new(channel, bone, ms, AnimationClip.Quantize(value), 0);
    }

    // glTF's Y-up to the game's Z-up, as the model's joints; a rotation's samples are kept on one side of the sphere.
    static double[][] GameAxes(double[][] gltf, AnimationClip.Channel channel)
    {
        var values = gltf.Select(v => channel switch
        {
            AnimationClip.Channel.Position => new[] { v[0], -v[2], v[1] },
            AnimationClip.Channel.Scale => [v[0], v[2], v[1]],
            _ => [v[0], -v[2], v[1], v[3]],
        }).ToArray();
        for (var i = 1; i < values.Length && channel == AnimationClip.Channel.Rotation; i++)
            if (values[i].Zip(values[i - 1]).Sum(p => p.First * p.Second) < 0) values[i] = [.. values[i].Select(x => -x)];
        return values;
    }

    static double[] AtRest(AnimationClip.Pose rest, AnimationClip.Channel channel)
    {
        if (channel == AnimationClip.Channel.Position) return AnimationClip.Metres(rest);
        return channel == AnimationClip.Channel.Scale ? [.. rest.Scale.Select(AnimationClip.Dequantize)] : AnimationClip.DequantizeRotation(rest.Rotation);
    }

    static bool Near(double[] a, double[] b, double tolerance) =>
        a.Zip(b).All(p => Math.Abs(p.First - p.Second) <= tolerance) || a.Length == 4 && a.Zip(b).All(p => Math.Abs(p.First + p.Second) <= tolerance);

    // The samples to key: from each one kept, the furthest that a straight line reaches without missing any between.
    static List<int> Kept(double[][] values, double[] times, bool step, double tolerance)
    {
        var kept = new List<int> { 0 };
        for (var from = 0; from < values.Length - 1; from = kept[^1])
        {
            var to = from + 1;
            while (!step && to + 1 < values.Length && Straight(values, times, from, to + 1, tolerance)) to++;
            kept.Add(to);
        }
        return kept;
    }

    static bool Straight(double[][] values, double[] times, int from, int to, double tolerance) =>
        Enumerable.Range(from + 1, to - from - 1).All(m =>
        {
            var f = (times[m] - times[from]) / (times[to] - times[from]);
            return Near(values[m], [.. values[from].Zip(values[to]).Select(p => p.First + (p.Second - p.First) * f)], tolerance);
        });
}
