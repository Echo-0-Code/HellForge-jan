using System.Buffers.Binary;

namespace HellForge.Core.GameData;

// The state machine's side of ModelClips: blend masks as long as the grown bones, and the added clips' layer. The game's
// bytes stay; what grows goes at the end of the file, and the header and the layer table point at it.
public static partial class ModelClips
{
    // A new bone weighs in each mask as the joint of the game unit that it hangs on. more: the added clips'
    // own masks, after the game's; first is the first one's index.
    static byte[] Masks(byte[] d, Rig rig, IReadOnlyList<List<float>> more, out int first)
    {
        var count = Math.Max(0, Int(d, 0x1C));
        first = count;
        if (more.Count == 0 && (count == 0 || rig.Added == 0)) return d;
        var gameBones = rig.Names.Count - rig.Added;
        var from = Enumerable.Range(gameBones, rig.Added).Select(rig.Above).ToList();
        var mo = Int(d, 0x20);
        var masks = Enumerable.Range(0, count == 0 ? 0 : Int(d, mo)).Select(k =>
        {
            var at = mo + Int(d, mo + 4 + 4 * k);
            var w = Enumerable.Range(0, Int(d, at)).Select(q => BinaryPrimitives.ReadSingleLittleEndian(d.AsSpan(at + 4 + 4 * q))).ToList();
            if (w.Count != gameBones) throw new InvalidDataException("a blend mask of the unit's state machine is not as long as its bones.");
            w.AddRange(from.Select(b => b < 0 ? 1f : w[b]));
            return w;
        }).ToList();
        masks.AddRange(more);

        var o = new Appended(d);
        var start = o.Pad(8);
        o.U32((uint)masks.Count);
        var table = o.Length;
        foreach (var _ in masks) o.U32(0);
        for (var k = 0; k < masks.Count; k++)
        {
            o.At(table + 4 * k, (uint)(o.Length - start));
            o.U32((uint)masks[k].Count);
            foreach (var w in masks[k]) o.U32(BitConverter.SingleToUInt32Bits(w));
        }
        o.At(0x1C, (uint)masks.Count);
        o.At(0x20, (uint)start);
        return o.ToArray();
    }

    // One more layer on top: empty until an added clip's event, back to empty (or on to the clip it names with
    // Then) at the clip's end unless it loops or holds, and to empty on "clips_off". Mask: a clip's blend mask, -1 for none.
    static byte[] AddLayer(byte[] game, List<(ExtraClip Spec, ulong Clip, int Mask)> extra)
    {
        var d = Room(game);
        var (layer, events) = Layer(extra);
        var o = new Appended(d);
        var lo = Int(d, 8);
        var count = Int(d, lo);
        var layerAt = o.Pad(8);
        o.Add(layer);
        o.At(lo, (uint)count + 1);
        o.At(lo + 4 + 4 * count, (uint)(layerAt - lo));

        var known = Enumerable.Range(0, Int(d, 0x0C)).Select(k => BinaryPrimitives.ReadUInt32LittleEndian(d.AsSpan(Int(d, 0x10) + 4 * k)));
        var sorted = known.Concat(events).Distinct().Order().ToList();
        var eventsAt = o.Pad(4);
        foreach (var e in sorted) o.U32(e);
        o.At(4, (uint)count + 1);
        o.At(0x0C, (uint)sorted.Count);
        o.At(0x10, (uint)eventsAt);
        return o.ToArray();
    }

    // The layer as HellForge writes a weapon's, copied out of a machine of its own (a layer's offsets are all its own).
    static (byte[] Layer, List<uint> Events) Layer(List<(ExtraClip Spec, ulong Clip, int Mask)> extra)
    {
        var links = extra.Select((e, i) => new AnimationStateMachine.Link(i + 1, e.Spec.Blend)).Prepend(new(0, 0.2f)).ToList();
        var on = extra.Select((e, i) => (Event(e.Spec.Event), i + 1)).Append((Event(Off), 0)).ToList();
        var states = new List<AnimationStateMachine.State>
        {
            new(Hash("clips_empty"), 1, [], [], true, false, on, links, [], 0, 0, AnimationStateMachine.Speed(1), [], []),
        };
        foreach (var (spec, clip, mask) in extra)
        {
            var returns = !spec.Loop && !spec.Hold;
            var end = returns ? Event(spec.Event + "_end") : AnimationSet.Unheard;
            states.Add(new(Hash(spec.Event), 0, [clip], [1f], spec.Loop, false, returns ? [.. on, (end, extra.FindIndex(e => e.Spec.Event == spec.Then) + 1)] : on, links, [], end, 0, AnimationStateMachine.Speed(1), [], [],
                mask));
        }
        var events = states.SelectMany(s => s.Events).Select(e => e.Event).Append(AnimationSet.Unheard).Distinct().Order().ToList();
        // the masks are the game machine's: stand-ins here, for the index a state names
        var one = AnimationStateMachine.Write(new(1, [new(0, states)], events, [], [.. Enumerable.Repeat(Array.Empty<float>(), extra.Max(e => e.Mask) + 1)]));
        return (one[(0x50 + Int(one, 0x54))..Int(one, 0x10)], events);
    }

    // The layer table with room for one more offset: where the first layer starts right after it, everything from there
    // moves 16 bytes on. Offsets within a layer are its own; the header's point at the lists that moved.
    static byte[] Room(byte[] d)
    {
        var lo = Int(d, 8);
        var count = Int(d, lo);
        var first = Enumerable.Range(0, count).Min(k => Int(d, lo + 4 + 4 * k));
        if (4 + 4 * (count + 1) <= first) return d;
        const int step = 16;
        var o = new byte[d.Length + step];
        d.AsSpan(0, lo + first).CopyTo(o);
        d.AsSpan(lo + first).CopyTo(o.AsSpan(lo + first + step));
        for (var k = 0; k < count; k++) BinaryPrimitives.WriteInt32LittleEndian(o.AsSpan(lo + 4 + 4 * k), Int(d, lo + 4 + 4 * k) + step);
        foreach (var at in new[] { 0x10, 0x18, 0x20, 0x28, 0x30, 0x38 })      // events, variables, masks and the engine's own lists
            if (Int(d, at) >= lo + first) BinaryPrimitives.WriteInt32LittleEndian(o.AsSpan(at), Int(d, at) + step);
        return o;
    }

    // A file's bytes with more written after them.
    sealed class Appended(byte[] start)
    {
        readonly List<byte> o = [.. start];
        public int Length => o.Count;
        public int Pad(int alignment) { while (o.Count % alignment != 0) o.Add(0); return o.Count; }
        public void Add(byte[] bytes) => o.AddRange(bytes);
        public void U32(uint v) { for (var k = 0; k < 4; k++) o.Add((byte)(v >> (8 * k))); }
        public void At(int at, uint v) { for (var k = 0; k < 4; k++) o[at + k] = (byte)(v >> (8 * k)); }
        public byte[] ToArray() => [.. o];
    }
}
