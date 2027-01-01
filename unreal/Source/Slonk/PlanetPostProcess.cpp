#include "PlanetPostProcess.h"
#include "TerrainSurfaces.h"

#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Fog.h"
#include "Precipitation.h"
#include "FishSplash.h"
#include "HerdDust.h"
#include "PSOPrecache.h"
#include "PipelineStateCache.h"
#include "LocalVertexFactory.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#if WITH_EDITOR
#include "MaterialShared.h"
#include "ShaderCore.h"
#endif

namespace SlonkPlanetPost
{
#if UE_WITH_PSO_PRECACHING
	static TAutoConsoleVariable<int32> CVarPlanetPSO(TEXT("slonk.Terrain.Precache"), 1,
		TEXT("Prepare terrain and atmospheric pipelines at game-world startup on supported RHIs."));
	// DynamicMesh uses FLocalVertexFactory, but BaseDynamicMeshComponent doesn't
	// collect precache data. Use its movable, non-lightmapped parameters here.
	static constexpr const TCHAR* Layers[] = {
		SlonkSurface::Full, SlonkSurface::Dry, SlonkSurface::Water, SlonkSurface::Far,
		TEXT("/Game/Slonk/Materials/M_SlonkVolumetricCloud.M_SlonkVolumetricCloud"),
		TEXT("/Game/Slonk/Materials/M_LF_CloudShadow.M_LF_CloudShadow"),
		TEXT("/Game/Slonk/Materials/M_WorldClouds.M_WorldClouds"),
		TEXT("/Game/Slonk/Materials/M_GiantDecks.M_GiantDecks")
	};

	static bool PrecacheEnabled()
	{
		return CVarPlanetPSO.GetValueOnGameThread() != 0 && PipelineStateCache::IsPSOPrecachingEnabled();
	}

	static void QueuePipelines()
	{
		FPSOPrecacheVertexFactoryDataList Factories;
		Factories.Add(FPSOPrecacheVertexFactoryData(&FLocalVertexFactory::StaticType));
		FGraphEventArray Jobs;
		TArray<FMaterialPSOPrecacheRequestID> IDs;
		for (const TCHAR* LayerPath : Layers)
		{
			UMaterialInterface* Layer = Cast<UMaterialInterface>(FSoftObjectPath(LayerPath).ResolveObject());
			if (!Layer) { continue; }
			FPSOPrecacheParams Params;
			Params.bUsesIndirectLightingCache = false;
			if (LayerPath == SlonkSurface::Full || LayerPath == SlonkSurface::Dry || LayerPath == SlonkSurface::Water || LayerPath == SlonkSurface::Far)
			{
				Params.SetMobility(EComponentMobility::Movable);
				Params.bStaticLighting = false;
				Params.bAnyMaterialHasWorldPositionOffset = Layer->IsUsingWorldPositionOffset_Concurrent(GMaxRHIShaderPlatform);
			}
			// The shadowed terrain request includes the unshadowed base and depth passes.
			const int32 Before = Jobs.Num();
			Jobs.Append(Layer->PrecachePSOs(Factories, Params, EPSOPrecachePriority::High, IDs));
			UE_LOG(LogTemp, Log, TEXT("Planet PSO %s submitted, %d pending events"), *Layer->GetName(), Jobs.Num() - Before);
		}
		if (!Jobs.IsEmpty())
		{
			const double Start = FPlatformTime::Seconds();
			FFunctionGraphTask::CreateAndDispatchWhenReady([Start]()
			{
				UE_LOG(LogTemp, Log, TEXT("Planet PSO requests completed asynchronously in %.2f ms"), (FPlatformTime::Seconds() - Start) * 1000.0);
			}, TStatId(), &Jobs, ENamedThreads::GameThread);
		}
	}
#endif
	static const TCHAR* Path(UPlanetPostProcess::EPass Pass)
	{
		switch (Pass)
		{
		case UPlanetPostProcess::EPass::Fog: return SlonkFog::FogMaterialPath;
		case UPlanetPostProcess::EPass::CloudFlash: return TEXT("/Game/Slonk/Materials/M_PP_CloudFlash.M_PP_CloudFlash");
		case UPlanetPostProcess::EPass::GiantFlash: return TEXT("/Game/Slonk/Materials/M_PP_GiantFlash.M_PP_GiantFlash");
		default: checkNoEntry(); return nullptr;
		}
	}

	static UMaterialInterface* Find(UPlanetPostProcess::EPass Pass)
	{
		return Cast<UMaterialInterface>(FSoftObjectPath(Path(Pass)).ResolveObject());
	}
}

