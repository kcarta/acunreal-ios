// Mac interface: the iPhone kit's pages with a keyboard, a mouse and windows.
// Design: Docs/macOS/DESIGN.md. The touch HUD (ACEMobilePresentation.cpp) stays for iPhone;
// everything here runs only when ACEMobile::IsDesktopUI() is true.
//
// Layout is in kit units (1.6 per point at the Medium interface size; see
// ACEMobile::DesktopLogicalSize). HUD groups are anchored to the screen edges at a
// constant size and the centre stays clear, as Apple's game guidelines ask.
#include "Mobile/ACEMobileWidget.h"
#include "RHI.h"
#include "RenderCore.h"
#include "Mobile/ACEMobileKit.h"
#include "Mobile/ACEMobileSafeArea.h"
#include "ACEPlayerController.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACESession.h"
#include "ACEInputBindings.h"
#include "ACERetailChat.h"
#include "ACERetailCommandSyntax.h"
#include "Mods/ACEPluginSubsystem.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UI/ACEUIResourceResolver.h"
#include "UI/ACERadarVisuals.h"
#include "Engine/Texture2D.h"
#include "Engine/GameInstance.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Rendering/DrawElements.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SBackgroundBlur.h"
#include "Widgets/Text/STextBlock.h"
#include "HAL/PlatformMisc.h"
#include "ACERuntimeOptions.h"

namespace K=ACEMobileKit;

namespace
{
// Layout in points (x1.6 kit units each), after the interface concept: the HUD floats over
// the world with text shadows, no panels; gold only for ornament, violet for what you press.
constexpr float Pt=1.6f;
constexpr float DkMargin=40*Pt;          // HUD inset from the screen edges
constexpr float DkSlot=50*Pt,DkGap=6*Pt; // square action bar slots
constexpr float DkRadar=80*Pt;           // radar radius
constexpr float DkHint=22*Pt;            // key hint rows (bottom right)
const FLinearColor DkWhite(FColor(0xF6,0xEF,0xDE)),DkMuted(FColor(0xEA,0xE1,0xCB)),DkFaint(FColor(0xDC,0xD1,0xB8)); // opaque: no dim text over the world
const FLinearColor DkGold(FColor(0xC9,0xA2,0x4A)),DkGoldLine(FColor(0xC9,0xA2,0x4A,0x61)),DkInk(FColor(0x07,0x09,0x0F,0x8C)),DkViolet(FColor(0xB4,0xA8,0xFF));
const FLinearColor DkRed(FColor(0xE0,0x60,0x5A)),DkAmber(FColor(0xF2,0xB3,0x5A)),DkTrack(FColor(0xED,0xE4,0xCF,0x24));
/** Retail key label for a chord, short ("1", "⌥1", "F12"). */
FString ChordLabel(const FInputChord& C)
{
    if(!C.Key.IsValid())return FString();
    FString Out;
    if(C.bCtrl)Out+=TEXT("⌃");
    if(C.bAlt)Out+=TEXT("⌥");
    if(C.bShift)Out+=TEXT("⇧");
    if(C.bCmd)Out+=TEXT("⌘");
    FString Key=C.Key.GetDisplayName(false).ToString();
    if(Key.Len()>4)Key=C.Key.GetDisplayName(true).ToString();
    return Out+Key;
}
FString BindingLabel(FKey Action)
{
    const FInputChord C=ACEInputBindings::Get(Action,0);
    return ChordLabel(C);
}
/** ActionVisuals key of action bar slot Index: "Spell N" in magic mode, else "Shortcut N". */
FName SlotAction(bool bMagic,int32 Index)
{return bMagic?FName(*FString::Printf(TEXT("Spell %d"),Index+1)):FName(*FString::Printf(TEXT("Shortcut %d"),Index+1));}
FString TimeLeft(double Seconds)
{
    if(Seconds>=1e8)return TEXT("∞");
    if(Seconds>=3600)return FString::Printf(TEXT("%dh"),int32(Seconds/3600));
    if(Seconds>=60)return FString::Printf(TEXT("%dm"),int32(Seconds/60));
    return FString::Printf(TEXT("%ds"),FMath::Max(0,int32(Seconds)));
}
/** Compact macOS menu row (25 pt): label, hover highlight in the accent colour. */
TSharedRef<SWidget> MenuRow(const K::FMenuAction& A,TFunction<void()> Run)
{
    return K::Pressable(SNew(SBox).HeightOverride(40).VAlign(VAlign_Center).Padding(FMargin(14,0))
        [K::Text(A.Label,K::Font::Body(),A.bDestructive?K::Color::Danger():K::Color::Label())],MoveTemp(Run),nullptr,8,false);
}
}

namespace
{
/** The macOS sidebar symbol (a rounded rectangle with a left pane) as a borderless toolbar button. */
TSharedRef<SWidget> SidebarToggle(TFunction<void()> OnClick,bool bOn)
{
    static const FSlateRoundedBoxBrush Frame(FLinearColor::Transparent,4.f,FLinearColor::White,1.6f);
    static const FSlateRoundedBoxBrush Pane(FLinearColor::White,FVector4(3,0,0,3));
    const FLinearColor C=bOn?K::Color::Accent():K::Color::Label();
    auto Glyph=SNew(SBox).WidthOverride(26).HeightOverride(20)[SNew(SBorder).BorderImage(&Frame).BorderBackgroundColor(C).Padding(FMargin(2.5f))
        [SNew(SHorizontalBox)+SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(7)[SNew(SBorder).BorderImage(&Pane).BorderBackgroundColor(C.CopyWithNewOpacity(.7f))]]]];
    auto P=K::Pressable(SNew(SBox).WidthOverride(44).HeightOverride(40).HAlign(HAlign_Center).VAlign(VAlign_Center)[Glyph],MoveTemp(OnClick),nullptr,10,false);
    P->SetToolTipText(FText::FromString(K::KeyGlyphs(bOn?TEXT("Hide the sidebar  ⌃⌘S"):TEXT("Show the sidebar  ⌃⌘S"))));
    return P;
}
}

// ---------------------------------------------------------------- geometry

TArray<FName> UACEMobileWidget::DesktopToolbar()const
{
    TArray<FName> Out={"Inventory","Character","Spellbook","Map","Buffs","Fellowship"};
    if(auto* Host=GetGameInstance()?GetGameInstance()->GetSubsystem<UACEPluginSubsystem>():nullptr)if(!Host->Plugins.IsEmpty())Out.Add("Plugins");
    Out.Add("Options");
    return Out;
}
FVector2D UACEMobileWidget::DesktopRadarCenter()const{return FVector2D(ViewSize.X-DkMargin-DkRadar,DkMargin+DkRadar);}
float UACEMobileWidget::DesktopRadarRadius()const{return DkRadar;}
FSlateRect UACEMobileWidget::DesktopToolRect(int32 Index)const
{
    // Key hints, bottom right: "Inventory  F12" — each row opens its window.
    const int32 N=DesktopToolbar().Num();
    const float Right=float(ViewSize.X)-DkMargin,Bottom=float(ViewSize.Y)-DkMargin-6*Pt;
    const float Top=Bottom-(N-Index)*DkHint;
    return FSlateRect(Right-200*Pt,Top,Right,Top+DkHint);
}
FSlateRect UACEMobileWidget::DesktopVitalsRect()const{return FSlateRect(DkMargin,DkMargin,DkMargin+300*Pt,DkMargin+124*Pt);}
FSlateRect UACEMobileWidget::DesktopTargetRect()const
{
    // Centred over the world you can see: never under the vitals, the radar or an open game
    // window (it moves left of the window, so you can see what you're giving things to).
    const float W=560*Pt;
    float Limit=DesktopRadarCenter().X-DesktopRadarRadius()-16*Pt;
    if(!Panel.IsNone() && DesktopWindowLeft>0)Limit=FMath::Min(Limit,DesktopWindowLeft-16*Pt);
    const float Floor=DesktopVitalsRect().Right+16*Pt;
    const float Centre=DesktopWindowLeft>0 && !Panel.IsNone()?(Floor+Limit)*.5f:float(ViewSize.X)*.5f;
    const float Left=FMath::Max(Centre-W*.5f,Floor);
    const float Right=FMath::Min(Left+W,Limit);
    return FSlateRect(Left,DkMargin-6*Pt,FMath::Max(Left+160*Pt,Right),DkMargin+74*Pt);
}
int32 UACEMobileWidget::DesktopSlotCount()const
{
    const auto* B=PC?PC->GetActionDeckBinder():nullptr;
    return B && B->CombatMode==8?12:9; // magic: spell tab slots 1-0,-,=; otherwise the retail shortcut bar 1-9
}
FSlateRect UACEMobileWidget::DesktopSlotRect(int32 Index)const
{
    const int32 N=DesktopSlotCount();
    const float W=N*(DkSlot+DkGap)-DkGap,X=(float(ViewSize.X)-W)*.5f+Index*(DkSlot+DkGap),Y=float(ViewSize.Y)-DkMargin-DkSlot;
    return FSlateRect(X,Y,X+DkSlot,Y+DkSlot);
}
FSlateRect UACEMobileWidget::DesktopStanceRect()const
{
    // A diamond with its word under it, left of the bar.
    const FSlateRect First=DesktopSlotRect(0);
    return FSlateRect(First.Left-22*Pt-DkSlot*1.2f,First.Top-6*Pt,First.Left-22*Pt,First.Bottom+2*Pt);
}
FSlateRect UACEMobileWidget::DesktopAttackRect()const
{
    const FSlateRect Last=DesktopSlotRect(DesktopSlotCount()-1);
    return FSlateRect(Last.Right+22*Pt,Last.Top-6*Pt,Last.Right+22*Pt+DkSlot*1.2f,Last.Bottom+2*Pt);
}
FSlateRect UACEMobileWidget::DesktopHeightRect(int32 Index)const
{
    // High · Mid · Low as words above the bar, over the power line.
    const FSlateRect First=DesktopSlotRect(0),Last=DesktopSlotRect(DesktopSlotCount()-1);
    const float W=64*Pt,CX=(First.Left+Last.Right)*.5f,Y=First.Top-22*Pt-26*Pt;
    const float X=CX-W*1.5f+Index*W;
    return FSlateRect(X,Y,X+W,Y+26*Pt);
}
FSlateRect UACEMobileWidget::DesktopBuffRect(int32 Index)const
{
    const FSlateRect V=DesktopVitalsRect();
    const float X=V.Left+Index*38*Pt;
    return FSlateRect(X,V.Bottom+8*Pt,X+30*Pt,V.Bottom+38*Pt);
}
FSlateRect UACEMobileWidget::DesktopChatRect()const
{
    // Docked bottom left, clear of the widest action bar (magic: 12 slots + stance).
    const float BarW=12*(DkSlot+DkGap)-DkGap,StanceLeft=(float(ViewSize.X)-BarW)*.5f-22*Pt-DkSlot*1.2f;
    const float Room=StanceLeft-DkMargin-24*Pt;
    const float W=FMath::Clamp(Room,400*Pt,520*Pt);
    const float Bottom=Room>=400*Pt?float(ViewSize.Y)-DkMargin+8*Pt:float(ViewSize.Y)-DkMargin-DkSlot-20*Pt;
    // Below the vitals and the buff row (with their time labels).
    const float H=FMath::Min(300*Pt,Bottom-(DesktopVitalsRect().Bottom+60*Pt)-16*Pt);
    return FSlateRect(DkMargin,Bottom-H,DkMargin+W,Bottom);
}
FSlateRect UACEMobileWidget::DesktopPromptRect()const
{
    // "R  Talk to Society Greeter", centred above the bar, or over the world left of an
    // open game window.
    const FSlateRect First=DesktopSlotRect(0);
    float W=420*Pt,CX=float(ViewSize.X)*.5f;
    if(!Panel.IsNone() && DesktopWindowLeft>0 && CX+W*.5f>DesktopWindowLeft-16*Pt)
    {
        // Between the chat and the window (the text shortens if the gap is narrow).
        const float L=DesktopChatRect().Right+16*Pt,R=DesktopWindowLeft-16*Pt;
        W=FMath::Clamp(R-L,120*Pt,W);CX=(L+R)*.5f;
    }
    return FSlateRect(CX-W*.5f,First.Top-18*Pt-34*Pt,CX+W*.5f,First.Top-18*Pt);
}
FString UACEMobileWidget::DesktopSlotKey(int32 Index)const
{
    const auto* B=PC?PC->GetActionDeckBinder():nullptr;
    if(B && B->CombatMode==8)return BindingLabel(ACEInputBindings::SpellSlot(Index));
    return BindingLabel(ACEInputBindings::Shortcut(Index));
}

