# !Scale v0.8.8: Main Menu and Desktop navigation

This version is a **source-only** development update built on v0.8.7. It does not alter the renderer selection or GitHub auto-update protocol.

## Player-facing changes

- In a normal named world, the pause menu has **Main Menu** instead of two buttons with "Save" in their names. Clicking it or pressing W saves first, then returns to the world-selection home screen.
- The home-screen world picker has a visible, clickable **Desktop** button in the bottom-left. Clicking it uses the existing Escape/quit behavior.
- The save operation is still mandatory before leaving a world. A save failure leaves the game session open with its existing error message.
- If the game was opened as a standalone direct-save session without a world picker, pause row 5 shows **Desktop** rather than a broken Main Menu destination.
- Mouse hitboxes remain DPI-aware; the old extra pause exit row has been removed. World creation and delete confirmation screens do not expose the Desktop button, retaining ESC/Cancel semantics.
- Version and Windows prerelease packaging identifiers advance to **0.8.8**. Stable v0.7.20 is unchanged.

## Verification

- C++ pause mouse geometry smoke test at 540p, 720p, 1440p.
- Existing Python updater/backend regression suite plus navigation contract tests.
- C++ world-picker integration test extended to verify Desktop mouse exit at 720p and high-DPI 1649×928.
- Linux build and version check. Actual interactive visual tests and Windows runtime still pending.

**Not yet published**: GitHub prerelease creation and upload are not supported by the currently connected integration. Do not mark v0.8.8 Latest.
