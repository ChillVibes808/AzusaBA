# AzusaBA

[简体中文](README.md) | [English](README_EN.md) | **日本語**

<p align="center">
  <img src="app/src/main/res/mipmap-xxxhdpi/ic_launcher.png" alt="AzusaBA" width="160">
</p>

**LSPosed** フレームワーク上で動作する『ブルーアーカイブ』（Blue Archive / ブルアカ）向けの非公式ローカル研究用モジュールです。IL2CPP フックと ImGui オーバーレイにより、メモリアルロビー、ローカル表示、戦闘数値に関するデバッグ機能を提供します。

> [!WARNING]
> 本プロジェクトは**ローカルでのテスト、学習、個人研究のみ**を目的としています。オンラインゲーム環境での使用は推奨しません。
> 使用前にゲームの利用規約を確認し、アカウント停止やデータ異常などのリスクをすべて自己責任で負担してください。
> 本プロジェクトは NEXON、Yostar、ブルーアーカイブ公式とは**一切関係ありません**。ゲーム本体、アカウント、ゲーム素材は提供しません。
> **転売、商用利用、その他あらゆる営利目的での使用を禁止します。**

---

## 公開について

このソースコードは無償で公開しており、学習や参考のために開放しています。
すべての内容は無料で、いかなる費用も請求しません。
練習や学習のためにご利用いただき、再パッケージ・転売・有料販売は行わないでください。
制作には多くの手間がかかっています。私の成果で収益を得ることはご遠慮ください。ご理解に感謝します。

---

## 目次

