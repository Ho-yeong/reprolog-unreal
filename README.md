# Reprolog for Unreal

Bug bookmarks, game event log, teleport to the bug.

Reprolog for Unreal is an Unreal Engine plugin that writes what happens inside the game to files: map, player and camera position, game time, frame number, hitches, the input actions you register, and events you send from Blueprint or C++. Each line carries a QueryPerformanceCounter timestamp, so the Reprolog desktop app can line it up with a bug report. Bug bookmarks, the event log and teleporting to a bookmark are planned to work without the app.

The plugin never connects to the internet. It writes only to your project's Saved folder.

## Status

Early development. There is no release yet.

## Supported versions

Target: Unreal Engine 5.5–5.8, Win64.

## Repository layout

- `ReprologHost/` — UE 5.5 C++ project used to develop and test the plugin
- `ReprologHost/Plugins/Reprolog/` — the plugin

## License

The source in this repository is under the [MIT License](LICENSE).
