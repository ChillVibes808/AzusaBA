# AzusaBA


**简体中文** | [English](README_EN.md) | [日本語](README_JA.md)

<p align="center">
  <img src="app/src/main/res/mipmap-xxxhdpi/ic_launcher.png" alt="AzusaBA" width="160">
</p>

基于 **LSPosed** 框架的《蔚蓝档案》（Blue Archive / ブルアカ）第三方本地研究插件，通过 IL2CPP Hook 与 ImGui 悬浮面板，提供记忆大厅、本地显示与战斗数值相关的调试功能。

> [!WARNING]
> 本项目仅用于**本地测试、学习与个人研究**，不鼓励也不建议用于线上游戏环境。
> 使用前请确认符合游戏服务条款，并自行承担账号封禁、数据异常等风险。
> 本项目与 NEXON、Yostar、蔚蓝档案官方**没有任何关系**，不提供游戏本体、账号或游戏资源。
> **禁止倒卖、商用或用于任何盈利行为。**

---

## 公开声明

这份源码无偿公开，开放给大家学习参考。
所有内容免费，不收取任何费用。
希望各位拿它用来练手学习，不要拿去打包倒卖、收费变现。
创作不易，拒绝借我的成果圈钱，感谢理解。

---

## 目录

- [功能特性](#功能特性)
- [支持环境](#支持环境)
- [安装与使用](#安装与使用)
- [从源码构建](#从源码构建)
- [项目结构](#项目结构)
- [配置与日志](#配置与日志)
- [常见问题](#常见问题)
- [第三方组件](#第三方组件)
- [免责声明](#免责声明)
- [交流与支持](#交流与支持)

---

## 功能特性

所有功能**默认关闭**，需要在悬浮面板中手动开启。未开启任何开关时，注入后的行为与未注入基本一致。

| 模块 | 功能 | 说明 |
| --- | --- | --- |
| 记忆大厅 | 解锁所有记忆大厅 | 让未拥有的记忆大厅进入可选列表 |
| 记忆大厅 | 替换大厅角色 | 指定角色 ID 替换当前大厅角色 |
| 记忆大厅 | 全局替换 | 所有大厅角色位替换为目标角色 |
| 记忆大厅 | 特殊学生快捷选择 | 阿罗娜、普拉娜、凛、桃可等无记忆大厅数据的角色 |
| 战斗 | 伤害倍率 | 仅影响本地计算 |
| 战斗 | 锁血 | 我方受击伤害归零 |
| 战斗 | 人物移速 / 射程 | 本地数值倍率 |
| 战斗 | 枪械射速 | 本地数值倍率 |
| 外观 | 大厅人物自动旋转 / 缩放 / 倒立 | 纯本地视觉 |
| 特效 | 下雨 / 下雪 / 界面字号 | 纯本地视觉 |
| 显示 | 本地等级 | 仅本地显示 1–90 级，服务器数据不变 |
| 面板 | 音量− 唤起 / PC 端自动弹出 | 基于 ImGui + OpenGL 的悬浮面板 |
| 其他 | 公告与背景图远程拉取 | 地址可自行配置 |

> [!CAUTION]
> 战斗类数值由服务器校验，可能出现战斗不结算、数据回滚甚至封号。**请勿在线上环境使用。**
> 未拥有角色的记忆大厅受资源限制：客户端没有对应的 spine 资源包时，即使数据解锁也无法正常渲染。

---

## 支持环境

| 项目 | 要求 |
| --- | --- |
| 系统版本 | Android 5.0（API 21）及以上 |
| CPU 架构 | **仅 arm64-v8a** |
| 框架 | LSPosed（Xposed API 82，`xposedminversion` 53） |
| 权限 | Root + LSPosed |
| 源码版本 | 5.2.5 |

支持的游戏包名（LSPosed 作用域中勾选你实际使用的版本即可）：

| 版本 | 包名 |
| --- | --- |
| 国服 | `com.RoamingStar.BlueArchive` |
| 国际服 | `com.nexon.bluearchive` |
| 日服 | `com.YostarJP.BlueArchive` |
| B 服 | `com.RoamingStar.BlueArchive.bilibili` |

---

## 安装与使用

1. 从 [Releases](https://github.com/WOOUMJ/AzusaBA/releases) 下载 APK，或参考下文自行编译。
2. 在装有 LSPosed 的设备上安装 APK。
3. 打开 **LSPosed 管理器 → 模块 → AzusaBA**，启用模块。
4. 在模块的**作用域**中勾选你实际游玩的蔚蓝档案包名（可多选）。
5. 强制停止游戏进程，然后重新启动游戏。
6. 打开桌面上的 **AzusaBA**，选择运行模式：
   - **手机端**：进入游戏后按 **音量−** 键唤起面板。
   - **PC 端**（模拟器/多开环境）：进入游戏约 3 秒后自动弹出面板。
7. 点击「打开蔚蓝档案」或直接从桌面启动游戏。

> [!TIP]
> 首次使用建议在**游戏大厅或标题界面**完成挂载，避免在战斗初始化阶段插入 GL 悬浮层导致闪退。
> 若面板没有出现，请先确认 LSPosed 作用域是否正确，然后强制停止游戏重试。

---

## 从源码构建

### 构建环境

| 工具 | 版本 |
| --- | --- |
| JDK | 17 |
| Gradle | 8.1.1（仓库已包含 Wrapper） |
| Android Gradle Plugin | 8.1.4 |
| Android SDK Platform | 33 |
| Build-Tools | 33.0.0 |
| NDK | 27.0.12077973 |

推荐使用 Android Studio Hedgehog 或更高版本直接打开项目；也可以使用命令行构建。

### 命令行构建

```bash
git clone https://github.com/WOOUMJ/AzusaBA.git
cd AzusaBA

# Debug 包（自动使用调试签名，可直接安装）
./gradlew assembleDebug

# Release 包（未签名）
./gradlew assembleRelease
```

构建产物：

```text
app/build/outputs/apk/debug/app-debug.apk
app/build/outputs/apk/release/app-release-unsigned.apk
```

### 签名 Release 包

Release 包默认未签名，需要自行生成并配置签名后安装：

```bash
keytool -genkeypair -v -keystore azusa.jks -alias azusa -keyalg RSA -keysize 2048 -validity 10000
apksigner sign --ks azusa.jks --out AzusaBA-5.2.5.apk \
  app/build/outputs/apk/release/app-release-unsigned.apk
```

也可以在 Android Studio 中使用 **Build → Generate Signed Bundle / APK** 完成签名。

> [!NOTE]
> 仓库已包含编译所需的预编译静态库（`app/src/main/jni/libs/libraries/arm64-v8a/`）与 Xposed API 编译依赖（`app/libs/xposed-api-82_compileonly.jar`），无需额外下载。
> `app/src/main/assets/libNeko_linker.so` 为预编译加载器，其源码未包含在本仓库中。

---

## 项目结构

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
│       │   ├── xposed_init              # Xposed 入口类声明
│       │   └── libNeko_linker.so        # 预编译加载器
│       ├── java/com/kai/lobby/
│       │   ├── HookLoad.java            # 注入入口、签名校验、模式读取
│       │   ├── LauncherActivity.java    # 桌面入口、模式选择、公告
│       │   ├── ModeProvider.java        # 跨进程读取运行模式
│       │   ├── MainActivity.java        # 悬浮层挂载
│       │   ├── GLES3JNIView.java        # GLSurfaceView 与 JNI 桥
│       │   ├── Bridge.java              # Java ↔ Native 通信
│       │   ├── RemoteNotice.java        # 远程公告
│       │   └── RemoteBg.java            # 远程背景图
│       ├── jni/
│       │   ├── main.cpp                 # Native 主逻辑与 ImGui 面板
│       │   ├── Game/                    # 功能配置结构
│       │   ├── ImGui/                   # 面板 UI
│       │   ├── il2cppApi/               # IL2CPP API、xdl、dump 工具
│       │   ├── Tools/                   # Hook 与内存工具
│       │   └── libs/                    # 预编译静态库
│       └── res/                         # 图标、背景、作用域数组
├── gradle/wrapper/
├── build.gradle
├── settings.gradle
└── gradle.properties
```

---

## 配置与日志

大部分运行时文件位于游戏的外部私有目录：

```text
/sdcard/Android/data/<游戏包名>/files/
```

| 文件 | 作用 |
| --- | --- |
| `azusa_load.log` | Java 层注入日志 |
| `azusa_native_log.txt` | Native 层运行日志 |
| `azusa_mode.txt` | 当前运行模式（`phone` / `pc`） |
| `azusa_notice_url.txt` | 公告地址覆盖配置 |
| `azusa_bg_url.txt` | 面板背景图地址覆盖配置 |
| `azusa_safe.flag` | 安全模式标记，存在时跳过全部 Hook |
| `azusa_hookmask.txt` | Hook 遮罩，按位跳过指定 Hook |

公告地址覆盖规则：

- Java 侧（桌面 APP 公告弹窗）：文件中需包含 `override=1`，并在下一有效行写入 HTTPS 地址。
- Native 侧（面板内公告页）：读取文件中的第一个有效行作为公告地址。

> [!TIP]
> 实际日志路径会打印在 `azusa_load.log` 的 `日志文件 =` 一行中；不同系统版本或包名可能略有差异。

---

## 常见问题

### 面板没有出现

1. 确认 LSPosed 中已启用模块，并勾选正确的游戏包名。
2. 强制停止游戏后重新启动。
3. 手机端按 **音量−**；PC 端进入游戏后等待约 3 秒。
4. 部分系统会拦截音量键，可尝试先打开一次面板再切后台。

### 启动或进入战斗时闪退

1. 在 `/sdcard/Android/data/<游戏包名>/files/` 下新建空文件 `azusa_safe.flag`，以安全模式启动，判断是否为 Hook 引起。
2. 查看 `azusa_load.log` 与 `azusa_native_log.txt` 中的错误信息。
3. 游戏更新后偏移可能失效，需要等待适配。

### 替换记忆大厅后人物空白或仍是原角色

该角色的 spine 资源包未下载到本地，客户端无法渲染。数据解锁不等于资源存在。

### 战斗功能无效或结算异常

战斗数值由服务器校验，客户端修改可能被拒绝。请勿在线上环境使用。

### 签名校验如何配置

`app/src/main/java/com/kai/lobby/HookLoad.java` 中的 `EXPECTED_SHA256` 默认为空，表示跳过校验。填入你自己签名证书的 SHA-256 后，被重打包或改签名的模块将被拒绝注入。

### 公告或背景图不显示

修改 `LauncherActivity.NOTICE_URL`、`RemoteNotice.DEFAULT_URL`、`RemoteBg.DEFAULT_URL`，或通过外部配置文件覆盖。开源版本中的 `example.com` 均为占位地址，需要替换为你自己的地址。

---

## 第三方组件

| 组件 | 许可证 |
| --- | --- |
| [Dear ImGui](https://github.com/ocornut/imgui) | MIT |
| [Dobby](https://github.com/jmpews/Dobby) | Apache-2.0 |
| [Keystone Engine](https://github.com/keystone-engine/keystone) | GPL-2.0 |
| [fmt](https://github.com/fmtlib/fmt) | MIT |
| [xdl](https://github.com/hexhacking/xdl) | 遵循原项目许可证 |
| [Il2CppDumper](https://github.com/Perfare/Il2CppDumper) 相关接口 | 遵循原项目许可证 |

第三方组件的版权与许可证归各自作者所有，使用或再分发时请遵守对应协议。

---

## 免责声明

1. 本项目仅供**技术学习、本地测试与个人研究**，不得用于商业用途、倒卖或任何盈利行为。
2. 使用本工具可能违反游戏服务条款，导致账号封禁、数据异常或其他损失，**使用者需自行承担全部风险**。
3. 本项目不修改游戏服务器数据，但战斗类功能仍可能被服务器校验。
4. 本项目与 NEXON、Yostar、蔚蓝档案官方无任何关联，也未获得其授权。
5. 作者不对因使用本项目产生的任何直接或间接损失负责。
6. 请在下载或体验后自行删除相关文件，支持正版游戏。

---

## 交流与支持

- QQ 群：`1075743841`
- 源码发布者：[ChillVibes808](https://github.com/ChillVibes808)（QQ：`3924279676`）
- 官网：[白洲梓.top](https://白洲梓.top)
- 赞助（完全自愿）：[赞助地址](https://258fk.egioyf.cn/shop/RSB2MQ9R)

> 赞助完全自愿，不影响本项目的免费使用。

---

## 反馈

请通过 GitHub [Issues](https://github.com/WOOUMJ/AzusaBA/issues) 反馈问题，并附上设备型号、系统版本、游戏版本与相关日志。

---

## 许可

本项目采用 [MIT License](LICENSE) 开源，Copyright (c) 2026 ChillVibes808。第三方组件遵循各自的许可证。
