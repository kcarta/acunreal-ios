// Kit launcher: accounts, worlds, game files and updates before login, for iPhone and the
// Mac interface. It presents the retail lobby's data natively and drives the lobby's own
// logic (UACELoginWidget: Keychain storage, server validation, public directory, DAT checks,
// updater, connect screen), so behaviour stays the same on every platform.
// Design: Docs/macOS/DESIGN.md ("Launcher and character creation").
#include "Mobile/ACEMobileWidget.h"
#include "Mobile/ACEMobileKit.h"
#include "Mobile/ACEMobileSafeArea.h"
#include "ACELoginWidget.h"
#include "ACELoginSettings.h"
#include "ACELobbyArt.h"
#include "ACEPlayerController.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACEUpdateSubsystem.h"
#include "ACEClientBuild.h"
#include "Mods/ACEPluginSubsystem.h"
#include "Components/TextBlock.h"
#include "Components/EditableTextBox.h"
#include "Engine/GameInstance.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/DateTime.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"

namespace K=ACEMobileKit;

namespace
{
const TSet<FName>& LauncherPages()
{
    static const TSet<FName> Pages={"Launcher","Account","Worlds","World","Directory","Game files","Updates"};
    return Pages;
}
FString Ago(int64 Unix)
{
    if(Unix<=0)return FString();
    const int64 S=FDateTime::UtcNow().ToUnixTimestamp()-Unix;
    if(S<120)return TEXT("just now");
    if(S<7200)return FString::Printf(TEXT("%lld min ago"),S/60);
    if(S<2*86400)return FString::Printf(TEXT("%lld h ago"),S/3600);
    return FString::Printf(TEXT("%lld days ago"),S/86400);
}
bool HasFile(const FString& Dir,const TCHAR* File){return !Dir.IsEmpty() && IFileManager::Get().FileSize(*(Dir/File))>0;}
TSharedRef<SWidget> Labelled(const FString& Label,TSharedRef<SWidget> Field)
{
    return SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight().Padding(6,10,6,6)[K::Text(Label,K::Font::Footnote(),K::Color::Secondary())]
        +SVerticalBox::Slot().AutoHeight()[Field];
}
TSharedRef<SWidget> Note(const FString& Text){return SNew(SBox).Padding(FMargin(8,6,8,10))[K::Text(Text,K::Font::Footnote(),K::Color::Tertiary(),true)];}
}

bool UACEMobileWidget::IsLauncherPage(FName Page){return LauncherPages().Contains(Page);}
UACELoginWidget* UACEMobileWidget::Lobby()const{return PC?PC->GetLoginWidget():nullptr;}

bool UACEMobileWidget::WantsLauncher()const
{
    if(!Client)return false;
    const auto State=Client->GetSessionState();
    const auto* L=Lobby();
    if(!L || !L->IsDefaultLayoutBuilt() || !L->bLoginSettingsLoaded)return false;
    // While connecting, the launcher shows its own "Entering Dereth" page over the retail
    // connect screen (which keeps running underneath and drives the progress), until the
    // character list takes over.
    if(L->IsConnectScreenVisible())return State!=EACESessionState::CharacterSelect && State!=EACESessionState::EnteringWorld && State!=EACESessionState::InWorld;
    return State==EACESessionState::Disconnected || State==EACESessionState::Failed;
}

void UACEMobileWidget::UpdateLauncher()
{
    if(!WantsLauncher())
    {
        if(IsLauncherPage(Panel))ClosePanel();
        return;
    }
    // Plugins can open from the launcher; anything else (or nothing) returns to Play.
    if(Panel.IsNone() || (!IsLauncherPage(Panel) && Panel!="Plugins" && !Panel.ToString().StartsWith(TEXT("Plugin:"))))OpenPanel("Launcher");
    // Pages showing live data (directory download, updater, saved lists) rebuild when it changes,
    // and once the retail art (backdrop, crest) has been decoded from the DAT.
    auto* Dat=GetGameInstance()->GetSubsystem<UACEDatSubsystem>();
    const bool HasArt=Dat && Dat->IsDatReady() && ACELobbyArt::Load(Dat);
    const auto* Lb=Lobby();
    const uint64 Key=HashCombine(HashCombine(RefreshKeyLauncher(Panel),GetTypeHash(HasArt)),GetTypeHash(Lb && Lb->IsConnectScreenVisible()));
    if(Key && Key!=KitRefreshKey){const bool First=KitRefreshKey==0;KitRefreshKey=Key;if(!First)BuildPanel();}
    // The lobby reports progress and problems in its status line; show it when it changes.
    if(auto* L=Lobby())if(L->StatusText)
    {
        const FString Status=L->StatusText->GetText().ToString();
        if(Status!=LauncherStatusShown){LauncherStatusShown=Status;if(Panel=="Launcher" || Panel=="World" || Panel=="Account" || Panel=="Game files")BuildPanel();}
    }
}

uint64 UACEMobileWidget::RefreshKeyLauncher(FName Page)const
{
    const auto* L=Lobby();
    if(!L || !IsLauncherPage(Page))return 0;
    uint64 Key=GetTypeHash(L->Profile.Servers.Num())^(uint64(L->Profile.Accounts.Num())<<8);
    if(Page=="Directory")Key=HashCombine(Key,HashCombine(GetTypeHash(L->Directory.Num()),GetTypeHash(L->bRefreshingDirectory)));
    if(Page=="Updates" && L->Updater)Key=HashCombine(Key,HashCombine(GetTypeHash(uint8(L->Updater->State)),GetTypeHash(L->Updater->Message)));
    if(Page=="Game files")if(auto* Dat=GetGameInstance()->GetSubsystem<UACEDatSubsystem>())Key=HashCombine(Key,GetTypeHash(Dat->GetDatDirectory()));
    return Key;
}

