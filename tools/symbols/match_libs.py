#!/usr/bin/env python3
"""Name a game's Katana SDK functions by finding the SDK libraries' code in its boot binary.

    python3 tools/symbols/match_libs.py --binary games/seaman/extracted/fs/1ST_READ.BIN \\
        --sdk "$KATANA_SDK_DIR/unpacked/Libraries/Gnu" --release r9 \\
        --out games/seaman/symbols.tsv

The SDK ships its libraries as ar archives of SH-4 ELF objects, one object per source file. A game
links each object it uses as one contiguous block, so this looks for every object's code section
in the binary. Bytes that a relocation patches (calls and pointers into other objects) differ from
game to game and are masked out; everything else must match exactly. A section found at exactly
one place names all of its symbols at once, small static helpers included. Sections that are not
found whole are tried function by function, for functions long enough to be distinctive.

Nothing is named on doubt: a pattern found at more than one place, or two different names claimed
for one address, names nothing. A wrong name sends a reader down the wrong path; a missing one
only leaves an address.

The output is the tab-separated file the translator reads (docs/game-config.md). Rows whose
source starts with "sdk-" are this tool's and are replaced on every run; any other row, such as a
hand-written one with the source "user", is kept as it is. The file holds only addresses and
names, never SDK code or text, so it can be committed.
"""

from __future__ import annotations

import argparse
import struct
import sys
from dataclasses import dataclass, field
from pathlib import Path

SHF_EXECINSTR = 0x4
SHT_SYMTAB, SHT_RELA, SHT_REL = 2, 4, 9
STT_NOTYPE, STT_FUNC = 0, 2

# How many bytes each SH relocation patches. Relaxation markers (USES, COUNT, ALIGN, CODE, DATA,
# LABEL) and the C++ vtable markers patch nothing; anything not listed is masked as a full word,
# which can only make a match less likely, never wrong.
RELOC_SIZE = {
    0: 0,    # NONE
    1: 4,    # DIR32
    2: 4,    # REL32
    3: 2,    # DIR8WPN
    4: 2,    # IND12W: bra/bsr to another object
    5: 2,    # DIR8WPL: mov.l @(disp,pc)
    6: 2,    # DIR8WPZ
    7: 2,    # DIR8BP
    8: 2,    # DIR8W
    9: 2,    # DIR8L
    25: 2,   # SWITCH16
    26: 4,   # SWITCH32
    27: 0, 28: 0, 29: 0, 30: 0, 31: 0, 32: 0,  # relaxation markers
    33: 1,   # SWITCH8
    34: 0, 35: 0,  # GNU_VTINHERIT, GNU_VTENTRY
}

MIN_SECTION_BYTES = 16   # fixed bytes a whole section needs before a unique match counts
MIN_FUNCTION_BYTES = 32  # the same for a single function matched on its own
KEY = 8                  # bytes of fixed code used to find candidate places


@dataclass
class Symbol:
    name: str
    offset: int  # within its section


@dataclass
class CodeSection:
    library: str      # archive the object came from, without "lib" and ".a"
    member: str       # object file name inside it
    name: str         # section name
    data: bytes
    mask: bytearray   # 1 where a relocation patches the byte
    symbols: list[Symbol] = field(default_factory=list)

    def fixed(self) -> int:
        return len(self.data) - sum(self.mask)


# ---- reading the SDK ---------------------------------------------------------------------------

def ar_members(blob: bytes):
    """(name, bytes) for each member of a System V / GNU ar archive."""
    if blob[:8] != b"!<arch>\n":
        raise ValueError("not an ar archive")
    names = b""
    pos = 8
    while pos + 60 <= len(blob):
        header = blob[pos:pos + 60]
        raw = header[:16].decode("ascii", "replace").rstrip()
        size = int(header[48:58])
        body = blob[pos + 60:pos + 60 + size]
        pos += 60 + size + (size & 1)
        if raw == "/":          # symbol index
            continue
        if raw == "//":         # long names table
            names = body
            continue
        if raw.startswith("/") and raw[1:].isdigit():
            start = int(raw[1:])
            end = names.index(b"/\n", start) if b"/\n" in names[start:] else names.index(b"\n", start)
            raw = names[start:end].decode("ascii", "replace")
        yield raw.rstrip("/"), body


