#include "DistantStarsComponent.h"
#include "SlonkTiming.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "SlonkMaterials.h"
#include "StarBody.h"
#include "Nebula.h"
#include "PlanetBody.h"
#include "UObject/ConstructorHelpers.h"

UDistantStarsComponent::UDistantStarsComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// After the floating origin has shifted the world and the ship has moved for this frame.
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetUsingAbsoluteRotation(true);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneFinder(TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (PlaneFinder.Succeeded())
	{
		PlaneMesh = PlaneFinder.Object;
	}
	GlowMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_StarGlow.M_StarGlow")));
}

void UDistantStarsComponent::Rescan()
{
	Stars.Reset();
	Nebulae.Reset();
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AStarBody> It(World); It; ++It)
		{
			Stars.Add(*It);
		}
		for (TActorIterator<ANebula> It(World); It; ++It)
		{
			Nebulae.Add(*It);
		}
		Planets.Reset();
		for (TActorIterator<APlanetBody> It(World); It; ++It)
		{
			Planets.Add(*It);
		}
		Sunlight.Reset();
		if (TActorIterator<ADirectionalLight> FirstLight(World); FirstLight)
		{
			Sunlight = Cast<UDirectionalLightComponent>(FirstLight->GetLightComponent());
		}
	}
}

UStaticMeshComponent* UDistantStarsComponent::EnsureSprite(int32 Index)
{
	while (Sprites.Num() <= Index)
	{
		const int32 N = Sprites.Num();
		UStaticMeshComponent* Sprite = NewObject<UStaticMeshComponent>(GetOwner(), *FString::Printf(TEXT("DistantStar%d"), N));
		Sprite->SetupAttachment(this);
		Sprite->SetUsingAbsoluteRotation(true);
		Sprite->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Sprite->SetGenerateOverlapEvents(false);
		Sprite->CastShadow = false;
		Sprite->bCastDynamicShadow = false;
		Sprite->SetReceivesDecals(false);
		Sprite->bAffectDistanceFieldLighting = false;
		Sprite->bAffectDynamicIndirectLighting = false;
		Sprite->SetTranslucentSortPriority(1);
		if (PlaneMesh)
		{
			Sprite->SetStaticMesh(PlaneMesh);
		}
		UMaterialInstanceDynamic* Mid = nullptr;
		if (UMaterialInterface* Mat = SlonkMaterials::LoadOrFallback(GlowMaterial, TEXT("DistantStarGlow")))
		{
			Mid = UMaterialInstanceDynamic::Create(Mat, this);
			Sprite->SetMaterial(0, Mid);
		}
		Sprite->RegisterComponent();
		Sprites.Add(Sprite);
		SpriteMIDs.Add(Mid);
	}
	return Sprites[Index];
}

