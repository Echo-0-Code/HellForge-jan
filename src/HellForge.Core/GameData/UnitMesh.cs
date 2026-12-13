using System.Globalization;
using System.Text.RegularExpressions;

namespace HellForge.Core.GameData;

// A mod's own mesh in a copy of one of the game's models (a data spec's "mesh" on a unit copy). Every render and shadow
// mesh in every LOD gets the geometry in its vertex stream's own layout; joints, skeleton, materials, LODs and counts
// stay. The mesh is rigid on the main bone (the joint the first render mesh's group 0 remaps bone 0 to: a weapon's
// boss), each mesh naming the bone index its own group-0 remap gives that joint, with cull boxes rebuilt around it.
// Each mesh is placed by that joint's inverse bind in its own skeleton map, which differs between render and shadow
// meshes (a BR-14's by 0.2 m), so the OBJ lands where the first render mesh puts it (or, with unitSpace, at its own
// coordinates in the unit). The layout is HellForge's research (artifacts/models/FORMAT.md in the research repository),
// checked against every unit of the supported build. What it does not cover is refused, never guessed: geometry in
// another resource, data after the streams, rotated mesh joints, meshes culled by another body, unknown vertex formats.
// Physics, hitboxes and attachment points stay the base's. A mesh in parts rides the unit's joints instead (Parts).
public static class UnitMesh
{
    // Joints: per vertex, the joint it rides in a mesh in parts (null: the main bone); null for a mesh rigid on the main bone.
    public sealed record Mesh(IReadOnlyList<double[]> Positions, IReadOnlyList<double[]> Normals, IReadOnlyList<double[]> Uvs, IReadOnlyList<int> Triangles,
        IReadOnlyList<string?>? Joints = null)
    {
        // Per vertex, its second UV set, which the game's paint shader repeats its scratches and camouflage over (null: Uvs).
        public IReadOnlyList<double[]>? DetailUvs { get; init; }
        public double[] DetailUv(int v) => (DetailUvs ?? Uvs)[v];
    }

    const int RenderMesh = 0x9, ShadowMesh = 0xA;
    // A mesh's kind without its flag bits: the tanks' render meshes are 0x89 and 0x189 (flags 0x80, 0x100 over a render
    // mesh 9; the FRVs' are plain 9). Their vertices are written in their stream's own layout like any other, so the flags
    // stay as they are. Other high bits are not known, so such a mesh is left alone.
    // A mesh that is both (0xB: bit 1 drawn, bit 2 casts the shadow, like the tank guns' nearest LOD, 0x10B) counts as a render
    // mesh; left alone, it shows the game's own model up close.
    static uint Kind(uint type) => (type & ~0x1FFu) != 0 ? type : (type & 0x7F) == (RenderMesh | ShadowMesh) ? RenderMesh : type & 0x7F;

    internal sealed record Item(uint Type, uint Format, uint Layer);
    internal sealed record Stream(int At, IReadOnlyList<Item> Items, uint Vertices, uint Stride, uint Indices, uint IndexType, uint VbOffset, uint VbSize, uint IbOffset, uint IbSize);
    internal sealed record Group(uint Material, uint VertexOffset, uint Vertices, uint IndexOffset, uint IndexCount, uint Id);
    internal sealed record UnitMeshRecord(int At, uint Type, uint AabbJoint, uint Joint, int Stream, IReadOnlyList<Group> Groups, int GroupsAt, int SkeletonMap);
    // The copied unit as Replace rewrites it: its main part (written in place), its GPU part, its meshes and the ones that
    // get the mod's geometry.
    sealed record Model(byte[] Main, byte[] Gpu, List<UnitMeshRecord> Meshes, HashSet<int> Replaced, Dictionary<int, Bind> Binds,
        Dictionary<int, Parted>? Parts = null);
    // What a part rides: a joint, and the joint whose material it is drawn with (-1: its own).
    readonly record struct Ride(int Joint, int Like);
    // A replaced mesh's vertices of a mesh in parts as that mesh stores them: each one's group and bone index in it,
    // position, normal and tangent in the mesh's bind space, and their box.
    sealed record Parted(int[] Groups, int[] Bones, double[][] Positions, double[][] Normals, (double[] T, int Sign)[] Tangents, double[] Lo, double[] Hi, double Radius);
    // How a replaced mesh holds the geometry: the bone index its vertices name, what they are moved by, and where the
    // mesh places its vertices in the unit.
    sealed record Bind(int Bone, double[] Shift, double[] At);
    // Where a mesh puts a vertex bound to the main joint: that joint's inverse bind translation, and the bone index that
    // names it in the mesh's group-0 remap list (-1 without a skeleton map).
    sealed record Placed(double[] T, int Bone);
    // The mod's geometry with its tangents.
    sealed record Geometry(Mesh Mesh, List<(double[] T, int Sign)> Tangents);
    // A mesh's vertices and its groups' index lists, as they go into the rewritten stream.
    sealed record Block(int Mesh, byte[] Vertices, int Count, List<List<uint>> Lists);

    static uint U32(byte[] b, int at) => BitConverter.ToUInt32(b, at);
    static int I32(byte[] b, int at) => BitConverter.ToInt32(b, at);
    static float F32(byte[] b, int at) => BitConverter.ToSingle(b, at);

    // Format id -> size in bytes (FORMAT.md's vertex item formats).
    internal static int FormatSize(uint format) => format switch
    {
        0 or 4 or 21 or 28 or 29 or 30 => 4, 1 or 22 => 8, 2 or 23 => 12, 3 or 24 => 16, 25 => 1, 26 or 32 => 2, 27 => 3,
        33 => 4, 34 => 6, 35 => 8,
        _ => throw new InvalidDataException($"vertex format {format} is not one HellForge knows.")
    };

    // cullMargin: metres the cull boxes of a mesh in parts grow by each way, for a part its joint carries far from its rest place.
    public static (byte[] Main, byte[] Gpu) Replace(byte[] mainIn, byte[] gpu, Mesh mesh, bool unitSpace = false, double cullMargin = 0)
    {
        if (mesh.Positions.Count == 0 || mesh.Triangles.Count == 0) throw new InvalidDataException("the mesh has no triangles.");
        var main = mainIn.ToArray();
        if (BitConverter.ToUInt64(main, 0x10) != 0) throw new InvalidDataException("this model keeps its geometry in another resource; HellForge cannot replace it yet.");
        var streams = Streams(main);
        var meshes = Meshes(main);
        var joints = JointTranslations(main);
        if (streams.Count == 0 || meshes.Count == 0) throw new InvalidDataException("the model has no meshes.");
        var end = streams.Max(s => (long)s.IbOffset + s.IbSize);
        if ((end + 15) / 16 * 16 < gpu.Length) throw new InvalidDataException("the model has GPU data after its vertex streams; HellForge cannot replace it yet.");

        var replaced = Replaced(meshes, joints);
        var geometry = new Geometry(mesh, Tangents(mesh));
        var model = mesh.Joints == null
            ? new Model(main, gpu, meshes, replaced, Binds(main, meshes, joints, replaced, unitSpace))
            : new Model(main, gpu, meshes, replaced, [], Parts(main, meshes, replaced, geometry, cullMargin));
        var output = new MemoryStream();
        for (var si = 0; si < streams.Count; si++) WriteStream(model, streams[si], si, geometry, output);
        // a mesh in parts is in each mesh's bind space, as the game's own meshes are: placed by its mesh joint like theirs
        RebuildLodFooters(main, Meshes(main), i => replaced.Contains(i) && model.Parts == null ? model.Binds[i].At : joints[(int)meshes[i].Joint].T);
        return (main, output.ToArray());
    }

