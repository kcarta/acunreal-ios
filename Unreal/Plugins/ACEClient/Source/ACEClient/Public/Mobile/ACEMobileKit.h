#pragma once
#include "CoreMinimal.h"
#include "Widgets/SWidget.h"
#include "Styling/SlateColor.h"
#include "Fonts/SlateFontInfo.h"

class UTexture2D;
class SWrapBox;
class STextBlock;

/**
 * Visual system ("codex", Docs/macOS/DESIGN.md): ink ground, parchment text, AC gold for
 * ornament, portal violet for anything you can press; serif names and numbers, small-caps labels.
 * Earlier notes: iPhone touch UI kit: iOS-style structure (materials, sheets, grouped lists,
 * segmented controls, steppers, context menus, haptics) with AC art for item and
 * spell icons and a gold accent. All sizes are in the touch HUD's logical units
 * (540 high). Design: Docs/iOS/DESIGN.md; review: Unreal/Docs/IOS_PORT_REVIEW.md ("Touch interface").
 */
namespace ACEMobileKit
{
    // ---- Tokens ----
    namespace Color
    {
        ACECLIENT_API FLinearColor Ink();            // #07090F ground
        ACECLIENT_API FLinearColor Parchment();      // #EDE4CF text
        ACECLIENT_API FLinearColor Gold();           // #C9A24A ornament only: hairlines, diamonds
        ACECLIENT_API FLinearColor Primary();        // #6F5BEA violet fill of the primary button
        ACECLIENT_API FLinearColor Material();       // dark translucent panel fill
        ACECLIENT_API FLinearColor MaterialThick();  // sheets
        ACECLIENT_API FLinearColor Card();           // opaque grouped-list card
        ACECLIENT_API FLinearColor OnAccent();       // text on a gold fill
        ACECLIENT_API FLinearColor Stroke();         // hairline around materials
        ACECLIENT_API FLinearColor Separator();
        ACECLIENT_API FLinearColor Fill();           // controls on a material
        ACECLIENT_API FLinearColor FillPressed();
        ACECLIENT_API FLinearColor FillHover();      // Mac: filled control under the pointer
        ACECLIENT_API FLinearColor Hover();          // Mac: borderless control under the pointer
        ACECLIENT_API FLinearColor Label();
        ACECLIENT_API FLinearColor Secondary();
        ACECLIENT_API FLinearColor Tertiary();       // footnotes and section headers (still bright)
        ACECLIENT_API FLinearColor Disabled();       // disabled controls only, never text you need to read
        ACECLIENT_API FLinearColor Accent();         // AC gold
        ACECLIENT_API FLinearColor AccentFill();
        ACECLIENT_API FLinearColor Danger();
        ACECLIENT_API FLinearColor Success();
        ACECLIENT_API FLinearColor Warning();
        ACECLIENT_API FLinearColor Dim();            // backdrop behind modal menus
        // iOS system hues for icon tiles and status.
        ACECLIENT_API FLinearColor Blue();
        ACECLIENT_API FLinearColor Purple();
        ACECLIENT_API FLinearColor Teal();
        ACECLIENT_API FLinearColor Indigo();
        ACECLIENT_API FLinearColor Pink();
        ACECLIENT_API FLinearColor Brown();
        ACECLIENT_API FLinearColor Gray();
        ACECLIENT_API FLinearColor Yellow();
    }
    namespace Font
    {
        /** Cormorant Garamond: 0 Medium, 1 SemiBold, 2 Bold, 3 Medium Italic. */
        ACECLIENT_API FSlateFontInfo Serif(int32 Face, float Size);
        ACECLIENT_API FSlateFontInfo Italic(float Size);
        /** Small capitals (bold, tracked); pass upper-case text, or use CapsText(). */
        ACECLIENT_API FSlateFontInfo Caps(float Size);
        ACECLIENT_API FSlateFontInfo LargeTitle();
        ACECLIENT_API FSlateFontInfo Title();
        ACECLIENT_API FSlateFontInfo Headline();
        ACECLIENT_API FSlateFontInfo Body();
        ACECLIENT_API FSlateFontInfo Callout();
        ACECLIENT_API FSlateFontInfo Subhead();
        ACECLIENT_API FSlateFontInfo Footnote();
        ACECLIENT_API FSlateFontInfo SectionHeader();
        ACECLIENT_API FSlateFontInfo Caption();
    }
    constexpr float RowHeight = 60.f;      // Apple's 44 pt minimum touch target (1 pt = 1.37 units)
    constexpr float ControlRadius = 2.f;
    constexpr float CardRadius = 2.f;
    constexpr float SheetRadius = 0.f;

