#!/usr/bin/env python3
"""Extrator de assets MKDS-PS2 (roda no PC, com a ROM do proprio usuario).

Uso:
  python3 extrair_assets.py "Mario Kart DS (Europe).nds" --saida assets/
  python3 extrair_assets.py rom.nds --listar        # so inventario, nao extrai

Le o cabecalho NDS + FNT/FAT (filesystem NitroFS), extrai os arquivos e
gera assets/manifest.txt classificando NSBMD/NSBTX/KCL/NKM/SDAT etc.
Nenhum asset Nintendo acompanha o projeto: tudo sai da ROM do usuario,
igual aos recomps de Mario 64 / Mario Kart 64 no PS2. A conversao para
formatos do GS/SPU2 (textura -> PSMT8/CT32, modelo -> lista de triangulos
VU1, SDAT -> amostras SPU2) e a fase seguinte; ver docs/ROADMAP.md.
"""
import argparse, hashlib, struct, sys
from pathlib import Path

EXPECTED = {  # SHA-1 conhecidos (tabela do mkds-main)
    "ce97d9b43f0d3ca0d48b781983e8a16f6393378f": "Europe AMCP",
    "691e00d9a5dd80b04f80cc7559503e8b06848785": "USA AMCE",
}
KINDS = {".nsbmd": "modelo3d", ".nsbtx": "textura", ".kcl": "colisao",
         ".nkm": "pista", ".sdat": "audio", ".narc": "arquivo",
         ".nsbca": "animacao", ".nsbtp": "anim_textura", ".nscr": "tela2d",
         ".ncgr": "grafico2d", ".nclr": "paleta", ".ncer": "celulas2d"}


def parse_fnt(data, fnt_off):
    """Retorna {file_id: caminho} percorrendo a tabela de nomes NitroFS."""
    dirs = {}   # dir_id -> (offset_subtabela, primeiro_file_id)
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
    ap.add_argument("--saida", default="assets")
    ap.add_argument("--listar", action="store_true")
    args = ap.parse_args()

    data = Path(args.rom).read_bytes()
    if len(data) < 0x200 or data[12:16] not in (b"AMCP", b"AMCE"):
        sys.exit("Nao parece uma ROM de Mario Kart DS (game code AMCP/AMCE).")
    sha1 = hashlib.sha1(data).hexdigest()
    print(f"ROM: {data[0:12].rstrip(bytes(1))!r} codigo={data[12:16].decode()} "
          f"sha1={sha1} ({EXPECTED.get(sha1, 'desconhecido - confira o dump')})")

    fnt_off, fnt_size, fat_off, fat_size = struct.unpack_from("<IIII", data, 0x40)
    names = parse_fnt(data, fnt_off)
    entries = []
    for fid in sorted(names):
        start, end = struct.unpack_from("<II", data, fat_off + fid * 8)
        entries.append((names[fid], start, end - start))

    by_kind = {}
    for path, _s, size in entries:
        kind = KINDS.get(Path(path).suffix.lower(), "outro")
        by_kind[kind] = by_kind.get(kind, 0) + 1
    print(f"{len(entries)} arquivos no NitroFS; por tipo: {by_kind}")

    if args.listar:
        for path, _s, size in entries:
            print(f"{size:9d}  {path}")
        return

    out = Path(args.saida); out.mkdir(parents=True, exist_ok=True)
    lines = [f"# manifest MKDS-PS2 gerado da ROM do usuario sha1={sha1}"]
    for path, start, size in entries:
        dest = out / path
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data[start:start + size])
        kind = KINDS.get(Path(path).suffix.lower(), "outro")
        lines.append(f"{kind}\t{size}\t{path}")
    (out / "manifest.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"Extraido para {out}/ (+ manifest.txt). "
          "Copie a pasta assets/ para mass:/MKDSPS2/ no PS2 (OPL) ou "
          "deixe ao lado do ELF para host: no PCSX2.")


if __name__ == "__main__":
    main()
