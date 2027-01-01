using System.Buffers.Binary;
using System.Security.Cryptography;
using System.Text;

namespace HellForge.Core.GameData;

// A Wwise sound bank of a mod's own (a data spec's "sounds"; docs/modding/data.md "Sounds of your own"): one event per
// WAV file, each a Play action on a sound with the WAV as 16-bit PCM (plus Stop actions on the sounds it names in
// Stops), and a second event "<event>_stop" that stops the sound on the game object it was posted on. All sounds sit under one actor-mixer copied from a
// mixer of a game bank that names its own output bus (its bus, positioning, attenuation and game-parameter curves).
// The game's root mixers (0x297CD954, 0x2D200575) are no use: they play into bus 0x78DBF1F3, which is at -96 dB with a
// 4 m attenuation, and only the mixers nested under them name a bus that is heard. The game's Wwise is bank
// version 154 and XORs the header's first words with a fixed key; the plugin registers the PCM codec itself.
public static class SoundBank
{
    public const uint Version = 154;
    const uint Magic = 0x78A3F4A5; // a Stingray wwise_bank's and wwise_dep's first word
    static readonly uint[] HeaderKey = [0x9211BCAC, 0xA3107038, 0xC9CF6298];
    const uint Language = 0x17705D3E; // FNV-1 of "SFX": no language
    const uint Project = 0xD16;
    const uint Pcm = 0x00010001;
    const byte MakeUpGain = 0x05, AttenuationId = 0x4B, LoopId = 0x4A; // Loop: a count, 0 forever (FRV engine loops)
    // RTPC targets (v154 AkRTPC_ParameterID, as the FRV engine layer's vehicle_rpm curves): 0 volume, 1 pitch.
    const byte RtpcVolume = 0, RtpcPitch = 1;
    const byte SoundType = 2, ActionType = 3, EventType = 4, RandomType = 5, MixerType = 7, AttenuationType = 14;

    // Stops: other sounds of the bank that this sound's event stops before it plays (a charge's release ends the charge).
    // SDK 69: Loop plays it until stopped; Plays, other sounds of the bank its event plays with it (and its stop event
    // stops); Curves, its pitch or volume along game parameters (vehicle_rpm, vehicle_groundspeed, hf_engine_power ...).
    public sealed record Sound(string Event, byte[] Wav, double Gain, IReadOnlyList<string>? Stops = null, bool Loop = false,
        IReadOnlyList<string>? Plays = null, IReadOnlyList<SoundCurve>? Curves = null)
    {
        // More WAVs for the same event (SDK 125): each play picks one of them all at random, never the last one again.
        public IReadOnlyList<byte[]> Others { get; init; } = [];
    }

    // The event that stops a sound: its name plus this. hf_wwise_id("yourname_charge_stop") stops "yourname_charge".
    public const string StopSuffix = "_stop";

    // Wwise's short id: FNV-1 (32-bit) of the lower-case name. Event ids are this of the event's name.
    public static uint Id(string name)
    {
        var h = 2166136261u;
        foreach (var b in Encoding.UTF8.GetBytes(name.ToLowerInvariant())) h = (h * 16777619) ^ b;
        return h;
    }

    // The bank's Wwise id. The game's banks use their path's last part; a mod's uses its whole path, so two mods'
    // "rifle" banks differ. The plugin reads the id from the header and the game never derives it from the name.
    public static uint BankId(string path) => Id(path);

