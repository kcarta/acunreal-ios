// UI kit for the iPhone touch UI and the Mac interface, in the "codex" style of the
// interface concept (Docs/macOS/DESIGN.md, "Visual system"): ink ground, parchment text,
// AC gold for ornament only (hairlines, diamonds), portal violet for anything you can press.
// Serif (Cormorant Garamond, bundled) for names, titles and numbers; small capitals for labels.
// No rounded cards or grouped lists: hairlines, space and type do the work.
#include "Mobile/ACEMobileKit.h"
#include "Mobile/ACEMobileSettings.h"
#include "Engine/Texture2D.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/CompositeFont.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Misc/Paths.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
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
FLinearColor Ink(){return FLinearColor(FColor(0x07,0x09,0x0F));}
FLinearColor Parchment(){return FLinearColor(FColor(0xED,0xE4,0xCF));}
FLinearColor Gold(){return FLinearColor(FColor(0xC9,0xA2,0x4A));}
FLinearColor Primary(){return FLinearColor(FColor(0x6F,0x5B,0xEA));}
// Panels are ink; cards are a barely lifted ink, used sparingly (most groups have none).
FLinearColor Material(){return FLinearColor(FColor(0x07,0x09,0x0F,0xF7));}
FLinearColor MaterialThick(){return FLinearColor(FColor(0x07,0x09,0x0F));}
FLinearColor Card(){return FLinearColor(FColor(0x0E,0x12,0x1C,0xE6));}
FLinearColor Stroke(){return FLinearColor(FColor(0xC9,0xA2,0x4A,0x73));}     // gold hairline, 45%
FLinearColor Separator(){return FLinearColor(FColor(0xED,0xE4,0xCF,0x2E));} // parchment, 18%
FLinearColor Fill(){return FLinearColor(FColor(0x12,0x16,0x22,0xE6));}
FLinearColor FillPressed(){return FLinearColor(FColor(0x1E,0x22,0x34));}
FLinearColor FillHover(){return FLinearColor(FColor(0x18,0x1D,0x2C,0xF0));}
FLinearColor Hover(){return FLinearColor(FColor(0xED,0xE4,0xCF,0x0D));}
// Text: opaque parchment tiers, all high contrast on ink (no dim grey text, even on an
// iPhone in daylight): Label ~15:1, Secondary ~13:1, Tertiary ~11:1, Disabled ~6:1.
// Hierarchy comes from size, weight, italics and caps, not from fading text out.
FLinearColor Label(){return FLinearColor(FColor(0xF6,0xEF,0xDE));}
FLinearColor Secondary(){return FLinearColor(FColor(0xEA,0xE1,0xCB));}
FLinearColor Tertiary(){return FLinearColor(FColor(0xDC,0xD1,0xB8));}
FLinearColor Disabled(){return FLinearColor(FColor(0xA0,0x98,0x86));}
// Accent = portal violet for interactive text and selection (~9:1 on ink); fills use Primary().
FLinearColor Accent(){return FLinearColor(FColor(0xB4,0xA8,0xFF));}
FLinearColor AccentFill(){return FLinearColor(FColor(0x6F,0x5B,0xEA,0x38));}
FLinearColor OnAccent(){return FLinearColor(FColor(0xF7,0xF3,0xFF));}
FLinearColor Danger(){return FLinearColor(FColor(0xE0,0x60,0x5A));}
FLinearColor Success(){return FLinearColor(FColor(0x7B,0xE0,0xA0));}
FLinearColor Warning(){return FLinearColor(FColor(0xF2,0xB3,0x5A));}
FLinearColor Dim(){return FLinearColor(FColor(0x05,0x07,0x0C,0xC8));}
// Hues kept for status and per-item marks, muted to sit with the palette.
FLinearColor Blue(){return FLinearColor(FColor(0x6F,0xA3,0xF2));}
FLinearColor Purple(){return FLinearColor(FColor(0xC4,0xB9,0xFF));}
FLinearColor Teal(){return FLinearColor(FColor(0x7F,0xD0,0xD8));}
FLinearColor Indigo(){return FLinearColor(FColor(0x9C,0x8C,0xFF));}
FLinearColor Pink(){return FLinearColor(FColor(0xE8,0x8A,0xA6));}
FLinearColor Brown(){return FLinearColor(FColor(0xB8,0x96,0x6A));}
FLinearColor Gray(){return FLinearColor(FColor(0x9A,0x96,0x8C));}
FLinearColor Yellow(){return FLinearColor(FColor(0xF2,0xD4,0x5A));}
}
namespace Font
{
namespace
{
/** Cormorant Garamond faces, loaded once from Plugins/ACEClient/Resources/Fonts (staged as UFS). */
const TSharedPtr<const FCompositeFont>& SerifFace(int32 Face)
{
    static TSharedPtr<const FCompositeFont> Faces[4];
    // Lining-figure builds (digits 0-9 mapped to *.lf; see CormorantGaramond-LICENSE.txt):
    // the default old-style figures made "100" read like "ıoo" in a game full of numbers.
    static const TCHAR* Files[4]={TEXT("CormorantGaramondLF-Medium.otf"),TEXT("CormorantGaramondLF-SemiBold.otf"),TEXT("CormorantGaramondLF-Bold.otf"),TEXT("CormorantGaramondLF-MediumItalic.otf")};
    Face=FMath::Clamp(Face,0,3);
    if(!Faces[Face].IsValid())
    {
        const FString Path=FPaths::ProjectPluginsDir()/TEXT("ACEClient/Resources/Fonts")/Files[Face];
        Faces[Face]=MakeShared<FStandaloneCompositeFont>(NAME_None,Path,EFontHinting::Default,EFontLoadingPolicy::LazyLoad);
    }
    return Faces[Face];
}
}
/** One size step up on both platforms: on the Mac a 1.6-units-per-point layout would put labels
 *  under 10 pt; on the iPhone (about 0.92 pt per unit) running text would sit near 11 pt. */
float Scaled(float Size){static const float K=ACEMobile::IsDesktopUI()?1.15f:1.2f;return Size*K;}
FSlateFontInfo Serif(int32 Face,float Size){return FSlateFontInfo(SerifFace(Face),Scaled(Size));}
FSlateFontInfo Italic(float Size){return Serif(3,Size);}
FSlateFontInfo Caps(float Size)
{
    // Small capitals: callers pass upper-case text (CapsText does); tracked out ~0.2 em.
    // iPhone: small capitals at least 11 pt (Apple's minimum), so one more step there.
    static const float Phone=ACEMobile::IsDesktopUI()?1.f:1.12f;
    FSlateFontInfo F=FCoreStyle::GetDefaultFontStyle("Bold",Scaled(Size)*Phone);
    F.LetterSpacing=200;
    return F;
}
// Sizes are Slate points in the kit's logical units (the touch HUD's 540-unit-high screen;
// on the Mac 1.6 units make a point). Cormorant has a small x-height, so it sits larger.
FSlateFontInfo LargeTitle(){return Serif(1,34);}
FSlateFontInfo Title(){return Serif(1,27);}
FSlateFontInfo Headline(){return Serif(1,21);}
FSlateFontInfo Body(){return Serif(0,20);}
FSlateFontInfo Callout(){return FCoreStyle::GetDefaultFontStyle("Regular",Scaled(15));}
FSlateFontInfo Subhead(){return FCoreStyle::GetDefaultFontStyle("Regular",Scaled(14));}
FSlateFontInfo Footnote(){return FCoreStyle::GetDefaultFontStyle("Regular",Scaled(12));}
FSlateFontInfo SectionHeader(){return Caps(11);}
FSlateFontInfo Caption(){return FCoreStyle::GetDefaultFontStyle("Regular",Scaled(11));}
}

