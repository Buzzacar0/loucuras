// Loucuras: 5 modos malucos para GTA VI (Xbox 1.0.2.1), addon do Kerosene.
//  1. Pilotar OVNI    - um helicoptero invisivel com o disco voador do jogo preso nele; bombardeio de raios opcional.
//  2. Lanca-Chamas    - ao atirar, sai fogo na direcao da mira.
//  3. C4 Instantaneo  - onde o tiro pega, explode na hora (C4, dinamite gigante, raio, fogos, caminhao-tanque...).
//  4. Raio De Abducao - atire em pessoas ou carros: eles sobem para o ceu (e podem explodir la em cima).
//  5. Chuva De Meteoros - explosoes e raios caindo do ceu em volta de voce.
// Mira: mesmo raio da camera que o Kerosene usa (START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE, conferido no jogo).
// Tipos de explosao: DurtyFree/gta-vi-data-dumps explosions.json (1.0.2.1).
#define NOMINMAX
#include "kerosene_addon.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

#include "natives.h"

namespace {
const KeroseneApiV1* g_api = nullptr;
double g_now = 0;

// ---- utilidades ------------------------------------------------------------------------------------------------
uint64_t rotl64(uint64_t x, int r) { return (x << r) | (x >> (64 - r)); }
uint64_t fmix64(uint64_t k) {
    k ^= k >> 33; k *= 0xff51afd7ed558ccdull; k ^= k >> 33; k *= 0xc4ceb9fe1a85ec53ull; k ^= k >> 33;
    return k;
}
// Chave de modelo do jogo: MurmurHash3 x64_128 (seed 0) do nome em minusculas, 64 bits de baixo.
uint64_t modelKey(const char* name) {
    std::string s(name);
    for (char& ch : s) ch = char(tolower((unsigned char)ch));
    const uint8_t* d = reinterpret_cast<const uint8_t*>(s.data());
    const size_t len = s.size(), nb = len / 16;
    uint64_t h1 = 0, h2 = 0;
    const uint64_t c1 = 0x87c37b91114253d5ull, c2 = 0x4cf5ad432745937full;
    for (size_t i = 0; i < nb; i++) {
        uint64_t k1, k2;
        memcpy(&k1, d + i * 16, 8);
        memcpy(&k2, d + i * 16 + 8, 8);
        k1 *= c1; k1 = rotl64(k1, 31); k1 *= c2; h1 ^= k1;
        h1 = rotl64(h1, 27); h1 += h2; h1 = h1 * 5 + 0x52dce729;
        k2 *= c2; k2 = rotl64(k2, 33); k2 *= c1; h2 ^= k2;
        h2 = rotl64(h2, 31); h2 += h1; h2 = h2 * 5 + 0x38495ab5;
    }
    const uint8_t* t = d + nb * 16;
    const size_t rem = len & 15;
    uint64_t k1 = 0, k2 = 0;
    for (size_t i = rem; i > 8; i--) k2 ^= uint64_t(t[i - 1]) << ((i - 9) * 8);
    if (rem > 8) { k2 *= c2; k2 = rotl64(k2, 33); k2 *= c1; h2 ^= k2; }
    for (size_t i = rem < 8 ? rem : 8; i > 0; i--) k1 ^= uint64_t(t[i - 1]) << ((i - 1) * 8);
    if (rem > 0) { k1 *= c1; k1 = rotl64(k1, 31); k1 *= c2; h1 ^= k1; }
    h1 ^= len; h2 ^= len;
    h1 += h2; h2 += h1;
    h1 = fmix64(h1); h2 = fmix64(h2);
    return h1 + h2;
}

Vector3 vec(float x, float y, float z) { return Vector3{x, y, z, 0.f}; }
Ped me() { return PLAYER::PLAYER_PED_ID(); }
Vector3 pos(Entity e) { return ENTITY::GET_ENTITY_COORDS(e, TRUE); }
// Altura do chao abaixo de um ponto (como o Kerosene faz: GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD).
bool groundZ(Vector3 at, float* z) {
    alignas(16) float found[4] = {}, normal[4] = {};
    if (!MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(at, reinterpret_cast<Any>(found), reinterpret_cast<Any>(normal))) return false;
    *z = found[0];
    return true;
}
float dist2(Vector3 a, Vector3 b) { const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z; return x * x + y * y + z * z; }
float frand(float a, float b) { return a + (b - a) * float(rand()) / float(RAND_MAX); }
void note(const char* t) { g_api->notify(g_api->context, t); }
void logf(const char* t) { g_api->log(g_api->context, KEROSENE_LOG_INFO, t); }
void boom(Vector3 at, int type, float scale, bool sound = true) { FIRE::ADD_EXPLOSION(at, type, scale, sound ? TRUE : FALSE, FALSE, 1.0f); }
void deleteEntity(Entity e) {
    if (!e.valid() || !ENTITY::DOES_ENTITY_EXIST(e)) return;
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(e, TRUE, TRUE);
    alignas(16) Entity cell = e;
    ENTITY::DELETE_ENTITY(Any(reinterpret_cast<uintptr_t>(&cell)));
}

// Direcao da camera. A rotacao pode vir em graus ou radianos: usa a que aponta para o personagem.
Vector3 dirFrom(Vector3 r, float k) {
    const float px = r.x * k, yz = r.z * k;
    return vec(-sinf(yz) * cosf(px), cosf(yz) * cosf(px), sinf(px));
}
int g_degVotes = 0, g_radVotes = 0;
Vector3 camDir() {
    const Vector3 rot = CAM::GET_GAMEPLAY_CAM_ROT(2);
    const Vector3 dd = dirFrom(rot, 0.01745329252f), dr = dirFrom(rot, 1.0f);
    if (g_degVotes < 30 && g_radVotes < 30) {
        const Vector3 c = CAM::GET_GAMEPLAY_CAM_COORD(), p = pos(me());
        float x = p.x - c.x, y = p.y - c.y, z = p.z + 0.4f - c.z;
        const float l = sqrtf(x * x + y * y + z * z);
        if (l > 0.1f) {
            x /= l; y /= l; z /= l;
            const float sd = dd.x * x + dd.y * y + dd.z * z, sr = dr.x * x + dr.y * y + dr.z * z;
            if (sd > sr + 0.2f) g_degVotes++;
            else if (sr > sd + 0.2f) g_radVotes++;
        }
    }
    return g_radVotes > g_degVotes ? dr : dd;
}
bool aimHit(Vector3* at, Entity* hitEnt) {
    const Vector3 from = CAM::GET_GAMEPLAY_CAM_COORD();
    const Vector3 d = camDir();
    const Vector3 to = vec(from.x + d.x * 600.f, from.y + d.y * 600.f, from.z + d.z * 600.f);
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, -1, me(), 7);
    alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    const uint32_t st = vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE);
    if (st != 2 || !(hit[0] & 0xFF)) return false;
    memcpy(at, end, sizeof(Vector3));
    if (hitEnt) { hitEnt->a = ent[0]; hitEnt->b = ent[1]; }
    return true;
}

