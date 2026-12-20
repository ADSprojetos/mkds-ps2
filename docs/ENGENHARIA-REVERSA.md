# Engenharia reversa MKDS — conferência formato a formato (fase 13; seções iniciais são o snapshot da fase 5, o estado atual está nas seções por fase até a 13/14)

Pedido do Rhuan: "Não deixe passar nada, isso aí é engenharia reversa
em cima do Mario Kart DS". Este documento é a lista de conferência:
o que foi lido da ROM europeia dele / decompilação (mkds-main) /
recompilados (DS-Kart-Recompiled, MKDSrust) e o que ainda diverge.
Uma coisa de cada vez; divergência documentada, nunca escondida.
Assets do jogo são gerados só da ROM dele; referências externas
(spriters-resource/models) servem só p/ comparar aparência.

## Formatos decodificados da ROM

| formato | uso | estado |
|---|---|---|
| NitroFS + `.carc` (LZ77+NARC) | todos os dados | 286/286 abertos |
| NSBMD/NSBTX | modelos/texturas 3D (pistas, karts, MapObj) | convertido p/ MK2M, texturas exatas |
| KCL | colisão (chão/parede/offroad/boost) | reconstruído, validado no spawn |
| NKM (EPOI/CPOI/OBJI/IPOI/KTPS/KTPJ) | waypoints, checkpoints, objetos, caixas, grid | parseado |
| SDAT (SSEQ/SSAR/SWAV) | música por pista + SFX | sequenciado offline p/ SPU2 |
| NCGR/NCLR/NSCR/NCER/BNCL | menus/HUD 2D originais | fase 13: 1.407 imagens exatas (inclui `race_goal_mr_m`) |
| `kartphysicalparam/charphysicalparam` | física dos 50 karts | lido da ROM |
| `ItemSlotList.dat` | pesos da roleta por posição | fase 5: tabelas GP/VS/Battle exatas |
| BNLL/NFTR | rótulos dinâmicos/fonte do jogo | fase 6B: decodificado (font.mk2f) |
| NSBCA/NSBTA/NSBTP | animações de personagem/pista/chefes | convertido (fases 6A/11: piloto, pista e chefes por estado em s16) |
| BMG | textos do jogo | fase 6B: 767 textos *_us no font.mk2f |

## Comportamento conferido contra a decompilação

- Física: aceleração em 2 estágios, limite 0,469 unid/frame a 150cc
  (50cc ×0,700, 100cc ×0,850, boost ×1,300), drift só engata ao
  pousar, mini-turbo por toques alternados (mín. 10 frames),
  offroad por grupo KCL, painel de boost, gravidade original.
- Itens (fase 5): ids na ordem ITEM_INFO, pesos por posição
  (humano/CPU), modificador de variante do kart, bloqueio
  raio/espinhoso 1800f e blooper 900f, tempos da roleta
  (213/101 frames, mínimo 60, rolagem final 16/8), durações
  cogumelo 90f, blooper 450f, Boo 450f, Bullet 480f, Bob-omb 300f.
- Áudio: SEQ por pista da tabela de som da decompilação; SFX por
  id SSAR (contagem 0x27, GO 0x28, hop 0xcf, drift 0xd1, boost
  0x9f, colisão 0x80, motor 0xb2, roleta 0x3e/0x3f/0x40).
- Menus/HUD: gráficos originais extraídos (ver FIDELIDADE-UI.md);
  layout adaptado só p/ tela única 4:3 CRT + DualShock 2.
- Posição: progresso contínuo por checkpoints (fase 5 corrigiu o
  salto de score que invertia a ordem sem ultrapassagem).

## Divergências conhecidas (não escondidas) — snapshot da fase 5, superado

> Auditoria fase 14 frente B: os itens 1–12 abaixo eram o estado
> da fase 5 e foram fechados nas fases 6–13 (IA fiel, durações
> extraídas, nota/objetos de missão, Mirror geométrico, NSBCA,
> vozes com falloff, estrelas/desbloqueios exatos, staff ghosts
> da ROM, cerimônia Award, VS completo). Resíduos atuais: só os
> da seção "Fase 13" no fim deste documento (ghost bit-exato,
> fog Gouraud 1,1/127 + speck, BNLL online/sem dado/colisão
> provados) + valores de stats do menu aproximados (fase 14B).

1. IA dos bots é própria (segue EPOI, recuperação se travar), não a
   IA original; decisão de uso de item é regra simples.
2. Física dos objetos de item (homing, explosão) é aproximação em
   unidades de modelo, sem KCL próprio.
3. Durações de estrela/raio/dourado são valores plausíveis, não
   extraídos frame a frame.
4. Missões: tabela exata lida da ROM (missionTable.mtbl + mission.mr, 63 missões); nota/estrelas e objetos da missão (portões/moedas/chefes no mundo) ainda aproximados.
5. Mirror inverte a direção; não espelha a geometria.
6. Personagem sem animação NSBCA; contagem 3-2-1/GO sem os modelos
   3D originais (texto).
7. ~~Vozes/SFX de itens~~ fase 6B (ver seção abaixo).
8. Texto dinâmico na fonte NFTR original (fase 6B); descrições
   de modo continuam texto próprio em pt-BR (sem BMG equivalente).
9. Estrelas do GP e desbloqueios seguem regra simplificada.
10. Ghost é formato próprio no Memory Card, não o formato do DS;
    sem staff ghosts.
11. Pódio/cerimônia 3D e intro completa do título não reproduzidos.
12. VS sem série completa de regras/equipes/dificuldade do original.

## Limites PS2 respeitados

640×448i 4:3 CRT, 60 FPS alvo, 32 MB RAM / 4 MB VRAM / 2 MB SPU2,
sem 120 FPS/4K/widescreen, híbrido PCSX2 + PS2 real (OPL/uLaunchELF),
assets externos gerados da ROM europeia do usuário.

## Fase 6 etapa B — vozes, SFX de itens, fonte/rótulos/textos

Conferido na decompilação (mkds-main) + ROM europeia do Rhuan;
nada de id inventado. Assets só da ROM dele (`gerar_assets`).

### Vozes (SSAR2)
`StartKartSeqArcSound`: id = `set*14 + offset`, SSAR **2** (182
sons = 13 sets × 14, conferido no SDAT). Sets na ordem
`KART_SOUND_SET_*`: donkey, kinopio, koopa, luigi, mario, peach,
wario, yoshi, daisy, waluigi, karon, robo, heyho. Offsets pelos
chamadores: 0 hit/queda, 1 spin, 2 tumble/flip, 3/4 largada
falhou (jogador/outro), 5/6 boost de largada, 7 usou item
(`StartKartSeqArcSoundOffset7`), 8 acertou rival/ultrapassou,
9/10/11 resultado (melhor/venceu/perdeu), 12/13 battle
venceu/perdeu. Conversor gera `audio/voiceNN.mk2a` por set
(14 amostras `vSS_OO`, 8 kHz = taxa da maioria dos SWAV de voz);
runtime sobe só os sets dos 8 corredores (os 13 somam ~676 KB e
não cabem com a música; os 8 piores = 467.488 B de reserva SPU2).
Eventos ligados no main: usar item (7), hit (vítima 1, atacante
8), roubo do Boo (0), colisão (0, com throttle), GO acelerando
(5), chegada (9/10/11 por posição), battle (12/13).

Divergências de voz: (a) cada voz tem 2 variantes sorteadas no
original (`b6` random + `a2 94` jump) — renderizamos a variante
A determinística; (b) volume não cai com distância (jogador 100,
bots 55-60 fixo; original tem falloff/pan por posição);
(c) voz na seleção de personagem do menu não toca (áudio sobe na
corrida); (d) offsets 2/3/4 sem evento equivalente ainda
(tumble/largada falhou dependem de física/IA de outra frente).

### SFX de itens (SSAR0 + SEQ da estrela)
Ids conferidos: casco verde 0xd7, vermelho 0xd8, espinhoso
0xdc/0xdd (steering), soltar banana/fake/bob-omb/caixa 0xda,
ricochete 0xd5, explosão 0xe0, órbita tripla 0xe1/0xe2/0xe3
(`objectCount+0xe0`), item crescendo 0xe7, hit 0xe8, escudo
0xe9, raio 0xde + encolher 0xed, blooper 0xf0/0xf1/0xf2/0xf3
(loop da tinta), Boo 0xf4-0xf8, fim de efeito 0xf9, fim do
Bullet 0xfd, balão 0x150/0x151, Shine 0x130, drift charge 0xd2,
remoção/queda 0xd3. Estrela = **SEQ 0x49** em loop
(`StartKartStarSeq`), mutando a música da pista como no
original. Cogumelo não tem som próprio p/ o jogador no original
(só voz 7 + câmera); boost 0x9f é dos outros karts. Bullet não
tem som de entrada. Loops de viagem (casco/espinhoso) tocam em
canal dedicado enquanto o objeto existe; sem pan/distância.
Parser SSEQ corrigido no caminho: opcodes A0 (random), A1
(variável), A2 (if), B0-BF (aritmética), CF/FC (loop) e nota
tie dur=0 — antes dessincronizava nessas sequências (vozes
saíam mudas/lixo). ADSR override (CB-CE), portamento e modulação
continuam aproximados/ignorados na renderização offline.

Orçamento SPU2 (medido): Figure-8 SEQ74 estéreo 16 kHz + SFX de
itens + estrela + vozes = 2.069.952/2.097.152 B. SEQ longa
(69/70/41) cai p/ mono 16/12 kHz no conversor (nunca estoura;
a taxa/mono de cada pista vai no relatório/manifest).

