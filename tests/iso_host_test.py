#!/usr/bin/env python3
# iso_host_test.py - MKDS-PS2: testa tools/empacotar_iso.py relendo
# a ISO com um leitor ISO9660/Joliet independente (nao reusa o
# escritor) e conferindo estrutura, nomes, tamanhos e conteudo
# (sha256) de cada arquivo, nas duas arvores.
#
#   python3 tests/iso_host_test.py
#       assets sinteticos em pasta temporaria (nomes longos,
#       subpastas, diretorio multi-setor, arquivo vazio, excluidos,
#       colisao e nome longo demais devem dar ERRO)
#   python3 tests/iso_host_test.py --assets PASTA --elf ARQUIVO
#       idem com assets reais; a ISO de teste e apagada no fim
#       (contem assets da ROM: nunca entregar).
import hashlib
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

SECTOR = 2048
PROJ = Path(__file__).resolve().parent.parent
EMPACOTADOR = PROJ / 'tools' / 'empacotar_iso.py'
EXCLUIR = {'relatorio.json', 'relatorio.md',
           'cross_course.mk2m', 'ui_manifest.json'}  # fase 15D


def ler_iso(caminho):
    """Devolve (arvore_primaria, arvore_joliet, info).

    Cada arvore: {caminho: (tamanho, sha256)} p/ arquivos e
    {caminho + '/': None} p/ pastas. Caminhos primarios em
    maiusculas sem ';1'; Joliet com o nome original.
    """
    dados = Path(caminho).read_bytes()
    assert len(dados) % SECTOR == 0, 'ISO nao e multiplo de 2048'

    def setor(n):
        return dados[n * SECTOR:(n + 1) * SECTOR]

    def both32(b):
        le, be = struct.unpack('<I', b[:4])[0], struct.unpack('>I', b[4:])[0]
        assert le == be, 'both32 divergente'
        return le

    pvd, svd, term = setor(16), setor(17), setor(18)
    assert pvd[0] == 1 and pvd[1:6] == b'CD001', 'PVD invalido'
    assert svd[0] == 2 and svd[1:6] == b'CD001', 'SVD Joliet ausente'
    assert svd[88:91] == bytes([0x25, 0x2F, 0x40]), 'escape Joliet errado'
    assert term[0] == 255 and term[1:6] == b'CD001', 'terminador ausente'
    total = both32(pvd[80:88])
    assert total * SECTOR == len(dados), \
        f'tamanho no PVD {total} setores != arquivo {len(dados)} B'
    assert both32(svd[80:88]) == total
    info = {'setores': total, 'bytes': len(dados)}

    def ler_path_table(vd, joliet):
        tamanho = both32(vd[132:140])
        l_ext = struct.unpack('<I', vd[140:144])[0]
        m_ext = struct.unpack('>I', vd[148:152])[0]
        bruto_l = dados[l_ext * SECTOR:l_ext * SECTOR + tamanho]
        bruto_m = dados[m_ext * SECTOR:m_ext * SECTOR + tamanho]
        entradas = []
        for bruto, fmt in ((bruto_l, '<'), (bruto_m, '>')):
            pos, lidas = 0, []
            while pos < tamanho:
                ln = bruto[pos]
                extent = struct.unpack(fmt + 'I', bruto[pos + 2:pos + 6])[0]
                pai = struct.unpack(fmt + 'H', bruto[pos + 6:pos + 8])[0]
                nome_b = bruto[pos + 8:pos + 8 + ln]
                nome = '\x00' if nome_b == b'\x00' else (
                    nome_b.decode('utf-16-be') if joliet
                    else nome_b.decode())
                lidas.append((nome, extent, pai))
                pos += 8 + ln + (ln % 2)
            entradas.append(lidas)
        assert entradas[0] == entradas[1], 'path table L != M'
        return entradas[0]

    def ler_arvore(vd, joliet):
        root = vd[156:190]
        arvore = {}
        # (extent, tamanho, prefixo)
        pilha = [(both32(root[2:10]), both32(root[10:18]), '')]
        pastas_vistas = {}
        while pilha:
            extent, tamanho, prefixo = pilha.pop()
            pastas_vistas[prefixo or '/'] = extent
            pos = extent * SECTOR
            fim = pos + tamanho
            while pos < fim:
                ln = dados[pos]
                if ln == 0:  # resto do setor: pula p/ proximo
                    pos += SECTOR - (pos % SECTOR)
                    continue
                assert pos % SECTOR + ln <= SECTOR, \
                    'record cruzando setor'
                rec = dados[pos:pos + ln]
                ext = both32(rec[2:10])
                tam = both32(rec[10:18])
                eh_pasta = bool(rec[25] & 2)
                nome_b = rec[33:33 + rec[32]]
                pos += ln
                if nome_b in (b'\x00', b'\x01'):
                    continue
                nome = nome_b.decode('utf-16-be') if joliet \
                    else nome_b.decode()
                if not joliet and nome.endswith(';1'):
                    nome = nome[:-2]
                caminho = prefixo + '/' + nome if prefixo else nome
                if eh_pasta:
                    arvore[caminho + '/'] = None
                    pilha.append((ext, tam, caminho))
                else:
                    conteudo = dados[ext * SECTOR:ext * SECTOR + tam]
                    assert len(conteudo) == tam, f'{caminho} truncado'
                    arvore[caminho] = (tam,
                                       hashlib.sha256(conteudo).hexdigest())
        # path table tem que listar as mesmas pastas/extents
        pt = ler_path_table(vd, joliet)
        assert len(pt) == len(pastas_vistas), \
            f'path table {len(pt)} pastas != diretorios {len(pastas_vistas)}'
        assert pt[0][2] == 1
        for nome, extent, pai in pt[1:]:
            assert 1 <= pai <= len(pt)
            assert extent in pastas_vistas.values(), \
                f'path table: {nome} extent {extent} sem diretorio'
        return arvore

    return ler_arvore(pvd, False), ler_arvore(svd, True), info


