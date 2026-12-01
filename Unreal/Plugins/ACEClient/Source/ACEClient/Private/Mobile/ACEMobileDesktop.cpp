// Mac interface: the iPhone kit's pages with a keyboard, a mouse and windows.
// Design: Docs/macOS/DESIGN.md. The touch HUD (ACEMobilePresentation.cpp) stays for iPhone;
// everything here runs only when ACEMobile::IsDesktopUI() is true.
//
// Layout is in kit units (1.6 per point at the Medium interface size; see
// ACEMobile::DesktopLogicalSize). HUD groups are anchored to the screen edges at a
// constant size and the centre stays clear, as Apple's game guidelines ask.
#include "Mobile/ACEMobileWidget.h"
#include "Mobile/ACEMobileKit.h"
#include "Mobile/ACEMobileSafeArea.h"
#include "ACEPlayerController.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACESession.h"
#include "ACEInputBindings.h"
#include "ACERetailChat.h"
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

namespace K=ACEMobileKit;

namespace
{
constexpr float DkMargin=24.f;        // HUD inset from the screen edges (15 pt)
constexpr float DkSlot=68.f,DkGap=6.f; // action bar slots (42 pt, above the 28 pt click target)
constexpr float DkRadar=118.f;
constexpr float DkTool=56.f,DkToolPitch=60.f;
const FLinearColor DkGlass(FColor(0x1E,0x1E,0x1E,0xC8)),DkEdge(1,1,1,.12f),DkWhite(.95f,.95f,.95f),DkMuted(.72f,.72f,.73f);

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
    P->SetToolTipText(FText::FromString(K::KeyGlyphs(TEXT("Shows or hides the sidebar  ⌃⌘S"))));
    return P;
}
}

// ---------------------------------------------------------------- geometry