    // The bank (its wwise_bank main part) and its wwise_dep main part. mixerBank is the game bank holding mixer.
    public static (byte[] Bank, byte[] Dependency) Build(string path, IReadOnlyList<Sound> sounds, byte[] mixerBank, uint mixer)
    {
        if (sounds.Count == 0) throw new InvalidDataException("a sound bank needs a sound.");
        var names = sounds.Select(s => s.Event.ToLowerInvariant()).ToList();
        if (names.Distinct().Count() != names.Count) throw new InvalidDataException("each sound's event name is unique.");
        CheckOthers(sounds, names, s => s.Stops, "stops");
        CheckOthers(sounds, names, s => s.Plays, "plays");
        var bankId = BankId(path);
        var mixerId = Id(path + "/mixer");
        var objects = MixerObjects(mixerBank, mixer, mixerId, sounds.Select(s => Id(s.Event + "/sound")).ToList());
        var media = new List<(uint Id, byte[] Data)>();
        foreach (var s in sounds)
        {
            if (s.Others.Count == 0) { AddSound(s, s.Wav, "", mixerId); continue; }
            var (random, several) = (Id(s.Event + "/sound"), new List<uint>());
            foreach (var wav in s.Others.Prepend(s.Wav)) several.Add(AddSound(s, wav, $"/{several.Count}", random));
            objects.Insert(objects.Count - 1, (RandomType, random, RandomObject(several, mixerId)));
        }
        foreach (var s in sounds) objects.Add((ActionType, Id(s.Event + "/play"), PlayAction(Id(s.Event + "/sound"), bankId)));
        foreach (var s in sounds) objects.Add((ActionType, Id(s.Event + "/stop"), StopAction(Id(s.Event + "/sound"))));
        foreach (var s in sounds)
        {
            // the named sounds' stops first, then the play: Wwise runs an event's actions in order
            var actions = (s.Stops ?? []).Select(n => Id(n + "/stop")).Append(Id(s.Event + "/play"))
                .Concat((s.Plays ?? []).Select(n => Id(n + "/play"))).ToList();
            objects.Add((EventType, Id(s.Event), [(byte)actions.Count, .. actions.SelectMany(U32)]));
        }
        foreach (var s in sounds)
        {
            var stops = (s.Plays ?? []).Select(n => Id(n + "/stop")).Prepend(Id(s.Event + "/stop")).ToList();
            objects.Add((EventType, Id(s.Event + StopSuffix), [(byte)stops.Count, .. stops.SelectMany(U32)]));
        }
        var ids = objects.Select(o => o.Id).ToList();
        if (ids.Distinct().Count() != ids.Count) throw new InvalidDataException("two of the bank's objects have the same id; rename an event.");
        return (Container(path, bankId, media, objects), Dependency(path));

        // One WAV's media and sound under parent, before the mixer: a bank lists children before their parents.
        uint AddSound(Sound s, byte[] wav, string which, uint parent)
        {
            var (id, source, wem) = (Id(s.Event + "/sound" + which), Id(s.Event + "/media" + which), Wem(wav, s.Event));
            media.Add((source, wem));
            objects.Insert(objects.Count - 1, (SoundType, id, SoundObject(source, wem, parent, s.Gain, s.Loop, Curves(s, which))));
            return id;
        }
    }

    // A sound's stops or plays name other sounds of the same bank.
    static void CheckOthers(IReadOnlyList<Sound> sounds, List<string> names, Func<Sound, IReadOnlyList<string>?> others, string verb)
    {
        foreach (var s in sounds)
            foreach (var other in others(s) ?? [])
                if (!names.Contains(other.ToLowerInvariant()) || other.Equals(s.Event, StringComparison.OrdinalIgnoreCase))
                    throw new InvalidDataException($"{s.Event} {verb} {other}, which is not another sound of this bank.");
    }

    static byte[] U32(uint v)
    {
        var b = new byte[4];
        BinaryPrimitives.WriteUInt32LittleEndian(b, v);
        return b;
    }

    // The game mixer under the new id with the sounds as its children, and the attenuation it names (a bank carries its
    // own copy of each attenuation it uses, as the game's do). A root mixer only: its parent would be in another bank.
    static List<(byte Type, uint Id, byte[] Data)> MixerObjects(byte[] bank, uint mixer, uint mixerId, IReadOnlyList<uint> children)
    {
        var all = Objects(bank);
        var found = all.FirstOrDefault(o => o.Id == mixer && o.Type == MixerType);
        if (found.Data == null) throw new InvalidDataException($"the bank has no actor-mixer 0x{mixer:X8}.");
        var node = NodeBase.Read(found.Data);
        if (node.Bus == 0) throw new InvalidDataException($"mixer 0x{mixer:X8} has no output bus of its own, only its parent's: name the parent.");
        var list = new List<(byte, uint, byte[])>();
        if (node.Props.TryGetValue(AttenuationId, out var attenuation) && attenuation != 0)
        {
            var att = all.FirstOrDefault(o => o.Id == attenuation && o.Type == AttenuationType);
            if (att.Data == null) throw new InvalidDataException($"mixer 0x{mixer:X8}'s attenuation 0x{attenuation:X8} is not in its bank.");
            list.Add(att);
        }
        // A nested mixer becomes a root: the game's parent is not in this bank. With no parent it uses its own settings.
        var copy = found.Data.AsSpan(0, node.End).ToArray();
        copy.AsSpan(node.ParentAt, 4).Clear();
        list.Add((MixerType, mixerId, [.. copy, .. U32((uint)children.Count), .. children.SelectMany(U32)]));
        return list;
    }

