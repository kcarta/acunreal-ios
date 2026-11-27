# AC on iPhone: Touch UI Design

Design notes for a touch control scheme for the AC:Unreal client on iPhone. Status: idea stage.

## Constraints

- One player only (the owner), on their own ACE server. No server rules to respect, so server-side helpers (for example "buff all") are allowed.
- iPhone 16 or newer. 8 GB RAM, about 6.1 to 6.9 inch screen.
- Landscape only. No portrait mode.
- Touch first. A Bluetooth gamepad is optional, not required.
- The Dynamic Island cuts into one short edge. Put no controls in that area. Respect the iOS safe areas on all edges.

## Design principles

1. **Two thumb zones.** The left thumb moves. The right thumb acts. The centre of the screen stays clear for the 3D view.
2. **Modes, not toolbars.** Show only the controls for the current activity (exploring, fighting, buffing, looting). Change the controls when the mode changes.
3. **Tap to select, act on the selection.** Tap a world object to select it. Then use one button to do the default action (attack, pick up, talk, open).
4. **Panels slide in from the side.** Inventory, spellbook, character and map are full-height side panels. They cover one half of the screen, so the 3D view stays visible on the other half.
5. **Long-press to inspect.** A long press on any item, spell or creature opens its details (the touch version of "appraise").
6. **Large targets.** Minimum touch target 44 x 44 pt. Primary buttons 64 pt or larger.

## Core loops

| Loop | What the player does | Main UI |
| --- | --- | --- |
| Explore | Move, look, find places, use portals | Joystick, camera drag, map |
| Fight | Select a target, attack, use combat spells | Attack button, spell arc, target bar |
| Buff | Cast long-duration spells on self before a fight | Buff panel, "buff all" |
| Loot | Open corpses and chests, take items | Loot sheet |
| Manage equipment | Wear, compare, inspect items | Inventory and paper doll panel |
| Trade and sell | Buy, sell, salvage | Vendor panel |
| Craft and tinker | Combine items, apply salvage | Use-on flow |
| Social | Chat, fellowship, allegiance | Chat drawer |
| Character | Skills, attributes, XP spending | Character panel |

## Global layout (exploring)

The default screen when you are not in a fight.

```
+-----------------------------------------------------------------+
|[Menu]  [HP ======][ST =====][MA ====]      [Target: none]  [Map]|
|                                                                 |
|                                                                 |
|                        3D WORLD VIEW                            |
|                 (drag anywhere here = turn camera)              |
|                                                                 |
|                                                     ( Use )    |
|    .-----.                                    (Jump)            |
|   (   o   )  <- floating joystick                    [ WAR ]    |
|    '-----'                                                      |
|  [Chat ^]                                       [Inv] [Spells]  |
+-----------------------------------------------------------------+
  left thumb zone                                right thumb zone
```

- **Joystick:** appears where the left thumb touches. A short push walks. A full push runs.
- **Camera:** drag in the empty part of the screen to turn. Pinch to zoom. Double-tap empty ground to reset the camera behind the character.
- **Use:** does the default action on the selected object (open a door, talk to an NPC, use a portal, pick up an item).
- **WAR:** changes to combat mode. In combat mode the button shows **PEACE**.
- **Top bar:** health, stamina and mana bars, the target bar, and buttons for the menu and the map.

## Loop: Explore

- **Move:** left joystick. Auto-run: push the joystick to the top edge and hold for 1 second, then release. A lock icon shows. Tap the joystick area to stop.
- **Select:** tap an object in the world. The object gets a highlight and its name shows in the target bar.
- **Cycle targets:** swipe left or right on the target bar to select the next or previous nearby object.
- **Map:** the Map button opens a full-screen map. Pinch and drag to move. Tap a point to set a waypoint. A small arrow at the screen edge then points to the waypoint.
- **Portals:** select the portal, then tap Use. If a portal needs confirmation, show a large Yes and No.

## Loop: Fight

Combat mode replaces the right-side buttons. The left side does not change.

```
+-----------------------------------------------------------------+
|[Menu]  [HP ======][ST =====][MA ====]  [Drudge Skulker  ====]   |
|                                                                 |
|                                                [Fire][Ice]     |
|                        3D WORLD VIEW        [Acid]       [Bolt]|
|                                                                 |
|                                           [<]  .------.   [>]  |
|    .-----.                                     ( ATTACK )       |
|   (   o   )                                    ( [====] )       |
|    '-----'                                     '------'        |
|  [Chat ^]          [Hi] [Mid] [Lo]                   [PEACE]   |
+-----------------------------------------------------------------+
```

- **Attack (melee and missile):** hold to fill the power meter (shown inside the button). Release to attack. A quick tap uses the last power level. This keeps the AC power bar, but on one thumb.
- **Height:** Hi, Mid and Lo buttons for melee attack height. For missile, these set the aim. The last choice stays selected.
- **Spell arc:** up to 5 combat spells in an arc above the attack button. The arrows (or a swipe on the arc) change to the next spell page. Tap a spell to cast it on the current target.
- **Auto-target:** if no target is selected when you attack, select the nearest hostile creature.
- **Target bar:** shows the target's name and health. Long-press it to appraise the target.
- **Low health:** the screen edge flashes red. The healing kit or heal spell (set in options) gets a shortcut button next to the HP bar.