TArray<FName> UACEMobileWidget::DesktopToolbar()const
{
    TArray<FName> Out={"Inventory","Character","Spellbook","Buffs","Fellowship"};
    if(auto* Host=GetGameInstance()?GetGameInstance()->GetSubsystem<UACEPluginSubsystem>():nullptr)if(!Host->Plugins.IsEmpty())Out.Add("Plugins");
    Out.Add("Options");
    return Out;
}
FVector2D UACEMobileWidget::DesktopRadarCenter()const{return FVector2D(ViewSize.X-DkMargin-DkRadar,DkMargin+DkRadar);}
float UACEMobileWidget::DesktopRadarRadius()const{return DkRadar;}
FSlateRect UACEMobileWidget::DesktopToolRect(int32 Index)const
{
    const int32 N=DesktopToolbar().Num();
    const float Right=float(ViewSize.X)-DkMargin,Left=Right-(N*DkToolPitch+8),Top=DkMargin+DkRadar*2+16;
    const float X=Left+4+DkToolPitch*Index+(DkToolPitch-DkTool)*.5f;
    return FSlateRect(X,Top+4,X+DkTool,Top+4+DkTool);
}
FSlateRect UACEMobileWidget::DesktopVitalsRect()const{return FSlateRect(DkMargin,DkMargin,DkMargin+460,DkMargin+140);}
FSlateRect UACEMobileWidget::DesktopTargetRect()const
{
    // Centred, but never under the vitals or the radar in a small window.
    const float Left=FMath::Max((float(ViewSize.X)-620.f)*.5f,DesktopVitalsRect().Right+16);
    const float Right=FMath::Min(Left+620.f,DesktopRadarCenter().X-DesktopRadarRadius()-16);
    return FSlateRect(Left,DkMargin,FMath::Max(Left+240,Right),DkMargin+84);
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
    const FSlateRect First=DesktopSlotRect(0);
    return FSlateRect(First.Left-18-DkSlot,First.Top,First.Left-18,First.Bottom);
}
FSlateRect UACEMobileWidget::DesktopAttackRect()const
{
    const FSlateRect Last=DesktopSlotRect(DesktopSlotCount()-1);
    return FSlateRect(Last.Right+18,Last.Top,Last.Right+18+DkSlot,Last.Bottom);
}
FSlateRect UACEMobileWidget::DesktopHeightRect(int32 Index)const
{
    // High, Medium, Low stacked beside Attack.
    const FSlateRect A=DesktopAttackRect();
    const float H=(DkSlot-4)/3.f;
    return FSlateRect(A.Right+6,A.Top+Index*(H+2),A.Right+6+52,A.Top+Index*(H+2)+H);
}
FSlateRect UACEMobileWidget::DesktopBuffRect(int32 Index)const
{
    const FSlateRect V=DesktopVitalsRect();
    const float X=V.Left+Index*46;
    return FSlateRect(X,V.Bottom+10,X+40,V.Bottom+50);
}
FSlateRect UACEMobileWidget::DesktopChatRect()const
{
    // Docked bottom left, clear of the widest action bar (magic: 12 slots + stance).
    const float BarW=12*(DkSlot+DkGap)-DkGap,StanceLeft=(float(ViewSize.X)-BarW)*.5f-18-DkSlot;
    const float Room=StanceLeft-DkMargin-24;
    const float W=FMath::Clamp(Room,440.f,660.f);
    const float Bottom=Room>=440?float(ViewSize.Y)-DkMargin:float(ViewSize.Y)-DkMargin-DkSlot-28;
    // Below the vitals and the buff row (with their time labels) in short windows.
    const float H=FMath::Min(400.f,Bottom-(DesktopVitalsRect().Bottom+80)-16);
    return FSlateRect(DkMargin,Bottom-H,DkMargin+W,Bottom);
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
    for(int32 I=0;I<Tools.Num();++I)if(DesktopToolRect(I).ContainsPoint(P)){Slot=I;return "Tool";}
    if(Client->GetSelectedObject().Guid)
    {
        const FSlateRect T=DesktopTargetRect();
        if(T.ContainsPoint(P))
        {
            if(P.X<T.Left+56)return "TargetPrev";
            if(P.X>T.Right-56)return "TargetNext";
            return "Target";
        }
    }
    if(FVector2D::Distance(P,DesktopRadarCenter())<=DesktopRadarRadius())return "Radar";
    for(int32 I=0;I<DesktopSlotCount();++I)if(DesktopSlotRect(I).ContainsPoint(P)){Slot=I;return "Slot";}
    if(DesktopStanceRect().ContainsPoint(P))return "Stance";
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
        if(FSlateRect(V.Right+10,V.Top,V.Right+110,V.Top+48).ContainsPoint(P))return "Heal";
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
        static const FName Numbered[]={"Inventory","Character","Spellbook","Buffs","Fellowship"};
        const FKey Digits[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five};
        for(int32 I=0;I<5;++I)if(Key==Digits[I]){if(Panel==Numbered[I])ClosePanel();else OpenPanel(Numbered[I]);return true;}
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
        {ACEInputBindings::Action(TEXT("Allegiance")),"Allegiance",-1}};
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
    AddGroup(TEXT("World"),{{"Loot",TEXT("Loot"),0x06004CF7,C::Brown()},{"Vendor",TEXT("Vendor"),0x0600111F,C::Warning()},
        {"Trade",TEXT("Trade"),0x0600111F,C::Success()},{"Salvage",TEXT("Salvage"),0x06001122,C::Gray()}});
    AddGroup(TEXT("People"),{{"Fellowship",TEXT("Fellowship"),0x06004C3B,C::Pink()},{"Allegiance",TEXT("Allegiance"),0x060002C7,C::Purple()}});
    TArray<FItem> Tools={{"Quick",TEXT("Travel and emotes"),0x060002C6,C::Teal()},{"Search",TEXT("Search"),0x06001127,C::Blue()},{"Cheats",TEXT("Cheats"),0x060002C5,C::Purple()}};
    if(DesktopToolbar().Contains("Plugins"))Tools.Add({"Plugins",TEXT("Plugins"),0x0600111C,C::Teal()});
    Groups.Emplace(FString(TEXT("Tools")),Tools);
    AddGroup(TEXT("Settings"),{{"Options",TEXT("Options"),0x06001122,C::Gray()},{"Interface",TEXT("Interface"),0x0600111C,C::Blue()},
        {"Video",TEXT("Video"),0x06001127,C::Blue()},{"Combat settings",TEXT("Combat"),0x06004CEE,C::Danger()},{"Shortcuts",TEXT("Keyboard shortcuts"),0x0600111C,C::Gray()}});
    auto List=SNew(SVerticalBox);
    for(const auto& G:Groups)
    {
        List->AddSlot().AutoHeight().Padding(14,14,8,4)[K::Text(G.Key,K::Font::Footnote(),K::Color::Tertiary())];
        for(const auto& It:G.Value)
        {
            const bool On=It.Page==Root;
            const FName Page=It.Page;
            auto Line=SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,10,0)
                    [SNew(SBox).WidthOverride(30).HeightOverride(30)[K::Material(K::Icon(DatIcon(It.Icon),22,false),8,FMargin(4),false,It.Tint)]]
                +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[K::Text(It.Label,K::Font::Body(),On?K::Color::Label():K::Color::Label())];
            auto Row=SNew(SBox).HeightOverride(48).VAlign(VAlign_Center).Padding(FMargin(10,0))[Line];
            TSharedRef<SWidget> Item=On
                ?StaticCastSharedRef<SWidget>(K::Material(Row,12,FMargin(0),false,K::Color::Accent().CopyWithNewOpacity(.32f)))
                :K::Pressable(Row,[this,Page](){PanelStack.Reset();Panel=NAME_None;OpenPanel(Page);},nullptr,12,false);
            List->AddSlot().AutoHeight().Padding(8,1)[Item];
        }
    }
    return SNew(SScrollBox).ScrollBarThickness(FVector2D(5,5))+SScrollBox::Slot().Padding(0,8,0,16)[List];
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
        NewScroll=SNew(SScrollBox).ScrollBarThickness(FVector2D(6,6))+SScrollBox::Slot().Padding(0,0,0,24)[Body];
        if(KeepOffset>0)NewScroll->SetScrollOffset(KeepOffset);
        Content=NewScroll.ToSharedRef();
    }
    SheetScroll=NewScroll;SheetScrollPage=Panel;SheetSlide.Reset();
    // Title bar: close dot, back, title and subtitle (left-aligned, as in macOS 26), accessory.
    auto Bar=SNew(SHorizontalBox);
    const bool Dialog=bModal || bAlert || bForm;
    if(!Dialog || bForm)Bar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,14,0)[K::CloseDot(OnClose)];
    if(!Dialog)Bar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,6,0)
        [SidebarToggle([this](){if(Settings){Settings->bSidebar=!Settings->bSidebar;Settings->SaveConfig();}BuildPanel();},Settings && Settings->bSidebar)];
    if(!Dialog && PanelStack.Num()>1)
    {
        FString Prev=PanelStack[PanelStack.Num()-2].ToString();
        if(Prev.StartsWith(TEXT("Plugin:")))Prev=TEXT("Plugins");
        Bar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,6,0)[K::ToolButton(TEXT("‹"),TEXT("Goes back to ")+Prev+TEXT("  ⌘["),[this](){Back();},40)];
    }
    auto Titles=SNew(SVerticalBox)+SVerticalBox::Slot().AutoHeight()[K::Text(Title,K::Font::Title(),K::Color::Label())];
    if(!Subtitle.IsEmpty())Titles->AddSlot().AutoHeight()[K::Text(Subtitle,K::Font::Footnote(),K::Color::Secondary())];
    Bar->AddSlot().FillWidth(1).VAlign(VAlign_Center).Padding(4,0,0,0)[Titles];
    if(Accessory)Bar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10,0,0,0)[Accessory.ToSharedRef()];
    auto Main=SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight().Padding(20,16,20,10)[SNew(SBox).MinDesiredHeight(44)[Bar]]
        +SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(1)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(K::Color::Separator())]]
        +SVerticalBox::Slot().FillHeight(1).Padding(20,12,16,0)[Content];
    if(Dialog)
    {
        // Modal tasks: glass plus a dimming layer (Apple, Materials). Esc cancels.
        Overlay->AddSlot()[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0,0,0,.35f))];
        const float W=bForm?820.f:bAlert?620.f:820.f;
        Overlay->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0,40)
            [SNew(SBox).WidthOverride(W).MaxDesiredHeight(float(View.Y)-80)[K::Material(Main,26,FMargin(0,0,0,16),true,K::Color::MaterialThick())]];
        PanelCloseAt=0;
        PanelHost->SetContent(SNew(SDPIScaler).DPIScale(Scale)[Overlay]);
        PanelHost->SetVisibility(EVisibility::Visible);
        return;
    }
    // Game window: anchored right, inset from the edges, above the action bar so the
    // bar stays usable. The world stays clickable around it; walking keeps working.
    const bool Sidebar=Settings && Settings->bSidebar;
    const float ContentW=bWide?960.f:700.f,SideW=Sidebar?300.f:0.f;
    const float W=FMath::Min(ContentW+SideW,float(View.X)-2*DkMargin);
    auto Frame=SNew(SHorizontalBox);
    if(Sidebar)
    {
        // Sidebar: regular glass, a shade lighter than the window, concentric with its corner.
        Frame->AddSlot().AutoWidth()[SNew(SBox).WidthOverride(SideW)[K::Material(DesktopSidebar(),18,FMargin(0),false,FLinearColor(1,1,1,.045f))]];
        Frame->AddSlot().AutoWidth().Padding(6,0,0,0)[SNullWidget::NullWidget];
    }
    Frame->AddSlot().FillWidth(1)[Main];
    Overlay->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Fill).Padding(0,DkMargin,DkMargin,DkMargin+DkSlot+24)
        [SNew(SBox).WidthOverride(W)[K::Material(Frame,26,FMargin(8),true,K::Color::MaterialThick())]];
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
            {TEXT("Spellbook"),Keys({EKeys::M},TEXT("⌘3"))},{TEXT("Buffs"),TEXT("⌘4")},{TEXT("Fellowship"),Keys({ACEInputBindings::Action(TEXT("Fellowship"))},TEXT("⌘5"))},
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
    auto Round=[&](FVector2D P,FVector2D S,FLinearColor Fill,float Radius,FLinearColor Border=FLinearColor::Transparent,float Thickness=0.f)
    {FSlateRoundedBoxBrush Brush(Fill,Radius*Scale,Border,Thickness*Scale);FSlateDrawElement::MakeBox(Out,Layer,Geo(P,S),&Brush,ESlateDrawEffect::None,Fill);};
    auto RoundR=[&](const FSlateRect& R,FLinearColor Fill,float Radius,FLinearColor Border=FLinearColor::Transparent,float Thickness=0.f){Round({R.Left,R.Top},R.GetSize(),Fill,Radius,Border,Thickness);};
    auto ImageInBox=[&](FVector2D P,FVector2D Size,UTexture2D* Texture,float Alpha=1.f)
    {
        if(!Texture)return;
        const FVector2D Native(Texture->GetSizeX(),Texture->GetSizeY());
        const auto R=ACEMobile::FitImage(Native,FSlateRect(P.X,P.Y,P.X+Size.X,P.Y+Size.Y));
        FSlateBrush Brush;Brush.SetResourceObject(Texture);Brush.ImageSize=Native;
        FSlateDrawElement::MakeBox(Out,Layer+1,Geo({R.Left,R.Top},R.GetSize()),&Brush,ESlateDrawEffect::None,FLinearColor(1,1,1,Alpha));
    };
    // HUD font sizes below are design sizes; x1.3 keeps the smallest HUD text above Apple's
    // 10 pt minimum (Slate size N draws N*4/3 units, and 1.6 units make a point).
    constexpr float DkFont=1.3f;
    auto Measure=[&](const FString& Value,float Font,bool Bold){return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Value,FCoreStyle::GetDefaultFontStyle(Bold?"Bold":"Regular",FMath::Max(1,FMath::RoundToInt(Font*DkFont*Scale))))/Scale;};
    // Text: 0 = left, 1 = centre, 2 = right; a drop shadow keeps HUD text readable on bright ground.
    auto Text=[&](FVector2D P,FVector2D Size,const FString& Value,float Font,FLinearColor Color,int32 Align=0,bool Bold=false,bool Shadow=false)
    {
        if(Value.IsEmpty())return;
        const auto FontInfo=FCoreStyle::GetDefaultFontStyle(Bold?"Bold":"Regular",FMath::Max(1,FMath::RoundToInt(Font*DkFont*Scale)));
        FString Display=K::KeyGlyphs(Value);FVector2D Extent=Measure(Display,Font,Bold);
        while(Extent.X>Size.X && Display.Len()>2){Display.LeftChopInline(Display.EndsWith(TEXT("…"))?2:1);Display+=TEXT("…");Extent=Measure(Display,Font,Bold);}
        const FVector2D Off(Align==1?(Size.X-Extent.X)*.5:Align==2?Size.X-Extent.X:0,(Size.Y-Extent.Y)*.5);
        if(Shadow)FSlateDrawElement::MakeText(Out,Layer+3,Geo(P+Off+FVector2D(1,1.5f),{1,1}),Display,FontInfo,ESlateDrawEffect::None,FLinearColor(0,0,0,.8f*Color.A));
        FSlateDrawElement::MakeText(Out,Layer+4,Geo(P+Off,{1,1}),Display,FontInfo,ESlateDrawEffect::None,Color);
    };
    auto Lines=[&](TArray<FVector2D> Points,FLinearColor Color,float Width=2.f)
    {for(auto& P:Points)P*=Scale;FSlateDrawElement::MakeLines(Out,Layer+2,G.ToPaintGeometry(),Points,ESlateDrawEffect::None,Color,true,Width*Scale);};
    auto Hovered=[&](FName Name,int32 Slot){return DesktopHoverName==FName(*FString::Printf(TEXT("%s#%d"),*Name.ToString(),Slot));};
    const auto* B=PC?PC->GetActionDeckBinder():nullptr;
    const FLinearColor Gold=K::Color::Accent();

    // ---- Vitals (top left)
    {
        const auto& V=Client->GetPlayerVitalsView();
        const FSlateRect R=DesktopVitalsRect();
        RoundR(R,DkGlass,20,DkEdge,.75f);
        FACEWorldObject Me;Client->GetWorldObject(Client->GetPlayerGuid(),Me);
        Text({R.Left+18,R.Top+10},{R.GetSize().X-36-110,30},Me.Name,16,DkWhite,0,true);
        Text({R.Right-18-110,R.Top+10},{110,30},FString::Printf(TEXT("Level %d"),V.Level),13,DkMuted,2);
        const int32 Cur[]={V.Health,V.Stamina,V.Mana},Max[]={V.MaxHealth,V.MaxStamina,V.MaxMana};
        const FLinearColor Colors[]={FLinearColor(FColor(0xE5,0x48,0x4D)),FLinearColor(FColor(0xF2,0xC1,0x4E)),FLinearColor(FColor(0x4C,0x9A,0xFF))};
        for(int32 I=0;I<3;++I)
        {
            const float Y=R.Top+48+I*27,W=R.GetSize().X-36,Frac=FMath::Clamp(float(Cur[I])/FMath::Max(1,Max[I]),0.f,1.f);
            Round({R.Left+18,Y},{W,20},FLinearColor(1,1,1,.12f),10);
            if(Frac>0)Round({R.Left+18,Y},{FMath::Max(20.f,W*Frac),20},Colors[I].CopyWithNewOpacity(.92f),10);
            Text({R.Left+28,Y},{W-20,20},FString::Printf(TEXT("%d / %d"),Cur[I],Max[I]),11,DkWhite,2,true,true);
        }
        if(auto* Dat=GetGameInstance()?GetGameInstance()->GetSubsystem<UACEDatSubsystem>():nullptr)
        {
            int64 Need=0;float Progress=0;
            if(Dat->TryGetXpToNextLevel(V.TotalExperience,V.Level,Need,&Progress))
            {
                Round({R.Left+18,R.Bottom-11},{R.GetSize().X-36,3},FLinearColor(1,1,1,.12f),1.5f);
                Round({R.Left+18,R.Bottom-11},{(R.GetSize().X-36)*FMath::Clamp(Progress,0.f,1.f),3},Gold,1.5f);
            }
        }
        if(IsLowHealth())
        {
            const float Pulse=.35f+.2f*FMath::Sin(float(FPlatformTime::Seconds())*6.f);
            const FLinearColor Red(.9f,.05f,.03f,Pulse);const float E=10;
            Round({0,0},{float(ViewSize.X),E},Red,0);Round({0,float(ViewSize.Y)-E},{float(ViewSize.X),E},Red,0);
            Round({0,0},{E,float(ViewSize.Y)},Red,0);Round({float(ViewSize.X)-E,0},{E,float(ViewSize.Y)},Red,0);
            const FSlateRect H(R.Right+10,R.Top,R.Right+110,R.Top+48);
            RoundR(H,FLinearColor(.55f,.07f,.05f,Hovered("Heal",-1)?1.f:.9f),24,FLinearColor(1,.5f,.4f),1.2f);
            Text({H.Left,H.Top},H.GetSize(),TEXT("Heal"),14,DkWhite,1,true);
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
            RoundR(R,FLinearColor(0,0,0,.5f),9,Left<60?K::Color::Warning():Hovered("Buff",I)?Gold:DkEdge,Left<60?1.5f:.75f);
            if(const auto* Icon=SpellIcons.FindRef(Strip[I].Key).Get())ImageInBox({R.Left+3,R.Top+3},{34,34},const_cast<UTexture2D*>(Icon),Pulse);
            Text({R.Left-4,R.Bottom+1},{48,18},TimeLeft(Left),10,Left<60?K::Color::Warning():DkWhite,1,false,true);
        }
    }
    // ---- Target (top centre)
    const auto Selected=Client->GetSelectedObject();
    if(Selected.Guid && !Selected.Name.IsEmpty())
    {
        const FSlateRect R=DesktopTargetRect();
        const double Now=FPlatformTime::Seconds();
        if(AnimTargetGuid!=Selected.Guid){AnimTargetGuid=Selected.Guid;AnimTargetAt=Now;}
        const float T=FMath::Clamp(float(Now-AnimTargetAt)/.18f,0.f,1.f),Ease=1-FMath::Pow(1-T,3);
        const float Alpha=.3f+.7f*Ease,Slide=(1-Ease)*20*AnimTargetDir;
        RoundR(R,DkGlass,24,Hovered("Target",-1)?Gold.CopyWithNewOpacity(.6f):DkEdge,.75f);
        const float X0=R.Left+56+Slide,W=R.GetSize().X-112;
        Text({X0,R.Top+10},{W,30},Selected.Name,16,DkWhite.CopyWithNewOpacity(Alpha),1,true);
        if(Selected.bShowHealth)
        {
            Round({X0+10,R.Bottom-28},{W-20,12},FLinearColor(1,1,1,.14f*Alpha),6);
            Round({X0+10,R.Bottom-28},{(W-20)*FMath::Clamp(Selected.HealthFraction,0.f,1.f),12},FLinearColor(FColor(0xFF,0x45,0x3A)).CopyWithNewOpacity(Alpha),6);
        }
        else Text({X0,R.Bottom-34},{W,20},TEXT("Click for details · right-click for actions"),11,DkMuted.CopyWithNewOpacity(Alpha),1);
        for(int32 Side:{-1,1})
        {
            const bool H=Hovered(Side<0?"TargetPrev":"TargetNext",-1);
            const float CX=Side<0?R.Left+30:R.Right-30,CY=R.GetCenter().Y;
            if(H)Round({CX-20,CY-20},{40,40},FLinearColor(1,1,1,.10f),20);
            Lines({FVector2D(CX-Side*5.f,CY-9),FVector2D(CX+Side*5.f,CY),FVector2D(CX-Side*5.f,CY+9)},H?Gold:DkMuted,2.2f);
        }
    }
    // ---- Radar (top right), retail colours and ranges
    {
        const FVector2D RC=DesktopRadarCenter();const float RR=DesktopRadarRadius();
        Round(RC-FVector2D(RR,RR),{RR*2,RR*2},DkGlass.CopyWithNewOpacity(.6f),RR,DkEdge,.75f);
        Lines({RC-FVector2D(0,RR-6),RC+FVector2D(0,RR-6)},FLinearColor(1,1,1,.12f),1);
        Lines({RC-FVector2D(RR-6,0),RC+FVector2D(RR-6,0)},FLinearColor(1,1,1,.12f),1);
        RadarBlips.Reset();
        FACEPosition Me;
        if(PC && !PC->TryGetLocallyPredictedPosition(Me))Me=Client->GetPlayerPosition();
        if(auto Session=Client->GetSession(); Session && Me.CellId)
        {
            const uint32 MyCell=uint32(Me.CellId);
            const double Range=ACERadarVisuals::RangeAc(MyCell);
            const double MX=((MyCell>>24)&0xFF)*192.0+Me.Location.X,MY=((MyCell>>16)&0xFF)*192.0+Me.Location.Y;
            const FVector Fwd=Me.GetAceForwardInAcSpace();const double SinH=Fwd.X,CosH=Fwd.Y;
            // North marker on the rim.
            {
                const FVector2D N=RC+FVector2D(-SinH,-CosH)*(RR-14);
                Text(N-FVector2D(10,10),{20,20},TEXT("N"),10,Gold,1,true);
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
                const FVector2D P=RC+FVector2D(RelX,-RelY)*((RR-8)/Range);
                FLinearColor Color=UACEUIGameplayBinder::ColorFromRadarBlip(UACEUIGameplayBinder::ResolveRadarColor(O));
                if(FMath::Abs(O.Position.Location.Z-Me.Location.Z)>=5)Color=Color*.65f;
                Color.A=1;
                Round(P-FVector2D(4.5f,4.5f),{9,9},Color,4.5f);
                if(O.Guid==Selected.Guid)Round(P-FVector2D(9,9),{18,18},FLinearColor::Transparent,9,DkWhite,1.5f);
                RadarBlips.Add({O.Guid,P});
            }
        }
        Lines({RC+FVector2D(-6,6),RC+FVector2D(0,-8),RC+FVector2D(6,6)},FLinearColor(0,1,0),2);
    }
    // ---- Toolbar: one glass capsule of borderless buttons (Apple: toolbar items share glass)
    {
        const auto Tools=DesktopToolbar();
        const FSlateRect First=DesktopToolRect(0),Last=DesktopToolRect(Tools.Num()-1);
        Round({First.Left-6,First.Top-4},{Last.Right-First.Left+12,DkTool+8},DkGlass,(DkTool+8)*.5f,DkEdge,.75f);
        const FName Root=PanelStack.IsEmpty()?Panel:PanelStack[0];
        for(int32 I=0;I<Tools.Num();++I)
        {
            const FSlateRect R=DesktopToolRect(I);
            const bool On=Tools[I]==Root;
            if(On)RoundR(R,Gold.CopyWithNewOpacity(.28f),DkTool*.5f);
            else if(Hovered("Tool",I))RoundR(R,FLinearColor(1,1,1,.10f),DkTool*.5f);
            if(Tools[I]=="Options")
            {
                // Gear: a ring with spokes.
                const FVector2D C=R.GetCenter();
                Round(C-FVector2D(9,9),{18,18},FLinearColor::Transparent,9,DkWhite,2.f);
                for(int32 S=0;S<8;++S){const float A=S*PI/4;Lines({C+FVector2D(FMath::Cos(A),FMath::Sin(A))*10,C+FVector2D(FMath::Cos(A),FMath::Sin(A))*14},DkWhite,2.5f);}
            }
            else if(Tools[I]=="Plugins")
            {for(int32 X=0;X<2;++X)for(int32 Y=0;Y<2;++Y)Round({R.Left+17+12*X,R.Top+17+12*Y},{10,10},FLinearColor::Transparent,3,DkWhite,1.5f);}
            else if(const auto* V=ActionVisuals.Find(Tools[I]))ImageInBox({R.Left+10,R.Top+10},{DkTool-20,DkTool-20},V->Icon);
        }
    }
    // ---- Action bar (bottom centre): shortcut bar, or the spell tab in magic mode
    {
        const bool Magic=B && B->CombatMode==8;
        const int32 N=DesktopSlotCount();
        const FSlateRect First=DesktopSlotRect(0),Last=DesktopSlotRect(N-1);
        Round({First.Left-10,First.Top-10},{Last.Right-First.Left+20,DkSlot+20},DkGlass,22,DkEdge,.75f);
        if(Magic)Text({First.Left,First.Top-46},{400,26},FString::Printf(TEXT("Spell tab %d"),Client->GetActiveSpellBar()+1),12,DkWhite,0,true,true);
        for(int32 I=0;I<N;++I)
        {
            const FSlateRect R=DesktopSlotRect(I);
            const FName Name=SlotAction(Magic,I);
            const auto* V=ActionVisuals.Find(Name);
            const bool Chosen=Magic && V && V->SpellId && V->SpellId==SelectedSpell;
            const bool H=Hovered("Slot",I),Down=DesktopPressName=="Slot" && DesktopPressSlot==I;
            RoundR(R,Down?FLinearColor(1,1,1,.04f):FLinearColor(0,0,0,.35f),12,Chosen?Gold:H?FLinearColor(1,1,1,.45f):DkEdge,Chosen?2.f:.75f);
            if(V && V->Available)
            {
                ImageInBox({R.Left+6,R.Top+6},{DkSlot-12,DkSlot-12},V->Background);
                ImageInBox({R.Left+6,R.Top+6},{DkSlot-12,DkSlot-12},V->Icon);
                if(!V->Badge.IsEmpty())Text({R.Left+4,R.Bottom-22},{DkSlot-8,18},V->Badge,10,DkWhite,2,true,true);
            }
            if(H)RoundR(R,FLinearColor(1,1,1,.08f),12);
            Text({R.Left+6,R.Top+3},{DkSlot-12,18},DesktopSlotKey(I),10,DkMuted,0,true,true);
        }
        // Stance (War / Peace) on the left.
        {
            const FSlateRect S=DesktopStanceRect();
            const bool H=Hovered("Stance",-1),War=B && B->CombatMode!=1;
            RoundR(S,War?FLinearColor(.35f,.07f,.05f,.85f):DkGlass,DkSlot*.5f,H?Gold:DkEdge,H?1.5f:.75f);
            if(const auto* V=ActionVisuals.Find("Combat"))ImageInBox({S.Left+14,S.Top+8},{DkSlot-28,DkSlot-34},V->Icon);
            Text({S.Left,S.Bottom-24},{DkSlot,18},War?TEXT("Peace"):TEXT("War"),10,DkWhite,1,true,true);
        }
        // Melee / missile: Attack (hold to build power) and the attack height.
        if(B && (B->CombatMode==2 || B->CombatMode==4))
        {
            const FSlateRect A=DesktopAttackRect();
            const bool H=Hovered("Attack",-1);
            RoundR(A,FLinearColor(.40f,.08f,.05f,.9f),DkSlot*.5f,H?Gold:FLinearColor(1,.5f,.4f,.7f),1.2f);
            if(const auto* V=ActionVisuals.Find("Attack"))ImageInBox({A.Left+14,A.Top+8},{DkSlot-28,DkSlot-34},V->Icon);
            Text({A.Left,A.Bottom-24},{DkSlot,18},TEXT("Attack"),10,DkWhite,1,true,true);
            static const TCHAR* Heights[]={TEXT("High"),TEXT("Mid"),TEXT("Low")};
            for(int32 I=0;I<3;++I)
            {
                const FSlateRect R=DesktopHeightRect(I);const bool On=B->CombatAttackHeight==uint32(I+1);
                RoundR(R,On?Gold.CopyWithNewOpacity(.85f):Hovered("Height",I)?FLinearColor(1,1,1,.16f):DkGlass,6);
                Text({R.Left,R.Top},R.GetSize(),Heights[I],10,On?K::Color::OnAccent():DkWhite,1,true);
            }
            // Power / accuracy above the bar (retail slider; charges while Attack is held).
            const float Frac=B->bCombatPowerCharging?B->CombatPowerOrAccuracy:B->RequestedAttackPower;
            const float W=Last.Right-First.Left;
            Round({First.Left,First.Top-26},{W,6},FLinearColor(1,1,1,.14f),3);
            Round({First.Left,First.Top-26},{W*FMath::Clamp(Frac,0.f,1.f),6},FLinearColor(1,.72f,.2f),3);
        }
        // Jump charge: a gold line above the bar while Space is held.
        if(PC && PC->IsChargingJump())
        {
            const float W=Last.Right-First.Left;
            Round({First.Left,First.Top-36},{W,5},FLinearColor(1,1,1,.12f),2.5f);
            Round({First.Left,First.Top-36},{W*FMath::Max(.02f,PC->GetJumpChargeFraction()),5},Gold,2.5f);
        }
        if(!BuffQueue.IsEmpty() || (BuffTotal>0 && FPlatformTime::Seconds()<NextBuffAt))
        {
            const float W=420;const FVector2D P0((ViewSize.X-W)/2,First.Top-96);
            Round(P0,{W,36},DkGlass,18,Gold,1);
            Text(P0,{W,36},FString::Printf(TEXT("Buffing %d of %d — move to stop"),BuffTotal-BuffQueue.Num(),BuffTotal),12,DkWhite,1);
        }
    }
    // ---- Help tag after 0.6 s over a HUD element (Apple: verb first, with the shortcut)
    if(!DesktopHoverName.IsNone() && FPlatformTime::Seconds()-DesktopHoverSince>.6 && DesktopPressName.IsNone() && !bMenuOpen)
    {
        FString Name,SlotText;DesktopHoverName.ToString().Split(TEXT("#"),&Name,&SlotText);
        const FString Help=K::KeyGlyphs(DesktopHelp(FName(*Name),FCString::Atoi(*SlotText)));
        if(!Help.IsEmpty())
        {
            const FVector2D Size=Measure(Help,12,false)+FVector2D(24,14);
            FVector2D P=DesktopHover+FVector2D(16,24);
            P.X=FMath::Min(P.X,ViewSize.X-Size.X-8);if(P.Y+Size.Y>ViewSize.Y-8)P.Y=DesktopHover.Y-Size.Y-12;
            Round(P,Size,FLinearColor(FColor(0x2A,0x2A,0x2C,0xF5)),10,DkEdge,.75f);
            Text(P+FVector2D(12,0),{Size.X-24,Size.Y},Help,12,DkWhite);
        }
    }
    return Layer+5;
}
