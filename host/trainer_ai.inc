/* Smarter trainers (Difficulty). Both games call this only for the trainer's free move choices.
 * Evaluate at most (4 moves x 3 targets)^2 pairs. No trial execution, RNG or access to the
 * player's chosen actions. Use the same move rows, battlers, chart and field as gen4.c. */
extern u8 fightOutPokemonCheckCanOutOkWazaBanme(gptr out, u16 slot, u8 reset, gptr reason);
#if COLO_XD
extern s32 fightFloor_GetFightKind(gptr floor);
extern u8 pokemonIsDarkPokemon(gptr pokemon);
extern u8 fightOutPokemon_GetFixAiWaza(gptr out);
extern u8 fightOutPokemon_GetFixAiDef(gptr out);
extern gptr fightOutPokemonCreateFightActionAttackWaza(gptr, s32, s32, s32, gptr, s32, u16, s8, u8);
#else
extern gptr fightOutPokemonCreateFightActionAttackWaza(gptr, gptr, u32, u32, gptr, u32, u32, u32, u32);
#endif

typedef struct {
    Battler foe[2], ally[2];
    int side, foes, reserves;
} AiField;

typedef struct {
    u32 move, slot, range, weather;
    gptr target;
    int damage[2], chance[2], priority, utility, harm;
    int justified, absorb_boost, heal;
    int guard, helps, status, hazard, clears, absorbed_on_retarget;
} AiChoice;

static int ai_absorbs(const Battler* a, const Battler* d, u32 type)
{
    int later = colo_mechanic(M_ABILITIES);
    switch (type) {
    case TYPE_WATER: return ignorable(a, d, AB_WATER_ABSORB) || ignorable(a, d, AB_DRY_SKIN) ||
                            (later && ignorable(a, d, AB_STORM_DRAIN_));
    case TYPE_ELECTRIC: return ignorable(a, d, AB_VOLT_ABSORB) || ignorable(a, d, AB_MOTOR_DRIVE) ||
                               (later && ignorable(a, d, AB_LIGHTNING_ROD_));
    case TYPE_FIRE: return ignorable(a, d, AB_FLASH_FIRE);
    case TYPE_GRASS: return later && ignorable(a, d, AB6_SAP_SIPPER);
    default: return 0;
    }
}

/* Estimate the high roll. The final damage and accuracy routines consume rolls, berries
 * and on-hit effects, so use just the stat, screen, weather and type steps here. */
static int ai_damage(const Battler* a, const Battler* d, int side, u32 move, u32 type, u32 power, u32 weather)
{
    if (ai_absorbs(a, d, type) || ((move_flags(move) & FLAG_SOUND) && ignorable(a, d, AB_SOUNDPROOF))) return 0;
    if (move == 138 && !has_joutai(d->out, J_SLEEP)) return 0; /* Dream Eater */
    if (move == 175 || move == 179 || move == MOVE_BRINE || move == MOVE_WRING_OUT || move == MOVE_CRUSH_GRIP)
        power = colo_gen4_move_power(a->out, d->out, move, power);
    if (move == 222) power = 70; /* Magnitude */
    if (move == 284 || move == 323) power = a->max_hp ? 150 * a->hp / a->max_hp : 1;
    if (move == MOVE_FACADE && a->status) power *= 2;
    u32 damage = base_damage(a, d, side_ptr(side), move, power, type, 1, weather), e;
#if COLO_XD
    /* XD bypasses the ordinary type chart for Shadow attacks. */
    if (shadow_move(move)) {
        if (!pokemonIsDarkPokemon(d->pokemon)) return damage * 2;
        return damage > 1 ? damage / 2 : 1;
    }
#endif
    damage = type_chart(a, d, move, type, power, damage, &e);
    if (!e) return 0;
    switch (move) {
    case 49: return 20;
    case 82: return 40;
    case 69: case 101: return a->level;
    case 162: return d->hp > 1 ? d->hp / 2 : 1;
    case 283: return d->hp > a->hp ? d->hp - a->hp : 0;
    }
    if (d->hp == d->max_hp && damage >= d->hp &&
        (d->hold == G4_ENDURE || (colo_mechanic(M_ABILITIES) && ignorable(a, d, AB_STURDY)))) return d->hp - 1;
    return damage;
}

static int ai_chance(const Battler* a, const Battler* d, u32 move, u32 weather)
{
    int rate = wazaGetStatus(0, move, 6, 0) & 255;
    if (!rate || a->ability == AB_NO_GUARD || d->ability == AB_NO_GUARD) return 100;
    if (move == 87 || move == 542 + NEW_MOVE) {
        if (weather == WEATHER_RAIN) return 100;
        if (weather == WEATHER_SUN) rate = 50;
    }
    if (move == 59 && colo_gen4_rules() && weather == WEATHER_HAIL) return 100;
    int acc = pokemonGetStatus(a->out, 0, 0xEB, 0) & 255;
    int eva = pokemonGetStatus(d->out, 0, 0xEC, 0) & 255;
    int stage = clamp_stage(acc - eva);
    rate = stage > 0 ? rate * (3 + stage) / 3 : rate * 3 / (3 - stage);
    if (a->ability == AB_COMPOUND_EYES) rate = rate * 13 / 10;
    return rate > 100 ? 100 : rate;
}

