# Análise dos recompilados de PC e plano ARM9→EE (fase 1)

> Documento de trabalho da fase 1 (2026-12-19/20). Resumo executivo no
> README e em `ARQUITETURA-E-MEMORIA.md`; aqui fica a análise completa
> com os números que sustentam as decisões.

Análise feita sobre os arquivos reais em `~/workspace/user/files/`
(extraídos em `/tmp/mkds-fase1-runtime/ref/`, só leitura/análise) e o
projeto em `~/workspace/mkds-ps2/project/`. Protótipo integrado ao projeto como `src/mesh.c` + `include/mesh.h`,
interfaces em `include/runtime_iface.h`, loader MK2M em `src/scene.c`.

## 1. Como os recompilados de PC funcionam de verdade

Ponto central, sem rodeio: **nenhum dos dois é "o jogo decompilado em
módulos"**. Os dois são tradução estática instrução-a-instrução do
código ARM para uma linguagem de alto nível, rodando sobre uma
**simulação do hardware do DS** (memória, registradores, interrupções).
Física, KCL, IA e o loop de 60 Hz não existem como módulos separáveis
neles: são o código original do jogo executando dentro da simulação.

### 1.1 DS-Kart-Recompiled 1.1.2 (ARM9+ARM7 → C)

- `tools/recomp.py` (1.266 linhas): tradutor ARM/Thumb→C. Descobre
  funções a partir dos entry points seguindo BL/BLX; branch para outra
  função vira chamada de cauda; salto calculado (switch, ponteiro de
  função) resolve em runtime via tabela global de funções
  (`runtime/cpu.c: dispatch()`, busca binária + overlays por
  "assinatura" dos 4 primeiros bytes, porque overlays compartilham
  endereço).
- Cada função ARM vira uma função C `void A_02xxxxxx(Cpu *c)` operando
  sobre `struct Cpu` (`runtime/cpu.h`): `r[16]`, flags N/Z/C/V/Q
  materializadas como campos, modos bancados, CP15. Aritmética com
  flags vira helpers inline (`add_f`, `sub_f`, `adc_f`... em `cpu.h`).
- Memória do DS simulada: `g_main[0x400000]` (4 MB), ITCM 32 KB, DTCM
  16 KB, WRAM compartilhada 32 KB, bancos de VRAM A–I
  (`runtime/memoria.c`, `runtime/video.c`). Acesso à RAM principal tem
  caminho rápido inline (`rd32_9`/`wr32_9` com teste de faixa); o resto
  cai em `mem_rd32()` etc.
- Hardware simulado em `runtime/ds.c` (1.367 linhas): DMA, timers,
  IPC/PXI entre ARM9 e ARM7, FIFO 3D, cartão SPI (save flash de
  256 KB), firmware. Tempo: relógio de barramento 33,514 MHz,
  `CICLOS_FRAME = 2130 × 263 = 560.190` ciclos; o código traduzido
  decrementa um orçamento (`c->ciclos`, injetado pelo tradutor como
  `if (--c->ciclos < 0) cpu_tick(c);`) e a cada 20.000 unidades o
  runtime entrega IRQ de VBlank e alterna ARM9↔ARM7. **É assim que o
  "loop 60 Hz" existe: é o VBlank simulado acordando o jogo original.**
- Threads do NitroSDK viram fibras do SO hospedeiro (`runtime/hilos.c`,
  até 256 fibras, pilha própria cada). No Linux o jogo roda numa thread
  com **pilha de 256 MB** (`runtime/main_mkds.c:535`) — cada chamada ARM
  vira chamada C, e a profundidade de pilha explode comparado ao DS.
- Gráficos: `runtime/gpu3d.c` (1.420 linhas) interpreta os comandos GX
  que o jogo escreve na FIFO `0x04000400`/portas `0x04000440+`
  (matrizes, luzes, clip em float), monta lista de até 4.096 polígonos
  (`MAX_POLIS`) e rasteriza em software em threads separadas
  (`hilo_render`, bandas), ou via OpenGL 2.1 (`gpu3d_gl.c`, 585 linhas).
  `runtime/video.c` (1.064 linhas) compõe os dois motores 2D linha a
  linha. Som: `runtime/sonido.c` mistura os 16 canais do ARM7 em
  software a 32.768 Hz numa thread (waveOut/SDL). Janela/input:
  SDL2/Win32 (`ventana_sdl.c`, `ventana.c`), menu ImGui, Discord,
  Wi-Fi/WFC (`wifi.c` 1.460 + `wfc*.c` ~2.200 linhas), microfone.
