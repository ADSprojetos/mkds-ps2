# Fidelidade UI — gráficos originais de menu/HUD (fase 5, frente A)

O Rhuan apontou que os menus da fase 4 (primitivas + FontM inventadas)
"não tá nada fiel ao DS original". Esta frente extrai os gráficos 2D
**originais** da ROM europeia dele e entrega o runtime p/ desenhá-los.
Nada Nintendo vai no pacote: os `.mk2u` são gerados no PC do usuário,
da ROM dele, junto com o resto dos assets (`gerar_assets`).

## Como gerar e validar

```sh
python3 tools/extrator/converter.py "Mario Kart DS (Europe).nds" --saida assets
#   -> assets/ui/*.mk2u (12 bundles) + assets/ui/ui_manifest.json
#      + chaves ui.NNN.* no manifest.txt
python3 tools/extrator/ui_assets.py ROM --saida assets --preview-dir /tmp/ui
#   -> só a UI, com folhas de contato PNG por bundle
python3 tools/extrator/validar_ui.py assets --preview-dir /tmp/telas
#   -> relê os .mk2u, valida estrutura, decodifica de volta e gera
#      as telas compostas de conferência (tela_titulo.png etc.)
gcc -Wall -Wextra -Itests/shim -Iinclude tests/ui_host_test.c \
    src/ui_assets.c -o /tmp/ui_host_test && /tmp/ui_host_test
```

## O que foi decodificado (formatos Nitro 2D)

| formato | uso | notas validadas na ROM europeia |
|---|---|---|
| NCGR `RGCN/RAHC` | tiles 8×8 | depth 3 = 4bpp, 4 = 8bpp (título) |
| NCLR `RLCN/TTLP` | paletas BGR555 | 256 entradas; 4bpp usa 16 paletas de 16 |
| NSCR `RCSN/NRCS` | tilemap BG | tile/flipX/flipY/paleta; cor 0 = transparente |
| NCER `RECN/KBEC` | células OBJ (OAMs) | mapping 0 = tiles 1D; **mapping 4 = tiles 2D stride 32** (race_m/race_s/emblem — sem isso ícone de item sai embaralhado) |
| BNCL `JNCL` | layout de botões | (x, y, célula), coordenada s12 + flags no nibble alto |
| BNLL `JNLL` | rótulos de texto | **não decodificado** (ver divergências) |

Pareamento validado renderizando: o `.carc` sem sufixo guarda o comum
(paletas `_o`/`_b`, NCER, fundos) e o `_us` guarda o texto em inglês
(NCGR das células, NSCR). Exemplos que só fecham assim:

- título = `Title_us/title_m1` (logo) **sobre** `Title/title_m2` (arte
  do Mario), mesma paleta 8bpp; `title_true_*` = variante com todos
  os personagens (pós-desbloqueio);
- picture de copa: tile 0 é o vazio e os dados começam no tile 1
  (maior tile referenciado = nº de tiles dos dados);
- `race_m_logo.NSCR` usa os tiles OBJ `race_m_o.NCGR` como BG (com
  `race_m_b` sai todo transparente);
- nome da copa nos resultados usa a paleta `select_cup_m_o` (com
  `results_gp_m_o` sai silhueta preta).

Cada imagem guarda **origem em pixels DS**: célula OBJ = canto em
relação à âncora da célula; fundo BG = canto do recorte opaco na tela
256×192. Todas as 1390 imagens saíram com **cores exatas** (sem
quantização com perda: paleta DS ≤ 256 cores por construção).

## Bundles gerados (medido na ROM europeia do Rhuan)

