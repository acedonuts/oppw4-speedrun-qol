Two QoL tweaks, mostly useful for speedrunning but the dialogue skip is nice for farming. This has only been tested on Linux through Proton. Windows is untested but should work. Multiplayer is untested, no idea on if it will work.


Dialogue Skip: Skips dialog boxes/messages/cutscenes/screen fades. Adapted from Nighlin's old Cheat Engine code.

Speedrun HP starts battles with you at 7.5% HP (configurable) and stops food from healing you (also configurable). 

## Requirements
- Steam version of OPPW4 (build 21009213, the January 2026 update)
- https://github.com/Glubus/oppw4-patcher/releases/tag/v0.2.1 (older versions won't work)

## Manual installation
*This should also work with https://github.com/Glubus/oppw4-launcher*
1. Open the game folder. In Steam, right-click the game and pick Manage > Browse local files.
2. Create the `plugins` folder in the game directory if it doesn't exist yet.
3. Extract `dinput8.dll` and put it next to OPPW4.exe.
4. Extract the `speedrun_qol` folder into the `plugins` folder.
5. On Linux or Steam Deck, add this to the game's launch options:

   ```
   WINEDLLOVERRIDES="dinput8=n,b" %command%
   ```

You should end up with:

```
OPPW4.exe
dinput8.dll
plugins/
  speedrun_qol/
    speedrun_qol.dll
    plugin.toml
    metadata.toml
    speedrun_qol.ini
```

## Settings

Edit `plugins/speedrun_qol/speedrun_qol.ini`. A missing or invalid value will use the default setting.

### `dialogue_skip`

Skip dialogue, system messages, cutscenes, and screen fades.

Default: `on`

### `speedrun_hp`

Start each battle with low HP. If this is off, starting_hp_percentage and stop_healing_from_food will not do anything.

Default: `on`

### `starting_hp_percentage`

HP percentage at the start of each battle. Use a number above 0, maximum of 100. Decimals work. The % symbol is optional. Examples: 7.5 is 7.5% of max HP, 33 is 33%, 100 is full HP. The "PW4 Data by Nighlin" spreadsheet has scaling information for Cheat Death and Undying.

Default: `7.5`

### `stop_healing_from_food`

Prevents food from healing. You still take damage, though.

Default: `on`

## Uninstall
Close the game and delete the plugins/speedrun_qol folder.
