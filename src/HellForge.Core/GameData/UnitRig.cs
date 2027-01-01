using static HellForge.Core.GameData.UnitMesh;
using MeshStream = HellForge.Core.GameData.UnitMesh.Stream;

namespace HellForge.Core.GameData;

// A data spec edit's "rig": pieces of a game unit's meshes moved onto joints the unit already has, so code can turn them
// by posing those joints. The joint is added to each mesh's skeleton map with the bind that leaves the piece where it
// was, so the model is unchanged at rest; HellForge builds it from each player's own game files. What could tear the
// model is refused: pieces on several bones, vertices weighted on several bones, maps whose remap lists differ in length.
public static class UnitRig
{
    public sealed record Entry(uint Joint, uint Space, double[] Lo, double[] Hi);

    // The unit as Apply reads it: joints' names and worlds, the boxes in unit space terms, streams and meshes.
    sealed record Unit(byte[] Main, byte[] Gpu, List<uint> Names, List<double[]> World, int[] Targets, double[][] Spaces,
        IReadOnlyList<Entry> Entries, List<MeshStream> Streams, List<UnitMeshRecord> Meshes, int[] Moved);
    // A skeleton map: its joints and inverse binds, its remap lists, and the slots a rig adds (from slot, to joint).
    sealed record SkeletonMap(List<int> Joints, List<double[]> Binds, List<List<int>> Lists, List<(int From, int Target)> Added);
    // A mesh's vertices as the rig sees them: the first one's index in the stream, and each one's slot and rest position.
    sealed record Vertices(int First, int[] Slot, double[][] Unit, bool[] Used);

    static uint U32(byte[] b, int at) => BitConverter.ToUInt32(b, at);
    static float F32(byte[] b, int at) => BitConverter.ToSingle(b, at);

    // Returns the rewritten main and GPU parts, and how many vertices each entry took.
    public static (byte[] Main, byte[] Gpu, int[] Moved) Apply(byte[] mainIn, byte[] gpuIn, IReadOnlyList<Entry> entries)
    {
        var unit = Read(mainIn.ToArray(), gpuIn.ToArray(), entries);
        var mapsAt = (int)U32(unit.Main, 0x58);
        if (mapsAt == 0) throw new InvalidDataException("the unit has no skeleton maps to rig.");
        var newMaps = new SortedDictionary<int, byte[]>();
        foreach (var mapIndex in unit.Meshes.Where(m => m.SkeletonMap >= 0).Select(m => m.SkeletonMap).Distinct())
        {
            if (mapIndex >= (int)U32(unit.Main, mapsAt)) throw new InvalidDataException("a mesh names a skeleton map the unit does not have.");
            var map = ReadMap(unit.Main, mapsAt + (int)U32(unit.Main, mapsAt + 4 + 4 * mapIndex));
            // a slot the rig adds has one bone index, so it must come at the same place in every list
            if (map.Lists.Any(l => l.Count != map.Lists[0].Count)) throw new InvalidDataException($"skeleton map {mapIndex}'s remap lists differ in length; HellForge cannot rig it.");
            foreach (var mesh in unit.Meshes.Where(m => m.SkeletonMap == mapIndex)) RigMesh(unit, map, mesh);
            if (map.Added.Count > 0) newMaps[mapIndex] = GrownMap(unit, map);
        }
        if (newMaps.Count == 0) return (mainIn, gpuIn, unit.Moved);
        return (AppendMaps(unit.Main, mapsAt, newMaps), unit.Gpu, unit.Moved);
    }

    static Unit Read(byte[] main, byte[] gpu, IReadOnlyList<Entry> entries)
    {
        var sg = (int)U32(main, 0x34);
        var n = sg == 0 ? 0 : (int)U32(main, sg);
        var names = Enumerable.Range(0, n).Select(i => U32(main, sg + 16 + 128 * n + 4 * n + 4 * i)).ToList();
        var world = Enumerable.Range(0, n).Select(i => Matrix(main, sg + 16 + 64 * n + 64 * i)).ToList();
        int JointOf(uint name) => names.IndexOf(name) is var i and >= 0 ? i : throw new InvalidDataException($"the unit has no joint 0x{name:X8}.");
        var meshes = Meshes(main).Where(m => m.Stream >= 0).ToList();
        var unit = new Unit(main, gpu, names, world, [.. entries.Select(e => JointOf(e.Joint))], [.. entries.Select(e => Invert(world[JointOf(e.Space)]))],
            entries, Streams(main), meshes, new int[entries.Count]);
        RefuseSharedVertices(unit);
        return unit;
    }

