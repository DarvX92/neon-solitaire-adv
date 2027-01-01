#include <M5Cardputer.h>
#include <Preferences.h>
#include <vector>
#include <algorithm>
#include <cstring>
#include <cmath>
#include <cctype>

// ============================================================
// CONFIGURAZIONE HARDWARE & COSTANTI
// ============================================================
static constexpr int SCREEN_ROT = 0; // 0 = orizzontale 240x135
static constexpr int SCR_W      = 240;
static constexpr int SCR_H      = 135;

// Carta grande sul tavolo / pannello destro
static constexpr int   CARD_W     = 52;
static constexpr int   CARD_H     = 80;
// Mazzetto coperto compatto in Un, Due, Tre
static constexpr int   MINI_W     = 34;
static constexpr int   MINI_H     = 52;
static constexpr float MINI_SCALE = (float)MINI_W / (float)CARD_W;

static constexpr int DECK_SIZE  = 40;

// Coordinate Un, Due, Tre
static constexpr int DECK_CX    = 29;
static constexpr int DECK_CY    = 48;
static constexpr int TABLE_X    = 60;
static constexpr int TABLE_Y    = 16;
static constexpr int TABLE_W    = 176;
static constexpr int TABLE_H    = 106;
static constexpr int PILE_LCX   = TABLE_W / 2;
static constexpr int PILE_LCY   = TABLE_H / 2;

// Coordinate Scarta i Re (griglia 4x9 + carta attiva 52x80)
static constexpr int SR_ROWS    = 4;
static constexpr int SR_COLS    = 9;
static constexpr int SR_TILE_W  = 15;
static constexpr int SR_TILE_H  = 21;
static constexpr int SR_GAP_X   = 2;
static constexpr int SR_GAP_Y   = 3;
static constexpr int SR_STR_X   = SR_TILE_W + SR_GAP_X; // 17
static constexpr int SR_STR_Y   = SR_TILE_H + SR_GAP_Y; // 24
static constexpr int SR_GRID_X  = 16;
static constexpr int SR_GRID_Y  = 26;
static constexpr int SR_ACT_X   = 179;
static constexpr int SR_ACT_Y   = 17;
static constexpr int SR_ACT_CX  = SR_ACT_X + CARD_W / 2; // 205
static constexpr int SR_ACT_CY  = SR_ACT_Y + CARD_H / 2; // 57

static constexpr float FLY_DURATION_S     = 0.21f;
static constexpr float SR_FLIP_DURATION_S = 0.17f;
static constexpr float SR_PLACE_DUR_S     = 0.19f;
static constexpr float SR_KING_DUR_S      = 0.20f;
static constexpr float PI_F               = 3.14159265f;

// Power management & polling
static constexpr uint32_t CPU_FREQ_ACTIVE = 160;
static constexpr uint32_t CPU_FREQ_SLEEP  = 80;
static constexpr uint32_t TIMEOUT_MS      = 120000UL; // 2 min
static constexpr uint32_t DIM_WARN_MS     = 10000UL;
static constexpr uint32_t BAT_POLL_MS     = 15000UL;
static constexpr uint32_t OSD_DURATION_MS = 1100UL;
static constexpr uint32_t CONFIRM_MS      = 3000UL;

static constexpr uint8_t BRIGHTNESS_LEVELS[] = { 45, 80, 120, 170, 215, 255 };
static constexpr int     NUM_BRIGHTNESS      = sizeof(BRIGHTNESS_LEVELS) / sizeof(BRIGHTNESS_LEVELS[0]);

static constexpr uint8_t VOL_LEVELS[] = { 0, 42, 82, 128, 176, 224 };
static constexpr int     NUM_VOL      = sizeof(VOL_LEVELS) / sizeof(VOL_LEVELS[0]);

// Audio Foley & Synth procedurale (zero allocazioni)
static constexpr uint32_t SFX_RATE        = 16000;
static constexpr int      SFX_MAX_SAMPLES = 3600; // 225 ms max @ 16 kHz
static constexpr int      SFX_SLOTS       = 3;

// USB HID codes
static constexpr uint8_t HID_8           = 0x25;
static constexpr uint8_t HID_9           = 0x26;
static constexpr uint8_t HID_0           = 0x27;
static constexpr uint8_t HID_ENTER       = 0x28;
static constexpr uint8_t HID_ESC         = 0x29;
static constexpr uint8_t HID_BACKSPACE   = 0x2A;
static constexpr uint8_t HID_SPACE       = 0x2C;
static constexpr uint8_t HID_MINUS       = 0x2D;
static constexpr uint8_t HID_EQUAL       = 0x2E;
static constexpr uint8_t HID_SEMICOLON   = 0x33;
static constexpr uint8_t HID_GRAVE       = 0x35;
static constexpr uint8_t HID_COMMA       = 0x36;
static constexpr uint8_t HID_DOT         = 0x37;
static constexpr uint8_t HID_SLASH       = 0x38;
static constexpr uint8_t HID_RIGHT_ARROW = 0x4F;
static constexpr uint8_t HID_LEFT_ARROW  = 0x50;
static constexpr uint8_t HID_DOWN_ARROW  = 0x51;
static constexpr uint8_t HID_UP_ARROW    = 0x52;

// ============================================================
// PALETTE NEON
// ============================================================
static constexpr uint16_t c565(uint32_t hex) {
    return (uint16_t)(((hex & 0xF80000) >> 8) | ((hex & 0x00FC00) >> 5) | ((hex & 0x0000F8) >> 3));
}

static constexpr uint16_t blend565(uint16_t fg, uint16_t bg, uint8_t alpha) {
    return (uint16_t)(
        (((((fg >> 11) & 0x1F) * alpha + ((bg >> 11) & 0x1F) * (255 - alpha)) / 255) << 11) |
        (((((fg >> 5)  & 0x3F) * alpha + ((bg >> 5)  & 0x3F) * (255 - alpha)) / 255) << 5)  |
         ((((fg        & 0x1F) * alpha + (bg         & 0x1F) * (255 - alpha)) / 255))
    );
}

static constexpr uint16_t CHROMA_KEY      = 0x0001;
static constexpr uint16_t COL_SHADOW      = 0x0000;
static constexpr uint16_t COL_BG          = c565(0x060810);
static constexpr uint16_t COL_PANEL       = c565(0x0C1020);
static constexpr uint16_t COL_TABLE_BG    = c565(0x070A14);
static constexpr uint16_t COL_TABLE_DOT   = c565(0x131D30);
static constexpr uint16_t COL_GRID        = c565(0x111C32);
static constexpr uint16_t COL_CARD_BG     = c565(0x0B0E1A);
static constexpr uint16_t COL_BACK_BG     = c565(0x0C0B1F);
static constexpr uint16_t COL_TRAP_BG     = c565(0x1E0810);
static constexpr uint16_t COL_TEXT        = c565(0xEAF4FF);
static constexpr uint16_t COL_TEXT_DIM    = c565(0x6D7D98);
static constexpr uint16_t COL_LOCKED      = c565(0x3B465E);
static constexpr uint16_t COL_LOCKED_GLOW = c565(0x1D2434);

static constexpr uint16_t COL_DENARI      = c565(0xFFD13B);
static constexpr uint16_t COL_DENARI_GLOW = c565(0x6E520A);
static constexpr uint16_t COL_COPPE       = c565(0xFF2E78);
static constexpr uint16_t COL_COPPE_GLOW  = c565(0x6B0F30);
static constexpr uint16_t COL_BASTONI     = c565(0x39FF88);
static constexpr uint16_t COL_BASTONI_GLW = c565(0x0E5E2F);
static constexpr uint16_t COL_SPADE       = c565(0x1CE8FF);
static constexpr uint16_t COL_SPADE_GLOW  = c565(0x095266);
static constexpr uint16_t COL_VIOLET      = c565(0xB84CFF);
static constexpr uint16_t COL_VIOLET_GLOW = c565(0x4A186E);
static constexpr uint16_t COL_DANGER      = c565(0xFF2048);
static constexpr uint16_t COL_DANGER_GLOW = c565(0x6B081B);

struct SuitStyle {
    uint16_t col;
    uint16_t glow;
};

static const SuitStyle SUITS[4] = {
    { COL_DENARI,  COL_DENARI_GLOW }, // 0: Denari (Oro)
    { COL_COPPE,   COL_COPPE_GLOW  }, // 1: Coppe (Magenta-Rosso)
    { COL_BASTONI, COL_BASTONI_GLW }, // 2: Bastoni (Verde elettrico)
    { COL_SPADE,   COL_SPADE_GLOW  }  // 3: Spade (Ciano)
};

// ============================================================
// STRUTTURE DATI & STATO GLOBALE
// ============================================================
enum ScreenMode {
    SCR_MENU = 0,
    SCR_UNDUE,
    SCR_SCARTA,
    SCR_OPTIONS
};

enum GameState {
    GS_PLAYING = 0,
    GS_WON,
    GS_LOST
};

enum SrPhase {
    SR_IDLE_RESERVE = 0,
    SR_CARD_IN_HAND,
    SR_ANIM_FLIP_IN,
    SR_ANIM_PLACE,
    SR_ANIM_KING_DROP,
    SR_WON,
    SR_LOST
};

enum SfxId {
    SFX_MENU_TICK = 0,
    SFX_CURSOR_TICK,
    SFX_LOCKED,
    SFX_CARD_SWISH,
    SFX_CARD_LAND,
    SFX_SHUFFLE_TICK,
    SFX_KING_WARN,
    SFX_KING_DROP,
    SFX_SYNTH_NOTE,
    SFX_BUST_GLITCH,
    SFX_VOL_TICK,
    SFX_BACK
};

struct Card {
    uint8_t suit = 0; // 0..3
    uint8_t rank = 1; // 1..10 (8=D, 9=C, 10=R)
};

struct MenuEntry {
    const char* title;
    const char* subtitle;
    uint16_t    col;
    uint16_t    glow;
    bool        playable;
};

static const MenuEntry MENU_ITEMS[] = {
    { "UN, DUE, TRE", "MAZZO SICILIANO", COL_DENARI,  COL_DENARI_GLOW, true  },
    { "SCARTA I RE",  "GRIGLIA 4X9",     COL_COPPE,   COL_COPPE_GLOW,  true  },
    { "DIECI",        "PRESTO",          COL_BASTONI, COL_BASTONI_GLW, false },
    { "ALTA / BASSA", "PRESTO",          COL_SPADE,   COL_SPADE_GLOW,  false },
    { "L'OROLOGIO",   "PRESTO",          COL_VIOLET,  COL_VIOLET_GLOW, false }
};
static constexpr int NUM_MENU = sizeof(MENU_ITEMS) / sizeof(MENU_ITEMS[0]);

struct Settings {
    uint8_t volIdx    = 3;
    uint8_t lastVol   = 3;
    uint8_t brightIdx = 4;
};

struct Stats {
    uint32_t wins       = 0;
    uint32_t losses     = 0;
    uint32_t streak     = 0;
    uint32_t bestStreak = 0;
};

struct Sparkle {
    float    x, y, vx, vy;
    uint16_t col;
    uint8_t  life;
};

// Sprite & buffer grafici
static M5Canvas frameBuf;
static M5Canvas tableBuf;
static M5Canvas cardFront;
static M5Canvas cardBack;
static M5Canvas deckBack;
static bool     spritesOk = false;

static Preferences prefs;

// Audio ping-pong + sequenziatori non bloccanti
static int16_t  sfxBuf[SFX_SLOTS][SFX_MAX_SAMPLES];
static int      sfxSlot = 0;
static uint32_t sfxRng  = 0x9E3779B9u;

static int      shuffleTicksLeft = 0;
static uint32_t nextShuffleMs    = 0;
static int      fanfareStep      = 0;
static uint32_t nextFanfareMs    = 0;

// Dati persistenti
static Settings settings;
static Stats    statsUDT;
static Stats    statsSR;

// Navigazione & menu
static ScreenMode screen          = SCR_MENU;
static ScreenMode optReturnScreen = SCR_MENU;
static int        menuIdx         = 0;
static float      menuAnimOff     = 0.0f;
static uint32_t   menuLockedMs    = 0;
static uint32_t   lastPulseMs     = 0;

static int        optIdx          = 0;
static bool       resetConfirm    = false;
static uint32_t   resetConfirmAt  = 0;

// Stato Un, Due, Tre
static Card      deck[DECK_SIZE];
static int       deckPos       = 0;
static GameState gameState     = GS_PLAYING;

static bool      flying        = false;
static Card      flyCard       = { 0, 1 };
static float     flyProgress   = 0.0f;
static int       flyEndLX      = PILE_LCX;
static int       flyEndLY      = PILE_LCY;
static float     flyEndAngle   = 0.0f;
static int       lastLandDX    = 0;
static int       lastLandDY    = 0;
static float     lostGlitchT   = 0.0f;

// Stato Scarta i Re
static Card     srGrid[SR_ROWS][SR_COLS];
static bool     srRev[SR_ROWS][SR_COLS];
static Card     srReserve[4];
static int      srResIdx       = 0;
static int      srKingsFound   = 0;
static uint8_t  srKingSuit[4]  = { 0, 0, 0, 0 };
static int      srRevealed     = 0;
static SrPhase  srPhase        = SR_IDLE_RESERVE;
static Card     srActiveCard   = { 0, 1 };
static Card     srNextCard     = { 0, 1 };
static bool     srHasActive    = false;
static int      srCurRow       = 0;
static int      srCurCol       = 0;
static int      srPlaceRow     = 0;
static int      srPlaceCol     = 0;
static float    srAnimT        = 0.0f;
static float    srWrongFlashT  = 0.0f;
static float    srLostGlitchT  = 0.0f;
static bool     srInitFlipMute = false;

static Sparkle  sparkles[18];

// HUD OSD & stato sistema
static char     osdLabel[18]   = "";
static int      osdVal         = 0;
static int      osdMax         = 0;
static uint32_t osdUntilMs     = 0;

static bool     uiDirty        = true;
static uint32_t lastFrameMs    = 0;
static uint32_t lastActivityMs = 0;
static bool     screenDimmed   = false;
static bool     screenAsleep   = false;
static bool     waitWakeRel    = false;
static int      batLevel       = 100;
static uint32_t lastBatMs      = 0;

// Tracking input edge
static std::vector<char>    prevChars;
static std::vector<uint8_t> prevHids;
static bool prevEnter = false;
static bool prevSpace = false;
static bool prevDel   = false;
static bool prevEsc   = false;
static bool prevOpt   = false;
static bool prevCtrl  = false;

static void renderCurrent();

// ============================================================
// MOTORE AUDIO (Foley carta + Synth arcade)
// ============================================================
struct Biquad {
    float b0 = 0, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float x1 = 0, x2 = 0, y1 = 0, y2 = 0;

    void setBandPass(float fc, float Q, float fs) {
        if (fc < 60.0f) fc = 60.0f;
        if (fc > fs * 0.46f) fc = fs * 0.46f;
        if (Q < 0.4f) Q = 0.4f;
        float w0 = 2.0f * PI_F * fc / fs;
        float sn = sinf(w0), cs = cosf(w0);
        float alpha = sn / (2.0f * Q);
        float a0 = 1.0f + alpha;
        b0 =  alpha / a0;
        b1 =  0.0f;
        b2 = -alpha / a0;
        a1 = (-2.0f * cs) / a0;
        a2 = (1.0f - alpha) / a0;
    }