- [機能一覧](#機能一覧)
- [動作環境](#動作環境)
- [インストールと使い方](#インストールと使い方)
- [ソースからのビルド](#ソースからのビルド)
- [プロジェクト構成](#プロジェクト構成)
- [設定とログ](#設定とログ)
- [よくある質問](#よくある質問)
- [サードパーティ製コンポーネント](#サードパーティ製コンポーネント)
- [免責事項](#免責事項)
- [コミュニティ](#コミュニティ)

---

## 機能一覧

すべての機能は**デフォルトで無効**です。オーバーレイパネルから手動で有効化してください。すべてのスイッチがオフの場合、注入後の挙動は未注入時とほぼ同じです。

| モジュール | 機能 | 説明 |
| --- | --- | --- |
| メモリアルロビー | すべてのメモリアルロビーを解放 | 未所持のメモリアルロビーを選択リストに追加 |
| メモリアルロビー | ロビーの生徒を置き換え | 指定した生徒 ID で現在のロビー生徒を置き換え |
| メモリアルロビー | 全ロビー置き換え | すべてのロビー枠を対象の生徒に置き換え |
| メモリアルロビー | 特殊生徒のショートカット | アロナ、プラナ、リン、モモカなど、メモリアルロビーデータを持たない生徒 |
| 戦闘 | ダメージ倍率 | ローカル計算のみ |
| 戦闘 | 無敵（被ダメージ無効） | 味方への被ダメージをゼロに |
| 戦闘 | 移動速度 / 射程 | ローカル数値の倍率 |
| 戦闘 | 射撃速度 | ローカル数値の倍率 |
| 外見 | ロビー生徒の自動回転 / 拡大縮小 / 逆さま | クライアント側の見た目のみ |
| エフェクト | 雨 / 雪 / UI 文字サイズ | クライアント側の見た目のみ |
| 表示 | ローカルレベル | ローカルでのみ 1〜90 を表示。サーバーデータは変更されません |
| パネル | 音量ダウンで表示 / PC モードで自動表示 | ImGui + OpenGL のオーバーレイパネル |
| その他 | お知らせと背景画像のリモート取得 | URL は設定可能 |

> [!CAUTION]
> 戦闘数値はサーバー側で検証されます。戦闘が正常に精算されない、データが巻き戻る、アカウントが停止される可能性があります。**オンライン環境では使用しないでください。**
> 未所持の生徒のメモリアルロビーはクライアント側のリソースに制限されます。対応する spine アセットが未ダウンロードの場合、データを解放しても表示できません。

---

## 動作環境

| 項目 | 要件 |
| --- | --- |
| OS | Android 5.0（API 21）以上 |
| CPU ABI | **arm64-v8a のみ** |
| フレームワーク | LSPosed（Xposed API 82、`xposedminversion` 53） |
| 権限 | Root + LSPosed |
| ソースバージョン | 5.2.5 |

対応ゲームパッケージ（LSPosed のスコープで実際に使用するものを選択してください）：

| リージョン | パッケージ名 |
| --- | --- |
| 中国版 | `com.RoamingStar.BlueArchive` |
| グローバル版 | `com.nexon.bluearchive` |
| 日本版 | `com.YostarJP.BlueArchive` |
| 中国 Bilibili 版 | `com.RoamingStar.BlueArchive.bilibili` |

---

## インストールと使い方

1. [Releases](https://github.com/WOOUMJ/AzusaBA/releases) から APK をダウンロードするか、後述の手順でビルドします。
2. LSPosed を導入済みの端末に APK をインストールします。
3. **LSPosed マネージャー → モジュール → AzusaBA** を開き、モジュールを有効化します。
4. モジュールの**スコープ**で、実際にプレイしているブルーアーカイブのパッケージを選択します。
5. ゲームプロセスを強制停止してから、ゲームを再起動します。
6. ホーム画面の **AzusaBA** を開き、動作モードを選択します：
   - **スマホモード**：ゲーム内で **音量ダウン** キーを押すとパネルが表示されます。
   - **PC モード**（エミュレーター / マルチインスタンス）：ゲーム開始から約 3 秒後に自動でパネルが表示されます。
7. 「ブルーアーカイブを開く」をタップするか、ホーム画面からゲームを起動します。

> [!TIP]
> 初回は**ロビーまたはタイトル画面**でオーバーレイを装着してください。戦闘初期化中に GL オーバーレイを挿入するとクラッシュする場合があります。
> パネルが表示されない場合は、LSPosed のスコープを確認し、ゲームを強制停止してから再試行してください。

---

## ソースからのビルド

### ビルド環境

| ツール | バージョン |
| --- | --- |
| JDK | 17 |
| Gradle | 8.1.1（Wrapper 同梱） |
| Android Gradle Plugin | 8.1.4 |
| Android SDK Platform | 33 |
| Build-Tools | 33.0.0 |
| NDK | 27.0.12077973 |

Android Studio Hedgehog 以降でプロジェクトを直接開くことを推奨します。コマンドラインでのビルドも可能です。

### コマンドライン

```bash
git clone https://github.com/WOOUMJ/AzusaBA.git
cd AzusaBA

# Debug ビルド（デバッグ署名付き、そのままインストール可能）
./gradlew assembleDebug

# Release ビルド（未署名）
./gradlew assembleRelease
```

出力先：

```text
app/build/outputs/apk/debug/app-debug.apk
app/build/outputs/apk/release/app-release-unsigned.apk
```

### Release ビルドへの署名

Release APK はデフォルトで未署名です。インストール前にキーストアを生成して署名してください：

```bash
keytool -genkeypair -v -keystore azusa.jks -alias azusa -keyalg RSA -keysize 2048 -validity 10000
apksigner sign --ks azusa.jks --out AzusaBA-5.2.5.apk \
  app/build/outputs/apk/release/app-release-unsigned.apk
```

Android Studio の **Build → Generate Signed Bundle / APK** を使用することもできます。

> [!NOTE]
> ビルドに必要なプリビルド静的ライブラリ（`app/src/main/jni/libs/libraries/arm64-v8a/`）と Xposed API のコンパイル用依存（`app/libs/xposed-api-82_compileonly.jar`）はリポジトリに含まれています。
> `app/src/main/assets/libNeko_linker.so` はプリビルドのローダーであり、ソースコードは本リポジトリに含まれていません。

---

## プロジェクト構成

```text
AzusaBA/
├── app/
│   ├── build.gradle
│   ├── proguard-rules.pro
│   ├── libs/
│   │   └── xposed-api-82_compileonly.jar
│   └── src/main/
│       ├── AndroidManifest.xml
│       ├── assets/
│       │   ├── xposed_init              # Xposed エントリポイント
│       │   └── libNeko_linker.so        # プリビルドローダー
│       ├── java/com/kai/lobby/
│       │   ├── HookLoad.java            # 注入、署名検証、モード読み込み
│       │   ├── LauncherActivity.java    # ランチャー UI、モード選択、お知らせ
│       │   ├── ModeProvider.java        # プロセス間モード提供
│       │   ├── MainActivity.java        # オーバーレイ装着
│       │   ├── GLES3JNIView.java        # GLSurfaceView と JNI ブリッジ
│       │   ├── Bridge.java              # Java ↔ Native 通信
│       │   ├── RemoteNotice.java        # リモートお知らせ
│       │   └── RemoteBg.java            # リモート背景画像
│       ├── jni/
│       │   ├── main.cpp                 # Native ロジックと ImGui パネル
│       │   ├── Game/                    # 機能設定
│       │   ├── ImGui/                   # パネル UI
│       │   ├── il2cppApi/               # IL2CPP API、xdl、dump ツール
│       │   ├── Tools/                   # フックとメモリ関連ツール
│       │   └── libs/                    # プリビルド静的ライブラリ
│       └── res/                         # アイコン、背景、スコープ配列
├── gradle/wrapper/
├── build.gradle
├── settings.gradle
└── gradle.properties
```

---

## 設定とログ

実行時のファイルは主にゲームの外部プライベートディレクトリにあります：

```text
/sdcard/Android/data/<ゲームパッケージ>/files/
```

| ファイル | 用途 |
| --- | --- |
| `azusa_load.log` | Java 層の注入ログ |
| `azusa_native_log.txt` | Native 層のログ |
| `azusa_mode.txt` | 現在のモード（`phone` / `pc`） |
| `azusa_notice_url.txt` | お知らせ URL の上書き設定 |
| `azusa_bg_url.txt` | パネル背景画像 URL の上書き設定 |
| `azusa_safe.flag` | セーフモード用マーカー。存在する場合はすべてのフックをスキップ |
| `azusa_hookmask.txt` | フックマスク。ビット単位でフックをスキップ |

お知らせ URL の上書きルール：

- Java 側（ランチャーのお知らせダイアログ）：ファイルに `override=1` を含め、次の有効行に HTTPS URL を記述します。
- Native 側（パネル内のお知らせページ）：ファイル内の最初の有効行が URL として使用されます。

> [!TIP]
> 実際のログパスは `azusa_load.log` の `日志文件 =` 行に出力されます。OS のバージョンやパッケージ名によって多少異なる場合があります。

---

## よくある質問

### パネルが表示されない

1. LSPosed でモジュールが有効になっているか、正しいゲームパッケージがスコープに含まれているか確認してください。
2. ゲームを強制停止して再起動してください。
3. スマホモードでは **音量ダウン** を押し、PC モードではゲーム開始後約 3 秒待ってください。
4. 一部のシステムでは音量キーが横取りされます。一度パネルを開いてからバックグラウンドに切り替えてみてください。

### 起動時または戦闘突入時にクラッシュする

1. `/sdcard/Android/data/<ゲームパッケージ>/files/` に空の `azusa_safe.flag` を作成し、セーフモードで起動してフックが原因か確認してください。
2. `azusa_load.log` と `azusa_native_log.txt` のエラーを確認してください。
3. ゲームのアップデートでオフセットが無効になる場合があります。対応版を待ってください。

### 置き換えたロビー生徒が空白、または元のままになる

その生徒の spine アセットがローカルにダウンロードされていないため、クライアントが描画できません。データの解放とアセットの存在は別です。

### 戦闘機能が効かない、または精算がおかしい

戦闘数値はサーバーで検証されるため、クライアント側の変更が拒否される場合があります。オンライン環境では使用しないでください。

### 署名検証の設定方法

`app/src/main/java/com/kai/lobby/HookLoad.java` の `EXPECTED_SHA256` はデフォルトで空になっており、検証をスキップします。ご自身の署名証明書の SHA-256 を設定すると、再パッケージまたは再署名されたモジュールの注入を拒否できます。

### お知らせや背景画像が表示されない

`LauncherActivity.NOTICE_URL`、`RemoteNotice.DEFAULT_URL`、`RemoteBg.DEFAULT_URL` を変更するか、外部設定ファイルで上書きしてください。オープンソース版の `example.com` はすべてプレースホルダーであり、ご自身の URL に置き換える必要があります。

---

## サードパーティ製コンポーネント

| コンポーネント | ライセンス |
| --- | --- |
| [Dear ImGui](https://github.com/ocornut/imgui) | MIT |
| [Dobby](https://github.com/jmpews/Dobby) | Apache-2.0 |
| [Keystone Engine](https://github.com/keystone-engine/keystone) | GPL-2.0 |
| [fmt](https://github.com/fmtlib/fmt) | MIT |
| [xdl](https://github.com/hexhacking/xdl) | 上流プロジェクトのライセンスに従う |
| [Il2CppDumper](https://github.com/Perfare/Il2CppDumper) 関連インターフェース | 上流プロジェクトのライセンスに従う |

サードパーティ製コンポーネントの著作権とライセンスは各作者に帰属します。使用または再配布する場合は、それぞれのライセンスに従ってください。

---

## 免責事項

1. 本プロジェクトは**技術学習、ローカルテスト、個人研究のみ**を目的としています。商用利用、転売、その他あらゆる営利目的での使用は禁止します。
2. 本ツールの使用はゲームの利用規約に違反する可能性があり、アカウント停止、データ異常、その他の損害を引き起こす場合があります。**すべてのリスクは利用者が負担します。**
3. 本プロジェクトはゲームのサーバーデータを変更しませんが、戦闘関連機能はサーバー側で検証される場合があります。
4. 本プロジェクトは NEXON、Yostar、ブルーアーカイブ公式とは一切関係がなく、承認も受けていません。
5. 作者は本プロジェクトの使用によって生じた直接的・間接的な損害について一切責任を負いません。
6. ダウンロードまたは試用後は関連ファイルを削除し、正規版のゲームを応援してください。

---

## コミュニティ

- QQ グループ：`1075743841`
- ソース公開者：ChillVibes808（QQ：`3924279676`）
- 公式サイト：[白洲梓.top](https://白洲梓.top)
- スポンサー（任意）：[スポンサーページ](https://258fk.egioyf.cn/shop/RSB2MQ9R)

> スポンサーは完全に任意であり、本プロジェクトの無償利用には影響しません。

---

## フィードバック

問題は GitHub の [Issues](https://github.com/WOOUMJ/AzusaBA/issues) で報告してください。端末モデル、OS バージョン、ゲームバージョン、関連ログを添付してください。

---

## ライセンス

本プロジェクトは [MIT License](LICENSE) で公開されています。Copyright (c) 2026 ChillVibes808。サードパーティ製コンポーネントはそれぞれのライセンスに従います。
