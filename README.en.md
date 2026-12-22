# Stream Share

[日本語](README.md)

An OBS Studio plugin that makes sharing your Twitch stream easy.

Open a new X post with your stream title and viewing link already filled in. If you're logged in to Twitch in OBS, you don't need to log in again.

## Requirements

- OBS Studio 33.0.3
- Mac with Apple silicon (M1 or later)
- Windows (x64) (preview)
- Automatically uses Japanese or English according to your OBS language setting. Other languages fall back to English.

Restart OBS after changing its language setting.

## Installation

### 1. Download the ZIP file

Download the ZIP file for your computer.

- [Mac (M1 or later) ZIP](https://github.com/ryons0304/stream-share/releases/latest/download/stream-share-macos-arm64.zip)
- [Windows (x64) ZIP](https://github.com/ryons0304/stream-share/releases/latest/download/stream-share-windows-x64.zip)

- [Illustrated installation guide PDF (English)](https://github.com/ryons0304/stream-share/releases/latest/download/stream-share-install-guide-en.pdf)
- [All releases and downloads](https://github.com/ryons0304/stream-share/releases)

Close OBS before extracting the ZIP file.

### 2. Install the plugin

**On Mac**

1. Open Finder and press `Command + Shift + G`.
2. Copy and paste the path below, then press Return.

   ```text
   ~/Library/Application Support/obs-studio/plugins/
   ```

3. Drag the extracted `stream-share.plugin` into the folder.

If the `plugins` folder doesn't exist, open `~/Library/Application Support/obs-studio/` in step 2 and create a folder named `plugins`.

The Mac preview may display a macOS security prompt.

If Stream Share appears as an error in the OBS Plugin Manager, macOS security may have blocked it. If the OBS log says `library load disallowed by system policy`, make sure you obtained the ZIP from the [official releases page](https://github.com/ryons0304/stream-share/releases). Close OBS, run the following command in Terminal, then start OBS again.

```bash
xattr -dr com.apple.quarantine "$HOME/Library/Application Support/obs-studio/plugins/stream-share.plugin"
```

This command applies only to the Stream Share plugin.

**On Windows**

Windows uses a hidden `ProgramData` folder, usually located at `C:\ProgramData`. OBS itself is usually installed in `C:\Program Files\obs-studio`.

1. Press `Windows + R`.
2. Copy and paste the text below, then press Enter.

   ```text
   %ProgramData%
   ```

3. In the folder that opens, create `obs-studio` if it doesn't exist, then open it.
4. Create a `plugins` folder inside it if needed, then open it.
5. Drag the extracted `stream-share` folder into `plugins`.

Check that your files are in these locations.

```text
%ProgramData%\obs-studio\plugins\stream-share\stream-share.dll
%ProgramData%\obs-studio\plugins\stream-share\data\locale\
```

The Windows x64 version of OBS Studio 33.0.3 is required.

### 3. Start OBS

Open the Docks menu in OBS and select **Stream Share**. You're all set!

## How to use it

1. Connect Twitch in OBS and open the Stream Information dock.
2. Check the stream title in Stream Share and add any text or hashtags you like.
3. Click **Open X post**, review the post in your browser, and publish it when you're ready.

The stream title can contain up to 140 characters. The counter below the extra text field shows the combined length of the title and extra text, such as `45/140` (excluding the viewing link).

Link Twitch in OBS to retrieve your stream title automatically. Without a linked account, enter your Twitch username and title manually. The refresh button is disabled until Twitch is linked. Automatically retrieved titles may include unsaved changes in Twitch.

With a valid Twitch username, you can open an X post or your Twitch page. The title and extra text are optional. If both are blank, the post contains only the viewing link.

Enable **Open X when streaming starts** to open the post automatically when your stream starts.

Click the × in the top-right corner of the extra text field to clear the entire field.

The refresh, Open X post, and Open Twitch buttons are disabled for three seconds after each click to prevent repeated requests. Refresh and Open X post also stay disabled while stream information is being retrieved.

When the dock is short, scroll through the input fields. The share buttons stay visible at the bottom.

The installed plugin version is shown at the bottom right of the dock.

## Updates

Close OBS and extract the new ZIP. Replace the entire installed plugin from step 2 with the new one.

- Mac: `stream-share.plugin`
- Windows: the `stream-share` folder (including the DLL and data folder)

Start OBS again after replacing the plugin.

## Uninstalling

Close OBS before uninstalling.

**On Mac**

1. Open Finder and press `Command + Shift + G`.
2. Copy and paste the path below, then press Return.

   ```text
   ~/Library/Application Support/obs-studio/plugins/
   ```

3. Move `stream-share.plugin` to the Trash.

**On Windows**

1. Press `Windows + R`.
2. Copy and paste the path below, then press Enter.

   ```text
   %ProgramData%\obs-studio\plugins\
   ```

3. Delete the `stream-share` folder.

Start OBS again to finish uninstalling.

## Building from source (advanced users)

<details>
<summary>View build instructions</summary>

- macOS (Apple silicon, Xcode, CMake, Ninja)
  `bash scripts/build-macos.sh /Applications/OBS.app`
- Windows x64 (Visual Studio 2026, v143 14.44, Windows SDK 26100, CMake 4.2 or later)
  `powershell -ExecutionPolicy RemoteSigned -File scripts/build-windows.ps1`

The scripts fetch the required dependencies, build, test, and create a ZIP file in `build-release-*/packages/`.

</details>

## License

Copyright (C) 2026 Stream Share contributors

Licensed under [GPL-2.0-or-later](LICENSE). OBS Studio, obs-browser, Qt, and other dependencies are governed by their respective licenses.
