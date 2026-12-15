#!/usr/bin/env python3
"""Check src/client/Signatures.h against a libminecraftpe.so (ELF64 arm64).

Usage: python3 tools/check_signatures.py path/to/libminecraftpe.so [path/to/Signatures.h]

Mirrors Minsa's resolveSignature(): the pattern is searched in the executable
segments and the first hit is used. This script also reports patterns that match
more than once, because those would silently hook the wrong function.
Exit code 0 = every signature found exactly once, 1 = something is missing/ambiguous.
Standard library only.
"""
import re, struct, sys
from pathlib import Path

def exec_segments(d):
    if d[:4] != b"\x7fELF":
        sys.exit("not an ELF file")
    phoff, = struct.unpack_from("<Q", d, 0x20)
    phentsize, phnum = struct.unpack_from("<HH", d, 0x36)
    segs = []
    for i in range(phnum):
        p, fl, off, va, _pa, fs, _ms, _al = struct.unpack_from("<IIQQQQQQ", d, phoff + i * phentsize)
        if p == 1 and fl & 1:
            segs.append((off, va, fs))
    return segs

def compile_pattern(sig):
    out = []
    for t in sig.split():
        out.append(b"." if t in ("?", "??") else re.escape(bytes([int(t, 16)])))
    return re.compile(b"".join(out), re.S)

def find_all(d, segs, rx, limit=8):
    hits = []
    for off, va, fs in segs:
        pos = off
        end = off + fs
        while len(hits) < limit:
            m = rx.search(d, pos, end)
            if not m:
                break
            hits.append(m.start() - off + va)
            pos = m.start() + 1  # overlapping matches count too
    return hits

def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    lib = Path(sys.argv[1]).read_bytes()
    hdr = Path(sys.argv[2] if len(sys.argv) > 2 else Path(__file__).resolve().parent.parent / "src/client/Signatures.h").read_text()
    sigs = re.findall(r'inline constexpr std::string_view (\w+) =\s*R"sig\((.*?)\)sig"', hdr, re.S)
    segs = exec_segments(lib)
    bad = 0
    for name, sig in sigs:
        hits = find_all(lib, segs, compile_pattern(sig))
        if not hits:
            status = "NOT FOUND"; bad += 1
        elif len(hits) > 1:
            status = "AMBIGUOUS (" + ", ".join(hex(h) for h in hits) + ")"; bad += 1
        else:
            status = "ok  RVA " + hex(hits[0])
        print(f"{name:22s} {status}")
    print(f"\n{len(sigs) - bad}/{len(sigs)} signatures resolve to exactly one address")
    sys.exit(1 if bad else 0)

if __name__ == "__main__":
    main()
