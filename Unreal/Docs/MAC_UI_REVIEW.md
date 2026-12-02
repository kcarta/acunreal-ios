# Mac interface review

Implemented 2026-12-01 on branch `mac-ui` (from `ios-port`, commit `b6a14b4ad`). Scope: a Mac interface for AC:Unreal built from the iPhone UI kit, so the same character can be played on the iPhone and the Mac with an interface designed for each. Design and sources: `Docs/macOS/DESIGN.md`.

**Status:** compiled and run on Linux (UE 5.8.4 editor build, offscreen Vulkan), logged in to a LAN ACE server, with screenshots of every main window. **It has not been built or played on a Mac.** Mac-only code paths are unchanged or small (see "Not verified").

## How to try it

- **Mac app:** `Unreal/Build/Mac/build_mac.sh [--open]`. This is BuildCookRun for Mac (Development, Apple silicon), then `Finalize-App.py` (branding, ad hoc signature). It is new and untested; modelled on `Build/iOS/build_ios.sh`.
- **Defaults:** `Config/Mac/MacACEMobile.ini` turns the Mac interface on for Mac builds. `-ACEClassicUI` starts the retail interface, and so does Interface → "Use the retail interface" after a restart.
- **Other platforms:** `-ACEMacUI` turns it on in any desktop build, which is how it was checked on Linux.
- **Preview:** `Unreal/Build/Mac/preview_mac_ui.sh PAGE` logs in to a local ACE server with a preview account and saves a screenshot. Pages: a window name, `Menu`, `Target`, `Context`, `Combat`, `Tooltip`, `Characters`, or nothing for the HUD. The iPhone preview (`Build/iOS/preview_mac.sh`) still shows the touch HUD, because `-ACEPreviewIOS` turns the Mac interface off.

## What changed

- **Mode** (`ACEMobileSettings`): `bDesktopUI`, `InterfaceSize` and `bSidebar` settings, and `ACEMobile::IsDesktopUI()`. It is never on for iPhone or Android. Command-line flags are parsed once.
- **Sizing:** `ACEMobile::DesktopLogicalSize` measures the HUD in points from the window's pixel size and DPI scale: 1.6 kit units per point at Medium. The iPhone pages keep their numbers: 44-unit targets become 27.5 pt and body text about 14 pt. HUD groups keep a constant physical size on any window or display, as Apple's game guidance asks.
- **Input** (`ACEPlayerController`, `IsDesktopKitActive`): the desktop keyboard path drives movement, jump, mouse look and world clicks, and hover names stay on. The iPhone joystick, gestures and auto-run don't. Open windows no longer stop the movement keys; only typing does.
  - The retail F-key panel toggles open kit windows (`UACEMobileWidget::DesktopKey`). The hidden retail panels no longer toggle behind them (`PollInterfaceKeyboardActions`).
- **HUD** (`Private/Mobile/ACEMobileDesktop.cpp`):
  - Vitals with name, level and XP, and a buff row with time left.
  - Target bar with ‹ › and a right-click menu; radar with a north marker; a glass toolbar with help tags.
  - Action bar: the retail shortcut bar, or the spell tab in magic mode, with key caps from the live keymap. Stance, Attack (hold for power), attack height, power and jump-charge lines.
  - Low-health edge and a Heal button; context menus.
  - It is painted like the iPhone HUD. Clicks on it are taken, and every other click goes on to the world.
- **Windows:** one game window anchored on the right, with a sidebar (You, World, People, Tools, Settings) and a macOS-style title bar (close dot, sidebar toggle, back, title and subtitle, accessory). Dialogs (game menu, characters, confirmations) are centred over a dim. A window rebuilds when the window size or interface size changes.
- **Mac pages:** game menu (Esc), Keyboard shortcuts (built from the live bindings), Interface (size, sidebar, retail interface).
- **Kit** (`ACEMobileKit`):
  - Mac palette (dark glass, 95%/72% labels, gold switches), hover states, and right-click in place of long press.
  - No press dip or long-press timer; sentence-case section headers.
  - "Tap/long-press" in page text becomes "click/right-click"; ⌘⌥⌃⇧ are spelled out (Cmd-W), because the bundled fonts lack those glyphs.
- **Chat:** docked bottom left, always open. Return or / focuses it and Esc leaves it. No speech cards over the world.
- **Same character on two devices:**
  - The iPhone now reconnects by itself only after an absence under 5 minutes. After a longer one it returns to the lobby instead of logging in, because ACE's login signs out the other session (`account_login_boots_in_use`), which would kick a Mac that took over the character.
  - A session that is signed out because the account logged in elsewhere now says so.
  - The "already logged in" message says that retrying in a few seconds usually works.