- Requisitos declarados no README: i5-4590/Ryzen 5 1500X, 4 núcleos,
  4 GB RAM, 1,5 GB de disco; build inicial de 5–30 min compilando o C
  gerado da ROM do usuário. Ou seja: **o custo de CPU no PC é alto**,
  mesmo com rasterização podendo ir para a GPU.

### 1.2 MKDSrust (ARM → Rust, com decompilação progressiva)

- 151 arquivos `.rs`, ~71.900 linhas. `native_game/src/lift.rs`
  (974 linhas): cada função vira `fn(c, m, pc) -> pc`, um
  `loop { match pc { bloco => ... } }` sobre blocos básicos, com
  orçamento de instruções por bloco (poll points) e interpretador como
  fallback (`interp.rs`). 12.736 funções traduzidas (README).
- Por cima do lift há uma camada de "raise" (`raise.rs`,
  `raise_emit.rs` 3.993 linhas etc.) que reescreve funções como Rust
  legível com nomes/tipos reais do dicionário (`dictionary/`:
  `functions.csv` 11.298 linhas, `structs.csv` 1.408): 10.149 funções
  já como Rust puro sem CPU simulada. E substituições nativas pontuais
  (`native_game/src/native/math.rs` 1.203 linhas — matemática fx32
  nativa, `gameplay.rs`, `sdk.rs`).
- Runtime: `machine.rs` (hardware + hooks HLE por endereço),
  `ds_mem.rs` (barramento), `gx.rs`/`gfx2d.rs`/`raster.rs`/`spu.rs`,
  ARM7 próprio (`arm7.rs`) ou HLE (`hle7/snd.rs`, `wireless.rs`,
  `wfc.rs`). Frontend `native_game/native/`: **wgpu 30 + winit +
  egui + cpal** (`native/Cargo.toml`), shaders WGSL
  (`gpu/three_d.wgsl`, `two_d.wgsl`), SDL2 só nos handhelds.
- É a referência mais útil para nós em duas coisas: (a) o layout
  **Combined** de tela única com minimapa overlay (já adotado no
  projeto) e (b) a prova de que dá para substituir funções quentes
  (matemática fx32) por código nativo sem quebrar o resto — mas isso
  pressupõe a CPU simulada em volta, que é justamente o que não cabe
  folgado no EE (ver §3).

### 1.3 mkds-main (decompilação matching) — onde a física mora

- 3.023 arquivos; `src/` tem 1.023 `.c`, ~245 mil linhas de C;
  progresso declarado 99,83% do código casado (1.882.946/1.886.100
  bytes, README). Build original CodeWarrior DS via wibo — não compila
  para EE, e faltam as libs do NitroSDK (`libs/` só tem `.gitkeep`).
- Estrutura por overlay: `src/Main/` (código fixo), `src/00..03/`
  (overlays: Wi-Fi, missões etc.), `src/ITCM/` (código quente que no
  DS roda da ITCM).
- Física/colisão (nomes reais): `src/ITCM/kart_motion.c` (717 linhas),
  `kart_ground_contact.c` (546), `sphere_collision.c` (634),
  `kart_velocity.c`, `kart_speed.c`, `kart_gravity.c`,
  `kart_with_course.c`, `collision_slots.c`; `src/Main/Kart/`
  (47 arquivos, 21.286 linhas: `kart_drift.c`, `kart_ai.c`,
  `camera.c`...); `src/Main/Race/` (84 arquivos, 24.046 linhas);
  `src/Main/Item/` (44 arquivos, 14.259 linhas);
  `src/Main/MapObjects/course_collision_data.c` (carga do KCL).
