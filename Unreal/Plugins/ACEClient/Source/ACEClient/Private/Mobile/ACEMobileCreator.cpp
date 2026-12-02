// Character creation for iPhone and the Mac interface, in the codex style of the interface
// concept: a chapter rail (Mac) or step row (iPhone), the live character on a pool of light,
// and one chapter at a time: Heritage, Profession, Attributes (a hexagon you drag), Skills
// (tiers chosen directly), Appearance, Name. The rules are retail CharGen's
// (FACECharacterCreation); retail art comes from the DAT.
// Design: Docs/macOS/DESIGN.md ("Launcher and character creation").
#include "Mobile/ACEMobileWidget.h"
#include "Mobile/ACEMobileKit.h"
#include "Mobile/ACEMobileSafeArea.h"
#include "ACECharacterCreation.h"
#include "ACECharacterAppearanceComponent.h"
#include "ACELobbyArt.h"
#include "ACEPlayerController.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACESession.h"
#include "UI/ACECaptureImage.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"

namespace K=ACEMobileKit;

namespace
{
const TCHAR* const StepNames[]={TEXT("Heritage"),TEXT("Profession"),TEXT("Attributes"),TEXT("Skills"),TEXT("Appearance"),TEXT("Name")};
const TCHAR* const Roman[]={TEXT("I"),TEXT("II"),TEXT("III"),TEXT("IV"),TEXT("V"),TEXT("VI")};
const TCHAR* const AttributeNames[]={TEXT("Strength"),TEXT("Endurance"),TEXT("Coordination"),TEXT("Quickness"),TEXT("Focus"),TEXT("Self")};
const TCHAR* const AttributeShort[]={TEXT("Str"),TEXT("End"),TEXT("Coord"),TEXT("Quick"),TEXT("Focus"),TEXT("Self")};

/** Drag sideways on the preview to turn the character (mouse or finger). */
class SCreatorTurntable : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SCreatorTurntable){}SLATE_DEFAULT_SLOT(FArguments,Content)SLATE_END_ARGS()
    TFunction<void(float)> OnTurn;
    void Construct(const FArguments& A){ChildSlot[A._Content.Widget];}
    FReply Begin(FVector2D P){bDown=true;Last=P;return FReply::Handled().CaptureMouse(AsShared());}
    FReply Move(FVector2D P){if(!bDown)return FReply::Unhandled();if(OnTurn)OnTurn(float(P.X-Last.X)*.6f);Last=P;return FReply::Handled();}
    FReply End(){if(!bDown)return FReply::Unhandled();bDown=false;return FReply::Handled().ReleaseMouseCapture();}
    FReply OnMouseButtonDown(const FGeometry&,const FPointerEvent& E)override{return Begin(E.GetScreenSpacePosition());}
    FReply OnMouseMove(const FGeometry&,const FPointerEvent& E)override{return Move(E.GetScreenSpacePosition());}
    FReply OnMouseButtonUp(const FGeometry&,const FPointerEvent&)override{return End();}
    FReply OnTouchStarted(const FGeometry&,const FPointerEvent& E)override{return Begin(E.GetScreenSpacePosition());}
    FReply OnTouchMoved(const FGeometry&,const FPointerEvent& E)override{return Move(E.GetScreenSpacePosition());}
    FReply OnTouchEnded(const FGeometry&,const FPointerEvent&)override{return End();}
    void OnMouseCaptureLost(const FCaptureLostEvent&)override{bDown=false;}
    FCursorReply OnCursorQuery(const FGeometry&,const FPointerEvent&)const override{return FCursorReply::Cursor(bDown?EMouseCursor::GrabHandClosed:EMouseCursor::GrabHand);}
private:
    bool bDown=false;FVector2D Last=FVector2D::ZeroVector;
};

/** The attribute web: six axes, the shape of your attributes, and a handle on each corner to
 *  drag along its axis (10 at the centre ring, 100 at the rim). */
