# HDR Toggle

**Win + Alt + B** switches HDR on the primary monitor, even on a PC without Xbox Game Bar. You can also click the sun in the notification area.

[Download v1.0.1 for Windows x64](https://github.com/NitrogenSulfide/hdr-toggle/releases/download/v1.0.1/HdrToggle.exe) · [Release notes](https://github.com/NitrogenSulfide/hdr-toggle/releases/tag/v1.0.1) · [SHA-256 checksum](https://github.com/NitrogenSulfide/hdr-toggle/releases/download/v1.0.1/SHA256SUMS.txt) · **Unsigned**

Requires Windows 11 24H2 or later, x64, and an HDR-capable primary display. One portable native executable. No installer, separate runtime, service, network access, or display polling.

## Tray status in v1.0.1

The tray icon shows the primary display's active HDR mode, including changes made in Windows Settings. Hover over the icon or right-click it to read the status.

| Tray icon | Meaning |
| --- | --- |
| Solid gold sun | HDR is on |
| Hollow silver sun | HDR is off |
| Dash | HDR is unavailable or Windows could not report its status |

## Getting started

**Upgrading from v1.0.0?** Right-click the tray icon, choose **Exit**, replace the old executable and run the new one. Existing shortcuts still work if you keep the same filename and location.

1. Save the executable somewhere permanent and run it as a normal user. The sun may be under the taskbar's hidden icons arrow.
2. Press **Win + Alt + B** or left-click the sun. A brief blank screen during the switch is normal.
3. Right-click the sun for **Exit**. Exiting leaves the current HDR setting alone.

For automatic startup, press **Win + R**, enter `shell:startup`, and put a shortcut to the executable in that folder. Remove the shortcut to undo it.

The app looks up the Windows primary display on each toggle. It skips mirrored primary displays to avoid changing multiple screens.

## How the shortcut works

The app tries `RegisterHotKey` first. If another program or Windows already owns the combination, it installs a low-level keyboard hook for the session. Windows sends keyboard events to that hook. It checks for B with Win and Alt held, suppresses the matching B press and repeats, and passes other keys through. It never logs or transmits keystrokes. Exit the app to release the shortcut.

HDR Toggle uses the Windows DisplayConfig API to change the primary display's HDR setting. You can inspect the implementation in [main.cpp](main.cpp).

## Build and check

With Visual Studio Build Tools (Desktop development with C++ and a Windows SDK), run these commands in PowerShell from the repository root.

```powershell
.\build.cmd
.\bin\HdrToggle.exe --check | Out-String
```

The check reads display and shortcut status without switching HDR. When the app is running, look for `tray=1 shortcutReady=1`. The `icon` field reports the status shown in the tray. A value of `hook=1` means the fallback is in use. With the app closed, error 1409 means the shortcut is already registered. Launch the app normally to try the fallback.

To verify a switch, run the check before and after using the shortcut. On a typical HDR display, `mode=0` means SDR and `mode=2` means HDR. Press the shortcut again to restore the original setting.

## Code signing policy

**Both v1.0.1 and v1.0.0 are unsigned.** To check your download, run `Get-FileHash .\HdrToggle.exe -Algorithm SHA256` in PowerShell from the download folder. Compare the result with `SHA256SUMS.txt` from the same release. A match confirms that the file matches the published checksum. It does not verify the publisher's identity.

## Privacy

HDR Toggle does not collect or transmit personal data. It makes no network connections and does not record keyboard input.

## Uninstall

To uninstall, exit the app, remove any startup shortcut you created, and delete the executable.

[MIT license](LICENSE)
