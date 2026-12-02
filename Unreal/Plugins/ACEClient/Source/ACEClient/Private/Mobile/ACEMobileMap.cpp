#include "Mobile/ACEMobileMap.h"
#include "Mobile/ACEMobileKit.h"
#include "Mods/ACEWaypoint.h"
#include "UI/ACERetailMap.h"
#include "UI/ACEUIResourceResolver.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "Dat/ACEDatCursor.h"
#include "Dat/ACEDatDatabase.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Misc/CommandLine.h"
#include "Algo/Reverse.h"
#include "Misc/Parse.h"

namespace K = ACEMobileKit;

namespace
{
// Codex palette (Docs/macOS/DESIGN.md). Map lines are drawing, not text; every label sits on an ink plate.
const FLinearColor Ink(FColor(0x07, 0x09, 0x0F)), Parch(FColor(0xEA, 0xE1, 0xCB)), Label(FColor(0xF6, 0xEF, 0xDE));
const FLinearColor Violet(FColor(0xB4, 0xA8, 0xFF)), Gold(FColor(0xC9, 0xA2, 0x4A)), Amber(FColor(0xF2, 0xB3, 0x5A));
const FLinearColor OtherFloorLine(FColor(0x7A, 0x73, 0x66));

const FSlateBrush* White() { return FCoreStyle::Get().GetBrush("WhiteBrush"); }

bool Indoor(uint32 Cell) { return (Cell & 0xFFFFu) >= 0x100u && (Cell & 0xFFFFu) != 0xFFFFu; }

FVector2D TownPoint(const ACERetailMap::FLocation& L)
{
    // Retail gmMapUI locations are in the 257 x 267 map image; the art spans -101.95 .. 102.05.
    return FVector2D((L.X + L.Width * .5) / 257. * 204. - 101.95, 102.05 - (L.Y + L.Height * .5) / 267. * 204.);
}

void Lines(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const TArray<FVector2D>& P, FLinearColor C, float W)
{
    if (P.Num() > 1) FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), P, ESlateDrawEffect::None, C, true, W);
}

void Box(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FVector2D At, FVector2D Size, FLinearColor C)
{
    FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(Size, FSlateLayoutTransform(At)), White(), ESlateDrawEffect::None, C);
}

void Poly(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const TArray<FVector2D>& P, FLinearColor C)
{
    if (P.Num() < 3) return;
    TArray<FSlateVertex> V; TArray<SlateIndex> I;
    const FColor Color = C.ToFColor(true);
    for (const FVector2D& Point : P) V.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(G.GetAccumulatedRenderTransform(), FVector2f(Point), FVector2f(.5f, .5f), Color));
    for (int32 J = 2; J < P.Num(); ++J) { I.Add(0); I.Add(SlateIndex(J - 1)); I.Add(SlateIndex(J)); }
    FSlateDrawElement::MakeCustomVerts(Out, Layer, FSlateApplication::Get().GetRenderer()->GetResourceHandle(*White()), V, I, nullptr, 0, 0);
}

TArray<FVector2D> Diamond(FVector2D C, float R) { return { C + FVector2D(0, -R), C + FVector2D(R, 0), C + FVector2D(0, R), C + FVector2D(-R, 0) }; }

TArray<FVector2D> Ring(FVector2D C, float R)
{
    TArray<FVector2D> P;
    for (int32 J = 0; J <= 24; ++J) { const double A = J * UE_DOUBLE_PI / 12; P.Add(C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R); }
    return P;
}

void Dashed(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FVector2D A, FVector2D B, FLinearColor C, float W, float Dash)
{
    const double Len = (B - A).Size(); if (Len < 1) return;
    const FVector2D D = (B - A) / Len;
    for (double T = 0; T < Len; T += Dash * 2) Lines(Out, Layer, G, { A + D * T, A + D * FMath::Min(Len, T + Dash) }, C, W);
}

/** Text on a tight ink plate (owner's rule: no text loose on a picture). */
FVector2D PlateText(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FVector2D At, const FString& S, const FSlateFontInfo& Font, FLinearColor C, FVector2D Bounds, bool bCenter = false)
{
    const FVector2D Size = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(S, Font);
    const FVector2D Pad(5, 2);
    if (bCenter) At.X -= Size.X * .5;
    At.X = FMath::Clamp(At.X, Pad.X + 2, FMath::Max(Pad.X + 2, Bounds.X - Size.X - Pad.X - 2));
    At.Y = FMath::Clamp(At.Y, Pad.Y + 2, FMath::Max(Pad.Y + 2, Bounds.Y - Size.Y - Pad.Y - 2));
    Box(Out, Layer, G, At - Pad, Size + Pad * 2, Ink.CopyWithNewOpacity(.86f));
    FSlateDrawElement::MakeText(Out, Layer + 1, G.ToPaintGeometry(Size, FSlateLayoutTransform(At)), S, Font, ESlateDrawEffect::None, C);
    return Size;
}
}

// ------------------------------------------------------------------ setup

void SACEMap::Construct(const FArguments& Args)
{
    Game = Args._GameInstance; bPhone = Args._Phone;
    SetClipping(EWidgetClipping::ClipToBounds);
    if (UGameInstance* GI = Game.Get())
    {
        Resources.Reset(NewObject<UACEUIResourceResolver>());
        Resources->Initialize(GI->GetSubsystem<UACEDatSubsystem>());
        // Retail's painted Dereth (gmMapUI, 257 x 267: grainy when enlarged) shows until the
        // 2048 x 2048 DAT terrain overview is ready; detailed tiles replace that as you zoom in.
        WorldArt.Reset(Resources->ResolveTexture(0x0600127D));
        WorldBrush.SetResourceObject(WorldArt.Get()); WorldBrush.DrawAs = ESlateBrushDrawType::Image;
        Tiles.SetWantOverview(true);
    }
    if (UACEClientSubsystem* C = Client()) Player = C->GetSession() ? C->GetSession()->GetPlayerPosition() : FACEPosition();
    bPlace = IsIndoors();
    if (bPlace) PlaceLandblock = uint32(Player.CellId) & 0xFFFF0000u;
#if !UE_BUILD_SHIPPING
    // Screenshot harness: -ACEPreviewMapWorld, -ACEPreviewMapExplore=<metres>, -ACEPreviewMapFind=<name>.
    FParse::Value(FCommandLine::Get(), TEXT("ACEPreviewMapExplore="), PreviewExplore);
    FParse::Value(FCommandLine::Get(), TEXT("ACEPreviewMapFind="), PreviewFind);
    // -ACEPreviewMapLandblock=01D4 [-ACEPreviewMapCell=0123]: draw another place, standing in that cell.
    FString Hex;
    if (FParse::Value(FCommandLine::Get(), TEXT("ACEPreviewMapLandblock="), Hex)) PreviewLandblock = FParse::HexNumber(*Hex) << 16;
    if (FParse::Value(FCommandLine::Get(), TEXT("ACEPreviewMapCell="), Hex)) PreviewCell = uint16(FParse::HexNumber(*Hex));
    FParse::Value(FCommandLine::Get(), TEXT("ACEPreviewMapStep="), PreviewStep); // look this many levels down (or up, negative)
    if (PreviewLandblock) { bPlace = true; PlaceLandblock = PreviewLandblock; }
    if (FParse::Param(FCommandLine::Get(), TEXT("ACEPreviewMapWorld"))) { bPlace = false; bFollowIndoors = false; }
#endif
}