// ---- 1. Pilotar OVNI -------------------------------------------------------------------------------------------
// O jogo nao tem um disco voador que possa ser criado como objeto (o da missao e parte do mapa e da
// cutscene). Entao o disco e montado com pecas reais do jogo: o anel de luz de 5 m, o disco de luzes
// embaixo e a bola de cristal de 2 m como cupula.
struct UfoPart { const char* model; float x, y, z, rx, ry, rz; };
const UfoPart kUfoFull[] = {
    {"ufo_ship_mission_proxy", 0.f, 0.f, 0.0f, 0.f, 0.f, 0.f},          // o casco: a nave da missao do alien (5 m)
    {"le_ufo_circ_01", 0.f, 0.f, -0.9f, 180.f, 0.f, 0.f},              // disco de luzes embaixo
    {"prop_am_ld_ufo_crystal_ball_02a", 0.f, 0.f, 1.0f, 0.f, 0.f, 0.f}, // cupula
};
const UfoPart kUfoRing[] = {
    {"ufo_ship_mission_proxy", 0.f, 0.f, 0.0f, 0.f, 0.f, 0.f},   // so a nave da missao, sem pecas extras
};
const char* const kHeliModels[] = {"buzzard", "maverick", "swift", "volatus"};
Vehicle g_ufoVeh{};
std::vector<std::pair<Object, UfoPart>> g_ufoParts;
bool g_ufoBusy = false, g_ufoBombs = false, g_ufoShowHeli = false, g_ufoHidePilot = true;
int g_ufoModel = 0;
float g_ufoScaleZ = -1.0f;
double g_nextUfoBomb = 0;
KeroItem g_bombItem{};

