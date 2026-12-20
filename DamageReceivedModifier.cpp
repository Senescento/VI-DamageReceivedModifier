// DamageReceivedModifier.asi - ViceHook plugin for GTA VI
// Copyright (c) 2026 Senescent. MIT License, see LICENSE.
// Built with the ViceHook SDK (MIT) and the ScriptHook VI NativeDB (CC BY 4.0), see NOTICE.md.
// Not affiliated with Rockstar Games, Take-Two or ViceHook's author.
//
// Changes the damage the player receives by a percentage, set separately for body armor and for health, and
// for health also per damage source (gunshot, melee, vehicle, explosion, fire, fall; other is never changed).
// Each frame it compares health and armor to last frame's; on a drop it works out what hurt you from the game's
// own "damaged by" signals and removes an extra (percent/100 * drop) from the same pool.
// Health changes made by game scripts (drugs, pills, arrests, story beats) are not hits and get no extra.
// A single-frame drop of 140 HP or more that leaves you at 5 HP or less is a scripted "survive at 1 HP" hit and also
// gets no extra (explosions excepted), so a story scene can't be turned into a death.
//
// Settings live in DamageReceivedModifier.ini beside the .asi. The file is
// re-read automatically within a second of being saved, so you can edit it
// while the game runs.
//
// Build: x64 DLL named DamageReceivedModifier.asi, C++17 (MSVC /std:c++17), include the SDK headers,
//        link ViceHook.lib. The version number lives in version.h; the .rc file puts it in the DLL's properties.

#include "main.h"
#include "version.h"
#include "natives.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <atomic>
#include <string>

static HMODULE  g_module;
static char     g_iniPath[MAX_PATH];
static FILETIME g_iniStamp = {};

// What hurt the player. Each has its own health percentage.
enum Src { SRC_GUNSHOT, SRC_MELEE, SRC_VEHICLE, SRC_EXPLOSION, SRC_FIRE, SRC_FALL, SRC_OTHER, SRC_COUNT };
static const char* kSrcName[SRC_COUNT] = { "gunshot", "melee", "vehicle", "explosion", "fire", "fall", "other" };
static const char* kSrcKey[SRC_COUNT]  = { "GunshotPercent", "MeleePercent", "VehiclePercent", "ExplosionPercent",
                                           "FirePercent", "FallPercent", "" };   // "other" has no ini line: always 0

// Starting values; loadConfig() replaces them from the ini.
static bool  g_enabled   = true;      // mod on
static float g_srcPct[SRC_COUNT];     // percent per source (a source with no ini line gets 0)
static float g_srcFactor[SRC_COUNT];  // the same as a factor (percent / 100)
static float g_armorFactor  = 0.0f;   // percent / 100 for body armor
static DWORD g_toggleKey = VK_PRIOR;  // Page Up (F9/F10 are used by the game)
static DWORD g_lethalKey = VK_NEXT;   // Page Down: turns ModDamageLethal on/off
static bool  g_log       = false;     // per-hit logging off
static bool  g_logSources = false;    // diagnostic: log the raw damage-source signals
static bool  g_modLethal = true;      // false: the extra damage can never take health below 1

// Body armor is vital 1 (PED::VI_GET_PED_VITAL); -1 means "no armor".
static const int kArmorVital = 1;

// Scripted "survive at 1 HP" hits: a story scene can knock you from full health to 1 HP in a single frame (seen as
// 150 -> 1). That is the game keeping you alive on purpose, so the mod must not add its extra on top and kill you.
// A hit that big which leaves you at kGuardLeftMax HP or less gets no extra (explosions excepted).
static const float kGuardMinDrop = 140.0f;
static const float kGuardLeftMax = 5.0f;

static bool readStamp(FILETIME& out) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExA(g_iniPath, GetFileExInfoStandard, &d)) {
        out = FILETIME();
        return false;
    }
    out = d.ftLastWriteTime;
    return true;
}

