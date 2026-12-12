# Mods Config FO4 VR documentation

A VR-first settings menu for Fallout 4 VR mods: every mod's settings in one place, changed in the headset. It shows the MCM menus you already have, and edits the config files of mods that ship a config spec for it.

Flat Fallout 4 has the same menu, **Mods Config FO4**, a [download of its own](https://www.nexusmods.com/fallout4/mods/110946), as a window on the screen. Everything here is the same in it, but for how you work it: [Flat Fallout 4](#flat-fallout-4).

### [Install](../README.md) · [FAQ](faq.md) · [Changelog](changelog.md) · [For Mod Authors](for-mod-authors/README.md) · [Showcase Video](https://youtu.be/pi8yKMwHIiI)

### Contents

- [Quick Start](#quick-start)
- [Editing a Mod's Settings](#editing-a-mods-settings)
- [Search](#search)
- [Mod Categories](#mod-categories)
- [The Menu's Own Settings](#the-menus-own-settings)
- [Language](#language)
- [Flat Fallout 4](#flat-fallout-4)



## Quick Start

- **Open / Close:** Hold both thumbsticks down. It also restores a minimized menu.
- **From the pause menu:** **Settings**, then **MODS CONFIG FO4**, last in the list, closes the pause menu and opens the menu. **Pause menu entry**, in the **Panel** page's **Pause menu** section, takes the entry away, after a restart of the game.
- **Point and select:** One hand controls the menu at a time, the one with the mark at the end of its ray. Its trigger selects and its thumbstick scrolls, and neither reaches the game while you point at the menu. [Switching hands](faq.md#the-menu-itself).
- **Back:** Tap the pointing hand's grip to close a popup, cancel an edit, or go back a page. From Help it returns to your page; from the front page it closes the menu.
- **Move:** Point at the menu, hold the grip, move your hand, and release.
- **Resize:** Point at the menu's bottom right corner, hold the trigger, move your hand, and release. A larger menu shows more of a page, with its text the same size.
- **Recenter:** Hold the offhand thumbstick down to bring the menu in front of you. Walk too far away and it minimizes by itself.
- **Navigate:** Select a page in the title bar's breadcrumbs to jump back, or **MODS CONFIG FO4** for the front page.
- **Front page:** the menu opens on it. Its first line counts your mods and says what needs attention, beside **Menu settings**, the menu's own settings. **Recent** has the last four mods you opened, each at the page you left it on, and **Tips** ends the page with two tips.
- **Minimize:** **–** in the title bar hides the menu and keeps your page and edits. **Restore** on your offhand wrist brings it back with fresh values; **Exit** closes it, asking first if you have unsaved changes.
- **Help:** **?** in the title bar opens the Help page, with your controls. The line at the bottom explains what you point at.

![The Help page](assets/help-page.jpg)

## Editing a Mod's Settings

Pick a mod in the list on the left. Its front page opens, and its pages are under it in the list. Press the mod again to fold its pages away while you look through the list, and again to bring them back.

- **Save and Discard:** a change of a mod with a config spec waits for **Save**, which writes it to the mod's file. **Discard** drops your changes. Leaving a mod or closing the menu with changes asks first.
- **Undo one change:** a changed value is amber, and the arrow after it takes back that change alone.
- **Reset:** sets the mod's default. The help line names it.
- **An exact number:** press a slider's value, at its right, and type the number on the keyboard, a numeric one in VR. It's kept within the slider's range, and may fall between its steps.
- **A value that isn't valid** is red, with the reason in the help line. Save waits until it's fixed.
- **When a change takes effect:** each setting says it. A live one shows in the game as you change it, before you Save, and Discard puts the old value back in the game too. Others take effect on Save, or after a restart, which the front page then reminds you of.
- **MCM mods** have the `MCM` tag in the list. As in MCM's own menu, a change is made in the game as you make it: **Keep** accepts it and **Revert** sets it back.

The menu doesn't pause the game, so a live change shows in the world while the menu stays open.

## Search

The list's header is a search field: type a name and the list shows the mods and pages with a setting that matches, with how many. A page shows only its settings that match, marked `(filtered)`, and **Back** shows the whole page; the next **Back** ends the search and shows the whole list again. A setting that another setting hides, as a "Show advanced" switch does, is shown dimmed with that switch and a note: turn the switch on to change it.

![Searching for "color"](assets/search.jpg)

## Mod Categories

With 15 mods or more, the list is grouped by category: Gameplay, Interface, Settlements and so on, with **No category** last. A press on a category opens or closes it. A mod is in the category its author gave it, or the one the menu knows for it.

**Favorites** is first, and open when the game starts: put the mods you use most there. Only you put a mod in it, and it's there even while empty. In a list too short to be grouped, your favorites are its first mods.

To move a mod, pick **Mods Config FO4 VR**, then the **Categories** page: each mod has a dropdown of the categories. On that page, a search for a mod's name shows its row. **Favorites**, first in the list, puts the mod at the top. **Type your own**, last in the list, makes a category of your own. Save keeps your choices, and **Reset** puts a mod back in its own category. Change from how many mods the list is grouped with **Min mods to group by category**, at the top of the **Categories** page: 0 always groups it.

![The Categories page](assets/categories-page.jpg)

## The Menu's Own Settings

The menu is in its own list: pick **Mods Config FO4 VR**. Its changes apply as you make them, and Save keeps them.

| Page | What's there |
| --- | --- |
| Front page | **Language**. See [Language](#language). |
| **Panel** | How big the menu is and where it stands: its scale, its distance and how high it is, the background's opacity, its width and height, the mod list's width, the scroll speed, its tilt and curve, how far you walk before it minimizes, and how smoothly it follows your hand as you move it. Its **Bindings** open the menu, go back, move it and bring it in front of you, each changed with its editor. Its **Pointer** section, folded at first, has the haptic a press gives, the ray's color, width, length and fade, the mark where it meets the menu, and where the ray starts on your hand. |
| **Categories** | From how many mods the list is grouped by category, and the category of each mod, with a dropdown per mod. See [Mod Categories](#mod-categories). |
| **Developer** | For a config spec's author: **Developer tools**, which lists each config spec's problems on the menu's front page, and the log's level. |

![The bindings on the Panel page](assets/mods-config-controls-bindings.jpg)

They are kept in a file the running game reloads as you save it, so you can edit it on the desktop too:

- Config: `%USERPROFILE%\Documents\My Games\Fallout4VR\Mods_Config\ModsConfigFO4VR\ModsConfigFO4VR.toml`
- Your categories: `Categories.toml` beside it, one line per mod you moved.
- Log: `%USERPROFILE%\Documents\My Games\Fallout4VR\F4SE\ModsConfigFO4VR.log`

## Language

The menu comes in English, German, French, Spanish, Italian, Polish, Brazilian Portuguese, Russian, Japanese, Chinese (Traditional and Simplified) and Korean. It follows your game's language where it has a translation, and is English otherwise. **Language**, on the front page of **Mods Config FO4 VR**, picks another, applied on Save. A mod with a config spec shows its page in that language too, where it ships a translation for it, and a mod built on FO4 Common Framework its own texts as well, as Immersive Flashlight VR does. MCM menus stay in the game's language. Chinese, Japanese and Korean letters come from Windows' own fonts, in any mod's texts too; Arabic, Hebrew and Thai letters don't show yet. A translation is a file in `Data\Interface\Translations`, `ModsConfigFO4VR_<language>.txt`; to make one: [Translating the Menu](translating.md).

## Flat Fallout 4

Mods Config FO4 runs in Fallout 4 1.10.163, 1.10.984 and 1.11.240. The menu is a window on the screen, and the game keeps running behind it. [Watch its showcase video on YouTube](https://youtu.be/HxpURFYxVQ0).

- **Open / Close:** press **Home**, or on a gamepad press **A** while the left stick is pressed in. It also restores a minimized menu. The **Panel** page sets other keys, with Ctrl, Alt or Shift, and another gamepad button or chord, as **LB** + **RB** + **Back**.
- **From the pause menu:** **Settings**, then **MODS CONFIG FO4**, last in the list. The pause menu stays open behind the menu, and closing the menu returns to it. **Pause menu entry**, on the **Panel** page, takes the entry away, after a restart of the game.
- **Select and scroll:** the mouse selects and the wheel scrolls. While the menu is open, the game gets neither the mouse buttons nor the keys.
- **Back:** **Esc** closes a popup, cancels an edit, or goes back a page. From the front page it closes the menu.
- **Gamepad:** the right stick moves the cursor, **A** or **RT** presses, **B** goes back, **X** clears the key of a hotkey or key binding, **Y** starts a search, and the left stick scrolls, and steps a slider or a choice pushed to a side. The pause menu's **MODS CONFIG FO4** opens the menu.
- **Type:** select a text field and type. **Ctrl** + **F** starts a search of the mods, as a click on the search field does.
- **Move and resize:** drag the window by its empty space to move it, and by its bottom corners to resize it. Drag the gap beside the mod list to widen the list.
- **Minimize:** **–** in the title bar hides the menu and keeps your page and edits. **Shift** + **Home** does it too. A small badge at the top right says it is there, and the open key or **Shift** + **Home** brings it back. The **Panel** page sets another minimize key. Another mod's menu, a message box or the console opened over the menu minimizes it, and it comes back as that one closes.
- **MCM hotkeys:** in a loaded game, press a hotkey's key in its row, then press the new key, and Save. MCM binds it, as its own menu does. **MCM Hotkeys** in the list has every MCM mod's hotkeys on one page, by mod.

The menu's own settings are under **Mods Config FO4**. Its **Panel** page has the text size, the background's opacity, the keys that open the menu, the window's size and place, with **Reset size and place**, and how fast the gamepad's sticks move the cursor and scroll. There are no controller bindings, pointer or wrist buttons. A mod's settings that only work in VR, its controller bindings, haptics and activation spheres, are shown but not changed, marked "(VR only)", and a transform has no **Adjust in world**.

- Config: `%USERPROFILE%\Documents\My Games\Fallout4\Mods_Config\ModsConfigFO4\ModsConfigFO4.toml`, with `Categories.toml` beside it
- Log: `%USERPROFILE%\Documents\My Games\Fallout4\F4SE\ModsConfigFO4.log`
