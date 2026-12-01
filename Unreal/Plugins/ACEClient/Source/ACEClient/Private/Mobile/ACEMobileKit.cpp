#include "Mobile/ACEMobileKit.h"
#include "Mobile/ACEMobileSettings.h"
#include "Engine/Texture2D.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SBackgroundBlur.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Input/SEditableTextBox.h"

namespace ACEMobileKit
{
// ---------------------------------------------------------------- tokens
namespace Color
{
// iOS 17/18 dark-mode system colors (sRGB hex; FLinearColor(FColor) converts), with
// AC gold as the app tint. Sheets are the elevated grouped background, cards the
// secondary grouped background, as in Settings.
// Mac interface: dark glass chrome (#1E1E1E) with lighter content wells, white
// hairlines, and labels at 95% / 72% white (bright enough over a game world).
FLinearColor Material(){return ACEMobile::IsDesktopUI()?FLinearColor(FColor(0x1E,0x1E,0x1E,0xE0)):FLinearColor(FColor(0x1C,0x1C,0x1E,0xF2));}
FLinearColor MaterialThick(){return ACEMobile::IsDesktopUI()?FLinearColor(FColor(0x1E,0x1E,0x1E,0xEB)):FLinearColor(FColor(0x1C,0x1C,0x1E,0xF7));}
FLinearColor Card(){return ACEMobile::IsDesktopUI()?FLinearColor(FColor(0x2A,0x2A,0x2C,0xF2)):FLinearColor(FColor(0x2C,0x2C,0x2E));}
FLinearColor Stroke(){return FLinearColor(1,1,1,ACEMobile::IsDesktopUI()?.10f:.08f);}
FLinearColor Separator(){return ACEMobile::IsDesktopUI()?FLinearColor(1,1,1,.10f):FLinearColor(FColor(0x54,0x54,0x58,0x99));}
FLinearColor Fill(){return ACEMobile::IsDesktopUI()?FLinearColor(FColor(0x3A,0x3A,0x3C,0xE6)):FLinearColor(FColor(0x3A,0x3A,0x3C));}
FLinearColor FillPressed(){return ACEMobile::IsDesktopUI()?FLinearColor(FColor(0x2E,0x2E,0x30)):FLinearColor(FColor(0x48,0x48,0x4A));}
FLinearColor FillHover(){return FLinearColor(FColor(0x4A,0x4A,0x4D,0xF0));}
FLinearColor Hover(){return FLinearColor(1,1,1,.07f);}
FLinearColor Label(){return ACEMobile::IsDesktopUI()?FLinearColor(FColor(0xF2,0xF2,0xF2)):FLinearColor(FColor(0xFF,0xFF,0xFF));}
// Readable text is always bright: no grey-on-grey. Secondary and footnote text are
// near-white (over 9:1 on cards); only disabled controls use a mid grey.
FLinearColor Secondary(){return ACEMobile::IsDesktopUI()?FLinearColor(FColor(0xB8,0xB8,0xBA)):FLinearColor(FColor(0xE5,0xE5,0xEA));}
FLinearColor Tertiary(){return ACEMobile::IsDesktopUI()?FLinearColor(FColor(0x9C,0x9C,0xA0)):FLinearColor(FColor(0xC7,0xC7,0xCC));}
FLinearColor Disabled(){return FLinearColor(FColor(0x8E,0x8E,0x93));}
FLinearColor Accent(){return FLinearColor(FColor(0xE8,0xB9,0x3C));}     // AC gold tint
FLinearColor AccentFill(){return FLinearColor(FColor(0xE8,0xB9,0x3C,0x33));}
FLinearColor OnAccent(){return FLinearColor(FColor(0x24,0x1A,0x02));}
FLinearColor Danger(){return FLinearColor(FColor(0xFF,0x45,0x3A));}
FLinearColor Success(){return FLinearColor(FColor(0x30,0xD1,0x58));}
FLinearColor Warning(){return FLinearColor(FColor(0xFF,0x9F,0x0A));}
FLinearColor Dim(){return FLinearColor(0,0,0,.40f);}
FLinearColor Blue(){return FLinearColor(FColor(0x0A,0x84,0xFF));}
FLinearColor Purple(){return FLinearColor(FColor(0xBF,0x5A,0xF2));}
FLinearColor Teal(){return FLinearColor(FColor(0x40,0xC8,0xE0));}
FLinearColor Indigo(){return FLinearColor(FColor(0x5E,0x5C,0xE6));}
FLinearColor Pink(){return FLinearColor(FColor(0xFF,0x37,0x5F));}
FLinearColor Brown(){return FLinearColor(FColor(0xAC,0x8E,0x68));}
FLinearColor Gray(){return FLinearColor(FColor(0x8E,0x8E,0x93));}
FLinearColor Yellow(){return FLinearColor(FColor(0xFF,0xD6,0x0A));}
}
namespace Font
{
// Roboto on a 540-unit-high screen (1 pt = 1.37 units; Slate size N draws about 1.33N units),
// modelled on the iOS scale: body 17 pt, footnote 13 pt.
FSlateFontInfo LargeTitle(){return FCoreStyle::GetDefaultFontStyle("Bold",26);}
FSlateFontInfo Title(){return FCoreStyle::GetDefaultFontStyle("Bold",22);}
FSlateFontInfo Headline(){return FCoreStyle::GetDefaultFontStyle("Bold",17);}
FSlateFontInfo Body(){return FCoreStyle::GetDefaultFontStyle("Regular",17);}
FSlateFontInfo Callout(){return FCoreStyle::GetDefaultFontStyle("Regular",16);}
FSlateFontInfo Subhead(){return FCoreStyle::GetDefaultFontStyle("Regular",15);}
FSlateFontInfo Footnote(){return FCoreStyle::GetDefaultFontStyle("Regular",13);}
FSlateFontInfo SectionHeader(){return FCoreStyle::GetDefaultFontStyle("Bold",13);}
FSlateFontInfo Caption(){return FCoreStyle::GetDefaultFontStyle("Regular",12);}
}

#if !PLATFORM_IOS
void Haptic(EHaptic){} // iOS: Private/IOS/ACEMobileHapticsIOS.mm
#endif

// ---------------------------------------------------------------- widgets
namespace
{
/** Rounded box that owns its brush (Slate brushes must outlive the draw). */
class SKitBox : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SKitBox):_Radius(ACEMobileKit::ControlRadius),_Padding(FMargin(0)),_Corners(FVector4(1,1,1,1)){}
        SLATE_ATTRIBUTE(FLinearColor,Fill)
        SLATE_ATTRIBUTE(FLinearColor,Edge)
        SLATE_ARGUMENT(float,Radius)
        SLATE_ARGUMENT(FMargin,Padding)
        SLATE_ARGUMENT(FVector4,Corners)
        SLATE_DEFAULT_SLOT(FArguments,Content)
    SLATE_END_ARGS()
    void Construct(const FArguments& A)
    {
        Fill=A._Fill;Edge=A._Edge;
        const FVector4 R=A._Corners*A._Radius;
        Brush=FSlateRoundedBoxBrush(FLinearColor::White,R,FLinearColor::White,.75f);
        ChildSlot[SNew(SBorder).BorderImage(&Brush).Padding(A._Padding)
            .BorderBackgroundColor_Lambda([this](){return FSlateColor(Fill.Get(FLinearColor::Transparent));})[A._Content.Widget]];
    }
    int32 OnPaint(const FPaintArgs& Args,const FGeometry& G,const FSlateRect& Cull,FSlateWindowElementList& Out,int32 Layer,const FWidgetStyle& Style,bool bParentEnabled)const override
    {
        // Outline colour follows the attribute (the brush itself is tinted white).
        const_cast<SKitBox*>(this)->Brush.OutlineSettings.Color=Edge.Get(FLinearColor::Transparent);
        return SCompoundWidget::OnPaint(Args,G,Cull,Out,Layer,Style,bParentEnabled);
    }
private:
    FSlateRoundedBoxBrush Brush{FLinearColor::White};
    TAttribute<FLinearColor> Fill,Edge;
};

