# Bug bookmarks

Press **F6** while the game is running to save a bookmark of what you see. This works in Play In Editor and in packaged Development builds, without the Reprolog desktop app.

A bookmark holds:

- the map, the position and rotation of the pawn and the camera, the field of view
- game time and frame number
- the values listed in **Watched Player Values** and the current **Reprolog Context** values
- engine version, build configuration and project version
- a screenshot, including the game's UI
- a `BugItGo` command that returns to the same place

Bookmarks are saved in `Saved/Reprolog/Bookmarks`, one `.json` file and one `.png` file each. Nothing is sent anywhere.

## Good to know

- The key works while the game viewport, or a menu inside it, has the keyboard focus. Click the viewport first if you were working in another editor panel.
- Ctrl, Alt or Shift together with the key does not save a bookmark.
- The game still receives the key. If your game already uses F6, choose another key in **Project Settings > Plugins > Reprolog > Bug Bookmarks**. Mouse and gamepad buttons can be used too.
- You can also type `Reprolog.Bookmark` in the console, or run it from a Blueprint with Execute Console Command.
- Taking the screenshot can cause a short hitch.
- If the game window is minimized, the screenshot shows the game without its UI.
- In split screen, the position is that of the first player.
