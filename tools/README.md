# Host tools

Run commands from the repository root. Python 3.11+; most tools use only the
standard library. [BUILD](../docs/BUILD.md) and [INSTALL](../docs/INSTALL.md)
are the supported candidate/operator paths; old investigation scripts may
retain owner-specific paths and are not a general installer API.

| Tools | Purpose / boundary |
|---|---|
| `unpack.py`, `patcher.py`, `wirecodec.py` | Offline vendor container/guarded rebuild and wire models |
| `target/build_integrated.py`, `target/audit_integrated.py` | Explicit-trigger candidate and independent audit; no device access |
| `check_repo.py` | Source/publication hygiene, documentation links and credential-pattern checks |
| `combined.py status`, `ui_capture.py` | Read-only status/capture over the exclusive debug port |
| `headsim/record.py` | Demo capture: the page's framebuffer to GIF, page screenshots, taps/keys and head event presses to drive a clip |
| `dbg.py` | Debug reads AND writes/calls/module loads; inspect subcommand before use |
| `link0.py` | Link RAM modules: load/unload/status, `remote-auth`/`remote-revoke`. Writes only after the installed module matches `--image` in every read-only ELF section |
| `headsim/live.py`, `tap_latency.py` | XIAO head mirror renderer and web key-to-paint timing (presses MENU twice through the XIAO; needs remote-auth) |
| `combined.py arm/disarm`, `beacon_bench.py` | May change state/key TX; owner authorization required |
| `aprsrx.py` | RX status/control/monitor; sampling hardware has an ownership lifetime |
| `aprs_sdr.py`, `aprs_rx_noise.py` | Local audio/SDR analysis; optional NumPy/SDR/Dire Wolf prerequisites |
| `update_probe.py` | No-write identity/recovery probe in owner-selected update mode |
| `recovery/verify_dump.py` | Offline comparison of private read pairs/manifests |
| `harness/`, `headsim/` | Synthetic/PTY protocol experiments; no vendor captures shipped |
| `controller/build_aprs_head.py` | Head (CONTROLLER) image builder: `--panel`, `--adl`, `--menu-slots`, `--fb` |
| `settings/` | Stock EEPROM map (read-only analysis) |
| [`../research/`](../research/README.md) | Reverse-engineering scripts (Ghidra, static TX/link checks); not part of builds or tests |

`work/` holds local artifacts. Captured updater stream/log/payload fixtures
live at `work/private-harness/`; fixture-based wirecodec tests skip without them.
Never upload generated EXEs/images or private captures as GitHub release assets.