    void setLowPass(float fc, float Q, float fs) {
        if (fc < 60.0f) fc = 60.0f;
        if (fc > fs * 0.46f) fc = fs * 0.46f;
        if (Q < 0.4f) Q = 0.4f;
        float w0 = 2.0f * PI_F * fc / fs;
        float sn = sinf(w0), cs = cosf(w0);
        float alpha = sn / (2.0f * Q);
        float a0 = 1.0f + alpha;
        float om = 1.0f - cs;
        b0 = (om * 0.5f) / a0;
        b1 = om / a0;
        b2 = (om * 0.5f) / a0;
        a1 = (-2.0f * cs) / a0;
        a2 = (1.0f - alpha) / a0;
    }

    float process(float x) {
        float y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1; x1 = x;
        y2 = y1; y1 = y;
        return y;
    }
};

static inline float sfxNoise() {
    uint32_t x = sfxRng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    sfxRng = x;
    return (float)(int32_t)(x >> 8) / 8388608.0f;
}

static inline float sfxRandUnit() {
    sfxNoise();
    return (float)(sfxRng & 0xFFFFu) / 65535.0f;
}

static void applyVolume() {
    M5Cardputer.Speaker.setVolume(VOL_LEVELS[settings.volIdx]);
}

static void sfxFinalizeAndPlay(int16_t* buf, int len, float gain) {
    if (len < 16) return;
    int fadeIn  = std::min(40, len / 6);
    int fadeOut = std::min(96, len / 3);
    for (int i = 0; i < len; i++) {
        float v = (buf[i] / 24000.0f) * gain;
        if (i < fadeIn) v *= (float)i / (float)fadeIn;
        if (i >= len - fadeOut) v *= (float)(len - 1 - i) / (float)fadeOut;
        v = v / (1.0f + 0.35f * fabsf(v));
        int32_t s = (int32_t)(v * 23500.0f);
        if (s > 32700) s = 32700;
        if (s < -32700) s = -32700;
        buf[i] = (int16_t)s;
    }
    M5Cardputer.Speaker.playRaw(buf, (size_t)len, SFX_RATE, false, 1, 0, true);
}

static void playSfx(SfxId id, float param = 1.0f) {
    if (settings.volIdx == 0) return;
    sfxRng ^= (micros() ^ ((uint32_t)id * 2654435761u));
    if (sfxRng == 0) sfxRng = 0x13579BDFu;

    int16_t* buf = sfxBuf[sfxSlot];
    sfxSlot = (sfxSlot + 1) % SFX_SLOTS;

    const float fs = (float)SFX_RATE;
    int len = 0;
    float gain = 0.8f;

    switch (id) {
        case SFX_MENU_TICK: {
            len = (int)(0.032f * fs);
            float f = (620.0f + 160.0f * (param - 1.0f)) * (0.98f + 0.04f * sfxRandUnit());
            float ph = 0.0f;
            for (int i = 0; i < len; i++) {
                float t = (float)i / fs;
                ph += 2.0f * PI_F * (f + 180.0f * expf(-t * 110.0f)) / fs;
                float env = expf(-t * 95.0f);
                float sig = (sinf(ph) * 0.72f + sinf(ph * 2.0f) * 0.20f) * env;
                buf[i] = (int16_t)(sig * 24000.0f);
            }
            gain = 0.55f;
            break;
        }

        case SFX_CURSOR_TICK: {
            len = (int)(0.016f * fs);
            float f = 820.0f * param * (0.98f + 0.04f * sfxRandUnit());
            float ph = 0.0f;
            for (int i = 0; i < len; i++) {
                float t = (float)i / fs;
                ph += 2.0f * PI_F * f / fs;
                float env = expf(-t * 190.0f);
                buf[i] = (int16_t)(sinf(ph) * env * 24000.0f);
            }
            gain = 0.26f;
            break;
        }

        case SFX_BACK: {
            len = (int)(0.055f * fs);
            float ph = 0.0f;
            for (int i = 0; i < len; i++) {
                float t = (float)i / (float)len;
                float f = 540.0f - 220.0f * t;
                ph += 2.0f * PI_F * f / fs;
                float env = expf(-t * 3.8f);
                buf[i] = (int16_t)(sinf(ph) * env * 24000.0f);
            }
            gain = 0.52f;
            break;
        }

        case SFX_LOCKED: {
            len = (int)(0.110f * fs);
            float ph = 0.0f;
            for (int i = 0; i < len; i++) {
                float t = (float)i / (float)len;
                float f = (t < 0.45f) ? 200.0f : 145.0f;
                ph += 2.0f * PI_F * f / fs;
                float sq = (sinf(ph) >= 0.0f) ? 0.55f : -0.55f;
                float env = (t < 0.40f || t > 0.50f) ? expf(-((t < 0.45f) ? t : (t - 0.50f)) * 5.0f) : 0.0f;
                buf[i] = (int16_t)(sq * env * 24000.0f);
            }
            gain = 0.48f;
            break;
        }

        case SFX_CARD_SWISH: {
            float jitter = 0.92f + 0.16f * sfxRandUnit();
            len = (int)(0.072f * fs);
            Biquad bp;
            for (int i = 0; i < len; i++) {
                float t = (float)i / (float)len;
                if ((i & 7) == 0) {
                    float fc = (t < 0.45f)
                        ? (1500.0f + 2200.0f * (t / 0.45f))
                        : (3700.0f - 1700.0f * ((t - 0.45f) / 0.55f));
                    bp.setBandPass(fc * jitter, 1.6f, fs);
                }
                float env = (t < 0.18f) ? (t / 0.18f) : powf(1.0f - (t - 0.18f) / 0.82f, 1.5f);
                buf[i] = (int16_t)(bp.process(sfxNoise()) * env * 1.6f * 24000.0f);
            }
            gain = 0.48f;
            break;
        }

        case SFX_CARD_LAND: {
            float jitter = 0.90f + 0.20f * sfxRandUnit();
            len = (int)(0.040f * fs);
            Biquad lp, bp;
            lp.setLowPass(520.0f, 1.0f, fs);
            bp.setBandPass(2200.0f * jitter, 2.5f, fs);
            float ph = 0.0f;
            for (int i = 0; i < len; i++) {
                float tt = (float)i / fs;
                float n = sfxNoise();
                ph += 2.0f * PI_F * ((180.0f - 85.0f * std::min(1.0f, tt / 0.03f)) * jitter) / fs;
                float sig = sinf(ph) * expf(-tt * 115.0f) * 0.55f
                          + lp.process(n) * expf(-tt * 95.0f) * 0.70f
                          + bp.process(n) * expf(-tt * 240.0f) * 0.65f;
                buf[i] = (int16_t)(sig * 24000.0f);
            }
            gain = 0.65f;
            break;
        }

        case SFX_SHUFFLE_TICK: {
            float jitter = (0.85f + 0.30f * sfxRandUnit()) * param;
            len = (int)(0.024f * fs);
            Biquad bp;
            bp.setBandPass(2300.0f * jitter, 2.2f, fs);
            for (int i = 0; i < len; i++) {
                float tt = (float)i / fs;
                float env = expf(-tt * 210.0f);
                buf[i] = (int16_t)(bp.process(sfxNoise()) * env * 1.9f * 24000.0f);
            }
            gain = 0.55f;
            break;
        }

        case SFX_KING_WARN: {
            len = (int)(0.130f * fs);
            float ph = 0.0f;
            for (int i = 0; i < len; i++) {
                float t = (float)i / (float)len;
                float f = (t < 0.48f) ? 392.0f : 311.13f; // Sol4 -> Mib4
                ph += 2.0f * PI_F * f / fs;
                float env = (t < 0.06f) ? (t / 0.06f) : expf(-(t - 0.06f) * 2.8f);
                float sig = (sinf(ph) * 0.65f + sinf(ph * 2.0f) * 0.22f) * env;
                buf[i] = (int16_t)(sig * 24000.0f);
            }
            gain = 0.60f;
            break;
        }

        case SFX_KING_DROP: {
            len = (int)(0.165f * fs);
            Biquad lp;
            lp.setLowPass(800.0f, 1.3f, fs);
            float ph = 0.0f;
            for (int i = 0; i < len; i++) {
                float t = (float)i / (float)len;
                float tt = (float)i / fs;
                float f = 320.0f - 210.0f * powf(t, 0.7f);
                ph += 2.0f * PI_F * f / fs;
                float tone = sinf(ph) * 0.72f + sinf(ph * 1.5f) * 0.18f;
                float snap = lp.process(sfxNoise()) * expf(-tt * 70.0f) * 0.55f;
                float env = expf(-t * 2.8f);
                buf[i] = (int16_t)((tone * env + snap) * 24000.0f);
            }
            gain = 0.68f;
            break;
        }

        case SFX_SYNTH_NOTE: {
            bool isLast = (fanfareStep >= 4);
            len = (int)((isLast ? 0.215f : 0.130f) * fs);
            if (len > SFX_MAX_SAMPLES) len = SFX_MAX_SAMPLES;
            float ph = 0.0f;
            for (int i = 0; i < len; i++) {
                float t = (float)i / (float)len;
                ph += 2.0f * PI_F * param / fs;
                float env = (t < 0.05f) ? (t / 0.05f) : expf(-(t - 0.05f) * (isLast ? 2.6f : 3.4f));
                float sig = (sinf(ph) * 0.72f + sinf(ph * 2.0f) * 0.18f + sinf(ph * 3.0f) * 0.10f) * env;
                buf[i] = (int16_t)(sig * 24000.0f);
            }
            gain = 0.75f;
            break;
        }

        case SFX_BUST_GLITCH: {
            len = (int)(0.215f * fs);
            Biquad lp;
            lp.setLowPass(680.0f, 1.2f, fs);
            float ph = 0.0f;
            for (int i = 0; i < len; i++) {
                float t = (float)i / (float)len;
                float stepFreq = (t < 0.25f) ? 310.0f : (t < 0.55f ? 210.0f : 118.0f);
                float wobble = (sinf(t * 95.0f) > 0.0f) ? 1.0f : 0.92f;
                ph += 2.0f * PI_F * (stepFreq * wobble) / fs;
                float saw = fmodf(ph / (2.0f * PI_F), 1.0f) * 2.0f - 1.0f;
                float env = powf(1.0f - t, 1.05f);
                float sig = (lp.process(saw) * 0.85f + sfxNoise() * 0.16f) * env;
                buf[i] = (int16_t)(sig * 24000.0f);
            }
            gain = 0.72f;
            break;
        }

        case SFX_VOL_TICK: {
            len = (int)(0.022f * fs);
            float f = 780.0f * param;
            float ph = 0.0f;
            for (int i = 0; i < len; i++) {
                float tt = (float)i / fs;
                ph += 2.0f * PI_F * f / fs;
                buf[i] = (int16_t)(sinf(ph) * expf(-tt * 150.0f) * 24000.0f);
            }
            gain = 0.65f;
            break;
        }
    }

    sfxFinalizeAndPlay(buf, len, gain);
}

static void triggerShuffleAudio() {
    shuffleTicksLeft = 6;
    nextShuffleMs = millis();
}

static void triggerWinFanfare() {
    fanfareStep = 0;
    nextFanfareMs = millis();
}

static void updateAudioSequences(uint32_t now) {
    if (shuffleTicksLeft > 0 && (int32_t)(now - nextShuffleMs) >= 0) {
        float pitch = 0.86f + 0.06f * (float)(6 - shuffleTicksLeft);
        playSfx(SFX_SHUFFLE_TICK, pitch);
        shuffleTicksLeft--;
        nextShuffleMs = now + 34 + (esp_random() % 14);
    }

    static const float WIN_NOTES[4] = { 523.25f, 659.25f, 783.99f, 1046.50f }; // Do5 Mi5 Sol5 Do6
    if (fanfareStep < 4 && (int32_t)(now - nextFanfareMs) >= 0) {
        float hz = WIN_NOTES[fanfareStep];
        fanfareStep++;
        playSfx(SFX_SYNTH_NOTE, hz);
        nextFanfareMs = now + 108;
    }
}

// ============================================================
// STORAGE NVS (Preferences namespace "neonsol")
// ============================================================
static void loadAll() {
    settings.volIdx    = std::min((int)prefs.getUChar("vol", 3), NUM_VOL - 1);
    settings.lastVol   = std::max(1, std::min((int)prefs.getUChar("lvol", 3), NUM_VOL - 1));
    settings.brightIdx = std::min((int)prefs.getUChar("bri", 4), NUM_BRIGHTNESS - 1);

    statsUDT.wins       = prefs.getUInt("wins", 0);
    statsUDT.losses     = prefs.getUInt("loss", 0);
    statsUDT.streak     = prefs.getUInt("strk", 0);
    statsUDT.bestStreak = prefs.getUInt("best", 0);

    statsSR.wins        = prefs.getUInt("sr_w", 0);
    statsSR.losses      = prefs.getUInt("sr_l", 0);
    statsSR.streak      = prefs.getUInt("sr_s", 0);
    statsSR.bestStreak  = prefs.getUInt("sr_b", 0);
}

static void saveSettings() {
    prefs.putUChar("vol",  settings.volIdx);
    prefs.putUChar("lvol", settings.lastVol);
    prefs.putUChar("bri",  settings.brightIdx);
}

static void saveStatsUDT() {
    prefs.putUInt("wins", statsUDT.wins);
    prefs.putUInt("loss", statsUDT.losses);
    prefs.putUInt("strk", statsUDT.streak);
    prefs.putUInt("best", statsUDT.bestStreak);
}

static void saveStatsSR() {
    prefs.putUInt("sr_w", statsSR.wins);
    prefs.putUInt("sr_l", statsSR.losses);
    prefs.putUInt("sr_s", statsSR.streak);
    prefs.putUInt("sr_b", statsSR.bestStreak);
}

static void formatWinPct(const Stats& s, char* out, size_t n) {
    uint32_t tot = s.wins + s.losses;
    if (tot == 0) snprintf(out, n, "--");
    else          snprintf(out, n, "%u%%", (unsigned)((s.wins * 100U + tot / 2U) / tot));
}

// ============================================================
// POWER MANAGEMENT & OSD
// ============================================================
static void showOsd(const char* label, int val, int maxVal) {
    snprintf(osdLabel, sizeof(osdLabel), "%s", label);
    osdVal = val;
    osdMax = maxVal;
    osdUntilMs = millis() + OSD_DURATION_MS;
    uiDirty = true;
}

static void enterSleep() {
    if (screenAsleep) return;
    M5Cardputer.Speaker.stop();
    M5Cardputer.Display.setBrightness(0);
    M5Cardputer.Display.sleep();
    setCpuFrequencyMhz(CPU_FREQ_SLEEP);
    screenAsleep = true;
    screenDimmed = false;
}

static void wakeScreen() {
    if (!screenAsleep) return;
    setCpuFrequencyMhz(CPU_FREQ_ACTIVE);
    M5Cardputer.Display.wakeup();
    screenAsleep = false;
    screenDimmed = false;
    renderCurrent();
    M5Cardputer.Display.setBrightness(BRIGHTNESS_LEVELS[settings.brightIdx]);
}

