# MCM Compatibility

What your MCM menu gets in Mods Config FO4 VR as it is, and shipping a config spec beside it.

Where to start: [For Mod Authors](README.md). What a config spec has beyond MCM, and moving to one: [Config spec vs MCM](config-spec-vs-mcm.md). How the menu handles each MCM feature, in full: [MCM support](../design/mcm.md).

## Contents

- [Your MCM Menu, as It Is](#your-mcm-menu-as-it-is)
- [Keeping Both](#keeping-both)

## Your MCM Menu, as It Is

You don't have to do anything. While MCM is installed, MCM VR in Fallout 4 VR, the menu reads your `Data\MCM\Config\<mod>\config.json` as MCM's menu reads it, and shows it, with the `MCM` tag on your mod's row.

![An MCM mod in the menu](../assets/mcm-fallui-inventory-image.jpg)

**What works as in MCM's menu:** your pages, every row MCM's menu draws, `help` in the help line, `html` text, `groupControl` and `groupCondition`, `sharedLists`, `listFromForm` and `listFromProperty`, the `$` tokens of your translation files, FallUI's language files, and your images, read from your `lib.swf`. A value is written as MCM writes it: a global and a property into the game, and a ModSetting through `MCM.SetModSetting*`. A row's `CallFunction` and `CallGlobalFunction` run, and `OnMCMSettingChange` is sent, as each change is made.

**What the player sees differently:**

- **Keep and Revert.** A change is made in the game as the player makes it, as in MCM's menu, and stays a change of the session until **Keep** accepts it. **Revert** sets the changes back, each as a change is made: its value is written, its action runs again and its event is sent, so a preset that is set back sets its rows back.
- **Text inputs are typed in the headset,** on the menu's own keyboard, or a real one. MCM's menu in VR has no keyboard for them. In flat Fallout 4 they are typed on the keyboard.
- **A color's sliders are one color picker.** Three sliders in a row, each from 0 to 255, whose ids are the same but for `R`, `G` and `B` (`iColorR:Main`, `iColorG:Main`, `iColorB:Main`), are one color row, named by their section. A fourth slider with `A` is its alpha. Each slider is still set as it changes, with its action and its event.
- **Reset** sets a ModSetting to its default from your `settings.ini`, which MCM's menu can't do.
- **The game keeps running** while the menu is open, so your script acts on a change while the player looks.
- **Hotkeys are bound on flat, shown in VR.** In flat Fallout 4 the player picks a hotkey's key in the menu, in a loaded game, and Save binds it with MCM's own calls, as MCM's menu does: your `keybinds.json` and `allowModifierKeys` work as they do there. The menu's **MCM Hotkeys** entry lists every mod's hotkeys from their `keybinds.json`, each named by its row on your pages, else by its `desc`, so a hotkey no page shows is bound there too. In VR they're shown, and the player changes them in MCM's own menu. MCM runs them either way.
- **Your page is in the game's language,** as in MCM's menu: F4SE loads your translation files in it, so the language a player picks for the menu itself, on its front page, leaves your page as it is. A config spec beside your MCM config follows the menu's language from its own `<modName>_<language>.txt` files ([Your Players' Language](README.md#your-players-language)).
- **The list is by name.** Mods are in the order of their display names, not of MCM's `sOrder`, and MCM's own `Hotkey manager` and `MCM Settings` aren't listed.
- **A mod that can't be shown** is greyed out with the reason, as one whose plugin isn't loaded, where MCM's menu shows a page that says why. So is a page whose own `pluginRequirements` aren't loaded, with its `messageIfMissingReqs` after the reason. `hideIfMissingReqs` leaves it out, as in MCM.
- **The menu's events:** `OnMCMMenuOpen|<mod>` and `OnMCMMenuClose|<mod>` are sent as your mod is picked and left, where MCM's menu sends none. Keep sends `OnMCMClose` and then `OnMCMOpen`, as if the player left MCM's menu and came back, so a script that applies its values in `OnMCMClose` applies them at Keep. Minimizing the menu sends `OnMCMClose` and restoring it `OnMCMOpen`, so the player sees their changes in the game before Keep, and a Revert after that sends both again, so your script applies the values put back.
- **A DLL that reads MCM's settings file as the pause menu closes** gets the changes when the player presses Keep: the menu then tells the game the pause menu opened and closed.

**What isn't run:** a `positioner` and a `keyinput` are disabled rows that say the menu has no such control. `CallExternalFunction` calls Flash, which the menu has none of, and `RunConsoleCommand` and `SendEvent` are hotkey actions, which MCM's menu doesn't run in a row either. The code in your `lib.swf` isn't run. An image drawn as vectors is drawn from its shapes filled with colors, without its text; a JPEG, an animated image, and a drawing with a gradient, lines or a mask are a row that says an image is there. A `customClipLoader`, an M8r intro whose `m8rIntro` has `mouseEnabled` on, and an image whose class is your `lib.swf`'s own class with no bitmap member, are taken as your own controls in Flash: a frame in their place says the menu doesn't run them and sends the player to MCM's menu.

**What isn't supported:** `ownerModName`. Your config is a mod of its own in the list, and its pages aren't put under another mod.

The **MCM Showcase**, in the Showcase download, is an MCM menu with every kind of row in every look: install it to see how yours will look.

## Keeping Both

Ship your MCM config and a config spec with the same `modName`: this menu shows the config spec, and MCM's own menu the MCM config. A global or a property is the same value in both menus. A ModSetting and a key of your own file are two values, which your mod has to reconcile.