bool UPlanetPostProcess::Prepare(UMaterialInterface& Mat, UWorld* World)
{
#if WITH_EDITOR
	if (!World || !FApp::CanEverRender()) { return false; }
	// UKismetRenderingLibrary::DrawMaterialToRenderTarget calls EnsureIsComplete, which
	// blocks on missing shaders. Queue the work early and let the existing shell draw
	// until the volume and all of its maps are safe to use. Also cover editor preview
	// worlds that render below the maximum feature level.
	const auto PrepareLevel = [&Mat](ERHIFeatureLevel::Type Level)
	{
		auto* Resource = Mat.GetMaterialResource(GetFeatureLevelShaderPlatform_Checked(Level));
		if (!Resource) { return false; }
		if (Resource->IsGameThreadShaderMapComplete()) { return true; }
		Resource->SubmitCompileJobs_GameThread(EShaderCompileJobPriority::High);
		return false;
	};
	const bool bReady = PrepareLevel(World->GetFeatureLevel());
	return World->GetFeatureLevel() == GMaxRHIFeatureLevel ? bReady : PrepareLevel(GMaxRHIFeatureLevel) && bReady;
#else
	return true;
#endif
}

void UPlanetPostProcess::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (!GetWorld()->IsGameWorld() || !FApp::CanEverRender() || GetWorld()->GetNetMode() == NM_DedicatedServer) { return; }
	TArray<FSoftObjectPath> Paths;
	for (uint8 I = 0; I < (uint8)EPass::Count; ++I)
	{
		const FSoftObjectPath Asset(SlonkPlanetPost::Path((EPass)I));
		if (FPackageName::DoesPackageExist(Asset.GetLongPackageName())) { Paths.Add(Asset); }
	}
#if UE_WITH_PSO_PRECACHING
	UE_LOG(LogTemp, Log, TEXT("Planet PSO engine=%d early=%d"), int32(PipelineStateCache::IsPSOPrecachingEnabled()), int32(SlonkPlanetPost::PrecacheEnabled()));
	if (SlonkPlanetPost::PrecacheEnabled())
	{
		for (const TCHAR* Path : SlonkPlanetPost::Layers)
		{
			const FSoftObjectPath Asset(Path);
			if (FPackageName::DoesPackageExist(Asset.GetLongPackageName())) { Paths.Add(Asset); }
		}
		// The first low-altitude view can reach synchronous loads for the
		// spring decals and Niagara systems. Stream these with the atmosphere.
		const TCHAR* SurfaceEffects[] = {
			SlonkFauna::HerdDustPath, SlonkFauna::FishSplashPath, SlonkPrecip::PrecipPath,
			TEXT("/Game/Slonk/Materials/M_HotGround.M_HotGround"),
			TEXT("/Game/Slonk/Materials/M_HotSpring.M_HotSpring"),
			TEXT("/Game/Slonk/Materials/M_Steam.M_Steam"),
			TEXT("/Game/Slonk/Materials/M_LightningBolt.M_LightningBolt")
		};
		for (const TCHAR* Path : SurfaceEffects)
		{
			const FSoftObjectPath Asset(Path);
			if (FPackageName::DoesPackageExist(Asset.GetLongPackageName())) { Paths.Add(Asset); }
		}
	}
#endif
	// Hold the streamable handle through GC, even between visits to planets.
	if (!Paths.IsEmpty())
	{
		Request = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,
			FStreamableDelegate::CreateUObject(this, &UPlanetPostProcess::Loaded));
	}
	if (!Request) { bLoaded = true; }
}

void UPlanetPostProcess::Loaded()
{
	bLoaded = true;
#if UE_WITH_PSO_PRECACHING
	if (SlonkPlanetPost::PrecacheEnabled()) { SlonkPlanetPost::QueuePipelines(); }
#endif
	for (uint8 I = 0; I < (uint8)EPass::Count; ++I)
	{
		if (UMaterialInterface* Mat = SlonkPlanetPost::Find((EPass)I))
		{
			const bool bReady = Prepare(*Mat, GetWorld());
			UE_LOG(LogTemp, Log, TEXT("Planet pass %s prepared at startup (%s)"), *Mat->GetName(), bReady ? TEXT("ready") : TEXT("compiling"));
		}
	}
}

UMaterialInterface* UPlanetPostProcess::Ready(UWorld* World, EPass Pass, bool& bMissing)
{
	UPlanetPostProcess* State = World ? World->GetSubsystem<UPlanetPostProcess>() : nullptr;
	if (!State || !State->bLoaded) { return nullptr; }
	UMaterialInterface* Mat = SlonkPlanetPost::Find(Pass);
	if (!Mat)
	{
		bMissing = true;
		UE_LOG(LogTemp, Warning, TEXT("Planet pass %s missing, continuing without it"), SlonkPlanetPost::Path(Pass));
		return nullptr;
	}
	if (!Prepare(*Mat, World)) { return nullptr; }
	UE_LOG(LogTemp, Verbose, TEXT("Planet pass %s ready for use"), *Mat->GetName());
	return Mat;
}

void UPlanetPostProcess::Deinitialize()
{
	if (Request) { Request->CancelHandle(); Request.Reset(); }
	Super::Deinitialize();
}
