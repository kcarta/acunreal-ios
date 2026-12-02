// iPhone touch HUD: text (feed, pull-down log, speech/tell cards), radar and target-bar helpers.
// Docs: Unreal/Docs/IOS_PORT_REVIEW.md ("Touch interface"); design: Docs/iOS/DESIGN.md.
#include "Mobile/ACEMobileWidget.h"
#include "ACEInputBindings.h"
#include "Mobile/ACEMobileKit.h"
#include "ACEPlayerController.h"
#include "ACEClientSubsystem.h"
#include "ACESession.h"
#include "ACERetailChat.h"
#include "ACEOpcodes.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UI/ACERadarVisuals.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"

namespace
{
const FLinearColor TextInk(.018f,.029f,.043f,.88f),TextEdge(.45f,.56f,.60f,.65f),TextAccent(.26f,.83f,.76f),TextWhite(.95f,.96f,.96f);
const FButtonStyle& FlatStyle(bool Active)
{
    static const FButtonStyle On=FButtonStyle().SetNormal(FSlateRoundedBoxBrush(FLinearColor(.04f,.19f,.20f,.95f),8,TextAccent,1.5f))
        .SetHovered(FSlateRoundedBoxBrush(FLinearColor(.04f,.19f,.20f,.95f),8,TextAccent,1.5f)).SetPressed(FSlateRoundedBoxBrush(FLinearColor(.06f,.26f,.26f),8,TextWhite,1.5f));
    static const FButtonStyle Off=FButtonStyle().SetNormal(FSlateRoundedBoxBrush(TextInk,8,TextEdge,1))
        .SetHovered(FSlateRoundedBoxBrush(TextInk,8,TextEdge,1)).SetPressed(FSlateRoundedBoxBrush(FLinearColor(.04f,.17f,.20f),8,TextAccent,1.5f));
    return Active?On:Off;
}
TSharedRef<SWidget> SmallButton(const FString& Label,bool Active,TFunction<void()> Click,float Height=34)
{
    return SNew(SBox).HeightOverride(Height)[SNew(SButton).ButtonStyle(&FlatStyle(Active)).IsFocusable(false)
        .TouchMethod(EButtonTouchMethod::PreciseTap).ContentPadding(FMargin(10,2)).HAlign(HAlign_Center).VAlign(VAlign_Center)
        .OnClicked_Lambda([Click=MoveTemp(Click)](){Click();return FReply::Handled();})
        [SNew(STextBlock).Text(FText::FromString(Label)).Font(FCoreStyle::GetDefaultFontStyle("Bold",14)).ColorAndOpacity(TextWhite)]];
}
// Text panels must swallow touches so they never start camera drags or selections behind them.
class STouchBlocker : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(STouchBlocker){} SLATE_DEFAULT_SLOT(FArguments,Content) SLATE_END_ARGS()
    void Construct(const FArguments& Args){ChildSlot[Args._Content.Widget];}
    FReply OnTouchStarted(const FGeometry&,const FPointerEvent&)override{return FReply::Handled();}
    FReply OnTouchMoved(const FGeometry&,const FPointerEvent&)override{return FReply::Handled();}
    FReply OnTouchEnded(const FGeometry&,const FPointerEvent&)override{return FReply::Handled();}
    FReply OnMouseButtonDown(const FGeometry&,const FPointerEvent&)override{return FReply::Handled();}
};
}

// ---------------------------------------------------------------- text

