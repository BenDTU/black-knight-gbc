/* The rules of Raven Keep. See docs/DESIGN.md. */
#include "game.h"

#define BALLS_PER_GAME 3
#define BANK_TIME 540       /* 9 seconds to finish a shield bank */
#define WARD_TIME 250       /* about 4 seconds of grip */
#define SPIN_LIT_TIME 360
#define TILT_LIMIT 150

enum phase { PH_PLAY, PH_BONUS, PH_OVER };

uint32_t score, high_score;
uint8_t ball_number, bonus_x, tilted, siege;
uint8_t ward_lit[2], ward_timer[2];
uint8_t plunger_charge;

/* not static: the tests read these through the linker's symbol file */
uint8_t phase;
uint16_t phase_timer;
uint8_t bonus_units, extra_balls, locks, lock_lit;
uint16_t bank_timer[4];
uint8_t banks_done;                 /* bit per bank in the current set */
uint8_t bank_sets;
uint8_t eb_stair_lit, eb_loop_lit;
static uint8_t ward_next;
uint16_t spin_lit;
static uint8_t spins, spin_tick, mill_phase;
static uint8_t queued;              /* balls waiting to leave the Dungeon */
static uint8_t queue_timer;
static uint8_t tilt_meter;
static uint8_t dungeon_wait;
static uint16_t lamp_state[LAMP_COUNT / 16 + 1];
static uint8_t frame_count;
static uint8_t lamp_scan;

/* ------------------------------------------------------------- lamps */
static void lamp(uint8_t i, uint8_t on)
{
    uint16_t bit = (uint16_t)1 << (i & 15);
    uint8_t cur = (lamp_state[i >> 4] & bit) != 0;

    if (cur == (on != 0))
        return;
    lamp_state[i >> 4] ^= bit;
    vq_attr(lamp_tx[i], lamp_ty[i],
            on ? lamp_attr[i] : (uint8_t)((lamp_attr[i] & 0xF8) | P_DIM));
}

static void lamps_reset(void)
{
    uint8_t i;

    for (i = 0; i < LAMP_COUNT / 16 + 1; i++)
        lamp_state[i] = 0xFFFF;
    for (i = 0; i < LAMP_COUNT; i++)
        if (i != LAMP_WIND)
            lamp(i, 0);
}

/* A few lamps are refreshed each frame so the video queue never floods. */
static void lamps_update(void)
{
    uint8_t blink = frame_count & 16, k, on = 0;

    for (k = 0; k < 3; k++) {
        uint8_t i = lamp_scan;

        if (++lamp_scan >= LAMP_COUNT)
            lamp_scan = 0;
        switch (i) {
        case LAMP_PEN_WEST:
        case LAMP_PEN_EAST:
        case LAMP_PEN_TOWER:
        case LAMP_PEN_NORTH: {
            uint8_t bank = i - LAMP_PEN_WEST;
            on = bank_timer[bank] ? blink : (banks_done >> bank) & 1;
            break;
        }
        case LAMP_MULT2: on = bonus_x >= 2; break;
        case LAMP_MULT3: on = bonus_x >= 3; break;
        case LAMP_MULT4: on = bonus_x >= 4; break;
        case LAMP_MULT5: on = bonus_x >= 5; break;
        case LAMP_WARD_L: on = ward_timer[0] ? blink : ward_lit[0]; break;
        case LAMP_WARD_R: on = ward_timer[1] ? blink : ward_lit[1]; break;
        case LAMP_CELL1: on = locks >= 1; break;
        case LAMP_CELL2: on = locks >= 2; break;
        case LAMP_CELL3: on = siege && blink; break;
        case LAMP_LOCK: on = lock_lit && !siege && blink; break;
        case LAMP_SPIN: on = spin_lit != 0; break;
        case LAMP_EB_STAIR: on = eb_stair_lit && blink; break;
        case LAMP_EB_LOOP: on = eb_loop_lit && blink; break;
        case LAMP_SIEGE: on = locks && !siege && blink; break;
        case LAMP_LAST_L:
        case LAMP_LAST_R:
            on = ball_number == BALLS_PER_GAME && !extra_balls && locks &&
                 !siege && blink;
            break;
        case LAMP_IN_L:
        case LAMP_IN_R: on = 1; break;
        case LAMP_ARW_W:
        case LAMP_ARW_E: on = !blink; break;
        default: continue;
        }
        lamp(i, on);
    }
}

