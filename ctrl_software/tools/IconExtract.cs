using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.InteropServices;

// 从 exe 里把整个图标组（所有尺寸）导出成标准 .ico
// 用法: IconExtract.exe <input.exe> <output.ico>
public class IconExtract
{
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern IntPtr LoadLibraryEx(string file, IntPtr reserved, uint flags);

    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool FreeLibrary(IntPtr mod);

    [DllImport("kernel32.dll", SetLastError = true)]
    static extern IntPtr FindResource(IntPtr mod, IntPtr name, IntPtr type);

    [DllImport("kernel32.dll", SetLastError = true)]
    static extern IntPtr LoadResource(IntPtr mod, IntPtr res);

    [DllImport("kernel32.dll", SetLastError = true)]
    static extern IntPtr LockResource(IntPtr data);

    [DllImport("kernel32.dll", SetLastError = true)]
    static extern uint SizeofResource(IntPtr mod, IntPtr res);

    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool EnumResourceNames(IntPtr mod, IntPtr type, EnumResNameProc cb, IntPtr param);

    delegate bool EnumResNameProc(IntPtr mod, IntPtr type, IntPtr name, IntPtr param);

    const uint LOAD_LIBRARY_AS_DATAFILE = 0x00000002;
    static readonly IntPtr RT_ICON = new IntPtr(3);
    static readonly IntPtr RT_GROUP_ICON = new IntPtr(14);

    struct GrpEntry
    {
        public byte width, height, colors, reserved;
        public ushort planes, bitCount;
        public uint bytesInRes;
        public ushort id;
    }

    static byte[] ReadResource(IntPtr mod, IntPtr type, int id)
    {
        IntPtr res = FindResource(mod, new IntPtr(id), type);
        if (res == IntPtr.Zero) return null;
        uint size = SizeofResource(mod, res);
        IntPtr data = LockResource(LoadResource(mod, res));
        if (data == IntPtr.Zero || size == 0) return null;
        byte[] buf = new byte[size];
        Marshal.Copy(data, buf, 0, (int)size);
        return buf;
    }

    public static int Main(string[] args)
    {
        if (args.Length < 2)
        {
            Console.WriteLine("usage: IconExtract.exe <input.exe> <output.ico>");
            return 1;
        }

        IntPtr mod = LoadLibraryEx(Path.GetFullPath(args[0]), IntPtr.Zero, LOAD_LIBRARY_AS_DATAFILE);
        if (mod == IntPtr.Zero)
        {
            Console.WriteLine("cannot load: " + args[0]);
            return 1;
        }

        var groups = new List<int>();
        EnumResourceNames(mod, RT_GROUP_ICON, (m, t, name, p) =>
        {
            groups.Add(name.ToInt32());
            return true;
        }, IntPtr.Zero);

        if (groups.Count == 0)
        {
            Console.WriteLine("no icon group found");
            return 1;
        }

        // 取第一个（通常是主图标）
        byte[] grp = ReadResource(mod, RT_GROUP_ICON, groups[0]);
        if (grp == null) { Console.WriteLine("group read failed"); return 1; }

        int count = BitConverter.ToUInt16(grp, 4);
        var entries = new List<GrpEntry>();
        for (int i = 0; i < count; i++)
        {
            int off = 6 + i * 14;
            GrpEntry e = new GrpEntry();
            e.width = grp[off];
            e.height = grp[off + 1];
            e.colors = grp[off + 2];
            e.reserved = grp[off + 3];
            e.planes = BitConverter.ToUInt16(grp, off + 4);
            e.bitCount = BitConverter.ToUInt16(grp, off + 6);
            e.bytesInRes = BitConverter.ToUInt32(grp, off + 8);
            e.id = BitConverter.ToUInt16(grp, off + 12);
            entries.Add(e);
        }

        var images = new List<byte[]>();
        foreach (GrpEntry e in entries)
        {
            byte[] img = ReadResource(mod, RT_ICON, e.id);
            if (img == null) { Console.WriteLine("missing image id " + e.id); continue; }
            images.Add(img);
            Console.WriteLine(string.Format("  {0}x{1} {2}bpp {3}B", e.width == 0 ? 256 : e.width,
                e.height == 0 ? 256 : e.height, e.bitCount, img.Length));
        }

        FreeLibrary(mod);

        if (images.Count == 0) return 1;

        // 写 ICO
        using (var fs = new FileStream(args[1], FileMode.Create))
        using (var w = new BinaryWriter(fs))
        {
            w.Write((ushort)0);              // reserved
            w.Write((ushort)1);              // type = icon
            w.Write((ushort)images.Count);   // count
            int offset = 6 + 16 * images.Count;
            for (int i = 0; i < images.Count; i++)
            {
                GrpEntry e = entries[i];
                w.Write(e.width);
                w.Write(e.height);
                w.Write(e.colors);
                w.Write(e.reserved);
                w.Write(e.planes);
                w.Write(e.bitCount);
                w.Write((uint)images[i].Length);
                w.Write((uint)offset);
                offset += images[i].Length;
            }
            foreach (byte[] img in images) w.Write(img);
        }

        Console.WriteLine("written " + args[1] + " (" + images.Count + " images)");
        return 0;
    }
}