    // A sound playing in-memory PCM media under the mixer; gain in dB as make-up gain, as the game's weapon sounds set
    // their level. Everything else comes from the mixer (positioning 0: inherited).
    static byte[] SoundObject(uint source, byte[] wem, uint parent, double gain, bool loop = false, byte[]? curves = null)
    {
        using var o = new MemoryStream();
        o.Write(U32(Pcm));
        o.WriteByte(0); // in memory
        o.Write(U32(source));
        o.Write(U32(CacheId(wem)));
        o.Write(U32((uint)wem.Length));
        o.WriteByte(0);
        // props: ids, then their values (Loop's is an integer count, 0 forever)
        var props = new List<(byte Id, byte[] Value)>();
        if (gain != 0) props.Add((MakeUpGain, BitConverter.GetBytes((float)gain)));
        if (loop) props.Add((LoopId, U32(0)));
        o.Write(NodeParams(parent, props, curves));
        return o.ToArray();
    }

    // A random container (v154 CAkRanSeqCntr): every play takes one child, all of one weight, and not the last one
    // again on any game object (global, since a shot's object is often new). Its children carry the gain and curves.
    static byte[] RandomObject(IReadOnlyList<uint> children, uint parent)
    {
        using var o = new MemoryStream();
        o.Write(NodeParams(parent, [], null));
        foreach (ushort loop in new ushort[] { 1, 0, 0 }) o.Write(BitConverter.GetBytes(loop)); // one pass, no spread
        foreach (var ms in new[] { 1000f, 0f, 0f }) o.Write(BitConverter.GetBytes(ms));         // transition time: unused
        o.Write(BitConverter.GetBytes((ushort)1)); // the last one is not repeated
        o.Write([0, 0, 0, RandomFlags]); // no transition, normal random, random (1: sequence)
        o.Write(U32((uint)children.Count));
        foreach (var child in children) o.Write(U32(child));
        o.Write(BitConverter.GetBytes((ushort)children.Count));
        foreach (var child in children) { o.Write(U32(child)); o.Write(U32(RandomWeight)); }
        return o.ToArray();
    }

    const byte RandomFlags = 0x12;    // 2: a new playlist each play, 0x10: global
    const uint RandomWeight = 50000;  // Wwise's 50, in thousandths

    // A sound's or a container's NodeBaseParams: its parent's bus, effects and positioning.
    static byte[] NodeParams(uint parent, IReadOnlyList<(byte Id, byte[] Value)> props, byte[]? curves)
    {
        using var o = new MemoryStream();
        o.Write([0, 0, 0, 0]); // no effects, no metadata
        o.Write(U32(0)); // the parent's bus
        o.Write(U32(parent));
        o.WriteByte(0);
        o.WriteByte((byte)props.Count);
        foreach (var p in props) o.WriteByte(p.Id);
        foreach (var p in props) o.Write(p.Value);
        o.Write([0, 0, 0]); // no ranged props, positioning and aux from the parent
        o.Write(U32(0)); // reflections bus
        o.Write([0x00, 0x01, 0x00, 0x00, 0x03, 0x00]); // advanced settings as most game sounds
        o.Write([0, 0]); // no state props or state groups
        o.Write(curves ?? [0, 0]); // RTPC curves: a u16 count, then each
        return o.ToArray();
    }

    // A sound's RTPC curves (v154, as the FRV engine layer's): game parameter id, type 0 (game parameter), accumulation
    // 2 (additive), the property (var-int), curve id, scaling 0 (none: cents, dB as given), the points {x, y, linear 4}.
    static byte[]? Curves(Sound s, string which)
    {
        if (s.Curves is not { Count: > 0 } curves) return null;
        using var o = new MemoryStream();
        o.Write(BitConverter.GetBytes((ushort)curves.Count));
        for (var i = 0; i < curves.Count; i++)
        {
            var c = curves[i];
            o.Write(U32(Id(c.Parameter)));
            o.WriteByte(0);
            o.WriteByte(2);
            o.WriteByte(c.Property == "pitch" ? RtpcPitch : RtpcVolume);
            o.Write(U32(Id($"{s.Event}/curve{which}/{i}")));
            o.WriteByte(0);
            o.Write(BitConverter.GetBytes((ushort)c.Points.Count));
            foreach (var (x, y) in c.Points) { o.Write(BitConverter.GetBytes((float)x)); o.Write(BitConverter.GetBytes((float)y)); o.Write(U32(4)); }
        }
        return o.ToArray();
    }

