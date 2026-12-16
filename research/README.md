# Research tools

Reverse-engineering scripts behind the addresses and contracts in
[OVERVIEW](../OVERVIEW.md) and the evidence notes. None of them is part of a
build, an install or a test run. They need the owner's extracted images
(`extracted/`, `work/`) and, for the Java and `rx_analyze.py` scripts, a Ghidra
install. Keep them runnable so a stock address can be re-derived. Don't treat
their output as current until it has been checked against live RAM.

| Path | What |
|---|---|
| `main/rx_analyze.py`, `main/ghidra_decompile.py` | Headless Ghidra import, analysis and exports for the MAIN images |
| `main/rx_xref.py`, `main/rx_rammap.py`, `main/rx_regmap.py` | Call-graph, RAM-touch and peripheral maps over those exports |
| `main/glue_abi.py`, `main/tx_request_acceptance.py`, `main/manual_trigger_site.py`, `main/tone_path.py`, `main/dtmute_gate.py`, `main/tx_audio_extract.py`, `main/civ_tx.py`, `main/main_link_map.py` | One-shot static checks for the TX, tone, CI-V and link paths |
| `controller/` | Ghidra scripts and reports for the head (CONTROLLER) image |