## Loop: Buff

Buffing happens before a fight, so it gets its own panel and does not take space on the combat screen.

```
+-----------------------------------------------------------------+
|                                 | BUFFS                    [X]  |
|                                 | [Self] [Item] [Creature] [+]  |
|        3D WORLD VIEW            |-------------------------------|
|        (stays visible)          | [Str VII ] [End VII ] [Qui VII]|
|                                 | [Coord   ] [Focus   ] [Will  ]|
|                                 | [Blade   ] [Swift   ] [Defend]|
|                                 |-------------------------------|
|                                 | Expiring soon: Str VII (2 min)|
|                                 | [   BUFF ALL  ]  [ REFRESH ]  |
+-----------------------------------------------------------------+
```

- **Tabs:** the same idea as the AC spell bar tabs. Swipe left or right to change tabs. The user creates and names the tabs.
- **Spell tiles:** large tiles with the spell icon and a short name. A ring around the tile shows the time left on that buff.
- **Buff all:** casts every spell in the current tab, in order. The character still casts each spell normally (same animation and mana cost), so it does not change the game rules. A progress bar shows. Any move or attack stops it.
- **Refresh:** casts only the buffs that expire in less than a set time (default 5 minutes).
- **Warning:** when a buff will expire soon, a small icon shows next to the mana bar. Tap it to open this panel.
- **Server-side option:** because this is a private server, an ACE command could also apply all buffs at once. Keep this as an optional cheat, off by default.

## Scope for version 1

- **In:** the touch layer, all core loops below, and the plain AC:Unreal client features.
- **Out:** the plugins and old community tools that AC:Unreal brings in (for example map routes and automations). Assume they do not work on iOS. Build them out of the iOS build for now. Look at them again after version 1.
- **Out:** portrait mode, iPad layout, gamepad-only play.

## Movement shortcuts: jump, radar, nearest enemy

- **Jump:** hold the Jump button with the right thumb to charge the jump power (a ring fills around the button). Keep steering with the left joystick. Release to jump in the joystick direction. A quick tap does a small jump.
- **Radar:** a round radar in the top-right corner. Tap a dot to select that object. Long-press the radar to make it larger for some seconds, for precise selection.
- **Nearest enemy:** a small button next to the attack button. Each tap selects the next nearest hostile creature.
- **Radial wheel:** long-press the Menu button for a wheel with less common actions: sit, emotes, lifestone recall, marketplace recall.

```
+-----------------------------------------------------------------+
|[Menu]  [HP ======][ST =====][MA ====]   [Target bar]   (radar)  |
|                                                       ( . o . ) |
|                                                                 |
|                        3D WORLD VIEW                            |
|                                                     ( Use )    |
|                                              ((Jump))          |
|    .-----.                                    ring = power      |
|   (   o   )  <- steer while jump charges          [Near] [WAR] |
|    '-----'                                                      |
|  [Chat ^]                                       [Inv] [Spells]  |
+-----------------------------------------------------------------+
```

## Loop: Loot

Looting must be fast, because it happens after every fight.

```
+-----------------------------------------------------------------+
|                                 | Corpse of Drudge Skulker [X]  |
|                                 |-------------------------------|
|        3D WORLD VIEW            | [icon] Pyreals x 34   [Take]  |
|                                 | [icon] Iron Sword     [Take]  |
|                                 | [icon] Mana Stone     [Take]  |
|                                 | [icon] Scroll: Fire I [Take]  |
|                                 |-------------------------------|
|                                 | [  TAKE ALL  ]   [ Salvage ]  |
+-----------------------------------------------------------------+
```

- Select the corpse or chest and tap **Use**. The loot sheet slides in from the right.
- One row per item: icon, name, stack size, and a **Take** button. Long-press a row to appraise the item.
- **Take all** moves everything that fits into the main pack.
- **Loot filter (version 2):** a rule list that marks items to take or to ignore. AC:Unreal already has loot quality ratings. Show the rating as a coloured edge on the row.
- A full pack shows a clear message and the row stays.

## Loop: Equipment and inventory

```
+-----------------------------------------------------------------+
| PAPER DOLL                      | MAIN PACK   [Pack1][Pack2][+] |
|        [Head]                   | [ ][ ][ ][ ][ ][ ][ ]          |
| [Neck]        [Shoulders]       | [ ][ ][ ][ ][ ][ ][ ]          |
|  [Chest] (char) [Arms]          | [ ][ ][ ][ ][ ][ ][ ]          |
| [Hands]        [Ring][Ring]     | [ ][ ][ ][ ][ ][ ][ ]          |
|  [Legs]  [Feet]                 |-------------------------------|
| [Weapon]  [Shield]              | Burden 1,240 / 2,000   [Sort] |
+-----------------------------------------------------------------+
```

