// iPhone touch HUD, Phase 5 and 6 helpers: charged attack, magic spell row, buffs,
// low health / healing kits, loot Take all. Docs: Unreal/Docs/IOS_PORT_REVIEW.md.
#include "Mobile/ACEMobileWidget.h"
#include "ACEPlayerController.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACESession.h"
#include "ACEOpcodes.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UI/ACEUIResourceResolver.h"
#include "Mods/ACEActionDeckSubsystem.h"
#include "Engine/Texture2D.h"

namespace
{
constexpr int32 SpellRowCount=5;
constexpr double ExpiringSoonSeconds=300;   // Refresh recasts buffs with less than 5 minutes left
constexpr double BuffWarningSeconds=120;    // the Buffs chip appears below 2 minutes
}

bool UACEMobileWidget::IsControlShown(const FACETouchControl& C)const
{
    if(!C.bVisible || !ACEMobile::ShowsInMode(C,IsCombatMode()))return false;
    // Attack height applies to melee and missile only.
    if(C.Action=="Height"){const auto* B=PC?PC->GetActionDeckBinder():nullptr;return B && B->CombatMode!=8;}
    return true;
}
void UACEMobileWidget::LocalLine(const FString& Text)
{
    FFeedLine Line;Line.Text=Text;Line.Type=ACEChatMessageType::System;Line.Time=FPlatformTime::Seconds();Line.Color=FLinearColor(.85f,.85f,.6f);Line.Seq=++FeedSeq;
    Feed.Add(MoveTemp(Line));bLogDirty=true;
}

// ---------------------------------------------------------------- attack

bool UACEMobileWidget::EnsureCombatTarget()
{
    if(!Client || !PC || !Client->GetSession())return false;
    const int32 Selected=Client->GetSelectedObject().Guid;
    if(Selected && Client->GetSession()->IsCombatTarget(Selected))return true;
    // Design: auto-target the nearest hostile creature when nothing is selected.
    if(const int32 Nearest=PC->FindNearbyTarget(true)){Client->SelectObject(Nearest);NextPresentationRefresh=0;return true;}
    return false;
}
void UACEMobileWidget::AttackPress()
{
    auto* B=PC?PC->GetActionDeckBinder():nullptr;
    AttackPressMode=0;
    if(!B || IsBlockingMovement())return;
    StopBuffs(TEXT("attack"));
    EnsureCombatTarget();
    // First press in peace enters the equipped combat mode (the button reads War).
    if(B->CombatMode==1){B->ToggleCombatModeHotkey();return;}
    AttackPressMode=B->CombatMode;AttackPressTime=FPlatformTime::Seconds();
    // Melee and missile: hold to fill the power bar (drawn inside the button), release to attack.
    if(AttackPressMode!=8)B->BeginCombatPowerCharge(B->CombatAttackHeight,true);
}
void UACEMobileWidget::AttackRelease()
{
    auto* B=PC?PC->GetActionDeckBinder():nullptr;
    const int32 Mode=AttackPressMode;AttackPressMode=0;
    if(!B || !Mode)return;
    if(Mode==8){B->CastSelectedHotbarSpell();return;}
    // A quick tap repeats the last power; a hold uses the charged power.
    const double Held=FPlatformTime::Seconds()-AttackPressTime;
    if(Held<.25 && B->LastCombatAttackPower>0)B->SetRequestedAttackPower(B->LastCombatAttackPower);
    else B->SetRequestedAttackPower(FMath::Max(.05f,B->CombatPowerOrAccuracy));
    B->ReleaseCombatPowerCharge();
}

// ---------------------------------------------------------------- spells