    static byte[] PlayAction(uint target, uint bank) =>
        [0x03, 0x04, .. U32(target), 0, 0, 0, 0x04, .. U32(bank), .. U32(0)];

    // Stop_E_O (0x0103): stops the target's instances on the game object the event is posted on, not every gun's.
    // Not a bus, no props or ranged props; fade curve linear (4); stop bits 6 (apply to state transitions and dynamic
    // sequences, Wwise's default); no exceptions (count 0).
    static byte[] StopAction(uint target) =>
        [0x03, 0x01, .. U32(target), 0, 0, 0, 0x04, 0x06, 0];

    // The media cache key: one per media content (the game's banks share it only between identical media), never 0.
    static uint CacheId(byte[] wem) => BinaryPrimitives.ReadUInt32LittleEndian(SHA256.HashData(wem)) | 1;

    static byte[] Dependency(string path)
    {
        var name = Encoding.UTF8.GetBytes(path);
        return [.. U32(Magic), .. U32((uint)name.Length + 1), .. name, 0];
    }

    static byte[] Container(string path, uint bankId, List<(uint Id, byte[] Data)> media, List<(byte Type, uint Id, byte[] Data)> objects)
    {
        using var body = new MemoryStream();
        media.Sort((a, b) => a.Id.CompareTo(b.Id));
        var didx = new MemoryStream();
        var data = new MemoryStream();
        foreach (var (id, bytes) in media)
        {
            while (data.Length % 16 != 0) data.WriteByte(0);
            didx.Write(U32(id)); didx.Write(U32((uint)data.Length)); didx.Write(U32((uint)bytes.Length));
            data.Write(bytes);
        }
        var hirc = new MemoryStream();
        hirc.Write(U32((uint)objects.Count));
        foreach (var (type, id, bytes) in objects) { hirc.WriteByte(type); hirc.Write(U32((uint)bytes.Length + 4)); hirc.Write(U32(id)); hirc.Write(bytes); }
        Chunk(body, "BKHD", Header(bankId, hirc.ToArray()));
        Chunk(body, "DIDX", didx.ToArray());
        Chunk(body, "DATA", data.ToArray());
        Chunk(body, "HIRC", hirc.ToArray());
        return [.. U32(Magic), .. U32((uint)body.Length), .. BitConverter.GetBytes(EngineHash.Murmur64A(Encoding.UTF8.GetBytes(path))), .. body.ToArray()];
    }

    static void Chunk(Stream s, string tag, byte[] data)
    {
        s.Write(Encoding.ASCII.GetBytes(tag));
        s.Write(U32((uint)data.Length));
        s.Write(data);
    }

    // version, bank id, language, alternate values (the first three and the two u16 XORed with the plugin's key),
    // project, bank type 0, a 16-byte hash and 4 zero bytes.
    static byte[] Header(uint bankId, byte[] hirc)
    {
        var h = new byte[44];
        BinaryPrimitives.WriteUInt32LittleEndian(h, Version ^ HeaderKey[0]);
        BinaryPrimitives.WriteUInt32LittleEndian(h.AsSpan(4), bankId ^ HeaderKey[1]);
        BinaryPrimitives.WriteUInt32LittleEndian(h.AsSpan(8), Language ^ HeaderKey[2]);
        BinaryPrimitives.WriteUInt16LittleEndian(h.AsSpan(12), 0x10 ^ 0x4799);
        BinaryPrimitives.WriteUInt16LittleEndian(h.AsSpan(14), 0x09E0);
        BinaryPrimitives.WriteUInt32LittleEndian(h.AsSpan(16), Project);
        SHA256.HashData(hirc).AsSpan(0, 16).CopyTo(h.AsSpan(24));
        return h;
    }

    // Where an actor-mixer's NodeBaseParams end (its child list follows).
    internal static int MixerNodeEnd(byte[] mixer) => NodeBase.Read(mixer).End;

