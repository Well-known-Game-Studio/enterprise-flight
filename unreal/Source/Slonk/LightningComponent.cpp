#include "LightningComponent.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FogComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "PlanetBody.h"
#include "PlanetTerrain.h"
#include "PlanetTerrainComponent.h"
#include "PrecipComponent.h"

namespace SlonkLightningComponentDetail
{
	// The bolt's material (tools/planet_materials/lightning_material.py): unlit, additive, drawn after motion blur, its
	// colour (Color) and radiance (Brightness) set as it flashes. Without it no bolt is drawn; the light and the glow are.
	const TCHAR* BoltMaterialPath = TEXT("/Game/Slonk/Materials/M_LightningBolt.M_LightningBolt");
	const TCHAR* BoltMaterialPackage = TEXT("/Game/Slonk/Materials/M_LightningBolt");
	/** A flash's light at its peak, candela: a stroke 5 km off lights the land with some 80 lux (little against the day,
	 *  the night lit up as by a dusk). A flash within the cloud half that, from its base. */
	constexpr float FlashCandela = 2.0e9f;
	/** The channel's own radiance, against a sunlit cloud's: blinding, so that even a downpour's veil leaves it white. */
	constexpr float ChannelGain = 3000.f;
}

UPlanetLightningComponent::UPlanetLightningComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UPlanetLightningComponent::EnsureParts()
{
	using namespace SlonkLightningComponentDetail;
	if (bPartsMade) { return; }
	bPartsMade = true;
	AActor* Owner = GetOwner();
	// The bolt: a cylinder for each of its segments, placed in the world each flash (its own transform, not the planet's).
	Bolt = NewObject<UInstancedStaticMeshComponent>(Owner, NAME_None, RF_Transient);
	Bolt->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
	Bolt->SetMobility(EComponentMobility::Movable);
	Bolt->SetCastShadow(false);
	Bolt->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Bolt->SetVisibility(false);
	Bolt->RegisterComponent();
	UMaterialInterface* Mat = nullptr;
	if (FPackageName::DoesPackageExist(BoltMaterialPackage)) { Mat = LoadObject<UMaterialInterface>(nullptr, BoltMaterialPath); }
	if (Mat)
	{
		BoltMID = UMaterialInstanceDynamic::Create(Mat, this);
		Bolt->SetMaterial(0, BoltMID);
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("Weather: %s not usable, no lightning bolt is drawn (its light and glow are)."), BoltMaterialPath);
	}
	// The flash's light on the land: no shadows (a flash lasts a few frames), reaching 30 km.
	Light = NewObject<UPointLightComponent>(Owner, NAME_None, RF_Transient);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetCastShadows(false);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->bUseInverseSquaredFalloff = true;
	Light->SetAttenuationRadius(3.0e6f);
	Light->SetSourceRadius(3.0e4f);
	Light->SetVisibility(false);
	Light->RegisterComponent();
}

void UPlanetLightningComponent::Hide()
{
	if (Bolt && Bolt->IsVisible()) { Bolt->SetVisibility(false); }
	if (Light && Light->IsVisible()) { Light->SetVisibility(false); }
	GlowRadiance = FLinearColor::Black;
}

void UPlanetLightningComponent::Suspend()
{
	bForced = false;
	Hide();
}

void UPlanetLightningComponent::Force(float DistanceM, float Bearing, SlonkLightning::EFlashKind Kind)
{
	UWorld* World = GetWorld();
	if (!World) { return; }
	Forced = SlonkLightning::ForcedFlash(World->GetTimeSeconds(), DistanceM, Bearing, Kind, (uint32)GFrameCounter);
	bForced = true;
}

bool UPlanetLightningComponent::GetGlow(FVector& OutWorld, FLinearColor& OutRadiance, float& OutReachM) const
{
	if (GlowRadiance.R + GlowRadiance.G + GlowRadiance.B <= 0.f) { return false; }
	OutWorld = GlowWorld;
	OutRadiance = GlowRadiance;
	OutReachM = GlowReachM;
	return true;
}

