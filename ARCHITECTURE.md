# M1 Arc architecture

M1 Arc is a native RED4ext plugin for Cyberpunk 2077 2.50.

- `src/plugin.cpp` registers the plugin and native REDscript functions.
- `src/input.cpp` routes panel and mod keybindings, XInput shortcuts, and input to ImGui.
- `src/gamepad_win32.cpp` loads XInput and scopes input isolation to the game executable.
- `src/graphics.cpp` stages ImGui draw data on the game tick and submits it on the render thread.
- `src/presentation_hooks.cpp` associates each DXGI windowed swap chain with the queue passed by its creator and tracks explicit queue changes from DXGI.
- `src/ui.cpp` draws the existing ImGui control panel.
- `src/mod_manifest.cpp` and `src/registry.cpp` load and validate mod settings.
- `src/state.cpp` persists settings and profiles.
- `src/localization.cpp` loads framework and per-mod JSON translations.
- `r6/scripts/m1arc/M1Arc.reds` declares the native functions available to mods.

Mod authors provide data-only manifests and ordinary REDscript logic.
M1 Arc does not run scripts from JSON. Its own keybinds and settings are
persistent, while button presses are one-shot events.

The game Present callback supplies the indexed render context entry. M1 Arc
uses that entry to find the presented swap chain and uses its HWND to
gate attachment to the foreground game window. DXGI associations are
stored on the swap chain. The engine-designated direct queue used by 1.1.0
remains the preferred path when it passes validation and any observed DXGI
association agrees. D3D12 device equality is checked with
canonical `IUnknown` identity. Overlay GPU work is submitted on the same
direct queue and fenced before allocator or resource reuse. The remaining
render-context layout and RED4ext address hashes are game-version dependent.

The settings document keeps schema version 1. `overlay.controller_shortcut`
stores an independent XInput button mask with separate trigger bits.
`overlay.experimental_gamepad` defaults to false. The isolation hook and
controller polling are installed and started only after opt-in.
`overlay.keyboard_shortcut_enabled` defaults to true when absent. Existing
`hotkey` and `hotkey_modifiers` fields retain their meaning.

For user and mod-author guides, see
[the published documentation](https://m1nsook.github.io/m1arc/).