    // A bank's objects (type, id, data after the id). Takes a wwise_bank main part, with its 16-byte Stingray header.
    public static List<(byte Type, uint Id, byte[] Data)> Objects(byte[] bank)
    {
        var at = 16;
        while (at + 8 <= bank.Length)
        {
            var tag = Encoding.ASCII.GetString(bank, at, 4);
            var size = (int)BinaryPrimitives.ReadUInt32LittleEndian(bank.AsSpan(at + 4));
            if (tag == "HIRC") return HircObjects(bank.AsSpan(at + 8, Math.Min(size, bank.Length - at - 8)));
            at += 8 + size;
        }
        throw new InvalidDataException("the bank has no HIRC chunk.");
    }

    static List<(byte, uint, byte[])> HircObjects(ReadOnlySpan<byte> h)
    {
        var n = BinaryPrimitives.ReadUInt32LittleEndian(h);
        var list = new List<(byte, uint, byte[])>();
        var p = 4;
        for (var i = 0; i < n; i++)
        {
            var size = (int)BinaryPrimitives.ReadUInt32LittleEndian(h[(p + 1)..]);
            if (size < 4 || p + 5 + size > h.Length) throw new InvalidDataException("the bank's HIRC chunk ends early.");
            list.Add((h[p], BinaryPrimitives.ReadUInt32LittleEndian(h[(p + 5)..]), h.Slice(p + 9, size - 4).ToArray()));
            p += 5 + size;
        }
        return list;
    }

    // The WAV's 16-bit PCM samples as a Wwise media file: RIFF/WAVE, a 24-byte fmt whose last word is Wwise's channel
    // configuration (count, standard type, speaker mask), then data.
    static byte[] Wem(byte[] wav, string name)
    {
        var (channels, rate, samples) = Wav.Read(wav, name);
        var fmt = new byte[24];
        BinaryPrimitives.WriteUInt16LittleEndian(fmt, 0xFFFE);
        BinaryPrimitives.WriteUInt16LittleEndian(fmt.AsSpan(2), (ushort)channels);
        BinaryPrimitives.WriteUInt32LittleEndian(fmt.AsSpan(4), (uint)rate);
        BinaryPrimitives.WriteUInt32LittleEndian(fmt.AsSpan(8), (uint)(rate * channels * 2));
        BinaryPrimitives.WriteUInt16LittleEndian(fmt.AsSpan(12), (ushort)(channels * 2));
        BinaryPrimitives.WriteUInt16LittleEndian(fmt.AsSpan(14), 16);
        BinaryPrimitives.WriteUInt16LittleEndian(fmt.AsSpan(16), 6);
        BinaryPrimitives.WriteUInt16LittleEndian(fmt.AsSpan(18), 16);
        BinaryPrimitives.WriteUInt32LittleEndian(fmt.AsSpan(20), (uint)channels | 0x100u | (channels == 1 ? 0x4u : 0x3u) << 12);
        using var o = new MemoryStream();
        o.Write("RIFF"u8); o.Write(U32((uint)(4 + 8 + fmt.Length + 8 + samples.Length)));
        o.Write("WAVE"u8);
        Chunk(o, "fmt ", fmt);
        Chunk(o, "data", samples);
        return o.ToArray();
    }

    // A WAV file's samples: 16-bit PCM, mono or stereo (plain or WAVE_FORMAT_EXTENSIBLE), 8 to 96 kHz.
    static class Wav
    {
        public static (int Channels, int Rate, byte[] Samples) Read(byte[] wav, string name)
        {
            if (wav.Length < 12 || Encoding.ASCII.GetString(wav, 0, 4) != "RIFF" || Encoding.ASCII.GetString(wav, 8, 4) != "WAVE")
                throw new InvalidDataException($"{name}: not a WAV file.");
            int channels = 0, rate = 0;
            for (var at = 12; at + 8 <= wav.Length;)
            {
                var tag = Encoding.ASCII.GetString(wav, at, 4);
                var size = (int)Math.Min(BinaryPrimitives.ReadUInt32LittleEndian(wav.AsSpan(at + 4)), (uint)(wav.Length - at - 8));
                if (tag == "fmt ") (channels, rate) = Format(wav.AsSpan(at + 8, size), name);
                if (tag == "data")
                {
                    if (channels == 0) throw new InvalidDataException($"{name}: its fmt chunk comes after its data.");
                    if (size == 0) throw new InvalidDataException($"{name}: it has no samples.");
                    return (channels, rate, wav.AsSpan(at + 8, size - size % (2 * channels)).ToArray());
                }
                at += 8 + size + (size & 1);
            }
            throw new InvalidDataException($"{name}: it has no data chunk.");
        }

