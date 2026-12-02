// iPhone touch HUD: more pages rebuilt with the iOS-style kit (ACEMobileKit):
// Spellbook, Buffs, Combat settings, Video, Actions (long-press Use), Cheats,
// Search, message popups. Called from BuildKitPage (ACEMobileSheets.cpp).
#include "Mobile/ACEMobileWidget.h"
#include "Mobile/ACEMobileKit.h"
#include "ACEPlayerController.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACESession.h"
#include "ACEOpcodes.h"
#include "ACERuntimeOptions.h"
#include "ACEDesktopDisplay.h"
#include "Mobile/ACEMobileSettings.h"
#include "UI/ACERetailObjectNames.h"
#include "UI/ACEUIGameplayBinder.h"
#include "GameFramework/GameUserSettings.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSlider.h"
#include "Styling/CoreStyle.h"

namespace K=ACEMobileKit;

namespace
{
/** Rounded text field on a fill, iOS search-field style. */
TSharedRef<SWidget> Field(const FString& Value,const FString& Hint,TFunction<void(const FString&)> Changed,TFunction<void()> Commit=nullptr)
{
    static FEditableTextBoxStyle Style=[](){FEditableTextBoxStyle S=FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");
        const FSlateBrush None=*FCoreStyle::Get().GetBrush("NoBrush");S.SetBackgroundImageNormal(None).SetBackgroundImageHovered(None).SetBackgroundImageFocused(None).SetBackgroundImageReadOnly(None);
        S.SetForegroundColor(FSlateColor(K::Color::Label()));S.SetFocusedForegroundColor(FSlateColor(K::Color::Label()));return S;}();
    return K::Material(SNew(SBox).HeightOverride(44).VAlign(VAlign_Center)[SNew(SEditableTextBox).Style(&Style).Font(K::Font::Body()).Text(FText::FromString(Value))
        .HintText(FText::FromString(Hint)).OnTextChanged_Lambda([Changed](const FText& T){Changed(T.ToString());})
        .OnTextCommitted_Lambda([Commit](const FText&,ETextCommit::Type Type){if(Commit && Type==ETextCommit::OnEnter)Commit();})],
        K::ControlRadius,FMargin(10,0),false,K::Color::Fill());
}
FString TimeLeft(double Left)
{
    if(Left<0)return TEXT("Not active");
    if(Left>=1e8)return TEXT("Permanent");
    if(Left>=3600)return FString::Printf(TEXT("%.0f h"),Left/3600);
    if(Left>=60)return FString::Printf(TEXT("%.0f min"),Left/60);
    return FString::Printf(TEXT("%.0f s"),Left);
}
}

