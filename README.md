# M1 Arc

Native in-game settings menu for Cyberpunk 2077 mods, built with RED4ext and Dear ImGui.

## Downloads

- [Nexus Mods](https://www.nexusmods.com/cyberpunk2077/mods/39311)
- [GitHub Releases](https://github.com/m1nsook/m1arc/releases)

## Requirements

- Cyberpunk 2077 2.51
- RED4ext 1.32.0
- REDscript
- [Microsoft Visual C++ Redistributable (x64)](https://aka.ms/vs/17/release/vc_redist.x64.exe) if needed

M1 Arc is a configuration framework. Install compatible mods and their individual requirements to access gameplay features. CET is not required by the framework itself.

For Cyberpunk 2077 2.50, keep M1 Arc 1.1.1 with RED4ext 1.31.1. The 1.1.2 development build uses the experimental 2.51 SDK candidate from [upstream PR #241](https://github.com/wopss/RED4ext.SDK/pull/241); it is not an official SDK release. In-game validation is required before release. The optional Skip Breach input bridge remains disabled on 2.51 until its game-specific selector is verified. Existing native declarations and manifest format are unchanged.

## Updating

Close the game and extract the complete new game-root ZIP over the previous installation. Keep your global `red4ext/plugins/m1arc/settings.json` and installed mod directories. The release includes the matching native DLL and REDscript API, not personal settings or gameplay mods.

## Menu shortcut

On first launch, choose **Capture** under **Keyboard shortcut**. Controller shortcut controls appear after you opt in to Experimental Gamepad Support. For a keyboard shortcut, press a key with optional Ctrl or Shift, then choose **Save**. For a controller shortcut, first release the button used to choose **Capture**. Hold the buttons you want together, release them all, check the preview and choose **Save**. Use **Cancel** to discard the preview or hold B for one second to stop an active controller recording.

For example, try **LB + RB**, **LB + D-Pad Up**, **L3 + R3**, or **LT + D-Pad Down**. Both triggers can participate. A and B require a second button because they are also menu controls. A saved controller shortcut toggles the panel after the chord is released. With the experiment installed, use **Disable** to turn off a keyboard shortcut while keeping it saved, or **Clear** to remove a controller shortcut.

Press **Ctrl + Shift + F11** in the focused game to reopen shortcut setup. With Experimental Gamepad Support enabled, hold **View + Menu** for two seconds for the same recovery. Recovery remains available when both normal shortcuts are disabled.

### Experimental Gamepad Support

Gamepad support is excluded from normal operation. Install the optional **M1 Arc Controller Experiment** ZIP over the game root after installing the matching main package. It contains only:

```text
red4ext/plugins/m1arc/controller-experiment.enable
```

M1 Arc reads this regular file once at plugin startup. Its contents are not used; the old experimental_gamepad JSON flag cannot enable controller support. Start the game and open the shortcut dialog (or hold View + Menu for two seconds). The controller section is visible only with the marker installed. To opt out, close Cyberpunk, remove the marker and restart. Saved controller bindings remain intact and keyboard access is restored. The normal ZIP never includes the marker.

Physical controller compatibility and real-world Steam Input remain pending external validation.

### Controller navigation

M1 Arc uses Windows XInput. Xbox One, Xbox Series and other XInput-compatible pads are the intended controllers. A Steam Input configuration must expose an XInput controller to M1 Arc. Native DualShock 4 and DualSense input is outside the XInput path. A PlayStation controller may be usable via Steam Input translation to XInput. These hardware and Steam Input combinations still need in-game verification.

- Move focus with the D-Pad or left stick. Press A to activate the focused control.
- Select a slider with A, then use left or right to adjust and A to exit adjustment. Use the on-screen arrows to cycle choices.
- Use B to back out of shortcut previews, search and supported dialogs. Use the **Close** button or your saved shortcut to close the panel.
- Browse existing Quick Search results, settings and logs with the controller. Typing search or log filter text and recording a mod's keyboard hotkey require a text or keyboard input source. M1 Arc provides no on-screen keyboard.

With Experimental Gamepad Support enabled, the panel can neutralize XInput state through the game executable's supported import while the game window is focused, the renderer is ready, and the panel is open. If the game reads the pad through another path, input isolation may be incomplete. The startup log reports `ARC_GAMEPAD_ISOLATION_UNAVAILABLE` when M1 Arc cannot intercept that import.

### Updating from 1.1.0

Existing 1.1.0 keyboard shortcuts, mod manifests, settings, profiles, theme, language and logs are carried forward. The 1.0.0 legacy shortcut migration remains available. Keep your existing `settings.json`.

## Notifications and community support (1.1.1)

Identical visible or queued notifications with the same message and severity are grouped into one toast. A repeat counter appears in the status heading (for example, `SUCCESS (x3)`). The original animation and display duration are not restarted. After the toast expires, a new occurrence starts a fresh counter.

The one-time welcome or update dialog includes optional links to Nexus Mods and the [official Discord support server](https://discord.gg/mAYhepremH). Select Continue to dismiss the dialog without opening a link. Join Discord to report issues, share feedback or volunteer to test experimental features.

## Graphics troubleshooting

If the panel cannot open, include `red4ext/logs/m1arc.log`, the game and RED4ext versions, your launcher, GPU configuration and any recent display mode change when reporting the issue. `ARC_GRAPHICS_INIT_FAILED` identifies where initialization stopped. Common stages include:

- `queue.notAssociated` when M1 Arc cannot establish the DXGI presentation queue.
- `queue.deviceMismatch` when the queue and swap chain return different canonical COM device identities.
- `queue.notDirect` when the selected queue cannot run graphics command lists.
- `queue.unsupportedNode` or `queue.unsupportedPerBufferQueues` when the presentation queue setup exceeds the renderer's single-node, single-queue support.

Diagnostics include the render device index, adapter and LUID, queue discovery method, available device identities, queue type and node mask, DXGI formats, size, buffer count, HRESULT and device removal reason. Initialization retries are throttled. `ARC_GRAPHICS_READY` reports successful initialization or recovery. `ARC_GRAPHICS_DRAIN_DEFERRED` means an in-flight overlay submission could not be retired within the teardown budget. Leave other overlays enabled unless you are reproducing a specific, documented interaction.

## Logs and support diagnostics (1.0.1+)

Open M1 Arc, click the clipboard icon in the header, select the affected mod and choose **Copy diagnostics**. The report contains detected versions, current mod settings, pending actions, startup rejection reasons and recent session logs. Review it before sharing with the mod author. Mod developers can call `M1Arc_Log(modId, level, message)` to record actual failure reasons.

[Logs and diagnostics guide](https://m1nsook.github.io/m1arc/diagnostics)

## Local log files (1.1.1)

Each game session creates a new folder under `red4ext/logs/m1arc-logs/` containing `framework.log` and individual `mods/mod-<id>.log` files for registered mods that produce diagnostics. The framework file includes system, graphics and initialization messages. Daemon's optional bridge traces stay in its own mod log and are suppressed when disabled. M1 Arc continues to use RED4ext's own logger for framework messages; its format is controlled by RED4ext.

These are local files only; M1 Arc does not upload them. The system summary includes Windows build, CPU, logical processors, physical RAM, graphics adapter, VRAM and display diagnostics. Borderless mode is estimated from window geometry, not read from the game's settings. Logs are best effort; per session framework output is capped at 2 MiB, each mod at 512 KiB and combined mod output at 6 MiB. Older session folders can be deleted manually. Clearing in-panel history does not delete disk logs. Review logs before sharing, particularly mod-authored messages.

## Development review on Windows

The **M1 Arc native build** workflow can generate a development game-root ZIP, a standalone DX12 integration application, a standalone controller simulator, and a validation report. Run the workflow on the development branch with **development_artifacts** enabled. The standalone programs are separate downloads and stay outside the game ZIP.

- Run `m1arc_dx12_integration.exe` from a terminal. It creates hidden windows, uses software D3D12 through WARP, and prints results for the same queue selection and renderer used by M1 Arc. It exits with a nonzero status on failure.
- Run `m1arc_controller_simulator.exe` to see the key map. Hold keys together to simulate a chord. Use **F2** to disconnect or reconnect, **Z** to confirm using simulated A, and **X** for simulated B. Use `--self-test` to run the automated simulation from a terminal.
- The standalone tools require Windows and the x64 Visual C++ runtime. The tools work independently of Cyberpunk and use keyboard-driven input without a virtual controller driver.

Issue #33, hybrid GPU combinations, physical controllers and Steam Input remain pending external validation. Development review can proceed using the standalone tools and the automated report.

## Community and documentation

[Official Discord — manifest toolkit, diagnostics and releases](https://discord.gg/mAYhepremH)


[Installation, mod manifests, and native API](https://m1nsook.github.io/m1arc/)
