// iPhone touch HUD, Phase 7: hotkey slots and sets, command search, chat helpers.
// Docs: Unreal/Docs/IOS_PORT_REVIEW.md; design: Docs/iOS/DESIGN.md ("Rare functions").
#include "Mobile/ACEMobileWidget.h"
#include "ACEPlayerController.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACESession.h"
#include "ACEOpcodes.h"
#include "ACERetailCommandHelp.h"
#include "UI/ACEUIGameplayBinder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"

namespace
{
const FLinearColor HkGold(.78f,.60f,.27f),HkInk(.018f,.025f,.037f),HkText(.96f,.93f,.85f),HkMuted(.65f,.74f,.79f);
TSharedRef<STextBlock> HkLabel(const FString& Value,int32 Size=20,FLinearColor Color=HkText)
{return SNew(STextBlock).Text(FText::FromString(Value)).Font(FCoreStyle::GetDefaultFontStyle("Regular",Size)).ColorAndOpacity(Color).AutoWrapText(true);}
TSharedRef<SWidget> HkButton(const FString& Label,TFunction<void()> Click,bool Active=false,int32 Font=18)
{
    static const FButtonStyle Normal=FButtonStyle().SetNormal(FSlateRoundedBoxBrush(HkInk,8,HkGold,1.5f))
        .SetHovered(FSlateRoundedBoxBrush(HkInk,8,HkGold,1.5f)).SetPressed(FSlateRoundedBoxBrush(FLinearColor(.08f,.18f,.18f),8,HkText,2));
    static const FButtonStyle Selected=FButtonStyle().SetNormal(FSlateRoundedBoxBrush(FLinearColor(.07f,.20f,.20f),8,HkText,2))
        .SetHovered(FSlateRoundedBoxBrush(FLinearColor(.07f,.20f,.20f),8,HkText,2)).SetPressed(FSlateRoundedBoxBrush(FLinearColor(.08f,.18f,.18f),8,HkText,2));
    return SNew(SBox).MinDesiredHeight(52)[SNew(SButton).ButtonStyle(Active?&Selected:&Normal).IsFocusable(false)
        .TouchMethod(EButtonTouchMethod::PreciseTap).ContentPadding(FMargin(12,8)).HAlign(HAlign_Center).VAlign(VAlign_Center)
        .OnClicked_Lambda([Click=MoveTemp(Click)](){Click();return FReply::Handled();})
        [SNew(STextBlock).Text(FText::FromString(Label)).Font(FCoreStyle::GetDefaultFontStyle("Regular",Font)).ColorAndOpacity(HkText).OverflowPolicy(ETextOverflowPolicy::Ellipsis)]];
}
struct FTravel {const TCHAR* Label;const TCHAR* Command;};
const FTravel Travel[]={
    {TEXT("Lifestone recall"),TEXT("/ls")},{TEXT("Marketplace recall"),TEXT("/mp")},{TEXT("House recall"),TEXT("/hr")},
    {TEXT("Mansion recall"),TEXT("/hom")},{TEXT("Allegiance hometown"),TEXT("/ah")},
    {TEXT("Wave"),TEXT("*wave*")},{TEXT("Bow"),TEXT("*bow*")},{TEXT("Cheer"),TEXT("*cheer*")},{TEXT("Laugh"),TEXT("*laugh*")},
    {TEXT("Point"),TEXT("*point*")},{TEXT("Shrug"),TEXT("*shrug*")},{TEXT("Clap"),TEXT("*clap*")},{TEXT("Kneel"),TEXT("*kneel*")}};
const TCHAR* const HotkeyPanels[]={TEXT("Inventory"),TEXT("Equipment"),TEXT("Buffs"),TEXT("Spellbook"),TEXT("Hotbars"),TEXT("Character"),TEXT("Fellowship"),
    TEXT("Allegiance"),TEXT("Salvage"),TEXT("Quick"),TEXT("Search"),TEXT("Cheats"),TEXT("Options"),TEXT("Video"),TEXT("Touch settings"),TEXT("Combat settings"),TEXT("Map")};
const TCHAR* const HotkeyActions[]={TEXT("Attack"),TEXT("Cast"),TEXT("Use"),TEXT("Pick up"),TEXT("Inspect"),TEXT("Next target"),TEXT("Previous target"),
    TEXT("Self"),TEXT("Combat"),TEXT("Height"),TEXT("Heal"),TEXT("Spell wheel"),TEXT("Walk"),TEXT("Cancel")};
}

// ---------------------------------------------------------------- hotkeys

