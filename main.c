#include "raylib.h"
#include "zombie_pack.h"
#include "pack_assets.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ARENA_W 960
#define ARENA_H 600
#define WALL_THICK 36.0f
#define TOP_WALL 66.0f

#define MAX_OBSTACLES 8
#define MAX_WAVES 2
#define MAX_WAVE_SPAWNS 10
#define MAX_ENEMIES 40
#define MAX_PROJS 180
#define MAX_SHOCKWAVES 32
#define MAX_PARTICLES 320
#define MAX_POPUPS 64
#define MAX_PICKUPS 20
#define LEVEL_COUNT 4

// -----------------------------------------------------------------------------
// Math & Collision Helpers
// -----------------------------------------------------------------------------
static float clampf(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static float randf(float lo, float hi) {
    return lo + ((float)GetRandomValue(0, 10000) / 10000.0f) * (hi - lo);
}

static float dist2D(float x1, float y1, float x2, float y2) {
    return hypotf(x2 - x1, y2 - y1);
}

static bool resolveCircleRect(Vector2 *pos, float radius, Rectangle rect) {
    float closestX = clampf(pos->x, rect.x, rect.x + rect.width);
    float closestY = clampf(pos->y, rect.y, rect.y + rect.height);
    float dx = pos->x - closestX;
    float dy = pos->y - closestY;
    float d2 = dx * dx + dy * dy;
    if (d2 >= radius * radius) return false;

    float d = sqrtf(d2);
    if (d > 0.0001f) {
        float overlap = radius - d;
        pos->x += (dx / d) * overlap;
        pos->y += (dy / d) * overlap;
    } else {
        float leftPen = fabsf(pos->x - rect.x);
        float rightPen = fabsf(rect.x + rect.width - pos->x);
        float topPen = fabsf(pos->y - rect.y);
        float botPen = fabsf(rect.y + rect.height - pos->y);
        float minPen = fminf(fminf(leftPen, rightPen), fminf(topPen, botPen));
        if (minPen == leftPen) pos->x = rect.x - radius;
        else if (minPen == rightPen) pos->x = rect.x + rect.width + radius;
        else if (minPen == topPen) pos->y = rect.y - radius;
        else pos->y = rect.y + rect.height + radius;
    }
    return true;
}

static bool pointInRectPad(Vector2 p, Rectangle r, float pad) {
    return p.x >= r.x - pad && p.x <= r.x + r.width + pad &&
           p.y >= r.y - pad && p.y <= r.y + r.height + pad;
}

static void drawTextShadow(const char *text, int x, int y, int fontSize, Color color) {
    DrawText(text, x + 2, y + 2, fontSize, (Color){ 8, 10, 18, color.a });
    DrawText(text, x, y, fontSize, color);
}

static void drawTextCentered(const char *text, int centerX, int y, int fontSize, Color color) {
    int w = MeasureText(text, fontSize);
    drawTextShadow(text, centerX - w / 2, y, fontSize, color);
}

// -----------------------------------------------------------------------------
// Sprite Atlas (ZombiePack spritesheet + Pixel-Art Humans, Guns, HUD)
// -----------------------------------------------------------------------------
typedef enum {
    DIR_DOWN = 0,
    DIR_UP,
    DIR_LEFT,
    DIR_RIGHT
} FacingDir;

typedef enum {
    GUN_PISTOL = 0,
    GUN_REVOLVER,
    GUN_SMG,
    GUN_SHOTGUN,
    GUN_SNIPER,
    GUN_ROCKET,
    GUN_COUNT
} GunId;

typedef struct {
    char ch;
    Color col;
} PalEntry;

typedef struct {
    Texture2D zombieSheet;    // 256x256 (8x8 grid of 32x32 sprites from ZombiePack)
    Texture2D humanIdle[2];   // 384x384 (8x6 grid of 48x64 frames: Female & Male Adventurers)
    Texture2D humanWalk[2];   // 384x384 (8x6 grid of 48x64 frames: Female & Male Adventurers)
    Texture2D guns[GUN_COUNT];
    Texture2D hudHeartBox;    // 15x15 pixel icon frame (Image 4)
    Texture2D hudSkullBox;    // 15x15 pixel icon frame (Image 5)
    Texture2D vehPolice;
    Texture2D vehTaxi;
    Texture2D vehAmbulance;
    Texture2D vehJeep;
    Texture2D vehBus;
    Texture2D vehTaxiBurnt;
    Texture2D treeSheet;      // 128x160 (4x5 grid of 32x32 RetroTrees)
    Texture2D bldg1;
    Texture2D bldg2;
    Texture2D bldg3;
    Texture2D propHydrant;
    Texture2D propTrash;
    Texture2D propLamp;
    Texture2D propVending;
} SpriteAtlas;

static Texture2D loadTexMem(const unsigned char *data, int len) {
    Image img = LoadImageFromMemory(".png", data, len);
    Texture2D tex = LoadTextureFromImage(img);
    SetTextureFilter(tex, TEXTURE_FILTER_POINT);
    UnloadImage(img);
    return tex;
}

static Texture2D buildPixelTex(const char *const *rows, int rowCount, const PalEntry *pal, int palCount) {
    int w = 0;
    for (int y = 0; y < rowCount; ++y) {
        int len = (int)strlen(rows[y]);
        if (len > w) w = len;
    }
    Image img = GenImageColor(w, rowCount, BLANK);
    for (int y = 0; y < rowCount; ++y) {
        int len = (int)strlen(rows[y]);
        for (int x = 0; x < len; ++x) {
            char ch = rows[y][x];
            if (ch == '.' || ch == ' ') continue;
            for (int p = 0; p < palCount; ++p) {
                if (pal[p].ch == ch) {
                    ImageDrawPixel(&img, x, y, pal[p].col);
                    break;
                }
            }
        }
    }
    Texture2D tex = LoadTextureFromImage(img);
    SetTextureFilter(tex, TEXTURE_FILTER_POINT);
    UnloadImage(img);
    return tex;
}

static void initAtlas(SpriteAtlas *at) {
    // 1. Load ZombiePack spritesheet from embedded PNG memory
    at->zombieSheet = loadTexMem(ZOMBIE_PACK_PNG, ZOMBIE_PACK_PNG_LEN);

    // 2. Load Female & Male Adventurer spritesheets (384x384 = 8 cols x 6 rows of 48x64)
    at->humanIdle[0] = loadTexMem(ASSET_FEMALE_IDLE_DATA, ASSET_FEMALE_IDLE_LEN);
    at->humanWalk[0] = loadTexMem(ASSET_FEMALE_WALK_DATA, ASSET_FEMALE_WALK_LEN);
    at->humanIdle[1] = loadTexMem(ASSET_MALE_IDLE_DATA, ASSET_MALE_IDLE_LEN);
    at->humanWalk[1] = loadTexMem(ASSET_MALE_WALK_DATA, ASSET_MALE_WALK_LEN);

    // 3. Load TopDown Vehicles, CityPack buildings/props, and RetroTrees
    at->vehPolice    = loadTexMem(ASSET_VEH_POLICE_DATA, ASSET_VEH_POLICE_LEN);
    at->vehTaxi      = loadTexMem(ASSET_VEH_TAXI_DATA, ASSET_VEH_TAXI_LEN);
    at->vehAmbulance = loadTexMem(ASSET_VEH_AMBULANCE_DATA, ASSET_VEH_AMBULANCE_LEN);
    at->vehJeep      = loadTexMem(ASSET_VEH_JEEP_DATA, ASSET_VEH_JEEP_LEN);
    at->vehBus       = loadTexMem(ASSET_VEH_BUS_DATA, ASSET_VEH_BUS_LEN);
    at->vehTaxiBurnt = loadTexMem(ASSET_VEH_TAXI_BURNT_DATA, ASSET_VEH_TAXI_BURNT_LEN);
    at->treeSheet    = loadTexMem(ASSET_RETRO_TREES_DATA, ASSET_RETRO_TREES_LEN);
    at->bldg1        = loadTexMem(ASSET_BLDG_1_DATA, ASSET_BLDG_1_LEN);
    at->bldg2        = loadTexMem(ASSET_BLDG_2_DATA, ASSET_BLDG_2_LEN);
    at->bldg3        = loadTexMem(ASSET_BLDG_3_DATA, ASSET_BLDG_3_LEN);
    at->propHydrant  = loadTexMem(ASSET_PROP_HYDRANT_DATA, ASSET_PROP_HYDRANT_LEN);
    at->propTrash    = loadTexMem(ASSET_PROP_TRASH_DATA, ASSET_PROP_TRASH_LEN);
    at->propLamp     = loadTexMem(ASSET_PROP_LAMP_DATA, ASSET_PROP_LAMP_LEN);
    at->propVending  = loadTexMem(ASSET_PROP_VENDING_DATA, ASSET_PROP_VENDING_LEN);

    // 4. Guns (Image 3: Pistol, Revolver, Tommy Gun SMG, Pump Shotgun, Scoped Rifle, Rocket Launcher)
    const PalEntry gunPal[] = {
        {'K', { 16,  16,  22, 255}},
        {'W', {236, 240, 246, 255}},
        {'S', {144, 152, 166, 255}},
        {'s', { 82,  88, 102, 255}},
        {'B', {132,  76,  32, 255}},
        {'b', { 86,  46,  18, 255}},
        {'G', { 72,  92,  42, 255}},
        {'g', { 46,  60,  26, 255}},
        {'R', {176,  36,  36, 255}}
    };

    const char *pistolSpr[] = {
        "KKKKKKKKKK..",
        "KWWWWWWWWK..",
        "KSSSSSSSSK..",
        "KsssKKKssK..",
        "KssK.KK.....",
        "KssK........",
        "KKKK........"
    };
    const char *revolverSpr[] = {
        "...K........",
        "..KWWKKKKKK.",
        ".KSSSSSSSSK.",
        "KBBKsssKKKK.",
        "KBbKssKK....",
        "KbbKKKK.....",
        "KKKK........"
    };
    const char *smgSpr[] = {
        "...........K......",
        "......KKKKKKWWWK..",
        ".KKKKKWWWWWWWWWWK.",
        "KBBBBKSSSSSSSSSSK.",
        "KbbbbKKsSKsKssKK..",
        "KbbK..KssKsK......",
        "KKK...KKKKssK.....",
        ".........KKKK....."
    };
    const char *shotgunSpr[] = {
        ".......KKKKKKKKKKK.",
        "...KKKKWWWWWWWWWWWK",
        ".KKBBBKSSSSSSSSSSSK",
        "KBBBBsKssKBBBBKKssK",
        "KbbbK.KK.KbbbbKKKK.",
        "KKKK......KKKK....."
    };
    const char *sniperSpr[] = {
        "......KKKKWKK........",
        ".....KWWWWWWWK.......",
        ".....KssssssKK.......",
        ".KKKKKKKSSSKKKKKKKKKK",
        "KBBBBBBSSSSSSSSSSSSSK",
        "KbbbbbbssKKssssssssKK",
        "KbbbKKK..KK..........",
        "KKKK................."
    };
    const char *rocketSpr[] = {
        "..KKKKKKKKKKK...",
        ".KWWWWWWWWWWWKK.",
        "KGGGGGGGGGGGGGRK",
        "KGGGGGGGGGGGGRRK",
        "KgggggggggggGRRK",
        ".KggggggggggKKK.",
        "..KKKsKKsKKKK...",
        "....KK..KK......"
    };

    at->guns[GUN_PISTOL]   = buildPixelTex(pistolSpr, 7, gunPal, 9);
    at->guns[GUN_REVOLVER] = buildPixelTex(revolverSpr, 7, gunPal, 9);
    at->guns[GUN_SMG]      = buildPixelTex(smgSpr, 8, gunPal, 9);
    at->guns[GUN_SHOTGUN]  = buildPixelTex(shotgunSpr, 6, gunPal, 9);
    at->guns[GUN_SNIPER]   = buildPixelTex(sniperSpr, 8, gunPal, 9);
    at->guns[GUN_ROCKET]   = buildPixelTex(rocketSpr, 8, gunPal, 9);

    // 5. HUD Heart Box (Image 4) & Boss Skull Box (Image 5)
    const PalEntry hudPal[] = {
        {'K', { 26,  10,  22, 255}},
        {'P', { 82,  30,  56, 255}},
        {'M', {132,  46,  78, 255}},
        {'B', { 20,   8,  16, 255}},
        {'H', {176,  42,  66, 255}},
        {'h', {126,  24,  44, 255}},
        {'C', {168,  92,  44, 255}},
        {'c', {122,  60,  28, 255}}
    };

    const char *heartBox[] = {
        ".KKKKKKKKKKKKK.",
        "KPPPPPPPPPPPPPK",
        "KPMMMMMMMMMMMPK",
        "KPMBBBBBBBBBMPK",
        "KPMBHHBBHHBBMPK",
        "KPMBHHHBBHHBMPK",
        "KPMBHHHHHHHhMPK",
        "KPMBHHHHHHHhMPK",
        "KPMBBHHHHHhBMPK",
        "KPMBBBHHHhBBMPK",
        "KPMBBBBHhBBBMPK",
        "KPMBBBBBBBBBMPK",
        "KPMMMMMMMMMMMPK",
        "KPPPPPPPPPPPPPK",
        ".KKKKKKKKKKKKK."
    };
    const char *skullBox[] = {
        ".KKKKKKKKKKKKK.",
        "KPPPPPPPPPPPPPK",
        "KPCCCCCCCCCCCPK",
        "KPCBBBBBBBBBCPK",
        "KPCBBBCCCBBBCPK",
        "KPCBBCCCCCBBCPK",
        "KPCBCBBCCBBCBPK",
        "KPCBCCCCCCCBCPK",
        "KPCBBcCCCcBBCPK",
        "KPCBBCBCBCBBCPK",
        "KPCCBBBBBBBCCPK",
        "KPCBBBBBBBBBCPK",
        "KPCCCCCCCCCCCPK",
        "KPPPPPPPPPPPPPK",
        ".KKKKKKKKKKKKK."
    };

    at->hudHeartBox = buildPixelTex(heartBox, 15, hudPal, 8);
    at->hudSkullBox = buildPixelTex(skullBox, 15, hudPal, 8);
}

static void unloadAtlas(SpriteAtlas *at) {
    UnloadTexture(at->zombieSheet);
    for (int c = 0; c < 2; ++c) {
        UnloadTexture(at->humanIdle[c]);
        UnloadTexture(at->humanWalk[c]);
    }
    UnloadTexture(at->vehPolice);
    UnloadTexture(at->vehTaxi);
    UnloadTexture(at->vehAmbulance);
    UnloadTexture(at->vehJeep);
    UnloadTexture(at->vehBus);
    UnloadTexture(at->vehTaxiBurnt);
    UnloadTexture(at->treeSheet);
    UnloadTexture(at->bldg1);
    UnloadTexture(at->bldg2);
    UnloadTexture(at->bldg3);
    UnloadTexture(at->propHydrant);
    UnloadTexture(at->propTrash);
    UnloadTexture(at->propLamp);
    UnloadTexture(at->propVending);
    for (int g = 0; g < GUN_COUNT; ++g) UnloadTexture(at->guns[g]);
    UnloadTexture(at->hudHeartBox);
    UnloadTexture(at->hudSkullBox);
}

// -----------------------------------------------------------------------------
// Procedural Audio System (raylib Wave -> Sound)
// -----------------------------------------------------------------------------
typedef enum {
    SND_PISTOL = 0,
    SND_REVOLVER,
    SND_SMG,
    SND_SHOTGUN,
    SND_SNIPER,
    SND_ROCKET,
    SND_EXPLODE,
    SND_HIT,
    SND_PLAYER_HURT,
    SND_ZOMBIE_SHOOT,
    SND_HEAL,
    SND_BOSS_ROAR,
    SND_LEVEL_CLEAR,
    SND_VICTORY,
    SND_GAME_OVER,
    SND_COUNT
} SoundId;

typedef enum {
    WAVE_SQUARE = 0,
    WAVE_TRIANGLE,
    WAVE_SINE,
    WAVE_SAW,
    WAVE_NOISE
} WaveKind;

typedef struct {
    float f0;
    float f1;
    float dur;
    float vol;
    WaveKind kind;
} ToneSeg;

typedef struct {
    Sound sounds[SND_COUNT];
    bool ready;
    bool muted;
} SoundSystem;

static Sound synthSound(const ToneSeg *segs, int segCount) {
    const int sampleRate = 22050;
    int totalSamples = 0;
    for (int i = 0; i < segCount; ++i) {
        int c = (int)(segs[i].dur * sampleRate);
        totalSamples += (c > 0) ? c : 1;
    }

    int16_t *samples = (int16_t *)malloc((size_t)totalSamples * sizeof(int16_t));
    if (!samples) {
        Sound empty = {0};
        return empty;
    }

    uint32_t rng = 0xCAFEBABEu;
    int writeIdx = 0;
    for (int s = 0; s < segCount; ++s) {
        int count = (int)(segs[s].dur * sampleRate);
        if (count < 1) count = 1;
        float phase = 0.0f;
        for (int i = 0; i < count; ++i) {
            float t = (float)i / (float)count;
            float freq = segs[s].f0 + (segs[s].f1 - segs[s].f0) * t;
            phase += freq / (float)sampleRate;
            phase -= floorf(phase);

            float env = 1.0f;
            if (t < 0.05f) env = t / 0.05f;
            else if (t > 0.72f) env = (1.0f - t) / 0.28f;

            float val = 0.0f;
            switch (segs[s].kind) {
                case WAVE_SQUARE:   val = (phase < 0.5f) ? 1.0f : -1.0f; break;
                case WAVE_TRIANGLE: val = 1.0f - 4.0f * fabsf(phase - 0.5f); break;
                case WAVE_SINE:     val = sinf(phase * 2.0f * PI); break;
                case WAVE_SAW:      val = 2.0f * phase - 1.0f; break;
                case WAVE_NOISE:
                    rng = rng * 1664525u + 1013904223u;
                    val = ((float)((rng >> 16) & 0xFFFF) / 32767.5f) - 1.0f;
                    break;
            }
            float clamped = clampf(val * segs[s].vol * env, -1.0f, 1.0f);
            samples[writeIdx++] = (int16_t)(clamped * 28000.0f);
        }
    }

    Wave w = {0};
    w.frameCount = (unsigned int)totalSamples;
    w.sampleRate = sampleRate;
    w.sampleSize = 16;
    w.channels = 1;
    w.data = samples;

    Sound snd = LoadSoundFromWave(w);
    free(samples);
    return snd;
}

static void initAudio(SoundSystem *au) {
    memset(au, 0, sizeof(*au));
    InitAudioDevice();
    if (!IsAudioDeviceReady()) return;
    au->ready = true;

    const ToneSeg sPistol[]   = {{520, 140, 0.07f, 0.22f, WAVE_SQUARE}, {1500, 600, 0.05f, 0.16f, WAVE_NOISE}};
    const ToneSeg sRevolver[] = {{390, 95,  0.11f, 0.26f, WAVE_SAW},    {1350, 420, 0.09f, 0.20f, WAVE_NOISE}};
    const ToneSeg sSmg[]      = {{640, 210, 0.05f, 0.18f, WAVE_SQUARE}, {1800, 900, 0.04f, 0.14f, WAVE_NOISE}};
    const ToneSeg sShotgun[]  = {{280, 65,  0.14f, 0.28f, WAVE_SAW},    {1200, 320, 0.14f, 0.24f, WAVE_NOISE}};
    const ToneSeg sSniper[]   = {{820, 110, 0.14f, 0.26f, WAVE_SAW},    {2200, 450, 0.12f, 0.20f, WAVE_NOISE}};
    const ToneSeg sRocket[]   = {{340, 140, 0.18f, 0.20f, WAVE_NOISE},  {240, 90,  0.18f, 0.18f, WAVE_TRIANGLE}};
    const ToneSeg sExplode[]  = {{140, 38,  0.30f, 0.32f, WAVE_SAW},    {550, 120, 0.28f, 0.28f, WAVE_NOISE}};
    const ToneSeg sHit[]      = {{200, 85,  0.06f, 0.22f, WAVE_TRIANGLE}};
    const ToneSeg sHurt[]     = {{210, 75,  0.17f, 0.28f, WAVE_SAW},    {800, 300, 0.14f, 0.18f, WAVE_NOISE}};
    const ToneSeg sZShoot[]   = {{460, 220, 0.10f, 0.18f, WAVE_TRIANGLE}};
    const ToneSeg sHeal[]     = {{523.25f, 659.25f, 0.08f, 0.22f, WAVE_SINE}, {783.99f, 1046.5f, 0.13f, 0.24f, WAVE_SINE}};
    const ToneSeg sRoar[]     = {{130, 56,  0.42f, 0.32f, WAVE_SAW},    {500, 180, 0.34f, 0.20f, WAVE_NOISE}};
    const ToneSeg sClear[]    = {
        {523.25f, 523.25f, 0.09f, 0.24f, WAVE_TRIANGLE},
        {659.25f, 659.25f, 0.09f, 0.24f, WAVE_TRIANGLE},
        {783.99f, 783.99f, 0.09f, 0.24f, WAVE_TRIANGLE},
        {1046.5f, 1046.5f, 0.24f, 0.28f, WAVE_TRIANGLE}
    };
    const ToneSeg sVictory[] = {
        {523.25f, 523.25f, 0.08f, 0.24f, WAVE_TRIANGLE},
        {659.25f, 659.25f, 0.08f, 0.24f, WAVE_TRIANGLE},
        {783.99f, 783.99f, 0.08f, 0.24f, WAVE_TRIANGLE},
        {1046.5f, 1046.5f, 0.12f, 0.26f, WAVE_TRIANGLE},
        {987.77f, 987.77f, 0.08f, 0.24f, WAVE_TRIANGLE},
        {1046.5f, 1046.5f, 0.32f, 0.28f, WAVE_TRIANGLE}
    };
    const ToneSeg sOver[] = {
        {392.0f, 349.0f, 0.16f, 0.24f, WAVE_TRIANGLE},
        {329.6f, 293.7f, 0.16f, 0.24f, WAVE_TRIANGLE},
        {261.6f, 165.0f, 0.32f, 0.26f, WAVE_TRIANGLE}
    };

    au->sounds[SND_PISTOL]       = synthSound(sPistol, 2);
    au->sounds[SND_REVOLVER]     = synthSound(sRevolver, 2);
    au->sounds[SND_SMG]          = synthSound(sSmg, 2);
    au->sounds[SND_SHOTGUN]      = synthSound(sShotgun, 2);
    au->sounds[SND_SNIPER]       = synthSound(sSniper, 2);
    au->sounds[SND_ROCKET]       = synthSound(sRocket, 2);
    au->sounds[SND_EXPLODE]      = synthSound(sExplode, 2);
    au->sounds[SND_HIT]          = synthSound(sHit, 1);
    au->sounds[SND_PLAYER_HURT]  = synthSound(sHurt, 2);
    au->sounds[SND_ZOMBIE_SHOOT] = synthSound(sZShoot, 1);
    au->sounds[SND_HEAL]         = synthSound(sHeal, 2);
    au->sounds[SND_BOSS_ROAR]    = synthSound(sRoar, 2);
    au->sounds[SND_LEVEL_CLEAR]  = synthSound(sClear, 4);
    au->sounds[SND_VICTORY]      = synthSound(sVictory, 6);
    au->sounds[SND_GAME_OVER]    = synthSound(sOver, 3);
}

static void shutdownAudio(SoundSystem *au) {
    if (!au->ready) return;
    for (int i = 0; i < SND_COUNT; ++i) {
        if (IsSoundValid(au->sounds[i])) UnloadSound(au->sounds[i]);
    }
    CloseAudioDevice();
    au->ready = false;
}

static void playSfx(const SoundSystem *au, SoundId id) {
    if (!au->ready || au->muted) return;
    if (IsSoundValid(au->sounds[id])) PlaySound(au->sounds[id]);
}

// -----------------------------------------------------------------------------
// Gun Specs, Zombies & City Levels
// -----------------------------------------------------------------------------
typedef struct {
    const char *name;
    const char *tag;
    float cooldown;
    int pellets;
    float spread;
    float bulletSpeed;
    int damage;
    float knockback;
    bool isRocket;
    Color tracerCol;
    SoundId sfx;
} GunSpec;

// Rocket Launcher reload slowed down (2.15s primary, 3.60s heavy burst) for balance!
static const GunSpec GUN_SPECS[GUN_COUNT] = {
    { "PISTOL",          "Balanced Sidearm",     0.22f, 1, 0.04f, 620.0f, 26, 120.0f, false, {255, 224, 102, 255}, SND_PISTOL   },
    { "REVOLVER",        "High-Caliber Punch",   0.32f, 1, 0.02f, 700.0f, 44, 190.0f, false, {255, 190,  90, 255}, SND_REVOLVER },
    { "TOMMY SMG",       "Rapid-Fire Spray",     0.10f, 1, 0.14f, 580.0f, 16,  70.0f, false, {255, 200,  80, 255}, SND_SMG      },
    { "PUMP SHOTGUN",    "6-Pellet Spread",      0.56f, 6, 0.36f, 520.0f, 15, 175.0f, false, {255, 160,  70, 255}, SND_SHOTGUN  },
    { "SCOPED RIFLE",    "Precision Heavy Shot", 0.48f, 1, 0.00f, 900.0f, 72, 230.0f, false, {140, 235, 255, 255}, SND_SNIPER   },
    { "ROCKET LAUNCHER", "Slow Reload AoE",      2.15f, 1, 0.02f, 410.0f, 74, 280.0f, true,  {255,  90,  60, 255}, SND_ROCKET   }
};

typedef enum {
    ZOM_WALKER = 0,
    ZOM_RUNNER,
    ZOM_SPITTER,
    ZOM_BRUTE,
    ZOM_CHARGER
} ZombieKind;

typedef struct {
    const char *name;
    float radius;
    float scale;
    int hp;
    float speed;
    int damage;
    int score;
    float windup;
    float attackRange;
    float lungeSpeed;
    float preferredDist;
    float projSpeed;
    float cooldown;
} ZombieSpec;

static const ZombieSpec ZOMBIE_SPECS[] = {
    { "Walker Zombie",  17.0f, 1.55f,  45,  78.0f, 14, 100, 0.35f,  44.0f, 190.0f,   0.0f,   0.0f, 1.05f },
    { "Runner Zombie",  16.0f, 1.48f,  36, 128.0f, 12, 130, 0.28f,  42.0f, 225.0f,   0.0f,   0.0f, 0.85f },
    { "Spitter Zombie", 17.0f, 1.55f,  52,  76.0f, 14, 180, 0.50f, 390.0f,   0.0f, 250.0f, 275.0f, 1.70f },
    { "Brute Zombie",   22.0f, 1.95f, 135,  64.0f, 22, 260, 0.50f,  52.0f, 165.0f,   0.0f,   0.0f, 1.30f },
    { "Charger Zombie", 18.0f, 1.65f,  90,  86.0f, 18, 250, 0.60f, 270.0f, 380.0f,   0.0f,   0.0f, 1.75f }
};

static int pickZombieSpriteForKind(ZombieKind kind) {
    static const int walkers[]  = { 0, 6, 7, 8, 9, 19, 27, 28, 29, 31, 32, 44, 47, 48, 60 };
    static const int runners[]  = { 2, 12, 34, 36, 53, 55, 58, 59 };
    static const int spitters[] = { 4, 5, 10, 25, 37, 49, 54, 63 };
    static const int brutes[]   = { 16, 20, 23, 38, 43 };
    static const int chargers[] = { 11, 22, 35, 56, 61 };

    switch (kind) {
        case ZOM_WALKER:  return walkers[GetRandomValue(0, (int)(sizeof(walkers) / sizeof(walkers[0])) - 1)];
        case ZOM_RUNNER:  return runners[GetRandomValue(0, (int)(sizeof(runners) / sizeof(runners[0])) - 1)];
        case ZOM_SPITTER: return spitters[GetRandomValue(0, (int)(sizeof(spitters) / sizeof(spitters[0])) - 1)];
        case ZOM_BRUTE:   return brutes[GetRandomValue(0, (int)(sizeof(brutes) / sizeof(brutes[0])) - 1)];
        case ZOM_CHARGER: return chargers[GetRandomValue(0, (int)(sizeof(chargers) / sizeof(chargers[0])) - 1)];
    }
    return 0;
}

typedef enum {
    OBS_CAR_TAXI = 0,
    OBS_CAR_POLICE,
    OBS_VAN_AMBULANCE,
    OBS_CAR_JEEP,
    OBS_CAR_BUS,
    OBS_CAR_TAXI_BURNT,
    OBS_BARRIER,
    OBS_DUMPSTER,
    OBS_HAZARD_BARREL
} ObstacleKind;

typedef struct {
    Rectangle rect;
    ObstacleKind kind;
} Obstacle;

typedef struct {
    ZombieKind kind;
    Vector2 pos;
} EnemySpawn;

typedef struct {
    Color buildingFill;
    Color buildingTrim;
    Color sidewalkFill;
    Color curbColor;
    Color asphaltA;
    Color asphaltB;
    Color roadLine;
    Color accent;
    bool crossStreet;
} CityTheme;

typedef struct {
    int id;
    const char *name;
    const char *subtitle;
    bool isBoss;
    CityTheme theme;
    Vector2 playerSpawn;
    Vector2 bossSpawn;
    Obstacle obstacles[MAX_OBSTACLES];
    int obstacleCount;
    EnemySpawn waves[MAX_WAVES][MAX_WAVE_SPAWNS];
    int waveCounts[MAX_WAVES];
    int waveTotal;
} LevelDef;

static void initLevels(LevelDef outLevels[LEVEL_COUNT]) {
    memset(outLevels, 0, sizeof(LevelDef) * LEVEL_COUNT);

    // Level 1: Downtown Crosswalk
    outLevels[0].id = 1;
    outLevels[0].name = "LEVEL 1: DOWNTOWN CROSSWALK";
    outLevels[0].subtitle = "Main Street - Walkers & Runners";
    outLevels[0].isBoss = false;
    outLevels[0].theme = (CityTheme){
        {42, 46, 58, 255}, {76, 86, 108, 255},
        {96, 102, 114, 255}, {132, 138, 150, 255},
        {48, 52, 62, 255}, {53, 58, 68, 255},
        {230, 186, 62, 255}, {110, 231, 135, 255},
        false
    };
    outLevels[0].playerSpawn = (Vector2){115.0f, 325.0f};
    outLevels[0].obstacleCount = 4;
    outLevels[0].obstacles[0] = (Obstacle){{260, 185, 92, 48}, OBS_CAR_TAXI};
    outLevels[0].obstacles[1] = (Obstacle){{275, 405, 76, 32}, OBS_BARRIER};
    outLevels[0].obstacles[2] = (Obstacle){{590, 180, 96, 48}, OBS_CAR_POLICE};
    outLevels[0].obstacles[3] = (Obstacle){{600, 392, 76, 56}, OBS_CAR_JEEP};
    outLevels[0].waveTotal = 2;
    outLevels[0].waveCounts[0] = 5;
    outLevels[0].waves[0][0] = (EnemySpawn){ZOM_WALKER, {480, 215}};
    outLevels[0].waves[0][1] = (EnemySpawn){ZOM_WALKER, {520, 415}};
    outLevels[0].waves[0][2] = (EnemySpawn){ZOM_WALKER, {740, 310}};
    outLevels[0].waves[0][3] = (EnemySpawn){ZOM_WALKER, {810, 185}};
    outLevels[0].waves[0][4] = (EnemySpawn){ZOM_RUNNER, {820, 435}};
    outLevels[0].waveCounts[1] = 6;
    outLevels[0].waves[1][0] = (EnemySpawn){ZOM_WALKER, {840, 135}};
    outLevels[0].waves[1][1] = (EnemySpawn){ZOM_WALKER, {840, 485}};
    outLevels[0].waves[1][2] = (EnemySpawn){ZOM_RUNNER, {760, 300}};
    outLevels[0].waves[1][3] = (EnemySpawn){ZOM_RUNNER, {180, 135}};
    outLevels[0].waves[1][4] = (EnemySpawn){ZOM_RUNNER, {180, 495}};
    outLevels[0].waves[1][5] = (EnemySpawn){ZOM_WALKER, {500, 310}};

    // Level 2: Metro Plaza & Alley
    outLevels[1].id = 2;
    outLevels[1].name = "LEVEL 2: METRO AVENUE";
    outLevels[1].subtitle = "Midtown Blockade - Lab Spitters & Firefighters";
    outLevels[1].isBoss = false;
    outLevels[1].theme = (CityTheme){
        {56, 38, 34, 255}, {122, 84, 68, 255},
        {116, 98, 88, 255}, {154, 134, 118, 255},
        {52, 48, 52, 255}, {58, 53, 58, 255},
        {238, 196, 78, 255}, {255, 209, 102, 255},
        true
    };
    outLevels[1].playerSpawn = (Vector2){115.0f, 325.0f};
    outLevels[1].obstacleCount = 4;
    outLevels[1].obstacles[0] = (Obstacle){{245, 285, 72, 46}, OBS_DUMPSTER};
    outLevels[1].obstacles[1] = (Obstacle){{425, 158, 128, 56}, OBS_CAR_BUS};
    outLevels[1].obstacles[2] = (Obstacle){{445, 415, 92, 48}, OBS_CAR_TAXI_BURNT};
    outLevels[1].obstacles[3] = (Obstacle){{680, 275, 42, 84}, OBS_BARRIER};
    outLevels[1].waveTotal = 2;
    outLevels[1].waveCounts[0] = 5;
    outLevels[1].waves[0][0] = (EnemySpawn){ZOM_RUNNER,  {520, 300}};
    outLevels[1].waves[0][1] = (EnemySpawn){ZOM_WALKER,  {590, 180}};
    outLevels[1].waves[0][2] = (EnemySpawn){ZOM_SPITTER, {830, 150}};
    outLevels[1].waves[0][3] = (EnemySpawn){ZOM_SPITTER, {830, 480}};
    outLevels[1].waves[0][4] = (EnemySpawn){ZOM_RUNNER,  {730, 320}};
    outLevels[1].waveCounts[1] = 6;
    outLevels[1].waves[1][0] = (EnemySpawn){ZOM_BRUTE,   {760, 230}};
    outLevels[1].waves[1][1] = (EnemySpawn){ZOM_BRUTE,   {760, 400}};
    outLevels[1].waves[1][2] = (EnemySpawn){ZOM_SPITTER, {855, 135}};
    outLevels[1].waves[1][3] = (EnemySpawn){ZOM_SPITTER, {855, 495}};
    outLevels[1].waves[1][4] = (EnemySpawn){ZOM_RUNNER,  {190, 140}};
    outLevels[1].waves[1][5] = (EnemySpawn){ZOM_RUNNER,  {190, 490}};

    // Level 3: Hospital Quarantine Street
    outLevels[2].id = 3;
    outLevels[2].name = "LEVEL 3: HOSPITAL QUARANTINE";
    outLevels[2].subtitle = "Blackout District - Bio-Lab Horde";
    outLevels[2].isBoss = false;
    outLevels[2].theme = (CityTheme){
        {24, 28, 42, 255}, {92, 114, 158, 255},
        {78, 86, 102, 255}, {116, 126, 146, 255},
        {36, 40, 50, 255}, {42, 46, 58, 255},
        {214, 174, 58, 255}, {199, 125, 255, 255},
        false
    };
    outLevels[2].playerSpawn = (Vector2){115.0f, 325.0f};
    outLevels[2].obstacleCount = 5;
    outLevels[2].obstacles[0] = (Obstacle){{255, 165, 102, 50}, OBS_VAN_AMBULANCE};
    outLevels[2].obstacles[1] = (Obstacle){{270, 410, 50, 50}, OBS_HAZARD_BARREL};
    outLevels[2].obstacles[2] = (Obstacle){{462, 282, 76, 54}, OBS_CAR_JEEP};
    outLevels[2].obstacles[3] = (Obstacle){{650, 165, 50, 50}, OBS_HAZARD_BARREL};
    outLevels[2].obstacles[4] = (Obstacle){{635, 405, 96, 48}, OBS_CAR_POLICE};
    outLevels[2].waveTotal = 2;
    outLevels[2].waveCounts[0] = 6;
    outLevels[2].waves[0][0] = (EnemySpawn){ZOM_BRUTE,   {560, 205}};
    outLevels[2].waves[0][1] = (EnemySpawn){ZOM_BRUTE,   {560, 415}};
    outLevels[2].waves[0][2] = (EnemySpawn){ZOM_SPITTER, {845, 145}};
    outLevels[2].waves[0][3] = (EnemySpawn){ZOM_SPITTER, {845, 480}};
    outLevels[2].waves[0][4] = (EnemySpawn){ZOM_RUNNER,  {730, 310}};
    outLevels[2].waves[0][5] = (EnemySpawn){ZOM_RUNNER,  {190, 135}};
    outLevels[2].waveCounts[1] = 7;
    outLevels[2].waves[1][0] = (EnemySpawn){ZOM_CHARGER, {790, 185}};
    outLevels[2].waves[1][1] = (EnemySpawn){ZOM_CHARGER, {790, 435}};
    outLevels[2].waves[1][2] = (EnemySpawn){ZOM_SPITTER, {855, 310}};
    outLevels[2].waves[1][3] = (EnemySpawn){ZOM_SPITTER, {190, 130}};
    outLevels[2].waves[1][4] = (EnemySpawn){ZOM_BRUTE,   {600, 310}};
    outLevels[2].waves[1][5] = (EnemySpawn){ZOM_RUNNER,  {190, 495}};
    outLevels[2].waves[1][6] = (EnemySpawn){ZOM_RUNNER,  {840, 130}};

    // Level 4: Boss Arena — City Hall Intersection
    outLevels[3].id = 4;
    outLevels[3].name = "FINAL BOSS: CITY HALL PLAZA";
    outLevels[3].subtitle = "Patient Zero rules the ruined intersection";
    outLevels[3].isBoss = true;
    outLevels[3].theme = (CityTheme){
        {38, 22, 26, 255}, {180, 74, 82, 255},
        {86, 76, 82, 255}, {126, 112, 118, 255},
        {42, 36, 42, 255}, {48, 42, 48, 255},
        {228, 178, 54, 255}, {255, 89, 94, 255},
        true
    };
    outLevels[3].playerSpawn = (Vector2){140.0f, 325.0f};
    outLevels[3].bossSpawn = (Vector2){755.0f, 325.0f};
    outLevels[3].obstacleCount = 4;
    outLevels[3].obstacles[0] = (Obstacle){{255, 165, 96, 48}, OBS_CAR_POLICE};
    outLevels[3].obstacles[1] = (Obstacle){{275, 405, 50, 50}, OBS_HAZARD_BARREL};
    outLevels[3].obstacles[2] = (Obstacle){{625, 165, 50, 50}, OBS_HAZARD_BARREL};
    outLevels[3].obstacles[3] = (Obstacle){{605, 405, 102, 50}, OBS_VAN_AMBULANCE};
}

// -----------------------------------------------------------------------------
// Entities & Game State
// -----------------------------------------------------------------------------
typedef enum {
    MODE_TITLE = 0,
    MODE_PLAYING,
    MODE_PAUSED,
    MODE_LEVEL_CLEAR,
    MODE_VICTORY,
    MODE_GAME_OVER
} GameMode;

typedef enum {
    AI_CHASE = 0,
    AI_WINDUP,
    AI_ATTACKING,
    AI_STUNNED
} AiState;

typedef enum {
    BOSS_VOLLEY = 0,
    BOSS_CHARGE,
    BOSS_SLAM
} BossAttack;

typedef struct {
    Vector2 pos;
    Vector2 vel;
    float radius;
    float speed;
    float aimAngle;
    FacingDir facing;
    bool moving;
    int charChoice;     // 0 = Scout, 1 = Medic

    int hp;
    int maxHp;
    GunId activeGun;
    float gunCooldown;
    float gunCooldownMax;
    float altCooldown;
    float gunRecoil;
    float muzzleFlashTimer;
    float invulnTimer;
} Player;

typedef struct {
    ZombieKind kind;
    int spriteIdx;      // 0..63 index into ZombiePack 8x8 spritesheet
    Vector2 pos;
    Vector2 vel;
    float radius;
    int hp;
    int maxHp;
    float aimAngle;
    bool faceLeft;
    AiState state;
    float stateTimer;
    float cooldownTimer;
    float flashTimer;
    bool didHitThisAttack;
    float seed;
} Enemy;

typedef struct {
    bool active;
    int spriteIdx;
    Vector2 pos;
    float radius;
    int hp;
    int maxHp;
    int phase;
    float aimAngle;
    bool faceLeft;
    AiState state;
    BossAttack attack;
    float stateTimer;
    float windupTotal;
    float cooldownTimer;
    float flashTimer;
    bool didHitThisAttack;
    int patternIdx;
} Boss;

typedef struct {
    Vector2 pos;
    Vector2 vel;
    float radius;
    int damage;
    float knockback;
    bool fromPlayer;
    bool isRocket;
    Color color;
    float life;
} Projectile;

typedef struct {
    Vector2 pos;
    float startRadius;
    float endRadius;
    float lineWidth;
    Color color;
    float life;
    float maxLife;
} Shockwave;

typedef struct {
    Vector2 pos;
    Vector2 vel;
    float size;
    Color color;
    float life;
    float maxLife;
} Particle;

typedef struct {
    Vector2 pos;
    char text[48];
    Color color;
    float life;
    float maxLife;
} FloatingText;

typedef struct {
    Vector2 pos;
    float radius;
    int kind; // 0 = Medkit (+25 HP), 1 = Supply Crate (+150 pts)
} Pickup;

typedef struct {
    SpriteAtlas atlas;
    LevelDef levels[LEVEL_COUNT];
    SoundSystem audio;

    GameMode mode;
    int selectedChar;
    GunId draftChoices[3];
    int levelIndex;
    int waveIndex;

    Player player;
    Enemy enemies[MAX_ENEMIES];
    int enemyCount;

    Boss boss;

    Projectile projs[MAX_PROJS];
    int projCount;

    Shockwave shockwaves[MAX_SHOCKWAVES];
    int shockwaveCount;

    Particle particles[MAX_PARTICLES];
    int particleCount;

    FloatingText popups[MAX_POPUPS];
    int popupCount;

    Pickup pickups[MAX_PICKUPS];
    int pickupCount;

    Vector2 mousePos;
    float timeSec;
    float runTime;
    float modeTimer;
    float hitstop;
    float shakeTimer;
    float shakeMax;
    float shakeStrength;

    int score;
    int kills;
    int damageTaken;
} GameState;

// -----------------------------------------------------------------------------
// FX & Utility Helpers
// -----------------------------------------------------------------------------
static FacingDir angleToFacing(float rad) {
    float c = cosf(rad);
    float s = sinf(rad);
    if (fabsf(c) > fabsf(s)) {
        return (c >= 0.0f) ? DIR_RIGHT : DIR_LEFT;
    }
    return (s >= 0.0f) ? DIR_DOWN : DIR_UP;
}

static int angleToAdvRow(float rad) {
    // 6 directional rows in Female/Male Adventurer 8x6 sheets (48x64 frames):
    // 0: Down, 1: Left-Down, 2: Left-Up, 3: Up, 4: Right-Up, 5: Right-Down
    float deg = rad * RAD2DEG;
    while (deg > 180.0f) deg -= 360.0f;
    while (deg <= -180.0f) deg += 360.0f;
    if (deg >= 60.0f && deg < 120.0f) return 0;
    if (deg >= 120.0f) return 1;
    if (deg <= -120.0f) return 2;
    if (deg > -120.0f && deg < -60.0f) return 3;
    if (deg >= -60.0f && deg < 0.0f) return 4;
    return 5;
}

static void addShake(GameState *gs, float strength, float duration) {
    if (strength > gs->shakeStrength) gs->shakeStrength = strength;
    if (duration > gs->shakeTimer) gs->shakeTimer = duration;
    if (duration > gs->shakeMax) gs->shakeMax = duration;
}

static void spawnBurst(GameState *gs, Vector2 pos, int count, Color c1, Color c2, float spdMin, float spdMax) {
    for (int i = 0; i < count; ++i) {
        if (gs->particleCount >= MAX_PARTICLES) break;
        float a = randf(0.0f, 2.0f * PI);
        float spd = randf(spdMin, spdMax);
        Particle *pt = &gs->particles[gs->particleCount++];
        pt->pos = pos;
        pt->vel = (Vector2){ cosf(a) * spd, sinf(a) * spd };
        pt->size = (i % 3 == 0) ? 5.0f : 3.0f;
        pt->color = (i % 2 == 0) ? c1 : c2;
        pt->maxLife = randf(0.22f, 0.48f);
        pt->life = pt->maxLife;
    }
}

static void addShockwave(GameState *gs, Vector2 pos, float r0, float r1, Color col, float lw, float life) {
    if (gs->shockwaveCount >= MAX_SHOCKWAVES) return;
    Shockwave *sw = &gs->shockwaves[gs->shockwaveCount++];
    sw->pos = pos;
    sw->startRadius = r0;
    sw->endRadius = r1;
    sw->lineWidth = lw;
    sw->color = col;
    sw->life = life;
    sw->maxLife = life;
}

static void addPopup(GameState *gs, Vector2 pos, const char *txt, Color col) {
    if (gs->popupCount >= MAX_POPUPS) return;
    FloatingText *ft = &gs->popups[gs->popupCount++];
    ft->pos = pos;
    snprintf(ft->text, sizeof(ft->text), "%s", txt);
    ft->color = col;
    ft->life = 0.85f;
    ft->maxLife = 0.85f;
}

static bool constrainToArena(const GameState *gs, Vector2 *pos, float radius) {
    const LevelDef *lv = &gs->levels[gs->levelIndex];
    float minX = WALL_THICK + radius;
    float maxX = (float)ARENA_W - WALL_THICK - radius;
    float minY = TOP_WALL + radius;
    float maxY = (float)ARENA_H - WALL_THICK - radius;

    bool hit = false;
    if (pos->x < minX) { pos->x = minX; hit = true; }
    if (pos->x > maxX) { pos->x = maxX; hit = true; }
    if (pos->y < minY) { pos->y = minY; hit = true; }
    if (pos->y > maxY) { pos->y = maxY; hit = true; }

    for (int i = 0; i < lv->obstacleCount; ++i) {
        if (resolveCircleRect(pos, radius, lv->obstacles[i].rect)) {
            hit = true;
        }
    }
    return hit;
}

static Enemy makeZombie(ZombieKind kind, Vector2 pos) {
    const ZombieSpec *spec = &ZOMBIE_SPECS[kind];
    Enemy e;
    memset(&e, 0, sizeof(e));
    e.kind = kind;
    e.spriteIdx = pickZombieSpriteForKind(kind);
    e.pos = pos;
    e.radius = spec->radius;
    e.hp = spec->hp;
    e.maxHp = spec->hp;
    e.aimAngle = PI;
    e.faceLeft = true;
    e.state = AI_CHASE;
    e.cooldownTimer = randf(0.3f, 0.9f);
    e.seed = randf(0.0f, 10.0f);
    return e;
}

static void spawnWave(GameState *gs, int waveIdx) {
    const LevelDef *lv = &gs->levels[gs->levelIndex];
    gs->waveIndex = waveIdx;
    if (waveIdx < 0 || waveIdx >= lv->waveTotal) return;

    int cnt = lv->waveCounts[waveIdx];
    for (int i = 0; i < cnt; ++i) {
        if (gs->enemyCount >= MAX_ENEMIES) break;
        EnemySpawn sp = lv->waves[waveIdx][i];
        Enemy e = makeZombie(sp.kind, sp.pos);
        gs->enemies[gs->enemyCount++] = e;
        spawnBurst(gs, e.pos, 10, (Color){62, 184, 84, 255}, (Color){228, 108, 128, 255}, 40.0f, 100.0f);
    }
}

static void rollGunDraft(GameState *gs) {
    GunId pool[GUN_COUNT];
    int poolCount = 0;
    for (int g = 0; g < GUN_COUNT; ++g) {
        if ((GunId)g != gs->player.activeGun) {
            pool[poolCount++] = (GunId)g;
        }
    }
    for (int i = poolCount - 1; i > 0; --i) {
        int j = GetRandomValue(0, i);
        GunId tmp = pool[i];
        pool[i] = pool[j];
        pool[j] = tmp;
    }
    for (int k = 0; k < 3; ++k) {
        gs->draftChoices[k] = pool[k];
    }
}

static void initPlayer(Player *p, int charChoice) {
    memset(p, 0, sizeof(*p));
    p->pos = (Vector2){115.0f, 325.0f};
    p->radius = 17.0f;
    p->speed = (charChoice == 0) ? 225.0f : 205.0f;
    p->charChoice = charChoice;
    p->hp = (charChoice == 1) ? 120 : 100;
    p->maxHp = p->hp;
    p->activeGun = GUN_PISTOL;
    p->gunCooldownMax = GUN_SPECS[GUN_PISTOL].cooldown;
    p->facing = DIR_RIGHT;
}

static void loadLevel(GameState *gs, int index, bool fullReset) {
    if (index < 0) index = 0;
    if (index >= LEVEL_COUNT) index = LEVEL_COUNT - 1;
    gs->levelIndex = index;
    const LevelDef *lv = &gs->levels[gs->levelIndex];
    gs->waveIndex = 0;

    if (fullReset) {
        initPlayer(&gs->player, gs->selectedChar);
    } else {
        gs->player.hp = (gs->player.hp + 25 <= gs->player.maxHp) ? (gs->player.hp + 25) : gs->player.maxHp;
        gs->player.invulnTimer = 0.8f;
        gs->player.gunCooldown = 0.0f;
        gs->player.gunCooldownMax = GUN_SPECS[gs->player.activeGun].cooldown;
        gs->player.altCooldown = 0.0f;
    }

    gs->player.pos = lv->playerSpawn;
    gs->player.vel = (Vector2){0.0f, 0.0f};

    gs->enemyCount = 0;
    gs->projCount = 0;
    gs->shockwaveCount = 0;
    gs->particleCount = 0;
    gs->popupCount = 0;
    gs->pickupCount = 0;
    memset(&gs->boss, 0, sizeof(gs->boss));

    if (lv->isBoss) {
        gs->boss.active = true;
        gs->boss.spriteIdx = 17; // Giant exposed-brain mutant zombie from ZombiePack!
        gs->boss.pos = lv->bossSpawn;
        gs->boss.radius = 40.0f;
        gs->boss.hp = 920;
        gs->boss.maxHp = 920;
        gs->boss.phase = 1;
        gs->boss.aimAngle = PI;
        gs->boss.faceLeft = true;
        gs->boss.state = AI_CHASE;
        gs->boss.windupTotal = 0.55f;
        gs->boss.cooldownTimer = 1.0f;
        playSfx(&gs->audio, SND_BOSS_ROAR);
        addPopup(gs, (Vector2){gs->boss.pos.x, gs->boss.pos.y - 56.0f},
                 "PATIENT ZERO AWAKENS!", (Color){255, 107, 107, 255});
    } else {
        spawnWave(gs, 0);
    }
}

static void startNewRun(GameState *gs) {
    gs->score = 0;
    gs->kills = 0;
    gs->damageTaken = 0;
    gs->runTime = 0.0f;
    loadLevel(gs, 0, true);
    gs->mode = MODE_PLAYING;
    gs->modeTimer = 0.0f;
}

static void advanceFromClearWithGun(GameState *gs, GunId chosen) {
    gs->player.activeGun = chosen;
    if (gs->levelIndex + 1 < LEVEL_COUNT) {
        loadLevel(gs, gs->levelIndex + 1, false);
        gs->mode = MODE_PLAYING;
        gs->modeTimer = 0.0f;
    }
}

static void handleConfirm(GameState *gs) {
    if (gs->mode == MODE_TITLE) {
        playSfx(&gs->audio, SND_LEVEL_CLEAR);
        startNewRun(gs);
    } else if (gs->mode == MODE_LEVEL_CLEAR) {
        advanceFromClearWithGun(gs, gs->player.activeGun);
    } else if (gs->mode == MODE_VICTORY || gs->mode == MODE_GAME_OVER) {
        startNewRun(gs);
    }
}

// -----------------------------------------------------------------------------
// Combat & Gunplay
// -----------------------------------------------------------------------------
static void damageZombie(GameState *gs, Enemy *e, int amount, float angle, float knockback) {
    const ZombieSpec *spec = &ZOMBIE_SPECS[e->kind];
    e->hp -= amount;
    e->flashTimer = 0.10f;
    float kbScale = (e->kind == ZOM_BRUTE) ? 0.35f : 1.0f;
    e->vel.x += cosf(angle) * knockback * kbScale;
    e->vel.y += sinf(angle) * knockback * kbScale;
    playSfx(&gs->audio, SND_HIT);

    spawnBurst(gs, e->pos, 6, (Color){54, 180, 74, 255}, (Color){228, 108, 128, 255}, 40.0f, 140.0f);
    addPopup(gs, (Vector2){e->pos.x, e->pos.y - e->radius - 8.0f}, TextFormat("-%d", amount), WHITE);

    if (e->hp <= 0) {
        gs->score += spec->score;
        gs->kills += 1;
        spawnBurst(gs, e->pos, 16, (Color){44, 152, 62, 255}, (Color){228, 108, 128, 255}, 45.0f, 175.0f);
        addPopup(gs, (Vector2){e->pos.x, e->pos.y - 18.0f}, TextFormat("+%d", spec->score), GOLD);
        if (gs->pickupCount < MAX_PICKUPS && GetRandomValue(0, 99) < 24) {
            int pkKind = (gs->player.hp < gs->player.maxHp) ? 0 : 1;
            gs->pickups[gs->pickupCount++] = (Pickup){e->pos, 12.0f, pkKind};
        }
    }
}

static void damageBoss(GameState *gs, int amount) {
    Boss *b = &gs->boss;
    if (!b->active || b->hp <= 0) return;

    b->hp -= amount;
    if (b->hp < 0) b->hp = 0;
    b->flashTimer = 0.08f;
    playSfx(&gs->audio, SND_HIT);

    spawnBurst(gs, b->pos, 7, (Color){72, 184, 86, 255}, (Color){228, 108, 128, 255}, 55.0f, 165.0f);
    addPopup(gs, (Vector2){b->pos.x, b->pos.y - b->radius - 12.0f}, TextFormat("-%d", amount), (Color){255, 204, 213, 255});

    if (b->phase == 1 && b->hp > 0 && b->hp <= b->maxHp / 2) {
        b->phase = 2;
        b->state = AI_STUNNED;
        b->stateTimer = 0.65f;
        playSfx(&gs->audio, SND_BOSS_ROAR);
        addShockwave(gs, b->pos, 24.0f, 210.0f, (Color){255, 89, 94, 255}, 6.0f, 0.42f);
        addShake(gs, 9.0f, 0.35f);
        addPopup(gs, (Vector2){b->pos.x, b->pos.y - 52.0f}, "PHASE 2: FRENZY!", (Color){255, 159, 28, 255});
    }

    if (b->hp <= 0) {
        gs->score += 2000;
        addShockwave(gs, b->pos, 18.0f, 260.0f, GOLD, 8.0f, 0.55f);
        spawnBurst(gs, b->pos, 50, (Color){228, 108, 128, 255}, GOLD, 60.0f, 270.0f);
        addShake(gs, 11.0f, 0.45f);
        playSfx(&gs->audio, SND_VICTORY);
        gs->mode = MODE_VICTORY;
        gs->modeTimer = 0.0f;
    }
}

static void explodeRocket(GameState *gs, Vector2 pos, int dmg, float knockback) {
    playSfx(&gs->audio, SND_EXPLODE);
    addShockwave(gs, pos, 12.0f, 95.0f, ORANGE, 6.0f, 0.28f);
    spawnBurst(gs, pos, 26, ORANGE, YELLOW, 60.0f, 220.0f);
    addShake(gs, 8.0f, 0.22f);

    float blastR = 86.0f;
    for (int i = 0; i < gs->enemyCount; ++i) {
        Enemy *e = &gs->enemies[i];
        if (e->hp <= 0) continue;
        float d = dist2D(pos.x, pos.y, e->pos.x, e->pos.y);
        if (d <= blastR + e->radius) {
            float ang = atan2f(e->pos.y - pos.y, e->pos.x - pos.x);
            damageZombie(gs, e, dmg, ang, knockback);
        }
    }
    if (gs->boss.active && gs->boss.hp > 0) {
        float d = dist2D(pos.x, pos.y, gs->boss.pos.x, gs->boss.pos.y);
        if (d <= blastR + gs->boss.radius) {
            damageBoss(gs, dmg);
        }
    }
}

static void damagePlayer(GameState *gs, int dmg, Vector2 sourcePos) {
    Player *p = &gs->player;
    if (p->invulnTimer > 0.0f) return;

    float incomingAngle = atan2f(sourcePos.y - p->pos.y, sourcePos.x - p->pos.x);
    p->hp = (p->hp - dmg > 0) ? (p->hp - dmg) : 0;
    gs->damageTaken += dmg;
    p->invulnTimer = 0.85f;
    p->vel.x += cosf(incomingAngle + PI) * 195.0f;
    p->vel.y += sinf(incomingAngle + PI) * 195.0f;

    playSfx(&gs->audio, SND_PLAYER_HURT);
    addShake(gs, 6.5f, 0.22f);
    spawnBurst(gs, p->pos, 12, (Color){255, 77, 109, 255}, (Color){255, 209, 102, 255}, 50.0f, 170.0f);
    addPopup(gs, (Vector2){p->pos.x, p->pos.y - 28.0f}, TextFormat("-%d HP", dmg), (Color){255, 77, 109, 255});

    if (p->hp <= 0) {
        playSfx(&gs->audio, SND_GAME_OVER);
        gs->mode = MODE_GAME_OVER;
        gs->modeTimer = 0.0f;
    }
}

static void fireGun(GameState *gs, GunId gunId, bool isAltBurst) {
    Player *p = &gs->player;
    const GunSpec *g = &GUN_SPECS[gunId];

    playSfx(&gs->audio, g->sfx);
    p->gunRecoil = isAltBurst ? 8.0f : 5.5f;
    p->muzzleFlashTimer = 0.06f;

    Vector2 muzzle = {
        p->pos.x + cosf(p->aimAngle) * 24.0f,
        p->pos.y + sinf(p->aimAngle) * 24.0f
    };
    spawnBurst(gs, muzzle, 4, YELLOW, ORANGE, 40.0f, 110.0f);

    int pellets = isAltBurst ? ((g->pellets == 1) ? 3 : g->pellets + 3) : g->pellets;
    float spread = isAltBurst ? fmaxf(0.24f, g->spread * 1.35f) : g->spread;

    for (int i = 0; i < pellets; ++i) {
        if (gs->projCount >= MAX_PROJS) break;
        float jitter = (pellets == 1)
            ? randf(-spread * 0.5f, spread * 0.5f)
            : (-0.5f + (float)i / (float)(pellets - 1)) * spread + randf(-0.03f, 0.03f);
        float a = p->aimAngle + jitter;
        Projectile *pr = &gs->projs[gs->projCount++];
        pr->pos = muzzle;
        pr->vel = (Vector2){ cosf(a) * g->bulletSpeed, sinf(a) * g->bulletSpeed };
        pr->radius = g->isRocket ? 6.5f : (gunId == GUN_SNIPER ? 4.5f : 3.5f);
        pr->damage = g->damage;
        pr->knockback = g->knockback;
        pr->fromPlayer = true;
        pr->isRocket = g->isRocket;
        pr->color = g->tracerCol;
        pr->life = 1.6f;
    }

    if (gunId == GUN_SHOTGUN || gunId == GUN_SNIPER || gunId == GUN_ROCKET || isAltBurst) {
        addShake(gs, gunId == GUN_ROCKET ? 5.5f : 3.2f, 0.10f);
        p->vel.x -= cosf(p->aimAngle) * 75.0f;
        p->vel.y -= sinf(p->aimAngle) * 75.0f;
    }
}

// -----------------------------------------------------------------------------
// Update Loop
// -----------------------------------------------------------------------------
static void updatePlayer(GameState *gs, float dt) {
    Player *p = &gs->player;
    p->aimAngle = atan2f(gs->mousePos.y - p->pos.y, gs->mousePos.x - p->pos.x);
    p->facing = angleToFacing(p->aimAngle);

    if (p->invulnTimer > 0.0f) p->invulnTimer = fmaxf(0.0f, p->invulnTimer - dt);
    if (p->gunCooldown > 0.0f) p->gunCooldown = fmaxf(0.0f, p->gunCooldown - dt);
    if (p->altCooldown > 0.0f) p->altCooldown = fmaxf(0.0f, p->altCooldown - dt);
    if (p->gunRecoil > 0.0f) p->gunRecoil = fmaxf(0.0f, p->gunRecoil - 32.0f * dt);
    if (p->muzzleFlashTimer > 0.0f) p->muzzleFlashTimer = fmaxf(0.0f, p->muzzleFlashTimer - dt);

    // Left Click: Fire Equipped Gun
    if ((IsMouseButtonDown(MOUSE_BUTTON_LEFT) || IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) && p->gunCooldown <= 0.0f) {
        fireGun(gs, p->activeGun, false);
        p->gunCooldown = GUN_SPECS[p->activeGun].cooldown;
        p->gunCooldownMax = p->gunCooldown;
    }

    // Right Click: Heavy Burst Alt-Fire (Rocket Launcher also has slower alt reload)
    if ((IsMouseButtonDown(MOUSE_BUTTON_RIGHT) || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) && p->altCooldown <= 0.0f && p->gunCooldown <= 0.0f) {
        fireGun(gs, p->activeGun, true);
        p->altCooldown = (p->activeGun == GUN_ROCKET)
            ? 3.60f
            : fmaxf(0.70f, GUN_SPECS[p->activeGun].cooldown * 2.2f);
        p->gunCooldown = GUN_SPECS[p->activeGun].cooldown;
        p->gunCooldownMax = p->gunCooldown;
    }

    // WASD Movement
    Vector2 move = {0.0f, 0.0f};
    if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP)) move.y -= 1.0f;
    if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN)) move.y += 1.0f;
    if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT)) move.x -= 1.0f;
    if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) move.x += 1.0f;

    float mag = hypotf(move.x, move.y);
    p->moving = (mag > 0.01f);
    if (mag > 0.0f) {
        move.x /= mag;
        move.y /= mag;
    }

    p->pos.x += (move.x * p->speed + p->vel.x) * dt;
    p->pos.y += (move.y * p->speed + p->vel.y) * dt;
    float damp = powf(0.008f, dt);
    p->vel.x *= damp;
    p->vel.y *= damp;

    constrainToArena(gs, &p->pos, p->radius);
}

