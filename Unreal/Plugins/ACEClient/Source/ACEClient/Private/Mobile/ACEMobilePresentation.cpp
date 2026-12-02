#include "Mobile/ACEMobileWidget.h"
#include "ACEPlayerController.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACESession.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UI/ACEUIResourceResolver.h"
#include "Mods/ACEPluginIcon.h"
#include "Algo/AnyOf.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Rendering/DrawElements.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "UI/ACERadarVisuals.h"
#include "Mobile/ACEMobileKit.h"

namespace
{
const FLinearColor MobileControlInk(.018f,.029f,.043f),White(FColor(0xF6,0xEF,0xDE)),Muted(FColor(0xDC,0xD1,0xB8)),Accent(FColor(0xB4,0xA8,0xFF)),MobileControlEdge(.45f,.56f,.60f,.65f);
uint32 ModeIcon(int32 Mode)
{return Mode==2?0x06004CEE:Mode==4?0x06004CF0:Mode==8?0x06004CF2:0x06004CEC;}
// End-of-retail classic_gameplay / RootGameplay_FloatyVitals_Field:
// meter_background and meter_foreground left/middle/right pieces (16px high).
constexpr uint32 VitalArt[3][6]={
    {0x0600747E,0x0600747F,0x06007480,0x06007481,0x06007482,0x06007483},
    {0x06007484,0x06007485,0x06007486,0x06007487,0x06007488,0x06007489},
    {0x0600748A,0x0600748B,0x0600748C,0x0600748D,0x0600748E,0x0600748F}};
}

void UACEMobileWidget::RefreshPresentation()
{
    // Icons for the buff strip (Paint is const and reads the cache).
    for(const auto& Buff:BuffStrip())SpellIcon(Buff.Key);
    auto* R=Client?Client->GetUIResourceResolver():nullptr;
    if(!R)return;
    for(const auto& BarArt:VitalArt)for(uint32 Id:BarArt)
        if(!VitalTextures.FindRef(Id))if(auto* Texture=R->ResolveTexture(Id))VitalTextures.Add(Id,Texture);
    auto* Dat=R->GetDatSubsystem();auto* Binder=PC?PC->GetActionDeckBinder():nullptr;
    const auto& Bar=Client->GetSpellBar(Client->GetActiveSpellBar());
    // Read the same selection CastSelectedHotbarSpell consumes. The touch wheel
    // is only one way to change it; desktop hotbars and plugins can also select.
    const int32 Selected=Binder?(Binder->SelectedCombatSpellSlot<0?Binder->BuiltInSpellId:
        (Bar.IsValidIndex(Binder->SelectedCombatSpellSlot)?Bar[Binder->SelectedCombatSpellSlot]:0)):0;
    SelectedSpell=Selected;
    const int32 Mode=Binder?Binder->CombatMode:1;
    const int32 AttackMode=Mode==1 && Binder?Binder->ResolveEquippedCombatMode():Mode;
    auto Resource=[&](FACEMobileActionVisual& V,uint32 Id){V.ResourceId=Id;V.Icon=R->ResolveTexture(Id);};
    auto Spell=[&](FACEMobileActionVisual& V,int32 Id)
    {
        V.SpellId=Id;V.Available=Id!=0;V.Detail=TEXT("Choose a spell");
        if(Id){uint32 Did=0;if(Dat)Dat->TryGetSpellInfo(Id,V.Detail,Did);V.ResourceId=Did;V.Icon=R->ResolveSpellIcon(Id);}
    };
    auto Item=[&](FACEMobileActionVisual& V,int32 Id)
    {
        V.ObjectId=Id;FACEWorldObject Object;V.Available=Client->GetWorldObject(Id,Object);
        if(Id!=0 && Id==Client->GetPlayerGuid()){Resource(V,0x06004CF7);V.Detail=TEXT("Target self");V.Available=true;return;}
        if(!V.Available){V.Detail=TEXT("Empty shortcut");return;}
        V.Detail=Object.Name;V.ResourceId=Object.IconId;
        V.Background=R->ResolveItemBackground(Object.ItemType,Object.IconUnderlayId);
        V.Icon=R->ResolveItemForeground(Object.IconId,Object.IconOverlayId,Object.UiEffects,false,Object.Structure,Object.MaxStructure);
        if(Object.StackSize>1)V.Badge=FString::FromInt(Object.StackSize);
    };
    TSet<FName> Names={"Attack","Cast","Combat","Inventory","Map","Inspect","Chat","Plugins","Menu","Spell wheel","Equipment","Spellbook","Hotbars","Character","Fellowship","Allegiance","Loot","Vendor","Trade","Salvage","Options","Touch settings","Video","Combat settings","Buffs","Quick","Search","Cheats"};
    for(const auto& C:Layout)if(C.bVisible)Names.Add(C.Action);
    // Mac action bar: the retail shortcut bar (1-9) and the spell tab (12 slots).
    if(ACEMobile::IsDesktopUI())
    {
        for(int32 I=1;I<=9;++I)Names.Add(FName(*FString::Printf(TEXT("Shortcut %d"),I)));
        for(int32 I=1;I<=12;++I)Names.Add(FName(*FString::Printf(TEXT("Spell %d"),I)));
    }
    for(FName Name:Names)
    {
        FACEMobileActionVisual V;V.Label=Name.ToString();V.Detail=V.Label;
        const FString Action=Name.ToString();
        if(Action.StartsWith(TEXT("Hotkey ")))
        {
            // Hotkey slots show what they are bound to in the active set.
            const int32 Slot=FCString::Atoi(*Action.Mid(7))-1;
            const FString Binding=Settings && Settings->ActiveHotkeys().Slots.IsValidIndex(Slot)?Settings->ActiveHotkeys().Slots[Slot]:FString();
            FString Kind,Value;
            if(!Binding.Split(TEXT(":"),&Kind,&Value)){V.Label=TEXT("Set");V.Detail=TEXT("Long-press to assign");}
            else
            {
                if(Kind==TEXT("Spell"))Spell(V,FCString::Atoi(*Value));
                else if(Kind==TEXT("Item"))Item(V,FCString::Atoi(*Value));
                else if(Kind==TEXT("Panel"))Resource(V,Value==TEXT("Inventory")?0x06004CF7:Value==TEXT("Character")?0x06001122:0x06001119);
                else if(Kind==TEXT("Cmd"))Resource(V,0x0600111F);
                else Resource(V,0x0600111C);
                V.Label=HotkeyLabel(Binding);
            }
        }
        else if(Name=="Combat")
        {
            // Names the mode it switches to: War (to the equipped combat mode) or Peace.
            const int32 Target=Mode==1 && Binder?Binder->ResolveEquippedCombatMode():1;
            Resource(V,ModeIcon(Target));V.Label=Mode==1?TEXT("War"):TEXT("Peace");V.Detail=TEXT("Change combat mode");
        }
        else if(Name=="Cast" || Name=="Attack")
        {
            if(Name=="Cast" || AttackMode==8){Spell(V,Selected);V.Label=TEXT("Cast");}
            else {Resource(V,ModeIcon(AttackMode));V.Detail=AttackMode==4?TEXT("Missile attack"):TEXT("Melee attack");}
        }
        else if(Action.StartsWith(TEXT("Shortcut ")))
        {const int32 SlotIndex=FCString::Atoi(*Action.Mid(9))-1;Item(V,Client->GetShortcutObject(SlotIndex));V.Label=FString::Printf(TEXT("Item %d"),SlotIndex+1);}
        else if(Action.StartsWith(TEXT("Spell ")) && Name!="Spell wheel")
        {const int32 SlotIndex=FCString::Atoi(*Action.Mid(6))-1;Spell(V,Bar.IsValidIndex(SlotIndex)?Bar[SlotIndex]:0);V.Label=FString::Printf(TEXT("Spell %d"),SlotIndex+1);}
        else if(Name=="Use" || Name=="Pick up")
        {FACEWorldObject Object;if(Client->GetWorldObject(Client->GetSelectedObject().Guid,Object) && Object.IconId)Item(V,Object.Guid);else Resource(V,0x06001129);
         if(Name=="Use")V.Label=UseLabel();}
        else if(Name=="Inspect")Resource(V,0x06001127);
        else if(Name=="Inventory" || Name=="Loot" || Name=="Self"){Resource(V,0x06004CF7);if(Name=="Inventory")V.Label=TEXT("Bag");}
        else if(Name=="Spell wheel" || Name=="Spellbook" || Name=="Hotbars")
        {Resource(V,0x06001119);if(Name=="Spell wheel")V.Label=TEXT("Spells");}
        else if(Name=="Chat" || Name=="Fellowship" || Name=="Allegiance" || Name=="Trade")Resource(V,0x0600111F);
        else if(Name=="Character" || Name=="Equipment" || Name=="Salvage")Resource(V,0x06001122);
        else if(Name=="Combat settings")Resource(V,ModeIcon(2));
        else if(Name=="Next target" || Name=="Previous target"){V.Label=Name=="Next target"?(Mode!=1?TEXT("Nearest"):TEXT("Next")):TEXT("Prev");}
        else if(Name=="Height")
        {
            const uint32 H=Binder?Binder->CombatAttackHeight:2;
            V.Label=H==1?TEXT("High"):H==3?TEXT("Low"):TEXT("Mid");V.Detail=TEXT("Attack height (tap to change)");
        }
        else if(Name=="Buffs"){Resource(V,0x06001119);}
        else if(Name=="Quick"){Resource(V,0x0600111F);}
        else if(Name=="Search"){Resource(V,0x06001127);}
        else if(Name=="Cheats"){Resource(V,0x06001122);}
        else if(Name=="Heal"){Resource(V,0x06001122);}
        else if(Name=="Jump" || Name=="Walk")
        {FString SkillName;uint32 Did=0;if(Dat && Dat->TryGetSkillInfo(Name=="Jump"?22:24,SkillName,Did))Resource(V,Did);}
        else if(Name!="Move" && Name!="Turn" && Name!="Cancel")Resource(V,0x0600111C);
        ActionVisuals.Add(Name,MoveTemp(V));
    }
    // Spell row icons for magic mode (Paint is const and only reads this cache).
    for(int32 RowSpell:SpellRow())SpellIcon(RowSpell);
    // Only visible bindings and the fixed menu set retain textures.
    for(auto It=ActionVisuals.CreateIterator();It;++It)if(!Names.Contains(It.Key()))It.RemoveCurrent();
}