FVector UPlanetLightningComponent::FlashGround(const APlanetBody& Planet, const FVector& ViewLocationWorld, const SlonkLightning::FFlash& F, double& OutGroundM, FVector& OutUp) const
{
	const FVector Centre = Planet.GetActorLocation();
	const FVector Up = (ViewLocationWorld - Centre).GetSafeNormal();
	// North toward the spin axis's pole, east across it.
	const FVector Axis = Planet.GetActorUpVector();
	FVector North = Axis - Up * FVector::DotProduct(Axis, Up);
	North = North.IsNearlyZero() ? FVector::CrossProduct(Up, FVector::RightVector).GetSafeNormal() : North.GetSafeNormal();
	const FVector East = FVector::CrossProduct(North, Up);
	const double A = (double)F.DistanceM * 100.0 / FMath::Max(Planet.GetRadiusCm(), 1.0);
	const FVector Dir = (Up * FMath::Cos(A) + (North * FMath::Cos((double)F.Bearing) + East * FMath::Sin((double)F.Bearing)) * FMath::Sin(A)).GetSafeNormal();
	OutUp = Dir;
	// A giant has no ground: its flashes are within the storm's tower about the camera's own depth, three km under it
	// (their light drawn at the camera's height), no deeper than its water clouds.
	if (!Planet.Terrain)
	{
		float BottomKm = 0.f, TopKm = 0.f;
		Planet.GiantDeckSpanKm(BottomKm, TopKm);
		const double CamM = (FVector::Dist(ViewLocationWorld, Centre) - Planet.GetRadiusCm()) / 100.0;
		OutGroundM = FMath::Max(CamM - 3000.0, (double)BottomKm * 1000.0);
		return Centre + Dir * (Planet.GetRadiusCm() + OutGroundM * 100.0);
	}
	const FVector DirLocal = Planet.Terrain->GetComponentTransform().InverseTransformVectorNoScale(Dir).GetSafeNormal();
	const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(Planet.Terrain->GetParams(), DirLocal, 5.0e4);
	OutGroundM = SlonkTerrain::OverSeaCm(Planet.Terrain->GetParams(), S.bWater ? S.WaterCm : S.HeightCm) / 100.0;
	return Centre + Dir * (Planet.GetRadiusCm() + OutGroundM * 100.0);
}