#if !PLATFORM_IOS
void Haptic(EHaptic){} // iOS: Private/IOS/ACEMobileHapticsIOS.mm
#endif

// ---------------------------------------------------------------- widgets
namespace
{
/** Box that owns its brush (Slate brushes must outlive the draw). Square unless asked. */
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
        Brush=FSlateRoundedBoxBrush(FLinearColor::White,R,FLinearColor::White,1.f);
        ChildSlot[SNew(SBorder).BorderImage(&Brush).Padding(A._Padding)
            .BorderBackgroundColor_Lambda([this](){return FSlateColor(Fill.Get(FLinearColor::Transparent));})[A._Content.Widget]];
    }
    int32 OnPaint(const FPaintArgs& Args,const FGeometry& G,const FSlateRect& Cull,FSlateWindowElementList& Out,int32 Layer,const FWidgetStyle& Style,bool bParentEnabled)const override
    {
        const_cast<SKitBox*>(this)->Brush.OutlineSettings.Color=Edge.Get(FLinearColor::Transparent);
        return SCompoundWidget::OnPaint(Args,G,Cull,Out,Layer,Style,bParentEnabled);
    }
private:
    FSlateRoundedBoxBrush Brush{FLinearColor::White};
    TAttribute<FLinearColor> Fill,Edge;
};

/** A filled shape with two cut corners (top left, bottom right): the primary button. */
/** A drawn chevron (‹ or ›): the serif glyphs sit low and small. */
class SKitChevron : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SKitChevron):_Right(false),_Color(FLinearColor::White){}SLATE_ARGUMENT(bool,Right)SLATE_ATTRIBUTE(FLinearColor,Color)SLATE_END_ARGS()
    void Construct(const FArguments& A){bRight=A._Right;Tint=A._Color;}
    FVector2D ComputeDesiredSize(float)const override{return FVector2D(14,22);}
    int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& Out,int32 Layer,const FWidgetStyle&,bool)const override
    {
        const FVector2D S=G.GetLocalSize();const float W=float(S.X)*.5f,H=float(S.Y)*.36f,X=float(S.X)*.5f,Y=float(S.Y)*.5f;
        const float Tip=bRight?X+W*.5f:X-W*.5f,Back=bRight?X-W*.5f:X+W*.5f;
        FSlateDrawElement::MakeLines(Out,Layer,G.ToPaintGeometry(),{FVector2D(Back,Y-H),FVector2D(Tip,Y),FVector2D(Back,Y+H)},ESlateDrawEffect::None,Tint.Get(),true,ACEMobile::IsDesktopUI()?3.f:2.4f);
        return Layer+1;
    }
private:
    bool bRight=false;TAttribute<FLinearColor> Tint;
};

class SKitChamfer : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SKitChamfer):_Cut(10.f){}
        SLATE_ATTRIBUTE(FLinearColor,Fill)
        SLATE_ARGUMENT(float,Cut)
        SLATE_DEFAULT_SLOT(FArguments,Content)
    SLATE_END_ARGS()
    void Construct(const FArguments& A){Fill=A._Fill;Cut=A._Cut;ChildSlot[A._Content.Widget];}
    int32 OnPaint(const FPaintArgs& Args,const FGeometry& G,const FSlateRect& Cull,FSlateWindowElementList& Out,int32 Layer,const FWidgetStyle& Style,bool bParentEnabled)const override
    {
        const FVector2D S=G.GetLocalSize();const float C=FMath::Min(Cut,float(FMath::Min(S.X,S.Y))*.4f);
        const FVector2D P[6]={{C,0},{S.X,0},{S.X,S.Y-C},{S.X-C,S.Y},{0,S.Y},{0,C}};
        const FLinearColor Col=Fill.Get(FLinearColor::White)*Style.GetColorAndOpacityTint();
        const FColor Vc=Col.ToFColor(true);
        TArray<FSlateVertex> V;TArray<SlateIndex> I;
        const FSlateRenderTransform& T=G.GetAccumulatedRenderTransform();
        V.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(T,FVector2f(S*.5),FVector2f(.5f,.5f),Vc));
        for(const FVector2D& Pt:P)V.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(T,FVector2f(Pt),FVector2f(0,0),Vc));
        for(int32 K=0;K<6;++K){I.Add(0);I.Add(1+K);I.Add(1+(K+1)%6);}
        static const FSlateBrush* White=FCoreStyle::Get().GetBrush("WhiteBrush");
        const FSlateResourceHandle Handle=FSlateApplication::Get().GetRenderer()->GetResourceHandle(*White);
        FSlateDrawElement::MakeCustomVerts(Out,Layer,Handle,V,I,nullptr,0,0);
        return SCompoundWidget::OnPaint(Args,G,Cull,Out,Layer+1,Style,bParentEnabled);
    }
