# Stream Share

[日本語](README.md)

An OBS Studio plugin that opens an X post with your Twitch stream title and viewing link filled in. If Twitch is already connected in OBS, no additional sign-in is required.

## Requirements

- OBS Studio 30.0.0 or later
- Mac (M1 or later) or Windows (x64)

Developed on OBS 33.0.3. Older and future OBS versions may have compatibility issues.
If OBS browser integration is incompatible, Stream Share displays a warning and switches to manual entry. Select “Don’t show again” to dismiss the warning.

## Installation

### 1. Download the ZIP file

- [Mac (M1 or later) ZIP](https://github.com/ryons0304/stream-share/releases/latest/download/stream-share-macos-arm64.zip)
- [Windows (x64) ZIP](https://github.com/ryons0304/stream-share/releases/latest/download/stream-share-windows-x64.zip)
- [Illustrated installation guide PDF (English)](https://github.com/ryons0304/stream-share/releases/latest/download/stream-share-install-guide-en.pdf)
- [All releases](https://github.com/ryons0304/stream-share/releases)

If you already have the BOOTH ZIP, skip the download. Close OBS, unzip the file and follow the steps for your operating system.

### 2. Install the plugin

<details>
<summary><strong>On Mac</strong></summary>

1. In Finder, press `Command + Shift + G`, paste the line below and press Return.

   ```text
   ~/Library/Application Support/obs-studio/
   ```

2. Look for a folder named `plugins` inside `obs-studio`.
   - **If you see it**, open `plugins`.
   - **If it’s missing**, press `Shift + Command + N` to create a folder. Name it `plugins` and open it.
3. Copy `stream-share.plugin` into `plugins`. In the BOOTH download, you’ll find it inside `macOS`.

</details>

<details>
<summary><strong>On Windows</strong></summary>

1. Press `Windows + R`, paste the line below and press Enter.

   ```text
   %ProgramData%
   ```

2. Open `obs-studio` in the `ProgramData` window.
3. Look for a folder named `plugins` inside `obs-studio`.
   - **If you see it**, open `plugins`.
   - **If it’s missing**, press `Ctrl + Shift + N` to create a folder. Name it `plugins` and open it.
4. Copy the entire `stream-share` folder into `plugins`. In the BOOTH download, you’ll find it inside `Win`.

Make sure you open `plugins`, not `obs-plugins`.

</details>

### 3. Start OBS

Open the OBS Docks menu and select **Stream Share**. You're all set!

## How to use it

1. Connect Twitch in OBS and open the Stream Information dock.
2. Check the stream title and add optional text in Stream Share.
3. Click **Open X post**, review the post in your browser, and publish it.

- Without a linked account, enter your Twitch username manually. Leave the title and extra text blank to share only the viewing link.
- Enable **Open X when streaming starts** to open the composer automatically.
- Titles are limited to 140 characters. The counter shows the title and extra text length combined. Click × to clear the extra text.
- Automatically retrieved titles may include unsaved changes.
- The refresh, Open X post, and Open Twitch buttons are disabled for three seconds after clicking to prevent repeated requests.

## Troubleshooting

### Twitch channel information is unavailable

If Stream Information is missing from the OBS Docks menu, your Twitch account may not be connected properly.

1. In OBS **Settings → Stream**, connect Twitch. If already connected, disconnect and connect it again.
2. Show the Stream Information dock in OBS.
3. Click **Refresh Twitch information** in Stream Share.

### The plugin fails to load on Mac

You may see the error message "OBS Studio was not able to load all third-party plugins."

macOS security features may prevent OBS from loading the plugin.\
The command below removes the security restriction macOS applied to Stream Share when you downloaded it.\
(Your Mac’s system-wide security settings stay the same.)

1. Close OBS.
2. Open Terminal and run the following command.

   ```bash
   xattr -dr com.apple.quarantine "$HOME/Library/Application Support/obs-studio/plugins/stream-share.plugin"
   ```

3. Start OBS again.

## Update or uninstall

Close OBS and use the plugin in the same location as step 2 above.

| OS | Plugin |
|---|---|
| Mac | `stream-share.plugin` |
| Windows | Entire `stream-share` folder |

- To update, unzip the new download and replace the entire plugin.
- To uninstall, delete the plugin.

Start OBS again when finished.

## Building from source (advanced users)

<details>
<summary>View build instructions</summary>

- macOS (Apple silicon, Xcode, CMake, Ninja)
  `bash scripts/build-macos.sh`
- Windows x64 (Visual Studio 2026, v143 14.44, Windows SDK 26100, CMake 4.2 or later)
  `powershell -ExecutionPolicy RemoteSigned -File scripts/build-windows.ps1`

You can build with any installed OBS version. The dependencies required for compatibility are downloaded automatically. Build outputs are in `build-release-*/packages/`.

</details>

## License

Copyright (C) 2026 Stream Share contributors

Licensed under [GPL-2.0-or-later](LICENSE). Dependencies are governed by their respective licenses.