void UDistantStarsComponent::DescribeSky(const FVector& Here, bool bSole, bool bSolePlanets, TArray<FDistantLook>& Out) const
{
	Out.Reset();
	for (const TWeakObjectPtr<AStarBody>& Weak : Stars)
	{
		const AStarBody* Star = Weak.Get();
		if (!Star)
		{
			continue;
		}
		const FVector To = Star->GetActorLocation() - Here;
		const double Dist = To.Size();
		if (Dist < 1.0 || (!bSole && Dist <= AStarBody::GlowHandStartCm))
		{
			continue;
		}
		FDistantLook& L = Out.AddDefaulted_GetRef();
		L.Dir = To / Dist;
		L.Dist = Dist;

		// True angular diameter of the photosphere, projected onto the sprite distance.
		const double StarRadius = Star->GetRadiusCm();
		// True to size, colour and brightness where it takes over from the star itself; the far look further out.
		const double Blend = AStarBody::FarLookBlend(Dist, StarRadius, ScaleFullDistance);
		const double SizeScale = FMath::Lerp(1.0, (double)ApparentSizeScale, Blend);
		const double DiscWidth = 2.0 * LimbTan(StarRadius, Dist) * SpriteDistance * SizeScale;
		const double FarRatio = FMath::Clamp(FarDimStartCm / Dist, 0.0, 1.0);
		const double FarGlow = FMath::Pow(FarRatio, (double)FarDimIntensityExp);
		const double FarSize = FMath::Clamp(FMath::Pow(FarRatio, 0.25), 0.25, 1.0);
		// A far star is a point: its colour is the photosphere's, not the corona's.
		const FLinearColor FarColor = FMath::Lerp(Star->StarColor, Star->CoronaColor, (float)FarRatio);
		L.Width = FMath::Max(DiscWidth * (1.0 + GlowRadii), SpriteDistance * (double)MinAngularSize * FarSize);
		L.DiscFraction = (float)(DiscWidth / L.Width);
		// The disc: none while the body is drawn in front of this plane, then faded in over it; in the body's colour
		// (its material deepens it) and brightness at the hand-over, the far look's past it. (Seen from where nothing of
		// the star is drawn, the disc and the glow are all there is of it, however near: as bright as itself there.)
		const float B = (float)Blend;
		L.DiscFill = bSole && !Star->bBlackHole ? 1.f : AStarBody::FarDiscWeight(Dist, StarRadius);
		L.Solid = L.DiscFill;
		L.DiscIntensity = Star->Intensity * FMath::Lerp(AStarBody::BodyDiscScale * Star->BodyGainAt(Dist), 1.f, B);
		L.DiscLimbDarkening = Star->LimbDarkening;
		const FLinearColor Deep(FMath::Pow(FMath::Clamp(Star->StarColor.R, 0.f, 1.f), 2.2f), FMath::Pow(FMath::Clamp(Star->StarColor.G, 0.f, 1.f), 2.2f), FMath::Pow(FMath::Clamp(Star->StarColor.B, 0.f, 1.f), 2.2f));
		L.StarColor = FMath::Lerp(Deep, Star->StarColor, B);
		L.CoronaColor = FarColor;
		L.Falloff = Star->CoronaFalloff;
		L.Intensity = Star->CoronaIntensity * GlowIntensityScale * (float)FarGlow * AStarBody::FarGlowWeight(Dist);
		// (And its own corona's light, where nothing else draws it: its halo and rays, or close to what stands at its limb, M_StarGlow's
		// near look by its middling streamer.)
		if (bSole && !Star->bBlackHole)
		{
			const float Own = Star->CoronaIntensity * Star->CoronaGainAt(Dist), Near = Star->CoronaNearAt(Dist);
			L.Intensity += Own * (1.f - Near);
			L.NearCorona = Own * Near * NearCoronaGain;
		}
	}
	// Nebulae: a soft glow in the cloud's own colours at its true angular size (the glow reaching about the cloud's
	// edge; never under NebulaMinApparentDeg, a smudge of a few pixels), brightening out of nothing as it grows past
	// NebulaMinAngularDeg rather than switching on. Inside the render horizon the volume is drawn too, and the
	// sprite gives way to it over the next doubling of the cloud's size, so the two are never different sizes and
	// never both at full strength (unless nothing of the cloud is drawn from here).
	for (const TWeakObjectPtr<ANebula>& Weak : Nebulae)
	{
		const ANebula* Neb = Weak.Get();
		if (!Neb) { continue; }
		const FVector To = Neb->GetActorLocation() - Here;
		const double Dist = To.Size();
		const double R = Neb->GetRadiusCm();
		if (Dist < 1.0) { continue; }
		const double AngDeg = FMath::RadiansToDegrees(2.0 * FMath::Atan(R / Dist));
		if (AngDeg < NebulaMinAngularDeg) { continue; }
		// The cloud's size where the volume comes on (the horizon), and the hand-over from there.
		const float HorizonDeg = (float)FMath::RadiansToDegrees(2.0 * FMath::Atan(R / SlonkMaterials::RenderHorizonCm));
		const float Appear = FMath::SmoothStep(NebulaMinAngularDeg, NebulaMinAngularDeg * 3.f, (float)AngDeg);
		const float Handover = bSole || Dist >= SlonkMaterials::RenderHorizonCm ? 1.f : 1.f - FMath::SmoothStep(HorizonDeg, HorizonDeg * 2.f, (float)AngDeg);
		const float Fade = Appear * Handover;
		if (Fade <= 0.001f) { continue; }
		FDistantLook& L = Out.AddDefaulted_GetRef();
		L.Dir = To / Dist;
		L.Dist = Dist;
		L.Width = SpriteDistance * FMath::Tan(FMath::DegreesToRadians(FMath::Max(AngDeg, (double)NebulaMinApparentDeg)) * 0.5) * 2.0 * 1.6;
		const FLinearColor C = (Neb->ColorA + Neb->ColorB) * 0.25f + Neb->EmissiveColor * 0.5f;
		L.DiscFraction = 0.f;
		L.DiscFill = 0.f;
		L.DiscIntensity = 0.f;
		L.DiscLimbDarkening = 0.f;
		L.StarColor = C;
		L.CoronaColor = C;
		L.Falloff = 2.f;
		L.Rays = 0.f;
		L.Intensity = Neb->Brightness * Neb->Emission * NebulaGlowScale * Fade;
	}
	// Planets and moons beyond the horizon: a point of light, then a lit disc at the true angular size, in the
	// world's own colours, bright by how much of the lit half faces us. Inside the horizon the mesh is drawn
	// and the sprite fades out as it grows past a few pixels (unless no mesh is drawn from here).
	// (A globe's light is the sunlight's off its ground, as the world itself is lit: of whichever star the ship is by.)
	const FLinearColor Sun = Sunlight.IsValid() ? Sunlight->GetLightColor() * (Sunlight->Intensity / UE_PI) : FLinearColor::White * PlanetDiscIntensity;
	for (const TWeakObjectPtr<APlanetBody>& Weak : Planets)
	{
		const APlanetBody* Pl = Weak.Get();
		if (!Pl) { continue; }
		const FVector To = Pl->GetActorLocation() - Here;
		const double Dist = To.Size();
		if (Dist < 1.0) { continue; }
		const FVector Dir = To / Dist;
		const double AngDeg = FMath::RadiansToDegrees(2.0 * FMath::Atan(LimbTan(Pl->GetRadiusCm(), Dist)));
		if (FMath::Square(Pl->GetRadiusCm() / Dist) < PlanetMinApparentArea) { continue; }
		// Full beyond the horizon (nothing else is drawn there); inside it the sprite fades as the mesh grows
		// from a few pixels to a readable disc.
		const float Fade = bSolePlanets || Dist >= SlonkMaterials::RenderHorizonCm ? 1.f : 1.f - FMath::SmoothStep(PlanetMinApparentDeg, PlanetMinApparentDeg * 2.5f, (float)AngDeg);
		if (Fade <= 0.001f) { continue; }
		const bool bDisc = AngDeg >= PlanetDiscMinDeg;
		// The lit fraction facing us: the phase from its own star's and our bearings at the planet.
		const FVector ToSun = Pl->GetStarDirection();
		const double Lit = 0.5 + 0.5 * FVector::DotProduct(ToSun, -Dir);
		const FPlanetStyle& St = Pl->Style;
		// (A hazy moon's seas are a few hundredths of it, whatever its sea's level, and under its haze.)
		FLinearColor C = FMath::Lerp(St.LandColor, St.OceanColor, Pl->bHazyMoon ? 0.04f : FMath::Clamp(St.SeaLevel, 0.f, 1.f));
		if (St.bClouds) { C = FMath::Lerp(C, St.CloudColor, St.CloudCoverage * 0.5f); }
		if (St.bAtmosphere) { C = FMath::Lerp(C, St.AtmosphereColor, 0.15f); }
		FDistantLook& L = Out.AddDefaulted_GetRef();
		L.Dir = Dir;
		L.Dist = Dist;
		// (A globe where the world itself is what is seen, as its sprite gives way to it.)
		L.SunDir = ToSun;
		L.Solid = Dist >= SlonkMaterials::RenderHorizonCm ? 0.f : FMath::SmoothStep(PlanetMinApparentDeg, PlanetMinApparentDeg * 2.5f, (float)AngDeg);
		const double DiscWidth = SpriteDistance * FMath::Tan(FMath::DegreesToRadians(AngDeg) * 0.5) * 2.0;
		L.Width = FMath::Max(DiscWidth * 1.3, SpriteDistance * FMath::Tan(FMath::DegreesToRadians((double)PlanetMinApparentDeg) * 0.5) * 2.0);
		L.DiscFraction = bDisc ? (float)(DiscWidth / L.Width) : 0.f;
		L.DiscFill = bDisc ? 1.f : 0.f;
		L.DiscIntensity = PlanetDiscIntensity * (float)Lit * Fade;
		L.DiscLimbDarkening = 0.6f;
		L.StarColor = C;
		L.CoronaColor = C;
		L.GlobeColor = C * Sun;
		L.Falloff = 3.f;
		L.Intensity = (bDisc ? 0.15f * PlanetDiscIntensity : PlanetPointIntensity) * (float)FMath::Max(Lit, 0.15) * Fade;
	}
}