void UACEMobileWidget::RunChatCommand(const FString& Command)
{
    auto* B=PC?PC->GetActionDeckBinder():nullptr;
    if(!B || Command.IsEmpty())return;
    if(Command.StartsWith(TEXT("*")))B->TrySendChatFromEntry(&Command); // emote pose
    else if(!B->DispatchActionDeckCommand(Command))B->TrySendChatFromEntry(&Command);
}
FString UACEMobileWidget::HotkeyLabel(const FString& Binding)const
{
    FString Kind,Value;
    if(!Binding.Split(TEXT(":"),&Kind,&Value))return FString();
    if(Kind==TEXT("Spell"))
    {
        FString Name;uint32 Icon=0;
        if(auto* Dat=GetGameInstance()->GetSubsystem<UACEDatSubsystem>())Dat->TryGetSpellInfo(uint32(FCString::Atoi(*Value)),Name,Icon);
        return Name.IsEmpty()?TEXT("Spell"):Name;
    }
    if(Kind==TEXT("Item")){FACEWorldObject O;return Client && Client->GetWorldObject(FCString::Atoi(*Value),O)?O.Name:TEXT("Item");}
    if(Kind==TEXT("Cmd"))for(const auto& T:Travel)if(Value==T.Command)return T.Label;
    return Value;
}
void UACEMobileWidget::AssignHotkey(int32 Slot,const FString& Binding)
{
    if(!Settings || Slot<0 || Slot>=UACEMobileSettings::HotkeyCount)return;
    Settings->ActiveHotkeys().Slots[Slot]=Binding;Settings->SaveConfig();NextPresentationRefresh=0;
}
void UACEMobileWidget::RunHotkey(int32 Slot)
{
    if(!Settings || Slot<0 || Slot>=UACEMobileSettings::HotkeyCount)return;
    const FString Binding=Settings->ActiveHotkeys().Slots[Slot];
    FString Kind,Value;
    if(!Binding.Split(TEXT(":"),&Kind,&Value)){AssignSlot=Slot;OpenPanel("Assign hotkey");return;}
    if(Kind==TEXT("Action") && !Value.StartsWith(TEXT("Hotkey")))Action(FName(*Value));
    else if(Kind==TEXT("Spell"))CastSpell(FCString::Atoi(*Value));
    else if(Kind==TEXT("Panel"))OpenPanel(FName(*Value));
    else if(Kind==TEXT("Cmd"))RunChatCommand(Value);
    else if(Kind==TEXT("Item"))
    {
        FACEWorldObject O;auto* B=PC?PC->GetActionDeckBinder():nullptr;
        if(B && Client && Client->GetWorldObject(FCString::Atoi(*Value),O) && Client->IsOwnedInventoryItem(O))B->UseInventoryItem(O.Guid);
        else LocalLine(TEXT("That hotkey's item is no longer in your packs. Long-press the hotkey to reassign it."));
    }
}
void UACEMobileWidget::BuildAssignPage(TSharedRef<SVerticalBox> Body)
{
    if(!Settings || AssignSlot<0 || AssignSlot>=UACEMobileSettings::HotkeyCount){Body->AddSlot().AutoHeight()[HkLabel(TEXT("Long-press a hotkey to assign it."))];return;}
    const int32 Slot=AssignSlot;
    const FString Current=Settings->ActiveHotkeys().Slots[Slot];
    Body->AddSlot().AutoHeight().Padding(6)[HkLabel(FString::Printf(TEXT("Hotkey %d in set \"%s\": %s"),Slot+1,*Settings->ActiveHotkeys().Name,
        Current.IsEmpty()?TEXT("empty"):*HotkeyLabel(Current)),22)];
    // Sets: one set per activity; switching changes all five slots.
    auto Sets=SNew(SHorizontalBox);
    for(int32 I=0;I<Settings->HotkeySets.Num();++I)
        Sets->AddSlot().FillWidth(1).Padding(3)[HkButton(Settings->HotkeySets[I].Name,[this,I](){Settings->ActiveHotkeySet=I;Settings->SaveConfig();NextPresentationRefresh=0;BuildPanel();},I==Settings->ActiveHotkeySet)];
    Body->AddSlot().AutoHeight()[Sets];
    auto Section=[&](const FString& Title){Body->AddSlot().AutoHeight().Padding(6,14,6,4)[HkLabel(Title,20,HkMuted)];auto Grid=SNew(SWrapBox).UseAllottedSize(true);Body->AddSlot().AutoHeight()[Grid];return Grid;};
    auto Choice=[this,Slot](TSharedRef<SWrapBox> Grid,const FString& Label,const FString& Binding)
    {Grid->AddSlot().Padding(3)[SNew(SBox).WidthOverride(230)[HkButton(Label,[this,Slot,Binding](){AssignHotkey(Slot,Binding);ClosePanel();})]];};
    {auto G=Section(TEXT("Actions"));for(const TCHAR* A:HotkeyActions)Choice(G,A,FString(TEXT("Action:"))+A);}
    {auto G=Section(TEXT("Panels"));for(const TCHAR* P:HotkeyPanels)Choice(G,P,FString(TEXT("Panel:"))+P);}
    {auto G=Section(TEXT("Travel and emotes"));for(const auto& T:Travel)Choice(G,T.Label,FString(TEXT("Cmd:"))+T.Command);}
    if(Client)
    {
        auto G=Section(FString::Printf(TEXT("Spells in tab %d (change the tab in Buffs)"),Client->GetActiveSpellBar()+1));
        for(int32 Spell:Client->GetSpellBar(Client->GetActiveSpellBar()))if(Spell)Choice(G,HotkeyLabel(FString::Printf(TEXT("Spell:%d"),Spell)),FString::Printf(TEXT("Spell:%d"),Spell));
        auto Items=Section(TEXT("Items on your shortcut bar"));
        for(int32 I=0;I<18;++I)if(const int32 Guid=Client->GetShortcutObject(I))Choice(Items,HotkeyLabel(FString::Printf(TEXT("Item:%d"),Guid)),FString::Printf(TEXT("Item:%d"),Guid));
    }
    Body->AddSlot().AutoHeight().Padding(6,14,6,4)[HkLabel(TEXT("Chat command (for example /ls, @heal or *wave*)"),20,HkMuted)];
    auto Command=MakeShared<FString>();
    Body->AddSlot().AutoHeight().Padding(4)[SNew(SHorizontalBox)
        +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,6,0)[SNew(SBox).MinDesiredHeight(52)[SNew(SEditableTextBox).Font(FCoreStyle::GetDefaultFontStyle("Regular",20))
            .HintText(FText::FromString(TEXT("/command"))).OnTextChanged_Lambda([Command](const FText& T){*Command=T.ToString();})]]
        +SHorizontalBox::Slot().AutoWidth()[HkButton(TEXT("Assign"),[this,Slot,Command](){const FString C=Command->TrimStartAndEnd();if(!C.IsEmpty()){AssignHotkey(Slot,TEXT("Cmd:")+C);ClosePanel();}})]];
    Body->AddSlot().AutoHeight().Padding(4,14)[HkButton(TEXT("Clear this hotkey"),[this,Slot](){AssignHotkey(Slot,FString());ClosePanel();})];
}