| bundle | imagens | layouts | arquivo | VRAM se tudo subir* |
|---|---:|---:|---:|---:|
| `ui/title.mk2u` | 27 | 15 | 247.968 B | 245.696 B |
| `ui/menu.mk2u` | 42 | 15 | 387.744 B | 384.512 B |
| `ui/engine.mk2u` | 38 | 11 | 634.784 B | 631.936 B |
| `ui/char.mk2u` | 173 | 153 | 342.976 B | 326.944 B |
| `ui/kart.mk2u` | 117 | 55 | 150.368 B | 141.056 B |
| `ui/cup.mk2u` | 101 | 73 | 746.976 B | 738.112 B |
| `ui/select2.mk2u` | 86 | 0 | 337.024 B | 331.456 B |
| `ui/hud.mk2u` | 486 | 0 | 602.176 B | 571.008 B |
| `ui/record.mk2u` | 84 | 12 | 369.152 B | 363.328 B |
| `ui/option.mk2u` | 44 | 12 | 107.200 B | 103.936 B |
| `ui/emblem.mk2u` | 158 | 0 | 313.440 B | 303.264 B |
| `ui/result.mk2u` | 34 | 21 | 175.904 B | 172.992 B |

\* O runtime faz **upload lazy** (só sobe o que desenha), então o uso
real por tela é bem menor — medido nas telas compostas de conferência:
título (arte+fundo+3 botões+press) 147.712 B; modo 87.360 B; motor
143.424 B; copa 63.552 B; personagem 29.568 B; kart 68.288 B;
**pré-carga da caixa de item (21 imagens `item*`) só 16.704 B** —
roleta sem lag, é só chamar `ui_assets_preupload(gs,&hud,"item")` no
load da corrida. Menu tem ~1,3 MB livres de VRAM: folga grande.

Formato MK2U v1: documentado no cabeçalho de
`tools/extrator/ui_assets.py` e espelhado em `include/ui_assets.h`
(header 64 B, imagem 64 B, layout 32 B, dados PSMT8/PSMT4/CT32 com
CLUT CSM1 já swizzlada, mesma convenção do MK2M/`scene.c`).

## Tela a tela: original × imitação

Conferência visual feita tela a tela com previews compostos
(`validar_ui.py --preview-dir`): título, modo, motor, copa,
personagem, kart, recordes, opções, resultados e caixa de item —
todas com arte/botões/texto **originais** (texto já vem assado nos
sprites em inglês, como no `_us` da ROM europeia).

| tela | asset original extraído | o que continua imitação/adaptação e por quê |
|---|---|---|
| Título | arte+logo (`title_top`, `title_true_top`), fundo xadrez, botões SINGLE/MULTIPLAYER/WFC on/off, "PRESS THE A BUTTON" (3 cores) | tela única: arte e botões dividem o 4:3 (no DS são 2 telas); "press A" vira START no DualShock; WFC/multiplayer são só visual (offline) |
| Principal/modo | fundo geral `back_m/back_s`, SELECT GAME single/multi, botões GP/TT/VS/BATTLE/MISSIONS on/off, VS/BALLOON/SHINE | descrição do modo (tela de cima no DS) é texto dinâmico — FontM ou texto próprio; cursor/seleção é lógica do menu.c |
| Cilindrada | SELECT CLASS, 50/100/150/Mirror (rótulos + botões grandes com cogumelos), louros | grade 2×2 da tela de baixo adaptada p/ tela única |
| Personagem | SELECT CHARACTER, nomes dos 12, ícones grandes/médios (13 c/ Shy Guy), mini-ícones e dígitos do painel, fundos etc | preview 3D do personagem/kart continua o modelo convertido (já existia); grade/cursor é do menu.c |
| Kart | fundo de stats, setas/células de seleção, ícones dos 36 karts (3 paletas A/B/C) | barras de stats são desenho dinâmico sobre o fundo original |
| Copa | SELECT CUP, painel, nomes das 8 copas, marcas, troféus, RANK, **pictures das 32 pistas** (80×88, encaixam na janela do painel) | nomes das 4 pistas nas barras ciano são texto dinâmico (BNLL não decodificado) |
| Batalha/missão/TT | fundos e botões de seleção de arena/nível/missão, ícone de chefe, topo do Time Trials, ghost | listas dinâmicas (tempos, nomes) em FontM |
| Intro/corrida (HUD) | **caixa de item fiel**: moldura 38×38, variantes azul/vermelha, ícones dos 18 itens 32×32, posição 1st–8th, LAP + dígitos + /3 /5, dígitos de tempo, células race_s (minimapa/ícones), pause/logo/goal, choices, start GP/batalha, new record | contagem 3-2-1/GO e LAP FINAL são modelos 3D NSBMD (`count/start/goal/lap_count`) — não extraídos nesta frente; minimapa: traçado vem do EPOI (já existia), ícones race_s estão no bundle; tempo/posição dinâmicos usam os dígitos originais ou FontM |
| Resultados | fundo GP, CONGRATULATIONS!/TRY FOR A TROPHY, RANK ★/A–E, posições, nome da copa | pódio/cerimônia 3D (Result.carc T_*) fora do escopo; tabela de pontos é texto dinâmico |
| Recordes | RECORDS, botões GP/TT/FRIENDS, telas GP/TT/VS/all, troféus | valores (tempos/troféus por copa) dinâmicos |
| Opções | OPTIONS, SETTINGS/EDIT/ERASE DATA, telas de seleção/emblema | valores das opções dinâmicos |
| Emblema | fundos, ferramentas, template, células do editor (129+24) | pintura/cursor é lógica existente do menu.c; câmera do emblema (DSi) não se aplica |

