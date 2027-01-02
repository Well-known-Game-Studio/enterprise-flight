// Slonk - the HUD: reads what the flight display shows (FlightDisplay.h), and draws what goes with things in the view:
// the reticle, the markers and their names, the lock, the map.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "CornerDisplay.h"
#include "StarshipHUD.generated.h"

UENUM(BlueprintType)
enum class ENavObjectKind : uint8
{
	Star,
	Planet,
	Moon,
	Station,
	Ship,
	Hostile,
	Belt,
	Nebula,
	Target,
	/** A ship that has not said who she is. */
	Stranger,
	/** Something that was on no chart till we came upon it (Readings.h). */
	Reading
};

/** Which kinds the nav markers, the minimap and L cycling show (I cycles, "ship nav filter <kind>" sets). */
UENUM(BlueprintType)
enum class ENavFilter : uint8
{
	All,
	Stars,
	Worlds,
	Moons,
	Stations,
	Ships,
	Nebulae
};

/** One thing worth navigating to, gathered each frame. */
USTRUCT(BlueprintType)
struct FNavObject
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Nav") TObjectPtr<AActor> Actor;
	UPROPERTY(BlueprintReadOnly, Category = "Nav") FString Label;
	UPROPERTY(BlueprintReadOnly, Category = "Nav") ENavObjectKind Kind = ENavObjectKind::Planet;
	UPROPERTY(BlueprintReadOnly, Category = "Nav") FVector Location = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "Nav") double RadiusCm = 0.0;
};

UCLASS()
class SLONK_API AStarshipHUD : public AHUD
{
	GENERATED_BODY()

public:
	AStarshipHUD();

	virtual void DrawHUD() override;

	/** The figures as they are now, for the flight display. */
	void Read(struct FFlightReadout& Out);
	void ReadLoading(struct FLoadingReadout& Out) const;
	/** The game is still being got ready, and the loading screen is up. */
	bool IsLoading() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD")
	bool bShowHelp = true;

	/** The nav objects the HUD knows about (bRefresh re-gathers now rather than on the quarter-second cadence). */
	const TArray<FNavObject>& GetNavObjects(bool bRefresh = false) { GatherNavObjects(bRefresh); return NavObjects; }
	FVector GetStarLocation() const { return StarLocation; }
	double GetBeltRadiusCm() const { return BeltRadiusCm; }
	FLinearColor KindColor(ENavObjectKind Kind) const;
	FString FormatSpeed(double CmPerSecond) const;
	FString FormatDistance(double Cm) const;

	/** Diamonds, names and distances for every body in the system (N). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD|Nav")
	bool bShowNavMarkers = true;

	/** 2.5D system overview in the lower-right corner (M). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD|Nav")
	bool bShowMinimap = true;

	/** Tilt of the minimap's orbital plane in degrees (0 = top-down, 90 = edge-on). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD|Nav")
	float MinimapTilt = 55.f;

	/** Minimap rotates with the ship's heading when true; north-up otherwise. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD|Nav")
	bool bMinimapHeadingUp = false;

	/** Currently selected navigation target (L cycles). */
	UPROPERTY(BlueprintReadOnly, Category = "HUD|Nav")
	TWeakObjectPtr<AActor> NavTarget;

	/** The ship that the captain is speaking to, as the corner display has it. */
	TWeakObjectPtr<AActor> OnChannel;
	/** Those that wait for an answer, and whose calls the captain has closed: each is on the list with the others till she has something new to say. */
	TArray<TWeakObjectPtr<AActor>> HungUp;
	/** Who stands where on the corner display's lists. */
	FCornerPlaces CornerPlaces;
	/** The corner display: the captain picks a tab. */
	void PickTab(ECornerTab To) { bShowMinimap = true; Corner.Pick(To); }
	/** What stands on the corner display now. */
	void ReadCorner(FCornerReadout& Out);
	/** Whether the corner is drawn (the settings'), or in words alone. */
	bool IsCornerDrawn() const;
	TOptional<bool> CornerDrawnForTest;
	/** The map as it was last laid out, in the display's units; none, when it is not up. */
	const struct FCornerMap* GetMap() const { return GFrameCounter <= MapAt + 2 ? Map.Get() : nullptr; }
	/** The map from where somebody is, for a screen of its own: what the pointer finds in the view stays as it is. */
	TSharedRef<const struct FCornerMap> MapFor(const AActor* From);
	void LayMapForTest() { GatherNavObjects(true); LayMap(CornerFrom(), FVector2D::ZeroVector, 1.f); }
	/** What of all this the course is laid for: how far off, and to its surface. */
	double RangeOfTarget(const AActor* From);
	const FCornerTurn& GetCorner() const { return Corner; }
	class UScienceLogSubsystem* ScienceLog() const;

	// ---- What is where in the view (in its pixels, from the top left)