FName UACEMobileWidget::DesktopHitAt(FVector2D P,int32& Slot)const
{
    Slot=INDEX_NONE;
    if(!Client || Client->GetSessionState()!=EACESessionState::InWorld)return NAME_None;
    const auto Tools=DesktopToolbar();
    if(Panel.IsNone())for(int32 I=0;I<Tools.Num();++I)if(DesktopToolRect(I).ContainsPoint(P)){Slot=I;return "Tool";}
    if(Client->GetSelectedObject().Guid)
    {
        const FSlateRect T=DesktopTargetRect();
        if(DesktopTargetPrevRect.ContainsPoint(P))return "TargetPrev";
        if(DesktopTargetNextRect.ContainsPoint(P))return "TargetNext";
        if(T.ContainsPoint(P))return "Target";
    }
    if(FVector2D::Distance(P,DesktopRadarCenter())<=DesktopRadarRadius())return "Radar";
    for(int32 I=0;I<DesktopSlotCount();++I)if(DesktopSlotRect(I).ContainsPoint(P)){Slot=I;return "Slot";}
    if(DesktopStanceRect().ContainsPoint(P))return "Stance";
    if(!DesktopPromptText.IsEmpty() && DesktopPromptHit.ContainsPoint(P))return "Prompt";
    if(const auto* B=PC?PC->GetActionDeckBinder():nullptr;B && (B->CombatMode==2 || B->CombatMode==4))
    {
        if(DesktopAttackRect().ContainsPoint(P))return "Attack";
        for(int32 I=0;I<3;++I)if(DesktopHeightRect(I).ContainsPoint(P)){Slot=I;return "Height";}
    }
    const auto Strip=BuffStrip();
    for(int32 I=0;I<Strip.Num();++I)if(DesktopBuffRect(I).ContainsPoint(P)){Slot=I;return "Buff";}
    if(IsLowHealth())
    {
        const FSlateRect V=DesktopVitalsRect();
        if(FSlateRect(V.Right+12*Pt,V.Top,V.Right+92*Pt,V.Top+30*Pt).ContainsPoint(P))return "Heal";
    }
    if(DesktopVitalsRect().ContainsPoint(P))return "Vitals";
    return NAME_None;
}
bool UACEMobileWidget::IsPointerOverHUD()const{return !DesktopHoverName.IsNone();}

FString UACEMobileWidget::DesktopHelp(FName Name,int32 Slot)const
{
    // Help tags (Apple: start with a verb, under 75 characters, name the shortcut).
    if(Name=="Tool")
    {
        const auto Tools=DesktopToolbar();
        if(!Tools.IsValidIndex(Slot))return FString();
        const FName T=Tools[Slot];
        if(T=="Inventory")return TEXT("Shows your pack and equipment   ")+BindingLabel(EKeys::I)+TEXT("  ⌘1");
        if(T=="Character")return TEXT("Shows attributes, vitals and skills   ")+BindingLabel(EKeys::P)+TEXT("  ⌘2");
        if(T=="Spellbook")return TEXT("Shows your spells and spell tabs   ")+BindingLabel(EKeys::M)+TEXT("  ⌘3");
        if(T=="Buffs")return TEXT("Shows active buffs; casts a whole tab   ⌘4");
        if(T=="Map")return TEXT("Shows Dereth, or the explored rooms of this place   ")+BindingLabel(ACEInputBindings::Action(TEXT("World")))+TEXT("  ⌘6");
        if(T=="Fellowship")return TEXT("Shows your fellowship and allegiance   ")+BindingLabel(ACEInputBindings::Action(TEXT("Fellowship")))+TEXT("  ⌘5");
        if(T=="Plugins")return TEXT("Shows installed plugins");
        if(T=="Options")return TEXT("Changes game, interface and video settings   ⌘,");
        return T.ToString();
    }
    if(Name=="Slot")
    {
        const auto* B=PC?PC->GetActionDeckBinder():nullptr;
        const bool Magic=B && B->CombatMode==8;
        const auto* V=ActionVisuals.Find(SlotAction(Magic,Slot));
        const FString What=V && V->Available?V->Detail:(Magic?TEXT("Empty spell slot"):TEXT("Empty shortcut — select an item and press 0"));
        return What+TEXT("   ")+DesktopSlotKey(Slot);
    }
    if(Name=="Stance"){const auto* B=PC?PC->GetActionDeckBinder():nullptr;return (B && B->CombatMode!=1?TEXT("Returns to peace   "):TEXT("Readies your weapon or wand   "))+BindingLabel(EKeys::Tilde);}
    if(Name=="Attack")return TEXT("Attacks your target; hold to build power");
    if(Name=="Height")return Slot==0?TEXT("Attacks high"):Slot==1?TEXT("Attacks to the body"):TEXT("Attacks low");
    if(Name=="Target")return TEXT("Inspects your target; right-click for actions");
    if(Name=="TargetPrev" || Name=="TargetNext")return Name=="TargetNext"?TEXT("Selects the next nearby object"):TEXT("Selects the previous nearby object");
    if(Name=="Radar")return TEXT("Selects what you click; right-click for actions");
    if(Name=="Heal")return TEXT("Uses a healing kit on yourself");
    if(Name=="Prompt")return DesktopPromptText+TEXT("   ")+BindingLabel(EKeys::F);
    if(Name=="Buff")
    {
        const auto Strip=BuffStrip();
        if(!Strip.IsValidIndex(Slot))return FString();
        FString SpellName;uint32 Did=0;
        if(auto* Dat=GetGameInstance()->GetSubsystem<UACEDatSubsystem>())Dat->TryGetSpellInfo(Strip[Slot].Key,SpellName,Did);
        return SpellName+TEXT(" — ")+TimeLeft(Strip[Slot].Value)+TEXT(" left");
    }
    if(Name=="Vitals")
    {
        const auto& V=Client->GetPlayerVitalsView();
        return FString::Printf(TEXT("Health %d / %d   Stamina %d / %d   Mana %d / %d"),V.Health,V.MaxHealth,V.Stamina,V.MaxStamina,V.Mana,V.MaxMana);
    }
    return FString();
}

// ---------------------------------------------------------------- pointer

FReply UACEMobileWidget::DesktopPointerDown(FVector2D Point,FKey Button)
{
    if(bMenuOpen)CloseContextMenu();
    int32 Slot=INDEX_NONE;
    const FName Hit=DesktopHitAt(Point,Slot);
    if(Hit.IsNone())return FReply::Unhandled(); // the world: select, double-click use, right-drag look
    // A click on the HUD leaves the chat field, like clicking the world does.
    if(LogEntry && LogEntry->HasKeyboardFocus())FSlateApplication::Get().ClearKeyboardFocus();
    DesktopPressName=Hit;DesktopPressSlot=Slot;DesktopPressButton=Button;
    if(Hit=="Attack" && Button==EKeys::LeftMouseButton)AttackPress();
    if(Hit=="Radar" && Button==EKeys::RightMouseButton)
    {
        // Right-click a blip: select it and show its actions.
        if(const int32 Guid=RadarBlipAt(Point))Client->SelectObject(Guid);
    }
    return FReply::Handled();
}
FReply UACEMobileWidget::DesktopPointerUp(FVector2D Point,FKey Button)
{
    if(DesktopPressName.IsNone())return FReply::Unhandled();
    const FName Pressed=DesktopPressName;const int32 PressedSlot=DesktopPressSlot;
    DesktopPressName=NAME_None;DesktopPressSlot=INDEX_NONE;
    if(Pressed=="Attack" && Button==EKeys::LeftMouseButton){AttackRelease();return FReply::Handled();}
    int32 Slot=INDEX_NONE;
    if(DesktopHitAt(Point,Slot)!=Pressed || Slot!=PressedSlot)return FReply::Handled(); // released elsewhere: no click
    if(Button==EKeys::RightMouseButton)DesktopContext(Pressed,Slot,Point);
    else if(Button==EKeys::LeftMouseButton)
    {
        if(Pressed=="Radar"){if(const int32 Guid=RadarBlipAt(Point))Client->SelectObject(Guid);}
        else DesktopClick(Pressed,Slot);
    }
    NextPresentationRefresh=0;
    return FReply::Handled();
}
void UACEMobileWidget::DesktopPointerMove(FVector2D Point)
{
    int32 Slot=INDEX_NONE;
    const FName Hit=DesktopHitAt(Point,Slot);
    const FName Key=Hit.IsNone()?NAME_None:FName(*FString::Printf(TEXT("%s#%d"),*Hit.ToString(),Slot));
    if(Key!=DesktopHoverName){DesktopHoverName=Key;DesktopHoverSince=FPlatformTime::Seconds();}
    DesktopHover=Point;
}
void UACEMobileWidget::DesktopPointerLeave(){DesktopHoverName=NAME_None;DesktopHover=FVector2D(-1,-1);}

