# AC on the Mac: interface design

Design for a Mac interface for AC:Unreal: the iPhone UI kit's pages, rebuilt around a keyboard, a mouse and windows. The goal: play the same character on the Mac as on the iPhone (characters live on the ACE server), in a client that feels like a Mac app, adapted to a game from 1999.

Status: first implementation (branch `mac-ui`), checked in a Linux build; not yet built or played on a Mac. Review: `Unreal/Docs/MAC_UI_REVIEW.md`. Read with `Docs/iOS/DESIGN.md` and `Unreal/Docs/IOS_PORT_REVIEW.md`.

## Sources

Apple Human Interface Guidelines (checked 2026-12-01): Designing for games, Game controls, Materials (Liquid Glass), Typography, Windows, Panels, Sidebars, Toolbars, Context menus, Keyboards, Offering help. WWDC24 "Design advanced games for Apple platforms", WWDC25 "Get to know the new design system" and "Elevate the design of your iPad/Mac app", WWDC26 "Bring your game to Mac". macOS 27 details come from press reports only.

Rules taken from them:

- **Games:** anchor HUD groups to the screen edges at a constant size, and keep the centre clear. Hide controls that don't apply. Support 16:10 and 4:3. Text is 13 pt by default and never under 10 pt; click targets are 28 pt by default and never under 20 pt. Let players change text size and every binding.
- **Keys:** single keys for frequent actions (I inventory, M spells), and related actions near WASD. ⌘ replaces Ctrl. Standard shortcuts keep their meaning: ⌘W, ⌘, , ⌘Q, ⌘H, ⌃⌘F, Esc.
- **Liquid Glass:** glass is a layer for navigation and controls that floats over the content, never part of the content. Regular glass goes behind text-heavy pieces (sidebars, popovers, alerts). Modal tasks get glass plus a dimming layer. Toolbar items have no bezel and share glass, in three groups at most.
- **Shapes:** capsules for large controls. Nested corners are concentric: inner radius = outer radius − padding.
- **Context menus:** right-click or Control-click. Short, about three groups, no shortcuts in them, and unavailable items hidden rather than dimmed.
- **Tooltips:** under 75 characters, starting with a verb, and not repeating the control's name.

## Adapting a 1999 game

AC was a PC game with a mouse-driven retail interface. The Mac version keeps what players expect from it, and drops the parts that came from 800x600 screens:

