/* Raven Keep: video, input and the main loop. */
#include "game.h"

#define HUD_Y 136
#define VQ_SIZE 48              /* power of two is not required */
#define VQ_PER_FRAME 6

enum screen { SCREEN_TITLE, SCREEN_PLAY, SCREEN_PAUSE };

/* ------------------------------------------------------------- video queue */
typedef struct {
    uint16_t addr;
    uint8_t tile, attr, has_tile;
} Write;

static Write vq[VQ_SIZE];
static uint8_t vq_head, vq_tail;

static void vq_push(uint8_t tx, uint8_t ty, uint8_t tile, uint8_t attr,
                    uint8_t has_tile)
{
    uint8_t next = vq_head + 1 == VQ_SIZE ? 0 : vq_head + 1;
    Write *w = &vq[vq_head];

    if (next == vq_tail)
        return;
    w->addr = BG_MAP + ((uint16_t)ty << 5) + tx;
    w->tile = tile;
    w->attr = attr;
    w->has_tile = has_tile;
    vq_head = next;
}

void vq_tile(uint8_t tx, uint8_t ty, uint8_t tile, uint8_t attr)
{
    vq_push(tx, ty, tile, attr, 1);
}

void vq_attr(uint8_t tx, uint8_t ty, uint8_t attr)
{
    vq_push(tx, ty, 0, attr, 0);
}

static void vq_flush(uint8_t limit)
{
    while (limit-- && vq_tail != vq_head) {
        Write *w = &vq[vq_tail];
        uint8_t *p = (uint8_t *)w->addr;

        /* VRAM is closed outside vblank; leave the rest for next frame */
        if ((LCDC & 0x80) && (uint8_t)(LY - 144) >= 8)
            return;

        if (w->has_tile) {
            VBK = 0;
            *p = w->tile;
        }
        VBK = 1;
        *p = w->attr;
        VBK = 0;
        vq_tail = vq_tail + 1 == VQ_SIZE ? 0 : vq_tail + 1;
    }
}

/* ------------------------------------------------------------- HUD */
static uint8_t hud[20];
static uint8_t message_time, hud_dirty;

static uint8_t glyph(char c)
{
    static const char extra[] = "!?-+.,:";
    uint8_t i;

    if (c >= 'A' && c <= 'Z')
        return 1 + (c - 'A');
    if (c >= '0' && c <= '9')
        return 27 + (c - '0');
    for (i = 0; extra[i]; i++)
        if (c == extra[i])
            return 37 + i;
    return 0;
}

static void text_at(uint8_t *row, uint8_t col, const char *s)
{
    while (*s && col < 20)
        row[col++] = glyph(*s++);
}

/* Right-aligned decimal ending at column end-1, without division. */
static void number_at(uint8_t *row, uint8_t end, uint32_t v)
{
    static const uint32_t pow10[8] = {
        10000000, 1000000, 100000, 10000, 1000, 100, 10, 1
    };
    uint8_t i, d, started = 0;

    for (i = 0; i < 8; i++) {
        d = 0;
        while (v >= pow10[i]) {
            v -= pow10[i];
            d++;
        }
        if (d || i == 7)
            started = 1;
        row[end - 8 + i] = started ? 27 + d : 0;
    }
}

void hud_message(const char *s, uint8_t frames)
{
    uint8_t len = 0, i;

    while (s[len])
        len++;
    for (i = 0; i < 20; i++)
        hud[i] = 0;
    text_at(hud, (20 - len) >> 1, s);
    message_time = frames;
    hud_dirty = 1;
}

static void hud_status(void)
{
    static uint32_t shown_score;
    static uint8_t shown_ball, shown_x, stale;
    uint8_t i;

    if (message_time) {
        message_time--;
        stale = 1;
        return;
    }
    if (!stale && score == shown_score && ball_number == shown_ball &&
        bonus_x == shown_x)
        return;
    stale = 0;
    shown_score = score;
    shown_ball = ball_number;
    shown_x = bonus_x;
    for (i = 0; i < 20; i++)
        hud[i] = 0;
    number_at(hud, 9, score);
    text_at(hud, 11, "BALL");
    hud[15] = 27 + ball_number;
    text_at(hud, 17, "X");
    hud[18] = 27 + bonus_x;
    hud_dirty = 1;
}

