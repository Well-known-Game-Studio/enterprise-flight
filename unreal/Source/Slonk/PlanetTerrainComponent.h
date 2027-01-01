// Slonk - chunked quadtree terrain on a cube-sphere. Each planet with relief gets one of these: six root chunks
// cover the globe from space, and the quadtree splits toward the camera down to metre-sized cells, so the same
// surface serves the view from orbit and a flight along a canyon floor. Chunk meshes are built off the game
// thread from the height field in PlanetTerrain.h, in doubles, and stored relative to the chunk's own origin, so
// float vertex positions stay exact to the centimetre on a 6,000 km body.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "PlanetTerrain.h"
#include "TerrainBudget.h"
#include "TerrainScatter.h"
#include "Tasks/Task.h"
#include "TerrainSurfaces.h"
#include "PlanetTerrainComponent.generated.h"

class UDynamicMeshComponent;
class UScatterInstancesComponent;
class UPlanetInstancesComponent;
class UStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
namespace UE::Geometry { class FDynamicMesh3; }

UCLASS(ClassGroup = (Slonk), meta = (BlueprintSpawnableComponent))
class SLONK_API UPlanetTerrainComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UPlanetTerrainComponent();

	/** Vertices per chunk edge (cells = steps, vertices = steps + 1). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain", meta = (ClampMin = "8", ClampMax = "128"))
	int32 GridSteps = 64;

	/** A chunk splits while the camera is closer than this many chunk edges. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain")
	float SplitFactor = 1.6f;
	/** A split chunk merges back only this much further off than it split at, so a view on the line between two levels
	 *  does not flip them from frame to frame. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain", meta = (ClampMin = "1", ClampMax = "2"))
	float SplitHysteresis = 1.2f;

	/** Finest cell the quadtree will go to, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain")
	float MinCellCm = 12.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain", meta = (ClampMin = "1", ClampMax = "24"))
	int32 MaxDepth = 22;

	/** Built chunks that have scrolled out of use are kept hidden, up to this many, so coming back is instant. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain", meta = (ClampMin = "0", ClampMax = "4000"))
	int32 ParkedBudget = 320;

	/** Chunks with edges shorter than this cast shadows (the far ones only churn the shadow maps). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain")
	float ShadowCastEdgeCm = 6.0e6f;

	/** Builds in flight at once: 0 (the default) by the machine, half its task workers from 4 to 16; or this many. The
	 *  console variable slonk.Terrain.Builds, set over 0, stands over this for every terrain (for an A/B). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain", meta = (ClampMin = "0", ClampMax = "32"))
	int32 MaxConcurrentBuilds = 0;

	/** Meshes handed to the renderer per update. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain", meta = (ClampMin = "1", ClampMax = "32"))
	int32 MaxUploadsPerUpdate = 6;

	/** Chunks with edges shorter than this cast their rocks' and bushes' shadows; trees cast them from chunks twice
	 *  this size, and grass never does. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain|Scatter")
	float ScatterShadowEdgeCm = 8000.f;

	/** Rocks and tree trunks within this of the pawn are solid to the crew's boots. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain|Scatter")
	float ScatterSolidReachCm = 4000.f;

	/** Plants stop swaying in the wind beyond this, cm: their shadows and motion cost nothing further out. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain|Scatter")
	float PlantWindDistanceCm = 30000.f;

	/** Set the field, material and radius; clears any built chunks. */
	void Configure(const FPlanetTerrainParams& InParams, UMaterialInterface* InMaterial, bool bKeepSurface = false);

	/** The rocks and plants on the ground (TerrainScatter.h): on or off, how many, whether there are towns to keep
	 *  clear, and how much grows. A change rebuilds the chunks fine enough to carry any, in place. */
	void SetScatterOptions(bool bEnabled, float Density, bool bCities, float Life, const FCivilization& People);
	/** Makes the rocks round a world position solid for a while, wherever the pawn is: a transporter's destination,
	 *  so the arrival trace stands the person on a boulder rather than inside it. */
	void PinSolidRocks(const FVector& WorldPos, double Seconds);
	const FScatterSettings& GetScatterSettings() const { return Scatter; }
	/** The world's flora: its species by slot (FloraTypes.h). Set before the terrain is configured, or after: a change of
	 *  species holds the new forms' meshes, gives every plant set its species' mesh and material, and builds the chunks
	 *  carrying plants again. A species drawn as the Earth's are shares the foliage material; a strange one has an
	 *  instance of its own carrying its look (SlonkFlora::LookOf), if the material has been built with the species'
	 *  parameters, and the shared one, with no glow, until it is. */
	void SetFlora(const FFloraProfile& InFlora);
	const FFloraProfile& GetFlora() const { return Scatter.Flora; }
	/** Whether the foliage material has the species' parameters (tools/planet_materials/foliage_material.py builds it). */
	bool HasFloraMaterial() const { return bFloraMaterial; }
	/** The material a flora slot's sets are drawn in: the shared foliage material, or the species' own. */
	UMaterialInterface* GetFloraMaterial(int32 Slot) const { return MaterialOfSet(SlonkScatter::FloraMesh(Slot)); }
	/** For the debug commands: a plant of a flora slot standing near a planet-local unit direction, found by building the
	 *  chunks round it as the game does (synchronous, a few dozen chunks at most: debug use). False if none stands within
	 *  MaxCm. OutLocalCm is its foot, planet-local; OutHeightCm its height. */
	bool FindPlant(int32 Slot, const FVector& FromDir, double MaxCm, FVector& OutLocalCm, double& OutHeightCm) const;
	/** One line a live slot for the debug readout: what stands in it, what it is drawn in, how many show now. */
	void DescribeFlora(TArray<FString>& OutLines) const;
	/** The world's landmarks (Landmarks.h): none unless the world rolled some. Set before the terrain is configured, or
	 *  after: a change builds the chunks that carried any, or will, again. They are drawn in the rocks' material. */
	void SetLandmarks(const FLandmarkProfile& InLandmarks);
	const FLandmarkProfile& GetLandmarks() const { return Scatter.Landmarks; }
	/** The landmark of a kind (any kind for ELandmark::Count) standing nearest a planet-local unit direction, on that
	 *  direction's face of the planet and within 400 km over the ground, or the first of its site if it is one of a
	 *  row or a cluster: read from the planet's field, as the chunks place them. False if the world has none there. */
	bool FindLandmark(ELandmark Kind, const FVector& FromDir, SlonkScatter::FLandmarkStand& Out) const;
	/** Rocks and plants on the chunks showing, the rocks and trunks with collision round the pawn, and the instance
	 *  components made. */
	int32 GetVisibleRockCount() const { return VisibleRocks; }
	int32 GetVisiblePlantCount() const { return VisiblePlants; }
	int32 GetSolidRockCount() const { return SolidRocks; }
	int32 GetScatterSetCount() const { return SetPool.Num(); }
	/** The instances and instance sets on the chunks showing, by scatter mesh, as of the last view update. */
	FString DescribeVisibleScatter() const;
	/** How many of each class's far levels to use (FScatterSettings::MaxFarLevels); a change rebuilds the scatter. */
	void SetScatterFarLevels(int32 Levels);

	/** The motes over the ground, carried on the chunks with the scatter (SlonkScatter::FMoteSettings, from the world's
	 *  fauna): a change that moves them builds again every chunk fine enough to carry any (RebuildChunksUpTo, as a change
	 *  of the scatter's settings does), the builds in flight waited for first; until they land the near ground shows the
	 *  coarser chunks above, with the little their level carries (no grass, stones or shrubs) and nothing solid round the
	 *  pawn. Their glow goes to the material alone.
	 *  Drawn in M_Fauna's mote branch; while M_Fauna has none (built before it) there are none, unless slonk.Fauna.Debug
	 *  draws them in the engine's basic material. */
	void SetMoteOptions(const SlonkScatter::FMoteSettings& InMotes);
	const SlonkScatter::FMoteSettings& GetMoteSettings() const { return Motes; }
	/** The mote settings the chunk builds take: none while nothing can draw them. */
	SlonkScatter::FMoteSettings MoteBuildSettings() const;
	/** Whether M_Fauna has its mote branch (else nothing draws the motes but slonk.Fauna.Debug's basic material). */
	bool HasMoteMaterial() const { return bMoteMaterial; }
	/** The mote clouds on the chunks showing, as of the last view update, and a line for the debug readout. */
	int32 GetVisibleMoteCount() const { return VisibleMotes; }
	FString DescribeMotes() const;
	/** How far from the camera the trees reach on this world under the settings now, cm, and how many far levels that is. */
	double GetTreeReachCm(int32* OutFarLevels = nullptr) const;
	/** The scatter settings the chunk builds take: the settings, with the fade set from the split factor. */
	FScatterSettings BuildScatterSettings() const;
	/** Traces the boots' channel down through the solid rocks nearest the pawn, up to MaxRocks of them: how many
	 *  were tried, and in OutHits how many the trace found solid. A check that what is drawn is what is stood on.
	 *  bLandmarks: through the solid landmarks nearest the pawn instead (Landmarks.h). */
	int32 CheckSolidRocks(int32 MaxRocks, int32& OutHits, bool bLandmarks = false) const;

	/** The face and the chunk (X, Y) at a depth under a planet-local direction. */
	static bool ChunkAt(const FVector& Dir, int32 Depth, int32& OutFace, int64& OutX, int64& OutY);
	/** The rocks and plants a chunk carries, built as a chunk build builds them, as planet-local transforms by mesh;
	 *  the drawn height (cm above sea level) at each one's direction, from the chunk's own triangles; and the chunk's
	 *  origin, planet-local; and, if asked, the forest's cover at each grid vertex as the material reads it (UV3.y,
	 *  SlonkScatter::TreeCover), each piece's custom floats by mesh (SlonkScatter::NumCustomFloats each) and the edge the
	 *  build measured (which says what it carries); and how steep the material reads each grid vertex (UV0.y). For tests. */
	static void BuildChunkScatterForTest(const FPlanetTerrainParams& P, const FScatterSettings& S, int32 Face, int32 Depth, int64 X, int64 Y, int32 Steps,
		TArray<FTransform> (&OutPlanetLocal)[SlonkScatter::NumMeshes], TArray<double> (&OutDrawnHeightCm)[SlonkScatter::NumMeshes], FVector* OutOrigin = nullptr, TArray<float>* OutTreeCover = nullptr,
		TArray<float>* OutMark = nullptr, double* OutSkirtCm = nullptr, TArray<float> (*OutCustom)[SlonkScatter::NumMeshes] = nullptr, double* OutBuiltEdgeCm = nullptr, TArray<float>* OutSlope = nullptr);
	/** Everything a chunk build makes, as one CRC: the drawn vertices, their normals and every attribute the material
	 *  reads (the forest's cover among them), the grid's heights, the triangles, and the rocks' and plants' transforms
	 *  and custom data. Two builds agree bit for bit when their CRCs do. For the tests that hold a world's look fixed. */
	static uint32 ChunkBuildCrcForTest(const FPlanetTerrainParams& P, const FScatterSettings& S, int32 Face, int32 Depth, int64 X, int64 Y, int32 Steps = 64,
		const SlonkScatter::FMoteSettings* Motes = nullptr);
	/** The mote clouds a chunk carries, built as a chunk build builds them: their planet-local transforms and custom floats,
	 *  the drawn height (cm above sea level) at each one's direction from the chunk's own triangles, and the chunk's
	 *  origin. For tests. */
	static void BuildChunkMotesForTest(const FPlanetTerrainParams& P, const FScatterSettings& S, const SlonkScatter::FMoteSettings& M, int32 Face, int32 Depth, int64 X, int64 Y,
		int32 Steps, TArray<FTransform>& OutPlanetLocal, TArray<float>& OutCustom, TArray<double>& OutDrawnHeightCm, FVector* OutOrigin = nullptr);
	/** How high the ground at a chunk's middle is taken to be, cm, for how near the chunk is: the sea's level over a sea. */
	static double CentreHeightOf(const FPlanetTerrainParams& P, const FVector& Centre, double EdgeCm);
	/** A chunk's height grid as a chunk build makes it (the heights of its drawn triangles' corners, cm above sea level,
	 *  (Steps + 1)^2), and the drawn height in such a grid at a planet-local direction, from its triangles, as
	 *  DrawnHeightAtLocalDir reads a chunk on screen. For tests. */
	static void BuildChunkHeightsForTest(const FPlanetTerrainParams& P, int32 Face, int32 Depth, int64 X, int64 Y, int32 Steps, TArray<float>& OutHeights, int32 CoarseSlope = -1, double StructureSpacingCm = -1.0,
		double* OutSkirtCm = nullptr, int32* OutExact = nullptr);
	/** What the material tells a chunk's water by, at each point of its grid as a chunk build makes it (OutDirs: which way it lies from
	 *  the world's middle): X the sea's mark (the colour's green), Y the still water's depth (UV7.y, km), Z a river's (UV5.y). */
	static void BuildChunkWaterForTest(const FPlanetTerrainParams& P, int32 Face, int32 Depth, int64 X, int64 Y, int32 Steps, TArray<FVector>& OutDirs, TArray<FVector3f>& OutWater);
	static double ChunkHeightAtForTest(const TArray<float>& Heights, int32 Steps, int32 Depth, int64 X, int64 Y, const FVector& Dir);

	/** Pick LOD for this view (world space), launch builds, swap finished meshes in. Call a few times a second. */
	/** Refine for the camera and for the pawn (the ground it stands on matters a chase camera's length away). The way the
	 *  camera looks (world space; zero: none known) builds what is in front of it before what is behind. */
	void UpdateView(const FVector& ViewLocationWorld, const FVector& PawnLocationWorld, const FVector& ViewForwardWorld = FVector::ZeroVector);
	/** Places ahead of the pawn (world space) that the ground should be ready for before it gets there: the way an autopilot
	 *  will fly in the next few seconds. Each refines the ground as the pawn would standing there, built after what the
	 *  camera needs now. Held until set again (an empty list lets them go). */
	void SetLookAhead(const TArray<FVector>& WorldPoints);

	void SetTerrainVisible(bool bShow);
	/** The chunks the last UpdateView chose to show, built and ready, whether the terrain is shown or not: a world beyond
	 *  the horizon made ready for an awaited view (APlanetBody::SetAwaitedView) is drawn from them in a wormhole's far
	 *  staging area. Whether they cover all the ground it chose (none of it still waiting for its first chunk): partly
	 *  built, the ground they leave would be a hole. */
	bool GetChosenChunks(TArray<UDynamicMeshComponent*>& Out) const;
	/** Where the last UpdateView looked from (planet-local cm), so a chosen selection can be told from one for another view. */
	const FVector& GetLastViewLocal() const { return LastCamLocal; }
	/** A chunk component's upload: rising each time a built mesh is set on it (0: none yet), so a copy of it can tell a mesh
	 *  rebuilt the same in counts and change stamp from the one it copied. */
	uint32 MeshUploadOf(const UDynamicMeshComponent* C) const { const uint32* N = MeshUploads.Find(C); return N ? *N : 0; }
	bool IsTerrainVisible() const { return bTerrainVisible; }

	/**
	 * Ground height (cm above the sea-level sphere; the sea is 0) under a world position: the drawn mesh where a
	 * chunk is on screen there (the deepest one showing, its triangles interpolated), else the field at full detail.
	 * The two differ by some decimetres on steep rock at the finest cells, and by metres where coarser ones are showing,
	 * and feet, skids and hover heights have to agree with what is drawn.
	 */
	double SurfaceHeightAtWorld(const FVector& WorldPos) const;
	/** The drawn mesh's height above sea level in a planet-local direction; false where no chunk is showing. */
	bool DrawnHeightAtLocalDir(const FVector& DirLocal, double& OutHeightCm) const;
	/** The full field sample under a world position. */
	FPlanetTerrainSample SampleAtWorld(const FVector& WorldPos, double MinWavelengthCm = 0.0) const;

	const FPlanetTerrainParams& GetParams() const { return Params; }

	/**
	 * Searches the globe for a landmark: "canyon" (deepest canyon floor), "rim", "river", "mountain" (highest ground), "land" (any
	 * ground above sea near the given direction), "coast"; and on a world the tides hold, "substellar" (the dry ground
	 * nearest the point under the star), "ring" (the temperate ring's sunlit edge along the terminator) and "nightcap"
	 * (the middle of the far side's ice). Returns the planet-local unit direction and the ground
	 * height there; false if nothing qualifies. Coarse (a few thousand samples) and synchronous: debug use.
	 */
	bool FindFeature(const FString& Kind, const FVector& NearDir, FVector& OutDir, double& OutHeightCm, const FVector& SunDirLocal = FVector::ZeroVector) const;
	/** Logs the steepest ground within RadiusCm of a unit direction (planet-local), every 20 m, as the terrain draws it (the
	 *  land's fine tiles waited for), against the land without its fine tiles and without its small valleys, with what the
	 *  land model's water does there: the dev command "terrain steep". */
	void LogSteepest(const FVector& Dir, double RadiusCm) const;
	/** The edges shared by the chunks drawn within RadiusCm of a planet-local direction: how far apart the two stand along
	 *  each, the furthest first, logged, and what makes the difference at the worst place on it (for a wall seen along a
	 *  straight line on the ground): the dev command "terrain seams". */
	void LogSeams(const FVector& Dir, double RadiusCm) const;
	/** Logs what a structure sample costs on one thread over the grid of the chunk at Depth under a unit direction (planet-
	 *  local), whole and with the land's fine tiles, its small valleys and gullies, or its land model taken away: the dev
	 *  command "terrain cost". */
	void LogSampleCost(const FVector& Dir, int32 Depth) const;
	/** Logs what grows by the water about a unit direction (planet-local): at it and on a ring RadiusCm out, the samples' water,
	 *  height, the water beside them, how much the land model holds them, and the woods' band and the reeds' ground
	 *  (FPlanetTerrainSample::Bank, Marsh), as the chunks read them (the land's fine tiles waited for) and coarser, without
	 *  the tiles. Synchronous: debug use. */
	void LogWaterSide(const FVector& Dir, double RadiusCm) const;
	/** The ground along a line from Dir the way Along points, a point every StepCm over LengthCm, logged as the material is handed
	 *  it: its height, its water, and how far across the nearest river it lies (ship terrain ahead). */
	void LogAhead(const FVector& Dir, const FVector& Along, double LengthCm, double StepCm) const;
	int32 GetVisibleChunkCount() const { return VisibleChunks; }
	int32 GetBuiltChunkCount() const { return BuiltChunks; }
	int32 GetPendingBuildCount() const { return PendingBuilds; }
	int32 GetDeepestVisibleDepth() const { return DeepestVisible; }
	int32 GetParkedChunkCount() const { return ParkedChunks; }
	/** The last update's chunks drawn coarser than wanted (their children still building), and its places with nothing
	 *  built to show yet: both 0 once the ground under the view is all drawn as it should be. */
	void LogSurfaceCounts() const;
	int32 GetDetailDebt() const { return DetailDebt; }
	/** How much of that is the ground right under the pawn: 0 where it is drawn as finely as wanted. */
	int32 GetUnderfootDebt() const { return UnderfootDebt; }
	/** And how much of it is on the screen. */
	int32 GetInSightDebt() const { return InSightDebt; }
	int32 GetUncoveredCount() const { return Uncovered; }

	/** Has every planet instance in the world's scene written into the GPU scene this frame (UPlanetInstancesComponent::
	 *  QueueWriteAll), through this terrain's anchor, made if there is none: for planet instances that are not the
	 *  scatter's (the animals, UPlanetFaunaComponent), which need it whatever slonk.Scatter.GPUInstances says. Once a
	 *  frame at most, with the view update's own. */
	void QueuePlanetInstanceWrites();

	/** Every surface material parameter set so far is also applied to new chunk instances. */
	void SetScalarParameter(FName Name, float Value);
	void SetVectorParameter(FName Name, const FLinearColor& Value);
	/** What the world's lakes and rivers carry (LandLiquids.h; null for none) and the texture of it (FLandLiquids::ToTexture) its water
	 *  is coloured from. */
	void SetLiquids(const TSharedPtr<const struct FLandLiquids, ESPMode::ThreadSafe>& InLiquids, UTexture2D* Map);
	/** Which of the settlements have their towns built, and so their streets paved, by their numbers (APlanetBody::ShowTowns):
	 *  gone by within NearCm of the view, where every town there is has been built. Null: by the land alone. */
	void SetTowns(UTexture2D* Map, float NearCm);
	const TSharedPtr<const struct FLandLiquids, ESPMode::ThreadSafe>& GetLiquids() const { return Liquids; }

	virtual void BeginDestroy() override;