class SAttributeWeb : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SAttributeWeb):_Size(FVector2D(560,520)){}SLATE_ARGUMENT(FVector2D,Size)SLATE_END_ARGS()
    TFunction<int32(int32)> Get;
    TFunction<void(int32,int32)> Set;
    TFunction<bool(int32)> Locked;
    TFunction<void()> OnEnd;
    void Construct(const FArguments& A){Size=A._Size;}
    FVector2D ComputeDesiredSize(float)const override{return Size;}
    FVector2D Center(const FGeometry& G)const{const FVector2D S=G.GetLocalSize();return FVector2D(S.X*.5,S.Y*.5);}
    /** As large as the box allows, leaving room for the value labels beside the corners. */
    float Radius(const FGeometry& G)const
    {
        const FVector2D S=G.GetLocalSize();const float LabelW=float(FMath::Clamp(S.X*.22,110.0,190.0));
        return FMath::Max(40.f,FMath::Min(float(S.Y*.5)-18.f,(float(S.X*.5)-LabelW-14.f)/.87f));
    }
    FVector2D Dir(int32 I)const{const float A=FMath::DegreesToRadians(-90.f+60.f*I);return FVector2D(FMath::Cos(A),FMath::Sin(A));}
    FVector2D Point(const FGeometry& G,int32 I,float V)const{const float R=Radius(G);return Center(G)+Dir(I)*(R*.12f+R*.88f*(V-10.f)/90.f);}
    int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& Out,int32 Layer,const FWidgetStyle&,bool)const override
    {
        const bool Desktop=ACEMobile::IsDesktopUI();
        auto Ring=[&](float V){TArray<FVector2D> P;for(int32 I=0;I<=6;++I)P.Add(Point(G,I%6,V));return P;};
        // Rings at 40, 70 and 100 and the six axes, as hairlines.
        for(float V:{40.f,70.f,100.f})FSlateDrawElement::MakeLines(Out,Layer,G.ToPaintGeometry(),Ring(V),ESlateDrawEffect::None,V>=100.f?K::Color::Stroke():K::Color::Separator().CopyWithNewOpacity(.14f),true,Desktop?1.6f:1.3f);
        for(int32 I=0;I<6;++I)FSlateDrawElement::MakeLines(Out,Layer,G.ToPaintGeometry(),{Center(G),Point(G,I,100)},ESlateDrawEffect::None,K::Color::Stroke(),true,Desktop?1.6f:1.3f);
        if(!Get)return Layer+1;
        // Your shape: a violet wash and outline.
        TArray<FVector2D> Shape;for(int32 I=0;I<6;++I)Shape.Add(Point(G,I,float(Get(I))));
        {
            const FSlateRenderTransform& T=G.GetAccumulatedRenderTransform();
            const FColor Fill(0x6F,0x5B,0xEA,0x48);
            TArray<FSlateVertex> Verts;TArray<SlateIndex> Idx;
            Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(T,FVector2f(Center(G)),FVector2f(.5f,.5f),Fill));
            for(const FVector2D& P:Shape)Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(T,FVector2f(P),FVector2f(0,0),Fill));
            for(int32 I=0;I<6;++I){Idx.Add(0);Idx.Add(1+I);Idx.Add(1+(I+1)%6);}
            static const FSlateBrush* White=FCoreStyle::Get().GetBrush("WhiteBrush");
            const FSlateResourceHandle Handle=FSlateApplication::Get().GetRenderer()->GetResourceHandle(*White);
            FSlateDrawElement::MakeCustomVerts(Out,Layer+1,Handle,Verts,Idx,nullptr,0,0);
        }
        TArray<FVector2D> Outline=Shape;Outline.Add(Shape[0]);
        FSlateDrawElement::MakeLines(Out,Layer+2,G.ToPaintGeometry(),Outline,ESlateDrawEffect::None,K::Color::Accent(),true,Desktop?3.f:2.f);
        const TSharedRef<FSlateFontMeasure> Measure=FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
        const FSlateFontInfo NumFont=K::Font::Serif(2,Desktop?46.f:30.f),NameFont=K::Font::Caps(Desktop?11.f:9.5f);
        for(int32 I=0;I<6;++I)
        {
            // Handle: a violet diamond with an ink heart (parchment while dragged, faint when locked).
            const bool Lock=Locked && Locked(I);
            const FVector2D P=Shape[I];const float Hs=Desktop?19.f:17.f,Edge=Desktop?4.f:3.5f;
            const FLinearColor HandleColor=Drag==I?K::Color::Label():Lock?K::Color::Disabled():K::Color::Accent();
            Diamond(Out,Layer+3,G,P,Hs,HandleColor.ToFColor(true));
            Diamond(Out,Layer+4,G,P,Hs-Edge,Drag==I?K::Color::Accent().ToFColor(true):K::Color::Ink().ToFColor(true));
            // The value and name beside the rim corner (to the right of the top and bottom ones).
            const FVector2D D=Dir(I),Rim=Point(G,I,100);
            const FString Num=FString::FromInt(Get(I)),Name=FString(AttributeNames[I]).ToUpper()+(Lock?TEXT(" · LOCKED"):TEXT(""));
            // (Values sit beyond the rim with room for the handle when a value is 100.)
            const FVector2D NS=Measure->Measure(Num,NumFont),MS=Measure->Measure(Name,NameFont);
            const float Gap=(Desktop?19.f:17.f)+(Desktop?18.f:12.f);
            const bool Left=D.X<-.2;
            auto X=[&](const FVector2D& Sz){return float(Left?Rim.X-Gap-Sz.X:Rim.X+Gap);};
            const float Hgt=float(NS.Y*.8+MS.Y);
            const float Top=float(Rim.Y-Hgt*.5);
            FSlateDrawElement::MakeText(Out,Layer+5,G.ToPaintGeometry(FVector2f(NS),FSlateLayoutTransform(FVector2f(X(NS),Top))),Num,NumFont,ESlateDrawEffect::None,Lock?K::Color::Secondary():K::Color::Label());
            FSlateDrawElement::MakeText(Out,Layer+5,G.ToPaintGeometry(FVector2f(MS),FSlateLayoutTransform(FVector2f(X(MS),Top+float(NS.Y*.8)))),Name,NameFont,ESlateDrawEffect::None,K::Color::Tertiary());
        }
        return Layer+6;
    }
    static void Diamond(FSlateWindowElementList& Out,int32 Layer,const FGeometry& G,FVector2D P,float H,FColor C)
    {
        const FSlateRenderTransform& T=G.GetAccumulatedRenderTransform();
        TArray<FSlateVertex> V;TArray<SlateIndex> I={0,1,2,0,2,3};
        for(const FVector2D& O:{FVector2D(0,-H),FVector2D(H,0),FVector2D(0,H),FVector2D(-H,0)})V.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(T,FVector2f(P+O),FVector2f(.5f,.5f),C));
        static const FSlateBrush* White=FCoreStyle::Get().GetBrush("WhiteBrush");
        FSlateDrawElement::MakeCustomVerts(Out,Layer,FSlateApplication::Get().GetRenderer()->GetResourceHandle(*White),V,I,nullptr,0,0);
    }
    FReply Begin(const FGeometry& G,FVector2D Screen)
    {
        if(!Get)return FReply::Unhandled();
        const FVector2D P=G.AbsoluteToLocal(Screen);
        // The nearest handle within reach (generous for a finger).
        int32 Best=INDEX_NONE;double BestD=FMath::Square(ACEMobile::IsDesktopUI()?50.f:40.f);
        for(int32 I=0;I<6;++I){if(Locked && Locked(I))continue;const double D=FVector2D::DistSquared(P,Point(G,I,float(Get(I))));if(D<BestD){BestD=D;Best=I;}}
        if(Best==INDEX_NONE)return FReply::Unhandled();
        Drag=Best;Move(G,Screen);
        return FReply::Handled().CaptureMouse(AsShared());
    }
    FReply Move(const FGeometry& G,FVector2D Screen)
    {
        if(Drag==INDEX_NONE)return FReply::Unhandled();
        const FVector2D P=G.AbsoluteToLocal(Screen)-Center(G);const float R=Radius(G);
        const float T=float(((P|Dir(Drag))-R*.12f)/(R*.88f));
        if(Set)Set(Drag,FMath::RoundToInt(10+90*FMath::Clamp(T,0.f,1.f)));
        return FReply::Handled();
    }
    FReply End(){if(Drag==INDEX_NONE)return FReply::Unhandled();Drag=INDEX_NONE;if(OnEnd)OnEnd();return FReply::Handled().ReleaseMouseCapture();}
    FReply OnMouseButtonDown(const FGeometry& G,const FPointerEvent& E)override{return E.GetEffectingButton()==EKeys::LeftMouseButton?Begin(G,E.GetScreenSpacePosition()):FReply::Unhandled();}
    FReply OnMouseMove(const FGeometry& G,const FPointerEvent& E)override{return Move(G,E.GetScreenSpacePosition());}
    FReply OnMouseButtonUp(const FGeometry&,const FPointerEvent&)override{return End();}
    FReply OnTouchStarted(const FGeometry& G,const FPointerEvent& E)override{return Begin(G,E.GetScreenSpacePosition());}
    FReply OnTouchMoved(const FGeometry& G,const FPointerEvent& E)override{return Move(G,E.GetScreenSpacePosition());}
    FReply OnTouchEnded(const FGeometry&,const FPointerEvent&)override{return End();}
    void OnMouseCaptureLost(const FCaptureLostEvent&)override{if(Drag!=INDEX_NONE){Drag=INDEX_NONE;if(OnEnd)OnEnd();}}
    FCursorReply OnCursorQuery(const FGeometry&,const FPointerEvent&)const override{return FCursorReply::Cursor(Drag!=INDEX_NONE?EMouseCursor::GrabHandClosed:EMouseCursor::Default);}
