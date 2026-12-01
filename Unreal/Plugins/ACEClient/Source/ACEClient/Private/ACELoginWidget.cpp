#include "ACELoginWidget.h"
#include "UI/ACERetailTextBlock.h"
#include "ACELoginSettings.h"
#include "ACEClientSubsystem.h"
#include "ACESession.h"
#include "ACEDatSubsystem.h"
#include "Mobile/ACEMobileSettings.h"
#include "Components/EditableTextBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/SizeBoxSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Border.h"
#include "Components/ScrollBox.h"
#include "Blueprint/WidgetTree.h"
#include "Engine/GameInstance.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateColor.h"
#include "Widgets/SWidget.h"

void UACECharacterRowButton::HandleClicked()
{
	if (UACELoginWidget* Owner = OwnerWidget.Get())
	{
		Owner->SelectCharacterIndex(CharacterIndex);
	}
}

namespace
{
	const FLinearColor ACERowColor(0.025f, 0.012f, 0.004f, 1.f);
	const FLinearColor ACERowSelectedColor(0.19f, 0.002f, 0.001f, 1.f);
	const FLinearColor ACETextColor(0.94f, 0.89f, 0.76f, 1.f);
}

void UACELoginWidget::SelectCharacterIndex(int32 Index)
{
	if (!CachedCharacters.IsValidIndex(Index))
	{
		return;
	}
	SelectedCharacterIndex = Index;
	SelectedCharacterId = CachedCharacters[Index].CharacterId;
	if (Client && Client->GetSession()) Client->GetSession()->SetPreferredCharacterId(SelectedCharacterId);
	SetStatus(FString::Printf(TEXT("Selected %s"), *CachedCharacters[Index].Name));
	UpdateCharacterRowHighlight();
}

void UACELoginWidget::DoEnterSelectedCharacter()
{
	if (!Client)
	{
		return;
	}
	if (SelectedCharacterId == 0 && CachedCharacters.Num() > 0)
	{
		SelectedCharacterId = CachedCharacters[0].CharacterId;
	}
	if (SelectedCharacterId == 0)
	{
		SetStatus(TEXT("No character selected"));
		return;
	}
	Client->EnterWorld(SelectedCharacterId);
}

void UACELoginWidget::HandleState(EACESessionState NewState)
{
	// The retail connect screen's left vial follows the login handshake.
	switch (NewState)
	{
	case EACESessionState::Connecting:
		SetStatus(TEXT("Connecting..."));
		ShowConnectScreen();
		SetConnectStep(.05f, .45f, TEXT("Connecting to server..."));
		break;
	case EACESessionState::AwaitConnectRequest:
		SetStatus(TEXT("Awaiting ConnectRequest"));
		if (ConnectPhase == 0) SetConnectStep(.45f, .9f, TEXT("Logging in..."));
		break;
	case EACESessionState::AwaitCharacterList:
		SetStatus(TEXT("Waiting for the server's character list..."));
		MarkConnected(); // The server accepted the connection; the update vial runs while the list arrives.
		break;
	case EACESessionState::CharacterSelect:
		// The controller removes this card only once the DAT screen is ready.
		// Do not overwrite a loading failure set by its character-list handler.
		MarkConnected();
		break;
	case EACESessionState::EnteringWorld: SetStatus(TEXT("Entering world...")); break;
	case EACESessionState::InWorld:
		SetStatus(TEXT("In world"));
		EndConnectScreen();
		SetVisibility(ESlateVisibility::Collapsed);
		break;
	case EACESessionState::Disconnected:
	case EACESessionState::Failed:
	{
		const auto Session = Client ? Client->GetSession() : nullptr;
		const FString Reason = NewState == EACESessionState::Failed
			? (Session && !Session->GetConnectionError().IsEmpty() ? Session->GetConnectionError() : TEXT("Connection failed (see log)"))
			: TEXT("Disconnected");
		SetStatus(Reason);
		SetVisibility(ESlateVisibility::Visible);
		if (NewState == EACESessionState::Failed && IsConnectScreenVisible() && UACEMobileSettings::IsEnabled())
		{
			// iPhone and Mac interfaces: no retail failure screen. Back to the launcher at once,
			// which shows the reason in its status line, with Enter Dereth to try again.
			EndConnectScreen();
		}
		else if (NewState == EACESessionState::Failed && IsConnectScreenVisible())
		{
			// Show the reason while the mana drains, then return to the lobby.
			SetConnectStep(0.f, 0.f, TEXT("Connection failed"));
			if (ConnectDetail) ConnectDetail->SetText(FText::FromString(Reason));
			if (ConnectCancelButton) ConnectCancelButton->SetVisibility(ESlateVisibility::Collapsed);
			ConnectFailTime = 0.f;
		}
		else if (NewState == EACESessionState::Disconnected && !bSuppressConnectDisconnect && ConnectFailTime < 0.f)
		{
			EndConnectScreen();
		}
		break;
	}
	default: break;
	}
}

