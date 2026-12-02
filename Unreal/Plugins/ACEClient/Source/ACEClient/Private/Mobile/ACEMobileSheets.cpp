// iPhone touch HUD: pages rebuilt with the iOS-style kit (ACEMobileKit).
// Menu, Quick, Loot and Character. Other pages still use the older layout
// inside the same side sheet (see BuildPanel).
#include "Mobile/ACEMobileWidget.h"
#include "Mobile/ACEMobileKit.h"
#include "Mobile/ACEMobileSettings.h"
#include "ACEPlayerController.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACESession.h"
#include "ACEOpcodes.h"
#include "UI/ACERetailObjectNames.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UI/ACEUIResourceResolver.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Text/STextBlock.h"

namespace K=ACEMobileKit;

UTexture2D* UACEMobileWidget::DatIcon(uint32 ResourceId)const
{
    auto* R=Client?Client->GetUIResourceResolver():nullptr;
    return R && ResourceId?R->ResolveTexture(ResourceId):nullptr;
}

TSharedPtr<SWidget> UACEMobileWidget::BuildKitPage(FName Page,FString& Subtitle,TSharedPtr<SWidget>& Accessory)
{
    if(!Client || !PC)return nullptr;
    auto* B=PC->GetActionDeckBinder();
    auto* Dat=GetGameInstance()->GetSubsystem<UACEDatSubsystem>();
    if(Page=="Map")return BuildMapPage(Subtitle,Accessory);
    auto Body=SNew(SVerticalBox);

    // ------------------------------------------------------------ Menu: Settings-style grouped lists
    if(Page=="Menu")
    {
        // Two columns of grouped rows: AC art on coloured tiles, chevrons for pages.
        bKitWide=true;
        auto* Res=Client->GetUIResourceResolver();
        TMap<FName,UTexture2D*> Art;
        Art.Add("Inventory",DatIcon(0x06004CF7));Art.Add("Character",DatIcon(0x060002C8));Art.Add("Hotbars",DatIcon(0x0600109E));
        Art.Add("Fellowship",DatIcon(0x06004C3B));Art.Add("Allegiance",DatIcon(0x060002C7));Art.Add("Search",DatIcon(0x06001127));
        Art.Add("Cheats",DatIcon(0x060002C5));Art.Add("Quick",DatIcon(0x060002C6));Art.Add("Loot",DatIcon(0x06004CF7));
        for(const auto& Pair:Client->GetSession()->GetWorldObjects())
            if(Pair.Value.WielderId==Client->GetPlayerGuid() && Pair.Value.CurrentWieldedLocation && Res)
            {Art.Add("Equipment",Res->ResolveItemForeground(Pair.Value.IconId,Pair.Value.IconOverlayId,Pair.Value.UiEffects,false,Pair.Value.Structure,Pair.Value.MaxStructure));break;}
        {const auto Known=Client->GetKnownSpells();if(Known.Num()>0)Art.Add("Spellbook",SpellIcon(Known[0]));if(Known.Num()>1)Art.Add("Buffs",SpellIcon(Known.Last()));}
        auto Rows=[&](std::initializer_list<TTuple<FName,const TCHAR*,FLinearColor>> Items)
        {
            TArray<TSharedRef<SWidget>> Out;
            for(const auto& It:Items)
            {
                const FName N=It.Get<0>();
                K::FRow R;R.Title=It.Get<1>();R.bChevron=true;R.IconTint=It.Get<2>();
                R.Icon=Art.FindRef(N);if(!R.Icon)if(const auto* V=ActionVisuals.Find(N))R.Icon=V->Icon.Get();
                R.OnTap=[this,N](){OpenPanel(N);};
                Out.Add(K::Row(R));
            }
            return Out;
        };
        namespace C=K::Color;
        auto Left=SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight()[K::Section(TEXT("You"),Rows({{"Inventory",TEXT("Inventory"),C::Brown()},{"Character",TEXT("Character"),C::Danger()},
                {"Spellbook",TEXT("Spellbook"),C::Indigo()},{"Buffs",TEXT("Buffs"),C::Success()},{"Hotbars",TEXT("Hotbars"),C::Gray()}}))]
            +SVerticalBox::Slot().AutoHeight()[K::Section(TEXT("Tools"),Rows({{"Quick",TEXT("Travel and emotes"),C::Teal()},{"Search",TEXT("Search"),C::Blue()},{"Cheats",TEXT("Cheats"),C::Purple()}}))];
        TArray<TSharedRef<SWidget>> Settings_;
        auto Link=[&](const FString& Label,FLinearColor Tint,uint32 Icon,TFunction<void()> Run){K::FRow R;R.Title=Label;R.bChevron=true;R.IconTint=Tint;R.Icon=DatIcon(Icon);R.OnTap=MoveTemp(Run);Settings_.Add(K::Row(R));};
        Link(TEXT("Options"),C::Gray(),0x06001122,[this](){OpenPanel("Options");});
        Link(TEXT("Video"),C::Blue(),0x06001127,[this](){OpenPanel("Video");});
        Link(TEXT("Combat settings"),C::Danger(),0x06004CEE,[this](){OpenPanel("Combat settings");});
        Link(TEXT("Touch settings"),C::Teal(),0x0600111C,[this](){OpenPanel("Touch settings");});
        Link(TEXT("Edit control layout"),C::Warning(),0x0600111C,[this](){ClosePanel();bEditing=true;SelectedControl=0;CancelTouches();});
        TArray<TSharedRef<SWidget>> Danger;
        {K::FRow R;R.Title=TEXT("Log out");R.TitleColor=C::Danger();R.OnTap=[this](){OpenPanel("Confirm logout");};Danger.Add(K::Row(R));}
        auto Right=SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight()[K::Section(TEXT("World and people"),Rows({{"Map",TEXT("Map"),C::Teal()},{"Loot",TEXT("Loot"),C::Brown()},{"Vendor",TEXT("Vendor"),C::Warning()},{"Trade",TEXT("Trade"),C::Success()},
                {"Salvage",TEXT("Salvage"),C::Gray()},{"Fellowship",TEXT("Fellowship"),C::Pink()},{"Allegiance",TEXT("Allegiance"),C::Purple()}}))]
            +SVerticalBox::Slot().AutoHeight()[K::Section(TEXT("Settings"),Settings_)]
            +SVerticalBox::Slot().AutoHeight()[K::Section(FString(),Danger,TEXT("Long-press Menu for travel and emotes. Long-press Use for every action on your target."))];
        Body->AddSlot().AutoHeight()[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,10,0)[Left]
            +SHorizontalBox::Slot().FillWidth(1).Padding(10,0,0,0)[Right]];
        return Body;
    }

    // ------------------------------------------------------------ Characters (before entering the world)
    if(Page=="Characters")
    {
        Subtitle=Client->GetSession()?Client->GetSession()->GetAccountName():FString();
        const auto Chars=Client->GetCharacters();
        if(!ResumeStatus.IsEmpty())Body->AddSlot().AutoHeight().Padding(16,0,16,10)[K::Text(ResumeStatus,K::Font::Body(),K::Color::Secondary(),true)];
        // Continue where you left off: one big gold button.
        if(Settings)for(const auto& C:Chars)if(C.Name==Settings->LastCharacter && C.DeleteSeconds<=0)
        {Body->AddSlot().AutoHeight().Padding(0,0,0,6)[K::Button(TEXT("Continue as ")+C.Name,[this,Id=C.CharacterId](){K::Haptic(K::EHaptic::Medium);Client->EnterWorld(Id);},K::EButton::Primary,true,56)];break;}
        TArray<TSharedRef<SWidget>> Rows;
        const FLinearColor Tints[]={K::Color::Indigo(),K::Color::Teal(),K::Color::Pink(),K::Color::Warning(),K::Color::Purple(),K::Color::Blue()};
        for(int32 I=0;I<Chars.Num();++I)
        {
            const auto& C=Chars[I];
            K::FRow R;R.Title=C.Name;R.bChevron=C.DeleteSeconds<=0;
            // A coloured monogram tile stands in for a portrait.
            R.Accessory=nullptr;
            if(C.DeleteSeconds>0){R.Subtitle=TEXT("Waiting to be deleted");R.Accessory=K::Button(TEXT("Restore"),[this,Id=C.CharacterId](){Client->GetSession()->RestoreCharacter(Id);},K::EButton::Secondary,true,44);}
            R.OnTap=C.DeleteSeconds>0?TFunction<void()>():TFunction<void()>([this,Id=C.CharacterId](){K::Haptic(K::EHaptic::Medium);Client->EnterWorld(Id);});
            auto Row=K::Row(R);
            const FString Initial=C.Name.TrimChar('+').Left(1).ToUpper();
            Rows.Add(SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16,0,0,0)[SNew(SBox).WidthOverride(40).HeightOverride(40)
                    [K::Material(SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)[K::Text(Initial,K::Font::Headline(),FLinearColor::White)],10,FMargin(0),false,Tints[I%6])]]
                +SHorizontalBox::Slot().FillWidth(1)[Row]);
        }
        const int32 Slots=Client->GetSession()?Client->GetSession()->GetCharacterSlotCount():0;
        if(!Rows.IsEmpty())Body->AddSlot().AutoHeight()[K::Section(TEXT("Your characters"),Rows,FString::Printf(TEXT("%d of %d slots used."),Chars.Num(),Slots))];
        TArray<TSharedRef<SWidget>> More;
        {K::FRow R;R.Title=TEXT("Create a character");R.TitleColor=Chars.Num()<Slots?K::Color::Accent():K::Color::Disabled();R.bChevron=Chars.Num()<Slots;
         if(Chars.Num()<Slots)R.OnTap=[this](){StartCharacterCreation();};More.Add(K::Row(R));}
        {K::FRow R;R.Title=TEXT("Log out of this account");R.TitleColor=K::Color::Danger();R.OnTap=[this](){Client->Logout();};More.Add(K::Row(R));}
        Body->AddSlot().AutoHeight()[K::Section(FString(),More)];
        return Body;
    }

    // ------------------------------------------------------------ Confirm logout (alert)
    if(Page=="Confirm logout")
    {
        Body->AddSlot().AutoHeight().Padding(4,0,4,14)[K::Text(TEXT("You'll return to character selection."),K::Font::Body(),K::Color::Secondary(),true)];
        Body->AddSlot().AutoHeight().Padding(0,3)[K::Button(TEXT("Log out"),[this](){ClosePanel();Client->Logout();},K::EButton::Destructive)];
        Body->AddSlot().AutoHeight().Padding(0,3)[K::Button(TEXT("Cancel"),[this](){ClosePanel();})];
        return Body;
    }

    // ------------------------------------------------------------ Quick: travel and emotes
    if(Page=="Quick")
    {
        TArray<TSharedRef<SWidget>> Travel;
        auto Go=[&](const FString& Label,const FString& Detail,uint32 Icon,TFunction<void()> Run){K::FRow R;R.Title=Label;R.Subtitle=Detail;R.Icon=DatIcon(Icon);R.OnTap=[this,Run](){ClosePanel();Run();};Travel.Add(K::Row(R));};
        Go(TEXT("Lifestone"),TEXT("Recall to the lifestone you last tied to"),0x06004C3B,[this](){Client->SendTeleToLifestone();});
        Go(TEXT("Marketplace"),TEXT("Recall to the Marketplace"),0x06004CF7,[this](){Client->SendTeleToMarketplace();});
        Go(TEXT("House"),TEXT("Recall to your house"),0x060002C4,[this](){RunChatCommand(TEXT("/hr"));});
        Go(TEXT("Mansion"),TEXT("Recall to your allegiance mansion"),0x060002C7,[this](){RunChatCommand(TEXT("/hom"));});
        Go(TEXT("Allegiance hometown"),TEXT("Recall to your allegiance's town"),0x060002C5,[this](){RunChatCommand(TEXT("/ah"));});
        Body->AddSlot().AutoHeight()[K::Section(TEXT("Travel"),Travel)];
        auto Chips=ACEMobileKit::WrapBox(TEXT("ActionsChips"));
        Chips->AddSlot().Padding(3)[K::Chip(TEXT("Sit"),false,[this,B](){ClosePanel();if(B)B->PlayEmoteHotkey(ACEMotion::Sitting,true);})];
        for(const TCHAR* E:{TEXT("wave"),TEXT("bow"),TEXT("cheer"),TEXT("laugh"),TEXT("point"),TEXT("shrug"),TEXT("clap"),TEXT("kneel")})
        {
            FString Label=E;Label[0]=FChar::ToUpper(Label[0]);const FString Pose=FString::Printf(TEXT("*%s*"),E);
            Chips->AddSlot().Padding(3)[K::Chip(Label,false,[this,Pose](){ClosePanel();RunChatCommand(Pose);})];
        }
        Body->AddSlot().AutoHeight().Padding(16,14,16,6)[K::Text(TEXT("EMOTES"),K::Font::SectionHeader(),K::Color::Tertiary())];
        Body->AddSlot().AutoHeight()[Chips];
        return Body;
    }

    // ------------------------------------------------------------ Loot: list with Take all
    if(Page=="Loot")
    {
        const int32 Container=Client->GetOpenExternalContainerGuid();
        FACEWorldObject Corpse;
        if(Container && Client->GetWorldObject(Container,Corpse))Subtitle=ACERetailObjectNames::Name(Corpse);
        if(!Container){Body->AddSlot().AutoHeight().Padding(8)[K::Text(TEXT("Open a corpse or chest to see what's inside."),K::Font::Body(),K::Color::Secondary(),true)];return Body;}
        TArray<FACEWorldObject> Items=Client->GetPackItems(Container);
        Accessory=K::Button(TEXT("Take all"),[this,Items]()
        {
            LootQueue.Reset();for(const auto& I:Items)LootQueue.Add(I.Guid);NextLootAt=0;K::Haptic(K::EHaptic::Success);
        },K::EButton::Primary,!Items.IsEmpty(),44);
        auto* R=Client->GetUIResourceResolver();
        TArray<TSharedRef<SWidget>> Rows;
        for(const auto& Item:Items)
        {
            K::FRow Row;Row.Title=ACERetailObjectNames::Name(Item);
            if(Item.StackSize>1)Row.Subtitle=FString::Printf(TEXT("Stack of %d"),Item.StackSize);
            if(R){Row.IconBackground=R->ResolveItemBackground(Item.ItemType,Item.IconUnderlayId);Row.Icon=R->ResolveItemForeground(Item.IconId,Item.IconOverlayId,Item.UiEffects,false,Item.Structure,Item.MaxStructure);}
            Row.Accessory=K::Button(TEXT("Take"),[this,Guid=Item.Guid,Stack=Item.StackSize](){if(auto* Bd=PC->GetActionDeckBinder())Bd->PickupInventoryAmount(Guid,FMath::Max(1,Stack));},K::EButton::Secondary,true,44);
            Row.OnLongPress=[this,Guid=Item.Guid](){Client->SelectObject(Guid);OpenPanel("Inspect");};
            Rows.Add(K::Row(Row));
        }
        if(Rows.IsEmpty())Body->AddSlot().AutoHeight().Padding(8)[K::Text(TEXT("It's empty."),K::Font::Body(),K::Color::Secondary())];
        else Body->AddSlot().AutoHeight()[K::Section(FString::Printf(TEXT("%d items"),Rows.Num()),Rows,TEXT("Long-press an item to appraise it."))];
        return Body;
    }

    // ------------------------------------------------------------ Inventory: item card + packs grid
    if(Page=="Inventory" && B)
    {
        bKitWide=true;
        const int32 Me=Client->GetPlayerGuid();
        auto* R=Client->GetUIResourceResolver();
        const auto Packs=Client->GetPlayerPacks();
        if(InvPack && !Packs.ContainsByPredicate([this](const auto& P){return P.Guid==InvPack && !IsFocus(P);}))InvPack=0;
        const int32 Open=InvPack?InvPack:Me;
        const auto Items=Client->GetPackItems(Open);
        int32 Burden=0;
        for(const auto& P:Packs){Burden+=P.Burden;for(const auto& I:Client->GetPackItems(P.Guid))Burden+=I.Burden;}
        for(const auto& I:Client->GetPackItems(Me))Burden+=I.Burden;
        // Burden as a share of capacity (150 per point of Strength, as in retail).
        const int32 Capacity=FMath::Max(1,150*Client->GetPlayerVitals().GetAttributeCurrent(1));
        const float Load=float(Burden)/Capacity;
        const int32 Foci=Packs.FilterByPredicate([](const FACEWorldObject& P){return IsFocus(P);}).Num();
        Subtitle=FString::Printf(TEXT("%d %s"),Packs.Num()-Foci+1,Packs.Num()-Foci+1==1?TEXT("pack"):TEXT("packs"));
        if(Foci)Subtitle+=FString::Printf(TEXT(" · %d %s"),Foci,Foci==1?TEXT("focus"):TEXT("foci"));
        Accessory=SNew(SBox).WidthOverride(170).VAlign(VAlign_Center)[SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight()[K::CapsText(FString::Printf(TEXT("Burden %d%%"),FMath::RoundToInt(Load*100)),Load>1?K::Color::Danger():Load>.66f?K::Color::Warning():K::Color::Label(),10.5f)]
            +SVerticalBox::Slot().AutoHeight().Padding(0,4,0,0)[SNew(SBox).HeightOverride(6)[SNew(SOverlay)
                +SOverlay::Slot()[K::Material(SNullWidget::NullWidget,3,FMargin(0),false,K::Color::Fill())]
                +SOverlay::Slot().HAlign(HAlign_Left)[SNew(SBox).WidthOverride(170*FMath::Clamp(Load,0.f,1.f))[K::Material(SNullWidget::NullWidget,3,FMargin(0),false,Load>1?K::Color::Danger():Load>.66f?K::Color::Warning():K::Color::Tertiary())]]]]];
        // Pack strip: each pack shown as itself (its own icon), so you can tell a pouch from a
        // sack at a glance, with how full it is. The main pack uses retail's backpack art.
        auto Strip=ACEMobileKit::WrapBox(TEXT("InventoryPacks"));
        FString OpenName=TEXT("Main pack");int32 OpenCap=102;
        {
            FACEWorldObject MeObj;
            if(Client->GetWorldObject(Me,MeObj) && MeObj.ItemsCapacity>0)OpenCap=MeObj.ItemsCapacity;
        }
        // Pointer-sized on the Mac; a full touch target on iPhone (the strip wraps if it must).
        const float PackSize=ACEMobile::IsDesktopUI()?50.f:58.f;
        // Cap 0 = a focus: it takes a side slot but holds nothing, so it has no meter or count,
        // and choosing it shows its card instead of opening it.
        auto PackCell=[&](int32 Guid,UTexture2D* Bg,UTexture2D* Fg,int32 Count,int32 Cap,const FString& Name)
        {
            if(Cap<=0)
            {
                Strip->AddSlot().Padding(3,3,3,6)[SNew(SVerticalBox)
                    +SVerticalBox::Slot().AutoHeight()[K::GridCell(Bg,Fg,FString(),TAttribute<bool>::CreateLambda([this,Guid](){return InvItem==Guid;}),PackSize,
                        [this,Guid](){InvItem=InvItem==Guid?0:Guid;if(InvItem)Client->SendIdentifyObject(InvItem);RefreshInventoryCard();})]
                    +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,5,0,0)[K::Text(TEXT("Focus"),K::Font::Caption(),K::Color::Secondary())]];
                return;
            }
            const bool bOpen=(Guid==Me?0:Guid)==InvPack;
            const float Fill=FMath::Clamp(float(Count)/FMath::Max(1,Cap),0.f,1.f);
            const FLinearColor MeterColor=Count>=Cap?K::Color::Warning():bOpen?K::Color::Accent():K::Color::Tertiary();
            if(bOpen){OpenName=Name;OpenCap=Cap;}
            Strip->AddSlot().Padding(3,3,3,6)[SNew(SVerticalBox)
                +SVerticalBox::Slot().AutoHeight()[K::GridCell(Bg,Fg,FString(),bOpen,PackSize,
                    [this,Guid,Me](){InvPack=Guid==Me?0:Guid;InvItem=0;BuildPanel();})]
                // A thin fill meter under each pack, amber when it is full.
                +SVerticalBox::Slot().AutoHeight().Padding(0,3,0,0)[SNew(SBox).WidthOverride(PackSize).HeightOverride(4)[SNew(SOverlay)
                    +SOverlay::Slot()[K::Material(SNullWidget::NullWidget,0,FMargin(0),false,K::Color::Fill())]
                    +SOverlay::Slot().HAlign(HAlign_Left)[SNew(SBox).WidthOverride(PackSize*Fill)[K::Material(SNullWidget::NullWidget,0,FMargin(0),false,MeterColor)]]]]
                +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,2,0,0)[K::Text(FString::Printf(TEXT("%d/%d"),Count,Cap),K::Font::Caption(),Count>=Cap?K::Color::Warning():bOpen?K::Color::Label():K::Color::Secondary())]];
        };
        {
            FACEWorldObject MainStyle;MainStyle.ItemType=ACEItemType::Container;
            PackCell(Me,R?R->ResolveItemBackground(MainStyle.ItemType,0):nullptr,R?R->ResolveItemForeground(0x06004CF7u,0,0,false,0,0):nullptr,
                Client->GetPackItems(Me).Num(),OpenCap,TEXT("Main pack"));
        }
        for(const auto& P:Packs)
            PackCell(P.Guid,R?R->ResolveItemBackground(P.ItemType,P.IconUnderlayId):nullptr,
                R?R->ResolveItemForeground(P.IconId,P.IconOverlayId,P.UiEffects,false,P.Structure,P.MaxStructure):nullptr,
                Client->GetPackItems(P.Guid).Num(),P.ItemsCapacity>0?P.ItemsCapacity:IsFocus(P)?0:24,ACERetailObjectNames::Name(P));
        auto Grid=ACEMobileKit::WrapBox(TEXT("InventoryItems"));
        auto Cell=[&](const FACEWorldObject& Item)
        {
            UTexture2D* Bg=R?R->ResolveItemBackground(Item.ItemType,Item.IconUnderlayId):nullptr;
            UTexture2D* Fg=R?R->ResolveItemForeground(Item.IconId,Item.IconOverlayId,Item.UiEffects,false,Item.Structure,Item.MaxStructure):nullptr;
            Grid->AddSlot().Padding(3)[K::GridCell(Bg,Fg,Item.StackSize>1?K::Short(Item.StackSize):FString(),
                TAttribute<bool>::CreateLambda([this,Guid=Item.Guid](){return InvItem==Guid;}),58,
                [this,Guid=Item.Guid](){InvItem=InvItem==Guid?0:Guid;if(InvItem)Client->SendIdentifyObject(InvItem);RefreshInventoryCard();},
                [this,Guid=Item.Guid](){InvItem=Guid;if(auto* Bd=PC->GetActionDeckBinder())Bd->UseInventoryItem(Guid);RefreshInventoryCard();})];
        };
        for(const auto& Item:Items)Cell(Item);
        auto Right=SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,4)[Strip]
            // What is open, in words: the pack's own name and how many slots it has.
            +SVerticalBox::Slot().AutoHeight().Padding(4,0,4,8)[SNew(SHorizontalBox)
                +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Bottom)[K::Text(OpenName,K::Font::Headline(),K::Color::Label())]
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(8,0,0,0)[K::Text(FString::Printf(TEXT("%d of %d slots"),Items.Num(),OpenCap),K::Font::Footnote(),Items.Num()>=OpenCap?K::Color::Warning():K::Color::Secondary())]]
            +SVerticalBox::Slot().AutoHeight()[Grid]
            +SVerticalBox::Slot().AutoHeight().Padding(4,10,4,0)[K::Text(TEXT("Tap an item for its card. Long-press to use or wear it right away."),K::Font::Footnote(),K::Color::Tertiary(),true)];
        // Left: the item card, or what you are wearing (swapped on its own; see RefreshInventoryCard).
        InvLayoutKey=InventoryLayoutKey();
        Body->AddSlot().AutoHeight()[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(.42f).Padding(0,0,12,0)[SAssignNew(InvCardHost,SBox)[BuildInventoryCard()]]
            +SHorizontalBox::Slot().FillWidth(.58f)[Right]];
        return Body;
    }

    // ------------------------------------------------------------ Character: attributes and skills
    if(Page=="Character" && B && Dat)
    {
        const auto V=Client->GetPlayerVitals();
        Subtitle=FString::Printf(TEXT("Level %d · %s XP to spend · %d skill credits"),V.Level,*FText::AsNumber(V.AvailableExperience).ToString(),V.AvailableSkillCredits);
        Body->AddSlot().AutoHeight().Padding(0,0,0,6)[K::Segmented({TEXT("Attributes"),TEXT("Vitals"),TEXT("Skills")},CharacterTab,[this](int32 I){CharacterTab=I;BuildPanel();})];
        auto Cost=[](int64 Xp){return Xp>0?FString::Printf(TEXT("Next: %s XP"),*FText::AsNumber(Xp).ToString()):FString(TEXT("Maximum"));};
        auto StatRow=[&](const FString& Name,UTexture2D* IconTex,int32 Value,int64 One,int64 Ten,TFunction<void(int32)> Raise)
        {
            // Raising can't be undone, so there is no minus: one Raise button (long-press: ten ranks).
            K::FRow R;R.Title=Name;R.Icon=IconTex;R.Subtitle=Cost(One);
            const bool Can=One>0 && V.AvailableExperience>=One;
            auto Raise1=K::Button(TEXT("Raise"),[Raise](){Raise(1);},K::EButton::Secondary,Can,44);
            if(Can && Ten>0 && V.AvailableExperience>=Ten)Raise1=K::Pressable(SNew(SBox).HeightOverride(44).VAlign(VAlign_Center).Padding(FMargin(16,0))[K::Text(TEXT("Raise"),K::Font::Headline(),K::Color::Label())],
                [Raise](){Raise(1);},[Raise](){Raise(10);});
            R.Accessory=SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,12,0)[K::Text(FString::FromInt(Value),K::Font::Headline(),K::Color::Label())]
                +SHorizontalBox::Slot().AutoWidth()[Raise1];
            return K::Row(R);
        };
        if(CharacterTab<2)
        {
            const TCHAR* Names[]={TEXT("Strength"),TEXT("Endurance"),TEXT("Coordination"),TEXT("Quickness"),TEXT("Focus"),TEXT("Self"),TEXT("Health"),TEXT("Stamina"),TEXT("Mana")};
            const int32 Ids[]={1,2,4,3,5,6};
            const uint32 Icons[]={0x060002C8,0x060002C4,0x060002C9,0x060002C6,0x060002C5,0x060002C7,0x06004C3B,0x06004C3C,0x06004C3D};
            TArray<TSharedRef<SWidget>> Attr,Vitals;
            for(int32 I=0;I<9;++I)
            {
                int64 One=0,Ten=0;
                if(I<6){Dat->TryGetAttributeXpToNextRank(V.GetAttributeXpSpent(Ids[I]),One);Dat->TryGetAttributeXpToNextRank(V.GetAttributeXpSpent(Ids[I]),Ten,nullptr,10);}
                else{const int32 Spent=I==6?V.HealthXpSpent:I==7?V.StaminaXpSpent:V.ManaXpSpent;Dat->TryGetVitalXpToNextRank(Spent,One);Dat->TryGetVitalXpToNextRank(Spent,Ten,nullptr,10);}
                auto Row=StatRow(Names[I],DatIcon(Icons[I]),I<6?V.GetAttributeCurrent(Ids[I]):I==6?V.MaxHealth:I==7?V.MaxStamina:V.MaxMana,One,Ten,
                    [this,B,I](int32 Count){B->SelectedAttributeRow=I;B->ActiveSkillTab="AttributePage";B->RaiseSelectedStat(Count);K::Haptic(K::EHaptic::Success);});
                (I<6?Attr:Vitals).Add(Row);
            }
            if(CharacterTab==0)Body->AddSlot().AutoHeight()[K::Section(TEXT("Attributes"),Attr,TEXT("Raise adds one rank; long-press for ten. Spent experience can't be refunded."))];
            else Body->AddSlot().AutoHeight()[K::Section(TEXT("Vitals"),Vitals,TEXT("Raise adds one rank; long-press for ten. Spent experience can't be refunded."))];
        }
        else
        {
            auto Skills=V.Skills;Skills.Sort([](const auto& A,const auto& Bk){return A.Name<Bk.Name;});
            const TCHAR* Groups[]={TEXT("Specialized"),TEXT("Trained"),TEXT("Untrained"),TEXT("Unusable")};
            auto GroupFor=[Dat](const FACESkillInfo& S)->int32
            {
                if(S.SkillId<=0 || S.AdvancementClass==0)return INDEX_NONE;
                if(S.AdvancementClass>=3)return 0;
                if(S.AdvancementClass==2)return 1;
                uint32 Minimum=0;Dat->TryGetSkillMinLevel(S.SkillId,Minimum);return Minimum<=1?2:3;
            };
            for(int32 G=0;G<4;++G)
            {
                TArray<TSharedRef<SWidget>> Rows;
                for(const auto& Skill:Skills)
                {
                    if(GroupFor(Skill)!=G)continue;
                    FString Name;uint32 Did=0;Dat->TryGetSkillInfo(Skill.SkillId,Name,Did);
                    auto Raise=[this,B,Id=Skill.SkillId](int32 Count){B->SelectedSkillId=Id;B->ActiveSkillTab="SkillPage";B->RaiseSelectedStat(Count);K::Haptic(K::EHaptic::Success);};
                    if(Skill.AdvancementClass>=2)
                    {
                        int64 One=0,Ten=0;Dat->TryGetSkillXpToNextRank(Skill.AdvancementClass,Skill.XpSpent,One);Dat->TryGetSkillXpToNextRank(Skill.AdvancementClass,Skill.XpSpent,Ten,nullptr,10);
                        Rows.Add(StatRow(Skill.Name,DatIcon(Did),Skill.Current,One,Ten,Raise));
                    }
                    else
                    {
                        int32 Credits=0;const bool CanTrain=Skill.AdvancementClass==1 && Dat->TryGetSkillTrainedCost(Skill.SkillId,Credits);
                        K::FRow R;R.Title=Skill.Name;R.Icon=DatIcon(Did);
                        if(CanTrain)
                        {
                            R.Subtitle=FString::Printf(TEXT("Train for %d credits"),Credits);
                            R.Accessory=K::Button(TEXT("Train"),[Raise](){Raise(1);},K::EButton::Secondary,V.AvailableSkillCredits>=Credits,44);
                        }
                        Rows.Add(K::Row(R));
                    }
                }
                if(!Rows.IsEmpty())Body->AddSlot().AutoHeight()[K::Section(Groups[G],Rows)];
            }
        }
        return Body;
    }
    return BuildKitPage2(Page,Subtitle,Accessory);
}