### Fonte NFTR, rótulos BNLL, textos BMG (`font.mk2f`)
NFTR decodificado por completo: FINF/CGLP (glifos 1-2bpp),
CWDH (left/width/advance), CMAP tipos 0/1/2. marioFont 12×13
441 glifos, LC_Font_m 11×15 e LC_Font_s 9×11, 438 glifos; ASCII
completo exceto `"` e `|` (fallback `?`). Atlas PSMT8 256×512
(128 KB VRAM/fonte, upload lazy). Texto dinâmico do menu usa
marioFont e o do HUD LC_Font_m, com FontM de fallback sem asset.
BMG: 767 textos de todos os `*_us.bmg` (common: personagem
20+, copa 37+, pista 45+ — nomes de copa/pista do menu já vêm
do BMG); escapes 0x001a viram marcador `\x01<tipo>` (não
expandidos: nome do jogador etc. continuam pendentes). BNLL:
364 rótulos de 48 arquivos, entrada de 12 B com x/y s12+flags
(ex.: `select_cup_m` 4 rótulos em x=5, y=151/131/111/91);
campos 3/4 crus (semântica parcial: cor/fonte/alinhamento não
confirmados) e a string do BNLL é placeholder japonês trocado
em runtime pelo BMG no original — guardamos layout + string,
mas o desenho ainda usa o layout do menu.c, não o BNLL tela a
tela. Descrições de modo em pt-BR continuam texto próprio.

## Fase 6 etapa C — IA, nota/desbloqueios, VS, missões, staff ghosts, cerimônia

Fontes: decompilação `mkds-main` (`kart_ai.c`,
`point_link_cursor.c`, `kart_ai_gap_limits.c`,
`kart_ai_item_throw.c`, `character_animation.c`,
`item_star/thunder/kinoko_p_boost`, `race_score.c`,
`race_setup_input.c`, `key_recording.c`) + ROM europeia do Rhuan
(`kartAIparam.bin`, `ranktimeGP.rtt`, `rankpoint.rpt`,
`data/Ghost/*`, `MissionRun/mrNN_tool.nkm`, `Result.carc`,
`StaffRoll_us.carc`), lidos em 2026-12-20. Lógica pura em
`include/fase6.h` + `src/fase6.c`, provada em
`tests/fase6_host_test.c` (227 checks). **Regenerar assets é
obrigatório** (MK2R v3 + pastas novas); assets antigos continuam
abrindo, mas sem IA fiel/score/staff ghost/missões no mundo.

### IA dos bots (fiel, sem `skill` inventado)
- Parâmetros por pista/cc/dificuldade de `kartAIparam.bin`
  (480 linhas × 12 B = 40 course_ids × 12; GP usa
  `(course-1)*12+engine`, fora do GP
  `(course-1)*12+(engine+1)*3+dificuldade`). Conversor grava as
  12 linhas da pista na seção F6 do MK2R v3, com
  `mGapTableScale` já dividido por `0x3000` como no carregamento
  original (`FX_Div`).
- Rubber-band existe e foi reproduzido: table indices (listed
  1/2, demais embaralhados, humano alto; regras de pontos do GP
  ≥4 à frente / ≥5 atrás; troca dinâmica com progresso ≥0x28f),
  tabelas de gap por nº de karts, recálculo a cada 8 frames,
  teto `0xa000`, adição/2 com 1 CPU, blooper ×0xb33, reduções
  ×0xe66/×0xf85/×0xfae, recuperação ×0x10cd, piso da linha,
  catch-up `gap*0x3000`. Detalhe conferido no código:
  não-listed em rank>2 usa o próprio rank como esperado
  (`mTableIndexOrRank`), e o rank é entre CPUs.
- Linha: EPOI com `values[4]` preservados (antes descartados);
  offset lateral dinâmico (`mSideOffsetRatio`, após frame 180,
  random walk ±0,15, clamp ±0,70 do raio, zero no drift).
- Drift por valor do EPOI (1–4 inicia com direção/carga, 5
  libera), probabilidades por nível/table index, carga máxima
  sorteada no frame 40, condições 0,60/0,55 do limite.
- Largada: probabilidade/nível de boost e heading swing por
  nível/table index (listed pega o nível máximo).
- Recuperação por estágios de contato (NONE 20 → STEER_FLAT 120
  → SLOW 180 com limite `0x3000` e link anterior →
  REQUEST_LINK 180 → respawn; Battle pula SLOW).
- Item: timer sorteado ao pegar (arremessáveis <52 frames,
  efeitos/triplos <10, Easy +15), direção por rank (1º trás,
  último frente, meio cascos frente e banana/fake/bob-omb trás),
  alvo Hard frente/atrás com alcance/dot originais.
- Divergências: progresso contínuo do `race.c` mapeado p/ a
  escala de gap (aproximação); redução em curva sem drift ainda
  é freio leve, não a curva de limite por ângulo; duração do
  boost de largada por nível é mapeada (15+nível×15 frames);
  listed = 2 primeiros bots (o original escolhe por pontos/
  personagens); counter-steer ao liberar drift não reproduzido.

### Durações extraídas (estrela/raio/dourado)
Estrela 451 frames (contador encerra >450); raio encolhe por
posição 510/450/390/330/270/210/150/90 com fator 0,7; cogumelo
dourado janela 450, reuso a cada 12 frames, boost 90.

### Nota GP, estrelas e desbloqueios exatos
Score por corrida de `ranktimeGP.rtt` (pesos 1000/150/25/2/5,
superfície /3, contato −20, MapObj −30, respawn −70; rank times
por pista/cc no MK2R v3) com contadores no `race.c`; grade
0–7 (E…3★) por score acumulado + pontos; 3★ exige score ≥1000
e 40 pontos. Desbloqueio só com ouro, na mesma classe: Star =
Mushroom+Flower, Special = Star, Leaf = Shell+Banana,
Lightning = Leaf; Mushroom/Flower/Shell/Banana sempre abertas.
Mirror = ouro Special+Lightning 150cc. Personagens: Daisy
Lightning 50, Dry Bones Special 50, Waluigi Lightning 100,
R.O.B. Special/Lightning Mirror. Nível de karts 1–4
(`kart_appear.ktbl`). Staff roll normal/true pelas regras
originais. **Correção de ordem**: Leaf/Lightning do conversor
estavam erradas (GCN Mario Circuit na Leaf, Sky Garden fora);
agora seguem `gCupCourseIdTable` — Leaf {Koopa Beach 2, Choco
Mountain, Luigi Circuit, Mushroom Bridge}, Lightning {Choco
Island 2, Banshee Boardwalk, Sky Garden, Yoshi Circuit}, igual
ao menu. Assets `t24–t31` mudam de pista: regenerar.

### VS série completa
Regras na ordem da tela original: motor (50/100/150/Mirror),
CPU (sem CPU/Easy/Normal/Hard), lista de pistas (em ordem/
embaralhada 33 posições/única), regra (Win Count 1–10, Race
Count 1–32, Free), equipes (off/on/escolhe, 4×4, pontos e
vitórias por equipe, sem mirar companheiro). Pontos
`rankpoint.rpt` por nº de karts. Integração mínima no main:
série Race Count 4/Normal/ordenada por padrão — a tela de
regras no menu ainda não expõe as opções (divergência).
Shuffle usa RNG próprio, não o RNG do DS.

### Missões: nota e objetos no mundo
Score exato (`peso*(ref−elapsed)/1000`, hit recebido −5,
contato −5, MapObj −10, respawn −20), grade 2–7 (≥100 = 7 =
estrela; abaixo, letra). Save guarda `grade-1` no slot antigo
(>0 = completada p/ desbloqueio, 6 = estrela). Objetos vêm dos
`mrNN_tool.nkm` dentro de cada pista (moeda 104, portão 110,
placa 345, caixa 11, chefes 501–512): conversor gera
`missions/mrNN.mk2o`, runtime coleta/conta (portões numerados
em ordem) e alimenta contadores. Divergências: modelos 3D dos
objetos/chefes ainda não desenhados (só lógica/colisão por
distância); comportamento de chefe (movimento/HP) não
reproduzido; desbloqueio sequencial de missões não conferido
contra o original nesta etapa.

### Staff ghosts (existem na ROM)
32 arquivos `data/Ghost/ghost_000–031.bin` (4096 B) +
`staff_ghost_time.bin` (40 tempos ms por course_id).
Conversor copia p/ `ghosts/` (asset externo, nunca no pacote).
Parser do header `NKDG` (personagem/kart/course/tempo/voltas
empacotadas) e das teclas RLE em `0x230`; desbloqueio com tempo
total estritamente menor que o da tabela; no TT o ghost
desbloqueado controla o kart 2 pelas teclas gravadas.
Divergência: física local não é bit-exata, então a trajetória
pode divergir da gravação original ao longo da volta.

### Pódio/cerimônia 3D, intro e créditos
Estado `ST_AWARD`: 3 primeiros em pódio 3D com câmera orbitando
e offsets Y originais (`gAwardStripCharacterYOffsets`/
`gAwardStripKartYOffsets`), fases entrada/troféu/foto
(240/180/300 frames), grade/estrelas na tela. Conversor gera
troféus `award/T_*_a/b/c.mk2m` do `Result.carc` e
`credits.txt` do `staffRoll.bmg`; `ST_CREDITS` rola 1 linha a
cada 90 frames após staff roll normal/true. Intro flyover de
180 frames mantida. Divergências: cerimônia usa a cena da
pista atual, não o curso Award `c00` (asset já gerado); troféu
3D ainda não entra na cena; animações de personagem não
mexidas (fora do escopo da etapa); créditos só em inglês
(`StaffRoll_us`), sem a cena 3D do staff roll.

## Fase 6 etapa A — animações NSBCA/NSBTA/NSBTP, luz/fog DS, Mirror geométrico, contagem original

### Conversor: skinning por vértice e parsers de animação