static int ai_spikes(int side)
{
    gptr s = side_ptr(side);
    return fightSideIsJoutaiDataId(s, J_SPIKES) == 1 ? fightSideGetCountAsJoutaiDataId(s, J_SPIKES) & 255 : 0;
}

static int ai_hazards(int side)
{
    return ai_spikes(side) + g4.toxic_spikes[side] + g4.stealth_rock[side] + g6.sticky_web[side];
}

/* Value in points of a foe's HP bar. A failed but legal move stays below even a weak
 * attack, but above knocking out a partner when the moveset leaves no good play.
 * A heal at full HP might still work after an incoming hit. Don't let slot
 * order break a tie in favor of a pointless boost or healing an opponent. */
enum { AI_FAIL = -300, AI_NO_BOOST = -400, AI_ABSORBED = -500, AI_WASTE = -700,
       AI_LOCKED = -900, AI_SKIP_PAIR = -100000, AI_TRICK_ROOM = 433 + NEW_MOVE };

/* Protect, Detect and the later shields share their consecutive-use penalty. */
static int ai_guard(u32 move)
{
    return move == 182 || move == 197 || g6_shield(g6_national(move));
}

/* Count the speed matchups gained by toggling Trick Room. Reversing a room
 * that's about to expire buys no turns. Don't trigger Quick Claw or record
 * held items for Unburden while considering a move. */
static int ai_trick_room(const AiField* f)
{
    if (g4.trick_room == 1) return AI_WASTE;
    u32 foe_speed[2];
    for (int j = 0; j < f->foes; j++)
        foe_speed[j] = effective_speed(f->foe[j].out, &f->foe[j], 0);
    int gain = 0;
    for (int i = 0; i < 2; i++) {
        const Battler* ally = &f->ally[i];
        if (!ally->out) continue;
        u32 speed = effective_speed(ally->out, ally, 0);
        for (int j = 0; j < f->foes; j++)
            gain += (speed < foe_speed[j]) - (speed > foe_speed[j]);
    }
    if (g4.trick_room) gain = -gain;
    return gain > 0 ? 42 + 6 * gain : AI_WASTE;
}

/* Weather is worth a setup turn when our active moves and abilities profit.
 * Count visible opposing weather abilities too, without inspecting their moves. */
static int ai_weather_ability(const Battler* b, u32 weather)
{
    u32 ab = b->ability;
    if (weather == WEATHER_RAIN) {
        if (ab == AB_SWIFT_SWIM) return 28;
        if (ab == AB_RAIN_DISH || ab == AB_DRY_SKIN || ab == AB_HYDRATION) return 15;
    } else if (weather == WEATHER_SUN) {
        if (ab == AB_CHLOROPHYLL || ab == AB_SOLAR_POWER || ab == AB_FLOWER_GIFT) return 28;
        if (ab == AB_DRY_SKIN) return -20;
    } else if (weather == WEATHER_HAIL) {
        if (ab == AB7_SLUSH_RUSH || ab == AB_ICE_BODY || ab == AB_SNOW_CLOAK) return 20;
        if (!has_type(b, TYPE_ICE) && ab != AB_MAGIC_GUARD) return -8;
    } else if (weather == WEATHER_SANDSTORM) {
        if (ab == AB6_SAND_RUSH || ab == AB6_SAND_FORCE || ab == AB_SAND_VEIL) return 20;
        if (has_type(b, TYPE_ROCK) && colo_gen4_rules()) return 12;
        if (!has_type(b, TYPE_ROCK) && !has_type(b, TYPE_STEEL) && !has_type(b, TYPE_GROUND) && ab != AB_MAGIC_GUARD) return -8;
    }
    return 0;
}

static int ai_weather_value(const AiField* f, u32 weather)
{
    if (!weather) return 0;
    int value = 0;
    for (int i = 0; i < f->foes; i++) value -= ai_weather_ability(&f->foe[i], weather);
    for (int i = 0; i < 2; i++) {
        const Battler* b = &f->ally[i];
        if (!b->out) continue;
        value += ai_weather_ability(b, weather);
        int benefit = 0, cost = 0;
        for (int k = 0; k < 4; k++) {
            u32 m = pokemonGetStatus(b->pokemon, 0, 0x7F, k) & 0xFFFF;
            if (!m || status_move(m) || !(pokemonGetStatus(b->pokemon, 0, 0x80, k) & 255)) continue;
            u32 type = wazaGetStatus(0, m, 3, 0) & 255;
            if ((weather == WEATHER_RAIN && type == TYPE_WATER) || (weather == WEATHER_SUN && type == TYPE_FIRE))
                benefit = benefit > 22 ? benefit : 22;
            if ((weather == WEATHER_RAIN && type == TYPE_FIRE) || (weather == WEATHER_SUN && type == TYPE_WATER)) cost = 18;
            if ((weather == WEATHER_RAIN && (m == 87 || m == 542 + NEW_MOVE)) ||
                (weather == WEATHER_SUN && m == MOVE_SOLAR_BEAM) ||
                (weather == WEATHER_HAIL && m == 59 && colo_gen4_rules())) benefit = 40;
        }
        value += benefit - cost;
    }
    return value;
}

