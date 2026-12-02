#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Mobile/ACEMobileSettings.h"
#include "ACECharacterCreation.h"
#include "ACETypes.h"
#include "Mobile/ACEMobileKit.h"
#include "Framework/Commands/InputChord.h"
#include "ACEMobileWidget.generated.h"

class AACEPlayerController;
class UACEClientSubsystem;
class UACEVRMenu;
class SBox;
class SEditableTextBox;
class SVerticalBox;
class SScrollBox;
class SOverlay;
class SACEMap;
class UACECaptureImage;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;

USTRUCT()
struct FACEMobileActionVisual
{
    GENERATED_BODY()
    UPROPERTY(Transient) TObjectPtr<UTexture2D> Icon;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> Background;
    FString Label, Detail, Badge;
    int32 SpellId=0, ObjectId=0;
    uint32 ResourceId=0;
    bool Available=true;
};

/** Touch owns each finger independently; no synthetic mouse/key presses. */
UCLASS()
class ACECLIENT_API UACEMobileWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    void InitializeMobile(AACEPlayerController* Controller);
    void UpdateMobile();
    void CancelTouches();
    void CancelFinger(int32 Finger);
    void OpenPanel(FName Page);
    void ClosePanel();
    bool IsHUDPluginVisible(const FString& Id) const;
    void ToggleHUDPlugin(const FString& Id);
    void Action(FName Name);
    bool IsBlockingMovement() const;
    bool IsJumpHeld() const;
    bool IsWalkHeld() const;
    FVector2D Movement() const;
    float Turning() const;
    /** Movement commands for this frame: joystick, auto-run lock and any legacy Turn/Walk controls. */
    void MovementCommand(float& Forward, float& Strafe, float& Turn, bool& bRun) const;
    /** Combat controls show when the character is in any combat mode. */
    bool IsCombatMode() const;
    bool IsAutoRunLocked() const { return bAutoRunLocked; }
    FVector2D ConsumeLook();
    void SurfaceResized(FVector2D Size);
    FReply TouchBegin(int32 Finger,FVector2D Point,FVector2D Absolute);
    FReply TouchMove(int32 Finger,FVector2D Point);
    FReply TouchEnd(int32 Finger,FVector2D Point,FVector2D Absolute);
    int32 Paint(const FGeometry& Geometry,FSlateWindowElementList& Elements,int32 Layer) const;
    // ---- Mac interface (Private/Mobile/ACEMobileDesktop.cpp; Docs/macOS/DESIGN.md) ----
    /** Window and HUD keys (Esc in a text field, Cmd-W, Cmd-[, Cmd-comma, panel keys, chat). True = consumed. */
    bool DesktopKey(const FInputChord& Chord);
    /** Pointer on the HUD surface; Unhandled lets the click reach the world (select, mouse look). */
    FReply DesktopPointerDown(FVector2D Point,FKey Button);
    FReply DesktopPointerUp(FVector2D Point,FKey Button);
    void DesktopPointerMove(FVector2D Point);
    void DesktopPointerLeave();
    /** True while the pointer is over a HUD element (no world hover names under it). */
    bool IsPointerOverHUD() const;
    /** Kit launcher (Private/Mobile/ACEMobileLauncher.cpp): shown before login in place of the retail lobby. */
    bool WantsLauncher() const;
    /** Esc / Android Back inside character creation: back to the character list. True = handled. */
    bool LeaveCreator();
    /** Creator: over-allocation on or off (remembered); off brings the choices back within the limits. */
    void ToggleOverallocation();
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void ReleaseSlateResources(bool Children) override;
    virtual void NativeDestruct() override;
    UPROPERTY(Transient) TObjectPtr<UACEVRMenu> Menu;
    UPROPERTY(Transient) TObjectPtr<AACEPlayerController> PC;
    UPROPERTY(Transient) TObjectPtr<UACEClientSubsystem> Client;
    UPROPERTY(Transient) TObjectPtr<UACEMobileSettings> Settings;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> WheelIcons;
    UPROPERTY(Transient) TMap<FName,FACEMobileActionVisual> ActionVisuals;
    UPROPERTY(Transient) TMap<uint32,TObjectPtr<UTexture2D>> VitalTextures;
    FVector2D ViewSize={960,540};
    TArray<FACETouchControl> Layout;
    FName Panel;
    bool bEditing=false,bWheel=false;
    int32 SelectedControl=INDEX_NONE,SelectedSpell=0,WheelPage=0;