void UACEMobileWidget::LauncherPlay()
{
    auto* L=Lobby();
    if(!L)return;
    if(!L->Profile.SelectedServer()){OpenPanel("Worlds");return;}
    if(L->Profile.Accounts.IsEmpty() || L->Profile.SelectedAccountId.IsEmpty()){LauncherEditId.Reset();OpenPanel("Account");return;}
    // SelectServer loads the selected account into the lobby's fields; DoLogin stores it,
    // checks the game files and starts the connect screen.
    L->SelectServer(L->Profile.SelectedServerId);
    K::Haptic(K::EHaptic::Medium);
    L->DoLogin();
}

TSharedPtr<SWidget> UACEMobileWidget::BuildLauncherPage(FName Page,FString& Subtitle,TSharedPtr<SWidget>& Accessory)
{
    auto* L=Lobby();
    if(!L || !IsLauncherPage(Page))return nullptr;
    auto& Profile=L->Profile;
    auto Body=SNew(SVerticalBox);
    const FString Status=L->StatusText?L->StatusText->GetText().ToString():FString();
    auto* Dat=GetGameInstance()->GetSubsystem<UACEDatSubsystem>();
    const FString DatDir=Dat?Dat->GetDatDirectory():Profile.DatDirectory;
    const bool FilesReady=HasFile(DatDir,TEXT("client_portal.dat")) && HasFile(DatDir,TEXT("client_cell_1.dat"));
    const bool Desktop=ACEMobile::IsDesktopUI();

    // ------------------------------------------------ Play: the title screen's own column
    // (accounts as names, Enter Dereth, status). ShowLauncherScreen places the wordmark,
    // the world line and the navigation around it.
    if(Page=="Launcher" && L->IsConnectScreenVisible())
    {
        // Entering Dereth: the retail connect screen's progress, drawn in the launcher's style.
        const auto* World=Profile.SelectedServer();
        TWeakObjectPtr<UACELoginWidget> Weak(L);
        Body->AddSlot().AutoHeight()[K::CapsText(TEXT("Entering Dereth"),K::Color::Tertiary(),11)];
        Body->AddSlot().AutoHeight().Padding(0,6,0,0)[SNew(STextBlock).Font(K::Font::Serif(1,Desktop?40.f:28.f)).ColorAndOpacity(K::Color::Label()).AutoWrapText(true)
            .Text_Lambda([Weak](){auto* W=Weak.Get();return W && W->ConnectLabel?W->ConnectLabel->GetText():FText::GetEmpty();})];
        Body->AddSlot().AutoHeight().Padding(0,4,0,0)[SNew(STextBlock).Font(K::Font::Italic(Desktop?20.f:16.f)).ColorAndOpacity(K::Color::Secondary()).AutoWrapText(true)
            .Text_Lambda([Weak,Where=World?FString::Printf(TEXT("%s · %s"),*World->Name,*World->Host):FString()](){auto* W=Weak.Get();const FText D=W && W->ConnectDetail?W->ConnectDetail->GetText():FText::GetEmpty();
                return D.IsEmpty()?FText::FromString(Where):D;})];
        // Two meters, as the retail vials: the connection, then the update check.
        const float MeterW=Desktop?520.f:360.f;
        auto Meter=[&](const TCHAR* Label,bool bUpdate)
        {
            Body->AddSlot().AutoHeight().Padding(0,Desktop?26.f:16.f,0,6)[K::CapsText(Label,K::Color::Tertiary(),10)];
            Body->AddSlot().AutoHeight().HAlign(HAlign_Left)[SNew(SBox).WidthOverride(MeterW).HeightOverride(6)[SNew(SOverlay)
                +SOverlay::Slot()[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(K::Color::Parchment().CopyWithNewOpacity(.18f))]
                +SOverlay::Slot().HAlign(HAlign_Left)[SNew(SBox).WidthOverride_Lambda([Weak,bUpdate,MeterW](){auto* W=Weak.Get();return FOptionalSize(MeterW*FMath::Clamp(W?(bUpdate?W->UpdateVialFill:W->ConnectFill):0.f,0.f,1.f));})
                    [SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(bUpdate?K::Color::Gold():K::Color::Accent())]]]];
        };
        Meter(TEXT("Connection"),false);
        Meter(TEXT("Game update"),true);
        Body->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0,Desktop?28.f:14.f,0,0)[K::Pressable(SNew(SBox).MinDesiredHeight(Desktop?48.f:60.f).VAlign(VAlign_Center)
            [K::CapsText(TEXT("Cancel"),K::Color::Accent(),11)],[Weak](){if(auto* W=Weak.Get())W->RunAction(TEXT("cancelconnect"));},nullptr,0,false)];
        return Body;
    }
    if(Page=="Launcher")
    {
        const auto* World=Profile.SelectedServer();
        TArray<const FACELoginAccount*> Accounts;
        for(const auto& A:Profile.Accounts)Accounts.Add(&A);
        if(Profile.AccountSort==TEXT("recent"))Accounts.Sort([](const FACELoginAccount& A,const FACELoginAccount& B){return A.LastUsed>B.LastUsed;});
        else if(Profile.AccountSort!=TEXT("custom"))Accounts.Sort([](const FACELoginAccount& A,const FACELoginAccount& B){return A.DisplayName().Compare(B.DisplayName(),ESearchCase::IgnoreCase)<0;});
        const FACELoginAccount* Selected=nullptr;
        Body->AddSlot().AutoHeight()[K::CapsText(TEXT("Play as"),K::Color::Tertiary(),11)];
        // Mac: names side by side; iPhone: a column of names (thumb-sized rows).
        TSharedRef<SHorizontalBox> Across=SNew(SHorizontalBox);
        TSharedRef<SVerticalBox> Down=SNew(SVerticalBox);
        for(const auto* A:Accounts)
        {
            const bool On=A->Id==Profile.SelectedAccountId;
            if(On)Selected=A;
            const FString Id=A->Id;
            auto Name=SNew(SVerticalBox)
                +SVerticalBox::Slot().AutoHeight()[K::Text(A->DisplayName(),K::Font::Serif(1,Desktop?38.f:30.f),On?K::Color::Label():K::Color::Tertiary())]
                +SVerticalBox::Slot().AutoHeight().Padding(0,4,0,0)[K::Hairline(On?K::Color::Accent():FLinearColor::Transparent,2)];
            auto Item=K::Pressable(SNew(SBox).MinDesiredHeight(Desktop?0.f:52.f).VAlign(VAlign_Center)[Name],
                [this,L,Id](){L->RunAction(TEXT("selectaccount"),Id);BuildPanel();},[this,Id](){LauncherEditId=Id;OpenPanel("Account");},0,false);
            if(Desktop)Across->AddSlot().AutoWidth().VAlign(VAlign_Bottom).Padding(0,0,40,0)[Item];
            else Down->AddSlot().AutoHeight().HAlign(HAlign_Left)[Item]; // the underline spans the name only
        }
        auto AddAccount=K::Pressable(SNew(SBox).MinDesiredHeight(44).VAlign(VAlign_Center)[K::CapsText(TEXT("+ Account"),K::Color::Accent(),11)],[this](){LauncherEditId.Reset();OpenPanel("Account");},nullptr,0,false);
        if(Desktop)
        {
            Across->AddSlot().AutoWidth().VAlign(VAlign_Bottom).Padding(0,0,0,6)[AddAccount];
            Body->AddSlot().AutoHeight().Padding(0,12,0,0)[Across];
        }
        else
        {
            Down->AddSlot().AutoHeight()[AddAccount];
            Body->AddSlot().AutoHeight().Padding(0,4,0,0)[Down];
        }
        if(Selected)
        {
            const FString When=Ago(Selected->LastUsed);
            Body->AddSlot().AutoHeight().Padding(0,Desktop?14.f:6.f,0,0)[K::Text((When.IsEmpty()?FString(TEXT("Not played yet")):TEXT("Last played ")+When)+(World?TEXT(" · on ")+World->Name:FString()),K::Font::Italic(Desktop?21.f:17.f),K::Color::Secondary())];
        }
        if(Accounts.Num()>0)Body->AddSlot().AutoHeight().Padding(0,2,0,0)[K::Text(TEXT("Long-press a name to edit or remove it."),K::Font::Footnote(),K::Color::Tertiary())];
        const bool CanPlay=World && !Profile.SelectedAccountId.IsEmpty();
        auto Enter=SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth()[SNew(SBox).MinDesiredWidth(Desktop?300.f:0.f)[K::Button(CanPlay?TEXT("Enter Dereth"):World?TEXT("Add an account"):TEXT("Choose a world"),[this](){LauncherPlay();},K::EButton::Primary,true,Desktop?64.f:56.f)]];
        if(Desktop)Enter->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(22,0,0,0)[K::Text(TEXT("or press Return"),K::Font::Italic(19),K::Color::Tertiary())];
        Body->AddSlot().AutoHeight().Padding(0,Desktop?40.f:18.f,0,0)[Enter];
        if(!Status.IsEmpty())Body->AddSlot().AutoHeight().Padding(0,14,0,0)[K::Text(Status,K::Font::Italic(Desktop?19.f:16.f),K::Color::Warning(),true)];
        return Body;
    }

    // ------------------------------------------------ Account: add or edit (Keychain)
    if(Page=="Account")
    {
        const FACELoginAccount* A=LauncherEditId.IsEmpty()?nullptr:Profile.Accounts.FindByPredicate([&](const FACELoginAccount& E){return E.Id==LauncherEditId;});
        Subtitle=A?A->DisplayName():TEXT("New account");
        if(!PageText.Contains("AccUser") || PageInts.FindRef("AccFor")!=int32(GetTypeHash(LauncherEditId)))
        {
            PageInts.Add("AccFor",int32(GetTypeHash(LauncherEditId)));PageInts.Add("AccRemove",0);
            PageText.Add("AccUser",A?A->Username:FString());PageText.Add("AccPass",A?A->Password:FString());PageText.Add("AccAlias",A?A->Alias:FString());
        }
        auto Save=[this,L]()
        {
            L->Profile.SelectedAccountId=LauncherEditId;
            L->AccountBox->SetText(FText::FromString(PageText.FindRef("AccUser")));
            L->PasswordBox->SetText(FText::FromString(PageText.FindRef("AccPass")));
            L->AccountAliasBox->SetText(FText::FromString(PageText.FindRef("AccAlias")));
            if(L->StoreAccount()){L->SetStatus(TEXT("Account saved securely on this device."));PageText.Remove("AccUser");Back();}
            else BuildPanel();
        };
        Body->AddSlot().AutoHeight()[Labelled(TEXT("Username"),K::TextField(PageText.FindRef("AccUser"),TEXT("Account name on the server"),[this](const FString& V){PageText.Add("AccUser",V);}))];
        Body->AddSlot().AutoHeight()[Labelled(TEXT("Password"),K::TextField(PageText.FindRef("AccPass"),TEXT("Password"),[this](const FString& V){PageText.Add("AccPass",V);},Save,true))];
        Body->AddSlot().AutoHeight()[Labelled(TEXT("Alias (optional)"),K::TextField(PageText.FindRef("AccAlias"),TEXT("A name for this entry, e.g. Main or Mule"),[this](const FString& V){PageText.Add("AccAlias",V);},Save))];
#if PLATFORM_MAC
        Body->AddSlot().AutoHeight()[Note(TEXT("The password is stored in your macOS Keychain, never in plain text."))];
#elif PLATFORM_IOS
        Body->AddSlot().AutoHeight()[Note(TEXT("The password is stored in the iOS Keychain, never in plain text."))];
#else
        Body->AddSlot().AutoHeight()[Note(TEXT("Saved on this device only."))];
#endif
        if(!Status.IsEmpty() && Status!=LauncherStatusShown)Body->AddSlot().AutoHeight()[Note(Status)];
        Body->AddSlot().AutoHeight().Padding(0,8,0,4)[K::Button(A?TEXT("Save"):TEXT("Add account"),Save,K::EButton::Primary,true,56)];
        if(A)
        {
            const bool Confirm=PageInts.FindRef("AccRemove")!=0;
            Body->AddSlot().AutoHeight().Padding(0,4)[K::Button(Confirm?TEXT("Remove from this device — click again"):TEXT("Remove account"),[this,L,Confirm]()
            {
                if(!Confirm){PageInts.Add("AccRemove",1);BuildPanel();return;}
                L->Profile.Accounts.RemoveAll([&](const FACELoginAccount& E){return E.Id==LauncherEditId;});
                L->bLoginEntriesDirty=true;L->SelectServer(L->Profile.SelectedServerId);L->SaveLoginEntries();
                L->SetStatus(TEXT("Removed from this device."));PageText.Remove("AccUser");Back();
            },K::EButton::Destructive,true,52)];
        }
        return Body;
    }

    // ------------------------------------------------ Worlds: saved servers
    if(Page=="Worlds")
    {
        Subtitle=FString::Printf(TEXT("%d saved"),Profile.Servers.Num());
        TArray<TSharedRef<SWidget>> Rows;
        for(const auto& S:Profile.Servers)
        {
            K::FRow R;R.Title=S.Name;R.Subtitle=FString::Printf(TEXT("%s · %s:%d"),S.bGDLE?TEXT("GDLE"):TEXT("ACE"),*S.Host,S.Port);
            R.bSelected=S.Id==Profile.SelectedServerId;
            if(R.bSelected)R.Accessory=K::Text(TEXT("✓"),K::Font::Headline(),K::Color::Accent());
            const FString Id=S.Id;
            R.OnTap=[this,L,Id](){L->SelectServer(Id);L->bLoginEntriesDirty=true;L->SaveLoginEntries();Back();};
            R.OnLongPress=[this,Id](){LauncherEditId=Id;OpenPanel("World");};
            Rows.Add(K::Row(R));
        }
        if(Rows.IsEmpty())Body->AddSlot().AutoHeight()[Note(TEXT("No saved worlds yet. Add your own server, or pick one from the public list."))];
        else Body->AddSlot().AutoHeight()[K::Section(TEXT("Your worlds"),Rows,TEXT("Long-press a world to edit or remove it."))];
        TArray<TSharedRef<SWidget>> Add;
        {K::FRow R;R.Title=TEXT("Add a world…");R.TitleColor=K::Color::Accent();R.OnTap=[this](){LauncherEditId.Reset();OpenPanel("World");};Add.Add(K::Row(R));}
        {K::FRow R;R.Title=TEXT("Browse public worlds");R.bChevron=true;R.OnTap=[this](){OpenPanel("Directory");};Add.Add(K::Row(R));}
        Body->AddSlot().AutoHeight()[K::Section(FString(),Add)];
        return Body;
    }

    // ------------------------------------------------ World: add or edit a server
    if(Page=="World")
    {
        const FACELoginServer* S=LauncherEditId.IsEmpty()?nullptr:Profile.Servers.FindByPredicate([&](const FACELoginServer& E){return E.Id==LauncherEditId;});
        Subtitle=S?S->Name:TEXT("New world");
        if(!PageText.Contains("SrvName") || PageInts.FindRef("SrvFor")!=int32(GetTypeHash(LauncherEditId)))
        {
            PageInts.Add("SrvFor",int32(GetTypeHash(LauncherEditId)));PageInts.Add("SrvRemove",0);PageInts.Add("SrvGDLE",S && S->bGDLE?1:0);
            PageText.Add("SrvName",S?S->Name:FString());PageText.Add("SrvHost",S?S->Host:FString());PageText.Add("SrvPort",S?FString::FromInt(S->Port):TEXT("9000"));
            PageText.Add("SrvDesc",S?S->Description:FString());PageText.Add("SrvWeb",S?S->Website:FString());PageText.Add("SrvDiscord",S?S->Discord:FString());
        }
        auto Save=[this,L,S]()
        {
            L->EditingServerId=LauncherEditId;L->bEditingGDLE=PageInts.FindRef("SrvGDLE")!=0;L->EditingTint=S?S->Tint:-1;
            L->NameBox->SetText(FText::FromString(PageText.FindRef("SrvName")));L->HostBox->SetText(FText::FromString(PageText.FindRef("SrvHost")));
            L->PortBox->SetText(FText::FromString(PageText.FindRef("SrvPort")));L->DescriptionBox->SetText(FText::FromString(PageText.FindRef("SrvDesc")));
            L->WebsiteBox->SetText(FText::FromString(PageText.FindRef("SrvWeb")));L->DiscordBox->SetText(FText::FromString(PageText.FindRef("SrvDiscord")));
            const int32 Before=L->Profile.Servers.Num();const FString PrevSelected=L->Profile.SelectedServerId;
            L->RunAction(TEXT("saveserver"));
            const bool Saved=L->Profile.Servers.Num()!=Before || L->Profile.SelectedServerId!=PrevSelected || (!LauncherEditId.IsEmpty() && L->Profile.SelectedServerId==LauncherEditId && L->StatusText && L->StatusText->GetText().ToString()==TEXT("Server saved."));
            if(Saved){L->SaveLoginEntries();PageText.Remove("SrvName");OpenPanel("Launcher");}
            else BuildPanel();
        };
        Body->AddSlot().AutoHeight()[Labelled(TEXT("Name"),K::TextField(PageText.FindRef("SrvName"),TEXT("What you call this world"),[this](const FString& V){PageText.Add("SrvName",V);}))];
        Body->AddSlot().AutoHeight()[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(3).Padding(0,0,10,0)[Labelled(TEXT("Address"),K::TextField(PageText.FindRef("SrvHost"),TEXT("192.168.1.10 or play.example.com"),[this](const FString& V){PageText.Add("SrvHost",V);}))]
            +SHorizontalBox::Slot().FillWidth(1)[Labelled(TEXT("Port"),K::TextField(PageText.FindRef("SrvPort"),TEXT("9000"),[this](const FString& V){PageText.Add("SrvPort",V);},Save))]];
        Body->AddSlot().AutoHeight()[Labelled(TEXT("Server type"),K::Segmented({TEXT("ACE"),TEXT("GDLE")},PageInts.FindRef("SrvGDLE"),[this](int32 I){PageInts.Add("SrvGDLE",I);BuildPanel();}))];
        Body->AddSlot().AutoHeight()[Labelled(TEXT("Description (optional)"),K::TextField(PageText.FindRef("SrvDesc"),TEXT("Shown under the world name"),[this](const FString& V){PageText.Add("SrvDesc",V);}))];
        Body->AddSlot().AutoHeight()[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,10,0)[Labelled(TEXT("Website"),K::TextField(PageText.FindRef("SrvWeb"),TEXT("https://"),[this](const FString& V){PageText.Add("SrvWeb",V);}))]
            +SHorizontalBox::Slot().FillWidth(1)[Labelled(TEXT("Discord"),K::TextField(PageText.FindRef("SrvDiscord"),TEXT("https://discord.gg/…"),[this](const FString& V){PageText.Add("SrvDiscord",V);}))]];
        if(!Status.IsEmpty())Body->AddSlot().AutoHeight()[Note(Status)];
        Body->AddSlot().AutoHeight().Padding(0,8,0,4)[K::Button(S?TEXT("Save"):TEXT("Add world"),Save,K::EButton::Primary,true,56)];
        if(S)
        {
            const bool Confirm=PageInts.FindRef("SrvRemove")!=0;
            Body->AddSlot().AutoHeight().Padding(0,4)[K::Button(Confirm?TEXT("Remove this world — click again"):TEXT("Remove world"),[this,L,Confirm]()
            {
                if(!Confirm){PageInts.Add("SrvRemove",1);BuildPanel();return;}
                L->Profile.RemoveServer(LauncherEditId);L->bLoginEntriesDirty=true;L->SelectServer(L->Profile.SelectedServerId);L->SaveLoginEntries();
                L->SetStatus(TEXT("Removed from this device."));PageText.Remove("SrvName");Back();
            },K::EButton::Destructive,true,52)];
        }
        return Body;
    }

    // ------------------------------------------------ Directory: public worlds
    if(Page=="Directory")
    {
        if(L->Directory.IsEmpty() && !L->bRefreshingDirectory && !PageInts.Contains("DirFetched")){PageInts.Add("DirFetched",1);L->FetchDirectory();}
        Subtitle=L->bRefreshingDirectory?TEXT("Loading the public list…"):FString::Printf(TEXT("%d worlds"),L->Directory.Num());
        Accessory=K::Button(TEXT("Refresh"),[this,L](){L->FetchDirectory();BuildPanel();},K::EButton::Plain,true,44);
        const FString Query=PageText.FindRef("DirSearch");
        Body->AddSlot().AutoHeight().Padding(0,0,0,8)[K::TextField(Query,TEXT("Search worlds"),[this](const FString& V){PageText.Add("DirSearch",V);},[this](){BuildPanel();})];
        TArray<TSharedRef<SWidget>> Rows;
        for(const auto& S:L->Directory)
        {
            if(!Query.IsEmpty() && !S.Name.Contains(Query) && !S.Description.Contains(Query) && !S.Host.Contains(Query))continue;
            if(Rows.Num()>=150)break;
            const bool Saved=Profile.Servers.ContainsByPredicate([&](const FACELoginServer& E){return E.Host.Equals(S.Host,ESearchCase::IgnoreCase) && E.Port==S.Port;});
            K::FRow R;R.Title=S.Name;R.Subtitle=FString::Printf(TEXT("%s · %s"),S.bGDLE?TEXT("GDLE"):TEXT("ACE"),*S.Description.Left(90).Replace(TEXT("\n"),TEXT(" ")));
            R.Trailing=Saved?TEXT("Saved"):FString();
            const FString Id=S.Id;
            R.OnTap=[this,L,Id](){L->BrowserServerId=Id;L->RunAction(TEXT("import"));L->SaveLoginEntries();OpenPanel("Launcher");};
            Rows.Add(K::Row(R));
        }
        if(Rows.IsEmpty())Body->AddSlot().AutoHeight()[Note(L->bRefreshingDirectory?TEXT("Loading…"):Status.IsEmpty()?TEXT("No worlds match."):Status)];
        else Body->AddSlot().AutoHeight()[K::Section(TEXT("Public worlds"),Rows,TEXT("From the community server list. Choosing one saves it and makes it your world."))];
        return Body;
    }

    // ------------------------------------------------ Game files (DAT)
    if(Page=="Game files")
    {
        Subtitle=FilesReady?TEXT("Ready to play"):TEXT("Required files missing");
        const FString Folder=PageText.Contains("DatDir")?PageText.FindRef("DatDir"):DatDir;
        TArray<TSharedRef<SWidget>> Rows;
        for(const TCHAR* File:{TEXT("client_portal.dat"),TEXT("client_cell_1.dat"),TEXT("client_highres.dat")})
        {
            const bool Found=HasFile(Folder,File),Optional=FCString::Strcmp(File,TEXT("client_highres.dat"))==0;
            K::FRow R;R.Title=File;R.Trailing=Found?TEXT("Found"):Optional?TEXT("Optional"):TEXT("Missing");
            R.TrailingColor=Found?K::Color::Success():Optional?K::Color::Tertiary():K::Color::Warning();
            Rows.Add(K::Row(R));
        }
        Body->AddSlot().AutoHeight()[K::Section(TEXT("Retail DAT files"),Rows,TEXT("Portal and cell files are required. High-resolution textures are used when present."))];
#if PLATFORM_IOS
        Body->AddSlot().AutoHeight()[Note(TEXT("Copy the files from your Mac with Unreal/Build/iOS/install_dats.sh (phone connected by cable), or drag them into AC:Unreal in Finder → your iPhone → Files. Then reopen the app."))];
#else
        Body->AddSlot().AutoHeight()[Labelled(TEXT("Folder"),K::TextField(Folder,PLATFORM_MAC?TEXT("/Users/you/Games/Asheron's Call"):TEXT("Folder with the DAT files"),
            [this](const FString& V){PageText.Add("DatDir",V);},[this](){BuildPanel();}))];
        Body->AddSlot().AutoHeight().Padding(0,8,0,4)[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,6,0)[K::Button(TEXT("Use the app folder"),[this,L]()
            {
#if PLATFORM_ANDROID || PLATFORM_LINUX || PLATFORM_MAC || PLATFORM_IOS
                PageText.Add("DatDir",FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("DAT")));
#else
                PageText.Add("DatDir",TEXT("C:/Turbine/Asheron's Call"));
#endif
                BuildPanel();
            },K::EButton::Secondary,true,52)]
            +SHorizontalBox::Slot().FillWidth(1).Padding(6,0,0,0)[K::Button(TEXT("Use this folder"),[this,L,Folder]()
            {L->DatBox->SetText(FText::FromString(Folder));L->RunAction(TEXT("savedat"));L->SaveLoginEntries();PageText.Remove("DatDir");BuildPanel();},K::EButton::Primary,true,52)]];
        if(!Status.IsEmpty())Body->AddSlot().AutoHeight()[Note(Status)];