    // One vertex cannot name bones of two maps.
    static void RefuseSharedVertices(Unit unit)
    {
        var owner = new Dictionary<(int, uint), int>();
        foreach (var (mesh, i) in unit.Meshes.Select((m, i) => (m, i)))
            foreach (var g in mesh.Groups)
                for (var v = g.VertexOffset; v < g.VertexOffset + g.Vertices; v++)
                    if (!owner.TryAdd((mesh.Stream, v), i) && owner[(mesh.Stream, v)] != i)
                        throw new InvalidDataException("two meshes of the unit share vertices; HellForge cannot rig them.");
    }

    static SkeletonMap ReadMap(byte[] m, int at)
    {
        var count = (int)U32(m, at);
        var matrices = at + (int)U32(m, at + 4);
        var joints = at + (int)U32(m, at + 8);
        var lists = RemapLists(m, at + (int)U32(m, at + 12));
        return new([.. Enumerable.Range(0, count).Select(q => (int)U32(m, joints + 4 * q))], [.. Enumerable.Range(0, count).Select(q => Matrix(m, matrices + 64 * q))], lists, []);
    }

    // A skeleton map's remap lists (map slots per bone index); a map with none has one list of slot 0.
    internal static List<List<int>> RemapLists(byte[] m, int remap)
    {
        var lists = Enumerable.Range(0, (int)U32(m, remap))
            .Select(l => Enumerable.Range(0, (int)U32(m, remap + 8 + 8 * l)).Select(q => (int)U32(m, remap + (int)U32(m, remap + 4 + 8 * l) + 4 * q)).ToList()).ToList();
        if (lists.Count == 0) lists.Add([0]);
        return lists;
    }

    static void RigMesh(Unit unit, SkeletonMap map, UnitMeshRecord mesh)
    {
        var s = unit.Streams[mesh.Stream];
        var offsets = ItemOffsets(s);
        var bone = s.Items.ToList().FindIndex(i => i.Type == 6 && i.Format == 28);
        if (bone < 0) throw new InvalidDataException("a mesh of the unit has no bone indices HellForge can write.");
        var weight = s.Items.ToList().FindIndex(i => i.Type == 7);
        if (weight >= 0 && s.Items[weight].Format is not (0 or 35)) throw new InvalidDataException("a mesh of the unit keeps its bone weights in a format HellForge cannot read.");
        // a vertex's weight on its first bone: a float, or format 35's half float
        double? Weight(int vertex) => weight < 0 ? null : s.Items[weight].Format == 35 ? (double)BitConverter.ToHalf(unit.Gpu, vertex + offsets[weight]) : F32(unit.Gpu, vertex + offsets[weight]);
        var vertices = ReadVertices(unit, map, mesh, s, offsets[bone]);
        foreach (var piece in Pieces(unit.Gpu, mesh, s, vertices))
        {
            var take = BoxOf(unit, vertices, piece);
            if (take < 0) continue;
            var newBone = SlotFor(unit, map, vertices, piece, take);
            foreach (var at in piece.Select(k => (int)s.VbOffset + (vertices.First + k) * (int)s.Stride))
                SetBone(unit.Gpu, at + offsets[bone], Weight(at), newBone, take);
            unit.Moved[take] += piece.Count;
        }
    }

    // The bone index (in the remap lists) of the slot a piece moves to, added to the map the first time.
    static int SlotFor(Unit unit, SkeletonMap map, Vertices v, List<int> piece, int take)
    {
        var from = v.Slot[piece[0]];
        if (piece.Any(k => v.Slot[k] != from)) throw new InvalidDataException($"a piece in rig box {take} lies on more than one bone.");
        var index = map.Added.IndexOf((from, unit.Targets[take]));
        if (index < 0) { map.Added.Add((from, unit.Targets[take])); index = map.Added.Count - 1; }
        var newBone = map.Lists[0].Count + index;
        return newBone <= 255 ? newBone : throw new InvalidDataException("a skeleton map would have more than 256 bones.");
    }

