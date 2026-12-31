/* Game Boy Color registers used by Raven Keep. */
#pragma once
#include <stdint.h>

__sfr __at(0xFF00) P1;
__sfr __at(0xFF0F) IF_REG;
__sfr __at(0xFF10) NR10;
__sfr __at(0xFF11) NR11;
__sfr __at(0xFF12) NR12;
__sfr __at(0xFF13) NR13;
__sfr __at(0xFF14) NR14;
__sfr __at(0xFF16) NR21;
__sfr __at(0xFF17) NR22;
__sfr __at(0xFF18) NR23;
__sfr __at(0xFF19) NR24;
__sfr __at(0xFF1A) NR30;
__sfr __at(0xFF1B) NR31;
__sfr __at(0xFF1C) NR32;
__sfr __at(0xFF1D) NR33;
__sfr __at(0xFF1E) NR34;
__sfr __at(0xFF20) NR41;
__sfr __at(0xFF21) NR42;
__sfr __at(0xFF22) NR43;
__sfr __at(0xFF23) NR44;
__sfr __at(0xFF24) NR50;
__sfr __at(0xFF25) NR51;
__sfr __at(0xFF26) NR52;
__sfr __at(0xFF40) LCDC;
__sfr __at(0xFF42) SCY;
__sfr __at(0xFF43) SCX;
__sfr __at(0xFF44) LY;
__sfr __at(0xFF4A) WY;
__sfr __at(0xFF4B) WX;
__sfr __at(0xFF4F) VBK;
__sfr __at(0xFF68) BCPS;
__sfr __at(0xFF69) BCPD;
__sfr __at(0xFF6A) OCPS;
__sfr __at(0xFF6B) OCPD;
__sfr __at(0xFFFF) IE_REG;

#define SHADOW_OAM ((uint8_t *)0xC000)
#define VRAM ((uint8_t *)0x8000)
#define BG_MAP 0x9800u
#define WIN_MAP 0x9C00u

/* routines in crt0.s (always in ROM bank 0) */
extern volatile uint8_t vbl_flag;
extern uint8_t boot_a;
extern uint16_t copy_src, copy_dst, copy_len;
uint8_t peek_bank(uint8_t bank, uint16_t addr);
uint8_t map_at(uint8_t x, uint8_t y);
void copy_bank(uint8_t bank);
void oam_dma(void);
void double_speed(void);

/* banks 2..5 hold the collision map, see map_at in crt0.s */
#define BANK_FLIP 6     /* 6..7: flipper fields */
#define BANK_GFX 8