def elf_code_sections(elf: bytes, library: str, member: str) -> list[CodeSection]:
    if elf[:4] != b"\x7fELF" or elf[4] != 1 or elf[5] != 1:
        return []  # only 32-bit little-endian objects, which is what the SDK ships
    shoff, = struct.unpack_from("<I", elf, 32)
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", elf, 46)
    secs = [struct.unpack_from("<IIIIIIIIII", elf, shoff + i * shentsize) for i in range(shnum)]

    def cstr(table: int, off: int) -> str:
        base = secs[table][4]
        end = elf.index(b"\0", base + off)
        return elf[base + off:end].decode("ascii", "replace")

    code: dict[int, CodeSection] = {}
    for i, s in enumerate(secs):
        name_off, typ, flags, _addr, off, size = s[:6]
        if flags & SHF_EXECINSTR and size and typ != 8:  # 8 is NOBITS
            code[i] = CodeSection(library, member, cstr(shstrndx, name_off), elf[off:off + size],
                                  bytearray(size))
    for s in secs:
        typ, off, size, link, info, entsize = s[1], s[4], s[5], s[6], s[7], s[9]
        if typ not in (SHT_RELA, SHT_REL) or info not in code:
            continue
        sec = code[info]
        step = entsize or (12 if typ == SHT_RELA else 8)
        for r in range(off, off + size, step):
            r_offset, r_info = struct.unpack_from("<II", elf, r)
            width = RELOC_SIZE.get(r_info & 0xFF, 4)
            for b in range(r_offset, min(r_offset + width, len(sec.mask))):
                sec.mask[b] = 1
    for s in secs:
        if s[1] != SHT_SYMTAB:
            continue
        off, size, link, entsize = s[4], s[5], s[6], s[9] or 16
        for e in range(off, off + size, entsize):
            st_name, st_value, _size, st_info, _other, st_shndx = struct.unpack_from("<IIIBBH", elf, e)
            if st_shndx not in code or (st_info & 0xF) not in (STT_NOTYPE, STT_FUNC) or not st_name:
                continue
            name = cstr(link, st_name)
            # Section and compiler-internal labels name no function.
            if not name or name.startswith((".", "$")) or name == code[st_shndx].name:
                continue
            code[st_shndx].symbols.append(Symbol(name, st_value))
    for sec in code.values():
        sec.symbols.sort(key=lambda y: y.offset)
    return list(code.values())


def load_sdk(paths: list[Path]) -> list[CodeSection]:
    sections: list[CodeSection] = []
    for path in paths:
        files = sorted(path.rglob("*")) if path.is_dir() else [path]
        for f in files:
            if f.suffix.lower() == ".a":
                lib = f.stem[3:] if f.stem.startswith("lib") else f.stem
                for member, body in ar_members(f.read_bytes()):
                    sections += elf_code_sections(body, lib, member)
            elif f.suffix.lower() in (".obj", ".o", ".elf"):
                sections += elf_code_sections(f.read_bytes(), f.stem, f.name)
    return sections


# ---- matching ----------------------------------------------------------------------------------

class Binary:
    def __init__(self, data: bytes, base: int):
        self.data = data
        self.base = base
        self._index: dict[bytes, list[int]] = {}
        for i in range(0, len(data) - KEY + 1, 2):  # SH-4 code is halfword aligned
            self._index.setdefault(data[i:i + KEY], []).append(i)

    def find(self, data: bytes, mask: bytes | bytearray) -> list[int]:
        """Every halfword-aligned offset where `data` matches outside `mask`."""
        anchor = next((k for k in range(0, len(data) - KEY + 1, 2)
                       if not any(mask[k:k + KEY])), None)
        if anchor is None:
            return []
        hits = []
        for pos in self._index.get(data[anchor:anchor + KEY], ()):
            start = pos - anchor
            if start < 0 or start + len(data) > len(self.data):
                continue
            window = self.data[start:start + len(data)]
            if all(m or a == b for a, b, m in zip(window, data, mask)):
                hits.append(start)
        return hits


@dataclass
class Claim:
    address: int
    name: str
    source: str


