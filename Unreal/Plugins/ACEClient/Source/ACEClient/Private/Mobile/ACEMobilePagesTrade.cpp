// iPhone touch HUD: native iOS-style Vendor, Trade and Salvage pages (ACEMobileKit).
// Data and behaviour follow the VR pages (Private/VR/ACEVRMenuPages.cpp, ACEVRMenuSalvage.cpp);
// carts, trade offers and the salvage list live in UACEUIGameplayBinder.
#include "Mobile/ACEMobileWidget.h"
#include "Mobile/ACEMobileKit.h"
#include "ACEPlayerController.h"
#include "ACEClientSubsystem.h"
#include "ACESession.h"
#include "ACEVendorPricing.h"
#include "ACEInventoryRules.h"
#include "UI/ACERetailObjectNames.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UI/ACEUIResourceResolver.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Layout/SBox.h"

namespace K=ACEMobileKit;

namespace
{
UACEUIGameplayBinder* TradeBinderOf(AACEPlayerController* P){return P?P->GetActionDeckBinder():nullptr;}
FString TradeNum(int64 V){return FText::AsNumber(V).ToString();}
FString TradeCount(int32 N,const TCHAR* One,const TCHAR* Many){return FString::Printf(TEXT("%s %s"),*TradeNum(N),N==1?One:Many);}
FString TradeMoney(int64 V,const FString& Currency){return FString::Printf(TEXT("%s %s"),*TradeNum(V),V==1 && Currency==TEXT("pyreals")?TEXT("pyreal"):*Currency);}
FLinearColor TradeTinted(FLinearColor C,float A=.18f){C.A=A;return C;}
/** Small coloured status pill ("Accepted", "Not accepted"). */
TSharedRef<SWidget> TradePill(const FString& Label,FLinearColor Color,bool bTinted)
{return K::Material(K::Text(Label,K::Font::Caption(),Color),8,FMargin(8,3),false,bTinted?TradeTinted(Color,.2f):K::Color::Fill());}
/** Full-width status banner with a coloured dot. */
TSharedRef<SWidget> TradeBanner(const FString& Label,FLinearColor Color,bool bTinted)
{
    return K::Material(SNew(SHorizontalBox)
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,10,0)[SNew(SBox).WidthOverride(10).HeightOverride(10)[K::Material(SNullWidget::NullWidget,5,FMargin(0),false,Color)]]
        +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[K::Text(Label,K::Font::Callout(),bTinted?Color:K::Color::Secondary(),true)],
        K::ControlRadius,FMargin(14,12),false,bTinted?TradeTinted(Color):K::Color::Fill());
}
/** Section header with a trailing widget (the kit's Section header is text only). */
TSharedRef<SWidget> TradeHeader(const FString& Label,TSharedRef<SWidget> Trailing)
{
    return SNew(SHorizontalBox)
        +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(16,14,8,6)[K::Text(Label.ToUpper(),K::Font::SectionHeader(),K::Color::Tertiary())]
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(0,14,8,6)[Trailing];
}
uint64 TradeMix(uint64 Key,uint64 V){return (Key^V)*0x100000001B3ull;}
}