    // The bone of a vertex (its indices at `bone`), which must have one bone: all its weight on the first, or without weights no others.
    static void SetBone(byte[] gpu, int bone, double? weight, int newBone, int box)
    {
        var single = weight is { } w ? Math.Abs(w - 1.0) < 1e-3 : gpu[bone + 1] == 0 && gpu[bone + 2] == 0 && gpu[bone + 3] == 0;
        if (!single) throw new InvalidDataException($"a vertex in rig box {box} is weighted on several bones.");
        gpu[bone] = (byte)newBone;
    }

    static Vertices ReadVertices(Unit unit, SkeletonMap map, UnitMeshRecord mesh, MeshStream s, int bone)
    {
        var first = (int)mesh.Groups.Min(g => g.VertexOffset);
        var n = (int)mesh.Groups.Max(g => g.VertexOffset + g.Vertices) - first;
        var vertices = new Vertices(first, new int[n], new double[n][], new bool[n]);
        var place = map.Joints.Select((j, q) => Multiply(map.Binds[q], unit.World[j])).ToList();
        // a map has one remap list for all material groups, or one per group; a vertex no triangle names keeps slot 0
        for (var gi = 0; gi < mesh.Groups.Count; gi++)
        {
            var list = map.Lists[map.Lists.Count == mesh.Groups.Count ? gi : 0];
            foreach (var k in Indices(unit.Gpu, s, mesh.Groups[gi], vertices).Where(k => vertices.Unit[k] == null))
            {
                var at = (int)s.VbOffset + (first + k) * (int)s.Stride;
                var b = unit.Gpu[at + bone];
                if (b >= list.Count) throw new InvalidDataException("a vertex of the unit names a bone past its remap list.");
                vertices.Slot[k] = list[b];
                vertices.Unit[k] = Transform([F32(unit.Gpu, at), F32(unit.Gpu, at + 4), F32(unit.Gpu, at + 8)], place[list[b]]);
            }
        }
        return vertices;
    }

    // The mesh's pieces: its vertices joined by its triangles and by equal positions (split normals and UVs).
    static IEnumerable<List<int>> Pieces(byte[] gpu, UnitMeshRecord mesh, MeshStream s, Vertices v)
    {
        var parent = Enumerable.Range(0, v.Slot.Length).ToArray();
        int Find(int a) { while (parent[a] != a) a = parent[a] = parent[parent[a]]; return a; }
        void Join(int a, int b) { a = Find(a); b = Find(b); if (a != b) parent[a] = b; }
        foreach (var g in mesh.Groups)
        {
            var indices = Indices(gpu, s, g, v);
            for (var t = 0; t < indices.Length; t++) { v.Used[indices[t]] = true; if (t % 3 != 0) Join(indices[t], indices[t - 1]); }
        }
        var byPos = new Dictionary<(double, double, double), int>();
        foreach (var k in Enumerable.Range(0, v.Slot.Length).Where(k => v.Used[k]))
            if (!byPos.TryAdd((v.Unit[k][0], v.Unit[k][1], v.Unit[k][2]), k)) Join(k, byPos[(v.Unit[k][0], v.Unit[k][1], v.Unit[k][2])]);
        return Enumerable.Range(0, v.Slot.Length).Where(k => v.Used[k]).GroupBy(Find).Select(g => g.ToList());
    }

    // A group's indices as the mesh's own vertex numbers.
    static int[] Indices(byte[] gpu, MeshStream s, Group g, Vertices v)
    {
        var size = s.IndexType == 0 ? 2 : 4;
        var list = Enumerable.Range(0, (int)g.IndexCount).Select(t => (int)s.IbOffset + size * (int)(g.IndexOffset + t))
            .Select(at => (size == 2 ? BitConverter.ToUInt16(gpu, at) : (int)U32(gpu, at)) + (int)g.VertexOffset - v.First).ToArray();
        return list.All(k => k >= 0 && k < v.Slot.Length) ? list : throw new InvalidDataException("a mesh of the unit has an index outside its vertices.");
    }