/* ------------------------------------------------------------- scoring */
static void add_score(uint32_t points)
{
    uint8_t n = 1, i, live = 0;

    if (tilted)
        return;
    if (siege) {                /* everything counts once per ball in play */
        for (i = 0; i < MAX_BALLS; i++)
            if (balls[i].state != BALL_OFF)
                live++;
        if (live > 1)
            n = live;
    }
    while (n--)
        score += points;
}

static void add_bonus(uint8_t units)
{
    bonus_units += units;
    if (bonus_units > 49)
        bonus_units = 49;
}

/* ------------------------------------------------------------- targets */
static void draw_target(uint8_t i)
{
    if (!target_up[i])
        vq_tile(target_tx[i], target_ty[i], TILE_TARGET_DOWN, ATTR_TARGET_DOWN);
    else if (i < 6)
        vq_tile(target_tx[i], target_ty[i], TILE_TARGET_GOLD, ATTR_TARGET_GOLD);
    else
        vq_tile(target_tx[i], target_ty[i], TILE_TARGET_BLUE, ATTR_TARGET_BLUE);
}

static void reset_bank(uint8_t bank)
{
    uint8_t i = bank * 3, k;

    bank_timer[bank] = 0;
    for (k = 0; k < 3; k++, i++) {
        if (!target_up[i]) {
            target_up[i] = 1;
            draw_target(i);
        }
    }
}

static void light_ward(void)
{
    uint8_t side = ward_next;

    if (ward_lit[side])
        side ^= 1;
    ward_lit[side] = 1;
    ward_next = side ^ 1;
}

static void bank_complete(uint8_t bank)
{
    add_score(10000);
    sfx_play(SFX_BANK);
    light_ward();
    banks_done |= 1 << bank;
    if (bank >= 2 && !siege)
        lock_lit = 1;
    if (banks_done == 0x0F) {
        banks_done = 0;
        if (bank_sets < 255)
            bank_sets++;
        if (bank_sets == 1)
            eb_stair_lit = 1;
        else if (bank_sets == 3)
            eb_loop_lit = 1;
        hud_message(eb_stair_lit || eb_loop_lit ? "EXTRA BALL IS LIT"
                                                : "ALL SHIELDS FALL", 120);
    } else {
        hud_message(bank >= 2 && !siege ? "THE DUNGEON OPENS" : "WARD IS READY",
                    90);
    }
    reset_bank(bank);
}

void rules_target_hit(uint8_t i)
{
    uint8_t bank = i / 3, k = bank * 3;

    target_up[i] = 0;
    draw_target(i);
    add_score(1000);
    add_bonus(1);
    sfx_play(SFX_TARGET);
    if (!target_up[k] && !target_up[k + 1] && !target_up[k + 2])
        bank_complete(bank);
    else if (!bank_timer[bank])
        bank_timer[bank] = BANK_TIME;
}

void rules_bumper_hit(void)
{
    add_score(500);
    sfx_play(SFX_BUMPER);
}

void rules_sling_hit(void)
{
    add_score(100);
    sfx_play(SFX_SLING);
}

/* ------------------------------------------------------------- balls */
static uint8_t balls_in_play(void)
{
    uint8_t i, n = 0;

    for (i = 0; i < MAX_BALLS; i++)
        if (balls[i].state != BALL_OFF)
            n++;
    return n;
}

static Ball *free_ball(void)
{
    uint8_t i;

    for (i = 0; i < MAX_BALLS; i++)
        if (balls[i].state == BALL_OFF)
            return &balls[i];
    return 0;
}