static void hud_copy(uint16_t addr)
{
    uint8_t i, *p = (uint8_t *)addr;

    if (!hud_dirty)
        return;
    hud_dirty = 0;
    for (i = 0; i < 20; i++)
        p[i] = hud[i];
}

/* ------------------------------------------------------------- setup */
/* not static: the tests hook this, the one point where the game is idle */
void wait_vblank(void)
{
    vbl_flag = 0;
    do {
        __asm__("halt");
        __asm__("nop");
    } while (!vbl_flag);
}

static void lcd_off(void)
{
    if (LCDC & 0x80) {
        while (LY != 144)       /* polled: interrupts may still be off */
            ;
        LCDC = 0;
    }
}

static void gfx_copy(uint16_t src, uint16_t dst, uint16_t len, uint8_t vbank)
{
    VBK = vbank;
    copy_src = src;
    copy_dst = dst;
    copy_len = len;
    copy_bank(BANK_GFX);
    VBK = 0;
}

static void load_palettes(void)
{
    const uint8_t *p = (const uint8_t *)bg_palettes;
    uint8_t i;

    BCPS = 0x80;
    for (i = 0; i < 64; i++)
        BCPD = p[i];
    p = (const uint8_t *)obj_palettes;
    OCPS = 0x80;
    for (i = 0; i < 32; i++)
        OCPD = p[i];
}

static void clear_sprites(void)
{
    uint8_t i;

    for (i = 0; i < 160; i++)
        SHADOW_OAM[i] = 0;
}

/* Tiles 0..255 of each VRAM bank are addressed from 0x9000 (signed mode), so
 * the sprites at 0x8000 stay clear of the background. */
static void load_tiles(uint16_t src, uint16_t len, uint8_t vbank)
{
    uint16_t first = len > 0x800 ? 0x800 : len;

    gfx_copy(src, 0x9000, first, vbank);
    if (len > 0x800)
        gfx_copy(src + 0x800, 0x8800, len - 0x800, vbank);
}

static void screen_on(uint8_t window)
{
    /* LCD on, window map 0x9C00, 8x16 sprites, background on */
    LCDC = window ? 0xE7 : 0x87;
}

static void show_title(void)
{
    uint8_t row[20], i;
    uint16_t a;

    lcd_off();
    clear_sprites();
    oam_dma();
    load_tiles(GFX_BG_TILES0, GFX_BG_TILES0_LEN, 0);
    /* title tiles follow the font, which occupies the first 44 tiles */
    {
        uint16_t room = 0x800 - 44 * 16;
        uint16_t first = GFX_TITLE_TILES_LEN > room ? room
                                                    : GFX_TITLE_TILES_LEN;
        gfx_copy(GFX_TITLE_TILES, 0x9000 + 44 * 16, first, 0);
        if (GFX_TITLE_TILES_LEN > room)
            gfx_copy(GFX_TITLE_TILES + room, 0x8800,
                     GFX_TITLE_TILES_LEN - room, 0);
    }
    gfx_copy(GFX_TITLE_MAP, BG_MAP, GFX_TITLE_MAP_LEN, 0);
    gfx_copy(GFX_TITLE_ATTR, BG_MAP, GFX_TITLE_ATTR_LEN, 1);
    if (high_score) {
        for (i = 0; i < 20; i++)
            row[i] = 0;
        text_at(row, 3, "BEST");
        number_at(row, 17, high_score);
        for (i = 0, a = BG_MAP + 17 * 32; i < 20; i++, a++) {
            *(uint8_t *)a = row[i];
            VBK = 1;
            *(uint8_t *)a = P_HUD;
            VBK = 0;
        }
    }
    SCY = 0;
    screen_on(0);
    music_play(SONG_TITLE);
}