static int ai_weather(const AiField* f, AiChoice* c)
{
    u32 now = weather_now();
    u32 w = c->move == 201 ? WEATHER_SANDSTORM : c->move == 240 ? WEATHER_RAIN :
            c->move == 241 ? WEATHER_SUN : WEATHER_HAIL;
    if (now == w || fightFloorCheckFightOutPokemonPtrAryPokemonTokuseiDataId(0, AB_CLOUD_NINE, 0, 0) ||
        fightFloorCheckFightOutPokemonPtrAryPokemonTokuseiDataId(0, AB_AIR_LOCK, 0, 0)) return AI_FAIL;
    int gain = ai_weather_value(f, w) - ai_weather_value(f, now);
    if (gain <= 0) return AI_FAIL;
    c->weather = w;
    return 18 + (gain > 60 ? 60 : gain);
}

static int ai_has_attack(const Battler* b, u32 category)
{
    for (int k = 0; k < 4; k++) {
        u32 m = pokemonGetStatus(b->pokemon, 0, 0x7F, k) & 0xFFFF;
        if (!m || status_move(m) || !(pokemonGetStatus(b->pokemon, 0, 0x80, k) & 255)) continue;
        if ((colo_move_category(m, wazaGetStatus(0, m, 3, 0) & 255) & 255) == category) return 1;
    }
    return 0;
}

static int ai_swappable(const Battler* b)
{
    return b->ability && b->ability != AB_WONDER_GUARD && b->ability != AB_MULTITYPE &&
           !griseous(b->out) && !g6_ability_flag(b->ability, G6AF_NO_SKILL_SWAP);
}

static int ai_power_ability(u32 ab) { return ab == AB_HUGE_POWER || ab == AB_PURE_POWER; }
static int ai_hindrance(u32 ab) { return ab == AB_TRUANT || ab == AB_SLOW_START; }

/* Skill Swap can target our partner, which ordinary damaging moves never do.
 * Don't trade back after freeing a teammate from Truant or passing it power. */
static int ai_swap(const AiField* f, int who, AiChoice* c)
{
    const Battler* a = &f->ally[who], *b = &f->ally[1 - who];
    if (!ai_swappable(a)) return AI_FAIL;
    if (b->out && ai_swappable(b) && !substitute(b->out) && !ai_hindrance(a->ability) &&
        (ai_hindrance(b->ability) || (ai_power_ability(a->ability) && !ai_power_ability(b->ability) &&
         b->atk > a->atk && ai_has_attack(b, PHYSICAL)))) {
        c->target = b->out;
        return ai_hindrance(b->ability) ? 90 : 55;
    }
    int best = AI_FAIL;
    for (int j = 0; j < f->foes; j++) {
        const Battler* d = &f->foe[j];
        if (!ai_swappable(d) || substitute(d->out) || ai_hindrance(d->ability) || d->ability == a->ability) continue;
        int value = ai_hindrance(a->ability) ? 75 :
                    ai_power_ability(d->ability) && !ai_power_ability(a->ability) ? 50 : AI_FAIL;
        if (value > best) { best = value; c->target = d->out; }
    }
    return best;
}