UACEClientSubsystem* SACEMap::Client() const
{
    UGameInstance* GI = Game.Get();
    return GI ? GI->GetSubsystem<UACEClientSubsystem>() : nullptr;
}

bool SACEMap::IsIndoors() const { return Indoor(uint32(Player.CellId)); }

void SACEMap::ShowPlace(bool bValue)
{
    if (bValue && !IsIndoors()) return;
    bPlace = bValue; bFollowIndoors = bValue; bCenterPending = true;
    if (bPlace && PlaceLandblock != (uint32(Player.CellId) & 0xFFFF0000u)) ResetPlace();
    NextMarkers = 0; Selection = FSelection();
}

void SACEMap::ResetPlace()
{
    PlaceLandblock = uint32(Player.CellId) & 0xFFFF0000u;
    Contours = FACEDungeonMapContours(); Environments.Reset();
    CellIndex = 0; CellCount = 0; NextCellRetry = 0; ExploredRevision = 0; Explored.Reset();
    CellInfo.Reset(); LevelZ.Reset(); bLevelsReady = false; ViewLevel = INDEX_NONE;
    PlacePan = FVector2D::ZeroVector; bCenterPending = true;
}

// ------------------------------------------------------------------ projection

double SACEMap::PixelsPerUnit(FVector2D Size) const
{
    // World: Zoom 1 fits all 204 map units; Place: Zoom 1 fits 1.5 units (360 m).
    return FMath::Min(Size.X, Size.Y) * ZoomValue() / (bPlace ? 1.5 : 204.);
}

FVector2D SACEMap::Center() const
{
    if (!bPlace) return FVector2D::ZeroVector;
    FACEPosition P; P.CellId = int32(PlaceLandblock | 0x100); P.Location = FVector(96, 96, 0);
    return ACEWaypoint::Coordinates(P);
}

FVector2D SACEMap::Project(FVector2D Point, FVector2D Size) const
{
    const FVector2D D = (Point - Center()) * PixelsPerUnit(Size);
    return Size * .5 + PanValue() + FVector2D(D.X, -D.Y);
}

FVector2D SACEMap::Unproject(FVector2D Screen, FVector2D Size) const
{
    const FVector2D D = (Screen - Size * .5 - PanValue()) / PixelsPerUnit(Size);
    return Center() + FVector2D(D.X, -D.Y);
}

FACEPosition SACEMap::PositionAt(FVector2D MapPoint) const
{
    const FVector2D G = (MapPoint + FVector2D(101.95, 101.95)) * 240.0;
    const int32 X = FMath::Clamp(FMath::FloorToInt(G.X / 192.0), 0, 254), Y = FMath::Clamp(FMath::FloorToInt(G.Y / 192.0), 0, 254);
    const FVector2D Local = G - FVector2D(X * 192.0, Y * 192.0);
    FACEPosition P;
    if (bPlace)
    {
        // The nearest explored room on the level being shown, so a pin or destination keeps its level.
        const uint32 LX = (PlaceLandblock >> 24) & 0xFF, LY = (PlaceLandblock >> 16) & 0xFF;
        const FVector2D InPlace(G.X - LX * 192.0, G.Y - LY * 192.0);
        const int32 Shown = ShownLevel();
        uint16 Best = uint16(uint32(Player.CellId) & 0xFFFFu); double BestD = MAX_dbl;
        for (uint16 Cell : Explored)
            if (const FCellInfo* I = CellInfo.Find(Cell); I && I->Levels.Contains(Shown))
            { const double D = FVector2D::DistSquared(FVector2D(I->Center), InPlace); if (D < BestD) { BestD = D; Best = Cell; } }
        P.CellId = int32(PlaceLandblock | Best);
        P.Location = FVector(InPlace.X, InPlace.Y, LevelZ.IsValidIndex(Shown) ? LevelZ[Shown] : Player.Location.Z);
        return P;
    }
    const int32 Cell = 1 + FMath::Clamp(int32(Local.X / 24), 0, 7) * 8 + FMath::Clamp(int32(Local.Y / 24), 0, 7);
    P.CellId = int32((uint32(X) << 24) | (uint32(Y) << 16) | uint32(Cell));
    P.Location = FVector(Local.X, Local.Y, 0);
    return P;
}

void SACEMap::ZoomAround(double Factor, FVector2D Screen)
{
    if (!FMath::IsFinite(Factor) || Factor <= 0) return;
    const double Old = Zoom();
    Zoom() = bPlace ? FMath::Clamp(Old * Factor, .5, 40.) : FMath::Clamp(Old * Factor, .9, 400.);
    Pan() = Screen - LastSize * .5 - (Screen - LastSize * .5 - Pan()) * (Zoom() / Old);
}

void SACEMap::ZoomBy(double Factor) { ZoomAround(Factor, LastSize * .5); }

FACEPosition SACEMap::WorldPlayer() const
{
    // Inside, Dereth shows where you went in: dungeon coordinates are not places on the map.
    if (!IsIndoors()) return Player;
    UACEClientSubsystem* C = Client();
    return C && C->GetSession() ? C->GetSession()->GetMapLastOutdoor() : FACEPosition();
}

void SACEMap::CenterOnPlayer()
{
    const FACEPosition Me = bPlace ? Player : WorldPlayer();
    if (bPlace) ViewLevel = INDEX_NONE;
    Pan() = FVector2D::ZeroVector;
    if (!Me.IsValid()) { if (!bPlace) WorldZoom = 1; bCenterPending = false; return; }
    const FVector2D At = Project(ACEWaypoint::Coordinates(Me), LastSize);
    Pan() = LastSize * .5 - At;
    bCenterPending = false;
}

// ------------------------------------------------------------------ text helpers

FString SACEMap::CoordinatesText(const FACEPosition& Position)
{
    if (!Position.IsValid()) return FString();
    return ACEWaypoint::Format(ACEWaypoint::Coordinates(Position));
}

bool SACEMap::Distance(const FACEPosition& A, const FACEPosition& B, double& Out)
{
    if (!A.IsValid() || !B.IsValid()) return false;
    const bool IA = Indoor(uint32(A.CellId)), IB = Indoor(uint32(B.CellId));
    if (IA != IB || (IA && (uint32(A.CellId) & 0xFFFF0000u) != (uint32(B.CellId) & 0xFFFF0000u))) return false;
    Out = (ACEWaypoint::Coordinates(A) - ACEWaypoint::Coordinates(B)).Size() * 240.0;
    return true;
}

FString SACEMap::DistanceText(double M)
{
    return M >= 1000 ? FString::Printf(TEXT("%.1f km"), M / 1000.0) : FString::Printf(TEXT("%d m"), FMath::RoundToInt(M));
}

FString SACEMap::NearestTown(FVector2D Point) const
{
    double Best = 6.0; FString Name; // within ~1.4 km
    for (const auto& L : ACERetailMap::Locations)
    {
        const double D = (TownPoint(L) - Point).Size();
        if (D < Best) { Best = D; Name = L.Name; }
    }
    return Name;
}

