# ID5100RX · receive-only APRSdroid bridge

This bench build pairs a temporary NI7O4 tick module with an ESP-IDF application
for the [wired XIAO ESP32-C5](../../notes/HARDWARE.md#xiao-esp32-c5-wired-test).
The module occupies the RAM module slot until restart. The XIAO image
requires a separate flash installation. There is no MAIN or head image change.

## Data path

The module follows new committed ARX1 slots while the receiver is running.
It skips old slots at startup and counts overwritten or invalid records.
It sends one byte per available tick on SCI4 (CP322 to D7, 9600 8N1).
The internal wire format uses SLIP escaping around AX.25 and a fresh
CRC-16/X-25 in little-endian order. No interrupt vectors or DMA are changed.
The original kissrx module stops SCI4 after each burst. The display
streamers keep it running and must be removed with tools/link0.py.

The XIAO checks the CRC, strips it, and emits KISS port 0 data over
BLE notifications, split at ATT MTU minus three. One client can subscribe,
with or without pairing. Pairing is Just Works and bonds persist in NVS
across reboots and OTA. A phone holding a stale key triggers repeat
pairing, which drops the old bond and re-pairs. Any nearby client can take
the slot and see received frames.
Writes are counted and discarded. There is no command interpreter or RF send
path. The [link1 status exchange](../../notes/LINK.md#link1-ram-build--duplex-status)
reports only the subscription flag and a sequence number to MAIN on D6.
The app disables D6 between replies. Boot messages may
still appear there during reset. UART congestion or a slow phone can drop
packets. The USB log reports queueing, not phone delivery.

Use the APRSdroid BLE KISS profile with service
`00000001-ba2a-46c9-ae49-01b0961f68bb`, writable characteristic
`00000002` and notify characteristic `00000003` with the same suffix.

## Wi-Fi, web UI and OTA

The XIAO joins the home Wi-Fi as station `id5100`. It was at `192.168.1.40`
on 2026-12-13. The router assigns the address, so find it by MAC
`10:bd:a3:c9:87:34` if it moves. Credentials and the OTA token are in
`main/local_config.h`, which is gitignored. Copy `local_config.example.h` to
create it. The build fails without it.

| Path | Purpose |
|---|---|
| `GET /` | Leaflet map, heard list and raw log. AX.25/APRS decoding runs in the browser: uncompressed, compressed and Mic-E positions, objects, items and third-party frames. History is kept in that browser's `localStorage`. Map tiles and Leaflet load from the internet. |
| `GET /api/frames?since=N` | Raw frames as hex from a 128-entry ring, with XIAO uptime timestamps |
| `GET /api/status` | Uptime, frame count, BLE subscriber, RSSI, Wi-Fi power-save mode (`ps`, 0 = off), heap, slot, build, return-path receipts and age, link speed (`speed`), remote input counters (`remote`) |
| `POST /api/ota` | Raw app image with `X-Token`. Rejects non-`xiao_kiss` images before writing. |
| `GET /api/head?since=SEQ` | Last committed 0x444-byte head display block, as hex. Omitted when unchanged. |
| `POST /api/head/fb` | 5,120-byte head framebuffer from `tools/headsim/live.py`, with `X-Token` and `X-Seq` |
| `GET /api/head/fb?since=N` | That framebuffer raw, or 204 when unchanged. `X-Fb-Age` and `X-Behind` report freshness. |
| `POST /api/touch?x=&y=` | A tap on the 320×128 head screen; the renderer decodes it with the head firmware ([remote input](../../notes/LINK.md#remote-head-input-link3-ram)) |
| `POST /api/key?k=menu\|home\|dr\|quick` | A hard key for the screen shown; 409 until a screen is mirrored |
| `GET /api/touch/pending`, `POST /api/input` | Renderer side of tap decoding, with `X-Token` |

Wi-Fi modem sleep is off (`esp_wifi_set_ps(WIFI_PS_NONE)`; the XIAO runs on
radio power): HTTP round trips dropped from ~83 to ~26 ms. Status `ps`
shows the mode actually in force, in case BLE coexistence refuses it.

The radio side of the head mirror uses the `link0` or `link1` RAM module and its
[protocol](../../notes/LINK.md). Run the renderer with
`work/venv/bin/python tools/headsim/live.py --xiao <ip>` (polls every 20 ms
by default). The page draws a pixel-exact head screen above the heard list.
Time web input end to end with `python3 tools/tap_latency.py`.

Update with `hardware/xiao-kiss/ota.sh <ip>`. It pushes
`work/xiao-web/build/xiao_kiss.bin` and waits for the new slot to report in.
A new image boots pending. It marks itself valid only after it gets an IP
and starts the HTTP server, so a build that can't get back on Wi-Fi rolls
back at the next reset. Only the first installation needs USB.

Anyone on the LAN can read the frames page. Only OTA requires the token.
Plain HTTP carries the token, which fits a home LAN and nothing wider.

## Build from the repository root

Use ESP-IDF 6.1.1 and RX GCC 15.2.0. Pick a new output directory per review.
`partitions.csv` holds two 1.875 MiB OTA slots and no factory app. The
bootloader enables app rollback.

```sh
out="$PWD/work/sci4-review"
mkdir -p "$out"
cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined \
  hardware/xiao-kiss/test.c -o "$out/test" && "$out/test"
make -C target/modules BUILD="$out/rx" "$out/rx/kissrx.bin"
(
  . "$HOME/esp/esp-idf/export.sh"
  cd hardware/xiao-kiss
  IDF_TARGET=esp32c5 idf.py -B "$out/kiss" -D SDKCONFIG="$out/kiss/sdkconfig" build
)
```

## First live checks

1. Keep AUTO off. Verify the XIAO advertises ID5100RX, the expected
   characteristics and a notification descriptor. In a BLE-capable
   APRSdroid build select Bluetooth LE, KISS and an empty init string.
   Keep beaconing, iGate and frequency control off.
2. Confirm the USB log reports subscription. Verify a synthetic escaped
   packet across multiple notifications using a bench fixture before RF.
3. With MAIN 1.82 or 1.83 disarmed, verify the debug port is free, the module
   slot empty and SCI4 stopped. Load link1 using the linked instructions. Confirm the receiver runs and compare a new station's
   callsign and payload in APRSdroid with the radio's received record.
4. Check disconnect and resubscription, slow-client drops, and range with
   the cover installed. Check that phone writes never reach MAIN.
   Restart MAIN to remove the RAM module and verify idle state.
