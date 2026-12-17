# Logging what happens in your game

Reprolog writes game events to the Output Log under `LogReprolog`. This works without the Reprolog desktop app. The plugin can also write hitches, map changes, watched values, Gameplay Effects and the two Reprolog nodes to timestamped files for the app. The app does not use these files yet, so they are not written today.

![Maps, possession, player values, damage and hitches in the Output Log](images/event-log.png)

Every game handles health, death, saving and UI in its own way. Pick the row that matches yours. You can combine them.

## Quick guide

| You want to log | Your game does this | Use |
|---|---|---|
| Damage | Calls Apply Damage, Apply Point Damage or Apply Radial Damage | Nothing to set up. **Log Damage** is on by default |
| Damage | Changes a `Health` variable on the character or a component | **Watched Player Values**: add `Health` |
| Damage | Uses the Gameplay Ability System (GAS) | **Watched Player Values**: add the attribute name, and turn on **Log Gameplay Effects** to see who caused it |
| Death | Destroys the pawn | Nothing to set up. **Log Pawn Destroyed** is on by default |
| Death | Keeps the pawn (ragdoll, death animation, moving it to a respawn point) | Watch `Health` or a bool such as `bIsDead`, or put a **Reprolog Event** node where the player dies |
| Saving | Uses Save Game to Slot | Nothing to set up. **Log Saves** is on by default |
| Saving | Writes its own save files | **Reprolog Event** node where the game saves |
| Loading | Any way | **Reprolog Event** node where the game loads |
| UI | Adds a widget with Add to Viewport or Add to Player Screen | Nothing to set up. **Log Widgets** is on by default |
| UI | Switches widgets inside one root widget (CommonUI stacks, Widget Switcher) | **Reprolog Event** node where the screen opens |
| Anything else | Quest steps, boss phases, checkpoints | **Reprolog Event** for a moment, **Reprolog Context** for a state that lasts |

All settings are in **Project Settings > Plugins > Reprolog**.

![The Reprolog page in Project Settings](images/settings.png)

## Watched Player Values

Add variable names, one per line, for example `Health`, `Stamina` or `bIsDead`. Names are not case-sensitive.

```
LogReprolog: Value: Health = 100.00 (BP_Player_C_0)
LogReprolog: Value: Health 100.00 -> 75.00 (BP_Player_C_0)
```

Reprolog looks for each name on every player's pawn, controller and player state, on the components of those three, and in their GAS attribute sets. If a name exists in more than one place, each one is logged with its owner.

- Types: numbers, bools, enums and GAS attributes. Text variables are never read.
- Blueprint variables work as they are. C++ variables need `UPROPERTY()`.
- Ordinary variables are read ten times a second. A change that is undone within a tenth of a second can be missed. GAS attributes report every change.
- Ordinary variables write up to ten lines a second.
- A GAS attribute that changes more than ten times a second, such as regenerating stamina, writes one line a second with the number of changes, for example `Value: Stamina 34.10 -> 43.20 (BP_Player_C_0.MyAttributeSet_0), 91 changes`. A change more than about twice as large as the small ones, such as a hit while poison ticks, keeps its own line. Nothing is written when the value ends the second where it started. If the game crashes, the small changes of the last second are not written.
- Variables inside a struct are not found by name. Use a Reprolog Event node, or copy the value to its own variable.

## Gameplay Ability System

If your project uses the Gameplay Abilities plugin, Reprolog connects to it directly. If it does not, nothing changes and the plugin is not turned on.

1. Add your attribute names, such as `Health`, to **Watched Player Values**.
2. Turn on **Log Gameplay Effects** to log each Gameplay Effect applied to a player, with its causer and instigator.

```
LogReprolog: Value: Health 100.00 -> 75.00 (BP_Player_C_0.MyAttributeSet_0)
LogReprolog: Gameplay effect: instant on BP_Player_C_0, causer BP_Sword_C_2, instigator BP_Enemy_C_1
LogReprolog: Gameplay effect: GE_Poison_C on BP_Player_C_0, causer BP_Trap_C_0, instigator BP_Trap_C_0
```

The Ability System Component can be on the pawn or on the player state. Effects with a duration are logged with their name. Instant effects are logged as `instant`; the value line next to it shows what changed. Repeated ticks of a periodic effect are not logged as effects, but the values they change are.

To log an ability, put a Reprolog Event node after Activate Ability.

## Reprolog Event and Reprolog Context nodes

Right-click in a Blueprint graph and search for `Reprolog`.

![The Reprolog Event and Reprolog Context nodes in an event graph](images/blueprint-nodes.png)

- **Reprolog Event**: something happened now. Name `Player died`, Value `Fell into lava`.
- **Reprolog Context**: a state that stays until it changes. Key `Quest`, Value `3`.

The nodes are removed from packaged games by default. To use them in packaged Development builds, turn on **Keep Nodes in Cooked Builds**.

## Key names

This setting has no effect yet, because it needs a version of the Reprolog app that reads the plugin's files.

For your own bug reports, Reprolog can also record which keys, mouse buttons and gamepad buttons you press. This is off by default. Each person turns it on for themselves in **Editor Preferences > Plugins > Reprolog > Record Key Names**.

- It records names such as `W` or `SpaceBar`, when they were pressed and when they were released. It does not read characters.
- It works only in Play In Editor, while the Reprolog app is running, and while the game viewport itself has the keyboard focus. Keys pressed in other editor windows or other programs are not recorded.
- Nothing is recorded while a text box, a button or another widget in the game has the focus, or while the console is open.
- Mouse movement, the mouse wheel and analog sticks are not recorded. Use **Recorded Input Actions** in the project settings for those.
- If your game reads typed text directly from key presses, without a text box, Reprolog cannot tell typing from playing. Leave this off in such a project.
- While it is on, the Reprolog Bookmarks window says so at the top, and a notification appears the first time you start Play In Editor. Both have a **Turn Off** button.
- Packaged games never record key names.

To record what a key does in the game, not which key it was, add your Input Actions to **Recorded Input Actions** in **Project Settings > Plugins > Reprolog**.

## Multiplayer

In a multiplayer game, lines from `Event Log` end with `[server]` or `[client 1]`. Damage is logged on the server, because the engine applies it there.