FString SACEMap::PlaceDetail(const FACEMapPlace& Place) const
{
    if (Place.Kind == 2) return TEXT("Lifestone");
    if (!Place.Destination.IsValid()) return TEXT("Portal");
    if (Indoor(uint32(Place.Destination.CellId))) return TEXT("Portal into a dungeon");
    const FVector2D To = ACEWaypoint::Coordinates(Place.Destination);
    const FString Town = NearestTown(To);
    return FString::Printf(TEXT("Portal to %s%s%s"), *ACEWaypoint::Format(To), Town.IsEmpty() ? TEXT("") : TEXT(", near "), *Town);
}

FString SACEMap::ExploredSummary() const
{
    const int32 N = Explored.Num();
    return N == 1 ? FString(TEXT("1 room explored")) : FString::Printf(TEXT("%d rooms explored"), N);
}

// ------------------------------------------------------------------ markers and search

void SACEMap::RefreshMarkers()
{
    Markers.Reset();
    UACEClientSubsystem* C = Client(); FACESession* S = C ? C->GetSession().Get() : nullptr;
    if (!bPlace)
    {
        for (const auto& L : ACERetailMap::Locations)
        {
            FMarker M; M.Point = TownPoint(L); M.Name = L.Name; M.Kind = Town; M.bMajor = L.Width >= 7;
            M.Position = PositionAt(M.Point); M.Detail = M.bMajor ? TEXT("Town") : TEXT("Outpost");
            Markers.Add(M);
        }
        if (S)
            for (const FACEMapPlace& P : S->GetMapPlaces())
            {
                FMarker M; M.Position = P.Position; M.Point = ACEWaypoint::Coordinates(P.Position);
                M.Name = P.Name; M.Kind = P.Kind == 2 ? Lifestone : Portal; M.Detail = PlaceDetail(P);
                Markers.Add(M);
            }
    }
    else if (S)
    {
        // Portals you can actually see in rooms you have explored (never in unexplored ones).
        for (const auto& Pair : S->GetWorldObjects())
        {
            const FACEWorldObject& O = Pair.Value;
            if (!O.Position.IsValid() || !(O.ItemType & ACEItemType::Portal)) continue;
            const uint32 Cell = uint32(O.Position.CellId);
            if ((Cell & 0xFFFF0000u) != PlaceLandblock || !S->IsMapCellExplored(Cell)) continue;
            FMarker M; M.Position = O.Position; M.Point = ACEWaypoint::Coordinates(O.Position); M.Name = O.Name; M.Kind = Portal; M.Detail = TEXT("Portal");
            Markers.Add(M);
        }
    }
    if (S)
        for (const FACEMapPin& Saved : S->GetMapPins())
        {
            const uint32 Cell = uint32(Saved.Position.CellId);
            if (bPlace ? (!Indoor(Cell) || (Cell & 0xFFFF0000u) != PlaceLandblock) : Indoor(Cell)) continue;
            FMarker M; M.Position = Saved.Position; M.Point = ACEWaypoint::Coordinates(Saved.Position); M.Name = Saved.Name;
            M.Kind = Pin; M.PinId = Saved.Id; M.Detail = TEXT("Your pin");
            Markers.Add(M);
        }
}

TArray<SACEMap::FSelection> SACEMap::Search(const FString& Text, int32 Max) const
{
    TArray<FSelection> Out;
    const FString Needle = Text.TrimStartAndEnd();
    if (Needle.IsEmpty()) return Out;
    // Coordinates typed directly ("42.1N 33.6E") jump there.
    FVector2D At;
    if (!bPlace && ACEWaypoint::Parse(Needle, At))
    {
        FSelection S; S.bValid = true; S.Position = PositionAt(At); S.Detail = ACEWaypoint::Format(At); Out.Add(S);
        return Out;
    }
    // Pins first, then towns, then portals and lifestones.
    for (uint8 Kind : { uint8(Pin), uint8(Town), uint8(Portal), uint8(Lifestone) })
        for (const FMarker& M : Markers)
            if (M.Kind == Kind && M.Name.Contains(Needle, ESearchCase::IgnoreCase) && Out.Num() < Max)
            {
                FSelection S; S.bValid = true; S.Position = M.Position; S.Name = M.Name; S.Detail = M.Detail; S.PinId = M.PinId; Out.Add(S);
            }
    return Out;
}

void SACEMap::Select(const FSelection& Value, bool bCenter)
{
    Selection = Value;
    if (bCenter && Value.bValid)
    {
        const FVector2D At = Project(ACEWaypoint::Coordinates(Value.Position), LastSize);
        Pan() += LastSize * .5 - At;
        if (!bPlace && WorldZoom < 10) ZoomAround(10 / WorldZoom, LastSize * .5);
    }
}

void SACEMap::TapAt(FVector2D Screen)
{
    // Nearest marker under the finger or pointer, else the spot itself.
    const double Reach = bPhone ? 30 : 16;
    double Best = Reach; int32 Hit = INDEX_NONE;
    for (const auto& P : Painted) { const double D = (P.Value - Screen).Size(); if (D < Best) { Best = D; Hit = P.Key; } }
    FSelection S; S.bValid = true;
    if (Markers.IsValidIndex(Hit))
    {
        const FMarker& M = Markers[Hit];
        S.Position = M.Position; S.Name = M.Name; S.Detail = M.Detail; S.PinId = M.PinId;
    }
    else
    {
        const FVector2D Point = Unproject(Screen, LastSize);
        S.Position = PositionAt(Point);
        if (!bPlace) { const FString Town = NearestTown(Point); S.Detail = ACEWaypoint::Format(Point) + (Town.IsEmpty() ? FString() : TEXT(", near ") + Town); }
        else S.Detail = TEXT("A spot in this place");
    }
    // Tapping the same thing again deselects it.
    if (Selection.bValid && Selection.Name == S.Name && !S.Name.IsEmpty()) S = FSelection();
    Selection = S;
    if (OnSelectionChanged) OnSelectionChanged();
}

// ------------------------------------------------------------------ tick

