# Companion chip v0.1 (alpha) setup

v0.1 is where the bench radio is today. MAIN 1.85 has the built-in link2
autoload, and a Seeed XIAO ESP32-C5 is wired to the MAIN debug pads. On top
of that, the **link4 rx6 RAM module** is loaded over the debug cable. It
drives a 153,600-baud link with a live head-screen mirror and web touch and
key control. A PC renderer draws the screen. Received APRS reaches
APRSdroid over BLE KISS and the XIAO's Wi-Fi page.

This is an alpha for people who already build and flash this firmware, not
a general release ([release limits](../notes/STATUS.md#release-limits)).
Read the [power warning](#power-the-alpha-limit) before wiring one in.

## The three paths

| Path | On MAIN | After power cycle | Needs | Gives you |
|---|---|---|---|---|
| **v0.1: link4 rx6 (RAM)** | 1.85 companion build, then rx6 loaded with `tools/link0.py` | Reverts to link2; reload rx6 | XIAO, RTS05 debug cable, PC renderer with your head image | Everything below, plus a screen mirror and web touch/HOME/DR/MENU/QUICK at 153,600 while granted |
| **link2 autoload** | 1.85 built with `--link-msg --link-autoload` | Starts by itself | XIAO | Received APRS to APRSdroid and the page at 9600. Phone messages after a local `M`. No mirror, no remote input. |
| **Standalone** | Built without `--link-msg` | n/a | Nothing | APRS on the radio. SCI4 untouched. Use it when no XIAO is wired. |

The v0.1 path is the link2 path with rx6 loaded on top. rx6 is RAM-only,
and no resident link4 build exists.

**The renderer is required for the mirror and for touch.** The XIAO only
relays MAIN's 0x444-byte display block. `tools/headsim/live.py` runs on a PC
on the same LAN. It paints the block through **your own copy of the head
1.27 firmware image** under Unicorn (`work/venv`, Unicorn 2.1.4, see
[DEVELOPMENT](DEVELOPMENT.md)), posts the pixels back, and decodes taps
against the current screen. Without it the page still shows the heard list
and map, and hard keys still work once a screen class is known. The head
panel stays blank and taps go undecoded.

## Parts

- Seeed XIAO ESP32-C5 with its **external antenna attached**. BLE failed to
  connect without it ([STATUS](../notes/STATUS.md)).
- Three wires to the MAIN debug pads, plus a USB-C cable and supply for the XIAO.
- RTS05 programming cable on the DATA jack. The MAIN install uses it, and the
  v0.1 path uses it for every rx6 load, grant and unload.
- Your official E8 updater EXE ([BUILD](BUILD.md)) and your head 1.27 image
  for the renderer. Both are private inputs.

## Wiring

Pad locations and meter checks: [MAIN debug pads](../notes/HARDWARE.md#main-debug-pads-cp317cp327).

| MAIN pad | Signal | XIAO pin |
|---|---|---|
| CP317 | GND | GND |
| CP322 | P04 TxD4 (MAIN → XIAO) | D7 (GPIO12, UART1 RX) |
| CP326 | P05 RxD4 (XIAO → MAIN) | D6 (GPIO11), open-drain, driven only while replying |

Leave CP327 (3.3 V) unconnected. Do not power the XIAO from radio pads.

## Power: the alpha limit

v0.1 powers the XIAO from USB, and the off state is not qualified. With the
XIAO powered, MAIN RAM and DMA state survived a radio DC pull, and the
leftover sampler state latched RX_FAULT
([evidence](../notes/APRS-RX.md#known-bug-a-leftover-sampler-latches-rx_fault)).
Neither signal wire was isolated and off-state current was not measured,
so the path is not established. The known workaround is to remove XIAO power and radio DC
together. A USB supply that drops with the radio is the intended alpha
arrangement, but it is untested. The isolated, switched carrier in the
[modchip plan](../notes/MODCHIP-PLAN.md#switched-power-and-mechanical-design)
is neither built nor measured.

## 1. Install MAIN 1.85 (companion profile)

Follow [BUILD](BUILD.md) and [INSTALL](INSTALL.md). Configure your own
station first; the source default is the owner example NI7O-9.

```sh
trigger='X.XX-E00'   # your own 8-byte version, different from the installed one
python3 tools/target/build_integrated.py --trigger "$trigger" \
  --persistent-settings --aprs-head-panel --aprs-native-dial \
  --link-msg --link-autoload --manifest work/companion/main.toml
```

The bench 1.85 also used the head title option and private memory-name
and PNW inputs ([receipt](../notes/LINK.md#boot-loaded-link2-installed-in-185));
those are optional. Run the audit and `install-select` against the radio's
actual identity before writing. The updater contains vendor bytes; keep it private.

## 2. Build and flash the XIAO

Use `d47e98b` or later, which reports `remote.granted` for the expiry notice.
Older XIAO builds still work but never show it.

Create your config once. `cp -n` leaves an existing `local_config.h` alone:

```sh
cp -n hardware/xiao-kiss/main/local_config.example.h hardware/xiao-kiss/main/local_config.h
# edit it: WIFI_SSID, WIFI_PSK, a long random OTA_TOKEN; PHONE_MSG_TX 0 keeps it receive-only
```

Build and test:

```sh
out="$PWD/work/xiao-v01"; mkdir -p "$out"
make -C hardware/xiao-kiss host-check
( . "$HOME/esp/esp-idf/export.sh"; cd hardware/xiao-kiss
  IDF_TARGET=esp32c5 idf.py -B "$out/build" -D SDKCONFIG="$out/sdkconfig" build )
```

**First install only**, over USB. This writes the OTA partition layout:

```sh
( . "$HOME/esp/esp-idf/export.sh"; cd hardware/xiao-kiss
  idf.py -B "$out/build" -p /dev/ttyACM0 flash )
```

**Every later update**, over Wi-Fi:

```sh
xiao='YOUR_XIAO_ADDRESS'   # from your router
hardware/xiao-kiss/ota.sh "$xiao" "$out/build/xiao_kiss.bin"
```

An OTA image boots pending and rolls back unless it rejoins Wi-Fi.
`local_config.h` and every built image contain your credentials, so never
upload them.

## 3. Build rx6

```sh
make -C target/modules BUILD="$PWD/work/link4-rx6" "$PWD/work/link4-rx6/link4.bin"
sha256sum work/link4-rx6/link4.bin
```

At `d47e98b` with RX GCC 15.2.0 the image is 5,072 bytes, SHA-256
`b5b40bf7912c29bbbe92682fa1aa5d691ba68cffc4e137f5c4ee289bc2eedaea`. An
independent isolated rebuild matched byte for byte.

Keep `link4.elf` beside `link4.bin`. Every `link0.py` command below reads
its symbols, and `remote-auth`/`remote-revoke` refuse unless the radio holds
that exact build. Rebuild after any change to `target/modules/link0/`.

## 4. Load and reload rx6

One process owns the RTS05 port at a time: stop debug clients, watches and
updaters first. Radio at Home and disarmed.

```sh
img=work/link4-rx6/link4.bin
python3 tools/link0.py status --image "$img"
python3 tools/link0.py load   --image "$img"   # disables the running module, writes, verifies, enables
```

Before the load, `status` prints "different module loaded" for anything
that is not this exact image. It cannot tell which module that is. On a
freshly booted 1.85 companion build it is expected to be link2.

`load` replaces the running module, and refuses with zero writes if
SCI4 is busy (`not idle: 0x8c060 …`). If another link4 build is streaming
under a grant, revoke that build's grant with its own `--image`, wait about
10 s, and load again. **After every radio power cycle** link2 is back:
repeat `load`.

## 5. Renderer

```sh
xiao='YOUR_XIAO_ADDRESS'
head='/path/to/your-head-1.27.bin'
work/venv/bin/python tools/headsim/live.py --xiao "$xiao" --head "$head"
```

The renderer takes the token from `hardware/xiao-kiss/main/local_config.h`
(`--config` to override) and polls every 20 ms. It writes nothing to the
radio. Keep it running while you use the page.

## 6. Grant, expiry and revoke

rx6 refuses all web input, and stays quiet, until granted over the debug cable:

```sh
python3 tools/link0.py remote-auth --image "$img"                # ~30 minutes
```

`--minutes N` (1..240) sets another length. It counts main-loop passes,
so the length is approximate. While granted, MAIN streams the screen,
steps up to 153,600 and polls for input every ~50 ms. Run the checks in
step 7 now, while the grant is live.

**A granted tap is a real head touch.** It can do anything the head can
on the screen shown, including changing settings in MENU and pressing the
APRS AUTO and BEACON buttons. Keep AUTO disarmed, grant only while you are
watching, and revoke when done. MAIN refuses class `1D` hard keys other than
MENU and QUICK, and presses only while the real head's event pair is idle,
for 80–300 ms.

To end it early and release any press still held:

```sh
python3 tools/link0.py remote-revoke --image "$img"
```

When the grant ends by expiry or revoke, MAIN sends one last status frame.
The page then says "remote control expired", MAIN goes quiet, and both
sides fall back to 9600. Run `remote-auth` again to resume; it steps up again.
MAIN also streams in `mirror` mode without a grant (inputs stay refused).
`tools/link0.py mirror`/`quiet` have not been exercised with a link4 image,
so use the grant.

## 7. Verify

```sh
python3 tools/link0.py status --image "$img"
#  link4 fast (153600 baud) … DTC frames N  stalls 0 … fallbacks 0
#  return accepted/errors/invalid A 0 0
curl -s "http://$xiao/api/status" | jq '{speed, granted: .remote.granted, bad: .link.bad, ota_state}'
python3 tools/tap_latency.py --xiao "$xiao" --n 10   # MENU open/close, needs the renderer
```

Expect `stalls 0`, `invalid 0`, `bad 0`, `granted 1` while authorized and
`speed.baud` 153600.

## 8. Before any MAIN update

```sh
python3 tools/link0.py unload --image "$img"
```

`unload` clears the module pointer, releases any held press, then stops
the DTC and SCI4. `tools/update_main.py` refuses remote update entry while
a module is active. After the update, the new image's own boot path decides
what runs. Reload rx6 only if the build is compatible.

## APRSdroid

Use a BLE-capable build: Bluetooth LE, KISS, empty init string. Service
`00000001-ba2a-46c9-ae49-01b0961f68bb`, write `00000002-…`, notify
`00000003-…` (same suffix). The XIAO advertises `ID5100RX`. Keep
beaconing, iGate and frequency control off.

## Network boundary

The XIAO serves plain HTTP on the LAN. Pages, frames, status and the head
block need no token. `POST /api/ota`, `POST /api/head/fb`,
`GET /api/touch/pending` and `POST /api/input` need the `X-Token`.
**`POST /api/touch` and `POST /api/key` do not**: any LAN client can queue a
tap or hard key. MAIN applies them only during a debug-cable grant, so the
grant is the authority for input. The LAN is trusted to see the radio's
screen and heard list and, during a grant, to press its keys. Use it on a
trusted home LAN only. On the link2 autoload path, input is always refused.

## Tested scope (bench radio, MAIN 1.85-E00, head 1.27-000)

- rx5 (same transport as rx6): ~82 min, 251,231 DTC frames, 0 stalls,
  0 fallbacks, return path 3,588 accepted / 0 invalid, through one XIAO OTA reboot.
- rx6 image reproduced byte for byte by an independent isolated rebuild.
- rx6, 2026-12-15: 23,658 DTC frames, 0 stalls, 0 fallbacks, 0 wire_lost,
  return 559 / 0 / 0. 20 of 20 web keys applied. A 1-minute grant cleared
  `remote.granted` after 64 s and fell back to 9600. 19 polls/s measured.
- Web key to change (MENU open/close, n=20): applied median 241 ms, screen
  259 ms, renderer paint 375 ms.
- Input codes captured live: MENU `01`, HOME `02`, DR `03` on Home (`03`) and
  MENU (`06`) screens; QUICK `04` on `1D`. The renderer draws the menu
  screen since the `LiveDrill` fix.
- APRSdroid receive over BLE: live RF frames matched by source and payload.
  The owner reports extensive APRSdroid testing without RF transmission;
  those runs left no receipts here.

Receipts: [STATUS](../notes/STATUS.md) and [LINK](../notes/LINK.md#link4-ram--dtc-transmit-at-153600).

## Open checks

- **RAM-only.** A power cycle drops rx6 and every grant needs the debug
  cable. No resident link4 or on-radio grant exists.
- **PC renderer and private head image** are required for the mirror and taps.
- **Received APRS at 153,600:** drop counts under real traffic were not measured.
- **Tap latency** (~260 ms to a screen change) is spent after MAIN applies
  the press. Faster polling did not change it, and the cause is unknown.
- **Unverified inputs:** HOME on screens other than Home, QUICK outside
  `1D`, long press, dials.
- **Unexplained:** MAIN counted no fallback across an XIAO OTA reboot (rx5).
- **Debug cable** dropped replies twice on 2026-12-15; a retry worked.
- **Power isolation** ([above](#power-the-alpha-limit)).
- **1.85 link2 boot path:** cold boot, warm restart, simultaneous
  power-up, no-peer and late-XIAO behavior are only partly observed
  ([LINK](../notes/LINK.md#boot-loaded-link2-installed-in-185)).
- **Phone messaging TX:** one on-air send on 1.84 with local
  authorization. Independent decode and an ACK round trip remain open.
  Keep `PHONE_MSG_TX 0` unless you are testing it with authorization.
- APRSdroid `ble-uart-profiles` crash when a beacon fires before the link is
  up (`BluetoothLETnc.scala:342`).
