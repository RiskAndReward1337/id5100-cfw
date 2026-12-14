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

## Resident link v1 (proposal, not built)

Goal: one MAIN build that carries APRS, display, radio state, remote debug
and key input over SCI4 in both directions, survives power cycles, and makes
every later feature a message type instead of a new transport.

**Transport: SCI4 with the DTC, no CPU interrupts.** The vector table
(`INTB` `FFFFFB80`) and its 22-byte stubs (`FFFFDF27…`) are in the protected
`FFFFBF00+` region, and stock has no SCI4 handler to hook. The DTC is
unused by stock and proven here by ACARS: activation needs no IPR, and with
IPR 0 a completion never reaches the CPU. RXI4 (vector 231, DTCER at
`871E7`) uses repeat mode from RDR4 into a 512-byte ring. The foreground tick
reads the ring position written back to the transfer record. TXI4 (232,
`871E8`) uses normal mode from a TX buffer into TDR4. The tick starts the
next block when the count reaches 0. Errors are ORER/FER/PER in SSR4, checked
and cleared each tick, as `dbg_link_poll` does for SCI5. The divisors are
exact because PCLK is 49.152 MHz: BRR 9 gives 153,600 baud (the default)
and BRR 4 gives 307,200. At 153,600 the ring holds 33 ms of input.

**RAM: claim `1E000–1E7FF` (2 KB) from the module window.** The 1.82
resident RX state uses `1E800–1F7C8`, leaving 56 bytes. DTCVBR must be 4 KB
aligned, so the link owns DTCVBR `1E000`, with its SCI4 entries at
`1E39C/1E3A0`. Modules shrink to `1D000–1DFFF`. link0 (2 KB) and kissrx fit.
A DTC module such as ACARS must register its vectors in the link's table
instead of moving DTCVBR. This is a new ABI and needs your decision.

**Framing:** v0 unchanged (SLIP, CRC-16/X-25, types below `0x10`), plus
`HELLO` for version, capabilities and a baud step-up from 9600. New types:

| Type | Dir | Payload |
|---|---|---|
| `05` STATE | M→X | Versioned snapshot on change and at 4 Hz: per-band frequency (`670+20*side`), mode, busy, S-meter, TX flag, APRS owner/channel, RUN1 and ARX1 summaries, GPS fix. Field addresses beyond frequency need live mapping first. |
| `06` DBG_REQ | X→M | `seq` + the existing ASCII debug request (`P`, `R`, `W`, `C`). The same dispatcher as SCI5. |
| `07` DBG_RSP | M→X | `seq` + reply. A repeated `seq` returns the cached reply and never re-executes, so side-effect writes keep `dbg.py`'s no-resend rule. |
| `08` KEY | X→M | Synthetic key or dial event through the existing UI input hook |
| `09` HELLO | both | Protocol version, capabilities, requested baud |
| `0A` TX_REQ | X→M | Reserved and rejected. Phone or web TX needs separate authorization. |

**Gating.** STATE, display and APRS always flow. DBG_REQ writes or calls and
KEY are refused unless "Remote" is on in MENU > APRS. It defaults off, isn't
saved, and is cleared by power-on. On the XIAO, TCP port 5100 bridges
DBG_REQ/RSP after a token handshake, and `dbg.Port` would accept
`socket://192.168.1.40:5100`, so every existing tool runs over Wi-Fi. MAIN
flashing stays on the DATA jack (stock QUICK updater).

**Same build:** the RX_FAULT fixes (the aprsrx stop and clearing MOD_PTR on
reset) and a resident display/APRS streamer, so link0 retires.

**Order, each step proven before the next:**
1. D6 Schottky diode, cathode to the XIAO. Measure CP326 rise time to set
   the maximum baud. Until then, stay at 38,400.
2. `link1` RAM module spike: DTC TX at 153,600 carrying the v0 stream, then
   DTC RX echo. No flash, the same idle checks as link0.
3. STATE field map from live RAM reads (read-only), with a host-side decoder.
4. MAIN 1.83: resident link, DBG over SCI4, Remote gate, the RX_FAULT fixes.
   Install by cable per docs/INSTALL.md.
5. XIAO: TCP debug bridge, STATE panel and controls on the web page.