void SACEMap::Tick(const FGeometry& G, const double Now, const float Delta)
{
    SLeafWidget::Tick(G, Now, Delta);
    LastSize = G.GetLocalSize();
    UACEClientSubsystem* C = Client(); FACESession* S = C ? C->GetSession().Get() : nullptr;
    if (!S) return;
    Player = S->GetPlayerPosition();
#if !UE_BUILD_SHIPPING
    if (PreviewLandblock)
    {
        Player.CellId = int32(PreviewLandblock | (PreviewCell ? PreviewCell : 0x100));
        if (const FCellInfo* I = CellInfo.Find(PreviewCell)) Player.Location = I->Center + FVector(0, 0, .5);
    }
#endif
    const bool In = IsIndoors();
    const uint32 LB = uint32(Player.CellId) & 0xFFFF0000u;
    // Follow the player in and out of places, unless they chose to look at Dereth from inside.
    if (In && !bPlace && bFollowIndoors) { bPlace = true; NextMarkers = 0; }
    if (!In && bPlace) { bPlace = false; bFollowIndoors = true; bCenterPending = true; NextMarkers = 0; Selection = FSelection(); }
    if (!In) bFollowIndoors = true;
    if (bPlace && LB != PlaceLandblock) { ResetPlace(); NextMarkers = 0; Selection = FSelection(); }
    if (bCenterPending && LastSize.X > 10) CenterOnPlayer();

    if (bPlace)
    {
        UACEDatSubsystem* Dat = Game.IsValid() ? Game->GetSubsystem<UACEDatSubsystem>() : nullptr;
        if (Dat && !CellCount && Now >= NextCellRetry)
        {
            NextCellRetry = Now + .5;
            FACEDatLandblockInfo Info;
            if (Dat->IsCellReady() && Dat->LoadLandblockInfo(PlaceLandblock, Info)) { CellCount = FMath::Min(Info.NumCells, 4096u); ExploredRevision = 0; }
        }
        if (CellIndex < CellCount) LoadPlaceCells();
        else if (CellCount && !bLevelsReady) BuildLevels();
#if !UE_BUILD_SHIPPING
        if (PreviewLandblock && bLevelsReady && !PreviewCell && !LevelZ.IsEmpty())
        {
            // Stand in a room on a middle level.
            const int32 Mid = LevelZ.Num() / 2;
            for (const auto& Pair : CellInfo) if (!Pair.Value.bRamp && Pair.Value.Levels.Contains(Mid)) { PreviewCell = Pair.Key; break; }
            Player.CellId = int32(PreviewLandblock | PreviewCell);
            if (const FCellInfo* I = CellInfo.Find(PreviewCell)) Player.Location = I->Center + FVector(0, 0, .5);
            bCenterPending = true;
        }
        if (PreviewExplore > 0 && bLevelsReady && (!PreviewLandblock || PreviewCell) && Contours.IsComplete())
        {
            // Everything within this many metres (in 3D, so other levels too) counts as explored.
            for (const auto& T : Contours.Triangles)
                if (FVector::Dist(T.A, Player.Location) < PreviewExplore) S->DebugMarkMapCellExplored(PlaceLandblock | T.Cell);
            PreviewExplore = 0;
        }
        if (PreviewStep && bLevelsReady && PreviewExplore == 0 && ExploredRevision == S->GetMapRevision())
        { for (int32 J = 0; J < FMath::Abs(PreviewStep); ++J) StepLevel(PreviewStep > 0 ? 1 : -1); PreviewStep = 0; }
#endif
        else if (CellCount && !Contours.IsComplete()) Contours.BuildStep();
        if (ExploredRevision != S->GetMapRevision())
        {
            ExploredRevision = S->GetMapRevision(); Explored.Reset();
            for (uint32 I = 0; I < FMath::Max(CellCount, 1u) && I < 4096; ++I)
                if (S->IsMapCellExplored(PlaceLandblock | (0x100 + I))) Explored.Add(uint16(0x100 + I));
        }
    }
    else if (UACEDatSubsystem* Dat = Game.IsValid() ? Game->GetSubsystem<UACEDatSubsystem>() : nullptr; Dat && Dat->IsCellReady())
    {
        FBox2D Visible(ForceInit);
        for (const FVector2D Corner : { FVector2D::ZeroVector, FVector2D(LastSize.X, 0), LastSize, FVector2D(0, LastSize.Y) }) Visible += Unproject(Corner, LastSize);
        const FVector2D Origin = G.LocalToAbsolute(FVector2D::ZeroVector);
        const double DisplayScale = (FVector2D(G.LocalToAbsolute(FVector2D(1, 0))) - Origin).Size();
        Tiles.Update(Dat->GetDatDirectory(), Visible, PixelsPerUnit(LastSize) * DisplayScale);
    }
    if (Now >= NextMarkers || MarkerRevision != S->GetMapRevision())
    {
        NextMarkers = Now + 1.0; MarkerRevision = S->GetMapRevision();
        RefreshMarkers();
#if !UE_BUILD_SHIPPING
        if (!PreviewFind.IsEmpty() && !Markers.IsEmpty())
        {
            const auto Found = Search(PreviewFind.Replace(TEXT("_"), TEXT(" ")), 1);
            if (!Found.IsEmpty()) { S->SetMapDestination(Found[0].Position, Found[0].Name); Select(Found[0], true); if (OnSelectionChanged) OnSelectionChanged(); }
            PreviewFind.Reset();
        }
#endif
    }
    Invalidate(EInvalidateWidgetReason::Paint);
}

