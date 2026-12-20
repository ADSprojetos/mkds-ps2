# Arquitetura e mapa de memória — MKDS-PS2 (fase 1)

## Fluxo (modelo dos recomps de PS2)

```
ROM do usuário (.nds, no PC)
   └─ tools/extrator/converter.py
        .carc (LZ77+NARC) → NSBMD/NSBTX → track.mk2m/kart.mk2m/manifest.txt
        (KCL/NKM parseados e medidos; colisão/waypoints são a fase 2)
             └─ assets/ copiada p/ mass:/MKDSPS2/ (OPL) ou host: (PCSX2)
                  └─ mkds-ps2.ELF (EE/MIPS R5900, PS2SDK+gsKit, 265 KB)
                       ├─ Renderer 3D 4:3 CRT (GS 640×448i, 60 FPS)
                       ├─ HUD/minimapa Figure-8 (área segura de overscan)
                       ├─ Gameplay nativo 60 Hz fx32 (fase 2, interfaces prontas)
                       ├─ Áudio SPU2 via audsrv/libsd (fase 3)
                       ├─ DualShock 2 via libpad (IOP PADMAN)
                       └─ Save Memory Card mc0:/mc1: (libmc)
```

Sem emulador de DS, sem rede e sem nada de PC desnecessário (120 FPS,
4K, widescreen, SDL/OpenGL/ImGui): Wi-Fi/WFC/Download Play e o ARM7
wireless ficam fora por design (economia de RAM, escopo 100% offline).

## Vídeo: TV de tubo 4:3

- Saída **NTSC interlaced 640×448i** (`GS_MODE_NTSC` +
  `GS_INTERLACED` + `GS_FIELD`, aspecto 4:3), double buffer CT32,
  Z-buffer 16-bit, alpha blending nativo, **dithering desligado**.
- HUD/minimapa só dentro da **área segura de CRT** (overscan ~5%):
  x 32–608, y 22–426. Nada encosta na borda (o teste da base no PCSX2
  mostrou texto cortado/sobreposto; corrigido na fase 1, inclusive o
  espaçamento da fonte FontM: `Spacing=0.58`).
- Plano B: **512×448i** (`-DMKDS_SCREEN_W=512`) libera ~573 KB de
  VRAM para texturas, ao custo de resolução horizontal. Decisão por
  pista, só se a medição pedir.

## Qualidade dentro dos limites (PS2 > DS, sem exagero)

Onde a folga do GS é usada: **bilinear** em toda textura 3D (DS usa
nearest), **alpha blending nativo** sem dithering, **geometria
completa** (1.509 tri da Figure-8, sem corte/LOD), textura **CT32 sem
perda de paleta** quando >256 cores (PSMT8/PSMT4 exatas quando ≤256),
perspectiva correta via STQ. Onde a memória limita: VRAM de textura
(1,27 MB livres) e a fila DMA do gsKit (144 B/tri; fila de 2 MB ≈
14 mil tri/frame). 60 FPS acima de efeito visual; mipmaps/AA só se a
medição no hardware pedir e couber.

## Tela única 4:3 (fusão das duas telas)

| Contexto | Layout |
|---|---|
| Corrida | 3D tela cheia; Item Box topo esq.; LAP topo dir.; TIME à direita acima do minimapa vertical inf. dir. (SELECT: normal/zoom/oculto); posição grande inf. esq. — referência Figure-8 do Rhuan |
| Menus | Preview 3D personagem/kart na parte superior/lateral + grade de seleção inferior, 100% DualShock 2 (fase 4) |
| Emblema | Editor 32×32 com cursor D-Pad/analógico esquerdo (fase 4) |

## Números medidos na fase 1 (Figure-8 + Mario)

- `track.mk2m` 922.160 B: 3 modelos, 26 materiais/texturas, 4.527
  vértices soup, 1.509 triângulos. KCL 119.882 B (902 tri de colisão),
  NKM 9.040 B (17 seções; KTPS/CPOI/EPOI/IPOI/OBJI parseados).
- `kart.mk2m` 29.952 B: 290 triângulos, 5 texturas.
- Texturas na VRAM: pista 810.496 B + kart 8.320 B (+512 B branca).
- Host test (câmera atrás do kart): 538–634 tri visíveis conforme a
  direção, DMA 78–92 KB/frame, nenhum vértice fora da tela+margem.
