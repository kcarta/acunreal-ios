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
        // Retail's painted Dereth (gmMapUI); DAT terrain tiles replace it as you zoom in.
        WorldArt.Reset(Resources->ResolveTexture(0x0600127D));
        WorldBrush.SetResourceObject(WorldArt.Get()); WorldBrush.DrawAs = ESlateBrushDrawType::Image;
    }
    if (UACEClientSubsystem* C = Client()) Player = C->GetSession() ? C->GetSession()->GetPlayerPosition() : FACEPosition();
    bPlace = IsIndoors();
    if (bPlace) PlaceLandblock = uint32(Player.CellId) & 0xFFFF0000u;
#if !UE_BUILD_SHIPPING
    // Screenshot harness: -ACEPreviewMapWorld, -ACEPreviewMapExplore=<metres>, -ACEPreviewMapFind=<name>.
    FParse::Value(FCommandLine::Get(), TEXT("ACEPreviewMapExplore="), PreviewExplore);
    FParse::Value(FCommandLine::Get(), TEXT("ACEPreviewMapFind="), PreviewFind);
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
        P.CellId = int32(PlaceLandblock | 0x100);
        const uint32 LX = (PlaceLandblock >> 24) & 0xFF, LY = (PlaceLandblock >> 16) & 0xFF;
        P.Location = FVector(G.X - LX * 192.0, G.Y - LY * 192.0, Player.Location.Z);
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
#if !UE_BUILD_SHIPPING
        if (PreviewExplore > 0 && CellCount && CellIndex == CellCount && Contours.IsComplete())
        {
            for (const auto& T : Contours.Triangles)
                if (FVector::Dist2D(T.A, Player.Location) < PreviewExplore && FMath::Abs(T.A.Z - Player.Location.Z) < 6) S->DebugMarkMapCellExplored(PlaceLandblock | T.Cell);
            PreviewExplore = 0;
        }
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
        if (WorldArt.IsValid()) Tile(FBox2D({ -101.95, -101.95 }, { 102.05, 102.05 }), WorldBrush);
        for (const auto& T : Tiles.GetTiles()) Tile(FACEWaypointTiles::Bounds(T->Key), T->Brush);
    }
    else
    {
        // Fog of war: only explored rooms. The player's floor is bright; other floors recede.
        const double Z = Player.Location.Z;
        const uint16 Here = uint16(uint32(Player.CellId) & 0xFFFFu);
        const FBox2D View(FVector2D::ZeroVector, Size);
        TArray<FSlateVertex> V; TArray<SlateIndex> I;
        const auto Resource = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*White());
        auto Flush = [&](int32 Layer) { if (V.IsEmpty()) return; FSlateDrawElement::MakeCustomVerts(Out, Layer, Resource, V, I, nullptr, 0, 0); V.Reset(); I.Reset(); };
        auto Coord = [&](const FVector& P) { FACEPosition Pos; Pos.CellId = int32(PlaceLandblock | 0x100); Pos.Location = P; return Project(ACEWaypoint::Coordinates(Pos), Size); };
        for (int32 Pass = 0; Pass < 3; ++Pass) // other floors, this floor, the room you are in
        {
            const FColor Color = (Pass == 0 ? Parch.CopyWithNewOpacity(.07f) : Pass == 1 ? Parch.CopyWithNewOpacity(.17f) : Violet.CopyWithNewOpacity(.30f)).ToFColor(true);
            for (const auto& T : Contours.Triangles)
            {
                if (!Explored.Contains(T.Cell)) continue;
                const bool Level = FMath::Abs((T.A.Z + T.B.Z + T.C.Z) / 3 - Z) < 4;
                if ((Pass == 0 && Level) || (Pass >= 1 && !Level) || (Pass == 2 && T.Cell != Here)) continue;
                const FVector2D P[] = { Coord(T.A), Coord(T.B), Coord(T.C) };
                FBox2D B(ForceInit); for (const auto& Q : P) B += Q; if (!B.Intersect(View)) continue;
                if (V.Num() + 3 > 60000) Flush(L + 2 + Pass);
                for (const auto& Q : P) { I.Add(SlateIndex(V.Num())); V.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(G.GetAccumulatedRenderTransform(), FVector2f(Q), FVector2f(.5f, .5f), Color)); }
            }
            Flush(L + 2 + Pass);
        }
        if (Contours.IsComplete())
        {
            for (const auto& E : Contours.Lines)
            {
                if (!Explored.Contains(E.Cell)) continue;
                const bool Level = FMath::Abs((E.A.Z + E.B.Z) * .5 - Z) < 4;
                Lines(Out, Level ? L + 6 : L + 5, G, { Coord(E.A), Coord(E.B) }, Level ? Parch : OtherFloorLine, Level ? Line : 1.f);
            }
            // Unexplored exits: amber dashes across doorways into rooms you have not entered.
            for (const auto& O : Contours.Openings)
            {
                if (!Explored.Contains(O.Cell) || Explored.Contains(O.Other)) continue;
                const bool Level = FMath::Abs((O.A.Z + O.B.Z) * .5 - Z) < 4;
                Dashed(Out, L + 7, G, Coord(O.A), Coord(O.B), Level ? Amber : Amber.CopyWithNewOpacity(.55f), Line + 1.f, bPhone ? 4.f : 3.f);
            }
        }
        // Legend, bottom left: what the amber dashes mean.
        {
            const FSlateFontInfo Font = K::Font::Caption();
            const FString Legend = TEXT("Exit you haven't taken");
            const FVector2D TS = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Legend, Font);
            const FVector2D At(14, Size.Y - TS.Y - 16);
            Box(Out, L + 10, G, At - FVector2D(6, 4), FVector2D(TS.X + 46, TS.Y + 8), Ink.CopyWithNewOpacity(.86f));
            Dashed(Out, L + 11, G, At + FVector2D(0, TS.Y * .5), At + FVector2D(28, TS.Y * .5), Amber, Line + 1.f, 3.f);
            FSlateDrawElement::MakeText(Out, L + 11, G.ToPaintGeometry(TS, FSlateLayoutTransform(At + FVector2D(36, 0))), Legend, Font, ESlateDrawEffect::None, Label);
        }
        if (!CellCount) PlateText(Out, L + 10, G, { 14, 14 }, TEXT("Reading this place…"), K::Font::Footnote(), Label, Size);
        else if (!Contours.IsComplete()) PlateText(Out, L + 10, G, { 14, 14 }, TEXT("Drawing walls…"), K::Font::Footnote(), Label, Size);
    }

    // Destination: an amber ring, and a dashed line from you when both are in this view.
    FACEPosition Dest; FString DestName;
    if (S && S->GetMapDestination(Dest, DestName))
    {
        const bool bHere = bPlace ? (Indoor(uint32(Dest.CellId)) && (uint32(Dest.CellId) & 0xFFFF0000u) == PlaceLandblock) : !Indoor(uint32(Dest.CellId));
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
    if (Me.IsValid())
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
