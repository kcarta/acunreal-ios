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

The interface follows the "codex" concept (2026-12): it breaks with the iOS-kit look. One system serves the Mac and the iPhone; the kit (`Private/Mobile/ACEMobileKit.cpp`) draws it, so every page picks it up.

- **Ground:** ink `#07090F`. No rounded cards or grouped lists: hairlines, diamonds, chamfered primary buttons and square slots.
- **Text:** opaque parchment tiers, all high contrast on ink. Label `#F6EFDE` (about 15:1), Secondary `#EAE1CB` (13:1), Tertiary `#DCD1B8` (11:1), Disabled `#A09886` (6:1, controls you can't use only). Hierarchy comes from size, weight, italics and small capitals, never from fading text out: dim grey text is unreadable on an iPhone, as the user pointed out.
- **Gold `#C9A24A`:** ornament only: hairline rules, diamonds, the chapter rail, slot frames.
- **Violet:** `#B4A8FF` for everything you can press or drag (about 9:1 on ink); `#6F5BEA` fills the primary button.
- **Amber `#F2B35A`** for warnings and over budget; **red `#E0605A`** for hostile and health.
- **Type:** Cormorant Garamond (bundled, OFL; rebuilt with lining figures as `CormorantGaramondLF-*.otf`, because its default old-style digits made "100" read as "ıoo") for names, titles and numbers. Roboto bold small capitals, tracked about 0.2 em, for labels. Plain Roboto for running text.
- **Colour roles, enforced:** violet for everything you can press, drag or navigate to (links, tabs, the chapter rail, sidebar pages, sliders, action diamonds, Secondary buttons); parchment for content and for the current item; gold only for ornament (rules, the radar ring, slot frames, chapter eyebrows), never for a control or a selection.
- **Selection:** a violet underline (tabs, words) or a violet diamond (lists, the rail, the sidebar), never a filled pill.
- **Budget, not disabled:** a choice blocked by points or credits stays in Tertiary with its cost in amber; Disabled grey is only for things that can never be chosen.
- **Touch targets:** 44 pt everywhere: 48 units on the Mac, 60 on the iPhone (about 0.73 pt per unit). Small marks keep a full-size hit area.
- **iPhone type:** the kit sizes text one step up on the iPhone (x1.2, small capitals x1.34), so labels are at least 11 pt and running text about 13–15 pt. Labels never shrink to fit: long ones get a short form ("Prev").
- **No text floats on the world.** Every HUD string over the 3D world sits on a tight ink plate (about 78% ink, 4 pt either side, 1 pt above and below), because the world can be any colour behind it. Text inside a control (a slot, a diamond, a window) needs none. Chat sits on a 75% ink wash; its retail channel colours are eased 30% toward parchment.
- **Small text is allowed** below Apple's sizes only when it is high contrast against its background (including the world, hence the plates) and smaller type is what keeps it from overlapping or crowding its bounds.
- **Scroll edges fade** into ink where there is more to scroll (`ACEMobileKit::FadeScrollStyle`); list rows wrap long names instead of cutting them with "…".
- **Entering Dereth:** while connecting, the launcher shows its own page (status, the connection and update meters, Cancel) over the retail connect screen, which keeps running underneath and supplies the progress. Failures return to Play with the reason.
- **World hover name (Mac):** drawn by the HUD on a plate beside the pointer and kept clear of the vitals, target and radar; the retail tooltip is not used in this interface.
- **Placeholders** are our own Tertiary italics, smaller than typed text, over a violet underline (the engine's hint text is about 2.8:1).
- **Hairlines:** at least one point (1.6 units on the Mac, 1.3 on the iPhone), so they survive scaling.

## Pointer

- **Hover:** every control brightens on hover (white 7%), and pressed controls darken. Nothing "dips" as on iOS.
- **Right-click** runs what a long press does on the iPhone: appraise, assign a hotkey, or show every action. Click-and-hold does nothing.
- **World:**
  - Click selects, and double-click uses.
  - Holding the right button turns the camera (retail mouse look), and the wheel zooms.
  - Hovering an object shows its name.
- **Help tags:** HUD elements show a help tag after 0.6 s with the shortcut, for example "Shows your pack and equipment  F12  Cmd-1".

## HUD (in the world)

The HUD floats over the world with text shadows and no panels (`DesktopPaint` in `ACEMobileDesktop.cpp`).

```
+--------------------------------------------------------------------------+
| Name (serif)                 [ Target name ]                  ( radar )  |
| LEVEL 12                        FRIENDLY                       42.1N 33E |
| ====== 124/150                 ----------                                |
| [buffs, time]                                                            |
|                                3D world                                  |
| ALL COMBAT CHAT ...                                                      |
| chat lines with shadows        R  Talk to Society Greeter    INVENTORY F12|
| ___________________                                           CHARACTER F8|
|     <> PEACE  [1][2][3][4][5][6][7][8][9]                     SETTINGS Cmd-,|
|=================== experience hairline ==================================|
+--------------------------------------------------------------------------+
```

- **You (top left):** serif name, small-capital level, three 4 pt bars (health, stamina, mana) with serif numbers. Hover shows exact values; click opens Character.
- **Buffs:** square icons with gold hairline frames under the vitals, soonest to expire first, time left under each; amber and pulsing under a minute. Click opens Buffs.
- **Target (top centre):** `[ Name ]` in serif, what it is (Friendly, Hostile in red, Player) and a thin health line. Click the name to inspect, right-click for actions; the `[` and `]` cycle targets.
- **Radar (top right):** ink disc in a gold ring, retail colours and ranges (75 units outdoors, 25 indoors), the retail coordinates under it outdoors. Click a dot to select it.
- **Context prompt:** at peace with something selected, the Use key and what it does ("R  Talk to Society Greeter", "R  Open Door"). Click it to use.
- **Action bar (bottom centre):** square slots with gold hairlines and key numbers; the retail shortcut bar at peace and in melee, the active spell tab (twelve slots) in magic. Right-click a slot for its actions.
- **Stance:** a diamond left of the bar, gold at peace and red at war, with its key. In melee and missile an Attack diamond sits on the right (hold to build power), and High · Mid · Low words sit above the bar over the amber power line.
- **Key hints (bottom right):** Inventory F12, Character F8, Spellbook F5, Buffs, Social, Plugins, Settings; each opens its window. Hidden while a window is open.
- **Experience:** a gold hairline along the bottom edge, with "Level 13 in 412,050 xp · 63%" above its right end.
- **Chat (bottom left):** tabs as small capitals, lines with shadows over a faint ink wash, the entry as an underline that turns violet while typing. Return or / starts typing, Esc leaves the field. In narrow windows it sits above the bar.
- **Low health:** the screen edge pulses red and a Heal box appears next to the vitals.
- **iPhone** (`Paint` in `ACEMobilePresentation.cpp`) uses the same language on the touch layout: no capsules, serif vitals numbers, diamond action buttons (Use violet, Attack red, War/Peace gold or red), square hotkeys with gold hairlines, a hairline joystick with a parchment knob, the gold-ringed radar.

## Windows

- **Game window:** the pages open in one floating window, anchored on the right and inset from the edges, with:
  - **Tabs** across the top: Inventory · Character · Spellbook · Buffs · Social · Settings as small capitals, the open one underlined in violet.
  - **Sidebar:** gold small-capital groups — You (Inventory, Character, Spellbook, Buffs, Hotbars), World (Loot, Vendor, Trade, Salvage), People (Fellowship, Allegiance), Tools (Travel and emotes, Search, Cheats), Settings (Options, Interface, Video, Combat) — with serif page names and a gold diamond on the open one. ⌃⌘S shows or hides it.
  - **Size:** 860 units of content plus a 270-unit sidebar, anchored right (about half a 16:10 screen), so the middle of the world stays in view, as retail's side panels left it. While a window is open, the target bar and the "R  Talk to …" prompt move into the visible world to its left, so you can see who "Give to …" gives to.
  - **Title bar:** a back link naming where it goes ("‹ Options") above the title when a page is pushed, then the page title in serif and an italic subtitle, the page's accessory, and a drawn × close button in the window's top-right corner (help tag "Close  Esc"), over a gold hairline. Navigation never sits among a page's actions: the item card's "‹ Worn items" is a back link at its top, not a button under Drop.
  - **Sidebar toggle:** on the sidebar, at its top; with the sidebar hidden it sits at the left of the tab row, where the sidebar was.
  - **Content:** the iPhone page itself.
  - **Keys:** ⌘W or Esc closes; ⌘[ goes back.
- **Map:** see `Docs/MAPS.md`. Lines on the map are drawing; every label on it sits on an ink plate. Gold = towns, violet = portals and you, amber = your pins, destination and unexplored exits.
- **Inventory packs:** every pack is shown as its own icon (the main pack as retail's backpack), never as a numbered tab, because which pack it is matters. Each has a fill meter and "count/capacity" under it (amber when full); the open pack has the violet ring, and its name and "N of M slots" head the grid. Cells are 50 units on the Mac and 58 on iPhone, wrapping to a second row if needed.
  - **Foci** take a side slot but hold nothing (no `ItemsCapacity`, `RequiresPackSlot` set): they show "Focus" instead of a meter and count, choosing one shows its card rather than opening it, and the subtitle counts them apart ("2 packs · 5 foci").
  - The card's Give button names the target ("Give to Society Greeter"), disabled with "Give: select someone first" when nothing is selected; it updates when the selection changes.
  - Choosing an item swaps only the card on the left; the ring follows the selection without a rebuild. The window is rebuilt only when packs, items, what is worn or burden change (`InventoryLayoutKey`), not for appraisals.
- **Steady layout:** a page rebuilds only when what it shows changes, and a rebuild must not move anything.
  - Slate lays out a new `SWrapBox` at 100 px, and a new wrapped `STextBlock` as one long line, until it has been drawn once. Every rebuilt page used to jump for a frame because of this. Use `ACEMobileKit::WrapBox(Id)` and `ACEMobileKit::WrapText` (or `Text(…, bWrap=true)`) instead: they start at the width they last had.
  - Refresh keys hash what the page shows: Character (attributes, vitals, skills, XP, credits), Loot (the container's items), Inspect (the object; health is bound live), Vendor/Trade/Salvage (your items as shown). They don't use the inventory revision, which moves on every owned item's mana tick.
  - The chat log appends new lines and trims from the top. It redraws only when you change tabs or reopen it.
- **World resolution:** Video → World resolution (Full, 75%, 50%; `WorldResolution` → `r.ScreenPercentage`, spatial upscale, temporal upsampling stays off). Only the 3D world draws at fewer pixels; text and windows stay at native Retina resolution. 50% matches what the game drew before Retina was turned on. The Drawing line on the Video page states the world's size when it is below full.
- **Frame rate counter:** Video → Frame rate counter, or `/fps`. "60 fps · 16.7 ms" at the top right, above the radar, on an ink plate (counted over half-second windows from engine frames).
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

## Launcher and character creation

Both are shared by the iPhone and the Mac interface (kit pages over the retail launcher art); the old screens were the retail-styled desktop lobby and a stopgap button list.

- **Launcher** (`Private/Mobile/ACEMobileLauncher.cpp`):
  - Layout: the retail launcher painting (tinted per world) and crest on the left, with one card on the right.
  - Play page: the Account list (check on the current one; long-press or right-click edits), the World row, a gold Play button (Return on the Mac), the lobby's status line, then Game files, Updates, Plugins and Quit (Updates, Plugins and Quit on desktop only).
  - Pushed pages, with ‹ back: Account (username, password, alias; Keychain note), Worlds (saved worlds), World (name, address, port, ACE or GDLE, links), Public worlds (the community directory, searchable), Game files (DAT status; folder on desktop, install instructions on iPhone), Updates.
  - Character select uses the same screen.
  - It drives `UACELoginWidget` (now a friend) rather than replacing it. Keychain storage, server validation, the public directory, DAT checks, the updater and the retail connect screen work as before; the old lobby stays underneath, unseen.
- **Character creation** (`Private/Mobile/ACEMobileCreator.cpp`): on the Mac a chapter rail (I–VI along a gold hairline), the character on a stage, and the chapter (gold "Chapter III" eyebrow, serif title, content, then Surprise me · Back · Continue). On the iPhone the chapters are numerals in a row along the top. The header shows the points and credits left as serif numbers (amber when over) and Cancel.
  - **Stage:** the live 3D capture standing in a pool of gold light; drag to turn. It frames the head while choosing a face (Face · Full body words under it).
  - **Heritage:** Male · Female words, then the heritages as serif names in two columns, a gold diamond on the chosen one, and a sentence on its points, credits and home town.
  - **Profession:** serif names with their strong attributes and skill counts in italics.
  - **Attributes:** a hexagon (`SAttributeWeb`): six axes, the attribute shape in violet, a diamond handle on each corner to drag along its axis (10 at the centre ring, 100 at the rim), and serif values beside the corners. Without over-allocation the unlocked others give way while you drag. Beside it: the over-allocation switch, Lock words with gold diamonds, and the hint.
  - **Skills:** each skill in serif with its costs in small capitals, and the tiers as words — Untrained · Trained · Specialized — chosen directly (violet underline, gold for Specialized). A tier you can't take is dimmed and its help tag says why ("Not enough credits", "Specialize it later in the game", "Every character has this skill").
  - **Appearance:** Face (‹ n of N › rows), Colour (round swatches with a gold ring on the chosen one, shade sliders that update the preview while dragging), Clothing (style, colour, shade per slot).
  - **Name:** an underlined serif field showing how the name will be formatted, "Begin in" towns in two columns (home marked), and the character in one sentence.
  - **Over-allocation:** a remembered switch on Attributes and Skills, for players on their own server. With it on:
    - Each attribute moves on its own (10–100), and skills are no longer held back by credits.
    - The header and the totals show how far over you are.
    - Skills the DAT marks as "cannot specialize at creation" (cost 999 or more) stay unspecializable.
  - The server must allow it with the new ACE option `chargen_allow_overallocation` (off by default; `/modifybool chargen_allow_overallocation true`). It skips the attribute total and grants the skill credits the chosen skills need.

## Not in this round

- A native menu bar (View → Enter Full Screen, Window, Help) needs Mac-only AppKit code. UE provides the app menu (Hide, Quit).
- Detachable windows, more than one open window, and a full-screen map.
- Drag and drop from inventory to the action bar. The retail 0 key and the Hotbars page cover it.
- Gamepad layouts for the Mac.
