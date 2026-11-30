"""match_libs.py against synthetic SDK objects: no SDK files are needed or used.

Each test builds tiny SH-4 ELF objects and ar archives in memory, a binary that links some of
them, and checks what gets named. The cases are the ones that decide whether a name can be
trusted: relocated bytes may differ, a pattern found twice names nothing, two names for one place
name nothing, and the owner's own rows survive a rerun.
"""

from __future__ import annotations

import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import match_libs  # noqa: E402

BASE = 0x0C010000


def elf_object(code: bytes, symbols: list[tuple[str, int]], relocs: list[tuple[int, int]]) -> bytes:
    """A relocatable SH-4 ELF with one code section 'P', its symbols, and RELA entries
    (offset, type) against it."""
    shstr = b"\0P\0.relaP\0.symtab\0.strtab\0.shstrtab\0"
    off = lambda s: shstr.index(s)  # noqa: E731
    strtab = b"\0" + b"".join(n.encode() + b"\0" for n, _ in symbols)
    syms = bytearray(16)  # the null symbol
    pos = 1
    for name, value in symbols:
        syms += struct.pack("<IIIBBH", pos, value, 0, (1 << 4) | 2, 0, 1)  # GLOBAL FUNC in P
        pos += len(name) + 1
    rela = b"".join(struct.pack("<IIi", o, t, 0) for o, t in relocs)

    body = bytearray(52)
    sections = []  # (name, type, flags, data, link, info, entsize)
    sections.append((b"P\0", 1, 0x6, code, 0, 0, 0))
    sections.append((b".relaP\0", 4, 0, rela, 3, 1, 12))
    sections.append((b".symtab\0", 2, 0, bytes(syms), 4, 1, 16))
    sections.append((b".strtab\0", 3, 0, strtab, 0, 0, 0))
    sections.append((b".shstrtab\0", 3, 0, shstr, 0, 0, 0))
    offsets = []
    for s in sections:
        offsets.append(len(body))
        body += s[3]
        body += b"\0" * (-len(body) % 4)
    shoff = len(body)
    body += bytes(40)  # null section header
    for (name, typ, flags, data, link, info, entsize), o in zip(sections, offsets):
        body += struct.pack("<IIIIIIIIII", off(name), typ, flags, 0, o, len(data), link, info, 4,
                            entsize)
    struct.pack_into("<4sBBB", body, 0, b"\x7fELF", 1, 1, 1)
    struct.pack_into("<HHI", body, 16, 1, 42, 1)  # relocatable, SuperH
    struct.pack_into("<I", body, 32, shoff)
    struct.pack_into("<HHHHHH", body, 40, 52, 0, 0, 40, len(sections) + 1, len(sections))
    return bytes(body)


def ar_archive(members: dict[str, bytes]) -> bytes:
    out = bytearray(b"!<arch>\n")
    for name, data in members.items():
        out += f"{name + '/':<16}{0:<12}{0:<6}{0:<6}{644:<8}{len(data):<10}`\n".encode()
        out += data
        if len(data) & 1:
            out += b"\n"
    return bytes(out)


def code(*words: int) -> bytes:
    return struct.pack(f"<{len(words)}H", *words)


# Two distinct functions, each long enough to be distinctive on its own.
FN_A = code(0x2FE6, 0x6EF3, 0xE001, 0x7002, 0x7003, 0x7004, 0x7005, 0x7006, 0x7007, 0x7008,
            0x6EF6, 0x000B, 0x0009, 0x0009, 0x0009, 0x0009)
FN_B = code(0x4F22, 0xE105, 0x3108, 0x3108, 0x3108, 0x3108, 0x3108, 0x3108, 0xD001, 0x400B,
            0x0009, 0x4F26, 0x000B, 0x0009, 0x0009, 0x0009)
# FN_B's literal at +0x10 is a pointer the linker fills in: different in every game.
FN_B_RELOC = (0x10, 1)