// The ini has no [section] header, so the file is read here instead of with GetPrivateProfile*: every
// "Key=Value" line counts, lines starting with ; or [ are ignored.
static std::string g_iniText;

static void readIniFile() {
    g_iniText.clear();
    FILE* f = fopen(g_iniPath, "rb");
    if (!f) return;
    char buf[2048];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) g_iniText.append(buf, n);
    fclose(f);
}

// Copies the value of "key=" (spaces trimmed) into out. False if the key isn't in the file.
static bool iniGet(const char* key, char* out, size_t outSize) {
    size_t klen = strlen(key);
    const char* p = g_iniText.c_str();
    while (*p) {
        const char* line = p;
        while (*line == ' ' || *line == '\t') line++;
        const char* eol = line;
        while (*eol && *eol != '\n' && *eol != '\r') eol++;
        if (*line != ';' && *line != '[' && strncmp(line, key, klen) == 0) {
            const char* q = line + klen;
            while (*q == ' ' || *q == '\t') q++;
            if (q < eol && *q == '=') {
                q++;
                while (q < eol && (*q == ' ' || *q == '\t')) q++;
                const char* e = eol;
                while (e > q && (e[-1] == ' ' || e[-1] == '\t')) e--;
                size_t n = (size_t)(e - q);
                if (n >= outSize) n = outSize - 1;
                memcpy(out, q, n);
                out[n] = '\0';
                return true;
            }
        }
        p = eol;
        while (*p == '\n' || *p == '\r') p++;
    }
    return false;
}

static int readInt(const char* key, int def) {
    char buf[32];
    if (!iniGet(key, buf, sizeof(buf)) || buf[0] == '\0' || buf[0] == ';') return def;
    return atoi(buf);
}

// Reads a percentage (0 to 1000, decimals allowed). A missing or blank line gives fallbackPct.
static float readPercent(const char* key, float fallbackPct) {
    char buf[32];
    if (!iniGet(key, buf, sizeof(buf))) buf[0] = '\0';
    const char* p = buf;
    while (*p == ' ' || *p == '\t') p++;
    float v = (*p == '\0' || *p == ';') ? fallbackPct : (float)atof(p);   // decimals allowed, e.g. 62.5
    if (v < 0.0f)    v = 0.0f;
    if (v > 1000.0f) v = 1000.0f;
    return v;
}

static void loadConfig(bool announce) {
    readIniFile();
    // A missing or blank line means no extra, for armor and for every damage type.
    float armorPct  = readPercent("ArmorPercent",  0.0f);
    for (int i = 0; i < SRC_COUNT; i++) {
        // Unrecognized damage (SRC_OTHER) is never amplified, because scripted story hits end up there.
        g_srcPct[i]    = (i == SRC_OTHER) ? 0.0f : readPercent(kSrcKey[i], 0.0f);
        g_srcFactor[i] = g_srcPct[i] / 100.0f;
    }
    g_armorFactor  = armorPct  / 100.0f;
    g_enabled   = readInt("Enabled", 1) != 0;
    g_toggleKey = (DWORD)readInt("ToggleKey", VK_PRIOR);
    g_lethalKey = (DWORD)readInt("ModDamageLethalKey", VK_NEXT);
    g_log       = readInt("Log", 0) != 0;
    g_logSources = readInt("LogSources", 0) != 0;
    g_modLethal = readInt("ModDamageLethal", 1) != 0;
    readStamp(g_iniStamp);

    if (g_log) {
        char l[256];
        snprintf(l, sizeof(l),
                 "DamageReceivedModifier: gunshot=%g%% melee=%g%% vehicle=%g%% explosion=%g%% fire=%g%% fall=%g%% armor=%g%% enabled=%d modDamageLethal=%d log=1",
                 g_srcPct[SRC_GUNSHOT], g_srcPct[SRC_MELEE], g_srcPct[SRC_VEHICLE], g_srcPct[SRC_EXPLOSION],
                 g_srcPct[SRC_FIRE], g_srcPct[SRC_FALL], armorPct,
                 g_enabled ? 1 : 0, g_modLethal ? 1 : 0);
        logLine(l);
    }

    if (announce) showNotification("Damage Received Modifier: Config Modified");
}