TSharedPtr<SWidget> UACEMobileWidget::BuildPagesTrade(FName Page,FString& Subtitle,TSharedPtr<SWidget>& Accessory)
{
    if(Page!="Vendor" && Page!="Trade" && Page!="Salvage")return nullptr;
    auto Body=SNew(SVerticalBox);
    auto Note=[&Body](const FString& T){Body->AddSlot().AutoHeight().Padding(8)[K::Text(T,K::Font::Body(),K::Color::Secondary(),true)];};
    if(!Client || !PC){Note(TEXT("Not connected."));return Body;}
    auto* B=PC->GetActionDeckBinder();
    const auto Session=Client->GetSession();
    if(!B || !Session){Note(TEXT("Not connected."));return Body;}
    bKitWide=true;
    const int32 Me=Client->GetPlayerGuid();
    auto* R=Client->GetUIResourceResolver();
    // Item icon, name and stack size on a list row.
    auto Fill=[R](K::FRow& Row,const FACEWorldObject& I,bool bOffered)
    {
        Row.Title=ACERetailObjectNames::Name(I);
        if(I.StackSize>1)Row.Subtitle=FString::Printf(TEXT("Stack of %s"),*TradeNum(I.StackSize));
        if(R){Row.IconBackground=R->ResolveItemBackground(I.ItemType,I.IconUnderlayId);Row.Icon=R->ResolveItemForeground(I.IconId,I.IconOverlayId,I.UiEffects,bOffered,I.Structure,I.MaxStructure);}
    };
    auto Inspect=[this](int32 Guid){return [this,Guid](){if(Client){Client->SelectObject(Guid);OpenPanel("Inspect");}};};
    auto Empty=[](const FString& T){K::FRow Row;Row.Title=T;Row.TitleColor=K::Color::Secondary();return K::Row(Row);};
    // Pack picker shared by Sell, Trade and Salvage: main pack plus side packs.
    auto PackPicker=[this,Me](FName Key,int32& OutPack)->TSharedRef<SWidget>
    {
        const auto Packs=Client->GetPlayerPacks();
        const int32 Sel=FMath::Clamp(PageInts.FindRef(Key),0,Packs.Num());
        OutPack=Sel==0?Me:Packs[Sel-1].Guid;
        if(Packs.IsEmpty())return SNullWidget::NullWidget;
        TArray<FString> Tabs={Packs.Num()>3?TEXT("Main"):TEXT("Main pack")};
        for(int32 I=0;I<Packs.Num();++I)Tabs.Add(Packs.Num()>3?FString::FromInt(I+1):FString::Printf(TEXT("Pack %d"),I+1));
        return SNew(SBox).Padding(FMargin(0,0,0,4))[K::Segmented(Tabs,Sel,[this,Key](int32 I){PageInts.Add(Key,I);K::Haptic(K::EHaptic::Selection);BuildPanel();})];
    };
    auto Columns=[&Body](TSharedRef<SWidget> Left,TSharedRef<SWidget> Right,float LeftShare)
    {
        Body->AddSlot().AutoHeight()[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(LeftShare).Padding(0,0,12,0)[Left]
            +SHorizontalBox::Slot().FillWidth(1-LeftShare)[Right]];
    };

    // ------------------------------------------------------------ Vendor: buy and sell
    if(Page=="Vendor")
    {
        const int32 Vendor=Client->GetOpenVendorGuid();
        if(!Vendor){Note(TEXT("Talk to a merchant to buy or sell."));return Body;}
        const bool bPyreals=Session->VendorUsesPyreals();
        const FString Currency=bPyreals?FString(TEXT("pyreals")):Session->GetVendorCurrencyName().IsEmpty()?FString(TEXT("currency")):Session->GetVendorCurrencyName();
        const int64 Pyreals=FMath::Max(0,Client->GetPlayerVitalsView().StatQualityInts.FindRef(20));
        const int64 Funds=Session->GetVendorPurchaseFunds();
        FACEWorldObject VendorObj;
        const FString VendorName=Client->GetWorldObject(Vendor,VendorObj)?ACERetailObjectNames::Name(VendorObj):FString(TEXT("Merchant"));
        Subtitle=FString::Printf(TEXT("%s · You have %s"),*VendorName,*TradeMoney(Pyreals,TEXT("pyreals")));
        if(!bPyreals)Subtitle+=FString::Printf(TEXT(" and %s"),*TradeMoney(Funds,Currency));
        const bool bSelling=PageInts.FindRef("VendorTab")==1;
        Body->AddSlot().AutoHeight().Padding(0,0,0,6)[K::Segmented({TEXT("Buy"),TEXT("Sell")},bSelling?1:0,[this](int32 I){PageInts.Add("VendorTab",I);K::Haptic(K::EHaptic::Selection);BuildPanel();})];
        const auto& Stock=Session->GetVendorMerchandise();
        if(!bSelling)
        {
            // Stock, grouped like the retail filter list, each with Add or a quantity stepper.
            auto CartQty=[B](int32 G){const auto* P=B->VendorBuyCart.FindByPredicate([G](const TPair<int32,int32>& E){return E.Value==G;});return P?P->Key:0;};
            auto SetQty=[this](int32 Guid,int32 Qty)
            {
                auto* Bd=TradeBinderOf(PC);if(!Bd)return;
                auto& Cart=Bd->VendorBuyCart;
                if(auto* E=Cart.FindByPredicate([Guid](const TPair<int32,int32>& P){return P.Value==Guid;})){if(Qty>0)E->Key=Qty;else Cart.RemoveAll([Guid](const TPair<int32,int32>& P){return P.Value==Guid;});}
                else if(Qty>0)Cart.Emplace(Qty,Guid);
                Bd->RefreshVendorOverlays();K::Haptic(K::EHaptic::Selection);BuildPanel();
            };
            auto GroupOf=[](const FACEWorldObject& I)->int32
            {
                const int32 T=I.ItemType;
                if(T&(ACEItemType::MeleeWeapon|ACEItemType::MissileWeapon|ACEItemType::Caster))return 0;
                if(T&(ACEItemType::Armor|ACEItemType::Clothing))return 1;
                if(T&ACEItemType::Jewelry)return 2;
                if(T&ACEItemType::SpellComponents)return 3;
                if(T&ACEItemType::Food)return 4;
                if(T&(ACEItemType::Gem|ACEItemType::ManaStone))return 5;
                return 6;
            };
            const TCHAR* Groups[]={TEXT("Weapons and casters"),TEXT("Armor and clothing"),TEXT("Jewelry"),TEXT("Spell components"),TEXT("Food and drink"),TEXT("Gems and mana stones"),TEXT("Other")};
            const float SellRate=Client->GetVendorSellRate();
            auto Left=SNew(SVerticalBox);
            for(int32 G=0;G<7;++G)
            {
                TArray<TSharedRef<SWidget>> Rows;
                for(const auto& S:Stock)
                {
                    if(GroupOf(S)!=G)continue;
                    K::FRow Row;Fill(Row,S,false);
                    const int32 Limit=B->GetVendorPurchaseLimit(S.Guid),Q=CartQty(S.Guid),Guid=S.Guid;
                    Row.Subtitle=FString::Printf(TEXT("%s each"),*TradeMoney(ACEVendorPricing::VendorSellCost(S,1,SellRate),Currency));
                    if(S.VendorQuantityAvailable>=0)Row.Subtitle+=FString::Printf(TEXT(" · %s left"),*TradeNum(S.VendorQuantityAvailable));
                    Row.bSelected=Q>0;
                    if(Q>0 && Limit>1)Row.Accessory=K::Stepper(TradeNum(Q),[SetQty,Guid,Q](){SetQty(Guid,Q-1);},[SetQty,Guid,Q,Limit](){SetQty(Guid,FMath::Min(Limit,Q+1));},
                        true,Q<Limit,[SetQty,Guid,Q,Limit](){SetQty(Guid,FMath::Min(Limit,Q+10));});
                    else if(Q>0)Row.Accessory=K::Button(TEXT("Remove"),[SetQty,Guid](){SetQty(Guid,0);},K::EButton::Plain,true,44);
                    else Row.Accessory=K::Button(TEXT("Add"),[SetQty,Guid](){SetQty(Guid,1);},K::EButton::Secondary,Limit>0,44);
                    Row.OnLongPress=Inspect(Guid);
                    Rows.Add(K::Row(Row));
                }
                if(!Rows.IsEmpty())Left->AddSlot().AutoHeight()[K::Section(Groups[G],Rows)];
            }
            if(Stock.IsEmpty())Left->AddSlot().AutoHeight()[K::Section(FString(),{Empty(TEXT("This merchant has nothing for sale."))})];
            else Left->AddSlot().AutoHeight().Padding(16,0,16,8)[K::Text(TEXT("Long-press an item to appraise it. Long-press + to add ten."),K::Font::Footnote(),K::Color::Tertiary(),true)];
            // Cart and total.
            TArray<TSharedRef<SWidget>> CartRows;int64 Total=0;
            for(const auto& E:B->VendorBuyCart)
            {
                FACEWorldObject Item;
                if(const FACEWorldObject* S=Stock.FindByPredicate([&E](const FACEWorldObject& O){return O.Guid==E.Value;}))Item=*S;
                else if(!Client->GetWorldObject(E.Value,Item))continue;
                const uint32 Price=ACEVendorPricing::VendorSellCost(Item,E.Key,SellRate);Total+=Price;
                K::FRow Row;Fill(Row,Item,false);
                Row.Subtitle=FString::Printf(TEXT("%s for %s"),*TradeNum(E.Key),*TradeMoney(Price,Currency));
                Row.Accessory=K::Button(TEXT("Remove"),[SetQty,Guid=E.Value](){SetQty(Guid,0);},K::EButton::Plain,true,44);
                CartRows.Add(K::Row(Row));
            }
            const bool bCanAfford=Total<=Funds;
            auto Right=SNew(SVerticalBox);
            if(CartRows.IsEmpty())CartRows.Add(Empty(TEXT("Your cart is empty")));
            Right->AddSlot().AutoHeight()[K::Section(TEXT("Cart"),CartRows,B->VendorBuyCart.IsEmpty()?TEXT("Tap Add on an item to put it in your cart."):FString())];
            Right->AddSlot().AutoHeight().Padding(0,0,0,4)[K::Button(Total>0?FString::Printf(TEXT("Buy for %s"),*TradeMoney(Total,Currency)):FString(TEXT("Buy")),[this]()
            {
                auto* Bd=TradeBinderOf(PC);if(!Bd)return;
                Bd->BuyVendorCart();K::Haptic(Bd->VendorBuyCart.IsEmpty()?K::EHaptic::Success:K::EHaptic::Error);BuildPanel();
            },K::EButton::Primary,!B->VendorBuyCart.IsEmpty() && bCanAfford)];
            if(!bCanAfford)Right->AddSlot().AutoHeight().Padding(16,4,16,4)[K::Text(FString::Printf(TEXT("You need %s more."),*TradeMoney(Total-Funds,Currency)),K::Font::Footnote(),K::Color::Danger(),true)];
            if(!B->VendorBuyCart.IsEmpty())Right->AddSlot().AutoHeight()[K::Button(TEXT("Empty cart"),[this]()
            {if(auto* Bd=TradeBinderOf(PC)){Bd->VendorBuyCart.Reset();Bd->RefreshVendorOverlays();}K::Haptic(K::EHaptic::Light);BuildPanel();},K::EButton::Plain)];
            Columns(Left,Right,.58f);
            return Body;
        }
        // Sell: your packs on the left, the staged sale on the right.
        const float BuyRate=Client->GetVendorBuyRate();
        auto Staged=[B](int32 G){return B->VendorSellCart.ContainsByPredicate([G](const TPair<int32,int32>& E){return E.Value==G;});};
        auto Unstage=[this](int32 Guid){if(auto* Bd=TradeBinderOf(PC)){Bd->VendorSellCart.RemoveAll([Guid](const TPair<int32,int32>& E){return E.Value==Guid;});Bd->RefreshVendorOverlays();}K::Haptic(K::EHaptic::Light);BuildPanel();};
        int32 Pack=Me;
        auto Left=SNew(SVerticalBox);
        Left->AddSlot().AutoHeight()[PackPicker("VendorSellPack",Pack)];
        TArray<TSharedRef<SWidget>> Rows;
        for(const auto& Item:Client->GetPackItems(Pack))
        {
            const int32 Guid=Item.Guid,Stack=FMath::Max(1,Item.StackSize);
            const bool bIn=Staged(Guid),bCan=B->CanStageVendorSellItem(Guid);
            K::FRow Row;Fill(Row,Item,bIn);
            Row.Subtitle=bCan||bIn?FString::Printf(TEXT("Sells for %s"),*TradeMoney(ACEVendorPricing::VendorBuyPayout(Item,Stack,BuyRate),TEXT("pyreals"))):FString(TEXT("This merchant won't buy it"));
            Row.bSelected=bIn;
            Row.Accessory=bIn?K::Button(TEXT("Remove"),[Unstage,Guid](){Unstage(Guid);},K::EButton::Plain,true,44)
                :K::Button(TEXT("Add"),[this,Guid,Stack](){if(auto* Bd=TradeBinderOf(PC))Bd->AddInventoryGuidToVendorSellCart(Guid,Stack);K::Haptic(K::EHaptic::Selection);BuildPanel();},K::EButton::Secondary,bCan,44);
            Row.OnLongPress=Inspect(Guid);
            Rows.Add(K::Row(Row));
        }
        if(Rows.IsEmpty())Rows.Add(Empty(TEXT("This pack is empty")));
        Left->AddSlot().AutoHeight()[K::Section(TEXT("Your items"),Rows,TEXT("Long-press an item to appraise it."))];
        Left->AddSlot().AutoHeight()[K::Button(TEXT("Add everything this merchant buys"),[this,Pack](){if(auto* Bd=TradeBinderOf(PC))Bd->AddInventoryGuidToVendorSellCart(Pack);K::Haptic(K::EHaptic::Selection);BuildPanel();},
            K::EButton::Secondary,B->CanStageVendorSellItem(Pack))];
        TArray<TSharedRef<SWidget>> SaleRows;int64 Total=0;
        for(const auto& E:B->VendorSellCart)
        {
            FACEWorldObject Item;if(!Client->GetWorldObject(E.Value,Item))continue;
            const int32 Price=ACEVendorPricing::VendorBuyPayout(Item,E.Key,BuyRate);Total+=Price;
            K::FRow Row;Fill(Row,Item,true);
            Row.Subtitle=FString::Printf(TEXT("%s for %s"),*TradeNum(E.Key),*TradeMoney(Price,TEXT("pyreals")));
            Row.Accessory=K::Button(TEXT("Remove"),[Unstage,Guid=E.Value](){Unstage(Guid);},K::EButton::Plain,true,44);
            SaleRows.Add(K::Row(Row));
        }
        auto Right=SNew(SVerticalBox);
        if(SaleRows.IsEmpty())SaleRows.Add(Empty(TEXT("Nothing to sell yet")));
        Right->AddSlot().AutoHeight()[K::Section(TEXT("To sell"),SaleRows,B->VendorSellCart.IsEmpty()?TEXT("Tap Add on an item to sell it."):FString())];
        Right->AddSlot().AutoHeight().Padding(0,0,0,4)[K::Button(Total>0?FString::Printf(TEXT("Sell for %s"),*TradeMoney(Total,TEXT("pyreals"))):FString(TEXT("Sell")),[this]()
        {
            auto* Bd=TradeBinderOf(PC);if(!Bd)return;
            Bd->SellVendorCart(false);K::Haptic(Bd->VendorSellCart.IsEmpty()?K::EHaptic::Success:K::EHaptic::Error);BuildPanel();
        },K::EButton::Primary,!B->VendorSellCart.IsEmpty())];
        if(!B->VendorSellCart.IsEmpty())Right->AddSlot().AutoHeight()[K::Button(TEXT("Clear list"),[this]()
        {if(auto* Bd=TradeBinderOf(PC)){Bd->VendorSellCart.Reset();Bd->VendorSellSelectedGuid=0;Bd->RefreshVendorOverlays();}K::Haptic(K::EHaptic::Light);BuildPanel();},K::EButton::Plain)];
        Columns(Left,Right,.58f);
        return Body;
    }

    // ------------------------------------------------------------ Trade: player to player
    if(Page=="Trade")
    {
        const int32 Partner=Client->GetTradePartnerGuid();
        if(!Partner)
        {
            const auto Sel=Client->GetSelectedObject();
            FACEWorldObject Target;
            const bool bPlayer=Sel.Guid && Sel.Guid!=Me && Client->GetWorldObject(Sel.Guid,Target) && Target.bIsPlayer;
            Note(TEXT("You aren't trading with anyone. Select a player in the world, then start a trade."));
            Body->AddSlot().AutoHeight().Padding(0,8)[K::Button(bPlayer?FString::Printf(TEXT("Trade with %s"),*Target.Name):FString(TEXT("Select a player first")),
                [this,Guid=Sel.Guid](){if(Client){Client->SendOpenTrade(Guid);K::Haptic(K::EHaptic::Medium);}},K::EButton::Primary,bPlayer)];
            return Body;
        }
        FACEWorldObject PartnerObj;
        const FString Them=Client->GetWorldObject(Partner,PartnerObj) && !PartnerObj.Name.IsEmpty()?PartnerObj.Name:FString(TEXT("Your partner"));
        Subtitle=FString::Printf(TEXT("With %s"),*Them);
        const bool bMine=Client->HasAcceptedTrade(),bTheirs=Client->HasPartnerAcceptedTrade();
        const auto SelfItems=Client->GetTradeSelfItems(),TheirItems=Client->GetTradePartnerItems();
        if(bMine && bTheirs)Body->AddSlot().AutoHeight().Padding(0,0,0,8)[TradeBanner(TEXT("You both accepted. Completing the trade..."),K::Color::Success(),true)];
        else if(bMine)Body->AddSlot().AutoHeight().Padding(0,0,0,8)[TradeBanner(FString::Printf(TEXT("You accepted. Waiting for %s."),*Them),K::Color::Success(),true)];
        else if(bTheirs)Body->AddSlot().AutoHeight().Padding(0,0,0,8)[TradeBanner(FString::Printf(TEXT("%s accepted. Check their offer, then accept."),*Them),K::Color::Success(),true)];
        else Body->AddSlot().AutoHeight().Padding(0,0,0,8)[TradeBanner(TEXT("Add items, then accept when both offers look right. Any change clears acceptance."),K::Color::Tertiary(),false)];
        auto Offer=[&](const FString& Title,const TArray<int32>& Guids,bool bAccepted,bool bSelf)->TSharedRef<SWidget>
        {
            TArray<TSharedRef<SWidget>> Rows;
            for(int32 Guid:Guids)
            {
                FACEWorldObject Item;if(!Client->GetWorldObject(Guid,Item))continue;
                K::FRow Row;Fill(Row,Item,bSelf);Row.OnLongPress=Inspect(Guid);
                if(!bSelf){Row.bChevron=true;Row.OnTap=Inspect(Guid);}
                Rows.Add(K::Row(Row));
            }
            if(Rows.IsEmpty())Rows.Add(Empty(TEXT("Nothing offered yet")));
            return SNew(SVerticalBox)
                +SVerticalBox::Slot().AutoHeight()[TradeHeader(Title,TradePill(bAccepted?TEXT("Accepted"):TEXT("Not accepted"),bAccepted?K::Color::Success():K::Color::Secondary(),bAccepted))]
                +SVerticalBox::Slot().AutoHeight()[K::Section(FString(),Rows)];
        };
        auto Left=SNew(SVerticalBox);
        Left->AddSlot().AutoHeight()[Offer(TEXT("Your offer"),SelfItems,bMine,true)];
        const bool bAdding=PageInts.FindRef("TradeAdd")!=0;
        Left->AddSlot().AutoHeight().Padding(0,0,0,4)[K::Button(bAdding?TEXT("Done adding"):TEXT("Add item"),[this,bAdding](){PageInts.Add("TradeAdd",bAdding?0:1);K::Haptic(K::EHaptic::Light);BuildPanel();},bAdding?K::EButton::Plain:K::EButton::Secondary)];
        if(bAdding)
        {
            // Your packs: everything you own that isn't already offered.
            int32 Pack=Me;
            Left->AddSlot().AutoHeight().Padding(0,6,0,0)[PackPicker("TradePack",Pack)];
            TArray<TSharedRef<SWidget>> Rows;
            for(const auto& Item:Client->GetPackItems(Pack))
            {
                if(SelfItems.Contains(Item.Guid))continue;
                K::FRow Row;Fill(Row,Item,false);
                if(Item.Attuned)Row.Subtitle=TEXT("Attuned: can't be traded");
                Row.Accessory=K::Button(TEXT("Add"),[this,Guid=Item.Guid,Stack=FMath::Max(1,Item.StackSize)]()
                {if(auto* Bd=TradeBinderOf(PC))Bd->AddInventoryGuidToTrade(Guid,Stack);K::Haptic(K::EHaptic::Success);BuildPanel();},K::EButton::Secondary,Item.Attuned==0,44);
                Row.OnLongPress=Inspect(Item.Guid);
                Rows.Add(K::Row(Row));
            }
            if(Rows.IsEmpty())Rows.Add(Empty(TEXT("Nothing here to offer")));
            Left->AddSlot().AutoHeight()[K::Section(TEXT("From your packs"),Rows,TEXT("Whole stacks are offered."))];
        }
        auto Right=SNew(SVerticalBox);
        Right->AddSlot().AutoHeight()[Offer(FString::Printf(TEXT("%s's offer"),*Them),TheirItems,bTheirs,false)];
        Columns(Left,Right,.5f);
        // Accept (gold) or withdraw, clear, and decline (red).
        Body->AddSlot().AutoHeight().Padding(0,8,0,0)[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,6,0)[bMine
                ?K::Button(TEXT("Withdraw acceptance"),[this](){if(Client)Client->SendDeclineTrade();K::Haptic(K::EHaptic::Light);},K::EButton::Secondary)
                :K::Button(TEXT("Accept trade"),[this](){if(Client)Client->SendAcceptTrade();K::Haptic(K::EHaptic::Success);},K::EButton::Primary)]
            +SHorizontalBox::Slot().FillWidth(1).Padding(6,0)[K::Button(TEXT("Clear my offer"),[this](){if(Client)Client->SendResetTrade();K::Haptic(K::EHaptic::Light);},K::EButton::Secondary,!SelfItems.IsEmpty())]
            +SHorizontalBox::Slot().FillWidth(1).Padding(6,0,0,0)[K::Button(TEXT("Decline and close"),[this](){if(Client)Client->SendCloseTrade();K::Haptic(K::EHaptic::Warning);PageInts.Remove("TradeAdd");ClosePanel();},K::EButton::Destructive)]];
        return Body;
    }

    // ------------------------------------------------------------ Salvage: Ust
    const int32 Tool=B->OpenSalvageToolGuid;
    if(!Tool)
    {
        TArray<TSharedRef<SWidget>> Rows;
        for(const auto& Item:Client->GetWorldObjects())
        {
            if(!Client->IsOwnedInventoryItem(Item) || ACEInventoryRules::DetermineOwnedUse(Item,Me)!=EACEOwnedItemUse::Salvage)continue;
            K::FRow Row;Fill(Row,Item,false);
            Row.Accessory=K::Button(TEXT("Use"),[this,Guid=Item.Guid](){if(auto* Bd=TradeBinderOf(PC))Bd->UseInventoryItem(Guid);K::Haptic(K::EHaptic::Medium);BuildPanel();},K::EButton::Primary,true,44);
            Rows.Add(K::Row(Row));
        }
        Note(TEXT("Use an Ust to open the salvage tool."));
        if(Rows.IsEmpty())Rows.Add(Empty(TEXT("You don't have an Ust")));
        Body->AddSlot().AutoHeight()[K::Section(TEXT("Your Usts"),Rows,TEXT("Usts are sold by tinkers and trade vendors."))];
        return Body;
    }
    FACEWorldObject ToolObj;
    Subtitle=Client->GetWorldObject(Tool,ToolObj)?ACERetailObjectNames::Name(ToolObj):FString(TEXT("Salvage tool"));
    const auto& Queue=B->SalvageQueueGuids;
    // Left: the salvage list, the bags it will make, and the Salvage action.
    auto Left=SNew(SVerticalBox);
    TArray<TSharedRef<SWidget>> QueueRows;
    TMap<int32,int32> Materials;
    for(int32 Guid:Queue)
    {
        FACEWorldObject Item;if(!Client->GetWorldObject(Guid,Item))continue;
        ++Materials.FindOrAdd(Item.MaterialType);
        K::FRow Row;Fill(Row,Item,true);
        Row.Subtitle=ACERetailObjectNames::GetMaterialTypeName(Item.MaterialType);
        Row.Accessory=K::Button(TEXT("Remove"),[this,Guid](){if(auto* Bd=TradeBinderOf(PC))Bd->RemoveItemFromSalvageQueue(Guid);K::Haptic(K::EHaptic::Light);BuildPanel();},K::EButton::Plain,true,44);
        Row.OnLongPress=Inspect(Guid);
        QueueRows.Add(K::Row(Row));
    }
    if(QueueRows.IsEmpty())QueueRows.Add(Empty(TEXT("Nothing added yet")));
    Left->AddSlot().AutoHeight()[K::Section(FString::Printf(TEXT("To salvage (%d)"),Queue.Num()),QueueRows)];
    if(!Materials.IsEmpty())
    {
        TArray<TSharedRef<SWidget>> Results;
        for(const auto& M:Materials)
        {
            K::FRow Row;Row.Title=FString::Printf(TEXT("%s salvage"),ACERetailObjectNames::GetMaterialTypeName(M.Key));
            Row.Trailing=FString::Printf(TEXT("From %s"),*TradeCount(M.Value,TEXT("item"),TEXT("items")));
            Results.Add(K::Row(Row));
        }
        Left->AddSlot().AutoHeight()[K::Section(TEXT("You'll get"),Results,TEXT("Each material goes into its own bag. The amount depends on your Salvaging skill."))];
    }
    Left->AddSlot().AutoHeight().Padding(0,0,0,4)[K::Button(Queue.IsEmpty()?FString(TEXT("Salvage")):FString::Printf(TEXT("Salvage %s"),*TradeCount(Queue.Num(),TEXT("item"),TEXT("items"))),[this]()
    {if(auto* Bd=TradeBinderOf(PC))Bd->SubmitSalvageQueue();K::Haptic(K::EHaptic::Success);BuildPanel();},K::EButton::Primary,!Queue.IsEmpty())];
    Left->AddSlot().AutoHeight().Padding(16,2,16,6)[K::Text(TEXT("Salvaged items are destroyed."),K::Font::Footnote(),K::Color::Danger(),true)];
    if(!Queue.IsEmpty())Left->AddSlot().AutoHeight()[K::Button(TEXT("Clear list"),[this]()
    {if(auto* Bd=TradeBinderOf(PC)){Bd->SalvageQueueGuids.Reset();Bd->SalvageMaterialType=0;Bd->SetSalvageScrollOffset(0);}K::Haptic(K::EHaptic::Light);BuildPanel();},K::EButton::Plain)];
    // Results so far: salvage bags in your packs.
    TArray<TSharedRef<SWidget>> Bags;
    for(const auto& Item:Client->GetWorldObjects())
    {
        if(!(uint32(Item.ItemType)&0x40000000u) || !Client->IsOwnedInventoryItem(Item))continue; // TinkeringMaterial
        K::FRow Row;Fill(Row,Item,false);
        if(Item.Structure>0)Row.Subtitle=TradeCount(Item.Structure,TEXT("unit"),TEXT("units"));
        Row.OnLongPress=Inspect(Item.Guid);
        Bags.Add(K::Row(Row));
    }
    if(!Bags.IsEmpty())Left->AddSlot().AutoHeight()[K::Section(TEXT("Your salvage"),Bags)];
    Left->AddSlot().AutoHeight()[K::Button(TEXT("Close salvage tool"),[this](){if(auto* Bd=TradeBinderOf(PC))Bd->HideSalvagePanel();ClosePanel();},K::EButton::Plain)];
    // Right: what in the chosen pack can be salvaged.
    auto Right=SNew(SVerticalBox);
    int32 Pack=Me;
    Right->AddSlot().AutoHeight()[PackPicker("SalvagePack",Pack)];
    TArray<TSharedRef<SWidget>> Rows;
    for(const auto& Item:Client->GetPackItems(Pack))
    {
        if(!B->CanAddItemToSalvageQueue(Item.Guid))continue;
        K::FRow Row;Fill(Row,Item,false);
        Row.Subtitle=ACERetailObjectNames::GetMaterialTypeName(Item.MaterialType);
        Row.Accessory=K::Button(TEXT("Add"),[this,Guid=Item.Guid](){if(auto* Bd=TradeBinderOf(PC))Bd->AddItemToSalvageQueue(Guid);K::Haptic(K::EHaptic::Selection);BuildPanel();},K::EButton::Secondary,true,44);
        Row.OnLongPress=Inspect(Item.Guid);
        Rows.Add(K::Row(Row));
    }
    if(Rows.IsEmpty())Rows.Add(Empty(TEXT("Nothing here can be salvaged")));
    Right->AddSlot().AutoHeight()[K::Section(TEXT("Can be salvaged"),Rows,TEXT("Only items you carry that aren't worn, retained or already tinkered past their limit."))];
    Right->AddSlot().AutoHeight()[K::Button(TEXT("Add everything in this pack"),[this,Pack](){if(auto* Bd=TradeBinderOf(PC))Bd->AddItemToSalvageQueue(Pack);K::Haptic(K::EHaptic::Selection);BuildPanel();},
        K::EButton::Secondary,B->CanAddItemToSalvageQueue(Pack))];
    Columns(Left,Right,.5f);
    return Body;
}

