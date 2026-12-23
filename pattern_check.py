#!/usr/bin/env python3
"""Check which Osiris byte patterns match the installed client.dll / engine.dll."""
import re, struct, sys

OSIRIS = r"C:\Users\Pota\AppData\Local\hermes\cache\scratch\osiris\Source\BytePatterns"
GAME = r"C:\program files (x86)\steam\steamapps\common\csgo legacy"

def text_section(path):
    data = open(path, "rb").read()
    e = struct.unpack_from("<I", data, 0x3C)[0]
    coff = e + 4
    machine, nsec, ts, psym, nsym, optsize, ch = struct.unpack_from("<HHIIIHH", data, coff)
    opt = coff + 20
    magic = struct.unpack_from("<H", data, opt)[0]
    sec = opt + optsize
    for i in range(nsec):
        s = data[sec + i * 40: sec + (i + 1) * 40]
        name = s[:8].rstrip(b"\0").decode(errors="replace")
        vsize, vaddr, rawsize, rawptr = struct.unpack_from("<IIII", s, 8)
        if name == ".text":
            return data[rawptr:rawptr + rawsize], vaddr
    raise RuntimeError("no .text in %s" % path)

def pat_to_re(pat):
    parts = pat.split()
    out = []
    for p in parts:
        if p == "?" or p == "??":
            out.append(b".")
        else:
            out.append(re.escape(bytes([int(p, 16)])))
    return re.compile(b"".join(out), re.S)

def parse_patterns(hpath):
    txt = open(hpath, encoding="utf-8", errors="replace").read()
    lines = txt.splitlines()
    pats = []
    cur_fn = None
    for i, line in enumerate(lines):
        # crude: pattern string followed by _pat
        for m in re.finditer(r'"([0-9A-Fa-f? ]{8,})"_pat', line):
            pats.append((i + 1, m.group(1).strip()))
    return pats

def main():
    client, _ = text_section(GAME + r"\csgo\bin\client.dll")
    engine, _ = text_section(GAME + r"\bin\engine.dll")
    print("client .text", len(client), "engine .text", len(engine))
    for hdr, buf, label in [("WindowsClientPatternFinder.h", client, "client"),
                            ("WindowsEnginePatternFinder.h", engine, "engine")]:
        pats = parse_patterns(OSIRIS + "\\" + hdr)
        print("=== %s: %d patterns" % (label, len(pats)))
        bad = []
        for lineno, pat in pats:
            rx = pat_to_re(pat)
            hits = len(rx.findall(buf))
            if hits == 0:
                bad.append((lineno, pat))
        print("  missing:", len(bad))
        for lineno, pat in bad:
            print("   line %d: %s" % (lineno, pat))

if __name__ == "__main__":
    main()