static int ai_support(const AiField* f, const Battler* a, const Battler* d, AiChoice* c)
{
    int own = f->side, foe = 1 - own;
    u32 m = c->move, n = g6_national(m);
    u32 last = pokemonGetStatus(a->out, 0, 0xF0, 0) & 0xFFFF;
    int effect = 0;
    if (m == AI_TRICK_ROOM) return ai_trick_room(f);
    if (ai_guard(m)) {
        if (ai_guard(last)) return AI_WASTE;
        c->guard = 1;
        return 1;
    }
    switch (n) {
    case MOVE_SPIKES: case 390: case 446: case 564: /* Spikes, Toxic Spikes, Stealth Rock, Sticky Web */
        c->hazard = 1;
        if (!f->reserves || (n == MOVE_SPIKES && ai_spikes(foe) >= 3) ||
            (n == 390 && g4.toxic_spikes[foe] >= 2) || (n == 446 && g4.stealth_rock[foe]) ||
            (n == 564 && g6.sticky_web[foe])) return AI_FAIL;
        return n == 446 ? 42 : 31;
    case 432: /* Defog clears the target side, and only under later rules our own too. */
        c->clears = 1;
        if (ai_hazards(foe)) return AI_FAIL;
        if ((colo_mechanic(M_MOVES) && ai_hazards(own)) || fightSideIsJoutaiDataId(side_ptr(foe), J_REFLECT) ||
            fightSideIsJoutaiDataId(side_ptr(foe), J_LIGHT_SCREEN)) return 45;
        return (pokemonGetStatus(d->out, 0, 0xEC, 0) & 255) > 6 ? 20 : AI_FAIL;
    case 47: case 79: case 95: case 142: case 147: case 281: case 320: case 464: effect = 1; break;
    case 77: case 92: case 139: effect = 2; break;
    case MOVE_WILL_O_WISP: effect = 3; break;
    case 78: case 86: case 137: effect = 5; break;
    case 48: case 109: case 186: case 207: case 260: effect = 7; break;
    case 105: case 135: case 208: case 234: case 235: case 236: case 303: case 355: case 456:
        return a->hp * 2 <= a->max_hp ? 51 : a->hp * 4 <= a->max_hp * 3 ? 24 : AI_FAIL;
    case 270: c->helps = 1; return 0; /* Helping Hand */
    case MOVE_REFLECT: case MOVE_LIGHT_SCREEN: case MOVE_SAFEGUARD:
        return fightSideIsJoutaiDataId(side_ptr(own), n == MOVE_REFLECT ? J_REFLECT :
                n == MOVE_LIGHT_SCREEN ? J_LIGHT_SCREEN : J_SAFEGUARD) ? AI_FAIL : 34;
    case 366: return g4.tailwind[own] ? AI_FAIL : 40;
    case 201: case 240: case 241: case 258: return ai_weather(f, c);
    case 14: case 349: case 347: case 417: { /* Swords/Dragon Dance, Calm Mind, Nasty Plot */
        int physical = n == 14 || n == 349;
        if ((physical ? a->stage_atk : a->stage_spa) >= 2 || !ai_has_attack(a, physical ? PHYSICAL : SPECIAL))
            return AI_FAIL;
        return a->hp * 2 > a->max_hp ? 36 : 8;
    }
    case 150: return AI_FAIL; /* Splash */
    default: return last == m ? 0 : 12;
    }
    if (substitute(d->out) || fightSideIsJoutaiDataId(side_ptr(foe), J_SAFEGUARD)) return AI_FAIL;
    if (effect == 7) return has_joutai(d->out, J_CONFUSION) || ignorable(a, d, AB_OWN_TEMPO_6) ? AI_FAIL : 25;
    if (n == 281 && last == m) return AI_FAIL; /* Yawn is still pending */
    c->status = 1;
    if (d->status || ((n == 77 || n == 78 || n == 79 || n == 147) && g6_powder_immune(d->out))) return AI_FAIL;
    u32 ability = g6_status_ability(d->out, effect, breaks_mold(a->ability) ? 0 : d->ability);
    if (effect == 1 && (ability == AB_INSOMNIA || ability == AB_VITAL_SPIRIT)) return AI_FAIL;
    if (effect == 2 && (ability == AB_IMMUNITY || has_type(d, TYPE_POISON) || has_type(d, TYPE_STEEL))) return AI_FAIL;
    if (effect == 3 && (ability == AB_WATER_VEIL || has_type(d, TYPE_FIRE) || ai_absorbs(a, d, TYPE_FIRE))) return AI_FAIL;
    if (effect == 5 && (ability == AB_LIMBER || (colo_gen6_electric_paralysis() && has_type(d, TYPE_ELECTRIC)) ||
        (n == 86 && (has_type(d, TYPE_GROUND) || ai_absorbs(a, d, TYPE_ELECTRIC))))) return AI_FAIL;
    return (effect == 1 ? 70 : effect == 3 && d->atk > d->spa ? 55 : 38) * ai_chance(a, d, m, weather_now()) / 100;
}

/* Use a fresh, useful move to make progress toward Last Resort when
 * otherwise competitive. A trainer's automatic Z-Move has its own script. */
static int ai_needs_setup(const Battler* a)
{
    for (int i = 0; i < 4; i++) {
        if ((pokemonGetStatus(a->pokemon, 0, 0x7F, i) & 0xFFFF) != MOVE_LAST_RESORT ||
            !(pokemonGetStatus(a->pokemon, 0, 0x80, i) & 255)) continue;
        return !last_resort_ready(a->out) && !(g6z_can(a->out) && g6z_of(a->out, MOVE_LAST_RESORT));
    }
    return 0;
}

/* Beat Up is the only deliberate damaging ally target. Budget every eligible
 * party member's hit and leave a wide margin for rolls and incoming damage. */
