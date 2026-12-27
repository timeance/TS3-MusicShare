<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/assets/title-dark.png">
    <img src="docs/assets/title-light.png" alt="TS3 MusicShare" width="380">
  </picture>
</p>
<p align="center">
  简体中文 · <a href="README.en.md">English</a>　｜　<a href="https://github.com/timeance/TS3-MusicShare/releases">下载安装包</a>
</p>

在 TeamSpeak 3 里和朋友边聊天边听歌。你在网易云音乐放什么，频道里的朋友就听到什么。暂停、切歌，照常在播放器里操作。

**只需分享的人安装插件。** 默认情况下，你和音乐机器人在频道里各占一行。朋友右键机器人就能单独调低音乐，不影响你说话的音量。你自己听到的是播放器原声，不用手动屏蔽机器人。

![频道示意：朋友可以保留 Mia 的人声音量，单独调低 Mia(bot) 的音乐](docs/assets/channel.png)

## 安装

适用环境：Windows 11 x64、TeamSpeak 3 客户端 3.6.2 x64（插件 API 26）。机器人需要微软的 [x64 .NET Runtime](https://dotnet.microsoft.com/zh-cn/download/dotnet) 7 或更高版本，建议安装仍受支持的长期支持版。

1. 从 [Releases](https://github.com/timeance/TS3-MusicShare/releases) 下载以 `.ts3_plugin` 结尾的安装包。
2. 完全退出 TS3，双击安装包，按提示安装。
3. 重新打开 TS3，在「插件」菜单里找到 **TS3 Audio Share**。

## 开始共享

1. 加入语音频道，打开播放器放一首歌。
2. 打开 **插件 → TS3 Audio Share → 应用音频共享**，保留默认的「后台音乐机器人」。
3. 在「共享应用」里选择网易云音乐（`cloudmusic.exe`）或其他桌面应用。找不到时，先从系统托盘打开播放器窗口，再点「刷新」。部分商店应用可能无法采集。
4. 点 **开始共享**。看到机器人加入频道、应用电平随音乐跳动，就可以最小化面板了。

![共享面板示意：选择后台音乐机器人和播放器，设置共享音量，点击开始共享](docs/assets/panel.png)

换频道时，机器人会跟着你走。点「停止共享」或关闭面板，机器人就会退出。切换服务器标签页、断开连接或机器人被单独移出频道时，共享也会停止。

插件会共享所选应用及其子进程的声音。如果选的是浏览器，其他标签页的声音也可能被分享。

## 边聊边听

- **音乐盖过说话声？** 共享音量默认是 35%。你说话时，音乐会自动变小。想让朋友说话时也有同样的效果，勾选「其他人说话时降低音乐音量」，这一项默认关闭。
- **想显示歌名？** 选择网易云音乐桌面版后，机器人默认会显示 `Mia(bot) 正在听：晚风 - 林澈` 这样的昵称。服务器限制昵称长度、改名频率或权限时，歌名可能缩短或暂停更新，音乐仍能播放。
- **机器人进不来？** 它需要一个额外的连接名额、进频道和发言的权限，频道编码要用 Opus Voice 或 Opus Music。没有空位时可以改用「麦克风混音」。

混音模式需要启用麦克风并解除静音。音乐和人声会一起传输，朋友无法分开调节音量，换频道时共享会停止。此模式下歌名同步默认关闭，开启后会修改你本人的昵称。

[从源码构建](docs/BUILD.md) · [第三方组件](docs/THIRD_PARTY.md) · [AGPLv3](LICENSE)
