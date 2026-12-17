# Bug bookmarks

Press **F6** while the game is running to save a bookmark of what you see. This works in Play In Editor and in packaged Development builds, without the Reprolog desktop app.

![Press F6 while playing to save a bookmark](images/press-f6.jpg)

A bookmark holds:

- the map, the position and rotation of the pawn and the camera, the field of view
- game time and frame number
- the values listed in **Watched Player Values** and the current **Reprolog Context** values
- engine version, build configuration and project version
- a screenshot, including the game's UI
- a `BugItGo` command that returns to the same place

Bookmarks are saved in `Saved/Reprolog/Bookmarks`, one `.json` file and one `.png` file each. Nothing is sent anywhere.

## Looking at bookmarks

Open **Tools > Reprolog Bookmarks** in the editor. Select a bookmark to see its screenshot and details, or search for a word in the map name or the note. The details are beside the list, or below it when the window is taller than it is wide.

![The bookmark list with a screenshot, note, location and game values](images/bookmark-list.jpg)

- **Go to Location** opens the map, after asking about unsaved changes, and moves the level viewport to what the player saw. In a World Partition map the area around it is loaded. Double-clicking a bookmark does the same. Stop Play In Editor first.
- **Play from Here** opens the map and starts Play In Editor with the pawn where it was and the player looking the same way. Health, quests and the rest of the game start fresh. If your game gives the player a pawn later, for example after a menu, the pawn is moved when it appears, up to 60 seconds after the start.
- **Note** is saved when you click somewhere else.
- The **copy** icon (Copy BugItGo) copies an engine console command for the same place. It works without this plugin, but has no map name, so open the right map first.
- The **folder** icon opens the folder with the bookmark's files. To share a bookmark, send both files. Put files you receive in `Saved/Reprolog/Bookmarks` and they appear in the list.
- The **delete** icon removes, after asking, the bookmark and its screenshot for good.

![Go to Location: the bookmark beside the level editor at the same place](images/go-to-location.jpg)

![Play from Here: the bookmark beside the game started at the same place](images/play-from-here.jpg)

## Good to know

- The key works while the game viewport, or a menu inside it, has the keyboard focus. Click the viewport first if you were working in another editor panel.
- Ctrl, Alt or Shift together with the key does not save a bookmark.
- The game still receives the key. If your game already uses F6, choose another key in **Project Settings > Plugins > Reprolog > Bug Bookmarks**. Mouse and gamepad buttons can be used too.
- You can also type `Reprolog.Bookmark` in the console, or run it from a Blueprint with Execute Console Command.
- Taking the screenshot can cause a short hitch.
- If the game window is minimized, the screenshot shows the game without its UI.
- In split screen, the position is that of the first player.