void UACEMobileWidget::DesktopClick(FName Name,int32 Slot)
{
    auto* B=PC?PC->GetActionDeckBinder():nullptr;
    if(Name=="Tool")
    {
        const auto Tools=DesktopToolbar();
        if(!Tools.IsValidIndex(Slot))return;
        const FName Page=Tools[Slot];
        if(Panel==Page || (!PanelStack.IsEmpty() && PanelStack[0]==Page))ClosePanel();else OpenPanel(Page);
        return;
    }
    if(Name=="Slot" && PC)
    {
        if(B && B->CombatMode==8)PC->MobileAction(FName(*FString::Printf(TEXT("Spell %d"),Slot+1)));
        else PC->MobileAction(FName(*FString::Printf(TEXT("Shortcut %d"),Slot+1)));
        return;
    }
    if(Name=="Stance" && PC){PC->MobileAction("Combat");return;}
    if(Name=="Height" && B){B->CombatAttackHeight=uint32(Slot+1);return;}
    if(Name=="Target"){OpenPanel("Inspect");return;}
    if(Name=="TargetPrev" || Name=="TargetNext"){AnimTargetDir=Name=="TargetNext"?1.f:-1.f;if(PC)PC->MobileAction(Name=="TargetNext"?"Next target":"Previous target");return;}
    if(Name=="Heal"){UseHealingKit();return;}
    if(Name=="Prompt" && PC){PC->MobileAction("Use");return;}
    if(Name=="Buff"){OpenPanel("Buffs");return;}
    if(Name=="Vitals"){OpenPanel("Character");return;}
}
void UACEMobileWidget::DesktopContext(FName Name,int32 Slot,FVector2D Point)
{
    TArray<K::FMenuAction> Actions;
    auto Add=[&](const FString& Label,TFunction<void()> Run,bool bDestructive=false){K::FMenuAction A;A.Label=Label;A.bDestructive=bDestructive;A.Run=MoveTemp(Run);Actions.Add(MoveTemp(A));};
    FString Title;
    if(Name=="Target" || Name=="TargetPrev" || Name=="TargetNext" || Name=="Radar")
    {
        FACEWorldObject O;
        if(!Client->GetWorldObject(Client->GetSelectedObject().Guid,O))return;
        Title=O.Name;
        auto* B=PC?PC->GetActionDeckBinder():nullptr;
        Add(UseLabel(),[this](){if(PC)PC->MobileAction("Use");});
        if(O.IsWorldLootable())Add(TEXT("Pick up"),[this](){if(PC)PC->MobileAction("Pick up");});
        Add(TEXT("Appraise"),[this](){OpenPanel("Inspect");});
        if(B && (O.ItemType & ACEItemType::Creature) && O.IsAttackable() && !O.bIsPlayer && B->CombatMode==1)
            Add(TEXT("Ready for combat"),[B](){B->ToggleCombatModeHotkey();});
        if(O.bIsPlayer || ((O.ItemType & ACEItemType::Creature) && !O.IsAttackable()))
            Add(TEXT("Give an item…"),[this](){OpenPanel("Inventory");LocalLine(TEXT("Choose the item, then Give. Your target is listed first."));});
        Add(TEXT("Deselect"),[this](){Client->SelectObject(0);});
    }
    else if(Name=="Slot")
    {
        const auto* B=PC?PC->GetActionDeckBinder():nullptr;
        if(B && B->CombatMode==8)
        {
            const auto Bar=Client->GetSpellBar(Client->GetActiveSpellBar());
            if(!Bar.IsValidIndex(Slot) || !Bar[Slot])return;
            const auto* V=ActionVisuals.Find(FName(*FString::Printf(TEXT("Spell %d"),Slot+1)));
            Title=V?V->Detail:TEXT("Spell");
            Add(TEXT("Cast"),[this,Slot](){if(PC)PC->MobileAction(FName(*FString::Printf(TEXT("Spell %d"),Slot+1)));});
            Add(TEXT("Open the spellbook"),[this](){OpenPanel("Spellbook");});
        }
        else
        {
            const int32 Guid=Client->GetShortcutObject(Slot);
            FACEWorldObject O;
            if(!Guid || !Client->GetWorldObject(Guid,O))
            {
                Title=TEXT("Empty shortcut");
                if(const int32 Sel=Client->GetSelectedObject().Guid)if(auto* Bd=PC?PC->GetActionDeckBinder():nullptr)
                    Add(TEXT("Put the selection here"),[Bd,Sel,Slot](){Bd->AssignInventoryShortcut(Sel,Slot);});
                Add(TEXT("Open the inventory"),[this](){OpenPanel("Inventory");});
            }
            else
            {
                Title=O.Name;
                Add(TEXT("Use"),[this,Slot](){if(PC)PC->MobileAction(FName(*FString::Printf(TEXT("Shortcut %d"),Slot+1)));});
                Add(TEXT("Appraise"),[this,Guid](){Client->SelectObject(Guid);OpenPanel("Inspect");});
                Add(TEXT("Remove from the bar"),[this,Slot](){Client->SendRemoveShortcut(Slot);},true);
            }
        }
    }
    else if(Name=="Buff"){Title=TEXT("Buffs");Add(TEXT("Buff all"),[this](){StartBuffs(false);});Add(TEXT("Refresh expiring buffs"),[this](){StartBuffs(true);});Add(TEXT("Show buffs"),[this](){OpenPanel("Buffs");});}
    else {DesktopClick(Name,Slot);return;}
    if(!Actions.IsEmpty())ShowContextMenu(Point,Title,Actions);
}

void UACEMobileWidget::ShowContextMenu(FVector2D Point,const FString& Title,const TArray<K::FMenuAction>& Actions)
{
    if(!MenuHost || !RootFrame)return;
    const FVector2D Screen=RootFrame->GetTickSpaceGeometry().GetLocalSize();
    const float Scale=ViewSize.Y>1 && Screen.Y>1?float(Screen.Y/ViewSize.Y):1.f;
    auto Rows=SNew(SVerticalBox);
    if(!Title.IsEmpty())Rows->AddSlot().AutoHeight().Padding(14,6,14,4)[K::Text(Title,K::Font::Footnote(),K::Color::Secondary())];
    for(const auto& A:Actions)
    {
        if(A.bDestructive)Rows->AddSlot().AutoHeight().Padding(10,4)[SNew(SBox).HeightOverride(1)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(K::Color::Separator())]];
        TFunction<void()> Run=A.Run;
        Rows->AddSlot().AutoHeight()[MenuRow(A,[this,Run](){CloseContextMenu();if(Run)Run();})];
    }
    const float W=380,H=40.f*Actions.Num()+(Title.IsEmpty()?16:44);
    const float X=FMath::Clamp(float(Point.X),8.f,float(ViewSize.X)-W-8),Y=FMath::Clamp(float(Point.Y),8.f,float(ViewSize.Y)-H-8);
    auto Overlay=SNew(SOverlay)
        // Click anywhere else closes the menu (and the click is not passed on, as on macOS).
        +SOverlay::Slot()[K::Pressable(SNullWidget::NullWidget,[this](){CloseContextMenu();},nullptr,0,false)]
        +SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(X,Y,0,0)
            [SNew(SBox).WidthOverride(W)[K::Material(Rows,16,FMargin(6),true,K::Color::MaterialThick())]];
    MenuHost->SetContent(SNew(SDPIScaler).DPIScale(Scale)[Overlay]);
    MenuHost->SetVisibility(EVisibility::Visible);
    bMenuOpen=true;
}
void UACEMobileWidget::CloseContextMenu()
{
    bMenuOpen=false;
    if(MenuHost){MenuHost->SetContent(SNullWidget::NullWidget);MenuHost->SetVisibility(EVisibility::Collapsed);}
}

// ---------------------------------------------------------------- keyboard

void UACEMobileWidget::FocusChat(const FString& Prefix)
{
    if(!bLogOpen)SetLogOpen(true);
    if(!LogEntry)RebuildLog();
    if(!LogEntry)return;
    if(!Prefix.IsEmpty()){LogDraft=Prefix;LogEntry->SetText(FText::FromString(LogDraft));}
    FSlateApplication::Get().SetKeyboardFocus(LogEntry,EFocusCause::SetDirectly);
}
bool UACEMobileWidget::DesktopKey(const FInputChord& Chord)
{
    if(!Client || !PC)return false;
    const FKey Key=Chord.Key;
    const bool Typing=ACEInputBindings::IsTextEntryFocused() || (LogEntry && LogEntry->HasKeyboardFocus());
    if(Key==EKeys::Escape)
    {
        if(bMenuOpen){CloseContextMenu();return true;}
        if(Typing){FSlateApplication::Get().ClearKeyboardFocus(EFocusCause::Cleared);return true;}
        return false; // closes the window or opens the game menu (AACEPlayerController::InputKey)
    }
    if(Typing)return false;
    // Launcher: Return plays (the default button, as in a Mac dialog).
    if((Key==EKeys::Enter || Key==ACEInputBindings::NumpadEnterKey()) && Panel=="Launcher" && !Chord.bCmd && !Chord.bCtrl){LauncherPlay();return true;}
    const bool InWorld=Client->GetSessionState()==EACESessionState::InWorld;
    static const TSet<FName> Modal={"Characters","Confirmation","Create character","Confirm logout"};
    if(Chord.bCmd && !Chord.bCtrl && !Chord.bAlt)
    {
        if(Key==EKeys::W){if(!Panel.IsNone() && !Modal.Contains(Panel)){ClosePanel();return true;}return false;}
        if(Key==EKeys::LeftBracket){if(PanelStack.Num()>1){Back();return true;}return false;}
        if(!InWorld)return false;
        if(Key==EKeys::Comma){OpenPanel("Options");return true;}
        if(Key==EKeys::F){OpenPanel("Search");return true;}
        static const FName Numbered[]={"Inventory","Character","Spellbook","Buffs","Fellowship","Map"};
        const FKey Digits[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six};
        for(int32 I=0;I<6;++I)if(Key==Digits[I]){if(Panel==Numbered[I])ClosePanel();else OpenPanel(Numbered[I]);return true;}
        return false;
    }
    if(Chord.bCmd && Chord.bCtrl && Key==EKeys::S)
    {
        if(Settings){Settings->bSidebar=!Settings->bSidebar;Settings->SaveConfig();}
        if(!Panel.IsNone())BuildPanel();
        return true;
    }
    if(!InWorld)return false;
    // Retail window keys (remappable in Options → Keyboard) open the kit windows.
    struct FPage {FKey Action;FName Page;int32 Tab;};
    const FPage Pages[]={{EKeys::I,"Inventory",-1},{EKeys::P,"Character",0},{ACEInputBindings::Action(TEXT("Skills")),"Character",2},
        {EKeys::M,"Spellbook",-1},{EKeys::O,"Options",-1},{ACEInputBindings::Action(TEXT("Fellowship")),"Fellowship",-1},
        {ACEInputBindings::Action(TEXT("Allegiance")),"Allegiance",-1},{ACEInputBindings::Action(TEXT("World")),"Map",-1}};
    for(const auto& P:Pages)if(ACEInputBindings::Matches(P.Action,Chord,PC))
    {
        if(P.Tab>=0)CharacterTab=P.Tab;
        if(Panel==P.Page && P.Tab<0)ClosePanel();else OpenPanel(P.Page);
        return true;
    }
    if(ACEInputBindings::Matches(ACEInputBindings::Action(TEXT("Chat")),Chord,PC)
        || ACEInputBindings::Matches(ACEInputBindings::Action(TEXT("ToggleChat")),Chord,PC)){FocusChat(FString());return true;}
    return false;
}

// ---------------------------------------------------------------- windows