static void updateZombies(GameState *gs, float dt) {
    const Player *p = &gs->player;

    for (int i = 0; i < gs->enemyCount; ++i) {
        Enemy *e = &gs->enemies[i];
        if (e->hp <= 0) continue;
        const ZombieSpec *spec = &ZOMBIE_SPECS[e->kind];

        if (e->flashTimer > 0.0f) e->flashTimer = fmaxf(0.0f, e->flashTimer - dt);
        if (e->cooldownTimer > 0.0f) e->cooldownTimer = fmaxf(0.0f, e->cooldownTimer - dt);

        float toPlayer = atan2f(p->pos.y - e->pos.y, p->pos.x - e->pos.x);
        float d = dist2D(e->pos.x, e->pos.y, p->pos.x, p->pos.y);

        if (e->state == AI_STUNNED) {
            e->stateTimer -= dt;
            if (e->stateTimer <= 0.0f) {
                e->state = AI_CHASE;
                e->cooldownTimer = 0.5f;
            }
        } else if (e->state == AI_WINDUP) {
            e->stateTimer -= dt;
            if (e->kind != ZOM_CHARGER) {
                e->aimAngle = toPlayer;
                e->faceLeft = (cosf(e->aimAngle) < 0.0f);
            }
            if (e->stateTimer <= 0.0f) {
                if (e->kind == ZOM_SPITTER) {
                    if (gs->projCount < MAX_PROJS) {
                        playSfx(&gs->audio, SND_ZOMBIE_SHOOT);
                        Projectile *pr = &gs->projs[gs->projCount++];
                        pr->pos = (Vector2){ e->pos.x + cosf(e->aimAngle) * (e->radius + 5.0f),
                                             e->pos.y + sinf(e->aimAngle) * (e->radius + 5.0f) };
                        pr->vel = (Vector2){ cosf(e->aimAngle) * spec->projSpeed,
                                             sinf(e->aimAngle) * spec->projSpeed };
                        pr->radius = 6.5f;
                        pr->damage = spec->damage;
                        pr->knockback = 0.0f;
                        pr->fromPlayer = false;
                        pr->isRocket = false;
                        pr->color = (Color){140, 235, 90, 255};
                        pr->life = 2.8f;
                    }
                    e->state = AI_CHASE;
                    e->cooldownTimer = spec->cooldown;
                } else {
                    e->state = AI_ATTACKING;
                    e->stateTimer = (e->kind == ZOM_CHARGER) ? 0.55f : 0.22f;
                    e->didHitThisAttack = false;
                }
            }
        } else if (e->state == AI_ATTACKING) {
            e->stateTimer -= dt;
            e->pos.x += cosf(e->aimAngle) * spec->lungeSpeed * dt;
            e->pos.y += sinf(e->aimAngle) * spec->lungeSpeed * dt;

            if (e->kind == ZOM_CHARGER && constrainToArena(gs, &e->pos, e->radius)) {
                e->state = AI_STUNNED;
                e->stateTimer = 0.90f;
                addShake(gs, 4.0f, 0.14f);
                addPopup(gs, (Vector2){e->pos.x, e->pos.y - 24.0f}, "CRASH!", GOLD);
            }

            if (!e->didHitThisAttack && dist2D(e->pos.x, e->pos.y, p->pos.x, p->pos.y) <= e->radius + p->radius + 6.0f) {
                e->didHitThisAttack = true;
                damagePlayer(gs, spec->damage, e->pos);
            }

            if (e->state == AI_ATTACKING && e->stateTimer <= 0.0f) {
                e->state = AI_CHASE;
                e->cooldownTimer = spec->cooldown;
            }
        } else {
            e->aimAngle = toPlayer;
            e->faceLeft = (cosf(e->aimAngle) < 0.0f);

            if (e->kind == ZOM_SPITTER) {
                if (d < spec->preferredDist - 35.0f) {
                    e->pos.x -= cosf(toPlayer) * spec->speed * dt;
                    e->pos.y -= sinf(toPlayer) * spec->speed * dt;
                } else if (d > spec->preferredDist + 30.0f) {
                    e->pos.x += cosf(toPlayer) * spec->speed * dt;
                    e->pos.y += sinf(toPlayer) * spec->speed * dt;
                } else {
                    float strafe = (sinf(gs->timeSec * 1.3f + e->seed) >= 0.0f) ? 1.0f : -1.0f;
                    e->pos.x += -sinf(toPlayer) * strafe * spec->speed * 0.65f * dt;
                    e->pos.y += cosf(toPlayer) * strafe * spec->speed * 0.65f * dt;
                }
            } else {
                e->pos.x += cosf(toPlayer) * spec->speed * dt;
                e->pos.y += sinf(toPlayer) * spec->speed * dt;
            }

            if (e->cooldownTimer <= 0.0f && d <= spec->attackRange) {
                e->state = AI_WINDUP;
                e->stateTimer = spec->windup;
                e->didHitThisAttack = false;
                e->aimAngle = toPlayer;
                e->faceLeft = (cosf(e->aimAngle) < 0.0f);
            }
        }

        e->pos.x += e->vel.x * dt;
        e->pos.y += e->vel.y * dt;
        float damp = powf(0.008f, dt);
        e->vel.x *= damp;
        e->vel.y *= damp;
        constrainToArena(gs, &e->pos, e->radius);
    }

    for (int i = 0; i < gs->enemyCount; ++i) {
        if (gs->enemies[i].hp <= 0) continue;
        for (int j = i + 1; j < gs->enemyCount; ++j) {
            if (gs->enemies[j].hp <= 0) continue;
            float dx = gs->enemies[j].pos.x - gs->enemies[i].pos.x;
            float dy = gs->enemies[j].pos.y - gs->enemies[i].pos.y;
            float d = hypotf(dx, dy);
            float minD = gs->enemies[i].radius + gs->enemies[j].radius + 2.0f;
            if (d > 0.001f && d < minD) {
                float push = (minD - d) * 0.5f;
                gs->enemies[i].pos.x -= (dx / d) * push;
                gs->enemies[i].pos.y -= (dy / d) * push;
                gs->enemies[j].pos.x += (dx / d) * push;
                gs->enemies[j].pos.y += (dy / d) * push;
            }
        }
    }

    int write = 0;
    for (int i = 0; i < gs->enemyCount; ++i) {
        if (gs->enemies[i].hp > 0) gs->enemies[write++] = gs->enemies[i];
    }
    gs->enemyCount = write;
}

