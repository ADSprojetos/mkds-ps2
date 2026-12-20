# Inventário dos arquivos enviados pelo Rhuan

Conferido em disco em 2026-12-19/20. Nada de asset Nintendo foi copiado
para o entregável; a ROM foi usada só para hash/cabeçalho e teste do
extrator em modo listagem.

| Arquivo | Tamanho | O que é |
|---|---:|---|
| Mario Kart DS (Europe).zip | 19 MB | ROM `.nds` europeia de 32 MB, código `AMCP`, SHA-1 `ce97d9b43f0d3ca0d48b781983e8a16f6393378f` — bate com a tabela do mkds-main (Europe, revisão esperada) |
| mkds-main.zip | 4,8 MB · 3.023 arquivos | Decompilação matching do MKDS: 1.202 `.c` + 1.507 `.h`, config EUR/USA ARM9 (delinks/relocs/symbols), progresso declarado 99,83% do código casado. Sem ROM/assets. Build original usa CodeWarrior DS via wibo — **não** compila direto no EE |
| DS-Kart-Recompiled-1.1.2.tar.gz | 1,7 MB · 114 arquivos | Recompilação estática ARM9+ARM7 → **C** para PC (Windows; Linux/macOS beta). Runtime próprio em `runtime/` (`cpu.c`, `gpu3d.c`, `gpu3d_gl.c`, `sonido.c`, `ventana_sdl.c`, `wifi.c`, `wfc.c`, ImGui). Gera o jogo no PC do usuário a partir da ROM europeia |
| MKDSrust-main.zip | 2,9 MB · 336 arquivos | Recompilação/decompilação em **Rust** para PC (Windows/Linux/Android). 151 `.rs`; `build_tool/` (extração/conversão da ROM), `native_game/` (runtime wgpu/winit, SDL nos handhelds), mods (widescreen Combined, online, couch). 12.736 funções traduzidas segundo o README |
| ps2sdk-master.zip | 3,6 MB | Fonte do PS2SDK (a toolchain já traz binários pré-compilados) |
| gsKit-master.zip | 3,8 MB | Fonte do gsKit (idem, pré-compilado na toolchain) |
| ps2dev-ubuntu-latest.tar.gz (link do Rhuan) | 254 MB | Toolchain ps2dev v2.0.0: GCC EE 15.2.0 (`mips64r5900el-ps2-elf`), GCC IOP, DVP, PS2SDK e gsKit pré-compilados. **Testada nesta máquina: compila** |

## Extrator testado na ROM europeia

`tools/extrator/extrair_assets.py --listar`: **606 arquivos** no NitroFS —
82 modelos `.nsbmd`, 56 texturas `.nsbtx`, 21 animações, 1 `sound_data.sdat`
(3,3 MB), gráficos/paletas/telas 2D. Detalhe importante: **pistas
(KCL/NKM) e boa parte do conteúdo ficam dentro de arquivos `.carc`**
(arquivos comprimidos do jogo), então a próxima fase do extrator precisa
abrir `.carc` antes de converter pista/colisão.

## O que dá pra reaproveitar no PS2 — e o que não dá

**Reaproveitável como referência/lógica:**
- Conhecimento de funções/estruturas do mkds-main (nomes, tipos, física) e
  do MKDSrust (layout Combined de tela única, minimapa overlay).
- A estratégia dos dois recompilados de PC: gerar tudo a partir da ROM do
  usuário, sem distribuir código/assets Nintendo.
- Formatos: NSBMD/NSBTX/KCL/NKM/SDAT são os mesmos a converter.

**Não reaproveitável direto:**
- Runtime de PC: SDL2/OpenGL/wgpu/winit/ImGui, threads de PC, rede/WFC,
  microfone, launcher — nada disso existe no PS2; vira GS/VU1, SPU2,
  libpad, Memory Card.
- Código gerado ARM→C/Rust pensado para CPU de PC com RAM de sobra: no EE
  são 32 MB, MIPS R5900 e VRAM de 4 MB; a lógica precisa ser portada com
  orçamento de memória (ver `ARQUITETURA-E-MEMORIA.md`), não só recompilada.
- Build do mkds-main (CodeWarrior/wibo/ninja matching DS) não gera ELF PS2.

## Atualização fase 1 (2026-12-20)

- `.carc` decodificado: LZ77 tipo 0x10 sobre NARC; **286/286** arquivos
  da ROM abertos, 59 pistas inventariadas (course_model, skybox _V,
  KCL, NKM, MapObj, texturas no `*Tex.carc` irmão).
- Conversor `tools/extrator/converter.py` gera `track.mk2m` +
  `kart.mk2m` + `manifest.txt` da ROM do usuário (padrão
  `cross_course`/Figure-8). Medido: pista 922.160 B/1.509 tri/26
  texturas (810.496 B de VRAM), kart 29.952 B/290 tri.
- Análise dos recompilados de PC em `ANALISE-RECOMPILADOS.md`: nenhum
  dos dois é jogo decompilado em módulos; são tradução ARM sobre
  simulação do DS. Nada de PC desnecessário foi trazido (120 FPS, 4K,
  widescreen, SDL/OpenGL/ImGui, rede) — só o essencial do PS2.
