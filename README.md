# Stream Share

[English](README.en.md)

OBSからTwitchの配信告知をかんたんに行えるプラグインです。

配信タイトルと視聴URLを自動で入力したXの投稿画面を開けます。OBSでTwitchにログインしていれば、追加のログインは不要です。

## 対応環境

- OBS Studio 33.0.3
- Mac（M1以降）対応
- Windows（x64）対応（プレビュー版）
- OBSの言語設定に合わせて日本語・英語を自動で切り替えます（日本語以外の未対応言語は英語）。

OBSの言語設定を変更した場合は、OBSを再起動してください。

## 入れ方

### 1. ZIPをダウンロードする

お使いのパソコンに合ったZIPファイルを1つダウンロードします。

- [Mac（M1以降）版 ZIP](https://github.com/ryons0304/stream-share/releases/latest/download/stream-share-macos-arm64.zip)
- [Windows（x64）版 ZIP](https://github.com/ryons0304/stream-share/releases/latest/download/stream-share-windows-x64.zip)

- [画像付き導入ガイド PDF（日本語）](https://github.com/ryons0304/stream-share/releases/latest/download/stream-share-install-guide-ja.pdf)
- [すべてのリリース・ダウンロード](https://github.com/ryons0304/stream-share/releases)

OBSを終了してから、ZIPを解凍してください。

### 2. プラグインを入れる

**Macの場合**

1. Finderを開き、`Command + Shift + G` キーを押します。
2. 下の文字をコピーして貼り付け、Enterキーを押します。

   ```text
   ~/Library/Application Support/obs-studio/plugins/
   ```

3. 解凍した `stream-share.plugin` を、開いたフォルダにドラッグします。

`plugins` フォルダがない場合は、手順2で `~/Library/Application Support/obs-studio/` を入力して開き、`plugins` フォルダを作成してください。

開発中のMac版は、セキュリティ上の確認が表示される場合があります。

OBSのプラグインマネージャーで Stream Share の読み込みエラーが出る場合、macOSのセキュリティ機能が読み込みを止めている可能性があります。OBSのログに `library load disallowed by system policy` と表示されていたら、[公式の配布ZIP](https://github.com/ryons0304/stream-share/releases) を取得したことを確認してください。OBSを終了し、ターミナルで次のコマンドを実行してからOBSを起動してください。

```bash
xattr -dr com.apple.quarantine "$HOME/Library/Application Support/obs-studio/plugins/stream-share.plugin"
```

この操作は Stream Share のプラグインだけを対象にします。

**Windowsの場合**

Windowsの `ProgramData` は隠しフォルダです。通常は `C:\ProgramData` にあります。OBS本体のインストール先は通常 `C:\Program Files\obs-studio` です。

1. `Windows + R` キーを押します。
2. 下の文字をコピーして貼り付け、Enterキーを押します。

   ```text
   %ProgramData%
   ```

3. 開いたフォルダの中に `obs-studio` フォルダがなければ作成し、開きます。
4. その中に `plugins` フォルダがなければ作成し、開きます。
5. 解凍した `stream-share` フォルダを、開いた `plugins` フォルダにドラッグします。

次の配置になっていることを確認してください。

```text
%ProgramData%\obs-studio\plugins\stream-share\stream-share.dll
%ProgramData%\obs-studio\plugins\stream-share\data\locale\
```

OBS Studio 33.0.3のWindows x64版が必要です。

### 3. OBSを起動する

OBSの「ドック」メニューから **Stream Share** を選べば、導入完了です！

## 使い方

1. OBSでTwitchに連携し、「配信情報」ドックを表示します。
2. Stream Shareに表示された配信タイトルを確認し、必要に応じて好きな文章やハッシュタグを入力します。
3. 「X 投稿画面を開く」を押し、表示された内容を確認して投稿します。

配信タイトルは最大140文字です。追加テキスト欄の右下に、タイトルと追加テキストの合計文字数が `45/140` のように表示されます（視聴URLは含みません）。

OBSでTwitchに連携すると配信タイトルを自動取得できます。未連携時はチャンネルIDとタイトルを手動で入力できます。未連携時は配信情報の更新ボタンが無効になります。自動取得したタイトルにはTwitchで未保存の変更が含まれる場合があります。

有効なチャンネルIDがあればX投稿画面やTwitchページを開けます。タイトルと追加テキストは空欄でも大丈夫です。両方が空欄の場合は視聴URLだけが投稿画面に入力されます。

「配信開始時に X を開く」にチェックを入れておくと、配信開始時に投稿画面が自動で開きます。

追加テキスト入力欄の内側右上にある「×」を押すと、入力した文章をすべて消去できます。

配信情報の更新、X投稿画面、Twitchを開くボタンは、連打防止のため押してから3秒間無効になります。配信情報の読み取り中は、更新とX投稿画面のボタンも無効になります。

ドックの高さを小さくしたときは、入力欄を上下にスクロールして使えます。投稿ボタンは下部に表示されます。

現在のプラグインのバージョンはドックの右下で確認できます。

## 更新方法

OBSを終了し、新しいZIPを解凍してください。入れ方の手順2と同じ場所にある、次のプラグイン全体を新しいものに置き換えます。

- Mac：`stream-share.plugin`
- Windows：`stream-share` フォルダ（DLLとdataフォルダを含む）

置き換えたらOBSを起動してください。

## アンインストール方法

まずOBSを終了してください。

**Macの場合**

1. Finderを開き、`Command + Shift + G` キーを押します。
2. 下の文字をコピーして貼り付け、Enterキーを押します。

   ```text
   ~/Library/Application Support/obs-studio/plugins/
   ```

3. `stream-share.plugin` をゴミ箱に移動します。

**Windowsの場合**

1. `Windows + R` キーを押します。
2. 下の文字をコピーして貼り付け、Enterキーを押します。

   ```text
   %ProgramData%\obs-studio\plugins\
   ```

3. `stream-share` フォルダを削除します。

OBSを起動すればアンインストール完了です。

## ソースからビルド（詳しい方向け）

<details>
<summary>自分でビルドする場合はこちら</summary>

- macOS（Apple Silicon、Xcode・CMake・Ninja）
  `bash scripts/build-macos.sh /Applications/OBS.app`
- Windows x64（Visual Studio 2026、v143 14.44・Windows SDK 26100・CMake 4.2 以上）
  `powershell -ExecutionPolicy RemoteSigned -File scripts/build-windows.ps1`

対応する依存ライブラリを取得し、ビルド・テスト・ZIP の生成を行います。成果物は `build-release-*/packages/` に出力されます。

</details>

## ライセンス

Copyright (C) 2026 Stream Share contributors

[GPL-2.0-or-later](LICENSE) でライセンスされます。OBS Studio、obs-browser、Qt 等の依存ソフトウェアには各プロジェクトのライセンスが適用されます。
