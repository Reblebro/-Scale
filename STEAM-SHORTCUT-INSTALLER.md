# Install !Scale into Steam

This is a standalone GitHub install registered as a **Non-Steam Game**, not a Steam purchase, depot, or appmanifest. It needs Python 3.9 or later on Windows x64 or Linux x64, Steam signed in at least once, and about 2 GB free for staging and the complete game. No paid dependencies or administrator access are required.

1. Exit Steam completely, including its tray icon.
2. On Windows, double-click `Install-Scale-in-Steam.cmd`. On Linux, run `./Install-Scale-in-Steam.sh` from the installer bundle.
3. Reopen Steam and launch **!Scale** from Library. Rerunning the installer does not create duplicate shortcuts or overwrite a managed game. Existing official Steam game files and save data are not copied, moved, or removed by the installer.

The managed folder is `%LOCALAPPDATA%\ScaleGame` on Windows and `~/.local/share/ScaleGame` on desktop Linux. Flatpak Steam uses its own app data so it can read the installation without extra filesystem permissions. An existing managed game is maintained by its normal updater, not by reinstalling on every click. New installs use a complete stable package, never a preview or partial update ZIP. The installer checks GitHub's published asset digest and verifies the staged game's claimed version and files before publishing the install directory.

A single Steam profile is selected automatically. With multiple accounts, the most recently used profile can be selected when Steam marks one unambiguously. Use `--steam-user ID` for a different profile and `--steam-root <directory>` for a nonstandard Steam client. The installer makes a byte-for-byte timestamped backup when changing an existing `shortcuts.vdf`, preserves unrelated shortcuts, and refuses to write an unsupported or malformed binary file. It refuses to edit while Steam is running so the client cannot overwrite the changes at shutdown.

Windows registers the managed batch launcher through system `cmd.exe`. Linux can run its shell launcher directly. The managed launcher clears only the two Steam shortcut IDs for its child to support the already-published base build. Future game builds recognize a real depot by `SCALE_STEAM_DEPOT=1` or a Steamworks marker file in the install root; a Non-Steam shortcut does not disable staging or controlled activation. If the current stable release is already installed, a successful check may have nothing to download.