- **Build fix:** `ACEMobileHotkeys.cpp`'s anonymous `Panels` clashed with `ACEMobileHUD.cpp` in a unity build, which broke the Linux editor build of `ios-port`. It is renamed `HotkeyPanels`.
- **Launcher and character creation** (second round, same day), for both iPhone and the Mac interface. See `Docs/macOS/DESIGN.md`, "Launcher and character creation". New files: `Private/Mobile/ACEMobileLauncher.cpp` and `ACEMobileCreator.cpp`.
  - `UACELoginWidget` gains `friend class UACEMobileWidget`, and `AACEPlayerController` gets `GetLoginWidget()`.
  - The kit text field is `ACEMobileKit::TextField`. `ACEMobileKit::Sheet` shows Done only when it has a close action.
  - Esc in character creation returns to the character list instead of logging out.
  - Preview modes: `Launcher`, `Account`, `Worlds`, `World`, `Directory`, `Game files` (with `-ACEPreviewSeed` for a sample world and account), and `Create_character` with `-ACEPreviewStep=0..5`.
- **Over-allocation at character creation** (client and ACE server):
  - Client: `FACECharacterCreation::bAllowOverallocation` and `UACEMobileSettings::bChargenOverallocate`.
  - Server: `chargen_allow_overallocation` in `PropertyManager.cs`, used in `PlayerFactory.cs`. It is off by default, so retail behaviour is unchanged.
  - **Verified end to end** on the LAN server (`-ACEPreviewPanel=Overcreate`): a character with all attributes at 100 and every specializable skill specialized (270 points and 298 credits over) was created, entered the world, and showed 100s.
  - On the LAN server, the option is on and the patched server is running (`/mnt/secondary/agents/ace-server`, uncommitted copy of this branch's server diff).
- **Tests:** `Private/Tests/ACEMobileDesktopTests.cpp`:
  - `ACE.Mobile.Desktop.Size`: point sizing on 1x and Retina, UMG scaling, interface size, minimum window.
  - `ACE.Mobile.Desktop.KeyLabels`: modifier spelling and click wording.
  - `ACE.Mobile.Desktop.HUDLayout`: HUD groups stay on screen and apart at 1280x720, 1470x956, 1920x1080, 1024x768 and 640x360 pt.

- **Codex interface** (third round, 2026-12-01): a new visual system for the Mac and the iPhone, from the interface concept. See `Docs/macOS/DESIGN.md`, "Colour and type", "HUD" and "Launcher and character creation".
  - Kit (`ACEMobileKit.cpp/.h`): ink, parchment, gold ornament, violet for interaction; serif (bundled Cormorant Garamond, rebuilt with lining figures) and small capitals; hairlines, diamonds, chamfered primary button, drawn chevrons. Text colours are opaque high-contrast tiers (Tertiary about 11:1 on ink), after the user reported grey-on-grey text on the iPhone.
  - Launcher and creator rewritten: chapter rail, stage, `SAttributeWeb` (drag the hexagon), skill tiers chosen directly with reasons for unavailable ones.
  - Mac HUD (`DesktopPaint`) and chat redrawn without panels: context prompt, key hints, XP hairline, stance diamond; game windows get top tabs and a codex sidebar.
  - iPhone HUD (`Paint`) redrawn in the same language; layout and hit testing unchanged.
  - Validation: headless screenshots of every creator chapter, the launcher, the HUD at peace and in war, and the Inventory window, at 1440x900 (Mac) and 1278x590 (iPhone with mock safe area). `ACE.Mobile.Desktop.*` pass; `ACE.Mobile.LayoutAndUpdates` and `TouchAndMenus` fail as they do on `ios-port`.
  - Not checked on a Mac: Retina rendering of the new fonts, and the feel of dragging the hexagon with a trackpad.

- **Design review** (2026-12-01): an adversarial reviewer agent critiqued 21 screenshots (Mac and iPhone) for readability, best practice and consistency, then re-checked the fixes. Changes:
  - iPhone type ramp (labels at least 11 pt) and 44 pt targets (60 units); heritages in three columns on the iPhone.
  - Colour roles enforced (violet for anything pressable, violet selection marks, gold ornament only); Secondary buttons, swatches, sliders, the rail, sidebar, key hints, launcher nav and action diamonds updated.
  - Skills: costs in amber on tiers the budget blocks, an amber hint when credits are spent; the header shows points or credits only on their chapter ("All spent").
  - Opaque windows; one window width; top tabs only when the sidebar is hidden; "Shortcuts".
  - Text fields: own placeholder, violet underline; Create disabled until there is a name.
  - Mac HUD: help tag drawn over everything and moved off the vitals; ink wash behind the target; chevrons instead of [ ]; 6 pt vitals and target bars; violet stance and Attack diamonds (war shows a red heart); chat on a 55% ink wash with a readable placeholder.
  - iPhone HUD: no backing discs, violet joystick knob ring, one hotbar label size with short forms.
  - Login failures return straight to the launcher (reason in its status line) instead of the retail failure screen.
  - Inventory: short pack tabs (Main 1 2 …), caps burden with an amber meter over 66%, worn items head to feet.
  - Follow-up (2026-12-02), closing the open items: fades at scroll edges; list rows wrap; the Mac draws the world hover name itself, clear of the HUD; chat channel colours eased toward parchment on a stronger wash; a launcher-style "Entering Dereth" page replaces the retail connect screen. New rules from the owner: no HUD text floats on the world (every string has an ink plate), and small text is acceptable only when high contrast and needed to fit.

## Validation (launcher and creator)

- **Screenshots, 1440x900 Mac layout and 1278x590 iPhone layout** (mock Dynamic Island): Play, World and character select, and creator steps 1, 3, 4, 5 and 6 on the Mac; Play and creator steps 1 and 5 on the iPhone. They drove these fixes:
  - The art loaded after the first layout.
  - Card height.
  - Duplicate heritage icons.
  - Unreadable selected tile.
  - Placeholder face icons.
  - Attribute meters.
  - Sentinel skill costs.
  - Face framing.
- **Not exercised:** a real login through the new launcher (the shots used a seeded profile; Play calls the lobby's own `DoLogin`), editing or removing accounts and worlds, the public directory download, and creating a character with the server. The creator's Create button calls the same `CreateCharacter` as before.

## Validation

- **Linux build:** `ACUnrealEditor Linux Development` builds with UE 5.8.4. The three new tests pass with and without `-ACEMacUI`.
- **Screenshots:** headless at 1440x900 against the LAN ACE server, with a new `Previewer` character in its starting area: HUD, Inventory, Character, Spellbook, Options, Keyboard shortcuts, game menu, target context menu, war mode, a toolbar help tag and character select. They drove these fixes:
  - HUD text was under 10 pt.
  - The wide window was too wide.
  - ⌘ didn't render in the fonts.
  - Character select was laid out before the window settled.
  - The target bar and chat overlapped other groups in small windows.
- **Not exercised:** real keyboard and mouse input (the headless runs have none), dragging, the buff queue, vendors and trade, and Retina scaling (covered only by the unit test).

## Follow-up fixes from the first Mac run

- **Fuzzy text:** the engine default `bAllowHighDPIInGameMode=False` rendered the game at point resolution, and macOS stretched it on Retina.
  - When the Mac interface is on, `ACERetailRender` (loaded at PostConfigInit, before `FSlateApplication::InitHighDPI`) now turns high DPI on, so the game renders at native pixels.
  - The HUD keeps its size, because `DesktopLogicalSize` divides by the window's DPI scale.
  - The retail interface keeps the default, because its 800x600 scaling is computed from pixel sizes.
  - 3D cost rises with the pixel count. The Video page's resolution scale can lower it.
- **Text still fuzzy (second report, 2026-12-02):** two more ways the picture could end up stretched are now closed.
  - Exclusive fullscreen on macOS switches the display to the saved resolution (1920x1080 by default) and the screen scales it up. With the Mac interface, `FACEDesktopDisplay::SharpMode` turns it into borderless fullscreen at native pixels: at startup (a saved `FullscreenMode=0`), on ⌥↩/F11 and in `ApplyModeChange`.
  - `Finalize-App.py` sets `NSHighResolutionCapable` in Info.plist. Without it the engine ignores the high DPI request.
  - The Video page ends with "Drawing at W x H pixels (Retina, 2x), …", and the log has `ACE display:` lines, so a run shows which case applies.
- **Still fuzzy (third report):** the Video page said 1512 x 949, Retina off, from an Xcode / build-and-run app (UE icon, no `Finalize-App.py`).
  - UE copies its game `Info.Template.plist` into `Build/Mac/Resources/` (git-ignored) and that copy says `NSHighResolutionCapable = false`. UE reads the key into `FMacPlatformApplicationMisc::bIsHighResolutionCapable`, so the high DPI request is ignored, and macOS treats the app as non-Retina.
  - `ACUnreal.uproject` `PreBuildSteps` (Mac) runs `Build/Mac/Ensure-Retina-Plist.sh`, which sets the key to true in that copy before every build.
  - The Video page now names the cause when Retina is off: the Info.plist key, or the request not reaching the engine.
- **Keychain prompt after every build:** saved logins live in the login keychain (`ACELoginKeychainMac.cpp`), whose access list trusts the app by its code signature. An ad hoc signature (`codesign --sign -`, Xcode's "Sign to Run Locally") is a hash of that exact build, so every new build was a stranger and macOS asked again.
  - `Build/Mac/Make-Signing-Identity.sh` (run once per Mac) creates a self-signed "ACUnreal Local Signing" code-signing certificate in the login keychain, trusts it for code signing,. `Finalize-App.py` (`build_mac.sh`) signs with it. Xcode's own Product > Run keeps Xcode's signing: pointing the Xcode project at the certificate needs `bUseAutomaticCodeSigning=False`, and UE 5.8 (`AppleExports.BuildWithStubXcodeProject`) reads that *Mac* value for iOS builds too, which drops `-allowProvisioningUpdates` and fails iOS signing with "No profiles for … were found". The first version of the script wrote that into `Config/UserEngine.ini`; it now removes it, and `build_ios.sh` refuses to run while it is set.
  - `Finalize-App.py` (the `build_mac.sh` route) signs with that certificate when it exists, or with `ACE_MAC_SIGN_IDENTITY` (for example an Apple Development identity). It still signs ad hoc on a Mac without one.
  - Signed with the certificate, every build has the same designated requirement (bundle id + certificate), so one "Always Allow" covers later builds.
- **Hover highlight never cleared:** `SKitPressable::OnMouseLeave` (and the HUD surface) didn't call the base `OnMouseLeave`, which resets Slate's hovered state.
- **Attributes:** sliders replace click-per-point steppers.

## Not verified (needs a Mac)

- The Mac build itself: Xcode, `build_mac.sh`, cooking and signing, including `Make-Signing-Identity.sh` and Xcode accepting the self-signed identity.
- **⌘ shortcuts:** they rely on `FInputChord::bCmd` reaching `AACEPlayerController::InputKey` (⌘W, ⌘[, ⌘, , ⌘F, ⌘1–5, ⌃⌘S). UE's Mac menu bar may claim ⌘Q and ⌘H first, which is intended.
- **Retina:** `SWindow::GetDPIScaleFactor()` should be 2 with high DPI on, so HUD size should match on Retina and external displays.
- **Text fields and fullscreen:** that Esc leaves the chat field, and the existing fullscreen notch fix (`ACEDesktopDisplay`) together with the kit windows.
- **Mouse:** whether the retail hardware cursor and the system arrow over kit windows (`SKitPressable` sets the default cursor) look right together.

## Limits and follow-up work

- **Older tests:** `ACE.Mobile.LayoutAndUpdates` and `ACE.Mobile.TouchAndMenus` fail, as they already did on `ios-port`. They assert the Android-era touch layout (turn keys, 168-unit D-pad, an Inspect control) that the iPhone commit replaced. They need updating for layout version 7. See "Baseline tests" below.
- **Not built:** a native menu bar (View → Enter Full Screen, Window, Help), detachable or multiple windows, drag and drop to the action bar, a map window, and gamepad layouts.
- **Shared rows:** the sidebar's World pages (Loot, Vendor, Trade, Salvage) are always listed, even with nothing open. On iPhone they are reached from the Menu.
- **Sizes:** HUD font sizes are multiplied by 1.3 in `DesktopPaint` to stay above 10 pt. Interface → Size scales everything.
- **Settings:** client settings (hotkeys, layout, interface size) are per device; characters, inventory, spells and the retail shortcut bar are on the server.

## Baseline tests

`ios-port` at `b6a14b4ad`, with only the unity-build rename so it compiles on Linux, was run with the same command on the same machine: `Automation RunTests ACE.Mobile`, `-nullrhi`. It fails `ACE.Mobile.LayoutAndUpdates` and `ACE.Mobile.TouchAndMenus` with the same six assertions as `mac-ui`:

- turn keys
- the second-finger turn
- the 168-unit D-pad
- Inspect in old layouts
- retail DAT resources (no DAT files at the test path)

The failures come from the iPhone commit, not from this branch. `ACE.Mobile.ControlLayoutPersistence` passes on both.