// As pecas NAO sao presas ao helicoptero (preso a um helicoptero invisivel, o jogo esconde junto):
// a cada quadro elas sao levadas para a posicao e a rotacao do helicoptero.
void attachPart(const Object& o, const UfoPart& u) {
    if (!g_ufoVeh.valid() || !ENTITY::DOES_ENTITY_EXIST(o)) return;
    const Vector3 w = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(g_ufoVeh, vec(u.x, u.y, u.z + g_ufoScaleZ));
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(o, w, FALSE, FALSE, FALSE, 0.f);
    const Vector3 r = ENTITY::GET_ENTITY_ROTATION(g_ufoVeh, 2);
    ENTITY::SET_ENTITY_ROTATION(o, vec(r.x + u.rx, r.y + u.ry, r.z + u.rz), 2, TRUE);
}
// Luzes como as do OVNI da missao: 12 luzes girando na borda (verde/ciano) e uma luz forte embaixo.
bool g_ufoLights = true;
void ufoLights() {
    if (!g_ufoLights || !g_ufoVeh.valid()) return;
    const int hr = CLOCK::GET_CLOCK_HOURS();
    const bool day = (hr >= 6 && hr <= 19);
    const float rimIntensity = day ? 180.f : 25.f;
    const float rimRange = day ? 7.f : 4.5f;
    const float beamIntensity = day ? 280.f : 18.f;
    const float beamRange = day ? 32.f : 22.f;
    const float spin = float(g_now) * 2.2f;
    for (int i = 0; i < 12; i++) {
        const float a = spin + float(i) * 0.5235988f;
        const Vector3 w = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(g_ufoVeh, vec(cosf(a) * 2.7f, sinf(a) * 2.7f, g_ufoScaleZ - 0.2f));
        const bool green = (i & 1) == 0;
        GRAPHICS::DRAW_LIGHT_WITH_RANGE(w, green ? 60 : 40, green ? 255 : 220, green ? 120 : 255, rimRange, rimIntensity);
    }
    const Vector3 core = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(g_ufoVeh, vec(0.f, 0.f, g_ufoScaleZ - 1.2f));
    GRAPHICS::DRAW_LIGHT_WITH_RANGE(core, 80, 255, 180, day ? 12.f : 8.f, day ? 220.f : 30.f);
    const Vector3 under = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(g_ufoVeh, vec(0.f, 0.f, g_ufoScaleZ - 3.f));
    GRAPHICS::DRAW_LIGHT_WITH_RANGE(under, 120, 255, 160, beamRange, beamIntensity);
}
void hideHeli() {
    if (!g_ufoVeh.valid()) return;
    if (g_ufoShowHeli) { ENTITY::SET_ENTITY_VISIBLE(g_ufoVeh, TRUE); ENTITY::RESET_ENTITY_ALPHA(g_ufoVeh); return; }
    ENTITY::SET_ENTITY_VISIBLE(g_ufoVeh, FALSE);
    ENTITY::SET_ENTITY_ALPHA(g_ufoVeh, 0, FALSE);
}
void ufoDestroy() {
    if (g_ufoVeh.valid() && ENTITY::DOES_ENTITY_EXIST(g_ufoVeh)) { ENTITY::SET_ENTITY_VISIBLE(me(), TRUE); ENTITY::RESET_ENTITY_ALPHA(me()); }
    for (auto& pr : g_ufoParts) deleteEntity(pr.first);
    g_ufoParts.clear();
    deleteEntity(g_ufoVeh);
    g_ufoVeh = Vehicle{};
}
void KEROSENE_CALL ufoJob(void*) {
    const Ped p = me();
    const Vector3 at = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(p, vec(0.f, 8.f, 2.f));
    Vehicle v{};
    const char* heli = nullptr;
    for (const char* m : kHeliModels)
        if (spawnVehicle(modelKey(m), at, ENTITY::GET_ENTITY_HEADING(p), &v) && v.valid()) { heli = m; break; }
    if (!heli) { note("Loucuras: o jogo nao criou o helicoptero do OVNI"); g_ufoBusy = false; return; }
    g_ufoVeh = v;
    PED::SET_PED_INTO_VEHICLE(p, v, -1);
    VEHICLE::SET_VEHICLE_ENGINE_ON(v, TRUE, TRUE, FALSE);
    ENTITY::SET_ENTITY_INVINCIBLE(v, TRUE);
    hideHeli();
    const UfoPart* parts = g_ufoModel == 1 ? kUfoRing : kUfoFull;
    const int n = g_ufoModel == 1 ? int(sizeof kUfoRing / sizeof *kUfoRing) : int(sizeof kUfoFull / sizeof *kUfoFull);
    int made = 0;
    for (int i = 0; i < n; i++) {
        Object o{};
        if (!spawnObject(modelKey(parts[i].model), at, &o) || !o.valid()) {
            char m[160]; snprintf(m, sizeof m, "OVNI: o jogo nao criou a peca %s", parts[i].model); logf(m); continue;
        }
        ENTITY::SET_ENTITY_COLLISION(o, FALSE, FALSE, FALSE);
        ENTITY::SET_ENTITY_VISIBLE(o, TRUE);
        { char m[160]; snprintf(m, sizeof m, "OVNI: peca criada %s", parts[i].model); logf(m); }
        g_ufoParts.push_back({o, parts[i]});
        attachPart(o, parts[i]);
        made++;
    }
    if (g_ufoHidePilot) ENTITY::SET_ENTITY_VISIBLE(p, FALSE);
    char t[200];
    snprintf(t, sizeof t, "Loucuras: OVNI pronto (%s + %d de %d pecas do disco). Pilote como um helicoptero!", heli, made, n);
    note(t);
    logf(t);
    g_ufoBusy = false;
}
void KEROSENE_CALL onUfo(void*) {
    if (g_ufoBusy) return;
    ufoDestroy();
    g_ufoBusy = true;
    if (g_api->post_job(g_api->context, "OVNI", ufoJob, nullptr) != KEROSENE_OK) g_ufoBusy = false;
}
void KEROSENE_CALL onUfoExit(void*) { ufoDestroy(); note("Loucuras: OVNI removido"); }
void ufoTick() {
    if (!g_ufoVeh.valid()) return;
    if (!ENTITY::DOES_ENTITY_EXIST(g_ufoVeh)) { ufoDestroy(); return; }
    for (auto& pr : g_ufoParts) attachPart(pr.first, pr.second);
    ufoLights();
    hideHeli();  // o jogo volta a mostrar o helicoptero (ao entrar, ao bater): esconde de novo todo quadro
    if (g_ufoHidePilot && PED::IS_PED_IN_VEHICLE(me(), g_ufoVeh, FALSE, FALSE, FALSE)) ENTITY::SET_ENTITY_VISIBLE(me(), FALSE);
    if (g_ufoBombs && g_now >= g_nextUfoBomb) {
        g_nextUfoBomb = g_now + 0.6;
        const Vector3 u = pos(g_ufoVeh);
        float ground = 0.f;
        Vector3 below = vec(u.x + frand(-6, 6), u.y + frand(-6, 6), u.z - 40.f);
        if (groundZ(vec(below.x, below.y, u.z), &ground))
            below.z = ground;
        boom(below, 33, 1.5f);  // EXP_TAG_LIGHTNING_STRIKE
    }
}
void KEROSENE_CALL onUfoBombs(void*, int32_t v) { g_ufoBombs = v != 0; }
void KEROSENE_CALL onUfoLights(void*, int32_t v) { g_ufoLights = v != 0; }
void KEROSENE_CALL onUfoModel(void*, int32_t i) { g_ufoModel = i; }
void KEROSENE_CALL onUfoShowHeli(void*, int32_t v) {
    g_ufoShowHeli = v != 0;
    hideHeli();
}
void KEROSENE_CALL onUfoHidePilot(void*, int32_t v) {
    g_ufoHidePilot = v != 0;
    if (g_ufoVeh.valid()) ENTITY::SET_ENTITY_VISIBLE(me(), g_ufoHidePilot ? FALSE : TRUE);
}
void KEROSENE_CALL onUfoZ(void*, float v) {
    g_ufoScaleZ = v;
    if (g_ufoVeh.valid()) for (auto& pr : g_ufoParts) attachPart(pr.first, pr.second);
}