void SACEMap::BuildLevels()
{
    bLevelsReady = true; CellInfo.Reset(); LevelZ.Reset();
    // One height per room: the area-weighted median of its floor triangles.
    TMap<uint16, TArray<TPair<double, double>>> Heights; // z, area
    for (const auto& T : Contours.Triangles)
    {
        const double Area = FVector::CrossProduct(T.B - T.A, T.C - T.A).Size() * .5;
        if (Area < .01) continue;
        FCellInfo& I = CellInfo.FindOrAdd(T.Cell);
        const bool bFirst = Heights.Find(T.Cell) == nullptr;
        Heights.FindOrAdd(T.Cell).Add({ (T.A.Z + T.B.Z + T.C.Z) / 3, Area });
        for (const FVector& P : { T.A, T.B, T.C })
        {
            if (bFirst || P.Z < I.ZMin) { I.ZMin = P.Z; I.Low = P; }
            if (bFirst || P.Z > I.ZMax) { I.ZMax = P.Z; I.High = P; }
        }
        I.Center += (T.A + T.B + T.C) / 3 * Area;
    }
    for (auto& Pair : CellInfo)
    {
        auto& H = Heights[Pair.Key];
        double Total = 0; for (const auto& E : H) Total += E.Value;
        Pair.Value.Center /= FMath::Max(Total, .001);
        H.Sort([](const auto& A, const auto& B) { return A.Key < B.Key; });
        double Run = 0; for (const auto& E : H) { Run += E.Value; if (Run >= Total * .5) { Pair.Value.Z = E.Key; break; } }
        // A floor that climbs more than a step is a ramp or a stair.
        Pair.Value.bRamp = Pair.Value.ZMax - Pair.Value.ZMin > 2.5;
    }
    // Levels exist to stop rooms covering each other on the map, so overlap decides them, not
    // height alone. Flat rooms form height bands (a new band at every 2.5 m gap); walking down
    // from the top, a band joins the current level unless one of its rooms lies over or under a
    // room already on that level. A long descending tunnel stays one level; a spiral tower gets
    // a new level each time it passes over itself.
    TMap<uint16, FBox2D> Footprint;
    for (const auto& T : Contours.Triangles)
    {
        FBox2D& B = Footprint.FindOrAdd(T.Cell, FBox2D(ForceInit));
        for (const FVector& P : { T.A, T.B, T.C }) B += FVector2D(P);
    }
    for (auto& Pair : Footprint) Pair.Value = Pair.Value.ExpandBy(-.75);
    TArray<uint16> Flat;
    for (const auto& Pair : CellInfo) if (!Pair.Value.bRamp) Flat.Add(Pair.Key);
    if (Flat.IsEmpty()) for (const auto& Pair : CellInfo) Flat.Add(Pair.Key);
    Flat.Sort([this](uint16 A, uint16 B) { return CellInfo[A].Z > CellInfo[B].Z; }); // top first
    TArray<TArray<uint16>> Bands;
    for (int32 J = 0; J < Flat.Num(); ++J)
    {
        if (J == 0 || CellInfo[Flat[J - 1]].Z - CellInfo[Flat[J]].Z > 2.5) Bands.AddDefaulted();
        Bands.Last().Add(Flat[J]);
    }
    auto Covers = [&](uint16 A, uint16 B)
    {
        if (FMath::Abs(CellInfo[A].Z - CellInfo[B].Z) <= 2.5) return false;
        const FBox2D* FA = Footprint.Find(A); const FBox2D* FB = Footprint.Find(B);
        return FA && FB && FA->bIsValid && FB->bIsValid && FA->Intersect(*FB);
    };
    TArray<TArray<uint16>> Groups; TArray<FVector2D> Range; // z min, z max
    for (const auto& Band : Bands)
    {
        bool bConflict = Groups.IsEmpty();
        if (!bConflict)
            for (uint16 A : Band) { for (uint16 B : Groups.Last()) if (Covers(A, B)) { bConflict = true; break; } if (bConflict) break; }
        if (bConflict) { Groups.AddDefaulted(); Range.Add(FVector2D(MAX_dbl, -MAX_dbl)); }
        for (uint16 A : Band) { Groups.Last().Add(A); Range.Last().X = FMath::Min(Range.Last().X, CellInfo[A].Z); Range.Last().Y = FMath::Max(Range.Last().Y, CellInfo[A].Z); }
    }
    for (int32 J = 0; J < Groups.Num(); ++J)
    {
        double Sum = 0; for (uint16 A : Groups[J]) { Sum += CellInfo[A].Z; CellInfo[A].Levels.Add(J); }
        LevelZ.Add(Sum / FMath::Max(1, Groups[J].Num()));
    }
    // Ramps and stairs belong to every level whose height range they reach.
    for (auto& Pair : CellInfo)
    {
        FCellInfo& I = Pair.Value;
        if (!I.Levels.IsEmpty()) continue;
        for (int32 J = 0; J < Range.Num(); ++J) if (I.ZMax >= Range[J].X - 1.5 && I.ZMin <= Range[J].Y + 1.5) I.Levels.Add(J);
        if (I.Levels.IsEmpty() && !LevelZ.IsEmpty())
        { int32 Best = 0; for (int32 J = 1; J < LevelZ.Num(); ++J) if (FMath::Abs(LevelZ[J] - I.Z) < FMath::Abs(LevelZ[Best] - I.Z)) Best = J; I.Levels.Add(Best); }
    }
#if !UE_BUILD_SHIPPING
    int32 Ramps = 0; for (const auto& Pair : CellInfo) Ramps += Pair.Value.bRamp;
    FString Zs; for (double Z : LevelZ) Zs += FString::Printf(TEXT("%.1f "), Z);
    UE_LOG(LogTemp, Display, TEXT("ACEMap: landblock %08X: %d rooms, %d ramps, %d levels at %s"), PlaceLandblock, CellInfo.Num(), Ramps, LevelZ.Num(), *Zs);
#endif
}

int32 SACEMap::PlayerLevel() const
{
    if (LevelZ.IsEmpty()) return 0;
    const double Z = Player.Location.Z;
    const FCellInfo* I = CellInfo.Find(uint16(uint32(Player.CellId) & 0xFFFFu));
    int32 Best = INDEX_NONE;
    if (I) for (int32 J : I->Levels) if (Best == INDEX_NONE || FMath::Abs(LevelZ[J] - Z) < FMath::Abs(LevelZ[Best] - Z)) Best = J;
    if (Best != INDEX_NONE) return Best;
    Best = 0; for (int32 J = 1; J < LevelZ.Num(); ++J) if (FMath::Abs(LevelZ[J] - Z) < FMath::Abs(LevelZ[Best] - Z)) Best = J;
    return Best;
}

TArray<int32> SACEMap::FoundLevels() const
{
    TSet<int32> Found; Found.Add(PlayerLevel());
    for (uint16 Cell : Explored) if (const FCellInfo* I = CellInfo.Find(Cell)) for (int32 J : I->Levels) Found.Add(J);
    TArray<int32> Out = Found.Array(); Out.Sort(); return Out;
}

int32 SACEMap::ShownLevel() const
{
    return ViewLevel != INDEX_NONE && LevelZ.IsValidIndex(ViewLevel) ? ViewLevel : PlayerLevel();
}

SACEMap::FLevelView SACEMap::LevelView() const
{
    FLevelView V; if (!bLevelsReady || LevelZ.IsEmpty()) return V;
    const TArray<int32> Found = FoundLevels();
    V.bReady = true; V.Count = Found.Num();
    V.Shown = Found.IndexOfByKey(ShownLevel()) + 1; V.Yours = Found.IndexOfByKey(PlayerLevel()) + 1;
    return V;
}

void SACEMap::StepLevel(int32 Direction)
{
    const TArray<int32> Found = FoundLevels();
    const int32 At = Found.IndexOfByKey(ShownLevel());
    if (!Found.IsValidIndex(At + Direction)) return;
    ViewLevel = Found[At + Direction];
    if (ViewLevel == PlayerLevel()) ViewLevel = INDEX_NONE;
}

void SACEMap::LoadPlaceCells()
{
    UACEDatSubsystem* Dat = Game.IsValid() ? Game->GetSubsystem<UACEDatSubsystem>() : nullptr;
    if (!Dat || !Dat->GetPortalDat()) return;
    // Geometry only: no meshes, textures, collision or actors. About 2 ms a frame.
    const double Until = FPlatformTime::Seconds() + .002;
    while (CellIndex < CellCount && FPlatformTime::Seconds() < Until)
    {
        const uint16 Low = uint16(0x100 + CellIndex++);
        FACEDatEnvCell Cell; if (!Dat->LoadEnvCell(PlaceLandblock | Low, Cell)) continue;
        if (!Environments.Contains(Cell.EnvironmentId))
        {
            TArray<uint8> Blob; FACEDatEnvironment Env;
            if (!Dat->GetPortalDat()->ReadFile(Cell.EnvironmentId, Blob)) continue;
            FACEDatCursor Cursor(Blob);
            if (!ACEDatUnpack::UnpackEnvironment(Cursor, Env)) continue;
            Environments.Add(Cell.EnvironmentId, MoveTemp(Env));
        }
        const auto* Structure = Environments[Cell.EnvironmentId].Cells.Find(Cell.CellStructure); if (!Structure) continue;
        // The collision faces: what you can actually walk on and bump into.
        for (uint16 Id : Structure->PhysicsCollisionPolyIds)
        {
            const auto* Polygon = Structure->PhysicsPolygons.Find(Id); if (!Polygon) continue;
            TArray<FVector> Points;
            for (auto Vertex : Polygon->VertexIds) if (const auto* V = Structure->Vertices.Find(uint16(Vertex))) Points.Add(FVector(Cell.Orientation.RotateVector(V->Origin) + Cell.Origin));
            if (Points.Num() == Polygon->VertexIds.Num()) Contours.AddPolygon(Points, Low);
        }
    }
}

