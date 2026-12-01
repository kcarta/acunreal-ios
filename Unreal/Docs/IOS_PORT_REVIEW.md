# iOS implementation review

Reviewed and implemented through 2026-11-27. Scope: an iPhone build of AC:Unreal (UE 5.8.4, Metal mobile forward) and a touch interface rebuilt as native iOS 17/18-style UI. Base: `origin/Mac-Silicon-Build` (tag `mac-v157.3`, commit `88ce7e0b6`); master is unchanged. Target: iPhone 16, iOS 27.2.1, landscape only, one player on a local ACE server.

The app logs in, enters the world, and has been played on the device through exploration and combat, with several rounds of UI feedback. The final native-UI build is installed and in use but has had no structured review. Vendor, Trade and Salvage pages have not been exercised against a live merchant, trade partner or salvage tool. Nothing is published as a release; there is no App Store or TestFlight build.

## Baseline findings

`origin/Mac-Silicon-Build` already contained an Android phone port: a Slate touch HUD (`Plugin/Private/Mobile/*`, about 1,750 lines) enabled by a setting rather than a platform check. It covered movement, camera, tap-select, jump charge, attack, a spell wheel, Use, an editable layout, and touch versions of the large menus. Those menus were the VR menu pages (`UACEVRMenu`) in touch mode. Master (v141) was too far behind to use; the touch code depends on many of the branch's 424 changed files.

There was no iOS code: no `PLATFORM_IOS` checks, no `Config/IOS`, no build script. The blockers were small: Lua `system()`, the Keychain guard, the DAT folder, memory budgets tied to `PLATFORM_ANDROID`, the updater, and iOS config and signing.

Movement is the original AC motion and physics ported to C++ (local prediction in `ACEPlayerController.cpp`, reconciled with the server); Unreal's `CharacterMovement` is not used. Jump is the retail hold-and-release charge (GameAction `0xF61B`). The desktop UI is a custom renderer of the retail DAT layouts inside one UMG widget (800x600 logical, mouse only); it stays hidden on the phone, but its binder (`UACEUIGameplayBinder`) keeps running and is reused by the touch UI.

## Platform port

- **Project:** the normal `Unreal/` project with platform overrides in `Config/IOS/`. There is no separate iOS project or source sync.
  - `IOSEngine.ini`: iPhone only, landscape, iOS 17 or later, file sharing, `NSLocalNetworkUsageDescription`, mobile forward renderer, and deferred system edge gestures (`ScreenEdgesDeferredGestures=15`).
  - `IOSInput.ini` turns off UE's virtual joysticks (`DefaultTouchInterface=None`). `IOSACEMobile.ini` turns the touch UI on; `IOSACEVR.ini` turns VR off; `IOSGameUserSettings.ini` holds phone quality presets.
  - `IOSDeviceProfiles.ini`: native resolution (`r.MobileContentScaleFactor=0`, 2556x1180 instead of 852x396), `r.ScreenPercentage=75` for the 3D scene, 2048 shadow maps. Device-profile CVars win over `[ConsoleVariables]`.
- **Signing:** UE 5.8 builds iOS through a generated Xcode project, so the team and bundle prefix come from `[/Script/MacTargetPlatform.XcodeProjectSettings] CodeSigningTeam` / `CodeSigningPrefix`, not the `IOSRuntimeSettings` signing keys. Personal values live in the git-ignored `Config/IOS/GeneratedIOSEngine.ini`; copy `Build/iOS/signing-template.ini` there. `build_ios.sh` refuses to run without it.
- **App icon:** this Xcode setup reads the project asset catalog `Build/IOS/Resources/Assets.xcassets`, not `Build/IOS/Resources/Graphics`. Both hold the icon (an original portal design).
- **Memory:** iOS stops the app at about 3.3 GB on an 8 GB iPhone 16, with no crash report; the log just ends.
  - `Public/ACELowMemoryPlatform.h` defines `ACE_LOW_MEMORY_PLATFORM` (Android or iOS) for terrain radius 3, 2 EnvCell workers, smaller cache trims, an 8 MB appearance mesh cache, a 512 px object texture cap, cached actor draws off, and a texture pool of RAM/8.
  - DAT world textures are uncompressed BGRA8; detail Medium and High keep full-size mips (about 4x Low) and ended the app twice in Holtburg. `ACEMobile::MaxTextureQuality()` is 1 and `MaxShadowQuality()` is 2 on iOS; saved settings above these are lowered at startup, and the Video page offers only the allowed levels. Holtburg on Low: about 2370 MB used, about 1000 MB free.
  - `MonitorMemory` logs memory every 10 s and trims DAT caches below 450 MB available.