static void startBossAttack(GameState *gs) {
    Boss *b = &gs->boss;
    bool enraged = (b->phase == 2);

    if (b->attack == BOSS_CHARGE) {
        b->state = AI_ATTACKING;
        b->stateTimer = 0.70f;
        b->didHitThisAttack = false;
        playSfx(&gs->audio, SND_BOSS_ROAR);
    } else if (b->attack == BOSS_VOLLEY) {
        playSfx(&gs->audio, SND_ZOMBIE_SHOOT);
        int count = enraged ? 7 : 5;
        float spread = enraged ? 1.35f : 1.0f;
        float spd = enraged ? 280.0f : 240.0f;
        for (int i = 0; i < count; ++i) {
            if (gs->projCount >= MAX_PROJS) break;
            float off = (count == 1) ? 0.0f : (-0.5f + (float)i / (float)(count - 1)) * spread;
            float a = b->aimAngle + off;
            Projectile *pr = &gs->projs[gs->projCount++];
            pr->pos = (Vector2){ b->pos.x + cosf(a) * (b->radius + 6.0f), b->pos.y + sinf(a) * (b->radius + 6.0f) };
            pr->vel = (Vector2){ cosf(a) * spd, sinf(a) * spd };
            pr->radius = 8.0f;
            pr->damage = 16;
            pr->fromPlayer = false;
            pr->isRocket = false;
            pr->color = (Color){165, 240, 80, 255};
            pr->life = 3.2f;
        }
        b->state = AI_CHASE;
        b->cooldownTimer = enraged ? 1.0f : 1.35f;
    } else if (b->attack == BOSS_SLAM) {
        playSfx(&gs->audio, SND_BOSS_ROAR);
        addShake(gs, 8.0f, 0.28f);
        addShockwave(gs, b->pos, 26.0f, 175.0f, (Color){120, 235, 90, 255}, 7.0f, 0.34f);

        if (dist2D(b->pos.x, b->pos.y, gs->player.pos.x, gs->player.pos.y) <= 165.0f + gs->player.radius) {
            damagePlayer(gs, 20, b->pos);
        }

        for (int i = 0; i < 8; ++i) {
            if (gs->projCount >= MAX_PROJS) break;
            float a = (float)i * (PI * 0.25f);
            Projectile *pr = &gs->projs[gs->projCount++];
            pr->pos = (Vector2){ b->pos.x + cosf(a) * (b->radius + 4.0f), b->pos.y + sinf(a) * (b->radius + 4.0f) };
            pr->vel = (Vector2){ cosf(a) * 220.0f, sinf(a) * 220.0f };
            pr->radius = 7.0f;
            pr->damage = 14;
            pr->fromPlayer = false;
            pr->isRocket = false;
            pr->color = (Color){228, 108, 128, 255};
            pr->life = 3.0f;
        }

        if (gs->enemyCount < 3 && gs->enemyCount < MAX_ENEMIES) {
            float spawnA = b->aimAngle + (gs->enemyCount % 2 == 0 ? 1.4f : -1.4f);
            Vector2 wp = {
                clampf(b->pos.x + cosf(spawnA) * 85.0f, WALL_THICK + 22.0f, (float)ARENA_W - WALL_THICK - 22.0f),
                clampf(b->pos.y + sinf(spawnA) * 85.0f, TOP_WALL + 22.0f, (float)ARENA_H - WALL_THICK - 22.0f)
            };
            gs->enemies[gs->enemyCount++] = makeZombie(enraged ? ZOM_RUNNER : ZOM_WALKER, wp);
            spawnBurst(gs, wp, 10, (Color){44, 152, 62, 255}, (Color){228, 108, 128, 255}, 40.0f, 110.0f);
        }

        b->state = AI_CHASE;
        b->cooldownTimer = enraged ? 1.15f : 1.4f;
    }
}