- `parse_dl` agora registra o slot de matriz por vértice
  (`MTX_RESTORE` 0x14) e `run_sbc` registra slot→(matriz, nó),
  pais e matriz de repouso por nó. Sem isso o piloto `P_*` saía
  achatado: o skinning do DS é rígido **por vértice** (43/162
  triângulos do P_MR cruzam juntas), não por modelo/nó.
- Dois bugs antigos corrigidos com prova: a tabela pivot de
  rotação de nó estava reconstruída e errada (vale
  `gRotPivotIndices` da decompilação) e a rotação de nó do arquivo
  é row-vector (entra transposta). Bounds da pose de repouso do
  P_* batem exatos com o `mBox` do NSBMD; modelos com bounds ≠
  mBox em toda a ROM caíram de 118 para 85 (resto pré-existente,
  modelos de 1 nó/posScale).
- Parsers novos amostrados em frames inteiros no conversor:
  NSBCA (tags SRT, rot3/rot5, passos 1/2/4 com interpolação,
  regra de escala Maya com inversa do pai), NSBTP (FV
  textura/paleta), NSBMA (cor por canal + alpha) e NSBTA
  (scaleS/scaleT/rot/transS/transT). Semântica conferida em
  `animation_object_calc.c` da decompilação mkds-main.
- MK2M v2 (header 96 B) só quando há animação: seção com deltas
  de nó por frame (`AnimWorld * inv(BindWorld)`, 3x4 float) e
  animações de material (0=padrão NSBTP, 1=SRT UV NSBTA como
  delta sobre a matriz estática já assada, 2=cor/alpha NSBMA).
  Vértice ganha o nó dono no byte livre do registro (nó+1).
  Material ganha specular/emission no campo reservado.
  Bundles sem animação continuam v1; runtime lê v1 e v2.
- `drivers/d00–d12.mk2m`: piloto `P_*` dos 13 personagens com
  drive/spin/win/lose + face NSBTP (Dry Bones não tem material
  de face). `countdown.mk2m`: `count` + `start` (Race_us) com
  NSBCA+NSBMA e NSBTP do count (3-2-1 a cada 60 frames).
  Pistas: NSBTA/NSBTP de `course_model[_V]` quando existem
  (25/38 pistas; animações >1200 frames amostradas com passo,
  mesmo período). MapObj NSBTP (ex. caranguejo da beach) ainda
  não convertido.
- MK2R ganha trailer `FOG1` após a seção F6: fog do STAG do NKM
  (enabled/mode/slope/offset/cor+alpha/cores/distâncias).

### Runtime EE

- Piloto animado só do jogador (bots seguem com `E_*` estático,
  como no original): drive é varredura de direção (meio neutro,
  1 frame/frame virando, 2 no drift, volta ao centro), spin com
  `spin_timer`, win/lose ao terminar (1º win, 2º–3º drive, 4º+
  lose). Face pisca e troca em win/lose (aproximação: o original
  troca por evento). Sem `drivers/` (assets antigos), fallback
  para o `E_*`.
- Iluminação por normais (GX): emissão + ambiente + difuso
  `-dot(n, dir)` por luz habilitada na máscara do material +
  specular half-vector quando há specular. Luz 0 de cima
  `(0,-1,0)` branca, luz 1 `fwd-up` da câmera branca (setup
  original). Materiais de pista têm máscara 0 na maioria (cor de
  vértice); kart/piloto usam só a luz 0. Divergências: cor do
  vértice multiplica o resultado (no DS é diffuse OU cor de
  vértice pelo bit 15 do DIF_AMB; diffuse é branco nos materiais
  iluminados), specular usa olho aproximado e sem tabela de
  shininess, toon/shadow (poly_mode 2/3) sem tratamento próprio.
- Fog DS: tabela de densidade gerada do modo STAG (0/1/2, fórmulas
  do `InitRaceFog`), cor/alpha/slope/offset da ROM (5 pistas com
  fog: mansion, desert, rainbow, old_choco_64, mini_stage2).
  Divergências honestas: o mapeamento profundidade→índice do GX
  não é reproduzível 1:1 sem o depth do DS — calibração
  `reg = profundidade_modelo*4; índice = (reg-offset)>>slope`;
  e a mistura é na cor do vértice (GS modula textura×vértice,
  então o fog sub-aplica em textura escura). Flags de fog por
  material vêm do poly_attr; o forçamento por pista do original
  (todas as flags ligadas na maioria das pistas) não foi
  reproduzido.
- Mirror geométrico: `race_data_mirror_x` espelha colisão KCL
  (vértices, winding, normal, bbox), EPOI, CPOI, OBJI, IPOI,
  KTPJ, spawn/yaw e bounds, e reconstrói a grade espacial;
  pista desenhada com `diag(-1,1,1)` e backface culling por
  sinal do determinante; minimapa sai espelhado porque lê o
  `RaceData` espelhado; direção normal (a inversão de steer da
  fase 5 foi removida). Kart/piloto não são espelhados (só
  posição/yaw), textura da pista espelha junto. Nota: o Mirror
  original do DS usa projeção espelhada; aqui é geométrico como
  pedido, resultado visual equivalente com física coerente.
- Contagem original desenhada com os modelos/arte da ROM
  (ortográfico DS de meia-altura 96 emulado com câmera
  perspectiva a 100 unidades, translação Y base +10): count
  0–179 (padrão 180f, cor/escala 60f em loop), start por 30
  frames no GO. Sons existentes mantidos. Divergências: a
  sequência original ativa o count em frame −21 e o GO soa em
  175/180; aqui sincroniza com `race.countdown` 180→0. `goal`,
  `lap_count`, `lap_final`, `win`, `lose` ainda não convertidos.

### Verificação (etapa A)

- Conversor completo (essencial, sem áudio por pista) da ROM
  europeia: 32+6 pistas, 27 karts, 13 pilotos, countdown,
  **0 falhas**, VRAM sem estouro, inválidos nenhum.
- Host test novo `tests/anim_host_test.c`: 33 checks (drive
  inclina/meio neutro, face troca textura, pose muda na tela,
  padrão 3-2-1, alpha NSBMA 128→0, quad da contagem, luz DS
  sombreia, NSBTA rola UV, fog STAG lido e altera a cor, Mirror
  spawn/waypoint/bounds/chao idêntico e desenho espelhado sem
  comer faces). `scene_host_test` e `race_host_test` seguem OK.
- Build EE completo com **0 warnings** (`mkds-ps2.elf`).
- Não verificado aqui (só PCSX2/PS2 real do Rhuan): visual final
  da luz/fog/contagem na CRT, FPS com piloto animado + luz, e
  Mirror em corrida completa.


## Fase 7 (2026-12-20) — fechamento das divergências

### Voz espacial + variante B (frente A)
- Falloff/pan exatos de `sound_falloffs.c` da decompilação:
  outros karts {outer 800, mid 500, mid_vol 47, inner 150,
  max 95}, jogador max 127; atrás da câmera atenua até 0,6;
  pan por ângulo. Distância DS→modelo /16 (bot some a 50
  unidades de modelo). Aproximações: distância 2D XZ a partir
  do kart do jogador (original: 3D até a câmera).
- Variante B: semântica real do SSAR (`b6/a2/a0 81` piso/teto);
  46 amostras B distintas, 100.464 B; reserva SPU2 543.376 B.
  Custo: escada de música desce um degrau em 2 pistas
  (SEQ74 estéreo 14 kHz, SEQ69 mono 14 kHz); nada abaixo de
  mono 12 kHz. Alternativa documentada: voz a 7 kHz preserva
  os degraus. Runtime sorteia A/B; sem B residente cai p/ A.

### Regras do VS + BNLL (frente B)
- Tela de regras exposta no menu (motor/CPU/lista/regra/
  equipes), fluxo VS→regras→personagem; rótulos BNLL
  `select_race_rule_s` + textos BMG `rule.bmg` originais.
- Divergência consciente: DS single-player proíbe CPU=Off e
  Equipes=Escolher; aqui expostos (lógica da fase 6 suporta).
- BNLL da copa não aplicado com prova: rótulos do painel
  superior do DS colidiriam com as listas Nitro/Retro da tela
  única. Descrições de modo: no original são sprites
  assados (sem BMG); pt-BR próprio centralizado.

### Fog/luz fiéis (frente C)
- Fórmula GX exata: x=(8z−offset)/2^(10−slope); a antiga
  nunca ligava o fog em Rainbow (offset 800=100 unidades,
  satura ~164). Fog só em 5 pistas (censo STAG). Forcamento
  por modelo (curso/MapObj/kart/missão) conforme decompilação.
- Luz GX corrigida: DIF_AMB bit15 semeia a cor, NORMAL soma
  emissão+ambient por luz+diffuse+specular; censo dos 2.038
  materiais: poly_mode sempre 0, shininess sempre 0, specular
  só em boss_donketu. Toon/shadow/decal não existem na ROM.
- Limites: fog por vértice pré-textura (GS modula
  textura×vértice; DS é pós-textura por pixel); course_V sem
  forcamento separado; fade fog não implementado.

### Modelos de missão/chefes + cena Award (coordenador)
- 16 modelos `data/MissionRun/*.nsbmd` convertidos com
  animação NSBCA assada; desenhados no mundo da missão
  (moeda/gate/placa/chefes 501–509), fog desligado como no
  original. IA de chefe continua parcial (toque/dano da
  fase 6; movimento/HP originais não reproduzidos).
- Cerimônia carrega a cena Award (`c00`) e o troféu
  `T_<copa>_<a|b|c>` da copa, girando sobre o pódio. Câmera/
  roteiro originais da cerimônia e cena 3D dos créditos não
  reproduzidos.