static void updatePower(uint32_t now) {
    if (screenAsleep) return;
    uint32_t idle = now - lastActivityMs;
    if (idle >= TIMEOUT_MS) {
        enterSleep();
        return;
    }
    if (idle >= (TIMEOUT_MS - DIM_WARN_MS)) {
        if (!screenDimmed) {
            screenDimmed = true;
            uint8_t dimBr = std::max((uint8_t)12, (uint8_t)(BRIGHTNESS_LEVELS[settings.brightIdx] / 4));
            M5Cardputer.Display.setBrightness(dimBr);
        }
    } else if (screenDimmed) {
        screenDimmed = false;
        M5Cardputer.Display.setBrightness(BRIGHTNESS_LEVELS[settings.brightIdx]);
    }
}

// ============================================================
// PRIMITIVE GRAFICHE NEON & SEMI SICILIANI
// ============================================================
static void rankShortLabel(uint8_t rank, char* out, size_t n) {
    if (rank <= 7)       snprintf(out, n, "%d", rank);
    else if (rank == 8)  snprintf(out, n, "D");
    else if (rank == 9)  snprintf(out, n, "C");
    else                 snprintf(out, n, "R");
}

static void drawMiniArrow(M5Canvas& dst, int cx, int cy, int dir, int s, uint16_t col) {
    if (dir == 0) dst.fillTriangle(cx - s, cy, cx + s - 1, cy - s, cx + s - 1, cy + s, col);
    if (dir == 1) dst.fillTriangle(cx + s, cy, cx - s + 1, cy - s, cx - s + 1, cy + s, col);
    if (dir == 2) dst.fillTriangle(cx, cy - s, cx - s, cy + s - 1, cx + s, cy + s - 1, col);
    if (dir == 3) dst.fillTriangle(cx, cy + s, cx - s, cy - s + 1, cx + s, cy - s + 1, col);
}

static void drawSlidersIcon(M5Canvas& dst, int cx, int cy, uint16_t col, uint16_t glow) {
    int hw = 6;
    for (int row = -1; row <= 1; row++) {
        int ly = cy + row * 3;
        dst.drawFastHLine(cx - hw, ly, hw * 2 + 1, glow);
        int knobX = cx + (row == -1 ? 3 : (row == 0 ? -3 : 1));
        dst.fillRect(knobX - 1, ly - 1, 3, 3, col);
    }
}

static void drawMuteIcon(M5Canvas& dst, int x, int y, uint16_t col) {
    dst.fillRect(x, y + 2, 2, 3, col);
    dst.drawPixel(x + 2, y + 1, col);
    dst.drawPixel(x + 2, y + 5, col);
    dst.drawFastVLine(x + 3, y, 7, col);
    dst.drawLine(x + 5, y + 2, x + 7, y + 4, col);
    dst.drawLine(x + 7, y + 2, x + 5, y + 4, col);
}

static void drawBattery(M5Canvas& dst, int rightX, int y, int level, uint16_t col) {
    char buf[8];
    snprintf(buf, sizeof(buf), "%d%%", level);
    dst.setFont(&fonts::Font0);
    dst.setTextDatum(TR_DATUM);
    int bx = rightX - 15;
    dst.drawRect(bx, y + 1, 12, 6, col);
    dst.fillRect(bx + 12, y + 3, 2, 2, col);
    int fillW = (8 * std::max(0, std::min(100, level))) / 100;
    if (fillW > 0) dst.fillRect(bx + 2, y + 3, fillW, 2, col);
    dst.setTextColor(col);
    dst.drawString(buf, bx - 3, y);
    dst.setTextDatum(TL_DATUM);
}

static void drawSuitSymbol(M5Canvas& dst, int cx, int cy, uint8_t suit, int r, bool withGlow = true,
                           uint16_t customCol = 0, uint16_t customGlow = 0) {
    uint16_t col  = (customCol  != 0) ? customCol  : SUITS[suit].col;
    uint16_t glow = (customGlow != 0) ? customGlow : SUITS[suit].glow;

    if (r <= 2) {
        switch (suit) {
            case 0: // DENARI mini
                dst.drawCircle(cx, cy, 2, col);
                dst.drawPixel(cx, cy, col);
                break;
            case 1: // COPPE mini
                dst.drawFastHLine(cx - 2, cy - 2, 5, col);
                dst.drawLine(cx - 2, cy - 2, cx, cy, col);
                dst.drawLine(cx + 2, cy - 2, cx, cy, col);
                dst.drawFastVLine(cx, cy, 2, col);
                dst.drawFastHLine(cx - 1, cy + 2, 3, col);
                break;
            case 2: // BASTONI mini
                dst.drawFastVLine(cx, cy - 2, 5, col);
                dst.drawPixel(cx - 1, cy - 2, col);
                dst.drawPixel(cx + 1, cy - 2, col);
                dst.drawPixel(cx - 2, cy - 1, col);
                dst.drawPixel(cx + 2, cy + 1, col);
                break;
            case 3: // SPADE mini
                dst.drawFastVLine(cx, cy - 2, 5, col);
                dst.drawFastHLine(cx - 2, cy + 1, 5, col);
                dst.drawPixel(cx + 1, cy - 1, col);
                break;
        }
        return;
    }

    switch (suit) {
        case 0: { // DENARI: moneta solare neon
            if (withGlow && r >= 4) {
                dst.fillCircle(cx, cy, r, glow);
            }
            dst.drawCircle(cx, cy, r, col);
            if (r >= 6) {
                int ir = std::max(2, (r * 55) / 100);
                dst.drawCircle(cx, cy, ir, col);
                dst.fillCircle(cx, cy, 1, col);
                for (int k = 0; k < 8; k++) {
                    float a = k * (PI_F * 0.25f);
                    int x0 = cx + (int)roundf(cosf(a) * (ir + 1));
                    int y0 = cy + (int)roundf(sinf(a) * (ir + 1));
                    int x1 = cx + (int)roundf(cosf(a) * (r - 1));
                    int y1 = cy + (int)roundf(sinf(a) * (r - 1));
                    dst.drawLine(x0, y0, x1, y1, col);
                }
            } else {
                dst.drawPixel(cx, cy, col);
            }
            break;
        }

        case 1: { // COPPE: calice neon
            if (r <= 4) {
                if (withGlow) dst.fillTriangle(cx - r, cy - r + 1, cx + r, cy - r + 1, cx, cy + 1, glow);
                dst.drawFastHLine(cx - r, cy - r + 1, r * 2 + 1, col);
                dst.drawLine(cx - r, cy - r + 1, cx, cy + 1, col);
                dst.drawLine(cx + r, cy - r + 1, cx, cy + 1, col);
                dst.drawFastVLine(cx, cy + 1, std::max(1, r - 1), col);
                dst.drawFastHLine(cx - r + 1, cy + r, std::max(3, r * 2 - 1), col);
            } else {
                int rimW  = r - 1;
                int topY  = cy - r + 1;
                int midY  = cy + 1;
                int baseY = cy + r - 1;
                if (withGlow) {
                    dst.fillTriangle(cx - rimW, topY + 1, cx + rimW, topY + 1, cx, midY + 1, glow);
                    dst.fillRect(cx - rimW + 1, topY + 1, (rimW - 1) * 2 + 1, std::max(2, (midY - topY) / 2), glow);
                }
                dst.drawFastHLine(cx - rimW, topY, rimW * 2 + 1, col);
                dst.drawFastHLine(cx - rimW, topY + 1, rimW * 2 + 1, col);
                dst.drawLine(cx - rimW, topY + 1, cx - rimW + 2, midY - 2, col);
                dst.drawLine(cx + rimW, topY + 1, cx + rimW - 2, midY - 2, col);
                dst.drawLine(cx - rimW + 2, midY - 2, cx, midY + 1, col);
                dst.drawLine(cx + rimW - 2, midY - 2, cx, midY + 1, col);
                dst.drawFastVLine(cx, midY + 1, baseY - midY - 1, col);
                dst.drawFastHLine(cx - 2, midY + 3, 5, col);
                dst.drawFastHLine(cx - rimW + 2, baseY, (rimW - 2) * 2 + 1, col);
            }
            break;
        }

        case 2: { // BASTONI: clava/ramo siciliano con nodi
            if (r <= 4) {
                if (withGlow) dst.fillRect(cx - 1, cy - r + 1, 3, r * 2 - 1, glow);
                dst.drawFastVLine(cx, cy - r + 1, r * 2 - 1, col);
                dst.drawPixel(cx - 1, cy - r + 1, col);
                dst.drawPixel(cx + 1, cy - r + 1, col);
                dst.drawPixel(cx - 2, cy - 1, col);
                dst.drawPixel(cx + 2, cy + 1, col);
            } else {
                int topY = cy - r + 1;
                int botY = cy + r - 1;
                int hwTop = std::max(2, r / 3);
                if (withGlow) {
                    dst.fillTriangle(cx - hwTop, topY + 2, cx + hwTop, topY + 2, cx - 1, botY, glow);
                    dst.fillTriangle(cx + hwTop, topY + 2, cx + 1, botY, cx - 1, botY, glow);
                    dst.fillCircle(cx, topY + 2, hwTop, glow);
                }
                dst.drawCircle(cx, topY + 2, hwTop, col);
                dst.drawLine(cx - hwTop, topY + 2, cx - 2, botY - 1, col);
                dst.drawLine(cx + hwTop, topY + 2, cx + 2, botY - 1, col);
                dst.drawFastHLine(cx - 2, botY, 5, col);
                dst.drawFastVLine(cx, topY + 4, (botY - topY) - 6, col);
                dst.drawLine(cx - hwTop, cy - 2, cx - hwTop - 3, cy - 5, col);
                dst.drawLine(cx + 2, cy + 3, cx + 5, cy, col);
            }
            break;
        }

        case 3: { // SPADE: lama curva siciliana con elsa
            if (r <= 4) {
                int guardY = cy + r - 3;
                if (withGlow) dst.drawLine(cx - 1, guardY, cx + 1, cy - r + 1, glow);
                dst.drawLine(cx, guardY, cx + 1, cy - r + 1, col);
                dst.drawFastHLine(cx - r + 1, guardY, r * 2 - 1, col);
                dst.drawFastVLine(cx, guardY + 1, 2, col);
            } else {
                int topY   = cy - r + 1;
                int guardY = cy + r - 4;
                int botY   = cy + r - 1;
                if (withGlow) {
                    dst.drawLine(cx - 2, guardY, cx + 2, cy, glow);
                    dst.drawLine(cx + 2, cy, cx + 1, topY, glow);
                    dst.drawLine(cx, guardY, cx + 3, cy, glow);
                    dst.drawLine(cx + 3, cy, cx + 1, topY, glow);
                }
                dst.drawLine(cx - 1, guardY, cx + 1, cy - 1, col);
                dst.drawLine(cx + 1, cy - 1, cx + 1, topY, col);
                dst.drawLine(cx + 1, guardY, cx + 3, cy - 1, col);
                dst.drawLine(cx + 3, cy - 1, cx + 1, topY, col);
                int gw = std::max(4, (r * 65) / 100);
                dst.drawFastHLine(cx - gw, guardY, gw * 2 + 1, col);
                dst.drawFastHLine(cx - gw + 1, guardY + 1, (gw - 1) * 2 + 1, glow);
                dst.drawFastVLine(cx - 1, guardY + 1, botY - guardY - 1, col);
                dst.drawFastVLine(cx, guardY + 1, botY - guardY - 1, col);
                dst.fillCircle(cx - 1, botY, 1, col);
            }
            break;
        }
    }
}

static void drawFigureEmblem(M5Canvas& dst, uint8_t suit, uint8_t rank) {
    uint16_t col  = SUITS[suit].col;
    uint16_t glow = SUITS[suit].glow;
    int cx = CARD_W / 2; // 26

    if (rank == 8) { // DONNA
        dst.fillTriangle(cx - 9, 26, cx - 6, 19, cx - 2, 26, glow);
        dst.fillTriangle(cx - 4, 26, cx,     17, cx + 4, 26, glow);
        dst.fillTriangle(cx + 2, 26, cx + 6, 19, cx + 9, 26, glow);
        dst.drawLine(cx - 8, 26, cx - 6, 19, col);
        dst.drawLine(cx - 6, 19, cx - 3, 24, col);
        dst.drawLine(cx - 3, 24, cx,     17, col);
        dst.drawLine(cx,     17, cx + 3, 24, col);
        dst.drawLine(cx + 3, 24, cx + 6, 19, col);
        dst.drawLine(cx + 6, 19, cx + 8, 26, col);
        dst.drawFastHLine(cx - 8, 26, 17, col);

        dst.fillCircle(cx, 33, 5, glow);
        dst.drawCircle(cx, 33, 5, col);
        dst.fillTriangle(cx, 39, cx - 12, 52, cx + 12, 52, glow);
        dst.drawTriangle(cx, 39, cx - 12, 52, cx + 12, 52, col);
    } else if (rank == 9) { // CAVALLO
        dst.fillTriangle(cx - 7, 25, cx - 4, 17, cx + 1, 22, glow);
        dst.fillTriangle(cx - 8, 49, cx - 5, 22, cx + 5, 27, glow);
        dst.fillTriangle(cx - 8, 49, cx + 5, 27, cx + 4, 49, glow);
        dst.fillTriangle(cx + 2, 25, cx + 11, 32, cx + 4, 35, glow);
        dst.drawLine(cx - 8, 49, cx - 5, 22, col);
        dst.drawLine(cx - 5, 22, cx - 3, 17, col);
        dst.drawLine(cx - 3, 17, cx + 1, 22, col);
        dst.drawLine(cx + 1, 22, cx + 11, 31, col);
        dst.drawLine(cx + 11, 31, cx + 7, 35, col);
        dst.drawLine(cx + 7, 35, cx + 2, 33, col);
        dst.drawLine(cx + 2, 33, cx + 4, 49, col);
        dst.drawFastHLine(cx - 8, 49, 13, col);
        dst.fillCircle(cx + 2, 26, 1, col);
    } else { // RE (10)
        dst.fillRect(cx - 11, 26, 23, 4, glow);
        dst.fillTriangle(cx - 11, 26, cx - 9, 17, cx - 3, 26, glow);
        dst.fillTriangle(cx - 4,  26, cx,     16, cx + 4, 26, glow);
        dst.fillTriangle(cx + 3,  26, cx + 9, 17, cx + 11, 26, glow);
        dst.drawLine(cx - 11, 30, cx - 11, 17, col);
        dst.drawLine(cx - 11, 17, cx - 4,  25, col);
        dst.drawLine(cx - 4,  25, cx,      16, col);
        dst.drawLine(cx,      16, cx + 4,  25, col);
        dst.drawLine(cx + 4,  25, cx + 11, 17, col);
        dst.drawLine(cx + 11, 17, cx + 11, 30, col);
        dst.drawFastHLine(cx - 11, 30, 23, col);
        dst.drawFastHLine(cx - 11, 26, 23, glow);

        dst.fillTriangle(cx, 34, cx - 13, 50, cx + 13, 50, glow);
        dst.drawTriangle(cx, 34, cx - 13, 50, cx + 13, 50, col);
        dst.fillCircle(cx, 43, 1, col);
    }

    drawSuitSymbol(dst, cx, 61, suit, 5, true);
}