extern u8 pokemonIsJoutaiNormal(gptr pokemon);
static int ai_beat_up(const AiField* f, int who, int* cost)
{
    const Battler* a = &f->ally[who], *d = &f->ally[1 - who];
    if (!d->out || !colo_gen4_rules() || !colo_mechanic(M_MOVES) || !colo_mechanic(M_ABILITIES) ||
        !ignorable(a, d, AB6_JUSTIFIED) || a->ability == AB_NORMALIZE || substitute(d->out) ||
        d->stage_atk > 0 || d->hp * 4 < d->max_hp * 3 || d->status ||
        (g6z_can(a->out) && g6z_of(a->out, 251))) return 0;
    gptr trainer = fightFloorGetFightOutPokemonPtrToFightTrainerPtr(0, a->out);
    if (!trainer) return 0;
    int hits = 0, damage = 0;
    for (int i = 0; i < 6; i++) {
        gptr fp = fightTrainerGetStatus(trainer, 0, 0x45, i);
        gptr p = fp && (fightPokemonCheckFightOut(fp) & 255) ? fightPokemonGetPokemonPtr(fp) : 0;
        if (!p || !colo_gen6_beat_up_member_ok(a->out, p, pokemonIsJoutaiNormal(p) == 1)) continue;
        u32 species = pokemonGetStatus(p, 0, 0x6E, 0) & 0xFFFF;
        u32 power = 5 + (pokemonGetStatus(0, species, 4, 0) & 0xFFFF) / 10;
        damage += ai_damage(a, d, f->side, 251, TYPE_DARK, power, weather_now());
        hits++;
    }
    if (!damage || damage * 4 > d->hp) return 0;
    *cost = damage * 100 / d->hp;
    return hits;
}

static void ai_partner_absorb(const Battler* a, const Battler* d, u32 type, AiChoice* c)
{
    if (!ai_absorbs(a, d, type) || (g6z_can(a->out) && g6z_of(a->out, c->move))) return;
    if ((type == TYPE_WATER && (d->ability == AB_WATER_ABSORB || d->ability == AB_DRY_SKIN)) ||
        (type == TYPE_ELECTRIC && d->ability == AB_VOLT_ABSORB)) {
        int missing = (d->max_hp - d->hp) * 100 / d->max_hp;
        c->heal = missing < 25 ? missing : 25;
    }
    if (((type == TYPE_WATER && d->ability == AB_STORM_DRAIN_) ||
         (type == TYPE_ELECTRIC && d->ability == AB_LIGHTNING_ROD_)) && d->stage_spa < 6)
        c->absorb_boost = 1;
}

static int ai_choices(const AiField* f, int who, AiChoice* list)
{
    const Battler* a = &f->ally[who], *partner = &f->ally[1 - who];
    int count = 0;
#if COLO_XD
    u8 fixed = fightOutPokemon_GetFixAiWaza(a->out);
    if ((fixed && fixed != 6) || fightOutPokemon_GetFixAiDef(a->out)) return 0;
#endif
    int setup = ai_needs_setup(a);
    const Volatile* history = setup ? vol(a->out) : NULL;
    for (int k = 0; k < 4; k++) {
        u32 m = pokemonGetStatus(a->pokemon, 0, 0x7F, k) & 0xFFFF;
        if (!m || m == 355 || m == 354 + NEW_MOVE || fightOutPokemonCheckCanOutOkWazaBanme(a->out, k, 0, 0)) continue;
        u32 range = wazaGetStatus(0, m, 5, 0) & 255;
        if (m == MOVE_LAST_RESORT && setup) {
            /* Still submit a legal action if this is the only move left. */
            list[count++] = (AiChoice){ .move = m, .slot = k, .target = f->foe[0].out, .utility = AI_LOCKED };
            continue;
        }
        if (m == 251) {
            int cost = 0, hits = ai_beat_up(f, who, &cost);
            if (hits) list[count++] = (AiChoice){ .move = m, .slot = k, .target = partner->out,
                .justified = hits, .utility = -cost, .priority = (s8)g6_priority(a->out, m) + g6_priority_bonus(a->out, m) };
        }
        if (m == 285) {
            AiChoice* c = &list[count++];
            *c = (AiChoice){ .move = m, .slot = k, .target = f->foe[0].out };
            c->utility = ai_swap(f, who, c);
            continue;
        }
        u32 power = wazaGetStatus(0, m, 7, 0) & 0xFFFF;
        u32 type = a->ability == AB_NORMALIZE ? TYPE_NORMAL : wazaGetStatus(0, m, 3, 0) & 255;
        int spread = range == 4 || range == 6;
        int random_target = range == 3 || (COLO_XD && range == 2);
        for (int i = 0; i < (range == 0 ? f->foes : 1); i++) {
            AiChoice* c = &list[count++];
            *c = (AiChoice){ .move = m, .slot = k, .range = range, .target = f->foe[i].out };
            /* The engine counts down Fake Out eligibility on entry. Once it
             * expires, prefer even a harmless fallback over trying it again. */
            if (m == 252 && !(pokemonGetStatus(a->out, 0, 0xED, 0) & 0xFFFF)) {
                c->utility = AI_WASTE;
                continue;
            }
            c->priority = (s8)g6_priority(a->out, m) + g6_priority_bonus(a->out, m);
            if (!power) {
                c->utility = ai_support(f, a, &f->foe[i], c);
                continue;
            }
            for (int j = 0; j < f->foes; j++) {
                if (!spread && !random_target && j != i) continue;
                const Battler* d = &f->foe[j];
                c->damage[j] = ai_damage(a, d, 1 - f->side, m, type, power, weather_now());
                c->chance[j] = ai_chance(a, d, m, weather_now()) / (random_target ? f->foes : 1);
            }
            if (range == 6 && partner->out) {
                c->harm = ai_damage(a, partner, f->side, m, type, power, weather_now());
                if (!c->harm) ai_partner_absorb(a, partner, type, c);
            }
            if (!range && f->foes == 2)
                c->absorbed_on_retarget = ai_absorbs(a, &f->foe[1 - i], type);
            if (!c->damage[0] && !c->damage[1]) {
                int absorbed = ai_absorbs(a, &f->foe[i], type) ||
                    ((spread || random_target) && f->foes == 2 && ai_absorbs(a, &f->foe[1], type));
                c->utility = absorbed ? AI_ABSORBED : AI_FAIL;
            } else if (m == 120 || m == 153) c->utility = -150; /* Self-Destruct and Explosion */
            else if (m == 252 && !ignorable(a, &f->foe[i], 39 /* Inner Focus */)) c->utility = 48;
            else if (m == 76 && weather_now() != WEATHER_SUN) c->utility = -80;
            else if (m == 63 || m == 307 || m == 308 || m == 338 || (move_flags(m) & FLAG_RECOIL)) c->utility = -12;
        }
    }
    if (history) for (int i = 0; i < count; i++) {
        AiChoice* c = &list[i];
        if (c->utility < 0 || c->helps || c->justified) continue;
        int used = 0;
        for (int j = 0; j < history->last_resort_count; j++) used |= history->last_resort_moves[j] == c->move;
        /* Give the final prerequisite more weight as Last Resort gets
         * closer, without passing up a reliable knockout to set it up. */
        if (!used) c->utility += 12 + 6 * history->last_resort_count;
    }
    return count;
}