// ---------------------------------------------------------------- search

void UACEMobileWidget::BuildSearchPage(TSharedRef<SVerticalBox> Body)
{
    Body->AddSlot().AutoHeight().Padding(4)[SNew(SBox).MinDesiredHeight(56)[SNew(SEditableTextBox).Font(FCoreStyle::GetDefaultFontStyle("Regular",22))
        .Text(FText::FromString(SearchQuery)).HintText(FText::FromString(TEXT("Search actions, panels, spells, commands (give, fellow, recall, wave...)")))
        .OnTextChanged_Lambda([this](const FText& T){SearchQuery=T.ToString();RefreshSearchResults();})]];
    Body->AddSlot().AutoHeight()[SAssignNew(SearchResults,SVerticalBox)];
    RefreshSearchResults();
}
void UACEMobileWidget::RefreshSearchResults()
{
    if(!SearchResults)return;
    SearchResults->ClearChildren();
    struct FEntry {FString Label,Detail;TFunction<void()> Run;};
    TArray<FEntry> All;
    auto* B=PC?PC->GetActionDeckBinder():nullptr;
    for(const TCHAR* P:HotkeyPanels)All.Add({FString(TEXT("Open "))+P,TEXT("Panel"),[this,P](){OpenPanel(FName(P));}});
    for(const TCHAR* A:HotkeyActions)All.Add({A,TEXT("Action"),[this,A](){ClosePanel();Action(FName(A));}});
    for(const auto& T:Travel)All.Add({T.Label,T.Command,[this,C=FString(T.Command)](){ClosePanel();RunChatCommand(C);}});
    All.Add({TEXT("Sit"),TEXT("Emote"),[this,B](){ClosePanel();if(B)B->PlayEmoteHotkey(ACEMotion::Sitting,true);}});
    All.Add({TEXT("Give an item"),TEXT("Inventory, then Give"),[this](){OpenPanel("Inventory");}});
    All.Add({TEXT("Create a fellowship / recruit"),TEXT("Fellowship panel"),[this](){OpenPanel("Fellowship");}});
    All.Add({TEXT("Raise skills and attributes"),TEXT("Character panel"),[this](){OpenPanel("Character");}});
    All.Add({TEXT("Edit hotkeys"),TEXT("Long-press a hotkey; or here for hotkey 1"),[this](){AssignSlot=0;OpenPanel("Assign hotkey");}});
    // Spells on any of the eight bars: cast by name.
    if(Client)
    {
        TSet<int32> Seen;
        for(int32 Bar=0;Bar<8;++Bar)for(int32 Spell:Client->GetSpellBar(Bar))if(Spell && !Seen.Contains(Spell))
        {Seen.Add(Spell);All.Add({TEXT("Cast ")+HotkeyLabel(FString::Printf(TEXT("Spell:%d"),Spell)),FString::Printf(TEXT("Spell bar %d"),Bar+1),[this,Spell](){ClosePanel();CastSpell(Spell);}});}
    }
    // Retail chat commands (help registry): open the text log with the command typed in.
    static const TSet<FString> Topics={TEXT("?"),TEXT("commands"),TEXT("allegiances"),TEXT("channels"),TEXT("chatting"),TEXT("death"),TEXT("status"),TEXT("text")};
    for(const auto& E:ACERetailCommandHelp::Entries)
    {
        TArray<FString> Names;FString(E.Names).ParseIntoArrayWS(Names);
        if(Names.IsEmpty() || Topics.Contains(Names[0]))continue;
        const FString Command=TEXT("/")+Names[0];
        All.Add({Command,E.Help,[this,Command](){ClosePanel();LogDraft=Command+TEXT(" ");bLogOpen=false;SetLogOpen(true);}});
    }
    const FString Query=SearchQuery.TrimStartAndEnd();
    int32 Shown=0;
    for(const auto& E:All)
    {
        if(!Query.IsEmpty() && !E.Label.Contains(Query) && !E.Detail.Contains(Query))continue;
        if(Query.IsEmpty() && !E.Detail.Equals(TEXT("Panel")) && !E.Detail.Equals(TEXT("Action")))continue;
        if(++Shown>40)break;
        SearchResults->AddSlot().AutoHeight().Padding(3)[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(330)[HkButton(E.Label,E.Run)]]
            +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(10,0)[HkLabel(E.Detail.Left(220),15,HkMuted)]];
    }
    if(Shown==0)SearchResults->AddSlot().AutoHeight().Padding(8)[HkLabel(TEXT("Nothing found. Try a shorter word."))];
}