static void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDownBefore, BOOL isUpNow) {
    if (isUpNow || wasDownBefore) return;
    if (g_toggleKey != 0 && key == g_toggleKey) {
        g_enabled = !g_enabled;
        showNotification(g_enabled ? "Damage Received Modifier: Enabled" : "Damage Received Modifier: Disabled");
        // Toggles are rare, so they are always logged (not only with Log=1).
        logLine(g_enabled ? "DamageReceivedModifier: turned ON by hotkey"
                          : "DamageReceivedModifier: turned OFF by hotkey");
    }
    if (g_lethalKey != 0 && key == g_lethalKey) {
        g_modLethal = !g_modLethal;
        showNotification(g_modLethal ? "Damage Received Modifier: Mod Damage Lethal"
                                     : "Damage Received Modifier: Mod Damage Not Lethal");
        logLine(g_modLethal ? "DamageReceivedModifier: ModDamageLethal turned ON by hotkey"
                               : "DamageReceivedModifier: ModDamageLethal turned OFF by hotkey");
    }
}

static void announceLoaded() {
    showNotification(g_enabled ? "Damage Received Modifier: Loaded" : "Damage Received Modifier: Loaded (Disabled)");
    logLine("DamageReceivedModifier: loaded v" DRM_VERSION_STR);
}

// ---- Telling game-script health changes from real hits ----
// ViceHook's nativeWatch calls onWatch after a game script calls one of these natives. Drugs, pills, arrests and
// story beats set health this way; the mod must not amplify those. onWatch runs on other threads and may call no
// natives, so it only stores a frame number (and, with LogSources=1, copies the call into a ring buffer that
// scriptMain writes out). Calls made by plugins (including this one) are not shown by nativeWatch.
static std::atomic<uint64_t> g_meA{0}, g_meB{0};   // the player ped, for the watcher to compare
static std::atomic<uint32_t> g_frame{0};
static std::atomic<uint32_t> g_scriptSetFrame{0};   // frame of the last game-script SET_ENTITY_HEALTH on the player (0 = never)
static std::atomic<bool> g_wantRing{false};         // LogSources: also keep each call for the log
struct WatchRec { std::atomic<int> ready; uint64_t id; uint64_t c[4]; uint32_t frame; };
static WatchRec g_ring[64];
static std::atomic<uint32_t> g_head{0};
static bool g_watching = false;

struct WatchedNative { uint64_t id; const char* name; };
static const WatchedNative kWatched[] = {
    { 0x742054EA53D89812ull, "SET_ENTITY_HEALTH" },
};

static void onWatch(uint64_t id, const uint64_t* args, int argc, const uint64_t*) {
    if (argc < 2 || args[0] != g_meA.load() || args[1] != g_meB.load()) return;   // not about the player
    g_scriptSetFrame.store(g_frame.load());           // the mod skips its extra for the next couple of frames
    if (!g_wantRing.load()) return;
    uint32_t i = g_head.fetch_add(1);
    WatchRec& r = g_ring[i & 63];
    r.ready.store(0);
    r.id = id;
    for (int k = 0; k < 4; k++) r.c[k] = (argc > 2 + k) ? args[2 + k] : 0;
    r.frame = g_frame.load();
    r.ready.store(1);
}

static void startWatching() {
    g_watching = true;
    for (const WatchedNative& w : kWatched) {
        BOOL ok = nativeWatch(w.id, onWatch);
        char l[128];
        snprintf(l, sizeof(l), "DamageReceivedModifier: watching %s: %s", w.name, ok ? "yes" : "NO (refused; script-set health can't be told from damage)");
        if (g_log || g_logSources || !ok) logLine(l);
    }
}