/* Score each foe once, including the case where neither partner alone can finish it.
 * An accurate KO beats chip damage on two foes. Credit priority only on a hit that
 * can finish the target, and don't count a damaging spread move as safe on a miss. */
static int ai_hit_value(int damage, int hp)
{
    if (!damage) return 0;
    int expected = damage * 92 / 100;
    if (damage * 85 / 100 >= hp) return 300;
    if (damage >= hp) return 100 + (damage - hp + 1) * 160 / (damage - damage * 85 / 100 + 1);
    return expected * 100 / hp;
}

/* Equal speeds leave the order uncertain. Never roll a tie during planning. */
static int ai_before(const AiField* f, int who, const AiChoice* first, const AiChoice* second)
{
    if (first->priority != second->priority) return first->priority > second->priority;
    const Battler* a = &f->ally[who], *b = &f->ally[1 - who];
    u32 sa = effective_speed(a->out, a, 0), sb = effective_speed(b->out, b, 0);
    return g4.trick_room ? sa < sb : sa > sb;
}

/* Only credit same-turn weather when the setter is expected to act first.
 * Recalculate damage and accuracy on a copy, without changing the field. */
static void ai_after_weather(const AiField* f, int who, const AiChoice* setter, AiChoice* hit)
{
    if (!(hit->damage[0] || hit->damage[1]) || !ai_before(f, 1 - who, setter, hit)) return;
    const Battler* a = &f->ally[who];
    u32 m = hit->move, w = setter->weather;
    u32 power = wazaGetStatus(0, m, 7, 0) & 0xFFFF;
    u32 type = a->ability == AB_NORMALIZE ? TYPE_NORMAL : wazaGetStatus(0, m, 3, 0) & 255;
    int random_target = hit->range == 3 || (COLO_XD && hit->range == 2);
    for (int j = 0; j < f->foes; j++) {
        if (!hit->damage[j]) continue;
        hit->damage[j] = ai_damage(a, &f->foe[j], 1 - f->side, m, type, power, w);
        hit->chance[j] = ai_chance(a, &f->foe[j], m, w) / (random_target ? f->foes : 1);
    }
    if (m == MOVE_SOLAR_BEAM) hit->utility = w == WEATHER_SUN ? 0 : -80;
}

/* A safe spread move must stay safe if Skill Swap goes first, e.g. when
 * Gengar gives Levitate to Slaking before Slaking uses Earthquake. */
static int ai_swap_exposes(const AiField* f, int who, const AiChoice* swap, const AiChoice* hit)
{
    if (swap->move != 285 || swap->utility <= 0 || hit->range != 6 || hit->harm) return 0;
    Battler caster = f->ally[who], partner = f->ally[1 - who];
    if (swap->target == partner.out) {
        partner.ability = caster.ability;
        caster.ability = f->ally[1 - who].ability;
    } else {
        caster.ability = raw_ability(swap->target);
    }
    u32 type = partner.ability == AB_NORMALIZE ? TYPE_NORMAL : wazaGetStatus(0, hit->move, 3, 0) & 255;
    u32 power = wazaGetStatus(0, hit->move, 7, 0) & 0xFFFF;
    return ai_damage(&partner, &caster, f->side, hit->move, type, power, weather_now()) > 0;
}

