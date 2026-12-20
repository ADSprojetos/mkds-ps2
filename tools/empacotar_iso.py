#!/usr/bin/env python3
# empacotar_iso.py - MKDS-PS2: gera ISO nativa de PS2 (uso pessoal).
#
#   python empacotar_iso.py [--assets PASTA] [--elf ARQUIVO]
#                           [--saida ARQUIVO.iso] [projeto] [saida.iso]
#
# Sem argumentos: usa assets/ e mkds-ps2.elf da raiz do projeto
# (pasta acima de tools/) e grava mkds-ps2.iso nela. --assets aceita
# a pasta assets gerada por gerar_assets (a que tem manifest.txt) OU
# a pasta do projeto que contem assets/ dentro.
#
# Monta ISO9660 nivel 2 + Joliet (escritor proprio, sem mkisofs):
#   SYSTEM.CNF        BOOT2 = cdrom0:\SLUS_989.99;1
#   SLUS_989.99       o ELF do jogo (mkds-ps2.elf)
#   AUDSRV.IRX        driver de audio (rota 1 do audio.c, a provada
#                     no PCSX2 do Rhuan; fase 14: a ISO da fase 13
#                     nao levava o arquivo e o jogo abria mudo)
#   ASSETS/...        TODOS os assets gerados da ROM do usuario, com
#                     subpastas (tracks/ karts/ drivers/ audio/ ui/
#                     missions/ ghosts/ award/), recursivo.
#
# Por que nivel 2 + Joliet (fase 13; a fase 3 era 8.3 plano, so 5
# arquivos): os assets atuais nao cabem em 8.3 -- extensoes de 4
# letras (.mk2m/.mk2r/.mk2a/.mk2u/.mk2o/.mk2c/.mk2f) e bases longas
# (missions/model_king_ice_donketu.mk2m, ghosts/staff_ghost_time.bin,
# award/award_cam.mk2c). O runtime (src/assets.c) tenta o nome como
# esta e depois em MAIUSCULAS, entao a arvore primaria ISO9660 grava
# o nome inteiro em maiusculas (nivel 2: ate 31 caracteres, charset
# A-Z 0-9 _ .), que e exatamente a 2a tentativa do runtime.
# A arvore Joliet (supplementary volume descriptor, UCS-2) grava os
# nomes originais p/ Windows/PCSX2 enxergarem igual a pasta assets/;
# o PS2/OPL le a arvore primaria e ignora a Joliet.
#
# Ficam de fora so os arquivos de conferencia no PC que o runtime
# nunca le: preview_*.png, relatorio.json, relatorio.md e (fase
# 15D) cross_course.mk2m + ui/ui_manifest.json. Extents gravados
# na ordem de leitura do jogo (boot e corrida contiguos), nao na
# ordem alfabetica das pastas -- ver prioridade() em layout().
#
# A ISO abre no PCSX2 como disco e no OPL como jogo. Os assets dentro
# dela sao os que ELE gerou da ROM dele: nao distribua a ISO.
import struct
import sys
from pathlib import Path

SECTOR = 2048
VOLUME_ID = 'MKDS_PS2'
# Fase 15D: alem dos relatorios, fora o que o runtime nunca le:
# cross_course.mk2m (duplicata byte a byte de track.mk2m/t00,
# 951 KB) e ui/ui_manifest.json (431 KB, so conferencia no PC).
# Conferido por grep em src/include: nenhum dos dois e' aberto.
EXCLUIR = {'relatorio.json', 'relatorio.md',
           'cross_course.mk2m', 'ui_manifest.json'}
EXCLUIR_PREFIXO = ('preview_',)
# ISO9660 nivel 2: identificador <= 31 caracteres (contando o ';1').
MAX_NOME_ISO = 31
CHARSET_ISO = set('ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.')
DATE7 = bytes([126, 12, 20, 0, 0, 0, 0])  # 2026-12-20 GMT
STAMP17 = b'2026122000000000\x00'


def both16(v):
    return struct.pack('<H', v) + struct.pack('>H', v)


def both32(v):
    return struct.pack('<I', v) + struct.pack('>I', v)


