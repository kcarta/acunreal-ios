// iPhone touch HUD: native iOS-style settings and tool pages (ACEMobileKit) that replace
// the VR menu and the older hand-made pages: Options, Touch settings, Hotbars, Rebind,
// Resize, Book, Search, Assign hotkey and Compare. Called from BuildKitPage2.
#include "Mobile/ACEMobileWidget.h"
#include "Mobile/ACEMobileKit.h"
#include "Mobile/ACEMobileSettings.h"
#include "ACEPlayerController.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACESession.h"
#include "ACEOpcodes.h"
#include "ACECharacterOptions.h"
#include "ACERetailCommandHelp.h"
#include "Mods/ACEPluginSubsystem.h"
#include "UI/ACERetailObjectNames.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UI/ACEUIResourceResolver.h"
#include "Engine/GameInstance.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"

namespace K=ACEMobileKit;

// Names carry a Ps prefix: unity builds put this file next to the other Mobile pages.
namespace
{
/** Rounded text field on a fill, iOS search-field style (same as ACEMobileSheets2's Field). */
TSharedRef<SWidget> PsField(const FString& Value,const FString& Hint,TFunction<void(const FString&)> Changed,TFunction<void()> Commit=nullptr)
{
    static FEditableTextBoxStyle Style=[](){FEditableTextBoxStyle S=FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");
        const FSlateBrush None=*FCoreStyle::Get().GetBrush("NoBrush");S.SetBackgroundImageNormal(None).SetBackgroundImageHovered(None).SetBackgroundImageFocused(None).SetBackgroundImageReadOnly(None);
        S.SetForegroundColor(FSlateColor(K::Color::Label()));S.SetFocusedForegroundColor(FSlateColor(K::Color::Label()));return S;}();
    return K::Material(SNew(SBox).HeightOverride(44).VAlign(VAlign_Center)[SNew(SEditableTextBox).Style(&Style).Font(K::Font::Body()).Text(FText::FromString(Value))
        .HintText(FText::FromString(Hint)).OnTextChanged_Lambda([Changed](const FText& T){Changed(T.ToString());})
        .OnTextCommitted_Lambda([Commit](const FText&,ETextCommit::Type Type){if(Commit && Type==ETextCommit::OnEnter)Commit();})],
        K::ControlRadius,FMargin(10,0),false,K::Color::Fill());
}
/** A switch that redraws itself in place, so a long list keeps its scroll position (BuildPanel resets it). */
struct FPsToggle:TSharedFromThis<FPsToggle>
{
    TWeakPtr<SBox> Host;TFunction<bool()> Get;TFunction<void()> Flip;
    void Tap(){Flip();Draw();}
    void Draw(){if(auto H=Host.Pin())H->SetContent(K::Switch(Get(),[Self=AsShared()](){Self->Tap();}));}
};
TSharedRef<SWidget> PsSwitchRow(const FString& Title,const FString& Subtitle,TFunction<bool()> Get,TFunction<void()> Flip)
{
    auto T=MakeShared<FPsToggle>();T->Get=MoveTemp(Get);T->Flip=MoveTemp(Flip);
    TSharedRef<SBox> Host=SNew(SBox);T->Host=Host;T->Draw();
    K::FRow R;R.Title=Title;R.Subtitle=Subtitle;R.Accessory=Host;R.OnTap=[T](){K::Haptic(K::EHaptic::Selection);T->Tap();};
    return K::Row(R);
}
void PsItemArt(UACEUIResourceResolver* R,const FACEWorldObject& I,K::FRow& Row)
{if(R){Row.IconBackground=R->ResolveItemBackground(I.ItemType,I.IconUnderlayId);Row.Icon=R->ResolveItemForeground(I.IconId,I.IconOverlayId,I.UiEffects,false,I.Structure,I.MaxStructure);}}
TSharedRef<SWidget> PsNote(const FString& Value)
{return SNew(SBox).Padding(FMargin(16,8))[K::Text(Value,K::Font::Body(),K::Color::Secondary(),true)];}
// Hotkey bindings (same lists as ACEMobileHotkeys.cpp).
struct FPsTravel {const TCHAR* Label;const TCHAR* Command;};
const FPsTravel PsTravel[]={
    {TEXT("Lifestone recall"),TEXT("/ls")},{TEXT("Marketplace recall"),TEXT("/mp")},{TEXT("House recall"),TEXT("/hr")},
    {TEXT("Mansion recall"),TEXT("/hom")},{TEXT("Allegiance hometown"),TEXT("/ah")},
    {TEXT("Wave"),TEXT("*wave*")},{TEXT("Bow"),TEXT("*bow*")},{TEXT("Cheer"),TEXT("*cheer*")},{TEXT("Laugh"),TEXT("*laugh*")},
    {TEXT("Point"),TEXT("*point*")},{TEXT("Shrug"),TEXT("*shrug*")},{TEXT("Clap"),TEXT("*clap*")},{TEXT("Kneel"),TEXT("*kneel*")}};
const TCHAR* const PsPanels[]={TEXT("Inventory"),TEXT("Equipment"),TEXT("Buffs"),TEXT("Spellbook"),TEXT("Hotbars"),TEXT("Character"),TEXT("Fellowship"),
    TEXT("Allegiance"),TEXT("Salvage"),TEXT("Quick"),TEXT("Search"),TEXT("Cheats"),TEXT("Options"),TEXT("Video"),TEXT("Touch settings"),TEXT("Combat settings"),TEXT("Map")};
const TCHAR* const PsHotkeyActions[]={TEXT("Attack"),TEXT("Cast"),TEXT("Use"),TEXT("Pick up"),TEXT("Inspect"),TEXT("Next target"),TEXT("Previous target"),
    TEXT("Self"),TEXT("Combat"),TEXT("Height"),TEXT("Heal"),TEXT("Spell wheel"),TEXT("Walk"),TEXT("Cancel")};
// Character options by section. Label null = the table's label. Auto-repeat (0x00) and
// auto target (0x0D) live in Combat settings; mouse turning (0x31) has no use on touch.
struct FPsOption {int32 Id;const TCHAR* Label;};
struct FPsOptionGroup {const TCHAR* Header;TArray<FPsOption> Options;const TCHAR* Footer;};
const TArray<FPsOptionGroup>& PsOptionGroups()
{
    static const TArray<FPsOptionGroup> Groups={
        {TEXT("Combat"),{{0x19,TEXT("Use charge attack")},{0x07,TEXT("Keep targets in view")},{0x0E,TEXT("Vivid target indicator")},
            {0x2A,TEXT("Lead moving targets with missiles")},{0x2B,TEXT("Use fast missiles")}},TEXT("Repeat attacks and auto target are in Combat settings.")},
        {TEXT("Movement"),{{0x0A,TEXT("Run by default")}},nullptr},
        {TEXT("Social"),{{0x06,TEXT("Let others give you items")},{0x17,TEXT("Dragging an item to a player opens trade")},{0x03,TEXT("Ignore trade requests")},
            {0x01,TEXT("Ignore allegiance requests")},{0x10,TEXT("Accept corpse looting permission")},{0x09,TEXT("Use Deception when others assess you")},
            {0x27,TEXT("Appear offline")},{0x18,TEXT("Show allegiance logons")}},nullptr},
        {TEXT("Fellowship"),{{0x02,TEXT("Ignore fellowship requests")},{0x12,TEXT("Accept fellowship requests automatically")},
            {0x0F,TEXT("Share XP and luminance")},{0x11,TEXT("Share loot")}},nullptr},
        {TEXT("Chat channels"),{{0x23,TEXT("General chat")},{0x24,TEXT("Trade chat")},{0x25,TEXT("Looking-for-group chat")},{0x26,TEXT("Roleplay chat")},
            {0x2E,TEXT("Society chat")},{0x1B,TEXT("Allegiance chat")},{0x34,TEXT("Player-killer death messages")}},TEXT("Turn a channel off to stop receiving its messages.")},
        {TEXT("Chat"),{{0x21,TEXT("Show timestamps")},{0x2C,TEXT("Filter bad language")},{0x0B,TEXT("Keep the text field open after sending")}},nullptr},
        {TEXT("What others can see"),{{0x1C,TEXT("Date of birth")},{0x1D,TEXT("Age")},{0x1E,TEXT("Chess rank")},{0x1F,TEXT("Fishing skill")},
            {0x20,TEXT("Number of deaths")},{0x28,TEXT("Titles")}},TEXT("Shown when another player assesses you.")},
        {TEXT("Interface"),{{0x15,TEXT("Show spell durations")},{0x14,TEXT("Show coordinates by the radar")},{0x08,TEXT("Show 3D tooltips")},
            {0x13,TEXT("Vitals side by side")},{0x0C,TEXT("Advanced combat interface")},{0x33,TEXT("Lock the interface layout")},
            {0x2F,TEXT("Show your helmet")},{0x32,TEXT("Show your cloak")}},TEXT("Some of these change only the classic desktop interface.")},
        {TEXT("World"),{{0x04,TEXT("Turn off most weather")},{0x05,TEXT("Always daylight outdoors")},{0x30,TEXT("Turn off distance fog")},
            {0x16,TEXT("Turn off house barrier effects")}},nullptr},
        {TEXT("Items and crafting"),{{0x29,TEXT("Pick up into your main pack")},{0x22,TEXT("Salvage several materials at once")},
            {0x1A,TEXT("Show the chance before crafting")},{0x2D,TEXT("Confirm before using rare gems")}},
            TEXT("Options are saved with your character, so they follow you to other devices.")},
    };
    return Groups;
}
}

