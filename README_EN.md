# AzusaBA

[简体中文](README.md) | **English** | [日本語](README_JA.md)

<p align="center">
  <img src="app/src/main/res/mipmap-xxxhdpi/ic_launcher.png" alt="AzusaBA" width="160">
</p>

A third-party local-research module for **Blue Archive** built on the **LSPosed** framework. It uses IL2CPP hooks and an ImGui overlay to provide debugging features related to the Memorial Lobby, client-side display, and battle values.

> [!WARNING]
> This project is intended **only for local testing, learning, and personal research**. It is not encouraged or recommended for use in the live game.
> Check the game's Terms of Service before use, and accept all risks such as account bans or data anomalies.
> This project is **not affiliated with NEXON, Yostar, or the Blue Archive official team** in any way. It does not provide the game, accounts, or game assets.
> **Reselling, commercial use, or any profit-making activity is prohibited.**

---

## Public Notice

This source code is released free of charge for public learning and reference.
All content is free; no fees are charged.
Please use it for practice and learning, and do not repackage, resell, or charge for it.
Considerable effort went into this project. Please do not use my work for profit. Thank you for your understanding.

---

## Table of Contents

- [Features](#features)
- [Requirements](#requirements)
- [Installation & Usage](#installation--usage)
- [Building from Source](#building-from-source)
- [Project Structure](#project-structure)
- [Configuration & Logs](#configuration--logs)
- [FAQ](#faq)
- [Third-Party Components](#third-party-components)
- [Disclaimer](#disclaimer)
- [Community & Support](#community--support)

---

## Features

All features are **disabled by default** and must be enabled manually in the overlay. With every switch off, the injected behavior is essentially the same as without injection.

| Module | Feature | Description |
| --- | --- | --- |
| Memorial Lobby | Unlock all Memorial Lobbies | Adds unowned Memorial Lobbies to the selectable list |
| Memorial Lobby | Replace lobby character | Replaces the current lobby character with a specified character ID |
| Memorial Lobby | Global replacement | Replaces every lobby slot with the target character |
| Memorial Lobby | Special student shortcuts | Arona, Plana, Rin, Momoka, and other characters without Memorial Lobby data |
| Battle | Damage multiplier | Local calculation only |
| Battle | God mode | Sets incoming damage to zero for your side |
| Battle | Movement speed / attack range | Local value multipliers |
| Battle | Fire rate | Local value multiplier |
| Appearance | Auto-rotate / scale / upside down | Client-side visual only |
| Effects | Rain / snow / UI font scale | Client-side visual only |
| Display | Local level | Displays level 1–90 locally; server data is unchanged |
| Overlay | Volume− toggle / auto-open on PC mode | ImGui + OpenGL floating panel |
| Misc | Remote notice and background | Endpoints are configurable |

> [!CAUTION]
> Battle values are validated by the server. Battles may fail to settle, data may roll back, or your account may be banned. **Do not use this in the live game.**
> Memorial Lobbies for unowned characters are limited by client resources: if the corresponding spine asset bundle has not been downloaded, unlocking the data alone will not render the character.

---

## Requirements

| Item | Requirement |
| --- | --- |
| OS | Android 5.0 (API 21) or later |
| CPU ABI | **arm64-v8a only** |
| Framework | LSPosed (Xposed API 82, `xposedminversion` 53) |
| Privileges | Root + LSPosed |
| Source version | 5.2.5 |

Supported game packages (enable the one you actually use in the LSPosed scope):

| Region | Package name |
| --- | --- |
| CN | `com.RoamingStar.BlueArchive` |
| Global | `com.nexon.bluearchive` |
| JP | `com.YostarJP.BlueArchive` |
| CN Bilibili | `com.RoamingStar.BlueArchive.bilibili` |

---

## Installation & Usage

1. Download the APK from [Releases](https://github.com/WOOUMJ/AzusaBA/releases), or build it yourself.
2. Install the APK on a device with LSPosed.
3. Open **LSPosed Manager → Modules → AzusaBA** and enable the module.
4. In the module's **scope**, select the Blue Archive package(s) you actually play.
5. Force-stop the game process, then relaunch the game.
6. Open the **AzusaBA** launcher app and choose a mode:
   - **Phone**: press **Volume−** in-game to open the panel.
   - **PC** (emulator / multi-instance): the panel opens automatically about 3 seconds after entering the game.
7. Tap "Open Blue Archive", or launch the game from your home screen.

> [!TIP]
> For first-time use, attach the overlay in the **lobby or title screen** to avoid crashing during battle initialization.
> If the panel does not appear, verify the LSPosed scope and force-stop the game before retrying.

---

## Building from Source

### Toolchain

| Tool | Version |
| --- | --- |
| JDK | 17 |
| Gradle | 8.1.1 (Wrapper included) |
| Android Gradle Plugin | 8.1.4 |
| Android SDK Platform | 33 |
| Build-Tools | 33.0.0 |
| NDK | 27.0.12077973 |

Android Studio Hedgehog or newer is recommended. Command-line builds are also supported.

### Command Line

```bash
git clone https://github.com/WOOUMJ/AzusaBA.git
cd AzusaBA

# Debug build (signed with the debug key, installable directly)
./gradlew assembleDebug

# Release build (unsigned)
./gradlew assembleRelease
```

Outputs:

```text
app/build/outputs/apk/debug/app-debug.apk
app/build/outputs/apk/release/app-release-unsigned.apk
```

### Signing the Release Build

The release APK is unsigned by default. Generate a keystore and sign it before installing:

```bash
keytool -genkeypair -v -keystore azusa.jks -alias azusa -keyalg RSA -keysize 2048 -validity 10000
apksigner sign --ks azusa.jks --out AzusaBA-5.2.5.apk \
  app/build/outputs/apk/release/app-release-unsigned.apk
```

You can also use **Build → Generate Signed Bundle / APK** in Android Studio.

> [!NOTE]
> The repository already contains the prebuilt static libraries (`app/src/main/jni/libs/libraries/arm64-v8a/`) and the Xposed API compile-time dependency (`app/libs/xposed-api-82_compileonly.jar`).
> `app/src/main/assets/libNeko_linker.so` is a prebuilt loader; its source code is not included in this repository.

---

## Project Structure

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
│       │   ├── xposed_init              # Xposed entry point
│       │   └── libNeko_linker.so        # Prebuilt loader
│       ├── java/com/kai/lobby/
│       │   ├── HookLoad.java            # Injection, signature check, mode reader
│       │   ├── LauncherActivity.java    # Launcher UI, mode selection, notice
│       │   ├── ModeProvider.java        # Cross-process mode provider
│       │   ├── MainActivity.java        # Overlay attachment
│       │   ├── GLES3JNIView.java        # GLSurfaceView and JNI bridge
│       │   ├── Bridge.java              # Java ↔ Native bridge
│       │   ├── RemoteNotice.java        # Remote notice
│       │   └── RemoteBg.java            # Remote background image
│       ├── jni/
│       │   ├── main.cpp                 # Native logic and ImGui panel
│       │   ├── Game/                    # Feature configuration
│       │   ├── ImGui/                   # Panel UI
│       │   ├── il2cppApi/               # IL2CPP API, xdl, dump utilities
│       │   ├── Tools/                   # Hook and memory utilities
│       │   └── libs/                    # Prebuilt static libraries
│       └── res/                         # Icons, background, scope array
├── gradle/wrapper/
├── build.gradle
├── settings.gradle
└── gradle.properties
```

---

## Configuration & Logs

Most runtime files live in the game's external private directory:

```text
/sdcard/Android/data/<game_package>/files/
```

| File | Purpose |
| --- | --- |
| `azusa_load.log` | Java-layer injection log |
| `azusa_native_log.txt` | Native-layer log |
| `azusa_mode.txt` | Current mode (`phone` / `pc`) |
| `azusa_notice_url.txt` | Notice URL override |
| `azusa_bg_url.txt` | Panel background URL override |
| `azusa_safe.flag` | Safe-mode marker; skips all hooks when present |
| `azusa_hookmask.txt` | Hook mask; skips hooks by bit |

Notice URL override rules:

- Java side (launcher notice dialog): the file must contain `override=1`, followed by an HTTPS URL on the next effective line.
- Native side (in-panel notice page): the first effective line is used as the notice URL.

> [!TIP]
> The actual log path is printed in `azusa_load.log` on the `日志文件 =` line. Paths may differ slightly across OS versions or package names.

---

## FAQ

### The panel does not appear

1. Verify that the module is enabled in LSPosed and the correct game package is scoped.
2. Force-stop the game and relaunch it.
3. On phone mode, press **Volume−**; on PC mode, wait about 3 seconds after entering the game.
4. Some systems intercept volume keys; try opening the panel once and then switching to the background.

### Crash on launch or when entering battle

1. Create an empty file named `azusa_safe.flag` under `/sdcard/Android/data/<game_package>/files/` to boot in safe mode and check whether a hook is responsible.
2. Check `azusa_load.log` and `azusa_native_log.txt` for errors.
3. Game updates may invalidate offsets; wait for an adaptation.

### The replaced lobby character is blank or unchanged

The character's spine asset bundle has not been downloaded locally, so the client cannot render it. Unlocked data does not imply the assets exist.

### Battle features do not work or settlement fails

Battle values are validated by the server, and client-side changes may be rejected. Do not use this in the live game.

### How to configure the signature check

`EXPECTED_SHA256` in `app/src/main/java/com/kai/lobby/HookLoad.java` is empty by default, which skips the check. Fill in the SHA-256 of your own signing certificate to reject repackaged or re-signed modules.

### Notice or background image does not load

Edit `LauncherActivity.NOTICE_URL`, `RemoteNotice.DEFAULT_URL`, and `RemoteBg.DEFAULT_URL`, or override them through the external config files. The `example.com` addresses in the open-source build are placeholders and must be replaced with your own endpoints.

---

## Third-Party Components

| Component | License |
| --- | --- |
| [Dear ImGui](https://github.com/ocornut/imgui) | MIT |
| [Dobby](https://github.com/jmpews/Dobby) | Apache-2.0 |
| [Keystone Engine](https://github.com/keystone-engine/keystone) | GPL-2.0 |
| [fmt](https://github.com/fmtlib/fmt) | MIT |
| [xdl](https://github.com/hexhacking/xdl) | See upstream license |
| [Il2CppDumper](https://github.com/Perfare/Il2CppDumper) related interfaces | See upstream license |

Copyright and licenses of third-party components belong to their respective authors. Follow the corresponding license when using or redistributing them.

---

## Disclaimer

1. This project is for **technical learning, local testing, and personal research only**. It must not be used commercially, resold, or used for any profit-making activity.
2. Using this tool may violate the game's Terms of Service and may lead to account bans, data anomalies, or other losses. **You accept all risks.**
3. This project does not modify server-side game data, but battle-related features may still be validated by the server.
4. This project is not affiliated with or authorized by NEXON, Yostar, or the Blue Archive official team.
5. The author is not liable for any direct or indirect loss caused by the use of this project.
6. Please delete the relevant files after downloading or testing, and support the official game.

---

## Community & Support

- QQ Group: `1075743841`
- Source publisher: ChillVibes808 (QQ: `3924279676`)
- Website: [白洲梓.top](https://白洲梓.top)
- Sponsor (optional): [Sponsor page](https://258fk.egioyf.cn/shop/RSB2MQ9R)

> Sponsorship is entirely voluntary and does not affect free access to this project.

---

## Feedback

Please report issues via GitHub [Issues](https://github.com/WOOUMJ/AzusaBA/issues) and include your device model, OS version, game version, and relevant logs.

---

## License

This project is licensed under the [MIT License](LICENSE), Copyright (c) 2026 ChillVibes808. Third-party components follow their respective licenses.
