# Roadmap realista até o jogo completo offline

Estado hoje: **fase 15 entregue** (~99,3% honesto; leitura leve no PS2 real/ISO em ordem de leitura, guarda de VRAM sem lixo, ghost cp 1.852 0/32; ver README e docs/ENGENHARIA-REVERSA.md). Antes: fase 14 (boot sem fechar, som na ISO, carga rápida, xadrez azul, porcentagem conversor, FX14). Antes: fase 13 (sprite de resultado de missão + piscar de recorde originais, ISO de um clique, base numérica DS do ghost construída/medida mas não ligada — cp cai). Antes: fase 5 entregue (defeitos do vídeo da fase 4 corrigidos, gráficos originais de menu/HUD da ROM, itens completos com roleta fiel, Shine Runners no menu, ghost no Memory Card; ver README e docs/ENGENHARIA-REVERSA.md). Antes: fase 3.7 entregue (audsrv embutido travava no PCSX2 do Rhuan após passar do rom0:LIBSD — causa raiz: faltava `sbv_patch_enable_lmb()` no boot; o LOADFILE da ROM não suporta LoadModuleBuffer por padrão e todo IRX embutido travava, inclusive a pilha BDM; agora SBV aplicado após SifInitRpc, rotas de áudio limitadas a 3 sem loop — rom0:LIBSD+audsrv embutido, audsrv.irx de arquivo host:/mass:, libsd embutido+audsrv — com sbv_lmb no diagnóstico; assets servem, só trocar o ELF; som aguardando teste dele). Fase 3.6 entregue (timeout no libsd embutido no PCSX2 do Rhuan — `SifExecModuleBuffer` do freeds nunca retornou; rota nova com watchdog: tentativa 1 `rom0:LIBSD` + audsrv embutido, igual aos samples do ps2sdk, tentativa 2 libsd embutido em thread nova após timeout de 6 s, claim p/ não duplicar audsrv; assets atuais servem, só trocar o ELF; som aguardando teste dele no PCSX2 e depois no PS2 real, mesmo pacote). Fase 3.5 entregue (PS2 real via OPL/HD exFAT: arquivos estavam em `mass:/MKDSPS2/assets/`, mas o ELF não carregava driver USB — pilha BDM embutida iomanX+fileXio+bdm+bdmfs_fatfs+usbd+usbmass_bd, busca mass:/mass0: sem duplicar assets e com caixa minúscula/MAIÚSCULA, diagnóstico na área segura da CRT, title limpo, pacote pronto para o HD; aguardando teste do Rhuan no console). Fase 3.4 entregue (conversor de áudio quebrado por `IndentationError` no `audio_sdat.py` linha 426 — comentário estilo C no Python; corrigido e provado aqui com a ROM europeia: `audio.mk2a` 1.566.000 B; falha de áudio agora sai com código 2 e sem "PRONTO" mentiroso; diagnóstico sem sobrepor o TIME, minimapa visível ao largar, yaw do billboard das árvores corrigido; ele precisa arrastar a ROM no `.bat` novo; som aguardando teste dele). Fase 3.3 entregue (vídeo do Rhuan na 3.2/PCSX2: diag de áudio preso em "carregando CDVDMAN/LIBSD" a corrida inteira e sem som — rota nova sem rom0: libsd embutido + audsrv embutido via `SifExecModuleBuffer`, timeout por etapa; analógico desligado puxando pra esquerda — modo digital ignora os bytes, DualShock travado, deadzone 92..164; travadinhas — thread de áudio abaixo do jogo, RPC do motor com throttle, culling bots/árvores; caixa de item no tamanho certo com "?", `AFAIL=0` no cutout das árvores; assets atuais servem; aguardando teste dele no PCSX2 e/ou PS2 real). Fase 3.2: (`SifExecModuleBuffer` no lugar de `SifLoadModuleBuffer` p/ o audsrv.irx embutido + diagnóstico de áudio na tela; colisão de parede cápsula×segmento XZ + subpassos + respawn rápido). Fase 3: (áudio da ROM no SPU2, física 1:1
com parâmetros originais, itens básicos, menu inicial simples,
correções do vídeo da 2.1). Fase 2.1 foi **verificada pelo Rhuan em
vídeo no PCSX2** (ghosting corrigido, volta 2/3, drift/mini-turbo).
Boot da fase 3 deu tela preta no PCSX2 do Rhuan (áudio antes do 1º frame); a 3.1 abriu mas ficou muda e o kart atravessava a parede; a 3.2 aguarda o reteste dele. O jogo completo é um
port de meses de trabalho contínuo, não uma compilação.