    // A joint's name hash, world matrix (row vectors: a point is p * World) and parent (itself at the root).
    sealed record Joint(uint Name, System.Numerics.Matrix4x4 World, int Parent);

    static List<Joint> Skeleton(byte[] m)
    {
        var base0 = (int)U32(m, 0x34);
        if (base0 == 0) return [];
        var n = (int)U32(m, base0);
        int world = base0 + 16 + 64 * n, parents = world + 64 * n, names = parents + 4 * n;
        return [.. Enumerable.Range(0, n).Select(i => new Joint(U32(m, names + 4 * i), Matrix(m, world + 64 * i), (int)(U32(m, parents + 4 * i) >> 16)))];
    }

    static System.Numerics.Matrix4x4 Matrix(byte[] m, int at) => new(
        F32(m, at), F32(m, at + 4), F32(m, at + 8), F32(m, at + 12), F32(m, at + 16), F32(m, at + 20), F32(m, at + 24), F32(m, at + 28),
        F32(m, at + 32), F32(m, at + 36), F32(m, at + 40), F32(m, at + 44), F32(m, at + 48), F32(m, at + 52), F32(m, at + 56), F32(m, at + 60));

    // A mesh in parts (Mesh.Joints, a data spec's "parts") is in the unit's own space at rest, each vertex riding a joint by
    // name, so a vehicle's wheels and turret move with their joints. A vehicle's meshes are skinned over most of its joints,
    // one bone list per group (a group is a material: the FRV's tyres are one). A part's triangles go in the first group
    // of each mesh whose bones reach its joint, and its vertices are stored by the inverse of where that bone (its bind
    // matrix times its joint's world matrix, Hellraiser's reading of a skinned vertex) puts them at rest. A mesh that
    // reaches the joint in no group (a far LOD, a shadow) holds the part on the nearest joint above it.
    // A part named joint@other rides the joint in the group that reaches the other: its material, so a tank's tread can
    // ride a pod that steers.
    static Dictionary<int, Parted> Parts(byte[] m, List<UnitMeshRecord> meshes, HashSet<int> replaced, Geometry geometry, double cullMargin)
    {
        var skeleton = Skeleton(m);
        var first = replaced.Where(i => Kind(meshes[i].Type) == RenderMesh).DefaultIfEmpty(replaced.Min()).Min();
        var mainJoint = MainJoint(m, meshes[first]);
        int Named(string name)
        {
            var hash = UnitJoints.Hash(name);   // a joint the game names only by hash: "#" and its 8 hex digits
            var index = skeleton.FindIndex(j => j.Name == hash);
            return index >= 0 ? index : throw new InvalidDataException($"the model has no joint named {name}.");
        }
        var byName = geometry.Mesh.Joints!.OfType<string>().Distinct().ToDictionary(name => name, name => name.Split('@') switch
        {
            [var joint] => new Ride(Named(joint), -1),
            [var joint, var like] => new Ride(Named(joint), Named(like)),
            _ => throw new InvalidDataException($"the part {name} names more than a joint and the joint whose material it takes."),
        });
        var wanted = geometry.Mesh.Joints!.Select(name => name == null ? new Ride(mainJoint, -1) : byName[name]).ToArray();
        if (wanted.Any(r => r.Joint < 0)) throw new InvalidDataException("the model's first render mesh has no main bone for the parts without a joint.");
        var (drawn, lent) = Drawn(m, meshes, replaced, skeleton, wanted);
        var parts = new Dictionary<int, Parted>();
        var claimed = new HashSet<int>();
        foreach (var i in replaced)
        {
            if (SkeletonMap(m, meshes[i]) is not { } map) throw new InvalidDataException("a mesh of the model has no skeleton map, so parts cannot ride their joints.");
            var remaps = GroupRemaps(m, meshes[i]);
            if (claimed.Add(meshes[i].SkeletonMap)) Claim(m, map, remaps, skeleton, wanted.ToHashSet(), ride => drawn.ContainsKey((i, ride)), lent);
            var placed = new Dictionary<Ride, (int Group, int Bone, System.Numerics.Matrix4x4 Inverse)>();
            // A part's group and bone in this mesh: the first group whose bones reach its joint (the FRV's tyres are a group
            // of their own, drawn with their own material), else the nearest joint above it any group reaches.
            (int, int, System.Numerics.Matrix4x4) Place(Ride ride)
            {
                if (placed.TryGetValue(ride, out var known)) return known;
                for (var at = ride.Joint; ; at = skeleton[at].Parent)
                {
                    if (Bone(m, map.Joints, remaps, at, drawn.GetValueOrDefault((i, ride), -1), lent) is var (g, bone))
                    {
                        var rest = Matrix(m, map.Matrices + 64 * remaps[g][bone]) * skeleton[at].World;
                        if (!System.Numerics.Matrix4x4.Invert(rest, out var inverse)) throw new InvalidDataException("a bone of the model has a bind that cannot be undone.");
                        return placed[ride] = (g, bone, inverse);
                    }
                    if (skeleton[at].Parent == at || at == 0) throw new InvalidDataException("a mesh of the model reaches neither a part's joint nor any joint above it.");
                }
            }
            var mesh = geometry.Mesh;
            var count = mesh.Positions.Count;
            var (groups, bones, positions, normals, tangents) = (new int[count], new int[count], new double[count][], new double[count][], new (double[], int)[count]);
            double[] lo = [double.MaxValue, double.MaxValue, double.MaxValue], hi = [double.MinValue, double.MinValue, double.MinValue];
            var radius = 0.0;
            // The box is round the mesh's own joint, and holds the model where it stands at rest. The stored vertices don't say
            // where that is: each one is in its own bone's bind space, so parts on joints a spec moved would pile up in the middle.
            var middle = skeleton[(int)meshes[i].Joint].World.Translation;
            for (var v = 0; v < count; v++)
            {
                var (group, bone, inverse) = Place(wanted[v]);
                groups[v] = group;
                bones[v] = bone;
                positions[v] = Point(mesh.Positions[v], inverse);
                normals[v] = Direction(mesh.Normals[v], inverse);
                tangents[v] = (Direction(geometry.Tangents[v].T, inverse), geometry.Tangents[v].Sign);
                double[] rest = [mesh.Positions[v][0] - middle.X, mesh.Positions[v][1] - middle.Y, mesh.Positions[v][2] - middle.Z];
                for (var k = 0; k < 3; k++) { lo[k] = Math.Min(lo[k], rest[k]); hi[k] = Math.Max(hi[k], rest[k]); }
                radius = Math.Max(radius, Math.Sqrt(Dot(rest, rest)));
            }
            parts[i] = new(groups, bones, positions, normals, tangents, [.. lo.Select(x => x - cullMargin)], [.. hi.Select(x => x + cullMargin)], radius + cullMargin * Math.Sqrt(3));
        }
        return parts;
    }