// ---- 2. Lanca-Chamas -------------------------------------------------------------------------------------------
bool g_flame = false;
int g_flameRange = 14;
bool g_flameIgnite = true;
double g_nextFlame = 0, g_flameUntil = 0;
// Lanca-chamas de verdade: "bolas" de fogo saem do cano da arma e voam ate o alcance, uma atras da
// outra, formando um jato. So onde o jato bate e que pega fogo (opcional).
struct Puff { Vector3 p, v; float left; };
std::vector<Puff> g_puffs;
Vector3 muzzle() {
    const Entity w = WEAPON::GET_CURRENT_PED_WEAPON_ENTITY_INDEX(me(), 0);
    if (w.valid() && ENTITY::DOES_ENTITY_EXIST(w)) {
        const Vector3 d = camDir(); const Vector3 c = pos(w);
        return vec(c.x + d.x * 0.6f, c.y + d.y * 0.6f, c.z + d.z * 0.6f);
    }
    return ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0.25f, 0.9f, 0.45f));
}
void flameTick() {
    static double last = 0; const float dt = float(g_now - last); last = g_now;
    if (g_flame && PED::IS_PED_SHOOTING(me())) g_flameUntil = g_now + 0.25;   // segura o jato entre os tiros
    if (g_flame && g_now < g_flameUntil && g_now >= g_nextFlame) {
        g_nextFlame = g_now + 0.035;
        const Vector3 m = muzzle();
        Vector3 tgt; Vector3 d = camDir();
        if (aimHit(&tgt, nullptr)) {
            float x = tgt.x - m.x, y = tgt.y - m.y, z = tgt.z - m.z; const float l = sqrtf(x * x + y * y + z * z);
            if (l > 1.f) d = vec(x / l, y / l, z / l);
        }
        const float sp = 22.f;
        g_puffs.push_back({m, vec(d.x * sp + frand(-1.2f, 1.2f), d.y * sp + frand(-1.2f, 1.2f), d.z * sp + frand(-0.8f, 1.2f)), float(g_flameRange)});
    }
    for (size_t i = 0; i < g_puffs.size();) {
        Puff& f = g_puffs[i];
        const float step = sqrtf(f.v.x * f.v.x + f.v.y * f.v.y + f.v.z * f.v.z) * dt;
        f.p = vec(f.p.x + f.v.x * dt, f.p.y + f.v.y * dt, f.p.z + f.v.z * dt + 0.5f * dt);   // fogo sobe um pouco
        f.left -= step;
        boom(f.p, 9, 0.35f, false);   // EXP_TAG_DIR_FLAME pequeno: o "pedaco" de chama
        if (f.left <= 0.f) {
            if (g_flameIgnite) FIRE::START_SCRIPT_FIRE(f.p, 3.f, Any(0), 0.6f, 0);
            g_puffs[i] = g_puffs.back(); g_puffs.pop_back();
        } else i++;
    }
    if (g_puffs.size() > 80) g_puffs.erase(g_puffs.begin(), g_puffs.begin() + (g_puffs.size() - 80));
}
void KEROSENE_CALL onFlameIgnite(void*, int32_t v) { g_flameIgnite = v != 0; }
void KEROSENE_CALL onFlame(void*, int32_t v) { g_flame = v != 0; }
void KEROSENE_CALL onFlameRange(void*, int32_t v) { g_flameRange = v; }

// ---- 3. C4 Instantaneo -----------------------------------------------------------------------------------------
struct Boom { const char* name; int type; float scale; };
const Boom kBooms[] = {{"C4", 1, 1.5f}, {"Dinamite Gigante", 26, 1.5f}, {"Raio", 33, 1.0f}, {"Fogos De Artificio", 21, 2.0f},
                       {"Caminhao-Tanque", 39, 1.0f}, {"Aviao Caindo", 6, 1.0f}, {"Granada", 0, 1.0f}, {"Molotov", 3, 1.0f}};
bool g_c4 = false;
int g_c4Type = 0;
float g_c4Size = 1.0f;
double g_nextC4 = 0;
void c4Tick() {
    if (!g_c4 || g_now < g_nextC4 || !PED::IS_PED_SHOOTING(me())) return;
    g_nextC4 = g_now + 0.12;
    Vector3 at;
    if (!aimHit(&at, nullptr)) return;
    const Boom& b = kBooms[g_c4Type];
    if (dist2(at, pos(me())) < 16.f * b.scale * g_c4Size) return;  // nunca colado em voce
    boom(at, b.type, b.scale * g_c4Size);
}
void KEROSENE_CALL onC4(void*, int32_t v) { g_c4 = v != 0; }
void KEROSENE_CALL onC4Type(void*, int32_t i) { g_c4Type = i; }
void KEROSENE_CALL onC4Size(void*, float v) { g_c4Size = v; }

// ---- 4. Raio De Abducao ----------------------------------------------------------------------------------------
struct Abducted { Entity e; double until; };
std::vector<Abducted> g_abducted;
bool g_beam = false, g_beamExplode = true;
float g_beamSpeed = 6.f;
double g_nextBeam = 0;
void beamTick() {
    if (g_beam && g_now >= g_nextBeam && PED::IS_PED_SHOOTING(me())) {
        g_nextBeam = g_now + 0.15;
        Vector3 at;
        Entity e{};
        if (aimHit(&at, &e) && e.valid() && e != me() && ENTITY::DOES_ENTITY_EXIST(e)) {
            bool already = false;
            for (const Abducted& a : g_abducted) already = already || a.e == e;
            if (!already && g_abducted.size() < 40) {
                ENTITY::SET_ENTITY_AS_MISSION_ENTITY(e, TRUE, TRUE);
                g_abducted.push_back({e, g_now + 5.0});
                boom(at, 37, 0.5f, false);  // EXP_TAG_FLARE: brilho do raio
            }
        }
    }
    for (size_t i = 0; i < g_abducted.size();) {
        Abducted& a = g_abducted[i];
        if (!ENTITY::DOES_ENTITY_EXIST(a.e)) { g_abducted.erase(g_abducted.begin() + i); continue; }
        if (g_now < a.until) {
            ENTITY::SET_ENTITY_VELOCITY(a.e, vec(frand(-0.5f, 0.5f), frand(-0.5f, 0.5f), g_beamSpeed));
            i++;
            continue;
        }
        if (g_beamExplode) boom(pos(a.e), 21, 2.0f);  // fogos la em cima
        g_abducted.erase(g_abducted.begin() + i);
    }
}
void KEROSENE_CALL onBeam(void*, int32_t v) { g_beam = v != 0; }
void KEROSENE_CALL onBeamExplode(void*, int32_t v) { g_beamExplode = v != 0; }
void KEROSENE_CALL onBeamSpeed(void*, float v) { g_beamSpeed = v; }