/** Tap and long-press without capturing the pointer, so parent scroll boxes still pan. */
class SKitPressable : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SKitPressable):_Radius(ACEMobileKit::ControlRadius),_Filled(true),_HitPad(FMargin(0)){}
        SLATE_ARGUMENT(float,Radius)
        SLATE_ARGUMENT(bool,Filled)
        SLATE_ARGUMENT(FMargin,HitPad)   // invisible touch area around the visible box
        SLATE_DEFAULT_SLOT(FArguments,Content)
    SLATE_END_ARGS()
    TFunction<void()> OnTap,OnLongPress;
    void Construct(const FArguments& A)
    {
        SetCanTick(true);
        SetRenderTransformPivot(FVector2D(.5f,.5f));
        bDesktop=ACEMobile::IsDesktopUI();
        if(bDesktop)SetCursor(EMouseCursor::Default);
        const bool Filled=A._Filled;
        ChildSlot[SNew(SBox).Padding(A._HitPad)[SNew(SKitBox).Radius(A._Radius)
            .Fill_Lambda([this,Filled]()
            {
                if(bPressed)return Color::FillPressed();
                // Mac: controls brighten under the pointer (only when they do something).
                if(bDesktop && IsHovered() && (OnTap || OnLongPress))return Filled?Color::FillHover():Color::Hover();
                return Filled?Color::Fill():FLinearColor::Transparent;
            })
            [A._Content.Widget]]];
    }
    void Tick(const FGeometry&,const double Now,const float Delta)override
    {
        // Pressed controls dip slightly, then spring back.
        const float Want=bPressed && !bDesktop?.96f:1.f;
        if(!FMath::IsNearlyEqual(Scale,Want,.001f))
        {Scale=FMath::FInterpTo(Scale,Want,Delta,bPressed?30.f:18.f);SetRenderTransform(FSlateRenderTransform(FScale2D(Scale)));}
        if(!bDesktop && bPressed && !bLongFired && OnLongPress && FPlatformTime::Seconds()-PressTime>=.45)
        {bLongFired=true;bPressed=false;Haptic(EHaptic::Medium);OnLongPress();}
        if(bPressed && FPlatformTime::Seconds()-PressTime>8)bPressed=false; // lost release (a scroll captured it)
    }
    FReply Begin(FVector2D P){bPressed=true;bLongFired=false;Start=P;PressTime=FPlatformTime::Seconds();return FReply::Handled();}
    FReply Move(FVector2D P){if(bPressed && FVector2D::Distance(P,Start)>10)bPressed=false;return FReply::Unhandled();}
    FReply End()
    {
        const bool Tap=bPressed && !bLongFired;bPressed=false;
        if(Tap && OnTap){Haptic(EHaptic::Light);OnTap();}
        return FReply::Handled();
    }
    FReply OnTouchStarted(const FGeometry&,const FPointerEvent& E)override{return Begin(E.GetScreenSpacePosition());}
    FReply OnTouchMoved(const FGeometry&,const FPointerEvent& E)override{return Move(E.GetScreenSpacePosition());}
    FReply OnTouchEnded(const FGeometry&,const FPointerEvent&)override{return End();}
    FReply OnMouseButtonDown(const FGeometry&,const FPointerEvent& E)override
    {
        // Mac: right-click does what a long press does on the iPhone (appraise, assign, actions).
        if(bDesktop && E.GetEffectingButton()==EKeys::RightMouseButton && OnLongPress){bRightDown=true;return FReply::Handled();}
        return E.GetEffectingButton()==EKeys::LeftMouseButton?Begin(E.GetScreenSpacePosition()):FReply::Unhandled();
    }
    FReply OnMouseMove(const FGeometry&,const FPointerEvent& E)override{return Move(E.GetScreenSpacePosition());}
    FReply OnMouseButtonUp(const FGeometry&,const FPointerEvent& E)override
    {
        if(bRightDown && E.GetEffectingButton()==EKeys::RightMouseButton){bRightDown=false;if(OnLongPress)OnLongPress();return FReply::Handled();}
        return E.GetEffectingButton()==EKeys::LeftMouseButton?End():FReply::Unhandled();
    }
    // The base call clears Slate's hovered state; without it the hover fill stays on.
    void OnMouseLeave(const FPointerEvent& E)override{SCompoundWidget::OnMouseLeave(E);bPressed=false;bRightDown=false;}
    bool bPressed=false;