    // ---- Feedback ----
    enum class EHaptic : uint8 { Light, Medium, Heavy, Selection, Success, Warning, Error };
    /** iPhone Taptic Engine; no-op elsewhere. */
    ACECLIENT_API void Haptic(EHaptic Kind);

    // ---- Building blocks ----
    /** Rounded translucent panel ("material"), optionally with real background blur. */
    ACECLIENT_API TSharedRef<SWidget> Material(TSharedRef<SWidget> Content, float Radius = CardRadius,
        FMargin Padding = FMargin(12), bool bBlur = false, FLinearColor Fill = FLinearColor::Transparent);
    /** ⌘ ⌥ ⌃ ⇧ as words (Cmd-W, Ctrl-Cmd-S): the bundled fonts have no glyphs for them. */
    ACECLIENT_API FString KeyGlyphs(const FString& Value);
    /** Mac: "tap" and "long-press" in page text become "click" and "right-click" (and keys as above). */
    ACECLIENT_API FString PointerWording(const FString& Value);
    ACECLIENT_API TSharedRef<SWidget> Text(const FString& Value, const FSlateFontInfo& Font, FLinearColor Color, bool bWrap = false);
    /**
     * Steady layout (Docs/macOS/DESIGN.md): Slate lays a new wrap box out at 100 px and a new
     * wrapped paragraph as one long line until it has been drawn once, so every rebuilt panel
     * jumped for a frame. These remember the width they last had (per Id, or per text for a
     * paragraph without a Group) and start there.
     */
    ACECLIENT_API TSharedRef<SWrapBox> WrapBox(FName Id);
    ACECLIENT_API TSharedRef<STextBlock> WrapText(const FString& Value, const FSlateFontInfo& Font, FLinearColor Color, FName Group = NAME_None);
    /** A label in small capitals. */
    ACECLIENT_API TSharedRef<SWidget> CapsText(const FString& Value, FLinearColor Color, float Size = 11.f);
    /** The codex marker: a square turned 45 degrees. */
    ACECLIENT_API TSharedRef<SWidget> Diamond(float Size, FLinearColor Color);
    ACECLIENT_API TSharedRef<SWidget> Hairline(FLinearColor Color, float Thickness = 1.f, bool bVertical = false);
    /** Scroll box style whose edges fade into ink when there is more to scroll (no hard cut). */
    ACECLIENT_API const struct FScrollBoxStyle& FadeScrollStyle();
    /** Gold rule, diamond, short rule (under titles). */
    ACECLIENT_API TSharedRef<SWidget> Ornament(float Width = 160.f);
    /** Texture icon (DAT item / spell art) with an optional rounded tile behind it. */
    ACECLIENT_API TSharedRef<SWidget> Icon(UTexture2D* Texture, float Size, bool bTile = true);

    /** Pressable surface: tap, long-press (0.45 s, with a haptic), pressed highlight. */
    ACECLIENT_API TSharedRef<SWidget> Pressable(TSharedRef<SWidget> Content, TFunction<void()> OnTap,
        TFunction<void()> OnLongPress = nullptr, float Radius = ControlRadius, bool bFilled = true);

    enum class EButton : uint8 { Primary, Secondary, Plain, Destructive };
    ACECLIENT_API TSharedRef<SWidget> Button(const FString& Label, TFunction<void()> OnTap,
        EButton Style = EButton::Secondary, bool bEnabled = true, float Height = RowHeight);
    /** Small rounded filter / tag button. */
    ACECLIENT_API TSharedRef<SWidget> Chip(const FString& Label, bool bSelected, TFunction<void()> OnTap);
    ACECLIENT_API TSharedRef<SWidget> Segmented(const TArray<FString>& Items, int32 Selected, TFunction<void(int32)> OnSelect);
    /** iOS switch (70x42, gold when on) with a 60-unit touch area. */
    ACECLIENT_API TSharedRef<SWidget> Switch(bool bOn, TFunction<void()> OnToggle, bool bEnabled = true);
    /** Slider with a 38-unit thumb. */
    ACECLIENT_API TSharedRef<SWidget> Slider(float Value, TFunction<void(float)> OnChanged);
    /** Slider bound to live data (other code may move it); OnEnd runs when a drag ends.
     *  Steps > 0 makes arrow keys move 1/Steps. */
    ACECLIENT_API TSharedRef<SWidget> SliderBound(TAttribute<float> Value, TFunction<void(float)> OnChanged, TFunction<void()> OnEnd = nullptr, int32 Steps = 0);
    /** 12345 -> "12k", 2500000 -> "2.5m". */
    ACECLIENT_API FString Short(int64 Value);
    /** iOS stepper: value label with - and + buttons (+ long-press for big steps). */
    ACECLIENT_API TSharedRef<SWidget> Stepper(const FString& Value, TFunction<void()> OnMinus, TFunction<void()> OnPlus,
        bool bCanMinus, bool bCanPlus, TFunction<void()> OnPlusLong = nullptr);

