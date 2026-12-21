# YGOPro Star · 星海猜拳增强版

A Windows desktop UI fork of [MyCard YGOPro](https://github.com/mycard/ygopro). Independent project, based on the December 20, 2026 client revision.

**[下载完整客户端源码包](ygopro-star-source.zip)** · [校验值](SHA256SUMS) · [GPL v2](LICENSE)

## 看什么

- **星海界面**　大厅、房间、单人模式与录像列表沿用同一套视觉设计，牌桌保持深色。启动过场尊重系统动画偏好。核心布局见 [night_pages.h](night_pages.h)。
- **对局工作台**　保留组卡工作台、录像搜索与回合定位、连锁默认选项和低时限提醒。完整实现位于压缩包的 gframe 目录。
- **猜拳与先后攻**　自动猜拳和自动选先后攻可以分别开关。手动操作优先。首投与平局重投分别建模，只在观察结果后更新。详见 [自适应模型](auto_rps_adaptive.h)。
- **独立基准测试**　模拟固定、轮换、交替、偏置和均匀随机等七类对手。均匀随机组 v4 在 12,000 次模拟中获胜 6,029 次（50.24%）。此结果仅描述模拟环境，不代表线上胜率。使用任何自动功能前请核对所在平台及赛事规则。

## 从一场对局到一份复盘

1. 在组卡工作台打开「笔记」，记录起手思路或换备计划。可用井号分级标题、列表与粗体。笔记自动保存。
2. 对局结束后，在提示框选「加入档案」或「转为 Combo」。进入「Combo」可以录制、绑定最新录像和播放回放。回放文件需保留在本地。
3. 点击「导出 DOCX」，在工作目录的 deck-notes 文件夹中查看卡组理解文档。分享前检查笔记和对手信息。

## 对局设置

| 目标 | 操作 |
| --- | --- |
| 只在可连锁时提示 | 在辅助设置勾选「开局默认可用时点」。即使同时选中显示所有时点，这一项也优先。仅设置开局初值，对局中可手动切换。 |
| 低时限提醒 | 复制 [timer_alert.conf.example](timer_alert.conf.example) 为工作目录中的 timer_alert.conf，保留已有配置备份，重启客户端。示例在自己剩余 30 秒时显示横幅，默认静音。 |
| 每 5 秒播报 | 将示例中的 voice 改为 1，保留 speak_every = 5。在程序旁的 timer_voice 目录放入自行准备的 01.wav 至 30.wav。客户端用 30.wav 探测目录。源码包不附带语音。 |
| 保留先后攻手选 | 在决斗准备页开启自动猜拳，保留「先后攻 · 手选」。出拳前手选会取消本次自动动作。 |
| 切回旧猜拳策略 | 关闭客户端，在 system.conf 中保留 auto_rps_v3 = 1，设置 auto_rps_v4 = 0。切回新版时两项都设为 1。 |

计时器以服务端剩余时间为准。补时回升后不会立即倒播，发送操作后停止本轮计时。以上为源码行为说明，未验证线上匹配。

## 最快验证

在 Visual Studio 2022 的 x64 Native Tools 命令提示符里，进入解压后的 tests 目录。也可仅下载仓库根目录下 bench.cpp 和两个 auto_rps 头文件到同一目录。

```bat
cl /nologo /EHsc /std:c++17 /utf-8 /O2 /MT bench.cpp
bench.exe
```

在仓库根目录另行运行以下检查，无需游戏资源。验证四种连锁设置组合，以及对方计时、阈值、补时、静音等八项计时行为。

```bat
cl /nologo /EHsc /std:c++17 /utf-8 /O2 /MT settings_test.cpp
settings_test.exe
```

## 完整工程

1. 解压 ygopro-star-source.zip 到较短的本地路径。使用 Visual Studio 2022 C++ v143 和 Windows SDK 10.0.26100.0。
2. 从 [Microsoft.Web.WebView2 官方 NuGet 包](https://www.nuget.org/packages/Microsoft.Web.WebView2) 取得 SDK，解压到工程根目录 deps/webview2，使 build/native/include/WebView2.h 和 build/native/x64/WebView2LoaderStatic.lib 位于该目录下。
3. 使用 VS 开发者命令提示符执行以下命令。保留随包提供的工程文件，避免重新生成时丢失自定义参数。

```bat
msbuild build\YGOPro.sln /m:1 /p:Configuration=Release /p:Platform=x64
```

4. 在个人合法取得的兼容运行资源副本中启动生成的客户端，工作目录应包含 cards.cdb、script、字体、贴图及必要配置。资源路径已改为相对路径。旧版可选 WebView2 页面与本地匹配服务不随包分发。

### 本次构建验证

本地从源码编译了 10 个依赖库和 25 个客户端编译单元。若 MSBuild 在最后一步报 LNK1101（MSPDB140.DLL 版本不匹配），可在 VS 2022 x64 Native Tools 命令提示符中，从工程根目录使用同一套 MSVC 的链接器直接生成程序。以下方式不生成调试符号。本次验证到链接成功为止，未进行联网实战。

```bat
set "LIB=%CD%\deps\webview2\build\native\x64;%CD%\bin\release\x64;%LIB%"
link /NOLOGO /LTCG /DEBUG:NONE /OUT:Star.exe /SUBSYSTEM:WINDOWS /MACHINE:X64 /OPT:REF /OPT:ICF obj\x64\Release\YGOPro\*.obj obj\x64\Release\YGOPro\ygopro.res event.lib freetype.lib irrlicht.lib jpeg.lib lua.lib lzma.lib ocgcore.lib png.lib sqlite.lib zlib.lib ws2_32.lib iphlpapi.lib winmm.lib winhttp.lib opengl32.lib glu32.lib imm32.lib version.lib ole32.lib oleaut32.lib uuid.lib gdi32.lib user32.lib advapi32.lib shell32.lib comdlg32.lib
```

## 范围与来源

本包包含客户端 C++ 源码、ocgcore、引擎依赖源码、VS 解决方案、星海背景和离线测试。没有打包个人安装目录、游戏卡图卡库、卡组、录像、账号、缓存、对战日志、预编译程序和 Git 历史。运行后生成的文件可能包含个人数据，请勿直接公开运行目录。

上游说明见压缩包 UPSTREAM.md，主项目许可证见 LICENSE，各依赖保留各自许可。非官方社区项目，与游戏发行方无隶属关系。