// ---- 5. Chuva De Meteoros --------------------------------------------------------------------------------------
bool g_meteors = false;
int g_meteorRadius = 70;
float g_meteorEvery = 1.0f;
int g_meteorKind = 0;  // 0 meteoros, 1 tempestade de raios, 2 apocalipse
double g_nextMeteor = 0;
void meteorTick() {
    if (!g_meteors || g_now < g_nextMeteor) return;
    g_nextMeteor = g_now + g_meteorEvery;
    const Vector3 c = pos(me());
    const int count = g_meteorKind == 2 ? 3 : 1;
    for (int n = 0; n < count; n++) {
        Vector3 at;
        int tries = 0;
        do {
            at = vec(c.x + frand(-float(g_meteorRadius), float(g_meteorRadius)), c.y + frand(-float(g_meteorRadius), float(g_meteorRadius)), c.z);
        } while (dist2(at, c) < 15.f * 15.f && ++tries < 10);
        float ground = 0.f;
        if (groundZ(vec(at.x, at.y, c.z + 50.f), &ground)) at.z = ground;
        if (g_meteorKind == 1) {
            boom(at, 33, 1.5f);  // raio
        } else {
            boom(vec(at.x, at.y, at.z + 25.f), 37, 1.0f, false);  // rastro brilhando
            boom(at, g_meteorKind == 2 ? 6 : 26, 1.2f);       // impacto: aviao / dinamite gigante
            FIRE::START_SCRIPT_FIRE(at, 25.f, Any(0), 1.0f, 0);
        }
    }
}
void KEROSENE_CALL onMeteors(void*, int32_t v) {
    g_meteors = v != 0;
    note(g_meteors ? "Loucuras: chuva de meteoros ligada!" : "Loucuras: chuva de meteoros desligada");
}
void KEROSENE_CALL onMeteorKind(void*, int32_t i) { g_meteorKind = i; }
void KEROSENE_CALL onMeteorRadius(void*, int32_t v) { g_meteorRadius = v; }
void KEROSENE_CALL onMeteorEvery(void*, float v) { g_meteorEvery = v; }

// ---- 6. Cachorro No Jetski (Evento Do Mar) ---------------------------------------------------------------------
struct DogBreed { const char* label; const char* model; };
const DogBreed kDogBreeds[] = {
    {"Aleatorio",        nullptr},
    {"Labrador",         "crm_dog_retrieverlabrador_m_00"},
    {"Rottweiler",       "crm_dog_rottweiler_m_00"},
    {"Pastor Alemao",    "crm_dog_shepherdgerman_m_00"},
    {"Bulldog Frances",  "crm_dog_bulldogfrench_m_00"},
    {"Pitbull",          "crm_dog_terrierbullpitamerican_m_00"},
    {"Chihuahua",        "crm_dog_chihuahua_m_00"},
    {"Border Collie",    "crm_dog_collieborder_m_00"},
    {"Doberman",         "crm_dog_pinscherdoberman_m_00"},
    {"Boxer",            "crm_dog_boxer_m_00"},
    {"Poodle",           "crm_dog_poodlestandard_m_00"},
    {"Salsicha",         "crm_dog_dachshund_m_00"},
    {"Yorkshire",        "crm_dog_terrieryorkshire_m_00"},
};
static constexpr int kDogBreedCount = int(sizeof kDogBreeds / sizeof *kDogBreeds);

struct DogSki {
    Vehicle ski{};
    Ped dog{};
    bool attached = false;
    bool playerRide = false;
    float orbitAngle = 0.f;
    float orbitRadius = 22.f;
    float orbitDir = 1.f;
};
std::vector<DogSki> g_dogSkis;
bool g_dogSkiBusy = false;
int g_dogBreed = 0;       // 0 = Aleatorio
int g_dogSkiMode = 0;     // 0 = Circular No Mar, 1 = Parado Flutuando, 2 = Passear Com Voce (Garupa)
int g_dogSkiCount = 1;    // 1..10
float g_dogSkiSpeed = 11.f;

bool waterZ(Vector3 at, float* z) {
    alignas(16) float wz[4] = {};
    if (!WATER::GET_WATER_HEIGHT_NO_WAVES(at, Any(reinterpret_cast<uintptr_t>(wz)))) return false;
    *z = wz[0];
    return true;
}

void dogSkiDestroy() {
    for (auto& d : g_dogSkis) {
        deleteEntity(d.dog);
        deleteEntity(d.ski);
    }
    g_dogSkis.clear();
}