def match(binary: Binary, sections: list[CodeSection], release: str) -> tuple[list[Claim], dict]:
    claims: list[Claim] = []
    stats = {"sections": len(sections), "sections_matched": 0, "functions_matched": 0,
             "ambiguous": 0}
    for sec in sections:
        if not sec.symbols:
            continue
        origin = f"sdk-{release} {sec.library}:{sec.member}"
        hits = binary.find(sec.data, sec.mask) if sec.fixed() >= MIN_SECTION_BYTES else []
        if len(hits) == 1:
            stats["sections_matched"] += 1
            for sym in sec.symbols:
                claims.append(Claim(binary.base + hits[0] + sym.offset, sym.name, origin))
            continue
        if len(hits) > 1:
            stats["ambiguous"] += 1
            continue
        # Not linked whole, or linked from a different build of the library: try each function.
        bounds = [y.offset for y in sec.symbols] + [len(sec.data)]
        for sym, end in zip(sec.symbols, bounds[1:]):
            data, mask = sec.data[sym.offset:end], sec.mask[sym.offset:end]
            if len(data) - sum(mask) < MIN_FUNCTION_BYTES:
                continue
            found = binary.find(data, mask)
            if len(found) == 1:
                stats["functions_matched"] += 1
                claims.append(Claim(binary.base + found[0], sym.name, origin + " (function)"))
            elif found:
                stats["ambiguous"] += 1
    return claims, stats


def resolve(claims: list[Claim]) -> tuple[dict[int, Claim], int]:
    """One name per address. The same name found through two objects (a debug and a release
    build of one library) is one answer; two different names for one address is no answer."""
    by_address: dict[int, list[Claim]] = {}
    for c in claims:
        by_address.setdefault(c.address, []).append(c)
    out: dict[int, Claim] = {}
    conflicts = 0
    for addr, cs in by_address.items():
        names = {c.name for c in cs}
        if len(names) == 1:
            # Prefer a whole-section match as the recorded source; it is the stronger evidence.
            out[addr] = min(cs, key=lambda c: c.source.endswith("(function)"))
        else:
            conflicts += 1
    return out, conflicts


# ---- the symbols file --------------------------------------------------------------------------

HEADER = ("# address\tname\tsource  Function names for Ghidra and dream-recomp. Rows whose\n"
          "# source starts with sdk- are rewritten by tools/symbols/match_libs.py. Add your own with\n"
          "# the source user.\n")


def read_kept_rows(path: Path) -> list[tuple[int, str, str]]:
    rows = []
    if not path.exists():
        return rows
    for line in path.read_text(encoding="utf-8").splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        parts = line.split("\t")
        if len(parts) < 3 or parts[2].startswith("sdk-"):
            continue
        rows.append((int(parts[0], 16), parts[1], parts[2]))
    return rows


def write_symbols(path: Path, named: dict[int, Claim], kept: list[tuple[int, str, str]]) -> int:
    rows = {addr: (name, src) for addr, name, src in kept}  # the owner's rows win on conflict
    for addr, c in named.items():
        rows.setdefault(addr, (c.name, c.source))
    lines = [HEADER]
    for addr in sorted(rows):
        name, src = rows[addr]
        lines.append(f"0x{addr:08x}\t{name}\t{src}\n")
    path.write_text("".join(lines), encoding="utf-8", newline="\n")
    return len(rows)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--binary", required=True, type=Path, help="the game's boot binary, plain")
    ap.add_argument("--base", default="0x0C010000",
                    help="the binary's link address (default 0x0C010000)")
    ap.add_argument("--sdk", required=True, type=Path, action="append",
                    help="a directory of SDK .a archives or .obj files, or one file; repeatable")
    ap.add_argument("--release", required=True, help="the SDK release, for the source column (r9)")
    ap.add_argument("--out", required=True, type=Path, help="symbols.tsv to write or update")
    args = ap.parse_args(argv)

    sections = load_sdk(args.sdk)
    if not sections:
        print("no SDK code found under " + ", ".join(map(str, args.sdk)), file=sys.stderr)
        return 1
    binary = Binary(args.binary.read_bytes(), int(args.base, 0))
    claims, stats = match(binary, sections, args.release)
    named, conflicts = resolve(claims)
    total = write_symbols(args.out, named, read_kept_rows(args.out))
    print(f"{stats['sections']} SDK code sections; {stats['sections_matched']} found whole, "
          f"{stats['functions_matched']} functions found on their own, {stats['ambiguous']} "
          f"ambiguous and skipped")
    print(f"{len(named)} addresses named ({conflicts} with conflicting names left out); "
          f"wrote {total} rows to {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
