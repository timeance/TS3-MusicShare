<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/assets/title-dark.png">
    <img src="docs/assets/title-light.png" alt="TS3 MusicShare" width="380">
  </picture>
</p>
<p align="center">
  <a href="README.md">简体中文</a> · English　｜　<a href="https://github.com/timeance/TS3-MusicShare/releases">Download</a>
</p>

Listen to music with friends while chatting in TeamSpeak 3. Play a song in NetEase Cloud Music or another app, then pause or skip tracks in your player as usual.

**Only the person sharing needs the plugin.** By default, you and the music bot appear as separate entries in the channel. Friends can right-click the bot to turn down the music without lowering your voice. The plugin mutes the bot locally so you only hear your player.

![Channel example: a listener turns down Mia(bot) while keeping Mia's voice at its original volume](docs/assets/channel-en.png)

## Install

For Windows 11 x64 and TeamSpeak 3 client 3.6.2 x64 (plugin API 26). The bot requires Microsoft's [x64 .NET Runtime](https://dotnet.microsoft.com/download/dotnet) 7 or later. Choose a supported LTS release.

1. Download the `.ts3_plugin` file from [Releases](https://github.com/timeance/TS3-MusicShare/releases).
2. Quit TS3 completely and double-click the package to install it.
3. Reopen TS3 and look for **TS3 Audio Share** in the Plugins menu.

## Start sharing

The plugin interface is in Chinese. The labels below match the controls in the panel.

1. Join a voice channel and start playing music.
2. Open **Plugins → TS3 Audio Share → 应用音频共享** (Share app audio). Keep the default `后台音乐机器人` (background music bot).
3. Under `共享应用` (App), select NetEase Cloud Music (`cloudmusic.exe`) or another desktop player. If it's missing, restore its window from the system tray and click `刷新` (Refresh). Some Microsoft Store apps may not work.
4. Click **开始共享** (Start sharing). Once the bot joins and the level meter moves, you can minimize the panel.

![Panel guide: choose the bot, select a player, set the volume and start sharing](docs/assets/panel-en.png)

The bot follows you when you change channels. Click `停止共享` (Stop sharing) or close the panel to disconnect it. Sharing also stops if you switch server tabs, disconnect or the bot is moved out of your channel without you.

The plugin captures the selected app and its child processes. Choosing a browser may share audio from multiple tabs.

## Listening together

- **Music too loud?** Shared volume starts at 35%. Music gets quieter when you speak. To do the same when friends speak, enable `其他人说话时降低音乐音量` (off by default).
- **Want to show the track?** With the NetEase Cloud Music desktop app, the bot shows the title and artist by default, e.g. `Mia(bot) 正在听：晚风 - 林澈`. Server restrictions on nickname length, changes or permissions can shorten the title or pause updates without stopping the music.
- **Bot can't join?** Check for a spare connection slot, permission to connect, join and speak, and an Opus Voice or Opus Music channel. If there are no spare slots, switch to `麦克风混音` (Mic mix).

Mic mix requires an active, unmuted microphone. Friends hear music and voice together and cannot adjust them separately. Changing channels stops sharing. Track display is off by default in this mode because it changes your own nickname.

[Build from source](docs/BUILD.md) · [Third-party components](docs/THIRD_PARTY.md) · [AGPLv3](LICENSE)
