#include "PlanetTerrainComponent.h"
#include "SurfaceGeology.h"
#include "LandModel.h"
#include "LandDetail.h"
#include "IceMargins.h"
#include "LandLiquids.h"
#include "FloraProfile.h"
#include "FaunaMeshes.h"
#include "PlanetCities.h"
#include "PlanetFaunaComponent.h"
#include "GroundRocks.h"
#include "LandmarkMeshes.h"
#include "SlonkMaterials.h"

#include "Components/DynamicMeshComponent.h"
#include "ScatterInstancesComponent.h"
#include "PlanetInstancesComponent.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UDynamicMesh.h"
#include "HAL/IConsoleManager.h"
#include "Algo/Count.h"
#include "Async/ParallelFor.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "ProfilingDebugging/CountersTrace.h"
#include "SlonkPerf.h"
#include "HAL/PlatformMemory.h"
#include "PrimitiveSceneInfoData.h"

static TAutoConsoleVariable<int32> CVarTerrainAdaptive(TEXT("slonk.Terrain.Adaptive"), 1,
	TEXT("Adapt terrain work to descent, game-thread time and memory pressure. 0 restores fixed limits."));
static TAutoConsoleVariable<float> CVarTerrainUploadMs(TEXT("slonk.Terrain.UploadMs"), 2.0f,
	TEXT("Soft game-thread budget for finished terrain uploads in ms. One ready chunk can always progress."));

// The sine of the sun elevation the canyon, rim and river searches prefer, and the half-width of the band that
// earns full marks: low by default so one wall is lit and the other in shadow; raise it for a sunlit floor.
static TAutoConsoleVariable<float> CVarTerrainSunUp(TEXT("slonk.TerrainSunUp"), 0.45f, TEXT("Preferred sine of sun elevation for terrain goto canyon/rim/river/mesa/badlands"));
static TAutoConsoleVariable<float> CVarTerrainSunUpWidth(TEXT("slonk.TerrainSunUpWidth"), 0.25f, TEXT("Half-width of the preferred band"));
// How far the ground's rocks and plants reach (the settings' ground detail sets it): each class's thinned far levels
// drawn, up to this many. With GPU-only instances a level costs the GPU its drawing and the workers its building.
static TAutoConsoleVariable<int32> CVarScatterFarLevels(TEXT("slonk.Scatter.FarLevels"), 3,
	TEXT("How many of each scatter class's thinned far levels to draw (0: each class ends with its own levels; each level about doubles the trees' reach, and at 4, Horizon, they take as many more as they need to reach 20 km)"));
// The rocks and plants as GPU-only planet instances (UPlanetInstancesComponent): turning with the world costs a single
// mesh's move a set, the instances rewritten on the GPU. 0: the engine's instanced meshes, every instance re-sent from
// the CPU each frame the world turns (for comparison). Sets made after a change take it.
static TAutoConsoleVariable<int32> CVarScatterGPUInstances(TEXT("slonk.Scatter.GPUInstances"), 1,
	TEXT("Rocks and plants as GPU-only instances, rewritten on the GPU as the world turns (1, the default), or the engine's instanced meshes (0)"));

// The rocks and plants a chunk brings as it is first drawn, where the ground drawn there before had none of them, fade in
// over this long (M_GroundRock and M_Foliage, dithered as the plants' far fade is) rather than appearing at once.
static TAutoConsoleVariable<float> CVarScatterFadeIn(TEXT("slonk.Scatter.FadeInSec"), 0.5f,
	TEXT("Seconds the rocks and plants new to the ground drawn fade in over as their chunk is first drawn (0.5, the default; 0 at once; 60 at most)"));

/** slonk.Scatter.FadeInSec as the sets and materials take it: a minute at most, well inside the half hour either way the
 *  materials' hour clock tells a fade's age within. */
static float ScatterFadeInSec() { return FMath::Clamp(CVarScatterFadeIn.GetValueOnGameThread(), 0.f, 60.f); }

static TAutoConsoleVariable<int32> CVarTerrainLogFlips(TEXT("slonk.Terrain.LogFlips"), 0,
	TEXT("Log, every two seconds, how many of a terrain's chunks were shown or hidden in that time (1): a view standing still should flip none"));

static TAutoConsoleVariable<int32> CVarTerrainSolidDiff(TEXT("slonk.Terrain.SolidDiff"), 1,
	TEXT("The rocks and trunks the crew's boots meet, kept up by difference (1, the default: only what came into reach or left it is added or removed) or made all anew at each change (0)"));

// How the chunks' builds are scheduled (docs/perf: each was measured against the one before by the terrain benchmark).
static TAutoConsoleVariable<int32> CVarTerrainBuilds(TEXT("slonk.Terrain.Builds"), 0,
	TEXT("Chunk builds in flight at once for every terrain: 0 (the default) each terrain's own MaxConcurrentBuilds, or by the machine's worker threads where that is 0; or that many; and slonk.Terrain.WaitSlots more"));
static TAutoConsoleVariable<int32> CVarTerrainBuildOrder(TEXT("slonk.Terrain.BuildOrder"), 1,
	TEXT("Which chunk builds go first: 1 (the default) the ground with nothing drawn yet, then by distance in the chunk's own size, what is behind the camera later; 0 the nearest first"));
