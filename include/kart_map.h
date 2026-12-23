/* kart_map.h - mapeamento personagem/kart (frente 5, 2026-12-22).
 *
 * Fonte da verdade (conferido na ROM europeia + decompilacao
 * mkds-main, NAO em guia):
 *  - kartIndex DS = personagem_enum*3 + variante (a=0, b=1, c=2);
 *    enum: Mario, DK, Toad, Bowser, Peach, Wario, Yoshi, Luigi,
 *    Dry Bones, Daisy, Waluigi, R.O.B., Shy Guy
 *    (kart_model_path.c gKartNames[37]: variante a e' SEMPRE
 *    kart_MR_a com paleta kart_a.NCLR do personagem; b/c sao
 *    kart_<CODE>_b/c do proprio personagem; Shy Guy = indice 36,
 *    so' Standard, sem b/c no original).
 *  - Nome exibido: kart_select.bmg (CharacterKartSelect_us.carc)
 *    via gKartMessageIndexTable[kartIndex] (message_index.c).
 *    E' isso que prova, p.ex., DK_b=Wildlife e DK_c=Rambi Rider
 *    (o menu listava tematico antes do desbloqueavel e o arquivo
 *    b/c era escolhido na ordem errada p/ 6 personagens).
 *  - Offset do piloto: kartoffsetdata.bin, registro kartIndex
 *    (224 B), mCharacterOffsets[personagem dono] em fx12
 *    (item_in_use.h KartOffsetData; kart_draw.c DrawKart).
 *
 * Ordem do menu (menu.c): Mario, Luigi, Peach, Yoshi, Toad, DK,
 * Wario, Bowser, Daisy, Dry Bones, Waluigi, R.O.B.; slot do menu:
 * 0=Standard (a), 1=tematico, 2=desbloqueavel. Tematico nem
 * sempre e' a variante b: p/ Mario/Peach/DK/Bowser/Daisy/Dry
 * Bones o tematico e' a variante c e o desbloqueavel e' a b.
 * A ordem de exibicao/unlock do menu NAO muda; quem corrige e'
 * esta tabela slot -> variante/arquivo.
 *
 * Arquivos assets/karts/kNN.mk2m (conversor): k00-k02 Mario a/b/c,
 * depois b/c por personagem na ordem do enum (k03 DK_b ... k24
 * RB_c), k25/k26 HH_b/c (fora do original, sem uso no menu),
 * k27-k37 Standard dos nao-Mario na ordem do menu (kart_MR_a +
 * E_<CODE> + paleta/emblema do personagem) e k38 Standard do
 * Shy Guy. O piloto E_* ja' vai com o offset assado no bundle
 * (conversor); o P_* animado usa kart_map_driver_offset_fx12.
 */
#ifndef KART_MAP_H
#define KART_MAP_H

#define KART_MAP_CHARS 12
#define KART_MAP_SLOTS 3
#define KART_MAP_FILES 39 /* k00..k38 */

/* character do menu -> index no enum DS (= drivers/dNN) */
static const int kart_map_ds_char[KART_MAP_CHARS] =
    { 0, 7, 4, 6, 2, 1, 5, 3, 9, 8, 10, 11 };

/* slot do menu -> variant DS (0=a Standard, 1=b, 2=c) */
static const int kart_map_variant[KART_MAP_CHARS][KART_MAP_SLOTS] = {
    { 0, 2, 1 }, /* Mario:      Standard MR, B Dasher(c), Shooting Star(b) */
    { 0, 1, 2 }, /* Luigi:      Standard LG, Poltergust 4000(b), Streamliner(c) */
    { 0, 2, 1 }, /* Peach:      Standard PC, Royale(c), Light Tripper(b) */
    { 0, 1, 2 }, /* Yoshi:      Standard YS, Egg 1(b), Cucumber(c) */
    { 0, 1, 2 }, /* Toad:       Standard TD, Mushmellow(b), 4-Wheel Cradle(c) */
    { 0, 2, 1 }, /* Donkey Kong:Standard DK, Rambi Rider(c), Wildlife(b) */
    { 0, 1, 2 }, /* Wario:      Standard WR, Brute(b), Dragonfly(c) */
    { 0, 2, 1 }, /* Bowser:     Standard BW, Tyrant(c), Hurricane(b) */
    { 0, 2, 1 }, /* Daisy:      Standard DS, Power Flower(c), Light Dancer(b) */
    { 0, 2, 1 }, /* Dry Bones:  Standard DB, Banisher(c), Dry Bomber(b) */
    { 0, 1, 2 }, /* Waluigi:    Standard WL, Gold Mantis(b), Zipper(c) */
    { 0, 1, 2 }  /* R.O.B.:     Standard RB, ROB-BLS(b), ROB-LGS(c) */
};

