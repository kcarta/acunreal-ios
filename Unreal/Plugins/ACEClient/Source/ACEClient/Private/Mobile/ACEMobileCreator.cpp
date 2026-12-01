// Character creation for iPhone and the Mac interface: a full-screen card with a large
// turntable preview beside six steps (Heritage, Profession, Attributes, Skills, Appearance,
// Name). Retail art (heritage, profession, skill and face icons, palette swatches) comes
// from the DAT through FACECharacterCreation; the rules are the retail CharGen rules there.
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
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"

namespace K=ACEMobileKit;

namespace
{
const TCHAR* const StepNames[]={TEXT("Heritage"),TEXT("Profession"),TEXT("Attributes"),TEXT("Skills"),TEXT("Appearance"),TEXT("Name")};
const TCHAR* const AttributeNames[]={TEXT("Strength"),TEXT("Endurance"),TEXT("Coordination"),TEXT("Quickness"),TEXT("Focus"),TEXT("Self")};
/** "12 left", or "8 over" when over-allocating. */
FString Balance(int32 Left,const TCHAR* Unit){return Left>=0?FString::Printf(TEXT("%d %s left"),Left,Unit):FString::Printf(TEXT("%d %s over"),-Left,Unit);}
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

/** A round colour swatch; a gold ring marks the current colour. */
TSharedRef<SWidget> Swatch(FColor Color,bool bSelected,TFunction<void()> OnTap)
{
    auto Dot=K::Material(SNew(SBox).WidthOverride(34).HeightOverride(34),17,FMargin(0),false,FLinearColor(Color.WithAlpha(255)));
    auto Ring=K::Material(Dot,21,FMargin(3),false,bSelected?K::Color::Accent():FLinearColor(1,1,1,.10f));
    return K::Pressable(SNew(SBox).Padding(3)[Ring],MoveTemp(OnTap),nullptr,24,false);
}
/** Labelled shade slider (skin, hair and clothing shades); the preview follows the drag. */
TSharedRef<SWidget> Shade(const FString& Label,double Value,TFunction<void(float)> Set)
{
    return SNew(SHorizontalBox)
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16,0,12,0)[SNew(SBox).WidthOverride(130)[K::Text(Label,K::Font::Body(),K::Color::Label())]]
        +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(0,0,16,0)[K::Slider(float(Value),MoveTemp(Set))];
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

// ---------------------------------------------------------------- steps

TSharedRef<SWidget> UACEMobileWidget::CreatorStep()
{
    auto Body=SNew(SVerticalBox);
    if(!Creation)return Body;
    auto& Model=*Creation;auto& Sel=Model.Selection;
    const auto* H=Model.Heritage();const auto* Sex=Model.Sex();
    // Over-allocation switch (Attributes and Skills): remembered, and needs server support.
    auto Overallocate=[&]()
    {
        TArray<TSharedRef<SWidget>> Rows;
        K::FRow R;R.Title=TEXT("Allow over-allocation");R.Subtitle=TEXT("Spend more than the heritage gives");
        R.Accessory=K::Switch(Model.bAllowOverallocation,[this]()
        {
            Creation->bAllowOverallocation=!Creation->bAllowOverallocation;
            if(Settings){Settings->bChargenOverallocate=Creation->bAllowOverallocation;Settings->SaveConfig();}
            // Turning it off: bring the choices back within the retail limits.
            if(!Creation->bAllowOverallocation)
            {
                if(Creation->AttributeCredits()<0)for(int32 I=0;I<6;++I)Creation->SetAttribute(I,Creation->Selection.Attributes[I]);
                if(Creation->SkillCredits()<0)Creation->SelectProfession(FMath::Max(0,Creation->Selection.Profession));
            }
            BuildPanel();
        });
        Rows.Add(K::Row(R));
        Body->AddSlot().AutoHeight()[K::Section(FString(),Rows,Model.bAllowOverallocation?TEXT("Your server must allow it: on ACE, an admin runs /modifybool chargen_allow_overallocation true. Otherwise it refuses the character."):FString())];
    };
    // Shade sliders update the preview while they move (at most 15 times a second).
    auto Live=[this](){const double Now=FPlatformTime::Seconds();if(Now-LastPreviewApply>.066){LastPreviewApply=Now;ApplyPreviewAppearance();}};

    if(CreationTab==0)
    {
        // Gender first (it changes the preview and the face choices), then heritage cards.
        if(H)
        {
            TArray<uint32> SexIds;H->Sexes.GetKeys(SexIds);SexIds.Sort();
            TArray<FString> Labels;int32 Current=0;
            for(int32 I=0;I<SexIds.Num();++I){Labels.Add(H->Sexes[SexIds[I]].Name);if(SexIds[I]==Sel.Sex)Current=I;}
            if(Labels.Num()>1)Body->AddSlot().AutoHeight().Padding(0,0,0,8)[K::Segmented(Labels,Current,[this,SexIds](int32 I){Creation->SelectSex(SexIds[I]);BuildPanel();})];
        }
        TArray<uint32> Ids;Model.Heritages.GetKeys(Ids);Ids.Sort();
        TMap<uint32,int32> IconUses;for(uint32 Id:Ids)IconUses.FindOrAdd(Model.Heritages[Id].Icon)++;
        auto Grid=SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(10,10));
        const FLinearColor Tints[]={K::Color::Indigo(),K::Color::Teal(),K::Color::Pink(),K::Color::Warning(),K::Color::Purple(),K::Color::Blue(),K::Color::Brown(),K::Color::Success()};
        for(uint32 Id:Ids)
        {
            const auto& Her=Model.Heritages[Id];const bool On=Id==Sel.Heritage;
            // The DAT gives some heritages a shared placeholder icon: show a monogram for those.
            UTexture2D* Art=Her.Icon && IconUses.FindRef(Her.Icon)==1?DatIcon(Her.Icon):nullptr;
            TSharedRef<SWidget> Emblem=Art?K::Icon(Art,56,false):K::Material(SNew(SBox).WidthOverride(56).HeightOverride(56).HAlign(HAlign_Center).VAlign(VAlign_Center)
                [K::Text(Her.Name.Left(1).ToUpper(),K::Font::Title(),FLinearColor::White)],28,FMargin(0),false,Tints[Id%8]);
            auto Card=SNew(SVerticalBox)
                +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,10,0,6)[Emblem]
                +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(6,0,6,10)[K::Text(Her.Name,K::Font::Callout(),On?K::Color::Accent():K::Color::Label())];
            auto Framed=K::Material(SNew(SBox).WidthOverride(150).HeightOverride(122)[Card],14,FMargin(0),false,On?FLinearColor(FColor(0x3B,0x32,0x1A,0xF5)):K::Color::Card());
            Grid->AddSlot()[K::Pressable(On?K::Material(Framed,16,FMargin(2),false,K::Color::Accent()):Framed,[this,Id](){Creation->SelectHeritage(Id);BuildPanel();},nullptr,16,false)];
        }
        Body->AddSlot().AutoHeight()[Grid];
        if(H)Body->AddSlot().AutoHeight().Padding(6,12,6,0)[K::Text(FString::Printf(TEXT("%s start with %d attribute points and %d skill credits."),*H->Name,H->AttributeCredits,H->SkillCredits),K::Font::Footnote(),K::Color::Tertiary(),true)];
        return Body;
    }
    if(CreationTab==1)
    {
        if(!H)return Body;
        TArray<TSharedRef<SWidget>> Rows;
        for(int32 I=0;I<H->Professions.Num();++I)
        {
            const auto& P=H->Professions[I];
            K::FRow R;R.Title=P.Name;R.Icon=DatIcon(P.Icon);R.IconTint=K::Color::Fill();R.bSelected=I==Sel.Profession;
            TArray<FString> Strong;
            for(int32 A=0;A<6;++A)if(P.Attributes[A]>=60)Strong.Add(AttributeShort[A]);
            R.Subtitle=FString::Printf(TEXT("%s%s%d trained · %d specialized"),*FString::Join(Strong,TEXT(", ")),Strong.IsEmpty()?TEXT(""):TEXT(" · "),P.Trained.Num(),P.Specialized.Num());
            if(R.bSelected)R.Accessory=K::Text(TEXT("✓"),K::Font::Headline(),K::Color::Accent());
            R.OnTap=[this,I](){Creation->SelectProfession(I);BuildPanel();};
            Rows.Add(K::Row(R));
        }
        Body->AddSlot().AutoHeight()[K::Section(TEXT("Choose a starting template"),Rows,TEXT("A profession sets your attributes and skills. Change them on the next steps; the closest profession follows your choices."))];
        return Body;
    }
    if(CreationTab==2)
    {
        Overallocate();
        // Drag a slider (retail CharGen used sliders); - and + move one point, right-click or
        // long-press + moves ten. Without over-allocation, raising one attribute takes points
        // from the unlocked others, and their sliders follow live.
        TArray<TSharedRef<SWidget>> Rows;
        auto Value=[this](int32 I){return Creation?Creation->Selection.Attributes[I]:10;};
        for(int32 I=0;I<6;++I)
        {
            const int32 V=Sel.Attributes[I];const bool Locked=Sel.Locked[I];
            auto Slider=K::SliderBound(
                TAttribute<float>::CreateLambda([Value,I](){return (Value(I)-10)/90.f;}),
                [this,I](float F){if(Creation)Creation->SetAttribute(I,FMath::RoundToInt(10+90*F));},
                [this](){BuildPanel();},90);
            auto Number=SNew(SBox).WidthOverride(52)[SNew(STextBlock).Font(K::Font::Headline())
                .ColorAndOpacity(Locked?K::Color::Secondary():K::Color::Label()).Justification(ETextJustify::Right)
                .Text_Lambda([Value,I](){return FText::AsNumber(Value(I));})];
            auto Fine=K::Stepper(FString(),
                [this,I](){Creation->SetAttribute(I,Creation->Selection.Attributes[I]-1);BuildPanel();},
                [this,I](){Creation->SetAttribute(I,Creation->Selection.Attributes[I]+1);BuildPanel();},
                !Locked && V>10,!Locked && V<100,[this,I](){Creation->SetAttribute(I,Creation->Selection.Attributes[I]+10);BuildPanel();});
            auto Lock=K::Chip(Locked?TEXT("Locked"):TEXT("Lock"),Locked,[this,I](){Creation->Selection.Locked[I]=!Creation->Selection.Locked[I];BuildPanel();});
            auto Name=K::Text(AttributeNames[I],K::Font::Body(),Locked?K::Color::Secondary():K::Color::Label());
            TSharedRef<SWidget> Line=SNullWidget::NullWidget;
            if(ACEMobile::IsDesktopUI())
                // Mac: one line per attribute: name, slider, value, - +, Lock.
                Line=SNew(SHorizontalBox)
                    +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(170)[Name]]
                    +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(0,0,10,0)[Slider]
                    +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Number]
                    +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10,0,8,0)[Fine]
                    +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Lock];
            else
                // iPhone: the slider gets the whole width under the name, for the thumb.
                Line=SNew(SVerticalBox)
                    +SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
                        +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Name]
                        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Number]
                        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10,0,8,0)[Fine]
                        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Lock]]
                    +SVerticalBox::Slot().AutoHeight()[Slider];
            Rows.Add(SNew(SBox).MinDesiredHeight(K::RowHeight).VAlign(VAlign_Center).Padding(FMargin(16,2))[Line]);
        }
        Body->AddSlot().AutoHeight().Padding(6,8,6,8)[SNew(STextBlock).Font(K::Font::Headline())
            .ColorAndOpacity_Lambda([this](){return FSlateColor(Creation && Creation->AttributeCredits()<0?K::Color::Warning():K::Color::Label());})
            .Text_Lambda([this](){return FText::FromString(Creation?Balance(Creation->AttributeCredits(),TEXT("points")):FString());})];
        Body->AddSlot().AutoHeight()[K::Section(FString(),Rows,
            ACEMobile::IsDesktopUI()?TEXT("Drag a slider, or use the arrow keys on a focused slider. Right-click + for ten points. Attributes run from 10 to 100."):
                TEXT("Drag a slider. Long-press + for ten points. Attributes run from 10 to 100."))];
        return Body;
    }
    if(CreationTab==3)
    {
        TArray<uint32> Ids;Model.Skills.GetKeys(Ids);Ids.Sort([&](uint32 A,uint32 B){return Model.Skills[A].Name<Model.Skills[B].Name;});
        TArray<TSharedRef<SWidget>> Groups[3];
        const TCHAR* LevelNames[]={TEXT(""),TEXT("Untrained"),TEXT("Trained"),TEXT("Specialized")};
        for(uint32 Id:Ids)
        {
            const auto& Skill=Model.Skills[Id];
            if(!Skill.Chargen || !Sel.Skills.IsValidIndex(Id))continue;
            const uint32 Level=Sel.Skills[Id];
            const FIntPoint Cost=Model.SkillCost(Id);
            auto Down=Model;auto Up=Model;
            const bool CanLower=Level>1 && Down.SetSkill(Id,Level-1),CanRaise=Level<3 && Up.SetSkill(Id,Level+1);
            K::FRow R;R.Title=Skill.Name;R.Icon=DatIcon(Skill.Icon);R.IconTint=K::Color::Fill();
            // The DAT marks "cannot specialize at creation" with costs of 999 and more.
            const bool CanSpec=Cost.Y>=0 && Cost.Y<999;
            R.Subtitle=Cost.X==0 && Cost.Y==0?TEXT("Always specialized"):Cost.X==0?(CanSpec?FString::Printf(TEXT("Always trained · specialize for %d"),Cost.Y):FString(TEXT("Always trained"))):
                Cost.X<0?TEXT("Cannot be trained here"):CanSpec?FString::Printf(TEXT("Train %d · specialize %d"),Cost.X,Cost.Y):FString::Printf(TEXT("Train %d · specialize later"),Cost.X);
            R.Accessory=K::Stepper(LevelNames[FMath::Clamp<int32>(Level,0,3)],[this,Id](){Creation->SetSkill(Id,Creation->Selection.Skills[Id]-1);BuildPanel();},
                [this,Id](){Creation->SetSkill(Id,Creation->Selection.Skills[Id]+1);BuildPanel();},CanLower,CanRaise);
            Groups[Level>=3?0:Level==2?1:2].Add(K::Row(R));
        }
        Overallocate();
        Body->AddSlot().AutoHeight().Padding(6,0,6,4)[K::Text(Balance(Model.SkillCredits(),TEXT("skill credits")),K::Font::Headline(),Model.SkillCredits()<0?K::Color::Warning():Model.SkillCredits()>0?K::Color::Accent():K::Color::Label())];
        if(!Groups[0].IsEmpty())Body->AddSlot().AutoHeight()[K::Section(TEXT("Specialized"),Groups[0])];
        if(!Groups[1].IsEmpty())Body->AddSlot().AutoHeight()[K::Section(TEXT("Trained"),Groups[1])];
        if(!Groups[2].IsEmpty())Body->AddSlot().AutoHeight()[K::Section(TEXT("Untrained"),Groups[2],TEXT("Untrained skills can be trained later with skill credits from leveling."))];
        return Body;
    }
    if(CreationTab==4)
    {
        if(!Sex)return Body;
        Body->AddSlot().AutoHeight().Padding(0,0,0,8)[K::Button(TEXT("Randomize appearance"),[this](){Creation->RandomizeAppearance();BuildPanel();},K::EButton::Secondary,true,48)];
        // Face: one stepper per part; the preview frames the head while this step is open.
        TArray<TSharedRef<SWidget>> FaceRows;
        auto Faces=[&](const FString& Label,int32 Count,uint32& Field)
        {
            if(Count<2)return;
            uint32* Value=&Field;
            K::FRow R;R.Title=Label;
            R.Accessory=K::Stepper(FString::Printf(TEXT("%u of %d"),Field+1,Count),[this,Value,Count](){*Value=uint32((int32(*Value)+Count-1)%Count);BuildPanel();},
                [this,Value,Count](){*Value=uint32((int32(*Value)+1)%Count);BuildPanel();},true,true);
            FaceRows.Add(K::Row(R));
        };
        Faces(TEXT("Hair style"),Sex->Hair.Num(),Sel.HairStyle);
        Faces(TEXT("Eyes"),Sex->Eyes.Num(),Sel.Eyes);
        Faces(TEXT("Nose"),Sex->Nose.Num(),Sel.Nose);
        Faces(TEXT("Mouth"),Sex->Mouth.Num(),Sel.Mouth);
        Body->AddSlot().AutoHeight()[K::Section(TEXT("Face"),FaceRows)];
        // Colours: palette swatches sampled from the DAT, plus the shade sliders.
        TArray<TSharedRef<SWidget>> ColourRows;
        auto Swatches=[&](const FString& Label,int32 Field,int32 Count,TFunction<bool(int32)> IsOn,TFunction<void(int32)> Pick)
        {
            const auto Colors=Model.ColorSamples(Field);
            if(Colors.Num()<2)return;
            auto Row=SNew(SWrapBox).UseAllottedSize(true);
            for(int32 I=0;I<FMath::Min(Colors.Num(),Count);++I)Row->AddSlot()[Swatch(Colors[I],IsOn(I),[this,Pick,I](){Pick(I);BuildPanel();})];
            ColourRows.Add(SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16,8,12,8)[SNew(SBox).WidthOverride(130)[K::Text(Label,K::Font::Body(),K::Color::Label())]]
                +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(0,6,10,6)[Row]);
        };
        Swatches(TEXT("Hair color"),0,Sex->HairColors.Num(),[&Sel](int32 I){return uint32(I)==Sel.HairColor;},[this](int32 I){Creation->Selection.HairColor=uint32(I);});
        Swatches(TEXT("Eye color"),1,Sex->EyeColors.Num(),[&Sel](int32 I){return uint32(I)==Sel.EyeColor;},[this](int32 I){Creation->Selection.EyeColor=uint32(I);});
        ColourRows.Add(Shade(TEXT("Skin shade"),Sel.SkinHue,[this,Live](float V){Creation->Selection.SkinHue=V;Live();}));
        ColourRows.Add(Shade(TEXT("Hair shade"),Sel.HairHue,[this,Live](float V){Creation->Selection.HairHue=V;Live();}));
        Body->AddSlot().AutoHeight()[K::Section(TEXT("Colors"),ColourRows)];
        // Starting clothes: style, colour swatches and shade per slot.
        const TCHAR* GearNames[]={TEXT("Headwear"),TEXT("Shirt"),TEXT("Trousers"),TEXT("Footwear")};
        for(int32 Slot=0;Slot<4;++Slot)
        {
            const int32 N=Sex->Gear[Slot].Num();
            if(N==0)continue;
            TArray<TSharedRef<SWidget>> Rows;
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
            {K::FRow R;R.Title=Name;R.Accessory=K::Stepper(FString(),[Step](){Step(-1);},[Step](){Step(1);},true,true);Rows.Add(K::Row(R));}
            const auto Colors=Model.GearColors(Slot);const auto Samples=Model.ColorSamples(5+Slot);
            if(Colors.Num()>1 && Samples.Num()==Colors.Num())
            {
                auto Row=SNew(SWrapBox).UseAllottedSize(true);
                for(int32 I=0;I<Colors.Num();++I)Row->AddSlot()[Swatch(Samples[I],Colors[I]==Sel.GearColor[Slot],[this,Slot,C=Colors[I]](){Creation->Selection.GearColor[Slot]=C;BuildPanel();})];
                Rows.Add(SNew(SBox).Padding(FMargin(12,6))[Row]);
            }
            if(Sel.GearStyle[Slot]!=MAX_uint32)Rows.Add(Shade(TEXT("Shade"),Sel.GearHue[Slot],[this,Slot,Live](float V){Creation->Selection.GearHue[Slot]=V;Live();}));
            Body->AddSlot().AutoHeight()[K::Section(GearNames[Slot],Rows)];
        }
        return Body;
    }
    // ---- Name and starting town
    {
        const FString Formatted=FACECharacterCreation::FormatName(Sel.Name.TrimStartAndEnd());
        Body->AddSlot().AutoHeight().Padding(0,0,0,4)[K::TextField(Sel.Name,TEXT("Character name"),[this](const FString& V){Creation->Selection.Name=V;},[this](){BuildPanel();},false,56)];
        Body->AddSlot().AutoHeight().Padding(8,2,8,10)[K::Text(Formatted.IsEmpty()?TEXT("1 to 32 letters. Names are checked by the server."):TEXT("Appears as ")+Formatted,K::Font::Footnote(),K::Color::Tertiary())];
        if(H)
        {
            TArray<TSharedRef<SWidget>> Towns;
            TArray<uint32> Starts=H->PrimaryStarts;for(uint32 S:H->SecondaryStarts)Starts.AddUnique(S);
            for(uint32 S:Starts)if(Model.StartAreas.IsValidIndex(S))
            {
                K::FRow R;R.Title=Model.StartAreas[S];R.bSelected=S==Sel.StartArea;R.Subtitle=H->PrimaryStarts.Contains(S)?TEXT("Your heritage's home"):FString();
                if(R.bSelected)R.Accessory=K::Text(TEXT("✓"),K::Font::Headline(),K::Color::Accent());
                R.OnTap=[this,S](){Creation->Selection.StartArea=S;BuildPanel();};
                Towns.Add(K::Row(R));
            }
            Body->AddSlot().AutoHeight()[K::Section(TEXT("Starting town"),Towns)];
        }
        // Summary of the choices so far.
        TArray<TSharedRef<SWidget>> Summary;
        auto Line=[&](const FString& L,const FString& V){K::FRow R;R.Title=L;R.Trailing=V;Summary.Add(K::Row(R));};
        Line(TEXT("Heritage"),FString::Printf(TEXT("%s %s"),Sex?*Sex->Name:TEXT(""),H?*H->Name:TEXT("")));
        Line(TEXT("Profession"),H && H->Professions.IsValidIndex(Sel.Profession)?H->Professions[Sel.Profession].Name:TEXT("Custom"));
        TArray<FString> Attrs;for(int32 I=0;I<6;++I)Attrs.Add(FString::Printf(TEXT("%s %d"),AttributeShort[I],Sel.Attributes[I]));
        Line(TEXT("Attributes"),FString::Join(Attrs,TEXT(" · ")));
        int32 Trained=0,Spec=0;for(uint32 L_:Sel.Skills){if(L_==2)++Trained;if(L_==3)++Spec;}
        Line(TEXT("Skills"),FString::Printf(TEXT("%d specialized · %d trained"),Spec,Trained));
        Line(Model.AttributeCredits()<0 || Model.SkillCredits()<0?TEXT("Balance"):TEXT("Unspent"),Balance(Model.AttributeCredits(),TEXT("attribute points"))+TEXT(" · ")+Balance(Model.SkillCredits(),TEXT("skill credits")));
        Body->AddSlot().AutoHeight()[K::Section(TEXT("Summary"),Summary)];
        return Body;
    }
}