static void drawBackPattern(M5Canvas& dst, int w, int h, int margin, int step, int diaX, int diaY) {
    dst.fillScreen(CHROMA_KEY);
    dst.fillRoundRect(0, 0, w, h, 4, COL_BACK_BG);
    dst.drawRoundRect(0, 0, w, h, 4, COL_VIOLET_GLOW);
    dst.drawRoundRect(1, 1, w - 2, h - 2, 3, COL_VIOLET);
    dst.drawRect(margin - 1, margin - 1, w - 2 * (margin - 1), h - 2 * (margin - 1), COL_SPADE_GLOW);

    int xMin = margin;
    int xMax = w - 1 - margin;
    int yMin = margin;
    int yMax = h - 1 - margin;
    int spanX = xMax - xMin;

    for (int k = -spanX; k < h; k += step) {
        int x0 = xMin, y0 = yMin + k;
        int x1 = xMax, y1 = y0 + spanX;
        if (y1 >= yMin && y0 <= yMax) {
            if (y0 < yMin) { x0 += (yMin - y0); y0 = yMin; }
            if (y1 > yMax) { x1 -= (y1 - yMax); y1 = yMax; }
            dst.drawLine(x0, y0, x1, y1, COL_LOCKED_GLOW);
        }
    }

    int cx = w / 2, cy = h / 2;
    dst.fillTriangle(cx, cy - diaY, cx + diaX, cy, cx, cy + diaY, COL_VIOLET_GLOW);
    dst.fillTriangle(cx, cy - diaY, cx - diaX, cy, cx, cy + diaY, COL_VIOLET_GLOW);
    dst.drawLine(cx, cy - diaY, cx + diaX, cy, COL_SPADE);
    dst.drawLine(cx + diaX, cy, cx, cy + diaY, COL_SPADE);
    dst.drawLine(cx, cy + diaY, cx - diaX, cy, COL_SPADE);
    dst.drawLine(cx - diaX, cy, cx, cy - diaY, COL_SPADE);
    dst.fillCircle(cx, cy, 2, COL_DENARI);
}

static void drawCardFrontSprite(const Card& c) {
    uint16_t col  = SUITS[c.suit].col;
    uint16_t glow = SUITS[c.suit].glow;

    cardFront.fillScreen(CHROMA_KEY);
    cardFront.fillRoundRect(0, 0, CARD_W, CARD_H, 5, COL_CARD_BG);
    cardFront.drawRoundRect(0, 0, CARD_W, CARD_H, 5, glow);
    cardFront.drawRoundRect(1, 1, CARD_W - 2, CARD_H - 2, 4, col);

    const char* tl = "";
    const char* br = "";
    char numBuf[4];
    if (c.rank <= 7) {
        snprintf(numBuf, sizeof(numBuf), "%d", c.rank);
        tl = numBuf;
        br = numBuf;
    } else if (c.rank == 8)  { tl = "D"; br = "8"; }
      else if (c.rank == 9)  { tl = "C"; br = "9"; }
      else                   { tl = "R"; br = "10"; }

    cardFront.setFont(&fonts::Font0);
    cardFront.setTextColor(col);
    cardFront.setTextDatum(TL_DATUM);
    cardFront.drawString(tl, 5, 5);
    cardFront.setTextDatum(BR_DATUM);
    cardFront.drawString(br, CARD_W - 5, CARD_H - 5);
    cardFront.setTextDatum(TL_DATUM);

    drawSuitSymbol(cardFront, CARD_W - 9, 8, c.suit, 3, false);

    int cx = CARD_W / 2;
    if (c.rank == 1) {
        drawSuitSymbol(cardFront, cx, CARD_H / 2, c.suit, 14, true);
        cardFront.drawPixel(11, 21, glow);
        cardFront.drawPixel(CARD_W - 12, 21, glow);
        cardFront.drawPixel(11, CARD_H - 22, glow);
        cardFront.drawPixel(CARD_W - 12, CARD_H - 22, glow);
    } else if (c.rank == 2) {
        drawSuitSymbol(cardFront, cx, 25, c.suit, 7, true);
        drawSuitSymbol(cardFront, cx, 55, c.suit, 7, true);
    } else if (c.rank == 3) {
        drawSuitSymbol(cardFront, cx, 21, c.suit, 6, true);
        drawSuitSymbol(cardFront, cx, 40, c.suit, 6, true);
        drawSuitSymbol(cardFront, cx, 59, c.suit, 6, true);
    } else if (c.rank == 4) {
        drawSuitSymbol(cardFront, 16, 26, c.suit, 6, true);
        drawSuitSymbol(cardFront, 36, 26, c.suit, 6, true);
        drawSuitSymbol(cardFront, 16, 54, c.suit, 6, true);
        drawSuitSymbol(cardFront, 36, 54, c.suit, 6, true);
    } else if (c.rank == 5) {
        drawSuitSymbol(cardFront, 16, 23, c.suit, 5, true);
        drawSuitSymbol(cardFront, 36, 23, c.suit, 5, true);
        drawSuitSymbol(cardFront, cx, 40, c.suit, 5, true);
        drawSuitSymbol(cardFront, 16, 57, c.suit, 5, true);
        drawSuitSymbol(cardFront, 36, 57, c.suit, 5, true);
    } else if (c.rank == 6) {
        for (int row = 0; row < 3; row++) {
            int ry = 22 + row * 18;
            drawSuitSymbol(cardFront, 16, ry, c.suit, 5, true);
            drawSuitSymbol(cardFront, 36, ry, c.suit, 5, true);
        }
    } else if (c.rank == 7) {
        for (int row = 0; row < 3; row++) {
            int ry = 22 + row * 18;
            drawSuitSymbol(cardFront, 16, ry, c.suit, 4, true);
            drawSuitSymbol(cardFront, 36, ry, c.suit, 4, true);
        }
        drawSuitSymbol(cardFront, cx, 31, c.suit, 4, true);
    } else {
        drawFigureEmblem(cardFront, c.suit, c.rank);
    }
}

static void clearTableBuffer() {
    tableBuf.fillScreen(COL_TABLE_BG);
    for (int y = 9; y < TABLE_H - 4; y += 12) {
        for (int x = 9; x < TABLE_W - 4; x += 12) {
            tableBuf.drawPixel(x, y, COL_TABLE_DOT);
        }
    }
}

static void drawTableFrame(M5Canvas& dst, int x, int y, uint16_t borderCol, uint16_t cornerCol) {
    dst.drawRect(x, y, TABLE_W, TABLE_H, borderCol);
    int b = 8;
    dst.drawFastHLine(x, y, b, cornerCol);
    dst.drawFastVLine(x, y, b, cornerCol);
    dst.drawFastHLine(x + TABLE_W - b, y, b, cornerCol);
    dst.drawFastVLine(x + TABLE_W - 1, y, b, cornerCol);
    dst.drawFastHLine(x, y + TABLE_H - 1, b, cornerCol);
    dst.drawFastVLine(x, y + TABLE_H - b, b, cornerCol);
    dst.drawFastHLine(x + TABLE_W - b, y + TABLE_H - 1, b, cornerCol);
    dst.drawFastVLine(x + TABLE_W - 1, y + TABLE_H - b, b, cornerCol);
}

static void drawRotatedShadowOnTable(int cx, int cy, float deg) {
    float rad = deg * (PI_F / 180.0f);
    float cs = cosf(rad), sn = sinf(rad);
    float hw = CARD_W * 0.5f, hh = CARD_H * 0.5f;
    float sx = (float)cx + 2.0f;
    float sy = (float)cy + 3.0f;
    int x0 = (int)roundf(sx + (-hw * cs - (-hh) * sn));
    int y0 = (int)roundf(sy + (-hw * sn + (-hh) * cs));
    int x1 = (int)roundf(sx + ( hw * cs - (-hh) * sn));
    int y1 = (int)roundf(sy + ( hw * sn + (-hh) * cs));
    int x2 = (int)roundf(sx + ( hw * cs - ( hh) * sn));
    int y2 = (int)roundf(sy + ( hw * sn + ( hh) * cs));
    int x3 = (int)roundf(sx + (-hw * cs - ( hh) * sn));
    int y3 = (int)roundf(sy + (-hw * sn + ( hh) * cs));
    tableBuf.fillTriangle(x0, y0, x1, y1, x2, y2, COL_SHADOW);
    tableBuf.fillTriangle(x0, y0, x2, y2, x3, y3, COL_SHADOW);
}

static void stampFlyingCardToTable() {
    drawRotatedShadowOnTable(flyEndLX, flyEndLY, flyEndAngle);
    cardFront.pushRotateZoom(&tableBuf, (float)flyEndLX, (float)flyEndLY, flyEndAngle, 1.0f, 1.0f, (uint16_t)CHROMA_KEY);
    flying = false;
}

static void initSparkles() {
    uint16_t cols[4] = { COL_DENARI, COL_SPADE, COL_COPPE, COL_BASTONI };
    for (int i = 0; i < 18; i++) {
        sparkles[i].x    = (float)(esp_random() % SCR_W);
        sparkles[i].y    = (float)(esp_random() % SCR_H);
        sparkles[i].vx   = ((float)(esp_random() % 100) - 50.0f) * 0.55f;
        sparkles[i].vy   = -12.0f - (float)(esp_random() % 30);
        sparkles[i].col  = cols[i % 4];
        sparkles[i].life = (uint8_t)(40 + (esp_random() % 180));
    }
}

static void drawWinOverlay(uint16_t accentCol, uint16_t accentGlow, const char* line1, const char* line2) {
    for (int i = 0; i < 18; i++) {
        int px = (int)sparkles[i].x;
        int py = (int)sparkles[i].y;
        if (px >= 1 && px < SCR_W - 1 && py >= 1 && py < SCR_H - 1) {
            frameBuf.fillRect(px, py, 2, 2, sparkles[i].col);
        }
    }
    int pw = 172, ph = 60;
    int px = (SCR_W - pw) / 2;
    int py = (SCR_H - ph) / 2 - 4;
    frameBuf.fillRoundRect(px, py, pw, ph, 6, COL_PANEL);
    frameBuf.drawRoundRect(px, py, pw, ph, 6, accentGlow);
    frameBuf.drawRoundRect(px + 1, py + 1, pw - 2, ph - 2, 5, accentCol);

    frameBuf.setTextDatum(MC_DATUM);
    frameBuf.setFont(&fonts::Font4);
    frameBuf.setTextColor(accentCol);
    frameBuf.drawString("VITTORIA!", 120, py + 20);

    frameBuf.setFont(&fonts::Font0);
    frameBuf.setTextColor(COL_BASTONI);
    frameBuf.drawString(line1, 120, py + 39);
    frameBuf.setTextColor(COL_TEXT_DIM);
    frameBuf.drawString(line2, 120, py + 51);
    frameBuf.setTextDatum(TL_DATUM);
}

static void buildShuffledDeck() {
    int idx = 0;
    for (uint8_t s = 0; s < 4; s++) {
        for (uint8_t r = 1; r <= 10; r++) {
            deck[idx++] = { s, r };
        }
    }
    for (int i = DECK_SIZE - 1; i > 0; i--) {
        int j = (int)(esp_random() % (uint32_t)(i + 1));
        std::swap(deck[i], deck[j]);
    }
}

// ============================================================
// LOGICA DI GIOCO: UN, DUE, TRE
// ============================================================
static void startNewUnDueTre() {
    buildShuffledDeck();
    deckPos     = 0;
    flying      = false;
    gameState   = GS_PLAYING;
    lostGlitchT = 0.0f;
    lastLandDX  = 0;
    lastLandDY  = 0;
    clearTableBuffer();
    triggerShuffleAudio();
    uiDirty = true;
}

static void drawNextCardOrWin() {
    if (gameState != GS_PLAYING) return;

    if (deckPos >= DECK_SIZE) {
        if (flying) {
            stampFlyingCardToTable();
            playSfx(SFX_CARD_LAND);
            uiDirty = true;
            return;
        }
        gameState = GS_WON;
        statsUDT.wins++;
        statsUDT.streak++;
        if (statsUDT.streak > statsUDT.bestStreak) statsUDT.bestStreak = statsUDT.streak;
        saveStatsUDT();
        initSparkles();
        triggerWinFanfare();
        uiDirty = true;
        return;
    }

    if (flying) stampFlyingCardToTable();

    flyCard = deck[deckPos++];
    drawCardFrontSprite(flyCard);

    int dx = 0, dy = 0;
    for (int tries = 0; tries < 5; tries++) {
        dx = (int)(esp_random() % 65) - 32;
        dy = (int)(esp_random() % 11) - 5;
        if (abs(dx - lastLandDX) + abs(dy - lastLandDY) >= 14) break;
    }
    lastLandDX  = dx;
    lastLandDY  = dy;
    flyEndLX    = PILE_LCX + dx;
    flyEndLY    = PILE_LCY + dy;
    flyEndAngle = ((float)(esp_random() % 25) - 12.0f);
    flyProgress = 0.0f;
    flying      = true;

    playSfx(SFX_CARD_SWISH);
    uiDirty = true;
}

static void declareLost() {
    if (gameState != GS_PLAYING || deckPos == 0) return;
    if (flying) stampFlyingCardToTable();
    gameState = GS_LOST;
    lostGlitchT = 0.42f;
    statsUDT.losses++;
    statsUDT.streak = 0;
    saveStatsUDT();
    playSfx(SFX_BUST_GLITCH);
    uiDirty = true;
}

// ============================================================
// LOGICA DI GIOCO: SCARTA I RE
// ============================================================
static inline int srTileX(int col) { return SR_GRID_X + col * SR_STR_X; }
static inline int srTileY(int row) { return SR_GRID_Y + row * SR_STR_Y; }
static inline int srKingBoxX(int idx) { return 203 + idx * 9; }

static bool isSrRowComplete(int r) {
    for (int c = 0; c < SR_COLS; c++) {
        if (!srRev[r][c]) return false;
    }
    return true;
}

static void startNewScarta() {
    buildShuffledDeck();
    int k = 0;
    for (int r = 0; r < SR_ROWS; r++) {
        for (int c = 0; c < SR_COLS; c++) {
            srGrid[r][c] = deck[k++];
            srRev[r][c]  = false;
        }
    }
    for (int i = 0; i < 4; i++) {
        srReserve[i]  = deck[k++];
        srKingSuit[i] = 0;
    }
    srResIdx       = 0;
    srKingsFound   = 0;
    srRevealed     = 0;
    srCurRow       = 0;
    srCurCol       = 0;
    srAnimT        = 0.0f;
    srWrongFlashT  = 0.0f;
    srLostGlitchT  = 0.0f;

    srActiveCard   = srReserve[srResIdx++];
    srHasActive    = true;
    drawCardFrontSprite(srActiveCard);
    srPhase        = SR_ANIM_FLIP_IN;
    srInitFlipMute = true;

    triggerShuffleAudio();
    uiDirty = true;
}

static void scartaDrawFromReserve() {
    if (srPhase != SR_IDLE_RESERVE || srResIdx >= 4) return;
    srActiveCard   = srReserve[srResIdx++];
    srHasActive    = true;
    drawCardFrontSprite(srActiveCard);
    srPhase        = SR_ANIM_FLIP_IN;
    srAnimT        = 0.0f;
    srInitFlipMute = false;
    playSfx(SFX_CARD_SWISH);
    uiDirty = true;
}

static void scartaTryDiscardKing() {
    if (srPhase != SR_CARD_IN_HAND || !srHasActive || srActiveCard.rank != 10) return;
    srPhase = SR_ANIM_KING_DROP;
    srAnimT = 0.0f;
    playSfx(SFX_KING_DROP);
    uiDirty = true;
}

