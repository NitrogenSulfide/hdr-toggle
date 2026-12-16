# HDR Toggle

**Win + Alt + B** switches HDR on the primary monitor, even on a PC without Xbox Game Bar. You can also click the sun in the notification area.

[Download HdrToggle.exe](https://github.com/NitrogenSulfide/hdr-toggle/releases/latest/download/HdrToggle.exe) · [Releases and checksums](https://github.com/NitrogenSulfide/hdr-toggle/releases)

Requires Windows 11 24H2 or later, x64, and an HDR-capable primary display. One portable native executable. No installer, separate runtime, service, network access, or display polling.

## Use (current source build)

1. Save the executable somewhere permanent and run it as a normal user. The sun may be under the taskbar's hidden icons arrow.
2. Press **Win + Alt + B** or left-click the sun. A brief blank screen during the switch is normal.
3. Right-click the sun for **Exit**. Exiting leaves the current HDR setting alone.

For automatic startup, press **Win + R**, enter `shell:startup`, and put a shortcut to the executable in that folder. Remove the shortcut to undo it.

The app looks up the Windows primary display on each toggle. It skips mirrored primary displays to avoid changing multiple screens. A **solid gold sun** means HDR is on. A **hollow silver sun** means it is off. A dash means the status is unknown or HDR is unavailable. Hover or right-click for the current status in words.

## How the shortcut works

The app tries `RegisterHotKey` first. If another program or Windows already owns the combination, it installs a low-level keyboard hook for the session. Windows sends keyboard events to that hook. It checks for B with Win and Alt held, suppresses the matching B press and repeats, and passes other keys through. It never logs or transmits keystrokes. Exit the app to release the shortcut.

The v1.0.0 executable is unsigned. You can inspect [main.cpp](main.cpp) and build it yourself. It uses the Windows DisplayConfig API to change the primary target's HDR setting.

## Build and check

With Visual Studio Build Tools (Desktop development with C++ and a Windows SDK), run these commands in PowerShell from the repository root.

```powershell
.\build.cmd
.\bin\HdrToggle.exe --check | Out-String
```

The check reads display and shortcut status without switching HDR. When the app is running, look for `tray=1 shortcutReady=1`. A value of `hook=1` means the fallback is in use. With the app closed, error 1409 means the shortcut is already registered. Launch the app normally to try the fallback.

To verify a switch, run the check before and after using the shortcut. On a typical HDR display, `mode=0` means SDR and `mode=2` means HDR. Press the shortcut again to restore the original setting.

## Code signing policy

**v1.0.0 is unsigned.** Signing is planned and requires approval from the Foundation. The following credit applies only to future releases explicitly marked as signed.

Free code signing provided by [SignPath.io](https://about.signpath.io), certificate by [SignPath Foundation](https://signpath.org).

[NitrogenSulfide](https://github.com/NitrogenSulfide) is the author, reviewer and signing approver. External contributions require review. Each signing request requires manual approval of a GitHub Actions build from reviewed source. See the [release procedure](SIGNING.md).

**Privacy policy**
HDR Toggle does not collect or transmit personal data. It makes no network connections and does not record keyboard input.

To uninstall, exit the app, remove any startup shortcut you created, and delete the executable.

[MIT license](LICENSE)