static void updateBoss(GameState *gs, float dt) {
    Boss *b = &gs->boss;
    if (!b->active || b->hp <= 0) return;

    const Player *p = &gs->player;
    if (b->flashTimer > 0.0f) b->flashTimer = fmaxf(0.0f, b->flashTimer - dt);
    if (b->cooldownTimer > 0.0f) b->cooldownTimer = fmaxf(0.0f, b->cooldownTimer - dt);

    float toPlayer = atan2f(p->pos.y - b->pos.y, p->pos.x - b->pos.x);
    float d = dist2D(b->pos.x, b->pos.y, p->pos.x, p->pos.y);
    bool enraged = (b->phase == 2);

    if (b->state == AI_STUNNED) {
        b->stateTimer -= dt;
        if (b->stateTimer <= 0.0f) {
            b->state = AI_CHASE;
            b->cooldownTimer = enraged ? 0.55f : 0.85f;
        }
    } else if (b->state == AI_WINDUP) {
        b->stateTimer -= dt;
        if (b->stateTimer <= 0.0f) startBossAttack(gs);
    } else if (b->state == AI_ATTACKING) {
        b->stateTimer -= dt;
        float chargeSpd = enraged ? 465.0f : 395.0f;
        b->pos.x += cosf(b->aimAngle) * chargeSpd * dt;
        b->pos.y += sinf(b->aimAngle) * chargeSpd * dt;
        bool hitWall = constrainToArena(gs, &b->pos, b->radius);

        if (!b->didHitThisAttack && dist2D(b->pos.x, b->pos.y, p->pos.x, p->pos.y) <= b->radius + p->radius + 6.0f) {
            b->didHitThisAttack = true;
            damagePlayer(gs, 22, b->pos);
        }

        if (hitWall) {
            b->state = AI_STUNNED;
            b->stateTimer = 0.70f;
            addShake(gs, 7.0f, 0.22f);
            addPopup(gs, (Vector2){b->pos.x, b->pos.y - 50.0f}, "CRASH!", GOLD);
        } else if (b->stateTimer <= 0.0f) {
            b->state = AI_CHASE;
            b->cooldownTimer = enraged ? 0.80f : 1.15f;
        }
    } else {
        b->aimAngle = toPlayer;
        b->faceLeft = (cosf(b->aimAngle) < 0.0f);
        float moveSpd = enraged ? 105.0f : 80.0f;
        b->pos.x += cosf(toPlayer) * moveSpd * dt;
        b->pos.y += sinf(toPlayer) * moveSpd * dt;

        if (dist2D(b->pos.x, b->pos.y, p->pos.x, p->pos.y) <= b->radius + p->radius + 4.0f) {
            damagePlayer(gs, 18, b->pos);
        }

        if (b->cooldownTimer <= 0.0f) {
            static const BossAttack p1[] = {BOSS_VOLLEY, BOSS_CHARGE, BOSS_SLAM};
            static const BossAttack p2[] = {BOSS_VOLLEY, BOSS_CHARGE, BOSS_SLAM, BOSS_VOLLEY};
            b->attack = (d < 150.0f && (b->patternIdx % 2 == 1))
                ? BOSS_SLAM
                : (enraged ? p2[b->patternIdx % 4] : p1[b->patternIdx % 3]);
            b->patternIdx += 1;
            b->windupTotal = (b->attack == BOSS_SLAM) ? 0.68f : (enraged ? 0.50f : 0.62f);
            b->state = AI_WINDUP;
            b->stateTimer = b->windupTotal;
            b->didHitThisAttack = false;
            b->aimAngle = toPlayer;
            b->faceLeft = (cosf(b->aimAngle) < 0.0f);
        }
    }

    constrainToArena(gs, &b->pos, b->radius);
}