- **Kept:** the retail keymap (W/S/A/D/Q/E, R use, F pick up, number row for shortcuts and spells, \` war/peace, the F-keys for panels), retail cursors, radar colours, DAT item and spell art, and the gold of the retail interface (AC gold as the accent).
- **Dropped:** fixed 800x600 windows, bevelled frames, and panels scattered over the world.

## Sizing

- The UI is measured in points, not as a fraction of the window. One kit unit is 1/1.6 pt at the Medium interface size. The iPhone kit's 44-unit targets come out at 27.5 pt, about Apple's 28 pt default click target. Body text (Slate 17) comes out at about 14 pt; footnotes at 10.8 pt.
- Interface size: Small 0.85, Medium 1.0, Large 1.2, Extra large 1.4, in the Interface window (sidebar → Settings). It applies at once.
- A 1440x900 pt window is 2304x1440 units. A 1280x720 pt window, Apple's suggested starting size, is 2048x1152.

## Colour and type

- **Glass for chrome:** dark translucent fill `#1E1E1E` at 88% opacity with a 0.75-unit white hairline at 10%. On the iPhone the opaque fill was `#1C1C1E`.
- **Content wells:** sheet cards are `#2A2A2C`, and separators are white at 10%.
- **Labels:** white 95%. Secondary labels are white 72% (about 8.9:1 on `#1E1E1E`; Apple's 55% is too dim over a game world). The iPhone rounds showed that grey-on-grey text is not readable in this game.
- **Accent:** AC gold `#E8B93C`, used only on the primary action and on the selection. Switches turn gold when on, not iOS green.
- **Font:** Roboto, which ships with the engine; SF Pro cannot be bundled. Section headers are sentence case and semibold, as on macOS, not the iOS uppercase footnote style.

## Pointer

- **Hover:** every control brightens on hover (white 7%), and pressed controls darken. Nothing "dips" as on iOS.
- **Right-click** runs what a long press does on the iPhone: appraise, assign a hotkey, or show every action. Click-and-hold does nothing.
- **World:**
  - Click selects, and double-click uses.
  - Holding the right button turns the camera (retail mouse look), and the wheel zooms.
  - Hovering an object shows its name.
- **Help tags:** HUD elements show a help tag after 0.6 s with the shortcut, for example "Shows your pack and equipment  F12  Cmd-1".

## HUD (in the world)

```
+--------------------------------------------------------------------------+
| [Vitals: HP/ST/MA bars, numbers]   [‹ Target name ===== ›]   ( radar )   |
| [buff icons with time]                                       [toolbar]   |
|                                                                          |
|                                3D world                                  |
|                         (centre kept clear)                              |
|                                                                          |
| +-chat (docked)-------+                                                  |
| | All Combat Chat ... |      [War] [1][2][3][4][5][6][7][8][9][0]        |
| | lines               |            magic: spell tab and slots            |
| | [Say, /tell ...   ] |                                                  |
| +---------------------+                                                  |
+--------------------------------------------------------------------------+
```

- **Vitals (top left):** health, stamina and mana bars with numbers, plus the level line in gold. Hover shows exact values.
- **Buffs:** up to twelve icons under the vitals, the soonest to expire first, each with the time left under it. Under a minute they pulse. Click opens Buffs.
- **Target (top centre):**
  - Name, health and ‹ › to cycle targets.
  - Click the name to inspect; right-click for actions (Use or Talk, Pick up, Appraise, Ready for combat, Give an item, Deselect).
- **Radar (top right):** 75 units outdoors and 25 indoors, retail colours. Click a dot to select it.
- **Toolbar** under the radar: one glass capsule of borderless icon buttons (Inventory, Character, Spellbook, Buffs, Fellowship, Plugins when installed, Settings), each with a help tag.
- **Action bar (bottom centre):** ten slots with key caps.
  - Peace and melee/missile: the retail shortcut bar (inventory shortcuts 1–9). The retail 0 key puts the selected item on the first free slot; right-click a slot to use, appraise or remove it.
  - Magic: the active spell tab, twelve slots (1–9, 0, -, =), with the tab number; Insert and PageUp change tab.
  - A stance button on the left (War/Peace, \`), and the attack height and power in combat.
  - Jump charge shows as a gold line above the bar.
- **Chat (bottom left):** docked, translucent, with tabs. Return or / starts typing, Esc leaves the field. Speech and tells from others stay in the log; there are no cards over the world. In short or narrow windows it moves up beside the action bar.
- **Low health:** the screen edge pulses red, and a Heal button appears next to the vitals.

## Windows

- **Game window:** the pages open in one floating window, anchored on the right and inset from the edges, with:
  - **Sidebar** (regular glass): You (Inventory, Character, Spellbook, Buffs, Hotbars), World (Loot, Vendor, Trade, Salvage), People (Fellowship, Allegiance), Tools (Travel and emotes, Search, Cheats), Settings (Options, Interface, Video, Combat). Two levels at most. ⌃⌘S shows or hides it.
  - **Title bar:** a red close button (traffic-light style), then ‹ back when a page is pushed, the page title (semibold, left-aligned) and subtitle, with the page's accessory at the trailing edge.
  - **Content:** the iPhone page itself.
  - **Keys:** ⌘W or Esc closes; ⌘[ goes back.
- The window doesn't block movement: you can walk with Inventory open. Only typing in a text field stops the movement keys.
- **Game menu (Esc with nothing open):** a centred dialog with Resume, Inventory and character, Settings… (⌘,), Keyboard shortcuts, Log out, and Quit AC (⌘Q).
- **Modal:** Characters, Create character, confirmations and Log out use a centred dialog over a 35% dim. Esc cancels.
- **Keyboard shortcuts:** a reference page in the game window.

## Keys

Retail AC's keymap stays in charge and stays remappable (Options → Keyboard): it uses F12 for the inventory and I for an emote, and players expect that. The Mac adds ⌘ shortcuts on top, because F-keys need fn on most Mac keyboards, and Apple says to move Ctrl shortcuts to ⌘.

| Keys (retail default · Mac) | Action |
|---|---|
| F12 · ⌘1 | Inventory |
| F8, F9 · ⌘2 | Character (attributes, skills) |
| F5 · ⌘3 | Spellbook |
| ⌘4 | Buffs |
| F4 · ⌘5 / F3 | Fellowship / Allegiance |
| F11 · ⌘, | Settings |
| ⌘F | Search |
| Return, / · Tab | Chat |
| Esc | Leave the text field, close the menu or window, or open the game menu |
| ⌘W | Close the window |
| ⌘[ | Back |
| ⌃⌘S | Show or hide the sidebar |
| ⌃⌘F | Full screen (system) |

The bundled fonts have no ⌘ ⌥ ⌃ glyphs, so labels spell them out: Cmd-W, Ctrl-Cmd-S, Option-1.

## Not in this round

- A native menu bar (View → Enter Full Screen, Window, Help) needs Mac-only AppKit code. UE provides the app menu (Hide, Quit).
- Detachable windows, more than one open window, and a full-screen map.
- Drag and drop from inventory to the action bar. The retail 0 key and the Hotbars page cover it.
- Gamepad layouts for the Mac.
