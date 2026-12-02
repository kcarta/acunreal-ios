// The Map window (Mac and iPhone): a toolbar, the map (SACEMap), search results and a card for
// whatever is selected (set a destination, pin it). Docs/MAPS.md has the decisions.
#include "Mobile/ACEMobileWidget.h"
#include "Mobile/ACEMobileKit.h"
#include "Mobile/ACEMobileMap.h"
#include "Mobile/ACEMobileSettings.h"
#include "ACEClientSubsystem.h"
#include "ACESession.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace K = ACEMobileKit;

namespace
{
// Ink card behind controls that sit on the map.
TSharedRef<SWidget> MapCard(TSharedRef<SWidget> Content)
{
    return K::Material(Content, 0, FMargin(14, 12), false, K::Color::MaterialThick());
}
}

void UACEMobileWidget::FillMapResults()
{
    if (!MapResults.IsValid() || !MapView.IsValid()) return;
    MapResults->ClearChildren();
    const bool bPhone = !ACEMobile::IsDesktopUI();
    const auto Found = MapView->Search(MapSearch, bPhone ? 5 : 8);
    if (MapSearch.TrimStartAndEnd().IsEmpty()) { MapResults->SetVisibility(EVisibility::Collapsed); return; }
    MapResults->SetVisibility(EVisibility::Visible);
    if (Found.IsEmpty())
    {
        MapResults->AddSlot().AutoHeight()[MapCard(K::Text(TEXT("No places by that name. Try a town, a portal, one of your pins, or coordinates such as 42.1N 33.6E."), K::Font::Footnote(), K::Color::Secondary(), true))];
        return;
    }
    auto List = SNew(SVerticalBox);
    for (const auto& Item : Found)
    {
        const FString Title = Item.Name.IsEmpty() ? Item.Detail : Item.Name;
        const FString Sub = Item.Name.IsEmpty() ? FString() : Item.Detail;
        auto Row = SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[K::Text(Title, K::Font::Serif(1, bPhone ? 18 : 17), K::Color::Accent())];
        if (!Sub.IsEmpty()) Row->AddSlot().AutoHeight()[K::Text(Sub, K::Font::Footnote(), K::Color::Secondary(), true)];
        List->AddSlot().AutoHeight()[K::Pressable(SNew(SBox).MinDesiredHeight(bPhone ? 60 : 44).VAlign(VAlign_Center).Padding(FMargin(0, 4))[Row],
            [this, Item]() { MapSearch.Reset(); MapView->Select(Item, true); MapPinName.Reset(); bMapNaming = false; BuildPanel(); }, nullptr, 0, false)];
    }
    MapResults->AddSlot().AutoHeight()[MapCard(List)];
}