    // The first entry whose box holds the whole piece, or -1.
    static int BoxOf(Unit unit, Vertices v, List<int> piece)
    {
        for (var e = 0; e < unit.Entries.Count; e++)
        {
            var (lo, hi, space) = (unit.Entries[e].Lo, unit.Entries[e].Hi, unit.Spaces[e]);
            if (piece.All(k => Transform(v.Unit[k], space) is var p && p[0] >= lo[0] && p[0] <= hi[0] && p[1] >= lo[1] && p[1] <= hi[1] && p[2] >= lo[2] && p[2] <= hi[2]))
                return e;
        }
        return -1;
    }

    // The map grown by the rig's slots: each bind leaves its pieces where the slot they came from put them.
    static byte[] GrownMap(Unit unit, SkeletonMap map)
    {
        var joints = map.Joints.Concat(map.Added.Select(a => a.Target)).ToList();
        var binds = map.Binds.Concat(map.Added.Select(a => Multiply(Multiply(map.Binds[a.From], unit.World[map.Joints[a.From]]), Invert(unit.World[a.Target])))).ToList();
        var lists = map.Lists.Select(l => l.Concat(Enumerable.Range(map.Joints.Count, map.Added.Count)).ToList()).ToList();
        using var s = new MemoryStream();
        using var w = new BinaryWriter(s);
        var n = joints.Count;
        w.Write((uint)n); w.Write(16u); w.Write((uint)(16 + 64 * n)); w.Write((uint)(16 + 68 * n));
        foreach (var x in binds.SelectMany(m => m)) w.Write((float)x);
        foreach (var j in joints) w.Write((uint)j);
        w.Write((uint)lists.Count);
        var data = 4 + 8 * lists.Count;
        foreach (var l in lists) { w.Write((uint)data); w.Write((uint)l.Count); data += 4 * l.Count; }
        foreach (var e in lists.SelectMany(l => l)) w.Write((uint)e);
        w.Flush();
        return s.ToArray();
    }

    // The grown maps go after the main part; the map table points at them.
    static byte[] AppendMaps(byte[] main, int mapsAt, SortedDictionary<int, byte[]> maps)
    {
        using var output = new MemoryStream();
        output.Write(main);
        foreach (var (index, data) in maps)
        {
            while (output.Length % 16 != 0) output.WriteByte(0);
            BitConverter.TryWriteBytes(main.AsSpan(mapsAt + 4 + 4 * index), (uint)(output.Length - mapsAt));
            output.Write(data);
        }
        while (output.Length % 16 != 0) output.WriteByte(0);
        var result = output.ToArray();
        main.AsSpan(mapsAt, 4 + 4 * maps.Keys.Max() + 4).CopyTo(result.AsSpan(mapsAt));
        return result;
    }

    // A unit copy's "cut" and "keep": a box in a joint's space.
    public sealed record Box(uint Space, double[] Lo, double[] Hi);

    // Removes pieces from every mesh: each piece a cut box holds whole, and, when keep lists boxes, each piece none of them
    // holds whole. A removed piece's triangles collapse onto their first vertex, so no offset or count in the unit moves.
    // Returns the GPU part and, per box (cut boxes, then keep boxes), how many vertices it took.
    public static (byte[] Gpu, int[] Taken) Cut(byte[] main, byte[] gpuIn, IReadOnlyList<Box> cut, IReadOnlyList<Box> keep)
    {
        var gpu = gpuIn.ToArray();
        var unit = Read(main, gpu, []);
        var boxes = cut.Concat(keep).ToList();
        var spaces = boxes.Select(b => unit.Names.IndexOf(b.Space) is var j and >= 0 ? Invert(unit.World[j])
            : throw new InvalidDataException($"the unit has no joint 0x{b.Space:X8}.")).ToArray();
        var taken = new int[boxes.Count];
        foreach (var mesh in unit.Meshes)
        {
            var s = unit.Streams[mesh.Stream];
            var vertices = MeshVertices(unit, (int)U32(main, 0x58), mesh, s);
            Collapse(gpu, mesh, s, vertices.First, Removed(gpu, mesh, s, vertices, new(boxes, spaces, cut.Count), taken));
        }
        return (gpu, taken);
    }

