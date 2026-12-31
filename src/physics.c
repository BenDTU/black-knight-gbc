/* Ball physics: fixed point, four substeps a frame.
 *
 * Walls come from a per-pixel map baked on the host: each entry says whether a
 * ball centred on that pixel overlaps a wall, and if so which way to push it.
 * Flippers use the same idea, one small map per flipper angle.
 */
#include "game.h"

#define GRAVITY 14
#define VMAX 1280
#define SUBSTEPS 4

/* restitution in sixteenths */
#define E_WALL 6
#define E_RUBBER 11
#define E_FLIPPER 4
#define FLIPPER_SPEED 56    /* surface speed per pixel along the flipper */

#define MAT_WALL 0
#define MAT_RUBBER 1
#define MAT_SLING 2
#define MAT_GATE 3

Ball balls[MAX_BALLS];
uint8_t flip_pos[2], flip_rising[2], flip_held[2];
uint8_t target_up[12];

static const uint16_t frame_addr[5] = {
    0x4000u, 0x4000u + FL_W * FL_H * 2, 0x4000u + FL_W * FL_H * 4,
    0x4000u + FL_W * FL_H * 6, 0x4000u + FL_W * FL_H * 8
};

/* Look up the field of one flipper; returns direction+1 and sets *reach. */
static uint8_t flipper_at(uint8_t side, uint8_t x, uint8_t y, uint8_t *reach)
{
    uint8_t pivot = (y < KEEP_H ? 0 : 2) + side;
    int16_t dx, dy;
    uint8_t frame, bank, n;
    uint16_t addr;

    dy = (int16_t)y - pivot_y[pivot] + FL_OY;
    if (dy < 0 || dy >= FL_H)
        return 0;
    if (side)
        dx = (int16_t)pivot_x[pivot] - 1 - x + FL_OX;
    else
        dx = (int16_t)x - pivot_x[pivot] + FL_OX;
    if (dx < 0 || dx >= FL_W)
        return 0;

    frame = flip_pos[side];
    bank = BANK_FLIP;
    if (frame >= 5) {
        bank++;
        frame -= 5;
    }
    addr = frame_addr[frame]
         + ((((uint16_t)dy << 5) + ((uint16_t)dy << 3) + dx) << 1);  /* FL_W 40 */
    n = peek_bank(bank, addr);
    if (!n)
        return 0;
    if (reach)
        *reach = peek_bank(bank, addr + 1);
    if (side) {                         /* mirror the direction */
        n--;
        n = (n <= NDIR / 2) ? NDIR / 2 - n : NDIR + NDIR / 2 - n;
        n++;
    }
    return n;
}

/* Reflect the ball off a surface with normal n that moves at speed vs along
 * that normal. Returns the closing speed (0 if the ball was leaving). */
static int16_t bounce(Ball *b, uint8_t n, uint8_t e, int16_t vs, int16_t kick)
{
    int8_t nx = dir_x[n], ny = dir_y[n];
    int16_t vn = (int16_t)((b->vx >> 2) * nx + (b->vy >> 2) * ny) >> 4;
    int16_t closing = vs - vn, j;

    if (closing <= 0)
        return 0;
    j = closing;
    if (closing > 110)                  /* no bounce when nearly at rest */
        j += (int16_t)((closing >> 1) * e) >> 3;
    j += kick;
    b->vx += (int16_t)((j >> 3) * nx) >> 3;
    b->vy += (int16_t)((j >> 3) * ny) >> 3;
    return closing;
}

static void push(Ball *b, uint8_t n)
{
    b->x += (int16_t)dir_x[n] << 1;     /* half a pixel */
    b->y += (int16_t)dir_y[n] << 1;
}

static void clamp_speed(Ball *b)
{
    if (b->vx > VMAX) b->vx = VMAX;
    else if (b->vx < -VMAX) b->vx = -VMAX;
    if (b->vy > VMAX) b->vy = VMAX;
    else if (b->vy < -VMAX) b->vy = -VMAX;
}

static void collide_walls(Ball *b)
{
    uint8_t c, mat, n, i;

    c = map_at(b->x >> 8, b->y >> 8);
    if (!c)
        return;
    mat = c >> 6;
    n = (c & 63) - 1;
    /* the gate only stops balls travelling into it from the playfield */
    if (mat == MAT_GATE && (b->vx <= 0 || dir_x[n] > 0))
        return;

    if (mat == MAT_SLING) {
        if (bounce(b, n, E_RUBBER, 0, 0) > 200) {
            b->vx += (int16_t)dir_x[n] * 7;
            b->vy += (int16_t)dir_y[n] * 7;
            rules_sling_hit();
        }
    } else {
        bounce(b, n, mat == MAT_RUBBER ? E_RUBBER : E_WALL, 0, 0);
    }
    for (i = 0; i < 5; i++) {
        push(b, n);
        c = map_at(b->x >> 8, b->y >> 8);
        if (!c)
            break;
        n = (c & 63) - 1;
    }
}

static void collide_flippers(Ball *b)
{
    uint8_t side, n, r, i;
    uint8_t x = b->x >> 8, y = b->y >> 8;

    /* nothing to do away from the two pairs of pivots */
    if ((uint8_t)(x - 45) >= 62 ||
        ((uint8_t)(y - 83) >= FL_H && y < 237 - FL_OY))
        return;
    for (side = 0; side < 2; side++) {
        n = flipper_at(side, b->x >> 8, b->y >> 8, &r);
        if (!n)
            continue;
        n--;
        bounce(b, n, E_FLIPPER,
               flip_rising[side] ? (int16_t)r * FLIPPER_SPEED : 0, 0);
        for (i = 0; i < 8; i++) {
            push(b, n);
            if (!flipper_at(side, b->x >> 8, b->y >> 8, 0))
                break;
        }
    }
}