UTexture2D* UDistantStarsComponent::MakeLooksTexture(const TCHAR* Name)
{
	TArray<FLinearColor> Empty;
	Empty.SetNumZeroed(MaxLooks * LookTexels);
	return SlonkMaterials::MakeFloatTexture(MaxLooks, LookTexels, true, Empty.GetData(), Name);
}

void UDistantStarsComponent::LayOutLooks(TArray<FDistantLook>& List, double SpriteDistance, TArray<FLinearColor>& OutTexels)
{
	// The brightest kept: by the light in the disc and in the glow, over the glow's area as the eye sums it.
	const auto Score = [SpriteDistance](const FDistantLook& L)
	{
		const double Half = L.Width * 0.5 / SpriteDistance;
		return (double)L.DiscIntensity * L.DiscFill * FMath::Square(L.DiscFraction * Half) + (double)L.Intensity * FMath::Square(Half) * 0.1;
	};
	if (List.Num() > MaxLooks)
	{
		List.Sort([&Score](const FDistantLook& A, const FDistantLook& B) { return Score(A) > Score(B); });
		List.SetNum(MaxLooks);
	}
	// (Laid over each other as they stand: a moon behind its giant is behind it, and either before a star.)
	List.Sort([](const FDistantLook& A, const FDistantLook& B) { return A.Dist > B.Dist; });
	// Six texels each: its bearing and the disc's angular radius; the disc's light and the glow's angular radius; the
	// glow's light and its falloff; how much its disc darkens to its limb, as M_StarGlow draws it, and a world's globe's
	// light; its star's bearing from it and how much of a body it is; its rays and its corona close to.
	OutTexels.Reset();
	OutTexels.SetNumZeroed(MaxLooks * LookTexels);
	for (int32 I = 0; I < List.Num(); ++I)
	{
		const FDistantLook& L = List[I];
		const double Glow = FMath::Atan(L.Width * 0.5 / SpriteDistance);
		const double Disc = FMath::Atan(L.DiscFraction * L.Width * 0.5 / SpriteDistance);
		const FLinearColor DC = L.StarColor * (L.DiscIntensity * L.DiscFill);
		const FLinearColor GC = L.CoronaColor * L.Intensity;
		OutTexels[I] = FLinearColor((float)L.Dir.X, (float)L.Dir.Y, (float)L.Dir.Z, (float)Disc);
		OutTexels[MaxLooks + I] = FLinearColor(DC.R, DC.G, DC.B, (float)Glow);
		OutTexels[2 * MaxLooks + I] = FLinearColor(GC.R, GC.G, GC.B, L.Falloff);
		OutTexels[3 * MaxLooks + I] = FLinearColor(L.DiscLimbDarkening, L.GlobeColor.R, L.GlobeColor.G, L.GlobeColor.B);
		OutTexels[4 * MaxLooks + I] = FLinearColor((float)L.SunDir.X, (float)L.SunDir.Y, (float)L.SunDir.Z, L.Solid);
		const FLinearColor NC = L.CoronaColor * L.NearCorona;
		OutTexels[5 * MaxLooks + I] = FLinearColor(NC.R, NC.G, NC.B, L.Rays);
	}
}

