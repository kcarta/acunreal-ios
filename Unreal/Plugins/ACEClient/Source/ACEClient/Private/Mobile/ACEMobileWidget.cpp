#include "Mobile/ACEMobileWidget.h"
#include "Mobile/ACEMobileSafeArea.h"
#include "Mobile/ACEMobileKit.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Algo/AnyOf.h"
#include "Widgets/SNullWidget.h"
#include "ACEPlayerController.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACESession.h"
#include "ACERetailChat.h"
#include "Mods/ACEPluginSubsystem.h"
#include "Mods/ACEPluginIcon.h"
#include "Mods/ACEPluginPresentation.h"
#include "ACERuntimeOptions.h"
#include "GameFramework/GameUserSettings.h"
#include "Components/SceneCaptureComponent2D.h"
#include "VR/ACEVRMenu.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UI/ACEUIResourceResolver.h"
#include "Engine/GameInstance.h"
#include "Misc/CoreDelegates.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Fonts/FontMeasure.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SSafeZone.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Images/SImage.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "ACEOpcodes.h"
#include "ACEInputBindings.h"

namespace
{
const FLinearColor Gold(.78f,.60f,.27f),MobilePanelInk(.018f,.025f,.037f),TextColor(.96f,.93f,.85f);
constexpr int32 WheelCount=8;
TSharedRef<STextBlock> Text(const FString& Value,int32 Size=22)
{return ACEMobileKit::WrapText(Value,FCoreStyle::GetDefaultFontStyle("Regular",Size),TextColor);}
TSharedRef<SWidget> Button(const FString& Label,TFunction<void()> Action,bool Enabled=true,int32 Font=22)
{
    static const FButtonStyle Style=FButtonStyle()
        .SetNormal(FSlateRoundedBoxBrush(MobilePanelInk,8,Gold,2))
        .SetHovered(FSlateRoundedBoxBrush(FLinearColor(.12f,.09f,.04f),8,Gold,2))
        .SetPressed(FSlateRoundedBoxBrush(FLinearColor(.08f,.18f,.18f),8,TextColor,2));
    return SNew(SBox).MinDesiredHeight(56)[SNew(SButton).Tag(FName(*Label)).ButtonStyle(&Style).IsEnabled(Enabled)
        .IsFocusable(false).TouchMethod(EButtonTouchMethod::PreciseTap).ContentPadding(FMargin(16,10))
        .HAlign(HAlign_Center).VAlign(VAlign_Center).OnClicked_Lambda([Action=MoveTemp(Action)](){Action();return FReply::Handled();})
        [SNew(STextBlock).Text(FText::FromString(Label)).Font(FCoreStyle::GetDefaultFontStyle("Regular",Font))
            .ColorAndOpacity(TextColor).OverflowPolicy(ETextOverflowPolicy::Ellipsis)]];
}
class STouchSurface : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(STouchSurface){}SLATE_END_ARGS()
    void Construct(const FArguments&,UACEMobileWidget* InOwner){Owner=InOwner;SetCanTick(true);}
    FVector2D ComputeDesiredSize(float) const override{return {960,540};}
    void Tick(const FGeometry& G,double,float) override
    {
        if(!Owner.IsValid())return;
        if(!LastExtent.Equals(G.GetLocalSize(),.5f)){Owner->CancelTouches();LastExtent=G.GetLocalSize();}
        Owner->SurfaceResized(Logical(G));
    }
    /** Touch HUD: a 540-unit-high screen. Mac: constant physical size in points (see DesktopLogicalSize). */
    FVector2D Logical(const FGeometry& G) const
    {
        if(!bDesktop)return ACEMobile::LogicalSize(G.GetLocalSize());
        float Dpi=1.f;
        if(FSlateApplication::IsInitialized())if(auto Window=FSlateApplication::Get().FindWidgetWindow(ConstCastSharedRef<SWidget>(AsShared())))Dpi=Window->GetDPIScaleFactor();
        const float Size=Owner.IsValid() && Owner->Settings?Owner->Settings->InterfaceSize:1.f;
        return ACEMobile::DesktopLogicalSize(G.GetLocalSize(),G.GetAbsoluteSize(),Dpi,Size);
    }
    FVector2D Point(const FGeometry& G,const FPointerEvent& E) const
    {return G.AbsoluteToLocal(E.GetScreenSpacePosition())/G.GetLocalSize()*(Owner.IsValid()?FVector2D(Owner->ViewSize):Logical(G));}
    FReply OnTouchStarted(const FGeometry& G,const FPointerEvent& E) override
    {if(!Owner.IsValid())return FReply::Unhandled();Owner->TouchBegin(E.GetPointerIndex(),Point(G,E),E.GetScreenSpacePosition());return FReply::Handled().CaptureMouse(AsShared());}
    FReply OnTouchMoved(const FGeometry& G,const FPointerEvent& E) override
    {return Owner.IsValid()?Owner->TouchMove(E.GetPointerIndex(),Point(G,E)):FReply::Unhandled();}
    FReply OnTouchEnded(const FGeometry& G,const FPointerEvent& E) override
    {if(Owner.IsValid())Owner->TouchEnd(E.GetPointerIndex(),Point(G,E),E.GetScreenSpacePosition());return FReply::Handled().ReleaseMouseCapture();}
    FReply OnMouseButtonDown(const FGeometry& G,const FPointerEvent& E) override
    {
        if(bDesktop)
        {
            // Mac: HUD elements take the click; anything else goes on to the world
            // (select, double-click use, right-drag mouse look) through the viewport.
            if(!Owner.IsValid())return FReply::Unhandled();
            const FReply R=Owner->DesktopPointerDown(Point(G,E),E.GetEffectingButton());
            return R.IsEventHandled()?FReply::Handled().CaptureMouse(AsShared()):FReply::Unhandled();
        }
        return E.GetEffectingButton()==EKeys::LeftMouseButton?OnTouchStarted(G,E):FReply::Unhandled();
    }
    FReply OnMouseButtonDoubleClick(const FGeometry& G,const FPointerEvent& E) override
    {
        if(!bDesktop || !Owner.IsValid())return FReply::Unhandled();
        // A double-click on the HUD is two clicks; on the world it is retail Use.
        return Owner->IsPointerOverHUD()?OnMouseButtonDown(G,E):FReply::Unhandled();
    }
    FReply OnMouseMove(const FGeometry& G,const FPointerEvent& E) override
    {
        if(bDesktop){if(Owner.IsValid())Owner->DesktopPointerMove(Point(G,E));return HasMouseCapture()?FReply::Handled():FReply::Unhandled();}
        return OnTouchMoved(G,E);
    }
    FReply OnMouseButtonUp(const FGeometry& G,const FPointerEvent& E) override
    {
        if(bDesktop)
        {
            if(!Owner.IsValid() || !HasMouseCapture())return FReply::Unhandled();
            Owner->DesktopPointerUp(Point(G,E),E.GetEffectingButton());
            return FReply::Handled().ReleaseMouseCapture();
        }
        return OnTouchEnded(G,E);
    }
    void OnMouseLeave(const FPointerEvent& E) override{SLeafWidget::OnMouseLeave(E);if(bDesktop && Owner.IsValid())Owner->DesktopPointerLeave();}
    void OnMouseCaptureLost(const FCaptureLostEvent& E) override{if(Owner.IsValid() && !bDesktop)Owner->CancelFinger(E.PointerIndex);}
    int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& Out,int32 L,const FWidgetStyle&,bool)const override
    {return Owner.IsValid()?Owner->Paint(G,Out,L):L;}
private:TWeakObjectPtr<UACEMobileWidget> Owner;FVector2D LastExtent=FVector2D::ZeroVector;const bool bDesktop=ACEMobile::IsDesktopUI();
};
}

void UACEMobileWidget::InitializeMobile(AACEPlayerController* Controller)
{
    PC=Controller;Client=GetGameInstance()->GetSubsystem<UACEClientSubsystem>();
    Client->OnChatMessage.AddUniqueDynamic(this,&UACEMobileWidget::ChatReceived);
    Client->OnBookChanged.AddUniqueDynamic(this,&UACEMobileWidget::BookChanged);
    Client->OnAppraisal.AddUniqueDynamic(this,&UACEMobileWidget::AppraisalReceived);
    Settings=GetMutableDefault<UACEMobileSettings>();Settings->Sanitize();FitControls();
    UACEMobileSettings::ApplyTextureBudget();
    UACEMobileSettings::ApplyMemorySafeQuality();
    BackgroundHandle=FCoreDelegates::ApplicationWillEnterBackgroundDelegate.AddUObject(this,&UACEMobileWidget::CancelTouches);
    DeactivateHandle=FCoreDelegates::ApplicationWillDeactivateDelegate.AddUObject(this,&UACEMobileWidget::CancelTouches);
    BackgroundResumeHandle=FCoreDelegates::ApplicationWillEnterBackgroundDelegate.AddUObject(this,&UACEMobileWidget::OnEnterBackground);
    ForegroundHandle=FCoreDelegates::ApplicationHasEnteredForegroundDelegate.AddUObject(this,&UACEMobileWidget::OnEnterForeground);
    CharacterCreatedHandle=Client->GetSession()->OnCharacterCreated.AddWeakLambda(this,[this](uint32 Result,const FACECharacterInfo&)
    {
        if(!Creation)return;
        if(Result==1){Creation.Reset();CreationMessage.Reset();OpenPanel("Characters");}
        else {CreationMessage=Result==3?TEXT("That name is unavailable. Choose another name."):FString::Printf(TEXT("The server could not create this character (%u). Please try again."),Result);BuildPanel();}
    });
}
void UACEMobileWidget::NativeDestruct()
{
    CancelTouches();
    ReleaseCharacterPreview();
    if(Client)Client->OnChatMessage.RemoveDynamic(this,&UACEMobileWidget::ChatReceived);
    if(Client)Client->OnBookChanged.RemoveDynamic(this,&UACEMobileWidget::BookChanged);
    if(Client)Client->OnAppraisal.RemoveDynamic(this,&UACEMobileWidget::AppraisalReceived);
    if(Client && Client->GetSession())Client->GetSession()->OnCharacterCreated.Remove(CharacterCreatedHandle);
    if(Menu){Menu->NativeDestruct();Menu=nullptr;}
    if(Client && Client->GetSession() && UseDoneHandle.IsValid())Client->GetSession()->OnUseDone.Remove(UseDoneHandle);
    FCoreDelegates::ApplicationWillEnterBackgroundDelegate.Remove(BackgroundHandle);
    FCoreDelegates::ApplicationWillDeactivateDelegate.Remove(DeactivateHandle);
    FCoreDelegates::ApplicationWillEnterBackgroundDelegate.Remove(BackgroundResumeHandle);
    FCoreDelegates::ApplicationHasEnteredForegroundDelegate.Remove(ForegroundHandle);
    Super::NativeDestruct();
}
TSharedRef<SWidget> UACEMobileWidget::RebuildWidget()
{
    // Pad by the real device insets (see ACEMobileSafeArea.h; SSafeZone gets zero on iOS 27).
    // Sheets (PanelHost) sit outside the padding so they can run to the screen edges.
    return SAssignNew(RootFrame,SOverlay)
        +SOverlay::Slot()[SNew(SBox).Padding_Lambda([](){return ACEMobileSafeArea::InsetsPixels();})[SNew(SOverlay)
        +SOverlay::Slot()[SNew(STouchSurface,this)]
        +SOverlay::Slot()[SAssignNew(HUDHost,SBox).Visibility_Lambda([this](){return Client && Client->GetSessionState()==EACESessionState::InWorld && !bWheel && Panel.IsNone() ? (bEditing?EVisibility::HitTestInvisible:EVisibility::SelfHitTestInvisible):EVisibility::Collapsed;})]
        +SOverlay::Slot()[SAssignNew(PluginRailHost,SBox).Visibility_Lambda([this](){return Client && Client->GetSessionState()==EACESessionState::InWorld && !bEditing && !bWheel && Panel.IsNone()?EVisibility::SelfHitTestInvisible:EVisibility::Collapsed;})]
        +SOverlay::Slot()[SAssignNew(LogHost,SBox).Visibility(EVisibility::Collapsed)]
        +SOverlay::Slot()[SAssignNew(CardHost,SBox).Visibility(EVisibility::Collapsed)]]]
        +SOverlay::Slot()[SAssignNew(PanelHost,SBox).Visibility(EVisibility::Collapsed)]
        +SOverlay::Slot()[SAssignNew(MenuHost,SBox).Visibility(EVisibility::Collapsed)];
}
void UACEMobileWidget::ReleaseSlateResources(bool Children)
{Super::ReleaseSlateResources(Children);SearchResults.Reset();LogHost.Reset();CardHost.Reset();LogLines.Reset();LogScroll.Reset();LogEntry.Reset();CardShown.Reset();PanelHost.Reset();RootFrame.Reset();SheetSlide.Reset();PluginRailHost.Reset();HUDHost.Reset();HUDSignature.Reset();HUDPluginIds.Reset();PinnedChatLines.Reset();PinnedChatScroll.Reset();PinnedChatEntry.Reset();RailPluginIds.Reset();RailSize=FVector2D::ZeroVector;ChatEntry.Reset();ChatLines.Reset();ChatScroll.Reset();MenuHost.Reset();bMenuOpen=false;}
// ChatReceived: see ACEMobileText.cpp.
void UACEMobileWidget::BookChanged(){bBookDirty=true;}
void UACEMobileWidget::ResolveConfirmation(bool Accept)
{
    if(auto* B=PC?PC->GetActionDeckBinder():nullptr)
    {
        if(ConfirmationPopupId)B->FinishServerPopup(ConfirmationPopupId);
        else if(B->ManaStoneConfirmSource)B->FinishManaStoneConfirmation(Accept);
        else B->FinishServerConfirmation(Accept);
    }
    ConfirmationPopupId=0;ConfirmationText.Reset();ClosePanel();
}
void UACEMobileWidget::RefreshChat()
{
    if(!bChatDirty || !Client)return;
    auto Refresh=[&](TSharedPtr<SVerticalBox> Lines,TSharedPtr<SScrollBox> Scroll,int32 Font)
    {
        if(!Lines)return;
        const bool AtEnd=!Scroll || Scroll->GetScrollOffsetOfEnd()-Scroll->GetScrollOffset()<32;
        Lines->ClearChildren();const auto& History=Client->GetChatHistory();
        for(int32 I=FMath::Max(0,History.Num()-100);I<History.Num();++I)
            Lines->AddSlot().AutoHeight().Padding(4)[ACEMobileKit::WrapText(History[I].Text,FCoreStyle::GetDefaultFontStyle("Regular",Font),ACERetailChat::Color(History[I].Type),Font==22?FName("ChatPanel"):FName("PinnedChat"))];
        if(AtEnd && Scroll)Scroll->ScrollToEnd();
    };
    Refresh(ChatLines,ChatScroll,22);Refresh(PinnedChatLines,PinnedChatScroll,15);bChatDirty=false;
}
bool UACEMobileWidget::LeaveCreator()
{
    if(Panel!="Create character")return false;
    if(!Client || !Client->GetSession() || !Client->GetSession()->IsCharacterCreationPending()){Creation.Reset();CreationMessage.Reset();OpenPanel("Characters");}
    return true;
}
bool UACEMobileWidget::IsBlockingMovement() const
{
    // Mac: open windows don't stop you walking; only typing (and screens outside the world) does.
    if(ACEMobile::IsDesktopUI())
        return (LogEntry && LogEntry->HasKeyboardFocus()) || ACEInputBindings::IsTextEntryFocused() || Panel=="Characters" || Panel=="Create character"
            || !Client || Client->GetSessionState()!=EACESessionState::InWorld || !PC || PC->IsWorldTransitionActive();
    return !Panel.IsNone() || bEditing || (PinnedChatEntry && PinnedChatEntry->HasKeyboardFocus()) || (LogEntry && LogEntry->HasKeyboardFocus()) || !Client || Client->GetSessionState()!=EACESessionState::InWorld || !PC || PC->IsWorldTransitionActive();}