static void updateProjectiles(GameState *gs, float dt) {
    const LevelDef *lv = &gs->levels[gs->levelIndex];

    for (int i = 0; i < gs->projCount; ++i) {
        Projectile *pr = &gs->projs[i];
        pr->life -= dt;
        pr->pos.x += pr->vel.x * dt;
        pr->pos.y += pr->vel.y * dt;

        bool hitBarrier = false;
        if (pr->pos.x < WALL_THICK + pr->radius || pr->pos.x > (float)ARENA_W - WALL_THICK - pr->radius ||
            pr->pos.y < TOP_WALL + pr->radius || pr->pos.y > (float)ARENA_H - WALL_THICK - pr->radius) {
            hitBarrier = true;
        } else {
            for (int j = 0; j < lv->obstacleCount; ++j) {
                if (pointInRectPad(pr->pos, lv->obstacles[j].rect, pr->radius * 0.5f)) {
                    hitBarrier = true;
                    break;
                }
            }
        }

        if (hitBarrier) {
            if (pr->isRocket) explodeRocket(gs, pr->pos, pr->damage, pr->knockback);
            else spawnBurst(gs, pr->pos, 4, pr->color, WHITE, 25.0f, 70.0f);
            pr->life = 0.0f;
            continue;
        }

        if (pr->fromPlayer) {
            for (int e = 0; e < gs->enemyCount; ++e) {
                Enemy *en = &gs->enemies[e];
                if (en->hp > 0 && dist2D(pr->pos.x, pr->pos.y, en->pos.x, en->pos.y) <= pr->radius + en->radius) {
                    if (pr->isRocket) explodeRocket(gs, pr->pos, pr->damage, pr->knockback);
                    else damageZombie(gs, en, pr->damage, atan2f(pr->vel.y, pr->vel.x), pr->knockback);
                    pr->life = 0.0f;
                    break;
                }
            }
            if (pr->life > 0.0f && gs->boss.active && gs->boss.hp > 0) {
                if (dist2D(pr->pos.x, pr->pos.y, gs->boss.pos.x, gs->boss.pos.y) <= pr->radius + gs->boss.radius) {
                    if (pr->isRocket) explodeRocket(gs, pr->pos, pr->damage, pr->knockback);
                    else damageBoss(gs, pr->damage);
                    pr->life = 0.0f;
                }
            }
        } else {
            if (dist2D(pr->pos.x, pr->pos.y, gs->player.pos.x, gs->player.pos.y) <= pr->radius + gs->player.radius) {
                damagePlayer(gs, pr->damage, pr->pos);
                pr->life = 0.0f;
            }
        }
    }

    int write = 0;
    for (int i = 0; i < gs->projCount; ++i) {
        if (gs->projs[i].life > 0.0f) gs->projs[write++] = gs->projs[i];
    }
    gs->projCount = write;
}

static void updatePickups(GameState *gs) {
    int write = 0;
    for (int i = 0; i < gs->pickupCount; ++i) {
        Pickup pk = gs->pickups[i];
        if (dist2D(pk.pos.x, pk.pos.y, gs->player.pos.x, gs->player.pos.y) <= pk.radius + gs->player.radius + 5.0f) {
            if (pk.kind == 0 && gs->player.hp < gs->player.maxHp) {
                gs->player.hp = (gs->player.hp + 25 <= gs->player.maxHp) ? (gs->player.hp + 25) : gs->player.maxHp;
                playSfx(&gs->audio, SND_HEAL);
                spawnBurst(gs, pk.pos, 10, (Color){255, 77, 109, 255}, WHITE, 35.0f, 95.0f);
                addPopup(gs, (Vector2){gs->player.pos.x, gs->player.pos.y - 26.0f}, "+25 HP", (Color){255, 143, 163, 255});
            } else {
                gs->score += 150;
                playSfx(&gs->audio, SND_HEAL);
                addPopup(gs, (Vector2){gs->player.pos.x, gs->player.pos.y - 26.0f}, "+150", GOLD);
            }
        } else {
            gs->pickups[write++] = pk;
        }
    }
    gs->pickupCount = write;
}