    // The first group that reaches a joint and the joint's bone in it, or only the group given (-1: any, by no lent slot).
    static (int Group, int Bone)? Bone(byte[] m, int joints, int[][] remaps, int joint, int only, HashSet<(int Joints, int Slot)> lent)
    {
        for (var g = Math.Max(only, 0); g < (only < 0 ? remaps.Length : only + 1); g++)
            if (Array.FindIndex(remaps[g], e => SlotJoint(m, joints, e) == joint && (only >= 0 || !lent.Contains((joints, e)))) is >= 0 and var bone) return (g, bone);
        return null;
    }

    // The group of each mesh that draws a part named joint@other: the first that reaches the other joint, with one of its
    // map slots no part wants pointed at the part's joint. A mesh without such a group (a shadow) has no entry. For every
    // mesh before any part is placed, as meshes share maps and a slot may be the other joint's own. Lent: the slots pointed
    // at a part's joint, which are not for that joint's plain parts (a pod's frame is no tread).
    static (Dictionary<(int Mesh, Ride), int> Groups, HashSet<(int Joints, int Slot)> Lent) Drawn(byte[] m, List<UnitMeshRecord> meshes, HashSet<int> replaced, List<Joint> skeleton, Ride[] rides)
    {
        var joints = rides.Select(r => r.Joint).ToHashSet();
        var drawn = new Dictionary<(int Mesh, Ride), int>();
        var lent = new HashSet<(int, int)>();
        foreach (var i in replaced)
            foreach (var ride in rides.Where(r => r.Like >= 0).Distinct())
                if (SkeletonMap(m, meshes[i]) is { } map && Array.FindIndex(GroupRemaps(m, meshes[i]), list => list.Any(e => SlotJoint(m, map.Joints, e) == ride.Like)) is >= 0 and var group)
                    drawn[(i, ride)] = group;
        foreach (var ((i, ride), group) in drawn)
        {
            var map = SkeletonMap(m, meshes[i])!.Value;
            var slots = GroupRemaps(m, meshes[i])[group];
            if (slots.Any(e => SlotJoint(m, map.Joints, e) == ride.Joint)) continue;
            var free = Array.FindIndex(slots, e => !joints.Contains(SlotJoint(m, map.Joints, e)));
            if (free < 0) throw new InvalidDataException($"more parts take one material than the {slots.Length} joints it can ride in the model.");
            Repoint(m, map.Joints, map.Matrices, slots[free], skeleton, ride.Joint);
            lent.Add((map.Joints, slots[free]));
        }
        return (drawn, lent);
    }

    static int SlotJoint(byte[] m, int joints, int slot) => (int)U32(m, joints + 4 * slot);

    // A map slot pointed at another joint, bound at rest as the game's own slots are (inverse world).
    static void Repoint(byte[] m, int joints, int matrices, int slot, List<Joint> skeleton, int joint)
    {
        if (!System.Numerics.Matrix4x4.Invert(skeleton[joint].World, out var bind)) throw new InvalidDataException("a joint of the model has a rest pose that cannot be undone.");
        BitConverter.TryWriteBytes(m.AsSpan(joints + 4 * slot), (uint)joint);
        float[] f = [bind.M11, bind.M12, bind.M13, bind.M14, bind.M21, bind.M22, bind.M23, bind.M24, bind.M31, bind.M32, bind.M33, bind.M34, bind.M41, bind.M42, bind.M43, bind.M44];
        for (var k = 0; k < 16; k++) BitConverter.TryWriteBytes(m.AsSpan(matrices + 64 * slot + 4 * k), f[k]);
    }

    // A tank's gun meshes bind only the elevation and barrels, so a turret part on traverse would pitch with the gun. A
    // group-0 map slot no part wants is pointed at a wanted joint no group reaches. A joint another group reaches stays
    // with that group, so its parts keep that group's material (a tank's track parents: the tread, not the body).
    static void Claim(byte[] m, (int Joints, int Matrices, int Count, int[] Remap) map, int[][] remaps, List<Joint> skeleton, HashSet<Ride> rides, Func<Ride, bool> drawn, HashSet<(int Joints, int Slot)> lent)
    {
        var wanted = rides.Select(r => r.Joint).ToHashSet();
        var missing = new Queue<int>(rides.Where(r => !drawn(r)).Select(r => r.Joint).Distinct()
            .Where(w => !remaps.Any(r => r.Any(e => SlotJoint(m, map.Joints, e) == w && !lent.Contains((map.Joints, e))))).OrderBy(w => w));
        foreach (var e in remaps[0].Where(e => !wanted.Contains(SlotJoint(m, map.Joints, e))).ToList())
        {
            if (missing.Count == 0) return;
            Repoint(m, map.Joints, map.Matrices, e, skeleton, missing.Dequeue());
        }
    }

    // A mesh's bone remap list for each of its groups (a group past the map's lists uses the first, as the game does).
    static int[][] GroupRemaps(byte[] m, UnitMeshRecord mesh)
    {
        var mapsAt = (int)U32(m, 0x58);
        var at = mapsAt + (int)U32(m, mapsAt + 4 + 4 * mesh.SkeletonMap);
        int count = (int)U32(m, at), remap = at + (int)U32(m, at + 12), lists = (int)U32(m, remap);
        var result = new int[mesh.Groups.Count][];
        for (var g = 0; g < result.Length; g++)
        {
            var list = g < lists ? g : 0;
            result[g] = lists == 0 ? [] : [.. Enumerable.Range(0, (int)U32(m, remap + 8 + 8 * list)).Select(q => (int)U32(m, remap + (int)U32(m, remap + 4 + 8 * list) + 4 * q))];
            if (result[g].Any(e => e >= count)) throw new InvalidDataException("a mesh's skeleton map remaps a bone past its joints.");
        }
        return result;
    }

    static double[] Point(double[] p, System.Numerics.Matrix4x4 m)
    {
        var q = System.Numerics.Vector3.Transform(new((float)p[0], (float)p[1], (float)p[2]), m);
        return [q.X, q.Y, q.Z];
    }

