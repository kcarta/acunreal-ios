// Mac preview harness for the touch HUD (development builds only).
// Lets the HUD be checked on the Mac at iPhone size without a phone:
//   -ACEMobile -ACEMockSafeArea=L,T,R,B -ACEAutoLogin=host:port:account:password
//   [-ACEAutoCharacter=Name] [-ACEPreviewPanel=Menu] [-ACEPreviewShot=/abs/file.png]
//   [-ACEPreviewDelay=8] [-ACEPreviewQuit]
// Panel names use _ for spaces. "Log" opens the text log, "Combat" enters war mode.
// If the account has no character, one is created. Driver: Unreal/Build/iOS/preview_mac.sh.
#include "Mobile/ACEMobileWidget.h"
#include "ACEPlayerController.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACESession.h"
#include "ACECharacterCreation.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UnrealClient.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/PlatformMisc.h"
#include "ACELoginWidget.h"

void UACEMobileWidget::UpdatePreview()
{
#if !UE_BUILD_SHIPPING
    struct FArgs {bool Parsed=false;FString Host,Account,Password,Character,Panel,Shot;int32 Port=9000,Step=0;float Delay=8;bool Quit=false,Seed=false;};
    static FArgs A;
    if(!A.Parsed)
    {
        A.Parsed=true;
        const TCHAR* Cmd=FCommandLine::Get();FString Login;
        if(FParse::Value(Cmd,TEXT("ACEAutoLogin="),Login))
        {
            TArray<FString> P;Login.ParseIntoArray(P,TEXT(":"));
            if(P.Num()==4){A.Host=P[0];A.Port=FCString::Atoi(*P[1]);A.Account=P[2];A.Password=P[3];}
        }
        FParse::Value(Cmd,TEXT("ACEAutoCharacter="),A.Character);
        FParse::Value(Cmd,TEXT("ACEPreviewPanel="),A.Panel);A.Panel.ReplaceCharInline(TEXT('_'),TEXT(' '));
        FParse::Value(Cmd,TEXT("ACEPreviewShot="),A.Shot);
        FParse::Value(Cmd,TEXT("ACEPreviewDelay="),A.Delay);
        A.Quit=FParse::Param(Cmd,TEXT("ACEPreviewQuit"));
        FParse::Value(Cmd,TEXT("ACEPreviewStep="),A.Step);
        A.Seed=FParse::Param(Cmd,TEXT("ACEPreviewSeed"));
        PreviewAt=FPlatformTime::Seconds()+4; // let the DAT index and lobby settle
    }
    if(!Client || !Client->GetSession())return;
    const double Now=FPlatformTime::Seconds();
    // Launcher pages: no login. -ACEPreviewSeed adds a sample world and account (not saved).
    if(IsLauncherPage(FName(*A.Panel)) && PreviewStage<5)
    {
        auto* PreviewDat=GetGameInstance()->GetSubsystem<UACEDatSubsystem>();
        if(!WantsLauncher() || !PreviewDat || !PreviewDat->IsDatReady()){PreviewAt=FMath::Max(PreviewAt,Now+2);return;}
        if(Now<PreviewAt)return;
        if(auto* L=Lobby();L && A.Seed && !PageInts.Contains("PreviewSeeded"))
        {
            PageInts.Add("PreviewSeeded",1);
            FACELoginServer S;S.Id=TEXT("preview-world");S.Name=TEXT("sideways");S.Host=TEXT("192.168.1.232");S.Port=9000;S.Description=TEXT("Home server on the LAN");
            FACELoginServer S2=S;S2.Id=TEXT("preview-world-2");S2.Name=TEXT("Coldeve");S2.Host=TEXT("play.coldeve.ac");S2.Description=TEXT("Public ACE server");
            L->Profile.Servers={S,S2};
            FACELoginAccount Acc;Acc.Id=TEXT("preview-acc");Acc.Username=TEXT("kc");Acc.Password=TEXT("x");Acc.LastUsed=FDateTime::UtcNow().ToUnixTimestamp()-3600*3;
            FACELoginAccount Mule;Mule.Id=TEXT("preview-mule");Mule.Username=TEXT("kc2");Mule.Alias=TEXT("Mule");Mule.Password=TEXT("x");
            L->Profile.Accounts={Acc,Mule};L->Profile.SelectedAccountId=Acc.Id;L->SelectServer(S.Id);L->bLoginEntriesDirty=false;
            UE_LOG(LogTemp,Display,TEXT("ACEPreview: seeded %d worlds, %d accounts"),L->Profile.Servers.Num(),L->Profile.Accounts.Num());
            BuildPanel();
        }
        if(A.Panel!=TEXT("Launcher")){OpenPanel("Launcher");if(A.Panel==TEXT("World") || A.Panel==TEXT("Account"))LauncherEditId=A.Panel==TEXT("World")?TEXT("preview-world"):TEXT("preview-acc");OpenPanel(FName(*A.Panel));}
        PreviewStage=5;PreviewAt=Now+3;return;
    }
    if(A.Account.IsEmpty())return;
    const auto State=Client->GetSessionState();
    switch(PreviewStage)
    {
    case 0:
        if(Now<PreviewAt || State!=EACESessionState::Disconnected)return;
        UE_LOG(LogTemp,Display,TEXT("ACEPreview: logging in as %s"),*A.Account);
        if(Client->Login(A.Host,A.Port,A.Account,A.Password))PreviewStage=1;
        return;
    case 1:
    {
        if(State!=EACESessionState::CharacterSelect)return;
        const auto& Roster=Client->GetCharacters();
        if(Roster.IsEmpty())
        {
            // A fresh preview account: create a character once.
            auto* Dat=GetGameInstance()->GetSubsystem<UACEDatSubsystem>();
            FACECharacterCreation Model;FString Error;
            if(!Dat || !Dat->GetPortalDat() || !Model.Load(*Dat->GetPortalDat(),Error)){UE_LOG(LogTemp,Error,TEXT("ACEPreview: cannot create a character (%s)"),*Error);PreviewStage=9;return;}
            Model.LoadStrings(Dat->GetDatDirectory());Model.RandomizeCharacter();Model.Selection.Slot=0;
            Model.Selection.Name=TEXT("Previewer");
            if(!Model.Validate(Error) || !Client->GetSession()->CreateCharacter(Model.Selection)){UE_LOG(LogTemp,Error,TEXT("ACEPreview: character creation failed (%s)"),*Error);PreviewStage=9;return;}
            PreviewStage=2;PreviewAt=Now+15;return;
        }
        // The character screen itself: stay here and take the screenshot.
        if(A.Panel==TEXT("Characters")){if(Panel!="Characters")OpenPanel("Characters");PreviewStage=5;PreviewAt=Now+2.5;return;}
        // Character creation at a step (-ACEPreviewStep=0..5).
        // -ACEPreviewPanel=Overcreate: create an over-allocated character (all attributes 100,
        // every skill specialized that can be), enter the world with it and show Character.
        if(A.Panel==TEXT("Overcreate") && !PageInts.Contains("OverDone"))
        {
            if(LastSession!=int32(State))return;
            PageInts.Add("OverDone",1);
            StartCharacterCreation();
            if(!Creation){UE_LOG(LogTemp,Error,TEXT("ACEPreview: no creation model"));PreviewStage=9;return;}
            Creation->bAllowOverallocation=true;
            for(int32 I=0;I<6;++I)Creation->SetAttribute(I,100);
            for(const auto& Skill:Creation->Skills)if(Skill.Value.Chargen && !Creation->SetSkill(Skill.Key,3))Creation->SetSkill(Skill.Key,2);
            const FString Letters=TEXT("abcdefghijklmnopqrstuvwxyz");FString Tail;uint32 Seed=uint32(FDateTime::UtcNow().GetTicks()/10000000);
            for(int32 I=0;I<5;++I){Tail.AppendChar(Letters[Seed%26]);Seed/=26;}
            Creation->Selection.Name=FACECharacterCreation::FormatName(TEXT("Overload ")+Tail);A.Character=Creation->Selection.Name;
            FString Error;
            UE_LOG(LogTemp,Display,TEXT("ACEPreview: over-allocating %s: attribute balance %d, skill balance %d"),*A.Character,Creation->AttributeCredits(),Creation->SkillCredits());
            if(!Creation->Validate(Error) || !Client->GetSession()->CreateCharacter(Creation->Selection)){UE_LOG(LogTemp,Error,TEXT("ACEPreview: create failed (%s)"),*Error);PreviewStage=9;return;}
            PreviewStage=2;PreviewAt=Now+20;return;
        }
        if(A.Panel==TEXT("Create character") && LastSession!=int32(State))return; // after the character list opens
        if(A.Panel==TEXT("Create character")){StartCharacterCreation();CreationTab=FMath::Clamp(A.Step,0,5);BuildPanel();PreviewStage=5;PreviewAt=Now+3.5;return;}
        bool Entered=false;
        if(!A.Character.IsEmpty())Entered=Client->EnterWorldByName(A.Character);
        if(!Entered)Entered=Client->EnterWorld(Roster[0].CharacterId);
        PreviewStage=Entered?3:9;
        return;
    }
    case 2:
        if(A.Panel==TEXT("Overcreate"))
        {
            if(!CreationMessage.IsEmpty()){UE_LOG(LogTemp,Error,TEXT("ACEPreview: server refused: %s"),*CreationMessage);PreviewStage=9;return;}
            for(const auto& C:Client->GetCharacters())if(C.Name==A.Character){UE_LOG(LogTemp,Display,TEXT("ACEPreview: server created %s"),*C.Name);PreviewStage=1;return;}
            if(Now>PreviewAt){UE_LOG(LogTemp,Error,TEXT("ACEPreview: no answer to the create request"));PreviewStage=9;}
            return;
        }
        if(!Client->GetCharacters().IsEmpty()){PreviewStage=1;return;}
        if(Now>PreviewAt){UE_LOG(LogTemp,Error,TEXT("ACEPreview: no character after creation"));PreviewStage=9;}
        return;
    case 3:
        if(State!=EACESessionState::InWorld)return;
        {
            // -ACEPreviewCommand=@telepoi_Holtburg: a chat command once in the world ('_' = space),
            // e.g. to stand somewhere else for a shot or a profile.
            FString Command;
            if(FParse::Value(FCommandLine::Get(),TEXT("ACEPreviewCommand="),Command)){Command.ReplaceCharInline(TEXT('_'),TEXT(' '));RunChatCommand(Command);}
        }
        PreviewStage=4;PreviewAt=Now+A.Delay;return;
    case 4:
        // Dismiss server popups (a new character gets a welcome message).
        if(Panel=="Confirmation"){ResolveConfirmation(true);PreviewAt=FMath::Max(PreviewAt,Now+1.5);return;}
        if(Now<PreviewAt)return;
        if(A.Panel==TEXT("Log"))SetLogOpen(true);
        else if(A.Panel==TEXT("Combat") && (PageInts.Contains("PreviewTarget") || Client->GetSelectedObject().Guid)){if(auto* B=PC?PC->GetActionDeckBinder():nullptr)if(B->CombatMode==1)B->ToggleCombatModeHotkey();}
        else if(A.Panel==TEXT("Target") && (PageInts.Contains("PreviewTarget") || Client->GetSelectedObject().Guid)){}
        else if(A.Panel==TEXT("Context") && (PageInts.Contains("PreviewTarget") || Client->GetSelectedObject().Guid))
        {
            // Mac: the target's context menu, as a right-click on the target bar would show it.
            const FSlateRect T=DesktopTargetRect();
            DesktopContext("Target",INDEX_NONE,FVector2D(T.GetCenter().X-60,T.Bottom+6));
            DesktopHoverName=FName(TEXT("Target#-1"));
        }
        else if(A.Panel==TEXT("Tooltip")){const FSlateRect R=DesktopToolRect(0);DesktopPointerMove(R.GetCenter());DesktopHoverSince=Now-2;}
        else if((A.Panel==TEXT("Inspect") || A.Panel==TEXT("Target") || A.Panel==TEXT("Context") || A.Panel==TEXT("Combat") || FParse::Param(FCommandLine::Get(),TEXT("ACEPreviewTarget")))
            && PC && !Client->GetSelectedObject().Guid && !PageInts.Contains("PreviewTarget"))
        {
            // Select something to inspect: the nearest NPC or creature (tried once).
            PageInts.Add("PreviewTarget",1);
            int32 Best=0;double BestD=1e12;FACEWorldObject Me;Client->GetWorldObject(Client->GetPlayerGuid(),Me);
            for(const auto& O:Client->GetWorldObjects())
                if(O.Guid!=Client->GetPlayerGuid() && (O.ItemType & ACEItemType::Creature) && O.bHasPosition && (O.Position.CellId>>16)==(Me.Position.CellId>>16))
                {const double D=FVector::DistSquared(O.Position.Location,Me.Position.Location);if(D<BestD){BestD=D;Best=O.Guid;}}
            if(Best)Client->SelectObject(Best);
            PreviewAt=Now+1.5;return;
        }
        else if(A.Panel==TEXT("Overcreate"))OpenPanel("Character");
        else if(!A.Panel.IsEmpty())
        {
            // "Inventory/Inspect" opens pages in turn, so the last one is pushed (back link shown).
            TArray<FString> Chain;A.Panel.ParseIntoArray(Chain,TEXT("/"));
            for(const FString& Page:Chain)OpenPanel(FName(*Page));
            // -ACEPreviewItem: Inventory with the first item in the main pack chosen (its card).
            if(A.Panel==TEXT("Inventory") && FParse::Param(FCommandLine::Get(),TEXT("ACEPreviewItem")))
            {
                const auto Items=Client->GetPackItems(Client->GetPlayerGuid());
                if(!Items.IsEmpty()){InvItem=Items[0].Guid;Client->SendIdentifyObject(InvItem);RefreshInventoryCard();}
            }
        }
        {
            // -ACEPreviewSettle=<seconds>: time for a page to finish loading (map terrain).
            float Settle=3.5f;FParse::Value(FCommandLine::Get(),TEXT("ACEPreviewSettle="),Settle);
            PreviewStage=5;PreviewAt=Now+Settle;return;
        }
    case 5:
        if(Now<PreviewAt)return;
        if(!A.Shot.IsEmpty()){FScreenshotRequest::RequestScreenshot(A.Shot,true,false);UE_LOG(LogTemp,Display,TEXT("ACEPreview: screenshot %s"),*A.Shot);}
        PreviewStage=6;PreviewAt=Now+3;return;
    case 6:
        if(Now<PreviewAt)return;
        PreviewStage=7;
        if(A.Quit){Client->Logout();FPlatformMisc::RequestExit(false);}
        return;
    default:
        return;
    }
#endif
}
