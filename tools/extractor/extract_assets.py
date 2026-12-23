#!/usr/bin/env python3
"""MKDS-PS2 asset extractor (runs on a PC, with your own ROM).

Usage:
  python3 extract_assets.py "Mario Kart DS (Europe).nds" --output assets/
  python3 extract_assets.py rom.nds --list        # inventory only, no extraction

Reads the NDS header + FNT/FAT (NitroFS filesystem), extracts the files and
writes assets/manifest.txt classifying NSBMD/NSBTX/KCL/NKM/SDAT etc.
No Nintendo assets ship with the project: everything comes from your ROM,
as with the Mario 64 / Mario Kart 64 PS2 recompilations. Conversion to
GS/SPU2 formats (texture -> PSMT8/CT32, model -> VU1 triangle list,
SDAT -> SPU2 samples) is the next phase; see docs/ROADMAP.md.
"""
import argparse, hashlib, struct, sys
from pathlib import Path

EXPECTED = {  # known SHA-1 hashes (table from mkds-main)
    "ce97d9b43f0d3ca0d48b781983e8a16f6393378f": "Europe AMCP",
    "691e00d9a5dd80b04f80cc7559503e8b06848785": "USA AMCE",
}
KINDS = {".nsbmd": "model3d", ".nsbtx": "texture", ".kcl": "collision",
         ".nkm": "track", ".sdat": "audio", ".narc": "file",
         ".nsbca": "animation", ".nsbtp": "anim_texture", ".nscr": "screen2d",
         ".ncgr": "graphics2d", ".nclr": "palette", ".ncer": "cells2d"}


def parse_fnt(data, fnt_off):
    """Return {file_id: path} by walking the NitroFS name table."""
    dirs = {}   # dir_id -> (subtable offset, first file_id)
    count = struct.unpack_from("<H", data, fnt_off + 6)[0]
    for i in range(count):
        off, first_id, _parent = struct.unpack_from("<IHH", data, fnt_off + i * 8)
        dirs[0xF000 + i] = (fnt_off + off, first_id)
    files = {}

    def walk(dir_id, prefix):
        pos, file_id = dirs[dir_id]
        while True:
            (length,) = struct.unpack_from("<B", data, pos); pos += 1
            if length == 0:
                return
            is_dir = bool(length & 0x80); length &= 0x7F
            name = data[pos:pos + length].decode("ascii", "replace"); pos += length
            if is_dir:
                (sub,) = struct.unpack_from("<H", data, pos); pos += 2
                walk(sub, prefix + name + "/")
            else:
                files[file_id] = prefix + name
                file_id += 1

    walk(0xF000, "")
    return files


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("rom")
    ap.add_argument("--output", "--saida", dest="output", default="assets",
                    help="output folder (default assets/)")
    ap.add_argument("--list", "--listar", dest="list", action="store_true",
                    help="inventory only, do not extract")
    args = ap.parse_args()

    data = Path(args.rom).read_bytes()
    if len(data) < 0x200 or data[12:16] not in (b"AMCP", b"AMCE"):
        sys.exit("This does not look like a Mario Kart DS ROM (game code AMCP/AMCE).")
    sha1 = hashlib.sha1(data).hexdigest()
    print(f"ROM: {data[0:12].rstrip(bytes(1))!r} code={data[12:16].decode()} "
          f"sha1={sha1} ({EXPECTED.get(sha1, 'unknown - check the dump')})")

    fnt_off, fnt_size, fat_off, fat_size = struct.unpack_from("<IIII", data, 0x40)
    names = parse_fnt(data, fnt_off)
    entries = []
    for fid in sorted(names):
        start, end = struct.unpack_from("<II", data, fat_off + fid * 8)
        entries.append((names[fid], start, end - start))

    by_kind = {}
    for path, _s, size in entries:
        kind = KINDS.get(Path(path).suffix.lower(), "other")
        by_kind[kind] = by_kind.get(kind, 0) + 1
    print(f"{len(entries)} files in NitroFS; by type: {by_kind}")

    if args.list:
        for path, _s, size in entries:
            print(f"{size:9d}  {path}")
        return

    out = Path(args.output); out.mkdir(parents=True, exist_ok=True)
    lines = [f"# MKDS-PS2 manifest generated from the user ROM sha1={sha1}"]
    for path, start, size in entries:
        dest = out / path
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data[start:start + size])
        kind = KINDS.get(Path(path).suffix.lower(), "other")
        lines.append(f"{kind}\t{size}\t{path}")
    (out / "manifest.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"Extracted to {out}/ (+ manifest.txt). "
          "Copy the assets/ folder to mass:/MKDSPS2/ on the PS2 (OPL), or "
          "leave it next to the ELF for host: on PCSX2.")


if __name__ == "__main__":
    main()