    static double[] Direction(double[] d, System.Numerics.Matrix4x4 m)
    {
        var q = System.Numerics.Vector3.TransformNormal(new((float)d[0], (float)d[1], (float)d[2]), m);
        return Normalize([q.X, q.Y, q.Z]);
    }

    // The render and shadow meshes that get the mod's geometry, each culled by its own joint, which is not rotated or scaled.
    static HashSet<int> Replaced(List<UnitMeshRecord> meshes, List<(double[] T, bool Plain)> joints)
    {
        var replace = Enumerable.Range(0, meshes.Count).Where(i => Kind(meshes[i].Type) is RenderMesh or ShadowMesh && meshes[i].Stream >= 0).ToHashSet();
        if (replace.Count == 0) throw new InvalidDataException("the model has no render meshes.");
        foreach (var i in replace)
        {
            if (meshes[i].AabbJoint != meshes[i].Joint) throw new InvalidDataException("the model is culled by a body of its own (a c_culling mesh); HellForge cannot replace it yet.");
            if (!joints[(int)meshes[i].Joint].Plain) throw new InvalidDataException("a mesh joint of the model is rotated or scaled; HellForge cannot replace it yet.");
        }
        return replace;
    }

    // Each replaced mesh's bone index and shift, so the geometry lands at one place: the OBJ's coordinates (unitSpace), or
    // where the first render mesh puts it.
    static Dictionary<int, Bind> Binds(byte[] m, List<UnitMeshRecord> meshes, List<(double[] T, bool Plain)> joints, HashSet<int> replaced, bool unitSpace)
    {
        var first = replaced.Where(i => Kind(meshes[i].Type) == RenderMesh).DefaultIfEmpty(replaced.Min()).Min();
        var main = MainJoint(m, meshes[first]);
        var place = replaced.ToDictionary(i => i, i => Placement(m, meshes[i], joints, main));
        double[] target = unitSpace ? [0, 0, 0] : place[first].T;
        return place.ToDictionary(p => p.Key, p => new Bind(Math.Max(p.Value.Bone, 0),
            [target[0] - p.Value.T[0], target[1] - p.Value.T[1], target[2] - p.Value.T[2]], p.Value.T));
    }

    // A mesh's skeleton map: (its joint indices' offset, its inverse binds' offset, its group-0 remap list), or null.
    static (int Joints, int Matrices, int Count, int[] Remap)? SkeletonMap(byte[] m, UnitMeshRecord mesh)
    {
        var mapsAt = (int)U32(m, 0x58);
        if (mesh.SkeletonMap < 0 || mapsAt == 0) return null;
        if (mesh.SkeletonMap >= (int)U32(m, mapsAt)) throw new InvalidDataException("a mesh of the model names a skeleton map it does not have.");
        var at = mapsAt + (int)U32(m, mapsAt + 4 + 4 * mesh.SkeletonMap);
        int count = (int)U32(m, at), remap = at + (int)U32(m, at + 12);
        var list = U32(m, remap) == 0 ? [] : Enumerable.Range(0, (int)U32(m, remap + 8)).Select(q => (int)U32(m, remap + (int)U32(m, remap + 4) + 4 * q)).ToArray();
        if (list.Length == 0) list = [0];
        if (list.Any(e => e >= count)) throw new InvalidDataException("a mesh's skeleton map remaps a bone past its joints.");
        return (at + (int)U32(m, at + 8), at + (int)U32(m, at + 4), count, list);
    }

    // The joint the mesh's group 0 binds bone index 0 to (-1 without a skeleton map).
    static int MainJoint(byte[] m, UnitMeshRecord mesh) =>
        SkeletonMap(m, mesh) is { } map ? (int)U32(m, map.Joints + 4 * map.Remap[0]) : -1;

    static Placed Placement(byte[] m, UnitMeshRecord mesh, List<(double[] T, bool Plain)> joints, int mainJoint)
    {
        if (SkeletonMap(m, mesh) is not { } map) return new(joints[(int)mesh.Joint].T, -1);
        var bone = Array.FindIndex(map.Remap, e => (int)U32(m, map.Joints + 4 * e) == mainJoint);
        if (bone < 0 || bone > 255) throw new InvalidDataException("a mesh of the model is not bound to the model's main bone; HellForge cannot replace it yet.");
        var matrix = map.Matrices + 64 * map.Remap[bone];
        for (var k = 0; k < 12; k++)
            if (Math.Abs(F32(m, matrix + 4 * k) - (k is 0 or 5 or 10 ? 1.0 : 0.0)) > 1e-5)
                throw new InvalidDataException("the model's main bone is bound rotated or scaled; HellForge cannot replace it yet.");
        return new([F32(m, matrix + 48), F32(m, matrix + 52), F32(m, matrix + 56)], bone);
    }

    // One vertex stream rewritten into output: its meshes' vertices, then their indices (u16, or u32 when a mesh needs
    // it), with the stream's and its groups' counts and offsets set in the model's main part.
    static void WriteStream(Model model, Stream s, int si, Geometry geometry, MemoryStream output)
    {
        var main = model.Main;
        var blocks = StreamBlocks(model, s, si, geometry, ItemOffsets(s));
        // a mesh that stays the game's keeps its vertices as they are
        var packed = VertexStream.Pack([.. blocks.Select(b => new VertexStream.Mesh(b.Vertices, b.Count, b.Lists, model.Replaced.Contains(b.Mesh)))], (int)s.Stride);
        Align(output);
        var vbOffset = (uint)output.Length;
        output.Write(packed.Vertices);
        Align(output);
        var ibOffset = (uint)output.Length;
        uint indexCount = 0;
        foreach (var (b, range) in blocks.Zip(packed.Meshes))
        {
            var m = model.Meshes[b.Mesh];
            indexCount = WriteIndices(main, m, range, indexCount, packed.Wide, output);
            if (model.Parts?.GetValueOrDefault(b.Mesh) is { } parted) WriteBox(main, m.At, parted.Lo, parted.Hi, parted.Radius);
            else if (model.Replaced.Contains(b.Mesh)) WriteBox(main, m.At, geometry, model.Binds[b.Mesh].Shift);
        }
        var ibSize = (uint)output.Length - ibOffset;
        Write(main, s.At + 352, packed.Count);
        Write(main, s.At + 392, indexCount);
        Write(main, s.At + 396, packed.Wide ? 1u : 0u);
        Write(main, s.At + 416, vbOffset);
        Write(main, s.At + 420, (uint)packed.Vertices.Length);
        Write(main, s.At + 424, ibOffset);
        Write(main, s.At + 428, ibSize);
    }