static void scartaTryAction() {
    if (srPhase == SR_IDLE_RESERVE) {
        scartaDrawFromReserve();
        return;
    }
    if (srPhase != SR_CARD_IN_HAND || !srHasActive) return;

    if (srActiveCard.rank == 10) {
        scartaTryDiscardKing();
        return;
    }

    int targetR = (int)srActiveCard.suit;
    int targetC = (int)srActiveCard.rank - 1;
    if (srCurRow == targetR && srCurCol == targetC && !srRev[targetR][targetC]) {
        srPlaceRow = targetR;
        srPlaceCol = targetC;
        srNextCard = srGrid[targetR][targetC];
        srGrid[targetR][targetC] = srActiveCard;
        srPhase = SR_ANIM_PLACE;
        srAnimT = 0.0f;
        playSfx(SFX_CARD_SWISH);
    } else {
        srWrongFlashT = 0.24f;
        playSfx(SFX_LOCKED);
    }
    uiDirty = true;
}

// ============================================================
// RENDERING: CAROSELLO MENU
// ============================================================
static void drawMenuIcon(M5Canvas& dst, int itemIdx, int cx, int cy, float scale, uint16_t col, uint16_t glow) {
    int s = (int)roundf(scale * 16.0f);
    if (itemIdx == 0) {
        // UN, DUE, TRE: due carte siciliane sfalsate
        int w = (int)roundf(scale * 20.0f), h = (int)roundf(scale * 28.0f);
        dst.fillRoundRect(cx - w / 2 - 5, cy - h / 2 - 2, w, h, 3, COL_CARD_BG);
        dst.drawRoundRect(cx - w / 2 - 5, cy - h / 2 - 2, w, h, 3, COL_SPADE_GLOW);
        dst.drawRoundRect(cx - w / 2 - 4, cy - h / 2 - 1, w - 2, h - 2, 2, COL_SPADE);

        dst.fillRoundRect(cx - w / 2 + 5, cy - h / 2 + 2, w, h, 3, COL_CARD_BG);
        dst.drawRoundRect(cx - w / 2 + 5, cy - h / 2 + 2, w, h, 3, glow);
        dst.drawRoundRect(cx - w / 2 + 6, cy - h / 2 + 3, w - 2, h - 2, 2, col);
        drawSuitSymbol(dst, cx + 5, cy + 2, 0, std::max(4, (int)roundf(scale * 6.0f)), true);
    } else if (itemIdx == 1) {
        // SCARTA I RE: corona neon sopra griglia miniatura
        int hw = std::max(7, (int)roundf(scale * 11.0f));
        int baseY = cy - (int)roundf(scale * 1.0f);
        int topY  = cy - (int)roundf(scale * 11.0f);
        dst.fillTriangle(cx - hw, baseY, cx - hw + 2, topY + 2, cx - hw / 3, baseY, glow);
        dst.fillTriangle(cx - hw / 2, baseY, cx, topY, cx + hw / 2, baseY, glow);
        dst.fillTriangle(cx + hw / 3, baseY, cx + hw - 2, topY + 2, cx + hw, baseY, glow);
        dst.drawLine(cx - hw, baseY, cx - hw + 1, topY + 2, col);
        dst.drawLine(cx - hw + 1, topY + 2, cx - hw / 3, baseY - 3, col);
        dst.drawLine(cx - hw / 3, baseY - 3, cx, topY, col);
        dst.drawLine(cx, topY, cx + hw / 3, baseY - 3, col);
        dst.drawLine(cx + hw / 3, baseY - 3, cx + hw - 1, topY + 2, col);
        dst.drawLine(cx + hw - 1, topY + 2, cx + hw, baseY, col);
        dst.drawFastHLine(cx - hw, baseY, hw * 2 + 1, col);
        int gy = cy + (int)roundf(scale * 4.0f);
        int dw = std::max(3, (int)roundf(scale * 4.0f));
        int gx0 = cx - (4 * dw + 3 * 2) / 2;
        uint16_t rowCols[4] = { COL_DENARI, COL_COPPE, COL_BASTONI, COL_SPADE };
        for (int c = 0; c < 4; c++) {
            dst.fillRect(gx0 + c * (dw + 2), gy, dw, std::max(2, dw - 1), rowCols[c]);
            dst.fillRect(gx0 + c * (dw + 2), gy + dw + 1, dw, std::max(2, dw - 1), glow);
        }
    } else if (itemIdx == 2) {
        // DIECI: due carte + "+"
        int w = (int)roundf(scale * 14.0f), h = (int)roundf(scale * 20.0f);
        dst.drawRoundRect(cx - w - 3, cy - h / 2, w, h, 2, col);
        dst.drawRoundRect(cx + 3, cy - h / 2, w, h, 2, col);
        dst.drawFastHLine(cx - 2, cy, 5, col);
        dst.drawFastVLine(cx, cy - 2, 5, col);
    } else if (itemIdx == 3) {
        // ALTA / BASSA: frecce opposte neon
        int r = std::max(5, (int)roundf(scale * 8.0f));
        drawMiniArrow(dst, cx - r / 2 - 2, cy - 3, 2, r, col);
        drawMiniArrow(dst, cx + r / 2 + 2, cy + 3, 3, r, COL_COPPE_GLOW);
    } else {
        // L'OROLOGIO: quadrante neon
        int r = std::max(7, s - 3);
        dst.drawCircle(cx, cy, r, glow);
        dst.drawCircle(cx, cy, r - 1, col);
        dst.drawLine(cx, cy, cx, cy - r + 4, col);
        dst.drawLine(cx, cy, cx + r / 2, cy + 2, col);
        dst.fillCircle(cx, cy, 1, col);
    }
}

static void drawOsdPill() {
    if (osdMax <= 0 || (int32_t)(osdUntilMs - millis()) <= 0) return;
    int pw = 132, ph = 18;
    int px = (SCR_W - pw) / 2, py = 4;
    frameBuf.fillRoundRect(px, py, pw, ph, 4, COL_PANEL);
    frameBuf.drawRoundRect(px, py, pw, ph, 4, COL_SPADE);
    frameBuf.setFont(&fonts::Font0);
    frameBuf.setTextDatum(ML_DATUM);
    frameBuf.setTextColor(COL_TEXT);
    frameBuf.drawString(osdLabel, px + 7, py + ph / 2);

    int segW = (osdMax == 5) ? 8 : 6;
    int gap = 2;
    int sx = px + pw - 7 - (osdMax * segW + (osdMax - 1) * gap);
    for (int i = 0; i < osdMax; i++) {
        frameBuf.fillRect(sx + i * (segW + gap), py + 6, segW, 6, (i < osdVal) ? COL_SPADE : COL_LOCKED);
    }
    frameBuf.setTextDatum(TL_DATUM);
}

static void renderMenu() {
    frameBuf.fillScreen(COL_BG);

    // Griglia prospettica synthwave
    int horY = 98;
    frameBuf.drawFastHLine(0, horY, SCR_W, COL_GRID);
    frameBuf.drawFastHLine(0, horY + 12, SCR_W, COL_GRID);
    frameBuf.drawFastHLine(0, horY + 26, SCR_W, COL_GRID);
    for (int i = -4; i <= 4; i++) {
        frameBuf.drawLine(120 + i * 16, horY, 120 + i * 44, SCR_H, COL_GRID);
    }

    // Header minimal con badge OPT
    frameBuf.setFont(&fonts::Font0);
    frameBuf.setTextColor(COL_SPADE);
    frameBuf.drawString("NEON", 8, 6);
    frameBuf.setTextColor(COL_DENARI);
    frameBuf.drawString("SOLITAIRE", 36, 6);

    frameBuf.fillRoundRect(146, 4, 26, 11, 2, COL_PANEL);
    frameBuf.drawRoundRect(146, 4, 26, 11, 2, COL_BASTONI_GLW);
    frameBuf.setTextDatum(MC_DATUM);
    frameBuf.setTextColor(COL_BASTONI);
    frameBuf.drawString("OPT", 159, 9);
    frameBuf.setTextDatum(TL_DATUM);

    if (settings.volIdx == 0) drawMuteIcon(frameBuf, 178, 6, COL_TEXT_DIM);
    drawBattery(frameBuf, 232, 6, batLevel, COL_TEXT_DIM);
    frameBuf.drawFastHLine(8, 17, 224, COL_GRID);

    bool showLockedShake = (menuLockedMs != 0 && (int32_t)(menuLockedMs - millis()) > 0);
    float pulse = 0.5f + 0.5f * sinf((millis() / 420.0f));

    int order[5] = { -2, 2, -1, 1, 0 };
    for (int oi = 0; oi < 5; oi++) {
        int d = order[oi];
        int slot = (menuIdx + d + NUM_MENU * 4) % NUM_MENU;
        const MenuEntry& e = MENU_ITEMS[slot];

        float pos  = (float)d + menuAnimOff;
        float dist = fabsf(pos);
        if (dist > 2.2f) continue;

        int cx = 120 + (int)roundf(pos * 84.0f);
        float scale = std::max(0.58f, 1.0f - 0.36f * dist);
        int bw = (int)roundf(72.0f * scale);
        int bh = (int)roundf(60.0f * scale);
        int bx = cx - bw / 2;
        int by = 56 - bh / 2;

        if (d == 0 && showLockedShake) {
            bx += ((millis() / 35) % 2 == 0) ? -3 : 3;
        }

        uint16_t borderCol  = e.playable ? (dist < 0.35f ? e.col : e.glow) : COL_LOCKED;
        uint16_t glowCol    = e.playable ? e.glow : COL_LOCKED_GLOW;
        uint16_t iconCol    = e.playable ? (dist < 0.35f ? e.col : e.glow) : COL_LOCKED;

        frameBuf.fillRoundRect(bx, by, bw, bh, 6, COL_PANEL);
        if (d == 0 && dist < 0.25f && e.playable) {
            frameBuf.drawRoundRect(bx - 2, by - 2, bw + 4, bh + 4, 7, pulse > 0.5f ? glowCol : COL_GRID);
        }
        frameBuf.drawRoundRect(bx, by, bw, bh, 6, glowCol);
        frameBuf.drawRoundRect(bx + 1, by + 1, bw - 2, bh - 2, 5, borderCol);

        drawMenuIcon(frameBuf, slot, bx + bw / 2, by + bh / 2, scale, iconCol, glowCol);

        if (!e.playable && dist < 0.5f) {
            frameBuf.setFont(&fonts::Font0);
            frameBuf.setTextDatum(MC_DATUM);
            frameBuf.setTextColor(COL_TEXT_DIM);
            frameBuf.drawString("SOON", bx + bw / 2, by + bh - 8);
            frameBuf.setTextDatum(TL_DATUM);
        }
    }

    drawMiniArrow(frameBuf, 10, 56, 0, 4, COL_SPADE);
    drawMiniArrow(frameBuf, 230, 56, 1, 4, COL_SPADE);

    const MenuEntry& cur = MENU_ITEMS[menuIdx];
    frameBuf.setFont(&fonts::Font2);
    frameBuf.setTextDatum(MC_DATUM);
    frameBuf.setTextColor(cur.playable ? cur.col : COL_TEXT_DIM);
    frameBuf.drawString(cur.title, 120, 99);

    frameBuf.setFont(&fonts::Font0);
    if (showLockedShake && !cur.playable) {
        frameBuf.setTextColor(COL_DANGER);
        frameBuf.drawString("NON ANCORA DISPONIBILE", 120, 113);
    } else if (menuIdx == 0) {
        char st[36];
        snprintf(st, sizeof(st), "V:%u  P:%u  MAX:%u",
                 (unsigned)statsUDT.wins, (unsigned)statsUDT.losses, (unsigned)statsUDT.bestStreak);
        frameBuf.setTextColor(COL_TEXT_DIM);
        frameBuf.drawString(st, 120, 113);
    } else if (menuIdx == 1) {
        char wp[12];
        formatWinPct(statsSR, wp, sizeof(wp));
        char st[40];
        snprintf(st, sizeof(st), "V:%u  P:%u  WIN:%s",
                 (unsigned)statsSR.wins, (unsigned)statsSR.losses, wp);
        frameBuf.setTextColor(COL_TEXT_DIM);
        frameBuf.drawString(st, 120, 113);
    } else {
        frameBuf.setTextColor(COL_TEXT_DIM);
        frameBuf.drawString(cur.subtitle, 120, 113);
    }

    int totalW = NUM_MENU * 8 + (NUM_MENU - 1) * 4;
    int dx = (SCR_W - totalW) / 2;
    for (int i = 0; i < NUM_MENU; i++) {
        if (i == menuIdx) {
            frameBuf.fillRect(dx, 125, 10, 3, cur.playable ? cur.col : COL_TEXT_DIM);
            dx += 14;
        } else {
            frameBuf.fillRect(dx + 2, 125, 4, 3, COL_LOCKED);
            dx += 10;
        }
    }
    frameBuf.setTextDatum(TL_DATUM);

    drawOsdPill();
}

// ============================================================
// RENDERING: OPZIONI (richiamate dal tasto OPT)
// ============================================================
static void renderOptions() {
    frameBuf.fillScreen(COL_BG);
    drawSlidersIcon(frameBuf, 14, 9, COL_BASTONI, COL_BASTONI_GLW);
    frameBuf.setFont(&fonts::Font0);
    frameBuf.setTextColor(COL_BASTONI);
    frameBuf.drawString("OPZIONI", 26, 6);
    frameBuf.setTextDatum(TR_DATUM);
    frameBuf.setTextColor(COL_TEXT_DIM);
    frameBuf.drawString("OPT/ESC:CHIUDI", 232, 6);
    frameBuf.setTextDatum(TL_DATUM);
    frameBuf.drawFastHLine(8, 17, 224, COL_GRID);

    int brPct = (BRIGHTNESS_LEVELS[settings.brightIdx] * 100) / 255;
    char volStr[12];
    if (settings.volIdx == 0) snprintf(volStr, sizeof(volStr), "MUTO");
    else                      snprintf(volStr, sizeof(volStr), "%d / %d", settings.volIdx, NUM_VOL - 1);
    char brStr[12];
    snprintf(brStr, sizeof(brStr), "%d%%", brPct);

    const char* backLabel = (optReturnScreen == SCR_MENU) ? "TORNA AL MENU" : "TORNA AL GIOCO";
    const char* labels[4] = { "VOLUME", "LUMINOSITA", "RESET RECORD", backLabel };
    const char* vals[4]   = { volStr, brStr, resetConfirm ? "TUTTI? OK" : "2x OK", ">" };

    for (int i = 0; i < 4; i++) {
        int ry = 25 + i * 21;
        bool sel = (i == optIdx);
        frameBuf.fillRoundRect(10, ry, 220, 18, 3, sel ? COL_PANEL : COL_BG);
        frameBuf.drawRoundRect(10, ry, 220, 18, 3, sel ? COL_BASTONI : COL_GRID);
        frameBuf.setTextColor(sel ? COL_TEXT : COL_TEXT_DIM);
        frameBuf.drawString(labels[i], 18, ry + 5);
        frameBuf.setTextDatum(TR_DATUM);
        frameBuf.setTextColor(sel ? (i == 2 && resetConfirm ? COL_DANGER : COL_BASTONI) : COL_TEXT_DIM);
        frameBuf.drawString(vals[i], 222, ry + 5);
        frameBuf.setTextDatum(TL_DATUM);
    }

    frameBuf.drawFastHLine(10, 113, 220, COL_GRID);
    bool showSR = (optReturnScreen == SCR_SCARTA) || (optReturnScreen == SCR_MENU && menuIdx == 1);
    char st[48];
    if (showSR) {
        char wp[12];
        formatWinPct(statsSR, wp, sizeof(wp));
        snprintf(st, sizeof(st), "RE  V:%u  P:%u  WIN:%s  MAX:%u",
                 (unsigned)statsSR.wins, (unsigned)statsSR.losses,
                 wp, (unsigned)statsSR.bestStreak);
    } else {
        snprintf(st, sizeof(st), "123  V:%u  P:%u  STR:%u  MAX:%u",
                 (unsigned)statsUDT.wins, (unsigned)statsUDT.losses,
                 (unsigned)statsUDT.streak, (unsigned)statsUDT.bestStreak);
    }
    frameBuf.setTextDatum(MC_DATUM);
    frameBuf.setTextColor(COL_TEXT_DIM);
    frameBuf.drawString(st, 120, 124);
    frameBuf.setTextDatum(TL_DATUM);
}

