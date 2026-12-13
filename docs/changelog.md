## v1.2.1

- In VR, the menu shows with a mod that hides the HUD's messages: it was invisible, while its wrist buttons showed.
- An MCM mod that applies its settings as MCM's menu closes now applies your changes as you minimize the menu, so you see them in the game before you Keep. Revert after that puts the old values back in the game too.
- An MCM mod's image drawn as vectors, as Baka Fullscreen Pip-Boy's, is shown: its shapes are drawn with their colors, without the text in it, as Baka Wait Anywhere's title.
- A key you pick for an MCM hotkey has the Save mark beside its name, and the Save tag in the help line, as it is bound only when you Save: it had the plain dot of a change whose timing isn't known.
- The VR numeric keyboard has its digits as a phone's keypad, 1 2 3 on top, where it had 7 8 9 on top.

## v1.2.0

- **Translations:** the menu comes in German, French, Spanish, Italian, Polish, Brazilian Portuguese, Russian, Japanese, Chinese (Traditional and Simplified) and Korean too. It follows your game's language where it has a translation, and **Language**, on the menu's own front page, picks another. A translation is a file in `Data\Interface\Translations`, `ModsConfigFO4VR_<language>.txt` (`ModsConfigFO4_<language>.txt` in flat Fallout 4): [Translating the Menu](translating.md).
- **Chinese, Japanese and Korean** show in the menu and on the VR wrist, in the menu's texts and any mod's, from Windows' own fonts in the shapes of your language, loaded only when such a letter is first shown. Their text wraps between characters, and a line never starts with `。` or `」`. In flat Fallout 4 they are typed with a Windows IME (untested so far), and Ctrl+V pastes them.
- A new front page: its first line counts your mods by kind and says **All loaded** or what needs attention, beside **Menu settings**, which opens the menu's own settings. **Recent** lists the last four mods you opened, each at the page you left it on, also after a restart of the game, and **Tips** ends the page with two tips of the menu. The version is on the menu's own settings, under **Menu settings**.
- The VR keyboard's Shift, Caps, Backspace and Enter are symbols.
- A number, as a slider's value or a number row, is typed on a numeric VR keyboard: a numpad's digits, 7 8 9 on top, its point dimmed for a whole number and its minus where the value can't be negative. A key that does nothing in the field, Enter on a one-line text too, is dimmed whole. Both keyboards open higher, over the panel's bottom edge and in front of it, so one moved over the panel stays in front.
- In VR, the menu's bottom right corner resizes it: point at it, hold the trigger and move your hand. A larger menu shows more of a page, with its text the same size, its top left corner stays put, and the size is kept at once. The menu is at most 55 by 35, and the Panel page's **Width** and **Height** go that far. **Reset size and place** on the Panel page puts every slider above it back at its first value and the menu in front of you, as in flat Fallout 4.
- In VR, walking away from the menu minimizes it, where it came back in front of you before: Restore on your wrist brings it back in front of you. **Recenter distance** on the Panel page is now **Minimize distance**.
- In VR, **Pause menu entry** has a section of its own on the Panel page, under the bindings.
- **MODS CONFIG FO4** in the pause menu's Settings closes the pause menu and opens the menu in VR too. **Pause menu entry**, on the Panel page, takes it away in either game, after a restart.
- While searching, Back shows a filtered page whole, then ends the search on the same page, before it goes back a page.
- The menu's own Controls and Pointer pages are now on its Panel page: the bindings in their own section, and the pointer in a section folded at first. **Min mods to group by category** moved from the Panel page to the top of the Categories page, and the list is grouped from 15 mods, not 20.
- Fewer, fuller categories: Survival and Characters are now in Gameplay, Visuals and Audio are one category, and Performance is in Utilities. A mod you moved to one of the old five keeps that name as a category of its own.
- **Favorites** is a category of your own, first in the mod list and open when the game starts, there even while empty: pick it for a mod on the Categories page. In a list too short to be grouped, your favorites are its first mods. A mod can't put itself there: a config spec's `category` of Favorites is a warning and isn't read.
- For mod authors: a config spec's and a quick launch entry's `$` tokens are looked up in the mod's own `<modName>_<language>.txt` first, in the menu's language, also without a game plugin.
- For mod authors: native API version 3 gives the menu's language and tells its changes; a CommonFramework mod's texts follow it with no code, and the framework's texts files translate its config spec's `$` tokens and its own texts from one file per language.
- A quieter log: one line per config spec and MCM mod, with its pages and settings, and for a config spec how many errors and warnings it has. Each problem is listed at the Debug log level; the Developer section shows them either way.