    // Where each item of a stream's vertex starts; the items must fill its stride.
    internal static int[] ItemOffsets(Stream s)
    {
        var offsets = new int[s.Items.Count];
        var size = 0;
        for (var k = 0; k < s.Items.Count; k++) { offsets[k] = size; size += FormatSize(s.Items[k].Format); }
        if (size != s.Stride) throw new InvalidDataException($"a vertex stream's items take {size} bytes, not its stride {s.Stride}.");
        return offsets;
    }

    // The stream's meshes in vertex order: a replaced one with the mod's geometry, the others as they are.
    static List<Block> StreamBlocks(Model model, Stream s, int si, Geometry geometry, int[] offsets)
    {
        var meshes = model.Meshes;
        var own = Enumerable.Range(0, meshes.Count).Where(i => meshes[i].Stream == si).OrderBy(i => meshes[i].Groups[0].VertexOffset).ToList();
        var blocks = new List<Block>();
        foreach (var i in own)
            blocks.Add(model.Parts?.GetValueOrDefault(i) is { } parted ? PartedBlock(i, meshes[i], s, geometry, parted, offsets)
                : model.Replaced.Contains(i) ? NewBlock(i, meshes[i], s, geometry, model.Binds[i], offsets) : OldBlock(i, meshes[i], s, model.Gpu));
        return blocks;
    }

    static Block PartedBlock(int i, UnitMeshRecord m, Stream s, Geometry geometry, Parted parted, int[] offsets)
    {
        var mesh = geometry.Mesh;
        var vertices = new byte[mesh.Positions.Count * s.Stride];
        for (var v = 0; v < mesh.Positions.Count; v++)
            EncodeVertex(vertices.AsSpan(v * (int)s.Stride, (int)s.Stride), s.Items, offsets, new(parted.Positions[v], parted.Normals[v], parted.Tangents[v], mesh.Uvs[v], mesh.DetailUv(v), parted.Bones[v]));
        // each triangle in its part's group (a face's corners are all of one part); a group left over gets one degenerate triangle
        var lists = Enumerable.Range(0, m.Groups.Count).Select(_ => new List<uint>()).ToList();
        for (var t = 0; t + 2 < mesh.Triangles.Count; t += 3)
            lists[parted.Groups[mesh.Triangles[t]]].AddRange([(uint)mesh.Triangles[t], (uint)mesh.Triangles[t + 1], (uint)mesh.Triangles[t + 2]]);
        foreach (var list in lists.Where(l => l.Count == 0)) list.AddRange([0, 0, 0]);
        return new(i, vertices, mesh.Positions.Count, lists);
    }

    static Block NewBlock(int i, UnitMeshRecord m, Stream s, Geometry geometry, Bind bind, int[] offsets)
    {
        var mesh = geometry.Mesh;
        var vertices = new byte[mesh.Positions.Count * s.Stride];
        for (var v = 0; v < mesh.Positions.Count; v++)
            EncodeVertex(vertices.AsSpan(v * (int)s.Stride, (int)s.Stride), s.Items, offsets, new(Moved(mesh.Positions[v], bind.Shift), mesh.Normals[v], geometry.Tangents[v], mesh.Uvs[v], mesh.DetailUv(v), bind.Bone));
        var lists = new List<List<uint>> { mesh.Triangles.Select(t => (uint)t).ToList() };
        for (var g = 1; g < m.Groups.Count; g++) lists.Add([0, 0, 0]); // a group left over: one degenerate triangle
        return new(i, vertices, mesh.Positions.Count, lists);
    }

    static Block OldBlock(int i, UnitMeshRecord m, Stream s, byte[] gpu)
    {
        var oldWide = s.IndexType == 1;
        var g0 = m.Groups[0];
        var from = (int)(s.VbOffset + g0.VertexOffset * s.Stride);
        var lists = m.Groups.Select(g => Enumerable.Range(0, (int)g.IndexCount).Select(q => oldWide
            ? U32(gpu, (int)(s.IbOffset + (g.IndexOffset + q) * 4)) : BitConverter.ToUInt16(gpu, (int)(s.IbOffset + (g.IndexOffset + q) * 2))).Select(x => (uint)x).ToList()).ToList();
        return new(i, gpu.AsSpan(from, (int)(g0.Vertices * s.Stride)).ToArray(), (int)g0.Vertices, lists);
    }

    // A mesh's groups: their vertex and index ranges set in main, their indices into output. Returns the stream's index
    // count after them.
    static uint WriteIndices(byte[] main, UnitMeshRecord m, VertexStream.Range range, uint indexCount, bool wide, MemoryStream output)
    {
        for (var g = 0; g < m.Groups.Count; g++)
        {
            var list = range.Lists[g];
            var at = m.GroupsAt + 24 * g;
            Write(main, at + 4, range.First);
            Write(main, at + 8, range.Count);
            Write(main, at + 12, indexCount);
            Write(main, at + 16, (uint)list.Count);
            foreach (var index in list)
                if (wide) output.Write(BitConverter.GetBytes(index)); else output.Write(BitConverter.GetBytes((ushort)index));
            indexCount += (uint)list.Count;
        }
        return indexCount;
    }

    static double[] Moved(double[] p, double[] shift) => [p[0] + shift[0], p[1] + shift[1], p[2] + shift[2]];

