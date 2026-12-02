// iPhone touch HUD: native iOS-style Inspect (appraisal of the selected object) and
// Give (choose an item for the selected person) pages, built with ACEMobileKit.
// Data and behaviour follow the VR menu (Private/VR/ACEVRMenuInspection.cpp, ACEVRMenu.cpp).
#include "Mobile/ACEMobileWidget.h"
#include "Mobile/ACEMobileKit.h"
#include "ACEPlayerController.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACESession.h"
#include "UI/ACERetailObjectNames.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UI/ACEUIResourceResolver.h"
#include "../UI/ACEAppraisalFormatting.h"
#include "Engine/GameInstance.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace K=ACEMobileKit;

namespace
{
const FName KeyAsked("InspectAsked"),KeySpell("InspectSpell"),KeyGiveItem("GiveItem"),KeyGiveAmount("GiveAmount"),KeyGivePack("GivePack");

/** Retail title case to sentence case for row labels ("Bonus to Attack Skill" -> "Bonus to attack skill"). */
FString Sentence(const FString& In)
{
    TArray<FString> Words;In.ParseIntoArray(Words,TEXT(" "));
    for(int32 I=1;I<Words.Num();++I){FString& W=Words[I];if(W.Len()>1 && FChar::IsUpper(W[0]) && FChar::IsLower(W[1]) && W!=TEXT("Dereth"))W[0]=FChar::ToLower(W[0]);}
    return FString::Join(Words,TEXT(" "));
}
FString Tidy(FString V){V.TrimStartAndEndInline();if(V.EndsWith(TEXT(".")) && !V.EndsWith(TEXT("..")))V.LeftChopInline(1);V.ReplaceInline(TEXT("???"),TEXT("Unknown"));return V;}
/** Appraisal colours (white / green / red / yellow) to kit tones; Transparent = default. */
FLinearColor Tone(const FLinearColor& C)
{
    if(C.A<=0 || C.Equals(FLinearColor::White))return FLinearColor::Transparent;
    if(C.Equals(FLinearColor::Yellow) || (C.R>.8f && C.G>.8f && C.B<.5f))return K::Color::Warning();
    if(C.G>C.R+.2f)return K::Color::Success();
    if(C.R>C.G+.2f)return K::Color::Danger();
    return FLinearColor::Transparent;
}
/** Wrapped paragraph inside a grouped section. */
TSharedRef<SWidget> Para(const FString& Text,FLinearColor Color=FLinearColor::Transparent)
{return SNew(SBox).MinDesiredHeight(48).VAlign(VAlign_Center).Padding(FMargin(16,10))[K::Text(Text,K::Font::Body(),Color.A>0?Color:K::Color::Label(),true)];}
/** Label + value: one line with a trailing value, or the value wrapped under the label when long. */
TSharedRef<SWidget> Info(const FString& Label,const FString& Value,FLinearColor Color=FLinearColor::Transparent)
{
    if(Value.Len()<=26){K::FRow R;R.Title=Label;R.Trailing=Value;R.TrailingColor=Color;return K::Row(R);}
    return SNew(SBox).MinDesiredHeight(K::RowHeight).VAlign(VAlign_Center).Padding(FMargin(16,8))[SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight()[K::Text(Label,K::Font::Body(),K::Color::Label())]
        +SVerticalBox::Slot().AutoHeight().Padding(0,2,0,0)[K::Text(Value,K::Font::Subhead(),Color.A>0?Color:K::Color::Secondary(),true)]];
}
TSharedRef<SWidget> Meter(TAttribute<float> F,FLinearColor Fill)
{
    auto Part=[F](bool bFilled){return TAttribute<float>::CreateLambda([F,bFilled](){const float V=FMath::Clamp(F.Get(),0.f,1.f);return FMath::Max(bFilled?V:1.f-V,.001f);});};
    return SNew(SBox).HeightOverride(8)[SNew(SOverlay)
        +SOverlay::Slot()[K::Material(SNullWidget::NullWidget,4,FMargin(0),false,K::Color::Fill())]
        +SOverlay::Slot()[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(Part(true))[K::Material(SNullWidget::NullWidget,4,FMargin(0),false,Fill)]
            +SHorizontalBox::Slot().FillWidth(Part(false))[SNullWidget::NullWidget]]];
}
FString Kind(const FACEWorldObject* O,int32 Type)
{
    if(O && O->bIsPlayer)return TEXT("Player");
    if(O && O->IsVendor())return TEXT("Vendor");
    if(O && O->IsCorpse())return TEXT("Corpse");
    if(O && O->IsDoor())return TEXT("Door");
    if(O && O->IsLifeStone())return TEXT("Lifestone");
    if(Type & ACEItemType::Creature)return O && !O->IsAttackable()?TEXT("Person"):TEXT("Creature");
    static const TPair<int32,const TCHAR*> Kinds[]={{ACEItemType::MeleeWeapon,TEXT("Melee weapon")},{ACEItemType::MissileWeapon,TEXT("Missile weapon")},
        {ACEItemType::Caster,TEXT("Magic caster")},{ACEItemType::Armor,TEXT("Armor")},{ACEItemType::Clothing,TEXT("Clothing")},{ACEItemType::Jewelry,TEXT("Jewelry")},
        {ACEItemType::Food,TEXT("Food")},{ACEItemType::Money,TEXT("Money")},{ACEItemType::Container,TEXT("Pack")},{ACEItemType::Gem,TEXT("Gem")},
        {ACEItemType::SpellComponents,TEXT("Spell component")},{ACEItemType::Writable,TEXT("Book or note")},{ACEItemType::Key,TEXT("Key")},
        {ACEItemType::Portal,TEXT("Portal")},{ACEItemType::PromissoryNote,TEXT("Trade note")},{ACEItemType::ManaStone,TEXT("Mana stone")}};
    for(const auto& E:Kinds)if(Type & E.Key)return E.Value;
    return TEXT("Object");
}
bool IsAny(const FString& Label,std::initializer_list<const TCHAR*> Names){for(const TCHAR* N:Names)if(Label==N)return true;return false;}
}

