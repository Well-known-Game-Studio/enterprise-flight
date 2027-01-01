#include "PlanetPostProcess.h"

#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Fog.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#if WITH_EDITOR
#include "MaterialShared.h"
#include "ShaderCore.h"
#endif

namespace SlonkPlanetPost
{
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