    // A replaced mesh's box and radius: the mod's geometry's, as that mesh holds it.
    static void WriteBox(byte[] main, int at, Geometry geometry, double[] shift)
    {
        double[] lo = [double.MaxValue, double.MaxValue, double.MaxValue], hi = [double.MinValue, double.MinValue, double.MinValue];
        var radius = 0.0;
        foreach (var p in geometry.Mesh.Positions.Select(p => Moved(p, shift)))
        {
            for (var k = 0; k < 3; k++) { lo[k] = Math.Min(lo[k], p[k]); hi[k] = Math.Max(hi[k], p[k]); }
            radius = Math.Max(radius, Math.Sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]));
        }
        WriteBox(main, at, lo, hi, radius);
    }

    static void WriteBox(byte[] main, int at, double[] lo, double[] hi, double radius)
    {
        for (var k = 0; k < 3; k++) { WriteF(main, at + 8 + 4 * k, lo[k]); WriteF(main, at + 20 + 4 * k, hi[k]); }
        WriteF(main, at + 0x20, radius);
    }

    static void Align(MemoryStream output) { while (output.Length % 16 != 0) output.WriteByte(0); }
    static void Write(byte[] b, int at, uint value) => BitConverter.TryWriteBytes(b.AsSpan(at, 4), value);
    static void WriteF(byte[] b, int at, double value) => BitConverter.TryWriteBytes(b.AsSpan(at, 4), (float)value);

    internal static List<Stream> Streams(byte[] m)
    {
        var list = new List<Stream>();
        var base0 = (int)U32(m, 0x5C);
        if (base0 == 0) return list;
        var n = (int)U32(m, base0);
        for (var i = 0; i < n; i++)
        {
            var at = base0 + (int)U32(m, base0 + 4 + 4 * i);
            var count = (int)U32(m, at + 328);
            if (count > 16) throw new InvalidDataException("a vertex stream lists more than 16 items.");
            var items = Enumerable.Range(0, count).Select(k => new Item(U32(m, at + 8 + 20 * k), U32(m, at + 12 + 20 * k), U32(m, at + 16 + 20 * k))).ToList();
            list.Add(new(at, items, U32(m, at + 352), U32(m, at + 356), U32(m, at + 392), U32(m, at + 396), U32(m, at + 416), U32(m, at + 420), U32(m, at + 424), U32(m, at + 428)));
        }
        return list;
    }

    internal static List<UnitMeshRecord> Meshes(byte[] m)
    {
        var list = new List<UnitMeshRecord>();
        var base0 = (int)U32(m, 0x64);
        if (base0 == 0) return list;
        var n = (int)U32(m, base0);
        for (var i = 0; i < n; i++)
        {
            var at = base0 + (int)U32(m, base0 + 4 + 4 * i);
            var groupCount = (int)U32(m, at + 0x78);
            var groupsAt = at + (int)U32(m, at + 0x7C);
            var groups = Enumerable.Range(0, groupCount).Select(g =>
            {
                var o = groupsAt + 24 * g;
                return new Group(U32(m, o), U32(m, o + 4), U32(m, o + 8), U32(m, o + 12), U32(m, o + 16), U32(m, o + 20));
            }).ToList();
            if (groups.Count == 0) throw new InvalidDataException("a mesh of the model has no groups.");
            list.Add(new(at, U32(m, at + 0x24), U32(m, at + 0x2C), U32(m, at + 0x30), I32(m, at + 0x3C), groups, groupsAt, I32(m, at + 0x38)));
        }
        return list;
    }

    // Each joint's world translation, and whether its world matrix is a translation only (rotation and scale identity).
    static List<(double[] T, bool Plain)> JointTranslations(byte[] m)
    {
        var list = new List<(double[], bool)>();
        var base0 = (int)U32(m, 0x34);
        if (base0 == 0) return list;
        var n = (int)U32(m, base0);
        var world = base0 + 16 + 64 * n;
        for (var i = 0; i < n; i++)
        {
            var at = world + 64 * i;
            var plain = true;
            for (var k = 0; k < 12; k++)
                if (Math.Abs(F32(m, at + 4 * k) - (k is 0 or 5 or 10 ? 1.0 : 0.0)) > 1e-6) plain = false;
            if (Math.Abs(F32(m, at + 60) - 1.0) > 1e-6) plain = false;
            list.Add(([F32(m, at + 48), F32(m, at + 52), F32(m, at + 56)], plain));
        }
        return list;
    }

    // Each LOD group's footer: the union of its render meshes' boxes (in the unit's space: plus where each mesh is placed)
    // and half its diagonal, which the engine picks the LOD and culls with.
    static void RebuildLodFooters(byte[] m, List<UnitMeshRecord> meshes, Func<int, double[]> placement)
    {
        var base0 = (int)U32(m, 0x30);
        if (base0 == 0) return;
        var n = (int)U32(m, base0);
        for (var i = 0; i < n; i++)
        {
            var at = base0 + (int)U32(m, base0 + 4 + 4 * i);
            int footers = (int)U32(m, at + 12), entries = (int)U32(m, at + 16);
            if (LodBox(m, at, entries, meshes, placement) is not { } box) continue;
            var (lo, hi) = box;
            var half = Math.Sqrt(Enumerable.Range(0, 3).Sum(k => (hi[k] - lo[k]) * (hi[k] - lo[k]))) / 2;
            for (var f = 0; f < footers; f++)
            {
                var footer = at + (int)U32(m, at + 20 + 4 * entries + 4 * f);
                for (var k = 0; k < 3; k++) { WriteF(m, footer + 4 * k, lo[k]); WriteF(m, footer + 12 + 4 * k, hi[k]); }
                WriteF(m, footer + 24, half);
            }
        }
    }

    // The union of the boxes of a LOD group's render meshes (at, with entries mesh lists), each moved to where it is
    // placed; null when it lists none.
    static (double[] Lo, double[] Hi)? LodBox(byte[] m, int at, int entries, List<UnitMeshRecord> meshes, Func<int, double[]> placement)
    {
        double[] lo = [double.MaxValue, double.MaxValue, double.MaxValue], hi = [double.MinValue, double.MinValue, double.MinValue];
        var any = false;
        for (var e = 0; e < entries; e++)
        {
            var entry = at + (int)U32(m, at + 20 + 4 * e);
            var count = (int)U32(m, entry + 8);
            for (var q = 0; q < count; q++)
            {
                var index = (int)U32(m, entry + 12 + 4 * q);
                if (index >= meshes.Count || Kind(meshes[index].Type) != RenderMesh) continue;
                var me = meshes[index];
                var t = placement(index);
                for (var k = 0; k < 3; k++)
                {
                    lo[k] = Math.Min(lo[k], F32(m, me.At + 8 + 4 * k) + t[k]);
                    hi[k] = Math.Max(hi[k], F32(m, me.At + 20 + 4 * k) + t[k]);
                }
                any = true;
            }
        }
        return any ? (lo, hi) : null;
    }

    // One vertex to encode: position, normal, tangent and its sign, UV, and the bone index it is rigid on.
    readonly record struct Vertex(double[] P, double[] N, (double[] T, int Sign) T, double[] Uv, double[] DetailUv, int Bone);

    static void EncodeVertex(Span<byte> out_, IReadOnlyList<Item> items, int[] offsets, Vertex x)
    {
        var (p, n, t, bone) = (x.P, x.N, x.T, x.Bone);
        for (var k = 0; k < items.Count; k++)
        {
            var (type, format) = (items[k].Type, items[k].Format);
            var uv = items[k].Layer == 1 ? x.DetailUv : x.Uv;
            var at = out_[offsets[k]..];
            switch (type, format)
            {
                case (0, 2): for (var q = 0; q < 3; q++) BitConverter.TryWriteBytes(at[(4 * q)..], (float)p[q]); break;
                case (1, 30): BitConverter.TryWriteBytes(at, PackNormal(n, t.T, t.Sign)); break;
                case (4, 33): BitConverter.TryWriteBytes(at, (Half)uv[0]); BitConverter.TryWriteBytes(at[2..], (Half)uv[1]); break;
                case (4, 1): BitConverter.TryWriteBytes(at, (float)uv[0]); BitConverter.TryWriteBytes(at[4..], (float)uv[1]); break;
                case (5, 4): at[..4].Fill(255); break;
                case (7, 0): BitConverter.TryWriteBytes(at, 1.0f); break;
                case (7, 35): BitConverter.TryWriteBytes(at, (Half)1.0); break; // weights 1, 0, 0, 0 (the rest stay 0)
                // weights as R10G10B10A2 UNORM (the tanks'): the first three weights in 10 bits each, A always 3. Every
                // vertex of the TD-110's 223,312 sums its three to 1,021 .. 1,023, so rigid on one bone is 1023, 0, 0, 3.
                case (7, 29): BitConverter.TryWriteBytes(at, 0xC00003FFu); break;
                case (6, 28) when bone <= 255: at[0] = (byte)bone; break; // the bone index group 0's remap gives the joint
                case (6, 28): throw new InvalidDataException("a part's joint is past bone 255 of a mesh whose bone indices are bytes.");
                case (6, 24): BitConverter.TryWriteBytes(at, (uint)bone); break;
                default: throw new InvalidDataException($"the model's vertices have an item (type {type}, format {format}) HellForge cannot write yet.");
            }
        }
    }

    static double[] Normalize(double[] v)
    {
        var l = Math.Sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        return l == 0 ? [0, 0, 1] : [v[0] / l, v[1] / l, v[2] / l];
    }

    static double[] Cross(double[] a, double[] b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
    static double Dot(double[] a, double[] b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];

    // R10G10B10A2: R, G the octahedral normal; B the tangent's angle about it from a reference tangent (diamond encoded);
    // A = 3 when the bitangent is flipped.
    internal static uint PackNormal(double[] normal, double[] tangent, int sign)
    {
        var n = Normalize(normal);
        var l1 = Math.Abs(n[0]) + Math.Abs(n[1]) + Math.Abs(n[2]);
        double x = n[0] / l1, y = n[1] / l1;
        if (n[2] < 0) (x, y) = ((1 - Math.Abs(y)) * Math.CopySign(1, x), (1 - Math.Abs(x)) * Math.CopySign(1, y));
        var r = (uint)Math.Clamp((int)Math.Round((x + 1) * 1023 / 2), 0, 1023);
        var g = (uint)Math.Clamp((int)Math.Round((y + 1) * 1023 / 2), 0, 1023);
        var useXy = Math.Abs(n[2]) < Math.Abs(n[1]);
        if (Math.Abs(Math.Abs(n[0]) - 1) < 1e-6) useXy = !useXy;
        var basis = Normalize(useXy ? [n[1], -n[0], 0] : [n[2], 0, -n[0]]);
        var bxn = Cross(basis, n);
        double c = Dot(tangent, basis), s = Dot(tangent, bxn);
        var l = Math.Abs(c) + Math.Abs(s);
        c /= l == 0 ? 1 : l;
        var rotation = s <= 0 ? (c + 1) / 4 : (3 - c) / 4;
        var b = (uint)Math.Clamp((int)Math.Round(rotation * 1023), 0, 1023);
        return r | g << 10 | b << 20 | (sign < 0 ? 3u : 0u) << 30;
    }

    // What WithDetailUvs takes off its coordinates is a multiple of this: whole repeats, so tiling textures still meet.
    const int DetailCell = 4;

    // The mesh with a second UV set of its own: perMetre units a metre, on each triangle's own plane (its normal's largest
    // axis). Its coordinates stay small, whole multiples of DetailCell taken off per triangle, because half floats are
    // coarse far from 0. A corner that triangles of different planes or offsets share becomes a vertex for each.
    public static Mesh WithDetailUvs(Mesh mesh, double perMetre)
    {
        List<double[]> positions = [], normals = [], uvs = [], detail = [];
        var joints = mesh.Joints == null ? null : new List<string?>();
        var triangles = new List<int>(mesh.Triangles.Count);
        var known = new Dictionary<(int V, int Axis, int U0, int V0), int>();
        for (var f = 0; f + 2 < mesh.Triangles.Count; f += 3)
        {
            var p = Enumerable.Range(f, 3).Select(k => mesh.Positions[mesh.Triangles[k]]).ToArray();
            var n = Cross([p[1][0] - p[0][0], p[1][1] - p[0][1], p[1][2] - p[0][2]], [p[2][0] - p[0][0], p[2][1] - p[0][1], p[2][2] - p[0][2]]).Select(Math.Abs).ToArray();
            var axis = n[2] >= n[0] && n[2] >= n[1] ? 2 : n[0] >= n[1] ? 0 : 1;
            var (a, b) = axis switch { 0 => (1, 2), 1 => (0, 2), _ => (0, 1) };
            int Offset(int k) => (int)Math.Floor(p.Min(q => q[k]) * perMetre / DetailCell) * DetailCell;
            var (u0, v0) = (Offset(a), Offset(b));
            for (var k = f; k < f + 3; k++)
            {
                var v = mesh.Triangles[k];
                if (!known.TryGetValue((v, axis, u0, v0), out var at))
                {
                    known[(v, axis, u0, v0)] = at = positions.Count;
                    positions.Add(mesh.Positions[v]); normals.Add(mesh.Normals[v]); uvs.Add(mesh.Uvs[v]); joints?.Add(mesh.Joints![v]);
                    detail.Add([mesh.Positions[v][a] * perMetre - u0, mesh.Positions[v][b] * perMetre - v0]);
                }
                triangles.Add(at);
            }
        }
        return new(positions, normals, uvs, triangles, joints) { DetailUvs = detail };
    }

    // Per-vertex tangents and handedness from the UV derivatives of their triangles.
    internal static List<(double[] T, int Sign)> Tangents(Mesh mesh)
    {
        int count = mesh.Positions.Count;
        var t = new double[count][];
        var b = new double[count][];
        for (var i = 0; i < count; i++) { t[i] = new double[3]; b[i] = new double[3]; }
        for (var f = 0; f + 2 < mesh.Triangles.Count; f += 3)
        {
            int i0 = mesh.Triangles[f], i1 = mesh.Triangles[f + 1], i2 = mesh.Triangles[f + 2];
            var p0 = mesh.Positions[i0];
            double[] e1 = [mesh.Positions[i1][0] - p0[0], mesh.Positions[i1][1] - p0[1], mesh.Positions[i1][2] - p0[2]];
            double[] e2 = [mesh.Positions[i2][0] - p0[0], mesh.Positions[i2][1] - p0[1], mesh.Positions[i2][2] - p0[2]];
            double du1 = mesh.Uvs[i1][0] - mesh.Uvs[i0][0], dv1 = mesh.Uvs[i1][1] - mesh.Uvs[i0][1];
            double du2 = mesh.Uvs[i2][0] - mesh.Uvs[i0][0], dv2 = mesh.Uvs[i2][1] - mesh.Uvs[i0][1];
            var det = du1 * dv2 - du2 * dv1;
            if (Math.Abs(det) < 1e-12) continue;
            var r = 1.0 / det;
            foreach (var v in new[] { i0, i1, i2 })
                for (var k = 0; k < 3; k++)
                {
                    t[v][k] += (e1[k] * dv2 - e2[k] * dv1) * r;
                    b[v][k] += (e2[k] * du1 - e1[k] * du2) * r;
                }
        }
        var list = new List<(double[], int)>(count);
        for (var i = 0; i < count; i++)
        {
            var n = Normalize(mesh.Normals[i]);
            var d = Dot(t[i], n);
            double[] tv = [t[i][0] - n[0] * d, t[i][1] - n[1] * d, t[i][2] - n[2] * d];
            tv = Dot(tv, tv) < 1e-20 ? Normalize(Math.Abs(n[2]) < Math.Abs(n[1]) ? [n[1], -n[0], 0] : [n[2], 0, -n[0]]) : Normalize(tv);
            list.Add((tv, Dot(Cross(n, tv), b[i]) >= 0 ? 1 : -1));
        }
        return list;
    }

    // A Wavefront OBJ (triangulated on read; one vertex per distinct position/UV/normal corner). yUp: the file is Y-up,
    // as Blender and most tools write it, turned into the game's Z-up (x, -z, y), which keeps the winding. Its V is up,
    // the game's down (v -> 1 - v). Corners without a normal take their faces' normal. In parts, each object or group
    // (o, g) names the joint its faces ride, without a number Blender adds to a repeated name (wheel.001 is wheel); faces
    // before the first name ride the main bone.
    public static Mesh ReadObj(string text, double scale, bool yUp, bool parts = false)
    {
        var positions = new List<double[]>();
        var uvs = new List<double[]>();
        var normals = new List<double[]>();
        var corners = new Dictionary<(int P, int T, int N, int Part), int>();
        var order = new List<(int P, int T, int N)>();
        var triangles = new List<int>();
        var partNames = new List<string?> { null };
        var joints = new List<string?>();
        var part = 0;
        double[] Axes(double x, double y, double z) => yUp ? [x, -z, y] : [x, y, z];
        static double Number(string s) => double.Parse(s, NumberStyles.Float, CultureInfo.InvariantCulture);
        // A corner's vertex: a new one for each distinct position/UV/normal corner of each part.
        int Corner((int P, int T, int N) key)
        {
            if (corners.TryGetValue((key.P, key.T, key.N, part), out var index)) return index;
            corners[(key.P, key.T, key.N, part)] = order.Count;
            order.Add(key);
            joints.Add(partNames[part]);
            return order.Count - 1;
        }
        // A face's corners, fanned into triangles.
        void Face(string[] fields)
        {
            var face = new List<int>();
            foreach (var corner in fields.Skip(1))
            {
                var q = corner.Split('/');
                int Index(int k, int count) => k < q.Length && q[k].Length > 0
                    ? (int.Parse(q[k], CultureInfo.InvariantCulture) is var i && i < 0 ? count + i : i - 1) : -1;
                var key = (Index(0, positions.Count), Index(1, uvs.Count), Index(2, normals.Count));
                if (key.Item1 < 0 || key.Item1 >= positions.Count || key.Item2 >= uvs.Count || key.Item3 >= normals.Count)
                    throw new InvalidDataException("a face names a vertex the file does not have.");
                face.Add(Corner(key));
            }
            if (face.Count < 3) throw new InvalidDataException("a face has fewer than 3 corners.");
            for (var k = 1; k + 1 < face.Count; k++) triangles.AddRange([face[0], face[k], face[k + 1]]);
        }
        var line = 0;
        foreach (var raw in text.Split('\n'))
        {
            line++;
            var fields = raw.Split((char[]?)null, StringSplitOptions.RemoveEmptyEntries);
            if (fields.Length == 0 || fields[0].StartsWith('#')) continue;
            try
            {
                switch (fields[0])
                {
                    case "v":
                    {
                        var p = Axes(Number(fields[1]) * scale, Number(fields[2]) * scale, Number(fields[3]) * scale);
                        positions.Add(p);
                        break;
                    }
                    case "vt": uvs.Add([Number(fields[1]), fields.Length > 2 ? Number(fields[2]) : 0]); break;
                    case "vn": normals.Add(Axes(Number(fields[1]), Number(fields[2]), Number(fields[3]))); break;
                    case "f": Face(fields); break;
                    case "o" or "g" when parts: part = PartIndex(partNames, fields); break;
                }
            }
            catch (Exception error) when (error is FormatException or IndexOutOfRangeException or OverflowException)
            {
                throw new InvalidDataException($"OBJ line {line}: {error.Message}");
            }
            catch (InvalidDataException error) { throw new InvalidDataException($"OBJ line {line}: {error.Message}"); }
        }
        return Vertices(positions, uvs, normals, order, triangles, parts ? joints : null);
    }

    // An o or g line's part: its name without a number Blender adds (wheel.001 is wheel), added to the names if new.
    static int PartIndex(List<string?> names, string[] fields)
    {
        var name = fields.Length > 1 ? Regex.Replace(fields[1], @"\.\d+$", "") : null;
        var index = names.IndexOf(name);
        if (index >= 0) return index;
        names.Add(name);
        return names.Count - 1;
    }

    // The corners as the mesh's vertices: their positions, UVs (V flipped to the game's) and normals, a corner without a
    // normal taking its faces'.
    static Mesh Vertices(List<double[]> positions, List<double[]> uvs, List<double[]> normals, List<(int P, int T, int N)> order, List<int> triangles,
        List<string?>? joints = null)
    {
        var pos = order.Select(c => positions[c.P]).ToList();
        var uv = order.Select(c => c.T >= 0 ? new[] { uvs[c.T][0], 1 - uvs[c.T][1] } : [0.0, 0.0]).ToList();
        var nrm = order.Select(c => c.N >= 0 ? normals[c.N] : null).ToList();
        if (nrm.Any(n => n == null)) FaceNormals(pos, nrm, triangles);
        if (triangles.Count == 0) throw new InvalidDataException("the OBJ has no faces.");
        if (pos.Count > 1_000_000) throw new InvalidDataException("the OBJ has over a million vertices.");
        return new(pos, nrm!, uv, triangles, joints);
    }

    // Each vertex without a normal: the sum of its faces' normals (unnormalized: larger faces weigh more).
    static void FaceNormals(List<double[]> pos, List<double[]?> nrm, List<int> triangles)
    {
        var sum = pos.Select(_ => new double[3]).ToList();
        for (var f = 0; f + 2 < triangles.Count; f += 3)
        {
            int a = triangles[f], b = triangles[f + 1], c = triangles[f + 2];
            var face = Cross([pos[b][0] - pos[a][0], pos[b][1] - pos[a][1], pos[b][2] - pos[a][2]], [pos[c][0] - pos[a][0], pos[c][1] - pos[a][1], pos[c][2] - pos[a][2]]);
            foreach (var v in new[] { a, b, c }) for (var k = 0; k < 3; k++) sum[v][k] += face[k];
        }
        for (var i = 0; i < nrm.Count; i++) nrm[i] ??= sum[i];
    }
}