        static (int, int) Format(ReadOnlySpan<byte> f, string name)
        {
            if (f.Length < 16) throw new InvalidDataException($"{name}: its fmt chunk is too short.");
            var tag = BinaryPrimitives.ReadUInt16LittleEndian(f);
            var channels = BinaryPrimitives.ReadUInt16LittleEndian(f[2..]);
            var rate = (int)BinaryPrimitives.ReadUInt32LittleEndian(f[4..]);
            var bits = BinaryPrimitives.ReadUInt16LittleEndian(f[14..]);
            var pcm = tag == 1 || tag == 0xFFFE && f.Length >= 26 && BinaryPrimitives.ReadUInt16LittleEndian(f[24..]) == 1;
            if (!pcm || bits != 16 || channels is < 1 or > 2 || rate is < 8000 or > 96000)
                throw new InvalidDataException($"{name}: a sound is a 16-bit PCM WAV, mono or stereo, 8 to 96 kHz.");
            return (channels, rate);
        }
    }

    // What the writer needs of an actor-mixer's NodeBaseParams (v154): its bus, where its parent's id is, its props and where it ends.
    sealed record NodeBase(uint Bus, int ParentAt, Dictionary<byte, uint> Props, int End)
    {
        public static NodeBase Read(byte[] d)
        {
            var r = new Reader(d);
            r.SkipEffects(true);
            r.SkipEffects(false);
            var bus = r.U32();
            var parentAt = r.At;
            r.U32();
            r.U8();
            var props = r.Props();
            r.SkipRanged();
            r.SkipPositioning();
            r.SkipAux();
            r.Skip(6);
            r.SkipStates();
            r.SkipCurves();
            return new(bus, parentAt, props, r.At);
        }
    }

    sealed class Reader(byte[] d)
    {
        public int At { get; private set; }
        void Need(int n) { if (At + n > d.Length) throw new InvalidDataException("the mixer's data ends early."); }
        public byte U8() { Need(1); return d[At++]; }
        public ushort U16() { Need(2); var v = BinaryPrimitives.ReadUInt16LittleEndian(d.AsSpan(At)); At += 2; return v; }
        public uint U32() { Need(4); var v = BinaryPrimitives.ReadUInt32LittleEndian(d.AsSpan(At)); At += 4; return v; }
        public void Skip(int n) { Need(n); At += n; }
        public int Var()
        {
            int b = U8(), v = b & 0x7F;
            while ((b & 0x80) != 0) { b = U8(); v = (v << 7) | (b & 0x7F); }
            return v;
        }

        // Effects {override, count, [bypass,] count x {index, id, bits}}; metadata the same without the bypass byte.
        public void SkipEffects(bool effects)
        {
            U8();
            var n = U8();
            if (n > 0 && effects) U8();
            Skip(6 * n);
        }

        public Dictionary<byte, uint> Props()
        {
            var n = U8();
            var ids = new byte[n];
            for (var i = 0; i < n; i++) ids[i] = U8();
            var props = new Dictionary<byte, uint>();
            foreach (var id in ids) props[id] = U32();
            return props;
        }

        public void SkipRanged() { var n = U8(); Skip(n + 8 * n); }

        public void SkipPositioning()
        {
            var bits = U8();
            if ((bits & 1) == 0 || (bits & 2) == 0) return;
            U8();
            if (((bits >> 5) & 3) == 0) return;
            Skip(5);
            Skip(16 * (int)U32());
            var items = (int)U32();
            Skip(8 * items + 12 * items);
        }

        public void SkipAux() { if ((U8() & 8) != 0) Skip(16); Skip(4); }

        public void SkipStates()
        {
            for (int i = 0, n = Var(); i < n; i++) { Var(); Skip(2); }
            for (int i = 0, n = Var(); i < n; i++)
            {
                Skip(5);
                for (int k = 0, m = Var(); k < m; k++) { Skip(4); Skip(6 * U16()); }
            }
        }

        public void SkipCurves()
        {
            for (int i = 0, n = U16(); i < n; i++)
            {
                Skip(6);
                Var();
                Skip(5);
                Skip(12 * U16());
            }
        }
    }
}