### O que resta (não é 100% — ~97% honesto)
- Staff ghost não bit-exato (física local ≠ DS bit a bit).
- Fog pré-textura por vértice; course_V/fade fog.
- IA/movimento de chefes parcial; caixa de missão sem modelo.
- Cerimônia sem roteiro/câmera originais.
- Som/FPS no PCSX2/PS2 real só o teste do Rhuan confirma.

## Fase 8 (2026-12-20) — últimos detalhes

### Fog GS pós-textura, course_V, fade do trovão (frente A)
- Não era limite do GS: PRIM.FGE + FOGCOL + coeficiente F no
  XYZF2 aplicam fog **depois da textura**, como o GX. Vértice
  guarda só a densidade; F=255*(1-densidade/127). Alpha segue
  por vértice (GS não mistura alpha no fog). Subdivisão
  adaptativa (spread >14/127 e aresta >40 px, orçamento 1024
  tris extras/mesh_draw) aproxima o por-pixel: o F Gouraud não
  recalcula profundidade por pixel — limite provado do GS.
- course_V com forçamento separado automático (scene.c):
  Rainbow só `fog_bg` (1/4 materiais), céu não fogado inteiro.
- Fade fog = flash do trovão (race.c da decompilação): tabela
  achatada 72/127, cor preta, alpha 0, segura 72 updates, desce
  72→4 de 4 em 4 interpolando p/ o fog da pista; kart sem fog
  durante, fog=1 permanente no fim. Ligado no ITEM_EV_LIGHTNING.
- Custo: VRAM zero; DMA extra só nas 5 pistas com fog/fade.

### Chefes, caixa de missão, câmera Award (frente B)
- Bug real: chefe kind 7 tinha alvo forçado 1 (L2/L5/L6
  fechavam com 1 hit); agora alvo = count_limit da ROM
  (1,3,1,50,3,3,1). HP dos `.prm` (donketu 1, demais 3),
  IA WAIT/WALK/CHASE/HIT/DEFEATED com velocidades/ângulo/raio
  do `.prm`; donketu/ice só contam com boost, bomb/iwante/
  teresa contam item, teresa rouba/devolve 10 moedas.
  Aproximação documentada: sem path points, arremesso de
  bombas, crescimento do kuriking, segmentos da hanachan,
  mãos/slam do iwante, alpha da teresa, água do donketu.
- Contagem pendente exata kinds 1/5 (passo/8 frames,
  transfer>drop>count-up, drop de hit=5, timer teresa .prm).
- Caixa de missão OBJI 11 com modelo `model_itembox.mk2m`
  (box+question do MainRace.carc); `.prm` copiados p/ assets.
- Câmera Award: cadeia CAME do course_map.nkm do Award
  (`award/award_cam.mk2c`, 20 entries), B-spline exata,
  total 1.381 frames (ShouldEndAwardRace >0x564; antes 720
  inventados). Kind 5 é aproximação; strip só sinalizada;
  karts do pódio estáticos perto do centro (original dirige).

### Staff ghost, TT, descrições, BNLL (frente C)
- Medição 32 ghosts antes→depois: distância 33.075→50.574
  (+53%), checkpoints 272→378, drifts 225→590, boosts 10→162,
  **terminam 0/32 nos dois**. Causas corrigidas: ghost era bot
  (rubber-band/mini-turbo impossível), desalinhamento ~180f,
  sem rev/boost de largada, identidade física ignorada, grid
  GP em vez de spawn TT, sem 3 cogumelos, fórmulas de
  giro/drift inventadas, colisão punitiva, jump pad ausente.
- Bit-exato impossível sem portar a física/contato DS quase
  literal (ordem de update, arredondamentos fx12, push/hit
  velocity, deflexão, objetos, respawn): o ghost só guarda
  teclas; erro de 1% no raio de drift vira parede em milhares
  de frames. Harness de medição pronto p/ fase própria.
- TT do jogador: identidade física real, Baby Park 5 voltas,
  spawn KTPS, 3 cogumelos; bots com identidade por personagem.
- Descrições de modo: provado que **não há sprite original**
  (tela sem .bnll, bnll=NULL, células = título+botões+sombra);
  pt-BR é ajuda de tela única. Título SELECT MODE + sombra
  originais aplicados. BNLL das demais telas exige redesenho
  (layout 2 telas colide na tela única) — auditoria no menu.c.

### Verificação fase 8
- Build EE 0 warnings, ELF 583 KB stripped.
- 11 host tests OK (anim 71 checks, fase6 245, modes 194,
  items 2114, menu, ui 20, voice, pad, audio/font, scene, race).
- Conversor ponta a ponta ROM europeia: EXIT 0, falhas=0,
  32+6 pistas, 27 karts, 31 áudios, VRAM/SPU2 dentro.
- Não verificado aqui: boot/som/FPS/imagem no PCSX2/PS2 real.
- Percentual honesto: **~98%** (era ~97%). Resta: ghost
  bit-exato (física DS literal), fog por-pixel exato (GS
  Gouraud), roteiros internos dos chefes, karts dirigindo na
  cerimônia, BNLL com redesenho de tela.

## Fase 9 (2026-12-20) — reta final

### Staff ghost: física/contato DS (frente A)
Harness novo `tests/ghost_harness.c` (32 ghosts, assets reais):
distância 50.558 → **56.695 (+12,1%)**, checkpoints 1.594 →
1.708, boosts 126 → 409, **terminam 0/32** (honesto).
Fechado da decompilação: velocidade Y completa
(`AdvanceKartByVelocity`), parede só kinds 8/9/14/16/21,
contato original (bounce 0x4cd, hitVelocity com decay,
deflexão de heading, raio exato), turnAngle nasce do hop,
drift/giro (direção capturada no hop, carga no chão, giro no
ar 0x32), boost de painel = ITEM_BOOST. Experimentos fiéis
revertidos com medição (hitFactor contínuo −30%, drift termina
em contato, respawn kind 10/11, snap de chão, arredondamento
fx12) documentados no código. Jogador/bots sem regressão
(race_host_test: jogador 117,6s, bots na volta 3).
Resta p/ bit-exato: esfera 3D vs cápsula XZ, plataformas/
flippers, colisão MapObj, attractor, canhão, respawn KTPJ,
hitFactor completo, tilt quaternion, heading u16.

### Roteiros dos chefes (frente B) + PATH/POIT (coordenador)
Estados internos de bomb_king/hanachan/kuriking/iwante/
king_teresa/donketu da decompilação com números dos `.prm`:
anel de bombas e jump cycle do Bomb King, 4 segmentos da
Hanachan nas distâncias exatas, crescimento/arremesso do
Kuriking, 2 mãos com slam/repeats do Iwante, alpha/roubo da
Teresa (hit não conta HP — correção), água do Donketu.
Conversor grava PATH/POIT no MK2O v2 (40 missões com path;
POIT = CourseMapGroupEntry da decompilação) e o main alimenta
path/timer/balões/chão e desenha segmentos, mãos+sombra,
bombas (sombra circular), escala do Kuriking e alpha da
Teresa. Resta: raio de explosão aproximado, geometria de giro
aproximada, animações/sons por estado não ligados, água sem
KCL próprio (chão do boss, sem has_water).

### Cerimônia dirigindo, BNLL, fog (frente C)
Award é corrida CPU nos EPOI do curso Award (grafo EPAT real,
largada original, faixa por rank, 1.381 frames; host test com
c00.mk2r real: dist 708/677/695, vencedor celebrando).
BNLL aplicado onde cabe (recordes 4×8, TT, battle) e provado
com coordenadas onde não cabe (copa, stats, resultados, menu,
missões, opções, título, ghost). Fog: subdivisão por erro
Gouraud estimado + bisseção da aresta longa, mesmo orçamento;
resíduo ≤3,7/127 medido. Resta: cerimônia sem colisão/drift,
piloto animado só do jogador, fog Gouraud (limite GS).

### Verificação fase 9
- Build EE 0 warnings, ELF 611 KB stripped.
- 11 host tests OK (fase6 262, modes 194, items 2114, menu,
  ui 20, voice, pad, audio/font, scene, race, anim) + harness
  de ghost 0/32 dist 56.695.
- Conversor ponta a ponta ROM europeia: EXIT 0, falhas=0,
  32+6 pistas, 27 karts, 31 áudios, 75.263.418 B, VRAM/SPU2
  dentro dos limites.
- Não verificado aqui: boot/som/FPS/imagem no PCSX2/PS2 real.
- Percentual honesto: **~98,5%** (era ~98%). Não é 100%:
  ghost bit-exato é o item grande restante; demais são
  aproximações documentadas acima.

## Fase 10 (2026-12-20) — staff ghost e últimos resíduos

### Staff ghost: experimentos medidos (frente A) + dados GHO1 (frente D)
Baseline fase 9: 0/32, dist 56.695, cp 1.708, boosts 409.
Mantidos, um de cada vez: variant do KCL bits 5..7 (bug provado;
jump pad usava sempre variant 4), parede por esfera 3D (centro
pos+(raio+0x400)·up, push do ponto mais próximo), fator de
superfície congela no ar, bounce com atraso de 2 frames
(mPrevPrevHitVelocity), jump pad acelera no ar. Resultado:
**0/32, dist 55.463, cp 1.766, boosts 414, respawns −31,
colisões −14** (dist menor com cp maior = menos volta perdida).
Revertidos com medição: heading u16, chão por esfera, hitFactor
completo, respawn original, tilt, decremento de boost no fim do
frame, bounce de pouso, curva FX_Div — log completo no topo de
`src/race.c`. Jogador autopilot 118,0s sem regressão.
Conversor grava trailer **GHO1** no MK2R (params crus fx12 sem
truncamento >>4, CPOI com respawnSlot, KTPJ completo, KTPC,
OBJI com settings[8], PATH/POIT) com fallback p/ asset antigo;
**canhão (kind15→KTPC) e attractor (kind17, settings por cc)
ligados** e medidos. Params crus e respawn exato no slot foram
ligados, medidos e revertidos pela regra cp/boosts (cp 1.766 →
1.672–1.763): a aceleração truncada compensava outras
aproximações; dados ficam exportados p/ religar quando
tilt/esfera/contato estiverem exatos. Bloqueio restante não é
mais dado do conversor: é o estado inteiro DS (tilt quaternion,
esfera de chão, hitFactor e ordem de update juntos) + KCL dos
MapObj (não existe no NKM) p/ colisão/flipper/plataformas.