static TAutoConsoleVariable<int32> CVarTerrainAllLevels(TEXT("slonk.Terrain.AllLevels"), 1,
	TEXT("1: every level of the ground about the view is asked for at once, so what is underfoot comes first (the default; under slonk.Terrain.BuildOrder 1); 0: a level only once the one over it has landed."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarTerrainFours(TEXT("slonk.Terrain.Fours"), 1,
	TEXT("1: a chunk's four children are built by the most urgent of them, as they are drawn only together (the default); 0: each by its own."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarTerrainWaitSlots(TEXT("slonk.Terrain.WaitSlots"), 4,
	TEXT("How many more chunk builds may be in flight, one for each that stands waiting for a tile of the land that another makes (0: none)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarTerrainBuildPriority(TEXT("slonk.Terrain.BuildPriority"), 1,
	TEXT("The chunk builds' task priority: 1 (the default) background, behind the frame's own work; 0 normal"));
static TAutoConsoleVariable<int32> CVarTerrainCoarseSlope(TEXT("slonk.Terrain.CoarseSlope"), 8,
	TEXT("Chunks whose cells are at least this many of the refinement's slope steps wide take their slope over their own cell (8, the default: on an Earth the 5 km chunks; 0: every level by the one step). Chunks built after a change take it."));
// The deep levels' structure taken on a coarser lattice and laid between (BuildChunk's structure stage): its points no more than
// this many metres apart (and never more than 5 m, a quarter of the slope's step); 0 takes it at every vertex.
static TAutoConsoleVariable<float> CVarTerrainStructureSpacing(TEXT("slonk.Terrain.StructureSpacing"), 5.f,
	TEXT("On the deep levels, the structure taken on a lattice no more than this many metres apart (5, the default, and the most) and laid between the vertices where it is smooth; 0 at every vertex. Chunks built after a change take it."));
static TAutoConsoleVariable<int32> CVarTerrainLookAhead(TEXT("slonk.Terrain.LookAhead"), 1,
	TEXT("Build the ground ahead of a ship in flight before it gets there (1, the default), or only what the view needs now (0)"));
// How the chunks are drawn.
// (Both measured against the dynamic path and the whole scene, 2026-12-06 (docs/perf/terrain-speed.md): neither drew faster.
// A chunk shown again is a new proxy, which the static path caches its draw commands for; and a chunk let out of the ray-
// traced scene is made anew. Kept to measure again.)
static TAutoConsoleVariable<int32> CVarTerrainStaticDraw(TEXT("slonk.Terrain.StaticDraw"), 0,
	TEXT("Draw the chunks on the engine's static path, their draw commands kept from frame to frame (1), or the dynamic path, made again every frame for every view (0, the default). Chunks built after a change take it."));
static TAutoConsoleVariable<float> CVarTerrainRayTraceKm(TEXT("slonk.Terrain.RayTraceKm"), 0.f,
	TEXT("Chunks with edges longer than this (km) are left out of the ray-traced scene (0, the default: none left out). Chunks built after a change take it."));
// The renderer's occlusion queries keep each primitive's last result by its id while it is hidden, and with no query of its
// own from the frame before, a primitive shown again is taken to be as occluded as it was where it was last drawn. A chunk
// hidden behind a hill when it was parked, or a pooled one last drawn on other ground, was culled for a frame or more and
// the sky showed through a hole in the land: 12 in a 30 s glide at 4.7 km/s, none with this switch (docs/perf/terrain-speed.md).
static TAutoConsoleVariable<int32> CVarTerrainFreshOcclusion(TEXT("slonk.Terrain.FreshOcclusion"), 1,
	TEXT("A chunk shown again is drawn as a new primitive is, its first frame never culled as occluded by where it was last drawn (1, the default), or keeps its old occlusion (0)"));

using namespace UE::Geometry;

namespace
{
	/** Period of the material's detail noise, cm (2^20). Chunk origins are handed to the shader modulo this, so the
	 *  float it adds to the vertex position never loses the metres; the scatter finds the scrub dots in the same space. */
	constexpr double NoisePeriodCm = SlonkScatter::NoisePeriodCm;

	/** A scatter set of either kind (UPlanetInstancesComponent, or the engine-instanced UScatterInstancesComponent). */
	void SetPiecesOn(UStaticMeshComponent* R, const TArray<FTransform>& Transforms, TConstArrayView<float> Custom)
	{
		if (UPlanetInstancesComponent* G = Cast<UPlanetInstancesComponent>(R)) { G->SetPieces(Transforms, Custom); }
		else if (UScatterInstancesComponent* I = Cast<UScatterInstancesComponent>(R)) { I->SetPieces(Transforms, Custom); }
	}
	void ClearPiecesOn(UStaticMeshComponent* R)
	{
		if (UPlanetInstancesComponent* G = Cast<UPlanetInstancesComponent>(R)) { G->ClearPieces(); }
		else if (UScatterInstancesComponent* I = Cast<UScatterInstancesComponent>(R)) { I->ClearPieces(); }
	}
	int32 PieceCount(const UStaticMeshComponent* R)
	{
		if (const UPlanetInstancesComponent* G = Cast<UPlanetInstancesComponent>(R)) { return G->GetInstanceCount(); }
		if (const UScatterInstancesComponent* I = Cast<UScatterInstancesComponent>(R)) { return I->GetInstanceCount(); }
		return 0;
	}

	/** Back to the pool: empty, hidden and attached to nothing, so the planet's turn no longer moves it each frame. */
	void PoolSet(UStaticMeshComponent* R, TArray<UStaticMeshComponent*>& Free)
	{
		ClearPiecesOn(R);
		R->SetVisibility(false);
		R->DetachFromComponent(FDetachmentTransformRules::KeepRelativeTransform);
		Free.Add(R);
	}

	/** A chunk build's stages, timed into FBuildResult::StageSec for the benchmark flights (and the trace, as
	 *  Slonk_Chunk_<stage>): the structure sampled on the grid (the land's fine tiles waited for in it), the slope
	 *  lattice, the refinement, the rocks and plants, the motes, the trees' cover, and the mesh (its normals, its
	 *  attributes, its triangles and its skirt). */
	namespace SlonkChunkStage
	{
		enum : int32 { Structure, Slope, Refine, Scatter, Motes, Cover, Mesh, Count };
		const TCHAR* const Names[Count] = { TEXT("Structure"), TEXT("Slope"), TEXT("Refine"), TEXT("Scatter"), TEXT("Motes"), TEXT("Cover"), TEXT("Mesh") };
	}
	struct FSlonkChunkStageTimer
	{
		explicit FSlonkChunkStageTimer(double& InSec) : Sec(InSec), Start(FPlatformTime::Seconds()) {}
		~FSlonkChunkStageTimer() { Sec += FPlatformTime::Seconds() - Start; }
		double& Sec;
		double Start;
	};
}

// The rest of the enclosing block is one stage of BuildChunk: its time into Out.StageSec and a trace scope of its name.
#define SLONK_CHUNK_STAGE(Stage) \
	TRACE_CPUPROFILER_EVENT_SCOPE(Slonk_Chunk_##Stage); \
	FSlonkChunkStageTimer ANONYMOUS_VARIABLE(SlonkStage)(Out.StageSec[SlonkChunkStage::Stage])

static TAutoConsoleVariable<int32> CVarSurfaceVariants(TEXT("slonk.Terrain.SurfaceVariants"), 1,
	TEXT("Use specialized materials on new terrain chunks. Set before configuring the planet."));

UPlanetTerrainComponent::UPlanetTerrainComponent()
{
	DryMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(SlonkSurface::Dry));
	WaterMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(SlonkSurface::Water));
	FarMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(SlonkSurface::Far));
	PrimaryComponentTick.bCanEverTick = false;
	SetMobility(EComponentMobility::Movable);
	SetUsingAbsoluteScale(true);
}

void UPlanetTerrainComponent::LogSurfaceCounts() const
{
	int32 Detailed = 0, Dry = 0, Water = 0, Far = 0;
	for (UDynamicMeshComponent* Chunk : Pool)
	{
		if (!Chunk || !Chunk->IsVisible()) { continue; }
		UMaterialInterface* Bound = Chunk->GetMaterial(0);
		if (Bound && Bound == DryMID) { ++Dry; }
		else if (Bound && Bound == WaterMID) { ++Water; }
		else if (Bound && Bound == FarMID) { ++Far; }
		else { ++Detailed; }
	}
	UE_LOG(LogTemp, Log, TEXT("Terrain surfaces: detailed=%d dry=%d water=%d far=%d"), Detailed, Dry, Water, Far);
}

void UPlanetTerrainComponent::BeginDestroy()
{
	for (FNode* N : InFlight)
	{
		if (N && N->Task.IsValid()) { N->Task.Wait(); }
	}
	InFlight.Reset();
	for (auto& Task : RetiringBuilds) { Task.Wait(); }
	RetiringBuilds.Reset();
	// Its flora's forms are no longer held; their meshes are let go when a world next sets its own.
	SlonkPlants::HoldForms(this, {}, false);
	Super::BeginDestroy();
}

UStaticMesh* UPlanetTerrainComponent::MeshOfSet(int32 Mesh) const
{
	// A landmark's, on a world that has its kind (no other world makes the mesh).
	if (SlonkScatter::IsLandmark(Mesh)) { return Scatter.Landmarks.Has(SlonkScatter::LandmarkOf(Mesh)) ? SlonkLandmarks::GetMesh(SlonkScatter::LandmarkOf(Mesh)) : nullptr; }
	if (!SlonkScatter::IsPlant(Mesh)) { return SlonkGroundRocks::GetMesh(Mesh); }
	const FFloraSpecies& Sp = Scatter.Flora.Species[FMath::Clamp(SlonkScatter::SlotOf(Mesh), 0, SlonkFlora::MaxSpecies - 1)];
	return Sp.bLive ? SlonkPlants::GetMesh(Sp.Form) : nullptr;
}

UMaterialInterface* UPlanetTerrainComponent::MaterialOfSet(int32 Mesh) const
{
	if (!SlonkScatter::IsPlant(Mesh)) { return RockMID; }
	const int32 Slot = SlonkScatter::SlotOf(Mesh);
	if (FloraMIDs.IsValidIndex(Slot) && FloraMIDs[Slot]) { return FloraMIDs[Slot]; }
	return FoliageMID;
}

void UPlanetTerrainComponent::MakeFloraMaterials()
{
	// Made once a flora: the sets drawn in them keep them through a terrain configured again.
	if (bFloraMaterialsMade) { return; }
	FloraMIDs.Reset();
	FloraMIDs.SetNum(SlonkFlora::MaxSpecies);
	// Made once the foliage material is (Configure), if the flora came first.
	if (!FoliageMID) { return; }
	bFloraMaterialsMade = true;
	UMaterialInterface* Parent = FoliageMID->Parent;
	float Probe = 0.f;
	bFloraMaterial = Parent && Parent->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Glow")), Probe);
	for (int32 Slot = 0; Slot < SlonkFlora::MaxSpecies; ++Slot)
	{
		const FFloraSpecies& Sp = Scatter.Flora.Species[Slot];
		if (!Sp.bLive || Sp.HasEarthLook()) { continue; }
		if (!bFloraMaterial)
		{
			// A foliage material built before the species' parameters draws a strange species as it draws a leaf: its
			// shape and its tint are its own, its skin and its glow are not.
			static bool bWarned = false;
			if (!bWarned)
			{
				bWarned = true;
				UE_LOG(LogTemp, Warning, TEXT("Flora: M_Foliage has no species parameters (its Glow parameter; tools/planet_materials/foliage_material.py builds it): strange plants are drawn as leaves, without their glow, until it is built again"));
			}
			continue;
		}
		const SlonkFlora::FFloraLook Look = SlonkFlora::LookOf(Sp);
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Parent, this);
		M->SetVectorParameterValue(TEXT("StemColor"), Look.Stem);
		M->SetScalarParameterValue(TEXT("Gloss"), Look.Gloss);
		M->SetScalarParameterValue(TEXT("Translucence"), Look.Translucence);
		M->SetVectorParameterValue(TEXT("GlowColor"), Look.GlowColor);
		M->SetScalarParameterValue(TEXT("Glow"), Look.Glow);
		M->SetVectorParameterValue(TEXT("GlowForm"), Look.GlowForm);
		M->SetScalarParameterValue(TEXT("GlowBody"), Look.GlowForm.A);
		// And what the shared one is kept given: the snow's colour, and where the sun stands, by which a plant tells
		// its night.
		M->SetVectorParameterValue(TEXT("IceColor"), Scatter.Palette.Ice);
		M->SetVectorParameterValue(TEXT("SunDirection"), FaunaSunDirection);
		// And the fade in as slonk.Scatter.FadeInSec has it now (UpdateView passes on only a change to it).
		M->SetScalarParameterValue(TEXT("FadeInSec"), ScatterFadeInSec());
		FloraMIDs[Slot] = M;
	}
}

void UPlanetTerrainComponent::SetFlora(const FFloraProfile& InFlora)
{
	const bool bSame = Scatter.Flora.SameSpecies(InFlora);
	// A pigment reaches the plants through the palette their chunks are built with: another one builds them again.
	const bool bSamePigment = Scatter.Flora.Vivid == InFlora.Vivid && Scatter.Flora.Pigment == InFlora.Pigment;
	const FScatterSettings Before = BuildScatterSettings();
	Scatter.Flora = InFlora;
	if (bSame && bSamePigment) { return; }
	if (bSame)
	{
		if (bConfigured) { RebuildChunksUpTo(SlonkScatter::MaxChunkEdgeCm(Before, SlonkScatter::FaceEdgeCm(Params.RadiusCm))); }
		return;
	}
	TArray<FFloraForm> Forms;
	for (const FFloraSpecies& Sp : Scatter.Flora.Species) { if (Sp.bLive) { Forms.Add(Sp.Form); } }
	bFloraMaterialsMade = false;
	MakeFloraMaterials();
	// Every plant set made so far, in use or pooled, takes its slot's species' mesh and material as they are now.
	auto Dress = [this](UStaticMeshComponent* R, int32 K)
	{
		if (!R) { return; }
		UStaticMesh* Wanted = MeshOfSet(K);
		if (R->GetStaticMesh() != Wanted) { R->SetStaticMesh(Wanted); }
		if (UMaterialInterface* Mat = MaterialOfSet(K)) { R->SetMaterial(0, Mat); }
	};
	TFunction<void(FNode&)> Walk = [&](FNode& N)
	{
		for (int32 K = SlonkScatter::FirstPlant; K < SlonkScatter::FirstLandmark; ++K) { Dress(N.Sets[K], K); }
		for (const TUniquePtr<FNode>& C : N.Children) { if (C) { Walk(*C); } }
	};
	for (const TUniquePtr<FNode>& Root : Roots) { if (Root) { Walk(*Root); } }
	for (int32 K = SlonkScatter::FirstPlant; K < SlonkScatter::FirstLandmark; ++K) { for (UStaticMeshComponent* R : FreeSets[K]) { Dress(R, K); } }
	// The forms held from now, those before them let go once nothing above draws them; the trunks' collision made again
	// of the new meshes when next wanted.
	SlonkPlants::HoldForms(this, Forms);
	for (UScatterInstancesComponent* C : SolidSets) { if (C) { C->DestroyComponent(); } }
	SolidSets.Reset();
	ClearSolidRocks();
	if (bConfigured)
	{
		// The chunks that carried plants or will: a giant's are coarser than a tree's.
		const double FaceEdge = SlonkScatter::FaceEdgeCm(Params.RadiusCm);
		RebuildChunksUpTo(FMath::Max(SlonkScatter::MaxChunkEdgeCm(Before, FaceEdge), SlonkScatter::MaxChunkEdgeCm(BuildScatterSettings(), FaceEdge)));
		UE_LOG(LogTemp, Log, TEXT("PlanetTerrain: flora set (%d species), the chunks carrying plants built again"), Scatter.Flora.Num());
	}
}

void UPlanetTerrainComponent::SetLandmarks(const FLandmarkProfile& InLandmarks)
{
	if (Scatter.Landmarks == InLandmarks) { return; }
	const FScatterSettings Before = BuildScatterSettings();
	Scatter.Landmarks = InLandmarks;
	// The sets made so far, in use or pooled, take their kinds' meshes as the world has them now, and the collision
	// copies are made again of them when next wanted.
	auto Dress = [this](UStaticMeshComponent* R, int32 K)
	{
		if (!R) { return; }
		UStaticMesh* Wanted = MeshOfSet(K);
		if (R->GetStaticMesh() != Wanted) { R->SetStaticMesh(Wanted); }
	};
	TFunction<void(FNode&)> Walk = [&](FNode& N)
	{
		for (int32 K = SlonkScatter::FirstLandmark; K < SlonkScatter::NumMeshes; ++K) { Dress(N.Sets[K], K); }
		for (const TUniquePtr<FNode>& C : N.Children) { if (C) { Walk(*C); } }
	};
	for (const TUniquePtr<FNode>& Root : Roots) { if (Root) { Walk(*Root); } }
	for (int32 K = SlonkScatter::FirstLandmark; K < SlonkScatter::NumMeshes; ++K) { for (UStaticMeshComponent* R : FreeSets[K]) { Dress(R, K); } }
	for (UScatterInstancesComponent* C : SolidSets) { if (C) { C->DestroyComponent(); } }
	SolidSets.Reset();
	ClearSolidRocks();
	if (bConfigured)
	{
		const double FaceEdge = SlonkScatter::FaceEdgeCm(Params.RadiusCm);
		RebuildChunksUpTo(FMath::Max(SlonkScatter::MaxChunkEdgeCm(Before, FaceEdge), SlonkScatter::MaxChunkEdgeCm(BuildScatterSettings(), FaceEdge)));
		UE_LOG(LogTemp, Log, TEXT("PlanetTerrain: %s, the chunks carrying any built again"), *SlonkLandmarks::Describe(Scatter.Landmarks));
	}
}

bool UPlanetTerrainComponent::FindLandmark(ELandmark Kind, const FVector& FromDir, SlonkScatter::FLandmarkStand& Out) const
{
	if (!Scatter.Landmarks.Any() || (Kind != ELandmark::Count && !Scatter.Landmarks.Has(Kind))) { return false; }
	const FScatterSettings Sc = BuildScatterSettings();
	// Nearer rings first: most are found within a few sites' spacing, and the widest ring reads the field at a
	// hundred thousand cells' sites.
	TArray<SlonkScatter::FLandmarkStand> Found;
	bool bAny = false;
	for (const double ReachCm : { 2.0e6, 6.0e6, 1.6e7, 4.0e7 })
	{
		{
			// (Wide of the view: none of the land's fine tiles read or asked for, or it asked for them by the thousand.)
			SlonkLand::FNoDetailTiles NoTiles;
			SlonkScatter::LandmarksNear(Params, Sc, Kind, FromDir, ReachCm, Found);
		}
		if (Found.Num() > 0)
		{
			// The first of its site (the tallest stone of a row, the middle of a cluster), if the nearest is another of it.
			auto FirstOf = [](const TArray<SlonkScatter::FLandmarkStand>& In, const SlonkScatter::FLandmarkStand& Site)
			{
				for (const SlonkScatter::FLandmarkStand& St : In) { if (St.Member == 0 && St.Kind == Site.Kind && St.Face == Site.Face && St.GX == Site.GX && St.GY == Site.GY) { return St; } }
				return Site;
			};
			if (!bAny) { Out = FirstOf(Found, Found[0]); bAny = true; }
			if (!Params.Detail.IsValid()) { return true; }
			// (The nearest of them that stands on the land as it is drawn, eight sites asked at the most; else the nearest.)
			SlonkLand::FDrawnDetailTiles Drawn;
			TArray<SlonkScatter::FLandmarkStand> There;
			TArray<FIntVector4> Asked;
			for (const SlonkScatter::FLandmarkStand& St : Found)
			{
				const FIntVector4 Site((int32)St.Kind, St.Face, (int32)St.GX, (int32)St.GY);
				if (Asked.Contains(Site)) { continue; }
				if (Asked.Num() >= 8) { return true; }
				Asked.Add(Site);
				SlonkScatter::LandmarksNear(Params, Sc, St.Kind, St.Up, 1.0e5, There);
				for (const SlonkScatter::FLandmarkStand& T : There)
				{
					if (T.Kind == St.Kind && T.Face == St.Face && T.GX == St.GX && T.GY == St.GY) { Out = FirstOf(There, T); return true; }
				}
			}
		}
	}
	return bAny;
}

void UPlanetTerrainComponent::DescribeFlora(TArray<FString>& OutLines) const
{
	for (int32 Slot = 0; Slot < SlonkFlora::MaxSpecies; ++Slot)
	{
		const FFloraSpecies& Sp = Scatter.Flora.Species[Slot];
		if (!Sp.bLive) { continue; }
		const int32 K = SlonkScatter::FloraMesh(Slot);
		const bool bOwn = FloraMIDs.IsValidIndex(Slot) && FloraMIDs[Slot];
		OutLines.Add(FString::Printf(TEXT("slot %d (%s, %s): %d showing in %d sets, drawn in %s"), Slot, SlonkFlora::ClassName(SlonkFlora::ClassOf(Slot)), SlonkFlora::PlanName(Sp.Form.Plan),
			VisibleByMesh[K], VisibleSetsByMesh[K], bOwn ? TEXT("a material of its own") : (Sp.HasEarthLook() ? TEXT("the foliage material") : TEXT("the foliage material (it has no species parameters yet)"))));
	}
}

bool UPlanetTerrainComponent::FindPlant(int32 Slot, const FVector& FromDir, double MaxCm, FVector& OutLocalCm, double& OutHeightCm) const
{
	if (!bConfigured || Slot < 0 || Slot >= SlonkFlora::MaxSpecies || !Scatter.Flora.Species[Slot].bLive) { return false; }
	// The coarsest chunks carrying all of the slot's class, round the direction asked, ring by ring.
	const EFloraClass Class = SlonkFlora::ClassOf(Slot);
	const double ClassEdge = Class == EFloraClass::Giant ? SlonkScatter::GiantMaxEdgeCm : (Class == EFloraClass::Tree ? 31000.0 : (Class == EFloraClass::Shrub ? 8000.0 : 1700.0));
	const double FaceEdge = SlonkScatter::FaceEdgeCm(Params.RadiusCm);
	const int32 Depth = FMath::Clamp(FMath::CeilToInt32(FMath::Log2(FaceEdge / ClassEdge)), 0, 24);
	const FVector From = FromDir.GetSafeNormal();
	int32 Face = 0; int64 X = 0, Y = 0;
	if (!ChunkAt(From, Depth, Face, X, Y)) { return false; }
	const int64 Cells = (int64)1 << Depth;
	const double EdgeCm = FaceEdge / (double)Cells;
	const int32 Rings = FMath::Clamp(FMath::CeilToInt32(MaxCm / FMath::Max(EdgeCm, 1.0)), 0, 4);
	const FScatterSettings Sc = BuildScatterSettings();
	const int32 K = SlonkScatter::FloraMesh(Slot);
	double Best = MaxCm;
	bool bFound = false;
	for (int32 Ring = 0; Ring <= Rings && !bFound; ++Ring)
	{
		for (int32 Dy = -Ring; Dy <= Ring; ++Dy)
		for (int32 Dx = -Ring; Dx <= Ring; ++Dx)
		{
			if (FMath::Max(FMath::Abs(Dx), FMath::Abs(Dy)) != Ring) { continue; }
			const int64 Cx = X + Dx, Cy = Y + Dy;
			if (Cx < 0 || Cy < 0 || Cx >= Cells || Cy >= Cells) { continue; }
			TArray<FTransform> Xf[SlonkScatter::NumMeshes];
			TArray<double> Drawn[SlonkScatter::NumMeshes];
			BuildChunkScatterForTest(Params, Sc, Face, Depth, Cx, Cy, 64, Xf, Drawn);
			for (const FTransform& T : Xf[K])
			{
				const double Away = FMath::Acos(FMath::Clamp(FVector::DotProduct(From, T.GetLocation().GetSafeNormal()), -1.0, 1.0)) * Params.RadiusCm;
				if (Away >= Best) { continue; }
				Best = Away;
				OutLocalCm = T.GetLocation();
				OutHeightCm = T.GetScale3D().Z * SlonkPlants::UnitCm;
				bFound = true;
			}
		}
	}
	return bFound;
}

void UPlanetTerrainComponent::Configure(const FPlanetTerrainParams& InParams, UMaterialInterface* InMaterial, bool bKeepSurface)
{
	// (Every chunk is built again after this: the benchmark flights count it, and the log says why it came.)
	if (bConfigured)
	{
		UE_LOG(LogTemp, Log, TEXT("PlanetTerrain %s: configured again, every chunk to build anew (land model %s, fine tiles %s)"), *GetNameSafe(GetOwner()),
			InParams.Land.IsValid() ? TEXT("on") : TEXT("off"), InParams.Detail.IsValid() ? TEXT("on") : TEXT("off"));
		// (The first configuring rebuilds nothing: only these count.)
		SlonkPerf::Sample(TEXT("Terrain.Resets"), 1.0);
	}
	ResetTree(bKeepSurface && bTerrainVisible);
	Params = InParams;
	Material = InMaterial;
	Scatter.MaxFarLevels = FMath::Clamp(CVarScatterFarLevels.GetValueOnGameThread(), 0, 8);
	MID = nullptr;
	DryMID = nullptr;
	WaterMID = nullptr;
	FarMID = nullptr;
	if (Material && Material->GetPathName() == SlonkSurface::Full && CVarSurfaceVariants.GetValueOnGameThread())
	{
		auto Variant = [this](const TSoftObjectPtr<UMaterialInterface>& Ref) -> UMaterialInstanceDynamic*
		{
			UMaterialInterface* Parent = Ref.LoadSynchronous();
			return Parent ? UMaterialInstanceDynamic::Create(Parent, this) : nullptr;
		};
		DryMID = Variant(DryMaterial);
		WaterMID = Variant(WaterMaterial);
		FarMID = Variant(FarMaterial);
	}
	if (Material)
	{
		MID = UMaterialInstanceDynamic::Create(Material, this);
		SetScalarParameter(TEXT("PlanetRadiusCm"), (float)Params.RadiusCm);
		SetScalarParameter(TEXT("ReliefCm"), (float)Params.ReliefCm);
		SetScalarParameter(TEXT("OceanDepthCm"), (float)Params.OceanDepthCm);
		SetScalarParameter(TEXT("NoisePeriodCm"), (float)NoisePeriodCm);
		SetVectorParameter(TEXT("GroundRegime"), SlonkSurface::Regime(Params));
		SetScalarParameter(TEXT("Beds"), (float)SlonkTerrain::BedsOf(Params));
		// Locked seas freeze solid. Rotating water worlds retain open
		// channels between floes, with reduced swell in the pack.
		SetScalarParameter(TEXT("SeaIce"), Params.Climate == EClimateModel::Locked ? 1.f : SlonkIce::OpenPack(Params) ? 0.5f : 0.f);
		ApplyScatterToMaterial();
	}
	for (UDynamicMeshComponent* C : Pool)
	{
		if (C && MID && !C->IsVisible()) { C->SetMaterial(0, MID); }
	}
	if (!RockMID)
	{
		// The rock material reads the tint, size and bed from each instance; without it the asteroids' will do.
		UMaterialInterface* RockMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Slonk/Materials/M_GroundRock.M_GroundRock"), nullptr, LOAD_Quiet | LOAD_NoWarn);
		if (!RockMat) { RockMat = SlonkMaterials::LoadOrFallback(TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_Asteroid.M_Asteroid"))), TEXT("GroundRock"), true); }
		if (RockMat) { RockMID = UMaterialInstanceDynamic::Create(RockMat, this); }
	}
	if (!FoliageMID)
	{
		// The foliage material masks the leaf cards, sways in the wind and tints from each instance.
		UMaterialInterface* PlantMat = SlonkMaterials::LoadOrFallback(TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_Foliage.M_Foliage"))), TEXT("Foliage"), true);
		if (PlantMat) { FoliageMID = UMaterialInstanceDynamic::Create(PlantMat, this); }
	}
	// And its strange species' own instances of it, if its flora came before the material did.
	MakeFloraMaterials();
	EnsureFaunaMaterial();
	if (CVarScatterGPUInstances.GetValueOnGameThread() != 0) { EnsureWriterAnchor(); }
	MakeRoots();
	bConfigured = true;
	UE_LOG(LogTemp, Log, TEXT("PlanetTerrain: configured %s R %.0f km relief %.1f km sea %.2f"), GetOwner() ? *GetOwner()->GetName() : TEXT("?"), Params.RadiusCm / 1e5, Params.ReliefCm / 1e5, Params.SeaLevel);
}

void UPlanetTerrainComponent::MakeRoots()
{
	for (int32 F = 0; F < 6; ++F)
	{
		Roots[F] = MakeUnique<FNode>();
		Roots[F]->Face = F;
		ChunkFrame(F, 0, 0, 0, Roots[F]->Centre, Roots[F]->EdgeCm);
		Roots[F]->Origin = Roots[F]->Centre * Params.RadiusCm;
	}
}

void UPlanetTerrainComponent::SetScatterOptions(bool bEnabled, float Density, bool bCities, float Life, const FCivilization& People)
{
	Density = FMath::Max(Density, 0.f);
	Life = FMath::Clamp(Life, 0.f, 1.f);
	// Their towns are where the scatter keeps out: a different people (another age, a liking for cliffs) moves them.
	const FCivilization& Was = Scatter.People;
	const bool bSamePeople = Was.bInhabited == People.bInhabited && Was.bGlassed == People.bGlassed && Was.Age == People.Age && Was.Organic == People.Organic && Was.CliffAffinity == People.CliffAffinity
		&& Was.Density == People.Density && Was.WetMin == People.WetMin;
	if (Scatter.bEnabled == bEnabled && FMath::IsNearlyEqual(Scatter.Density, Density) && Scatter.bCities == bCities && FMath::IsNearlyEqual(Scatter.Life, Life) && bSamePeople) { return; }
	const bool bTownsMoved = Scatter.bCities != bCities || !bSamePeople;
	Scatter.bEnabled = bEnabled;
	Scatter.Density = Density;
	Scatter.bCities = bCities;
	Scatter.Life = Life;
	Scatter.People = People;
	ApplyScatterToMaterial();
	// (The towns' own ground is kept clear of the forest's colour on chunks coarser than any that carries a tree.)
	if (bConfigured) { RebuildScatterChunks(Scatter.MaxFarLevels, bTownsMoved ? SlonkScatter::TownGroundMaxEdgeCm : 0.0); }
}

void UPlanetTerrainComponent::ApplyScatterToMaterial()
{
	if (!MID) { return; }
	// The ground's forest colour follows the trees with no chunk built again: the vertices carry the forest's density
	// alone (SlonkScatter::TreeCover), the material scales it by the world's life and the density setting.
	SetScalarParameter(TEXT("TreeLife"), Scatter.bEnabled ? Scatter.Life * Scatter.Density : 0.f);
	// Its clearings round the settlements where the scatter thins its trees for them, and nowhere else.
	SetScalarParameter(TEXT("Clearings"), Scatter.bCities ? 1.f : 0.f);
}

FScatterSettings UPlanetTerrainComponent::BuildScatterSettings() const
{
	FScatterSettings Sc = Scatter;
	Sc.bPatchyCover = true;
	// A chunk of edge E splits with the view SplitFactor x E beyond its near side, so the finer chunks that carry a
	// plant arrive with it at least about 2 x SplitFactor x E away: it is faded out a little before that.
	Sc.FadeEdges = FMath::Max(2.0 * SplitFactor - 0.2, 1.0);
	return Sc;
}

double UPlanetTerrainComponent::GetTreeReachCm(int32* OutFarLevels) const
{
	const double FaceEdge = SlonkScatter::FaceEdgeCm(Params.RadiusCm);
	const FScatterSettings Sc = BuildScatterSettings();
	if (OutFarLevels) { *OutFarLevels = SlonkScatter::TreeFarLevels(Sc, FaceEdge); }
	return SlonkScatter::TreeReachCm(Sc, FaceEdge);
}

void UPlanetTerrainComponent::SetScatterFarLevels(int32 Levels)
{
	Levels = FMath::Clamp(Levels, 0, 8);
	if (Scatter.MaxFarLevels == Levels) { return; }
	const int32 Was = Scatter.MaxFarLevels;
	Scatter.MaxFarLevels = Levels;
	if (bConfigured) { RebuildScatterChunks(Was); }
}

void UPlanetTerrainComponent::RebuildScatterChunks(int32 FarLevelsBefore, double AtLeastCm)
{
	// Only the chunks that carried scatter or will: at no more than the far levels in use before or after (the largest
	// edge carrying any only grows with them), the coarser ones carry none; the motes' too, whose far level follows the
	// same setting; and up to AtLeastCm, whatever they carry.
	FScatterSettings Wider = BuildScatterSettings();
	Wider.MaxFarLevels = FMath::Max(FarLevelsBefore, Scatter.MaxFarLevels);
	RebuildChunksUpTo(FMath::Max3(SlonkScatter::MaxChunkEdgeCm(Wider, SlonkScatter::FaceEdgeCm(Params.RadiusCm)), SlonkScatter::MoteMaxChunkEdgeCm(Wider, MoteBuildSettings()), AtLeastCm));
}

void UPlanetTerrainComponent::RebuildChunksUpTo(double MaxEdge)
{
	// The scatter (and the motes) are built with the chunks, so the chunks fine enough to carry any go round again. The
	// builds in flight land first; then those chunks let their meshes go, and the coarser chunk above each shows until its
	// children are rebuilt (Select keeps a parent on screen while they cook), so the ground never opens. Measured as their
	// build measured them. With no edge to rebuild up to nothing carries what changed, and the builds in flight are left be.
	if (MaxEdge <= 0.0) { return; }
	UE_LOG(LogTemp, Log, TEXT("PlanetTerrain %s: the chunks with edges to %.0f m to build again"), *GetNameSafe(GetOwner()), MaxEdge / 100.0);
	SlonkPerf::Sample(TEXT("Terrain.Rebuilds"), 1.0);
	for (FNode* N : InFlight) { if (N && N->Task.IsValid()) { N->Task.Wait(); } }
	for (FNode* N : InFlight) { if (N) { ApplyResult(*N); } }
	InFlight.Reset();
	Requests.Reset();
	TFunction<void(FNode&)> Walk = [&](FNode& N)
	{
		// With the same give the builds' gates have, so no chunk built carrying motes is passed over.
		if (N.Mesh && N.BuiltEdgeCm <= MaxEdge * 1.0001) { ReleaseMesh(N); }
		for (const TUniquePtr<FNode>& C : N.Children) { if (C) { Walk(*C); } }
	};
	for (const TUniquePtr<FNode>& Root : Roots) { if (Root) { Walk(*Root); } }
	ClearSolidRocks();
}

void UPlanetTerrainComponent::SetMoteOptions(const SlonkScatter::FMoteSettings& InMotes)
{
	// The motes as the chunks were built with them, and as they will be: with no material to draw them in there are none
	// (MoteBuildSettings), so a material that would not load builds nothing again frame after frame.
	const SlonkScatter::FMoteSettings Before = MoteBuildSettings();
	Motes = InMotes;
	// slonk.Fauna.Debug may have changed what draws them.
	if (bConfigured) { EnsureFaunaMaterial(); }
	if (FaunaMID && bMoteMaterial && FaunaGlow != Motes.Glow)
	{
		FaunaGlow = Motes.Glow;
		FaunaMID->SetVectorParameterValue(TEXT("GlowColor"), FaunaGlow);
	}
	const SlonkScatter::FMoteSettings After = MoteBuildSettings();
	if (!bConfigured || Before.SamePlacement(After)) { return; }
	// The chunks that carried motes or will, and none coarser (none at all, and no wait on the builds in flight, when
	// neither places any).
	const FScatterSettings Sc = BuildScatterSettings();
	RebuildChunksUpTo(FMath::Max(SlonkScatter::MoteMaxChunkEdgeCm(Sc, Before), SlonkScatter::MoteMaxChunkEdgeCm(Sc, After)));
	UE_LOG(LogTemp, Log, TEXT("PlanetTerrain: motes %s (life %.2f, density %.2f), the chunks carrying them built again"), After.bEnabled ? TEXT("on") : TEXT("off"), After.Life, After.Density);
}

SlonkScatter::FMoteSettings UPlanetTerrainComponent::MoteBuildSettings() const
{
	SlonkScatter::FMoteSettings M = Motes;
	M.bEnabled = M.bEnabled && FaunaMID != nullptr && (bMoteMaterial || FaunaMIDDebug > 0);
	return M;
}

void UPlanetTerrainComponent::EnsureFaunaMaterial()
{
	// Made once for each slonk.Fauna.Debug, whether or not its material loads: one that will not is not tried again until
	// the setting changes, but for an M_Fauna without its mote branch, looked at again every few seconds in case it has
	// been built again since (which builds the chunks again only once it has the branch).
	const int32 Debug = SlonkFauna::DebugSetting();
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (FaunaMIDDebug == Debug && (bMoteMaterial || Debug > 0 || Now - FaunaProbedAt < 5.0)) { return; }
	if (FaunaMIDDebug == Debug && Debug == 0)
	{
		UMaterialInterface* Again = LoadObject<UMaterialInterface>(nullptr, SlonkFauna::MaterialPath, nullptr, LOAD_Quiet | LOAD_NoWarn);
		float Probe = 0.f;
		FaunaProbedAt = Now;
		if (!Again || !Again->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Motes")), Probe)) { return; }
	}
	FaunaMIDDebug = Debug;
	FaunaProbedAt = Now;
	FaunaMID = nullptr;
	bMoteMaterial = false;
	FaunaGlow = FLinearColor::Black;
	FaunaPxPerRad = -1.f;
	// M_Fauna draws the motes in its mote branch, which its Motes parameter switches on: one built before the branch has
	// no such parameter, and draws none. slonk.Fauna.Debug draws them in the engine's basic material instead, plain
	// cards where they stand.
	UMaterialInterface* Mat = Debug > 0 ? nullptr : LoadObject<UMaterialInterface>(nullptr, SlonkFauna::MaterialPath, nullptr, LOAD_Quiet | LOAD_NoWarn);
	float Probe = 0.f;
	bMoteMaterial = Mat && Mat->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Motes")), Probe);
	if (!bMoteMaterial)
	{
		Mat = Debug > 0 ? LoadObject<UMaterialInterface>(nullptr, SlonkMaterials::FallbackLitPath) : nullptr;
		static bool bWarned = false;
		if (!Mat && Debug > 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("Motes: the basic material (%s) did not load: no motes under slonk.Fauna.Debug %d"), SlonkMaterials::FallbackLitPath, Debug);
		}
		else if (!Mat && !bWarned)
		{
			bWarned = true;
			UE_LOG(LogTemp, Warning, TEXT("Motes: %s has no mote branch (its Motes parameter; tools/planet_materials/fauna_material.py builds it): no pollen, gnats or fireflies until it is built again"), SlonkFauna::MaterialPath);
		}
	}
	if (Mat)
	{
		FaunaMID = UMaterialInstanceDynamic::Create(Mat, this);
		if (bMoteMaterial)
		{
			FaunaMID->SetScalarParameterValue(TEXT("Motes"), 1.f);
			FaunaMID->SetVectorParameterValue(TEXT("SunDirection"), FaunaSunDirection);
			FaunaGlow = Motes.Glow;
			FaunaMID->SetVectorParameterValue(TEXT("GlowColor"), FaunaGlow);
		}
	}
	// The sets showing take it at once. Whether there are any motes may change with it (none without a material, nor in
	// M_Fauna without its branch): SetMoteOptions builds again the chunks that carried them or will.
	for (UStaticMeshComponent* R : MoteSetPool) { if (R) { R->SetMaterial(0, FaunaMID); } }
}

FString UPlanetTerrainComponent::DescribeMotes() const
{
	const SlonkScatter::FMoteSettings M = MoteBuildSettings();
	const TCHAR* Drawn = bMoteMaterial ? TEXT("M_Fauna's mote branch") : (FaunaMID ? TEXT("the basic material (slonk.Fauna.Debug)")
		: (FaunaMIDDebug > 0 ? TEXT("nothing: the basic material did not load") : TEXT("nothing: M_Fauna has no mote branch yet")));
	return FString::Printf(TEXT("%d mote clouds on the chunks showing (%s, in %s)"), VisibleMotes, M.bEnabled ? TEXT("on") : TEXT("off"), Drawn);
}

void UPlanetTerrainComponent::PinSolidRocks(const FVector& WorldPos, double Seconds)
{
	SolidPinLocal = GetComponentTransform().InverseTransformPositionNoScale(WorldPos);
	SolidPinUntil = (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0) + Seconds;
	// Now, not at the next view update: bodies need a frame in the physics scene before a trace finds them.
	SolidSignature = 0;
	UpdateSolidRocks();
	UE_LOG(LogTemp, Log, TEXT("Rocks: %d made solid round a transporter's destination for %.0f s"), SolidRocks, Seconds);
}

void UPlanetTerrainComponent::SetScalarParameter(FName Name, float Value)
{
	for (UMaterialInstanceDynamic* Instance : { MID.Get(), DryMID.Get(), WaterMID.Get(), FarMID.Get() })
	{
		if (Instance) { Instance->SetScalarParameterValue(Name, Value); }
	}
}

void UPlanetTerrainComponent::SetVectorParameter(FName Name, const FLinearColor& Value)
{
	for (UMaterialInstanceDynamic* Instance : { MID.Get(), DryMID.Get(), WaterMID.Get(), FarMID.Get() })
	{
		if (Instance) { Instance->SetVectorParameterValue(Name, Value); }
	}
	// The rocks and plants are tinted from the same palette when their chunk is built, and wear the same snow.
	if (Name == TEXT("MountainColor")) { Scatter.Palette.Mountain = Value; }
	else if (Name == TEXT("LandColor")) { Scatter.Palette.Land = Value; }
	else if (Name == TEXT("LandColor2")) { Scatter.Palette.Land2 = Value; }
	else if (Name == TEXT("IceColor"))
	{
		Scatter.Palette.Ice = Value;
		if (RockMID) { RockMID->SetVectorParameterValue(Name, Value); }
		if (FoliageMID) { FoliageMID->SetVectorParameterValue(Name, Value); }
		for (UMaterialInstanceDynamic* M : FloraMIDs) { if (M) { M->SetVectorParameterValue(Name, Value); } }
	}
	// The motes tell day from night by it: the pollen by day, the fireflies at dusk and through the night.
	else if (Name == TEXT("SunDirection") && FaunaSunDirection != Value)
	{
		FaunaSunDirection = Value;
		if (FaunaMID && bMoteMaterial) { FaunaMID->SetVectorParameterValue(Name, Value); }
		// And the strange plants their night by it, which is when they glow.
		for (UMaterialInstanceDynamic* M : FloraMIDs) { if (M) { M->SetVectorParameterValue(Name, Value); } }
	}
}

void UPlanetTerrainComponent::SetLiquids(const TSharedPtr<const FLandLiquids, ESPMode::ThreadSafe>& InLiquids, UTexture2D* Map)
{
	Liquids = Map ? InLiquids : nullptr;
	if (!MID) { return; }
	// (None: the material's own stand-in, so the last world's texture is not held on to.)
	UTexture* Shown = Map;
	if (!Liquids.IsValid() && (!MID->Parent || !MID->Parent->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("LiquidMap")), Shown))) { Shown = nullptr; }
	for (UMaterialInstanceDynamic* Instance : { MID.Get(), DryMID.Get(), WaterMID.Get(), FarMID.Get() })
	{
		if (Instance && Shown) { Instance->SetTextureParameterValue(TEXT("LiquidMap"), Shown); }
	}
	SetScalarParameter(TEXT("LiquidN"), Liquids.IsValid() ? (float)Liquids->N : 0.f);
}

void UPlanetTerrainComponent::SetTowns(UTexture2D* Map, float NearCm)
{
	if (!MID) { return; }
	for (UMaterialInstanceDynamic* Instance : { MID.Get(), DryMID.Get(), WaterMID.Get(), FarMID.Get() })
	{
		if (Instance && Map) { Instance->SetTextureParameterValue(TEXT("TownMap"), Map); }
	}
	SetScalarParameter(TEXT("TownsNear"), Map ? NearCm : 0.f);
}

void UPlanetTerrainComponent::ReleasePreviousSurface()
{
	for (const FRetainedChunk& Chunk : PreviousSurface)
	{
		Chunk.Mesh->SetVisibility(false);
		FreeMeshes.Add(Chunk.Mesh);
	}
	PreviousSurface.Reset();
}

void UPlanetTerrainComponent::ResetTree(bool bKeepSurface)
{
	// A pending replacement has no visible chunks of its own to retain on a second reset.
	if (!bKeepSurface) { ReleasePreviousSurface(); }
	// Workers own their inputs and outputs. Count unfinished work against this world's
	// budget without keeping old nodes alive or waiting for a swap on the game thread.
	for (FNode* N : InFlight)
	{
		if (N->Task.IsValid() && !N->Task.IsCompleted()) { RetiringBuilds.Add(MoveTemp(N->Task)); }
	}
	InFlight.Reset();
	Requests.Reset();
	for (int32 F = 0; F < 6; ++F)
	{
		if (Roots[F]) { ReleaseSubtree(*Roots[F], bKeepSurface); Roots[F].Reset(); }
	}
	ClearSolidRocks();
	VisibleChunks = BuiltChunks = PendingBuilds = DeepestVisible = ParkedChunks = VisibleRocks = VisiblePlants = 0;
}

void UPlanetTerrainComponent::ReleaseSubtree(FNode& N, bool bKeepSurface)
{
	for (int32 i = 0; i < 4; ++i)
	{
		if (N.Children[i]) { ReleaseSubtree(*N.Children[i], bKeepSurface); N.Children[i].Reset(); }
	}
	if (bKeepSurface && N.Mesh && N.Mesh->IsVisible())
	{
		PreviousSurface.Add(FRetainedChunk{N.Mesh, N.Face, N.Depth, N.HeightSteps, N.X, N.Y, MoveTemp(N.Heights)});
		N.Mesh = nullptr;
	}
	ReleaseMesh(N);
	N.bBuilding = false;
	N.Task = UE::Tasks::TTask<void>();
}

void UPlanetTerrainComponent::ReleaseMesh(FNode& N)
{
	ReleaseScatter(N);
	if (N.Mesh)
	{
		N.Mesh->SetVisibility(false);
		FreeMeshes.Add(N.Mesh);
		N.Mesh = nullptr;
		--BuiltChunks;
	}
	N.bReady = false;
	N.Result.Reset();
	N.Heights.Empty();
	N.HeightSteps = 0;
}

/** Hides the subtree under N. The chunks stay built and parked: flying back over them costs nothing, and
 *  EvictParked lets the oldest go once more than ParkedBudget are parked. */
void UPlanetTerrainComponent::FreeSubtree(FNode& N)
{
	for (int32 i = 0; i < 4; ++i)
	{
		if (!N.Children[i]) { continue; }
		FNode& C = *N.Children[i];
		FreeSubtree(C);
		if (C.Mesh && C.Mesh->IsVisible()) { SetChunkVisible(C, false); }
	}
}

void UPlanetTerrainComponent::EvictParked()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Slonk_TerrainEvictParked);
	// Gather the hidden, finished chunks nobody asked for this update, oldest first.
	struct FParked { uint32 Wanted; FNode* Node; };
	TArray<FParked> Parked;
	TFunction<void(FNode&)> Gather = [&](FNode& N)
	{
		if (N.Mesh && N.bReady && !N.Mesh->IsVisible() && N.LastWanted != Stamp) { Parked.Add({ N.LastWanted, &N }); }
		for (int32 i = 0; i < 4; ++i) { if (N.Children[i]) { Gather(*N.Children[i]); } }
	};
	for (int32 F = 0; F < 6; ++F) { if (Roots[F]) { Gather(*Roots[F]); } }
	ParkedChunks = Parked.Num();
	if (Parked.Num() > Budget.Parked)
	{
		Parked.Sort([](const FParked& A, const FParked& B) { return A.Wanted < B.Wanted; });
		// A falling budget must not retire hundreds of meshes on the same frame.
		const int32 Excess = Parked.Num() - Budget.Parked;
		const int32 Retire = Budget.bTrim ? FMath::Min(Excess, 24) : Excess;
		for (int32 i = 0; i < Retire; ++i) { ReleaseMesh(*Parked[i].Node); }
		ParkedChunks -= Retire;
	}
	// Prune the nodes that hold nothing any more (no mesh, no build, nothing wanted below) so the tree does not
	// keep every chunk ever visited. Roots and anything touched this update stay.
	TFunction<bool(FNode&)> Prune = [&](FNode& N) -> bool
	{
		bool bEmpty = !N.Mesh && !N.bBuilding && N.LastWanted != Stamp;
		for (int32 i = 0; i < 4; ++i)
		{
			if (!N.Children[i]) { continue; }
			if (Prune(*N.Children[i])) { N.Children[i].Reset(); }
			else { bEmpty = false; }
		}
		return bEmpty;
	};
	for (int32 F = 0; F < 6; ++F) { if (Roots[F]) { Prune(*Roots[F]); } }
}

bool UPlanetTerrainComponent::AllChildrenReady(const FNode& N) const
{
	for (int32 i = 0; i < 4; ++i)
	{
		if (!N.Children[i] || !N.Children[i]->bReady) { return false; }
	}
	return true;
}

double UPlanetTerrainComponent::CentreHeightOf(const FPlanetTerrainParams& P, const FVector& Centre, double EdgeCm)
{
	return P.bBareSphere ? 0.0 : SlonkTerrain::OverSeaCm(P, SlonkTerrain::Sample(P, Centre, EdgeCm * 0.25).HeightCm);
}

void UPlanetTerrainComponent::MakeChildren(FNode& N)
{
	for (int32 i = 0; i < 4; ++i)
	{
		if (N.Children[i]) { continue; }
		TUniquePtr<FNode> C = MakeUnique<FNode>();
		C->Face = N.Face;
		C->Depth = N.Depth + 1;
		C->X = N.X * 2 + (i & 1);
		C->Y = N.Y * 2 + (i >> 1);
		ChunkFrame(C->Face, C->Depth, C->X, C->Y, C->Centre, C->EdgeCm);
		C->Origin = C->Centre * Params.RadiusCm;
		// (Whether the land it is read off is had first: it is asked for by the sample, and may be made between.)
		C->bHeightHad = Params.bBareSphere || !Params.Detail.IsValid() || Params.Detail->MadeShare(C->Centre, C->EdgeCm * 0.25) > 0.99;
		C->CentreHeightCm = CentreHeightOf(Params, C->Centre, C->EdgeCm);
		N.Children[i] = MoveTemp(C);
	}
}

void UPlanetTerrainComponent::HaveHeight(FNode& N) const
{
	// (Made ahead of the land's fine tiles, it was read off a coarser grid's, hundreds of metres out in a range: read again once
	// they are there, or the ground underfoot stayed coarse for being taken for further off than it is.)
	if (N.bHeightHad) { return; }
	if (Params.Detail.IsValid() && Params.Detail->MadeShare(N.Centre, N.EdgeCm * 0.25) <= 0.99) { return; }
	N.CentreHeightCm = CentreHeightOf(Params, N.Centre, N.EdgeCm);
	N.bHeightHad = true;
}

FVector UPlanetTerrainComponent::CubeDir(int32 Face, double U, double V)
{
	return SlonkTerrain::CubeDir(Face, U, V);
}

void UPlanetTerrainComponent::ChunkFrame(int32 Face, int32 Depth, int64 X, int64 Y, FVector& OutCentre, double& OutEdge) const
{
	const double Cells = (double)((int64)1 << Depth);
	const double U0 = -1.0 + 2.0 * X / Cells, U1 = -1.0 + 2.0 * (X + 1) / Cells;
	const double V0 = -1.0 + 2.0 * Y / Cells, V1 = -1.0 + 2.0 * (Y + 1) / Cells;
	const double Um = 0.5 * (U0 + U1), Vm = 0.5 * (V0 + V1);
	OutCentre = CubeDir(Face, Um, Vm);
	const FVector A = CubeDir(Face, U0, Vm), B = CubeDir(Face, U1, Vm);
	const FVector C = CubeDir(Face, Um, V0), D = CubeDir(Face, Um, V1);
	// atan2 of the cross and dot products, not acos of the dot: at the fine levels the dot rounds to 1 and acos
	// to 0, and a zero cell froze the slope step's doubling loop.
	const double AngU = FMath::Atan2(FVector::CrossProduct(A, B).Size(), FVector::DotProduct(A, B));
	const double AngV = FMath::Atan2(FVector::CrossProduct(C, D).Size(), FVector::DotProduct(C, D));
	OutEdge = FMath::Max(AngU, AngV) * Params.RadiusCm;
}

UDynamicMeshComponent* UPlanetTerrainComponent::AcquireMesh()
{
	if (FreeMeshes.Num() > 0)
	{
		return FreeMeshes.Pop(EAllowShrinking::No);
	}
	if (!EmptyMeshes.IsEmpty()) { return EmptyMeshes.Pop(EAllowShrinking::No); }
	UDynamicMeshComponent* C = NewObject<UDynamicMeshComponent>(GetOwner() ? (UObject*)GetOwner() : (UObject*)this, NAME_None, RF_Transient);
	C->SetupAttachment(this);
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetGenerateOverlapEvents(false);
	C->bAffectDistanceFieldLighting = false;
	// Shadows are switched on per chunk by size in ApplyResult; the dynamic flag has to be on for any to cast.
	C->CastShadow = false;
	C->bCastDynamicShadow = true;
	// On foot the sun's near cascades reach 400 m and far cascades take the rest: the hills beyond stay shadowed.
	C->bCastFarShadow = true;
	C->SetVisibility(false);
	C->RegisterComponent();
	if (MID) { C->SetMaterial(0, MID); }
	Pool.Add(C);
	return C;
}

void UPlanetTerrainComponent::ShowNode(FNode& N, bool bShow)
{
	N.bChosen = bShow;
	if (bShow) { N.ChosenStamp = Stamp; }
	if (N.Mesh)
	{
		const bool bWant = bShow && bTerrainVisible;
		if (bWant && !PreviousSurface.IsEmpty()) { PendingShow.Add(&N); }
		else { SetChunkVisible(N, bWant); }
		if (bWant)
		{
			++VisibleChunks; VisibleRocks += N.RockCount; VisiblePlants += N.PlantCount; VisibleMotes += N.MoteCount; DeepestVisible = FMath::Max(DeepestVisible, N.Depth);
			for (int32 K = 0; K < SlonkScatter::NumMeshes; ++K) { if (N.Sets[K]) { VisibleByMesh[K] += PieceCount(N.Sets[K]); ++VisibleSetsByMesh[K]; } }
		}
	}
}

namespace
{
	/** A new primitive id from the engine's own counter, the one each component is given when it is made. */
	struct FSlonkPrimitiveIds : FPrimitiveSceneInfoData
	{
		static uint32 Next() { return (uint32)NextPrimitiveId.Increment(); }
	};
}

void UPlanetTerrainComponent::SetChunkVisible(FNode& N, bool bShow)
{
	// Shown again (or a pooled component shown for another chunk), a primitive would keep the place it was last drawn at
	// as its previous one, and the frame's anti-aliasing would smear it from there: its motion history is let go.
	// And its occlusion: the renderer keys that by the primitive's id and, with no query from the frame before, takes it to be
	// as occluded as when it was last drawn, perhaps behind a hill or on other ground. Given a new id it is a new primitive
	// to the renderer, never culled in its first frame. (A hidden chunk's proxy stays in the scene, not drawn; showing it makes
	// a new one at the frame's end, under the id it has then. The old proxy goes by the id it was made with.)
	const bool bFresh = bShow && CVarTerrainFreshOcclusion.GetValueOnGameThread() != 0;
	// Shown where it was hidden: the rocks and plants it has that the ground drawn here till now had not fade in from now
	// (FadeFromEdge), each set told when and from what. Hidden where it was drawn: the update noted, so a chunk shown in its
	// place in the same update carries its pieces on.
	if (N.Mesh && N.Mesh->IsVisible() != bShow)
	{
		if (bShow)
		{
			// (Asked only of a chunk carrying rocks or plants: the coarse ones, with the most beneath them, carry none.)
			bool bAnySet = false;
			for (const UStaticMeshComponent* R : N.Sets) { bAnySet |= R != nullptr; }
			const float FadeIn = ScatterFadeInSec();
			const double From = FadeIn > 0.f && bAnySet ? FadeFromEdge(N) : 0.0;
			const float Data[2] = { FadeClock(), (float)FMath::Min(From, 1.0e30) };
			const double Until = (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0) + FadeIn;
			for (UStaticMeshComponent* R : N.Sets)
			{
				if (!R) { continue; }
				R->SetCustomPrimitiveDataFloatArray(0, TConstArrayView<float>(Data, 2));
				// (A set hidden mid-fade and shown again, or pooled and shown for another chunk, till its latest fade ends.)
				if (From > 0.0) { Fading.Add(R, Until); }
			}
		}
		else { N.HiddenStamp = Stamp; }
	}
	auto Show = [this, bShow, bFresh](UPrimitiveComponent* C)
	{
		if (!C || C->IsVisible() == bShow) { return; }
		if (bFresh) { C->GetSceneData().PrimitiveSceneId.PrimIDValue = FSlonkPrimitiveIds::Next(); }
		C->SetVisibility(bShow);
		++ChunkFlips;
		++FlipsThisUpdate;
		if (bShow) { C->ResetSceneVelocity(); }
	};
	Show(N.Mesh);
	for (UStaticMeshComponent* R : N.Sets) { Show(R); }
	Show(N.MoteSet);
}

double UPlanetTerrainComponent::FadeFromEdge(const FNode& N) const
{
	// Finer chunks drawn here till now (hidden as this one is shown in their place): every piece it carries, they carried.
	// Where they drew only some of it (a coarser chunk built late, its finer ones kept on screen meanwhile but not all of
	// them built), what is in the rest comes in at once, as the ground there does: a set has the one edge to fade from, and
	// fading all of it would take out what the finer chunks had drawn for half a second.
	TFunction<bool(const FNode&)> AnyDrawn = [&AnyDrawn](const FNode& D)
	{
		for (const TUniquePtr<FNode>& C : D.Children) { if (C && ((C->Mesh && C->Mesh->IsVisible()) || AnyDrawn(*C))) { return true; } }
		return false;
	};
	if (AnyDrawn(N)) { return 0.0; }
	// The nearest coarser chunk drawn here till now (hidden by this update as its children are shown): its pieces carry
	// on. Down the tree from the face's root to the chunk's parent.
	const FNode* Drawn = nullptr;
	const FNode* A = Roots[N.Face].Get();
	for (int32 D = 0; A && D < N.Depth; ++D)
	{
		if (A->Mesh && (A->Mesh->IsVisible() || A->HiddenStamp == Stamp)) { Drawn = A; }
		const int32 Shift = N.Depth - D - 1;
		A = A->Children[(int32)((N.X >> Shift) & 1) + 2 * (int32)((N.Y >> Shift) & 1)].Get();
	}
	// Nothing drawn here: all of it fades in.
	return Drawn ? Drawn->BuiltEdgeCm : 1.0e30;
}

float UPlanetTerrainComponent::FadeClock() const
{
	return (float)FMath::Fmod(GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0, 3600.0);
}

bool UPlanetTerrainComponent::GetChosenChunks(TArray<UDynamicMeshComponent*>& Out) const
{
	// (Chosen by the last update alone; and a chosen node's children never with it: kept on screen while they build, it
	// covers their ground itself.)
	TFunction<void(const FNode&)> Walk = [&](const FNode& N)
	{
		if (N.bChosen && N.ChosenStamp == Stamp && N.bReady && N.Mesh) { Out.Add(N.Mesh); return; }
		for (int32 i = 0; i < 4; ++i) { if (N.Children[i]) { Walk(*N.Children[i]); } }
	};
	for (int32 F = 0; F < 6; ++F) { if (Roots[F]) { Walk(*Roots[F]); } }
	return Uncovered == 0 && Out.Num() > 0;
}

void UPlanetTerrainComponent::SetTerrainVisible(bool bShow)
{
	bTerrainVisible = bShow;
	if (!bShow)
	{
		ReleasePreviousSurface();
		for (UDynamicMeshComponent* C : Pool) { if (C) { C->SetVisibility(false); } }
		for (UStaticMeshComponent* R : SetPool) { if (R) { R->SetVisibility(false); } }
		for (UStaticMeshComponent* R : MoteSetPool) { if (R) { R->SetVisibility(false); } }
		ClearSolidRocks();
	}
}

void UPlanetTerrainComponent::EnsureWriterAnchor()
{
	// Only where there is a scene to draw in (the tests configure terrains in no world at all), and where there are rocks
	// and plants to write (a bare sphere, a star's surface, has none).
	if (WriterAnchor || !GetWorld() || !GetWorld()->Scene || Params.bBareSphere) { return; }
	// The primitive each frame's write of every planet instance goes through: always in the scene while the terrain is,
	// one instance of its own, scaled to nothing. Made like the scatter's sets, which it writes for.
	// Drawn in no pass (so it waits on no pipeline states), its one instance set before it is registered so its primitive
	// is in the scene from now (with none it makes none), a millimetre across rather than nothing (a zero scale divides
	// to infinities in the instance data the culling reads).
	WriterAnchor = NewObject<UPlanetInstancesComponent>(GetOwner() ? (UObject*)GetOwner() : (UObject*)this, NAME_None, RF_Transient);
	WriterAnchor->bCarriesWrites = true;
	WriterAnchor->SetStaticMesh(MeshOfSet(0));
	WriterAnchor->SetNumCustomDataFloats(SlonkScatter::NumCustomFloats);
	WriterAnchor->CastShadow = false;
	WriterAnchor->bRenderInMainPass = false;
	WriterAnchor->bRenderInDepthPass = false;
	WriterAnchor->SetPieces({ FTransform(FQuat::Identity, FVector::ZeroVector, FVector(1e-3)) }, {});
	WriterAnchor->SetupAttachment(this);
	WriterAnchor->RegisterComponent();
}

void UPlanetTerrainComponent::QueuePlanetInstanceWrites()
{
	// Planet instances of the world's other things (its animals) are written whether or not the rocks and plants are:
	// the anchor made if there is none, and the write queued if this frame's view update has not queued it.
	EnsureWriterAnchor();
	if (WriterAnchor && WriterQueuedFrame != GFrameCounter)
	{
		WriterAnchor->QueueWriteAll();
		WriterQueuedFrame = GFrameCounter;
	}
}

UStaticMeshComponent* UPlanetTerrainComponent::AcquireSet(int32 Mesh)
{
	const bool bGPU = CVarScatterGPUInstances.GetValueOnGameThread() != 0;
	for (int32 i = FreeSets[Mesh].Num() - 1; i >= 0; --i)
	{
		// One of the kind wanted now (a change of slonk.Scatter.GPUInstances leaves the other kind pooled).
		if (FreeSets[Mesh][i]->IsA<UPlanetInstancesComponent>() == bGPU) { UStaticMeshComponent* R = FreeSets[Mesh][i]; FreeSets[Mesh].RemoveAtSwap(i, EAllowShrinking::No); return R; }
	}
	// Attached to a chunk's mesh when used (ApplyScatter), to nothing while pooled.
	UObject* Outer = GetOwner() ? (UObject*)GetOwner() : (UObject*)this;
	UStaticMeshComponent* R = nullptr;
	if (bGPU)
	{
		// Its instances are written through the anchor (switched on since the terrain was configured, it is made now).
		EnsureWriterAnchor();
		UPlanetInstancesComponent* G = NewObject<UPlanetInstancesComponent>(Outer, NAME_None, RF_Transient);
		G->SetNumCustomDataFloats(SlonkScatter::NumCustomFloats);
		R = G;
	}
	else
	{
		UScatterInstancesComponent* I = NewObject<UScatterInstancesComponent>(Outer, NAME_None, RF_Transient);
		I->SetNumCustomDataFloats(SlonkScatter::NumCustomFloats);
		R = I;
	}
	R->SetMobility(EComponentMobility::Movable);
	R->SetStaticMesh(MeshOfSet(Mesh));
	R->bReceivesDecals = false;		// the hot springs' (UPlanetSpringsComponent) lie on the ground alone
	R->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	R->SetGenerateOverlapEvents(false);
	R->SetCanEverAffectNavigation(false);
	R->bAffectDistanceFieldLighting = false;
	// Shadows by chunk size in ApplyScatter, as for the chunks themselves.
	R->CastShadow = false;
	R->bCastDynamicShadow = true;
	R->SetVisibility(false);
	if (SlonkScatter::IsPlant(Mesh))
	{
		// The wind moves the plants' vertices: only near the view, and never in the ray-traced scene, where swaying
		// geometry would have to be rebuilt every frame.
		R->bEvaluateWorldPositionOffsetInRayTracing = false;
		R->SetWorldPositionOffsetDisableDistance((int32)PlantWindDistanceCm);
		if (UMaterialInterface* PlantMat = MaterialOfSet(Mesh)) { R->SetMaterial(0, PlantMat); }
	}
	else if (RockMID) { R->SetMaterial(0, RockMID); }
	R->RegisterComponent();
	SetPool.Add(R);
	return R;
}

void UPlanetTerrainComponent::ApplyScatter(FNode& N, SlonkScatter::FChunkScatter& Sc)
{
	N.RockCount = N.PlantCount = 0;
	for (int32 K = 0; K < SlonkScatter::NumMeshes; ++K)
	{
		// Rocks and bushes cast shadows from the near chunks, trees from chunks twice the size and a giant from chunks
		// eight times it (its shadow is a hundred metres long at noon); grass never does. By the slot's class, whatever
		// species stands in it.
		// A landmark from chunks sixteen times the rocks': an arch's shadow lies as far as a giant's.
		const EFloraClass Class = SlonkScatter::IsPlant(K) ? SlonkFlora::ClassOf(SlonkScatter::SlotOf(K)) : EFloraClass::Count;
		const float ShadowEdges = SlonkScatter::IsLandmark(K) ? 16.f : (Class == EFloraClass::Giant ? 8.f : (Class == EFloraClass::Tree ? 2.f : 1.f));
		const bool bShadow = Class != EFloraClass::Grass && N.EdgeCm < ScatterShadowEdgeCm * ShadowEdges;
		N.Solids[K] = MoveTemp(Sc.Solids[K]);
		const TArray<FTransform>& Xf = Sc.Transforms[K];
		UStaticMeshComponent*& R = N.Sets[K];
		if (Xf.Num() == 0)
		{
			if (R) { PoolSet(R, FreeSets[K]); R = nullptr; }
			continue;
		}
		if (!R) { R = AcquireSet(K); }
		// On the chunk's mesh, so the instances are chunk-relative (floats stay exact) and move with it.
		if (R->GetAttachParent() != N.Mesh) { R->AttachToComponent(N.Mesh, FAttachmentTransformRules::KeepRelativeTransform); }
		R->SetRelativeTransform(FTransform::Identity);
		SetPiecesOn(R, Xf, Sc.Custom[K]);
		if (R->CastShadow != bShadow) { R->SetCastShadow(bShadow); }
		// In the ray-traced scene only near the view (as close as the trees cast shadows): every instance there turns
		// with the planet each frame and is rebuilt into it, and Lumen gains nothing from pebbles a kilometre off.
		// GPU-only instances never: the ray-traced scene would need them on the CPU.
		const bool bTraced = N.EdgeCm < ScatterShadowEdgeCm * 2.f && !R->IsA<UPlanetInstancesComponent>();
		if (R->bVisibleInRayTracing != bTraced) { R->SetVisibleInRayTracing(bTraced); }
		// The wind's reach as it is now, on a set made earlier too.
		if (SlonkScatter::IsPlant(K) && R->GetWorldPositionOffsetDisableDistance() != (int32)PlantWindDistanceCm) { R->SetWorldPositionOffsetDisableDistance((int32)PlantWindDistanceCm); }
		// (Hidden with the chunk's mesh, as its build landed: SetChunkVisible tells each set what it fades in from as it is shown.)
		R->SetVisibility(N.Mesh->IsVisible());
		(SlonkScatter::IsPlant(K) ? N.PlantCount : N.RockCount) += Xf.Num();
	}
}

FString UPlanetTerrainComponent::DescribeVisibleScatter() const
{
	FString S;
	for (int32 K = 0; K < SlonkScatter::NumMeshes; ++K)
	{
		// A flora slot by what stands in it; one with nothing in it is left out, and so is a kind of landmark the world
		// has none of.
		if (SlonkScatter::IsPlant(K) && !Scatter.Flora.Species[SlonkScatter::SlotOf(K)].bLive) { continue; }
		if (SlonkScatter::IsLandmark(K) && !Scatter.Landmarks.Has(SlonkScatter::LandmarkOf(K))) { continue; }
		const FString Name = SlonkScatter::IsLandmark(K) ? FString(SlonkLandmarks::KindName(SlonkScatter::LandmarkOf(K)))
			: SlonkScatter::IsPlant(K) ? FString::Printf(TEXT("plant%d (%s)"), K - SlonkScatter::FirstPlant, SlonkFlora::PlanName(Scatter.Flora.Species[SlonkScatter::SlotOf(K)].Form.Plan))
			: FString::Printf(TEXT("rock%d"), K);
		S += FString::Printf(TEXT("%s%s %d in %d"), K ? TEXT(", ") : TEXT(""), *Name, VisibleByMesh[K], VisibleSetsByMesh[K]);
	}
	return S;
}

void UPlanetTerrainComponent::ReleaseScatter(FNode& N)
{
	for (int32 K = 0; K < SlonkScatter::NumMeshes; ++K)
	{
		if (UStaticMeshComponent* R = N.Sets[K])
		{
			PoolSet(R, FreeSets[K]);
			N.Sets[K] = nullptr;
		}
		N.Solids[K].Empty();
	}
	N.RockCount = N.PlantCount = 0;
	if (N.MoteSet) { PoolSet(N.MoteSet, FreeMoteSets); N.MoteSet = nullptr; }
	N.MoteCount = 0;
}

UStaticMeshComponent* UPlanetTerrainComponent::AcquireMoteSet()
{
	const bool bGPU = CVarScatterGPUInstances.GetValueOnGameThread() != 0;
	for (int32 i = FreeMoteSets.Num() - 1; i >= 0; --i)
	{
		if (FreeMoteSets[i]->IsA<UPlanetInstancesComponent>() == bGPU) { UStaticMeshComponent* R = FreeMoteSets[i]; FreeMoteSets.RemoveAtSwap(i, EAllowShrinking::No); return R; }
	}
	// As a scatter set is made (so its instances are written with theirs, the same count of custom floats), in the motes'
	// mesh and material: no shadows, nothing traced, and their motion at any distance (a firefly far off still twinkles).
	UObject* Outer = GetOwner() ? (UObject*)GetOwner() : (UObject*)this;
	UStaticMeshComponent* R = nullptr;
	if (bGPU)
	{
		EnsureWriterAnchor();
		UPlanetInstancesComponent* G = NewObject<UPlanetInstancesComponent>(Outer, NAME_None, RF_Transient);
		G->SetNumCustomDataFloats(SlonkScatter::NumCustomFloats);
		R = G;
	}
	else
	{
		UScatterInstancesComponent* I = NewObject<UScatterInstancesComponent>(Outer, NAME_None, RF_Transient);
		I->SetNumCustomDataFloats(SlonkScatter::NumCustomFloats);
		R = I;
	}
	R->SetMobility(EComponentMobility::Movable);
	R->SetStaticMesh(SlonkFaunaMeshes::GetMoteCloudMesh());
	R->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	R->SetGenerateOverlapEvents(false);
	R->SetCanEverAffectNavigation(false);
	R->bAffectDistanceFieldLighting = false;
	R->bAffectDynamicIndirectLighting = false;
	R->bReceivesDecals = false;
	R->CastShadow = false;
	R->bCastDynamicShadow = false;
	R->bVisibleInRayTracing = false;
	R->bEvaluateWorldPositionOffsetInRayTracing = false;
	R->SetWorldPositionOffsetDisableDistance(0);
	R->SetVisibility(false);
	if (FaunaMID) { R->SetMaterial(0, FaunaMID); }
	R->RegisterComponent();
	MoteSetPool.Add(R);
	return R;
}

void UPlanetTerrainComponent::ApplyMotes(FNode& N, SlonkScatter::FChunkFauna& Fauna)
{
	N.MoteCount = 0;
	UStaticMeshComponent*& R = N.MoteSet;
	if (Fauna.Num() == 0 || !FaunaMID || !N.Mesh)
	{
		if (R) { PoolSet(R, FreeMoteSets); R = nullptr; }
		return;
	}
	if (!R) { R = AcquireMoteSet(); }
	// On the chunk's mesh, chunk-relative, as the scatter's sets are.
	if (R->GetAttachParent() != N.Mesh) { R->AttachToComponent(N.Mesh, FAttachmentTransformRules::KeepRelativeTransform); }
	R->SetRelativeTransform(FTransform::Identity);
	if (R->GetMaterial(0) != FaunaMID) { R->SetMaterial(0, FaunaMID); }
	SetPiecesOn(R, Fauna.Motes, Fauna.MoteCustom);
	R->SetVisibility(N.Mesh->IsVisible());
	N.MoteCount = Fauna.Num();
}

int32 UPlanetTerrainComponent::CheckSolidRocks(int32 MaxRocks, int32& OutHits, bool bLandmarks) const
{
	OutHits = 0;
	UWorld* World = GetWorld();
	if (!World) { return 0; }
	struct FNear { double DistSq; FVector Local; double HeightCm; };
	TArray<FNear> Near;
	for (int32 K = 0; K < SolidSets.Num(); ++K)
	{
		const UScatterInstancesComponent* C = SolidSets[K];
		if (SlonkScatter::IsLandmark(K) != bLandmarks) { continue; }
		for (int32 i = 0; C && i < C->GetInstanceCount(); ++i)
		{
			FTransform T;
			C->GetInstanceTransform(i, T, false);
			Near.Add({ FVector::DistSquared(T.GetLocation(), PawnLocal), T.GetLocation(), T.GetScale3D().Z * SlonkGroundRocks::UnitCm });
		}
	}
	Near.Sort([](const FNear& A, const FNear& B) { return A.DistSq < B.DistSq; });
	Near.SetNum(FMath::Min(Near.Num(), MaxRocks));
	const FTransform& CT = GetComponentTransform();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(RockCheck), true);
	for (const FNear& R : Near)
	{
		// Straight down through the middle of the rock (from its centre) or the tree (from its foot), from well above
		// its top: the trace meets the rock's hull or the trunk's capsule.
		const FVector Up = R.Local.GetSafeNormal();
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, CT.TransformPosition(R.Local + Up * (R.HeightCm + 300.0)), CT.TransformPosition(R.Local - Up * (R.HeightCm * 0.25)), ECC_GameTraceChannel1, Query)
			&& Hit.GetComponent() && SolidSets.Contains(Hit.GetComponent()))
		{
			++OutHits;
		}
	}
	return Near.Num();
}

