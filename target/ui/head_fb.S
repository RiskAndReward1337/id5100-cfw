/* Head framebuffer mode (notes/HEAD-UI.md "Framebuffer mode"): anything on
 * the MAIN->head link can paint raw pixels. Two hooks, both in the E8 head
 * app, linked into the last bytes of the verified cave:
 *
 *   receiver 08032060 (movw r1,#0x444, the staging bound): link offsets
 *   0x1000..0x23FF write the framebuffer (20000008, 16 pages x 320 column
 *   bytes, one byte = 8 vertical pixels) and set publish's pending-redraw
 *   byte 20002B36; the frame then takes the stock drop path. Every other
 *   offset continues stock with r1 = 0x444.
 *
 *   display task 08031116 (bl 080317F8, clear + paint + push): while MAIN's
 *   published block ends in "FB" (+0x43E 'F', +0x43F 'B') only push the
 *   framebuffer (08031362); otherwise the stock display function runs.
 *
 * At 08032060: r0 = receive buffer (offset bytes, then data), r2 = bytes
 * received + 1 (data length + 3), r3 = 16-bit offset; r4 is live, r5 is not.
 */
        .syntax unified
        .cpu cortex-m3
        .thumb

        .equ FB, 0x20000008
        .equ FB_BYTES, 0x1400
        .equ FB_LINK, 0x1000
        .equ PENDING, 0x20002B36
        .equ MARK, 0x20001850 + 0x43E
        .equ MARK_FB, 0x4246                /* 'F' then 'B', little-endian */
        /* stock_push = 08031362, stock_display = 080317F8: --defsym at link */

        .section .fb_rx_hook, "ax"
        bl      fb_rx
        .section .fb_redraw_hook, "ax"
        bl      fb_redraw

        .text
        .global fb_rx
        .thumb_func
fb_rx:
        sub     r1, r3, #FB_LINK
        cmp     r1, #FB_BYTES
        bcs     1f                          /* outside the window: stock */
        subs    r5, r2, #3                  /* data length */
        ble     2f
        adds    r2, r1, r5
        cmp     r2, #FB_BYTES
        bhi     2f                          /* runs past the framebuffer */
        ldr     r2, =FB
        add     r1, r2
        adds    r0, #2
3:      ldrb    r2, [r0], #1
        strb    r2, [r1], #1
        subs    r5, #1
        bne     3b
        ldr     r0, =PENDING
        movs    r1, #1
        strb    r1, [r0]
2:      movs    r1, #0                      /* cmp r3, r1 -> bcs: drop path */
        bx      lr
1:      movw    r1, #0x444
        bx      lr

        .global fb_redraw
        .thumb_func
fb_redraw:
        ldr     r0, =MARK
        ldrh    r0, [r0]
        movw    r1, #MARK_FB
        cmp     r0, r1
        bne     1f
        b.w     stock_push
1:      b.w     stock_display
        .pool