def esperado(assets_dir, elf):
    """{caminho_joliet: (tamanho, sha256)} que a ISO deve conter."""
    esp = {}
    cnf = (b'BOOT2 = cdrom0:\\SLUS_989.99;1\r\n'
           b'VER = 1.00\r\nVMODE = NTSC\r\n')
    esp['SYSTEM.CNF'] = (len(cnf), hashlib.sha256(cnf).hexdigest())
    b = Path(elf).read_bytes()
    esp['SLUS_989.99'] = (len(b), hashlib.sha256(b).hexdigest())
    # fase 14: audsrv.irx ao lado do ELF entra na raiz da ISO
    # (sem ele a ISO abre muda); nos assets ele ja entra via ASSETS/
    irx = Path(elf).parent / 'audsrv.irx'
    if irx.is_file():
        b = irx.read_bytes()
        esp['AUDSRV.IRX'] = (len(b), hashlib.sha256(b).hexdigest())
    for p in sorted(Path(assets_dir).rglob('*')):
        if not p.is_file():
            continue
        if p.name in EXCLUIR or p.name.startswith('preview_'):
            continue
        rel = p.relative_to(assets_dir).as_posix()
        b = p.read_bytes()
        esp['ASSETS/' + rel] = (len(b), hashlib.sha256(b).hexdigest())
    return esp


def conferir(assets_dir, elf, iso):
    primaria, joliet, info = ler_iso(iso)
    esp = esperado(assets_dir, elf)
    obtido_joliet = {k: v for k, v in joliet.items() if v is not None}
    assert obtido_joliet == esp, (
        'Joliet diverge: faltando '
        f'{sorted(set(esp) - set(obtido_joliet))[:5]} sobrando '
        f'{sorted(set(obtido_joliet) - set(esp))[:5]} '
        'conteudo/tamanho '
        f'{[k for k in esp if k in obtido_joliet and esp[k] != obtido_joliet[k]][:5]}')
    esp_primaria = {k.upper(): v for k, v in esp.items()}
    obtido_primaria = {k: v for k, v in primaria.items() if v is not None}
    assert obtido_primaria == esp_primaria, (
        'primaria diverge: faltando '
        f'{sorted(set(esp_primaria) - set(obtido_primaria))[:5]} '
        f'sobrando {sorted(set(obtido_primaria) - set(esp_primaria))[:5]}')
    pastas = [k for k, v in primaria.items() if v is None]
    return info, len(esp), len(pastas)


def rodar_empacotador(assets, elf, iso):
    return subprocess.run(
        [sys.executable, str(EMPACOTADOR), '--assets', str(assets),
         '--elf', str(elf), '--saida', str(iso)],
        capture_output=True, text=True)


