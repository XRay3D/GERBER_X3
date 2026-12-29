# GGEasy on Mac

You need a Mac with an Apple processor (M1 or later) and macOS 15 or later. There is no ready-made build for Macs with an Intel processor.

## Installation

1. Download the `GGEasy-<version>-macos-arm64.dmg` file from the [releases page](https://github.com/XRay3D/GERBER_X3/releases) and open it.
2. Drag **GGEasy** to the **Applications** folder.

Install a new version in the same way, over the old one. Your settings, tool database and own scripts are kept.

## First start

The program is not notarized by Apple, so the first time macOS will block it and offer to move it to the Trash. Close that window and allow the program to run. You do this once for each version you download:

1. open **System Settings → Privacy & Security**;
2. at the bottom of the page, next to the message about GGEasy, click **Open Anyway**.

This command in **Terminal** does the same:

`xattr -dr com.apple.quarantine /Applications/GGEasy.app`

## Differences from Windows and Linux

- Shortcuts use `Cmd` (⌘) instead of `Ctrl`. The menu shows the actual shortcut next to the item.
- The menus are in the menu bar at the top of the screen.
- Scripts and posts are not next to the program but in the `~/Library/Application Support/XrSoft/GGEasy/scripts` folder. To open it, use the **Open scripts folder** button in the [G-code settings](help:gcode/settings.md#common-settings).
- Run the [command line](cli.md) with the full path: `/Applications/GGEasy.app/Contents/MacOS/GGEasy`.
