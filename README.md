# TSGuard

TSGuard is a TeamSpeak 3 client plugin for Windows x64 and Linux x64. It can reconnect in the background after a kick, return you to your last channel, and automate tasks like setting Away or restoring a channel name.

[Download the latest release](https://github.com/x3BLIND8x/TSGuard/releases/latest) · [Changelog](CHANGELOG.md) · [Report an issue](https://github.com/x3BLIND8x/TSGuard/issues/new)

## Install

Quit TeamSpeak completely before copying the file.

### Windows x64

Copy [`tsguard_win64.dll`](https://github.com/x3BLIND8x/TSGuard/releases/latest/download/tsguard_win64.dll) to `%APPDATA%\TS3Client\plugins\`.

### Linux x64

Download [`tsguard.so`](https://github.com/x3BLIND8x/TSGuard/releases/latest/download/tsguard.so) to your Downloads folder, then paste this into a terminal:

```sh
mkdir -p "$HOME/.ts3client/plugins"
cp "$HOME/Downloads/tsguard.so" "$HOME/.ts3client/plugins/tsguard.so"
```

Reopen TeamSpeak 3. If TSGuard is disabled, turn it on in **Tools → Options → Addons → Plugins**. To update, quit TeamSpeak and copy the new file over the old one. To uninstall, delete the plugin file while TeamSpeak is closed. If a much older installation left `blondguard.so` or `blondguard_win64.dll` in the same folder, remove that file before reopening TeamSpeak.

## Use

Open **Plugins → TSGuard** to enable features for the current server tab.

Toggleable features have two icons:\
Toggle ON: ●\
Toggle OFF: ○

Settings and lists are saved in `tsguard.conf` in your TeamSpeak config folder. AntiMove / AntiKick and event logging are on by default; other toggles are off.

- **Reconnect after a kick:** Enable **Anti Server Kick**. TSGuard reconnects without requesting focus and tries to rejoin the channel you were kicked from. It uses a bookmark if exactly one bookmark name matches the connection hostname (case-insensitive); otherwise it uses the last connection details with default profiles. **Anti Server Temporary Ban** waits until the ban expires, plus five seconds.
- **Kick back after reconnect:** Enable **Kick back after reconnect** as well as **Anti Server Kick**. TSGuard looks up the kicker’s identity after reconnecting to the same server and requests one server kick if that person is still connected.
- **Kick clients who server-kick others:** Enable this toggle to request a server kick for the kicker when your client sees another person get server-kicked. Both kick-back options rely on your TeamSpeak permissions and ignore kicks from TSGuard to avoid loops.
- **Auto-kick list:** Right-click a client and choose **Plugins → TSGuard → Add to auto-kick (this server)**. TSGuard asks to kick that identity now and when it becomes visible again. Click the entry at the bottom of the TSGuard menu to remove it.
- **Restore a channel name:** Right-click a channel and choose **Plugins → TSGuard → Guard / unguard channel name** to save its current name. TSGuard restores that name when someone edits it or when you connect after an offline change, if your permissions allow. Click the same item again to stop guarding the name or before intentionally changing it.
- **Auto Away:** Sets Away after five minutes without input or voice activity in TeamSpeak and clears it when you return.
- **Auto Close Server Message:** Dismisses host-message dialogs that appear within five seconds of joining or reconnecting.

Run `/tsg help` in TeamSpeak for chat commands, or `/tsg status` to check the active settings. Hotkeys are available in TeamSpeak’s hotkey settings.

## Build

Requires CMake, Qt 5.15 Widgets, and the TeamSpeak 3 Plugin SDK (API 26). The SDK bootstrap scripts download the official headers. The plugin uses TeamSpeak’s bundled Qt at runtime.

**Linux:** Install your distribution’s Qt 5 development package (`qt5-base` on Arch, `qtbase5-dev` on Debian or Ubuntu), then run:

```sh
./scripts/bootstrap-sdk.sh
make
make test
```

**Windows:** Install Visual Studio Build Tools with the C++ desktop workload and Qt 5.15 for MSVC x64. Set `CMAKE_PREFIX_PATH` to that Qt installation, then run:

```powershell
.\scripts\bootstrap-sdk.ps1
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
```

The plugin file is written to `build/out/`.