private:
    friend class FACEMobileTouchTest;
    friend class FACEMobilePersistenceTest;
    friend class FACEMobileDesktopLayoutTest;
    // Last fitted/committed layout, used to distinguish edits from temporary
    // relocation or hidden overflow on a different screen or around HUD panels.
    TArray<FACETouchControl> FittedLayout;
    struct FFinger {FName Action;int32 Control=INDEX_NONE,Slot=INDEX_NONE;FVector2D Start=FVector2D::ZeroVector,Point=FVector2D::ZeroVector,Absolute=FVector2D::ZeroVector;double StartTime=0;bool Moved=false;uint8 LookAxis=0;}; // LookAxis: 0 undecided, 1 free, 2 sideways only, 3 up/down only
    TMap<int32,FFinger> Fingers;
    FVector2D LookDelta=FVector2D::ZeroVector;
    // Floating joystick auto-run: hold the stick at its top rim for one second.
    bool bAutoRunLocked=false;
    double AutoRunHoldStart=0;
    // Tap feedback, double tap (use object / reset camera) and chat line fade.
    FVector2D TapRingPoint=FVector2D::ZeroVector,LastTapPoint=FVector2D::ZeroVector;
    double TapRingTime=-100,LastTapTime=-100,LastChatTime=-100;
    int32 MoveControlIndex() const;
    TArray<FName> HeaderButtons() const;
    void UpdateGestures();

    // ---- Text: fading feed (top left), pull-down log, speech/tell cards ----
    struct FFeedLine {FString Text;FLinearColor Color=FLinearColor::White;int32 Type=0;double Time=0;uint64 Seq=0;};
    TArray<FFeedLine> Feed;
    uint64 FeedSeq=0;
    // What the open log box already shows, so a new line is appended instead of redrawing 150.
    TWeakPtr<SVerticalBox> LogFilled;int32 LogFilledTab=-1;uint64 LogFilledSeq=0;
    bool bLogOpen=false,bLogDirty=true;
    int32 LogTab=0; // 0 all, 1 combat, 2 chat, 3 system
    int32 UnreadTells=0;
    TSharedPtr<SBox> LogHost;
    TSharedPtr<SVerticalBox> LogLines;
    TSharedPtr<SScrollBox> LogScroll;
    TSharedPtr<SEditableTextBox> LogEntry;
    FString LogDraft;
    struct FCard {FString Sender,Text;FLinearColor Color=FLinearColor::White;double Until=0;};
    TArray<FCard> Cards;
    TSharedPtr<SBox> CardHost;
    FString CardShown;
    FVector2D LayoutShown=FVector2D::ZeroVector;
    void SetLogOpen(bool Open);
    void RebuildLog();
    void RefreshLogLines();
    void RefreshCards();
    void SendLogEntry();
    static int32 FeedGroup(int32 Type);
    FString FormatChat(const FString& Text,const FString& Sender,int32 Type) const;
    FSlateRect FeedRect() const;
    float FeedWidth() const;
    float JoystickTop() const;

    // ---- Radar (top right) and target bar ----
    mutable TArray<TPair<int32,FVector2D>> RadarBlips;
    double RadarExpandedUntil=0;
    FVector2D RadarCenter() const;
    float RadarRadius() const;
    FSlateRect TargetBarRect() const;
    int32 RadarBlipAt(FVector2D Point) const;
    FString UseLabel() const;
    /** Mode filter plus per-mode rules (no attack height in magic mode). */
    bool IsControlShown(const FACETouchControl& Control) const;

    // ---- Combat (Phase 5) ----
    int32 AttackPressMode=0; // combat mode when Attack was pressed; 0 = none
    double AttackPressTime=0;
    void AttackPress();
    void AttackRelease();
    /** Selects the nearest hostile creature when the selection is not a combat target. */
    bool EnsureCombatTarget();
    // Magic mode: a row of five spells from the active spell bar (bottom centre).
    int32 SpellRowPage=0;
    TArray<int32> SpellRow() const;
    FSlateRect SpellRowRect(int32 Index) const;
    int32 SpellRowAt(FVector2D Point) const;
    void CastSpell(int32 SpellId);
    UPROPERTY(Transient) TMap<int32,TObjectPtr<UTexture2D>> SpellIcons;
    UTexture2D* SpellIcon(int32 SpellId);
    // Buffs: Buff all / Refresh cast a spell bar in order with normal casting.
    TArray<int32> BuffQueue;
    int32 BuffTotal=0;
    double NextBuffAt=0;
    FDelegateHandle UseDoneHandle;
    void StartBuffs(bool bOnlyExpiring);
    void StopBuffs(const TCHAR* Reason);
    void UpdateBuffs(bool bMoving);
    /** Seconds left of the active enchantment in this spell's category; <0 = none, 1e9 = permanent. */
    double BuffRemaining(int32 SpellId) const;
    /** Up to six active buffs, soonest to expire first: spell id and seconds left. */
    TArray<TPair<int32,double>> BuffStrip() const;
    bool HasExpiringBuff() const;
    // Low health: red screen edge and a Heal button that uses a healing kit.
    bool IsLowHealth() const;
    void UseHealingKit();
    FSlateRect HealChipRect() const;
    FSlateRect BuffChipRect() const;
    // Loot: Take all moves the open container's items into the main pack, one at a time.
    TArray<int32> LootQueue;
    double NextLootAt=0;
    void LocalLine(const FString& Text);

    // ---- Reconnect after the app was in the background (Phase 8) ----
    FACELoginCredentials ResumeCreds;
    FString ResumeCharacter;
    bool bResumeWanted=false;
    int32 ResumeStage=0; // 0 idle, 1 check, 2 log in, 3 wait for characters, 4 entering world
    int32 ResumeAttempts=0;
    double ResumeAt=0,ForegroundAt=0,BackgroundAt=0;
    FString ResumeStatus;
    FDelegateHandle ForegroundHandle,BackgroundResumeHandle;
    void OnEnterBackground();
    void OnEnterForeground();
    void UpdateResume();
    void RetryResume(const TCHAR* Why);

    // ---- Hotkeys (Phase 7): five slots, sets per activity ----
    int32 AssignSlot=INDEX_NONE;
    void RunHotkey(int32 Slot);
    void AssignHotkey(int32 Slot,const FString& Binding);
    FString HotkeyLabel(const FString& Binding) const;
    void BuildAssignPage(TSharedRef<SVerticalBox> Body);

    // ---- Chat phrases and command search (Phase 7) ----
    bool bPhrasesOpen=false;
    static bool LogTabMatches(int32 Tab,int32 Type);
    FString SearchQuery;
    TSharedPtr<SVerticalBox> SearchResults;
    void BuildSearchPage(TSharedRef<SVerticalBox> Body);
    void RefreshSearchResults();
    void RunChatCommand(const FString& Command);

    // ---- Item card compare (Phase 6) ----
    int32 CompareItem=0;
    TMap<int32,FACEAppraisalInfo> Appraisals;
    UFUNCTION() void AppraisalReceived(const FACEAppraisalInfo& Info);
    void BuildComparePage(TSharedRef<SVerticalBox> Body);

    // ---- Mac interface state ----
    FVector2D DesktopHover=FVector2D(-1,-1);
    double DesktopHoverSince=0;
    mutable FName DesktopHoverName;
    FName DesktopPressName;
    int32 DesktopPressSlot=INDEX_NONE;
    FKey DesktopPressButton;
    TSharedPtr<SBox> MenuHost;          // context menu popover
    bool bMenuOpen=false;
    FVector2D PanelBuiltSize=FVector2D::ZeroVector,PanelBuiltScreen=FVector2D::ZeroVector; // sizes the open window was laid out for
    float DesktopWindowLeft=0; // left edge of the open game window in HUD units (0: none or a centred dialog)
    int32 DesktopPaint(const FGeometry& G,FSlateWindowElementList& Out,int32 Layer) const;
    /** HUD element under a point: "Vitals", "Target", "TargetPrev", "TargetNext", "Radar", "Tool"(slot),
     *  "Slot"(slot), "Stance", "Height"(slot), "Attack", "Buff"(slot), "Heal". */
    FName DesktopHitAt(FVector2D Point,int32& OutSlot) const;
    TArray<FName> DesktopToolbar() const;
    FSlateRect DesktopToolRect(int32 Index) const;
    FSlateRect DesktopVitalsRect() const;
    FSlateRect DesktopTargetRect() const;
    FVector2D DesktopRadarCenter() const;
    float DesktopRadarRadius() const;
    int32 DesktopSlotCount() const;
    FSlateRect DesktopSlotRect(int32 Index) const;
    FSlateRect DesktopStanceRect() const;
    FSlateRect DesktopAttackRect() const;
    FSlateRect DesktopHeightRect(int32 Index) const;
    FSlateRect DesktopBuffRect(int32 Index) const;
    FSlateRect DesktopChatRect() const;
    FSlateRect DesktopPromptRect() const;
    FString DesktopSlotKey(int32 Index) const;
    FString DesktopHelp(FName Name,int32 Slot) const;
    void DesktopClick(FName Name,int32 Slot);
    void DesktopContext(FName Name,int32 Slot,FVector2D Point);
    void ShowContextMenu(FVector2D Point,const FString& Title,const TArray<struct ACEMobileKit::FMenuAction>& Actions);
    void CloseContextMenu();
    /** Game window (sidebar + page) or a centred dialog, in place of the iPhone sheets. */
    void ShowDesktopSheet(const FString& Title,const FString& Subtitle,TSharedRef<SWidget> Body,TFunction<void()> OnClose,TSharedPtr<SWidget> Accessory,bool bWide,bool bModal,bool bAlert,bool bScroll,bool bForm);
    TSharedRef<SWidget> DesktopSidebar();
    void FocusChat(const FString& Prefix);
    void RebuildDesktopLog();
    FString BindingLabelForChat() const;
    /** Mac pages: game menu, keyboard shortcuts, interface settings. Null for other pages. */
    TSharedPtr<SWidget> BuildDesktopPage(FName Page,FString& Subtitle,TSharedPtr<SWidget>& Accessory);

    // ---- Launcher (ACEMobileLauncher.cpp) and character creator (ACEMobileCreator.cpp) ----
    static bool IsLauncherPage(FName Page);
    TSharedPtr<SWidget> BuildLauncherPage(FName Page,FString& Subtitle,TSharedPtr<SWidget>& Accessory);
    uint64 RefreshKeyLauncher(FName Page) const;
    void UpdateLauncher();
    void LauncherPlay();
    /** Backdrop (retail art tinted for the world) with the crest beside a centred card. */
    void ShowLauncherScreen(const FString& Title,const FString& Subtitle,TSharedRef<SWidget> Body,TSharedPtr<SWidget> Accessory);
    class UACELoginWidget* Lobby() const;
    FString LauncherEditId;           // account or world being edited ("" = new)
    FString LauncherStatusShown;
    TSharedPtr<SWidget> BuildCreatorPage(FString& Subtitle,TSharedPtr<SWidget>& Accessory);
    void ShowCreatorScreen(const FString& Title,const FString& Subtitle,TSharedRef<SWidget> Body,TSharedPtr<SWidget> Accessory);
    TSharedRef<SWidget> CreatorStep();
    TSharedRef<SWidget> CharacterPreview(FVector2D Size);
    void RotatePreview(float Degrees);
    /** Re-applies the creation selection to the preview (live while a shade slider moves). */
    void ApplyPreviewAppearance();
    bool bPreviewFace=false;          // preview framing: head and shoulders
    double LastPreviewApply=0;

    // ---- Mac preview harness (development builds only; see Build/iOS/preview_mac.sh) ----
    int32 PreviewStage=0;
    double PreviewAt=0;
    void UpdatePreview();

    // ---- Kit sheets (iOS-style pages; Private/Mobile/ACEMobileSheets.cpp) ----
    int32 CharacterTab=0;         // Character sheet: 0 attributes, 1 vitals, 2 skills
    bool bKitWide=false;          // set by BuildKitPage: wide sheet (inventory)
    int32 InvPack=0,InvItem=0;    // inventory sheet: open pack (0 = main) and selected item
    // Choosing an item (or its appraisal arriving) swaps only the card on the left; rebuilding
    // the whole window for that made it flash. A full rebuild happens when the packs change.
    TSharedPtr<class SBox> InvCardHost;
    uint32 InvLayoutKey=0;
    uint32 InventoryLayoutKey() const;
    /** What the Character and Loot pages show, so an unrelated item update (a mana tick) doesn't rebuild them. */
    uint32 CharacterKey() const;
    uint32 LootKey() const;
    static uint32 ItemLookKey(const FACEWorldObject& O);
    TSharedRef<SWidget> BuildInventoryCard();
    void RefreshInventoryCard();
    static bool IsFocus(const FACEWorldObject& O);
    uint64 KitRefreshKey=0;       // rebuild kit sheets when inventory or XP changes
    TSharedRef<SWidget> ItemCard(const FACEWorldObject& Item);
    /** Builds a page with ACEMobileKit; null = the page still uses the older layout. */
    TSharedPtr<SWidget> BuildKitPage(FName Page,FString& Subtitle,TSharedPtr<SWidget>& Accessory);
    UTexture2D* DatIcon(uint32 ResourceId) const;
    /** Spellbook, Buffs, settings, Actions, Cheats, alerts (Private/Mobile/ACEMobileSheets2.cpp). */
    TSharedPtr<SWidget> BuildKitPage2(FName Page,FString& Subtitle,TSharedPtr<SWidget>& Accessory);
    // ---- Map (Private/Mobile/ACEMobilePagesMap.cpp; Docs/MAPS.md) ----
    TSharedPtr<SWidget> BuildMapPage(FString& Subtitle,TSharedPtr<SWidget>& Accessory);
    void FillMapResults();
    TSharedPtr<SACEMap> MapView;          // kept across rebuilds so pan, zoom and selection stay
    TSharedPtr<SVerticalBox> MapResults;  // search results, refilled while typing (no rebuild)
    FString MapSearch,MapPinName;
    bool bMapNaming=false;                // naming a new pin in the selection card
    bool bKitNoScroll=false;              // set by BuildKitPage: the page fills the sheet (map)
    // Native iOS-style pages that replace the VR menu, one file per group
    // (Private/Mobile/ACEMobilePages*.cpp). Each returns null (or 0) for pages it doesn't own.
    TSharedPtr<SWidget> BuildPagesInspect(FName Page,FString& Subtitle,TSharedPtr<SWidget>& Accessory);   // Inspect, Give
    TSharedPtr<SWidget> BuildPagesTrade(FName Page,FString& Subtitle,TSharedPtr<SWidget>& Accessory);     // Vendor, Trade, Salvage
    TSharedPtr<SWidget> BuildPagesSocial(FName Page,FString& Subtitle,TSharedPtr<SWidget>& Accessory);    // Fellowship, Allegiance
    TSharedPtr<SWidget> BuildPagesSettings(FName Page,FString& Subtitle,TSharedPtr<SWidget>& Accessory);  // Options, Touch settings, Hotbars, Rebind, Resize, Book, Search, Assign hotkey, Compare
    /** Live data behind an open page: when the key changes, the page is rebuilt. */
    uint64 RefreshKeyInspect(FName Page) const;
    uint64 RefreshKeyTrade(FName Page) const;
    uint64 RefreshKeySocial(FName Page) const;
    uint64 RefreshKeySettings(FName Page) const;
    /** Per-page UI state for the native pages (selection, tab, typed text, ...). */
    TMap<FName,int32> PageInts;
    TMap<FName,FString> PageText;
    FString BookQuery;
    int32 BookSchool=0,BookLevel=0,BookSpell=0;
    TSharedPtr<SVerticalBox> BookResults;
    void RefreshBookResults();
    /** Logs memory every 10 s and trims DAT caches when iOS headroom gets low. */
    void MonitorMemory();
    double NextMemoryCheck=0,NextMemoryLog=0,LastMemoryTrim=-100;
    TSharedPtr<SBox> PanelHost;
    TSharedPtr<SOverlay> RootFrame;   // full screen; the HUD inside it is padded by the safe area
    // Navigation stack of the open sheet (Settings-style push / pop with a Back button).
    TArray<FName> PanelStack;
    int32 PendingSheetMotion=0;       // next BuildPanel: 2 present, 1 push, -1 pop, 0 none (a refresh)
    TSharedPtr<SWidget> SheetSlide;   // the open side sheet, for the dismiss animation
    TWeakPtr<SScrollBox> SheetScroll; // its scroll box, so live refreshes keep the position
    FName SheetScrollPage;
    double PanelCloseAt=0;            // when the dismiss animation ends
    void Back();
    /** Places a sheet: side sheet at the right edge (regular or wide), or a centred alert. */
    void ShowSheet(const FString& Title,const FString& Subtitle,TSharedRef<SWidget> Body,TFunction<void()> OnClose,TSharedPtr<SWidget> Accessory,bool bWide,bool bModal,bool bAlert,bool bScroll,bool bForm=false);
    TSharedPtr<SBox> PluginRailHost;
    TSharedPtr<SBox> HUDHost;
    TArray<FString> HUDPluginIds;
    FString HUDSignature;
    float ControlsTop=100;
    void RefreshHUDPanels();
    bool WantsHUDPlugin(const FString& Id) const;
    void SetPinnedChat(bool Pinned);
    TSharedRef<SWidget> MakePinnedChat();
    void FitControls();
    TArray<FString> RailPluginIds;
    FVector2D RailSize=FVector2D::ZeroVector;
    void RefreshPluginRail();
    TSharedPtr<SEditableTextBox> ChatEntry;
    TSharedPtr<SVerticalBox> ChatLines;
    TSharedPtr<SScrollBox> ChatScroll;
    TSharedPtr<SVerticalBox> PinnedChatLines;
    TSharedPtr<SScrollBox> PinnedChatScroll;
    TSharedPtr<SEditableTextBox> PinnedChatEntry;
    FString PinnedChatDraft;
    void SendPinnedChat();
    bool bChatDirty=true;
    bool bBookDirty=false;
    FString ConfirmationText;
    uint64 ConfirmationPopupId=0;
    UFUNCTION() void BookChanged();
    void ResolveConfirmation(bool Accept);
    UFUNCTION() void ChatReceived(const FString& Text,const FString& Sender,int32 Type);
    void RefreshChat();
    TArray<int32> WheelSpells;
    int32 LastVendor=0,LastContainer=0,LastTrade=0;
    int32 LastSession=-1,LastRosterSize=0;
    FDelegateHandle BackgroundHandle,DeactivateHandle;
    FDelegateHandle CharacterCreatedHandle;
    TUniquePtr<FACECharacterCreation> Creation;
    FString CreationMessage;
    int32 CreationTab=0;
    double LastCreationCapture=0;
    float CreationYaw=180.f;
    void BuildCharacterCreation(TSharedRef<SVerticalBox> Body);
    void StartCharacterCreation();
    TSharedRef<SWidget> CharacterPreview();
    void ReleaseCharacterPreview();
    UPROPERTY(Transient) TObjectPtr<AActor> CreationActor;
    UPROPERTY(Transient) TObjectPtr<USceneCaptureComponent2D> CreationCapture;
    UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> CreationTarget;
    UPROPERTY(Transient) TObjectPtr<UACECaptureImage> CreationImage;
    void BuildPanel();
    void RefreshWheel();
    void RefreshPresentation();
    double NextPresentationRefresh=0;
    TSharedRef<SWidget> MenuTile(FName Page,TFunction<void()> Click);
    void SaveLayout();
    void Rebind(FName Action);
    FName HeaderAt(FVector2D Point) const;
    // HUD geometry (logical units; 540 = safe-area height). Everything starts 24 units
    // below the top edge so a swipe there doesn't pull down Notification Center.
    static constexpr float HudTop=24.f,HeaderSize=52.f,HeaderPitch=62.f,TargetArrowWidth=48.f;
    // Animations drawn by Paint: a new target slides in; the hotbar slides between pages.
    mutable int32 AnimTargetGuid=0;
    mutable double AnimTargetAt=-100;
    // Mac HUD: where the last paint put the target's [ ] and the context prompt (hit testing).
    mutable FSlateRect DesktopTargetPrevRect,DesktopTargetNextRect,DesktopPromptHit;
    mutable FString DesktopPromptText;
    // Frame rate readout (Video → Frame rate counter, or /fps): counted over half-second windows.
    mutable double FpsWindowStart=-1;
    mutable uint64 FpsFrameStart=0;
    mutable FString FpsText,FpsSplitText;
    float AnimTargetDir=1.f;
    double HotkeyPagedAt=-100;
    float HotkeyPageDir=1.f;
};