// ============================================================
// RENDERING: UN, DUE, TRE
// ============================================================
static void renderUnDueTre() {
    frameBuf.fillScreen(COL_BG);

    int remaining = DECK_SIZE - deckPos;
    int shakeX = (gameState == GS_LOST && lostGlitchT > 0.0f)
        ? (((int)(lostGlitchT * 60.0f) % 2 == 0) ? -3 : 3)
        : 0;

    frameBuf.setFont(&fonts::Font0);
    frameBuf.setTextColor(COL_DENARI);
    frameBuf.drawString("UN, DUE, TRE", 6, 4);
    char st[24];
    snprintf(st, sizeof(st), "V:%u P:%u", (unsigned)statsUDT.wins, (unsigned)statsUDT.losses);
    frameBuf.setTextColor(COL_TEXT_DIM);
    frameBuf.drawString(st, 96, 4);
    if (settings.volIdx == 0) drawMuteIcon(frameBuf, 180, 4, COL_TEXT_DIM);
    drawBattery(frameBuf, 234, 4, batLevel, COL_TEXT_DIM);
    frameBuf.drawFastHLine(4, 14, 232, COL_GRID);

    tableBuf.pushSprite(&frameBuf, TABLE_X + shakeX, TABLE_Y);
    if (gameState == GS_LOST) {
        drawTableFrame(frameBuf, TABLE_X + shakeX, TABLE_Y, COL_DANGER, COL_DANGER);
        drawTableFrame(frameBuf, TABLE_X + shakeX + 1, TABLE_Y + 1, COL_DANGER_GLOW, COL_DANGER_GLOW);
    } else {
        drawTableFrame(frameBuf, TABLE_X + shakeX, TABLE_Y, COL_GRID, COL_SPADE_GLOW);
    }

    if (gameState == GS_LOST) {
        frameBuf.fillRoundRect(3, 16, 53, 106, 4, COL_PANEL);
        frameBuf.drawRoundRect(3, 16, 53, 106, 4, COL_DANGER_GLOW);
        frameBuf.drawRoundRect(4, 17, 51, 104, 3, COL_DANGER);

        frameBuf.setTextDatum(MC_DATUM);
        frameBuf.setFont(&fonts::Font0);
        frameBuf.setTextColor(COL_DANGER);
        frameBuf.drawString("PERSO!", 29, 29);
        frameBuf.drawFastHLine(9, 38, 41, COL_DANGER_GLOW);

        frameBuf.setTextColor(COL_TEXT_DIM);
        frameBuf.drawString("RIM.", 29, 49);

        char rb[8];
        snprintf(rb, sizeof(rb), "%02d", remaining);
        frameBuf.setFont(&fonts::Font4);
        frameBuf.setTextColor(COL_TEXT);
        frameBuf.drawString(rb, 29, 71);

        frameBuf.setFont(&fonts::Font0);
        frameBuf.setTextColor(COL_SPADE);
        frameBuf.drawString("OK", 29, 97);
        frameBuf.drawString("NUOVA", 29, 107);
        frameBuf.setTextDatum(TL_DATUM);
    } else {
        if (remaining > 0) {
            int layers = std::min(5, (remaining + 7) / 8);
            int topX = DECK_CX - (layers - 1);
            int topY = DECK_CY - (layers - 1);
            for (int i = layers - 1; i >= 1; i--) {
                int lx = topX + i * 2 - MINI_W / 2;
                int ly = topY + i * 2 - MINI_H / 2;
                frameBuf.fillRoundRect(lx, ly, MINI_W, MINI_H, 4, COL_BACK_BG);
                frameBuf.drawRoundRect(lx, ly, MINI_W, MINI_H, 4, COL_VIOLET_GLOW);
            }
            deckBack.pushSprite(&frameBuf, topX - MINI_W / 2, topY - MINI_H / 2, (uint16_t)CHROMA_KEY);
        } else {
            int sx = DECK_CX - MINI_W / 2;
            int sy = DECK_CY - MINI_H / 2;
            uint16_t endCol = ((millis() / 350) % 2 == 0) ? COL_BASTONI : COL_DENARI;
            frameBuf.drawRoundRect(sx, sy, MINI_W, MINI_H, 4, endCol);
            frameBuf.setFont(&fonts::Font0);
            frameBuf.setTextDatum(MC_DATUM);
            frameBuf.setTextColor(endCol);
            frameBuf.drawString("FINE", DECK_CX, DECK_CY - 8);
            frameBuf.setTextColor(COL_TEXT);
            frameBuf.drawString("OK=", DECK_CX, DECK_CY + 3);
            frameBuf.drawString("WIN", DECK_CX, DECK_CY + 13);
            frameBuf.setTextDatum(TL_DATUM);
        }

        frameBuf.setFont(&fonts::Font0);
        frameBuf.setTextDatum(MC_DATUM);
        frameBuf.setTextColor(COL_TEXT_DIM);
        frameBuf.drawString("RIM.", DECK_CX, 85);

        char remBuf[8];
        snprintf(remBuf, sizeof(remBuf), "%02d", remaining);
        uint16_t numCol = (remaining == 0) ? COL_BASTONI : (remaining <= 10 ? COL_DENARI : COL_SPADE);
        frameBuf.setFont(&fonts::Font4);
        frameBuf.setTextColor(numCol);
        frameBuf.drawString(remBuf, DECK_CX, 105);
        frameBuf.setTextDatum(TL_DATUM);
    }

    if (flying) {
        float t = flyProgress;
        float ease = 1.0f - powf(1.0f - t, 3.0f);
        float startX = (float)DECK_CX;
        float startY = (float)DECK_CY;
        float endX   = (float)(TABLE_X + flyEndLX);
        float endY   = (float)(TABLE_Y + flyEndLY);

        float cx = startX + (endX - startX) * ease;
        float cy = startY + (endY - startY) * ease - 18.0f * sinf(PI_F * t);
        float ang = flyEndAngle * ease;
        float baseScale = MINI_SCALE + (1.0f - MINI_SCALE) * ease;
        float lift = baseScale + 0.14f * sinf(PI_F * t);

        if (t < 0.44f) {
            float zoomX = std::max(0.06f, (1.0f - t / 0.44f)) * lift;
            cardBack.pushRotateZoom(&frameBuf, cx, cy, ang, zoomX, lift, (uint16_t)CHROMA_KEY);
        } else {
            float zoomX = std::max(0.06f, ((t - 0.44f) / 0.56f)) * lift;
            cardFront.pushRotateZoom(&frameBuf, cx, cy, ang, zoomX, lift, (uint16_t)CHROMA_KEY);
        }
    }

    if (gameState == GS_WON) {
        char sbuf[36];
        snprintf(sbuf, sizeof(sbuf), "STRISCIA: %u  MAX: %u",
                 (unsigned)statsUDT.streak, (unsigned)statsUDT.bestStreak);
        drawWinOverlay(COL_DENARI, COL_DENARI_GLOW, sbuf, "OK / CTRL: NUOVA");
    }

    frameBuf.setFont(&fonts::Font0);
    frameBuf.setTextDatum(MC_DATUM);
    frameBuf.setTextColor(COL_TEXT_DIM);
    frameBuf.drawString("OK/CTRL:GIRA  X:PERSO  R:MISCH  OPT", 120, 129);
    frameBuf.setTextDatum(TL_DATUM);

    drawOsdPill();
}