private:
    bool bDesktop=false,bRightDown=false;
    bool bLongFired=false;
    float Scale=1.f;
    FVector2D Start=FVector2D::ZeroVector;
    double PressTime=0;
};

TSharedRef<SWidget> IconImage(UTexture2D* Texture,float Size)
{
    if(!Texture)return SNew(SBox).WidthOverride(Size).HeightOverride(Size);
    TSharedPtr<FSlateBrush> Brush=MakeShared<FSlateBrush>();
    Brush->SetResourceObject(Texture);Brush->ImageSize=FVector2D(Size,Size);
    return SNew(SBox).WidthOverride(Size).HeightOverride(Size)[SNew(SImage).Image_Lambda([Brush](){return Brush.Get();})];
}
}

FString KeyGlyphs(const FString& Value)
{
    // Roboto (and the engine's fallback font) has no ⌘ ⌥ ⌃ glyphs: spell them out.
    if(Value.IsEmpty())return Value;
    static const TPair<TCHAR,const TCHAR*> Mods[]={{TEXT('⌃'),TEXT("Ctrl")},{TEXT('⌥'),TEXT("Option")},{TEXT('⇧'),TEXT("Shift")},{TEXT('⌘'),TEXT("Cmd")}};
    FString Out;Out.Reserve(Value.Len()+8);
    for(int32 I=0;I<Value.Len();++I)
    {
        const TCHAR* Word=nullptr;
        for(const auto& M:Mods)if(Value[I]==M.Key)Word=M.Value;
        if(!Word){Out.AppendChar(Value[I]);continue;}
        Out+=Word;
        // "⌘W" -> "Cmd-W"; a modifier on its own ("⇧" for walk) stays a word.
        if(I+1<Value.Len() && !FChar::IsWhitespace(Value[I+1]))Out.AppendChar(TEXT('-'));
    }
    return Out;
}
FString PointerWording(const FString& Value)
{
    // The iPhone pages say "tap" and "long-press"; on the Mac that is click and right-click.
    if(!ACEMobile::IsDesktopUI() || Value.IsEmpty())return Value;
    static const TPair<const TCHAR*,const TCHAR*> Words[]={
        {TEXT("Long-press"),TEXT("Right-click")},{TEXT("long-press"),TEXT("right-click")},{TEXT("Long press"),TEXT("Right-click")},{TEXT("long press"),TEXT("right-click")},
        {TEXT("Double-tap"),TEXT("Double-click")},{TEXT("double-tap"),TEXT("double-click")},
        {TEXT("Tapping"),TEXT("Clicking")},{TEXT("tapping"),TEXT("clicking")},{TEXT("Tapped"),TEXT("Clicked")},{TEXT("tapped"),TEXT("clicked")},
        {TEXT("Taps"),TEXT("Clicks")},{TEXT("taps"),TEXT("clicks")},{TEXT("Tap"),TEXT("Click")},{TEXT("tap"),TEXT("click")}};
    FString Out=KeyGlyphs(Value);
    for(const auto& W:Words)
    {
        const int32 Len=FCString::Strlen(W.Key);
        int32 From=0;
        while(true)
        {
            const int32 At=Out.Find(W.Key,ESearchCase::CaseSensitive,ESearchDir::FromStart,From);
            if(At==INDEX_NONE)break;
            const bool StartOk=At==0 || !FChar::IsAlpha(Out[At-1]);
            const bool EndOk=At+Len>=Out.Len() || !FChar::IsAlpha(Out[At+Len]);
            if(StartOk && EndOk){Out=Out.Left(At)+W.Value+Out.Mid(At+Len);From=At+FCString::Strlen(W.Value);}
            else From=At+Len;
        }
    }
    return Out;
}
TSharedRef<SWidget> Text(const FString& Value,const FSlateFontInfo& Font,FLinearColor Color,bool bWrap)
{
    auto T=SNew(STextBlock).Text(FText::FromString(PointerWording(Value))).Font(Font).ColorAndOpacity(Color);
    if(bWrap)T->SetAutoWrapText(true);else T->SetOverflowPolicy(ETextOverflowPolicy::Ellipsis);
    return T;
}
TSharedRef<SWidget> Material(TSharedRef<SWidget> Content,float Radius,FMargin Padding,bool bBlur,FLinearColor Fill)
{
    const FLinearColor F=Fill.A>0?Fill:Color::Material();
    TSharedRef<SWidget> Box=SNew(SKitBox).Radius(Radius).Padding(Padding).Fill(F).Edge(Color::Stroke())[Content];
    if(!bBlur)return Box;
    return SNew(SBackgroundBlur).BlurStrength(12).CornerRadius(FVector4(Radius,Radius,Radius,Radius)).Padding(0)[Box];
}
TSharedRef<SWidget> Icon(UTexture2D* Texture,float Size,bool bTile)
{
    if(!bTile)return IconImage(Texture,Size);
    return SNew(SKitBox).Radius(Size*.22f).Fill(Color::Fill()).Padding(FMargin(Size*.08f))[IconImage(Texture,Size*.84f)];
}
TSharedRef<SWidget> Pressable(TSharedRef<SWidget> Content,TFunction<void()> OnTap,TFunction<void()> OnLongPress,float Radius,bool bFilled)
{
    auto P=SNew(SKitPressable).Radius(Radius).Filled(bFilled)[Content];
    P->OnTap=MoveTemp(OnTap);P->OnLongPress=MoveTemp(OnLongPress);
    return P;
}
TSharedRef<SWidget> Button(const FString& Label,TFunction<void()> OnTap,EButton Style,bool bEnabled,float Height)
{
    const FLinearColor TextColor=!bEnabled?Color::Disabled():Style==EButton::Primary?Color::OnAccent():Style==EButton::Destructive?Color::Danger():Style==EButton::Plain?Color::Accent():Color::Label();
    auto Label_=SNew(SBox).HeightOverride(Height).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(16,0))
        [Text(Label,Font::Headline(),TextColor)];
    if(Style==EButton::Primary)
    {
        auto Holder=MakeShared<TWeakPtr<SKitPressable>>();
        auto P=SNew(SKitPressable).Radius(ControlRadius).Filled(false)[SNew(SKitBox).Radius(ControlRadius)
            .Fill_Lambda([Holder,bEnabled](){if(!bEnabled)return Color::Fill();auto Pin=Holder->Pin();
                if(Pin && Pin->bPressed)return Color::Accent()*FLinearColor(.8f,.8f,.8f,1);
                if(Pin && ACEMobile::IsDesktopUI() && Pin->IsHovered())return Color::Accent()*FLinearColor(1.1f,1.1f,1.1f,1);
                return Color::Accent();})[Label_]];
        *Holder=P;
        if(bEnabled)P->OnTap=MoveTemp(OnTap);
        return P;
    }
    auto P=SNew(SKitPressable).Radius(ControlRadius).Filled(Style!=EButton::Plain)[Label_];
    if(bEnabled)P->OnTap=MoveTemp(OnTap);
    return P;
}
TSharedRef<SWidget> Chip(const FString& Label,bool bSelected,TFunction<void()> OnTap)
{
    // 44 visible + 8 above and below = a 60-unit (44 pt) touch target.
    auto P=SNew(SKitPressable).Radius(22).Filled(!bSelected).HitPad(FMargin(0,8))
        [SNew(SKitBox).Radius(22).Fill(bSelected?Color::AccentFill():FLinearColor::Transparent).Edge(bSelected?Color::Accent():FLinearColor::Transparent)
            [SNew(SBox).HeightOverride(44).VAlign(VAlign_Center).Padding(FMargin(16,0))[Text(Label,Font::Subhead(),bSelected?Color::Accent():Color::Label())]]];
    P->OnTap=MoveTemp(OnTap);
    return P;
}
TSharedRef<SWidget> Segmented(const TArray<FString>& Items,int32 Selected,TFunction<void(int32)> OnSelect)
{
    auto Row_=SNew(SHorizontalBox);
    for(int32 I=0;I<Items.Num();++I)
    {
        const bool On=I==Selected;
        auto Cell=SNew(SKitPressable).Radius(9).Filled(false)
            [SNew(SKitBox).Radius(9).Fill(On?FLinearColor(FColor(0x63,0x63,0x66)):FLinearColor::Transparent)
                [SNew(SBox).HeightOverride(44).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(6,0))
                    [Text(Items[I],Items.Num()>4?(On?FCoreStyle::GetDefaultFontStyle("Bold",14):Font::Footnote()):On?Font::Headline():Font::Callout(),Color::Label())]]];
        Cell->OnTap=[OnSelect,I](){Haptic(EHaptic::Selection);OnSelect(I);};
        Row_->AddSlot().FillWidth(1).Padding(1)[Cell];
    }
    return SNew(SBox).Padding(FMargin(0,4))[SNew(SKitBox).Radius(11).Fill(FLinearColor(FColor(0x76,0x76,0x80,0x3D))).Padding(FMargin(3))[Row_]];
}
TSharedRef<SWidget> Switch(bool bOn,TFunction<void()> OnToggle,bool bEnabled)
{
    // iOS switch: 70x42 track (gold when on), 36-unit knob; 60-unit touch area.
    auto Knob=SNew(SBox).WidthOverride(36).HeightOverride(36)[SNew(SKitBox).Radius(18).Fill(bEnabled?FLinearColor::White:Color::Disabled())];
    const FLinearColor OnColor=ACEMobile::IsDesktopUI()?Color::Accent():Color::Success();
    auto Track=SNew(SKitBox).Radius(21).Fill(bOn?(bEnabled?OnColor:OnColor.CopyWithNewOpacity(.4f)):FLinearColor(FColor(0x39,0x39,0x3D))).Padding(FMargin(3))
        [SNew(SBox).WidthOverride(64).HeightOverride(36).HAlign(bOn?HAlign_Right:HAlign_Left)[Knob]];
    auto P=SNew(SKitPressable).Radius(21).Filled(false).HitPad(FMargin(0,9))[Track];
    if(bEnabled)P->OnTap=[OnToggle](){Haptic(EHaptic::Selection);OnToggle();};
    return P;
}
namespace
{
const FSliderStyle& KitSliderStyle()
{
    static FSliderStyle Style=[]()
    {
        FSliderStyle S=FCoreStyle::Get().GetWidgetStyle<FSliderStyle>("Slider");
        // White track, tinted by SliderBarColor (a light translucent grey: readable on dark cards).
        const FSlateRoundedBoxBrush Bar(FLinearColor::White,2.f);
        const FSlateRoundedBoxBrush Thumb(FLinearColor::White,19.f,Color::Accent(),2.f,FVector2D(38,38));
        S.SetNormalBarImage(Bar).SetHoveredBarImage(Bar).SetDisabledBarImage(Bar);
        S.SetNormalThumbImage(Thumb).SetHoveredThumbImage(Thumb).SetDisabledThumbImage(Thumb);
        S.SetBarThickness(4.f);
        return S;
    }();
    return Style;
}
}
TSharedRef<SWidget> Slider(float Value,TFunction<void(float)> OnChanged)
{
    return SNew(SBox).HeightOverride(60).Padding(FMargin(4,0))[SNew(SSlider).Style(&KitSliderStyle()).Value(Value)
        .SliderBarColor(FLinearColor(1,1,1,.30f)).OnValueChanged_Lambda([OnChanged](float V){OnChanged(V);})];
}
TSharedRef<SWidget> SliderBound(TAttribute<float> Value,TFunction<void(float)> OnChanged,TFunction<void()> OnEnd,int32 Steps)
{
    auto S=SNew(SSlider).Style(&KitSliderStyle()).Value(Value).SliderBarColor(FLinearColor(1,1,1,.30f))
        .OnValueChanged_Lambda([OnChanged](float V){if(OnChanged)OnChanged(V);})
        .OnMouseCaptureEnd_Lambda([OnEnd](){if(OnEnd)OnEnd();})
        .OnControllerCaptureEnd_Lambda([OnEnd](){if(OnEnd)OnEnd();});
    // Arrow keys and a gamepad move one step (one attribute point).
    if(Steps>0)S->SetStepSize(1.f/Steps);
    return SNew(SBox).HeightOverride(60).Padding(FMargin(4,0))[S];
}
TSharedRef<SWidget> Stepper(const FString& Value,TFunction<void()> OnMinus,TFunction<void()> OnPlus,bool bCanMinus,bool bCanPlus,TFunction<void()> OnPlusLong)
{
    auto Half=[](const FString& Glyph,bool Enabled,TFunction<void()> Tap,TFunction<void()> Long)
    {
        auto P=SNew(SKitPressable).Radius(9).Filled(false)
            [SNew(SBox).WidthOverride(56).HeightOverride(44).HAlign(HAlign_Center).VAlign(VAlign_Center)
                [Text(Glyph,Font::Title(),Enabled?Color::Label():Color::Disabled())]];
        if(Enabled){P->OnTap=MoveTemp(Tap);P->OnLongPress=MoveTemp(Long);}
        return P;
    };
    return SNew(SHorizontalBox)
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,10,0)[Text(Value,Font::Body(),Color::Secondary())]
        +SHorizontalBox::Slot().AutoWidth()[SNew(SKitBox).Radius(10).Fill(Color::Fill())[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth()[Half(TEXT("–"),bCanMinus,MoveTemp(OnMinus),nullptr)]
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(1).HeightOverride(22)[SNew(SKitBox).Radius(0).Fill(Color::Separator())]]
            +SHorizontalBox::Slot().AutoWidth()[Half(TEXT("+"),bCanPlus,MoveTemp(OnPlus),MoveTemp(OnPlusLong))]]];
}
TSharedRef<SWidget> Row(const FRow& R)
{
    auto Line=SNew(SHorizontalBox);
    if(R.Icon && R.IconBackground)
        Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,12,0)[SNew(SKitBox).Radius(9).Fill(Color::Fill()).Edge(R.IconEdge)
            [SNew(SOverlay)+SOverlay::Slot().Padding(2)[IconImage(R.IconBackground,36)]+SOverlay::Slot().Padding(2)[IconImage(R.Icon,36)]]];
    else if(R.Icon && R.IconTint.A>0)
        Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,14,0)[SNew(SKitBox).Radius(9).Fill(R.IconTint).Padding(FMargin(4))[IconImage(R.Icon,32)]];
    else if(R.Icon)Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,12,0)[Icon(R.Icon,40)];
    auto Titles=SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight()[Text(R.Title,Font::Body(),R.TitleColor.A>0?R.TitleColor:R.bSelected?Color::Accent():Color::Label())];
    if(!R.Subtitle.IsEmpty())Titles->AddSlot().AutoHeight().Padding(0,1,0,0)[Text(R.Subtitle,Font::Subhead(),Color::Secondary())];
    Line->AddSlot().FillWidth(1).VAlign(VAlign_Center)[Titles];
    if(R.Accessory)Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10,0,0,0)[R.Accessory.ToSharedRef()];
    else if(!R.Trailing.IsEmpty())Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10,0,0,0)[Text(R.Trailing,Font::Body(),R.TrailingColor.A>0?R.TrailingColor:Color::Secondary())];
    if(R.bChevron)Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10,0,0,0)[Text(TEXT("›"),Font::Title(),Color::Disabled())];
    // 60 units = 44 pt; 72 with a subtitle.
    auto Body=SNew(SBox).MinDesiredHeight(R.Subtitle.IsEmpty()?RowHeight:RowHeight+12).VAlign(VAlign_Center).Padding(FMargin(16,6))[Line];
    if(!R.OnTap && !R.OnLongPress)return Body;
    auto P=SNew(SKitPressable).Radius(0).Filled(false)[Body];
    P->OnTap=R.OnTap;P->OnLongPress=R.OnLongPress;
    return P;
}
TSharedRef<SWidget> Section(const FString& Header,const TArray<TSharedRef<SWidget>>& Rows,const FString& Footer)
{
    auto Box=SNew(SVerticalBox);
    if(!Header.IsEmpty())
    {
        // macOS (System Settings): sentence case, semibold, in the label colour.
        if(ACEMobile::IsDesktopUI())Box->AddSlot().AutoHeight().Padding(6,16,16,8)[Text(Header,Font::Headline(),Color::Label())];
        else Box->AddSlot().AutoHeight().Padding(16,14,16,6)[Text(Header.ToUpper(),Font::SectionHeader(),Color::Tertiary())];
    }
    auto Group=SNew(SVerticalBox);
    for(int32 I=0;I<Rows.Num();++I)
    {
        if(I>0)Group->AddSlot().AutoHeight().Padding(16,0,0,0)[SNew(SBox).HeightOverride(1)[SNew(SKitBox).Radius(0).Fill(Color::Separator())]];
        Group->AddSlot().AutoHeight()[Rows[I]];
    }
    Box->AddSlot().AutoHeight()[SNew(SKitBox).Radius(CardRadius).Fill(Color::Card())[Group]];
    if(!Footer.IsEmpty())Box->AddSlot().AutoHeight().Padding(16,8,16,0)[Text(Footer,Font::Footnote(),Color::Tertiary(),true)];
    Box->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(10)];
    return Box;
}
TSharedRef<SWidget> GridCell(UTexture2D* Background,UTexture2D* IconTexture,const FString& Badge,bool bSelected,float Size,TFunction<void()> OnTap,TFunction<void()> OnLongPress,FLinearColor Edge)
{
    auto Overlay=SNew(SOverlay)
        +SOverlay::Slot().Padding(Size*.1f)[IconImage(Background,Size*.8f)]
        +SOverlay::Slot().Padding(Size*.1f)[IconImage(IconTexture,Size*.8f)];
    if(!Badge.IsEmpty())Overlay->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(2)
        [SNew(SKitBox).Radius(6).Fill(FLinearColor(0,0,0,.75f)).Padding(FMargin(4,0))[Text(Badge,Font::Caption(),Color::Label())]];
    const FLinearColor Ring=bSelected?Color::Accent():Edge;
    auto Cell=SNew(SKitPressable).Radius(12).Filled(true)
        [SNew(SKitBox).Radius(12).Edge(Ring)[SNew(SBox).WidthOverride(Size).HeightOverride(Size)[Overlay]]];
    Cell->OnTap=MoveTemp(OnTap);Cell->OnLongPress=MoveTemp(OnLongPress);
    return Cell;
}
FString Short(int64 Value)
{
    if(Value>=10000000)return FString::Printf(TEXT("%lldm"),Value/1000000);
    if(Value>=1000000)return FString::Printf(TEXT("%.1fm"),Value/1e6).Replace(TEXT(".0m"),TEXT("m"));
    if(Value>=10000)return FString::Printf(TEXT("%lldk"),Value/1000);
    return FString::Printf(TEXT("%lld"),Value);
}