void UPlanetTerrainComponent::ClearSolidRocks()
{
	for (UScatterInstancesComponent* C : SolidSets)
	{
		if (C) { C->ClearPieces(); }
	}
	SolidSignature = 0;
	SolidCentre = FVector(1.0e30, 0.0, 0.0);
	SolidRocks = 0;
}

void UPlanetTerrainComponent::UpdateSolidRocks()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Slonk_TerrainSolidRocks);
	const FVector Moved = PawnLocal - SolidLastPawn;
	SolidLastPawn = PawnLocal;
	if (!Scatter.bEnabled || !bTerrainVisible) { ClearSolidRocks(); return; }
	// A transporter's destination has its rocks made solid for the length of the transport, whatever the pawn is
	// doing; otherwise only someone on the ground or near it, going at a walk or a run, gets them: a craft racing
	// over the rocks needs none and would rebuild them every update.
	const bool bPinned = GetWorld() && GetWorld()->GetTimeSeconds() < SolidPinUntil;
	const FVector Centre = bPinned ? SolidPinLocal : PawnLocal;
	const FVector PawnDir = Centre.GetSafeNormal();
	double Ground = 0.0;
	// A landmark is solid from as far off as it reaches (its origin is the middle of an arch's span, of a ring's
	// round), and as far up as the tallest stands: someone beamed down onto an arch's crown, or a stone's top, is
	// more than "near the ground" over the drawn ground and must not fall through when the transport's hold ends.
	// (The tallest is a rock hanging four hundred metres up, with its own height on that.)
	const double MarkReach = Scatter.Landmarks.Any() ? 22000.0 : 0.0, MarkTop = Scatter.Landmarks.Any() ? 60000.0 : 0.0;
	if (!bPinned && (Moved.Size() > 2000.0 || !DrawnHeightAtLocalDir(PawnDir, Ground) || PawnLocal.Size() - Params.RadiusCm - Ground > 3000.0 + MarkTop))
	{
		if (SolidRocks > 0) { ClearSolidRocks(); }
		return;
	}
	const double Reach = ScatterSolidReachCm;
	// The chunks showing round the pawn; rebuilt when they change or the pawn has gone a quarter of the reach.
	TArray<const FNode*> Near;
	TFunction<void(const FNode&)> Walk = [&](const FNode& N)
	{
		const double AwayCm = FMath::Acos(FMath::Clamp(FVector::DotProduct(PawnDir, N.Centre), -1.0, 1.0)) * Params.RadiusCm;
		if (AwayCm > N.EdgeCm * 0.75 + Reach + MarkReach) { return; }
		if (N.Mesh && N.bReady && N.Mesh->IsVisible() && N.RockCount + N.PlantCount > 0) { Near.Add(&N); }
		for (const TUniquePtr<FNode>& C : N.Children) { if (C) { Walk(*C); } }
	};
	for (const TUniquePtr<FNode>& Root : Roots) { if (Root) { Walk(*Root); } }
	uint64 Sig = 1469598103934665603ULL;
	for (const FNode* N : Near)
	{
		Sig = (Sig ^ (uint64)(UPTRINT)N) * 1099511628211ULL;
		Sig = (Sig ^ (uint64)(N->RockCount + N->PlantCount)) * 1099511628211ULL;
	}
	if (Sig == SolidSignature && FVector::DistSquared(Centre, SolidCentre) < FMath::Square(Reach * 0.25)) { return; }
	SolidSignature = Sig;
	SolidCentre = Centre;
	const double SolidStart = FPlatformTime::Seconds();
	SolidSets.SetNum(SlonkScatter::NumMeshes);
	SolidRocks = 0;
	for (int32 K = 0; K < SlonkScatter::NumMeshes; ++K)
	{
		TArray<FTransform> Planet;
		for (const FNode* N : Near)
		{
			// Chunk-relative to planet-local: the chunk's mesh sits at its origin, unrotated.
			const FVector O = N->Mesh->GetRelativeLocation();
			for (const FTransform& T : N->Solids[K])
			{
				const double Far = SlonkScatter::IsLandmark(K) ? Reach + FMath::Min(T.GetScale3D().GetMax() * SlonkLandmarks::UnitCm * 0.75, MarkReach) : Reach;
				if (FVector::DistSquared(T.GetLocation() + O, Centre) > Far * Far) { continue; }
				FTransform W = T;
				W.AddToTranslation(O);
				Planet.Add(W);
			}
		}
		// Building the static mesh can be expensive. Only do it for occupied sets.
		// Existing sets still need the empty update to remove bodies that fell out of range.
		if (!SolidSets[K])
		{
			if (Planet.IsEmpty()) { continue; }
			UScatterInstancesComponent* C = NewObject<UScatterInstancesComponent>(GetOwner() ? (UObject*)GetOwner() : (UObject*)this, NAME_None, RF_Transient);
			C->SetupAttachment(this);
			C->SetMobility(EComponentMobility::Movable);
			C->SetStaticMesh(MeshOfSet(K));
			// Solid to the crew's boots (their floor and wall traces) and nothing else.
			C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			C->SetCollisionResponseToAllChannels(ECR_Ignore);
			C->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Block);
			C->SetGenerateOverlapEvents(false);
			C->SetCanEverAffectNavigation(false);
			C->SetVisibility(false);		// collision only: the visual copy is on the chunk
			C->SetHiddenInGame(true);
			C->CastShadow = false;
			C->RegisterComponent();
			SolidSets[K] = C;
		}
		if (CVarTerrainSolidDiff.GetValueOnGameThread() != 0)
		{
			// By difference: only what came into reach or left it (or moved, standing on a finer mesh) is added or removed;
			// the rest keep their bodies, which are the cost: made all anew, thousands of them every few metres walked.
			UScatterInstancesComponent* Set = SolidSets[K];
			auto Key = [](const FTransform& T)
			{
				const FVector P = T.GetLocation() * 0.1;   // to the decimetre
				const uint64 H = HashCombine(HashCombine(GetTypeHash(FMath::RoundToInt64(P.X)), GetTypeHash(FMath::RoundToInt64(P.Y))),
					HashCombine(GetTypeHash(FMath::RoundToInt64(P.Z)), GetTypeHash(FMath::RoundToInt64(T.GetScale3D().X * 1000.0))));
				return H;
			};
			TMap<uint32, int32> Have;
			Have.Reserve(Set->GetInstanceCount());
			TArray<int32> Remove;
			for (int32 i = 0; i < Set->GetInstanceCount(); ++i)
			{
				FTransform T;
				Set->GetInstanceTransform(i, T, false);
				const uint32 KeyI = (uint32)Key(T);
				// (Two at one place: the second goes.)
				if (Have.Contains(KeyI)) { Remove.Add(i); } else { Have.Add(KeyI, i); }
			}
			TSet<uint32> Wanted;
			Wanted.Reserve(Planet.Num());
			TArray<FTransform> Add;
			for (const FTransform& T : Planet)
			{
				const uint32 KeyT = (uint32)Key(T);
				bool bAlready = false;
				Wanted.Add(KeyT, &bAlready);
				if (!bAlready && !Have.Contains(KeyT)) { Add.Add(T); }
			}
			for (const TPair<uint32, int32>& H : Have) { if (!Wanted.Contains(H.Key)) { Remove.Add(H.Value); } }
			if (Remove.Num() > 0 || Add.Num() > 0) { Set->ChangePieces(MoveTemp(Remove), Add); }
			SolidRocks += Set->GetInstanceCount();
		}
		else
		{
			SolidSets[K]->SetPieces(Planet, {});
			SolidRocks += Planet.Num();
		}
	}
	const double SolidSec = FPlatformTime::Seconds() - SolidStart;
	++SolidUpdates; SolidUpdateSec += SolidSec; SolidUpdateMaxSec = FMath::Max(SolidUpdateMaxSec, SolidSec);
}

void UPlanetTerrainComponent::RequestBuild(FNode& N, double Priority)
{
	if (N.bReady || N.bBuilding) { return; }
	// (When the updates began asking for it without a break: what its wait is measured from. The look-ahead asks every fourth
	// update, so a gap of up to four is no break.)
	if (N.RequestedAt < 0.0 || N.LastRequested + 4 < Stamp) { N.RequestedAt = FPlatformTime::Seconds(); }
	N.LastRequested = Stamp;
	Requests.Add({ &N, Priority });
}

void UPlanetTerrainComponent::Select(FNode& N, const FVector& CamLocal, double CamDist, const FVector& CamDir, double HorizonCos)
{
	N.LastWanted = Stamp;
	// Entirely over the horizon: hide it and let the subtree go.
	const double HalfDiagAng = N.EdgeCm * 0.75 / Params.RadiusCm;
	const double Ang = FMath::Acos(FMath::Clamp(FVector::DotProduct(CamDir, N.Centre), -1.0, 1.0));
	if (Ang - HalfDiagAng > FMath::Acos(FMath::Clamp(HorizonCos, -1.0, 1.0)))
	{
		N.bSplitShown = false;
		ShowNode(N, false);
		FreeSubtree(N);
		return;
	}
	HaveHeight(N);
	const FVector NodeAt = N.Origin + N.Centre * N.CentreHeightCm;
	const double Dist = FMath::Max(FMath::Min(FVector::Dist(CamLocal, NodeAt), FVector::Dist(PawnLocal, NodeAt)) - N.EdgeCm * 0.75, 0.0);
	const double CellCm = N.EdgeCm / FMath::Max(GridSteps, 1);
	const bool bWantSplit = N.Depth < MaxDepth && CellCm > MinCellCm && Dist < SplitFactor * N.EdgeCm * (N.bSplitShown ? SplitHysteresis : 1.f);
	// (Which build goes first: by distance alone, nearest first (slonk.Terrain.BuildOrder 0), or by BuildOrder, where the ground
	// with nothing drawn on it yet goes before everything.)
	const bool bByOrder = CVarTerrainBuildOrder.GetValueOnGameThread() != 0;
	constexpr double FirstOfAll = -1.0e3;
	if (bWantSplit)
	{
		MakeChildren(N);
		// (All four by the most urgent of them: none is drawn before the last is ready.)
		double Together = TNumericLimits<double>::Max();
		const bool bTogether = CVarTerrainFours.GetValueOnGameThread() != 0;
		for (int32 i = 0; i < 4 && bByOrder; ++i) { Together = FMath::Min(Together, BuildOrder(*N.Children[i], CamLocal)); }
		for (int32 i = 0; i < 4; ++i)
		{
			RequestBuild(*N.Children[i], bByOrder ? (bTogether ? Together : BuildOrder(*N.Children[i], CamLocal)) : FMath::Min(FVector::Dist(CamLocal, N.Children[i]->Origin), FVector::Dist(PawnLocal, N.Children[i]->Origin)));
		}
		if (AllChildrenReady(N))
		{
			N.bSplitShown = true;
			ShowNode(N, false);
			for (int32 i = 0; i < 4; ++i) { Select(*N.Children[i], CamLocal, CamDist, CamDir, HorizonCos); }
			return;
		}
		// Children still cooking: keep this level on screen (build it too if it never was). Drawn coarser than wanted only
		// where it has a mesh to draw.
		if (N.Mesh) { ++DetailDebt; }
		if (IsUnder(N)) { ++UnderfootDebt; }
		if (InSight(N, CamLocal)) { ++InSightDebt; }
		RequestBuild(N, bByOrder ? (N.bReady ? 0.0 : FirstOfAll) + BuildOrder(N, CamLocal) : Dist);
		ShowNode(N, true);
		// (Nothing to show here yet where it never was built.)
		if (!N.bReady) { ++Uncovered; }
		for (int32 i = 0; i < 4; ++i) { N.Children[i]->LastWanted = Stamp; N.Children[i]->bChosen = false; if (N.Children[i]->Mesh) { SetChunkVisible(*N.Children[i], false); } }
		return;
	}
	// This level is the right one.
	N.bSplitShown = false;
	if (N.bReady)
	{
		ShowNode(N, true);
		FreeSubtree(N);
		return;
	}
	// Until it lands, whatever the subtree currently shows stays as it is: the nodes it shows chosen by this update too,
	// whether or not the terrain is shown (what GetChosenChunks draws from, as the screen does), and a place none of them
	// covers counted as one with nothing to show.
	TFunction<bool(FNode&)> Keep = [&](FNode& D)
	{
		D.LastWanted = Stamp;
		if (D.bChosen && D.bReady && D.Mesh && (!bTerrainVisible || D.Mesh->IsVisible()))
		{
			D.ChosenStamp = Stamp;
			if (D.Mesh->IsVisible()) { ++VisibleChunks; }
			return true;
		}
		bool bAll = true;
		for (int32 i = 0; i < 4; ++i) { bAll = (D.Children[i] ? Keep(*D.Children[i]) : false) && bAll; }
		return bAll;
	};
	bool bCovered = true;
	for (int32 i = 0; i < 4; ++i) { bCovered = (N.Children[i] ? Keep(*N.Children[i]) : false) && bCovered; }
	if (!bCovered) { ++Uncovered; if (IsUnder(N)) { ++UnderfootDebt; } if (InSight(N, CamLocal)) { ++InSightDebt; } }
	RequestBuild(N, bByOrder ? (bCovered ? 0.0 : FirstOfAll) + BuildOrder(N, CamLocal) : Dist);
}

bool UPlanetTerrainComponent::IsUnder(const FNode& N) const
{
	int32 F = 0;
	int64 X = 0, Y = 0;
	return ChunkAt(PawnLocal.GetSafeNormal(), N.Depth, F, X, Y) && F == N.Face && X == N.X && Y == N.Y;
}

bool UPlanetTerrainComponent::InSight(const FNode& N, const FVector& CamLocal) const
{
	// (Any of it within 50 degrees of where the camera looks: to the corners of a screen 90 degrees wide.)
	const FVector To = N.Origin + N.Centre * N.CentreHeightCm - CamLocal;
	const double Far = To.Size(), Reach = N.EdgeCm * 0.75;
	if (ViewFwdLocal.IsZero() || Far <= Reach) { return true; }
	return FMath::Acos(FMath::Clamp(FVector::DotProduct(ViewFwdLocal, To / Far), -1.0, 1.0)) - FMath::Asin(Reach / Far) < FMath::DegreesToRadians(50.0);
}

double UPlanetTerrainComponent::BuildOrder(const FNode& N, const FVector& CamLocal) const
{
	// How far off it is in its own edges: what the eye sees of it coming in or going out at a level change, alike at every
	// level (the nearest first starved the coarse chunks far off, which cover the most of the screen, for tens of seconds).
	const FVector NodeAt = N.Origin + N.Centre * N.CentreHeightCm;
	const double Reach = N.EdgeCm * 0.75;
	const double ToCam = FVector::Dist(CamLocal, NodeAt);
	double Order = FMath::Max(FMath::Min(ToCam, FVector::Dist(PawnLocal, NodeAt)) - Reach, 0.0) / FMath::Max(N.EdgeCm, 1.0);
	// Wholly out of the camera's view (more than 65 degrees off where it looks, which takes in the corners of a wide screen):
	// after what is in it, unless it is under the pawn.
	if (!ViewFwdLocal.IsZero() && ToCam > Reach && FVector::Dist(PawnLocal, NodeAt) > Reach)
	{
		const double Off = FMath::Acos(FMath::Clamp(FVector::DotProduct(ViewFwdLocal, (NodeAt - CamLocal) / ToCam), -1.0, 1.0)) - FMath::Asin(FMath::Min(Reach / ToCam, 1.0));
		if (Off > FMath::DegreesToRadians(65.0)) { Order = Order * 3.0 + 2.0; }
	}
	return Order;
}

int32 UPlanetTerrainComponent::BuildSlots() const
{
	const int32 Asked = CVarTerrainBuilds.GetValueOnGameThread();
	if (Asked > 0) { return FMath::Clamp(Asked, 1, 64); }
	// (This terrain's own limit, where it is given one.)
	if (MaxConcurrentBuilds > 0) { return MaxConcurrentBuilds; }
	// By the machine: half its task workers, the rest left to the frame (the render thread's visibility, the animals, the
	// land's fine tiles), from 4 to 16.
	return FMath::Clamp(FTaskGraphInterface::Get().GetNumWorkerThreads() / 2, 4, 16);
}

void UPlanetTerrainComponent::SetLookAhead(const TArray<FVector>& WorldPoints)
{
	LookAheadWorld = WorldPoints;
}

