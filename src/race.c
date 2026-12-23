/* race.c - ver race.h. Fisica nativa fx32 a 60 Hz (1 passo/vsync),
 * colisao contra os triangulos KCL reais da pista (race.mk2r),
 * bots seguindo EPOI/NKM, volta/posicao por checkpoints CPOI.
 * Constantes calibradas p/ unidades de modelo (mundo/16): pista
 * Figure-8 tem ~470 unid. de largura; kart ~2 unid. Velocidade max.
 * 0,62 unid/frame = 37 unid/s. Nao e' o codigo ARM original: e'
 * logica nativa guiada pela decompilacao (docs/ANALISE-RECOMPILADOS.md),
 * com drift/mini-turbo/snaking nas regras do MKDS. */
/* ---- Fase 10 frente A: staff ghost bit-exato (experimentos) ----
 * Harness tests/ghost_harness.c, assets-fase9, 32 ghosts.
 * Baseline fase 9: terminam 0/32 dist=56695 cp=1708 drifts=630
 * boosts=409.
 * E1 variant bits 5..7 (era >>13): dist=56481 cp=1719 drifts=629
 *   boosts=403. MANTIDO (bits provados na decompilacao; so g030
 *   muda: cp 64->75). Jump pad usava sempre variant 4.
 * E2 heading u16 quantizado: (a) yaw absoluto dist=53029 cp=1717;
 *   (b) so incremento dist=52263 cp=1755 boosts=424; (c) estado
 *   inteiro + ease arredondado dist=52865 cp=1736. REVERTIDO:
 *   cp sobe pouco e dist cai ~3,6k (divergencia caotica; sem o
 *   estado inteiro completo do DS a quantizacao parcial piora).
 * E3 parede por esfera 3D (centro pos+(raio+0x400)*up, push do
 *   ponto mais proximo, normal do plano mais fundo):
 *   dist=55560 cp=1770 drifts=638 boosts=398. MANTIDO.
 *   Variantes revertidas: push agregado max+min cp=1693; sem
 *   subpassos XZ cp=1729 (agregado) / 1733 (sequencial).
 * E4 chao por esfera (kinds COURSE_HIT_GROUND, superficie pelo
 *   maior kind = PickCollisionHitValue, normal pela maior
 *   penetracao): cp=1808 mas dist=44814 boosts=303 e frames no
 *   ar 23k->57k. Variantes (push pela normal do plano, agregado,
 *   candidatos 3x3, parede sem push Y, max-kind no snap) todas
 *   com dist <=53,6k. REVERTIDO: sem tilt/order completos a
 *   esfera perde contato e o kart nao acelera/carrega drift.
 * E5 hitFactor completo (0xccd x forwardFactor todo frame de
 *   contato, kind21 isento): dist=33345 cp=1621. So no primeiro
 *   contato: dist=55325 cp=1719. REVERTIDO (ghost divergido fica
 *   preso na parede; sem push/bounce bit-exatos o clamp trava).
 * E6 respawn original (espera 120f + drop KTPJ +2,5, input
 *   travado): dist=57498 boosts=412 mas cp=1645 (-125). Espera
 *   30f: dist=58265 cp=1653. So drop KTPJ: dist=58110 cp=1655.
 *   Trigger kind10/11: dist=44583 cp=1617. REVERTIDO: sem o slot
 *   de respawn por checkpoint (nao vem no MK2R) e com trigger
 *   tardio (queda de 8 unid.), a espera so consome frames da
 *   gravacao. Conversor precisa exportar slot do CPOI/KTPJ.
 * E7 canhao/attractor/flipper/plataforma/MapObj: sondagem sem
 *   implementacao. Nenhum ghost alcanca kind15 (canhao) nem
 *   kind17 (attractor) no estado atual; kind15 so existe em
 *   t06/t11 e kind17 em t01. Bloqueio de asset: MK2R nao exporta
 *   KTPC (keyed placements do canhao), settings do OBJI
 *   (attractor id2 forca/indice, flipper id425, rotary/bridge/
 *   dram/bound) nem KCL/path dos objetos. OBJI so traz
 *   posicao/escala/id/yaw. Sem isso nao ha como medir fiel.
 * E8 tilt (blend da normal, fator ate 0x1ec/0x4cd): ghost
 *   dist=57983 cp=1756 boosts=420, mas jogador autopilot do
 *   race_host_test regrediu 118s->152s e cp caiu vs sem tilt.
 *   Variante so-esfera: dist=53728 cp=1742, jogador 155s.
 *   REVERTIDO (aproximacao de normal nao e' o quaternion).
 * E9 fator de superficie congela no ar (RefreshKartSurface so
 *   em contato): +82 dist/+3 cp sobre E8. MANTIDO.
 * E10 bounce com atraso de 2 frames (mPrevPrevHitVelocity):
 *   cp +10, dist -540 sobre E8+E9. MANTIDO.
 * E11 jump pad acelera no ar (+0x1000/frame): neutro nos 32
 *   (pads nao alcancados ou ja no limite). MANTIDO (fiel).
 * E12 decremento do boost no fim do frame: dist=55802
 *   cp=1737. REVERTIDO. E13 bounce de pouso (ApplyKartLanding,
 *   >25f no ar): dist=56860 cp=1742 sobre E8..E11. REVERTIDO.
 *   E14 curva de aceleracao exata FX_Div: cp=1727. REVERTIDO.
 * E15 diagnostico alinhamento de teclas: -1f cp=1700, +1f
 *   cp=1705, atual e' o melhor. Sem mudanca.
 * RESULTADO fase 10A (E1+E3+E9+E10+E11): terminam 0/32
 *   dist=55428 cp=1766 drifts=638 boosts=414 coll=389 resp=67
 *   offroad=58577 air=22245. Vs baseline: cp +58, boosts +5,
 *   drifts +8, respawns -31, dist -1267 (menos voltas/looping:
 *   dist sozinha nao e' progresso; cp e' a metrica de avanco).
 *   race_host_test OK, jogador 118,0s (baseline 117,6s).
 * Bloqueios p/ bit-exato (conversor, outra frente): params
 *   truncados >>4 (raio/velocidades/aceleracoes perdem bits),
 *   KTPC do canhao, slot respawn CPOI/KTPJ, settings/path/KCL
 *   de MapObj (attractor/flipper/plataformas). */
/* ---- Fase 10 frente D: dados do conversor (trailer GHO1) ----
 * Conversor grava trailer GHO1 apos o FOG1 (runtime antigo ignora;
 * loader novo com fallback p/ asset antigo): KPX params crus fx12
 * mundo (sem >>4), CPOIX (number/respawnSlot/flags/links/direcao/
 * soma), KTPJX (rotacao completa/pointIndex/itemPointIndex/slot),
 * KTPC (placements do canhao), OBJIX (rotacao/escala completas,
 * groupIndex, settings[8], timeAttackFlags), PATH/POIT.
 * Medicoes 32 ghosts, assets-fase10 vs baseline fase 10A
 * (dist=55428 cp=1766 boosts=414 resp=67 air=22245):
 * D1 accel fracionario exato (speed+frac/16 = fx12 mundo):
 *   dist=54258 cp=1722 boosts=386. +base arredondado do cru:
 *   dist=55590 cp=1763 boosts=395 resp=88. +giro x16 cru
 *   (turn/driftTurn/turnStep): dist=53868 cp=1756 boosts=379.
 *   REVERTIDO (cp/boosts pioram; jogador autopilot 118,0->115,6s
 *   mostra que a aceleracao truncada compensava outras
 *   aproximacoes). Export/loader ficam p/ religar quando o resto
 *   estiver exato. Base crua exata mantida so no ai_limit dos bots
 *   (neutro nos testes).
 * D2 respawn slot exato (CPOI respawnSlot -> KTPJ mSlot, drop
 *   +2,5, yaw do registro): sozinho dist=57640 cp=1672 boosts=441
 *   air=15130; com espera original 120f: dist=56363 cp=1675
 *   boosts=434; D1+D2+espera: dist=55722 cp=1692 boosts=422.
 *   Mesmo padrao do E6 mesmo com slot exato: dist/boosts sobem,
 *   cp cai (respawn fiel volta ao inicio do quarto de volta; o
 *   centro do checkpoint antigo avancava o progresso). Variante
 *   slot do PROXIMO checkpoint cp=1742 rejeitada: infiel (pula um
 *   quarto; mCheckpoint original e' o ultimo cruzado, slots sao
 *   por quarto de volta). REVERTIDO pela regra cp; dados ficam.
 * D3 canhao KTPC (kind15 -> voo reto 0x1e000 mundo/frame ate o
 *   placement chave 0, AdvanceKartToKeyedPlacement) + attractor
 *   kind17 (OBJI id2 settings[0]=indice, [1..3]=forca por cc;
 *   pull 0x333/frame ate forca*150, decay x0xf33): MANTIDOS.
 *   Ghosts: dist=55463 (+35) cp=1766 boosts=414 drifts=639
 *   (canhao nao alcancado pelos ghosts, como no E7; attractor
 *   toca pouco). race_host_test jogador 118,0s, bots volta 3.
 * Resta: flipper/plataformas/MapObj KCL+path ligados (settings/
 *   PATH/POIT exportados, sem ligacao), religar D1/D2 quando a
 *   fisica estiver mais exata. */

/* ---- Fase 11 frente A: estado DS conjunto ----
 * Portados juntos (decompilacao kart_motion/kart_velocity/ITCM):
 * tilt quaternion (airTiltQuat up->normal, blend 0x14 ate
 * 0x1ec/0x4cd, air tilt +-0x157c c/ input vertical do ghost),
 * rows do combined quat, mForward=cross(row0,groundNormal),
 * groundFactor, turnedForward por mTurnAngle, esfera
 * CollideSphereWithCourse completa (push agregado chao/parede,
 * kind16 extra, lowestOffset, pointMotion, Pick por maior bit),
 * hitFactor todo frame de contato, ordem prevValues->motion->
 * collision->orientation (drift nasce/termina no motion, boost
 * decrementa no forward-speed, superficie refresca na colisao,
 * fila do bounce no inicio). Baseline fase 10 (assets-fase10):
 * dist=55463 cp=1766 drifts=639 boosts=414 coll=390 resp=67
 * offroad=58577 air=22258.
 * Conjunto completo: dist=24575 cp=1653 drifts=146 boosts=129
 * coll=266 resp=109 air=36815. REVERTIDO em parte: a esfera
 * agregada + hitFactor travam o ghost divergido na parede
 * (mesmo mecanismo do E5; no DS o kart de frente tambem trava,
 * a chave e' nao divergir p/ a parede) e perdem contato de
 * chao em inclinacao/cachoeira (g001 kind17: cai e respawna;
 * drifts 639->146). Ablacoes: sem esfera cp=1722 boosts=224;
 * sem hitFactor cp=1625 air=57560; sem tilt cp=1490; sem
 * ordem cp=1579. Sub-ablacoes da ordem (sem esfera): drift
 * termina em contato e' o maior dano (desligar: boosts
 * 224->445); boost decrementa no forward-speed tambem piora
 * (desligar junto: cp=1815). Fila do bounce no inicio ajuda
 * (cp +49). Manter bit4 na query: cp=1658 (neutro, fiel fica).
 * MANTIDO (padrao): tilt/quaternion/forward/groundFactor/
 * turnedForward + drift nasce no motion (arma em queda, hop
 * turnAngle) + fila do bounce no inicio + superficie/painel/
 * jump/attractor na colisao quando esfera ligada; esfera,
 * hitFactor, boost-dec e drift-end-contact ficam no codigo
 * atras de DS11_SPHERE/DS11_BOOSTDEC/DS11_DRIFTEND_CONTACT=0
 * p/ religar quando o resto estiver bit-exato.
 * RESULTADO fase 11A: dist=55538 cp=1815 drifts=671
 * boosts=430 coll=436 resp=91 offroad=56904 air=20121
 * (cp +49, boosts +16, drifts +32, dist +75; resp +24 pior).
 * Jogador autopilot: 118,03s -> 125,92s (volta 4, posicao 1,
 * RESULTADO OK; agora drifta 3x, antes 0 -- piloto de teste
 * calibrado p/ fisica antiga; ablar drift-start/turnedForward
 * quebra ghosts e jogador, sao essenciais).
 * Resta p/ conjunto completo: estado inteiro fx12 mundo sem
 * truncamento (D1), giro/heading exatos, respawn fiel (D2),
 * MapObj flipper/plataformas, tilt do jogador (RaceInput2.tilt
 * sem fio no main), bits verticais do ghost nao confirmados
 * (0x40=cima assumido, GHOST_TILT_SWAP). */
/* ---- Fase 12 frente A: D1+D2+giro exatos, esfera religada ----
 * Portados atras de toggles DS12_* (todos padrao 0; com todos
 * desligados o harness reproduz a fase 11 bit a bit):
 * DS12_PARAMS: params crus KPX fx12 mundo sem truncamento --
 *   base/limite (aninhamento mul12 da decompilacao, escala de
 *   cilindrada, painel/boost x0x14cd piso 0x8800), ratio FX_Div,
 *   forward speed (curva 2 trechos FX_Div, re mul12r, freio
 *   -0x19a, boost 0x1000, jump +0x1000, braking x0xfae, coast
 *   x mForwardSpeedFactor, slow-stop x0xe66), clamp
 *   LimitKartForwardSpeedAndGetScaled (hitFactor/pull, deadband
 *   0x19a, scaled mul12r, reducao turnRatio >0x3000) e
 *   velocidade mul12(eased,scaled_x)>>4.
 * DS12_HEADING: giro em unidades u16/volta -- goal zera todo
 *   frame, hop 0x168 + ease do rate, low-speed +-500/375,
 *   taxa normal c/ reducao 0x96*ratio e escala <0x2000, ar
 *   0x32 (drift no ar: goal 0 c/ steer, neutro sem steer),
 *   drift into/neutral/driftRate, turnRatio +-0x666 decay
 *   0xe6a, turnAngle 375/f ate 11000 (200 de volta), driftRate
 *   decay 0xf33 piso 50, ease mul12r 0x666, turnAngle volta
 *   pelo turnStep cru, headingRate de contato em unidades
 *   (decay 0xe66, limiar 0x14, sinal do turnAngle corrigido:
 *   DS nega se mTurnAngle>0 = drift direita = nosso <0).
 * DS12_RESPAWN: trigger kind10/11 e y<0, slot do checkpoint
 *   atual (ultimo cruzado) via CPOIX.respawnSlot, espera 121f
 *   c/ input mascarado, kind10 slow-stop, kind11 velocityScale
 *   x0xe66 ate 0x666 (agua variant<=1: gravidade 0, piso
 *   0x19a), drop KTPJ do slot +2,5 c/ heading do registro,
 *   sink -0x19a/f por 65f, landing limpa no contato.
 * DS12_SURFACE_TIMING: RefreshKartSurface na colisao (target
 *   surf_factor[grupo] c/ fator do personagem mul12r, suaviza
 *   x1228 arredondado p/ baixo/na hora p/ cima, ease[grupo]
 *   persistente, painel kind7/18/19 boost 60f, piso kind18).
 * DS12_VERTICAL: mVerticalSpeed fx12 mundo (gravidade 0x2b9,
 *   hop +0x21a2, reset chao -0xd9d/-0x2b9 kind19, jump table).
 * DS12_SPAWN: offset lateral TT 0x800 mundo (-row0) no
 *   race_place_kart_at_spawn.
 * Medicoes 32 ghosts assets-fase11 (baseline fase 11:
 * dist=55538 cp=1815 drifts=671 boosts=430 coll=436 resp=91
 * offroad=56904 air=20121, terminam 0/32):
 *   PARAMS    dist=55465 cp=1763 drifts=697 boosts=454 resp=75
 *   HEADING   dist=55231 cp=1753 drifts=688 boosts=434 resp=79
 *   SURFACE   dist=55481 cp=1792 drifts=663 boosts=461 resp=103
 *   VERTICAL  dist=53759 cp=1810 drifts=778 boosts=391 resp=74
 *   RESPAWN   dist=41671 cp=1758 drifts=488 boosts=303 resp=154
 *   SPAWN     dist=55995 cp=1844 drifts=672 boosts=423 resp=90
 *   P+H+S+V   dist=51825 cp=1741 drifts=704 boosts=367 resp=59
 *   P+H+S+V+R dist=40869 cp=1728 drifts=490 boosts=292 resp=137
 *     (c/ SPAWN) -- conjunto exato sem esfera piora cp/boosts.
 *   Esfera religada: so esfera dist=25129 cp=1663 drifts=151
 *   boosts=131; esfera+conjunto completo dist=25459 cp=1636
 *   drifts=159 boosts=146 resp=105 air=32160; esfera sem
 *   hitFactor dist=40663 cp=1797 boosts=256 resp=259 air=80837
 *   (hitFactor e' o clamp que trava; sem ele a esfera perde
 *   chao e voa). BOOSTDEC c/ conjunto: cp=1725 boosts=390.
 *   DRIFTEND_CONTACT c/ conjunto: cp=1712 drifts=277 boosts=233.
 * DECISAO (regra cp/boosts): nenhum toggle DS12/DS11 liga por
 * padrao; o codigo exato fica atras dos toggles p/ religar
 * quando a divergencia inicial fechar (posicao/velocidade em
 * fx modelo sao 16x mais grossas que fx12 mundo, esfera e'
 * float sobre triangulos quantizados, turnAngle inicial do
 * drift ainda e' aproximado por diferenca de yaw, MapObj/
 * flipper/plataformas incompletos). SPAWN e' a unica peca que
 * melhora cp (+29, dist +457, boosts -7), mas quebra a
 * assercao pos==spawn do race_host_test (teste de outra
 * frente); ligar DS12_SPAWN=1 apos atualizar o teste.
 * race_host_test t00: OK, jogador 125,92s (igual fase 11).
 * Build EE de race.c: OK sem warnings. */
/* ---- Fase 13 frente A: base numerica DS (subpixel/prisma) ----
 * Construido atras de toggles DS13_* (todos padrao 0; com todos
 * desligados o harness reproduz a fase 12 bit a bit):
 * SUBPIXEL: mPos/mVelocity em fx12 mundo (pos_x/vel_x no
 *   RaceKart; velocidade mul12(eased,scaled mundo)+push/hit/
 *   point/pull sem truncar p/ modelo, integracao em subpassos
 *   sem perder resto da divisao, push de parede/esfera acumula
 *   fracao; pos[]/vel[] legados = >>4, escrita externa reancora).
 * WALLCENTER: centro/prev da esfera de parede de pos_x.
 * GROUND: query/snap de chao no XZ preciso (race_ground_x).
 * TURNANGLE: angulo inicial do drift exato (AdvanceKartDrift:
 *   hopStartForward x row2 projetado no hopStartUp).
 * SPAWNX: offset TT 0x800 em pos_x sem truncar.
 * PRISM: CollideSphereWithCourse inteiro (ITCM/sphere_
 *   collision.c, queryFlags=1) com prisma KCL reconstruido dos
 *   triangulos exportados (normais de borda cross(aresta,
 *   normal) + third_offset no loader/mirror; RaceTri ganhou
 *   edge_normal/third_offset). Sem MapObj (collision slots).
 * Medicoes 32 ghosts assets-fase12 (baseline fase 12:
 * dist=55995 cp=1844 drifts=672 boosts=423 coll=439 resp=90
 * offroad=53849 air=20344, terminam 0/32):
 *   SUBPIXEL          dist=56296 cp=1723 drifts=680 boosts=429
 *                     offroad=52199 air=18044
 *   +WALLCENTER       dist=56484 cp=1728 drifts=681 boosts=430
 *   +SPAWNX           dist=56490 cp=1729 drifts=682 boosts=430
 *   TURNANGLE so      dist=54230 cp=1817 drifts=668 boosts=423
 *   SUB+WC+TURNANGLE  dist=57700 cp=1746 drifts=704 boosts=422
 *   SUB+WC+GROUND     dist=56993 cp=1714 drifts=698 boosts=437
 *   SUB+WC+G+TA       dist=56744 cp=1752 drifts=692 boosts=409
 *   SUB+WC+PARAMS     dist=55725 cp=1753 boosts=436
 *   SUB+WC+HEADING    dist=54146 cp=1750 boosts=430
 *   SUB+WC+VERTICAL   dist=52805 cp=1742 boosts=395 resp=49
 *   SUB+WC+SURFACE    dist=57043 cp=1717 boosts=445 air=15512
 *   SUB+WC+P+H+V+S    dist=51879 cp=1742 boosts=382
 *   SPHERE+PRISM      dist=23936 cp=1599 drifts=140 air=41601
 *   SPHERE+PRISM+SUB  dist=26128 cp=1615 drifts=150 air=29710
 *   SPHERE+PRISM+SUB+conjunto DS12+TA
 *                     dist=29398 cp=1601 boosts=161 resp=597
 *   (esfera float fase 11 p/ comparar: cp=1658 air=35711)
 * MapObj/flipper: sondagem sem implementacao -- flipper id425
 * so existe em t06 (2 unid. em x=+-18,8 z=218) e o g006 nunca
 * chega la (loop de respawn em x~82, air=6762); sem alcance
 * nao ha como medir (mesmo padrao do E7 fase 10).
 * DECISAO (regra cp/boosts + jogador): nenhum toggle DS13 liga
 * por padrao. A base precisa melhora dist/drifts/boosts/
 * offroad/air mas cp cai em todas as combinacoes (divergencia
 * caotica: as aproximacoes restantes -- vertices KCL/spawn
 * quantizados no asset modelo<<4, tilt/forward float, ordem
 * goal-antes-do-drift, MapObj -- compensavam o truncamento) e
 * o jogador autopilot regrediu 125,92s->129,55s com SUBPIXEL+
 * WC+GROUND+TA+SPAWNX. Codigo fica atras dos toggles p/
 * religar quando o resto fechar (conversor exportar vertices/
 * spawn fx12 mundo crus e normais de borda do KCL e' o proximo
 * bloqueio mensuravel). race_host_test t00 padrao: OK,
 * jogador 125,92s. Build EE de race.c (padrao e DS13+SPHERE+
 * PRISM): OK sem warnings. */
/* ---- Fase 14: conversor fx12 cru (trailer FX14) + religacao ----
 * Conversor exporta apos o GHO1 o trailer FX14 com KCL/KTPS/
 * KTPJ/CPOI crus fx12 mundo byte a byte da ROM (posicoes,
 * normais, prismas originais length/pos/dir/edge_a/b/c/attr,
 * spawn/respawn/checkpoints crus); loader com fallback total
 * p/ asset antigo e mapeamento tri->prisma na ordem/criterio
 * do conversor (raw_v fx12 mundo; mapeamento edge a/b/c e
 * third_offset==length conferidos numericamente: erro de
 * normal <0,001). Toggles DS14_PRISMRAW/GROUNDRAW/SPAWNRAW
 * (padrao 0) fazem a base DS13 consumir o cru em vez do <<4.
 * Medicoes 32 ghosts assets-fase14 (baseline fase 13 intacto
 * com toggles desligados e com asset antigo: dist=55995
 * cp=1844 drifts=672 boosts=423):
 *   SUB+SPAWNRAW            dist=56304 cp=1723 boosts=429
 *   SUB+WC+SPAWNRAW         dist=56335 cp=1724 boosts=430
 *   SUB+WC+G+GROUNDRAW+SPAWNRAW dist=56862 cp=1715 boosts=435
 *     offroad 53849->47324 (chao cru acerta superficie)
 *   SPHERE+PRISM (reconstruido) dist=23936 cp=1599 air=41601
 *   SPHERE+PRISM+PRISMRAW   dist=24255 cp=1618 air=34383
 *     (prisma cru melhora cp +19 e air -7218: dado certo)
 *   FULLRAW (DS12+DS13+DS14+esfera) dist=29121 cp=1598
 *   FULLRAW+RESPAWN         dist=25887 cp=1629 resp=120
 * DECISAO (regra cp/boosts + jogador): nenhum toggle DS14/
 * DS13 liga por padrao -- cp segue abaixo do baseline em
 * todas as combinacoes; o bloqueio de DADO fechou (fx12 cru
 * no asset), o restante e' divergencia de estado (tilt/
 * forward float, ordem goal/drift, MapObj) que as
 * compensacoes atuais mascaram. Codigo/dado ficam religaveis.
 */
/* ---- Fase 15 frente A: divergencia de estado (assets-fase14) ----
 * Baseline: 0/32 dist=55995 cp=1844 drifts=672 boosts=423
 * coll=439 resp=90 offroad=53849 air=20344. Um de cada vez:
 * ablacoe do ligado (TILT/HITFACTOR/ORDER/BOOSTROT/DRIFTSTART/
 * TURNEDVEL/HITQUEUE/SPAWN/SLOPE/KEEP_BIT4) e singles DS12/13/14
 * (PARAMS/HEADING/SURFACE/VERTICAL/RESPAWN/TURNANGLE/SUBPIXEL/
 * esfera/prisma cru/BOOSTDEC/DRIFTEND) reproduzem as fases
 * 11-14: todos cp<=1844. Novos toggles DS15_* (padrao 0):
 * QUATBLEND cp1791, WALLUP 1821, HOPEASE 1769, GOALZERO 1799,
 * DRIFTRATE_ORDER 1719, HITF_EVERY 1597, RESPAWN_SLOT 1746,
 * ACCELCURVE 1782, LANDING_OLD 1802, EASED_AIR 1748,
 * HOPDIR0_NOYAW 1715, TURNANGLE_RESET 1733, START/MUSH_NOITEM
 * 1782/1817, RATIO_SPEED 1754, LIMIT_NOGF 1788, VELSCALE_OFF
 * 1802, SUBSTEP 6/25 1754/1773, SNAP_HI 1747, GRAV_FRAC 1792,
 * SPAWN_YAWRAW 1844 (identico), SPAWN_POSRAW 1844 dist+57,
 * HITVEL_Q1 1833, WALL_PASSES 1/3 1813/1844, TAP_GT10 1802,
 * CHARGE_AIR 1836, CONTACT_HEADING_OFF 1759, BOUNCE_OFF 1803,
 * GHOST_OFF 178/180 1754/1734, EASED_NORM 1763, SURF_EXACT
 * 1819, HOP_VEL_SET 1597, PANEL_KIND 1844 resp221,
 * PANEL_COLLISION 1844, SLOPE_ALWAYS 1810, GHOST_TILT_SWAP
 * 1830. Painel: PANEL_ENTER (refresh so <30f) cp1855 e
 * PANEL_FRAMES=40 cp1865 (+slope 1873) melhoram cp mas
 * contradizem o boost 60f da decompilacao (RefreshKartSurface):
 * ficam atras de toggle como compensacao medida, nao padrao.
 * LIGADO: DS11_SLOPE=1 c/ DS15_SLOPE_THR=0 (slope no coast sem
 * limiar 0xcd): dist=56211 cp=1852 drifts=674 boosts=423
 * coll=437 resp=91 offroad=53792 air=20443. Jogador autopilot
 * t00 identico (125,92s, volta 4, posicao 1); bots aceleram
 * quase sempre (slope so no coast). Resto atras de toggles.
 */
/* ---- Fase 16 frente C/D: ghost + todas as pistas (assets-fase15)
 * Baseline fase 15 confirmado: 0/32 dist=56211 cp=1852 drifts=674
 * boosts=423 coll=437 resp=91 offroad=53792 air=20443.
 * Hipoteses DS16_* uma de cada vez (cp): JUMP_CLEAR 1852,
 * VERT_RESET_KIND19 1864, BOOST_FLOOR 1852 (identico),
 * PANEL_NO_SPEEDFLOOR 1851, BOOST_TIMER_MAX 1848, PANEL_TIMER60
 * 1852 (identico), AIRDRIFT_GOAL0 1786, GOAL_VEL0/LOWSPEED/
 * GHOST_PREV/TAP_GROUND/TURN_RATES_RAW identicos, CONTACT_SIDE
 * 1780, HEADING_THR8 1854, TURN_EASE_ROUND 1698,
 * LANDING_SLOWDOWN 1852, SURF_CHAR_ROUND 1851, HOP_STEER_FRAMES
 * 10/12/13/14/16 = 1819/1801/1774/1794/1764, +HOP_EASE 1762,
 * HOP_EASE so 1755. Combos: VERT+HEADING 1864, VERT+JUMP 1864,
 * VERT+NOSPEEDFLOOR 1864, VERT+TIMERMAX 1860, VERT+LANDING 1864.
 * Frente D (prioridade, 9 pistas sem volta em 150s): causas em
 * race.c -- (1) EPOI sem EPAT: segmentos de rotas alternativas,
 * i+1 cego mandava bot p/ rota paralela; build_epoi_next constroi
 * rota do e0 sem revisitar (juncao salto XZ>55 = candidato a
 * frente, score dist*(1,6-dot)+0,3*salto-indice, canhao dy>30
 * mantem i+1 salvo perto do spawn). (2) CPOI com ramo apos rota
 * principal: fwd_link==0 volta p/ cp0 (t05/t14/t27). (3) kind15
 * boca do canhao e' tri vertical surface 0: fora da lista de
 * parede ninguem disparava (t06 cp2); entra na lista e contato
 * liga cannon. (4) voo de canhao >150f estourava air_frames e
 * pouso virava respawn: zera air_frames no fim do voo. (5) bot
 * encostado mantem speed 0,31 e recuperacao por speed nunca
 * disparava: anti-trava por deslocamento (2,5s sem andar 3 unid.
 * recoloca no proximo EPOI). (6) avanco de EPOI por plano so
 * perto da rota (lateral<raio+8), senao indice saltava meia rota.
 * Resultado: 9 pistas botslap2=7/7 em 150s; ghost cp 1852->1870
 * (dist=56188 boosts=395 coll=448 resp=50 air=14471) so com as
 * correcoes de pista. Sobre isso VERT 1882, HEADING 1874,
 * VERT+HEADING 1884 (dist=55719 boosts=392 coll=443 resp=57):
 * LIGADOS os dois. Jogador t00 identico com/sem (138,32s no
 * race_host_test atual, volta 4). RACE_MAX_EPOI 256->384 (c02
 * EPOI=374; epoi/epoi_values malloc, map_pts usa a macro).
 * Resta: 0/32 terminam; t09 min_y -2,8 (queda breve, respawn
 * mais cedo cp1815 rejeitado); t24 alguns bots ainda caem no
 * spawn (volta conta, mas grid/grid-ground a investigar). */
/* ---- Fase 16 frente E: links EPAT reais (material do Claude) --
 * Conversor exporta o EPAT cru no trailer EPA1 (apos o FX14) e o
 * loader monta epoi_next/alt/cnt/prev como o
 * BuildCourseMapRaceRouteLinks do original: dentro da rota i+1,
 * no fim o 1o ponto de cada rota seguinte (next_routes). Bot no
 * fim de rota com >1 seguinte sorteia uniforme entre elas com o
 * ai_rng, como o AdvancePointLinkCursor original
 * (RANDOM_BELOW(mNextCount); excecao do original: sob efeito
 * Killer forca o indice 0 -- aqui bot nao tem estado Killer, fica
 * o sorteio). Lookahead (pn) usa a 1a opcao. Asset sem EPA1 ou
 * EPAT invalido (soma != n_epoi, cobertura != 1x, link fora):
 * fallback total p/ a heuristica da frente C, sem tocar o ai_rng
 * (numeros fase15 identicos). RACE_MAX_EPOI 384->512. */
/* ---- Fase 16 frente F: Claude rodada 1 + quedas/arena --------
 * Incorporado dele: race_ai_input (expoe bot_input) + autopilot
 * do tracks_host_test com a IA real + MKDS_TRACE + botlap min..max.
 * Adaptado p/ nao mascarar: kart 0 nao teleporta na recuperacao
 * (anti-trava/F6_REC_RESPAWN viram re de 40f, bot_stuck_recover);
 * gate nosso mantido (bots >100 unid., botslap2, only=), rejeitado
 * o dele (bots_moved por deslocamento >20, sem botslap2/dist).
 * Resultado assets-fase15 150s: 36/38 -> 37/38, extras 6/14 ->
 * 14/14; jogador lap>=2 12/32 -> 29/32 (fim 2 -> 9), teleportes
 * de teste 47 -> 0 (tele= agora e' drop de respawn: 5 fora t20).
 * Quedas: t05 (-124,110) refutado como trava -- bots caem na agua
 * kind11, respawn cp37/38 e fecham lap3; jogador-IA idem (tele=2).
 * t09 min_y=-2,8 era so o autopilot velho fora da rota (bots
 * min 4,9); t15 min_y=20,0 = bots caem da rota baixa lap2 e o
 * respawn dispara a ground_y-8. Gate min_y<spawn-40 era errado
 * p/ pista com geometria 30-40 abaixo do spawn: agora falha so
 * atravessar o mundo (min_y < bounds_min_y-12 ou >300f seguidos
 * abaixo da geometria). Rejeitado apos medir: reancorar epoi_idx
 * no EPOI mais perto apos respawn (ramo errado: t13/t24 travam).
 * Falha restante t20 (Donut Plains 1): deck da ponte ausente no
 * KCL do asset (x[-17,20] z[-89,-78] so agua kind11 y5,31; EPOI
 * passa no meio) -- jogador-IA e bots caem/respawnam em loop
 * cp5, botslap2=1/7. Antes passava mascarado por teleporte de
 * teste + anti-trava dos bots. Correcao e' do conversor/KCL.
 * Arena: rubber-band sem CPOI colapsava ai_limit p/ ~90 (gap =
 * -posicao); sem CPOI limite = teto base+adicao. IA de arena
 * persegue caixa (sem item) / oponente (com item) em vez de
 * circulo cego: b02/b03 bots dist 122-180 -> 955-1291 em 60 s.
 * Ghost identico (cp=1884), race_host_test identico. */
/* ---- Fase 17 frente ghost: divergencia de estado (assets-fase16)
 * Baseline fase 16 (KCL completo): 0/32 dist=54996 cp=1817
 * drifts=676 boosts=414 coll=430 resp=44 offroad=54379
 * air=14375. Re-medidos um a um os toggles DS11-16 desligados:
 * nenhum passa de cp=1818 (LANDING_SLOWDOWN); PANEL_ENTER
 * cp=1817 dist+568 boosts+15 (infiel, segue desligado);
 * SUBSTEP_X100=50 cp=1826 mas air 14375->28714 resp 44->92
 * (tunelamento, rejeitado). Hipoteses novas DS17_* (snap/tri/
 * teto/raio cru/gravidade/eased/ratio/limite/bounce/fim de
 * drift/tap/plano anterior/air tilt/hop/pick de chao): todas
 * cp<=1817 sozinhas, exceto contato (abaixo); ficam atras de
 * toggle. Achado: no primeiro contato de parede, zerar
 * drift_charge e turn_angle so' de frente (fwd_dot>0, mesmo
 * criterio que ja' cancelava boost/hitFactor) em vez de
 * sempre: CHARGE_HEADON cp=1826, TA_HEADON cp=1800, juntos
 * cp=1871 dist=57722 boosts=471 offroad=48228. Sobre isso:
 * DS15_GOALZERO (ResetKartTurnAndRadius) cp=1891 e
 * DS16_LANDING_SLOWDOWN (ApplyKartLanding) cp=1904
 * dist=58444 drifts=689 boosts=467 coll=437 resp=41
 * offroad=50304 air=14141. LIGADOS os quatro por padrao;
 * jogador autopilot t00 138,32s -> 133,48s (volta 4, bots
 * terminam), sem regressao. Rejeitados sobre a base nova:
 * VERTICAL cp=1907 mas autopilot 148,13s; PANEL_ENTER/THR15
 * cp=1904+ (infiel); AIR_TILT_DECAY cp=1908, PICK_SPECIAL
 * +2, CEIL10 cp=1915, CHARGE_AIR: constantes inventadas sem
 * prova da decompilacao, ficam atras de toggle. 0/32 seguem
 * nao terminando; proximo bloqueio segue estado inteiro DS. */
/* ---- Fase 19 frente A: staff ghost (assets-fase16) ----
 * Baseline fase 18: 0/32 dist=56127 cp=1864 drifts=670
 * boosts=445 coll=436 resp=38 offroad=52504 air=18113.
 * Divergencia precoce medida: 31/32 batem na parede ainda
 * na volta 1 (cp 2-15, 1a colisao mediana ~f650, GO=f180);
 * so 3/32 fecham a volta 1 (g001 +663f, g005 +4404f,
 * g023 +180f vs gravado); cp no frame final gravado e'
 * ~20% do necessario. Varredura completa dos 97 toggles
 * DS11-17 um a um sobre a base atual: melhores cp =
 * HITVEL_Q1 1905 (atraso de bounce 1f: INFIEL, original e'
 * prevPrev/2f -- segue desligado), SNAP_HI 1896 (constante
 * inventada, desligado), GRAV_FRAC 1888/VERTICAL 1885
 * (fiel fx12, mas autopilot fase18 133,48->148,13s:
 * desligado), BOUNCE_OFF 1878 (ablacao), SLOPE_ALWAYS/
 * AIR_TILT_DECAY 1876 (infieis), VELSCALE_OFF 1870
 * (infiel), PANEL_NOITEM 1868 (fiel: painel nao e' item
 * boost; autopilot identico; mas com PROJ_PREV cai p/
 * 1874, entao nao ligou junto), SPAWN=0 1878/HEADING_
 * THR8=0 1871 (remover fiel, rejeitado). Hipoteses novas
 * DS19_* (decompilacao kart_contact.c ApplyKartContact):
 * CONTACT_PROJ_PREV projeta mHitVelocity E mPrevHit-
 * Velocity fora da normal (caminho antigo so projetava
 * hit): cp 1864->1886 dist 56127->57219 boosts 445->460
 * air 18113->16407, 7 pistas melhoram/3 pioram/22 iguais
 * (g021 +14, g011 +8, g004/g007 +7; g031 -12). LIGADO.
 * BOUNCE_KIND21/BOUNCE_Y neutros (1864), SLOPE_FWD
 * (mForward.y, limiar 0xcd) cp1863: desligados atras de
 * toggle. Autopilot t00 (snapshot c/ frentes B/E em
 * andamento, base 120,83s): 122,38s volta 4 OK -- conferir
 * na integracao. 0/32 seguem nao terminando: bit-exato
 * pede estado inteiro DS (pos/vel/heading fx12 mundo,
 * esfera/prisma, tilt quaternion fx) -- pecas exatas
 * isoladas (PARAMS 1860, HEADING 1750, SURFACE 1844,
 * conjunto P+V+H+S 1736) pioram sem o conjunto completo. */
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "race.h"
#include "kart_collision.h"
#include "lakitu.h" /* front 18: rev/rocket start */
/* Fase 14: base DS13 consumindo o trailer FX14 (fx12 mundo cru
 * da ROM, sem o <<4 do asset modelo). PRISMRAW = prisma da
 * esfera com pos/normais de borda/third_offset originais do
 * KCL; GROUNDRAW = query de chao com vertices crus; SPAWNRAW =
 * spawn pos_x do KTPS cru. Padroes por medicao (log no topo). */
#ifndef DS14_PRISMRAW
#define DS14_PRISMRAW 0
#endif
#ifndef DS14_GROUNDRAW
#define DS14_GROUNDRAW 0
#endif
#ifndef DS14_SPAWNRAW
#define DS14_SPAWNRAW 0
#endif
/* Fase 15 frente A: divergencia de estado (log no topo).
 * Toggles de experimento, padrao por medicao nos 32 ghosts:
 * QUATBLEND = AdvanceKartQuaternionBlendFactor tambem no caminho
 * antigo (sem esfera o fator ficava 491 e 246 apos voo);
 * WALLUP = centro da esfera de parede com up do tilt (row1) em
 * vez da normal do chao; HOPEASE = ease do turn rate no hop;
 * GOALZERO = turn goal zera todo frame (caminho nao-DS12);
 * DRIFTRATE_ORDER = decay do drift rate antes do goal;
 * HITF_EVERY = hitFactor em todo frame de contato (caminho
 * antigo); RESPAWN_SLOT = respawn antigo cai no slot KTPJ do
 * checkpoint sem espera; ACCELCURVE = curva de aceleracao na
 * formula DS12 em unidades modelo. */
#ifndef DS15_QUATBLEND
#define DS15_QUATBLEND 0
#endif
#ifndef DS15_WALLUP
#define DS15_WALLUP 0
#endif
#ifndef DS15_HOPEASE
#define DS15_HOPEASE 0
#endif
#ifndef DS15_GOALZERO
#define DS15_GOALZERO 1 /* phase 17: on (cp 1871->1891) */
#endif
#ifndef DS15_DRIFTRATE_ORDER
#define DS15_DRIFTRATE_ORDER 0
#endif
#ifndef DS15_HITF_EVERY
#define DS15_HITF_EVERY 0
#endif
#ifndef DS15_RESPAWN_SLOT
#define DS15_RESPAWN_SLOT 0
#endif
#ifndef DS15_ACCELCURVE
#define DS15_ACCELCURVE 0
#endif
/* lote 2: LANDING_OLD bounce de pouso no caminho antigo;
 * EASED_AIR ease do eased_fwd tambem no ar; HOPDIR0_NOYAW sem
 * giro de hop sem direcao; TURNANGLE_RESET turnAngle inicial =
 * diff do hop (sem somar); STARTBOOST_NOITEM/MUSH_NOITEM boost
 * de largada/cogumelo como mini (limite c/ superficie);
 * RATIO_SPEED ratio = speed/limite; LIMIT_NOGF limite sem
 * groundFactor (ablacao); VELSCALE_OFF sem velocityScale do ar;
 * SUBSTEP_X100 passo maximo de integracao XZ (x100 unid.);
 * SNAP_HI snap de chao ate +0,6; GRAV_FRAC gravidade fx12
 * mundo acumulada em vert_x (so gravidade/hop/reset). */
#ifndef DS15_LANDING_OLD
#define DS15_LANDING_OLD 0
#endif
#ifndef DS15_EASED_AIR
#define DS15_EASED_AIR 0
#endif
#ifndef DS15_HOPDIR0_NOYAW
#define DS15_HOPDIR0_NOYAW 0
#endif
#ifndef DS15_TURNANGLE_RESET
#define DS15_TURNANGLE_RESET 0
#endif
#ifndef DS15_STARTBOOST_NOITEM
#define DS15_STARTBOOST_NOITEM 0
#endif
#ifndef DS15_MUSH_NOITEM
#define DS15_MUSH_NOITEM 0
#endif
#ifndef DS15_RATIO_SPEED
#define DS15_RATIO_SPEED 0
#endif
#ifndef DS15_LIMIT_NOGF
#define DS15_LIMIT_NOGF 0
#endif
#ifndef DS15_VELSCALE_OFF
#define DS15_VELSCALE_OFF 0
#endif
#ifndef DS15_SUBSTEP_X100
#define DS15_SUBSTEP_X100 12
#endif
#ifndef DS15_SNAP_HI
#define DS15_SNAP_HI 0
#endif
#ifndef DS15_GRAV_FRAC
#define DS15_GRAV_FRAC 0
#endif
/* lote 3: SPAWN_YAWRAW yaw do KTPS cru; SPAWN_POSRAW posicao
 * modelo do KTPS cru (>>4); HITVEL_Q1 bounce com atraso de 1
 * frame; WALL_PASSES passadas da esfera de parede; TAP_GT10
 * carga exige tap_timer>10; CHARGE_AIR carga tambem no ar;
 * CONTACT_HEADING_OFF/BOUNCE_OFF ablacoe; GHOST_OFF frame das
 * teclas do ghost (179+frame padrao). */
#ifndef DS15_SPAWN_YAWRAW
#define DS15_SPAWN_YAWRAW 0
#endif
#ifndef DS15_SPAWN_POSRAW
#define DS15_SPAWN_POSRAW 0
#endif
#ifndef DS15_HITVEL_Q1
#define DS15_HITVEL_Q1 0
#endif
#ifndef DS15_WALL_PASSES
#define DS15_WALL_PASSES 2
#endif
#ifndef DS15_TAP_GT10
#define DS15_TAP_GT10 0
#endif
#ifndef DS15_CHARGE_AIR
#define DS15_CHARGE_AIR 0
#endif
#ifndef DS15_CONTACT_HEADING_OFF
#define DS15_CONTACT_HEADING_OFF 0
#endif
#ifndef DS15_BOUNCE_OFF
#define DS15_BOUNCE_OFF 0
#endif
#ifndef DS15_GHOST_OFF
#define DS15_GHOST_OFF 179
#endif
/* lote 4: SPAWN_POSRAW_ROUND KTPS cru arredondado p/ modelo;
 * SLOPE_THR limiar do DS11_SLOPE; EASED_NORM normaliza eased;
 * PANEL_ENTER painel sem refresh continuo; SURF_EXACT
 * suavizacao mul12r 1228 no motion; HOP_VEL_SET hop fixa
 * vel[1] em vez de somar. */
#ifndef DS15_SPAWN_POSRAW_ROUND
#define DS15_SPAWN_POSRAW_ROUND 0
#endif
#ifndef DS15_SLOPE_THR
#define DS15_SLOPE_THR 0 /* phase 15: without limiar (cp 1844->1852) */
#endif
#ifndef DS15_SLOPE_FACTOR
#define DS15_SLOPE_FACTOR 26
#endif
#ifndef DS15_EASED_NORM
#define DS15_EASED_NORM 0
#endif
#ifndef DS15_PANEL_ENTER
#define DS15_PANEL_ENTER 0
#endif
#ifndef DS15_PANEL_THR
#define DS15_PANEL_THR 30
#endif
#ifndef DS15_PANEL_FRAMES
#define DS15_PANEL_FRAMES 60
#endif
#ifndef DS15_PANEL_NOITEM
#define DS15_PANEL_NOITEM 0
#endif
#ifndef DS15_SURF_EXACT
#define DS15_SURF_EXACT 0
#endif
#ifndef DS15_HOP_VEL_SET
#define DS15_HOP_VEL_SET 0
#endif
/* lote 5: PANEL_KIND painel so kind 7/18/19 (motion);
 * PANEL_COLLISION painel na colisao (snap de chao, refresh
 * todo frame, sem o do motion); SLOPE_ALWAYS slope tambem
 * fora do coast (apos atualizar speed, caminho nao-PARAMS). */
#ifndef DS15_PANEL_KIND
#define DS15_PANEL_KIND 0
#endif
#ifndef DS15_PANEL_COLLISION
#define DS15_PANEL_COLLISION 0
#endif
#ifndef DS15_SLOPE_ALWAYS
#define DS15_SLOPE_ALWAYS 0
#endif
/* Fase 16 frente C: divergencia de estado, hipoteses novas
 * (log no topo; todos padrao 0 = baseline fase 15 bit a bit).
 * JUMP_CLEAR limpa jump_limit no snap de chao (CollideKart-
 * WithCourse limpa KART_DRIVE_JUMP_PAD em todo ground hit;
 * caminho antigo nunca limpava). VERT_RESET_KIND19 reset
 * vertical -0x2b9 so kind19 (ON_BOOST_SURFACE), nao grupo 8.
 * BOOST_FLOOR piso 0x8800 kind18/19 no motion. PANEL_NO_
 * SPEEDFLOOR sem speed=2176 instantaneo do kind18.
 * BOOST_TIMER_MAX StartKartBoost timer=max e mini nao limpa
 * ITEM_BOOST. PANEL_TIMER60 timer=60 incondicional no painel.
 * HOP_STEER_FRAMES (0=off) hop-steer so N frames, depois giro
 * de ar; HOP_EASE ease p/ goal 0 durante o hop-steer.
 * AIRDRIFT_GOAL0/GOAL_VEL0 goal 0 nesses casos (ResetKartTurn-
 * AndRadius). LOWSPEED goal 0 + turnAngle avanca no giro
 * parado. CONTACT_SIDE deflexao de heading no contato lateral.
 * HEADING_THR8 limiar 0x14 unid. TURN_EASE_ROUND ease
 * arredondado. LANDING_SLOWDOWN freio de pouso (air>20).
 * GHOST_PREV bordas do ghost desde a contagem. TAP_GROUND
 * timer de carga so driftando no chao. TURN_RATES_RAW taxas
 * de giro do KPX cru convertidas. SURF_CHAR_ROUND fator do
 * personagem arredondado. */
#ifndef DS16_JUMP_CLEAR
#define DS16_JUMP_CLEAR 1 /* 2026-12-22: decomp clears flag in all ground hit; ghost identico */
#endif
#ifndef DS16_VERT_RESET_KIND19
#define DS16_VERT_RESET_KIND19 1 /* on: cp 1870->1882 */
#endif
#ifndef DS16_BOOST_FLOOR
#define DS16_BOOST_FLOOR 1 /* 2026-12-22: piso 0x8800 kind18/19 of the decomp */
#endif
#ifndef DS16_PANEL_NO_SPEEDFLOOR
#define DS16_PANEL_NO_SPEEDFLOOR 1 /* 2026-12-22: original not does speed instantaneo no kind18 */
#endif
#ifndef DS16_BOOST_TIMER_MAX
#define DS16_BOOST_TIMER_MAX 0
#endif
#ifndef DS16_PANEL_TIMER60
#define DS16_PANEL_TIMER60 0
#endif
#ifndef DS16_HOP_STEER_FRAMES
#define DS16_HOP_STEER_FRAMES 0
#endif
#ifndef DS16_HOP_EASE
#define DS16_HOP_EASE 0
#endif
#ifndef DS16_AIRDRIFT_GOAL0
#define DS16_AIRDRIFT_GOAL0 0
#endif
#ifndef DS16_GOAL_VEL0
#define DS16_GOAL_VEL0 0
#endif
#ifndef DS16_LOWSPEED
#define DS16_LOWSPEED 0
#endif
#ifndef DS16_CONTACT_SIDE
#define DS16_CONTACT_SIDE 0
#endif
#ifndef DS16_HEADING_THR8
#define DS16_HEADING_THR8 1 /* on: cp 1870->1874; juntos 1884 */
#endif
#ifndef DS16_TURN_EASE_ROUND
#define DS16_TURN_EASE_ROUND 0
#endif
#ifndef DS16_LANDING_SLOWDOWN
#define DS16_LANDING_SLOWDOWN 1 /* phase 17: on (cp +13) */
#endif
#ifndef DS16_GHOST_PREV
#define DS16_GHOST_PREV 0
#endif
#ifndef DS16_TAP_GROUND
#define DS16_TAP_GROUND 0
#endif
#ifndef DS16_TURN_RATES_RAW
#define DS16_TURN_RATES_RAW 0
#endif
#ifndef DS16_SURF_CHAR_ROUND
#define DS16_SURF_CHAR_ROUND 0
#endif

/* Fase 17 frente ghost: divergencia de estado, hipoteses novas
 * (log no topo; padrao = baseline fase 16 bit a bit).
 * SUBSTEP_REM resto vel/sub nao se perde. SNAP_* limiares do
 * snap (inventados +0,35/-1,0/vel<=0,02). TRI_TOL tolerancia
 * baricentrica. GROUND_CEIL teto ymax+2,0. WALL_RADIUS_RAW
 * raio KPX cru float. GRAV/VRESET verticais modelo truncados
 * (0x2b9/0xd9d>>4). TURNRET retorno turnAngle 200u.
 * EASED_Y_EASE ease no Y. VELLEN_NOCLAMP sem clamp pre-ratio.
 * LIMIT_FALL_NOCLAMPUP limite caindo nao volta no frame.
 * BOUNCE_ANY into!=0. DRIFT_END_SPEED fim por speed.
 * TAP_INIT timer carga. WALL_NO_PREV_BEHIND sem descarte
 * plano anterior. AIR_TILT_DECAY tilt volta a 0. HOP_GRAV_
 * SKIP sem gravidade no hop. GROUND_PICK_SPECIAL kind
 * especial vence perto. CONTACT_KEEP_* ablacoe contato. */
#ifndef DS17_SUBSTEP_REM
#define DS17_SUBSTEP_REM 0
#endif
#ifndef DS17_SNAP_HI_X100
#define DS17_SNAP_HI_X100 35
#endif
#ifndef DS17_SNAP_LO_X100
#define DS17_SNAP_LO_X100 100
#endif
#ifndef DS17_SNAP_VEL_X1000
#define DS17_SNAP_VEL_X1000 20
#endif
#ifndef DS17_TRI_TOL
#define DS17_TRI_TOL 64
#endif
#ifndef DS17_GROUND_CEIL_X10
#define DS17_GROUND_CEIL_X10 20
#endif
#ifndef DS17_WALL_RADIUS_RAW
#define DS17_WALL_RADIUS_RAW 0
#endif
#ifndef DS17_GRAV
#define DS17_GRAV 44
#endif
#ifndef DS17_VRESET
#define DS17_VRESET 218
#endif
#ifndef DS17_VRESET19
#define DS17_VRESET19 44
#endif
#ifndef DS17_TURNRET
#define DS17_TURNRET 79
#endif
#ifndef DS17_EASED_Y_EASE
#define DS17_EASED_Y_EASE 0
#endif
#ifndef DS17_VELLEN_NOCLAMP
#define DS17_VELLEN_NOCLAMP 0
#endif
#ifndef DS17_LIMIT_FALL_NOCLAMPUP
#define DS17_LIMIT_FALL_NOCLAMPUP 0
#endif
#ifndef DS17_BOUNCE_ANY
#define DS17_BOUNCE_ANY 0
#endif
#ifndef DS17_DRIFT_END_SPEED
#define DS17_DRIFT_END_SPEED 0
#endif
#ifndef DS17_TAP_INIT
#define DS17_TAP_INIT 10
#endif
#ifndef DS17_WALL_NO_PREV_BEHIND
#define DS17_WALL_NO_PREV_BEHIND 0
#endif
#ifndef DS17_AIR_TILT_DECAY
#define DS17_AIR_TILT_DECAY 0
#endif
#ifndef DS17_HOP_GRAV_SKIP
#define DS17_HOP_GRAV_SKIP 0
#endif
#ifndef DS17_GROUND_PICK_SPECIAL
#define DS17_GROUND_PICK_SPECIAL 0
#endif
#ifndef DS17_CONTACT_KEEP_TURNANGLE
#define DS17_CONTACT_KEEP_TURNANGLE 0
#endif
#ifndef DS17_CONTACT_KEEP_CHARGE
#define DS17_CONTACT_KEEP_CHARGE 0
#endif
#ifndef DS17_CONTACT_CHARGE_HEADON
#define DS17_CONTACT_CHARGE_HEADON 1 /* phase 17: on */
#endif
#ifndef DS17_CONTACT_TA_HEADON
#define DS17_CONTACT_TA_HEADON 1 /* phase 17: on */
#endif
/* Fase 19 frente A (ghost): hipoteses fieis novas.
 * CONTACT_PROJ_PREV: ApplyKartContact projeta mHitVelocity
 * E mPrevHitVelocity fora da normal (caminho antigo so
 * hit) -- ligado, cp 1864->1886 (log no topo).
 * BOUNCE_KIND21: baseSpeedLimitHitFactor==1 (kind21) nao
 * bounceia. BOUNCE_Y: normalVelocity.y no hit_vel[1]
 * (original: mVerticalSpeed += y). SLOPE_FWD: slope do
 * coast com mForward.y e limiar 0xcd (original), em vez
 * de eased_fwd[1] sem limiar. Ultimos tres neutros/
 * piores medidos: padrao 0. */
#ifndef DS19_CONTACT_PROJ_PREV
#define DS19_CONTACT_PROJ_PREV 1 /* phase 19: on */
#endif
#ifndef DS19_BOUNCE_KIND21
#define DS19_BOUNCE_KIND21 0
#endif
#ifndef DS19_BOUNCE_Y
#define DS19_BOUNCE_Y 0
#endif
#ifndef DS19_SLOPE_FWD
#define DS19_SLOPE_FWD 0
#endif

/* records do trailer GHO1 sao memcpy direto do file */
_Static_assert(sizeof(KartParamsX) == 44, "KPX");
_Static_assert(sizeof(RaceCheckpointX) == 20, "CPOIX");
_Static_assert(sizeof(RaceKtpjX) == 16, "KTPJX");
_Static_assert(sizeof(RacePlacement) == 28, "KTPC");
_Static_assert(sizeof(RaceObjX) == 40, "OBJIX");
_Static_assert(sizeof(RacePathGroup) == 4, "PATH");
_Static_assert(sizeof(RacePoit) == 20, "POIT");
_Static_assert(sizeof(RaceKclPosX) == 12, "KCLPOS");
_Static_assert(sizeof(RaceKclNrmX) == 6, "KCLNRM");
_Static_assert(sizeof(RaceKclPrismX) == 16, "KCLPRI");
_Static_assert(sizeof(RaceKtpRaw) == 24, "KTPSX/KTPJR");
_Static_assert(sizeof(RaceCpoiRaw) == 16, "CPOIR");
_Static_assert(sizeof(KartParams) == 152, "KartParam");
_Static_assert(sizeof(RaceEpat) == 12, "EPAT/CPAT/IPAT");
_Static_assert(sizeof(RaceArea) == 72, "AREA");

static fx32 fx_mul(fx32 a, fx32 b) { return (fx32)(((s64)a * b) >> 12); }
/* integracao 19: <<k em valor com sinal virou *2^k (UBSan:
 * shift de negativo/overflow); ghost cp identico apos. */
static fx32 fx_div(fx32 a, fx32 b) { return b ? (fx32)(((s64)a * (1 << 12)) / b) : 0; }
static fx32 fx_abs(fx32 a) { return a < 0 ? -a : a; }
static fx32 fx_clamp(fx32 v, fx32 lo, fx32 hi)
{ return v < lo ? lo : (v > hi ? hi : v); }

/* sin/cos fx32 by table (1024 entries, generated 1x with libm). */
static fx32 sin_tab[1024];
static int sin_ready = 0;
static void sin_init(void)
{
    if (sin_ready) return;
    for (int i = 0; i < 1024; i++)
        sin_tab[i] = FX(sinf((float)i * 6.2831853f / 1024.0f));
    sin_ready = 1;
}
static fx32 fx_sin(fx32 rad)
{
    sin_init();
    /* interpolacao linear: sem ela a direcao quantizava em
     * passos de 0,006 rad (erro de trajetoria do ghost) */
    s64 pos = ((s64)rad * 1024 * 256) / 25736;
    s64 idx = pos >> 8;
    int frac = (int)(pos & 255);
    idx %= 1024; if (idx < 0) idx += 1024;
    fx32 a = sin_tab[idx], b = sin_tab[(idx + 1) & 1023];
    return a + (fx32)(((s64)(b - a) * frac) >> 8);
}
static fx32 fx_cos(fx32 rad) { return fx_sin(rad + 6434); } /* +pi/2 */

/* ---------------- loader race.mk2r ---------------- */
static u16 rd16(const u8 *p) { u16 v; memcpy(&v, p, 2); return v; }
static u32 rd32(const u8 *p) { u32 v; memcpy(&v, p, 4); return v; }
static s32 rds32(const u8 *p) { s32 v; memcpy(&v, p, 4); return v; }

static void grid_build(RaceData *rd);
/* phase 17 front MapObj (definicoes after bot_input) */
static void mapobj_init(Race *race);
static void mapobj_update(Race *race);
static void mapobj_collide(Race *race);

/* Fase 13: prisma KCL a partir dos vertices exportados.
 * Normal de borda = cross(aresta, normal do plano) normalizada
 * (aponta p/ fora quando o winding acompanha a normal; se o
 * winding for oposto, inverte). Interior: dot(rel, en)<=0 nas
 * arestas incidentes a v0 e dot(rel, en[2])<=third_offset. */
static void tri_prism_init(RaceTri *t)
{
    float n[3] = { t->normal[0] / 4096.0f, t->normal[1] / 4096.0f,
                   t->normal[2] / 4096.0f };
    float v[3][3];
    for (int k = 0; k < 3; k++)
        for (int a = 0; a < 3; a++) v[k][a] = FXF(t->v[k * 3 + a]);
    float e1[3], e2[3], g[3];
    for (int a = 0; a < 3; a++) {
        e1[a] = v[1][a] - v[0][a];
        e2[a] = v[2][a] - v[0][a];
    }
    g[0] = e1[1] * e2[2] - e1[2] * e2[1];
    g[1] = e1[2] * e2[0] - e1[0] * e2[2];
    g[2] = e1[0] * e2[1] - e1[1] * e2[0];
    float flip = (g[0] * n[0] + g[1] * n[1] + g[2] * n[2]) < 0.0f
                 ? -1.0f : 1.0f;
    static const int edges[3][2] = { {0, 1}, {2, 0}, {1, 2} };
    for (int e = 0; e < 3; e++) {
        float ev[3], c[3];
        for (int a = 0; a < 3; a++)
            ev[a] = v[edges[e][1]][a] - v[edges[e][0]][a];
        c[0] = (ev[1] * n[2] - ev[2] * n[1]) * flip;
        c[1] = (ev[2] * n[0] - ev[0] * n[2]) * flip;
        c[2] = (ev[0] * n[1] - ev[1] * n[0]) * flip;
        float l = sqrtf(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
        for (int a = 0; a < 3; a++)
            t->edge_normal[e][a] = l > 0.0001f
                ? (s16)(c[a] / l * 4096.0f +
                        (c[a] >= 0 ? 0.5f : -0.5f)) : 0;
    }
    s64 off = 0;
    for (int a = 0; a < 3; a++)
        off += (s64)((t->v[3 + a] - t->v[a]) * (1 << 4)) *
               t->edge_normal[2][a];
    t->third_offset = (s32)(off >> 12);
}

/* Fase 16 (todas as pistas): rota dos bots sem EPAT (fallback da
 * frente E p/ asset antigo; com EPA1 vale build_epoi_next_epat).
 * Sem o trailer o EPOI chega como segmentos
 * contiguos de rotas alternativas (ex.: t06 e65-71 e e72-78 sao
 * duas laterais paralelas; t09 mistura rota de cima e de baixo).
 * Seguir i+1 cego mandava o bot p/ o inicio da rota paralela:
 * alvo atras do kart, parede, volta nunca fecha (9 pistas). Aqui:
 * dentro do segmento (salto <=45) vale i+1; na juncao (salto >45)
 * liga no ponto geometricamente a frente na direcao de viagem
 * (score dist x (1,6-dot), dy pesa x2), se bem mais perto que o
 * salto. Salto com dy>30 e KTPC = voo de canhao (t06 e2->e3):
 * mantem i+1. Juncao que fechar ciclo sem passar pelo e0 e'
 * revertida p/ i+1 (t13 e63<->e95, t22 e94<->e103). */
static float epoi_dist(const RaceData *rd, int i, int j)
{
    float dx = FXF(rd->epoi[j].pos[0] - rd->epoi[i].pos[0]);
    float dy = FXF(rd->epoi[j].pos[1] - rd->epoi[i].pos[1]);
    float dz = FXF(rd->epoi[j].pos[2] - rd->epoi[i].pos[2]);
    return sqrtf(dx * dx + dz * dz) + (dy < 0 ? -dy : dy) * 2.0f;
}
/* Fase 16 frente E: links reais do EPAT (trailer EPA1), como o
 * BuildCourseMapRaceRouteLinks da decompilacao: ponto interno da
 * rota liga i+1; ultimo ponto liga o 1o ponto de cada rota de
 * next_routes (255 = nenhuma, duplicata conta 1x como no original,
 * cuja recursao retorna se o previous ja esta registrado).
 * epoi_prev = 1a opcao anterior (i-1 na rota; 1o ponto: ultimo da
 * 1a rota de prev_routes). Rota sem next/prev valido (nao existe
 * na ROM europeia) cai p/ (i+1)%n / (i+n-1)%n naquele ponto.
 * EPAT invalido (rota vazia/fora, link >= count, cobertura de
 * EPOI != exatamente 1x) = retorna 0 sem deixar nada alocado e o
 * chamador usa a heuristica da frente C. */
static int build_epoi_next_epat(RaceData *rd)
{
    int n = rd->epoi_count, nr = rd->epat_count;
    if (!rd->epat || nr <= 0 || n <= 0) return 0;
    char *cover = calloc(n, 1);
    if (!cover) return 0;
    for (int r = 0; r < nr; r++) {
        const RaceEpat *rt = &rd->epat[r];
        if (rt->entry_count == 0 ||
            (int)rt->first_entry + rt->entry_count > n) {
            free(cover); return 0;
        }
        for (int s = 0; s < 3; s++) {
            if (rt->next_routes[s] != 255 &&
                rt->next_routes[s] >= nr) { free(cover); return 0; }
            if (rt->prev_routes[s] != 255 &&
                rt->prev_routes[s] >= nr) { free(cover); return 0; }
        }
        for (int i = rt->first_entry;
             i < rt->first_entry + rt->entry_count; i++)
            cover[i]++;
    }
    for (int i = 0; i < n; i++)
        if (cover[i] != 1) { free(cover); return 0; }
    free(cover);
    rd->epoi_next = malloc(sizeof(int) * n);
    rd->epoi_next_alt = malloc(sizeof(int) * n * 3);
    rd->epoi_next_cnt = malloc(sizeof(int) * n);
    rd->epoi_prev = malloc(sizeof(int) * n);
    if (!rd->epoi_next || !rd->epoi_next_alt ||
        !rd->epoi_next_cnt || !rd->epoi_prev) {
        free(rd->epoi_next); free(rd->epoi_next_alt);
        free(rd->epoi_next_cnt); free(rd->epoi_prev);
        rd->epoi_next = NULL; rd->epoi_next_alt = NULL;
        rd->epoi_next_cnt = NULL; rd->epoi_prev = NULL;
        return 0;
    }
    for (int r = 0; r < nr; r++) {
        const RaceEpat *rt = &rd->epat[r];
        int first = rt->first_entry;
        int last = first + rt->entry_count - 1;
        for (int i = first; i <= last; i++) {
            int cnt = 0;
            if (i < last) {
                rd->epoi_next_alt[i * 3] = i + 1;
                cnt = 1;
            } else {
                for (int s = 0; s < 3; s++) {
                    int nx = rt->next_routes[s];
                    if (nx == 255) continue;
                    int tgt = rd->epat[nx].first_entry;
                    int dup = 0;
                    for (int j = 0; j < cnt; j++)
                        if (rd->epoi_next_alt[i * 3 + j] == tgt)
                            dup = 1;
                    if (!dup) rd->epoi_next_alt[i * 3 + cnt++] = tgt;
                }
                if (cnt == 0) {
                    rd->epoi_next_alt[i * 3] = (i + 1) % n;
                    cnt = 1;
                }
            }
            for (int j = cnt; j < 3; j++)
                rd->epoi_next_alt[i * 3 + j] = -1;
            rd->epoi_next_cnt[i] = cnt;
            rd->epoi_next[i] = rd->epoi_next_alt[i * 3];
            if (i > first) {
                rd->epoi_prev[i] = i - 1;
            } else {
                int pv = -1;
                for (int s = 0; s < 3 && pv < 0; s++)
                    if (rt->prev_routes[s] != 255)
                        pv = rt->prev_routes[s];
                rd->epoi_prev[i] = pv >= 0
                    ? rd->epat[pv].first_entry +
                      rd->epat[pv].entry_count - 1
                    : (i + n - 1) % n;
            }
        }
    }
    return 1;
}
static void build_epoi_next(RaceData *rd)
{
    int n = rd->epoi_count;
    rd->epoi_next = NULL;
    if (n <= 0) return;
    if (build_epoi_next_epat(rd)) return;
    rd->epoi_next = malloc(sizeof(int) * n);
    if (!rd->epoi_next) return;
    for (int i = 0; i < n; i++)
        rd->epoi_next[i] = (i + 1) % n;
    /* Constroi a rota a partir do e0 evitando revisitar ponto:
     * segmento contiguo segue i+1; juncao (salto >45 ou i+1 ja
     * visitado) escolhe o candidato a frente nao visitado com
     * menor score = dist*(1,6-dot) + salto de indice (o salto
     * penaliza pular p/ segmento alternativo distante no arquivo:
     * t06 e71 prefere e79, a fusao, a e154, outra rota). Fora da
     * rota construida fica i+1 (bot nao deveria cair la). */
    char *visited = calloc(n, 1);
    if (!visited) return;
    int cur = 0;
    for (int step = 0; step < n; step++) {
        visited[cur] = 1;
        int nx = (cur + 1) % n;
        float seg = epoi_dist(rd, cur, nx);
        float sdx = FXF(rd->epoi[nx].pos[0] - rd->epoi[cur].pos[0]);
        float sdz = FXF(rd->epoi[nx].pos[2] - rd->epoi[cur].pos[2]);
        float seg_xz = sqrtf(sdx * sdx + sdz * sdz);
        float dy = FXF(rd->epoi[nx].pos[1] - rd->epoi[cur].pos[1]);
        float spx = FXF(rd->epoi[cur].pos[0] - rd->spawn[0]);
        float spz = FXF(rd->epoi[cur].pos[2] - rd->spawn[2]);
        int near_spawn = spx * spx + spz * spz < 40.0f * 40.0f;
        int cannon = (dy > 30.0f || dy < -30.0f) &&
                     rd->ktpc_count > 0 && !near_spawn;
        int junction = !cannon &&
                       (seg_xz > 55.0f || (visited[nx] && nx != 0));
        if (!junction) {
            rd->epoi_next[cur] = nx;
            if (nx == 0) break;
            cur = nx;
            continue;
        }
        int pv = (cur + n - 1) % n;
        float dirx = FXF(rd->epoi[cur].pos[0] - rd->epoi[pv].pos[0]);
        float dirz = FXF(rd->epoi[cur].pos[2] - rd->epoi[pv].pos[2]);
        float dl = sqrtf(dirx * dirx + dirz * dirz) + 0.001f;
        dirx /= dl; dirz /= dl;
        int best = -1; float bs = 1e30f;
        for (int j = 0; j < n; j++) {
            if (j == cur || (visited[j] && j != 0)) continue;
            float dx = FXF(rd->epoi[j].pos[0] - rd->epoi[cur].pos[0]);
            float dz = FXF(rd->epoi[j].pos[2] - rd->epoi[cur].pos[2]);
            float l = sqrtf(dx * dx + dz * dz);
            if (l < 3.0f) continue;
            float dot = (dx * dirx + dz * dirz) / l;
            if (dot < 0.2f) continue;
            int jump = (j - cur + n) % n;
            float sc = epoi_dist(rd, cur, j) * (1.6f - dot) +
                       (float)jump * 0.3f;
            if (sc < bs) { bs = sc; best = j; }
        }
        if (best < 0 || (best != 0 && bs >= seg * 0.6f + 60.0f))
            best = visited[nx] ? 0 : nx;
        rd->epoi_next[cur] = best;
        if (best == 0) break;
        cur = best;
    }
    free(visited);
}
/* Fase 19 frente E: links da rota de item (IPOI/IPAT), mesmo
 * desenho do EPAT (BuildCourseMapItemRouteLinks): ponto interno
 * i+1; ultimo da rota liga o 1o ponto de cada rota seguinte
 * (exceto voltar p/ a rota 0 no meio -- no original o link p/
 * rota 0 fecha o ciclo, igual aqui). Sem IPAT valido (asset
 * antigo) cai p/ i+1 com wrap, que e' a ordem do arquivo. */
static void build_ipoi_next(RaceData *rd)
{
    int n = rd->ipoi_count, nr = rd->ipat_count;
    rd->ipoi_next = NULL; rd->ipoi_next_alt = NULL;
    rd->ipoi_next_cnt = NULL;
    if (n <= 0) return;
    rd->ipoi_next = malloc(sizeof(int) * n);
    rd->ipoi_next_alt = malloc(sizeof(int) * n * 3);
    rd->ipoi_next_cnt = malloc(sizeof(int) * n);
    if (!rd->ipoi_next || !rd->ipoi_next_alt || !rd->ipoi_next_cnt) {
        free(rd->ipoi_next); free(rd->ipoi_next_alt);
        free(rd->ipoi_next_cnt);
        rd->ipoi_next = NULL; rd->ipoi_next_alt = NULL;
        rd->ipoi_next_cnt = NULL;
        return;
    }
    for (int i = 0; i < n; i++) {
        rd->ipoi_next[i] = (i + 1) % n;
        rd->ipoi_next_alt[i * 3] = (i + 1) % n;
        rd->ipoi_next_alt[i * 3 + 1] = -1;
        rd->ipoi_next_alt[i * 3 + 2] = -1;
        rd->ipoi_next_cnt[i] = 1;
    }
    if (!rd->ipat || nr <= 0) return;
    char *cover = calloc(n, 1);
    if (!cover) return;
    for (int r = 0; r < nr; r++) {
        const RaceEpat *rt = &rd->ipat[r];
        if (rt->entry_count == 0 ||
            (int)rt->first_entry + rt->entry_count > n) {
            free(cover); return;
        }
        for (int s = 0; s < 3; s++)
            if (rt->next_routes[s] != 255 &&
                rt->next_routes[s] >= nr) { free(cover); return; }
        for (int i = rt->first_entry;
             i < rt->first_entry + rt->entry_count; i++)
            cover[i]++;
    }
    for (int i = 0; i < n; i++)
        if (cover[i] != 1) { free(cover); return; }
    free(cover);
    for (int r = 0; r < nr; r++) {
        const RaceEpat *rt = &rd->ipat[r];
        int last = rt->first_entry + rt->entry_count - 1;
        int cnt = 0;
        for (int s = 0; s < 3; s++) {
            int nx = rt->next_routes[s];
            if (nx == 255) continue;
            int tgt = rd->ipat[nx].first_entry;
            int dup = 0;
            for (int j = 0; j < cnt; j++)
                if (rd->ipoi_next_alt[last * 3 + j] == tgt) dup = 1;
            if (!dup) rd->ipoi_next_alt[last * 3 + cnt++] = tgt;
        }
        if (cnt == 0) {
            rd->ipoi_next_alt[last * 3] = (last + 1) % n;
            cnt = 1;
        }
        for (int j = cnt; j < 3; j++)
            rd->ipoi_next_alt[last * 3 + j] = -1;
        rd->ipoi_next_cnt[last] = cnt;
        rd->ipoi_next[last] = rd->ipoi_next_alt[last * 3];
    }
}
static int epoi_next_of(const RaceData *rd, int i)
{
    if (rd->epoi_next && i >= 0 && i < rd->epoi_count)
        return rd->epoi_next[i];
    return rd->epoi_count > 0 ? (i + 1) % rd->epoi_count : 0;
}
static int epoi_prev_of(const RaceData *rd, int i)
{
    if (rd->epoi_prev && i >= 0 && i < rd->epoi_count)
        return rd->epoi_prev[i];
    return rd->epoi_count > 0
        ? (i + rd->epoi_count - 1) % rd->epoi_count : 0;
}

int race_data_load(RaceData *rd, const void *bufv, u32 size)
{
    const u8 *buf = (const u8 *)bufv;
    memset(rd, 0, sizeof(*rd));
    if (!buf || size < 72 || memcmp(buf, "MK2R", 4) != 0) return -1;
    int ver = rd16(buf + 4);
    if (ver < 1 || ver > 3) return -2;
    int n_kcl = (int)rd32(buf + 8), n_epoi = (int)rd32(buf + 12);
    int n_cpoi = (int)rd32(buf + 16), n_obji = (int)rd32(buf + 20);
    int n_ktpj = (int)rd32(buf + 24);
    u32 o_kcl = rd32(buf + 28), o_epoi = rd32(buf + 32);
    u32 o_cpoi = rd32(buf + 36), o_obji = rd32(buf + 40);
    u32 o_ktpj = rd32(buf + 44);
    if (n_kcl <= 0 || n_kcl > RACE_MAX_KCL || n_epoi < 0 ||
        n_epoi > RACE_MAX_EPOI || n_cpoi < 0 || n_cpoi > RACE_MAX_CPOI ||
        n_obji > RACE_MAX_OBJI || n_ktpj > RACE_MAX_KTPJ) return -3;
    if (o_kcl + (u32)n_kcl * 48 > size || o_epoi + (u32)n_epoi * 16 > size ||
        o_cpoi + (u32)n_cpoi * 16 > size || o_obji + (u32)n_obji * 24 > size ||
        o_ktpj + (u32)n_ktpj * 16 > size) return -4;
    rd->tris = malloc(sizeof(RaceTri) * n_kcl);
    rd->epoi = malloc(sizeof(RacePoint) * (n_epoi ? n_epoi : 1));
    rd->cpoi = malloc(sizeof(RaceCheckpoint) * (n_cpoi ? n_cpoi : 1));
    rd->obji = malloc(sizeof(RaceObj) * (n_obji ? n_obji : 1));
    rd->ktpj = malloc(sizeof(RacePoint) * (n_ktpj ? n_ktpj : 1));
    if (!rd->tris || !rd->epoi || !rd->cpoi || !rd->obji || !rd->ktpj)
        return -5;
    for (int i = 0; i < 3; i++) {
        rd->spawn[i] = rds32(buf + 48 + 4 * i);
        rd->bounds_min[i] = 0x7fffffff; rd->bounds_max[i] = -0x7fffffff;
    }
    rd->spawn_yaw_deg = rds32(buf + 60);
    for (int i = 0; i < n_kcl; i++) {
        const u8 *t = buf + o_kcl + i * 48;
        RaceTri *o = &rd->tris[i];
        for (int j = 0; j < 9; j++) o->v[j] = rds32(t + 4 * j);
        for (int j = 0; j < 3; j++) {
            s16 nv; memcpy(&nv, t + 36 + 2 * j, 2); o->normal[j] = nv;
        }
        o->attr = rd16(t + 42); o->surface = t[44];
        o->prism_idx = -1;
        o->group = (ver >= 2) ? t[45] : (o->surface == 1 ? 3 : 0);
        /* parede de verdade = kinds 8/9/14/16/21 (COURSE_HIT_WALL
         * 0x214300 da decompilacao). O conversor marcava qualquer
         * tri inclinado (normal.y<=0,7) como parede: curva com
         * banking/offroad inclinado virava parede e sumia do chao. */
        {
            int kind = (o->attr >> 8) & 0x1f;
            if (kind == 8 || kind == 9 || kind == 14 || kind == 16 ||
                kind == 21)
                o->surface = 2;
            else if (o->surface == 2)
                o->surface = (o->group >= 2 && o->group <= 7) ? 1 : 0;
        }
        o->minx = o->maxx = o->v[0]; o->minz = o->maxz = o->v[2];
        for (int k = 1; k < 3; k++) {
            if (o->v[k*3] < o->minx) o->minx = o->v[k*3];
            if (o->v[k*3] > o->maxx) o->maxx = o->v[k*3];
            if (o->v[k*3+2] < o->minz) o->minz = o->v[k*3+2];
            if (o->v[k*3+2] > o->maxz) o->maxz = o->v[k*3+2];
        }
        tri_prism_init(o);
        if (o->surface != 2)
            for (int k = 0; k < 3; k++)
                for (int a = 0; a < 3; a++) {
                    fx32 c = o->v[k*3+a];
                    if (c < rd->bounds_min[a]) rd->bounds_min[a] = c;
                    if (c > rd->bounds_max[a]) rd->bounds_max[a] = c;
                }
    }
    for (int i = 0; i < n_epoi; i++) {
        const u8 *t = buf + o_epoi + i * 16;
        for (int j = 0; j < 3; j++) rd->epoi[i].pos[j] = rds32(t + 4 * j);
        rd->epoi[i].radius = rds32(t + 12);
    }
    for (int i = 0; i < n_cpoi; i++) {
        const u8 *t = buf + o_cpoi + i * 16;
        rd->cpoi[i].x1 = rds32(t); rd->cpoi[i].z1 = rds32(t + 4);
        rd->cpoi[i].x2 = rds32(t + 8); rd->cpoi[i].z2 = rds32(t + 12);
    }
    for (int i = 0; i < n_obji; i++) {
        const u8 *t = buf + o_obji + i * 24;
        for (int j = 0; j < 3; j++) rd->obji[i].pos[j] = rds32(t + 4 * j);
        rd->obji[i].scale = rds32(t + 12);
        rd->obji[i].id = rd16(t + 16); rd->obji[i].pad = 0;
        rd->obji[i].yaw_deg = rds32(t + 20);
    }
    for (int i = 0; i < n_ktpj; i++) {
        const u8 *t = buf + o_ktpj + i * 16;
        for (int j = 0; j < 3; j++) rd->ktpj[i].pos[j] = rds32(t + 4 * j);
        rd->ktpj[i].radius = rds32(t + 12); /* yaw_deg do respawn */
    }
    rd->char_surf_factor = FX_ONE;
    if (ver >= 2 && size >= 96) {
        int n_kp = (int)rd32(buf + 64), n_ipoi = (int)rd32(buf + 72);
        int n_char = (int)rd32(buf + 80);
        u32 o_kp = rd32(buf + 68), o_ipoi = rd32(buf + 76);
        u32 o_char = rd32(buf + 84);
        if (n_kp > 0 && n_kp <= 64 && o_kp + (u32)n_kp * 152 <= size) {
            rd->params = malloc(sizeof(KartParams) * n_kp);
            if (rd->params) {
                memcpy(rd->params, buf + o_kp, sizeof(KartParams) * n_kp);
                rd->param_count = n_kp;
            }
        }
        if (n_ipoi > 0 && n_ipoi <= RACE_MAX_IPOI &&
            o_ipoi + (u32)n_ipoi * 16 <= size) {
            rd->ipoi = malloc(sizeof(RacePoint) * n_ipoi);
            if (rd->ipoi) {
                for (int i = 0; i < n_ipoi; i++) {
                    const u8 *t = buf + o_ipoi + i * 16;
                    for (int j = 0; j < 3; j++)
                        rd->ipoi[i].pos[j] = rds32(t + 4 * j);
                    /* fase 19E: raio real do IPOI no campo pad
                     * (conversor novo); asset antigo tem 0 */
                    rd->ipoi[i].radius = rds32(t + 12) > 0
                        ? rds32(t + 12) : FX(1.2f);
                }
                rd->ipoi_count = n_ipoi;
            }
        }
        if (n_char > 0 && o_char + 8 <= size)
            rd->char_surf_factor = rds32(buf + o_char);
        /* phase 8: all as lines (8B each: surf_factor, weight) */
        rd->char_count = 0;
        for (int i = 0; i < n_char && i < 16; i++) {
            if (o_char + (u32)i * 8 + 4 > size) break;
            rd->char_surf[i] = rds32(buf + o_char + i * 8);
            rd->char_weight[i] =
                (o_char + (u32)i * 8 + 8 <= size)
                    ? rds32(buf + o_char + i * 8 + 4) : 0;
            rd->char_count++;
        }
    }
    if (ver >= 3 && size >= 96) {
        /* secao F6 (fase 6): ofs em 88, course_id em 92.
         * Layout: u32 n_epoi_values, s16 values[n*4],
         * ai_params 12x12B, rank_time 3xs32, course_id s32. */
        u32 o_f6 = rd32(buf + 88);
        rd->course_id = (int)rds32(buf + 92);
        if (o_f6 && o_f6 + 4 <= size) {
            u32 nv = rd32(buf + o_f6);
            u32 need = 4 + nv * 8 + 12 * 12 + 12 + 4;
            if (nv <= (u32)RACE_MAX_EPOI && o_f6 + need <= size) {
                const u8 *p = buf + o_f6 + 4;
                if (nv) {
                    rd->epoi_values = malloc(sizeof(s16) * nv * 4);
                    if (rd->epoi_values)
                        memcpy(rd->epoi_values, p, sizeof(s16) * nv * 4);
                }
                p += nv * 8;
                memcpy(rd->ai_params, p, sizeof(rd->ai_params));
                rd->ai_param_count = 12;
                p += 12 * 12;
                for (int i = 0; i < 3; i++)
                    rd->rank_time_frames[i] = (int)rds32(p + 4 * i);
                rd->course_id = (int)rds32(p + 12);
                /* trailer FOG1 soon after a section F6 (phase 6 stage A) */
                u32 fo = o_f6 + need;
                if (fo + 40 <= size && memcmp(buf + fo, "FOG1", 4) == 0) {
                    rd->fog_enabled = buf[fo + 4];
                    rd->fog_mode = buf[fo + 5];
                    rd->fog_slope = buf[fo + 6];
                    rd->fog_offset = rds32(buf + fo + 8) / 512;
                    rd->fog_color_alpha = rd32(buf + fo + 12);
                }
                /* trailer GHO1 apos o FOG1 (fase 10 frente D): params
                 * crus, slot de respawn, KTPC, settings OBJI,
                 * PATH/POIT. Asset antigo nao tem: campos ficam
                 * NULL/0 e a fisica usa o caminho anterior. Secao
                 * com count divergente das secoes base e' ignorada
                 * (nunca derruba o load). Layout: converter.py. */
                u32 go = fo + 40;
                if (go + 64 <= size && memcmp(buf + go, "GHO1", 4) == 0 &&
                    rd16(buf + go + 4) == 1) {
                    static const int rec_sz[7] =
                        {44, 20, 16, 28, 40, 4, 20};
                    const u8 *sec[7]; int cnt[7]; int ok = 1;
                    /* fim do GHO1 (p/ localizar o trailer FX14);
                     * so vale se toda secao couber no arquivo */
                    u64 gho_end = (u64)go + 64; int gho_loc_ok = 1;
                    for (int s = 0; s < 7; s++) {
                        cnt[s] = (int)rd32(buf + go + 8 + s * 8);
                        u32 so = rd32(buf + go + 12 + s * 8);
                        sec[s] = buf + go + so;
                        u64 end = (u64)go + so +
                                  (u64)(u32)cnt[s] * rec_sz[s];
                        if (cnt[s] < 0 || cnt[s] > 4096 || end > size)
                            ok = 0;
                        if (end > size)
                            gho_loc_ok = 0;
                        else if (end > gho_end)
                            gho_end = end;
                    }
                    if (ok) {
                        if (cnt[0] > 0 && cnt[0] <= 64) {
                            rd->params_x = malloc(sizeof(KartParamsX) *
                                                  cnt[0]);
                            if (rd->params_x) {
                                memcpy(rd->params_x, sec[0],
                                       sizeof(KartParamsX) * cnt[0]);
                                rd->param_x_count = cnt[0];
                            }
                        }
                        if (cnt[1] == n_cpoi && cnt[1] > 0) {
                            rd->cpoi_x = malloc(sizeof(RaceCheckpointX) *
                                                cnt[1]);
                            if (rd->cpoi_x)
                                memcpy(rd->cpoi_x, sec[1],
                                       sizeof(RaceCheckpointX) * cnt[1]);
                        }
                        if (cnt[2] == n_ktpj && cnt[2] > 0) {
                            rd->ktpj_x = malloc(sizeof(RaceKtpjX) *
                                                cnt[2]);
                            if (rd->ktpj_x)
                                memcpy(rd->ktpj_x, sec[2],
                                       sizeof(RaceKtpjX) * cnt[2]);
                        }
                        if (cnt[3] > 0 && cnt[3] <= 64) {
                            rd->ktpc = malloc(sizeof(RacePlacement) *
                                              cnt[3]);
                            if (rd->ktpc) {
                                memcpy(rd->ktpc, sec[3],
                                       sizeof(RacePlacement) * cnt[3]);
                                rd->ktpc_count = cnt[3];
                            }
                        }
                        if (cnt[4] == n_obji && cnt[4] > 0) {
                            rd->obji_x = malloc(sizeof(RaceObjX) *
                                                cnt[4]);
                            if (rd->obji_x)
                                memcpy(rd->obji_x, sec[4],
                                       sizeof(RaceObjX) * cnt[4]);
                        }
                        if (cnt[5] > 0 && cnt[5] <= 256) {
                            rd->path = malloc(sizeof(RacePathGroup) *
                                              cnt[5]);
                            if (rd->path) {
                                memcpy(rd->path, sec[5],
                                       sizeof(RacePathGroup) * cnt[5]);
                                rd->path_count = cnt[5];
                            }
                        }
                        if (cnt[6] > 0 && cnt[6] <= 1024) {
                            rd->poit = malloc(sizeof(RacePoit) * cnt[6]);
                            if (rd->poit) {
                                memcpy(rd->poit, sec[6],
                                       sizeof(RacePoit) * cnt[6]);
                                rd->poit_count = cnt[6];
                            }
                        }
                    }
                    /* trailer FX14 apos o GHO1 (fase 14 frente A):
                     * KCL/KTPS/KTPJ/CPOI crus fx12 mundo. Asset
                     * antigo nao tem: campos ficam NULL/0 e a
                     * fisica usa o caminho anterior. Qualquer
                     * secao fora dos limites derruba o trailer
                     * inteiro (nunca o load); secao paralela com
                     * count divergente e' ignorada sozinha, como
                     * no GHO1. Layout: converter.py. */
                    if (gho_loc_ok && gho_end + 56 <= size &&
                        memcmp(buf + gho_end, "FX14", 4) == 0 &&
                        rd16(buf + gho_end + 4) == 1 &&
                        rd16(buf + gho_end + 6) >= 56) {
                        static const int fx_rec[6] =
                            {12, 6, 16, 24, 24, 16};
                        static const int fx_cap[6] =
                            {4096, 16384, 4096, 16,
                             RACE_MAX_KTPJ, RACE_MAX_CPOI};
                        u32 fo14 = (u32)gho_end;
                        u32 fofs[6]; int fcnt[6]; int fok = 1;
                        /* fim do FX14 (p/ localizar o EPA1): o
                         * conversor alinha cada secao a 4B com
                         * padding zero, inclusive a ultima */
                        u64 fx14_end = (u64)fo14 + 56;
                        int fx14_loc_ok = 1;
                        for (int s = 0; s < 6; s++) {
                            u32 c = rd32(buf + fo14 + 8 + s * 8);
                            u32 so = rd32(buf + fo14 + 12 + s * 8);
                            u64 end = (u64)fo14 + so +
                                      (u64)c * fx_rec[s];
                            fcnt[s] = (int)c; fofs[s] = so;
                            if (c > (u32)fx_cap[s] || so < 56 ||
                                end > size)
                                fok = 0;
                            if (so < 56 || end > size)
                                fx14_loc_ok = 0;
                            else {
                                u64 aend = (end + 3) & ~(u64)3;
                                if (aend > fx14_end)
                                    fx14_end = aend;
                            }
                        }
                        if (fok) {
                            /* trio KCL: tudo or nothing (prisma
                             * referencia pos/nrm by index) */
                            if (fcnt[0] > 0 && fcnt[1] > 0 &&
                                fcnt[2] > 0) {
                                rd->kcl_pos_x = malloc(
                                    sizeof(RaceKclPosX) * fcnt[0]);
                                rd->kcl_nrm_x = malloc(
                                    sizeof(RaceKclNrmX) * fcnt[1]);
                                rd->kcl_prism_x = malloc(
                                    sizeof(RaceKclPrismX) * fcnt[2]);
                                if (rd->kcl_pos_x && rd->kcl_nrm_x &&
                                    rd->kcl_prism_x) {
                                    memcpy(rd->kcl_pos_x,
                                           buf + fo14 + fofs[0],
                                           sizeof(RaceKclPosX) *
                                           fcnt[0]);
                                    memcpy(rd->kcl_nrm_x,
                                           buf + fo14 + fofs[1],
                                           sizeof(RaceKclNrmX) *
                                           fcnt[1]);
                                    memcpy(rd->kcl_prism_x,
                                           buf + fo14 + fofs[2],
                                           sizeof(RaceKclPrismX) *
                                           fcnt[2]);
                                    rd->kcl_pos_x_count = fcnt[0];
                                    rd->kcl_nrm_x_count = fcnt[1];
                                    rd->kcl_prism_x_count = fcnt[2];
                                } else {
                                    free(rd->kcl_pos_x);
                                    free(rd->kcl_nrm_x);
                                    free(rd->kcl_prism_x);
                                    rd->kcl_pos_x = NULL;
                                    rd->kcl_nrm_x = NULL;
                                    rd->kcl_prism_x = NULL;
                                }
                            }
                            if (fcnt[3] > 0) {
                                rd->ktps_x = malloc(
                                    sizeof(RaceKtpRaw) * fcnt[3]);
                                if (rd->ktps_x) {
                                    memcpy(rd->ktps_x,
                                           buf + fo14 + fofs[3],
                                           sizeof(RaceKtpRaw) *
                                           fcnt[3]);
                                    rd->ktps_x_count = fcnt[3];
                                }
                            }
                            if (fcnt[4] == n_ktpj && fcnt[4] > 0) {
                                rd->ktpj_r = malloc(
                                    sizeof(RaceKtpRaw) * fcnt[4]);
                                if (rd->ktpj_r) {
                                    memcpy(rd->ktpj_r,
                                           buf + fo14 + fofs[4],
                                           sizeof(RaceKtpRaw) *
                                           fcnt[4]);
                                    rd->ktpj_r_count = fcnt[4];
                                }
                            }
                            if (fcnt[5] == n_cpoi && fcnt[5] > 0) {
                                rd->cpoi_r = malloc(
                                    sizeof(RaceCpoiRaw) * fcnt[5]);
                                if (rd->cpoi_r) {
                                    memcpy(rd->cpoi_r,
                                           buf + fo14 + fofs[5],
                                           sizeof(RaceCpoiRaw) *
                                           fcnt[5]);
                                    rd->cpoi_r_count = fcnt[5];
                                }
                            }
                        }
                        /* trailer EPA1 apos o FX14 (fase 16
                         * frente E): EPAT cru 12B/rota. Asset
                         * antigo nao tem: epat fica NULL e
                         * build_epoi_next usa a heuristica da
                         * frente C. Trailer fora dos limites ou
                         * count absurdo e' ignorado (nunca
                         * derruba o load); a validacao do
                         * conteudo (soma/cobertura/links) e' do
                         * build_epoi_next_epat. Layout:
                         * converter.py. */
                        u64 grp_at = fx14_end;
                        if (fx14_loc_ok && fx14_end + 16 <= size &&
                            memcmp(buf + fx14_end, "EPA1", 4) == 0 &&
                            rd16(buf + fx14_end + 4) == 1 &&
                            rd16(buf + fx14_end + 6) >= 16) {
                            u32 ec = rd32(buf + fx14_end + 8);
                            u32 eo = rd32(buf + fx14_end + 12);
                            if (ec <= 512 && eo >= 16 &&
                                fx14_end + eo + (u64)ec * 12 <= size) {
                                if (ec > 0) {
                                    rd->epat = malloc(
                                        sizeof(RaceEpat) * ec);
                                    if (rd->epat) {
                                        memcpy(rd->epat,
                                               buf + fx14_end + eo,
                                               sizeof(RaceEpat) * ec);
                                        rd->epat_count = (int)ec;
                                    }
                                }
                                grp_at = fx14_end + eo + (u64)ec * 12;
                            }
                        }
                        /* trailer GRP1 apos o EPA1 (fase 17
                         * frente MapObj): grpconf.tbl cru 16B/
                         * linha. Asset antigo nao tem: grpconf
                         * fica NULL e a colisao MapObj usa os
                         * extents conhecidos dos KindData.
                         * Tambem aceita GRP1 direto apos o FX14
                         * (sem EPA1). Trailer invalido e'
                         * ignorado, nunca derruba o load. */
                        u64 nkm_at = grp_at;
                        if (fx14_loc_ok && grp_at + 16 <= size &&
                            memcmp(buf + grp_at, "GRP1", 4) == 0 &&
                            rd16(buf + grp_at + 4) == 1 &&
                            rd16(buf + grp_at + 6) >= 16) {
                            u32 gc = rd32(buf + grp_at + 8);
                            u32 go2 = rd32(buf + grp_at + 12);
                            if (gc <= 512 && go2 >= 16 &&
                                grp_at + go2 + (u64)gc * 16 <= size) {
                                if (gc > 0) {
                                    rd->grpconf = malloc(
                                        sizeof(RaceGrpconfRow) * gc);
                                    if (rd->grpconf) {
                                        memcpy(rd->grpconf,
                                               buf + grp_at + go2,
                                               sizeof(RaceGrpconfRow) *
                                               gc);
                                        rd->grpconf_count = (int)gc;
                                    }
                                }
                                nkm_at = grp_at + go2 + (u64)gc * 16;
                            }
                        }
                        /* trailer NKM1 apos o GRP1 (fase 19
                         * frente E): CPAT/IPAT/AREA/IPOI_X crus.
                         * Asset antigo nao tem: campos NULL e o
                         * comportamento anterior vale. Secao fora
                         * dos limites derruba o trailer inteiro,
                         * nunca o load. Layout: converter.py. */
                        if (fx14_loc_ok && nkm_at + 40 <= size &&
                            memcmp(buf + nkm_at, "NKM1", 4) == 0 &&
                            rd16(buf + nkm_at + 4) == 1 &&
                            rd16(buf + nkm_at + 6) >= 40) {
                            static const int nk_rec[4] =
                                {12, 12, 72, 8};
                            static const int nk_cap[4] =
                                {512, 512, 512, RACE_MAX_IPOI};
                            const u8 *sec[4]; int cnt[4]; int ok = 1;
                            for (int s = 0; s < 4; s++) {
                                u32 c = rd32(buf + nkm_at + 8 + s * 8);
                                u32 so = rd32(buf + nkm_at + 12 + s * 8);
                                cnt[s] = (int)c;
                                sec[s] = buf + nkm_at + so;
                                if (c > (u32)nk_cap[s] || so < 40 ||
                                    nkm_at + so + (u64)c * nk_rec[s] >
                                        size)
                                    ok = 0;
                            }
                            if (ok) {
                                if (cnt[0] > 0) {
                                    rd->cpat = malloc(
                                        sizeof(RaceEpat) * cnt[0]);
                                    if (rd->cpat) {
                                        memcpy(rd->cpat, sec[0],
                                               sizeof(RaceEpat) *
                                               cnt[0]);
                                        rd->cpat_count = cnt[0];
                                    }
                                }
                                if (cnt[1] > 0) {
                                    rd->ipat = malloc(
                                        sizeof(RaceEpat) * cnt[1]);
                                    if (rd->ipat) {
                                        memcpy(rd->ipat, sec[1],
                                               sizeof(RaceEpat) *
                                               cnt[1]);
                                        rd->ipat_count = cnt[1];
                                    }
                                }
                                if (cnt[2] > 0) {
                                    rd->area = malloc(
                                        sizeof(RaceArea) * cnt[2]);
                                    if (rd->area) {
                                        memcpy(rd->area, sec[2],
                                               sizeof(RaceArea) *
                                               cnt[2]);
                                        rd->area_count = cnt[2];
                                    }
                                }
                                /* IPOI_X: raio cru fx12 mundo
                                 * (paralelo a ipoi[]; o da secao
                                 * base ja vem do conversor novo,
                                 * este cobre asset com NKM1 mas
                                 * base antiga) */
                                if (cnt[3] == rd->ipoi_count &&
                                    rd->ipoi) {
                                    for (int i = 0; i < cnt[3]; i++) {
                                        s32 rr = rds32(sec[3] +
                                                       i * 8) >> 4;
                                        if (rr > 0)
                                            rd->ipoi[i].radius = rr;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    /* Fase 14: casa tris[] com os prismas crus do FX14 na mesma
     * ordem/criterio do conversor (indices validos e prisma nao
     * degenerado) e reconstroi os vertices fx12 mundo. Se a
     * contagem nao fechar com n_kcl, nenhum tri ganha par. */
    if (rd->kcl_prism_x && rd->kcl_pos_x && rd->kcl_nrm_x) {
        int ti = 0;
        for (int i = 0; i < rd->kcl_prism_x_count; i++) {
            const RaceKclPrismX *p = &rd->kcl_prism_x[i];
            if (p->pos_idx >= rd->kcl_pos_x_count ||
                p->dir_idx >= rd->kcl_nrm_x_count ||
                p->edge_a >= rd->kcl_nrm_x_count ||
                p->edge_b >= rd->kcl_nrm_x_count ||
                p->edge_c >= rd->kcl_nrm_x_count)
                continue;
            float d[3], na[3], nb[3], nc[3], v0[3];
            for (int a = 0; a < 3; a++) {
                d[a] = rd->kcl_nrm_x[p->dir_idx].n[a] / 4096.0f;
                na[a] = rd->kcl_nrm_x[p->edge_a].n[a] / 4096.0f;
                nb[a] = rd->kcl_nrm_x[p->edge_b].n[a] / 4096.0f;
                nc[a] = rd->kcl_nrm_x[p->edge_c].n[a] / 4096.0f;
                v0[a] = rd->kcl_pos_x[p->pos_idx].pos[a] / 4096.0f;
            }
            float e1[3] = { d[1]*na[2]-d[2]*na[1],
                            d[2]*na[0]-d[0]*na[2],
                            d[0]*na[1]-d[1]*na[0] };
            float e2[3] = { d[1]*nb[2]-d[2]*nb[1],
                            d[2]*nb[0]-d[0]*nb[2],
                            d[0]*nb[1]-d[1]*nb[0] };
            float d1 = e1[0]*nc[0] + e1[1]*nc[1] + e1[2]*nc[2];
            float d2 = e2[0]*nc[0] + e2[1]*nc[1] + e2[2]*nc[2];
            if (d1 > -1e-6f && d1 < 1e-6f) continue;
            if (d2 > -1e-6f && d2 < 1e-6f) continue;
            if (ti >= n_kcl) { ti = -1; break; }
            RaceTri *o = &rd->tris[ti++];
            float L = p->length / 4096.0f;
            o->prism_idx = i;
            for (int a = 0; a < 3; a++) {
                float v1 = v0[a] + e1[a] * (L / d1);
                float v2 = v0[a] + e2[a] * (L / d2);
                o->raw_v[a] = rd->kcl_pos_x[p->pos_idx].pos[a];
                o->raw_v[3 + a] = (s32)(v1 * 4096.0f +
                    (v1 >= 0 ? 0.5f : -0.5f));
                o->raw_v[6 + a] = (s32)(v2 * 4096.0f +
                    (v2 >= 0 ? 0.5f : -0.5f));
            }
        }
        if (ti != n_kcl)
            for (int i = 0; i < n_kcl; i++)
                rd->tris[i].prism_idx = -1;
    }
    rd->tri_count = n_kcl; rd->epoi_count = n_epoi;
    rd->cpoi_count = n_cpoi; rd->obji_count = n_obji;
    rd->ktpj_count = n_ktpj; rd->valid = 1;
    /* Fase 15F (causa raiz das caixas "out of place" e das
     * arvores no meio da pista): caixa de item NAO e' IPOI (rota
     * de item da IA, fileira unica no centro) nem arvore e' o
     * OBJI 101. Na decompilacao (gMapObjectKindRows): 101 =
     * item_box, 201 = group_item_box, 314 = CrossTree1. As
     * caixas sao os OBJI 101/201 (fileiras de 5 atravessando a
     * pista na Figure-8); radius guarda a escala do OBJI. */
    rd->itembox = malloc(sizeof(RacePoint) * (n_obji ? n_obji : 1));
    rd->itembox_obji = malloc(sizeof(int) * (n_obji ? n_obji : 1));
    rd->itembox_count = 0;
    if (rd->itembox)
        for (int i = 0; i < n_obji; i++) {
            if (rd->obji[i].id != 101 && rd->obji[i].id != 201)
                continue;
            if (rd->itembox_obji)
                rd->itembox_obji[rd->itembox_count] = i;
            RacePoint *b = &rd->itembox[rd->itembox_count++];
            for (int j = 0; j < 3; j++) b->pos[j] = rd->obji[i].pos[j];
            b->radius = rd->obji[i].scale > 0 ? rd->obji[i].scale
                                              : FX_ONE;
        }
    build_epoi_next(rd);
    build_ipoi_next(rd);
    grid_build(rd);
    return 0;
}

/* ---- grade espacial KCL (fase 5) ----
 * Antes: race_ground varria os 899 tris da Figure-8 por kart/frame
 * e collide_walls varria 899 x 2 passadas x ~4 subpassos x 8 karts
 * (~57 mil iteracoes/frame com conversoes fx->float). Agora cada
 * consulta testa so os tris da celula (16 unid.) + overflow (tris
 * com bbox gigante). Fisica identica: mesmos testes, menos candidatos. */
typedef struct {
    int nx, nz;
    float minx, minz, cell;
    int *ground_start, *ground_items; int ground_overflow_n;
    int *wall_start, *wall_items;     int wall_overflow_n;
    int *overflow;                    /* ground overflow, after wall */
    int *scratch;                     /* candidatos of the consulta */
    int *seen; int seen_gen;          /* dedupe between celulas vizinhas */
} KclGrid;

static int grid_build_list(const RaceData *rd, KclGrid *g, int walls,
                           int **start_out, int **items_out,
                           int *overflow, int *overflow_n)
{
    int ncells = g->nx * g->nz;
    int *start = calloc(ncells + 1, sizeof(int));
    if (!start) return -1;
    *overflow_n = 0;
    for (int pass = 0; pass < 2; pass++) {
        int *cursor = NULL;
        if (pass == 1) {
            for (int i = 0; i < ncells; i++) start[i + 1] += start[i];
            *items_out = malloc((start[ncells] ? start[ncells] : 1) *
                                sizeof(int));
            cursor = malloc(ncells * sizeof(int));
            if (!*items_out || !cursor) { free(cursor); return -1; }
            memcpy(cursor, start, ncells * sizeof(int));
        }
        for (int i = 0; i < rd->tri_count; i++) {
            const RaceTri *t = &rd->tris[i];
            /* kind15 = boca do canhao: tri VERTICAL (normal XZ),
             * surface 0 no asset. Sem entrar na lista de parede
             * ninguem disparava o canhao (t06: atravessava a boca,
             * caia e respawnava em loop, cp2 p/ sempre). */
            int is_wall = t->surface == 2 ||
                          ((t->attr >> 8) & 0x1f) == 15;
            if (walls != is_wall) continue;
            float expand = walls ? 1.0f : 0.0f;
            int x0 = (int)((FXF(t->minx) - expand - g->minx) / g->cell);
            int x1 = (int)((FXF(t->maxx) + expand - g->minx) / g->cell);
            int z0 = (int)((FXF(t->minz) - expand - g->minz) / g->cell);
            int z1 = (int)((FXF(t->maxz) + expand - g->minz) / g->cell);
            if (x0 < 0) x0 = 0;
            if (z0 < 0) z0 = 0;
            if (x1 >= g->nx) x1 = g->nx - 1;
            if (z1 >= g->nz) z1 = g->nz - 1;
            if ((x1 - x0 + 1) * (z1 - z0 + 1) > 64) {
                if (pass == 0) overflow[(*overflow_n)++] = i;
                continue;
            }
            for (int cz = z0; cz <= z1; cz++)
                for (int cx = x0; cx <= x1; cx++) {
                    int cell = cz * g->nx + cx;
                    if (pass == 0) start[cell + 1]++;
                    else (*items_out)[cursor[cell]++] = i;
                }
        }
        free(cursor);
    }
    *start_out = start;
    return 0;
}

static void grid_build(RaceData *rd)
{
    KclGrid *g = calloc(1, sizeof(KclGrid));
    if (!g) return;
    float minx = 1e30f, maxx = -1e30f, minz = 1e30f, maxz = -1e30f;
    for (int i = 0; i < rd->tri_count; i++) {
        const RaceTri *t = &rd->tris[i];
        if (FXF(t->minx) < minx) minx = FXF(t->minx);
        if (FXF(t->maxx) > maxx) maxx = FXF(t->maxx);
        if (FXF(t->minz) < minz) minz = FXF(t->minz);
        if (FXF(t->maxz) > maxz) maxz = FXF(t->maxz);
    }
    g->cell = 16.0f;
    float ext = maxx - minx > maxz - minz ? maxx - minx : maxz - minz;
    if (ext / g->cell > 64.0f) g->cell = ext / 64.0f;
    g->minx = minx; g->minz = minz;
    g->nx = (int)((maxx - minx) / g->cell) + 1;
    g->nz = (int)((maxz - minz) / g->cell) + 1;
    g->overflow = malloc(2 * rd->tri_count * sizeof(int));
    g->scratch = malloc(rd->tri_count * sizeof(int));
    g->seen = calloc(rd->tri_count, sizeof(int));
    if (!g->overflow || !g->scratch || !g->seen) { free(g->overflow); free(g->scratch); free(g->seen);
                                       free(g); return; }
    if (grid_build_list(rd, g, 0, &g->ground_start, &g->ground_items,
                        g->overflow, &g->ground_overflow_n) != 0 ||
        grid_build_list(rd, g, 1, &g->wall_start, &g->wall_items,
                        g->overflow + rd->tri_count,
                        &g->wall_overflow_n) != 0) {
        free(g->ground_start); free(g->ground_items);
        free(g->wall_start); free(g->wall_items);
        free(g->overflow); free(g->scratch); free(g->seen); free(g);
        return;
    }
    rd->grid = g;
}

/* Coleta candidatos (chao: celula do ponto; parede: 3x3 ao redor).
 * Sem grade: todos. Retorna ponteiro p/ scratch (ou NULL = varrer
 * 0..tri_count direto) e count. */
static const int *grid_candidates(const RaceData *rd, int walls,
                                  fx32 x, fx32 z, int *count)
{
    KclGrid *g = (KclGrid *)rd->grid;
    if (!g) { *count = rd->tri_count; return NULL; }
    int cx = (int)((FXF(x) - g->minx) / g->cell);
    int cz = (int)((FXF(z) - g->minz) / g->cell);
    int n = 0;
    int rad = walls ? 1 : 0;
    if (++g->seen_gen == 0) { memset(g->seen, 0, rd->tri_count * sizeof(int)); g->seen_gen = 1; }
    /* walls: 0 so chao (celula), 1 so parede (3x3), 2 ambos (3x3,
     * esfera DS fase 11: chao+parede na mesma query) */
    for (int list = 0; list < 2; list++) {
        if (walls == 0 && list == 1) continue;
        if (walls == 1 && list == 0) continue;
        const int *start = list ? g->wall_start : g->ground_start;
        const int *items = list ? g->wall_items : g->ground_items;
        for (int dz = -rad; dz <= rad; dz++)
            for (int dx = -rad; dx <= rad; dx++) {
                int px = cx + dx, pz = cz + dz;
                if (px < 0 || pz < 0 || px >= g->nx || pz >= g->nz) continue;
                int cell = pz * g->nx + px;
                for (int i = start[cell]; i < start[cell + 1]; i++) {
                    int idx = items[i];
                    if (g->seen[idx] == g->seen_gen) continue;
                    g->seen[idx] = g->seen_gen;
                    g->scratch[n++] = idx;
                }
            }
        const int *ov = list ? g->overflow + rd->tri_count : g->overflow;
        int ovn = list ? g->wall_overflow_n : g->ground_overflow_n;
        for (int i = 0; i < ovn; i++) {
            int idx = ov[i];
            if (g->seen[idx] == g->seen_gen) continue;
            g->seen[idx] = g->seen_gen;
            g->scratch[n++] = idx;
        }
    }
    *count = n;
    return g->scratch;
}

void race_data_mirror_x(RaceData *rd)
{
    if (!rd || !rd->valid || rd->mirrored) return;
    for (int i = 0; i < rd->tri_count; i++) {
        RaceTri *t = &rd->tris[i];
        for (int k = 0; k < 3; k++) t->v[k * 3] = -t->v[k * 3];
        /* winding: switch v1/v2 p/ manter orientacao of the face */
        for (int a = 0; a < 3; a++) {
            fx32 tmp = t->v[3 + a];
            t->v[3 + a] = t->v[6 + a];
            t->v[6 + a] = tmp;
        }
        t->normal[0] = (s16)-t->normal[0];
        fx32 mn = -t->maxx, mx = -t->minx;
        t->minx = mn; t->maxx = mx;
        for (int k = 0; k < 3; k++) t->raw_v[k * 3] = -t->raw_v[k * 3];
        for (int a = 0; a < 3; a++) {
            s32 tmp = t->raw_v[3 + a];
            t->raw_v[3 + a] = t->raw_v[6 + a];
            t->raw_v[6 + a] = tmp;
        }
        tri_prism_init(t); /* phase 13: prisma acompanha o mirror */
    }
    for (int i = 0; i < rd->epoi_count; i++)
        rd->epoi[i].pos[0] = -rd->epoi[i].pos[0];
    for (int i = 0; i < rd->cpoi_count; i++) {
        rd->cpoi[i].x1 = -rd->cpoi[i].x1;
        rd->cpoi[i].x2 = -rd->cpoi[i].x2;
        /* order of the extremos switch p/ manter o sentido do cruzamento */
        fx32 tx = rd->cpoi[i].x1, tz = rd->cpoi[i].z1;
        rd->cpoi[i].x1 = rd->cpoi[i].x2; rd->cpoi[i].z1 = rd->cpoi[i].z2;
        rd->cpoi[i].x2 = tx; rd->cpoi[i].z2 = tz;
    }
    for (int i = 0; i < rd->obji_count; i++) {
        rd->obji[i].pos[0] = -rd->obji[i].pos[0];
        rd->obji[i].yaw_deg = -rd->obji[i].yaw_deg;
    }
    for (int i = 0; i < rd->ktpj_count; i++) {
        rd->ktpj[i].pos[0] = -rd->ktpj[i].pos[0];
        rd->ktpj[i].radius = -rd->ktpj[i].radius; /* yaw_deg */
    }
    for (int i = 0; i < rd->ipoi_count; i++)
        rd->ipoi[i].pos[0] = -rd->ipoi[i].pos[0];
    for (int i = 0; i < rd->itembox_count; i++)
        rd->itembox[i].pos[0] = -rd->itembox[i].pos[0];
    /* trailer GHO1: espelha X (yaw/roll negam, pitch stays) */
    if (rd->cpoi_x)
        for (int i = 0; i < rd->cpoi_count; i++)
            rd->cpoi_x[i].dir_x = -rd->cpoi_x[i].dir_x;
    if (rd->ktpj_x)
        for (int i = 0; i < rd->ktpj_count; i++)
            rd->ktpj_x[i].rot_z_deg = -rd->ktpj_x[i].rot_z_deg;
    for (int i = 0; i < rd->ktpc_count; i++) {
        rd->ktpc[i].pos[0] = -rd->ktpc[i].pos[0];
        rd->ktpc[i].rot_deg[1] = -rd->ktpc[i].rot_deg[1];
        rd->ktpc[i].rot_deg[2] = -rd->ktpc[i].rot_deg[2];
    }
    if (rd->obji_x)
        for (int i = 0; i < rd->obji_count; i++)
            rd->obji_x[i].rot_z_deg = -rd->obji_x[i].rot_z_deg;
    for (int i = 0; i < rd->poit_count; i++)
        rd->poit[i].pos[0] = -rd->poit[i].pos[0];
    /* trailer FX14: espelha X dos crus fx12 mundo. Prisma nao
     * muda (length/indices/attr): com pos/normais espelhados o
     * prisma espelha junto; a ordem das arestas a/b/c nao importa
     * p/ o teste de semiplanos. Yaw/roll negam, pitch fica. */
    for (int i = 0; i < rd->kcl_pos_x_count; i++)
        rd->kcl_pos_x[i].pos[0] = -rd->kcl_pos_x[i].pos[0];
    for (int i = 0; i < rd->kcl_nrm_x_count; i++) {
        int nx = -rd->kcl_nrm_x[i].n[0];
        rd->kcl_nrm_x[i].n[0] =
            (s16)(nx > 32767 ? 32767 : nx);
    }
    for (int i = 0; i < rd->ktps_x_count; i++) {
        rd->ktps_x[i].pos[0] = -rd->ktps_x[i].pos[0];
        rd->ktps_x[i].rot[1] = -rd->ktps_x[i].rot[1];
        rd->ktps_x[i].rot[2] = -rd->ktps_x[i].rot[2];
    }
    for (int i = 0; i < rd->ktpj_r_count; i++) {
        rd->ktpj_r[i].pos[0] = -rd->ktpj_r[i].pos[0];
        rd->ktpj_r[i].rot[1] = -rd->ktpj_r[i].rot[1];
        rd->ktpj_r[i].rot[2] = -rd->ktpj_r[i].rot[2];
    }
    for (int i = 0; i < rd->cpoi_r_count; i++) {
        RaceCpoiRaw *c = &rd->cpoi_r[i];
        c->x1 = -c->x1; c->x2 = -c->x2;
        /* order of the extremos switch, equal to the cpoi[] */
        s32 tx = c->x1, tz = c->z1;
        c->x1 = c->x2; c->z1 = c->z2;
        c->x2 = tx; c->z2 = tz;
    }
    /* trailer NKM1: AREA espelha posicao e componente X dos
     * eixos (CPAT/IPAT sao indices, nao mudam) */
    for (int i = 0; i < rd->area_count; i++) {
        RaceArea *a = &rd->area[i];
        a->pos[0] = -a->pos[0];
        a->axis_x[0] = -a->axis_x[0];
        a->axis_y[0] = -a->axis_y[0];
        a->axis_z[0] = -a->axis_z[0];
    }
    rd->spawn[0] = -rd->spawn[0];
    rd->spawn_yaw_deg = -rd->spawn_yaw_deg;
    fx32 bmn = -rd->bounds_max[0], bmx = -rd->bounds_min[0];
    rd->bounds_min[0] = bmn; rd->bounds_max[0] = bmx;
    rd->mirrored = 1;
    /* grade espacial refeita about o world espelhado */
    KclGrid *g = (KclGrid *)rd->grid;
    if (g) {
        free(g->ground_start); free(g->ground_items);
        free(g->wall_start); free(g->wall_items);
        free(g->overflow); free(g->scratch); free(g->seen); free(g);
        rd->grid = NULL;
    }
    grid_build(rd);
}

void race_data_free(RaceData *rd)
{
    if (!rd) return;
    free(rd->tris); free(rd->epoi); free(rd->epoi_next);
    free(rd->epoi_next_alt); free(rd->epoi_next_cnt);
    free(rd->epoi_prev); free(rd->epat); free(rd->grpconf);
    free(rd->cpat); free(rd->ipat); free(rd->area);
    free(rd->ipoi_next); free(rd->ipoi_next_alt);
    free(rd->ipoi_next_cnt);
    free(rd->itembox_obji);
    free(rd->cpoi); free(rd->obji);
    free(rd->ktpj); free(rd->params); free(rd->ipoi);
    free(rd->itembox);
    free(rd->epoi_values);
    free(rd->params_x); free(rd->cpoi_x); free(rd->ktpj_x);
    free(rd->ktpc); free(rd->obji_x); free(rd->path); free(rd->poit);
    free(rd->kcl_pos_x); free(rd->kcl_nrm_x); free(rd->kcl_prism_x);
    free(rd->ktps_x); free(rd->ktpj_r); free(rd->cpoi_r);
    KclGrid *g = (KclGrid *)rd->grid;
    if (g) {
        free(g->ground_start); free(g->ground_items);
        free(g->wall_start); free(g->wall_items);
        free(g->overflow); free(g->scratch); free(g->seen); free(g);
    }
    memset(rd, 0, sizeof(*rd));
}

/* Barycentrico XZ: 1 if (x,z) inside do triangle; u/v p/ interpolar Y. */
static int tri_xz(const RaceTri *t, fx32 x, fx32 z, fx32 *u, fx32 *v)
{
    fx32 e1x = t->v[3] - t->v[0], e1z = t->v[5] - t->v[2];
    fx32 e2x = t->v[6] - t->v[0], e2z = t->v[8] - t->v[2];
    fx32 px = x - t->v[0], pz = z - t->v[2];
    s64 det = (s64)e1x * e2z - (s64)e2x * e1z;
    if (det == 0) return 0;
    s64 uu = ((s64)px * e2z - (s64)e2x * pz) * FX_ONE / det;
    s64 vv = ((s64)e1x * pz - (s64)px * e1z) * FX_ONE / det;
    if (uu < -DS17_TRI_TOL || vv < -DS17_TRI_TOL ||
        uu + vv > FX_ONE + DS17_TRI_TOL) return 0;
    *u = (fx32)uu; *v = (fx32)vv;
    return 1;
}

static int last_ground_group = 0;
static s16 last_ground_normal[3] = {0, 4096, 0};
static int last_ground_kind = 0, last_ground_variant = 0;
int race_ground_group(const RaceData *rd, fx32 x, fx32 z, fx32 ymax)
{
    fx32 y; int surf;
    if (!race_ground(rd, x, z, ymax, &y, &surf)) return -1;
    return last_ground_group;
}

/* colisao-fix: prox (so o snap da fisica; 1=deck acima,
 * 2/3=tambem mais perto com penalidade direcional, so ja em
 * kind19/ingreme): dentro da janela
 * de snap [ymax-1, ymax+0,35] escolhe o tri mais PERTO de ymax
 * se ele for claramente mais perto que o mais alto historico --
 * deck sobre a cabeca roubava a query e o kart caia atraves do
 * piso de baixo, e na saida do loop a tira que sobe (mais alta
 * no mesmo XZ) recapturava o kart da tira de saida. Sem
 * sobreposicao XZ (pista normal: 1 tri no ponto), identico. */
static int race_ground_impl(const RaceData *rd, fx32 x, fx32 z,
                            fx32 ymax, fx32 *y_out, int *surface_out,
                            int prox)
{
    int found = 0; fx32 best = 0; int best_surf = 0; int best_group = 0;
    s16 best_n[3] = {0, 4096, 0}; int best_kind = 0, best_var = 0;
    int snap_found = 0; fx32 snap_y = 0; int snap_surf = 0;
    fx32 snap_score = 0;
    int snap_group = 0; s16 snap_n[3] = {0, 4096, 0};
    int snap_kind = 0, snap_var = 0;
    int cand_n; const int *cand = grid_candidates(rd, 0, x, z, &cand_n);
    for (int ci = 0; ci < cand_n; ci++) {
        const RaceTri *t = &rd->tris[cand ? cand[ci] : ci];
        if (t->surface == 2) continue;
        if (x < t->minx || x > t->maxx || z < t->minz || z > t->maxz)
            continue;
        fx32 u, v;
        if (!tri_xz(t, x, z, &u, &v)) continue;
        fx32 y = t->v[1] + fx_mul(u, t->v[4] - t->v[1]) +
                 fx_mul(v, t->v[7] - t->v[1]);
        if (y > ymax + FX(DS17_GROUND_CEIL_X10 / 10.0f)) continue;
        int tkind_g = (t->attr >> 8) & 0x1f;
        int special_g = tkind_g == 7 || tkind_g == 12 ||
                        tkind_g == 18 || tkind_g == 19;
        if (!found || y > best ||
            (DS17_GROUND_PICK_SPECIAL && special_g &&
             y > best - FX(0.25f))) { found = 1; best = y; best_surf = t->surface; best_group = t->group;
            best_n[0] = t->normal[0];
            best_n[1] = t->normal[1];
            best_n[2] = t->normal[2];
            best_kind = (t->attr >> 8) & 0x1f;
            /* fase 10 E1: variant = bits 5..7 do attr (RefreshKartSurface:
             * ((hitValue & 0xe0) * (1 << 11)) >> 16); o >>13 antigo lia bits
             * altos e o jump pad caia sempre no variant 4. Medido nos
             * 32 ghosts: ver comentario no fim do arquivo. */
            best_var = (t->attr >> 5) & 7; }
        /* prox2/3 (loop): continuidade da tira -- descendo, tri
         * acima e a tira da frente recapturando (penaliza p/ a
         * saida abaixo vencer); subindo, tri abaixo e a tira de
         * saida cruzando sob a entrada (penaliza p/ a entrada
         * vencer). */
        fx32 score = fx_abs(y - ymax) +
                     ((prox == 2 && y > ymax) ||
                      (prox == 3 && y < ymax) ? FX(0.2f) : 0);
        if (prox && y <= ymax + FX(DS17_SNAP_HI_X100 / 100.0f) &&
            y >= ymax - FX(DS17_SNAP_LO_X100 / 100.0f) &&
            (!snap_found || score < snap_score)) {
            snap_found = 1; snap_y = y; snap_score = score;
            snap_surf = t->surface;
            snap_group = t->group;
            snap_n[0] = t->normal[0]; snap_n[1] = t->normal[1];
            snap_n[2] = t->normal[2];
            snap_kind = tkind_g; snap_var = (t->attr >> 5) & 7;
        }
    }
    if (prox && found && snap_found &&
        (best > ymax + FX(DS17_SNAP_HI_X100 / 100.0f) ||
         (prox > 1 &&
          fx_abs(snap_y - ymax) < fx_abs(best - ymax) - FX(0.05f)))) {
        best = snap_y; best_surf = snap_surf; best_group = snap_group;
        best_n[0] = snap_n[0]; best_n[1] = snap_n[1];
        best_n[2] = snap_n[2]; best_kind = snap_kind;
        best_var = snap_var;
    }
    if (found) { *y_out = best; last_ground_group = best_group;
                 last_ground_normal[0] = best_n[0];
                 last_ground_normal[1] = best_n[1];
                 last_ground_normal[2] = best_n[2];
                 last_ground_kind = best_kind;
                 last_ground_variant = best_var;
                 if (surface_out) *surface_out = best_surf; }
    return found;
}

int race_ground(const RaceData *rd, fx32 x, fx32 z, fx32 ymax,
                fx32 *y_out, int *surface_out)
{
    return race_ground_impl(rd, x, z, ymax, y_out, surface_out, 0);
}

int race_ground_normal(const RaceData *rd, fx32 x, fx32 z, fx32 ymax,
                       fx32 *y_out, float normal[3])
{
    int surf;
    normal[0] = 0.0f; normal[1] = 1.0f; normal[2] = 0.0f;
    if (!race_ground(rd, x, z, ymax, y_out, &surf)) return 0;
    {
        float nx = last_ground_normal[0] / 4096.0f;
        float ny = last_ground_normal[1] / 4096.0f;
        float nz = last_ground_normal[2] / 4096.0f;
        float nl = sqrtf(nx * nx + ny * ny + nz * nz);
        if (nl > 0.001f) {
            normal[0] = nx / nl; normal[1] = ny / nl;
            normal[2] = nz / nl;
        }
    }
    return 1;
}

/* Fase 13: idem race_ground mas query (x,z,ymax) e y em fx12
 * mundo (vertices do asset seguem modelo<<4). Mesma selecao:
 * maior y <= ymax+2 modelo; last_ground_* idem. */
static __attribute__((unused)) int race_ground_x(
    const RaceData *rd, s32 x, s32 z, s32 ymax,
                         s32 *y_out, int *surface_out)
{
    int found = 0; s32 best = 0; int best_surf = 0, best_group = 0;
    int cand_n;
    const int *cand = grid_candidates(rd, 0, x >> 4, z >> 4, &cand_n);
    for (int ci = 0; ci < cand_n; ci++) {
        const RaceTri *t = &rd->tris[cand ? cand[ci] : ci];
        if (t->surface == 2) continue;
        if (x < ((t->minx * (1 << 4))) || x > ((t->maxx * (1 << 4))) ||
            z < ((t->minz * (1 << 4))) || z > ((t->maxz * (1 << 4))))
            continue;
        /* Phase 14: vertices crus fx12 world (FX14) when houver */
        const s32 *rv = (DS14_GROUNDRAW && t->prism_idx >= 0)
                        ? t->raw_v : NULL;
        s32 e1x = rv ? rv[3] - rv[0] : (t->v[3] - t->v[0]) * (1 << 4);
        s32 e1z = rv ? rv[5] - rv[2] : (t->v[5] - t->v[2]) * (1 << 4);
        s32 e2x = rv ? rv[6] - rv[0] : (t->v[6] - t->v[0]) * (1 << 4);
        s32 e2z = rv ? rv[8] - rv[2] : (t->v[8] - t->v[2]) * (1 << 4);
        s32 px = x - (rv ? rv[0] : (t->v[0] * (1 << 4)));
        s32 pz = z - (rv ? rv[2] : (t->v[2] * (1 << 4)));
        s64 det = (s64)e1x * e2z - (s64)e2x * e1z;
        if (det == 0) continue;
        s64 uu = ((s64)px * e2z - (s64)e2x * pz) * FX_ONE / det;
        s64 vv = ((s64)e1x * pz - (s64)px * e1z) * FX_ONE / det;
        if (uu < -64 || vv < -64 || uu + vv > FX_ONE + 64) continue;
        s32 y = (rv ? rv[1] : (t->v[1] * (1 << 4))) +
                (s32)(((s64)uu * (rv ? rv[4] - rv[1]
                                     : (t->v[4] - t->v[1]) * (1 << 4))) >> 12) +
                (s32)(((s64)vv * (rv ? rv[7] - rv[1]
                                     : (t->v[7] - t->v[1]) * (1 << 4))) >> 12);
        if (y > ymax + (FX(2.0f) * (1 << 4))) continue;
        if (!found || y > best) {
            found = 1; best = y; best_surf = t->surface;
            best_group = t->group;
            last_ground_normal[0] = t->normal[0];
            last_ground_normal[1] = t->normal[1];
            last_ground_normal[2] = t->normal[2];
            last_ground_kind = (t->attr >> 8) & 0x1f;
            last_ground_variant = (t->attr >> 5) & 7;
        }
    }
    if (found) { *y_out = best; last_ground_group = best_group;
                 if (surface_out) *surface_out = best_surf; }
    return found;
}

/* ---- Fase 13 frente A: base numerica DS ----
 * SUBPIXEL = mPos/mVelocity em fx12 mundo (16x mais fino que o
 * fx modelo): velocidade mul12(eased, scaled mundo) sem truncar
 * p/ modelo, integracao e push de parede acumulam a fracao;
 * pos[]/vel[] legados = >>4. WALLCENTER = centro/centro
 * anterior da esfera de parede a partir de pos_x/prev_pos_x.
 * GROUND = query/snap de chao no XZ preciso (vertices seguem
 * quantizados no asset). TURNANGLE = angulo inicial do drift
 * exato da decompilacao (hopStartForward x row2 projetado).
 * Padroes decididos por medicao (log no topo). */
#ifndef DS13_SUBPIXEL
#define DS13_SUBPIXEL 0
#endif
#ifndef DS13_TURNANGLE
#define DS13_TURNANGLE 0
#endif
#ifndef DS13_GROUND
#define DS13_GROUND 0
#endif
#ifndef DS13_WALLCENTER
#define DS13_WALLCENTER 0
#endif
#ifndef DS13_PRISM
#define DS13_PRISM 0 /* prisma KCL whole (with DS11_SPHERE) */
#endif
#ifndef DS13_SPAWNX
#define DS13_SPAWNX 0 /* offset TT 0x800 without truncar p/ model */
#endif

/* Parede (fase 3.2 - correcao do "Mario falls off the track"):
 * a versao anterior so colidia se o CENTRO do kart caísse dentro da
 * projecao XZ do triangulo da parede. Parede vertical projeta uma
 * LINHA (area XZ mediana = 0 nos 576 tris da Figure-8), entao a
 * colisao praticamente nunca disparava e o kart atravessava a
 * barreira e caia fora da pista.
 * Agora: capsula (circulo XZ de raio do kart) contra cada SEGMENTO
 * XZ da parede, com a normal KCL decidindo o lado valido (a normal
 * aponta p/ o lado dirigivel em 473/560 paredes verticais da
 * Figure-8; nas demais, o empurrao radial resolve). A integracao
 * anda em subpassos de <=0,12 unid. p/ nao tunelar em boost. */
/* Fase 10 E3/E4: esfera 3D vs triangulos KCL, como
 * CollideSphereWithCourse: centro = pos + (raio + 0x400 mundo) * up
 * (ComputeKartCollisionCenter; up aproximado pela normal do chao,
 * sem o quaternion de tilt), penetracao = raio - distancia ao
 * ponto mais proximo do triangulo, push ao longo de
 * (centro - ponto_mais_proximo). Triangulo com o centro anterior
 * atras do plano e' ignorado (queryFlags=1 do kart).
 * E3 parede (kinds 8/9/14/16/21): cp 1719->1770, dist -921.
 * Push agregado max+min (E3b) e sem subpassos (E3c/E3d) pioraram
 * cp (1693/1729/1733) e foram revertidos; fica sequencial com
 * subpassos XZ. Normal de contato = normal do plano mais fundo
 * (secondNormal). Antes: capsula XZ contra segmentos projetados. */
static float tri_closest_point(const RaceTri *t, float cx, float cy,
                               float cz, float q_out[3])
{
    float ax = FXF(t->v[0]), ay = FXF(t->v[1]), az = FXF(t->v[2]);
    float bx = FXF(t->v[3]), by = FXF(t->v[4]), bz = FXF(t->v[5]);
    float dx = FXF(t->v[6]), dy = FXF(t->v[7]), dz = FXF(t->v[8]);
    float abx = bx - ax, aby = by - ay, abz = bz - az;
    float acx = dx - ax, acy = dy - ay, acz = dz - az;
    float apx = cx - ax, apy = cy - ay, apz = cz - az;
    float d1 = abx * apx + aby * apy + abz * apz;
    float d2 = acx * apx + acy * apy + acz * apz;
    float qx, qy, qz;
    if (d1 <= 0 && d2 <= 0) { qx = ax; qy = ay; qz = az; }
    else {
        float bpx = cx - bx, bpy = cy - by, bpz = cz - bz;
        float d3 = abx * bpx + aby * bpy + abz * bpz;
        float d4 = acx * bpx + acy * bpy + acz * bpz;
        if (d3 >= 0 && d4 <= d3) { qx = bx; qy = by; qz = bz; }
        else {
            float vc = d1 * d4 - d3 * d2;
            if (vc <= 0 && d1 >= 0 && d3 <= 0) {
                float v = d1 / (d1 - d3);
                qx = ax + abx * v; qy = ay + aby * v; qz = az + abz * v;
            } else {
                float cpx = cx - dx, cpy = cy - dy, cpz = cz - dz;
                float d5 = abx * cpx + aby * cpy + abz * cpz;
                float d6 = acx * cpx + acy * cpy + acz * cpz;
                if (d6 >= 0 && d5 <= d6) { qx = dx; qy = dy; qz = dz; }
                else {
                    float vb = d5 * d2 - d1 * d6;
                    if (vb <= 0 && d2 >= 0 && d6 <= 0) {
                        float w = d2 / (d2 - d6);
                        qx = ax + acx * w; qy = ay + acy * w;
                        qz = az + acz * w;
                    } else {
                        float va = d3 * d6 - d5 * d4;
                        if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) {
                            float w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
                            qx = bx + (dx - bx) * w;
                            qy = by + (dy - by) * w;
                            qz = bz + (dz - bz) * w;
                        } else {
                            float den = 1.0f / (va + vb + vc);
                            float v = vb * den, w = vc * den;
                            qx = ax + abx * v + acx * w;
                            qy = ay + aby * v + acy * w;
                            qz = az + abz * v + acz * w;
                        }
                    }
                }
            }
        }
    }
    q_out[0] = qx; q_out[1] = qy; q_out[2] = qz;
    float ex = cx - qx, ey = cy - qy, ez = cz - qz;
    return sqrtf(ex * ex + ey * ey + ez * ez);
}

static int sphere_tri_push(const RaceTri *t, float cx, float cy,
                           float cz, float R, float *pen_out,
                           float push[3])
{
    float q[3];
    float dist = tri_closest_point(t, cx, cy, cz, q);
    if (dist >= R) return 0;
    float pen = R - dist;
    *pen_out = pen;
    if (dist > 0.0001f) {
        float sc = pen / dist;
        push[0] = (cx - q[0]) * sc;
        push[1] = (cy - q[1]) * sc;
        push[2] = (cz - q[2]) * sc;
    } else {
        push[0] = t->normal[0] / 4096.0f * pen;
        push[1] = t->normal[1] / 4096.0f * pen;
        push[2] = t->normal[2] / 4096.0f * pen;
    }
    return 1;
}

static void sphere_center(const RaceKart *k, float R, float c[3],
                          float pc[3])
{
#if DS15_WALLUP
    /* ComputeKartCollisionCenter: up = row1 do combinado (tilt) */
    float upx = FXF(k->rot_row[1][0]), upy = FXF(k->rot_row[1][1]),
          upz = FXF(k->rot_row[1][2]);
#else
    float upx = FXF(k->ground_normal[0]), upy = FXF(k->ground_normal[1]),
          upz = FXF(k->ground_normal[2]);
#endif
    float ul = sqrtf(upx * upx + upy * upy + upz * upz);
    if (ul < 0.5f) { upx = 0; upy = 1; upz = 0; ul = 1; }
    upx /= ul; upy /= ul; upz /= ul;
    float coff = R + 0.015625f; /* radius + 0x400 world (model) */
#if DS13_SUBPIXEL && DS13_WALLCENTER
    if (k->pos_x_sync) {
        for (int a = 0; a < 3; a++) {
            c[a] = k->pos_x[a] / 65536.0f;
            pc[a] = k->prev_pos_x[a] / 65536.0f;
        }
        c[0] += upx * coff; c[1] += upy * coff; c[2] += upz * coff;
        pc[0] += upx * coff; pc[1] += upy * coff; pc[2] += upz * coff;
        return;
    }
#endif
    c[0] = FXF(k->pos[0]) + upx * coff;
    c[1] = FXF(k->pos[1]) + upy * coff;
    c[2] = FXF(k->pos[2]) + upz * coff;
    pc[0] = FXF(k->prev_pos[0]) + upx * coff;
    pc[1] = FXF(k->prev_pos[1]) + upy * coff;
    pc[2] = FXF(k->prev_pos[2]) + upz * coff;
}

static int prev_behind_plane(const RaceTri *t, const float pc[3])
{
    float nx = t->normal[0] / 4096.0f, ny = t->normal[1] / 4096.0f,
          nz = t->normal[2] / 4096.0f;
    float d = (pc[0] - FXF(t->v[0])) * nx + (pc[1] - FXF(t->v[1])) * ny +
              (pc[2] - FXF(t->v[2])) * nz;
    return d < 0.0f;
}

static __attribute__((unused)) void collide_walls(const RaceData *rd, RaceKart *k, fx32 radius, s32 radius_x)
{
    float R = DS17_WALL_RADIUS_RAW && radius_x > 0
                  ? radius_x / 65536.0f : FXF(radius);
    float deepest = 0.0f;
    int cand_n;
    const int *cand = grid_candidates(rd, 1, k->pos[0], k->pos[2],
                                      &cand_n);
    for (int pass = 0; pass < DS15_WALL_PASSES; pass++) {
        float c[3], pc[3];
        sphere_center(k, R, c, pc);
        for (int ci = 0; ci < cand_n; ci++) {
            const RaceTri *t = &rd->tris[cand ? cand[ci] : ci];
            int tkind = (t->attr >> 8) & 0x1f;
            if (t->surface != 2 && tkind != 15) continue;
            if (c[0] < FXF(t->minx) - R || c[0] > FXF(t->maxx) + R ||
                c[2] < FXF(t->minz) - R || c[2] > FXF(t->maxz) + R)
                continue;
            if (!DS17_WALL_NO_PREV_BEHIND && prev_behind_plane(t, pc)) continue;
            float pen, push[3];
            if (!sphere_tri_push(t, c[0], c[1], c[2], R, &pen, push))
                continue;
            if (tkind == 15 && rd->ktpc_count > 0 &&
                rd->cpoi_count > 0)
                k->cannon = 1; /* boca do canhao (phase 16) */
            if (DS13_SUBPIXEL && k->pos_x_sync) {
                /* push acumula a fracao fx12 world (phase 13) */
                for (int a = 0; a < 3; a++) {
                    k->pos_x[a] += (s32)(push[a] * 65536.0f);
                    k->pos[a] = k->pos_x[a] >> 4;
                }
            } else {
                k->pos[0] += FX(push[0]);
                k->pos[1] += FX(push[1]);
                k->pos[2] += FX(push[2]);
            }
            c[0] += push[0]; c[1] += push[1]; c[2] += push[2];
            if (pen > deepest) {
                deepest = pen;
                k->contact_touch = 1;
                k->contact_kind = (t->attr >> 8) & 0x1f;
                k->contact_variant = (t->attr >> 5) & 7;
                float nx = t->normal[0] / 4096.0f;
                float nz = t->normal[2] / 4096.0f;
                float nl = sqrtf(nx * nx + nz * nz);
                if (nl > 0.001f) {
                    k->contact_nx = FX(nx / nl);
                    k->contact_nz = FX(nz / nl);
                }
            }
        }
    }
}

/* ---- colisao-fix: adesao a superficie ingreme (loop t15) ----
 * O snap XZ (heightfield) nao representa parede/teto: no loop da
 * Rainbow os tris kind19/grupo11 tem normal girando ate (0,-1,0),
 * a projecao XZ vira linha e o kart passava reto/caia. Aqui, SO
 * quando ja esta em kind19 ou com ground_normal.y<0,5 (gate do
 * chamador), a esfera do kart (centro = pos + up*(R+0x400 mundo),
 * como sphere_center) colide com os tris de chao proximos e o
 * push e ao longo da normal do tri mais fundo (sphere_tri_push).
 * Tolerancia = janela do snap: deteccao com R+0,35 e push/pull
 * p/ pos ficar a 0,0156 da superficie (pull max 0,35, como o
 * snap-hi; penetracao max 1,0, como o snap-lo). Aplica so se o
 * tri e ingreme (normal.y<0,5) ou o kart ja vem inclinado em
 * kind19 (ground_normal.y<0,85, saida do loop): painel kind19
 * plano de pista normal nao muda nada. Retorna 1 em contato e
 * preenche kind/grupo/variant/surface/normal do tri mais fundo;
 * pos ja empurrada. */
typedef struct {
    int kind, group, variant, surface;
    s16 normal[3];
} SteepHit;
static int steep_ground_contact(const RaceData *rd, RaceKart *k,
                                fx32 radius, SteepHit *hit)
{
    float R = radius > 0 ? FXF(radius) : 0.5f;
    float up[3] = { FXF(k->ground_normal[0]),
                    FXF(k->ground_normal[1]),
                    FXF(k->ground_normal[2]) };
    float ul = sqrtf(up[0] * up[0] + up[1] * up[1] +
                     up[2] * up[2]);
    if (ul < 0.5f) { up[0] = 0; up[1] = 1; up[2] = 0; ul = 1; }
    up[0] /= ul; up[1] /= ul; up[2] /= ul;
    float coff = R + 0.015625f; /* radius + 0x400 world (model) */
    float c[3], pc[3];
    for (int a = 0; a < 3; a++) {
        c[a] = FXF(k->pos[a]) + up[a] * coff;
        pc[a] = FXF(k->prev_pos[a]) + up[a] * coff;
    }
    const float tol = DS17_SNAP_HI_X100 / 100.0f;      /* 0,35 */
    const float max_pen = tol + DS17_SNAP_LO_X100 / 100.0f;
    float deepest = -1.0f, best_push[3] = {0, 0, 0};
    int cand_n;
    const int *cand = grid_candidates(rd, 2, k->pos[0], k->pos[2],
                                      &cand_n);
    for (int ci = 0; ci < cand_n; ci++) {
        const RaceTri *t = &rd->tris[cand ? cand[ci] : ci];
        int tkind = (t->attr >> 8) & 0x1f;
        if (t->surface == 2 && tkind != 19) continue;
        if (tkind == 10 || tkind == 11) continue; /* agua/fora */
        float ny = t->normal[1] / 4096.0f;
        if (ny >= 0.5f &&
            !(tkind == 19 && up[1] < 0.85f)) continue;
        if (c[0] < FXF(t->minx) - R - tol ||
            c[0] > FXF(t->maxx) + R + tol ||
            c[2] < FXF(t->minz) - R - tol ||
            c[2] > FXF(t->maxz) + R + tol)
            continue;
        /* centro anterior atras do plano: tunelou p/ o outro
         * lado (underside) -- push empurraria p/ dentro */
        if (prev_behind_plane(t, pc)) continue;
        float pen, push[3];
        if (!sphere_tri_push(t, c[0], c[1], c[2], R + tol,
                             &pen, push))
            continue;
        if (pen > max_pen) continue; /* fundo demais: outro deck */
        if (pen <= deepest) continue;
        deepest = pen;
        /* push/pull p/ distancia R do centro (pos na superficie):
         * magnitude pen-tol ao longo da direcao do push */
        float sc = pen > 0.0001f ? (pen - tol) / pen : 0.0f;
        for (int a = 0; a < 3; a++) best_push[a] = push[a] * sc;
        hit->kind = tkind; hit->group = t->group;
        hit->variant = (t->attr >> 5) & 7;
        hit->surface = t->surface;
        hit->normal[0] = t->normal[0];
        hit->normal[1] = t->normal[1];
        hit->normal[2] = t->normal[2];
    }
    if (deepest < 0.0f) return 0;
    for (int a = 0; a < 3; a++) {
        k->pos[a] += FX(best_push[a]);
        if (k->pos_x_sync) k->pos_x[a] = k->pos[a] << 4;
    }
    return 1;
}

/* ---- Fase 11 frente A: estado DS conjunto ----
 * Toggles de ablacao (medir conjunto x partes; padrao = conjunto):
 * TILT quaternion/rows/forward/groundFactor, SPHERE esfera
 * chao+parede agregada (CollideSphereWithCourse), HITFACTOR
 * mSpeedLimitHitFactor aplicado, ORDER ordem motion->collision
 * (boost decrementa no forward-speed, drift nasce/termina no
 * motion, superficie refresca na colisao). */
#ifndef DS11_TILT
#define DS11_TILT 1
#endif
#ifndef DS11_SPHERE
#define DS11_SPHERE 0 /* revertido phase 11, see log */
#endif
#ifndef DS11_HITFACTOR
#define DS11_HITFACTOR 1
#endif
#ifndef DS11_ORDER
#define DS11_ORDER 1
#endif
#ifndef DS11_BOOSTROT
#define DS11_BOOSTROT 1
#endif
#ifndef DS11_SLOPE
#define DS11_SLOPE 1 /* phase 15: on c/ DS15_SLOPE_THR=0 */
#endif
#ifndef DS11_BOOSTDEC
#define DS11_BOOSTDEC 0 /* revertido phase 11 */
#endif
#ifndef DS11_DRIFTEND_CONTACT
#define DS11_DRIFTEND_CONTACT 0 /* revertido phase 11 */
#endif
#ifndef DS11_DRIFTSTART
#define DS11_DRIFTSTART 1
#endif
#ifndef DS11_TURNEDVEL
#define DS11_TURNEDVEL 1
#endif
#ifndef DS11_KEEP_BIT4
#define DS11_KEEP_BIT4 0
#endif
#ifndef DS11_HITQUEUE_START
#define DS11_HITQUEUE_START 1
#endif

/* ---- Fase 12 frente A: D1 params fx12 + giro/heading exatos ----
 * Toggles de ablacao (padrao decidido por medicao nos 32 ghosts,
 * ver log no topo): PARAMS = speed/limite/aceleracao em fx12
 * mundo com os params crus do GHO1 (sem o >>4 do KartParams);
 * HEADING = heading/turn goal/turn rate/turn angle/drift rate/
 * heading rate em unidades u16/volta com as formulas da
 * decompilacao (ApplyKartTurn/AdvanceKartTurnHeading/
 * AdvanceKartDriftTurnAngle); RESPAWN = espera fiel (kind10/11
 * ou y<0, 121 frames, slot do checkpoint atual, drop +0x28000);
 * SURFACE_TIMING = fator/ease de superficie refrescados na
 * colisao (RefreshKartSurface) em vez de no motion. */
#ifndef DS12_PARAMS
#define DS12_PARAMS 0
#endif
#ifndef DS12_HEADING
#define DS12_HEADING 0
#endif
#ifndef DS12_RESPAWN
#define DS12_RESPAWN 0
#endif
#ifndef DS12_SURFACE_TIMING
#define DS12_SURFACE_TIMING 0
#endif
#ifndef DS12_VERTICAL
#define DS12_VERTICAL 0
#endif
#ifndef DS12_SPAWN
#define DS12_SPAWN 1 /* phase 12: on (cp 1815->1844) */
#endif


/* MUL_FIXED12_NO_ROUND / ROUNDED of the decompilacao (types.h) */
static s32 mul12(s32 a, s32 b) { return (s32)(((s64)a * b) >> 12); }
static s32 mul12r(s32 a, s32 b)
{ return (s32)(((s64)a * b + 0x800) >> 12); }
/* FX_Div do SDK: (a<<12)/b truncado p/ zero */
static s32 fx_div12(s32 a, s32 b)
{ return b ? (s32)(((s64)a * (1 << 12)) / b) : 0; }
/* units u16/volta -> rad fx32 (25736 = 2*pi*4096) */
static fx32 units_to_rad(s32 u)
{ return (fx32)(((s64)u * 25736 + (u >= 0 ? 32768 : -32768)) /
                65536); }
static s32 rad_to_units(fx32 r)
{ return (s32)(((s64)r * 65536 + (r >= 0 ? 12868 : -12868)) /
               25736); }
static int wrap_units(s32 u)
{
    u &= 0xffff;
    return u >= 32768 ? u - 65536 : u;
}
/* Sincroniza o estado preciso com os campos legados. Escrita
 * externa (spawn/respawn/cannon/spin/item) muda speed/yaw sem
 * passar pelo estado preciso: detecta pela divergencia e
 * reancora. Dentro do frame quem manda e' o estado preciso e
 * os legados sao escritos a partir dele. */
static void ds12_sync_in(RaceKart *k)
{
    if (!k->ds12_sync) {
        k->speed_x = (k->speed * (1 << 4));
        k->speed_limit_x = (k->speed_limit * (1 << 4));
        k->vel_len_x = (k->vel_len * (1 << 4));
        k->heading_x = wrap_units(rad_to_units(k->yaw));
        k->turn_goal_x = rad_to_units(k->turn_goal);
        k->turn_rate_x = rad_to_units(k->turn_rate_state);
        k->turn_angle_x = rad_to_units(k->turn_angle);
        k->drift_rate_x = rad_to_units(k->drift_angle_rate);
        k->heading_rate_x = rad_to_units(k->heading_rate);
        k->ease_factor = FX_ONE;
        k->respawn_wait = 0; k->respawn_slot = -1;
        k->respawn_vel_scale = FX_ONE;
        k->respawn_fall = 0; k->respawn_slow_stop = 0;
        k->ds12_sync = 1;
        return;
    }
    if ((k->speed_x >> 4) != k->speed) k->speed_x = (k->speed * (1 << 4));
    if ((k->speed_limit_x >> 4) != k->speed_limit)
        k->speed_limit_x = (k->speed_limit * (1 << 4));
    if (wrap_units(k->heading_x - rad_to_units(k->yaw)) > 2 ||
        wrap_units(k->heading_x - rad_to_units(k->yaw)) < -2)
        k->heading_x = wrap_units(rad_to_units(k->yaw));
    if (rad_to_units(k->turn_angle) - k->turn_angle_x > 2 ||
        rad_to_units(k->turn_angle) - k->turn_angle_x < -2)
        k->turn_angle_x = rad_to_units(k->turn_angle);
}
static void ds12_sync_speed(RaceKart *k)
{ k->speed = k->speed_x >> 4; }
static void ds12_sync_yaw(RaceKart *k)
{
    k->heading_x = wrap_units(k->heading_x);
    k->yaw = units_to_rad(k->heading_x);
}
/* Fase 13: reancora pos_x onde pos[] foi escrito por fora da
 * integracao precisa (spawn/respawn/snap de chao/teleporte de
 * item/teste). Eixo nao tocado mantem a fracao subpixel. */
static void ds13_sync_in(RaceKart *k)
{
    if (!k->pos_x_sync) {
        for (int a = 0; a < 3; a++) {
            k->pos_x[a] = (k->pos[a] * (1 << 4));
            k->prev_pos_x[a] = k->pos_x[a];
            k->vel_x[a] = (k->vel[a] * (1 << 4));
        }
        k->pos_x_sync = 1;
        return;
    }
    for (int a = 0; a < 3; a++)
        if ((k->pos_x[a] >> 4) != k->pos[a])
            k->pos_x[a] = (k->pos[a] * (1 << 4));
}


/* RefreshKartSurface (kart_ground_contact.c): grupo pela funcao
 * de superficie do kind, target = surf_factor[grupo] (grupo 0 =
 * 1,0; fator do personagem ja multiplicado arredondado em
 * InitKartPhysicalParams quando <1), suaviza x0,3 arredondado
 * p/ baixo e na hora p/ cima, ease = ease[grupo]. Painel
 * kind7/18 (grupo 8) e kind19 (grupo 11): boost 60f; kind18
 * liga o piso 0x8800 enquanto estiver nele. */
/* Fase 19F StartKartBoost (kart_drift.c): timer=max, flag
 * ITEM_BOOST so liga (MT nao desliga = PRB), sem boost em
 * respawn fall nem sob Killer. */
static int boost_start_k(Race *race, RaceKart *k, int frames,
                         int is_item)
{
    if (frames <= 0 || k->respawn_fall ||
        k->state == RACE_KART_RESPAWNING)
        return 0;
    if (race) {
        int idx = (int)(k - race->karts);
        if (idx >= 0 && idx < RACE_KARTS &&
            race->items.karts[idx].bullet_timer > 0)
            return 0;
    }
    if (frames > k->boost_timer) k->boost_timer = frames;
    if (is_item) k->boost_is_item = 1;
    k->events |= RACE_EV_BOOST;
    return 1;
}
int race_boost_start(Race *race, int kart_idx, int frames,
                     int is_item)
{
    if (!race || kart_idx < 0 || kart_idx >= RACE_KARTS) return 0;
    return boost_start_k(race, &race->karts[kart_idx], frames,
                         is_item);
}
static void refresh_surface(RaceKart *k, const RaceData *rd,
                            const KartParams *par, int group,
                            int kind)
{
    fx32 target = group == 0 ? FX_ONE : par->surf_factor[group];
    if (target < FX_ONE) {
        fx32 cf = (k->char_row >= 0 && k->char_row < rd->char_count)
                  ? rd->char_surf[k->char_row]
                  : rd->char_surf_factor;
        target = mul12r(target, cf);
    }
    if (k->surf_factor_state == 0) k->surf_factor_state = FX_ONE;
    if (target >= k->surf_factor_state)
        k->surf_factor_state = target;
    else
        k->surf_factor_state +=
            mul12r(target - k->surf_factor_state, 1228);
    k->ease_factor = par->ease[group];
    k->boost_floor = kind == 18;
    if (kind == 7 || kind == 18 || kind == 19)
        boost_start_k(NULL, k, 60, 1);
}

static float v3_dot_f(const float a[3], const float b[3])
{ return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void v3_cross_f(const float a[3], const float b[3], float o[3])
{
    o[0] = a[1] * b[2] - a[2] * b[1];
    o[1] = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
}
static float v3_len_f(const float a[3]) { return sqrtf(v3_dot_f(a, a)); }

/* Quaternion fx12 (x,y,z,w). TryQuaternionFromVectors(up, alvo):
 * cross/sqrt((dot+1)*2), w = sqrt/2; sinal continuo c/ o anterior
 * (AdvanceKartQuaternionFromVector zera y: cross(up,n) ja tem y=0). */
static void quat_from_up_to(const float target[3], const fx32 prev[4],
                            fx32 q[4])
{
    float tl = v3_len_f(target);
    float t[3] = {0, 1, 0};
    if (tl > 0.001f) { t[0] = target[0] / tl; t[1] = target[1] / tl;
                       t[2] = target[2] / tl; }
    float dot = t[1];
    /* colisao-fix (loop t15): alvo (0,-1,0) e singular (eixo do
     * cross indefinido). Antes voltava identidade e o kart
     * desviraria no topo do loop; mantem o quaternion anterior
     * (180 graus em torno do eixo lateral, ja alcancado na
     * subida). Perto do topo, cross(up,t) troca de sinal e o
     * quaternion cru salta p/ o antipoda: continuidade pelo
     * dot completo com o anterior, nao so pelo sinal de w. */
    if (dot < -0.999f) {
        for (int i = 0; i < 4; i++) q[i] = prev[i];
        return;
    }
    float s = sqrtf((dot + 1.0f) * 2.0f);
    if (s <= 0.0001f) {
        for (int i = 0; i < 4; i++) q[i] = prev[i];
        return;
    }
    float up[3] = {0, 1, 0}, cr[3];
    v3_cross_f(up, t, cr);
    q[0] = FX(cr[0] / s); q[1] = 0; q[2] = FX(cr[2] / s);
    q[3] = FX(s * 0.5f);
    if (q[0] * (float)prev[0] + q[2] * (float)prev[2] +
        q[3] * (float)prev[3] < 0.0f) {
        q[0] = -q[0]; q[2] = -q[2]; q[3] = -q[3];
    }
}
static void quat_normalize(fx32 q[4])
{
    float l = sqrtf((float)q[0] * q[0] + (float)q[1] * q[1] +
                    (float)q[2] * q[2] + (float)q[3] * q[3]);
    if (l < 1.0f) { q[0] = q[1] = q[2] = 0; q[3] = FX_ONE; return; }
    for (int i = 0; i < 4; i++) q[i] = (fx32)(q[i] * 4096.0f / l);
}
/* QuaternionBlend + normaliza (DS normaliza o combinado; aqui o
 * tilt, p/ as linhas sairem ortonormais). */
static void quat_blend(fx32 cur[4], const fx32 target[4], fx32 blend)
{
    for (int i = 0; i < 4; i++)
        cur[i] += fx_mul(blend, target[i] - cur[i]);
    quat_normalize(cur);
}
static void quat_rotate(const fx32 q[4], const float v[3], float o[3])
{
    float x = FXF(q[0]), y = FXF(q[1]), z = FXF(q[2]), w = FXF(q[3]);
    float uv[3] = { y * v[2] - z * v[1], z * v[0] - x * v[2],
                    x * v[1] - y * v[0] };
    float uuv[3] = { y * uv[2] - z * uv[1], z * uv[0] - x * uv[2],
                     x * uv[1] - y * uv[0] };
    for (int i = 0; i < 3; i++) o[i] = v[i] + 2.0f * (w * uv[i] + uuv[i]);
}
/* lines do heading (without tilt): row0 side esq., row1 up, row2 front */
static void heading_rows(fx32 yaw, float row[3][3])
{
    float s = sinf(FXF(yaw)), c = cosf(FXF(yaw));
    row[0][0] = -c; row[0][1] = 0; row[0][2] = s;
    row[1][0] = 0;  row[1][1] = 1; row[1][2] = 0;
    row[2][0] = -s; row[2][1] = 0; row[2][2] = -c;
}
static void ds_state_init(RaceKart *k)
{
    float row[3][3];
    heading_rows(k->yaw, row);
    for (int i = 0; i < 3; i++)
        for (int a = 0; a < 3; a++) k->rot_row[i][a] = FX(row[i][a]);
    k->tilt_quat[0] = k->tilt_quat[1] = k->tilt_quat[2] = 0;
    k->tilt_quat[3] = FX_ONE;
    k->air_tilt_quat[0] = k->air_tilt_quat[1] = k->air_tilt_quat[2] = 0;
    k->air_tilt_quat[3] = FX_ONE;
    for (int a = 0; a < 3; a++) {
        k->draw_pos[a] = k->pos[a];
        k->prev_pos[a] = k->pos[a];
        k->fwd[a] = k->rot_row[2][a];
        k->turned_fwd[a] = k->rot_row[2][a];
        k->signed_turned_fwd[a] = k->rot_row[2][a];
        k->push_vel[a] = 0; k->point_motion[a] = 0;
        k->contact_normal[a] = 0;
    }
    k->quat_blend = 491; /* FIXED12_RATIO(12,100) do ResetKart */
    k->ground_factor = FX_ONE;
    k->vel_scale = FX_ONE;
    k->air_tilt_angle = 0;
    k->turn_goal = 0;
    k->drift_armed = 0;
    k->boost_floor = 0;
    k->attractor_on = 0;
    k->course_hit_timer = 0;
    k->landing_timer = 0;
    k->ds12_sync = 0; /* reancora speed/heading precisos no spawn */
    k->pos_x_sync = 0; /* phase 13: idem pos_x */
    k->ease_factor = FX_ONE;
    k->respawn_wait = 0; k->respawn_slot = -1;
    k->respawn_fall = 0; k->respawn_slow_stop = 0;
    k->respawn_landing = 0; k->sink_frames = 0;
    k->respawn_water = 0;
    if (k->ground_normal[0] == 0 && k->ground_normal[1] == 0 &&
        k->ground_normal[2] == 0)
        k->ground_normal[1] = FX_ONE;
    k->ds_init = 1;
}
/* AdvanceKartOrientation + AdvanceKartDrawState (linhas/drawPos):
 * alvo do tilt = normal do chao (ou air-tilt apos 5 frames no ar,
 * blend 0,06 e velocityScale = |dot(velDir,row2)| min 0,7). */
static void ds_orientation(RaceKart *k, const float ground_n[3])
{
    k->vel_scale = FX_ONE;
    if (k->air_frames > 5) {
        k->quat_blend = 246; /* FIXED12_RATIO(6,100) */
        if (k->vel_len >= 256 && (k->rot_row[1][1] > 0 ||
            k->ground_normal[1] < FX_ONE / 2)) { /* colisao-fix: loop */
            /* ComputeKartAirTiltQuaternion: up girado em torno do
             * eixo lateral do heading pelo mAirTiltAngle */
            float axis[3], up[3] = {0, 1, 0}, tilted[3];
            float row[3][3];
            heading_rows(k->yaw, row);
            axis[0] = row[0][0]; axis[1] = row[0][1]; axis[2] = row[0][2];
            float ang = k->air_tilt_angle * 6.2831853f / 65536.0f;
            float ca = cosf(ang), sa = sinf(ang), cr[3];
            v3_cross_f(axis, up, cr);
            float d = v3_dot_f(axis, up);
            for (int i = 0; i < 3; i++)
                tilted[i] = up[i] * ca + cr[i] * sa +
                            axis[i] * d * (1.0f - ca);
            quat_from_up_to(tilted, k->air_tilt_quat,
                            k->air_tilt_quat);
            if (!k->hopping) {
                float vd[3] = { FXF(k->vel_dir[0]), FXF(k->vel_dir[1]),
                                FXF(k->vel_dir[2]) };
                float r2[3] = { FXF(k->rot_row[2][0]),
                                FXF(k->rot_row[2][1]),
                                FXF(k->rot_row[2][2]) };
                float dot = fabsf(v3_dot_f(vd, r2));
#if !DS15_VELSCALE_OFF
                k->vel_scale = FX(dot < 0.7f ? 0.7f : dot);
#endif
            }
        }
    } else {
        quat_from_up_to(ground_n, k->air_tilt_quat,
                        k->air_tilt_quat);
    }
    quat_blend(k->tilt_quat, k->air_tilt_quat, k->quat_blend);
    float row[3][3];
    heading_rows(k->yaw, row);
    for (int i = 0; i < 3; i++) {
        float o[3];
        quat_rotate(k->tilt_quat, row[i], o);
        for (int a = 0; a < 3; a++) k->rot_row[i][a] = FX(o[a]);
    }
    for (int a = 0; a < 3; a++) k->draw_pos[a] = k->pos[a];
}

/* Frente 41: orientacao visual = rot_row da fisica (tilt
 * suavizado pelo quat_blend rumo a normal do chao, ou air-tilt
 * apos 5 frames no ar -- ds_orientation). Sem custo novo de
 * fisica: so valida e copia. Validacao barata contra rot_row
 * zerado (antes do ds_state_init/1o tick) ou degenerado: cada
 * linha ~unitaria e up nao virado p/ baixo. Sem teto de tilt:
 * o original nao tem looping, mas tem rampa de boost quase
 * vertical (t15 Rainbow: normal y=0,12, tilt ~83 graus medido
 * no host) e o kart deita junto; clampar aqui faria flicker
 * p/ reto no meio da rampa. Fora disso, reto pelo yaw. */
int race_kart_visual_rows(const RaceKart *k, float row[3][3])
{
    if (k && k->ds_init) {
        int ok = 1;
        for (int i = 0; i < 3 && ok; i++) {
            float l2 = 0.0f;
            for (int a = 0; a < 3; a++) {
                row[i][a] = FXF(k->rot_row[i][a]);
                l2 += row[i][a] * row[i][a];
            }
            if (l2 < 0.64f || l2 > 1.44f) ok = 0;
        }
        /* colisao-fix: sem rejeitar up.y<=-0,20 -- no loop da
         * Rainbow (t15) o kart fica de cabeca p/ baixo legitimo
         * (up.y=-1) e a rejeicao achatava o modelo no topo.
         * Linhas unitarias ja validadas acima. */
        if (ok) return 1;
    }
    heading_rows(k ? k->yaw : 0, row);
    return 0;
}

int race_rows_from_yaw_normal(float yaw, const float normal[3],
                              float row[3][3])
{
    float nl = normal ? v3_len_f(normal) : 0.0f;
    float up[3];
    float fwd[3] = { -sinf(yaw), 0.0f, -cosf(yaw) };
    float d, fl;
    if (nl < 0.001f) { heading_rows(FX(yaw), row); return 0; }
    up[0] = normal[0] / nl; up[1] = normal[1] / nl;
    up[2] = normal[2] / nl;
    /* up p/ baixo/lateral (underside, boca vertical do canhao):
     * nao e chao dirigivel, nao tomba o modelo. O banking real
     * mais forte das pistas fica ~65 graus (up.y ~0,42). */
    if (up[1] < 0.20f) { heading_rows(FX(yaw), row); return 0; }
    d = v3_dot_f(fwd, up);
    fwd[0] -= up[0] * d; fwd[1] -= up[1] * d; fwd[2] -= up[2] * d;
    fl = v3_len_f(fwd);
    if (fl < 0.25f) { heading_rows(FX(yaw), row); return 0; }
    fwd[0] /= fl; fwd[1] /= fl; fwd[2] /= fl;
    v3_cross_f(up, fwd, row[0]);   /* side = up x front */
    row[1][0] = up[0]; row[1][1] = up[1]; row[1][2] = up[2];
    row[2][0] = fwd[0]; row[2][1] = fwd[1]; row[2][2] = fwd[2];
    return 1;
}

/* CollideSphereWithCourse (queryFlags=1 do kart): esfera no centro
 * de colisao, penetracao por plano/borda, push agregado max+min
 * por eixo separado chao (first) x parede (second), kind16 extra,
 * lowestOffset, pointMotion XZ da parede, lista de hits p/
 * PickCollisionHitValue (maior bit dentro da mascara). */
typedef struct {
    u32 bits;
    float push[3];
    float normal[3];        /* deepest ground (firstNormal) */
    float second_normal[3]; /* deepest wall */
    float lowest[3];        /* lowestOffset (model) */
    float point_motion[3];
    u16 hit_value[16];
    u32 hit_bits[16];
    int hit_count;
    int any;
} SphereHit;

static __attribute__((unused)) int sphere_pick(const SphereHit *h, u32 mask)
{
    int best = -1; u32 best_bits = 0;
    for (int i = 0; i < h->hit_count; i++) {
        u32 m = mask & h->hit_bits[i];
        if (m && (best < 0 || m > best_bits)) {
            best = i; best_bits = m;
        }
    }
    return best < 0 ? 0 : h->hit_value[best];
}

static __attribute__((unused)) void collide_sphere_course(const RaceData *rd, RaceKart *k,
                                  fx32 radius, SphereHit *h)
{
    memset(h, 0, sizeof(*h));
    h->normal[1] = 1.0f; h->second_normal[1] = 1.0f;
    h->lowest[1] = FXF(radius) * 2.0f;
    float R = FXF(radius);
    float up[3] = { FXF(k->rot_row[1][0]), FXF(k->rot_row[1][1]),
                    FXF(k->rot_row[1][2]) };
    float coff = R + 0.015625f; /* radius + 0x400 world */
    float c[3], pc[3];
    for (int a = 0; a < 3; a++) {
        pc[a] = FXF(k->draw_pos[a]) + up[a] * coff;
        c[a] = pc[a] + FXF(k->pos[a] - k->prev_pos[a]);
    }
    float first_max[3] = {0, 0, 0}, first_min[3] = {0, 0, 0};
    float second_max[3] = {0, 0, 0}, second_min[3] = {0, 0, 0};
    float extra_max[3] = {0, 0, 0}, extra_min[3] = {0, 0, 0};
    float max_xz[3] = {0, 0, 0}, min_xz[3] = {0, 0, 0};
    float deepest_g = -1.0f, deepest_w = -1.0f;
    int cand_n;
    const int *cand = grid_candidates(rd, 2, FX(c[0]), FX(c[2]),
                                      &cand_n);
    for (int ci = 0; ci < cand_n; ci++) {
        const RaceTri *t = &rd->tris[cand ? cand[ci] : ci];
        #if !DS11_KEEP_BIT4
        if (t->attr & 0x10) continue; /* queryFlags 1 */
#endif
        if (c[0] < FXF(t->minx) - R || c[0] > FXF(t->maxx) + R ||
            c[2] < FXF(t->minz) - R || c[2] > FXF(t->maxz) + R)
            continue;
        float n[3] = { t->normal[0] / 4096.0f, t->normal[1] / 4096.0f,
                       t->normal[2] / 4096.0f };
        float rel[3] = { c[0] - FXF(t->v[0]), c[1] - FXF(t->v[1]),
                         c[2] - FXF(t->v[2]) };
        float d = v3_dot_f(rel, n); /* planeDistance (model) */
        float pen0 = R - d;
        if (pen0 < 0.0f || pen0 > 1.875f) continue; /* 0x1e000 world */
        /* ponto mais proximo: distancia no plano ao prisma
         * (centro atras do plano so conta se a projecao esta
         * dentro/perto do triangulo, como as edge distances DS) */
        float q[3];
        tri_closest_point(t, c[0], c[1], c[2], q);
        float dq[3] = { c[0] - q[0], c[1] - q[1], c[2] - q[2] };
        float dist2 = v3_dot_f(dq, dq);
        float in_plane2 = dist2 - d * d;
        if (in_plane2 < 0.0f) in_plane2 = 0.0f;
        if (in_plane2 >= R * R) continue;
        float pen = sqrtf(R * R - in_plane2) - d;
        if (pen < 0.0f || pen > 1.875f) continue;
        int kind = (t->attr >> 8) & 0x1f;
        u32 tri_bits = (kind < 32) ? (1u << kind) : 0;
        tri_bits |= 1u << (((t->attr & 0xc) >> 2) + 0x1a);
        tri_bits |= (u32)(t->attr & 2) << 0x17;
        float offset[3] = { pen * n[0], pen * n[1], pen * n[2] };
        /* centro anterior atras do plano / afastando >0x333 mundo:
         * sem hit, mas parede registra offset XZ p/ pointMotion */
        float prev_rel[3] = { pc[0] - FXF(t->v[0]),
                              pc[1] - FXF(t->v[1]),
                              pc[2] - FXF(t->v[2]) };
        float prev_d = v3_dot_f(prev_rel, n);
        float move[3] = { c[0] - pc[0], c[1] - pc[1], c[2] - pc[2] };
        if (prev_d < 0.0f || v3_dot_f(move, n) > 0.0125f) {
            if (tri_bits & 0x214300u) {
                if (offset[0] > max_xz[0]) max_xz[0] = offset[0];
                else if (offset[0] < min_xz[0]) min_xz[0] = offset[0];
                if (offset[2] > max_xz[2]) max_xz[2] = offset[2];
                else if (offset[2] < min_xz[2]) min_xz[2] = offset[2];
            }
            continue;
        }
        float low[3] = { q[0] - c[0], q[1] - c[1], q[2] - c[2] };
        if (low[1] < h->lowest[1]) {
            h->lowest[0] = low[0]; h->lowest[1] = low[1];
            h->lowest[2] = low[2];
        }
        if (tri_bits & 0x1e34efu) {
            for (int a = 0; a < 3; a++) {
                if (offset[a] > first_max[a]) first_max[a] = offset[a];
                else if (offset[a] < first_min[a])
                    first_min[a] = offset[a];
            }
            if (pen >= deepest_g) {
                deepest_g = pen;
                h->normal[0] = n[0]; h->normal[1] = n[1];
                h->normal[2] = n[2];
            }
        } else if (tri_bits & 0x214300u) {
            if (tri_bits & 0x10000u) {
                for (int a = 0; a < 3; a++) {
                    if (offset[a] > extra_max[a]) extra_max[a] = offset[a];
                    else if (offset[a] < extra_min[a])
                        extra_min[a] = offset[a];
                }
            } else {
                for (int a = 0; a < 3; a++) {
                    if (offset[a] > second_max[a])
                        second_max[a] = offset[a];
                    else if (offset[a] < second_min[a])
                        second_min[a] = offset[a];
                }
            }
            if (pen >= deepest_w) {
                deepest_w = pen;
                h->second_normal[0] = n[0]; h->second_normal[1] = n[1];
                h->second_normal[2] = n[2];
            }
            if (offset[0] > max_xz[0]) max_xz[0] = offset[0];
            else if (offset[0] < min_xz[0]) min_xz[0] = offset[0];
            if (offset[2] > max_xz[2]) max_xz[2] = offset[2];
            else if (offset[2] < min_xz[2]) min_xz[2] = offset[2];
        }
        h->bits |= tri_bits;
        h->any = 1;
        if (h->hit_count == 16) h->hit_count--;
        h->hit_bits[h->hit_count] = tri_bits;
        h->hit_value[h->hit_count] = t->attr;
        h->hit_count++;
    }
    if (!h->any) return;
    float off[3];
    off[1] = (first_max[1] > second_max[1] ? first_max[1]
                                           : second_max[1]) +
             (first_min[1] < second_min[1] ? first_min[1]
                                           : second_min[1]);
    if (h->bits & 0x10000u) {
        int merge_extra = 1;
        if ((h->bits & 0x1e34efu) && !(h->bits & 0x400u) &&
            !(h->bits & 0x800u)) {
            if (h->lowest[1] * h->lowest[1] <
                h->lowest[0] * h->lowest[0] +
                h->lowest[2] * h->lowest[2]) {
                off[1] = 0.0f;
                h->bits &= 0xffe1cb10u;
                h->normal[0] = h->normal[1] = h->normal[2] = 0.0f;
            } else {
                h->bits &= ~0x10000u;
                merge_extra = 0;
            }
        } else {
            h->bits &= ~0x10000u;
        }
        if (merge_extra) {
            if (extra_max[1] > off[1]) off[1] = extra_max[1];
            if (extra_max[0] > second_max[0]) second_max[0] = extra_max[0];
            if (extra_min[0] < second_min[0]) second_min[0] = extra_min[0];
            if (extra_max[2] > second_max[2]) second_max[2] = extra_max[2];
            if (extra_min[2] < second_min[2]) second_min[2] = extra_min[2];
        }
    }
    off[0] = (first_max[0] > second_max[0] ? first_max[0]
                                           : second_max[0]) +
             (first_min[0] < second_min[0] ? first_min[0]
                                           : second_min[0]);
    off[2] = (first_max[2] > second_max[2] ? first_max[2]
                                           : second_max[2]) +
             (first_min[2] < second_min[2] ? first_min[2]
                                           : second_min[2]);
    h->push[0] = off[0]; h->push[1] = off[1]; h->push[2] = off[2];
    /* pointMotion XZ of the wall (tangencial to the forward) */
    if (h->bits & 0x214300u) {
        float mx = max_xz[0] + min_xz[0];
        float mz = max_xz[2] + min_xz[2];
        float cross = mx * h->second_normal[2] -
                      mz * h->second_normal[0];
        if (cross < -0.0001f || cross > 0.0001f) {
            float fw[3] = { FXF(k->turned_fwd[0]), 0,
                            FXF(k->turned_fwd[2]) };
            float pmx = mx - (mx * fw[0]) * fw[0];
            float pmz = mz - (mz * fw[2]) * fw[2];
            float first_xz[2] = { first_max[0] + first_min[0],
                                  first_max[2] + first_min[2] };
            if (pmx * first_xz[0] + pmz * first_xz[1] >= 0.0f) {
                float l = sqrtf(pmx * pmx + pmz * pmz);
                if (l > 0.0001f) {
                    float sc = (R / 32.0f) / l; /* radius>>5 world */
                    h->point_motion[0] += pmx * sc;
                    h->point_motion[2] += pmz * sc;
                }
            }
        }
    }
}

/* ---- Fase 13: CollideSphereWithCourse inteiro (prisma KCL) ----
 * Porte fiel de ITCM/sphere_collision.c (queryFlags=1 do kart)
 * em fx12 mundo: distancias de plano/borda, penetracao por
 * sqrt(r^2-d^2)-planeDistance nas bordas/cantos, push agregado
 * max+min separado chao/parede/kind16, lowestOffset, pointMotion
 * e lista de hits p/ PickCollisionHitValue. Diferencas p/ o DS:
 * vertices/normais de borda reconstruídos do asset quantizado
 * (modelo<<4), candidatos pela grade XZ 3x3 (DS: octree KCL),
 * sem MapObj (collision slots). Saida no mesmo SphereHit float
 * modelo da esfera aproximada. */
static s32 dot12(const s32 a[3], const s32 b[3])
{
    return (s32)(((s64)a[0] * b[0] + (s64)a[1] * b[1] +
                  (s64)a[2] * b[2]) >> 12);
}
static s64 isqrt64(s64 x)
{
    s64 r = (s64)sqrt((double)x);
    while ((r + 1) * (r + 1) <= x) r++;
    while (r * r > x) r--;
    return r;
}
static __attribute__((unused)) void collide_prism_course(
    const RaceData *rd, RaceKart *k, s32 radius_x, SphereHit *h)
{
    memset(h, 0, sizeof(*h));
    h->normal[1] = 1.0f; h->second_normal[1] = 1.0f;
    h->lowest[1] = radius_x / 32768.0f; /* radius*2 model */
    s32 center[3], prev_center[3];
    {
        s32 base[3], prev_base[3];
        if (DS13_SUBPIXEL && k->pos_x_sync) {
            for (int a = 0; a < 3; a++) {
                base[a] = k->pos_x[a];
                prev_base[a] = k->prev_pos_x[a];
            }
        } else {
            for (int a = 0; a < 3; a++) {
                base[a] = (k->pos[a] * (1 << 4));
                prev_base[a] = (k->prev_pos[a] * (1 << 4));
            }
        }
        /* ComputeKartCollisionCenter: drawPos(=prev) + moveDelta
         * + row1*(radius+0x400); prevCenter sem o moveDelta */
        for (int a = 0; a < 3; a++) {
            s32 off = mul12(radius_x + 0x400, k->rot_row[1][a]);
            prev_center[a] = prev_base[a] + off;
            center[a] = base[a] + off;
        }
    }
    s32 first_max[3] = {0, 0, 0}, first_min[3] = {0, 0, 0};
    s32 second_max[3] = {0, 0, 0}, second_min[3] = {0, 0, 0};
    s32 extra_max[3] = {0, 0, 0}, extra_min[3] = {0, 0, 0};
    s32 max_xz[3] = {0, 0, 0}, min_xz[3] = {0, 0, 0};
    s32 deepest_g = -1, deepest_w = -1;
    s32 lowest[3] = {0, radius_x * 2, 0};
    u32 hit_bits_all = 0;
    int cand_n;
    const int *cand = grid_candidates(rd, 2, center[0] >> 4,
                                      center[2] >> 4, &cand_n);
    for (int ci = 0; ci < cand_n; ci++) {
        const RaceTri *t = &rd->tris[cand ? cand[ci] : ci];
        if (t->attr & 0x10) continue; /* queryFlags 1 */
        s32 tp[3], rel[3], en[3][3], pn[3];
        s32 third_off = t->third_offset;
        /* Fase 14: prisma cru do FX14 (pos/normais/third_offset
         * originais do KCL; mapeamento a/b/c conferido contra a
         * reconstrucao: erro <0,001 e third_offset == length). */
        const RaceKclPrismX *rp = (DS14_PRISMRAW &&
            t->prism_idx >= 0 && rd->kcl_prism_x)
            ? &rd->kcl_prism_x[t->prism_idx] : NULL;
        for (int a = 0; a < 3; a++) {
            tp[a] = rp ? rd->kcl_pos_x[rp->pos_idx].pos[a]
                       : (t->v[a] * (1 << 4));
            rel[a] = center[a] - tp[a];
            pn[a] = rp ? rd->kcl_nrm_x[rp->dir_idx].n[a]
                       : t->normal[a];
            for (int e = 0; e < 3; e++)
                en[e][a] = rp
                    ? rd->kcl_nrm_x[e == 0 ? rp->edge_a :
                                    e == 1 ? rp->edge_b
                                           : rp->edge_c].n[a]
                    : t->edge_normal[e][a];
        }
        if (rp) third_off = (s32)rp->length;
        s32 dot = dot12(rel, en[2]);
        if (dot < -radius_x) continue;
        s32 third_dist = dot - third_off;
        if (third_dist >= radius_x) continue;
        s32 first_dist = dot12(rel, en[0]);
        if (first_dist >= radius_x) continue;
        s32 second_dist = dot12(rel, en[1]);
        if (second_dist >= radius_x) continue;
        s32 plane_dist = dot12(rel, pn);
        s32 pen = radius_x - plane_dist;
        if (pen < 0 || pen > 0x1e000) continue;
        s32 offset[3];
        for (int a = 0; a < 3; a++)
            offset[a] = -mul12(plane_dist, pn[a]);
        int value = 1;
        s64 remaining_sq = 0;
        /* larger distance of edge decide o case (la/lb/lc) */
        int which = 0; /* 0 first, 1 second, 2 third */
        if (first_dist > second_dist) {
            if (first_dist <= third_dist) which = 2;
        } else {
            which = second_dist > third_dist ? 1 : 2;
        }
        s32 edge_dist[3] = { first_dist, second_dist, third_dist };
        if (edge_dist[which] > 0) {
            if (plane_dist < 0) {
                s32 prev_rel[3];
                for (int a = 0; a < 3; a++)
                    prev_rel[a] = prev_center[a] - tp[a];
                if (dot12(prev_rel, pn) < 0) continue;
                s32 lim = which == 2 ? third_off : 0;
                if (dot12(prev_rel, en[which]) > lim) continue;
            }
            int o1 = (which + 1) % 3, o2 = (which + 2) % 3;
            /* order do DS: compara as other two edges */
            int hi = edge_dist[o1] > edge_dist[o2] ? o1 : o2;
            int lo = hi == o1 ? o2 : o1;
            s32 ndot = dot12(en[which], en[hi]);
            if (mul12(ndot, edge_dist[which]) > edge_dist[hi]) {
                /* case edge (ld/le/lf) */
                remaining_sq = (s64)radius_x * radius_x -
                    (s64)edge_dist[which] * edge_dist[which];
                if (en[which][1] > 0x424 || en[which][1] < -0x424)
                    value = 0;
                for (int a = 0; a < 3; a++)
                    offset[a] += mul12(-edge_dist[which], en[which][a]);
            } else {
                /* caso canto (lg/lh/li): ComputeVec3FromDotProducts
                 * (dot, dist_sv, dist_fv, en_fv, en_sv); fv/sv na
                 * ordem ciclica (1,2),(2,3),(3,1) do DS */
                (void)lo;
                int fv = hi == (which + 1) % 3 ? which : hi;
                int sv = fv == which ? hi : which;
                s32 normals_dot = dot12(en[fv], en[sv]);
                s32 first_w = fx_div12(
                    mul12(normals_dot, edge_dist[sv]) -
                        edge_dist[fv],
                    mul12(normals_dot, normals_dot) - 0x1000);
                s32 second_w = edge_dist[sv] -
                               mul12(first_w, normals_dot);
                s32 vec[3];
                for (int a = 0; a < 3; a++)
                    vec[a] = mul12(first_w, en[fv][a]) +
                             mul12(second_w, en[sv][a]);
                remaining_sq = (s64)radius_x * radius_x -
                    ((s64)vec[0] * vec[0] + (s64)vec[1] * vec[1] +
                     (s64)vec[2] * vec[2]);
                if (remaining_sq <= 0) continue;
                for (int a = 0; a < 3; a++) offset[a] -= vec[a];
                value = 0;
            }
            pen = (s32)isqrt64(remaining_sq) - plane_dist;
            if (pen < 0) continue;
        } else {
            /* lm: projecao inside do prisma */
            if (plane_dist < 0) {
                s32 prev_rel[3];
                for (int a = 0; a < 3; a++)
                    prev_rel[a] = prev_center[a] - tp[a];
                if (dot12(prev_rel, pn) < 0) {
                    if (dot12(prev_rel, en[0]) > 0) continue;
                    if (dot12(prev_rel, en[1]) > 0) continue;
                    if (dot12(prev_rel, en[2]) > third_off)
                        continue;
                }
            }
            value = 0;
        }
        int kind = (t->attr >> 8) & 0x1f;
        u32 tri_bits = (kind < 32) ? (1u << kind) : 0;
        tri_bits |= 1u << (((t->attr & 0xc) >> 2) + 0x1a);
        tri_bits |= (u32)(t->attr & 2) << 0x17;
        /* prev atras do plano / afastando: sem hit (queryFlags
         * 0x3b), mas parede com value registra maxXZ p/ pointMotion */
        {
            s32 prev_rel[3], move[3];
            for (int a = 0; a < 3; a++) {
                prev_rel[a] = prev_center[a] - tp[a];
                move[a] = center[a] - prev_center[a];
            }
            int reject = 0;
            if (dot12(prev_rel, pn) < 0) reject = 1;
            else if (dot12(move, pn) > 0x333) reject = 1;
            if (reject) {
                if (value && (tri_bits & 0x214300u)) {
                    s32 rx = (s32)(((s64)pen * pn[0]) >> 2);
                    s32 rz = (s32)(((s64)pen * pn[2]) >> 2);
                    if (rx > max_xz[0]) max_xz[0] = rx;
                    else if (rx < min_xz[0]) min_xz[0] = rx;
                    if (rz > max_xz[2]) max_xz[2] = rz;
                    else if (rz < min_xz[2]) min_xz[2] = rz;
                }
                continue;
            }
        }
        if (offset[1] < lowest[1]) {
            lowest[0] = offset[0]; lowest[1] = offset[1];
            lowest[2] = offset[2];
        }
        s32 off[3];
        for (int a = 0; a < 3; a++)
            off[a] = (s32)(((s64)pen * pn[a]) >> 2);
        if (tri_bits & 0x1e34efu) {
            for (int a = 0; a < 3; a++) {
                if (off[a] > first_max[a]) first_max[a] = off[a];
                else if (off[a] < first_min[a]) first_min[a] = off[a];
            }
            if (pen >= deepest_g) {
                deepest_g = pen;
                for (int a = 0; a < 3; a++)
                    h->normal[a] = pn[a] / 4096.0f;
            }
        } else if (tri_bits & 0x214300u) {
            if (tri_bits & 0x10000u) {
                for (int a = 0; a < 3; a++) {
                    if (off[a] > extra_max[a]) extra_max[a] = off[a];
                    else if (off[a] < extra_min[a])
                        extra_min[a] = off[a];
                }
            } else {
                for (int a = 0; a < 3; a++) {
                    if (off[a] > second_max[a]) second_max[a] = off[a];
                    else if (off[a] < second_min[a])
                        second_min[a] = off[a];
                }
            }
            if (pen >= deepest_w) {
                deepest_w = pen;
                for (int a = 0; a < 3; a++)
                    h->second_normal[a] = pn[a] / 4096.0f;
            }
            if (off[0] > max_xz[0]) max_xz[0] = off[0];
            else if (off[0] < min_xz[0]) min_xz[0] = off[0];
            if (off[2] > max_xz[2]) max_xz[2] = off[2];
            else if (off[2] < min_xz[2]) min_xz[2] = off[2];
        }
        hit_bits_all |= tri_bits;
        h->any = 1;
        if (h->hit_count == 16) h->hit_count--;
        h->hit_bits[h->hit_count] = tri_bits;
        h->hit_value[h->hit_count] = t->attr;
        h->hit_count++;
    }
    if (!h->any) return;
    h->bits = hit_bits_all;
    for (int a = 0; a < 3; a++) h->lowest[a] = lowest[a] / 65536.0f;
    s32 off[3];
    off[1] = (first_max[1] > second_max[1] ? first_max[1]
                                           : second_max[1]) +
             (first_min[1] < second_min[1] ? first_min[1]
                                           : second_min[1]);
    if (hit_bits_all & 0x10000u) {
        int merge_extra = 1;
        if ((hit_bits_all & 0x1e34efu) && !(hit_bits_all & 0x400u) &&
            !(hit_bits_all & 0x800u)) {
            s32 lx = lowest[0] >> 4, ly = lowest[1] >> 4,
                lz = lowest[2] >> 4;
            if ((s64)ly * ly < (s64)lx * lx + (s64)lz * lz) {
                off[1] = 0;
                h->bits &= 0xffe1cb10u;
                h->normal[0] = h->normal[1] = h->normal[2] = 0.0f;
            } else {
                h->bits &= ~0x10000u;
                merge_extra = 0;
            }
        } else {
            h->bits &= ~0x10000u;
        }
        if (merge_extra) {
            if (extra_max[1] > off[1]) off[1] = extra_max[1];
            if (extra_max[0] > second_max[0])
                second_max[0] = extra_max[0];
            if (extra_min[0] < second_min[0])
                second_min[0] = extra_min[0];
            if (extra_max[2] > second_max[2])
                second_max[2] = extra_max[2];
            if (extra_min[2] < second_min[2])
                second_min[2] = extra_min[2];
        }
    }
    off[0] = (first_max[0] > second_max[0] ? first_max[0]
                                           : second_max[0]) +
             (first_min[0] < second_min[0] ? first_min[0]
                                           : second_min[0]);
    off[2] = (first_max[2] > second_max[2] ? first_max[2]
                                           : second_max[2]) +
             (first_min[2] < second_min[2] ? first_min[2]
                                           : second_min[2]);
    for (int a = 0; a < 3; a++)
        h->push[a] = (off[a] >> 10) / 65536.0f;
    /* pointMotion (forward = mTurnedForward fx12) */
    if (hit_bits_all & 0x214300u) {
        s32 mx = max_xz[0] + min_xz[0];
        s32 mz = max_xz[2] + min_xz[2];
        s32 snx = FX(h->second_normal[0]);
        s32 snz = FX(h->second_normal[2]);
        s64 cross = (s64)mx * snz - (s64)mz * snx;
        if (cross < -16 || cross > 16) {
            s32 fx_ = k->turned_fwd[0], fz_ = k->turned_fwd[2];
            s32 pmx = mx - mul12(mul12(mx, fx_), fx_);
            s32 pmz = mz - mul12(mul12(mz, fz_), fz_);
            s32 relx = first_max[0] + first_min[0];
            s32 relz = first_max[2] + first_min[2];
            if ((s64)pmx * relx + (s64)pmz * relz >= 0) {
                s64 len_sq = (s64)pmx * pmx + (s64)pmz * pmz;
                if (len_sq >= 16) {
                    s64 len = isqrt64(len_sq);
                    /* Vec3Normalize: unitario fx12 */
                    pmx = (s32)(((s64)pmx * (1 << 12)) / len);
                    pmz = (s32)(((s64)pmz * (1 << 12)) / len);
                }
                h->point_motion[0] =
                    mul12(pmx, radius_x >> 5) / 65536.0f;
                h->point_motion[2] =
                    mul12(pmz, radius_x >> 5) / 65536.0f;
            }
        }
    }
}

static fx32 angle_wrap(fx32 a)
{
    while (a > 12868) a -= 25736;
    while (a < -12868) a += 25736;
    return a;
}


/* ---- Fisica 1:1 (fase 3) ------------------------------------------
 * Constantes da decompilacao mkds-main + kartphysicalparam.bin da ROM
 * (linha escolhida em Race.param_row; padrao 0). Conversao mundo->
 * modelo: velocidades/aceleracoes fx32 >> 4; fatores 0x1000=1.0
 * intactos; angulos u16/volta -> rad. Fontes:
 *  - curva de aceleracao 2 trechos, freio -0x19a, A+B x0xfae, coast
 *    mForwardSpeedFactor, re 0x3000: ITCM/kart_motion.c
 *  - limite x1,300 no boost, piso do painel 0x8800, queda do limite
 *    x0xf37, corte absoluto 0xd000: ITCM/kart_speed.c
 *  - cilindrada 50/100/150cc = x0xb33/x0xd9a/x1,0 no limite:
 *    Main/Kart/kart_reset.c
 *  - giro: mTurnRate -0x96*razao, ease x0x666, penalidade de curva:
 *    ITCM/kart_motion.c (turning)
 *  - drift: pulinho vy 0x21a2, entra ao pousar >0,55x base, mantem
 *    >=0,5x base, carga por toques alternados fora/dentro com
 *    intervalo minimo de 10 frames, mini-turbo = mMiniTurboFrames:
 *    Main/Kart/kart_drift.c + kart_participant_record.c
 *  - offroad: grupo de superficie -> mSurfaceSpeedLimitFactors +
 *    ease mSurfaceTurnedForwardEaseFactors: ITCM/kart_ground_contact.c
 *  - gravidade -0x2b9, queda max. -0x6000: ITCM/kart_gravity.c
 * Aproximacoes restantes: penalidade de curva como reducao de limite
 * (ate 12%), taxas de drift derivadas de mDriftTurnRate, IA propria. */
static const KartParams default_params = {
    FX(0.50f), FX(0.4688f), 15, 6, FX(0.70f),
    17, 6, FX(0.75f), FX(0.984f),
    FX(0.0316f), FX(0.0211f), FX(0.0230f),
    0, 45, 0,
    { FX(0.855f), FX(0.855f), FX(0.24f), FX(0.18f), FX(0.12f), FX(0.05f),
      FX(0.855f), FX(0.855f), FX(0.855f), FX(0.855f), FX(0.855f), FX(0.855f) },
    { FX_ONE, FX(0.10f), FX(0.70f), FX(0.50f), FX(0.30f), FX_ONE,
      FX(0.90f), FX(0.10f), FX_ONE, FX_ONE, FX_ONE, FX_ONE }
};

/* kind: 0 bot (IA/rubber-band), 1 jogador, 2 staff ghost. O ghost
 * e' um humano gravado: fisica de jogador (pulinho, carga de
 * mini-turbo por bordas, sem rubber-band), mas sem poluir os
 * contadores de score do jogador. Antes ele entrava como bot:
 * limite rubber-banded contra o jogador, drift sem pulinho e
 * carga de mini-turbo impossivel (steer_pressed nunca setado). */
#define KART_BOT 0
#define KART_PLAYER 1
#define KART_GHOST 2
/* Avanco de checkpoint (ver comentario no corpo); separado p/
 * tambem rodar durante o voo do canhao (fase 10D). */
/* Fase 19F anti-atalho: avanca SO cruzando de verdade neste
 * frame -- (a) o segmento prev_pos->pos cruza o segmento do
 * CPOI (com margem de 1 unid. nas pontas, raio do kart), ou
 * (b) cruza o PLANO do CPOI (along muda de sinal) dentro da
 * faixa lateral do segmento (+1) E dentro da faixa entre as
 * linhas prev->atual (IsPointBetweenCheckpointLines da
 * decompilacao). Antes bastava ESTAR alem do plano a <45 unid.
 * com lateral seg/2+10: em curva U a outra perna (a <50 unid.
 * do centro) avancava o checkpoint sem passar por ele, e
 * teleporte/respawn alem do plano contava volta fantasma.
 * Ate 3 avancos/frame (canhao/velocidade alta cruzando varios
 * segmentos no mesmo frame: prev_pos continua sendo o inicio
 * do frame, entao cada cruzamento e real). */
static int cp_between_lines(float x, float z,
                            const RaceCheckpoint *from,
                            const RaceCheckpoint *to)
{
    float fax = FXF(from->x1), faz = FXF(from->z1);
    float tax = FXF(to->x1), taz = FXF(to->z1);
    float fbx = FXF(from->x2), fbz = FXF(from->z2);
    float tbx = FXF(to->x2), tbz = FXF(to->z2);
    float c1 = (faz - taz) * (x - tax) - (fax - tax) * (z - taz);
    float c2 = (tbz - fbz) * (x - tbx) - (tbx - fbx) * (z - tbz);
    /* sinais conforme IsPointBetweenCheckpointLines: fora se
     * c1<0 ou c2<0 (orientacao A/B consistente no asset) */
    return c1 >= 0.0f && c2 >= 0.0f;
}
/* Integracao fase 19: o staff ghost e' replay de inputs
 * gravados; as correcoes fieis E/F (checkpoint anti-atalho,
 * kind10/11 respawn imediato, respawn no slot JGPT) pioram o
 * replay porque a trajetoria divergente toca agua/fora e
 * cruza checkpoint ja' alem do plano -- medido: cp 1886->1738,
 * resp 38->220; ablacoe: kind10/11 off resp 220->48, checkpoint
 * antigo cp +107 na mesma trajetoria, respawn antigo cp +45.
 * O caminho do ghost (ghost_replay=1) usa o comportamento da
 * fase 18, que reproduz o gravado; jogador/bots mantem E/F. */
static void checkpoint_advance(Race *race, RaceKart *k,
                               fx32 prev_x, fx32 prev_z,
                               int ghost_replay)
{
    const RaceData *rd = race->data;
    if (rd->cpoi_count <= 0) return;
    for (int adv = 0; adv < 3; adv++) {
        const RaceCheckpoint *c = &rd->cpoi[k->checkpoint];
        int prev_i = (k->checkpoint + rd->cpoi_count - 1) %
                     rd->cpoi_count;
        /* fase 19F: antes do cp0 o anterior e' o fim da rota
         * principal (fwd_link==0), nao o fim do ramo (t14:
         * direcao invertida travava o cp0 p/ sempre) */
        if (!ghost_replay && k->checkpoint == 0 && rd->cpoi_x)
            for (int i = 1; i < rd->cpoi_count; i++)
                if (rd->cpoi_x[i].fwd_link == 0) { prev_i = i; break; }
        const RaceCheckpoint *pv = &rd->cpoi[prev_i];
        float cx = FXF(c->x1 + c->x2) * 0.5f;
        float cz = FXF(c->z1 + c->z2) * 0.5f;
        float px2 = FXF(pv->x1 + pv->x2) * 0.5f;
        float pz2 = FXF(pv->z1 + pv->z2) * 0.5f;
        float dirx = cx - px2, dirz = cz - pz2;
        /* fase 19E: direcao real do CPOI (GHO1) quando existe --
         * o centro anterior pode ser fim de ramo do outro lado
         * da pista (t14 cp0: dir pelo centro apontava p/ tras e
         * a volta nunca abria com a checagem de direcao) */
        if (!ghost_replay && rd->cpoi_x &&
            (rd->cpoi_x[k->checkpoint].dir_x != 0 ||
             rd->cpoi_x[k->checkpoint].dir_z != 0)) {
            dirx = rd->cpoi_x[k->checkpoint].dir_x / 4096.0f;
            dirz = rd->cpoi_x[k->checkpoint].dir_z / 4096.0f;
        }
        float dirlen = sqrtf(dirx * dirx + dirz * dirz);
        if (dirlen < 0.001f) break;
        dirx /= dirlen; dirz /= dirlen;
        float kx = FXF(k->pos[0]), kz = FXF(k->pos[2]);
        float ox = FXF(prev_x), oz = FXF(prev_z);
        float along = (kx - cx) * dirx + (kz - cz) * dirz;
        float along_prev = (ox - cx) * dirx + (oz - cz) * dirz;
        float lateral = (kx - cx) * -dirz + (kz - cz) * dirx;
        if (lateral < 0.0f) lateral = -lateral;
        float seg_half = 0.5f * sqrtf(
            FXF(c->x2 - c->x1) * FXF(c->x2 - c->x1) +
            FXF(c->z2 - c->z1) * FXF(c->z2 - c->z1));
        /* (a) cruzamento do segment in this frame */
        int crossed = 0;
        {
            float d1x = kx - ox, d1z = kz - oz;
            float d2x = FXF(c->x2 - c->x1), d2z = FXF(c->z2 - c->z1);
            float den = d1x * d2z - d1z * d2x;
            if (den != 0.0f) {
                float tt = (FXF(c->x1) - ox) * d2z;
                tt = (tt - (FXF(c->z1) - oz) * d2x) / den;
                float uu = ((FXF(c->x1) - ox) * d1z -
                            (FXF(c->z1) - oz) * d1x) / den;
                float margin = seg_half > 0.001f
                    ? 1.0f / (2.0f * seg_half) : 0.0f;
                /* fase 19E: cruzar o segmento de costas nao
                 * avanca (o original so entra no checkpoint
                 * andando p/ frente; o plano (b) ja exige) */
                crossed = ghost_replay
                    ? (adv == 0 && tt >= 0.0f && tt <= 1.0f &&
                       uu >= 0.0f && uu <= 1.0f)
                    : (tt >= 0.0f && tt <= 1.0f &&
                       uu >= -margin && uu <= 1.0f + margin &&
                       d1x * dirx + d1z * dirz > 0.0f);
            }
        }
        /* (b) cruzamento do plane inside of the range do segment */
        if (ghost_replay) {
            float relx = kx - cx, relz = kz - cz;
            if (!crossed &&
                !(along > 0.0f && along < 45.0f &&
                  lateral < seg_half + 10.0f &&
                  relx * relx + relz * relz < 50.0f * 50.0f))
                break;
        } else if (!crossed &&
            /* integracao 19: recuperacao -- respawn/teleporte
             * anti-trava pode pousar ja' alem do plano (t14:
             * bots caiam sob a ponte, teleportavam p/ EPOI alem
             * do cp33 e o cp travava p/ sempre, 37/38). Entrar
             * na AREA do checkpoint (alem do plano <45, lateral
             * dentro do segmento+1, entre as linhas) conta,
             * como a entrada de area do original; a outra perna
             * da curva U falha na lateral. */
            !(((along_prev < 0.0f && along >= 0.0f) ||
               (along > 0.0f && along < 45.0f &&
                -FXF(fx_sin(k->yaw)) * dirx -
                 FXF(fx_cos(k->yaw)) * dirz > 0.0f)) &&
              lateral < seg_half + 1.0f &&
              cp_between_lines(kx, kz, pv, c)))
            break;
        k->cp_total++;
        /* Fase 19 frente E: key checkpoints em ordem estrita
         * (EnterRaceProgressKartCheckpoint da decompilacao):
         * numerado so conta p/ a volta se for o proximo esperado
         * (inorder+1 >= numero); a volta so completa entrando no
         * cp0 com todos os numerados em ordem. Sem cpoi_x
         * (asset antigo) vale o comportamento anterior. */
        if (k->checkpoint == 0) {
            int numbered = 0;
            if (rd->cpoi_x)
                for (int i = 0; i < rd->cpoi_count; i++)
                    if (rd->cpoi_x[i].number >= numbered)
                        numbered = rd->cpoi_x[i].number + 1;
            if (ghost_replay || k->lap == 0 || numbered == 0 ||
                k->cp_inorder >= numbered - 1) {
                k->lap++;
                k->cp_number = -1; k->cp_inorder = -1;
                if (k->lap > race->laps && !k->finished &&
                    !race->race_over) {
                    k->finished = 1;
                    k->finish_frame = race->frame;
                    k->finish_cp_total = k->cp_total;
                    k->state = RACE_KART_FINISHED;
                }
            }
        } else if (rd->cpoi_x &&
                   rd->cpoi_x[k->checkpoint].number >= 0) {
            int num = rd->cpoi_x[k->checkpoint].number;
            k->cp_number = num;
            if (k->cp_inorder + 1 >= num) k->cp_inorder = num;
        }
        /* Fase 16: ramo alternativo apos a rota principal
         * (fwd_link==0 volta p/ cp0; cp_total nao volta). */
        if (rd->cpoi_x && k->checkpoint != 0 &&
            rd->cpoi_x[k->checkpoint].fwd_link == 0)
            k->checkpoint = 0;
        else
            k->checkpoint = (k->checkpoint + 1) % rd->cpoi_count;
    }
}


/* ---- D2: respawn fiel (StartKartRespawnWait/AdvanceKartRespawn-
 * Wait/ResetKartToRespawnPoint) ---- */
static void respawn_start(Race *race, RaceKart *k, int kind,
                          int variant)
{
    const RaceData *rd = race->data;
    if (k->respawn_fall) return;
    if (rd->cpoi_x && rd->cpoi_count > 0) {
        int cur = (k->checkpoint + rd->cpoi_count - 1) %
                  rd->cpoi_count;
        k->respawn_slot = rd->cpoi_x[cur].respawn_slot;
    } else {
        k->respawn_slot = -1;
    }
    k->respawn_wait = 0;
    k->respawn_fall = 1;
    k->boost_timer = 0; k->boost_is_item = 0;
    if (kind == 10) {
        k->respawn_slow_stop = 1;
    } else if (kind == 11) {
        /* velocityScale encolhe x0xe66/f until 0x666 (0x19a water) */
        k->respawn_vel_scale = k->vel_scale;
        if (variant <= 1) k->respawn_water = 1;
    } else {
        k->respawn_vel_scale = FX_ONE; /* y<0: without shrink */
    }
}
static void respawn_drop(Race *race, RaceKart *k)
{
    const RaceData *rd = race->data;
    int idx = -1;
    if (rd->ktpj_x)
        for (int i = 0; i < rd->ktpj_count; i++)
            if (rd->ktpj_x[i].slot == k->respawn_slot) idx = i;
    if (idx >= 0) {
        k->pos[0] = rd->ktpj[idx].pos[0];
        k->pos[1] = rd->ktpj[idx].pos[1] + FX(2.5f); /* +0x28000 */
        k->pos[2] = rd->ktpj[idx].pos[2];
        k->yaw = k->move_yaw = angle_wrap((fx32)(
            ((s64)(rd->ktpj[idx].radius + FX(180.0f)) * 25736) /
            1474560));
    } else {
        k->pos[0] = rd->spawn[0];
        k->pos[1] = rd->spawn[1] + FX(2.5f);
        k->pos[2] = rd->spawn[2];
        k->yaw = k->move_yaw = angle_wrap((fx32)(
            ((s64)(rd->spawn_yaw_deg + FX(180.0f)) * 25736) /
            1474560));
    }
    /* ResetKart + ResetKartAndSetPos */
    k->speed = 0; k->speed_x = 0;
    k->vel[0] = k->vel[1] = k->vel[2] = 0;
    k->vel_len = 0; k->vel_len_x = 0;
    k->speed_limit = 3328; k->speed_limit_x = 0xd000;
    k->drifting = 0; k->hopping = 0; k->drift_armed = 0;
    k->drift_charge = 0; k->hop_dir = 0;
    k->turn_angle = 0; k->turn_angle_x = 0;
    k->turn_rate_state = 0; k->turn_rate_x = 0;
    k->turn_goal = 0; k->turn_goal_x = 0;
    k->drift_angle_rate = 0; k->drift_rate_x = 0;
    k->heading_rate = 0; k->heading_rate_x = 0;
    k->turn_ratio = 0;
    k->boost_timer = 0; k->boost_is_item = 0; k->boost_floor = 0;
    k->surf_factor_state = FX_ONE; k->ease_factor = FX_ONE;
    k->ground_factor = FX_ONE; k->hit_factor = FX_ONE;
    k->surface_group = -1; k->surface_kind = 0;
    k->airborne = 1; k->air_frames = 0; k->air_tilt_angle = 0;
    k->ground_y = k->pos[1];
    k->pull_speed = 0; k->attractor_on = 0;
    k->jump_limit = 0;
    for (int a = 0; a < 3; a++) {
        k->push_vel[a] = 0; k->point_motion[a] = 0;
        k->hit_vel[a] = 0; k->hit_vel_prev[a] = 0;
        k->hit_vel_prev2[a] = 0;
    }
    k->ground_normal[0] = 0; k->ground_normal[1] = FX_ONE;
    k->ground_normal[2] = 0;
    k->eased_fwd[0] = -fx_sin(k->yaw); k->eased_fwd[1] = 0;
    k->eased_fwd[2] = -fx_cos(k->yaw);
    k->ds_init = 0;
    ds_state_init(k);
    k->respawn_landing = 1;
    k->sink_frames = 0;
    k->heading_x = wrap_units(rad_to_units(k->yaw));
    k->ds12_sync = 1;
}

/* Fase 19F respawn JGPT/KTPJ com piso solido: slot do
 * checkpoint atual (CPOIX.respawnSlot -> KTPJ mSlot), conferindo
 * chao solido sob o ponto (nao kind10/11, nao vazio): slot ruim
 * cai p/ outro KTPJ solido, depois spawn. Antes o caminho
 * padrao teleportava p/ o centro do checkpoint com busca de
 * chao ate spawn+40 (podia pousar na ponte acima) e airborne=0
 * mesmo sem chao. Inventario/timers de item NAO sao resetados;
 * boost/drift/spin sim (respawn_drop). Estado RESPAWNING ate
 * pousar. */
static int respawn_solid(const RaceData *rd, fx32 x, fx32 y, fx32 z)
{
    fx32 gy; int surf;
    if (!race_ground(rd, x, z, y + FX(1.0f), &gy, &surf))
        return 0;
    if (gy < y - FX(8.0f)) return 0;
    if (last_ground_kind == 10 || last_ground_kind == 11)
        return 0;
    return 1;
}
static void respawn_drop_solid(Race *race, RaceKart *k,
                               int ghost_replay)
{
    const RaceData *rd = race->data;
    if (ghost_replay) {
        /* phase 18: center do checkpoint previous, pousado */
        if (rd->cpoi_count <= 0) {
            k->pos[0] = rd->spawn[0]; k->pos[1] = rd->spawn[1];
            k->pos[2] = rd->spawn[2];
        } else {
            int cp = (k->checkpoint + rd->cpoi_count - 1) %
                     rd->cpoi_count;
            const RaceCheckpoint *c = &rd->cpoi[cp];
            k->pos[0] = (c->x1 + c->x2) / 2;
            k->pos[2] = (c->z1 + c->z2) / 2;
            fx32 y2; int s2;
            k->pos[1] = race_ground(rd, k->pos[0], k->pos[2],
                                    rd->spawn[1] + FX(40.0f),
                                    &y2, &s2) ? y2 : rd->spawn[1];
            const RaceCheckpoint *nn = &rd->cpoi[k->checkpoint];
            float dx = FXF((nn->x1 + nn->x2) / 2 - k->pos[0]);
            float dz = FXF((nn->z1 + nn->z2) / 2 - k->pos[2]);
            k->yaw = k->move_yaw = FX(atan2f(-dx, -dz));
        }
        k->speed = 0; k->vel[0] = k->vel[1] = k->vel[2] = 0;
        k->drifting = 0; k->hopping = 0; k->drift_armed = 0;
        k->ground_y = k->pos[1]; k->air_frames = 0;
        k->airborne = 0; k->was_contact = 0;
        k->ds_init = 0;
        ds_state_init(k);
        return;
    }
    int want_slot = -1, chosen = -1;
    if (rd->cpoi_x && rd->cpoi_count > 0) {
        int cur = (k->checkpoint + rd->cpoi_count - 1) %
                  rd->cpoi_count;
        want_slot = rd->cpoi_x[cur].respawn_slot;
    }
    if (rd->ktpj_x)
        for (int i = 0; i < rd->ktpj_count; i++)
            if (rd->ktpj_x[i].slot == want_slot &&
                respawn_solid(rd, rd->ktpj[i].pos[0],
                              rd->ktpj[i].pos[1],
                              rd->ktpj[i].pos[2]))
                chosen = i;
    if (chosen < 0) {
        /* Fase 20: slot do checkpoint ruim/ausente -> KTPJ solido
         * MAIS PERTO do centro do checkpoint atual (antes: o
         * primeiro da lista, podia teleportar p/ longe/frente). */
        fx32 cx = rd->spawn[0], cz = rd->spawn[2];
        s64 best_d = -1;
        if (rd->cpoi_count > 0) {
            int cur = (k->checkpoint + rd->cpoi_count - 1) %
                      rd->cpoi_count;
            cx = (rd->cpoi[cur].x1 + rd->cpoi[cur].x2) / 2;
            cz = (rd->cpoi[cur].z1 + rd->cpoi[cur].z2) / 2;
        }
        for (int i = 0; i < rd->ktpj_count; i++) {
            if (!respawn_solid(rd, rd->ktpj[i].pos[0],
                               rd->ktpj[i].pos[1],
                               rd->ktpj[i].pos[2]))
                continue;
            s64 dx = (s64)(rd->ktpj[i].pos[0] - cx) >> 4;
            s64 dz = (s64)(rd->ktpj[i].pos[2] - cz) >> 4;
            s64 d = dx * dx + dz * dz;
            if (best_d < 0 || d < best_d) { best_d = d; chosen = i; }
        }
    }
    k->respawn_slot = (chosen >= 0 && rd->ktpj_x)
        ? rd->ktpj_x[chosen].slot : -1;
    respawn_drop(race, k);
    if (chosen >= 0 && !rd->ktpj_x) {
        /* asset old without slot: uses o KTPJ solid escolhido */
        k->pos[0] = rd->ktpj[chosen].pos[0];
        k->pos[1] = rd->ktpj[chosen].pos[1] + FX(2.5f);
        k->pos[2] = rd->ktpj[chosen].pos[2];
        k->yaw = k->move_yaw = angle_wrap((fx32)(
            ((s64)(rd->ktpj[chosen].radius + FX(180.0f)) * 25736) /
            1474560));
        k->ground_y = k->pos[1];
        k->eased_fwd[0] = -fx_sin(k->yaw);
        k->eased_fwd[2] = -fx_cos(k->yaw);
        k->heading_x = wrap_units(rad_to_units(k->yaw));
        k->ds_init = 0;
        ds_state_init(k);
    }
    /* Frente 9 (regressao t15 Rainbow Road): respawn nao mexe no
     * cursor EPOI nem no offset lateral da IA. Com o alvo longe
     * do slot (checkpoint pulado no teleporte anti-trava, slot
     * atras do cursor) o bot mira o EPOI distante em linha reta,
     * corta a curva por cima do vazio em pista estreita sem
     * guard-rail, cai e respawna no mesmo slot p/ sempre: o
     * anti-trava nao dispara (ele anda e cai a cada ciclo) e o
     * epoi_timer so empurra o alvo p/ mais longe. A trajetoria
     * pos-respawn e' deterministica, entao o loop nao se quebra
     * sozinho. 3o respawn seguido sem avancar checkpoint = loop
     * provado: sorteia o offset lateral (+-0,5 do raio do EPOI,
     * dentro do clamp +-0,70 da fase 6) p/ a proxima tentativa
     * nao repetir a mesma linha. Reancorar o cursor no EPOI do
     * respawn foi medido e rejeitado (em todo respawn: t15
     * botslap2=0; so no streak: idem, todos travados no cp34 --
     * slot alem do checkpoint exige dirigir de volta cruzando a
     * linha). Ghost nao entra (ramo ghost_replay acima); o
     * jogador humano nao usa side_offset/epoi_idx fora do
     * Bullet, entao so a IA muda. */
    if (k->checkpoint == k->respawn_streak_cp)
        k->respawn_streak++;
    else {
        k->respawn_streak = 1;
        k->respawn_streak_cp = k->checkpoint;
    }
    if (k->respawn_streak >= 3) {
        k->respawn_streak = 0;
        race->ai_rng = race->ai_rng * 1664525u + 1013904223u;
        k->side_offset = (fx32)((int)((race->ai_rng >> 16) % 4097u)
                                - 2048) / 2;
        /* Frente 30 (regressao t15 pos-frente 29): o sorteio de
         * offset nao quebra o loop quando o alvo EPOI ficou
         * ATRAS do slot de respawn. Na t15 o cursor trava no
         * epoi27 (topo do loop vertical, y=78/z=16: o teste de
         * plano em XZ do bot_input nunca avanca ali) e o slot8
         * (39,52,-6) ja fica depois do loop: o bot mira o
         * epoi27 p/ tras, sai da pista estreita e cai a cada
         * ~110 frames; o epoi_timer (600 f) so empurra o alvo
         * p/ epoi28/29/30, tambem atras. Loop provado (3o
         * respawn no mesmo checkpoint): avanca o cursor SO P/
         * FRENTE, ate o EPOI mais perto (3D) do slot dentro
         * dos proximos 16 pontos da rota, e mira o seguinte.
         * Difere da reancora rejeitada na frente 9 (segmento
         * mais perto em qualquer direcao, podia andar p/ tras
         * ou pular p/ ramo paralelo e travava no cp34): aqui o
         * cursor nunca volta, nao consome RNG (epoi_next_of,
         * sem sorteio de ramo) e so mexe com loop provado e
         * slot a <=24 unid. de um EPOI a frente. Se o EPOI
         * atual ja e' o mais perto (alvo a frente, caso
         * normal), nada muda. Ghost nao entra (ramo acima);
         * humano so usa epoi_idx no Bullet, que reancora na
         * entrada. */
        if (rd->epoi_count > 0 && k->epoi_idx >= 0 &&
            k->epoi_idx < rd->epoi_count) {
            int cur = k->epoi_idx, best = cur, idx = cur;
            float bestd = 1e30f;
            for (int step = 0; step < 16; step++) {
                const RacePoint *p = &rd->epoi[idx];
                float dx = FXF(p->pos[0] - k->pos[0]);
                float dy = FXF(p->pos[1] - k->pos[1]);
                float dz = FXF(p->pos[2] - k->pos[2]);
                float d = dx * dx + dy * dy + dz * dz;
                if (d < bestd) { bestd = d; best = idx; }
                idx = epoi_next_of(rd, idx);
                if (idx == cur) break;
            }
            if (best != cur && bestd < 24.0f * 24.0f) {
                k->epoi_idx = epoi_next_of(rd, best);
                k->epoi_timer = 0;
            }
        }
    }
    k->spin_timer = 0;
    k->hit_reaction = 0;
    k->hit_reaction_total = 0;
    k->hit_reaction_dir = 1;
    k->state = k->finished ? RACE_KART_FINISHED
                           : RACE_KART_RESPAWNING;
    k->respawn_fall = 0;
    k->respawn_wait = 0;
}
static void kart_physics(Race *race, RaceKart *k, const RaceInput2 *in,
                         int kind)
{
    const RaceData *rd = race->data;
    int is_player = kind == KART_PLAYER;
    int human = kind != KART_BOT;
    int prow = k->param_row >= 0 ? k->param_row : race->param_row;
    const KartParams *par = (rd->params && prow >= 0 &&
                             prow < rd->param_count)
                            ? &rd->params[prow] : &default_params;
    /* params crus fx12 mundo (GHO1); sem trailer, deriva dos
     * truncados (<<4) p/ o caminho preciso nao quebrar asset
     * antigo -- so' perde a fracao que o asset nao tem */
    KartParamsX par_x_fallback;
    const KartParamsX *par_x;
    if (rd->params_x && prow >= 0 && prow < rd->param_x_count) {
        par_x = &rd->params_x[prow];
    } else {
        par_x_fallback.radius = (par->radius * (1 << 4));
        par_x_fallback.up_extra = 0; par_x_fallback.behind = 0;
        par_x_fallback.base_speed = (par->base_speed * (1 << 4));
        par_x_fallback.accel = (par->accel * (1 << 4));
        par_x_fallback.end_accel = (par->end_accel * (1 << 4));
        par_x_fallback.drift_accel = (par->drift_accel * (1 << 4));
        par_x_fallback.drift_end_accel = (par->drift_end_accel * (1 << 4));
        par_x_fallback.turn_rate = rad_to_units(par->turn_rate);
        par_x_fallback.drift_turn_rate =
            rad_to_units(par->drift_turn_rate);
        par_x_fallback.turn_step = rad_to_units(par->turn_step);
        par_x = &par_x_fallback;
    }
    RaceInput2 in_masked;
    if (DS12_RESPAWN && (k->respawn_fall || k->respawn_landing)) {
        /* mask DS: wait = without A/direcao/R; drop = only A */
        in_masked = *in;
        in_masked.steer = 0; in_masked.steer_pressed = 0;
        in_masked.tilt = 0; in_masked.brake = 0;
        in_masked.drift = 0; in_masked.item_use = 0;
        if (k->respawn_fall) in_masked.accel = 0;
        in = &in_masked;
    }
    fx32 steer = fx_clamp(in->steer, -FX_ONE, FX_ONE);
    k->events = 0;
    if (!k->ds_init) ds_state_init(k);
    ds12_sync_in(k);
    if (DS13_SUBPIXEL) ds13_sync_in(k);
    /* teleporte externo (teste/respawn de outra frente): reancora
     * o centro de colisao anterior na posicao atual */
    if (fx_abs(k->pos[0] - k->draw_pos[0]) > FX(30.0f) ||
        fx_abs(k->pos[2] - k->draw_pos[2]) > FX(30.0f)) {
        for (int a = 0; a < 3; a++) {
            k->draw_pos[a] = k->pos[a];
            k->prev_pos[a] = k->pos[a];
        }
    }
    /* phase 10D: canhao (AdvanceKartToKeyedPlacement) */
    if (k->cannon && rd->ktpc_count > 0) {
        const RacePlacement *pl = &rd->ktpc[0];
        for (int i = 0; i < rd->ktpc_count; i++)
            if (rd->ktpc[i].key == 0) { pl = &rd->ktpc[i]; break; }
        float deg = FXF(pl->rot_deg[1]) * 0.01745329f;
        float fwdx = sinf(deg), fwdz = cosf(deg);
        float sidex = fwdz, sidez = -fwdx;
        float tx = FXF(pl->pos[0]), ty = FXF(pl->pos[1]),
              tz = FXF(pl->pos[2]);
        float tokx = FXF(k->pos[0]) - tx, tokz = FXF(k->pos[2]) - tz;
        float lat = sidex * tokx + sidez * tokz;
        tx += sidex * lat; tz += sidez * lat;
        float dx = tx - FXF(k->pos[0]), dy = ty - FXF(k->pos[1]),
              dz = tz - FXF(k->pos[2]);
        float dist = sqrtf(dx * dx + dy * dy + dz * dz);
        fx32 prev_x = k->pos[0], prev_z = k->pos[2];
        if (dist < 0.001f || (dx * fwdx + dz * fwdz) / dist <= 0.0f) {
            k->cannon = 0;
            k->airborne = 1;
            /* Fase 16: voo de canhao longo (t06 ~170f) estourava
             * air_frames>150 e o pouso virava respawn p/ baixo da
             * pista. O voo nao e' queda: zera o contador. */
            k->air_frames = 0;
        } else {
            float spd = 1.875f; /* 0x1e000 world */
            if (dist < 62.5f) {
                float s2 = dist * 0x29 / 4096.0f + 1.25f;
                if (s2 < spd) spd = s2;
            }
            float ux = dx / dist, uy = dy / dist, uz = dz / dist;
            for (int a = 0; a < 3; a++) k->prev_pos[a] = k->pos[a];
            k->pos[0] += FX(ux * spd);
            k->pos[1] += FX(uy * spd);
            k->pos[2] += FX(uz * spd);
            k->vel[0] = FX(ux * spd); k->vel[1] = FX(uy * spd);
            k->vel[2] = FX(uz * spd);
            k->vel_len = FX(spd);
            k->speed = FX(spd);
            k->yaw = k->move_yaw = FX(atan2f(-ux, -uz));
            k->eased_fwd[0] = FX(ux); k->eased_fwd[1] = FX(uy);
            k->eased_fwd[2] = FX(uz);
            k->airborne = 1;
            k->air_frames++;
            float gn[3] = { FXF(k->ground_normal[0]),
                            FXF(k->ground_normal[1]),
                            FXF(k->ground_normal[2]) };
            ds_orientation(k, gn);
            checkpoint_advance(race, k, prev_x, prev_z,
                               kind == KART_GHOST);
            return;
        }
    }
    /* UpdateKartPrevValuesAndClearFlags: prevPos + fila do bounce
     * no INICIO do frame (o contato da colisao projeta mPrevHit-
     * Velocity antes dela virar mPrevPrevHitVelocity) */
    for (int a = 0; a < 3; a++) {
        k->prev_pos[a] = k->pos[a];
        k->prev_pos_x[a] = k->pos_x[a];
    }
#if DS11_HITQUEUE_START
    for (int a = 0; a < 3; a++) {
        k->hit_vel_prev2[a] = k->hit_vel_prev[a];
        k->hit_vel_prev[a] = k->hit_vel[a];
    }
#endif
#if DS16_TAP_GROUND
    if (k->drifting && !k->airborne && k->drift_tap_timer < 1000)
        k->drift_tap_timer++;
#else
    if (k->drift_tap_timer < 1000) k->drift_tap_timer++;
#endif
    if (k->coll_cooldown > 0) k->coll_cooldown--;

    /* base por cilindrada (kart_reset.c: x0xb33 / x0xd9a / x1,0;
     * InitKartPhysicalParams tambem ajusta mDriftTurnRate
     * -0x28/-0x14 em 50/100cc) */
    fx32 base = par->base_speed;
    if (race->cc == 50) base = fx_mul(base, 0xb33);
    else if (race->cc == 100) base = fx_mul(base, 0xd9a);
    s32 base_x = par_x->base_speed;
    if (race->cc == 50) base_x = mul12(base_x, 0xb33);
    else if (race->cc == 100) base_x = mul12(base_x, 0xd9a);
    s32 drift_turn_x = par_x->drift_turn_rate +
                       (race->cc == 50 ? -0x28 :
                        race->cc == 100 ? -0x14 : 0);

    int group = k->surface_group;
    if (group < 0 || group > 11) group = 0;
#if !DS11_SPHERE
    /* caminho antigo: fator de superficie + painel no motion.
     * DS12_SURFACE_TIMING: RefreshKartSurface roda na colisao
     * (fim do frame anterior), entao aqui nao refresca -- o
     * limite usa o fator ja suavizado na colisao. */
    if (!DS12_SURFACE_TIMING) {
        fx32 surf_target = par->surf_factor[group];
        if (surf_target < FX_ONE) {
            fx32 cf = (k->char_row >= 0 && k->char_row < rd->char_count)
                      ? rd->char_surf[k->char_row] : rd->char_surf_factor;
#if DS16_SURF_CHAR_ROUND
            surf_target = mul12r(surf_target, cf);
#else
            surf_target = fx_mul(surf_target, cf);
#endif
        }
        if (k->surf_factor_state == 0) k->surf_factor_state = FX_ONE;
        if (k->airborne) {
        } else if (surf_target < k->surf_factor_state)
#if DS15_SURF_EXACT
            k->surf_factor_state +=
                mul12r(surf_target - k->surf_factor_state, 1228);
#else
            k->surf_factor_state +=
                fx_mul(surf_target - k->surf_factor_state, FX(0.30f));
#endif
        else
            k->surf_factor_state = surf_target;
#if DS16_BOOST_FLOOR
        k->boost_floor = !k->airborne &&
            (k->surface_kind == 18 || k->surface_kind == 19);
#endif
        if (!k->airborne && k->surface_kind != 12 &&
#if DS15_PANEL_COLLISION
            0 &&
#endif
#if DS15_PANEL_KIND
            (k->surface_kind == 7 || k->surface_kind == 18 ||
             k->surface_kind == 19) &&
#else
            (group == 8 || group == 11) &&
#endif
#if DS16_PANEL_TIMER60
            1) {
#else
#if DS15_PANEL_ENTER
            k->boost_timer < DS15_PANEL_THR) {
#else
            k->boost_timer < 60) {
#endif
#endif
            boost_start_k(race, k, DS15_PANEL_FRAMES,
                          DS15_PANEL_NOITEM ? 0 : 1);
#if !DS16_PANEL_NO_SPEEDFLOOR
            if (k->surface_kind == 18 && k->speed < 2176)
                k->speed = 2176;
#endif
            k->events |= RACE_EV_BOOST;
        }
    }
#endif
    if (k->surf_factor_state == 0) k->surf_factor_state = FX_ONE;

    /* limite (UpdateKartSpeedLimitGoal): base x superficie x
     * mSpeedLimitGroundFactor; boost x0x14cd (item parte da base
     * cheia); jump pad sobrescreve; sobe na hora, cai x0xf37 */
#if DS15_LIMIT_NOGF
    fx32 gfactor = FX_ONE;
#else
    fx32 gfactor = DS11_TILT ? k->ground_factor : FX_ONE;
#endif
    if (gfactor <= 0) gfactor = FX_ONE;
    /* frente 7: mAheadSpeedLimitFactor (slipstream) no goal,
     * como o UpdateKartSpeedLimitGoal original */
    fx32 ahead_f = slip_factor(&k->ahead);
    fx32 limit_target = fx_mul(fx_mul(base, k->surf_factor_state),
                               fx_mul(gfactor, ahead_f));
    if (k->jump_limit > 0 && (k->airborne || DS11_ORDER))
        limit_target = k->jump_limit;
    if (kind == KART_BOT && k->ai_limit > 0) {
        /* front 24: limit efetivo = min(rubber-band, turn) */
        s32 ai_eff = k->ai_limit;
        if (k->ai_turn_limit > 0 && k->ai_turn_limit < ai_eff)
            ai_eff = k->ai_turn_limit;
        limit_target = fx_mul(fx_mul(ai_eff >> 4,
                                     k->surf_factor_state), ahead_f);
    }
    limit_target = fx_mul(limit_target,
                          items_speed_factor(&race->items,
                                             (int)(k - race->karts)));
    /* Estrela: goal = base x0x1333 (+20%) sem superficie
     * (UpdateKartSpeedLimitGoal). Bullet NAO: velocidade fixa
     * KART_KILLER_FORWARD_SPEED 0xa800 mundo (84 mph, igual em
     * 50/100/150cc e p/ qualquer kart; AdvanceKartKillerAlong-
     * PointLinks poe speed=limit=0xa800). Antes o bullet usava
     * base(cc) x1,2: mais lento que o original e escalando com
     * a cilindrada. */
    {
        int ki = (int)(k - race->karts);
        if (ki >= 0 && ki < RACE_KARTS &&
            race->items.karts[ki].bullet_timer > 0) {
            limit_target = ITEM_BULLET_SPEED_MODEL;
        } else if (ki >= 0 && ki < RACE_KARTS &&
                   race->items.karts[ki].star_timer > 0) {
            fx32 sk = fx_mul(base, 0x1333);
            if (sk > limit_target) limit_target = sk;
        }
    }
    if (DS12_PARAMS) {
        /* UpdateKartSpeedLimitGoal+UpdateKartSpeedLimit em fx12
         * mundo, aninhamento exato da decompilacao:
         * goal = mul(mul(base, surf), mul(ground, ahead))
         * (frente 7: ahead = slipstream, antes era 1 fixo) */
        s32 goal_x = mul12(mul12(base_x, k->surf_factor_state),
                           mul12(gfactor, ahead_f));
        if (k->jump_limit > 0 && (k->airborne || DS11_ORDER))
            goal_x = (k->jump_limit * (1 << 4));
        if (kind == KART_BOT && k->ai_limit > 0) {
            s32 ai_eff = k->ai_limit;
            if (k->ai_turn_limit > 0 && k->ai_turn_limit < ai_eff)
                ai_eff = k->ai_turn_limit;
            goal_x = mul12(mul12(ai_eff, k->surf_factor_state),
                           ahead_f);
        }
        goal_x = mul12(goal_x, items_speed_factor(
                                   &race->items,
                                   (int)(k - race->karts)));
        {
            int ki = (int)(k - race->karts);
            if (ki >= 0 && ki < RACE_KARTS &&
                race->items.karts[ki].bullet_timer > 0) {
                goal_x = ITEM_BULLET_SPEED_WORLD; /* fixed, without cc */
            } else if (ki >= 0 && ki < RACE_KARTS &&
                       race->items.karts[ki].star_timer > 0) {
                s32 sk = mul12(base_x, 0x1333);
                if (sk > goal_x) goal_x = sk;
            }
        }
        if (k->boost_timer > 0) {
            s32 bl_x = k->boost_is_item
                       ? mul12(base_x, 0x14cd)
                       : mul12(goal_x, 0x14cd); /* goal already has ahead */
            if (k->boost_floor && bl_x < 0x8800) bl_x = 0x8800;
            if (bl_x > goal_x) goal_x = bl_x;
        }
        if (k->speed_limit_x > goal_x) {
            k->speed_limit_x = mul12(k->speed_limit_x, 0xf37);
            if (k->speed_limit_x < goal_x)
                k->speed_limit_x = goal_x;
        } else {
            k->speed_limit_x = goal_x;
        }
        k->speed_limit = k->speed_limit_x >> 4;
        limit_target = goal_x >> 4;
    }
    if (k->boost_timer > 0) {
        fx32 bl = k->boost_is_item
                  ? fx_mul(base, 0x14cd)
                  : fx_mul(fx_mul(fx_mul(base, k->surf_factor_state),
                                  fx_mul(gfactor, ahead_f)), 0x14cd);
        if (k->boost_floor && bl < 2176) bl = 2176; /* 0x8800>>4 */
        if (bl > limit_target) limit_target = bl;
#if !DS11_BOOSTDEC
        k->boost_timer--;
        if (k->boost_timer == 0) k->boost_is_item = 0;
#endif
    }
    if (!DS12_PARAMS) {
        if (limit_target >= k->speed_limit)
            k->speed_limit = limit_target;
        else {
            k->speed_limit = fx_mul(k->speed_limit, 0xf37);
            if (!DS17_LIMIT_FALL_NOCLAMPUP &&
                k->speed_limit < limit_target)
                k->speed_limit = limit_target;
        }
        k->speed_limit_x = (k->speed_limit * (1 << 4));
    }

    /* UpdateKartForwardAndLengthRatio: mForward = cross(row0,
     * groundNormal) no chao, row2 no ar; ratio vel/limite */
    if (!DS17_VELLEN_NOCLAMP && k->speed_limit > 0 &&
        k->vel_len > k->speed_limit)
        k->vel_len = k->speed_limit;
#if DS15_RATIO_SPEED
    fx32 ratio = k->speed_limit > 0
                 ? fx_clamp(fx_div(fx_abs(k->speed), k->speed_limit),
                            0, FX_ONE) : 0;
#else
    fx32 ratio = k->speed_limit > 0
                 ? fx_clamp(fx_div(k->vel_len, k->speed_limit),
                            0, FX_ONE) : 0;
#endif
    if (DS12_PARAMS && k->speed_limit_x > 0) {
        /* FX_Div(velLen, limit); ratio>1 corta velLen no limit */
        k->vel_len_x = (k->vel_len * (1 << 4));
        ratio = fx_div12(k->vel_len_x, k->speed_limit_x);
        if (ratio > FX_ONE) {
            ratio = FX_ONE;
            k->vel_len_x = k->speed_limit_x;
            k->vel_len = k->vel_len_x >> 4;
        }
        if (ratio < 0) ratio = 0;
    }
    if (DS11_TILT) {
        if (!k->airborne) {
            float r0[3] = { FXF(k->rot_row[0][0]), FXF(k->rot_row[0][1]),
                            FXF(k->rot_row[0][2]) };
            float gn[3] = { FXF(k->ground_normal[0]),
                            FXF(k->ground_normal[1]),
                            FXF(k->ground_normal[2]) };
            float f[3];
            v3_cross_f(r0, gn, f);
            for (int a = 0; a < 3; a++) k->fwd[a] = FX(f[a]);
        } else {
            for (int a = 0; a < 3; a++) k->fwd[a] = k->rot_row[2][a];
        }
    }

    int hop_started = 0;
    /* ---- drift/pulinho (AdvanceKartDrift, no motion) ---- */
    int drift_pressed = in->drift && !k->prev_drift;
    k->prev_drift = in->drift;
    if (k->spin_timer <= 0) {
        int was_hopping = k->hopping;
        if (human) {
            /* arma drift in fall longa with R (mTurnDirection) */
            if (k->air_frames >= 5 && !k->hopping && !k->drifting &&
                k->airborne) {
                if (in->drift) {
                    if (k->hop_dir == 0 && steer != 0)
                        k->hop_dir = steer > 0 ? 1 : -1;
                    k->drift_armed = 1;
                } else
                    k->drift_armed = 0;
            }
            if (k->hopping && steer != 0 && k->hop_dir == 0)
                k->hop_dir = steer > 0 ? 1 : -1;
            /* pouso: drift nasce no motion following a collision */
            if (!k->drifting && !k->airborne &&
                (k->hopping || k->drift_armed)) {
                if (DS11_DRIFTSTART && in->drift && k->hop_dir != 0 &&
                    k->vel_len > fx_mul(base, 0x8cd)) {
                    k->drifting = 1;
                    k->drift_dir = k->hop_dir;
                    k->drift_charge = 0; k->drift_frames = 0;
                    k->drift_tap_timer = DS17_TAP_INIT;
                    k->drift_angle_rate = (fx32)(
                        (((s64)k->vel_len * (1 << 4)) * 0x1a >> 12)
                        * 25736 >> 16);
                    /* mDriftHeadingAnglePerFrame =
                     * mul(mVelocityLength, 0x1a) in units */
                    k->drift_rate_x = mul12((k->vel_len * (1 << 4)), 0x1a);
                    if (was_hopping) {
                        if (DS13_TURNANGLE) {
                            /* AdvanceKartDrift exato: angulo entre
                             * mHopStartForward e row2 projetado no
                             * plano do mHopStartUp, sinal do drift
                             * (DS: mTurnAngle += turn*mTurnDirection;
                             * nosso turn_angle = -mTurnAngle) */
                            float up[3], fw[3], proj[3], cr[3];
                            for (int a = 0; a < 3; a++) {
                                up[a] = FXF(k->hop_start_up[a]);
                                fw[a] = FXF(k->rot_row[2][a]);
                            }
                            float dot = v3_dot_f(up, fw);
                            for (int a = 0; a < 3; a++)
                                proj[a] = fw[a] - up[a] * dot;
                            float pl = v3_len_f(proj);
                            if (pl > 0.001f) {
                                float hf[3];
                                for (int a = 0; a < 3; a++) {
                                    proj[a] /= pl;
                                    hf[a] = FXF(k->hop_start_fwd[a]);
                                }
                                v3_cross_f(hf, proj, cr);
                                float ang = atan2f(v3_len_f(cr),
                                                   v3_dot_f(hf, proj));
                                s32 units = (s32)(ang * 65536.0f /
                                                  6.2831853f);
                                k->turn_angle += k->drift_dir *
                                                 units_to_rad(units);
                            }
                        } else {
#if DS15_TURNANGLE_RESET
                            k->turn_angle = fx_clamp(
                                angle_wrap(k->yaw - k->hop_start_yaw),
                                -4319, 4319);
#else
                            k->turn_angle += fx_clamp(
                                angle_wrap(k->yaw - k->hop_start_yaw),
                                -4319, 4319);
#endif
                        }
                        if (k->turn_angle > 4319) k->turn_angle = 4319;
                        if (k->turn_angle < -4319) k->turn_angle = -4319;
                        k->turn_angle_x = rad_to_units(k->turn_angle);
                    }
                }
                k->hopping = 0; k->drift_armed = 0;
                if (!k->drifting) k->hop_dir = 0;
            }
        } else if (!k->drifting && !k->hopping && drift_pressed &&
                   !k->airborne && steer != 0 &&
                   k->vel_len > fx_mul(base, 0x8cd)) {
            /* bot: drift direto do EPOI (without pulinho) */
            k->drifting = 1;
            k->drift_dir = steer > 0 ? 1 : -1;
            k->drift_charge = 0; k->drift_frames = 0;
            k->drift_tap_timer = DS17_TAP_INIT;
            k->drift_angle_rate = (fx32)(
                (((s64)k->vel_len * (1 << 4)) * 0x1a >> 12) * 25736 >> 16);
            k->drift_rate_x = mul12((k->vel_len * (1 << 4)), 0x1a);
        }
        if (k->drifting) k->drift_frames++;
        if (k->drifting) {
            if (!in->drift || !in->accel ||
                (DS17_DRIFT_END_SPEED ? fx_abs(k->speed)
                                      : k->vel_len) < base / 2 ||
                (DS11_DRIFTEND_CONTACT && k->was_contact)) {
                if (k->drift_charge >= 4 ||
                    (kind == KART_BOT && k->ai_charge_won &&
                     k->drift_frames >= F6_AI_DRIFT_CHARGE_FRAME)) {
                    /* MT: timer=max e NAO desliga boost_is_item
                     * (PRB). Antes sobrescrevia timer menor e
                     * zerava a flag: PRB impossivel e painel/
                     * cogumelo longo encurtado pelo MT. */
                    boost_start_k(race, k, par->mini_turbo_frames, 0);
                    if (is_player) race->score_mini_turbos++;
                }
                k->drifting = 0; k->drift_charge = 0;
                k->ai_drift_dir = 0; k->ai_charge_won = 0;
                k->drift_frames = 0; k->hop_dir = 0;
            } else if (human && in->steer_pressed != 0 &&
#if DS15_CHARGE_AIR
                       k->drift_tap_timer >=
#else
                       !k->airborne && k->drift_tap_timer >=
#endif
#if DS15_TAP_GT10
                       11 &&
#else
                       10 &&
#endif
                       k->drift_charge < 4) {
                int want_out = (k->drift_charge % 2) == 0;
                int pressed_out = (in->steer_pressed * k->drift_dir) < 0;
                if (want_out == pressed_out) {
                    k->drift_charge++;
                    k->drift_tap_timer = 0;
                    if (k->drift_charge >= 4)
                        k->events |= RACE_EV_DRIFT_READY;
                }
            }
        }
        /* pulinho: edge do R no floor (cancela drift, as o DS) */
        if (human && drift_pressed && !k->airborne && !k->hopping) {
            k->hopping = 1; k->hop_dir = 0; k->hop_start_yaw = k->yaw;
            for (int a = 0; a < 3; a++) {
                k->hop_start_fwd[a] = k->rot_row[2][a];
                k->hop_start_up[a] = k->rot_row[1][a];
            }
            k->drifting = 0; k->drift_charge = 0;
            if (DS12_VERTICAL || DS15_GRAV_FRAC) {
                k->vert_x += 0x21a2;
                k->vel[1] = k->vert_x >> 4;
            } else
#if DS15_HOP_VEL_SET
                k->vel[1] = 538;
#else
                k->vel[1] += 538; /* 0x21a2>>4 */
#endif
            hop_started = 1;
            k->events |= RACE_EV_HOP;
        }
    }

    /* ---- giro (ApplyKartTurn + AdvanceKartTurnHeading) ---- */
    if (DS12_HEADING) {
        /* Giro exato em unidades u16/volta. Sinais nossos:
         * dir/hop_dir/drift_dir +1 = esquerda (DS mTurnDirection
         * e' o oposto); heading_x cresce p/ esquerda como o yaw.
         * Goal zera todo frame (ResetKartTurnAndRadius). */
        int dir = steer > 0 ? 1 : steer < 0 ? -1 : 0;
        fx32 mag = fx_abs(steer); /* bot analog; ghost digital */
        if (k->airborne && !k->hopping && in->tilt != 0) {
            k->air_tilt_angle += in->tilt > 0 ? 0x96 : -0x12c;
            if (k->air_tilt_angle > 0x157c) k->air_tilt_angle = 0x157c;
            if (k->air_tilt_angle < -0x157c)
                k->air_tilt_angle = -0x157c;
        }
        k->turn_goal_x = 0;
        if (k->spin_timer > 0) {
            /* frente 29: yaw por kind (spin 0x750/f so na fase
             * de rotacao; flip/launch/push preservam o rumo) */
            int age = k->hit_reaction_total - k->spin_timer;
            k->spin_timer--;
            k->yaw += items_hit_reaction_yaw_step(
                k->hit_reaction, age, k->hit_reaction_dir);
            k->speed = fx_mul(k->speed, FX(0.92f));
            k->speed_x = (k->speed * (1 << 4));
            k->heading_x = wrap_units(rad_to_units(k->yaw));
            k->turn_rate_x = 0;
        } else if (k->swing_timer > 0) {
            k->swing_timer--;
            float ph = (120 - k->swing_timer) * 0.2618f;
            float amp = 0.65f * k->swing_timer / 120.0f;
            k->yaw = k->swing_base_yaw + FX(amp * sinf(ph));
            k->speed = fx_mul(k->speed, FX(0.90f));
            k->speed_x = (k->speed * (1 << 4));
            k->heading_x = wrap_units(rad_to_units(k->yaw));
            k->turn_rate_x = 0;
        } else if (k->hopping) {
            /* HOP_STEER: heading -= mTurnDirection*0x168
             * (sinal invertido na conversao), re inverte */
            if (k->hop_dir)
                k->heading_x += k->hop_dir * 0x168 *
                                (k->speed_x < 0 ? -1 : 1);
            /* AdvanceKartTurnHeading: goal 0, ease do rate */
            if (k->turn_rate_x > -5 && k->turn_rate_x < 5)
                k->turn_rate_x = 0;
            else
                k->turn_rate_x += mul12r(-k->turn_rate_x, 0x666);
            k->heading_x += k->turn_rate_x;
        } else {
            int low_speed = !k->drifting && in->accel && in->brake &&
                            k->boost_timer <= 0 && dir != 0 &&
                            !k->airborne &&
                            ((k->vel_len * (1 << 4))) < 0x1800;
            if (low_speed) {
                /* TryTurnKartAtLowSpeed: +-500 + turnAngle 375/f */
                k->heading_x += dir * 500;
                s32 tgt = dir * 11000;
                if (k->turn_angle_x > 11000) {
                    k->turn_angle_x -= 200;
                    if (k->turn_angle_x < 11000)
                        k->turn_angle_x = 11000;
                } else if (k->turn_angle_x < -11000) {
                    k->turn_angle_x += 200;
                    if (k->turn_angle_x > -11000)
                        k->turn_angle_x = -11000;
                } else if (k->turn_angle_x != tgt) {
                    k->turn_angle_x += dir * 375;
                    if ((dir > 0 && k->turn_angle_x > tgt) ||
                        (dir < 0 && k->turn_angle_x < tgt))
                        k->turn_angle_x = tgt;
                }
            }
            if (dir != 0) {
                if (k->airborne) {
                    if (!k->drifting)
                        k->turn_goal_x = fx_mul(0x32 * dir, mag);
                } else if (k->drifting) {
                    s32 into = drift_turn_x + k->drift_rate_x;
                    s32 neutral = into >> 1;
                    s32 rate;
                    if (dir == k->drift_dir)
                        rate = neutral + fx_mul(into - neutral, mag);
                    else
                        rate = neutral +
                               fx_mul(k->drift_rate_x - neutral, mag);
                    k->turn_goal_x = k->drift_dir * rate;
                } else {
                    s32 rate = par_x->turn_rate;
                    s32 fwd_mag = k->speed_x < 0 ? -k->speed_x
                                                 : k->speed_x;
                    if (fwd_mag < 0x2000)
                        rate = ((rate + mul12(rate, fwd_mag >> 1))
                                << 15) >> 16;
                    int turn_sign = k->speed_x < 0 ? -1 : 1;
                    rate = rate * turn_sign -
                           mul12(0x96 * turn_sign, ratio);
                    k->turn_goal_x = fx_mul(rate * dir, mag);
                }
                if (!k->airborne) {
                    k->turn_ratio += fx_mul(steer, 0x666);
                    k->turn_ratio = fx_clamp(k->turn_ratio,
                                             -FX_ONE, FX_ONE);
                }
                if (!k->airborne &&
                    (k->vel_len == 0 || low_speed))
                    k->turn_goal_x = 0;
            } else {
                if (k->drifting)
                    k->turn_goal_x = k->drift_dir *
                        ((drift_turn_x + k->drift_rate_x) >> 1);
                /* DecayValueToZero(mTurnRatio) */
                k->turn_ratio = mul12(k->turn_ratio, 0xe6a);
                if (fx_abs(k->turn_ratio) < 0x7b) k->turn_ratio = 0;
            }
            /* AdvanceKartDriftTurnAngle (drift no chao): turnAngle
             * 375/f ate 11000 (200 de volta se passou) e decay do
             * drift rate x0xf33 com piso 50 -- depois do goal */
            if (k->drifting && !k->airborne) {
                s32 tgt = k->drift_dir * 11000;
                if (k->turn_angle_x > 11000) {
                    k->turn_angle_x -= 200;
                    if (k->turn_angle_x < 11000)
                        k->turn_angle_x = 11000;
                } else if (k->turn_angle_x < -11000) {
                    k->turn_angle_x += 200;
                    if (k->turn_angle_x > -11000)
                        k->turn_angle_x = -11000;
                } else if (k->turn_angle_x != tgt) {
                    k->turn_angle_x += k->drift_dir * 375;
                    if ((k->drift_dir > 0 &&
                         k->turn_angle_x > tgt) ||
                        (k->drift_dir < 0 &&
                         k->turn_angle_x < tgt))
                        k->turn_angle_x = tgt;
                }
                if (k->drift_rate_x <= 50)
                    k->drift_rate_x = 50;
                else
                    k->drift_rate_x = mul12(k->drift_rate_x, 0xf33);
            }
            /* AdvanceKartTurnHeading: ease 0x666 arredondado */
            if (k->turn_goal_x == 0 &&
                k->turn_rate_x > -5 && k->turn_rate_x < 5)
                k->turn_rate_x = 0;
            else
                k->turn_rate_x += mul12r(k->turn_goal_x -
                                         k->turn_rate_x, 0x666);
            k->heading_x += k->turn_rate_x;
        }
        ds12_sync_yaw(k);
        k->turn_goal = units_to_rad(k->turn_goal_x);
        k->turn_rate_state = units_to_rad(k->turn_rate_x);
        k->drift_angle_rate = units_to_rad(k->drift_rate_x);
        /* mTurnAngle lap by the mTurnAngleStep (ForwardSpeed:
         * no floor, without drift/hop) */
        if (!k->drifting && !k->airborne && !k->hopping) {
            if (k->turn_angle_x > 0) {
                k->turn_angle_x -= par_x->turn_step;
                if (k->turn_angle_x < 0) k->turn_angle_x = 0;
            } else if (k->turn_angle_x < 0) {
                k->turn_angle_x += par_x->turn_step;
                if (k->turn_angle_x > 0) k->turn_angle_x = 0;
            }
        }
        k->turn_angle = units_to_rad(k->turn_angle_x);
    } else {
    if (!k->airborne && steer != 0) {
        k->turn_ratio += fx_mul(steer, 0x666);
        k->turn_ratio = fx_clamp(k->turn_ratio, -FX_ONE, FX_ONE);
    } else if (steer == 0) {
        k->turn_ratio = fx_mul(k->turn_ratio, 0xe6a);
        if (fx_abs(k->turn_ratio) < 0x7b) k->turn_ratio = 0;
    }
    if (k->airborne && !k->hopping && in->tilt != 0) {
        k->air_tilt_angle += in->tilt > 0 ? 0x96 : -0x12c;
        if (k->air_tilt_angle > 0x157c) k->air_tilt_angle = 0x157c;
        if (k->air_tilt_angle < -0x157c) k->air_tilt_angle = -0x157c;
    } else if (DS17_AIR_TILT_DECAY && k->airborne && !k->hopping) {
        if (k->air_tilt_angle > 0x96) k->air_tilt_angle -= 0x96;
        else if (k->air_tilt_angle < -0x96) k->air_tilt_angle += 0x96;
        else k->air_tilt_angle = 0;
    }
    if (k->spin_timer > 0) {
        int age = k->hit_reaction_total - k->spin_timer;
        k->spin_timer--;
        k->yaw += items_hit_reaction_yaw_step(
            k->hit_reaction, age, k->hit_reaction_dir);
        k->speed = fx_mul(k->speed, FX(0.92f));
    } else if (k->swing_timer > 0) {
        k->swing_timer--;
        float ph = (120 - k->swing_timer) * 0.2618f;
        float amp = 0.65f * k->swing_timer / 120.0f;
        k->yaw = k->swing_base_yaw + FX(amp * sinf(ph));
        k->speed = fx_mul(k->speed, FX(0.90f));
        k->turn_rate_state = 0; k->turn_goal = 0;
    } else if (k->hopping &&
               (!DS16_HOP_STEER_FRAMES ||
                k->air_frames < DS16_HOP_STEER_FRAMES)) {
        if (k->hop_dir) k->yaw += k->hop_dir * 141; /* 0x168 unid. */
#if !DS15_HOPDIR0_NOYAW
        else k->yaw += fx_mul(steer, 141);
#endif
#if DS16_HOP_EASE
        k->turn_goal = 0;
        if (fx_abs(k->turn_rate_state) < 2)
            k->turn_rate_state = 0;
        else
            k->turn_rate_state +=
                fx_mul(-k->turn_rate_state, 0x666);
        k->yaw += k->turn_rate_state;
#endif
#if DS15_HOPEASE
        /* AdvanceKartTurnHeading no hop: goal 0, ease do rate */
        k->turn_goal = 0;
        if (fx_abs(k->turn_rate_state) < 2)
            k->turn_rate_state = 0;
        else
            k->turn_rate_state +=
                fx_mul(-k->turn_rate_state, 0x666);
        k->yaw += k->turn_rate_state;
#else
        k->turn_rate_state = 0;
#endif
    } else {
#if DS15_GOALZERO
        fx32 goal = 0; /* ResetKartTurnAndRadius: goal zera/f */
#else
        fx32 goal = k->turn_goal; /* persiste (goal DS) */
#endif
        if (k->drifting) {
            if (k->airborne && DS11_ORDER) {
#if DS16_AIRDRIFT_GOAL0
                goal = 0;
#endif
                /* ApplyKartTurn no ar driftando: goal not changes */
            } else {
#if DS15_DRIFTRATE_ORDER
                if (!k->airborne) {
                    if (k->drift_angle_rate <= 20)
                        k->drift_angle_rate = 20;
                    else
                        k->drift_angle_rate =
                            fx_mul(k->drift_angle_rate, 0xf33);
                }
#endif
#if DS16_TURN_RATES_RAW
                fx32 into_rate = units_to_rad(drift_turn_x) +
#else
                fx32 into_rate = par->drift_turn_rate +
#endif
                                 k->drift_angle_rate;
                fx32 neutral = into_rate / 2;
                fx32 mag = fx_abs(steer);
                fx32 rate;
                if ((steer * k->drift_dir) > 0)
                    rate = neutral + fx_mul(into_rate - neutral, mag);
                else if (steer != 0)
                    rate = neutral +
                           fx_mul(k->drift_angle_rate - neutral, mag);
                else
                    rate = neutral;
                goal = k->drift_dir * rate;
#if !DS15_DRIFTRATE_ORDER
                if (!k->airborne) {
                    if (k->drift_angle_rate <= 20)
                        k->drift_angle_rate = 20;
                    else
                        k->drift_angle_rate =
                            fx_mul(k->drift_angle_rate, 0xf33);
                }
#endif
            }
        } else if (steer != 0 && k->vel_len != 0) {
#if DS16_TURN_RATES_RAW
            fx32 rate = units_to_rad(par_x->turn_rate) -
                        fx_mul(59, ratio);
#else
            fx32 rate = par->turn_rate - fx_mul(59, ratio); /* 0x96 */
#endif
            if (fx_abs(k->speed) < 512)
                rate = fx_mul(rate, FX(0.5f) +
                              fx_mul(fx_div(fx_abs(k->speed), 512),
                                     FX(0.5f)));
            if (k->speed < 0) rate = -rate;
            goal = fx_mul(steer, rate);
            if (k->airborne) goal = fx_mul(steer, 20); /* 0x32 unid. */
        } else if (steer == 0) {
            goal = 0;
        }
#if DS16_GOAL_VEL0
        if (!k->drifting && steer != 0 && k->vel_len == 0)
            goal = 0;
#endif
        if (!k->drifting && in->accel && in->brake && steer != 0 &&
            k->vel_len < 384 && !k->airborne) {
            /* TryTurnKartAtLowSpeed: heading +-500 unid/frame;
             * goal nao e' reescrito nesse frame */
            k->yaw += steer > 0 ? 196 : -196;
#if DS16_LOWSPEED
            goal = 0;
            k->turn_goal = 0;
            {
                fx32 tgt = steer > 0 ? 4319 : -4319;
                if (fx_abs(k->turn_angle) > 4319) {
                    k->turn_angle += k->turn_angle > 0 ? -79 : 79;
                    if (fx_abs(k->turn_angle) < 4319)
                        k->turn_angle = tgt;
                } else if (k->turn_angle != tgt) {
                    k->turn_angle += steer > 0 ? 147 : -147;
                    if ((steer > 0 && k->turn_angle > tgt) ||
                        (steer < 0 && k->turn_angle < tgt))
                        k->turn_angle = tgt;
                }
            }
#endif
        } else {
            k->turn_goal = goal;
        }
        if (k->turn_goal == 0 && fx_abs(k->turn_rate_state) < 2)
            k->turn_rate_state = 0;
        else
#if DS16_TURN_EASE_ROUND
            k->turn_rate_state +=
                mul12r(k->turn_goal - k->turn_rate_state, 0x666);
#else
            k->turn_rate_state +=
                fx_mul(k->turn_goal - k->turn_rate_state, 0x666);
#endif
        k->yaw += k->turn_rate_state;
    }
    k->yaw = angle_wrap(k->yaw);
    /* mTurnAngle: goes up 375/f no drift, lap by the mTurnAngleStep */
    if (k->drifting && !k->airborne) {
        fx32 target = k->drift_dir * 4319;
        if (fx_abs(k->turn_angle) > 4319) {
            k->turn_angle += k->turn_angle > 0 ? -DS17_TURNRET
                                               : DS17_TURNRET;
            if (fx_abs(k->turn_angle) < 4319) k->turn_angle = target;
        } else if (k->turn_angle != target) {
            k->turn_angle += k->drift_dir * 147;
            if ((k->drift_dir > 0 && k->turn_angle > target) ||
                (k->drift_dir < 0 && k->turn_angle < target))
                k->turn_angle = target;
        }
    } else if (!k->drifting && !k->airborne && !k->hopping) {
#if DS16_TURN_RATES_RAW
        fx32 step_raw = units_to_rad(par_x->turn_step);
        if (k->turn_angle > 0) {
            k->turn_angle -= step_raw;
            if (k->turn_angle < 0) k->turn_angle = 0;
        } else if (k->turn_angle < 0) {
            k->turn_angle += step_raw;
            if (k->turn_angle > 0) k->turn_angle = 0;
        }
#else
        if (k->turn_angle > 0) {
            k->turn_angle -= par->turn_step;
            if (k->turn_angle < 0) k->turn_angle = 0;
        } else if (k->turn_angle < 0) {
            k->turn_angle += par->turn_step;
            if (k->turn_angle > 0) k->turn_angle = 0;
        }
#endif
    }

    }
    /* ---- velocidade p/ frente (AdvanceKartForwardSpeedAndAngles)
     * Boost decrementa aqui (AdvanceKartBoost): ultimo frame do
     * timer acelera normal. A+B sem boost = braking x0xfae. */
    s32 scaled_x = 0;
    fx32 scaled = 0;
    if (DS12_PARAMS) {
        /* AdvanceKartForwardSpeedAndAngles em fx12 mundo:
         * curva 2 trechos com FX_Div exato, re com mul arredondado,
         * freio -0x19a, boost 0x1000, jump pad +0x1000, braking
         * x0xfae, coast x mForwardSpeedFactor (ScaleKartForward-
         * Speed no ByVelocity; aqui mesmo frame, antes do clamp,
         * como no DS). */
        int braking = in->accel && in->brake && k->boost_timer <= 0;
        s32 accel_x;
        if (k->drifting)
            accel_x = par_x->drift_accel;
        else if (k->speed_x < 0)
            accel_x = par_x->accel + mul12r(-k->speed_x, 0x52);
        else if (ratio < 0x800)
            accel_x = par_x->accel;
        else if (ratio > par->end_ratio)
            accel_x = par_x->end_accel;
        else {
            s32 v = fx_div12(par_x->accel - par_x->end_accel,
                             par->end_ratio - 0x800);
            accel_x = par_x->accel - mul12(v, ratio - 0x800);
        }
        int boost_was = k->boost_timer > 0;
        if (boost_was && DS11_BOOSTDEC) {
            /* AdvanceKartBoost: timer-- ; zerou = accelerates normal */
            k->boost_timer--;
            if (k->boost_timer > 0)
                accel_x = 0x1000;
            else
                k->boost_is_item = 0;
        } else if (boost_was) {
            accel_x = 0x1000;
        } else if (in->brake && !in->accel) {
            accel_x = -0x19a;
        }
        {
            int ki = (int)(k - race->karts);
            if (ki >= 0 && ki < RACE_KARTS &&
                race->items.karts[ki].bullet_timer > 0 &&
                accel_x < 0x1000)
                accel_x = 0x1000; /* bullet: rumo to the 0xa800 */
        }
        if (k->jump_limit > 0 && (k->airborne || DS11_ORDER) &&
            k->spin_timer <= 0) {
            k->speed_x += 0x1000;
        } else if (k->spin_timer > 0 || k->swing_timer > 0 ||
                   k->airborne) {
        } else if (braking) {
            k->speed_x = mul12(k->speed_x, 0xfae);
        } else if (in->accel || in->brake || boost_was) {
            k->speed_x += accel_x;
        } else {
            k->speed_x = mul12(k->speed_x, par->coast);
        }
        if (DS12_RESPAWN && k->respawn_slow_stop)
            k->speed_x = mul12(k->speed_x, 0xe66);
        ds12_sync_speed(k);
        /* LimitKartForwardSpeedAndGetScaled exact */
        {
            s32 hf = k->hit_factor > 0 ? k->hit_factor : FX_ONE;
            s32 pull = k->pull_speed;
            s32 value = k->speed_limit_x - pull;
            if (in->brake && k->speed_x < 0 && value > 0x3000)
                value = 0x3000;
            s32 lim = pull + mul12(value, hf);
            s32 mag = k->speed_x < 0 ? -k->speed_x : k->speed_x;
            if (mag > lim) {
                k->speed_x = k->speed_x < 0 ? -lim : lim;
            } else if (mag <= mul12(0x19a, hf) &&
                       !in->accel && !in->brake) {
                k->speed_x = 0;
            }
            ds12_sync_speed(k);
            scaled_x = mul12r(k->speed_x,
                              FX_ONE - (k->pull_speed >> 3));
            scaled = scaled_x >> 4;
        }
    } else {
    {
        int braking = in->accel && in->brake && k->boost_timer <= 0;
        fx32 normal_accel;
        if (k->drifting)
            normal_accel = par->drift_accel;
        else if (k->speed < 0)
            normal_accel = par->accel + fx_mul(-k->speed, 0x52);
        else if (ratio < FX(0.5f))
            normal_accel = par->accel;
        else if (ratio > par->end_ratio)
            normal_accel = par->end_accel;
        else {
#if DS15_ACCELCURVE
            /* formula DS12 (FX_Div) in units model */
            fx32 v = fx_div(par->accel - par->end_accel,
                            par->end_ratio - FX(0.5f));
            normal_accel = par->accel -
                           fx_mul(v, ratio - FX(0.5f));
#else
            fx32 t = fx_div(ratio - FX(0.5f),
                            par->end_ratio - FX(0.5f));
            normal_accel = par->accel +
                           fx_mul(par->end_accel - par->accel, t);
#endif
        }
        /* Estrela (AdvanceKartForwardSpeedAndAngles da decomp):
         * sem drift, accel fixa 0x4cd mundo = 77 modelo; freio
         * com estrela = -0x4cd. Bullet nao entra (path proprio). */
        {
            int ki = (int)(k - race->karts);
            if (!k->drifting && ki >= 0 && ki < RACE_KARTS &&
                race->items.karts[ki].star_timer > 0)
                normal_accel = 77;
        }
        fx32 accel_val = normal_accel;
        int boost_was = k->boost_timer > 0;
        if (boost_was && DS11_BOOSTDEC) {
            k->boost_timer--;
            if (k->boost_timer > 0)
                accel_val = 256; /* 0x1000>>4 */
            else
                k->boost_is_item = 0;
        } else if (boost_was) {
            accel_val = 256;
        } else if (in->brake && !in->accel) {
            /* (brake below; bullet sobrescreve after) */
            int ki = (int)(k - race->karts);
            accel_val = (ki >= 0 && ki < RACE_KARTS &&
                         race->items.karts[ki].star_timer > 0)
                            ? -77 : -26; /* star -0x4cd>>4 */
        }
        {
            int ki = (int)(k - race->karts);
            if (ki >= 0 && ki < RACE_KARTS &&
                race->items.karts[ki].bullet_timer > 0 &&
                accel_val < 256)
                accel_val = 256; /* bullet: rumo a speed fixed */
        }
        if (k->jump_limit > 0 && (k->airborne || DS11_ORDER) &&
            k->spin_timer <= 0) {
            k->speed += 256; /* KART_DRIVE_JUMP_PAD */
        } else if (k->spin_timer > 0 || k->swing_timer > 0 ||
                   k->airborne) {
        } else if (braking) {
            k->speed = fx_mul(k->speed, 0xfae);
        } else if (in->accel || in->brake || boost_was) {
            k->speed += accel_val;
        } else {
            k->speed = fx_mul(k->speed, par->coast);
#if DS19_SLOPE_FWD
            if (!k->airborne && fx_abs(k->fwd[1]) > 0xcd)
                k->speed -= fx_mul(k->fwd[1], DS15_SLOPE_FACTOR);
#elif DS11_SLOPE
            if (!k->airborne && fx_abs(k->eased_fwd[1]) > DS15_SLOPE_THR)
                k->speed -= fx_mul(k->eased_fwd[1],
                                   DS15_SLOPE_FACTOR);
#endif
        }
    }
#if DS15_SLOPE_ALWAYS
    if (!k->airborne && fx_abs(k->eased_fwd[1]) > DS15_SLOPE_THR &&
        in->accel)
        k->speed -= fx_mul(k->eased_fwd[1], 26);
#endif
    /* LimitKartForwardSpeedAndGetScaled (no ByVelocity): clamp
     * limite x mSpeedLimitHitFactor (+ pull do attractor) */
    {
        fx32 hf = k->hit_factor > 0 ? k->hit_factor : FX_ONE;
        fx32 pull_model = k->pull_speed >> 4;
        fx32 lim = pull_model +
                   fx_mul(k->speed_limit - pull_model, hf);
        if (in->brake && k->speed < 0 && lim > 768) lim = 768;
        if (k->speed > lim) k->speed = lim;
        if (k->speed < -lim) k->speed = -lim;
        if (fx_abs(k->speed) <= fx_mul(26, hf) &&
            !in->accel && !in->brake)
            k->speed = 0;
        scaled = (fx32)(((s64)k->speed *
                         (FX_ONE - (k->pull_speed >> 3))) >> 12);
    }
    /* deflexao de heading do contato (mHeadingAnglePerFrame):
     * decay x0xe66, zera abaixo de 0x14 unidades */
    if (DS12_HEADING) {
        if (k->heading_rate_x != 0) {
            k->heading_rate_x = mul12(k->heading_rate_x, 0xe66);
            if (k->heading_rate_x > -0x14 &&
                k->heading_rate_x < 0x14)
                k->heading_rate_x = 0;
            k->heading_x += k->heading_rate_x;
            ds12_sync_yaw(k);
            k->heading_rate = units_to_rad(k->heading_rate_x);
        }
    } else if (k->heading_rate != 0) {
        k->heading_rate = fx_mul(k->heading_rate, 0xe66);
        if (fx_abs(k->heading_rate) < (DS16_HEADING_THR8 ? 8 : 5))
            k->heading_rate = 0;
        k->yaw = angle_wrap(k->yaw + k->heading_rate);
    }

    }
    /* AdvanceKartRespawnWait (no ByVelocity): shrink da escala,
     * 121o frame = drop no slot e retorna sem mover */
    fx32 respawn_scale = FX_ONE;
    if (DS12_RESPAWN && k->respawn_fall) {
        if (k->respawn_slow_stop && !DS12_PARAMS)
            k->speed = fx_mul(k->speed, 0xe66);
        fx32 lim = k->respawn_water ? 0x19a : 0x666;
        if (k->respawn_vel_scale > lim)
            k->respawn_vel_scale =
                mul12(k->respawn_vel_scale, 0xe66);
        respawn_scale = k->respawn_vel_scale;
        k->respawn_wait++;
        if (k->respawn_wait > 120) {
            if (is_player) race->score_respawns++;
            respawn_drop(race, k);
            return;
        }
    }
    /* ---- construcao of the speed (AdvanceKartByVelocity) ---- */
    float tf[3];
    if (DS11_TILT) {
        float gn[3] = { FXF(k->ground_normal[0]),
                        FXF(k->ground_normal[1]),
                        FXF(k->ground_normal[2]) };
        float gl = v3_len_f(gn);
        if (gl < 0.5f) { gn[0] = 0; gn[1] = 1; gn[2] = 0; gl = 1; }
        gn[0] /= gl; gn[1] /= gl; gn[2] /= gl;
        float fw[3] = { FXF(k->fwd[0]), FXF(k->fwd[1]), FXF(k->fwd[2]) };
        if (!k->airborne) {
            /* turnedForward = forward girado pelo mTurnAngle em
             * torno da normal do chao; painel kind19 gira +0x5d0
             * em torno do row0 (boostMatrix) */
            float ang = DS11_TURNEDVEL ? -FXF(k->turn_angle) : 0.0f;
            float ca = cosf(ang), sa = sinf(ang), cr[3];
            v3_cross_f(gn, fw, cr);
            float d = v3_dot_f(gn, fw);
            for (int a = 0; a < 3; a++)
                tf[a] = fw[a] * ca + cr[a] * sa + gn[a] * d * (1 - ca);
#if DS11_BOOSTROT
            if (group == 11) {
                float ax[3] = { FXF(k->rot_row[0][0]),
                                FXF(k->rot_row[0][1]),
                                FXF(k->rot_row[0][2]) };
                float ba = 0x5d0 * 6.2831853f / 65536.0f;
                float bca = cosf(ba), bsa = sinf(ba), bcr[3];
                v3_cross_f(ax, tf, bcr);
                float bd = v3_dot_f(ax, tf);
                float in_tf[3] = { tf[0], tf[1], tf[2] };
                for (int a = 0; a < 3; a++)
                    tf[a] = in_tf[a] * bca + bcr[a] * bsa +
                            ax[a] * bd * (1 - bca);
            }
#endif
            float dot = v3_dot_f(gn, tf);
            float tang[3] = { tf[0] - gn[0] * dot, tf[1] - gn[1] * dot,
                              tf[2] - gn[2] * dot };
            k->ground_factor = FX(v3_len_f(tang));
        } else {
            tf[0] = fw[0]; tf[1] = fw[1]; tf[2] = fw[2];
            float dot = v3_dot_f(fw, gn);
            k->ground_factor = dot < 0 ? FX_ONE - FX(dot) : FX_ONE;
        }
    } else {
        float nx = FXF(k->ground_normal[0]);
        float ny = FXF(k->ground_normal[1]);
        float nz = FXF(k->ground_normal[2]);
        float nl = sqrtf(nx * nx + ny * ny + nz * nz);
        if (nl < 0.5f || k->airborne) { nx = 0; ny = 1; nz = 0; nl = 1; }
        nx /= nl; ny /= nl; nz /= nl;
        float fhx = -sinf(FXF(k->yaw)), fhz = -cosf(FXF(k->yaw));
        float dot = fhx * nx + fhz * nz;
        float fxv = fhx - nx * dot, fyv = -ny * dot, fzv = fhz - nz * dot;
        float fl = sqrtf(fxv * fxv + fyv * fyv + fzv * fzv);
        if (fl < 0.001f) { fxv = fhx; fyv = 0; fzv = fhz; fl = 1; }
        fxv /= fl; fyv /= fl; fzv /= fl;
        float ang = -FXF(k->turn_angle);
        float ca = cosf(ang), sa = sinf(ang);
        float cx = ny * fzv - nz * fyv;
        float cy = nz * fxv - nx * fzv;
        float cz = nx * fyv - ny * fxv;
        float d = nx * fxv + ny * fyv + nz * fzv;
        tf[0] = fxv * ca + cx * sa + nx * d * (1 - ca);
        tf[1] = fyv * ca + cy * sa + ny * d * (1 - ca);
        tf[2] = fzv * ca + cz * sa + nz * d * (1 - ca);
    }
    for (int a = 0; a < 3; a++) k->turned_fwd[a] = FX(tf[a]);
    if (k->eased_fwd[0] == 0 && k->eased_fwd[2] == 0) {
        k->eased_fwd[0] = FX(tf[0]); k->eased_fwd[1] = FX(tf[1]);
        k->eased_fwd[2] = FX(tf[2]);
    }
#if DS15_EASED_AIR
    if (1) {
#else
    if (!k->airborne || k->was_contact) {
#endif
        fx32 ease = DS12_SURFACE_TIMING ? k->ease_factor
                                        : par->ease[group];
        for (int a = 0; a < 3; a++)
            k->eased_fwd[a] += fx_mul(FX(tf[a]) - k->eased_fwd[a], ease);
        if (!DS17_EASED_Y_EASE)
            k->eased_fwd[1] = FX(tf[1]); /* Y direto, original */
#if DS15_EASED_NORM
        {
            float ex = FXF(k->eased_fwd[0]), ey = FXF(k->eased_fwd[1]);
            float ez = FXF(k->eased_fwd[2]);
            float el = sqrtf(ex * ex + ey * ey + ez * ez);
            if (el > 0.001f)
                for (int a = 0; a < 3; a++)
                    k->eased_fwd[a] = FX(FXF(k->eased_fwd[a]) / el);
        }
#endif
    }
    for (int a = 0; a < 3; a++)
        k->signed_turned_fwd[a] = scaled >= 0 ? k->turned_fwd[a]
                                              : -k->turned_fwd[a];
    if (DS12_PARAMS) {
        /* ReduceKartSpeedByTurnRatio: scaled>0x3000, without drift,
         * no floor */
        if (!k->drifting && !k->airborne && scaled_x > 0x3000) {
            s32 reduction = mul12(scaled_x, 0x1ec);
            scaled_x -= mul12(reduction, fx_abs(k->turn_ratio));
            scaled = scaled_x >> 4;
        }
    } else if (!k->drifting && !k->airborne && scaled > 768) {
        fx32 reduction = fx_mul(scaled, 0x1ec);
        scaled -= fx_mul(reduction, fx_abs(k->turn_ratio));
    }
    if (DS12_RESPAWN && k->respawn_landing &&
        k->sink_frames <= 0x41) {
        k->sink_frames++;
        k->pos[1] -= 26; /* sink -0x19a mundo/f, without gravidade */
    } else if (!(DS12_RESPAWN && k->respawn_water)) {
        if (DS17_HOP_GRAV_SKIP && hop_started) {
        } else if (DS12_VERTICAL || DS15_GRAV_FRAC) {
            k->vert_x -= 0x2b9;
            k->vel[1] = k->vert_x >> 4;
        } else
            k->vel[1] -= DS17_GRAV; /* gravidade 0x2b9>>4 */
    }
    fx32 vy = k->vel[1];
#if !DS11_SPHERE
    /* attractor old (no motion) */
    if (!k->airborne && k->surface_kind == 17 && rd->obji_x) {
        for (int i = 0; i < rd->obji_count; i++) {
            if (rd->obji[i].id != 2) continue;
            if (rd->obji_x[i].settings[0] != k->surface_variant)
                continue;
            int si = race->cc == 50 ? 1 : race->cc == 100 ? 2 : 3;
            s32 limit = rd->obji_x[i].settings[si] * 150;
            s32 step = 0x333;
            if (kind == KART_BOT) { limit >>= 1; step >>= 1; }
            float ox = FXF(rd->obji[i].pos[0] - k->pos[0]);
            float oy = FXF(rd->obji[i].pos[1] - k->pos[1]);
            float oz = FXF(rd->obji[i].pos[2] - k->pos[2]);
            float nx = FXF(k->ground_normal[0]);
            float ny = FXF(k->ground_normal[1]);
            float nz = FXF(k->ground_normal[2]);
            float nl = sqrtf(nx * nx + ny * ny + nz * nz);
            if (nl < 0.5f) { nx = 0; ny = 1; nz = 0; nl = 1; }
            nx /= nl; ny /= nl; nz /= nl;
            float dot = ox * nx + oy * ny + oz * nz;
            ox -= nx * dot; oy -= ny * dot; oz -= nz * dot;
            float ol = sqrtf(ox * ox + oy * oy + oz * oz);
            if (ol > 0.001f) {
                k->pull_dir[0] = FX(ox / ol);
                k->pull_dir[1] = FX(oy / ol);
                k->pull_dir[2] = FX(oz / ol);
            }
            k->pull_speed += step;
            if (k->pull_speed > limit) k->pull_speed = limit;
            break;
        }
    }
    k->pull_speed = fx_mul(k->pull_speed, 0xf33);
    if (k->pull_speed < 0x29 && k->pull_speed > -0x29)
        k->pull_speed = 0;
#endif
    /* velocity = eased x scaled + push + prevPrevHit + pointMotion
     * + attractor; y soma mVerticalSpeed */
    fx32 vel_y_total;
    s32 vel_y_total_x = 0; /* phase 13: idem in fx12 world */
    if (DS13_SUBPIXEL) {
        /* mVelocity fx12 mundo: mul12(eased, scaled mundo) +
         * push/prevPrevHit/pointMotion (modelo<<4) + pull
         * mul12(dir, pull_speed mundo). Legados = >>4. */
        s32 scaled_w = DS12_PARAMS ? scaled_x : (scaled * (1 << 4));
        for (int a = 0; a < 3; a++)
            k->vel_x[a] = mul12(k->eased_fwd[a], scaled_w) +
                ((k->push_vel[a] + k->hit_vel_prev2[a] +
                  k->point_motion[a]) * (1 << 4)) +
                mul12(k->pull_dir[a], k->pull_speed);
        k->vel_x[1] += (vy * (1 << 4));
        if (DS11_TILT && k->vel_scale != FX_ONE)
            for (int a = 0; a < 3; a++)
                k->vel_x[a] = mul12(k->vel_x[a], k->vel_scale);
        if (respawn_scale != FX_ONE)
            for (int a = 0; a < 3; a++)
                k->vel_x[a] = mul12(k->vel_x[a], respawn_scale);
        if (k->airborne && k->air_frames > 5 &&
            k->vel_x[1] < -0x6000)
            k->vel_x[1] = -0x6000;
        float vx = k->vel_x[0] / 65536.0f;
        float vyv = k->vel_x[1] / 65536.0f;
        float vz = k->vel_x[2] / 65536.0f;
        float len = sqrtf(vx * vx + vyv * vyv + vz * vz);
        if (len > 0.0001f) {
            k->vel_dir[0] = FX(vx / len);
            k->vel_dir[1] = FX(vyv / len);
            k->vel_dir[2] = FX(vz / len);
        }
        if (len > FXF(3328)) { /* corte 0xd000 world, 3D */
            float s = FXF(3328) / len;
            for (int a = 0; a < 3; a++)
                k->vel_x[a] = (s32)(k->vel_x[a] * s);
            vx *= s; vyv *= s; vz *= s;
            len = FXF(3328);
        }
        k->vel_len = FX(len);
        if (len > 0.001f)
            k->move_yaw = FX(atan2f(-vx, -vz));
        k->vel[0] = k->vel_x[0] >> 4;
        k->vel[2] = k->vel_x[2] >> 4;
        k->vel[1] = vy;
        vel_y_total_x = k->vel_x[1];
        vel_y_total = vel_y_total_x >> 4;
    } else {
        fx32 pull_model = k->pull_speed >> 4;
        /* DS12: velocidade mundo = mul(eased, scaled_x), modelo
         * e' mundo>>4 (sem truncar scaled antes) */
        fx32 evx = DS12_PARAMS ? (mul12(k->eased_fwd[0], scaled_x) >> 4)
                               : fx_mul(k->eased_fwd[0], scaled);
        fx32 evz = DS12_PARAMS ? (mul12(k->eased_fwd[2], scaled_x) >> 4)
                               : fx_mul(k->eased_fwd[2], scaled);
        fx32 evy = DS12_PARAMS ? (mul12(k->eased_fwd[1], scaled_x) >> 4)
                               : fx_mul(k->eased_fwd[1], scaled);
        k->vel[0] = evx +
                    k->push_vel[0] +
#if DS15_HITVEL_Q1
                    k->hit_vel_prev[0] +
#else
                    k->hit_vel_prev2[0] +
#endif
                    k->point_motion[0] +
                    fx_mul(k->pull_dir[0], pull_model);
        k->vel[2] = evz +
                    k->push_vel[2] +
#if DS15_HITVEL_Q1
                    k->hit_vel_prev[2] +
#else
                    k->hit_vel_prev2[2] +
#endif
                    k->point_motion[2] +
                    fx_mul(k->pull_dir[2], pull_model);
        vel_y_total = evy + vy +
                      k->push_vel[1] +
#if DS15_HITVEL_Q1
                      k->hit_vel_prev[1] +
#else
                      k->hit_vel_prev2[1] +
#endif
                      k->point_motion[1] +
                      fx_mul(k->pull_dir[1], pull_model);
        if (DS11_TILT && k->vel_scale != FX_ONE) {
            k->vel[0] = fx_mul(k->vel[0], k->vel_scale);
            k->vel[2] = fx_mul(k->vel[2], k->vel_scale);
            vel_y_total = fx_mul(vel_y_total, k->vel_scale);
        }
        if (respawn_scale != FX_ONE) {
            k->vel[0] = fx_mul(k->vel[0], respawn_scale);
            k->vel[2] = fx_mul(k->vel[2], respawn_scale);
            vel_y_total = fx_mul(vel_y_total, respawn_scale);
        }
        if (k->airborne && k->air_frames > 5) {
            if (vel_y_total < -1536) vel_y_total = -1536; /* -0x6000 */
        }
        k->vel[1] = vy;
        float vx = FXF(k->vel[0]), vz = FXF(k->vel[2]);
        float vyv = FXF(vel_y_total);
        float len = sqrtf(vx * vx + vyv * vyv + vz * vz);
        if (len > 0.0001f) {
            k->vel_dir[0] = FX(vx / len);
            k->vel_dir[1] = FX(vyv / len);
            k->vel_dir[2] = FX(vz / len);
        }
        if (len > FXF(3328)) { /* corte 0xd000 world, 3D */
            float s = FXF(3328) / len;
            k->vel[0] = FX(vx * s); k->vel[2] = FX(vz * s);
            vel_y_total = FX(vyv * s);
            len = FXF(3328);
        }
        k->vel_len = FX(len);
        if (len > 0.001f)
            k->move_yaw = FX(atan2f(-vx, -vz));
    }
    /* decay do bounce after mover (here: after construir a vel.) */
    {
        fx32 decay = k->airborne ? 0xfae : 0xee1;
        for (int a = 0; a < 3; a++)
            k->hit_vel[a] = fx_mul(k->hit_vel[a], decay);
        s64 sq = (s64)k->hit_vel[0] * k->hit_vel[0] +
                 (s64)k->hit_vel[1] * k->hit_vel[1] +
                 (s64)k->hit_vel[2] * k->hit_vel[2];
        if (sq < 164) /* 0xa429 world -> model fx */
            k->hit_vel[0] = k->hit_vel[1] = k->hit_vel[2] = 0;
    }

    fx32 prev_x = k->prev_pos[0], prev_z = k->prev_pos[2];
    k->contact_touch = 0;
    k->hit_factor = FX_ONE; /* clamp already usou; contact redefine */
#if DS11_SPHERE
    /* moves a time (without subpassos): a sphere agregada resolve */
    if (DS13_SUBPIXEL) {
        for (int a = 0; a < 3; a++) {
            k->pos_x[a] += k->vel_x[a];
            k->pos[a] = k->pos_x[a] >> 4;
        }
    } else {
        k->pos[0] += k->vel[0];
        k->pos[2] += k->vel[2];
        k->pos[1] += vel_y_total;
    }
#else
    if (DS13_SUBPIXEL) {
        /* integra pos_x em subpassos sem perder o resto da
         * divisao (vel/sub truncado perdia ate sub-1 fx/frame);
         * push de parede ja entra em pos_x (collide_walls) */
        float step = fmaxf(fabsf(k->vel_x[0] / 65536.0f),
                           fabsf(k->vel_x[2] / 65536.0f));
        int sub = (int)(step / 0.12f) + 1;
        if (sub > 8) sub = 8;
        s32 base0 = k->vel_x[0] / sub, base2 = k->vel_x[2] / sub;
        s32 rem0 = k->vel_x[0] - base0 * sub;
        s32 rem2 = k->vel_x[2] - base2 * sub;
        for (int i = 0; i < sub; i++) {
            k->pos_x[0] += base0 + (i < (rem0 < 0 ? -rem0 : rem0)
                                    ? (rem0 < 0 ? -1 : 1) : 0);
            k->pos_x[2] += base2 + (i < (rem2 < 0 ? -rem2 : rem2)
                                    ? (rem2 < 0 ? -1 : 1) : 0);
            k->pos[0] = k->pos_x[0] >> 4;
            k->pos[2] = k->pos_x[2] >> 4;
            collide_walls(rd, k, par->radius, par_x->radius);
        }
        k->pos_x[1] += vel_y_total_x;
        k->pos[1] = k->pos_x[1] >> 4;
    } else {
        float step = fmaxf(fabsf(FXF(k->vel[0])), fabsf(FXF(k->vel[2])));
        int sub = (int)(step / (DS15_SUBSTEP_X100 / 100.0f)) + 1;
        if (sub > 8) sub = 8;
        fx32 rem0 = DS17_SUBSTEP_REM ? k->vel[0] % sub : 0;
        fx32 rem2 = DS17_SUBSTEP_REM ? k->vel[2] % sub : 0;
        for (int i = 0; i < sub; i++) {
            k->pos[0] += k->vel[0] / sub +
                (i < (rem0 < 0 ? -rem0 : rem0)
                     ? (rem0 < 0 ? -1 : 1) : 0);
            k->pos[2] += k->vel[2] / sub +
                (i < (rem2 < 0 ? -rem2 : rem2)
                     ? (rem2 < 0 ? -1 : 1) : 0);
            collide_walls(rd, k, par->radius, par_x->radius);
        }
        k->pos[1] += vel_y_total;
    }
#endif

    int need_respawn = 0;
#if DS11_SPHERE
    /* ---- collision with a track (CollideKartWithCourse) ---- */
    {
        SphereHit h;
        if (DS13_PRISM)
            collide_prism_course(rd, k, par_x->radius, &h);
        else
            collide_sphere_course(rd, k, par->radius, &h);
        int was_airborne = k->airborne;
        int prev_air_frames = k->air_frames;
        float ground_n[3] = { FXF(k->ground_normal[0]),
                              FXF(k->ground_normal[1]),
                              FXF(k->ground_normal[2]) };
        int ground_hit = 0;
        k->boost_floor = 0;
        if (h.any) {
            if (DS13_SUBPIXEL && k->pos_x_sync) {
                for (int a = 0; a < 3; a++) {
                    k->pos_x[a] += (s32)(h.push[a] * 65536.0f);
                    k->pos[a] = k->pos_x[a] >> 4;
                }
            } else {
                for (int a = 0; a < 3; a++) k->pos[a] += FX(h.push[a]);
            }
            /* AdvanceKartPointMotion */
            if (h.bits & 0x1e34efu) k->point_motion[1] = 0;
            if (h.point_motion[0] != 0.0f ||
                h.point_motion[1] != 0.0f ||
                h.point_motion[2] != 0.0f) {
                float diff[3];
                for (int a = 0; a < 3; a++)
                    diff[a] = h.point_motion[a] -
                              FXF(k->point_motion[a]);
                if (v3_len_f(diff) < 0.061f) {
                    for (int a = 0; a < 3; a++)
                        k->point_motion[a] = FX(h.point_motion[a]);
                } else {
                    for (int a = 0; a < 3; a++)
                        k->point_motion[a] += FX(diff[a] * 0.1f);
                }
                k->vel[1] += k->point_motion[1];
                k->point_motion[1] = 0;
            } else {
                k->point_motion[0] = fx_mul(k->point_motion[0], 0xf33);
                k->point_motion[1] = fx_mul(k->point_motion[1], 0xe66);
                k->point_motion[2] = fx_mul(k->point_motion[2], 0xf33);
                s64 sq = (s64)k->point_motion[0] * k->point_motion[0] +
                         (s64)k->point_motion[1] * k->point_motion[1] +
                         (s64)k->point_motion[2] * k->point_motion[2];
                if (sq < 164)
                    k->point_motion[0] = k->point_motion[1] =
                        k->point_motion[2] = 0;
            }
            /* contact of wall kinds 8/9/21 (ApplyKartCourseContact) */
            if (h.bits & 0x200300u) {
                float n[3] = { h.second_normal[0], h.second_normal[1],
                               h.second_normal[2] };
                float nl = v3_len_f(n);
                if (nl > 0.001f) {
                    n[0] /= nl; n[1] /= nl; n[2] /= nl;
                }
                int hit_value = sphere_pick(&h, 0x214300u);
                int ckind = (hit_value >> 8) & 0x1f;
                int cvariant = (hit_value >> 5) & 7;
                fx32 base_hf = (h.bits & 0x200000u) ? FX_ONE : 0xccd;
                k->contact_touch = 1;
                k->contact_kind = ckind;
                k->contact_variant = cvariant;
                for (int a = 0; a < 3; a++)
                    k->contact_normal[a] = FX(n[a]);
                float nxz = sqrtf(n[0] * n[0] + n[2] * n[2]);
                if (nxz > 0.001f) {
                    k->contact_nx = FX(n[0] / nxz);
                    k->contact_nz = FX(n[2] / nxz);
                }
                /* hitFactor = base x clamp(dot(signedTurned,n)+1) */
                float st[3] = { FXF(k->signed_turned_fwd[0]),
                                FXF(k->signed_turned_fwd[1]),
                                FXF(k->signed_turned_fwd[2]) };
                fx32 ff = FX(v3_dot_f(st, n)) + FX_ONE;
                if (ff > FX_ONE) ff = FX_ONE;
                if (ff < 0x29) ff = 0x29;
                if (DS11_HITFACTOR)
                    k->hit_factor = fx_mul(base_hf, ff);
                /* projeta bounce current e previous outside of the normal */
                for (int q = 0; q < 2; q++) {
                    fx32 *hv = q ? k->hit_vel_prev : k->hit_vel;
                    fx32 hd = fx_mul(hv[0], FX(n[0])) +
                              fx_mul(hv[1], FX(n[1])) +
                              fx_mul(hv[2], FX(n[2]));
                    hv[0] -= fx_mul(FX(n[0]), hd);
                    hv[1] -= fx_mul(FX(n[1]), hd);
                    hv[2] -= fx_mul(FX(n[2]), hd);
                }
                float pm_dot = FXF(k->point_motion[0]) * n[0] +
                               FXF(k->point_motion[1]) * n[1] +
                               FXF(k->point_motion[2]) * n[2];
                if (pm_dot < -0.5f)
                    k->point_motion[0] = k->point_motion[1] =
                        k->point_motion[2] = 0;
                if (!k->was_contact) {
                    float r2[3] = { FXF(k->rot_row[2][0]),
                                    FXF(k->rot_row[2][1]),
                                    FXF(k->rot_row[2][2]) };
                    float fwd_dot = v3_dot_f(r2, n);
                    if (!DS17_CONTACT_KEEP_CHARGE &&
                        (!DS17_CONTACT_CHARGE_HEADON || fwd_dot > 0.0f))
                        k->drift_charge = 0;
                    k->heading_rate = 0; k->heading_rate_x = 0;
                    k->coll_cooldown = 20;
                    if (k->vel_len > 384) { /* 0x1800 world */
                        k->events |= RACE_EV_COLLISION;
                        if (k->boost_timer <= 0 && base_hf != FX_ONE) {
                            float vel3[3] = { FXF(k->vel[0]),
                                              FXF(vel_y_total),
                                              FXF(k->vel[2]) };
                            float into = v3_dot_f(vel3, n);
                            if (into != 0.0f) {
                                float b = -0.3f * into; /* 0x4cd */
                                k->hit_vel[0] = FX(n[0] * b);
                                k->hit_vel[2] = FX(n[2] * b);
                                k->hit_vel[1] = 0;
                                k->vel[1] += FX(n[1] * b);
                            }
                        }
                    }
                    if (fwd_dot > 0.0f) {
                        k->hit_factor = 0x4cd;
                        if (k->surface_group != 8 &&
                            k->surface_group != 11) {
                            k->boost_timer = 0; k->boost_is_item = 0;
                        }
                        if (k->vel_len > 512 && base_hf != FX_ONE) {
                            s32 units = (((k->vel_len * (1 << 4))) >> 12) * 100;
                            if (DS12_HEADING) {
                                if (k->turn_angle_x < 0)
                                    units = -units;
                            } else if (k->turn_angle > 0)
                                units = -units;
                            k->heading_rate_x = units;
                            k->heading_rate =
                                (fx32)(units * 25736 / 65536);
                        }
                    } else if (k->vel_len > 512 &&
                               base_hf != FX_ONE) {
                        fx32 factor = FX_ONE - ff;
                        if (k->vel_len > 384 && factor > 0x19a) {
                            s32 units = (s32)((((s64)((k->vel_len * (1 << 4))) *
                                                factor) >> 12) >> 12) * 30;
                            float cr[3];
                            v3_cross_f(st, n, cr);
                            float r1[3] = { FXF(k->rot_row[1][0]),
                                            FXF(k->rot_row[1][1]),
                                            FXF(k->rot_row[1][2]) };
                            if (v3_dot_f(cr, r1) < 0.0f) units = -units;
                            k->heading_rate_x = units;
                            k->heading_rate =
                                (fx32)(units * 25736 / 65536);
                        }
                    }
                    if (!DS17_CONTACT_KEEP_TURNANGLE &&
                        (!DS17_CONTACT_TA_HEADON || fwd_dot > 0.0f)) {
                        k->turn_angle = 0; k->turn_angle_x = 0;
                    }
                }
                k->was_contact = 1;
                k->course_hit_timer = 3;
                /* push velocity (lowestOffset far + attr bit1) */
                float low_h = sqrtf(h.lowest[0] * h.lowest[0] +
                                    h.lowest[2] * h.lowest[2]);
                if ((h.bits & 0x2000000u) && low_h > 0.061f) {
                    float ll = v3_len_f(h.lowest);
                    if (ll > 0.001f) {
                        float sc = -0.03125f / ll; /* 0x802 world */
                        k->push_vel[0] = FX(h.lowest[0] * sc);
                        k->push_vel[2] = FX(h.lowest[2] * sc);
                        k->push_vel[1] = -26; /* -0x19a>>4 */
                    }
                } else {
                    k->push_vel[0] = k->push_vel[1] = k->push_vel[2] = 0;
                }
            } else {
                k->was_contact = 0;
                if (k->course_hit_timer > 0) k->course_hit_timer--;
            }
            /* floor (masked ground bits + normal valid) */
            float nlen2 = v3_dot_f(h.normal, h.normal);
            if ((h.bits & 0x1e34efu) && nlen2 >= 0.001f) {
                ground_hit = 1;
                ground_n[0] = h.normal[0]; ground_n[1] = h.normal[1];
                ground_n[2] = h.normal[2];
                float gl = sqrtf(nlen2);
                ground_n[0] /= gl; ground_n[1] /= gl; ground_n[2] /= gl;
                k->jump_limit = 0;
                /* RefreshKartSurface */
                int hit_value = sphere_pick(&h, 0x1e34efu);
                int skind = (hit_value >> 8) & 0x1f;
                int svariant = (hit_value >> 5) & 7;
                static const int kind_group[22] = {
                    0,5,2,3,0,4,6,8,0,0,0,0,8,0,0,9,0,10,8,11,0,0
                };
                int sgroup = skind < 22 ? kind_group[skind] : 0;
                int prev_group = k->surface_group;
                k->surface_kind = skind;
                k->surface_variant = svariant;
                k->surface_group = sgroup;
                k->surface = (sgroup >= 2 && sgroup <= 7) ? 1 : 0;
                if (DS12_SURFACE_TIMING) {
                    refresh_surface(k, rd, par, sgroup, skind);
                } else {
                    fx32 target = par->surf_factor[sgroup];
                    if (target < FX_ONE) {
                        fx32 cf = (k->char_row >= 0 &&
                                   k->char_row < rd->char_count)
                                  ? rd->char_surf[k->char_row]
                                  : rd->char_surf_factor;
                        target = fx_mul(target, cf);
                    }
                    if (target >= k->surf_factor_state)
                        k->surf_factor_state = target;
                    else
                        k->surf_factor_state +=
                            fx_mul(target - k->surf_factor_state,
                                   FX(0.30f));
                }
                if (!DS12_SURFACE_TIMING &&
                    (skind == 7 || skind == 18 || skind == 19)) {
                    (void)prev_group;
                    boost_start_k(race, k, 60, 1);
                    if (skind == 18) k->boost_floor = 1;
                }
                if (skind == 12) {
                    static const fx32 jvy[5] = {0x180, 0x200, 0x300,
                                                0x80, 0x400};
                    static const fx32 jlim[5] = {0x700, 0x640, 0x400,
                                                 0x680, 0x3c0};
                    int var = svariant > 4 ? 0 : svariant;
                    k->vel[1] = jvy[var];
                    k->jump_limit = jlim[var];
                    k->events |= RACE_EV_BOOST;
                }
                if (skind == 15 && rd->ktpc_count > 0) {
                    if (rd->cpoi_count > 0) {
                        k->cannon = 1;
                    } else {
                        for (int i = 0; i < rd->ktpc_count; i++) {
                            if (rd->ktpc[i].key != (u16)svariant)
                                continue;
                            k->pos[0] = rd->ktpc[i].pos[0];
                            k->pos[1] = rd->ktpc[i].pos[1];
                            k->pos[2] = rd->ktpc[i].pos[2];
                            k->yaw = k->move_yaw = angle_wrap((fx32)(
                                ((s64)(rd->ktpc[i].rot_deg[1] +
                                       FX(180.0f)) * 25736) / 1474560));
                            k->speed = 1280;
                            k->vel[1] = 768;
                            k->eased_fwd[0] = -fx_sin(k->yaw);
                            k->eased_fwd[1] = 0;
                            k->eased_fwd[2] = -fx_cos(k->yaw);
                            break;
                        }
                    }
                }
                k->attractor_on = skind == 17;
                /* AdvanceKartQuaternionBlendFactor */
                {
                    float old_n[3] = { FXF(k->ground_normal[0]),
                                       FXF(k->ground_normal[1]),
                                       FXF(k->ground_normal[2]) };
                    float dot = v3_dot_f(old_n, ground_n);
                    fx32 max_factor = sgroup == 11 ? 0x4cd : 0x1ec;
                    if (dot < 0.0f) dot = 0.0f;
                    if (dot >= 0.9f) { /* 0xe66 */
                        if (k->quat_blend < max_factor) {
                            k->quat_blend += 0x14;
                            if (k->quat_blend > max_factor)
                                k->quat_blend = max_factor;
                        }
                    } else {
                        k->quat_blend = fx_mul(max_factor, ratio);
                    }
                }
                if (k->vel[1] < 0 && skind != 12) {
                    if (DS12_VERTICAL) {
                        k->vert_x = skind == 19 ? -0x2b9 : -0xd9d;
                        k->vel[1] = k->vert_x >> 4;
                    } else
                        k->vel[1] = sgroup == 11 ? -DS17_VRESET19 : -DS17_VRESET;
                }
                /* ApplyKartLanding */
                if (was_airborne) {
                    if (k->landing_timer <= 0) {
                    }
                    k->landing_timer = 7;
                    float vel3[3] = { FXF(k->vel[0]), FXF(vel_y_total),
                                      FXF(k->vel[2]) };
                    if (vel_y_total < 0 &&
                        (prev_air_frames > 25 ||
                         FXF(k->ground_y - k->pos[1]) > 1.875f)) {
                        float dot = v3_dot_f(ground_n, vel3);
                        float nv[3] = { ground_n[0] * dot,
                                        ground_n[1] * dot,
                                        ground_n[2] * dot };
                        if (v3_len_f(nv) > FXF(512)) {
                            fx32 cap = fx_mul(k->surf_factor_state,
                                              384); /* 0x1800>>4 */
                            fx32 bounce = fx_mul(fx_abs(FX(nv[1])),
                                                 0x99a);
                            if (bounce > cap) bounce = cap;
                            k->vel[1] = bounce;
                        }
                    }
                    if (prev_air_frames > 20) {
                        float r2[3] = { FXF(k->rot_row[2][0]),
                                        FXF(k->rot_row[2][1]),
                                        FXF(k->rot_row[2][2]) };
                        float dot = v3_dot_f(r2, ground_n);
                        if (dot < 0.0f && k->air_tilt_angle > 0x3e8)
                            k->speed = fx_mul(k->speed,
                                              FX_ONE + FX(dot));
                    }
                }
                k->airborne = 0;
                k->air_frames = 0;
                k->air_tilt_angle = 0;
                k->ground_y = k->pos[1];
                /* push velocity final (ramo do floor) */
                if (k->speed != 0) {
                    float low_h = sqrtf(h.lowest[0] * h.lowest[0] +
                                        h.lowest[2] * h.lowest[2]);
                    if ((h.bits & 0x2000000u) && low_h > 0.061f) {
                        float ll = v3_len_f(h.lowest);
                        if (ll > 0.001f) {
                            float sc = -0.03125f / ll;
                            k->push_vel[0] = FX(h.lowest[0] * sc);
                            k->push_vel[2] = FX(h.lowest[2] * sc);
                            k->push_vel[1] = -26;
                        }
                    } else {
                        k->push_vel[0] = k->push_vel[1] =
                            k->push_vel[2] = 0;
                    }
                }
            } else {
                k->airborne = 1; k->surface = 2;
                k->surface_group = -1;
                k->air_frames++;
            }
        } else {
            k->was_contact = 0;
            k->airborne = 1; k->surface = 2;
            k->surface_group = -1;
            k->air_frames++;
        }
        if (k->landing_timer > 0) k->landing_timer--;
        /* attractor (ApplyKartAttractorPull + decay) */
        if (k->attractor_on && rd->obji_x) {
            for (int i = 0; i < rd->obji_count; i++) {
                if (rd->obji[i].id != 2) continue;
                if (rd->obji_x[i].settings[0] != k->surface_variant)
                    continue;
                int si = race->cc == 50 ? 1 : race->cc == 100 ? 2 : 3;
                s32 limit = rd->obji_x[i].settings[si] * 150;
                s32 step = 0x333;
                if (kind == KART_BOT) { limit >>= 1; step >>= 1; }
                if (k->pull_speed == 0) {
                    float ox = FXF(rd->obji[i].pos[0] - k->pos[0]);
                    float oy = FXF(rd->obji[i].pos[1] - k->pos[1]);
                    float oz = FXF(rd->obji[i].pos[2] - k->pos[2]);
                    float dot = ox * ground_n[0] + oy * ground_n[1] +
                                oz * ground_n[2];
                    ox -= ground_n[0] * dot; oy -= ground_n[1] * dot;
                    oz -= ground_n[2] * dot;
                    float ol = sqrtf(ox * ox + oy * oy + oz * oz);
                    if (ol > 0.001f) {
                        k->pull_dir[0] = FX(ox / ol);
                        k->pull_dir[1] = FX(oy / ol);
                        k->pull_dir[2] = FX(oz / ol);
                    }
                }
                k->pull_speed += step;
                if (k->pull_speed > limit) k->pull_speed = limit;
                break;
            }
        }
        k->pull_speed = fx_mul(k->pull_speed, 0xf33);
        if (k->pull_speed < 0x29 && k->pull_speed > -0x29)
            k->pull_speed = 0;
        if (DS12_RESPAWN) {
            if (ground_hit) k->respawn_landing = 0;
            if (h.bits & 0xc00u) {
                int rv = sphere_pick(&h, 0xc00u);
                respawn_start(race, k, (rv >> 8) & 0x1f,
                              (rv >> 5) & 7);
            } else if (k->pos[1] < 0) {
                respawn_start(race, k, 0, 0);
            }
        } else if (!ground_hit &&
                   (k->pos[1] < k->ground_y - FX(8.0f) ||
                    k->air_frames > 150))
            need_respawn = 1;
        if (need_respawn && is_player) race->score_respawns++;
        if (need_respawn) {
            respawn_drop_solid(race, k, kind == KART_GHOST);
            prev_x = k->pos[0]; prev_z = k->pos[2];
            ground_n[0] = 0; ground_n[1] = 1; ground_n[2] = 0;
            need_respawn = 0;
        }
        /* orientacao + draw state; groundNormal atualiza after */
        ds_orientation(k, ground_n);
        if (ground_hit && !need_respawn) {
            k->ground_normal[0] = FX(ground_n[0]);
            k->ground_normal[1] = FX(ground_n[1]);
            k->ground_normal[2] = FX(ground_n[2]);
        }
    }
#else
    /* ---- path old: snap of floor + contact XZ ---- */
    {
        fx32 gy; int surf = 0;
        s32 gy_x = 0;
        int ground_found;
        if (DS13_SUBPIXEL && DS13_GROUND) {
            ground_found = race_ground_x(rd, k->pos_x[0], k->pos_x[2],
                                         k->pos_x[1], &gy_x, &surf);
            gy = gy_x >> 4;
        } else {
            /* colisao-fix: variante proximidade (deck acima nao
             * rouba o snap do piso de baixo) */
            ground_found = race_ground_impl(rd, k->pos[0], k->pos[2],
                                            k->pos[1], &gy, &surf,
                                            /* lado do loop pelo sinal
                                             * gn_horizontal.vel: <0
                                             * subindo/entrada, >0
                                             * descendo/saida */
                                            (k->surface_kind == 19 ||
                                             k->ground_normal[1] <
                                                 FX_ONE / 2)
                                                ? ((s64)k->ground_normal[0] *
                                                       k->vel[0] +
                                                   (s64)k->ground_normal[2] *
                                                       k->vel[2] > 0
                                                       ? 2 : 3)
                                                : 1);
            gy_x = (gy * (1 << 4));
        }
        /* colisao-fix: adesao ingreme (loop) antes do snap XZ.
         * Gate: ja em kind19, ja inclinado (normal.y<0,5) ou o
         * tri XZ de agora e kind19. Contato = mesmo bookkeeping
         * do snap (airborne=0, normal do tri mais fundo, vel.y
         * resetado igual), + quat_blend sobe ate 0x4cd (painel)
         * p/ a orientacao acompanhar a normal girando. */
        SteepHit steep = {0, 0, 0, 0, {0, 4096, 0}};
        int steep_gate = !k->hopping && !k->respawn_fall &&
            (k->surface_kind == 19 ||
             k->ground_normal[1] < FX_ONE / 2 ||
             (ground_found && last_ground_kind == 19));
        if (steep_gate &&
            steep_ground_contact(rd, k, par->radius, &steep)) {
            if (k->vel[1] < 0) {
                if (DS12_VERTICAL || DS15_GRAV_FRAC) {
                    k->vert_x = steep.kind == 19 ? -0x2b9 : -0xd9d;
                    k->vel[1] = k->vert_x >> 4;
                } else if (DS16_VERT_RESET_KIND19)
                    k->vel[1] = steep.kind == 19
                                ? -DS17_VRESET19 : -DS17_VRESET;
                else
                    k->vel[1] = (steep.group == 8 || steep.group == 11)
                                ? -DS17_VRESET19 : -DS17_VRESET;
            }
#if DS16_JUMP_CLEAR
            if (steep.kind != 12) k->jump_limit = 0;
#endif
            k->airborne = 0;
            k->ground_y = k->pos[1]; k->air_frames = 0;
            k->surface = steep.surface;
            k->surface_group = steep.group;
            k->surface_kind = steep.kind;
            k->surface_variant = steep.variant;
            k->ground_normal[0] = steep.normal[0];
            k->ground_normal[1] = steep.normal[1];
            k->ground_normal[2] = steep.normal[2];
            if (k->quat_blend < 0x4cd) {
                k->quat_blend += 0x14;
                if (k->quat_blend > 0x4cd) k->quat_blend = 0x4cd;
            }
            if (DS12_SURFACE_TIMING)
                refresh_surface(k, rd, par, steep.group, steep.kind);
            if (k->respawn_landing) {
                k->respawn_landing = 0;
                if (!k->finished) k->state = RACE_KART_RACING;
            }
            if (steep.kind == 15 && rd->ktpc_count > 0 &&
                rd->cpoi_count > 0)
                k->cannon = 1;
            if (steep.kind == 12) {
                static const fx32 jvy[5] = {0x180, 0x200, 0x300,
                                            0x80, 0x400};
                static const fx32 jlim[5] = {0x700, 0x640, 0x400,
                                             0x680, 0x3c0};
                int var = steep.variant > 4 ? 0 : steep.variant;
                k->vel[1] = jvy[var];
                k->jump_limit = jlim[var];
                k->airborne = 1;
                k->events |= RACE_EV_BOOST;
            }
        } else if (ground_found) {
#if DS15_SNAP_HI
            if (k->pos[1] <= gy + FX(0.60f) &&
#else
            if (k->pos[1] <= gy + FX(DS17_SNAP_HI_X100 / 100.0f) &&
#endif
                k->pos[1] >= gy - FX(DS17_SNAP_LO_X100 / 100.0f) &&
                k->vel[1] <= FX(DS17_SNAP_VEL_X1000 / 1000.0f)) {
                if (DS13_SUBPIXEL && DS13_GROUND) {
                    k->pos_x[1] = gy_x;
                    k->pos[1] = gy_x >> 4;
                    gy = k->pos[1];
                } else
                    k->pos[1] = gy;
#if DS15_LANDING_OLD
                /* ApplyKartLanding no caminho antigo: bounce
                 * apos voo longo (cap superficie x 0x1800) */
                if (k->airborne && k->air_frames > 25 &&
                    k->vel[1] < -512) {
                    fx32 cap = fx_mul(k->surf_factor_state, 384);
                    fx32 bounce = fx_mul(-k->vel[1], 0x99a);
                    if (bounce > cap) bounce = cap;
                    k->vel[1] = bounce;
                    k->vert_x = (bounce * (1 << 4));
                } else
#endif
                if (k->vel[1] < 0) {
                    if (DS12_VERTICAL || DS15_GRAV_FRAC) {
                        k->vert_x = last_ground_kind == 19
                                    ? -0x2b9 : -0xd9d;
                        k->vel[1] = k->vert_x >> 4;
                    } else if (DS16_VERT_RESET_KIND19)
                        k->vel[1] = last_ground_kind == 19
                                    ? -DS17_VRESET19 : -DS17_VRESET;
                    else
                        k->vel[1] = (last_ground_group == 8 ||
                                     last_ground_group == 11)
                                    ? -DS17_VRESET19 : -DS17_VRESET;
                }
#if DS16_JUMP_CLEAR
                if (last_ground_kind != 12) k->jump_limit = 0;
#endif
#if DS16_LANDING_SLOWDOWN
                if (k->airborne && k->air_frames > 20 &&
                    k->air_tilt_angle > 0x3e8) {
                    float r2x = FXF(k->rot_row[2][0]);
                    float r2y = FXF(k->rot_row[2][1]);
                    float r2z = FXF(k->rot_row[2][2]);
                    float gnx = last_ground_normal[0] / 4096.0f;
                    float gny = last_ground_normal[1] / 4096.0f;
                    float gnz = last_ground_normal[2] / 4096.0f;
                    float dot = r2x * gnx + r2y * gny + r2z * gnz;
                    if (dot < 0.0f)
                        k->speed = fx_mul(k->speed,
                                          FX_ONE + FX(dot));
                }
#endif
                k->airborne = 0;
                k->ground_y = gy; k->air_frames = 0;
                k->surface = surf;
                k->surface_group = last_ground_group;
#if DS15_QUATBLEND
                /* AdvanceKartQuaternionBlendFactor (como no ramo
                 * da esfera): dot>=0xe66 sobe +0x14 ate o maximo
                 * (0x1ec, painel 0x4cd); senao maximo x ratio */
                {
                    float on[3] = { FXF(k->ground_normal[0]),
                                    FXF(k->ground_normal[1]),
                                    FXF(k->ground_normal[2]) };
                    float nn[3] = { last_ground_normal[0] / 4096.0f,
                                    last_ground_normal[1] / 4096.0f,
                                    last_ground_normal[2] / 4096.0f };
                    float dot = v3_dot_f(on, nn);
                    fx32 max_factor = last_ground_group == 11
                                      ? 0x4cd : 0x1ec;
                    if (dot >= 0.9f) {
                        if (k->quat_blend < max_factor) {
                            k->quat_blend += 0x14;
                            if (k->quat_blend > max_factor)
                                k->quat_blend = max_factor;
                        }
                    } else {
                        if (dot < 0.0f) dot = 0.0f;
                        k->quat_blend = fx_mul(max_factor, ratio);
                    }
                }
#endif
                k->ground_normal[0] = last_ground_normal[0];
                k->ground_normal[1] = last_ground_normal[1];
                k->ground_normal[2] = last_ground_normal[2];
#if !DS15_QUATBLEND
                /* colisao-fix: blend 0x4cd era so do loop/painel;
                 * fora dele volta ao padrao 491 (ResetKart) */
                if (last_ground_kind != 19 && k->quat_blend > 491) {
                    k->quat_blend -= 0x14;
                    if (k->quat_blend < 491) k->quat_blend = 491;
                }
#endif
                k->surface_kind = last_ground_kind;
                k->surface_variant = last_ground_variant;
#if DS15_PANEL_COLLISION
                if ((last_ground_kind == 7 ||
                     last_ground_kind == 18 ||
                     last_ground_kind == 19) &&
                    k->boost_timer < 60) {
                    boost_start_k(race, k, 60, 1);
                    if (last_ground_kind == 18 && k->speed < 2176)
                        k->speed = 2176;
                }
#endif
                if (DS12_SURFACE_TIMING)
                    refresh_surface(k, rd, par, last_ground_group,
                                    last_ground_kind);
                if (DS12_RESPAWN) {
                    k->respawn_landing = 0;
                    if (last_ground_kind == 10 ||
                        last_ground_kind == 11)
                        respawn_start(race, k, last_ground_kind,
                                      last_ground_variant);
                } else if (kind != KART_GHOST &&
                           (last_ground_kind == 10 ||
                            last_ground_kind == 11)) {
                    /* agua/fora-da-pista: respawn (antes o snap
                     * tratava como chao normal e dirigia na agua;
                     * ghost replay mantem fase 18, ver acima) */
                    need_respawn = 1;
                } else if (k->respawn_landing) {
                    k->respawn_landing = 0;
                    if (!k->finished)
                        k->state = RACE_KART_RACING;
                }
                if (last_ground_kind == 15 && rd->ktpc_count > 0 &&
                    rd->cpoi_count > 0)
                    k->cannon = 1;
                if (last_ground_kind == 12) {
                    static const fx32 jvy[5] = {0x180, 0x200, 0x300,
                                                0x80, 0x400};
                    static const fx32 jlim[5] = {0x700, 0x640, 0x400,
                                                 0x680, 0x3c0};
                    int var = last_ground_variant > 4
                              ? 0 : last_ground_variant;
                    if (DS12_VERTICAL) {
                        static const s32 jvyx[5] = {0x1800, 0x2000,
                            0x3000, 0x800, 0x4000};
                        k->vert_x = jvyx[var];
                    }
                    k->vel[1] = jvy[var];
                    k->jump_limit = jlim[var];
                    k->airborne = 1;
                    k->events |= RACE_EV_BOOST;
                }
            } else {
                k->airborne = 1; k->surface = 2; k->air_frames++;
                if (DS12_RESPAWN) {
                    if (k->pos[1] < 0)
                        respawn_start(race, k, 0, 0);
                } else if (k->pos[1] < gy - FX(8.0f))
                    need_respawn = 1;
            }
        } else {
            k->airborne = 1; k->surface = 2; k->air_frames++;
            if (DS12_RESPAWN) {
                if (k->pos[1] < 0) respawn_start(race, k, 0, 0);
            } else if (k->pos[1] < k->ground_y - FX(8.0f) ||
                       k->air_frames > 150)
                need_respawn = 1;
        }
        if (need_respawn && is_player) race->score_respawns++;
        if (need_respawn) {
            respawn_drop_solid(race, k, kind == KART_GHOST);
            k->contact_touch = 0; k->was_contact = 0;
            prev_x = k->pos[0]; prev_z = k->pos[2];
            need_respawn = 0;
        }
        if (k->contact_touch && !need_respawn) {
            fx32 nx = k->contact_nx, nz = k->contact_nz;
#if DS15_HITF_EVERY
            /* ApplyKartCourseContact: hitFactor todo frame de
             * contato = base (0xccd, kind21 isento) x
             * clamp(dot(signedTurned, normal)+1, 0x29, 1);
             * primeiro contato de frente sobrescreve 0x4cd */
            {
                fx32 ff = fx_mul(k->signed_turned_fwd[0], nx) +
                          fx_mul(k->signed_turned_fwd[2], nz) +
                          FX_ONE;
                if (ff > FX_ONE) ff = FX_ONE;
                if (ff < 0x29) ff = 0x29;
                k->hit_factor = fx_mul(
                    k->contact_kind == 21 ? FX_ONE : 0xccd, ff);
            }
#endif
            fx32 hd = fx_mul(k->hit_vel[0], nx) +
                      fx_mul(k->hit_vel[2], nz);
            k->hit_vel[0] -= fx_mul(nx, hd);
            k->hit_vel[2] -= fx_mul(nz, hd);
#if DS19_CONTACT_PROJ_PREV
            /* ApplyKartContact: projeta also o prev */
            {
                fx32 hd2 = fx_mul(k->hit_vel_prev[0], nx) +
                           fx_mul(k->hit_vel_prev[2], nz);
                k->hit_vel_prev[0] -= fx_mul(nx, hd2);
                k->hit_vel_prev[2] -= fx_mul(nz, hd2);
            }
#endif
            if (!k->was_contact) {
                fx32 fwd_dot = fx_mul(-fx_sin(k->yaw), nx) +
                               fx_mul(-fx_cos(k->yaw), nz);
                if (!DS17_CONTACT_KEEP_CHARGE &&
                    (!DS17_CONTACT_CHARGE_HEADON || fwd_dot > 0))
                    k->drift_charge = 0;
                k->heading_rate = 0; k->heading_rate_x = 0;
                k->coll_cooldown = 20;
                if (k->vel_len > 384) {
                    k->events |= RACE_EV_COLLISION;
                    if (k->boost_timer <= 0 && !DS15_BOUNCE_OFF &&
                        !(DS19_BOUNCE_KIND21 &&
                          k->contact_kind == 21)) {
                        fx32 into = fx_mul(k->vel[0], nx) +
                                    fx_mul(k->vel[2], nz);
                        if (into < 0 || (DS17_BOUNCE_ANY && into != 0)) {
                            fx32 b = fx_mul(-0x4cd, into);
                            k->hit_vel[0] = fx_mul(nx, b);
                            k->hit_vel[2] = fx_mul(nz, b);
                            k->hit_vel[1] = DS19_BOUNCE_Y
                                ? fx_mul(k->contact_normal[1], b)
                                : 0;
                        }
                    }
                }
                if (fwd_dot > 0) {
                    k->hit_factor = 0x4cd;
                    if (k->surface_group != 8 &&
                        k->surface_group != 11) {
                        k->boost_timer = 0; k->boost_is_item = 0;
                    }
                    if (k->vel_len > 512 &&
                        !DS15_CONTACT_HEADING_OFF) {
                        s32 units = (((k->vel_len * (1 << 4))) >> 12) * 100;
                        if (DS12_HEADING) {
                            if (k->turn_angle_x < 0) units = -units;
                        } else if (k->turn_angle > 0)
                            units = -units;
                        k->heading_rate_x = units;
                        k->heading_rate =
                            (fx32)(units * 25736 / 65536);
                    }
#if DS16_CONTACT_SIDE
                } else if (k->vel_len > 512 &&
                           k->contact_kind != 21) {
                    fx32 ff = fx_mul(k->signed_turned_fwd[0], nx) +
                              fx_mul(k->signed_turned_fwd[2], nz) +
                              FX_ONE;
                    if (ff > FX_ONE) ff = FX_ONE;
                    if (ff < 0x29) ff = 0x29;
                    fx32 factor = FX_ONE - ff;
                    if (factor > 0x19a) {
                        s32 units = (s32)((((s64)((k->vel_len * (1 << 4))) *
                                            factor) >> 12) >> 12) * 30;
                        float cr_y = FXF(k->signed_turned_fwd[2]) *
                                         FXF(nx) -
                                     FXF(k->signed_turned_fwd[0]) *
                                         FXF(nz);
                        if (cr_y < 0.0f) units = -units;
                        k->heading_rate_x = units;
                        k->heading_rate =
                            (fx32)(units * 25736 / 65536);
                    }
#endif
                }
                if (!DS17_CONTACT_KEEP_TURNANGLE &&
                    (!DS17_CONTACT_TA_HEADON || fwd_dot > 0)) {
                    k->turn_angle = 0; k->turn_angle_x = 0;
                }
            }
        }
        k->was_contact = k->contact_touch && !need_respawn;
        float gn[3] = { FXF(k->ground_normal[0]),
                        FXF(k->ground_normal[1]),
                        FXF(k->ground_normal[2]) };
        ds_orientation(k, gn);
    }
#endif
#if !DS11_HITQUEUE_START
    for (int a = 0; a < 3; a++) {
        k->hit_vel_prev2[a] = k->hit_vel_prev[a];
        k->hit_vel_prev[a] = k->hit_vel[a];
    }
#endif
    checkpoint_advance(race, k, prev_x, prev_z,
                               kind == KART_GHOST);
}

static u32 ai_rand(Race *race)
{
    race->ai_rng = race->ai_rng * 1664525u + 1013904223u;
    return race->ai_rng >> 16;
}
/* sorteio fx12 0..4096 <= limit (convencao of the decompilacao) */
static int ai_roll(Race *race, s32 limit)
{
    if (limit <= 0) return 0;
    if (limit >= 4096) return 1;
    return (s32)(ai_rand(race) % 4096) <= limit;
}

/* Avanco do cursor EPOI do bot. Com EPA1, fim de rota com >1 rota
 * seguinte sorteia uniforme entre os 1os pontos delas, como o
 * AdvancePointLinkCursor original (RANDOM_BELOW(mNextCount)).
 * Fase 17: excecao Killer provada na decompilacao -- kart sob
 * KART_EFFECT_KILLER mantem nextIndex=0 e NAO avanca o RNG;
 * aqui bullet_timer>0 forca a 1a opcao sem consumir ai_rng
 * (vale p/ bot e p/ o kart 0 via race_ai_input). A excecao
 * award (nextLinkIndex = mKartIndex) vive na cerimonia
 * (scene_award_next_link) e e' conferida contra o EPA1 do c00
 * no mapobj_host_test. Sem EPA1 (cnt NULL) e' epoi_next_of
 * puro e nao consome ai_rng: asset antigo identico a frente C. */
static int epoi_advance(Race *race, const RaceData *rd, int i,
                        int kart_idx)
{
    if (kart_idx >= 0 && kart_idx < RACE_KARTS &&
        race->items.karts[kart_idx].bullet_timer > 0)
        return epoi_next_of(rd, i);
    if (rd->epoi_next_cnt && rd->epoi_next_alt &&
        i >= 0 && i < rd->epoi_count && rd->epoi_next_cnt[i] > 1)
        return rd->epoi_next_alt[i * 3 +
            (int)(ai_rand(race) % (u32)rd->epoi_next_cnt[i])];
    return epoi_next_of(rd, i);
}

/* Fase 16 anti-trava por DESLOCAMENTO: encostado na parede o
 * speed continua 0,31 (limite da IA) e a recuperacao por
 * speed<0,04 nunca disparava -- o pelotao ficava minutos no
 * mesmo ponto (t05/t11/t13/t14/t22/t27) ou caindo no spawn
 * (t24). 2,5 s sem andar 3 unid. = recuperacao.
 * Bot de corrida (teleport_ok): recoloca no proximo EPOI
 * apontando p/ o seguinte (frente D, inalterado).
 * Frente F: kart 0 via race_ai_input e bots de arena NAO
 * teleportam (jogador humano nao teleporta; teleporte no teste
 * mascararia trava): dao re de 40 frames com volante cheio
 * (sinal alterna por janela de tempo) e tentam de novo.
 * Retorna 1 se a entrada ja e' a re (chamador retorna). */
static int bot_stuck_recover(Race *race, RaceKart *k,
                             RaceInput2 *in, int teleport_ok)
{
    const RaceData *rd = race->data;
    if (k->bot_reverse_frames != 0) {
        in->brake = 1;
        in->steer = k->bot_reverse_frames > 0 ? FX_ONE : -FX_ONE;
        k->bot_reverse_frames += k->bot_reverse_frames > 0 ? -1 : 1;
        if (k->bot_reverse_frames == 0) {
            k->bot_ref_x = k->pos[0]; k->bot_ref_z = k->pos[2];
            k->stuck_frames = 0;
        }
        return 1;
    }
    if (race->frame <= 210 || k->cannon || k->finished) return 0;
    float rdx = FXF(k->pos[0] - k->bot_ref_x);
    float rdz = FXF(k->pos[2] - k->bot_ref_z);
    if (rdx * rdx + rdz * rdz > 9.0f) {
        k->bot_ref_x = k->pos[0]; k->bot_ref_z = k->pos[2];
        k->stuck_frames = 0;
        return 0;
    }
    if (++k->stuck_frames <= 150) return 0;
    k->stuck_frames = 0;
    if (!teleport_ok || rd->epoi_count <= 0) {
        k->bot_reverse_frames = ((race->frame / 200) & 1) ? 40 : -40;
        in->brake = 1;
        in->steer = k->bot_reverse_frames > 0 ? FX_ONE : -FX_ONE;
        return 1;
    }
    /* avanca o alvo: recolocar no mesmo EPOI onde travou
     * (ex.: t13 e47 na cerca) repetia a trava p/ sempre */
    k->epoi_idx = epoi_advance(race, rd, k->epoi_idx, (int)(k - race->karts));
    const RacePoint *pt = &rd->epoi[k->epoi_idx];
    const RacePoint *pn = &rd->epoi[epoi_next_of(rd, k->epoi_idx)];
    /* Frente 9: o teleporte anti-trava pulava o checkpoint entre
     * a posicao antiga e o EPOI (t15: spin do raio no cp28 ->
     * teleporte p/ epoi56 sem cruzar o cpoi28; o slot de respawn
     * ficou atras do cursor EPOI e 4 bots entraram em loop de
     * queda no cp28, botslap2=1/7). Cruzar o segmento do
     * teleporte conta o checkpoint, como se tivesse dirigido
     * ate o EPOI. */
    fx32 old_x = k->pos[0], old_z = k->pos[2];
    k->pos[0] = pt->pos[0]; k->pos[1] = pt->pos[1];
    k->pos[2] = pt->pos[2];
    checkpoint_advance(race, k, old_x, old_z, 0);
    k->yaw = k->move_yaw = FX(atan2f(
        -FXF(pn->pos[0] - pt->pos[0]),
        -FXF(pn->pos[2] - pt->pos[2])));
    k->speed = 0; k->vel[0] = k->vel[1] = k->vel[2] = 0;
    k->ground_y = k->pos[1]; k->airborne = 0;
    k->air_frames = 0; k->drifting = 0; k->ai_drift_dir = 0;
    k->bot_ref_x = k->pos[0]; k->bot_ref_z = k->pos[2];
    k->epoi_timer = 0;
    f6_ai_recovery_init(&k->recovery);
    return 0;
}

/* Frente F: IA de arena (epoi_count=0: Battle b00-b05, extras
 * x00-x06, missoes m00-m02). Antes era circulo cego (accel +
 * steer fixo): com o ai_limit colapsado pelo rubber-band sem
 * CPOI (ver race_step) os bots andavam ~140-180 unid. em 60 s e
 * paravam encostados (b02/b03). Agora, como o Battle original:
 * sem item vai p/ a caixa de item mais perto; com item persegue
 * o oponente mais perto (balao/shine: o estado do modo vive no
 * modes.c, aqui nao ha dono do shine p/ priorizar). Volante
 * proporcional igual ao da corrida; trava = re de recuperacao,
 * sem teleporte. Nao consome ai_rng: corrida intacta. */
static void arena_input(Race *race, RaceKart *k, RaceInput2 *in)
{
    const RaceData *rd = race->data;
    if (bot_stuck_recover(race, k, in, 0)) return;
    float tx = 0, tz = 0, best = 1e30f;
    int have_target = 0;
    if (k->item == 0 && !k->roulette_running &&
        rd->itembox_count > 0) {
        for (int i = 0; i < rd->itembox_count; i++) {
            float dx = FXF(rd->itembox[i].pos[0] - k->pos[0]);
            float dy = FXF(rd->itembox[i].pos[1] - k->pos[1]);
            float dz = FXF(rd->itembox[i].pos[2] - k->pos[2]);
            if (dy > 12.0f || dy < -12.0f) continue;
            float d = dx * dx + dz * dz;
            if (d < best) {
                best = d; have_target = 1;
                tx = FXF(rd->itembox[i].pos[0]);
                tz = FXF(rd->itembox[i].pos[2]);
            }
        }
    }
    if (!have_target) {
        for (int i = 0; i < race->active_karts && i < RACE_KARTS;
             i++) {
            if (&race->karts[i] == k) continue;
            float dx = FXF(race->karts[i].pos[0] - k->pos[0]);
            float dz = FXF(race->karts[i].pos[2] - k->pos[2]);
            float d = dx * dx + dz * dz;
            if (d < best) {
                best = d; have_target = 1;
                tx = FXF(race->karts[i].pos[0]);
                tz = FXF(race->karts[i].pos[2]);
            }
        }
    }
    if (!have_target) { /* sozinho in the arena: circle old */
        in->accel = 1; in->steer = FX_ONE / 3;
        return;
    }
    float dx = tx - FXF(k->pos[0]), dz = tz - FXF(k->pos[2]);
    fx32 diff = angle_wrap(FX(atan2f(-dx, -dz)) - k->yaw);
    if ((race->frame % 8u) == (u32)(k - race->karts)) {
        float deg = FXF(fx_abs(diff)) * 57.29578f;
        k->ai_turn_deg = (s32)(deg * 4096.0f);
        k->ai_turn_limit = f6_ai_turn_speed_limit(k->ai_turn_deg);
    }
    in->steer = fx_abs(diff) < FX(0.03f) ? 0
              : fx_clamp(diff * 2, -FX_ONE, FX_ONE);
    in->accel = 1;
    if (fx_abs(diff) > FX(1.25f) && k->speed > FX(0.34f)) {
        in->accel = 0; in->brake = 1;
    }
}

static void bot_input(Race *race, RaceKart *k, RaceInput2 *in)
{
    const RaceData *rd = race->data;
    memset(in, 0, sizeof(*in));
    /* frente 24b: a guarda spin/respawn/canhao da frente 24
     * (entrada zerada, cursor congelado) foi testada e REMOVIDA:
     * t15 caiu p/ botslap2=1/7 tele=38 (baseline 6/7 tele=30;
     * sem guarda 7/7 tele=27). No port a fisica espera accel
     * segurado e o cursor EPOI precisa avancar na queda. */
    if (rd->epoi_count <= 0) { /* arena (front F) */
        arena_input(race, k, in);
        return;
    }
    /* anti-trava: bot teleporta (frente D); kart 0 via
     * race_ai_input da re, sem teleporte (frente F). No jogo
     * bot_input so e' chamado p/ i>=1. */
    if (bot_stuck_recover(race, k, in, k != &race->karts[0]))
        return;
    /* alvo: waypoint EPOI + offset lateral dinamico (fase 6).
     * Fase 15F ("crazy AI"): avanca tambem quando o kart ja
     * PASSOU do plano do waypoint (projecao no segmento > 0),
     * nao so quando entra no raio. Antes, passar ao lado a mais
     * de ~5,9 unid. deixava o alvo ATRAS do bot: diff ~pi,
     * volante cheio + freio = giro/volta na pista. */
    for (int tries = 0; tries < rd->epoi_count; tries++) {
        const RacePoint *p = &rd->epoi[k->epoi_idx];
        const RacePoint *pn =
            &rd->epoi[epoi_next_of(rd, k->epoi_idx)];
        float dx = FXF(p->pos[0] - k->pos[0]);
        float dz = FXF(p->pos[2] - k->pos[2]);
        float dist = sqrtf(dx * dx + dz * dz);
        float sx = FXF(pn->pos[0] - p->pos[0]);
        float sz = FXF(pn->pos[2] - p->pos[2]);
        float sl = sqrtf(sx * sx + sz * sz) + 0.001f;
        float passed = (-dx * sx - dz * sz) / sl;
        /* Fase 16: "went past the plane" so vale perto da rota
         * (lateral < raio+8). Sem isso, bot longe do alvo (outro
         * andar/ramo) satisfazia passed>0 p/ dezenas de EPOI
         * seguidos e o indice saltava meia rota num frame,
         * pulando checkpoints (t11 cp13, t27 cp32). */
        float lateral = (-dx * sz + dz * sx) / sl;
        if (lateral < 0.0f) lateral = -lateral;
        /* integracao 19: EPOI e' ponto 3D; sem Y, kart sob a
         * ponte (t14 y47 vs rota y66) avancava o cursor em XZ
         * e perseguia alvo de outro andar. Mesma margem do
         * guarda lateral da fase 16 (raio+8). */
        float dy_epoi = FXF(p->pos[1] - k->pos[1]);
        if (dy_epoi < 0.0f) dy_epoi = -dy_epoi;
        /* colisao-fix (loop t15): ingreme/kind19 o guard |dy| e o
         * passed/lateral XZ degeneram (topo do loop tem o mesmo
         * XZ da base, dy = diametro): avanca so por proximidade
         * 3D real ao ponto. Fora do ingreme, identico. */
        if (k->surface_kind == 19 ||
            k->ground_normal[1] < FX_ONE / 2) {
            float dist3 = sqrtf(dist * dist + dy_epoi * dy_epoi);
            float thr = FXF(p->radius) * 0.75f;
            if (dist3 > (thr > 5.0f ? thr : 5.0f)) break;
            k->epoi_idx = epoi_advance(race, rd, k->epoi_idx, (int)(k - race->karts));
            k->epoi_timer = 0;
            continue;
        }
        if (dy_epoi > FXF(p->radius) + 8.0f) break;
        if (dist > FXF(p->radius) * 0.75f && dist > 5.0f &&
            (passed <= 0.0f || lateral > FXF(p->radius) + 8.0f))
            break;
        k->epoi_idx = epoi_advance(race, rd, k->epoi_idx, (int)(k - race->karts));
        k->epoi_timer = 0;
    }
    if (++k->epoi_timer > 600) {
        k->epoi_timer = 0;
        k->epoi_idx = epoi_advance(race, rd, k->epoi_idx, (int)(k - race->karts));
    }
    /* recuperacao por estagios de contato (original): contato =
     * flag de contato com parede/MapObj e velocidade <
     * KART_AI_CONTACT_MAX_SPEED 0x3000 mundo (= 0,1875 modelo).
     * Antes speed < 0,04: bot deslizando na parede a ~0,31
     * nunca entrava na recuperacao (so o teleporte anti-trava). */
    {
        int contact = k->contact_touch &&
                      fx_abs(k->vel_len) < FX(0.1875f) &&
                      race->frame > 120;
        int moving = 0; /* original: zera by timer, not by andar */
        int stage = f6_ai_recovery_step(&k->recovery, contact, moving,
                                        race->laps > 3);
        if (stage == F6_REC_STEER_FLAT) {
            /* volante p/ achatar contra a parede e sair andando
             * (sem re: re longa prendia o bot no teste de host) */
            in->accel = 1;
            in->steer = (k->epoi_idx & 1) ? FX_ONE : -FX_ONE;
            if (k->recovery.stage_frames > 60) {
                in->accel = 0; in->brake = 1; /* re curta no end */
            }
            return;
        }
        if (stage == F6_REC_SLOW) {
            /* limit forcado 0x3000 e pede link previous (1x) */
            if (k->ai_limit > 0x3000) k->ai_limit = 0x3000;
            if (k->recovery.stage_frames == 1)
                k->epoi_idx = epoi_prev_of(rd, k->epoi_idx);
        } else if (stage == F6_REC_REQUEST_LINK) {
            k->epoi_idx = epoi_advance(race, rd, k->epoi_idx, (int)(k - race->karts));
            f6_ai_recovery_init(&k->recovery);
        } else if (stage == F6_REC_RESPAWN &&
                   k == &race->karts[0]) {
            /* frente F: jogador via race_ai_input nao teleporta;
             * pede o proximo link e recomeca a recuperacao */
            k->epoi_idx = epoi_advance(race, rd, k->epoi_idx, (int)(k - race->karts));
            f6_ai_recovery_init(&k->recovery);
        } else if (stage == F6_REC_RESPAWN) {
            const RacePoint *p = &rd->epoi[k->epoi_idx];
            fx32 old_x = k->pos[0], old_z = k->pos[2]; /* front 9 */
            k->pos[0] = p->pos[0]; k->pos[1] = p->pos[1];
            k->pos[2] = p->pos[2];
            checkpoint_advance(race, k, old_x, old_z, 0);
            k->speed = 0; k->vel[0] = k->vel[1] = k->vel[2] = 0;
            k->ground_y = k->pos[1]; k->airborne = 0; k->air_frames = 0;
            f6_ai_recovery_init(&k->recovery);
        }
    }
    /* Offset lateral: random walk apos frame 180, 0 no drift.
     * Fase 15F: no original o passo e' por frame mas o steer e'
     * DIGITAL (turn left/right com limiar de angulo); aqui o
     * steer e' analogico rumo ao alvo, entao passo por frame
     * fazia o alvo lateral pular +-1 unid./frame e o bot
     * serpenteava. Passo a cada 20 frames (mesma amplitude):
     * o alvo anda gradual, como o link pos do original. */
    if ((race->frame + (u32)(k - race->karts) * 7u) % 20u == 0) {
        s32 rand_fx = (s32)(ai_rand(race) % 8193) - 4096;
        k->side_offset = f6_ai_side_offset_step(
            k->side_offset, rand_fx, k->drifting, race->frame);
    }
    /* drift by the value do EPOI current (1..4 starts, 5 frees) */
    if (rd->epoi_values && k->epoi_idx != k->last_drift_epoi) {
        int v = rd->epoi_values[k->epoi_idx * 4];
        int dir = 0, charge = 0;
        int act = f6_ai_drift_from_epoi(v, &dir, &charge);
        if (act > 0 && !k->ai_drift_dir) {
            const RacePoint *p = &rd->epoi[k->epoi_idx];
            const RacePoint *pn2 =
                &rd->epoi[epoi_next_of(rd, k->epoi_idx)];
            /* frente 24: sorteio UNICO por ponto (original:
             * PickKartAiDriftAtLink 1x ao alcancar o link) e
             * distancia LATERAL ao segmento, nao euclidiana ao
             * ponto. Antes: re-sorteava todo frame ate passar
             * (drift quase garantido) e a distancia ao ponto
             * barrava o inicio longe do alvo. */
            float sx2 = FXF(pn2->pos[0] - p->pos[0]);
            float sz2 = FXF(pn2->pos[2] - p->pos[2]);
            float sl2 = sqrtf(sx2 * sx2 + sz2 * sz2) + 0.001f;
            float lat_f = ((FXF(k->pos[0] - p->pos[0]) * sz2) -
                           (FXF(k->pos[2] - p->pos[2]) * sx2)) / sl2;
            s32 lateral = FX(lat_f < 0.0f ? -lat_f : lat_f);
            s32 base_limit = k->ai_limit > 0 ? k->ai_limit : 0x7800;
            k->last_drift_epoi = k->epoi_idx; /* 1 attempt only */
            if (ai_roll(race, f6_ai_drift_start_limit(
                        race->ai_difficulty, k->table_index)) &&
                f6_ai_drift_can_start((k->speed * (1 << 4)), base_limit,
                                      (lateral * (1 << 4)), (p->radius * (1 << 4)))) {
                k->ai_drift_dir = dir;
                k->ai_charge_roll = charge;
                k->ai_charge_won = 0;
            }
        } else if (act < 0 && k->ai_drift_dir) {
            k->ai_drift_dir = 0;     /* frees: fisica of the o boost */
            k->last_drift_epoi = k->epoi_idx;
        }
    }
    if (k->ai_drift_dir) {
        s32 base_limit = k->ai_limit > 0 ? k->ai_limit : 0x7800;
        if (f6_ai_drift_should_abandon((k->speed * (1 << 4)), base_limit,
                                       k->coll_cooldown > 0 &&
                                       k->speed < FX(0.10f)) ||
            k->drift_frames > 240)
            k->ai_drift_dir = 0;
        if (k->drifting && k->drift_frames == F6_AI_DRIFT_CHARGE_FRAME &&
            k->ai_charge_roll)
            k->ai_charge_won = ai_roll(race, f6_ai_drift_charge_limit(
                race->ai_difficulty, k->table_index));
    }
    const RacePoint *p = &rd->epoi[k->epoi_idx];
    const RacePoint *pn = &rd->epoi[epoi_next_of(rd, k->epoi_idx)];
    float segx = FXF(pn->pos[0] - p->pos[0]);
    float segz = FXF(pn->pos[2] - p->pos[2]);
    float seglen = sqrtf(segx * segx + segz * segz) + 0.001f;
    fx32 lateral_off = race->frame >= F6_AI_SIDE_OFFSET_START_FRAME
                       ? fx_mul(k->side_offset, p->radius)
                       : k->grid_offset;
    float tx = FXF(p->pos[0]) + (-segz / seglen) * FXF(lateral_off);
    float tz = FXF(p->pos[2]) + (segx / seglen) * FXF(lateral_off);
    float dx = tx - FXF(k->pos[0]), dz = tz - FXF(k->pos[2]);
    fx32 desired = FX(atan2f(-dx, -dz));
    fx32 diff = angle_wrap(desired - k->yaw);
    /* Steer proporcional com zona morta pequena (o original e'
     * digital com limiar; analogico sem zona morta tremia no
     * centro). Ganho 2 (era 3: saturava a 19 graus e o bot
     * corrigia em zigue-zague). */
    fx32 steer = fx_abs(diff) < FX(0.03f) ? 0
               : fx_clamp(diff * 2, -FX_ONE, FX_ONE);
    /* frente 24: angulo p/ o link e limite de curva, recalculados
     * no turno do kart (frame % 8 == indice, como o original);
     * limite de curva so fora de drift. */
    if ((race->frame % 8u) == (u32)(k - race->karts)) {
        float deg = FXF(fx_abs(diff)) * 57.29578f;
        k->ai_turn_deg = (s32)(deg * 4096.0f);
        /* frente 24b: em drift o limite de curva nao se aplica;
         * sem isto o valor baixo pre-drift congelava no min()
         * durante toda a curva driftada. */
        k->ai_turn_limit = k->ai_drift_dir ? 0xa000
            : f6_ai_turn_speed_limit(k->ai_turn_deg);
    }
    in->steer = steer;
    in->accel = 1;
    if (k->ai_drift_dir) {
        /* Drift do bot: volante no sentido do drift, mas se o
         * alvo ficou muito fora do eixo (>~65 graus) solta em
         * vez de girar ate apontar p/ tras (fase 15F). */
        if (fx_abs(diff) > FX(1.15f)) {
            k->ai_drift_dir = 0;
        } else {
            in->drift = 1;
            in->steer = k->ai_drift_dir * FX_ONE;
        }
    }
    if (!in->drift && fx_abs(diff) > FX(1.25f) &&
        k->speed > FX(0.34f)) {
        /* So freia se realmente apontando p/ fora da rota
         * (era 0,85 rad: freava em toda curva fechada e o
         * pelotao empilhava; original reduz o LIMITE de
         * velocidade com o angulo, nao freia). */
        in->accel = 0; in->brake = 1;
    }
    /* colisao-fix (loop t15): ingreme/invertido o alvo EPOI em
     * XZ fica atras (projecao do topo) e o bot virava o kart
     * na superficie do loop, saindo de re. Loop e tira reta:
     * volante reto, sem freio/drift, ate voltar a normal.y>=0,5. */
    if (k->ground_normal[1] < FX_ONE / 2) {
        in->steer = 0; in->drift = 0;
        in->accel = 1; in->brake = 0;
    }
}


/* Piloto automatico do Bullet Bill (AdvanceKartKillerAlongPoint-
 * Links/TurnKartKillerTowardPointLink): segue o CENTRO da rota
 * (EPOI, 1a opcao nos ramos via epoi_advance), sem offset lateral
 * de bot, sem drift, sem freio, sem recuperacao/teleporte.
 * Causa do "goes off track": o jogador usava bot_input com o
 * epoi_idx parado no 0 desde a largada (so bot avanca o cursor),
 * entao o Bullet mirava o waypoint inicial atraves da pista.
 * Na entrada do bullet o cursor e reancorado no segmento EPOI
 * mais perto (SetupKartKillerCursor usa o link corrente do kart),
 * ponderando altura e alinhamento com a frente p/ nao pegar ramo
 * paralelo/outro andar. */
static void bullet_anchor_skip(Race *race, RaceKart *k, int skip)
{
    const RaceData *rd = race->data;
    float kx = FXF(k->pos[0]), ky = FXF(k->pos[1]);
    float kz = FXF(k->pos[2]);
    float fxv = -sinf(FXF(k->yaw)), fzv = -cosf(FXF(k->yaw));
    float best = 1e30f;
    int best_i = -1;
    /* colisao-fix: segmento na contramao (dot<-0,3 com a frente
     * do kart) DESQUALIFICADO, nao so +400 no score -- ramo
     * paralelo reverso colado vencia o segmento certo mais
     * longe e o Bullet ia contra a rota. So entra se nenhum
     * segmento alinhado existir (passada 2). */
    for (int pass = 0; pass < 2 && best_i < 0; pass++)
    for (int i = 0; i < rd->epoi_count; i++) {
        int ni = epoi_next_of(rd, i);
        float ax = FXF(rd->epoi[i].pos[0]);
        float ay = FXF(rd->epoi[i].pos[1]);
        float az = FXF(rd->epoi[i].pos[2]);
        float bx = FXF(rd->epoi[ni].pos[0]);
        float bz = FXF(rd->epoi[ni].pos[2]);
        float sx = bx - ax, sz = bz - az;
        float sl2 = sx * sx + sz * sz;
        float t = sl2 > 0.001f
                  ? ((kx - ax) * sx + (kz - az) * sz) / sl2 : 0.0f;
        float px, pz, dx, dz, dy, score, sl;
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        px = ax + sx * t; pz = az + sz * t;
        dx = kx - px; dz = kz - pz; dy = ky - ay;
        sl = sqrtf(sl2) + 0.001f;
        if (pass == 0 && (sx * fxv + sz * fzv) / sl < -0.3f)
            continue;
        /* distance to the segment + height */
        score = dx * dx + dz * dz + dy * dy * 4.0f;
        if (score < best) { best = score; best_i = i; }
    }
    if (best_i >= 0) {
        /* target = ponta of the front do segment more near */
        k->epoi_idx = epoi_next_of(rd, best_i);
        if (skip) /* target previous inalcancavel: skips a point */
            k->epoi_idx = epoi_next_of(rd, k->epoi_idx);
        k->epoi_timer = 0;
        k->side_offset = 0;
        k->ai_drift_dir = 0;
        k->bot_reverse_frames = 0;
        k->stuck_frames = 0;
        f6_ai_recovery_init(&k->recovery);
    }
}

static void bullet_input(Race *race, RaceKart *k, RaceInput2 *in)
{
    const RaceData *rd = race->data;
    int ki = (int)(k - race->karts);
    memset(in, 0, sizeof(*in));
    in->accel = 1;
    if (k->respawn_wait > 0 || k->respawn_fall || k->cannon) {
        /* queda/respawn/canhao changes o kart of lugar: reancora
         * o cursor when return to the floor */
        k->bullet_prev = 0;
        return;
    }
    if (!k->bullet_prev) bullet_anchor_skip(race, k, 0);
    k->bullet_prev = 1;
    if (rd->epoi_count <= 0) return; /* arena: reto (without route) */
    if (k->epoi_idx < 0 || k->epoi_idx >= rd->epoi_count)
        bullet_anchor_skip(race, k, 0);
    /* avanca o cursor: dentro do raio ou passou do plano perto
     * da rota (mesma guarda da fase 16, sem offset lateral) */
    for (int tries = 0; tries < rd->epoi_count; tries++) {
        const RacePoint *p = &rd->epoi[k->epoi_idx];
        const RacePoint *pn =
            &rd->epoi[epoi_next_of(rd, k->epoi_idx)];
        float dx = FXF(p->pos[0] - k->pos[0]);
        float dz = FXF(p->pos[2] - k->pos[2]);
        float dist = sqrtf(dx * dx + dz * dz);
        float sx = FXF(pn->pos[0] - p->pos[0]);
        float sz = FXF(pn->pos[2] - p->pos[2]);
        float sl = sqrtf(sx * sx + sz * sz) + 0.001f;
        float passed = (-dx * sx - dz * sz) / sl;
        float lateral = (-dx * sz + dz * sx) / sl;
        float dy = FXF(p->pos[1] - k->pos[1]);
        if (lateral < 0.0f) lateral = -lateral;
        if (dy < 0.0f) dy = -dy;
        /* colisao-fix: idem bot no loop (proximidade 3D) */
        if (k->surface_kind == 19 ||
            k->ground_normal[1] < FX_ONE / 2) {
            float dist3 = sqrtf(dist * dist + dy * dy);
            float thr = FXF(p->radius) * 0.75f;
            if (dist3 > (thr > 5.0f ? thr : 5.0f)) break;
            k->epoi_idx = epoi_advance(race, rd, k->epoi_idx, ki);
            k->epoi_timer = 0;
            continue;
        }
        if (dy > FXF(p->radius) + 8.0f) break;
        if (dist > FXF(p->radius) * 0.75f && dist > 5.0f &&
            (passed <= 0.0f || lateral > FXF(p->radius) + 8.0f))
            break;
        k->epoi_idx = epoi_advance(race, rd, k->epoi_idx, ki);
        k->epoi_timer = 0;
    }
    if (++k->epoi_timer > 150) {
        /* alvo inalcancavel (salto/canhao/parede): reancora
         * pulando um ponto em vez de circular ate o fim */
        k->epoi_timer = 0;
        bullet_anchor_skip(race, k, 1);
    }
    {
        const RacePoint *p = &rd->epoi[k->epoi_idx];
        float dx = FXF(p->pos[0] - k->pos[0]);
        float dz = FXF(p->pos[2] - k->pos[2]);
        fx32 diff = angle_wrap(FX(atan2f(-dx, -dz)) - k->yaw);
        /* colisao-fix: alvo atras (|diff|>1,9 rad) = cursor em
         * ramo errado; reancora (com desqualificacao da
         * contramao) em vez de girar o Bullet p/ tras. Cooldown
         * pelo epoi_timer p/ nao reancorar todo frame se o kart
         * esta genuinamente virado. */
        if (fx_abs(diff) > FX(1.9f) && k->epoi_timer > 20 &&
            k->ground_normal[1] >= FX_ONE / 2) {
            bullet_anchor_skip(race, k, 0);
            p = &rd->epoi[k->epoi_idx];
            dx = FXF(p->pos[0] - k->pos[0]);
            dz = FXF(p->pos[2] - k->pos[2]);
            diff = angle_wrap(FX(atan2f(-dx, -dz)) - k->yaw);
        }
        /* ganho 3: a velocidade fixa e maior que a do bot e o
         * original gira o heading direto (0,1/f rumo ao link);
         * volante analogico precisa saturar mais cedo na curva
         * p/ nao abrir e sair da pista. */
        in->steer = fx_abs(diff) < FX(0.02f) ? 0
                  : fx_clamp(diff * 3, -FX_ONE, FX_ONE);
        /* colisao-fix: idem bot no loop (reto) */
        if (k->ground_normal[1] < FX_ONE / 2) in->steer = 0;
    }
}

/* ==================================================================
 * Fase 17 frente MapObj: movimento por path/IA + colisao kart x
 * MapObj. Mecanica da decompilacao (inventory/mkds-main,
 * src/Main/MapObjects): GroupFollower (Bezier cubica por
 * segmento PATH/POIT, ping-pong ou wrap, WithSpeeds), init/update
 * por kind, shapes/extents do grpconf.tbl (trailer GRP1; fallback
 * KindData por kind em asset antigo) e respostas de colisao por
 * kind/efeito (normal/star/boo/killer).
 * Unidades internas: fx12 MUNDO DS (modelo = mundo>>4), como o
 * original. Kart: pos modelo fx12 (mundo = pos<<4), yaw rad fx12
 * com frente (-sin,-cos). Objeto: rot_deg[1] e o yaw visual do
 * scene (modelo +Z -> (-sin,cos) em XZ).
 * Limites honestos: sem sombras de MapObj, sem item x MapObj,
 * plataformas (koopa/rotary/bridge) por topo+arrasto em vez da
 * CollisionData completa, flipper/pendulum/second_hand
 * aproximados, teresa/kamome so visuais, TA/WiFi nao modelado.
 * ================================================================== */
static int mo_effect_of(Race *race, int kart_idx);
static s32 mo_mul12(s32 a, s32 b) { return (s32)(((s64)a * b) >> 12); }
static s32 mo_mul24(s32 a, s32 b) { return (s32)(((s64)a * b) >> 24); }
static s32 mo_abs(s32 a) { return a < 0 ? -a : a; }
static u32 mo_rand(Race *race)
{
    race->mapobj_rng = race->mapobj_rng * 1664525u + 1013904223u;
    return race->mapobj_rng >> 8;
}
static int mo_rand_below(Race *race, int n)
{
    if (n <= 0) return 0;
    return (int)(mo_rand(race) % (u32)n);
}
/* seno/cosseno of angle u16 DS (65536 = lap), fx12 */
static s32 mo_sin_u16(int ang)
{
    return FX(sinf((ang & 0xffff) * (6.2831853f / 65536.0f)));
}
static s32 mo_cos_u16(int ang)
{
    return FX(cosf((ang & 0xffff) * (6.2831853f / 65536.0f)));
}
static float mo_yaw_deg_from_step(s32 dx, s32 dz)
{
    if (dx == 0 && dz == 0) return 0.0f;
    return atan2f(-(float)dx, (float)dz) * 57.2957795f;
}
static float mo_wrap_deg(float d)
{
    while (d > 180.0f) d -= 360.0f;
    while (d < -180.0f) d += 360.0f;
    return d;
}
static void mo_kart_fwd(const RaceKart *k, s32 *fx, s32 *fz)
{
    *fx = -fx_sin(k->yaw);
    *fz = -fx_cos(k->yaw);
}
static s32 mo_kart_radius(const RaceData *rd, int kart_idx)
{
    (void)kart_idx;
    if (rd->params_x && rd->param_x_count > 0 &&
        rd->params_x[0].radius > 0)
        return rd->params_x[0].radius;
    if (rd->params && rd->param_count > 0 && rd->params[0].radius > 0)
        return (rd->params[0].radius * (1 << 4));
    return FX(0.50f) * (1 << 4);
}
static const s16 *mo_settings(const RaceData *rd, const RaceMapObj *mo)
{
    static const s16 zero[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    if (rd->obji_x && mo->obji >= 0 && mo->obji < rd->obji_count)
        return rd->obji_x[mo->obji].settings;
    return zero;
}
static float mo_row_scale(const RaceData *rd, int obji, int axis)
{
    if (obji < 0 || obji >= rd->obji_count) return 1.0f;
    float sx = FXF(rd->obji[obji].scale);
    if (sx <= 0.0f) sx = 1.0f;
    if (axis == 0) return sx;
    if (!rd->obji_x) return sx;
    float s = FXF(axis == 1 ? rd->obji_x[obji].scale_y
                            : rd->obji_x[obji].scale_z);
    return s > 0.0f ? s : sx;
}
static void mo_row_pos(const RaceData *rd, const RaceMapObj *mo,
                       s32 out[3])
{
    for (int a = 0; a < 3; a++)
        out[a] = (rd->obji[mo->obji].pos[a] * (1 << 4));
}
static int mo_ground_y(const RaceData *rd, s32 wx, s32 wz, s32 wy_max,
                       s32 *y_out)
{
    fx32 gy;
    int surf;
    if (!race_ground(rd, wx >> 4, wz >> 4, wy_max >> 4, &gy, &surf))
        return 0;
    *y_out = (gy * (1 << 4));
    return 1;
}

/* Shape/extents/resposta conhecidos (KindData + grpconf dump da
 * ROM europeia; ext em unidades mundo DS, antes da escala).
 * collidable = entra no hit-test (push-out e' por kind em
 * mapobj_collide: chama/poca/bolha/fireball2/second_hand dao
 * resp sem empurrar; frente 21: antes collidable=0 pulava o
 * hit-test e esses obstaculos nao danificavam); hit_any = spin
 * velocidade. resp = codigo normal (ver mo_apply_response). */
typedef struct {
    int kind, shape, ext[3], collidable, hit_any, resp;
} MoKindInfo;
static const MoKindInfo mo_kind_table[] = {
    {13, 2, {15, 1, 0}, 1, 0, 5},       /* puddle: hit, without push-out */
    {101, 1, {10, 0, 0}, 0, 0, 0},      /* item box (pickup) */
    {102, 2, {10, 10, 0}, 1, 0, 2},     /* generic */
    {103, 4, {10, 10, 10}, 1, 0, 2},    /* woodbox */
    {104, 1, {12, 0, 0}, 1, 0, 2},
    {105, 0, {0, 0, 0}, 0, 0, 0},       /* balloon (modes.c) */
    {106, 1, {20, 0, 0}, 1, 0, 2},
    {107, 0, {0, 0, 0}, 0, 0, 0},       /* shine (modes.c) */
    {109, 1, {10, 0, 0}, 1, 0, 2},
    {110, 4, {25, 30, 25}, 1, 0, 2},
    {201, 1, {15, 0, 0}, 0, 0, 0},      /* group item box */
    {202, 0, {400, 100, 175}, 0, 0, 2}, /* koopa_block platform */
    {203, 5, {300, 50, 0}, 0, 0, 2},    /* rotary */
    {204, 0, {90, 30, 350}, 0, 0, 2},   /* bridge platform */
    {205, 5, {15, 75, 800}, 1, 1, 4},   /* second_hand: hit, without push-out */
    {206, 5, {300, 50, 0}, 0, 0, 2},
    {207, 5, {112, 0, 0}, 1, 0, 8},     /* pendulum */
    {208, 5, {472, 25, 0}, 0, 0, 2},
    {209, 5, {80, 2150, 0}, 0, 0, 2},
    {210, 0, {0, 0, 0}, 0, 0, 0},       /* dram: without collision */
    {302, 2, {6, 80, 0}, 1, 0, 2},
    {303, 2, {11, 12, 0}, 1, 0, 2},     /* earthen_pipe */
    {304, 2, {6, 40, 0}, 1, 0, 2},
    {312, 2, {5, 100, 0}, 1, 0, 2},
    {313, 0, {0, 0, 0}, 0, 0, 0},       /* kamome: only visual */
    {316, 0, {0, 0, 0}, 0, 0, 0},       /* bakubaku */
    {317, 0, {0, 0, 0}, 0, 0, 0},       /* teresa spawner */
    {324, 5, {1, 100, 0}, 0, 0, 2},
    {325, 2, {7, 100, 0}, 1, 0, 2},
    {326, 2, {5, 100, 0}, 1, 0, 2},
    {328, 2, {5, 100, 0}, 1, 0, 2},
    {330, 2, {5, 100, 0}, 1, 0, 2},
    {335, 2, {8, 100, 0}, 1, 0, 2},
    {336, 2, {12, 100, 0}, 1, 0, 2},
    {342, 2, {5, 100, 0}, 1, 0, 2},
    {344, 0, {0, 0, 0}, 0, 0, 0},       /* airship */
    {401, 2, {8, 10, 0}, 1, 0, 4},      /* kuribo */
    {402, 1, {27, 0, 0}, 1, 0, 10},     /* rock */
    {403, 2, {36, 45, 0}, 1, 0, 2},     /* dossun */
    {405, 5, {76, 0, 0}, 1, 0, 9},      /* truck */
    {406, 1, {27, 0, 0}, 1, 0, 10},     /* wanwan chain */
    {407, 2, {5, 10, 0}, 1, 0, 2},      /* wanwan chain post */
    {408, 1, {15, 0, 0}, 1, 0, 5},      /* bubble: hit, without push-out */
    {409, 1, {9, 0, 0}, 1, 0, 7},       /* choropu */
    {410, 5, {25, 0, 0}, 1, 0, 9},      /* car */
    {411, 1, {10, 0, 0}, 1, 0, 4},      /* pukupuku */
    {412, 5, {50, 0, 0}, 1, 0, 9},      /* bus */
    {413, 2, {4, 15, 0}, 1, 0, 10},     /* sman */
    {414, 4, {50, 40, 25}, 1, 0, 2},    /* kanoke */
    {415, 1, {8, 0, 0}, 0, 0, 12},      /* basabasa (pool) */
    {416, 0, {0, 0, 0}, 0, 0, 0},       /* basabasa burst */
    {417, 0, {0, 0, 0}, 0, 0, 0},       /* ns_killer1 */
    {418, 1, {15, 0, 0}, 0, 0, 10},     /* ns_killer2 (pool) */
    {419, 2, {25, 280, 0}, 1, 0, 2},    /* move_tree */
    {420, 2, {15, 80, 0}, 1, 0, 5},     /* burner: hit, without push-out */
    {421, 1, {27, 0, 0}, 1, 0, 10},     /* wanwan path */
    {422, 2, {8, 18, 0}, 1, 0, 4},      /* ob_pakkun */
    {423, 5, {12, 15, 0}, 1, 1, 7},     /* cover/poo */
    {424, 5, {10, 20, 0}, 1, 0, 12},    /* bound */
    {425, 5, {200, 0, 0}, 1, 0, 2},     /* flipper */
    {426, 0, {0, 0, 0}, 0, 0, 0},       /* pakkun */
    {427, 1, {15, 0, 0}, 0, 0, 5},      /* pakkun spit (pool) */
    {428, 1, {6, 0, 0}, 1, 0, 4},       /* crab */
    {429, 0, {0, 0, 0}, 0, 0, 0},       /* sun */
    {430, 1, {10, 0, 0}, 0, 0, 5},      /* sun fireball (pool) */
    {431, 5, {200, 0, 0}, 1, 0, 5},     /* fireball2: hit, without push-out */
    {432, 1, {10, 0, 0}, 1, 0, 10},     /* iron ball */
    {433, 1, {27, 0, 0}, 1, 0, 10},     /* rock2 */
    {434, 2, {10, 80, 0}, 1, 0, 9},     /* sanbo */
    {435, 0, {0, 0, 0}, 0, 0, 0},       /* iron ball draw-only */
    {436, 5, {10, 20, 0}, 1, 0, 12},    /* cream */
    {437, 5, {10, 20, 0}, 1, 0, 12},    /* berry */
    {501, 5, {100, 0, 0}, 1, 0, 2},
    {502, 5, {100, 0, 0}, 1, 0, 2},
    {503, 5, {100, 0, 0}, 1, 0, 2},
    {504, 5, {100, 0, 0}, 1, 0, 2},
    {505, 5, {100, 0, 0}, 1, 0, 2},
    {506, 5, {100, 0, 0}, 1, 0, 2},
    {507, 5, {100, 0, 0}, 1, 0, 2},
    {508, 5, {100, 0, 0}, 1, 0, 2},
    {509, 5, {100, 0, 0}, 1, 0, 2},
    {510, 5, {100, 0, 0}, 1, 0, 2},
};
static const MoKindInfo *mo_kind_info(int kind)
{
    for (unsigned i = 0; i < sizeof(mo_kind_table) /
             sizeof(mo_kind_table[0]); i++)
        if (mo_kind_table[i].kind == kind) return &mo_kind_table[i];
    return NULL;
}
static int mo_response_for(int kind, int effect)
{
    const MoKindInfo *info = mo_kind_info(kind);
    int resp = info ? info->resp : 0;
    if (effect == 2) return 0; /* boo: intangivel */
    if (effect == 1 || effect == 3) {
        /* star/killer nao gira: first-response dos smashaveis ja
         * tratou; resto vira contato simples com push-out */
        if (resp >= 3) return 2;
    }
    if (kind == 409 && (effect == 1 || effect == 3)) return 2;
    if (kind == 423 && (effect == 1 || effect == 3)) return 1;
    return resp;
}
/* kinds desenhados a partir do state (main skips anim/estatico) */
int race_mapobj_kind_draws_from_state(int kind)
{
    switch (kind) {
    case 103: case 105: case 107: case 202: case 203: case 204:
    case 205: case 206: case 207: case 208: case 209: case 303:
    case 313: case 316: case 401: case 402: case 403: case 405:
    case 406: case 408: case 409: case 410: case 411: case 412:
    case 413: case 414: case 417: case 419: case 420: case 421:
    case 344: case 422: case 423: case 424: case 425: case 426:
    case 428:
    case 429: case 431: case 432: case 433: case 434: case 435:
    case 436: case 437:
        return 1;
    default:
        return 0;
    }
}

/* ---- GroupFollower ---- */
static int mo_group_start(const RaceData *rd, int group,
                          int *count_out, int *wraps_out)
{
    if (!rd->path || !rd->poit || group < 0 ||
        group >= rd->path_count)
        return -1;
    int start = 0;
    for (int g = 0; g < group; g++) start += rd->path[g].entry_count;
    int count = rd->path[group].entry_count;
    if (count < 2 || start + count > rd->poit_count) return -1;
    if (count_out) *count_out = count;
    if (wraps_out) *wraps_out = rd->path[group].wraps != 0;
    return start;
}
static const RacePoit *mo_entry(const RaceData *rd,
                                const RaceMapObj *mo, int local)
{
    static const RacePoit zero = {{0, 0, 0}, 0, 0, 0, 0, 0};
    if (!rd->poit || mo->group_start < 0) return &zero;
    int idx = mo->group_start + local;
    if (idx < 0 || idx >= rd->poit_count) return &zero;
    return &rd->poit[idx];
}
static void mo_entry_pos(const RaceData *rd, int group_start,
                         int local, s32 out[3])
{
    const RacePoit *p = &rd->poit[group_start + local];
    for (int a = 0; a < 3; a++) out[a] = (p->pos[a] * (1 << 4));
}
static int mo_seg_next(const RaceMapObj *mo, int entry, int dir)
{
    int n = entry + dir;
    if (mo->wraps) {
        if (n >= mo->entry_count) n = 0;
        if (n < 0) n = mo->entry_count - 1;
        return n;
    }
    if (n < 0 || n >= mo->entry_count) return -1;
    return n;
}
static void mo_build_segment(const RaceData *rd, RaceMapObj *mo)
{
    s32 p0[3], p3[3];
    mo_entry_pos(rd, mo->group_start, mo->from_entry, p0);
    mo_entry_pos(rd, mo->group_start, mo->to_entry, p3);
    for (int a = 0; a < 3; a++) {
        mo->seg_pts[0][a] = p0[a];
        mo->seg_pts[3][a] = p3[a];
        mo->seg_pts[1][a] = p0[a] + (p3[a] - p0[a]) / 3;
        mo->seg_pts[2][a] = p0[a] + 2 * (p3[a] - p0[a]) / 3;
    }
    s64 d2 = 0;
    s32 dir[3];
    for (int a = 0; a < 3; a++) {
        dir[a] = p3[a] - p0[a];
        d2 += (s64)dir[a] * dir[a];
    }
    s32 len = (s32)isqrt64(d2);
    mo->prog_len = len;
    mo->inv_len = len > 0 ? (s32)(((s64)0x1000000 * (1 << 12)) / len) : 0;
    if (len <= 0 || mo->entry_count == 2) return;
    s32 ndir[3];
    for (int a = 0; a < 3; a++)
        ndir[a] = (s32)(((s64)dir[a] * (1 << 12)) / len);
    /* point of controller inicial by the direction do segment previous */
    int prev = mo_seg_next(mo, mo->from_entry,
                           mo->forward ? -1 : 1);
    if (prev >= 0) {
        s32 pp[3];
        mo_entry_pos(rd, mo->group_start, prev, pp);
        s32 pd[3];
        s64 pd2 = 0;
        for (int a = 0; a < 3; a++) {
            pd[a] = p0[a] - pp[a];
            pd2 += (s64)pd[a] * pd[a];
        }
        s32 plen = (s32)isqrt64(pd2);
        if (plen > 0) {
            s32 pdir[3];
            for (int a = 0; a < 3; a++)
                pdir[a] = (s32)(((s64)pd[a] * (1 << 12)) / plen);
            s32 dot = mo_mul12(ndir[0], pdir[0]) +
                      mo_mul12(ndir[1], pdir[1]) +
                      mo_mul12(ndir[2], pdir[2]);
            s32 bend = (FX_ONE - dot) >> 1;
            if (bend < 0) bend = 0;
            s32 extra = mo_mul12(len, bend);
            mo->prog_len += extra;
            s32 slope_len = len + extra;
            for (int a = 0; a < 3; a++)
                mo->seg_pts[1][a] = p0[a] +
                    mo_mul12(mo_mul12(pdir[a], slope_len), 0x555);
        }
    }
    int next = mo_seg_next(mo, mo->to_entry, mo->forward ? 1 : -1);
    if (next >= 0) {
        s32 np[3];
        mo_entry_pos(rd, mo->group_start, next, np);
        s32 nd[3];
        s64 nd2 = 0;
        for (int a = 0; a < 3; a++) {
            nd[a] = np[a] - p3[a];
            nd2 += (s64)nd[a] * nd[a];
        }
        s32 nlen = (s32)isqrt64(nd2);
        if (nlen > 0) {
            s32 ndir2[3];
            for (int a = 0; a < 3; a++)
                ndir2[a] = (s32)(((s64)nd[a] * (1 << 12)) / nlen);
            s32 dot = mo_mul12(ndir[0], ndir2[0]) +
                      mo_mul12(ndir[1], ndir2[1]) +
                      mo_mul12(ndir[2], ndir2[2]);
            s32 bend = (FX_ONE - dot) >> 1;
            if (bend < 0) bend = 0;
            s32 extra = mo_mul12(len, bend);
            mo->prog_len += extra;
            s32 slope_len = len + extra;
            for (int a = 0; a < 3; a++)
                mo->seg_pts[2][a] = p3[a] -
                    mo_mul12(mo_mul12(ndir2[a], slope_len), 0x555);
        }
    }
    mo->inv_len = mo->prog_len > 0
        ? (s32)(((s64)0x1000000 * (1 << 12)) / mo->prog_len) : 0;
}
static void mo_follower_setup(const RaceData *rd, RaceMapObj *mo,
                              int entry, int forward)
{
    if (mo->group < 0) return;
    if (entry < 0) entry = 0;
    if (entry >= mo->entry_count) entry = mo->entry_count - 1;
    mo->forward = forward ? 1 : 0;
    mo->from_entry = entry;
    int to = mo_seg_next(mo, entry, forward ? 1 : -1);
    if (to < 0) { /* ponta: inverte */
        mo->forward = !forward;
        to = mo_seg_next(mo, entry, mo->forward ? 1 : -1);
        if (to < 0) to = entry;
    }
    mo->to_entry = to;
    mo->seg = entry;
    mo->progress = 0;
    mo_build_segment(rd, mo);
    mo->prog_step = mo_mul12(mo->speed, mo->inv_len);
}
static void mo_follower_set_speed(RaceMapObj *mo, s32 speed)
{
    mo->speed = speed;
    mo->prog_step = mo_mul12(speed, mo->inv_len);
}
/* advances; returns 1 if cruzou/tocou ponta of segment */
static int mo_follower_advance(const RaceData *rd, RaceMapObj *mo)
{
    if (mo->group < 0 || mo->prog_len <= 0) return 0;
    mo->progress += mo->prog_step;
    if (mo->progress < 0x1000000) return 0;
    s32 over = mo->progress - 0x1000000;
    int from = mo->to_entry;
    int to = mo_seg_next(mo, from, mo->forward ? 1 : -1);
    if (to < 0) {
        mo->forward = !mo->forward;
        to = mo_seg_next(mo, from, mo->forward ? 1 : -1);
        if (to < 0) to = from;
    }
    s32 old_len = mo->prog_len;
    mo->from_entry = from;
    mo->to_entry = to;
    mo->seg = from;
    mo_build_segment(rd, mo);
    mo->prog_step = mo_mul12(mo->speed, mo->inv_len);
    s32 over_dist = mo_mul24(over, old_len);
    mo->progress = mo_mul12(over_dist, mo->inv_len);
    if (mo->progress >= 0x1000000) mo->progress = 0xfffff0;
    return 1;
}
static void mo_follower_curve_pos(const RaceMapObj *mo, s32 out[3])
{
    s32 t = mo->progress >> 12; /* fx12 */
    s32 u = FX_ONE - t;
    s32 w0 = mo_mul12(mo_mul12(u, u), u);
    s32 w1 = 3 * mo_mul12(mo_mul12(u, u), t);
    s32 w2 = 3 * mo_mul12(mo_mul12(u, t), t);
    s32 w3 = mo_mul12(mo_mul12(t, t), t);
    for (int a = 0; a < 3; a++) {
        s64 v = (s64)w0 * mo->seg_pts[0][a] +
                (s64)w1 * mo->seg_pts[1][a] +
                (s64)w2 * mo->seg_pts[2][a] +
                (s64)w3 * mo->seg_pts[3][a];
        out[a] = (s32)(v >> 12);
    }
}
static void mo_follower_linear_pos(const RaceMapObj *mo, s32 out[3])
{
    s32 t = mo->progress >> 12;
    for (int a = 0; a < 3; a++)
        out[a] = mo->seg_pts[0][a] +
            mo_mul12(mo->seg_pts[3][a] - mo->seg_pts[0][a], t);
}
static void mo_follower_xz_curve_y_linear(const RaceMapObj *mo,
                                          s32 out[3])
{
    s32 c[3], l[3];
    mo_follower_curve_pos(mo, c);
    mo_follower_linear_pos(mo, l);
    out[0] = c[0]; out[1] = l[1]; out[2] = c[2];
}
static s32 mo_withspeeds_entry_speed(const RaceData *rd,
                                     const RaceMapObj *mo, int entry)
{
    const RacePoit *e = mo_entry(rd, mo, entry);
    s32 per = mo->base_speed / 100;
    if (e->value != 0) return per * e->value;
    return per * mo->speed_percent;
}
static int mo_withspeeds_advance(const RaceData *rd, RaceMapObj *mo)
{
    s32 t = mo->progress >> 12;
    s32 speed = mo->from_speed +
        mo_mul12(mo->to_speed - mo->from_speed, t);
    mo_follower_set_speed(mo, speed);
    int crossed = mo_follower_advance(rd, mo);
    if (crossed) {
        mo->from_speed = mo_withspeeds_entry_speed(rd, mo,
                                                   mo->from_entry);
        mo->to_speed = mo_withspeeds_entry_speed(rd, mo,
                                                 mo->to_entry);
    }
    return crossed;
}
static void mo_withspeeds_setup(const RaceData *rd, RaceMapObj *mo,
                                int entry, s32 base, int percent)
{
    mo->base_speed = base;
    mo->speed_percent = percent;
    mo_follower_setup(rd, mo, entry, 1);
    mo->from_speed = mo_withspeeds_entry_speed(rd, mo, mo->from_entry);
    mo->to_speed = mo_withspeeds_entry_speed(rd, mo, mo->to_entry);
    mo_follower_set_speed(mo, mo->from_speed);
}
/* follower of pool (cuspe do pakkun) */
static int mo_pool_follower_advance(Race *race, RaceMapObjPool *p,
                                    s32 out[3])
{
    const RaceData *rd = race->data;
    RaceMapObj tmp;
    memset(&tmp, 0, sizeof tmp);
    tmp.group = p->follower_group;
    tmp.group_start = p->group_start;
    tmp.entry_count = p->entry_count;
    tmp.wraps = p->wraps;
    tmp.from_entry = p->follower_from;
    tmp.to_entry = p->follower_to;
    tmp.forward = p->follower_forward;
    tmp.progress = p->follower_progress;
    tmp.speed = p->follower_speed;
    memcpy(tmp.seg_pts, p->seg_pts, sizeof tmp.seg_pts);
    tmp.prog_len = p->prog_len;
    tmp.inv_len = p->inv_len;
    tmp.prog_step = mo_mul12(tmp.speed, tmp.inv_len);
    int crossed = mo_follower_advance(rd, &tmp);
    mo_follower_curve_pos(&tmp, out);
    p->follower_from = tmp.from_entry;
    p->follower_to = tmp.to_entry;
    p->follower_forward = tmp.forward;
    p->follower_progress = tmp.progress;
    memcpy(p->seg_pts, tmp.seg_pts, sizeof p->seg_pts);
    p->prog_len = tmp.prog_len;
    p->inv_len = tmp.inv_len;
    return crossed;
}
static RaceMapObjPool *mo_pool_alloc(RaceMapObjPool *pool, int n,
                                     int kind, int owner)
{
    for (int i = 0; i < n; i++) {
        if (pool[i].active) continue;
        memset(&pool[i], 0, sizeof pool[i]);
        pool[i].active = 1;
        pool[i].kind = kind;
        pool[i].owner = owner;
        pool[i].alpha = 31;
        pool[i].scale[0] = pool[i].scale[1] = pool[i].scale[2] = 1.0f;
        return &pool[i];
    }
    return NULL;
}


/* ---- init by kind ---- */
static void mo_resolve_shape(const RaceData *rd, RaceMapObj *mo)
{
    const MoKindInfo *info = mo_kind_info(mo->kind);
    int shape = info ? info->shape : 0;
    int ext[3] = {0, 0, 0};
    if (info) { ext[0] = info->ext[0]; ext[1] = info->ext[1];
                ext[2] = info->ext[2]; }
    mo->collidable = info ? info->collidable : 0;
    /* GRP1: shapeKind != 0 sobrescreve shape/extents */
    if (rd->grpconf) {
        for (int i = 0; i < rd->grpconf_count; i++) {
            if (rd->grpconf[i].kind != mo->kind) continue;
            if (rd->grpconf[i].shape_kind != 0) {
                shape = rd->grpconf[i].shape_kind;
                ext[0] = rd->grpconf[i].extent_x;
                ext[1] = rd->grpconf[i].extent_y;
                ext[2] = rd->grpconf[i].extent_z;
            }
            break;
        }
    }
    mo->shape = shape;
    for (int a = 0; a < 3; a++)
        mo->extent[a] = (s32)(ext[a] * 4096.0f *
                              mo_row_scale(rd, mo->obji, a));
    if (shape == 0) mo->collidable = 0;
    if (mo->kind == 202 || mo->kind == 203 || mo->kind == 204 ||
        mo->kind == 206 || mo->kind == 208 || mo->kind == 209)
        mo->collidable = 1; /* platform: hit own */
}
static void mo_init_kind(Race *race, RaceMapObj *mo)
{
    const RaceData *rd = race->data;
    const s16 *set = mo_settings(rd, mo);
    s32 row[3];
    mo_row_pos(rd, mo, row);
    mo->pos[0] = row[0]; mo->pos[1] = row[1]; mo->pos[2] = row[2];
    mo->aux_pos[0] = row[0]; mo->aux_pos[1] = row[1];
    mo->aux_pos[2] = row[2];
    mo->visible = 1;
    mo->alpha = 31;
    mo->scale[0] = mo_row_scale(rd, mo->obji, 0);
    mo->scale[1] = mo_row_scale(rd, mo->obji, 1);
    mo->scale[2] = mo_row_scale(rd, mo->obji, 2);
    mo->rot_deg[0] = rd->obji_x ? FXF(rd->obji_x[mo->obji].rot_x_deg)
                                : 0.0f;
    mo->rot_deg[1] = FXF(rd->obji[mo->obji].yaw_deg);
    mo->rot_deg[2] = rd->obji_x ? FXF(rd->obji_x[mo->obji].rot_z_deg)
                                : 0.0f;
    mo_resolve_shape(rd, mo);
    int grp = rd->obji_x ? rd->obji_x[mo->obji].group_index : -1;
    mo->group = -1;
    if (grp >= 0) {
        int cnt, wraps;
        int start = mo_group_start(rd, grp, &cnt, &wraps);
        if (start >= 0) {
            mo->group = grp;
            mo->group_start = start;
            mo->entry_count = cnt;
            mo->wraps = wraps;
            mo->seg_count = wraps ? cnt : cnt - 1;
        }
    }
    mo->active = 1;
    switch (mo->kind) {
    case 101:
        mo->pos[1] = row[1] + 0xc000;
        mo->collidable = 0;
        break;
    case 201:
        mo->collidable = 0;
        if (mo->group >= 0) {
            mo_withspeeds_setup(rd, mo, set[4], 0x3000, set[0]);
            s32 p[3];
            mo_follower_curve_pos(mo, p);
            mo->pos[0] = p[0]; mo->pos[2] = p[2];
            mo->pos[1] = p[1] + 0x10000;
        } else {
            mo->pos[1] = row[1] + 0xc000;
        }
        break;
    case 405: case 410: case 412: /* veiculos */
        if (mo->group >= 0) {
            mo_follower_setup(rd, mo, set[1], 1);
            mo_follower_set_speed(mo, set[0] * 0x3000 / 100);
            s32 p[3];
            mo_follower_xz_curve_y_linear(mo, p);
            mo->pos[0] = p[0]; mo->pos[1] = p[1]; mo->pos[2] = p[2];
        }
        mo->aux[0] = set[0] * 0xfa / 100; /* blend do yaw */
        break;
    case 401: /* kuribo */
        if (mo->group >= 0) {
            mo_follower_setup(rd, mo, set[3], 1);
            mo_follower_set_speed(mo, ((set[0] * (1 << 11))) / 100);
            s32 p[3];
            mo_follower_curve_pos(mo, p);
            mo->pos[0] = p[0]; mo->pos[1] = p[1]; mo->pos[2] = p[2];
        }
        mo->aux_f[0] = 1.0f; /* scaleY visual */
        break;
    case 402: case 433: /* rock */
        mo->aux[0] = set[0]; /* delay of reset */
        mo->aux[1] = set[2]; /* bounce % */
        mo->aux_f[0] = 1.0f; /* scale current */
        mo->aux_f[1] = 1.0f + set[4] / 1000.0f;
        mo->aux_f[2] = set[3] / 60000.0f; /* crescimento/frame */
        if (mo->group >= 0) {
            mo_withspeeds_setup(rd, mo, 0, 0x3000, set[1]);
            s32 p[3];
            mo_follower_xz_curve_y_linear(mo, p);
            mo->pos[0] = p[0]; mo->pos[1] = p[1]; mo->pos[2] = p[2];
            mo->aux_pos[1] = p[1];
        }
        if (set[5] > 0) {
            mo->timer = set[5];
            mo->visible = 0;
            mo->disabled = 1;
            mo->state = 1; /* waiting aparecer */
        }
        break;
    case 403: /* dossun */
        mo->aux[0] = set[0] ? 0xc00 : 0x3000;
        if (mo->group >= 0) {
            mo_follower_setup(rd, mo, set[1], 1);
            mo_follower_set_speed(mo, mo->aux[0]);
            s32 p[3];
            mo_follower_linear_pos(mo, p);
            mo->pos[0] = p[0]; mo->pos[2] = p[2];
            mo->pos[1] = p[1] + (s32)(mo->scale[1] * 0x2d000);
        }
        mo->state = 1; /* follow */
        break;
    case 202: /* koopa_block */
        mo->aux[0] = set[0] * 4096 / 100;
        if (mo->group >= 0) {
            mo_follower_setup(rd, mo, 0, 1);
            mo_follower_set_speed(mo, mo->aux[0]);
            s32 p[3];
            mo_follower_linear_pos(mo, p);
            mo->pos[0] = p[0]; mo->pos[1] = p[1]; mo->pos[2] = p[2];
        }
        break;
    case 421: /* wanwan path */
        if (mo->group >= 0) {
            mo_withspeeds_setup(rd, mo, 0, 0x3000, set[0]);
            s32 p[3];
            mo_follower_curve_pos(mo, p);
            mo->pos[0] = p[0]; mo->pos[2] = p[2];
            mo->aux_pos[1] = p[1];
            mo->pos[1] = p[1] + (s32)(mo->scale[1] * 0x1e000) -
                         0x7000;
        }
        break;
    case 406: /* wanwan chain */
        mo->aux[0] = set[0] * 0x3000 >> 2;      /* radiusLimit */
        mo->aux[1] = (set[1] * (1 << 12));              /* detect */
        mo->aux[2] = (set[0] * (1 << 12));              /* maxRadius */
        mo->aux_pos[0] = row[0]; mo->aux_pos[2] = row[2];
        mo->aux_pos[1] = row[1];
        mo->pos[1] = row[1] + (s32)(mo->scale[1] * 0x1e000) - 0x7000;
        mo->state = 0; /* roam */
        mo->timer = 60;
        break;
    case 424: case 436: case 437: /* bound/cream/berry */
        if (mo->group >= 0) {
            mo_follower_setup(rd, mo, 0, 1);
            mo_follower_set_speed(mo, 0x3000);
            s32 p[3];
            mo_follower_curve_pos(mo, p);
            mo->pos[0] = p[0]; mo->pos[1] = p[1]; mo->pos[2] = p[2];
        }
        mo->aux_f[0] = mo->aux_f[1] = 1.0f;
        break;
    case 420: { /* burner */
        mo->aux[0] = mo->extent[1];
        int steady = set[0] == 0 && set[1] == 0 && set[2] == 0;
        if (mo->group >= 0) {
            mo_follower_setup(rd, mo, 0, 1);
            mo_follower_set_speed(mo, set[3] * 4096 / 100);
            s32 p[3];
            mo_follower_linear_pos(mo, p);
            mo->pos[0] = p[0]; mo->pos[2] = p[2];
            mo->aux_pos[1] = p[1];
        }
        if (steady) {
            mo->state = 4;
            mo->aux_f[0] = 1.0f;
        } else if (set[2] <= 1) {
            /* InitMkdEfBurnerObjects: stateFrames(1) >= settings[2]
             * -> GROW ja no init (t14: 1o burner settings[2]=0) */
            mo->state = 1;
            mo->aux_f[0] = 0.0f;
            mo->visible = 0;
        } else {
            mo->state = 0;
            mo->timer = set[1];
            mo->aux_f[0] = 0.0f;
            mo->disabled = 1;
            mo->visible = 0;
        }
        mo->extent[1] = (s32)(mo->aux[0] * mo->aux_f[0]);
        mo->pos[1] = mo->aux_pos[1] - mo->extent[1];
        break;
    }
    case 428: /* crab */
        if (mo->group >= 0) {
            mo_follower_setup(rd, mo, 0, 1);
            mo_follower_set_speed(mo, 0x800);
            s32 p[3];
            mo_follower_linear_pos(mo, p);
            mo->pos[0] = p[0]; mo->pos[1] = p[1]; mo->pos[2] = p[2];
            mo->aux_pos[1] = p[1];
        }
        mo->state = 1;
        break;
    case 434: /* sanbo */
        mo->aux[0] = set[0] * 4096 / 100;
        mo->aux[1] = 4; /* pecas */
        if (mo->group >= 0) {
            mo_follower_setup(rd, mo, 0, 1);
            mo_follower_set_speed(mo, mo->aux[0]);
            s32 p[3];
            if (mo->wraps) mo_follower_curve_pos(mo, p);
            else mo_follower_linear_pos(mo, p);
            mo->pos[0] = p[0]; mo->pos[1] = p[1]; mo->pos[2] = p[2];
        }
        break;
    case 432: case 435: /* iron ball */
        mo->aux[0] = set[0] * 0xa000 / 100; /* normal */
        mo->aux[1] = set[0] * 0x5000 / 100; /* slow */
        mo->aux[2] = mo->aux[0];
        mo->aux[5] = (set[1] + 0x176f) / 6000 + 1; /* lap target */
        if (mo->group >= 0) {
            mo_follower_setup(rd, mo, 0, 1);
            s32 p[3];
            mo_follower_curve_pos(mo, p);
            mo->aux_pos[0] = p[0]; mo->aux_pos[2] = p[2];
            mo->aux_pos[1] = p[1] + 0x1000;
            mo->pos[0] = p[0]; mo->pos[2] = p[2];
            mo->pos[1] = mo->aux_pos[1] + mo->extent[0];
        }
        if (mo->kind == 435) {
            mo->collidable = 0;
            mo->state = 2;
        } else {
            mo->state = 0; /* wait start */
            mo->disabled = 1;
            mo->visible = 0;
        }
        break;
    case 419: /* move_tree */
        mo->aux[0] = set[0] * 4096 / 100;
        if (mo->group >= 0) {
            mo_follower_setup(rd, mo, 0, 1);
            mo_follower_set_speed(mo, mo->aux[0]);
            s32 p[3];
            mo_follower_linear_pos(mo, p);
            mo->pos[0] = p[0]; mo->pos[1] = p[1]; mo->pos[2] = p[2];
        }
        mo->state = 1;
        break;
    case 344: /* airship */
        if (mo->group >= 0) {
            mo_follower_setup(rd, mo, 0, 1);
            mo_follower_set_speed(mo, set[0] * 0x5000 / 100);
            s32 p[3];
            mo_follower_curve_pos(mo, p);
            mo->aux[0] = row[1] - p[1];
            mo->pos[0] = p[0]; mo->pos[2] = p[2];
            mo->pos[1] = row[1];
        }
        mo->aux[1] = set[1] ? -0x80000 : 0;
        mo->state = set[1] ? 0 : 1;
        mo->collidable = 0;
        break;
    case 316: /* bakubaku */
        mo->pos[1] = row[1] - 0x32000;
        mo->collidable = 0;
        break;
    case 417: /* ns_killer1 */
        if (mo->group >= 0) {
            mo_follower_setup(rd, mo, 0, 1);
            mo_follower_set_speed(mo, 0x2000);
            s32 p[3];
            mo_follower_linear_pos(mo, p);
            mo->pos[0] = p[0]; mo->pos[1] = p[1]; mo->pos[2] = p[2];
        }
        mo->state = 1;
        mo->collidable = 0;
        break;
    case 429: /* sun */
        if (mo->group >= 0) {
            mo_follower_setup(rd, mo, 0, 1);
            mo_follower_set_speed(mo, 0x3c000);
            s32 p[3];
            mo_follower_linear_pos(mo, p);
            mo->pos[0] = p[0]; mo->pos[1] = p[1]; mo->pos[2] = p[2];
        }
        mo->state = 0;
        mo->collidable = 0;
        break;
    case 431: /* fireball2 */
        mo->aux[0] = set[0] > 0 ? set[0] : 1; /* rows */
        mo->aux[1] = set[1];                  /* radius world */
        mo->aux[2] = set[2] * 0x16c / 100;    /* angulo/frame u16 */
        mo->aux[3] = set[3] + 1;              /* elementos/row */
        break;
    case 409: /* choropu */
        mo->aux_pos[1] = row[1] - 0x12000; /* bottom */
        mo->aux[0] = row[1] - 0x18000;     /* lowest */
        mo->aux[1] = set[0];               /* repeat delay */
        mo->timer = set[1];
        mo->pos[1] = mo->aux_pos[1];
        mo->state = 0;
        break;
    case 411: /* pukupuku */
        mo->aux_pos[0] = row[0]; mo->aux_pos[2] = row[2];
        mo->aux_pos[1] = row[1];
        mo->aux[1] = 0x2000;
        break;
    case 413: /* sman */
        mo->aux_f[0] = mo->scale[1] * (0xf333 / 65536.0f);
        mo->aux_f[1] = mo->aux_f[0];
        break;
    case 422: /* ob_pakkun */
        mo->pos[1] = row[1] + (s32)(mo->scale[1] * 0xa000);
        mo->aux_pos[1] = mo->pos[1] - 0x18000;
        break;
    case 303: /* earthen_pipe */
        mo->pos[1] = row[1] + (s32)(mo->scale[1] * 0xd000);
        mo->aux_pos[1] = mo->pos[1] - 0xc0000;
        break;
    case 423: /* cover */
        mo->aux[0] = 0x2000;
        mo->timer = set[0] + mo_rand_below(race, 61) - 30;
        if (mo->timer < 1) mo->timer = 1;
        break;
    case 408: /* bubble */
        mo->aux_pos[1] = row[1] - 0x10000;
        mo->pos[1] = mo->aux_pos[1];
        mo->timer = set[0];
        mo->visible = 0;
        mo->disabled = 1;
        break;
    case 416: /* basabasa burst */
        mo->visible = 0;
        mo->collidable = 0;
        break;
    case 414: /* kanoke */
        break;
    case 317: /* teresa spawner */
        mo->visible = 0;
        mo->collidable = 0;
        break;
    case 426: /* pakkun */
        mo->aux_f[0] = 1.0f; /* scale of the cabeca */
        mo->aux_f[1] = mo->rot_deg[1];
        mo->collidable = 0;
        break;
    case 313: /* kamome (hipotese documentada) */
        if (mo->group >= 0) {
            mo_follower_setup(rd, mo, 0, 1);
            mo_follower_set_speed(mo, set[0] * 0x3000 / 100);
            s32 p[3];
            mo_follower_curve_pos(mo, p);
            mo->pos[0] = p[0]; mo->pos[1] = p[1]; mo->pos[2] = p[2];
        }
        mo->collidable = 0;
        break;
    case 103: /* woodbox */
        mo->pos[1] = row[1] + mo->extent[0];
        mo->aux_pos[0] = mo->pos[0];
        mo->aux_pos[1] = mo->pos[1];
        mo->aux_pos[2] = mo->pos[2];
        mo->aux[0] = FX(0.35f); /* limiar of speed model */
        break;
    case 203: case 204: case 205: case 206: case 207:
    case 208: case 209: case 425:
        break; /* angulos no update */
    case 105: case 107:
        mo->collidable = 0; /* logic Battle in modes.c */
        break;
    default:
        break;
    }
    for (int a = 0; a < 3; a++) {
        mo->prev_pos[a] = mo->pos[a];
        mo->step[a] = 0;
    }
}
static void mapobj_init(Race *race)
{
    const RaceData *rd = race->data;
    race->mapobj_count = 0;
    race->mapobj_frame = 0;
    race->mapobj_bob_angle = 0;
    race->mapobj_rng = 0x4D4B4453u;
    if (!rd) return;
    int n = rd->obji_count;
    if (n > RACE_MAX_OBJI) n = RACE_MAX_OBJI;
    race->mapobj_count = n;
    for (int i = 0; i < n; i++) {
        RaceMapObj *mo = &race->mapobj[i];
        memset(mo, 0, sizeof *mo);
        mo->kind = rd->obji[i].id;
        mo->obji = i;
        mo->group = -1;
        mo_init_kind(race, mo);
    }
}

/* ---- spawns of pool ---- */
static void mo_spawn_basabasa(Race *race, const s32 pos[3],
                              const s32 vel[3], int fall_base,
                              int glide_base, int owner)
{
    RaceMapObjPool *b = mo_pool_alloc(race->pool_basabasa,
        RACE_MAPOBJ_POOL_BASABASA, 415, owner);
    if (!b) return;
    b->pos[0] = pos[0]; b->pos[1] = pos[1]; b->pos[2] = pos[2];
    b->vel[0] = vel[0]; b->vel[1] = vel[1]; b->vel[2] = vel[2];
    b->rot_deg[1] = mo_yaw_deg_from_step(vel[0], vel[2]);
    b->aux[0] = mo_rand_below(race, 30); /* delay */
    b->aux[1] = fall_base * 4;
    b->aux[2] = glide_base * 4;
    b->disabled = 1;
    b->alpha = 0;
}
static void mo_spawn_nskiller(Race *race, RaceMapObj *mo)
{
    RaceMapObjPool *p = mo_pool_alloc(race->pool_nskiller,
        RACE_MAPOBJ_POOL_NSKILLER, 418, mo->obji);
    if (!p) return;
    float yaw = mo->rot_deg[1] * 0.01745329252f;
    p->pos[0] = mo->pos[0];
    p->pos[1] = mo->pos[1] + 0x2a000;
    p->pos[2] = mo->pos[2];
    p->step[0] = mo_mul12(FX(-sinf(yaw)), 0x6000);
    p->step[2] = mo_mul12(FX(cosf(yaw)), 0x6000);
    p->step[1] = 0;
    p->rot_deg[1] = mo->rot_deg[1];
    p->timer = 600;
}
static void mo_spawn_sunfire(Race *race, RaceMapObj *mo,
                             const s32 dir[3])
{
    RaceMapObjPool *p = mo_pool_alloc(race->pool_sunfire,
        RACE_MAPOBJ_POOL_SUNFIRE, 430, mo->obji);
    if (!p) return;
    p->pos[0] = mo->pos[0]; p->pos[1] = mo->pos[1] - 0x1e000;
    p->pos[2] = mo->pos[2];
    p->step[0] = mo_mul12(dir[0], 0x2000);
    p->step[1] = mo_mul12(dir[1], 0x2000);
    p->step[2] = mo_mul12(dir[2], 0x2000);
    p->aux[0] = p->pos[0]; p->aux[1] = p->pos[2]; /* mStartPos */
    p->timer = 450;
    p->state = 1;
}
static void mo_spawn_spit(Race *race, RaceMapObj *mo, int group,
                          s32 height_off)
{
    const RaceData *rd = race->data;
    int cnt, wraps;
    int start = mo_group_start(rd, group, &cnt, &wraps);
    if (start < 0) return;
    RaceMapObjPool *p = mo_pool_alloc(race->pool_spit,
        RACE_MAPOBJ_POOL_SPIT, 427, mo->obji);
    if (!p) return;
    p->follower_group = group;
    p->group_start = start;
    p->entry_count = cnt;
    p->wraps = wraps;
    p->seg_count = wraps ? cnt : cnt - 1;
    p->follower_from = 0;
    p->follower_to = cnt > 1 ? 1 : 0;
    p->follower_forward = 1;
    p->follower_speed = (100 * (1 << 12));
    /* mounts segment via tmp */
    RaceMapObj tmp;
    memset(&tmp, 0, sizeof tmp);
    tmp.group = group; tmp.group_start = start;
    tmp.entry_count = cnt; tmp.wraps = wraps;
    tmp.from_entry = 0; tmp.to_entry = p->follower_to;
    tmp.forward = 1;
    mo_build_segment(rd, &tmp);
    memcpy(p->seg_pts, tmp.seg_pts, sizeof p->seg_pts);
    p->prog_len = tmp.prog_len;
    p->inv_len = tmp.inv_len;
    p->aux[0] = height_off;
    p->aux[1] = 0;
    s32 path[3];
    mo_entry_pos(rd, start, 0, path);
    p->pos[0] = path[0]; p->pos[2] = path[2];
    p->pos[1] = path[1] + height_off + 0xf000;
}
static void mo_rock_reset(const RaceData *rd, RaceMapObj *mo)
{
    if (mo->group >= 0) {
        mo_withspeeds_setup(rd, mo, 0, 0x3000,
                            mo_settings(rd, mo)[1]);
        s32 p[3];
        mo_follower_xz_curve_y_linear(mo, p);
        mo->pos[0] = p[0]; mo->pos[1] = p[1]; mo->pos[2] = p[2];
        mo->aux_pos[1] = p[1];
    }
    mo->aux_vel[0] = mo->aux_vel[1] = mo->aux_vel[2] = 0;
    mo->aux_f[0] = 1.0f;
    if (mo->aux[0] > 0) {
        mo->timer = mo->aux[0];
        mo->visible = 0;
        mo->disabled = 1;
        mo->state = 1;
    } else {
        mo->visible = 1;
        mo->disabled = 0;
        mo->state = 0;
    }
}


/* ---- update of the kinds moveis principais ---- */
static void mo_update_vehicle(Race *race, RaceMapObj *mo)
{
    const RaceData *rd = race->data;
    if (mo->group < 0) return;
    mo_follower_advance(rd, mo);
    s32 p[3];
    mo_follower_xz_curve_y_linear(mo, p);
    mo->pos[0] = p[0]; mo->pos[2] = p[2];
    if (mo->state == 1) { /* hop star/killer */
        mo->timer--;
        mo->aux[1] -= 0x59a;
        mo->aux_pos[1] += mo->aux[1];
        if (mo->aux_pos[1] < p[1]) {
            mo->aux_pos[1] = p[1];
            s32 bounce = 0x733 + ((mo->extent[1] - 0x14000) >> 9);
            if (mo->timer > 0xf && bounce > 0)
                mo->aux[1] = bounce;
            else {
                mo->state = 0;
                mo->aux[1] = 0;
            }
        }
        mo->pos[1] = mo->aux_pos[1];
    } else {
        mo->pos[1] = p[1];
        mo->aux_pos[1] = p[1];
    }
    s32 dx = mo->pos[0] - mo->prev_pos[0];
    s32 dz = mo->pos[2] - mo->prev_pos[2];
    if (dx || dz) {
        float target = mo_yaw_deg_from_step(dx, dz);
        float d = mo_wrap_deg(target - mo->rot_deg[1]);
        float blend = mo->aux[0] / 4096.0f;
        if (blend > 1.0f) blend = 1.0f;
        if (blend <= 0.0f) blend = 0.2f;
        mo->rot_deg[1] += d * blend;
    }
    (void)race;
}
static void mo_update_kuribo(Race *race, RaceMapObj *mo)
{
    const RaceData *rd = race->data;
    const s16 *set = mo_settings(rd, mo);
    mo->timer = (mo->timer + 1) % 40;
    switch (mo->state) {
    case 0: /* walk: only frames [10,20) e >=30 do ciclo 40 */
        if (mo->group >= 0 &&
            ((mo->timer >= 10 && mo->timer < 20) || mo->timer >= 30)) {
            mo_follower_advance(rd, mo);
            s32 p[3];
            mo_follower_curve_pos(mo, p);
            mo->pos[0] = p[0]; mo->pos[1] = p[1]; mo->pos[2] = p[2];
            s32 dx = mo->pos[0] - mo->prev_pos[0];
            s32 dz = mo->pos[2] - mo->prev_pos[2];
            if (dx || dz)
                mo->rot_deg[1] = mo_yaw_deg_from_step(dx, dz);
        }
        /* balanco scaleY (mola) */
        mo->aux_f[0] = 1.0f + 0.15f *
            sinf(mo->timer * (6.2831853f / 40.0f));
        break;
    case 1: /* stretch */
        mo->aux_f[0] *= 0x1266 / 4096.0f;
        if (mo->aux_f[0] > 0x1800 / 4096.0f) mo->state = 2;
        break;
    case 2: /* shrink */
        mo->aux_f[0] *= 0xd99 / 4096.0f;
        if (mo->aux_f[0] < 0x333 / 4096.0f) {
            mo->aux_f[0] = 0x333 / 4096.0f;
            mo->state = 3;
            mo->aux_timer[0] = 300;
        }
        break;
    case 3: /* flat */
        if (--mo->aux_timer[0] <= 0) {
            if (set[1] == 0) {
                mo->state = 4;
                mo->aux_timer[0] = 60;
            } else {
                mo->state = 5;
                mo->visible = 0;
            }
        }
        break;
    case 4: /* spring back */
        mo->aux_f[0] += (1.0f - mo->aux_f[0]) * 0.08f;
        if (--mo->aux_timer[0] <= 0) {
            mo->aux_f[0] = 1.0f;
            mo->state = 0;
            mo->disabled = 0;
        }
        break;
    default: break; /* parked */
    }
    mo->scale[1] = mo_row_scale(rd, mo->obji, 1) * mo->aux_f[0];
    (void)race;
}
static void mo_update_rock(Race *race, RaceMapObj *mo)
{
    const RaceData *rd = race->data;
    if (mo->state == 1) { /* waiting aparecer */
        if (--mo->timer <= 0) {
            mo->state = 0;
            mo->visible = 1;
            mo->disabled = 0;
        }
        return;
    }
    if (mo->group < 0) return;
    int crossed = mo_withspeeds_advance(rd, mo);
    if (crossed && !mo->forward) {
        mo_rock_reset(rd, mo);
        return;
    }
    s32 p[3];
    mo_follower_xz_curve_y_linear(mo, p);
    /* offset lateral decai */
    mo->aux_vel[0] = (s32)(((s64)mo->aux_vel[0] * 0x3f) >> 6);
    mo->aux_vel[2] = (s32)(((s64)mo->aux_vel[2] * 0x3f) >> 6);
    mo->pos[0] = p[0] + mo->aux_vel[0];
    mo->pos[2] = p[2] + mo->aux_vel[2];
    /* scale cresce */
    if (mo->aux_f[0] < mo->aux_f[1]) {
        mo->aux_f[0] += mo->aux_f[2];
        if (mo->aux_f[0] > mo->aux_f[1]) mo->aux_f[0] = mo->aux_f[1];
    }
    float sc = mo_row_scale(rd, mo->obji, 0) * mo->aux_f[0];
    mo->scale[0] = mo->scale[1] = mo->scale[2] = sc;
    mo->extent[0] = (s32)(sc * 0x1b000);
    s32 bottom = (s32)(sc * 0x1e000);
    /* bounce vertical */
    mo->aux_vel[1] -= 0x400;
    mo->aux_pos[1] += mo->aux_vel[1];
    if (mo->aux_pos[1] < p[1]) {
        mo->aux_pos[1] = p[1];
        s32 vy = mo->aux[1] * 0x4000 / 100;
        if (vy > 0x4000) vy = 0x4000;
        mo->aux_vel[1] = vy;
        /* speed lateral assimetrica (original) */
        s32 dx = mo->pos[0] - mo->prev_pos[0];
        s32 dz = mo->pos[2] - mo->prev_pos[2];
        mo->aux_vel[0] += (dx * (1 << 1));
        mo->aux_vel[2] += dz >> 1;
    }
    mo->pos[1] = mo->aux_pos[1] + bottom - mo->extent[0];
    if (mo->pos[1] < 0) mo_rock_reset(rd, mo);
    s32 dx = mo->pos[0] - mo->prev_pos[0];
    s32 dz = mo->pos[2] - mo->prev_pos[2];
    if (dx || dz) {
        mo->rot_deg[1] = mo_yaw_deg_from_step(dx, dz);
        s32 len = (s32)isqrt64((s64)dx * dx + (s64)dz * dz);
        float r = mo->extent[0] / 65536.0f;
        if (r > 0.01f)
            mo->aux_f[3] += (len / 65536.0f) / r * 57.2958f;
        mo->rot_deg[0] = mo->aux_f[3];
    }
    (void)race;
}
static void mo_update_dossun(Race *race, RaceMapObj *mo)
{
    const RaceData *rd = race->data;
    if (mo->group < 0) return;
    s32 height_off = (s32)(mo->scale[1] * 0x2d000);
    switch (mo->state) {
    case 0: /* wait */
        if (--mo->timer <= 0) mo->state = 1;
        break;
    case 1: case 6: { /* follow / follow_at_set_speed */
        s32 speed = mo->state == 6
            ? (s32)(mo->scale[1] * 0x2000) : mo->aux[0];
        mo_follower_set_speed(mo, speed);
        if (mo_follower_advance(rd, mo)) {
            const RacePoit *fe = mo_entry(rd, mo, mo->from_entry);
            int ev = fe->extra_value;
            if (ev == 0) mo->state = 1;
            else if (ev == 1) { mo->state = 2; mo->aux[6] = 0; }
            else if (ev == 2) {
                mo->state = 5;
                mo->aux[7] = 1;
            }
            mo->timer = fe->value;
            if (mo->timer != 0) {
                mo_follower_setup(rd, mo, mo->from_entry,
                                  mo->forward);
                mo_follower_set_speed(mo, speed);
            }
        }
        s32 p[3];
        mo_follower_linear_pos(mo, p);
        mo->pos[0] = p[0]; mo->pos[2] = p[2];
        mo->pos[1] = p[1] + height_off;
        break;
    }
    case 2: { /* hover */
        mo->aux[6] += 0x1555;
        s32 p[3];
        mo_follower_linear_pos(mo, p);
        mo->pos[0] = p[0]; mo->pos[2] = p[2];
        mo->pos[1] = p[1] + height_off +
            mo_mul12(mo_sin_u16(mo->aux[6]),
                     (s32)(mo->scale[1] * 0x3000));
        if (--mo->timer <= 0) {
            mo->state = 3;
            mo->aux[1] = -(s32)(mo->scale[1] * 0xf000);
        }
        break;
    }
    case 3: { /* drop */
        mo->aux[1] -= (s32)(mo->scale[1] * 0x1000);
        mo->pos[1] += mo->aux[1];
        s32 p[3];
        mo_follower_linear_pos(mo, p);
        if (mo->pos[1] <= p[1] + height_off) {
            mo->pos[1] = p[1] + height_off;
            mo->state = 4;
            mo->aux[2] = mo->aux[0];
        }
        break;
    }
    case 4: { /* follow_accelerating */
        mo->aux[2] += 0x1000;
        if (mo->aux[2] > 0x14000) mo->aux[2] = 0x14000;
        mo_follower_set_speed(mo, mo->aux[2]);
        if (mo_follower_advance(rd, mo)) {
            const RacePoit *fe = mo_entry(rd, mo, mo->from_entry);
            if (fe->extra_value == 2) {
                mo->state = 5;
                mo->aux[7] = 1;
                mo->timer = fe->value;
            } else if (fe->extra_value == 1) {
                mo->state = 2; mo->aux[6] = 0;
                mo->timer = fe->value;
            }
        }
        s32 p[3];
        mo_follower_linear_pos(mo, p);
        mo->pos[0] = p[0]; mo->pos[2] = p[2];
        mo->pos[1] = p[1] + height_off;
        break;
    }
    case 5: /* wait_before_follow */
        if (--mo->timer <= 0) {
            mo->state = 6;
            mo->aux[7] = 0;
        }
        break;
    case 7: { /* sliding spin (star/killer) */
        mo_follower_set_speed(mo, mo->speed);
        mo_follower_advance(rd, mo);
        s32 p[3];
        mo_follower_linear_pos(mo, p);
        mo->pos[0] = p[0]; mo->pos[2] = p[2];
        mo->pos[1] = p[1] + height_off;
        mo->rot_deg[1] += mo->aux[5] * (360.0f / 65536.0f);
        mo->speed = mo_mul12(mo->speed, 0xf85);
        mo->aux[5] = mo_mul12(mo->aux[5], 0xe66);
        if (mo->speed < 0x800) {
            mo->state = 0;
            mo->timer = 30;
            mo->rot_deg[1] = FXF(rd->obji[mo->obji].yaw_deg);
        }
        break;
    }
    }
    (void)race;
}
static void mo_update_koopa(Race *race, RaceMapObj *mo)
{
    const RaceData *rd = race->data;
    if (mo->group < 0) return;
    if (mo->timer > 0) { mo->timer--; return; }
    /* accel/cruise/decel senoidal in the pontas */
    float t = mo->progress / 16777216.0f;
    float frac = t < 0.5f ? t * 2.0f : (1.0f - t) * 2.0f;
    s32 speed = (s32)(mo->aux[0] *
                      (0.3f + 0.7f * sinf(frac * 1.5707963f)));
    if (speed < 0x200) speed = 0x200;
    mo_follower_set_speed(mo, speed);
    if (mo_follower_advance(rd, mo)) {
        int pause = mo_entry(rd, mo, mo->from_entry)->value;
        if (pause > 0) mo->timer = pause;
    }
    s32 p[3];
    mo_follower_linear_pos(mo, p);
    mo->pos[0] = p[0]; mo->pos[1] = p[1]; mo->pos[2] = p[2];
    (void)race;
}
static void mo_update_wanwan(Race *race, RaceMapObj *mo)
{
    const RaceData *rd = race->data;
    s32 scaled_len = (s32)(mo->scale[1] * 0x1e000);
    if (mo->state == 2) { /* hit: turns in X e lap */
        mo->aux[6] -= 0x400;
        mo->pos[1] += mo->aux[6];
        mo->aux[5] -= 0x555;
        if (mo->aux[5] <= 0) {
            mo->aux[5] = 0;
            mo->state = mo->kind == 421 ? 0 : 0;
            mo->disabled = 0;
        }
        mo->rot_deg[0] = mo->aux[5] * (360.0f / 65536.0f);
        return;
    }
    if (mo->kind == 421) {
        if (mo->group < 0) return;
        mo_withspeeds_advance(rd, mo);
        s32 p[3];
        mo_follower_curve_pos(mo, p);
        mo->pos[0] = p[0]; mo->pos[2] = p[2];
        s32 rest = p[1] + scaled_len - 0x7000;
        mo->aux[6] -= 0x400;
        mo->pos[1] += mo->aux[6];
        if (mo->pos[1] <= rest) {
            mo->pos[1] = rest;
            s32 dx = mo->pos[0] - mo->prev_pos[0];
            s32 dz = mo->pos[2] - mo->prev_pos[2];
            s32 len = (s32)isqrt64((s64)dx * dx + (s64)dz * dz);
            s32 vy = 0x2800 + (len >> 2);
            if (vy > 0x3000) vy = 0x3000;
            mo->aux[6] = vy;
        }
        s32 dx = mo->pos[0] - mo->prev_pos[0];
        s32 dz = mo->pos[2] - mo->prev_pos[2];
        if (dx || dz)
            mo->rot_deg[1] = mo_yaw_deg_from_step(dx, dz);
        return;
    }
    /* 406 chain: roam / lunge / pullback */
    s32 cx = mo->aux_pos[0], cz = mo->aux_pos[2];
    s32 dx = mo->pos[0] - cx, dz = mo->pos[2] - cz;
    s32 dist = (s32)isqrt64((s64)dx * dx + (s64)dz * dz);
    int target_kart = -1;
    for (int i = 0; i < race->active_karts && i < RACE_KARTS; i++) {
        if (mo_effect_of(race, i) != 0) continue;
        s32 kx = ((race->karts[i].pos[0] * (1 << 4))) - mo->pos[0];
        s32 kz = ((race->karts[i].pos[2] * (1 << 4))) - mo->pos[2];
        if ((s64)kx * kx + (s64)kz * kz <
            (s64)mo->aux[1] * mo->aux[1]) {
            target_kart = i;
            break;
        }
    }
    s32 tx, tz, spd;
    if (target_kart >= 0 && mo->state != 3) {
        mo->state = 1; /* lunge */
        tx = (race->karts[target_kart].pos[0] * (1 << 4));
        tz = (race->karts[target_kart].pos[2] * (1 << 4));
        spd = 0xb4f * 4;
    } else if (dist > mo->aux[0] - 2 * scaled_len) {
        mo->state = 3; /* pullback */
        tx = cx; tz = cz;
        spd = 0xb4f * 4;
        if (dist < 0x2d000) mo->state = 0;
    } else {
        mo->state = 0; /* roam */
        if (--mo->timer <= 0) {
            mo->timer = 90;
            int ang = mo_rand_below(race, 65536);
            s32 r = 0x2d000 +
                mo_rand_below(race, mo->aux[0] > 0x2d000
                              ? mo->aux[0] - 0x2d000 : 1);
            mo->aux_vel[0] = cx + mo_mul12(mo_sin_u16(ang), r);
            mo->aux_vel[2] = cz + mo_mul12(mo_cos_u16(ang), r);
        }
        tx = mo->aux_vel[0]; tz = mo->aux_vel[2];
        spd = 0x800;
    }
    s32 mx = tx - mo->pos[0], mz = tz - mo->pos[2];
    s32 mlen = (s32)isqrt64((s64)mx * mx + (s64)mz * mz);
    if (mlen > spd) {
        mo->pos[0] += (s32)(((s64)mx * spd) / mlen);
        mo->pos[2] += (s32)(((s64)mz * spd) / mlen);
    } else {
        mo->pos[0] = tx; mo->pos[2] = tz;
    }
    /* clamp maxRadius */
    dx = mo->pos[0] - cx; dz = mo->pos[2] - cz;
    dist = (s32)isqrt64((s64)dx * dx + (s64)dz * dz);
    if (dist > mo->aux[2] && dist > 0) {
        mo->pos[0] = cx + (s32)(((s64)dx * mo->aux[2]) / dist);
        mo->pos[2] = cz + (s32)(((s64)dz * mo->aux[2]) / dist);
    }
    s32 rest = mo->aux_pos[1] + scaled_len - 0x7000;
    mo->aux[6] -= 0x400;
    mo->pos[1] += mo->aux[6];
    if (mo->pos[1] <= rest) {
        mo->pos[1] = rest;
        mo->aux[6] = 0x2800;
    }
    s32 sx = mo->pos[0] - mo->prev_pos[0];
    s32 sz = mo->pos[2] - mo->prev_pos[2];
    if (sx || sz)
        mo->rot_deg[1] = mo_yaw_deg_from_step(sx, sz);
}


/* ---- update of the other kinds + pools + dispatcher ---- */
static void mo_update_simple_path(Race *race, RaceMapObj *mo)
{
    const RaceData *rd = race->data;
    if (mo->group < 0) return;
    mo_follower_advance(rd, mo);
    s32 p[3];
    mo_follower_curve_pos(mo, p);
    mo->pos[0] = p[0]; mo->pos[1] = p[1]; mo->pos[2] = p[2];
    s32 dx = mo->pos[0] - mo->prev_pos[0];
    s32 dz = mo->pos[2] - mo->prev_pos[2];
    if (dx || dz) mo->rot_deg[1] = mo_yaw_deg_from_step(dx, dz);
    (void)race;
}
static void mo_update_bound(Race *race, RaceMapObj *mo)
{
    const RaceData *rd = race->data;
    if (mo->group >= 0) {
        mo_follower_advance(rd, mo);
        s32 p[3];
        mo_follower_curve_pos(mo, p);
        mo->pos[0] = p[0]; mo->pos[1] = p[1]; mo->pos[2] = p[2];
    }
    if (mo->timer > 0) {
        mo->timer--;
        float ph = mo->timer * 0.35f;
        float amp = mo->timer / 40.0f;
        mo->aux_f[0] = 1.0f + 0.18f * sinf(ph) * amp;
        mo->aux_f[1] = 1.0f - 0.15f * sinf(ph) * amp;
    } else {
        mo->aux_f[0] = mo->aux_f[1] = 1.0f;
    }
    mo->scale[0] = mo_row_scale(rd, mo->obji, 0) * mo->aux_f[0];
    mo->scale[1] = mo_row_scale(rd, mo->obji, 1) * mo->aux_f[1];
    mo->scale[2] = mo_row_scale(rd, mo->obji, 2) * mo->aux_f[0];
    (void)race;
}
static void mo_update_burner(Race *race, RaceMapObj *mo)
{
    const RaceData *rd = race->data;
    const s16 *set = mo_settings(rd, mo);
    if (mo->group >= 0) {
        mo_follower_advance(rd, mo);
        s32 p[3];
        mo_follower_linear_pos(mo, p);
        mo->pos[0] = p[0]; mo->pos[2] = p[2];
        mo->aux_pos[1] = p[1];
    }
    switch (mo->state) {
    case 0:
        if (--mo->timer <= 0) {
            mo->state = 1;
            /* UpdateMkdEfBurner OFF->GROW limpa DISABLED: a chama
             * ja colide crescendo (extent.y acompanha a escala) */
            mo->disabled = 0;
        }
        break;
    case 1:
        mo->aux_f[0] += 0x7b / 4096.0f;
        if (mo->aux_f[0] >= 1.0f) {
            mo->aux_f[0] = 1.0f;
            mo->state = 2; mo->timer = set[0];
            mo->disabled = 0;
        }
        break;
    case 2:
        if (--mo->timer <= 0) mo->state = 3;
        break;
    case 3:
        mo->aux_f[0] -= 0x29 / 4096.0f;
        if (mo->aux_f[0] <= 0.0f) {
            mo->aux_f[0] = 0.0f;
            mo->state = 0; mo->timer = set[1];
            mo->disabled = 1;
        }
        break;
    default: break; /* steady */
    }
    mo->extent[1] = (s32)(mo->aux[0] * mo->aux_f[0]);
    mo->pos[1] = mo->aux_pos[1] - mo->extent[1];
    /* DrawMkdEfBurner: mScaleFixed12 uniforme nos 3 eixos (antes
     * so Y: chama achatada/esticada com textura deformada) */
    {
        float g = mo->aux_f[0] > 0.0f ? mo->aux_f[0] : 0.001f;
        mo->scale[0] = mo_row_scale(rd, mo->obji, 0) * g;
        mo->scale[1] = mo_row_scale(rd, mo->obji, 1) * g;
        mo->scale[2] = mo_row_scale(rd, mo->obji, 2) * g;
    }
    mo->visible = mo->aux_f[0] > 0.0f;
    (void)race;
}
static void mo_update_crab(Race *race, RaceMapObj *mo)
{
    const RaceData *rd = race->data;
    switch (mo->state) {
    case 0:
        if (--mo->timer <= 0) mo->state = 1;
        break;
    case 1:
        if (mo->group >= 0) {
            if (mo_follower_advance(rd, mo)) {
                mo->state = 0;
                mo->timer = 30 + mo_rand_below(race, 60);
            }
            s32 p[3];
            mo_follower_linear_pos(mo, p);
            mo->pos[0] = p[0]; mo->pos[1] = p[1]; mo->pos[2] = p[2];
            s32 dx = mo->pos[0] - mo->prev_pos[0];
            s32 dz = mo->pos[2] - mo->prev_pos[2];
            if (dx || dz)
                mo->rot_deg[1] = mo_yaw_deg_from_step(dx, dz) + 90.0f;
        }
        break;
    case 2: /* flung */
        mo->aux[1] -= 0x400;
        mo->pos[0] += mo->aux_vel[0];
        mo->pos[1] += mo->aux[1];
        mo->pos[2] += mo->aux_vel[2];
        mo->rot_deg[2] += 10.0f;
        if (--mo->timer <= 0 || mo->pos[1] < mo->aux_pos[1] - 0x5000) {
            if (mo->group >= 0) {
                mo_follower_setup(rd, mo, 0, 1);
                mo_follower_set_speed(mo, 0x800);
                s32 p[3];
                mo_follower_linear_pos(mo, p);
                mo->pos[0] = p[0]; mo->pos[2] = p[2];
            }
            mo->pos[1] = mo->aux_pos[1] - 0x5000;
            mo->rot_deg[2] = 0.0f;
            mo->state = 3;
        }
        break;
    case 3: /* rise */
        mo->pos[1] += 0x200;
        if (mo->pos[1] >= mo->aux_pos[1]) {
            mo->pos[1] = mo->aux_pos[1];
            mo->state = 0;
            mo->timer = 30 + mo_rand_below(race, 60);
            mo->disabled = 0;
        }
        break;
    }
}
/* StartSanboLaunch (sanbo_launch.c): cada peca sai da pilha
 * (pos + p*0x14000 em Y) com velocidade horizontal 0x2000 em
 * angulo sorteado, vy=0x4000, giro Z +-0xaab/frame; espera
 * 300f (SANBO_LAUNCH_WAIT_FRAMES) p/ reagrupar. */
static void mo_sanbo_launch(Race *race, RaceMapObj *mo)
{
    if (mo->state == 2) return;
    for (int p = 0; p < 4; p++) {
        int ang = mo_rand_below(race, 65536);
        mo->piece_pos[p][0] = mo->pos[0];
        mo->piece_pos[p][1] = mo->pos[1] + p * 0x14000;
        mo->piece_pos[p][2] = mo->pos[2];
        mo->piece_vel[p][0] = mo_mul12(mo_sin_u16(ang), 0x2000);
        mo->piece_vel[p][1] = 0x4000;
        mo->piece_vel[p][2] = mo_mul12(mo_cos_u16(ang), 0x2000);
        mo->piece_rot[p] = 0;
        mo->piece_rot_step[p] =
            mo_rand_below(race, 2) ? 0xaab : -0xaab;
    }
    mo->state = 2;
    mo->aux_timer[0] = 300;
    mo->disabled = 1;
}
static void mo_update_sanbo(Race *race, RaceMapObj *mo)
{
    const RaceData *rd = race->data;
    const s16 *set = mo_settings(rd, mo);
    if (mo->group >= 0) {
        if (mo->timer-- <= 0) {
            mo_follower_set_speed(mo, mo->aux[0]);
            if (mo_follower_advance(rd, mo))
                mo->timer = mo_entry(rd, mo, mo->from_entry)->value;
            else
                mo->timer = 0;
            s32 p[3];
            if (mo->wraps) mo_follower_curve_pos(mo, p);
            else mo_follower_linear_pos(mo, p);
            mo->pos[0] = p[0]; mo->pos[1] = p[1]; mo->pos[2] = p[2];
        } else {
            mo_follower_set_speed(mo, 0);
        }
    }
    if (mo->aux[2] > 0) mo->aux[2]--;
    mo->aux[3] += mo->aux[2] > 0 ? 0xb61 : 0x2d8;
    switch (mo->state) {
    case 2: /* scattered: pecas voando/girando */
        for (int p = 0; p < 4; p++) {
            if (mo->piece_pos[p][1] > 0) {
                mo->piece_pos[p][0] += mo->piece_vel[p][0];
                mo->piece_pos[p][1] += mo->piece_vel[p][1];
                mo->piece_pos[p][2] += mo->piece_vel[p][2];
                mo->piece_vel[p][1] -= 0x400;
            }
            mo->piece_rot[p] += mo->piece_rot_step[p];
        }
        if (set[1] != 0) break;
        if (mo->aux_timer[0]-- <= 0) {
            mo->aux[1] = 1;
            mo->state = 3;
            mo->disabled = 0;
            mo->aux_f[0] = 0.0f;
        }
        break;
    case 3: /* regrowing */
        mo->aux_f[0] += 0xcd / 4096.0f;
        if (mo->aux_f[0] >= 1.0f) {
            mo->aux_f[0] = 0.0f;
            mo->aux[1]++;
            if (mo->aux[1] > 4) {
                mo->aux[1] = 4;
                mo->state = 0;
            }
        }
        break;
    default: break;
    }
    (void)race;
}
static void mo_update_iron_ball(Race *race, RaceMapObj *mo)
{
    const RaceData *rd = race->data;
    const s16 *set = mo_settings(rd, mo);
    if (mo->kind == 435) return;
    switch (mo->state) {
    case 0: {
        int reached = 0;
        for (int i = 0; i < race->active_karts && i < RACE_KARTS; i++)
            if (race->karts[i].lap >= mo->aux[5]) reached = 1;
        if (!reached) return;
        mo->aux[5]++;
        mo->aux_timer[0] = set[3];
        if (mo->group >= 0) mo_follower_setup(rd, mo, 0, 1);
        mo->state = 1;
        return;
    }
    case 1:
        if (--mo->aux_timer[0] > 0) return;
        mo->disabled = 0; mo->visible = 1; mo->alpha = 31;
        mo->state = 2;
        return;
    case 3:
        return; /* parked */
    default: break;
    }
    if (mo->group < 0) return;
    mo_follower_set_speed(mo, mo->aux[2]);
    if (mo_follower_advance(rd, mo)) {
        const RacePoit *fe = mo_entry(rd, mo, mo->from_entry);
        if (!mo->forward) {
            if (fe->extra_value >= 0) {
                mo_follower_setup(rd, mo, fe->extra_value, 1);
                fe = mo_entry(rd, mo, mo->from_entry);
            } else if (set[2] != 0) {
                mo_follower_setup(rd, mo, 0, 1);
                mo->disabled = 1;
                mo->visible = 0;
                mo->state = 0;
                return;
            } else {
                mo->disabled = 1; mo->visible = 0;
                mo->state = 3;
                return;
            }
        } else if (fe->extra_value >= 0 &&
                   mo_rand_below(race, 5) != 0) {
            mo_follower_setup(rd, mo, fe->extra_value, 1);
            fe = mo_entry(rd, mo, mo->from_entry);
        }
        int value = fe->value;
        if (value <= 1) {
            mo->aux[2] = mo->aux[0];
            mo->disabled = 1; /* shadow off = disabled no DS */
        } else if (value == 2 || value == 3) {
            mo->aux[2] = mo->aux[1];
            mo->disabled = 0;
        } else if (value == 10 || value == 11) {
            mo->aux[2] = value == 10 ? 0x8000 : 0x5000;
            mo->disabled = 0;
            mo->aux[4] = value == 10 ? 0xa000 : -0x3000;
            if (mo->aux[3] <= 0) mo->aux[3] = 1;
        } else if (value >= 100) {
            mo->disabled = 0;
            mo->aux[2] = value < 200 ? 0xf000 : 0x1e000;
        }
    }
    if (mo->aux[3] > 0 || mo->aux[4] != 0) {
        mo->aux[4] -= 0x1000;
        mo->aux[3] += mo->aux[4];
        if (mo->aux[3] <= 0) {
            mo->aux[4] = mo_mul12(mo->aux[4], -0x800);
            if (mo->aux[4] < 0x1000) mo->aux[4] = 0;
            mo->aux[3] = mo->aux[4];
        }
    }
    int value = mo_entry(rd, mo, mo->from_entry)->value;
    s32 p[3];
    if (value >= 100) {
        mo_follower_linear_pos(mo, p);
        s32 lim = mo->aux[2] - 410;
        if (lim < 0xa000) lim = 0xa000;
        mo->aux[2] = lim;
    } else if (value == 0 || value == 2) {
        mo_follower_curve_pos(mo, p);
    } else {
        mo_follower_linear_pos(mo, p);
    }
    mo->aux_pos[0] = p[0]; mo->aux_pos[2] = p[2];
    mo->aux_pos[1] = p[1] + 0x1000;
    mo->pos[0] = p[0]; mo->pos[2] = p[2];
    mo->pos[1] = mo->aux_pos[1] + mo->extent[0] + mo->aux[3];
    s32 dx = mo->pos[0] - mo->prev_pos[0];
    s32 dz = mo->pos[2] - mo->prev_pos[2];
    if (dx || dz) {
        mo->rot_deg[1] = mo_yaw_deg_from_step(dx, dz);
        s32 len = (s32)isqrt64((s64)dx * dx + (s64)dz * dz);
        float r = mo->extent[0] / 65536.0f;
        if (r > 0.01f) mo->aux_f[0] += (len / 65536.0f) / r * 57.2958f;
        if (mo->aux_f[0] >= 360.0f) mo->aux_f[0] -= 360.0f;
        mo->rot_deg[0] = mo->aux_f[0];
    }
}
static void mo_update_move_tree(Race *race, RaceMapObj *mo)
{
    const RaceData *rd = race->data;
    if (mo->group < 0) return;
    if (mo->state == 0) {
        if (--mo->timer <= 0) {
            mo->state = 1;
            mo_follower_set_speed(mo, mo->aux[0]);
        }
        return;
    }
    if (mo_follower_advance(rd, mo)) {
        mo->timer = mo_entry(rd, mo, mo->from_entry)->value;
        mo->state = 0;
        mo_follower_set_speed(mo, 0);
    }
    s32 p[3];
    mo_follower_linear_pos(mo, p);
    mo->pos[0] = p[0]; mo->pos[1] = p[1]; mo->pos[2] = p[2];
    (void)race;
}
static void mo_update_airship(Race *race, RaceMapObj *mo)
{
    const RaceData *rd = race->data;
    if (mo->group < 0) return;
    if (mo->state == 0) {
        int reached = 0;
        for (int i = 0; i < race->active_karts && i < RACE_KARTS; i++)
            if (race->karts[i].lap >= 2) reached = 1;
        if (!reached) return;
        mo->state = 1;
    }
    if (mo->aux[1] < 0) {
        mo->aux[1] += 0x1000;
        if (mo->aux[1] > 0) mo->aux[1] = 0;
    }
    mo_follower_advance(rd, mo);
    s32 p[3];
    mo_follower_curve_pos(mo, p);
    mo->pos[0] = p[0]; mo->pos[2] = p[2];
    mo->pos[1] = p[1] + mo->aux[0] + mo->aux[1];
    s32 dx = mo->pos[0] - mo->prev_pos[0];
    s32 dz = mo->pos[2] - mo->prev_pos[2];
    if (dx || dz) mo->rot_deg[1] = mo_yaw_deg_from_step(dx, dz);
    mo->rot_deg[2] = 3.0f * sinf(race->mapobj_frame * 0.05f);
}
static void mo_update_bakubaku(Race *race, RaceMapObj *mo)
{
    float yaw = mo->rot_deg[1] * 0.01745329252f;
    s32 fx = FX(-sinf(yaw)), fz = FX(cosf(yaw));
    switch (mo->state) {
    case 0: {
        s32 cx = mo->aux_pos[0] + mo_mul12(fx, 0x320000);
        s32 cz = mo->aux_pos[2] + mo_mul12(fz, 0x320000);
        for (int i = 0; i < race->active_karts && i < RACE_KARTS; i++) {
            s32 dx = ((race->karts[i].pos[0] * (1 << 4))) - cx;
            s32 dz = ((race->karts[i].pos[2] * (1 << 4))) - cz;
            if ((s64)dx * dx + (s64)dz * dz < ((s64)0x9c4 * ((s64)1 << 32))) {
                mo->state = 1;
                mo->pos[0] = mo->aux_pos[0];
                mo->pos[2] = mo->aux_pos[2];
                mo->pos[1] = mo->aux_pos[1] - 0x32000;
                mo->aux_vel[0] = mo_mul12(fx, 0xc000);
                mo->aux_vel[2] = mo_mul12(fz, 0xc000);
                mo->aux[0] = 0xc000;
                break;
            }
        }
        break;
    }
    case 1:
        mo->aux[0] -= 0x400;
        mo->pos[0] += mo->aux_vel[0];
        mo->pos[1] += mo->aux[0];
        mo->pos[2] += mo->aux_vel[2];
        mo->rot_deg[0] += 2.0f;
        if (mo->pos[1] < mo->aux_pos[1] - 0x32000) {
            mo->state = 2; mo->timer = 120;
            mo->rot_deg[0] = 0.0f;
        }
        break;
    default:
        if (--mo->timer <= 0) {
            mo->state = 0;
            mo->pos[0] = mo->aux_pos[0];
            mo->pos[2] = mo->aux_pos[2];
            mo->pos[1] = mo->aux_pos[1] - 0x32000;
        }
        break;
    }
}
static void mo_update_ns_killer(Race *race, RaceMapObj *mo)
{
    const RaceData *rd = race->data;
    if (mo->group < 0) return;
    switch (mo->state) {
    case 0:
        if (--mo->timer <= 0) mo->state = 1;
        break;
    case 1:
        if (mo_follower_advance(rd, mo)) {
            mo->state = 2; mo->timer = 0x2d;
        }
        break;
    case 2:
        if (--mo->timer <= 0) {
            mo_spawn_nskiller(race, mo);
            mo->state = 0; mo->timer = 0x4b;
        }
        break;
    }
    s32 p[3];
    mo_follower_linear_pos(mo, p);
    mo->pos[0] = p[0]; mo->pos[1] = p[1]; mo->pos[2] = p[2];
    s32 dx = mo->pos[0] - mo->prev_pos[0];
    s32 dz = mo->pos[2] - mo->prev_pos[2];
    if (dx || dz) mo->rot_deg[1] = mo_yaw_deg_from_step(dx, dz);
}
static void mo_update_sun(Race *race, RaceMapObj *mo)
{
    /* UpdateSun (sun.c) fiel: WAIT_TO_MOVE (volta>=2) ->
     * FOLLOW_PATH -> WAIT_AT_PATH_POINT (kart perto) ->
     * SHOOT_FIREBALLS (delay 5, 2 bolas: angulo sorteado e
     * +180 graus, pausa 30 entre elas, dir horizontal) ->
     * SPIN_DOWN (raio do offset visual completa a volta) ->
     * WAIT_TO_MOVE. Antes: atirava a cada 12f por 300f (~22
     * bolas em espiral p/ baixo) -- fogo do deserto errado.
     * aux[0]=mDrawOffsetAngle, aux[1]=mDrawOffsetRadiusAngle,
     * aux[2]=mFireballIndex, aux[3]=mFireballAngle. */
    const RaceData *rd = race->data;
    if (mo->group < 0) return;
    switch (mo->state) {
    case 0: { /* WAIT_TO_MOVE */
        int reached = 0;
        for (int i = 0; i < race->active_karts && i < RACE_KARTS; i++)
            if (race->karts[i].lap >= 2) reached = 1;
        if (reached) mo->state = 1;
        return;
    }
    case 1: /* FOLLOW_PATH */
        if (mo_follower_advance(rd, mo) &&
            mo_entry(rd, mo, mo->from_entry)->value != 0)
            mo->state = 2;
        break;
    case 2: { /* WAIT_AT_PATH_POINT */
        int near = 0;
        for (int i = 0; i < race->active_karts && i < RACE_KARTS; i++) {
            s32 dx = ((race->karts[i].pos[0] * (1 << 4))) - mo->pos[0];
            s32 dz = ((race->karts[i].pos[2] * (1 << 4))) - mo->pos[2];
            if ((s64)dx * dx + (s64)dz * dz < 0x15f900000000LL)
                near = 1;
        }
        if (near) {
            mo->aux[0] = 0; mo->aux[1] = 0; mo->aux[2] = 0;
            mo->timer = 5; /* SUN_FIRST_FIREBALL_DELAY_FRAMES */
            mo->state = 3;
        }
        return;
    }
    case 3: /* SHOOT_FIREBALLS */
        mo->aux[0] += 0xe39;
        if (mo->aux[1] < 0x8000) mo->aux[1] += 0x222;
        if (mo->timer-- > 0) return;
        if (mo->aux[2] == 0)
            mo->aux[3] = mo_rand_below(race, 65536);
        else
            mo->aux[3] += 0x8000;
        {
            s32 dir[3] = {mo_sin_u16(mo->aux[3]), 0,
                          mo_cos_u16(mo->aux[3])};
            mo_spawn_sunfire(race, mo, dir);
        }
        if (++mo->aux[2] >= 2) { /* SUN_SHOOT_FIREBALL_COUNT */
            mo->aux[2] = 0;
            mo->state = 4;
        } else {
            mo->timer = 30; /* SUN_PAUSE_FRAMES */
        }
        return;
    case 4: /* SPIN_DOWN */
        mo->aux[0] += 0xe39;
        mo->aux[1] += 0x222;
        if (mo->aux[1] > 0x10000) {
            mo->aux[0] = 0; mo->aux[1] = 0;
            mo->state = 0;
        }
        return;
    default:
        return;
    }
    s32 p[3];
    mo_follower_linear_pos(mo, p);
    mo->pos[0] = p[0]; mo->pos[1] = p[1]; mo->pos[2] = p[2];
}
static void mo_update_fireball2(Race *race, RaceMapObj *mo)
{
    mo->aux[4] += mo->aux[2];
    if (mo->aux[3] > 1) mo->aux[5] += 0x51e;
    (void)race;
}
static void mo_update_choropu(Race *race, RaceMapObj *mo)
{
    switch (mo->state) {
    case 0:
        mo->pos[1] = mo->aux_pos[1];
        if (--mo->timer <= 0) mo->state = 1;
        break;
    case 1:
        mo->pos[1] += 0x1000;
        if (mo->pos[1] >= mo->aux_pos[1] + 0x11199) {
            mo->state = 2; mo->timer = 0x14;
            mo->disabled = 0;
        }
        break;
    case 2:
        if (--mo->timer <= 0) mo->state = 3;
        break;
    case 3:
        mo->pos[1] -= 0x1000;
        if (mo->pos[1] < mo->aux_pos[1]) {
            mo->state = 4;
            mo->aux[2] = 0x4800;
            mo->disabled = 0;
        }
        break;
    case 4:
        mo->aux[2] -= 0x266;
        mo->pos[1] += mo->aux[2];
        if (mo->pos[1] < mo->aux[0]) {
            mo->state = 5;
            mo->timer = mo->aux[1];
            mo->disabled = 1;
        }
        break;
    case 5:
        mo->pos[1] = mo->aux_pos[1];
        if (--mo->timer <= 0) mo->state = 1;
        break;
    case 6: /* lancado star/killer */
        mo->aux[2] -= 0x400;
        mo->pos[0] += mo->aux_vel[0];
        mo->pos[1] += mo->aux[2];
        mo->pos[2] += mo->aux_vel[2];
        mo->rot_deg[2] += 12.0f;
        if (--mo->timer <= 0) {
            mo->state = 5;
            mo->timer = mo->aux[1];
            mo->pos[0] = mo->aux_pos[0];
            mo->pos[2] = mo->aux_pos[2];
            mo->rot_deg[2] = 0.0f;
            mo->disabled = 1;
        }
        break;
    }
    (void)race;
}
static void mo_update_pukupuku(Race *race, RaceMapObj *mo)
{
    switch (mo->state) {
    case 0:
        mo->aux[1] -= 0x385;
        mo->pos[0] += mo->aux_vel[0];
        mo->pos[1] += mo->aux[1];
        mo->pos[2] += mo->aux_vel[2];
        if (mo->pos[1] <= mo->aux_pos[1]) {
            mo->pos[1] = mo->aux_pos[1];
            mo->aux[0]++;
            if (mo->aux[0] >= 4 + mo_rand_below(race, 3)) {
                mo->aux[0] = 0;
                mo->aux[1] = 0x3199;
            } else {
                mo->aux[1] = 0x2000 + mo_rand_below(race, 0x800);
            }
            s32 ox = mo->pos[0] - mo->aux_pos[0];
            s32 oz = mo->pos[2] - mo->aux_pos[2];
            mo->aux_vel[0] = ox > 0x14000 ? -0xccc :
                ox < -0x14000 ? 0xccc :
                mo_rand_below(race, 0x1999) - 0xccc;
            mo->aux_vel[2] = oz > 0x14000 ? -0xccc :
                oz < -0x14000 ? 0xccc :
                mo_rand_below(race, 0x1999) - 0xccc;
            mo->rot_deg[1] = mo_yaw_deg_from_step(mo->aux_vel[0],
                                                  mo->aux_vel[2]);
        }
        break;
    case 1: /* pushed */
        mo->aux[1] -= 0x400;
        mo->pos[0] += mo->aux_vel[0];
        mo->pos[1] += mo->aux[1];
        mo->pos[2] += mo->aux_vel[2];
        mo->rot_deg[2] += 10.0f;
        if (mo->pos[1] < mo->aux_pos[1] - 0x10000) {
            const s16 *set = mo_settings(race->data, mo);
            if (set[0] == 0) {
                mo->state = 2; mo->timer = 0x12c;
            } else {
                mo->state = 3;
            }
            mo->visible = 0; mo->disabled = 1;
            mo->rot_deg[2] = 0.0f;
        }
        break;
    case 2:
        if (--mo->timer <= 0) {
            mo->pos[0] = mo->aux_pos[0];
            mo->pos[2] = mo->aux_pos[2];
            mo->pos[1] = mo->aux_pos[1] - 0x10000;
            mo->aux[1] = 0x3199;
            mo->aux_vel[0] = mo->aux_vel[2] = 0;
            mo->visible = 1; mo->disabled = 0;
            mo->state = 0;
        }
        break;
    default: break;
    }
}
static void mo_update_sman(Race *race, RaceMapObj *mo)
{
    switch (mo->state) {
    case 0:
        mo->rot_deg[2] = 4.0f * sinf(race->mapobj_frame * 0.08f +
                                     mo->obji);
        break;
    case 1: { /* top voando */
        mo->aux_f[2] -= 0x400 / 65536.0f;
        if (mo->aux_f[2] < -0x6000 / 65536.0f)
            mo->aux_f[2] = -0x6000 / 65536.0f;
        mo->aux_f[1] += mo->aux_f[2];
        mo->rot_deg[2] += 9.0f;
        const s16 *set = mo_settings(race->data, mo);
        if (mo->aux_f[1] < 0.0f && set[0] > 0) {
            mo->state = 3; mo->visible = 0; mo->disabled = 1;
        } else if (mo->aux_f[1] <= mo->scale[1] * (0x2000 / 65536.0f) &&
                   mo->aux_f[2] < 0.0f) {
            mo->aux_f[1] = mo->scale[1] * (0x2000 / 65536.0f);
            mo->state = 2; mo->timer = 180;
        }
        break;
    }
    case 2:
        if (--mo->timer <= 0) {
            mo->aux_f[1] += (mo->aux_f[0] - mo->aux_f[1]) * 0.05f;
            mo->rot_deg[2] *= 0.9f;
            if (mo->aux_f[0] - mo->aux_f[1] < 0.01f) {
                mo->aux_f[1] = mo->aux_f[0];
                mo->rot_deg[2] = 0.0f;
                mo->state = 0;
                mo->disabled = 0;
            }
        }
        break;
    default: break;
    }
}
static void mo_update_pushed(Race *race, RaceMapObj *mo)
{
    if (mo->state != 1) return;
    mo->aux[0] += mo->aux[1];
    mo->aux_vel[1] -= 0x400;
    mo->pos[0] += mo->aux_vel[0];
    mo->pos[1] += mo->aux_vel[1];
    mo->pos[2] += mo->aux_vel[2];
    mo->rot_deg[2] = mo->aux[0] * (360.0f / 65536.0f);
    if (mo->pos[1] < mo->aux_pos[1]) {
        mo->state = 2; mo->visible = 0; mo->disabled = 1;
    }
    (void)race;
}
static void mo_update_cover(Race *race, RaceMapObj *mo)
{
    switch (mo->state) {
    case 0:
        if (--mo->timer <= 0) mo->state = 1;
        break;
    case 1:
        mo->aux[0] += 0x400;
        if (mo->aux[0] >= 0x7800) { mo->aux[0] = 0x7800; mo->state = 2; }
        break;
    case 2:
        mo->aux[0] -= 0x400;
        if (mo->aux[0] <= 0x2000) {
            mo->aux[0] = 0x2000;
            mo->state = 3;
            mo->timer = 15 + mo_rand_below(race, 15);
        }
        break;
    case 3:
        if (--mo->timer <= 0) mo->state = 4;
        break;
    case 4:
        mo->aux[0] += 0xc00;
        if (mo->aux[0] >= 0x124cd) {
            mo->aux[0] = 0x124cd;
            mo->state = 5;
            mo->timer = 90 + mo_rand_below(race, 90);
        }
        break;
    case 5:
        if (--mo->timer <= 0) mo->state = 6;
        break;
    case 6:
        mo->aux[0] -= 0xc00;
        if (mo->aux[0] <= 0x2000) {
            mo->aux[0] = 0x2000;
            mo->state = 0;
            const s16 *set = mo_settings(race->data, mo);
            mo->timer = set[0] + mo_rand_below(race, 61) - 30;
            if (mo->timer < 1) mo->timer = 1;
        }
        break;
    }
}
static void mo_update_bubble(Race *race, RaceMapObj *mo)
{
    switch (mo->state) {
    case 0:
        mo->pos[1] = mo->aux_pos[1];
        mo->visible = 0; mo->disabled = 1;
        if (--mo->timer <= 0) {
            mo->state = 1;
            mo->aux[0] = 0x4b33;
            mo->hit_mask = 0;
            mo->visible = 1; mo->disabled = 0;
        }
        break;
    case 1:
        mo->aux[0] -= 0x199;
        if (mo->aux[0] < -0x3000) mo->aux[0] = -0x3000;
        mo->pos[1] += mo->aux[0];
        if (mo->pos[1] < mo->aux_pos[1]) {
            const s16 *set = mo_settings(race->data, mo);
            mo->state = 0; mo->timer = set[0];
        }
        break;
    }
}
static int mo_kart_near_in_angle(Race *race, RaceMapObj *mo,
                                 float max_dist_model)
{
    float yaw = mo->rot_deg[1] * 0.01745329252f;
    s32 fx = FX(-sinf(yaw)), fz = FX(cosf(yaw));
    for (int i = 0; i < race->active_karts && i < RACE_KARTS; i++) {
        s32 dx = ((race->karts[i].pos[0] * (1 << 4))) - mo->pos[0];
        s32 dz = ((race->karts[i].pos[2] * (1 << 4))) - mo->pos[2];
        s64 lim = (s64)(max_dist_model * 65536.0f);
        if ((s64)dx * dx + (s64)dz * dz >= lim * lim) continue;
        s32 dot = mo_mul12(fx, dx) + mo_mul12(fz, dz);
        s32 cross = mo_mul12(fx, dz) - mo_mul12(fz, dx);
        if (dot > 0 && mo_abs(cross) < dot) return 1;
    }
    return 0;
}
static void mo_burst_basabasa(Race *race, RaceMapObj *mo, int count,
                              s32 y_off, int fall_base, int glide_base,
                              int speed_base, int speed_range,
                              int vy_base, int vy_range,
                              int angle_spread)
{
    float yaw = mo->rot_deg[1] * 0.01745329252f;
    for (int i = 0; i < count; i++) {
        s32 pos[3], vel[3];
        pos[0] = mo->pos[0] - 0x5000 + mo_rand_below(race, 0xa000);
        pos[1] = mo->pos[1] + y_off;
        pos[2] = mo->pos[2] - 0x28000 + mo_rand_below(race, 0x50000);
        int ang = (int)(yaw * (65536.0f / 6.2831853f)) -
            angle_spread / 2 + mo_rand_below(race, angle_spread);
        s32 hspeed = speed_base + mo_rand_below(race, speed_range);
        vel[0] = mo_mul12(mo_sin_u16(ang), hspeed);
        vel[2] = mo_mul12(mo_cos_u16(ang), hspeed);
        vel[1] = vy_base + mo_rand_below(race, vy_range);
        mo_spawn_basabasa(race, pos, vel, fall_base, glide_base,
                          mo->obji);
    }
}
static void mo_update_basabasa_burst(Race *race, RaceMapObj *mo)
{
    if (mo->state == 0) {
        if (mo_kart_near_in_angle(race, mo, 90.0f)) {
            mo->state = 1;
            mo->timer = 4;
            mo->aux[0] = 0x14;
        }
        return;
    }
    if (--mo->aux[0] <= 0) {
        mo_burst_basabasa(race, mo, 2, 0x23000, 0xf, 0x8c,
                          0x2000, 0x1000, -0xa00, 0x400, 0x1770);
        if (--mo->timer <= 0) mo->state = 0;
        else mo->aux[0] = 0x14;
    }
}
static void mo_update_kanoke(Race *race, RaceMapObj *mo)
{
    if (mo->state == 0) {
        if (mo_kart_near_in_angle(race, mo, 90.0f)) {
            mo->state = 1;
            mo->timer = 8;
            mo->aux[0] = 0;
        }
        return;
    }
    mo->aux[0]++;
    if (mo->aux[0] == 10)
        mo_burst_basabasa(race, mo, 3, 0x19000, 0x28, 0x50,
                          0x800, 0x1000, 0x2200, 0x400, 0x7d0);
    if (mo->aux[0] >= 60) {
        mo->aux[0] = 0;
        if (--mo->timer <= 0) mo->state = 0;
    }
}
static void mo_update_teresa_spawner(Race *race, RaceMapObj *mo)
{
    const s16 *set = mo_settings(race->data, mo);
    s32 radius = (s32)(set[0] * (1 << 12));
    int count = set[1];
    if (count > RACE_MAPOBJ_POOL_TERESA) count = RACE_MAPOBJ_POOL_TERESA;
    s32 dx = ((race->karts[0].pos[0] * (1 << 4))) - mo->pos[0];
    s32 dz = ((race->karts[0].pos[2] * (1 << 4))) - mo->pos[2];
    if ((s64)dx * dx + (s64)dz * dz >= (s64)radius * radius) {
        mo->timer = 0;
        return;
    }
    if (mo->timer > 0) { mo->timer--; return; }
    mo->timer = 90;
    for (int i = 0; i < count; i++) {
        RaceMapObjPool *t = mo_pool_alloc(race->pool_teresa,
            RACE_MAPOBJ_POOL_TERESA, 315, mo->obji);
        if (!t) break;
        int ang = mo_rand_below(race, 65536);
        s32 r = radius / 2 + mo_rand_below(race, radius / 2 + 1);
        t->aux[0] = mo_mul12(mo_sin_u16(ang), r);
        t->aux[1] = mo_mul12(mo_cos_u16(ang), r);
        t->aux[2] = mo->pos[1] + mo_rand_below(race, 0x40000) - 0x20000;
        t->aux[3] = mo_rand_below(race, 65536);
        t->timer = 600;
        t->alpha = 0;
        t->disabled = 1;
    }
}
static void mo_update_pakkun(Race *race, RaceMapObj *mo)
{
    const RaceData *rd = race->data;
    const s16 *set = mo_settings(rd, mo);
    int groups[7], ng = 0;
    for (int i = 0; i < 7; i++)
        if (set[i] >= 0) groups[ng++] = set[i];
    if (ng == 0) return;
    switch (mo->state) {
    case 0:
        mo->aux[0] = groups[mo_rand_below(race, ng)];
        mo->state = 1;
        mo->timer = 30;
        break;
    case 1: {
        int cnt, wraps;
        int start = mo_group_start(rd, mo->aux[0], &cnt, &wraps);
        if (start >= 0 && cnt >= 2) {
            s32 a[3], b[3];
            mo_entry_pos(rd, start, 0, a);
            mo_entry_pos(rd, start, 1, b);
            float target = mo_yaw_deg_from_step(b[0] - a[0],
                                                b[2] - a[2]);
            float d = mo_wrap_deg(target - mo->aux_f[1]);
            float step = 0x6d * (360.0f / 65536.0f);
            if (d > step) mo->aux_f[1] += step;
            else if (d < -step) mo->aux_f[1] -= step;
            else mo->aux_f[1] = target;
            mo->aux[1] = mo->pos[1] - a[1];
        }
        if (--mo->timer <= 0) { mo->state = 2; mo->timer = 20; }
        break;
    }
    case 2:
        mo->rot_deg[0] -= 0xa4 * (360.0f / 65536.0f);
        mo->aux_f[0] += 0.02f;
        if (--mo->timer <= 0) { mo->state = 3; mo->timer = 15; }
        break;
    case 3:
        if (mo->timer == 10)
            mo_spawn_spit(race, mo, mo->aux[0], mo->aux[1] + 0x20000);
        if (--mo->timer <= 0) { mo->state = 4; mo->timer = 20; }
        break;
    case 4:
        mo->rot_deg[0] += 0xa4 * (360.0f / 65536.0f);
        mo->aux_f[0] -= 0.02f;
        if (mo->aux_f[0] < 1.0f) mo->aux_f[0] = 1.0f;
        if (--mo->timer <= 0) {
            mo->rot_deg[0] = 0.0f;
            mo->state = 0;
        }
        break;
    }
}
static void mo_update_woodbox(Race *race, RaceMapObj *mo)
{
    switch (mo->state) {
    case 1:
        /* WOODBOX1_BROKEN_MIN_FRAMES=900 (decompilacao woodbox.h;
         * fase 19B corrigiu 30->900 e settle 600->90) */
        if (++mo->timer >= 900) {
            const s16 *set = mo_settings(race->data, mo);
            if (set[2] == 0) {
                mo->state = 2;
                mo->aux_f[0] = 0x3c000 / 65536.0f;
                mo->aux_f[1] = 0.0f;
                mo->visible = 1;
                mo->alpha = 31;
            }
        }
        break;
    case 2:
        mo->aux_f[1] -= 0x1ec / 65536.0f;
        mo->aux_f[0] += mo->aux_f[1];
        mo->pos[1] = mo->aux_pos[1] + (s32)(mo->aux_f[0] * 65536.0f);
        if (mo->aux_f[0] <= 0.0f) {
            mo->aux_f[0] = 0.0f;
            mo->pos[1] = mo->aux_pos[1];
            mo->state = 3;
            mo->timer = 0;
        }
        break;
    case 3:
        if (++mo->timer >= 90) { /* WOODBOX1_SETTLE_FRAMES */
            mo->state = 0;
            mo->disabled = 0;
            mo->pos[0] = mo->aux_pos[0];
            mo->pos[1] = mo->aux_pos[1];
            mo->pos[2] = mo->aux_pos[2];
        }
        break;
    default: break;
    }
}
static float mo_rotary_angle(const s16 set[8], int frame)
{
    if (frame <= 0) return 0.0f;
    float apf = set[0] * 0x80 / 100.0f;
    if (set[4]) apf = -apf;
    float r = set[2] > 0 ? set[2] : 0;
    float s = set[1] > 0 ? set[1] : 0;
    float p = set[3] > 0 ? set[3] : 0;
    float half = 2.0f * r + s + p;
    float deg;
    if (half <= 0.0f) {
        deg = apf * frame;
    } else {
        float cycle = 2.0f * half;
        float t = frame - cycle * (float)(int)(frame / cycle);
        float sign = 1.0f;
        if (t >= half) { t -= half; sign = -1.0f; }
        float integ;
        if (t < r) integ = t * t / (2.0f * r);
        else if (t < r + s) integ = 0.5f * r + (t - r);
        else if (t < 2.0f * r + s) {
            float u = t - r - s;
            integ = 0.5f * r + s + u - u * u / (2.0f * r);
        } else integ = r + s;
        deg = sign * apf * integ;
    }
    return deg * (360.0f / 65536.0f);
}
static void mo_update_platform(Race *race, RaceMapObj *mo)
{
    const RaceData *rd = race->data;
    const s16 *set = mo_settings(rd, mo);
    int frame = (int)race->mapobj_frame;
    mo->aux_f[1] = mo->aux_f[0];
    switch (mo->kind) {
    case 203: case 205: case 206: case 208: case 209: {
        float ang = mo_rotary_angle(set, frame);
        mo->aux_f[0] = ang;
        if (mo->kind == 205) {
            mo->rot_deg[2] = (rd->obji_x ?
                FXF(rd->obji_x[mo->obji].rot_z_deg) : 0.0f) + ang;
        } else {
            mo->rot_deg[1] = FXF(rd->obji[mo->obji].yaw_deg) + ang;
        }
        break;
    }
    case 204: {
        float amp = set[0] * 0.5f;
        float ang = 0.0f;
        if (set[1] > 0) {
            float swing_frames = 2.0f * set[1];
            float pp = set[2] > 0 ? set[2] : 0;
            float pt = set[3] > 0 ? set[3] : 0;
            float cycle = swing_frames + pp + pt;
            float t = frame - cycle * (float)(int)(frame / cycle);
            float quarter = swing_frames * 0.25f;
            float swing;
            if (t < quarter) swing = t / swing_frames;
            else if (t < quarter + pp) swing = 0.25f;
            else if (t < quarter + pp + swing_frames * 0.5f)
                swing = 0.25f + (t - quarter - pp) / swing_frames;
            else if (t < quarter + pp + swing_frames * 0.5f + pt)
                swing = 0.75f;
            else
                swing = 0.75f + (t - quarter - pp -
                                 swing_frames * 0.5f - pt) /
                                swing_frames;
            ang = -amp * (1.0f + sinf(swing * 6.2831853f));
        }
        mo->aux_f[0] = ang;
        mo->rot_deg[0] = (rd->obji_x ?
            FXF(rd->obji_x[mo->obji].rot_x_deg) : 0.0f) + ang;
        break;
    }
    case 207: {
        float ang = 0.0f;
        if (set[0] > 0) {
            int per_frame = (0x640000 / set[0]) / 0xf0;
            float amp_deg = set[1] * 0x1111 / 100.0f *
                (360.0f / 65536.0f);
            ang = amp_deg * sinf(per_frame * (float)frame *
                                 (6.2831853f / 65536.0f));
        }
        mo->aux_f[0] = ang;
        float dist = mo->scale[1] * 31.25f;
        float yaw = FXF(rd->obji[mo->obji].yaw_deg) * 0.01745329252f;
        float swing = ang * 0.01745329252f;
        s32 row[3];
        mo_row_pos(rd, mo, row);
        mo->pos[0] = row[0] +
            (s32)(-sinf(yaw) * sinf(swing) * dist * 65536.0f);
        mo->pos[1] = row[1] +
            (s32)(-cosf(swing) * dist * 65536.0f);
        mo->pos[2] = row[2] +
            (s32)(-cosf(yaw) * sinf(swing) * dist * 65536.0f);
        mo->rot_deg[2] = (rd->obji_x ?
            FXF(rd->obji_x[mo->obji].rot_z_deg) : 0.0f) + ang;
        break;
    }
    case 425: {
        if (mo->state == 0) {
            if (--mo->timer <= 0) { mo->state = 1; mo->aux[0] = 0; }
        } else if (mo->state == 1) {
            if (++mo->aux[0] >= 29) mo->state = 2;
        } else if (mo->state == 2) {
            if (--mo->aux[0] <= 0) {
                mo->aux[0] = 0;
                mo->state = 0;
                mo->timer = mo_rand_below(race, 221);
            }
        }
        float ang = 45.0f - mo->aux[0] * (0x16c * 360.0f / 65536.0f);
        if (set[0]) ang = -ang;
        mo->aux_f[0] = ang;
        mo->rot_deg[1] = FXF(rd->obji[mo->obji].yaw_deg) + ang;
        break;
    }
    }
}
static void mo_update_itembox(Race *race, RaceMapObj *mo)
{
    const RaceData *rd = race->data;
    if (mo->kind == 201 && mo->group >= 0) {
        int crossed = mo_withspeeds_advance(rd, mo);
        if (crossed &&
            mo_entry(rd, mo, mo->from_entry)->extra_value != 0) {
            mo_follower_setup(rd, mo, 0, 1);
            mo->from_speed = mo_withspeeds_entry_speed(rd, mo,
                                                       mo->from_entry);
            mo->to_speed = mo_withspeeds_entry_speed(rd, mo,
                                                     mo->to_entry);
        }
        s32 p[3];
        mo_follower_curve_pos(mo, p);
        mo->pos[0] = p[0]; mo->pos[2] = p[2];
        mo->pos[1] = p[1] + 0x10000 +
            mo_mul12(mo_sin_u16(race->mapobj_bob_angle), 0x4000);
    }
}
static void mo_update_pools(Race *race)
{
    const RaceData *rd = race->data;
    for (int i = 0; i < RACE_MAPOBJ_POOL_BASABASA; i++) {
        RaceMapObjPool *b = &race->pool_basabasa[i];
        if (!b->active) continue;
        s32 prev[3] = {b->pos[0], b->pos[1], b->pos[2]};
        float yaw = b->rot_deg[1] * 0.01745329252f;
        s32 fx = FX(-sinf(yaw)), fz = FX(cosf(yaw));
        switch (b->state) {
        case 0:
            if (b->aux[0]-- > 0) break;
            b->disabled = 0; b->alpha = 31;
            b->vel[0] += mo_mul12(fx, 0x19a);
            b->vel[1] -= 0x19a;
            b->vel[2] += mo_mul12(fz, 0x19a);
            b->pos[0] += b->vel[0]; b->pos[1] += b->vel[1];
            b->pos[2] += b->vel[2];
            if (b->aux[1]-- <= 0) b->state = 1;
            break;
        case 1:
            b->vel[0] += mo_mul12(fx, 0x19a);
            b->vel[1] += 0x19a;
            b->vel[2] += mo_mul12(fz, 0x19a);
            b->pos[0] += b->vel[0]; b->pos[1] += b->vel[1];
            b->pos[2] += b->vel[2];
            if (b->vel[1] > 0) { b->vel[1] = 0; b->state = 2; }
            break;
        case 2:
            b->pos[0] += b->vel[0]; b->pos[1] += b->vel[1];
            b->pos[2] += b->vel[2];
            if (b->aux[2]-- <= 0) b->state = 3;
            break;
        case 3:
            b->vel[0] -= mo_mul12(fx, 0xcd);
            b->vel[1] += 0x1000;
            b->vel[2] -= mo_mul12(fz, 0xcd);
            b->pos[0] += b->vel[0]; b->pos[1] += b->vel[1];
            b->pos[2] += b->vel[2];
            if (b->pos[1] >= 0x1b8000) b->active = 0;
            break;
        }
        b->step[0] = b->pos[0] - prev[0];
        b->step[1] = b->pos[1] - prev[1];
        b->step[2] = b->pos[2] - prev[2];
    }
    for (int i = 0; i < RACE_MAPOBJ_POOL_TERESA; i++) {
        RaceMapObjPool *t = &race->pool_teresa[i];
        if (!t->active) continue;
        if (--t->timer <= 0) { t->active = 0; continue; }
        t->aux[3] += 0x111;
        t->pos[0] = ((race->karts[0].pos[0] * (1 << 4))) + t->aux[0] +
            mo_mul12(mo_cos_u16(t->aux[3]), 0x8000);
        t->pos[2] = ((race->karts[0].pos[2] * (1 << 4))) + t->aux[1] +
            mo_mul12(mo_sin_u16(t->aux[3]), 0x8000);
        t->pos[1] = t->aux[2] +
            mo_mul12(mo_sin_u16(t->aux[3] * 2), 0x8000);
        int fade = t->timer > 570 ? (600 - t->timer) :
                   t->timer < 30 ? t->timer : 30;
        t->alpha = fade * 20 / 30;
    }
    for (int i = 0; i < RACE_MAPOBJ_POOL_SPIT; i++) {
        RaceMapObjPool *p = &race->pool_spit[i];
        if (!p->active) continue;
        s32 prev[3] = {p->pos[0], p->pos[1], p->pos[2]};
        s32 path[3];
        int crossed = mo_pool_follower_advance(race, p, path);
        p->aux[1] -= 0x1000;
        p->aux[0] += p->aux[1];
        if (p->aux[0] <= 0) {
            p->aux[0] = 0;
            p->aux[1] = 0x4000;
        }
        p->pos[0] = path[0]; p->pos[2] = path[2];
        p->pos[1] = path[1] + p->aux[0] + 0xf000;
        p->step[0] = p->pos[0] - prev[0];
        p->step[1] = p->pos[1] - prev[1];
        p->step[2] = p->pos[2] - prev[2];
        if (crossed && !p->follower_forward) p->active = 0;
    }
    for (int i = 0; i < RACE_MAPOBJ_POOL_NSKILLER; i++) {
        RaceMapObjPool *p = &race->pool_nskiller[i];
        if (!p->active) continue;
        if (p->state == 1) p->step[1] -= 0x400;
        p->pos[0] += p->step[0];
        p->pos[1] += p->step[1];
        p->pos[2] += p->step[2];
        if (--p->timer <= 0) p->active = 0;
    }
    for (int i = 0; i < RACE_MAPOBJ_POOL_SUNFIRE; i++) {
        RaceMapObjPool *p = &race->pool_sunfire[i];
        if (!p->active) continue;
        switch (p->state) {
        case 0:
            if (p->aux[2]-- <= 0) p->state = 1;
            break;
        case 1: {
            if (p->timer-- == 0) { p->active = 0; break; }
            p->step[1] -= 0x19a;
            if (p->step[1] < -0x8000) p->step[1] = -0x8000;
            p->pos[0] += p->step[0];
            p->pos[1] += p->step[1];
            p->pos[2] += p->step[2];
            if (p->timer > 120 && p->step[1] < 0) {
                s32 gy;
                if (mo_ground_y(rd, p->pos[0], p->pos[2],
                                p->pos[1] + 0x10000, &gy) &&
                    p->pos[1] <= gy + 0xa000) {
                    p->pos[1] = gy + 0xa000;
                    s32 dx = p->pos[0] - p->aux[0];
                    s32 dz = p->pos[2] - p->aux[1];
                    if ((s64)dx * dx + (s64)dz * dz < 0x2710000000LL) {
                        int ang = mo_rand_below(race, 65536);
                        p->step[0] = mo_mul12(mo_sin_u16(ang), 0x1800);
                        p->step[2] = mo_mul12(mo_cos_u16(ang), 0x1800);
                    } else {
                        p->step[0] = -p->step[0];
                        p->step[2] = -p->step[2];
                    }
                    p->step[1] = 0x2c00;
                    p->aux[2] += 0x3c;
                    p->state = 0;
                }
            }
            break;
        }
        case 2:
            p->step[1] -= 0xcd;
            if (p->step[1] < -0x2000) p->step[1] = -0x2000;
            p->pos[1] += p->step[1];
            if (p->step[1] < 0) {
                p->aux[3] = mo_rand_below(race, 65536);
                p->state = 3;
            }
            break;
        case 3:
            if (p->timer-- == 0) { p->active = 0; break; }
            p->step[1] -= 0xcd;
            if (p->step[1] < -0x2000) p->step[1] = -0x2000;
            p->aux[3] += 0xe39;
            p->pos[0] += mo_mul12(mo_sin_u16(p->aux[3]), 0x2000);
            p->pos[2] += mo_mul12(mo_cos_u16(p->aux[3]), 0x2000);
            p->pos[1] += p->step[1];
            break;
        }
    }
}
static void mapobj_update(Race *race)
{
    if (!race->data) return;
    race->mapobj_frame++;
    race->mapobj_bob_angle += 0x2d8;
    for (int i = 0; i < race->mapobj_count; i++) {
        RaceMapObj *mo = &race->mapobj[i];
        if (!mo->active) continue;
        for (int a = 0; a < 8; a++)
            if (mo->kart_timer[a] > 0) mo->kart_timer[a]--;
        switch (mo->kind) {
        case 101: case 201: mo_update_itembox(race, mo); break;
        case 405: case 410: case 412: mo_update_vehicle(race, mo); break;
        case 401: mo_update_kuribo(race, mo); break;
        case 402: case 433: mo_update_rock(race, mo); break;
        case 403: mo_update_dossun(race, mo); break;
        case 202: mo_update_koopa(race, mo); break;
        case 406: case 421: mo_update_wanwan(race, mo); break;
        case 424: case 436: case 437: mo_update_bound(race, mo); break;
        case 420: mo_update_burner(race, mo); break;
        case 428: mo_update_crab(race, mo); break;
        case 434: mo_update_sanbo(race, mo); break;
        case 432: case 435: mo_update_iron_ball(race, mo); break;
        case 419: mo_update_move_tree(race, mo); break;
        case 344: mo_update_airship(race, mo); break;
        case 316: mo_update_bakubaku(race, mo); break;
        case 417: mo_update_ns_killer(race, mo); break;
        case 429: mo_update_sun(race, mo); break;
        case 431: mo_update_fireball2(race, mo); break;
        case 409: mo_update_choropu(race, mo); break;
        case 411: mo_update_pukupuku(race, mo); break;
        case 413: mo_update_sman(race, mo); break;
        case 422: case 303: mo_update_pushed(race, mo); break;
        case 423: mo_update_cover(race, mo); break;
        case 408: mo_update_bubble(race, mo); break;
        case 416: mo_update_basabasa_burst(race, mo); break;
        case 414: mo_update_kanoke(race, mo); break;
        case 317: mo_update_teresa_spawner(race, mo); break;
        case 426: mo_update_pakkun(race, mo); break;
        case 313: mo_update_simple_path(race, mo); break;
        case 103: mo_update_woodbox(race, mo); break;
        case 203: case 204: case 205: case 206: case 207:
        case 208: case 209: case 425:
            mo_update_platform(race, mo); break;
        default: break;
        }
        for (int a = 0; a < 3; a++) {
            mo->step[a] = mo->pos[a] - mo->prev_pos[a];
            mo->prev_pos[a] = mo->pos[a];
        }
        if (mo->kind == 403 && mo->aux[7] == 1 && mo->state != 5)
            mo->aux[7] = 0;
    }
    mo_update_pools(race);
}


/* ------------------------------------------------------------------
 * Colisao kart x MapObj.
 * Geometria/respostas do original (MapObjectCollision* +
 * Kart::MapObjectCollision + HandleMapObjectCollisionResponse),
 * adaptadas: esfera do kart no centro do corpo (pos do race.c),
 * raio params.radius (mundo fx12 = (raio_modelo * (1 << 4))).
 * Push-out total hi+lo por eixo, Y clampado >= 0, igual ao DS.
 * ------------------------------------------------------------------ */
typedef struct {
    int hit;
    s32 off[3];    /* offset of overlap (aponta p/ outside) */
    s32 normal[3]; /* fx12 */
    s32 step[3];   /* posStep do object */
    int resp;      /* code of response final */
    int kind;
    int index;     /* index do MapObj or -1-pool */
    int pool;      /* 0 obji, 1 basabasa, 2 spit, 3 nskiller,
                      4 sunfire */
    int no_pushout;
    int hit_any;
    int touch_counted; /* score_mapobj */
} MoHit;

static int mo_norm3(s32 v[3])
{
    s64 len2 = (s64)v[0] * v[0] + (s64)v[1] * v[1] +
               (s64)v[2] * v[2];
    s32 len = (s32)isqrt64(len2);
    if (len <= 0) return 0;
    v[0] = (s32)(((s64)v[0] * (1 << 12)) / len);
    v[1] = (s32)(((s64)v[1] * (1 << 12)) / len);
    v[2] = (s32)(((s64)v[2] * (1 << 12)) / len);
    return 1;
}
static int mo_hit_sphere(const s32 kp[3], s32 kr, const s32 cp[3],
                         s32 r, MoHit *h)
{
    s32 d[3] = {kp[0] - cp[0], kp[1] - cp[1], kp[2] - cp[2]};
    s32 sum = kr + r;
    s64 d2 = (s64)d[0] * d[0] + (s64)d[1] * d[1] +
             (s64)d[2] * d[2];
    if (d2 >= (s64)sum * sum) return 0;
    s32 len = (s32)isqrt64(d2);
    s32 n[3] = {d[0], d[1], d[2]};
    if (!mo_norm3(n)) { n[0] = 0; n[1] = FX_ONE; n[2] = 0; }
    s32 depth = sum - len;
    h->hit = 1;
    h->normal[0] = n[0]; h->normal[1] = n[1]; h->normal[2] = n[2];
    h->off[0] = mo_mul12(n[0], depth);
    h->off[1] = mo_mul12(n[1], depth);
    h->off[2] = mo_mul12(n[2], depth);
    return 1;
}
static int mo_hit_cylinder(const s32 kp[3], s32 kr, const s32 cp[3],
                           s32 rx, s32 ry, MoHit *h)
{
    s32 dx = kp[0] - cp[0], dz = kp[2] - cp[2];
    s32 dy = kp[1] - cp[1];
    s32 sumx = kr + rx, sumy = kr + ry;
    if (mo_abs(dy) >= sumy) return 0;
    s64 d2 = (s64)dx * dx + (s64)dz * dz;
    if (d2 >= (s64)sumx * sumx) return 0;
    s32 len = (s32)isqrt64(d2);
    s32 n[3];
    if (len > 0) {
        n[0] = (s32)(((s64)dx * (1 << 12)) / len);
        n[2] = (s32)(((s64)dz * (1 << 12)) / len);
    } else { n[0] = FX_ONE; n[2] = 0; }
    n[1] = 0;
    s32 depth = sumx - len;
    h->hit = 1;
    h->normal[0] = n[0]; h->normal[1] = 0; h->normal[2] = n[2];
    h->off[0] = mo_mul12(n[0], depth);
    h->off[1] = 0;
    h->off[2] = mo_mul12(n[2], depth);
    return 1;
}
/* caixa/cilindro rodados only in yaw (matrix do DS reduzida) */
static int mo_hit_box_yaw(const s32 kp[3], s32 kr, const s32 cp[3],
                          float yaw_deg, const s32 half[3],
                          int cylinder, MoHit *h)
{
    float yaw = yaw_deg * 0.01745329252f;
    s32 sy = FX(sinf(yaw)), cy = FX(cosf(yaw));
    s32 dx = kp[0] - cp[0], dz = kp[2] - cp[2];
    s32 dy = kp[1] - cp[1];
    /* world -> local: forward (sin,cos), right (cos,-sin) */
    s32 lx = mo_mul12(dx, cy) - mo_mul12(dz, sy);
    s32 lz = mo_mul12(dx, sy) + mo_mul12(dz, cy);
    s32 sumx = half[0] + kr, sumy = half[1] + kr,
        sumz = half[2] + kr;
    if (mo_abs(dy) >= sumy) return 0;
    s32 nlx = 0, nlz = 0, depth = 0;
    if (cylinder) {
        s64 d2 = (s64)lx * lx + (s64)lz * lz;
        if (d2 >= (s64)sumx * sumx) return 0;
        s32 len = (s32)isqrt64(d2);
        if (len > 0) {
            nlx = (s32)(((s64)lx * (1 << 12)) / len);
            nlz = (s32)(((s64)lz * (1 << 12)) / len);
        } else nlx = FX_ONE;
        depth = sumx - len;
    } else {
        if (mo_abs(lx) >= sumx || mo_abs(lz) >= sumz) return 0;
        s32 px = sumx - mo_abs(lx), pz = sumz - mo_abs(lz);
        if (px < pz) {
            nlx = lx >= 0 ? FX_ONE : -FX_ONE;
            depth = px;
        } else {
            nlz = lz >= 0 ? FX_ONE : -FX_ONE;
            depth = pz;
        }
    }
    s32 loffx = mo_mul12(nlx, depth), loffz = mo_mul12(nlz, depth);
    h->hit = 1;
    h->normal[0] = mo_mul12(nlx, cy) + mo_mul12(nlz, sy);
    h->normal[1] = 0;
    h->normal[2] = -mo_mul12(nlx, sy) + mo_mul12(nlz, cy);
    h->off[0] = mo_mul12(loffx, cy) + mo_mul12(loffz, sy);
    h->off[1] = 0;
    h->off[2] = -mo_mul12(loffx, sy) + mo_mul12(loffz, cy);
    return 1;
}
static int mo_effect_of(Race *race, int kart_idx)
{
    const ItemKartState *ik = &race->items.karts[kart_idx];
    if (ik->bullet_timer > 0) return 3; /* killer */
    if (ik->star_timer > 0) return 1;   /* star */
    if (ik->boo_timer > 0) return 2;    /* boo */
    return 0;
}
static void mo_apply_response(Race *race, int kart_idx, MoHit *h)
{
    RaceKart *k = &race->karts[kart_idx];
    int resp = h->resp;
    if (resp <= 0) return;
    s32 speed = (s32)isqrt64((s64)k->vel[0] * k->vel[0] +
                             (s64)k->vel[2] * k->vel[2]);
    s32 world_speed = (speed * (1 << 4));
    int spin_ok = h->hit_any || world_speed > 0x3000;
    int output = 0;
    switch (resp) {
    case 1:
        break;
    case 2: output = 0xb; break;
    case 3:
        if (spin_ok && k->spin_timer <= 0) {
            k->spin_timer = 55;
            if (kart_idx == 0) h->touch_counted = 1;
        }
        output = 0xb;
        break;
    case 4:
        if (spin_ok && k->spin_timer <= 0) {
            k->spin_timer = 70;
            if (kart_idx == 0) h->touch_counted = 1;
        }
        output = 0xb;
        break;
    case 5:
        if (k->spin_timer <= 0) k->spin_timer = 70;
        if (kart_idx == 0) h->touch_counted = 1;
        break;
    case 6:
        if (spin_ok && k->spin_timer <= 0) {
            k->spin_timer = 70;
            if (kart_idx == 0) h->touch_counted = 1;
        }
        break;
    case 7: case 8: case 9: case 10: {
        /* flip / push-flip: spin forte + jump small.
         * colisao-fix (armadilha da toupeira): choropu 409 e
         * cover/poo 423 (Airship) sao ambos resp7. Lancamento
         * era vel[1]=FX_ONE (1,0 unid/f) sem cooldown: o kart
         * subia, o latch limpava no ar, caia no mesmo mole e
         * relancava p/ sempre. Agora: launch resp7 limitado a
         * 0x1c0, mole nao redispara no ar nem em spin (entrada
         * consumida, push-out segue), e o latch nao limpa no
         * ar (mapobj_collide). */
        int mole = h->kind == 409 || h->kind == 423;
        if (mole && (k->airborne || k->spin_timer > 0)) break;
        if (k->spin_timer <= 0)
            k->spin_timer = resp == 10 ? 90 : 75;
        {
            fx32 launch = resp == 7 ? 0x1c0 : FX_ONE;
            if (k->vel[1] < launch) k->vel[1] = launch;
        }
        k->airborne = 1;
        if (kart_idx == 0) h->touch_counted = 1;
        output = resp == 7 ? 4 : 4;
        break;
    }
    case 11:
        if (k->spin_timer <= 0) k->spin_timer = 60;
        if (kart_idx == 0) h->touch_counted = 1;
        break;
    case 12: output = 5; break;
    case 13:
        race->items.karts[kart_idx].boost_timer = 0;
        k->speed = 0; k->speed_x = 0;
        output = 5;
        break;
    case 14:
        race->items.karts[kart_idx].boost_timer = 0;
        k->speed = 0; k->speed_x = 0;
        k->spin_timer = 55;
        output = 5;
        break;
    default:
        break;
    }
    if (output & 2) {
        /* corte of speed by the angle of contact */
        s32 fx, fz;
        mo_kart_fwd(k, &fx, &fz);
        s32 dot = mo_mul12(fx, h->normal[0]) +
                  mo_mul12(fz, h->normal[2]);
        s32 factor = dot + FX_ONE;
        if (factor < 0x29) factor = 0x29;
        if (factor > FX_ONE) factor = FX_ONE;
        s32 hf = mo_mul12(k->hit_factor, factor);
        if (hf < 0x29) hf = 0x29;
        k->hit_factor = hf;
    }
    if (output & 1) {
        /* empurrao by the posStep projetado in the normal */
        s32 push[3];
        if (output & 4) {
            push[0] = h->step[0]; push[1] = h->step[1];
            push[2] = h->step[2];
        } else {
            s32 d = mo_mul12(h->step[0], h->normal[0]) +
                    mo_mul12(h->step[1], h->normal[1]) +
                    mo_mul12(h->step[2], h->normal[2]);
            push[0] = mo_mul12(h->normal[0], d);
            push[1] = mo_mul12(h->normal[1], d);
            push[2] = mo_mul12(h->normal[2], d);
        }
        s64 len2 = (s64)push[0] * push[0] +
                   (s64)push[1] * push[1] +
                   (s64)push[2] * push[2];
        s32 dotn = mo_mul12(push[0], h->normal[0]) +
                   mo_mul12(push[1], h->normal[1]) +
                   mo_mul12(push[2], h->normal[2]);
        if (len2 > (s64)0x1000 * 0x1000 && dotn >= 0) {
            s32 fx, fz;
            mo_kart_fwd(k, &fx, &fz);
            s32 fwd = mo_mul12(push[0], fx) + mo_mul12(push[2], fz);
            s32 model = fwd >> 4;
            if (k->speed < model) k->speed = model;
            if (k->speed_x < fwd) k->speed_x = fwd;
            k->hit_vel[0] += (push[0] - mo_mul12(fx, fwd)) >> 4;
            k->hit_vel[1] += push[1] >> 4;
            k->hit_vel[2] += (push[2] - mo_mul12(fz, fwd)) >> 4;
        }
    }
}
/* callbacks first-response by kind (returns resp sobrescrita or -1) */
static int mo_first_response(Race *race, int kart_idx, RaceMapObj *mo,
                             MoHit *h, int effect)
{
    const RaceData *rd = race->data;
    const s16 *set = mo_settings(rd, mo);
    RaceKart *k = &race->karts[kart_idx];
    int resp = -1;
    switch (mo->kind) {
    case 405: case 410: case 412:
        if ((effect == 1 || effect == 3) && mo->state == 0) {
            mo->state = 1;
            mo->timer = 0x14;
            mo->aux[1] += 0x7000;
        }
        break;
    case 401:
        if ((effect == 1 || effect == 3) && mo->state == 0) {
            mo->state = 1; /* stretch */
            mo->disabled = 1;
        }
        break;
    case 402: case 433:
        if (effect == 1 || effect == 3) {
            mo_rock_reset(rd, mo);
            resp = 4;
        }
        break;
    case 403:
        if (effect == 1 || effect == 3) {
            /* sliding spin */
            s32 kfx, kfz;
            mo_kart_fwd(k, &kfx, &kfz);
            s32 dx = ((k->pos[0] * (1 << 4))) - mo->pos[0];
            s32 dz = ((k->pos[2] * (1 << 4))) - mo->pos[2];
            s32 dot = mo_mul12(kfx, dx) + mo_mul12(kfz, dz);
            if (dot > 0) mo->forward = !mo->forward;
            mo->aux[4] = mo->forward ? 1 : -1;
            mo->speed = mo->scale[1] >= 1.0f ? 0xa800 : 0x8000;
            mo->prog_step = 0;
            mo->aux[5] = 0x1b58;
            mo->state = 7;
            mo->timer = 0;
            resp = 4;
        }
        break;
    case 406: case 421:
        if ((effect == 1 || effect == 3) && mo->state != 2) {
            mo->state = 2;
            mo->aux[5] = 0xd000;
            mo->aux[6] = 0x4000;
            resp = 4;
        }
        break;
    case 428:
        if (effect == 1 || effect == 3) {
            s32 kfx, kfz;
            mo_kart_fwd(k, &kfx, &kfz);
            mo->aux_vel[0] = mo_mul12(kfx, 0x1800);
            mo->aux_vel[2] = mo_mul12(kfz, 0x1800);
            mo->aux[1] = 0x4000;
            mo->state = 2;
            mo->timer = 90;
            mo->disabled = 1;
            resp = 4;
        }
        break;
    case 434:
        if (effect == 1 || effect == 3) {
            mo_sanbo_launch(race, mo);
            resp = 4;
        } else {
            /* CollideKartWithSanbo sem firstResponse=1:
             * mFastWobbleTimer = 60 (balanca rapido) */
            mo->aux[2] = 60;
        }
        break;
    case 409:
        if ((effect == 1 || effect == 3) && mo->state != 6) {
            s32 kfx, kfz;
            mo_kart_fwd(k, &kfx, &kfz);
            mo->aux_vel[0] = mo_mul12(kfx, 0x2000);
            mo->aux_vel[2] = mo_mul12(kfz, 0x2000);
            mo->aux[2] = 0x4000;
            mo->state = 6;
            mo->timer = 90;
            mo->disabled = 1;
            resp = 4;
        }
        break;
    case 413:
        if ((effect == 1 || effect == 3) && mo->state == 0) {
            mo->state = 1;
            mo->aux_f[2] = 0x4000 / 65536.0f;
            mo->disabled = 1;
        }
        break;
    case 411:
        if ((effect == 1 || effect == 3) && mo->state == 0) {
            s32 kfx, kfz;
            mo_kart_fwd(k, &kfx, &kfz);
            mo->aux_vel[0] = mo_mul12(kfx, 0x2000);
            mo->aux_vel[2] = mo_mul12(kfz, 0x2000);
            mo->aux[1] = 0x4000;
            mo->state = 1;
            mo->disabled = 1;
            resp = 4;
        }
        break;
    case 422: case 303: {
        /* HitPushedObjectByKart: so com firstResponse=1
         * (estrela/killer). Toque normal: cano/pakkun BLOQUEIA
         * (resp 2 + push-out) e fica no lugar -- antes qualquer
         * encostada lancava o cano p/ sempre (t16/t20). */
        if (effect != 1 && effect != 3) break;
        if (mo->state != 0) break;
        s32 kfx, kfz;
        mo_kart_fwd(k, &kfx, &kfz);
        s32 dx = mo->pos[0] - ((k->pos[0] * (1 << 4)));
        s32 dz = mo->pos[2] - ((k->pos[2] * (1 << 4)));
        s32 cross = mo_mul12(kfx, dz) - mo_mul12(kfz, dx);
        int side = cross > 0 ? 1 : -1;
        s32 push = mo->kind == 422 ? 0x1800 : 0x2000;
        mo->aux_vel[0] = side * mo_mul12(kfz, push) +
            ((k->vel[0] * (1 << 3)));
        mo->aux_vel[2] = -side * mo_mul12(kfx, push) +
            ((k->vel[2] * (1 << 3)));
        mo->aux_vel[1] = mo->kind == 422 ? 0x4000 : 0x5000;
        mo->aux[1] = (mo->kind == 422 ? 0x800 : 0x400) * side;
        mo->state = 1;
        mo->disabled = 1;
        break;
    }
    case 103:
        if (effect == 1 || effect == 3 ||
            (s32)isqrt64((s64)k->vel[0] * k->vel[0] +
                         (s64)k->vel[2] * k->vel[2]) >
                mo->aux[0]) {
            mo->state = 1;
            mo->timer = 0;
            mo->disabled = 1;
            mo->visible = 0;
            /* item of the woodbox: without API of spawn of item;
             * documentado as limit */
            resp = 4;
        }
        break;
    case 424: case 436: case 437: {
        /* bounce lateral: posStep perpendicular to the forward */
        if (mo->kart_timer[kart_idx] > 0) {
            resp = 3;
            break;
        }
        s32 kfx, kfz;
        mo_kart_fwd(k, &kfx, &kfz);
        s32 dx = ((k->pos[0] * (1 << 4))) - mo->pos[0];
        s32 dz = ((k->pos[2] * (1 << 4))) - mo->pos[2];
        s32 cross = mo_mul12(kfx, dz) - mo_mul12(kfz, dx);
        int side = cross >= 0 ? 1 : -1;
        h->step[0] = side * mo_mul12(kfz, 0xc000);
        h->step[2] = -side * mo_mul12(kfx, 0xc000);
        h->step[1] = 0x19a * 16;
        mo->timer = 40;
        mo->kart_timer[kart_idx] = 30;
        resp = 12;
        break;
    }
    case 425: { /* flipper */
        if (mo->kart_timer[kart_idx] > 0) {
            resp = 2;
            break;
        }
        if (mo->state == 1 || mo->state == 2) {
            s32 dx = ((k->pos[0] * (1 << 4))) - mo->pos[0];
            s32 dz = ((k->pos[2] * (1 << 4))) - mo->pos[2];
            s32 dist = (s32)isqrt64((s64)dx * dx + (s64)dz * dz);
            float dir = mo->state == 1 ? 1.0f : -1.0f;
            if (set[0]) dir = -dir;
            float yaw = mo->rot_deg[1] * 0.01745329252f;
            s32 mag = mo_mul12(dist, 0x19a) * 4;
            h->step[0] = mo_mul12(FX(sinf(yaw)),
                                  (s32)(mag * dir));
            h->step[2] = mo_mul12(FX(cosf(yaw)),
                                  (s32)(mag * dir));
            h->step[1] = 0;
            mo->kart_timer[kart_idx] = 30;
            resp = 14;
        } else {
            resp = 12;
        }
        break;
    }
    default:
        break;
    }
    return resp;
}
/* plataformas: koopa_block/rotary/bridge (top + arrasto) */
static int mo_platform_hit(Race *race, int kart_idx, RaceMapObj *mo,
                           const s32 kp[3], s32 kr, MoHit *h)
{
    RaceKart *k = &race->karts[kart_idx];
    float yaw = mo->rot_deg[1] * 0.01745329252f;
    s32 sy = FX(sinf(yaw)), cy = FX(cosf(yaw));
    s32 dx = kp[0] - mo->pos[0], dz = kp[2] - mo->pos[2];
    s32 lx = mo_mul12(dx, cy) - mo_mul12(dz, sy);
    s32 lz = mo_mul12(dx, sy) + mo_mul12(dz, cy);
    s32 halfx, halfz, top;
    if (mo->kind == 202) {
        halfx = (s32)(mo->scale[0] * 0x190000);
        halfz = (s32)(mo->scale[2] * 0xaf000);
        top = mo->pos[1];
    } else if (mo->kind == 204) {
        halfx = (s32)(mo->scale[0] * 0x5a000);
        halfz = (s32)(mo->scale[2] * 0x15e000);
        top = mo->pos[1] + (s32)(mo->scale[1] * 0xf000);
        /* inclinacao of the bridge: height by the lx */
        float tilt = mo->rot_deg[0] * 0.01745329252f;
        top += (s32)(-sinf(tilt) * (lx / 65536.0f) * 65536.0f);
    } else { /* rotary 203/206/208/209: cylinder */
        s32 r = mo->extent[0];
        if ((s64)dx * dx + (s64)dz * dz > (s64)r * r) return 0;
        halfx = halfz = r;
        top = mo->pos[1] + mo->extent[1];
        lx = lz = 0;
    }
    if (mo->kind == 202 || mo->kind == 204) {
        if (mo_abs(lx) > halfx || mo_abs(lz) > halfz) return 0;
    }
    s32 feet = kp[1] - kr;
    /* colisao-fix: lift so se os pes ja estao a <=0,5 do topo
     * (antes 2,5: kart embaixo era teleportado p/ cima atraves
     * da plataforma). Excecao medida na t14 (kind208): step-up
     * grounded da superficie adjacente (chao a <=1,5 do topo,
     * pes a <=2,0) -- sem ela os bots nao sobem na plataforma
     * e travam a volta. No ar/embaixo longe do chao, sem lift. */
    {
        int step_up = !k->airborne && feet >= top - 0x20000 &&
                      k->ground_y >= (top >> 4) - FX(1.5f);
        if (feet > top + 0x8000 ||
            (feet < top - 0x8000 && !step_up)) return 0;
    }
    if (k->vel[1] > FX(2.0f)) return 0; /* uploading fast: passa */
    /* pousa no top e arrasta with o movement of the platform */
    s32 lift = top - feet;
    if (lift < 0) lift = 0;
    h->hit = 1;
    h->no_pushout = 1;
    h->resp = 0;
    h->normal[0] = 0; h->normal[1] = FX_ONE; h->normal[2] = 0;
    h->off[0] = h->off[1] = h->off[2] = 0;
    k->pos[1] += lift >> 4;
    if (k->vel[1] < 0) k->vel[1] = 0;
    k->airborne = 0;
    /* arrasto: speed tangencial (rotacao) + step (koopa) */
    if (mo->kind == 202) {
        k->pos[0] += mo->step[0] >> 4;
        k->pos[2] += mo->step[2] >> 4;
    } else if (mo->kind == 204) {
        k->pos[1] += (s32)((mo->aux_f[0] - mo->aux_f[1]) *
                           0.01745329252f * (lx / 16.0f));
    } else {
        float dang = (mo->aux_f[0] - mo->aux_f[1]) *
            0.01745329252f;
        float px = dx / 65536.0f, pz = dz / 65536.0f;
        k->pos[0] += (s32)((px * cosf(dang) - pz * sinf(dang) -
                            px) * 4096.0f);
        k->pos[2] += (s32)((px * sinf(dang) + pz * cosf(dang) -
                            pz) * 4096.0f);
    }
    (void)race;
    return 1;
}
static int mo_object_hit(Race *race, int kart_idx, RaceMapObj *mo,
                         const s32 kp[3], s32 kr, MoHit *h)
{
    const RaceData *rd = race->data;
    memset(h, 0, sizeof *h);
    h->index = (int)(mo - race->mapobj);
    h->kind = mo->kind;
    h->step[0] = mo->step[0];
    h->step[1] = mo->step[1];
    h->step[2] = mo->step[2];
    const MoKindInfo *info = mo_kind_info(mo->kind);
    h->hit_any = info && info->hit_any;
    switch (mo->kind) {
    case 202: case 203: case 204: case 206: case 208: case 209:
        return mo_platform_hit(race, kart_idx, mo, kp, kr, h);
    case 405: case 410: case 412: {
        /* box do veiculo */
        s32 half[3];
        if (mo->kind == 405) {
            half[0] = (s32)(mo->scale[0] * 0xd000);
            half[1] = (s32)(mo->scale[1] * 0x14000);
            half[2] = (s32)(mo->scale[2] * 0x21000);
        } else if (mo->kind == 410) {
            half[0] = (s32)(mo->scale[0] * 0xc000);
            half[1] = (s32)(mo->scale[1] * 0xa000);
            half[2] = (s32)(mo->scale[2] * 0x15000);
        } else {
            half[0] = (s32)(mo->scale[0] * 0x15000);
            half[1] = (s32)(mo->scale[1] * 0x1b800);
            half[2] = (s32)(mo->scale[2] * 0x37000);
        }
        s32 cp[3] = {mo->pos[0], mo->pos[1] + half[1], mo->pos[2]};
        return mo_hit_box_yaw(kp, kr, cp, mo->rot_deg[1], half,
                              0, h);
    }
    case 424: case 436: case 437: {
        s32 cp[3] = {mo->pos[0], mo->pos[1] + mo->extent[1],
                     mo->pos[2]};
        return mo_hit_cylinder(kp, kr, cp, mo->extent[0],
                               mo->extent[1], h);
    }
    case 423: { /* cover */
        s32 dx = kp[0] - mo->pos[0];
        s32 dy = kp[1] - mo->pos[1];
        s32 dz = kp[2] - mo->pos[2];
        if (dy >= mo->aux[0] + kr) return 0;
        s32 r = mo->extent[0] + kr;
        if ((s64)dx * dx + (s64)dy * dy + (s64)dz * dz >=
            (s64)r * r)
            return 0;
        h->hit = 1;
        s32 n[3] = {dx, dy, dz};
        if (!mo_norm3(n)) { n[0] = 0; n[1] = FX_ONE; n[2] = 0; }
        h->normal[0] = n[0]; h->normal[1] = n[1];
        h->normal[2] = n[2];
        if ((mo->state == 4 || mo->state == 6) &&
            mo->aux[0] > 0x7800) {
            s32 len = (s32)isqrt64((s64)dx * dx + (s64)dy * dy +
                                   (s64)dz * dz);
            s32 depth = r - len;
            h->off[0] = mo_mul12(n[0], depth);
            h->off[1] = mo_mul12(n[1], depth);
            h->off[2] = mo_mul12(n[2], depth);
        } else {
            h->no_pushout = 1;
        }
        return 1;
    }
    case 431: { /* fireball2: only elemento external of each row */
        float yaw = mo->rot_deg[1] * 0.01745329252f;
        s32 sy = FX(sinf(yaw)), cy = FX(cosf(yaw));
        s32 radius = (mo->aux[1] * (1 << 12));
        for (int row = 0; row < mo->aux[0]; row++) {
            int ang = mo->aux[4] + row * 65536 /
                (mo->aux[0] > 0 ? mo->aux[0] : 1) + mo->aux[5];
            s32 lx = mo_mul12(mo_sin_u16(ang), radius);
            s32 ly = mo_mul12(mo_cos_u16(ang), radius);
            s32 cp[3];
            cp[0] = mo->pos[0] + mo_mul12(lx, cy);
            cp[1] = mo->pos[1] + ly;
            cp[2] = mo->pos[2] - mo_mul12(lx, sy);
            if (mo_hit_sphere(kp, kr, cp, 0xf000, h)) {
                h->no_pushout = 1;
                return 1;
            }
        }
        return 0;
    }
    case 425: { /* flipper: box do braco */
        float yaw = mo->rot_deg[1] * 0.01745329252f;
        s32 cp[3];
        cp[0] = mo->pos[0] +
            (s32)(sinf(yaw) * 4.7f * 65536.0f * mo->scale[0]);
        cp[1] = mo->pos[1] + (s32)(mo->scale[1] * 0x1e000);
        cp[2] = mo->pos[2] +
            (s32)(cosf(yaw) * 4.7f * 65536.0f * mo->scale[0]);
        s32 half[3] = {(s32)(mo->scale[0] * 0x5f000),
                       (s32)(mo->scale[1] * 0x1e000),
                       (s32)(mo->scale[2] * 0x19000)};
        return mo_hit_box_yaw(kp, kr, cp, mo->rot_deg[1], half,
                              0, h);
    }
    case 207: { /* pendulum: sphere with clamp axial */
        s32 cp[3] = {mo->pos[0], mo->pos[1], mo->pos[2]};
        return mo_hit_sphere(kp, kr, cp, mo->extent[0], h);
    }
    case 205: { /* second_hand: box rodada (aprox. yaw) */
        s32 cp[3] = {mo->pos[0], mo->pos[1], mo->pos[2]};
        float ang = mo->aux_f[0] * 0.01745329252f;
        cp[0] += (s32)(sinf(mo->rot_deg[1] * 0.01745329252f) *
                       cosf(ang) * 6.0f * 65536.0f * mo->scale[2]);
        cp[2] += (s32)(cosf(mo->rot_deg[1] * 0.01745329252f) *
                       cosf(ang) * 6.0f * 65536.0f * mo->scale[2]);
        cp[1] += (s32)(sinf(ang) * 6.0f * 65536.0f * mo->scale[2]);
        s32 half[3] = {mo->extent[0], mo->extent[1],
                       (s32)(mo->scale[2] * 0x640000)};
        int hit = mo_hit_box_yaw(kp, kr, cp, mo->rot_deg[1],
                                 half, 0, h);
        if (hit) h->no_pushout = 1;
        return hit;
    }
    case 403:
        if (mo->state == 4 || mo->aux[7] == 1) {
            /* kart embaixo: response do kind 404 (scale table) */
            s32 cp[3] = {mo->pos[0],
                         mo->pos[1] + (s32)(mo->scale[1] * 0x10000),
                         mo->pos[2]};
            if (mo_hit_cylinder(kp, kr, cp, mo->extent[0],
                                mo->extent[1], h)) {
                h->resp = 11;
                h->no_pushout = 1;
                return 2; /* resp already definida */
            }
            return 0;
        }
        /* fallthrough cylinder generic */
        __attribute__((fallthrough));
    default: {
        int shape = mo->shape;
        if (shape == 0) return 0;
        if (mo->kind == 103) {
            s32 cp[3] = {mo->pos[0], mo->pos[1], mo->pos[2]};
            s32 half[3] = {mo->extent[0], mo->extent[1],
                           mo->extent[2]};
            return mo_hit_box_yaw(kp, kr, cp, mo->rot_deg[1],
                                  half, 0, h);
        }
        if (shape == 1) {
            s32 cp[3] = {mo->pos[0],
                         mo->pos[1] + mo->extent[0], mo->pos[2]};
            if (mo->kind == 409 || mo->kind == 411 ||
                mo->kind == 408 || mo->kind == 428 ||
                mo->kind == 401 || mo->kind == 413 ||
                mo->kind == 434 || mo->kind == 432 ||
                mo->kind == 402 || mo->kind == 433 ||
                mo->kind == 406 || mo->kind == 421) {
                cp[1] = mo->pos[1] + mo->extent[0];
            }
            return mo_hit_sphere(kp, kr, cp, mo->extent[0], h);
        }
        if (shape == 2 || shape == 3) {
            s32 cp[3] = {mo->pos[0],
                         mo->pos[1] + mo->extent[1], mo->pos[2]};
            return mo_hit_cylinder(kp, kr, cp, mo->extent[0],
                                   mo->extent[1], h);
        }
        if (shape == 4) {
            s32 half[3] = {mo->extent[0], mo->extent[1],
                           mo->extent[2]};
            s32 cp[3] = {mo->pos[0],
                         mo->pos[1] + mo->extent[1], mo->pos[2]};
            return mo_hit_box_yaw(kp, kr, cp, mo->rot_deg[1],
                                  half, 0, h);
        }
        if (shape == 5) {
            /* custom without case own: sphere no extentX */
            s32 cp[3] = {mo->pos[0],
                         mo->pos[1] + mo->extent[0], mo->pos[2]};
            return mo_hit_sphere(kp, kr, cp, mo->extent[0], h);
        }
        (void)rd;
        return 0;
    }
    }
}
static void mapobj_collide(Race *race)
{
    const RaceData *rd = race->data;
    if (!rd) return;
    for (int kart_idx = 0; kart_idx < race->active_karts &&
         kart_idx < RACE_KARTS; kart_idx++) {
        RaceKart *k = &race->karts[kart_idx];
        if (k->finished && kart_idx != 0) continue;
        s32 kr = mo_kart_radius(rd, kart_idx);
        s32 kp[3] = {(k->pos[0] * (1 << 4)), (k->pos[1] * (1 << 4)),
                     (k->pos[2] * (1 << 4))};
        int effect = mo_effect_of(race, kart_idx);
        if (effect == 2) continue; /* boo intangivel */
        s32 lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0};
        int touched[64], touched_n = 0;
        /* objects OBJI */
        for (int i = 0; i < race->mapobj_count; i++) {
            RaceMapObj *mo = &race->mapobj[i];
            if (!mo->active || mo->disabled || !mo->collidable)
                continue;
            /* cull fast XZ */
            s32 dx = kp[0] - mo->pos[0];
            s32 dz = kp[2] - mo->pos[2];
            s32 reach = kr + mo->extent[0] + mo->extent[2] +
                        0x80000;
            if (mo->kind == 431) reach += (mo->aux[1] * (1 << 12));
            if (mo_abs(dx) > reach || mo_abs(dz) > reach)
                continue;
            MoHit h;
            int r = mo_object_hit(race, kart_idx, mo, kp, kr, &h);
            if (!r) continue;
            if (touched_n < 64) touched[touched_n++] = i;
            /* resposta/callback so na entrada do contato
             * (firstResponse do DS); push-out todo frame */
            int entry = !(mo->hit_mask & (1 << kart_idx));
            mo->hit_mask |= 1 << kart_idx;
            if (!entry && r != 2) {
                /* chama/poca/bolha/fireball2/second_hand: resp so
                 * na entrada; dentro nao corta velocidade todo
                 * frame (bot nao fica preso no obstaculo) */
                h.resp = (mo->kind == 13 || mo->kind == 205 ||
                          mo->kind == 408 || mo->kind == 420 ||
                          mo->kind == 431) ? 0 : 2;
            } else if (r != 2) {
                int first = mo_first_response(race, kart_idx, mo,
                                              &h, effect);
                if (first >= 0) h.resp = first;
                else h.resp = mo_response_for(mo->kind, effect);
            }
            if (mo->kind == 13 || mo->kind == 420 ||
                mo->kind == 408 || mo->kind == 431 ||
                mo->kind == 205)
                h.no_pushout = 1;
            mo_apply_response(race, kart_idx, &h);
            if (h.touch_counted && kart_idx == 0)
                race->score_mapobj++;
            if (!h.no_pushout) {
                for (int a = 0; a < 3; a++) {
                    if (h.off[a] < lo[a]) lo[a] = h.off[a];
                    if (h.off[a] > hi[a]) hi[a] = h.off[a];
                }
            }
            /* atualiza kp p/ proximos tests */
            kp[0] = (k->pos[0] * (1 << 4));
            kp[1] = (k->pos[1] * (1 << 4));
            kp[2] = (k->pos[2] * (1 << 4));
        }
        /* clears latch of the objects not tocados in this frame */
        for (int i = 0; i < race->mapobj_count; i++) {
            int was = 0;
            for (int t = 0; t < touched_n; t++)
                if (touched[t] == i) { was = 1; break; }
            if (!was) {
                /* colisao-fix: mole 409/423 mantem o latch
                 * enquanto o kart esta no ar (senao a queda de
                 * volta nele e uma "entrada" nova = relancamento) */
                if ((race->mapobj[i].kind == 409 ||
                     race->mapobj[i].kind == 423) && k->airborne)
                    continue;
                race->mapobj[i].hit_mask &= ~(1 << kart_idx);
            }
        }
        /* pools colisiveis */
        for (int p = 0; p < 4; p++) {
            RaceMapObjPool *pool = p == 0 ? race->pool_basabasa :
                p == 1 ? race->pool_spit :
                p == 2 ? race->pool_nskiller : race->pool_sunfire;
            int pool_n = p == 0 ? RACE_MAPOBJ_POOL_BASABASA :
                p == 1 ? RACE_MAPOBJ_POOL_SPIT :
                p == 2 ? RACE_MAPOBJ_POOL_NSKILLER :
                RACE_MAPOBJ_POOL_SUNFIRE;
            for (int i = 0; i < pool_n; i++) {
                RaceMapObjPool *po = &pool[i];
                if (!po->active || po->disabled) continue;
                s32 dx = kp[0] - po->pos[0];
                s32 dz = kp[2] - po->pos[2];
                if (mo_abs(dx) > 0x40000 || mo_abs(dz) > 0x40000)
                    continue;
                if (po->hit_mask & (1 << kart_idx)) continue;
                s32 r = p == 0 ? 0x8000 : p == 1 ? 0x9000 :
                        p == 2 ? 0x10000 : 0xa000;
                MoHit h;
                memset(&h, 0, sizeof h);
                h.kind = po->kind;
                h.index = i;
                h.pool = p + 1;
                h.step[0] = po->step[0];
                h.step[1] = po->step[1];
                h.step[2] = po->step[2];
                if (!mo_hit_sphere(kp, kr, po->pos, r, &h))
                    continue;
                po->hit_mask |= 1 << kart_idx;
                h.no_pushout = 1;
                if (p == 0) {
                    /* basabasa: empurrao lateral */
                    s32 kfx, kfz;
                    mo_kart_fwd(k, &kfx, &kfz);
                    s32 ddx = kp[0] - po->pos[0];
                    s32 ddz = kp[2] - po->pos[2];
                    s32 cross = mo_mul12(kfx, ddz) -
                                mo_mul12(kfz, ddx);
                    int side = cross >= 0 ? 1 : -1;
                    h.step[0] = side * mo_mul12(kfz, 0x1333 * 16);
                    h.step[2] = -side * mo_mul12(kfx, 0x1333 * 16);
                    h.step[1] = 0;
                    h.resp = 12;
                } else if (p == 2 &&
                           (effect == 1 || effect == 3)) {
                    po->step[0] = po->step[0] * (1 << 10);
                    po->step[2] = po->step[2] * (1 << 10);
                    po->step[1] = 0x4000;
                    po->timer = 0x78;
                    po->state = 1;
                    po->disabled = 1;
                    h.resp = 4;
                } else if (p == 3 &&
                           (effect == 1 || effect == 3) &&
                           po->state == 1) {
                    po->state = 2;
                    po->step[1] = 0x4000;
                    po->timer = 0x12c;
                    po->disabled = 1;
                    h.resp = 4;
                } else {
                    h.resp = mo_response_for(po->kind, effect);
                }
                mo_apply_response(race, kart_idx, &h);
                if (h.touch_counted && kart_idx == 0)
                    race->score_mapobj++;
            }
        }
        /* push-out total */
        s32 push[3];
        push[0] = hi[0] + lo[0];
        push[1] = hi[1] + lo[1];
        push[2] = hi[2] + lo[2];
        if (push[1] < 0) push[1] = 0;
        k->pos[0] += push[0] >> 4;
        k->pos[1] += push[1] >> 4;
        k->pos[2] += push[2] >> 4;
    }
}

/* Fase 16 frente F (Claude rodada 1): expoe a IA real dos bots
 * p/ o autopilot do tracks_host_test. Ver race.h: kart 0 nao
 * teleporta na recuperacao. Nao usado pelo jogo. */
void race_ai_input(Race *race, int kart_idx, RaceInput2 *in)
{
    if (!race || !race->data || !in || kart_idx < 0 ||
        kart_idx >= RACE_KARTS) {
        if (in) memset(in, 0, sizeof(*in));
        return;
    }
    bot_input(race, &race->karts[kart_idx], in);
}

void race_start(Race *race, const RaceData *data)
{
    /* config of IA/pontos GP can vir setada by the main before */
    int keep_diff = race->ai_difficulty, keep_gp = race->ai_is_gp;
    int keep_points[8];
    memcpy(keep_points, race->gp_points, sizeof(keep_points));
    memset(race, 0, sizeof(*race));
    memcpy(race->gp_points, keep_points, sizeof(keep_points));
    race->data = data;
    race->countdown = 180; /* 3 s */
    race->phase = RACE_PHASE_PRERACE;
    race->cc = 150; race->param_row = 0;
    race->active_karts = RACE_KARTS; race->laps = RACE_LAPS;
    race->items_enabled = 1; race->shell_hit_kart = -1;
    race->ai_difficulty = keep_diff; race->ai_is_gp = keep_gp;
    race->ai_rng = 0x4D4B4453u; race->staff_ghost_kart = -1;
    race->staff_ghost_prev_keys = -1;
    items_init(&race->items, 0x4D4B4453u, 1);
    race->item_table = ITEM_TABLE_GP; race->item_events = 0;
    /* KTPS yaw: frente do kart e' (sin,cos) no original; nossa
     * convencao e' (-sin,-cos), entao soma 180 graus. Sem isso o
     * grid nascia de costas p/ a pista (checkpoint 0 nunca cruzava
     * na maioria das pistas; Figure-8 mascarava). */
    fx32 yaw = (fx32)(((s64)(data->spawn_yaw_deg + FX(180.0f)) * 25736) / 1474560);
    fx32 fx_ = -fx_sin(yaw), fz_ = -fx_cos(yaw);
    fx32 rx = fx_cos(yaw), rz = -fx_sin(yaw);
    /* grid 2x4 behind do spawn: player in 8o (last), bots in the front */
    for (int i = 0; i < RACE_KARTS; i++) {
        RaceKart *k = &race->karts[i];
        int slot = (i == 0) ? 7 : i - 1;
        int row = slot / 2, col = slot % 2;
        fx32 back = FX(2.0f) + row * FX(3.2f);
        fx32 side = col ? FX(2.6f) : FX(-2.6f);
        k->pos[0] = data->spawn[0] - fx_mul(fx_, back) + fx_mul(rx, side);
        k->pos[2] = data->spawn[2] - fx_mul(fz_, back) + fx_mul(rz, side);
        fx32 gy; int surf;
        k->pos[1] = race_ground(data, k->pos[0], k->pos[2],
                                data->spawn[1] + FX(4.0f), &gy, &surf)
                    ? gy : data->spawn[1];
        k->yaw = yaw; k->move_yaw = yaw;
        k->ground_y = k->pos[1]; k->air_frames = 0;
        k->surf_factor_state = FX_ONE;
        k->lap = 0; k->checkpoint = 0; k->position = slot + 1;
        k->state = RACE_KART_PRERACE; k->cp_total = 0;
        k->cp_number = -1; k->cp_inorder = -1;
        k->epoi_idx = 0;
        k->respawn_streak = 0; k->respawn_streak_cp = -1;
        k->skill = FX_ONE; /* legado, without uso in the phase 6 */
        k->grid_offset = side;
        k->side_offset = 0; /* ratio; grid_offset vale until frame 180 */
        k->last_drift_epoi = -1;
        k->ai_limit = 0; k->ai_turn_limit = 0xa000;
        k->ai_turn_deg = 0;
        k->item_held_seen = ITEM_NONE;
        k->param_row = -1; k->char_row = -1;
        k->eased_fwd[0] = fx_; k->eased_fwd[1] = 0; k->eased_fwd[2] = fz_;
        k->ground_normal[1] = FX_ONE;
        ds_state_init(k);
        f6_ai_recovery_init(&k->recovery);
    }
    /* fase 6: listed = 2 primeiros bots (rivais do grid);
     * table indices com regra de pontos do GP */
    {
        int is_cpu[8], is_listed[8], idx[8];
        for (int i = 0; i < 8; i++) {
            is_cpu[i] = i != 0;
            is_listed[i] = (i == 1 || i == 2);
            race->karts[i].is_listed = is_listed[i];
        }
        f6_ai_assign_table_indices(is_cpu, is_listed, race->gp_points,
                                   0, race->ai_difficulty,
                                   &race->ai_rng, idx);
        for (int i = 0; i < 8; i++) race->karts[i].table_index = idx[i];
    }
    /* phase 17: state of the MapObj (path/IA/colisao) */
    mapobj_init(race);
}

int race_gp_score(const Race *race, int engine)
{
    F6GpRaceScoreInput in;
    if (!race || !race->data) return 0;
    if (engine < 0 || engine > 2) engine = 2;
    in.rank_time_frames = race->data->rank_time_frames[engine];
    if (in.rank_time_frames <= 0) return 0; /* asset old */
    /* front 19: DNF not can pontuar as time zero */
    in.elapsed_frames = race->karts[0].dnf
        ? (int)race->karts[0].dnf_est_frame
        : (int)race->player_finish_frame;
    in.first_place_frames = race->score_first_frames;
    in.start_boost = race->score_start_boost;
    in.mini_turbos = race->score_mini_turbos;
    in.item_hits_dealt = race->score_item_hits;
    in.surface_count = race->score_surface;
    in.course_contacts = race->score_contacts;
    in.mapobj_hits = race->score_mapobj;
    in.respawns = race->score_respawns;
    return f6_gp_race_score(&in);
}

void race_input_from_ghost_keys(int keys, RaceInput2 *in)
{
    memset(in, 0, sizeof(*in));
    if (keys < 0) return;
    in->accel = (keys & 1) != 0;
    in->brake = (keys & 2) != 0;
    in->drift = (keys & 4) != 0;
    in->item_use = (keys & 8) != 0;
    /* horizontal DS: 0x10/0x20; vertical 0x40/0x80 (air tilt) */
    if (keys & 0x10) in->steer = -FX_ONE;
    if (keys & 0x20) in->steer = FX_ONE;
#if defined(GHOST_TILT_SWAP) && GHOST_TILT_SWAP
    if (keys & 0x40) in->tilt = -1;
    if (keys & 0x80) in->tilt = 1;
#else
    if (keys & 0x40) in->tilt = 1;
    if (keys & 0x80) in->tilt = -1;
#endif
}

void race_place_kart_at_spawn(Race *race, int kart_idx)
{
    if (!race || !race->data || kart_idx < 0 || kart_idx >= RACE_KARTS)
        return;
    const RaceData *data = race->data;
    RaceKart *k = &race->karts[kart_idx];
#if DS15_SPAWN_YAWRAW
    fx32 yaw = (data->ktps_x && data->ktps_x_count > 0)
        ? (fx32)(((s64)(data->ktps_x[0].rot[1] + FX(180.0f)) *
                  25736) / 1474560)
        : (fx32)(((s64)(data->spawn_yaw_deg + FX(180.0f)) *
                  25736) / 1474560);
#else
    fx32 yaw = (fx32)(((s64)(data->spawn_yaw_deg + FX(180.0f)) * 25736) / 1474560);
#endif
#if DS15_SPAWN_POSRAW
    if (data->ktps_x && data->ktps_x_count > 0) {
#if DS15_SPAWN_POSRAW_ROUND
        k->pos[0] = (data->ktps_x[0].pos[0] + 8) >> 4;
        k->pos[2] = (data->ktps_x[0].pos[2] + 8) >> 4;
#else
        k->pos[0] = data->ktps_x[0].pos[0] >> 4;
        k->pos[2] = data->ktps_x[0].pos[2] >> 4;
#endif
    } else {
        k->pos[0] = data->spawn[0]; k->pos[2] = data->spawn[2];
    }
#else
    k->pos[0] = data->spawn[0]; k->pos[2] = data->spawn[2];
#endif
    if (DS12_SPAWN) {
        /* TT: offset lateral 0x800 mundo = 128 fx modelo ao
         * longo de -row0 (GetCourseMapKartStartPlacement
         * MODE_TIME_ATTACK; sinal medido: -right) */
        k->pos[0] -= fx_mul(fx_cos(yaw), 128);
        k->pos[2] -= fx_mul(-fx_sin(yaw), 128);
    }
    fx32 gy; int surf;
    k->pos[1] = race_ground(data, k->pos[0], k->pos[2],
                            data->spawn[1] + FX(4.0f), &gy, &surf)
                ? gy : data->spawn[1];
    k->yaw = yaw; k->move_yaw = yaw; k->swing_base_yaw = yaw;
    k->eased_fwd[0] = -fx_sin(yaw); k->eased_fwd[1] = 0;
    k->eased_fwd[2] = -fx_cos(yaw);
    k->ground_normal[0] = 0; k->ground_normal[1] = FX_ONE;
    k->ground_normal[2] = 0;
    k->turn_angle = 0; k->turn_ratio = 0; k->vel_len = 0;
    k->turn_rate_state = 0;
    k->drifting = 0; k->hopping = 0;
    k->vel[0] = k->vel[1] = k->vel[2] = 0; k->speed = 0;
    k->ground_y = k->pos[1]; k->airborne = 0; k->air_frames = 0;
    k->lap = 0; k->checkpoint = 0; k->finished = 0;
    k->cp_total = 0;
    k->cp_number = -1; k->cp_inorder = -1;
    k->grid_offset = 0; k->side_offset = 0;
    k->hit_vel[0] = k->hit_vel[1] = k->hit_vel[2] = 0;
    k->hit_vel_prev[0] = k->hit_vel_prev[1] = k->hit_vel_prev[2] = 0;
    k->hit_vel_prev2[0] = k->hit_vel_prev2[1] = k->hit_vel_prev2[2] = 0;
    k->hit_factor = FX_ONE; k->was_contact = 0;
    k->ds_init = 0;
    ds_state_init(k);
    if (DS14_SPAWNRAW && DS13_SUBPIXEL && data->ktps_x &&
        data->ktps_x_count > 0) {
        /* Fase 14: spawn pos_x do KTPS cru fx12 mundo + offset
         * TT inteiro; y segue o chao (snap no 1o frame). */
        k->pos_x[0] = data->ktps_x[0].pos[0] -
                      (DS12_SPAWN ? mul12(fx_cos(yaw), 0x800) : 0);
        k->pos_x[2] = data->ktps_x[0].pos[2] -
                      (DS12_SPAWN ? mul12(-fx_sin(yaw), 0x800) : 0);
        k->pos_x[1] = (k->pos[1] * (1 << 4));
        k->pos[0] = k->pos_x[0] >> 4;
        k->pos[2] = k->pos_x[2] >> 4;
        for (int a = 0; a < 3; a++) {
            k->prev_pos_x[a] = k->pos_x[a];
            k->vel_x[a] = 0;
        }
        k->pos_x_sync = 1;
    } else if (DS13_SUBPIXEL && DS13_SPAWNX && DS12_SPAWN) {
        /* fase 13: spawn_x com o offset 0x800 mundo inteiro
         * (pos[] truncava a fracao do offset lateral) */
        k->pos_x[0] = ((data->spawn[0] * (1 << 4))) -
                      mul12(fx_cos(yaw), 0x800);
        k->pos_x[2] = ((data->spawn[2] * (1 << 4))) -
                      mul12(-fx_sin(yaw), 0x800);
        k->pos_x[1] = (k->pos[1] * (1 << 4));
        k->pos[0] = k->pos_x[0] >> 4;
        k->pos[2] = k->pos_x[2] >> 4;
        for (int a = 0; a < 3; a++) {
            k->prev_pos_x[a] = k->pos_x[a];
            k->vel_x[a] = 0;
        }
        k->pos_x_sync = 1;
    }
}

void race_set_kart_identity(Race *race, int kart_idx, int kart_row,
                            int char_row)
{
    if (!race || kart_idx < 0 || kart_idx >= RACE_KARTS) return;
    if (kart_row >= 0) race->karts[kart_idx].param_row = kart_row;
    if (char_row >= 0) race->karts[kart_idx].char_row = char_row;
}

void race_set_time_trial_mushrooms(Race *race, int kart_idx, int n)
{
    if (!race || kart_idx < 0 || kart_idx >= RACE_KARTS) return;
    race->karts[kart_idx].mushrooms = n > 0 ? n : 0;
}

int race_staff_ghost_attach(Race *race, const u8 *buf, u32 size,
                            int kart_idx)
{
    F6StaffGhostInfo info;
    if (!race || !race->data || kart_idx < 0 || kart_idx >= RACE_KARTS ||
        f6_staff_ghost_parse(buf, size, &info) != 0)
        return -1;
    race->staff_ghost = buf;
    race->staff_ghost_size = size;
    race->staff_ghost_kart = kart_idx;
    race->staff_ghost_ready = 1;
    race->staff_ghost_prev_keys = -1;
    /* identidade do header = linhas dos .bin (CopyKartPhysicalParams
     * com mKartIndex/mCharacterIndex da entrada do ghost) */
    race_set_kart_identity(race, kart_idx, info.kart, info.character);
    race_set_time_trial_mushrooms(race, kart_idx, 3);
    /* TT: jogador e ghost largam no mesmo ponto KTPS
     * (GetCourseMapKartStartPlacement MODE_TIME_ATTACK) */
    race_place_kart_at_spawn(race, kart_idx);
    return 0;
}

/* Rev de largada original (AdvanceKartRaceStartBoost): nivel fx12
 * sobe enquanto A segurado, cai x0xf5c sem A. Decisao no frame
 * 175 da sequencia (5 antes do GO): >0xf34 heading swing de 120
 * frames; >0xd9a boost de {8,15,30,50,100} frames por faixa. */
/* Frente 18: aritmetica movida p/ lakitu.h (lakitu_rev_step/
 * lakitu_rev_decide, mesmos limiares/faixas) p/ o teste de host
 * cobrir a janela do rocket start; comportamento identico. */
static void rev_step(RaceKart *k, int accel)
{
    k->rev_level = lakitu_rev_step(k->rev_level, accel);
}
static void rev_decide(Race *race, RaceKart *k, int accel, int is_player)
{
    int tier = 0, boost_frames = 0;
    int r = lakitu_rev_decide(k->rev_level, accel, &tier,
                              &boost_frames);
    if (r == LAKITU_START_SWING) {
        k->swing_timer = LAKITU_SWING_FRAMES;
        k->swing_base_yaw = k->yaw;
        k->start_boost_level = 0;
    } else if (r == LAKITU_START_BOOST) {
        k->start_boost_level = tier;
        boost_start_k(race, k, boost_frames,
                      DS15_STARTBOOST_NOITEM ? 0 : 1);
        if (is_player) race->score_start_boost = 1;
    }
}

/* Progresso continuo (fase 5): total de checkpoints cruzados menos
 * a fracao que falta ate o proximo, pela razao de distancias aos
 * centros anterior/proximo. Antes era total - dist/400: ao cruzar
 * um checkpoint o score saltava ~+0,9 de uma vez e a ordem entre
 * karts perto do mesmo checkpoint invertia sem ninguem passar
 * ninguem. Terminado fica na frente, na ordem de chegada. */
/* Fase 19F progresso/rank: rank lexicografico (finished,
 * lap, cp_total, -dist ao proximo CPOI) em rank_compare;
 * race_kart_progress (HUD/minimapa/rubber-band) = cp_total-1 +
 * fracao na faixa prev->next (ComputeProgressBetweenCheckpoints:
 * projecao na direcao, so dentro da faixa entre as linhas;
 * fora da faixa fracao=0). Antes: lap*cpoi_count+checkpoint
 * (despencava no ramo fwd_link==0, checkpoint voltava a 0 sem
 * lap++) e fracao por distancia aos centros (na curva U o kart
 * na outra perna, perto do centro do proximo CPOI, ganhava
 * fracao ~1 e pulava posicoes sem passar ninguem). */
static float cp_dist_next(const Race *race, const RaceKart *k)
{
    const RaceData *rd = race->data;
    if (!rd || rd->cpoi_count <= 0) return 1e30f;
    const RaceCheckpoint *c = &rd->cpoi[k->checkpoint];
    float ax = FXF(c->x1), az = FXF(c->z1);
    float bx = FXF(c->x2), bz = FXF(c->z2);
    float ex = bx - ax, ez = bz - az;
    float el2 = ex * ex + ez * ez;
    float t = el2 > 0.0001f
        ? ((FXF(k->pos[0]) - ax) * ex + (FXF(k->pos[2]) - az) * ez) / el2
        : 0.0f;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    float dx = FXF(k->pos[0]) - (ax + ex * t);
    float dz = FXF(k->pos[2]) - (az + ez * t);
    return sqrtf(dx * dx + dz * dz);
}
float race_kart_progress(const Race *race, const RaceKart *k)
{
    if (k->finished) return 1000000.0f - (float)k->finish_frame;
    if (!race->data || race->data->cpoi_count <= 0)
        return (float)-k->position;
    const RaceData *rd = race->data;
    const RaceCheckpoint *next = &rd->cpoi[k->checkpoint];
    int prev_i = (k->checkpoint + rd->cpoi_count - 1) % rd->cpoi_count;
    /* fase 19E: antes do cp0 o anterior e' o ultimo da rota
     * principal (fwd_link==0), nao o fim do ramo alternativo */
    if (k->checkpoint == 0 && rd->cpoi_x)
        for (int i = 1; i < rd->cpoi_count; i++)
            if (rd->cpoi_x[i].fwd_link == 0) { prev_i = i; break; }
    const RaceCheckpoint *prev = &rd->cpoi[prev_i];
    float kx = FXF(k->pos[0]), kz = FXF(k->pos[2]);
    float frac = 0.0f;
    if (cp_between_lines(kx, kz, prev, next)) {
        float pcx = FXF(prev->x1 + prev->x2) * 0.5f;
        float pcz = FXF(prev->z1 + prev->z2) * 0.5f;
        float ncx = FXF(next->x1 + next->x2) * 0.5f;
        float ncz = FXF(next->z1 + next->z2) * 0.5f;
        float dx = ncx - pcx, dz = ncz - pcz;
        float len2 = dx * dx + dz * dz;
        if (len2 > 0.001f) {
            frac = ((kx - pcx) * dx + (kz - pcz) * dz) / len2;
            if (frac < 0.0f) frac = 0.0f;
            if (frac > 1.0f) frac = 1.0f;
        }
    }
    return (float)k->cp_total - 1.0f + frac;
}
/* >0 if a this a front of b. */
static int rank_compare(Race *race, const RaceKart *a,
                        const RaceKart *b)
{
    if (a->finished != b->finished) return a->finished ? 1 : -1;
    if (a->finished && b->finished) {
        if (a->finish_frame != b->finish_frame)
            return a->finish_frame < b->finish_frame ? 1 : -1;
        return 0;
    }
    if (race->data && race->data->cpoi_count > 0) {
        if (a->lap != b->lap) return a->lap > b->lap ? 1 : -1;
        if (a->cp_total != b->cp_total)
            return a->cp_total > b->cp_total ? 1 : -1;
        float da = cp_dist_next(race, a), db = cp_dist_next(race, b);
        if (da != db) return da < db ? 1 : -1;
        return 0;
    }
    float pa = race_kart_progress(race, a);
    float pb = race_kart_progress(race, b);
    return pa > pb ? 1 : pa < pb ? -1 : 0;
}
static void update_positions(Race *race)
{
    if (race->race_over) return; /* front 19: standings
                                    frozen no end (DNF) */
    for (int i = 0; i < RACE_KARTS; i++) {
        int pos = 1;
        for (int j = 0; j < race->active_karts && j < RACE_KARTS; j++) {
            if (j == i) continue;
            int cmp = rank_compare(race, &race->karts[j],
                                   &race->karts[i]);
            if (cmp > 0 || (cmp == 0 && j < i)) pos++;
        }
        race->karts[i].position = pos;
    }
}

/* Olho da camera sem atravessar parede/chao (fase 5). Antes o olho
 * ficava fixo a 11 unid. atras do kart: encostado na barreira, a
 * camera entrava na parede/arquibancada e o near plane fatiava a
 * geometria na tela (video: parede gigante atravessando a pista).
 * Encurta a distancia (passos de 1/16) ate o segmento kart->olho
 * nao cruzar parede KCL, o olho ficar a >0,8 unid. das paredes e
 * >=1,0 acima do chao local. */
float race_camera_eye(const RaceData *rd, const float kart_pos[3],
                      float kart_yaw, float dist, float height,
                      float eye_out[3])
{
    float s = sinf(kart_yaw), c = cosf(kart_yaw);
    int cand_n;
    const int *cand = grid_candidates(rd, 1, FX(kart_pos[0]),
                                      FX(kart_pos[2]), &cand_n);
    for (int step = 16; step >= 4; step--) {
        float f = step / 16.0f;
        float eye[3] = { kart_pos[0] + s * dist * f,
                         kart_pos[1] + height * (0.55f + 0.45f * f),
                         kart_pos[2] + c * dist * f };
        int blocked = 0;
        /* floor sob o olho not can estar above dele */
        fx32 gy; int surf;
        if (race_ground(rd, FX(eye[0]), FX(eye[2]),
                        FX(eye[1] + 2.0f), &gy, &surf) &&
            FXF(gy) > eye[1] - 1.0f)
            blocked = 1;
        for (int ci = 0; ci < cand_n && !blocked; ci++) {
            const RaceTri *t = &rd->tris[cand ? cand[ci] : ci];
            if (t->surface != 2) continue;
            float minx = FXF(t->minx), maxx = FXF(t->maxx);
            float minz = FXF(t->minz), maxz = FXF(t->maxz);
            float lox = kart_pos[0] < eye[0] ? kart_pos[0] : eye[0];
            float hix = kart_pos[0] > eye[0] ? kart_pos[0] : eye[0];
            float loz = kart_pos[2] < eye[2] ? kart_pos[2] : eye[2];
            float hiz = kart_pos[2] > eye[2] ? kart_pos[2] : eye[2];
            if (maxx < lox - 0.8f || minx > hix + 0.8f ||
                maxz < loz - 0.8f || minz > hiz + 0.8f) continue;
            float ymax = FXF(t->v[1]), ymin = FXF(t->v[1]);
            for (int j = 1; j < 3; j++) {
                if (FXF(t->v[j * 3 + 1]) > ymax) ymax = FXF(t->v[j * 3 + 1]);
                if (FXF(t->v[j * 3 + 1]) < ymin) ymin = FXF(t->v[j * 3 + 1]);
            }
            if (ymax < kart_pos[1] + 0.3f) continue; /* mureta baixa */
            if (ymin > eye[1] + 0.8f) continue; /* wall above do olho
                (ponte/andar superior not encurta a camera) */
            for (int e = 0; e < 3 && !blocked; e++) {
                int a = e, b = (e + 1) % 3;
                float ax = FXF(t->v[a * 3]), az = FXF(t->v[a * 3 + 2]);
                float bx = FXF(t->v[b * 3]), bz = FXF(t->v[b * 3 + 2]);
                /* olho near other do segment of the wall */
                float ex = bx - ax, ez = bz - az;
                float el2 = ex * ex + ez * ez;
                float tt = el2 > 0.0001f
                    ? ((eye[0] - ax) * ex + (eye[2] - az) * ez) / el2
                    : 0.0f;
                if (tt < 0.0f) tt = 0.0f;
                if (tt > 1.0f) tt = 1.0f;
                float ddx = eye[0] - (ax + ex * tt);
                float ddz = eye[2] - (az + ez * tt);
                if (ddx * ddx + ddz * ddz < 0.8f * 0.8f) {
                    blocked = 1;
                    break;
                }
                /* segment kart->olho cruza o segment of the wall */
                float d1x = eye[0] - kart_pos[0];
                float d1z = eye[2] - kart_pos[2];
                float den = d1x * ez - d1z * ex;
                if (den == 0.0f) continue;
                float u1 = ((ax - kart_pos[0]) * ez -
                            (az - kart_pos[2]) * ex) / den;
                float u2 = ((ax - kart_pos[0]) * d1z -
                            (az - kart_pos[2]) * d1x) / den;
                if (u1 > 0.05f && u1 < 1.0f && u2 >= 0.0f && u2 <= 1.0f)
                    blocked = 1;
            }
        }
        if (!blocked || step == 4) {
            eye_out[0] = eye[0]; eye_out[1] = eye[1]; eye_out[2] = eye[2];
            return dist * f;
        }
    }
    eye_out[0] = kart_pos[0]; eye_out[1] = kart_pos[1] + height;
    eye_out[2] = kart_pos[2];
    return 0.0f;
}

/* ---- Phase 19F: camera chase anti-chicote (see race.h) ---- */
static float cam_wrap_pi(float a)
{
    while (a > 3.14159265f) a -= 6.2831853f;
    while (a < -3.14159265f) a += 6.2831853f;
    return a;
}
static float cam_alpha(float k, float dt_frames)
{
    /* lerp independente of dt: compoe o step of 1/60 */
    if (dt_frames <= 0.0f) return 0.0f;
    return 1.0f - powf(1.0f - k, dt_frames);
}
void race_camera_init(RaceCamera *cam, const float kart_pos[3],
                      float kart_yaw, float dist, float height)
{
    memset(cam, 0, sizeof(*cam));
    cam->yaw_visual = cam->yaw_camera = kart_yaw;
    cam->dist_scale = 1.0f;
    cam->eye[0] = kart_pos[0] + sinf(kart_yaw) * dist;
    cam->eye[1] = kart_pos[1] + height;
    cam->eye[2] = kart_pos[2] + cosf(kart_yaw) * dist;
    cam->look[0] = kart_pos[0];
    cam->look[1] = kart_pos[1] + 2.0f;
    cam->look[2] = kart_pos[2];
    for (int j = 0; j < 3; j++) cam->prev_kart[j] = kart_pos[j];
    cam->initialized = 1;
}
void race_camera_step(RaceCamera *cam, const RaceData *rd,
                      const float kart_pos[3], float yaw_visual,
                      float move_yaw, float speed, int drifting,
                      int drift_dir, float dist, float height,
                      float dt_frames)
{
    if (!cam->initialized) {
        race_camera_init(cam, kart_pos, yaw_visual, dist, height);
        return;
    }
    if (dt_frames <= 0.0f) dt_frames = 1.0f;
    if (dt_frames > 4.0f) dt_frames = 4.0f;
    cam->yaw_visual = yaw_visual;
    /* alvo: direcao do movimento (nao o heading com turn_angle);
     * parado/re: heading, sem flip de 180 ao dar re */
    float target = speed > 0.05f ? move_yaw : yaw_visual;
    /* offset of drift 5..12 degrees (target 8), suavizado */
    float want_off = drifting ? drift_dir * 8.0f : 0.0f;
    cam->drift_offset_deg += (want_off - cam->drift_offset_deg) *
        cam_alpha(0xcd / 4096.0f * 4.0f, dt_frames);
    target += cam->drift_offset_deg * 0.0174533f;
    float diff = cam_wrap_pi(target - cam->yaw_camera);
    /* deadzone do snaking: oscilacao pequena nao move a camera;
     * fora dela, persegue com o easing original 0x11f/4096
     * composto por dt, com teto de taxa p/ nao chicote */
    const float dead = 3.0f * 0.0174533f;
    if (diff > dead || diff < -dead) {
        float excess = diff > 0 ? diff - dead : diff + dead;
        float step = excess * cam_alpha(0x11f / 4096.0f * 2.0f,
                                        dt_frames);
        float max_step = 0.045f * dt_frames; /* ~2,6 graus/frame */
        if (step > max_step) step = max_step;
        if (step < -max_step) step = -max_step;
        cam->yaw_camera = cam_wrap_pi(cam->yaw_camera + step);
    }
    /* re suave: distance encolhe, yaw not turns */
    float want_scale = speed < -0.02f ? 0.72f : 1.0f;
    cam->dist_scale += (want_scale - cam->dist_scale) *
        cam_alpha(0.08f, dt_frames);
    float goal[3];
    if (rd && rd->valid)
        race_camera_eye(rd, kart_pos, cam->yaw_camera,
                        dist * cam->dist_scale, height, goal);
    else {
        goal[0] = kart_pos[0] + sinf(cam->yaw_camera) *
                  dist * cam->dist_scale;
        goal[1] = kart_pos[1] + height;
        goal[2] = kart_pos[2] + cosf(cam->yaw_camera) *
                  dist * cam->dist_scale;
    }
    float mvx = kart_pos[0] - cam->prev_kart[0];
    float mvz = kart_pos[2] - cam->prev_kart[2];
    if (mvx * mvx + mvz * mvz > 100.0f) { /* teleporte/respawn */
        for (int j = 0; j < 3; j++) cam->eye[j] = goal[j];
        cam->yaw_camera = yaw_visual;
    } else {
        float axz = cam_alpha(0x11f / 4096.0f, dt_frames);
        cam->eye[0] += mvx + (goal[0] - cam->eye[0]) * axz;
        cam->eye[2] += mvz + (goal[2] - cam->eye[2]) * axz;
        cam->eye[1] += (goal[1] - cam->eye[1]) *
            cam_alpha(0x11f / 512.0f, dt_frames);
    }
    for (int j = 0; j < 3; j++) cam->prev_kart[j] = kart_pos[j];
    /* look-ahead: a frente do kart na direcao da camera,
     * proporcional a velocidade (teto 6 unid.) */
    float ahead = speed * 10.0f;
    if (ahead < 0.0f) ahead = 0.0f;
    if (ahead > 6.0f) ahead = 6.0f;
    float lx = kart_pos[0] - sinf(cam->yaw_camera) * ahead;
    float lz = kart_pos[2] - cosf(cam->yaw_camera) * ahead;
    float al = cam_alpha(0.8f, dt_frames);
    cam->look[0] += (lx - cam->look[0]) * al;
    cam->look[2] += (lz - cam->look[2]) * al;
    cam->look[1] += (kart_pos[1] + 2.0f - cam->look[1]) * al;
}

/* Fase 19 frente B: item x MapObj pelas tabelas ORIGINAIS da
 * decompilacao (mkds-main src/Main/MapObjects/
 * group_follower_init.c: gItemObjectFirstResponsesByKind +
 * gItemObjectResponsesByKind, indexadas [kind/100][item DS]
 * [kind%100]; mecanismo em map_object_response_and_quaternion_
 * math.c CollideItemObjectWithMapObject + item_object.c
 * ApplyMapObjectHitToItemObject). Item DS: verde=0, vermelho=1,
 * banana=2, espinhoso=5, fake=7, bob-omb=9 (os unicos objetos
 * do port; cogumelo/estrela/raio/boo/blooper/dourado/killer nao
 * sao ItemObject aqui). first = efeito no MapObj (callback do
 * kind: 1 = smash/quebra, 2 = wobble do bound/cover); resp =
 * efeito no item (0 atravessa, 1 bounce, 2 fade-out/morre).
 * Exemplos fiéis: woodbox 103 quebra c/ verde/vermelho/
 * espinhoso/bob-omb (first=1, resp=2: o casco morre junto;
 * CollideItemObjectWithWoodbox1 aceita first 1..2) e NAO quebra
 * c/ banana/fake (first=0, resp=1 ricocheteia); kuribo 401
 * achata c/ casco (first=1); espinhoso atravessa tudo
 * (resp=0 em toda a tabela) smashando o que tem first=1;
 * bob-omb detona onde resp=2 e ricocheteia onde resp=1.
 * Geometria continua a esfera XZ aproximada da fase 18 (extent
 * +0,4, janela Y), nao a CollisionData exata do DS; kinds
 * 101/201/202-209 (caixa/plataforma, extent gigante p/ esfera)
 * seguem fora. Som do hit (mCollideItemObjectSoundId por kind,
 * ex. woodbox 0x169) e item solto pela woodbox/kuribo: sem
 * plumbing de som/spawn de MapObj no port -- limite mantido. */
static const u8 mo_item_first[6][6][48] = {
    /* green */ {{3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,0,1,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,1,0,0,0,0,0,0,0,1,0,1,0,0,0,0,0,0,0,0,0,0,0,2,2,0,0,0,1,0,1,0,0,0,0,0,2,2,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}},
    /* red */ {{3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,0,1,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,1,0,0,0,0,0,0,0,1,0,1,0,0,0,0,0,0,0,0,0,0,0,2,0,0,0,0,1,0,1,0,0,0,0,0,0,0,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}},
    /* banana */ {{3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,2,0,0,0,0,0,0,0,0,0,0,0,2,2,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}},
    /* spiny */ {{3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,0,1,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,1,1,1,1,1,1,0,0,1,1,1,1,1,0,0,0,0,1,0,0,1,0,2,0,0,0,0,1,0,1,0,0,1,1,0,0,0,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}},
    /* fake */ {{3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,2,0,0,0,0,0,0,0,0,0,0,0,2,2,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}},
    /* bomb */ {{3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,0,1,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,1,1,1,1,1,1,0,0,1,1,1,1,1,0,0,0,0,1,0,0,1,0,2,2,0,0,0,1,0,1,0,0,1,1,0,2,2,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}},
};
static const u8 mo_item_resp[6][6][48] = {
    /* green */ {{3,0,0,0,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0,0},
     {3,0,1,2,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,1,1,1,0,1,1,1,1,1,0},
     {3,0,1,1,1,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0,0,0,0,0,1,1,1,0,1,0,1,0,0,0,0,1,1,0,0,0,0,0,1,0,0,0,0,0},
     {3,2,1,1,2,1,2,1,0,2,1,2,1,1,1,0,0,0,1,1,2,2,1,2,1,1,0,0,2,0,2,0,1,1,1,0,1,1,0,0},
     {3,1,1,1,1,1,1,1,1,1,1,0,0,0,0,0}},
    /* red */ {{3,0,0,0,0,0,0,0,0,0,0,2,0,0,0,0,0,0,0,0},
     {3,0,2,2,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,2,2,2,0,2,2,2,2,2,0},
     {3,0,2,2,2,0,0,0,0,0,0,0,2,0,0,0,0,0,0,0,0,0,0,0,2,2,2,0,2,0,2,0,0,0,0,2,2,0,0,0,0,0,2,0,0,0,0,0},
     {3,2,2,2,2,2,2,2,0,2,2,2,2,2,2,0,0,0,2,2,2,2,2,2,2,2,0,0,2,0,2,0,2,2,2,0,2,2,0,0},
     {3,2,2,2,2,2,2,2,2,2,2,0,0,0,0,0}},
    /* banana */ {{3,0,0,0,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0,0},
     {3,0,1,1,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,1,1,1,0,1,1,1,1,1,0},
     {3,0,1,1,1,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0,0,0,0,0,1,1,1,0,1,0,1,0,0,0,0,1,1,0,0,0,0,0,1,0,0,0,0,0},
     {3,1,1,1,1,1,1,1,0,1,1,1,1,1,1,0,0,0,1,1,2,1,1,1,1,1,0,0,1,0,1,0,1,1,1,0,1,1,0,0},
     {3,1,1,1,1,1,1,1,1,1,1,0,0,0,0,0}},
    /* spiny */ {{3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}},
    /* fake */ {{3,0,0,0,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0,0},
     {3,1,1,1,1,0,0,0,0,0,0,0,0,0,0,0},
     {3,1,1,1,1,0,1,1,1,1,1,0},
     {3,0,1,1,1,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0,0,0,0,0,1,1,1,0,1,0,1,0,0,0,0,1,1,0,0,0,0,0,1,0,0,0,0,0},
     {3,1,1,1,1,1,1,1,0,1,1,1,1,1,1,0,0,0,1,1,2,1,1,1,1,1,0,0,1,0,1,0,1,1,1,0,1,1,0,0},
     {3,1,1,1,1,1,1,1,1,1,1,0,0,0,0,0}},
    /* bomb */ {{3,0,0,0,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0,0},
     {3,0,1,2,0,0,0,0,0,0,0,0,0,0,0,0},
     {3,0,1,1,1,0,1,1,1,1,1,0},
     {3,0,1,1,1,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0,0,0,0,0,1,1,1,0,1,0,1,0,0,0,0,1,1,0,0,0,0,0,1,0,0,0,0,0},
     {3,2,2,2,2,2,2,1,0,2,2,2,2,2,1,0,0,0,2,1,2,2,1,2,1,1,0,0,2,0,2,0,2,2,2,0,1,1,0,0},
     {3,2,2,2,1,2,2,2,2,2,2,0,0,0,0,0}},
};
static int mo_item_table_idx(ItemObjectKind kind)
{
    switch (kind) {
    case OBJ_GREEN_SHELL: return 0;
    case OBJ_RED_SHELL: return 1;
    case OBJ_BANANA: return 2;
    case OBJ_SPINY_SHELL: return 3;
    case OBJ_FAKE_BOX: return 4;
    case OBJ_BOBOMB: return 5;
    default: return -1;
    }
}
/* Efeito first-response no MapObj (mesmas transicoes de estado
 * do mo_first_response de kart estrela/killer, que no original
 * sao os mesmos callbacks; direcao = velocidade do item). */
static void mo_item_smash(Race *race, RaceMapObj *mo,
                          const ItemObject *o, int first)
{
    const RaceData *rd = race->data;
    s32 len = (s32)isqrt64((s64)o->vel[0] * o->vel[0] +
                           (s64)o->vel[2] * o->vel[2]);
    s32 fx = len > 0 ? (s32)(((s64)o->vel[0] * (1 << 12)) / len) : FX_ONE;
    s32 fz = len > 0 ? (s32)(((s64)o->vel[2] * (1 << 12)) / len) : 0;
    if (first == 2) { /* bound/cream/berry wobble, cover hit */
        if (mo->kind == 423) {
            /* CollideItemObjectWithCoverPooHole: so no estado
             * alto (5 = segurado no topo) -> baixa (HIT_TALL) */
            if (mo->state == 5) mo->state = 6;
        } else if (mo->timer == 0) {
            mo->timer = 40; /* wobble (mo_update_bound) */
        }
        return;
    }
    if (first != 1) return;
    switch (mo->kind) {
    case 103: /* woodbox quebra (without limiar of speed) */
        if (mo->state == 0) {
            mo->state = 1;
            mo->timer = 0;
            mo->disabled = 1;
            mo->visible = 0;
        }
        break;
    case 401: /* kuribo achata */
        if (mo->state == 0) {
            mo->state = 1;
            mo->disabled = 1;
        }
        break;
    case 402: case 433: /* rock reseta */
        mo_rock_reset(rd, mo);
        break;
    case 403: /* dossun desliza turning */
        if (mo->state != 7) {
            s32 dx = ((o->pos[0] * (1 << 4))) - mo->pos[0];
            s32 dz = ((o->pos[2] * (1 << 4))) - mo->pos[2];
            s32 dot = mo_mul12(fx, dx) + mo_mul12(fz, dz);
            if (dot > 0) mo->forward = !mo->forward;
            mo->aux[4] = mo->forward ? 1 : -1;
            mo->speed = mo->scale[1] >= 1.0f ? 0xa800 : 0x8000;
            mo->prog_step = 0;
            mo->aux[5] = 0x1b58;
            mo->state = 7;
            mo->timer = 0;
        }
        break;
    case 405: case 410: case 412: /* veiculo skips */
        if (mo->state == 0) {
            mo->state = 1;
            mo->timer = 0x14;
            mo->aux[1] += 0x7000;
        }
        break;
    case 406: case 421: /* wanwan recua */
        if (mo->state != 2) {
            mo->state = 2;
            mo->aux[5] = 0xd000;
            mo->aux[6] = 0x4000;
        }
        break;
    case 409: /* choropu voa */
        if (mo->state != 6) {
            mo->aux_vel[0] = mo_mul12(fx, 0x2000);
            mo->aux_vel[2] = mo_mul12(fz, 0x2000);
            mo->aux[2] = 0x4000;
            mo->state = 6;
            mo->timer = 90;
            mo->disabled = 1;
        }
        break;
    case 411: /* pukupuku voa (pushed) */
        if (mo->state == 0) {
            mo->aux_vel[0] = mo_mul12(fx, 0x2000);
            mo->aux_vel[2] = mo_mul12(fz, 0x2000);
            mo->aux[1] = 0x4000;
            mo->state = 1;
            mo->disabled = 1;
        }
        break;
    case 413: /* sman achata */
        if (mo->state == 0) {
            mo->state = 1;
            mo->aux_f[2] = 0x4000 / 65536.0f;
            mo->disabled = 1;
        }
        break;
    case 428: /* crab voa */
        if (mo->state != 2) {
            mo->aux_vel[0] = mo_mul12(fx, 0x1800);
            mo->aux_vel[2] = mo_mul12(fz, 0x1800);
            mo->aux[1] = 0x4000;
            mo->state = 2;
            mo->timer = 90;
            mo->disabled = 1;
        }
        break;
    case 434: /* sanbo espalha */
        mo_sanbo_launch(race, mo);
        break;
    default: /* 404/418/430: without OBJI own no port (pool) */
        break;
    }
}
/* Correcao2: snap ao chao dos objetos de item. Antes o Y
 * nascia = Y do kart e nunca era corrigido: casco voava em Y
 * constante (em subida entrava na pista e sumia no z-buffer,
 * em descida flutuava fora da janela de colisao), banana/fake
 * pousavam na altura do lancamento e os soltos atras ficavam
 * no Y do kart. Agora, apos items_step: casco/bomba/parado
 * pos[1]=chao; arco atualiza ground_y todo frame (pouso no
 * terreno real) e pousa se ja passou dele. Sem chao (fora da
 * pista/void) mantem o Y. ymax=pos[1]: o race_ground ja aceita
 * chao ate +2 acima do ymax (teto interno), o bastante p/
 * rampa sem teleportar p/ ponte de cima. Custo: <=32 queries
 * na grade KCL por tick. */
static void item_ground_snap(Race *race)
{
    const RaceData *rd = race->data;
    if (!rd || rd->tri_count <= 0) return;
    for (int oi = 0; oi < ITEM_MAX_OBJECTS; oi++) {
        ItemObject *o = &race->items.objects[oi];
        if (o->kind == OBJ_NONE || o->kind == OBJ_BLOOPER ||
            o->kind == OBJ_BOO)
            continue;
        fx32 gy; int surf;
        if (!race_ground(rd, o->pos[0], o->pos[2], o->pos[1],
                         &gy, &surf))
            continue;
        o->ground_y = gy;
        if (o->falling) {
            if (o->vel[1] < 0 && o->pos[1] <= gy) {
                o->pos[1] = gy;
                o->vel[0] = o->vel[1] = o->vel[2] = 0;
                o->falling = 0;
            }
        } else {
            o->pos[1] = gy;
        }
    }
}
/* Fase 19 frente E: casco x parede KCL. Antes o objeto de item
 * nao colidia com a pista (so com MapObj, fase 18): casco verde
 * atravessava parede e o vermelho cortava a curva pela parede.
 * Original (item_object_throw.c/item_link_following.c): verde
 * ricocheteia na normal; vermelho/espinhoso com limite de hit
 * quebram no impacto de frente. Raio 0,35 modelo e' aproximacao
 * documentada (o mCourseRadius original e' por kind x escala;
 * o hit em kart usa 1,2 incluindo o kart). */
static void item_wall_collide(Race *race)
{
    const RaceData *rd = race->data;
    if (!rd || rd->tri_count <= 0) return;
    for (int oi = 0; oi < ITEM_MAX_OBJECTS; oi++) {
        ItemObject *o = &race->items.objects[oi];
        if (o->kind != OBJ_GREEN_SHELL &&
            o->kind != OBJ_RED_SHELL &&
            o->kind != OBJ_SPINY_SHELL)
            continue;
        if (o->vel[0] == 0 && o->vel[2] == 0) continue;
        float cx = FXF(o->pos[0]), cy = FXF(o->pos[1]) + 0.35f;
        float cz = FXF(o->pos[2]);
        int cand_n = rd->tri_count;
        const int *cand = NULL;
        if (rd->grid)
            cand = grid_candidates(rd, 1, o->pos[0], o->pos[2],
                                   &cand_n);
        for (int ci = 0; ci < cand_n; ci++) {
            const RaceTri *t = &rd->tris[cand ? cand[ci] : ci];
            if (t->surface != 2) continue; /* 2 = wall */
            float pen, push[3];
            /* passo do casco (0,75/f) > diametro: sem isto ele
             * tunela a parede entre frames (e a esfera atras da
             * parede empurra p/ o lado errado). Segmento
             * prev->pos cruzando o plano do tri, com o ponto de
             * cruzamento dentro do tri (dist < raio), tem
             * prioridade sobre a esfera. */
            {
                float pvx = cx - FXF(o->vel[0]);
                float pvz = cz - FXF(o->vel[2]);
                float nx0 = t->normal[0] / 4096.0f;
                float ny0 = t->normal[1] / 4096.0f;
                float nz0 = t->normal[2] / 4096.0f;
                float ax = FXF(t->v[0]), ay = FXF(t->v[1]);
                float az = FXF(t->v[2]);
                float dprev = (pvx - ax) * nx0 + (cy - ay) * ny0 +
                              (pvz - az) * nz0;
                float dnow = (cx - ax) * nx0 + (cy - ay) * ny0 +
                             (cz - az) * nz0;
                int crossed = 0;
                if (dprev > 0.0f && dnow < 0.0f) {
                    float tt = dprev / (dprev - dnow);
                    float hx = pvx + (cx - pvx) * tt;
                    float hz = pvz + (cz - pvz) * tt;
                    float q[3];
                    if (tri_closest_point(t, hx, cy, hz, q) <=
                        0.35f) {
                        push[0] = nx0 * 0.35f; push[1] = 0;
                        push[2] = nz0 * 0.35f;
                        o->pos[0] = FX(hx + nx0 * 0.36f);
                        o->pos[2] = FX(hz + nz0 * 0.36f);
                        cx = FXF(o->pos[0]); cz = FXF(o->pos[2]);
                        crossed = 1;
                    }
                }
                if (!crossed &&
                    !sphere_tri_push(t, cx, cy, cz, 0.35f, &pen,
                                     push))
                    continue;
            }
            float pl = sqrtf(push[0] * push[0] + push[2] * push[2]);
            if (pl < 0.0001f) continue;
            float nx = push[0] / pl, nz = push[2] / pl;
            float vx = FXF(o->vel[0]), vz = FXF(o->vel[2]);
            float into = vx * nx + vz * nz;
            if (into >= 0.0f) continue; /* saindo of the wall */
            if (o->kind == OBJ_GREEN_SHELL) {
                o->pos[0] += FX(push[0]); o->pos[2] += FX(push[2]);
                vx -= 2.0f * into * nx;
                vz -= 2.0f * into * nz;
                o->vel[0] = FX(vx); o->vel[2] = FX(vz);
                o->route_idx = -1;
            } else {
                o->kind = OBJ_NONE; /* quebra in the wall */
            }
            break;
        }
    }
}
static void item_mapobj_collide(Race *race)
{
    for (int oi = 0; oi < ITEM_MAX_OBJECTS; oi++) {
        ItemObject *o = &race->items.objects[oi];
        int ti = mo_item_table_idx(o->kind);
        if (ti < 0) continue;
        if (o->hit_cooldown > 0) { o->hit_cooldown--; continue; }
        float px = FXF(o->pos[0] + o->vel[0]);
        float py = FXF(o->pos[1] + o->vel[1]);
        float pz = FXF(o->pos[2] + o->vel[2]);
        float spd = sqrtf(FXF(o->vel[0]) * FXF(o->vel[0]) +
                          FXF(o->vel[2]) * FXF(o->vel[2]));
        if ((o->kind == OBJ_BANANA || o->kind == OBJ_FAKE_BOX) &&
            spd < 0.2f) continue; /* stopped no floor not colide */
        for (int i = 0; i < race->mapobj_count; i++) {
            RaceMapObj *mo = &race->mapobj[i];
            if (!mo->visible || mo->disabled || mo->shape == 0)
                continue;
            int kind = mo->kind;
            if (kind == 101 || kind == 201 || kind == 13 ||
                (kind >= 202 && kind <= 209)) continue;
            int hundreds = kind / 100, rem = kind % 100;
            if (hundreds > 5 || rem >= 48) continue;
            int first = mo_item_first[ti][hundreds][rem];
            int resp = mo_item_resp[ti][hundreds][rem];
            if (!first && !resp) continue; /* atravessa */
            float mx = mo->pos[0] / 65536.0f;
            float my = mo->pos[1] / 65536.0f;
            float mz = mo->pos[2] / 65536.0f;
            float rx = mo->extent[0] / 65536.0f;
            float rz = mo->extent[2] ? mo->extent[2] / 65536.0f : rx;
            float r = (rx > rz ? rx : rz) + 0.4f;
            if (r < 0.5f) continue;
            float dx = px - mx, dz = pz - mz;
            if (dx * dx + dz * dz > r * r) continue;
            float ry = mo->extent[1] ? mo->extent[1] / 65536.0f : 2.0f;
            if (py < my - ry - 1.0f || py > my + ry + 2.0f) continue;
            /* hit: first o effect no object, after no item */
            if (first) mo_item_smash(race, mo, o, first);
            if (resp == 1) { /* bounce */
                float d = sqrtf(dx * dx + dz * dz);
                float nx = d > 0.001f ? dx / d : 1.0f;
                float nz = d > 0.001f ? dz / d : 0.0f;
                float vx = FXF(o->vel[0]), vz = FXF(o->vel[2]);
                float dot = vx * nx + vz * nz;
                if (dot < 0.0f) {
                    vx -= 2.0f * dot * nx;
                    vz -= 2.0f * dot * nz;
                    o->vel[0] = FX(vx); o->vel[2] = FX(vz);
                }
                o->pos[0] = FX(mx + nx * (r + 0.1f));
                o->pos[2] = FX(mz + nz * (r + 0.1f));
                o->hit_cooldown = 8;
            } else if (resp == 2) { /* fade-out */
                if (o->kind == OBJ_BOBOMB) {
                    if (o->life > 1) o->life = 1; /* detona */
                    o->hit_cooldown = 8;
                } else {
                    o->kind = OBJ_NONE;
                }
            }
            break;
        }
    }
}

/* Colisao kart-kart (frente 2, 2026-12-22): todos os pares
 * bot-bot e bot-jogador, 1x/frame apos a fisica de todos (ordem da
 * decompilacao: CollideKartWithKarts roda na integracao de cada
 * kart; aqui em lote p/ nao depender da ordem i<j e p/ o ghost
 * solo ficar intacto). Nucleo em include/kart_collision.h
 * (separacao por peso inverso + push lateral ApplyKartPush em
 * hit_vel, que entra na velocidade pela fila prev/prevPrev como no
 * original). Fora: staff ghost (gravacao nao pode ser empurrada),
 * respawn/queda/drop/afundando/canhao (decomp: sinking/respawning
 * fora) e Boo (intangivel). Terminado PARTICIPA (etapa 1 excluia e
 * os outros atravessavam o kart terminado); estrela/bullet separam
 * sem impulso lateral (flip segue no items.c). */
static void kart_kart_collide(Race *race)
{
    KartCollBody bodies[RACE_KARTS];
    int n = race->active_karts;
    if (n > RACE_KARTS) n = RACE_KARTS;
    if (n < 2) return;
    memset(bodies, 0, sizeof(bodies));
    for (int i = 0; i < n; i++) {
        RaceKart *k = &race->karts[i];
        KartCollBody *b = &bodies[i];
        int prow = k->param_row >= 0 ? k->param_row : race->param_row;
        const KartParams *par =
            (race->data->params && prow >= 0 &&
             prow < race->data->param_count)
                ? &race->data->params[prow] : &default_params;
        b->x = FXF(k->pos[0]); b->y = FXF(k->pos[1]);
        b->z = FXF(k->pos[2]);
        b->prev_x = FXF(k->prev_pos[0]);
        b->prev_z = FXF(k->prev_pos[2]);
        b->vx = FXF(k->vel[0]); b->vz = FXF(k->vel[2]);
        b->fwd_x = FXF(k->eased_fwd[0]);
        b->fwd_z = FXF(k->eased_fwd[2]);
        if (b->fwd_x * b->fwd_x + b->fwd_z * b->fwd_z < 0.0001f) {
            b->fwd_x = -sinf(FXF(k->yaw));
            b->fwd_z = -cosf(FXF(k->yaw));
        }
        if (k->speed < 0) { b->fwd_x = -b->fwd_x; b->fwd_z = -b->fwd_z; }
        b->radius = par->radius > 0 ? FXF(par->radius) : 0.5f;
        /* peso = kart + personagem (ApplyKartPush); asset antigo sem
         * peso do personagem cai p/ 0,5 (meio da faixa 0,2..0,8) */
        s32 cw = (k->char_row >= 0 && k->char_row < race->data->char_count)
                     ? race->data->char_weight[k->char_row] : 0;
        b->weight = ((par->weight > 0 ? par->weight : 2048) +
                     (cw > 0 ? cw : 2048)) / 4096.0f;
        b->speed_ratio = k->speed_limit > 0
                             ? FXF(k->vel_len) / FXF(k->speed_limit)
                             : 0.0f;
        if (k->contact_touch &&
            (k->contact_nx || k->contact_nz)) {
            b->flags |= KC_F_WALL;
            b->wall_nx = FXF(k->contact_nx);
            b->wall_nz = FXF(k->contact_nz);
        }
        if (race->items.karts[i].star_timer > 0) b->flags |= KC_F_STAR;
        if (race->items.karts[i].bullet_timer > 0)
            b->flags |= KC_F_BULLET;
        if (race->items.karts[i].shrink_timer > 0)
            b->flags |= KC_F_SHRINK;
        if (race->items.karts[i].boost_timer > 0)
            b->flags |= KC_F_KINOKO;
        int ghost = i == race->staff_ghost_kart &&
                    race->staff_ghost_ready;
        if (!ghost && k->respawn_wait <= 0 && !k->respawn_fall &&
            !k->respawn_landing && k->sink_frames <= 0 && !k->cannon &&
            race->items.karts[i].boo_timer <= 0)
            b->flags |= KC_F_ACTIVE;
    }
    kart_collision_step(bodies, n);
    for (int i = 0; i < n; i++) {
        RaceKart *k = &race->karts[i];
        KartCollBody *b = &bodies[i];
        if (!(b->flags & KC_F_ACTIVE)) continue;
        fx32 sx = FX(b->shift_x), sz = FX(b->shift_z);
        if (sx || sz) {
            k->pos[0] += sx;
            k->pos[2] += sz;
            /* pos_x junto: so pos[] fazia ds13_sync_in reancorar e
             * perder a fracao subpixel no frame seguinte */
            if (k->pos_x_sync) {
                k->pos_x[0] += sx << 4;
                k->pos_x[2] += sz << 4;
            }
        }
        k->hit_vel[0] += FX(b->hit_vx);
        k->hit_vel[2] += FX(b->hit_vz);
        /* frente 7: batida kart-kart de verdade (shift ou
         * impulso) acende a faisca de contato por alguns frames */
        if (b->shift_x * b->shift_x + b->shift_z * b->shift_z >
                0.0025f ||
            b->hit_vx * b->hit_vx + b->hit_vz * b->hit_vz > 0.0009f)
            k->kart_contact_timer = 6;
    }
}

/* Frente 7: slipstream/vacuo (UpdateKartAheadEffect). Monta os
 * SlipKart do snapshot pos-fisica e avanca o estado de todos;
 * o fator entra no goal do limite no kart_physics seguinte.
 * Ghost fora (reproducao gravada nao pode mudar), bullet nao
 * acumula (killer do original), boo/respawn nao serve de alvo. */
static void slipstream_update(Race *race)
{
    SlipKart sk[RACE_KARTS];
    SlipState *states[RACE_KARTS];
    int n = race->active_karts;
    if (n > RACE_KARTS) n = RACE_KARTS;
    if (n < 1) return;
    for (int i = 0; i < n; i++) {
        RaceKart *k = &race->karts[i];
        SlipKart *o = &sk[i];
        memset(o, 0, sizeof *o);
        o->x = FXF(k->pos[0]); o->y = FXF(k->pos[1]);
        o->z = FXF(k->pos[2]);
        o->fwd_x = FXF(k->eased_fwd[0]);
        o->fwd_z = FXF(k->eased_fwd[2]);
        if (o->fwd_x * o->fwd_x + o->fwd_z * o->fwd_z < 0.0001f) {
            o->fwd_x = -sinf(FXF(k->yaw));
            o->fwd_z = -cosf(FXF(k->yaw));
        }
        o->vel_len_x = k->vel_len_x;
        o->active = !k->finished;
        int ghost = i == race->staff_ghost_kart &&
                    race->staff_ghost_ready;
        o->no_build = ghost ||
                      race->items.karts[i].bullet_timer > 0;
        o->bad_state = k->spin_timer > 0 || k->respawn_wait > 0 ||
                       k->respawn_fall || k->respawn_landing ||
                       k->cannon || k->sink_frames > 0;
        o->bad_other = o->bad_state ||
                       race->items.karts[i].boo_timer > 0;
        states[i] = &k->ahead;
        if (k->kart_contact_timer > 0) k->kart_contact_timer--;
    }
    /* slipstream_step espera estados contiguos: copia p/ array
     * local e devolve (8 estados, pilha, sem alocacao). */
    {
        SlipState tmp[RACE_KARTS];
        for (int i = 0; i < n; i++) tmp[i] = *states[i];
        slipstream_step(tmp, sk, n, race->frame);
        for (int i = 0; i < n; i++) *states[i] = tmp[i];
    }
}

/* Frente 19: fim de corrida (voltas dos bots contam).
 * Auditoria: checkpoint/lap/finished/rank ja eram de todos os
 * karts (checkpoint_advance via kart_physics, rank_compare);
 * o que faltava era ENCERRAR sem o jogador: phase/player_
 * finished so olhavam o kart 0 e o main so avancava com ele
 * (corrida infinita com jogador parado/atrasado, mesmo com os
 * 7 bots terminados e classificados).
 * Original (decompilacao race_end_condition.c): GP encerra
 * quando o humano termina e os restantes viram ENDED_NO_GOAL
 * com tempo estimado decorrido/progresso (teto 0x57e40 =
 * 100 min; mFinishTimeMs = 100 min); VS encerra quando
 * terminados >= karts-1 ou todo nao-CPU terminou, e no Win
 * Count quando o lider (1o) termina; TT so o jogador; Battle
 * eliminacao/tempo; missao tempo/objetivo. Sem timer apos o
 * 1o no GP/VS (so Wi-Fi corta o proprio kart em 5 min).
 * Port: GP adota a condicao do VS (so resta 1 sem terminar =
 * classificacao resolvida, ninguem muda de posicao) + graca
 * de 180 s apos o 1o e teto absoluto de 10 min p/ bot
 * travado (t07/t08/t14/t15 medidos) nao travar p/ sempre.
 * Quem nao cruzou vira DNF na posicao do progresso atual,
 * com tempo estimado como o FinishRemaining original. */
static void race_end_update(Race *race)
{
    if (race->race_over || race->end_rule == RACE_END_NONE ||
        race->active_karts < 2 || race->laps >= 99)
        return; /* TT/Battle/missao: end own do main */
    int active = race->active_karts < RACE_KARTS
               ? race->active_karts : RACE_KARTS;
    int finished = 0;
    const RaceKart *first = NULL;
    for (int i = 0; i < active; i++) {
        const RaceKart *k = &race->karts[i];
        if (!k->finished) continue;
        finished++;
        if (!first || k->finish_frame < first->finish_frame)
            first = k;
    }
    if (first && !race->first_finish_frame)
        race->first_finish_frame = first->finish_frame;
    int over = 0;
    if (race->end_rule == RACE_END_WINNER && finished >= 1)
        over = 1; /* VS Win Count: lider finished */
    else if (finished >= active - 1)
        over = 1; /* only resta 1: standings resolvida */
    else if (race->first_finish_frame &&
             race->frame - race->first_finish_frame >=
                 RACE_END_AFTER_FIRST_FRAMES)
        over = 1; /* graca pos-1o (bot/jogador stuck) */
    else if (race->frame >= RACE_END_ABSOLUTE_FRAMES)
        over = 1; /* ninguem finished: cap absoluto */
    if (!over) return;
    race->race_over = 1;
    race->race_over_frame = race->frame;
    race->phase = RACE_PHASE_FINISHED;
    for (int i = 0; i < active; i++) {
        RaceKart *k = &race->karts[i];
        if (k->finished || k->dnf) continue;
        k->dnf = 1;
        /* FinishRemainingRaceProgressKarts: GP escala pelo
         * progresso (decorrido/progresso, teto 100 min);
         * demais modos usam o decorrido. Progresso aqui =
         * cp_total / cp_total do 1o a terminar. */
        u32 est = race->frame;
        if (race->ai_is_gp) {
            if (first && first->finish_cp_total > 0 &&
                k->cp_total > 0) {
                u64 e = (u64)race->frame *
                        (u32)first->finish_cp_total /
                        (u32)k->cp_total;
                est = e > RACE_DNF_CAP_FRAMES
                    ? RACE_DNF_CAP_FRAMES : (u32)e;
                if (est < race->frame) est = race->frame;
            } else {
                est = RACE_DNF_CAP_FRAMES; /* without progress */
            }
        }
        k->dnf_est_frame = est;
    }
}

/* colisao-fix: kart-kart e MapObj empurram pos depois da fisica
 * (que ja resolveu parede): o empurrao podia enfiar o kart na
 * parede/atraves dela ate o frame seguinte. Re-colide parede so
 * de quem realmente se moveu nesses pushes (snapshot em
 * race_step); kart parado/nao empurrado nao muda nada. Ghost,
 * respawn e canhao fora, como no kart-kart. */
static void recollide_walls_after_pushes(Race *race,
                                         const fx32 before[][3])
{
    const RaceData *rd = race->data;
    int n = race->active_karts;
    if (n > RACE_KARTS) n = RACE_KARTS;
    for (int i = 0; i < n; i++) {
        RaceKart *k = &race->karts[i];
        if (k->pos[0] == before[i][0] && k->pos[1] == before[i][1] &&
            k->pos[2] == before[i][2])
            continue;
        if (i == race->staff_ghost_kart && race->staff_ghost_ready)
            continue;
        if (k->respawn_wait > 0 || k->respawn_fall || k->cannon)
            continue;
        int prow = k->param_row >= 0 ? k->param_row : race->param_row;
        const KartParams *par =
            (rd->params && prow >= 0 && prow < rd->param_count)
                ? &rd->params[prow] : &default_params;
        s32 radius_x = (rd->params_x && prow >= 0 &&
                        prow < rd->param_x_count)
                       ? rd->params_x[prow].radius
                       : (par->radius * (1 << 4));
        collide_walls(rd, k, par->radius, radius_x);
    }
}

void race_step(Race *race, const RaceInput2 *in)
{
    /* main atual so seta os campos do ghost: anexa aqui (params do
     * header, spawn do TT, cogumelos) antes de qualquer frame. */
    if (race->staff_ghost && !race->staff_ghost_ready &&
        race->staff_ghost_kart >= 0)
        race_staff_ghost_attach(race, race->staff_ghost,
                                race->staff_ghost_size,
                                race->staff_ghost_kart);
    if (race->countdown > 0) {
        race->phase = RACE_PHASE_PRERACE;
        /* sequencia original: seq 0/60/120 = 3/2/1, decisao do
         * boost em 175, GO em 180. O ghost gravado comeca no seq 0
         * (StartRaceInput) - antes as teclas dele so eram lidas
         * depois do GO, ~180 frames atrasadas, sem rev/boost. */
        int seq = 180 - race->countdown;
        int ghost_keys = -1;
        if (race->staff_ghost_ready)
            ghost_keys = f6_staff_ghost_keys_at(race->staff_ghost,
                                                race->staff_ghost_size,
                                                (u32)seq);
#if DS16_GHOST_PREV
        if (race->staff_ghost_ready)
            race->staff_ghost_prev_keys = ghost_keys;
#endif
        rev_step(&race->karts[0], in->accel);
        if (race->staff_ghost_ready)
            rev_step(&race->karts[race->staff_ghost_kart],
                     ghost_keys > 0 && (ghost_keys & 1));
        if (seq == 175) {
            rev_decide(race, &race->karts[0], in->accel, 1);
            if (race->staff_ghost_ready)
                rev_decide(race, &race->karts[race->staff_ghost_kart],
                           ghost_keys > 0 && (ghost_keys & 1), 0);
            /* bots: sorteio de boost/swing da fase 6 (sem o ghost,
             * que antes entrava no sorteio como CPU) */
            for (int i = 1; i < race->active_karts && i < RACE_KARTS; i++) {
                if (i == race->staff_ghost_kart && race->staff_ghost_ready)
                    continue;
                RaceKart *k = &race->karts[i];
                /* frente 24 (PickKartAiRaceStart): UM sorteio p/
                 * boost e swing, e listed usa indice 0 das
                 * tabelas (antes: 2 sorteios e indice 1/2, listed
                 * nunca boostava no Easy/50cc). */
                int ti = k->is_listed ? 0 : k->table_index;
                s32 roll = (s32)(ai_rand(race) % 4096);
                s32 blim = f6_ai_start_boost_limit(
                    race->ai_difficulty, ti);
                if (roll < blim || blim >= 4096) {
                    k->start_boost_level = f6_ai_start_boost_level(
                        race->ai_difficulty, k->is_listed, &race->ai_rng);
                    /* gKartRaceStartBoostFrameCounts (decomp):
                     * nivel 1..5 -> 8/15/30/50/100 frames */
                    static const int bot_boost_frames[5] =
                        {8, 15, 30, 50, 100};
                    int bl = k->start_boost_level;
                    if (bl < 1) bl = 1;
                    if (bl > 5) bl = 5;
                    boost_start_k(race, k,
                                  bot_boost_frames[bl - 1], 1);
                } else if (roll < f6_ai_start_swing_limit(
                        race->ai_difficulty, ti)) {
                    k->swing_timer = 120;
                    k->swing_base_yaw = k->yaw;
                }
            }
        }
        mapobj_update(race);
        race->countdown--;
        if (race->countdown == 0) {
            race->phase = RACE_PHASE_RACING;
            for (int i = 0; i < RACE_KARTS; i++)
                if (race->karts[i].state == RACE_KART_PRERACE)
                    race->karts[i].state = RACE_KART_RACING;
        }
        return;
    }
    if (race->phase == RACE_PHASE_PRERACE)
        race->phase = RACE_PHASE_RACING;
    race->frame++;
    /* rubber-band: recalcula limit of each CPU a each 8 frames */
    if (race->data->ai_param_count == 12) {
        int engine = race->cc == 50 ? 0 : race->cc == 100 ? 1 : 2;
        int row = race->ai_is_gp ? engine
            : (engine + 1) * 3 + race->ai_difficulty;
        const F6AiParam *par = &race->data->ai_params[row];
        float prog_h = race_kart_progress(race, &race->karts[0]);
        int cpu_count = 0;
        for (int i = 1; i < race->active_karts; i++)
            if (!(i == race->staff_ghost_kart && race->staff_ghost_ready))
                cpu_count++;
        for (int i = 1; i < race->active_karts && i < RACE_KARTS; i++) {
            /* staff ghost nao e' CPU: sem rubber-band (antes o
             * limite dele dependia da distancia p/ o jogador) */
            if (i == race->staff_ghost_kart && race->staff_ghost_ready)
                continue;
            RaceKart *k = &race->karts[i];
            if ((race->frame + (u32)i) % 8 != 0 && k->ai_limit > 0)
                continue;
            /* base do kart in fx12 world: base_speed model <<4,
             * with scale of cilindrada */
            int prow = k->param_row >= 0 ? k->param_row
                                         : race->param_row;
            const KartParams *kp =
                (race->data->params && prow >= 0 &&
                 prow < race->data->param_count)
                ? &race->data->params[prow] : &default_params;
            /* phase 10D: base cru exact do GHO1 when present */
            s32 base = (race->data->params_x && prow >= 0 &&
                        prow < race->data->param_x_count)
                       ? race->data->params_x[prow].base_speed
                       : (kp->base_speed * (1 << 4));
            if (race->cc == 50) base = fx_mul(base, 0xb33);
            else if (race->cc == 100) base = fx_mul(base, 0xd9a);
            if (race->data->cpoi_count <= 0) {
                /* Frente F: arena sem CPOI nao tem progresso de
                 * corrida (race_kart_progress = -posicao); o gap
                 * gigante fazia o f6_ai_speed_limit multiplicar o
                 * limite por 0,90/0,97 a cada 8 frames ate colapsar
                 * p/ ~90 (normal ~20480): bots de Battle quase
                 * parados (b02/b03 dist ~140-180 em 60 s). Sem
                 * rubber-band: limite = teto base+adicao, o mesmo
                 * ceiling inicial do f6_ai_speed_limit. */
                s32 ceiling = base + par->speed_limit_addition;
                k->ai_limit = ceiling > 0xa000 ? 0xa000 : ceiling;
                continue;
            }
            float dp = race_kart_progress(race, k) - prog_h;
            int denom = race->data->cpoi_count > 0
                        ? race->data->cpoi_count : 1;
            s32 gap = FX(dp / (float)denom);
            if (gap > 8192) gap = 8192;
            if (gap < -8192) gap = -8192;
            int cpu_rank = k->position -
                (race->karts[0].position < k->position ? 1 : 0);
            k->ai_limit = f6_ai_speed_limit(
                par, base, k->ai_limit, cpu_rank, k->table_index,
                race->active_karts, gap, cpu_count == 1,
                race->items.karts[i].ink_timer > 0);
        }
    }
    /* mushroom of TT do player (items desligados): edge do button */
    if (!race->items_enabled && in->item_use &&
        !race->player_prev_item && race->karts[0].mushrooms > 0) {
        race->karts[0].mushrooms--;
        boost_start_k(race, &race->karts[0], 90, 1);
    }
    /* Botao de item = ESTADO (2026-12-22, analise-itens linha 3):
     * arremessavel segura atras/orbita enquanto apertado e lanca
     * na soltura; demais itens e roleta usam a borda de subida
     * (segurar nao dispara o triplo inteiro nem re-usa ao sair
     * da roleta). item_use vem do main como pad.buttons. */
    int item_edge = in->item_use && !race->player_prev_item;
    int item_fall = !in->item_use && race->player_prev_item;
    race->player_prev_item = in->item_use;
    mapobj_update(race);
    /* Fase 19F ordem deterministica: entradas de TODOS geradas
     * do snapshot do inicio do frame (antes bot_input era
     * intercalado com a fisica: bot i via jogador/bots <i ja
     * movidos e bots >i parados). Bullet do jogador: piloto
     * automatico pela rota EPOI (antes era so velocidade, o
     * jogador dirigia o Bullet na mao). */
    RaceInput2 inputs[RACE_KARTS];
    int kinds[RACE_KARTS];
    for (int i = 0; i < RACE_KARTS; i++) {
        memset(&inputs[i], 0, sizeof(inputs[i]));
        kinds[i] = KART_BOT;
    }
    inputs[0] = *in;
    kinds[0] = KART_PLAYER;
    if (race->items.karts[0].bullet_timer > 0 &&
        !race->karts[0].finished) {
        /* Bullet: piloto proprio (centro da rota, cursor
         * reancorado); o jogador so nudga o volante um pouco
         * (original: esquerda/direita somam 0xa0 unid./f ao
         * heading), sem freio/drift. */
        fx32 nudge = fx_clamp(in->steer / 4, -FX_ONE / 4,
                              FX_ONE / 4);
        bullet_input(race, &race->karts[0], &inputs[0]);
        inputs[0].steer = fx_clamp(inputs[0].steer + nudge,
                                   -FX_ONE, FX_ONE);
        inputs[0].item_use = in->item_use;
    } else {
        race->karts[0].bullet_prev = 0;
    }
    for (int i = 1; i < race->active_karts && i < RACE_KARTS; i++) {
        RaceInput2 bin;
        int kind = KART_BOT;
        if (i == race->staff_ghost_kart && race->staff_ghost_ready) {
            /* frame do ghost = 180 (GO) + frame of the race - 1 */
            int keys = f6_staff_ghost_keys_at(race->staff_ghost,
                                              race->staff_ghost_size,
                                              DS15_GHOST_OFF + race->frame);
            int prev = race->staff_ghost_prev_keys;
            race_input_from_ghost_keys(keys, &bin);
            /* bordas de direcao p/ carga do mini-turbo (so bordas
             * contam no original; sem isto o ghost nunca carregava) */
            if (keys >= 0 && prev >= 0) {
                int left_edge = (keys & 0x20) && !(prev & 0x20);
                int right_edge = (keys & 0x10) && !(prev & 0x10);
                if (left_edge && !right_edge) bin.steer_pressed = 1;
                else if (right_edge && !left_edge) bin.steer_pressed = -1;
                /* mushroom of TT in the edge do L/X */
                if ((keys & 8) && !(prev & 8) &&
                    race->karts[i].mushrooms > 0) {
                    race->karts[i].mushrooms--;
                    boost_start_k(race, &race->karts[i], 90,
                                  DS15_MUSH_NOITEM ? 0 : 1);
                }
            }
            race->staff_ghost_prev_keys = keys;
            kind = KART_GHOST;
        } else if (race->items.karts[i].bullet_timer > 0) {
            bullet_input(race, &race->karts[i], &bin);
        } else {
            race->karts[i].bullet_prev = 0;
            bot_input(race, &race->karts[i], &bin);
        }
        inputs[i] = bin;
        kinds[i] = kind;
    }
    kart_physics(race, &race->karts[0], &inputs[0], KART_PLAYER);
    race->shell_hit_kart = -1;
    for (int i = 1; i < race->active_karts && i < RACE_KARTS; i++)
        kart_physics(race, &race->karts[i], &inputs[i], kinds[i]);
    {
        fx32 pos_before[RACE_KARTS][3];
        for (int i = 0; i < RACE_KARTS; i++)
            for (int a = 0; a < 3; a++)
                pos_before[i][a] = race->karts[i].pos[a];
        kart_kart_collide(race); /* front 2: see kart_collision.h */
        slipstream_update(race); /* front 7: vacuo (ahead effect) */
        mapobj_collide(race);
        /* colisao-fix: pushes acima podem enfiar na parede */
        recollide_walls_after_pushes(race, pos_before);
    }
    update_positions(race); /* rank fresco p/ roleta/alvos */
    /* contadores of score do player (phase 6) */
    if (race->karts[0].position == 1 && !race->karts[0].finished)
        race->score_first_frames++;
    if (race->karts[0].surface_group >= 2 &&
        race->karts[0].surface_group <= 7 &&
        !race->karts[0].airborne)
        race->score_surface++;
    if (race->karts[0].events & RACE_EV_COLLISION)
        race->score_contacts++;
    /* Itens completos + roleta fiel (fase 5, items.c): todos os
     * karts pegam caixa, bots usam, efeitos/hits viram fisica. */
    {
        ItemWorldView world;
        memset(&world, 0, sizeof(world));
        world.active_karts = race->active_karts;
        for (int i = 0; i < RACE_KARTS; i++) {
            RaceKart *k = &race->karts[i];
            world.pos[i][0] = k->pos[0];
            world.pos[i][1] = k->pos[1];
            world.pos[i][2] = k->pos[2];
            world.yaw[i] = k->yaw;
            world.speed[i] = k->vel_len; /* arremesso sum o kart */
            world.contact[i] = k->contact_touch;
            world.position[i] = k->position;
        }
        /* fase 19E/F: rota ITPO (IPOI do NKM) p/ o casco seguir
         * a pista; buffer estatico copiado 1x/frame (<=256 pts) */
        {
            static s32 route_buf[RACE_MAX_IPOI][3];
            int rn = race->data->ipoi_count;
            if (rn > RACE_MAX_IPOI) rn = RACE_MAX_IPOI;
            for (int i = 0; i < rn; i++) {
                route_buf[i][0] = race->data->ipoi[i].pos[0];
                route_buf[i][1] = race->data->ipoi[i].pos[1];
                route_buf[i][2] = race->data->ipoi[i].pos[2];
            }
            world.route = rn > 1 ? (const s32 (*)[3])route_buf : NULL;
            world.route_count = rn > 1 ? rn : 0;
        }
        int ev = 0;
        if (race->items_enabled) {
            for (int i = 0; i < race->data->itembox_count &&
                            i < RACE_MAX_IPOI; i++) {
                /* Original (item_box.c): framesSinceHit 0..128;
                 * some ate 64, fade-in 64..128, flag de colisao
                 * limpa apos 96. Timer aqui = 128-framesSinceHit:
                 * colide de novo com timer <= 32. */
                if (race->ipoi_timer[i] > 32) {
                    race->ipoi_timer[i]--;
                    continue;
                }
                if (race->ipoi_timer[i] > 0) race->ipoi_timer[i]--;
                for (int j = 0; j < race->active_karts; j++) {
                    RaceKart *k = &race->karts[j];
                    if (k->finished) continue;
                    const RacePoint *box = &race->data->itembox[i];
                    fx32 bx = box->pos[0], by = box->pos[1],
                         bz = box->pos[2];
                    /* fase 17: posicao viva do estado (201 anda
                     * por path; 101 ja inclui +0xc000 mundo) */
                    if (race->data->itembox_obji) {
                        int oi = race->data->itembox_obji[i];
                        if (oi >= 0 && oi < race->mapobj_count) {
                            bx = race->mapobj[oi].pos[0] >> 4;
                            by = race->mapobj[oi].pos[1] >> 4;
                            bz = race->mapobj[oi].pos[2] >> 4;
                        }
                    }
                    fx32 dx = k->pos[0] - bx;
                    fx32 dz = k->pos[2] - bz;
                    fx32 dy = k->pos[1] - by;
                    /* raio do kind 0xa000 mundo = 0,625 modelo +
                     * raio do kart ~0,5, vezes a escala da caixa;
                     * Y evita pegar caixa de ponte acima/abaixo */
                    fx32 rr = fx_mul(FX(1.2f), box->radius);
                    if (fx_mul(dx, dx) + fx_mul(dz, dz) >=
                            fx_mul(rr, rr) ||
                        dy > FX(2.5f) || dy < FX(-2.5f))
                        continue;
                    ItemPickCtx ctx;
                    memset(&ctx, 0, sizeof(ctx));
                    ctx.table = (ItemTableKind)race->item_table;
                    ctx.is_cpu = j != 0;
                    if (race->item_table == ITEM_TABLE_BALLOON ||
                        race->item_table == ITEM_TABLE_SHINE) {
                        int br = race->battle_item_rank[j];
                        if (br < 1 || br > 3) {
                            br = k->position;
                            if (br < 1) br = 1;
                            if (br > 3) br = 3;
                        }
                        ctx.rank = br;
                    } else
                        ctx.rank = k->position;
                    ctx.kart_variant = k->item_variant;
                    ctx.held_is_triple = items_held_is_triple(
                        race->items.karts[j].held);
                    int e = items_box_touched(&race->items, j, &ctx, 0);
                    if (e) {
                        ev |= e;
                        race->ipoi_timer[i] = 128; /* lap in 128f (original) */
                        if (j == 0) k->events |= RACE_EV_ITEM;
                        break;
                    }
                }
            }
            /* Jogador (analise-itens linha 3): roleta para na
             * borda de subida; arremessavel (banana/fake/cascos/
             * bomba) segura atras enquanto o botao esta apertado
             * e so lanca na soltura, com direcao do tilt -- casco:
             * cima=frente, baixo=tras (sem tilt=frente); banana/
             * fake/bomba: cima=joga p/ frente, sem cima solta
             * atras (como o original). Demais itens (cogumelo/
             * estrela/raio/espinhoso/etc.) usam na borda. */
            if (!race->karts[0].finished) {
                ItemKartState *pk = &race->items.karts[0];
                if (pk->roulette.state != ROULETTE_IDLE) {
                    if (item_edge)
                        items_roulette_press(&pk->roulette);
                } else if (items_held_is_throwable(pk->held)) {
                    if (in->item_use) {
                        items_hold_behind(&race->items, 0, 1);
                    } else if (item_fall) {
                        int is_shell =
                            pk->held == ITEM_GREEN_SHELL ||
                            pk->held == ITEM_GREEN_SHELL3 ||
                            pk->held == ITEM_RED_SHELL ||
                            pk->held == ITEM_RED_SHELL3;
                        int dir = is_shell
                            ? (in->tilt < 0 ? -1 : 1)
                            : (in->tilt > 0 ? 1 : -1);
                        ev |= items_use(&race->items, 0, dir, &world);
                        items_hold_behind(&race->items, 0, 0);
                    } else {
                        items_hold_behind(&race->items, 0, 0);
                    }
                } else {
                    items_hold_behind(&race->items, 0, 0);
                    if (item_edge)
                        ev |= items_use(&race->items, 0, 1, &world);
                }
            } else {
                items_hold_behind(&race->items, 0, 0);
            }
            /* bots usam item pela regra original (fase 6):
             * timer sorteado ao pegar + direcao por rank/alvo */
            for (int j = 1; j < race->active_karts; j++) {
                RaceKart *bk = &race->karts[j];
                if (bk->finished) continue;
                int held = (int)race->items.karts[j].held;
                if (held != bk->item_held_seen) {
                    bk->item_held_seen = held;
                    bk->item_hold_target = held == ITEM_NONE ? 0
                        : f6_ai_item_hold_frames(held,
                            race->ai_difficulty, &race->ai_rng);
                    /* frente 24: listed com casco verde/banana tem
                     * chance de usar todo frame (UseItemByRankOr-
                     * EveryCall: Normal <= 0x400, Hard <= 0xc00;
                     * Easy nao tem a regra). */
                    if (bk->is_listed &&
                        (held == ITEM_GREEN_SHELL ||
                         held == ITEM_BANANA) &&
                        race->ai_difficulty != F6_AI_EASY &&
                        ai_roll(race, race->ai_difficulty ==
                                F6_AI_HARD ? 0xc00 : 0x400))
                        bk->item_hold_target = 0;
                    race->items.karts[j].bot_hold_frames = 0;
                }
                if (held == ITEM_NONE ||
                    race->items.karts[j].roulette.state != ROULETTE_IDLE)
                    continue;
                /* frente 24: cogumelo/x3/dourado so em reta
                 * (UseItemAfterHeldIfTurnUnder20, turn < 20 graus);
                 * timer vencido espera a reta, como o original. */
                if ((held == ITEM_MUSHROOM ||
                     held == ITEM_MUSHROOM3 ||
                     (held == ITEM_GOLD_MUSHROOM &&
                      race->items.karts[j].gold_timer <= 0)) &&
                    bk->ai_turn_deg >= F6_AI_ITEM_TURN_LIMIT_DEG)
                    continue;
                if (held == ITEM_GOLD_MUSHROOM &&
                    race->items.karts[j].gold_timer > 0) {
                    if (race->items.karts[j].boost_timer < 30)
                        ev |= items_use(&race->items, j, 1, &world);
                    continue;
                }
                if (race->items.karts[j].bot_hold_frames <
                    bk->item_hold_target)
                    continue;
                /* target Hard: frente/tras by rank */
                int target_dir = 0;
                if (race->ai_difficulty == F6_AI_HARD) {
                    int ranks[8]; s32 dist2[8], dot[8];
                    fx32 fxv = -fx_sin(bk->yaw), fzv = -fx_cos(bk->yaw);
                    for (int m = 0; m < 8; m++) {
                        fx32 dx = race->karts[m].pos[0] - bk->pos[0];
                        fx32 dz = race->karts[m].pos[2] - bk->pos[2];
                        ranks[m] = race->karts[m].position;
                        /* scale original: world fx12; model<<4,
                         * dist2 in fx12 do world */
                        dist2[m] = (fx_mul(dx, dx) + fx_mul(dz, dz)) * (1 << 4);
                        dot[m] = fx_mul(dx, fxv) + fx_mul(dz, fzv);
                        if (dot[m] > 4096) dot[m] = 4096;
                    }
                    int t = f6_ai_hard_target(j, ranks, dist2, dot,
                                              race->active_karts);
                    if (t >= 0)
                        target_dir = ranks[t] < ranks[j] ? 1 : -1;
                }
                int dir = f6_ai_item_direction(held, bk->position,
                    race->active_karts, race->ai_difficulty, target_dir);
                ev |= items_use(&race->items, j, dir, &world);
                /* frente 24: item que continua na mao (triplo/
                 * dourado) re-sorteia o timer (original reseta o
                 * held/in-use timer); antes despejava o triplo
                 * em frames seguidos. */
                if ((int)race->items.karts[j].held == held &&
                    held != ITEM_NONE) {
                    race->items.karts[j].bot_hold_frames = 0;
                    bk->item_hold_target =
                        f6_ai_item_hold_frames(held,
                            race->ai_difficulty, &race->ai_rng);
                }
            }
        }
        item_mapobj_collide(race); /* phase 18 */
        ev |= items_step(&race->items, &world);
        item_ground_snap(race); /* correcao2: Y no terreno */
        /* cogumelo/dourado viram boost do race.c (timer=max,
         * flag item): MT liberado durante mantem a flag (PRB);
         * sincronizar todo frame nao estende (timer do items
         * so cai). */
        for (int i = 0; i < race->active_karts && i < RACE_KARTS; i++)
            if (race->items.karts[i].boost_timer > 0)
                boost_start_k(race, &race->karts[i],
                              race->items.karts[i].boost_timer, 1);
        item_wall_collide(race); /* phase 19E: shell x wall KCL */
        race->item_events = ev;
        /* hits -> spin fisico na duracao do kind (hit_spin:
         * banana 45, casco/fake 75, explosao 80; antes era 90
         * fixo p/ tudo) + Battle/Mission le shell_hit_kart */
        for (int h = 0; h < race->items.hit_count; h++) {
            int v = race->items.hit_victim[h];
            if (v >= 0 && v < RACE_KARTS) {
                race->karts[v].spin_timer =
                    race->items.hit_spin[h] > 0
                        ? race->items.hit_spin[h] : 75;
                race->karts[v].hit_reaction =
                    race->items.hit_reaction[h];
                race->karts[v].hit_reaction_total =
                    race->karts[v].spin_timer;
                /* StartKartSpin: sentido by the turn_ratio/drift */
                race->karts[v].hit_reaction_dir =
                    race->karts[v].turn_ratio < 0 ? -1 : 1;
                race->karts[v].speed =
                    fx_mul(race->karts[v].speed, FX(0.25f));
                race->shell_hit_kart = v;
                if (race->items.hit_attacker[h] == 0)
                    race->score_item_hits++;
            }
        }
        /* sincroniza HUD/legado */
        for (int i = 0; i < RACE_KARTS; i++) {
            RaceKart *k = &race->karts[i];
            ItemRouletteHud rh;
            items_roulette_hud(&race->items, i, &rh);
            k->item_id = (int)race->items.karts[i].held;
            if (k->item_id == ITEM_NONE && k->mushrooms > 0)
                k->item_id = ITEM_MUSHROOM; /* TT: cogumelos in the hand */
            k->item = k->item_id == ITEM_MUSHROOM ? 1
                    : k->item_id == ITEM_NONE ? 0 : 2;
            k->roulette_running = rh.running;
            k->roulette_upper = (int)rh.upper;
            k->roulette_lower = (int)rh.lower;
            k->roulette_scroll = rh.scroll_y_px;
            if (race->items.karts[i].spin_timer > 0 &&
                k->spin_timer <= 0) {
                /* spin sem hit registrado = raio (80): aplica na
                 * fisica com o mesmo corte de velocidade do hit */
                k->spin_timer = race->items.karts[i].spin_timer;
                k->hit_reaction = race->items.karts[i].hit_reaction;
                k->hit_reaction_total = k->spin_timer;
                k->hit_reaction_dir = k->turn_ratio < 0 ? -1 : 1;
                k->speed = fx_mul(k->speed, FX(0.25f));
            }
        }
    }
    update_positions(race);
    if (race->karts[0].finished && !race->player_finished) {
        race->player_finished = 1;
        race->player_finish_frame = race->frame;
        race->phase = RACE_PHASE_FINISHED;
    }
    race_end_update(race); /* front 19 */
}