static void drainWatch(uint32_t& tail) {
    uint32_t head = g_head.load();
    if (head - tail > 64) tail = head - 64;
    while (tail != head) {
        WatchRec& r = g_ring[tail & 63];
        if (!r.ready.load()) break;                       // being written; next frame
        const char* name = "?";
        for (const WatchedNative& w : kWatched) if (w.id == r.id) name = w.name;
        float f; uint32_t bits = (uint32_t)r.c[0]; memcpy(&f, &bits, 4);
        char l[256];
        snprintf(l, sizeof(l), "DamageReceivedModifier: [script f=%u] %s on player: arg2=%lld arg3=%lld arg4=%lld arg5=%lld (arg2 as float %.2f)",
                 r.frame, name, (long long)(int)r.c[0], (long long)(int)r.c[1], (long long)(int)r.c[2], (long long)(int)r.c[3], f);
        logLine(l);
        tail++;
    }
}

// ---- Working out what hurt the player ----
// The game keeps "last damaged by" flags on the player; they stay set until cleared, so scriptMain clears them
// once things have been quiet for a few frames. Observed in testing:
//   car/bike/helicopter hits  veh      explosions  expl      burning  fire (after ~0.6 s)
//   fists, knives, animals    melee    falls/bailing out/tumbling  fall or ragdoll with no ped
//   bullets                   ped (and armor drops)           drowning  nothing at all
struct Signals { BOOL byPed, byVeh, byObj, onFire, explNear, falling, ragdoll, melee, inVeh; };

static void readSignals(Ped me, Signals& s) {
    s.byPed   = ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_PED(me);
    s.byVeh   = ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_VEHICLE(me);
    s.byObj   = ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_OBJECT(me);
    s.onFire  = FIRE::IS_ENTITY_ON_FIRE(me);
    Vector3 pos = ENTITY::GET_ENTITY_COORDS(me, FALSE);
    s.explNear = FIRE::IS_EXPLOSION_IN_SPHERE(-1, pos, 15.0f);
    s.falling = PED::IS_PED_FALLING(me);
    s.ragdoll = PED::IS_PED_RAGDOLL(me);
    s.melee   = PED::IS_PED_IN_MELEE_COMBAT(me);
    s.inVeh   = PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE);
}

// Order matters: the most specific signal wins. Body armor only soaks bullets (fists, fire, falls, crashes and animal
// bites went straight to health in testing), so an armor drop on a hit that isn't one of the specific kinds below is a
// bullet even if a melee flag is left over from an earlier fight.
static Src classify(const Signals& s, bool armorDropped) {
    if (s.byVeh)    return SRC_VEHICLE;
    if (s.explNear) return SRC_EXPLOSION;
    if (s.onFire)   return SRC_FIRE;
    if (armorDropped) return SRC_GUNSHOT;
    if (s.melee)    return SRC_MELEE;
    if (s.falling || (s.ragdoll && !s.byPed)) return SRC_FALL;
    if (s.byPed)    return SRC_GUNSHOT;
    return SRC_OTHER;
}

// Diagnostic only (LogSources=1): writes which "what hurt me" signals are true.
// It never changes any damage.
static void logSourceSnapshot(const Signals& s, const char* tag, float hDrop, float aDrop, DWORD fallAgoMs) {
    char l[256];
    snprintf(l, sizeof(l),
        "DamageReceivedModifier: [src %s f=%u] health -%.1f armor -%.1f | ped=%d veh=%d obj=%d fire=%d expl=%d fall=%d ragdoll=%d melee=%d inVeh=%d fallAgo=%ums",
        tag, g_frame.load(), hDrop, aDrop, s.byPed, s.byVeh, s.byObj, s.onFire, s.explNear, s.falling, s.ragdoll,
        s.melee, s.inVeh, (unsigned)fallAgoMs);
    logLine(l);
}