void UPlanetTerrainComponent::Prefetch(FNode& N, const FVector& AtLocal, int32 Behind)
{
	// (Not over the place's horizon, lowered by the relief, as Select's for the camera.)
	const double AtDist = AtLocal.Size();
	const double Rh = Params.RadiusCm - SlonkTerrain::LowestCm(Params);
	const double HorizonAng = AtDist > Rh ? FMath::Acos(Rh / AtDist) : 0.0;
	const double Ang = FMath::Acos(FMath::Clamp(FVector::DotProduct(AtLocal / FMath::Max(AtDist, 1.0), N.Centre), -1.0, 1.0));
	if (Ang - N.EdgeCm * 0.75 / Params.RadiusCm > HorizonAng) { return; }
	N.LastWanted = Stamp;
	HaveHeight(N);
	const FVector NodeAt = N.Origin + N.Centre * N.CentreHeightCm;
	const double Reach = N.EdgeCm * 0.75;
	// (The view's own, by the nearer of the camera and the pawn, as Select's.)
	const auto From = [&](const FVector& At) { return Behind < 0 ? FMath::Min(FVector::Dist(AtLocal, At), FVector::Dist(PawnLocal, At)) : FVector::Dist(AtLocal, At); };
	const double Dist = FMath::Max(From(NodeAt) - Reach, 0.0);
	// Only the part of the tree about the place: what Select would choose for a pawn there, no further out than the split
	// distance (beyond it the view's own choice covers the ground).
	if (Dist >= SplitFactor * N.EdgeCm * SplitHysteresis) { return; }
	const double CellCm = N.EdgeCm / FMath::Max(GridSteps, 1);
	const bool bWantSplit = N.Depth < MaxDepth && CellCm > MinCellCm && Dist < SplitFactor * N.EdgeCm;
	// (After what the view wants now: the nearer places along the way before the further ones. By BuildOrder's ranks, after the
	// view's in sight at the same rank and among what it has out of sight; nearest first (whose ranks are centimetres), in a
	// tier of its own after all of the view's.)
	// (Behind under 0: the view's own ground, by the view's own ranks, the coarse first of what ranks alike.)
	const bool bOwn = Behind < 0;
	const auto OwnOrder = [&](const FNode& Of) { return BuildOrder(Of, LastCamLocal) + 1.0e-3 * Of.Depth; };
	const bool bTogether = CVarTerrainFours.GetValueOnGameThread() != 0;
	const double Order = bOwn ? OwnOrder(N) : CVarTerrainBuildOrder.GetValueOnGameThread() != 0 ? 4.0 + 2.0 * Behind + Dist / FMath::Max(N.EdgeCm, 1.0) : 1.0e15 + 1.0e12 * Behind + Dist;
	if (!bWantSplit)
	{
		RequestBuild(N, Order);
		return;
	}
	// A level the place wants finer: built too, so there is something to draw there whatever the view does meanwhile; and all
	// four of its children, as Select shows them only together, each asked for and kept whether or not the place is near enough
	// to it to go on finer there (that is for the traversal below them alone).
	RequestBuild(N, Order);
	MakeChildren(N);
	double Together = TNumericLimits<double>::Max();
	for (int32 i = 0; i < 4 && bOwn; ++i) { Together = FMath::Min(Together, OwnOrder(*N.Children[i])); }
	for (int32 i = 0; i < 4; ++i)
	{
		FNode& C = *N.Children[i];
		C.LastWanted = Stamp;
		const double ChildDist = FMath::Max(From(C.Origin + C.Centre * C.CentreHeightCm) - C.EdgeCm * 0.75, 0.0);
		RequestBuild(C, bOwn ? (bTogether ? Together : OwnOrder(C)) : CVarTerrainBuildOrder.GetValueOnGameThread() != 0 ? 4.0 + 2.0 * Behind + ChildDist / FMath::Max(C.EdgeCm, 1.0) : 1.0e15 + 1.0e12 * Behind + ChildDist);
		Prefetch(C, AtLocal, Behind);
	}
}

void UPlanetTerrainComponent::LaunchBuilds()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Slonk_TerrainLaunchBuilds);
	Requests.Sort([](const FRequest& A, const FRequest& B) { return A.Priority < B.Priority; });
	// (Each node once, at the most urgent it was asked for: the view and the look-ahead's places, or two of those, can ask for
	// the same one.)
	{
		TSet<const FNode*> Seen;
		Seen.Reserve(Requests.Num());
		Requests.RemoveAll([&Seen](const FRequest& R) { bool bAlready = false; Seen.Add(R.Node, &bAlready); return bAlready; });
	}
	RetiringBuilds.RemoveAllSwap([](const UE::Tasks::TTask<void>& Task) { return Task.IsCompleted(); });
	const int32 Slots = Budget.Builds;
	static int32 SlotsLogged = -1;
	if (Slots != SlotsLogged) { SlotsLogged = Slots; UE_LOG(LogTemp, Verbose, TEXT("PlanetTerrain: %d chunk builds at a time (%d task workers)"), Slots, FTaskGraphInterface::Get().GetNumWorkerThreads()); }
	// (Behind the frame's own tasks on the workers, so a 300 ms build never holds up the frame's visibility or animation.)
	const UE::Tasks::ETaskPriority TaskPriority = CVarTerrainBuildPriority.GetValueOnGameThread() != 0 ? UE::Tasks::ETaskPriority::BackgroundNormal : UE::Tasks::ETaskPriority::Normal;
	// (And one more for each that only stands waiting for a tile of the land that another makes, while there are workers for them: on a
	// small world, whose far chunks read the coarsest tiles, half its builds stood so, and held up the rest.)
	const int32 Idle = Budget.bTrim ? 0 : FMath::Clamp(SlonkLand::NumWaitingForDetailTiles(), 0, FMath::Clamp(FTaskGraphInterface::Get().GetNumWorkerThreads() - Slots - 4, 0, FMath::Max(CVarTerrainWaitSlots.GetValueOnGameThread(), 0)));
	for (const FRequest& R : Requests)
	{
		if (InFlight.Num() + RetiringBuilds.Num() >= Slots + Idle) { break; }
		FNode& N = *R.Node;
		if (N.bReady || N.bBuilding) { continue; }
		N.bBuilding = true;
		N.Result = MakeShared<FBuildResult, ESPMode::ThreadSafe>();
		TSharedPtr<FBuildResult, ESPMode::ThreadSafe> Out = N.Result;
		const FPlanetTerrainParams P = Params;
		const FScatterSettings Sc = BuildScatterSettings();
		const SlonkScatter::FMoteSettings Mo = MoteBuildSettings();
		const int32 Face = N.Face, Depth = N.Depth, Steps = FMath::Clamp(GridSteps, 8, 128), Coarse = CVarTerrainCoarseSlope.GetValueOnGameThread();
		const double SpacingCm = (double)CVarTerrainStructureSpacing.GetValueOnGameThread() * 100.0;
		const int64 X = N.X, Y = N.Y;
		N.LaunchedAt = FPlatformTime::Seconds();
		N.Task = UE::Tasks::Launch(TEXT("SlonkTerrainChunk"), [P, Sc, Mo, Face, Depth, X, Y, Steps, Coarse, SpacingCm, Out]()
		{
			Out->StartedAt = FPlatformTime::Seconds();
			BuildChunk(P, Sc, Mo, Face, Depth, X, Y, Steps, *Out, Coarse, SpacingCm);
			Out->BuildSec = FPlatformTime::Seconds() - Out->StartedAt;
		}, TaskPriority);
		InFlight.Add(&N);
	}
	if (Requests.Num() > 0 && InFlight.Num() == 0 && RetiringBuilds.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("PlanetTerrain: %d requests but nothing in flight (max %d)"), Requests.Num(), Slots);
	}
	// (Waiting: the requests not launched, nor built already.)
	PendingBuilds = 0;
	for (const FRequest& R : Requests) { PendingBuilds += !R.Node->bReady && !R.Node->bBuilding ? 1 : 0; }
	Requests.Reset();
}

int32 UPlanetTerrainComponent::CollectFinished()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Slonk_TerrainCollect);
	const double Start = FPlatformTime::Seconds();
	int32 Uploaded = 0;
	// Service the oldest ready builds first. A steady stream of new requests must
	// not strand one sibling when only one upload fits in the time budget.
	for (int32 i = 0; i < InFlight.Num() && Uploaded < Budget.Uploads;)
	{
		FNode* N = InFlight[i];
		if (!N->Task.IsCompleted()) { ++i; continue; }
		ApplyResult(*N);
		++Uploaded;
		InFlight.RemoveAt(i, 1, EAllowShrinking::No);
		if (Budget.UploadMs > 0 && (FPlatformTime::Seconds() - Start) * 1000.0 >= Budget.UploadMs) { break; }
	}
	const double Ms = (FPlatformTime::Seconds() - Start) * 1000.0;
	BudgetState.ObserveUploads(Ms, Uploaded);
	if (SlonkPerf::IsRecording()) { SlonkPerf::Sample(TEXT("Terrain.UploadBatch.ms"), Ms); }
	return Uploaded;
}

void UPlanetTerrainComponent::ApplyResult(FNode& N)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Slonk_TerrainApply);
	const double ApplyStart = FPlatformTime::Seconds();
	// The build's times, by its depth: on the worker, and from the first ask to its landing here, with the parts of that
	// spent waiting for a worker and, built, for an upload slot. And its stages' shares.
	if (SlonkPerf::IsRecording() && N.Result)
	{
		const FBuildResult& R = *N.Result;
		const FString D = FString::Printf(TEXT(".D%02d"), N.Depth);
		SlonkPerf::Sample(TEXT("Terrain.Build.ms") + D, R.BuildSec * 1000.0);
		SlonkPerf::Sample(TEXT("Terrain.Build.ms"), R.BuildSec * 1000.0);
		// (Its latency to here, where its result is applied: not to its showing, which waits for its three siblings.)
		if (N.RequestedAt >= 0.0)
		{
			SlonkPerf::Sample(TEXT("Terrain.Latency.ms") + D, (ApplyStart - N.RequestedAt) * 1000.0);
			SlonkPerf::Sample(TEXT("Terrain.Latency.ms"), (ApplyStart - N.RequestedAt) * 1000.0);
			SlonkPerf::Sample(TEXT("Terrain.QueueWait.ms"), FMath::Max(N.LaunchedAt - N.RequestedAt, 0.0) * 1000.0);
		}
		SlonkPerf::Sample(TEXT("Terrain.WorkerWait.ms"), FMath::Max(R.StartedAt - N.LaunchedAt, 0.0) * 1000.0);
		SlonkPerf::Sample(TEXT("Terrain.UploadWait.ms"), FMath::Max(ApplyStart - (R.StartedAt + R.BuildSec), 0.0) * 1000.0);
		for (int32 s = 0; s < SlonkChunkStage::Count; ++s)
		{
			const FString K = FString(TEXT("Terrain.Stage.")) + SlonkChunkStage::Names[s] + TEXT(".ms");
			SlonkPerf::Sample(K, R.StageSec[s] * 1000.0);
			SlonkPerf::Sample(K + D, R.StageSec[s] * 1000.0);
		}
		// (A deep build's structure lattice (slonk.Terrain.StructureSpacing): its points, and the vertices between them that were
		// sampled for themselves, by an edge near them.)
		if (R.StructureNodes > 0)
		{
			SlonkPerf::Sample(TEXT("Terrain.Structure.Nodes") + D, R.StructureNodes);
			SlonkPerf::Sample(TEXT("Terrain.Structure.Exact") + D, R.StructureExact);
		}
	}
	N.RequestedAt = -1.0;
	ON_SCOPE_EXIT { if (SlonkPerf::IsRecording()) { SlonkPerf::Sample(TEXT("Terrain.Apply.ms"), (FPlatformTime::Seconds() - ApplyStart) * 1000.0); } };
	N.bBuilding = false;
	N.Task = UE::Tasks::TTask<void>();
	if (!N.Result || !N.Result->Mesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("PlanetTerrain: chunk f%d d%d (%lld,%lld) produced no mesh"), N.Face, N.Depth, N.X, N.Y);
		N.Result.Reset();
		return;
	}
	UE_LOG(LogTemp, Verbose, TEXT("PlanetTerrain: chunk f%d d%d (%lld,%lld) landed, %d tris"), N.Face, N.Depth, N.X, N.Y, N.Result->Mesh->TriangleCount());
	if (!N.Mesh)
	{
		N.Mesh = AcquireMesh();
		++BuiltChunks;
	}
	UDynamicMeshComponent* C = N.Mesh;
	C->SetVisibility(false);
	// (How it is drawn, set before its mesh, so the proxy is made once: the static path where slonk.Terrain.StaticDraw says, and
	// the ray-traced scene left to the nearer chunks where slonk.Terrain.RayTraceKm says.)
	{
		const EDynamicMeshDrawPath Path = CVarTerrainStaticDraw.GetValueOnGameThread() != 0 ? EDynamicMeshDrawPath::StaticDraw : EDynamicMeshDrawPath::DynamicDraw;
		if (C->GetMeshDrawPath() != Path) { C->SetMeshDrawPath(Path); }
		const float RtKm = CVarTerrainRayTraceKm.GetValueOnGameThread();
		const bool bTrace = RtKm <= 0.f || N.EdgeCm <= RtKm * 1.0e5;
		if (C->GetEnableRaytracing() != bTrace) { C->SetEnableRaytracing(bTrace); }
	}
	C->SetRelativeLocation(N.Result->Origin);
	C->SetRelativeRotation(FRotator::ZeroRotator);
	// (A bare sphere's material raises its relief by up to ReliefCm: the chunk's box is grown to hold it.)
	C->BoundsScale = Params.bBareSphere ? 1.f + (float)(2.5 * Params.ReliefCm / FMath::Max(N.EdgeCm, 1.0)) : 1.f;
	C->GetDynamicMesh()->SetMesh(MoveTemp(*N.Result->Mesh));
	MeshUploads.Add(C, ++UploadSerial);
	const bool bShadow = N.EdgeCm < ShadowCastEdgeCm;
	if (C->CastShadow != bShadow)
	{
		C->SetCastShadow(bShadow);
	}
	// The shader's detail noise is periodic in NoisePeriodCm; the origin modulo that period keeps it continuous
	// across chunks without a 6e8 cm float in the vertex shader.
	const FVector O = N.Result->Origin;
	auto Wrap = [](double V) { double M = FMath::Fmod(V, NoisePeriodCm); if (M < 0.0) { M += NoisePeriodCm; } return M; };
	C->SetCustomPrimitiveDataFloat(0, (float)Wrap(O.X));
	C->SetCustomPrimitiveDataFloat(1, (float)Wrap(O.Y));
	C->SetCustomPrimitiveDataFloat(2, (float)Wrap(O.Z));
	C->SetCustomPrimitiveDataFloat(3, (float)(N.EdgeCm / FMath::Max(GridSteps, 1)));
	// And the period the origin wrapped from, in whole periods per axis (a few hundred: exact in a float): with the
	// wrapped origin, planet space, which the settlements are drawn in so they match SlonkCities' towns.
	C->SetCustomPrimitiveDataFloat(7, (float)FMath::RoundToDouble((O.X - Wrap(O.X)) / NoisePeriodCm));
	C->SetCustomPrimitiveDataFloat(8, (float)FMath::RoundToDouble((O.Y - Wrap(O.Y)) / NoisePeriodCm));
	C->SetCustomPrimitiveDataFloat(9, (float)FMath::RoundToDouble((O.Z - Wrap(O.Z)) / NoisePeriodCm));
	// The chunk origin over the planet radius: the material rebuilds the radial direction from it (the origin
	// itself is a 6e8 cm float) to lay its texture projections in a frame tied to the ground, not the world axes.
	const FVector OR = O / Params.RadiusCm;
	C->SetCustomPrimitiveDataFloat(4, (float)OR.X);
	C->SetCustomPrimitiveDataFloat(5, (float)OR.Y);
	C->SetCustomPrimitiveDataFloat(6, (float)OR.Z);
	UMaterialInstanceDynamic* SurfaceMID = nullptr;
	if (!Params.bBareSphere)
	{
		switch (N.Result->Surface.Layer(N.Result->EdgeCm))
		{
		case SlonkSurface::ELayer::Dry: SurfaceMID = DryMID; break;
		case SlonkSurface::ELayer::Water: SurfaceMID = WaterMID; break;
		case SlonkSurface::ELayer::Far: SurfaceMID = FarMID; break;
		default: break;
		}
	}
	if (!SurfaceMID) { SurfaceMID = MID; }
	if (SurfaceMID && C->GetMaterial(0) != SurfaceMID) { C->SetMaterial(0, SurfaceMID); }
	N.Heights = MoveTemp(N.Result->Heights);
	N.HeightSteps = N.Result->Steps;
	N.BuiltEdgeCm = N.Result->EdgeCm;
	ApplyScatter(N, N.Result->Scatter);
	ApplyMotes(N, N.Result->Fauna);
	N.Result.Reset();
	N.bReady = true;
}

void UPlanetTerrainComponent::UpdateView(const FVector& ViewLocationWorld, const FVector& PawnLocationWorld, const FVector& ViewForwardWorld)
{
	if (!bConfigured) { return; }
	TRACE_CPUPROFILER_EVENT_SCOPE(Slonk_TerrainUpdateView);
	const double UpdateStart = FPlatformTime::Seconds();
	FlipsThisUpdate = 0;
	DetailDebt = 0;
	UnderfootDebt = 0;
	InSightDebt = 0;
	Uncovered = 0;
	// The ground detail setting changed: the chunks fine enough to carry any scatter build again.
	if (const int32 Far = FMath::Clamp(CVarScatterFarLevels.GetValueOnGameThread(), 0, 8); Far != Scatter.MaxFarLevels) { SetScatterFarLevels(Far); }
	++Stamp;
	VisibleChunks = 0;
	VisibleRocks = VisiblePlants = VisibleMotes = 0;
	FMemory::Memzero(VisibleByMesh);
	FMemory::Memzero(VisibleSetsByMesh);
	DeepestVisible = 0;
	const FVector CamLocal = GetComponentTransform().InverseTransformPositionNoScale(ViewLocationWorld);
	// The plants fade by their distance from the camera (their custom data says where): from this parameter rather
	// than the view's own position, so the shadow passes fade them by the same distance as the view does.
	if (FoliageMID) { FoliageMID->SetVectorParameterValue(TEXT("ViewPos"), FLinearColor((float)ViewLocationWorld.X, (float)ViewLocationWorld.Y, (float)ViewLocationWorld.Z, 0.f)); }
	for (UMaterialInstanceDynamic* M : FloraMIDs) { if (M) { M->SetVectorParameterValue(TEXT("ViewPos"), FLinearColor((float)ViewLocationWorld.X, (float)ViewLocationWorld.Y, (float)ViewLocationWorld.Z, 0.f)); } }
	// How long the pieces new to the ground drawn fade in over, as slonk.Scatter.FadeInSec has it now.
	if (const float FadeIn = ScatterFadeInSec(); FadeIn != FadeInSet)
	{
		FadeInSet = FadeIn;
		if (RockMID) { RockMID->SetScalarParameterValue(TEXT("FadeInSec"), FadeIn); }
		if (FoliageMID) { FoliageMID->SetScalarParameterValue(TEXT("FadeInSec"), FadeIn); }
		for (UMaterialInstanceDynamic* M : FloraMIDs) { if (M) { M->SetScalarParameterValue(TEXT("FadeInSec"), FadeIn); } }
	}
	// The sets fading in: on a world that holds still, their shadows drawn again each frame of the fade and once after it
	// (the shadow maps keep what is still, as it showed when drawn); a world turning moves them every frame as it is.
	const bool bStill = GetComponentTransform().Equals(FadeLastXf, 0.0);
	FadeLastXf = GetComponentTransform();
	if (Fading.Num() > 0)
	{
		const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		for (auto It = Fading.CreateIterator(); It; ++It)
		{
			UStaticMeshComponent* R = It.Key().Get();
			if (bStill && R && R->IsVisible()) { R->MarkRenderTransformDirty(); }
			if (!R) { It.RemoveCurrent(); continue; }
			if (Now <= It.Value()) { continue; }
			// Its fade done, the set is told it has nothing to fade from: the materials tell a fade's age on the hour's clock,
			// within half an hour either way, and would take one shown more than half an hour ago for one not yet begun,
			// its pieces hidden till the hour came round.
			R->SetCustomPrimitiveDataFloat(1, 0.f);
			It.RemoveCurrent();
		}
	}
	// The motes' too, for their fade, their turn to the camera and their speck floor, with how many pixels a radian is.
	if (FaunaMID && bMoteMaterial && MoteSetPool.Num() > 0)
	{
		FaunaMID->SetVectorParameterValue(TEXT("ViewPos"), FLinearColor((float)ViewLocationWorld.X, (float)ViewLocationWorld.Y, (float)ViewLocationWorld.Z, 0.f));
		const float PxPerRad = SlonkFauna::PixelsPerRadian(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr);
		if (!FMath::IsNearlyEqual(PxPerRad, FaunaPxPerRad, 0.5f)) { FaunaPxPerRad = PxPerRad; FaunaMID->SetScalarParameterValue(TEXT("PxPerRad"), PxPerRad); }
	}
	// The rocks and plants turn with the world on the GPU: every one written with its set's transform of this frame. The
	// anchor made first if GPU instances were switched on since the terrain was configured, so the sets made this frame
	// are written this frame too.
	if (CVarScatterGPUInstances.GetValueOnGameThread() != 0) { EnsureWriterAnchor(); }
	if (WriterAnchor) { WriterAnchor->QueueWriteAll(); WriterQueuedFrame = GFrameCounter; }
	// The chunks refine for the camera (what is seen) and for the pawn (what is stood on, a chase camera's length
	// behind it): the split distance is the nearer of the two.
	PawnLocal = GetComponentTransform().InverseTransformPositionNoScale(PawnLocationWorld);
	ViewFwdLocal = ViewForwardWorld.IsNearlyZero() ? FVector::ZeroVector : GetComponentTransform().InverseTransformVectorNoScale(ViewForwardWorld).GetSafeNormal();
	LookAheadLocal.Reset();
	if (CVarTerrainLookAhead.GetValueOnGameThread() != 0)
	{
		for (const FVector& W : LookAheadWorld) { LookAheadLocal.Add(GetComponentTransform().InverseTransformPositionNoScale(W)); }
	}
	LastCamLocal = CamLocal;
	const double CamDist = CamLocal.Size();
	const FVector CamDir = CamDist > 1.0 ? CamLocal / CamDist : FVector::ZAxisVector;
	// Horizon from the camera, lowered by the relief so peaks past the geometric horizon still draw.
	const double Rh = Params.RadiusCm - SlonkTerrain::LowestCm(Params);
	const double HorizonCos = CamDist > Rh ? Rh / CamDist : 1.0;
	const bool bAdaptive = CVarTerrainAdaptive.GetValueOnGameThread() != 0;
	bool bPressure = false;
	if (bAdaptive && UpdateStart - BudgetState.LastMemoryCheck >= 0.5)
	{
		BudgetState.LastMemoryCheck = UpdateStart;
		const FPlatformMemoryStats Memory = FPlatformMemory::GetStats();
		using EPressure = FGenericPlatformMemoryStats::EMemoryPressureStatus;
		const EPressure Pressure = Memory.GetMemoryPressureStatus();
		bPressure = Pressure == EPressure::Warning || Pressure == EPressure::Critical
			|| (Memory.TotalPhysical > 0 && (Memory.UsedPhysical > Memory.TotalPhysical / 2 ||
				(Memory.AvailablePhysical > 0 && Memory.AvailablePhysical < Memory.TotalPhysical / 16)));
	}
	BudgetState.Observe(UpdateStart, CamDist, bPressure, LastTerrainWorkMs);
	Budget = SlonkTerrainBudget::Limits(BudgetState, BuildSlots(), MaxUploadsPerUpdate, FMath::Max(0, ParkedBudget),
		FMath::Clamp(CVarTerrainUploadMs.GetValueOnGameThread(), 0.1f, 50.f), bAdaptive);
	const int32 Uploaded = CollectFinished();
	// The land's fine tiles about the ground under the view, asked for ahead of the chunks that will need them, nearest
	// first and a few at a time, while the view is within 100 km of the ground: those within 60 km, as far as the chunks
	// fine enough to carry them reach.
	if (Params.Detail.IsValid()) { Params.Detail->PrefetchAbout(CamDir, CamDist - Params.RadiusCm, Budget.TilePrefetch, ViewFwdLocal); }
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(Slonk_TerrainSelect);
		for (int32 F = 0; F < 6; ++F)
		{
			if (Roots[F]) { Select(*Roots[F], CamLocal, CamDist, CamDir, HorizonCos); }
		}
	}
	// Publish the whole replacement in one frame. Never draw overlapping terrain generations.
	if (!PreviousSurface.IsEmpty() && Uncovered == 0 && !PendingShow.IsEmpty())
	{
		SlonkPerf::Sample(TEXT("Terrain.HandoffChunks"), PreviousSurface.Num());
		ReleasePreviousSurface();
		for (FNode* Node : PendingShow) { SetChunkVisible(*Node, true); }
	}
	PendingShow.Reset();
	// Every level of the ground about the view and the pawn asked for at once, while any of it is drawn coarser than wanted: by Select
	// alone a level is asked for only once the one over it has landed, and the ground underfoot, ten levels and more down, came
	// among the last.
	if (CVarTerrainAllLevels.GetValueOnGameThread() != 0 && CVarTerrainBuildOrder.GetValueOnGameThread() != 0 && (DetailDebt > 0 || Uncovered > 0))
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(Slonk_TerrainAllLevels);
		for (int32 F = 0; F < 6; ++F) { if (Roots[F]) { Prefetch(*Roots[F], CamLocal, -1); } }
	}
	// The ground ahead of a ship in flight, asked for after what the view needs now: every fourth update (what it asks for waits
	// behind the view's anyway), and always on the updates that let parked chunks go, so none it keeps is let go.
	// (Every face the place is near: one by an edge or a corner wants its neighbours' ground too.)
	if ((Stamp % 4) == 0 && LookAheadLocal.Num() > 0)
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(Slonk_TerrainPrefetch);
		for (int32 k = 0; k < LookAheadLocal.Num(); ++k)
		{
			for (int32 F = 0; F < 6; ++F) { if (Roots[F]) { Prefetch(*Roots[F], LookAheadLocal[k], k); } }
		}
	}
	LaunchBuilds();
	if ((Stamp % 8) == 0) { EvictParked(); }
	// Hiding a component alone retains the whole CPU mesh. Leave a small hot
	// pool for reuse and trim only detached, unused buffers, including after
	// the descent has ended. Never touch the retained handoff surface.
	int32 Trimmed = 0;
	const int32 Reserve = Budget.bTrim ? 8 : 32;
	while (bAdaptive && FreeMeshes.Num() > Reserve && Trimmed < 2)
	{
		UDynamicMeshComponent* Chunk = FreeMeshes.Pop(EAllowShrinking::No);
		Chunk->GetDynamicMesh()->SetMesh(UE::Geometry::FDynamicMesh3());
		MeshUploads.Remove(Chunk);
		EmptyMeshes.Add(Chunk);
		++Trimmed;
	}
	UpdateSolidRocks();
	LastTerrainWorkMs = (FPlatformTime::Seconds() - UpdateStart) * 1000.0;
	// The update's counts, for a trace's counter tracks and the benchmark flights' phases.
	TRACE_INT_VALUE(TEXT("Slonk/Terrain/Pending"), PendingBuilds);
	TRACE_INT_VALUE(TEXT("Slonk/Terrain/InFlight"), InFlight.Num());
	TRACE_INT_VALUE(TEXT("Slonk/Terrain/Visible"), VisibleChunks);
	TRACE_INT_VALUE(TEXT("Slonk/Terrain/Built"), BuiltChunks);
	TRACE_INT_VALUE(TEXT("Slonk/Terrain/Uploads"), Uploaded);
	TRACE_INT_VALUE(TEXT("Slonk/Terrain/Flips"), FlipsThisUpdate);
	TRACE_INT_VALUE(TEXT("Slonk/Terrain/DetailDebt"), DetailDebt);
	if (SlonkPerf::IsRecording())
	{
		SlonkPerf::Sample(TEXT("Terrain.UpdateView.ms"), LastTerrainWorkMs);
		SlonkPerf::Sample(TEXT("Terrain.BuildLimit"), Budget.Builds);
		SlonkPerf::Sample(TEXT("Terrain.UploadLimit"), Budget.Uploads);
		SlonkPerf::Sample(TEXT("Terrain.ParkedLimit"), Budget.Parked);
		SlonkPerf::Sample(TEXT("Terrain.Trimmed"), Trimmed);
		SlonkPerf::Sample(TEXT("Terrain.ResidentMeshes"), Pool.Num() - EmptyMeshes.Num());
		SlonkPerf::Sample(TEXT("Terrain.Pending"), PendingBuilds);
		SlonkPerf::Sample(TEXT("Terrain.InFlight"), InFlight.Num());
		SlonkPerf::Sample(TEXT("Terrain.Visible"), VisibleChunks);
		SlonkPerf::Sample(TEXT("Terrain.Built"), BuiltChunks);
		SlonkPerf::Sample(TEXT("Terrain.Parked"), ParkedChunks);
		SlonkPerf::Sample(TEXT("Terrain.Deepest"), DeepestVisible);
		SlonkPerf::Sample(TEXT("Terrain.Uploads"), Uploaded);
		SlonkPerf::Sample(TEXT("Terrain.Flips"), FlipsThisUpdate);
		SlonkPerf::Sample(TEXT("Terrain.DetailDebt"), DetailDebt);
	}
	if (CVarTerrainLogFlips.GetValueOnGameThread() != 0 && GetWorld())
	{
		const double Now = GetWorld()->GetTimeSeconds();
		if (Now - FlipsSince >= 2.0)
		{
			UE_LOG(LogTemp, Log, TEXT("PlanetTerrain %s: %d chunk and set flips in %.1f s, %d chunks shown, deepest %d; %d solid updates, %.1f ms in all, the longest %.1f ms, %d solid"), *GetNameSafe(GetOwner()), ChunkFlips, Now - FlipsSince, VisibleChunks, DeepestVisible,
				SolidUpdates, SolidUpdateSec * 1000.0, SolidUpdateMaxSec * 1000.0, SolidRocks);
			ChunkFlips = 0; FlipsSince = Now; SolidUpdates = 0; SolidUpdateSec = SolidUpdateMaxSec = 0.0;
		}
	}
}

double UPlanetTerrainComponent::SurfaceHeightAtWorld(const FVector& WorldPos) const
{
	if (!bConfigured) { return 0.0; }
	const FVector Dir = GetComponentTransform().InverseTransformPositionNoScale(WorldPos).GetSafeNormal();
	double Drawn;
	if (DrawnHeightAtLocalDir(Dir, Drawn)) { return Drawn; }
	return SlonkTerrain::SurfaceHeightCm(Params, Dir);
}

bool UPlanetTerrainComponent::FaceUV(const FVector& Dir, int32& OutFace, double& OutU, double& OutV)
{
	return SlonkTerrain::FaceUV(Dir, OutFace, OutU, OutV);
}

bool UPlanetTerrainComponent::DrawnHeightAtLocalDir(const FVector& DirLocal, double& OutHeightCm) const
{
	int32 Face; double U, V;
	if (!bConfigured || !bTerrainVisible || !FaceUV(DirLocal, Face, U, V) || !Roots[Face]) { return false; }
	// Keep ground queries on the same surface as the renderer until the atomic handoff.
	for (const FRetainedChunk& Chunk : PreviousSurface)
	{
		if (Chunk.Face != Face || Chunk.Steps <= 0 || Chunk.Heights.Num() != (Chunk.Steps + 1) * (Chunk.Steps + 1)) { continue; }
		const int64 Cells = (int64)1 << Chunk.Depth;
		auto Index = [Cells](double T) { return FMath::Clamp((int64)FMath::FloorToDouble((T + 1.) * .5 * Cells), (int64)0, Cells - 1); };
		if (Index(U) != Chunk.X || Index(V) != Chunk.Y) { continue; }
		OutHeightCm = GridHeightAt(Chunk.Heights, Chunk.Steps, Chunk.Depth, Chunk.X, Chunk.Y, U, V);
		return true;
	}
	// Down the quadtree under (U, V) to the deepest chunk on screen there.
	const FNode* Best = nullptr;
	for (const FNode* N = Roots[Face].Get(); N;)
	{
		if (N->Mesh && N->bReady && N->Mesh->IsVisible() && N->Heights.Num() == (N->HeightSteps + 1) * (N->HeightSteps + 1) && N->HeightSteps > 0) { Best = N; }
		const double Cells = (double)((int64)1 << (N->Depth + 1));
		const int64 CX = FMath::Clamp((int64)FMath::FloorToDouble((U + 1.0) * 0.5 * Cells), (int64)0, (int64)Cells - 1);
		const int64 CY = FMath::Clamp((int64)FMath::FloorToDouble((V + 1.0) * 0.5 * Cells), (int64)0, (int64)Cells - 1);
		const int64 k = (CX - N->X * 2) + 2 * (CY - N->Y * 2);
		N = (k >= 0 && k < 4) ? N->Children[k].Get() : nullptr;
	}
	if (!Best) { return false; }
	OutHeightCm = GridHeightAt(Best->Heights, Best->HeightSteps, Best->Depth, Best->X, Best->Y, U, V);
	return true;
}

double UPlanetTerrainComponent::GridHeightAt(const TArray<float>& Heights, int32 Steps, int32 Depth, int64 X, int64 Y, double U, double V)
{
	// The chunk's grid is uniform in (U, V); the cell's two triangles split along the (i+1, j)-(i, j+1) diagonal.
	const int32 GW = Steps + 1;
	const double Cells = (double)((int64)1 << Depth);
	const double Wd = 2.0 / Cells, U0 = -1.0 + Wd * X, V0 = -1.0 + Wd * Y;
	const double Fu = FMath::Clamp((U - U0) / Wd, 0.0, 1.0) * Steps, Fv = FMath::Clamp((V - V0) / Wd, 0.0, 1.0) * Steps;
	const int32 i = FMath::Min((int32)Fu, Steps - 1), j = FMath::Min((int32)Fv, Steps - 1);
	const double fx = Fu - i, fy = Fv - j;
	const float* H = Heights.GetData();
	const double hA = H[j * GW + i], hB = H[j * GW + i + 1], hC = H[(j + 1) * GW + i], hD = H[(j + 1) * GW + i + 1];
	return (fx + fy <= 1.0) ? hA + fx * (hB - hA) + fy * (hC - hA) : hD + (1.0 - fx) * (hC - hD) + (1.0 - fy) * (hB - hD);
}