    // A unit edit's "erase": every triangle whose three corners lie in one box is left out, in every mesh (render and shadow,
    // every LOD), collapsed onto its first corner as Cut does, so a hole can be opened in a piece that is one with the rest
    // of the model. Returns the GPU part and, per box, how many triangles it took.
    public static (byte[] Gpu, int[] Taken) Erase(byte[] main, byte[] gpuIn, IReadOnlyList<Box> boxes)
    {
        var gpu = gpuIn.ToArray();
        var unit = Read(main, gpu, []);
        var spaces = boxes.Select(b => unit.Names.IndexOf(b.Space) is var j and >= 0 ? Invert(unit.World[j])
            : throw new InvalidDataException($"the unit has no joint 0x{b.Space:X8}.")).ToArray();
        var taken = new int[boxes.Count];
        foreach (var mesh in unit.Meshes)
        {
            var s = unit.Streams[mesh.Stream];
            var v = MeshVertices(unit, (int)U32(main, 0x58), mesh, s);
            var size = s.IndexType == 0 ? 2 : 4;
            foreach (var g in mesh.Groups)
            {
                var indices = Indices(gpu, s, g, v);
                for (var t = 0; t + 2 < indices.Length; t += 3)
                {
                    var box = Enumerable.Range(0, boxes.Count).FirstOrDefault(b => Enumerable.Range(t, 3).All(q => Transform(v.Unit[indices[q]], spaces[b]) is var p
                        && p[0] >= boxes[b].Lo[0] && p[0] <= boxes[b].Hi[0] && p[1] >= boxes[b].Lo[1] && p[1] <= boxes[b].Hi[1] && p[2] >= boxes[b].Lo[2] && p[2] <= boxes[b].Hi[2]), -1);
                    if (box < 0) continue;
                    taken[box]++;
                    var at = (int)s.IbOffset + size * (int)(g.IndexOffset + t);
                    gpu.AsSpan(at, size).CopyTo(gpu.AsSpan(at + size));
                    gpu.AsSpan(at, size).CopyTo(gpu.AsSpan(at + 2 * size));
                }
            }
        }
        return (gpu, taken);
    }

    sealed record CutBoxes(List<Box> All, double[][] Spaces, int Cuts);

    // The mesh's vertices whose pieces go: in a cut box (the first cut boxes), or with keep boxes, in none of those.
    static bool[] Removed(byte[] gpu, UnitMeshRecord mesh, MeshStream s, Vertices vertices, CutBoxes boxes, int[] taken)
    {
        var (all, spaces, cuts) = (boxes.All, boxes.Spaces, boxes.Cuts);
        var removed = new bool[vertices.Slot.Length];
        foreach (var piece in Pieces(gpu, mesh, s, vertices))
        {
            var inCut = Enumerable.Range(0, cuts).FirstOrDefault(b => Holds(all[b], spaces[b], vertices, piece), -1);
            var inKeep = Enumerable.Range(cuts, all.Count - cuts).FirstOrDefault(b => Holds(all[b], spaces[b], vertices, piece), -1);
            var box = inCut >= 0 ? inCut : inKeep;
            if (box >= 0) taken[box] += piece.Count;
            if (inCut < 0 && (all.Count == cuts || inKeep >= 0)) continue;
            foreach (var k in piece) removed[k] = true;
        }
        return removed;
    }

    static bool Holds(Box box, double[] space, Vertices v, List<int> piece) => piece.All(k => Transform(v.Unit[k], space) is var p
        && p[0] >= box.Lo[0] && p[0] <= box.Hi[0] && p[1] >= box.Lo[1] && p[1] <= box.Hi[1] && p[2] >= box.Lo[2] && p[2] <= box.Hi[2]);

    // Each removed triangle's three indices made its first: drawn as nothing, with every count and offset kept.
    static void Collapse(byte[] gpu, UnitMeshRecord mesh, MeshStream s, int firstVertex, bool[] removed)
    {
        var size = s.IndexType == 0 ? 2 : 4;
        foreach (var g in mesh.Groups)
            for (var t = 0; t + 2 < g.IndexCount; t += 3)
            {
                var at = (int)s.IbOffset + size * (int)(g.IndexOffset + t);
                var first = size == 2 ? BitConverter.ToUInt16(gpu, at) : (int)U32(gpu, at);
                if (!removed[first + (int)g.VertexOffset - firstVertex]) continue;
                gpu.AsSpan(at, size).CopyTo(gpu.AsSpan(at + size));
                gpu.AsSpan(at, size).CopyTo(gpu.AsSpan(at + 2 * size));
            }
    }