TSharedPtr<SWidget> UACEMobileWidget::BuildPagesSettings(FName Page,FString& Subtitle,TSharedPtr<SWidget>& Accessory)
{
    static const TSet<FName> Owned={"Options","Touch settings","Hotbars","Rebind","Resize","Book","Search","Assign hotkey","Compare"};
    if(!Owned.Contains(Page))return nullptr;
    auto Body=SNew(SVerticalBox);
    if(!Client || !PC){Body->AddSlot().AutoHeight()[PsNote(TEXT("Not connected."))];return Body;}
    auto* B=PC->GetActionDeckBinder();
    auto* R=Client->GetUIResourceResolver();

    // ------------------------------------------------------------ Options: character options
    if(Page=="Options")
    {
        Subtitle=TEXT("Saved with your character");
        for(const auto& G:PsOptionGroups())
        {
            TArray<TSharedRef<SWidget>> Rows;
            for(const auto& O:G.Options)
            {
                const auto* Desc=ACECharacterOptions::Find(O.Id);if(!Desc)continue;
                Rows.Add(PsSwitchRow(O.Label?O.Label:Desc->Label,FString(),[this,Id=O.Id](){return Client && Client->IsCharacterOptionSet(Id);},
                    [this,Id=O.Id](){if(Client)Client->SendSetSingleCharacterOption(Id,!Client->IsCharacterOptionSet(Id));}));
            }
            if(!Rows.IsEmpty())Body->AddSlot().AutoHeight()[K::Section(G.Header,Rows,G.Footer?FString(G.Footer):FString())];
        }
        return Body;
    }

    // ------------------------------------------------------------ Touch settings
    if(Page=="Touch settings")
    {
        if(!Settings){Body->AddSlot().AutoHeight()[PsNote(TEXT("Touch settings aren't available."))];return Body;}
        // Sliders: the header shows the live value; dragging doesn't rebuild the page.
        auto SliderBlock=[&](const FString& Label,TFunction<FString()> Value,float V,TFunction<void(float)> Set,const FString& Footer)
        {
            Body->AddSlot().AutoHeight().Padding(16,12,16,0)[SNew(STextBlock).Font(K::Font::SectionHeader()).ColorAndOpacity(K::Color::Tertiary())
                .Text_Lambda([Label,Value](){return FText::FromString(Label.ToUpper()+TEXT(" · ")+Value());})];
            Body->AddSlot().AutoHeight().Padding(8,0)[K::Slider(FMath::Clamp(V,0.f,1.f),Set)];
            if(!Footer.IsEmpty())Body->AddSlot().AutoHeight().Padding(16,0,16,6)[K::Text(Footer,K::Font::Footnote(),K::Color::Tertiary(),true)];
        };
        SliderBlock(TEXT("Camera sensitivity"),[this](){return Settings?FString::Printf(TEXT("%d%%"),FMath::RoundToInt((Settings->LookSensitivity-.05f)/.75f*100)):FString();},
            (Settings->LookSensitivity-.05f)/.75f,[this](float V){if(Settings){Settings->LookSensitivity=.05f+V*.75f;Settings->SaveConfig();}},TEXT("How far the camera turns when you drag on the right side of the screen."));
        SliderBlock(TEXT("Control opacity"),[this](){return Settings?FString::Printf(TEXT("%d%%"),FMath::RoundToInt(Settings->ControlOpacity*100)):FString();},
            (Settings->ControlOpacity-.25f)/.75f,[this](float V){if(Settings){Settings->ControlOpacity=.25f+V*.75f;Settings->SaveConfig();}},FString());
        TArray<TSharedRef<SWidget>> Layout_;
        Layout_.Add(PsSwitchRow(TEXT("Left-handed layout"),TEXT("Mirror the controls left to right"),[this](){return Settings && Settings->bLeftHanded;},
            [this](){if(!Settings)return;for(auto& C:Settings->Controls)C.Position.X=1-C.Position.X;Settings->bLeftHanded=!Settings->bLeftHanded;Settings->SaveConfig();FitControls();}));
        {K::FRow Row;Row.Title=TEXT("Edit control layout");Row.bChevron=true;Row.OnTap=[this](){ClosePanel();bEditing=true;SelectedControl=0;CancelTouches();};Layout_.Add(K::Row(Row));}
        {
            const bool Can=Layout.Num()<20;
            K::FRow Row;Row.Title=TEXT("Add a button");Row.TitleColor=Can?K::Color::Accent():K::Color::Disabled();
            if(!Can)Row.Subtitle=TEXT("You have the most buttons allowed");
            else Row.OnTap=[this]()
            {
                if(Layout.Num()>=20)return;
                FACETouchControl C;C.Id=FName(*FString::Printf(TEXT("Extra%d"),Layout.Num()));C.Action="Attack";C.Position={.5f,.5f};
                Layout.Add(C);SaveLayout();FitControls();SelectedControl=Layout.Num()-1;ClosePanel();bEditing=true;
            };
            Layout_.Add(K::Row(Row));
        }
        Body->AddSlot().AutoHeight().Padding(0,10,0,0)[K::Section(TEXT("Layout"),Layout_,TEXT("In the layout editor, drag buttons to move them, or tap one and choose Rebind or Resize. Placements that overlap another control are rejected."))];
        TArray<TSharedRef<SWidget>> Hidden;
        for(int32 I=0;I<Layout.Num();++I)if(!Layout[I].bVisible)
        {
            K::FRow Row;Row.Title=ACEMobile::ActionLabel(Layout[I].Action);
            Row.Accessory=K::Button(TEXT("Show"),[this,I](){if(!Layout.IsValidIndex(I))return;Layout[I].bVisible=true;SaveLayout();FitControls();BuildPanel();},K::EButton::Secondary,true,44);
            Hidden.Add(K::Row(Row));
        }
        if(!Hidden.IsEmpty())Body->AddSlot().AutoHeight()[K::Section(TEXT("Hidden buttons"),Hidden,TEXT("Hide a button from its Rebind page in the layout editor."))];
        TArray<TSharedRef<SWidget>> Chat;
        Chat.Add(PsSwitchRow(TEXT("Pin chat on screen"),TEXT("Recent chat and a text field stay visible"),[this](){return Settings && Settings->bPinnedChat;},
            [this](){if(Settings)SetPinnedChat(!Settings->bPinnedChat);}));
        Body->AddSlot().AutoHeight()[K::Section(TEXT("Chat"),Chat,TEXT("When off, tap the newest lines at the top left to open the full log."))];
        if(!ACEMobile::PluginsHidden())if(auto* Host=GetGameInstance()?GetGameInstance()->GetSubsystem<UACEPluginSubsystem>():nullptr)
        {
            TArray<TSharedRef<SWidget>> Plugins;
            for(const auto& Plugin:Host->Plugins)if(Plugin && Plugin->Enabled)
                Plugins.Add(PsSwitchRow(Plugin->DisplayTitle(),TEXT("Show on screen"),[this,Id=Plugin->Id](){return WantsHUDPlugin(Id);},[this,Id=Plugin->Id](){ToggleHUDPlugin(Id);}));
            if(!Plugins.IsEmpty())Body->AddSlot().AutoHeight()[K::Section(TEXT("On-screen plugins"),Plugins,TEXT("Swipe across the panels to see more. Tap a panel's title for its full controls."))];
        }
        return Body;
    }

    // ------------------------------------------------------------ Hotbars: AC item and spell bars, touch hotkey pages
    if(Page=="Hotbars")
    {
        const int32 Tab=FMath::Clamp(PageInts.FindRef("Hotbars.Tab"),0,2);
        Body->AddSlot().AutoHeight().Padding(0,0,0,6)[K::Segmented({TEXT("Items"),TEXT("Spells"),TEXT("Touch hotkeys")},Tab,[this](int32 I){PageInts.Add("Hotbars.Tab",I);PageInts.Add("Hotbars.Pick",0);BuildPanel();})];
        if(Tab==0)
        {
            if(!B){Body->AddSlot().AutoHeight()[PsNote(TEXT("The item hotbar isn't available right now."))];return Body;}
            Subtitle=TEXT("Item hotbar");
            int32 Pick=PageInts.FindRef("Hotbars.Pick"); // slot+1 waiting for an item; 0 none
            if(Pick<0 || Pick>18)Pick=0;
            if(Pick)
            {
                // Picker: every item in your packs.
                const int32 Slot=Pick-1,Me=Client->GetPlayerGuid();
                TArray<FACEWorldObject> Items=Client->GetPackItems(Me);
                for(const auto& P:Client->GetPlayerPacks())Items.Append(Client->GetPackItems(P.Guid));
                auto Grid=ACEMobileKit::WrapBox(TEXT("HotbarItemPicker"));
                for(const auto& Item:Items)
                {
                    UTexture2D* Bg=R?R->ResolveItemBackground(Item.ItemType,Item.IconUnderlayId):nullptr;
                    UTexture2D* Fg=R?R->ResolveItemForeground(Item.IconId,Item.IconOverlayId,Item.UiEffects,false,Item.Structure,Item.MaxStructure):nullptr;
                    Grid->AddSlot().Padding(3)[K::GridCell(Bg,Fg,Item.StackSize>1?K::Short(Item.StackSize):FString(),false,58,
                        [this,Guid=Item.Guid,Slot](){if(auto* Bd=PC?PC->GetActionDeckBinder():nullptr)Bd->AssignInventoryShortcut(Guid,Slot);PageInts.Add("Hotbars.Pick",0);K::Haptic(K::EHaptic::Success);BuildPanel();})];
                }
                Body->AddSlot().AutoHeight().Padding(16,14,16,6)[K::Text(FString::Printf(TEXT("CHOOSE AN ITEM FOR BAR %d, SLOT %d"),Slot/9+1,Slot%9+1),K::Font::SectionHeader(),K::Color::Tertiary())];
                if(Items.IsEmpty())Body->AddSlot().AutoHeight()[PsNote(TEXT("Your packs are empty."))];
                else Body->AddSlot().AutoHeight()[Grid];
                Body->AddSlot().AutoHeight().Padding(0,10,0,0)[K::Button(TEXT("Cancel"),[this](){PageInts.Add("Hotbars.Pick",0);BuildPanel();})];
                return Body;
            }
            for(int32 Bar=0;Bar<2;++Bar)
            {
                TArray<TSharedRef<SWidget>> Rows;
                for(int32 S=0;S<9;++S)
                {
                    const int32 Index=Bar*9+S;
                    const int32 Guid=Client->GetShortcutObject(Index);
                    FACEWorldObject Item;const bool Found=Guid && Client->GetWorldObject(Guid,Item);
                    K::FRow Row;Row.Title=Found?ACERetailObjectNames::Name(Item):FString(Guid?TEXT("Item not in your packs"):TEXT("Empty"));
                    Row.Subtitle=FString::Printf(TEXT("Slot %d"),S+1);
                    if(Found)PsItemArt(R,Item,Row);
                    if(!Guid)Row.TitleColor=K::Color::Disabled();
                    auto PickSlot=[this,Index](){PageInts.Add("Hotbars.Pick",Index+1);BuildPanel();};
                    Row.Accessory=Guid?K::Button(TEXT("Clear"),[this,Index](){if(Client)Client->SendRemoveShortcut(Index);K::Haptic(K::EHaptic::Light);},K::EButton::Secondary,true,44)
                        :K::Button(TEXT("Add"),PickSlot,K::EButton::Plain,true,44);
                    Row.OnTap=Guid?TFunction<void()>([this,Index](){if(auto* Bd=PC?PC->GetActionDeckBinder():nullptr)Bd->UseShortcutSlot(Index+1);}):TFunction<void()>(PickSlot);
                    Row.OnLongPress=PickSlot;
                    Rows.Add(K::Row(Row));
                }
                Body->AddSlot().AutoHeight()[K::Section(FString::Printf(TEXT("Bar %d"),Bar+1),Rows,Bar==1?FString(TEXT("Tap an item to use it. Long-press a slot to put a different item in it.")):FString())];
            }
            return Body;
        }
        if(Tab==1)
        {
            const int32 Bar=Client->GetActiveSpellBar();
            Subtitle=FString::Printf(TEXT("Spell tab %d"),Bar+1);
            TArray<FString> Tabs;for(int32 I=0;I<8;++I)Tabs.Add(FString::FromInt(I+1));
            Body->AddSlot().AutoHeight()[K::Segmented(Tabs,Bar,[this](int32 I){Client->SetActiveSpellBar(I);if(auto* Bd=PC?PC->GetActionDeckBinder():nullptr)Bd->SetCombatSpellBar(I);BuildPanel();})];
            TArray<TSharedRef<SWidget>> Rows;
            for(int32 Spell:Client->GetSpellBar(Bar))if(Spell)
            {
                K::FRow Row;Row.Title=HotkeyLabel(FString::Printf(TEXT("Spell:%d"),Spell));Row.Icon=SpellIcon(Spell);
                Row.OnTap=[this,Spell](){ClosePanel();CastSpell(Spell);};
                Row.Accessory=K::Button(TEXT("Remove"),[this,Spell,Bar](){if(Client)Client->SendRemoveSpellFromBar(Spell,Bar);K::Haptic(K::EHaptic::Light);},K::EButton::Secondary,true,44);
                Rows.Add(K::Row(Row));
            }
            if(Rows.IsEmpty())Body->AddSlot().AutoHeight()[PsNote(FString::Printf(TEXT("Tab %d is empty."),Bar+1))];
            else Body->AddSlot().AutoHeight().Padding(0,6,0,0)[K::Section(FString::Printf(TEXT("Tab %d"),Bar+1),Rows,TEXT("Tap a spell to cast it. The tab you choose here is the one the spell buttons use."))];
            Body->AddSlot().AutoHeight().Padding(0,4)[K::Button(TEXT("Add spells from the Spellbook"),[this](){OpenPanel("Spellbook");})];
            return Body;
        }
        // Touch hotkey pages (five slots each).
        if(!Settings){Body->AddSlot().AutoHeight()[PsNote(TEXT("Touch hotkeys aren't available."))];return Body;}
        Settings->ActiveHotkeys(); // makes sure there is at least one page
        Subtitle=TEXT("Touch hotkeys");
        const int32 Num=Settings->HotkeySets.Num();
        int32 Edit=PageInts.FindRef("Hotbars.Edit"); // page+1 being edited; 0 none
        if(Edit<0 || Edit>Num){Edit=0;PageInts.Add("Hotbars.Edit",0);}
        TArray<TSharedRef<SWidget>> Sets;
        for(int32 I=0;I<Num;++I)
        {
            const auto& S=Settings->HotkeySets[I];
            int32 Used=0;for(const auto& Slot:S.Slots)if(!Slot.IsEmpty())++Used;
            const bool On=I==Settings->ActiveHotkeySet;
            K::FRow Row;Row.Title=S.Name.IsEmpty()?FString::Printf(TEXT("Page %d"),I+1):S.Name;Row.bSelected=On;
            Row.Subtitle=FString::Printf(TEXT("%s%d of %d hotkeys set"),On?TEXT("In use · "):TEXT(""),Used,UACEMobileSettings::HotkeyCount);
            Row.Accessory=K::Button(Edit==I+1?TEXT("Done"):TEXT("Edit"),[this,I](){int32& E=PageInts.FindOrAdd("Hotbars.Edit");E=E==I+1?0:I+1;PageInts.Add("Hotbars.Delete",0);BuildPanel();},K::EButton::Plain,true,44);
            Row.OnTap=[this,I](){if(!Settings)return;Settings->ActiveHotkeySet=I;Settings->SaveConfig();NextPresentationRefresh=0;BuildPanel();};
            Sets.Add(K::Row(Row));
        }
        {
            const bool Can=Num<8;
            K::FRow Row;Row.Title=TEXT("Add a page");Row.TitleColor=Can?K::Color::Accent():K::Color::Disabled();
            if(Can)Row.OnTap=[this](){if(!Settings)return;FACEHotkeySet S;S.Name=FString::Printf(TEXT("Page %d"),Settings->HotkeySets.Num()+1);S.Slots.SetNum(UACEMobileSettings::HotkeyCount);
                Settings->HotkeySets.Add(S);Settings->SaveConfig();PageInts.Add("Hotbars.Edit",Settings->HotkeySets.Num());NextPresentationRefresh=0;BuildPanel();};
            Sets.Add(K::Row(Row));
        }
        Body->AddSlot().AutoHeight().Padding(0,6,0,0)[K::Section(TEXT("Pages"),Sets,TEXT("Tap a page to use it. On screen, swipe across the hotkeys to switch pages."))];
        if(Edit)
        {
            const int32 I=Edit-1;
            auto& S=Settings->HotkeySets[I];
            Body->AddSlot().AutoHeight().Padding(16,4,16,6)[K::Text(TEXT("PAGE NAME"),K::Font::SectionHeader(),K::Color::Tertiary())];
            Body->AddSlot().AutoHeight()[PsField(S.Name,TEXT("Name this page"),[this,I](const FString& V)
                {if(Settings && Settings->HotkeySets.IsValidIndex(I)){Settings->HotkeySets[I].Name=V.Left(24);Settings->SaveConfig();NextPresentationRefresh=0;}},[this](){BuildPanel();})];
            TArray<TSharedRef<SWidget>> Slots;
            for(int32 N=0;N<UACEMobileSettings::HotkeyCount;++N)
            {
                const FString Binding=S.Slots.IsValidIndex(N)?S.Slots[N]:FString();
                K::FRow Row;Row.Title=FString::Printf(TEXT("Hotkey %d"),N+1);Row.Trailing=Binding.IsEmpty()?FString(TEXT("Empty")):HotkeyLabel(Binding);Row.bChevron=true;
                Row.OnTap=[this,I,N](){if(!Settings)return;Settings->ActiveHotkeySet=I;Settings->SaveConfig();NextPresentationRefresh=0;AssignSlot=N;OpenPanel("Assign hotkey");};
                Slots.Add(K::Row(Row));
            }
            Body->AddSlot().AutoHeight().Padding(0,10,0,0)[K::Section(TEXT("Hotkeys on this page"),Slots,TEXT("Choosing a hotkey also makes this the page in use."))];
            auto Move=[this,I](int32 To)
            {
                if(!Settings || !Settings->HotkeySets.IsValidIndex(To))return;
                Settings->HotkeySets.Swap(I,To);
                if(Settings->ActiveHotkeySet==I)Settings->ActiveHotkeySet=To;else if(Settings->ActiveHotkeySet==To)Settings->ActiveHotkeySet=I;
                Settings->SaveConfig();PageInts.Add("Hotbars.Edit",To+1);NextPresentationRefresh=0;BuildPanel();
            };
            const bool Confirm=PageInts.FindRef("Hotbars.Delete")==Edit;
            Body->AddSlot().AutoHeight()[SNew(SHorizontalBox)
                +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,4,0)[K::Button(TEXT("Move up"),[Move,I](){Move(I-1);},K::EButton::Secondary,I>0,44)]
                +SHorizontalBox::Slot().FillWidth(1).Padding(4,0)[K::Button(TEXT("Move down"),[Move,I](){Move(I+1);},K::EButton::Secondary,I+1<Num,44)]
                +SHorizontalBox::Slot().FillWidth(1).Padding(4,0,0,0)[K::Button(Confirm?TEXT("Confirm delete"):TEXT("Delete page"),[this,I,Confirm]()
                {
                    if(!Settings || Settings->HotkeySets.Num()<2 || !Settings->HotkeySets.IsValidIndex(I))return;
                    if(!Confirm){PageInts.Add("Hotbars.Delete",I+1);BuildPanel();return;}
                    Settings->HotkeySets.RemoveAt(I);
                    if(Settings->ActiveHotkeySet>I || Settings->ActiveHotkeySet>=Settings->HotkeySets.Num())Settings->ActiveHotkeySet=FMath::Max(0,Settings->ActiveHotkeySet-1);
                    Settings->SaveConfig();PageInts.Add("Hotbars.Edit",0);PageInts.Add("Hotbars.Delete",0);NextPresentationRefresh=0;K::Haptic(K::EHaptic::Warning);BuildPanel();
                },K::EButton::Destructive,Num>1,44)]];
        }
        return Body;
    }

    // ------------------------------------------------------------ Rebind (layout editor): choose the button's action
    if(Page=="Rebind")
    {
        if(!Layout.IsValidIndex(SelectedControl)){Body->AddSlot().AutoHeight()[PsNote(TEXT("Tap a control in the layout editor first."))];return Body;}
        const FACETouchControl C=Layout[SelectedControl];
        Subtitle=TEXT("Now: ")+ACEMobile::ActionLabel(C.Action);
        if(C.Id=="Move" || C.Id=="Turn")
        {
            Body->AddSlot().AutoHeight()[PsNote(TEXT("The joystick and turn buttons can be moved and resized, but what they do can't be changed."))];
            return Body;
        }
        static const TSet<FName> PanelActions={"Inventory","Chat","Plugins","Buffs","Quick"};
        auto Category=[](FName A)->int32
        {
            const FString S=A.ToString();
            if(S.StartsWith(TEXT("Hotkey ")))return 2;
            if(S.StartsWith(TEXT("Shortcut ")))return 3;
            if(S.StartsWith(TEXT("Spell ")) && A!="Spell wheel")return 4;
            return PanelActions.Contains(A)?1:0;
        };
        // Tab follows the control: a new control starts on its current action's tab.
        if(PageInts.FindRef("Rebind.Control")!=SelectedControl+1){PageInts.Add("Rebind.Control",SelectedControl+1);PageInts.Add("Rebind.Tab",Category(C.Action));}
        const int32 Tab=FMath::Clamp(PageInts.FindRef("Rebind.Tab"),0,4);
        Body->AddSlot().AutoHeight()[K::Segmented({TEXT("Actions"),TEXT("Panels"),TEXT("Hotkeys"),TEXT("Items"),TEXT("Spells")},Tab,[this](int32 I){PageInts.Add("Rebind.Tab",I);BuildPanel();})];
        const TArray<int32> Spells=Client->GetSpellBar(Client->GetActiveSpellBar());
        TArray<TSharedRef<SWidget>> Rows;
        for(FName A:ACEMobile::Actions())
        {
            if(Category(A)!=Tab || (A=="Plugins" && ACEMobile::PluginsHidden()))continue;
            const FString S=A.ToString();
            K::FRow Row;Row.Title=ACEMobile::ActionLabel(A);Row.bSelected=A==C.Action;if(Row.bSelected)Row.Trailing=TEXT("Current");
            if(Tab==2 && Settings)
            {
                const int32 N=FCString::Atoi(*S.Mid(7))-1;const auto& Set=Settings->ActiveHotkeys();
                Row.Subtitle=Set.Slots.IsValidIndex(N) && !Set.Slots[N].IsEmpty()?HotkeyLabel(Set.Slots[N]):FString(TEXT("Not assigned"));
            }
            else if(Tab==3)
            {
                FACEWorldObject Item;const int32 Guid=Client->GetShortcutObject(FCString::Atoi(*S.Mid(9))-1);
                Row.Subtitle=Guid && Client->GetWorldObject(Guid,Item)?ACERetailObjectNames::Name(Item):FString(TEXT("Empty"));
                if(Guid && Item.Guid)PsItemArt(R,Item,Row);
            }
            else if(Tab==4)
            {
                const int32 N=FCString::Atoi(*S.Mid(6))-1;const int32 Spell=Spells.IsValidIndex(N)?Spells[N]:0;
                Row.Subtitle=Spell?HotkeyLabel(FString::Printf(TEXT("Spell:%d"),Spell)):FString(TEXT("Empty"));Row.Icon=SpellIcon(Spell);
            }
            Row.OnTap=[this,A](){K::Haptic(K::EHaptic::Selection);Rebind(A);};
            Rows.Add(K::Row(Row));
        }
        const TCHAR* Footers[]={TEXT(""),TEXT("Opens the panel."),TEXT("Runs a hotkey from the page in use. Set hotkeys in Hotbars."),
            TEXT("Uses the item in that slot of your item hotbar."),TEXT("Casts the spell in that position on the spell tab in use.")};
        Body->AddSlot().AutoHeight().Padding(0,6,0,0)[K::Section(FString(),Rows,Footers[Tab])];
        TArray<TSharedRef<SWidget>> Hide;
        {K::FRow Row;Row.Title=TEXT("Hide this button");Row.TitleColor=K::Color::Danger();
         Row.OnTap=[this](){if(!Layout.IsValidIndex(SelectedControl))return;Layout[SelectedControl].bVisible=false;SaveLayout();ClosePanel();};Hide.Add(K::Row(Row));}
        Body->AddSlot().AutoHeight()[K::Section(FString(),Hide,TEXT("Show it again from Touch settings."))];
        return Body;
    }

    // ------------------------------------------------------------ Resize (layout editor)
    if(Page=="Resize")
    {
        if(!Layout.IsValidIndex(SelectedControl)){Body->AddSlot().AutoHeight()[PsNote(TEXT("Tap a control in the layout editor first."))];return Body;}
        const FACETouchControl C=Layout[SelectedControl];
        Subtitle=ACEMobile::ActionLabel(C.Action);
        TArray<TSharedRef<SWidget>> Rows;
        for(float Size:{56.f,64.f,80.f,100.f,120.f,144.f,160.f,168.f,192.f,224.f})
        {
            const bool Kind=C.Id=="Turn"?Size>=160:C.Id=="Move"?Size>=168:Size<=160;
            if(!Kind)continue;
            const bool Current=FMath::IsNearlyEqual(C.Size,Size,.5f);
            const bool Allowed=Current || ACEMobile::CanPlace(Layout,SelectedControl,C.Position,Size,ViewSize,ControlsTop);
            K::FRow Row;Row.Title=FString::Printf(TEXT("%.0f"),Size);Row.bSelected=Current;
            Row.Trailing=Current?FString(TEXT("Current")):Allowed?FString():FString(TEXT("Doesn't fit here"));
            if(!Allowed)Row.TitleColor=K::Color::Disabled();
            else Row.OnTap=[this,Size](){if(!Layout.IsValidIndex(SelectedControl))return;K::Haptic(K::EHaptic::Selection);Layout[SelectedControl].Size=Size;SaveLayout();ClosePanel();};
            Rows.Add(K::Row(Row));
        }
        Body->AddSlot().AutoHeight()[K::Section(TEXT("Size"),Rows,TEXT("Sizes that would overlap another control can't be chosen. Move the button first to make room."))];
        return Body;
    }

    // ------------------------------------------------------------ Book: reading a book or note
    if(Page=="Book")
    {
        const FACEBookInfo Book=Client->GetBookInfo();
        FACEWorldObject Object;Client->GetWorldObject(Book.BookGuid,Object);
        const int32 Total=FMath::Max(1,Book.NumPages),Current=Book.CurrentPage;
        Subtitle=FString::Printf(TEXT("Page %d of %d"),Current+1,Total);
        Body->AddSlot().AutoHeight().Padding(4,0,4,2)[K::Text(Object.Guid?ACERetailObjectNames::Name(Object):FString(TEXT("Book")),K::Font::Title(),K::Color::Label(),true)];
        if(!Book.AuthorName.IsEmpty())Body->AddSlot().AutoHeight().Padding(4,0,4,0)[K::Text(TEXT("By ")+Book.AuthorName,K::Font::Subhead(),K::Color::Secondary())];
        FString Text;bool bPlaceholder=false;
        if(Book.HasPageText(Current))Text=Book.Pages[Current];
        else if(Current==0 && !Book.Inscription.IsEmpty())Text=Book.Inscription;
        else{bPlaceholder=true;Text=Book.Pages.IsEmpty()?TEXT("This book is blank."):TEXT("Loading this page…");}
        if(Text.TrimStartAndEnd().IsEmpty()){bPlaceholder=true;Text=TEXT("This page is blank.");}
        Body->AddSlot().AutoHeight().Padding(0,12,0,12)[K::Material(K::Text(Text,K::Font::Body(),bPlaceholder?K::Color::Secondary():K::Color::Label(),true),K::CardRadius,FMargin(18,16),false,K::Color::Card())];
        Body->AddSlot().AutoHeight()[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,4,0)[K::Button(TEXT("Previous"),[this,Id=Book.BookGuid,Current](){if(Client)Client->SendBookPageData(Id,Current-1);K::Haptic(K::EHaptic::Selection);},K::EButton::Secondary,Current>0)]
            +SHorizontalBox::Slot().FillWidth(1).Padding(4,0,0,0)[K::Button(TEXT("Next"),[this,Id=Book.BookGuid,Current](){if(Client)Client->SendBookPageData(Id,Current+1);K::Haptic(K::EHaptic::Selection);},K::EButton::Primary,Current+1<Total)]];
        return Body;
    }

    // ------------------------------------------------------------ Search: actions, panels, spells and commands
    if(Page=="Search")
    {
        auto Results=SNew(SVerticalBox);
        TWeakPtr<SVerticalBox> WeakResults=Results;
        auto Fill=MakeShared<TFunction<void()>>();
        *Fill=[this,WeakResults]()
        {
            auto Box=WeakResults.Pin();if(!Box)return;
            Box->ClearChildren();
            struct FEntry {FString Label,Detail;int32 Group;UTexture2D* Icon;bool bChevron;TFunction<void()> Run;};
            TArray<FEntry> All;
            for(const TCHAR* P:PsPanels)All.Add({P,FString(),0,nullptr,true,[this,P](){OpenPanel(FName(P));}});
            for(const TCHAR* A:PsHotkeyActions)All.Add({A,FString(),1,nullptr,false,[this,A](){ClosePanel();Action(FName(A));}});
            for(const auto& T:PsTravel)All.Add({T.Label,T.Command,2,nullptr,false,[this,C=FString(T.Command)](){ClosePanel();RunChatCommand(C);}});
            All.Add({TEXT("Sit"),TEXT("Emote"),2,nullptr,false,[this](){ClosePanel();if(auto* Bd=PC?PC->GetActionDeckBinder():nullptr)Bd->PlayEmoteHotkey(ACEMotion::Sitting,true);}});
            All.Add({TEXT("Give an item"),TEXT("Inventory, then Give"),3,nullptr,true,[this](){OpenPanel("Inventory");}});
            All.Add({TEXT("Create a fellowship or recruit"),TEXT("Fellowship"),3,nullptr,true,[this](){OpenPanel("Fellowship");}});
            All.Add({TEXT("Raise skills and attributes"),TEXT("Character"),3,nullptr,true,[this](){OpenPanel("Character");}});
            All.Add({TEXT("Edit hotkeys"),TEXT("Or long-press a hotkey on screen"),3,nullptr,true,[this](){AssignSlot=0;OpenPanel("Assign hotkey");}});
            // Spells on any of the eight bars: cast by name.
            if(Client)
            {
                TSet<int32> Seen;
                for(int32 Bar=0;Bar<8;++Bar)for(int32 Spell:Client->GetSpellBar(Bar))if(Spell && !Seen.Contains(Spell))
                {Seen.Add(Spell);All.Add({TEXT("Cast ")+HotkeyLabel(FString::Printf(TEXT("Spell:%d"),Spell)),FString::Printf(TEXT("Spell tab %d"),Bar+1),4,SpellIcon(Spell),false,[this,Spell](){ClosePanel();CastSpell(Spell);}});}
            }
            // Retail chat commands (help registry): open the text log with the command typed in.
            static const TSet<FString> Topics={TEXT("?"),TEXT("commands"),TEXT("allegiances"),TEXT("channels"),TEXT("chatting"),TEXT("death"),TEXT("status"),TEXT("text")};
            for(const auto& E:ACERetailCommandHelp::Entries)
            {
                TArray<FString> Names;FString(E.Names).ParseIntoArrayWS(Names);
                if(Names.IsEmpty() || Topics.Contains(Names[0]))continue;
                const FString Command=TEXT("/")+Names[0];
                All.Add({Command,E.Help,5,nullptr,false,[this,Command](){ClosePanel();LogDraft=Command+TEXT(" ");bLogOpen=false;SetLogOpen(true);}});
            }
            const FString Query=SearchQuery.TrimStartAndEnd();
            TArray<TSharedRef<SWidget>> Groups[6];
            int32 Shown=0;
            for(const auto& E:All)
            {
                if(!Query.IsEmpty() && !E.Label.Contains(Query) && !E.Detail.Contains(Query))continue;
                if(Query.IsEmpty() && E.Group>1)continue; // before typing: panels and actions only
                if(++Shown>40)break;
                K::FRow Row;Row.Title=E.Label;Row.Subtitle=E.Detail.Replace(TEXT("\n"),TEXT(" "));Row.Icon=E.Icon;Row.bChevron=E.bChevron;Row.OnTap=E.Run;
                Groups[E.Group].Add(K::Row(Row));
            }
            const TCHAR* Headers[]={TEXT("Panels"),TEXT("Actions"),TEXT("Travel and emotes"),TEXT("Shortcuts"),TEXT("Spells"),TEXT("Chat commands")};
            for(int32 G=0;G<6;++G)if(!Groups[G].IsEmpty())Box->AddSlot().AutoHeight()[K::Section(Headers[G],Groups[G],G==5?FString(TEXT("A command opens the text log with it typed in.")):FString())];
            if(Shown==0)Box->AddSlot().AutoHeight()[PsNote(TEXT("Nothing found. Try a shorter word."))];
        };
        Body->AddSlot().AutoHeight()[PsField(SearchQuery,TEXT("Search actions, panels, spells and commands"),[this,Fill](const FString& Q){SearchQuery=Q;(*Fill)();})];
        Body->AddSlot().AutoHeight().Padding(0,6,0,0)[Results];
        (*Fill)();
        return Body;
    }

    // ------------------------------------------------------------ Assign hotkey (long-press a hotkey)
    if(Page=="Assign hotkey")
    {
        if(!Settings || AssignSlot<0 || AssignSlot>=UACEMobileSettings::HotkeyCount){Body->AddSlot().AutoHeight()[PsNote(TEXT("Long-press a hotkey on screen to assign it."))];return Body;}
        const int32 Slot=AssignSlot;
        // Pushed from another page (Hotbars, Search): step back to it; from the HUD: close.
        auto Done=[this](){if(PanelStack.Num()>1)Back();else ClosePanel();};
        const auto& Set=Settings->ActiveHotkeys();
        const FString Current=Set.Slots.IsValidIndex(Slot)?Set.Slots[Slot]:FString();
        Subtitle=FString::Printf(TEXT("Hotkey %d on %s"),Slot+1,Set.Name.IsEmpty()?TEXT("this page"):*Set.Name);
        // Pages: switching changes which page this hotkey is set on.
        if(Settings->HotkeySets.Num()>1)
        {
            TArray<FString> Names;for(int32 I=0;I<Settings->HotkeySets.Num();++I)Names.Add(Settings->HotkeySets[I].Name.IsEmpty()?FString::Printf(TEXT("Page %d"),I+1):Settings->HotkeySets[I].Name);
            Body->AddSlot().AutoHeight().Padding(0,0,0,6)[K::Segmented(Names,Settings->ActiveHotkeySet,[this](int32 I){if(!Settings)return;Settings->ActiveHotkeySet=I;Settings->SaveConfig();NextPresentationRefresh=0;BuildPanel();})];
        }
        {
            TArray<TSharedRef<SWidget>> Now;
            K::FRow Row;Row.Title=Current.IsEmpty()?FString(TEXT("Not assigned")):HotkeyLabel(Current);Row.TitleColor=Current.IsEmpty()?K::Color::Disabled():FLinearColor::Transparent;
            Row.Accessory=K::Button(TEXT("Clear"),[this,Slot,Done](){AssignHotkey(Slot,FString());K::Haptic(K::EHaptic::Light);Done();},K::EButton::Destructive,!Current.IsEmpty(),44);
            Now.Add(K::Row(Row));
            Body->AddSlot().AutoHeight()[K::Section(TEXT("Assigned now"),Now)];
        }
        const int32 Tab=FMath::Clamp(PageInts.FindRef("Assign.Tab"),0,5);
        Body->AddSlot().AutoHeight()[K::Segmented({TEXT("Actions"),TEXT("Panels"),TEXT("Travel"),TEXT("Spells"),TEXT("Items"),TEXT("Command")},Tab,[this](int32 I){PageInts.Add("Assign.Tab",I);BuildPanel();})];
        TArray<TSharedRef<SWidget>> Rows;
        auto Choice=[&](const FString& Label,const FString& Binding,UTexture2D* Icon=nullptr,UTexture2D* Background=nullptr)
        {
            K::FRow Row;Row.Title=Label;Row.Icon=Icon;Row.IconBackground=Icon?Background:nullptr;Row.bSelected=Binding==Current;if(Row.bSelected)Row.Trailing=TEXT("Current");
            Row.OnTap=[this,Slot,Binding,Done](){AssignHotkey(Slot,Binding);K::Haptic(K::EHaptic::Success);Done();};
            Rows.Add(K::Row(Row));
        };
        FString Footer;
        if(Tab==0)for(const TCHAR* A:PsHotkeyActions)Choice(A,FString(TEXT("Action:"))+A);
        else if(Tab==1)for(const TCHAR* P:PsPanels)Choice(P,FString(TEXT("Panel:"))+P);
        else if(Tab==2)for(const auto& T:PsTravel)Choice(T.Label,FString(TEXT("Cmd:"))+T.Command);
        else if(Tab==3)
        {
            for(int32 Spell:Client->GetSpellBar(Client->GetActiveSpellBar()))if(Spell)
            {const FString Binding=FString::Printf(TEXT("Spell:%d"),Spell);Choice(HotkeyLabel(Binding),Binding,SpellIcon(Spell));}
            Footer=FString::Printf(TEXT("Spells on tab %d. Change the tab in Hotbars or Buffs."),Client->GetActiveSpellBar()+1);
        }
        else if(Tab==4)
        {
            for(int32 I=0;I<18;++I)if(const int32 Guid=Client->GetShortcutObject(I))
            {
                FACEWorldObject Item;const FString Binding=FString::Printf(TEXT("Item:%d"),Guid);
                K::FRow Art;if(Client->GetWorldObject(Guid,Item))PsItemArt(R,Item,Art);
                Choice(HotkeyLabel(Binding),Binding,Art.Icon,Art.IconBackground);
            }
            Footer=TEXT("Items on your item hotbar. Add more in Hotbars.");
        }
        if(Tab==5)
        {
            auto Command=MakeShared<FString>();
            auto Assign=[this,Slot,Command,Done](){const FString C=Command->TrimStartAndEnd();if(C.IsEmpty())return;AssignHotkey(Slot,TEXT("Cmd:")+C);K::Haptic(K::EHaptic::Success);Done();};
            Body->AddSlot().AutoHeight().Padding(16,14,16,6)[K::Text(TEXT("CHAT COMMAND"),K::Font::SectionHeader(),K::Color::Tertiary())];
            Body->AddSlot().AutoHeight()[SNew(SHorizontalBox)
                +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,6,0)[PsField(FString(),TEXT("/command"),[Command](const FString& V){*Command=V;},Assign)]
                +SHorizontalBox::Slot().AutoWidth()[K::Button(TEXT("Assign"),Assign,K::EButton::Primary,true,44)]];
            Body->AddSlot().AutoHeight().Padding(16,8,16,0)[K::Text(TEXT("For example /ls, @heal or *wave*."),K::Font::Footnote(),K::Color::Tertiary(),true)];
        }
        else if(Rows.IsEmpty())Body->AddSlot().AutoHeight()[PsNote(Tab==3?TEXT("This spell tab is empty."):TEXT("Your item hotbar is empty."))];
        else Body->AddSlot().AutoHeight().Padding(0,6,0,0)[K::Section(FString(),Rows,Footer)];
        return Body;
    }

    // ------------------------------------------------------------ Compare: this item against what you wear in its slot
    if(Page=="Compare")
    {
        FACEWorldObject Item;
        if(!Client->GetWorldObject(CompareItem,Item)){Body->AddSlot().AutoHeight()[PsNote(TEXT("That item is no longer available."))];return Body;}
        Subtitle=ACERetailObjectNames::Name(Item);
        const int32 Me=Client->GetPlayerGuid();
        FACEWorldObject WornItem;bool bWorn=false;
        if(Client->GetSession())for(const auto& Pair:Client->GetSession()->GetWorldObjects())
            if(Pair.Value.WielderId==Me && Pair.Value.CurrentWieldedLocation && (Pair.Value.CurrentWieldedLocation & Item.ValidLocations)){WornItem=Pair.Value;bWorn=true;break;}
        auto Request=[this](int32 Guid){if(Guid && !Appraisals.Contains(Guid))Client->SendIdentifyObject(Guid);};
        Request(Item.Guid);if(bWorn)Request(WornItem.Guid);
        const FACEAppraisalInfo* A=Appraisals.Find(Item.Guid);const FACEAppraisalInfo* W=bWorn?Appraisals.Find(WornItem.Guid):nullptr;
        {
            TArray<TSharedRef<SWidget>> Items;
            {K::FRow Row;Row.Title=ACERetailObjectNames::Name(Item);Row.Subtitle=TEXT("This item");PsItemArt(R,Item,Row);Items.Add(K::Row(Row));}
            if(bWorn){K::FRow Row;Row.Title=ACERetailObjectNames::Name(WornItem);Row.Subtitle=TEXT("Worn now");PsItemArt(R,WornItem,Row);Items.Add(K::Row(Row));}
            else{K::FRow Row;Row.Title=TEXT("Nothing worn in that slot");Row.TitleColor=K::Color::Disabled();Items.Add(K::Row(Row));}
            Body->AddSlot().AutoHeight()[K::Section(FString(),Items)];
        }
        auto Buttons=[&]()
        {
            Body->AddSlot().AutoHeight().Padding(0,4)[SNew(SHorizontalBox)
                +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,4,0)[K::Button(TEXT("Wear it"),[this](){if(auto* Bd=PC?PC->GetActionDeckBinder():nullptr)Bd->UseInventoryItem(CompareItem);K::Haptic(K::EHaptic::Success);OpenPanel("Inventory");},K::EButton::Primary)]
                +SHorizontalBox::Slot().FillWidth(1).Padding(4,0,0,0)[K::Button(TEXT("Back to inventory"),[this](){OpenPanel("Inventory");})]];
        };
        if(!A || (bWorn && !W)){Body->AddSlot().AutoHeight()[PsNote(TEXT("Waiting for the appraisal…"))];Buttons();return Body;}
        TArray<TSharedRef<SWidget>> Rows;
        auto Cell=[](const FString& V,FLinearColor C,const FSlateFontInfo& F){return SNew(SBox).WidthOverride(120)[K::Text(V,F,C)];};
        auto Line=[&](const FString& Label,const FString& New,const FString& Old,int32 Better)
        {
            // Better: +1 this item is better, -1 worse, 0 same or unknown.
            K::FRow Row;Row.Title=Label;
            Row.Accessory=SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth()[Cell(New,Better>0?K::Color::Success():Better<0?K::Color::Danger():K::Color::Label(),K::Font::Body())]
                +SHorizontalBox::Slot().AutoWidth()[Cell(Old,K::Color::Secondary(),K::Font::Body())];
            Rows.Add(K::Row(Row));
        };
        {
            K::FRow Row;Row.Title=FString();
            Row.Accessory=SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth()[Cell(TEXT("THIS ITEM"),K::Color::Tertiary(),K::Font::SectionHeader())]
                +SHorizontalBox::Slot().AutoWidth()[Cell(bWorn?TEXT("WORN"):TEXT("NONE"),K::Color::Tertiary(),K::Font::SectionHeader())];
            Rows.Add(K::Row(Row));
        }
        auto Int=[](const FACEAppraisalInfo* I,uint32 Key,bool& Has){const int32* V=I?I->IntProperties.Find(Key):nullptr;Has=V!=nullptr;return V?*V:0;};
        auto Float=[](const FACEAppraisalInfo* I,uint32 Key,bool& Has){const double* V=I?I->FloatProperties.Find(Key):nullptr;Has=V!=nullptr;return V?*V:0.0;};
        auto IntLine=[&](const TCHAR* Label,uint32 Key,bool HigherBetter)
        {
            bool HasA=false,HasW=false;const int32 VA=Int(A,Key,HasA),VW=Int(W,Key,HasW);
            if(!HasA && !HasW)return;
            Line(Label,HasA?FString::FromInt(VA):FString(TEXT("–")),HasW?FString::FromInt(VW):FString(TEXT("–")),!HasA||!HasW||VA==VW?0:((VA>VW)==HigherBetter?1:-1));
        };
        auto PercentLine=[&](const TCHAR* Label,uint32 Key)
        {
            bool HasA=false,HasW=false;const double VA=Float(A,Key,HasA),VW=Float(W,Key,HasW);
            if(!HasA && !HasW)return;
            Line(Label,HasA?FString::Printf(TEXT("%+.0f%%"),(VA-1)*100):FString(TEXT("–")),HasW?FString::Printf(TEXT("%+.0f%%"),(VW-1)*100):FString(TEXT("–")),!HasA||!HasW||FMath::IsNearlyEqual(VA,VW)?0:(VA>VW?1:-1));
        };
        // ACE PropertyInt / PropertyFloat ids (Source/ACE.Entity/Enum/Properties).
        IntLine(TEXT("Armor level"),28,true);
        IntLine(TEXT("Maximum damage"),44,true);
        {
            bool HasA=false,HasW=false;const double VA=Float(A,22,HasA),VW=Float(W,22,HasW);
            if(HasA || HasW)Line(TEXT("Damage variance"),HasA?FString::Printf(TEXT("%.0f%%"),VA*100):FString(TEXT("–")),HasW?FString::Printf(TEXT("%.0f%%"),VW*100):FString(TEXT("–")),!HasA||!HasW||FMath::IsNearlyEqual(VA,VW)?0:(VA<VW?1:-1));
        }
        IntLine(TEXT("Speed (lower is faster)"),49,false);
        PercentLine(TEXT("Attack bonus"),62);
        PercentLine(TEXT("Defense bonus"),29);
        IntLine(TEXT("Wield requirement"),160,false);
        IntLine(TEXT("Arcane lore to use"),109,false);
        IntLine(TEXT("Value"),19,true);
        IntLine(TEXT("Burden"),5,false);
        Body->AddSlot().AutoHeight()[K::Section(TEXT("Compared"),Rows,TEXT("Green is better, red is worse. Appraise the item for its spells and every detail."))];
        Buttons();
        return Body;
    }
    return nullptr;
}

