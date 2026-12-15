# Roadmap

Current checkpoint and evidence: [STATUS.md](STATUS.md).
One prioritized work order lives here; topic notes explain designs and receipts.
Source publication and general firmware qualification are separate milestones.

Rule for this plan: refactors must rebuild the current image byte for byte and
need no bench cycle. Behavior changes are batched into one new build so the
radio is re-qualified once.

Principles: Icom's firmware stays the driver layer and we add behavior on
proven hooks. Preserve stock voice operation, settings and the recovery path.
Fail closed on uncertain GPS, channel, clock or resource state. Prefer RAM
experiments where the interface allows. Keep armed state and explicit actions
visible on the radio. Publish original source and guarded local generation,
never vendor images.

## Companion v0.1: link4 rx6 (at boot on 1.86)

Setup and scope: [SETUP-v0.1](../docs/SETUP-v0.1.md). Receipts: [STATUS](STATUS.md).

1. [x] 1.85 companion build installed; link2 loads itself at boot
   (seen after install and after one owner reboot).
2. [x] `--link-autoload` embeds link4 rx6 (`4f44deb`); 1.86-E00 candidate
   built, audited and dry-run ([STATUS](STATUS.md)).
3. [x] 1.86 installed by remote entry; readback, rx6 at boot, grant without load.
   [ ] Boot with the XIAO absent, late and rebooting; warm restart; unload
   then update; QUICK `update_probe` drill; APRS regression pass (any TX only
   with owner authorization, dummy load).
4. [x] link4 rx6 RAM: 153,600 DTC transmit, mirror through the PC renderer,
   web touch and HOME/DR/MENU/QUICK under a debug-cable grant, grant
   expiry shown on the page, `remote-auth --minutes`.
5. [ ] Received APRS at 153,600: drop counts under real traffic.
6. [ ] Tap latency (~260 ms to a screen change): find where the time goes
   after MAIN applies the press before changing poll or reply timing.
7. [x] Remote update entry gated on the installed platform hash instead
   of a version list (`update_main.py`); live 1.85 platform matches.
   First `check-entry` round trip on 1.85 passed at the 1.86 install.
8. [ ] Unverified inputs: HOME off Home, QUICK outside `1D`, long press, dials.
9. [ ] With separate owner authorization: dummy-load decode and an
   APRSdroid ACK round trip for phone messaging.

10. [ ] MENU > Modchip (1.87 + head 1.28 + rx7, built, not installed):
    on hardware, check the slot label and older-head hiding, grant/revoke
    and messages from the page, IP/build shown, 153,600 held while the page
    is open, and the QUICK `update_probe` drill (screen-36 handler word).