namespace
{
/** Slides (and fades) its content horizontally by a fraction of its own width. */
class SKitSlide : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SKitSlide){}SLATE_DEFAULT_SLOT(FArguments,Content)SLATE_END_ARGS()
    void Construct(const FArguments& A){SetCanTick(true);ChildSlot[A._Content.Widget];}
    void Play(float FromFraction,float ToFraction,float Seconds,bool bFade)
    {From=FromFraction;To=ToFraction;Duration=FMath::Max(.01f,Seconds);Start=FPlatformTime::Seconds();bFadeIn=bFade && FromFraction!=0;bFadeOut=bFade && ToFraction!=0;bPlaying=true;Apply(0);}
    void Tick(const FGeometry& G,const double,const float)override
    {
        Width=G.GetLocalSize().X;
        if(!bPlaying)return;
        const float T=FMath::Clamp(float(FPlatformTime::Seconds()-Start)/Duration,0.f,1.f);
        Apply(T);if(T>=1)bPlaying=false;
    }
private:
    void Apply(float T)
    {
        // Ease out (cubic): fast start, gentle landing, like a UIKit spring without bounce.
        const float E=1-FMath::Pow(1-T,3);
        SetRenderTransform(FSlateRenderTransform(FVector2D(FMath::Lerp(From,To,E)*Width,0)));
        SetRenderOpacity(bFadeIn?FMath::Lerp(.0f,1.f,E):bFadeOut?1-E:1.f);
    }
    float From=0,To=0,Duration=.3f,Width=600;double Start=0;bool bPlaying=false,bFadeIn=false,bFadeOut=false;
};

