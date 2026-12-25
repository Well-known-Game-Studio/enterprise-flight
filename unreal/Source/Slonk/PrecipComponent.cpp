#include "PrecipComponent.h"

#include "Engine/World.h"
#include "GameClock.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HerdDust.h"
#include "Misc/PackageName.h"
#include "NiagaraComponent.h"
#include "NiagaraEmitterInstance.h"
#include "NiagaraSystemInstance.h"
#include "NiagaraSystemInstanceController.h"
#include "NiagaraSettings.h"
#include "NiagaraSystem.h"
#include "PersonPawn.h"
#include "PlanetBody.h"
#include "PlanetTerrainComponent.h"
#include "StarshipPawn.h"

// For filming and checking one kind of fall at a place: the sky over the camera taken as a thin deck (1, drizzle), a
// thick one (2, steady rain), heaped cloud in dense cells (3, showers, which still come and go), a thunderstorm (4) or
// an ash plume (5), the place's own temperature and world kept. 0 reads the sky as it is.
static TAutoConsoleVariable<int32> CVarWeatherPrecipForce(TEXT("slonk.Weather.PrecipForce"), 0,
	TEXT("The sky over the camera taken as: 0 it is (the default), 1 a thin deck (drizzle), 2 a thick deck (steady rain), 3 heaped cloud in dense cells (showers), 4 a thunderstorm, 5 an ash plume; the place's temperature and world kept"));

// For filming and checking the wet ground: its wetness taken as this (0 dry to 1 soaked) whatever falls; under 0 as it is.
static TAutoConsoleVariable<float> CVarWeatherWetForce(TEXT("slonk.Weather.WetForce"), -1.f,
	TEXT("The ground about the camera taken as this wet (0 dry to 1 soaked, puddled), whatever falls; under 0 (the default) as the rain has wetted it"));

UPlanetPrecipComponent::UPlanetPrecipComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool UPlanetPrecipComponent::EnsureSystem()
{
	if (System) { return true; }
	if (bMissing) { return false; }
	// As the herds' dust takes its system: the asset if it is there, else none, said once.
	if (FPackageName::DoesPackageExist(SlonkPrecip::PrecipPackage)) { System = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(SlonkPrecip::PrecipPath)).LoadSynchronous(); }
	if (!System)
	{
		bMissing = true;
		UE_LOG(LogTemp, Log, TEXT("Weather: %s not usable, nothing falls about the camera."), SlonkPrecip::PrecipPath);
	}
	return System != nullptr;
}

SlonkPrecip::FPrecipInput UPlanetPrecipComponent::InputAt(const APlanetBody& Planet, const FVector& WorldPos)
{
	SlonkPrecip::FPrecipInput In;
	if (!Planet.Terrain) { return In; }
	const FVector FromMiddle = WorldPos - Planet.GetActorLocation();
	const FVector Up = FromMiddle.GetSafeNormal();
	In.Sky = Planet.SkyOver(WorldPos);
	const FPlanetTerrainParams& TP = Planet.Terrain->GetParams();
	// The terrain's climate in its own frame (the planet's), at the place's height over the sea.
	const FVector UpLocal = Planet.Terrain->GetComponentTransform().InverseTransformVectorNoScale(Up).GetSafeNormal();
	In.TempN = SlonkTerrain::TemperatureN(TP, UpLocal, FromMiddle.Size() - Planet.GetRadiusCm());
	In.Solvent = (ESolvent)TP.Solvent;
	In.bClimate = SlonkGenome::HasClimate(Planet.ResolvedArchetype) || Planet.bHazyMoon;
	if (Planet.bHazyMoon)
	{
		// (Nothing falls from a Titan's haze itself: its rain comes in showers, out of heaped clouds under it, few of them away from
		// its poles.)
		In.Sky.Sheet = 0.f;
		In.Often = (float)FMath::Square(SlonkTerrain::RainShareAt(TP, UpLocal));
		// (With the nitrogen it takes up, its methane stays liquid some 10 K under where it freezes alone, to some 11 km up.)
		In.TempN += 0.42;
	}
	In.GravityCmS2 = Planet.GetSurfaceGravityCmS2();
	In.Dir = Planet.GetWeatherFrame().InverseTransformVectorNoScale(Up);
	In.RadiusCm = Planet.GetRadiusCm();
	In.TimeSec = Planet.GetWeatherNow();
	In.Seed = GetTypeHash(TP.Seed);
	In.CloudWindCmS = Planet.CloudWindAt(WorldPos);
	return In;
}

