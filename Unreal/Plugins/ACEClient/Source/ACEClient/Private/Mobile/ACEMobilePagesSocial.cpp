// iPhone touch HUD: Fellowship and Allegiance, native iOS-style pages built with
// ACEMobileKit. Data and behaviour follow the VR menu (Private/VR/ACEVRMenuPages.cpp,
// BuildFellowship / BuildAllegiance). Called from BuildKitPage2 (ACEMobileSheets2.cpp).
#include "Mobile/ACEMobileWidget.h"
#include "Mobile/ACEMobileKit.h"
#include "ACEPlayerController.h"
#include "ACEClientSubsystem.h"
#include "ACESession.h"
#include "ACECharacterOptions.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"

namespace K=ACEMobileKit;

namespace
{
/** Rounded text field on a fill, iOS search-field style (same as Sheets2). */
TSharedRef<SWidget> SocialField(const FString& Value,const FString& Hint,TFunction<void(const FString&)> Changed,TFunction<void()> Commit=nullptr)
{
    static FEditableTextBoxStyle Style=[](){FEditableTextBoxStyle S=FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");
        const FSlateBrush None=*FCoreStyle::Get().GetBrush("NoBrush");S.SetBackgroundImageNormal(None).SetBackgroundImageHovered(None).SetBackgroundImageFocused(None).SetBackgroundImageReadOnly(None);
        S.SetForegroundColor(FSlateColor(K::Color::Label()));S.SetFocusedForegroundColor(FSlateColor(K::Color::Label()));return S;}();
    return K::Material(SNew(SBox).HeightOverride(44).VAlign(VAlign_Center)[SNew(SEditableTextBox).Style(&Style).Font(K::Font::Body()).Text(FText::FromString(Value))
        .HintText(FText::FromString(Hint)).OnTextChanged_Lambda([Changed](const FText& T){Changed(T.ToString());})
        .OnTextCommitted_Lambda([Commit](const FText&,ETextCommit::Type Type){if(Commit && Type==ETextCommit::OnEnter)Commit();})],
        K::ControlRadius,FMargin(10,0),false,K::Color::Fill());
}
/** Small vital bar (120x5). The fill reads live data every frame, so vitals updates
 *  don't rebuild the page (a rebuild would also reset the sheet's scroll position). */
TSharedRef<SWidget> SocialVitalBar(TFunction<float()> Fraction,FLinearColor Color)
{
    static const FSlateRoundedBoxBrush Pill(FLinearColor::White,2.5f);
    return SNew(SBox).WidthOverride(120).HeightOverride(5)[SNew(SOverlay)
        +SOverlay::Slot()[SNew(SBorder).BorderImage(&Pill).BorderBackgroundColor(K::Color::Fill()).Padding(0)]
        +SOverlay::Slot().HAlign(HAlign_Left)[SNew(SBox).WidthOverride_Lambda([Fraction](){return FOptionalSize(120.f*FMath::Clamp(Fraction(),0.f,1.f));})
            [SNew(SBorder).BorderImage(&Pill).BorderBackgroundColor(Color).Padding(0)]]];
}
/** Fellowship preferences (character options) listed by the VR page. */
const int32 SocialFellowOptions[]={0x02,0x12,0x0F,0x11};
const FName KeyFellowAsked("Fellowship.Requested"),KeyFellowMember("Fellowship.Member"),KeyFellowConfirm("Fellowship.Confirm"),KeyFellowShare("Fellowship.ShareXP"),
    KeyFellowName("Fellowship.Name"),KeyFellowError("Fellowship.Error"),KeyAllegAsked("Allegiance.Requested"),KeyAllegVassal("Allegiance.Vassal"),KeyAllegConfirm("Allegiance.Confirm");
}