	/** The view that a frame is seen by. */
	struct FViewNow { FVector Eye = FVector::ZeroVector; FRotator Look = FRotator::ZeroRotator; double Focal = 960.0; FVector2D Size = FVector2D(1920.0, 1080.0); };
	FViewNow ViewNow() const;
	/** How broad the window is for its height. */
	double ViewShape() const;
	/** How many of the view's pixels it is from the eye to the picture, for a camera and a window of that size: as the engine makes
	 *  its picture (here it is the height that a field of view is kept for, and a broader window sees more to the sides). */
	static double FocalFor(struct FMinimalViewInfo Camera, int32 Axis, const FVector2D& Size);
	/** (The tests have no camera.) */
	TOptional<FViewNow> ViewForTest;
	/** What is there to be pointed at: a mark or its name, a dot on the map, a world itself. Null for the empty view. */
	AActor* ThingAt(const FVector2D& Px);
	/** The way through space that a place in the view is seen in. */
	FVector WayAt(const FVector2D& Px) const;
	/** The display of the bridge that is under it, of those that the captain chooses the panel of (UConsoleScreens::Places), and where on it; INDEX_NONE for none. */
	int32 GlassAt(const FVector2D& Px, FVector2f& OutAt) const;
	/** What is seen there is outside, and no part of the bridge. */
	bool IsOutside(const FVector2D& Px) const;
	/** Where in the view a place in space is seen; false when it is behind us. */
	bool SeenAt(const FVector& Where, FVector2D& OutPx) const;
	/** Under one of the display's own parts, as they were last drawn (put away, they are nowhere). */
	bool IsOnDisplay(const FVector2D& Px) const { if (!IsDrawn()) { return false; } for (const FBox2D& B : Parts) { if (B.IsInside(Px)) { return true; } } return false; }
	bool IsDrawn() const { return GFrameCounter <= MarksAt + 2; }
	/** The flight display is there: not put away by its key, nor while the captain reads one of the bridge's own, which it would stand before. */
	bool ShowsFlight() const;
	/** Pixels to a unit of the display's; and the window in those. */
	double UnitScale() const;
	FVector2D WindowUnits() const { return ViewNow().Size / FMath::Max(UnitScale(), 0.01); }
	/** What the pointer is on, and where it is: marked, and named. */
	TWeakObjectPtr<AActor> Pointed;
	FVector2D PointedAt = FVector2D::ZeroVector;
	/** A mark as it was last drawn. */
	struct FNavMark { TWeakObjectPtr<AActor> Of; FVector2D At = FVector2D::ZeroVector; double Reach = 0.0; FBox2D Name = FBox2D(ForceInit); };
	const TArray<FNavMark>& GetMarks() const { return Marks; }
	void SetMarksForTest(const TArray<FNavMark>& In, const TArray<FBox2D>& InParts = {}) { Marks = In; Parts = InParts; MarksAt = GFrameCounter; }

	UFUNCTION(BlueprintCallable, Category = "HUD|Nav") void ToggleNavMarkers() { bShowNavMarkers = !bShowNavMarkers; }
	UFUNCTION(BlueprintCallable, Category = "HUD|Nav") void ToggleMinimap() { bShowMinimap = !bShowMinimap; }
	UFUNCTION(BlueprintCallable, Category = "HUD|Nav") void CycleNavTarget();

	/** Kind filter for markers, minimap and cycling; the nav target and the system's sun stay shown regardless. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD|Nav")
	ENavFilter NavFilter = ENavFilter::All;
	UFUNCTION(BlueprintCallable, Category = "HUD|Nav") void CycleNavFilter();
	UFUNCTION(BlueprintCallable, Category = "HUD|Nav") bool SetNavFilterByName(const FString& Name);
	UFUNCTION(BlueprintCallable, Category = "HUD|Nav") FString NavFilterName() const;
	bool PassesNavFilter(ENavObjectKind Kind) const;
	/** Whether a nav object is listed and marked from here: stars and nebulae always, anything else only within
	 *  FarSystemCm (bodies of another star system project onto its star). */
	bool IsNavListed(const FNavObject& O, double Dist) const;
	static constexpr double FarSystemCm = 1.0e16;
	/** Select a specific nav object; false if it is not in the gathered list. */
	UFUNCTION(BlueprintCallable, Category = "HUD|Nav") bool SetNavTargetActor(AActor* Actor);
	/** Select by actor name or label substring. */
	UFUNCTION(BlueprintCallable, Category = "HUD|Nav") bool SetNavTargetByName(const FString& Name);
	UFUNCTION(BlueprintCallable, Category = "HUD|Nav") void ClearNavTarget() { NavTarget = nullptr; }