def nome_iso(nome):
    """Nome na arvore primaria: maiusculas, validado p/ nivel 2."""
    up = nome.upper()
    if len(up) + 2 > MAX_NOME_ISO:  # + ';1'
        raise ValueError(
            f'nome longo demais p/ ISO9660 nivel 2 '
            f'(>{MAX_NOME_ISO - 2} caracteres): {nome}')
    if any(c not in CHARSET_ISO for c in up) or up.count('.') > 1:
        raise ValueError(
            f'nome fora do charset ISO9660 (A-Z 0-9 _ .): {nome}')
    return up


class No:
    """Arquivo ou pasta da arvore que vai p/ a ISO."""

    __slots__ = ('nome', 'caminho', 'dados', 'filhos', 'tamanho',
                 'extent', 'dir_extent_iso', 'dir_extent_joliet',
                 'tam_iso', 'tam_joliet')

    def __init__(self, nome, caminho=None, dados=None, pasta=False):
        self.nome = nome            # nome original (arvore Joliet)
        self.caminho = caminho      # Path no PC (arquivo em disco)
        self.dados = dados          # bytes (arquivo em memoria)
        self.filhos = [] if pasta else None
        if caminho is not None:
            self.tamanho = caminho.stat().st_size
        elif dados is not None:
            self.tamanho = len(dados)
        else:
            self.tamanho = 0
        self.extent = 0
        self.dir_extent_iso = 0
        self.dir_extent_joliet = 0
        self.tam_iso = SECTOR
        self.tam_joliet = SECTOR

    @property
    def eh_pasta(self):
        return self.filhos is not None

    def dir_extent(self, joliet):
        return self.dir_extent_joliet if joliet else self.dir_extent_iso

    def dir_tamanho(self, joliet):
        return self.tam_joliet if joliet else self.tam_iso


def montar_arvore_assets(assets_dir):
    """No ASSETS com todos os arquivos, recursivo, ordem estavel."""
    raiz = No('ASSETS', pasta=True)

    def encher(no, pasta):
        for p in sorted(pasta.iterdir(),
                        key=lambda q: (not q.is_dir(), q.name.lower())):
            if p.is_dir():
                filho = No(p.name, pasta=True)
                encher(filho, p)
                if filho.filhos:    # pasta vazia nao entra
                    no.filhos.append(filho)
            elif p.is_file():
                if p.name in EXCLUIR or \
                        p.name.startswith(EXCLUIR_PREFIXO):
                    continue
                no.filhos.append(No(p.name, caminho=p))

    encher(raiz, assets_dir)
    return raiz


def validar(no, prefixo=''):
    """Nomes nivel 2 + colisao apos maiusculas, em cada pasta."""
    vistos = {}
    for filho in no.filhos or []:
        up = nome_iso(filho.nome)
        if up in vistos:
            raise ValueError(
                f'colisao de nome em maiusculas em {prefixo or "/"}: '
                f'{vistos[up]} x {filho.nome}')
        vistos[up] = filho.nome
        if filho.eh_pasta:
            validar(filho, prefixo + '/' + filho.nome)


def pastas_em_ordem(raiz):
    """Pastas em ordem de path table (pai antes dos filhos)."""
    ordem = [raiz]
    i = 0
    while i < len(ordem):
        for filho in ordem[i].filhos or []:
            if filho.eh_pasta:
                ordem.append(filho)
        i += 1
    return ordem


def dir_record(nome_b, extent, size, eh_pasta):
    ln = 33 + len(nome_b) + (0 if len(nome_b) % 2 else 1)
    rec = bytearray(ln)
    rec[0] = ln
    rec[2:10] = both32(extent)
    rec[10:18] = both32(size)
    rec[18:25] = DATE7
    rec[25] = 2 if eh_pasta else 0
    rec[28:32] = both16(1)
    rec[32] = len(nome_b)
    rec[33:33 + len(nome_b)] = nome_b
    return bytes(rec)