TSharedRef<SWidget> UACEMobileWidget::MenuTile(FName Page,TFunction<void()> Click)
{
    static const FButtonStyle Style=FButtonStyle()
        .SetNormal(FSlateRoundedBoxBrush(MobileControlInk,12,MobileControlEdge,1))
        .SetHovered(FSlateRoundedBoxBrush(FLinearColor(.035f,.10f,.13f),12,Accent,1))
        .SetPressed(FSlateRoundedBoxBrush(FLinearColor(.06f,.20f,.22f),12,Accent,2));
    TSharedPtr<FSlateBrush> Brush=MakeShared<FSlateBrush>();Brush->ImageSize=FVector2D(32,32);
    if(const auto* Visual=ActionVisuals.Find(Page))if(Visual->Icon)
    {Brush->SetResourceObject(Visual->Icon);Brush->ImageSize=FVector2D(Visual->Icon->GetSizeX(),Visual->Icon->GetSizeY());}
    TSharedRef<SWidget> Icon=Page=="Plugins"?StaticCastSharedRef<SWidget>(SNew(SACEPluginIcon).Id(TEXT("mobile.plugins"))):
        StaticCastSharedRef<SWidget>(SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SImage).Image_Lambda([Brush]()->const FSlateBrush*{return Brush.Get();})]);
    return SNew(SBox).MinDesiredHeight(68)[SNew(SButton).Tag(Page).ButtonStyle(&Style).IsFocusable(false)
        .TouchMethod(EButtonTouchMethod::PreciseTap).ContentPadding(10).OnClicked_Lambda([Click=MoveTemp(Click)](){Click();return FReply::Handled();})
        [SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,10,0)[SNew(SBox).WidthOverride(32).HeightOverride(32)[Icon]]
            +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromName(Page))
                .Font(FCoreStyle::GetDefaultFontStyle("Regular",20)).ColorAndOpacity(White).AutoWrapText(true)]]];
}

