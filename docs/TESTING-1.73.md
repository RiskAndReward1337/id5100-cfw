# ID-5100 bench test · MAIN 1.73 / head 1.27

**Receive only.** Leave AUTO off. Keep clear of PTT and BEACON. On
Last Heard, QUICK can arm AUTO or send a beacon when a button has focus.
Use QUICK only where the steps below call for it.

## 1. Check the channel knob and Back

- [ ] Stop scanning. Start at Home with A in analog FM. Photograph both
      frequencies and the VFO or memory indicators. If using a memory,
      include its number and name. The last bench reading was A at 440.800.
- [ ] Open **F3 → APRS**. Also try tapping the APRS side on Home if visible.
      Both should open Last Heard. At 440.800 expect channel 3. Starting
      on another listed frequency should select its matching channel.
- [ ] Turn **dial A** one click at a time. Pause for the title to settle.
      From channel 3, expect **3 → 1 → 2 → 3** in one direction and
      **3 → 2 → 1 → 3** in reverse. No QUICK or manual tuning between clicks.

| Channel | Expected MHz | Decoder |
|---|---:|---|
| 1 | 144.390 | 1200 baud |
| 2 | 144.350 | 9600 baud, experimental RX |
| 3 | 440.800 | 9600 baud, experimental RX |

- [ ] Turn **dial B** and try the arrows. List focus should move while
      the channel stays fixed. Leave QUICK alone on this screen.
- [ ] Stop on a **different** channel from the starting one. Press **Back**
      to Home. Compare with the photo. A should return to its original
      frequency and mode. B and any memory selection should be unchanged.
- [ ] Reopen APRS, turn A two clicks quickly, let it settle, then repeat
      the Back check. If practical, repeat from an ordinary FM VFO such
      as 146.520. Expect channel 1 on entry and 146.520 on exit.

Stop if tuning hangs, a frequency fails to return, or TX appears.
Record the screen and last action before changing anything else.

## 2. Check reception and Radar

- [ ] Open APRS and select **1 · 144.390**. Stay on that channel.
      Changing channels clears Last Heard. Wait for a fresh station.
- [ ] From Last Heard press **MENU**, scroll to **Radar**, then press
      **QUICK**. With a valid local fix and a recent station position
      within 100 mi or km, look for a dot and matching callsign.
- [ ] A changes range through 2, 10, 25, 50 and 100. B or **NEXT**
      selects a station. **OPEN** shows its details. **Back** returns
      to Radar. Back again returns to settings.
- [ ] In settings, **Radar view → QUICK** toggles North up and Track up.
      A stationary radio can still display north up.

| Empty Radar message | What to check |
|---|---|
| A off channel | Record the displayed target and actual A frequency. |
| Waiting for GPS | The radio needs its own valid fix. |
| Waiting for RX | No stations have populated Last Heard on this channel. |
| No recent positions | The latest packets lack usable positions or are at least 30 minutes old. |
| Outside range | Turn A to widen the range. |

For an RF check, compare fresh callsigns and packet times with a second
receiver or TNC on the same frequency. Mark quiet channels **inconclusive**.
A changing title alone only verifies the interface.

## 3. Check the trimmed menu

- [ ] **MENU → APRS** still includes Radar, APRS channel, Activity,
      Weather, Network, Nearby repeaters and Radar view.
- [ ] Waterfall, Truck and Driving options are gone. Home keeps the
      stock dual-watch layout.

## Test report

    Starting A / mode / memory ____     B ____
    Forward sequence ____               Reverse sequence ____
    Fast turn ____                      B scroll ____
    After Back, A ____                  B ____
    Fresh stations by channel ____      Independent receiver ____
    GPS fix ____    Radar range ____    Callsign or exact message ____
    First unexpected action and result ____