def registros_diretorio(no, pai, joliet):
    def nome_de(filho):
        if joliet:
            return filho.nome.encode('utf-16-be')
        up = nome_iso(filho.nome)
        return (up if filho.eh_pasta else up + ';1').encode()

    recs = [dir_record(b'\x00', no.dir_extent(joliet),
                       no.dir_tamanho(joliet), True),
            dir_record(b'\x01', pai.dir_extent(joliet),
                       pai.dir_tamanho(joliet), True)]
    for filho in sorted(no.filhos or [], key=lambda f: nome_iso(f.nome)):
        if filho.eh_pasta:
            recs.append(dir_record(nome_de(filho),
                                   filho.dir_extent(joliet),
                                   filho.dir_tamanho(joliet), True))
        else:
            recs.append(dir_record(nome_de(filho), filho.extent,
                                   filho.tamanho, False))
    return recs


def empacotar_records(recs):
    """Junta records sem cruzar setor; multiplo de setor no fim."""
    out = bytearray()
    for rec in recs:
        if len(out) % SECTOR + len(rec) > SECTOR:
            out += b'\0' * (SECTOR - len(out) % SECTOR)
        out += rec
    out += b'\0' * (SECTOR - len(out) % SECTOR)
    return bytes(out)


def path_table(ordem, pais, joliet, big_endian):
    indice = {no: i + 1 for i, no in enumerate(ordem)}
    out = bytearray()
    for i, no in enumerate(ordem):
        if i == 0:
            nb = b'\x00'
        elif joliet:
            nb = no.nome.encode('utf-16-be')
        else:
            nb = nome_iso(no.nome).encode()
        out.append(len(nb))
        out.append(0)
        out += struct.pack('>I' if big_endian else '<I',
                           no.dir_extent(joliet))
        out += struct.pack('>H' if big_endian else '<H',
                           indice[pais[no]])
        out += nb
        if len(nb) % 2:
            out.append(0)
    return bytes(out)


def volume_descriptor(tipo, total_sectors, pt_size, pt_l, pt_m,
                      raiz, joliet):
    vd = bytearray(SECTOR)
    vd[0] = tipo
    vd[1:6] = b'CD001'
    vd[6] = 1
    if joliet:
        vd[8:8 + 16] = 'MKDS-PS2'.encode('utf-16-be')
        vd[40:40 + 16] = VOLUME_ID.encode('utf-16-be')
        vd[88:91] = bytes([0x25, 0x2F, 0x40])  # %/@ = UCS-2 nivel 1
    else:
        vd[8:16] = b'MKDS-PS2'
        vd[40:40 + len(VOLUME_ID)] = VOLUME_ID.encode()
    vd[80:88] = both32(total_sectors)
    vd[120:124] = both16(1)       # volume set size
    vd[124:128] = both16(1)       # volume sequence number
    vd[128:132] = both16(SECTOR)  # logical block size
    vd[132:140] = both32(pt_size)
    struct.pack_into('<I', vd, 140, pt_l)
    struct.pack_into('>I', vd, 148, pt_m)
    vd[156:190] = dir_record(b'\x00', raiz.dir_extent(joliet),
                             raiz.dir_tamanho(joliet), True)
    for off, txt in ((190, VOLUME_ID), (318, 'MKDS-PS2'),
                     (446, 'MKDS-PS2'), (574, 'MKDS-PS2')):
        b = txt.encode('utf-16-be') if joliet else txt.encode()
        vd[off:off + len(b)] = b
    for off in (813, 830, 847, 864):  # criacao/modif./expira/vale
        vd[off:off + 17] = STAMP17
    vd[881] = 1  # file structure version
    return bytes(vd)