uint64 UACEMobileWidget::RefreshKeyTrade(FName Page) const
{
    if(Page!="Vendor" && Page!="Trade" && Page!="Salvage")return 0;
    if(!Client)return 0;
    const auto Session=Client->GetSession();
    auto* B=TradeBinderOf(PC);
    uint64 Key=TradeMix(0xcbf29ce484222325ull,GetTypeHash(Page));
    // Your items as shown, not the inventory revision (which moves on every mana tick).
    Key=TradeMix(Key,InventoryLayoutKey());
    if(Page=="Vendor")
    {
        Key=TradeMix(Key,uint32(Client->GetOpenVendorGuid()));
        if(Session)
        {
            Key=TradeMix(Key,uint32(Session->GetVendorPurchaseFunds()));
            Key=TradeMix(Key,uint32(Session->GetPlayerVitals().StatQualityInts.FindRef(20)));
            for(const auto& S:Session->GetVendorMerchandise()){Key=TradeMix(Key,uint32(S.Guid));Key=TradeMix(Key,uint32(S.VendorQuantityAvailable));Key=TradeMix(Key,uint32(S.Value));}
        }
        if(B)
        {
            Key=TradeMix(Key,uint32(B->OpenVendorGuid));
            for(const auto& E:B->VendorBuyCart){Key=TradeMix(Key,uint32(E.Value));Key=TradeMix(Key,uint32(E.Key));}
            Key=TradeMix(Key,0xB0B);
            for(const auto& E:B->VendorSellCart){Key=TradeMix(Key,uint32(E.Value));Key=TradeMix(Key,uint32(E.Key));}
        }
    }
    else if(Page=="Trade")
    {
        Key=TradeMix(Key,uint32(Client->GetTradePartnerGuid()));
        Key=TradeMix(Key,(Client->HasAcceptedTrade()?1:0)|(Client->HasPartnerAcceptedTrade()?2:0));
        for(int32 G:Client->GetTradeSelfItems())Key=TradeMix(Key,uint32(G));
        Key=TradeMix(Key,0x7EAD);
        for(int32 G:Client->GetTradePartnerItems())Key=TradeMix(Key,uint32(G));
        if(B)Key=TradeMix(Key,uint32(B->TradeStackSplit.SourceGuid));
    }
    else if(B)
    {
        Key=TradeMix(Key,uint32(B->OpenSalvageToolGuid));
        Key=TradeMix(Key,uint32(B->SalvageMaterialType));
        for(int32 G:B->SalvageQueueGuids)Key=TradeMix(Key,uint32(G));
    }
    return Key?Key:1;
}