private:
    FVector2D Size;int32 Drag=INDEX_NONE;
};

/** Round colour swatch; a gold ring marks the current colour. */
TSharedRef<SWidget> Swatch(FColor Color,bool bSelected,TFunction<void()> OnTap)
{
    auto Brush=MakeShared<FSlateRoundedBoxBrush>(FLinearColor(Color.WithAlpha(255)),2.f,bSelected?K::Color::Accent():FLinearColor(FColor(0xED,0xE4,0xCF,0x59)),bSelected?3.f:1.3f,FVector2f(30,30));
    const float Hit=ACEMobile::IsDesktopUI()?48.f:60.f;
    return K::Pressable(SNew(SBox).WidthOverride(Hit).HeightOverride(Hit).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SImage).Image_Lambda([Brush](){return &Brush.Get();})],MoveTemp(OnTap),nullptr,0,false);
}
/** Words in a row, the chosen one underlined in violet (Male / Female, Face / Full body). */
TSharedRef<SWidget> Words(const TArray<FString>& Items,int32 Selected,TFunction<void(int32)> Pick,float Size=12.f)
{
    auto Row=SNew(SHorizontalBox);
    for(int32 I=0;I<Items.Num();++I)
    {
        const bool On=I==Selected;
        Row->AddSlot().AutoWidth().Padding(0,0,28,0)[K::Pressable(SNew(SBox).MinDesiredHeight(ACEMobile::IsDesktopUI()?48.f:60.f).VAlign(VAlign_Center)[SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight()[K::CapsText(Items[I],On?K::Color::Label():K::Color::Accent(),Size)]
            +SVerticalBox::Slot().AutoHeight().Padding(0,6,0,0)[K::Hairline(On?K::Color::Accent():FLinearColor::Transparent,2)]],[Pick,I](){Pick(I);},nullptr,0,false)];
    }
    return Row;
}
/** A choice as a serif name, with the gold diamond when chosen and an optional italic note. */
/** "OlthoiAcid" -> "Olthoi Acid": some DAT names run words together. */
FString Display(const FString& Raw)
{
    FString Out;
    for(int32 I=0;I<Raw.Len();++I){if(I>0 && FChar::IsUpper(Raw[I]) && FChar::IsLower(Raw[I-1]))Out+=TEXT(" ");Out.AppendChar(Raw[I]);}
    return Out;
}
TSharedRef<SWidget> Choice(const FString& Name,bool bOn,float Size,TFunction<void()> Pick,const FString& Note=FString())
{
    // One of a list: the chosen one in Label with a violet diamond (the selection mark).
    auto Line=SNew(SHorizontalBox)
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,12,0)[SNew(SBox).WidthOverride(12).HAlign(HAlign_Center)[bOn?K::Diamond(7,K::Color::Accent()):SNullWidget::NullWidget]]
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[K::Text(Display(Name),K::Font::Serif(1,Size),bOn?K::Color::Label():K::Color::Secondary())];
    if(!Note.IsEmpty())Line->AddSlot().FillWidth(1).VAlign(VAlign_Center).Padding(14,2,0,0)[K::Text(Note,K::Font::Italic(Size*.68f),K::Color::Tertiary())];
    // 44 pt targets: 48 units on the Mac, 60 on the iPhone (about 0.73 pt per unit).
    return K::Pressable(SNew(SBox).MinDesiredHeight(FMath::Max(ACEMobile::IsDesktopUI()?48.f:60.f,Size*1.9f)).VAlign(VAlign_Center)[Line],MoveTemp(Pick),nullptr,0,false);
}
}

// ---------------------------------------------------------------- preview

TSharedRef<SWidget> UACEMobileWidget::CharacterPreview(){return CharacterPreview(FVector2D(225,300));}
void UACEMobileWidget::RotatePreview(float Degrees)
{
    CreationYaw=FMath::Fmod(CreationYaw+Degrees+360.f,360.f);
    if(!CreationActor)return;
    if(auto* Appearance=CreationActor->FindComponentByClass<UACECharacterAppearanceComponent>())
        if(auto* MeshRoot=Appearance->GetMeshRoot())MeshRoot->SetRelativeRotation(FRotator(0,CreationYaw,0));
    if(CreationCapture)CreationCapture->CaptureScene();
}

// ---------------------------------------------------------------- chapters

void UACEMobileWidget::ToggleOverallocation()
{
    if(!Creation)return;
    Creation->bAllowOverallocation=!Creation->bAllowOverallocation;
    if(Settings){Settings->bChargenOverallocate=Creation->bAllowOverallocation;Settings->SaveConfig();}
    if(!Creation->bAllowOverallocation)
    {
        if(Creation->AttributeCredits()<0)for(int32 I=0;I<6;++I)Creation->SetAttribute(I,Creation->Selection.Attributes[I]);
        if(Creation->SkillCredits()<0)Creation->SelectProfession(FMath::Max(0,Creation->Selection.Profession));
    }
    BuildPanel();
}