static void updateVisualFX(GameState *gs, float dt) {
    int w = 0;
    for (int i = 0; i < gs->shockwaveCount; ++i) {
        gs->shockwaves[i].life -= dt;
        if (gs->shockwaves[i].life > 0.0f) gs->shockwaves[w++] = gs->shockwaves[i];
    }
    gs->shockwaveCount = w;

    float damp = powf(0.08f, dt);
    w = 0;
    for (int i = 0; i < gs->particleCount; ++i) {
        Particle *pt = &gs->particles[i];
        pt->life -= dt;
        pt->pos.x += pt->vel.x * dt;
        pt->pos.y += pt->vel.y * dt;
        pt->vel.x *= damp;
        pt->vel.y *= damp;
        if (pt->life > 0.0f) gs->particles[w++] = *pt;
    }
    gs->particleCount = w;

    w = 0;
    for (int i = 0; i < gs->popupCount; ++i) {
        gs->popups[i].life -= dt;
        gs->popups[i].pos.y -= 28.0f * dt;
        if (gs->popups[i].life > 0.0f) gs->popups[w++] = gs->popups[i];
    }
    gs->popupCount = w;
}

static void checkProgression(GameState *gs) {
    const LevelDef *lv = &gs->levels[gs->levelIndex];
    if (lv->isBoss || gs->enemyCount > 0) return;

    int nextWave = gs->waveIndex + 1;
    if (nextWave < lv->waveTotal) {
        spawnWave(gs, nextWave);
        addPopup(gs, (Vector2){ARENA_W * 0.5f, 102.0f}, TextFormat("WAVE %d!", nextWave + 1), lv->theme.accent);
    } else {
        gs->score += 300;
        playSfx(&gs->audio, SND_LEVEL_CLEAR);
        rollGunDraft(gs);
        gs->mode = MODE_LEVEL_CLEAR;
        gs->modeTimer = 0.0f;
    }
}

static void updateLevelClearChoice(GameState *gs, Vector2 mouseArenaPos) {
    if (gs->modeTimer < 0.25f) return;

    if (IsKeyPressed(KEY_ONE))   { advanceFromClearWithGun(gs, gs->draftChoices[0]); return; }
    if (IsKeyPressed(KEY_TWO))   { advanceFromClearWithGun(gs, gs->draftChoices[1]); return; }
    if (IsKeyPressed(KEY_THREE)) { advanceFromClearWithGun(gs, gs->draftChoices[2]); return; }
    if (IsKeyPressed(KEY_FOUR) || IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) {
        advanceFromClearWithGun(gs, gs->player.activeGun);
        return;
    }

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        for (int k = 0; k < 3; ++k) {
            Rectangle card = { (ARENA_W * 0.5f - 295.0f) + (float)k * 200.0f, 225.0f, 190.0f, 165.0f };
            if (CheckCollisionPointRec(mouseArenaPos, card)) {
                advanceFromClearWithGun(gs, gs->draftChoices[k]);
                return;
            }
        }
        Rectangle keepBtn = { ARENA_W * 0.5f - 210.0f, 412.0f, 420.0f, 52.0f };
        if (CheckCollisionPointRec(mouseArenaPos, keepBtn)) {
            advanceFromClearWithGun(gs, gs->player.activeGun);
            return;
        }
    }
}

static void updateGame(GameState *gs, float dt, Vector2 mouseArenaPos) {
    gs->timeSec += dt;
    gs->modeTimer += dt;
    gs->mousePos = mouseArenaPos;

    if (IsKeyPressed(KEY_M)) gs->audio.muted = !gs->audio.muted;

    if (IsKeyPressed(KEY_P) || IsKeyPressed(KEY_ESCAPE)) {
        if (gs->mode == MODE_PLAYING) gs->mode = MODE_PAUSED;
        else if (gs->mode == MODE_PAUSED) gs->mode = MODE_PLAYING;
    }

    if (IsKeyPressed(KEY_R) && gs->mode != MODE_TITLE) {
        startNewRun(gs);
        return;
    }

    if (gs->shakeTimer > 0.0f) {
        gs->shakeTimer = fmaxf(0.0f, gs->shakeTimer - dt);
        if (gs->shakeTimer == 0.0f) gs->shakeStrength = 0.0f;
    }

    if (gs->mode == MODE_TITLE) {
        if (IsKeyPressed(KEY_ONE) || IsKeyPressed(KEY_A) || IsKeyPressed(KEY_LEFT)) gs->selectedChar = 0;
        if (IsKeyPressed(KEY_TWO) || IsKeyPressed(KEY_D) || IsKeyPressed(KEY_RIGHT)) gs->selectedChar = 1;

        Rectangle card0 = { ARENA_W * 0.5f - 200.0f, 240.0f, 180.0f, 130.0f };
        Rectangle card1 = { ARENA_W * 0.5f + 20.0f,  240.0f, 180.0f, 130.0f };
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (CheckCollisionPointRec(mouseArenaPos, card0)) {
                gs->selectedChar = 0;
                gs->player.charChoice = 0;
                return;
            }
            if (CheckCollisionPointRec(mouseArenaPos, card1)) {
                gs->selectedChar = 1;
                gs->player.charChoice = 1;
                return;
            }
        }
        gs->player.charChoice = gs->selectedChar;
    }

    if (gs->mode == MODE_LEVEL_CLEAR) {
        updateLevelClearChoice(gs, mouseArenaPos);
        updateVisualFX(gs, dt);
        return;
    }

    if (gs->mode != MODE_PLAYING) {
        if (gs->modeTimer > 0.30f &&
            (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER) || IsMouseButtonPressed(MOUSE_BUTTON_LEFT))) {
            handleConfirm(gs);
        }
        updateVisualFX(gs, dt);
        return;
    }

    if (gs->hitstop > 0.0f) {
        gs->hitstop = fmaxf(0.0f, gs->hitstop - dt);
        updateVisualFX(gs, dt);
        return;
    }

    gs->runTime += dt;
    updatePlayer(gs, dt);
    updateZombies(gs, dt);
    updateBoss(gs, dt);
    updateProjectiles(gs, dt);
    updatePickups(gs);
    updateVisualFX(gs, dt);
    checkProgression(gs);
}

// -----------------------------------------------------------------------------
// Rendering: City Streets, ZombiePack Sprites, Guns, & HUD Bars (Images 4 & 5)
// -----------------------------------------------------------------------------
static void drawCityObstacle(const GameState *gs, const Obstacle *obs) {
    Rectangle r = obs->rect;
    // Drop shadow
    DrawRectangleRec((Rectangle){r.x + 5, r.y + 7, r.width, r.height}, (Color){0, 0, 0, 105});

    if (obs->kind == OBS_CAR_TAXI || obs->kind == OBS_CAR_POLICE || obs->kind == OBS_VAN_AMBULANCE ||
        obs->kind == OBS_CAR_JEEP || obs->kind == OBS_CAR_BUS || obs->kind == OBS_CAR_TAXI_BURNT) {
        Texture2D vTex = gs->atlas.vehTaxi;
        Rectangle vSrc = {9.0f, 32.0f, 83.0f, 40.0f};
        switch (obs->kind) {
            case OBS_CAR_POLICE:
                vTex = gs->atlas.vehPolice;
                vSrc = (Rectangle){9.0f, 30.0f, 84.0f, 42.0f};
                break;
            case OBS_VAN_AMBULANCE:
                vTex = gs->atlas.vehAmbulance;
                vSrc = (Rectangle){20.0f, 42.0f, 103.0f, 50.0f};
                break;
            case OBS_CAR_JEEP:
                vTex = gs->atlas.vehJeep;
                vSrc = (Rectangle){19.0f, 27.0f, 60.0f, 46.0f};
                break;
            case OBS_CAR_BUS:
                vTex = gs->atlas.vehBus;
                vSrc = (Rectangle){37.0f, 67.0f, 142.0f, 63.0f};
                break;
            case OBS_CAR_TAXI_BURNT:
                vTex = gs->atlas.vehTaxiBurnt;
                vSrc = (Rectangle){8.0f, 33.0f, 85.0f, 39.0f};
                break;
            default:
                break;
        }
        DrawTexturePro(vTex, vSrc, r, (Vector2){0.0f, 0.0f}, 0.0f, WHITE);

        if (obs->kind == OBS_CAR_POLICE) {
            bool redOn = (((int)(gs->timeSec * 6.0f)) % 2) == 0;
            DrawCircleV((Vector2){r.x + r.width * 0.44f, r.y + r.height * 0.36f}, 4.5f,
                        redOn ? (Color){255, 50, 60, 210} : (Color){50, 140, 255, 210});
            DrawCircleV((Vector2){r.x + r.width * 0.44f, r.y + r.height * 0.64f}, 4.5f,
                        redOn ? (Color){50, 140, 255, 210} : (Color){255, 50, 60, 210});
        } else if (obs->kind == OBS_VAN_AMBULANCE) {
            bool flash = (((int)(gs->timeSec * 5.0f)) % 2) == 0;
            if (flash) {
                DrawCircleV((Vector2){r.x + r.width * 0.66f, r.y + r.height * 0.50f}, 5.5f, (Color){255, 70, 70, 165});
            }
        }
    } else if (obs->kind == OBS_BARRIER) {
        // Concrete highway barricade with red/white hazard stripes
        DrawRectangleRec(r, (Color){142, 148, 158, 255});
        DrawRectangleLinesEx(r, 2.0f, (Color){36, 40, 48, 255});
        if (r.width >= r.height) {
            for (int x = (int)r.x + 6; x < (int)(r.x + r.width - 8); x += 18) {
                DrawRectangle(x, (int)r.y + 4, 9, (int)r.height - 8, (Color){214, 58, 52, 255});
            }
        } else {
            for (int y = (int)r.y + 6; y < (int)(r.y + r.height - 8); y += 18) {
                DrawRectangle((int)r.x + 4, y, (int)r.width - 8, 9, (Color){214, 58, 52, 255});
            }
        }
    } else if (obs->kind == OBS_DUMPSTER) {
        DrawRectangleRec(r, (Color){54, 64, 72, 255});
        DrawRectangleLinesEx(r, 2.0f, (Color){24, 28, 34, 255});
        DrawTexturePro(gs->atlas.propTrash, (Rectangle){7.0f, 28.0f, 18.0f, 29.0f},
                       (Rectangle){r.x + 6.0f, r.y + 4.0f, 26.0f, r.height - 8.0f}, (Vector2){0, 0}, 0.0f, WHITE);
        DrawTexturePro(gs->atlas.propVending, (Rectangle){3.0f, 25.0f, 26.0f, 32.0f},
                       (Rectangle){r.x + 36.0f, r.y + 2.0f, 32.0f, r.height - 4.0f}, (Vector2){0, 0}, 0.0f, WHITE);
    } else {
        // Bio-hazard barrel
        DrawRectangleRec(r, (Color){54, 62, 74, 255});
        DrawRectangleLinesEx(r, 2.0f, (Color){20, 24, 30, 255});
        Vector2 c = { r.x + r.width * 0.5f, r.y + r.height * 0.5f };
        float pulse = 1.0f + sinf(gs->timeSec * 8.0f + r.x) * 0.14f;
        DrawCircleV(c, 15.0f, (Color){24, 34, 24, 255});
        DrawCircleV(c, 16.0f * pulse, (Color){110, 235, 80, 95});
        DrawCircleV(c, 8.0f * pulse, (Color){150, 250, 100, 255});
    }
}

static void drawCityArena(const GameState *gs, const LevelDef *lv) {
    const CityTheme *t = &lv->theme;
    ClearBackground(t->buildingFill);

    const int ix = (int)WALL_THICK;
    const int iy = (int)TOP_WALL;
    const int iw = ARENA_W - ix * 2;
    const int ih = ARENA_H - iy - ix;
    const int sidewalkH = 48;

    // 1. Asphalt street floor
    DrawRectangle(ix, iy, iw, ih, t->asphaltA);
    for (int y = iy; y < iy + ih; y += 32) {
        for (int x = ix; x < ix + iw; x += 32) {
            if ((((x - ix) / 32 + (y - iy) / 32) % 2) == 1) {
                DrawRectangle(x, y, 32, 32, t->asphaltB);
            }
        }
    }

    // Optional vertical cross-street on Plaza / Boss intersection
    if (t->crossStreet) {
        int crossX = ARENA_W / 2 - 90;
        DrawRectangle(crossX, iy, 180, ih, t->asphaltB);
        for (int y = iy + 18; y < iy + ih - 18; y += 34) {
            DrawRectangle(ARENA_W / 2 - 3, y, 6, 18, t->roadLine);
        }
    }

    // 2. Top & Bottom Concrete Sidewalks with curb bevels & paver tiles
    DrawRectangle(ix, iy, iw, sidewalkH, t->sidewalkFill);
    DrawRectangle(ix, iy + ih - sidewalkH, iw, sidewalkH, t->sidewalkFill);
    for (int x = ix; x < ix + iw; x += 36) {
        DrawLine(x, iy, x, iy + sidewalkH, (Color){0, 0, 0, 45});
        DrawLine(x, iy + ih - sidewalkH, x, iy + ih, (Color){0, 0, 0, 45});
    }
    DrawRectangle(ix, iy + sidewalkH - 5, iw, 5, t->curbColor);
    DrawRectangle(ix, iy + ih - sidewalkH, iw, 5, t->curbColor);

    // 3. Dashed Yellow Center Lane Divider along the road
    int roadMidY = iy + ih / 2;
    for (int x = ix + 16; x < ix + iw - 24; x += 42) {
        DrawRectangle(x, roadMidY - 3, 24, 6, t->roadLine);
    }

    // 4. White Pedestrian Crosswalks
    int roadTop = iy + sidewalkH + 10;
    int roadBot = iy + ih - sidewalkH - 10;
    for (int y = roadTop; y < roadBot - 10; y += 24) {
        DrawRectangle(ix + 122, y, 32, 13, (Color){228, 232, 240, 175});
        DrawRectangle(ix + iw - 154, y, 32, 13, (Color){228, 232, 240, 175});
    }

    // 5. Street Manhole Covers
    DrawCircle(340, roadMidY + 46, 12, (Color){68, 72, 82, 255});
    DrawCircleLines(340, roadMidY + 46, 12, (Color){28, 30, 36, 255});
    DrawCircle(640, roadMidY - 46, 12, (Color){68, 72, 82, 255});
    DrawCircleLines(640, roadMidY - 46, 12, (Color){28, 30, 36, 255});

    // 6. Storefront Facades (CityPack Buildings), RetroTrees & Street Props on Sidewalks
    for (int bx = ix + 14; bx < ix + iw - 90; bx += 145) {
        int bIdx = ((bx - ix) / 145 + lv->id) % 3;
        Texture2D bTex = (bIdx == 0) ? gs->atlas.bldg1 : (bIdx == 1 ? gs->atlas.bldg2 : gs->atlas.bldg3);
        float bw = (float)bTex.width;
        float bh = (float)bTex.height;
        DrawTexturePro(
            bTex,
            (Rectangle){0.0f, bh - 56.0f, bw, 56.0f},
            (Rectangle){(float)bx, (float)iy - 14.0f, bw * 0.62f, 35.0f},
            (Vector2){0.0f, 0.0f},
            0.0f,
            WHITE
        );
    }

    // Sidewalk streetlamps, hydrants, trashbins & vending machines
    const int propXs[5] = { ix + 195, ix + 365, ix + 525, ix + 695, ix + 835 };
    for (int pIdx = 0; pIdx < 5; ++pIdx) {
        int px = propXs[pIdx];
        DrawTexturePro(gs->atlas.propLamp, (Rectangle){3.0f, 12.0f, 26.0f, 45.0f},
                       (Rectangle){(float)px, (float)(iy + 4), 22.0f, 38.0f}, (Vector2){0, 0}, 0.0f, WHITE);
        if (pIdx % 2 == 0) {
            DrawTexturePro(gs->atlas.propHydrant, (Rectangle){10.0f, 36.0f, 12.0f, 21.0f},
                           (Rectangle){(float)(px + 32), (float)(iy + 18), 14.0f, 24.0f}, (Vector2){0, 0}, 0.0f, WHITE);
        } else {
            DrawTexturePro(gs->atlas.propVending, (Rectangle){3.0f, 25.0f, 26.0f, 32.0f},
                           (Rectangle){(float)(px + 28), (float)(iy + ih - 36), 24.0f, 30.0f}, (Vector2){0, 0}, 0.0f, WHITE);
        }
        if (pIdx == 1 || pIdx == 3) {
            DrawTexturePro(gs->atlas.propTrash, (Rectangle){7.0f, 28.0f, 18.0f, 29.0f},
                           (Rectangle){(float)(px - 22), (float)(iy + ih - 32), 16.0f, 26.0f}, (Vector2){0, 0}, 0.0f, WHITE);
        }
    }

    // RetroTrees lining sidewalks and city perimeter corners
    const int treeXs[4] = { ix + 6, ix + 280, ix + 600, ix + iw - 42 };
    for (int tIdx = 0; tIdx < 4; ++tIdx) {
        int treeCell = (tIdx + lv->id) % 4;
        Rectangle tSrc = { (float)(treeCell * 32), 0.0f, 32.0f, 32.0f };
        DrawTexturePro(gs->atlas.treeSheet, tSrc,
                       (Rectangle){(float)treeXs[tIdx], (float)(iy + 2), 36.0f, 36.0f}, (Vector2){0, 0}, 0.0f, WHITE);
        DrawTexturePro(gs->atlas.treeSheet, tSrc,
                       (Rectangle){(float)treeXs[tIdx], (float)(iy + ih - 38), 36.0f, 36.0f}, (Vector2){0, 0}, 0.0f, WHITE);
    }

    DrawRectangleLinesEx((Rectangle){(float)ix, (float)iy, (float)iw, (float)ih}, 2.5f, t->buildingTrim);

    // 7. City Obstacles (TopDown Vehicles, Barriers, Dumpsters)
    for (int i = 0; i < lv->obstacleCount; ++i) {
        drawCityObstacle(gs, &lv->obstacles[i]);
    }
}