static void place(Ball *b, uint8_t x, uint8_t y, int16_t vx, int16_t vy)
{
    b->x = ((uint16_t)x << 8) | 0x80;
    b->y = ((uint16_t)y << 8) | 0x80;
    b->vx = vx;
    b->vy = vy;
    b->state = BALL_LIVE;
    b->sensor = 0;
    b->held = 0;
}

static void serve(void)
{
    Ball *b = free_ball();

    if (!b)
        return;
    place(b, 152, 246, 0, 0);
    b->state = BALL_PLUNGER;
    plunger_charge = 0;
}

static void release_locks(void)
{
    queued = locks;
    locks = 0;
    queue_timer = 40;
}

static void start_siege(void)
{
    siege = 1;
    lock_lit = 0;
    release_locks();
    music_play(SONG_SIEGE);
    hud_message("SIEGE! SIEGE!", 150);
}

static void new_ball(void)
{
    uint8_t i;

    for (i = 0; i < MAX_BALLS; i++)
        balls[i].state = BALL_OFF;
    for (i = 0; i < 4; i++)
        reset_bank(i);
    bonus_units = 0;
    bonus_x = 1;
    tilted = 0;
    tilt_meter = 0;
    siege = 0;
    queued = 0;
    spins = 0;
    spin_lit = 0;
    ward_timer[0] = ward_timer[1] = 0;
    phase = PH_PLAY;
    serve();
}

void rules_new_game(void)
{
    uint8_t i;

    score = 0;
    ball_number = 1;
    extra_balls = 0;
    locks = 0;
    lock_lit = 0;
    banks_done = 0;
    bank_sets = 0;
    eb_stair_lit = eb_loop_lit = 0;
    ward_lit[0] = ward_lit[1] = 0;
    ward_next = 1;              /* the right ward is lit first */
    lamps_reset();
    for (i = 0; i < 12; i++)
        target_up[i] = 1;
    for (i = 0; i < 12; i++)
        draw_target(i);
    new_ball();
    hud_message("DEFEND THE KEEP!", 100);
}

uint8_t rules_game_over(void)
{
    return phase == PH_OVER && !phase_timer;
}

void rules_nudge(void)
{
    uint8_t i;

    if (tilted || phase != PH_PLAY)
        return;
    for (i = 0; i < MAX_BALLS; i++) {
        if (balls[i].state == BALL_LIVE) {
            balls[i].vx += (frame_count & 1) ? 160 : -160;
            balls[i].vy -= 180;
        }
    }
    sfx_play(SFX_SLING);
    tilt_meter += 70;
    if (tilt_meter >= TILT_LIMIT + 40) {
        tilted = 1;
        ward_timer[0] = ward_timer[1] = 0;
        sfx_play(SFX_TILT);
        hud_message("TILT", 180);
    } else if (tilt_meter >= TILT_LIMIT - 40) {
        hud_message("CAREFUL!", 60);
    }
}

static void end_of_ball(void)
{
    uint8_t i, m;
    uint32_t bonus;

    siege = 0;
    music_play(SONG_NONE);
    sfx_play(SFX_DRAIN);
    phase = PH_BONUS;
    phase_timer = 150;
    if (tilted) {
        hud_message("NO BONUS", 150);
        return;
    }
    bonus = 0;
    for (i = 0; i < bonus_units; i++)
        bonus += 1000;
    for (m = 0; m < bonus_x; m++)
        score += bonus;
    hud_message("BONUS COUNTED", 100);
}

static void drain(Ball *b)
{
    b->state = BALL_OFF;
    sfx_play(SFX_DRAIN);
    if (siege && balls_in_play() <= 1 && !queued) {
        siege = 0;
        music_play(SONG_NONE);
    }
}

/* ------------------------------------------------------------- transits */
/* Each path is three points, ridden in two legs of 16 frames. */
static const uint8_t path_x[4][3] = {
    { 21, 12, 12 }, { 131, 140, 140 }, { 46, 76, 104 }, { 104, 76, 46 }
};
static const uint8_t path_y[4][3] = {
    { 132, 104, 72 }, { 132, 104, 72 }, { 130, 122, 134 }, { 130, 122, 134 }
};
enum { PATH_WEST, PATH_EAST, PATH_LOOP_L, PATH_LOOP_R };