/* Index into a size x size table of directions, or 0 when out of reach. */
static uint8_t circle_hit(const uint8_t *table, uint8_t half, int16_t dx,
                          int16_t dy)
{
    dx += half;
    dy += half;
    if ((uint16_t)dx >= (uint16_t)(half << 1) ||
        (uint16_t)dy >= (uint16_t)(half << 1))
        return 0;
    return table[(uint16_t)dy * (half << 1) + dx];
}

static void collide_bank(Ball *b, uint8_t bank, uint8_t x, uint8_t y)
{
    uint8_t i = (bank << 1) + bank, k, c;

    for (k = 0; k < 3; k++, i++) {
        if (!target_up[i])
            continue;
        c = circle_hit(circ_target, 8,
                       (int16_t)x - ((target_tx[i] << 3) + 4),
                       (int16_t)y - ((target_ty[i] << 3) + 4));
        if (c) {
            c--;
            if (bounce(b, c, E_RUBBER, 0, 0) > 60)
                rules_target_hit(i);
            push(b, c);
        }
    }
}

static void collide_objects(Ball *b)
{
    uint8_t x = b->x >> 8, y = b->y >> 8;
    uint8_t bank, c;

    for (bank = 0; bank < 4; bank++)
        if ((uint8_t)(x - bank_x[bank]) < bank_w[bank] &&
            (uint8_t)(y - bank_y[bank]) < bank_h[bank])
            collide_bank(b, bank, x, y);

    if ((uint8_t)(x - (BUMPER_X - 12)) < 24 &&
        (uint8_t)(y - (BUMPER_Y - 12)) < 24) {
        c = circle_hit(circ_bumper, 12, (int16_t)x - BUMPER_X,
                       (int16_t)y - BUMPER_Y);
        if (c) {
            c--;
            bounce(b, c, E_WALL, 0, 0);
            b->vx += (int16_t)dir_x[c] * 8;
            b->vy += (int16_t)dir_y[c] * 8;
            push(b, c);
            push(b, c);
            rules_bumper_hit();
        }
    }
}

static void collide_balls(Ball *a, Ball *b)
{
    int16_t dx = (int16_t)(a->x >> 8) - (int16_t)(b->x >> 8);
    int16_t dy = (int16_t)(a->y >> 8) - (int16_t)(b->y >> 8);
    int16_t rvn, ix, iy;
    uint8_t c = circle_hit(circ_ball, 8, dx, dy);
    int8_t nx, ny;

    if (!c)
        return;
    c--;
    nx = dir_x[c];
    ny = dir_y[c];
    rvn = (int16_t)(((a->vx - b->vx) >> 3) * nx + ((a->vy - b->vy) >> 3) * ny) >> 3;
    if (rvn < 0) {                      /* equal masses swap normal speed */
        ix = (int16_t)((rvn >> 3) * nx) >> 3;
        iy = (int16_t)((rvn >> 3) * ny) >> 3;
        a->vx -= ix;
        a->vy -= iy;
        b->vx += ix;
        b->vy += iy;
    }
    push(a, c);
    b->x -= (int16_t)nx << 1;
    b->y -= (int16_t)ny << 1;
}

static void step_flippers(void)
{
    uint8_t side;

    for (side = 0; side < 2; side++) {
        flip_rising[side] = 0;
        if (flip_held[side]) {
            if (flip_pos[side] < FL_FRAMES - 1) {
                flip_pos[side]++;
                flip_rising[side] = 1;
            }
        } else if (flip_pos[side]) {
            flip_pos[side]--;
        }
    }
}

static void collide_pair(Ball *a, Ball *b)
{
    if (a->state == BALL_LIVE && b->state == BALL_LIVE &&
        (uint8_t)((uint8_t)(a->y >> 8) - (uint8_t)(b->y >> 8) + 8) < 16)
        collide_balls(a, b);
}

/* A slow ball moves less than a pixel in half a frame, so two steps do. */
#define SLOW 400

void physics_frame(void)
{
    uint8_t i, s;
    uint8_t fast[MAX_BALLS];
    Ball *b;

    for (i = 0, b = balls; i < MAX_BALLS; i++, b++) {
        if (b->state != BALL_LIVE)
            continue;
        if (!b->held) {
            b->vy += GRAVITY;
            clamp_speed(b);
        }
        fast[i] = b->vx > SLOW || b->vx < -SLOW ||
                  b->vy > SLOW || b->vy < -SLOW;
    }

    for (s = 0; s < SUBSTEPS; s++) {
        /* flippers move on two of the substeps; "rising" lasts for both */
        if (!(s & 1))
            step_flippers();
        for (i = 0, b = balls; i < MAX_BALLS; i++, b++) {
            if (b->state != BALL_LIVE)
                continue;
            if (fast[i]) {
                b->x += b->vx >> 2;
                b->y += b->vy >> 2;
            } else if (s & 1) {
                b->x += b->vx >> 1;
                b->y += b->vy >> 1;
            } else {
                continue;
            }
            collide_walls(b);
            collide_objects(b);
            collide_flippers(b);
        }
        if (s & 1) {
            collide_pair(&balls[0], &balls[1]);
            collide_pair(&balls[0], &balls[2]);
            collide_pair(&balls[1], &balls[2]);
        }
    }

    for (i = 0, b = balls; i < MAX_BALLS; i++, b++)
        if (b->state == BALL_LIVE)
            clamp_speed(b);
}