- A matemática é **ponto fixo fx32 (20.12)** em todo lugar
  (`include/types.h`: `MUL_FIXED12_ROUNDED` com `s64` intermediário).
  Isso é uma ótima notícia para o EE: inteiro de 32/64 bits é nativo e
  rápido no R5900, e portar/reimplementar em fx32 preserva o
  comportamento calibrado de drift/mini-turbo/snaking. Float no EE é
  só single, sem denormais (flush-to-zero) — física em float divergiria
  do original e ainda seria mais lenta que inteiro aqui.

### 1.4 Dependências de runtime PC → equivalente PS2

| PC (recompilados) | PS2 (este projeto) | Estado |
|---|---|---|
| SDL2/Win32 janela+input | libpad (DualShock 2) + GS | existe (`pad_input.c`) |
| OpenGL/wgpu raster 3D | GS via gsKit (lista STQ) | protótipo `mesh/` |
| Raster software 2D A/B + composição | sprites GS (HUD unificado) | parcial (`hud.c`, primitivas) |
| Mixagem software 16 canais (thread) | SPU2 via IOP (audsrv/libsd), 24 vozes ADPCM | não existe (fase 3) |
| Save flash SPI 256 KB em arquivo | Memory Card libmc (bloco opaco) | esqueleto existe (`save_mc.c`) |
| Fibras/threads do hospedeiro, pilha 256 MB | threads do kernel EE, pilhas pequenas | redesenho obrigatório |
| ImGui/launcher/Discord/replay | fora de escopo (offline) | — |
| Wi-Fi/WFC/microfone | fora; balão = Círculo/L2 | decisão já tomada |
| Assets gerados da ROM no PC | extrator PC → `mass:/host:/mc0:` | extrator NitroFS existe; falta `.carc` |

## 2. Orçamentos (números)

### 2.1 CPU: ciclos EE por frame

- EE a 294,912 MHz / 60 fps = **4.915.200 ciclos/frame**.
- Referência DS: ARM9 67,028 MHz = 1.117.133 ciclos/frame; ARM7
  33,514 MHz = 558.566. O jogo original cabe nisso (com GPU 3D e
  motores 2D em hardware). EE tem 4,4× o clock do ARM9, dual-issue
  in-order, mas cache pequena (16 KB I / 8 KB D + scratchpad 16 KB).
- Lógica nativa em fx32 (física+IA+itens dos 8 karts): estimativa
  conservadora de 0,3–0,6 M ciclos/frame (6–12%) se portada de forma
  direta — o código original fazia isso em ≤1,1 M ciclos de ARM9
  incluindo menus/render submission. **Não é o gargalo.**
- Transform/clip em software (protótipo): por vértice ~30 flops
  single + 1 divisão; por triângulo, testes de plano/backface.
  Cena típica MKDS: o hardware do DS aceita no máximo **2.048
  polígonos / 6.144 vértices por frame** — o jogo já faz culling/LOD
  para caber nisso. Com ~6 mil vértices: ~0,25 M ciclos (5%). Mesmo
  20 mil vértices (pista inteira sem chunking, cenário ruim):
  ~0,8 M ciclos (16%). **Transform no EE é viável; VU1 não é
  necessário na fase 1/2.** VU1 só se justifica se entrarmos em
  skinning, partículas em massa ou se o orçamento estourar medido em
  hardware/PCSX2 — e aí o custo é escrever microcódigo VCL e um
  pipeline DMA novo, não um ajuste.
- Montagem da fila DMA: 144 B/triângulo (ver §2.3); 6.000 tri =
  864 KB/frame escritos pelo EE na fila + memcpy interno do gsKit.
  É o custo escondido maior que o transform; ainda assim cabe
  (ordem de 0,2–0,4 M ciclos), mas é o motivo de não inflar
  triângulos à toa.

### 2.2 GS: triângulos e fill-rate

- Fill teórico do GS: 2,4 Gpx/s → 40 Mpx/frame a 60 fps. Tela
  640×448 = 286.720 px. Mesmo com overdraw de 10× (2,87 Mpx) e
  textura+Z+alpha derrubando o fill prático para ~metade do teórico,
  **fill não é gargalo** em contagens de polígono estilo DS
  (≤ ~4.000 triângulos equivalentes, já que muito polígono DS é quad).