void UACELoginWidget::HandleCharacters(const TArray<FACECharacterInfo>& Characters, const FString& /*ServerName*/)
{
	// Cache only — retail character select owns the list UI after login.
	CachedCharacters = Characters;
	SelectedCharacterIndex = INDEX_NONE;
	SelectedCharacterId = 0;
	if (Characters.Num() > 0)
	{
		const int32 Preferred = Client && Client->GetSession() ? Client->GetSession()->GetPreferredCharacterId() : 0;
		SelectedCharacterIndex = Characters.IndexOfByPredicate([Preferred](const FACECharacterInfo& C) { return C.CharacterId == Preferred; });
		if (SelectedCharacterIndex == INDEX_NONE) SelectedCharacterIndex = 0;
		SelectedCharacterId = Characters[SelectedCharacterIndex].CharacterId;
	}
	if (CharacterListLabel)
	{
		CharacterListLabel->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (CharacterListSizeBox)
	{
		CharacterListSizeBox->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (EnterWorldButton)
	{
		EnterWorldButton->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UACELoginWidget::RebuildCharacterRows()
{
	if (!CharacterListBox || !WidgetTree)
	{
		return;
	}

	CharacterListBox->ClearChildren();
	CharacterRowButtons.Reset();

	for (int32 i = 0; i < CachedCharacters.Num(); ++i)
	{
		const FACECharacterInfo& Info = CachedCharacters[i];

		UACECharacterRowButton* Row = WidgetTree->ConstructWidget<UACECharacterRowButton>(
			UACECharacterRowButton::StaticClass(), *FString::Printf(TEXT("CharacterRow%d"), i));
		Row->CharacterIndex = i;
		Row->OwnerWidget = this;
		Row->SetVisibility(ESlateVisibility::Visible);
		Row->OnClicked.AddDynamic(Row, &UACECharacterRowButton::HandleClicked);

		USizeBox* RowSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		RowSizeBox->SetMinDesiredHeight(40.f);
		RowSizeBox->SetVisibility(ESlateVisibility::Visible);

		UTextBlock* RowText = WidgetTree->ConstructWidget<UTextBlock>(UACERetailTextBlock::StaticClass());
		RowText->SetText(FText::FromString(Info.Name));
		RowText->SetColorAndOpacity(FSlateColor(ACETextColor));
		RowText->SetVisibility(ESlateVisibility::Visible);
		RowSizeBox->AddChild(RowText);
		if (USizeBoxSlot* PadSlot = Cast<USizeBoxSlot>(RowText->Slot))
		{
			PadSlot->SetPadding(FMargin(12.f, 0.f));
			PadSlot->SetHorizontalAlignment(HAlign_Left);
			PadSlot->SetVerticalAlignment(VAlign_Center);
		}

		Row->AddChild(RowSizeBox);

		if (UScrollBoxSlot* RowSlot = Cast<UScrollBoxSlot>(CharacterListBox->AddChild(Row)))
		{
			RowSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));
		}

		CharacterRowButtons.Add(Row);
	}

	UpdateCharacterRowHighlight();
}

void UACELoginWidget::UpdateCharacterRowHighlight()
{
	for (int32 i = 0; i < CharacterRowButtons.Num(); ++i)
	{
		UACECharacterRowButton* Row = CharacterRowButtons[i];
		if (!Row)
		{
			continue;
		}
		const FLinearColor RowColor = (i == SelectedCharacterIndex) ? ACERowSelectedColor : ACERowColor;
		FButtonStyle Style = Row->GetStyle();
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::Box;
		Brush.TintColor = FSlateColor(RowColor);
		Style.Normal = Brush;
		Style.Hovered = Brush;
		Style.Hovered.TintColor = FSlateColor(RowColor * 1.2f);
		Style.Pressed = Brush;
		Style.Pressed.TintColor = FSlateColor(RowColor * 0.85f);
		Row->SetStyle(Style);
	}
}

void UACELoginWidget::HandleLog(const FString& Message)
{
	SetStatus(Message);
}

void UACELoginWidget::SetUseDatIntroBackdrop(bool bUse)
{
	bUseDatIntroBackdrop = bUse;
	if (!BackdropBorder)
	{
		return;
	}
	// The launcher owns its backdrop even after logout, when the gameplay world
	// or intro actor may still be present. Character selection has its own scene.
	BackdropBorder->SetBrushColor(FLinearColor::Black);
	BackdropBorder->SetVisibility(ESlateVisibility::Visible);
}

void UACELoginWidget::SetStatus(const FString& Msg)
{
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(Msg));
		if (auto* Container=Cast<UBorder>(StatusText->GetParent()))
			Container->SetVisibility(Msg.IsEmpty()?ESlateVisibility::Collapsed:ESlateVisibility::Visible);
		// Icon: 2 problem, 3 in progress, otherwise 1 (done). The lobby clears it after 8 seconds.
		const FString Lower=Msg.ToLower();
		const bool bProblem=Lower.Contains(TEXT("could not"))||Lower.Contains(TEXT("fail"))||Lower.Contains(TEXT("error"))||Lower.Contains(TEXT("missing"))
			||Lower.Contains(TEXT("unavailable"))||Lower.Contains(TEXT("required"))||Lower.Contains(TEXT("invalid"))||Lower.Contains(TEXT("already"))
			||Lower.StartsWith(TEXT("enter "))||Lower.StartsWith(TEXT("choose "))||Lower.StartsWith(TEXT("select "))||Lower.StartsWith(TEXT("remove an"));
		const bool bBusy=Lower.StartsWith(TEXT("connecting"))||Lower.StartsWith(TEXT("refreshing"))||Lower.StartsWith(TEXT("waiting"))||Lower.StartsWith(TEXT("awaiting"));
		StatusKind=Msg.IsEmpty()?0:bProblem?2:bBusy?3:1;
		StatusSetTime=Msg.IsEmpty()?0.0:FPlatformTime::Seconds();
	}
}