int32 UACEMobileWidget::FeedGroup(int32 Type)
{
    using namespace ACEChatMessageType;
    switch(Type)
    {
    case Combat: case CombatEnemy: case CombatSelf: case Magic: case Spellcasting: return 1;
    case Speech: case Tell: case OutgoingTell: case Channel: case 9: case 0x0A: case 0x0B: case Emote:
    case Allegiance: case Fellowship: case 0x1B: case 0x1C: case 0x1D: case 0x1E: case 0x1F: case 0x20: return 2;
    default: return 3;
    }
}
FString UACEMobileWidget::FormatChat(const FString& Text,const FString& Sender,int32 Type) const
{
    // Same shapes as the desktop chat (ACEUIGameplayBinder.cpp, chat formatting).
    using namespace ACEChatMessageType;
    if(Sender.IsEmpty())return Text;
    if(Type==Tell)return FString::Printf(TEXT("%s tells you, \"%s\""),*Sender,*Text);
    if(Type==Emote)return Sender+TEXT(" ")+Text;
    if(Type==Speech)return FString::Printf(TEXT("%s says, \"%s\""),*Sender,*Text);
    return Text;
}
void UACEMobileWidget::ChatReceived(const FString& Text,const FString& Sender,int32 Type)
{
    bChatDirty=true;LastChatTime=FPlatformTime::Seconds();
    FFeedLine Line;Line.Text=FormatChat(Text,Sender,Type).Replace(TEXT("\n"),TEXT(" "));Line.Type=Type;Line.Time=LastChatTime;
    Line.Color=ACERetailChat::Color(Type);Line.Seq=++FeedSeq;
    Feed.Add(MoveTemp(Line));
    if(Feed.Num()>300)Feed.RemoveAt(0,Feed.Num()-300);
    bLogDirty=true;
    // Speech and tells from someone else get a card that stays until read, so
    // quest text never scrolls away during a fight.
    using namespace ACEChatMessageType;
    FString Self;
    if(Client){FACEWorldObject Me;if(Client->GetWorldObject(Client->GetPlayerGuid(),Me))Self=Me.Name;}
    if((Type==Tell || Type==Speech) && !Sender.IsEmpty() && Sender!=Self)
    {
        FCard Card;Card.Sender=Sender;Card.Text=Text;Card.Color=ACERetailChat::Color(Type);
        Card.Until=LastChatTime+FMath::Clamp(6.0+.06*Text.Len(),6.0,25.0);
        Cards.Add(MoveTemp(Card));
        if(Cards.Num()>4)Cards.RemoveAt(0);
        if(Type==Tell && !bLogOpen)++UnreadTells;
    }
}
float UACEMobileWidget::FeedWidth()const{return FMath::Min(470.f,float(ViewSize.X)*.42f);}
float UACEMobileWidget::JoystickTop()const
{
    const int32 M=MoveControlIndex();
    return M!=INDEX_NONE && Layout[M].bVisible?float(Layout[M].Position.Y*ViewSize.Y-Layout[M].Size*.5f-10):float(ViewSize.Y-180);
}
// Left column: vitals (10-50), buff strip (56-82), feed (90+, five lines).
FSlateRect UACEMobileWidget::FeedRect()const{return FSlateRect(12,HudTop+80,12+FeedWidth(),HudTop+80+5*22+8);}
// Target bar: top centre, clear of the vitals (and the Heal chip) on the left and the round buttons on the right.
FSlateRect UACEMobileWidget::TargetBarRect()const
{
    const float W=310,X=FMath::Max(440.f,(float(ViewSize.X)-W)*.5f);
    return FSlateRect(X,HudTop,X+W,HudTop+52);
}

