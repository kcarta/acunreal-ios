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

void UACEMobileWidget::UpdatePreview()
{
#if !UE_BUILD_SHIPPING
    struct FArgs {bool Parsed=false;FString Host,Account,Password,Character,Panel,Shot;int32 Port=9000;float Delay=8;bool Quit=false;};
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
        PreviewAt=FPlatformTime::Seconds()+4; // let the DAT index and lobby settle
    }
    if(A.Account.IsEmpty() || !Client || !Client->GetSession())return;
    const double Now=FPlatformTime::Seconds();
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
        bool Entered=false;
        if(!A.Character.IsEmpty())Entered=Client->EnterWorldByName(A.Character);
        if(!Entered)Entered=Client->EnterWorld(Roster[0].CharacterId);
        PreviewStage=Entered?3:9;
        return;
    }
    case 2:
        if(!Client->GetCharacters().IsEmpty()){PreviewStage=1;return;}
        if(Now>PreviewAt){UE_LOG(LogTemp,Error,TEXT("ACEPreview: no character after creation"));PreviewStage=9;}
        return;
    case 3:
        if(State!=EACESessionState::InWorld)return;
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
        else if((A.Panel==TEXT("Inspect") || A.Panel==TEXT("Target") || A.Panel==TEXT("Context") || A.Panel==TEXT("Combat")) && PC && !Client->GetSelectedObject().Guid && !PageInts.Contains("PreviewTarget"))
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
        else if(!A.Panel.IsEmpty())OpenPanel(FName(*A.Panel));
        PreviewStage=5;PreviewAt=Now+3.5;return;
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