void UACEMobileWidget::CancelFinger(int32 Finger)
{
    if(bEditing && Fingers.Contains(Finger))SaveLayout();
    if(Fingers.Remove(Finger)>0 && PC)PC->CancelMobileMovement();
}
void UACEMobileWidget::CancelTouches()
{
    if(bEditing)SaveLayout();
    Fingers.Reset();LookDelta=FVector2D::ZeroVector;bAutoRunLocked=false;AutoRunHoldStart=0;AttackPressMode=0;
    // Backgrounding must also cancel tap-started attacks/approaches after the
    // initiating finger has already been released.
    if(PC)PC->CancelMobileMovement();
}
bool UACEMobileWidget::IsJumpHeld()const
{return !IsBlockingMovement() && Algo::AnyOf(Fingers,[](const auto& F){return F.Value.Action=="Jump";});}
bool UACEMobileWidget::IsWalkHeld()const
{return !IsBlockingMovement() && Algo::AnyOf(Fingers,[](const auto& F){return F.Value.Action=="Walk";});}
FVector2D UACEMobileWidget::Movement()const
{
    if(IsBlockingMovement())return FVector2D::ZeroVector;
    // The joystick floats: its centre is wherever the thumb first touched.
    for(const auto& Pair:Fingers)if(Pair.Value.Action=="Move" && Layout.IsValidIndex(Pair.Value.Control))
        return ACEMobile::MovementAxes(Pair.Value.Point-Pair.Value.Start,Layout[Pair.Value.Control].Size*.5f);
    return FVector2D::ZeroVector;
}
void UACEMobileWidget::MovementCommand(float& Forward,float& Strafe,float& Turn,bool& bRun)const
{
    Forward=Strafe=Turn=0;bRun=true;
    if(IsBlockingMovement())return;
    bool bStick=false;
    for(const auto& Pair:Fingers)if(Pair.Value.Action=="Move" && Layout.IsValidIndex(Pair.Value.Control))
    {ACEMobile::JoystickMovement(Pair.Value.Point-Pair.Value.Start,Layout[Pair.Value.Control].Size*.5f,Forward,Turn,bRun);bStick=true;break;}
    if(!bStick && bAutoRunLocked){Forward=1;bRun=true;}
    // Layouts may still contain the older Turn keys or a Walk button.
    if(Turn==0)Turn=Turning();
    if(IsWalkHeld())bRun=false;
}
bool UACEMobileWidget::IsCombatMode()const
{
    const auto* B=PC?PC->GetActionDeckBinder():nullptr;
    return B && B->CombatMode!=1;
}
int32 UACEMobileWidget::MoveControlIndex()const
{return Layout.IndexOfByPredicate([](const auto& C){return C.Id=="Move";});}
TArray<FName> UACEMobileWidget::HeaderButtons()const
{
    TArray<FName> Names={"Chat","Inventory","Map"};
    // iPhone builds stage no community plugins; hide an empty Plugins page.
    if(!ACEMobile::PluginsHidden())if(auto* Host=GetGameInstance()?GetGameInstance()->GetSubsystem<UACEPluginSubsystem>():nullptr)if(!Host->Plugins.IsEmpty())Names.Add("Plugins");
    Names.Add("Menu");
    return Names;
}
float UACEMobileWidget::Turning()const
{
    if(IsBlockingMovement())return 0;
    for(const auto& Pair:Fingers)if(Pair.Value.Action=="Turn" && Layout.IsValidIndex(Pair.Value.Control))
    {
        if(!ACEMobile::HitControl(Layout[Pair.Value.Control],ViewSize,Pair.Value.Point))return 0;
        const double X=Pair.Value.Point.X-Layout[Pair.Value.Control].Position.X*ViewSize.X;
        return FMath::Abs(X)<Layout[Pair.Value.Control].Size/10.f?0.f:X<0?-1.f:1.f;
    }
    return 0;
}
FVector2D UACEMobileWidget::ConsumeLook(){const auto D=LookDelta;LookDelta=FVector2D::ZeroVector;return D;}
void UACEMobileWidget::SurfaceResized(FVector2D Size)
{
    if(Size.Equals(ViewSize,.5f))return;
    CancelTouches();ViewSize=Size;FitControls();
}
void UACEMobileWidget::SaveLayout()
{
    if(!Settings)return;
    bool Changed=false;
    for(const auto& Control:Layout)
    {
        auto* Preferred=Settings->Controls.FindByPredicate([&](const auto& C){return C.Id==Control.Id;});
        if(!Preferred){Settings->Controls.Add(Control);Changed=true;continue;}
        const auto* Before=FittedLayout.FindByPredicate([&](const auto& C){return C.Id==Control.Id;});
        // Persist only the fields the user changed. Fitting controls around a
        // panel or foldable screen must not rewrite the preferred layout.
        if(!Before || Control.Action!=Before->Action){Preferred->Action=Control.Action;Changed=true;}
        if(!Before || !Control.Position.Equals(Before->Position,1.e-6)){Preferred->Position=Control.Position;Changed=true;}
        if(!Before || Control.Size!=Before->Size){Preferred->Size=Control.Size;Changed=true;}
        if(!Before || Control.bVisible!=Before->bVisible){Preferred->bVisible=Control.bVisible;Changed=true;}
    }
    FittedLayout=Layout;
    if(Changed)Settings->SaveConfig();
}
FName UACEMobileWidget::HeaderAt(FVector2D P)const
{
    if(P.Y<HudTop-10 || P.Y>HudTop+HeaderSize+10)return NAME_None;
    if(bEditing)
    {
        if(P.X<150)return "Done";
        if(P.X<310)return "Rebind";
        if(P.X<470)return "Resize";
        if(P.X>ViewSize.X-160)return "Reset";
        return NAME_None;
    }
    // Right-aligned round buttons (see Paint) with 64-unit (44 pt) touch targets.
    const auto Names=HeaderButtons();
    for(int32 I=0;I<Names.Num();++I)
    {const FVector2D C(ViewSize.X-HeaderPitch*(Names.Num()-I)+HeaderSize*.5f,HudTop+HeaderSize*.5f);if(FVector2D::Distance(P,C)<=32)return Names[I];}
    return NAME_None;
}
FReply UACEMobileWidget::TouchBegin(int32 Finger,FVector2D Point,FVector2D Absolute)
{
    if(!Panel.IsNone() || Fingers.Contains(Finger))return FReply::Handled();
    FFinger F;F.Start=F.Point=Point;F.Absolute=Absolute;F.StartTime=FPlatformTime::Seconds();F.Action=HeaderAt(Point);
    if(F.Action.IsNone())
    {
        if(!bWheel && !bEditing)
        {
            if(FVector2D::Distance(Point,RadarCenter())<=RadarRadius()+4)F.Action="Radar";
            else if(Client && Client->GetSelectedObject().Guid && TargetBarRect().ContainsPoint(Point))F.Action="TargetBar";
            else if(!bLogOpen && FeedRect().ContainsPoint(Point))F.Action="Feed";
            else if(IsLowHealth() && HealChipRect().ContainsPoint(Point))F.Action="Heal";
            else if(BuffChipRect().ContainsPoint(Point) && !BuffStrip().IsEmpty())F.Action="BuffChip";
            else if((F.Slot=SpellRowAt(Point))!=INDEX_NONE)F.Action="SpellRow";
            if(!F.Action.IsNone()){Fingers.Add(Finger,F);return FReply::Handled();}
        }
        if(bWheel)F.Action="Wheel";
        else for(int32 I=Layout.Num()-1;I>=0;--I)
        {
            const auto& C=Layout[I];
            // The joystick is handled below (fixed in place, slightly larger touch area).
            if(!C.bVisible || (!bEditing && (C.Id=="Move" || !IsControlShown(C))) || !ACEMobile::HitControl(C,ViewSize,Point))continue;
            // A second finger cannot take over a held joystick or button.
            if(Algo::AnyOf(Fingers,[I](const auto& V){return V.Value.Control==I;}))return FReply::Handled();
            F.Control=I;F.Action=C.Action;if(bEditing)SelectedControl=I;break;
        }
        // Fixed joystick: it stays at its place (movable in Edit layout) so the rest of
        // the left side stays free for the world. The stick centre is the control centre;
        // the touch area is a little larger than the drawn ring.
        const int32 Stick=MoveControlIndex();
        if(F.Action.IsNone() && !bEditing && !bWheel && Stick!=INDEX_NONE && Layout[Stick].bVisible
            && FVector2D::Distance(Point,Layout[Stick].Position*ViewSize)<=Layout[Stick].Size*.62f
            && !Algo::AnyOf(Fingers,[](const auto& V){return V.Value.Action=="Move";}))
        {F.Action="Move";F.Control=Stick;F.Start=Layout[Stick].Position*ViewSize;bAutoRunLocked=false;AutoRunHoldStart=0;}
        if(F.Action.IsNone())F.Action="Look";
    }
    Fingers.Add(Finger,F);
    if(F.Action=="Attack" && !bEditing)AttackPress();
    return FReply::Handled();
}
FReply UACEMobileWidget::TouchMove(int32 Finger,FVector2D Point)
{
    auto* F=Fingers.Find(Finger);if(!F)return FReply::Handled();
    if(FVector2D::Distance(F->Start,Point)>10)F->Moved=true;
    if(bEditing && Layout.IsValidIndex(F->Control))
    {
        const auto P=Point/ViewSize;
        if(ACEMobile::CanPlace(Layout,F->Control,P,Layout[F->Control].Size,ViewSize,ControlsTop))Layout[F->Control].Position=P;
    }
    else if(!IsBlockingMovement() && !bWheel && F->Action=="Look" && F->Moved)
    {
        // Pinching uses two look fingers only; movement/button fingers never
        // become pinch endpoints or alter a camera gesture's ownership.
        const FFinger* Other=nullptr;
        for(const auto& Pair:Fingers)if(Pair.Key!=Finger && Pair.Value.Action=="Look"){Other=&Pair.Value;break;}
        if(Other && PC)
        {
            const double Change=FVector2D::Distance(Point,Other->Point)-FVector2D::Distance(F->Point,Other->Point);
            PC->ApplyCameraWheelZoom(Change*.02f);
            for(auto& Pair:Fingers)if(Pair.Value.Action=="Look")Pair.Value.Moved=true;
        }
        else
        {
            // A drag that starts mostly up/down (or sideways) stays on that axis, so
            // levelling the view doesn't also turn you.
            const FVector2D Total=Point-F->Start;
            if(F->LookAxis==0 && Total.Size()>18)F->LookAxis=FMath::Abs(Total.Y)>1.7*FMath::Abs(Total.X)?3:FMath::Abs(Total.X)>1.7*FMath::Abs(Total.Y)?2:1;
            FVector2D D(Point.X-F->Point.X,F->Point.Y-Point.Y);
            if(F->LookAxis==2)D.Y=0;else if(F->LookAxis==3)D.X=0;
            LookDelta+=D*Settings->LookSensitivity;
        }
    }
    F->Point=Point;return FReply::Handled();
}
FReply UACEMobileWidget::TouchEnd(int32 Finger,FVector2D Point,FVector2D Absolute)
{
    const auto* Found=Fingers.Find(Finger);if(!Found)return FReply::Handled();
    const FFinger F=*Found;Fingers.Remove(Finger);
    if(bEditing && F.Control!=INDEX_NONE){SaveLayout();return FReply::Handled();}
    if(F.Action=="Wheel" && bWheel)
    {
        if(Point.Y>ViewSize.Y-62)
        {
            const double X=Point.X-ViewSize.X/2;
            if(X>=-320 && X<=-120)WheelPage=FMath::Max(0,WheelPage-1);
            else if(X>=120 && X<=320)WheelPage=FMath::Min(FMath::Max(0,(WheelSpells.Num()-1)/WheelCount),WheelPage+1);
            else if(X>=-100 && X<=100){bWheel=false;CancelTouches();}
        }
        else if(Point.Y>=84 && Point.Y<140)
        {
            const int32 Tab=FMath::Clamp(FMath::FloorToInt((Point.X-(ViewSize.X-640)/2)/80),0,7);
            if(Point.X>=(ViewSize.X-640)/2 && Point.X<=(ViewSize.X+640)/2){Client->SetActiveSpellBar(Tab);WheelPage=0;RefreshWheel();}
        }
        else
        {
            const int32 Count=FMath::Clamp(WheelSpells.Num()-WheelPage*WheelCount,0,WheelCount);
            const int32 I=ACEMobile::WheelIndex(Point-FVector2D(ViewSize.X/2,FMath::Max(300.,ViewSize.Y*.5)),Count,60,165);
            if(I!=INDEX_NONE && WheelSpells.IsValidIndex(WheelPage*WheelCount+I))
            {SelectedSpell=WheelSpells[WheelPage*WheelCount+I];if(auto* B=PC->GetActionDeckBinder())B->SelectVRSpell(SelectedSpell);bWheel=false;CancelTouches();}
        }
        return FReply::Handled();
    }
    if(F.Action=="Radar")
    {
        if(!F.Moved && Client){if(const int32 Guid=RadarBlipAt(Point)){Client->SelectObject(Guid);TapRingPoint=Point;TapRingTime=FPlatformTime::Seconds();NextPresentationRefresh=0;}}
        return FReply::Handled();
    }
    if(F.Action=="TargetBar")
    {
        // Swipe the target bar to cycle nearby objects.
        // Swipe or tap the arrows to cycle targets; tap the middle for details.
        const double DX=Point.X-F.Start.X;
        const FSlateRect Bar=TargetBarRect();
        int32 Step=0;
        if(FMath::Abs(DX)>30)Step=DX<0?1:-1;
        else if(!F.Moved && Point.X<Bar.Left+TargetArrowWidth)Step=-1;
        else if(!F.Moved && Point.X>Bar.Right-TargetArrowWidth)Step=1;
        if(Step && PC){AnimTargetDir=float(Step);PC->MobileAction(Step>0?"Next target":"Previous target");ACEMobileKit::Haptic(ACEMobileKit::EHaptic::Selection);NextPresentationRefresh=0;}
        else if(!F.Moved)OpenPanel("Inspect");
        return FReply::Handled();
    }
    if(F.Action=="Feed"){if(!F.Moved)SetLogOpen(true);return FReply::Handled();}
    if(F.Action=="Heal"){UseHealingKit();return FReply::Handled();}
    if(F.Action=="BuffChip"){OpenPanel("Buffs");return FReply::Handled();}
    if(F.Action=="SpellRow")
    {
        // Swipe the row to page; tap a spell to cast it (and make it the Attack spell).
        const double DX=Point.X-F.Start.X;
        if(FMath::Abs(DX)>40)SpellRowPage=FMath::Max(0,SpellRowPage+(DX<0?1:-1));
        else {const auto Row=SpellRow();if(Row.IsValidIndex(F.Slot))CastSpell(Row[F.Slot]);}
        return FReply::Handled();
    }
    if(F.Action=="Attack" && !bEditing){AttackRelease();return FReply::Handled();}
    if(F.Action=="Consumed")return FReply::Handled();
    if(F.Action=="Look")
    {
        if(!F.Moved && !IsBlockingMovement() && PC)
        {
            // Tap selects (with a short ring as feedback). A double tap uses the
            // object, like a retail double-click, or resets the camera on empty ground.
            const double Now=FPlatformTime::Seconds();
            if(Now-LastTapTime<.32 && FVector2D::Distance(Point,LastTapPoint)<48)
            {LastTapTime=-100;if(PC->MobileSelectAt(Absolute))PC->MobileAction("Use");else PC->MobileResetCamera();}
            else {LastTapTime=Now;LastTapPoint=Point;PC->MobileSelectAt(Absolute);}
            TapRingPoint=Point;TapRingTime=Now;NextPresentationRefresh=0;
        }
        return FReply::Handled();
    }
    if(F.Action=="Move" || F.Action=="Turn" || F.Action=="Jump" || F.Action=="Walk")return FReply::Handled();
    // Swipe the hotkey row sideways to change the hotkey page.
    if(F.Action.ToString().StartsWith(TEXT("Hotkey ")) && Settings && Settings->HotkeySets.Num()>1 && FMath::Abs(Point.X-F.Start.X)>40)
    {
        const int32 N=Settings->HotkeySets.Num();
        Settings->ActiveHotkeySet=(Settings->ActiveHotkeySet+(Point.X<F.Start.X?1:N-1))%N;Settings->SaveConfig();
        ACEMobileKit::Haptic(ACEMobileKit::EHaptic::Selection);NextPresentationRefresh=0;
        HotkeyPagedAt=FPlatformTime::Seconds();HotkeyPageDir=Point.X<F.Start.X?1.f:-1.f;
        return FReply::Handled();
    }
    const bool StillInside=F.Control!=INDEX_NONE?Layout.IsValidIndex(F.Control) && ACEMobile::HitControl(Layout[F.Control],ViewSize,Point):HeaderAt(Point)==F.Action;
    if(StillInside)Action(F.Action);
    return FReply::Handled();
}
void UACEMobileWidget::RefreshWheel()
{
    WheelSpells=Client->GetSpellBar(Client->GetActiveSpellBar()).FilterByPredicate([](int32 S){return S!=0;});
    WheelPage=FMath::Clamp(WheelPage,0,FMath::Max(0,(WheelSpells.Num()-1)/WheelCount));
    WheelIcons.Reset();if(auto* R=Client->GetUIResourceResolver())for(int32 Spell:WheelSpells)WheelIcons.Add(R->ResolveSpellIcon(Spell));
}
void UACEMobileWidget::Action(FName Name)
{
    if(Name=="Chat"){SetLogOpen(!bLogOpen);return;}
    if(Name=="Buffs" || Name=="Quick"){OpenPanel(Name);return;}
    if(Name.ToString().StartsWith(TEXT("Hotkey "))){RunHotkey(FCString::Atoi(*Name.ToString().Mid(7))-1);return;}
    if(Name=="Heal"){UseHealingKit();return;}
    if(Name=="Height")
    {
        // One button cycles High -> Medium -> Low (ACEAttackHeight 1..3).
        if(auto* B=PC?PC->GetActionDeckBinder():nullptr){B->CombatAttackHeight=B->CombatAttackHeight>=3?1:B->CombatAttackHeight+1;NextPresentationRefresh=0;}
        return;
    }
    if(Name=="Menu" || Name=="Inventory" || Name=="Plugins" || Name=="Inspect" || Name=="Map"){OpenPanel(Name);return;}
    if(Name=="Done"){bEditing=false;SaveLayout();CancelTouches();return;}
    if(Name=="Reset"){Settings->ResetLayout();Settings->SaveConfig();FitControls();SelectedControl=INDEX_NONE;return;}
    if(Name=="Rebind" || Name=="Resize"){if(Layout.IsValidIndex(SelectedControl))OpenPanel(Name);return;}
    if(IsBlockingMovement())return;
    if(Name=="Spell wheel"){bWheel=!bWheel;WheelPage=0;RefreshWheel();CancelTouches();return;}
    if(PC)PC->MobileAction(Name,SelectedSpell);
    NextPresentationRefresh=0;
}
void UACEMobileWidget::OpenPanel(FName Page)
{
    // Chat is the feed expanded in place, not a sheet.
    if(Page=="Chat"){if(!Panel.IsNone())ClosePanel();SetLogOpen(true);return;}
    // Equipment is part of Inventory (worn items show when nothing is selected).
    if(Page=="Equipment"){InvItem=0;Page="Inventory";}
    // Navigation: from the HUD (or for a modal page) a sheet slides in; inside a sheet
    // a new page is pushed, and opening a page already on the stack goes back to it.
    static const TSet<FName> Modal={"Characters","Confirmation","Create character","Confirm logout"};
    if(Panel.IsNone() || Modal.Contains(Page) || Modal.Contains(Panel))
    {PendingSheetMotion=Panel.IsNone() && PanelCloseAt<=0?2:0;PanelStack={Page};}
    else if(Page!=Panel)
    {
        const int32 Index=PanelStack.Find(Page);
        if(Index!=INDEX_NONE){PanelStack.SetNum(Index+1);PendingSheetMotion=-1;}
        else{PanelStack.Add(Page);PendingSheetMotion=1;}
    }
    CancelTouches();bWheel=false;Panel=Page;
    if(PC)PC->CancelMobileMovement();
    BuildPanel();
}
void UACEMobileWidget::ClosePanel()
{
    if(Menu)Menu->CancelItemPointer();
    if(Panel=="Book" && Client)Client->ClearBook();
    if(Client && PanelStack.Contains("Fellowship"))Client->SendFellowshipUpdateRequest(false); // stop live fellowship updates
    Panel=NAME_None;PanelStack.Reset();PendingSheetMotion=0;CancelTouches();ChatEntry.Reset();ChatLines.Reset();ChatScroll.Reset();
    // A side sheet slides out to the right first (UpdateMobile clears it afterwards).
    if(!ACEMobile::IsDesktopUI() && PanelHost && SheetSlide && PanelHost->GetVisibility()==EVisibility::Visible)
    {
        ACEMobileKit::DismissSideSheet(SheetSlide);ACEMobileKit::Haptic(ACEMobileKit::EHaptic::Light);
        PanelHost->SetVisibility(EVisibility::HitTestInvisible);PanelCloseAt=FPlatformTime::Seconds()+.22;
    }
    else if(PanelHost){PanelHost->SetContent(SNullWidget::NullWidget);PanelHost->SetVisibility(EVisibility::Collapsed);SheetSlide.Reset();}
    if(PC)PC->RefreshDesktopDisplayInputMode();
}
void UACEMobileWidget::Back()
{
    if(PanelStack.Num()<2){ClosePanel();return;}
    PanelStack.Pop();Panel=PanelStack.Last();PendingSheetMotion=-1;
    CancelTouches();BuildPanel();
}
void UACEMobileWidget::UpdateMobile()
{
    if(!Client || !PC)return;
    if(PanelCloseAt>0 && FPlatformTime::Seconds()>=PanelCloseAt)
    {
        PanelCloseAt=0;
        if(Panel.IsNone() && PanelHost){PanelHost->SetContent(SNullWidget::NullWidget);PanelHost->SetVisibility(EVisibility::Collapsed);SheetSlide.Reset();}
    }
    if(!Creation && CreationActor)ReleaseCharacterPreview();
    if(Panel=="Create character" && CreationCapture
        && FPlatformTime::Seconds()-LastCreationCapture>=.1)
    {LastCreationCapture=FPlatformTime::Seconds();CreationCapture->CaptureScene();}
    UpdateResume();
    UpdatePreview();
    const auto State=Client->GetSessionState();
    if(LastSession!=int32(State) && State==EACESessionState::InWorld && Settings)
    {
        // Remember the character for "Continue as ..." after the app restarts.
        FACEWorldObject Me;
        if(Client->GetWorldObject(Client->GetPlayerGuid(),Me) && !Me.Name.IsEmpty() && Settings->LastCharacter!=Me.Name){Settings->LastCharacter=Me.Name;Settings->SaveConfig();}
    }
    if(LastSession!=int32(State))
    {
        LastSession=int32(State);CancelTouches();bWheel=bEditing=false;ClosePanel();
        Creation.Reset();ReleaseCharacterPreview();ConfirmationText.Reset();ConfirmationPopupId=0;bBookDirty=false;
        if(State!=EACESessionState::InWorld && Menu){Menu->NativeDestruct();Menu=nullptr;SelectedSpell=0;}
        if(State==EACESessionState::CharacterSelect)OpenPanel("Characters");
        LastVendor=LastContainer=LastTrade=0;
    }
    if(PC->IsWorldTransitionActive())CancelTouches();
    // Mac: a resized window or a new interface size lays the open window out again.
    if(ACEMobile::IsDesktopUI() && !Panel.IsNone() && PanelBuiltSize.X>0 && RootFrame
        && (!PanelBuiltSize.Equals(ViewSize,.5f) || !PanelBuiltScreen.Equals(RootFrame->GetTickSpaceGeometry().GetLocalSize(),.5f))){CloseContextMenu();BuildPanel();}
    if(State==EACESessionState::CharacterSelect && LastRosterSize!=Client->GetCharacters().Num())
    {LastRosterSize=Client->GetCharacters().Num();if(Panel=="Characters")BuildPanel();}
    MonitorMemory();
    UpdateLauncher();
    RefreshCards();
    if(State!=EACESessionState::InWorld){if(bLogOpen)SetLogOpen(false);if(bMenuOpen)CloseContextMenu();return;}
    if(ACEMobile::IsDesktopUI())
    {
        // Mac: the chat stays docked; moving with the keyboard stops a buff queue.
        if(!bLogOpen)SetLogOpen(true);
        const bool Moving=!IsBlockingMovement() && (ACEInputBindings::Down(PC,EKeys::W) || ACEInputBindings::Down(PC,EKeys::S)
            || ACEInputBindings::Down(PC,EKeys::A) || ACEInputBindings::Down(PC,EKeys::D) || ACEInputBindings::Down(PC,EKeys::Q) || ACEInputBindings::Down(PC,EKeys::E));
        UpdateBuffs(Moving);
    }
    else
    {
        UpdateGestures();
        float F=0,R=0,T=0;bool Run=true;MovementCommand(F,R,T,Run);
        UpdateBuffs(F!=0 || R!=0 || T!=0);
    }
    if(!LootQueue.IsEmpty() && FPlatformTime::Seconds()>=NextLootAt && PC)
    {const int32 Item=LootQueue[0];LootQueue.RemoveAt(0);PC->MobilePickupItem(Item);NextLootAt=FPlatformTime::Seconds()+.35;}
    if(bLogOpen && !LayoutShown.Equals(ViewSize,.5f))RebuildLog();
    RefreshLogLines();
    if(FPlatformTime::Seconds()>=NextPresentationRefresh)
    {RefreshHUDPanels();RefreshPresentation();RefreshPluginRail();RefreshChat();NextPresentationRefresh=FPlatformTime::Seconds()+.1;}
    if(Client->GetOpenVendorGuid()!=LastVendor)
    {LastVendor=Client->GetOpenVendorGuid();if(LastVendor)OpenPanel("Vendor");}
    if(Client->GetOpenExternalContainerGuid()!=LastContainer)
    {LastContainer=Client->GetOpenExternalContainerGuid();if(LastContainer)OpenPanel("Loot");}
    if(Client->GetTradePartnerGuid()!=LastTrade)
    {LastTrade=Client->GetTradePartnerGuid();if(LastTrade)OpenPanel("Trade");}
    if(bBookDirty)
    {
        bBookDirty=false;
        if(Client->GetSession()->GetBookInfo().bOpen)OpenPanel("Book");
    }
    if(auto* B=PC->GetActionDeckBinder())
    {
        FString Prompt=B->ServerConfirmPrompt;
        uint64 PopupId=0;
        if(B->ManaStoneConfirmSource)
        {
            FACEWorldObject Target;Client->GetWorldObject(B->ManaStoneConfirmTarget,Target);
            Prompt=FString::Printf(TEXT("Destroy %s and drain its mana into this stone?"),*Target.Name);
        }
        if(Prompt.IsEmpty()){Prompt=B->ServerPopupPrompt;PopupId=B->ServerPopupId;}
        if(!Prompt.IsEmpty() && (Panel!="Confirmation" || Prompt!=ConfirmationText || PopupId!=ConfirmationPopupId))
        {ConfirmationText=Prompt;ConfirmationPopupId=PopupId;OpenPanel("Confirmation");}
        else if(Prompt.IsEmpty() && Panel=="Confirmation"){ConfirmationText.Reset();ConfirmationPopupId=0;ClosePanel();}
    }
    if(Menu && !Panel.IsNone())Menu->RefreshIfDirty();
    // Kit sheets that show live data rebuild when it changes.
    if(!Panel.IsNone())
    {
        uint64 Key=0;
        if(Panel=="Inventory")
        {
            const auto V=Client->GetPlayerVitals();
            Key=HashCombine(GetTypeHash(Client->GetSession()?Client->GetSession()->GetInventoryDataRevision():0),HashCombine(GetTypeHash(V.AvailableExperience),GetTypeHash(V.AvailableSkillCredits)));
            Key=HashCombine(Key,GetTypeHash(Client->GetSelectedObject().Guid)); // the card's "Give to <target>"
        }
        // Not the inventory revision: it also moves on every owned item's mana tick.
        else if(Panel=="Character")Key=CharacterKey();
        else if(Panel=="Loot")Key=LootKey();
        else Key=HashCombine(HashCombine(RefreshKeyInspect(Panel),RefreshKeyTrade(Panel)),HashCombine(RefreshKeySocial(Panel),RefreshKeySettings(Panel)));
        if(Key!=KitRefreshKey)
        {
            const bool First=KitRefreshKey==0;KitRefreshKey=Key;
            // Inventory: rebuild only when the packs, items or worn set changed; else just the card.
            if(!First && Key)
            {
                if(Panel=="Inventory" && InvCardHost.IsValid() && InventoryLayoutKey()==InvLayoutKey)RefreshInventoryCard();
                else BuildPanel();
            }
        }
    }
    else KitRefreshKey=0;
    if(Panel=="Chat")RefreshChat();
    // Session validates casts. Do not copy the whole spellbook every frame.
}
void UACEMobileWidget::MonitorMemory()
{
    const double Now=FPlatformTime::Seconds();
    if(Now<NextMemoryCheck)return;
    NextMemoryCheck=Now+1;
    // On iOS AvailablePhysical is os_proc_available_memory(): what is left before
    // the system stops the app. That stop leaves no crash report or log line.
    const auto Stats=FPlatformMemory::GetStats();
    const int64 UsedMB=int64(Stats.UsedPhysical>>20),PeakMB=int64(Stats.PeakUsedPhysical>>20),FreeMB=int64(Stats.AvailablePhysical>>20);
    if(Now>=NextMemoryLog)
    {NextMemoryLog=Now+10;UE_LOG(LogTemp,Log,TEXT("Mobile memory: used %lld MB, peak %lld MB, available %lld MB"),UsedMB,PeakMB,FreeMB);}
    if(FreeMB>0 && FreeMB<450 && Now-LastMemoryTrim>5)
    {
        LastMemoryTrim=Now;
        if(auto* Dat=GetGameInstance()?GetGameInstance()->GetSubsystem<UACEDatSubsystem>():nullptr)Dat->TrimMemoryCaches();
        UE_LOG(LogTemp,Warning,TEXT("Mobile memory low (%lld MB available): trimmed DAT caches"),FreeMB);
    }
}
void UACEMobileWidget::UpdateGestures()
{
    const double Now=FPlatformTime::Seconds();
    if(IsBlockingMovement() || bWheel){AutoRunHoldStart=0;return;}
    bool Rim=false;int32 LongPress=INDEX_NONE;FName OpenAfter;
    const int32 Stick=MoveControlIndex();
    for(auto& Pair:Fingers)
    {
        auto& F=Pair.Value;
        if(F.Action=="Move" && Stick!=INDEX_NONE){Rim=ACEMobile::JoystickAtTopRim(F.Point-F.Start,Layout[Stick].Size*.5f);continue;}
        if(F.Moved || Now-F.StartTime<.55)continue;
        if(F.Action=="Look")LongPress=Pair.Key;
        // Long press: enlarge the radar; appraise the target; list actions for Use; quick menu on Menu.
        else if(F.Action=="Radar"){RadarExpandedUntil=Now+6;F.Moved=true;}
        else if(F.Action=="TargetBar"){F.Action="Consumed";OpenAfter="Inspect";}
        else if(F.Action=="Use" && F.Control!=INDEX_NONE){F.Action="Consumed";OpenAfter="Actions";}
        else if(F.Action=="Spell wheel" && F.Control!=INDEX_NONE){F.Action="Consumed";OpenAfter="Buffs";}
        else if(F.Action.ToString().StartsWith(TEXT("Hotkey ")) && F.Control!=INDEX_NONE)
        {AssignSlot=FCString::Atoi(*F.Action.ToString().Mid(7))-1;F.Action="Consumed";OpenAfter="Assign hotkey";}
        else if(F.Action=="Menu" && F.Control==INDEX_NONE){F.Action="Consumed";OpenAfter="Quick";}
    }
    for(const auto& Pair:Fingers)if(Pair.Value.Action=="Radar")RadarExpandedUntil=FMath::Max(RadarExpandedUntil,FPlatformTime::Seconds()<RadarExpandedUntil?Now+3:0.0);
    if(!OpenAfter.IsNone()){OpenPanel(OpenAfter);return;}
    // Auto-run: stick held at the top rim for one second. A lock stays until
    // the joystick zone is touched again (or a panel opens).
    if(Rim){if(AutoRunHoldStart<=0)AutoRunHoldStart=Now;else if(Now-AutoRunHoldStart>=1)bAutoRunLocked=true;}
    else AutoRunHoldStart=0;
    // Long press on an object appraises it (the touch version of right-click identify).
    if(LongPress!=INDEX_NONE && PC)
    {
        auto& F=Fingers[LongPress];F.Moved=true;
        if(PC->MobileSelectAt(F.Absolute)){TapRingPoint=F.Point;TapRingTime=Now;OpenPanel("Inspect");}
    }
}
void UACEMobileWidget::Rebind(FName Name)
{if(Layout.IsValidIndex(SelectedControl) && Layout[SelectedControl].Id!="Move" && Layout[SelectedControl].Id!="Turn"){Layout[SelectedControl].Action=Name;SaveLayout();}ClosePanel();}
void UACEMobileWidget::BuildPanel()
{
    if(!PanelHost || !Client)return;
    RefreshPresentation();
    auto Content=SNew(SVerticalBox);
    const FName Page=Panel;
    if(Page.ToString().StartsWith(TEXT("Plugin:")))
    {
        const FString Id=Page.ToString().Mid(7);
        Content->AddSlot().AutoHeight().Padding(4)[Button(WantsHUDPlugin(Id)?TEXT("On screen — hide panel"):TEXT("Show this plugin on screen"),[this,Id](){ToggleHUDPlugin(Id);BuildPanel();})];
    }
    FString Title=Page.ToString();
    if(Page=="Confirmation" && ConfirmationPopupId)Title=TEXT("Message");
    else if(Page=="Characters")Title=TEXT("Choose a character");
    else if(Page=="Confirm logout")Title=TEXT("Log out?");
    else if(Page=="Quick")Title=TEXT("Travel and emotes");
    if(Title.StartsWith(TEXT("Plugin:")))if(auto* Host=GetGameInstance()->GetSubsystem<UACEPluginSubsystem>())
        for(const auto& Plugin:Host->Plugins)if(Plugin->Id==Title.Mid(7)){Title=Plugin->DisplayTitle();break;}
    // The sheet's close button: some pages step back instead of closing.
    TFunction<void()> CloseSheet=[this,Page]()
    {
        if(Page=="Characters")Client->Logout();
        else if(Page=="Confirmation")ResolveConfirmation(false);
        else if(Page=="Create character"){if(!Client->GetSession()->IsCharacterCreationPending()){Creation.Reset();OpenPanel("Characters");}}
        else ClosePanel();
    };
    const bool bModalPage=Page=="Characters" || Page=="Confirmation" || Page=="Create character" || Page=="Confirm logout";
    // Character creation and the launcher (accounts, worlds, game files, then characters):
    // full-screen kit screens over the retail launcher art, on iPhone and the Mac.
    if(Page=="Create character")
    {
        FString Subtitle;TSharedPtr<SWidget> Accessory;
        TSharedPtr<SWidget> Creator=BuildCreatorPage(Subtitle,Accessory);
        ShowCreatorScreen(TEXT("Create a character"),Subtitle,Creator.ToSharedRef(),Accessory);
        return;
    }
    if(IsLauncherPage(Page) || Page=="Characters")
    {
        FString Subtitle;TSharedPtr<SWidget> Accessory;
        TSharedPtr<SWidget> Screen=Page=="Characters"?BuildKitPage(Page,Subtitle,Accessory):BuildLauncherPage(Page,Subtitle,Accessory);
        static const TMap<FName,FString> Titles={{"Launcher",TEXT("Play")},{"Account",TEXT("Account")},{"Worlds",TEXT("Worlds")},{"World",TEXT("World")},
            {"Directory",TEXT("Public worlds")},{"Game files",TEXT("Game files")},{"Updates",TEXT("Updates")},{"Characters",TEXT("Choose a character")}};
        if(Screen){ShowLauncherScreen(Titles.FindRef(Page),Subtitle,Screen.ToSharedRef(),Accessory);return;}
    }
    // Mac pages (game menu, keyboard shortcuts, interface).
    if(ACEMobile::IsDesktopUI())
    {
        FString Subtitle;TSharedPtr<SWidget> Accessory;
        if(TSharedPtr<SWidget> Desk=BuildDesktopPage(Page,Subtitle,Accessory))
        {
            const bool bMenu=Page=="Menu";
            ShowSheet(bMenu?TEXT("Asheron's Call"):Page=="Shortcuts"?TEXT("Keyboard shortcuts"):Title,Subtitle,Desk.ToSharedRef(),CloseSheet,Accessory,false,bMenu,bMenu,true);
            return;
        }
    }
    // Pages rebuilt with the kit get the sheet directly (no legacy scaling).
    {
        FString Subtitle;TSharedPtr<SWidget> Accessory;
        bKitWide=false;bKitNoScroll=false;
        if(TSharedPtr<SWidget> Kit=BuildKitPage(Page,Subtitle,Accessory))
        {
            const bool bAlert=Page=="Confirmation" || Page=="Confirm logout";
            const bool bBare=Page=="Map" && !ACEMobile::IsDesktopUI();
            ShowSheet(bBare?FString():Title,bBare?FString():Subtitle,Kit.ToSharedRef(),CloseSheet,Accessory,bKitWide,bModalPage,bAlert,!bKitNoScroll,Page=="Characters");
            return;
        }
    }
    auto Body=SNew(SVerticalBox);
    auto Scroll=SNew(SScrollBox)+SScrollBox::Slot()[Body];
    Content->AddSlot().FillHeight(1).Padding(8)[Scroll];
    if(Page=="Menu")
    {
        auto Grid=ACEMobileKit::WrapBox(TEXT("MenuGrid"));
        const bool HasPlugins=HeaderButtons().Contains("Plugins");
        for(FName P:{FName("Inventory"),FName("Inspect"),FName("Equipment"),FName("Spellbook"),FName("Hotbars"),FName("Character"),FName("Fellowship"),FName("Allegiance"),FName("Map"),FName("Loot"),FName("Vendor"),FName("Trade"),FName("Salvage"),FName("Plugins"),FName("Options"),FName("Chat"),FName("Touch settings"),FName("Video"),FName("Combat settings"),FName("Buffs"),FName("Quick"),FName("Search"),FName("Cheats")})
            if(P!="Plugins" || HasPlugins)Grid->AddSlot().Padding(4)[SNew(SBox).WidthOverride(210)[MenuTile(P,[this,P](){OpenPanel(P);})]];
        Body->AddSlot().AutoHeight()[Grid];
        Body->AddSlot().AutoHeight().Padding(4)[Button(TEXT("Edit control layout"),[this](){ClosePanel();bEditing=true;SelectedControl=0;CancelTouches();})];
        Body->AddSlot().AutoHeight().Padding(4)[Button(TEXT("Log out"),[this](){OpenPanel("Confirm logout");})];
        Body->AddSlot().AutoHeight().Padding(8)[Text(TEXT("Joystick (bottom left): small push walks, full push runs; left/right turns. Hold it at the top for one second to auto-run; touch the joystick again to stop. Move it with Edit control layout.\nText: the newest lines show top left; tap them (or Chat) for the full log with tabs and a text field. Speech and tells stay as a card until tapped.\nRadar (top right): tap a dot to select it, long-press to enlarge. Target bar: swipe to cycle targets, long-press to appraise. Long-press Use for all actions, Menu for recalls and emotes.\nRight side: drag to turn the camera, pinch to zoom. Tap an object to select it, double-tap to use it, long-press to appraise. Double-tap empty ground to reset the camera.\nWar / Peace switches between the explore and combat buttons."))];
    }
    else if(Page=="Plugins")
    {
        Body->AddSlot().AutoHeight().Padding(8)[Text(TEXT("Installed plugins — enable a plugin, then open its controls here."),20)];
        if(auto* Host=GetGameInstance()->GetSubsystem<UACEPluginSubsystem>())for(const auto& Plugin:Host->Plugins)
        {
            const FString Id=Plugin->Id;
            Body->AddSlot().AutoHeight().Padding(4,8)[SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8)[SNew(SBox).WidthOverride(42).HeightOverride(42)[SNew(SACEPluginBadge).Plugin(Plugin)]]
                +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(8)[SNew(SVerticalBox)
                    +SVerticalBox::Slot().AutoHeight()[Text(Plugin->DisplayTitle(),22)]
                    +SVerticalBox::Slot().AutoHeight()[Text(Plugin->Description,16)]]
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4)[Button(Plugin->Enabled?TEXT("Disable"):TEXT("Enable"),[this,Host,Id,Enable=!Plugin->Enabled](){Host->SetEnabled(Id,Enable);BuildPanel();},true,18)]
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4)[Button(TEXT("Open"),[this,Id](){OpenPanel(FName(*(TEXT("Plugin:")+Id)));},Plugin->Enabled,18)]];
        }
    }
    else if(Page.ToString().StartsWith(TEXT("Plugin:")))
    {
        Body->AddSlot().AutoHeight().Padding(4)[Button(TEXT("Back to plugins"),[this](){OpenPanel("Plugins");})];
        if(auto* Host=GetGameInstance()->GetSubsystem<UACEPluginSubsystem>())
            Body->AddSlot().AutoHeight().Padding(4)[Host->MakePanel(Page.ToString().Mid(7))];
    }
    else if(Page=="Actions")
    {
        // Long press on Use: every action for the selected object.
        FACEWorldObject O;
        if(!Client->GetWorldObject(Client->GetSelectedObject().Guid,O))Body->AddSlot().AutoHeight().Padding(8)[Text(TEXT("Nothing is selected. Tap an object first."))];
        else
        {
            auto* B=PC->GetActionDeckBinder();
            Body->AddSlot().AutoHeight().Padding(8)[Text(O.Name,26)];
            auto Grid=ACEMobileKit::WrapBox(TEXT("TargetActions"));
            auto Add=[&](const FString& Label,TFunction<void()> Do){Grid->AddSlot().Padding(4)[SNew(SBox).WidthOverride(280)[Button(Label,MoveTemp(Do))]];};
            Add(UseLabel(),[this](){ClosePanel();PC->MobileAction("Use");});
            if(O.IsWorldLootable())Add(TEXT("Pick up"),[this](){ClosePanel();PC->MobileAction("Pick up");});
            Add(TEXT("Appraise"),[this](){OpenPanel("Inspect");});
            if(B && (O.ItemType & ACEItemType::Creature) && O.IsAttackable() && !O.bIsPlayer)
                Add(TEXT("Attack (war mode)"),[this,B](){ClosePanel();if(B->CombatMode==1)B->ToggleCombatModeHotkey();});
            if(O.bIsPlayer || ((O.ItemType & ACEItemType::Creature) && !O.IsAttackable()))
                Add(TEXT("Give an item"),[this](){OpenPanel("Inventory");LocalLine(TEXT("Choose the item, then tap Give. Your target is listed first."));});
            Add(TEXT("Deselect"),[this](){ClosePanel();Client->SelectObject(0);});
            Body->AddSlot().AutoHeight()[Grid];
        }
    }
    else if(Page=="Assign hotkey")BuildAssignPage(Body);
    else if(Page=="Compare")BuildComparePage(Body);
    else if(Page=="Search")BuildSearchPage(Body);
    else if(Page=="Buffs")
    {
        // Buff panel: spell tabs, time left per spell, Buff all / Refresh with normal casting.
        auto Tabs=SNew(SHorizontalBox);
        for(int32 I=0;I<8;++I)Tabs->AddSlot().FillWidth(1).Padding(2)[Button(FString::Printf(TEXT("%s%d"),Client->GetActiveSpellBar()==I?TEXT("• "):TEXT(""),I+1),[this,I](){Client->SetActiveSpellBar(I);if(auto* B=PC->GetActionDeckBinder())B->SetCombatSpellBar(I);BuildPanel();},true,18)];
        Body->AddSlot().AutoHeight()[Tabs];
        auto Actions=SNew(SHorizontalBox);
        Actions->AddSlot().FillWidth(1).Padding(3)[Button(TEXT("Buff all"),[this](){StartBuffs(false);ClosePanel();})];
        Actions->AddSlot().FillWidth(1).Padding(3)[Button(TEXT("Refresh (< 5 min)"),[this](){StartBuffs(true);ClosePanel();})];
        if(!BuffQueue.IsEmpty())Actions->AddSlot().FillWidth(1).Padding(3)[Button(TEXT("Stop"),[this](){StopBuffs(TEXT("stopped"));BuildPanel();})];
        Body->AddSlot().AutoHeight()[Actions];
        auto Grid=ACEMobileKit::WrapBox(TEXT("BuffGrid"));
        auto* Dat=GetGameInstance()->GetSubsystem<UACEDatSubsystem>();
        for(int32 Spell:Client->GetSpellBar(Client->GetActiveSpellBar()))if(Spell)
        {
            FString Name;uint32 IconId=0;if(Dat)Dat->TryGetSpellInfo(uint32(Spell),Name,IconId);
            const double Left=BuffRemaining(Spell);
            const FString Time=Left<0?TEXT("not active"):Left>=1e8?TEXT("permanent"):Left>=3600?FString::Printf(TEXT("%.0fh"),Left/3600):Left>=60?FString::Printf(TEXT("%.0f min"),Left/60):FString::Printf(TEXT("%.0f s"),Left);
            TSharedPtr<FSlateBrush> Brush=MakeShared<FSlateBrush>();Brush->ImageSize=FVector2D(40,40);
            if(auto* Icon=SpellIcon(Spell))Brush->SetResourceObject(Icon);
            const FLinearColor TimeColor=Left<0?FLinearColor(.9f,.45f,.35f):Left<300?FLinearColor(1,.8f,.3f):FLinearColor(.55f,.9f,.6f);
            Grid->AddSlot().Padding(4)[SNew(SBox).WidthOverride(296).HeightOverride(64)[SNew(SButton).IsFocusable(false).TouchMethod(EButtonTouchMethod::PreciseTap)
                .ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).OnClicked_Lambda([this,Spell](){ClosePanel();CastSpell(Spell);return FReply::Handled();})
                [SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(.03f,.05f,.07f)).Padding(6)[SNew(SHorizontalBox)
                    +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(40).HeightOverride(40)[SNew(SImage).Image_Lambda([Brush](){return Brush.Get();})]]
                    +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(8,0,0,0)[SNew(SVerticalBox)
                        +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Name)).Font(FCoreStyle::GetDefaultFontStyle("Bold",16)).ColorAndOpacity(TextColor).OverflowPolicy(ETextOverflowPolicy::Ellipsis)]
                        +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Time)).Font(FCoreStyle::GetDefaultFontStyle("Regular",14)).ColorAndOpacity(TimeColor)]]]]]];
        }
        Body->AddSlot().AutoHeight()[Grid];
        Body->AddSlot().AutoHeight().Padding(8)[Text(TEXT("Tap a spell to cast it. Buff all casts the whole tab in order; Refresh only what has less than 5 minutes left. Moving or attacking stops it. Long-press Spells to open this panel."),17)];
    }
    else if(Page=="Quick")
    {
        // Long press on Menu: travel, sitting and emotes (the design's radial wheel).
        auto* B=PC->GetActionDeckBinder();
        auto Grid=ACEMobileKit::WrapBox(TEXT("QuickGrid"));
        auto Add=[&](const FString& Label,TFunction<void()> Do){Grid->AddSlot().Padding(4)[SNew(SBox).WidthOverride(220)[Button(Label,[this,Do=MoveTemp(Do)](){ClosePanel();Do();})]];};
        Add(TEXT("Lifestone recall"),[this](){Client->SendTeleToLifestone();});
        Add(TEXT("Marketplace recall"),[this](){Client->SendTeleToMarketplace();});
        if(B)
        {
            Add(TEXT("House recall"),[B](){B->DispatchActionDeckCommand(TEXT("/hr"));});
            Add(TEXT("Mansion recall"),[B](){B->DispatchActionDeckCommand(TEXT("/hom"));});
            Add(TEXT("Allegiance hometown"),[B](){B->DispatchActionDeckCommand(TEXT("/ah"));});
            Add(TEXT("Sit"),[B](){B->PlayEmoteHotkey(ACEMotion::Sitting,true);});
            for(const TCHAR* Emote:{TEXT("wave"),TEXT("bow"),TEXT("cheer"),TEXT("laugh"),TEXT("point"),TEXT("shrug"),TEXT("clap"),TEXT("kneel")})
            {
                const FString Pose=FString::Printf(TEXT("*%s*"),Emote);FString Label=Emote;Label[0]=FChar::ToUpper(Label[0]);
                Add(Label,[B,Pose](){B->TrySendChatFromEntry(&Pose);});
            }
        }
        Body->AddSlot().AutoHeight()[Grid];
    }
    else if(Page=="Cheats")
    {
        // ACE admin commands for playtesting. Needs account access level 5.
        auto* B=PC->GetActionDeckBinder();
        Body->AddSlot().AutoHeight().Padding(6)[Text(TEXT("Admin commands for testing. Your account needs access level 5: type  set-accountaccess kc 5  in the ACE server window, then log in again. Results show in the text log."),17)];
        if(B)
        {
            auto Run=[this,B](const FString& Command){B->DispatchActionDeckCommand(Command);ClosePanel();SetLogOpen(true);};
            auto Grid=ACEMobileKit::WrapBox(TEXT("AdminGrid"));
            auto Add=[&](const FString& Label,const FString& Command){Grid->AddSlot().Padding(4)[SNew(SBox).WidthOverride(220)[Button(Label,[Run,Command](){Run(Command);},true,18)]];};
            Add(TEXT("God mode"),TEXT("@god"));Add(TEXT("Back to mortal"),TEXT("@ungod"));
            Add(TEXT("Never die: on"),TEXT("@neversaydie on"));Add(TEXT("Never die: off"),TEXT("@neversaydie off"));
            Add(TEXT("Heal fully"),TEXT("@heal"));Add(TEXT("Buff me (all)"),TEXT("@buff"));Add(TEXT("Run boost"),TEXT("@run on"));
            Add(TEXT("+10 million XP"),TEXT("@grantxp 10000000"));Add(TEXT("+1 billion XP"),TEXT("@grantxp 1000000000"));
            Add(TEXT("Max level (275)"),TEXT("@grantxp 191226310247"));Add(TEXT("Spend all XP"),TEXT("@spendallxp"));
            Add(TEXT("Learn all spells"),TEXT("@addallspells"));
            Add(TEXT("Teleport: Holtburg"),TEXT("@telepoi Holtburg"));Add(TEXT("Teleport: Shoushi"),TEXT("@telepoi Shoushi"));
            Add(TEXT("Teleport: Yaraq"),TEXT("@telepoi Yaraq"));Add(TEXT("List places"),TEXT("@telepoi list"));
            Body->AddSlot().AutoHeight()[Grid];
            auto Field=[&](const FString& Hint,const FString& Prefix,const FString& ButtonLabel)
            {
                auto Value=MakeShared<FString>();
                Body->AddSlot().AutoHeight().Padding(4)[SNew(SHorizontalBox)
                    +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,6,0)[SNew(SBox).MinDesiredHeight(56)[SNew(SEditableTextBox)
                        .Font(FCoreStyle::GetDefaultFontStyle("Regular",22)).HintText(FText::FromString(Hint))
                        .OnTextChanged_Lambda([Value](const FText& T){*Value=T.ToString();})]]
                    +SHorizontalBox::Slot().AutoWidth()[Button(ButtonLabel,[Run,Value,Prefix]()
                    {
                        FString Arg=Value->TrimStartAndEnd();if(Arg.IsEmpty())return;
                        if(Prefix.IsEmpty() && !Arg.StartsWith(TEXT("@")) && !Arg.StartsWith(TEXT("/")))Arg=TEXT("@")+Arg;
                        Run(Prefix+Arg);
                    },true,20)]];
            };
            Field(TEXT("Place name (see List places)"),TEXT("@telepoi "),TEXT("Teleport"));
            Field(TEXT("Item: weenie id or class name, then amount"),TEXT("@ci "),TEXT("Create in bag"));
            Field(TEXT("Any command, e.g. @tele 0x7D640013 [10 10 0]"),FString(),TEXT("Send"));
        }
    }
    else if(Page=="Confirm logout")Body->AddSlot().AutoHeight()[Button(TEXT("Return to character selection"),[this](){ClosePanel();Client->Logout();})];
    else if(Page=="Characters")
    {
        if(!ResumeStatus.IsEmpty())Body->AddSlot().AutoHeight().Padding(8)[Text(ResumeStatus,22)];
        if(Settings && !Settings->LastCharacter.IsEmpty())
            for(const auto& C:Client->GetCharacters())if(C.Name==Settings->LastCharacter && C.DeleteSeconds<=0)
            {Body->AddSlot().AutoHeight().Padding(4,4,4,16)[Button(TEXT("Continue as ")+C.Name,[this,Id=C.CharacterId](){Client->EnterWorld(Id);},true,28)];break;}
        for(const auto& C:Client->GetCharacters())Body->AddSlot().AutoHeight().Padding(4)[Button(C.DeleteSeconds>0?TEXT("Restore ")+C.Name:C.Name,[this,Id=C.CharacterId,Deleted=C.DeleteSeconds>0](){if(Deleted)Client->GetSession()->RestoreCharacter(Id);else Client->EnterWorld(Id);})];
        Body->AddSlot().AutoHeight().Padding(4)[Button(TEXT("Create character"),[this](){StartCharacterCreation();},Client->GetCharacters().Num()<Client->GetSession()->GetCharacterSlotCount())];
        Body->AddSlot().AutoHeight().Padding(4)[Button(TEXT("Back to login"),[this](){Client->Logout();})];
    }
    else if(Page=="Create character")BuildCharacterCreation(Body);
    else if(Page=="Confirmation")
    {
        Body->AddSlot().AutoHeight().Padding(16)[Text(ConfirmationText,26)];
        Body->AddSlot().AutoHeight().Padding(8)[Button(ConfirmationPopupId?TEXT("OK"):TEXT("Yes"),[this](){ResolveConfirmation(true);})];
        if(!ConfirmationPopupId)Body->AddSlot().AutoHeight().Padding(8)[Button(TEXT("No"),[this](){ResolveConfirmation(false);})];
    }
    else if(Page=="Book")
    {
        const auto& Book=Client->GetSession()->GetBookInfo();FACEWorldObject Object;Client->GetWorldObject(Book.BookGuid,Object);
        const int32 Total=FMath::Max(1,Book.NumPages);
        Body->AddSlot().AutoHeight().Padding(8)[Text(FString::Printf(TEXT("%s — %d / %d"),*Object.Name,Book.CurrentPage+1,Total),26)];
        if(!Book.AuthorName.IsEmpty())Body->AddSlot().AutoHeight().Padding(8)[Text(TEXT("By ")+Book.AuthorName)];
        auto Pages=SNew(SHorizontalBox);
        Pages->AddSlot().FillWidth(1).Padding(4)[Button(TEXT("Previous page"),[this,Id=Book.BookGuid,P=Book.CurrentPage](){Client->SendBookPageData(Id,P-1);},Book.CurrentPage>0)];
        Pages->AddSlot().FillWidth(1).Padding(4)[Button(TEXT("Next page"),[this,Id=Book.BookGuid,P=Book.CurrentPage](){Client->SendBookPageData(Id,P+1);},Book.CurrentPage+1<Total)];
        Body->AddSlot().AutoHeight()[Pages];
        const FString BookPageText=Book.Pages.IsValidIndex(Book.CurrentPage)?Book.Pages[Book.CurrentPage]:FString();
        Body->AddSlot().AutoHeight().Padding(12)[Text(Book.HasPageText(Book.CurrentPage)?BookPageText:
            Book.CurrentPage==0 && !Book.Inscription.IsEmpty()?Book.Inscription:
            Book.Pages.IsEmpty()?TEXT("(Blank book)"):TEXT("Waiting for page..."),24)];
    }
    else if(Page=="Combat settings")
    {
        if(auto* B=PC->GetActionDeckBinder())
        {
            Body->AddSlot().AutoHeight().Padding(8)[Text(TEXT("Attack height"))];
            auto Heights=SNew(SHorizontalBox);
            for(int32 I=1;I<=3;++I)Heights->AddSlot().FillWidth(1).Padding(4)[Button(FString(B->CombatAttackHeight==uint32(I)?TEXT("Selected: "):TEXT(""))+(I==1?TEXT("Low"):I==2?TEXT("Medium"):TEXT("High")),[this,B,I](){B->CombatAttackHeight=I;BuildPanel();})];
            Body->AddSlot().AutoHeight()[Heights];
            Body->AddSlot().AutoHeight().Padding(8)[Text(TEXT("Power / accuracy: low to high"))];
            Body->AddSlot().AutoHeight().Padding(16)[SNew(SBox).HeightOverride(56)[SNew(SSlider).Value(B->RequestedAttackPower)
                .OnValueChanged_Lambda([B](float V){B->SetRequestedAttackPower(V);})]];
            Body->AddSlot().AutoHeight().Padding(4)[Button(B->bCombatAutoRepeat?TEXT("Auto repeat: On"):TEXT("Auto repeat: Off"),[this,B](){B->bCombatAutoRepeat=!B->bCombatAutoRepeat;Client->SendSetSingleCharacterOption(0,B->bCombatAutoRepeat);BuildPanel();})];
            Body->AddSlot().AutoHeight().Padding(4)[Button(B->bCombatAutoTarget?TEXT("Auto target: On"):TEXT("Auto target: Off"),[this,B](){B->bCombatAutoTarget=!B->bCombatAutoTarget;Client->SendSetSingleCharacterOption(0x0D,B->bCombatAutoTarget);BuildPanel();})];
        }
    }
    else if(Page=="Touch settings")
    {
        Body->AddSlot().AutoHeight().Padding(8)[Button(Settings->bPinnedChat?TEXT("Chat: Pinned on screen — use full-screen only"):TEXT("Chat: Full-screen — pin on screen"),[this](){SetPinnedChat(!Settings->bPinnedChat);BuildPanel();})];
        Body->AddSlot().AutoHeight().Padding(8)[Text(TEXT("On-screen plugins. Swipe across the panels to see more; tap a panel title to open its full controls."))];
        if(auto* Host=GetGameInstance()->GetSubsystem<UACEPluginSubsystem>())for(const auto& Plugin:Host->Plugins)if(Plugin->Enabled)
            Body->AddSlot().AutoHeight().Padding(4)[Button(Plugin->DisplayTitle()+(WantsHUDPlugin(Plugin->Id)?TEXT(": On screen — hide"):TEXT(": Menu only — show on screen")),[this,Id=Plugin->Id](){ToggleHUDPlugin(Id);BuildPanel();})];
        Body->AddSlot().AutoHeight().Padding(8)[Text(TEXT("Camera sensitivity"))];
        Body->AddSlot().AutoHeight().Padding(16)[SNew(SBox).HeightOverride(56)[SNew(SSlider).MinValue(.05f).MaxValue(.8f).Value(Settings->LookSensitivity)
            .OnValueChanged_Lambda([this](float V){Settings->LookSensitivity=V;Settings->SaveConfig();})]];
        Body->AddSlot().AutoHeight().Padding(8)[Text(TEXT("Control opacity"))];
        Body->AddSlot().AutoHeight().Padding(16)[SNew(SBox).HeightOverride(56)[SNew(SSlider).MinValue(.25f).MaxValue(1.f).Value(Settings->ControlOpacity)
            .OnValueChanged_Lambda([this](float V){Settings->ControlOpacity=V;Settings->SaveConfig();})]];
        Body->AddSlot().AutoHeight().Padding(8)[Button(TEXT("Mirror layout (left / right handed)"),[this](){for(auto& C:Settings->Controls)C.Position.X=1-C.Position.X;Settings->bLeftHanded=!Settings->bLeftHanded;Settings->SaveConfig();FitControls();})];
        Body->AddSlot().AutoHeight().Padding(8)[Button(TEXT("Add a button"),[this](){if(Layout.Num()<20){FACETouchControl C;C.Id=FName(*FString::Printf(TEXT("Extra%d"),Layout.Num()));C.Action="Attack";C.Position={.5f,.5f};Layout.Add(C);SaveLayout();FitControls();SelectedControl=Layout.Num()-1;ClosePanel();bEditing=true;}},Layout.Num()<20)];
        Body->AddSlot().AutoHeight().Padding(8)[Text(TEXT("Edit layout to move buttons. Tap a control, then Rebind or Resize. Overlapping placements are rejected. The menu rail always stays reachable."))];
        for(int32 I=0;I<Layout.Num();++I)if(!Layout[I].bVisible)
            Body->AddSlot().AutoHeight().Padding(4)[Button(TEXT("Show ")+Layout[I].Id.ToString(),[this,I](){Layout[I].bVisible=true;SaveLayout();FitControls();BuildPanel();})];
    }
    else if(Page=="Video")
    {
        if(auto* Video=UGameUserSettings::GetGameUserSettings())
        {
            Body->AddSlot().AutoHeight().Padding(6)[Text(FString::Printf(TEXT("Shadows: %d    Textures: %d    Frame limit: %.0f"),Video->GetShadowQuality(),Video->GetTextureQuality(),Video->GetFrameRateLimit()))];
            auto Choices=[&](const FString& Label,int32 Current,int32 MaxLevel,TFunction<void(int32)> Set)
            {
                Body->AddSlot().AutoHeight().Padding(6)[Text(Label)];auto Row=SNew(SHorizontalBox);
                const TCHAR* Names[]={TEXT("Off / lowest"),TEXT("Low"),TEXT("Medium"),TEXT("High")};
                // Levels above MaxLevel would exceed this phone's memory limit.
                for(int32 I=0;I<4;++I)Row->AddSlot().FillWidth(1).Padding(3)[Button(FString(I==Current?TEXT("• "):TEXT(""))+Names[I],[this,Set,I](){Set(I);ACERuntimeOptions::Apply();BuildPanel();},I<=MaxLevel)];
                Body->AddSlot().AutoHeight()[Row];
            };
            Choices(TEXT("Shadows"),Video->GetShadowQuality(),ACEMobile::MaxShadowQuality(),[Video](int32 V){Video->SetShadowQuality(V);Video->ApplyNonResolutionSettings();Video->SaveSettings();});
            Choices(TEXT("Texture detail"),Video->GetTextureQuality(),ACEMobile::MaxTextureQuality(),[Video](int32 V){Video->SetTextureQuality(V);Video->ApplyNonResolutionSettings();Video->SaveSettings();});
            if(ACEMobile::MaxTextureQuality()<3)Body->AddSlot().AutoHeight().Padding(6)[Text(TEXT("Higher texture and shadow levels are off on this phone: iOS stops the game when they use more memory than it allows."),18)];
            Body->AddSlot().AutoHeight().Padding(8)[Button(TEXT("Limit to 30 FPS (battery saver)"),[this,Video](){Video->SetFrameRateLimit(30);Video->ApplyNonResolutionSettings();Video->SaveSettings();BuildPanel();})];
            Body->AddSlot().AutoHeight().Padding(8)[Button(TEXT("Limit to 60 FPS"),[this,Video](){Video->SetFrameRateLimit(60);Video->ApplyNonResolutionSettings();Video->SaveSettings();BuildPanel();})];
            Body->AddSlot().AutoHeight().Padding(8)[Button(TEXT("Toggle dynamic lights"),[this](){ACERuntimeOptions::Set(TEXT("DynamicLightingQuality"),ACERuntimeOptions::DynamicLightingQuality()?0:2);ACERuntimeOptions::Apply();BuildPanel();})];
        }
    }
    else if(Page=="Rebind" && Layout.IsValidIndex(SelectedControl))
    {
        Body->AddSlot().AutoHeight()[Text(Layout[SelectedControl].Id.ToString()+TEXT(" — choose an action"))];
        auto Grid=ACEMobileKit::WrapBox(TEXT("RebindChoices"));
        const bool Fixed=Layout[SelectedControl].Id=="Move" || Layout[SelectedControl].Id=="Turn";
        if(Fixed)Body->AddSlot().AutoHeight()[Text(TEXT("The D-pad and turn buttons can be moved and resized. Their movement function is fixed."))];
        else for(FName A:ACEMobile::Actions())Grid->AddSlot().Padding(4)[SNew(SBox).WidthOverride(210)[Button(A.ToString(),[this,A](){Rebind(A);})]];
        Body->AddSlot().AutoHeight()[Grid];
        if(!Fixed)Body->AddSlot().AutoHeight().Padding(4)[Button(TEXT("Hide this button"),[this](){Layout[SelectedControl].bVisible=false;SaveLayout();ClosePanel();})];
    }
    else if(Page=="Resize" && Layout.IsValidIndex(SelectedControl))
    {
        Body->AddSlot().AutoHeight()[Text(TEXT("Choose a size. Sizes that would overlap another control are disabled."))];
        for(float Size:{56.f,64.f,80.f,100.f,120.f,144.f,160.f,168.f,192.f,224.f})
        {
            const auto& C=Layout[SelectedControl];
            const bool Allowed=(C.Id=="Turn"?Size>=160:C.Id=="Move"?Size>=168:Size<=160) && ACEMobile::CanPlace(Layout,SelectedControl,C.Position,Size,ViewSize,ControlsTop);
            Body->AddSlot().AutoHeight().Padding(4)[Button(FString::Printf(TEXT("%.0f"),Size),[this,Size](){Layout[SelectedControl].Size=Size;SaveLayout();ClosePanel();},Allowed)];
        }
    }
    else if(Page=="Chat")
    {
        Body->AddSlot().AutoHeight().Padding(4)[Button(Settings->bPinnedChat?TEXT("Chat: Pinned — switch to full-screen only"):TEXT("Pin chat on screen"),[this](){SetPinnedChat(!Settings->bPinnedChat);BuildPanel();})];
        Body->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(240)[SAssignNew(ChatScroll,SScrollBox)+SScrollBox::Slot()[SAssignNew(ChatLines,SVerticalBox)]]];
        Body->AddSlot().AutoHeight().Padding(4)[SNew(SBox).MinDesiredHeight(56)[SAssignNew(ChatEntry,SEditableTextBox)
            .Font(FCoreStyle::GetDefaultFontStyle("Regular",24)).HintText(FText::FromString(TEXT("Message or /command")))]];
        Body->AddSlot().AutoHeight().Padding(4)[Button(TEXT("Send"),[this](){if(ChatEntry){const FString Message=ChatEntry->GetText().ToString();if(auto* B=PC->GetActionDeckBinder())B->TrySendChatFromEntry(&Message);ChatEntry->SetText(FText::GetEmpty());}})];
        bChatDirty=true;RefreshChat();
    }
    else
    {
        auto* Binder=PC->GetActionDeckBinder();
        if(Binder)
        {
            if(!Menu){Menu=CreateWidget<UACEVRMenu>(PC);Menu->bTouchMode=true;Menu->InitializeMenu(nullptr,Client,Binder);Menu->TouchClose=[Weak=TWeakObjectPtr<UACEMobileWidget>(this)](){if(Weak.IsValid())Weak->ClosePanel();};
                Menu->TouchCompare=[Weak=TWeakObjectPtr<UACEMobileWidget>(this)](int32 Item){if(Weak.IsValid()){Weak->CompareItem=Item;Weak->OpenPanel("Compare");}};}
            Menu->OpenPage(Page);Content->RemoveSlot(Scroll);
            if(Page=="Loot")Content->AddSlot().AutoHeight().Padding(4)[Button(TEXT("Take all"),[this]()
            {
                // One pickup at a time (see UpdateMobile), into the main pack.
                LootQueue.Reset();
                if(const int32 Container=Client->GetOpenExternalContainerGuid())
                    for(const auto& Item:Client->GetPackItems(Container))LootQueue.Add(Item.Guid);
                NextLootAt=0;
                if(LootQueue.IsEmpty())LocalLine(TEXT("Nothing to take."));
            })];
            Content->AddSlot().FillHeight(1)[Menu->TakeWidget()];Menu->RefreshIfDirty();
        }
    }
    // iOS-style side sheet from the right; the world stays visible on the left and a
    // tap there closes the sheet. Pages not yet rebuilt with the kit (ACEMobileKit)
    // are drawn at 72% inside it.
    static const TSet<FName> WidePages={"Inventory","Map","Equipment","Character","Spellbook","Vendor","Trade","Salvage","Hotbars","Options","Allegiance",
        "Fellowship","Give","Create character","Characters","Plugins","Touch settings"};
    TSharedRef<SWidget> Inner=SNew(SDPIScaler).DPIScale(.72f)[Content];
    ShowSheet(Title,FString(),Inner,CloseSheet,nullptr,WidePages.Contains(Page),bModalPage,false,false);
    ACEMobileKit::Haptic(ACEMobileKit::EHaptic::Light);
}