// ------------------------------------------------------------------ input

FReply SACEMap::OnMouseWheel(const FGeometry& G, const FPointerEvent& E)
{
    LastSize = G.GetLocalSize();
    ZoomAround(FMath::Pow(1.25, E.GetWheelDelta()), G.AbsoluteToLocal(E.GetScreenSpacePosition()));
    return FReply::Handled();
}

FReply SACEMap::OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E)
{
    if (E.IsTouchEvent() || E.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
    PressAt = LastAt = G.AbsoluteToLocal(E.GetScreenSpacePosition()); bDragged = false;
    return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SACEMap::OnMouseMove(const FGeometry& G, const FPointerEvent& E)
{
    const FVector2D P = G.AbsoluteToLocal(E.GetScreenSpacePosition());
    Hover = P;
    if (HasMouseCapture())
    {
        bDragged |= (P - PressAt).Size() > 4;
        if (bDragged) Pan() += P - LastAt;
        LastAt = P;
        return FReply::Handled();
    }
    return FReply::Unhandled();
}

FReply SACEMap::OnMouseButtonUp(const FGeometry& G, const FPointerEvent& E)
{
    if (!HasMouseCapture()) return FReply::Unhandled();
    if (!bDragged) TapAt(G.AbsoluteToLocal(E.GetScreenSpacePosition()));
    return FReply::Handled().ReleaseMouseCapture();
}

void SACEMap::OnMouseLeave(const FPointerEvent&) { Hover = FVector2D(-1000, -1000); }

FCursorReply SACEMap::OnCursorQuery(const FGeometry&, const FPointerEvent&) const
{
    return FCursorReply::Cursor(HasMouseCapture() && bDragged ? EMouseCursor::GrabHandClosed : EMouseCursor::Default);
}

FReply SACEMap::OnTouchStarted(const FGeometry& G, const FPointerEvent& E)
{
    const FVector2D P = G.AbsoluteToLocal(E.GetScreenSpacePosition());
    Touches.Add(E.GetPointerIndex(), P);
    if (Touches.Num() == 1) { PressAt = LastAt = P; bDragged = false; }
    if (Touches.Num() == 2)
    {
        TArray<FVector2D> T; Touches.GenerateValueArray(T);
        PinchDistance = (T[0] - T[1]).Size(); bDragged = true;
    }
    return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SACEMap::OnTouchMoved(const FGeometry& G, const FPointerEvent& E)
{
    FVector2D* Known = Touches.Find(E.GetPointerIndex());
    if (!Known) return FReply::Unhandled();
    const FVector2D P = G.AbsoluteToLocal(E.GetScreenSpacePosition());
    if (Touches.Num() >= 2)
    {
        *Known = P;
        TArray<FVector2D> T; Touches.GenerateValueArray(T);
        const double D = (T[0] - T[1]).Size();
        const FVector2D Mid = (T[0] + T[1]) * .5;
        if (PinchDistance > 10 && D > 10) ZoomAround(D / PinchDistance, Mid);
        PinchDistance = D;
        return FReply::Handled();
    }
    bDragged |= (P - PressAt).Size() > 8;
    if (bDragged) Pan() += P - *Known;
    *Known = P;
    return FReply::Handled();
}

FReply SACEMap::OnTouchEnded(const FGeometry& G, const FPointerEvent& E)
{
    const bool bWasOnly = Touches.Num() == 1;
    Touches.Remove(E.GetPointerIndex());
    if (bWasOnly && !bDragged) TapAt(G.AbsoluteToLocal(E.GetScreenSpacePosition()));
    if (Touches.IsEmpty()) return FReply::Handled().ReleaseMouseCapture();
    return FReply::Handled();
}

// ------------------------------------------------------------------ paint

int32 SACEMap::OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 L, const FWidgetStyle&, bool) const
{
    const FVector2D Size = G.GetLocalSize();
    const float Line = bPhone ? 2.f : 1.6f;
    Box(Out, L, G, FVector2D::ZeroVector, Size, Ink);
    Out.PushClip(FSlateClippingZone(G));
    Painted.Reset();
    UACEClientSubsystem* C = Client(); FACESession* S = C ? C->GetSession().Get() : nullptr;

    auto Tile = [&](const FBox2D& Bounds, const FSlateBrush& Brush)
    {
        const FVector2D Corners[] = { Project({ Bounds.Min.X, Bounds.Max.Y }, Size), Project(Bounds.Max, Size), Project({ Bounds.Max.X, Bounds.Min.Y }, Size), Project(Bounds.Min, Size) };
        FBox2D Screen(ForceInit); for (const auto& V : Corners) Screen += V;
        if (!Screen.Intersect(FBox2D(FVector2D::ZeroVector, Size))) return;
        const FVector2f UV[] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
        TArray<FSlateVertex> V;
        for (int32 I = 0; I < 4; ++I) V.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(G.GetAccumulatedRenderTransform(), FVector2f(Corners[I]), UV[I], FColor::White));
        FSlateDrawElement::MakeCustomVerts(Out, L + 1, FSlateApplication::Get().GetRenderer()->GetResourceHandle(Brush), V, TArray<SlateIndex>{ 0, 1, 2, 0, 2, 3 }, nullptr, 0, 0);
    };

    if (!bPlace)
    {
        if (const auto& Overview = Tiles.GetOverview()) Tile(FACEWaypointTiles::Bounds(Overview->Key), Overview->Brush);
        else if (WorldArt.IsValid()) Tile(FBox2D({ -101.95, -101.95 }, { 102.05, 102.05 }), WorldBrush);
        for (const auto& T : Tiles.GetTiles()) Tile(FACEWaypointTiles::Bounds(T->Key), T->Brush);
    }
    else
    {
        // Fog of war by level: the shown level only (rooms you have stood in), ramps shaded by how
        // far they climb or drop from it, the explored level below as a faint outline, nothing
        // above (it would cover the level you are looking at).
        const int32 Shown = ShownLevel();
        const double Z = LevelZ.IsValidIndex(Shown) ? LevelZ[Shown] : Player.Location.Z;
        const bool bYours = Shown == PlayerLevel();
        int32 Below = INDEX_NONE;
        for (int32 J : FoundLevels()) if (J > Shown) { Below = J; break; }
        auto OnShown = [&](uint16 Cell) { return bLevelsReady ? OnLevel(Cell, Shown) : FMath::Abs(CellInfo.Contains(Cell) ? CellInfo[Cell].Z - Z : 0) < 4; };
        const uint16 Here = uint16(uint32(Player.CellId) & 0xFFFFu);
        const FBox2D View(FVector2D::ZeroVector, Size);
        TArray<FSlateVertex> V; TArray<SlateIndex> I;
        const auto Resource = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*White());
        auto Flush = [&](int32 Layer) { if (V.IsEmpty()) return; FSlateDrawElement::MakeCustomVerts(Out, Layer, Resource, V, I, nullptr, 0, 0); V.Reset(); I.Reset(); };
        auto Coord = [&](const FVector& P) { FACEPosition Pos; Pos.CellId = int32(PlaceLandblock | 0x100); Pos.Location = P; return Project(ACEWaypoint::Coordinates(Pos), Size); };
        // Ramps are shaded along their slope: light at the top, dark at the bottom.
        auto Slope = [&](uint16 Cell, double H) -> double
        {
            const FCellInfo* C = CellInfo.Find(Cell);
            return C && C->bRamp ? FMath::Clamp((H - C->ZMin) / FMath::Max(C->ZMax - C->ZMin, .1), 0.0, 1.0) : 1.0;
        };
        for (int32 Pass = 0; Pass < 2; ++Pass) // the level, then the room you are in
        {
            for (const auto& T : Contours.Triangles)
            {
                if (!Explored.Contains(T.Cell) || !OnShown(T.Cell) || (Pass == 1 && (T.Cell != Here || !bYours))) continue;
                const double H = (T.A.Z + T.B.Z + T.C.Z) / 3;
                const FColor Color = (Pass == 1 ? Violet.CopyWithNewOpacity(.30f) : Parch.CopyWithNewOpacity(float(FMath::Lerp(.05, .19, Slope(T.Cell, H))))).ToFColor(true);
                const FVector2D P[] = { Coord(T.A), Coord(T.B), Coord(T.C) };
                FBox2D B(ForceInit); for (const auto& Q : P) B += Q; if (!B.Intersect(View)) continue;
                if (V.Num() + 3 > 60000) Flush(L + 3 + Pass);
                for (const auto& Q : P) { I.Add(SlateIndex(V.Num())); V.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(G.GetAccumulatedRenderTransform(), FVector2f(Q), FVector2f(.5f, .5f), Color)); }
            }
            Flush(L + 3 + Pass);
        }
        // Up and down: a small filled triangle with an ink edge. One per spot and direction,
        // however many doorway segments or ramp ends meet there.
        TArray<TPair<FVector2D, bool>> Arrows;
        auto Arrow = [&](FVector2D P, bool bUp, FLinearColor C)
        {
            for (const auto& Was : Arrows) if (Was.Value == bUp && (Was.Key - P).Size() < (bPhone ? 26 : 22)) return;
            Arrows.Add({ P, bUp });
            const float A = bPhone ? 8.f : 7.f; const float D = bUp ? -1.f : 1.f;
            Poly(Out, L + 8, G, { P + FVector2D(0, D * (A + 3)), P + FVector2D(A + 3, -D * (A * .7f + 2)), P + FVector2D(-A - 3, -D * (A * .7f + 2)) }, Ink);
            Poly(Out, L + 9, G, { P + FVector2D(0, D * A), P + FVector2D(A, -D * A * .7f), P + FVector2D(-A, -D * A * .7f) }, C);
        };
        if (Contours.IsComplete())
        {
            for (const auto& E : Contours.Lines)
            {
                if (!Explored.Contains(E.Cell)) continue;
                if (OnShown(E.Cell))
                    Lines(Out, L + 6, G, { Coord(E.A), Coord(E.B) }, FMath::Lerp(OtherFloorLine, Parch, float(Slope(E.Cell, (E.A.Z + E.B.Z) * .5))), Line);
                else if (Below != INDEX_NONE && OnLevel(E.Cell, Below))
                    Lines(Out, L + 2, G, { Coord(E.A), Coord(E.B) }, OtherFloorLine.CopyWithNewOpacity(.42f), 1.f);
            }
            // Doorways from this level: amber dashes into rooms you have not entered, and arrows
            // where a doorway leads up or down to another level.
            TSet<uint32> Marked;
            for (const auto& O : Contours.Openings)
            {
                if (!Explored.Contains(O.Cell) || !OnShown(O.Cell)) continue;
                const FCellInfo* To = CellInfo.Find(O.Other);
                const bool bNew = !Explored.Contains(O.Other);
                if (bNew) Dashed(Out, L + 7, G, Coord(O.A), Coord(O.B), Amber, Line + 1.f, bPhone ? 4.f : 3.f);
                if (!To) continue;
                // Which other levels the neighbour reaches; an unexplored one shows only the way it goes.
                bool bUp = false, bDown = false;
                for (int32 J : To->Levels) { bUp |= J < Shown; bDown |= J > Shown; }
                if (!bUp && !bDown) continue;
                bool bAlready = false; Marked.Add((uint32(O.Cell) << 16) | O.Other, &bAlready); if (bAlready) continue;
                const FVector2D Mid = (Coord(O.A) + Coord(O.B)) * .5;
                const float Apart = bUp && bDown ? (bPhone ? 12.f : 11.f) : 0.f; // both ways: side by side
                Arrow(Mid - FVector2D(Apart, 0), bUp, bNew ? Amber : Parch);
                if (bUp && bDown) Arrow(Mid + FVector2D(Apart, 0), false, bNew ? Amber : Parch);
            }
            // Explored ramps and stairs on this level: an arrow at the end that leaves it.
            for (const auto& Pair : CellInfo)
            {
                const FCellInfo& Ramp = Pair.Value;
                if (!Ramp.bRamp || !Explored.Contains(Pair.Key) || !OnShown(Pair.Key)) continue;
                bool bUp = false, bDown = false;
                for (int32 J : Ramp.Levels) { bUp |= J < Shown; bDown |= J > Shown; }
                if (bUp) Arrow(Coord(Ramp.High), true, Parch);
                if (bDown) Arrow(Coord(Ramp.Low), false, Parch);
            }
        }
        // Legend, bottom left.
        {
            const FSlateFontInfo Font = K::Font::Caption();
            const FString A = TEXT("Exit you haven't taken"), B = TEXT("Leads up / down");
            const FVector2D TA = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(A, Font);
            const FVector2D TB = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(B, Font);
            const float Row = FMath::Max(TA.Y, 16.f) + 6;
            const FVector2D At(14, Size.Y - Row * 2 - 12);
            Box(Out, L + 10, G, At - FVector2D(6, 4), FVector2D(FMath::Max(TA.X, TB.X) + 46, Row * 2 + 4), Ink.CopyWithNewOpacity(.86f));
            Dashed(Out, L + 11, G, At + FVector2D(0, TA.Y * .5), At + FVector2D(28, TA.Y * .5), Amber, Line + 1.f, 3.f);
            FSlateDrawElement::MakeText(Out, L + 11, G.ToPaintGeometry(TA, FSlateLayoutTransform(At + FVector2D(36, 0))), A, Font, ESlateDrawEffect::None, Label);
            const FVector2D Y2 = At + FVector2D(0, Row);
            for (int32 K2 = 0; K2 < 2; ++K2)
            {
                const FVector2D P = Y2 + FVector2D(7 + K2 * 15, TB.Y * .5); const float D = K2 ? 1.f : -1.f, S2 = 5.f;
                Poly(Out, L + 11, G, { P + FVector2D(0, D * S2), P + FVector2D(S2, -D * S2 * .7f), P + FVector2D(-S2, -D * S2 * .7f) }, Parch);
            }
            FSlateDrawElement::MakeText(Out, L + 11, G.ToPaintGeometry(TB, FSlateLayoutTransform(Y2 + FVector2D(36, 0))), B, Font, ESlateDrawEffect::None, Label);
        }
        if (!CellCount) PlateText(Out, L + 10, G, { 14, 14 }, TEXT("Reading this place…"), K::Font::Footnote(), Label, Size);
        else if (!Contours.IsComplete()) PlateText(Out, L + 10, G, { 14, 14 }, TEXT("Drawing walls…"), K::Font::Footnote(), Label, Size);
    }

    // Destination: an amber ring, and a dashed line from you when both are in this view.
    FACEPosition Dest; FString DestName;
    if (S && S->GetMapDestination(Dest, DestName))
    {
        bool bHere = bPlace ? (Indoor(uint32(Dest.CellId)) && (uint32(Dest.CellId) & 0xFFFF0000u) == PlaceLandblock) : !Indoor(uint32(Dest.CellId));
        if (bHere && bPlace && bLevelsReady) bHere = OnLevel(uint16(uint32(Dest.CellId) & 0xFFFFu), ShownLevel());
        if (bHere)
        {
            const FVector2D D = Project(ACEWaypoint::Coordinates(Dest), Size);
            const FACEPosition From = bPlace ? Player : WorldPlayer();
            if (From.IsValid()) Dashed(Out, L + 8, G, Project(ACEWaypoint::Coordinates(From), Size), D, Amber.CopyWithNewOpacity(.8f), Line, 6);
            Lines(Out, L + 9, G, Ring(D, 9), Ink, Line + 3); Lines(Out, L + 9, G, Ring(D, 9), Amber, Line + 1);
        }
    }

    // Markers. Labels only where they help: towns by size and zoom, others on hover or zoom.
    const double Zm = ZoomValue();
    const float LabelBounds = 1.f;
    for (int32 Index = 0; Index < Markers.Num(); ++Index)
    {
        const FMarker& M = Markers[Index];
        if (!bPlace)
        {
            if (M.Kind == Town && !M.bMajor && Zm < 3) continue;
            if ((M.Kind == Portal || M.Kind == Lifestone) && Zm < 7) continue;
        }
        if (bPlace && bLevelsReady && !OnLevel(uint16(uint32(M.Position.CellId) & 0xFFFFu), ShownLevel())) continue;
        const FVector2D P = Project(M.Point, Size);
        if (P.X < -20 || P.Y < -20 || P.X > Size.X + 20 || P.Y > Size.Y + 20) continue;
        Painted.Add({ Index, P });
        const bool bHover = (Hover - P).Size() < 14;
        const bool bSelected = Selection.bValid && Selection.Name == M.Name && Selection.Position.CellId == M.Position.CellId;
        const float R = bPhone ? 6.f : 5.f;
        switch (M.Kind)
        {
        case Town:
            Poly(Out, L + 11, G, Diamond(P, R + 1), Ink); Poly(Out, L + 12, G, Diamond(P, R - 1), Gold);
            break;
        case Portal:
            Poly(Out, L + 11, G, Diamond(P, R + 1), Ink); Lines(Out, L + 12, G, { P + FVector2D(0, -R), P + FVector2D(R, 0), P + FVector2D(0, R), P + FVector2D(-R, 0), P + FVector2D(0, -R) }, Violet, Line);
            break;
        case Lifestone:
            Poly(Out, L + 11, G, Diamond(P, R + 1), Ink); Lines(Out, L + 12, G, Ring(P, R - 1), Parch, Line);
            break;
        default: // pins
            Poly(Out, L + 11, G, Diamond(P, R + 3), Ink); Poly(Out, L + 12, G, Diamond(P, R + 1), Amber);
            break;
        }
        if (bSelected) Lines(Out, L + 12, G, Ring(P, R + 8), Violet, Line + .5f);
        const bool bLabel = bHover || bSelected || M.Kind == Pin || (M.Kind == Town && (M.bMajor || Zm >= 3)) || (!bPlace && Zm >= 40) || bPlace;
        if (bLabel)
        {
            const FSlateFontInfo Font = M.Kind == Town && M.bMajor ? K::Font::Serif(1, bPhone ? 14 : 12) : K::Font::Caption();
            PlateText(Out, L + 13, G, P + FVector2D(R + 6, -9), M.Name, Font, M.Kind == Pin ? Amber : Label, Size * LabelBounds);
        }
    }
    // A bare spot the player picked.
    if (Selection.bValid && Selection.Name.IsEmpty())
    {
        const FVector2D P = Project(ACEWaypoint::Coordinates(Selection.Position), Size);
        Lines(Out, L + 12, G, Ring(P, 7), Ink, Line + 3); Lines(Out, L + 12, G, Ring(P, 7), Violet, Line + .5f);
    }

    // You: a violet arrow with an ink edge, pointing where you face.
    const FACEPosition Me = bPlace ? Player : WorldPlayer();
    if (Me.IsValid() && bPlace && ShownLevel() != PlayerLevel())
    {
        // Looking at another level: a hollow ring where you are, above or below it.
        const FVector2D P = Project(ACEWaypoint::Coordinates(Me), Size);
        Lines(Out, L + 14, G, Ring(P, 10), Ink, Line + 3); Lines(Out, L + 15, G, Ring(P, 10), Violet, Line + .5f);
    }
    if (Me.IsValid() && (!bPlace || ShownLevel() == PlayerLevel()))
    {
        const FVector2D P = Project(ACEWaypoint::Coordinates(Me), Size);
        if (!bPlace && IsIndoors()) PlateText(Out, L + 15, G, P + FVector2D(16, 6), TEXT("You went in here"), K::Font::Caption(), Label, Size);
        const FVector F3 = Me.GetAceForwardInAcSpace();
        FVector2D F(F3.X, -F3.Y); F = F.GetSafeNormal(); if (F.IsNearlyZero()) F = FVector2D(0, -1);
        const FVector2D Rt(-F.Y, F.X);
        const float A = bPhone ? 13.f : 11.f;
        Poly(Out, L + 14, G, { P + F * (A + 3), P - F * (A * .7f + 2) + Rt * (A * .65f + 2), P - F * (A * .35f), P - F * (A * .7f + 2) - Rt * (A * .65f + 2) }, Ink);
        Poly(Out, L + 15, G, { P + F * A, P - F * A * .7f + Rt * A * .65f, P - F * A * .35f, P - F * A * .7f - Rt * A * .65f }, Violet);
    }

    // North, bottom right corner of the map.
    {
        const FVector2D Cn(Size.X - 26, Size.Y - 30);
        Poly(Out, L + 14, G, Diamond(Cn, 12), Ink.CopyWithNewOpacity(.86f));
        Poly(Out, L + 15, G, { Cn + FVector2D(0, -9), Cn + FVector2D(4, 0), Cn + FVector2D(-4, 0) }, Parch);
        PlateText(Out, L + 15, G, Cn + FVector2D(0, -30), TEXT("N"), K::Font::Caps(9), Label, Size, true);
    }
    if (!bPlace && Tiles.IsLoading()) PlateText(Out, L + 15, G, { 14, Size.Y - 30 }, TEXT("Loading terrain…"), K::Font::Caption(), Label, Size);
    Out.PopClip();
    return L + 16;
}