    /** Grouped list row: icon, title, subtitle, trailing value, chevron. */
    struct FRow
    {
        UTexture2D* Icon = nullptr;
        UTexture2D* IconBackground = nullptr;  // DAT item underlay drawn behind Icon
        FLinearColor IconEdge = FLinearColor::Transparent;
        FLinearColor IconTint = FLinearColor::Transparent;  // Settings-style coloured tile behind Icon
        FString Title, Subtitle, Trailing;
        FLinearColor TrailingColor = FLinearColor::Transparent; // Transparent = secondary label
        FLinearColor TitleColor = FLinearColor::Transparent;    // Transparent = label
        bool bChevron = false;
        bool bSelected = false;
        TSharedPtr<SWidget> Accessory;   // replaces Trailing (e.g. a stepper or button)
        TFunction<void()> OnTap;
        TFunction<void()> OnLongPress;
    };
    ACECLIENT_API TSharedRef<SWidget> Row(const FRow& Row);
    /** Inset grouped section: header, rounded group of rows with separators, footer. */
    ACECLIENT_API TSharedRef<SWidget> Section(const FString& Header, const TArray<TSharedRef<SWidget>>& Rows, const FString& Footer = FString());

    /** Square icon cell for item / spell grids (badge = stack size, ring = selected; the ring
     *  follows a bound selection, so a grid can change selection without being rebuilt). */
    ACECLIENT_API TSharedRef<SWidget> GridCell(UTexture2D* Background, UTexture2D* Icon, const FString& Badge,
        TAttribute<bool> bSelected, float Size, TFunction<void()> OnTap, TFunction<void()> OnLongPress = nullptr,
        FLinearColor Edge = FLinearColor::Transparent);

    /** Side-sheet chrome: left-edge handle (drag right to dismiss), large title, optional
     *  subtitle, close button, scrolling body. SafeInsets keep content clear of the right
     *  and bottom screen insets when the sheet runs to the screen edge. */
    ACECLIENT_API TSharedRef<SWidget> Sheet(const FString& Title, const FString& Subtitle, TSharedRef<SWidget> Body,
        TFunction<void()> OnClose, TSharedPtr<SWidget> HeaderAccessory = nullptr, bool bScroll = true, FMargin SafeInsets = FMargin(0),
        const FString& BackLabel = FString(), TFunction<void()> OnBack = nullptr, int32 BodyMotion = 0,
        TSharedPtr<class SScrollBox>* OutScroll = nullptr);

    /** Frame for a side sheet that bleeds to the right, top and bottom edges. */
    ACECLIENT_API TSharedRef<SWidget> SideSheet(TSharedRef<SWidget> Content, TSharedPtr<SWidget>* OutSlide = nullptr, bool bPresent = false);
    /** Slides a sheet made by SideSheet back out to the right. */
    ACECLIENT_API void DismissSideSheet(const TSharedPtr<SWidget>& Slide);

    /** Rounded text field on a fill (iOS search-field style); bSecret masks a password. */
    ACECLIENT_API TSharedRef<SWidget> TextField(const FString& Value, const FString& Hint, TFunction<void(const FString&)> OnChanged,
        TFunction<void()> OnCommit = nullptr, bool bSecret = false, float Height = 44.f);
    /** Mac: a borderless round toolbar / title-bar button with a glyph and a help tag. */
    ACECLIENT_API TSharedRef<SWidget> ToolButton(const FString& Glyph, const FString& Help, TFunction<void()> OnClick, float Size = 44.f, bool bSelected = false);
    /** Mac: the window's close button, an x in its top-right corner (help tag: "Close  Esc"). */
    ACECLIENT_API TSharedRef<SWidget> CloseButton(TFunction<void()> OnClick);
    /** "‹ Inventory": a back link naming where it goes, above the title it leaves. */
    ACECLIENT_API TSharedRef<SWidget> BackLink(const FString& To, TFunction<void()> OnClick, const FString& Help = FString());

    /** Context menu action list (shown in a modal popover by the HUD). */
    struct FMenuAction { FString Label; FString Icon; bool bDestructive = false; TFunction<void()> Run; };
    ACECLIENT_API TSharedRef<SWidget> MenuList(const FString& Title, const TArray<FMenuAction>& Actions);
}