def teste_sintetico(tmp):
    assets = tmp / 'assets'
    (assets / 'tracks').mkdir(parents=True)
    (assets / 'missions').mkdir()
    (assets / 'ghosts').mkdir()
    (assets / 'vazia').mkdir()
    (assets / 'ui').mkdir()
    arquivos = {
        'manifest.txt': b'manifesto\n',
        'track.mk2m': bytes(range(256)) * 40,
        'font.mk2f': b'F' * 5000,
        'tracks/t00.mk2m': b'T' * 3000,
        'tracks/t00.mk2r': b'R' * 123,
        'missions/model_king_ice_donketu.mk2m': b'K' * 999,
        'missions/model_MissionGate.mk2m': b'G' * 10,
        'ghosts/staff_ghost_time.bin': b'S' * 64,
        'vazio.mk2m': b'',
        'preview_track.png': b'PNG',
        'relatorio.json': b'{}',
        'relatorio.md': b'# relatorio',
        'cross_course.mk2m': b'C' * 1000,       # fase 15D: fora
        'ui/ui_manifest.json': b'{"ui":1}',     # fase 15D: fora
    }
    # diretorio multi-setor: 120 arquivos numa subpasta
    for i in range(120):
        arquivos[f'tracks/x{i:03d}.mk2m'] = bytes([i % 251]) * (i + 1)
    for rel, conteudo in arquivos.items():
        (assets / rel).write_bytes(conteudo)
    elf = tmp / 'mkds-ps2.elf'
    elf.write_bytes(b'\x7fELF' + b'E' * 700000)
    (tmp / 'audsrv.irx').write_bytes(b'\x7fELF' + b'A' * 19385)
    iso = tmp / 'teste.iso'
    r = rodar_empacotador(assets, elf, iso)
    assert r.returncode == 0, r.stdout + r.stderr
    info, n_arq, n_pastas = conferir(assets, elf, iso)
    print(f'sintetico OK: {info["bytes"]} B, {info["setores"]} setores, '
          f'{n_arq} arquivos, {n_pastas} pastas, sha256 confere nas '
          '2 arvores')
    # excluidos e pasta vazia fora; nome longo dentro
    primaria, joliet, _ = ler_iso(iso)
    assert 'ASSETS/preview_track.png' not in joliet
    assert 'ASSETS/relatorio.json' not in joliet
    assert 'ASSETS/cross_course.mk2m' not in joliet
    assert 'ASSETS/ui/ui_manifest.json' not in joliet
    assert 'ASSETS/vazia/' not in joliet
    assert 'ASSETS/MISSIONS/MODEL_KING_ICE_DONKETU.MK2M' in primaria
    assert 'ASSETS/ghosts/staff_ghost_time.bin' in joliet
    # erros: colisao em maiusculas e nome longo demais
    (assets / 'TRACK.MK2M').write_bytes(b'x')
    r = rodar_empacotador(assets, elf, iso)
    if Path(assets / 'TRACK.MK2M').exists() and \
            len(list(assets.glob('*.[mM][kK]2[mM]'))) > 1:
        assert r.returncode != 0 and 'colisao' in r.stdout, r.stdout
        print('colisao em maiusculas recusada OK')
    (assets / 'TRACK.MK2M').unlink()
    (assets / ('a' * 30 + '.mk2m')).write_bytes(b'x')
    r = rodar_empacotador(assets, elf, iso)
    assert r.returncode != 0 and 'longo demais' in r.stdout, r.stdout
    print('nome longo demais recusado OK')
    # assets inexistentes: erro claro, sem ISO
    r = rodar_empacotador(tmp / 'nada', elf, iso)
    assert r.returncode != 0 and 'gerar_assets' in r.stdout, r.stdout
    print('assets ausentes recusado OK')


def main(argv):
    assets = elf = None
    i = 1
    while i < len(argv):
        if argv[i] == '--assets':
            i += 1
            assets = argv[i]
        elif argv[i] == '--elf':
            i += 1
            elf = argv[i]
        i += 1
    with tempfile.TemporaryDirectory(prefix='mkds-iso-test-') as td:
        tmp = Path(td)
        teste_sintetico(tmp)
        if assets:
            iso = tmp / 'real.iso'
            r = rodar_empacotador(assets, elf or PROJ / 'mkds-ps2.elf',
                                  iso)
            assert r.returncode == 0, r.stdout + r.stderr
            print(r.stdout.strip())
            info, n_arq, n_pastas = conferir(
                assets, elf or PROJ / 'mkds-ps2.elf', iso)
            print(f'assets reais OK: {info["bytes"]} B '
                  f'({info["bytes"] / 1024 / 1024:.1f} MiB), '
                  f'{info["setores"]} setores, {n_arq} arquivos, '
                  f'{n_pastas} pastas, sha256 confere nas 2 arvores; '
                  'ISO de teste apagada com a pasta temporaria')
    print('iso_host_test: TODOS OK')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