private:
    TAttribute<FLinearColor> Fill;float Cut=10.f;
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
                if(bDesktop && IsHovered() && (OnTap || OnLongPress))return Filled?Color::FillHover():Color::Hover();
                return Filled?Color::Fill():FLinearColor::Transparent;
            })
            [A._Content.Widget]]];
    }
    void Tick(const FGeometry&,const double Now,const float Delta)override
    {
        const float Want=bPressed && !bDesktop?.97f:1.f;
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
    bool IsActive()const{return bPressed || (bDesktop && IsHovered());}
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
/** A solid rectangle (hairlines, meters) with no brush allocation per instance. */
TSharedRef<SWidget> Solid(FLinearColor C,float W,float H)
{
    auto B=SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(C).Padding(0);
    auto Box=SNew(SBox)[B];
    if(W>0)Box->SetWidthOverride(W);
    if(H>0)Box->SetHeightOverride(H);
    return Box;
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
namespace
{
    // Last laid-out widths, so a rebuilt widget starts at the width it will end up with.
    TMap<FName,float>& WrapWidths(){static TMap<FName,float> M;return M;}
    TMap<uint32,float>& TextWidths(){static TMap<uint32,float> M;return M;}
    class SKitWrap : public SWrapBox
    {
    public:
        FName Id;
        virtual void Tick(const FGeometry& Geo,const double Now,const float Delta) override
        {
            SWrapBox::Tick(Geo,Now,Delta);
            const float W=(float)Geo.GetLocalSize().X;
            if(W>=1.f)WrapWidths().Add(Id,W);
        }
    };
    class SKitText : public STextBlock
    {
    public:
        uint32 Key=0;
        mutable bool bDrawn=false;
        // Until the first paint, wrap at the remembered width; after it, STextBlock's own
        // auto-wrap (which uses the painted width) takes over.
        float FirstWrap() const
        {
            if(bDrawn)return 0.f;
            const float* W=TextWidths().Find(Key);return W?*W:0.f;
        }
        virtual int32 OnPaint(const FPaintArgs& Args,const FGeometry& Geo,const FSlateRect& Cull,FSlateWindowElementList& Out,int32 Layer,const FWidgetStyle& Style,bool bParentEnabled) const override
        {
            const float W=(float)Geo.GetLocalSize().X;
            if(W>=1.f){TextWidths().Add(Key,W);bDrawn=true;}
            return STextBlock::OnPaint(Args,Geo,Cull,Out,Layer,Style,bParentEnabled);
        }
    };
}
TSharedRef<SWrapBox> WrapBox(FName Id)
{
    const float* Seen=WrapWidths().Find(Id);
    TSharedRef<SKitWrap> W=SNew(SKitWrap).UseAllottedSize(true).PreferredSize(Seen?*Seen:100.f);
    W->Id=Id;
    return W;
}
TSharedRef<STextBlock> WrapText(const FString& Value,const FSlateFontInfo& Font,FLinearColor Color,FName Group)
{
    TSharedRef<SKitText> T=SNew(SKitText).Text(FText::FromString(Value)).Font(Font).ColorAndOpacity(Color).AutoWrapText(true);
    T->Key=Group.IsNone()?GetTypeHash(Value):HashCombine(GetTypeHash(Group),0x5EADu);
    T->SetWrapTextAt(TAttribute<float>::CreateLambda([Weak=TWeakPtr<SKitText>(T)](){const auto Pinned=Weak.Pin();return Pinned?Pinned->FirstWrap():0.f;}));
    return T;
}
TSharedRef<SWidget> Text(const FString& Value,const FSlateFontInfo& Font,FLinearColor Color,bool bWrap)
{
    if(bWrap)return WrapText(PointerWording(Value),Font,Color);
    auto T=SNew(STextBlock).Text(FText::FromString(PointerWording(Value))).Font(Font).ColorAndOpacity(Color);
    T->SetOverflowPolicy(ETextOverflowPolicy::Ellipsis);
    return T;
}
TSharedRef<SWidget> CapsText(const FString& Value,FLinearColor Color,float Size)
{
    return Text(PointerWording(Value).ToUpper(),Font::Caps(Size),Color);
}
TSharedRef<SWidget> Diamond(float Size,FLinearColor Color)
{
    // A square turned 45 degrees: the codex's marker for "this one" and for ornament.
    auto D=Solid(Color,Size,Size);
    D->SetRenderTransformPivot(FVector2D(.5f,.5f));
    D->SetRenderTransform(FSlateRenderTransform(FQuat2D(FMath::DegreesToRadians(45.f))));
    return SNew(SBox).WidthOverride(Size*1.42f).HeightOverride(Size*1.42f).HAlign(HAlign_Center).VAlign(VAlign_Center)[D];
}
TSharedRef<SWidget> Hairline(FLinearColor Color,float Thickness,bool bVertical)
{
    // Units are smaller than points (1.6 per point on the Mac): keep a 1-unit hairline visible.
    const float T=Thickness*(ACEMobile::IsDesktopUI()?1.6f:1.3f);
    return bVertical?Solid(Color,T,0):Solid(Color,0,T);
}
const FScrollBoxStyle& FadeScrollStyle()
{
    static FScrollBoxStyle Style=[]()
    {
        // The engine's edge shadows, stretched to a 28-unit fade and tinted ink.
        FScrollBoxStyle S=FCoreStyle::Get().GetWidgetStyle<FScrollBoxStyle>("ScrollBox");
        for(FSlateBrush* B:{&S.TopShadowBrush,&S.BottomShadowBrush}){B->ImageSize.Y=28;B->TintColor=FSlateColor(Color::Ink());}
        return S;
    }();
    return Style;
}
TSharedRef<SWidget> Ornament(float Width)
{
    // Gold rule, diamond, short rule: under titles.
    return SNew(SHorizontalBox)
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Solid(Color::Gold(),Width*.7f,1)]
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8,0)[Diamond(6,Color::Gold())]
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Solid(Color::Gold(),Width*.25f,1)];
}
TSharedRef<SWidget> Material(TSharedRef<SWidget> Content,float Radius,FMargin Padding,bool bBlur,FLinearColor Fill)
{
    const FLinearColor F=Fill.A>0?Fill:Color::Material();
    TSharedRef<SWidget> Box=SNew(SKitBox).Radius(FMath::Min(Radius,4.f)).Padding(Padding).Fill(F).Edge(Color::Stroke())[Content];
    if(!bBlur)return Box;
    return SNew(SBackgroundBlur).BlurStrength(10).CornerRadius(FVector4(0,0,0,0)).Padding(0)[Box];
}
TSharedRef<SWidget> Icon(UTexture2D* Texture,float Size,bool bTile)
{
    if(!bTile)return IconImage(Texture,Size);
    // Item and spell art in a square gold-hairline frame (no coloured tiles).
    return SNew(SKitBox).Radius(0).Fill(FLinearColor(0,0,0,.35f)).Edge(Color::Stroke()).Padding(FMargin(Size*.08f))[IconImage(Texture,Size*.84f)];
}
TSharedRef<SWidget> Pressable(TSharedRef<SWidget> Content,TFunction<void()> OnTap,TFunction<void()> OnLongPress,float Radius,bool bFilled)
{
    auto P=SNew(SKitPressable).Radius(FMath::Min(Radius,4.f)).Filled(bFilled)[Content];
    P->OnTap=MoveTemp(OnTap);P->OnLongPress=MoveTemp(OnLongPress);
    return P;
}
TSharedRef<SWidget> Button(const FString& Label,TFunction<void()> OnTap,EButton Style,bool bEnabled,float Height)
{
    if(Style==EButton::Primary)
    {
        // Chamfered violet plate with a serif label (the concept's "Enter Dereth").
        auto Holder=MakeShared<TWeakPtr<SKitPressable>>();
        auto Plate=SNew(SKitChamfer).Cut(FMath::Clamp(Height*.22f,6.f,14.f))
            .Fill_Lambda([Holder,bEnabled]()
            {
                if(!bEnabled)return Color::Primary().CopyWithNewOpacity(.35f);
                auto Pin=Holder->Pin();
                return Pin && Pin->IsActive()?FLinearColor(FColor(0x82,0x6F,0xF2)):Color::Primary();
            })
            [SNew(SBox).HeightOverride(Height).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(28,0))
                [Text(Label,Font::Serif(2,Height>=52?22.f:19.f),bEnabled?Color::OnAccent():Color::OnAccent().CopyWithNewOpacity(.6f))]];
        auto P=SNew(SKitPressable).Radius(0).Filled(false)[Plate];
        *Holder=P;
        if(bEnabled)P->OnTap=MoveTemp(OnTap);
        return P;
    }
    // Everything else is a word in small capitals: violet to act, red to destroy.
    const FLinearColor C=!bEnabled?Color::Disabled():Style==EButton::Destructive?Color::Danger():Color::Accent();
    auto Line=SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[CapsText(Label,C,12)];
    if(Style==EButton::Secondary)Line->AddSlot().AutoHeight().HAlign(HAlign_Fill).Padding(0,5,0,0)[Hairline(bEnabled?Color::Accent().CopyWithNewOpacity(.6f):Color::Disabled(),1)];
    auto P=SNew(SKitPressable).Radius(0).Filled(false)
        [SNew(SBox).HeightOverride(Height).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(16,0))[Line]];
    if(bEnabled)P->OnTap=MoveTemp(OnTap);
    return P;
}
TSharedRef<SWidget> Chip(const FString& Label,bool bSelected,TFunction<void()> OnTap)
{
    // A word with a violet underline when chosen (44 visible + 8 padding = a 60-unit target).
    auto P=SNew(SKitPressable).Radius(0).Filled(false).HitPad(FMargin(0,8))
        [SNew(SBox).HeightOverride(44).VAlign(VAlign_Center).Padding(FMargin(10,0))[SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight()[CapsText(Label,bSelected?Color::Label():Color::Accent(),11)]
            +SVerticalBox::Slot().AutoHeight().Padding(0,5,0,0)[Hairline(bSelected?Color::Accent():FLinearColor::Transparent,2)]]];
    P->OnTap=MoveTemp(OnTap);
    return P;
}
TSharedRef<SWidget> Segmented(const TArray<FString>& Items,int32 Selected,TFunction<void(int32)> OnSelect)
{
    // Tabs as words: the chosen one in parchment with a violet underline.
    auto Row_=SNew(SHorizontalBox);
    for(int32 I=0;I<Items.Num();++I)
    {
        const bool On=I==Selected;
        auto Cell=SNew(SKitPressable).Radius(0).Filled(false)
            [SNew(SBox).HeightOverride(48).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(4,0))[SNew(SVerticalBox)
                +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[CapsText(Items[I],On?Color::Label():Color::Accent(),Items.Num()>5?10.f:11.f)]
                +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Fill).Padding(0,6,0,0)[Hairline(On?Color::Accent():FLinearColor::Transparent,2)]]];
        Cell->OnTap=[OnSelect,I](){Haptic(EHaptic::Selection);OnSelect(I);};
        Row_->AddSlot().FillWidth(FMath::Max(1.f,Items[I].Len()/3.f))[Cell];
    }
    return SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight()[Row_]
        +SVerticalBox::Slot().AutoHeight()[Hairline(Color::Separator(),1)];
}
TSharedRef<SWidget> Switch(bool bOn,TFunction<void()> OnToggle,bool bEnabled)
{
    // A hairline track with a square knob; violet when on. 60-unit touch area.
    const FLinearColor Edge=!bEnabled?Color::Disabled():bOn?Color::Accent():Color::Tertiary();
    auto Knob=SNew(SBox).WidthOverride(16).HeightOverride(16)[SNew(SKitBox).Radius(0).Fill(bOn && bEnabled?Color::Accent():Edge)];
    auto Track=SNew(SKitBox).Radius(0).Fill(bOn?Color::AccentFill():FLinearColor::Transparent).Edge(Edge).Padding(FMargin(4))
        [SNew(SBox).WidthOverride(36).HeightOverride(16).HAlign(bOn?HAlign_Right:HAlign_Left)[Knob]];
    auto P=SNew(SKitPressable).Radius(0).Filled(false).HitPad(FMargin(0,16))[Track];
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
        const FSlateRoundedBoxBrush Bar(FLinearColor::White,0.f);
        // A violet square thumb on a violet track: sliders are things you drag.
        const FSlateRoundedBoxBrush Thumb(Color::Accent(),0.f,Color::Ink(),2.f,FVector2D(24,24));
        S.SetNormalBarImage(Bar).SetHoveredBarImage(Bar).SetDisabledBarImage(Bar);
        S.SetNormalThumbImage(Thumb).SetHoveredThumbImage(Thumb).SetDisabledThumbImage(Thumb);
        S.SetBarThickness(3.f);
        return S;
    }();
    return Style;
}
}
TSharedRef<SWidget> Slider(float Value,TFunction<void(float)> OnChanged)
{
    return SNew(SBox).HeightOverride(60).Padding(FMargin(4,0))[SNew(SSlider).Style(&KitSliderStyle()).Value(Value)
        .SliderBarColor(FLinearColor(FColor(0xB4,0xA8,0xFF,0x80))).OnValueChanged_Lambda([OnChanged](float V){OnChanged(V);})];
}
TSharedRef<SWidget> SliderBound(TAttribute<float> Value,TFunction<void(float)> OnChanged,TFunction<void()> OnEnd,int32 Steps)
{
    auto S=SNew(SSlider).Style(&KitSliderStyle()).Value(Value).SliderBarColor(FLinearColor(FColor(0xB4,0xA8,0xFF,0x80)))
        .OnValueChanged_Lambda([OnChanged](float V){if(OnChanged)OnChanged(V);})
        .OnMouseCaptureEnd_Lambda([OnEnd](){if(OnEnd)OnEnd();})
        .OnControllerCaptureEnd_Lambda([OnEnd](){if(OnEnd)OnEnd();});
    if(Steps>0)S->SetStepSize(1.f/Steps);
    return SNew(SBox).HeightOverride(60).Padding(FMargin(4,0))[S];
}
FString Short(int64 Value)
{
    if(Value>=10000000)return FString::Printf(TEXT("%lldm"),Value/1000000);
    if(Value>=1000000)return FString::Printf(TEXT("%.1fm"),Value/1e6).Replace(TEXT(".0m"),TEXT("m"));
    if(Value>=10000)return FString::Printf(TEXT("%lldk"),Value/1000);
    return FString::Printf(TEXT("%lld"),Value);
}
TSharedRef<SWidget> Stepper(const FString& Value,TFunction<void()> OnMinus,TFunction<void()> OnPlus,bool bCanMinus,bool bCanPlus,TFunction<void()> OnPlusLong)
{
    // ‹ value ›: violet serif arrows around the value.
    auto Half=[](bool bRight,bool Enabled,TFunction<void()> Tap,TFunction<void()> Long)
    {
        auto P=SNew(SKitPressable).Radius(0).Filled(false)
            [SNew(SBox).WidthOverride(48).HeightOverride(48).HAlign(HAlign_Center).VAlign(VAlign_Center)
                [SNew(SBox).WidthOverride(14).HeightOverride(22)[SNew(SKitChevron).Right(bRight).Color(Enabled?Color::Accent():Color::Disabled())]]];
        if(Enabled){P->OnTap=MoveTemp(Tap);P->OnLongPress=MoveTemp(Long);}
        return P;
    };
    auto Row_=SNew(SHorizontalBox)+SHorizontalBox::Slot().AutoWidth()[Half(false,bCanMinus,MoveTemp(OnMinus),nullptr)];
    // A fixed value cell, so the arrows stay in one column down a list.
    if(!Value.IsEmpty())Row_->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(2,0)[SNew(SBox).WidthOverride(120).HAlign(HAlign_Center)[Text(Value,Font::Serif(1,20),Color::Label())]];
    Row_->AddSlot().AutoWidth()[Half(true,bCanPlus,MoveTemp(OnPlus),MoveTemp(OnPlusLong))];
    return Row_;
}
TSharedRef<SWidget> Row(const FRow& R)
{
    auto Line=SNew(SHorizontalBox);
    // Selection: a gold diamond in the margin and a violet title.
    Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,10,0)[SNew(SBox).WidthOverride(10)[R.bSelected?Diamond(6,Color::Gold()):SNullWidget::NullWidget]];
    if(R.Icon && R.IconBackground)
        Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,14,0)[SNew(SKitBox).Radius(0).Fill(FLinearColor(0,0,0,.35f)).Edge(R.IconEdge.A>0?R.IconEdge:Color::Stroke())
            [SNew(SOverlay)+SOverlay::Slot().Padding(2)[IconImage(R.IconBackground,36)]+SOverlay::Slot().Padding(2)[IconImage(R.Icon,36)]]];
    else if(R.Icon)Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,14,0)[Icon(R.Icon,40)];
    auto Titles=SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight()[Text(R.Title,Font::Body(),R.TitleColor.A>0?R.TitleColor:R.bSelected?Color::Accent():Color::Label(),true)]; // wraps, never "…"
    if(!R.Subtitle.IsEmpty())Titles->AddSlot().AutoHeight().Padding(0,1,0,0)[Text(R.Subtitle,Font::Subhead(),Color::Tertiary())];
    Line->AddSlot().FillWidth(1).VAlign(VAlign_Center)[Titles];
    if(R.Accessory)Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10,0,0,0)[R.Accessory.ToSharedRef()];
    else if(!R.Trailing.IsEmpty())Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10,0,0,0)[Text(R.Trailing,Font::Serif(1,19),R.TrailingColor.A>0?R.TrailingColor:Color::Secondary())];
    if(R.bChevron)Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12,0,0,0)[Text(TEXT("›"),Font::Serif(1,26),Color::Accent())];
    auto Body=SNew(SBox).MinDesiredHeight(R.Subtitle.IsEmpty()?RowHeight:RowHeight+10).VAlign(VAlign_Center).Padding(FMargin(4,4,8,4))[Line];
    if(!R.OnTap && !R.OnLongPress)return Body;
    auto P=SNew(SKitPressable).Radius(0).Filled(false)[Body];
    P->OnTap=R.OnTap;P->OnLongPress=R.OnLongPress;
    return P;
}
TSharedRef<SWidget> Section(const FString& Header,const TArray<TSharedRef<SWidget>>& Rows,const FString& Footer)
{
    // A small-capitals label over a gold hairline, rows divided by faint rules, no card.
    auto Box=SNew(SVerticalBox);
    if(!Header.IsEmpty())
    {
        Box->AddSlot().AutoHeight().Padding(4,18,4,8)[CapsText(Header,Color::Tertiary(),11)];
        Box->AddSlot().AutoHeight()[Hairline(Color::Stroke(),1)];
    }
    for(int32 I=0;I<Rows.Num();++I)
    {
        if(I>0)Box->AddSlot().AutoHeight().Padding(24,0,0,0)[Hairline(Color::Separator(),1)];
        Box->AddSlot().AutoHeight()[Rows[I]];
    }
    if(!Footer.IsEmpty())Box->AddSlot().AutoHeight().Padding(4,8,4,0)[Text(Footer,Font::Italic(17),Color::Secondary(),true)];
    Box->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(8)];
    return Box;
}
TSharedRef<SWidget> GridCell(UTexture2D* Background,UTexture2D* IconTexture,const FString& Badge,TAttribute<bool> bSelected,float Size,TFunction<void()> OnTap,TFunction<void()> OnLongPress,FLinearColor Edge)
{
    auto Overlay=SNew(SOverlay)
        +SOverlay::Slot().Padding(Size*.1f)[IconImage(Background,Size*.8f)]
        +SOverlay::Slot().Padding(Size*.1f)[IconImage(IconTexture,Size*.8f)];
    if(!Badge.IsEmpty())Overlay->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(3,0,4,1)
        [SNew(STextBlock).Text(FText::FromString(Badge)).Font(FCoreStyle::GetDefaultFontStyle("Bold",Font::Scaled(10))).ColorAndOpacity(Color::Label()).ShadowOffset(FVector2D(1,1)).ShadowColorAndOpacity(FLinearColor(0,0,0,.9f))];
    // Square slot with a gold hairline; violet when chosen; an item's own edge colour otherwise.
    const FLinearColor Ring=Edge.A>0?Edge:Color::Stroke();
    auto Cell=SNew(SKitPressable).Radius(0).Filled(false)
        [SNew(SKitBox).Radius(0).Fill(FLinearColor(0,0,0,.45f)).Edge_Lambda([bSelected,Ring](){return bSelected.Get()?Color::Accent():Ring;})[SNew(SBox).WidthOverride(Size).HeightOverride(Size)[Overlay]]];
    Cell->OnTap=MoveTemp(OnTap);Cell->OnLongPress=MoveTemp(OnLongPress);
    return Cell;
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
        const float E=1-FMath::Pow(1-T,3);
        SetRenderTransform(FSlateRenderTransform(FVector2D(FMath::Lerp(From,To,E)*Width,0)));
        SetRenderOpacity(bFadeIn?FMath::Lerp(.0f,1.f,E):bFadeOut?1-E:1.f);
    }
    float From=0,To=0,Duration=.3f,Width=600;double Start=0;bool bPlaying=false,bFadeIn=false,bFadeOut=false;
};

