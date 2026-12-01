#pragma once
#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "ACEMobileSettings.generated.h"

USTRUCT()
struct FACETouchControl
{
    GENERATED_BODY()
    UPROPERTY(Config) FName Id;
    UPROPERTY(Config) FName Action;
    UPROPERTY(Config) FVector2D Position = FVector2D(.5,.5);
    UPROPERTY(Config) float Size = 64;
    UPROPERTY(Config) bool bVisible = true;
    /** 0 = always, 1 = explore (peace) only, 2 = combat only. */
    UPROPERTY(Config) uint8 Mode = 0;
};

/** Five hotkey slots per set. A slot is "Action:<name>", "Spell:<id>", "Item:<guid>",
 *  "Panel:<page>" or "Cmd:<chat command>"; empty = unassigned. */
USTRUCT()
struct FACEHotkeySet
{
    GENERATED_BODY()
    UPROPERTY(Config) FString Name;
    UPROPERTY(Config) TArray<FString> Slots;
};

/** Phone configuration is deliberately separate from desktop and Quest settings. */
UCLASS(Config=ACEMobile)
class ACECLIENT_API UACEMobileSettings : public UObject
{
    GENERATED_BODY()
public:
    UPROPERTY(Config) bool bEnabled = false;
    UPROPERTY(Config) TArray<FACETouchControl> Controls;
    UPROPERTY(Config) float LookSensitivity = .22f;
    UPROPERTY(Config) float ControlOpacity = .8f;
    UPROPERTY(Config) bool bLeftHanded = false;
    UPROPERTY(Config) bool bPinnedChat = false;
    UPROPERTY(Config) TArray<FString> HiddenHUDPlugins;
    UPROPERTY(Config) TArray<FString> ExtraHUDPlugins;
    /** Saved layouts older than this are replaced by the current default layout. */
    UPROPERTY(Config) int32 LayoutVersion = 0;
    /** Last character entered on this phone, for "Continue as ..." on the character list. */
    UPROPERTY(Config) FString LastCharacter;
    UPROPERTY(Config) TArray<FACEHotkeySet> HotkeySets;
    UPROPERTY(Config) int32 ActiveHotkeySet = 0;
    /** Saved one-tap chat phrases (text log, Phrases). */
    UPROPERTY(Config) TArray<FString> Phrases;
    /** Mac interface: the kit pages with keyboard, mouse and windows (Docs/macOS/DESIGN.md).
     *  Needs bEnabled too. Config/Mac/MacACEMobile.ini turns both on for Mac builds. */
    UPROPERTY(Config) bool bDesktopUI = false;
    /** Mac interface size: 0.85 small, 1 medium, 1.2 large, 1.4 extra large. */
    UPROPERTY(Config) float InterfaceSize = 1.f;
    /** Mac game window: show the sidebar (Ctrl-Cmd-S). */
    UPROPERTY(Config) bool bSidebar = true;
    /** Character creation: allow spending more attribute points and skill credits than the
     *  heritage gives (needs a server that allows it; ACE: chargen_allow_overallocation). */
    UPROPERTY(Config) bool bChargenOverallocate = false;
    static constexpr int32 HotkeyCount = 5;
    FACEHotkeySet& ActiveHotkeys();
    static constexpr int32 CurrentLayoutVersion = 7;
    void ResetLayout();
    void Sanitize();
    static bool IsEnabled();
    static void ApplyTextureBudget();
    /** iPhone: lowers saved texture/shadow quality that would exceed the app memory limit. */
    static void ApplyMemorySafeQuality();
};

namespace ACEMobile
{
    /** Mac interface (pointer, keyboard, windows) instead of the touch HUD. Never on iPhone;
     *  -ACEMacUI forces it, -ACEClassicUI (retail desktop UI) and -ACEPreviewIOS turn it off. */
    ACECLIENT_API bool IsDesktopUI();
    /** Kit units per point on the Mac at the Medium interface size: the touch kit's 44-unit
     *  targets become 27.5 pt (Apple's 28 pt default click target) and body text about 14 pt. */
    constexpr float DesktopUnitsPerPoint = 1.6f;
    /** Logical size of the Mac HUD: constant physical size (points), not a share of the window.
     *  Local = surface size in Slate units, Absolute = in window pixels, Dpi = window scale. */
    ACECLIENT_API FVector2D DesktopLogicalSize(FVector2D Local, FVector2D Absolute, float Dpi, float InterfaceSize);
    ACECLIENT_API int32 TexturePoolMB(uint64 PhysicalBytes);
    /** Highest texture detail this device can hold. DAT world textures are uncompressed
     *  BGRA8; detail 2+ keeps full-size mips, about 4x detail 1. On iPhone the app is
     *  stopped at about 3.3 GB, and Holtburg at detail 3 exceeded that (2026-11-23). */
    ACECLIENT_API int32 MaxTextureQuality();
    ACECLIENT_API int32 MaxShadowQuality();
    /** No community plugins in the touch HUD: always on iPhone; -ACEPreviewIOS in the Mac preview. */
    ACECLIENT_API bool PluginsHidden();
    struct FButtonContent
    {
        FSlateRect Icon,Label;
        float Radius=12,Border=1.25f,Font=12,Padding=6;
    };
    ACECLIENT_API FButtonContent ButtonContent(FVector2D Size);
    ACECLIENT_API FSlateRect FitImage(FVector2D ImageSize,const FSlateRect& Bounds);
    ACECLIENT_API FSlateRect TurnKeyRect(float Width,int32 Side);
    ACECLIENT_API FSlateRect DPadKeyRect(float Width,FVector2D Direction);
    // Coordinates are in a 540-unit high safe area. Every target remains at
    // least 56 units wide; inventory pages scroll instead of shrinking icons.
    ACECLIENT_API FVector2D LogicalSize(FVector2D Available);
    ACECLIENT_API FSlateRect ControlRect(const FACETouchControl& Control, FVector2D Size);
    ACECLIENT_API bool HitControl(const FACETouchControl& Control, FVector2D Size, FVector2D Point);
    ACECLIENT_API bool CanPlace(const TArray<FACETouchControl>& Controls, int32 Index,
        FVector2D Position, float Diameter, FVector2D Size, float Top=100);
    ACECLIENT_API void FitLayout(TArray<FACETouchControl>& Controls, FVector2D Size, float Top=100);
    ACECLIENT_API FVector2D StickVector(FVector2D Delta, float Radius);
    ACECLIENT_API FVector2D MovementAxes(FVector2D Delta, float Radius);
    /** Floating joystick: up/down = forward/back, left/right = turn, in 8 sectors.
     *  The inner ring walks, the outer ring runs. Returns false inside the dead zone. */
    ACECLIENT_API bool JoystickMovement(FVector2D Delta, float Radius, float& Forward, float& Turn, bool& bRun);
    /** True when the stick is pushed straight up to its rim (auto-run gesture). */
    ACECLIENT_API bool JoystickAtTopRim(FVector2D Delta, float Radius);
    ACECLIENT_API bool ShowsInMode(const FACETouchControl& Control, bool bCombat);
    /** Bottom edge reserved below the controls (logical units). */
    constexpr float BottomMargin = 16.f;
    /** Left edge kept free of controls. The Android plugin rail needed 76; iPhone has no rail. */
    constexpr float LeftMargin = 16.f;
    ACECLIENT_API int32 WheelIndex(FVector2D Delta, int32 Count, float Inner=55, float Outer=230);
    ACECLIENT_API const TArray<FName>& Actions();
    ACECLIENT_API FString ActionLabel(FName Action);
}