- The Inv button opens a full-screen panel: paper doll on the left, packs on the right. The game pauses nothing, so keep it fast to close (swipe down or X).
- **Wear:** tap an item, then tap **Wear** in the item card. Or drag it to a doll slot.
- **Compare:** the item card shows the item and the worn item side by side, with green and red differences (armour level, damage, spells).
- **Appraise:** long-press any item. The item card shows all appraisal data, with sections that fold (spells, requirements, tinkering, value).
- **Packs:** tabs for side packs. Drag an item onto a tab to move it.
- **Burden:** always visible at the bottom.

## Loop: Trade, sell and salvage

- **Vendor:** Use on a vendor opens a split panel: vendor items on the left, your items on the right. Tap items to add them to the buy or sell list. The total shows above a big **Confirm** button.
- **Sell filter:** a button that adds all items of one type (for example "all armour with no spells") to the sell list.
- **Player trade:** the same split panel, with an Accept button for each side.
- **Salvage:** the salvage panel has a drop area. Tap items to add them, then **Salvage**.

## Loop: Craft and tinker

AC crafting is "use item A on item B". On touch this is a two-step flow.

1. Tap item A, then tap **Use on...** in the item card.
2. The UI enters a target mode with a banner: "Use Iron Salvage on: tap an item". Valid targets get a highlight.
3. Tap item B. A confirmation shows the success chance (tinkering) and the result.

The same flow works for keys on doors, items on NPCs (quests) and healing kits on players.

## Loop: Social

- **Chat drawer:** tap Chat to open a drawer from the bottom (one third of the screen). Tabs: General, Fellowship, Allegiance, Tells. The iOS keyboard opens only when you tap the text field.
- **New message:** a small badge on the Chat button. Tells show as a short banner for 3 seconds.
- **Fellowship:** a panel with the members, their health bars and Recruit, Leave and Make leader buttons. Health bars of fellows can show on the left edge in combat (optional).
- **Quick chat:** saved phrases for one-tap messages.

## Loop: Character

- **Character panel:** attributes, vitals and skills in tabs. Unspent XP shows at the top.
- **Raise:** tap a skill to see its cost. Tap **Raise** or long-press to raise by 10.
- **Titles and stats:** a separate tab, rarely used.

## Rare functions

AC has many functions that are needed only in some places, but a quest cannot be finished without them. Three layers make sure nothing is out of reach:

1. **Context Use button:** the Use button changes with the selected object, as in the original AC (Talk, Give, Open, Use portal). A long press on Use shows all actions for that object.
2. **Hotkey slots:** 5 user-assigned buttons (the idea from Old School RuneScape mobile). Any action, spell, item or panel can go in a slot. The user can save slot sets for activities (for example "hunting", "questing").
3. **Search (command palette):** a search field in the menu. Type "give", "fellowship", "recall" or an emote, and tap the result. Every action and every chat command is listed here, so a rare action is always reachable.

## Lessons from Old School RuneScape mobile

OSRS is the best example of an old MMO moved to phones with the same servers and game.

- Use normal phone gestures: slide to rotate the camera, pinch to zoom, quick touch gestures to interact or open a menu ([OSRS dev blog](https://secure.runescape.com/m=news/a=35/dev-blog-osrs-mobile?oldschool=1)).
- A hotkey widget with five buttons, each assigned to one of several functions, for shortcuts per activity ([OSRS mobile UI update](https://secure.runescape.com/m=news/updated-proposed-mobile-ui-changes?oldschool=1)).
- A hotkey on the left opens a panel on the right, so fast actions alternate between both thumbs (same source).
- Players can hide almost all UI for a larger view, and spellbook tabs give bigger icons ([Massively OP](https://massivelyop.com/2018/08/08/hands-on-with-mobile-old-school-runescape-plus-a-chat-with-the-jagex-devs/)).
- Small visual feedback replaces cursor feedback: OSRS shows yellow and red dots where you tapped (same source). This client should show a short ring where the player taps.

## Answered questions

These were open when this design was written. Phase 0 answered them; details are in `Unreal/Docs/IOS_PORT_REVIEW.md`.

- **Physics: original AC port or Unreal movement?** The original AC motion and physics, ported to C++ (local prediction in `ACEPlayerController.cpp`, reconciled with the server). Unreal's `CharacterMovement` is not used. Jump is the retail hold-and-release charge, sent as GameAction `0xF61B`, so the touch Jump button holds to charge.
- **UI framework: UMG, RmlUi or custom?** The desktop UI is a custom C++ renderer of the retail DAT layouts inside one UMG widget. The touch UI is pure Slate, hosted by `UACEMobileWidget`; the iOS-style controls are the kit in `ACEMobileKit.h`. RmlUi is not used.
- **Where does the iOS app keep the DAT files?** In the app's Documents folder: `Documents/ACUnreal/Saved/DAT`. Copy them with `Unreal/Build/iOS/install_dats.sh` (over USB, using `devicectl`), or with Finder file sharing. Deleting the app deletes them.