def layout(raiz):
    """Atribui extents; devolve tudo que escrever_iso precisa."""
    ordem = pastas_em_ordem(raiz)
    pais = {raiz: raiz}
    for no in ordem:
        for filho in no.filhos or []:
            if filho.eh_pasta:
                pais[filho] = no
    # Tamanhos de diretorio dependem so dos nomes (comprimento do
    # record nao muda com o tamanho/extent gravado nele).
    for no in ordem:
        no.tam_iso = len(empacotar_records(
            registros_diretorio(no, pais[no], False)))
        no.tam_joliet = len(empacotar_records(
            registros_diretorio(no, pais[no], True)))
    pts = {(j, be): path_table(ordem, pais, j, be)
           for j in (False, True) for be in (False, True)}

    def setores(nbytes):
        return max(1, (nbytes + SECTOR - 1) // SECTOR)

    prox = 16 + 3  # sistema + PVD + SVD Joliet + terminador
    pt_extents = {}
    for chave in ((False, False), (False, True),
                  (True, False), (True, True)):
        pt_extents[chave] = prox
        prox += setores(len(pts[chave]))
    for no in ordem:
        no.dir_extent_iso = prox
        prox += no.tam_iso // SECTOR
    for no in ordem:
        no.dir_extent_joliet = prox
        prox += no.tam_joliet // SECTOR
    arquivos = []

    def coletar(no, prefixo=''):
        for filho in no.filhos or []:
            caminho = prefixo + '/' + filho.nome if prefixo \
                else filho.nome
            if filho.eh_pasta:
                coletar(filho, caminho)
            else:
                arquivos.append((caminho, filho))

    coletar(raiz)
    # Fase 15D (leitura pesada no PS2 real/OPL): extents na ordem
    # em que o jogo le, nao na ordem alfabetica de pastas. Antes
    # audio/ (43 MB) vinha primeiro e font/menu/manifest ficavam
    # a 85-90 MiB do inicio: boot e cada corrida saltavam a ISO
    # inteira (seek medido boot+corrida t04: ~527 MiB de saltos).
    # Agora: boot (ELF/audsrv/fonte/menu/manifest) no inicio e a
    # sequencia da corrida (tracks->karts->drivers->countdown->
    # audio->vozes->hud) em blocos contiguos. Registros de
    # diretorio continuam ordenados (registros_diretorio); so o
    # endereco fisico (extent) muda.
    # Audio de cada pista logo depois dela (manifest track.NNN.
    # audio=audio/aNNN.mk2a): a corrida le pista -> karts ->
    # piloto -> countdown -> audio; com o audio colado na pista,
    # o salto final e' de ~1 MB em vez de atravessar os 43 MB da
    # pasta audio/ inteira.
    audio_da_pista = {}
    for caminho, no in arquivos:
        if caminho == 'ASSETS/manifest.txt' and no.caminho:
            try:
                texto = no.caminho.read_text(errors='ignore')
            except OSError:
                texto = ''
            for linha in texto.splitlines():
                if '.audio=audio/' in linha and \
                        linha.startswith('track.'):
                    try:
                        idx = int(linha.split('.')[1])
                    except (ValueError, IndexError):
                        continue
                    arq = linha.split('audio/', 1)[1].strip()
                    if arq not in audio_da_pista:
                        # manifest: t=0..31 b=32..37 m=45..48;
                        # mesma escala de ordem das pistas abaixo
                        if idx < 32:
                            ordem_audio = idx
                        elif idx < 38:
                            ordem_audio = 100 + idx - 32
                        elif idx >= 45:
                            ordem_audio = 200 + idx - 45
                        else:
                            ordem_audio = 300 + idx
                        audio_da_pista[arq] = ordem_audio

    def prioridade(caminho):
        nome = caminho.rsplit('/', 1)[-1]
        if caminho == 'SYSTEM.CNF':
            return (0, 0, 0, caminho)
        if caminho == 'SLUS_989.99':
            return (1, 0, 0, caminho)
        if caminho == 'AUDSRV.IRX':
            return (2, 0, 0, caminho)
        if caminho == 'ASSETS/font.mk2f':
            return (10, 0, 0, caminho)
        if caminho == 'ASSETS/manifest.txt':
            return (11, 0, 0, caminho)
        if caminho in ('ASSETS/ui/menu.mk2u',
                       'ASSETS/ui/title.mk2u'):
            return (12, 0, 0, caminho)
        if caminho.startswith('ASSETS/ui/') and \
                caminho != 'ASSETS/ui/hud.mk2u':
            return (13, 0, 0, caminho)
        if caminho == 'ASSETS/credits.txt':
            return (15, 0, 0, caminho)
        if caminho.startswith('ASSETS/tracks/'):
            # corrida (t) antes de batalha (b), chefe (m), award
            # (c); mk2m antes do mk2r da mesma pista
            base = {'t': 0, 'b': 100, 'm': 200, 'c': 300}.get(
                nome[:1], 400)
            try:
                num = int(nome[1:3])
            except ValueError:
                num = 99
            tipo = 0 if nome.endswith('.mk2m') else 1
            return (20, base + num, tipo, caminho)
        if caminho.startswith('ASSETS/audio/') and \
                nome in audio_da_pista:
            return (20, audio_da_pista[nome], 2, caminho)
        if caminho.startswith('ASSETS/karts/'):
            return (21, 0, 0, caminho)
        if caminho.startswith('ASSETS/drivers/'):
            return (22, 0, 0, caminho)
        if caminho == 'ASSETS/countdown.mk2m':
            return (23, 0, 0, caminho)
        if caminho.startswith('ASSETS/audio/voice'):
            return (24, 0, 0, caminho)
        if caminho == 'ASSETS/ui/hud.mk2u':
            return (25, 0, 0, caminho)  # 1o uso: largada
        if caminho.startswith('ASSETS/audio/'):
            return (26, 0, 0, caminho)  # sem pista no manifest
        if caminho.startswith('ASSETS/missions/'):
            return (30, 0, 0, caminho)
        if caminho.startswith('ASSETS/award/'):
            return (31, 0, 0, caminho)
        if caminho.startswith('ASSETS/ghosts/'):
            return (32, 0, 0, caminho)
        return (40, 0, 0, caminho)  # fallbacks track/kart/race/audio

    arquivos = [no for _, no in sorted(
        arquivos, key=lambda par: prioridade(par[0]))]
    for arq in arquivos:
        if arq.tamanho >= 4 * 1024 ** 3:
            raise ValueError(f'arquivo >= 4 GiB nao cabe: {arq.nome}')
        arq.extent = prox
        prox += setores(arq.tamanho)
    total = prox + 16  # folga final (post-gap) p/ leitura em disco
    return total, ordem, pais, pt_extents, arquivos


def escrever_iso(raiz, saida):
    total, ordem, pais, pt_extents, arquivos = layout(raiz)
    pts = {(j, be): path_table(ordem, pais, j, be)
           for j in (False, True) for be in (False, True)}
    with open(saida, 'wb') as f:
        def gravar(indice, dados):
            f.seek(indice * SECTOR)
            f.write(dados)
            resto = (-len(dados)) % SECTOR
            if resto:
                f.write(b'\0' * resto)

        f.truncate(total * SECTOR)
        gravar(16, volume_descriptor(
            1, total, len(pts[(False, False)]),
            pt_extents[(False, False)], pt_extents[(False, True)],
            raiz, False))
        gravar(17, volume_descriptor(
            2, total, len(pts[(True, False)]),
            pt_extents[(True, False)], pt_extents[(True, True)],
            raiz, True))
        term = bytearray(SECTOR)
        term[0] = 255
        term[1:6] = b'CD001'
        term[6] = 1
        gravar(18, bytes(term))
        for chave, dados in pts.items():
            gravar(pt_extents[chave], dados)
        for joliet in (False, True):
            for no in ordem:
                gravar(no.dir_extent(joliet),
                       empacotar_records(
                           registros_diretorio(no, pais[no], joliet)))
        for arq in arquivos:  # streaming: nao carrega tudo na RAM
            f.seek(arq.extent * SECTOR)
            if arq.dados is not None:
                f.write(arq.dados)
            else:
                with open(arq.caminho, 'rb') as src:
                    while True:
                        bloco = src.read(1024 * 1024)
                        if not bloco:
                            break
                        f.write(bloco)
    return total, len(arquivos), sum(a.tamanho for a in arquivos)


def resolver_assets(pasta):
    """Aceita a pasta assets (tem manifest.txt) ou a do projeto."""
    pasta = Path(pasta)
    if (pasta / 'manifest.txt').is_file():
        return pasta
    if (pasta / 'assets' / 'manifest.txt').is_file():
        return pasta / 'assets'
    return None


def main(argv):
    proj = Path(__file__).resolve().parent.parent
    assets_arg = elf_arg = saida_arg = None
    posicionais = []
    i = 1
    while i < len(argv):
        a = argv[i]
        if a in ('--assets', '--elf', '--saida') and i + 1 < len(argv):
            i += 1
            if a == '--assets':
                assets_arg = argv[i]
            elif a == '--elf':
                elf_arg = argv[i]
            else:
                saida_arg = argv[i]
        elif a in ('-h', '--help'):
            print('uso: empacotar_iso.py [--assets PASTA] '
                  '[--elf ARQUIVO] [--saida ARQUIVO.iso] '
                  '[projeto] [saida.iso]')
            return 0
        else:
            posicionais.append(a)
        i += 1
    if posicionais:  # compatibilidade fase 3: [projeto] [saida.iso]
        proj = Path(posicionais[0])
        if len(posicionais) > 1 and not saida_arg:
            saida_arg = posicionais[1]

    assets_dir = resolver_assets(assets_arg if assets_arg else proj)
    if assets_dir is None:
        print(f'ERRO: nao achei os assets em {assets_arg or proj}')
        print('Rode gerar_assets com a sua ROM antes (gera a pasta '
              'assets com manifest.txt), ou aponte --assets p/ ela.')
        return 1
    elf = Path(elf_arg) if elf_arg else proj / 'mkds-ps2.elf'
    if not elf.is_file():
        for cand in (assets_dir.parent / 'mkds-ps2.elf',
                     Path.cwd() / 'mkds-ps2.elf'):
            if cand.is_file():
                elf = cand
                break
    if not elf.is_file():
        print(f'ERRO: {elf} nao existe (use o pacote pronto, com o '
              'mkds-ps2.elf ao lado)')
        return 1
    saida = Path(saida_arg) if saida_arg else proj / 'mkds-ps2.iso'

    # audsrv.irx na raiz da ISO (fase 14): sem ele a rota 1 do
    # audio (arquivo, a provada) nao existe no disco e sobra so o
    # IRX embutido, que ja travou no PCSX2 do Rhuan. Procura ao
    # lado do ELF, dentro dos assets e ao lado dos assets.
    audsrv = None
    for cand in (elf.parent / 'audsrv.irx',
                 assets_dir / 'audsrv.irx',
                 assets_dir.parent / 'audsrv.irx'):
        if cand.is_file():
            audsrv = cand
            break
    if audsrv is None:
        print('AVISO: audsrv.irx nao achado ao lado do ELF nem nos '
              'assets: a ISO vai abrir SEM SOM. Extraia o zip '
              'inteiro (o audsrv.irx fica ao lado do mkds-ps2.elf) '
              'e gere a ISO de novo.')
    else:
        print(f'audsrv.irx incluido na ISO: {audsrv} '
              f'({audsrv.stat().st_size} B)')

    raiz = No('', pasta=True)
    raiz.filhos = [
        No('SYSTEM.CNF', dados=(b'BOOT2 = cdrom0:\\SLUS_989.99;1\r\n'
                                b'VER = 1.00\r\nVMODE = NTSC\r\n')),
        No('SLUS_989.99', caminho=elf),
        montar_arvore_assets(assets_dir),
    ]
    if audsrv is not None:
        raiz.filhos.insert(2, No('AUDSRV.IRX', caminho=audsrv))
    try:
        validar(raiz)
        total, n_arquivos, bytes_arquivos = escrever_iso(raiz, saida)
    except (ValueError, OSError) as e:
        print(f'ERRO: {e}')
        return 1
    tamanho = saida.stat().st_size
    print(f'{saida} {tamanho} B ({tamanho / 1024 / 1024:.1f} MiB), '
          f'{total} setores, {n_arquivos} arquivos '
          f'({bytes_arquivos} B de dados)')
    print('Abre no PCSX2 como disco e no OPL como jogo. Uso pessoal:')
    print('a ISO contem assets gerados da sua ROM, nao distribua.')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