/* A charging turn cannot claim a KO or use a partner's power boost. */
static int ai_hits_now(const Battler* user, const AiChoice* hit)
{
    if (hit->move == 248 || hit->move == 353) return 0; /* Future Sight, Doom Desire */
    return !two_turn_charging(user->out, hit->move, wazaGetStatus(0, hit->move, 9, 0) & 0xFFFF);
}

/* Helping Hand multiplies power. A status move, an ineffective hit or
 * fixed damage (e.g. Seismic Toss) gets nothing from the boost. */
static int ai_can_help(const Battler* user, const AiChoice* hit)
{
    if (!(hit->damage[0] && hit->chance[0]) && !(hit->damage[1] && hit->chance[1])) return 0;
    switch (hit->move) {
    case 49: case 69: case 82: case 101: case 162: case 283: return 0;
    default: return ai_hits_now(user, hit);
    }
}

/* Evaluate an ally boost only when it will benefit this turn's attack.
 * Re-score the partner on a copy, leaving the real stats untouched. */
static int ai_after_boost(const AiField* f, int who, const AiChoice* setup, AiChoice* hit)
{
    Battler user = f->ally[who];
    if (!ai_can_help(&user, hit) || !ai_before(f, 1 - who, setup, hit) || hit->harm) return 0;
    u32 move = hit->move;
    u32 type = user.ability == AB_NORMALIZE ? TYPE_NORMAL : wazaGetStatus(0, move, 3, 0) & 255;
    if ((colo_move_category(move, type) & 255) != (setup->justified ? PHYSICAL : SPECIAL)) return 0;
    if (setup->justified) user.stage_atk = clamp_stage(user.stage_atk + setup->justified);
    else user.stage_spa = clamp_stage(user.stage_spa + 1);
    u32 power = wazaGetStatus(0, move, 7, 0) & 0xFFFF;
    int gain = 0;
    for (int i = 0; i < f->foes; i++) {
        if (!hit->damage[i]) continue;
        int before = ai_hit_value(hit->damage[i], f->foe[i].hp);
        hit->damage[i] = ai_damage(&user, &f->foe[i], 1 - f->side, move, type, power, weather_now());
        gain |= ai_hit_value(hit->damage[i], f->foe[i].hp) > before;
    }
    return gain;
}

static int ai_pair(const AiField* f, const AiChoice* a, const AiChoice* b)
{
    AiChoice hit;
    if (a->weather) { hit = *b; ai_after_weather(f, 1, a, &hit); b = &hit; }
    else if (b->weather) { hit = *a; ai_after_weather(f, 0, b, &hit); a = &hit; }
    /* Only one partner can go first. A spread attack is useful on its
     * own, but never aim Beat Up at an ally without a payoff this turn. */
    if (a->justified || a->absorb_boost || b->justified || b->absorb_boost) {
        int first = ai_before(f, 0, a, b) ? 0 : 1;
        const AiChoice* setup = first ? b : a;
        AiChoice boosted = first ? *a : *b;
        if ((setup->justified || setup->absorb_boost) && ai_after_boost(f, 1 - first, setup, &boosted)) {
            hit = boosted;
            if (first) a = &hit; else b = &hit;
        } else if (a->justified || b->justified) return AI_SKIP_PAIR;
    }
    int score = a->utility + b->utility;
    if (!b->guard && b->move != 285) score += a->heal;
    if (!a->guard && a->move != 285) score += b->heal;
    if ((a->weather && b->weather) || (a->move == 285 && b->move == 285)) score += AI_WASTE;
    if (ai_swap_exposes(f, 0, a, b) || ai_swap_exposes(f, 1, b, a)) score -= 1000;
    if (a->harm && !b->guard) score -= 1000 + ai_hit_value(a->harm, f->ally[1].hp);
    if (b->harm && !a->guard) score -= 1000 + ai_hit_value(b->harm, f->ally[0].hp);
    int boost_a = b->helps && ai_can_help(&f->ally[0], a);
    int boost_b = a->helps && ai_can_help(&f->ally[1], b);
    if (a->helps && !boost_b) score += AI_NO_BOOST;
    if (b->helps && !boost_a) score += AI_NO_BOOST;
    if ((a->hazard && b->clears) || (b->hazard && a->clears) ||
        (a->status && b->status && a->target == b->target) ||
        (a->move == b->move && (a->hazard || a->clears || (a->range && !a->chance[0] && !a->chance[1]))))
        score += AI_FAIL;
    for (int j = 0; j < f->foes; j++) {
        int hp = f->foe[j].hp;
        int x = a->damage[j], y = b->damage[j], p = a->chance[j], q = b->chance[j];
        if (boost_a) x = x * 3 / 2;
        if (boost_b) y = y * 3 / 2;
        int left = ai_hit_value(x, hp), right = ai_hit_value(y, hp);
        /* After a faster partner's reliable KO a single-target attack
         * goes to the surviving foe. Don't send Scald into Water Absorb. */
        if (x && y && ((a->absorbed_on_retarget && right == 300 && q == 100 && ai_before(f, 1, b, a)) ||
                       (b->absorbed_on_retarget && left == 300 && p == 100 && ai_before(f, 0, a, b))) &&
            ai_hits_now(&f->ally[0], a) && ai_hits_now(&f->ally[1], b))
            score += AI_ABSORBED;
        score += (left * p * (100 - q) + right * q * (100 - p) + ai_hit_value(x + y, hp) * p * q) / 10000;
        if (left == 300 && a->priority > 0) score += 8;
        if (right == 300 && b->priority > 0) score += 8;
        if ((left == 300 && b->status && b->target == f->foe[j].out) ||
            (right == 300 && a->status && a->target == f->foe[j].out)) score -= 80;
    }
    return score;
}

