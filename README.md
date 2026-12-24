# Reprolog for Unreal

Bug bookmarks, game event log, teleport to the bug.

![Reprolog: bookmark a bug, go back to it. The bookmark window shows a screenshot, a note, the location and game values.](docs/images/overview.jpg)

Reprolog for Unreal is an Unreal Engine plugin for going back to a bug. One key saves the map, position, game values and a screenshot. The editor opens the same place again, or starts the game there. It also writes game events such as damage, map changes and hitches to the Output Log.

The plugin is also made to work with the Reprolog desktop app, by writing timestamped files that the app can line up with a bug report. The app does not read these files yet. Everything above works without it.

The plugin never connects to the internet. It writes only to your project's Saved folder.

## How it works

| | |
|---|---|
| ![Press F6 while playing to save a bookmark](docs/images/press-f6.jpg) | ![The bookmark list with a screenshot, note, location and game values](docs/images/bookmark-list.jpg) |
| ![Go to Location moves the level editor camera to the bookmark](docs/images/go-to-location.jpg) | ![Play from Here starts the game at the bookmark](docs/images/play-from-here.jpg) |

Reprolog also writes game events to the Output Log:

![Maps, possession, player values, damage and hitches in the Output Log](docs/images/event-log.png)

## Install

Get Reprolog from [Fab](https://www.fab.com/listings/f6a95daa-8d5d-41a4-b34f-2522f7e03331), or build it from this repository.

1. Put the `Reprolog` folder in your project's `Plugins` folder, or install it to the engine.
2. Open **Edit > Plugins**, turn on **Reprolog** and restart the editor. It is off until you turn it on.

To package a project without C++ code, you need Visual Studio with the C++ tools, as for other plugins with code. The plugin is compiled into your Development builds. Shipping builds do not contain it.

If a packaged Development game stops at the start with "module 'ReprologRuntime' could not be found", check that `Reprolog.uplugin` in your project's `Plugins` folder has the line `"EnabledByDefault": false,`. Unreal's BuildPlugin command removes it. The editor shows a notification with a **Fix** button when this is the case.

## Status

Version 1.0.0 is released on [Fab](https://www.fab.com/listings/f6a95daa-8d5d-41a4-b34f-2522f7e03331). The source of each release is tagged, for example [`v1.0.0`](https://github.com/Ho-yeong/reprolog-unreal/tree/v1.0.0).

## Guides

- [Bug bookmarks](docs/bug-bookmarks.md): save the map, position and a screenshot with one key
- [Logging what happens in your game](docs/logging-game-events.md): damage, death, saves, UI and the Gameplay Ability System
- [Performance](docs/performance.md): measured cost and how to measure your own game

## Supported versions

Target: Unreal Engine 5.5–5.9, Win64.

Version 1.0.0 is the last one for Unreal Engine 5.5 and 5.6. Later versions need 5.7 or newer. The source for 5.5 and 5.6 stays available under the tag [`v1.0.0`](https://github.com/Ho-yeong/reprolog-unreal/tree/v1.0.0), without further updates.

## Repository layout

- `ReprologHost/` — UE 5.5 C++ project used to develop and test the plugin
- `ReprologHost/Plugins/Reprolog/` — the plugin

## License

The source in this repository is under the [Apache License 2.0](LICENSE). See [NOTICE](NOTICE).

## Trademark

"Reprolog" and the Reprolog logo are trademarks of STUDIO3F and are not covered by the license. If you fork or modify this plugin, give it a different name.

## Contributing

We are not accepting outside code contributions yet. Please open an issue instead.
