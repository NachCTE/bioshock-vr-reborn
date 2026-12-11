# rva-port.ps1 - map RVAs from one build of a PE to another build of the same
# program (a game patch). Read-only, and an ALGORITHM over two PEs passed as
# parameters: it embeds no game data, and its output (game-derived addresses)
# belongs in the per-game ENGINE_NOTES, never in a committed dump.
#
# Code RVA (inside the old .text): take the bytes at the RVA, wildcard every
# relocated dword (.reloc) and every E8/E9 rel32 whose target lands in .text,
# and grow the signature until it matches exactly once in the new .text.
# The match is "exact" when no wildcard was needed beyond relocations/calls -
# displacements (struct offsets) inside the window are then proven unchanged.
#
# Data RVA (anywhere else: .rdata/.data/IAT/vtables): every relocated dword in
# the old .text that points INTO [rva, rva+8) is an xref. Each xref's
# surrounding code is matched in the new .text the same way, and the new
# dword at the same spot names the new address. Votes across xrefs; the
# answer is the majority, and the vote split is printed.
#
#   .\tools\rva-port.ps1 -Old E:\old\BioshockHD.exe -New E:\new\BioshockHD.exe -Rva 61CAE0,13784E4
# NOTE: keep this file pure ASCII (PowerShell 5.1 misreads BOM-less UTF-8).
param(
    [Parameter(Mandatory = $true)][string]$Old,
    [Parameter(Mandatory = $true)][string]$New,
    [Parameter(Mandatory = $true)][string[]]$Rva
)
$ErrorActionPreference = "Stop"