UTexture2D* UACEMobileWidget::SpellIcon(int32 SpellId)
{
    if(!SpellId || !Client)return nullptr;
    if(auto* Found=SpellIcons.FindRef(SpellId).Get())return Found;
    auto* R=Client->GetUIResourceResolver();
    UTexture2D* Icon=R?R->ResolveSpellIcon(uint32(SpellId)):nullptr;
    if(Icon){if(SpellIcons.Num()>96)SpellIcons.Reset();SpellIcons.Add(SpellId,Icon);}
    return Icon;
}
TArray<int32> UACEMobileWidget::SpellRow()const
{
    TArray<int32> Row;
    if(!Client)return Row;
    const auto Bar=Client->GetSpellBar(Client->GetActiveSpellBar()).FilterByPredicate([](int32 S){return S!=0;});
    const int32 Pages=FMath::Max(1,FMath::DivideAndRoundUp(Bar.Num(),SpellRowCount));
    const int32 Page=FMath::Clamp(SpellRowPage,0,Pages-1);
    for(int32 I=Page*SpellRowCount;I<Bar.Num() && Row.Num()<SpellRowCount;++I)Row.Add(Bar[I]);
    return Row;
}
FSlateRect UACEMobileWidget::SpellRowRect(int32 Index)const
{
    // Bottom centre, left of the Spells button; clear of the joystick and Jump.
    const float X=float(ViewSize.X)*(500.f/1170.f)+60.f*Index,Y=float(ViewSize.Y)-122; // above the hotkey row
    return FSlateRect(X-26,Y-26,X+26,Y+26);
}
int32 UACEMobileWidget::SpellRowAt(FVector2D Point)const
{
    const auto* B=PC?PC->GetActionDeckBinder():nullptr;
    if(!B || B->CombatMode!=8)return INDEX_NONE;
    const int32 Count=SpellRow().Num();
    for(int32 I=0;I<Count;++I)if(SpellRowRect(I).ExtendBy(4).ContainsPoint(Point))return I;
    return INDEX_NONE;
}
void UACEMobileWidget::CastSpell(int32 SpellId)
{
    if(!SpellId || !Client || !PC)return;
    auto* B=PC->GetActionDeckBinder();
    if(B)B->SelectVRSpell(SpellId); // Attack recasts the last chosen spell.
    uint32 Bits=0,TargetType=0;bool SelfSpell=false;
    if(auto* Dat=GetGameInstance()->GetSubsystem<UACEDatSubsystem>())if(Dat->TryGetSpellTargeting(uint32(SpellId),Bits,TargetType))SelfSpell=(Bits&8)!=0;
    if(!SelfSpell && TargetType!=0)EnsureCombatTarget();
    if(!Client->SendCastSpell(SpellId))
    {
        FString Name;uint32 Icon=0;
        if(auto* Dat=GetGameInstance()->GetSubsystem<UACEDatSubsystem>())Dat->TryGetSpellInfo(uint32(SpellId),Name,Icon);
        LocalLine(FString::Printf(TEXT("%s needs a target. Tap one first."),Name.IsEmpty()?TEXT("That spell"):*Name));
    }
}

// ---------------------------------------------------------------- buffs

double UACEMobileWidget::BuffRemaining(int32 SpellId)const
{
    if(!Client)return -1;
    uint32 School=0,Power=0,Category=0,Flags=0;double Duration=0;
    auto* Dat=GetGameInstance()?GetGameInstance()->GetSubsystem<UACEDatSubsystem>():nullptr;
    const bool HaveCategory=Dat && Dat->TryGetPluginSpellInfo(uint32(SpellId),School,Power,Category,Flags,Duration) && Category;
    const double Now=FPlatformTime::Seconds();double Best=-1;
    for(const auto& E:Client->GetActiveEnchantments())
    {
        if(E.bCooldown || E.bVitae || !E.bBeneficial)continue;
        if(E.SpellId!=SpellId && !(HaveCategory && uint32(E.SpellCategory)==Category))continue;
        const double Left=E.Duration<0?1e9:E.Duration+E.StartTime-(Now-E.ReceivedAt);
        Best=FMath::Max(Best,Left);
    }
    return Best;
}
bool UACEMobileWidget::HasExpiringBuff()const
{
    if(!Client)return false;
    const double Now=FPlatformTime::Seconds();
    for(const auto& E:Client->GetActiveEnchantments())
    {
        if(E.bCooldown || E.bVitae || !E.bBeneficial || E.Duration<0 || E.SpellId>=0x8000)continue;
        const double Left=E.Duration+E.StartTime-(Now-E.ReceivedAt);
        if(Left>0 && Left<BuffWarningSeconds)return true;
    }
    return false;
}
void UACEMobileWidget::StartBuffs(bool bOnlyExpiring)
{
    BuffQueue.Reset();
    if(!Client)return;
    for(int32 Spell:Client->GetSpellBar(Client->GetActiveSpellBar()))
        if(Spell && (!bOnlyExpiring || BuffRemaining(Spell)<ExpiringSoonSeconds))BuffQueue.Add(Spell);
    BuffTotal=BuffQueue.Num();NextBuffAt=0;
    if(BuffTotal==0)LocalLine(bOnlyExpiring?TEXT("All buffs in this tab have more than 5 minutes left."):TEXT("This spell tab is empty."));
    else LocalLine(FString::Printf(TEXT("Casting %d spells. Move or attack to stop."),BuffTotal));
    if(!UseDoneHandle.IsValid() && Client->GetSession())
        UseDoneHandle=Client->GetSession()->OnUseDone.AddWeakLambda(this,[this](uint32){if(!BuffQueue.IsEmpty() || NextBuffAt>0)NextBuffAt=FPlatformTime::Seconds()+.4;});
}
void UACEMobileWidget::StopBuffs(const TCHAR* Reason)
{
    if(BuffQueue.IsEmpty())return;
    LocalLine(FString::Printf(TEXT("Buffing stopped (%s)."),Reason));
    BuffQueue.Reset();BuffTotal=0;
}
void UACEMobileWidget::UpdateBuffs(bool bMoving)
{
    if(BuffQueue.IsEmpty() || !Client)return;
    if(bMoving){StopBuffs(TEXT("you moved"));return;}
    const double Now=FPlatformTime::Seconds();
    if(Now<NextBuffAt || Client->IsUseBusy())return;
    const int32 Spell=BuffQueue[0];BuffQueue.RemoveAt(0);
    // Normal casting (same animation, mana and components); the next spell waits for
    // UseDone, with a timeout in case it never arrives.
    NextBuffAt=Now+6;
    if(!Client->SendCastSpell(Spell))NextBuffAt=Now+.2;
    if(BuffQueue.IsEmpty())LocalLine(TEXT("Buffing done."));
}

