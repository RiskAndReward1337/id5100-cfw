# Current status and evidence

This is the authority for the current checkpoint. README summarizes it;
ROADMAP contains work order; OVERVIEW contains technical contracts. Build-
specific notes retain historical receipts and must not override this page.

## Current checkpoint (2026-12-15)

| Item | State | Evidence |
|---|---|---|
| MAIN | **1.88-E00** (`f1a19ee8…`, from `19ac710`), companion profile with MENU > Modchip, rx7 at boot; disarmed, TX/RX fault 0, sampled readback matched; Modchip page owner-checked on the radio | 2026-12-15 below |
| Head | **1.30-000** (menu slots + FBZ framebuffer mode), `update_head.py` by remote entry; identity read back 1.30-000; Pong rally seen on the head, ~6 updates/s | [HEAD-UI](HEAD-UI.md#framebuffer-mode-investigation-static-2026-12-15) |
| Link at boot | **link4 rx7** (`22bd19f5…`) loads itself at `1D000`: quiet, no grant; companion block `LCB1` at `1E7C0` counting, XIAO heard | 2026-12-15 below |
| XIAO | `504646b` on ota_1, valid (answers the rx7 info request; page points at MENU > Modchip) | OTA 2026-12-15 |
| Mirror and touch | Work while granted, through the PC renderer and private head 1.27 image | [SETUP-v0.1](../docs/SETUP-v0.1.md) |
| Standalone | Build profile without `--link-msg`; not the installed image | [SETUP-v0.1](../docs/SETUP-v0.1.md#the-three-paths) |

Open, by path ([setup open checks](../docs/SETUP-v0.1.md#open-checks)):
1.86: boot with the XIAO absent, late and rebooting; warm restart; unload
then a remote update; the QUICK `update_probe` drill (early boot changed);
an APRS regression pass. After boot `combined.py` showed APRS `off`, RX
idle and 0 frames (1.85 after reboot: ready on A); check in that pass.
link4 rx6: debug-cable grant, PC renderer, APRS drops at 153,600
unmeasured, ~260 ms tap latency unexplained. The RTS05 debug link dropped
replies four times on 2026-12-15; each retry worked.
XIAO power: back-power path not established, no isolation. Phone messaging
TX: one on-air send, no independent decode or ACK round trip. The owner
reports extensive APRSdroid receive testing without RF transmission, with
no receipts recorded here.

## Evidence log (newest first)

### 2026-12-15: Truck standalone MAIN 1.90-E00 candidate, offline only

Last documented truck pair 1.68 / 1.27. Keep head 1.27. Private package
`work/releases/truck-1.90/platform-integrated-1.90.exe` SHA-256
`5102800a0bfa17ffcd98bb24ba337a568dbaf0c9880cf1158d8845008adac669`.
Source `3f8698a`, RX GCC 15.2.0 / binutils 2.44, persistent settings,
head panel, native dial, default channels, reused 122 labels and 716
regional entries from 1.88. No link or Modchip menu. 1.89 was a local
comparison without the lists. Platform, modules, service and UI checks
passed with leak detection disabled under ptrace. Python 333 (30 skipped)
and wire 12 (1 skipped) passed. Audit passed six hooks, UI rev 4, stock
scheduler, unchanged protected tail and other images. Simulated 1.68 /
1.01 / 1.27 / 1.14 selected MAIN only, zero protected blocks.

Owner reported a reboot during voice PTT with AUTO on. Host PTT interruption
and delayed stock release passed. Cause unknown. Live identity, installation,
readback, disarmed status, QUICK probe, A/B restore and RF remain unverified.

### 2026-12-15: MAIN 1.88 (Modchip page fixes)

1.87 on hardware: the Modchip page had no OK button (stock writes `0x23`
in header byte 1 on screen 36, so the page was never marked as a panel)
and BACK/MENU did nothing (stock has no behavior for free screen 36); the
OK touch zone worked and granted. 1.88 (`19ac710`) presents the page as
Version (85) and pops it itself (FFF54081, from the tick). Simulator: the
live block re-run through the fixed code draws a stock-style list with OK.
Installed by remote entry (3,653 frames), sampled readback 97,280 bytes
matched, disarmed, faults 0, rx7 at boot; the owner reports the page works.
Debug replies dropped while the open page kept SCI4 busy; after `unload`
stopped SCI4 they came back. The web head cannot drive this page: rx7
accepts only MENU and QUICK on class-1D screens (the APRS TX guard). Left
as is, by the owner's choice.

### 2026-12-15: MAIN 1.87 + head 1.28 + XIAO 504646b (MENU > Modchip)

Built from `b991e66` (`work/plan187/candidate/work/release/`; audit passed;
install-select: MAIN and CONTROLLER radio-older). rx6 unloaded, then
`update_main.py write` of the MAIN-only `platform-integrated-1.87.exe`
(the combined file is refused there by design: its head differs) by remote
entry: 3,652 frames, closing sum acknowledged, 0 protected blocks. Boot:
1.87-E00, disarmed, faults 0, sampled readback 97,024 bytes matched, rx7 at
`1D000`. rx7 unloaded; `update_head.py --write` of the combined file failed
twice with "no reply" before entry (a dropped debug ack, nothing sent to
the listener; staging the entry utility alone then showed 0 lost acks), then
succeeded: 128 comparisons, 4,129 writes, identity 1.87/1.01/1.28/1.14.
After reboot: disarmed, faults 0, rx7 at boot, companion block `LCB1`
counting. XIAO OTA `bce8a78` → `504646b`, valid. Not yet checked on
hardware: the Modchip page itself, older-head hiding (n/a now), the
QUICK `update_probe` drill (screen-36 handler word changed).

**MAIN 1.86-E00 installed, 2026-12-15.** Owner ran
`work/plan186/install-186.sh` from 1.85 by remote entry. `check-entry`
returned QUICK identity 1.85-E00 and normal NI7O4 (first remote entry on
1.85). After unloading the boot-loaded link2 the write selected MAIN only, 0
protected blocks, 3,643 data frames and the closing checksum acknowledged.
After the reboot the script's first status got no reply (debug link); run
again: version 1.86-E00, disarmed, TX phase 0 fault 0, RX fault 0, main-loop
max gap 10 ms, settings kept (NI7O, 1800 s). `link0.py status` matched the
embedded rx6 at `1D000`: quiet, SCI4 stopped, probe answered (1 accepted, 0
errors, 0 invalid), 9600, no grant. Sampled readback matched 94,464 bytes.
`remote-auth --minutes 5` (after `link0.py` dropped its version list, see
below) stepped up to 153,600 with XIAO `granted` 1, 0 bad, no RAM load.
`link0.py` now gates on an integrated MAIN 1.82-E00 or later plus the
service's `SVC1` cookie, and shows message state when `MSG1` is present.

**MAIN 1.86-E00 candidate, 2026-12-15.** Source `4f44deb`
(`--link-autoload` embeds link4 rx6), built in the isolated snapshot
`work/plan186/candidate` (private) with RX GCC 15.2.0 and the 1.85 flags:
storage, head title and panel, native dial, reused private memory-name and
PNW includes, `--link-msg --link-autoload`. Host checks: platform, modules,
service, 338 Python tests (19 skipped), wirecodec and XIAO host-check
passed. Updater SHA-256
`79c3c4536e49b28ee641211e94ba28be8629f55d47084b0a8e2d5da6ed2a9590`.
Independent audit: protected tail and other CPU images identical, 6 hooks
plus native dial, UI revision 4, stock scheduler site, payload 86,296 B
(1.85: 84,848), RX RAM 4,040 B, embedded link4 5,072 B equal to rx6
(`b5b40bf7…`) with grant, input state and mode zero and the TXI4 vector on
`txrec`. `install-select` and the offline dry run against 1.85-E00 /
1.01-E00 / 1.27-000 / 1.14-000 select MAIN only, 0 protected blocks, 3,643
bulk blocks. Install script: `work/plan186/install-186.sh` (remote entry:
unload, `check-entry`, unload, write, status, readback). Remote entry is now
gated on the installed platform hash, not a version list; a read-only read
of the live 1.85 platform matched the qualified `495edbdf…`. Not done: install, readback, boot and recovery checks, APRS
regression.

**link4 rx6 live, 2026-12-15.** rx5 was reloaded after the power cycle
(rebuilt from `03189e7`, hash matched `06663369…`), then replaced by rx6
(`d47e98b`, link4.bin sha256 `b5b40bf7…`, 5,072 bytes; an independent
isolated RX GCC 15.2.0 rebuild matched byte for byte) with the XIAO on the
same commit by OTA (ota_1, valid). rx6 reports the remote grant as stats
bit1, sends one stats frame when it ends, and polls every ~50 ms at 153,600
(measured 19 polls/s). A live 1-minute `remote-auth --minutes 1` cleared the
XIAO's `remote.granted` after 64 s, then the link went quiet and fell back to
9600 as designed. Health: 23,658 DTC frames, 0 stalls, 0 fallbacks, 0
wire_lost, return 559 / 0 / 0. Tap latency did not improve: n=20 MENU
open/close, applied median 241 ms, screen 259 ms, painted 375 ms (rx5: screen
~210 ms, n=10). Times spread evenly over ~110-300 ms, so the wait is after
MAIN applies the press (stock key handling or the result path), not the poll.
The debug cable dropped replies twice (one recovered, one `no reply`); a
retry worked.

**Rendered demo captures, 2026-12-14.** `tools/headsim/record.py` records
the page's framebuffer (320x128, 1-bit) instead of filming the LCD:
`notes/assets/aprs-side.gif` is a fresh 18 s capture of the APRS side, Last
Heard and a station detail on MAIN 1.85-E00 / head 1.27-000, and
`notes/assets/xiao-page.gif` is the bridge page with its head mirror driven
through the same clip. Taps and panel keys resolve through the head image's
touch decoder; a focus guard has to see the inverted row before SELECT is
sent, so a missed press stops the clip instead of acting on a button. The
menu and About GIFs are still camera captures. The class `06` menu fault was
Unicorn 2.1.4 losing Thumb IT state under the drill's memory-read hook;
`live.py` now renders without that hook (`LiveDrill`) and draws the menu, so
both can be re-recorded.
Evidence and the reproduction are in [the mirror notes](LINK.md#display-mirror).

**Web remote control live; link4 partial, 2026-12-14.** link3 applies web
taps and HOME/DR/MENU/QUICK as `[shown screen class, key]` (live captures:
MENU `01`, HOME `02`, DR `03` on screens `03` and `06`). After the XIAO reply
pacing and UART latency fixes the return path went from 15 accepted / 22
invalid to 39 / 0 per 20 s, and 15 of 15 web inputs applied. link4 first
load (image from `f35e1e3`, loader `83710d0`): it stepped up to 153,600, the
DTC sent 10 frames, then one frame did not finish within 256 passes and MAIN
fell back to 9600 with the XIAO following (`switches 1`, `fallbacks 1`,
`wire_lost 1`). The `f094c7e` build, which edited the live descriptor to
recover, was withdrawn unloaded after review. The snapshot build (`ae32855`)
stepped up 6 times, sent 254 DTC frames and stalled 6 times, each snapshot
identical: SAR at byte 1 (no DTC transfer), TIE/IEN0/ISELR232 set, IR232 0,
SSR `84`, so routing was correct and no TXI was raised. That refutes the
routing hypothesis: TIE was set after the TDR write, and a stock interrupt
between them let byte 0 reach the shift register first, so the TDRE edge came
before TIE. Fallback and recovery worked every time. rx4 (`8f66fa8`) masked
interrupts around the TDR write and TIE; it sent 38 DTC frames and stalled
with the same snapshot, so the SCR access can still land after TDRE rises.
rx5 (`03189e7`, sha256 `06663369…`) sets TIE before the TDR write. Live
(window 4): one step-up, then 1,579 DTC frames with 0 stalls and 0
fallbacks on MAIN; return path 24 accepted / 0 invalid at 153,600 (first
evidence for the open-drain XIAO → MAIN direction at speed). A 31 s XIAO
sample stayed at 153,600 with fallbacks flat, ~44 display commits/s, 0 bad,
0 wire_lost. After ~82 min MAIN showed 251,231 DTC frames, 0 stalls, 0
fallbacks and 3,588 / 0 invalid on the return path. Web key to paint
(`tools/tap_latency.py`, MENU open/close, n=10): screen change on the XIAO
median ~210 ms, renderer paint ~310 ms, plus 0-150 ms for the page's poll.
XIAO Wi-Fi power save off (`8d10e48`, status `ps` 0) cut HTTP round trips
from ~83 to ~26 ms; renderer interval 20 ms cut screen-to-paint to ~90 ms.
Not yet shown: APRS traffic
([link4](LINK.md#link4-ram--dtc-transmit-at-153600)). At ~19:19 MAIN went
silent (XIAO fell back to 9600, no frames since); the debug cable had been
unplugged at 19:11 and a radio power cycle, which drops the RAM module, is
the likely cause. Not yet reloaded. The mirror had already stopped at ~18:47,
consistent with the remote grant ending (quiet mode streams only while
authorized). The loader now refuses
remote-auth/revoke unless the installed module matches `--image` byte for
byte in its read-only sections.

**MAIN 1.85-E00 installed, 2026-12-14.** Owner ran the MAIN-only update
from 1.84 in window 6. All 3,637 frames and closing checksum acknowledged.
NI7O4 returned disarmed, APRS off, no pending request or RX/TX fault.
Sampled readback matched 92,928 bytes including the changed blocks.
[Boot-loaded link2](LINK.md#boot-loaded-link-link2-in-185-link4-from-4f44deb) appeared at
1D000 without a host load. One accepted reply, zero errors or invalid
replies, SCI4 stopped, phone disconnected and messaging unauthorized.
After a separate owner reboot, read-only status before any host probe
showed link2 at 1D000, 43,116 passes, one accepted reply, one AX.25
frame forwarded, zero losses/errors, phone disconnected, APRS ready on A,
disarmed and fault-free. Simultaneous power loss of both devices unconfirmed.
The queued-message fixes have host coverage only.

**1.84 remote entry verified, 2026-12-14.** After link2 unload, the
message-aware 276-byte utility (SHA-256
`c82cb943eb3f77d1b8f78a83cda879d7a124c2079d3a08968a5e78bf5f68cc31`)
returned the expected QUICK identity and normal NI7O4 resumed. The 1.85
offline dry run using that identity selected MAIN and zero protected blocks.
No firmware write. The updater now pins this utility for 1.84.

**MAIN 1.84-E00 installed, 2026-12-14.** 1.83 → 1.84 by remote entry.
The `check-entry` round trip passed first, which is the first live proof of
1.83 entry. The dry run selected MAIN only with 0 protected blocks, and the
owner ran the write. Quick checks: NI7O4, disarmed, no fault, nothing
pending, message state `MSG1` present and not authorized. Full readback was
skipped. link2 is loaded quiet. XIAO `ad342f9` (phone messaging built in)
and APRSdroid `7922e18` are installed. BLE failed to establish until the
XIAO's external antenna was connected: the Pixel heard advertisements but
logged `GATT_CONN_FAILED_ESTABLISHMENT`. With the antenna, Wi-Fi RSSI went
from -77 to -37 dBm.

**First phone message on air, 2026-12-14 09:01.** This was a live antenna
test with the owner's go-ahead, so authorization was revoked right after
the transmission. Two APRSdroid "send position once" beacons were refused
by the XIAO as not messages (`not_message`), and nothing keyed. Then the
message "Test" to NI7O-9 went through queued → offered → accepted → sent,
in about 1 s after `M`: one runner frame, no fault, tokens 3 → 2. `D`
followed immediately, so APRSdroid's retries could not key the radio. No
digipeated copy appeared in the XIAO's 128-frame ring, and the radio cannot
hear its own transmission. Independent decode (aprs.fi or Dire Wolf) and an
ACK round trip with a second station remain open.

**Duplex link, 2026-12-14.** MAIN 1.83 with the [link1 RAM module](LINK.md#link1-ram-build--duplex-status)
and XIAO link1-01 (OTA slot 1, valid) exchanged 18 acknowledged status
polls across two module builds. The revised module is in quiet mode.
The RAM module must be reloaded after reset. The browser display requires
mirror mode.

**Pixel 10 Pro XL follow-up.** Installed the matching-signer debug APK
(versionCode 2026121400, SHA-256
`5b97b8c02a9bb047d9cd32fa48af6b2bbe206c7933ddda2c3f345dab5c065d80`)
in place. APRSdroid negotiated MTU 256 and subscribed to BLE KISS. A
63-byte notification decoded to a packet matching XIAO frame 23 (60 bytes)
by source and payload prefix. One extra probe returned phone=1, with
17 accepted replies on this module, zero UART errors and zero invalid.
SCI4 stopped again at idle. MAIN counted 111 forwarded, zero lost,
APRS ready, AUTO off and zero TX frames. The app logged a successful
BLE write. The XIAO discards writes. No RF delivery was tested.

**Internal UART, 2026-12-13.** The [XIAO ESP32-C5 wired test](HARDWARE.md#xiao-esp32-c5-wired-test)
passed both directions at 9600 8N1 in RAM. After a byte-order error and
radio restart, MAIN received A5 36 43 35 from D6. Idle checks passed.

**BLE KISS bench build.** [ID5100RX](../hardware/xiao-kiss/README.md)
compiled for XIAO C5 and NI7O4 RAM. Host framing and simulated SCI4
checks passed. The XIAO image is flashed and verified, and the phone
connects over BLE. The NI7O4 modules run from RAM at `1D000`. At 17:14
APRSdroid (`ble-uart-profiles` build) received a live RF frame over BLE
LE SC: `K1NOT-10>APGRWO,K1RPN-10*,JUPITR*,WIDE2:!R6CVR/T{m#...`. The
radio side had forwarded 13 frames with 0 lost. Still open: a sustained
soak, closed-case range, and APRSdroid's null-pointer crash on beacon
send when no link is up (`BluetoothLETnc.scala:342`).

**XIAO Wi-Fi and OTA, 2026-12-13.** The XIAO runs BLE KISS together with
a station on the home Wi-Fi, a web map and heard list,
and token-gated OTA with rollback. USB was used once to install the new
partition layout. The first OTA (`ota_0` to `ota_1`) took 40 s, and BLE
and frames resumed. See the [XIAO README](../hardware/xiao-kiss/README.md#wi-fi-web-ui-and-ota).
Radio-side debugging and module loads still require the RTS05 cable.

**Previous live head screen, 2026-12-13.** The `link0` RAM module replaced kissrx.
It streams the 0x444-byte head display block and APRS frames to the XIAO
over [link v0](LINK.md). `tools/headsim/live.py` renders the block through
the 1.27 head image and posts the pixels back, and the web page shows the
radio's screen. It matched the radio's Home screen with 0 bad frames.

## MAIN 1.83-E00 installed · head 1.27-000 unchanged

On 2026-12-14 the 1.82 sampler fault recurred with the old link0 pointer,
stopped timer and both DMA channels enabled. A guarded RAM stop and
coordinator restart recovered the actual radio, followed by normal DISARM.
No joint power cycle or soldering was needed. See the
[register evidence and remaining electrical questions](APRS-RX.md#known-bug-a-leftover-sampler-latches-rx_fault).

1.83 applies that ownership check during integrated receiver init and
stop. The post-QUICK reset clears MOD_PTR even if the earlier platform
entry did not run. A deliberate reproduction of the original startup
condition on 1.83 remains open. The USB power path was not isolated.

The isolated work/recovery183 build used eb9599e plus the local recovery
changes, RX GCC 15.2.0, persistent settings, head panel/title and native
dial. The private builder reused both generated 1.82 includes (memory
labels and PNW directory). No new codeplug import. Platform, modules,
core, service and Python checks passed (322 tests with 19 skips, plus
12 wire tests with 1 skip). Independent audit verified six hooks, UI rev 4,
78,408 payload bytes, 4,040 RX RAM bytes and unchanged protected tail and
companion images. The platform and 276-byte update utility matched 1.82.

The 1.82 remote entry round trip returned NI7O4. First write attempt
lost a debug reply before updater entry. After idle and identity checks,
the native writer selected MAIN only and sent zero protected blocks.
3,612 frames and checksum C32D were acknowledged. MAIN returned as
1.83-E00, NI7O4, disarmed, APRS off, no RX/TX fault or pending requests.
The 86,528-byte sampled readback matched.

- Updater SHA-256 `9d1ef8ed9292e2c2a0b30efe2e55e06a935b3700292f76ae532985ed0bc76434`
- MAIN SHA-256 `c3df9aa37391d0fe1c1dbc508e2576c28176fa44fb782109151ed9b66e37863c`

### Standalone feasibility check · offline only

[Migration plan](MODCHIP-PLAN.md). In private work/standalone-review.taTmZf
the baseline is eb9599e629596ec7ca6d298fb456544a4d89ddec plus
standalone-183.patch (the three receiver recovery files from recovery183).
RX GCC 15.2.0, E8 input, persistent settings, APRS head panel and native
dial. No private memory or PNW files, ESP-IDF or hardware/xiao-kiss tree
at its source path. The first synthetic trigger 9.99-E00 failed the patcher
diff guard. The separate offline-only 1.98-E00 audit passed six hooks,
UI rev 4, protected tail and companion images unchanged, 54,748 payload
bytes and 4,040 RX RAM bytes. Install selection was MAIN only for a
simulated 1.82/1.01/1.27/1.14 identity. Neither image is a release or for
installation. No device changed. Head 1.27 and no-board bench tests remain.

SHA-256 receipts:

```text
efa50582ae9360b4cc01e7f2e4227473c4fa11e9940acc6923e3970d0a9d15b5  standalone-183.patch
601162016fbe4da1db4e60e4f6689734e650fa73431a894927a61b54101104af  integrated.bin
794f06395f8280be3c67ef05d76d4ef6242a1a86104c08836f8df595e4002928  offline updater
f51d04fd6070b9722e66cf56e9d60cfa37a9b19779ca585c680c5761a62bfada  M_app.bin
```

## Previous MAIN 1.82-E00 · head 1.27-000

The 1.80 remote entry round trip passed with the same 276-byte utility
and 32-byte debug transfers. The live listener reported 1.80-E00 /
1.01-E00 / 1.27-000 / 1.14-000. The native updater selected MAIN only,
sent zero protected blocks and received acknowledgments for 3,611 frames
and checksum `6B95`. NI7O4 returned on 1.82-E00 with head 1.27-000,
RUN1 rev 4, APRS off, disarmed and no RX or TX fault. Station settings
matched. Readback compared 24,064 bytes before a timeout at `FFFD2AF0`.
Receipts are in `work/back-182/install/`. Physical Back behavior and
the power-on QUICK recovery drill remain unverified.

## Previous MAIN 1.80-E00 installation

[Native APRS](APRS-DIAL.md) now occupies the focused side of dual-watch
Home. One side at a time. F3 toggles the mode and the owning dial changes
channels. The other dial stays stock. AUTO and BEACON follow the confirmed
owner on the built-in 144.390 channel. They wait for stock TX selection
when focus is elsewhere. The two 9600 channels and optional imported banks
are receive only. A channel change or exit cancels pending requests and
disarms AUTO. See the [bench checklist](../docs/TESTING-1.80.md).

**Installed radio.** The RTS05 radio was running 1.73-E00 with AUTO
armed at install time. Disarmed it before entry and confirmed idle, no
queued beacon and no active RAM module. The 1.73 and 1.71 startup gate,
listener, runner layout and 276-byte RAM utility matched. A non-writing
remote entry cycle verified the installed versions and returned to NI7O4.
The live listener reported 1.73-E00 / 1.01-E00 / 1.27-000 / 1.14-000.
The native updater selected MAIN only, acknowledged 3,611 frames and
checksum `5CE7`, and sent zero protected blocks.

After reboot NI7O4 returned with MAIN 1.80-E00, head 1.27-000, RUN1
revision 4 and APRS session revision 1. Boot was idle and disarmed,
APRS off, no owner, zero queued requests and no RX or TX faults.
The live dial hook sample at `FFF3B6E4` matched the unpacked image.
Readback matched 86,272 sampled MAIN bytes. At 299 seconds the operator
had APRS running on A, channel 1, 1200 baud. The receiver reported two
frames, zero overruns and no faults. AUTO remained off and TX frames zero.
Reported station settings matched. The former TX and RX band fields
now report no side until APRS starts. Receipts are in
`work/native-180/install/`.

**Build.** Isolated source snapshot in `work/native-180/` based on
`63cb64c781dcf84ba49cdd3d6446decb37f5a6e7` plus working changes.
RX GCC 15.2.0, binutils 2.44, persistent settings, APRS head panel,
native dial, default channels, 716 repeater and 122 memory labels.
The private include hashes match 1.73. A clean build under
`work/native-recheck/` matched the updater byte for byte.

- Updater `work/native-180/work/patcher/platform-integrated-1.80.exe`
  SHA-256 `11343044ce3efc0c3da1b4c37b8217771dcf9f642917c83c270e282f59139ab4`.
- Unpacked MAIN SHA-256
  `503f3c060ffbebe9223c7a7449a6d64e6272945bb89930c70ca6e34792ae124f`.
- Independent audit passed six hooks including the new dial hook, API
  targets, RUN1 revision 4, unchanged scheduler, protected tail and other
  CPU images. Payload 78,132 bytes. RX RAM 4,040 of 4,096 bytes. Offline
  selection against 1.73 / 1.01 / 1.27 / 1.14 chose MAIN only, zero
  protected blocks. A separate two-row custom bank compiled and audited.

**Host checks.** Platform, modules, core, UI and service passed with
leak detection disabled. Python and wire tests passed 310, skipped 20.
The head 1.27 simulator checked 11 panels and six home views including
A/B, UHF and move prompts. The opposite half matched stock and damaged
records fell back to stock. Full 1.73 display RAM replay passed for two
CRC-valid captures, including a QUICK overlay and the dual-memory screen.
All six candidate home lists passed over both captures. The unmodified
second read had a mismatched CRC and fell back to stock. A fresh complete
read passed. Simulated previews are in `work/native-180/replay3/`.
See [display replay](APRS-DIAL.md#display-replay) for conditions.

**Known issue on 1.80.** The owner saw Back from Last Heard
restore the original repeater on A. A host test reproduces the failure
when the screen stack reaches Home before the dual-watch display flag
returns. The 1.82 change keeps display readiness separate from the
radio mode. Both sides retain the session in the regression test.

**Back fix, 1.82-E00.** Same source base, RX toolchain,
private inputs and configuration as 1.80 with the Back fix. The separate
1.81 trigger was used for the private bank test. In `work/back-182/`,
UI, platform, modules, service, core and head simulation passed. Python
and wire suites passed 311 with 20 skips. Independent audit confirmed
six hooks, unchanged protected and companion images, 78,096 payload bytes
and 4,040 RX RAM bytes. Dry run selected MAIN only against 1.80.
Updater SHA-256 `bc44e06100a617ebb87cdc085c0c5e2b33df98c241243a82be40629de8f03c1d`.
MAIN SHA-256 `6ace7750617cef36bd47de15b37496b7e6c99754ae3851b8e328a60322ed1774`.
See the installation evidence above.

**Pending on hardware.** Check physical dial isolation, temporary FM
tuning and restoration on both sides, B ADC sharing and CRC-good reception,
9600 decoding and voice coexistence. The new hook requires the no-write
QUICK drill after installation. TX remains unqualified on this build.
There is no background TX selector override or live codeplug bank import.

## Previous MAIN 1.73-E00 installation

Removed Waterfall, its sampler, Truck, Driving options and the replacement
home layouts. Dual watch keeps the APRS side. Radar view now toggles
North up / Track up directly. [Channel mode](APRS-RADAR.md) from 1.72
still needs live tuning and restoration checks. The controller remains 1.27-000.
No head update, settings write or TX test.

Isolated snapshot `work/trim-173/` from
`215641a15d439a7291256ab753eeff4c53d04263` plus working changes.
RX GCC 15.2.0 / binutils 2.44, persistent settings, APRS head panel and
unchanged private 716 repeater / 122 memory label inputs.
Updater `work/trim-173/work/patcher/platform-integrated-1.73.exe`
SHA-256 `9dd22bc6c579cc0322981c4f546aa12ca8b5ffa968421f50e8c109e9990f0edd`.
MAIN SHA-256 `b05edf2980a5ba05ced8aed465aa2a052f1546fa17b3f90afd4ffce545e10392`.
UI and service checks passed with leak detection disabled. Head 1.27
simulation passed 11 synthetic panels. Independent audit passed with
73,980 payload bytes, 4,040/4,096 RX RAM, RUN1 rev 4, five checked hooks,
stock scheduler, unchanged protected tail and companion images. Offline
selection against 1.71 / 1.01 / 1.27 / 1.14 chose MAIN only. Platform,
modules, service and core checks passed. Python and wire suites total
280 passed, 20 skipped. Clean rebuild in `work/trim-173/install/rebuild-MUPk/`
matched the updater byte for byte and passed independent audit.

Remote entry from 1.71 with 1.27 head passed a no-flash round trip
with an isolated head-aware check. A RAM upload acknowledgement timed
out before writing. The host verified the entire 276-byte utility at
1E400 in 32-byte reads before calling it. Live listener reported
1.71-E00 / 1.01-E00 / 1.27-000 / 1.14-000. The native installer selected
MAIN only, 3,594 frames and sum 7469 acknowledged, zero protected blocks.
NI7O4 returned with 1.73-E00, RUN1 revision 4, disarmed, no faults
and matching APRS settings. Readback matched 81,664 sampled bytes.
At 270 s TX remained disarmed with zero frames or pending requests, no
RX/TX faults or overruns, GPS invalid and RX idle. Head rechecked 127000.
Home showed A at 440.800 FM with boot profile 0 (144.390). No channel
change attempted. Logs in `work/trim-173/install/`.
Remote update entry from 1.73 itself remains untested.

## MAIN 1.72-E00 previous offline build

At the time of this build the radio ran MAIN 1.71-E00 with head 1.27-000.
Live 1.71 diagnosis saw A at 144.390, GPS valid, 34 cumulative frames
and an empty Last Heard table. A separate read showed decoder index 1
(144.350). Later, A and the decoder both reported channel 3 (440.800).
The first combination inhibits reception. The observations were sequential.

[APRS channel mode and Radar](APRS-RADAR.md) use the existing head.
No 1.72 installation or active tuning test yet. Stock tuning, rollback,
physical dial ownership and actual reception across band changes need
bench confirmation before promotion. No TX or settings writes performed.

Isolated snapshot `work/dial-172/`, base
`215641a15d439a7291256ab753eeff4c53d04263` plus local changes.
RX GCC 15.2.0 / binutils 2.44, persistent settings and head panel,
same 716 repeaters and 122 labels as 1.71 with matching include hashes.
Updater `work/dial-172/work/patcher/platform-integrated-1.72.exe`
SHA-256 `d67808e795af8b64aab9da1f670c82fbe97a7a5275b6eb08633146cb927d47d7`.
MAIN SHA-256 `26623bb7e6e7b6057cdb655ed999f91deee367b29abaf0ea1c97094f9b6d39ed`.
Independent audit passed with 77,516 payload bytes, 4,076/4,096 RX RAM,
RUN1 rev 4, five hooks checked, stock scheduler, unchanged protected tail
and companion images. Offline MAIN selection from 1.71 / 1.01 / 1.27 /
1.14. Platform, modules, core, service and UI passed. Python 280 passed,
20 skipped across both suites. UI rerun after final edits. Head 1.27
simulation passed 15 synthetic panels including channel 3 and radar zoom.
Logs and synthetic previews in the snapshot.

## MAIN 1.71 recovery and installation

Before writing, the attached radio replied NI7O4,
disarmed and fault-free. The live listener reported 1.68-E00 / 1.01-E00 /
1.27-000 / 1.14-000. The native writer selected MAIN only, then exited
with status 143 after logging 512 verified frames. No closing checksum or
reboot receipt. Identity probes got no reply before power cycling. The same cable then
returned the resident server's placeholder identity. A fresh native MAIN
write from that server acknowledged all 3,601 frames and checksum 6970.
Zero protected blocks sent. NI7O4 returned with MAIN 1.71-E00 and head
1.27-000, RUN1 revision 4, disarmed and fault-free. Readback matched
83,456 bytes including every block changed from stock. At 270 s, GPS
valid, RX 12 frames with zero overruns, TX disarmed with zero frames
and nothing pending, both faults zero, APRS settings unchanged. Receipts
in `work/drive-171/install/`. The cable identifies neither bench nor truck.

**MAIN 1.71-E00**, existing head 1.27. [Driving pages](DRIVING-PAGES.md)
and [radar](APRS-RADAR.md) cover controls, history and remaining limits.
Isolated source snapshot at `work/drive-171/`, base
`215641a15d439a7291256ab753eeff4c53d04263` plus working changes.
RX GCC 15.2.0 / binutils 2.44, persistent settings and APRS head panel.
Owner inputs compiled to 716 WA/OR repeater entries (2022 export) and
122 distinct receive frequency labels. SHA-256 of generated files
`pnw_records.inc` = `37f1d6737ca33f44290c6cc228b86307f34cb1b29085acf5319d8b58a41741bc`,
`memory_names.inc` = `2acc59f2f350fa5f9814f75afe02f71c89f22a8f81e9968ff72657fcbd8e66fb`.
Updater `work/drive-171/work/patcher/platform-integrated-1.71.exe`
SHA-256 `53ce94790fa8192e4450e9adbe9cd5c889a461734e29e8f559b695211492e7c6`.
Independent unpack audit passed. Protected tail, other CPU images and
scheduler stock. 75,720-byte payload and 4,056/4,096 receiver bytes.
Driving state uses 1C940..1CBBF within the existing settings reservation.
MAIN SHA-256 `a5414f9f349e7a1a1d2a53dfd6ec3ddf8f64efdb8e066a33bba94c5970cb93e2`.

Core, platform, module, UI and service tests passed with leak detection
disabled. Python 278 passed / 20 skipped plus two separate import tests
passed. Simulator rendered twelve panels with stock rail and corrupt-data
fallback, plus Truck home with stock top/bottom and corruption fallback.
Dire Wolf decoded a generated 9600 baseband fixture with zero bit repair.
Logs in `work/drive-171/work/`, synthetic previews in `work/drive-preview/`.
Physical UI, dedicated RF and APRS-IS checks remain open. Alternate channels remain
RX only. No automatic tuning, stock sweep acquisition or raw touch support.

## Previous offline builds

**MAIN 1.70-E00** includes the 1.69 work and [six driving pages](DRIVING-PAGES.md).
Isolated working-tree snapshot based on `215641a15d439a7291256ab753eeff4c53d04263`,
RX GCC 15.2.0 / binutils 2.44, persistent settings, APRS head panel,
38 private directory records. Generated include SHA-256
`25a9d54bfbf4be34fc3d3afe74b6344bd5dec2e257242e121a1bf1be63822b65`.
Updater `work/road-170/work/patcher/platform-integrated-1.70.exe` SHA-256
`ded3bceeb392e1f9230525758cfc2f31750ab002e53c21f44ef4fab947d28bcb`.
Independent audit passed, 49,312 payload bytes, 4,056 of 4,096 receiver
RAM bytes used, stock scheduler, protected tail and other images identical.
MAIN selection against recorded 1.68-E00 / 1.01-E00 / 1.27-000 / 1.14-000.
Core, platform, service, module and UI checks passed, ASan leak detection
disabled under ptrace. Python 278 passed, 20 skipped including wire suite.
Head 1.27 simulation passed stock rail and corrupt-record fallback on all
six synthetic blocks. Receipts under `work/road-170/work/`, previews under
`work/road-preview/`. No fresh identity, flash, live UI, RF or APRS-IS test.

## Previous offline candidate

**MAIN 1.69-E00** with existing head 1.27 adds [Radar and PNW receive
profiles](APRS-RADAR.md). No radio action. Isolated tree at
`work/pnw-169/`, based on `215641a15d439a7291256ab753eeff4c53d04263`
plus working changes. RX GCC 15.2.0 / binutils 2.44, persistent settings
and APRS head panel. Updater `work/pnw-169/work/patcher/platform-integrated-1.69.exe`
SHA-256 `d3ae3f4fb39cf118321cce70e8744abbc1118e3533cb9e80819dce85820d1b6b`.
Independent audit passed, 41,296 payload bytes, 3,872 receiver RAM bytes,
protected tail and other images identical. MAIN-only selection against
1.68-E00 / 1.01-E00 / 1.27-000 / 1.14-000, no fresh identity.
Platform, core, modules, UI and service checks passed. Python 267 passed,
19 skipped, wire codec 11 passed, one skipped. ASan and UBSan enabled on
sanitized targets with leak detection disabled due to sandbox ptrace.
Host G3RUH model recovered 16/16 and rejected two bad FCS frames.
Head 1.27 simulation with synthetic contacts rendered `work/pnw-169/radar.png`.
No live UI, sampler, RF or APRS-IS acceptance for this candidate.

## Previous 1.68 checkpoint

The **truck radio** ran **MAIN 1.68-E00 with head CONTROLLER 1.27-000** (MENU >
APRS, Last Heard page with AUTO/BEACON buttons, About), written over the cable
on 2026-12-10 from MAIN 1.58 / head 1.25: MAIN 3,455 frames, sampled readback
46,080 bytes; head 4,129 writes, checksum acknowledged (`work/releases/main-1.68/`
`a64ca315…6fc6`, `work/releases/aprs-menu-1.68/` `930059ea…669b`, head image
`fd1d676a…1106` identical to the bench's). Disarmed, fault 0, saved settings
kept. Not yet run: the QUICK probe drill (1.66 changed screen 1's page-handler
word) and the setting-editor title check for label row 1.

The bench radio ran **MAIN 1.68-E00 with head CONTROLLER 1.27-000** (same images;
1.66 then 1.68 MAIN, head 1.27, all with sampled readback; owner saw MENU > APRS
open Settings). Before that it ran MAIN 1.65-E00 with head 1.26-000 (draw-list
executor) and NI7O4 debug at 9600 baud, 1.60 and 1.26 written over the cable on
2026-12-10 (MAIN 3,444 frames, sampled readback 41,984 bytes; head 4,128
writes, checksum acknowledged; disarmed, fault 0). Remote entry is now
qualified from 1.60 (entry utility rebuilt from 1.60 source is byte-identical).
On hardware the APRS side drew but flickered: stock screen rebuilds clear
block +0x008..+0x43F and the sender runs before MAIN's tick
([MAIN-LINK](MAIN-LINK.md#delta-sender-fun_fff8f980)). **MAIN
1.61-E00** (`work/releases/main-1.61/`, `ed70e324…b884`) shortens the four
clears to stop at +0x33F; audit and install-select (MAIN vs 1.60/1.01/1.26/1.14)
passed. Installed the same day (3,444 frames, sampled readback 42,752 bytes,
disarmed, fault 0); live and shadow records then held across 15 s of
sampling with no cleared frames. The owner confirmed calls and the side on the
head, but the full-half invert on a new station was distracting while driving.
**MAIN 1.62-E00** (`work/releases/main-1.62/`, `d2f857e2…51b5`) highlights only
the new callsign line (the own-beacon card inverts only its title); installed
the same day (3,444 frames, sampled readback 42,752 bytes, disarmed, fault 0,
record present). Remote entry qualified through 1.62.
**MAIN 1.63-E00** (`work/releases/main-1.63/`, `335f002b…09ce`, source `e2040e8`):
one APRS list (Beacon now, Auto TX, stations, Settings, Status), five-row
lists without help text, miles/km (miles default), plain `APRS` F3 label and
an About page on the radio's Version page. Host suites and the head
simulator passed; installed the same day (3,447 frames, sampled readback
43,520 bytes, disarmed, fault 0, units mi, F3 `APRS `, home record present).
Owner check: About liked; the list mixed TX controls into Last Heard and the
knob stopped. **MAIN 1.64-E00** (`work/releases/main-1.64/`, `7775eea5…c3d8`,
source `d5384ba`): Last Heard page with AUTO latch and BEACON buttons on the
stock touch zones 1D:0A / 1D:0C, knob restored, Settings/Status behind Menu.
Host suites and the head simulator passed; installed the same day (3,452
frames, sampled readback, disarmed, fault 0). Remote entry qualified through
1.64. The button touch zones are simulator-proven only: the bench head has no
touch, so they need the truck or a repaired ribbon.
**MAIN 1.65-E00** (`work/releases/main-1.65/`, `ea6f0300…c055`): distances
follow the radio's Units > Altitude/Distance (`138FB`, live `01` ft/mi) and
the Distance row is gone; installed the same day (sampled readback, disarmed,
fault 0). Native MENU integration is mapped, not built: [MENU-NATIVE](MENU-NATIVE.md).

Before that, its front keys (MENU/HOME/DR/QUICK) and touch produced no events
at 0x12046 while the dial, GPS and mic keys worked. Restoring the stock head
(pinned 1.59 package, 4,122 writes, identity 1.21-000) did not change it, so
the fault is hardware: suspected front-panel ribbon from an earlier teardown.
Touch and front keys are still dead; the owner drives the radio from the mic.
On 2026-12-08 the radio was found on MAIN 1.36-E00
(NI7O2), installed to 1.58 from physical QUICK with the native writer, then
to 1.59 over the cable with `--enter-with`. Each write: 3,415 frames and the
closing sum acknowledged, 0 protected blocks, readback matched 34,560 bytes,
disarmed and fault-free after reboot. APRS opens from F3. 1.59 artifact
sha256 `ad386fb7…e467` (`work/releases/main-1.59/`).

The 1.58 MAIN plus 1.25 head pair (panel layout, Menu/OK/Apply controls) was
installed on the truck radio on 2026-12-05 with both native tools. On
2026-12-08 the bench radio's head went from stock 1.21 to 1.25 over the cable
(`--enter-with` from 1.59): 4,129 writes and the checksum acknowledged,
identity 1.59-E00 / 1.25-000, disarmed and fault-free after. Head bytes are
identical to the truck's 1.25; package sha256 `0c453e87…1626`
(`work/releases/panel-1.59/`). The previous MAIN 1.57 and head 1.24 pair is pinned as the rollback
([rollback](../docs/INSTALL.md#rollback)). The individual confirmation and
Back paths still need a recorded panel test.

**Candidate MAIN 1.60-E00 (built 2026-12-09, not installed):** owner drive
feedback on 1.59. Adds the Monitor default page (status plus the newest three
stations) and moves settings to Menu → Station setup. The counter dashboard
becomes Status details. F3 shows **APRS!** while a due beacon waits on TX band
or frequency. Fault recovery: ARM or DISARM clears a latched fault once the
TX path is idle, and the page labels it "CLEAR FAULT + ARM". Key and route
timeouts with AUTO armed retry after 60 s, at most three an hour. Faults
taken while keyed stay latched. MAIN only; head stays 1.25. Host suites,
clean build, audit and install-select passed (MAIN selected against 1.59 /
1.01 / 1.25 / 1.14). The current MAIN artifact is the APRS-side build below
(`work/releases/main-1.60/`, `ed99281f…8930`, source `c017a71`); earlier 1.60
images were never installed and are superseded.
Not yet checked on the head: Monitor layout, the `!` glyph in the label,
menu paths. Still open from the same drive: an automatic burst drops the
page to home (likely stock's TX-time pop; unconfirmed).

**Candidate APRS side: MAIN 1.60-E00 + head 1.26-000 (built 2026-12-10, not
installed).** Adds the APRS side on dual-watch home and the draw-list head
([APRS-UI](APRS-UI.md#aprs-side), [HEAD-UI](HEAD-UI.md)). MAIN also keeps the
1.60 Monitor, `APRS!` badge and fault recovery above. Evidence is host and
simulation only: all host suites pass; the packed head runs through the real
head receive, publish and paint code in Unicorn, matching the 1.25 panel
pixel-for-pixel on six page kinds, drawing six home states on the correct
half, and falling back to stock on a corrupt record. MAIN audit clean,
private RAM 3,800/4,096 B; head cave 804/936 B, boot and trailer identical.
Install-select picks MAIN against 1.59 / 1.01 / 1.25 / 1.14, then CONTROLLER.
Two independent reviews (safety, operator behaviour) were fixed in
`c017a71`: the side needs head 1.26+, ROUTE faults no longer auto-retry,
clock-fault commands drop, own-beacon detection names the real digipeater.
Artifacts from `c017a71` (`BUILD-INFO` in each folder):
`work/releases/aprs-side-1.60/` (package `378b8329…eb69`, head image
`247edd2a…2dc3`) and `work/releases/main-1.60/` (MAIN only, `ed99281f…8930`).

Before flashing, on the current 1.59 and read-only: capture the block tail
at home while switching dual-watch, tuning B, opening menus and the scope.
`python3 tools/dbg.py capture -r 0xfd4:256 -r 0xce9:1 -r 0xcfc:1 --every 0.5
-n 240 -o work/aprs-side/tail-1.59.log`. It must stay all zero; any stock
write there means do not flash. Not yet seen on hardware: the APRS side
itself, tap-to-open, event inversion, font fit, and RX on band B (absent).

**Foreground hang, 1.58 (2026-12-08):** the MAIN watchdog is off at runtime
(TCSR `18`, TCNT static). A 2.32 s unkeyed main-loop hang did not reset the
radio. An owner-authorized keyed hang (144.390, low power, dummy load) held
the main loop 3.22 s with no reset; the stock TX path (`12422`=`C0`) and
request (`11FF0`=`40`) were unchanged afterwards, and the module's release
cleared them. RAM evidence only; the RF indicator was not recorded. Receipts:
`work/hangtest/20261208-*`.

**Dead-man, 1.59 (2026-12-08):** an unkeyed 2.32 s hang did not reset; the
CMT0 IRQ measured it as 2330 ms, so the IRQ runs through a foreground hang.
An owner-authorized keyed 11-unit hang (144.390, low, dummy load) ended in a
reset: 4.51 s silent including boot, back on 1.59 at 3.3 s uptime, disarmed,
fault-free, TX path `00`. How fast RF dropped at the reset was not recorded.

## Operating evidence

**RF to APRS-IS, 1.42:** owner-supplied APRS-IS detail
`NI7O-9>AP5100 via WIDE1-1,qAR,W7ACC-10` at 2026-12-04 10:17:16 PST, heard
direct at 12.6 miles, position matching the measured beacon; an earlier
report went through K7NWS-2. This is station evidence, not our own IQ decode.

**Repeated operation, 1.43:** at ~1 h 49 min uptime, GPS valid, armed,
fault 0, 32 completed local bursts, zero skips, RX 447 frames with zero
overruns, no debug-link recovery resets or UART errors. Counter evidence, not
a logged soak or proof that every burst reached APRS-IS. UI suspend/resume
counters were zero, so the owner-reported TX-time flicker is unexplained.

Builds 1.44–1.58 changed settings, UI and platform. They have bench, install
and readback evidence but no fresh APRS-IS capture. Timing contract (RUN1
rev 4): one pending beacon, 500 ms clear plus 0–500 ms jitter, fresh GPS at
attempt, both-band busy gate, RX pause/ack/resume, boot disarmed.

Release builds are clean (a stale object broke 1.41) and audit the actual
guard bytes. Fresh source-only checkouts skip vendor- and toolchain-dependent
tests; report skips ([BUILD](../docs/BUILD.md)).

## Source publication

The cleaned source tree is public at
[mcdaniel67/id5100-cfw](https://github.com/mcdaniel67/id5100-cfw), under MIT for
original project material. Source-only history and remote host CI passed;
[publication receipt](../docs/PUBLISHING.md). Vendor binaries/captures and
private radio data remain excluded. This does not qualify a general firmware
release or close the device gaps below.

## Release limits

- Station settings and Beacon Now are implemented. One persistence case has
  hardware evidence. RX is fixed to A and APRS frequency remains 144.390 MHz.
  Both-band busy inhibition can block on the other band.
- Last Heard is implemented. Distance and bearing still need hardware
  validation. On-radio messaging and SmartBeaconing remain future work.
  Phone messaging through the XIAO is built; one on-air send (1.84) is
  recorded, without independent decode or an ACK round trip.
- A main-loop hang while keyed holds TX on 1.58 and earlier. 1.59 resets
  MAIN after 1 s keyed without a foreground pass (bench, above). Solved for
  foreground hangs; a hang with interrupts masked is not covered.
- GPS loss/recovery, voice/menu/mode changes, long busy periods, debug cable
  loss, cold/warm boots and driving need a documented acceptance matrix/soak.
- MAIN recovery was demonstrated after a failed Wine install. The resident
  loader answered during the white-screen cycle and the radio returned to
  1.55-E00. Physical QUICK and native MAIN updates have hardware evidence.
  [MAIN recovery](BOOT-BLOCK.md)
- Native head updates are verified on the bench radio. The independent
  debug board still needs under-reset attach, matching backups, and a
  restore drill. The updater rollback has emulator evidence. [Head recovery](HEAD-UI.md)
- Public source publication and general-use firmware release are separate
  gates. No firmware/updater artifact is distributed by this repository.

Evidence details: [pending runner](APRS-SERVICE.md),
[UI implementation/review](APRS-UI.md),
[GPS](GPS-LIVE.md), [RX](APRS-RX.md),
[debug recovery](DEBUG-CHANNEL.md), [stock restore](BOOT-BLOCK.md).

## Settings evidence

The owner confirmed that a 60-second interval survived a reboot on the
storage candidate. Other settings, corrupted slots and interrupted writes
remain in the bench matrix. [Settings storage](SETTINGS-STORAGE.md)