- O teto real é a **fila oneshot do gsKit: 1 MB padrão**
  (`GS_RENDER_QUEUE_OS_POOLSIZE`, `gsInit.h:27`), 2 buffers. Em lista
  STQ (3 quadwords/vértice = 144 B/tri), 1 MB ≈ **7.281 tri/frame**
  menos HUD. O protótipo sobe para 2 MB (`gs->Os_AllocSize`, custo
  4 MB de RAM nos 2 buffers) ≈ 14.563 tri/frame. Acima disso, só com
  GIF REGLIST/PACKED próprio (48→~24 B/vértice) ou VU1 — decisão de
  fase posterior, com medição.
- `gsKit_prim_triangle_texture_3d` (um triângulo por chamada) usa UV
  **afim** (sem perspectiva correta) e paga overhead de tag por
  primitiva: não usar para 3D. O protótipo usa
  `gsKit_prim_list_triangle_goraud_texture_stq_3d` (STQ com Q=1/z,
  perspectiva correta no GS). Conferido no fonte do gsKit
  (`ee/gs/src/gsTexture.c:1046`): modo A+D, `qsize = count*3 + 2`.

### 2.3 VRAM (4 MB) — conta exata

| Região | Bytes |
|---|---:|
| Framebuffer 640×448 CT32 ×2 | 2.293.760 |
| Z-buffer 640×448 Z16 | 573.440 |
| **Subtotal** | **2.867.200** |
| **Sobra p/ texturas+CLUT+fonte** | **1.327.104 (~1,27 MB)** |

- Textura PSMT8 256×256 = 64 KB + CLUT 1 KB; 128×128 = 16 KB.
  Orçamento de pista: ~16 texturas 256×256 ou mistura equivalente,
  com cache LRU e upload por chunk. É apertado mas é o mesmo regime
  do DS (512 KB de VRAM de textura no total, bancos A–D).
- Plano B já documentado no projeto: 512×448i libera
  4.194.304 − 2.293.760 = **1.900.544 B** para texturas (+573 KB),
  ao custo de resolução horizontal. Decisão por pista, se precisar.
- Z16 com mapeamento 1/z (protótipo): `iz = 65000 × near/z`.
  Com near=0,5: z=10 → 3.250; z=100 → 325; z=300 → 108. Resolução de
  profundidade a 100 unidades ≈ 0,31 unidade/LSB — z-fighting em
  superfícies distantes quase coplanares é risco real; mitigar com
  near maior (1,0) quando a câmera permitir e polygon offset no
  conversor para decals. Mapeamento linear em z teria precisão
  uniforme mas **incorreta** dentro do triângulo (o GS interpola z
  linearmente em tela; 1/z é o que é linear em tela para planos).

### 2.4 RAM principal (32 MB) por módulo

Refina o mapa já existente em `docs/ARQUITETURA-E-MEMORIA.md`:

| Módulo | Orçamento | Observação |
|---|---:|---|
| ELF (texto+dados) | 1–2 MB | atual 203 KB; com jogo completo cresce |
| Filas gsKit (oneshot 2×2 MB + persistent) | ~4,5 MB | se manter pool de 2 MB |
| Scratch do renderer (cache+saída) | 0,43 MB | medido: `mesh.o` BSS 427.008 B |
| Estado do jogo + física + IA | 1 MB | fx32, sem alocação por frame |
| Pista atual (chunks+KCL+NKM) | 4–6 MB | uma pista por vez, streaming `mass:` |
| 8 karts + itens (mesh+anim) | 2–3 MB | |
| Staging de texturas (LRU) | 3–4 MB | espelho do que está na VRAM + fila |
| Áudio staging (sequência+amostras) | 2 MB | SPU2 tem 2 MB próprios |
| HUD/menus/fontes/save/ghost | 1,5 MB | |
| Folga/fragmentação | ≥4 MB | obrigatória |

Total ≈ 24–29 MB. Cabe, sem folga para desperdício — em especial,
**não cabe** a abordagem "simulação completa do DS + código traduzido
de todos os overlays" sem medir o tamanho do código gerado (ver §3).

