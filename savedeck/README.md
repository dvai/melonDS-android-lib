# SaveDeck 掌机核心测试版

在游戏的内置模拟器核心列表选择下列 ARM64 选项。首次使用时按需从 OSS 核心镜像下载到本地目录，不再随 APK 内置。现有 mGBA 和 melonDS HD 仍为默认选项，32 位进程不显示实验核心。

| 入口 | 实现与限制 |
| --- | --- |
| mGBA · 宽屏 | mGBA 143adf5，采用 FullDex 的渲染改动和本地 Libretro 适配。默认请求 16:9，实际宽度由游戏配置限制。匹配时最多 284×160，未匹配时 240×160。核心设置可更改比例，重启游戏后生效。 |
| GBA DS · 双屏 | kyannon/gba-ds 1.9.6，已集成 mGBA 宽屏渲染。未启用或未匹配游戏输出 480×640；匹配且启用宽屏时最高输出 568×640（上屏最高 284×160 的 2 倍，下屏 480×320 居中）。SaveDeck 分别绘制两个面板，可交换或拆到两块屏幕。下屏仅用于显示。 |
| WideMelon · 上屏宽屏 | SaveDeck melonDS HD 的 GLES 3.2 后端移植 WideMelon 投影。上屏 342×192，2D 和下屏保持 256×192。支持 1–4 倍渲染。无法初始化硬件渲染时回退至原生 256×384。游戏可能提前剔除视野外的物体。 |

游戏内存档沿用原有路径，三种核心的即时存档按游戏、核心分别保存。真机回归请使用存档副本，测试冷启动、切换核心、即时存档、触控四角、交换屏幕和外接屏热插拔。没有对用户设备做安装测试。

## 重建

在工程根目录执行 `ANDROID_HOME=/path/to/sdk bash tools/handheld-cores/build.sh`。要求 NDK 27.2.12479018、SDK CMake 3.22.1、Python 3、Git、make、patch、curl、shasum。首次下载到本目录的 build 缓存，校验 SHA-256 后构建。重建会替换 app/src/main/jniLibs/arm64-v8a 下对应的三个核心。常规 Gradle 构建直接使用随工程提供的库。

- [GBA DS](https://github.com/dvai/gba-ds/tree/340da4873f0ede03f943a937a79f63cc8465ac1e) 和 [mGBA](https://github.com/mgba-emu/mgba/commit/143adf5aa2a60c6036810b0cd72445e13d74b0e6)
- [FullDex GBA](https://github.com/dvai/fulldex/tree/d13ee949642113e8871d70e11a21832c0d170e0e/gba) 的渲染补丁和 42 组游戏配置。widescreen/patches.tar.gz 收录该版本 gba/wide-patches 目录和 GPLv3 许可。mgba-wide.patch 和 widescreen 目录中的 Libretro 适配基于 Yizhao He 的工作（22b57510591ff95fbbf74754b340ed0511604802，GPLv3），由 SaveDeck 调整设置键和默认比例。
- [WideMelon](https://github.com/dvai/melonDS-android-lib/tree/6ff56eb3e355c7d1987b66149442ebddf454afa6) 的 WideMelon.h 结合 widemelon.patch 移植到 [原 HD 适配器](../melonds-hd/README.md)。每个 GL 上下文使用固定宽度，不改变原版 HD 构建。

## 测试

`./gradlew :app:testDebugUnitTest :app:assembleDebug` 运行单元测试并生成调试包。用 C++17 编译 tools/dual-screen-regression/nds-screen-layout.cpp，头文件目录为 app/src/main/cpp。运行生成的程序验证面板裁剪与触摸映射。

smoke-gba.c 使用上游 third_party/libretro/libretro.h，分别链接两个 GBA 核心。请在临时目录执行测试，生成独立的 test.gba。宽屏库运行参数为 TEST 240 160 和 A8PE 284 160，双屏库为 TEST 480 640。使用自制 ARM 空循环和模拟产品码检查尺寸、回调、序列化与恢复，不包含游戏数据，也不证明特定游戏的地图和画面正确。

本目录补丁遵循对应上游许可。参见 app/src/main/assets/licenses/builtin-simulator.txt。构建产物仅用于测试，未上传到线上核心服务。