static void scriptMain() {
    // ini path = this plugin's path with .asi replaced by .ini
    GetModuleFileNameA(g_module, g_iniPath, MAX_PATH);
    char* dot = strrchr(g_iniPath, '.');
    if (dot) strcpy_s(dot, g_iniPath + MAX_PATH - dot, ".ini");
    loadConfig(false);

    Ped   lastPed;                         // zero-initialised ("none")
    float lastHealth = -1.0f;
    float lastArmor  = -1.0f;
    float carry = 0.0f;                    // fractional health damage not yet applied
    bool  announced = false;
    DWORD lastFallTick = 0;                // last time we were falling or ragdolled (LogSources only)
    int   snapFrames = -1;                 // frames since a diagnostic snapshot started (-1 = idle)
    float snapH = 0.0f, snapA = 0.0f;
    int   framesSinceDrop = 1000;          // frames since health or armor last dropped
    DWORD lastCheck = GetTickCount();
    uint32_t watchTail = 0;

    for (;;) {
        g_frame++;
        // Re-read the ini if it changed (checked once a second).
        DWORD now = GetTickCount();
        if (now - lastCheck >= 1000) {
            lastCheck = now;
            FILETIME t;
            if (readStamp(t) && CompareFileTime(&t, &g_iniStamp) != 0)
                loadConfig(true);
        }

        Ped me = PLAYER::PLAYER_PED_ID();
        g_meA.store(me.a); g_meB.store(me.b);
        g_wantRing.store(g_logSources);
        if (!g_watching) startWatching();                // always: the mod needs to know about script health changes
        if (g_logSources) drainWatch(watchTail);

        // Say the mod loaded once the player exists (so the message isn't
        // lost behind a loading screen).
        if (!announced && me.valid()) {
            announced = true;
            announceLoaded();
        }

        float hp    = (float)ENTITY::GET_ENTITY_HEALTH(me);
        float armor = PED::VI_GET_PED_VITAL(me, kArmorVital);

        // Reset when the player ped changes (character switch, respawn).
        if (me != lastPed) {
            lastPed = me;
            lastHealth = hp;
            lastArmor = armor;
            carry = 0.0f;
        }

        // What changed since last frame. A frame where health reaches 0 is a death, not a hit: the game clears armor
        // when you die, which must not look like an armor hit.
        bool healthDropped = lastHealth > 0.0f && hp > 0.0f && hp < lastHealth;
        bool armorDropped  = hp > 0.0f && lastArmor >= 0.0f && armor >= 0.0f && armor < lastArmor;
        if (healthDropped || armorDropped) framesSinceDrop = 0;
        else if (framesSinceDrop < 1000) framesSinceDrop++;

        // Heals (pills, adrenaline, medkits): log what health actually became. Only a rise of 5 or more in one frame,
        // or any rise right after a game script set health, is logged; slow regeneration is too small to show up.
        if ((g_log || g_logSources) && lastHealth > 0.0f && hp > lastHealth) {
            uint32_t sfHeal = g_scriptSetFrame.load();
            bool healByScript = sfHeal != 0 && (uint32_t)(g_frame.load() - sfHeal) <= 2;
            if (healByScript || hp - lastHealth >= 5.0f) {
                char l[160];
                snprintf(l, sizeof(l), "DamageReceivedModifier: [heal f=%u] health %.1f -> %.1f (+%.1f, armor %.1f)%s",
                         g_frame.load(), lastHealth, hp, hp - lastHealth, armor,
                         healByScript ? " (a game script set health)" : "");
                logLine(l);
            }
        }

        // Diagnostic: what do the "damaged by" signals say when we get hurt?
        if (g_logSources) {
            DWORD tNow = GetTickCount();
            if (PED::IS_PED_FALLING(me) || PED::IS_PED_RAGDOLL(me)) lastFallTick = tNow;
            float rawH = healthDropped ? lastHealth - hp : 0.0f;
            float rawA = armorDropped  ? lastArmor - armor : 0.0f;
            DWORD fallAgo = lastFallTick ? (tNow - lastFallTick) : 99999;
            if (snapFrames < 0 && (rawH > 0.0f || rawA > 0.0f)) {
                snapFrames = 0; snapH = rawH; snapA = rawA;
                Signals s; readSignals(me, s);
                logSourceSnapshot(s, "hit", rawH, rawA, fallAgo);
            } else if (snapFrames >= 0) {
                snapFrames++;
                if (snapFrames == 3 || snapFrames == 12) {
                    Signals s; readSignals(me, s);
                    logSourceSnapshot(s, snapFrames == 3 ? "+3f" : "+12f", snapH, snapA, fallAgo);
                }
                if (snapFrames >= 12) snapFrames = -1;
            }
        }

        // A hit that takes health to 0 gets no extra (nothing is left to take), but it is logged so a death shows up in
        // the log: with Log=1 or LogSources=1, whether or not the mod is on. (A death caused by the mod's own extra is
        // logged below as [mod-lethal].)
        if ((g_log || g_logSources) && lastHealth > 0.0f && hp <= 0.0f) {
            uint32_t sf = g_scriptSetFrame.load();
            bool byScript = sf != 0 && (uint32_t)(g_frame.load() - sf) <= 2;
            char l[200];
            snprintf(l, sizeof(l), "DamageReceivedModifier: [lethal f=%u] health %.1f -> %.1f (armor %.1f)%s",
                     g_frame.load(), lastHealth, hp, armor, byScript ? " (a game script set health just before)" : "");
            logLine(l);
            if (g_logSources) {
                DWORD fallAgoMs = lastFallTick ? (GetTickCount() - lastFallTick) : 99999;
                Signals s; readSignals(me, s);
                logSourceSnapshot(s, "lethal", lastHealth, 0.0f, fallAgoMs);
            }
        }

        // While the mod is off, still log the hits (with Log=1) so you can see
        // the damage the game dealt: no extra is applied.
        if (!g_enabled && g_log) {
            if (armorDropped) {
                char l[160];
                snprintf(l, sizeof(l), "DamageReceivedModifier: [off] armor drop %.1f, no extra (armor %.1f -> %.1f)",
                         lastArmor - armor, lastArmor, armor);
                logLine(l);
            }
            if (healthDropped) {
                Signals s; readSignals(me, s);
                char l[160];
                snprintf(l, sizeof(l), "DamageReceivedModifier: [off] drop %.1f (%s), no extra (health %.1f -> %.1f, armor %.1f)",
                         lastHealth - hp, kSrcName[classify(s, armorDropped)], lastHealth, hp, armor);
                logLine(l);
            }
        }

        // Armor: boost what the vest soaks (ArmorPercent). If the vest runs
        // out, the rest of the extra damage spills over to health as-is.
        float spill = 0.0f;
        if (g_enabled && g_armorFactor > 0.0f && armorDropped) {
            float aDrop  = lastArmor - armor;
            float aExtra = aDrop * g_armorFactor;
            float take   = aExtra < armor ? aExtra : armor;
            spill = aExtra - take;
            if (take > 0.0f) {
                float newArmor = armor - take;
                PED::VI_SET_PED_VITAL(me, newArmor, kArmorVital);
                armor = newArmor;
            }
            if (g_log) {
                char l[128];
                snprintf(l, sizeof(l), "DamageReceivedModifier: armor drop %.1f extra %.1f (armor %.1f -> %.1f, spill %.1f)",
                         aDrop, aExtra, armor + take, armor, spill);
                logLine(l);
            }
        }
        lastArmor = armor;

        // Health: boost any drop by the percentage for what caused it, plus anything spilled over from armor.
        if (g_enabled && lastHealth > 0.0f && hp > 0.0f && (hp < lastHealth || spill > 0.0f)) {
            float drop  = hp < lastHealth ? lastHealth - hp : 0.0f;
            // A game script just set the player's health (story beats, drugs, pills, arrests): that is not a hit,
            // so it gets no extra. Armor spill-over is real damage and still applies.
            uint32_t sf = g_scriptSetFrame.load();
            bool byScript = sf != 0 && (uint32_t)(g_frame.load() - sf) <= 2;
            if (byScript && drop > 0.0f) {
                if (g_log) {
                    char l[128];
                    snprintf(l, sizeof(l), "DamageReceivedModifier: script set health, no extra for drop %.1f (health %.1f -> %.1f)",
                             drop, lastHealth, hp);
                    logLine(l);
                }
                drop = 0.0f;
                carry = 0.0f;
            }

            Src src = SRC_OTHER;
            float factor = 0.0f;
            if (drop > 0.0f) {
                Signals s; readSignals(me, s);
                src = classify(s, armorDropped);
                factor = g_srcFactor[src];
                if (drop >= kGuardMinDrop && hp <= kGuardLeftMax && src != SRC_EXPLOSION) {
                    if (g_log) {
                        char l[160];
                        snprintf(l, sizeof(l), "DamageReceivedModifier: [guard f=%u] drop %.1f left %.1f HP, looks scripted: no extra",
                                 g_frame.load(), drop, hp);
                        logLine(l);
                    }
                    factor = 0.0f;
                    carry = 0.0f;
                }
            }
            float extra = drop * factor + spill + carry;
            int   whole = (int)extra;
            carry = extra - (float)whole;

            // The extra may not finish you off (ModDamageLethal=0): leave at least 1 HP.
            if (!g_modLethal && (float)whole > hp - 1.0f) {
                int keep = (int)(hp - 1.0f);
                if (keep < 0) keep = 0;
                if (g_log && whole > keep) {
                    char l[128];
                    snprintf(l, sizeof(l), "DamageReceivedModifier: extra %d limited to %d so it can't kill (health %.1f)",
                             whole, keep, hp);
                    logLine(l);
                }
                whole = keep;
                carry = 0.0f;
            }

            float newHp = hp - (float)whole;
            if (newHp < 0.0f) newHp = 0.0f;

            if (g_log && (drop > 0.0f || whole > 0)) {
                char l[200];
                if (drop > 0.0f)
                    snprintf(l, sizeof(l), "DamageReceivedModifier: drop %.1f (%s +%g%%) extra %d (health %.1f -> %.1f, armor %.1f)",
                             drop, kSrcName[src], g_srcPct[src], whole, hp, newHp, armor);
                else
                    snprintf(l, sizeof(l), "DamageReceivedModifier: armor spill extra %d (health %.1f -> %.1f, armor %.1f)",
                             whole, hp, newHp, armor);
                logLine(l);
            }
            if ((g_log || g_logSources) && whole > 0 && newHp <= 0.0f) {
                char l[200];
                snprintf(l, sizeof(l), "DamageReceivedModifier: [mod-lethal f=%u] the extra finished you: health %.1f -> 0 (hit %.1f, extra %d, %s)",
                         g_frame.load(), hp, drop, whole, drop > 0.0f ? kSrcName[src] : "armor spill");
                logLine(l);
            }

            if (whole > 0) {
                // natives.h: SET_ENTITY_HEALTH(Entity, int, Entity p2, BOOL p3, BOOL p4)
                // p2 is probably the damage source; pass a null entity.
                Entity none;                   // all zero = none
                ENTITY::SET_ENTITY_HEALTH(me, (int)newHp, none, FALSE, FALSE);
                hp = newHp;
            }
        }

        if (hp > lastHealth) carry = 0.0f;     // healed: drop any leftover fraction
        lastHealth = hp;

        // Keep the "damaged by" flags clean: clear them once nothing has hurt us for a few frames (a hit can show up
        // as armor first and health a frame or two later, so they are kept until then). Not while a LogSources
        // snapshot is still waiting to be written.
        if (me.valid() && framesSinceDrop >= 4 && !(g_logSources && snapFrames >= 0))
            ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY(me);

        WAIT(0);
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        scriptRegister(module, scriptMain);
        keyboardHandlerRegister(onKey);
    }
    if (reason == DLL_PROCESS_DETACH) {
        keyboardHandlerUnregister(onKey);
        scriptUnregister(module);
    }
    return TRUE;
}