int32 UDistantStarsComponent::PackLooks(TArray<FDistantLook>& List, UTexture2D* Tex) const
{
	if (!Tex) { return 0; }
	TSharedRef<TArray<FLinearColor>, ESPMode::ThreadSafe> Px = MakeShared<TArray<FLinearColor>, ESPMode::ThreadSafe>();
	LayOutLooks(List, SpriteDistance, *Px);
	// (With nothing to draw to there is no texture to fill, nor anything to let the region go.)
	if (!Tex->GetResource()) { return List.Num(); }
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, MaxLooks, LookTexels);
	Tex->UpdateTextureRegions(0, 1, Region, MaxLooks * sizeof(FLinearColor), sizeof(FLinearColor), (uint8*)Px->GetData(),
		[Px](uint8*, const FUpdateTextureRegion2D* Done) { delete Done; });
	return List.Num();
}

void UDistantStarsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	FSlonkScopeTimer SlonkTimer_(TEXT("TickComponent DistantStarsComponent"));
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	RescanTimer -= DeltaTime;
	if (RescanTimer <= 0.f)
	{
		RescanTimer = RescanInterval;
		Rescan();
	}

	// Keep the anchor on world axes so relative offsets below are world-space bearings.
	if (!GetComponentRotation().IsNearlyZero())
	{
		SetWorldRotation(FRotator::ZeroRotator);
	}

	DescribeSky(GetComponentLocation(), false, Looks);
	for (int32 i = 0; i < Looks.Num(); ++i)
	{
		const FDistantLook& L = Looks[i];
		UStaticMeshComponent* Sprite = EnsureSprite(i);
		UMaterialInstanceDynamic* Mid = SpriteMIDs[i];
		Sprite->SetRelativeLocation(L.Dir * SpriteDistance);
		// The engine plane faces +Z; point it back at the viewer.
		Sprite->SetWorldRotation(FRotationMatrix::MakeFromZ(-L.Dir).Rotator());
		Sprite->SetWorldScale3D(FVector(L.Width / 100.0));
		if (!Sprite->IsVisible())
		{
			Sprite->SetVisibility(true);
		}
		if (Mid)
		{
			Mid->SetScalarParameterValue(TEXT("DiscFraction"), L.DiscFraction);
			Mid->SetScalarParameterValue(TEXT("DiscFill"), L.DiscFill);
			Mid->SetScalarParameterValue(TEXT("DiscIntensity"), L.DiscIntensity);
			Mid->SetScalarParameterValue(TEXT("DiscLimbDarkening"), L.DiscLimbDarkening);
			Mid->SetVectorParameterValue(TEXT("StarColor"), L.StarColor);
			Mid->SetVectorParameterValue(TEXT("CoronaColor"), L.CoronaColor);
			Mid->SetScalarParameterValue(TEXT("Falloff"), L.Falloff);
			Mid->SetScalarParameterValue(TEXT("RayStrength"), L.Rays);
			Mid->SetScalarParameterValue(TEXT("Intensity"), L.Intensity);
		}
	}
	for (int32 i = Looks.Num(); i < Sprites.Num(); ++i)
	{
		if (Sprites[i] && Sprites[i]->IsVisible())
		{
			Sprites[i]->SetVisibility(false);
		}
	}
}
