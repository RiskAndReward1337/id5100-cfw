# APRS on either side · MAIN 1.80-E00 and head 1.27-000

**Receive only.** Use an idle bench radio. Leave AUTO off and avoid PTT,
BEACON and QUICK on Last Heard. QUICK acts on the selected button, which
starts on AUTO. This checklist assumes the MAIN candidate is already
installed. The [install procedure](INSTALL.md) covers installation.

## One-pass bug hunt on installed 1.80

Back from Last Heard on A has already restored the original repeater
unexpectedly. That bug is logged. Keep the menus for the end. If the
bug recurs, re-enter APRS and continue. Leave AUTO off throughout.

| ID | Try | Watch for |
|---|---|---|
| 1 | APRS on A, turn A three clicks each way, then spin quickly and stop | Wraps through 1, 2, 3. No intermediate VFO values, stuck tuning or skipped slow clicks |
| 2 | Turn B while A owns APRS, then change focus to B and turn A | B tunes normally. A still changes APRS channels |
| 3 | Focus A, press APRS to exit | A restores the original frequency, memory, duplex and tone. B keeps your latest selection |
| 4 | Start APRS on B and repeat 1–3 with sides reversed | Same behavior. Look for stale A labels, wrong dial, squelch or audio trouble |
| 5 | Leave B on channel 1 for a few minutes while listening to A | Check Listening versus Waiting for RX. Watch for new calls and ages. Silence alone is inconclusive |
| 6 | Focus A while B has APRS. Press APRS once, wait five seconds. Repeat with two presses within four seconds | First prompt expires, second move restores B and moves APRS to A. Repeat A to B |
| 7 | Repeat entry and exit on a plain FM VFO, then an FM memory | Each returns to its own original mode. Tuning to an APRS frequency alone never enters APRS |
| 8 | On channel 2 or 3, tap the focused APRS half and try each dial in Last Heard | RX only. APRS dial changes channel, opposite dial moves list focus. Watch for wrong A/B hints |
| 9 | On channel 1 open Last Heard, then MENU → Radar and Back | Dots require a GPS fix and recent position packets. Record which Back first drops the session |
| 10 | Try MENU → APRS and a stock menu separately, then Back | Note whether either menu also restores the old repeater. Compare with the known Last Heard bug |

Report just failed IDs, A or B, VFO or MR, channel, action and result.
For example, `9 / B / MR / 1 / Back to Home / original repeater restored`.
If it sticks on Tuning or Restoring, leave it there and note the time.
Keep the recovery drill separate from this pass.

## Start on a repeater

1. Check `python3 tools/dbg.py ping` and `python3 tools/combined.py status`.
   Expect 1.80-E00, disarmed, zero faults and APRS off. The sampler starts
   when you enter APRS. Confirm the head is 1.27-000.
2. Enable dual watch and stop scanning. Put A and B on different idle FM
   memories. Include a repeater with a shift and tone. Photograph both
   sides so you can check memory numbers, names, frequencies and indicators.
3. Focus A and press **F-3 → APRS** once. Home should stay up. Only the
   left half should change. On first entry after boot expect channel 1,
   even if the old memory was on 440.800. A brief APRS! means to check for
   idle analog FM. Ordinary tuning alone should never open APRS.
4. Turn **A** slowly in both directions. Expect 1 → 2 → 3 → 1 and the
   reverse. Then try rapid turns. There should be no need to press QUICK.
   While A is active, turn **B** one click. Only the stock B memory should
   change. Note its new value for the restoration check.

| Channel | Label | MHz | Decoder | Controls |
|---|---|---:|---|---|
| 1 | N AMERICA | 144.390 | Bell 202, 1200 | AUTO off, BEACON available |
| 2 | PUGET VHF | 144.350 | Experimental 9600 | RX only |
| 3 | PUGET UHF | 440.800 | Experimental 9600 | RX only |

## Controls and return

5. With A focused, tap its APRS half. This opens Last Heard. If B has
   focus, the first tap selects A. Check that only channel 1 offers TX
   controls. From Last Heard use MENU → Radar. Back out to Home and verify
   A is still in APRS. MENU → APRS opens station settings without changing
   sides. There is no TX band setting.
6. Press **APRS** on A again. The original repeater, shift and tone should
   return on A. B should retain the memory you chose in step 4. Check APRS
   off and disarmed in status. Repeat with B focused and the dials reversed.
   Repeat in FM VFO mode.
7. With APRS on one side, focus the other and press APRS once. Let the move
   prompt expire after four seconds. Verify the original side still owns
   APRS. Try again and press APRS a second time within four seconds.
   Check that the previous side restores first. The new side should start
   on the last chosen APRS channel. Repeat in the opposite direction.
8. Switch the APRS side to a different stock memory or mode. The stock
   selection should win. Check that leaving a menu or turning the knob
   cannot bring the previous selection back.

## Receiver and recovery

- After each settled change check `combined.py status` for the expected
  APRS owner, channel, baud and RX state 1. A confirmed frequency alone
  does not prove reception. Compare against an independent receiver and
  record frame counts, overruns and CRC-good stations on each side. Check
  squelch, audio and normal tuning on the opposite side during reception.
- Check Last Heard and Radar on a known position packet with a GPS fix.
  A silent channel or a packet without coordinates can leave Radar empty.
- If the mode stays on Tuning or Restoring, stop and capture status and
  both displays. Keep the radio disarmed.
- The new dial hook requires the [no-write QUICK recovery drill](INSTALL.md#after-reboot)
  after installation. The owner performs QUICK and power. Recheck debug
  after reboot. TX qualification is separate and needs explicit owner
  authorization and a dummy load.
