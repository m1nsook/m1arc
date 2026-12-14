# Changelog

## 1.1.2 — Unreleased

- Target Cyberpunk 2077 2.51 (executable 3.0.88.65183) and RED4ext 1.32.0 explicitly.
- Replace the incompatible 2.50 SDK with the pinned upstream 2.51 SDK candidate (RED4ext.SDK PR #241); adopt its native callback type and global function registration implementation. Fix the observed missing `CGlobalFunction_ctor` hash `0xFA6B24D0`. Candidate remains experimental pending upstream review and game testing.
- Keep the 2.50-only optional Skip Breach bridge disabled on 2.51 until its native function is validated; report the unsupported runtime clearly.
- Preserve the native and REDscript APIs, manifest schema, settings, profiles, locales and optional controller marker.
- Separate the 2.51 semantic script validation bundle from the previous 2.50 bundle. Windows build and in-game validation pending.

## 1.1.1

- Add local per-session framework and per-mod disk logs under red4ext/logs/m1arc-logs, with bounded output.
- Improve system and graphics diagnostic readability, including DXGI fullscreen state and estimated borderless mode. Route optional Skip Breach traces to its own mod log.

- Count identical queued or visible toasts in place (for example, `SUCCESS (x3)`) without replaying their animation.
- Add a localized official Discord support button to the welcome and update dialog alongside Nexus Mods.
- Associate the overlay with the swap chain's DXGI presentation queue and validate canonical D3D12 device identity, queue type and node support.
- Add rate-limited graphics initialization and recovery diagnostics, and fence overlay submissions before resource reuse and teardown.
- Add experimental XInput controller chords, trigger hysteresis, multi-slot polling and recovery, enabled only by a separately distributed controller-experiment.enable file.
- Enable experimental controller navigation in the existing panel, shortcut setup, welcome dialogs, search results and logs. Add English, Polish and Korean controller strings.
- Preserve the 1.1.0 manifest schema, native and REDscript APIs, keyboard shortcuts, mod settings, profiles and localization preferences.
