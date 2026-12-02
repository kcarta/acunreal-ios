#pragma once
// The Map window's drawing surface (Mac and iPhone). Outdoors: all of Dereth (retail map art,
// then DAT terrain detail as you zoom), towns, the server's portals and lifestones, your pins
// and destination. Indoors: the place's layout from its EnvCell geometry, fogged to the rooms
// this character has explored (ACESession_Maps.cpp), with unexplored exits marked in amber.
// Decisions and protocol: Docs/MAPS.md.
#include "CoreMinimal.h"
#include "ACETypes.h"
#include "ACESession.h"
#include "Widgets/SLeafWidget.h"
#include "UObject/StrongObjectPtr.h"
#include "Mods/ACEWaypointTiles.h"
#include "Mods/ACEDungeonMapContours.h"
#include "Dat/ACEDatFileTypes.h"
#include "UI/ACEUIResourceResolver.h"

class UGameInstance;

class UACEClientSubsystem;

class SACEMap : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SACEMap) : _GameInstance(nullptr), _Phone(false) {}
        SLATE_ARGUMENT(UGameInstance*, GameInstance)
        SLATE_ARGUMENT(bool, Phone)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args);

    /** What the player picked on the map: a place, pin, town, or just a spot. */
    struct FSelection
    {
        bool bValid = false;
        FACEPosition Position;
        FString Name;       // empty for a bare spot
        FString Detail;     // "Portal to 12.3S, 45.6E, near Holtburg"
        uint32 PinId = 0;
    };
    const FSelection& GetSelection() const { return Selection; }
    void ClearSelection() { Selection = FSelection(); }
    void Select(const FSelection& Value, bool bCenter);
    /** Fires when a tap or click changes the selection (the page rebuilds its card). */
    TFunction<void()> OnSelectionChanged;

    /** Outdoors the map always shows Dereth; indoors it can show this place or Dereth. */
    bool IsPlaceView() const { return bPlace; }
    bool IsIndoors() const;
    void ShowPlace(bool bValue);
    void CenterOnPlayer();
    void ZoomBy(double Factor);
    /** "12 rooms explored" (never the total, which would spoil the size of the place). */
    FString ExploredSummary() const;

    /** Levels of this place: rooms grouped by floor height; only levels with an explored room count. */
    struct FLevelView { int32 Shown = 0, Count = 0, Yours = 0; bool bReady = false; };
    FLevelView LevelView() const;        // 1-based, top level first
    void StepLevel(int32 Direction);     // -1 up, +1 down (explored levels only)
    void FollowLevel() { ViewLevel = INDEX_NONE; }

    /** Search results: towns, places and pins whose name contains Text. */
    TArray<FSelection> Search(const FString& Text, int32 Max) const;

    /** Retail-style coordinates text for a position ("42.1N, 33.6E"). */
    static FString CoordinatesText(const FACEPosition& Position);
    /** Metres between two positions when they are comparable (same outdoors / same place). */
    static bool Distance(const FACEPosition& A, const FACEPosition& B, double& OutMetres);
    static FString DistanceText(double Metres);

    // SWidget
    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(600, 420); }
    virtual void Tick(const FGeometry& Geometry, const double CurrentTime, const float DeltaTime) override;
    virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out,
        int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
    virtual FReply OnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual void OnMouseLeave(const FPointerEvent& Event) override;
    virtual FReply OnTouchStarted(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual FReply OnTouchMoved(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual FReply OnTouchEnded(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual FCursorReply OnCursorQuery(const FGeometry& Geometry, const FPointerEvent& Event) const override;

private:
    struct FMarker { FVector2D Point; FString Name; FString Detail; FACEPosition Position; uint8 Kind = 0; uint32 PinId = 0; bool bMajor = false; };
    enum EKind : uint8 { Town = 1, Portal = 2, Lifestone = 3, Pin = 4, Object = 5 };

    TWeakObjectPtr<UGameInstance> Game;
    bool bPhone = false;
    TStrongObjectPtr<UACEUIResourceResolver> Resources;
    TStrongObjectPtr<UTexture2D> WorldArt;
    FSlateBrush WorldBrush;
    FACEWaypointTiles Tiles;

    // View
    bool bPlace = false;            // showing the indoor place rather than Dereth
    bool bFollowIndoors = true;     // switch to the place automatically on entering one
    double WorldZoom = 8, PlaceZoom = 6;
    FVector2D WorldPan = FVector2D::ZeroVector, PlacePan = FVector2D::ZeroVector;
    FVector2D LastSize = FVector2D(600, 420);
    bool bCenterPending = true;

    // Player
    FACEPosition Player;
    uint32 PlaceLandblock = 0;      // 0xXXYY0000 of the place being drawn

    // Place geometry (loaded a few cells per frame; never spawns meshes or actors).
    FACEDungeonMapContours Contours;
    TMap<uint32, FACEDatEnvironment> Environments;
    uint32 CellIndex = 0, CellCount = 0;
    double NextCellRetry = 0;

    // Markers
    TArray<FMarker> Markers;
    uint64 MarkerRevision = 0;
    double NextMarkers = 0;
    mutable TArray<TPair<int32, FVector2D>> Painted;  // marker index, screen point
    FSelection Selection;

    // Pointer
    FVector2D Hover = FVector2D(-1000, -1000);
    FVector2D PressAt, LastAt;
    bool bDragged = false;
    TMap<int32, FVector2D> Touches;
    double PinchDistance = 0;

    UACEClientSubsystem* Client() const;
    double& Zoom() { return bPlace ? PlaceZoom : WorldZoom; }
    double ZoomValue() const { return bPlace ? PlaceZoom : WorldZoom; }
    FVector2D& Pan() { return bPlace ? PlacePan : WorldPan; }
    const FVector2D& PanValue() const { return bPlace ? PlacePan : WorldPan; }
    double PixelsPerUnit(FVector2D Size) const;
    FVector2D Center() const;
    FVector2D Project(FVector2D Point, FVector2D Size) const;
    FVector2D Unproject(FVector2D Screen, FVector2D Size) const;
    FACEPosition PositionAt(FVector2D MapPoint) const;
    FACEPosition WorldPlayer() const;
    void ZoomAround(double Factor, FVector2D Screen);
    void TapAt(FVector2D Screen);
    void ResetPlace();
    void LoadPlaceCells();
    void RefreshMarkers();
    FString NearestTown(FVector2D Point) const;
    FString PlaceDetail(const FACEMapPlace& Place) const;
    double PreviewExplore = 0; FString PreviewFind;   // screenshot harness only
    uint32 PreviewLandblock = 0; uint16 PreviewCell = 0; int32 PreviewStep = 0;

    // Levels: each room gets one height (area-weighted median of its floor); rooms are grouped
    // where heights leave a gap. Ramps and stairs (rooms whose floor climbs more than a storey's
    // step) belong to every level they reach, so they are never cut in half.
    struct FCellInfo { double Z = 0, ZMin = 0, ZMax = 0; bool bRamp = false; FVector Center, Low, High; TArray<int32, TInlineAllocator<2>> Levels; };
    TMap<uint16, FCellInfo> CellInfo;
    TArray<double> LevelZ;               // top first
    bool bLevelsReady = false;
    int32 ViewLevel = INDEX_NONE;        // INDEX_NONE follows you
    void BuildLevels();
    int32 PlayerLevel() const;
    TArray<int32> FoundLevels() const;
    int32 ShownLevel() const;
    bool OnLevel(uint16 Cell, int32 Level) const { const FCellInfo* I = CellInfo.Find(Cell); return I && I->Levels.Contains(Level); }
    TSet<uint16> Explored;          // explored cells of PlaceLandblock (low 16 bits)
    uint64 ExploredRevision = 0;
};