TSharedRef<SWidget> UACEMobileWidget::DesktopSidebar()
{
    // Two levels at most (Apple): sections of pages. The selected page is the root of the stack.
    const FName Root=PanelStack.IsEmpty()?Panel:PanelStack[0];
    struct FItem {FName Page;const TCHAR* Label;uint32 Icon;FLinearColor Tint;};
    namespace C=K::Color;
    TArray<TPair<FString,TArray<FItem>>> Groups;
    auto AddGroup=[&Groups](const TCHAR* Header,std::initializer_list<FItem> Items){Groups.Emplace(FString(Header),TArray<FItem>(Items));};
    AddGroup(TEXT("You"),{{"Inventory",TEXT("Inventory"),0x06004CF7,C::Brown()},{"Character",TEXT("Character"),0x060002C8,C::Danger()},
        {"Spellbook",TEXT("Spellbook"),0x06001119,C::Indigo()},{"Buffs",TEXT("Buffs"),0x06001119,C::Success()},{"Hotbars",TEXT("Hotbars"),0x0600109E,C::Gray()}});
    AddGroup(TEXT("World"),{{"Map",TEXT("Map"),0x06001127,C::Teal()},{"Loot",TEXT("Loot"),0x06004CF7,C::Brown()},{"Vendor",TEXT("Vendor"),0x0600111F,C::Warning()},
        {"Trade",TEXT("Trade"),0x0600111F,C::Success()},{"Salvage",TEXT("Salvage"),0x06001122,C::Gray()}});
    AddGroup(TEXT("People"),{{"Fellowship",TEXT("Fellowship"),0x06004C3B,C::Pink()},{"Allegiance",TEXT("Allegiance"),0x060002C7,C::Purple()}});
    TArray<FItem> Tools={{"Quick",TEXT("Travel and emotes"),0x060002C6,C::Teal()},{"Search",TEXT("Search"),0x06001127,C::Blue()},{"Cheats",TEXT("Cheats"),0x060002C5,C::Purple()}};
    if(DesktopToolbar().Contains("Plugins"))Tools.Add({"Plugins",TEXT("Plugins"),0x0600111C,C::Teal()});
    Groups.Emplace(FString(TEXT("Tools")),Tools);
    AddGroup(TEXT("Settings"),{{"Options",TEXT("Options"),0x06001122,C::Gray()},{"Interface",TEXT("Interface"),0x0600111C,C::Blue()},
        {"Video",TEXT("Video"),0x06001127,C::Blue()},{"Combat settings",TEXT("Combat"),0x06004CEE,C::Danger()},{"Shortcuts",TEXT("Shortcuts"),0x0600111C,C::Gray()}});
    // Codex sidebar: small-capital group names, serif page names, a gold diamond for the open one.
    auto List=SNew(SVerticalBox);
    for(const auto& G:Groups)
    {
        List->AddSlot().AutoHeight().Padding(18,14,8,4)[K::CapsText(G.Key,K::Color::Tertiary(),10.5f)];
        for(const auto& It:G.Value)
        {
            const bool On=It.Page==Root;
            const FName Page=It.Page;
            auto Line=SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,12,0)[SNew(SBox).WidthOverride(12).HAlign(HAlign_Center)[On?K::Diamond(7,K::Color::Accent()):SNullWidget::NullWidget]]
                +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[K::Text(It.Label,K::Font::Serif(1,19),On?K::Color::Label():K::Color::Accent())];
            auto Row=SNew(SBox).HeightOverride(40).VAlign(VAlign_Center).Padding(FMargin(10,0))[Line];
            TSharedRef<SWidget> Item=On?StaticCastSharedRef<SWidget>(Row):K::Pressable(Row,[this,Page](){PanelStack.Reset();Panel=NAME_None;OpenPanel(Page);},nullptr,0,false);
            List->AddSlot().AutoHeight().Padding(8,0)[Item];
        }
    }
    return SNew(SScrollBox).Style(&K::FadeScrollStyle()).ScrollBarThickness(FVector2D(5,5))+SScrollBox::Slot().Padding(0,0,0,16)[List];
}

void UACEMobileWidget::ShowDesktopSheet(const FString& Title,const FString& Subtitle,TSharedRef<SWidget> Body,TFunction<void()> OnClose,TSharedPtr<SWidget> Accessory,bool bWide,bool bModal,bool bAlert,bool bScroll,bool bForm)
{
    CloseContextMenu();
    const FVector2D Screen=RootFrame?RootFrame->GetTickSpaceGeometry().GetLocalSize():FVector2D::ZeroVector;
    PanelBuiltSize=ViewSize;PanelBuiltScreen=Screen;
    const float Scale=ViewSize.Y>1 && Screen.Y>1?float(Screen.Y/ViewSize.Y):1.f;
    const FVector2D View=Screen.Y>1?Screen/Scale:FVector2D(ViewSize);
    auto Overlay=SNew(SOverlay);
    // Keep the scroll position when a live page refreshes itself.
    const int32 Motion=PendingSheetMotion;PendingSheetMotion=0;
    const float KeepOffset=Motion==0 && SheetScrollPage==Panel && SheetScroll.IsValid()?SheetScroll.Pin()->GetScrollOffset():0.f;
    TSharedRef<SWidget> Content=Body;
    TSharedPtr<SScrollBox> NewScroll;
    if(bScroll)
    {
        NewScroll=SNew(SScrollBox).Style(&K::FadeScrollStyle()).ScrollBarThickness(FVector2D(6,6))+SScrollBox::Slot().Padding(0,0,0,24)[Body];
        if(KeepOffset>0)NewScroll->SetScrollOffset(KeepOffset);
        Content=NewScroll.ToSharedRef();
    }
    SheetScroll=NewScroll;SheetScrollPage=Panel;SheetSlide.Reset();
    // Title bar (one layout for every window): a back link naming where it goes, above the
    // title and subtitle; the page's accessory; and the close x in the window's top-right
    // corner, where a window's close button is expected. Esc and ⌘W also close.
    auto Bar=SNew(SHorizontalBox);
    const bool Dialog=bModal || bAlert || bForm;
    auto Titles=SNew(SVerticalBox);
    if(!Dialog && PanelStack.Num()>1)
    {
        const FName PrevPage=PanelStack[PanelStack.Num()-2];
        FString Prev=PrevPage.ToString();
        if(Prev.StartsWith(TEXT("Plugin:")))Prev=TEXT("Plugins");
        else if(PrevPage=="Combat settings")Prev=TEXT("Combat");
        else if(PrevPage=="Quick")Prev=TEXT("Travel and emotes");
        Titles->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(-4,0,0,2)[K::BackLink(Prev,[this](){Back();},TEXT("Back to ")+Prev+TEXT("  ⌘["))];
    }
    Titles->AddSlot().AutoHeight()[K::Text(Title,K::Font::Serif(1,34),K::Color::Label())];
    if(!Subtitle.IsEmpty())Titles->AddSlot().AutoHeight()[K::Text(Subtitle,K::Font::Italic(19),K::Color::Secondary())];
    Bar->AddSlot().FillWidth(1).VAlign(VAlign_Center)[Titles];
    if(Accessory)Bar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10,0,0,0)[Accessory.ToSharedRef()];
    if(!Dialog || bForm)Bar->AddSlot().AutoWidth().VAlign(VAlign_Top).Padding(12,-6,-10,0)[K::CloseButton(OnClose)];
    auto Main=SNew(SVerticalBox);
    auto ToggleSidebar=[this](){if(Settings){Settings->bSidebar=!Settings->bSidebar;Settings->SaveConfig();}BuildPanel();};
    if(!Dialog && !(Settings && Settings->bSidebar))
    {
        // Without the sidebar: the main windows as words across the top, the open one underlined,
        // after the button that brings the sidebar back (where the sidebar would be).
        const FName Root=PanelStack.IsEmpty()?Panel:PanelStack[0];
        auto Tabs=SNew(SHorizontalBox);
        Tabs->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(-12,0,14,0)[SidebarToggle(ToggleSidebar,false)];
        const TPair<FName,const TCHAR*> Items[]={{"Inventory",TEXT("Inventory")},{"Character",TEXT("Character")},{"Spellbook",TEXT("Spellbook")},
            {"Buffs",TEXT("Buffs")},{"Fellowship",TEXT("Social")},{"Options",TEXT("Settings")}};
        for(const auto& It:Items)
        {
            const bool On=It.Key==Root;const FName Page=It.Key;
            Tabs->AddSlot().AutoWidth().Padding(0,0,26,0)[K::Pressable(SNew(SBox).MinDesiredHeight(40).VAlign(VAlign_Center)[SNew(SVerticalBox)
                +SVerticalBox::Slot().AutoHeight()[K::CapsText(It.Value,On?K::Color::Label():K::Color::Accent(),11)]
                +SVerticalBox::Slot().AutoHeight().Padding(0,6,0,0)[K::Hairline(On?K::Color::Accent():FLinearColor::Transparent,2)]],
                [this,Page,On](){if(!On){PanelStack.Reset();Panel=NAME_None;OpenPanel(Page);}},nullptr,0,false)];
        }
        Main->AddSlot().AutoHeight().Padding(22,12,20,0)[Tabs];
    }
    Main->AddSlot().AutoHeight().Padding(20,10,20,10)[SNew(SBox).MinDesiredHeight(44)[Bar]];
    Main->AddSlot().AutoHeight().Padding(20,0)[K::Hairline(K::Color::Stroke(),1)];
    Main->AddSlot().FillHeight(1).Padding(20,12,16,0)[Content];
    if(Dialog)
    {
        // Modal tasks: glass plus a dimming layer (Apple, Materials). Esc cancels.
        Overlay->AddSlot()[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0,0,0,.35f))];
        const float W=bForm?820.f:bAlert?620.f:820.f;
        Overlay->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0,40)
            [SNew(SBox).WidthOverride(W).MaxDesiredHeight(float(View.Y)-80)[K::Material(Main,26,FMargin(0,0,0,16),true,K::Color::MaterialThick())]];
        PanelCloseAt=0;DesktopWindowLeft=0;
        PanelHost->SetContent(SNew(SDPIScaler).DPIScale(Scale)[Overlay]);
        PanelHost->SetVisibility(EVisibility::Visible);
        return;
    }
    // Game window: anchored right, inset from the edges, above the action bar so the
    // bar stays usable. The world stays clickable around it; walking keeps working.
    // Narrow enough to leave the middle of the screen (and the target bar, which moves
    // into the visible world) in view, as retail's side panels did.
    const bool Sidebar=Settings && Settings->bSidebar;
    const float ContentW=860.f,SideW=Sidebar?270.f:0.f; // one size for every page, so tabs don't jump
    const float W=FMath::Min(ContentW+SideW,float(View.X)-2*DkMargin);
    DesktopWindowLeft=float(View.X)-DkMargin-W;
    auto Frame=SNew(SHorizontalBox);
    if(Sidebar)
    {
        // Sidebar: its hide button sits on it, at the top, next to what it hides.
        Frame->AddSlot().AutoWidth()[SNew(SBox).WidthOverride(SideW)[SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(6,10,0,0)[SidebarToggle(ToggleSidebar,true)]
            +SVerticalBox::Slot().FillHeight(1)[DesktopSidebar()]]];
        Frame->AddSlot().AutoWidth()[K::Hairline(K::Color::Stroke(),1,true)];
    }
    Frame->AddSlot().FillWidth(1)[Main];
    Overlay->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Fill).Padding(0,DkMargin,DkMargin,DkMargin+DkSlot+24)
        [SNew(SBox).WidthOverride(W)[K::Material(Frame,0,FMargin(4),false,K::Color::MaterialThick())]];
    PanelCloseAt=0;
    PanelHost->SetContent(SNew(SDPIScaler).DPIScale(Scale)[Overlay]);
    // Only the window takes clicks; the rest of the screen stays the world.
    PanelHost->SetVisibility(EVisibility::SelfHitTestInvisible);
}