TSharedRef<SWidget> UACEMobileWidget::CreatorStep()
{
    const bool Desktop=ACEMobile::IsDesktopUI();
    auto Body=SNew(SVerticalBox);
    if(!Creation)return Body;
    auto& Model=*Creation;auto& Sel=Model.Selection;
    const auto* H=Model.Heritage();const auto* Sex=Model.Sex();
    auto Note=[&](const FString& Text){Body->AddSlot().AutoHeight().Padding(0,14,0,0)[K::Text(Text,K::Font::Italic(Desktop?19.f:16.f),K::Color::Secondary(),true)];};
    // Over-allocation (Attributes and Skills): remembered, and the server must allow it.
    auto Over=[&]()
    {
        const bool On=Model.bAllowOverallocation;
        Body->AddSlot().AutoHeight().Padding(0,0,0,4)[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[K::Pressable(SNew(SBox).MinDesiredHeight(44).VAlign(VAlign_Center)
                [K::CapsText(On?TEXT("Over-allocate · on"):TEXT("Over-allocate · off"),On?K::Color::Warning():K::Color::Accent(),10.5f)],[this](){ToggleOverallocation();},nullptr,0,false)]
            +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(18,0,0,0)[On?K::Text(TEXT("Your server must allow it: /modifybool chargen_allow_overallocation true"),K::Font::Italic(Desktop?16.f:13.f),K::Color::Tertiary(),true):SNullWidget::NullWidget]];
    };

    if(CreationTab==0)
    {
        if(H)
        {
            TArray<uint32> SexIds;H->Sexes.GetKeys(SexIds);SexIds.Sort();
            TArray<FString> Labels;int32 Current=0;
            for(int32 I=0;I<SexIds.Num();++I){Labels.Add(H->Sexes[SexIds[I]].Name);if(SexIds[I]==Sel.Sex)Current=I;}
            if(Labels.Num()>1)Body->AddSlot().AutoHeight()[Words(Labels,Current,[this,SexIds](int32 I){Creation->SelectSex(SexIds[I]);BuildPanel();})];
        }
        if(H && !Desktop)
        {
            FString Home;for(uint32 S:H->PrimaryStarts)if(Model.StartAreas.IsValidIndex(S)){Home=Model.StartAreas[S];break;}
            Body->AddSlot().AutoHeight().Padding(0,0,0,4)[K::Text(FString::Printf(TEXT("%d attribute points, %d skill credits%s."),H->AttributeCredits,H->SkillCredits,Home.IsEmpty()?TEXT(""):*(TEXT(", home ")+Home)),K::Font::Italic(16),K::Color::Secondary(),true)];
        }
        Body->AddSlot().AutoHeight().Padding(0,6,0,10)[K::Hairline(K::Color::Separator(),1)];
        TArray<uint32> Ids;Model.Heritages.GetKeys(Ids);Ids.Sort();
        const int32 Cols=Desktop?2:3;
        auto Grid=SNew(SUniformGridPanel).SlotPadding(FMargin(0,0,16,0));
        for(int32 I=0;I<Ids.Num();++I)
        {
            const uint32 Id=Ids[I];
            Grid->AddSlot(I%Cols,I/Cols)[SNew(SBox).MinDesiredWidth(Desktop?420.f:230.f)[Choice(Model.Heritages[Id].Name,Id==Sel.Heritage,Desktop?30.f:21.f,[this,Id](){Creation->SelectHeritage(Id);BuildPanel();})]];
        }
        Body->AddSlot().AutoHeight().HAlign(HAlign_Left)[Grid];
        if(H && Desktop)
        {
            FString Home;for(uint32 S:H->PrimaryStarts)if(Model.StartAreas.IsValidIndex(S)){Home=Model.StartAreas[S];break;}
            Note(FString::Printf(TEXT("%s begin with %d attribute points and %d skill credits%s."),*H->Name,H->AttributeCredits,H->SkillCredits,Home.IsEmpty()?TEXT(""):*(TEXT(", at home in ")+Home)));
        }
        return Body;
    }
    if(CreationTab==1)
    {
        if(!H)return Body;
        for(int32 I=0;I<H->Professions.Num();++I)
        {
            const auto& P=H->Professions[I];
            TArray<FString> Strong;for(int32 A=0;A<6;++A)if(P.Attributes[A]>=60)Strong.Add(AttributeShort[A]);
            const FString Detail=FString::Printf(TEXT("%s%s%d trained, %d specialized"),*FString::Join(Strong,TEXT(", ")),Strong.IsEmpty()?TEXT(""):TEXT(" · "),P.Trained.Num(),P.Specialized.Num());
            Body->AddSlot().AutoHeight()[Choice(P.Name,I==Sel.Profession,Desktop?30.f:21.f,[this,I](){Creation->SelectProfession(I);BuildPanel();},Detail)];
            Body->AddSlot().AutoHeight()[K::Hairline(K::Color::Separator(),1)];
        }
        Note(TEXT("A profession sets your attributes and skills. Change them in the next chapters; the closest profession follows your choices."));
        return Body;
    }
    if(CreationTab==2)
    {
        // The web on the left; over-allocation, locks and the hint beside it.
        auto Web=SNew(SAttributeWeb).Size(Desktop?FVector2D(900,760):FVector2D(480,380));
        Web->Get=[this](int32 I){return Creation?Creation->Selection.Attributes[I]:10;};
        Web->Set=[this](int32 I,int32 V){if(Creation)Creation->SetAttribute(I,V);};
        Web->Locked=[this](int32 I){return Creation && Creation->Selection.Locked[I];};
        Web->OnEnd=[this](){BuildPanel();};
        auto Side=SNew(SVerticalBox);
        const bool On=Model.bAllowOverallocation;
        Side->AddSlot().AutoHeight()[K::Pressable(SNew(SBox).MinDesiredHeight(44).VAlign(VAlign_Center)
            [K::CapsText(On?TEXT("Overspend: on"):TEXT("Overspend: off"),On?K::Color::Warning():K::Color::Accent(),10.5f)],[this](){ToggleOverallocation();},nullptr,0,false)];
        Side->AddSlot().AutoHeight().Padding(0,Desktop?24.f:10.f,0,2)[K::CapsText(TEXT("Lock"),K::Color::Tertiary(),10)];
        auto Locks=SNew(SUniformGridPanel).SlotPadding(FMargin(0,0,Desktop?28.f:18.f,0));
        for(int32 I=0;I<6;++I)
        {
            const bool L=Sel.Locked[I];
            auto Mark=SNew(SOverlay)+SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[K::Diamond(8,K::Color::Accent())];
            if(!L)Mark->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[K::Diamond(5,K::Color::Ink())];
            Locks->AddSlot(Desktop?0:I%2,Desktop?I:I/2)[K::Pressable(SNew(SBox).MinDesiredHeight(Desktop?48.f:60.f).VAlign(VAlign_Center)[SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,10,0)[SNew(SBox).WidthOverride(14).HeightOverride(14)[Mark]]
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[K::CapsText(AttributeShort[I],L?K::Color::Label():K::Color::Accent(),10.5f)]],
                [this,I](){Creation->Selection.Locked[I]=!Creation->Selection.Locked[I];BuildPanel();},nullptr,0,false)];
        }
        Side->AddSlot().AutoHeight().HAlign(HAlign_Left)[Locks];
        Side->AddSlot().AutoHeight().Padding(0,Desktop?24.f:10.f,0,0)[K::Text(On?TEXT("Drag a corner outward or in. Each attribute runs from 10 to 100; the server must allow over-allocation."):
            TEXT("Drag a corner outward; the unlocked others give way. Lock one to keep it where it is."),K::Font::Italic(Desktop?19.f:14.f),K::Color::Secondary(),true)];
        Body->AddSlot().AutoHeight()[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(1)[Web]
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Desktop?24.f:24.f,0,0,0)[SNew(SBox).WidthOverride(Desktop?320.f:210.f)[Side]]];
        return Body;
    }
    if(CreationTab==3)
    {
        TArray<uint32> Ids;Model.Skills.GetKeys(Ids);Ids.Sort([&](uint32 A,uint32 B){return Model.Skills[A].Name<Model.Skills[B].Name;});
        Over();
        const float PickW=Desktop?520.f:400.f;
        if(Model.SkillCredits()==0 && !Model.bAllowOverallocation)
            Body->AddSlot().AutoHeight().Padding(0,0,0,6)[K::Text(TEXT("All skill credits are spent. Set a skill back to Untrained to free its credits."),K::Font::Italic(Desktop?18.f:16.f),K::Color::Warning(),true)];
        const TCHAR* Tiers[]={TEXT("Untrained"),TEXT("Trained"),TEXT("Specialized")};
        for(uint32 Id:Ids)
        {
            const auto& Skill=Model.Skills[Id];
            if(!Skill.Chargen || !Sel.Skills.IsValidIndex(Id))continue;
            const FIntPoint Cost=Model.SkillCost(Id);
            // The DAT marks "cannot specialize at creation" with costs of 999 and more.
            const bool CanSpec=Cost.Y>=0 && Cost.Y<999;
            const FString CostText=Cost.X==0 && Cost.Y==0?TEXT("Always specialized"):Cost.X==0?(CanSpec?FString::Printf(TEXT("Always trained · specialize %d"),Cost.Y):FString(TEXT("Always trained"))):
                Cost.X<0?TEXT("Not at creation"):CanSpec?FString::Printf(TEXT("Train %d · specialize %d"),Cost.X,Cost.Y):FString::Printf(TEXT("Train %d · specialize later"),Cost.X);
            auto Pick=SNew(SHorizontalBox);
            for(uint32 To=1;To<=3;++To)
            {
                // Choose the tier directly; one that can't be taken says why (help tag).
                const bool On=Sel.Skills[Id]==To;
                auto Copy=Model;const bool Ok=On || Copy.SetSkill(Id,To);
                const bool Never=(To==1 && Cost.X==0)||(To==3 && !CanSpec)||(To>1 && Cost.X<0);
                const FString Why=Ok?FString():(To==1 && Cost.X==0)?TEXT("Every character has this skill"):(To==3 && !CanSpec)?TEXT("Specialize it later in the game"):TEXT("Not enough credits");
                // What it would cost from here, shown in amber when the budget blocks it.
                const int32 Price=To==2?Cost.X:Cost.Y;
                auto Label=SNew(SHorizontalBox)+SHorizontalBox::Slot().AutoWidth()[K::CapsText(Tiers[To-1],On?K::Color::Label():Ok?K::Color::Accent():Never?K::Color::Disabled():K::Color::Tertiary(),Desktop?10.f:9.f)];
                if(!Ok && !Never && Price>0)Label->AddSlot().AutoWidth().Padding(5,0,0,0)[K::CapsText(FString::FromInt(Price),K::Color::Warning(),Desktop?10.f:9.f)];
                auto Word=SNew(SVerticalBox)
                    +SVerticalBox::Slot().AutoHeight()[Label]
                    +SVerticalBox::Slot().AutoHeight().Padding(0,5,0,0)[K::Hairline(On?K::Color::Accent():FLinearColor::Transparent,2)];
                auto Item=K::Pressable(SNew(SBox).MinDesiredHeight(Desktop?48.f:60.f).VAlign(VAlign_Center)[Word],Ok && !On?TFunction<void()>([this,Id,To](){Creation->SetSkill(Id,To);BuildPanel();}):TFunction<void()>(),nullptr,0,false);
                if(!Why.IsEmpty())Item->SetToolTipText(FText::FromString(Why));
                Pick->AddSlot().FillWidth(To==3?1.3f:1.f)[Item];
            }
            const uint32 Level=Sel.Skills[Id];
            auto Line=SNew(SHorizontalBox)
                +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[SNew(SVerticalBox)
                    +SVerticalBox::Slot().AutoHeight()[K::Text(Skill.Name,K::Font::Serif(1,Desktop?24.f:19.f),Level>1?K::Color::Label():K::Color::Secondary())]
                    +SVerticalBox::Slot().AutoHeight()[Desktop || Cost.X<=0?K::CapsText(CostText,K::Color::Tertiary(),Desktop?9.5f:8.5f):SNullWidget::NullWidget]]
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(PickW)[Pick]];
            Body->AddSlot().AutoHeight().Padding(0,5)[Line];
            Body->AddSlot().AutoHeight()[K::Hairline(K::Color::Separator(),1)];
        }
        Note(TEXT("Untrained skills can be trained later with credits earned by levelling."));
        return Body;
    }
    if(CreationTab==4)
    {
        if(!Sex)return Body;
        // Shade sliders update the preview while they move (at most 15 times a second).
        auto Live=[this](){const double Now=FPlatformTime::Seconds();if(Now-LastPreviewApply>.066){LastPreviewApply=Now;ApplyPreviewAppearance();}};
        const float NameW=Desktop?200.f:140.f;
        auto Row=[&](const FString& Name,TSharedRef<SWidget> Right)
        {
            Body->AddSlot().AutoHeight()[SNew(SBox).MinDesiredHeight(Desktop?54.f:60.f).VAlign(VAlign_Center)[SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(NameW)[K::Text(Name,K::Font::Serif(1,Desktop?23.f:18.f),K::Color::Label())]]
                +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Right]]];
            Body->AddSlot().AutoHeight()[K::Hairline(K::Color::Separator(),1)];
        };
        bool bFirst=true;
        auto Header=[&](const FString& Text){Body->AddSlot().AutoHeight().Padding(0,bFirst?0.f:22.f,0,2)[K::CapsText(Text,K::Color::Tertiary(),11)];bFirst=false;};
        auto Cycle=[&](const FString& Label,int32 Count,uint32& Field)
        {
            if(Count<2)return;
            uint32* Value=&Field;
            Row(Label,SNew(SHorizontalBox)+SHorizontalBox::Slot().FillWidth(1)[SNullWidget::NullWidget]+SHorizontalBox::Slot().AutoWidth()[K::Stepper(FString::Printf(TEXT("%u of %d"),Field+1,Count),
                [this,Value,Count](){*Value=uint32((int32(*Value)+Count-1)%Count);BuildPanel();},[this,Value,Count](){*Value=uint32((int32(*Value)+1)%Count);BuildPanel();},true,true)]);
        };
        auto Swatches=[&](const FString& Label,int32 Field,TFunction<bool(int32)> IsOn,TFunction<void(int32)> Pick)
        {
            const auto Colors=Model.ColorSamples(Field);
            if(Colors.Num()<2)return;
            auto Wrap=ACEMobileKit::WrapBox(TEXT("CreatorSwatches"));
            for(int32 I=0;I<Colors.Num();++I)Wrap->AddSlot()[Swatch(Colors[I],IsOn(I),[this,Pick,I](){Pick(I);BuildPanel();})];
            Row(Label,Wrap);
        };
        Header(TEXT("Face"));
        Cycle(TEXT("Hair style"),Sex->Hair.Num(),Sel.HairStyle);
        Cycle(TEXT("Eyes"),Sex->Eyes.Num(),Sel.Eyes);
        Cycle(TEXT("Nose"),Sex->Nose.Num(),Sel.Nose);
        Cycle(TEXT("Mouth"),Sex->Mouth.Num(),Sel.Mouth);
        Header(TEXT("Colour"));
        Swatches(TEXT("Hair"),0,[&Sel](int32 I){return uint32(I)==Sel.HairColor;},[this](int32 I){Creation->Selection.HairColor=uint32(I);});
        Swatches(TEXT("Eyes"),1,[&Sel](int32 I){return uint32(I)==Sel.EyeColor;},[this](int32 I){Creation->Selection.EyeColor=uint32(I);});
        Row(TEXT("Skin shade"),K::Slider(float(Sel.SkinHue),[this,Live](float V){Creation->Selection.SkinHue=V;Live();}));
        Row(TEXT("Hair shade"),K::Slider(float(Sel.HairHue),[this,Live](float V){Creation->Selection.HairHue=V;Live();}));
        Header(TEXT("Clothing"));
        const TCHAR* GearNames[]={TEXT("Headwear"),TEXT("Shirt"),TEXT("Trousers"),TEXT("Footwear")};
        for(int32 Slot=0;Slot<4;++Slot)
        {
            if(Sex->Gear[Slot].Num()==0)continue;
            const FString Name=Sex->Gear[Slot].IsValidIndex(Sel.GearStyle[Slot])?Sex->Gear[Slot][Sel.GearStyle[Slot]].Name:TEXT("None");
            auto Step=[this,Slot](int32 D)
            {
                auto& S=Creation->Selection;const int32 Count=Creation->Sex()->Gear[Slot].Num();
                // Headwear may be None (MAX_uint32); the other slots always have something.
                const int32 Options=Slot==0?Count+1:Count,Cur=Slot==0?(S.GearStyle[0]==MAX_uint32?0:int32(S.GearStyle[0])+1):int32(S.GearStyle[Slot]);
                const int32 Next=(Cur+D+Options)%Options;
                S.GearStyle[Slot]=Slot==0?(Next==0?MAX_uint32:uint32(Next-1)):uint32(Next);
                const auto Colors=Creation->GearColors(Slot);S.GearColor[Slot]=Colors.IsEmpty()?0:Colors[0];
                BuildPanel();
            };
            Row(GearNames[Slot],SNew(SHorizontalBox)
                +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[K::Text(Name,K::Font::Italic(Desktop?20.f:16.f),K::Color::Secondary())]
                +SHorizontalBox::Slot().AutoWidth()[K::Stepper(FString(),[Step](){Step(-1);},[Step](){Step(1);},true,true)]);
            const auto Colors=Model.GearColors(Slot);const auto Samples=Model.ColorSamples(5+Slot);
            if(Colors.Num()>1 && Samples.Num()==Colors.Num())
            {
                auto Wrap=ACEMobileKit::WrapBox(TEXT("CreatorGearColors"));
                for(int32 I=0;I<Colors.Num();++I)Wrap->AddSlot()[Swatch(Samples[I],Colors[I]==Sel.GearColor[Slot],[this,Slot,C=Colors[I]](){Creation->Selection.GearColor[Slot]=C;BuildPanel();})];
                Row(TEXT("   Colour"),Wrap);
            }
            if(Sel.GearStyle[Slot]!=MAX_uint32)Row(TEXT("   Shade"),K::Slider(float(Sel.GearHue[Slot]),[this,Slot,Live](float V){Creation->Selection.GearHue[Slot]=V;Live();}));
        }
        return Body;
    }
    // ---- VI Name and starting town
    {
        const FString Formatted=FACECharacterCreation::FormatName(Sel.Name.TrimStartAndEnd());
        Body->AddSlot().AutoHeight()[K::TextField(Sel.Name,TEXT("Your name in Dereth"),[this](const FString& V){Creation->Selection.Name=V;},[this](){BuildPanel();},false,Desktop?60.f:52.f)];
        Body->AddSlot().AutoHeight().Padding(0,8,0,0)[K::Text(Formatted.IsEmpty()?TEXT("1 to 32 letters. The server checks that the name is free."):TEXT("Appears as ")+Formatted,K::Font::Italic(Desktop?18.f:15.f),K::Color::Secondary())];
        if(H)
        {
            Body->AddSlot().AutoHeight().Padding(0,Desktop?28.f:18.f,0,2)[K::CapsText(TEXT("Begin in"),K::Color::Tertiary(),11)];
            TArray<uint32> Starts=H->PrimaryStarts;for(uint32 S:H->SecondaryStarts)Starts.AddUnique(S);
            auto Grid=SNew(SUniformGridPanel).SlotPadding(FMargin(0,0,16,0));
            int32 N=0;
            for(uint32 S:Starts)if(Model.StartAreas.IsValidIndex(S))
            {
                Grid->AddSlot(N%2,N/2)[SNew(SBox).MinDesiredWidth(Desktop?420.f:280.f)[Choice(Model.StartAreas[S],S==Sel.StartArea,Desktop?26.f:19.f,[this,S](){Creation->Selection.StartArea=S;BuildPanel();},H->PrimaryStarts.Contains(S)?TEXT("home"):FString())]];
                ++N;
            }
            Body->AddSlot().AutoHeight().HAlign(HAlign_Left)[Grid];
        }
        // The character so far, in a sentence.
        int32 Trained=0,Spec=0;for(uint32 L:Sel.Skills){if(L==2)++Trained;if(L==3)++Spec;}
        TArray<FString> Attrs;for(int32 I=0;I<6;++I)Attrs.Add(FString::Printf(TEXT("%s %d"),AttributeShort[I],Sel.Attributes[I]));
        Body->AddSlot().AutoHeight().Padding(0,Desktop?26.f:16.f,0,0)[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,10,0)[K::Diamond(5,K::Color::Gold())]
            +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[K::Hairline(K::Color::Stroke(),1)]];
        Note(FString::Printf(TEXT("A %s %s %s. %s — %d specialized and %d trained skills."),Sex?*Sex->Name.ToLower():TEXT(""),H?*H->Name:TEXT(""),
            H && H->Professions.IsValidIndex(Sel.Profession)?*H->Professions[Sel.Profession].Name:TEXT("adventurer"),*FString::Join(Attrs,TEXT(" · ")),Spec,Trained));
        return Body;
    }
}