// ============================================================
// RENDERING: SCARTA I RE (Griglia 4x9 + carta grande 52x80)
// ============================================================
static void renderScarta() {
    frameBuf.fillScreen(COL_BG);

    int shakeX = (srPhase == SR_LOST && srLostGlitchT > 0.0f)
        ? (((int)(srLostGlitchT * 60.0f) % 2 == 0) ? -2 : 2)
        : 0;
    uint32_t now = millis();
    bool blink = ((now / 320) % 2 == 0);

    // Header pulito (senza contatore RE, già nel vassoio in basso a destra)
    frameBuf.setFont(&fonts::Font0);
    frameBuf.setTextColor(COL_COPPE);
    frameBuf.drawString("SCARTA RE", 5, 4);

    char prog[16];
    snprintf(prog, sizeof(prog), "%02d/36", srRevealed);
    frameBuf.setTextColor(srRevealed >= 36 ? COL_BASTONI : COL_SPADE);
    frameBuf.drawString(prog, 70, 4);

    if (settings.volIdx == 0) drawMuteIcon(frameBuf, 180, 4, COL_TEXT_DIM);
    drawBattery(frameBuf, 234, 4, batLevel, COL_TEXT_DIM);
    frameBuf.drawFastHLine(4, 14, 232, COL_GRID);

    // Intestazioni colonne (1..7, D, C)
    static const char* COL_HDRS[SR_COLS] = { "1", "2", "3", "4", "5", "6", "7", "D", "C" };
    frameBuf.setFont(&fonts::Font0);
    frameBuf.setTextDatum(MC_DATUM);
    for (int c = 0; c < SR_COLS; c++) {
        bool colActive = (srPhase != SR_WON && srPhase != SR_LOST && c == srCurCol);
        int cx = srTileX(c) + shakeX + SR_TILE_W / 2;
        frameBuf.setTextColor(colActive ? COL_TEXT : COL_TEXT_DIM);
        frameBuf.drawString(COL_HDRS[c], cx, 20);
    }
    frameBuf.setTextDatum(TL_DATUM);

    // Intestazioni righe (icona seme neon) + Griglia 4x9
    for (int r = 0; r < SR_ROWS; r++) {
        bool rowDone   = isSrRowComplete(r);
        bool rowActive = (srPhase != SR_WON && srPhase != SR_LOST && r == srCurRow);

        uint16_t rowDimCol  = blend565(SUITS[r].col,  COL_BG, 128); // ~50% per numeri/semi leggibili ma scuri
        uint16_t rowDimBdr  = blend565(SUITS[r].col,  COL_BG, 85);  // ~33% per i bordi della fila chiusa
        uint16_t rowDimGlow = blend565(SUITS[r].glow, COL_BG, 90);

        int rowCY = srTileY(r) + SR_TILE_H / 2;
        if (rowActive) {
            frameBuf.fillRoundRect(1, rowCY - 6, 13, 13, 2, rowDone ? rowDimGlow : SUITS[r].glow);
        }
        uint16_t hdrCol  = rowDone ? blend565(SUITS[r].col, COL_BG, rowActive ? 160 : 105) : 0;
        uint16_t hdrGlow = rowDone ? rowDimGlow : 0;
        drawSuitSymbol(frameBuf, 7, rowCY, (uint8_t)r, 3, rowActive && !rowDone, hdrCol, hdrGlow);

        for (int c = 0; c < SR_COLS; c++) {
            int bx = srTileX(c) + shakeX;
            int by = srTileY(r);
            bool isCursor = (srPhase != SR_WON && srPhase != SR_LOST && r == srCurRow && c == srCurCol);

            if (srRev[r][c]) {
                uint16_t bgCol  = rowDone ? COL_BG     : COL_CARD_BG;
                uint16_t bdrCol = rowDone ? rowDimBdr  : SUITS[r].col;
                uint16_t fgCol  = rowDone ? rowDimCol  : SUITS[r].col;

                frameBuf.fillRoundRect(bx, by, SR_TILE_W, SR_TILE_H, 2, bgCol);
                frameBuf.drawRoundRect(bx, by, SR_TILE_W, SR_TILE_H, 2, bdrCol);

                char lbl[4];
                rankShortLabel(srGrid[r][c].rank, lbl, sizeof(lbl));
                frameBuf.setFont(&fonts::Font0);
                frameBuf.setTextDatum(MC_DATUM);
                frameBuf.setTextColor(fgCol);
                frameBuf.drawString(lbl, bx + SR_TILE_W / 2, by + 6);
                frameBuf.setTextDatum(TL_DATUM);
                drawSuitSymbol(frameBuf, bx + SR_TILE_W / 2, by + 15, (uint8_t)r, 2, false, rowDone ? rowDimCol : 0, 0);
            } else if (srPhase == SR_LOST) {
                const Card& tc = srGrid[r][c];
                frameBuf.fillRoundRect(bx, by, SR_TILE_W, SR_TILE_H, 2, COL_TRAP_BG);
                frameBuf.drawRoundRect(bx, by, SR_TILE_W, SR_TILE_H, 2, blink ? COL_DANGER : COL_DANGER_GLOW);

                char lbl[4];
                rankShortLabel(tc.rank, lbl, sizeof(lbl));
                frameBuf.setFont(&fonts::Font0);
                frameBuf.setTextDatum(MC_DATUM);
                frameBuf.setTextColor(SUITS[tc.suit].col);
                frameBuf.drawString(lbl, bx + SR_TILE_W / 2, by + 7);
                frameBuf.setTextDatum(TL_DATUM);
                drawSuitSymbol(frameBuf, bx + SR_TILE_W / 2, by + 15, tc.suit, 2, false);
            } else {
                frameBuf.fillRoundRect(bx, by, SR_TILE_W, SR_TILE_H, 2, COL_BACK_BG);
                frameBuf.drawRoundRect(bx, by, SR_TILE_W, SR_TILE_H, 2, COL_VIOLET_GLOW);
                frameBuf.drawFastHLine(bx + 5, by + 10, 5, COL_GRID);
                frameBuf.drawFastVLine(bx + 7, by + 8, 5, COL_GRID);
                frameBuf.drawPixel(bx + 7, by + 10, COL_SPADE_GLOW);
            }

            if (isCursor) {
                bool wrong = (srWrongFlashT > 0.0f);
                uint16_t curCol = wrong ? COL_DANGER : (blink ? COL_TEXT : SUITS[r].col);
                frameBuf.drawRoundRect(bx - 1, by - 1, SR_TILE_W + 2, SR_TILE_H + 2, 3, curCol);
            }
        }
    }

    frameBuf.drawFastVLine(171, 17, 104, COL_GRID);

    if (srPhase == SR_LOST) {
        frameBuf.fillRoundRect(175, 18, 61, 78, 5, COL_PANEL);
        frameBuf.drawRoundRect(175, 18, 61, 78, 5, COL_DANGER_GLOW);
        frameBuf.drawRoundRect(176, 19, 59, 76, 4, COL_DANGER);

        frameBuf.setTextDatum(MC_DATUM);
        frameBuf.setFont(&fonts::Font0);
        frameBuf.setTextColor(COL_DANGER);
        frameBuf.drawString("PERSO!", 205, 31);
        frameBuf.drawFastHLine(183, 41, 45, COL_DANGER_GLOW);

        char rb[16];
        snprintf(rb, sizeof(rb), "%02d/36", srRevealed);
        frameBuf.setFont(&fonts::Font2);
        frameBuf.setTextColor(COL_TEXT);
        frameBuf.drawString(rb, 205, 59);

        frameBuf.setFont(&fonts::Font0);
        frameBuf.setTextColor(COL_SPADE);
        frameBuf.drawString("OK:NUOVA", 205, 81);
        frameBuf.setTextDatum(TL_DATUM);
    } else if (srPhase == SR_IDLE_RESERVE) {
        uint16_t pCol = blink ? COL_SPADE : COL_VIOLET;
        frameBuf.drawRoundRect(SR_ACT_X - 1, SR_ACT_Y - 1, CARD_W + 2, CARD_H + 2, 6, pCol);
        cardBack.pushSprite(&frameBuf, SR_ACT_X, SR_ACT_Y, (uint16_t)CHROMA_KEY);

        frameBuf.fillRoundRect(182, 46, 46, 22, 3, COL_PANEL);
        frameBuf.drawRoundRect(182, 46, 46, 22, 3, pCol);
        frameBuf.setFont(&fonts::Font0);
        frameBuf.setTextDatum(MC_DATUM);
        frameBuf.setTextColor(COL_SPADE);
        frameBuf.drawString("PESCA", SR_ACT_CX, 53);
        frameBuf.setTextColor(COL_TEXT);
        frameBuf.drawString("[OK]", SR_ACT_CX, 62);
        frameBuf.setTextDatum(TL_DATUM);
    } else if (srPhase == SR_CARD_IN_HAND && srHasActive) {
        if (srActiveCard.rank == 10) {
            uint16_t warnCol = blink ? COL_DANGER : COL_DENARI;
            frameBuf.drawRoundRect(SR_ACT_X - 2, SR_ACT_Y - 2, CARD_W + 4, CARD_H + 4, 6, warnCol);
            frameBuf.drawRoundRect(SR_ACT_X - 1, SR_ACT_Y - 1, CARD_W + 2, CARD_H + 2, 5, COL_DANGER_GLOW);
        }
        cardFront.pushSprite(&frameBuf, SR_ACT_X, SR_ACT_Y, (uint16_t)CHROMA_KEY);
    } else if (srPhase == SR_ANIM_FLIP_IN) {
        float t = srAnimT;
        if (t < 0.44f) {
            float zoomX = std::max(0.06f, 1.0f - t / 0.44f);
            cardBack.pushRotateZoom(&frameBuf, (float)SR_ACT_CX, (float)SR_ACT_CY, 0.0f, zoomX, 1.0f, (uint16_t)CHROMA_KEY);
        } else {
            float zoomX = std::max(0.06f, (t - 0.44f) / 0.56f);
            cardFront.pushRotateZoom(&frameBuf, (float)SR_ACT_CX, (float)SR_ACT_CY, 0.0f, zoomX, 1.0f, (uint16_t)CHROMA_KEY);
        }
    } else if (srPhase == SR_ANIM_PLACE) {
        float t = srAnimT;
        float ease = 1.0f - powf(1.0f - t, 3.0f);
        float endX = (float)(srTileX(srPlaceCol) + SR_TILE_W / 2);
        float endY = (float)(srTileY(srPlaceRow) + SR_TILE_H / 2);
        float cx   = (float)SR_ACT_CX + (endX - (float)SR_ACT_CX) * ease;
        float cy   = (float)SR_ACT_CY + (endY - (float)SR_ACT_CY) * ease - 16.0f * sinf(PI_F * t);
        float endSX = (float)SR_TILE_W / (float)CARD_W;
        float endSY = (float)SR_TILE_H / (float)CARD_H;
        float zx = 1.0f + (endSX - 1.0f) * ease;
        float zy = 1.0f + (endSY - 1.0f) * ease;
        cardFront.pushRotateZoom(&frameBuf, cx, cy, -8.0f * sinf(PI_F * t), zx, zy, (uint16_t)CHROMA_KEY);
    } else if (srPhase == SR_ANIM_KING_DROP) {
        float t = srAnimT;
        float ease = t * t;
        int slot = std::min(3, srKingsFound);
        float endX = (float)(srKingBoxX(slot) + 3);
        float endY = 114.0f;
        float cx   = (float)SR_ACT_CX + (endX - (float)SR_ACT_CX) * ease;
        float cy   = (float)SR_ACT_CY + (endY - (float)SR_ACT_CY) * ease;
        float zx   = std::max(0.12f, 1.0f - 0.86f * ease);
        float zy   = std::max(0.12f, 1.0f - 0.88f * ease);
        cardFront.pushRotateZoom(&frameBuf, cx, cy, 18.0f * ease, zx, zy, (uint16_t)CHROMA_KEY);
    }

    // Vassoio inferiore destro: RISERVA (sx) e 4 slot RE (dx)
    int remRes = 4 - srResIdx;
    frameBuf.setFont(&fonts::Font0);
    frameBuf.setTextDatum(MC_DATUM);
    frameBuf.setTextColor(COL_TEXT_DIM);
    frameBuf.drawString("RIS", 186, 103);
    frameBuf.drawString("RE",  219, 103);
    frameBuf.setTextDatum(TL_DATUM);

    for (int i = 0; i < 4; i++) {
        int rx = 176 + i * 5;
        if (i < remRes) {
            frameBuf.fillRect(rx, 110, 4, 8, COL_VIOLET);
            frameBuf.drawPixel(rx + 1, 112, COL_SPADE);
        } else {
            frameBuf.drawRect(rx, 110, 4, 8, COL_LOCKED_GLOW);
        }
    }

    for (int i = 0; i < 4; i++) {
        int kx = srKingBoxX(i);
        if (i < srKingsFound) {
            frameBuf.fillRect(kx, 110, 7, 9, COL_DANGER_GLOW);
            frameBuf.drawRect(kx, 110, 7, 9, COL_DANGER);
            frameBuf.fillRect(kx + 2, 113, 3, 3, SUITS[srKingSuit[i]].col);
        } else {
            frameBuf.drawRect(kx, 110, 7, 9, COL_LOCKED);
            frameBuf.drawPixel(kx + 3, 114, COL_LOCKED_GLOW);
        }
    }

    if (srPhase == SR_WON) {
        char line1[36];
        snprintf(line1, sizeof(line1), "36/36  RE:%d/4  MAX:%u",
                 srKingsFound, (unsigned)statsSR.bestStreak);
        drawWinOverlay(COL_COPPE, COL_COPPE_GLOW, line1, "OK / CTRL: NUOVA");
    }

    // Barra inferiore contestuale (senza indicazione ESC)
    frameBuf.setFont(&fonts::Font0);
    frameBuf.setTextDatum(MC_DATUM);
    if (srPhase == SR_CARD_IN_HAND && srHasActive && srActiveCard.rank == 10) {
        frameBuf.setTextColor(srKingsFound >= 3 ? COL_DANGER : COL_DENARI);
        frameBuf.drawString(srKingsFound >= 3 ? "4^ RE! OK/CTRL:SCARTA  OPT" : "OK/CTRL/X:SCARTA RE  R:MISCH  OPT", 120, 129);
    } else if (srPhase == SR_IDLE_RESERVE) {
        frameBuf.setTextColor(COL_SPADE);
        frameBuf.drawString("OK/CTRL:PESCA RISERVA  R:MISCH  OPT", 120, 129);
    } else if (srPhase == SR_LOST) {
        frameBuf.setTextColor(COL_TEXT_DIM);
        frameBuf.drawString("OK/CTRL/R:NUOVA PARTITA  OPT", 120, 129);
    } else {
        frameBuf.setTextColor(COL_TEXT_DIM);
        frameBuf.drawString("FRECCE  OK/CTRL:METTI  R:MISCH  OPT", 120, 129);
    }
    frameBuf.setTextDatum(TL_DATUM);

    drawOsdPill();
}

static void renderCurrent() {
    if (screenAsleep || !spritesOk) return;
    switch (screen) {
        case SCR_MENU:    renderMenu();     break;
        case SCR_UNDUE:   renderUnDueTre(); break;
        case SCR_SCARTA:  renderScarta();   break;
        case SCR_OPTIONS: renderOptions();  break;
    }
    frameBuf.pushSprite(&M5Cardputer.Display, 0, 0);
}

// ============================================================
// INPUT HANDLING
// ============================================================
static bool hasChar(const std::vector<char>& v, char c) {
    return std::find(v.begin(), v.end(), c) != v.end();
}

static bool hasHid(const std::vector<uint8_t>& v, uint8_t h) {
    return std::find(v.begin(), v.end(), h) != v.end();
}

static void handleQuickKeys(bool volUp, bool volDown, bool muteTog, bool briUp, bool briDown) {
    if (volUp) {
        if (settings.volIdx < NUM_VOL - 1) settings.volIdx++;
        if (settings.volIdx > 0) settings.lastVol = settings.volIdx;
        applyVolume(); saveSettings();
        char l[16]; snprintf(l, sizeof(l), "VOL %d/%d", settings.volIdx, NUM_VOL - 1);
        showOsd(l, settings.volIdx, NUM_VOL - 1);
        playSfx(SFX_VOL_TICK, 0.85f + 0.08f * settings.volIdx);
    } else if (volDown) {
        if (settings.volIdx > 0) settings.volIdx--;
        if (settings.volIdx > 0) settings.lastVol = settings.volIdx;
        applyVolume(); saveSettings();
        if (settings.volIdx == 0) showOsd("VOL MUTO", 0, NUM_VOL - 1);
        else {
            char l[16]; snprintf(l, sizeof(l), "VOL %d/%d", settings.volIdx, NUM_VOL - 1);
            showOsd(l, settings.volIdx, NUM_VOL - 1);
            playSfx(SFX_VOL_TICK, 0.85f + 0.08f * settings.volIdx);
        }
    } else if (muteTog) {
        if (settings.volIdx > 0) {
            settings.lastVol = settings.volIdx;
            settings.volIdx = 0;
            applyVolume(); saveSettings();
            showOsd("VOL MUTO", 0, NUM_VOL - 1);
        } else {
            settings.volIdx = (settings.lastVol >= 1 && settings.lastVol < NUM_VOL) ? settings.lastVol : 3;
            applyVolume(); saveSettings();
            char l[16]; snprintf(l, sizeof(l), "VOL %d/%d", settings.volIdx, NUM_VOL - 1);
            showOsd(l, settings.volIdx, NUM_VOL - 1);
            playSfx(SFX_VOL_TICK, 0.85f + 0.08f * settings.volIdx);
        }
    } else if (briUp) {
        if (settings.brightIdx < NUM_BRIGHTNESS - 1) settings.brightIdx++;
        M5Cardputer.Display.setBrightness(BRIGHTNESS_LEVELS[settings.brightIdx]);
        saveSettings();
        int pct = (BRIGHTNESS_LEVELS[settings.brightIdx] * 100) / 255;
        char l[16]; snprintf(l, sizeof(l), "LUX %d%%", pct);
        showOsd(l, settings.brightIdx + 1, NUM_BRIGHTNESS);
        playSfx(SFX_VOL_TICK, 0.85f + 0.06f * settings.brightIdx);
    } else if (briDown) {
        if (settings.brightIdx > 0) settings.brightIdx--;
        M5Cardputer.Display.setBrightness(BRIGHTNESS_LEVELS[settings.brightIdx]);
        saveSettings();
        int pct = (BRIGHTNESS_LEVELS[settings.brightIdx] * 100) / 255;
        char l[16]; snprintf(l, sizeof(l), "LUX %d%%", pct);
        showOsd(l, settings.brightIdx + 1, NUM_BRIGHTNESS);
        playSfx(SFX_VOL_TICK, 0.85f + 0.06f * settings.brightIdx);
    }
}