static void show_table(void)
{
    uint8_t i;

    lcd_off();
    load_tiles(GFX_BG_TILES0, GFX_BG_TILES0_LEN, 0);
    load_tiles(GFX_BG_TILES1, GFX_BG_TILES1_LEN, 1);
    gfx_copy(GFX_MAP, BG_MAP, GFX_MAP_LEN, 0);
    gfx_copy(GFX_ATTR, BG_MAP, GFX_ATTR_LEN, 1);
    for (i = 0; i < 32; i++) {
        ((uint8_t *)WIN_MAP)[i] = 0;
        VBK = 1;
        ((uint8_t *)WIN_MAP)[i] = P_HUD;
        VBK = 0;
    }
    WY = HUD_Y;
    WX = 7;
    vq_head = vq_tail = 0;
}

/* ------------------------------------------------------------- sprites */
#define SPR_BALL 0
#define SPR_SPARK 2
#define SPR_FLIP 4

static uint8_t oam_used;

static void sprite(uint8_t x, uint8_t y, uint8_t tile, uint8_t attr)
{
    uint8_t *o = SHADOW_OAM + ((uint16_t)oam_used << 2);

    o[0] = y + 16;
    o[1] = x + 8;
    o[2] = tile;
    o[3] = attr;
    oam_used++;
}

static uint8_t camera;

static void draw_sprites(void)
{
    uint8_t i, side, level, s, used_before = oam_used;
    int16_t y;
    Ball *b;
    static uint8_t tick;

    tick++;
    oam_used = 0;
    for (i = 0, b = balls; i < MAX_BALLS; i++, b++) {
        if (b->state == BALL_OFF || b->state == BALL_QUEUED)
            continue;
        if (b->state == BALL_WELL && (tick & 4))
            continue;
        y = (int16_t)(b->y >> 8) - camera - 3;
        if (b->state == BALL_PLUNGER)
            y += plunger_charge >> 4;
        if (y > -16 && y < HUD_Y - 5)
            sprite((uint8_t)(b->x >> 8) - 3, (uint8_t)y, SPR_BALL, 0x00);
    }
    for (side = 0; side < 2; side++) {      /* wards in action */
        if (ward_timer[side] && (tick & 2)) {
            y = (int16_t)magnet_y[side] - camera - 4;
            if (y > -16 && y < HUD_Y - 7)
                sprite(magnet_x[side] - 4, (uint8_t)y, SPR_SPARK, 0x02);
        }
    }
    for (level = 0; level < 2; level++) {
        for (side = 0; side < 2; side++) {
            uint8_t p = (level << 1) + side, f = flip_pos[side];
            uint8_t px = pivot_x[p], tile = SPR_FLIP + f * 6;

            y = (int16_t)pivot_y[p] + fl_top[f] - camera;
            if (y <= -16 || y >= HUD_Y - 4)
                continue;
            for (s = 0; s < 3; s++, tile += 2) {
                if (side)
                    sprite(px - 5 - (s << 3), (uint8_t)y, tile, 0x21);
                else
                    sprite(px - 3 + (s << 3), (uint8_t)y, tile, 0x01);
            }
        }
    }
    for (i = oam_used; i < used_before; i++)
        SHADOW_OAM[(uint16_t)i << 2] = 0;
}

/* Follow the lowest ball, since that is the one in danger. */
static void follow_camera(void)
{
    uint8_t i, lowest = 0, target;
    Ball *b;

    for (i = 0, b = balls; i < MAX_BALLS; i++, b++) {
        if (b->state != BALL_OFF && (uint8_t)(b->y >> 8) > lowest)
            lowest = b->y >> 8;
    }
    if (!lowest)
        return;
    target = lowest >= KEEP_H + 4 ? 256 - HUD_Y : 0;
    if (camera + 8 < target)
        camera += 8;
    else if (camera > target + 8)
        camera -= 8;
    else
        camera = target;
}