TSharedPtr<SWidget> UACEMobileWidget::BuildPagesInspect(FName Page,FString& Subtitle,TSharedPtr<SWidget>& Accessory)
{
    if(Page!="Inspect" && Page!="Give")return nullptr;
    auto Body=SNew(SVerticalBox);
    auto Empty=[&](const FString& Text){Body->AddSlot().AutoHeight().Padding(8)[K::Text(Text,K::Font::Body(),K::Color::Secondary(),true)];return Body;};
    if(!Client || !PC || !Client->GetSession())return Empty(TEXT("Not connected to a world."));
    auto* B=PC->GetActionDeckBinder();
    auto* Dat=GetGameInstance()?GetGameInstance()->GetSubsystem<UACEDatSubsystem>():nullptr;
    auto* Res=Client->GetUIResourceResolver();
    const int32 Me=Client->GetPlayerGuid();
    const FACESelectedObject Sel=Client->GetSelectedObject();
    auto Art=[Res](const FACEWorldObject& O,UTexture2D*& Bg,UTexture2D*& Fg)
    {Bg=Res?Res->ResolveItemBackground(O.ItemType,O.IconUnderlayId):nullptr;Fg=Res?Res->ResolveItemForeground(O.IconId,O.IconOverlayId,O.UiEffects,false,O.Structure,O.MaxStructure):nullptr;};

    // ============================================================ Give: an item from your packs to the selected person
    if(Page=="Give")
    {
        FACEWorldObject T;
        const bool HasT=Sel.Guid && Client->GetWorldObject(Sel.Guid,T) && T.IsGiveOrCreatureTarget() && !T.bIsSelf && T.Guid!=Me;
        const FString TName=HasT?ACERetailObjectNames::Name(T):FString();
        Subtitle=HasT?FString::Printf(TEXT("To %s"),*TName):FString(TEXT("Choose who gets it"));
        // Recipients within radar range, nearest first, the current target on top (as the VR Give page).
        auto Global=[](const FACEPosition& P){const uint32 C=uint32(P.CellId);return FVector2D(((C>>24)&0xFF)*192.0+P.Location.X,((C>>16)&0xFF)*192.0+P.Location.Y);};
        const FVector2D MeXY=Global(Client->GetPlayerPosition());
        TArray<TPair<double,FACEWorldObject>> Near;
        for(const auto& Pair:Client->GetSession()->GetWorldObjects())
        {
            const auto& O=Pair.Value;
            if(!O.IsGiveOrCreatureTarget() || O.Guid==Me || O.bIsSelf || !O.IsSelectableWorldObject() || !O.Position.CellId)continue;
            if(O.IsAttackable() && !O.bIsPlayer && O.Guid!=Sel.Guid)continue; // monsters don't take gifts
            const double D=FVector2D::Distance(Global(O.Position),MeXY);
            if(D>40 && O.Guid!=Sel.Guid)continue;
            Near.Add({O.Guid==Sel.Guid?-1.0:D,O});
        }
        Near.Sort([](const auto& X,const auto& Y){return X.Key<Y.Key;});
        TArray<TSharedRef<SWidget>> People;
        for(const auto& E:Near)
        {
            if(People.Num()>=6)break;
            const auto& O=E.Value;
            K::FRow R;R.Title=ACERetailObjectNames::Name(O);Art(O,R.IconBackground,R.Icon);
            R.Subtitle=E.Key<0?FString::Printf(TEXT("%s · selected"),*Kind(&O,O.ItemType)):FString::Printf(TEXT("%s · %.0f m away"),*Kind(&O,O.ItemType),E.Key);
            R.bSelected=O.Guid==Sel.Guid;
            if(!R.bSelected)R.OnTap=[this,Guid=O.Guid](){Client->SelectObject(Guid);K::Haptic(K::EHaptic::Selection);BuildPanel();};
            People.Add(K::Row(R));
        }
        if(People.IsEmpty()){K::FRow R;R.Title=TEXT("Nobody is close enough");R.Subtitle=TEXT("Walk up to someone, then tap them");R.TitleColor=K::Color::Secondary();People.Add(K::Row(R));}
        Body->AddSlot().AutoHeight()[K::Section(TEXT("Give to"),People,HasT?FString():FString(TEXT("Tap a person to give them something.")))];
        if(!HasT)return Body;

        // The chosen item: amount for stacks, then the Give button.
        const auto IsMine=[this,Me](const FACEWorldObject& O){return Client->IsOwnedInventoryItem(O) && !O.CurrentWieldedLocation && O.Guid!=Me;};
        FACEWorldObject Item;const int32 ItemGuid=PageInts.FindRef(KeyGiveItem);
        if(ItemGuid && Client->GetWorldObject(ItemGuid,Item) && IsMine(Item))
        {
            const int32 Stack=FMath::Max(1,Item.StackSize);
            const int32 Amount=FMath::Clamp(PageInts.FindRef(KeyGiveAmount),1,Stack);
            K::FRow R;R.Title=ACERetailObjectNames::Name(Item);Art(Item,R.IconBackground,R.Icon);
            if(Stack>1)
            {
                R.Subtitle=FString::Printf(TEXT("%d of %d"),Amount,Stack);
                R.Accessory=K::Stepper(FString::FromInt(Amount),[this,Amount](){PageInts.Add(KeyGiveAmount,Amount-1);BuildPanel();},[this,Amount](){PageInts.Add(KeyGiveAmount,Amount+1);BuildPanel();},
                    Amount>1,Amount<Stack,[this,Stack](){PageInts.Add(KeyGiveAmount,Stack);BuildPanel();});
            }
            Body->AddSlot().AutoHeight()[K::Section(TEXT("Item"),{K::Row(R)},Stack>1?FString(TEXT("Long-press + to give the whole stack.")):FString())];
            Body->AddSlot().AutoHeight().Padding(0,0,0,10)[K::Button(FString::Printf(TEXT("Give to %s"),*TName),[this,Target=T.Guid,ItemGuid,Amount]()
            {Client->SendGiveObjectRequest(Target,ItemGuid,Amount);PageInts.Remove(KeyGiveItem);K::Haptic(K::EHaptic::Success);BuildPanel();},K::EButton::Primary)];
        }
        // Your packs: main pack plus side packs.
        const auto Packs=Client->GetPlayerPacks();
        TArray<FString> Tabs={TEXT("Main pack")};
        for(int32 I=0;I<Packs.Num();++I)Tabs.Add(FString::Printf(TEXT("Pack %d"),I+1));
        const int32 Tab=FMath::Clamp(PageInts.FindRef(KeyGivePack),0,Packs.Num());
        if(Tabs.Num()>1)Body->AddSlot().AutoHeight().Padding(0,4,0,6)[K::Segmented(Tabs,Tab,[this](int32 I){PageInts.Add(KeyGivePack,I);BuildPanel();})];
        TArray<TSharedRef<SWidget>> Rows;
        for(const auto& O:Client->GetPackItems(Tab==0?Me:Packs[Tab-1].Guid))
        {
            if(!IsMine(O))continue;
            K::FRow R;R.Title=ACERetailObjectNames::Name(O);Art(O,R.IconBackground,R.Icon);R.bSelected=O.Guid==ItemGuid;
            if(!O.CanDropToWorld()){R.Subtitle=TEXT("Attuned: can't be given");R.TitleColor=K::Color::Disabled();}
            else
            {
                if(O.StackSize>1)R.Subtitle=FString::Printf(TEXT("Stack of %d"),O.StackSize);
                R.OnTap=[this,Guid=O.Guid,Stack=FMath::Max(1,O.StackSize)](){PageInts.Add(KeyGiveItem,Guid);PageInts.Add(KeyGiveAmount,Stack);K::Haptic(K::EHaptic::Selection);BuildPanel();};
            }
            Rows.Add(K::Row(R));
        }
        const int32 Listed=Rows.Num();
        if(Rows.IsEmpty()){K::FRow R;R.Title=TEXT("Nothing to give in this pack");R.TitleColor=K::Color::Secondary();Rows.Add(K::Row(R));}
        Body->AddSlot().AutoHeight()[K::Section(FString::Printf(TEXT("Your items (%d)"),Listed),Rows,TEXT("Tap an item to choose it. Items you're wearing aren't listed."))];
        return Body;
    }

    // ============================================================ Inspect: appraisal of the selected object
    const int32 Guid=Sel.Guid;
    if(!Guid)return Empty(TEXT("Tap something in the world to inspect it."));
    // Ask the server once per opening (and whenever the selection changes); the answer
    // arrives later through AppraisalReceived and RefreshKeyInspect rebuilds the page.
    if(Guid!=PageInts.FindRef(KeyAsked) || PendingSheetMotion!=0 || KitRefreshKey==0){Client->SendIdentifyObject(Guid);PageInts.Add(KeyAsked,Guid);PageInts.Remove(KeySpell);}
    FACEWorldObject O;const bool HasO=Client->GetWorldObject(Guid,O);
    const FACEAppraisalInfo* A=Appraisals.Find(Guid);
    if(!A && B && B->LastAppraisal.ObjectGuid==Guid)A=&B->LastAppraisal;
    if(!HasO && !A)return Empty(TEXT("That's no longer nearby."));
    const int32 Type=HasO?O.ItemType:A->ItemType;
    const bool Creature=(A && A->bIsCreature) || (Type & ACEItemType::Creature);
    const bool Owned=HasO && Client->IsOwnedInventoryItem(O);
    const bool Monster=HasO && Creature && O.IsAttackable() && !O.bIsPlayer && !O.bIsSelf;
    Subtitle=HasO?ACERetailObjectNames::Name(O):A->Name;
    Accessory=K::Button(TEXT("Refresh"),[this,Guid](){Client->SendIdentifyObject(Guid);K::Haptic(K::EHaptic::Light);},K::EButton::Plain,true,44);

    // ------------------------------------------------ header card: icon, name, type line, health
    UTexture2D* Bg=nullptr;UTexture2D* Fg=nullptr;
    if(HasO)Art(O,Bg,Fg);
    if(!Fg && A && A->IconDid)Fg=DatIcon(uint32(A->IconDid));
    TArray<FString> TypeLine;FString PkLine;FLinearColor PkColor=K::Color::Secondary();
    ACEAppraisalFormatting::FCreatureHeadings Head;
    if(A && Creature)
    {
        Head=ACEAppraisalFormatting::CreatureHeadings(*A,Res,HasO?&O:nullptr);
        if(ACEAppraisalFormatting::UsesCharacterExamination(*A))
        {
            if(!Head.Heritage.IsEmpty())TypeLine.Add(Head.Heritage);
            if(!Head.Profession.IsEmpty())TypeLine.Add(Head.Profession);
            const bool Npk=Head.PlayerKiller.StartsWith(TEXT("Non")),Lite=Head.PlayerKiller.EndsWith(TEXT("Lite"));
            PkLine=Npk?TEXT("Non-player killer"):Lite?TEXT("Player killer lite"):TEXT("Player killer");
            PkColor=Npk?K::Color::Secondary():Lite?K::Color::Warning():K::Color::Danger();
        }
        else TypeLine.Add(Head.Type.IsEmpty()?Kind(HasO?&O:nullptr,Type):Head.Type);
        TypeLine.Add(A->Level>0?FString::Printf(TEXT("Level %d"),A->Level):FString(TEXT("Level unknown")));
        if(HasO && O.IsVendor())TypeLine.Add(TEXT("Vendor"));
    }
    else
    {
        TypeLine.Add(Kind(HasO?&O:nullptr,Type));
        if(HasO && O.StackSize>1)TypeLine.Add(FString::Printf(TEXT("Stack of %d"),O.StackSize));
        if(Owned)TypeLine.Add(O.CurrentWieldedLocation?TEXT("Worn"):TEXT("In your pack"));
        else if(HasO && O.ContainerId && O.ContainerId==Client->GetOpenExternalContainerGuid())TypeLine.Add(TEXT("In the open container"));
        else if(HasO && O.IsWorldLootable())TypeLine.Add(TEXT("On the ground"));
    }
    auto Names=SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight()[K::Text(A?ACEAppraisalFormatting::ExaminationName(*A):ACERetailObjectNames::Name(O),K::Font::Title(),K::Color::Label(),true)]
        +SVerticalBox::Slot().AutoHeight().Padding(0,2,0,0)[K::Text(FString::Join(TypeLine,TEXT(" · ")),K::Font::Subhead(),K::Color::Secondary(),true)];
    if(!PkLine.IsEmpty())Names->AddSlot().AutoHeight().Padding(0,2,0,0)[K::Text(PkLine,K::Font::Footnote(),PkColor)];
    auto Card=SNew(SVerticalBox)+SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[K::GridCell(Bg,Fg,HasO && O.StackSize>1?K::Short(O.StackSize):FString(),false,64,[](){},nullptr)]
        +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(12,0,0,0)[Names]];
    if(Creature)
    {
        // Selection health is live (QueryHealth); the appraisal is a snapshot.
        float Health=-1;FString HealthText;
        if(Sel.bShowHealth)Health=Sel.HealthFraction;
        else if(A && A->MaxHealth>0)Health=float(A->Health)/A->MaxHealth;
        if(Health>=0 && Sel.bShowHealth)
        {
            // Live: the bar and percentage follow the selection's health without rebuilding the page.
            auto Live=[this,Guid=Sel.Guid,Health]()->float
            {
                if(!Client)return Health;
                const FACESelectedObject S=Client->GetSelectedObject();
                return S.Guid==Guid && S.bShowHealth?FMath::Clamp(S.HealthFraction,0.f,1.f):Health;
            };
            Card->AddSlot().AutoHeight().Padding(0,12,0,0)[SNew(SHorizontalBox)
                +SHorizontalBox::Slot().FillWidth(1)[K::Text(TEXT("Health"),K::Font::Footnote(),K::Color::Secondary())]
                +SHorizontalBox::Slot().AutoWidth()[SNew(STextBlock).Font(K::Font::Footnote()).ColorAndOpacity(K::Color::Label())
                    .Text_Lambda([Live](){return FText::FromString(FString::Printf(TEXT("%d%%"),FMath::RoundToInt(Live()*100)));})]];
            Card->AddSlot().AutoHeight().Padding(0,4,0,0)[Meter(TAttribute<float>::CreateLambda(Live),K::Color::Danger())];
        }
        else if(Health>=0)
        {
            HealthText=A && A->bSuccess && A->MaxHealth>0?FString::Printf(TEXT("%s / %s"),*FText::AsNumber(A->Health).ToString(),*FText::AsNumber(A->MaxHealth).ToString())
                :FString::Printf(TEXT("%d%%"),FMath::RoundToInt(Health*100));
            Card->AddSlot().AutoHeight().Padding(0,12,0,0)[SNew(SHorizontalBox)
                +SHorizontalBox::Slot().FillWidth(1)[K::Text(TEXT("Health"),K::Font::Footnote(),K::Color::Secondary())]
                +SHorizontalBox::Slot().AutoWidth()[K::Text(HealthText,K::Font::Footnote(),K::Color::Label())]];
            Card->AddSlot().AutoHeight().Padding(0,4,0,0)[Meter(Health,K::Color::Danger())];
        }
    }
    else if(A)
    {
        // App Store-style strip: value, burden and the headline combat number.
        TArray<TPair<FString,FString>> Strip;
        Strip.Add({TEXT("Value"),A->bHasValue?FText::AsNumber(A->Value).ToString():FString(TEXT("Unknown"))});
        Strip.Add({TEXT("Burden"),A->bHasBurden?FText::AsNumber(A->Burden).ToString():FString(TEXT("Unknown"))});
        if(const int32 AL=A->IntProperties.FindRef(28);AL>0)Strip.Add({TEXT("Armor level"),FString::FromInt(AL)});
        else if(A->bHasWeaponProfile && A->Damage>0)Strip.Add({TEXT("Max damage"),FString::FromInt(A->Damage)});
        else if(const int32 Lore=A->IntProperties.FindRef(109);Lore>0)Strip.Add({TEXT("Arcane lore"),FString::FromInt(Lore)});
        auto Row=SNew(SHorizontalBox);
        for(int32 I=0;I<Strip.Num();++I)
        {
            if(I>0)Row->AddSlot().AutoWidth().Padding(0,4)[SNew(SBox).WidthOverride(1)[K::Material(SNullWidget::NullWidget,0,FMargin(0),false,K::Color::Separator())]];
            Row->AddSlot().FillWidth(1)[SNew(SVerticalBox)
                +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[K::Text(Strip[I].Key,K::Font::Footnote(),K::Color::Secondary())]
                +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,2,0,0)[K::Text(Strip[I].Value,K::Font::Headline(),K::Color::Label())]];
        }
        Card->AddSlot().AutoHeight().Padding(0,14,0,0)[Row];
    }
    Body->AddSlot().AutoHeight().Padding(0,0,0,10)[K::Material(Card,K::CardRadius,FMargin(14),false,K::Color::Card())];

    // ------------------------------------------------ actions that make sense for this object
    {
        auto Bar=SNew(SHorizontalBox);int32 Count=0;
        auto Act=[&](const FString& Label,K::EButton Style,TFunction<void()> Run)
        {Bar->AddSlot().FillWidth(1).Padding(Count?4:0,0,0,0)[K::Button(Label,MoveTemp(Run),Style)];++Count;};
        if(HasO && O.bIsSelf){}
        else if(Owned && B)
        {
            const bool Wearable=O.ValidLocations!=0;
            Act(O.CurrentWieldedLocation?TEXT("Take off"):Wearable?TEXT("Wear"):TEXT("Use"),K::EButton::Primary,[this,B,Guid](){B->UseInventoryItem(Guid);K::Haptic(K::EHaptic::Medium);});
            if(Wearable && !O.CurrentWieldedLocation)Act(TEXT("Compare"),K::EButton::Secondary,[this,Guid](){CompareItem=Guid;OpenPanel("Compare");});
        }
        else if(Monster)Act(TEXT("Attack"),K::EButton::Primary,[this](){ClosePanel();PC->MobileAction("Attack");K::Haptic(K::EHaptic::Medium);});
        else if(HasO && O.IsWorldLootable())Act(TEXT("Pick up"),K::EButton::Primary,[this](){ClosePanel();PC->MobileAction("Pick up");});
        else if(HasO)Act(UseLabel(),K::EButton::Primary,[this](){ClosePanel();PC->MobileAction("Use");});
        if(HasO && !O.bIsSelf && !Owned && !Monster && O.IsGiveOrCreatureTarget())Act(TEXT("Give an item"),K::EButton::Secondary,[this](){OpenPanel("Give");});
        if(Count)Body->AddSlot().AutoHeight().Padding(0,0,0,10)[Bar];
    }

    // ------------------------------------------------ waiting for the server
    if(!A)
    {
        K::FRow R;R.Title=TEXT("Appraising…");R.TitleColor=K::Color::Secondary();
        Body->AddSlot().AutoHeight()[K::Section(FString(),{K::Row(R)})];
        return Body;
    }
    const FString Failed=A->bSuccess?FString():FString(TEXT("Your appraisal wasn't good enough to see everything. Tap Refresh to try again."));

    // ------------------------------------------------ creatures, players and NPCs
    if(A->bIsCreature)
    {
        static const uint32 Icons[]={0x060002C8,0x060002C4,0x060002C9,0x060002C6,0x060002C5,0x060002C7,0x06004C3B,0x06004C3C,0x06004C3D};
        const auto Stats=ACEAppraisalFormatting::CreatureStatLines(*A);
        TArray<TSharedRef<SWidget>> Attr,Vitals;
        for(int32 I=0;I<Stats.Num() && I<9;++I)
        {
            FString V=Tidy(Stats[I].Value);V.ReplaceInline(TEXT(" %"),TEXT("%"));V.ReplaceInline(TEXT("/"),TEXT(" / "));
            K::FRow R;R.Title=Stats[I].Label;R.Icon=DatIcon(Icons[I]);R.Trailing=V;R.TrailingColor=Tone(Stats[I].Color);
            (I<6?Attr:Vitals).Add(K::Row(R));
        }
        Body->AddSlot().AutoHeight()[K::Section(TEXT("Attributes"),Attr,A->bSuccess?FString(TEXT("Green and red values are raised or lowered by spells.")):Failed)];
        Body->AddSlot().AutoHeight()[K::Section(TEXT("Vitals"),Vitals)];
        TArray<TSharedRef<SWidget>> Ratings,Armor,About;bool Unenchantable=false;
        if(!Head.Allegiance.IsEmpty())About.Add(Info(TEXT("Allegiance"),Head.Allegiance));
        for(const auto& L:ACEAppraisalFormatting::CreatureDetailLines(*A))
        {
            if(L.Label.IsEmpty() && L.Value.IsEmpty())continue;
            if(L.Label.StartsWith(TEXT("* =")))continue;
            const FString Nums=L.Value.Contains(TEXT(": "))?L.Value.RightChop(L.Value.Find(TEXT(": "))+2).Replace(TEXT("/"),TEXT(" / ")):L.Value;
            if(L.Label.StartsWith(TEXT("Dmg/CritDmg")))Ratings.Add(Info(L.Value.Contains(TEXT("Resist"))?TEXT("Damage and crit damage resistance"):TEXT("Damage and crit damage rating"),Nums));
            else if(L.Label.StartsWith(TEXT("DoT/Life")))Ratings.Add(Info(TEXT("Damage over time and life resistance"),Nums));
            else if(L.Value.StartsWith(TEXT("AL: ")))
            {
                Unenchantable|=L.Value.Contains(TEXT("*"));
                Armor.Add(Info(Sentence(L.Label.Replace(TEXT("/"),TEXT(", "))),Nums));
            }
            else
            {
                FString Label=L.Label;Label.RemoveFromEnd(TEXT(":"));
                if(Label==TEXT("Monarch/Patron"))Label=TEXT("Monarch and patron");
                else if(Label==TEXT("Alleg. Monarch"))Label=TEXT("Monarch");
                About.Add(Info(Sentence(Label),Tidy(L.Value),Tone(L.Color)));
            }
        }
        if(!Ratings.IsEmpty())Body->AddSlot().AutoHeight()[K::Section(TEXT("Ratings"),Ratings)];
        if(!Armor.IsEmpty())Body->AddSlot().AutoHeight()[K::Section(TEXT("Armor"),Armor,Unenchantable?TEXT("Armor level by body part. * means it can't be changed by spells."):TEXT("Armor level by body part."))];
        if(!About.IsEmpty())Body->AddSlot().AutoHeight()[K::Section(TEXT("About"),About)];
        const FString* Desc=A->StringProperties.Find(16);
        if(!Desc || Desc->IsEmpty())Desc=A->StringProperties.Find(15);
        if(Desc && !Desc->IsEmpty())Body->AddSlot().AutoHeight()[K::Section(TEXT("Description"),{Para(*Desc)})];
        return Body;
    }

    // ------------------------------------------------ items: sort the retail examination text into sections
    const FACEPlayerVitals Viewer=Client->GetPlayerVitals();
    const FString Details=ACEAppraisalFormatting::ItemDetails(*A,Dat,&Viewer).TrimStartAndEnd();
    const FString Full=ACEAppraisalFormatting::ItemExaminationText(*A,Dat,false,false,&Viewer);
    const TArray<FLinearColor> Colors=ACEAppraisalFormatting::ItemTextColors(*A,Full,Dat);
    // Everything after the item details is the summary and description.
    const int32 At=Details.IsEmpty()?INDEX_NONE:Full.Find(Details,ESearchCase::CaseSensitive);
    const int32 DescStart=Details.IsEmpty()?0:At==INDEX_NONE?MAX_int32:At+Details.Len();
    TArray<TSharedRef<SWidget>> Combat,Protection,Other,Reqs,Desc;
    FString Context,Paragraph;bool SkipSpells=false;
    auto FlushParagraph=[&](){Paragraph.TrimStartAndEndInline();if(!Paragraph.IsEmpty())Desc.Add(Para(Paragraph));Paragraph.Reset();};
    int32 Start=0;
    while(Start<=Full.Len())
    {
        int32 End=Full.Find(TEXT("\n"),ESearchCase::CaseSensitive,ESearchDir::FromStart,Start);
        if(End==INDEX_NONE)End=Full.Len();
        const FString Line=Full.Mid(Start,End-Start).TrimStartAndEnd();
        const FLinearColor Color=Colors.IsValidIndex(Start)?Tone(Colors[Start]):FLinearColor::Transparent;
        const int32 LineStart=Start;Start=End+1;
        if(LineStart>=DescStart)
        {
            if(Line.IsEmpty())FlushParagraph();
            else Paragraph+=(Paragraph.IsEmpty()?TEXT(""):TEXT("\n"))+Line;
            if(End>=Full.Len())break;
            continue;
        }
        if(End>=Full.Len() && Line.IsEmpty())break;
        if(Line.IsEmpty())continue;
        // Spells are listed from the appraisal itself (with icons), not from the text.
        if(Line.StartsWith(TEXT("Spell Descriptions:")) || Line.StartsWith(TEXT("Enchantments:")))SkipSpells=true;
        if(SkipSpells || Line.StartsWith(TEXT("Spells:")) || Line.StartsWith(TEXT("~ ")))continue;
        // Requirements.
        auto Req=[&](const TCHAR* Prefix,const TCHAR* Label){if(!Line.StartsWith(Prefix))return false;FString V=Tidy(Line.RightChop(FCString::Strlen(Prefix)));V.ReplaceInline(TEXT(": "),TEXT(" "));Reqs.Add(Info(Label,V,Color));return true;};
        if(Req(TEXT("Wield requires "),TEXT("To wield")) || Req(TEXT("Activation requires "),TEXT("To activate")) || Req(TEXT("Use requires "),TEXT("To use")))continue;
        if(Line.StartsWith(TEXT("Restricted to")) || Line.StartsWith(TEXT("This item can only be activated"))){Reqs.Add(Para(Line,Color));continue;}
        if(Line.StartsWith(TEXT("Covers "))){Protection.Add(Info(TEXT("Covers"),Line.RightChop(7)));continue;}
        // "Damage bonus for Fire spells:" heads the " vs. Monsters: ..." lines below it.
        int32 Colon=INDEX_NONE;Line.FindChar(TEXT(':'),Colon);
        if(Colon==Line.Len()-1){Context=Line.LeftChop(1);continue;}
        FString Label=Colon!=INDEX_NONE?Line.Left(Colon).TrimStartAndEnd():FString();
        const FString Value=Colon!=INDEX_NONE?Tidy(Line.RightChop(Colon+1)):FString();
        if(Label.IsEmpty() || Value.IsEmpty() || Label.Len()>36){Other.Add(Para(Line,Color));continue;}
        const bool Versus=Label.StartsWith(TEXT("vs."));
        if(Versus && !Context.IsEmpty())Label=Context+TEXT(" ")+Label;
        const FString Title=Sentence(Label);
        if(IsAny(Label,{TEXT("Armor Level"),TEXT("Base Shield Level"),TEXT("Effective Shield Level"),TEXT("Shield Level"),TEXT("Slashing"),TEXT("Piercing"),
            TEXT("Bludgeoning"),TEXT("Cold"),TEXT("Fire"),TEXT("Acid"),TEXT("Electric"),TEXT("Nether")}))Protection.Add(Info(Title,Value,Color));
        else if(Versus || IsAny(Label,{TEXT("Skill"),TEXT("Weapon"),TEXT("Damage"),TEXT("Damage Bonus"),TEXT("Damage Modifier"),TEXT("Elemental Damage Bonus"),TEXT("Speed"),
            TEXT("Range"),TEXT("Bonus to Attack Skill"),TEXT("Cleave"),TEXT("Bonus to Melee Defense"),TEXT("Bonus to Missile Defense"),TEXT("Bonus to Magic Defense"),
            TEXT("Bonus to Mana Conversion")}))Combat.Add(Info(Title,Value,Color));
        else Other.Add(Info(Title,Value,Color));
        if(End>=Full.Len())break;
    }
    FlushParagraph();
    const bool Weapon=A->bHasWeaponProfile || (Type & (ACEItemType::MeleeWeapon|ACEItemType::MissileWeapon|ACEItemType::Caster));
    if(!Combat.IsEmpty())Body->AddSlot().AutoHeight()[K::Section(Weapon?TEXT("Weapon"):TEXT("Combat"),Combat,TEXT("Green and red values are raised or lowered by spells."))];
    if(!Protection.IsEmpty())Body->AddSlot().AutoHeight()[K::Section(TEXT("Protection"),Protection)];
    // Spells on the item (tap one for its description) and enchantments active on it.
    {
        TArray<TSharedRef<SWidget>> Spells,Active;TSet<int32> Seen;
        const int32 Open=PageInts.FindRef(KeySpell);
        if(A->bSuccess){for(int32 Wire:A->SpellBookEntries.IsEmpty()?A->SpellIds:A->SpellBookEntries)
        {
            if(Seen.Contains(Wire))continue;Seen.Add(Wire);
            const bool Enchantment=(uint32(Wire)&0x80000000u)!=0;
            const int32 Id=int32(uint32(Wire)&0x7fffffffu);
            FString Name,Text;uint32 Did=0;
            if(!Dat || !Dat->TryGetSpellInfo(uint32(Id),Name,Did))Name=FString::Printf(TEXT("Spell %d"),Id);
            if(Dat)Dat->TryGetSpellDescription(uint32(Id),Text);
            auto& Rows=Enchantment?Active:Spells;
            K::FRow R;R.Title=Name;R.Icon=SpellIcon(Id);R.bSelected=Open==Id;R.bChevron=!Text.IsEmpty() && Open!=Id;
            if(!Text.IsEmpty())R.OnTap=[this,Id,Open](){if(Open==Id)PageInts.Remove(KeySpell);else PageInts.Add(KeySpell,Id);BuildPanel();};
            Rows.Add(K::Row(R));
            if(Open==Id && !Text.IsEmpty())Rows.Add(Para(Text,K::Color::Secondary()));
        }}
        else if(!A->SpellIds.IsEmpty()){K::FRow R;R.Title=TEXT("You couldn't make out its spells");R.TitleColor=K::Color::Secondary();Spells.Add(K::Row(R));}
        if(!Spells.IsEmpty())Body->AddSlot().AutoHeight()[K::Section(TEXT("Spells"),Spells,A->bSuccess?FString(TEXT("Tap a spell to read what it does.")):FString())];
        if(!Active.IsEmpty())Body->AddSlot().AutoHeight()[K::Section(TEXT("Enchantments on this item"),Active)];
    }
    if(!Other.IsEmpty())Body->AddSlot().AutoHeight()[K::Section(TEXT("Details"),Other)];
    if(!Reqs.IsEmpty())Body->AddSlot().AutoHeight()[K::Section(TEXT("Requirements"),Reqs)];
    if(!Desc.IsEmpty())Body->AddSlot().AutoHeight()[K::Section(TEXT("Description"),Desc,Failed)];
    else if(!Failed.IsEmpty())Body->AddSlot().AutoHeight().Padding(16,0,16,10)[K::Text(Failed,K::Font::Footnote(),K::Color::Tertiary(),true)];
    if(!A->Inscription.IsEmpty())
    {
        const FString Scribe=A->StringProperties.FindRef(8);
        Body->AddSlot().AutoHeight()[K::Section(TEXT("Inscription"),{Para(A->Inscription)},Scribe.IsEmpty()?FString():FString::Printf(TEXT("Signed by %s"),*Scribe))];
    }
    return Body;
}