TSharedPtr<SWidget> UACEMobileWidget::BuildKitPage2(FName Page,FString& Subtitle,TSharedPtr<SWidget>& Accessory)
{
    auto* B=PC?PC->GetActionDeckBinder():nullptr;
    auto* Dat=GetGameInstance()->GetSubsystem<UACEDatSubsystem>();
    auto Body=SNew(SVerticalBox);

    // ------------------------------------------------------------ Spellbook
    if(Page=="Spellbook" && Dat)
    {
        Subtitle=FString::Printf(TEXT("%d spells known"),Client->GetKnownSpells().Num());
        Body->AddSlot().AutoHeight()[Field(BookQuery,TEXT("Search your spells"),[this](const FString& Q){BookQuery=Q;RefreshBookResults();})];
        auto Chips=ACEMobileKit::WrapBox(TEXT("SpellbookChips"));
        const TCHAR* Schools[]={TEXT("All"),TEXT("War"),TEXT("Life"),TEXT("Item"),TEXT("Creature"),TEXT("Void")};
        for(int32 I=0;I<6;++I)Chips->AddSlot().Padding(2,6)[K::Chip(Schools[I],BookSchool==I,[this,I](){BookSchool=I;BuildPanel();})];
        Chips->AddSlot().Padding(8,6,2,6)[K::Chip(BookLevel?FString::Printf(TEXT("Level %d"),BookLevel):TEXT("Any level"),BookLevel!=0,[this](){BookLevel=(BookLevel+1)%9;BuildPanel();})];
        Body->AddSlot().AutoHeight()[Chips];
        // The selected spell, with its actions.
        const int32 Bar=Client->GetActiveSpellBar();
        const auto BarSpells=Client->GetSpellBar(Bar);
        if(BookSpell)
        {
            FString Name,Detail;uint32 Did=0,School=0,Level=0;
            Dat->TryGetSpellInfo(BookSpell,Name,Did);Dat->TryGetSpellSchoolAndLevel(BookSpell,School,Level);Dat->TryGetSpellDescription(BookSpell,Detail);
            const bool OnBar=BarSpells.Contains(BookSpell);
            auto Actions=SNew(SHorizontalBox)
                +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,4,0)[K::Button(TEXT("Cast"),[this,Id=BookSpell](){ClosePanel();CastSpell(Id);},K::EButton::Primary)]
                +SHorizontalBox::Slot().FillWidth(1).Padding(4,0,0,0)[K::Button(OnBar?FString::Printf(TEXT("Remove from tab %d"),Bar+1):FString::Printf(TEXT("Add to tab %d"),Bar+1),
                    [this,Id=BookSpell,Bar,OnBar,Count=BarSpells.FilterByPredicate([](int32 S){return S!=0;}).Num()](){if(OnBar)Client->SendRemoveSpellFromBar(Id,Bar);else Client->SendAddSpellToBar(Id,Count,Bar);K::Haptic(K::EHaptic::Success);})];
            Body->AddSlot().AutoHeight().Padding(0,4)[K::Material(SNew(SVerticalBox)
                +SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
                    +SHorizontalBox::Slot().AutoWidth()[K::Icon(SpellIcon(BookSpell),44,false)]
                    +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(10,0,0,0)[SNew(SVerticalBox)
                        +SVerticalBox::Slot().AutoHeight()[K::Text(Name,K::Font::Headline(),K::Color::Label())]
                        +SVerticalBox::Slot().AutoHeight()[K::Text(FString::Printf(TEXT("%s · level %u"),School>=1 && School<=5?Schools[School]:TEXT("Other"),Level),K::Font::Footnote(),K::Color::Secondary())]]]
                +SVerticalBox::Slot().AutoHeight().Padding(0,8)[K::Text(Detail,K::Font::Subhead(),K::Color::Secondary(),true)]
                +SVerticalBox::Slot().AutoHeight()[Actions],K::CardRadius,FMargin(12),false,K::Color::Fill())];
        }
        Body->AddSlot().AutoHeight().Padding(0,6,0,0)[SAssignNew(BookResults,SVerticalBox)];
        RefreshBookResults();
        return Body;
    }

    // ------------------------------------------------------------ Buffs
    if(Page=="Buffs" && Dat)
    {
        TArray<FString> Tabs;for(int32 I=0;I<8;++I)Tabs.Add(FString::FromInt(I+1));
        Body->AddSlot().AutoHeight()[K::Segmented(Tabs,Client->GetActiveSpellBar(),[this,B](int32 I){Client->SetActiveSpellBar(I);if(B)B->SetCombatSpellBar(I);BuildPanel();})];
        Body->AddSlot().AutoHeight().Padding(0,8)[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,4,0)[K::Button(TEXT("Buff all"),[this](){StartBuffs(false);ClosePanel();},K::EButton::Primary)]
            +SHorizontalBox::Slot().FillWidth(1).Padding(4,0,0,0)[K::Button(BuffQueue.IsEmpty()?TEXT("Refresh expiring"):TEXT("Stop"),[this](){if(BuffQueue.IsEmpty()){StartBuffs(true);ClosePanel();}else{StopBuffs(TEXT("stopped"));BuildPanel();}})]];
        TArray<TSharedRef<SWidget>> Rows;
        for(int32 Spell:Client->GetSpellBar(Client->GetActiveSpellBar()))if(Spell)
        {
            FString Name;uint32 IconId=0;Dat->TryGetSpellInfo(uint32(Spell),Name,IconId);
            const double Left=BuffRemaining(Spell);
            K::FRow R;R.Title=Name;R.Icon=SpellIcon(Spell);R.Trailing=TimeLeft(Left);
            R.TrailingColor=Left<0?K::Color::Danger():Left<300?K::Color::Warning():K::Color::Success();
            R.OnTap=[this,Spell](){ClosePanel();CastSpell(Spell);};
            Rows.Add(K::Row(R));
        }
        // What is on you right now, soonest to expire first.
        {
            const double Now=FPlatformTime::Seconds();
            TMap<int32,double> Left;
            for(const auto& E:Client->GetActiveEnchantments())
            {
                if(E.bCooldown || E.bVitae || !E.bBeneficial || E.SpellId<=0 || E.SpellId>=0x8000)continue;
                double& L=Left.FindOrAdd(E.SpellId,-1);L=FMath::Max(L,E.Duration<0?1e9:E.Duration+E.StartTime-(Now-E.ReceivedAt));
            }
            Left.ValueSort([](double A,double B){return A<B;});
            TArray<TSharedRef<SWidget>> Active;
            for(const auto& P:Left)
            {
                if(P.Value<=0)continue;
                FString Name;uint32 IconId=0;Dat->TryGetSpellInfo(uint32(P.Key),Name,IconId);
                K::FRow R;R.Title=Name;R.Icon=SpellIcon(P.Key);R.Trailing=TimeLeft(P.Value);
                R.TrailingColor=P.Value<60?K::Color::Danger():P.Value<300?K::Color::Warning():K::Color::Secondary();
                Active.Add(K::Row(R));
            }
            if(Active.IsEmpty())Body->AddSlot().AutoHeight().Padding(16,8)[K::Text(TEXT("No buffs on you right now."),K::Font::Body(),K::Color::Secondary())];
            else Body->AddSlot().AutoHeight()[K::Section(FString::Printf(TEXT("Active now · %d"),Active.Num()),Active)];
        }
        if(Rows.IsEmpty())
        {
            Body->AddSlot().AutoHeight().Padding(16,8)[K::Text(FString::Printf(TEXT("Tab %d is empty. Add spells to it in the Spellbook."),Client->GetActiveSpellBar()+1),K::Font::Body(),K::Color::Secondary(),true)];
            Body->AddSlot().AutoHeight().Padding(0,4)[K::Button(TEXT("Open Spellbook"),[this](){OpenPanel("Spellbook");})];
        }
        else Body->AddSlot().AutoHeight()[K::Section(FString::Printf(TEXT("Tab %d"),Client->GetActiveSpellBar()+1),Rows,
            TEXT("Tap a spell to cast it. Buff all casts the tab in order with normal casting; Refresh casts what has less than 5 minutes left. Moving or attacking stops it."))];
        return Body;
    }

    // ------------------------------------------------------------ Combat settings
    if(Page=="Combat settings" && B)
    {
        const int32 Height=B->CombatAttackHeight==1?0:B->CombatAttackHeight==3?2:1;
        Body->AddSlot().AutoHeight().Padding(16,6)[K::Text(TEXT("ATTACK HEIGHT"),K::Font::SectionHeader(),K::Color::Tertiary())];
        Body->AddSlot().AutoHeight()[K::Segmented({TEXT("High"),TEXT("Medium"),TEXT("Low")},Height,[this,B](int32 I){B->CombatAttackHeight=I==0?1:I==2?3:2;BuildPanel();})];
        Body->AddSlot().AutoHeight().Padding(16,14,16,0)[K::Text(FString::Printf(TEXT("POWER FOR A QUICK TAP · %.0f%%"),B->RequestedAttackPower*100),K::Font::SectionHeader(),K::Color::Tertiary())];
        Body->AddSlot().AutoHeight().Padding(8,0)[K::Slider(B->RequestedAttackPower,[B](float V){B->SetRequestedAttackPower(V);})];
        TArray<TSharedRef<SWidget>> Rows;
        auto Toggle=[&](const FString& Label,const FString& Detail,bool On,TFunction<void()> Flip)
        {K::FRow R;R.Title=Label;R.Subtitle=Detail;R.Accessory=K::Switch(On,[Flip,this](){Flip();BuildPanel();});R.OnTap=[Flip,this](){Flip();BuildPanel();};Rows.Add(K::Row(R));};
        Toggle(TEXT("Repeat attacks"),TEXT("Keep attacking the same target"),B->bCombatAutoRepeat,[this,B](){B->bCombatAutoRepeat=!B->bCombatAutoRepeat;Client->SendSetSingleCharacterOption(0,B->bCombatAutoRepeat);});
        Toggle(TEXT("Auto target"),TEXT("Pick the nearest enemy when needed"),B->bCombatAutoTarget,[this,B](){B->bCombatAutoTarget=!B->bCombatAutoTarget;Client->SendSetSingleCharacterOption(0x0D,B->bCombatAutoTarget);});
        Body->AddSlot().AutoHeight().Padding(0,10,0,0)[K::Section(TEXT("Behaviour"),Rows,TEXT("Hold Attack to charge a swing; a quick tap uses your last power."))];
        return Body;
    }

    // ------------------------------------------------------------ Video
    if(Page=="Video")
    {
        auto* Video=UGameUserSettings::GetGameUserSettings();
        if(!Video)return nullptr;
        auto Choice=[&](const FString& Label,int32 Current,int32 MaxLevel,TFunction<void(int32)> Set)
        {
            Body->AddSlot().AutoHeight().Padding(16,12,16,0)[K::Text(Label.ToUpper(),K::Font::SectionHeader(),K::Color::Tertiary())];
            const TCHAR* Names[]={TEXT("Off"),TEXT("Low"),TEXT("Medium"),TEXT("High")};
            TArray<FString> Items;for(int32 I=0;I<=FMath::Clamp(MaxLevel,0,3);++I)Items.Add(Names[I]);
            Body->AddSlot().AutoHeight()[K::Segmented(Items,FMath::Min(Current,Items.Num()-1),[this,Set](int32 I){Set(I);ACERuntimeOptions::Apply();BuildPanel();})];
        };
        Choice(TEXT("Shadows"),Video->GetShadowQuality(),ACEMobile::MaxShadowQuality(),[Video](int32 V){Video->SetShadowQuality(V);Video->ApplyNonResolutionSettings();Video->SaveSettings();});
        Choice(TEXT("Texture detail"),Video->GetTextureQuality(),ACEMobile::MaxTextureQuality(),[Video](int32 V){Video->SetTextureQuality(V);Video->ApplyNonResolutionSettings();Video->SaveSettings();});
        // Field of view: 60-120 degrees (90 is retail's default).
        {
            const float Fov=ACERuntimeOptions::Get(TEXT("FieldOfViewDegrees"));
            Body->AddSlot().AutoHeight().Padding(16,12,16,0)[K::Text(FString::Printf(TEXT("FIELD OF VIEW · %.0f°"),Fov),K::Font::SectionHeader(),K::Color::Tertiary())];
            Body->AddSlot().AutoHeight().Padding(8,0)[K::Slider((Fov-60.f)/60.f,[this](float V){if(PC)PC->MobileSetFieldOfView(FMath::RoundToFloat(60.f+V*60.f));})];
        }
        // World resolution (Mac): the 3D world's share of the window's pixels; text stays sharp.
        if(ACEMobile::IsDesktopUI())
        {
            const int32 Pct=FMath::RoundToInt(ACERuntimeOptions::Get(TEXT("WorldResolution")));
            const int32 Steps[]={100,75,50};
            Body->AddSlot().AutoHeight().Padding(16,12,16,0)[K::Text(TEXT("WORLD RESOLUTION"),K::Font::SectionHeader(),K::Color::Tertiary())];
            Body->AddSlot().AutoHeight()[K::Segmented({TEXT("Full"),TEXT("75%"),TEXT("50%")},Pct>87?0:Pct>62?1:2,
                [this,Steps](int32 I){ACERuntimeOptions::Set(TEXT("WorldResolution"),float(Steps[I]));ACERuntimeOptions::Apply();BuildPanel();})];
            Body->AddSlot().AutoHeight().Padding(16,4,16,6)[K::Text(TEXT("Lower draws the world with fewer pixels and runs faster. Text and windows stay sharp."),K::Font::Footnote(),K::Color::Secondary(),true)];
        }
        Body->AddSlot().AutoHeight().Padding(16,12,16,0)[K::Text(TEXT("FRAME RATE"),K::Font::SectionHeader(),K::Color::Tertiary())];
        Body->AddSlot().AutoHeight()[K::Segmented({TEXT("30 fps"),TEXT("60 fps")},Video->GetFrameRateLimit()<=31?0:1,[this,Video](int32 I){Video->SetFrameRateLimit(I==0?30:60);Video->ApplyNonResolutionSettings();Video->SaveSettings();BuildPanel();})];
        TArray<TSharedRef<SWidget>> Rows;
        {const bool On=ACERuntimeOptions::DynamicLightingQuality()!=0;K::FRow R;R.Title=TEXT("Dynamic lights");R.Subtitle=TEXT("Spell and torch light");
         R.Accessory=K::Switch(On,[this](){ACERuntimeOptions::Set(TEXT("DynamicLightingQuality"),ACERuntimeOptions::DynamicLightingQuality()?0:2);ACERuntimeOptions::Apply();BuildPanel();});Rows.Add(K::Row(R));}
        if(ACEMobile::IsDesktopUI())
        {const bool On=ACERuntimeOptions::Get(TEXT("ShowFrameRate"))>.5f;K::FRow R;R.Title=TEXT("Frame rate counter");R.Subtitle=TEXT("Top right corner; /fps also toggles it");
         auto Flip=[this](){ACERuntimeOptions::Set(TEXT("ShowFrameRate"),ACERuntimeOptions::Get(TEXT("ShowFrameRate"))>.5f?0.f:1.f);ACERuntimeOptions::Apply();BuildPanel();};
         R.Accessory=K::Switch(On,Flip);R.OnTap=Flip;Rows.Add(K::Row(R));}
        Body->AddSlot().AutoHeight().Padding(0,12,0,0)[K::Section(FString(),Rows,
#if PLATFORM_IOS
            TEXT("30 fps saves battery. Higher shadow and texture levels are hidden on iPhone: they need more memory than iOS gives the game.")
#else
            TEXT("30 fps saves battery.")
#endif
            )];
        if(ACEMobile::IsDesktopUI())
            Body->AddSlot().AutoHeight().Padding(14,10,14,0)[K::Text(FACEDesktopDisplay::DescribeDrawing(PC),K::Font::Footnote(),K::Color::Secondary(),true)];
        return Body;
    }

    // ------------------------------------------------------------ Actions (long-press Use): context menu
    if(Page=="Actions")
    {
        FACEWorldObject O;
        if(!Client->GetWorldObject(Client->GetSelectedObject().Guid,O)){Body->AddSlot().AutoHeight().Padding(8)[K::Text(TEXT("Tap something in the world first."),K::Font::Body(),K::Color::Secondary())];return Body;}
        Subtitle=ACERetailObjectNames::Name(O);
        TArray<TSharedRef<SWidget>> Rows;
        auto Add=[&](const FString& Label,bool Danger,TFunction<void()> Run){K::FRow R;R.Title=Label;R.TitleColor=Danger?K::Color::Danger():FLinearColor::Transparent;R.OnTap=MoveTemp(Run);Rows.Add(K::Row(R));};
        Add(UseLabel(),false,[this](){ClosePanel();PC->MobileAction("Use");});
        if(O.IsWorldLootable())Add(TEXT("Pick up"),false,[this](){ClosePanel();PC->MobileAction("Pick up");});
        Add(TEXT("Appraise"),false,[this](){OpenPanel("Inspect");});
        if(B && (O.ItemType & ACEItemType::Creature) && O.IsAttackable() && !O.bIsPlayer)Add(TEXT("Attack"),false,[this,B](){ClosePanel();if(B->CombatMode==1)B->ToggleCombatModeHotkey();});
        if(O.bIsPlayer || ((O.ItemType & ACEItemType::Creature) && !O.IsAttackable()))Add(TEXT("Give an item"),false,[this](){OpenPanel("Give");});
        Add(TEXT("Deselect"),true,[this](){ClosePanel();Client->SelectObject(0);});
        Body->AddSlot().AutoHeight()[K::Section(FString(),Rows)];
        return Body;
    }

    // ------------------------------------------------------------ Cheats (ACE admin commands)
    if(Page=="Cheats" && B)
    {
        Subtitle=TEXT("Admin commands; your account needs access level 5");
        auto Run=[this,B](const FString& Command){B->DispatchActionDeckCommand(Command);ClosePanel();SetLogOpen(true);};
        auto Group=[&](const FString& Header,const TArray<TPair<FString,FString>>& Items,const FString& Footer=FString())
        {
            TArray<TSharedRef<SWidget>> Rows;
            for(const auto& It:Items){K::FRow R;R.Title=It.Key;R.Subtitle=It.Value;R.OnTap=[Run,C=It.Value](){Run(C);};Rows.Add(K::Row(R));}
            Body->AddSlot().AutoHeight()[K::Section(Header,Rows,Footer)];
        };
        Group(TEXT("You"),{{TEXT("God mode"),TEXT("@god")},{TEXT("Back to mortal"),TEXT("@ungod")},{TEXT("Never die"),TEXT("@neversaydie on")},{TEXT("Can die again"),TEXT("@neversaydie off")},
            {TEXT("Heal fully"),TEXT("@heal")},{TEXT("Buff me with everything"),TEXT("@buff")},{TEXT("Run boost"),TEXT("@run on")}});
        Group(TEXT("Experience and spells"),{{TEXT("+10 million XP"),TEXT("@grantxp 10000000")},{TEXT("+1 billion XP"),TEXT("@grantxp 1000000000")},
            {TEXT("Max level (275)"),TEXT("@grantxp 191226310247")},{TEXT("Spend all XP"),TEXT("@spendallxp")},{TEXT("Learn all spells"),TEXT("@addallspells")}});
        Group(TEXT("Teleport"),{{TEXT("Holtburg"),TEXT("@telepoi Holtburg")},{TEXT("Shoushi"),TEXT("@telepoi Shoushi")},{TEXT("Yaraq"),TEXT("@telepoi Yaraq")},{TEXT("List all places"),TEXT("@telepoi list")}});
        auto Line=[&](const FString& Hint,const FString& Prefix,const FString& Label)
        {
            auto Value=MakeShared<FString>();
            auto Send=[Run,Value,Prefix](){FString A=Value->TrimStartAndEnd();if(A.IsEmpty())return;if(Prefix.IsEmpty() && !A.StartsWith(TEXT("@")) && !A.StartsWith(TEXT("/")))A=TEXT("@")+A;Run(Prefix+A);};
            Body->AddSlot().AutoHeight().Padding(0,8,0,0)[SNew(SHorizontalBox)
                +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,6,0)[Field(FString(),Hint,[Value](const FString& V){*Value=V;},Send)]
                +SHorizontalBox::Slot().AutoWidth()[K::Button(Label,Send,K::EButton::Secondary,true,34)]];
        };
        Line(TEXT("Place name"),TEXT("@telepoi "),TEXT("Teleport"));
        Line(TEXT("Item weenie id or class name, then amount"),TEXT("@ci "),TEXT("Create"));
        Line(TEXT("Any command, for example @tele 0x7D640013 [10 10 0]"),FString(),TEXT("Send"));
        Body->AddSlot().AutoHeight().Padding(14,8)[K::Text(TEXT("To unlock: type  set-accountaccess <account> 5  in the ACE server window, then log in again."),K::Font::Footnote(),K::Color::Tertiary(),true)];
        return Body;
    }

    // ------------------------------------------------------------ Message / confirmation popups
    if(Page=="Confirmation")
    {
        Body->AddSlot().AutoHeight().Padding(4,4,4,14)[K::Text(ConfirmationText,K::Font::Body(),K::Color::Label(),true)];
        Body->AddSlot().AutoHeight().Padding(0,3)[K::Button(ConfirmationPopupId?TEXT("OK"):TEXT("Yes"),[this](){ResolveConfirmation(true);},K::EButton::Primary)];
        if(!ConfirmationPopupId)Body->AddSlot().AutoHeight().Padding(0,3)[K::Button(TEXT("No"),[this](){ResolveConfirmation(false);})];
        return Body;
    }
    if(auto W=BuildPagesInspect(Page,Subtitle,Accessory))return W;
    if(auto W=BuildPagesTrade(Page,Subtitle,Accessory))return W;
    if(auto W=BuildPagesSocial(Page,Subtitle,Accessory))return W;
    if(auto W=BuildPagesSettings(Page,Subtitle,Accessory))return W;
    return nullptr;
}