void UPlanetPrecipComponent::Stop()
{
	Drawn = SlonkPrecip::FPrecipFx();
	if (!Fx) { return; }
	Fx->SetVariableFloat(TEXT("RainRate"), 0.f);
	Fx->SetVariableFloat(TEXT("FlakeRate"), 0.f);
	// What is out falls on and fades; the component waits to be drawn from again.
	if (Fx->IsActive()) { Fx->Deactivate(); }
}

void UPlanetPrecipComponent::Suspend()
{
	Why = TEXT("the world is not looked at from close by");
	bHaveView = false;
	WetShown = -1.f;
	WetSkyShown = -1.f;
	RainShown = -1.f;
	Stop();
}

void UPlanetPrecipComponent::TerrainRemade()
{
	WetShown = -1.f;
	WetSkyShown = -1.f;
	RainShown = -1.f;
}

void UPlanetPrecipComponent::UpdateView(const APlayerController* PC, const FVector& ViewLocationWorld)
{
	using namespace SlonkPrecip;
	APlanetBody* Planet = Cast<APlanetBody>(GetOwner());
	UWorld* World = GetWorld();
	// (A world with ground, or a giant: among its decks.)
	const bool bGiant = Planet && Planet->IsGiant();
	if (!Planet || !World || (!Planet->Terrain && !bGiant)) { return; }
	const double Now = World->GetTimeSeconds();
	const double Dt = World->GetDeltaSeconds();
	// A jump (or the first look): the ground found as it would stand under what falls there, not dried or soaked into.
	const bool bArrived = !bHaveView || FVector::Dist(ViewLocationWorld, LastView) > 5.0e6;
	// The camera's velocity through the world, smoothed over a fifth of a second; a jump, a cut or the world's origin moved
	// under it is no velocity.
	if (bHaveView && Dt > 0.0)
	{
		const FVector V = (ViewLocationWorld - LastView) / Dt;
		CamVel = V.Size() < 2.0e5 ? FMath::Lerp(CamVel, V, 1.0 - FMath::Exp(-Dt / 0.2)) : FVector::ZeroVector;
	}
	LastView = ViewLocationWorld;
	bHaveView = true;

	// Sheltered: aboard, or on the bridge (the drops would fall through the deck about the camera).
	bool bSheltered = PC == nullptr;
	if (PC)
	{
		if (const APersonPawn* Person = Cast<APersonPawn>(PC->GetPawn())) { bSheltered = Person->IsAboard(); }
		else if (const AStarshipPawn* Ship = Cast<AStarshipPawn>(PC->GetPawn())) { bSheltered = Ship->GetCameraMode() == EStarshipCameraMode::Bridge; }
	}
	const FPlanetStyle& St = Planet->Style;
	const FVector FromMiddle = ViewLocationWorld - Planet->GetActorLocation();
	const double AltitudeCm = FromMiddle.Size() - Planet->GetRadiusCm();
	double TopCm = Planet->RainTopKm() * 1.0e5;
	const bool bClouds = St.bClouds && St.CloudThicknessKm > 0.f;
	// A giant's decks (APlanetBody::GiantDeckSpanKm): what falls is read from how deep in them the camera is.
	float DeckBottomKm = 0.f, DeckTopKm = 0.f;
	if (bGiant)
	{
		Planet->GiantDeckSpanKm(DeckBottomKm, DeckTopKm);
		TopCm = (double)DeckTopKm * 1.0e5;
	}

	// The sky over the camera, the air's temperature there and the wind, read again every half second, whether or not
	// anything is drawn here: the fog's veil (UPlanetFogComponent) is drawn from it, sheltered or not.
	if (!bClouds)
	{
		Sky = FSkyOver();
		Precip = FPrecip();
		GroundPrecip = FPrecip();
		ReadAt = -1.0e9;
	}
	else if (bGiant && (bArrived || Now - ReadAt > 0.5 || Now < ReadAt))
	{
		// Among a giant's decks: the column over the camera (the map's zone or belt, its thunderstorm) and how deep in the
		// decks the camera is; no ground under it to wet.
		ReadAt = Now;
		const FVector Up = FromMiddle.GetSafeNormal();
		Sky = Planet->SkyOver(ViewLocationWorld);
		// (The column as the decks draw it: their own bands, not the map's, which stray from them by up to half a band.)
		Planet->GiantColumnAt(ViewLocationWorld, bGiantZone, GiantInner, GiantTop);
		GiantS = (float)((AltitudeCm / 1.0e5 - DeckBottomKm) / FMath::Max(DeckTopKm - DeckBottomKm, 1.f));
		Precip = GiantPrecipFor(GiantS, GiantTop, bGiantZone, Sky.Storm, Planet->GetSurfaceGravityCmS2(), Planet->CloudWindAt(ViewLocationWorld));
		GroundPrecip = FPrecip();
		TempN = GroundTempN = 0.f;
		WindWorldCmS = Planet->GetWeatherFrame().TransformVectorNoScale(Precip.WindCmS);
		// Lit by what comes down through the decks over it: the deeper, the dimmer (by hand, as the herds' dust is).
		Shade = FMath::Lerp(0.5, 0.15, FMath::Clamp((double)GiantS, 0.0, 1.0));
		Night = 1.0 - FMath::SmoothStep(-0.12, 0.08, FVector::DotProduct(Up, Planet->GetStarDirection()));
		UnderTops = 1.0 - FMath::SmoothStep(TopCm - 1.0e5, TopCm, AltitudeCm);
	}
	else if (!bGiant && (bArrived || Now - ReadAt > 0.5 || Now < ReadAt))
	{
		ReadAt = Now;
		const FVector Up = FromMiddle.GetSafeNormal();
		FPrecipInput In = InputAt(*Planet, ViewLocationWorld);
		switch (CVarWeatherPrecipForce.GetValueOnGameThread())
		{
		case 1: In.Sky.Cover = 1.f; In.Sky.Sheet = 1.f; In.Sky.Masses = 0.5f; In.Sky.Storm = 0.f; break;
		case 2: In.Sky.Cover = 1.f; In.Sky.Sheet = 1.f; In.Sky.Masses = 1.f; In.Sky.Storm = 0.f; break;
		case 3: In.Sky.Cover = 0.97f; In.Sky.Sheet = 0.f; In.Sky.Masses = 0.8f; In.Sky.Cells = 1.f; In.Sky.Storm = 0.f; break;
		case 4: In.Sky.Cover = 1.f; In.Sky.Sheet = 0.f; In.Sky.Masses = 1.f; In.Sky.Cells = 1.f; In.Sky.Kind = EStormKind::Thunder; In.Sky.Storm = 1.f; break;
		case 5: In.Sky.Kind = EStormKind::Ash; In.Sky.Storm = 1.f; break;
		default: break;
		}
		Sky = In.Sky;
		TempN = In.TempN;
		Precip = PrecipFor(In);
		// And as it reaches the ground under the camera, in the air there.
		FPrecipInput OnGround = In;
		const FVector UpLocal = Planet->Terrain->GetComponentTransform().InverseTransformVectorNoScale(Up).GetSafeNormal();
		OnGround.TempN = SlonkTerrain::TemperatureN(Planet->Terrain->GetParams(), UpLocal, FMath::Max(Planet->Terrain->SurfaceHeightAtWorld(ViewLocationWorld), 0.0));
		GroundTempN = OnGround.TempN;
		GroundPrecip = PrecipFor(OnGround);
		WindWorldCmS = Planet->GetWeatherFrame().TransformVectorNoScale(Precip.WindCmS);
		// It lights itself: dimmed by hand under the clouds, unseen at night (as the herds' dust is).
		const FVector Sun = Planet->GetStarDirection();
		Shade = Planet->CloudShadeAt(ViewLocationWorld, Sun);
		Night = 1.0 - FMath::SmoothStep(-0.12, 0.08, FVector::DotProduct(Up, Sun));
		// Within the clouds' top kilometre it thins out; above them nothing falls past the camera.
		UnderTops = 1.0 - FMath::SmoothStep(TopCm - 1.0e5, TopCm, AltitudeCm);
	}

	// The ground about the camera wetted by what falls and dried after it (on the game's clock), as the terrain draws it:
	// found as it stands on arriving somewhere new.
	if (bArrived) { Wetness = bClouds ? WetnessFor(GroundPrecip) : 0.f; }
	else { Wetness = StepWetness(Wetness, GroundPrecip, GroundTempN, Shade, UGameClockSubsystem::Sim(this, (float)FMath::Max(Dt, 0.0))); }
	const float WetForce = CVarWeatherWetForce.GetValueOnGameThread();
	const float WetDrawn = WetForce >= 0.f ? FMath::Min(WetForce, 1.f) : Wetness;
	if (Planet->Terrain && (FMath::Abs(WetDrawn - WetShown) > 0.004f || (WetDrawn == 0.f && WetShown != 0.f)))
	{
		Planet->Terrain->SetScalarParameter(TEXT("Wetness"), WetDrawn);
		WetShown = WetDrawn;
	}
	// Its standing water mirrors the sky, grey under cloud: the sun's share the clouds let through.
	const float SkyShare = (float)(1.0 - FMath::Clamp(Shade, 0.0, 1.0));
	if (Planet->Terrain && WetDrawn > 0.f && FMath::Abs(SkyShare - WetSkyShown) > 0.02f)
	{
		Planet->Terrain->SetScalarParameter(TEXT("WetSky"), SkyShare);
		WetSkyShown = SkyShare;
	}
	// Rings where its drops land on standing water about the camera (the terrain's RainRate: mm an hour of liquid reaching
	// the ground; none under snow).
	const float Rate = bClouds ? GroundPrecip.MmPerHour * (1.f - GroundPrecip.Frozen) : 0.f;
	if (Planet->Terrain && (FMath::Abs(Rate - RainShown) > 0.05f * FMath::Max(RainShown, 0.2f) || (Rate == 0.f && RainShown != 0.f)))
	{
		Planet->Terrain->SetScalarParameter(TEXT("RainRate"), Rate);
		RainShown = Rate;
	}

	Why = !Enabled() ? TEXT("slonk.Weather.Precip 0")
		: bSheltered ? TEXT("sheltered")
		: !bClouds ? TEXT("no clouds")
		: AltitudeCm > TopCm ? TEXT("over the clouds' tops")
		: AltitudeCm < -100.0 && !(Planet->Terrain && Planet->Terrain->GetParams().bAirless) ? TEXT("under the sea")
		: nullptr;
	if (Why || !EnsureSystem())
	{
		if (!Why) { Why = TEXT("no system"); }
		Stop();
		return;
	}

	FPrecipView View;
	View.WindWorldCmS = WindWorldCmS;
	// The ground's way through the world as the planet turns, which each drop is born with: over this frame's tick of
	// the emitters, as the herds' dust has it.
	const UNiagaraSettings* NS = GetDefault<UNiagaraSettings>();
	View.CarryWorldCmS = SlonkFauna::GroundCarryCmS(Planet->GetActorUpVector(), Planet->GetActorLocation(), Planet->SpinDegPerSec, UGameClockSubsystem::ScaleOf(this),
		Planet->IsSpinHeld(), ViewLocationWorld, Dt, NS && NS->bLimitDeltaTime ? NS->MaxDeltaTimePerTick : 0.0);
	View.CamVelWorldCmS = CamVel;
	View.Night = Night;
	View.Shade = Shade;
	View.Density = DensityScale() * UnderTops;
	Drawn = FxFor(Precip, View);
	if (!Drawn.Falls())
	{
		Why = Night >= 1.0 ? TEXT("night") : DensityScale() <= 0.f ? TEXT("slonk.Weather.PrecipDensity 0")
			: UnderTops <= 0.0 ? TEXT("over the clouds' tops") : Precip.Falls() ? TEXT("too little to draw") : nullptr;
		Stop();
		return;
	}
	if (!Fx)
	{
		Fx = NewObject<UNiagaraComponent>(Planet, NAME_None, RF_Transient);
		Fx->SetAsset(System);
		Fx->SetAutoActivate(false);
		Fx->SetAutoDestroy(false);
		Fx->SetCastShadow(false);
		Fx->RegisterComponent();
	}
	// At the camera, its z up from the ground.
	Fx->SetWorldLocationAndRotation(ViewLocationWorld, FRotationMatrix::MakeFromZ(FromMiddle.GetSafeNormal()).Rotator());
	Fx->SetVariableFloat(TEXT("RainRate"), Drawn.RainRate);
	Fx->SetVariableFloat(TEXT("RainLife"), Drawn.RainLife);
	Fx->SetVariableFloat(TEXT("RainFall"), Drawn.RainFall);
	Fx->SetVariableFloat(TEXT("RainSize"), Drawn.RainSize);
	Fx->SetVariableLinearColor(TEXT("RainColor"), Drawn.RainColor);
	Fx->SetVariableFloat(TEXT("FlakeRate"), Drawn.FlakeRate);
	Fx->SetVariableFloat(TEXT("FlakeLife"), Drawn.FlakeLife);
	Fx->SetVariableFloat(TEXT("FlakeFall"), Drawn.FlakeFall);
	Fx->SetVariableFloat(TEXT("FlakeSize"), Drawn.FlakeSize);
	Fx->SetVariableLinearColor(TEXT("FlakeColor"), Drawn.FlakeColor);
	Fx->SetVariableFloat(TEXT("Radius"), Drawn.Radius);
	Fx->SetVariableFloat(TEXT("Inner"), Drawn.Inner);
	Fx->SetVariableVec3(TEXT("Wind"), Drawn.Wind);
	Fx->SetVariableVec3(TEXT("Carry"), Drawn.Carry);
	Fx->SetVariableVec3(TEXT("Lead"), Drawn.Lead);
	Fx->SetVariableVec3(TEXT("CamVel"), Drawn.CamVel);
	Fx->SetVariableFloat(TEXT("Streak"), Drawn.Streak);
	Fx->SetVariableFloat(TEXT("Swirl"), Drawn.Swirl);
	if (!Fx->IsActive()) { Fx->Activate(); }
}

