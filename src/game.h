/* Shared game state. */
#pragma once
#include <stdint.h>
#include "gen.h"
#include "hw.h"

#define MAX_BALLS 3

enum ball_state {
    BALL_OFF,       /* not in play */
    BALL_PLUNGER,   /* waiting in the shooter lane */
    BALL_LIVE,
    BALL_TRANSIT,   /* riding a stair or the barbican loop */
    BALL_WELL,      /* held in The Well */
    BALL_QUEUED     /* waiting to be thrown out of the Dungeon */
};

typedef struct {
    uint16_t x, y;          /* 8.8 pixels, position of the ball's centre */
    int16_t vx, vy;         /* 8.8 pixels per frame */
    uint8_t state;
    uint8_t timer;
    uint8_t path;           /* which transit path */
    uint8_t sensor;         /* rollover the ball is currently over */
    uint8_t held;           /* gripped by a ward this frame */
} Ball;

extern Ball balls[MAX_BALLS];

/* flippers: 0 = left, 1 = right; position 0 (rest) .. FL_FRAMES-1 (up) */
extern uint8_t flip_pos[2];
extern uint8_t flip_rising[2];
extern uint8_t flip_held[2];

extern uint8_t target_up[12];

void physics_frame(void);

/* events raised by physics */
void rules_target_hit(uint8_t i);
void rules_bumper_hit(void);
void rules_sling_hit(void);

/* video */
void vq_tile(uint8_t tx, uint8_t ty, uint8_t tile, uint8_t attr);
void vq_attr(uint8_t tx, uint8_t ty, uint8_t attr);
void hud_message(const char *text, uint8_t frames);

/* rules */
extern uint32_t score, high_score;
void rules_new_game(void);
void rules_frame(uint8_t pressed, uint8_t held);
uint8_t rules_game_over(void);
void rules_nudge(void);
extern uint8_t ball_number, bonus_x, tilted, siege;
extern uint8_t ward_lit[2], ward_timer[2];
extern uint8_t plunger_charge;

/* sound */
enum sfx {
    SFX_FLIP, SFX_TARGET, SFX_BANK, SFX_BUMPER, SFX_SLING, SFX_LAUNCH,
    SFX_LOCK, SFX_DRAIN, SFX_WARD, SFX_SPIN, SFX_STAIR, SFX_AWARD, SFX_TILT,
    SFX_COUNT
};
enum song { SONG_NONE, SONG_TITLE, SONG_SIEGE, SONG_OVER, SONG_START };
void sound_init(void);
void sound_frame(void);
void sfx_play(uint8_t id);
void music_play(uint8_t song);

/* input bits */
#define KEY_RIGHT 0x01
#define KEY_LEFT 0x02
#define KEY_UP 0x04
#define KEY_DOWN 0x08
#define KEY_A 0x10
#define KEY_B 0x20
#define KEY_SELECT 0x40
#define KEY_START 0x80