uint64 UACEMobileWidget::RefreshKeyInspect(FName Page) const
{
    if(!Client || (Page!="Inspect" && Page!="Give"))return 0;
    const FACESelectedObject Sel=Client->GetSelectedObject();
    const auto Session=Client->GetSession();
    uint32 Key=HashCombine(GetTypeHash(Page),GetTypeHash(Sel.Guid));
    if(Page=="Give")Key=HashCombine(Key,GetTypeHash(Session?Session->GetInventoryDataRevision():0));
    if(Page=="Inspect")
    {
        // The object as shown (not the inventory revision, which moves on every mana tick).
        // Health is bound live on the page, so only whether it shows matters here.
        FACEWorldObject O;
        if(Sel.Guid && Client->GetWorldObject(Sel.Guid,O))
            Key=HashCombine(Key,HashCombine(ItemLookKey(O),HashCombine(GetTypeHash(O.ContainerId),HashCombine(GetTypeHash(O.WielderId),GetTypeHash(O.CurrentWieldedLocation)))));
        Key=HashCombine(Key,GetTypeHash(Sel.bShowHealth));
        const FACEAppraisalInfo* A=Sel.Guid?Appraisals.Find(Sel.Guid):nullptr;
        if(!A && Sel.Guid && PC)if(const auto* B=PC->GetActionDeckBinder())if(B->LastAppraisal.ObjectGuid==Sel.Guid)A=&B->LastAppraisal;
        if(A)Key=HashCombine(Key,HashCombine(HashCombine(A->bSuccess?1u:2u,GetTypeHash(A->Health)),
            HashCombine(HashCombine(GetTypeHash(A->IntProperties.Num()),GetTypeHash(A->SpellBookEntries.Num()+A->SpellIds.Num())),GetTypeHash(A->Name))));
        else Key=HashCombine(Key,0x5EED);
    }
    return Key?Key:1;
}