// ---------------------------------------------------------------- Mac pages

TSharedPtr<SWidget> UACEMobileWidget::BuildDesktopPage(FName Page,FString& Subtitle,TSharedPtr<SWidget>& Accessory)
{
    auto Body=SNew(SVerticalBox);
    if(Page=="Menu")
    {
        // Game menu (Esc): the usual Mac game pause menu, with Settings on ⌘, and Quit on ⌘Q.
        FACEWorldObject Me;Client->GetWorldObject(Client->GetPlayerGuid(),Me);
        Subtitle=Me.Name;
        auto Add=[&](const FString& Label,K::EButton Style,TFunction<void()> Run)
        {Body->AddSlot().AutoHeight().Padding(0,4)[K::Button(Label,MoveTemp(Run),Style,true,56)];};
        Add(TEXT("Resume"),K::EButton::Primary,[this](){ClosePanel();});
        Add(TEXT("Inventory and character"),K::EButton::Secondary,[this](){PanelStack.Reset();Panel=NAME_None;OpenPanel("Inventory");});
        Add(TEXT("Settings…"),K::EButton::Secondary,[this](){PanelStack.Reset();Panel=NAME_None;OpenPanel("Options");});
        Add(TEXT("Keyboard shortcuts"),K::EButton::Secondary,[this](){PanelStack.Reset();Panel=NAME_None;OpenPanel("Shortcuts");});
        Body->AddSlot().AutoHeight().Padding(0,8)[SNew(SBox).HeightOverride(1)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(K::Color::Separator())]];
        Add(TEXT("Log out"),K::EButton::Destructive,[this](){OpenPanel("Confirm logout");});
        Add(TEXT("Quit Asheron's Call"),K::EButton::Destructive,[this](){if(Client)Client->Logout();FPlatformMisc::RequestExit(false);});
        Body->AddSlot().AutoHeight().Padding(4,10,4,0)[K::Text(TEXT("Esc returns to the game. ⌘, opens Settings, ⌘Q quits."),K::Font::Footnote(),K::Color::Tertiary(),true)];
        return Body;
    }
    if(Page=="Interface")
    {
        Subtitle=TEXT("Mac interface");
        static const float Sizes[]={.85f,1.f,1.2f,1.4f};
        int32 Current=1;float Best=10;
        for(int32 I=0;I<4;++I)if(FMath::Abs(Sizes[I]-Settings->InterfaceSize)<Best){Best=FMath::Abs(Sizes[I]-Settings->InterfaceSize);Current=I;}
        TArray<TSharedRef<SWidget>> SizeRows;
        SizeRows.Add(SNew(SBox).Padding(FMargin(16,10))[K::Segmented({TEXT("Small"),TEXT("Medium"),TEXT("Large"),TEXT("Extra large")},Current,[this](int32 I)
        {
            Settings->InterfaceSize=Sizes[I];Settings->SaveConfig();
            // The HUD resizes on the next frame; rebuild this page and the chat at the new size.
            LayoutShown=FVector2D::ZeroVector;BuildPanel();
        })]);
        Body->AddSlot().AutoHeight()[K::Section(TEXT("Size"),SizeRows,TEXT("Text, windows and the HUD keep the same size on any window or display. Medium matches the Mac (body text about 14 pt)."))];
        TArray<TSharedRef<SWidget>> Window;
        {
            K::FRow R;R.Title=TEXT("Show the sidebar");R.Subtitle=TEXT("⌃⌘S");
            R.Accessory=K::Switch(Settings->bSidebar,[this](){Settings->bSidebar=!Settings->bSidebar;Settings->SaveConfig();BuildPanel();});
            Window.Add(K::Row(R));
        }
        Body->AddSlot().AutoHeight()[K::Section(TEXT("Game window"),Window)];
        TArray<TSharedRef<SWidget>> Classic;
        {
            K::FRow R;R.Title=TEXT("Use the retail interface");R.Subtitle=TEXT("The original 800x600 windows, after a restart");
            R.Accessory=K::Switch(!Settings->bDesktopUI,[this](){Settings->bDesktopUI=!Settings->bDesktopUI;Settings->SaveConfig();BuildPanel();});
            Classic.Add(K::Row(R));
        }
        Body->AddSlot().AutoHeight()[K::Section(TEXT("Classic"),Classic,Settings->bDesktopUI?FString():TEXT("Restart AC:Unreal to switch. You can also start it with -ACEClassicUI."))];
        return Body;
    }
    if(Page=="Shortcuts")
    {
        Subtitle=TEXT("Keys follow Options → Keyboard");
        auto Group=[&](const FString& Header,std::initializer_list<TPair<FString,FString>> Rows_)
        {
            TArray<TSharedRef<SWidget>> Rows;
            for(const auto& R_:Rows_){K::FRow R;R.Title=R_.Key;R.Trailing=R_.Value;Rows.Add(K::Row(R));}
            Body->AddSlot().AutoHeight()[K::Section(Header,Rows)];
        };
        auto Keys=[](std::initializer_list<FKey> Actions,const TCHAR* Extra=nullptr)
        {
            TArray<FString> Out;
            for(const FKey& A:Actions){const FString L=BindingLabel(A);if(!L.IsEmpty())Out.AddUnique(L);}
            if(Extra)Out.Add(Extra);
            return Out.IsEmpty()?FString(TEXT("—")):FString::Join(Out,TEXT("  "));
        };
        Group(TEXT("Moving"),{{TEXT("Forward / back"),Keys({EKeys::W,EKeys::S})},{TEXT("Turn left / right"),Keys({EKeys::A,EKeys::D})},
            {TEXT("Side-step left / right"),Keys({EKeys::Q,EKeys::E})},{TEXT("Jump (hold to charge)"),Keys({EKeys::SpaceBar})},
            {TEXT("Walk (hold)"),TEXT("⇧")},{TEXT("Look around"),TEXT("Right-drag")},{TEXT("Zoom"),TEXT("Scroll")}});
        Group(TEXT("Acting"),{{TEXT("Select / use"),TEXT("Click / double-click")},{TEXT("Actions for an object"),TEXT("Right-click")},
            {TEXT("Use the selection"),Keys({EKeys::F})},{TEXT("Pick up"),Keys({ACEInputBindings::Action(TEXT("Pickup"))})},
            {TEXT("Appraise"),Keys({ACEInputBindings::Action(TEXT("Examine"))})},{TEXT("War / peace"),Keys({EKeys::Tilde})},
            {TEXT("Next / previous monster"),Keys({EKeys::Apostrophe,EKeys::Semicolon})},{TEXT("Shortcuts and spells"),TEXT("1 – 9, 0")}});
        Group(TEXT("Windows"),{{TEXT("Inventory"),Keys({EKeys::I},TEXT("⌘1"))},{TEXT("Character"),Keys({EKeys::P},TEXT("⌘2"))},
            {TEXT("Spellbook"),Keys({EKeys::M},TEXT("⌘3"))},{TEXT("Buffs"),TEXT("⌘4")},{TEXT("Fellowship"),Keys({ACEInputBindings::Action(TEXT("Fellowship"))},TEXT("⌘5"))},{TEXT("Map"),Keys({ACEInputBindings::Action(TEXT("World"))},TEXT("⌘6"))},
            {TEXT("Settings"),Keys({EKeys::O},TEXT("⌘,"))},{TEXT("Search"),TEXT("⌘F")},{TEXT("Chat"),Keys({ACEInputBindings::Action(TEXT("Chat"))})},
            {TEXT("Close the window"),TEXT("⌘W  Esc")},{TEXT("Back"),TEXT("⌘[")},{TEXT("Sidebar"),TEXT("⌃⌘S")},{TEXT("Full screen"),TEXT("⌃⌘F")}});
        Body->AddSlot().AutoHeight().Padding(6,4)[K::Text(TEXT("F-keys need fn on most Mac keyboards, unless “Use F1, F2, etc. keys as standard function keys” is on in System Settings → Keyboard."),K::Font::Footnote(),K::Color::Tertiary(),true)];
        return Body;
    }
    return nullptr;
}

// ---------------------------------------------------------------- HUD paint