## 3. Plano ARM9→C→EE: duas rotas, uma recomendação

### Rota A — Reimplementação guiada pela decompilação (recomendada)

Não é recompilação; é port/reimplementação módulo a módulo usando
mkds-main como especificação executável (nomes, constantes, ordem das
operações em fx32) e os recompilados de PC como referência de
comportamento/layout. O código que roda no EE é C nosso, atrás das
interfaces de `runtime/runtime_iface.h`.

| Módulo | Origem (referência) | Fase |
|---|---|---|
| Conversor NSBMD→MKM1, NSBTX→MKT1, KCL/NKM | formatos + extrator atual | 1 (tarefa A) |
| Renderer GS (mesh.c) + câmera atrás do kart | protótipo desta tarefa | 1 |
| Física fx32 + colisão KCL + drift/mini-turbo | `src/ITCM/kart_*.c`, `Main/Kart/` | 2 |
| IA waypoints NKM + itens básicos | `kart_ai.c`, `Main/Item/` | 2 |
| HUD/minimapa com sprites reais | layout Combined (MKDSrust) | 2 |
| SDAT→SPU2 (sequência+amostras) | `hle7/snd.rs` como referência de canais | 3 |
| Menus/save/modos offline | `Main/Menu/`, `Main/Save/` | 4–5 |

Vantagens: desempenho previsível (fx32 nativo), memória sob controle,
nenhum código Nintendo no ELF (assets vêm da ROM do usuário; lógica é
reimplementada). Custo: é trabalho de meses e a fidelidade da física
precisa de validação (comparar contra o jogo de referência: tempos,
velocidades, comportamento de drift) — não vem de graça.

### Rota B — Recompilação estática literal para o EE (risco alto)

Adaptar `tools/recomp.py` para gerar C compilável pelo GCC do EE +
runtime simulando o DS com saídas mapeadas (GX→GS, 2D→sprites,
som→SPU2, input→libpad, save→MC). Problemas concretos, em ordem:

1. **Desempenho desconhecido e provavelmente insuficiente.** No PC o
   mínimo é um i5-4590 com 4 núcleos e threads separadas de render e
   som; o EE é 1 núcleo a 294 MHz. Cada instrução ARM vira várias
   instruções MIPS (flags materializadas, registradores em struct,
   teste de faixa em cada acesso à memória, orçamento `ciclos`).
   Se o jogo usa ~50% do ARM9 (550 mil instr/frame) e a tradução
   custar ~5 ciclos EE/instrução em média, são 2,75 M ciclos
   (56% do frame) só de ARM9 — antes de ARM7, simulação de
   hardware, GX→GS e HUD. Pode caber raspando ou não caber; ninguém
   sabe sem medir.
2. **Tamanho do código gerado.** 1,886 MB de código ARM (todos os
   overlays compilados juntos, com dispatch por assinatura) viram C
   e depois MIPS. No PC o build pede 1,5 GB de disco. Se o texto
   MIPS passar de ~10–14 MB, estoura a RAM com o resto. Medir isso é
   um spike barato (gerar + compilar p/ EE + `size`), mas é decisão
   do integrador — não foi feito nesta tarefa.
3. **Pilha.** Chamadas ARM = chamadas C; no PC usam pilha de 256 MB.
   No EE, pilhas de thread são KBs. Recursão/profundidade do jogo +
   frames maiores do MIPS podem estourar de forma intermitente.
4. **Fibras/threads do NitroSDK** precisam de equivalente EE
   (threads do kernel com troca de contexto manual) — viável, mas é
   trabalho de runtime delicado (`hilos.c` tem 150 linhas só porque
   o SO hospedeiro faz o serviço).
5. **Distribuição:** igual aos projetos de PC, só se distribui
   tradutor+runtime; o ELF com o jogo teria que ser gerado no PC do
   usuário a partir da ROM dele (compilador EE no pacote). Muda
   completamente o modelo de entrega atual (ELF pronto no OPL).

Recomendação: seguir a Rota A. Se houver curiosidade pela Rota B, o
spike de medição (tamanho do texto + benchmark de um trecho quente
traduzido) deve vir **antes** de qualquer compromisso com ela.

