; Minimal startup code for Raven Keep (Game Boy Color, MBC5).
; Everything that switches ROM banks lives here, so it is always in bank 0.
; Program code and constants fill banks 0-1; bank 1 is restored after reads.

	.module crt0
	.globl	_main
	.globl	l__INITIALIZER
	.globl	s__INITIALIZED
	.globl	s__INITIALIZER

	.area	_HEADER (ABS)

	.org	0x0040			; vblank
	jp	isr_vblank
	.org	0x0048
	reti
	.org	0x0050
	reti
	.org	0x0058
	reti
	.org	0x0060
	reti

	.org	0x0100
	nop
	jp	init

	.org	0x0150
init:
	di
	ld	e, a			; 0x11 on a Game Boy Color
	ld	sp, #0xE000
	ld	hl, #0xC000		; clear work RAM
	ld	bc, #0x1F00
1$:
	xor	a
	ld	(hl+), a
	dec	bc
	ld	a, b
	or	c
	jr	nz, 1$
	ld	a, e
	ld	(_boot_a), a

	ld	hl, #dma_code		; OAM DMA routine must run from HRAM
	ld	c, #0x80
	ld	b, #(dma_end - dma_code)
2$:
	ld	a, (hl+)
	ldh	(c), a
	inc	c
	dec	b
	jr	nz, 2$

	ld	bc, #l__INITIALIZER	; initialised globals
	ld	hl, #s__INITIALIZER
	ld	de, #s__INITIALIZED
3$:
	ld	a, b
	or	c
	jr	z, 4$
	ld	a, (hl+)
	ld	(de), a
	inc	de
	dec	bc
	jr	3$
4$:
	call	_main
5$:
	halt
	jr	5$

dma_code:
	ld	a, #0xC0		; shadow OAM is at 0xC000
	ldh	(0x46), a
	ld	a, #40
6$:
	dec	a
	jr	nz, 6$
	ret
dma_end:

isr_vblank:
	push	af
	ld	a, #1
	ld	(_vbl_flag), a
	pop	af
	reti

	.area	_CODE

; uint8_t peek_bank(uint8_t bank, uint16_t addr)   bank in A, addr in DE
_peek_bank::
	ld	(0x2000), a
	ld	a, (de)
	ld	e, a
	ld	a, #1
	ld	(0x2000), a
	ld	a, e
	ret

; uint8_t map_at(uint8_t x, uint8_t y)   x in A, y in E
; The collision map is banks 2-5, 64 rows each, 256 bytes a row.
_map_at::
	ld	c, a
	ld	a, e
	rlca
	rlca
	and	#3
	add	#2
	ld	(0x2000), a
	ld	a, e
	and	#0x3F
	or	#0x40
	ld	d, a
	ld	e, c
	ld	a, (de)
	ld	c, a
	ld	a, #1
	ld	(0x2000), a
	ld	a, c
	ret

; void copy_bank(uint8_t bank)   copies copy_len bytes copy_src -> copy_dst
_copy_bank::
	ld	(0x2000), a
	ld	a, (_copy_src)
	ld	l, a
	ld	a, (_copy_src + 1)
	ld	h, a
	ld	a, (_copy_dst)
	ld	e, a
	ld	a, (_copy_dst + 1)
	ld	d, a
	ld	a, (_copy_len)
	ld	c, a
	ld	a, (_copy_len + 1)
	ld	b, a
1$:
	ld	a, b
	or	c
	jr	z, 2$
	ld	a, (hl+)
	ld	(de), a
	inc	de
	dec	bc
	jr	1$
2$:
	ld	a, #1
	ld	(0x2000), a
	ret

_oam_dma::
	jp	0xFF80

; switch the CPU to double speed
_double_speed::
	ldh	a, (0x4D)
	and	#0x80
	ret	nz
	xor	a
	ldh	(0x0F), a
	ldh	(0xFF), a
	ld	a, #0x30
	ldh	(0x00), a
	ld	a, #0x01
	ldh	(0x4D), a
	stop
	.db	0
	ret

	.area	_INITIALIZER
	.area	_GSINIT
	.area	_GSFINAL

	.area	_DATA
_vbl_flag::	.ds 1
_boot_a::	.ds 1
_copy_src::	.ds 2
_copy_dst::	.ds 2
_copy_len::	.ds 2

	.area	_INITIALIZED
	.area	_BSEG
	.area	_BSS
	.area	_HEAP