    // A mesh's vertices at rest in unit space: a skinned one's through its skeleton map, a rigid one's on its joint.
    static Vertices MeshVertices(Unit unit, int mapsAt, UnitMeshRecord mesh, MeshStream s)
    {
        var items = s.Items.ToList();
        var offsets = ItemOffsets(s);
        var position = items.FindIndex(i => i.Type == 0);
        if (position < 0 || items[position].Format != 2) throw new InvalidDataException("a mesh of the unit keeps its positions in a format HellForge cannot read.");
        if (mesh.SkeletonMap >= 0)
        {
            var bone = items.FindIndex(i => i.Type == 6 && i.Format == 28);
            if (mapsAt == 0 || bone < 0 || offsets[position] != 0) throw new InvalidDataException("a skinned mesh of the unit is not laid out as HellForge reads one.");
            var map = ReadMap(unit.Main, mapsAt + (int)U32(unit.Main, mapsAt + 4 + 4 * mesh.SkeletonMap));
            return ReadVertices(unit, map, mesh, s, offsets[bone]);
        }
        if (mesh.Joint >= unit.World.Count) throw new InvalidDataException("a mesh of the unit names a joint it does not have.");
        var first = (int)mesh.Groups.Min(g => g.VertexOffset);
        var n = (int)mesh.Groups.Max(g => g.VertexOffset + g.Vertices) - first;
        var place = unit.World[(int)mesh.Joint];
        var pos = new double[n][];
        for (var k = 0; k < n; k++)
        {
            var at = (int)s.VbOffset + (first + k) * (int)s.Stride + offsets[position];
            pos[k] = Transform([F32(unit.Gpu, at), F32(unit.Gpu, at + 4), F32(unit.Gpu, at + 8)], place);
        }
        return new(first, new int[n], pos, new bool[n]);
    }

    // ---- 4x4 matrices as the unit stores them: row-major, row vectors (p' = p * M), translation in the last row ----
    static double[] Matrix(byte[] b, int at) => [.. Enumerable.Range(0, 16).Select(k => (double)F32(b, at + 4 * k))];

    static double[] Transform(double[] p, double[] m) =>
        [p[0] * m[0] + p[1] * m[4] + p[2] * m[8] + m[12], p[0] * m[1] + p[1] * m[5] + p[2] * m[9] + m[13], p[0] * m[2] + p[1] * m[6] + p[2] * m[10] + m[14]];

    static double[] Multiply(double[] a, double[] b) =>
        [.. Enumerable.Range(0, 16).Select(q => Enumerable.Range(0, 4).Sum(k => a[4 * (q / 4) + k] * b[4 * k + q % 4]))];

    // An affine inverse: the 3x3 part's adjugate over its determinant (joints may carry scale), then the translation.
    static double[] Invert(double[] m)
    {
        double A(int r, int c) => m[4 * r + c];
        var c00 = A(1, 1) * A(2, 2) - A(1, 2) * A(2, 1);
        var c01 = A(1, 2) * A(2, 0) - A(1, 0) * A(2, 2);
        var c02 = A(1, 0) * A(2, 1) - A(1, 1) * A(2, 0);
        var det = A(0, 0) * c00 + A(0, 1) * c01 + A(0, 2) * c02;
        if (Math.Abs(det) < 1e-12) throw new InvalidDataException("a joint's world transform cannot be inverted.");
        double[] r =
        [
            c00 / det, (A(0, 2) * A(2, 1) - A(0, 1) * A(2, 2)) / det, (A(0, 1) * A(1, 2) - A(0, 2) * A(1, 1)) / det, 0,
            c01 / det, (A(0, 0) * A(2, 2) - A(0, 2) * A(2, 0)) / det, (A(0, 2) * A(1, 0) - A(0, 0) * A(1, 2)) / det, 0,
            c02 / det, (A(0, 1) * A(2, 0) - A(0, 0) * A(2, 1)) / det, (A(0, 0) * A(1, 1) - A(0, 1) * A(1, 0)) / det, 0,
            0, 0, 0, 1,
        ];
        var t = Transform([-m[12], -m[13], -m[14]], r);
        r[12] = t[0]; r[13] = t[1]; r[14] = t[2];
        return r;
    }
}