Nota de licenciamento/modelo (decisão do dono do projeto, não técnica):
copiar código C do mkds-main para dentro da árvore do port muda o
modelo em relação aos recompilados de PC (que geram tudo da ROM do
usuário e distribuem só ferramenta+runtime). A Rota A como descrita
(reimplementar usando a decompilação como referência) mantém o modelo
atual do projeto: ELF sem código/assets Nintendo, assets externos.

## 4. Protótipo de renderer (`mesh/`)

- `mesh.h`/`mesh.c`: drop-in (`mesh.o` no `EE_OBJS`). Formato binário
  MKM1 documentado no header: vértice quantizado de 16 B
  (s16 xyz com origem+escala por chunk, s16 uv em texels×16 igual ao
  DS, cor u8 0..128), índices u16, ranges por textura/estado
  (opaco → alpha → cutout, ordem do conversor).
- Pipeline: cull de chunk por bbox → transform de vértices com cache
  (8.192 vértices; acima disso o conversor deve chunkar) → máscara de
  planos por vértice → cull de frustum/far por triângulo → backface
  em view space → clip Sutherland-Hodgman contra 5 planos (near +
  laterais com margem de 32 px; atributos interpolados na aresta 3D)
  → projeção perspectiva, `iz ∝ 1/z`, STQ com Q=1/z → lista gsKit.
- Câmera: `mesh_camera_behind()` (atrás do kart, yaw/distância/altura/
  look-ahead) e `mesh_camera_look_at()`. FOV vertical configurável
  (teste usa 60°).
- Texturas: `mesh_texture_upload()` para CT32 e PSMT8+CLUT CT32,
  alocação via `gsKit_vram_alloc`, filtro LINEAR/NEAREST. Inclui o
  **swizzle CSM1 da CLUT** (troca sub-blocos de 8 nas posições 8–15 e
  16–23 de cada bloco de 32) — o `gsKit_texture_upload` **não** faz
  isso; sem ele as cores saem trocadas. Dimensões potência de 2 são
  validadas (exigência do TEX0).
- Alpha/cutout: range `MESH_RANGE_CUTOUT` liga alpha test
  (GEQUAL, AREF=16) só naquele lote. Blending usa o
  `PrimAlphaEnable` já ligado no projeto. Ordenação de transparentes
  é responsabilidade do conversor/runtime (sort_depth no range).
- Estatísticas por frame (`MeshStats`): tris dentro/fora/backface/
  clipados/fora, bytes de DMA estimados — para medir orçamento sem
  adivinhar.

### Verificação feita

1. **Host test** (`host_test.c` + `shim/`): compila `mesh.c` em PC
   com um shim que registra as primitivas que iriam ao GS. Cena
   sintética gerada por `gen_test_mesh.py` (pista curva de 40
   segmentos + muros + caixa-kart; 660 vértices, 330 triângulos, sem
   nenhum asset). Resultado: tudo ok, 0 warnings (`-Wall -Wextra`).
   Números da câmera atrás do kart: 330 dentro, 80 cull frustum,
   42 backface, 8 clipados, **216 triângulos / 648 vértices /
   31.200 B de DMA**; nenhum vértice fora da tela+margem; `iz` em
   [106, 4563]; câmera virada para fora da pista: 0 triângulos;
   câmera encostada no muro: 12 triângulos clipados e nada fora da
   tela; swizzle CSM1 conferido entrada a entrada.
2. **Compilação EE** (`Makefile`, toolchain ps2dev do projeto):
   `mesh-test.elf` compila com **0 warnings** (`-Wall`, padrão do
   projeto). Texto 221.492 B, BSS 452.672 B (mesh.o: texto 8.028 B,
   BSS 427.008 B = cache 229 KB + buffer de saída 192 KB + CLUT).
   ELF com debug 1,5 MB; stripped **240 KB** (inclui cena sintética
   embutida de ~46 KB). Disassembly de `mesh.o`: só instruções float
   single (121 `mul.s`, 75 `add.s`, 21 `div.s`, 3 `sqrt.s`, **zero
   `.d`** — nenhuma promoção acidental para double).