- **Flat Fallout 4:** Mods Config FO4, a download of its own, is the same menu for flat Fallout 4, on 1.10.163, 1.10.984 and 1.11.240. It is a window on the screen: Home opens and closes it, and on a gamepad A with the left stick pressed in (the Panel page sets other keys, with Ctrl, Alt or Shift, and a gamepad's button or chord), the mouse selects and the wheel scrolls, Esc goes back, the keyboard types, and Ctrl+F starts a search. Shift-Home minimizes and restores it (the Panel page sets another key), and it minimizes itself while another mod's menu (as DearModdingUI's), a message box or the console is open over it. With a gamepad, the right stick moves the cursor, A or RT presses, B goes back, X clears a hotkey's key, Y starts a search, and the left stick scrolls and steps a slider. It also opens from **MODS CONFIG FO4** in the pause menu's Settings, an entry the Panel page can turn off. Drag the window to move it, its bottom corners to resize it, and the gap beside the mod list to widen the list; the Panel page has its size, its place and its text size.
- In flat Fallout 4, an MCM mod's hotkey is bound in the menu, in a loaded game: press its key, press the new key, a mouse button or a gamepad's button, and Save. The menu asks first about a key the game, another hotkey or a config spec's key binding uses.
- In flat Fallout 4, **MCM Hotkeys**, beside Mods Config FO4 in the list, has every MCM mod's hotkeys on one page, by mod, also one no page of its mod shows: bind them there as on the mod's own page, and Save.
- The menu's config file is the same in both games, each game's keys marked "VR only" or "Flat only", and its first section is `[Main]`: the update moves the open gesture, Back and Help's highlight there from `[ModsConfigFO4VR]`, with their values.
- A press on a slider's value types an exact number on the keyboard, a percentage as the slider shows it. It's kept within the slider's range and may fall between its steps; the arrows then step on to the next step. A color's channels and a binding's duration or threshold take a typed number the same way.
- A press on the selected mod in the list folds its pages away, and another brings them back, to look through the list past a mod with many pages. The mod stays shown, and its row has the unsaved-changes dot for all its pages while folded. A page with pages folds the same way.
- For mod authors: one config spec works in both games, with `myGames` the running game's `My Games` folder. In flat Fallout 4 a controller binding, a haptic and an activation sphere are shown read-only, marked "(VR only)", and a transform's editor has no Adjust in world. A new `keyBinding` setting is a key of the keyboard, a mouse button or a gamepad's button your mod reads, by its virtual-key or scan code, alone or as a text with its modifiers, `"Ctrl+Shift+121"`, or a gamepad's chord, `"274+276"`, and a row can show a second row's binding as its gamepad box (`gamepad`, naming that row): in flat Fallout 4 the player presses the new key, asked first about one the game, another mod's hotkey or another key binding uses, and VR shows it read-only. The client header finds the menu of the running game: `modsConfigDll()` and `modsConfigF4SEName()` replace its two constants, so one DLL works in both.
- For mod authors: a condition on the game, `{ "game": "vr" }` or `{ "game": "flat" }`, shows a row of one config spec in one game only, and at some of its versions with `versions` and `excludeVersions`, each matched by its start, so `"1.10"` is every 1.10 version.
- For mod authors: any text of a config spec can be a text per game, `{ "vr": "My Mod VR", "flat": "My Mod" }`, its `modName` and its files' paths too, so one config spec serves a VR and a flat build that differ in them. `ModsConfigSpecCheck.exe --game vr` or `--game flat` checks it as that game reads it.
- For mod authors: `ModsConfigSpecCheck.exe` checks a config spec with no game, as the menu reads it, against the files your mod ships, for a pre-commit hook or CI. It ships with `ModsConfigFO4_en.txt` beside it, the English its messages are written in: keep the two together ([Checking It Before a Commit](for-mod-authors/README.md#checking-it-before-a-commit)).
- An MCM mod whose DLL adds its own translations to the game, as Uneducated Shooter does, is shown in the game's language. Its texts were left as their `$` tokens before.
- An MCM setting kept in a script's property, as Sim Settlements 2's **Move In Outpost Soldiers**, stays an unsaved change after you change it: it was dropped a frame later, so Revert didn't take it back and leaving the mod didn't ask.
- A mod that adds its translations to the game's table under 8-bit keys, as Fallout 4 Cheat Menu does, is shown translated too.
- An MCM text row with its `$` token inside its tags, as Simple FOV Slider's title, is translated. It showed the token before.
- An MCM mod with nothing on its front page, as Adaptive NPC Aim, Commonwealth Ballistics and Modern Weapon Behavior, opens on its first page. It showed an empty page before.
- An MCM mod whose own controls are made in Flash, as MCM Categorizer's category editor, MCM Settings Manager and FallUI HUD's layout, or a `customClipLoader` row, shows a frame in their place that says the menu doesn't run them and to use MCM's menu. It showed a row that said only "image", or "customClipLoader", before.
- For mod authors: a config spec read again from its live copy while another config spec is shown no longer crashes the game at the next change of the shown one.

## v1.1.1

- Search finds a setting that another setting hides, as Sim Settlements 2's settings behind its "Show …" switches: the page shows it dimmed with the switch that shows it and a note, "Hidden while “Show Difficulty” is off.", and turning the switch on makes it editable. Before, its page was in the list until it was picked, then went away and showed nothing.
- A text's caret is in the menu's green, and a key of the keyboard drawn in the accent, as one held down, has its text in the menu's dark green.

## v1.1.0

- The menu has its own keyboard, in place of SteamVR's: it shows under the panel as a text or the search is edited, and both hands type on it with their rays. It works on OpenComposite too, which has no keyboard of its own. A press on its line moves the caret, and Done or Back keeps what was typed; a grip hold moves the keyboard.
- A setting another mod overrides, as ROCK sets FRIK's Pip-Boy button, has the warning mark, and the help line names the mod and the value in effect. A change of it is still saved, and applies once the override ends; it isn't previewed meanwhile.
- For mod authors: a native client tells the menu a setting's overrides with `addOverrides`, API version 2. A CommonFramework mod's config file needs no code, once the mod is built with the framework that answers them.

- For mod authors: `"omitDefault": true`, on a file, a page, a section or a setting, is for a file that keeps only the values a player changed: a missing key is its default and no warning, a Save writes a value only while it differs from its default, and Reset takes its key out, from a TOML or an INI file. A Save that leaves the file with no values deletes it.
- A Save writes a color, a transform or a binding that a mod's TOML file has as a `[section]` of its own. It failed before.
- An MCM color set with three sliders, red, green and blue from 0 to 255, as FallUI's custom color, is one color row with the color picker. A fourth slider is its alpha.
- For mod authors: a `cf.color` with `parts` is kept in sliders, one per channel, for a mod whose file keeps a value per channel: `{ "r": "glowR", "g": "glowG", "b": "glowB", "a": "glowA" }` names them by id. Their rows are hidden, the color's row edits them, and each slider's range is 0 to 255 of its channel, so a slider from 0 to 1 works too.
- An MCM mod that FallUI translates reads a language file saved as UTF-16, as some translations ship, so its pages are in the game's language. Its texts were left untranslated before.
- An MCM mod that applies its values as MCM's menu closes, as Game Configuration Menu does, applies them at Keep. Before, they applied only once this menu closed, and opening MCM first set them back.
- A Save no longer logs a warning for each F4SE plugin of the config spec that has no listener of its message.
- For mod authors: the AI agent prompt asks its open decisions as numbered questions before it writes, points to FRIK's and Immersive Flashlight VR's config specs, and has a second prompt that connects a DLL to the menu. The guide suggests a page layout, and the native API's docs walk through live preview in a mod and choosing `live` or `save`.
- For mod authors: the native API's `closeMenu` closes the menu as the player's Exit does, asking first while there are unsaved changes, or dropping them with `closeMenu(true)`. It is API version 2.
- For mod authors: a section's `maxOn` limits how many of its switchers are on, for a choice of up to a number of things; `countsAs` makes a switcher take more than one place. At the limit, the switchers that are off are disabled, with the reason.
- For mod authors: a page with `contentFromClientCallback` gets its rows from the mod's DLL as it is shown, for rows that depend on the game right now, as the items the player carries. The native client gives them with `addPageContent`, API version 2.
- For mod authors: a `string` dropdown with `allowTyped` also takes a value the player types, of the lengths its `minLength` and `maxLength` allow. Its list shows a value that is none of its options after them.
- The entry that types a name of your own, last in a dropdown's list, is now **Type your own**.
- As a search ends, the tree shows the mod or page selected while searching, with its category open. It showed the tree's top before.
- For mod authors: a setting with `"searchable": false` isn't found by search by its name, only with its section, page or mod, or by its name while its own page is shown, for rows named after what search finds already.
- While the Categories page is open, a search for a mod's name finds its row there, where its category is set.

## v1.0.1

- For mod authors: after a config spec is read again from its live copy, its mod's native client is told `PageShown` for the page still on screen, as after any other selection.
- For mod authors: a condition or an option's `sets` on a config spec's front page can name a setting on any page. It was reported as naming no setting, and left out.

## v1.0.0

The first release. From it, the config spec schema and the native API only grow: a config spec and a DLL built for 1.0 keep working on every later version.

## Development versions

### v0.14.0

- A page with unsaved changes has the pending dot in the tree, and a closed page shows the changes of its pages too.
- A config spec reads an INI value that has a comment after it, as `fTarget=8.5  # target`, and Save keeps the comment.
- An activation sphere's binding icon, the icons of the buttons that fire it, has rows under Visuals: when it shows, which bindings, its position and size, and its color.
- An activation sphere's top rows have Icons: None, Icon, Binding, or Icon and binding, which turns each on and puts the binding icon in the icon's place or beside it. Show icon is under Visuals.
- A config spec's stepper or dropdown can be a set of presets: each option sets other settings, as Quality sets Low, Medium or High on several rows, and the row shows the option whose values they have. An option's `alsoSets` are set by a pick too but don't decide the option, so a player tunes them and keeps it: an activation sphere's Icons keeps its option as the binding icon is moved or sized.
- For mod authors: a ready prompt for an AI agent that writes a mod's config spec from its files, and fixes it from the errors the menu reports.

### v0.13.0

- A list of 20 mods or more is grouped by category, from the mod's own `category` or the menu's table of known mods, with No category last. The number is on the Panel page.
- The Categories page of the menu's own settings moves a mod to another category, or a new one typed on the keyboard. Save keeps it in `Categories.toml`, and Reset gives the mod its own again.
- A config spec and an MCM config can name their mod's `category`.

### v0.12.0

- The tree's header is a search field: type a name and the tree shows the mods and pages with a setting that matches, with how many, and a page shows only its settings that match, marked `(filtered)`. Back shows the whole page, with the matches still underlined.

### v0.11.0

- The gesture that opens and closes the menu no longer leaves the game's favorites open.
- A config spec's condition and text can ask a setting of the game's INI, as the game's settings change it, with no DLL to answer it.
- A config spec keeps a color, a controller binding and a position in an INI file too, as a line a mod with no TOML reads.
- A mod's DLL is told which row you point at, and the section or activation sphere it is in, so it can show in the world what that row sets.
- An activation sphere's zone is under Position and size, which says its size is there. The drawn sphere's size has a row only where a config spec names it.

### v0.10.0

- An alpha for testing, with the Nexus page, the README, the docs and the FAQ.
- A mod's own UI hands its edits back to the menu, to Save with the rest.
- An edit a mod's UI hands back comes back to the mod marked `handedOver`, so the mod doesn't apply it twice.
- A color's editor has basic colors and the mod's presets.
- The menu works without FRIK, and without MCM.
- The help line says the help of the option you point at in an open list.
- An MCM page whose own plugins aren't loaded is greyed out with the reason, or hidden, as its config says.
- An MCM row's text and help can come from the game: a form's name or description, or a script's property.
- A config spec's setting, button and section can show a state of its mod's DLL in their text and help, as a text row can.
- The menu's own settings are polished, and its thumbstick bindings are read as the framework reads them.
- The menu's own Developer page has the VR UI dev layout, with a button that opens its file.
- A dragged `live` setting is previewed to its mod at most every 50 ms, and always the value it ends on.

### v0.9.0

- CommonFramework controls in config specs: colors with a picker, controller bindings with an editor, haptics with Play, positions and rotations with sliders or adjusted in the world from the wrist, activation spheres, and a choice of the files in a folder.
- An MCM mod has the `MCM` tag, and its changes are made as in MCM, with Keep and Revert.
- A config spec's button can stand out, be dangerous, and have an icon.
- Help stands out until it is first opened.

### v0.8.1

- The Help page tells how the menu works, with the buttons your config has.
- Restore and Exit on the wrist while the menu is minimized.
- The panel's curve is a setting.
- A loading screen and the main menu close the menu, and the panel stands down while a game menu takes the controllers.

### v0.8.0

- Live preview: a CommonFramework mod with a config spec shows a change as it is made, with no code of its own.

### v0.7.0

- Buttons run a mod's own functions, and a mod adds quick launch entries for its own UIs.
- FRIK's config opens from the menu's front page, and the menu comes back when it closes.

### v0.6.0

- Config specs edit FRIK's TOML, INI files and a script mod's globals, and a Save that fails changes no file.
- Developer tools: each config spec's problems on the front page, and a live copy of a `spec.json` that reloads as it is saved.

### v0.5.0

- Text typed on SteamVR's keyboard.
- Config specs: the menu's own TOML is edited from its config spec and saved, and the mod reloads its file.

### v0.4.0

- Every MCM feature is supported, shown read-only, or shown as unsupported with the reason.

### v0.3.0

- MCM values are edited: globals, ModSettings and script properties, and the mod reacts as it does to MCM.

### v0.2.0

- Every MCM mod is browsed in the panel: its pages, rows and images, with translated names.

### v0.1.0

- The project, from the F4VR Common Framework template.
