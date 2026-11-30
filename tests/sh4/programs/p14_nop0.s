! A JMP whose delay slot is the undocumented word 0x0000, which the SH-4 executes as a NOP
! (Flycast: "nop0"). Seaman's startup dispatcher ends this way at 0x0c0101d2; treating the word as
! illegal stopped the game on its first frame. Returns r0 = 5 + 37 = 42.
! Small enough to encode by hand; the encodings are given so the .bin can be checked without the
! toolchain container. Linked at -Ttext=0x8c050000 -e 0x8c050000: the JMP reaches its target
! through the function table by address, so it must not share a base with the other programs.
	.text
	.global _nop0
_nop0:
	mov.l	.Ltgt,r3	! d301
	mov	#5,r0		! e005
	jmp	@r3		! 432b
	.word	0x0000		! the slot
	.align 2
.Ltgt:	.long	_nop0_tail	! 0x8c05000c
	.global _nop0_tail
_nop0_tail:
	add	#37,r0		! 7025
	rts			! 000b
	nop			! 0009
