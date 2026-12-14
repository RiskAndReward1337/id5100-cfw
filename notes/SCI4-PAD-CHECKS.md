# ID-5100 MAIN · SCI4 pad checks

**Measure only. Leave the ESP, USB, DATA cable and microphone disconnected.**
Use the bench radio, disarmed. No PTT, soldering, serial commands or power
from any pad. Keep a dummy load connected. No logic analyzer needed.

Unit __________  PCB __________  Date __________  Meter __________

## Locate the row

Orient the radio with the fan up. Look just below screw 7 on the right edge,
beside the white ribbon connector. The photo shows B-8059C. The service
manual p.43 shows B-8059B. Verify the markings on the unit in front of you.
Count **round gold pads down the outside edge**, starting with CP317 as 1.
Follow the bent white leaders for the lower pads. CP326 is the tenth dot,
one above the last full-size dot. Avoid the SPI pads left of the connector.

## 1 · Power disconnected

1. Unplug the radio's DC supply physically. Leave black in **COM**, red in
   **V/Ω** throughout. Use a fine insulated tip with only the point exposed.
   Secure black to clean bare chassis metal away from the pad row.
2. On DC volts, confirm CP327 and both UART pads have discharged to near
   zero before using resistance mode. If voltage persists, stop.
3. Select Ω. Touch the probe tips together and record lead resistance
   ______ Ω. Reattach black to the chassis. CP317 should read about the
   same as shorted leads. If higher or intermittent, stop and verify ground.
4. Record red-to-pad readings with black on verified ground. With power
   still disconnected, move black to CP327 for the last two resistance
   checks. Skip that pair if you cannot hold both probes without slipping.
   Record actual values, including drifting or OL. In-circuit paths can
   change resistance. A near-short on a UART pad or rail needs investigation.

## 2 · Normal receive only

Remove both probes, select **DC V** (autorange or 20 V range), secure black
back to the verified chassis point, then reconnect DC and boot normally.
Use only the red tip near the row. Read one dot at a time in this order.
Never use current, resistance or continuity mode while powered.

| Dot | Pad | Ω to GND off | Ω to CP327 off | DC V on | Expected at idle |
|---|---|---|---|---|---|
| 1 | CP317 | ______ | — | ______ | Ground, near 0 V |
| 11 | CP327 | ______ | — | ______ | Pull-up reference, likely 3.3 V |
| 2 | CP318 | ______ | — | ______ | EMLE low, near 0 V |
| 6 | CP322 | ______ | ______ | ______ | Radio TXD4 candidate, near CP327 |
| 10 | CP326 | ______ | ______ | ______ | Radio RXD4 candidate, near CP327 |

**Stop** if the reference is unexpected, CP318 is high, either signal is
low, unstable, negative or above the expected 3.3 V rail, or the radio
resets or behaves differently. Lift the red probe, turn off and unplug DC.
Leave CP319–321 and CP323–325 untouched. Never jumper a pad to force a level.

## Interpretation

Service manual p.54, MAIN 7/10, shows R909 pulling EMLE down and TDI up,
and R902 pulling TCK up. The nominal resistors are 10 kΩ. Check the actual
board against these predictions. A high idle reading alone cannot distinguish
a pull-up from an actively driven pin. The meter cannot verify UART timing,
transients, or unpowered ESP behavior. These checks do not qualify wiring,
prove SCI4 is free, or authorize using CP327 as a supply. A series resistor
alone cannot prevent back-powering. Next step is a separate read-only check
of pin ownership and peripheral state. See [hardware notes](HARDWARE.md).
