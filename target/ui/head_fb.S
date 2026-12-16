/* Head framebuffer mode, FBZ codec (notes/HEAD-UI.md "Framebuffer mode").
 * Two hooks in the E8 head app; the code goes into the cave between the
 * draw-list shim and the menu label strings.
 *
 * Link frames FE <off_hi> <off_lo> <tokens> FD at offset 0x1000 + i decode
 * the tokens into the framebuffer (20000008, 16 pages x 320 column bytes,
 * one byte = 8 vertical pixels) starting at byte i. A frame whose output
 * reaches the framebuffer's end requests a redraw (publish's pending byte
 * 20002B36); others do not, so a multi-frame update shows whole.
 *
 *   00..7F  skip t+1 bytes (unchanged)
 *   80..BF  t-7F literal bytes follow
 *   C0..FC  the next byte, repeated t-BF times
 *
 * Tokens never use FD..FF, so they never need the link's escape. Every run
 * must start inside the framebuffer; a run may finish past its end only in
 * a malformed frame, by at most 64 bytes, and those land in the receive
 * buffer directly above it (20001408), which the next frame rewrites.
 * Literal costs 4 instructions a byte, fill 3, skip none; senders bound
 * the work per frame (fbz.h) because this runs inside the USART3 interrupt.
 *
 * Receiver hook 08032060 (stock movw r1,#0x444, the staging bound): r0 =
 * receive buffer (offset bytes, then data), r2 = data length + 3, r3 =
 * offset, r4 = receiver state; the receiver pushed r3-r5 and lr, so r5 is
 * free. Returns r1 = 0x444 to continue
 * stock, or r1 = 0 so stock's cmp r3, r1; bcs drops the frame.
 * Runs inside the USART3 interrupt, once per frame.
 *
 * Display hook 08031116 (stock bl 080317F8): while MAIN's published block
 * has 0xFB at +0x43F, only push the framebuffer (08031362). */
        .syntax unified
        .cpu cortex-m3
        .thumb

        /* Register facts the code relies on (E8 head):
         *  receiver: r0 = 20001408, the receive buffer, which starts exactly
         *            at the framebuffer's end (20000008 + 0x1400);
         *            r4 = 20002AE0 (receiver state), so publish's pending
         *            byte 20002B36 is [r4, #0x56];
         *  display task: r5 = 20001850, the published block (080310D4).
         * stock_push = 08031362, stock_display = 080317F8: --defsym at link */
        .equ MARK_AT, 0x43F                 /* block byte: 0xFB = framebuffer mode */
        .equ MARK_FB, 0xFB
        .equ PENDING_AT, 0x56

        .section .fb_rx_hook, "ax"
        bl      fb_rx
        .section .fb_redraw_hook, "ax"
        bl      fb_redraw

        .text
        .global fb_rx
        .thumb_func
fb_rx:
        sub     r1, r3, #0x1000
        cmp     r1, #0x1400
        bcs     stock                       /* outside 0x1000..0x23FF */
        push    {lr}
        mov     r12, r0                     /* framebuffer end */
        sub     lr, r0, #0x1400             /* framebuffer start */
        add     lr, r1                      /* dst */
        adds    r0, #2                      /* src: the tokens */
        subs    r2, #3
        add     r2, r0                      /* src end */
next:   cmp     r0, r2
        bcs     done
        ldrb    r3, [r0], #1
        cmp     r3, #0x80
        bcs     1f
        adds    r3, #1                      /* skip t+1 */
        add     lr, r3
        b       next
1:      cmp     lr, r12
        bcs     done                        /* no run starts at or past the end */
        subs    r3, #0x7F                   /* literal count, or fill count + 0x40 */
        cmp     r3, #0x41
        bcs     fill
2:      ldrb    r5, [r0], #1
        strb    r5, [lr], #1
        subs    r3, #1
        bne     2b
        b       next
fill:   subs    r3, #0x40
        ldrb    r5, [r0], #1
3:      strb    r5, [lr], #1
        subs    r3, #1
        bne     3b
        b       next
done:   cmp     lr, r12
        itt     cs                          /* output reached the end: redraw */
        movcs   r1, #1
        strbcs  r1, [r4, #PENDING_AT]
        movs    r1, #0                      /* cmp r3, r1 -> bcs: drop path */
        pop     {pc}
stock:  movw    r1, #0x444
        bx      lr

        .global fb_redraw
        .thumb_func
fb_redraw:
        ldrb    r0, [r5, #MARK_AT]
        cmp     r0, #MARK_FB
        bne     1f
        b.w     stock_push
1:      b.w     stock_display