bool UPlanetTerrainComponent::ChunkAt(const FVector& Dir, int32 Depth, int32& OutFace, int64& OutX, int64& OutY)
{
	double U, V;
	if (!FaceUV(Dir, OutFace, U, V)) { return false; }
	const double Cells = (double)((int64)1 << Depth);
	OutX = FMath::Clamp((int64)FMath::FloorToDouble((U + 1.0) * 0.5 * Cells), (int64)0, (int64)Cells - 1);
	OutY = FMath::Clamp((int64)FMath::FloorToDouble((V + 1.0) * 0.5 * Cells), (int64)0, (int64)Cells - 1);
	return true;
}

void UPlanetTerrainComponent::BuildChunkScatterForTest(const FPlanetTerrainParams& P, const FScatterSettings& S, int32 Face, int32 Depth, int64 X, int64 Y, int32 Steps,
	TArray<FTransform> (&OutPlanetLocal)[SlonkScatter::NumMeshes], TArray<double> (&OutDrawnHeightCm)[SlonkScatter::NumMeshes], FVector* OutOrigin, TArray<float>* OutTreeCover,
	TArray<float>* OutMark, double* OutSkirtCm, TArray<float> (*OutCustom)[SlonkScatter::NumMeshes], double* OutBuiltEdgeCm, TArray<float>* OutSlope)
{
	FBuildResult R;
	BuildChunk(P, S, SlonkScatter::FMoteSettings(), Face, Depth, X, Y, Steps, R);
	if (OutOrigin) { *OutOrigin = R.Origin; }
	if (OutMark && R.Mesh)
	{
		// The mark the material reads at each of the grid's vertices: the lineae's, or on a world with a geology of its
		// own that geology's; or, on one with neither whose land is shaped by its water, how the ground lies (under nought).
		const FDynamicMeshUVOverlay* UV3 = R.Mesh->Attributes()->GetUVLayer(3);
		const int32 GridVerts = (R.Steps + 1) * (R.Steps + 1);
		for (int32 i = 0; i < GridVerts && UV3->IsElement(i); ++i) { OutMark->Add(UV3->GetElement(i).X); }
	}
	if (OutSkirtCm && R.Mesh)
	{
		// How far the skirt hangs: the first of its vertices (they follow the grid's) under the grid's first.
		const int32 GridVerts = (R.Steps + 1) * (R.Steps + 1);
		*OutSkirtCm = R.Mesh->IsVertex(GridVerts) ? FVector::Dist(R.Mesh->GetVertex(0), R.Mesh->GetVertex(GridVerts)) : 0.0;
	}
	if (OutSlope && R.Mesh)
	{
		const FDynamicMeshUVOverlay* UV0 = R.Mesh->Attributes()->GetUVLayer(0);
		const int32 GridVerts = (R.Steps + 1) * (R.Steps + 1);
		for (int32 i = 0; i < GridVerts && UV0->IsElement(i); ++i) { OutSlope->Add(UV0->GetElement(i).Y); }
	}
	if (OutTreeCover && R.Mesh)
	{
		// The grid's vertices come first, one UV element each, before the skirt's.
		const FDynamicMeshUVOverlay* UV3 = R.Mesh->Attributes()->GetUVLayer(3);
		const int32 GridVerts = (R.Steps + 1) * (R.Steps + 1);
		for (int32 i = 0; i < GridVerts && UV3->IsElement(i); ++i) { OutTreeCover->Add(UV3->GetElement(i).Y); }
	}
	for (int32 K = 0; K < SlonkScatter::NumMeshes; ++K)
	{
		for (const FTransform& T : R.Scatter.Transforms[K])
		{
			FTransform W = T;
			W.AddToTranslation(R.Origin);
			OutPlanetLocal[K].Add(W);
			int32 F; double U, V;
			FaceUV(W.GetLocation().GetSafeNormal(), F, U, V);
			OutDrawnHeightCm[K].Add(GridHeightAt(R.Heights, R.Steps, Depth, X, Y, U, V));
		}
		if (OutCustom) { (*OutCustom)[K].Append(R.Scatter.Custom[K]); }
	}
	if (OutBuiltEdgeCm) { *OutBuiltEdgeCm = R.EdgeCm; }
}

void UPlanetTerrainComponent::BuildChunkMotesForTest(const FPlanetTerrainParams& P, const FScatterSettings& S, const SlonkScatter::FMoteSettings& M, int32 Face, int32 Depth, int64 X, int64 Y,
	int32 Steps, TArray<FTransform>& OutPlanetLocal, TArray<float>& OutCustom, TArray<double>& OutDrawnHeightCm, FVector* OutOrigin)
{
	FBuildResult R;
	BuildChunk(P, S, M, Face, Depth, X, Y, Steps, R);
	if (OutOrigin) { *OutOrigin = R.Origin; }
	OutCustom.Append(R.Fauna.MoteCustom);
	for (const FTransform& T : R.Fauna.Motes)
	{
		FTransform W = T;
		W.AddToTranslation(R.Origin);
		OutPlanetLocal.Add(W);
		int32 F; double U, V;
		FaceUV(W.GetLocation().GetSafeNormal(), F, U, V);
		OutDrawnHeightCm.Add(GridHeightAt(R.Heights, R.Steps, Depth, X, Y, U, V));
	}
}

void UPlanetTerrainComponent::BuildChunkHeightsForTest(const FPlanetTerrainParams& P, int32 Face, int32 Depth, int64 X, int64 Y, int32 Steps, TArray<float>& OutHeights, int32 CoarseSlope, double StructureSpacingCm, double* OutSkirtCm, int32* OutExact)
{
	// The ground alone: nothing placed on it.
	FScatterSettings Bare;
	Bare.bEnabled = false;
	FBuildResult R;
	BuildChunk(P, Bare, SlonkScatter::FMoteSettings(), Face, Depth, X, Y, Steps, R, CoarseSlope, StructureSpacingCm);
	if (OutSkirtCm)
	{
		const int32 GridVerts = (Steps + 1) * (Steps + 1);
		*OutSkirtCm = R.Mesh && R.Mesh->IsVertex(GridVerts) ? FVector::Dist(R.Mesh->GetVertex(0), R.Mesh->GetVertex(GridVerts)) : 0.0;
	}
	if (OutExact) { *OutExact = R.StructureExact; }
	OutHeights = MoveTemp(R.Heights);
}

double UPlanetTerrainComponent::ChunkHeightAtForTest(const TArray<float>& Heights, int32 Steps, int32 Depth, int64 X, int64 Y, const FVector& Dir)
{
	int32 F; double U, V;
	FaceUV(Dir.GetSafeNormal(), F, U, V);
	return GridHeightAt(Heights, Steps, Depth, X, Y, U, V);
}

void UPlanetTerrainComponent::BuildChunkWaterForTest(const FPlanetTerrainParams& P, int32 Face, int32 Depth, int64 X, int64 Y, int32 Steps, TArray<FVector>& OutDirs, TArray<FVector3f>& OutWater)
{
	FScatterSettings Bare;
	Bare.bEnabled = false;
	FBuildResult R;
	BuildChunk(P, Bare, SlonkScatter::FMoteSettings(), Face, Depth, X, Y, Steps, R);
	OutDirs.Reset(); OutWater.Reset();
	if (!R.Mesh) { return; }
	const FDynamicMeshAttributeSet* A = R.Mesh->Attributes();
	for (int32 V = 0; V < (Steps + 1) * (Steps + 1); ++V)
	{
		OutDirs.Add((R.Origin + R.Mesh->GetVertex(V)).GetSafeNormal());
		OutWater.Add(FVector3f(A->PrimaryColors()->GetElement(V).Y, A->GetUVLayer(7)->GetElement(V).Y, A->GetUVLayer(5)->GetElement(V).Y));
	}
}

uint32 UPlanetTerrainComponent::ChunkBuildCrcForTest(const FPlanetTerrainParams& P, const FScatterSettings& S, int32 Face, int32 Depth, int64 X, int64 Y, int32 Steps,
	const SlonkScatter::FMoteSettings* Motes)
{
	FBuildResult R;
	BuildChunk(P, S, Motes ? *Motes : SlonkScatter::FMoteSettings(), Face, Depth, X, Y, Steps, R);
	uint32 Crc = 0;
	auto Add = [&Crc](const void* Data, int32 Bytes) { if (Bytes > 0) { Crc = FCrc::MemCrc32(Data, Bytes, Crc); } };
	// Field by field, so no padding reaches the CRC.
	auto AddVec = [&Add](const FVector& V) { const double D[3] = { V.X, V.Y, V.Z }; Add(D, sizeof(D)); };
	AddVec(R.Origin);
	Add(&R.EdgeCm, sizeof(R.EdgeCm));
	Add(R.Heights.GetData(), R.Heights.Num() * sizeof(float));
	if (R.Mesh)
	{
		const FDynamicMesh3& M = *R.Mesh;
		for (const int32 V : M.VertexIndicesItr()) { AddVec(M.GetVertex(V)); }
		for (const int32 T : M.TriangleIndicesItr()) { const FIndex3i Tri = M.GetTriangle(T); const int32 I[3] = { Tri.A, Tri.B, Tri.C }; Add(I, sizeof(I)); }
		const FDynamicMeshAttributeSet* A = M.Attributes();
		if (const FDynamicMeshNormalOverlay* NO = A->PrimaryNormals()) { for (const int32 E : NO->ElementIndicesItr()) { const FVector3f N = NO->GetElement(E); const float F[3] = { N.X, N.Y, N.Z }; Add(F, sizeof(F)); } }
		for (int32 L = 0; L < A->NumUVLayers(); ++L)
		{
			const FDynamicMeshUVOverlay* UV = A->GetUVLayer(L);
			// (The land model's layers (UV4, UV5: its rivers and salt; UV6: its coasts; UV7: its reeds and the still water's edge) only where they carry one: a chunk with none builds as it did before
			// they were added.)
			if (L >= 4)
			{
				bool bAny = false;
				for (const int32 E : UV->ElementIndicesItr()) { const FVector2f U = UV->GetElement(E); bAny |= L == 4 ? (U.X != 1.0e4f || U.Y != 0.f) : (U.X != 0.f || U.Y != 0.f); }
				if (!bAny) { continue; }
			}
			for (const int32 E : UV->ElementIndicesItr()) { const FVector2f U = UV->GetElement(E); const float F[2] = { U.X, U.Y }; Add(F, sizeof(F)); }
		}
		if (const FDynamicMeshColorOverlay* CO = A->PrimaryColors()) { for (const int32 E : CO->ElementIndicesItr()) { const FVector4f C = CO->GetElement(E); const float F[4] = { C.X, C.Y, C.Z, C.W }; Add(F, sizeof(F)); } }
	}
	for (int32 K = 0; K < SlonkScatter::NumMeshes; ++K)
	{
		for (const FTransform& T : R.Scatter.Transforms[K])
		{
			AddVec(T.GetTranslation());
			const FQuat Q = T.GetRotation();
			const double D[4] = { Q.X, Q.Y, Q.Z, Q.W };
			Add(D, sizeof(D));
			AddVec(T.GetScale3D());
		}
		Add(R.Scatter.Custom[K].GetData(), R.Scatter.Custom[K].Num() * sizeof(float));
		for (const FTransform& T : R.Scatter.Solids[K]) { AddVec(T.GetTranslation()); }
	}
	return Crc;
}

FPlanetTerrainSample UPlanetTerrainComponent::SampleAtWorld(const FVector& WorldPos, double MinWavelengthCm) const
{
	if (!bConfigured) { return FPlanetTerrainSample(); }
	const FVector Local = GetComponentTransform().InverseTransformPositionNoScale(WorldPos);
	return SlonkTerrain::Sample(Params, Local.GetSafeNormal(), MinWavelengthCm);
}