TSharedPtr<SWidget> UACEMobileWidget::BuildMapPage(FString& Subtitle, TSharedPtr<SWidget>& Accessory)
{
    if (!Client || !Client->GetSession()) return nullptr;
    bKitWide = true; bKitNoScroll = true;
    const bool bPhone = !ACEMobile::IsDesktopUI();
    if (!MapView.IsValid()) MapView = SNew(SACEMap).GameInstance(GetGameInstance()).Phone(bPhone);
    MapView->OnSelectionChanged = [this]() { MapPinName.Reset(); bMapNaming = false; BuildPanel(); };
    TSharedPtr<FACESession> Session = Client->GetSession();
    const bool bPlace = MapView->IsPlaceView();
    Subtitle = bPlace ? FString(TEXT("This place")) : FString(TEXT("Dereth"));
    const float H = bPhone ? 60.f : 44.f;

    // ---- Toolbar: Dereth / This place, search, where you are, zoom, find me
    auto Bar = SNew(SHorizontalBox);
    if (MapView->IsIndoors())
        Bar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[SNew(SBox).WidthOverride(bPhone ? 250 : 240)
            [K::Segmented({ TEXT("This place"), TEXT("Dereth") }, bPlace ? 0 : 1, [this](int32 I) { MapView->ShowPlace(I == 0); MapSearch.Reset(); BuildPanel(); })]];
    if (!bPlace)
        Bar->AddSlot().FillWidth(1).VAlign(VAlign_Center).Padding(0, 0, 12, 0)
            [K::TextField(MapSearch, bPhone ? TEXT("Search") : TEXT("Search towns, portals, pins"), [this](const FString& V) { MapSearch = V; FillMapResults(); }, [this]() { FillMapResults(); }, false, H)];
    else
        Bar->AddSlot().FillWidth(1)[SNullWidget::NullWidget];
    auto Tool = [&](const FString& Glyph, const FString& Help, TFunction<void()> Run) -> TSharedRef<SWidget>
    {
        if (!bPhone) return K::ToolButton(Glyph, Help, MoveTemp(Run), 44);
        return SNew(SBox).WidthOverride(60).HeightOverride(60)[K::Pressable(SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)[K::Text(Glyph, K::Font::Serif(1, 26), K::Color::Accent())], MoveTemp(Run), nullptr, 0, false)];
    };
    // iPhone zooms by pinching; the buttons would crowd the search field.
    if (!bPhone)
    {
        Bar->AddSlot().AutoWidth().VAlign(VAlign_Center)[Tool(TEXT("−"), TEXT("Zooms out  (scroll)"), [this]() { MapView->ZoomBy(1 / 1.6); })];
        Bar->AddSlot().AutoWidth().VAlign(VAlign_Center)[Tool(TEXT("+"), TEXT("Zooms in  (scroll)"), [this]() { MapView->ZoomBy(1.6); })];
    }
    Bar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 0, 0)[K::Button(TEXT("Find me"), [this]() { MapView->CenterOnPlayer(); }, K::EButton::Plain, true, H)];

    // ---- Where you are, and where you're heading (live)
    TWeakPtr<FACESession> Weak = Session;
    auto Status = SNew(SHorizontalBox);
    if (bPlace)
    {
        // Level picker: explored levels only, top first ("Level 2 of 3 found", never the real total).
        TWeakPtr<SACEMap> WeakMap = MapView;
        auto Step = [this, H](const FString& Label, int32 Dir) -> TSharedRef<SWidget>
        { return K::Button(Label, [this, Dir]() { MapView->StepLevel(Dir); }, K::EButton::Plain, true, H); };
        Status->AddSlot().AutoWidth().VAlign(VAlign_Center)[Step(TEXT("Up"), -1)];
        Status->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0)[SNew(STextBlock).Font(K::Font::Serif(1, bPhone ? 18 : 17)).ColorAndOpacity(K::Color::Label())
            .Text_Lambda([WeakMap]()
            {
                auto M = WeakMap.Pin(); if (!M) return FText::GetEmpty();
                const auto L = M->LevelView();
                if (!L.bReady) return FText::FromString(TEXT("Reading levels…"));
                if (L.Count <= 1) return FText::FromString(TEXT("One level found"));
                FString S = FString::Printf(TEXT("Level %d of %d found"), L.Shown, L.Count);
                if (L.Shown != L.Yours) S += FString::Printf(TEXT(" · you're on %d"), L.Yours);
                return FText::FromString(S);
            })];
        Status->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 22, 0)[Step(TEXT("Down"), 1)];
    }
    else
    {
        Status->AddSlot().AutoWidth().VAlign(VAlign_Center)[K::CapsText(TEXT("You"), K::Color::Tertiary(), 10)];
        Status->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 22, 0)[SNew(STextBlock).Font(K::Font::Footnote()).ColorAndOpacity(K::Color::Label())
            .Text_Lambda([Weak]() { auto S = Weak.Pin(); if (!S) return FText::GetEmpty(); const FACEPosition& P = S->GetPlayerPosition();
                return FText::FromString((uint32(P.CellId) & 0xFFFF) >= 0x100 ? FString(TEXT("Indoors")) : SACEMap::CoordinatesText(P)); })];
    }
    FACEPosition Dest; FString DestName;
    if (Session->GetMapDestination(Dest, DestName))
    {
        Status->AddSlot().AutoWidth().VAlign(VAlign_Center)[K::CapsText(TEXT("Heading to"), K::Color::Tertiary(), 10)];
        Status->AddSlot().FillWidth(1).VAlign(VAlign_Center).Padding(8, 0, 8, 0)[SNew(STextBlock).Font(K::Font::Footnote()).ColorAndOpacity(K::Color::Warning())
            .Text_Lambda([Weak]() { auto S = Weak.Pin(); FACEPosition D; FString N; if (!S || !S->GetMapDestination(D, N)) return FText::GetEmpty();
                double M = 0; const FString Where = N.IsEmpty() ? SACEMap::CoordinatesText(D) : N;
                return FText::FromString(SACEMap::Distance(S->GetPlayerPosition(), D, M) ? Where + TEXT("  ·  ") + SACEMap::DistanceText(M) : Where); })];
        Status->AddSlot().AutoWidth().VAlign(VAlign_Center)[K::Button(TEXT("Clear"), [this]() { if (Client->GetSession()) Client->GetSession()->ClearMapDestination(); BuildPanel(); }, K::EButton::Plain, true, bPhone ? 48 : 36)];
    }
    else Status->AddSlot().FillWidth(1)[SNullWidget::NullWidget];
    if (bPlace)
    {
        TWeakPtr<SACEMap> WeakMap = MapView;
        Status->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 0, 0)[SNew(STextBlock).Font(K::Font::Footnote()).ColorAndOpacity(K::Color::Secondary())
            .Text_Lambda([WeakMap]() { auto M = WeakMap.Pin(); return M ? FText::FromString(M->ExploredSummary()) : FText::GetEmpty(); })];
    }

    // ---- Selection card: what you picked, and what you can do with it
    auto Overlay = SNew(SOverlay) + SOverlay::Slot()[MapView.ToSharedRef()];
    const SACEMap::FSelection& Sel = MapView->GetSelection();
    if (Sel.bValid)
    {
        const FString Title = Sel.Name.IsEmpty() ? SACEMap::CoordinatesText(Sel.Position) : Sel.Name;
        FString Detail = Sel.Detail;
        double Metres = 0;
        if (SACEMap::Distance(Session->GetPlayerPosition(), Sel.Position, Metres)) Detail += (Detail.IsEmpty() ? FString() : TEXT("  ·  ")) + SACEMap::DistanceText(Metres) + TEXT(" away");
        auto Card = SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[K::Text(Title, K::Font::Serif(1, bPhone ? 18 : 20), Sel.PinId ? K::Color::Warning() : K::Color::Label(), true)]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[Tool(TEXT("×"), TEXT("Closes this card"), [this]() { MapView->ClearSelection(); bMapNaming = false; BuildPanel(); })]];
        if (!Detail.IsEmpty() && Detail != Title) Card->AddSlot().AutoHeight().Padding(0, 2, 0, 0)[K::Text(Detail, K::Font::Footnote(), K::Color::Secondary(), true)];
        const bool bIsDestination = Dest.IsValid() && Dest.CellId == Sel.Position.CellId && Dest.Location.Equals(Sel.Position.Location, .5);
        auto Actions = SNew(SHorizontalBox);
        const SACEMap::FSelection Picked = Sel;
        if (bIsDestination)
            Actions->AddSlot().AutoWidth().Padding(0, 0, 10, 0)[K::Button(TEXT("Clear destination"), [this]() { Client->GetSession()->ClearMapDestination(); BuildPanel(); }, K::EButton::Secondary, true, H)];
        else
            Actions->AddSlot().AutoWidth().Padding(0, 0, 10, 0)[K::Button(TEXT("Set destination"), [this, Picked]()
            {
                Client->GetSession()->SetMapDestination(Picked.Position, Picked.Name.IsEmpty() ? SACEMap::CoordinatesText(Picked.Position) : Picked.Name);
                K::Haptic(K::EHaptic::Success); BuildPanel();
            }, K::EButton::Primary, true, H)];
        if (Sel.PinId)
            Actions->AddSlot().AutoWidth()[K::Button(TEXT("Remove pin"), [this, Id = Sel.PinId]() { Client->GetSession()->DeleteMapPin(Id); MapView->ClearSelection(); BuildPanel(); }, K::EButton::Destructive, true, H)];
        else if (!bMapNaming)
            Actions->AddSlot().AutoWidth()[K::Button(TEXT("Pin it"), [this, Picked]() { bMapNaming = true; MapPinName = Picked.Name; BuildPanel(); }, K::EButton::Secondary, true, H)];
        Card->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[Actions];
        if (bMapNaming && !Sel.PinId)
        {
            auto Save = [this, Picked]()
            {
                const FString Name = MapPinName.TrimStartAndEnd().IsEmpty() ? (Picked.Name.IsEmpty() ? SACEMap::CoordinatesText(Picked.Position) : Picked.Name) : MapPinName;
                Client->GetSession()->SaveMapPin(0, Picked.Position, Name);
                bMapNaming = false; MapView->ClearSelection(); K::Haptic(K::EHaptic::Success); BuildPanel();
            };
            Card->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(0, 0, 10, 0)[K::TextField(MapPinName, TEXT("Name this pin"), [this](const FString& V) { MapPinName = V.Left(64); }, Save, false, H)]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[K::Button(TEXT("Save pin"), Save, K::EButton::Primary, true, H)]];
        }
        Overlay->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(bPhone ? 6 : 10)[SNew(SBox).WidthOverride(bPhone ? 400 : 460)[MapCard(Card)]];
    }
    // Search results float over the top left of the map while typing.
    MapResults = SNew(SVerticalBox);
    Overlay->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(10)[SNew(SBox).WidthOverride(bPhone ? 420 : 460)[MapResults.ToSharedRef()]];
    FillMapResults();

    auto Body = SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Bar]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Status]
        + SVerticalBox::Slot().FillHeight(1).Padding(0, 0, 0, bPhone ? 6 : 10)[K::Material(Overlay, 0, FMargin(0), true, K::Color::Ink())];
    return Body;
}
