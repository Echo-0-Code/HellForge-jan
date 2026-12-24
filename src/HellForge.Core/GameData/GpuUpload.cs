namespace HellForge.Core.GameData;

// The game copies each new buffer or texture to the graphics card in one piece, through upload pages of 128 MiB
// (helldivers2.exe 0x6EBB30, 0x7009C0). One that fits in no page makes it create pages until memory runs out, and it
// crashes at the start.
static class GpuUpload
{
    public const long Max = 128L << 20;

    public static void Check(string what, long bytes, string advice)
    {
        if (bytes > Max)
            throw new InvalidDataException(FormattableString.Invariant(
                $"the {what} is {bytes / 1048576.0:F1} MiB ({bytes} bytes), and the game crashes on one over {Max >> 20} MiB; {advice}."));
    }

    // A texture with all its layers and mips as Direct3D 12 lays it out for the copy: rows on 256 bytes, levels on 512.
    // block: the bytes of a pixel (side 1) or of a 4 x 4 block (side 4).
    public static long TextureBytes(int width, int height, int mips, int layers, int side, int block)
    {
        long total = 0;
        for (var level = 0; level < mips * layers; level++)
        {
            int w = Math.Max(1, width >> level % mips), h = Math.Max(1, height >> level % mips);
            long row = (long)((w + side - 1) / side) * block, rows = (h + side - 1) / side;
            total = (total + 511) / 512 * 512 + (row + 255) / 256 * 256 * (rows - 1) + row;
        }
        return total;
    }
}