void spawnDogSkiAt(Vector3 center, float baseHeading, bool teleportPlayerToSea) {
    const Ped p = me();
    if (teleportPlayerToSea) {
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, center, FALSE, FALSE, FALSE, 0.f);
        ENTITY::SET_ENTITY_HEADING(p, baseHeading);
    }
    const int n = g_dogSkiMode == 2 ? 1 : g_dogSkiCount;
    int made = 0;
    const uint64_t skiKey = modelKey("seashark");
    for (int i = 0; i < n; i++) {
        const float ang = (baseHeading * 0.01745329252f) + (float(i) / float(n)) * 6.2831853f;
        const float dist = (g_dogSkiMode == 2) ? 4.f : (12.f + 4.f * float(i % 4));
        Vector3 at = vec(center.x - sinf(ang) * dist, center.y + cosf(ang) * dist, center.z + 0.6f);
        float wz = 0.f;
        if (waterZ(vec(at.x, at.y, at.z + 30.f), &wz)) at.z = wz + 0.35f;
        else {
            float gz = 0.f;
            if (groundZ(vec(at.x, at.y, at.z + 20.f), &gz)) at.z = gz + 0.5f;
        }
        const float hdg = baseHeading + float(i) * 35.f;
        Vehicle ski{};
        if (!spawnVehicle(skiKey, at, hdg, &ski) || !ski.valid()) continue;

        int bi = g_dogBreed;
        if (bi <= 0 || bi >= kDogBreedCount) bi = 1 + (rand() % (kDogBreedCount - 1));
        Ped dog{};
        if (!spawnPed(modelKey(kDogBreeds[bi].model), vec(at.x, at.y, at.z + 1.0f), hdg, &dog) || !dog.valid()) {
            deleteEntity(ski);
            continue;
        }
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(ski, TRUE, TRUE);
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(dog, TRUE, TRUE);
        ENTITY::SET_ENTITY_INVINCIBLE(ski, TRUE);
        ENTITY::SET_ENTITY_INVINCIBLE(dog, TRUE);
        PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(dog, TRUE);
        PED::SET_PED_CAN_RAGDOLL(dog, FALSE);
        PED::SET_PED_KEEP_TASK(dog, TRUE);
        VEHICLE::SET_VEHICLE_ENGINE_ON(ski, TRUE, TRUE, FALSE);

        DogSki ds{};
        ds.ski = ski;
        ds.dog = dog;
        ds.playerRide = (g_dogSkiMode == 2 && i == 0);
        ds.orbitAngle = ang;
        ds.orbitRadius = 18.f + 4.f * float(i % 5);
        ds.orbitDir = (i & 1) ? -1.f : 1.f;

        if (ds.playerRide) PED::SET_PED_INTO_VEHICLE(p, ski, -1);
        ENTITY::SET_ENTITY_COLLISION(dog, FALSE, FALSE, FALSE);
        ENTITY::ATTACH_ENTITY_TO_ENTITY(dog, ski, 0, vec(0.f, ds.playerRide ? -0.55f : 0.05f, 0.62f), vec(0.f, 0.f, 0.f),
                                        FALSE, FALSE, FALSE, TRUE, 2);  // ultimo BOOL = e um ped (sem isso o jogo nao desenha direito)
        ENTITY::SET_ENTITY_VISIBLE(dog, TRUE);
        ds.attached = true;
        {
            if (g_dogSkiMode == 1) {
                VEHICLE::SET_BOAT_ANCHOR(ski, TRUE);
            }
        }
        g_dogSkis.push_back(ds);
        made++;
    }
    if (made == 0) {
        note("Loucuras: nao foi possivel criar o cachorro no jetski.");
    } else {
        char msg[160];
        snprintf(msg, sizeof msg, "Loucuras: %d cachorro(s) no jetski na area!", made);
        note(msg);
        logf(msg);
    }
}

void KEROSENE_CALL dogSkiJob(void* arg) {
    const bool toSea = arg != nullptr;
    const Ped p = me();
    Vector3 center = toSea ? vec(2650.f, -2950.f, 1.5f) : pos(p);
    const float hdg = toSea ? 120.f : ENTITY::GET_ENTITY_HEADING(p);
    spawnDogSkiAt(center, hdg, toSea);
    g_dogSkiBusy = false;
}

void KEROSENE_CALL onDogSkiSpawn(void*) {
    if (g_dogSkiBusy) return;
    g_dogSkiBusy = true;
    if (g_api->post_job(g_api->context, "DogSki", dogSkiJob, nullptr) != KEROSENE_OK) g_dogSkiBusy = false;
}
void KEROSENE_CALL onDogSkiSea(void*) {
    if (g_dogSkiBusy) return;
    dogSkiDestroy();
    g_dogSkiBusy = true;
    if (g_api->post_job(g_api->context, "DogSkiSea", dogSkiJob, reinterpret_cast<void*>(1)) != KEROSENE_OK) g_dogSkiBusy = false;
}
void KEROSENE_CALL onDogSkiClear(void*) { dogSkiDestroy(); note("Loucuras: cachorros no jetski removidos"); }
void KEROSENE_CALL onDogBreed(void*, int32_t i) { g_dogBreed = i; }
void KEROSENE_CALL onDogSkiMode(void*, int32_t i) { g_dogSkiMode = i; }
void KEROSENE_CALL onDogSkiCount(void*, int32_t v) { g_dogSkiCount = v; }
void KEROSENE_CALL onDogSkiSpeed(void*, float v) { g_dogSkiSpeed = v; }