static void drawTelegraphs(const GameState *gs) {
    for (int i = 0; i < gs->enemyCount; ++i) {
        const Enemy *e = &gs->enemies[i];
        if (e->state != AI_WINDUP) continue;
        if (e->kind == ZOM_CHARGER) {
            Vector2 end = { e->pos.x + cosf(e->aimAngle) * 260.0f, e->pos.y + sinf(e->aimAngle) * 260.0f };
            DrawLineEx(e->pos, end, e->radius * 1.5f, (Color){255, 70, 85, 115});
        } else if (e->kind == ZOM_SPITTER) {
            Vector2 end = { e->pos.x + cosf(e->aimAngle) * 250.0f, e->pos.y + sinf(e->aimAngle) * 250.0f };
            DrawLineDashed(e->pos, end, 8, 6, (Color){140, 235, 90, 150});
        }
    }

    const Boss *b = &gs->boss;
    if (b->active && b->hp > 0 && b->state == AI_WINDUP) {
        if (b->attack == BOSS_CHARGE) {
            Vector2 end = { b->pos.x + cosf(b->aimAngle) * 440.0f, b->pos.y + sinf(b->aimAngle) * 440.0f };
            DrawLineEx(b->pos, end, b->radius * 1.7f, (Color){255, 65, 80, 115});
        } else if (b->attack == BOSS_SLAM) {
            float prog = 1.0f - (b->stateTimer / b->windupTotal);
            float r = 44.0f + prog * 124.0f;
            DrawRing(b->pos, r - 3.5f, r, 0.0f, 360.0f, 36, (Color){140, 240, 90, 195});
        }
    }
}

static void drawZombieFromSheet(Texture2D sheet, int spriteIdx, Vector2 pos, float scale, bool faceLeft, float wobbleDeg, Color tint) {
    int col = spriteIdx % 8;
    int row = spriteIdx / 8;
    Rectangle src = {
        (float)(col * 32),
        (float)(row * 32),
        faceLeft ? -32.0f : 32.0f,
        32.0f
    };
    float w = 32.0f * scale;
    float h = 32.0f * scale;
    Rectangle dst = { pos.x, pos.y, w, h };
    Vector2 origin = { w * 0.5f, h * 0.55f };
    DrawTexturePro(sheet, src, dst, origin, wobbleDeg, tint);
}

static void drawZombies(const GameState *gs) {
    for (int i = 0; i < gs->enemyCount; ++i) {
        const Enemy *e = &gs->enemies[i];
        const ZombieSpec *spec = &ZOMBIE_SPECS[e->kind];

        float bob = sinf(gs->timeSec * 9.0f + e->seed) * 2.0f;
        float wobble = sinf(gs->timeSec * 8.0f + e->seed) * 4.5f;

        DrawEllipse((int)e->pos.x, (int)(e->pos.y + e->radius * 0.85f),
                    e->radius * 0.82f, e->radius * 0.36f, (Color){0, 0, 0, 105});

        Color tint = (e->flashTimer > 0.0f) ? (Color){255, 130, 130, 255} : WHITE;
        drawZombieFromSheet(
            gs->atlas.zombieSheet,
            e->spriteIdx,
            (Vector2){e->pos.x, e->pos.y + bob},
            spec->scale,
            e->faceLeft,
            wobble,
            tint
        );

        float topY = e->pos.y - (32.0f * spec->scale) * 0.58f;
        if (e->state == AI_WINDUP) {
            drawTextCentered("!", (int)e->pos.x, (int)(topY - 14.0f), 16, (Color){255, 77, 109, 255});
        }

        if (e->hp < e->maxHp) {
            float bw = 32.0f;
            DrawRectangle((int)(e->pos.x - bw * 0.5f - 1.0f), (int)(topY - 6.0f),
                          (int)(bw + 2.0f), 6, (Color){0, 0, 0, 190});
            DrawRectangle((int)(e->pos.x - bw * 0.5f), (int)(topY - 5.0f),
                          (int)(bw * clampf((float)e->hp / (float)e->maxHp, 0.0f, 1.0f)), 4, (Color){228, 70, 85, 255});
        }
    }
}

static void drawBoss(const GameState *gs) {
    const Boss *b = &gs->boss;
    if (!b->active || b->hp <= 0) return;

    if (b->phase == 2) {
        float pulse = 1.0f + sinf(gs->timeSec * 10.0f) * 0.1f;
        DrawCircleV(b->pos, (b->radius + 16.0f) * pulse, (Color){255, 60, 40, 72});
    }

    DrawEllipse((int)b->pos.x, (int)(b->pos.y + b->radius * 0.90f),
                b->radius * 0.95f, b->radius * 0.42f, (Color){0, 0, 0, 125});

    float bob = sinf(gs->timeSec * 6.0f) * 2.5f;
    float wobble = sinf(gs->timeSec * 5.0f) * 3.5f;
    Color tint = (b->flashTimer > 0.0f)
        ? (Color){255, 130, 130, 255}
        : (b->phase == 2 ? (Color){255, 185, 185, 255} : WHITE);

    drawZombieFromSheet(
        gs->atlas.zombieSheet,
        b->spriteIdx,
        (Vector2){b->pos.x, b->pos.y + bob},
        3.1f,
        b->faceLeft,
        wobble,
        tint
    );

    if (b->state == AI_STUNNED) {
        for (int i = 0; i < 4; ++i) {
            float a = gs->timeSec * 8.0f + (float)i * (PI * 0.5f);
            DrawCircleV((Vector2){b->pos.x + cosf(a) * (b->radius + 8.0f), b->pos.y - b->radius - 10.0f + sinf(a) * 4.0f}, 4.0f, GOLD);
        }
    }
}

static void drawPlayer(const GameState *gs) {
    const Player *p = &gs->player;
    float alpha = (p->invulnTimer > 0.0f && (((int)(gs->timeSec * 18.0f) % 2) == 0)) ? 0.45f : 1.0f;

    DrawEllipse((int)p->pos.x, (int)(p->pos.y + p->radius * 0.85f),
                p->radius * 0.85f, p->radius * 0.40f, (Color){0, 0, 0, (unsigned char)(96.0f * alpha)});

    Texture2D charTex = p->moving ? gs->atlas.humanWalk[p->charChoice] : gs->atlas.humanIdle[p->charChoice];
    int row = angleToAdvRow(p->aimAngle);
    int frame = ((int)(gs->timeSec * (p->moving ? 11.0f : 6.0f))) % 8;
    float scale = 2.0f;
    float w = 48.0f * scale;
    float h = 64.0f * scale;

    DrawTexturePro(
        charTex,
        (Rectangle){(float)(frame * 48), (float)(row * 64), 48.0f, 64.0f},
        (Rectangle){p->pos.x - w * 0.5f, p->pos.y - h * 0.50f, w, h},
        (Vector2){0.0f, 0.0f},
        0.0f,
        Fade(WHITE, alpha)
    );

    Texture2D gunTex = gs->atlas.guns[p->activeGun];
    float gScale = 2.0f;
    float gw = (float)gunTex.width * gScale;
    float gh = (float)gunTex.height * gScale;
    bool flipY = (cosf(p->aimAngle) < 0.0f);

    float distOut = 14.0f - p->gunRecoil;
    Vector2 gunPos = {
        p->pos.x + cosf(p->aimAngle) * distOut,
        p->pos.y + 4.0f + sinf(p->aimAngle) * distOut
    };

    DrawTexturePro(
        gunTex,
        (Rectangle){0.0f, 0.0f, (float)gunTex.width, flipY ? -(float)gunTex.height : (float)gunTex.height},
        (Rectangle){gunPos.x, gunPos.y, gw, gh},
        (Vector2){gw * 0.25f, gh * 0.5f},
        p->aimAngle * RAD2DEG,
        Fade(WHITE, alpha)
    );

    if (p->muzzleFlashTimer > 0.0f) {
        Vector2 flashPos = {
            p->pos.x + cosf(p->aimAngle) * (distOut + gw * 0.65f),
            p->pos.y + 4.0f + sinf(p->aimAngle) * (distOut + gw * 0.65f)
        };
        DrawCircleV(flashPos, 7.0f, (Color){255, 240, 140, 220});
        DrawCircleV(flashPos, 3.5f, WHITE);
    }

    // Reload bar above player for slow-reload weapons (Rocket Launcher, Sniper, Shotgun)
    if (p->gunCooldown > 0.0f && p->gunCooldownMax >= 0.42f) {
        float pct = 1.0f - clampf(p->gunCooldown / p->gunCooldownMax, 0.0f, 1.0f);
        int bw = 36;
        int bx = (int)(p->pos.x - bw * 0.5f);
        int by = (int)(p->pos.y - 36.0f);
        DrawRectangle(bx - 1, by - 1, bw + 2, 6, (Color){0, 0, 0, 200});
        DrawRectangle(bx, by, (int)((float)bw * pct), 4, (Color){255, 196, 64, 255});
    }
}

static void drawPixelBarFrame(int x, int y, int w, int h, float ratio, Color fillCol, Color fillHi) {
    Color darkOut = { 26,  10,  22, 255};
    Color plumMid = { 82,  30,  56, 255};
    Color plumHi  = {132,  46,  78, 255};
    Color trackBg = { 20,   8,  16, 255};

    DrawRectangle(x, y, w, h, darkOut);
    DrawRectangle(x + 2, y + 2, w - 4, h - 4, plumMid);
    DrawRectangle(x + 4, y + 4, w - 8, h - 8, plumHi);
    DrawRectangle(x + 6, y + 6, w - 12, h - 12, trackBg);

    int innerW = w - 12;
    int innerH = h - 12;
    int fillW = (int)((float)innerW * clampf(ratio, 0.0f, 1.0f));
    if (fillW > 0) {
        DrawRectangle(x + 6, y + 6, fillW, innerH, fillCol);
        DrawRectangle(x + 6, y + 6, fillW, 4, fillHi);
    }
}

static void drawHUD(const GameState *gs, const LevelDef *lv) {
    DrawRectangle(0, 0, ARENA_W, 56, (Color){12, 14, 22, 224});
    DrawRectangle(0, 55, ARENA_W, 2, (Color){82, 30, 56, 220});

    // 1. Player Corner Life Bar (Image 4: Heart Frame + Attached Bar)
    const Player *p = &gs->player;
    float hpRatio = (float)p->hp / (float)p->maxHp;
    drawPixelBarFrame(42, 13, 182, 30, hpRatio, (Color){186, 40, 68, 255}, (Color){236, 94, 118, 255});
    DrawTexturePro(
        gs->atlas.hudHeartBox,
        (Rectangle){0.0f, 0.0f, 15.0f, 15.0f},
        (Rectangle){10.0f, 6.0f, 45.0f, 45.0f},
        (Vector2){0.0f, 0.0f},
        0.0f,
        WHITE
    );
    DrawText(TextFormat("%d/%d", p->hp, p->maxHp), 62, 22, 13, WHITE);

    // 2. Center: Boss Bar (Image 5: Skull Frame + Boss HP Bar) OR Level/Wave
    if (lv->isBoss && gs->boss.active && gs->boss.hp > 0) {
        float bossRatio = (float)gs->boss.hp / (float)gs->boss.maxHp;
        Color bFill = (gs->boss.phase == 2) ? (Color){225, 110, 32, 255} : (Color){184, 52, 48, 255};
        Color bHi   = (gs->boss.phase == 2) ? (Color){255, 178, 72, 255} : (Color){236, 98, 78, 255};
        int barX = ARENA_W / 2 - 140;
        drawPixelBarFrame(barX + 32, 15, 290, 30, bossRatio, bFill, bHi);
        DrawTexturePro(
            gs->atlas.hudSkullBox,
            (Rectangle){0.0f, 0.0f, 15.0f, 15.0f},
            (Rectangle){(float)barX, 8.0f, 45.0f, 45.0f},
            (Vector2){0.0f, 0.0f},
            0.0f,
            WHITE
        );
        drawTextCentered("PATIENT ZERO", ARENA_W / 2 + 16, 24, 13, (Color){255, 228, 196, 255});
    } else {
        drawTextCentered(lv->name, ARENA_W / 2 + 20, 10, 14, WHITE);
        const char *waveTxt = lv->isBoss
            ? "BOSS ARENA"
            : TextFormat("WAVE %d/%d   |   ZOMBIES: %d", gs->waveIndex + 1, lv->waveTotal, gs->enemyCount);
        drawTextCentered(waveTxt, ARENA_W / 2 + 20, 30, 12, lv->theme.accent);
    }

    // 3. Top-Right: Score, Equipped Gun & Reload Indicator
    const char *scoreTxt = TextFormat("SCORE: %d", gs->score);
    int sw = MeasureText(scoreTxt, 14);
    drawTextShadow(scoreTxt, ARENA_W - sw - 14, 7, 14, GOLD);

    const char *gunTxt = (p->gunCooldown > 0.15f)
        ? TextFormat("GUN: %s (RELOAD)", GUN_SPECS[p->activeGun].name)
        : TextFormat("GUN: %s", GUN_SPECS[p->activeGun].name);
    int gw = MeasureText(gunTxt, 11);
    DrawText(gunTxt, ARENA_W - gw - 14, 26, 11, (p->gunCooldown > 0.15f) ? ORANGE : (Color){170, 220, 255, 255});

    if (p->gunCooldownMax > 0.0f) {
        float readyPct = 1.0f - clampf(p->gunCooldown / p->gunCooldownMax, 0.0f, 1.0f);
        int rw = 120;
        int rx = ARENA_W - rw - 14;
        DrawRectangle(rx, 42, rw, 5, (Color){24, 28, 42, 255});
        DrawRectangle(rx, 42, (int)((float)rw * readyPct), 5, (readyPct >= 0.99f) ? (Color){110, 231, 135, 255} : ORANGE);
    }

    DrawRectangle(0, ARENA_H - 26, ARENA_W, 26, (Color){10, 14, 24, 224});
    const char *altState = (p->altCooldown <= 0.0f) ? "BURST READY" : "RECHARGING";
    drawTextCentered(
        TextFormat("WASD: Move  |  Left Click: Shoot (%s)  |  Right Click: Heavy Burst [%s]  |  P: Pause  R: Restart  M: Mute",
                   GUN_SPECS[p->activeGun].name, altState),
        ARENA_W / 2, ARENA_H - 18, 11, (Color){185, 198, 220, 255}
    );
}