FString UPlanetPrecipComponent::Describe() const
{
	// (Among a giant's decks: the column over the camera, and how deep in them it is; no ground, no temperature read.)
	if (const APlanetBody* Planet = Cast<APlanetBody>(GetOwner()); Planet && Planet->IsGiant())
	{
		FString G = FString::Printf(TEXT("among the decks %.2f of their depth deep, under a %s whose top deck stands %.2f high (%.2f into the band)%s; falls: %s"),
			GiantS, bGiantZone ? TEXT("zone") : TEXT("belt"), GiantTop, GiantInner,
			Sky.Storm > 0.f ? *FString::Printf(TEXT(", thunderstorm %.2f"), Sky.Storm) : TEXT(""), *SlonkPrecip::Describe(Precip));
		if (Drawn.Falls()) { G += FString::Printf(TEXT("; drawn: %.0f drops a second, %.0f flakes a second"), Drawn.RainRate, Drawn.FlakeRate); }
		else if (Why) { G += FString::Printf(TEXT("; none drawn: %s"), Why); }
		return G;
	}
	FString S = FString::Printf(TEXT("sky over the camera: cover %.2f, %s cloud %.2f, masses %.2f, cells %.2f"), Sky.Cover, Sky.Sheet >= 0.5f ? TEXT("sheet") : TEXT("heaped"), Sky.Sheet,
		Sky.Masses, Sky.Cells);
	if (Sky.Kind != EStormKind::None) { S += FString::Printf(TEXT(", %s storm %.2f"), SlonkWeather::StormName(Sky.Kind), Sky.Storm); }
	S += FString::Printf(TEXT("\nair %.3f of the liquid range; falls: %s; by the ground air %.3f, %s; the ground %.2f wet"), TempN, *SlonkPrecip::Describe(Precip),
		GroundTempN, *SlonkPrecip::Describe(GroundPrecip), Wetness);
	if (Drawn.Falls())
	{
		S += FString::Printf(TEXT("\ndrawn: %.0f drops a second (%.0f out), %.0f flakes a second (%.0f out); wind %.1f m/s; shade %.2f, night %.2f"), Drawn.RainRate,
			Drawn.RainRate * Drawn.RainLife, Drawn.FlakeRate, Drawn.FlakeRate * Drawn.FlakeLife, Drawn.Wind.Size() / 100.0, Shade, Night);
		// What the emitters hold (a GPU emitter's count as last read back), and the cylinder about the camera.
		FString Held;
		if (Fx)
		{
			if (FNiagaraSystemInstanceControllerConstPtr Controller = Fx->GetSystemInstanceController())
			{
				if (const FNiagaraSystemInstance* Instance = Controller->GetSystemInstance_Unsafe())
				{
					for (const FNiagaraEmitterInstanceRef& E : Instance->GetEmitters()) { Held += FString::Printf(TEXT("%s%d"), Held.IsEmpty() ? TEXT("") : TEXT(" + "), E->GetNumParticles()); }
				}
			}
		}
		S += FString::Printf(TEXT("\nheld %s; within %.1f to %.0f m of the camera, led %.1f m; camera %.1f m/s, ground %.1f m/s"), Held.IsEmpty() ? TEXT("?") : *Held,
			Drawn.Inner / 100.f, Drawn.Radius / 100.f, Drawn.Lead.Size() / 100.0, Drawn.CamVel.Size() / 100.0, Drawn.Carry.Size() / 100.0);
	}
	else if (Why) { S += FString::Printf(TEXT("\nnone drawn: %s"), Why); }
	return S;
}