// ---------------------------------------------------------------- chat tabs

bool UACEMobileWidget::LogTabMatches(int32 Tab,int32 Type)
{
    switch(Tab)
    {
    case 0: return true;
    case 4: return Type==ACEChatMessageType::Fellowship;
    case 5: return Type==ACEChatMessageType::Allegiance;
    default: return FeedGroup(Type)==Tab;
    }
}

// ---------------------------------------------------------------- item compare (Phase 6)

void UACEMobileWidget::AppraisalReceived(const FACEAppraisalInfo& Info)
{
    if(!Info.ObjectGuid)return;
    if(Appraisals.Num()>40)Appraisals.Reset();
    Appraisals.Add(Info.ObjectGuid,Info);
    if(Panel=="Compare")BuildPanel();
    else if(Panel=="Inventory" && Info.ObjectGuid==InvItem)RefreshInventoryCard();
}
void UACEMobileWidget::BuildComparePage(TSharedRef<SVerticalBox> Body)
{
    FACEWorldObject Item;
    if(!Client || !Client->GetWorldObject(CompareItem,Item)){Body->AddSlot().AutoHeight()[HkLabel(TEXT("That item is no longer available."))];return;}
    // The worn item in a slot this item can use.
    const int32 Me=Client->GetPlayerGuid();const FACEWorldObject* Worn=nullptr;
    if(Client->GetSession())for(const auto& Pair:Client->GetSession()->GetWorldObjects())
        if(Pair.Value.WielderId==Me && Pair.Value.CurrentWieldedLocation && (Pair.Value.CurrentWieldedLocation & Item.ValidLocations)){Worn=&Pair.Value;break;}
    auto Request=[this](int32 Guid){if(Guid && !Appraisals.Contains(Guid))Client->SendIdentifyObject(Guid);};
    Request(Item.Guid);if(Worn)Request(Worn->Guid);
    const FACEAppraisalInfo* A=Appraisals.Find(Item.Guid);const FACEAppraisalInfo* W=Worn?Appraisals.Find(Worn->Guid):nullptr;
    auto Row=[&](const FString& Label,const FString& New,const FString& Old,int32 Better)
    {
        // Better: +1 new is better, -1 worse, 0 same or unknown.
        const FLinearColor C=Better>0?FLinearColor(.45f,.95f,.5f):Better<0?FLinearColor(1,.45f,.4f):HkText;
        Body->AddSlot().AutoHeight().Padding(4,3)[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(1)[HkLabel(Label,20,HkMuted)]
            +SHorizontalBox::Slot().FillWidth(1)[HkLabel(New,20,C)]
            +SHorizontalBox::Slot().FillWidth(1)[HkLabel(Old,20)]];
    };
    Row(TEXT(""),TEXT("This item"),Worn?TEXT("Worn now"):TEXT("Nothing worn"),0);
    Row(TEXT("Name"),Item.Name,Worn?Worn->Name:TEXT("-"),0);
    if(!A || (Worn && !W)){Body->AddSlot().AutoHeight().Padding(8)[HkLabel(TEXT("Waiting for the server's appraisal..."))];return;}
    auto Int=[](const FACEAppraisalInfo* I,uint32 Key,bool& Has){const int32* V=I?I->IntProperties.Find(Key):nullptr;Has=V!=nullptr;return V?*V:0;};
    auto Float=[](const FACEAppraisalInfo* I,uint32 Key,bool& Has){const double* V=I?I->FloatProperties.Find(Key):nullptr;Has=V!=nullptr;return V?*V:0.0;};
    auto IntRow=[&](const TCHAR* Label,uint32 Key,bool HigherBetter)
    {
        bool HasA=false,HasW=false;const int32 VA=Int(A,Key,HasA),VW=Int(W,Key,HasW);
        if(!HasA && !HasW)return;
        const int32 Better=!HasA||!HasW||VA==VW?0:((VA>VW)==HigherBetter?1:-1);
        Row(Label,HasA?FString::FromInt(VA):TEXT("-"),HasW?FString::FromInt(VW):TEXT("-"),Better);
    };
    auto PercentRow=[&](const TCHAR* Label,uint32 Key)
    {
        bool HasA=false,HasW=false;const double VA=Float(A,Key,HasA),VW=Float(W,Key,HasW);
        if(!HasA && !HasW)return;
        const int32 Better=!HasA||!HasW||FMath::IsNearlyEqual(VA,VW)?0:(VA>VW?1:-1);
        Row(Label,HasA?FString::Printf(TEXT("%+.0f%%"),(VA-1)*100):TEXT("-"),HasW?FString::Printf(TEXT("%+.0f%%"),(VW-1)*100):TEXT("-"),Better);
    };
    // ACE PropertyInt / PropertyFloat ids (Source/ACE.Entity/Enum/Properties).
    IntRow(TEXT("Armor level"),28,true);
    IntRow(TEXT("Max damage"),44,true);
    {
        bool HasA=false,HasW=false;const double VA=Float(A,22,HasA),VW=Float(W,22,HasW);
        if(HasA || HasW)Row(TEXT("Damage variance"),HasA?FString::Printf(TEXT("%.0f%%"),VA*100):TEXT("-"),HasW?FString::Printf(TEXT("%.0f%%"),VW*100):TEXT("-"),!HasA||!HasW||FMath::IsNearlyEqual(VA,VW)?0:(VA<VW?1:-1));
    }
    IntRow(TEXT("Speed (lower is faster)"),49,false);
    PercentRow(TEXT("Attack bonus"),62);
    PercentRow(TEXT("Defense bonus"),29);
    IntRow(TEXT("Wield requirement"),160,false);
    IntRow(TEXT("Arcane lore to use"),109,false);
    IntRow(TEXT("Value"),19,true);
    IntRow(TEXT("Burden"),5,false);
    Body->AddSlot().AutoHeight().Padding(8,14)[HkLabel(TEXT("Green is better, red is worse. Use Inspect for spells and all details."),16,HkMuted)];
    Body->AddSlot().AutoHeight().Padding(4)[SNew(SHorizontalBox)
        +SHorizontalBox::Slot().FillWidth(1).Padding(3)[HkButton(TEXT("Wear it"),[this](){if(auto* B=PC?PC->GetActionDeckBinder():nullptr)B->UseInventoryItem(CompareItem);OpenPanel("Inventory");})]
        +SHorizontalBox::Slot().FillWidth(1).Padding(3)[HkButton(TEXT("Back to inventory"),[this](){OpenPanel("Inventory");})]];
}