> **Meta oficial (escopo confirmado pelo Rhuan, verbatim):** *"sim
> mas eu quero o jogo identigo so que sem os modos online, intro e
> etc"* — jogo idêntico ao Mario Kart DS original, só sem os modos
> online: intro, menus, escolha de boneco/kart, modos offline,
> itens, música e física 1:1, adaptado apenas para tela única
> 4:3 CRT e DualShock 2. Fases, nesta ordem:

## Fase 1 — Assets convertidos + primeira pista na tela ✅ (2026-12-20)
- `.carc` (LZ77+NARC) aberto: 286/286 decodificados, 59 pistas
  inventariadas com KCL/NKM/MapObj.
- Conversor NSBMD/NSBTX → MK2M (soup de triângulos, materiais,
  texturas PSMT8/PSMT4 exatas ou CT32 sem perda se >256 cores),
  validado relendo o binário (pista 64/64, kart 29/29).
- Renderer GS: transform/clip/backface no EE (VU1 desnecessário nas
  contagens do DS), STQ perspectiva-correta, bilinear, alpha nativo,
  câmera atrás do kart no spawn KTPS, HUD/minimapa Figure-8 em área
  segura de CRT. Medido: pista 1.509 tri, texturas 810.496 B de VRAM,
  DMA ~78–92 KB/frame — sem LOD/corte/streaming nesta pista.
- Interfaces jogo↔runtime prontas (`include/runtime_iface.h`), sem
  stub fingindo física. Análise dos recompilados de PC e da rota
  ARM9→EE em `ANALISE-RECOMPILADOS.md` (recomendação: lógica nativa
  fx32 guiada pela decompilação; recompilação literal é risco alto
  sem spike de medição antes).
- Pendências herdadas: instâncias MapObj via OBJI, skinning do P_MR,
  animações NSBCA/NSBTA/NSBTP, iluminação DS, escala modelo→mundo
  exata (spawn usa mundo/16 conferido nos bounds).

## Fase 2 — Física e corrida mínima ✅ (2026-12-20)
- `race.mk2r` no conversor: KCL reconstruído (899 tri na Figure-8,
  fórmula do prisma validada: chão no spawn 48,07 = KTPS), EPOI/CPOI/
  OBJI/KTPJ em fx32/unidades de modelo.
- Física 60 Hz fx32: aceleração/freio/ré, direção analógica/digital,
  drift/mini-turbo/snaking, colisão KCL (chão/parede/offroad),
  queda/respawn; 7 bots por EPOI; volta/posição/tempo por CPOI;
  minimapa com traçado real + 8 corredores; árvores MapObj via OBJI.
- Host test com binários reais: 3 voltas em 79,4 s (piloto automático),
  bots na volta 3, chão 98% dos frames. Build 0 warnings.
- Pendências herdadas: itens básicos, sprites reais de HUD, bots com
  personagens/karts próprios, skinning P_MR, 60 FPS medidos no
  PCSX2/PS2 real (teste do Rhuan).

## Fase 2.1 — Correção visual ✅ (2026-12-20)
- Teste real do Rhuan no PCSX2: corrida abriu "cheia de fantasma".
  Causa raiz: registrador ALPHA do GS em `GS_BLEND_BACK2FRONT`
  (default do `gsKit_init_screen`) — com alpha opaco a saída é o
  pixel antigo, então o clear não limpava o framebuffer e os frames
  acumulavam (véu escuro/rastro; linhas do minimapa com alpha 128
  ficavam invisíveis). Correção: equação normal de blending +
  opacos com ABE=0.
- Fonte: `Spacing` era resetado pelo `gsKit_fontm_upload` (ajuste
  estava antes do upload) — letras espalhadas e LAP/TIME cortando.
  Corrigido + largura de texto à direita com célula do último glifo.
- Minimapa com traçado grosso + START; linha de debug removida da
  corrida; vértice 255→128; céu mais claro.
- Build 0 warnings; host tests scene+race OK com binários reais.
  Boot da 2.1 aguardando reteste do Rhuan (assets já gerados servem).

## Fase 3 — Áudio SPU2 + física 1:1 + itens ✅ (2026-12-20)
- Conversor lê o `sound_data.sdat` da ROM do usuário
  (`tools/extrator/audio_sdat.py`): renderiza offline a música da
  pista (Figure-8 = SEQ 74, intro 3,6 s + loop 70,6 s, estéreo
  18 kHz) e SFX essenciais do SSAR0 (contagem, GO, hop, carga do
  mini-turbo, boost, colisão, motor) em Sony ADPCM `audio.mk2a`.
  SPU2: **1.586.032 / 2.097.152 B**. audsrv.irx embutido no ELF
  (OPL/PCSX2/uLaunchELF sem arquivo externo); sem áudio, roda mudo.