## Caixa de item (prioridade do Rhuan: "tudo certinho, sem lag")

Células de `race_m.NCER` + `race_m_o.NCGR/NCLR` (mapping 2D),
identificadas uma a uma no preview:

- `itembox_frame` (célula 8, 38×38), `itembox_blue`/`itembox_red`
  (9/10, com selo), células 11/12 = preenchimento preto/janela;
- ícones 32×32 células 13–30: cogumelo, duplo, triplo, casco
  vermelho, triplo vermelho, casco verde, triplo verde, fake box,
  Boo, Bob-omb, banana, banana tripla, raio, estrela, casco azul,
  Bullet Bill, Blooper, cogumelo dourado;
- `pos1`–`pos8` (0–7), `lap_label` (32, ancorado pela direita),
  `lap_digit1`–`5`, `lap_slash3`/`lap_slash5`.

API (`include/ui_assets.h`, exemplos completos no header):
`ui_draw_item_box()` desenha moldura+ícone centrado;
`ui_draw_item_roulette()` recebe `upper/lower/scroll_y_px/running`
do `ItemRouletteHud` (items.h, frente C) e rola os dois ícones
recortados dentro da moldura, igual ao original; ids são os `ITEM_*`
de items.h. Pré-carregar com `ui_assets_preupload(gs,&hud,"item")`
(16.704 B) p/ nenhum upload acontecer durante a roleta.

## Divergências honestas

- **BNLL não decodificado**: os rótulos de texto dinâmico do original
  (nomes de pista nas barras da copa, descrições) não foram extraídos
  como layout; o texto assado nos botões/títulos está todo lá, o
  dinâmico continua FontM até alguém decodificar BNLL/fonte NFTR
  (`Main2D.carc: marioFont.NFTR` existe — frente futura).
- **BNCL é layout de botão/toque, não âncora exata do sprite** em
  todas as telas (ex.: botões de modo BNCL x=56 p/ barra de 208 px
  centrada em 24..232). Os dados crus vão no bundle
  (`ui_layout_entry()`); `ui_draw_layout()` usa (x,y) como âncora e
  deve ser conferido tela a tela na integração.
- **Duas telas → uma**: composição final (o que fica em cima/embaixo,
  escala) é decisão da integração (menu.c/hud.c), usando
  `ui_draw_image_ds()` (DS 256×192 → área segura CRT, escala
  uniforme) ou `ui_draw_image()` em pixels de tela.
- Célula 31 de race_m (dois OAMs sobrepostos) e células de janela
  OBJ (mode=2) são desenhadas como sprite comum; rotação/escala de
  OAM não aparece nas células usadas (o conversor avisa se aparecer).
- `results_gp_s.NSCR` referencia tiles além dos dados do
  `results_gp_s_b.NCGR` (provável segundo NCGR carregado junto) —
  esse fundo específico não foi incluído; células e fundo main dos
  resultados estão.
- Integração em menu.c/hud.c/main.c é de outra frente: esta entrega
  é conversor + bundles + runtime + validação. `src/ui_assets.c` já
  está no Makefile e compila isolado p/ EE e host; sem `.mk2u` tudo
  retorna 0 e o fallback da fase 4 desenha.
