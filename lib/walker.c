/* walker.c - the Pokewalker's routes. See walker.h. */
#include "walker.h"
#include "evolve.h"

typedef struct { uint16_t species; uint8_t ratio, ability1, ability2, friendship; uint16_t name[7]; } walker_species;
#include "walker_tables.h"

static void wr16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void wr32(uint8_t *p, uint32_t v) { wr16(p, v); wr16(p + 2, v >> 16); }

const walker_route *walker_get(int r) { return &ROUTES[r]; }

#define TRAINER 0x64u                   /* HeartGold/SoulSilver, in the general block */
int walker_has_national(const nds_save *s)
{
    return s->game == NDS_HGSS && (s->raw[s->general + TRAINER + 0x1D] & 2) != 0;
}

/* PokewalkerRNG.GetPID */
static uint32_t make_pid(uint32_t id, uint32_t nature, int gender, int ratio)
{
    uint32_t pid = (((((id & 0xFFFF) ^ (id >> 16)) >> 8) ^ 0xFF) << 24);
    pid += nature - pid % 25;
    if (ratio == 0 || ratio >= 0xFE) return pid;
    if (gender == ((int)(pid & 0xFF) < ratio ? 1 : 0)) return pid;
    if (gender == 0) {
        pid += ((((uint32_t)ratio - (pid & 0xFF)) / 25) + 1) * 25;
        if ((nature & 1) != (pid & 1)) pid += 25;
    } else {
        pid -= ((((pid & 0xFF) - (uint32_t)ratio) / 25) + 1) * 25;
        if ((nature & 1) != (pid & 1)) pid -= 25;
    }
    return pid;
}

/* spreads a number that may only count frames over all 32 bits */
static uint32_t mix(uint32_t x)
{
    x ^= x >> 16; x *= 0x85EBCA6Bu; x ^= x >> 13; x *= 0xC2B2AE35u; x ^= x >> 16;
    return x;
}
int walker_shiny(uint32_t rnd) { return (mix(rnd ^ 0x5A17E5A1u) & 8191) == 0; }

/* any PID that is shiny for this trainer, of the Pokemon's gender */
static uint32_t shiny_pid(uint32_t id, uint32_t rnd, int gender, int ratio)
{
    for (;;) {
        uint32_t r = rnd = mix(rnd + 0x9E3779B9u), low = r & 0xFFFF;
        uint32_t pid = ((low ^ (id & 0xFFFF) ^ (id >> 16) ^ ((r >> 16) & 7)) << 16) | low;
        if (ratio == 0 || ratio >= 0xFE || gender == ((int)(pid & 0xFF) < ratio ? 1 : 0)) return pid;
    }
}

static uint32_t lcrng(uint32_t *s) { *s = *s * 0x41C64E6Du + 0x6073u; return *s >> 16; }

static const walker_species *species_of(uint16_t species)
{
    for (int i = 0; i < WALKER_SPECIES; i++) if (SPECIES[i].species == species) return &SPECIES[i];
    return 0;
}

int walker_about(uint16_t species, int *ability1, int *ability2, int *friendship)
{
    const walker_species *sp = species_of(species);
    if (!sp) return 0;
    *ability1 = sp->ability1; *ability2 = sp->ability2 == sp->ability1 ? 0 : sp->ability2; *friendship = sp->friendship;
    return 1;
}

int walker_give(nds_save *s, const walker_mon *m, uint32_t rnd, int year, int month, int day, int *box, int *slot)
{
    uint8_t q[NDS_PK_SIZE], *to = 0;
    const uint8_t *tr = s->raw + s->general + TRAINER;
    const walker_species *sp;
    uint32_t id, pid, seed, iv;
    int i, b = 0, k = 0, lang = tr[0x19], col;
    if (s->game != NDS_HGSS) return NDS_X_GEN;
    for (b = 0; b < s->boxes && !to; b++)
        for (k = 0; k < NDS_BOX_SLOTS; k++) {
            nds_mon_info t;
            nds_box_info(s, b, k, &t);
            if (!t.present) { to = nds_box_slot(s, b, k); *box = b; *slot = k; break; }
        }
    if (!to) return NDS_X_FULL;
    sp = species_of(m->species);
    if (!sp) return NDS_X_SPECIES;
    for (i = 0; i < NDS_PK_SIZE; i++) q[i] = 0;

    id = nds_trainer_id(s);
    pid = walker_shiny(rnd) ? shiny_pid(id, rnd, m->gender, sp->ratio) : 0;
    rnd = mix(rnd);
    if (!pid) pid = make_pid(id, (rnd >> 3) % 24, m->gender, sp->ratio);
    wr32(q, pid);
    wr16(q + 0x08, m->species);
    wr32(q + 0x0C, id);
    wr32(q + 0x10, m->exp);
    q[0x14] = sp->friendship;
    q[0x15] = (pid & 1) && sp->ability2 ? sp->ability2 : sp->ability1;
    if (lang < 1 || lang > 8 || lang == 6) lang = 2;
    q[0x17] = (uint8_t)lang;
    for (i = 0; i < 4; i++) { wr16(q + 0x28 + 2 * i, m->moves[i]); q[0x30 + i] = m->pp[i]; }
    /* IVs: two numbers after a seed made from the clock (some of the Pokemon
       brought back first take two each) */
    if (year < 2000 || month < 1 || day < 1) { year = 2010; month = day = 1; }
    seed = ((rnd >> 8) & 0xFF) << 24 | ((rnd >> 16) % 24) << 16 | (uint32_t)(year - 2000);
    for (i = (int)((rnd >> 21) & 7) * 2; i > 0; i--) lcrng(&seed);
    iv = lcrng(&seed) & 0x7FFF;
    iv |= (lcrng(&seed) & 0x7FFF) << 15;
    wr32(q + 0x38, iv);
    q[0x40] = (uint8_t)(m->gender << 1);
    wr16(q + 0x46, 233);                            /* met at the Pokewalker: HG/SS's place... */
    col = lang == 7 ? 5 : lang == 8 ? 6 : lang - 1;
    for (i = 0; i < 11; i++) {
        uint16_t c = NAMES[sp->name[col] + i];
        wr16(q + 0x48 + 2 * i, c);
        if (c == 0xFFFF) break;
    }
    q[0x5F] = tr[0x1C] == 8 ? 8 : 7;                /* SoulSilver or HeartGold */
    for (i = 0; i < 16; i++) q[0x68 + i] = tr[i];
    q[0x7B] = (uint8_t)(year - 2000); q[0x7C] = (uint8_t)month; q[0x7D] = (uint8_t)day;
    wr16(q + 0x80, 233);
    q[0x83] = 4; q[0x86] = 4;                       /* Poke Ball, both places */
    q[0x84] = (uint8_t)(m->level | (tr[0x18] & 1) << 7);
    nds_encrypt(q, to);
    nds_dex4(s, m->species, m->gender, lang);
    s->dirty = 1;
    return NDS_X_OK;
}