static void ride(Ball *b, uint8_t path)
{
    b->state = BALL_TRANSIT;
    b->path = path;
    b->timer = 0;
}

static void transit(Ball *b)
{
    uint8_t leg = b->timer >> 4, t = b->timer & 15, p = b->path;
    int16_t x0, y0;

    if (b->timer >= 32) {
        switch (p) {
        case PATH_WEST: place(b, 12, 72, 256, 0); break;
        case PATH_EAST: place(b, 140, 72, -256, 0); break;
        case PATH_LOOP_L: place(b, 104, 135, -64, 384); break;
        default: place(b, 46, 135, 64, 384); break;
        }
        return;
    }
    x0 = path_x[p][leg];
    y0 = path_y[p][leg];
    b->x = (uint16_t)(x0 * 16 + (path_x[p][leg + 1] - x0) * t) << 4;
    b->y = (uint16_t)(y0 * 16 + (path_y[p][leg + 1] - y0) * t) << 4;
    b->timer++;
}

/* ------------------------------------------------------------- sensors */
enum { SEN_NONE, SEN_IN_L, SEN_IN_R, SEN_OUT_L, SEN_OUT_R, SEN_SPIN,
       SEN_DUNGEON };

#define IN_BOX(x0, x1, y0, y1) (x >= (x0) && x <= (x1) && y >= (y0) && y <= (y1))

static void rollover(uint8_t sensor)
{
    switch (sensor) {
    case SEN_IN_L:
    case SEN_IN_R:
        add_score(2000);
        add_bonus(2);
        if (sensor == SEN_IN_R && !tilted) {
            spin_lit = SPIN_LIT_TIME;
            hud_message("WINDMILL LIT", 60);
        }
        sfx_play(SFX_TARGET);
        break;
    case SEN_OUT_L:
    case SEN_OUT_R:
        add_score(5000);
        add_bonus(1);
        if (ball_number == BALLS_PER_GAME && !extra_balls && locks && !siege &&
            !tilted) {
            release_locks();
            hud_message("LAST CHANCE!", 120);
            sfx_play(SFX_AWARD);
        }
        break;
    }
}

static void loop_shot(void)
{
    add_score(5000);
    add_bonus(1);
    if (!tilted) {
        if (bonus_x < 5)
            bonus_x++;
        if (!siege)
            lock_lit = 1;
    }
    sfx_play(SFX_STAIR);
    if (eb_loop_lit && !tilted) {
        eb_loop_lit = 0;
        extra_balls++;
        sfx_play(SFX_AWARD);
        hud_message("EXTRA BALL!", 120);
    }
}

