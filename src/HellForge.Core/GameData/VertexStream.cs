using System.Numerics;

namespace HellForge.Core.GameData;

// The vertex and index buffer of one of a unit's vertex streams, with equal vertices written once for all its meshes. The
// engine draws a group with its vertex offset as the base vertex and never reads its vertex count (helldivers2.exe
// 0x510AC0, 0x6FA980), and skins in the vertex shader, so the vertex ranges of meshes may overlap.
static class VertexStream
{
    const string Advice = "give the model fewer vertices or split it in two";

    // A mesh's encoded vertices and its groups' index lists, relative to its first vertex. Shared: its vertices may be stored
    // among other meshes'.
    public sealed record Mesh(byte[] Vertices, int Count, IReadOnlyList<IReadOnlyList<uint>> Lists, bool Shared = true);
    // Where a mesh's vertices are in the buffer, and its index lists relative to First.
    public sealed record Range(uint First, uint Count, IReadOnlyList<IReadOnlyList<uint>> Lists);
    public sealed record Packed(byte[] Vertices, uint Count, IReadOnlyList<Range> Meshes)
    {
        public bool Wide { get; } = Meshes.Any(m => m.Count > 0xFFFF);
        public long Indices { get; } = Meshes.Sum(m => m.Lists.Sum(l => (long)l.Count));
        public long IndexBytes => Indices * (Wide ? 4 : 2);
        public long Bytes => Vertices.LongLength + IndexBytes;
    }

    // Sharing can push a small stream past 16-bit indices; it is written as it came when that takes less.
    public static Packed Pack(IReadOnlyList<Mesh> meshes, int stride)
    {
        var shared = Share(meshes, stride);
        GpuUpload.Check("model's vertex buffer", shared.Vertices.LongLength, Advice);
        var plainVertices = meshes.Sum(m => (long)m.Count) * stride;
        var plainIndices = shared.Indices * (meshes.Any(m => m.Count > 0xFFFF) ? 4 : 2);
        var packed = plainVertices <= GpuUpload.Max && plainVertices + plainIndices <= shared.Bytes ? Plain(meshes) : shared;
        GpuUpload.Check("model's index buffer", packed.IndexBytes, Advice);
        return packed;
    }

    static Packed Plain(IReadOnlyList<Mesh> meshes)
    {
        var bytes = new MemoryStream();
        var ranges = new List<Range>();
        uint first = 0;
        foreach (var m in meshes)
        {
            bytes.Write(m.Vertices);
            ranges.Add(new(first, (uint)m.Count, m.Lists));
            first += (uint)m.Count;
        }
        return new(bytes.ToArray(), first, ranges);
    }

    static Packed Share(IReadOnlyList<Mesh> meshes, int stride)
    {
        var pool = new Pool(stride, meshes.Sum(m => m.Count));
        var ranges = new List<Range>();
        foreach (var m in meshes)
        {
            var at = new uint[m.Count];
            for (var v = 0; v < m.Count; v++) at[v] = pool.Add(m.Vertices.AsSpan(v * stride, stride), m.Shared);
            var first = at.Min();
            ranges.Add(new(first, at.Max() - first + 1, m.Lists.Select(l => (IReadOnlyList<uint>)l.Select(i => at[i] - first).ToArray()).ToArray()));
        }
        return new(pool.Bytes(), pool.Count, ranges);
    }

    // The distinct vertices in the order they come, found again through an open-addressed hash table.
    sealed class Pool(int stride, int most)
    {
        readonly MemoryStream bytes = new();
        readonly int[] slots = new int[BitOperations.RoundUpToPowerOf2((uint)Math.Max(most, 1) * 2)]; // vertex + 1; 0: free
        public uint Count { get; private set; }
        public byte[] Bytes() => bytes.ToArray();

        public uint Add(ReadOnlySpan<byte> vertex, bool shared)
        {
            if (!shared) return Append(vertex);
            var hash = new HashCode();
            hash.AddBytes(vertex);
            var slot = hash.ToHashCode() & (slots.Length - 1);
            for (; slots[slot] != 0; slot = (slot + 1) & (slots.Length - 1))
                if (bytes.GetBuffer().AsSpan((slots[slot] - 1) * stride, stride).SequenceEqual(vertex)) return (uint)slots[slot] - 1;
            slots[slot] = (int)Count + 1;
            return Append(vertex);
        }

        uint Append(ReadOnlySpan<byte> vertex)
        {
            bytes.Write(vertex);
            return Count++;
        }
    }
}
