using static HellForge.Core.GameData.UnitMesh;
using MeshStream = HellForge.Core.GameData.UnitMesh.Stream;

namespace HellForge.Core.GameData;

// A unit edit's "tiles": pieces of a game unit's meshes moved from one visibility tile to another. The integer part of a
// vertex's first UV set's u is its tile: the unit's visibility masks (VisibilityMaskComponentData, up to 64 named masks,
// each a tile index) hide and show whole tiles, which is how an enemy's armour comes off and its gore shows. Moving part
// of a tile to a free one gives that part a look of its own, which a mod's own mask names switch. The u keeps its fraction,
// so the textures sample as before. Applied in every render and shadow mesh of every LOD; nothing else in the unit
// changes. A piece is triangles joined by shared vertices or equal positions, all on the tile; it moves when most of its
// vertices are heaviest on one of the entry's joints, or always for an entry without joints (a whole tile merged into
// another, which frees its number).
public static class UnitTiles
{
    public sealed record Entry(int From, int To, IReadOnlyList<uint> Joints);

    const int RenderMesh = 0x9, ShadowMesh = 0xA;

    static uint U32(byte[] b, int at) => BitConverter.ToUInt32(b, at);
    static float F32(byte[] b, int at) => BitConverter.ToSingle(b, at);

    // Returns the GPU part and, per entry, how many vertices it moved. Entries apply in order.
    public static (byte[] Gpu, int[] Moved) Apply(byte[] main, byte[] gpuIn, IReadOnlyList<Entry> entries)
    {
        var gpu = gpuIn.ToArray();
        var names = JointNames(main);
        var wanted = entries.Select(e => e.Joints.Select(j => names.IndexOf(j) is var i and >= 0 ? i
            : throw new InvalidDataException($"the unit has no joint 0x{j:X8}.")).ToHashSet()).ToList();
        var streams = Streams(main);
        var meshes = Meshes(main).Where(m => m.Type is RenderMesh or ShadowMesh && m.Stream >= 0).ToList();
        if (meshes.Count == 0) throw new InvalidDataException("the unit has no render meshes.");

        var readers = meshes.Select(m => Read(main, gpu, streams[m.Stream], m)).ToList();
        var pieces = readers.Select(r => Pieces(gpu, r).ToList()).ToList();
        var moved = new int[entries.Count];
        for (var e = 0; e < entries.Count; e++)
        {
            CheckEntry(entries[e], readers);
            for (var r = 0; r < readers.Count; r++)
                foreach (var piece in pieces[r].Where(p => Takes(readers[r], p, entries[e], wanted[e])))
                {
                    foreach (var k in piece) SetTile(gpu, readers[r], k, entries[e].To - entries[e].From);
                    moved[e] += piece.Count;
                }
        }
        return (gpu, moved);
    }

    // The game draws tiles 0 to 31 only: the mask the shader reads is 32 bits. A tile by joints needs a free tile; a
    // whole tile may join one in use.
    static void CheckEntry(Entry e, List<Mesh> readers)
    {
        if (e.To is < 0 or > 31 || e.From is < 0 or > 31) throw new InvalidDataException("a tile is 0 to 31 (the game draws no others).");
        if (e.Joints.Count > 0 && readers.Any(r => r.Tile.Where((t, k) => r.Used[k] && t == e.To).Any()))
            throw new InvalidDataException($"tile {e.To} is already used by the unit's meshes.");
    }

    // A piece's tile is its vertices' most common; an entry with joints takes it when most of its vertices are on them.
    static bool Takes(Mesh r, List<int> piece, Entry e, HashSet<int> joints) =>
        piece.GroupBy(k => r.Tile[k]).MaxBy(g => g.Count())!.Key == e.From
        && (joints.Count == 0 || piece.Count(k => joints.Contains(r.Joint[k])) * 2 > piece.Count);

    // A mesh's vertices as the edit sees them: tile, heaviest joint (scene graph index), rest position, and whether a
    // triangle uses it.
    sealed record Mesh(UnitMeshRecord Record, MeshStream Stream, int First, int UvAt, uint UvFormat, int[] Tile, int[] Joint, float[][] Position, bool[] Used);