TSharedPtr<SWidget> UACEMobileWidget::BuildCreatorPage(FString& Subtitle,TSharedPtr<SWidget>& Accessory)
{
    const bool Desktop=ACEMobile::IsDesktopUI();
    Accessory.Reset();
    if(!Creation)
    {
        // The DAT is not loaded: say so, and offer the way back.
        return SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight().Padding(12)[K::Text(CreationMessage.IsEmpty()?TEXT("Character creation needs the retail game files."):CreationMessage,K::Font::Italic(22),K::Color::Label(),true)]
            +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(12)[K::Button(TEXT("Back to characters"),[this](){OpenPanel("Characters");},K::EButton::Primary,true,52)]];
    }
    const bool Pending=Client->GetSession()->IsCharacterCreationPending();
    const auto* H=Creation->Heritage();const auto* Sex=Creation->Sex();
    const FString Who=FString::Printf(TEXT("%s %s · %s"),Sex?*Sex->Name:TEXT(""),H?*H->Name:TEXT(""),
        H && H->Professions.IsValidIndex(Creation->Selection.Profession)?*H->Professions[Creation->Selection.Profession].Name:TEXT("Custom"));
    Subtitle=Who;
    // Budget: serif numbers with small-capital units (amber when over).
    auto Budget=[this,Desktop](bool Points)
    {
        auto Left=[this,Points](){return Creation?(Points?Creation->AttributeCredits():Creation->SkillCredits()):0;};
        return SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[SNew(STextBlock).Font(K::Font::Serif(2,Desktop?30.f:24.f))
                .ColorAndOpacity_Lambda([Left](){return FSlateColor(Left()<0?K::Color::Warning():K::Color::Label());})
                .Text_Lambda([Left](){return FText::AsNumber(FMath::Abs(Left()));})]
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(7,0,0,Desktop?7.f:5.f)[SNew(STextBlock).Font(K::Font::Caps(Desktop?10.f:9.f))
                .ColorAndOpacity_Lambda([Left](){return FSlateColor(Left()<0?K::Color::Warning():K::Color::Tertiary());}).Font(K::Font::Caps(Desktop?11.f:10.f))
                .Text_Lambda([Left,Points](){return FText::FromString(FString(Points?TEXT("POINTS"):TEXT("CREDITS"))+(Left()<0?TEXT(" OVER"):Left()==0?TEXT(" · ALL SPENT"):TEXT(" LEFT")));})];
    };
    auto Go=[this](int32 Tab){CreationTab=Tab;CreationMessage.Reset();BuildPanel();};
    auto Top=SNew(SHorizontalBox);
    if(Desktop)Top->AddSlot().FillWidth(1).VAlign(VAlign_Center)[K::CapsText(TEXT("Create a character · ")+Who,K::Color::Tertiary(),11)];
    else
    {
        // iPhone: the chapters as numerals in a row; the current one named.
        auto Steps=SNew(SHorizontalBox);
        for(int32 I=0;I<6;++I)
        {
            const bool On=I==CreationTab;
            Steps->AddSlot().AutoWidth().Padding(0,0,2,0)[K::Pressable(SNew(SBox).MinDesiredHeight(60).MinDesiredWidth(60).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SVerticalBox)
                +SVerticalBox::Slot().AutoHeight()[K::CapsText(On?FString(Roman[I])+TEXT("  ")+StepNames[I]:FString(Roman[I]),On?K::Color::Label():K::Color::Accent(),10.5f)]
                +SVerticalBox::Slot().AutoHeight().Padding(0,5,0,0)[K::Hairline(On?K::Color::Accent():FLinearColor::Transparent,2)]],[Go,I](){Go(I);},nullptr,0,false)];
        }
        Top->AddSlot().FillWidth(1).VAlign(VAlign_Center)[Steps];
    }
    // The budget only where it is spent: points on Attributes, credits on Skills.
    if(CreationTab==2 || CreationTab==3)Top->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,Desktop?40.f:20.f,0)[Budget(CreationTab==2)];
    Top->AddSlot().AutoWidth().VAlign(VAlign_Center)[K::Pressable(SNew(SBox).MinDesiredHeight(Desktop?48.f:60.f).VAlign(VAlign_Center)[K::CapsText(TEXT("Cancel"),K::Color::Accent(),11)],
        [this](){if(!Client->GetSession()->IsCharacterCreationPending())LeaveCreator();},nullptr,0,false)];

    // The stage: the live character standing in a pool of gold light; drag to turn.
    bPreviewFace=CreationTab==4 && !PageInts.FindRef("FullBody");
    auto* Dat=GetGameInstance()->GetSubsystem<UACEDatSubsystem>();
    const FACELobbyArt* Art=Dat && Dat->IsDatReady()?ACELobbyArt::Load(Dat):nullptr;
    const float StageW=Desktop?560.f:250.f;
    auto Turn=SNew(SCreatorTurntable)[SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[CharacterPreview(FVector2D(StageW,StageW*4/3))]];
    Turn->OnTurn=[this](float D){RotatePreview(-D);};
    auto Stage=SNew(SOverlay);
    if(Art)Stage->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(StageW*1.3f).HeightOverride(StageW*1.3f)
        [SNew(SImage).Image(&Art->Glow).ColorAndOpacity(K::Color::Gold().CopyWithNewOpacity(.30f))]];
    const FString Shown=Creation->Selection.Name.TrimStartAndEnd().IsEmpty()?FString():FACECharacterCreation::FormatName(Creation->Selection.Name.TrimStartAndEnd());
    Stage->AddSlot()[SNew(SVerticalBox)
        +SVerticalBox::Slot().FillHeight(1)[Turn]
        +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,4,0,0)[Shown.IsEmpty()?SNullWidget::NullWidget:K::Text(Shown,K::Font::Serif(1,Desktop?28.f:19.f),K::Color::Label())]
        +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,2,0,0)[CreationTab==4
            ?Words({TEXT("Face"),TEXT("Full body")},bPreviewFace?0:1,[this](int32 I){PageInts.Add("FullBody",I);BuildPanel();},10.5f)
            :SNew(SBox).MinDesiredHeight(Desktop?44.f:30.f).VAlign(VAlign_Center)[K::CapsText(TEXT("Drag to turn"),K::Color::Tertiary(),10)]]];

    // The chapter: eyebrow and serif title (Mac), the content (scrolls), then the footer.
    TSharedRef<SVerticalBox> Chapter=SNew(SVerticalBox);
    if(Desktop)
    {
        Chapter->AddSlot().AutoHeight()[K::CapsText(FString::Printf(TEXT("Chapter %s"),Roman[CreationTab]),K::Color::Gold(),11)];
        Chapter->AddSlot().AutoHeight().Padding(0,2,0,18)[K::Text(StepNames[CreationTab],K::Font::Serif(1,64),K::Color::Label())];
    }
    if(!CreationMessage.IsEmpty())Chapter->AddSlot().AutoHeight().Padding(0,0,0,10)[K::Text(CreationMessage,K::Font::Italic(Desktop?20.f:16.f),K::Color::Warning(),true)];
    const float KeepOffset=PendingSheetMotion==0 && SheetScrollPage==Panel && SheetScroll.IsValid() && PageInts.FindRef("CreatorTab")==CreationTab?SheetScroll.Pin()->GetScrollOffset():0.f;
    PageInts.Add("CreatorTab",CreationTab);
    TSharedPtr<SScrollBox> Scroll=SNew(SScrollBox).Style(&K::FadeScrollStyle()).ScrollBarThickness(FVector2D(2,2))
        +SScrollBox::Slot().Padding(0,0,14,16)[Pending?K::Text(TEXT("Creating your character on the server…"),K::Font::Italic(22),K::Color::Secondary()):CreatorStep()];
    if(KeepOffset>0)Scroll->SetScrollOffset(KeepOffset);
    SheetScroll=Scroll;SheetScrollPage=Panel;
    Chapter->AddSlot().FillHeight(1)[Scroll.ToSharedRef()];
    const bool Last=CreationTab>=5;
    auto Link=[Desktop](const FString& Label,FLinearColor Color,TFunction<void()> Tap){return K::Pressable(SNew(SBox).MinDesiredHeight(Desktop?48.f:60.f).VAlign(VAlign_Center)[K::CapsText(Label,Color,11)],MoveTemp(Tap),nullptr,0,false);};
    auto Footer=SNew(SHorizontalBox)
        +SHorizontalBox::Slot().FillWidth(1)[SNullWidget::NullWidget]
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,Desktop?28.f:20.f,0)[Link(TEXT("Surprise me"),Pending?K::Color::Disabled():K::Color::Accent(),[this]()
            {if(Client->GetSession()->IsCharacterCreationPending())return;Creation->RandomizeCharacter();Creation->Selection.Slot=Client->GetCharacters().Num();BuildPanel();})]
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,Desktop?28.f:20.f,0)[Link(TEXT("Back"),CreationTab==0?K::Color::Disabled():K::Color::Accent(),[Go,this](){if(CreationTab>0)Go(CreationTab-1);})]
        +SHorizontalBox::Slot().AutoWidth()[SNew(SBox).MinDesiredWidth(Desktop?200.f:150.f)[K::Button(Last?TEXT("Create character"):TEXT("Continue"),[this,Last]()
        {
            if(!Last){++CreationTab;CreationMessage.Reset();BuildPanel();return;}
            Creation->Selection.Name=FACECharacterCreation::FormatName(Creation->Selection.Name.TrimStartAndEnd());
            if(Creation->Validate(CreationMessage) && !Client->GetSession()->CreateCharacter(Creation->Selection))CreationMessage=TEXT("Unable to create the character. Check the connection and that a character slot is free.");
            else if(CreationMessage.IsEmpty())K::Haptic(K::EHaptic::Success);
            BuildPanel();
        },K::EButton::Primary,!Pending && (!Last || !Creation->Selection.Name.TrimStartAndEnd().IsEmpty()),Desktop?64.f:64.f)]];
    Chapter->AddSlot().AutoHeight().Padding(0,Desktop?14.f:6.f,0,0)[Footer];

    auto Main=SNew(SHorizontalBox);
    if(Desktop)
    {
        // The chapter rail: numerals and names along a gold hairline.
        auto Rail=SNew(SVerticalBox);
        for(int32 I=0;I<6;++I)
        {
            const bool On=I==CreationTab;
            Rail->AddSlot().AutoHeight().Padding(0,0,0,14)[K::Pressable(SNew(SBox).MinDesiredHeight(48).VAlign(VAlign_Center)[SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,10,0)[SNew(SBox).WidthOverride(14).HAlign(HAlign_Center)[On?K::Diamond(8,K::Color::Accent()):SNullWidget::NullWidget]]
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(50)[K::Text(Roman[I],K::Font::Serif(1,21),On?K::Color::Label():K::Color::Accent())]]
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[K::CapsText(StepNames[I],On?K::Color::Label():K::Color::Accent(),11)]],
                [Go,I](){Go(I);},nullptr,0,false)];
        }
        Main->AddSlot().AutoWidth().VAlign(VAlign_Top).Padding(0,40,0,0)[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth()[K::Hairline(K::Color::Stroke(),1,true)]
            +SHorizontalBox::Slot().AutoWidth().Padding(22,0,0,0)[Rail]];
        Main->AddSlot().AutoWidth().Padding(40,0,48,0)[SNew(SBox).WidthOverride(StageW)[Stage]];
    }
    else Main->AddSlot().AutoWidth().Padding(0,0,20,0)[SNew(SBox).WidthOverride(StageW)[Stage]];
    Main->AddSlot().FillWidth(1)[Chapter];
    return SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,Desktop?26.f:4.f)[Top]
        +SVerticalBox::Slot().FillHeight(1)[Main];
}