/** Drag right to dismiss a side sheet (on the edge handle and the header). */
class SKitSwipe : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SKitSwipe){}SLATE_DEFAULT_SLOT(FArguments,Content)SLATE_END_ARGS()
    TFunction<void()> OnDismiss;
    TFunction<void(float)> OnDrag;
    void Construct(const FArguments& A){ChildSlot[A._Content.Widget];}
    FReply Begin(FVector2D P){bDown=true;Start=P;return FReply::Handled().CaptureMouse(AsShared());}
    FReply Move(FVector2D P){if(!bDown)return FReply::Unhandled();const float Dx=FMath::Max(0.f,float(P.X-Start.X));if(OnDrag)OnDrag(Dx);return FReply::Handled();}
    FReply End(FVector2D P)
    {
        if(!bDown)return FReply::Unhandled();bDown=false;
        const float Dx=float(P.X-Start.X);if(OnDrag)OnDrag(0);
        if(Dx>90 && OnDismiss){Haptic(EHaptic::Light);OnDismiss();}
        return FReply::Handled().ReleaseMouseCapture();
    }
    FReply OnTouchStarted(const FGeometry&,const FPointerEvent& E)override{return Begin(E.GetScreenSpacePosition());}
    FReply OnTouchMoved(const FGeometry&,const FPointerEvent& E)override{return Move(E.GetScreenSpacePosition());}
    FReply OnTouchEnded(const FGeometry&,const FPointerEvent& E)override{return End(E.GetScreenSpacePosition());}
    FReply OnMouseButtonDown(const FGeometry&,const FPointerEvent& E)override{return E.GetEffectingButton()==EKeys::LeftMouseButton?Begin(E.GetScreenSpacePosition()):FReply::Unhandled();}
    FReply OnMouseMove(const FGeometry&,const FPointerEvent& E)override{return Move(E.GetScreenSpacePosition());}
    FReply OnMouseButtonUp(const FGeometry&,const FPointerEvent& E)override{return End(E.GetScreenSpacePosition());}
    void OnMouseCaptureLost(const FCaptureLostEvent&)override{bDown=false;if(OnDrag)OnDrag(0);}
