! A function with a second block, so its resume entry has a label inside the body. Re-entered at
! that label with an interrupt due, the poll at the top of the resume entry must report the label as
! the interrupted pc, not the function's entry: Seaman's scheduler saves that pc as a task's resume
! point and later switches back to it with RTE, and resuming at the entry re-ran the prologue over a
! live frame (a return address overwritten, the game jumping into the boot ROM).
! Returns r0 + 3 from the entry, r0 + 2 from the label.
! Hand-encoded (the words are beside each line). Linked at -Ttext=0x8c060000 -e 0x8c060000, a base
! no other program uses, because resume_at finds the function through the table by address.
	.text
	.global _resume_fn
_resume_fn:
	mov	#1,r1		! e101
	bra	.Lbody		! a001
	add	r1,r0		! 301c  (delay slot)
	nop			! 0009  (never reached)
.Lbody:	add	#2,r0		! 7002
	rts			! 000b
	nop			! 0009