/* A selected target for an ordinary move. For self, field, random and spread moves
 * let the game resolve the target exactly once, after choosing the pair. */
static void ai_play(gptr out, u32 fight_type, const AiChoice* c)
{
    gptr aim = c->target;
    if (c->range || c->move == 174 /* Curse */)
        aim = select_target(out, c->move, fight_type, 0, 1, 0, -1);
    u32 target = fightTargetGetTragetPtrToRelativeHostSideFightTargetId(aim ? aim : c->target, fight_type);
    if (getenv("COLO_TRAINER_LOG"))
        colo_log("trainer AI: species %u move %u slot %u target %u damage %d/%d partner %d\n",
                 figthOutPokemonGetPokemonDataId(out), c->move, c->slot, target, c->damage[0], c->damage[1], c->harm);
    fightOutPokemonCreateFightActionAttackWaza(out, 0, 0x13, 0, COLO_XD ? 0x80413B98u : 0x80375CA8u,
                                             c->move, target, c->slot, 0);
}

int colo_trainer_plans(void)
{
    const char* enabled = getenv("COLO_SMART_TRAINERS");
    if (!enabled || strcmp(enabled, "1")) return 0;
#if COLO_XD
    /* Wild encounters, Battle Bingo and the virtual battles (including Battle CDs). */
    int kind = fightFloor_GetFightKind(0);
    if (kind >= 12 && kind <= 15) return 0;
#endif
    return 1;
}

int colo_trainer_moves(gptr trainer, u32 fight_type, gptr first, gptr second)
{
    if (!trainer || !first || !colo_trainer_plans()) return 0;
    /* The native lists may be sorted by Speed or ties broken at random.
     * Resolve equal scores by position on the field in both games. */
    if (second && fightTrainerGetValidFightOutPokemonPtr(trainer, 0) == second) {
        gptr tmp = first; first = second; second = tmp;
    }
    AiField f = { .side = side_of_out(first) };
    if (f.side < 0) return 0;
    for (int i = 0; i < 8; i++) {
        gptr out = out_slot(i);
        if (!out || !(fightOutPokemonCheckFightOut(out) & 255) || !alive(out)) continue;
        int side = side_of_out(out);
        if (side < 0) continue;
        if (side == f.side) read_battler(out, &f.ally[out != first]);
        else {
            if (f.foes == 2) return 0;
            read_battler(out, &f.foe[f.foes++]);
            f.reserves |= has_next(out);
        }
    }
    if (!f.foes || !f.ally[0].out || (second && f.ally[1].out != second)) return 0;
    if (f.foes == 2 && fightTargetGetTragetPtrToRelativeHostSideFightTargetId(f.foe[0].out, fight_type) >
                       fightTargetGetTragetPtrToRelativeHostSideFightTargetId(f.foe[1].out, fight_type)) {
        Battler tmp = f.foe[0]; f.foe[0] = f.foe[1]; f.foe[1] = tmp;
    }
    AiChoice left[12], right[12] = {0};
    int n = ai_choices(&f, 0, left), m = second ? ai_choices(&f, 1, right) : 1;
    if (!n || !m) return 0;
    int best = AI_SKIP_PAIR, x = 0, y = 0;
    for (int i = 0; i < n; i++) for (int j = 0; j < m; j++) {
        /* Two setters in the same turn undo each other. Keep a legal
         * fallback when both are locked into Trick Room. */
        if (left[i].move == AI_TRICK_ROOM && right[j].move == AI_TRICK_ROOM) continue;
        int score = ai_pair(&f, &left[i], &right[j]);
        if (score > best) { best = score; x = i; y = j; }
    }
    ai_play(first, fight_type, &left[x]);
    if (second) ai_play(second, fight_type, &right[y]);
    return 1;
}
