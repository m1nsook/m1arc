# M1 Arc

Native in-game settings menu for Cyberpunk 2077 mods, built with RED4ext and Dear ImGui.

## Downloads

- [Nexus Mods](https://www.nexusmods.com/cyberpunk2077/mods/39311)
- [GitHub Releases](https://github.com/m1nsook/m1arc/releases)

## Requirements

- Cyberpunk 2077 2.50
- RED4ext 1.31.1
- REDscript
- [Microsoft Visual C++ Redistributable (x64)](https://aka.ms/vs/17/release/vc_redist.x64.exe) if needed

M1 Arc is a configuration framework. Install compatible mods and their individual requirements to access gameplay features. CET is not required by the framework itself.

## Updating

Close the game and extract the complete new game-root ZIP over the previous installation. Keep your global `red4ext/plugins/m1arc/settings.json` and installed mod directories. The release includes the matching native DLL and REDscript API, not personal settings or gameplay mods.

## Menu shortcut

On first launch, choose **Capture** under **Keyboard shortcut** or **Controller shortcut**. For a keyboard shortcut, press a key with optional Ctrl or Shift, then choose **Save**. For a controller shortcut, first release the button used to choose **Capture**. Hold the buttons you want together, release them all, check the preview and choose **Save**. Use **Cancel** to discard the preview or hold B for one second to stop an active controller recording.

For example, try **LB + RB**, **LB + D-Pad Up**, **L3 + R3**, or **LT + D-Pad Down**. Both triggers can participate. A and B require a second button because they are also menu controls. A saved controller shortcut toggles the panel after the chord is released. Use **Disable** to turn off a keyboard shortcut while keeping it saved, or **Clear** to remove a controller shortcut.

Press **Ctrl + Shift + F11** in the focused game or hold **View + Menu** for two seconds to reopen shortcut setup. Recovery remains available when both normal shortcuts are disabled.

### Controller navigation

M1 Arc uses Windows XInput. Xbox One, Xbox Series and other XInput-compatible pads are the intended controllers. A Steam Input configuration must expose an XInput controller to M1 Arc. Native DualShock 4 and DualSense input is outside the XInput path. A PlayStation controller may be usable via Steam Input translation to XInput. These hardware and Steam Input combinations still need in-game verification.

- Move focus with the D-Pad or left stick. Press A to activate the focused control.
- Select a slider with A, then use left or right to adjust and A to exit adjustment. Use the on-screen arrows to cycle choices.
- Use B to back out of shortcut previews, search and supported dialogs. Use the **Close** button or your saved shortcut to close the panel.
- Browse existing Quick Search results, settings and logs with the controller. Typing search or log filter text and recording a mod's keyboard hotkey require a text or keyboard input source. M1 Arc provides no on-screen keyboard.

The panel neutralizes XInput state through the game executable's supported import while the game window is focused, the renderer is ready, and the panel is open. If the game reads the pad through another path, input isolation may be incomplete. The startup log reports `ARC_GAMEPAD_ISOLATION_UNAVAILABLE` when M1 Arc cannot intercept that import.

### Updating from 1.1.0

Existing 1.1.0 keyboard shortcuts, mod manifests, settings, profiles, theme, language and logs are carried forward. The 1.0.0 legacy shortcut migration remains available. Keep your existing `settings.json`.

## Graphics troubleshooting

If the panel cannot open, include `red4ext/logs/m1arc.log`, the game and RED4ext versions, your launcher, GPU configuration and any recent display mode change when reporting the issue. `ARC_GRAPHICS_INIT_FAILED` identifies where initialization stopped. Common stages include:

- `queue.notAssociated` when M1 Arc cannot establish the DXGI presentation queue.
- `queue.deviceMismatch` when the queue and swap chain return different canonical COM device identities.
- `queue.notDirect` when the selected queue cannot run graphics command lists.
- `queue.unsupportedNode` or `queue.unsupportedPerBufferQueues` when the presentation queue setup exceeds the renderer's single-node, single-queue support.

Diagnostics include the render device index, adapter and LUID, queue discovery method, available device identities, queue type and node mask, DXGI formats, size, buffer count, HRESULT and device removal reason. Initialization retries are throttled. `ARC_GRAPHICS_READY` reports successful initialization or recovery. Leave other overlays enabled unless you are reproducing a specific, documented interaction.

## Logs and support diagnostics (1.0.1+)

Open M1 Arc, click the clipboard icon in the header, select the affected mod and choose **Copy diagnostics**. The report contains detected versions, current mod settings, pending actions, startup rejection reasons and recent session logs. Review it before sharing with the mod author. Mod developers can call `M1Arc_Log(modId, level, message)` to record actual failure reasons.

[Logs and diagnostics guide](https://m1nsook.github.io/m1arc/diagnostics)

## Community and documentation

[Official Discord — manifest toolkit, diagnostics and releases](https://discord.gg/mAYhepremH)


[Installation, mod manifests, and native API](https://m1nsook.github.io/m1arc/)