- **DAT files:** `FPaths::ProjectSavedDir()/DAT`, which is `Documents/ACUnreal/Saved/DAT`. `Build/iOS/install_dats.sh` copies them over USB with `devicectl`; Finder file sharing also works. Deleting the app deletes them. Indexing takes 0.39 s on the phone; files are read by seek, not loaded whole.
- **Network:** UE's iOS sockets are IPv6 and refuse IPv4 destinations. `ACESession::CreateSockets` maps the server to `::ffff:a.b.c.d` on iOS. The keepalive is 20 s, as on Android. iOS asks for local-network permission on first connect.
- **Background and reconnect:** iOS suspends the app in the background and ACE drops the session. On return, if no server packet has arrived for 3 s, the app logs in again with the remembered credentials and enters the same character (up to 6 attempts, 8 s apart, since ACE may still hold the old session). After iOS ends the app, character select offers "Continue as <name>".
- **Other fixes:**
  - Lua: `LUA_USE_IOS` avoids `system()`, which the iOS SDK lacks.
  - Saved logins use the Keychain (guard `PLATFORM_MAC || PLATFORM_IOS`, Security.framework); the key uses the relative settings path because the container path changes with every install.
  - The updater is off on iOS.
  - Community plugins (`ClientMods/`, `Docs/Plugins/`) are not staged; the plugin subsystem stays alive because core callers use it.
- **Safe area:** under the UIScene lifecycle UE reads insets from a nil app-delegate window, so `SSafeZone` gets zero and the Dynamic Island was ignored. `Private/IOS/ACEMobileSafeAreaIOS.mm` reads the `UIWindowScene` window's `safeAreaInsets` asynchronously on the main queue and caches them. Insets are pixels and the UI scale is 1:1, so they are Slate units.
- **Camera:** retail narrows the vertical field of view as the window widens, which left about 43 degrees on a 19.5:9 phone. On iOS `ACECameraRetail::HorizontalFovDegrees` keeps the 16:9 vertical view and widens the sweep. The touch default pitch is 9 degrees more level. A look drag that starts mostly vertical or horizontal stays on that axis.
- **OpenXR:** not excluded; it compiles for iOS and logs a harmless "Failed to find OpenXR runtime loader".

## Touch interface

The inherited touch panels were replaced, not restyled. The VR menu pages are no longer reached on iOS, except as an unused fallback for unknown page names.