void UACEMobileWidget::StartCharacterCreation()
{
    auto* Dat=GetGameInstance()->GetSubsystem<UACEDatSubsystem>();
    Creation=MakeUnique<FACECharacterCreation>();CreationMessage.Reset();CreationTab=0;
    if(!Dat || !Dat->GetPortalDat() || !Creation->Load(*Dat->GetPortalDat(),CreationMessage))
    {Creation.Reset();CreationMessage=TEXT("Load the retail game files before creating a character.");}
    else {Creation->LoadStrings(Dat->GetDatDirectory());Creation->RandomizeCharacter();Creation->Selection.Slot=Client->GetCharacters().Num();
          Creation->bAllowOverallocation=Settings && Settings->bChargenOverallocate;}
    OpenPanel("Create character");
}
void UACEMobileWidget::BuildCharacterCreation(TSharedRef<SVerticalBox> Body)
{
    if(!CreationMessage.IsEmpty())Body->AddSlot().AutoHeight().Padding(8)[Text(CreationMessage)];
    if(!Creation)return;
    auto& Model=*Creation;auto& Selection=Model.Selection;
    const bool Pending=Client->GetSession()->IsCharacterCreationPending();
    if(Pending){Body->AddSlot().AutoHeight()[Text(TEXT("Waiting for the server to create your character..."))];return;}
    auto Tabs=SNew(SHorizontalBox);
    const TCHAR* Names[]={TEXT("Heritage"),TEXT("Class"),TEXT("Stats"),TEXT("Skills"),TEXT("Style"),TEXT("Finish")};
    for(int32 I=0;I<6;++I)Tabs->AddSlot().FillWidth(1).Padding(3)[Button(Names[I],[this,I](){CreationTab=I;CreationMessage.Reset();BuildPanel();},true,18)];
    Body->AddSlot().AutoHeight().Padding(4)[Tabs];
    if(CreationTab>=4)
    {
        auto Details=SNew(SVerticalBox);
        Body->AddSlot().AutoHeight().Padding(4)[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth().Padding(6).VAlign(VAlign_Top)[SNew(SVerticalBox)
                +SVerticalBox::Slot().AutoHeight()[CharacterPreview()]
                +SVerticalBox::Slot().AutoHeight()[Button(TEXT("Rotate"),[this](){CreationYaw+=45;BuildPanel();})]]
            +SHorizontalBox::Slot().FillWidth(1).Padding(8)[SNew(SBox).HeightOverride(356)[SNew(SScrollBox)+SScrollBox::Slot()[Details]]]];
        Body=Details;
    }
    if(CreationTab==0)
    {
        TArray<uint32> Ids;Model.Heritages.GetKeys(Ids);Ids.Sort();
        auto Choices=ACEMobileKit::WrapBox(TEXT("HeritageChoices"));
        for(uint32 Id:Ids)Choices->AddSlot().Padding(4)[Button((Id==Selection.Heritage?TEXT("Selected: "):TEXT(""))+Model.Heritages[Id].Name,[this,Id](){Creation->SelectHeritage(Id);BuildPanel();})];
        Body->AddSlot().AutoHeight()[Choices];
        if(const auto* H=Model.Heritage())for(const auto& Sex:H->Sexes)
            Body->AddSlot().AutoHeight().Padding(4)[Button((Sex.Key==Selection.Sex?TEXT("Selected: "):TEXT(""))+Sex.Value.Name,[this,Id=Sex.Key](){Creation->SelectSex(Id);BuildPanel();})];
    }
    else if(CreationTab==1)
    {
        if(const auto* H=Model.Heritage())for(int32 I=0;I<H->Professions.Num();++I)
            Body->AddSlot().AutoHeight().Padding(4)[Button((I==Selection.Profession?TEXT("Selected: "):TEXT(""))+H->Professions[I].Name,[this,I](){Creation->SelectProfession(I);BuildPanel();})];
    }
    else if(CreationTab==2)
    {
        Body->AddSlot().AutoHeight().Padding(8)[Text(FString::Printf(TEXT("Attribute points remaining: %d"),Model.AttributeCredits()))];
        const TCHAR* Attributes[]={TEXT("Strength"),TEXT("Endurance"),TEXT("Coordination"),TEXT("Quickness"),TEXT("Focus"),TEXT("Self")};
        for(int32 I=0;I<6;++I)
        {
            auto Row=SNew(SHorizontalBox);
            Row->AddSlot().FillWidth(1).VAlign(VAlign_Center)[Text(FString::Printf(TEXT("%s: %d"),Attributes[I],Selection.Attributes[I]))];
            for(int32 Delta:{-10,-1,1,10})Row->AddSlot().AutoWidth().Padding(3)[Button(FString::Printf(TEXT("%+d"),Delta),[this,I,Delta](){Creation->SetAttribute(I,Creation->Selection.Attributes[I]+Delta);BuildPanel();},!Selection.Locked[I])];
            Row->AddSlot().AutoWidth().Padding(3)[Button(Selection.Locked[I]?TEXT("Unlock"):TEXT("Lock"),[this,I](){Creation->Selection.Locked[I]=!Creation->Selection.Locked[I];BuildPanel();})];
            Body->AddSlot().AutoHeight().Padding(4)[Row];
        }
    }
    else if(CreationTab==3)
    {
        Body->AddSlot().AutoHeight().Padding(8)[Text(FString::Printf(TEXT("Skill credits remaining: %d"),Model.SkillCredits()))];
        TArray<uint32> Ids;Model.Skills.GetKeys(Ids);Ids.Sort([&](uint32 A,uint32 B){return Model.Skills[A].Name<Model.Skills[B].Name;});
        for(uint32 Id:Ids)
        {
            if(!Model.Skills[Id].Chargen || !Selection.Skills.IsValidIndex(Id))continue;
            const uint32 Level=Selection.Skills[Id];
            auto Row=SNew(SHorizontalBox);
            Row->AddSlot().FillWidth(1).VAlign(VAlign_Center)[Text(Model.Skills[Id].Name+TEXT(" — ")+(Level==3?TEXT("Specialized"):Level==2?TEXT("Trained"):TEXT("Untrained")))];
            for(int32 Change:{-1,1})
            {
                auto Copy=Model;const bool Allowed=Copy.SetSkill(Id,Level+Change);
                Row->AddSlot().AutoWidth().Padding(4)[Button(Change<0?TEXT("Lower"):TEXT("Raise"),[this,Id,Change](){Creation->SetSkill(Id,Creation->Selection.Skills[Id]+Change);BuildPanel();},Allowed)];
            }
            Body->AddSlot().AutoHeight().Padding(4)[Row];
        }
    }
    else if(CreationTab==4)
    {
        Body->AddSlot().AutoHeight().Padding(8)[Button(TEXT("Randomize appearance"),[this](){Creation->RandomizeAppearance();BuildPanel();})];
        if(const auto* Sex=Model.Sex())
        {
            auto Cycle=[&](const TCHAR* Name,uint32& Field,int32 Count)
            {if(Count<1)return;uint32* Value=&Field;Body->AddSlot().AutoHeight().Padding(4)[Button(FString::Printf(TEXT("%s: %u / %d — change"),Name,Field+1,Count),[this,Value,Count](){*Value=(*Value+1)%Count;BuildPanel();})];};
            Cycle(TEXT("Hair style"),Selection.HairStyle,Sex->Hair.Num());Cycle(TEXT("Hair color"),Selection.HairColor,Sex->HairColors.Num());
            Cycle(TEXT("Eyes"),Selection.Eyes,Sex->Eyes.Num());Cycle(TEXT("Eye color"),Selection.EyeColor,Sex->EyeColors.Num());
            Cycle(TEXT("Nose"),Selection.Nose,Sex->Nose.Num());Cycle(TEXT("Mouth"),Selection.Mouth,Sex->Mouth.Num());
            Body->AddSlot().AutoHeight().Padding(8)[Text(TEXT("Skin shade"))];
            Body->AddSlot().AutoHeight().Padding(12)[SNew(SBox).HeightOverride(56)[SNew(SSlider).Value(Selection.SkinHue).OnValueChanged_Lambda([this](float V){Creation->Selection.SkinHue=V;})
                .OnMouseCaptureEnd_Lambda([this](){BuildPanel();})]];
            const TCHAR* GearNames[]={TEXT("Headwear"),TEXT("Shirt"),TEXT("Trousers"),TEXT("Footwear")};
            for(int32 I=0;I<4;++I)
            {
                const FString Gear=Sex->Gear[I].IsValidIndex(Selection.GearStyle[I])?Sex->Gear[I][Selection.GearStyle[I]].Name:TEXT("None");
                Body->AddSlot().AutoHeight().Padding(4)[Button(FString(GearNames[I])+TEXT(": ")+Gear,[this,I]()
                {auto& S=Creation->Selection;const int32 N=Creation->Sex()->Gear[I].Num();if(N)S.GearStyle[I]=I==0?(S.GearStyle[I]+2)%(N+1)-1:(S.GearStyle[I]+1)%N;auto Colors=Creation->GearColors(I);S.GearColor[I]=Colors.IsEmpty()?0:Colors[0];BuildPanel();})];
                const auto Colors=Model.GearColors(I);
                if(!Colors.IsEmpty())Body->AddSlot().AutoHeight().Padding(4)[Button(FString(GearNames[I])+TEXT(" color — change"),[this,I,Colors](){const int32 Index=Colors.Find(Creation->Selection.GearColor[I]);Creation->Selection.GearColor[I]=Colors[(Index+1)%Colors.Num()];BuildPanel();})];
            }
        }
    }
    else
    {
        const auto* H=Model.Heritage();
        Body->AddSlot().AutoHeight().Padding(8)[Text(FString::Printf(TEXT("%s — %s\nUnspent attribute points: %d. Skill credits: %d."),H?*H->Name:TEXT(""),H && H->Professions.IsValidIndex(Selection.Profession)?*H->Professions[Selection.Profession].Name:TEXT("Custom"),Model.AttributeCredits(),Model.SkillCredits()))];
        Body->AddSlot().AutoHeight().Padding(8)[SNew(SBox).MinDesiredHeight(56)[SNew(SEditableTextBox).Font(FCoreStyle::GetDefaultFontStyle("Regular",24)).HintText(FText::FromString(TEXT("Character name"))).Text(FText::FromString(Selection.Name))
            .OnTextChanged_Lambda([this](const FText& Name){Creation->Selection.Name=Name.ToString();})]];
        for(int32 I=0;I<Model.StartAreas.Num();++I)Body->AddSlot().AutoHeight().Padding(4)[Button((Selection.StartArea==uint32(I)?TEXT("Selected: "):TEXT(""))+Model.StartAreas[I],[this,I](){Creation->Selection.StartArea=I;BuildPanel();})];
        Body->AddSlot().AutoHeight().Padding(8)[Button(TEXT("Create this character"),[this]()
        {
            Creation->Selection.Name=FACECharacterCreation::FormatName(Creation->Selection.Name.TrimStartAndEnd());
            if(Creation->Validate(CreationMessage) && !Client->GetSession()->CreateCharacter(Creation->Selection))CreationMessage=TEXT("Unable to create character. Check the connection and available slots.");
            BuildPanel();
        })];
    }
}

