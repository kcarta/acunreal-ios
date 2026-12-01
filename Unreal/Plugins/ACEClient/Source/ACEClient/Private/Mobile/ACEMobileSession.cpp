// iPhone touch HUD: reconnect after the app was in the background (Phase 8).
// iOS suspends the app (no packets) and may drop the UDP session; when the player
// returns, log in again with the same credentials and re-enter the same character.
#include "Mobile/ACEMobileWidget.h"
#include "ACEPlayerController.h"
#include "ACEClientSubsystem.h"
#include "ACESession.h"

namespace
{
constexpr int32 MaxResumeAttempts=6;
// Only reconnect by itself after a short absence. ACE signs out the other session when the
// same account logs in again, so after a longer break the player may be on the Mac now:
// the phone must not quietly take the character back. Logging in again stays one tap.
constexpr double ResumeWindowSeconds=300;
}

void UACEMobileWidget::OnEnterBackground()
{
    if(!Client || !Client->GetSession() || Client->GetSessionState()!=EACESessionState::InWorld)return;
    FACEWorldObject Me;
    if(!Client->GetWorldObject(Client->GetPlayerGuid(),Me) || Me.Name.IsEmpty())return;
    ResumeCreds=Client->GetSession()->GetCredentials();
    ResumeCharacter=Me.Name;
    bResumeWanted=!ResumeCreds.Account.IsEmpty();
    ResumeStage=0;ResumeAttempts=0;BackgroundAt=FPlatformTime::Seconds();
}
void UACEMobileWidget::OnEnterForeground()
{
    if(!bResumeWanted)return;
    // Give the old session a moment: after a short switch it is usually still alive.
    ForegroundAt=FPlatformTime::Seconds();
    ResumeStage=1;ResumeAt=ForegroundAt+3;ResumeStatus.Reset();
    // After a long absence only check; a dead session goes back to the lobby (stage 1).
    if(ForegroundAt-BackgroundAt>ResumeWindowSeconds)ResumeAttempts=MaxResumeAttempts;
}
void UACEMobileWidget::RetryResume(const TCHAR* Why)
{
    if(!Client || !Client->GetSession())return;
    Client->GetSession()->Disconnect();
    if(ResumeAttempts>=MaxResumeAttempts)
    {
        ResumeStage=0;bResumeWanted=false;
        ResumeStatus=FString::Printf(TEXT("Could not reconnect (%s). Log in again from the lobby."),Why);
        LocalLine(ResumeStatus);
        return;
    }
    // ACE may still hold the old session for a while; wait before the next try.
    ResumeStage=2;ResumeAt=FPlatformTime::Seconds()+(ResumeAttempts==0?1:8);
    ResumeStatus=FString::Printf(TEXT("Reconnecting as %s... (%s)"),*ResumeCharacter,Why);
}
void UACEMobileWidget::UpdateResume()
{
    if(ResumeStage==0 || !Client || !Client->GetSession())return;
    const double Now=FPlatformTime::Seconds();
    const auto State=Client->GetSessionState();
    switch(ResumeStage)
    {
    case 1:
        if(Now<ResumeAt)return;
        // Healthy: still in the world and the server has talked to us since we came back.
        if(State==EACESessionState::InWorld && Client->GetSession()->GetLastServerPacketAt()>ForegroundAt)
        {ResumeStage=0;bResumeWanted=false;return;}
        if(ResumeAttempts>=MaxResumeAttempts)
        {
            // Long absence: don't log in by itself (that would sign out a Mac playing this character).
            ResumeStage=0;bResumeWanted=false;Client->GetSession()->Disconnect();
            ResumeStatus=TEXT("You were away for a while. Log in again to continue; that signs out any other device playing on this account.");
            LocalLine(ResumeStatus);
            return;
        }
        LocalLine(TEXT("The connection was lost while the app was in the background. Reconnecting..."));
        RetryResume(TEXT("connection lost"));
        return;
    case 2:
        if(Now<ResumeAt)return;
        ++ResumeAttempts;
        ResumeStatus=FString::Printf(TEXT("Reconnecting as %s... (attempt %d of %d)"),*ResumeCharacter,ResumeAttempts,MaxResumeAttempts);
        if(!Client->Login(ResumeCreds.Host,ResumeCreds.Port,ResumeCreds.Account,ResumeCreds.Password,ResumeCreds.bGDLE)){RetryResume(TEXT("login could not start"));return;}
        ResumeStage=3;ResumeAt=Now+15;
        return;
    case 3:
        if(State==EACESessionState::CharacterSelect)
        {
            if(!Client->EnterWorldByName(ResumeCharacter)){RetryResume(TEXT("character not found"));return;}
            ResumeStage=4;ResumeAt=Now+25;return;
        }
        if(State==EACESessionState::Failed || Now>ResumeAt)RetryResume(State==EACESessionState::Failed?TEXT("login refused, the server may still hold the old session"):TEXT("no answer"));
        return;
    case 4:
        if(State==EACESessionState::InWorld){ResumeStage=0;bResumeWanted=false;ResumeStatus.Reset();LocalLine(TEXT("Reconnected."));return;}
        if(State==EACESessionState::Failed || State==EACESessionState::Disconnected || Now>ResumeAt)RetryResume(TEXT("entering the world failed"));
        return;
    default:
        ResumeStage=0;
    }
}