#endif
        return Body;
    }

    // ------------------------------------------------ Updates (desktop installers)
    if(Page=="Updates")
    {
        auto* U=L->Updater.Get();
        Subtitle=TEXT("AC:Unreal ")+ACEClientBuild::DisplayVersion();
        if(!U){Body->AddSlot().AutoHeight()[Note(TEXT("Updates are not available in this build."))];return Body;}
        Body->AddSlot().AutoHeight()[Note(U->Message)];
        TArray<TSharedRef<SWidget>> Rows;
        {
            K::FRow R;R.Title=TEXT("Check automatically");R.Subtitle=TEXT("When the launcher opens");
            R.Accessory=K::Switch(L->Profile.bAutoUpdate,[this,L,U](){L->Profile.bAutoUpdate=!L->Profile.bAutoUpdate;U->SetAutoUpdateEnabled(L->Profile.bAutoUpdate);L->bLoginEntriesDirty=true;L->SaveLoginEntries();BuildPanel();});
            Rows.Add(K::Row(R));
        }
        Body->AddSlot().AutoHeight()[K::Section(FString(),Rows)];
        Body->AddSlot().AutoHeight().Padding(0,6)[K::Button(TEXT("Check now"),[this,L](){L->RunAction(TEXT("checkupdate"));BuildPanel();},K::EButton::Primary,!U->IsBusy(),56)];
        if(U->State==EACEUpdateState::Available && !PLATFORM_MAC)Body->AddSlot().AutoHeight().Padding(0,4)[K::Button(TEXT("Download"),[this,L](){L->RunAction(TEXT("downloadupdate"));BuildPanel();},K::EButton::Secondary,true,52)];
        Body->AddSlot().AutoHeight().Padding(0,4)[K::Button(TEXT("Release notes"),[L](){L->RunAction(TEXT("updatenotes"));},K::EButton::Plain,true,48)];
        return Body;
    }
    return nullptr;
}