TSharedRef<SWidget> UACEMobileWidget::BuildInventoryCard()
{
    FACEWorldObject Item;
    if(InvItem && Client->GetWorldObject(InvItem,Item))return ItemCard(Item);
    auto* R=Client->GetUIResourceResolver();
    const int32 Me=Client->GetPlayerGuid();
    TArray<TSharedRef<SWidget>> Worn;
    // A stable order, head to feet (retail equip-mask bits run that way).
    TArray<const FACEWorldObject*> Wearing;
    for(const auto& Pair:Client->GetSession()->GetWorldObjects())if(Pair.Value.WielderId==Me && Pair.Value.CurrentWieldedLocation)Wearing.Add(&Pair.Value);
    Wearing.Sort([](const FACEWorldObject& A,const FACEWorldObject& B){return A.CurrentWieldedLocation!=B.CurrentWieldedLocation?A.CurrentWieldedLocation<B.CurrentWieldedLocation:A.Guid<B.Guid;});
    for(const FACEWorldObject* Ptr:Wearing)
    {
        const auto& O=*Ptr;
        K::FRow Row;Row.Title=ACERetailObjectNames::Name(O);
        if(R){Row.IconBackground=R->ResolveItemBackground(O.ItemType,O.IconUnderlayId);Row.Icon=R->ResolveItemForeground(O.IconId,O.IconOverlayId,O.UiEffects,false,O.Structure,O.MaxStructure);}
        Row.bChevron=true;Row.OnTap=[this,Guid=O.Guid](){InvItem=Guid;Client->SendIdentifyObject(Guid);RefreshInventoryCard();};
        Worn.Add(K::Row(Row));
    }
    return Worn.IsEmpty()?K::Text(TEXT("You aren't wearing anything."),K::Font::Body(),K::Color::Secondary()):K::Section(TEXT("Worn"),Worn);
}
void UACEMobileWidget::RefreshInventoryCard()
{
    if(Panel=="Inventory" && InvCardHost.IsValid())InvCardHost->SetContent(BuildInventoryCard());
    else BuildPanel();
}
uint32 UACEMobileWidget::InventoryLayoutKey() const
{
    // Everything the inventory window shows outside the card: packs, the open pack's items,
    // what is worn and the burden. When only the card's data changes, the window stays.
    if(!Client || !Client->GetSession())return 0;
    const int32 Me=Client->GetPlayerGuid();
    uint32 Key=GetTypeHash(InvPack);
    auto Mix=[&Key](const FACEWorldObject& O){Key=HashCombine(Key,HashCombine(ItemLookKey(O),HashCombine(GetTypeHash(O.Burden),GetTypeHash(O.ItemsCapacity))));};
    for(const auto& P:Client->GetPlayerPacks()){Mix(P);for(const auto& I:Client->GetPackItems(P.Guid))Mix(I);}
    for(const auto& I:Client->GetPackItems(Me))Mix(I);
    for(const auto& Pair:Client->GetSession()->GetWorldObjects())
        if(Pair.Value.WielderId==Me && Pair.Value.CurrentWieldedLocation)Key=HashCombine(Key,HashCombine(GetTypeHash(Pair.Key),GetTypeHash(Pair.Value.CurrentWieldedLocation)));
    return HashCombine(Key,GetTypeHash(Client->GetPlayerVitals().GetAttributeCurrent(1)));
}
uint32 UACEMobileWidget::ItemLookKey(const FACEWorldObject& O)
{
    // What an item's cell or row shows: which item, its stack, its icon layers and its uses bar.
    uint32 K=HashCombine(GetTypeHash(O.Guid),GetTypeHash(O.StackSize));
    K=HashCombine(K,HashCombine(GetTypeHash(O.IconId),HashCombine(GetTypeHash(O.IconOverlayId),GetTypeHash(O.UiEffects))));
    return HashCombine(K,HashCombine(GetTypeHash(O.Structure),HashCombine(GetTypeHash(O.MaxStructure),GetTypeHash(O.Name))));
}
uint32 UACEMobileWidget::CharacterKey() const
{
    if(!Client)return 0;
    const auto V=Client->GetPlayerVitals();
    uint32 Key=HashCombine(0xC4A2u,HashCombine(GetTypeHash(V.Level),HashCombine(GetTypeHash(V.AvailableExperience),GetTypeHash(V.AvailableSkillCredits))));
    for(int32 Id=1;Id<=6;++Id)Key=HashCombine(Key,HashCombine(GetTypeHash(V.GetAttributeCurrent(Id)),GetTypeHash(V.GetAttributeXpSpent(Id))));
    Key=HashCombine(Key,HashCombine(HashCombine(GetTypeHash(V.MaxHealth),GetTypeHash(V.MaxStamina)),GetTypeHash(V.MaxMana)));
    Key=HashCombine(Key,HashCombine(HashCombine(GetTypeHash(V.HealthXpSpent),GetTypeHash(V.StaminaXpSpent)),GetTypeHash(V.ManaXpSpent)));
    for(const auto& S:V.Skills)Key=HashCombine(Key,HashCombine(HashCombine(GetTypeHash(S.SkillId),GetTypeHash(S.AdvancementClass)),HashCombine(GetTypeHash(S.Current),GetTypeHash(S.XpSpent))));
    return Key?Key:1;
}
uint32 UACEMobileWidget::LootKey() const
{
    if(!Client)return 0;
    const int32 Container=Client->GetOpenExternalContainerGuid();
    uint32 Key=HashCombine(GetTypeHash(Container),0x1007u);
    if(Container)for(const auto& I:Client->GetPackItems(Container))Key=HashCombine(Key,ItemLookKey(I));
    return Key;
}
bool UACEMobileWidget::IsFocus(const FACEWorldObject& O)
{
    // Foci take a side pack slot (RequiresPackSlot) but have no item capacity.
    return O.ItemsCapacity<=0 && (O.ObjectDescriptionFlags & ACEObjectDescFlag::RequiresPackSlot)!=0;
}
TSharedRef<SWidget> UACEMobileWidget::ItemCard(const FACEWorldObject& Item)
{
    auto* R=Client->GetUIResourceResolver();
    auto* B=PC->GetActionDeckBinder();
    UTexture2D* Bg=R?R->ResolveItemBackground(Item.ItemType,Item.IconUnderlayId):nullptr;
    UTexture2D* Fg=R?R->ResolveItemForeground(Item.IconId,Item.IconOverlayId,Item.UiEffects,false,Item.Structure,Item.MaxStructure):nullptr;
    auto Card=SNew(SVerticalBox);
    // Navigation first, apart from the actions: back to the worn list this card replaced.
    Card->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(-4,0,0,6)[K::BackLink(TEXT("Worn items"),[this](){InvItem=0;RefreshInventoryCard();})];
    Card->AddSlot().AutoHeight()[SNew(SHorizontalBox)
        +SHorizontalBox::Slot().AutoWidth()[K::GridCell(Bg,Fg,Item.StackSize>1?FString::FromInt(Item.StackSize):FString(),false,64,[](){},nullptr)]
        +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(10,0,0,0)[SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight()[K::Text(ACERetailObjectNames::Name(Item),K::Font::Headline(),K::Color::Label(),true)]
            +SVerticalBox::Slot().AutoHeight()[K::Text(Item.CurrentWieldedLocation?TEXT("Worn"):Item.StackSize>1?FString::Printf(TEXT("Stack of %d"),Item.StackSize):TEXT("In your pack"),K::Font::Footnote(),K::Color::Secondary())]]];
    // Key numbers from the appraisal (requested when the item was selected).
    TArray<TSharedRef<SWidget>> Stats;
    if(const FACEAppraisalInfo* A=Appraisals.Find(Item.Guid))
    {
        auto Int=[&](const TCHAR* Label,uint32 Key){if(const int32* V=A->IntProperties.Find(Key)){K::FRow Row;Row.Title=Label;Row.Trailing=FText::AsNumber(*V).ToString();Stats.Add(K::Row(Row));}};
        Int(TEXT("Armor level"),28);Int(TEXT("Max damage"),44);Int(TEXT("Speed"),49);Int(TEXT("Wield requirement"),160);Int(TEXT("Arcane lore"),109);Int(TEXT("Value"),19);Int(TEXT("Burden"),5);
        if(const double* D=A->FloatProperties.Find(29)){K::FRow Row;Row.Title=TEXT("Defense bonus");Row.Trailing=FString::Printf(TEXT("%+.0f%%"),(*D-1)*100);Stats.Add(K::Row(Row));}
        if(const double* D=A->FloatProperties.Find(62)){K::FRow Row;Row.Title=TEXT("Attack bonus");Row.Trailing=FString::Printf(TEXT("%+.0f%%"),(*D-1)*100);Stats.Add(K::Row(Row));}
    }
    if(Stats.IsEmpty()){K::FRow Row;Row.Title=TEXT("Appraising...");Row.TitleColor=K::Color::Secondary();Stats.Add(K::Row(Row));}
    Card->AddSlot().AutoHeight().Padding(0,6,0,0)[K::Section(FString(),Stats)];
    // Actions.
    const int32 Guid=Item.Guid;
    auto Actions=SNew(SVerticalBox);
    auto Add=[&](const FString& Label,K::EButton Style,TFunction<void()> Run){Actions->AddSlot().AutoHeight().Padding(0,3)[K::Button(Label,MoveTemp(Run),Style)];};
    const bool Wearable=Item.ValidLocations!=0;
    Add(Item.CurrentWieldedLocation?TEXT("Take off"):Wearable?TEXT("Wear"):TEXT("Use"),K::EButton::Primary,[this,B,Guid](){if(B)B->UseInventoryItem(Guid);K::Haptic(K::EHaptic::Medium);BuildPanel();});
    if(Wearable && !Item.CurrentWieldedLocation)Add(TEXT("Compare with what I wear"),K::EButton::Secondary,[this,Guid](){CompareItem=Guid;OpenPanel("Compare");});
    Add(TEXT("Full appraisal"),K::EButton::Secondary,[this,Guid](){Client->SelectObject(Guid);OpenPanel("Inspect");});
    {
        // Name who gets it (the target bar stays in view beside the window). The card refreshes
        // when the selection changes (Inventory refresh key).
        const FACESelectedObject Sel=Client->GetSelectedObject();
        const bool HasTarget=Sel.Guid && Sel.Guid!=Guid && Sel.Guid!=Client->GetPlayerGuid() && !Sel.Name.IsEmpty();
        const FString Label=HasTarget?FString::Printf(TEXT("Give to %s"),*Sel.Name):FString(TEXT("Give: select someone first"));
        Actions->AddSlot().AutoHeight().Padding(0,3)[K::Button(Label,[this,Guid,Target=Sel.Guid](){Client->SendGiveObjectRequest(Target,Guid,0);InvItem=0;BuildPanel();},K::EButton::Secondary,HasTarget)];
    }
    Add(TEXT("Drop"),K::EButton::Destructive,[this,B,Guid,Stack=Item.StackSize](){if(B)B->DropInventoryAmount(Guid,FMath::Max(1,Stack));InvItem=0;K::Haptic(K::EHaptic::Warning);BuildPanel();});
    Card->AddSlot().AutoHeight().Padding(0,8,0,0)[Actions];
    return Card;
}