static void updateInput() {
    uint32_t now = millis();
    auto ks = M5Cardputer.Keyboard.keysState();
    const std::vector<char>& curC = ks.word;
    const std::vector<uint8_t>& curH = ks.hid_keys;

    bool rawEnter = ks.enter || hasHid(curH, HID_ENTER);
    bool rawSpace = ks.space || hasHid(curH, HID_SPACE);
    bool rawDel   = ks.del || hasHid(curH, HID_BACKSPACE);
    bool rawEsc   = hasHid(curH, HID_ESC) || hasChar(curC, 0x1B) || hasChar(curC, '`') || (ks.fn && hasHid(curH, HID_GRAVE));
    bool rawOpt   = ks.opt;
    bool rawCtrl  = ks.ctrl;
    bool anyKey   = !curC.empty() || !curH.empty() || rawEnter || rawSpace || rawDel ||
                    ks.tab || rawOpt || ks.fn || ks.shift || rawCtrl || ks.alt ||
                    M5Cardputer.BtnA.isPressed();

    if (screenAsleep) {
        if (anyKey) {
            lastActivityMs = now;
            waitWakeRel = true;
            prevChars = curC; prevHids = curH;
            prevEnter = rawEnter; prevSpace = rawSpace;
            prevDel = rawDel; prevEsc = rawEsc; prevOpt = rawOpt; prevCtrl = rawCtrl;
            wakeScreen();
        }
        return;
    }

    if (waitWakeRel) {
        lastActivityMs = now;
        if (!anyKey) waitWakeRel = false;
        prevChars = curC; prevHids = curH;
        prevEnter = rawEnter; prevSpace = rawSpace;
        prevDel = rawDel; prevEsc = rawEsc; prevOpt = rawOpt; prevCtrl = rawCtrl;
        return;
    }

    if (anyKey) {
        lastActivityMs = now;
        if (screenDimmed) {
            screenDimmed = false;
            M5Cardputer.Display.setBrightness(BRIGHTNESS_LEVELS[settings.brightIdx]);
        }
    }

    auto keyEdge = [&](char c, char alt, uint8_t hid) {
        bool cur = hasChar(curC, c) || (alt && hasChar(curC, alt)) || hasHid(curH, hid);
        bool prv = hasChar(prevChars, c) || (alt && hasChar(prevChars, alt)) || hasHid(prevHids, hid);
        return cur && !prv;
    };

    auto charEdgeCI = [&](char low) {
        bool cur = hasChar(curC, low) || hasChar(curC, (char)toupper((unsigned char)low));
        bool prv = hasChar(prevChars, low) || hasChar(prevChars, (char)toupper((unsigned char)low));
        return cur && !prv;
    };

    bool pressLeft  = keyEdge(',', 0, HID_COMMA)     || (hasHid(curH, HID_LEFT_ARROW)  && !hasHid(prevHids, HID_LEFT_ARROW));
    bool pressRight = keyEdge('/', 0, HID_SLASH)     || (hasHid(curH, HID_RIGHT_ARROW) && !hasHid(prevHids, HID_RIGHT_ARROW));
    bool pressUp    = keyEdge(';', 0, HID_SEMICOLON) || (hasHid(curH, HID_UP_ARROW)    && !hasHid(prevHids, HID_UP_ARROW));
    bool pressDown  = keyEdge('.', 0, HID_DOT)       || (hasHid(curH, HID_DOWN_ARROW)  && !hasHid(prevHids, HID_DOWN_ARROW));
    bool pressCtrl  = rawCtrl && !prevCtrl;
    bool pressOk    = (rawEnter && !prevEnter) || (rawSpace && !prevSpace) || pressCtrl;
    bool pressDel   = rawDel && !prevDel;
    bool pressEsc   = rawEsc && !prevEsc;
    bool pressOpt   = rawOpt && !prevOpt;

    bool volUp   = keyEdge('0', ')', HID_0);
    bool volDown = keyEdge('9', '(', HID_9);
    bool muteTog = keyEdge('8', '*', HID_8);
    bool briUp   = keyEdge('=', '+', HID_EQUAL);
    bool briDown = keyEdge('-', '_', HID_MINUS);
    handleQuickKeys(volUp, volDown, muteTog, briUp, briDown);

    // Tasto OPT: apre/chiude Opzioni preservando la partita
    if (pressOpt) {
        if (screen == SCR_OPTIONS) {
            resetConfirm = false;
            screen = optReturnScreen;
            playSfx(SFX_BACK);
            uiDirty = true;
        } else {
            optReturnScreen = screen;
            optIdx = 0;
            resetConfirm = false;
            screen = SCR_OPTIONS;
            playSfx(SFX_MENU_TICK, 1.18f);
            uiDirty = true;
        }
    } else if (screen == SCR_MENU) {
        if (pressLeft) {
            menuIdx = (menuIdx + NUM_MENU - 1) % NUM_MENU;
            menuAnimOff = std::max(-1.4f, menuAnimOff - 1.0f);
            menuLockedMs = 0;
            playSfx(SFX_MENU_TICK, 0.92f);
            uiDirty = true;
        } else if (pressRight) {
            menuIdx = (menuIdx + 1) % NUM_MENU;
            menuAnimOff = std::min(1.4f, menuAnimOff + 1.0f);
            menuLockedMs = 0;
            playSfx(SFX_MENU_TICK, 1.08f);
            uiDirty = true;
        } else if (pressOk) {
            if (menuIdx == 0) {
                screen = SCR_UNDUE;
                startNewUnDueTre();
            } else if (menuIdx == 1) {
                screen = SCR_SCARTA;
                startNewScarta();
            } else {
                menuLockedMs = now + 1100;
                playSfx(SFX_LOCKED);
                uiDirty = true;
            }
        }
    } else if (screen == SCR_UNDUE) {
        bool pressX = charEdgeCI('x');
        bool pressR = charEdgeCI('r');

        if (pressEsc) {
            fanfareStep = 4;
            shuffleTicksLeft = 0;
            screen = SCR_MENU;
            playSfx(SFX_BACK);
            uiDirty = true;
        } else if (pressR) {
            fanfareStep = 4;
            startNewUnDueTre();
        } else if (gameState == GS_PLAYING) {
            if (pressOk || pressRight) {
                drawNextCardOrWin();
            } else if (pressX || pressDel || pressUp) {
                declareLost();
            }
        } else if (pressOk) {
            fanfareStep = 4;
            startNewUnDueTre();
        }
    } else if (screen == SCR_SCARTA) {
        bool pressX = charEdgeCI('x');
        bool pressR = charEdgeCI('r');

        if (pressEsc) {
            fanfareStep = 4;
            shuffleTicksLeft = 0;
            screen = SCR_MENU;
            playSfx(SFX_BACK);
            uiDirty = true;
        } else if (pressR) {
            fanfareStep = 4;
            startNewScarta();
        } else if (srPhase == SR_WON || srPhase == SR_LOST) {
            if (pressOk) {
                fanfareStep = 4;
                startNewScarta();
            }
        } else {
            // Il cursore resta reattivo anche durante flip e lancio
            if (pressLeft) {
                srCurCol = (srCurCol + SR_COLS - 1) % SR_COLS;
                playSfx(SFX_CURSOR_TICK, 0.94f);
                uiDirty = true;
            } else if (pressRight) {
                srCurCol = (srCurCol + 1) % SR_COLS;
                playSfx(SFX_CURSOR_TICK, 1.04f);
                uiDirty = true;
            } else if (pressUp) {
                srCurRow = (srCurRow + SR_ROWS - 1) % SR_ROWS;
                playSfx(SFX_CURSOR_TICK, 1.12f);
                uiDirty = true;
            } else if (pressDown) {
                srCurRow = (srCurRow + 1) % SR_ROWS;
                playSfx(SFX_CURSOR_TICK, 0.88f);
                uiDirty = true;
            } else if (pressOk) {
                scartaTryAction();
            } else if (pressX || pressDel) {
                scartaTryDiscardKing();
            }
        }
    } else if (screen == SCR_OPTIONS) {
        if (pressEsc) {
            resetConfirm = false;
            screen = optReturnScreen;
            playSfx(SFX_BACK);
            uiDirty = true;
        } else if (pressUp) {
            resetConfirm = false;
            optIdx = (optIdx + 3) % 4;
            playSfx(SFX_MENU_TICK, 0.92f);
            uiDirty = true;
        } else if (pressDown) {
            resetConfirm = false;
            optIdx = (optIdx + 1) % 4;
            playSfx(SFX_MENU_TICK, 1.06f);
            uiDirty = true;
        } else if (pressOk || pressLeft || pressRight) {
            if (optIdx == 0) {
                if (pressLeft) { if (settings.volIdx > 0) settings.volIdx--; }
                else if (pressRight) { if (settings.volIdx < NUM_VOL - 1) settings.volIdx++; }
                else settings.volIdx = (settings.volIdx + 1) % NUM_VOL;
                if (settings.volIdx > 0) settings.lastVol = settings.volIdx;
                applyVolume(); saveSettings();
                if (settings.volIdx > 0) playSfx(SFX_VOL_TICK, 0.85f + 0.08f * settings.volIdx);
                uiDirty = true;
            } else if (optIdx == 1) {
                if (pressLeft) settings.brightIdx = (settings.brightIdx + NUM_BRIGHTNESS - 1) % NUM_BRIGHTNESS;
                else           settings.brightIdx = (settings.brightIdx + 1) % NUM_BRIGHTNESS;
                M5Cardputer.Display.setBrightness(BRIGHTNESS_LEVELS[settings.brightIdx]);
                saveSettings();
                playSfx(SFX_VOL_TICK, 0.85f + 0.06f * settings.brightIdx);
                uiDirty = true;
            } else if (optIdx == 2 && pressOk) {
                if (resetConfirm && (now - resetConfirmAt) <= CONFIRM_MS) {
                    statsUDT = { 0, 0, 0, 0 };
                    statsSR  = { 0, 0, 0, 0 };
                    saveStatsUDT();
                    saveStatsSR();
                    resetConfirm = false;
                    playSfx(SFX_BUST_GLITCH);
                    uiDirty = true;
                } else {
                    resetConfirm = true;
                    resetConfirmAt = now;
                    playSfx(SFX_MENU_TICK, 0.85f);
                    uiDirty = true;
                }
            } else if (optIdx == 3 && pressOk) {
                resetConfirm = false;
                screen = optReturnScreen;
                playSfx(SFX_BACK);
                uiDirty = true;
            }
        }
    }

    prevChars = curC;
    prevHids  = curH;
    prevEnter = rawEnter;
    prevSpace = rawSpace;
    prevDel   = rawDel;
    prevEsc   = rawEsc;
    prevOpt   = rawOpt;
    prevCtrl  = rawCtrl;
}

// ============================================================
// SETUP & LOOP
// ============================================================
void setup() {
    auto cfg = M5.config();
    M5Cardputer.begin(cfg, true);

    prefs.begin("neonsol", false);
    loadAll();
    applyVolume();

    M5Cardputer.Display.setRotation(SCREEN_ROT);
    M5Cardputer.Display.setBrightness(BRIGHTNESS_LEVELS[settings.brightIdx]);

    frameBuf.setColorDepth(16);
    tableBuf.setColorDepth(16);
    cardFront.setColorDepth(16);
    cardBack.setColorDepth(16);
    deckBack.setColorDepth(16);

    bool ok1 = frameBuf.createSprite(SCR_W, SCR_H) != nullptr;
    bool ok2 = tableBuf.createSprite(TABLE_W, TABLE_H) != nullptr;
    bool ok3 = cardFront.createSprite(CARD_W, CARD_H) != nullptr;
    bool ok4 = cardBack.createSprite(CARD_W, CARD_H) != nullptr;
    bool ok5 = deckBack.createSprite(MINI_W, MINI_H) != nullptr;
    spritesOk = ok1 && ok2 && ok3 && ok4 && ok5;

    if (spritesOk) {
        frameBuf.setTextWrap(false);
        cardFront.setPivot(CARD_W * 0.5f, CARD_H * 0.5f);
        cardBack.setPivot(CARD_W * 0.5f, CARD_H * 0.5f);
        drawBackPattern(cardBack, CARD_W, CARD_H, 5, 9, 10, 14);
        drawBackPattern(deckBack, MINI_W, MINI_H, 4, 7, 6, 9);
        clearTableBuffer();
    }

    setCpuFrequencyMhz(CPU_FREQ_ACTIVE);

    batLevel       = M5Cardputer.Power.getBatteryLevel();
    lastBatMs      = millis();
    lastFrameMs    = millis();
    lastActivityMs = millis();
    uiDirty        = true;
}

void loop() {
    M5Cardputer.update();

    uint32_t now = millis();
    float dt = (now - lastFrameMs) / 1000.0f;
    lastFrameMs = now;
    if (dt > 0.1f) dt = 0.1f;

    updateInput();
    updatePower(now);

    if (screenAsleep) {
        delay(60);
        return;
    }

    updateAudioSequences(now);

    if (now - lastBatMs >= BAT_POLL_MS) {
        lastBatMs = now;
        int nb = M5Cardputer.Power.getBatteryLevel();
        if (nb != batLevel) {
            batLevel = nb;
            uiDirty = true;
        }
    }

    if (osdMax > 0 && (int32_t)(now - osdUntilMs) >= 0) {
        osdMax = 0;
        uiDirty = true;
    }
    if (resetConfirm && (now - resetConfirmAt) > CONFIRM_MS) {
        resetConfirm = false;
        uiDirty = true;
    }

    bool animating = false;

    if (screen == SCR_MENU) {
        if (fabsf(menuAnimOff) > 0.01f) {
            menuAnimOff *= powf(0.0001f, dt);
            animating = true;
        } else if (menuAnimOff != 0.0f) {
            menuAnimOff = 0.0f;
            animating = true;
        }
        if (menuLockedMs != 0) {
            if ((int32_t)(now - menuLockedMs) >= 0) menuLockedMs = 0;
            animating = true;
        }
        if (now - lastPulseMs >= 160) {
            lastPulseMs = now;
            uiDirty = true;
        }
    } else if (screen == SCR_UNDUE) {
        if (flying) {
            flyProgress += dt / FLY_DURATION_S;
            if (flyProgress >= 1.0f) {
                stampFlyingCardToTable();
                playSfx(SFX_CARD_LAND);
            }
            animating = true;
        }
        if (gameState == GS_LOST && lostGlitchT > 0.0f) {
            lostGlitchT = std::max(0.0f, lostGlitchT - dt);
            animating = true;
        }
        if (gameState == GS_WON) {
            for (int i = 0; i < 18; i++) {
                sparkles[i].x += sparkles[i].vx * dt;
                sparkles[i].y += sparkles[i].vy * dt;
                if (sparkles[i].y < 0) sparkles[i].y = SCR_H - 2;
                if (sparkles[i].x < 0) sparkles[i].x = SCR_W - 2;
                if (sparkles[i].x >= SCR_W) sparkles[i].x = 1;
            }
            animating = true;
        }
        if (gameState == GS_PLAYING && deckPos >= DECK_SIZE && (now - lastPulseMs >= 300)) {
            lastPulseMs = now;
            uiDirty = true;
        }
    } else if (screen == SCR_SCARTA) {
        if (srPhase == SR_ANIM_FLIP_IN) {
            srAnimT += dt / SR_FLIP_DURATION_S;
            if (srAnimT >= 1.0f) {
                srAnimT = 1.0f;
                srPhase = SR_CARD_IN_HAND;
                if (srActiveCard.rank == 10 && !srInitFlipMute) {
                    playSfx(SFX_KING_WARN);
                }
                srInitFlipMute = false;
            }
            animating = true;
        } else if (srPhase == SR_ANIM_PLACE) {
            srAnimT += dt / SR_PLACE_DUR_S;
            if (srAnimT >= 1.0f) {
                srRev[srPlaceRow][srPlaceCol] = true;
                srRevealed++;
                playSfx(SFX_CARD_LAND);
                if (srRevealed >= SR_ROWS * SR_COLS) {
                    srHasActive = false;
                    srPhase = SR_WON;
                    statsSR.wins++;
                    statsSR.streak++;
                    if (statsSR.streak > statsSR.bestStreak) statsSR.bestStreak = statsSR.streak;
                    saveStatsSR();
                    initSparkles();
                    triggerWinFanfare();
                } else {
                    srActiveCard   = srNextCard;
                    srHasActive    = true;
                    drawCardFrontSprite(srActiveCard);
                    srPhase        = SR_ANIM_FLIP_IN;
                    srAnimT        = 0.0f;
                    srInitFlipMute = false;
                    playSfx(SFX_CARD_SWISH);
                }
            }
            animating = true;
        } else if (srPhase == SR_ANIM_KING_DROP) {
            srAnimT += dt / SR_KING_DUR_S;
            if (srAnimT >= 1.0f) {
                if (srKingsFound < 4) {
                    srKingSuit[srKingsFound] = srActiveCard.suit;
                    srKingsFound++;
                }
                srHasActive = false;
                if (srKingsFound >= 4) {
                    srPhase = SR_LOST;
                    srLostGlitchT = 0.45f;
                    statsSR.losses++;
                    statsSR.streak = 0;
                    saveStatsSR();
                    playSfx(SFX_BUST_GLITCH);
                } else {
                    srPhase = SR_IDLE_RESERVE;
                }
            }
            animating = true;
        } else if (srPhase == SR_LOST && srLostGlitchT > 0.0f) {
            srLostGlitchT = std::max(0.0f, srLostGlitchT - dt);
            animating = true;
        } else if (srPhase == SR_WON) {
            for (int i = 0; i < 18; i++) {
                sparkles[i].x += sparkles[i].vx * dt;
                sparkles[i].y += sparkles[i].vy * dt;
                if (sparkles[i].y < 0) sparkles[i].y = SCR_H - 2;
                if (sparkles[i].x < 0) sparkles[i].x = SCR_W - 2;
                if (sparkles[i].x >= SCR_W) sparkles[i].x = 1;
            }
            animating = true;
        }

        if (srWrongFlashT > 0.0f) {
            srWrongFlashT = std::max(0.0f, srWrongFlashT - dt);
            animating = true;
        }
        if (!animating && (now - lastPulseMs >= 280)) {
            lastPulseMs = now;
            uiDirty = true;
        }
    }

    if (animating) uiDirty = true;

    if (uiDirty) {
        uiDirty = false;
        renderCurrent();
    }

    delay(animating ? 12 : 24);
}