static void drawBanner(const char *title, const char *subtitle, const char *prompt, Color accent) {
    DrawRectangle(0, 0, ARENA_W, ARENA_H, (Color){8, 11, 20, 180});
    Rectangle box = { (ARENA_W - 560.0f) * 0.5f, (ARENA_H - 190.0f) * 0.5f, 560.0f, 190.0f };
    DrawRectangleRec(box, (Color){18, 24, 42, 246});
    DrawRectangleLinesEx(box, 3.0f, accent);

    int by = (int)box.y;
    drawTextCentered(title, ARENA_W / 2, by + 30, 30, accent);
    drawTextCentered(subtitle, ARENA_W / 2, by + 84, 16, WHITE);
    drawTextCentered(prompt, ARENA_W / 2, by + 136, 15, (Color){147, 197, 253, 255});
}

static void drawLevelClearArmory(const GameState *gs) {
    const char *nextName = (gs->levelIndex + 1 < LEVEL_COUNT) ? gs->levels[gs->levelIndex + 1].name : "Next Zone";
    DrawRectangle(0, 0, ARENA_W, ARENA_H, (Color){8, 11, 20, 198});

    Rectangle panel = { (ARENA_W - 650.0f) * 0.5f, 92.0f, 650.0f, 405.0f };
    DrawRectangleRec(panel, (Color){18, 24, 42, 248});
    DrawRectangleLinesEx(panel, 3.0f, (Color){110, 231, 135, 255});
    DrawRectangleLinesEx((Rectangle){panel.x + 6, panel.y + 6, panel.width - 12, panel.height - 12}, 1.0f, GOLD);

    drawTextCentered("DISTRICT CLEARED! (+25 HP RESTORED)", ARENA_W / 2, 114, 24, (Color){110, 231, 135, 255});
    drawTextCentered(TextFormat("Next: %s", nextName), ARENA_W / 2, 148, 14, (Color){210, 224, 245, 255});
    drawTextCentered("CHOOSE A NEW GUN FOR THE NEXT LEVEL (OR KEEP YOUR CURRENT ONE):", ARENA_W / 2, 184, 14, GOLD);

    for (int k = 0; k < 3; ++k) {
        GunId gid = gs->draftChoices[k];
        const GunSpec *spec = &GUN_SPECS[gid];
        Rectangle card = { (ARENA_W * 0.5f - 295.0f) + (float)k * 200.0f, 225.0f, 190.0f, 165.0f };
        bool hover = CheckCollisionPointRec(gs->mousePos, card);

        DrawRectangleRec(card, hover ? (Color){40, 54, 86, 255} : (Color){26, 34, 56, 255});
        DrawRectangleLinesEx(card, hover ? 3.0f : 1.5f, hover ? GOLD : (Color){92, 112, 154, 255});

        Texture2D gTex = gs->atlas.guns[gid];
        float gScale = 4.0f;
        float gw = (float)gTex.width * gScale;
        float gh = (float)gTex.height * gScale;
        DrawTexturePro(
            gTex,
            (Rectangle){0.0f, 0.0f, (float)gTex.width, (float)gTex.height},
            (Rectangle){card.x + (card.width - gw) * 0.5f, card.y + 26.0f + (36.0f - gh) * 0.5f, gw, gh},
            (Vector2){0.0f, 0.0f},
            0.0f,
            WHITE
        );

        drawTextCentered(TextFormat("[%d] %s", k + 1, spec->name), (int)(card.x + card.width * 0.5f), (int)(card.y + 82.0f), 14, hover ? GOLD : WHITE);
        drawTextCentered(spec->tag, (int)(card.x + card.width * 0.5f), (int)(card.y + 108.0f), 12, (Color){170, 215, 255, 255});
        drawTextCentered(TextFormat("DMG %d%s  |  %.2fs", spec->damage, spec->pellets > 1 ? TextFormat("x%d", spec->pellets) : "", spec->cooldown),
                         (int)(card.x + card.width * 0.5f), (int)(card.y + 132.0f), 11, (Color){110, 231, 135, 255});
    }

    Rectangle keepBtn = { ARENA_W * 0.5f - 210.0f, 412.0f, 420.0f, 52.0f };
    bool keepHover = CheckCollisionPointRec(gs->mousePos, keepBtn);
    DrawRectangleRec(keepBtn, keepHover ? (Color){44, 58, 90, 255} : (Color){26, 34, 54, 255});
    DrawRectangleLinesEx(keepBtn, keepHover ? 3.0f : 1.5f, keepHover ? GOLD : (Color){132, 46, 78, 255});

    drawTextCentered(
        TextFormat("[4] KEEP ACTUAL GUN (%s)", GUN_SPECS[gs->player.activeGun].name),
        ARENA_W / 2,
        429,
        15,
        keepHover ? GOLD : WHITE
    );
}

static void renderGame(const GameState *gs) {
    const LevelDef *lv = &gs->levels[gs->levelIndex];

    Camera2D cam = {0};
    cam.zoom = 1.0f;
    if (gs->shakeTimer > 0.0f && gs->shakeMax > 0.0f) {
        float mag = gs->shakeStrength * (gs->shakeTimer / gs->shakeMax);
        cam.offset = (Vector2){ randf(-mag, mag), randf(-mag, mag) };
    }

    BeginMode2D(cam);
    drawCityArena(gs, lv);

    for (int i = 0; i < gs->shockwaveCount; ++i) {
        const Shockwave *sw = &gs->shockwaves[i];
        float prog = 1.0f - (sw->life / sw->maxLife);
        float r = sw->startRadius + (sw->endRadius - sw->startRadius) * prog;
        float alpha = clampf(sw->life / sw->maxLife, 0.0f, 1.0f);
        float lw = fmaxf(1.0f, sw->lineWidth * (1.0f - prog * 0.5f));
        DrawRing(sw->pos, fmaxf(0.0f, r - lw), r, 0.0f, 360.0f, 36, Fade(sw->color, alpha));
    }

    for (int i = 0; i < gs->pickupCount; ++i) {
        float bob = sinf(gs->timeSec * 5.0f + gs->pickups[i].pos.x) * 3.0f;
        Vector2 p = { gs->pickups[i].pos.x, gs->pickups[i].pos.y + bob };
        if (gs->pickups[i].kind == 0) {
            DrawRectangleRounded((Rectangle){p.x - 10, p.y - 8, 20, 16}, 0.2f, 4, WHITE);
            DrawRectangle((int)(p.x - 2), (int)(p.y - 5), 4, 10, RED);
            DrawRectangle((int)(p.x - 5), (int)(p.y - 2), 10, 4, RED);
        } else {
            DrawRectangleRounded((Rectangle){p.x - 9, p.y - 7, 18, 14}, 0.2f, 4, GOLD);
            DrawRectangleLinesEx((Rectangle){p.x - 9, p.y - 7, 18, 14}, 1.5f, BLACK);
        }
    }

    drawTelegraphs(gs);
    drawZombies(gs);
    drawBoss(gs);
    drawPlayer(gs);

    for (int i = 0; i < gs->projCount; ++i) {
        const Projectile *pr = &gs->projs[i];
        if (pr->isRocket) {
            float a = atan2f(pr->vel.y, pr->vel.x);
            DrawRectanglePro((Rectangle){pr->pos.x, pr->pos.y, 16.0f, 7.0f}, (Vector2){8.0f, 3.5f},
                             a * RAD2DEG, (Color){72, 92, 42, 255});
            DrawCircleV((Vector2){pr->pos.x + cosf(a) * 7.0f, pr->pos.y + sinf(a) * 7.0f}, 3.5f, RED);
        } else if (pr->fromPlayer) {
            float a = atan2f(pr->vel.y, pr->vel.x);
            Vector2 tail = { pr->pos.x - cosf(a) * 10.0f, pr->pos.y - sinf(a) * 10.0f };
            DrawLineEx(tail, pr->pos, 3.0f, pr->color);
            DrawCircleV(pr->pos, pr->radius * 0.7f, WHITE);
        } else {
            DrawCircleV(pr->pos, pr->radius + 2.0f, pr->color);
            DrawCircleV(pr->pos, pr->radius * 0.55f, (Color){230, 255, 210, 255});
        }
    }

    for (int i = 0; i < gs->particleCount; ++i) {
        const Particle *pt = &gs->particles[i];
        float alpha = clampf(pt->life / pt->maxLife, 0.0f, 1.0f);
        DrawRectangleV((Vector2){pt->pos.x - pt->size * 0.5f, pt->pos.y - pt->size * 0.5f},
                       (Vector2){pt->size, pt->size}, Fade(pt->color, alpha));
    }

    for (int i = 0; i < gs->popupCount; ++i) {
        const FloatingText *pop = &gs->popups[i];
        float alpha = clampf(pop->life / pop->maxLife, 0.0f, 1.0f);
        drawTextCentered(pop->text, (int)pop->pos.x, (int)pop->pos.y, 14, Fade(pop->color, alpha));
    }

    EndMode2D();

    drawHUD(gs, lv);

    if (gs->mode == MODE_TITLE) {
        DrawRectangle(0, 0, ARENA_W, ARENA_H, (Color){8, 11, 20, 195});
        Rectangle box = { (ARENA_W - 620.0f) * 0.5f, 70.0f, 620.0f, 455.0f };
        DrawRectangleRec(box, (Color){18, 24, 42, 248});
        DrawRectangleLinesEx(box, 3.0f, (Color){132, 46, 78, 255});
        DrawRectangleLinesEx((Rectangle){box.x + 6, box.y + 6, box.width - 12, box.height - 12}, 1.0f, GOLD);

        drawTextCentered("CLAIRE & ALEX: CITY OUTBREAK", ARENA_W / 2, 97, 28, GOLD);
        drawTextCentered("3 CITY DISTRICTS  |  THEN PATIENT ZERO", ARENA_W / 2, 138, 14, (Color){165, 180, 252, 255});
        drawTextCentered("CHOOSE YOUR SURVIVOR (CLICK OR PRESS 1 / 2):", ARENA_W / 2, 205, 14, WHITE);

        for (int c = 0; c < 2; ++c) {
            Rectangle card = { (c == 0) ? (ARENA_W * 0.5f - 200.0f) : (ARENA_W * 0.5f + 20.0f), 240.0f, 180.0f, 130.0f };
            bool sel = (gs->selectedChar == c);
            DrawRectangleRec(card, sel ? (Color){36, 48, 78, 255} : (Color){22, 28, 46, 255});
            DrawRectangleLinesEx(card, sel ? 3.0f : 1.5f, sel ? GOLD : (Color){80, 95, 130, 255});

            int titleFrame = ((int)(gs->timeSec * 6.0f)) % 8;
            Texture2D spr = gs->atlas.humanIdle[c];
            DrawTexturePro(
                spr,
                (Rectangle){(float)(titleFrame * 48 + 10), 14.0f, 28.0f, 36.0f},
                (Rectangle){card.x + 64.0f, card.y + 8.0f, 52.0f, 66.0f},
                (Vector2){0.0f, 0.0f},
                0.0f,
                WHITE
            );
            drawTextCentered(c == 0 ? "[1] CLAIRE" : "[2] ALEX", (int)(card.x + 90.0f), (int)(card.y + 80.0f), 15, sel ? GOLD : WHITE);
            drawTextCentered(c == 0 ? "Fast Runner" : "120 Max HP", (int)(card.x + 90.0f), (int)(card.y + 102.0f), 12, (Color){170, 215, 255, 255});
        }

        drawTextCentered("WASD: Move   |   Left Click: Shoot Gun   |   Right Click: Heavy Burst",
                         ARENA_W / 2, 398, 13, (Color){210, 224, 245, 255});
        drawTextCentered("After each level, pick 1 of 3 new guns (or keep your current gun!)",
                         ARENA_W / 2, 420, 12, (Color){170, 215, 255, 255});

        if (((int)(gs->timeSec * 2.5f) % 2) == 0) {
            drawTextCentered("PRESS SPACE OR ENTER TO DEPLOY", ARENA_W / 2, 468, 18, (Color){110, 231, 135, 255});
        }
    } else if (gs->mode == MODE_PAUSED) {
        drawBanner("PAUSED", "Press P or Esc to resume", "Press R to restart run", (Color){255, 209, 102, 255});
    } else if (gs->mode == MODE_LEVEL_CLEAR) {
        drawLevelClearArmory(gs);
    } else if (gs->mode == MODE_VICTORY) {
        DrawRectangle(0, 0, ARENA_W, ARENA_H, (Color){8, 11, 20, 190});
        Rectangle box = { (ARENA_W - 560.0f) * 0.5f, (ARENA_H - 260.0f) * 0.5f, 560.0f, 260.0f };
        DrawRectangleRec(box, (Color){18, 24, 42, 246});
        DrawRectangleLinesEx(box, 3.0f, GOLD);

        int vy = (int)box.y;
        drawTextCentered("VICTORY! CITY SAVED", ARENA_W / 2, vy + 28, 26, GOLD);
        drawTextCentered(TextFormat("FINAL SCORE: %d", gs->score), ARENA_W / 2, vy + 82, 18, WHITE);
        drawTextCentered(TextFormat("ZOMBIES SLAIN: %d   |   TIME: %.1fs", gs->kills, gs->runTime), ARENA_W / 2, vy + 116, 16, (Color){203, 213, 225, 255});
        const char *rank = "B";
        if (gs->damageTaken <= 30) rank = "S";
        else if (gs->damageTaken <= 70) rank = "A";
        drawTextCentered(TextFormat("SURVIVOR RANK: %s", rank), ARENA_W / 2, vy + 156, 22, (Color){110, 231, 135, 255});
        drawTextCentered("Click or Press R / Enter to Play Again", ARENA_W / 2, vy + 210, 15, (Color){147, 197, 253, 255});
    } else if (gs->mode == MODE_GAME_OVER) {
        drawBanner("OVERRUN BY THE HORDE",
                   TextFormat("Reached %s  |  Score: %d", lv->name, gs->score),
                   "Click or Press R / Enter to Try Again",
                   (Color){255, 89, 94, 255});
    }
}

// -----------------------------------------------------------------------------
// Entry Point
// -----------------------------------------------------------------------------
int main(void) {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(ARENA_W, ARENA_H, "Claire & Alex: City Outbreak - raylib C99");
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);

    RenderTexture2D target = LoadRenderTexture(ARENA_W, ARENA_H);
    SetTextureFilter(target.texture, TEXTURE_FILTER_POINT);

    GameState *gs = (GameState *)calloc(1, sizeof(GameState));
    initAtlas(&gs->atlas);
    initLevels(gs->levels);
    initAudio(&gs->audio);
    loadLevel(gs, 0, true);
    gs->mode = MODE_TITLE;

    while (!WindowShouldClose()) {
        float dt = fminf(GetFrameTime(), 0.05f);

        int winW = GetScreenWidth();
        int winH = GetScreenHeight();
        float scale = fminf((float)winW / (float)ARENA_W, (float)winH / (float)ARENA_H);
        float dstW = (float)ARENA_W * scale;
        float dstH = (float)ARENA_H * scale;
        float dstX = ((float)winW - dstW) * 0.5f;
        float dstY = ((float)winH - dstH) * 0.5f;

        Vector2 rawMouse = GetMousePosition();
        Vector2 arenaMouse = {
            (rawMouse.x - dstX) / fmaxf(0.001f, scale),
            (rawMouse.y - dstY) / fmaxf(0.001f, scale)
        };

        updateGame(gs, dt, arenaMouse);

        BeginTextureMode(target);
        renderGame(gs);
        EndTextureMode();

        BeginDrawing();
        ClearBackground(BLACK);
        DrawTexturePro(
            target.texture,
            (Rectangle){ 0.0f, 0.0f, (float)target.texture.width, -(float)target.texture.height },
            (Rectangle){ dstX, dstY, dstW, dstH },
            (Vector2){ 0.0f, 0.0f },
            0.0f,
            WHITE
        );
        EndDrawing();
    }

    shutdownAudio(&gs->audio);
    unloadAtlas(&gs->atlas);
    free(gs);
    UnloadRenderTexture(target);
    CloseWindow();
    return 0;
}