int32 UACEMobileWidget::DesktopPaint(const FGeometry& G,FSlateWindowElementList& Out,int32 Layer)const
{
    if(!Client || Client->GetSessionState()!=EACESessionState::InWorld || !Settings)return Layer;
    const float Scale=G.GetLocalSize().Y/ViewSize.Y;
    auto Geo=[&](FVector2D P,FVector2D S){return G.ToPaintGeometry(FVector2f(S*Scale),FSlateLayoutTransform(FVector2f(P*Scale)));};
    static const FSlateBrush* White=FCoreStyle::Get().GetBrush("WhiteBrush");
    const FSlateResourceHandle WhiteHandle=FSlateApplication::Get().GetRenderer()->GetResourceHandle(*White);
    int32 Lift=0; // raised for the help tag, which draws over everything else
    auto Fill=[&](FVector2D P,FVector2D S,FLinearColor C,int32 L=0){FSlateDrawElement::MakeBox(Out,Layer+L+Lift,Geo(P,S),White,ESlateDrawEffect::None,C);};
    auto FillR=[&](const FSlateRect& R,FLinearColor C,int32 L=0){Fill({R.Left,R.Top},R.GetSize(),C,L);};
    auto Frame=[&](const FSlateRect& R,FLinearColor C,float T=1.f*Pt)
    {
        const FVector2D S=R.GetSize();
        Fill({R.Left,R.Top},{S.X,T},C,2);Fill({R.Left,R.Bottom-T},{S.X,T},C,2);
        Fill({R.Left,R.Top+T},{T,S.Y-2*T},C,2);Fill({R.Right-T,R.Top+T},{T,S.Y-2*T},C,2);
    };
    auto Lines=[&](TArray<FVector2D> Points,FLinearColor Color,float Width=1.f*Pt,int32 L=2)
    {for(auto& P:Points)P*=Scale;FSlateDrawElement::MakeLines(Out,Layer+L,G.ToPaintGeometry(),Points,ESlateDrawEffect::None,Color,true,Width*Scale);};
    // A convex shape (discs, diamonds, the player arrow) as a triangle fan.
    auto Shape=[&](const TArray<FVector2D>& Pts,FLinearColor C,int32 L=1)
    {
        const FSlateRenderTransform& T=G.GetAccumulatedRenderTransform();const FColor Col=C.ToFColor(true);
        TArray<FSlateVertex> V;TArray<SlateIndex> I;
        for(const FVector2D& P:Pts)V.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(T,FVector2f(P*Scale),FVector2f(.5f,.5f),Col));
        for(int32 N=1;N+1<Pts.Num();++N){I.Add(0);I.Add(SlateIndex(N));I.Add(SlateIndex(N+1));}
        FSlateDrawElement::MakeCustomVerts(Out,Layer+L,WhiteHandle,V,I,nullptr,0,0);
    };
    auto Ring=[&](FVector2D C,float R,int32 N=72){TArray<FVector2D> P;for(int32 I=0;I<=N;++I){const float A=2*PI*I/N;P.Add(C+FVector2D(FMath::Cos(A),FMath::Sin(A))*R);}return P;};
    auto Disc=[&](FVector2D C,float R,FLinearColor Col,int32 L=1){auto P=Ring(C,R,FMath::Clamp(int32(R/Pt),10,72));P.Pop();Shape(P,Col,L);};
    auto Diamond=[&](FVector2D C,float H){return TArray<FVector2D>{C+FVector2D(0,-H),C+FVector2D(H,0),C+FVector2D(0,H),C+FVector2D(-H,0)};};
    auto ImageInBox=[&](FVector2D P,FVector2D Size,UTexture2D* Texture,float Alpha=1.f)
    {
        if(!Texture)return;
        const FVector2D Native(Texture->GetSizeX(),Texture->GetSizeY());
        const auto R=ACEMobile::FitImage(Native,FSlateRect(P.X,P.Y,P.X+Size.X,P.Y+Size.Y));
        FSlateBrush Brush;Brush.SetResourceObject(Texture);Brush.ImageSize=Native;
        FSlateDrawElement::MakeBox(Out,Layer+3,Geo({R.Left,R.Top},R.GetSize()),&Brush,ESlateDrawEffect::None,FLinearColor(1,1,1,Alpha));
    };
    // Type, at design sizes in points: 0 sans, 1 sans bold, 2 serif, 3 small caps (tracked), 4 serif bold.
    // x1.3 because Slate size N draws N*4/3 units and 1.6 units make a point.
    constexpr float DkFont=1.3f;
    auto FontOf=[&](int32 Kind,float Size)->FSlateFontInfo
    {
        const float S=Size*DkFont*Scale;
        if(Kind==2)return K::Font::Serif(1,S/1.15f);
        if(Kind==4)return K::Font::Serif(2,S/1.15f);
        if(Kind==3){FSlateFontInfo F=FCoreStyle::GetDefaultFontStyle("Bold",FMath::Max(1,FMath::RoundToInt(S*1.3f)));F.LetterSpacing=180;return F;}
        return FCoreStyle::GetDefaultFontStyle(Kind==1?"Bold":"Regular",FMath::Max(1,FMath::RoundToInt(S)));
    };
    auto Shown=[](const FString& Value,int32 Kind){FString D=K::KeyGlyphs(Value);if(Kind==3)D.ToUpperInline();return D;};
    auto Measure=[&](const FString& Value,int32 Kind,float Font){return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Shown(Value,Kind),FontOf(Kind,Font))/Scale;};
    // Text: 0 = left, 1 = centre, 2 = right. Over the world (bPlate) it sits on a tight ink plate:
    // no HUD text floats on the 3D world, which can be any colour behind it.
    auto Text=[&](FVector2D P,FVector2D Size,const FString& Value,int32 Kind,float Font,FLinearColor Color,int32 Align=0,bool Shadow=true)
    {
        if(Value.IsEmpty())return;
        const FSlateFontInfo Info=FontOf(Kind,Font);
        auto M=[&](const FString& S){return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(S,Info)/Scale;};
        FString Display=Shown(Value,Kind);FVector2D Extent=M(Display);
        while(Extent.X>Size.X && Display.Len()>2){Display.LeftChopInline(Display.EndsWith(TEXT("…"))?2:1);Display+=TEXT("…");Extent=M(Display);}
        const FVector2D Off(Align==1?(Size.X-Extent.X)*.5:Align==2?Size.X-Extent.X:0,(Size.Y-Extent.Y)*.5);
        if(Shadow)
        {
            // The plate: 4 pt either side, 1 pt above and below, at 78% ink.
            const float PadX=(Kind==3?5.f:4.f)*Pt,PadY=1.f*Pt;
            FSlateDrawElement::MakeBox(Out,Layer+3+Lift,Geo(P+Off-FVector2D(PadX,PadY),Extent+FVector2D(2*PadX,2*PadY)),White,ESlateDrawEffect::None,FLinearColor(FColor(0x07,0x09,0x0F,0xC8)).CopyWithNewOpacity(.78f*Color.A));
        }
        FSlateDrawElement::MakeText(Out,Layer+5+Lift,Geo(P+Off,{1,1}),Display,Info,ESlateDrawEffect::None,Color);
    };
    auto Hovered=[&](FName Name,int32 Slot){return DesktopHoverName==FName(*FString::Printf(TEXT("%s#%d"),*Name.ToString(),Slot));};
    const auto* B=PC?PC->GetActionDeckBinder():nullptr;
    const bool Peace=!B || B->CombatMode==1;
    const FVector2D View(ViewSize);

    // ---- You (top left): name, level, three thin vitals with serif numbers
    {
        const auto& V=Client->GetPlayerVitalsView();
        const FSlateRect R=DesktopVitalsRect();const float W=float(R.GetSize().X);
        FACEWorldObject Me;Client->GetWorldObject(Client->GetPlayerGuid(),Me);
        const bool H=Hovered("Vitals",-1);
        Text({R.Left,R.Top},{W,32*Pt},Me.Name,2,23,H?DkViolet:DkWhite);
        Text({R.Left,R.Top+32*Pt},{W,16*Pt},FString::Printf(TEXT("Level %d"),V.Level),3,9,DkMuted);
        const int32 Cur[]={V.Health,V.Stamina,V.Mana},Max[]={V.MaxHealth,V.MaxStamina,V.MaxMana};
        const FLinearColor Colors[]={DkRed,FLinearColor(FColor(0xE8,0xB3,0x5A)),FLinearColor(FColor(0x6F,0xA3,0xF2))};
        for(int32 I=0;I<3;++I)
        {
            const float Y=R.Top+60*Pt+I*22*Pt,BarW=W-78*Pt,Frac=FMath::Clamp(float(Cur[I])/FMath::Max(1,Max[I]),0.f,1.f);
            Fill({R.Left,Y+6*Pt},{BarW,6*Pt},FLinearColor(FColor(0x07,0x09,0x0F,0x99)));
            Fill({R.Left,Y+6*Pt},{BarW,6*Pt},DkTrack,1);
            if(Frac>0)Fill({R.Left,Y+6*Pt},{BarW*Frac,6*Pt},Colors[I],2);
            Text({R.Left+BarW+8*Pt,Y},{70*Pt,18*Pt},FString::Printf(TEXT("%d / %d"),Cur[I],Max[I]),2,15,DkWhite,2);
        }
        if(IsLowHealth())
        {
            const float Pulse=.30f+.18f*FMath::Sin(float(FPlatformTime::Seconds())*6.f);
            const FLinearColor Red(.88f,.25f,.22f,Pulse);const float E=6*Pt;
            Fill({0,0},{View.X,E},Red);Fill({0,View.Y-E},{View.X,E},Red);
            Fill({0,0},{E,View.Y},Red);Fill({View.X-E,0},{E,View.Y},Red);
            const FSlateRect Heal(R.Right+12*Pt,R.Top,R.Right+92*Pt,R.Top+30*Pt);
            FillR(Heal,Hovered("Heal",-1)?DkRed.CopyWithNewOpacity(.35f):DkInk);Frame(Heal,DkRed);
            Text({Heal.Left,Heal.Top},Heal.GetSize(),TEXT("Heal"),3,9.5f,DkWhite,1);
        }
    }
    // ---- Buffs under the vitals, soonest to expire first, with time left
    {
        const auto Strip=BuffStrip();
        const double Now=FPlatformTime::Seconds();
        for(int32 I=0;I<Strip.Num();++I)
        {
            const FSlateRect R=DesktopBuffRect(I);
            const float Left=float(Strip[I].Value),Pulse=Left<60?.55f+.45f*FMath::Abs(FMath::Sin(float(Now)*4.f)):1.f;
            FillR(R,DkInk);Frame(R,Left<60?DkAmber:Hovered("Buff",I)?DkViolet:DkGoldLine);
            if(const auto* Icon=SpellIcons.FindRef(Strip[I].Key).Get())ImageInBox({R.Left+3*Pt,R.Top+3*Pt},R.GetSize()-FVector2D(6*Pt,6*Pt),const_cast<UTexture2D*>(Icon),Pulse);
            Text({R.Left-6*Pt,R.Bottom+2*Pt},{R.GetSize().X+12*Pt,12*Pt},TimeLeft(Left),3,7.5f,Left<60?DkAmber:DkMuted,1);
        }
    }
    // ---- Target (top centre): [ Name ], what it is, and its health
    const auto Selected=Client->GetSelectedObject();
    DesktopTargetPrevRect=DesktopTargetNextRect=FSlateRect(0,0,0,0);
    if(Selected.Guid && !Selected.Name.IsEmpty())
    {
        const FSlateRect R=DesktopTargetRect();
        const double Now=FPlatformTime::Seconds();
        if(AnimTargetGuid!=Selected.Guid){AnimTargetGuid=Selected.Guid;AnimTargetAt=Now;}
        const float T=FMath::Clamp(float(Now-AnimTargetAt)/.18f,0.f,1.f),Ease=1-FMath::Pow(1-T,3);
        const float Alpha=.3f+.7f*Ease,Slide=(1-Ease)*16*Pt*AnimTargetDir;
        const float CX=float(R.GetCenter().X);
        const float NameW=float(FMath::Min(Measure(Selected.Name,2,25).X,R.GetSize().X-110*Pt));
        const bool H=Hovered("Target",-1);
        // An ink wash behind the name and tag, so world geometry never cuts through them.
        Fill({CX-NameW*.5f-60*Pt,R.Top},{NameW+120*Pt,58*Pt},FLinearColor(FColor(0x07,0x09,0x0F,0x80)).CopyWithNewOpacity(.5f*Alpha));
        Text({CX-NameW*.5f+Slide,R.Top},{NameW,40*Pt},Selected.Name,2,25,(H?DkViolet:DkWhite).CopyWithNewOpacity(Alpha),1);
        DesktopTargetPrevRect=FSlateRect(CX-NameW*.5f-50*Pt,R.Top,CX-NameW*.5f-6*Pt,R.Top+40*Pt);
        DesktopTargetNextRect=FSlateRect(CX+NameW*.5f+6*Pt,R.Top,CX+NameW*.5f+50*Pt,R.Top+40*Pt);
        // ‹ › cycle targets (violet: pressable), as on the iPhone.
        for(int32 Side:{-1,1})
        {
            const FSlateRect& A=Side<0?DesktopTargetPrevRect:DesktopTargetNextRect;
            const float CX2=float(A.GetCenter().X),CY=float(A.GetCenter().Y);const bool HH=Hovered(Side<0?"TargetPrev":"TargetNext",-1);
            Lines({FVector2D(CX2-Side*4*Pt,CY-7*Pt),FVector2D(CX2+Side*4*Pt,CY),FVector2D(CX2-Side*4*Pt,CY+7*Pt)},FLinearColor(0,0,0,.7f),3.2f*Pt,3);
            Lines({FVector2D(CX2-Side*4*Pt,CY-7*Pt),FVector2D(CX2+Side*4*Pt,CY),FVector2D(CX2-Side*4*Pt,CY+7*Pt)},HH?DkWhite:DkViolet,2*Pt,4);
        }
        FACEWorldObject O;Client->GetWorldObject(Selected.Guid,O);
        const bool Creature=(O.ItemType & ACEItemType::Creature)!=0;
        const FString Tag=O.bIsPlayer?TEXT("Player"):Creature?(O.IsAttackable()?TEXT("Hostile"):TEXT("Friendly")):TEXT("Click for details · right-click for actions");
        Text({R.Left,R.Top+40*Pt},{float(R.GetSize().X),16*Pt},Tag,3,8.5f,(Creature && O.IsAttackable()?DkRed:DkMuted).CopyWithNewOpacity(Alpha),1);
        if(Selected.bShowHealth)
        {
            const float BW=FMath::Min(360*Pt,float(R.GetSize().X));
            Fill({CX-BW*.5f,R.Top+60*Pt},{BW,6*Pt},FLinearColor(FColor(0x07,0x09,0x0F,0x99)).CopyWithNewOpacity(.6f*Alpha));
            Fill({CX-BW*.5f,R.Top+60*Pt},{BW*FMath::Clamp(Selected.HealthFraction,0.f,1.f),6*Pt},DkRed.CopyWithNewOpacity(Alpha),1);
        }
    }
    // ---- Radar (top right): a gold ring, retail colours and ranges, and where you are
    {
        const FVector2D RC=DesktopRadarCenter();const float RR=DesktopRadarRadius();
        Disc(RC,RR,FLinearColor(FColor(0x07,0x09,0x0F,0x73)),0);
        Lines(Ring(RC,RR),DkGoldLine.CopyWithNewOpacity(Hovered("Radar",-1)?.8f:.5f));
        Lines(Ring(RC,RR*.5f),FLinearColor(FColor(0xED,0xE4,0xCF,0x1A)));
        Lines({RC-FVector2D(0,RR-6*Pt),RC+FVector2D(0,RR-6*Pt)},FLinearColor(FColor(0xED,0xE4,0xCF,0x14)));
        Lines({RC-FVector2D(RR-6*Pt,0),RC+FVector2D(RR-6*Pt,0)},FLinearColor(FColor(0xED,0xE4,0xCF,0x14)));
        RadarBlips.Reset();
        FACEPosition Me;
        if(PC && !PC->TryGetLocallyPredictedPosition(Me))Me=Client->GetPlayerPosition();
        if(auto Session=Client->GetSession(); Session && Me.CellId)
        {
            const uint32 MyCell=uint32(Me.CellId);
            const double Range=ACERadarVisuals::RangeAc(MyCell);
            const double MX=((MyCell>>24)&0xFF)*192.0+Me.Location.X,MY=((MyCell>>16)&0xFF)*192.0+Me.Location.Y;
            const FVector Fwd=Me.GetAceForwardInAcSpace();const double SinH=Fwd.X,CosH=Fwd.Y;
            {
                const FVector2D N=RC+FVector2D(-SinH,-CosH)*(RR-11*Pt);
                Text(N-FVector2D(10*Pt,8*Pt),{20*Pt,16*Pt},TEXT("N"),3,8,DkGold,1,false);
            }
            const int32 SelfGuid=Client->GetPlayerGuid();
            for(const auto& Pair:Session->GetWorldObjects())
            {
                const auto& O=Pair.Value;
                if(RadarBlips.Num()>=96 || O.bIsSelf || !UACEUIGameplayBinder::ShouldShowOnRadar(O,SelfGuid) || !O.Position.CellId)continue;
                const uint32 Cell=uint32(O.Position.CellId);
                const double DX=((Cell>>24)&0xFF)*192.0+O.Position.Location.X-MX,DY=((Cell>>16)&0xFF)*192.0+O.Position.Location.Y-MY;
                if(DX*DX+DY*DY>Range*Range)continue;
                const double RelX=DX*CosH-DY*SinH,RelY=DX*SinH+DY*CosH;
                const FVector2D P=RC+FVector2D(RelX,-RelY)*((RR-6*Pt)/Range);
                FLinearColor Color=UACEUIGameplayBinder::ColorFromRadarBlip(UACEUIGameplayBinder::ResolveRadarColor(O));
                if(FMath::Abs(O.Position.Location.Z-Me.Location.Z)>=5)Color=Color*.65f;
                Color.A=1;
                Disc(P,3.5f*Pt,Color,2);
                if(O.Guid==Selected.Guid)Lines(Ring(P,7*Pt,24),DkWhite,1.2f*Pt,3);
                RadarBlips.Add({O.Guid,P});
            }
            // Where you are: retail coordinates outdoors.
            const bool bOutdoors=(MyCell&0xFFFF)<0x100;
            if(bOutdoors)Text({RC.X-RR-20*Pt,RC.Y+RR+8*Pt},{RR*2+40*Pt,16*Pt},ACERetailCommandSyntax::CorpseCoordinates(MyCell),3,8.5f,DkMuted,1);
            // Map destination (Docs/MAPS.md): an amber mark on the radar, or on its rim
            // pointing the way, and the name and distance under the radar.
            FACEPosition Dest;FString DestName;
            if(Session->GetMapDestination(Dest,DestName))
            {
                const uint32 DC=uint32(Dest.CellId);
                const bool bDestOutdoors=(DC&0xFFFF)<0x100;
                if(bDestOutdoors==bOutdoors && (bOutdoors || (DC&0xFFFF0000u)==(MyCell&0xFFFF0000u)))
                {
                    const double DX=((DC>>24)&0xFF)*192.0+Dest.Location.X-MX,DY=((DC>>16)&0xFF)*192.0+Dest.Location.Y-MY;
                    const double Dist=FMath::Sqrt(DX*DX+DY*DY);
                    const double RelX=DX*CosH-DY*SinH,RelY=DX*SinH+DY*CosH;
                    const FVector2D Dir=FVector2D(RelX,-RelY).GetSafeNormal();
                    const FLinearColor Amber(FColor(0xF2,0xB3,0x5A));
                    if(Dist<=Range){const FVector2D P=RC+FVector2D(RelX,-RelY)*((RR-6*Pt)/Range);Lines(Ring(P,6*Pt,24),FLinearColor(FColor(0x07,0x09,0x0F)),3.5f*Pt,3);Lines(Ring(P,6*Pt,24),Amber,1.8f*Pt,3);}
                    else if(!Dir.IsNearlyZero())
                    {
                        const FVector2D Tip=RC+Dir*(RR+9*Pt),Side(-Dir.Y,Dir.X);
                        Shape({Tip,Tip-Dir*11*Pt+Side*7*Pt,Tip-Dir*11*Pt-Side*7*Pt},Amber,3);
                    }
                    const FString Where=(DestName.IsEmpty()?FString(TEXT("Destination")):DestName)+TEXT("  ")+(Dist>=1000?FString::Printf(TEXT("%.1f km"),Dist/1000):FString::Printf(TEXT("%d m"),FMath::RoundToInt(Dist)));
                    Text({RC.X-RR-60*Pt,RC.Y+RR+(bOutdoors?28:8)*Pt},{RR*2+120*Pt,16*Pt},Where,0,10.5f,Amber,1);
                }
            }
        }
        Shape({RC+FVector2D(0,-8*Pt),RC+FVector2D(6*Pt,8*Pt),RC+FVector2D(0,4*Pt),RC+FVector2D(-6*Pt,8*Pt)},FLinearColor(FColor(0x7B,0xE0,0xA0)),3);
    }
    // ---- Key hints (bottom right): each opens its window (hidden while a window covers them)
    if(Panel.IsNone())
    {
        const auto Tools=DesktopToolbar();
        const FName Root=PanelStack.IsEmpty()?Panel:PanelStack[0];
        for(int32 I=0;I<Tools.Num();++I)
        {
            const FSlateRect R=DesktopToolRect(I);const FName T=Tools[I];
            const bool On=T==Root,H=Hovered("Tool",I);
            const FString Key=T=="Inventory"?BindingLabel(EKeys::I):T=="Character"?BindingLabel(EKeys::P):T=="Spellbook"?BindingLabel(EKeys::M):
                T=="Fellowship"?BindingLabel(ACEInputBindings::Action(TEXT("Fellowship"))):T=="Map"?BindingLabel(ACEInputBindings::Action(TEXT("World"))):T=="Buffs"?TEXT("⌘4"):T=="Options"?TEXT("⌘,"):FString();
            const FString Name=T=="Options"?TEXT("Settings"):T=="Fellowship"?TEXT("Social"):T.ToString();
            const float KeyW=float(FMath::Max(34*Pt,Measure(Key,1,11.5f).X));
            Text({R.Right-KeyW,R.Top},{KeyW,R.GetSize().Y},Key,1,11.5f,H?DkViolet:DkWhite,2);
            const float LabelRight=R.Right-KeyW-12*Pt;
            Text({R.Left,R.Top},{LabelRight-R.Left,R.GetSize().Y},Name,3,8.5f,H?DkWhite:DkViolet,2);
            if(On)Shape(Diamond({R.Left+float(R.GetSize().X)-KeyW-12*Pt-float(Measure(Name,3,8.5f).X)-10*Pt,float(R.GetCenter().Y)},3*Pt),DkViolet,3);
        }
    }
    // ---- Experience: a hairline along the bottom edge
    if(auto* Dat=GetGameInstance()?GetGameInstance()->GetSubsystem<UACEDatSubsystem>():nullptr)
    {
        const auto& V=Client->GetPlayerVitalsView();
        int64 Need=0;float Progress=0;
        if(Dat->TryGetXpToNextLevel(V.TotalExperience,V.Level,Need,&Progress))
        {
            Fill({0,View.Y-4*Pt},{View.X,4*Pt},FLinearColor(FColor(0x07,0x09,0x0F,0xB0)));
            Fill({0,View.Y-4*Pt},{View.X*FMath::Clamp(Progress,0.f,1.f),4*Pt},DkGold,1);
            Text({View.X-DkMargin-400*Pt,View.Y-20*Pt},{400*Pt,14*Pt},FString::Printf(TEXT("Level %d in %s xp · %d%%"),V.Level+1,*FText::AsNumber(Need).ToString(),FMath::FloorToInt(Progress*100)),3,7.5f,DkFaint,2);
        }
    }
    // ---- Frame rate (top right corner, above the radar): Video → Frame rate counter, or /fps.
    // GFrameCounter counts engine frames, so this is right even if the HUD skips a paint.
    if(ACERuntimeOptions::Get(TEXT("ShowFrameRate"))>.5f)
    {
        const double Now=FPlatformTime::Seconds();
        if(FpsWindowStart<0){FpsWindowStart=Now;FpsFrameStart=GFrameCounter;FpsText=TEXT("-- fps");}
        else if(Now-FpsWindowStart>=.5)
        {
            const double Frames=double(GFrameCounter-FpsFrameStart),Span=Now-FpsWindowStart;
            FpsText=FString::Printf(TEXT("%.0f fps · %.1f ms"),Frames/Span,Span*1000/FMath::Max(1.0,Frames));
            // Which part is slow: the game thread, the render thread (preparing draws) or the GPU.
            // The slowest one sets the frame time.
            const uint32 GpuCycles=GDynamicRHI?RHIGetGPUFrameCycles():0;
            FpsSplitText=FString::Printf(TEXT("game %.1f · render %.1f · GPU %s"),FPlatformTime::ToMilliseconds(GGameThreadTime),
                FPlatformTime::ToMilliseconds(GRenderThreadTime),GpuCycles?*FString::Printf(TEXT("%.1f ms"),FPlatformTime::ToMilliseconds(GpuCycles)):TEXT("--"));
            FpsWindowStart=Now;FpsFrameStart=GFrameCounter;
        }
        Text({View.X-DkMargin-240*Pt,12*Pt},{240*Pt,16*Pt},FpsText,1,10,DkWhite,2);
        if(!FpsSplitText.IsEmpty())Text({View.X-DkMargin-300*Pt,30*Pt},{300*Pt,14*Pt},FpsSplitText,1,8.5f,DkWhite,2);
    }
    else FpsWindowStart=-1;
    // ---- Action bar (bottom centre): square slots; the spell tab in magic mode
    DesktopPromptText.Reset();
    {
        const bool Magic=B && B->CombatMode==8;
        const int32 N=DesktopSlotCount();
        const FSlateRect First=DesktopSlotRect(0),Last=DesktopSlotRect(N-1);
        if(Magic)Text({First.Left,First.Top-24*Pt},{400*Pt,16*Pt},FString::Printf(TEXT("Spell tab %d"),Client->GetActiveSpellBar()+1),3,8.5f,DkMuted);
        for(int32 I=0;I<N;++I)
        {
            const FSlateRect R=DesktopSlotRect(I);
            const auto* V=ActionVisuals.Find(SlotAction(Magic,I));
            const bool Chosen=Magic && V && V->SpellId && V->SpellId==SelectedSpell;
            const bool H=Hovered("Slot",I),Down=DesktopPressName=="Slot" && DesktopPressSlot==I;
            FillR(R,Down?FLinearColor(FColor(0xED,0xE4,0xCF,0x18)):DkInk);
            if(V && V->Available)
            {
                ImageInBox({R.Left+5*Pt,R.Top+5*Pt},R.GetSize()-FVector2D(10*Pt,10*Pt),V->Background);
                ImageInBox({R.Left+5*Pt,R.Top+5*Pt},R.GetSize()-FVector2D(10*Pt,10*Pt),V->Icon);
                if(!V->Badge.IsEmpty())Text({R.Left+3*Pt,R.Bottom-17*Pt},{R.GetSize().X-7*Pt,16*Pt},V->Badge,4,12,DkWhite,2);
            }
            Frame(R,Chosen?DkViolet:H?DkWhite:DkGoldLine,Chosen?2*Pt:1*Pt);
            Text({R.Left+4*Pt,R.Top+2*Pt},{R.GetSize().X-8*Pt,12*Pt},DesktopSlotKey(I),1,9.5f,DkMuted,0);
        }
        // Stance: a diamond, gold at peace and red at war, with its word and key under it.
        auto Stance=[&](const FSlateRect& S,bool bWar,bool bHover,const FString& Word,FLinearColor WordColor)
        {
            const FVector2D C(S.GetCenter().X,S.Top+(S.GetSize().Y-16*Pt)*.5f);const float Hd=FMath::Min(float(S.GetSize().Y)-16*Pt,float(S.GetSize().X))*.5f;
            Shape(Diamond(C,Hd),FLinearColor(FColor(0x6F,0x5B,0xEA,bHover?0x70:0x40)),1);
            if(bWar)Shape(Diamond(C,Hd*.38f),DkRed,2);
            auto Edge=Diamond(C,Hd);const FVector2D Close=Edge[0];Edge.Add(Close);
            Lines(Edge,bHover?DkWhite:DkViolet,1.5f*Pt);
            Text({S.Left-20*Pt,S.Bottom-14*Pt},{float(S.GetSize().X)+40*Pt,14*Pt},Word,3,7.5f,WordColor,1);
        };
        {
            const FSlateRect S=DesktopStanceRect();
            Stance(S,!Peace,Hovered("Stance",-1),Peace?TEXT("Peace"):TEXT("War"),Peace?DkWhite:DkRed);
        }
        // Melee / missile: Attack (hold to build power) and High · Mid · Low over the power line.
        if(B && (B->CombatMode==2 || B->CombatMode==4))
        {
            const FSlateRect A=DesktopAttackRect();
            Stance(A,false,Hovered("Attack",-1),TEXT("Attack"),DkWhite);
            static const TCHAR* Heights[]={TEXT("High"),TEXT("Mid"),TEXT("Low")};
            for(int32 I=0;I<3;++I)
            {
                const FSlateRect R=DesktopHeightRect(I);const bool On=B->CombatAttackHeight==uint32(I+1);
                Text({R.Left,R.Top},{float(R.GetSize().X),18*Pt},Heights[I],3,8.5f,On?DkWhite:Hovered("Height",I)?DkViolet:DkFaint,1);
                if(On){const float W=float(Measure(Heights[I],3,8.5f).X);Fill({float(R.GetCenter().X)-W*.5f,R.Top+19*Pt},{W,2*Pt},DkViolet,1);}
            }
            const float Frac=B->bCombatPowerCharging?B->CombatPowerOrAccuracy:B->RequestedAttackPower;
            const float W=260*Pt,X=float(View.X-W)*.5f,Y=First.Top-16*Pt;
            Fill({X,Y},{W,3*Pt},DkTrack);
            Fill({X,Y},{W*FMath::Clamp(Frac,0.f,1.f),3*Pt},DkAmber,1);
        }
        // Jump charge: a gold line just above the bar while Space is held.
        if(PC && PC->IsChargingJump())
        {
            const float W=Last.Right-First.Left;
            Fill({First.Left,First.Top-9*Pt},{W,3*Pt},DkTrack);
            Fill({First.Left,First.Top-9*Pt},{W*FMath::Max(.02f,PC->GetJumpChargeFraction()),3*Pt},DkGold,1);
        }
        // Context prompt at peace: what the Use key does to your selection ("R  Talk to Greeter").
        if(Peace && Selected.Guid && Selected.Guid!=Client->GetPlayerGuid() && !Selected.Name.IsEmpty() && BuffQueue.IsEmpty())
        {
            const FString Use=UseLabel();
            const FString Verb=Use==TEXT("Talk")?TEXT("Talk to"):Use==TEXT("Trade")?TEXT("Trade with"):Use==TEXT("Shop")?TEXT("Shop with"):Use==TEXT("Attune")?TEXT("Attune to"):Use;
            DesktopPromptText=Verb+TEXT(" ")+Selected.Name;
            const FString Key=BindingLabel(EKeys::F);
            const FSlateRect P=DesktopPromptRect();
            const float KeyW=float(FMath::Max(26*Pt,Measure(Key,1,10).X+12*Pt)),TextW=float(FMath::Min(Measure(DesktopPromptText,2,19).X,P.GetSize().X-KeyW-14*Pt));
            const float X0=float(P.GetCenter().X)-(KeyW+12*Pt+TextW)*.5f,CY=float(P.GetCenter().Y);
            const bool H=Hovered("Prompt",-1);
            const FSlateRect KeyBox(X0,CY-13*Pt,X0+KeyW,CY+13*Pt);
            FillR(KeyBox,DkInk);Frame(KeyBox,H?DkViolet:DkWhite.CopyWithNewOpacity(.85f));
            Text({KeyBox.Left,KeyBox.Top},KeyBox.GetSize(),Key,1,10,DkWhite,1,false);
            Text({KeyBox.Right+12*Pt,CY-16*Pt},{TextW,32*Pt},DesktopPromptText,2,19,H?DkViolet:DkWhite);
            DesktopPromptHit=FSlateRect(X0-6*Pt,CY-18*Pt,KeyBox.Right+12*Pt+TextW+6*Pt,CY+18*Pt);
        }
        if(!BuffQueue.IsEmpty() || (BuffTotal>0 && FPlatformTime::Seconds()<NextBuffAt))
        {
            const FString Line=FString::Printf(TEXT("Buffing %d of %d · move to stop"),BuffTotal-BuffQueue.Num(),BuffTotal);
            const float W=float(Measure(Line,3,8.5f).X),CX=float(View.X)*.5f,Y=First.Top-46*Pt;
            Text({CX-W*.5f-4*Pt,Y},{W+8*Pt,16*Pt},Line,3,8.5f,DkGold,1);
            Fill({CX-W*.5f-60*Pt,Y+8*Pt},{44*Pt,1*Pt},DkGoldLine);Fill({CX+W*.5f+16*Pt,Y+8*Pt},{44*Pt,1*Pt},DkGoldLine);
        }
    }
    // ---- The name of what the pointer is over in the world, on a plate beside the pointer,
    // kept clear of the HUD blocks (the retail tooltip is not used in this interface).
    if(PC && DesktopHoverName.IsNone() && Panel.IsNone() && DesktopHover.X>=0)
    {
        const FString Name=PC->GetWorldHoverName();
        if(!Name.IsEmpty())
        {
            const FVector2D Size=Measure(Name,2,16)+FVector2D(4*Pt,2*Pt);
            FVector2D P=DesktopHover+FVector2D(16*Pt,20*Pt);
            P.X=FMath::Min(P.X,View.X-Size.X-12*Pt);if(P.Y+Size.Y>View.Y-12*Pt)P.Y=DesktopHover.Y-Size.Y-12*Pt;
            for(const FSlateRect& Avoid:{DesktopVitalsRect(),DesktopTargetRect(),FSlateRect(DesktopRadarCenter()-FVector2D(DkRadar,DkRadar),DesktopRadarCenter()+FVector2D(DkRadar,DkRadar)+FVector2D(0,30*Pt))})
                if(FSlateRect::DoRectanglesIntersect(FSlateRect(P.X,P.Y,P.X+Size.X,P.Y+Size.Y),Avoid))P.Y=Avoid.Bottom+10*Pt;
            Text(P,Size,Name,2,16,DkWhite,0);
        }
    }
    // ---- Help tag after 0.6 s over a HUD element (Apple: verb first, with the shortcut)
    if(!DesktopHoverName.IsNone() && FPlatformTime::Seconds()-DesktopHoverSince>.6 && DesktopPressName.IsNone() && !bMenuOpen)
    {
        FString Name,SlotText;DesktopHoverName.ToString().Split(TEXT("#"),&Name,&SlotText);
        const FString Help=DesktopHelp(FName(*Name),FCString::Atoi(*SlotText));
        if(!Help.IsEmpty())
        {
            const FVector2D Size=Measure(Help,0,11)+FVector2D(30*Pt,12*Pt);
            FVector2D P=DesktopHover+FVector2D(12*Pt,18*Pt);
            P.X=FMath::Min(P.X,View.X-Size.X-6*Pt);if(P.Y+Size.Y>View.Y-6*Pt)P.Y=DesktopHover.Y-Size.Y-10*Pt;
            // Never over the numbers it describes: below the vitals and buffs block instead.
            const FSlateRect Vit=DesktopVitalsRect();
            if(FSlateRect::DoRectanglesIntersect(FSlateRect(P.X,P.Y,P.X+Size.X,P.Y+Size.Y),Vit))P=FVector2D(Vit.Left,Vit.Bottom+(BuffStrip().IsEmpty()?8*Pt:56*Pt));
            const FSlateRect R(P.X,P.Y,P.X+Size.X,P.Y+Size.Y);
            Lift=6;
            FillR(R,FLinearColor(FColor(0x07,0x09,0x0F)),0);Frame(R,DkGoldLine);
            Text(P+FVector2D(12*Pt,0),{Size.X-18*Pt,Size.Y},Help,0,11,DkWhite,0,false);
        }
    }
    return Layer+12;
}
