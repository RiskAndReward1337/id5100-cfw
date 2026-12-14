# MAIN 1.84 + phone messaging: install and live checks

Candidate built 2026-12-14 from `ad342f9` in an isolated snapshot
(`work/release184`, private). It has 1.83's feature set (persistent settings, head
panel and title, native dial, reused 1.82 memory-label and PNW includes)
plus `--link-msg`. RX GCC 15.2.0, ESP-IDF 6.1.1.

The artifacts are private. They contain vendor bytes, and the XIAO image
contains Wi-Fi credentials. Never upload them.

| File in `work/release184/release/` | SHA-256 | Role |
|---|---|---|
| `platform-integrated-1.84.exe` | `e4c978b5…febb3b6` | MAIN 1.84-E00 updater |
| `update-entry-183.bin` | `d0e09d55…f8995187` | Remote entry from 1.83. Byte-identical to the 1.82/1.83 qualified utility. |
| `update-entry-184.bin` | `c82cb943…f68cc31` | Remote entry from 1.84 onward. Also counts a pending message as busy. Run `check-entry` before first use. |
| `link2.bin` (and `.elf`) | `d5d1f9d8…aee973e` | link1 plus the message transport (RAM, 3,624 B) |
| `xiao_kiss-phonemsg.bin` | `f52f74f8…b3a52d99` | XIAO app with `PHONE_MSG_TX` 1 (OTA) |
| `aprsdroid-debug.apk` | `5b97b8c0…c065d80` | APRSdroid `7922e18`: honest BLE send status, escaped KISS |

Checks already done:
- Pre-build checks: platform, modules, service, Python (all passed).
- Audit: protected tail and other images identical, 6 hooks, UI rev 4,
  stock scheduler site, payload 81,112 B (1.83: 78,408), RX RAM 4,040 B.
- `install-select` with identity 1.83-E00 / 1.01-E00 / 1.27-000 /
  1.14-000 selects MAIN only.
- The head stays 1.27-000.

**Nothing below transmits until step 6, and step 6 needs the owner's
explicit go-ahead with a dummy load attached.** One serial owner throughout:
stop anything else using RTS05.

## 1. XIAO (Wi-Fi OTA, no radio involvement)

```sh
hardware/xiao-kiss/ota.sh 192.168.1.40 work/release184/release/xiao_kiss-phonemsg.bin
curl -s http://192.168.1.40/api/status | jq '{ota_state, partition, phone_msg}'
```

Accept when `ota_state` is `valid`, `phone_msg.enabled` is 1, BLE KISS RX
still reaches APRSdroid and the head mirror still updates. Until step 5,
queued phone messages are offered to nobody and expire after 120 s.

## 2. Phone

```sh
adb install -r work/release184/release/aprsdroid-debug.apk
```

Use the same signing key as the installed debug build, or uninstall first.
Then connect BLE KISS. A beacon fired before the link is up now logs
"BLE not connected, not sent" instead of crashing.

## 3. MAIN 1.83 → 1.84

The radio must be at Home and disarmed. Unload the module first. Unloading
invalidates the message mailbox, and remote entry refuses while a module is
loaded.

```sh
python3 tools/link0.py unload --image work/duplex/quiet/link1.bin
candidate=work/release184/release/platform-integrated-1.84.exe
expected=e4c978b5388a124435983a6a0fc895ae13b46af9d8ec91195a40352c2febb3b6
python3 tools/update_main.py dry-run "$candidate" --expect-sha256 "$expected"
python3 tools/update_main.py check-entry work/release184/release/update-entry-183.bin --from-head 1.27-000
```

1. The dry run must report `selected: MAIN` and `protected_blocks_sent: 0`.
   `check-entry` must return to NI7O4 without writing. 1.83 is newly listed
   as qualified for remote entry, because its platform and utility are
   identical to 1.82's, so this round trip is its first live proof.
2. The owner then runs the write:

   ```sh
   python3 tools/update_main.py write "$candidate" --expect-sha256 "$expected" \
       --enter-with work/release184/release/update-entry-183.bin --from-head 1.27-000
   python3 tools/dbg.py ping
   python3 tools/update_main.py readback "$candidate"
   ```

3. Accept when the version reads 1.84-E00 and NI7O4 answers. The radio must
   be disarmed, with APRS off, no RX/TX fault and no pending requests.
   Readback must match. APRS RX, display and Home should behave like 1.83
   with the standalone paths unchanged.

## 4. Messaging state without the module

```sh
python3 tools/link0.py status
```

Expect "phone messaging: not authorized". No mailbox is read: no module is
loaded.

## 5. link2 (RAM), quiet

```sh
python3 tools/link0.py load --image work/release184/release/link2.bin
python3 tools/link0.py status --image work/release184/release/link2.bin
```

The module starts quiet. Unauthorized, it polls nothing, so SCI4 carries
APRS only. A power cycle clears it, so load it again after any restart.

## 6. Live messaging (owner authorization, dummy load first)

Put APRS on 144.390 as the TX owner. Then:

```sh
python3 tools/link0.py msg-auth          # 30 minutes; prints the state
```

1. **Pacing.** Watch `status` for UART errors and `offer_invalid` while
   the XIAO answers polls. A rising count means the 2.5 ms byte gap is too
   short for the real foreground rate. Stop and report the counts.
2. **First message.** Send one APRSdroid message to a second station.
   Expect the XIAO status to show offered → accepted → sent and the mailbox
   to read `sent (ok)`. Dire Wolf should decode
   `NI7O-<ssid>>AP5100,WIDE1-1::W7XYZ    :text{N}`.
3. **ACK round trip.** The second station's ACK should reach APRSdroid and
   mark the message acked. Send the reverse direction too: the radio
   transmits the phone's ACK.
4. **Refusals.**
   - Resending inside 25 s gives `duplicate`.
   - A fourth message inside a minute gives `rate`.
   - Messages from another call give `identity`.
   - A position beacon from the phone never transmits; the XIAO counts it
     as not a message.
5. **Cancellation.**
   - Queue a message while the channel is busy, then run `msg-revoke`
     (`D`; this also disarms AUTO): expect `failed (cancelled)` and no TX.
   - Key the mic during a message frame: expect `failed (interrupted)` and
     no retry by the radio.
6. **Update interlock.** With a request in the mailbox, run `unload`. It
   must print "message mailbox invalidated" before disabling the module.

## Rollback

- **MAIN:** reinstall 1.83 with
  `work/recovery183/work/patcher/platform-integrated-1.83.exe`
  (`9d1ef8ed…bc76434`). From 1.84, use `update-entry-184.bin` after its
  `check-entry`, or physical QUICK entry per [INSTALL](INSTALL.md).
- **XIAO:** OTA the link1-01 image `work/duplex/build/xiao_kiss.bin`
  (`079a33fb…ba67d34`), or the slot rollback from a failed boot.
- **Module:** `tools/link0.py unload`, then load link1 again
  (`work/duplex/quiet/link1.bin`).
- **Phone:** the Dec 2 debug APK was overwritten by this build. The
  repository's `aprsdroid-release-7-24-25-latest.apk` is the fallback.

Record results in [STATUS](../notes/STATUS.md) and
[LINK](../notes/LINK.md#phone-messaging-built-host-tested-not-installed).