def run(tmp: Path, archives: dict[str, dict[str, bytes]], image: bytes,
        existing: str | None = None) -> dict[str, tuple[str, str]]:
    sdk = tmp / "sdk"
    sdk.mkdir(exist_ok=True)
    for lib, members in archives.items():
        (sdk / f"lib{lib}.a").write_bytes(ar_archive(members))
    binary = tmp / "1ST_READ.BIN"
    binary.write_bytes(image)
    out = tmp / "symbols.tsv"
    if existing is not None:
        out.write_text(existing, encoding="utf-8")
    assert match_libs.main(["--binary", str(binary), "--sdk", str(sdk), "--release", "r9",
                            "--out", str(out)]) == 0
    rows = {}
    for line in out.read_text(encoding="utf-8").splitlines():
        if line.startswith("0x"):
            addr, name, src = line.split("\t")
            rows[name] = (addr, src)
    return rows


def linked(*parts: bytes) -> bytes:
    return b"".join(parts)


def test_a_whole_object_names_every_symbol_despite_relocated_bytes(tmp_path):
    obj = elf_object(FN_A + FN_B, [("_fnA", 0), ("_fnB", 32)], [(32 + FN_B_RELOC[0], 1)])
    # The game's copy has its own value in the relocated word.
    game_b = bytearray(FN_B)
    struct.pack_into("<I", game_b, FN_B_RELOC[0], 0x8C123456)
    image = linked(code(0x0009) * 8, FN_A, bytes(game_b), code(0x0009) * 8)
    rows = run(tmp_path, {"shinobi": {"a_.obj.elf": obj}}, image)
    assert rows["_fnA"] == (f"0x{BASE + 16:08x}", "sdk-r9 shinobi:a_.obj.elf")
    assert rows["_fnB"][0] == f"0x{BASE + 48:08x}"


def test_a_pattern_found_twice_names_nothing(tmp_path):
    obj = elf_object(FN_A, [("_fnA", 0)], [])
    image = linked(FN_A, code(0x0009) * 4, FN_A)
    assert run(tmp_path, {"ninja": {"a_.obj.elf": obj}}, image) == {}


def test_two_names_for_one_place_name_nothing(tmp_path):
    one = elf_object(FN_A, [("_fnA", 0)], [])
    other = elf_object(FN_A, [("_fnOther", 0)], [])
    rows = run(tmp_path, {"kamui2": {"a_.obj.elf": one}, "km2util": {"b_.obj.elf": other}}, FN_A)
    assert rows == {}


def test_the_same_name_from_two_libraries_is_one_answer(tmp_path):
    # A release and a debug build of one library carry the same object.
    obj = elf_object(FN_A, [("_fnA", 0)], [])
    rows = run(tmp_path, {"kamui2": {"a_.obj.elf": obj}, "kamui2_d": {"a_.obj.elf": obj}}, FN_A)
    assert rows["_fnA"][0] == f"0x{BASE:08x}"


def test_a_changed_object_still_names_its_unchanged_functions(tmp_path):
    # The game's build of the object has a different second function: the section is not found
    # whole, and the first function, 32 fixed bytes, is found on its own. The changed one is not
    # named, and neither would a function under 32 fixed bytes be: too short to be distinctive.
    obj = elf_object(FN_A + FN_B, [("_fnA", 0), ("_fnB", 32)], [(32 + FN_B_RELOC[0], 1)])
    changed_b = bytearray(FN_B)
    changed_b[2:4] = code(0xE10F)
    rows = run(tmp_path, {"shinobi": {"a_.obj.elf": obj}}, linked(FN_A, bytes(changed_b)))
    assert rows["_fnA"] == (f"0x{BASE:08x}", "sdk-r9 shinobi:a_.obj.elf (function)")
    assert "_fnB" not in rows


def test_a_rerun_replaces_its_own_rows_and_keeps_the_owners(tmp_path):
    obj = elf_object(FN_A, [("_fnA", 0)], [])
    existing = (f"0x{BASE:08x}\t_staleName\tsdk-r8 old:x.obj\n"
                f"0x{BASE + 0x100:08x}\tmy_helper\tuser\n")
    rows = run(tmp_path, {"ninja": {"a_.obj.elf": obj}}, linked(FN_A, bytes(0x100)), existing)
    assert "_staleName" not in rows
    assert rows["_fnA"][0] == f"0x{BASE:08x}"
    assert rows["my_helper"] == (f"0x{BASE + 0x100:08x}", "user")
