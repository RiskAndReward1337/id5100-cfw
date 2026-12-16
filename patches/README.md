# Patch entry point

Generate [platform-integrated.toml](platform-integrated.toml) with
`python3 tools/target/build_integrated.py --trigger <8-byte-version>`. Use the
[build/audit procedure](../docs/BUILD.md). This manifest alone is not a
self-contained firmware package: it pins ignored local compiled payloads.

This directory holds one supported manifest. Test-only inputs live under
[tests/fixtures/patches](../tests/fixtures/patches/README.md). Platform-only
experiments write their manifest under `work/`. Rebuild rather than reusing an
old payload hash from a historical snapshot.
