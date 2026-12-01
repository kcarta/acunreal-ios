#include "Mobile/ACEMobileSettings.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/PlatformMemory.h"
#include "HAL/IConsoleManager.h"
#include "ACELowMemoryPlatform.h"
#include "GameFramework/GameUserSettings.h"

int32 ACEMobile::TexturePoolMB(uint64 PhysicalBytes)
{
    // Shared mobile RAM also serves the OS, meshes, DAT data and render targets.
    // Use one eighth rounded down to 64 MiB, within a 256-1024 MiB budget.
    const uint64 MB=PhysicalBytes/(1024*1024);
    return int32(FMath::Clamp<uint64>((MB/8/64)*64,256,1024));
}
void UACEMobileSettings::ApplyTextureBudget()
{
#if ACE_LOW_MEMORY_PLATFORM
    if(!IsEnabled())return; // Quest retains its own device-profile budget.
    const int32 Budget=ACEMobile::TexturePoolMB(FPlatformMemory::GetConstants().TotalPhysical);
    if(auto* Pool=IConsoleManager::Get().FindConsoleVariable(TEXT("r.Streaming.PoolSize")))Pool->Set(Budget,ECVF_SetByGameSetting);
    UE_LOG(LogTemp,Log,TEXT("Mobile texture streaming budget: %d MiB (bounded by physical RAM; texture quality remains user-controlled)"),Budget);
#endif
}