    // Where a vertex keeps what the edit reads: byte offsets in the vertex, -1 when absent.
    sealed record Layout(int Position, int Uv, uint UvFormat, int Bone, int Weight, uint WeightFormat);

    static Layout ReadLayout(MeshStream s)
    {
        var items = s.Items.ToList();
        var offsets = ItemOffsets(s);
        int Find(uint type) => items.FindIndex(i => i.Type == type && i.Layer == 0);
        int At(int i) => i < 0 ? -1 : offsets[i];
        var (position, uv, bone, weight) = (Find(0), Find(4), Find(6), Find(7));
        if (position < 0 || items[position].Format != 2) throw new InvalidDataException("a mesh of the unit keeps its positions in a format HellForge cannot read.");
        if (uv < 0 || items[uv].Format is not (1 or 33)) throw new InvalidDataException("a mesh of the unit keeps its first UV set in a format HellForge cannot read.");
        if (bone >= 0 && items[bone].Format != 28) throw new InvalidDataException("a mesh of the unit keeps its bone indices in a format HellForge cannot read.");
        if (weight >= 0 && items[weight].Format is not (0 or 35)) throw new InvalidDataException("a mesh of the unit keeps its bone weights in a format HellForge cannot read.");
        return new(At(position), At(uv), items[uv].Format, At(bone), At(weight), weight < 0 ? 0 : items[weight].Format);
    }

    static Mesh Read(byte[] main, byte[] gpu, MeshStream s, UnitMeshRecord mesh)
    {
        var layout = ReadLayout(s);
        var first = (int)mesh.Groups.Min(g => g.VertexOffset);
        var n = (int)mesh.Groups.Max(g => g.VertexOffset + g.Vertices) - first;
        var m = new Mesh(mesh, s, first, layout.Uv, layout.UvFormat, new int[n], new int[n], new float[n][], new bool[n]);
        var lists = RemapLists(main, mesh);
        for (var gi = 0; gi < mesh.Groups.Count; gi++)
        {
            var list = lists?.Lists[lists.Lists.Count == mesh.Groups.Count ? gi : 0];
            foreach (var k in Indices(gpu, s, mesh.Groups[gi], first, n).Where(k => !m.Used[k]))
            {
                m.Used[k] = true;
                var at = (int)s.VbOffset + (first + k) * (int)s.Stride;
                m.Position[k] = [F32(gpu, at + layout.Position), F32(gpu, at + layout.Position + 4), F32(gpu, at + layout.Position + 8)];
                m.Tile[k] = (int)Math.Floor(U(gpu, m, k));
                m.Joint[k] = list == null || layout.Bone < 0 ? (int)mesh.Joint : lists!.Joints[Slot(gpu, at, layout, list)];
            }
        }
        return m;
    }

    // The vertex's heaviest bone as a map slot.
    static int Slot(byte[] gpu, int at, Layout layout, List<int> list)
    {
        var heaviest = 0;
        var best = double.MinValue;
        for (var q = 0; q < 4 && layout.Weight >= 0; q++)
        {
            var w = layout.WeightFormat == 35 ? (double)BitConverter.ToHalf(gpu, at + layout.Weight + 2 * q) : F32(gpu, at + layout.Weight + 4 * q);
            if (w > best) { best = w; heaviest = q; }
        }
        var b = gpu[at + layout.Bone + heaviest];
        return b < list.Count ? list[b] : throw new InvalidDataException("a vertex of the unit names a bone past its remap list.");
    }

    // A mesh's skeleton map: its joints (scene graph indices) and its remap lists (map slots), or null.
    sealed record Remaps(int[] Joints, List<List<int>> Lists);

    static Remaps? RemapLists(byte[] m, UnitMeshRecord mesh)
    {
        var mapsAt = (int)U32(m, 0x58);
        if (mesh.SkeletonMap < 0 || mapsAt == 0) return null;
        if (mesh.SkeletonMap >= (int)U32(m, mapsAt)) throw new InvalidDataException("a mesh of the unit names a skeleton map it does not have.");
        var at = mapsAt + (int)U32(m, mapsAt + 4 + 4 * mesh.SkeletonMap);
        var count = (int)U32(m, at);
        var lists = UnitRig.RemapLists(m, at + (int)U32(m, at + 12));
        if (lists.SelectMany(l => l).Any(e => e >= count)) throw new InvalidDataException("a mesh's skeleton map remaps a bone past its joints.");
        return new([.. Enumerable.Range(0, count).Select(q => (int)U32(m, at + (int)U32(m, at + 8) + 4 * q))], lists);
    }