static void sensors(Ball *b)
{
    uint8_t x = b->x >> 8, y = b->y >> 8, s = SEN_NONE;

    /* fallen out of the keep, past the upper flippers */
    if (y >= 116 && y < 124 && x < 146) {
        if (x < 76)
            place(b, 52, 148, 64, 64);
        else
            place(b, 100, 148, -64, 64);
        return;
    }
    if (y >= 251) {
        if (x >= 148) {                 /* rolled back down the shooter */
            place(b, 152, 246, 0, 0);
            b->state = BALL_PLUNGER;
        } else {
            drain(b);
        }
        return;
    }

    if (y >= KEEP_H) {
        /* stairs need some speed, or the ball just rolls back */
        if (y <= 142 && y >= 126 && b->vy < -96) {
            if (x >= 9 && x <= 30) {
                add_score(3000);
                add_bonus(1);
                sfx_play(SFX_STAIR);
                spins += (uint8_t)((-b->vy) >> 7);
                if (eb_stair_lit && !tilted) {
                    eb_stair_lit = 0;
                    extra_balls++;
                    sfx_play(SFX_AWARD);
                    hud_message("EXTRA BALL!", 120);
                }
                ride(b, PATH_WEST);
                return;
            }
            if (x >= 122 && x <= 143) {
                add_score(3000);
                add_bonus(1);
                sfx_play(SFX_STAIR);
                ride(b, PATH_EAST);
                return;
            }
        }
        if (y <= 137 && y >= 126 && b->vy < -96) {
            if (x >= 37 && x <= 55) {
                loop_shot();
                ride(b, PATH_LOOP_L);
                return;
            }
            if (x >= 97 && x <= 115) {
                loop_shot();
                ride(b, PATH_LOOP_R);
                return;
            }
        }
        if (IN_BOX(WELL_X - 4, WELL_X + 4, WELL_Y - 4, WELL_Y + 4) &&
            b->vx < 640 && b->vx > -640 && b->vy < 640 && b->vy > -640) {
            b->timer = 60;
            place(b, WELL_X, WELL_Y, 0, 0);
            b->state = BALL_WELL;
            add_score(5000);
            add_bonus(1);
            sfx_play(SFX_LOCK);
            if (locks && !siege && !tilted)
                start_siege();
            return;
        }
        if (IN_BOX(12, 30, 140, 150))
            s = SEN_SPIN;
        else if (IN_BOX(19, 33, 200, 207))
            s = SEN_IN_L;
        else if (IN_BOX(119, 133, 200, 207))
            s = SEN_IN_R;
        else if (IN_BOX(6, 16, 228, 238))
            s = SEN_OUT_L;
        else if (IN_BOX(136, 146, 228, 238))
            s = SEN_OUT_R;
    } else if (IN_BOX(DUNGEON_X - 6, DUNGEON_X + 6, DUNGEON_Y - 6,
                      DUNGEON_Y + 6)) {
        s = SEN_DUNGEON;
    }

    if (s == b->sensor)
        return;
    b->sensor = s;
    if (s == SEN_SPIN) {
        int16_t v = b->vy < 0 ? -b->vy : b->vy;
        spins += (uint8_t)(v >> 7);
    } else if (s == SEN_DUNGEON) {
        if (tilted || dungeon_wait)
            return;
        if (siege) {
            add_score(10000);
            sfx_play(SFX_LOCK);
            b->vx = -640;
            b->vy = 256;
        } else if (lock_lit) {
            lock_lit = 0;
            locks++;
            add_score(5000);
            add_bonus(2);
            sfx_play(SFX_LOCK);
            b->state = BALL_OFF;
            if (locks >= 3) {
                start_siege();
            } else {
                hud_message(locks == 1 ? "ONE IN CHAINS" : "TWO IN CHAINS",
                            120);
                if (!balls_in_play())
                    serve();
            }
        }
    } else if (s) {
        rollover(s);
    }
}

/* ------------------------------------------------------------- plunger */
static void plunger(Ball *b, uint8_t held)
{
    uint8_t pull = held & (KEY_DOWN | KEY_A);

    /* during a siege a returned ball is thrown straight back */
    if (siege) {
        b->state = BALL_LIVE;
        b->vy = -1100;
        sfx_play(SFX_LAUNCH);
        return;
    }
    if (pull) {
        if (plunger_charge < 48)
            plunger_charge++;
    } else if (plunger_charge) {
        b->state = BALL_LIVE;
        b->vy = -(int16_t)(980 + (uint16_t)plunger_charge * 4);
        plunger_charge = 0;
        sfx_play(SFX_LAUNCH);
    }
}

/* ------------------------------------------------------------- wards */
static void wards(uint8_t pressed, uint8_t held)
{
    static const uint8_t key[2] = { KEY_UP, KEY_B };
    uint8_t side, i;
    Ball *b;

    for (i = 0; i < MAX_BALLS; i++)
        balls[i].held = 0;

    for (side = 0; side < 2; side++) {
        if ((pressed & key[side]) && ward_lit[side] && !tilted) {
            ward_lit[side] = 0;
            ward_timer[side] = WARD_TIME;
            sfx_play(SFX_WARD);
        }
        if (!ward_timer[side])
            continue;
        if (!(held & key[side])) {
            ward_timer[side] = 0;
        } else {
            ward_timer[side]--;
        }
        for (i = 0, b = balls; i < MAX_BALLS; i++, b++) {
            int16_t dx, dy;

            if (b->state != BALL_LIVE)
                continue;
            dx = (int16_t)magnet_x[side] - (int16_t)(b->x >> 8);
            dy = (int16_t)magnet_y[side] - (int16_t)(b->y >> 8);
            if (dx < -14 || dx > 14 || dy < -18 || dy > 18)
                continue;
            if (ward_timer[side]) {
                b->held = 1;
                b->vx = dx << 5;
                b->vy = dy << 5;
            } else {                    /* let go: drop into the inlane */
                b->vx = 0;
                b->vy = 64;
            }
        }
    }
}