### Cerimônia, fog (frente B)
Drift da cerimônia conforme a decompilação (values[0] 1/2 esq.,
3/4 dir., 5 solta; sem carga no Award): 1 drift/kart no c00
real, 344–370 frames, turn_angle máx. 1,054 rad. Colisão
círculo XZ × parede KCL com raio do kartphysicalparam:
distância mínima à parede 0,11–0,31 → 0,50 exato. Pilotos
animados dos 3 do pódio (drivers/dNN, mapa {0,2,3,1} + face),
fallback E_* sem asset. Fog: estimador de erro mais denso,
limiar 1,5/127, aresta mín. 6px, mesmo orçamento — resíduo
medido 2,6 → **1,5/127**; Gouraud do GS continua aproximando o
por-pixel do DS, não igualando.

### Chefes: geometria, sons, palco (frentes B/C)
Leque do kuriking com rotação exata (i−n/2)·6371/65536 a raio
286720; boss_steer angular com teto anglePerCall/65536 (rampa
anglePerCallIncrement não modelada); raio de explosão extraído
(gItemKindBomb.mRadius 0x2e66 × crescimento 0x18006 = 4,35
unidades) unificado chefes/jogador (soma do raio do kart não
feita, documentado). **61 sons próprios dos chefes** (SSAR
0x20f–0x253 conferidos na decompilação, 61/61 soam na ROM
europeia) ligados aos eventos no main; tradeoff SPU2: +251.904 B
por arquivo de áudio, música desce um degrau em pistas longas
(SEQ74 14k→12k estéreo, folga 39.328 B). Água do donketu é
below-zero (pos.y<0), não KCL — ligado como no original.
**Palco MR_stage real**: spawn KTPS por missão no MK2O v3
(mr09/mr10/mr17/mr50/mr51 conferidos, chão 37,5 exato),
course_kind=3 carrega tracks/m0N com 1 kart; course_kind 1/2
seguem no fallback Figure-8. Animação por estado dos chefes:
bloqueio medido (4–11 NSBCA/chefe, 261–648 frames; SCENE_MAX_
ANIMS=8 e MISSION_MODEL_BUF=128 KB não comportam todas) —
frente própria com subconjunto/downsample ou buffer maior.

### Verificação fase 10
- Build EE 0 warnings, ELF híbrido PCSX2 + PS2 real/OPL,
  limites 32 MB / 4 MB VRAM / 2 MB SPU2, 640×448i 4:3 CRT.
- Host tests todos OK + ghost harness 0/32 dist 55.463
  cp 1.766 boosts 414 (asset novo) e fallback asset fase 9.
- Conversor ponta a ponta ROM europeia: EXIT 0, falhas=0,
  32+6 pistas, 27 karts, 31 áudios, 78.748.050 B, VRAM/SPU2
  dentro dos limites.
- Não verificado aqui: boot/som/FPS/imagem no PCSX2/PS2 real.
- Percentual honesto: **~98,7%** (era ~98,5%). Não é 100%:
  ghost bit-exato (estado inteiro DS), fog Gouraud, animação
  por estado dos chefes, BNLL com redesenho de tela.

## Fase 11 (2026-12-20) — estado DS conjunto, fog exato, chefes animados, BNLL redesenhado

### Staff ghost: estado DS conjunto (frente A)
Portado em conjunto conforme a decompilação: tilt/quaternion
(airTiltQuat, blend 0x14/frame até 0x1ec, 0x4cd em boost surface,
air-tilt por input vertical clamp ±0x157c), forward =
cross(row0, groundNormal) no chão / row2 no ar, turnedForward com
mTurnAngle (rotação 0x5d0 do painel kind19), groundFactor, eased
só em chão/contato, velocity = eased×scaled + push + prevPrevHit
+ pointMotion + attractor (cap 0xd000), esfera completa
CollideSphereWithCourse (push agregado max+min chão/parede, kind16
especial, lowestOffset, pointMotion XZ, hits cap 16, Pick por
maior bit), hitFactor todo frame de contato e ordem DS
(prevValues → motion → collision → orientation). Conjunto
completo **piorou** (dist 24.575, cp 1.653, drifts 146): uma vez
divergido p/ a parede, o clamp de hitFactor prende o ghost
(trace g001: hf 0,02–0,4 por centenas de frames) — no DS também
trava assim; a chave é não divergir, o que exige params fx12 sem
truncamento (D1), giro/heading exatos e respawn fiel (D2) juntos.
Ablações medidas uma a uma; **mantido**: tilt/quaternion/rows,
forward/groundFactor/turnedForward, drift nasce no motion (arma
em queda ≥5f, hop turnAngle), fila do bounce no início, ordem
motion→collision→orientation. Resultado nos 32 ghosts:
**0/32, dist 55.538, cp 1.766→1.815 (+49), boosts 414→430,
drifts 639→671** (respawns 67→91, offroad piora — registrado).
Esfera/hitFactor/boost-dec/drift-end-contact ficam atrás de
toggles =0 (`-DDS11_*`) p/ religar com D1/D2. Tilt do jogador
ligado no DualShock 2 (cima/baixo). Autopilot do race_host_test:
118,0s → 125,9s (agora drifta 3×; ablar drift-start/turnedForward
quebra ghosts e o jogador não termina — regressão de tempo do
piloto de teste calibrado p/ a física antiga, não de fidelidade;
registrado sem esconder).

### Fog: erro exato e split certo (frente B)
O resíduo real era maior que o 1,5/127 medido no t00 forçado: o
estimador amostrado subestimava até 1,74× e o split no meio 3D
caía a 98% da tela saturando o orçamento. Agora: erro Gouraud
**analítico exato** por aresta (nós da tabela GX + raiz da
derivada; subestima 0,00/127 contra amostragem densa), split na
aresta de maior erro no ponto de tela de maior desvio, sem
subdividir tri fora da tela/sliver, profundidade 16 com pilha
explícita. Nas 5 pistas com fog (câmeras nos EPOI): mansion
resíduo visível 65,1→**3,3/127** com subdiv média 1021→388 e DMA
máx 303→256 KB; rainbow 19,6→**2,6/127**, subdiv 116→33; old_choco
8,2→**1,5/127**; desert/mini_stage2 1,5/127. Limiar 1,0 testado e
piora (satura orçamento). Limite restante provado: tris visíveis
≤8 px²/aresta ≤6px + quantização do F u8 do GS (~0,25/127) +
Gouraud — teto do GS com DMA finito, não o por-pixel do DS.

### Chefes: animação por estado entregue (frente B + integração)
Runtime: `SCENE_MAX_ANIMS` 8→16, formato **s16 quantizado** de
deltas (24 B/nó/frame, erro rot ≤2,1e-5, trans ≤9,4e-5, desenho
≤0,0003 px do float; downsample medido e rejeitado, erro até
0,71), deltas zero-copy, mapa estado→NSBCA conferido nos índices
`*AnimationEntry` dos `.prm` × dict NSBCA (`scene_find_boss_anim`,
fallback "anim" p/ asset antigo). Conversor agora assa **todas**
as NSBCA dos modelos de missão com nome original em s16; main com
`MISSION_MODEL_BUF` 256 KiB (maior chefe bomb_king ~221 KiB;
128 KiB não cabia nem com passo 2: 132.688 > 131.072 B) e seleção
por script com reinício de fase, segmentos 600/601 idem.
**Regenerar assets é obrigatório** p/ animação por estado.

### BNLL: telas redesenhadas (frente C)
364 rótulos/46 arquivos reavaliados com coordenadas do asset:
em vez de testar BNLL sobre o layout existente, as telas foram
redesenhadas — BNLL literal (mapa DS→tela 2,104) em select_kart_s
inteiro (nome, stats idx 5..0, OK; 3 karts em faixa horizontal),
select_cup_m inteiro (nomes das 4 pistas, copas em grade 4×2
Nitro/Retro), nome da pista TT/VS; proporcional (painel 1,66) em
missões com **fluxo original em 2 passos** (fase → missão, chefe
no centro da grade 3×3; nota mostra estrelas/contagem em vez da
letra original — adaptação documentada). Total ~66 rótulos únicos
em 9 arquivos aplicados. Restantes 37 arquivos provados com
coordenadas no host test: colisão (title Records/Options sobre
press_a, Option_select com busca online, select_game Balloon/Shine
sobre grade/rodapé, results sem tempo por curso), sem dado no save
(Record_GP/VS, Keyboard), online/multiplayer/sem tela, posição
escondida fora da tela DS no original (não aplicar).

### Verificação fase 11
- Build EE 0 warnings, ELF híbrido PCSX2 + PS2 real/OPL, limites
  32 MB / 4 MB VRAM / 2 MB SPU2, 640×448i 4:3 CRT.
- 11 host tests todos OK (menu 92 checks, fase6 278, items 2115,
  modes 194, ui 20, anim/scene/race/pad/voice/audio-font) +
  ghost harness 0/32 dist 55.538 cp 1.815 boosts 430.