- **Kit:** `Public/Mobile/ACEMobileKit.h` and `Private/Mobile/ACEMobileKit.cpp`.
  - Tokens: iOS dark system colours (sheet #1C1C1E, card #2C2C2E) with AC gold (#E8B93C) as the tint, and iOS type sizes (body 17, footnote 13).
  - Readable text is always bright (secondary #E5E5EA, footnote #C7C7CC); mid grey is only for disabled controls and decorative glyphs.
  - Widgets: buttons, chips (filters only), segmented controls, switches, sliders, steppers, grouped-list rows with Settings-style coloured icon tiles, sections, item and spell grid cells, side sheets, alerts and menus.
  - Every touch target is at least 44 pt: 1 pt is about 1.45 units in the 540-unit-high safe area, and `RowHeight` is 60. Small controls get invisible hit padding (`HitPad`).
  - Haptics: `Private/IOS/ACEMobileHapticsIOS.mm`; a no-op elsewhere.
- **Sheets and navigation:**
  - `ShowSheet` draws outside the safe-area padding, so side sheets run to the right, top and bottom edges while their content stays inset. There are two widths: regular, and wide (everything right of the vitals and joystick). Pre-world screens use a centred form sheet; confirmations are centred alerts.
  - `OpenPanel` keeps a navigation stack (`PanelStack`): from the HUD a sheet slides in; inside a sheet a page is pushed, with a Back button naming the previous page and Done on the right. Drag the left-edge handle to close.
  - Motion: sheets slide in and out, pushed and popped pages slide sideways, and pressed controls dip slightly.
  - Pages showing live data rebuild when their refresh key changes, keeping the scroll position.
- **HUD** (`ACEMobilePresentation.cpp`, layout version 7):
  - Everything starts 24 units below the top edge, so a swipe there does not reach Notification Center.
  - **Top:** vitals capsule with a gold XP line; target bar at top centre with ‹ › arrows and swipe to cycle targets (the new target slides in), tap for Inspect; round Chat, Bag and Menu buttons; radar (75 units outdoors, 25 indoors, desktop colours; tap a dot to select).
  - **Left:** a buff strip (six soonest-expiring buffs, pulsing under 60 s), a five-line text feed with drop shadow that expands in place into the full log, and a fixed joystick (inner ring walks, outer ring runs, hold at the top rim for auto-run).
  - **Right thumb:** a ring around a 116-unit Use/Attack button with Jump, Spells, Next target, War/Peace, and attack height in combat. Use changes with the selection (Talk, Loot, Shop…), and a long press lists every action.
  - **Bottom:** a row of five hotkeys (actions, spells, items, pages or commands) in named pages; swipe to change page, long-press to assign.
  - **Gestures:** tap selects with a ring, double tap uses or resets the camera, long press appraises, drag turns the camera, pinch zooms.
  - **Combat:** hold Attack to charge (the power ring is inside the button); release attacks. A magic mode shows a spell row. A low-health edge pulse and a Heal chip appear below 30%.
- **Text system:** a 300-line buffer with desktop formatting. The log has tabs (All, Combat, Chat, System, Fellow, Alleg), saved phrases and a text field; plain text on the Fellow and Alleg tabs goes to that channel. Speech and tells from others show as a card until tapped.
- **Pages** (one file per group):
  - `ACEMobileSheets.cpp`: Menu, Characters, Log out, Travel and emotes, Loot, Inventory with item card and compare, Character.
  - `ACEMobileSheets2.cpp`: Spellbook, Buffs, Combat settings, Video (with a field-of-view slider), Actions, Cheats (ACE admin commands; needs account access level 5), message popups.
  - `ACEMobilePagesInspect.cpp`: Inspect, Give.
  - `ACEMobilePagesTrade.cpp`: Vendor, Trade, Salvage.
  - `ACEMobilePagesSocial.cpp`: Fellowship, Allegiance.
  - `ACEMobilePagesSettings.cpp`: Options, Touch settings, Hotbars, layout editor pickers, Book, Search, Assign hotkey, Compare.

The design and its reasoning are in `Docs/iOS/DESIGN.md`.

## Toolchain and build

- **Engine:** UE 5.8.4 or later. 5.8.4 fixes Mac game builds on Xcode 27 (UE-396802), accepts Xcode up to 27.9, and turns on the UIScene lifecycle iOS 27 requires.
- **Xcode:** iOS builds with Xcode 27.2 (the default Xcode). The Mac editor builds with Xcode 26.1.1 through `DEVELOPER_DIR`; its app does not open on macOS 27, and it cannot build iOS (it needs its own iOS 26.1 platform). Keeping the editor on it avoids recompiling the whole editor. Each Xcode needs its own Metal Toolchain (`DEVELOPER_DIR=<Xcode>/Contents/Developer xcodebuild -downloadComponent MetalToolchain`).
- **Scripts** (`Unreal/Build/iOS/`):
  - `build_ios.sh [--install]` builds the Mac editor, runs BuildCookRun for IOS Development, and optionally installs with `devicectl`. Compile and shader workers default to 3 (`IOS_JOBS`), because a 16 GB Mac runs out of memory at full width.
  - `install_dats.sh` copies the DAT files to the phone.
  - `preview_mac.sh PAGE` runs the editor with the touch UI, a simulated Dynamic Island (`-ACEMockSafeArea=88,0,88,31`) and iOS rules (`-ACEPreviewIOS`). It logs in, opens a page (selecting a nearby target for Inspect), and saves `Saved/Preview/preview-PAGE.png`. It needs a local ACE server and creates a "Previewer" character if needed.
- **Pitfalls:**
  - iOS clang treats `-Wunreachable-code` as an error: constant platform branches must use `#if`.
  - Don't edit headers while an iOS build runs; the compiler can read a half-written file and report nonsense errors.
  - The cook re-saves the 42 generated assets in `Content/ACE/RuntimeMaterials`; restore them before committing.
  - The cook takes minutes because the world comes from the DAT files at runtime. The app is about 360 MB.

## Validation

There are no automated tests for the touch UI. Every change was compiled for both the Mac editor and iOS, and each page was checked in the Mac preview with a simulated island. On the iPhone 16:

- Phases 1–3 (start, login, world entry, touch movement, camera, tap-select, Use, combat) were tested and accepted as "rough but working".
- Memory was measured in Holtburg; the texture limit above comes from two observed stops.
- Two rounds of UI feedback from device screenshots drove the round-2 changes and then the native rebuild: Dynamic Island overlap, small targets, grey-on-grey text, missing animations, top-edge swipes reaching Notification Center, a horizon too low.
- The native-UI build is installed and in use; its pages have not been reviewed one by one on the device.

## Limits and follow-up work

- **Native since 2026-12-01 (branch `mac-ui`):** character creation and the launcher (accounts, worlds, game files) are kit screens shared with the Mac interface. See `Docs/macOS/DESIGN.md`, "Launcher and character creation".
- **Unexercised pages:** Vendor, Trade and Salvage have not met a live merchant, trade partner or salvage tool. They sell and trade whole stacks only (no splits).
- **Not implemented:** a full-screen map (the desktop map is a community plugin), nameable buff tabs, and fellowship health bars on the screen edge.
- **Cheats:** these are rows, not switches, because the client cannot know server-side god-mode state.
- **Memory:** textures are limited to Low. Apple's Increased Memory Limit entitlement, or compressing DAT textures to ASTC at load time, could raise this.
- **White terrain flashes:** seen once, running downhill out of Holtburg soon after login; they stopped and did not return. Probable cause, not proven: the once-per-launch terrain rebuild together with a disk-tile-cache trim, so chunks drawn before their texture is bound show white.
- **Font:** the UI uses Roboto; Inter would be closer to the system font.
- **Time of day:** ACE has no command to set it (one Dereth day is about 2 h 7 min); a client-side daytime override was discussed but not built.
- **Scope:** Android compatibility of the touch code was not kept; the Mac desktop build is.