/** Drag right to dismiss a side sheet (on the edge handle). */
class SKitSwipe : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SKitSwipe){}SLATE_DEFAULT_SLOT(FArguments,Content)SLATE_END_ARGS()
    TFunction<void()> OnDismiss;
    void Construct(const FArguments& A){ChildSlot[A._Content.Widget];}
    FReply Begin(FVector2D P){bDown=true;Start=P;return FReply::Handled().CaptureMouse(AsShared());}
    FReply Move(FVector2D P){return bDown?FReply::Handled():FReply::Unhandled();}
    FReply End(FVector2D P)
    {
        if(!bDown)return FReply::Unhandled();bDown=false;
        if(float(P.X-Start.X)>90 && OnDismiss){Haptic(EHaptic::Light);OnDismiss();}
        return FReply::Handled().ReleaseMouseCapture();
    }
    FReply OnTouchStarted(const FGeometry&,const FPointerEvent& E)override{return Begin(E.GetScreenSpacePosition());}
    FReply OnTouchMoved(const FGeometry&,const FPointerEvent& E)override{return Move(E.GetScreenSpacePosition());}
    FReply OnTouchEnded(const FGeometry&,const FPointerEvent& E)override{return End(E.GetScreenSpacePosition());}
    FReply OnMouseButtonDown(const FGeometry&,const FPointerEvent& E)override{return E.GetEffectingButton()==EKeys::LeftMouseButton?Begin(E.GetScreenSpacePosition()):FReply::Unhandled();}
    FReply OnMouseMove(const FGeometry&,const FPointerEvent& E)override{return Move(E.GetScreenSpacePosition());}
    FReply OnMouseButtonUp(const FGeometry&,const FPointerEvent& E)override{return End(E.GetScreenSpacePosition());}
    void OnMouseCaptureLost(const FCaptureLostEvent&)override{bDown=false;}
