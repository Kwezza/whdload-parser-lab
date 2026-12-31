; vbcc aos68k stack ABI. Read only bytes, including on odd addresses.
; C supplies 1 <= n <= 32 and n <= length <= 1024. d1 counts remaining
; legal displacements. No word index exceeds 1023 or goes negative.
        section code,code
        xdef    _whdf_contains68k
_whdf_contains68k:
        movem.l d2-d4/a2-a3,-(sp)
        movea.l 24(sp),a0       ; text
        move.l  28(sp),d1       ; length
        movea.l 32(sp),a1       ; folded query
        move.l  36(sp),d2       ; n
        movea.l 40(sp),a2       ; fold
        movea.l 44(sp),a3       ; shift (n >= 3)
        sub.w   d2,d1
        subq.w  #1,d2
        moveq   #0,d0
        cmpi.w  #2,d2
        bge.s   .window
.short:
        move.b  (a0)+,d0
        move.b  (a2,d0.w),d0
        cmp.b   (a1),d0
        bne.s   .next
        tst.w   d2
        beq.s   .yes
        move.b  (a0),d0
        move.b  (a2,d0.w),d0
        cmp.b   1(a1),d0
        beq.s   .yes
.next:
        dbra    d1,.short
        bra.s   .no
.window:
        move.b  (a0,d2.w),d0
        move.b  (a2,d0.w),d0
        cmp.b   (a1,d2.w),d0
        bne.s   .skip
        move.w  d2,d3
        subq.w  #1,d3
        moveq   #0,d4
.verify:
        move.b  (a0,d3.w),d4
        move.b  (a2,d4.w),d4
        cmp.b   (a1,d3.w),d4
        bne.s   .skip
        dbra    d3,.verify
.yes:
        moveq   #1,d0
        bra.s   .done
.skip:
        move.b  (a3,d0.w),d0
        adda.w  d0,a0
        sub.w   d0,d1
        bpl.s   .window
.no:
        moveq   #0,d0
.done:
        movem.l (sp)+,d2-d4/a2-a3
        rts