void UACEMobileWidget::ShowSheet(const FString& Title,const FString& Subtitle,TSharedRef<SWidget> Body,TFunction<void()> OnClose,TSharedPtr<SWidget> Accessory,bool bWide,bool bModal,bool bAlert,bool bScroll,bool bForm)
{
    if(ACEMobile::IsDesktopUI()){ShowDesktopSheet(Title,Subtitle,Body,OnClose,Accessory,bWide,bModal,bAlert,bScroll,bForm);return;}
    // Same scale as the HUD (ViewSize is the safe area in logical units), but the frame
    // covers the whole screen so a sheet can bleed to the right, top and bottom edges.
    const FMargin InsetPx=ACEMobileSafeArea::InsetsPixels();
    const FVector2D Screen=RootFrame?RootFrame->GetTickSpaceGeometry().GetLocalSize():FVector2D::ZeroVector;
    const float SafeH=float(Screen.Y-InsetPx.Top-InsetPx.Bottom);
    const float Scale=ViewSize.Y>1 && SafeH>1?SafeH/float(ViewSize.Y):1.f;
    const FMargin Inset(InsetPx.Left/Scale,InsetPx.Top/Scale,InsetPx.Right/Scale,InsetPx.Bottom/Scale);
    const float FullW=Screen.X>1?float(Screen.X)/Scale:float(ViewSize.X);
    auto Overlay=SNew(SOverlay);
    if(!bModal)Overlay->AddSlot()[ACEMobileKit::Pressable(SNullWidget::NullWidget,[this](){ClosePanel();},nullptr,0,false)];
    else Overlay->AddSlot()[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0,0,0,.45f))];
    if(bForm)
    {
        // Centred form sheet (iPad-style) for screens before the world loads.
        SheetSlide.Reset();
        auto Titles=SNew(SVerticalBox)+SVerticalBox::Slot().AutoHeight()[ACEMobileKit::Text(Title,ACEMobileKit::Font::LargeTitle(),ACEMobileKit::Color::Label())];
        if(!Subtitle.IsEmpty())Titles->AddSlot().AutoHeight()[ACEMobileKit::Text(Subtitle,ACEMobileKit::Font::Subhead(),ACEMobileKit::Color::Secondary())];
        Overlay->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0,Inset.Top+20,0,Inset.Bottom+20)[SNew(SBox).WidthOverride(680)
            [ACEMobileKit::Material(SNew(SVerticalBox)
                +SVerticalBox::Slot().AutoHeight().Padding(8,6,8,14)[Titles]
                +SVerticalBox::Slot().FillHeight(1)[SNew(SScrollBox)+SScrollBox::Slot()[Body]],ACEMobileKit::SheetRadius,FMargin(20),false,ACEMobileKit::Color::MaterialThick())]];
    }
    else if(bAlert)
    {
        SheetSlide.Reset();
        // iOS alert: centred card, title, message and stacked buttons.
        Overlay->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(440).MaxDesiredHeight(float(ViewSize.Y)-40)
            [ACEMobileKit::Material(SNew(SVerticalBox)
                +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(8,4,8,8)[ACEMobileKit::Text(Title,ACEMobileKit::Font::Headline(),ACEMobileKit::Color::Label())]
                +SVerticalBox::Slot().AutoHeight()[SNew(SScrollBox)+SScrollBox::Slot()[Body]],ACEMobileKit::CardRadius,FMargin(18),false,ACEMobileKit::Color::Card())]];
    }
    else
    {
        // Two widths: regular, or wide (clears the vitals and the joystick on the left).
        const float W=bWide?FMath::Max(560.f,FullW-(Inset.Left+360.f)):560.f+Inset.Right;
        // Back button: the previous page on the stack.
        FString BackLabel;TFunction<void()> OnBack;
        if(PanelStack.Num()>1)
        {
            BackLabel=PanelStack[PanelStack.Num()-2].ToString();
            if(BackLabel.StartsWith(TEXT("Plugin:")))BackLabel=TEXT("Plugins");
            OnBack=[this](){Back();};
        }
        const int32 Motion=PendingSheetMotion;PendingSheetMotion=0;
        // A live refresh (same page, no navigation) keeps the scroll position.
        const float KeepOffset=Motion==0 && SheetScrollPage==Panel && SheetScroll.IsValid()?SheetScroll.Pin()->GetScrollOffset():0.f;
        TSharedPtr<SScrollBox> NewScroll;
        auto Chrome=ACEMobileKit::Sheet(Title,Subtitle,Body,OnClose,Accessory,bScroll,FMargin(0,0,Inset.Right,Inset.Bottom),BackLabel,OnBack,Motion==1 || Motion==-1?Motion:0,&NewScroll);
        if(NewScroll && KeepOffset>0)NewScroll->SetScrollOffset(KeepOffset);
        SheetScroll=NewScroll;SheetScrollPage=Panel;
        Overlay->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Fill)[SNew(SBox).WidthOverride(W)[ACEMobileKit::SideSheet(Chrome,&SheetSlide,Motion==2)]];
    }
    PanelCloseAt=0;
    PanelHost->SetContent(SNew(SDPIScaler).DPIScale(Scale)[Overlay]);
    PanelHost->SetVisibility(EVisibility::Visible);
}
