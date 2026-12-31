/* Music on pulse 2 and the wave channel, effects on pulse 1 and noise. */
#include "game.h"

/* note numbers index note_freq, which starts at C2; 0 = rest, 255 = hold */
#define R 0
#define H 255
#define N(octave, semi) (((octave) - 2) * 12 + (semi) + 1)
#define C 0
#define Cs 1
#define D 2
#define E 4
#define F 5
#define G 7
#define A 9
#define As 10
#define B 11

/* "Watch on the Wall": title theme, D minor */
static const uint8_t title_lead[] = {
    N(4,D), H, N(4,F), N(4,G), N(4,A), H, N(4,G), N(4,F),
    N(4,E), H, N(4,C), N(4,E), N(4,D), H, H, R,
    N(4,A), H, N(5,C), N(4,As), N(4,A), H, N(4,G), N(4,E),
    N(4,F), N(4,G), N(4,E), N(4,Cs), N(4,D), H, H, R,
};
static const uint8_t title_bass[] = {
    N(2,D), H, N(2,A), H, N(2,D), H, N(2,A), H,
    N(2,C), H, N(2,G), H, N(2,D), H, N(2,A), H,
    N(2,F), H, N(3,C), H, N(2,A), H, N(3,E), H,
    N(2,As), H, N(2,A), H, N(2,D), H, H, R,
};
/* siege: a driving ostinato */
static const uint8_t siege_lead[] = {
    N(4,D), N(4,D), N(4,A), N(4,D), N(5,C), N(4,D), N(4,A), N(4,G),
    N(4,D), N(4,D), N(4,A), N(4,D), N(4,As), N(4,A), N(4,G), N(4,E),
};
static const uint8_t siege_bass[] = {
    N(2,D), N(3,D), N(2,D), N(3,D), N(2,D), N(3,D), N(2,D), N(3,D),
    N(2,As), N(3,As), N(2,As), N(3,As), N(2,A), N(3,A), N(2,A), N(3,A),
};
static const uint8_t over_lead[] = {
    N(4,A), H, N(4,F), H, N(4,E), H, N(4,Cs), H, N(4,D), H, H, H,
};
static const uint8_t over_bass[] = {
    N(3,D), H, N(2,As), H, N(2,A), H, H, H, N(2,D), H, H, H,
};
static const uint8_t start_lead[] = {
    N(4,D), N(4,A), N(5,D), H, N(5,C), N(5,D), H, H,
};
static const uint8_t start_bass[] = {
    N(2,D), H, H, H, N(2,A), N(3,D), H, H,
};

typedef struct {
    const uint8_t *lead, *bass;
    uint8_t length, tempo, loop;
} Song;

static const Song songs[] = {
    { title_lead, title_bass, sizeof(title_lead), 11, 1 },
    { siege_lead, siege_bass, sizeof(siege_lead), 7, 1 },
    { over_lead, over_bass, sizeof(over_lead), 14, 0 },
    { start_lead, start_bass, sizeof(start_lead), 7, 0 },
};

/* effects: sweep, duty/length, envelope, start pitch, noise? */
typedef struct {
    uint8_t sweep, duty, env;
    uint16_t freq;
    uint8_t noise_env, noise_poly;
} Sfx;

static const Sfx effects[SFX_COUNT] = {
    /* FLIP   */ { 0, 0, 0, 0, 0x51, 0x32 },
    /* TARGET */ { 0x00, 0x80, 0xC2, 1797, 0x71, 0x21 },
    /* BANK   */ { 0x25, 0x80, 0xF4, 1650, 0, 0 },
    /* BUMPER */ { 0x1A, 0x40, 0xF1, 1500, 0x81, 0x44 },
    /* SLING  */ { 0x00, 0x00, 0, 0, 0x92, 0x52 },
    /* LAUNCH */ { 0x26, 0x80, 0xD3, 900, 0x62, 0x63 },
    /* LOCK   */ { 0x4D, 0x40, 0xF5, 1750, 0xA3, 0x71 },
    /* DRAIN  */ { 0x7C, 0x80, 0xF5, 1400, 0, 0 },
    /* WARD   */ { 0x14, 0xC0, 0xF4, 1200, 0, 0 },
    /* SPIN   */ { 0x00, 0x00, 0x81, 1920, 0, 0 },
    /* STAIR  */ { 0x36, 0x80, 0xC4, 1100, 0, 0 },
    /* AWARD  */ { 0x54, 0x80, 0xF6, 1700, 0, 0 },
    /* TILT   */ { 0x00, 0xC0, 0xF7, 300, 0xF5, 0x75 },
};

static uint8_t current, step, wait;

void sound_init(void)
{
    uint8_t i;

    NR52 = 0x80;
    NR50 = 0x77;
    NR51 = 0xFF;
    NR30 = 0;
    for (i = 0; i < 16; i++)        /* a soft triangle for the bass */
        ((volatile uint8_t *)0xFF30)[i] =
            i < 8 ? (uint8_t)(i * 0x22 + 0x01) : (uint8_t)((15 - i) * 0x22 + 0x10);
    current = SONG_NONE;
}

void sfx_play(uint8_t id)
{
    const Sfx *s = &effects[id];

    if (s->env) {
        NR10 = s->sweep;
        NR11 = s->duty;
        NR12 = s->env;
        NR13 = (uint8_t)s->freq;
        NR14 = 0x80 | (uint8_t)(s->freq >> 8);
    }
    if (s->noise_env) {
        NR41 = 0;
        NR42 = s->noise_env;
        NR43 = s->noise_poly;
        NR44 = 0x80;
    }
}

void music_play(uint8_t song)
{
    current = song;
    step = 0;
    wait = 0;
    if (song == SONG_NONE) {
        NR22 = 0;
        NR24 = 0x80;
        NR30 = 0;
    }
}

void sound_frame(void)
{
    const Song *s;
    uint8_t n;
    uint16_t f;

    if (current == SONG_NONE)
        return;
    s = &songs[current - 1];
    if (wait) {
        wait--;
        return;
    }
    wait = s->tempo - 1;
    if (step >= s->length) {
        if (!s->loop) {
            music_play(SONG_NONE);
            return;
        }
        step = 0;
    }

    n = s->lead[step];
    if (n == R) {
        NR22 = 0;
        NR24 = 0x80;
    } else if (n != H) {
        f = note_freq[n - 1];
        NR21 = 0x80;
        NR22 = 0x93;
        NR23 = (uint8_t)f;
        NR24 = 0x80 | (uint8_t)(f >> 8);
    }

    n = s->bass[step];
    if (n == R) {
        NR30 = 0;
    } else if (n != H) {
        /* the wave channel sounds an octave down for the same value */
        f = note_freq[n - 1 + 12];
        NR30 = 0x80;
        NR32 = 0x40;
        NR33 = (uint8_t)f;
        NR34 = 0x80 | (uint8_t)(f >> 8);
    }
    step++;
}