void UACEMobileWidget::ShowLauncherScreen(const FString& Title,const FString& Subtitle,TSharedRef<SWidget> Body,TSharedPtr<SWidget> Accessory)
{
    if(!PanelHost || !RootFrame)return;
    const bool Desktop=ACEMobile::IsDesktopUI();
    const FVector2D Screen=RootFrame->GetTickSpaceGeometry().GetLocalSize();
    const FMargin InsetPx=Desktop?FMargin(0):ACEMobileSafeArea::InsetsPixels();
    const float SafeH=float(Screen.Y-InsetPx.Top-InsetPx.Bottom);
    const float Scale=ViewSize.Y>1 && SafeH>1?SafeH/float(ViewSize.Y):1.f;
    const FVector2D View=Screen.Y>1?Screen/Scale:FVector2D(ViewSize);
    const FMargin Inset(InsetPx.Left/Scale,InsetPx.Top/Scale,InsetPx.Right/Scale,InsetPx.Bottom/Scale);
    PanelBuiltSize=ViewSize;PanelBuiltScreen=Screen;SheetSlide.Reset();
    auto* L=Lobby();
    auto* Dat=GetGameInstance()->GetSubsystem<UACEDatSubsystem>();
    const FACELobbyArt* Art=Dat && Dat->IsDatReady()?ACELobbyArt::Load(Dat):nullptr;
    const FACELoginServer* World=L?L->Profile.SelectedServer():nullptr;
    const int32 Tint=World && World->Tint>=0?World->Tint:0;
    const bool Home=Panel=="Launcher";
    auto Overlay=SNew(SOverlay);
    // Backdrop: the retail launcher painting (tinted for the world) under a deep ink veil.
    Overlay->AddSlot()[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(FColor(0x0B,0x10,0x1E)))];
    if(Art)
    {
        if(const FSlateBrush* Back=ACELobbyArt::TintedBackground(Tint))Overlay->AddSlot()[SNew(SScaleBox).Stretch(EStretch::ScaleToFill)[SNew(SImage).Image(Back)]];
        Overlay->AddSlot()[SNew(SImage).Image(&Art->Vignette)];
    }
    Overlay->AddSlot()[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.02f,0.03f,0.05f,Home?.45f:.62f))];
    // Navigation as words in small capitals (hidden while connecting: nothing to change mid-login).
    const bool Connecting=L && L->IsConnectScreenVisible();
    auto Nav=SNew(SHorizontalBox);
    Nav->SetVisibility(Connecting?EVisibility::Hidden:EVisibility::Visible);
    auto Link=[&](const FString& Label,TFunction<void()> Run)
    {Nav->AddSlot().AutoWidth().Padding(0,0,Desktop?36.f:22.f,0)[K::Pressable(SNew(SBox).MinDesiredHeight(Desktop?44.f:60.f).VAlign(VAlign_Center)[K::CapsText(Label,K::Color::Accent(),11)],MoveTemp(Run),nullptr,0,false)];};
    Link(TEXT("Worlds"),[this](){OpenPanel("Launcher");OpenPanel("Worlds");});
    Link(TEXT("Game files"),[this](){OpenPanel("Launcher");OpenPanel("Game files");});