3. **Não verificado**: execução em PCSX2/PS2 real (não há emulador
   nesta máquina, igual ao restante do projeto). O caminho GS real
   (upload, lista STQ, Z) só foi conferido contra o fonte/headers do
   gsKit e o shim. Primeiro teste no OPL/PCSX2 pode revelar, p.ex.,
   ordem de CLUT, clamp de textura (repeat precisa de
   `gsKit_set_clamp` — **não** chamado no protótipo; padrão do gsKit
   deve ser confirmado) e flicker de interlace.

### Integração (para quem for ligar no projeto)

- Adicionar `mesh.o` ao `EE_OBJS` e `-I` do diretório; chamar
  `mesh_draw` entre `gsKit_clear` e `hud_draw`.
- **HUD precisa subir o z**: hoje usa z=100–114; com 3D em
  `iz` até 65.000 e ZTST=GEQUAL, o HUD ficaria atrás da pista.
  Usar z ≥ 65.001 no HUD ou desligar Z test para o HUD.
- Subir `gs->Os_AllocSize` para 2 MB antes de `gsKit_init_screen`
  (custo 4 MB de RAM) ou aceitar teto de ~7.200 tri/frame.
- Confirmar clamp REPEAT para UV que passa da textura
  (`gsKit_set_clamp(gs, GS_CMODE_REPEAT)` ou equivalente) — a pista
  repete textura ao longo dos segmentos.

## 5. Interfaces recompilação↔runtime (`runtime/runtime_iface.h`)

Contrato sem stub fingindo física: `physics_step(input)` 60 Hz fixo,
estado exposto só para leitura (`RaceView`/`KartView` em fx32),
render/HUD leem o snapshot, áudio é fila de eventos (jogo não toca
registrador), save é bloco opaco transportado pelo runtime, assets
só via `asset_load`. O header compila para EE (0 warnings com
`-Wall`; com `-Wextra` aparece 1 warning pré-existente dentro do
`gsInline.h` do gsKit, não nosso).

O que entra na fase 2, nesta ordem:
1. Conversor de pista real (tarefa A) alimentando `mesh_draw` —
   critério: 1 pista reconhecível a 60 fps dentro do orçamento de
   triângulos/VRAM medido por `MeshStats`.
2. `physics_step` de verdade: kart do jogador com colisão KCL em
   fx32 (gravidade, contato com chão, drift) — sem IA ainda.
3. Bots por waypoints NKM + itens básicos + posições/tempos.
4. HUD com sprites reais e minimapa com traçado da pista.

## 6. Riscos reais (resumo honesto)

- **VRAM**: 1,27 MB para texturas em 640×448 é o limite mais duro do
  projeto. Cache de texturas por chunk não é otimização, é requisito.
  512×448i é o plano B (+573 KB).
- **Fila DMA do gsKit**: 144 B/tri em lista A+D. Sem pool maior ou
  GIF packed próprio, o teto é ~7,2 mil tri/frame (1 MB) ou ~14,5 mil
  (2 MB). Contagem de polígonos estilo DS cabe; pista inteira sem
  chunking, não.
- **Precisão**: física tem que ser fx32 (float do EE é single, sem
  denormais, e o jogo foi calibrado em ponto fixo). Z16 com 1/z tem
  z-fighting distante; near da câmera é parâmetro de qualidade, não
  detalhe.
- **Interlace 640×448i**: render em campo (224 linhas/campo) causa
  flicker em geometria fina e linhas de HUD de 1 px. Testar no
  hardware; alternativas são 512×448i ou aceitar o flicker como os
  jogos da época. O renderer trabalha em coordenadas 640×448 e não
  sabe de campo — quem decide é a inicialização do GS.
- **Fill-rate**: não é gargalo nas contagens do DS; vira problema só
  com overdraw grande de transparentes (partículas, cercas alpha).
- **Rota B (recompilação literal)**: desempenho e tamanho
  desconhecidos, pilha/fibras, modelo de distribuição diferente.
  Não apostar o projeto nela sem o spike de medição.
- **Sem teste em emulador/hardware** nesta máquina: tudo que é GS de
  verdade está conferido por fonte/headers + shim, não por execução.