void UACEMobileWidget::SetLogOpen(bool Open)
{
    if(Open==bLogOpen)return;
    bLogOpen=Open;
    if(Open){UnreadTells=0;LayoutShown=FVector2D::ZeroVector;}
    else if(LogEntry && LogEntry->HasKeyboardFocus())FSlateApplication::Get().ClearKeyboardFocus();
    RebuildLog();
}
void UACEMobileWidget::SendLogEntry()
{
    auto* Binder=PC?PC->GetActionDeckBinder():nullptr;
    FString Message=LogDraft.TrimStartAndEnd();
    // On the Fellow and Alleg tabs, plain text goes to that channel.
    if(!Message.IsEmpty() && (LogTab==4 || LogTab==5) && !Message.StartsWith(TEXT("/")) && !Message.StartsWith(TEXT("@")) && !Message.StartsWith(TEXT("*")))
        Message=(LogTab==4?TEXT("/f "):TEXT("/a "))+Message;
    if(Binder && !Message.IsEmpty() && Binder->TrySendChatFromEntry(&Message)){LogDraft.Reset();if(LogEntry)LogEntry->SetText(FText::GetEmpty());}
    FSlateApplication::Get().ClearKeyboardFocus();
}
void UACEMobileWidget::RebuildLog()
{
    if(!LogHost)return;
    LogLines.Reset();LogScroll.Reset();LogEntry.Reset();
    if(!bLogOpen){LogHost->SetContent(SNullWidget::NullWidget);LogHost->SetVisibility(EVisibility::Collapsed);return;}
    LayoutShown=ViewSize;
    if(ACEMobile::IsDesktopUI()){RebuildDesktopLog();return;}
    const float Width=FMath::Min(600.f,float(ViewSize.X)*.52f),Height=FMath::Max(200.f,JoystickTop()-HudTop-46-8); // keep the joystick free while reading
    namespace K=ACEMobileKit;
    // Round 2: the feed expands in place into the log (kit styling): tabs, lines,
    // phrases, and a text field with Send. Never a separate sheet.
    auto Close=K::Pressable(SNew(SBox).WidthOverride(44).HeightOverride(44).HAlign(HAlign_Center).VAlign(VAlign_Center)
        [K::Text(TEXT("✕"),K::Font::Headline(),K::Color::Secondary())],[this](){SetLogOpen(false);},nullptr,22,true);
    auto Tabs=SNew(SHorizontalBox)
        +SHorizontalBox::Slot().FillWidth(1)[K::Segmented({TEXT("All"),TEXT("Combat"),TEXT("Chat"),TEXT("System"),TEXT("Fellow"),TEXT("Alleg")},LogTab,[this](int32 I){LogTab=I;bLogDirty=true;RebuildLog();})]
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6,0,0,0)[Close];
    // Saved one-tap phrases, sent to the current tab's channel.
    auto PhraseBox=ACEMobileKit::WrapBox(TEXT("ChatPhrases"));
    if(bPhrasesOpen && Settings)
    {
        for(int32 I=0;I<Settings->Phrases.Num();++I)
            PhraseBox->AddSlot().Padding(2,0)[K::Chip(Settings->Phrases[I],false,[this,I](){LogDraft=Settings->Phrases[I];SendLogEntry();})];
        PhraseBox->AddSlot().Padding(2,0)[K::Chip(TEXT("+ Save typed text"),false,[this](){const FString P=LogDraft.TrimStartAndEnd();if(!P.IsEmpty() && Settings){Settings->Phrases.AddUnique(P);Settings->SaveConfig();RebuildLog();}})];
        if(!Settings->Phrases.IsEmpty())PhraseBox->AddSlot().Padding(2,0)[K::Chip(TEXT("– Remove last"),false,[this](){if(Settings && !Settings->Phrases.IsEmpty()){Settings->Phrases.Pop();Settings->SaveConfig();RebuildLog();}})];
    }
    static FEditableTextBoxStyle EntryStyle=[](){FEditableTextBoxStyle S=FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");
        const FSlateBrush None=*FCoreStyle::Get().GetBrush("NoBrush");S.SetBackgroundImageNormal(None).SetBackgroundImageHovered(None).SetBackgroundImageFocused(None).SetBackgroundImageReadOnly(None);
        S.SetForegroundColor(FSlateColor(K::Color::Label()));S.SetFocusedForegroundColor(FSlateColor(K::Color::Label()));return S;}();
    auto Entry=K::Material(SNew(SBox).HeightOverride(44).VAlign(VAlign_Center)[SAssignNew(LogEntry,SEditableTextBox).Style(&EntryStyle)
            .Font(K::Font::Body()).Text(FText::FromString(LogDraft))
            .HintText(FText::FromString(LogTab==4?TEXT("Message to your fellowship"):LogTab==5?TEXT("Message to your allegiance"):TEXT("Say, /tell name, msg, or @command")))
            .OnBeginTextEdit_Lambda([this](const FText&){CancelTouches();})
            .OnTextChanged_Lambda([this](const FText& T){LogDraft=T.ToString();})
            .OnTextCommitted_Lambda([this](const FText&,ETextCommit::Type Type){if(Type==ETextCommit::OnEnter)SendLogEntry();})],
        K::ControlRadius,FMargin(12,0),false,K::Color::Card());
    auto Body=SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight()[Tabs]
        +SVerticalBox::Slot().FillHeight(1).Padding(4,4)[SAssignNew(LogScroll,SScrollBox).Style(&ACEMobileKit::FadeScrollStyle()).ScrollBarThickness(FVector2D(3,3))
            +SScrollBox::Slot()[SAssignNew(LogLines,SVerticalBox)]]
        +SVerticalBox::Slot().AutoHeight()[PhraseBox]
        +SVerticalBox::Slot().AutoHeight().Padding(0,4,0,0)[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth().Padding(0,0,6,0)[K::Button(TEXT("Phrases"),[this](){bPhrasesOpen=!bPhrasesOpen;RebuildLog();},bPhrasesOpen?K::EButton::Plain:K::EButton::Secondary,true,44)]
            +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,6,0)[Entry]
            +SHorizontalBox::Slot().AutoWidth()[K::Button(TEXT("Send"),[this](){SendLogEntry();},K::EButton::Primary,true,44)]];
    LogHost->SetContent(SNew(SScaleBox).Stretch(EStretch::ScaleToFit).Visibility(EVisibility::SelfHitTestInvisible)
        [SNew(SBox).WidthOverride(ViewSize.X).HeightOverride(ViewSize.Y).Visibility(EVisibility::SelfHitTestInvisible)
            [SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
                +SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(12,HudTop+46,0,0)
                [SNew(SBox).WidthOverride(Width).HeightOverride(Height)[SNew(STouchBlocker)
                    [K::Material(Body,K::CardRadius,FMargin(8),false,K::Color::MaterialThick())]]]]]);
    LogHost->SetVisibility(EVisibility::SelfHitTestInvisible);
    bLogDirty=true;RefreshLogLines();
}
void UACEMobileWidget::RefreshLogLines()
{
    if(!bLogOpen || !LogLines || !bLogDirty)return;
    bLogDirty=false;
    const bool AtEnd=!LogScroll || LogScroll->GetScrollOffsetOfEnd()-LogScroll->GetScrollOffset()<24;
    constexpr int32 MaxLines=150;
    const bool bDesktop=ACEMobile::IsDesktopUI();
    auto AddLine=[&](const FFeedLine& L)
    {
        // Every line shares one width, so a new line wraps right on its first frame.
        auto T=ACEMobileKit::WrapText(L.Text,FCoreStyle::GetDefaultFontStyle("Regular",bDesktop?17:16),FMath::Lerp(L.Color,FLinearColor(FColor(0xED,0xE4,0xCF)),.3f),bDesktop?FName("DeskLog"):FName("TouchLog")); // retail hues, eased toward parchment
        T->SetShadowOffset(FVector2D(1,1));T->SetShadowColorAndOpacity(FLinearColor(0,0,0,bDesktop?.8f:0.f));
        LogLines->AddSlot().AutoHeight().Padding(4,2)[T];
    };
    if(LogFilled.Pin()==LogLines && LogFilledTab==LogTab)
    {
        // Same box and tab: append what arrived since, then trim from the top.
        for(const auto& Line:Feed)if(Line.Seq>LogFilledSeq && LogTabMatches(LogTab,Line.Type))AddLine(Line);
        while(LogLines->NumSlots()>MaxLines)LogLines->RemoveSlot(LogLines->GetChildren()->GetChildAt(0));
    }
    else
    {
        LogLines->ClearChildren();
        // The newest 150 lines of the chosen tab.
        TArray<const FFeedLine*> Lines;
        for(const auto& Line:Feed)if(LogTabMatches(LogTab,Line.Type))Lines.Add(&Line);
        for(int32 I=FMath::Max(0,Lines.Num()-MaxLines);I<Lines.Num();++I)AddLine(*Lines[I]);
        LogFilled=LogLines;LogFilledTab=LogTab;
    }
    LogFilledSeq=FeedSeq;
    if(AtEnd && LogScroll)LogScroll->ScrollToEnd();
}
void UACEMobileWidget::RefreshCards()
{
    if(!CardHost)return;
    // Mac: the docked chat shows speech and tells; no cards over the world.
    if(ACEMobile::IsDesktopUI()){Cards.Reset();if(!CardShown.IsEmpty()){CardShown.Reset();CardHost->SetContent(SNullWidget::NullWidget);CardHost->SetVisibility(EVisibility::Collapsed);}return;}
    const double Now=FPlatformTime::Seconds();
    Cards.RemoveAll([Now](const FCard& C){return C.Until<Now;});
    const bool InWorld=Client && Client->GetSessionState()==EACESessionState::InWorld && Panel.IsNone() && !bWheel && !bEditing;
    const FString Key=InWorld && !Cards.IsEmpty()?FString::Printf(TEXT("%s|%s|%d|%.0f"),*Cards[0].Sender,*Cards[0].Text,Cards.Num(),ViewSize.X):FString();
    if(Key==CardShown)return;
    CardShown=Key;
    if(Key.IsEmpty()){CardHost->SetContent(SNullWidget::NullWidget);CardHost->SetVisibility(EVisibility::Collapsed);return;}
    const FCard& Card=Cards[0];
    const float Left=10+FeedWidth()+14,Right=float(ViewSize.X)-RadarRadius()*2-34;
    const float Width=FMath::Max(260.f,Right-Left);
    static const FButtonStyle CardStyle=FButtonStyle().SetNormal(FSlateRoundedBoxBrush(FLinearColor(.01f,.02f,.03f,.9f),10,TextAccent,1.5f))
        .SetHovered(FSlateRoundedBoxBrush(FLinearColor(.01f,.02f,.03f,.9f),10,TextAccent,1.5f)).SetPressed(FSlateRoundedBoxBrush(FLinearColor(.04f,.17f,.20f,.95f),10,TextWhite,1.5f));
    CardHost->SetContent(SNew(SScaleBox).Stretch(EStretch::ScaleToFit).Visibility(EVisibility::SelfHitTestInvisible)
        [SNew(SBox).WidthOverride(ViewSize.X).HeightOverride(ViewSize.Y).Visibility(EVisibility::SelfHitTestInvisible)
            [SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
                +SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(Left,72,0,0)
                [SNew(SBox).WidthOverride(Width).MaxDesiredHeight(170)
                    [SNew(SButton).ButtonStyle(&CardStyle).IsFocusable(false).TouchMethod(EButtonTouchMethod::PreciseTap).ContentPadding(10)
                        .OnClicked_Lambda([this](){if(!Cards.IsEmpty())Cards.RemoveAt(0);CardShown=TEXT("-");RefreshCards();return FReply::Handled();})
                        [SNew(SVerticalBox)
                            +SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
                                +SHorizontalBox::Slot().FillWidth(1)[SNew(STextBlock).Text(FText::FromString(Card.Sender)).Font(FCoreStyle::GetDefaultFontStyle("Bold",15)).ColorAndOpacity(Card.Color)]
                                +SHorizontalBox::Slot().AutoWidth()[SNew(STextBlock).Text(FText::FromString(Cards.Num()>1?FString::Printf(TEXT("tap — %d more"),Cards.Num()-1):TEXT("tap to close"))).Font(FCoreStyle::GetDefaultFontStyle("Regular",12)).ColorAndOpacity(FLinearColor(.65f,.74f,.79f))]]
                            +SVerticalBox::Slot().AutoHeight().Padding(0,4,0,0)[SNew(STextBlock).Text(FText::FromString(Card.Text)).Font(FCoreStyle::GetDefaultFontStyle("Regular",16)).AutoWrapText(true).ColorAndOpacity(TextWhite)]]]]]]);
    CardHost->SetVisibility(EVisibility::SelfHitTestInvisible);
}