- Conversor ponta a ponta ROM europeia: EXIT 0, falhas=0,
  32+6 pistas, 27 karts, 31 áudios, 16 modelos de missão
  (bomb_king 226.168 B com todas as NSBCA s16), 78.748.050 B
  somados, VRAM/SPU2 dentro dos limites.
- Não verificado aqui: boot/som/FPS/imagem no PCSX2/PS2 real.
- Percentual honesto: **~98,9%** (era ~98,7%). Não é 100%:
  ghost bit-exato (0/32; esfera+hitFactor religáveis só com
  D1/D2+giro exato), fog Gouraud residual, BNLL online/sem
  dado/colisão provados, nota de missão em estrelas.

## Fase 12 (2026-12-20) — params/giro/respawn do ghost, nota de missão, fog no limite

### Staff ghost: conjunto exato portado e medido (frente A)
Portado atrás de toggles `DS12_*` (padrão 0): D1 params crus
fx12 sem truncamento (aninhamento mul12, painel/boost
×0x14cd piso 0x8800, forward speed completo, clamp
LimitKartForwardSpeedAndGetScaled), giro u16/volta (goal
zerando, hop 0x168, drift into/neutral, sinal do turnAngle
de contato corrigido), D2 respawn fiel (trigger kind10/11,
slot do checkpoint, espera 121f, drop KTPJ +2,5, sink),
timing de superfície, vertical fx12 e offset lateral de
spawn TT. Medido um a um nos 32 ghosts (assets fase 11):
baseline 0/32 dist 55.538 cp 1.815 boosts 430; D1 cp 1.763,
giro cp 1.753, respawn cp 1.758 resp 91→154, conjunto
completo cp 1.728, esfera+conjunto cp 1.636 — **o exato
parcial piora**, porque respawn/esfera só agem depois da
divergência e consomem frames da gravação; o gargalo é a
divergência inicial (fx modelo 16× mais grosso que o fx12
mundo, esfera float sobre KCL quantizado sem prisma DS,
turnAngle inicial aproximado, MapObj/flipper incompletos).
Pela regra cp/boosts, nenhum toggle exato foi ligado; a
única peça que melhora, `DS12_SPAWN` (offset lateral TT
0x800 mundo), foi **ligada**: cp 1.815→**1.844**, dist
55.995, boosts 423, resp 90. Harness sem defines reproduz
o baseline número a número; jogador sem regressão
(125,92s). Tabela completa no log de `src/race.c`.

### Nota de missão com letra original (frente B)
Escala 0–7 com piso 2 (pior nota **C**, D/E inalcancáveis):
score <0→C, 0–49→B, 50–69→A, 70–89→1★, 90–99→2★,
≥100→3★ (`ComputeMissionRecordValue`, cup_records.c;
letras `gMissionRunLVselGradeStrings`). Placa RANK original
(BNCL da ROM, já no bundle select2 — sem regenerar assets)
+ letra NFTR na seleção em 2 passos (nota da fase =
mínimo dos 9, com a particularidade original do buraco) e
no resultado com score (`menu_show_mission_result` ligado
no main). Bug corrigido: `mission.stars` era 0/1, agora
1/2/3. Save inalterado (grade−1). Resta: sprite de
resultado `race_goal_mr_m` não exportado pelo conversor
(usa a placa das telas de seleção), piscar de novo recorde
não reproduzido, cor da letra do layout próprio.

### Fog no limite medido do GS (frente C)
O gargalo era a aresta mínima de 6 px, não o limiar:
aresta mínima 3 px, profundidade 24 e limiar 1,1/127 com
reserva adaptativa → resíduo **1,1/127 nas 5 pistas de
fog** em corrida/intro/8 yaws/fade do trovão (antes
1,5–6,5/127 na mesma câmera), stop_budget=stop_depth=0,
subdiv máx 942/1024, DMA máx 291 KB. Limiar menor satura
e piora (0,75 → 10,1/127); speck ≤8 px² (erro até 47/127
em ≤8 px) tentado e revertido com medição. Restante
provado: 1,1/127 + speck + quantização do F u8 — teto do
GS com DMA finito, não o por-pixel do DS.

### Verificação fase 12
- Build EE 0 warnings, ELF híbrido PCSX2 + PS2 real/OPL,
  limites 32 MB / 4 MB VRAM / 2 MB SPU2, 640×448i 4:3 CRT.
- 11 host tests todos OK (menu 100 checks, fase6 283,
  items 2115, modes 194, ui 20, anim/scene/race/pad/voice/
  audio-font) + ghost harness 0/32 dist 55.995 cp 1.844
  boosts 423.
- Conversor ponta a ponta ROM europeia: ver relatório da
  entrega (EXIT/falhas no log da fase).
- Não verificado aqui: boot/som/FPS/imagem no PCSX2/PS2 real.
- Percentual honesto: **~99%** (era ~98,9%). Não é 100%:
  ghost bit-exato (0/32; conjunto exato parcial piora com
  prova), fog Gouraud residual 1,1/127 + speck, BNLL
  online/sem dado/colisão provados, sprite de resultado de
  missão não exportado.

## Fase 13 (2026-12-20) — base numérica DS do ghost, sprite de resultado, piscar de recorde, ISO de um clique

### Staff ghost: base numérica construída e medida (frente A)
Construída atrás de toggles `DS13_*` (padrão 0, baseline da
fase 12 reproduzido bit a bit: 0/32, dist 55.995, cp 1.844,
drifts 672, boosts 423): posição/velocidade fx12 mundo
(`pos_x`/`vel_x`, integração sem perder resto, push de
parede/esfera acumulando fração), centro da esfera de parede
e query de chão no XZ preciso, offset TT sem truncar,
turnAngle inicial do drift exato (`hopStartForward` × row2
projetado no `hopStartUp`) e `CollideSphereWithCourse`
inteiro de `ITCM/sphere_collision.c` com **prisma KCL
reconstruído** dos triângulos exportados (normais de borda
`cross(aresta, normal)` + `third_offset` no loader/mirror).
Medido um passo de cada vez nos 32 ghosts: subpixel
cp 1.844→1.723 (dist/boosts sobem), +wallcenter/spawnx
cp 1.728/1.729, turnAngle sozinho cp 1.817, conjunto DS12
sobre a base cp 1.742, esfera+prisma cp 1.599–1.615 —
**cp cai em todas as combinações** e o jogador autopilot
regrediu 125,92s→129,55s com a base ligada. Pela regra
cp/boosts + jogador, **nada ligou por padrão**; a base
existe e está medida, religável. Bloqueio restante com
prova: vértices KCL/spawn ainda são modelo quantizado
(`<<4` na reconstrução) — exportar vértices/spawn fx12
mundo crus e normais de borda originais do KCL no
conversor; tilt/forward em float; ordem goal-antes-do-drift;
MapObj/flipper sem alcance mensurável (flipper id425 só em
t06, ghost nunca chega).

### Sprite de resultado de missão + piscar de recorde (frente B)
`race_goal_mr_m` achado na ROM europeia (NCER em
`Race_mr_us.carc`, NCGR/NCLR em `Race_mr.carc`, pareamento
invertido): 8 células, célula = 7−grade (0=3★ … 5=C, 6=D,
7=E), cores exatas. Conversor exporta `goal_mr00..07` nos
bundles hud (494 imagens) e result (43, + `new_record00`);
total UI 1.407 imagens, 0 avisos. Resultado de missão
desenha o sprite na âncora/slide originais
(`DrawRaceGoalMMissionRun`: entrada cosseno 20 frames),
fallback placa RANK com asset antigo. Piscar reproduzido
nas três formas da decompilação: nota da missão some 4 a
cada 12 frames (30–93) só se melhorou a nota salva (1ª vez
não pisca); TT tempos ciclam branco→amarelo→vermelho→
amarelo a cada 4 frames; linha Best Lap some 8 a cada 24,
cabeçalho NEW RECORD firme. Tela de recordes do menu não
pisca no original — nada aplicado lá. **Regenerar assets é
obrigatório** p/ o sprite (sem regenerar nada quebra).