void UPlanetLightningComponent::UpdateView(const APlayerController* PC, const FVector& ViewLocationWorld)
{
	using namespace SlonkLightning;
	using namespace SlonkLightningComponentDetail;
	APlanetBody* Planet = Cast<APlanetBody>(GetOwner());
	UWorld* World = GetWorld();
	// (A world with ground, or a giant: among its decks, where its flashes are all within the cloud.)
	const bool bGiant = Planet && Planet->IsGiant();
	if (!Planet || !World || (!Planet->Terrain && !bGiant)) { return; }
	const double AltitudeCm = FVector::Dist(ViewLocationWorld, Planet->GetActorLocation()) - Planet->GetRadiusCm();
	float DeckBottomKm = 0.f, DeckTopKm = 0.f;
	if (bGiant) { Planet->GiantDeckSpanKm(DeckBottomKm, DeckTopKm); }
	if (!Enabled() || AltitudeCm > (bGiant ? (double)DeckTopKm * 1.0e5 : 4.0e6))
	{
		Hide();
		return;
	}
	const double Now = World->GetTimeSeconds();
	const SlonkPrecip::FSkyOver Sky = Planet->Precip ? Planet->Precip->GetSky() : SlonkPrecip::FSkyOver();
	const FStormLook Look = Planet->GetStormLook();
	Near.Kind = Sky.Kind;
	Near.Storm = Sky.Storm;
	Near.LookRate = Look.LightningRate;
	Near.Seed = (Planet->Terrain ? GetTypeHash(Planet->Terrain->GetParams().Seed) : GetTypeHash(Planet->GetRadiusCm())) ^ 0x6a09e667u;

	FFlash Flashes[6];
	int32 N = FlashesAt(Near, Now, Flashes, 5);
	if (bForced)
	{
		if (Now < Forced.StartSec + FlashLifeSec) { Flashes[N++] = Forced; }
		else { bForced = false; }
	}
	// (On a giant all within the cloud, `weather flash`'s too: it has no ground to strike.)
	if (bGiant) { for (int32 I = 0; I < N; ++I) { Flashes[I].Kind = EFlashKind::InCloud; } }
	// The brightest now lights the land and the cloud; the latest to the ground with its channel lit is drawn.
	int32 Brightest = -1, Bolted = -1;
	float BestB = 0.f;
	for (int32 I = 0; I < N; ++I)
	{
		const double T = Now - Flashes[I].StartSec;
		const float B = BrightnessAt(Flashes[I], T);
		if (B > BestB) { BestB = B; Brightest = I; }
		if (Flashes[I].Kind == EFlashKind::ToGround && ChannelAt(Flashes[I], T) > 0.f) { Bolted = I; }
		if (Flashes[I].StartSec > LastFlash.StartSec || LastSeenAt < 0.0) { LastFlash = Flashes[I]; LastSeenAt = Now; ++Seen; }
	}
	if (Brightest < 0 || BestB <= 1.0e-3f)
	{
		Hide();
		return;
	}
	EnsureParts();
	// A sunlit cloud's radiance, which the storm look's brightness is a share of (as the cloud shell has it).
	float SunLux = 30.f;
	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		if (const UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(It->GetLightComponent())) { SunLux = L->Intensity; break; }
	}
	const float Sunlit = SunLux / UE_PI * 0.75f;
	// (A giant's flash is lit three km over where FlashGround puts it: at the camera's height.)
	const double BaseM = (double)Planet->Style.CloudBaseKm * 1000.0;
	auto BaseFor = [&](double GroundM) { return bGiant ? GroundM + 3000.0 : BaseM; };
	{
		const FFlash& F = Flashes[Brightest];
		double GroundM = 0.0;
		FVector Up;
		const FVector Ground = FlashGround(*Planet, ViewLocationWorld, F, GroundM, Up);
		const double HeightM = FMath::Max(BaseFor(GroundM) - GroundM, 300.0);
		const bool bCloud = F.Kind == EFlashKind::InCloud;
		// The light: a third of the way up a bolt, at the cloud's base for a flash within it.
		Light->SetWorldLocation(Ground + Up * (HeightM * (bCloud ? 1.0 : 0.35) * 100.0));
		Light->SetLightColor(Look.LightningColor);
		Light->SetIntensity(FlashCandela * BestB * (bCloud ? 0.5f : 1.f));
		if (!Light->IsVisible()) { Light->SetVisibility(true); }
		// The cloud's base lit from within over it, over a few kilometres.
		GlowWorld = Ground + Up * (HeightM * 100.0);
		GlowRadiance = Look.LightningColor * (Look.LightningBrightness * Sunlit * 0.2f * BestB);
		GlowReachM = bCloud ? 2500.f : 1500.f;
	}
	if (Bolted >= 0 && BoltMID && Bolt)
	{
		const FFlash& F = Flashes[Bolted];
		double GroundM = 0.0;
		FVector Up;
		const FVector Ground = FlashGround(*Planet, ViewLocationWorld, F, GroundM, Up);
		const float HeightM = (float)FMath::Max(BaseM - GroundM, 300.0);
		const float DistM = (float)(FVector::Dist(ViewLocationWorld, Ground + Up * (HeightM * 50.0)) / 100.0);
		// Three pixels wide at least wherever it is (a stroke's glowing channel is a few metres across).
		const float WidthM = FMath::Max(3.f, DistM * 0.003f);
		// Its path made once a flash; its segments laid each frame it shows (a few hundred, as wide as the distance needs).
		if (F.Seed != BoltSeed)
		{
			BoltSeed = F.Seed;
			BoltPath(F.Seed, HeightM, Path);
		}
		TArray<FTransform> Xf;
		Xf.Reserve(Path.Num());
		for (const FBoltSegment& S : Path)
		{
			const FVector A = FVector(S.A) * 100.0, B = FVector(S.B) * 100.0;
			const FVector D = B - A;
			const double Len = D.Size();
			if (Len < 1.0) { continue; }
			const double W = WidthM * S.Width;
			Xf.Add(FTransform(FRotationMatrix::MakeFromZ(D / Len).ToQuat(), (A + B) * 0.5, FVector(W, W, Len / 100.0)));
		}
		Bolt->SetWorldLocationAndRotation(Ground, FRotationMatrix::MakeFromZ(Up).ToQuat());
		Bolt->ClearInstances();
		Bolt->AddInstances(Xf, false, false);
		// As bright as its strokes, veiled by the rain or fog between it and the camera.
		float Ext = 0.f;
		if (Planet->Fog) { Ext = Planet->Fog->GetShown().FogExt + Planet->Fog->GetShown().VeilExt; }
		const float Veiled = FMath::Exp(-Ext * DistM);
		BoltMID->SetVectorParameterValue(TEXT("Color"), Look.LightningColor);
		BoltMID->SetScalarParameterValue(TEXT("Brightness"), Sunlit * ChannelGain * F.Peak * ChannelAt(F, Now - F.StartSec) * Veiled);
		if (!Bolt->IsVisible()) { Bolt->SetVisibility(true); }
	}
	else if (Bolt && Bolt->IsVisible())
	{
		Bolt->SetVisibility(false);
	}
}

FString UPlanetLightningComponent::Describe() const
{
	using namespace SlonkLightning;
	const float Rate = PerMinute(Near);
	const APlanetBody* Planet = Cast<APlanetBody>(GetOwner());
	const bool bGiant = Planet && Planet->IsGiant();
	FString S = bGiant ? FString::Printf(TEXT("lightning: %.1f flashes a minute within %.0f km, all within the cloud"), Rate, FlashReachM / 1000.f)
		: FString::Printf(TEXT("lightning: %.1f flashes a minute within %.0f km (%.0f%% to the ground)"), Rate, FlashReachM / 1000.f, GroundShare(Near.Kind) * 100.f);
	if (Seen > 0)
	{
		S += FString::Printf(TEXT("; %d seen, the last %s %.1f km off"), Seen, LastFlash.Kind == EFlashKind::ToGround ? TEXT("to the ground") : TEXT("within the cloud"), LastFlash.DistanceM / 1000.f);
	}
	return S;
}