// ---------------------------------------------------------------- radar and target

FVector2D UACEMobileWidget::RadarCenter()const
{
    const bool Big=FPlatformTime::Seconds()<RadarExpandedUntil;
    return Big?FVector2D(ViewSize.X-200,260):FVector2D(ViewSize.X-74,HudTop+HeaderSize+12+58);
}
float UACEMobileWidget::RadarRadius()const{return FPlatformTime::Seconds()<RadarExpandedUntil?170.f:58.f;}
int32 UACEMobileWidget::RadarBlipAt(FVector2D Point)const
{
    int32 Best=0;double BestD=FMath::Square(FPlatformTime::Seconds()<RadarExpandedUntil?20.0:16.0);
    for(const auto& Blip:RadarBlips){const double D=FVector2D::DistSquared(Blip.Value,Point);if(D<BestD){BestD=D;Best=Blip.Key;}}
    return Best;
}
FString UACEMobileWidget::UseLabel()const
{
    // Retail has one generic Use button; name what it will do for the selection.
    FACEWorldObject O;
    if(!Client || !Client->GetWorldObject(Client->GetSelectedObject().Guid,O))return TEXT("Use");
    if(O.bIsSelf)return TEXT("Use");
    if(O.bIsPlayer)return TEXT("Trade");
    if(O.IsVendor())return TEXT("Shop");
    if(O.ItemType & ACEItemType::Portal)return TEXT("Enter");
    if(O.IsLifeStone())return TEXT("Attune");
    if(O.IsCorpse())return TEXT("Loot");
    if(O.IsDoor())return TEXT("Open");
    if(O.ItemType & ACEItemType::Creature)return O.IsAttackable()?TEXT("Use"):TEXT("Talk");
    if(O.IsWorldLootable())return TEXT("Pick up");
    return TEXT("Use");
}