uint64 UACEMobileWidget::RefreshKeySettings(FName Page) const
{
    if(!Client)return 0;
    uint32 H=0;
    auto Mix=[&H](uint32 V){H=HashCombine(H,V);};
    auto Shortcuts=[&](){for(int32 I=0;I<18;++I)Mix(GetTypeHash(Client->GetShortcutObject(I)));};
    auto Bar=[&](int32 Index){Mix(GetTypeHash(Index));for(int32 Spell:Client->GetSpellBar(Index))Mix(GetTypeHash(Spell));};
    if(Page=="Book")
    {
        const FACEBookInfo Book=Client->GetBookInfo();
        Mix(GetTypeHash(Book.BookGuid));Mix(GetTypeHash(Book.CurrentPage));Mix(GetTypeHash(Book.NumPages));Mix(GetTypeHash(Book.bOpen));
        Mix(GetTypeHash(Book.HasPageText(Book.CurrentPage)));Mix(GetTypeHash(Book.Pages.IsValidIndex(Book.CurrentPage)?Book.Pages[Book.CurrentPage].Len():-1));
    }
    else if(Page=="Hotbars")
    {
        // Only the tab on screen: a rebuild would drop the keyboard while a page is being renamed.
        const int32 Tab=PageInts.FindRef("Hotbars.Tab");
        if(Tab==0)
        {
            Shortcuts();
            if(PageInts.FindRef("Hotbars.Pick"))if(const auto S=Client->GetSession())Mix(GetTypeHash(S->GetInventoryDataRevision()));
        }
        else if(Tab==1)Bar(Client->GetActiveSpellBar());
        else return 0;
    }
    else if(Page=="Search"){for(int32 I=0;I<8;++I)Bar(I);}
    else if(Page=="Assign hotkey"){Shortcuts();Bar(Client->GetActiveSpellBar());}
    else return 0;
    return H?H:1;
}