#if !PLATFORM_IOS && !PLATFORM_ANDROID
    if(L && L->Updater)Link(TEXT("Updates"),[this](){OpenPanel("Launcher");OpenPanel("Updates");});
    if(auto* Host=GetGameInstance()->GetSubsystem<UACEPluginSubsystem>())if(!Host->Plugins.IsEmpty())Link(TEXT("Plugins"),[this](){OpenPanel("Launcher");OpenPanel("Plugins");});
    if(L)Link(TEXT("Quit"),[L](){L->RunAction(TEXT("quit"));});
#endif
    // The world line: a gold diamond, name, type and address, and Change. On the iPhone the
    // address and Change take a second line, so the column stays narrow.
    auto Change=Connecting?SNullWidget::NullWidget:K::Pressable(SNew(SBox).MinDesiredHeight(Desktop?40.f:60.f).VAlign(VAlign_Center)[K::CapsText(TEXT("Change"),K::Color::Accent(),11)],[this](){OpenPanel("Launcher");OpenPanel("Worlds");},nullptr,0,false);
    const FString WorldName=World?FString::Printf(TEXT("%s · %s"),*World->Name,World->bGDLE?TEXT("GDLE"):TEXT("ACE")):FString(TEXT("No world chosen"));
    TSharedRef<SWidget> WorldLine=SNullWidget::NullWidget;
    if(Desktop)WorldLine=SNew(SHorizontalBox)
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,10,0)[K::Diamond(6,World?K::Color::Gold():K::Color::Tertiary())]
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[K::CapsText(World?WorldName+TEXT(" · ")+World->Host:WorldName,K::Color::Secondary(),11)]
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16,0,0,0)[Change];
    else WorldLine=SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,10,0)[K::Diamond(6,World?K::Color::Gold():K::Color::Tertiary())]
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[K::CapsText(WorldName,K::Color::Secondary(),11)]]
        +SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16,0,16,0)[World?K::CapsText(World->Host,K::Color::Tertiary(),10):SNullWidget::NullWidget]
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Change]];
    // The wordmark: serif, two lines, over a gold ornament.
    const float Mark=Desktop?(Home?118.f:76.f):(Home?54.f:34.f);
    auto Wordmark=SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("Asheron\u2019s\nCall"))).Font(K::Font::Serif(1,Mark)).ColorAndOpacity(K::Color::Label()).LineHeightPercentage(.86f)]
        +SVerticalBox::Slot().AutoHeight().Padding(0,Desktop?24.f:12.f,0,0)[K::Ornament(Desktop?240.f:150.f)];
    const float Margin=Desktop?96.f:12.f;
    if(Desktop)
    {
        Overlay->AddSlot().VAlign(VAlign_Top).Padding(Margin,40,Margin,0)[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[K::CapsText(TEXT("AC:Unreal · ")+ACEClientBuild::DisplayVersion(),K::Color::Tertiary(),11)]
            +SHorizontalBox::Slot().AutoWidth()[Nav]];
        if(Home)
        {
            Overlay->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(Margin+24,80,0,40)[SNew(SBox).WidthOverride(FMath::Min(1100.f,float(View.X)-2*Margin))[SNew(SVerticalBox)
                +SVerticalBox::Slot().AutoHeight()[WorldLine]
                +SVerticalBox::Slot().AutoHeight().Padding(0,18,0,0)[Wordmark]
                +SVerticalBox::Slot().AutoHeight().Padding(0,52,0,0)[Body]]];
            Overlay->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(0,0,Margin,56)[SNew(SBox).WidthOverride(520)[SNew(SVerticalBox)
                +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[K::CapsText(TEXT("Your characters live on the server"),K::Color::Tertiary(),11)]
                +SVerticalBox::Slot().AutoHeight().Padding(0,8,0,0)[SNew(STextBlock).Text(FText::FromString(TEXT("The same character plays on the iPhone and the Mac. Pick up where you left off.")))
                    .Font(K::Font::Italic(21)).ColorAndOpacity(K::Color::Secondary()).AutoWrapText(true).Justification(ETextJustify::Right)]]];
        }
    }
    // Pages other than Play (and the iPhone's Play): the wordmark on the left, the page on the right.
    if(!Desktop || !Home)
    {
        auto Head=SNew(SVerticalBox);
        if(PanelStack.Num()>1)
        {
            FString Prev=PanelStack[PanelStack.Num()-2].ToString();if(Prev==TEXT("Launcher"))Prev=TEXT("Play");
            Head->AddSlot().AutoHeight().Padding(0,0,0,4)[K::Pressable(SNew(SBox).MinDesiredHeight(44).VAlign(VAlign_Center)[SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,6,3)[K::Text(TEXT("\u2039"),K::Font::Serif(1,28),K::Color::Accent())]
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[K::CapsText(Prev,K::Color::Accent(),11)]],[this](){Back();},nullptr,0,false)];
        }
        if(!Home || Desktop)
        {
            auto TitleRow=SNew(SHorizontalBox)+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Bottom)[K::Text(Title,K::Font::Serif(1,Desktop?52.f:30.f),K::Color::Label())];
            if(Accessory)TitleRow->AddSlot().AutoWidth().VAlign(VAlign_Center)[Accessory.ToSharedRef()];
            Head->AddSlot().AutoHeight()[TitleRow];
            if(!Subtitle.IsEmpty())Head->AddSlot().AutoHeight().Padding(0,2,0,0)[K::Text(Subtitle,K::Font::Italic(Desktop?20.f:16.f),K::Color::Secondary())];
        }
        const int32 Motion=PendingSheetMotion;PendingSheetMotion=0;
        const float KeepOffset=Motion==0 && SheetScrollPage==Panel && SheetScroll.IsValid()?SheetScroll.Pin()->GetScrollOffset():0.f;
        TSharedPtr<SScrollBox> Scroll=SNew(SScrollBox).Style(&K::FadeScrollStyle()).ScrollBarThickness(FVector2D(3,3))+SScrollBox::Slot().Padding(0,0,10,24)[Body];
        if(KeepOffset>0)Scroll->SetScrollOffset(KeepOffset);
        SheetScroll=Scroll;SheetScrollPage=Panel;
        const float ColumnW=Desktop?FMath::Min(780.f,float(View.X)*.48f):FMath::Min(560.f,float(View.X)-Inset.Left-Inset.Right-2*Margin-300.f);
        auto Column=SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,Desktop?18.f:8.f)[Head]
            +SVerticalBox::Slot().FillHeight(1)[Scroll.ToSharedRef()];
        auto Brand=SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight()[WorldLine]
            +SVerticalBox::Slot().AutoHeight().Padding(0,Desktop?18.f:6.f,0,0)[Wordmark];
        if(!Desktop)Brand->AddSlot().AutoHeight().Padding(0,10,0,0)[Nav];
        Overlay->AddSlot().Padding(Inset.Left+Margin+(Desktop?24.f:12.f),Inset.Top+(Desktop?130.f:18.f),Inset.Right+Margin,Inset.Bottom+(Desktop?60.f:12.f))[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Brand]
            +SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(ColumnW)[Column]]];
    }
    PanelCloseAt=0;
    PanelHost->SetContent(SNew(SDPIScaler).DPIScale(Scale)[Overlay]);
    PanelHost->SetVisibility(EVisibility::Visible);
}