    static double U(byte[] gpu, Mesh m, int k)
    {
        var at = (int)m.Stream.VbOffset + (m.First + k) * (int)m.Stream.Stride + m.UvAt;
        return m.UvFormat == 1 ? F32(gpu, at) : (double)BitConverter.ToHalf(gpu, at);
    }

    static void SetTile(byte[] gpu, Mesh m, int k, int by)
    {
        var at = (int)m.Stream.VbOffset + (m.First + k) * (int)m.Stream.Stride + m.UvAt;
        var u = U(gpu, m, k) + by;
        if (m.UvFormat == 1) BitConverter.TryWriteBytes(gpu.AsSpan(at, 4), (float)u);
        else
        {
            // A higher tile has coarser half floats: a u rounded up into the next tile is stepped back below it.
            var half = (Half)u;
            if (Math.Floor((double)half) > Math.Floor(u)) half = BitConverter.UInt16BitsToHalf((ushort)(BitConverter.HalfToUInt16Bits(half) - 1));
            BitConverter.TryWriteBytes(gpu.AsSpan(at, 2), half);
        }
        if ((int)Math.Floor(U(gpu, m, k)) != m.Tile[k] + by) throw new InvalidDataException("a vertex's UV cannot hold its new tile.");
        m.Tile[k] += by;
    }

    // The mesh's pieces: triangles joined by shared vertices and by equal positions (split normals and UVs). A piece's tile
    // is its vertices' most common: a half-float u near a tile's end rounds up to the next tile's start.
    static IEnumerable<List<int>> Pieces(byte[] gpu, Mesh m)
    {
        var n = m.Tile.Length;
        var parent = Enumerable.Range(0, n).ToArray();
        int Find(int a) { while (parent[a] != a) a = parent[a] = parent[parent[a]]; return a; }
        void Join(int a, int b) { a = Find(a); b = Find(b); if (a != b) parent[a] = b; }
        foreach (var g in m.Record.Groups)
        {
            var indices = Indices(gpu, m.Stream, g, m.First, n);
            for (var t = 0; t + 2 < indices.Length; t += 3)
            {
                Join(indices[t], indices[t + 1]);
                Join(indices[t], indices[t + 2]);
            }
        }
        var byPos = new Dictionary<(float, float, float, int), int>();
        for (var k = 0; k < n; k++)
            if (m.Used[k] && !byPos.TryAdd((m.Position[k][0], m.Position[k][1], m.Position[k][2], m.Tile[k]), k))
                Join(k, byPos[(m.Position[k][0], m.Position[k][1], m.Position[k][2], m.Tile[k])]);
        return Enumerable.Range(0, n).Where(k => m.Used[k]).GroupBy(Find).Select(g => g.ToList());
    }

    // A group's indices as the mesh's own vertex numbers.
    static int[] Indices(byte[] gpu, MeshStream s, Group g, int first, int n)
    {
        var size = s.IndexType == 0 ? 2 : 4;
        var list = Enumerable.Range(0, (int)g.IndexCount).Select(t => (int)s.IbOffset + size * (int)(g.IndexOffset + t))
            .Select(at => (size == 2 ? BitConverter.ToUInt16(gpu, at) : (int)U32(gpu, at)) + (int)g.VertexOffset - first).ToArray();
        return list.All(k => k >= 0 && k < n) ? list : throw new InvalidDataException("a mesh of the unit has an index outside its vertices.");
    }

    static List<uint> JointNames(byte[] main)
    {
        var sg = (int)U32(main, 0x34);
        var n = sg == 0 ? 0 : (int)U32(main, sg);
        return [.. Enumerable.Range(0, n).Select(i => U32(main, sg + 16 + 128 * n + 4 * n + 4 * i))];
    }
}