void dogSkiTick(double dt) {
    if (g_dogSkis.empty()) return;
    const Ped p = me();
    const Vector3 pc = pos(p);
    for (size_t i = 0; i < g_dogSkis.size();) {
        DogSki& ds = g_dogSkis[i];
        if (!ENTITY::DOES_ENTITY_EXIST(ds.ski) || !ENTITY::DOES_ENTITY_EXIST(ds.dog)) {
            deleteEntity(ds.dog);
            deleteEntity(ds.ski);
            g_dogSkis.erase(g_dogSkis.begin() + i);
            continue;
        }
        // Garante que o cachorro nunca saia de cima do jetski
        if (!ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(ds.dog, ds.ski)) {
            ENTITY::ATTACH_ENTITY_TO_ENTITY(ds.dog, ds.ski, 0, vec(0.f, ds.playerRide ? -0.55f : 0.05f, 0.62f), vec(0.f, 0.f, 0.f), FALSE, FALSE, FALSE, TRUE, 2);
            ENTITY::SET_ENTITY_VISIBLE(ds.dog, TRUE);
        }
        // Modo 0: navega em circulos ao redor do jogador (a menos que o jogador suba no jetski!)
        const bool playerDriving = PED::IS_PED_IN_VEHICLE(p, ds.ski, FALSE, FALSE, FALSE);
        if (g_dogSkiMode == 0 && !ds.playerRide && !playerDriving) {
            if (dt > 0.1) dt = 0.1;
            const Vector3 sc = pos(ds.ski);
            // onde o jetski esta no circulo em volta de voce, e para onde ele deve ir (tangente + volta ao raio)
            float rx = sc.x - pc.x, ry = sc.y - pc.y;
            float r = sqrtf(rx * rx + ry * ry);
            if (r < 0.5f) { rx = 1.f; ry = 0.f; r = 1.f; }
            rx /= r; ry /= r;
            const float tx = -ry * ds.orbitDir, ty = rx * ds.orbitDir;      // tangente
            const float pull = (ds.orbitRadius - r) * 0.08f;                 // corrige o raio aos poucos
            float dx = tx + rx * pull, dy = ty + ry * pull;
            const float dl = sqrtf(dx * dx + dy * dy); dx /= dl; dy /= dl;
            const float desiredDeg = atan2f(-dx, dy) * 57.2957795f;
            float curDeg = ENTITY::GET_ENTITY_HEADING(ds.ski);
            float diff = desiredDeg - curDeg;
            while (diff > 180.f) diff -= 360.f;
            while (diff < -180.f) diff += 360.f;
            const float maxTurn = 40.f * float(dt);                          // curva suave
            if (diff > maxTurn) diff = maxTurn;
            if (diff < -maxTurn) diff = -maxTurn;
            if (fabsf(diff) > 0.3f) ENTITY::SET_ENTITY_HEADING(ds.ski, curDeg + diff);
            VEHICLE::SET_VEHICLE_ENGINE_ON(ds.ski, TRUE, TRUE, FALSE);
            VEHICLE::SET_VEHICLE_FORWARD_SPEED(ds.ski, g_dogSkiSpeed, FALSE);
        }
        i++;
    }
}

// ---- geral -----------------------------------------------------------------------------------------------------
std::vector<KeroItem> g_toggles;
void KEROSENE_CALL onTick(void*, double dt) {
    g_now += dt;
    ufoTick();
    flameTick();
    c4Tick();
    beamTick();
    meteorTick();
    dogSkiTick(dt);
}
void allOff() {
    g_flame = g_c4 = g_beam = g_meteors = g_ufoBombs = false;
    g_puffs.clear();
    g_abducted.clear();
    ufoDestroy();
    dogSkiDestroy();
    for (KeroItem it : g_toggles) g_api->item_set_toggle(g_api->context, it, 0);
}
void KEROSENE_CALL onEffectsOff(void*, const KeroEventV1*) { allOff(); }
void KEROSENE_CALL onAllOff(void*) { allOff(); note("Loucuras: tudo desligado"); }
KeroItem toggle(KeroMenu m, const char* label, const char* desc, KeroToggleFn fn, int initial = 0) {
    const KeroItem it = g_api->add_toggle(g_api->context, m, label, desc, initial, fn, nullptr);
    g_toggles.push_back(it);
    return it;
}
}  // namespace

