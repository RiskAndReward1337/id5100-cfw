# ID-5100 to APRSdroid over an existing ESP32-S3

For the internal board, see the [XIAO ESP32-C5 wired test](HARDWARE.md#xiao-esp32-c5-wired-test).
This page describes the external USB alternative.

## External build

Use a free dual-USB ESP32-S3 N16R8 and the owner's RTS05. Leave the
installed FTDX10 board alone. The FTDX10 Network Remote hardware note
records a test board and a spare of the same type. Check those labels and
current use before repurposing one. A radio with the integrated NI7O4
receiver already contains the modem. The S3 handles USB host, framing and
BLE. This is an engineering plan. No S3 or radio was connected for this review.

1. Use the S3 COM connector for firmware download and bench power. Use the
   native USB connector with a USB-C host to USB-A female adapter for the
   RTS05. Initially leave the radio end disconnected. Verify cable enumeration
   and sustained USB power before attaching anything to the radio.
2. The owner's clones shipped with an open USB-OTG VBUS jumper. Confirm the
   board revision and jumper function by continuity with power removed.
   A bus-powered RTS05 needs 5 V on the host connector. Use a verified
   host-power arrangement. If using the documented jumper on a matching
   board, power from COM only and never plug native USB into another source.
   A compliant self-powered hub without upstream backfeed is another
   option if the host firmware supports hubs. Check the IPEX antenna too.
3. With power off, plug the radio end into DATA, then start disarmed.
   Give the S3 exclusive use of the cable. Disconnect it before PC debug
   or updates. The stock DATA jack is RS-232. Never connect ESP GPIO to it.
4. Use APRSdroid Bluetooth LE with KISS, empty init string, no frequency
   control, beaconing or iGate. Keep the initial bridge receive-only even
   if the app sends commands.

## Electrical and firmware evidence

- ID-5100 service manual PDF p.55 in the sibling id5100-ut133-hack checkout.
  DATA J304 is behind IC318 MAX3221IPWR. The CPU-side TX232/RX232 nets
  reach SCI5. The [MAX3221](https://www.ti.com/product/MAX3221) converts
  between logic and RS-232. The RTS05 already handles this boundary.
- Local kernel log, 2026-12-10 06:39:37, identified the RTS05 as FT-X,
  2100:9e5f, bcdDevice 10.00, driver ftdi_sio. Existing bench logs confirm
  the cable with 9600 baud NI7O4. USB chip subtype remains unverified.
- Start from ESP-IDF USB Host and NimBLE. The FTDX10 project's CP210x
  integration is a host example, but the cable here is FTDI.
  [Espressif FTDI 2.1.1](https://components.espressif.com/components/espressif/usb_host_ftdi_vcp)
  [ID defaults](https://github.com/espressif/esp-usb/blob/cb8e2bd4551b4ec5693ae2b14175e5f99722456e/host/class/cdc/usb_host_ftdi_vcp/include/usb/vcp_ftdi.h)
  match 0403:6001 and 0403:6015. Explicitly add the observed RT Systems
  VID and PID to a local driver variant. Verify interface and bulk endpoints
  against descriptors, FT-X line configuration and removal of two status
  bytes per USB IN packet. Do not strip twice if the driver already does it.
- The alternate J301 accessory path is occupied by the stock Bluetooth
  protocol. Pin 16 BTTXD and 18 BTRXD are SCI6. E8 listing FFF05EA3
  disables SCI6, FFF06D8C dispatches requests, FFF05ECA starts output
  with FE and FFF05F07 services TX. No evidence for native KISS.
  J301 also has audio and active-low PTT. Leave it alone for packet data.
  The [S3 stack](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/ble/overview.html)
  cannot implement Classic HFP headset audio or Classic SPP.
- The internal SCI4 path passed a short test pattern on CP322.
  An outbound-only frame stream would avoid DTC RX buffering. This needs
  new MAIN or RAM module code, unlike the RTS05 path. Do not assume
  CP327 can supply the ESP. ACARS already uses DTC in its RAM module.

## Minimal bridge contract

Use [debug framing](DEBUG-CHANNEL.md) internally, 9600 8N1. Allow only
locally generated P and bounded R requests. BLE must never forward arbitrary
serial traffic. Recheck identity and ring bounds after any disconnect.

- Expect pNI7O4, then ARX1 at 0x1B700. Read the big-endian frames_addr
  and wr at +0x24 and +0x28. Start at current wr. Poll just the write
  counter while idle. Follow tools/aprsrx.py and tools/dbg.py.
- Reject a ring outside 0x1E800..0x1F800 exclusive. Eight 334-byte slots,
  index sequence modulo eight. Read u16 length and u16 sequence first,
  then up to 328 data bytes in chunks of at most 120. Require matching
  low 16 bits of sequence and unchanged header after copying. Count
  overwrites, resync on reset and drop partial frames on disconnect.
- The receiver verifies and strips the FCS. Send raw AX.25 bytes, without
  the slot header, between C0 00 and C0, escaping C0 as DB DC and DB
  as DB DD. Do not send the TNC2 debug text. The hex read protocol and
  9600 baud UART limit sustained throughput even on the fast modem.
- Local aprsdroid branch ble-uart-profiles, ff0b7d0, files
  src/backend/BluetoothLETnc.scala and src/tncproto/KissProto.scala.
  Advertise service 00000001-ba2a-46c9-ae49-01b0961f68bb. Same suffix,
  00000002 writable from phone, 00000003 notifications to phone with
  CCCD. Discard inbound data and count it. Fragment notifications at
  ATT MTU minus three, initially 20 bytes. Start only after subscription.
- Acceptance order: synthetic BLE frame with escaped bytes, cable enumeration,
  NI7O4 ping, first live RX frame matched on phone, cable removal/reconnect,
  slow subscriber and ring wrap. No automatic replies. Outgoing messages
  need an explicit constrained radio-side send API, separate approval and
  bench qualification. Existing Beacon Now is not that API.
