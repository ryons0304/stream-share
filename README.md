# Stream Share

[English](README.en.md)

OBSからTwitchの配信タイトルと視聴URLを入力したX投稿画面を開けるプラグインです。OBSでTwitchに連携済みなら、追加のログインは不要です。

## 対応環境

- OBS Studio 30.0.0 以降
- Mac（M1以降）・Windows（x64）

開発では33.0.3を使用しています。過去バージョン、将来のバージョンのOBSでは互換性により動作しなくなる場合があります。
OBSのブラウザー連携に互換性がない場合は警告を表示し、手動入力に切り替わります。「次回から表示しない」で非表示にできます。

## 導入方法

### 1. ZIPをダウンロードする

- [Mac（M1以降）版 ZIP](https://github.com/ryons0304/stream-share/releases/latest/download/stream-share-macos-arm64.zip)
- [Windows（x64）版 ZIP](https://github.com/ryons0304/stream-share/releases/latest/download/stream-share-windows-x64.zip)
- [画像付き導入ガイド PDF（日本語）](https://github.com/ryons0304/stream-share/releases/latest/download/stream-share-install-guide-ja.pdf)
- [すべてのリリース](https://github.com/ryons0304/stream-share/releases)

BOOTH版をお持ちの方は再ダウンロード不要です。OBSを終了してZIPを解凍し、お使いのOSの手順に進んでください。

### 2. プラグインを入れる

<details>
<summary><strong>Macの場合</strong></summary>

1. Finderで `Command + Shift + G` を押し、下の1行をコピーして貼り付け、Enterキーを押します。

   ```text
   ~/Library/Application Support/obs-studio/
   ```

2. `obs-studio` の中に `plugins` があるか確認します。
   - **ある場合** → `plugins` を開きます。
   - **ない場合** → `Shift + Command + N` でフォルダを作り、`plugins` と名前をつけて開きます。
3. 解凍した `stream-share.plugin` を `plugins` の中にコピーします。BOOTH版では `macOS` フォルダの中にあります。

</details>

<details>
<summary><strong>Windowsの場合</strong></summary>

1. `Windows + R` を押し、下の1行をコピーして貼り付け、Enterキーを押します。

   ```text
   %ProgramData%
   ```

2. 開いた `ProgramData` の中で `obs-studio` を開きます。
3. `obs-studio` の中に `plugins` があるか確認します。
   - **ある場合** → `plugins` を開きます。
   - **ない場合** → `Ctrl + Shift + N` でフォルダを作り、`plugins` と名前をつけて開きます。
4. 解凍した `stream-share` フォルダを丸ごと `plugins` の中にコピーします。BOOTH版では `Win` フォルダの中にあります。

※ `obs-plugins` と `plugins` は別のフォルダです。

</details>

### 3. OBSを起動する

OBSの「ドック」メニューから **Stream Share** を選べば、導入完了です！

## 困ったとき

### Twitchのチャンネル情報が取得できない

OBSの「ドック」メニューに「配信情報」がない場合、Twitchアカウントが正常に連携されていない可能性があります。

1. OBSの「設定」→「配信」でTwitchに連携します。連携済みの場合は一度解除し、再連携します。
2. OBSの「配信情報」ドックを表示します。
3. Stream Shareの「Twitch 配信情報を更新」を押します。

### Macでプラグインの読み込みエラーが出る

「OBS Studioはすべてのサードパーティ製プラグインを読み込めませんでした」のエラーが表示される場合があります。

Macのセキュリティ機能によって、プラグインの読み込みに失敗する場合があります。\
以下のコマンドは、Stream Shareに対するダウンロード時のセキュリティ制限を解除するためのものです。\
（Mac全体のセキュリティ設定は変更されません）

1. OBSを終了します。
2. ターミナルを開き、以下のコマンドを実行します。

   ```bash
   xattr -dr com.apple.quarantine "$HOME/Library/Application Support/obs-studio/plugins/stream-share.plugin"
   ```

3. もう一度OBSを起動します。


## 使い方

1. OBSでTwitchに連携し、「配信情報」ドックを表示します。
2. Stream Shareで配信タイトルを確認し、必要に応じて追加テキストを入力します。
3. 「X 投稿画面を開く」を押し、ブラウザで内容を確認して投稿します。

- 未連携時はチャンネルIDを手動入力できます。タイトルと追加テキストが空欄なら視聴URLだけを投稿画面に入力します。
- 「配信開始時に X を開く」で配信開始時に自動起動します。
- タイトルは最大140文字。追加テキストとの合計文字数は入力欄の右下に表示されます。「×」で追加テキストを消去できます。
- 自動取得したタイトルには未保存の変更が含まれる場合があります。
- 連打防止のため、更新・X投稿・Twitchボタンは押してから3秒間無効になります。

## 更新・アンインストール

OBSを終了し、導入方法の手順2と同じ場所にあるプラグインを操作します。

| OS | 対象 |
|---|---|
| Mac | `stream-share.plugin` |
| Windows | `stream-share` フォルダ全体 |

- 更新する場合は新しいZIPを解凍し、対象を丸ごと置き換えます。
- アンインストールする場合は対象を削除します。

最後にOBSを起動してください。

## ソースからビルド（詳しい方向け）

<details>
<summary>自分でビルドする場合はこちら</summary>

- macOS（Apple Silicon、Xcode・CMake・Ninja）
  `bash scripts/build-macos.sh`
- Windows x64（Visual Studio 2026、v143 14.44・Windows SDK 26100・CMake 4.2 以上）
  `powershell -ExecutionPolicy RemoteSigned -File scripts/build-windows.ps1`

OBSのバージョンに関係なくビルドできます。互換性維持に必要な依存関係は自動で取得します。成果物は `build-release-*/packages/` に出力されます。

</details>

## ライセンス

Copyright (C) 2026 Stream Share contributors

[GPL-2.0-or-later](LICENSE) でライセンスされます。依存ソフトウェアには各プロジェクトのライセンスが適用されます。