/* ------------------------------------------------------------- input */
static uint8_t read_keys(void)
{
    uint8_t keys;

    P1 = 0x20;
    keys = P1;
    keys = P1;
    keys = ~keys & 0x0F;                /* right left up down */
    P1 = 0x10;
    keys |= (uint8_t)(~P1 & 0x0F) << 4;
    keys = keys;
    P1 = 0x30;
    return keys;
}

/* ------------------------------------------------------------- save RAM */
#define SRAM ((volatile uint8_t *)0xA000)

static void load_high_score(void)
{
    uint8_t i, sum = 0;
    uint8_t *p = (uint8_t *)&high_score;

    *(volatile uint8_t *)0x0000 = 0x0A;
    for (i = 0; i < 4; i++) {
        p[i] = SRAM[2 + i];
        sum += p[i];
    }
    if (SRAM[0] != 'R' || SRAM[1] != 'K' || SRAM[6] != (uint8_t)~sum)
        high_score = 0;
    *(volatile uint8_t *)0x0000 = 0x00;
}

static void save_high_score(void)
{
    uint8_t i, sum = 0;
    uint8_t *p = (uint8_t *)&high_score;

    *(volatile uint8_t *)0x0000 = 0x0A;
    SRAM[0] = 'R';
    SRAM[1] = 'K';
    for (i = 0; i < 4; i++) {
        SRAM[2 + i] = p[i];
        sum += p[i];
    }
    SRAM[6] = ~sum;
    *(volatile uint8_t *)0x0000 = 0x00;
}

/* ------------------------------------------------------------- main */
void main(void)
{
    uint8_t keys = 0, last = 0, pressed, screen = SCREEN_TITLE, saved = 0;

    if (boot_a != 0x11) {               /* this cartridge needs a GBC */
        for (;;)
            __asm__("halt");
    }
    lcd_off();
    double_speed();
    load_palettes();
    clear_sprites();
    gfx_copy(GFX_SPRITES, 0x8000, GFX_SPRITES_LEN, 0);
    sound_init();
    load_high_score();
    IF_REG = 0;
    IE_REG = 0x01;
    __asm__("ei");
    show_title();

    for (;;) {
        wait_vblank();
        if (screen != SCREEN_TITLE) {
            oam_dma();
            SCY = camera;
            hud_copy(WIN_MAP);
            vq_flush(VQ_PER_FRAME);
        }
        sound_frame();

        last = keys;
        keys = read_keys();
        pressed = keys & ~last;

        switch (screen) {
        case SCREEN_TITLE:
            if (pressed & (KEY_START | KEY_A)) {
                show_table();
                camera = 256 - HUD_Y;
                message_time = 0;
                rules_new_game();
                saved = 0;
                /* draw the opening state while the screen is still off */
                vq_flush(VQ_SIZE);
                hud_copy(WIN_MAP);
                draw_sprites();
                oam_dma();
                SCY = camera;
                music_play(SONG_START);
                screen_on(1);
                screen = SCREEN_PLAY;
            }
            break;
        case SCREEN_PLAY:
            if (rules_game_over()) {
                if (!saved) {
                    save_high_score();
                    saved = 1;
                }
                if (pressed & (KEY_START | KEY_A)) {
                    show_title();
                    screen = SCREEN_TITLE;
                    break;
                }
            } else if (pressed & KEY_START) {
                screen = SCREEN_PAUSE;
                hud_message("PAUSED", 1);
                break;
            }
            if (pressed & KEY_SELECT)
                rules_nudge();
            rules_frame(pressed, keys);
            physics_frame();
            follow_camera();
            draw_sprites();
            hud_status();
            break;
        case SCREEN_PAUSE:
            if (pressed & KEY_START) {
                screen = SCREEN_PLAY;
                message_time = 1;
            }
            break;
        }
    }
}