void UACEMobileWidget::RefreshBookResults()
{
    if(!BookResults || !Client)return;
    auto* Dat=GetGameInstance()->GetSubsystem<UACEDatSubsystem>();if(!Dat)return;
    BookResults->ClearChildren();
    static const TCHAR* Schools[]={TEXT(""),TEXT("War"),TEXT("Life"),TEXT("Item"),TEXT("Creature"),TEXT("Void")};
    const FString Query=BookQuery.TrimStartAndEnd();
    // Rows (icon, name, level and school): AC reuses icons across levels, so icons alone aren't enough.
    struct FEntry{int32 Id;FString Name;uint32 School,Level;};
    TArray<FEntry> Entries;
    for(int32 Id:Client->GetKnownSpells())
    {
        FString Name;uint32 Did=0,School=0,Level=0;
        if(!Id || !Dat->TryGetSpellInfo(Id,Name,Did) || !Dat->TryGetSpellSchoolAndLevel(Id,School,Level))continue;
        if(School<1 || School>5 || Level<1 || Level>8)continue;
        if((!Query.IsEmpty() && !Name.Contains(Query,ESearchCase::IgnoreCase)) || (BookSchool && School!=uint32(BookSchool)) || (BookLevel && Level!=uint32(BookLevel)))continue;
        Entries.Add({Id,Name,School,Level});
    }
    Entries.Sort([](const FEntry& A,const FEntry& B){return A.School!=B.School?A.School<B.School:A.Name<B.Name;});
    TArray<TSharedRef<SWidget>> Rows;
    for(const auto& E:Entries)
    {
        if(Rows.Num()>=120)break;
        K::FRow R;R.Title=E.Name;R.Subtitle=FString::Printf(TEXT("Level %u · %s"),E.Level,Schools[E.School]);R.Icon=SpellIcon(E.Id);R.bSelected=E.Id==BookSpell;
        R.OnTap=[this,Id=E.Id](){BookSpell=BookSpell==Id?0:Id;BuildPanel();};
        R.OnLongPress=[this,Id=E.Id](){ClosePanel();CastSpell(Id);};
        Rows.Add(K::Row(R));
    }
    if(Rows.IsEmpty())BookResults->AddSlot().AutoHeight().Padding(8)[K::Text(Client->GetKnownSpells().IsEmpty()?TEXT("You haven't learned any spells yet."):TEXT("No spells match. Try another school or level."),K::Font::Body(),K::Color::Secondary())];
    else BookResults->AddSlot().AutoHeight()[K::Section(FString::Printf(TEXT("%d spells"),Rows.Num()),Rows,TEXT("Tap a spell for details. Long-press to cast it."))];
}