// Mac: the log is docked bottom left, always open: tabs, lines and a text field.
// Enter or / starts typing, Return sends, Esc leaves the field (UACEMobileWidget::DesktopKey).
void UACEMobileWidget::RebuildDesktopLog()
{
    namespace K=ACEMobileKit;
    const FSlateRect R=DesktopChatRect();
    auto Tabs=K::Segmented({TEXT("All"),TEXT("Combat"),TEXT("Chat"),TEXT("System"),TEXT("Fellow"),TEXT("Alleg")},LogTab,[this](int32 I){LogTab=I;bLogDirty=true;RebuildLog();});
    static FEditableTextBoxStyle EntryStyle=[](){FEditableTextBoxStyle S=FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");
        const FSlateBrush None=*FCoreStyle::Get().GetBrush("NoBrush");S.SetBackgroundImageNormal(None).SetBackgroundImageHovered(None).SetBackgroundImageFocused(None).SetBackgroundImageReadOnly(None);
        S.SetForegroundColor(FSlateColor(K::Color::Label()));S.SetFocusedForegroundColor(FSlateColor(K::Color::Label()));return S;}();
    const FString Key=BindingLabelForChat();
    auto Field=SNew(SBox).HeightOverride(44).VAlign(VAlign_Center)[SAssignNew(LogEntry,SEditableTextBox).Style(&EntryStyle)
            .Font(K::Font::Callout()).Text(FText::FromString(LogDraft)).Padding(FMargin(0))
            .OnTextChanged_Lambda([this](const FText& T){LogDraft=T.ToString();})
            .OnTextCommitted_Lambda([this](const FText&,ETextCommit::Type Type){if(Type==ETextCommit::OnEnter)SendLogEntry();})];
    // The entry is a line to write on: a hairline that turns violet while you type. Our own
    // placeholder in italics (the engine's hint text is too faint over the world).
    const FString Hint=LogTab==4?TEXT("Message to your fellowship"):LogTab==5?TEXT("Message to your allegiance"):FString::Printf(TEXT("Press %s to talk, /tell name, msg, or @command"),*Key);
    auto Placeholder=SNew(STextBlock).Text(FText::FromString(Hint)).Font(K::Font::Italic(19)).ColorAndOpacity(K::Color::Secondary())
        .ShadowOffset(FVector2D(1,1)).ShadowColorAndOpacity(FLinearColor(0,0,0,.9f))
        .Visibility_Lambda([this](){return LogDraft.IsEmpty()?EVisibility::HitTestInvisible:EVisibility::Collapsed;});
    auto Entry=SNew(SVerticalBox)+SVerticalBox::Slot().AutoHeight()[SNew(SOverlay)+SOverlay::Slot().VAlign(VAlign_Center).Padding(2,0,0,0)[Placeholder]+SOverlay::Slot()[Field]]
        +SVerticalBox::Slot().AutoHeight()[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(0)
            .BorderBackgroundColor_Lambda([this](){return FSlateColor(LogEntry && LogEntry->HasKeyboardFocus()?K::Color::Accent():K::Color::Parchment().CopyWithNewOpacity(.25f));})[SNew(SBox).HeightOverride(1.6f)]];
    auto Body=SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight()[Tabs]
        +SVerticalBox::Slot().FillHeight(1).Padding(2,4)[SAssignNew(LogScroll,SScrollBox).Style(&ACEMobileKit::FadeScrollStyle()).ScrollBarThickness(FVector2D(5,5))
            +SScrollBox::Slot()[SAssignNew(LogLines,SVerticalBox)]]
        +SVerticalBox::Slot().AutoHeight()[Entry];
    LogHost->SetContent(SNew(SScaleBox).Stretch(EStretch::ScaleToFit).Visibility(EVisibility::SelfHitTestInvisible)
        [SNew(SBox).WidthOverride(ViewSize.X).HeightOverride(ViewSize.Y).Visibility(EVisibility::SelfHitTestInvisible)
            [SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
                +SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(R.Left,R.Top,0,0)
                [SNew(SBox).WidthOverride(R.GetSize().X).HeightOverride(R.GetSize().Y)[SNew(STouchBlocker)
                    // No frame: the lines float over the world with shadows on an ink wash (55%)
                    // that keeps them readable over bright stone and grass.
                    [SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(FColor(0x07,0x09,0x0F,0xC0))).Padding(FMargin(12,8))[Body]]]]]]);
    LogHost->SetVisibility(EVisibility::SelfHitTestInvisible);
    bLogDirty=true;RefreshLogLines();
}
FString UACEMobileWidget::BindingLabelForChat() const
{
    const FInputChord C=ACEInputBindings::Get(ACEInputBindings::Action(TEXT("Chat")),0);
    return C.Key.IsValid()?C.Key.GetDisplayName(false).ToString():TEXT("Return");
}