TSharedPtr<SWidget> UACEMobileWidget::BuildCreatorPage(FString& Subtitle,TSharedPtr<SWidget>& Accessory)
{
    const bool Desktop=ACEMobile::IsDesktopUI();
    auto Body=SNew(SVerticalBox);
    if(!Creation)
    {
        // The DAT is not loaded: say so, and offer the way back.
        Body->AddSlot().AutoHeight().Padding(12)[K::Text(CreationMessage.IsEmpty()?TEXT("Character creation needs the retail game files."):CreationMessage,K::Font::Body(),K::Color::Label(),true)];
        Body->AddSlot().AutoHeight().Padding(12)[K::Button(TEXT("Back to characters"),[this](){OpenPanel("Characters");},K::EButton::Primary,true,52)];
        return Body;
    }
    const bool Pending=Client->GetSession()->IsCharacterCreationPending();
    const auto* H=Creation->Heritage();const auto* Sex=Creation->Sex();
    Subtitle=FString::Printf(TEXT("%s %s · %s"),Sex?*Sex->Name:TEXT(""),H?*H->Name:TEXT(""),
        H && H->Professions.IsValidIndex(Creation->Selection.Profession)?*H->Professions[Creation->Selection.Profession].Name:TEXT("Custom"));
    const float PreviewW=Desktop?520.f:300.f;
    // Left: the turntable preview, sized to the card's height.
    bPreviewFace=CreationTab==4 && !PageInts.FindRef("FullBody");
    auto Turn=SNew(SCreatorTurntable)[SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[CharacterPreview(FVector2D(PreviewW,PreviewW*4/3))]];
    Turn->OnTurn=[this](float D){RotatePreview(-D);};
    auto Preview=SNew(SVerticalBox)
        +SVerticalBox::Slot().FillHeight(1)[K::Material(Turn,K::CardRadius,FMargin(6),false,FLinearColor(0,0,0,.35f))]
        +SVerticalBox::Slot().AutoHeight().Padding(0,8,0,0)[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(6,0)[K::Text(TEXT("Drag to turn"),K::Font::Footnote(),K::Color::Tertiary())]
            +SHorizontalBox::Slot().AutoWidth()[CreationTab==4?K::Chip(bPreviewFace?TEXT("Full body"):TEXT("Face"),false,[this](){PageInts.Add("FullBody",bPreviewFace?1:0);BuildPanel();}):SNullWidget::NullWidget]]
        +SVerticalBox::Slot().AutoHeight().Padding(0,8,0,0)[K::Button(TEXT("Surprise me"),[this](){Creation->RandomizeCharacter();Creation->Selection.Slot=Client->GetCharacters().Num();BuildPanel();},K::EButton::Secondary,!Pending,48)];
    // Right: steps, the step's content, and Back / Next (Create on the last step).
    TArray<FString> Steps;for(const TCHAR* S:StepNames)Steps.Add(S);
    auto Content=SNew(SVerticalBox);
    if(!CreationMessage.IsEmpty())Content->AddSlot().AutoHeight().Padding(0,0,0,8)[K::Material(K::Text(CreationMessage,K::Font::Callout(),K::Color::Label(),true),12,FMargin(12),false,K::Color::Danger().CopyWithNewOpacity(.25f))];
    if(Pending)Content->AddSlot().AutoHeight().Padding(8)[K::Text(TEXT("Creating your character on the server…"),K::Font::Body(),K::Color::Secondary())];
    else Content->AddSlot().AutoHeight()[CreatorStep()];
    const float KeepOffset=PendingSheetMotion==0 && SheetScrollPage==Panel && SheetScroll.IsValid() && PageInts.FindRef("CreatorTab")==CreationTab?SheetScroll.Pin()->GetScrollOffset():0.f;
    PageInts.Add("CreatorTab",CreationTab);
    TSharedPtr<SScrollBox> Scroll=SNew(SScrollBox).ScrollBarThickness(FVector2D(5,5))+SScrollBox::Slot().Padding(0,0,8,12)[Content];
    if(KeepOffset>0)Scroll->SetScrollOffset(KeepOffset);
    SheetScroll=Scroll;SheetScrollPage=Panel;
    const bool Last=CreationTab>=5;
    auto Footer=SNew(SHorizontalBox)
        +SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(Desktop?200.f:150.f)[K::Button(CreationTab==0?TEXT("Cancel"):TEXT("Back"),[this]()
        {
            if(CreationTab==0){if(!Client->GetSession()->IsCharacterCreationPending()){Creation.Reset();CreationMessage.Reset();OpenPanel("Characters");}}
            else {--CreationTab;CreationMessage.Reset();BuildPanel();}
        },K::EButton::Secondary,!Pending,52)]]
        +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).HAlign(HAlign_Center)[K::Text(FString::Printf(TEXT("Step %d of 6"),CreationTab+1),K::Font::Footnote(),K::Color::Tertiary())]
        +SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(Desktop?260.f:200.f)[K::Button(Last?TEXT("Create character"):FString::Printf(TEXT("Next: %s"),StepNames[FMath::Min(CreationTab+1,5)]),[this,Last]()
        {
            if(!Last){++CreationTab;CreationMessage.Reset();BuildPanel();return;}
            Creation->Selection.Name=FACECharacterCreation::FormatName(Creation->Selection.Name.TrimStartAndEnd());
            if(Creation->Validate(CreationMessage) && !Client->GetSession()->CreateCharacter(Creation->Selection))CreationMessage=TEXT("Unable to create the character. Check the connection and that a character slot is free.");
            else if(CreationMessage.IsEmpty())K::Haptic(K::EHaptic::Success);
            BuildPanel();
        },K::EButton::Primary,!Pending,52)]];
    auto Right=SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,10)[K::Segmented(Steps,CreationTab,[this](int32 I){CreationTab=I;CreationMessage.Reset();BuildPanel();})]
        +SVerticalBox::Slot().FillHeight(1)[Scroll.ToSharedRef()]
        +SVerticalBox::Slot().AutoHeight().Padding(0,10,0,0)[Footer];
    Body->AddSlot().FillHeight(1)[SNew(SHorizontalBox)
        +SHorizontalBox::Slot().AutoWidth().Padding(0,0,Desktop?24.f:14.f,0)[SNew(SBox).WidthOverride(PreviewW)[Preview]]
        +SHorizontalBox::Slot().FillWidth(1)[Right]];
    const bool Over=Creation->AttributeCredits()<0 || Creation->SkillCredits()<0;
    Accessory=K::Material(SNew(STextBlock).Font(K::Font::Footnote()).ColorAndOpacity(K::Color::Label())
        .Text_Lambda([this](){return FText::FromString(Creation?Balance(Creation->AttributeCredits(),TEXT("points"))+TEXT(" · ")+Balance(Creation->SkillCredits(),TEXT("credits")):FString());}),12,FMargin(12,6),false,
        Over?K::Color::Warning().CopyWithNewOpacity(.35f):K::Color::Fill());
    return Body;
}