void UACEMobileWidget::ShowCreatorScreen(const FString& Title,const FString& Subtitle,TSharedRef<SWidget> Body,TSharedPtr<SWidget> Accessory)
{
    if(!PanelHost || !RootFrame)return;
    const bool Desktop=ACEMobile::IsDesktopUI();
    const FVector2D Screen=RootFrame->GetTickSpaceGeometry().GetLocalSize();
    const FMargin InsetPx=Desktop?FMargin(0):ACEMobileSafeArea::InsetsPixels();
    const float SafeH=float(Screen.Y-InsetPx.Top-InsetPx.Bottom);
    const float Scale=ViewSize.Y>1 && SafeH>1?SafeH/float(ViewSize.Y):1.f;
    const FMargin Inset(InsetPx.Left/Scale,InsetPx.Top/Scale,InsetPx.Right/Scale,InsetPx.Bottom/Scale);
    PanelBuiltSize=ViewSize;PanelBuiltScreen=Screen;SheetSlide.Reset();PendingSheetMotion=0;
    // Ink, with the faintest vignette of the lobby art; the stage brings its own light.
    auto* Dat=GetGameInstance()->GetSubsystem<UACEDatSubsystem>();
    const FACELobbyArt* Art=Dat && Dat->IsDatReady()?ACELobbyArt::Load(Dat):nullptr;
    auto Overlay=SNew(SOverlay)
        +SOverlay::Slot()[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(K::Color::Ink())];
    if(Art)Overlay->AddSlot()[SNew(SImage).Image(&Art->Vignette)];
    const float MarginX=Desktop?64.f:12.f;
    Overlay->AddSlot().Padding(Inset.Left+MarginX,Inset.Top+(Desktop?40.f:6.f),Inset.Right+MarginX,Inset.Bottom+(Desktop?44.f:8.f))[Body];
    PanelCloseAt=0;
    PanelHost->SetContent(SNew(SDPIScaler).DPIScale(Scale)[Overlay]);
    PanelHost->SetVisibility(EVisibility::Visible);
}