private:
    bool bDown=false;FVector2D Start=FVector2D::ZeroVector;
};
}

TSharedRef<SWidget> Sheet(const FString& Title,const FString& Subtitle,TSharedRef<SWidget> Body,TFunction<void()> OnClose,TSharedPtr<SWidget> HeaderAccessory,bool bScroll,FMargin SafeInsets,
    const FString& BackLabel,TFunction<void()> OnBack,int32 BodyMotion,TSharedPtr<SScrollBox>* OutScroll)
{
    // Navigation: ‹ back in violet, the accessory, CLOSE; then a serif title over a gold rule.
    auto Nav=SNew(SHorizontalBox);
    if(OnBack)
    {
        auto Back=SNew(SKitPressable).Radius(0).Filled(false).HitPad(FMargin(0,8))
            [SNew(SBox).HeightOverride(44).VAlign(VAlign_Center).Padding(FMargin(0,0,10,0))[SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,6,2)[Text(TEXT("‹"),Font::Serif(1,30),Color::Accent())]
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[CapsText(BackLabel,Color::Accent(),11)]]];
        Back->OnTap=OnBack;
        Nav->AddSlot().AutoWidth()[Back];
    }
    Nav->AddSlot().FillWidth(1)[SNullWidget::NullWidget];
    if(HeaderAccessory)Nav->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8,0)[HeaderAccessory.ToSharedRef()];
    if(OnClose)
    {
        auto Done=SNew(SKitPressable).Radius(0).Filled(false).HitPad(FMargin(0,8))
            [SNew(SBox).HeightOverride(44).VAlign(VAlign_Center).Padding(FMargin(12,0,0,0))[CapsText(TEXT("Close"),Color::Accent(),11)]];
        Done->OnTap=OnClose;
        Nav->AddSlot().AutoWidth()[Done];
    }
    auto Titles=SNew(SVerticalBox)+SVerticalBox::Slot().AutoHeight()[Text(Title,Font::LargeTitle(),Color::Label())];
    if(!Subtitle.IsEmpty())Titles->AddSlot().AutoHeight().Padding(0,2,0,0)[Text(Subtitle,Font::Italic(18),Color::Secondary())];
    Titles->AddSlot().AutoHeight().Padding(0,10,0,0)[Ornament(120)];
    TSharedRef<SWidget> Content=Body;
    if(bScroll)
    {
        auto Scroll=SNew(SScrollBox).Style(&FadeScrollStyle()).ScrollBarThickness(FVector2D(3,3))+SScrollBox::Slot().Padding(0,0,0,24)[Body];
        if(OutScroll)*OutScroll=Scroll;
        Content=Scroll;
    }
    // No title: the page's own header does the job (the iPhone map needs the height).
    auto Stack=SNew(SVerticalBox);
    if(!Title.IsEmpty())Stack->AddSlot().AutoHeight().Padding(0,0,0,6)[Titles];
    Stack->AddSlot().FillHeight(1)[Content];
    auto Moving=SNew(SKitSlide)[Stack];
    if(BodyMotion)Moving->Play(BodyMotion>0?.35f:-.35f,0,.28f,true);
    auto Main=SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight().Padding(18,4,18+SafeInsets.Right,0)[Nav]
        +SVerticalBox::Slot().FillHeight(1).Padding(22,0,18+SafeInsets.Right,SafeInsets.Bottom)[Moving];
    // Left edge: a gold hairline you can drag right to dismiss.
    auto Handle=SNew(SKitSwipe)[SNew(SBox).WidthOverride(18).HAlign(HAlign_Left)[Hairline(Color::Stroke(),1,true)]];
    Handle->OnDismiss=OnClose;
    return SNew(SHorizontalBox)
        +SHorizontalBox::Slot().AutoWidth()[Handle]
        +SHorizontalBox::Slot().FillWidth(1)[Main];
}
TSharedRef<SWidget> SideSheet(TSharedRef<SWidget> Content,TSharedPtr<SWidget>* OutSlide,bool bPresent)
{
    auto Slide=SNew(SKitSlide)[SNew(SKitBox).Radius(0).Fill(Color::MaterialThick())[Content]];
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
    // Serif text on an underline (violet while typing); no box. The placeholder is drawn here in
    // Tertiary italics: the engine's hint text fades to about 2.8:1 on ink.
    static FEditableTextBoxStyle Style=[](){FEditableTextBoxStyle S=FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");
        const FSlateBrush None=*FCoreStyle::Get().GetBrush("NoBrush");S.SetBackgroundImageNormal(None).SetBackgroundImageHovered(None).SetBackgroundImageFocused(None).SetBackgroundImageReadOnly(None);
        S.SetForegroundColor(FSlateColor(FLinearColor::White));S.SetFocusedForegroundColor(FSlateColor(FLinearColor::White));
        S.SetPadding(FMargin(2,0));return S;}();
    auto Box=SNew(SEditableTextBox).Style(&Style).Font(Font::Serif(0,Height>=52?24.f:21.f)).Text(FText::FromString(Value))
        .ForegroundColor(Color::Label()).IsPassword(bSecret).SelectAllTextWhenFocused(false)
        .OnTextChanged_Lambda([OnChanged](const FText& T){if(OnChanged)OnChanged(T.ToString());})
        .OnTextCommitted_Lambda([OnCommit](const FText&,ETextCommit::Type Type){if(OnCommit && Type==ETextCommit::OnEnter)OnCommit();});
    TWeakPtr<SEditableTextBox> Weak=Box;
    // Smaller italics than typed text, so an empty field never reads as filled in.
    auto Placeholder=SNew(STextBlock).Text(FText::FromString(Hint)).Font(Font::Italic(Height>=52?19.f:17.f)).ColorAndOpacity(Color::Tertiary())
        .Visibility_Lambda([Weak](){auto P=Weak.Pin();return P && P->GetText().IsEmpty()?EVisibility::HitTestInvisible:EVisibility::Collapsed;});
    return SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(Height-6).VAlign(VAlign_Center)[SNew(SOverlay)
            +SOverlay::Slot().VAlign(VAlign_Center).Padding(4,0,0,0)[Placeholder]
            +SOverlay::Slot().VAlign(VAlign_Center)[Box]]]
        +SVerticalBox::Slot().AutoHeight()[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(0)
            .BorderBackgroundColor_Lambda([Weak](){auto P=Weak.Pin();return FSlateColor(P && P->HasKeyboardFocus()?Color::Accent():Color::Accent().CopyWithNewOpacity(.7f));})
            [SNew(SBox).HeightOverride_Lambda([Weak](){auto P=Weak.Pin();return FOptionalSize((P && P->HasKeyboardFocus()?2.f:1.f)*(ACEMobile::IsDesktopUI()?1.6f:1.3f));})]];
}
TSharedRef<SWidget> ToolButton(const FString& Glyph,const FString& Help,TFunction<void()> OnClick,float Size,bool bSelected)
{
    auto P=SNew(SKitPressable).Radius(0).Filled(false)
        [SNew(SBox).WidthOverride(Size).HeightOverride(Size).HAlign(HAlign_Center).VAlign(VAlign_Center)
            [Text(Glyph,Font::Serif(1,24),bSelected?Color::Accent():Color::Label())]];
    P->OnTap=MoveTemp(OnClick);
    if(!Help.IsEmpty())P->SetToolTipText(FText::FromString(KeyGlyphs(Help)));
    return P;
}
namespace
{
    /** Two crossed strokes (drawn, so it doesn't depend on a font having the glyph). */
    class SKitCross : public SLeafWidget
    {
    public:
        SLATE_BEGIN_ARGS(SKitCross){}SLATE_ARGUMENT(float,Size)SLATE_ARGUMENT(FLinearColor,Color)SLATE_END_ARGS()
        void Construct(const FArguments& A){Size=A._Size;Color=A._Color;}
        virtual FVector2D ComputeDesiredSize(float)const override{return FVector2D(Size,Size);}
        virtual int32 OnPaint(const FPaintArgs&,const FGeometry& Geo,const FSlateRect&,FSlateWindowElementList& Out,int32 Layer,const FWidgetStyle& Style,bool)const override
        {
            const FVector2D S=Geo.GetLocalSize();const float In=1.5f;
            const FLinearColor C=Color*Style.GetColorAndOpacityTint();
            FSlateDrawElement::MakeLines(Out,Layer,Geo.ToPaintGeometry(),TArray<FVector2D>{{In,In},{S.X-In,S.Y-In}},ESlateDrawEffect::None,C,true,2.4f);
            FSlateDrawElement::MakeLines(Out,Layer,Geo.ToPaintGeometry(),TArray<FVector2D>{{S.X-In,In},{In,S.Y-In}},ESlateDrawEffect::None,C,true,2.4f);
            return Layer;
        }
    private:
        float Size=16;FLinearColor Color=FLinearColor::White;
    };
}
TSharedRef<SWidget> CloseButton(TFunction<void()> OnClick)
{
    auto P=SNew(SKitPressable).Radius(ControlRadius).Filled(false)
        [SNew(SBox).WidthOverride(52).HeightOverride(52).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SKitCross).Size(20).Color(Color::Label())]];
    P->OnTap=MoveTemp(OnClick);
    P->SetToolTipText(FText::FromString(KeyGlyphs(TEXT("Close  Esc"))));
    return P;
}
TSharedRef<SWidget> BackLink(const FString& To,TFunction<void()> OnClick,const FString& Help)
{
    // The chevron and the destination, in the press colour, so it reads as navigation and
    // never as one of the page's actions.
    auto P=SNew(SKitPressable).Radius(ControlRadius).Filled(false).HitPad(FMargin(0,2))
        [SNew(SBox).MinDesiredHeight(34).VAlign(VAlign_Center).Padding(FMargin(4,0,10,0))[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,6,2)[Text(TEXT("‹"),Font::Serif(1,26),Color::Accent())]
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(To,Font::Serif(1,19),Color::Accent())]]];
    P->OnTap=MoveTemp(OnClick);
    P->SetToolTipText(FText::FromString(KeyGlyphs(Help.IsEmpty()?TEXT("Back to ")+To:Help)));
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
    return SNew(SBox).WidthOverride(340)[Material(SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight().Padding(12,10,12,4)[CapsText(Title,Color::Tertiary(),10)]
        +SVerticalBox::Slot().AutoHeight()[Section(FString(),Rows)],2,FMargin(6),false,Color::MaterialThick())];
}
}