	/** The current nav target's gathered record, if any. */
	bool GetNavTargetInfo(FNavObject& Out);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD")
	FLinearColor Accent = FLinearColor(0.55f, 0.8f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD")
	FLinearColor Warning = FLinearColor(1.f, 0.6f, 0.2f);

private:
	FCornerTurn Corner;
	/** The corner is turned: once a frame, whatever is drawn. */
	void TurnCorner(const AStarshipPawn& Ship, float Dt);
	TArray<SlonkCorner::FNeed> CornerNeeds; float CornerLook = 0.f;
	TArray<FNavMark> Marks; uint64 MarksAt = 0;
	/** The display's own parts, as the marks were last drawn round them. */
	TArray<FBox2D> Parts;
	void DrawHelm(const class AStarshipPawn& Ship, float UIScale);
	void GatherNavObjects(bool bForce = false);
	void DrawNavMarkers(const AActor* Ship, float UIScale);
	void ReadShip(const class AStarshipPawn& Ship, struct FFlightReadout& Out);
	/** For a crew member on foot, aboard or outside. */
	void ReadPerson(const class APersonPawn& Person, struct FFlightReadout& Out);
	void ReadView(const class AStarshipPawn* Ship, const class APersonPawn* Person, struct FFlightReadout& Out) const;
	/** Points, rating, the system's survey, and the scan: under way, or what it would be of. */
	void ReadScience(const class AStarshipPawn& Ship, struct FFlightBlock& Into);
	/** Where the course is laid for, how far, how long. */
	FString CourseLine(const AActor* From) const;
	/** How far off a thing is: to its surface; to the ground under us when it is the world we are over (bOver). */
	double RangeTo(const FNavObject& O, const AActor* From, bool* bOver = nullptr) const;
	/** How far out the map goes. */
	double MapReachCm(const AActor* From) const;
	void TakeAlert(const class AStarshipPawn* Ship);
	/** Text in the panels' type, with a shadow (Size in points, already scaled). */
	void Write(const FString& Text, const FLinearColor& Color, float X, float Y, float Size, bool bCaps = true);
	FVector2D TextSize(const FString& Text, float Size, bool bCaps = true) const;
	/** A mark's name, where there is room for it beside the mark: false when there is none. */
	bool PlaceName(const FString& Text, const FLinearColor& Color, const FVector2D& At, float Off, float Size, const FBox2D& Within, bool bMust = false);
	/** What of the screen has something on it this frame: the display's parts (the first Reserved), then the names. */
	TArray<FBox2D> Taken;
	/** And the displays of the bridge that are in the view. */
	void TakeGlass(const AStarshipPawn* Ship);
	/** Those of them that what is on the main viewer covers. */
	TArray<FBox2D> Viewers;
	/** Behind any of them, the captain's own as well. */
	bool IsBehindGlass(const FVector2D& Px) const { for (int32 k = Parts.Num(); k < Reserved && k < Taken.Num(); ++k) { if (Taken[k].IsInside(Px)) { return true; } } return false; }
	bool IsBehindViewer(const FVector2D& Px) const { return Viewers.ContainsByPredicate([&Px](const FBox2D& B) { return B.IsInside(Px); }); }
	int32 Reserved = 0;
	void DrawMinimap(const AActor* Ship, float UIScale);
	/** Where everything on it is; and the marks of what can be pointed at, for a map whose corner is there in the view. */
	const FCornerMap& LayMap(const AActor* From, const FVector2D& At, float UIScale);
	void MakeMap(const AActor* From, FCornerMap& M) const;
	const AActor* CornerFrom() const;
	TSharedPtr<FCornerMap> Map; uint64 MapAt = 0;
	/** Whether a nav object is in the science log already. */
	bool IsScanned(const FNavObject& O) const;
	/** A small tick mark: the object is catalogued. */
	void DrawTick(float X, float Y, float Size, const FLinearColor& Color);
	void DrawCircle(float CX, float CY, float R, const FLinearColor& Color, int32 Segments = 32, float Thickness = 1.f);
	void DrawEllipse(float CX, float CY, float RX, float RY, const FLinearColor& Color, int32 Segments = 48, float Thickness = 1.f);
	void DrawArc(float CX, float CY, float R, float FromDeg, float ToDeg, const FLinearColor& Color, int32 Segments = 12, float Thickness = 1.f);
	/** The nav target's colour this frame: white pulsing toward the accent, apart from the kind colours. */
	FLinearColor NavTargetColor() const;
	FVector2D MinimapProject(const FVector& Relative, double Scale, const FVector2D& Mid, float YawDeg) const;

	UPROPERTY() TObjectPtr<class UFont> CanvasFace;
	TArray<FNavObject> NavObjects;
	FVector StarLocation = FVector::ZeroVector;
	double BeltRadiusCm = 0.0;
	float NavTime = 0.f;
	double LastNavGatherTime = -1.0;
	float SmoothedFrameMs = 0.f;
	float SmoothedGpuMs = 0.f;

	void DrawReticle(float Scale);
};