### ISO nativa de um clique (frente C)
`tools/empacotar_iso.py` reescrito: o da fase 3 só
empacotava 5 arquivos planos; assets atuais são 369
arquivos em 8 subpastas com nomes que não cabem em 8.3.
Agora ISO9660 nível 2 + Joliet recursivo (primária em
maiúsculas, como o runtime tenta em `cdrom0:\ASSETS\`;
runtime também converte `/`→`\` no cdrom0), `SYSTEM.CNF`
`BOOT2 = cdrom0:\SLUS_989.99;1`, ELF como `SLUS_989.99`,
fora só preview/relatório de PC. `gerar_iso.bat`/`.sh`:
dois cliques após `gerar_assets` → `mkds-ps2.iso` ao lado
(PCSX2: Iniciar disco; OPL: pasta `DVD`). Teste com
assets reais: ISO 93.900.800 B, 366 arquivos, releitura
independente com sha256 nas duas árvores
(`tests/iso_host_test.py`); ISO de teste apagada, nunca
entregue (assets são do usuário). Não testada em
PCSX2/PS2 real aqui — boot/leitura é o teste do Rhuan.

### Verificação fase 13
- Build EE completo 0 warnings, ELF 660.692 B stripped,
  híbrido PCSX2 + PS2 real/OPL, limites 32 MB / 4 MB VRAM /
  2 MB SPU2, 640×448i 4:3 CRT.
- 11 host tests todos OK (menu 114 checks, ui 24, fase6
  283, items 2115, modes 194, anim/scene/race/pad/voice/
  audio-font) + ghost harness 0/32 cp 1.844 (baseline) +
  iso_host_test sintético OK.
- Conversor ponta a ponta ROM europeia: EXIT 0, falhas=0,
  32+6 pistas, 27 karts, 31 áudios, UI 1.407 imagens,
  VRAM/SPU2 dentro dos limites.
- Não verificado aqui: boot/som/FPS/imagem no PCSX2/PS2
  real, ISO bootando.
- Percentual honesto: **~99,2%** (era ~99%). Não é 100%:
  ghost bit-exato (0/32; base DS medida mas não ligada),
  fog Gouraud residual 1,1/127 + speck, BNLL online/sem
  dado/colisão provados.

## Fase 14 frente B — auditoria de documentação + rótulos de stats originais

Auditoria README/ROADMAP/este documento contra o estado fase 13
(ISO de um clique, sprite `race_goal_mr_m`, piscar de recorde,
~99,2% — consistentes nos três e no código: `goal_mr00..07` em
`menu.c`, blink 30–93/12 e ciclo TT em `menu.h`, ELF 660.692 B,
assets 369 arquivos → ISO 366 com SYSTEM.CNF/SLUS). Divergências
factuais corrigidas: README dizia "a fase 3.7 é a atual", o
"COMO TESTAR" descrevia a fase 3 (4 arquivos soltos, menu só de
cilindrada, START reiniciando, item só cogumelo/casco) e a
estrutura/números sem marca de histórico; ROADMAP mantinha as
fases 4/5/6 como futuras (ISO/title.cfg/IRX já entregues);
este documento tinha título/tabela/divergências do snapshot da
fase 5 (NSBCA "não convertido", 1.390 imagens) como se atuais.

Resíduo pequeno implementado (fora de física/conversor): os
rótulos de stats das telas de personagem/kart eram texto pt-BR
próprio ("Velocidade/Aceleracao/...") desenhado nas posições
BNLL `select_kart_s`, mas o texto original existe no asset
desde a fase 6B — BMG `kart_select` índices 0..5 = SPEED/
ACCELERATION/WEIGHT/HANDLING/DRIFT/ITEMS, conferidos no
`font.mk2f` dos assets fase 13. `menu_stat_label(i)` lê o BMG
da ROM (fallback embutido com o mesmo texto, sem regenerar
assets); escala do rótulo na tela de kart 0,55→0,5 porque
"ACCELERATION" tem 114 px DS de advance NFTR e a 0,55
terminaria em x190 encostando na barra (a 0,5 termina x179).
Verificado: menu_host_test 114→117 checks (rótulos 0..5, fora
de faixa NULL, desenho das duas telas sem pt-BR), leitura
ponta a ponta do `font.mk2f` real da fase 13, `menu.c`
compilando no gcc EE com 0 warnings (build completo não rodado
nesta frente p/ não pegar o `race.c` da frente A no meio).

Não implementado, com prova: (1) valores das barras de stats
continuam aproximação de tabela pública 0..100 — a derivação
original a partir do `kartphysicalparam` não está na
decompilação disponível (`select_kart_data.c` não calcula
barras; struct em `kart_drift.h` sem campo de exibição), então
trocar por fórmula chutada seria inventar fidelidade;
(2) speck do fog ≤8 px² e BNLL restante já têm prova de teto/
colisão/sem dado nas fases 11–12 — nada novo aplicável sem
redesenho ou risco. Percentual inalterado: **~99,2%**.

## Fase 14 (2026-12-20) — FX14 fx12 cru, boot/som/carga/visual do teste do Rhuan

### Conversor fx12 cru + religação (frentes A + integração)
Trailer **FX14** após o GHO1: KCLPOS/KCLNRM/KCLPRI/KTPSX/
KTPJR/CPOIR crus fx12 mundo byte a byte da ROM (52 pistas
conferidas contra KCL/NKM, prefixo idêntico ao fase 13;
FX14 soma 1.849.216 B nas 52). Loader com fallback total,
mapeamento tri→prisma na ordem/critério do conversor,
`raw_v` fx12 mundo (mapeamento edge a/b/c e
third_offset==length conferidos: erro de normal <0,001).
Toggles `DS14_PRISMRAW/GROUNDRAW/SPAWNRAW` religam a base
DS13 sobre o cru; medido nos 32 ghosts (baseline intacto
com toggles desligados e asset antigo: cp 1.844):
SUB+SPAWNRAW cp 1.723; +WC+G+GROUNDRAW cp 1.715 (offroad
53.849→47.324); SPHERE+PRISM+PRISMRAW cp 1.599→1.618 e
ar 41.601→34.383 (dado certo); conjunto completo cru
cp 1.598–1.629. **Nada ligou por padrão**: o bloqueio de
dado fechou, o restante é divergência de estado que as
compensações mascaram. Conversor agora mostra
**porcentagem por etapa** (pedido do Rhuan).

### Boot sem travar/fechar, som, carga, visual (frentes C/D/E/F)
Teste do Rhuan na fase 13: emulador fechava ao abrir, sem
som, carga lenta ao selecionar pista, tela vermelha/azul
inventada. Causas e correções: (1) boot pré-carregava uma
corrida inteira (~3,3 MB + VRAM) antes do título → título
primeiro, etapa nomeada antes de cada espera, MC com
timeout 3 s, `RACE_BUF_SIZE` 128→256 KB (mk2r FX14 máx.
158.872 B), guardas de NULL; causa raiz do fechamento não
provada sem log dele — removido do boot tudo que podia
travar/derrubar, foto nomeia a etapa se parar. (2) ISO sem
`audsrv.irx` abria muda → ISO leva `AUDSRV.IRX`, rota
cdrom0 no áudio, tetos por rota (21 s→10 s), diag honesto
na largada, stacks de thread separadas (extra×reload),
`gerar_assets` copia o IRX p/ `assets/`. (3) Carga:
pasta fixada, aparelho do ELF primeiro, MAIÚSCULO só no
cdrom, cache de conteúdo ≤2 MB + cache negativo (2ª
corrida: 22→1 sonda, 21 cache hits), progresso real por
arquivo na tela. (4) Visual: tela de carregando = xadrez
azul original (`back_s` da ROM, 0 px vermelhos no render
host), cabeçalho de menu sem faixa vermelha, tint da
fonte NFTR sem saturação ×2, textura branca a 100%,
filtro nearest igual ao DS, rótulos de stats originais
do BMG. Restante visual documentado: luz do kart quase
preta na corrida (setup GX real), VRAM apertada, aspecto
6,7%, alpha/Z — foto da corrida confirma.

### Verificação fase 14
- Build EE completo **0 warnings**, ELF 672.980 B stripped,
  híbrido PCSX2 + PS2 real/OPL, limites respeitados.
- 11 host tests todos OK (menu 117, ui 25, fase6 283,
  items 2115, modes 194, anim/scene/race/pad/voice/
  audio-font) + ghost harness 0/32 cp 1.844 + iso test.
- Conversor ponta a ponta ROM europeia: **EXIT 0,
  falhas=0**, 32+6 pistas, 27 karts, 31 áudios,
  80.597.266 B somados, VRAM/SPU2 dentro dos limites.
- Não verificado aqui: boot/som/FPS/imagem no PCSX2/PS2
  real do Rhuan — é o um teste dele, com foto nomeando a
  etapa/diag se algo parar.
- Percentual honesto: **~99,2%**. Não é 100%: ghost
  bit-exato (0/32), fog Gouraud residual, BNLL provados,
  luz do kart/aspecto aguardando foto.

### Fase 15 — PS2 real/ISO leve, VRAM sem lixo, ghost cp 1.852
Feedback do Rhuan no PS2 real (ISO): leitura pesada,
visual bugado (versão 13/14 e foto pendentes). Causas
medidas: (1) áudio tentava host: primeiro mesmo no boot
ISO — watchdog podia abandonar a rota 1 sem tentar
cdrom0:\AUDSRV.IRX; agora aparelho do boot primeiro.
(2) Miss sondava todos os aparelhos; trava de aparelho
após 1º acerto. (3) ISO fora da ordem de leitura
(fonte/menu a 85-90 MiB): extents em ordem de leitura,
pista+áudio colados, exclui duplicatas não lidas;
seek simulado 527→226 MiB (-57%), 90,10 MiB/365 arq.
(4) Progresso flip/arquivo ~21/corrida → a cada 4 arq.
ou 384 KB (~5). (5) VRAM sem guarda: gsKit_vram_alloc
overflow retorna 0 e textura amostrava o framebuffer
(lixo); agora branca/não desenha + printf nomeado
(scene/ui/font/mesh). Tradeoff: assets divididos entre
aparelhos não juntam após 1º acerto; overflow degrada,
não cria VRAM — eviction/512x448 só com foto.
Ghost: DS11_SLOPE sem limiar 0xcd ligou (cp 1844→1852,
dist 56211, drifts 674, boosts 423, coll 437, resp 91;
jogador autopilot idêntico 125,92s). ~40 hipóteses
DS15_* medidas/revertidas atrás de toggle. Painel 40f
cp 1873 rejeitado: original é 60f (decompilação).
0/32 terminam. Percentual honesto ~99,3%.

### Fase 15 (cont.) — vídeos fase14: menus/música/corrida
Texto fantasma: CLUT NFTR alpha indice*128/255 (max
4%) -> *128/15. Borda azul = clear 0x5EB4E8 fora da
area DS; fundo original full-bleed, titulo 571x400
4:3 exato. SELECT GAME paineis, CHARACTER icones
42px sem sobrepor, preview segue cursor. Trava kart:
vram_reset por tela de menu + preview falho nao
recarrega/frame. Musica titulo SEQ_0 a000, menu SEQ_1
a001 (33 audios), volume opcao ao vivo, roleta nome
truncado 16B. Corrida: OBJI 101=caixa, 201=grupo,
314=CrossTree1 (arvores desenhavam nas caixas: 15
placas na pista); 29 MapObj exatos, caixas 101/201
modelo box+question respawn 128f, IPOI e rota IA.
Camera chase easing 0,07 FOV 60,4. IA waypoint por
projecao (6/7 bots terminam, nenhum preso). HUD safe
area por origem real. Sombra kart alpha 13/31.
Ghost cp1852 preservado. Percentual ~99,4%.

### Fase 16 — todas as pistas 38/38, EPAT, MapObj animados, flyover
Rhuan: "SO A PISTA DO FIGURE 8 FUNCIONA". Causa: t00 unica
com fallback p/ raiz; outras dependem de subpastas e o erro
era mudo (menu redesenhava por cima). assets.c: variantes
achatado/aninhado/cdrom0;1, assets_last_missing nomeando
arquivo, erro esperando jogador, aviso no boot. Novo
tracks_host_test pista a pista (150s, jogador com IA real
sem teleporte, gate bots fecham volta): corrida+arena
38/38, extras 14/14. Correcoes: EPAT real exportado
(EPA1 apos FX14, CourseMapRoute 12B, sorteio uniforme de
ramo do original, fallback heuristica), rota EPOI/CPOI,
canhao kind15, anti-trava por deslocamento, IA arena
(rubber-band sem CPOI colapsava; persegue caixa/oponente),
up_buf 1150000 (4 pistas sem musica), RACE_MAX_EPOI 512.
Deck ponte t20: normais KCL terminam em tri_o+16 (3 ultimas
no registro dummy); conversor descartava 129 tris reais nas
52 pistas. Audio: flyover SEQ8/9/10/13/14, opcoes SEQ4,
recordes SEQ6, volta final SEQ62 + pista a 117% pitch
(DS so tempo; sample sobe altura junto). MapObj animados/
especiais 29 kinds/128 instancias (NSBCA/TP/TA/MA assados,
procedural rotary/pendulum/bridge/dram/flipper/water);
path/IA/colisao de kinds moveis ainda nao. Ghost 0/32
cp1817 com colisao fiel (1884 antes com tris faltando).
Percentual honesto ~99,5%.

### Fase 17 (frente fog/BNLL/upload intro) — vies minimax, troca antecipada
Fog: vies minimax por triangulo no F do GS (mesh_fog_tri_bias,
mesh.c): extremos com sinal do erro Gouraud nas arestas,
delta=(emax+emin)/2 somado as densidades emitidas (vertices
nao compartilhados na lista, sem tri/DMA extra; delta limitado
p/ nao saturar [0,127]; alpha segue a densidade exata).
Limiar de subdivisao 1,1 -> 0,6/127 pos-vies. Medido nas 5
pistas com fog (assets fase 16, views EPOI corrida/intro/8
yaws, sonda host): residuo 1,1 -> 0,6/127 nas 5, custo ~igual
-- mansion subdiv media 443->434/max 902->877, DMA media
127->126 KB; desert 13->10, rainbow 35->39, old_choco 61->64,
mini_stage2 232->235 subdiv media, DMA media dentro de
+-0,5 KB; varreduras de aresta/view neutras (mansion
3013->2971, demais +33..123), stop_budget=stop_depth=0.
Resta: 0,6/127 + speck <=8 px2 (vies tambem se aplica, nao
medido -- stats excluem) + quantizacao do F u8 (~0,25/127).
Nao e' o por-pixel do DS; e' o Gouraud do GS centrado.
Upload intro: troca flyover->pista antecipada do fim da
intro p/ o frame 120 (main.c), so com flyover ja residente
(audio_ready); sem isso, comportamento fase 16 intacto. O
upload pista (~1,2-1,5 MB) + vozes (~0,3-0,5 MB) comeca 1 s
antes da contagem (2 s ate o bip de 120, 4 s ate o GO,
contra 1 s/3 s). Seguro por leitura: swap zera flyover_active
(sem troca dupla no skip/fim), want_music so da play em
ST_RACE (musica da pista nao entra na intro; corta o flyover
2 s em vez de 3 s, ja cortado dos ~10,6/4,2 s da SEQ), skip
antes do frame 120 troca na transicao como antes. Nao
verificado em hardware: taxa real do RPC audsrv no PS2 do
Rhuan segue desconhecida -- a antecipacao so aumenta a
margem, nao prova que 4 s bastam no pior caso.
BNLL: inventario conferido no font.mk2f fase 16 -- 364
rotulos/46 arquivos, 9 arquivos aplicados, 37 restantes
todos nas categorias provadas da auditoria em menu.c
(colisao/sem dado no save/online/sem tela/posicao escondida).
Nada novo aplicavel fielmente: ending_thanks_01 caberia
geometricamente nos creditos ((128,23)->(320,70)) mas o
momento original nao esta na decompilacao disponivel.
Verificacao: scene_host_test (checks novos do vies: erro
14,5->residuo 7,2 no tri moderado, plano delta 0, sem
saturar) + menu/audio_font/voice host tests OK; main.c e
mesh.c compilando no gcc EE (so warning pre-existente do
header gsKit com -Wextra). Build completo/pacote: integracao.

### Fase 17 (frente MapObj moveis/colisao + excecao EPAT)

Movimento por path/IA e colisao kart x MapObj implementados em
`src/race.c` (estado em `Race.mapobj[]` por OBJI + 5 pools fixos:
basabasa 32, teresa 40, cuspe 8, NsKiller2 4, fireball do sol
16; sem malloc/frame, RNG proprio). GroupFollower da
decompilacao: Bezier cubica por segmento PATH/POIT (bend pelas
direcoes vizinhas, curveLength/inverso), ping-pong ou wrap,
WithSpeeds (velocidade por entry). Kinds com logica: veiculos
405/410/412 (+hop star/killer), kuribo 401 (ciclo 40, smash),
rock 402/433 (WithSpeeds, bounce, escala crescente), dossun 403
(estados wait/follow/hover/drop/accel/slide), koopa_block 202
(plataforma), wanwan 421 path e 406 chain (roam/lunge/pullback),
bound/cream/berry 424/436/437, burner 420 (ciclo on/off), crab
428, sanbo 434 (scatter/regrow), iron ball 432/435 (volta alvo,
values 0/1/2/3/10/11/>=100), move_tree 419, airship 344,
bakubaku 316, ns_killer 417->418, sun 429->430, fireball2 431,
choropu 409, pukupuku 411, sman 413, ob_pakkun 422/earthen_pipe
303 (pushed), cover/poo 423, bubble 408, basabasa 416/kanoke
414->415, teresa 317->315, pakkun 426->427, kamome 313 (hipotese
documentada: curva speed settings[0]% de 0x3000, sem colisao),
woodbox 103 (quebra; item nao solta -- sem API de spawn),
rotary/bridge/pendulum/second_hand/flipper 203-209/425 (angulos
procedurais + colisao), item box 201 movel (bob global, pickup e
desenho pela posicao do estado) e 101 com +0xc000. Desenho do
estado no main (`SCENE_MAPOBJ_STATE`, partes: pneus, topo do
sman, cover/poo/hole, pakkun body/mouth/head, wanwan+corrente+
poste, pecas do sanbo, elementos do fireball2, pools; billboard
Y e alpha por instancia). Shine/balloon 105/107 so desenho do
estado (logica Battle segue em modes.c).

Dado que faltava no asset: `MapObj/grpconf.tbl` (shape/extents).
Conversor ganhou trailer GRP1 (133 linhas x 16B cruas do
MainRace.carc, apos EPA1; falha vira trailer vazio) e o loader
aceita GRP1 apos EPA1 ou direto apos FX14, ignorando invalido.
Asset antigo (fase 16) cai p/ tabela KindData por kind em
race.c: movimento e colisao funcionam sem regenerar; com GRP1
shapeKind!=0 sobrescreve shape/extents como no original.

Colisao: esfera/cilindro/caixa rodada (yaw)/custom por kind
(veiculo caixa, bound cilindro, cover, fireball2 aneis,
flipper caixa, pendulum esfera, second_hand caixa, plataformas
koopa/rotary/bridge por topo+arrasto), push-out hi+lo com Y>=0,
respostas por kind/efeito (normal/star/boo intangivel/killer),
first-response so na entrada do contato (latch por kart),
callbacks smash/reset/slide/flung/scatter/pushed/bounce/quebra,
spin/flip via spin_timer, hit_factor, push por posStep via
hit_vel, score_mapobj so jogador nos handlers que giram.
Objetos se movem na contagem; colisao so apos o GO.

Excecao EPAT provada e tratada: Killer forca a 1a opcao de ramo
sem consumir ai_rng (`epoi_advance` com bullet_timer>0); award
`scene_award_next_link` (next = rank) conferido link a link
contra o EPA1 exportado do c00 (5 rotas, 120 EPOI, 3 ranks).

Verificacao: novo `tests/mapobj_host_test.c` (movimento real em
14 casos pista/kind, deslocamentos 8,6-375 unid. modelo em 60 s;
colisao kuribo spin+score; award x EPA1; Killer forcando 1a
opcao em t01; GRP1 com assets regenerados em scratch da ROM
local: 133 linhas, 24/25 objetos da t07 com shape) OK;
tracks_host_test 150 s nos assets fase 16: corrida+arena 38/38,
extras 14/14 (sem regressao; t07 exigiu corrigir prog_step do
follower p/ mul12 e latch de contato); race/scene/items/modes
host tests OK; build EE completo (make) OK, sem pacote/zip.

Limites honestos: sem sombras de MapObj; sem item x MapObj;
plataformas por topo+arrasto (nao a CollisionData completa);
flipper/pendulum/second_hand aproximados; teresa/kamome so
visuais; woodbox nao solta item; cogumelo do kuribo omitido;
TA/WiFi nao modelado (flag global desligada); respostas por
kind transcritas dos valores provados, nao da tabela completa
por centena; nao verificado no PS2 real/PCSX2 do Rhuan.