- Física 1:1: parâmetros dos 50 karts do `kartphysicalparam.bin` da
  ROM + regras da decompilação (aceleração 2 trechos, limite por
  cilindrada, boost ×1,300, drift com pulinho, mini-turbo por toques
  alternados, offroad por grupo de superfície KCL). Fontes em
  `src/race.c`. Host test: 3 voltas 106,2 s, bots disputando.
- Correções do vídeo 2.1: SELECT/minimapa (borda repetindo), árvores
  (cutout sem blending + billboard), bots balanceados sem rubber-band.
- Itens básicos: caixas IPOI reais, cogumelo (90 frames), casco
  simples. Menu inicial simples com escolha de cilindrada.
- ISO nativa: `tools/empacotar_iso.py` gera ISO com `SYSTEM.CNF`
  (`BOOT2 = cdrom0:\SLUS_989.99;1`) + assets do usuário dentro
  (uso pessoal, não distribuir); runtime já lê `cdrom0:\ASSETS\`.
- Pendências: vozes/SFX de todos os itens, bots com itens, boot e
  áudio aguardando teste do Rhuan no PCSX2/OPL.

## Fase 4 — Menus unificados igual ao jogo real + save completo ✅ (2026-12-20; fidelidade refinada nas fases 5–13)
- **Menus 4:3 100% DualShock 2, sem touchscreen, igual ao jogo
  real:** tela inicial/intro, escolha de modo, **escolha de
  personagem (boneco) com preview 3D e atributos**, escolha de kart,
  escolha de copa/pista, editor de emblema 32×32 (cursor D-Pad/
  analógico) e save no Memory Card.
- Save MC completo: desbloqueios, troféus/estrelas, recordes,
  emblema. Personagens/karts reais por jogador e bots (modelos da
  ROM via conversor), sprites reais de HUD.
- Critério: ligar o PS2, navegar pelos menus como no DS, correr,
  desligar, progresso salvo.

## Fase 5 — Modos offline ✅ (2026-12-20; completados nas fases 6–13)
- Grand Prix 50/100/150/Mirror (8 copas/32 pistas), VS até 7 bots,
  Time Trial com ghost no Memory Card, Battle (Balloon com Círculo/L2
  no lugar do microfone; Shine Runners), Mission Mode (7 fases +
  chefes).
- Critério: campanha single-player completa sem rede.

## Fase 6 — Polimento e empacotamento ✅ no essencial (fases 6–13)
- IRX embutidos: audsrv/libsd (áudio) + pilha BDM completa
  (iomanX/fileXio/bdm/bdmfs_fatfs/usbd/usbmass_bd, fase 3.5);
  pad/MC usam os módulos rom0 do boot. `title.cfg` do OPL limpo
  desde a 3.5. Otimização onde a medição pediu (grade espacial
  KCL + chunks/LOD na fase 5; fog com orçamento/DMA medidos nas
  fases 8–12). Resta o teste em PS2 real/PCSX2 do Rhuan a cada
  entrega (boot/som/FPS/imagem não verificáveis aqui).
- Empacotamento ISO/SLUS: o da fase 3 só servia p/ 5 arquivos
  planos; na fase 13 virou **ISO de um clique**
  (`gerar_iso.bat`/`.sh` + `tools/empacotar_iso.py` ISO9660
  nível 2 + Joliet recursivo, `SYSTEM.CNF` final, assets do
  usuário dentro; PCSX2 como disco, OPL pasta `DVD` como jogo).
  Boot da ISO aguardando o teste do Rhuan.

## Riscos conhecidos
- VRAM de 4 MB: FB×2+Z16 consomem 2.867.200 B; sobram 1.327.104 B.
  Texturas CT32 sem perda cabem na Figure-8 (810 KB), mas pista
  futura pode pedir voltar a PSMT8 ou 512×448i (+573 KB). Estado
  fase 13: conversor ponta a ponta sem nenhuma das 32+6 pistas
  estourando a VRAM de texturas (relatório do conversor).
- RAM de 32 MB: uma pista + 8 karts por vez, streaming de `mass:`.
- Interlace 448i: flicker em geometria fina/HUD de 1 px — testar no
  hardware/CRT; HUD já evita linhas finas e fica na área segura.
- Lógica original ARM9/ARM7 + duas telas: menus/HUD são redesenho;
  rede/WFC fica fora por escopo. Nada de PC desnecessário (120 FPS,
  4K, widescreen, SDL/OpenGL/ImGui) — só o essencial do PS2.