- ELF: text 238.892 B, data 6.436 B, bss 458.624 B (cache/buffer do
  renderer), stripped 265.140 B. Compilação 0 warnings.
- Boot: base confirmada pelo Rhuan no PCSX2 (2026-12-19); fase 1
  aguarda teste dele (sem PCSX2 nesta máquina).

## Mapa de memória (orçamento de projeto)

Diagrama visual: `memoria.svg` nesta pasta.

### RAM principal EE — 32 MB
| Região | Tamanho | Uso |
|---|---:|---|
| Kernel + ELF + heap | ~2 MB | código (239 KB), bss do renderer (459 KB) |
| Filas DMA gsKit (2×2 MB + persistente) | ~4,5 MB | teto ~14 mil tri/frame |
| Buffers de assets (pista 1 MB + kart 256 KB) | 1,25 MB | MK2M crus vivos p/ DMA de textura |
| Lógica do jogo (fase 2) | ~2 MB | estado, física fx32 60 Hz, IA 7 bots |
| Pista atual (modelo+KCL+NKM) | ~2 MB | medido: 922 KB + 120 KB + 9 KB |
| Karts/personagens/itens (8) | ~1 MB | medido: ~30 KB por kart+personagem |
| Texturas em RAM (staging) | ~2 MB | espelho do que está na VRAM |
| Áudio (staging p/ SPU2, fase 3) | ~2 MB | sequência + amostras da corrida |
| HUD/menus/fontes/save/ghost | ~1,5 MB | sprites 2D unificados |
| Folga/fragmentação | ≥4 MB | margem obrigatória |

### VRAM do GS — 4 MB (conta exata)
| Região | Bytes |
|---|---:|
| Framebuffer 640×448 CT32 ×2 | 2.293.760 |
| Z-buffer 640×448 Z16 | 573.440 |
| **Sobra p/ texturas+CLUT+fonte** | **1.327.104** |
| Texturas Figure-8 + kart (medido) | 818.816 |
| Folga restante | ~508 KB |

512×448i liberaria +573.440 B (sobra de 1.900.544 B) se precisar.

### RAM da SPU2 — 2 MB (via IOP, audsrv/libsd, fase 3)
| Região | Tamanho | Uso |
|---|---:|---|
| Amostras de instrumentos (SDAT) | ~1.200 KB | banco da música atual |
| Efeitos (motor, drift, itens, vozes) | ~500 KB | SFX residentes |
| Buffers de streaming/reverb | ~300 KB | dupla bufferização + reverb SPU2 |

## Decisões técnicas

- **C/PS2SDK, não Rust no EE**: toolchain ps2dev v2.0.0 já traz GCC
  EE/IOP + PS2SDK + gsKit e o ELF abre direto no OPL/PCSX2.
- **Transform no EE, sem VU1 por enquanto**: cena típica MKDS ≤2.048
  polígonos (teto do hardware DS); transform de ~6 mil vértices ≈5%
  do frame do EE. VU1 só se a medição estourar.
- **Física em fx32** (ponto fixo 20.12, como o original), não float:
  drift/mini-turbo foram calibrados em fx32 e o float do EE é single
  sem denormais.
- **Recompilação**: os projetos de PC traduzem ARM instrução a
  instrução sobre simulação do DS (pilha de 256 MB, PC de 4 núcleos);
  literal no EE é risco alto sem spike de medição. Caminho adotado:
  lógica nativa atrás de `runtime_iface.h`, decompilação como
  especificação, assets sempre da ROM do usuário. Análise completa:
  `ANALISE-RECOMPILADOS.md`.
- **Módulos IOP da ROM** (`rom0:SIO2MAN/PADMAN/MCMAN/MCSERV`):
  funciona em PS2 real/OPL sem embutir IRX; embutir
  freepad/freesio2/mcman/mcserv é a fase de empacotamento.
- **Assets externos** (`mass:/host:/mc0:`), nunca embutidos: mesmo
  modelo dos recomps de Mario 64/Mario Kart 64 no PS2.