Future work: the switched and isolated XIAO power
carrier, and the resident link v1 with XIAO-driven pages
([LINK](LINK.md#resident-link-v1-proposal-not-built), a proposal).

## Completed: clean source publication

Public repository [mcdaniel67/id5100-cfw](https://github.com/mcdaniel67/id5100-cfw),
MIT for original material, source-only history, host CI passing.
Procedure and receipts: [publishing guide](../docs/PUBLISHING.md).

## A. Desk work (no radio)

- [x] Host fault-injection tests for the integrated runner (`target/service`):
      key and route timeouts, TX lost, stalls, burst and release deadlines,
      clock and RX loss mid-stream, latch refusal, settings save blocking a
      due beacon, 32-bit millisecond wrap.
- [ ] CI cross-build with `rx-elf-gcc`, platform verifier and image audit, so
      guard tests stop skipping.
- [ ] Byte-identical refactors, each rebuilding the current image unchanged:
      one `stock_map.h` for every stock address read (with evidence note);
      `beacon_run.c` reduced to the integrated variant; remove unused
      `aprs_lifecycle.c`; move experiment modules to `target/lab/`.
- [ ] Release tags: none exist. Tagging is an owner decision, separate
      from source publication (the old `stable` 1.57 / `next` 1.58 plan is stale).

## B. Bench session (owner present)

Tools: `target/modules/hangtest` and `tools/hang_bench.py` (receipts in
`work/hangtest/`). Radio at Home, APRS disarmed, no other module loaded.

- [x] Watchdog (read-only), 2026-12-08: off at runtime (TCSR `18`, TCNT static).
- [x] Unkeyed hang, 8 units: 2.32 s silent, no reset (~0.28 s per unit).
- [x] Keyed hang, 11 units, 144.390 low into a dummy load (owner-authorized):
      3.22 s, no reset, `12422`=`C0` and request `40` held across the hang;
      released normally afterwards. RF indicator not recorded.
- [ ] Non-TX daily-use checks: Menu, OK, Apply, Back, stock Version, RMU1
      load/unload, editor cancel, boot/reset, GPS loss and recovery.

## C. Watchdog and dead-man (built in 1.59–1.60)

- [x] Dead-man (source, host-tested): the CMT0 IRQ counts 10 ms ticks since
      the last foreground pass; keyed (`12422` bit 7 or `11FDD`) for 1 s
      without a pass forces the proven watchdog reset. Stall maxima in
      `combined.py status` (`main_loop`).
- [x] Bench, 2026-12-08: unkeyed 8 units no reset (IRQ saw 2330 ms);
      keyed 11 units reset, back disarmed and fault-free. RF drop timing
      not recorded.
- [x] Fault classes (1.60, host-tested): a key timeout (pre-RF) retries
      after 60 s, at most three an hour; every other fault (ROUTE included:
      it is keyed carrier) stays latched until ARM/DISARM, clears only once
      the TX path is idle, and commands pressed during a clock fault drop.
- [ ] App CRC check in `plat_entry`; mismatch enters the stock boot server.
      Prove it with a deliberately corrupted image.
- [ ] Main-loop stall maxima on the radio status page (`combined.py status`
      already reports `main_loop`).
- [x] Full pre-flash checks are run per install ([BUILD](../docs/BUILD.md),
      [INSTALL](../docs/INSTALL.md)); 1.84 and 1.85 receipts in STATUS.

## C2. Drive feedback (built in 1.60–1.64)

- [x] Monitor default page, Menu → Station setup / Status details, F3
      `APRS!` while TX band or frequency holds a due beacon (host-tested).
- [x] One APRS list (Beacon now, Auto TX, stations, Settings, Status), five
      rows without help text, miles/km setting, plain `APRS` F3 label, About
      on the radio's Version page (1.63, host and head-simulator tested).
- [x] Last Heard page with AUTO latch and BEACON buttons on the stock touch
      zones 1D:0A / 1D:0C; knob walks buttons and stations (1.64).
- [x] Follow the stock Altitude/Distance unit (setting 173, byte 138FB).
- [ ] APRS as a native section of the stock menu (MAIN list + descriptors, head labels).
- [ ] Install and check on the head: layout, `!` glyph, menu paths.
- [ ] Page drops to home on an automatic burst. Confirm the stock pop with
      a UIV1/depth capture around one dummy-load Beacon Now, then keep or
      restore the view across our own burst (not after Back). Deferred by owner.
- [ ] TX on the APRS side while the stock selector points elsewhere
      ([band control](APRS-SERVICE.md)); separate research and bench item.

### MAIN 1.80 hardware checks

Use the [receive-only bench checklist](../docs/TESTING-1.80.md) for the
dial, restoration, Radar and menu checks. Repeat the no-write QUICK
recovery drill after install because the dial hook site changed.

- [ ] Compare private label matches against actual memory IDs and duplicate
      frequencies. Check Radar view, track-up direction and
      local RSSI on a disarmed drive. Validate the stock right-hand zones.
- [ ] Raw coordinate selection needs head work. The current head supplies
      zone codes only. Keep 9600 TX out of the radio until the analog route,
      levels and timing are qualified separately.

- [ ] Bench [radio pages](DRIVING-PAGES.md) disarmed. Verify both bands'
      RSSI and frequency during manual tuning and memory scan, compare peak
      and busy evidence, check Back and receiver backlog.
- [ ] Validate live directory ranges and received weather before truck use.

- [ ] Bench, disarmed, verify [Radar and PNW receive profiles](APRS-RADAR.md),
      both dials, detail and Back, tune mismatch and return to Bell 202.
- [ ] Measure samples, overruns and real 9600 CRCs on each alternate with
      independent receive evidence. Confirm stock voice operation.
- [ ] Qualify temporary A and B tuning on the bench. Check both directions
      through all three frequencies, decoder agreement, no memory changes,
      exit and stock takeover. Verify RF separately from RAM feedback.
- [ ] Verify stock AD0 coexistence, squelch and CRC-good reception on B.
      Check move confirmation, restoration before transfer and cancellation
      of queued requests. Keep TX tests separate from receive acceptance.

## D. Qualify and release

- [ ] Channel busy and re-busy, other-band activity, voice PTT during a burst,
      RX load, debug disconnect. Record build and radio configuration.
- [ ] Screen around an automatic burst, with UIV1 suspend/resume fields.
- [ ] Review opposite-band carrier gating independently of stock TX ownership.
- [ ] Settings persistence and cleanup under load; interrupted-write case.
- [ ] Stationary soak and a drive with the dashboard configured.
- [ ] Tag a firmware release (owner decision) with commit, toolchain and
      artifact hashes and any unperformed checks.

Existing host tests and past RF success do not replace these device checks.

## Side lane: ACARS airband receive

Receive only; no TX authorization involved. [ACARS](ACARS.md)

- [x] Integer decoder and head page, host-tested on synthetic audio.
- [ ] Demo: laptop decodes radio audio, `tools/acars/push.py` feeds the page.
- [ ] Confirm bit convention and BCS on real traffic.
- [x] In-radio RAM module: CMT3 + DTC sampler, decoder, page (host-tested).
- [x] Bench: DTC sampler runs at 9604/s; AN11 carries no AM audio, so
      in-radio decoding needs a hardware audio tap. [Result](ACARS.md)

## E. Platform, after release

1. **APRS side (owner-approved UI, 2026-12-09).** Band B, the right half of
   dual-watch home, becomes a DR-style APRS view; band A on the left stays
   voice. Monochrome, side by side; tap opens the full APRS screen. Design:
   [APRS-UI](APRS-UI.md#aprs-side). Head work on a non-truck unit; a bricked
   head is swapped from the other radios.
   1. [x] Trace dual-watch home in the head simulator; block tail `+0x340`
      is unread by home (`home_drill.py`, fuzz).
   2. [x] Draw-list head 1.26 paints the side when the APRS band is on
      144.390; stock otherwise (simulation). Bench: block-tail capture,
      then install on a non-truck radio.
   3. [x] Tap on the APRS half opens the APRS page (MAIN claims stock touch
      codes). The class `0x27` full screen remains future work.
   3a. [ ] Receive on band B (AN0, ADC unit 0) so B can be the data side.
   4. Beacon on B while A has focus (dummy load; voice on A always wins).
   5. Mic-E and course/speed, beacon-heard matching, sort, then messages.
2. Rust head firmware on the spare (Cortex-M3), starting read-only and speaking
   the stock link protocol. MAIN stays C: no usable Rust backend for RX.
3. A second RMU1 app on the shared input and layout API.
   [Module development](../docs/DEVELOPMENT.md)
4. GPS speed, course and time for SmartBeaconing and stationary decay.
   Coverage logging: `tools/coverage_log.py` (laptop, read-only) now; an
   on-radio SD log would need stock's file-job queue ([SD-FAT](SD-FAT.md)).
5. Own-packet-heard feedback, clearer data-band and mute controls; then
   messages, ACK/retry, QSY and KISS. [Comparison](APRS-UI.md#feature-comparison)
6. Phone link. Current state is the companion v0.1 section above; these
   are the remaining items outside it. Phone messaging TX is built, opt-in at
   every layer, and had one authorized on-air send (1.84).
   1. [ ] Reproduce a warm restart with active sampling on the installed
      build. Live RAM cleanup and normal startup passed for the
      [RX_FAULT latch](APRS-RX.md#known-bug-a-leftover-sampler-latches-rx_fault).
   2. [ ] Identify any off-state current path before selecting isolation
      or switched power. Verify independent USB
      recovery and power sequencing.
   3. [x] Duplex link with a subscribed phone (link1, 2026-12-14; link4 rx6
      return path at 153,600). [ ] Audio noise not checked.
      Remote radio development, owner decision pending. Option A: ser2net on
      a small box holding the RTS05, with `socket://` support in `dbg.Port`.
      Option B: a MAIN build with a debug transport on SCI4. MAIN flashing
      stays on the DATA jack either way.
   4. [ ] APRSdroid `ble-uart-profiles`: null-pointer crash in
      `BluetoothLETnc.scala:342` when a beacon fires before the link is up.
   5. [ ] Recorded soak and closed-case range test.

   The external [DATA jack alternative](ESP32-BLE.md) needs debug/KISS
   sharing on SCI5. The UT-133 socket's UART is MAIN SCI6, not the head.
   An ESP32 board for that socket is designed in
   [hardware/ut133-esp32](../hardware/ut133-esp32/README.md) (conjecture).

Out of scope: replacing stock MAIN firmware. The RF chain, per-unit
calibration and the licensed vocoder are unmapped and would need full RF
re-verification.