private:
    bool bDown=false;FVector2D Start=FVector2D::ZeroVector;
};
}

TSharedRef<SWidget> Sheet(const FString& Title,const FString& Subtitle,TSharedRef<SWidget> Body,TFunction<void()> OnClose,TSharedPtr<SWidget> HeaderAccessory,bool bScroll,FMargin SafeInsets,
    const FString& BackLabel,TFunction<void()> OnBack,int32 BodyMotion,TSharedPtr<SScrollBox>* OutScroll)
{
    // iOS navigation bar: ‹ Back on the left, accessory and Done on the right,
    // then the large title. Touch areas are 60 units (44 pt).
    auto NavText=[](const FString& Label,bool Bold){return Text(Label,Bold?Font::Headline():Font::Body(),Color::Accent());};
    auto Nav=SNew(SHorizontalBox);
    if(OnBack)
    {
        auto Back=SNew(SKitPressable).Radius(10).Filled(false).HitPad(FMargin(0,8))
            [SNew(SBox).HeightOverride(44).VAlign(VAlign_Center).Padding(FMargin(0,0,10,0))[SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,4,2)[Text(TEXT("‹"),FCoreStyle::GetDefaultFontStyle("Regular",30),Color::Accent())]
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[NavText(BackLabel,false)]]];
        Back->OnTap=OnBack;
        Nav->AddSlot().AutoWidth()[Back];
    }
    Nav->AddSlot().FillWidth(1)[SNullWidget::NullWidget];
    if(HeaderAccessory)Nav->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8,0)[HeaderAccessory.ToSharedRef()];
    auto Done=SNew(SKitPressable).Radius(10).Filled(false).HitPad(FMargin(0,8))
        [SNew(SBox).HeightOverride(44).VAlign(VAlign_Center).Padding(FMargin(10,0,0,0))[NavText(TEXT("Done"),true)]];
    Done->OnTap=OnClose;
    if(OnClose)Nav->AddSlot().AutoWidth()[Done]; // no Done on root screens (the launcher)
    auto Titles=SNew(SVerticalBox)+SVerticalBox::Slot().AutoHeight()[Text(Title,Font::LargeTitle(),Color::Label())];
    if(!Subtitle.IsEmpty())Titles->AddSlot().AutoHeight().Padding(0,2,0,0)[Text(Subtitle,Font::Subhead(),Color::Secondary())];
    TSharedRef<SWidget> Content=Body;
    if(bScroll)
    {
        auto Scroll=SNew(SScrollBox).ScrollBarThickness(FVector2D(3,3))+SScrollBox::Slot().Padding(0,0,0,24)[Body];
        if(OutScroll)*OutScroll=Scroll;
        Content=Scroll;
    }
    // Pushed pages slide in from the right, popped ones from the left.
    auto Moving=SNew(SKitSlide)[SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,10)[Titles]
        +SVerticalBox::Slot().FillHeight(1)[Content]];
    if(BodyMotion)Moving->Play(BodyMotion>0?.35f:-.35f,0,.28f,true);
    auto Main=SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight().Padding(16,4,16+SafeInsets.Right,0)[Nav]
        +SVerticalBox::Slot().FillHeight(1).Padding(18,0,16+SafeInsets.Right,SafeInsets.Bottom)[Moving];
    // Left-edge handle: a vertical grabber you drag right to dismiss.
    auto Handle=SNew(SKitSwipe)[SNew(SBox).WidthOverride(22).HAlign(HAlign_Center).VAlign(VAlign_Center)
        [SNew(SBox).WidthOverride(5).HeightOverride(40)[SNew(SKitBox).Radius(2.5f).Fill(Color::Disabled())]]];
    Handle->OnDismiss=OnClose;
    return SNew(SHorizontalBox)
        +SHorizontalBox::Slot().AutoWidth()[Handle]
        +SHorizontalBox::Slot().FillWidth(1)[Main];
}
TSharedRef<SWidget> SideSheet(TSharedRef<SWidget> Content,TSharedPtr<SWidget>* OutSlide,bool bPresent)
{
    // Runs to the right, top and bottom screen edges: only the left corners are rounded.
    // A new sheet slides in from the right edge.
    auto Slide=SNew(SKitSlide)[SNew(SKitBox).Radius(SheetRadius).Corners(FVector4(1,0,0,1)).Fill(Color::MaterialThick()).Edge(Color::Stroke())[Content]];
    if(bPresent)Slide->Play(1.f,0,.32f,false);
    if(OutSlide)*OutSlide=Slide;
    return Slide;
}
void DismissSideSheet(const TSharedPtr<SWidget>& Slide)
{
    if(Slide)StaticCastSharedPtr<SKitSlide>(Slide)->Play(0,1.f,.22f,false);
}
TSharedRef<SWidget> TextField(const FString& Value,const FString& Hint,TFunction<void(const FString&)> OnChanged,TFunction<void()> OnCommit,bool bSecret,float Height)
{
    static FEditableTextBoxStyle Style=[](){FEditableTextBoxStyle S=FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");
        const FSlateBrush None=*FCoreStyle::Get().GetBrush("NoBrush");S.SetBackgroundImageNormal(None).SetBackgroundImageHovered(None).SetBackgroundImageFocused(None).SetBackgroundImageReadOnly(None);
        S.SetForegroundColor(FSlateColor(FLinearColor::White));S.SetFocusedForegroundColor(FSlateColor(FLinearColor::White));return S;}();
    return Material(SNew(SBox).HeightOverride(Height).VAlign(VAlign_Center)[SNew(SEditableTextBox).Style(&Style).Font(Font::Body()).Text(FText::FromString(Value))
        .ForegroundColor(Color::Label()).IsPassword(bSecret).SelectAllTextWhenFocused(false).HintText(FText::FromString(Hint))
        .OnTextChanged_Lambda([OnChanged](const FText& T){if(OnChanged)OnChanged(T.ToString());})
        .OnTextCommitted_Lambda([OnCommit](const FText&,ETextCommit::Type Type){if(OnCommit && Type==ETextCommit::OnEnter)OnCommit();})],
        ControlRadius,FMargin(12,0),false,Color::Fill());
}
TSharedRef<SWidget> ToolButton(const FString& Glyph,const FString& Help,TFunction<void()> OnClick,float Size,bool bSelected)
{
    auto P=SNew(SKitPressable).Radius(Size*.5f).Filled(false)
        [SNew(SKitBox).Radius(Size*.5f).Fill(bSelected?Color::AccentFill():FLinearColor::Transparent)
            [SNew(SBox).WidthOverride(Size).HeightOverride(Size).HAlign(HAlign_Center).VAlign(VAlign_Center)
                [Text(Glyph,Font::Headline(),bSelected?Color::Accent():Color::Label())]]];
    P->OnTap=MoveTemp(OnClick);
    if(!Help.IsEmpty())P->SetToolTipText(FText::FromString(KeyGlyphs(Help)));
    return P;
}
TSharedRef<SWidget> CloseDot(TFunction<void()> OnClick)
{
    // macOS close button: a 14 pt red dot that shows its x under the pointer.
    auto Holder=MakeShared<TWeakPtr<SKitPressable>>();
    auto P=SNew(SKitPressable).Radius(14).Filled(false).HitPad(FMargin(4))
        [SNew(SKitBox).Radius(11).Fill(FLinearColor(FColor(0xFF,0x5F,0x57))).Edge(FLinearColor(0,0,0,.18f))
            [SNew(SBox).WidthOverride(22).HeightOverride(22).HAlign(HAlign_Center).VAlign(VAlign_Center)
                [SNew(STextBlock).Text(FText::FromString(TEXT("×"))).Font(FCoreStyle::GetDefaultFontStyle("Bold",13))
                    .ColorAndOpacity_Lambda([Holder](){auto Pin=Holder->Pin();return FSlateColor(FLinearColor(.30f,0,0,Pin && Pin->IsHovered()?.85f:0.f));})]]];
    *Holder=P;
    P->OnTap=MoveTemp(OnClick);
    P->SetToolTipText(FText::FromString(KeyGlyphs(TEXT("Closes this window  ⌘W"))));
    return P;
}
TSharedRef<SWidget> MenuList(const FString& Title,const TArray<FMenuAction>& Actions)
{
    TArray<TSharedRef<SWidget>> Rows;
    for(const auto& A:Actions)
    {
        FRow R;R.Title=A.Label;R.TitleColor=A.bDestructive?Color::Danger():FLinearColor::Transparent;R.OnTap=A.Run;
        Rows.Add(Row(R));
    }
    return SNew(SBox).WidthOverride(320)[Material(SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight().Padding(16,10,16,4)[Text(Title,Font::Footnote(),Color::Secondary())]
        +SVerticalBox::Slot().AutoHeight()[Section(FString(),Rows)],CardRadius,FMargin(4),false,Color::MaterialThick())];
}
}