extern "C" {
KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR;
    out->abi_minor = KEROSENE_ADDON_ABI_MINOR;
    snprintf(out->id, sizeof out->id, "meumod.loucuras");
    snprintf(out->name, sizeof out->name, "Loucuras");
    snprintf(out->version, sizeof out->version, "1.0");
    return KEROSENE_OK;
}

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    if (api->abi_major != KEROSENE_ADDON_ABI_MAJOR) return KEROSENE_UNSUPPORTED_ABI;
    g_api = api;
    void* c = api->context;
    char line[96];
    snprintf(line, sizeof line, "selftest modelKey(player_story000_00)=0x%016llX (esperado 0x6B13B6B43F959856)",
             (unsigned long long)modelKey("player_story000_00"));
    api->log(c, KEROSENE_LOG_INFO, line);

    const KeroMenu page = api->menu_create(c, "Loucuras");

    // 1. OVNI
    const KeroMenu ufo = api->menu_create(c, "Pilotar OVNI");
    api->add_link(c, page, "Pilotar OVNI", "Um disco voador de verdade do jogo, pilotado como helicoptero.", ufo);
    api->add_action(c, ufo, ">> CHAMAR O OVNI <<", "Cria o OVNI na sua frente e coloca voce no comando.", onUfo, nullptr);
    static const char* const kUfoNames[] = {"Disco Completo (Com Cupula)", "So O Disco"};
    api->add_list(c, ufo, "Modelo Do Disco", "Disco montado com pecas do jogo. Vale no proximo OVNI chamado.", kUfoNames, 2, 0, onUfoModel, nullptr);
    api->add_toggle(c, ufo, "Luzes Do OVNI", "Luzes girando na borda e luz forte embaixo, como na missao dos aliens.", 1, onUfoLights, nullptr);
    g_bombItem = toggle(ufo, "Bombardeio De Raios", "Raios caem embaixo do OVNI enquanto voa.", onUfoBombs);
    api->add_float(c, ufo, "Altura Do Disco", "Sobe/desce o disco em relacao ao piloto.", -1.0f, -6.f, 6.f, 0.5f, "%+.1f m", onUfoZ, nullptr);
    api->add_toggle(c, ufo, "Esconder Piloto", "Deixa o personagem invisivel dentro do OVNI.", 1, onUfoHidePilot, nullptr);
    api->add_toggle(c, ufo, "Mostrar Helicoptero", "Mostra o helicoptero que carrega o disco.", 0, onUfoShowHeli, nullptr);
    api->add_action(c, ufo, "Sumir Com O OVNI", "Apaga o OVNI.", onUfoExit, nullptr);

    // 2. Lanca-chamas
    const KeroMenu flame = api->menu_create(c, "Lanca-Chamas");
    api->add_link(c, page, "Lanca-Chamas", "Sua arma cospe fogo.", flame);
    toggle(flame, "Lanca-Chamas", "Ligue e atire com qualquer arma: sai fogo na direcao da mira.", onFlame);
    api->add_int(c, flame, "Alcance", nullptr, 14, 6, 40, 2, "%d m", onFlameRange, nullptr);
    api->add_toggle(c, flame, "Incendiar Onde Bate", "Deixa fogo no ponto onde o jato termina.", 1, onFlameIgnite, nullptr);

    // 3. C4
    const KeroMenu c4 = api->menu_create(c, "C4 Instantaneo");
    api->add_link(c, page, "C4 Instantaneo", "Onde o tiro pega, explode na hora.", c4);
    toggle(c4, "C4 Instantaneo", "Ligue e atire: cada tiro vira uma explosao.", onC4);
    static const char* kBoomNames[8];
    for (int i = 0; i < 8; i++) kBoomNames[i] = kBooms[i].name;
    api->add_list(c, c4, "Tipo De Explosao", nullptr, kBoomNames, 8, 0, onC4Type, nullptr);
    api->add_float(c, c4, "Tamanho", nullptr, 1.0f, 0.5f, 5.f, 0.5f, "x%.1f", onC4Size, nullptr);

    // 4. Abducao
    const KeroMenu beam = api->menu_create(c, "Raio De Abducao");
    api->add_link(c, page, "Raio De Abducao", "Atire em pessoas e carros: eles sobem para o ceu.", beam);
    toggle(beam, "Raio De Abducao", "Ligue e atire em alguem ou num carro.", onBeam);
    api->add_float(c, beam, "Velocidade De Subida", nullptr, 6.f, 2.f, 30.f, 1.f, "%.0f m/s", onBeamSpeed, nullptr);
    api->add_toggle(c, beam, "Explodir La Em Cima", "Fogos de artificio quando chega no ceu.", 1, onBeamExplode, nullptr);

    // 5. Meteoros
    const KeroMenu met = api->menu_create(c, "Chuva De Meteoros");
    api->add_link(c, page, "Chuva De Meteoros", "Coisas caindo do ceu em volta de voce.", met);
    toggle(met, "Chuva De Meteoros", "Nunca cai a menos de 15 m de voce.", onMeteors);
    static const char* const kKinds[] = {"Meteoros", "Tempestade De Raios", "Apocalipse"};
    api->add_list(c, met, "Tipo", nullptr, kKinds, 3, 0, onMeteorKind, nullptr);
    api->add_int(c, met, "Raio Da Area", nullptr, 70, 20, 300, 10, "%d m", onMeteorRadius, nullptr);
    api->add_float(c, met, "Intervalo", nullptr, 1.0f, 0.2f, 10.f, 0.2f, "%.1f s", onMeteorEvery, nullptr);

    // 6. Cachorro No Jetski
    const KeroMenu dski = api->menu_create(c, "Cachorro No Jetski");
    api->add_link(c, page, "Cachorro No Jetski", "Spawna o evento raro do cachorro andando de jetski no mar!", dski);
    api->add_action(c, dski, ">> CHAMAR CACHORRO NO JETSKI <<", "Cria o cachorro em cima de um Seashark na sua frente (na agua ou perto de voce).", onDogSkiSpawn, nullptr);
    api->add_action(c, dski, "Ir Para O Mar + Chamar Evento", "Teleporta voce para o mar de Vice City e spawna o cachorro no jetski na frente.", onDogSkiSea, nullptr);
    static const char* kBreedNames[kDogBreedCount];
    for (int i = 0; i < kDogBreedCount; i++) kBreedNames[i] = kDogBreeds[i].label;
    api->add_list(c, dski, "Raca Do Cachorro", "Escolha a raca do cachorro que vai no jetski.", kBreedNames, kDogBreedCount, 0, onDogBreed, nullptr);
    static const char* const kDogModes[] = {"Circular No Mar (Navegando)", "Parado Flutuando (Evento Real)", "Passear Com Voce (Garupa)"};
    api->add_list(c, dski, "Comportamento", "Circular: navega ao redor de voce. Parado: flutuando no mar. Garupa: voce pilota com o cachorro!", kDogModes, 3, 0, onDogSkiMode, nullptr);
    api->add_int(c, dski, "Quantidade", "Quantos cachorros de jetski chamar de uma vez.", 1, 1, 10, 1, "%d", onDogSkiCount, nullptr);
    api->add_float(c, dski, "Velocidade", "Velocidade do jetski no modo Circular.", 11.f, 4.f, 28.f, 1.f, "%.0f m/s", onDogSkiSpeed, nullptr);
    api->add_action(c, dski, "Sumir Com Os Cachorros", "Remove todos os cachorros e jetskis criados.", onDogSkiClear, nullptr);

    api->add_header(c, page, "");
    api->add_action(c, page, "Desligar Tudo", "Desliga todos os modos e some com o OVNI e os cachorros.", onAllOff, nullptr);

    api->register_tick(c, onTick, nullptr);
    if (KEROSENE_API_HAS(api, subscribe)) api->subscribe(c, KEROSENE_EVENT_EFFECTS_OFF, onEffectsOff, nullptr);
    return KEROSENE_OK;
}

KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown(void) {}
}