// ---------------------------------------------------------------- health and loot

bool UACEMobileWidget::IsLowHealth()const
{
    if(!Client)return false;
    const auto& V=Client->GetPlayerVitalsView();
    return V.bValid && V.MaxHealth>0 && V.Health>0 && float(V.Health)/V.MaxHealth<.3f;
}
FSlateRect UACEMobileWidget::HealChipRect()const{return FSlateRect(356,HudTop,428,HudTop+40);}
// Buff strip under the vitals (six 26-unit icons on a 30-unit pitch); a taller touch area.
FSlateRect UACEMobileWidget::BuffChipRect()const{return FSlateRect(12,HudTop+46,12+6*30,HudTop+72);}
TArray<TPair<int32,double>> UACEMobileWidget::BuffStrip()const
{
    TArray<TPair<int32,double>> Out;
    if(!Client)return Out;
    const double Now=FPlatformTime::Seconds();
    TMap<int32,double> Best;
    for(const auto& E:Client->GetActiveEnchantments())
    {
        if(E.bCooldown || E.bVitae || !E.bBeneficial || E.SpellId<=0 || E.SpellId>=0x8000)continue;
        const double Left=E.Duration<0?1e9:E.Duration+E.StartTime-(Now-E.ReceivedAt);
        if(Left<=0)continue;
        double& B=Best.FindOrAdd(E.SpellId,-1);B=FMath::Max(B,Left);
    }
    for(const auto& P:Best)Out.Add(P);
    Out.Sort([](const auto& A,const auto& B){return A.Value<B.Value;});
    if(Out.Num()>6)Out.SetNum(6);
    return Out;
}
void UACEMobileWidget::UseHealingKit()
{
    if(!Client || !PC || !Client->GetSession())return;
    auto* B=PC->GetActionDeckBinder();
    const auto& Objects=Client->GetSession()->GetWorldObjects();
    const FACEWorldObject* Kit=nullptr;
    for(const auto& Pair:Objects)
        if((Pair.Value.ObjectDescriptionFlags&0x10000) && Client->IsOwnedInventoryItem(Pair.Value)){Kit=&Pair.Value;break;}
    if(!Kit){LocalLine(TEXT("No healing kit in your packs."));return;}
    // Same sequence as the desktop action deck (ACEActionDeckSubsystem).
    const int32 Target=UACEActionDeckSubsystem::HealingTarget(*Kit,Client->GetSelectedObject().Guid,Client->GetPlayerGuid(),Objects);
    if(B)B->CancelPendingUseWith();
    PC->PrepareManualCombat();
    Client->SendUseWithTarget(Kit->Guid,Target);
}