TSharedPtr<SWidget> UACEMobileWidget::BuildPagesSocial(FName Page,FString& Subtitle,TSharedPtr<SWidget>& Accessory)
{
    if(Page!="Fellowship" && Page!="Allegiance")return nullptr;
    const auto Session=Client?Client->GetSession():nullptr;
    if(!Client || !PC || !Session)return nullptr;
    bKitWide=true;
    const int32 Self=Client->GetPlayerGuid();
    // Once per open (or push / pop back to it): ask the server for fresh data, as the VR menu's OpenPage does.
    const bool bFellowPage=Page=="Fellowship";
    if(PendingSheetMotion!=0 || !PageInts.Contains(bFellowPage?KeyFellowAsked:KeyAllegAsked))
    {
        if(bFellowPage){PageInts.Add(KeyFellowAsked,1);PageInts.Remove(KeyFellowMember);PageInts.Remove(KeyFellowConfirm);PageText.Remove(KeyFellowError);Client->SendFellowshipUpdateRequest(true);}
        else{PageInts.Add(KeyAllegAsked,1);PageInts.Remove(KeyAllegVassal);PageInts.Remove(KeyAllegConfirm);Client->SendAllegianceUpdateRequest(true);}
    }
    auto Body=SNew(SVerticalBox);
    auto Header=[&](const FString& Label){Body->AddSlot().AutoHeight().Padding(16,14,16,6)[K::Text(Label.ToUpper(),K::Font::SectionHeader(),K::Color::Tertiary())];};
    auto Footnote=[&](const FString& Value,FLinearColor Color){Body->AddSlot().AutoHeight().Padding(16,8,16,10)[K::Text(Value,K::Font::Footnote(),Color,true)];};
    auto EmptyState=[&](const FString& Title,const FString& Detail)
    {
        // Left-aligned: wrapped text in a centred slot would never get a width to wrap at.
        Body->AddSlot().AutoHeight().Padding(16,18,16,4)[K::Text(Title,K::Font::Title(),K::Color::Label())];
        Body->AddSlot().AutoHeight().Padding(16,0,16,16)[K::Text(Detail,K::Font::Subhead(),K::Color::Secondary(),true)];
    };
    // The selected world target, when it is another player.
    FACEWorldObject Target;const int32 TargetGuid=Client->GetSelectedObject().Guid;
    const bool TargetIsPlayer=TargetGuid && TargetGuid!=Self && Client->GetWorldObject(TargetGuid,Target) && Target.bIsPlayer;

    // ------------------------------------------------------------ Fellowship
    if(bFellowPage)
    {
        const auto& F=Session->GetFellowship();
        auto OptionRows=[this](TArray<TSharedRef<SWidget>>& Rows)
        {
            for(int32 Id:SocialFellowOptions)if(const auto* O=ACECharacterOptions::Find(Id))
            {
                auto Flip=[this,Id](){if(Client){Client->SendSetSingleCharacterOption(Id,!Client->IsCharacterOptionSet(Id));BuildPanel();}};
                K::FRow R;R.Title=O->Label;R.Accessory=K::Switch(Client->IsCharacterOptionSet(Id),Flip);R.OnTap=Flip;Rows.Add(K::Row(R));
            }
        };
        if(!F.bValid)
        {
            Subtitle=TEXT("Hunt together and share experience");
            EmptyState(TEXT("You're not in a fellowship"),TEXT("Name a new fellowship to lead it, or ask a leader to recruit you."));
            const int32* ShareValue=PageInts.Find(KeyFellowShare);const bool Share=!ShareValue || *ShareValue!=0;
            auto Create=[this]()
            {
                if(!Client)return;
                const FString Name=PageText.FindRef(KeyFellowName).TrimStartAndEnd();
                if(Name.IsEmpty()){PageText.Add(KeyFellowError,TEXT("Enter a name for the fellowship first."));K::Haptic(K::EHaptic::Error);BuildPanel();return;}
                const int32* S=PageInts.Find(KeyFellowShare);
                PageText.Remove(KeyFellowError);Client->SendFellowshipCreate(Name,!S || *S!=0);K::Haptic(K::EHaptic::Success);LocalLine(TEXT("Creating fellowship..."));
            };
            Body->AddSlot().AutoHeight()[SocialField(PageText.FindRef(KeyFellowName),TEXT("Fellowship name"),[this](const FString& V){PageText.Add(KeyFellowName,V);},Create)];
            if(const FString* Error=PageText.Find(KeyFellowError))Footnote(*Error,K::Color::Danger());
            TArray<TSharedRef<SWidget>> Rows;
            {
                auto Flip=[this,Share](){PageInts.Add(KeyFellowShare,Share?0:1);BuildPanel();};
                K::FRow R;R.Title=TEXT("Share experience");R.Subtitle=TEXT("Members split the experience they earn");R.Accessory=K::Switch(Share,Flip);R.OnTap=Flip;Rows.Add(K::Row(R));
            }
            Body->AddSlot().AutoHeight().Padding(0,8,0,0)[K::Section(FString(),Rows,TEXT("Experience sharing can't be changed after the fellowship is created."))];
            Body->AddSlot().AutoHeight().Padding(0,0,0,8)[K::Button(TEXT("Create fellowship"),Create,K::EButton::Primary)];
            TArray<TSharedRef<SWidget>> Prefs;OptionRows(Prefs);
            if(Prefs.Num())Body->AddSlot().AutoHeight()[K::Section(TEXT("Preferences"),Prefs)];
            return Body;
        }
        const bool Leader=F.LeaderGuid==Self;
        const bool Full=F.Members.Num()>=9;
        const bool CanRecruit=(Leader || F.bOpen) && !Full;
        auto IsMember=[&F](int32 Guid){return F.Members.ContainsByPredicate([Guid](const FACEFellowshipMember& M){return M.Guid==Guid;});};
        Subtitle=FString::Printf(TEXT("%s · %d of 9 members"),*F.Name,F.Members.Num());

        // Members: leader first, then in the server's order.
        auto Members=F.Members;
        Members.StableSort([Lead=F.LeaderGuid](const FACEFellowshipMember& A,const FACEFellowshipMember& B){return A.Guid==Lead && B.Guid!=Lead;});
        int32 Picked=PageInts.FindRef(KeyFellowMember);
        if(Picked==Self || !IsMember(Picked))Picked=0;
        auto Live=[this](int32 Guid,int32 Kind)->TFunction<float()>
        {
            return [this,Guid,Kind]()->float
            {
                const auto S=Client?Client->GetSession():nullptr;if(!S)return 0.f;
                for(const auto& M:S->GetFellowship().Members)if(M.Guid==Guid)
                {
                    const int32 Cur=Kind==0?M.HealthCur:Kind==1?M.StaminaCur:M.ManaCur,Max=Kind==0?M.HealthMax:Kind==1?M.StaminaMax:M.ManaMax;
                    return Max>0?float(Cur)/float(Max):0.f;
                }
                return 0.f;
            };
        };
        TArray<TSharedRef<SWidget>> Rows;
        for(const auto& M:Members)
        {
            K::FRow R;R.Title=M.Guid==Self?M.Name+TEXT(" (you)"):M.Name;
            R.Subtitle=FString::Printf(TEXT("Level %d%s"),M.Level,M.Guid==F.LeaderGuid?TEXT(" · Leader"):TEXT(""));
            R.Accessory=SNew(SVerticalBox)
                +SVerticalBox::Slot().AutoHeight().Padding(0,1.5f)[SocialVitalBar(Live(M.Guid,0),K::Color::Danger())]
                +SVerticalBox::Slot().AutoHeight().Padding(0,1.5f)[SocialVitalBar(Live(M.Guid,1),K::Color::Yellow())]
                +SVerticalBox::Slot().AutoHeight().Padding(0,1.5f)[SocialVitalBar(Live(M.Guid,2),K::Color::Blue())];
            R.bSelected=M.Guid==Picked;
            if(M.Guid!=Self)
            {
                R.OnTap=[this,Id=M.Guid,Picked](){PageInts.Add(KeyFellowMember,Picked==Id?0:Id);K::Haptic(K::EHaptic::Selection);BuildPanel();};
                R.OnLongPress=[this,Id=M.Guid](){PageInts.Add(KeyFellowMember,Id);BuildPanel();};
            }
            Rows.Add(K::Row(R));
        }
        Body->AddSlot().AutoHeight()[K::Section(TEXT("Members"),Rows,Picked?FString():Leader?TEXT("Tap a member to make them leader or dismiss them."):TEXT("Tap a member to target them."))];
        // Actions on the tapped member.
        if(const FACEFellowshipMember* M=Picked?Members.FindByPredicate([Picked](const FACEFellowshipMember& E){return E.Guid==Picked;}):nullptr)
        {
            auto Done=[this](){PageInts.Remove(KeyFellowMember);BuildPanel();};
            TArray<K::FMenuAction> Actions;
            Actions.Add({TEXT("Select as target"),FString(),false,[this,Done,Id=Picked](){if(Client)Client->SelectObject(Id);Done();}});
            if(Leader)
            {
                Actions.Add({TEXT("Make leader"),FString(),false,[this,Done,Id=Picked](){if(Client){Client->SendFellowshipAssignNewLeader(Id);K::Haptic(K::EHaptic::Success);}Done();}});
                Actions.Add({TEXT("Dismiss from fellowship"),FString(),true,[this,Done,Id=Picked](){if(Client){Client->SendFellowshipDismiss(Id);K::Haptic(K::EHaptic::Warning);}Done();}});
            }
            Actions.Add({TEXT("Cancel"),FString(),false,Done});
            Body->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0,0,0,10)[K::MenuList(M->Name,Actions)];
        }

        // Recruit: the selected target first, then other players nearby.
        Header(TEXT("Recruit"));
        const bool TargetEligible=TargetIsPlayer && !IsMember(TargetGuid);
        Body->AddSlot().AutoHeight()[K::Button(TargetEligible?FString::Printf(TEXT("Recruit %s"),*Target.Name):TEXT("Recruit your target"),
            [this,TargetGuid](){if(Client){Client->SendFellowshipRecruit(TargetGuid);K::Haptic(K::EHaptic::Success);}},K::EButton::Primary,TargetEligible && CanRecruit)];
        {
            FString Note;
            if(Full)Note=TEXT("The fellowship is full.");
            else if(!CanRecruit)Note=TEXT("Only the leader can recruit while the fellowship is closed.");
            else if(!TargetEligible)Note=TEXT("Tap a player in the world to target them.");
            if(F.bLocked)Note=(Note.IsEmpty()?FString():Note+TEXT(" "))+TEXT("This fellowship is locked, so new members may not be able to join.");
            if(!Note.IsEmpty())Footnote(Note,K::Color::Tertiary());
        }
        {
            TArray<const FACEWorldObject*> Near;
            for(const auto& Pair:Session->GetWorldObjects())
            {
                const auto& O=Pair.Value;
                if(!O.bIsPlayer || O.Guid==Self || O.Guid==TargetGuid || !O.IsSelectableWorldObject() || IsMember(O.Guid))continue;
                Near.Add(&O);
            }
            Near.Sort([](const FACEWorldObject& A,const FACEWorldObject& B){return A.Name<B.Name;});
            TArray<TSharedRef<SWidget>> NearRows;
            for(const FACEWorldObject* O:Near)
            {
                if(NearRows.Num()>=8)break;
                K::FRow R;R.Title=O->Name;
                R.Accessory=K::Button(TEXT("Recruit"),[this,Id=O->Guid](){if(Client){Client->SendFellowshipRecruit(Id);K::Haptic(K::EHaptic::Success);}},K::EButton::Secondary,CanRecruit,44);
                R.OnTap=[this,Id=O->Guid](){if(Client)Client->SelectObject(Id);K::Haptic(K::EHaptic::Selection);};
                NearRows.Add(K::Row(R));
            }
            if(NearRows.Num())Body->AddSlot().AutoHeight().Padding(0,4,0,0)[K::Section(TEXT("Players nearby"),NearRows,TEXT("Tap a name to target that player."))];
        }

        // Options.
        TArray<TSharedRef<SWidget>> Opts;
        {
            auto Flip=[this,Open=F.bOpen](){if(Client)Client->SendFellowshipChangeOpenness(!Open);};
            K::FRow R;R.Title=TEXT("Open fellowship");R.Subtitle=TEXT("Any member can recruit");R.Accessory=K::Switch(F.bOpen,Flip,Leader);if(Leader)R.OnTap=Flip;Opts.Add(K::Row(R));
        }
        {
            K::FRow R;R.Title=TEXT("Share experience");R.Subtitle=F.bShareXP?(F.bEvenShare?TEXT("Split evenly"):TEXT("Split by level")):TEXT("Each member keeps their own");
            R.Accessory=K::Switch(F.bShareXP,[](){},false);Opts.Add(K::Row(R));
        }
        OptionRows(Opts);
        Body->AddSlot().AutoHeight().Padding(0,4,0,0)[K::Section(TEXT("Options"),Opts,Leader?TEXT("Experience sharing is set when the fellowship is created."):TEXT("Only the leader can open or close the fellowship. Experience sharing is set when it is created."))];

        // Leave (and disband, for the leader): tap twice to confirm.
        const int32 Confirm=PageInts.FindRef(KeyFellowConfirm);
        auto Twice=[this,Confirm](int32 Which,TFunction<void()> Run){return [this,Confirm,Which,Run]()
        {
            if(Confirm==Which){PageInts.Remove(KeyFellowConfirm);K::Haptic(K::EHaptic::Warning);Run();}
            else{PageInts.Add(KeyFellowConfirm,Which);K::Haptic(K::EHaptic::Warning);}
            BuildPanel();
        };};
        TArray<TSharedRef<SWidget>> Danger;
        {K::FRow R;R.Title=Confirm==1?TEXT("Tap again to leave"):TEXT("Leave fellowship");R.TitleColor=K::Color::Danger();R.OnTap=Twice(1,[this](){if(Client)Client->SendFellowshipQuit(false);});Danger.Add(K::Row(R));}
        if(Leader){K::FRow R;R.Title=Confirm==2?TEXT("Tap again to disband"):TEXT("Disband fellowship");R.TitleColor=K::Color::Danger();R.OnTap=Twice(2,[this](){if(Client)Client->SendFellowshipQuit(true);});Danger.Add(K::Row(R));}
        Body->AddSlot().AutoHeight().Padding(0,4,0,0)[K::Section(FString(),Danger,Leader?TEXT("Disbanding ends the fellowship for everyone."):FString())];
        return Body;
    }

    // ------------------------------------------------------------ Allegiance
    const auto& A=Session->GetAllegiance();
    const bool InAllegiance=A.bValid && (A.PatronGuid!=0 || !A.Vassals.IsEmpty());
    const bool IsVassal=TargetIsPlayer && A.Vassals.ContainsByPredicate([TargetGuid](const FACEAllegianceMember& M){return M.Guid==TargetGuid;});
    const bool CanSwear=TargetIsPlayer && A.PatronGuid==0 && !IsVassal;
    auto Swear=[&]()
    {
        Body->AddSlot().AutoHeight().Padding(0,4,0,0)[K::Button(TargetIsPlayer?FString::Printf(TEXT("Swear allegiance to %s"),*Target.Name):TEXT("Swear allegiance to your target"),
            [this,TargetGuid](){if(Client){Client->SendSwearAllegiance(TargetGuid);K::Haptic(K::EHaptic::Success);}},K::EButton::Primary,CanSwear)];
        if(A.PatronGuid)Footnote(TEXT("You already have a patron. Break with them before swearing to someone else."),K::Color::Tertiary());
        else if(!TargetIsPlayer)Footnote(TEXT("Tap a player in the world to target them."),K::Color::Tertiary());
        else if(IsVassal)Footnote(TEXT("Your target is already your vassal."),K::Color::Tertiary());
    };
    if(!InAllegiance)
    {
        EmptyState(TEXT("You're not in an allegiance"),TEXT("Swear allegiance to a player to make them your patron. Players who swear to you become your vassals."));
        Swear();
        return Body;
    }
    Subtitle=A.AllegianceName.IsEmpty()?FString::Printf(TEXT("Rank %d"),A.Rank):A.AllegianceName;
    auto Person=[&](const FACEAllegianceMember& M,const FString& Name,int32 Guid)
    {
        K::FRow R;R.Title=Guid==Self?Name+TEXT(" (you)"):Name;
        if(M.Guid==Guid && M.Level>0)R.Subtitle=FString::Printf(TEXT("Level %d · rank %d"),M.Level,M.Rank);
        else if(M.Guid==Guid)R.Subtitle=FString::Printf(TEXT("Rank %d"),M.Rank);
        if(M.Guid==Guid && Guid!=Self){R.Trailing=M.bOnline?TEXT("Online"):TEXT("Offline");if(M.bOnline)R.TrailingColor=K::Color::Success();}
        return R;
    };
    // Your allegiance at a glance.
    {
        TArray<TSharedRef<SWidget>> Rows;
        auto Info=[&](const FString& Label,const FString& Value){K::FRow R;R.Title=Label;R.Trailing=Value;Rows.Add(K::Row(R));};
        Info(TEXT("Your rank"),FString::FromInt(A.Rank));
        Info(TEXT("Followers"),K::Short(A.TotalMembers));
        Info(TEXT("Vassals"),FString::FromInt(A.TotalVassals));
        Info(TEXT("Experience passed up"),K::Short(A.SelfCPTithed));
        if(A.SelfCPCached)Info(TEXT("Experience waiting to pass up"),K::Short(A.SelfCPCached));
        Body->AddSlot().AutoHeight()[K::Section(TEXT("Your allegiance"),Rows)];
    }
    // Monarch and patron.
    auto Leader=[&](const FString& Title,const FACEAllegianceMember& M,const FString& Name,int32 Guid)
    {
        if(!Guid)return;
        K::FRow R=Person(M,Name,Guid);
        FACEWorldObject Here;
        if(Guid!=Self && Client->GetWorldObject(Guid,Here))R.OnTap=[this,Guid](){if(Client)Client->SelectObject(Guid);K::Haptic(K::EHaptic::Selection);};
        Body->AddSlot().AutoHeight()[K::Section(Title,{K::Row(R)})];
    };
    if(A.MonarchGuid==Self)
    {
        K::FRow R;R.Title=TEXT("You are the monarch");R.TitleColor=K::Color::Accent();
        Body->AddSlot().AutoHeight()[K::Section(TEXT("Monarch"),{K::Row(R)})];
    }
    else Leader(TEXT("Monarch"),A.Monarch,A.MonarchName,A.MonarchGuid);
    if(A.PatronGuid!=A.MonarchGuid || A.MonarchGuid==Self)Leader(TEXT("Patron"),A.Patron,A.PatronName,A.PatronGuid);
    else if(A.PatronGuid)Footnote(TEXT("Your monarch is also your patron."),K::Color::Tertiary());
    // Vassals.
    int32 Picked=PageInts.FindRef(KeyAllegVassal);
    if(!A.Vassals.ContainsByPredicate([Picked](const FACEAllegianceMember& M){return M.Guid==Picked;}))Picked=0;
    {
        TArray<TSharedRef<SWidget>> Rows;
        for(const auto& V:A.Vassals)
        {
            K::FRow R=Person(V,V.Name,V.Guid);
            if(V.CPTithed>0)R.Subtitle+=FString::Printf(TEXT(" · %s passed up"),*K::Short(V.CPTithed));
            R.bSelected=V.Guid==Picked;
            R.OnTap=[this,Id=V.Guid,Picked](){PageInts.Add(KeyAllegVassal,Picked==Id?0:Id);K::Haptic(K::EHaptic::Selection);BuildPanel();};
            R.OnLongPress=[this,Id=V.Guid](){PageInts.Add(KeyAllegVassal,Id);BuildPanel();};
            Rows.Add(K::Row(R));
        }
        if(Rows.IsEmpty()){K::FRow R;R.Title=TEXT("No vassals yet");R.TitleColor=K::Color::Secondary();Rows.Add(K::Row(R));}
        Body->AddSlot().AutoHeight()[K::Section(FString::Printf(TEXT("Vassals · %d"),A.Vassals.Num()),Rows,
            A.Vassals.IsEmpty()?TEXT("Players who swear allegiance to you appear here."):Picked?FString():TEXT("Tap a vassal for actions."))];
    }
    if(const FACEAllegianceMember* V=Picked?A.Vassals.FindByPredicate([Picked](const FACEAllegianceMember& E){return E.Guid==Picked;}):nullptr)
    {
        auto Done=[this](){PageInts.Remove(KeyAllegVassal);BuildPanel();};
        TArray<K::FMenuAction> Actions;
        FACEWorldObject Here;
        if(Client->GetWorldObject(Picked,Here))Actions.Add({TEXT("Select as target"),FString(),false,[this,Done,Id=Picked](){if(Client)Client->SelectObject(Id);Done();}});
        Actions.Add({TEXT("Release vassal"),FString(),true,[this,Done,Id=Picked](){if(Client){Client->SendBreakAllegiance(Id);K::Haptic(K::EHaptic::Warning);}Done();}});
        Actions.Add({TEXT("Cancel"),FString(),false,Done});
        Body->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0,0,0,10)[K::MenuList(V->Name,Actions)];
    }
    // Actions: swear to the target, break with the patron (tap twice).
    Header(TEXT("Actions"));
    Swear();
    if(A.PatronGuid)
    {
        const bool Armed=PageInts.FindRef(KeyAllegConfirm)!=0;
        K::FRow R;R.Title=Armed?TEXT("Tap again to break allegiance"):FString::Printf(TEXT("Break allegiance to %s"),*A.PatronName);R.TitleColor=K::Color::Danger();
        R.OnTap=[this,Armed,Patron=A.PatronGuid]()
        {
            if(Armed){PageInts.Remove(KeyAllegConfirm);if(Client)Client->SendBreakAllegiance(Patron);}
            else PageInts.Add(KeyAllegConfirm,1);
            K::Haptic(K::EHaptic::Warning);BuildPanel();
        };
        Body->AddSlot().AutoHeight().Padding(0,10,0,0)[K::Section(FString(),{K::Row(R)},TEXT("Breaking allegiance removes you and your vassals from your patron's allegiance."))];
    }
    return Body;
}