int32 UACEMobileWidget::Paint(const FGeometry& G,FSlateWindowElementList& Out,int32 Layer)const
{
    if(ACEMobile::IsDesktopUI())return DesktopPaint(G,Out,Layer); // Mac HUD: ACEMobileDesktop.cpp
    if(!Client || Client->GetSessionState()!=EACESessionState::InWorld || !Settings)return Layer;
    const float Scale=G.GetLocalSize().Y/ViewSize.Y;
    // HUD capsules: translucent so the world shows, but dark enough for outlined text.
    const FLinearColor HudFill(FColor(0x14,0x15,0x18,0xB0));
    auto Geo=[&](FVector2D P,FVector2D S){return G.ToPaintGeometry(FVector2f(S*Scale),FSlateLayoutTransform(FVector2f(P*Scale)));};
    auto Round=[&](FVector2D P,FVector2D S,FLinearColor Fill,float Radius,FLinearColor Border=MobileControlEdge,float Thickness=1.f)
    {FSlateRoundedBoxBrush Brush(Fill,Radius*Scale,Border,Thickness*Scale);FSlateDrawElement::MakeBox(Out,Layer,Geo(P,S),&Brush,ESlateDrawEffect::None,Fill);};
    auto ImageInBox=[&](FVector2D P,FVector2D Size,UTexture2D* Texture,float Alpha=1.f)
    {
        if(!Texture)return;
        const FVector2D Native(Texture->GetSizeX(),Texture->GetSizeY());
        const auto R=ACEMobile::FitImage(Native,FSlateRect(P.X,P.Y,P.X+Size.X,P.Y+Size.Y));
        FSlateBrush Brush;Brush.SetResourceObject(Texture);Brush.ImageSize=Native;
        FSlateDrawElement::MakeBox(Out,Layer+1,Geo({R.Left,R.Top},R.GetSize()),&Brush,ESlateDrawEffect::None,FLinearColor(1,1,1,Alpha));
    };
    auto Image=[&](FVector2D P,float Size,UTexture2D* Texture,float Alpha=1.f){ImageInBox(P,{Size,Size},Texture,Alpha);};
    auto Text=[&](FVector2D P,FVector2D Size,const FString& Value,float Font=18,FLinearColor Color=White,bool Center=true,bool Fit=false)
    {
        if(Value.IsEmpty())return;
        auto Measure=FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
        FString Display=Value;auto FontInfo=FCoreStyle::GetDefaultFontStyle("Bold",FMath::Max(1,FMath::RoundToInt(Font*Scale)));
        FVector2D Extent=Measure->Measure(Display,FontInfo)/Scale;
        // Short control labels should survive font pixel rounding at every UI
        // scale. Keep long rebindings readable by limiting shrink before ellipsis.
        const int32 MinimumFont=FMath::Max(1,FMath::FloorToInt(FontInfo.Size*.8f));
        while(Fit && (Extent.X>Size.X || Extent.Y>Size.Y) && FontInfo.Size>MinimumFont)
        {--FontInfo.Size;Extent=Measure->Measure(Display,FontInfo)/Scale;}
        while(Extent.X>Size.X && Display.Len()>3){Display.LeftChopInline(Display.EndsWith(TEXT("..."))?4:1);Display+=TEXT("...");Extent=Measure->Measure(Display,FontInfo)/Scale;}
        const FVector2D Offset(Center?(Size.X-Extent.X)*.5:0,(Size.Y-Extent.Y)*.5);
        // Text remains opaque even when the user makes the control backplates translucent.
        FSlateDrawElement::MakeText(Out,Layer+3,Geo(P+Offset,{1,1}),Display,FontInfo,ESlateDrawEffect::None,Color);
    };
    // HUD text over the 3D world: a dark drop shadow keeps it readable on bright ground.
    auto ShadowText=[&](FVector2D P,FVector2D Size,const FString& Value,float Font,FLinearColor Color,bool Center=false)
    {Text(P+FVector2D(1,1.2f),Size,Value,Font,FLinearColor(0,0,0,.85f*Color.A),Center);Text(P,Size,Value,Font,Color,Center);};
    auto Lines=[&](TArray<FVector2D> Points,FLinearColor Color,float Width=2.f)
    {for(auto& P:Points)P*=Scale;FSlateDrawElement::MakeLines(Out,Layer+2,G.ToPaintGeometry(),Points,ESlateDrawEffect::None,Color,true,Width*Scale);};
    // Codex drawing: flat ink, gold hairlines, diamonds (see Docs/macOS/DESIGN.md).
    const FLinearColor Ink(FColor(0x07,0x09,0x0F,0x8C)),GoldLine(FColor(0xC9,0xA2,0x4A,0x80)),Gold(FColor(0xC9,0xA2,0x4A)),Red(FColor(0xE0,0x60,0x5A)),Parch(FColor(0xED,0xE4,0xCF));
    static const FSlateBrush* WhiteBrush=FCoreStyle::Get().GetBrush("WhiteBrush");
    auto Fill=[&](FVector2D P,FVector2D S,FLinearColor C,int32 L=0){FSlateDrawElement::MakeBox(Out,Layer+L,Geo(P,S),WhiteBrush,ESlateDrawEffect::None,C);};
    auto Frame=[&](FVector2D P,FVector2D S,FLinearColor C,float T=1.3f)
    {Fill(P,{S.X,T},C,2);Fill({P.X,P.Y+S.Y-T},{S.X,T},C,2);Fill({P.X,P.Y+T},{T,S.Y-2*T},C,2);Fill({P.X+S.X-T,P.Y+T},{T,S.Y-2*T},C,2);};
    auto Shape=[&](const TArray<FVector2D>& Pts,FLinearColor C,int32 L=0)
    {
        const FSlateRenderTransform& T=G.GetAccumulatedRenderTransform();const FColor Col=C.ToFColor(true);
        TArray<FSlateVertex> V;TArray<SlateIndex> I;
        for(const FVector2D& P:Pts)V.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(T,FVector2f(P*Scale),FVector2f(.5f,.5f),Col));
        for(int32 N=1;N+1<Pts.Num();++N){I.Add(0);I.Add(SlateIndex(N));I.Add(SlateIndex(N+1));}
        FSlateDrawElement::MakeCustomVerts(Out,Layer+L,FSlateApplication::Get().GetRenderer()->GetResourceHandle(*WhiteBrush),V,I,nullptr,0,0);
    };
    auto RingPts=[&](FVector2D C,float R,int32 N=64){TArray<FVector2D> P;for(int32 K=0;K<=N;++K){const float A=2*PI*K/N;P.Add(C+FVector2D(FMath::Cos(A),FMath::Sin(A))*R);}return P;};
    auto Disc=[&](FVector2D C,float R,FLinearColor Col,int32 L=0){auto P=RingPts(C,R,FMath::Clamp(int32(R),12,64));P.Pop();Shape(P,Col,L);};
    auto Dia=[&](FVector2D C,float H){return TArray<FVector2D>{C+FVector2D(0,-H),C+FVector2D(H,0),C+FVector2D(0,H),C+FVector2D(-H,0)};};
    auto DiaEdge=[&](FVector2D C,float H,FLinearColor Col,float W){TArray<FVector2D> P=Dia(C,H);const FVector2D Close=P[0];P.Add(Close);Lines(P,Col,W);};
    // Serif and small-caps text with a shadow, for names and labels over the world.
    auto Styled=[&](FVector2D P,FVector2D Size,const FString& Value,bool bSerif,float Font,FLinearColor Color,bool Center,bool bPlate=true)
    {
        if(Value.IsEmpty())return;
        FSlateFontInfo Info=bSerif?ACEMobileKit::Font::Serif(1,Font*Scale):FCoreStyle::GetDefaultFontStyle("Bold",FMath::Max(1,FMath::RoundToInt(Font*Scale)));
        if(!bSerif){Info.Size=FMath::Max(1.f,Info.Size*1.25f);Info.LetterSpacing=160;}
        FString D=bSerif?Value:Value.ToUpper();
        auto Measure=FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
        FVector2D E=Measure->Measure(D,Info)/Scale;
        // Shrink to fit (to 80%) before giving up characters.
        if(E.X>Size.X && !bSerif){Info.LetterSpacing=40;E=Measure->Measure(D,Info)/Scale;} // tighten tracking, never shrink
        while(E.X>Size.X && D.Len()>3){D.LeftChopInline(D.EndsWith(TEXT("…"))?2:1);D+=TEXT("…");E=Measure->Measure(D,Info)/Scale;}
        const FVector2D Off(Center?(Size.X-E.X)*.5:0,(Size.Y-E.Y)*.5);
        // Over the world, text sits on a tight ink plate; inside a control it doesn't need one.
        if(bPlate)FSlateDrawElement::MakeBox(Out,Layer+2,Geo(P+Off-FVector2D(5,1.5f),E+FVector2D(10,3)),WhiteBrush,ESlateDrawEffect::None,FLinearColor(FColor(0x07,0x09,0x0F,0xC8)).CopyWithNewOpacity(.78f*Color.A));
        else FSlateDrawElement::MakeText(Out,Layer+3,Geo(P+Off+FVector2D(.8f,1.4f),{1,1}),D,Info,ESlateDrawEffect::None,FLinearColor(0,0,0,.9f*Color.A));
        FSlateDrawElement::MakeText(Out,Layer+3,Geo(P+Off,{1,1}),D,Info,ESlateDrawEffect::None,Color);
    };
    auto PlateText=[&](FVector2D P,FVector2D Size,const FString& Value,float Font,FLinearColor Color,bool Center=false)
    {
        if(Value.IsEmpty())return;
        FSlateFontInfo Info=FCoreStyle::GetDefaultFontStyle("Regular",FMath::Max(1,FMath::RoundToInt(Font*Scale)));
        auto Measure=FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
        FString D=Value;FVector2D E=Measure->Measure(D,Info)/Scale;
        while(E.X>Size.X && D.Len()>3){D.LeftChopInline(D.EndsWith(TEXT("…"))?2:1);D+=TEXT("…");E=Measure->Measure(D,Info)/Scale;}
        const FVector2D Off(Center?(Size.X-E.X)*.5:0,(Size.Y-E.Y)*.5);
        FSlateDrawElement::MakeBox(Out,Layer+2,Geo(P+Off-FVector2D(5,1.5f),E+FVector2D(10,3)),WhiteBrush,ESlateDrawEffect::None,FLinearColor(FColor(0x07,0x09,0x0F,0xC8)).CopyWithNewOpacity(.78f*Color.A));
        FSlateDrawElement::MakeText(Out,Layer+3,Geo(P+Off,{1,1}),D,Info,ESlateDrawEffect::None,Color);
    };
    auto Key=[&](FVector2D P,FVector2D S,const FString& Label,bool Active=false)
    {Fill(P,S,Active?FLinearColor(FColor(0x6F,0x5B,0xEA,0x60)):FLinearColor(FColor(0x07,0x09,0x0F,0xEB)));Frame(P,S,Active?Accent:GoldLine);Styled(P+FVector2D(6,0),S-FVector2D(12,0),Label,false,12,White,true,false);};
    auto Visual=[&](FName Name,FVector2D P,FVector2D Size)
    {
        if(const auto* V=ActionVisuals.Find(Name))
        {ImageInBox(P,Size,V->Background);ImageInBox(P,Size,V->Icon,V->Available?1.f:.4f);return V->Icon!=nullptr;}
        return false;
    };
    if(bEditing)
    {
        Key({8,12},{132,64},TEXT("Done"));Key({154,12},{146,64},TEXT("Rebind"));Key({314,12},{146,64},TEXT("Resize"));Key({ViewSize.X-152,12},{144,64},TEXT("Reset"));
        Text({480,12},{ViewSize.X-648,64},Layout.IsValidIndex(SelectedControl)?Layout[SelectedControl].Action.ToString():TEXT("Tap a control"));
    }
    else
    {
        const auto& V=Client->GetPlayerVitalsView();
        const int32 Current[]={V.Health,V.Stamina,V.Mana},Max[]={V.MaxHealth,V.MaxStamina,V.MaxMana};
        // Vitals: no capsule; three thin bars with serif numbers and an XP hairline.
        {
            const FVector2D VP(12,HudTop),VS(336,40);
            const FLinearColor Colors[]={Red,FLinearColor(FColor(0xE8,0xB3,0x5A)),FLinearColor(FColor(0x6F,0xA3,0xF2))};
            for(int32 I=0;I<3;++I)
            {
                const float X=VP.X+4+I*110,Frac=FMath::Clamp(float(Current[I])/FMath::Max(1,Max[I]),0.f,1.f);
                Styled({X,VP.Y},{100,20},FString::Printf(TEXT("%d / %d"),Current[I],Max[I]),true,15,White,false);
                Fill({X,VP.Y+22},{96,6},FLinearColor(FColor(0x07,0x09,0x0F,0x99)));
                Fill({X,VP.Y+22},{96,6},FLinearColor(FColor(0xED,0xE4,0xCF,0x30)),1);
                if(Frac>0)Fill({X,VP.Y+22},{96*Frac,6},Colors[I],2);
            }
            if(auto* Dat=GetGameInstance()?GetGameInstance()->GetSubsystem<UACEDatSubsystem>():nullptr)
            {
                int64 Need=0;float Progress=0;
                if(Dat->TryGetXpToNextLevel(V.TotalExperience,V.Level,Need,&Progress))
                {
                    Fill({VP.X+4,VP.Y+VS.Y-5},{316,2},FLinearColor(FColor(0xED,0xE4,0xCF,0x26)));
                    Fill({VP.X+4,VP.Y+VS.Y-5},{316*FMath::Clamp(Progress,0.f,1.f),2},Gold,1);
                }
            }
        }
        const auto Header=HeaderButtons();
        const float HeaderLeft=ViewSize.X-HeaderPitch*Header.Num();
        // Target bar (top centre), with health once the server reports it.
        const auto Selected=Client->GetSelectedObject();
        if(Selected.Guid && !Selected.Name.IsEmpty())
        {
            const FSlateRect Bar=TargetBarRect();
            // Top centre: ‹ name and health › . Tap the arrows (or swipe) to cycle
            // targets, tap the name for its details. A new target slides in.
            const double Now=FPlatformTime::Seconds();
            if(AnimTargetGuid!=Selected.Guid){AnimTargetGuid=Selected.Guid;AnimTargetAt=Now;}
            const float T=FMath::Clamp(float(Now-AnimTargetAt)/.22f,0.f,1.f),Ease=1-FMath::Pow(1-T,3);
            const float Slide=(1-Ease)*28*AnimTargetDir,Alpha=.25f+.75f*Ease;
            const float W=Bar.GetSize().X-2*TargetArrowWidth-8;
            const float X0=Bar.Left+TargetArrowWidth+4+Slide;
            Fill({X0+W*.12f,Bar.Top},{W*.76f,48},FLinearColor(FColor(0x07,0x09,0x0F,0x8C)).CopyWithNewOpacity(.55f*Alpha));
            Styled({X0,Bar.Top+2},{W,28},Selected.Name,true,20,White.CopyWithNewOpacity(Alpha),true);
            if(Selected.bShowHealth)
            {
                const float H=FMath::Clamp(Selected.HealthFraction,0.f,1.f);
                Fill({X0+20,Bar.Bottom-12},{W-40,3},FLinearColor(FColor(0xED,0xE4,0xCF,0x30)).CopyWithNewOpacity(.19f*Alpha));
                Fill({X0+20,Bar.Bottom-12},{(W-40)*H,3},Red.CopyWithNewOpacity(Alpha),1);
            }
            else Styled({X0,Bar.Bottom-22},{W,16},TEXT("Tap for details"),false,10,Muted.CopyWithNewOpacity(Alpha),true);
            // Chevron buttons at both ends.
            for(int32 Side:{-1,1})
            {
                const float CX=Side<0?Bar.Left+TargetArrowWidth*.5f:Bar.Right-TargetArrowWidth*.5f,CY=Bar.GetCenter().Y;
                Lines({FVector2D(CX-Side*5.f,CY-9),FVector2D(CX+Side*5.f,CY),FVector2D(CX-Side*5.f,CY+9)},ACEMobileKit::Color::Accent(),2.5f);
            }
        }
        // Text feed: the newest lines fade after ten seconds. Tap for the full log.
        if(!bLogOpen)
        {
            const double Now=FPlatformTime::Seconds();
            TArray<const FFeedLine*> Recent;
            for(int32 I=Feed.Num()-1;I>=0 && Recent.Num()<5;--I){if(Now-Feed[I].Time>10)break;Recent.Insert(&Feed[I],0);}
            const FSlateRect Box=FeedRect();
            if(!Recent.IsEmpty())
            {
                const float Newest=float(Now-Recent.Last()->Time),BoxAlpha=Newest<8?1.f:float(1-(Newest-8)/2);
                for(int32 I=0;I<Recent.Num();++I)
                {
                    const float Age=float(Now-Recent[I]->Time),Alpha=Age<8?1.f:float(1-(Age-8)/2);
                    const FLinearColor C=FMath::Lerp(Recent[I]->Color,Parch,.3f);
                    PlateText({Box.Left+12,Box.Top+4+24.f*I},{Box.GetSize().X-24,22},Recent[I]->Text,14,FLinearColor(C.R,C.G,C.B,Alpha));
                }
            }
        }
        // Radar (top right): heading up, 75 units outdoors / 25 indoors like retail.
        {
            const FVector2D RC=RadarCenter();const float RR=RadarRadius();
            Disc(RC,RR,FLinearColor(FColor(0x07,0x09,0x0F,0x73)));
            Lines(RingPts(RC,RR),GoldLine,1.5f);
            Lines({RC-FVector2D(0,RR-4),RC+FVector2D(0,RR-4)},FLinearColor(FColor(0xED,0xE4,0xCF,0x18)),1);
            Lines({RC-FVector2D(RR-4,0),RC+FVector2D(RR-4,0)},FLinearColor(FColor(0xED,0xE4,0xCF,0x18)),1);
            RadarBlips.Reset();
            FACEPosition Me;
            if(PC && !PC->TryGetLocallyPredictedPosition(Me))Me=Client->GetPlayerPosition();
            if(auto Session=Client->GetSession(); Session && Me.CellId)
            {
                const uint32 MyCell=uint32(Me.CellId);
                const double Range=ACERadarVisuals::RangeAc(MyCell);
                const double MX=((MyCell>>24)&0xFF)*192.0+Me.Location.X,MY=((MyCell>>16)&0xFF)*192.0+Me.Location.Y;
                const FVector Fwd=Me.GetAceForwardInAcSpace();const double SinH=Fwd.X,CosH=Fwd.Y;
                const int32 SelfGuid=Client->GetPlayerGuid();
                for(const auto& Pair:Session->GetWorldObjects())
                {
                    const auto& O=Pair.Value;
                    if(RadarBlips.Num()>=64 || O.bIsSelf || !UACEUIGameplayBinder::ShouldShowOnRadar(O,SelfGuid) || !O.Position.CellId)continue;
                    const uint32 Cell=uint32(O.Position.CellId);
                    const double DX=((Cell>>24)&0xFF)*192.0+O.Position.Location.X-MX,DY=((Cell>>16)&0xFF)*192.0+O.Position.Location.Y-MY;
                    if(DX*DX+DY*DY>Range*Range)continue;
                    const double RelX=DX*CosH-DY*SinH,RelY=DX*SinH+DY*CosH;
                    const FVector2D P=RC+FVector2D(RelX,-RelY)*((RR-6)/Range);
                    FLinearColor Color=UACEUIGameplayBinder::ColorFromRadarBlip(UACEUIGameplayBinder::ResolveRadarColor(O));
                    if(FMath::Abs(O.Position.Location.Z-Me.Location.Z)>=5)Color=Color*.65f;
                    Color.A=1;
                    const float Dot=RR>100?5.f:3.5f;
                    Disc(P,Dot,Color,1);
                    if(O.Guid==Selected.Guid)Lines(RingPts(P,Dot+4,20),White,1.5f);
                    RadarBlips.Add({O.Guid,P});
                }
                // Map destination (Docs/MAPS.md): amber mark on the radar or its rim, name and distance below.
                FACEPosition Dest;FString DestName;
                const bool bOutdoors=(MyCell&0xFFFF)<0x100;
                if(Session->GetMapDestination(Dest,DestName))
                {
                    const uint32 DC=uint32(Dest.CellId);
                    if(((DC&0xFFFF)<0x100)==bOutdoors && (bOutdoors || (DC&0xFFFF0000u)==(MyCell&0xFFFF0000u)))
                    {
                        const double DX=((DC>>24)&0xFF)*192.0+Dest.Location.X-MX,DY=((DC>>16)&0xFF)*192.0+Dest.Location.Y-MY;
                        const double Dist=FMath::Sqrt(DX*DX+DY*DY);
                        const double RelX=DX*CosH-DY*SinH,RelY=DX*SinH+DY*CosH;
                        const FVector2D Dir=FVector2D(RelX,-RelY).GetSafeNormal();
                        const FLinearColor Amber(FColor(0xF2,0xB3,0x5A));
                        if(Dist<=Range){const FVector2D P=RC+FVector2D(RelX,-RelY)*((RR-6)/Range);Lines(RingPts(P,7,20),FLinearColor(FColor(0x07,0x09,0x0F)),4.f);Lines(RingPts(P,7,20),Amber,2.f);}
                        else if(!Dir.IsNearlyZero()){const FVector2D Tip=RC+Dir*(RR+10),Side(-Dir.Y,Dir.X);Shape({Tip,Tip-Dir*13+Side*8,Tip-Dir*13-Side*8},Amber,2);}
                        const FString Where=(DestName.IsEmpty()?FString(TEXT("Destination")):DestName)+TEXT("  ")+(Dist>=1000?FString::Printf(TEXT("%.1f km"),Dist/1000):FString::Printf(TEXT("%d m"),FMath::RoundToInt(Dist)));
                        PlateText({RC.X-RR-80,RC.Y+RR+16},{RR*2+160,20},Where,12,Amber,true);
                    }
                }
            }
            // You: a small arrow pointing up (the way you face).
            Shape({RC+FVector2D(0,-8),RC+FVector2D(6,7),RC+FVector2D(0,3),RC+FVector2D(-6,7)},FLinearColor(FColor(0x7B,0xE0,0xA0)),2);
        }
        // Header: round icon buttons (Text, Bag, Menu) in the top-right corner.
        for(int32 I=0;I<Header.Num();++I)
        {
            const FVector2D P(HeaderLeft+HeaderPitch*I,HudTop);const FVector2D Size(HeaderSize,HeaderSize);
            // No backing disc: a shadow under the mark keeps it readable.
            if(Header[I]=="Plugins")for(int32 X=0;X<2;++X)for(int32 Y=0;Y<2;++Y)Frame(P+FVector2D(18+9*X,18+9*Y),{7,7},White,1.3f);
            else if(Header[I]=="Map")
            {
                // A compass rose: diamond outline with a violet north needle.
                const FVector2D C=P+FVector2D(HeaderSize*.5f,HeaderSize*.5f);
                Lines({C+FVector2D(0,-14),C+FVector2D(14,0),C+FVector2D(0,14),C+FVector2D(-14,0),C+FVector2D(0,-14)},White,2.2f);
                Lines({C+FVector2D(0,-9),C+FVector2D(0,5)},ACEMobileKit::Color::Accent(),3.f);
                Lines({C+FVector2D(-9,0),C+FVector2D(9,0)},White,1.6f);
            }
            else if(Header[I]=="Menu")for(int32 Y=0;Y<3;++Y){Lines({P+FVector2D(17,20.5f+7*Y),P+FVector2D(37,20.5f+7*Y)},FLinearColor(0,0,0,.8f),3.f);Lines({P+FVector2D(16,19+7*Y),P+FVector2D(36,19+7*Y)},White,2.2f);}
            else Visual(Header[I],P+FVector2D(11,11),{30,30});
            if(Header[I]=="Chat" && UnreadTells>0)
            {Disc(P+FVector2D(35,6),9,Red,1);Text(P+FVector2D(26,-3),{18,18},FString::FromInt(FMath::Min(UnreadTells,9)),11);}
        }
    }
    if(bWheel)
    {
        Round({ViewSize.X/2-340,80},{680,ViewSize.Y-88},FLinearColor(.01f,.02f,.03f,.97f),22);
        for(int32 I=0;I<8;++I)Key({ViewSize.X/2-320+I*80,84},{76,54},FString::FromInt(I+1),Client->GetActiveSpellBar()==I);
        const int32 Count=FMath::Clamp(WheelSpells.Num()-WheelPage*8,0,8);
        const FVector2D Center(ViewSize.X/2,FMath::Max(300.,ViewSize.Y*.5));
        Round(Center-FVector2D(157,157),{314,314},FLinearColor(.025f,.055f,.075f,.7f),157,MobileControlEdge);
        for(int32 I=0;I<Count;++I)
        {
            const float Angle=2*PI*I/FMath::Max(1,Count);const FVector2D P=Center+FVector2D(FMath::Sin(Angle),-FMath::Cos(Angle))*118-FVector2D(32,32);
            const int32 Index=WheelPage*8+I;Round(P,{64,64},MobileControlInk,32,WheelSpells[Index]==SelectedSpell?Accent:MobileControlEdge,2);
            if(WheelIcons.IsValidIndex(Index))Image(P+FVector2D(10,10),44,WheelIcons[Index]);
        }
        Text(Center-FVector2D(80,28),{160,28},Count?TEXT("Select spell"):TEXT("Empty tab"),18);
        Text(Center-FVector2D(80,-2),{160,24},FString::Printf(TEXT("Page %d / %d"),WheelPage+1,FMath::Max(1,FMath::DivideAndRoundUp(WheelSpells.Num(),8))),15,Muted);
        Key({ViewSize.X/2-320,ViewSize.Y-62},{200,54},TEXT("Previous"));Key({ViewSize.X/2-100,ViewSize.Y-62},{200,54},TEXT("Cancel"));Key({ViewSize.X/2+120,ViewSize.Y-62},{200,54},TEXT("Next"));
        return Layer+4;
    }
    auto Circle=[&](FVector2D Center,float Radius,FLinearColor Color,float Width,float Fraction=1.f)
    {
        TArray<FVector2D> Points;const int32 Steps=FMath::Max(2,FMath::CeilToInt(48*Fraction));
        for(int32 K=0;K<=Steps;++K){const float A=2*PI*Fraction*K/Steps;Points.Add(Center+FVector2D(FMath::Sin(A),-FMath::Cos(A))*Radius);}
        Lines(Points,Color,Width);
    };
    for(int32 I=0;I<Layout.Num();++I)
    {
        const auto& C=Layout[I];if(!C.bVisible || (!bEditing && !IsControlShown(C)))continue;
        // Hotkeys slide in from the swipe direction after a page change.
        const bool HotkeySlot=C.Action.ToString().StartsWith(TEXT("Hotkey "));
        const float PageT=HotkeySlot?FMath::Clamp(float(FPlatformTime::Seconds()-HotkeyPagedAt)/.24f,0.f,1.f):1.f;
        const float PageEase=1-FMath::Pow(1-PageT,3);
        const FVector2D Center=C.Position*ViewSize+FVector2D((1-PageEase)*60*HotkeyPageDir,0),P=Center-FVector2D(C.Size/2,C.Size/2);
        const bool Held=Algo::AnyOf(Fingers,[I](const auto& F){return F.Value.Control==I;});
        const FLinearColor Border=bEditing && I==SelectedControl?White:Held?Accent:FLinearColor(FColor(0xED,0xE4,0xCF,0xA0));
        const FLinearColor ControlFill=Held?FLinearColor(FColor(0x6F,0x5B,0xEA,0x60)):Ink.CopyWithNewOpacity(FMath::Min(.9f,Settings->ControlOpacity));
        if(C.Id=="Turn")
        {
            for(int32 Side:{-1,1})
            {
                const bool Active=Held && Turning()*Side>0;
                const auto Rect=ACEMobile::TurnKeyRect(C.Size,Side);const auto Content=ACEMobile::ButtonContent(Rect.GetSize());
                const FVector2D KeyP=Center+FVector2D(Rect.Left,Rect.Top),Aim=KeyP+FVector2D(Content.Icon.GetCenter());
                const float S=Rect.GetSize().Y/64.f;
                Fill(KeyP,Rect.GetSize(),Active?FLinearColor(FColor(0x6F,0x5B,0xEA,0x60)):Ink);Frame(KeyP,Rect.GetSize(),Active?Accent:Border,Active?2.f:1.3f);
                Lines({Aim+FVector2D(-Side*6,-10)*S,Aim+FVector2D(Side*6,0)*S,Aim+FVector2D(-Side*6,10)*S},White,2.5f*S);
                Styled(KeyP+FVector2D(Content.Label.Left,Content.Label.Top),Content.Label.GetSize(),TEXT("Turn"),false,Content.Font*.8f,White,true,false);
            }
            continue;
        }
        if(C.Id=="Move")
        {
            // Fixed joystick: the base stays at its place; the knob follows the thumb.
            const float Radius=C.Size*.5f;
            const FFinger* Stick=nullptr;
            for(const auto& Pair:Fingers)if(Pair.Value.Action=="Move"){Stick=&Pair.Value;break;}
            if(Stick && !bEditing)
            {
                const FVector2D Delta=(Stick->Point-Stick->Start).GetClampedToMaxSize(Radius);
                float F=0,T=0;bool Run=true;const bool Moving=ACEMobile::JoystickMovement(Stick->Point-Stick->Start,Radius,F,T,Run);
                Lines(RingPts(Stick->Start,Radius),Moving?Accent:Parch.CopyWithNewOpacity(.7f),1.5f);
                Lines(RingPts(Stick->Start,Radius*.6f),Parch.CopyWithNewOpacity(.3f),1);
                Disc(Stick->Start+Delta,24,FLinearColor(FColor(0x6F,0x5B,0xEA,0x80)),1);
                Lines(RingPts(Stick->Start+Delta,24,40),Accent,2.f);
                Text(Stick->Start+Delta-FVector2D(28,28),{56,56},!Moving?FString():Run?TEXT("Run"):TEXT("Walk"),12,FLinearColor(.08f,.08f,.1f));
                if(AutoRunHoldStart>0)
                    Circle(Stick->Start,Radius+6,Accent,3,FMath::Clamp(float(FPlatformTime::Seconds()-AutoRunHoldStart),0.f,1.f));
            }
            else
            {
                const float Alpha=bEditing?1.f:.7f;
                // A dark disc so the ring reads on bright floors; a light knob at rest.
                // Hairline rings and a parchment knob at rest.
                Lines(RingPts(Center,Radius),bEditing && I==SelectedControl?White:Parch.CopyWithNewOpacity(.7f*Alpha),1.5f);
                Lines(RingPts(Center,Radius*.62f),Parch.CopyWithNewOpacity(.3f*Alpha),1);
                Lines(RingPts(Center,22,40),Accent.CopyWithNewOpacity(Alpha),2.f);
                if(bAutoRunLocked)
                {
                    Circle(Center,Radius+6,Accent,3);
                    PlateText(Center-FVector2D(Radius+40,Radius+30),{C.Size+80,24},TEXT("Auto-run — touch to stop"),13,Accent,true);
                }
            }
            continue;
        }
        // Round frosted buttons (hotkeys: rounded squares); icon above a small label.
        const bool Square=C.Action.ToString().StartsWith(TEXT("Hotkey "));
        const float S=C.Size/64.f;
        const auto* V=ActionVisuals.Find(C.Action);
        if(Square){Fill(P,{C.Size,C.Size},ControlFill);Frame(P,{C.Size,C.Size},Held?Accent:bEditing && I==SelectedControl?White:GoldLine,Held?2.f:1.3f);}
        else
        {
            // Actions are diamonds: Use violet, Attack red, War / Peace gold (red at war).
            const bool Combat=C.Action=="Combat",Attack=C.Action=="Attack",Use=C.Action=="Use";
            const auto* Bd=PC?PC->GetActionDeckBinder():nullptr;const bool War=Bd && Bd->CombatMode!=1;
            const FLinearColor Edge=Held || (bEditing && I==SelectedControl)?White:Accent;
            const FLinearColor DiaFill=Held?FLinearColor(FColor(0x6F,0x5B,0xEA,0x80)):Attack || Use?FLinearColor(FColor(0x6F,0x5B,0xEA,0x55)):ControlFill;
            Shape(Dia(Center,C.Size*.5f),DiaFill);
            if(Combat && War)Shape(Dia(Center+FVector2D(0,C.Size*.3f),5),Red,1);
            DiaEdge(Center,C.Size*.5f,Edge,Held?2.f:1.5f);
        }
        // Big buttons (Use / Attack) and hotkeys keep a label; the ring buttons are icon-only.
        const bool Labelled=Square || C.Size>=90;
        const FVector2D IconSize=Labelled?FVector2D(C.Size*.46f,C.Size*.46f):FVector2D(C.Size*.58f,C.Size*.58f);
        const FVector2D IconP=P+(Labelled?FVector2D((C.Size-IconSize.X)*.5f,C.Size*.13f):(FVector2D(C.Size,C.Size)-IconSize)*.5f),Aim=IconP+IconSize*.5f;
        if(!Visual(C.Action,IconP,IconSize))
        {
            if(C.Action=="Next target" || C.Action=="Previous target")
            {
                Lines(RingPts(Aim,8*S,24),White,1.5f*S);
                for(FVector2D D:{FVector2D(1,0),FVector2D(0,1)})Lines({Aim-D*14*S,Aim-D*6*S},White,1.5f*S),Lines({Aim+D*6*S,Aim+D*14*S},White,1.5f*S);
            }
            else if(C.Action=="Cancel")
            {Lines({Aim-FVector2D(9,9)*S,Aim+FVector2D(9,9)*S},Muted,2*S);Lines({Aim+FVector2D(9,-9)*S,Aim+FVector2D(-9,9)*S},Muted,2*S);}
            else if(C.Action=="Height")
            {for(int32 K=0;K<3;++K)Lines({Aim+FVector2D(-10,-8+K*8)*S,Aim+FVector2D(10,-8+K*8)*S},Muted,1.5f*S);}
            else Text(IconP,IconSize,TEXT("+"),FMath::RoundToInt(22*S),Muted);
        }
        // Hotkey labels: one size across the bar; long names get their short form.
        FString Label=V?V->Label:C.Action.ToString();
        if(Square){if(Label.StartsWith(TEXT("Previous")))Label=TEXT("Prev");else if(Label.Len()>6)Label=Label.Left(5);}
        if(Labelled)Styled(P+FVector2D(C.Size*.06f,C.Size*.6f),FVector2D(C.Size*.88f,C.Size*.24f),Label,false,Square?9.f:FMath::Max(11.f,11.f*S*.75f),White,true,false);
        if(V && !V->Badge.IsEmpty())Text(IconP,{IconSize.X,12*S},V->Badge,FMath::RoundToInt(10*S),White,false);
        // Attack power fills a ring inside the Attack button while it is held.
        if(C.Action=="Attack" && Held)if(const auto* B=PC?PC->GetActionDeckBinder():nullptr)if(B->bCombatPowerCharging)
            Circle(Center,C.Size*.5f-8,FLinearColor(1,.75f,.2f),5,FMath::Clamp(B->CombatPowerOrAccuracy,.02f,1.f));
        // Height: three marks show the chosen attack height.
        if(C.Action=="Height")if(const auto* B=PC?PC->GetActionDeckBinder():nullptr)
            for(int32 K=0;K<3;++K)Shape(Dia(Center+FVector2D(C.Size*.3f,-10+K*10),3.5f),uint32(K+1)==B->CombatAttackHeight?Accent:Parch.CopyWithNewOpacity(.4f),2);
        // Jump charge fills a ring around the Jump button.
        if(C.Action=="Jump" && PC && PC->IsChargingJump() && !IsBlockingMovement())
            Circle(Center,C.Size*.5f+5,Accent,4,FMath::Max(.02f,PC->GetJumpChargeFraction()));
    }
    if(!bEditing)
    {
        // Magic mode: five spells from the active bar along the bottom centre.
        if(const auto* B=PC?PC->GetActionDeckBinder():nullptr)if(B->CombatMode==8)
        {
            const auto Row=SpellRow();
            for(int32 K=0;K<Row.Num();++K)
            {
                const FSlateRect R=SpellRowRect(K);
                const bool Chosen=Row[K]==SelectedSpell;
                Fill({R.Left,R.Top},R.GetSize(),Ink);Frame({R.Left,R.Top},R.GetSize(),Chosen?Accent:GoldLine,Chosen?2.f:1.3f);
                if(const auto* Icon=SpellIcons.FindRef(Row[K]).Get())ImageInBox({R.Left+5,R.Top+5},R.GetSize()-FVector2D(10,10),const_cast<UTexture2D*>(Icon));
            }
            if(Row.IsEmpty())PlateText({SpellRowRect(0).Left,SpellRowRect(0).Top},{300,52},TEXT("Spell tab is empty"),14,White);
            else PlateText({SpellRowRect(0).Left,SpellRowRect(0).Top-22},{300,18},FString::Printf(TEXT("Tab %d — swipe for more"),Client->GetActiveSpellBar()+1),12,White);
        }
        // After a page change the page name shows above the row for a moment.
        if(Settings && FPlatformTime::Seconds()-HotkeyPagedAt<1.4)
            if(const auto* First=Layout.FindByPredicate([](const auto& C){return C.Id=="Hotkey1" && C.bVisible;}))
                if(const auto* Last=Layout.FindByPredicate([](const auto& C){return C.Id=="Hotkey5" && C.bVisible;}))
                {
                    const float Age=float(FPlatformTime::Seconds()-HotkeyPagedAt),A=Age<1.1f?1.f:1-(Age-1.1f)/.3f;
                    const float Mid=float((First->Position.X+Last->Position.X)*.5*ViewSize.X),Y=float(First->Position.Y*ViewSize.Y)-First->Size*.5f-36;
                    Styled({Mid-90,Y},{180,28},Settings->ActiveHotkeys().Name,false,11,White.CopyWithNewOpacity(A),true);
                }
        // Hotkey pages: dots under the row (swipe the row to change page).
        if(Settings && Settings->HotkeySets.Num()>1)
        {
            const auto* First=Layout.FindByPredicate([](const auto& C){return C.Id=="Hotkey1" && C.bVisible;});
            const auto* Last=Layout.FindByPredicate([](const auto& C){return C.Id=="Hotkey5" && C.bVisible;});
            if(First && Last && !(PC && PC->GetActionDeckBinder() && PC->GetActionDeckBinder()->CombatMode==8))
            {
                const float Mid=float((First->Position.X+Last->Position.X)*.5*ViewSize.X),Y=float(First->Position.Y*ViewSize.Y)+First->Size*.5f+8;
                const int32 N=Settings->HotkeySets.Num();
                for(int32 K=0;K<N;++K)
                {
                    const bool On=K==Settings->ActiveHotkeySet;
                    Shape(Dia({Mid+(K-(N-1)*.5f)*14,Y},3.5f),On?Accent:Parch.CopyWithNewOpacity(.55f),2);
                }
            }
        }
        // Low health: pulsing red screen edge and a Heal button next to the vitals.
        if(IsLowHealth())
        {
            const float Pulse=.35f+.2f*FMath::Sin(float(FPlatformTime::Seconds())*6.f);
            const FLinearColor Edge(.88f,.25f,.22f,Pulse);const float E=10;
            Fill({0,0},{float(ViewSize.X),E},Edge);Fill({0,float(ViewSize.Y)-E},{float(ViewSize.X),E},Edge);
            Fill({0,0},{E,float(ViewSize.Y)},Edge);Fill({float(ViewSize.X)-E,0},{E,float(ViewSize.Y)},Edge);
            const FSlateRect H=HealChipRect();
            Fill({H.Left,H.Top},H.GetSize(),FLinearColor(FColor(0x5A,0x12,0x10,0xF0)));Frame({H.Left,H.Top},H.GetSize(),FLinearColor(FColor(0xE0,0x60,0x5A)),1.5f);
            Styled({H.Left,H.Top},H.GetSize(),TEXT("Heal"),false,12,White,true,false);
        }
        // Buff strip under the vitals: the six buffs that run out soonest. Under a
        // minute they pulse. Tap it for the Buffs sheet.
        {
            const FSlateRect R=BuffChipRect();
            const auto Strip=BuffStrip();
            const double Now=FPlatformTime::Seconds();
            for(int32 K=0;K<Strip.Num();++K)
            {
                const FVector2D BP(R.Left+K*30,R.Top);
                const float Left=float(Strip[K].Value);
                const float Pulse=Left<60?.55f+.45f*FMath::Abs(FMath::Sin(float(Now)*4.f)):1.f;
                Fill(BP,{26,26},Ink);Frame(BP,{26,26},Left<60?ACEMobileKit::Color::Warning():GoldLine,Left<60?1.5f:1.f);
                if(const auto* Icon=SpellIcons.FindRef(Strip[K].Key).Get())ImageInBox(BP+FVector2D(1,1),{24,24},const_cast<UTexture2D*>(Icon),Pulse);
            }
        }
        if(!BuffQueue.IsEmpty() || (BuffTotal>0 && FPlatformTime::Seconds()<NextBuffAt))
        {
            const float W=360;const FVector2D P0((ViewSize.X-W)/2,ViewSize.Y-38);
            Styled(P0,{W,30},FString::Printf(TEXT("Buffing %d of %d · move to stop"),BuffTotal-BuffQueue.Num(),BuffTotal),false,11,Gold,true);
        }
    }
    // Tap feedback: a short expanding ring where the finger touched the world.
    const double TapAge=FPlatformTime::Seconds()-TapRingTime;
    if(!bEditing && TapAge>=0 && TapAge<.35)
    {const float T=float(TapAge/.35);Circle(TapRingPoint,12+34*T,Accent.CopyWithNewOpacity(1-T),3);}
    if(bEditing)PlateText({12,ViewSize.Y-40},{ViewSize.X-24,32},TEXT("Drag to move. Tap a control to rebind or resize. Controls cannot overlap."),16,White,true);
    return Layer+4;
}