void UACEMobileWidget::ShowCreatorScreen(const FString& Title,const FString& Subtitle,TSharedRef<SWidget> Body,TSharedPtr<SWidget> Accessory)
{
    if(!PanelHost || !RootFrame)return;
    const bool Desktop=ACEMobile::IsDesktopUI();
    const FVector2D Screen=RootFrame->GetTickSpaceGeometry().GetLocalSize();
    const FMargin InsetPx=Desktop?FMargin(0):ACEMobileSafeArea::InsetsPixels();
    const float SafeH=float(Screen.Y-InsetPx.Top-InsetPx.Bottom);
    const float Scale=ViewSize.Y>1 && SafeH>1?SafeH/float(ViewSize.Y):1.f;
    const FVector2D View=Screen.Y>1?Screen/Scale:FVector2D(ViewSize);
    const FMargin Inset(InsetPx.Left/Scale,InsetPx.Top/Scale,InsetPx.Right/Scale,InsetPx.Bottom/Scale);
    PanelBuiltSize=ViewSize;PanelBuiltScreen=Screen;SheetSlide.Reset();PendingSheetMotion=0;
    auto* Dat=GetGameInstance()->GetSubsystem<UACEDatSubsystem>();
    const FACELobbyArt* Art=Dat && Dat->IsDatReady()?ACELobbyArt::Load(Dat):nullptr;
    auto Overlay=SNew(SOverlay);
    Overlay->AddSlot()[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(FColor(0x0B,0x10,0x1E)))];
    if(Art)
    {
        if(const FSlateBrush* Back=ACELobbyArt::TintedBackground(0))Overlay->AddSlot()[SNew(SScaleBox).Stretch(EStretch::ScaleToFill)[SNew(SImage).Image(Back)]];
        Overlay->AddSlot()[SNew(SImage).Image(&Art->Vignette)];
    }
    Overlay->AddSlot()[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0,0,0,.45f))];
    auto Bar=SNew(SHorizontalBox);
    auto Titles=SNew(SVerticalBox)+SVerticalBox::Slot().AutoHeight()[K::Text(Title,Desktop?K::Font::Title():K::Font::Headline(),K::Color::Label())];
    if(!Subtitle.IsEmpty())Titles->AddSlot().AutoHeight()[K::Text(Subtitle,K::Font::Subhead(),K::Color::Secondary())];
    Bar->AddSlot().FillWidth(1).VAlign(VAlign_Center)[Titles];
    if(Accessory)Bar->AddSlot().AutoWidth().VAlign(VAlign_Center)[Accessory.ToSharedRef()];
    const float Margin=Desktop?40.f:16.f;
    // One card over the backdrop: as large as the screen allows, up to 2200 x 1300 units on a big display.
    const float W=FMath::Min(2200.f,float(View.X)-Inset.Left-Inset.Right-2*Margin),Hgt=FMath::Min(1300.f,float(View.Y)-Inset.Top-Inset.Bottom-2*Margin);
    Overlay->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(Inset.Left,Inset.Top,Inset.Right,Inset.Bottom)
        [SNew(SBox).WidthOverride(W).HeightOverride(Hgt)[K::Material(SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight().Padding(Desktop?24.f:16.f,Desktop?18.f:10.f,Desktop?24.f:16.f,Desktop?14.f:8.f)[Bar]
            +SVerticalBox::Slot().FillHeight(1).Padding(Desktop?24.f:14.f,0,Desktop?24.f:14.f,Desktop?20.f:10.f)[Body],Desktop?26.f:K::SheetRadius,FMargin(0),true,K::Color::MaterialThick())]];
    PanelCloseAt=0;
    PanelHost->SetContent(SNew(SDPIScaler).DPIScale(Scale)[Overlay]);
    PanelHost->SetVisibility(EVisibility::Visible);
}