private:
	struct FBuildResult
	{
		SlonkSurface::FCoverage Surface;
		TUniquePtr<UE::Geometry::FDynamicMesh3> Mesh;
		FVector Origin = FVector::ZeroVector;   // planet-local cm
		FBox LocalBounds = FBox(ForceInit);
		/** Height above sea level (water surface over water) at each grid vertex, row-major (Steps + 1)^2. */
		TArray<float> Heights;
		int32 Steps = 0;
		/** The chunk's edge as the build measures it, cm: the one its scatter is placed by (SlonkScatter::FChunkGrid). */
		double EdgeCm = 0.0;
		SlonkScatter::FChunkScatter Scatter;
		/** Its fauna, apart from the scatter (whose every piece the build CRCs hash): the mote clouds. */
		SlonkScatter::FChunkFauna Fauna;
		/** For the benchmark flights (SlonkPerf): when the build started on its worker (FPlatformTime seconds), how long
		 *  it took there, and each stage's share of that (SlonkChunkStage in the .cpp). */
		double StartedAt = 0.0;
		double BuildSec = 0.0;
		double StageSec[8] = {};
		/** The structure's lattice on the deep levels: how many points it took, and how many vertices between were sampled
		 *  themselves (by the water or a sharp profile); both 0 where every vertex was. */
		int32 StructureNodes = 0;
		int32 StructureExact = 0;
	};
	struct FNode
	{
		int32 Face = 0;
		int32 Depth = 0;
		int64 X = 0, Y = 0;
		/** Unit direction of the chunk centre and its edge length on the sea-level sphere, cm. */
		FVector Centre = FVector::ZAxisVector;
		double EdgeCm = 0.0;
		/** Planet-local position of the chunk origin (centre, sea level). */
		FVector Origin = FVector::ZeroVector;
		/** Ground height at the centre, cm, sampled coarsely when the node is made: LOD distance is measured to it. And whether
		 *  the land's fine tiles it is read off were made by then: if not, it is read again once they are (HaveHeight). */
		double CentreHeightCm = 0.0;
		bool bHeightHad = true;
		TUniquePtr<FNode> Children[4];
		UDynamicMeshComponent* Mesh = nullptr;
		bool bReady = false;
		bool bBuilding = false;
		/** The last update chose to show it, whether or not the terrain is shown (GetChosenChunks): the update's stamp, so a
		 *  node hidden by any other path (parked, freed, culled) since is not counted. */
		bool bChosen = false;
		uint32 ChosenStamp = 0;
		/** For the benchmark flights: the last update that asked for its build, when the run of updates asking for it
		 *  began (FPlatformTime seconds; negative while none is asking), and when its build was launched. */
		uint32 LastRequested = 0;
		double RequestedAt = -1.0;
		double LaunchedAt = 0.0;
		/** Its children are what is drawn (it was split): it merges again only further off than it split (SplitHysteresis). */
		bool bSplitShown = false;
		TSharedPtr<FBuildResult, ESPMode::ThreadSafe> Result;
		UE::Tasks::TTask<void> Task;
		uint32 LastWanted = 0;
		/** The grid heights of the mesh this node shows (see FBuildResult), for ground queries. */
		TArray<float> Heights;
		int32 HeightSteps = 0;
		/** The edge its mesh's build measured, cm (FBuildResult::EdgeCm), which says whether that mesh carries scatter:
		 *  across a face it runs from 0.7 to 1 of EdgeCm, the one the quadtree splits by. */
		double BuiltEdgeCm = 0.0;
		/** The chunk's rocks and plants by mesh, attached to its mesh and shown and hidden with it: GPU-only planet instances,
		 *  or (slonk.Scatter.GPUInstances 0) the engine's instanced meshes. */
		UStaticMeshComponent* Sets[SlonkScatter::NumMeshes] = {};
		int32 RockCount = 0;
		int32 PlantCount = 0;
		/** The rocks and trees of them big enough to stand on or walk into, chunk-relative, for the collision round
		 *  the pawn. */
		TArray<FTransform> Solids[SlonkScatter::NumMeshes];
		/** Its mote clouds: one set in M_Fauna, attached to its mesh as the scatter's sets are, shown and hidden with it. */
		UStaticMeshComponent* MoteSet = nullptr;
		int32 MoteCount = 0;
		/** The update that last hid its mesh, drawn till then: a chunk shown in the same update in its place carries its
		 *  rocks and plants on (FadeFromEdge). */
		uint32 HiddenStamp = 0;
	};

	void ResetTree(bool bKeepSurface);
	void ReleasePreviousSurface();
	void FreeSubtree(FNode& N);
	void ReleaseSubtree(FNode& N, bool bKeepSurface);
	void EvictParked();
	void ReleaseMesh(FNode& N);
	bool AllChildrenReady(const FNode& N) const;
	void MakeChildren(FNode& N);
	/** Reads a node's ground height again where it was read before the land's fine tiles were made, once they are. */
	void HaveHeight(FNode& N) const;
	void Select(FNode& N, const FVector& CamLocal, double CamDist, const FVector& CamDir, double HorizonCos);
	void RequestBuild(FNode& N, double Priority);
	void LaunchBuilds();
	/** Applies the finished builds, up to MaxUploadsPerUpdate: how many it applied. */
	int32 CollectFinished();
	void ApplyResult(FNode& N);
	void ShowNode(FNode& N, bool bShow);
	/** The chunk's mesh and its rocks together. */
	void SetChunkVisible(FNode& N, bool bShow);
	/** As a chunk is shown, the edge of the chunk that drew its ground till now, cm (the one its build measured), whose
	 *  rocks and plants it carries on, so only those it has and that one had not fade in (M_GroundRock and M_Foliage, by
	 *  each piece's SlonkScatter::CarriedEdge): 0 where finer chunks drew it (they carried all it has), a coarser one's
	 *  where that was drawn (hidden by this update as its children are shown), and 1e30 where nothing was. */
	double FadeFromEdge(const FNode& N) const;
	/** The material's clock (the world's seconds wrapped to the hour, as its Time node with a period of 3600). */
	float FadeClock() const;
	UDynamicMeshComponent* AcquireMesh();
	void ApplyScatter(FNode& N, SlonkScatter::FChunkScatter& Sc);
	void ReleaseScatter(FNode& N);
	/** The chunk's mote clouds onto its set (made, or pooled, as they come and go). */
	void ApplyMotes(FNode& N, SlonkScatter::FChunkFauna& Fauna);
	UStaticMeshComponent* AcquireMoteSet();
	/** The motes' material: M_Fauna with its mote branch switched on, or slonk.Fauna.Debug's basic material; made again
	 *  when that setting changes. The basic material is tried once for each setting; an M_Fauna that does not load, or
	 *  loads without its mote branch, is looked at again every 5 s (FaunaProbedAt), not every frame. It builds nothing
	 *  again itself: SetMoteOptions does, when what it makes changes where the motes are. */
	void EnsureFaunaMaterial();
	/** An instanced set for one scatter mesh (SlonkScatter's index: the rock shapes, then the plants). */
	UStaticMeshComponent* AcquireSet(int32 Mesh);
	/** Makes WriterAnchor if there is none and a scene to put it in. */
	void EnsureWriterAnchor();
	/** Collision for the rocks round the pawn: rebuilt when it has walked a few metres or the chunks there changed. */
	void UpdateSolidRocks();
	void ClearSolidRocks();
	/** Builds again the chunks fine enough to carry scatter, at the far levels used before the change (FarLevelsBefore)
	 *  or after it, whichever reach further, so a chunk losing its scatter lets it go too. */
	void RebuildScatterChunks(int32 FarLevelsBefore, double AtLeastCm = 0.0);
	/** Builds again every chunk whose build measured an edge no longer than MaxEdgeCm, the builds in flight landed first. */
	void RebuildChunksUpTo(double MaxEdgeCm);
	/** The scatter settings the ground's material paints by: the forest's colour (TreeLife) and the settlements'
	 *  clearings (Clearings). */
	void ApplyScatterToMaterial();
	void MakeRoots();
	void ChunkFrame(int32 Face, int32 Depth, int64 X, int64 Y, FVector& OutCentre, double& OutEdge) const;
	static FVector CubeDir(int32 Face, double U, double V);
	/** The inverse of CubeDir: which face a direction falls on and its (U, V) there. */
	static bool FaceUV(const FVector& Dir, int32& OutFace, double& OutU, double& OutV);
	/** The drawn height at (U, V) from a chunk's grid of heights, on its triangles. */
	static double GridHeightAt(const TArray<float>& Heights, int32 Steps, int32 Depth, int64 X, int64 Y, double U, double V);
	/** CoarseSlope: how many of the refinement's slope steps wide a cell must be for its chunk to take its slope over its own
	 *  cell (slonk.Terrain.CoarseSlope; 0: never; -1: as that console variable says). */
	/** StructureSpacingCm: on the deep levels, the structure taken on a lattice no more than this far apart and laid between
	 *  the vertices where it is smooth (slonk.Terrain.StructureSpacing; 0: at every vertex; -1: as that console variable says). */
	static void BuildChunk(const FPlanetTerrainParams& P, const FScatterSettings& Sc, const SlonkScatter::FMoteSettings& Mo, int32 Face, int32 Depth, int64 X, int64 Y, int32 Steps,
		FBuildResult& Out, int32 CoarseSlope = -1, double StructureSpacingCm = -1.0);

	FPlanetTerrainParams Params;
	FScatterSettings Scatter;
	UPROPERTY() TObjectPtr<UMaterialInterface> Material;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> MID;
	// Soft references keep all three specializations in the cook.
	UPROPERTY() TSoftObjectPtr<UMaterialInterface> DryMaterial;
	UPROPERTY() TSoftObjectPtr<UMaterialInterface> WaterMaterial;
	UPROPERTY() TSoftObjectPtr<UMaterialInterface> FarMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> DryMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> WaterMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FarMID;
	TSharedPtr<const struct FLandLiquids, ESPMode::ThreadSafe> Liquids;
	UPROPERTY() TArray<TObjectPtr<UDynamicMeshComponent>> Pool;
	TArray<UDynamicMeshComponent*> FreeMeshes;
	// Pool owns these too. Their previous vertex and attribute storage has been released.
	TArray<UDynamicMeshComponent*> EmptyMeshes;
	SlonkTerrainBudget::FState BudgetState;
	SlonkTerrainBudget::FLimits Budget{};
	double LastTerrainWorkMs = 0;
	// Still owned by Pool, excluded from reuse until the incoming land has coverage.
	struct FRetainedChunk
	{
		UDynamicMeshComponent* Mesh;
		int32 Face, Depth, Steps;
		int64 X, Y;
		TArray<float> Heights;
	};
	TArray<FRetainedChunk> PreviousSurface;
	TArray<FNode*> PendingShow; // valid only during Select in the current update
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> RockMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> FoliageMID;
	/** Each flora slot's own material, where its species is not drawn as the Earth's are (none: the shared one), and
	 *  whether the foliage material has the parameters they carry. */
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> FloraMIDs;
	bool bFloraMaterial = false;
	bool bFloraMaterialsMade = false;
	void MakeFloraMaterials();
	/** The mesh and the material of a scatter set: a rock shape's, or its flora slot's species'. */
	UStaticMesh* MeshOfSet(int32 Mesh) const;
	UMaterialInterface* MaterialOfSet(int32 Mesh) const;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> SetPool;
	TArray<UStaticMeshComponent*> FreeSets[SlonkScatter::NumMeshes];
	SlonkScatter::FMoteSettings Motes;
	/** The motes' material (EnsureFaunaMaterial), whether it is M_Fauna with its mote branch, and the slonk.Fauna.Debug it
	 *  was made under (-1: none made yet). */
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> FaunaMID;
	bool bMoteMaterial = false;
	int32 FaunaMIDDebug = -1;
	/** When M_Fauna was last looked at for its mote branch, game seconds: one without it is looked at again now and then,
	 *  so a material built again while the world runs (the editor's) brings its motes in. */
	double FaunaProbedAt = -1.0e9;
	/** What it was last given, so a material made again has it too and nothing unchanged is sent again. */
	FLinearColor FaunaSunDirection = FLinearColor(0.f, 0.f, 1.f, 0.f);
	FLinearColor FaunaGlow = FLinearColor::Black;
	float FaunaPxPerRad = -1.f;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> MoteSetPool;
	TArray<UStaticMeshComponent*> FreeMoteSets;
	int32 VisibleMotes = 0;
	/** Always in the scene while the terrain is: carries each frame's write of every planet instance into the GPU scene
	 *  (UPlanetInstancesComponent::QueueWriteAll), one empty instance of its own. */
	UPROPERTY() TObjectPtr<UPlanetInstancesComponent> WriterAnchor;
	/** The frame the anchor's write was last queued in (GFrameCounter). */
	uint64 WriterQueuedFrame = MAX_uint64;
	/** Collision-only copies of the rocks round the pawn, one per kind, planet-local. */
	UPROPERTY() TArray<TObjectPtr<UScatterInstancesComponent>> SolidSets;
	uint64 SolidSignature = 0;
	FVector SolidCentre = FVector(1.0e30, 0.0, 0.0);
	FVector SolidLastPawn = FVector::ZeroVector;
	/** Planet-local; the rocks round it stay solid until SolidPinUntil (world seconds). */
	FVector SolidPinLocal = FVector::ZeroVector;
	double SolidPinUntil = -1.0;
	int32 VisibleRocks = 0;
	int32 VisibleByMesh[SlonkScatter::NumMeshes] = {};
	int32 VisibleSetsByMesh[SlonkScatter::NumMeshes] = {};
	int32 VisiblePlants = 0;
	int32 SolidRocks = 0;
	TUniquePtr<FNode> Roots[6];
	struct FRequest { FNode* Node; double Priority; };
	TArray<FRequest> Requests;
	TArray<FNode*> InFlight;
	TArray<UE::Tasks::TTask<void>> RetiringBuilds;
	uint32 Stamp = 0;
	bool bTerrainVisible = true;
	bool bConfigured = false;
	int32 VisibleChunks = 0;
	/** Chunks and sets shown or hidden since FlipsSince (slonk.Terrain.LogFlips). */
	int32 ChunkFlips = 0;
	double FlipsSince = 0.0;
	/** The updates of the solid rocks since FlipsSince, and their time (s). */
	int32 SolidUpdates = 0;
	double SolidUpdateSec = 0.0;
	double SolidUpdateMaxSec = 0.0;
	int32 BuiltChunks = 0;
	int32 PendingBuilds = 0;
	int32 DeepestVisible = 0;
	int32 ParkedChunks = 0;
	/** This update's: the chunks and sets shown or hidden, and the chunks drawn coarser than wanted (split, but their
	 *  children not all built yet), for the benchmark flights. */
	int32 FlipsThisUpdate = 0;
	int32 DetailDebt = 0;
	/** Of those, and of the places with nothing drawn, the ones the pawn is over. */
	int32 UnderfootDebt = 0;
	/** And the ones on the screen. */
	int32 InSightDebt = 0;
	/** The rocks' and plants' sets fading in (slonk.Scatter.FadeInSec), each till its latest fade ends (FadeClock, unwrapped
	 *  as the world's seconds): their shadows drawn again each frame meanwhile, as a still world caches them, and once more
	 *  at the end, when the set is told it is done. And the fade's length the materials were last given. */
	TMap<TWeakObjectPtr<UStaticMeshComponent>, double> Fading;
	float FadeInSet = -1.f;
	FTransform FadeLastXf;
	/** This update's places chosen with nothing built to show there yet (GetChosenChunks). */
	int32 Uncovered = 0;
	FVector LastCamLocal = FVector::ZeroVector;
	TMap<const UDynamicMeshComponent*, uint32> MeshUploads;
	uint32 UploadSerial = 0;
	FVector PawnLocal = FVector::ZeroVector;
	/** The way the camera looks, planet-local (zero: not known), for which builds go first (BuildOrder). */
	FVector ViewFwdLocal = FVector::ZeroVector;
	/** The look-ahead's places (SetLookAhead), planet-local, and the transform they were set under (the planet turns). */
	TArray<FVector> LookAheadWorld;
	TArray<FVector> LookAheadLocal;
	/** How urgent a build is (lower first): by its distance from the view in its own edges, behind the camera later. */
	double BuildOrder(const FNode& N, const FVector& CamLocal) const;
	/** Whether the pawn is over a chunk. */
	bool IsUnder(const FNode& N) const;
	/** Whether any of a chunk is on the screen, or near enough (hidden behind a hill or not). */
	bool InSight(const FNode& N, const FVector& CamLocal) const;
	/** How many builds may be in flight (slonk.Terrain.Builds, or by the machine's workers). */
	int32 BuildSlots() const;
	/** The ground a look-ahead place will want (as Select would choose it for a pawn standing there), asked for after what
	 *  the view wants now (Behind: how many places nearer the pawn come before it) and kept from being let go; nothing is
	 *  shown or hidden. Behind under 0: the view's own ground, AtLocal the camera's place, every level of it at once by the view's own
	 *  ranks, and as fine as the nearer of the camera and the pawn wants it. */
	void Prefetch(FNode& N, const FVector& AtLocal, int32 Behind);
};
