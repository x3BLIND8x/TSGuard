# Changelog

## 1.1.2

- Restore guarded channel names on connect if they were changed while you were offline.

## 1.1.1

- Keep TSGuard chat messages readable on light and dark chat backgrounds.
- Clarify the menu icons and where to copy the Windows DLL.

## 1.1

- Reconnect in the background after kicks and temporary bans. Use a uniquely named matching bookmark when available and return to the channel you left if possible.
- Remove the three-action limit for move and kick recovery.
- Check for delayed host messages for five seconds after joining or reconnecting.
- Use the active TeamSpeak theme for chat and show one toggle per feature in Controls.
- Add a persistent per-server auto-kick list.
- Add optional kick-back after reconnect, kick-back for observed server kicks, and per-channel name protection.
- Fix Auto Away by tracking input and voice activity in TeamSpeak.
- Ship the Windows DLL and Linux shared library as direct downloads.

## 1.0

- Added Windows x64 and Linux x64 builds.
- Added automated CI and GitHub Releases.
- Added TeamSpeak package and platform-specific installers.
- Added AntiMove / AntiKick, server-kick reconnect, temporary-ban reconnect, Poke/Message Back, Auto Away, group restoration, AutoFollow, return-to-channel, and event logging.
- Added compact plugin-menu status indicators and consistent TSGuard chat output.