/* ------------------------------------------------------------- frame */
void rules_frame(uint8_t pressed, uint8_t held)
{
    uint8_t i;
    Ball *b;

    frame_count++;

    if (phase == PH_BONUS) {
        flip_held[0] = flip_held[1] = 0;
        if (!--phase_timer) {
            if (extra_balls) {
                extra_balls--;
                hud_message("SHOOT AGAIN", 90);
                new_ball();
            } else if (ball_number < BALLS_PER_GAME) {
                ball_number++;
                new_ball();
            } else {
                phase = PH_OVER;
                phase_timer = 180;
                if (score > high_score) {
                    high_score = score;
                    hud_message("A NEW CHAMPION!", 250);
                } else {
                    hud_message("THE KEEP IS LOST", 250);
                }
                music_play(SONG_OVER);
            }
        }
        lamps_update();
        return;
    }
    if (phase == PH_OVER) {
        if (phase_timer)
            phase_timer--;
        else if (!(frame_count & 127))
            hud_message("PRESS START", 64);
        flip_held[0] = flip_held[1] = 0;
        return;
    }

    flip_held[0] = !tilted && (held & KEY_LEFT);
    flip_held[1] = !tilted && (held & KEY_A);
    if (!tilted && ((pressed & KEY_LEFT) || (pressed & KEY_A)))
        sfx_play(SFX_FLIP);

    if (tilt_meter)
        tilt_meter--;
    if (dungeon_wait)
        dungeon_wait--;

    wards(pressed, held);

    for (i = 0, b = balls; i < MAX_BALLS; i++, b++) {
        switch (b->state) {
        case BALL_PLUNGER:
            plunger(b, held);
            break;
        case BALL_LIVE:
            sensors(b);
            break;
        case BALL_TRANSIT:
            transit(b);
            break;
        case BALL_WELL:
            if (!--b->timer) {
                place(b, WELL_X, WELL_Y + 7, (frame_count & 1) ? 96 : -96, 64);
                sfx_play(SFX_LAUNCH);
            }
            break;
        }
    }

    /* balls leaving the Dungeon, one at a time */
    if (queued && !--queue_timer) {
        b = free_ball();
        if (b) {
            place(b, DUNGEON_X - 9, DUNGEON_Y + 6, -512, 192);
            dungeon_wait = 90;
            queued--;
            sfx_play(SFX_LAUNCH);
        }
        queue_timer = 40;
    }

    for (i = 0; i < 4; i++)
        if (bank_timer[i] && !--bank_timer[i])
            reset_bank(i);

    if (spin_lit)
        spin_lit--;
    if (spins && !(frame_count & 3)) {
        spins--;
        add_score(spin_lit ? 2500 : 100);
        sfx_play(SFX_SPIN);
        mill_phase ^= 1;
        if (mill_phase)
            vq_tile(lamp_tx[LAMP_WIND], lamp_ty[LAMP_WIND], TILE_MILL1,
                    ATTR_MILL1);
        else
            vq_tile(lamp_tx[LAMP_WIND], lamp_ty[LAMP_WIND], TILE_MILL0,
                    ATTR_MILL0);
    }

    if (siege && !queued && balls_in_play() <= 1) {
        siege = 0;
        music_play(SONG_NONE);
    }
    if (!queued && !balls_in_play())
        end_of_ball();

    lamps_update();
}