uint64 UACEMobileWidget::RefreshKeySocial(FName Page) const
{
    if(Page!="Fellowship" && Page!="Allegiance")return 0;
    const auto Session=Client?Client->GetSession():nullptr;
    if(!Session)return 0;
    uint32 H=0;auto Mix=[&H](uint32 V){H=HashCombine(H,V);};
    const int32 Self=Client->GetPlayerGuid();
    const int32 TargetGuid=Client->GetSelectedObject().Guid;
    if(Page=="Fellowship")
    {
        // Vitals bars read live data (see SocialVitalBar), so only structure, levels and
        // options rebuild the page.
        const auto& F=Session->GetFellowship();
        Mix(F.bValid);Mix(GetTypeHash(F.Name));Mix(F.LeaderGuid);Mix(uint32(F.bOpen)|uint32(F.bShareXP)<<1|uint32(F.bEvenShare)<<2|uint32(F.bLocked)<<3);
        for(const auto& M:F.Members){Mix(M.Guid);Mix(GetTypeHash(M.Name));Mix(M.Level);}
        for(int32 Id:SocialFellowOptions)Mix(Client->IsCharacterOptionSet(Id));
        // Recruit candidates (only shown in a fellowship, so typing a new name never rebuilds).
        if(F.bValid)
        {
            Mix(TargetGuid);
            for(const auto& Pair:Session->GetWorldObjects())
                if(Pair.Value.bIsPlayer && Pair.Value.Guid!=Self && Pair.Value.IsSelectableWorldObject())Mix(Pair.Value.Guid);
        }
    }
    else
    {
        const auto& A=Session->GetAllegiance();
        Mix(A.bValid);Mix(GetTypeHash(A.AllegianceName));Mix(A.Rank);Mix(A.TotalMembers);Mix(A.TotalVassals);Mix(A.SelfCPCached);Mix(A.SelfCPTithed);
        Mix(A.MonarchGuid);Mix(GetTypeHash(A.MonarchName));Mix(A.PatronGuid);Mix(GetTypeHash(A.PatronName));
        for(const FACEAllegianceMember* M:{&A.Monarch,&A.Patron})
        {Mix(M->Guid);Mix(M->Level);Mix(M->Rank);Mix(M->bOnline);}
        for(const auto& V:A.Vassals){Mix(V.Guid);Mix(GetTypeHash(V.Name));Mix(V.Level);Mix(V.Rank);Mix(V.bOnline);Mix(V.CPTithed);}
        Mix(TargetGuid);
    }
    return uint64(H)|(uint64(1)<<32);
}