int32 ACEMobile::MaxTextureQuality()
{
#if PLATFORM_IOS
    return 1;
#else
    return 3;
#endif
}
int32 ACEMobile::MaxShadowQuality()
{
#if PLATFORM_IOS
    return 2;
#else
    return 3;
#endif
}
bool ACEMobile::PluginsHidden()
{
#if PLATFORM_IOS
    return true;
#else
    return FParse::Param(FCommandLine::Get(),TEXT("ACEPreviewIOS"));
#endif
}
void UACEMobileSettings::ApplyMemorySafeQuality()
{
    auto* Video=UGameUserSettings::GetGameUserSettings();
    if(!Video || !IsEnabled())return;
    bool Changed=false;
    if(Video->GetTextureQuality()>ACEMobile::MaxTextureQuality()){Video->SetTextureQuality(ACEMobile::MaxTextureQuality());Changed=true;}
    if(Video->GetShadowQuality()>ACEMobile::MaxShadowQuality()){Video->SetShadowQuality(ACEMobile::MaxShadowQuality());Changed=true;}
    if(!Changed)return;
    Video->ApplyNonResolutionSettings();Video->SaveSettings();
    UE_LOG(LogTemp,Warning,TEXT("Mobile: lowered saved texture/shadow quality to fit this device's memory (textures %d, shadows %d)"),Video->GetTextureQuality(),Video->GetShadowQuality());
}
namespace
{
struct FMobileFlags
{
    bool Mobile=false,Mac=false,Classic=false,PreviewIOS=false;
    FMobileFlags()
    {
        const TCHAR* Cmd=FCommandLine::Get();
        Mobile=FParse::Param(Cmd,TEXT("ACEMobile"));Mac=FParse::Param(Cmd,TEXT("ACEMacUI"));
        Classic=FParse::Param(Cmd,TEXT("ACEClassicUI"));PreviewIOS=FParse::Param(Cmd,TEXT("ACEPreviewIOS"));
    }
};
const FMobileFlags& Flags(){static const FMobileFlags F;return F;}
}
bool UACEMobileSettings::IsEnabled()
{
    const auto& F=Flags();
#if !PLATFORM_IOS && !PLATFORM_ANDROID
    if(F.Classic && !F.Mobile && !F.PreviewIOS)return false; // retail desktop interface on request
    if(F.Mac)return true;
#endif
    return GetDefault<UACEMobileSettings>()->bEnabled || F.Mobile || F.PreviewIOS;
}
bool ACEMobile::IsDesktopUI()
{
#if PLATFORM_IOS || PLATFORM_ANDROID
    return false;
#else
    const auto& F=Flags();
    if(F.PreviewIOS || F.Classic)return false;
    if(F.Mac)return true;
    const auto* S=GetDefault<UACEMobileSettings>();
    return S->bDesktopUI && S->bEnabled;
#endif
}
FVector2D ACEMobile::DesktopLogicalSize(FVector2D Local,FVector2D Absolute,float Dpi,float InterfaceSize)
{
    if(Local.Y<=1 || Absolute.Y<=1)return FVector2D(1600,900);
    const double Points=Absolute.Y/FMath::Max(.5,double(Dpi));
    const double Units=Points*DesktopUnitsPerPoint/FMath::Clamp(double(InterfaceSize),.7,1.6);
    // Very small windows (Apple's minimum is 640x360 pt) still get a usable layout.
    const double Height=FMath::Max(Units,720.0);
    return Local*(Height/Local.Y);
}
void UACEMobileSettings::ResetLayout()
{
    Controls.Reset();
    // Two thumb zones (Docs/iOS/DESIGN.md): the left half is a floating joystick
    // ("Move" is only its resting place); the right thumb has an arc of actions.
    // Positions are fractions of a 1170x540 logical phone screen. Mode 1 shows a
    // control in explore (peace) mode only, mode 2 in combat mode only.
    auto Add=[this](FName Id,FName Action,float X,float Y,float Size,uint8 Mode=0)
    { FACETouchControl C;C.Id=Id;C.Action=Action;C.Position={X/1170.f,Y/540.f};C.Size=Size;C.Mode=Mode;Controls.Add(C); };
    // Right thumb (version 7, 2026-11-24): a ring around a big Use/Attack button: Jump
    // left of it, Spells up-left, Next target above, War/Peace up-right, attack height
    // (combat only) beside Spells. Inspect is on the target bar. Sizes give 44 pt touch
    // areas at least (1 pt = ~1.45 units in an iPhone 16 safe area). The safe area is
    // ~1065 units wide, so X offsets are stretched by 1.1 to keep the ring round.
    Add("Move","Move",170,400,168);
    Add("Use","Use",1077,436,116,1);
    Add("Ability","Attack",1077,436,116,2);
    Add("Jump","Jump",960,448,72);
    Add("Spells","Spell wheel",990,357,72);
    Add("Target","Next target",1082,318,72);
    Add("Stance","Combat",1132,256,64);
    Add("Height","Height",994,262,64,2);
    // One row of five hotkeys, bottom centre (long-press to assign, swipe to page).
    for(int32 I=0;I<HotkeyCount;++I)Add(FName(*FString::Printf(TEXT("Hotkey%d"),I+1)),FName(*FString::Printf(TEXT("Hotkey %d"),I+1)),551+81.3f*I,488,64);
    LayoutVersion=CurrentLayoutVersion;
    if(bLeftHanded)for(auto& C:Controls)C.Position.X=1-C.Position.X;
}
void UACEMobileSettings::Sanitize()
{
    LookSensitivity=FMath::Clamp(FMath::IsFinite(LookSensitivity)?LookSensitivity:.22f,.05f,.8f);
    ControlOpacity=FMath::Clamp(FMath::IsFinite(ControlOpacity)?ControlOpacity:.8f,.25f,1.f);
    InterfaceSize=FMath::Clamp(FMath::IsFinite(InterfaceSize)?InterfaceSize:1.f,.85f,1.4f);
    if(Controls.IsEmpty() || LayoutVersion<CurrentLayoutVersion)ResetLayout();
    // Hotkey sets for activities; defaults on first use.
    if(HotkeySets.IsEmpty())
    {
        auto Set=[this](const TCHAR* Name,std::initializer_list<const TCHAR*> Slots){FACEHotkeySet S;S.Name=Name;for(const TCHAR* V:Slots)S.Slots.Add(V);HotkeySets.Add(S);};
        Set(TEXT("Hunting"),{TEXT("Panel:Buffs"),TEXT("Action:Heal"),TEXT("Action:Previous target"),TEXT(""),TEXT("")});
        Set(TEXT("Questing"),{TEXT("Panel:Inventory"),TEXT("Panel:Quick"),TEXT("Action:Pick up"),TEXT(""),TEXT("")});
        Set(TEXT("Travel"),{TEXT("Cmd:/ls"),TEXT("Cmd:/mp"),TEXT("Cmd:/hr"),TEXT(""),TEXT("")});
    }
    for(auto& S:HotkeySets)S.Slots.SetNum(HotkeyCount);
    ActiveHotkeySet=FMath::Clamp(ActiveHotkeySet,0,HotkeySets.Num()-1);
    if(Phrases.IsEmpty())Phrases={TEXT("Hello!"),TEXT("Thanks!"),TEXT("Need any help?"),TEXT("Follow me."),TEXT("Be right back."),TEXT("Looking for a group?")};
    TSet<FName> Seen;
    Controls.RemoveAll([&](const auto& C){if(C.Id.IsNone() || Seen.Contains(C.Id))return true;Seen.Add(C.Id);return false;});
    if(Controls.Num()>20)Controls.SetNum(20);
    for(auto& C:Controls)
    {
        C.Size=FMath::Clamp(FMath::IsFinite(C.Size)?C.Size:64.f,C.Id=="Turn"?160.f:C.Id=="Move"?120.f:56.f,(C.Id=="Move" || C.Id=="Turn")?224.f:160.f);
        if(C.Mode>2)C.Mode=0;
        if(C.Position.ContainsNaN())C.Position={.5,.6};
        C.Position.X=FMath::Clamp(C.Position.X,0.,1.);C.Position.Y=FMath::Clamp(C.Position.Y,0.,1.);
        if(C.Id=="Move" || C.Id=="Turn") {C.Action=C.Id;C.bVisible=true;}
        else if(!ACEMobile::Actions().Contains(C.Action))C.Action="Attack";
    }
    if(!Seen.Contains("Move"))ResetLayout();
}
FACEHotkeySet& UACEMobileSettings::ActiveHotkeys()
{
    if(HotkeySets.IsEmpty()){FACEHotkeySet S;S.Name=TEXT("Hotkeys");S.Slots.SetNum(HotkeyCount);HotkeySets.Add(S);}
    ActiveHotkeySet=FMath::Clamp(ActiveHotkeySet,0,HotkeySets.Num()-1);
    return HotkeySets[ActiveHotkeySet];
}
FVector2D ACEMobile::LogicalSize(FVector2D Available)
{
    const double Scale=FMath::Max(.01,FMath::Min(Available.X/960.,Available.Y/540.));
    return Available/Scale;
}
ACEMobile::FButtonContent ACEMobile::ButtonContent(FVector2D Size)
{
    const float Scale=FMath::Min(Size.X,Size.Y)/64.f;
    FButtonContent Content;
    Content.Padding=6*Scale;Content.Radius=12*Scale;Content.Border=1.25f*Scale;Content.Font=12*Scale;
    Content.Icon=FSlateRect(Content.Padding,Content.Padding,Size.X-Content.Padding,Size.Y-26*Scale);
    Content.Label=FSlateRect(Content.Padding,Size.Y-22*Scale,Size.X-Content.Padding,Size.Y-Content.Padding);
    return Content;
}
FSlateRect ACEMobile::FitImage(FVector2D ImageSize,const FSlateRect& Bounds)
{
    const FVector2D Box=Bounds.GetSize(),Center=Bounds.GetCenter();
    if(ImageSize.ContainsNaN() || ImageSize.X<=0 || ImageSize.Y<=0 || Box.X<=0 || Box.Y<=0)
        return FSlateRect(Center.X,Center.Y,Center.X,Center.Y);
    const double Scale=FMath::Min(Box.X/ImageSize.X,Box.Y/ImageSize.Y);
    const FVector2D Half=ImageSize*(Scale*.5);
    return FSlateRect(Center.X-Half.X,Center.Y-Half.Y,Center.X+Half.X,Center.Y+Half.Y);
}
FSlateRect ACEMobile::TurnKeyRect(float Width,int32 Side)
{
    const float Gap=Width/5,Key=(Width-Gap)/2;
    const FVector2D Center(Side*(Key+Gap)*.5,0),Half(Key*.5,Key*.5);
    return FSlateRect(Center.X-Half.X,-Half.Y,Center.X+Half.X,Half.Y);
}
FSlateRect ACEMobile::DPadKeyRect(float Width,FVector2D Direction)
{
    const float Cell=Width/3,Gap=Width/42;
    const FVector2D Center=Direction*Cell,Half((Cell-Gap)*.5,(Cell-Gap)*.5);
    return FSlateRect(Center.X-Half.X,Center.Y-Half.Y,Center.X+Half.X,Center.Y+Half.Y);
}
FSlateRect ACEMobile::ControlRect(const FACETouchControl& C,FVector2D Size)
{
    const FVector2D Center=C.Position*Size;
    const float Height=C.Id=="Turn"?TurnKeyRect(C.Size,1).GetSize().Y:C.Size;
    return FSlateRect(float(Center.X-C.Size/2),float(Center.Y-Height/2),float(Center.X+C.Size/2),float(Center.Y+Height/2));
}
bool ACEMobile::CanPlace(const TArray<FACETouchControl>& Controls,int32 Index,FVector2D Position,float Diameter,FVector2D Size,float Top)
{
    if(!Controls.IsValidIndex(Index) || Position.ContainsNaN() || !FMath::IsFinite(Diameter))return false;
    auto C=Controls[Index];C.Position=Position;C.Size=Diameter;
    const auto R=ControlRect(C,Size);
    // The top rail always remains reachable, even after a malformed saved layout.
    if(R.Left<LeftMargin || R.Top<Top || R.Right>Size.X-8 || R.Bottom>Size.Y-BottomMargin)return false;
    // Explore-only and combat-only controls never show together, so they may share a place.
    const uint8 Mode=Controls[Index].Mode;
    for(int32 I=0;I<Controls.Num();++I)if(I!=Index && Controls[I].bVisible && !(Mode && Controls[I].Mode && Mode!=Controls[I].Mode))
    {
        const auto Other=ControlRect(Controls[I],Size);
        if(R.Left<Other.Right+8 && R.Right+8>Other.Left && R.Top<Other.Bottom+8 && R.Bottom+8>Other.Top)return false;
    }
    return true;
}
void ACEMobile::FitLayout(TArray<FACETouchControl>& Controls,FVector2D Size,float Top)
{
    // Place deterministically in saved order; only relocate colliding/out-of-bounds
    // controls. This handles changed aspect ratios and Android safe-area insets.
    TArray<FACETouchControl> Placed;
    for(auto& C:Controls)
    {
        if(!C.bVisible)continue;
        Placed.Add(C);const int32 I=Placed.Num()-1;
        if(CanPlace(Placed,I,C.Position,C.Size,Size,Top))continue;
        double Best=TNumericLimits<double>::Max();FVector2D Candidate=C.Position;bool Found=false;
        const float HalfHeight=ControlRect(C,Size).GetSize().Y*.5f;
        for(float Y=Top+HalfHeight;Y<=Size.Y-BottomMargin-HalfHeight;Y+=8)
            for(float X=LeftMargin+C.Size/2;X<=Size.X-8-C.Size/2;X+=8)
            {
                const FVector2D P=FVector2D(X,Y)/Size;
                const double D=FVector2D::DistSquared(P*Size,C.Position*Size);
                if(D<Best && CanPlace(Placed,I,P,C.Size,Size,Top)){Best=D;Candidate=P;Found=true;}
            }
        C.Position=Candidate;
        // Extra user buttons may exceed available room. They stay in the editor,
        // but cannot cover another hit target on the gameplay surface.
        if(!Found)C.bVisible=false;
        Placed[I]=C;
    }
}
FVector2D ACEMobile::StickVector(FVector2D Delta,float Radius)
{
    if(Delta.ContainsNaN() || Radius<=0)return FVector2D::ZeroVector;
    const double Length=Delta.Size()/Radius;
    return Length<=.15?FVector2D::ZeroVector:Delta.GetSafeNormal()*FMath::Clamp((Length-.15)/.85,0.,1.);
}
bool ACEMobile::HitControl(const FACETouchControl& Control,FVector2D Size,FVector2D Point)
{
    // The joystick's resting place is a circle; its corners belong to world gestures.
    if(Control.Id=="Move")return FVector2D::Distance(Point,Control.Position*Size)<=Control.Size*.5f;
    return ControlRect(Control,Size).ContainsPoint(Point);
}
FVector2D ACEMobile::MovementAxes(FVector2D Delta,float Radius)
{
    if(Delta.ContainsNaN() || Radius<=0 || FMath::Max(FMath::Abs(Delta.X),FMath::Abs(Delta.Y))<=Radius/3)return FVector2D::ZeroVector;
    // Match retail keyboard walk/run commands. A tiny analog entry rate stretches
    // the authored walk-start link even after the stick reaches its outer ring.
    const double Threshold=FMath::Max(FMath::Abs(Delta.X),FMath::Abs(Delta.Y))*.41421356237;
    return {FMath::Abs(Delta.X)>Threshold?FMath::Sign(Delta.X):0.,FMath::Abs(Delta.Y)>Threshold?FMath::Sign(Delta.Y):0.};
}
bool ACEMobile::JoystickMovement(FVector2D Delta,float Radius,float& Forward,float& Turn,bool& bRun)
{
    Forward=Turn=0;bRun=true;
    if(Delta.ContainsNaN() || Radius<=0)return false;
    const FVector2D D=Delta/Radius;const double Length=D.Size();
    if(Length<.2)return false;
    // Eight 45-degree sectors, like retail key combinations: a component counts
    // once it exceeds sin(22.5 deg) of the push. Forward/turn stay full-rate
    // retail commands; the inner ring walks instead of slowing the animation.
    const double Threshold=Length*.38268343236;
    Forward=-D.Y>Threshold?1.f:-D.Y<-Threshold?-1.f:0.f;
    Turn=D.X>Threshold?1.f:D.X<-Threshold?-1.f:0.f;
    bRun=Length>=.6;
    return true;
}
bool ACEMobile::JoystickAtTopRim(FVector2D Delta,float Radius)
{
    if(Delta.ContainsNaN() || Radius<=0)return false;
    const FVector2D D=Delta/Radius;
    return D.Size()>=.92 && -D.Y>=.85;
}
bool ACEMobile::ShowsInMode(const FACETouchControl& C,bool bCombat)
{return C.Mode==0 || (C.Mode==1 && !bCombat) || (C.Mode==2 && bCombat);}
int32 ACEMobile::WheelIndex(FVector2D Delta,int32 Count,float Inner,float Outer)
{
    if(Count<=0 || Count>12 || Delta.ContainsNaN() || Delta.Size()<Inner || Delta.Size()>Outer)return INDEX_NONE;
    const double Angle=FMath::Atan2(Delta.X,-Delta.Y)+2*PI;
    return FMath::FloorToInt(Angle/(2*PI)*Count+.5)%Count;
}
const TArray<FName>& ACEMobile::Actions()
{
    static const TArray<FName> All=[](){TArray<FName> A={"Attack","Cast","Jump","Use","Inspect","Pick up","Next target","Previous target","Self","Combat","Spell wheel","Inventory","Chat","Plugins","Walk","Cancel","Height","Buffs","Heal","Quick","Hotkey 1","Hotkey 2","Hotkey 3","Hotkey 4","Hotkey 5"};
        for(int32 I=1;I<=18;++I)A.Add(FName(*FString::Printf(TEXT("Shortcut %d"),I)));
        for(int32 I=1;I<=12;++I)A.Add(FName(*FString::Printf(TEXT("Spell %d"),I)));return A;}();
    return All;
}
FString ACEMobile::ActionLabel(FName Action){return Action.ToString();}