/* (character do menu, slot) -> file kNN.mk2m */
static const int kart_map_file[KART_MAP_CHARS][KART_MAP_SLOTS] = {
    {  0,  2,  1 }, /* Mario */
    { 27, 15, 16 }, /* Luigi */
    { 28, 10,  9 }, /* Peach */
    { 29, 13, 14 }, /* Yoshi */
    { 30,  5,  6 }, /* Toad */
    { 31,  4,  3 }, /* Donkey Kong */
    { 32, 11, 12 }, /* Wario */
    { 33,  8,  7 }, /* Bowser */
    { 34, 20, 19 }, /* Daisy */
    { 35, 18, 17 }, /* Dry Bones */
    { 36, 21, 22 }, /* Waluigi */
    { 37, 23, 24 }  /* R.O.B. */
};

/* Shy Guy (outside do menu): only' Standard, kartIndex DS 36, k38. */
#define KART_MAP_SHYGUY_DS_KART 36
#define KART_MAP_SHYGUY_FILE 38

static inline int kart_map_clamp_char(int character)
{
    if (character < 0) return 0;
    if (character >= KART_MAP_CHARS) return KART_MAP_CHARS - 1;
    return character;
}
static inline int kart_map_clamp_slot(int slot)
{
    if (slot < 0) return 0;
    if (slot >= KART_MAP_SLOTS) return KART_MAP_SLOTS - 1;
    return slot;
}
/* kartIndex DS (0..35) do (personagem do menu, slot). E' tambem a
 * linha de kartphysicalparam/kartoffsetdata desse kart. */
static inline int kart_map_ds_kart_index(int character, int slot)
{
    return kart_map_ds_char[kart_map_clamp_char(character)] * 3 +
           kart_map_variant[kart_map_clamp_char(character)]
                           [kart_map_clamp_slot(slot)];
}
static inline int kart_map_file_index(int character, int slot)
{
    return kart_map_file[kart_map_clamp_char(character)]
                        [kart_map_clamp_slot(slot)];
}

/* mCharacterOffsets[personagem dono] por kartIndex DS (0..36,
 * 36 = Shy Guy), fx12 (dividir por 4096 = unidade de modelo).
 * Extraido de kartoffsetdata.bin (KartModelMainA.carc). */
static const int kart_map_driver_offset_fx12[37][3] = {
    {   0,  768,  -256 }, {   0,  947,  -768 }, {   0,  768,  -845 },
    {   0,  768,  -768 }, {   0, 1152, -1152 }, {   0, 1024, -2150 },
    {   0,  768,     0 }, {   0, 1736,  -563 }, {   0,  768,   307 },
    {   0,  768,  -614 }, {   0, 1536,  -384 }, {   0, 1536,  -768 },
    {   0,  768,  -256 }, {   0,  896,  -742 }, {   0, 1152, -1370 },
    {   0,  794,  -486 }, {   0,  879, -1152 }, {   0, 1792, -1152 },
    {   0,  768,    77 }, {   0, 1536,  -512 }, {   0,  768, -1152 },
    {   0,  768,  -256 }, {   0,  768, -1050 }, {   0, 1024,  -512 },
    {   0,  742,     0 }, {   0, 1357, -1101 }, {   0, 1792,  -768 },
    {   0,  768,  -256 }, {   0,  896,  -742 }, {   0, 1357,  -307 },
    {   0,  870,  -333 }, { 845, 1595,  -819 }, {   0, 1101, -1357 },
    {   0,  768,   -77 }, {   0,  870,     0 }, {   0, 2432,     0 },
    {   0,  819,  -205 }
};

#endif /* KART_MAP_H */
