# MAIN to XIAO link

The XIAO ESP32-C5 on the MAIN debug pads ([wiring](HARDWARE.md#xiao-esp32-c5-wired-test))
receives a framed stream on SCI4. Version 0 runs from the `link0` RAM module and
is outbound only. The resident link in a future MAIN build keeps this framing
and adds the inbound direction. See [ROADMAP](ROADMAP.md) E.6.

## Framing (v0)

SCI4 TxD4 (CP322) to XIAO D7, 9600 8N1. Frames are SLIP-delimited
(`C0` end, `DB DC`/`DB DD` escapes). Each body is followed by a CRC-16/X-25
over the body, low byte first. Code: `hardware/xiao-kiss/main/frames.h`.

The body type comes from its first byte. Below `0x10` it is typed. Anything
else is a bare AX.25 frame from the original kissrx module. An AX.25 address
byte is a shifted ASCII character, so it is at least `0x60`. A receiver
therefore accepts both streams.

| Type | Name | Payload |
|---|---|---|
| `01` | AX25 | AX.25 frame without FCS, 16–328 bytes |
| `02` | RUN | `gen`, offset u16 big-endian, 1–48 bytes of the display block |
| `03` | COMMIT | `gen`. Runs since the previous commit form one update |
| `04` | STATS | version, flags, then u32 big-endian `ax_lost ax_sent runs commits refreshes wire_lost` |

## Display mirror

The mirror covers the 0x444-byte block at MAIN RAM `0xC94`, which MAIN sends to
the head ([MAIN-LINK](MAIN-LINK.md)). link0 compares it against a shadow at
`0x1E000–0x1E443` and scans up to 128 bytes per tick. It sends each changed
run, merging gaps shorter than 4 bytes. A sweep that sent runs ends with a
COMMIT. On an idle sweep it sends one 48-byte refresh chunk about every
100 ms, followed by a COMMIT. A XIAO that reboots or drops bytes therefore
converges within roughly 2.5 s without any request. The tick runs in the
foreground like the head sender, so a run never contains a half-written record.

`link_rx.h` applies runs and snapshots the block on each COMMIT. It marks the
mirror complete once every byte has been written since boot. Byte `+0x440` is
MAIN's publish marker and changes on every send. The XIAO ignores it when
deciding whether the screen changed.

Rendering stays off the XIAO. `tools/headsim/live.py` polls
`/api/head?since=SEQ`, publishes the block through the real head image under
Unicorn (about 40 ms), and posts the 5,120-byte framebuffer to `/api/head/fb`.
The web page draws that buffer. The renderer needs the private head image
matching the installed head (1.27 by default).

## Priorities and budget

Each tick sends one byte at most (about 1,130 passes/s against 960 bytes/s at
9600). Frame choice: pending AX.25 first, then STATS every 2 s, then display
runs or a commit, then refresh. A busy display delays APRS frames by at most
one frame, about 60 ms. SCI4 stays enabled while link0 runs, and it never
takes an SCI4 another owner has enabled.

## Operating link0

`tools/link0.py status|load|unload` runs over RTS05. It runs idle checks,
writes in 32-byte blocks with readback and per-block retry after a lost
reply, and enables the tick last. Unload clears the module pointer first.
If SCI4 was left mid-burst, unload stops it. MSTPCRB is little-endian in byte
reads, so the SCI4 module-stop bit is bit 3 of `0x80017`.

A real power cycle drops link0. A XIAO that stays powered while the radio is
off back-powers MAIN ([RX_FAULT latch](APRS-RX.md#known-bug-a-leftover-sampler-latches-rx_fault)).

## Live result, 2026-12-13

On MAIN 1.82-E00 with head 1.27-000, link0 replaced kissrx in place. The XIAO
counted 201 commits with 0 bad frames, a complete mirror, and APRS frames
forwarded with 0 lost. The rendered framebuffer matched the radio's Home
screen: the APRS side with Last Heard and the radar, the SUB repeater memory,
the clock and the soft keys. Host tests: `hardware/xiao-kiss/test_link.c`
covers cold convergence, sparse edits, END and ESC in data, a rebooted
receiver, AX.25 priority, stats, the untyped stream and SCI4 contention.