void UPlanetTerrainComponent::LogWaterSide(const FVector& DirIn, double RadiusCm) const
{
	if (!bConfigured) { return; }
	const FVector Dir = DirIn.GetSafeNormal();
	const FVector E1 = FVector::CrossProduct(Dir, FMath::Abs(Dir.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal(), E2 = FVector::CrossProduct(Dir, E1);
	for (int32 k = 0; k <= 8; ++k)
	{
		const double A = UE_DOUBLE_TWO_PI * (k - 1) / 8.0;
		const FVector D = k == 0 ? Dir : (Dir + (E1 * FMath::Cos(A) + E2 * FMath::Sin(A)) * (RadiusCm / Params.RadiusCm)).GetSafeNormal();
		FPlanetTerrainSample Fine, Coarse;
		{
			SlonkLand::FWaitForDetailTiles Wait;
			Fine = SlonkTerrain::Sample(Params, D, 100.0);
		}
		{
			SlonkLand::FNoDetailTiles NoTiles;
			Coarse = SlonkTerrain::Sample(Params, D, 500.0);
		}
		double Trees = 0.0, Reeds = 0.0;
		SlonkScatter::PlantsOfSample(Params, D, Fine, Trees, Reeds);
		// (And the structure alone, as the chunks of three levels read it, a fine one, a middling and a coarse.)
		FString Levels;
		for (const double Wl : { 250.0, 2500.0, 25000.0 })
		{
			const FPlanetTerrainSample Sl = SlonkTerrain::SampleStructure(Params, D, Wl);
			Levels += FString::Printf(TEXT(" [%.0f m: %s %.2f m, reeds' ground %.2f]"), Wl / 100.0, Sl.bWater ? TEXT("water") : TEXT("land"), Sl.HeightCm / 100.0, Sl.Marsh);
		}
		const double Rain = Params.Land.IsValid() ? Params.Land->RainAt(D) : 1.0;
		UE_LOG(LogTemp, Log, TEXT("Terrain water side %s: %s ground %.2f m, the water beside %.2f m, held %.2f, salt %.2f, woods' band %.2f, reeds' ground %.2f, salt water or ground %.2f, wet %.2f (the winds' rain %.2f of the median), slope %.2f; trees %.2f, reeds %.2f; coarser without the tiles: %s ground %.2f m, the water beside %.2f m, band %.2f, reeds %.2f;%s"),
			k == 0 ? TEXT("here") : *FString::Printf(TEXT("%.0f deg %.0f m"), FMath::RadiansToDegrees(A), RadiusCm / 100.0), Fine.bWater ? TEXT("water,") : TEXT("land,"), Fine.HeightCm / 100.0, Fine.ShoreCm / 100.0,
			Fine.Held, Fine.Salt, Fine.Bank, Fine.Marsh, Fine.Brackish, Fine.Wet, Rain, Fine.Slope, Trees, Reeds, Coarse.bWater ? TEXT("water,") : TEXT("land,"), Coarse.HeightCm / 100.0, Coarse.ShoreCm / 100.0, Coarse.Bank, Coarse.Marsh, *Levels);
	}
}

void UPlanetTerrainComponent::LogAhead(const FVector& DirIn, const FVector& Along, double LengthCm, double StepCm) const
{
	if (!bConfigured) { return; }
	SlonkLand::FWaitForDetailTiles Wait;
	const FVector Dir = DirIn.GetSafeNormal();
	const FVector T = FVector::VectorPlaneProject(Along, Dir).GetSafeNormal();
	if (T.IsNearlyZero()) { return; }
	const int32 Num = FMath::Clamp(FMath::FloorToInt32(LengthCm / FMath::Max(StepCm, 10.0)), 1, 400);
	for (int32 k = 0; k <= Num; ++k)
	{
		const double Off = k * LengthCm / Num;
		const FPlanetTerrainSample S = SlonkTerrain::Sample(Params, (Dir + T * (Off / Params.RadiusCm)).GetSafeNormal(), StepCm);
		UE_LOG(LogTemp, Log, TEXT("Terrain ahead %.1f m: %s ground %.2f m, water at %.2f m, %.2f half-widths across river %u (%.2f of its bed%s), slope %.3f, canyon %.2f, wet %.2f, salt %.2f, rock %.2f, a kind's shapes %.2f"), Off / 100.0,
			S.bWater ? TEXT("water,") : TEXT("land,"), S.HeightCm / 100.0, S.WaterCm / 100.0, S.RiverS, (uint32)S.RiverStem, S.River, S.bModelRiver ? TEXT(", its water") : TEXT(""), S.Slope, S.Canyon, S.Wet, S.Salt, S.Rock, S.Geo);
	}
}

void UPlanetTerrainComponent::LogSteepest(const FVector& DirIn, double RadiusCm) const
{
	if (!bConfigured) { return; }
	SlonkLand::FWaitForDetailTiles Wait;
	const FVector Dir = DirIn.GetSafeNormal();
	const FVector E1 = FVector::CrossProduct(FMath::Abs(Dir.Z) < 0.99 ? FVector::ZAxisVector : FVector::XAxisVector, Dir).GetSafeNormal(), E2 = FVector::CrossProduct(Dir, E1);
	const double StepCm = 2000.0;
	const int32 Ng = FMath::Clamp(FMath::RoundToInt32(2.0 * RadiusCm / StepCm) + 1, 3, 601);
	const double Half = 0.5 * (Ng - 1) * StepCm;
	FPlanetTerrainParams NoTiles = Params, NoValleys = Params;
	NoTiles.Detail.Reset();
	NoValleys.Detail.Reset();
	NoValleys.bSmallValleys = false;
	TArray<double> Ht, Hn, Hb;
	Ht.SetNumUninitialized(Ng * Ng); Hn.SetNumUninitialized(Ng * Ng); Hb.SetNumUninitialized(Ng * Ng);
	auto DirAtG = [&](int32 i, int32 j) { return (Dir + (E1 * (i * StepCm - Half) + E2 * (j * StepCm - Half)) / Params.RadiusCm).GetSafeNormal(); };
	ParallelFor(Ng, [&](int32 j)
	{
		SlonkLand::FWaitForDetailTiles WaitHere;
		for (int32 i = 0; i < Ng; ++i)
		{
			const FVector D = DirAtG(i, j);
			const int32 k = j * Ng + i;
			Ht[k] = SlonkTerrain::SampleStructure(Params, D, 2.0 * StepCm).HeightCm;
			Hn[k] = SlonkTerrain::SampleStructure(NoTiles, D, 2.0 * StepCm).HeightCm;
			Hb[k] = SlonkTerrain::SampleStructure(NoValleys, D, 2.0 * StepCm).HeightCm;
		}
	});
	auto SlopeOf = [&](const TArray<double>& H, int32 k) { return FMath::Sqrt(FMath::Square(H[k + 1] - H[k - 1]) + FMath::Square(H[k + Ng] - H[k - Ng])) / (2.0 * StepCm); };
	struct FSteep { double S; int32 i, j; };
	TArray<FSteep> Steep;
	int32 Over33[3] = { 0, 0, 0 }, Over45[3] = { 0, 0, 0 };
	for (int32 j = 1; j < Ng - 1; ++j)
	{
		for (int32 i = 1; i < Ng - 1; ++i)
		{
			const int32 k = j * Ng + i;
			const double S[3] = { SlopeOf(Ht, k), SlopeOf(Hn, k), SlopeOf(Hb, k) };
			for (int32 c = 0; c < 3; ++c) { Over33[c] += S[c] > 0.65 ? 1 : 0; Over45[c] += S[c] > 1.0 ? 1 : 0; }
			if (S[0] > 0.65) { Steep.Add({ S[0], i, j }); }
		}
	}
	Steep.Sort([](const FSteep& A, const FSteep& B) { return A.S > B.S; });
	UE_LOG(LogTemp, Log, TEXT("Terrain steep: of %d points every 20 m within %.1f km, steeper than 33 / 45 degrees: %d / %d as drawn, %d / %d without the fine tiles, %d / %d without small valleys (x east-ish, y north-ish, km)"),
		(Ng - 2) * (Ng - 2), RadiusCm / 1.0e5, Over33[0], Over45[0], Over33[1], Over45[1], Over33[2], Over45[2]);
	// (The steepest, each 300 m or more from those reported before it: against those alone, so a place passed over for one
	// reported does not hide others further on down a hillside, and at most ten looks a place.)
	TArray<int32, TInlineAllocator<10>> Shown;
	for (int32 s = 0; s < Steep.Num() && Shown.Num() < 10; ++s)
	{
		const FSteep& St = Steep[s];
		bool bNear = false;
		for (const int32 t : Shown) { bNear |= FMath::Abs(Steep[t].i - St.i) + FMath::Abs(Steep[t].j - St.j) < 15; }
		if (bNear) { continue; }
		Shown.Add(s);
		const FVector D = DirAtG(St.i, St.j);
		const FPlanetTerrainSample Sm = SlonkTerrain::SampleStructure(Params, D, 2.0 * StepCm);
		FLandWater Lw;
		if (Params.Land.IsValid() && Params.Land->HasWater()) { Lw = Params.Land->WaterAt(D, 2.0 * StepCm, Hb[St.j * Ng + St.i]); }
		double Cv = 0.0;
		const double Td = Params.Detail.IsValid() ? Params.Detail->At(D, 2.0 * StepCm, Cv) : 0.0;
		// (Across it, down its slope: the land every 20 m, as drawn / without the tiles / without small valleys.)
		const int32 k = St.j * Ng + St.i;
		const FVector2D Down = FVector2D(Ht[k + 1] - Ht[k - 1], Ht[k + Ng] - Ht[k - Ng]).GetSafeNormal();
		FString Line;
		for (int32 d = -6; d <= 6; ++d)
		{
			const int32 ii = FMath::Clamp(FMath::RoundToInt32(St.i + d * Down.X), 0, Ng - 1), jj = FMath::Clamp(FMath::RoundToInt32(St.j + d * Down.Y), 0, Ng - 1);
			const int32 kk = jj * Ng + ii;
			Line += FString::Printf(TEXT(" %.0f/%.0f/%.0f"), Ht[kk] / 100.0, Hn[kk] / 100.0, Hb[kk] / 100.0);
		}
		UE_LOG(LogTemp, Log, TEXT("Terrain steep:   at (%.2f, %.2f): slope %.2f (%.2f without the tiles, %.2f without small valleys); banks %.2f, shore %.2f (level %.0f m), held %.2f, tiles %.3f (cover %.2f), rock %.2f, wet %.2f; up its slope every 20 m (m, drawn/no tiles/no small valleys):%s"),
			(St.i * StepCm - Half) / 1.0e5, (St.j * StepCm - Half) / 1.0e5, St.S, SlopeOf(Hn, k), SlopeOf(Hb, k), Lw.Banks, Lw.ShoreW, Lw.ShoreCm / 100.0, Sm.Held, Td, Cv, Sm.Rock, Sm.Wet, *Line);
	}
}

void UPlanetTerrainComponent::LogSeams(const FVector& DirIn, double RadiusCm) const
{
	if (!bConfigured) { return; }
	const FVector Dir = DirIn.GetSafeNormal();
	const double R = Params.RadiusCm;
	// Every chunk on screen near there (the deepest under each place is the one drawn).
	TArray<const FNode*> Drawn, Stack;
	for (const TUniquePtr<FNode>& Root : Roots) { if (Root) { Stack.Add(Root.Get()); } }
	while (Stack.Num() > 0)
	{
		const FNode* N = Stack.Pop();
		if (FVector::Dist(N->Centre * R, Dir * R) > RadiusCm + N->EdgeCm) { continue; }
		if (N->Mesh && N->bReady && N->Mesh->IsVisible() && N->HeightSteps > 0 && N->Heights.Num() == (N->HeightSteps + 1) * (N->HeightSteps + 1)) { Drawn.Add(N); continue; }
		for (const TUniquePtr<FNode>& C : N->Children) { if (C) { Stack.Add(C.Get()); } }
	}
	struct FSeam { const FNode* Fine; const FNode* Coarse; int32 Side; double Mean, Most, Over; FVector At; };
	TArray<FSeam> Seams;
	for (const FNode* N : Drawn)
	{
		const double Cells = (double)((int64)1 << N->Depth), Wd = 2.0 / Cells;
		const int32 St = N->HeightSteps;
		for (int32 Side = 0; Side < 4; ++Side)
		{
			const double Um = -1.0 + Wd * (N->X + (Side == 0 ? -0.01 : Side == 1 ? 1.01 : 0.5)), Vm = -1.0 + Wd * (N->Y + (Side == 2 ? -0.01 : Side == 3 ? 1.01 : 0.5));
			// (Over the edge of the cube's face, the chunk beside it is another face's, with rows and columns of its own.)
			const bool bOver = FMath::Abs(Um) >= 1.0 || FMath::Abs(Vm) >= 1.0;
			int32 Fo = N->Face;
			double Uo = Um, Vo = Vm;
			if (bOver && !FaceUV(CubeDir(N->Face, Um, Vm), Fo, Uo, Vo)) { continue; }
			const FNode* Other = nullptr;
			for (const FNode* O : Drawn)
			{
				const double Wo = 2.0 / (double)((int64)1 << O->Depth);
				if (O != N && O->Face == Fo && (O->Depth < N->Depth || (O->Depth == N->Depth && (bOver ? Fo > N->Face : Side == 1 || Side == 3))) && Uo >= -1.0 + Wo * O->X && Uo < -1.0 + Wo * (O->X + 1) && Vo >= -1.0 + Wo * O->Y && Vo < -1.0 + Wo * (O->Y + 1)) { Other = O; }
			}
			if (!Other) { continue; }
			FSeam S{ N, Other, Side, 0.0, 0.0, 0.0, FVector::ZeroVector };
			for (int32 i = 0; i <= St; ++i)
			{
				const int32 a = Side == 0 ? 0 : Side == 1 ? St : i, b = Side == 2 ? 0 : Side == 3 ? St : i;
				const double U = -1.0 + Wd * (N->X + (double)a / St), V = -1.0 + Wd * (N->Y + (double)b / St);
				double Uq = U, Vq = V;
				if (bOver)
				{
					// (A ten-thousandth of a cell past the edge, so it is read on the other's face.)
					const double Past = 1.0e-4 * Wd / St;
					int32 Fq = 0;
					FaceUV(CubeDir(N->Face, U + (Side == 0 ? -Past : Side == 1 ? Past : 0.0), V + (Side == 2 ? -Past : Side == 3 ? Past : 0.0)), Fq, Uq, Vq);
					// (At one of the cube's corners the end of the edge may be read on the third face there.)
					if (Fq != Fo) { continue; }
				}
				const double D = N->Heights[b * (St + 1) + a] - GridHeightAt(Other->Heights, Other->HeightSteps, Other->Depth, Other->X, Other->Y, Uq, Vq);
				S.Mean += D / (St + 1);
				if (FMath::Abs(D) > FMath::Abs(S.Most) || i == 0) { S.Most = D; S.At = CubeDir(N->Face, U, V); }
				S.Over += FMath::Abs(D) > 30.0 ? 1.0 / (St + 1) : 0.0;
			}
			Seams.Add(S);
		}
	}
	Seams.Sort([](const FSeam& A, const FSeam& B) { return A.Over != B.Over ? A.Over > B.Over : FMath::Abs(A.Most) > FMath::Abs(B.Most); });
	UE_LOG(LogTemp, Log, TEXT("Terrain seams: %d chunks drawn within %.0f m, %d edges they share, %d of them over an edge between two of the cube's faces"), Drawn.Num(), RadiusCm / 100.0, Seams.Num(),
		(int32)Algo::CountIf(Seams, [](const FSeam& S) { return S.Fine->Face != S.Coarse->Face; }));
	for (int32 q = 0; q < FMath::Min(Seams.Num(), 12); ++q)
	{
		const FSeam& S = Seams[q];
		FString Why;
		SlonkLand::FWaitForDetailTiles Wait;
		for (const FNode* N : { S.Fine, S.Coarse })
		{
			const double Wl = R * UE_DOUBLE_PI / ((double)((int64)1 << N->Depth) * N->HeightSteps);	// (BuildChunk's)
			const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(Params, S.At, Wl), B = SlonkTerrain::Sample(Params, S.At, Wl);
			Why += FString::Printf(TEXT(" [level %d, cells %.2f m: structure %.2f m, refined %.2f m, slope %.2f, rock %.2f, laid %.2f, shore %.2f m%s]"), N->Depth, Wl / 200.0, A.HeightCm / 100.0, B.HeightCm / 100.0, B.Slope, B.Rock, B.Laid, B.ShoreCm / 100.0, B.bWater ? TEXT(", water") : TEXT(""));
		}
		UE_LOG(LogTemp, Log, TEXT("Terrain seam %d: %.0f m off, level %d against %d, side %d, the finer higher by %.0f cm on the mean and %.0f cm at the most, over 30 cm along %.0f%% of it; there:%s"),
			q, FVector::Dist(S.At * R, Dir * R) / 100.0, S.Fine->Depth, S.Coarse->Depth, S.Side, S.Mean, S.Most, 100.0 * S.Over, *Why);
	}
}

void UPlanetTerrainComponent::LogSampleCost(const FVector& DirIn, int32 Depth) const
{
	if (!bConfigured) { return; }
	// The chunk at that depth under the direction: its grid's directions with the build's margin, as BuildChunk lays them.
	int32 Face; int64 X, Y;
	if (!ChunkAt(DirIn.GetSafeNormal(), Depth, Face, X, Y)) { return; }
	const int32 Steps = FMath::Clamp(GridSteps, 8, 128), Margin = 2, W = Steps + 1 + 2 * Margin;
	const double Cells = (double)((int64)1 << Depth);
	TArray<FVector> Dirs;
	Dirs.SetNumUninitialized(W * W);
	for (int32 j = 0; j < W; ++j)
	{
		for (int32 i = 0; i < W; ++i)
		{
			Dirs[j * W + i] = CubeDir(Face, -1.0 + 2.0 * (X + (double)(i - Margin) / Steps) / Cells, -1.0 + 2.0 * (Y + (double)(j - Margin) / Steps) / Cells);
		}
	}
	// (atan2 of the cross and dot products, as BuildChunk's: at the fine levels the dot rounds to 1 and acos to 0.)
	const FVector Ca = Dirs[W / 2 * W + W / 2], Cb = Dirs[W / 2 * W + W / 2 + 1];
	const double CellCm = FMath::Atan2(FVector::CrossProduct(Ca, Cb).Size(), FVector::DotProduct(Ca, Cb)) * Params.RadiusCm;
	const double MinW = Params.RadiusCm * UE_DOUBLE_PI / (Cells * Steps);	// (BuildChunk's: two of the level's widest cells)
	// The land's fine tiles made first (a build waits for them), so every run reads the same land.
	SlonkLand::FWaitForDetailTiles Wait;
	{
		// (And which of a sample's marks of something sharp (SlonkTerrain::IsSharpSample) are set over the chunk: where they are,
		// the deep levels' structure lattice samples every vertex.)
		int32 Marks[17] = {}, Sharp = 0;
		for (const FVector& D : Dirs)
		{
			const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(Params, D, MinW);
			const bool Fl[17] = { S.bWater, S.bModelRiver, S.River > 0.f, S.Bank > 0.f, S.Held > 0.f, S.Laid > 0.f, S.Salt > 0.f, S.Marsh > 0.f, S.Sheltered > 0.f, S.ShoreCm != 0.0,
				S.Canyon > 0.f, S.Wall > 0.f, S.CutCm != 0.f, S.Badland > 0.f, S.Linea > 0.f, S.Geo > 0.f, S.RiverS < 1.0e4f };
			for (int32 f = 0; f < 17; ++f) { Marks[f] += Fl[f] ? 1 : 0; }
			Sharp += SlonkTerrain::IsSharpSample(S, Params.Lineae <= 0.f) ? 1 : 0;
		}
		const TCHAR* Names[17] = { TEXT("water"), TEXT("model river"), TEXT("river"), TEXT("bank"), TEXT("held"), TEXT("laid"), TEXT("salt"), TEXT("marsh"), TEXT("sheltered"), TEXT("shore"),
			TEXT("canyon"), TEXT("wall"), TEXT("cut"), TEXT("badland"), TEXT("linea"), TEXT("geo"), TEXT("river s") };
		FString Line;
		for (int32 f = 0; f < 17; ++f) { if (Marks[f] > 0) { Line += FString::Printf(TEXT(" %s %d"), Names[f], Marks[f]); } }
		UE_LOG(LogTemp, Log, TEXT("Terrain cost: chunk f%d d%d: %d of %d samples sharp; marked:%s"), Face, Depth, Sharp, Dirs.Num(), *Line);
	}
	// Each part of the land taken away in turn: what a structure sample costs on this one thread without it.
	FPlanetTerrainParams NoTiles = Params, NoValleys = Params, NoModel = Params, Bare = Params;
	NoTiles.Detail.Reset();
	NoValleys.bSmallValleys = false;
	NoModel.Land.Reset(); NoModel.Detail.Reset();
	Bare.Land.Reset(); Bare.Detail.Reset(); Bare.bSmallValleys = false;
	auto Time = [&](const FPlanetTerrainParams& P, int32 Repeat)
	{
		double Sum = 0.0;
		const double T0 = FPlatformTime::Seconds();
		for (int32 r = 0; r < Repeat; ++r) { for (const FVector& D : Dirs) { Sum += SlonkTerrain::SampleStructure(P, D, MinW).HeightCm; } }
		const double Us = (FPlatformTime::Seconds() - T0) * 1.0e6 / (Repeat * Dirs.Num());
		return FVector2D(Us, Sum);
	};
	const FVector2D Full = Time(Params, 2), Tiles = Time(NoTiles, 2), Valleys = Time(NoValleys, 2), Model = Time(NoModel, 2), BareT = Time(Bare, 2);
	double FullSample = 0.0;
	{
		const double T0 = FPlatformTime::Seconds();
		for (const FVector& D : Dirs) { FullSample += SlonkTerrain::Sample(Params, D, MinW).HeightCm; }
		FullSample = (FPlatformTime::Seconds() - T0) * 1.0e6 / Dirs.Num();
	}
	UE_LOG(LogTemp, Log, TEXT("Terrain cost: chunk f%d d%d (%lld,%lld), cells %.1f m, %d samples on one thread: a structure sample %.2f us (%.1f ms a chunk); without the fine tiles %.2f, without small valleys and gullies %.2f, without the land model %.2f, without all three %.2f; a whole sample (slope and refinement) %.2f us"),
		Face, Depth, X, Y, CellCm / 100.0, Dirs.Num(), Full.X, Full.X * Dirs.Num() / 1000.0, Tiles.X, Valleys.X, Model.X, BareT.X, FullSample);
	// The land model's own calls a structure sample makes, each alone over the same directions (at the heights the samples
	// gave), us a call: which of them the land model's share is.
	if (Params.Land.IsValid())
	{
		const FLandModel& L = *Params.Land;
		TArray<double> Hs;
		Hs.SetNumUninitialized(Dirs.Num());
		for (int32 k = 0; k < Dirs.Num(); ++k) { Hs[k] = SlonkTerrain::SampleStructure(Params, Dirs[k], MinW).HeightCm; }
		double Sink = 0.0;
		auto Each = [&](TFunctionRef<double(int32)> Call)
		{
			const double T0 = FPlatformTime::Seconds();
			for (int32 r = 0; r < 2; ++r) { for (int32 k = 0; k < Dirs.Num(); ++k) { Sink += Call(k); } }
			return (FPlatformTime::Seconds() - T0) * 1.0e6 / (2 * Dirs.Num());
		};
		const double UsDelta = Each([&](int32 k) { return L.DeltaAt(Dirs[k], MinW); });
		const double UsLake = Each([&](int32 k) { return L.LakeMaskAt(Dirs[k]); });
		const double UsWater = L.HasWater() ? Each([&](int32 k) { return (double)L.WaterAt(Dirs[k], MinW, Hs[k]).GroundCm; }) : 0.0;
		const double UsDrain = Each([&](int32 k) { FVector M[4], Wy[4]; double Wt[4]; return (double)L.DrainageAbout(Dirs[k], M, Wy, Wt); });
		const double UsBasin = Each([&](int32 k) { double Lv = 0.0; return L.ClosedBasinNearAt(Dirs[k], Hs[k], Lv); });
		const double UsRain = Each([&](int32 k) { return L.RainAt(Dirs[k]); });
		double UsTiles = 0.0;
		if (Params.Detail.IsValid()) { UsTiles = Each([&](int32 k) { double Cv = 0.0; return Params.Detail->At(Dirs[k], MinW, Cv); }); }
		UE_LOG(LogTemp, Log, TEXT("Terrain cost: the land model's calls, us each: DeltaAt %.2f, LakeMaskAt %.2f, WaterAt %.2f, DrainageAbout %.2f, ClosedBasinNearAt %.2f, RainAt %.2f; the fine tiles' At %.2f (%.0f)"),
			UsDelta, UsLake, UsWater, UsDrain, UsBasin, UsRain, UsTiles, FMath::Fmod(Sink, 10.0));
	}
}

bool UPlanetTerrainComponent::FindFeature(const FString& Kind, const FVector& NearDir, FVector& OutDir, double& OutHeightCm, const FVector& SunDirLocal) const
{
	// (A search over hundreds of kilometres: it reads none of the land's fine tiles, made or not.)
	SlonkLand::FNoDetailTiles NoTiles;
	if (!bConfigured) { return false; }
	// A lake by what its water carries ("lake:pink": a word of what FLandLiquids::Describe calls it), the nearest of a few cells and
	// more; or where two rivers meet whose waters differ most ("meeting"), for how near it is.
	if ((Kind.ToLower().StartsWith(TEXT("lake:")) || Kind.ToLower() == TEXT("meeting")) && Params.Land.IsValid() && Params.Land->HasWater())
	{
		if (!Liquids.IsValid() || Liquids->N != Params.Land->N) { UE_LOG(LogTemp, Log, TEXT("Land water: what this world's waters carry is not worked out")); return false; }
		const FLandModel& L = *Params.Land;
		const int32 NN = L.N * L.N;
		const FString Word = Kind.ToLower().RightChop(5);
		const FVector From = NearDir.IsNearlyZero() ? FVector::ZAxisVector : NearDir.GetSafeNormal(), Sun = SunDirLocal.GetSafeNormal();
		auto DirOf = [&](int32 C) { return L.CellDir(C / NN, (C % NN) % L.N, (C % NN) / L.N); };
		double Best = -1.0e9;
		int32 BestC = -1;
		FString Found;
		if (Kind.ToLower() == TEXT("meeting"))
		{
			// (Their colours worked out again for this: the game keeps only the texture of them.)
			FPlanetTerrainParams Bare = Params;
			Bare.Land.Reset(); Bare.Detail.Reset();
			const TSharedRef<FLandLiquids, ESPMode::ThreadSafe> Waters = SlonkLand::MakeLiquids(L, Bare, Liquids->World);
			for (int32 C = 0; C < 6 * NN; ++C)
			{
				const int32 R = L.DownOf(C);
				if (R < 0 || L.Surface[R] < 1000.f || !L.IsRiver(C) || L.DischargeM3s(C) < 400.0 || L.Lake[C] >= 100.f || L.Lake[R] >= 100.f || L.UpOf(R) == C || L.UpOf(R) < 0 || !L.IsRiver(L.UpOf(R)) || L.Lake[L.UpOf(R)] >= 100.f) { continue; }
				const FVector D = DirOf(R);
				if (!Sun.IsNearlyZero() && FVector::DotProduct(D, Sun) < 0.4) { continue; }
				const FColor A = Waters->Map[C], B = Waters->Map[L.UpOf(R)];
				const double Score = FMath::Abs(A.R - B.R) + FMath::Abs(A.G - B.G) + FMath::Abs(A.B - B.B) + 40.0 * FVector::DotProduct(D, From);
				if (Score > Best) { Best = Score; BestC = R; Found = FString::Printf(TEXT("%.0f and %.0f m3/s"), L.DischargeM3s(L.UpOf(R)), L.DischargeM3s(C)); }
			}
		}
		else
		{
			for (int32 i = 0; i < Liquids->Lakes.Num(); ++i)
			{
				const FLiquidLake& Lk = Liquids->Lakes[i];
				if (!Lk.IsWater() || Lk.Cells < 3 || !FString(FLandLiquids::Describe(Lk.Mix)).Contains(Word)) { continue; }
				const FVector D = DirOf(Lk.Cell);
				if (!Sun.IsNearlyZero() && FVector::DotProduct(D, Sun) < 0.4) { continue; }
				const double Score = FVector::DotProduct(D, From) - (FMath::Abs(D.Z) > 0.85 ? 1.0 : 0.0);
				if (Score > Best) { Best = Score; BestC = Lk.Cell; Found = FString::Printf(TEXT("%s; %d cells, %.0f m deep at most, its level %.0f m"), FLandLiquids::Describe(Lk.Mix), Lk.Cells, Lk.DepthCm / 100.0, Lk.LevelCm / 100.0); }
			}
		}
		if (BestC < 0) { return false; }
		OutDir = DirOf(BestC);
		OutHeightCm = SlonkTerrain::SurfaceHeightCm(Params, OutDir);
		UE_LOG(LogTemp, Log, TEXT("Land water: %s, %.0f km off (%s)"), *Kind, FMath::Acos(FMath::Clamp(FVector::DotProduct(OutDir, From), -1.0, 1.0)) * Params.RadiusCm / 1.0e5, *Found);
		return true;
	}
	// The land model's own water (LandModel.h): the nearest great river (1000 m3/s or more), over the middle of a reach
	// of it, or the nearest deep lake (50 m or more), over its cell's middle; in sunlight where a sun is given, and out of
	// the polar snow where there is one there.
	if ((Kind.ToLower() == TEXT("stream") || Kind.ToLower() == TEXT("lake")) && Params.Land.IsValid() && Params.Land->HasWater())
	{
		const FLandModel& L = *Params.Land;
		const bool bLake = Kind.ToLower() == TEXT("lake");
		const FVector From = NearDir.IsNearlyZero() ? FVector::ZAxisVector : NearDir.GetSafeNormal();
		const FVector Sun = SunDirLocal.GetSafeNormal();
		double BestD = -2.0; int32 BestC = -1;
		for (int32 Pass = 0; Pass < 2 && BestC < 0; ++Pass)
		{
			for (int32 C = 0; C < L.Delta.Num(); ++C)
			{
				if (bLake ? L.Lake[C] < 5000.f : (!L.IsRiver(C) || L.DischargeM3s(C) < 1000.0 || L.Lake[C] >= 100.f)) { continue; }
				const FVector D = bLake ? L.CellDir(C / (L.N * L.N), C % L.N, (C % (L.N * L.N)) / L.N) : L.RiverPoint(C, 0.5);
				if (!Sun.IsNearlyZero() && FVector::DotProduct(D, Sun) < 0.3) { continue; }
				if (Pass == 0 && FMath::Abs(D.Z) > 0.7) { continue; }
				const double Dot = FVector::DotProduct(D, From);
				if (Dot > BestD) { BestD = Dot; BestC = C; }
			}
		}
		if (BestC < 0) { return false; }
		OutDir = bLake ? L.CellDir(BestC / (L.N * L.N), BestC % L.N, (BestC % (L.N * L.N)) / L.N) : L.RiverPoint(BestC, 0.5);
		OutHeightCm = SlonkTerrain::SurfaceHeightCm(Params, OutDir);
		UE_LOG(LogTemp, Log, TEXT("Land water: the nearest %s, %.0f km off (%s)"), bLake ? TEXT("deep lake") : TEXT("great river"), FMath::Acos(FMath::Clamp(BestD, -1.0, 1.0)) * Params.RadiusCm / 1.0e5,
			*(bLake ? FString::Printf(TEXT("%.0f m deep, its level %.0f m"), L.Lake[BestC] / 100.0, L.Surface[BestC] / 100.0) : FString::Printf(TEXT("%.0f m3/s"), L.DischargeM3s(BestC))));
		return true;
	}
	// The nearest of the land model's river falls 30 m and more high (over a scarp, or a lake's lip), 350 m down the river
	// from it (to look back up at it from), in sunlight where a sun is given.
	if (Kind.ToLower() == TEXT("fall") && Params.Land.IsValid() && Params.Land->HasWater())
	{
		const FLandModel& L = *Params.Land;
		const FVector From = NearDir.IsNearlyZero() ? FVector::ZAxisVector : NearDir.GetSafeNormal();
		const FVector Sun = SunDirLocal.GetSafeNormal();
		double BestD = -2.0, BestT = 0.0, BestH = 0.0; int32 BestC = -1;
		for (int32 C = 0; C < L.Delta.Num(); ++C)
		{
			const uint32 Fall = L.RiverFall(C);
			if (Fall == 0) { continue; }
			const int32 R = L.DownOf(C), Fk = (Fall >> 8) & 7;
			const double T = (Fk + (Fall & 0xFF) / 256.0) / 8.0, Hw = 2.0 * L.RiverFallHalfT(C);
			const double H = L.RiverLevelAt(C, R, FMath::Max(T - Hw, 0.0)) - L.RiverLevelAt(C, R, FMath::Min(T + Hw, 1.0));
			if (H < 3000.0) { continue; }
			const FVector D = L.RiverPoint(C, T);
			if (!Sun.IsNearlyZero() && FVector::DotProduct(D, Sun) < 0.3) { continue; }
			const double Dot = FVector::DotProduct(D, From);
			if (Dot > BestD) { BestD = Dot; BestC = C; BestT = T; BestH = H; }
		}
		if (BestC < 0) { return false; }
		OutDir = L.RiverPoint(BestC, FMath::Min(BestT + 3.5e4 / L.RiverReachCm(BestC), 1.0));
		OutHeightCm = SlonkTerrain::SurfaceHeightCm(Params, OutDir);
		const FVector At = L.RiverPoint(BestC, BestT);
		UE_LOG(LogTemp, Log, TEXT("Land water: the nearest fall, %.0f km off, %.0f m high, %.0f m3/s (%s), at dir:%.6f,%.6f,%.6f"), FMath::Acos(FMath::Clamp(BestD, -1.0, 1.0)) * Params.RadiusCm / 1.0e5,
			BestH / 100.0, L.DischargeM3s(BestC), (L.RiverFall(BestC) & (1u << 11)) ? TEXT("over a lake's lip") : TEXT("over a scarp"), At.X, At.Y, At.Z);
		return true;
	}
	// The nearest of the land model's deltas reaching 3 km and more out of the polar snow (or of any out of it, or of any at
	// all, where none is), over the middle of what it built, in sunlight where a sun is given.
	if (Kind.ToLower() == TEXT("delta"))
	{
		if (!Params.Land.IsValid() || !Params.Land->HasWater() || Params.Land->MouthCells.Num() == 0) { return false; }
		const FLandModel& L = *Params.Land;
		const FVector From = NearDir.IsNearlyZero() ? FVector::ZAxisVector : NearDir.GetSafeNormal();
		const FVector Sun = SunDirLocal.GetSafeNormal();
		double BestD = -2.0, BestRd = 0.0; int32 BestC = -1; FVector BestAt = FVector::ZeroVector;
		for (const int32 Pass : { 0, 1, 2 })
		{
			for (int32 i = 0; i < L.MouthCells.Num(); ++i)
			{
				// (Over the middle of what it built.)
				FVector At;
				double Rd = 0.0;
				if (!L.DeltaMiddle(i, At, Rd)) { continue; }
				if (Pass == 0 && Rd < 3.0e5) { continue; }
				const int32 C = L.MouthCells[i];
				if (!Sun.IsNearlyZero() && FVector::DotProduct(At, Sun) < 0.3) { continue; }
				if (Pass < 2 && FMath::Abs(At.Z) > 0.7) { continue; }
				const double Dot = FVector::DotProduct(At, From);
				if (Dot > BestD) { BestD = Dot; BestC = C; BestRd = Rd; BestAt = At; }
			}
			if (BestC >= 0) { break; }
		}
		if (BestC < 0) { return false; }
		OutDir = BestAt;
		OutHeightCm = FMath::Max(SlonkTerrain::SurfaceHeightCm(Params, OutDir), 0.0);
		UE_LOG(LogTemp, Log, TEXT("Land water: the nearest delta, %.0f km off, reaching %.1f km out from its coast, %.0f m3/s, at dir:%.6f,%.6f,%.6f"), FMath::Acos(FMath::Clamp(BestD, -1.0, 1.0)) * Params.RadiusCm / 1.0e5,
			BestRd / 1.0e5, L.DischargeM3s(BestC), BestAt.X, BestAt.Y, BestAt.Z);
		return true;
	}
	// The nearest of the land model's estuaries with a mouth 1 km wide and more out of the polar snow (or of any out of it,
	// or of any at all, where none is), over its funnel a little up from where its river meets the coast, in sunlight where
	// a sun is given.
	// The nearest bed of reeds (FPlanetTerrainSample::Marsh a half and more, on land): beside a gently running river of the
	// land model's (it and the reach after it 1 in 5000 and less, 50 m3/s and more), across its course at its reach's middle
	// out to 300 m either side, or on a fresh lake's shore, about its cell's middle out to a cell; the forty such rivers and
	// lakes nearest, out of the polar snow and in sunlight where a sun is given, looked at in turn.
	if (Kind.ToLower() == TEXT("reeds"))
	{
		if (!Params.Land.IsValid() || !Params.Land->HasWater()) { return false; }
		const FLandModel& L = *Params.Land;
		const FVector From = NearDir.IsNearlyZero() ? FVector::ZAxisVector : NearDir.GetSafeNormal();
		const FVector Sun = SunDirLocal.GetSafeNormal();
		const int32 NN = L.N * L.N;
		auto CellD = [&L, NN](int32 C) { return L.CellDir(C / NN, C % L.N, (C % NN) / L.N); };
		auto FallOf = [&L](int32 X, int32 Y) { return FMath::Max((double)L.Surface[X] - (double)L.Surface[Y], 0.0) / FMath::Max(L.RiverReachCm(X), 1.0); };
		// (A lake's kind: the wear's own, or on a model read from the disk, which keeps its shores' kinds alone, from its cell's
		// shore points.)
		auto Fresh = [&L](int32 C)
		{
			if (L.LakeKind.IsValidIndex(C)) { return L.LakeKind[C] == 0; }
			for (int32 Pt = 0; Pt < FLandModel::ShoreSub * FLandModel::ShoreSub; ++Pt)
			{
				uint8 Kd = 0;
				if (L.ShoreWet(C, Pt, nullptr, &Kd) && Kd != 0) { return false; }
			}
			return true;
		};
		TArray<TPair<double, int32>> Cands;
		for (int32 C = 0; C < L.Delta.Num(); ++C)
		{
			// (A lake's cells on its shore alone (those with shore records): one out in its water has no ground within the ring
			// looked at about it.)
			const bool bLake = L.Lake[C] >= 100.f && L.Surface[C] > 0.f && L.ShoreIndex(C) >= 0 && Fresh(C);
			bool bRiver = false;
			if (!bLake && L.IsRiver(C) && L.Lake[C] < 5.f && L.DischargeM3s(C) >= 50.0)
			{
				const int32 R = L.DownOf(C), RR = R >= 0 ? L.DownOf(R) : -1;
				bRiver = R >= 0 && L.Surface[R] > 0.f && FallOf(C, R) <= 2.0e-4 && (RR < 0 || L.Surface[RR] <= 0.f || FallOf(R, RR) <= 2.0e-4);
			}
			if (!bLake && !bRiver) { continue; }
			const FVector D = bLake ? CellD(C) : L.RiverPoint(C, 0.5);
			if ((!Sun.IsNearlyZero() && FVector::DotProduct(D, Sun) < 0.3) || FMath::Abs(D.Z) > 0.7) { continue; }
			Cands.Add({ -FVector::DotProduct(D, From), C });
		}
		Cands.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
		const double CellCm = Params.RadiusCm * UE_DOUBLE_PI / (2.0 * L.N);
		for (int32 i = 0; i < FMath::Min(Cands.Num(), 40); ++i)
		{
			const int32 C = Cands[i].Value;
			const bool bLake = L.Lake[C] >= 100.f;
			const FVector Mid = bLake ? CellD(C) : L.RiverPoint(C, 0.5);
			TArray<FVector> Try;
			if (bLake)
			{
				const FVector E1 = FVector::CrossProduct(Mid, FMath::Abs(Mid.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal(), E2 = FVector::CrossProduct(Mid, E1);
				for (int32 r = 1; r <= 4; ++r) { for (int32 a = 0; a < 48; ++a) { const double Ang = UE_DOUBLE_TWO_PI * a / 48.0; Try.Add((Mid + (E1 * FMath::Cos(Ang) + E2 * FMath::Sin(Ang)) * (0.25 * r * CellCm / Params.RadiusCm)).GetSafeNormal()); } }
			}
			else
			{
				const FVector Across = FVector::CrossProduct(Mid, (L.RiverPoint(C, 0.55) - L.RiverPoint(C, 0.45)).GetSafeNormal()).GetSafeNormal();
				for (int32 k = -30; k <= 30; ++k) { Try.Add((Mid + Across * (k * 1000.0 / Params.RadiusCm)).GetSafeNormal()); }
			}
			for (const FVector& D : Try)
			{
				const FPlanetTerrainSample S = SlonkTerrain::Sample(Params, D, 500.0);
				if (S.bWater || S.Marsh < 0.5f) { continue; }
				// (And where reeds grow there: a marsh under snow or above the trees has none.)
				double Trees = 0.0, Reeds = 0.0;
				SlonkScatter::PlantsOfSample(Params, D, S, Trees, Reeds);
				if (Reeds <= 0.0) { continue; }
				OutDir = D;
				OutHeightCm = S.HeightCm;
				UE_LOG(LogTemp, Log, TEXT("Land water: the nearest reeds, %.0f km off, by %s, at dir:%.6f,%.6f,%.6f"), FMath::Acos(FMath::Clamp(FVector::DotProduct(D, From), -1.0, 1.0)) * Params.RadiusCm / 1.0e5,
					bLake ? TEXT("a fresh lake") : TEXT("a gently running river"), D.X, D.Y, D.Z);
				return true;
			}
		}
		return false;
	}
	// The deepest rain shadow: of the crests 1.5 km up and more at 160,000 places over the world (some 55 km apart on an
	// Earth), where the wind that brings the rain blows (SlonkLand::RainWindAt, a fifth of a jet's and more), with land 120 km either way
	// along it a kilometre and more under the crest and land a kilometre up 50 km either way across it (a range across the
	// wind), the one whose windward foot's rain is most over its lee's, of those whose windward foot is wet (1.3 times the
	// land's median rain and more) where there are any, out of the polar snow and in sunlight where a sun is given; parked over the windward foot (heading "wind" looks across the crest to the lee), or with "rainlee" over the lee's
	// (heading "upwind" looks back across it).
	if (Kind.ToLower() == TEXT("rainshadow") || Kind.ToLower() == TEXT("rainlee"))
	{
		if (!Params.Land.IsValid() || !Params.Land->HasRain()) { return false; }
		const FLandModel& L = *Params.Land;
		const FVector From = NearDir.IsNearlyZero() ? FVector::ZAxisVector : NearDir.GetSafeNormal();
		const FVector Sun = SunDirLocal.GetSafeNormal();
		const double Arm = 1.2e7 / Params.RadiusCm, Side = 5.0e6 / Params.RadiusCm;
		constexpr int32 Num = 160000, Rows2 = 400;
		auto At = [](int32 i) { const double Z = 1.0 - 2.0 * (i + 0.5) / Num, R = FMath::Sqrt(FMath::Max(0.0, 1.0 - Z * Z)), Ph = i * 2.399963229728653; return FVector(R * FMath::Cos(Ph), R * FMath::Sin(Ph), Z); };
		auto HeightOf = [this](const FVector& D) { return SlonkTerrain::SampleStructure(Params, D, 2.0e5).HeightCm; };
		struct FShadow { double Ratio = 0.0; FVector Crest = FVector::ZeroVector, Up = FVector::ZeroVector, Lee = FVector::ZeroVector; double Hc = 0.0, Hu = 0.0, Hl = 0.0, Ru = 0.0, Rl = 0.0; };
		TArray<FShadow> Rows, WetRows;
		Rows.SetNum(Rows2);
		WetRows.SetNum(Rows2);
		ParallelFor(Rows2, [&](int32 j)
		{
			for (int32 i = j; i < Num; i += Rows2)
			{
				const FVector D = At(i);
				if ((!Sun.IsNearlyZero() && FVector::DotProduct(D, Sun) < 0.3) || FMath::Abs(D.Z) > 0.7) { continue; }
				const double Hc = HeightOf(D);
				if (Hc < 1.5e5) { continue; }
				const FVector Wind = SlonkLand::RainWindAt(Params, D);
				if (Wind.Size() < 0.2) { continue; }
				const FVector Way = (Wind - D * FVector::DotProduct(Wind, D)).GetSafeNormal();
				const FVector Up = (D - Way * Arm).GetSafeNormal(), Lee = (D + Way * Arm).GetSafeNormal(), Across = FVector::CrossProduct(D, Way);
				const double Hu = HeightOf(Up), Hl = HeightOf(Lee);
				if (Hu <= 0.0 || Hl <= 0.0 || Hc - FMath::Max(Hu, Hl) < 1.0e5) { continue; }
				if (HeightOf((D + Across * Side).GetSafeNormal()) < 1.0e5 || HeightOf((D - Across * Side).GetSafeNormal()) < 1.0e5) { continue; }
				const double Ru = L.RainAt(Up), Rl = L.RainAt(Lee), Ratio = Ru / FMath::Max(Rl, 0.01);
				const FShadow This{ Ratio, D, Up, Lee, Hc, Hu, Hl, Ru, Rl };
				if (Ratio > Rows[j].Ratio) { Rows[j] = This; }
				if (Ru >= 1.3 && Ratio > WetRows[j].Ratio) { WetRows[j] = This; }
			}
		});
		FShadow Best;
		for (const FShadow& R : WetRows) { if (R.Ratio > Best.Ratio) { Best = R; } }
		if (Best.Ratio <= 1.0) { for (const FShadow& R : Rows) { if (R.Ratio > Best.Ratio) { Best = R; } } }
		if (Best.Ratio <= 1.0) { return false; }
		const bool bLee = Kind.ToLower() == TEXT("rainlee");
		OutDir = bLee ? Best.Lee : Best.Up;
		OutHeightCm = FMath::Max(bLee ? Best.Hl : Best.Hu, 0.0);
		UE_LOG(LogTemp, Log, TEXT("Rain shadow: a crest %.0f m up, %.0f km off, at dir:%.6f,%.6f,%.6f; its windward foot (%.0f m up) %.2f of the land's median rain, its lee 240 km on (%.0f m up) %.2f; here the %s"),
			Best.Hc / 100.0, FMath::Acos(FMath::Clamp(FVector::DotProduct(Best.Crest, From), -1.0, 1.0)) * Params.RadiusCm / 1.0e5, Best.Crest.X, Best.Crest.Y, Best.Crest.Z, Best.Hu / 100.0, Best.Ru,
			Best.Hl / 100.0, Best.Rl, bLee ? TEXT("lee") : TEXT("windward foot"));
		return true;
	}
	// By the coasts and the closed basins: the nearest salt marsh (the marsh's ground a half and more where its water is a
	// third salt and more, no mangroves there), mangroves (their chance a half and more), a beach (seven tenths of its ground
	// sand and more) or salt scrub (level ground six tenths salt and more, off a crust and the marsh), on land. The marsh and
	// the mangroves about an estuary's funnel (out to twice its mouth's width from where it narrows to a third), a beach on a
	// line from a coastal cell's middle to its sea's, every 25 m, the salt scrub about the cells a closed basin's shore runs
	// through, out to two cells; the forty such nearest, out of the polar snow and in sunlight where a sun is given, looked
	// at in turn.
	if (Kind.ToLower() == TEXT("saltmarsh") || Kind.ToLower() == TEXT("mangroves") || Kind.ToLower() == TEXT("beach") || Kind.ToLower() == TEXT("saltscrub"))
	{
		if (!Params.Land.IsValid() || !Params.Land->HasWater()) { return false; }
		const FLandModel& L = *Params.Land;
		const FString K = Kind.ToLower();
		const bool bBeach = K == TEXT("beach"), bScrub = K == TEXT("saltscrub");
		const FVector From = NearDir.IsNearlyZero() ? FVector::ZAxisVector : NearDir.GetSafeNormal();
		const FVector Sun = SunDirLocal.GetSafeNormal();
		const int32 NN = L.N * L.N;
		const double CellCm = Params.RadiusCm * UE_DOUBLE_PI / (2.0 * L.N);
		auto CellD = [&L, NN](int32 C) { return L.CellDir(C / NN, C % L.N, (C % NN) / L.N); };
		// (Each candidate: where to look from, and the points to look at.)
		struct FCand { double Key; FVector At, Toward; double Reach; };
		TArray<FCand> Cands;
		if (bBeach)
		{
			for (int32 C = 0; C < L.Delta.Num(); ++C)
			{
				if (L.Surface[C] <= 0.f || L.Lake[C] >= 5.f) { continue; }
				int32 Sea = -1;
				for (int32 k = 0; k < 8 && Sea < 0; ++k) { const int32 X = L.Neighbour(C, k); if (X >= 0 && L.Surface[X] <= 0.f) { Sea = X; } }
				if (Sea < 0) { continue; }
				const FVector D = CellD(C);
				if ((!Sun.IsNearlyZero() && FVector::DotProduct(D, Sun) < 0.3) || FMath::Abs(D.Z) > 0.7) { continue; }
				Cands.Add({ -FVector::DotProduct(D, From), D, CellD(Sea), 0.0 });
			}
		}
		else if (bScrub)
		{
			// (The closed basins: cells a salt lake's or a salt pan's shore runs through, the ring about each out to two cells.)
			for (int32 C = 0; C < L.Delta.Num(); ++C)
			{
				const int32 Rk = L.ShoreIndex(C), Rk2 = L.ShoreIndex2(C);
				const bool bClosed = (Rk >= 0 && L.ShoreKinds.IsValidIndex(Rk) && L.ShoreKinds[Rk] > 0) || (Rk2 >= 0 && L.ShoreKinds2.IsValidIndex(Rk2) && L.ShoreKinds2[Rk2] > 0)
					|| (L.ShoreRank.Num() == 0 && L.LakeKind.IsValidIndex(C) && L.LakeKind[C] > 0);
				if (!bClosed) { continue; }
				const FVector D = CellD(C);
				if ((!Sun.IsNearlyZero() && FVector::DotProduct(D, Sun) < 0.3) || FMath::Abs(D.Z) > 0.7) { continue; }
				Cands.Add({ -FVector::DotProduct(D, From), D, D, 2.0 * CellCm });
			}
		}
		else
		{
			for (int32 i = 0; i < L.MouthCells.Num(); ++i)
			{
				const uint32 Rec = L.MouthRecords[i];
				if (((Rec >> 30) & 3) != 2) { continue; }
				const int32 C = L.MouthCells[i];
				const double Wm = ((Rec >> 16) & 0x3FFF) * 1.0e3, Tc = ((Rec >> 8) & 0xFF) / 255.0, Lc = (Rec & 0xFF) * 2.5e4;
				const FVector At = L.RiverPoint(C, FMath::Max(Tc - Lc / FMath::Max(L.RiverReachCm(C), 1.0), 0.0));
				if ((!Sun.IsNearlyZero() && FVector::DotProduct(At, Sun) < 0.3) || FMath::Abs(At.Z) > 0.7) { continue; }
				Cands.Add({ -FVector::DotProduct(At, From), At, At, 2.0 * Wm });
			}
		}
		Cands.Sort([](const FCand& A, const FCand& B) { return A.Key < B.Key; });
		for (int32 i = 0; i < FMath::Min(Cands.Num(), 40); ++i)
		{
			const FCand& Cd = Cands[i];
			TArray<FVector> Try;
			if (bBeach)
			{
				const FVector Way = (Cd.Toward - Cd.At).GetSafeNormal();
				for (double s = 0.0; s <= CellCm; s += 2500.0) { Try.Add((Cd.At + Way * (s / Params.RadiusCm)).GetSafeNormal()); }
			}
			else
			{
				const FVector E1 = FVector::CrossProduct(Cd.At, FMath::Abs(Cd.At.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal(), E2 = FVector::CrossProduct(Cd.At, E1);
				for (int32 r = 1; r <= 8; ++r) { for (int32 a = 0; a < 32; ++a) { const double Ang = UE_DOUBLE_TWO_PI * a / 32.0; Try.Add((Cd.At + (E1 * FMath::Cos(Ang) + E2 * FMath::Sin(Ang)) * (r / 8.0 * Cd.Reach / Params.RadiusCm)).GetSafeNormal()); } }
			}
			for (const FVector& D : Try)
			{
				const FPlanetTerrainSample S = SlonkTerrain::Sample(Params, D, 500.0);
				if (S.bWater) { continue; }
				double Trees = 0.0, Reeds = 0.0, Mangroves = 0.0, Beach = 0.0;
				SlonkScatter::PlantsOfSample(Params, D, S, Trees, Reeds, &Mangroves, &Beach);
				const bool bOk = bBeach ? Beach >= 0.7 : bScrub ? (S.Brackish >= 0.6f && S.Salt < 0.1f && S.Marsh <= 0.f && S.Slope < 0.15f) : K == TEXT("mangroves") ? Mangroves >= 0.5 : (S.Marsh >= 0.5f && S.Brackish >= 0.33f && Mangroves < 0.05);
				if (!bOk) { continue; }
				OutDir = D;
				OutHeightCm = S.HeightCm;
				UE_LOG(LogTemp, Log, TEXT("Land water: the nearest %s, %.0f km off, at dir:%.6f,%.6f,%.6f"), *K, FMath::Acos(FMath::Clamp(FVector::DotProduct(D, From), -1.0, 1.0)) * Params.RadiusCm / 1.0e5, D.X, D.Y, D.Z);
				return true;
			}
		}
		return false;
	}
	if (Kind.ToLower() == TEXT("estuary"))
	{
		if (!Params.Land.IsValid() || !Params.Land->HasWater() || Params.Land->MouthCells.Num() == 0) { return false; }
		const FLandModel& L = *Params.Land;
		const FVector From = NearDir.IsNearlyZero() ? FVector::ZAxisVector : NearDir.GetSafeNormal();
		const FVector Sun = SunDirLocal.GetSafeNormal();
		double BestD = -2.0, BestWm = 0.0; int32 BestC = -1; FVector BestAt = FVector::ZeroVector;
		for (const int32 Pass : { 0, 1, 2 })
		{
			for (int32 i = 0; i < L.MouthCells.Num(); ++i)
			{
				const uint32 Rec = L.MouthRecords[i];
				if (((Rec >> 30) & 3) != 2) { continue; }
				const int32 C = L.MouthCells[i];
				const double Wm = ((Rec >> 16) & 0x3FFF) * 1.0e3, Tc = ((Rec >> 8) & 0xFF) / 255.0, Lc = (Rec & 0xFF) * 2.5e4;
				if (Pass == 0 && Wm < 1.0e5) { continue; }
				const FVector At = L.RiverPoint(C, FMath::Max(Tc - 0.3 * Lc / FMath::Max(L.RiverReachCm(C), 1.0), 0.0));
				if (!Sun.IsNearlyZero() && FVector::DotProduct(At, Sun) < 0.3) { continue; }
				if (Pass < 2 && FMath::Abs(At.Z) > 0.7) { continue; }
				const double Dot = FVector::DotProduct(At, From);
				if (Dot > BestD) { BestD = Dot; BestC = C; BestWm = Wm; BestAt = At; }
			}
			if (BestC >= 0) { break; }
		}
		if (BestC < 0) { return false; }
		OutDir = BestAt;
		OutHeightCm = FMath::Max(SlonkTerrain::SurfaceHeightCm(Params, OutDir), 0.0);
		UE_LOG(LogTemp, Log, TEXT("Land water: the nearest estuary, %.0f km off, its mouth %.1f km wide, %.0f m3/s, at dir:%.6f,%.6f,%.6f"), FMath::Acos(FMath::Clamp(BestD, -1.0, 1.0)) * Params.RadiusCm / 1.0e5,
			BestWm / 1.0e5, L.DischargeM3s(BestC), BestAt.X, BestAt.Y, BestAt.Z);
		return true;
	}
	if ((Kind.ToLower() == TEXT("cliffs") || Kind.ToLower() == TEXT("city") || Kind.ToLower() == TEXT("town")) && !Scatter.bCities) { return false; }
	if (Kind.ToLower() == TEXT("cliffs") || Kind.ToLower() == TEXT("city") || Kind.ToLower() == TEXT("town"))
	{
		// Searched in widening rings out to 600 km from the bearing (or the sub-point), stopping at the first ring with
		// what is wanted: the cliffs a people build into are dear to find, and the near ones are wanted anyway.
		const bool bCliffs = Kind.ToLower() == TEXT("cliffs");
		const FVector Centre = (NearDir.IsNearlyZero() ? FVector::ZAxisVector : NearDir.GetSafeNormal()) * Params.RadiusCm;
		const FCivilization& Who = Scatter.People.HasTowns() ? Scatter.People : SlonkCivs::Colonists();
		const double Rings[] = { 2.0e6, 8.0e6, 2.5e7, 6.0e7 };
		// The nearest town built into a cliff round a point, the view 350 m out from its wall; with a sun given, one whose
		// wall faces it with the sun up, lit rather than in its own shadow (bSunlitOnly), else the nearest. A wall stands
		// upright, so a low sun in front of it lights it better than a high one: only the sun being up at all is asked.
		const FVector Sun = SunDirLocal.GetSafeNormal();
		auto Sunlit = [&](const FTownSite& T) { return Sun.IsNearlyZero() || (FVector::DotProduct(T.Face, Sun) > 0.3 && FVector::DotProduct(T.Dir, Sun) > 0.1); };
		auto NearestCliffTown = [&](const FVector& From, double Reach, bool bSunlitOnly) -> bool
		{
			TArray<FTownSite> Towns;
			SlonkCities::EnumerateTowns(Params, Who, From, Reach, Towns, 2000);
			const FTownSite* Best = nullptr; double BestD = 1.0e30;
			for (const FTownSite& T : Towns) { if (T.bCliff && (!bSunlitOnly || Sunlit(T)) && FVector::DistSquared(T.LocalCm, From) < BestD) { BestD = FVector::DistSquared(T.LocalCm, From); Best = &T; } }
			if (!Best) { return false; }
			UE_LOG(LogTemp, Log, TEXT("Cliff town: %.0f km off, sunlit pass %d, face.sun %.2f, up.sun %.2f, %d towns in %.0f km"), FMath::Sqrt(BestD) / 1.0e5, bSunlitOnly ? 1 : 0, FVector::DotProduct(Best->Face, Sun), FVector::DotProduct(Best->Dir, Sun), Towns.Num(), Reach / 1.0e5);
			OutDir = (Best->Dir * Params.RadiusCm + Best->Face * 35000.0).GetSafeNormal();
			OutHeightCm = SlonkTerrain::SurfaceHeightCm(Params, OutDir);
			return true;
		};
		if (bCliffs)
		{
			for (const double Reach : Rings) { if (NearestCliffTown(Centre, Reach, true)) { return true; } }
			for (const double Reach : Rings) { if (NearestCliffTown(Centre, Reach, false)) { return true; } }
			// None near (from open country or the sea the nearest two thousand towns are all on the land): the cliffs
			// are where the tablelands end, so look again round the nearest scarp.
			FVector Scarp; double ScarpH = 0.0;
			return FindFeature(TEXT("mesa"), NearDir, Scarp, ScarpH, FVector::ZeroVector) && (NearestCliffTown(Scarp * Params.RadiusCm, 8.0e6, true) || NearestCliffTown(Scarp * Params.RadiusCm, 8.0e6, false));
		}
		for (const double Reach : Rings)
		{
			TArray<FTownSite> Towns;
			SlonkCities::EnumerateTowns(Params, Who, Centre, Reach, Towns, 2000);
			// The biggest town, weighted toward the near ones: in the first ring with a city, or the last.
			const bool bLast = Reach == Rings[UE_ARRAY_COUNT(Rings) - 1];
			if (!bLast && !Towns.ContainsByPredicate([](const FTownSite& T) { return T.bCity; })) { continue; }
			TArray<TPair<double, const FTownSite*>> Ranked;
			for (const FTownSite& T : Towns)
			{
				// Daylight preferred, not required.
				const double Lit = SunDirLocal.IsNearlyZero() ? 0.0 : (FVector::DotProduct(T.Dir, SunDirLocal.GetSafeNormal()) < 0.26 ? -20.0 : 0.0);
				// Cities first, then the big ones, near ones, lit ones, and the temperate latitudes over the snow.
				const double Score = (T.bCity ? 6.0 : 0.0) + T.Strength * 10.0 - FVector::Dist(T.LocalCm, Centre) / 6.0e7 * 3.0 + Lit - FMath::Max(0.0, SlonkTerrain::ClimateColdness(Params, T.Dir) - 0.5) * 12.0;
				Ranked.Emplace(Score, &T);
			}
			if (Ranked.Num() == 0) { return false; }
			Ranked.StableSort([](const TPair<double, const FTownSite*>& A, const TPair<double, const FTownSite*>& B) { return A.Key > B.Key; });
			// (The search read the land without its fine tiles: the best of them that stands on the land as it is drawn too.)
			SlonkLand::FDrawnDetailTiles Drawn;
			FTownSite Found = *Ranked[0].Value;
			for (int32 k = 0; k < FMath::Min(Ranked.Num(), 12); ++k)
			{
				const FTownSite& T = *Ranked[k].Value;
				TArray<FTownSite> There;
				SlonkCities::EnumerateTowns(Params, Who, T.LocalCm.GetSafeNormal() * Params.RadiusCm, 1.0e6, There, 300);
				// (Where it stands on that land: a people that likes cliffs may have built the one into a cliff and the other not.)
				if (const FTownSite* Stands = There.FindByPredicate([&T](const FTownSite& A) { return A.Seed == T.Seed && A.bCity == T.bCity; })) { Found = *Stands; break; }
			}
			OutDir = Found.Dir;
			OutHeightCm = SlonkTerrain::SampleStructure(Params, Found.Dir).HeightCm;
			return true;
		}
		return false;
	}
	const FString K = Kind.ToLower();
	// The landmarks of a world the tides hold, which only it has: the ground under the star, the temperate ring along
	// the terminator, and the middle of the far side's cap. They are where the star stands, not where it lights, so
	// the daylight gate does not apply to them.
	const bool bClimateFeature = K == TEXT("ring") || K == TEXT("substellar") || K == TEXT("nightcap");
	if (bClimateFeature && Params.Climate != EClimateModel::Locked) { return false; }
	// A geology of its own only a strange world that rolled one has.
	const bool bGeology = K == TEXT("geology");
	if (bGeology && Params.Geology == EGeology::None) { return false; }
	// Fibonacci sphere: even coverage; the coarse pass samples at ~30 km, the refine pass walks the best few.
	const int32 N = 6000;
	double BestScore = -1e30;
	FVector Best = FVector::ZeroVector;
	const double Golden = UE_DOUBLE_PI * (3.0 - FMath::Sqrt(5.0));
	auto Score = [&](const FVector& D, const FPlanetTerrainSample& S) -> double
	{
		const double Near = NearDir.IsNearlyZero() ? 0.0 : FVector::DotProduct(D, NearDir.GetSafeNormal());
		if (bClimateFeature)
		{
			// The cosine of the star's angle from the zenith.
			const double Mu = FVector::DotProduct(D, Params.ClimateAxis);
			// Dry ground nearest the point under the star.
			if (K == TEXT("substellar")) { return S.bWater ? -1e9 : Mu * 10.0 + Near * 0.5; }
			// The far side's middle, land or frozen sea.
			if (K == TEXT("nightcap")) { return -Mu * 10.0 + Near * 0.5; }
			// The ring: land on the sunlit edge of the terminator, the star a degree or two up and grazing the ground,
			// where the night's ice lies close beyond it; unfrozen lowland preferred, down by the seas.
			return S.bWater ? -1e9 : -FMath::Abs(Mu - 0.03) * 20.0 - S.Ice * 2.0 - S.HeightCm / FMath::Max(Params.ReliefCm, 1.0) * 3.0 + Near * 0.5;
		}
		// With a sun given, only daylit ground qualifies (the sun at least 15 degrees up).
		if (!SunDirLocal.IsNearlyZero() && FVector::DotProduct(D, SunDirLocal.GetSafeNormal()) < 0.26) { return -1e9; }
		// Canyons and rims prefer temperate latitudes (no snow on the plateau) and sit away from the ice, and a
		// sun 12 to 40 degrees up, which throws the walls into relief instead of lighting them flat from above.
		double Temperate = -3.0 * SlonkTerrain::ClimateColdness(Params, D) - 6.0 * S.Ice;
		if (!SunDirLocal.IsNearlyZero())
		{
			const double SunUp = FVector::DotProduct(D, SunDirLocal.GetSafeNormal());
			Temperate += 3.0 * (1.0 - FMath::Clamp(FMath::Abs(SunUp - CVarTerrainSunUp.GetValueOnGameThread()) / CVarTerrainSunUpWidth.GetValueOnGameThread() - 1.0, 0.0, 1.0));
		}
		if (K == TEXT("packice"))
		{
			if (!SlonkIce::OpenPack(Params) || !SlonkIce::Offshore(S)) { return -1e9; }
			return 2.0 * Near - 5.0 * FMath::Abs(S.Ice - 0.76f) - FMath::Abs(S.HeightCm + 55000.0) / 1.e5;
		}
		// The deepest cut wins, not merely the widest floor.
		if (K == TEXT("canyon")) { return S.bWater ? -1e9 : S.Canyon * 4.0 + S.CutCm / FMath::Max(Params.CanyonDepthCm, 1.0) * 10.0 + Temperate + Near * 0.5; }
		// The rim: top of a canyon's wall, just outside the cut, high up (a wall with no cut is a scarp's, not a rim).
		if (K == TEXT("rim")) { return S.bWater ? -1e9 : (S.CutCm > 0.01 * Params.CanyonDepthCm ? S.Wall : 0.0) * 6.0 - S.Canyon * 8.0 + S.HeightCm / FMath::Max(Params.ReliefCm, 1.0) * 4.0 + S.CutCm / FMath::Max(Params.CanyonDepthCm, 1.0) * 4.0 + Temperate + Near * 0.5; }
		// The river: the gorge's deepest cut leads to within a bend of it, then the river mask takes over.
		if (K == TEXT("river")) { return S.River * 10.0 + S.Canyon * 2.0 + S.CutCm / FMath::Max(Params.CanyonDepthCm, 1.0) * 4.0 + Temperate + Near * 0.5; }
		if (K == TEXT("mountain")) { return S.bWater ? -1e9 : S.HeightCm / FMath::Max(Params.ReliefCm, 1.0) * 10.0 + Near * 0.5; }
		// The scarp at a plateau's edge, away from the canyons, toward the foreland where its mesas and buttes stand.
		if (K == TEXT("mesa")) { return S.bWater ? -1e9 : (S.CutCm > 0.01 * Params.CanyonDepthCm ? 0.0 : S.Wall) * 6.0 - S.Canyon * 10.0 + S.Badland * 2.0 + Temperate + Near * 0.5; }
		// Badlands: the gullied soft beds below a dry world's scarps.
		if (K == TEXT("badlands")) { return S.bWater ? -1e9 : S.Badland * 10.0 + Temperate + Near * 0.5; }
		// Green: the wettest level lowland, where a living world grows its meadows and forests (TerrainScatter.h).
		if (K == TEXT("green")) { return S.bWater ? -1e9 : S.Wet * 6.0 - S.Slope * 4.0 - S.Rock * 2.0 - S.Ice * 6.0 - S.HeightCm / FMath::Max(Params.ReliefCm, 1.0) * 6.0 - SlonkTerrain::ClimateColdness(Params, D) * 2.0 + Near * 2.0; }
		// Hills: a range with rain enough for woods, under its treeline, where they follow its valleys.
		if (K == TEXT("hills"))
		{
			const double Line = FMath::Max(SlonkTerrain::SnowlineCm(Params, D, Params.SnowlineCm > 0.0 ? Params.SnowlineCm : FMath::Max(Params.ReliefCm, 1.0)), 1.0);
			return S.bWater ? -1e9 : 8.0 * FMath::Min((double)S.Mountain, 0.35) + 5.0 * FMath::Min((double)S.Wet, 0.75) - 6.0 * S.Ice - 8.0 * FMath::Max(S.HeightCm / Line - 0.45, 0.0) - 8.0 * FMath::Max(1.0 - S.HeightCm / 8.0e4, 0.0) + Near * 1.0;
		}
		// Forest: where the trees stand thickest, on level ground; and a strange world's giants' groves.
		if (K == TEXT("forest")) { return S.bWater ? -1e9 : SlonkScatter::HabitatAt(Params, D).Forest * 10.0 - S.Slope * 2.0 + Near * 2.0; }
		if (K == TEXT("giants")) { return S.bWater ? -1e9 : SlonkScatter::GiantDensityAt(Params, D) * 20.0 + Near * 2.0; }
		if (K == TEXT("linea")) { return S.Linea * 10.0 + Near * 3.0; }
		// A dune sea: where the most of the ground is sand, the sun low enough to show it.
		if (K == TEXT("dune")) { return S.bWater || Params.Dunes <= 0.f ? -1e9 : S.Linea * 10.0 + Temperate + Near; }
		// A strange world's own geology: where the field marks it most, clear of the snow, and for terraces on a slope
		// they can step (the ground's over 300 m: the sample's own slope is the refinement's, which a search this coarse
		// does not reach).
		if (bGeology)
		{
			if (S.bWater) { return -1e9; }
			double Stepped = 0.0;
			if (Params.Geology == EGeology::Terraces && S.Geo > 0.3f)
			{
				const FVector E = FVector::CrossProduct(FMath::Abs(D.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, D).GetSafeNormal();
				const FVector Nn = FVector::CrossProduct(D, E);
				const double H0 = SlonkTerrain::SampleStructure(Params, D, 3.0e4).HeightCm;
				const double He = SlonkTerrain::SampleStructure(Params, (D * Params.RadiusCm + E * 3.0e4).GetSafeNormal(), 3.0e4).HeightCm;
				const double Hn = SlonkTerrain::SampleStructure(Params, (D * Params.RadiusCm + Nn * 3.0e4).GetSafeNormal(), 3.0e4).HeightCm;
				Stepped = FMath::Min(FMath::Sqrt(FMath::Square(He - H0) + FMath::Square(Hn - H0)) / 3.0e4, 0.2) * 15.0;
			}
			return S.Geo * 10.0 - S.Ice * 4.0 + Stepped + Near * 2.0;
		}
		if (K == TEXT("coast"))
		{
			if (S.bWater) { return -1e9; }
			// Land near the sea: the score climbs as the nearest water (sampled along four directions at 300 m,
			// 1, 3 and 10 km) gets closer, so the hill-climb walks to the shore; water on every side at 300 m is
			// a sandbar, not a shore.
			const FVector E = FVector::CrossProduct(FVector::ZAxisVector, D).GetSafeNormal(), Nn = FVector::CrossProduct(D, E);
			double NearestKm = 30.0; int32 WetClose = 0;
			for (const FVector& Off : { E, -E, Nn, -Nn })
			{
				for (double Km : { 0.3, 1.0, 3.0, 10.0 })
				{
					if (Km >= NearestKm) { break; }
					if (SlonkTerrain::SampleStructure(Params, (D + Off * (Km * 1.0e5 / Params.RadiusCm)).GetSafeNormal(), 2.0e5).bWater)
					{
						NearestKm = Km; if (Km <= 0.3) { ++WetClose; } break;
					}
				}
			}
			// And land behind: dry ground 3 km away in at least one direction, or this is an islet or a spit.
			int32 Dry3 = 0;
			for (const FVector& Off : { E, -E, Nn, -Nn })
			{
				if (!SlonkTerrain::SampleStructure(Params, (D + Off * (3.0e5 / Params.RadiusCm)).GetSafeNormal(), 2.0e5).bWater) { ++Dry3; }
			}
			return -NearestKm * 0.6 - (WetClose == 4 ? 6.0 : 0.0) - (Dry3 == 0 ? 6.0 : 0.0) - FMath::Abs(S.HeightCm) / FMath::Max(Params.ReliefCm, 1.0) * 4.0 + Near * 3.0;
		}
		return S.bWater ? -1e9 : Near * 10.0 + (S.HeightCm > 0.0 ? 1.0 : 0.0);
	};
	const double CoarseWavelength = 2.0 * UE_DOUBLE_PI * Params.RadiusCm / FMath::Sqrt((double)N * UE_DOUBLE_PI);
	for (int32 i = 0; i < N; ++i)
	{
		const double Z = 1.0 - 2.0 * (i + 0.5) / N;
		const double Rr = FMath::Sqrt(FMath::Max(0.0, 1.0 - Z * Z));
		const double Phi = Golden * i;
		const FVector D(Rr * FMath::Cos(Phi), Rr * FMath::Sin(Phi), Z);
		const double Sc = Score(D, SlonkTerrain::Sample(Params, D, CoarseWavelength));
		if (Sc > BestScore) { BestScore = Sc; Best = D; }
	}
	if (BestScore <= -1e8) { return false; }
	// Canyons, scarps and badlands are thin on broad tablelands and the coarse pass mostly misses them: around the
	// best few tableland samples, comb a fine grid (2 km spacing, 80 km across) for the best.
	const bool bEdgeFeature = K == TEXT("mesa") || K == TEXT("badlands");
	const bool bTableFeature = bEdgeFeature || K == TEXT("canyon") || K == TEXT("rim") || K == TEXT("river");
	if (bTableFeature)
	{
		// The coarse score was taken where none of this shows; score the best again as finely as the comb does, or
		// nothing finer beats it and the search stays where the coarse pass left it.
		BestScore = Score(Best, SlonkTerrain::Sample(Params, Best, 1.0e5));
		struct FCand { double Score; FVector D; };
		TArray<FCand> Cands;
		// Canyons lie within the tablelands, so the most tableland of the coarse pass seeds the comb. A scarp is a
		// band a kilometre or two wide and its badlands not much wider: the coarse samples, blind to anything under
		// a few hundred kilometres, never show one, so a denser pass at a fine wavelength looks for them itself and
		// its best seed the comb.
		const int32 NC = bEdgeFeature ? 40000 : N;
		for (int32 i = 0; i < NC; ++i)
		{
			const double Z = 1.0 - 2.0 * (i + 0.5) / NC;
			const double Rr = FMath::Sqrt(FMath::Max(0.0, 1.0 - Z * Z));
			const double Phi = Golden * i;
			const FVector D(Rr * FMath::Cos(Phi), Rr * FMath::Sin(Phi), Z);
			if (!SunDirLocal.IsNearlyZero() && FVector::DotProduct(D, SunDirLocal.GetSafeNormal()) < 0.3) { continue; }
			if (bEdgeFeature)
			{
				const double Sc = Score(D, SlonkTerrain::SampleStructure(Params, D, 2.0e4));
				if (Sc > -1e8) { Cands.Add({ Sc, D }); }
				continue;
			}
			const FPlanetTerrainSample S = SlonkTerrain::Sample(Params, D, CoarseWavelength);
			if (S.bWater || S.Table < 0.3f) { continue; }
			Cands.Add({ S.Table - 2.0 * SlonkTerrain::ClimateColdness(Params, D) - 4.0 * S.Ice, D });
		}
		Cands.Sort([](const FCand& A, const FCand& B) { return A.Score > B.Score; });
		const double Spacing = 2.0e5 / Params.RadiusCm;
		for (int32 c = 0; c < FMath::Min(Cands.Num(), 12); ++c)
		{
			const FVector Ctr = Cands[c].D;
			const FVector E = FVector::CrossProduct(FVector::ZAxisVector, Ctr).GetSafeNormal();
			const FVector Nn = FVector::CrossProduct(Ctr, E).GetSafeNormal();
			for (int32 j = -20; j <= 20; ++j)
			{
				for (int32 i = -20; i <= 20; ++i)
				{
					const FVector D = (Ctr + E * (i * Spacing) + Nn * (j * Spacing)).GetSafeNormal();
					const double Sc = Score(D, SlonkTerrain::Sample(Params, D, 1.0e5));
					if (Sc > BestScore) { BestScore = Sc; Best = D; }
				}
			}
		}
	}
	// Refine: hill-climb on a shrinking step so the result sits on the feature, not 30 km from it.
	double Step = bTableFeature ? 2.0e5 / Params.RadiusCm : CoarseWavelength / Params.RadiusCm;
	// A move must gain something real, and a stage has a budget: on ground where the score is flat (a scarp's
	// band of wall, the badlands' full mask) the only change left is the latitude term's rounding, and an
	// east-west step "improved" it every time, for ever.
	for (int32 It = 0; It < 6; ++It)
	{
		// Each stage scores where it stands at its own level of detail: a spot that was badlands from a kilometre off
		// is a butte's top up close, and the coarser score would never be beaten.
		BestScore = Score(Best, SlonkTerrain::Sample(Params, Best, Step * Params.RadiusCm * 0.5));
		bool bMoved = true;
		for (int32 Moves = 0; bMoved && Moves < 200; ++Moves)
		{
			bMoved = false;
			const FVector E = FVector::CrossProduct(FVector::ZAxisVector, Best).GetSafeNormal();
			const FVector Nn = FVector::CrossProduct(Best, E).GetSafeNormal();
			for (const FVector& Off : { E * Step, -E * Step, Nn * Step, -Nn * Step })
			{
				const FVector D = (Best + Off).GetSafeNormal();
				const double Sc = Score(D, SlonkTerrain::Sample(Params, D, Step * Params.RadiusCm * 0.5));
				if (Sc > BestScore + 1e-6) { BestScore = Sc; Best = D; bMoved = true; }
			}
		}
		Step *= 0.4;
	}
	// A scarp or badlands asked of a world with none (no tablelands, no air, too wet) is not found.
	if (bEdgeFeature)
	{
		const FPlanetTerrainSample S = SlonkTerrain::Sample(Params, Best, 1.0e4);
		if (K == TEXT("mesa") ? (S.Wall < 0.1f || S.CutCm > 0.01 * Params.CanyonDepthCm) : S.Badland < 0.1f) { return false; }
	}
	// Nor a geology where none of the daylit ground is marked.
	if (bGeology && SlonkTerrain::Sample(Params, Best, 1.0e4).Geo < 0.1f) { return false; }
	OutDir = Best;
	OutHeightCm = SlonkTerrain::SurfaceHeightCm(Params, Best);
	return true;
}

// ---- off-thread chunk build ----

void UPlanetTerrainComponent::BuildChunk(const FPlanetTerrainParams& P, const FScatterSettings& Sc, const SlonkScatter::FMoteSettings& Mo, int32 Face, int32 Depth, int64 X, int64 Y, int32 Steps,
	FBuildResult& Out, int32 CoarseSlope, double StructureSpacingCm)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Slonk_TerrainChunk);
	static_assert(SlonkChunkStage::Count <= sizeof(FBuildResult::StageSec) / sizeof(double), "FBuildResult::StageSec holds every stage");
	// (A chunk waits for the land's fine tiles it needs wherever it is built: a build the game thread waits for may run on
	// it, and a chunk built without them would stand a step from its neighbours.)
	SlonkLand::FWaitForDetailTiles WaitTiles;
	const double R = P.RadiusCm;
	const double Cells = (double)((int64)1 << Depth);
	const double U0 = -1.0 + 2.0 * X / Cells, U1 = -1.0 + 2.0 * (X + 1) / Cells;
	const double V0 = -1.0 + 2.0 * Y / Cells, V1 = -1.0 + 2.0 * (Y + 1) / Cells;
	auto Dir = [&](double i, double j)
	{
		const double U = U0 + (U1 - U0) * i / Steps;
		const double V = V0 + (V1 - V0) * j / Steps;
		const double S = FMath::Tan(U * UE_DOUBLE_PI * 0.25);
		const double T = FMath::Tan(V * UE_DOUBLE_PI * 0.25);
		FVector D;
		switch (Face)
		{
		case 0: D = FVector(1.0, S, T); break;
		case 1: D = FVector(-1.0, -S, T); break;
		case 2: D = FVector(-S, 1.0, T); break;
		case 3: D = FVector(S, -1.0, T); break;
		case 4: D = FVector(-T, S, 1.0); break;
		default: D = FVector(T, S, -1.0); break;
		}
		return D.GetSafeNormal();
	};
	const FVector CentreDir = Dir(Steps / 2, Steps / 2);
	const FVector Origin = CentreDir * R;
	// Cell size from the chunk's middle row.
	const FVector D0 = Dir(0, Steps / 2), D1 = Dir(1, Steps / 2);
	const double CellCm = FMath::Max(FMath::Atan2(FVector::CrossProduct(D0, D1).Size(), FVector::DotProduct(D0, D1)) * R, 1.0e-3);
	const double N_EdgeCm = CellCm * Steps;
	// And the widest cells any chunk of this depth has (along a face's middle lines, where CubeDir's equal angles are widest: a
	// quarter turn over the face's cells across): a chunk's own are up to 1.41 times narrower by a face's edges. What two
	// neighbours must take alike, in their grids' cells (the structure's lattice, the slope's step, the finest there is to show),
	// is taken by these, the level's, not by each chunk's own: else on some line over every face the two would take it
	// differently either side.
	const double LevelCellCm = R * UE_DOUBLE_PI * 0.5 / (Cells * Steps);
	// Everything finer than two cells would only alias: two of the level's widest, which the longer side of any cell on a face
	// comes within a twelfth of. (By the chunk's own, along one side of the grid alone, two chunks either side of an edge between
	// two faces showed detail as fine as 1.41 times apart where one's rows ran along it and the other's across.)
	const double MinWavelength = LevelCellCm * 2.0;

	// Sample the structure on a grid with a two-cell margin: the refinement wants the structure's slope at every
	// vertex, and the border normals want refined neighbours, so the slope needs one more ring beyond that.
	const int32 Margin = 2;
	const int32 W = Steps + 1 + 2 * Margin;
	TArray<FVector> Pos; Pos.SetNumUninitialized(W * W);
	TArray<FPlanetTerrainSample> Smp; Smp.SetNumUninitialized(W * W);
	TArray<FVector> Dirs; Dirs.SetNumUninitialized(W * W);
	{
		SLONK_CHUNK_STAGE(Structure);
		// The structure's detail stops at the refinement's first wavelength (200 m: SlonkTerrain::RefineStartCm) but the water's
		// (WaterAt: its channels, banks and shores, cut as fine as the sample asks) and the field's own sharp profiles (a canyon's
		// stepped walls, its gorge, mesas, badlands, craters, lineae): on the deep levels, where the cells are metres and less,
		// it is taken on a coarser lattice of its own (every Sc-th point, no more than StructureSpacing apart), and each vertex
		// between is the lattice's (Catmull-Rom, every field) where every point its weights reach is smooth, else sampled as
		// before. (The lattice's points are the vertices' own, on dyadic face coordinates, so two chunks side by side take the
		// same ones; a vertex on a lattice line reads that line's points alone, so both sides of a shared edge read the same.)
		// The stride is the level's, the same for every chunk of it: taken by the level's widest cells (LevelCellCm), not the
		// chunk's own. So no two neighbours take different lattices, which would read their shared edge two ways, and the points
		// are no more than StructureSpacing apart either way. And no wider than a quarter of SlonkTerrain::SlopeStepCm (5 m): the
		// slope's step below (over 5 m of the level's widest cells, a power of two of them) is then a whole number of strides,
		// so every point the slope reads on the grid is a lattice point, as exact as one read off it.
		const double SpacingCm = FMath::Min(StructureSpacingCm >= 0.0 ? StructureSpacingCm : (double)CVarTerrainStructureSpacing.GetValueOnAnyThread() * 100.0,
			SlonkTerrain::SlopeStepCm * 0.25);
		int32 StructureStride = 1;
		if (SpacingCm > 0.0 && !P.bBareSphere)
		{
			while (StructureStride < 16 && StructureStride * 2 * LevelCellCm <= SpacingCm && Steps % (StructureStride * 2) == 0) { StructureStride *= 2; }
		}
		if (StructureStride == 1)
		{
			for (int32 j = -Margin; j <= Steps + Margin; ++j)
			{
				for (int32 i = -Margin; i <= Steps + Margin; ++i)
				{
					const int32 k = (j + Margin) * W + (i + Margin);
					Dirs[k] = Dir(i, j);
					Smp[k] = P.bBareSphere ? FPlanetTerrainSample() : SlonkTerrain::SampleStructure(P, Dirs[k], MinWavelength);
				}
			}
		}
		else
		{
			auto FloorDiv = [](int32 A, int32 B) { return A >= 0 ? A / B : -((-A + B - 1) / B); };
			const int32 C0 = FloorDiv(-Margin, StructureStride) - 1, C1 = FloorDiv(Steps + Margin, StructureStride) + 2, CW = C1 - C0 + 1;
			TArray<FPlanetTerrainSample> Nodes; Nodes.SetNumUninitialized(CW * CW);
			TArray<uint8> Sharp; Sharp.SetNumUninitialized(CW * CW);
			for (int32 d = C0; d <= C1; ++d)
			{
				for (int32 c = C0; c <= C1; ++c)
				{
					const int32 n = (d - C0) * CW + (c - C0);
					Nodes[n] = SlonkTerrain::SampleStructure(P, Dir((double)(c * StructureStride), (double)(d * StructureStride)), MinWavelength);
					Sharp[n] = SlonkTerrain::IsSharpSample(Nodes[n], P.Lineae <= 0.f) ? 1 : 0;
				}
			}
			auto Weights = [](double T, double Coefficients[4])
			{
				const double T2 = T * T, T3 = T2 * T;
				Coefficients[0] = -0.5 * T3 + T2 - 0.5 * T; Coefficients[1] = 1.5 * T3 - 2.5 * T2 + 1.0; Coefficients[2] = -1.5 * T3 + 2.0 * T2 + 0.5 * T; Coefficients[3] = 0.5 * T3 - 0.5 * T2;
			};
			int32 Exact = 0;
			for (int32 j = -Margin; j <= Steps + Margin; ++j)
			{
				const int32 d0 = FloorDiv(j, StructureStride);
				double Wj[4]; Weights((double)(j - d0 * StructureStride) / StructureStride, Wj);
				for (int32 i = -Margin; i <= Steps + Margin; ++i)
				{
					const int32 k = (j + Margin) * W + (i + Margin);
					Dirs[k] = Dir(i, j);
					const int32 c0 = FloorDiv(i, StructureStride);
					if (i == c0 * StructureStride && j == d0 * StructureStride) { Smp[k] = Nodes[(d0 - C0) * CW + (c0 - C0)]; continue; }
					double Wi[4]; Weights((double)(i - c0 * StructureStride) / StructureStride, Wi);
					// (Smooth where every point the weights reach is, and the nearest water's shore and the nearest river are the same
					// ones at all of them: where they change, what grows by them would be laid between two waters.)
					bool bSmooth = true;
					double ShoreLo = TNumericLimits<double>::Max(), ShoreHi = TNumericLimits<double>::Lowest();
					int32 Stem = -1;
					for (int32 b = 0; b < 4 && bSmooth; ++b)
					{
						if (Wj[b] == 0.0) { continue; }
						for (int32 a = 0; a < 4; ++a)
						{
							if (Wi[a] == 0.0) { continue; }
							const int32 n = (d0 - 1 + b - C0) * CW + (c0 - 1 + a - C0);
							const FPlanetTerrainSample& Nd = Nodes[n];
							ShoreLo = FMath::Min(ShoreLo, Nd.ShoreCm); ShoreHi = FMath::Max(ShoreHi, Nd.ShoreCm);
							if (Stem < 0) { Stem = Nd.RiverStem; }
							if (Sharp[n] || Nd.RiverStem != Stem || ShoreHi - ShoreLo > 50.0) { bSmooth = false; break; }
						}
					}
					if (!bSmooth) { Smp[k] = SlonkTerrain::SampleStructure(P, Dirs[k], MinWavelength); ++Exact; continue; }
					const FPlanetTerrainSample* Pts[16]; double Wt[16]; int32 Np = 0;
					for (int32 b = 0; b < 4; ++b)
					{
						if (Wj[b] == 0.0) { continue; }
						for (int32 a = 0; a < 4; ++a)
						{
							if (Wi[a] == 0.0) { continue; }
							Pts[Np] = &Nodes[(d0 - 1 + b - C0) * CW + (c0 - 1 + a - C0)]; Wt[Np] = Wi[a] * Wj[b]; ++Np;
						}
					}
					Smp[k] = SlonkTerrain::BlendSamples(Pts, Wt, Np);
				}
			}
			Out.StructureNodes = CW * CW;
			Out.StructureExact = Exact;
		}
	}
	// Refinement from the slope of the structure (rise over run by central differences), as Outerra adds its
	// fractal detail from the slope of its elevation model: every level finer than 200 m cells runs it.
	if (MinWavelength < SlonkTerrain::RefineStartCm && !P.bBareSphere)
	{
		// The slope is measured over the same distance at every level. Taken over the chunk's own cell it changed
		// with the level (a 5 m cell and a 50 m cell read different slopes off the same ground), and since it
		// scales the whole of the refinement, neighbouring chunks at different levels stood metres apart along
		// their shared edge: walls and trenches round every level change. The step is the chunk's cell halved
		// or doubled into (SlopeStepCm / 4, SlopeStepCm / 2]: one value for every level of a planet, since the
		// cells halve level by level. Finer chunks take it as every Lm-th grid point (child lattices fall on their
		// parents'); the few coarser ones, whose cells are wider than the step, sample the structure that far to
		// each side of every grid point. Between lattice points the slope is interpolated.
		// (How many cells the step is, a power of two, is the level's, by its widest cells (LevelCellCm): taken by each chunk's
		// own, two neighbours either side of where those cross a power of two of the step (on Mars's levels, a fifth of the
		// way from a face's middle to its edge) read their slopes over 5 m and 10 m, and their shared edge stood up to 14 cm
		// apart. So the step is in (SlopeStepCm / 4, SlopeStepCm / 2] of the level's widest cells, 1.41 times less by a face's
		// edges.)
		double SubStep = 1.0;                            // in grid cells; under 1 only on the coarse levels
		{
			double LevelStep = LevelCellCm;
			while (LevelStep > SlonkTerrain::SlopeStepCm * 0.5) { LevelStep *= 0.5; SubStep *= 0.5; }
			while (LevelStep * 2.0 <= SlonkTerrain::SlopeStepCm * 0.5) { LevelStep *= 2.0; SubStep *= 2.0; }
		}
		// The coarsest levels that refine (cells at least slonk.Terrain.CoarseSlope steps wide: 76 m on an Earth, chunks of 5 km
		// seen from 5 to 15 km) take their slope over their own cell instead: four more samples of the structure at every
		// vertex made such a build four times as long, for the refinement's first octaves, a few metres high, under a pixel
		// at that range (the levels finer than them, nearer the eye, keep the one step).
		const int32 CoarseSteps = CoarseSlope >= 0 ? CoarseSlope : CVarTerrainCoarseSlope.GetValueOnAnyThread();
		if (CoarseSteps > 0 && 1.0 >= SubStep * CoarseSteps * 0.999) { SubStep = 1.0; }
		const int32 Lm = FMath::Max(FMath::RoundToInt32(SubStep), 1);
		const int32 LA = Steps / Lm;                     // lattice cells across the chunk
		// The lattice the refinement reads: the vertex ring one past the chunk (i from -1 to Steps + 1) lies between lattice
		// points -1 and LA + 2, whatever Lm is. Each point's slope is taken when a vertex first reads it, so the points only
		// water reads (which the refinement leaves alone) are never taken.
		const int32 LLo = -1, LHi = LA + 2, LW = LHi - LLo + 1;
		TArray<double> GxL, GyL; GxL.SetNumUninitialized(LW * LW); GyL.SetNumUninitialized(LW * LW);
		TArray<uint8> LTaken; LTaken.SetNumZeroed(LW * LW);
		// How the grid lies on the ground at each lattice point. Its rows and columns are evenly spaced in angle on the cube's face
		// (Dir: the tangents Su and Tv below) and not on the ground, where a cell is up to 1.41 times shorter one way than the
		// other by a face's edges, and its sides up to 30 degrees off square by its corners. So the two differences are rise over
		// their own distances there, and what is left of the second once the first is taken out of it, square to it: as if the grid
		// were square, a slope read by a face's edge was up to 1.41 times off, by the way it faced, and off by another amount on
		// the next face's grid. A metre or two between two chunks beside each other over such an edge, and a straight wall of up
		// to 28 m where the slope says whether the rock stands in ledges.
		TArray<double> Su, Tv; Su.SetNumUninitialized(LW); Tv.SetNumUninitialized(LW);
		for (int32 q = 0; q < LW; ++q)
		{
			const double At = (double)((q + LLo) * Lm) / Steps;
			Su[q] = FMath::Tan((U0 + (U1 - U0) * At) * UE_DOUBLE_PI * 0.25);
			Tv[q] = FMath::Tan((V0 + (V1 - V0) * At) * UE_DOUBLE_PI * 0.25);
		}
		// The structure off the grid, each place taken once: on the coarse levels the stencils of neighbouring lattice points
		// meet half a cell between them, and on the finer ones the lattice's outer points share the places past the grid.
		// (Keyed in sixteenths of a cell: every SubStep is a power of two of a cell, a sixteenth or more.)
		TMap<uint64, double> OffGrid;
		auto StructureAt = [&](double i, double j) -> double
		{
			const int32 ii = FMath::RoundToInt32(i), jj = FMath::RoundToInt32(j);
			const bool bOnGrid = FMath::IsNearlyEqual(i, (double)ii) && FMath::IsNearlyEqual(j, (double)jj) && ii >= -Margin && ii <= Steps + Margin && jj >= -Margin && jj <= Steps + Margin;
			if (bOnGrid) { return Smp[(jj + Margin) * W + (ii + Margin)].HeightCm; }
			const uint64 Key = ((uint64)(uint32)FMath::RoundToInt32(i * 16.0) << 32) | (uint64)(uint32)FMath::RoundToInt32(j * 16.0);
			if (const double* Known = OffGrid.Find(Key)) { return *Known; }
			return OffGrid.Add(Key, SlonkTerrain::SampleStructureHeightCm(P, Dir(i, j), MinWavelength));
		};
		auto LatticeSlope = [&](int32 a, int32 b, double& Gx, double& Gy)
		{
			const int32 k = (b - LLo) * LW + (a - LLo);
			if (!LTaken[k])
			{
				const double i = (double)a * Lm, j = (double)b * Lm;
				const double Hu = (StructureAt(i + SubStep, j) - StructureAt(i - SubStep, j)) / (2.0 * SubStep * LevelCellCm);
				const double Hv = (StructureAt(i, j + SubStep) - StructureAt(i, j - SubStep)) / (2.0 * SubStep * LevelCellCm);
				// (By the ground, not by the face's grid.)
				SlonkTerrain::FFaceStep(Su[a - LLo], Tv[b - LLo]).Slope(Hu, Hv, GxL[k], GyL[k]);
				LTaken[k] = 1;
			}
			Gx = GxL[k]; Gy = GyL[k];
		};
		// (Taken ahead of the refinement, every point a land vertex reads, so the stage's time is the slope's own.)
		{
			SLONK_CHUNK_STAGE(Slope);
			for (int32 j = -1; j <= Steps + 1; ++j)
			{
				for (int32 i = -1; i <= Steps + 1; ++i)
				{
					if (Smp[(j + Margin) * W + (i + Margin)].bWater) { continue; }
					const int32 a0 = FMath::FloorToInt32((double)i / Lm), b0 = FMath::FloorToInt32((double)j / Lm);
					double Gx, Gy;
					LatticeSlope(a0, b0, Gx, Gy); LatticeSlope(a0 + 1, b0, Gx, Gy);
					LatticeSlope(a0, b0 + 1, Gx, Gy); LatticeSlope(a0 + 1, b0 + 1, Gx, Gy);
				}
			}
		}
		SLONK_CHUNK_STAGE(Refine);
		for (int32 j = -1; j <= Steps + 1; ++j)
		{
			for (int32 i = -1; i <= Steps + 1; ++i)
			{
				const int32 k = (j + Margin) * W + (i + Margin);
				// On a cube edge the neighbouring face uses a different slope stencil.
				// Use the common tangent plane there so both sides expose the same bed.
				if ((i == 0 && U0 == -1.) || (i == Steps && U1 == 1.)
					|| (j == 0 && V0 == -1.) || (j == Steps && V1 == 1.))
				{
					Smp[k] = SlonkTerrain::Sample(P, Dirs[k], MinWavelength);
					continue;
				}
				if (Smp[k].bWater) { continue; }
				const int32 a0 = FMath::FloorToInt32((double)i / Lm), b0 = FMath::FloorToInt32((double)j / Lm);
				const double Fa = (double)(i - a0 * Lm) / Lm, Fb = (double)(j - b0 * Lm) / Lm;
				double G00x, G00y, G10x, G10y, G01x, G01y, G11x, G11y;
				LatticeSlope(a0, b0, G00x, G00y); LatticeSlope(a0 + 1, b0, G10x, G10y);
				LatticeSlope(a0, b0 + 1, G01x, G01y); LatticeSlope(a0 + 1, b0 + 1, G11x, G11y);
				const double Gx = FMath::Lerp(FMath::Lerp(G00x, G10x, Fa), FMath::Lerp(G01x, G11x, Fa), Fb);
				const double Gy = FMath::Lerp(FMath::Lerp(G00y, G10y, Fa), FMath::Lerp(G01y, G11y, Fa), Fb);
				// FFaceStep resolves the slope along U and perpendicular to U.
				// Convert back to a planet tangent before orienting the gullies.
				const FVector AlongU = FVector::VectorPlaneProject(Dirs[k+1] - Dirs[k-1], Dirs[k]).GetSafeNormal(1.e-28);
				FVector AlongV = FVector::CrossProduct(Dirs[k], AlongU);
				if (FVector::DotProduct(AlongV, Dirs[k+W] - Dirs[k-W]) < 0.) { AlongV = -AlongV; }
				SlonkTerrain::Refine(P, Dirs[k], FMath::Sqrt(Gx * Gx + Gy * Gy), MinWavelength, Smp[k], AlongU * Gx + AlongV * Gy);
			}
		}
	}
	for (int32 k = 0; k < W * W; ++k)
	{
		const double H = Smp[k].bWater ? Smp[k].WaterCm : Smp[k].HeightCm;
		Pos[k] = Dirs[k] * (R + H) - Origin;
	}
	SlonkScatter::FChunkGrid Grid;
	Grid.Face = Face; Grid.Depth = Depth; Grid.X = X; Grid.Y = Y;
	Grid.Steps = Steps; Grid.Margin = Margin; Grid.W = W;
	Grid.EdgeCm = N_EdgeCm;
	Grid.Samples = Smp.GetData(); Grid.Dirs = Dirs.GetData(); Grid.Pos = Pos.GetData();
	Grid.Origin = Origin;
	// The rocks on this chunk, on these vertices' triangles.
	Out.EdgeCm = N_EdgeCm;
	// The settlements both keep out of, looked for once a build, by whichever asks first.
	SlonkScatter::FChunkKeepOut KeepOut;
	if (!P.bBareSphere && Sc.bEnabled && N_EdgeCm <= SlonkScatter::MaxChunkEdgeCm(Sc, SlonkScatter::FaceEdgeCm(P.RadiusCm)))
	{
		SLONK_CHUNK_STAGE(Scatter);
		SlonkScatter::ScatterChunk(P, Sc, Grid, Out.Scatter, &KeepOut);
	}
	// The motes over it, on the same triangles, apart from the scatter: nothing it places moves for them.
	if (!P.bBareSphere && Mo.bEnabled && N_EdgeCm <= SlonkScatter::MoteMaxChunkEdgeCm(Sc, Mo) * 1.0001)
	{
		SLONK_CHUNK_STAGE(Motes);
		SlonkScatter::PlaceMotes(P, Sc, Mo, Grid, Out.Fauna, &KeepOut);
	}
	// The trees' cover at every vertex, on every chunk however coarse: the material paints the ground the canopy's
	// colour by it, so a forest is there in colour long before (and after) its trees are drawn; and the reeds' the same.
	TArray<float> Cover, Reeds;
	{
		SLONK_CHUNK_STAGE(Cover);
		SlonkScatter::TreeCover(P, Grid, Cover, &Reeds, P.bBareSphere ? nullptr : &Sc, &KeepOut);
	}
	// The grid's heights go back with the mesh: ground queries read the drawn surface from them.
	Out.Steps = Steps;
	Out.Heights.SetNumUninitialized((Steps + 1) * (Steps + 1));
	for (int32 j = 0; j <= Steps; ++j)
	{
		for (int32 i = 0; i <= Steps; ++i)
		{
			const FPlanetTerrainSample& S = Smp[(j + Margin) * W + (i + Margin)];
			Out.Heights[j * (Steps + 1) + i] = (float)(S.bWater ? S.WaterCm : S.HeightCm);
		}
	}

	// (The mesh's stage runs to the end of the build.)
	SLONK_CHUNK_STAGE(Mesh);
	TUniquePtr<FDynamicMesh3> M = MakeUnique<FDynamicMesh3>();
	M->EnableAttributes();
	M->Attributes()->SetNumUVLayers(8);
	M->Attributes()->EnablePrimaryColors();
	FDynamicMeshNormalOverlay* NO = M->Attributes()->PrimaryNormals();
	FDynamicMeshUVOverlay* UV0 = M->Attributes()->GetUVLayer(0);
	FDynamicMeshUVOverlay* UV1 = M->Attributes()->GetUVLayer(1);
	FDynamicMeshUVOverlay* UV2 = M->Attributes()->GetUVLayer(2);
	FDynamicMeshUVOverlay* UV3 = M->Attributes()->GetUVLayer(3);
	FDynamicMeshUVOverlay* UV4 = M->Attributes()->GetUVLayer(4);
	FDynamicMeshUVOverlay* UV5 = M->Attributes()->GetUVLayer(5);
	FDynamicMeshUVOverlay* UV6 = M->Attributes()->GetUVLayer(6);
	FDynamicMeshUVOverlay* UV7 = M->Attributes()->GetUVLayer(7);
	FDynamicMeshColorOverlay* CO = M->Attributes()->PrimaryColors();

	const int32 GW = Steps + 1;
	TArray<int32> Vid; Vid.SetNumUninitialized(GW * GW);
	TArray<FVector3f> Normals; Normals.SetNumUninitialized(GW * GW);
	auto AddVert = [&](const FVector& Pv, const FVector3f& Nv, const FVector2f& A, const FVector2f& B, const FVector2f& C, const FVector2f& D, const FVector2f& E, const FVector2f& F, const FVector2f& Gc, const FVector2f& Hc, const FVector4f& Col)
	{
		const int32 V = M->AppendVertex(Pv);
		NO->AppendElement(Nv);
		UV0->AppendElement(A);
		UV1->AppendElement(B);
		UV2->AppendElement(C);
		UV3->AppendElement(D);
		UV4->AppendElement(E);
		UV5->AppendElement(F);
		UV6->AppendElement(Gc);
		UV7->AppendElement(Hc);
		CO->AppendElement(Col);
		return V;
	};
	FBox Bounds(ForceInit);
	// (On a world with no lineae and no geology of its own, and its land shaped by its water, their place in the vertex says how the
	// ground lies there, for its colour: M_PlanetTerrain's UV3.x, under nought.)
	const bool bLies = P.Geology == EGeology::None && P.Lineae <= 0.f && P.Detail.IsValid() && P.Detail->IsShaped();
	// (Which drawn points have one river all about them: their own stem, and every point beside them in the grid the same,
	// exactly. A triangle has its corners among any one corner's neighbours, so where one corner is so, all three are the
	// one river's: the material draws the river there from how far across it each lies. Blended stems told apart by their
	// length passed two rivers whose stems lie near on the circle, and drew a river between them.)
	TArray<uint8> OneRiver;
	OneRiver.SetNumZeroed(GW * GW);
	for (int32 j = 0; j <= Steps; ++j)
	{
		for (int32 i = 0; i <= Steps; ++i)
		{
			const uint16 Stem = Smp[(j + Margin) * W + (i + Margin)].RiverStem;
			bool bOne = Stem != 0;
			for (int32 dj = -1; dj <= 1 && bOne; ++dj)
			{
				for (int32 di = -1; di <= 1 && bOne; ++di)
				{
					const int32 Ii = i + di, Jj = j + dj;
					if (Ii < 0 || Jj < 0 || Ii > Steps || Jj > Steps) { continue; }
					bOne = Smp[(Jj + Margin) * W + (Ii + Margin)].RiverStem == Stem;
				}
			}
			OneRiver[j * GW + i] = bOne ? 1 : 0;
		}
	}
	// (The sea's and a lake's water's edge, to the pixel: on a chunk with any of their water, each vertex's depth under it,
	// signed, in km to a kilometre either way: under its water, as deep as it is; on land beside it (a vertex of the eight
	// about it in that water), as high as it stands over that water's level, below zero; further off, a kilometre. The
	// material draws the edge where that crosses zero between the vertices, straight across a triangle however coarse,
	// where a flag of the water blended between them gave out in steps along the mesh's rows. To a tenth of a millimetre:
	// taken as a metre at the least, a gentle beach's points were all a metre up or down, which is that flag again. None
	// (all 0) on a chunk with none of that water.)
	auto IsStill = [&](int32 k) { return Smp[k].bWater && !Smp[k].bModelRiver; };
	bool bStillWater = false;
	for (int32 j = 0; j <= Steps && !bStillWater; ++j) { for (int32 i = 0; i <= Steps && !bStillWater; ++i) { bStillWater = IsStill((j + Margin) * W + (i + Margin)); } }
	auto EdgeDepthKm = [&](int32 k)
	{
		if (!bStillWater) { return 0.f; }
		const FPlanetTerrainSample& S = Smp[k];
		if (IsStill(k)) { return (float)FMath::Clamp((S.WaterCm - S.HeightCm) / 1.0e5, 1.0e-7, 1.0); }
		// (Beside two waters at different levels, a lagoon's by the sea, the lower's: the land stands over it by the most, so
		// neither edge is drawn onto the land.)
		double Level = 1.0e30;
		for (int32 dj = -1; dj <= 1; ++dj) { for (int32 di = -1; di <= 1; ++di) { const int32 Kn = k + di + dj * W; if (Kn != k && IsStill(Kn)) { Level = FMath::Min(Level, Smp[Kn].WaterCm); } } }
		if (Level > 1.0e29) { return -1.f; }
		// (Dry ground under that level, behind a lip: a metre over it, so the edge stays off it.)
		return S.HeightCm > Level ? (float)FMath::Clamp((Level - S.HeightCm) / 1.0e5, -1.0, -1.0e-7) : -1.0e-3f;
	};
	// (How salt the water beside a point on land is; and in an estuary's or a wide delta channel's own water one more than how salt
	// that is, so the material tells it from the salt of a narrow arm's banks, which is laid between them and it. The sea's
	// points beside such water, off its mouth, as salt as it: with none, a line of the river's water lay across the mouth. And one more
	// on its own banks, but where they are next to fresh: or the river's water came back in a fringe along them, and in teeth and
	// dashes where the channel is but a few points wide.)
	auto SaltOf = [&](int32 k)
	{
		const FPlanetTerrainSample& S = Smp[k];
		if (S.bWater && S.Brackish > 0.f) { return 1.f + S.Brackish; }
		if (S.bWater ? FMath::Abs(S.RiverS) < 1.f : S.Brackish < 0.1f) { return S.Brackish; }
		float Salt = 0.f;
		for (int32 dj = -1; dj <= 1; ++dj) { for (int32 di = -1; di <= 1; ++di) { const FPlanetTerrainSample& Nb = Smp[k + di + dj * W]; if (Nb.bWater) { Salt = FMath::Max(Salt, Nb.Brackish); } } }
		return Salt > 0.f ? 1.f + (S.bWater ? Salt : S.Brackish) : S.Brackish;
	};
	for (int32 j = 0; j <= Steps; ++j)
	{
		for (int32 i = 0; i <= Steps; ++i)
		{
			const int32 k = (j + Margin) * W + (i + Margin);
			const FPlanetTerrainSample& S = Smp[k];
			const FVector& D = Dirs[k];
			FVector N;
			if (S.bWater)
			{
				N = D;
			}
			else
			{
				const FVector Du = Pos[k + 1] - Pos[k - 1];
				const FVector Dv = Pos[k + W] - Pos[k - W];
				N = FVector::CrossProduct(Du, Dv).GetSafeNormal();
				if (FVector::DotProduct(N, D) < 0.0) { N = -N; }
				if (N.IsNearlyZero()) { N = D; }
			}
			const float Slope = (float)FMath::Clamp(1.0 - FVector::DotProduct(N, D), 0.0, 1.0);
			const float HeightN = (float)(S.HeightCm / FMath::Max(S.HeightCm >= 0.0 ? P.ReliefCm : P.OceanDepthCm, 1.0));
			const FVector3f Nf(N);
			Normals[j * GW + i] = Nf;
			// (The land model's rivers: how far across the nearest it lies, signed, in its half-widths, and whether it has one
			// river all about it (above), so the material can tell where a triangle is the one river's and draw it there to the
			// pixel; and whether the point is in a river's water, for where it is not. A river's water is drawn from them
			// alone, the sea's and a lake's from how deep they lie (EdgeDepthKm).)
			// (Not a river far narrower than the cells, which a point may yet fall in: a whole cell was painted as water, and small
			// rivers were rows of blue dots from orbit. It is drawn from how far across it the points lie, where that is had.)
			// (But where its bed is cut under the sea's level, and its water is the sea's: by that at any size of cell.)
			const bool bInRiver = S.bModelRiver || (FMath::Abs(S.RiverS) < 1.f && (LevelCellCm < 2.5e4 || S.HeightCm < 0.0));
			Out.Surface.Include(IsStill(k), bInRiver || S.RiverStem != 0, S.WaterCm - S.HeightCm);
			Vid[j * GW + i] = AddVert(Pos[k], Nf, FVector2f(HeightN, Slope), FVector2f(S.Wet, S.Rock), FVector2f(S.Ice, S.Glacier > 0.f && S.Canyon <= 0.f ? -S.Glacier : S.Canyon), FVector2f(bLies ? -0.5f * (3.f + FMath::Clamp(S.Lie, -1.f, 1.f)) : P.Geology != EGeology::None ? S.Geo : S.Linea,
				// (Where that place says how the ground lies, a dune's sand goes under nought in the forest's: no wood stands on it.)
				bLies && S.Linea > 0.f ? -S.Linea : Cover.IsValidIndex(j * GW + i) ? Cover[j * GW + i] : 0.f),
				FVector2f(S.RiverS, OneRiver[j * GW + i] ? 1.f : 0.f), FVector2f(S.Salt, bInRiver ? 1.f : 0.f),
				FVector2f(S.Sheltered, SaltOf(k)),
				// (The reeds in a layer of their own (UV7), not netted against the salt crust in UV5: where the two meet, a crust's
				// edge giving way to a bed, both are kept, and the crust is drawn where the reeds are not, whatever grows.)
				// The negative half of the reed channel carries concentrated
				// downhill supply under glacial ice.
				FVector2f(S.Glacier > 0.f && S.Canyon <= 0.f ? -S.IceFlow : Reeds.IsValidIndex(j * GW + i) ? Reeds[j * GW + i] : 0.f, EdgeDepthKm(k)),
				// (The colour's green: the sea's water. A lake's has none, though it is still water too (UV7's depth): so the material
				// tells the two apart, whose beds may lie as low.)
				FVector4f(S.Crater, IsStill(k) && !S.bLakeWater ? 1.f : 0.f, S.Wall, S.Stratum));
			Bounds += Pos[k];
		}
	}
	TArray<int32> Tris;
	auto AddTri = [&](int32 A, int32 B, int32 C)
	{
		const int32 T = M->AppendTriangle(FIndex3i(A, B, C));
		if (T >= 0)
		{
			NO->SetTriangle(T, FIndex3i(A, B, C));
			UV0->SetTriangle(T, FIndex3i(A, B, C));
			UV1->SetTriangle(T, FIndex3i(A, B, C));
			UV2->SetTriangle(T, FIndex3i(A, B, C));
			UV3->SetTriangle(T, FIndex3i(A, B, C));
			UV4->SetTriangle(T, FIndex3i(A, B, C));
			UV5->SetTriangle(T, FIndex3i(A, B, C));
			UV6->SetTriangle(T, FIndex3i(A, B, C));
			UV7->SetTriangle(T, FIndex3i(A, B, C));
			CO->SetTriangle(T, FIndex3i(A, B, C));
			Tris.Add(T);
		}
	};
	for (int32 j = 0; j < Steps; ++j)
	{
		for (int32 i = 0; i < Steps; ++i)
		{
			const int32 A = Vid[j * GW + i], B = Vid[j * GW + i + 1], C = Vid[(j + 1) * GW + i], D = Vid[(j + 1) * GW + i + 1];
			AddTri(A, C, B);
			AddTri(B, C, D);
		}
	}
	// Skirt: the border loop dropped a little below the surface hides the hairline gap against a neighbour at
	// another depth. Two per cent of the edge covers the height a coarser neighbour can miss by (the octaves
	// between the two levels' cutoffs); a cell and a half was a metre on fine chunks, nothing like it.
	double SkirtCm = FMath::Max(FMath::Max(CellCm * 1.5, N_EdgeCm * 0.02), 100.0);
	// (The land shaped by its water comes from a coarser grid on the chunks of some 40 km, and again of some 160 km: the two
	// have hills of their own, some 300 and 500 m apart at one place in ten in a range. A kilometre and more down there, so what
	// stands between them is the land's side and not a hole.)
	if (P.Detail.IsValid() && P.Detail->IsShaped() && CellCm > 1.5e4) { SkirtCm = FMath::Max(SkirtCm, 1.2e5); }
	TArray<int32> Loop;
	for (int32 i = 0; i <= Steps; ++i) { Loop.Add(i); }
	for (int32 j = 1; j <= Steps; ++j) { Loop.Add(j * GW + Steps); }
	for (int32 i = Steps - 1; i >= 0; --i) { Loop.Add(Steps * GW + i); }
	for (int32 j = Steps - 1; j >= 1; --j) { Loop.Add(j * GW); }
	// A strange world's own geology stands far taller than that between one level and the next: a spire a coarser
	// neighbour draws broader and lower, a crystal column it does not draw at all. Where the chunk's border is marked
	// and its mesh is fine enough to be shaped, the skirt hangs as far as the kind's shapes stand, so a spire or a
	// prism the border cuts through has a back to it.
	if (P.Geology != EGeology::None && MinWavelength < SlonkTerrain::RefineStartCm)
	{
		float Marked = 0.f;
		for (int32 G : Loop) { Marked = FMath::Max(Marked, Smp[(G / GW + Margin) * W + (G % GW + Margin)].Geo); }
		SkirtCm = FMath::Max(SkirtCm, SlonkTerrain::GeologyReliefCm(P, Marked));
	}
	// And where it crosses a range's crags and ledges, as far as a coarser mesh cuts across them.
	if (MinWavelength < SlonkTerrain::RefineStartCm)
	{
		for (int32 G : Loop) { SkirtCm = FMath::Max(SkirtCm, SlonkTerrain::LedgeReliefCm(P, Smp[(G / GW + Margin) * W + (G % GW + Margin)])); }
	}
	TArray<int32> Lower;
	for (int32 G : Loop)
	{
		const int32 V = Vid[G];
		const int32 i = G % GW, j = G / GW;
		const int32 k = (j + Margin) * W + (i + Margin);
		const FVector Pv = M->GetVertex(V) - Dirs[k] * SkirtCm;
		Lower.Add(AddVert(Pv, Normals[G], UV0->GetElement(V), UV1->GetElement(V), UV2->GetElement(V), UV3->GetElement(V), UV4->GetElement(V), UV5->GetElement(V), UV6->GetElement(V), UV7->GetElement(V), CO->GetElement(V)));
	}
	for (int32 k = 0; k < Loop.Num(); ++k)
	{
		const int32 Pa = Vid[Loop[k]], Qa = Vid[Loop[(k + 1) % Loop.Num()]];
		const int32 Pd = Lower[k], Qd = Lower[(k + 1) % Loop.Num()];
		AddTri(Pa, Qa, Pd);
		AddTri(Qa, Qd, Pd);
	}
	// Faces outward whatever the cube face's handedness.
	if (Tris.Num() > 0)
	{
		const FIndex3i T0 = M->GetTriangle(Tris[0]);
		const FVector Centroid = (M->GetVertex(T0.A) + M->GetVertex(T0.B) + M->GetVertex(T0.C)) / 3.0 + Origin;
		if (FVector::DotProduct(M->GetTriNormal(Tris[0]), Centroid) < 0.0)
		{
			M->ReverseOrientation(false);
		}
	}
	// Cosmetic ice rides the sea, separate from the terrain height field.
	// Ice facets use Unreal winding independently of the cube face.
	if (bStillWater && FMath::Abs(CentreDir.Z) + N_EdgeCm * 2.0 / R > P.IceCapStart - 0.06)
	{
		SlonkLand::FNoDetailTiles NoTiles;
		SlonkIce::VisitCells(P, Face, Depth, X, Y, [&](const FVector& Up, FRandomStream& Stream, double SpanCm)
		{
			// Use the same wavelength at every LOD. Open water only, clear
			// of beds, shallow shelves, river mouths and closed basins.
			if (!SlonkIce::Offshore(SlonkTerrain::Sample(P, Up, 1.e4))) { return; }
			Out.Surface.Include(false, false, 0.); // Solid iceberg facets share the water mesh.
			const FVector Centre = Up * R - Origin;
			SlonkIce::Berg(Up, Stream, SpanCm, [&](const FVector& Offset, const FVector& Normal, double Height)
			{
				const FVector2f Zero(0.f, 0.f);
				Bounds += Centre + Offset;
				const float Elevation = static_cast<float>(FVector::DotProduct(Offset, Up) / Height);
				return AddVert(Centre + Offset, FVector3f(Normal), FVector2f(0.f, 1.f - static_cast<float>(FVector::DotProduct(Normal, Up))),
					Zero, FVector2f(2.f, Elevation), Zero, Zero, Zero, Zero, Zero, FVector4f(0.f, 0.f, 0.f, 0.f));
			}, AddTri);
		});
	}
	Out.Mesh = MoveTemp(M);
	Out.Origin = Origin;
	Out.LocalBounds = Bounds;
}