Add-Type -TypeDefinition @'
using System; using System.Collections.Generic; using System.IO; using System.Linq;
public class Pe {
    public byte[] B; public uint Base; public List<uint[]> Secs = new List<uint[]>(); // va, vsize, raw, rawsize
    public HashSet<uint> Relocs = new HashSet<uint>(); public uint TextVa, TextEnd;
    public Pe(string path) {
        B = File.ReadAllBytes(path);
        int pe = BitConverter.ToInt32(B, 0x3C); int n = BitConverter.ToUInt16(B, pe + 6);
        int opt = BitConverter.ToUInt16(B, pe + 20); Base = BitConverter.ToUInt32(B, pe + 24 + 28);
        for (int i = 0; i < n; i++) { int o = pe + 24 + opt + 40 * i;
            Secs.Add(new uint[] { BitConverter.ToUInt32(B, o + 12), BitConverter.ToUInt32(B, o + 8),
                                  BitConverter.ToUInt32(B, o + 20), BitConverter.ToUInt32(B, o + 16) }); }
        TextVa = Secs[0][0]; TextEnd = Secs[0][0] + Secs[0][1];
        uint relVa = BitConverter.ToUInt32(B, pe + 24 + 96 + 5 * 8), relSz = BitConverter.ToUInt32(B, pe + 24 + 96 + 5 * 8 + 4);
        int p = Off(relVa), end = p + (int)relSz;
        while (p < end) { uint page = BitConverter.ToUInt32(B, p); uint sz = BitConverter.ToUInt32(B, p + 4); if (sz == 0) break;
            for (int k = 8; k < sz; k += 2) { ushort e = BitConverter.ToUInt16(B, p + k); if ((e >> 12) == 3) Relocs.Add(page + (uint)(e & 0xFFF)); }
            p += (int)sz; }
    }
    public int Off(uint rva) { foreach (var s in Secs) if (rva >= s[0] && rva < s[0] + s[3]) return (int)(rva - s[0] + s[2]); return -1; }
    public uint Dw(uint rva) { int o = Off(rva); return o < 0 ? 0 : BitConverter.ToUInt32(B, o); }
    public bool InText(uint rva) { return rva >= TextVa && rva < TextEnd; }
    // Signature at rva: bytes + mask (true = must match).
    public bool[] Mask(uint rva, int len) {
        var m = new bool[len]; for (int i = 0; i < len; i++) m[i] = true;
        for (int i = -3; i < len; i++) if (Relocs.Contains((uint)(rva + i))) for (int k = 0; k < 4; k++) if (i + k >= 0 && i + k < len) m[i + k] = false;
        for (int i = 0; i + 4 < len; i++) { byte op = B[Off((uint)(rva + i))];
            if (op == 0xE8 || op == 0xE9) { uint t = (uint)(rva + i + 5 + BitConverter.ToInt32(B, Off((uint)(rva + i + 1))));
                if (InText(t)) for (int k = 1; k <= 4; k++) m[i + k] = false; } }
        return m;
    }
}
public static class Port {
    // Returns new rvas of every match of old[rva-pre .. rva-pre+len) in neu .text, at offset +pre.
    public static List<uint> Find(Pe old, Pe neu, uint at, int len, int max) {
        var res = new List<uint>(); int so = old.Off(at); if (so < 0 || so + len > old.B.Length) return res;
        bool[] m = old.Mask(at, len); int anchor = -1;
        for (int i = 0; i + 4 <= len; i++) if (m[i] && m[i + 1] && m[i + 2] && m[i + 3]) { anchor = i; break; }
        if (anchor < 0) return res;
        var t = neu.Secs[0]; int tb = (int)t[2], te = (int)(t[2] + Math.Min(t[1], t[3]));
        byte a0 = old.B[so + anchor]; uint a = BitConverter.ToUInt32(old.B, so + anchor);
        for (int p = tb + anchor; p + len - anchor <= te; p++) {
            if (neu.B[p] != a0 || BitConverter.ToUInt32(neu.B, p) != a) continue;
            int s = p - anchor; bool ok = true;
            for (int i = 0; i < len && ok; i++) if (m[i] && neu.B[s + i] != old.B[so + i]) ok = false;
            if (ok) { res.Add((uint)(s - t[2] + t[0])); if (res.Count > max) break; }
        }
        return res;
    }
    // Signature starting `skip` bytes into the target, so a changed prologue
    // can still be anchored by the body; the answer subtracts skip back out.
    public static string Code(Pe old, Pe neu, uint rva) {
        string first = null;
        foreach (int skip in new[] { 0, 8, 16, 32, 64 }) {
            foreach (int len in new[] { 16, 24, 32, 48, 64, 96, 128, 192, 256 }) {
                var r = Find(old, neu, (uint)(rva + skip), len, 1);
                if (r.Count == 1) return string.Format("0x{0:X} (sig {1} B{2}, same {3} B)", r[0] - (uint)skip, len,
                                                       skip > 0 ? ", skip " + skip + " - CHECK PROLOGUE" : "",
                                                       Same(old, neu, rva, r[0] - (uint)skip));
                if (r.Count == 0) { if (first == null) first = len == 16 ? "NO MATCH" : "NO UNIQUE MATCH (lost at " + len + " B)"; break; }
            }
        }
        if (first != null) return first;
        var all = Find(old, neu, rva, 256, 8);
        return "AMBIGUOUS at 256 B: " + string.Join(" ", all.Select(a => string.Format("0x{0:X}", a)));
    }
    // How far the masked bytes agree from the match on (cap 4096): a whole
    // function agreeing means every displacement in it - struct offsets,
    // vtable slots, stack frame - is unchanged between the builds.
    public static int Same(Pe old, Pe neu, uint o, uint n) {
        const int cap = 4096; int so = old.Off(o), sn = neu.Off(n); bool[] m = old.Mask(o, cap);
        for (int i = 0; i < cap; i++) if (m[i] && old.B[so + i] != neu.B[sn + i]) return i;
        return cap;
    }
    public static string Data(Pe old, Pe neu, uint rva) {
        var votes = new Dictionary<uint, int>(); int xrefs = 0, lost = 0;
        foreach (uint f in old.Relocs) {
            if (!old.InText(f)) continue; uint v = old.Dw(f) - old.Base; if (v != rva) continue; // exact: neighbours at +4 are other variables
            xrefs++; uint delta = v - rva; bool got = false;
            // Window before the field (then the field's own instruction tail),
            // else a window starting at the field running forward.
            foreach (int[] w in new[] { new[] { 16, 12 }, new[] { 24, 12 }, new[] { 32, 12 }, new[] { 48, 12 },
                                        new[] { 2, 24 }, new[] { 2, 40 }, new[] { 2, 64 } }) {
                var r = Find(old, neu, (uint)(f - w[0]), w[0] + w[1], 1);
                if (r.Count == 1) { uint nv = neu.Dw(r[0] + (uint)w[0]) - neu.Base - delta;
                    votes[nv] = votes.ContainsKey(nv) ? votes[nv] + 1 : 1; got = true; break; }
            }
            if (!got) lost++;
            if (xrefs >= 40) break;
        }
        if (votes.Count == 0) return string.Format("NO MATCH ({0} xrefs, all lost)", xrefs);
        var top = votes.OrderByDescending(kv => kv.Value).ToList();
        return string.Format("0x{0:X} (votes {1}/{2} xrefs{3}{4})", top[0].Key, top[0].Value, xrefs,
            lost > 0 ? ", " + lost + " unmatched" : "",
            top.Count > 1 ? ", OTHERS: " + string.Join(" ", top.Skip(1).Select(kv => string.Format("0x{0:X}x{1}", kv.Key, kv.Value))) : "");
    }
}
'@

$o = New-Object Pe $Old
$n = New-Object Pe $New
foreach ($s in ($Rva -split ',')) {
    $r = [Convert]::ToUInt32(($s.Trim() -replace '^0x', ''), 16)
    $kind = if ($o.InText($r)) { "code" } else { "data" }
    $out = if ($kind -eq "code") { [Port]::Code($o, $n, $r) } else { [Port]::Data($o, $n, $r) }
    "{0,-10} {1}  {2}" -f ("0x{0:X}" -f $r), $kind, $out
}
