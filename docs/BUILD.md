# 从源码构建 · Building on Windows

直接使用插件请下载 [Releases](https://github.com/timeance/TS3-MusicShare/releases) 中的 `.ts3_plugin`。以下步骤用于编译源码。

## 环境 · Prerequisites

- Windows 11 x64, Visual Studio with Desktop development with C++, MSVC x64, Windows 11 SDK (including C++/WinRT).
- [TeamSpeak 3 client plugin SDK](https://github.com/teamspeak/ts3client-pluginsdk) for API 26. `TS3_SDK` must contain `include/ts3_functions.h`.
- Qt 5.15.2 MSVC x64 matching the TS3 client. `QT_ROOT` must contain `include`, `lib` and `bin`. Alternatively, set `QT_INCLUDE_DIR`, `QT_LIB_DIR` and `QT_BIN_DIR` individually. Use release libraries.
- [.NET SDK](https://dotnet.microsoft.com/download/dotnet) with `net7.0` targeting support and access to NuGet. The helper uses `LatestMajor` roll-forward for newer installed runtimes.

## 编译 · Build

在 **Developer PowerShell for VS** 中选择 x64 目标架构，进入仓库根目录。按本机情况修改示例路径。也可以在 **x64 Native Tools Command Prompt** 中运行 `powershell`。

From an x64 Visual Studio developer shell, open PowerShell in the repository root. Replace both example paths:

```powershell
$env:TS3_SDK = 'C:\dev\ts3client-pluginsdk'
$env:QT_ROOT = 'C:\Qt\5.15.2\msvc2019_64'
.\build.ps1 -Test
```

脚本输出安装包路径与 SHA-256。每次构建使用独立的 `.build` 子目录，避免旧文件混入新包。只需打包时可省略 `-Test`。

The script prints the SHA-256 hash and package path under a fresh `.build` directory. Omit `-Test` to build without running the checks.

## 验证 · Checks

`-Test` requires an active Windows audio output device. The tests send a short, low-level test signal to it and use UDP on localhost. They do not join a live TeamSpeak server.

| 入口 / Entry point | 验证内容 / Coverage |
| --- | --- |
| `tests/test.cpp` | DLL exports, API version, mixer, mic isolation, ducking and WASAPI process loopback |
| `tests/flowtest.cpp` | Mock bot, nickname fallback, channel changes, rejected moves and stop |
| `Bot/Program.cs --test` | Opus encode/decode, Windows user identity protection and local UDP connection start |

实机检查需要另一位听众：确认能分别调整人声和机器人音量、分享者没有双重回放、切换频道后音乐跟随、停止共享后机器人退出。

For a live check, ask a second listener to adjust voice and music independently. Check for local echo, move channels, then stop sharing and confirm the bot leaves.

## 本地数据 · Local data

机器人身份由 Windows 当前用户保护，保存在 `%LOCALAPPDATA%\TS3AudioShare\musie.identity`。不要将该文件加入仓库或随故障报告上传。连接信息（可能包括服务器和频道密码）通过本地子进程的标准输入传给机器人。

The bot stores its identity under the current Windows user using DPAPI. Keep the identity file out of commits and issue reports. Connection details, including any server and channel passwords, pass to the local bot over standard input.
