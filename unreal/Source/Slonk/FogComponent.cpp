#include "FogComponent.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "GameClock.h"
#include "LightningComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "PersonPawn.h"
#include "PlanetBody.h"
#include "PlanetTerrain.h"
#include "PlanetTerrainComponent.h"
#include "PrecipComponent.h"
#include "StarshipPawn.h"
#include "WorldGenome.h"

// For filming and checking one kind of fog at a place: the night's fog at its thickest in the low ground about the camera
// (1) or a sea fog (2), whatever the place's weather and time; the world's liquid kept. 0 as they are.
static TAutoConsoleVariable<float> CVarDeckHazeLight(TEXT("slonk.Deck.HazeLight"), 0.36f,
	TEXT("How brightly a deck world's deep air is lit just under its deck's base, as a share of an overhead sun's light over the deck (a Venus's deck lets some 0.36 of it through as diffuse light, Venera's measures: its base some 0.6 of the sun's light, 0.66 at 607 nm); the sun's height scales it (SlonkFog::DeckSunShare)"));
static TAutoConsoleVariable<int32> CVarWeatherFogForce(TEXT("slonk.Weather.FogForce"), 0,
	TEXT("Fog about the camera taken as: 0 the place's weather has it (the default), 1 the night's fog at its thickest in the low ground about, 2 a sea fog; the world's liquid kept"));

namespace SlonkFogComponentDetail
{
	/** The land about a place (planet-local Up): rings 3, 8 and 20 km out, eight ways each, and the place itself, at the
	 *  structure's detail (half a kilometre). Its low ground (a low share of the heights: where the night's air drains
	 *  to, water at its level), how much of it is land, how wet its land runs. */
	void ReadFogLand(const FPlanetTerrainParams& P, const FVector& Up, double RadiusCm, double& OutLowM, float& OutLand, float& OutMoisture, double* OutHighM)
	{
		const FVector East = FVector::CrossProduct(FMath::Abs(Up.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, Up).GetSafeNormal();
		const FVector North = FVector::CrossProduct(Up, East);
		TArray<double, TInlineAllocator<32>> Heights;
		int32 Land = 0;
		double Wet = 0.0;
		auto Take = [&](const FVector& Dir)
		{
			const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, Dir, 5.0e4);
			Heights.Add((S.bWater ? S.WaterCm : S.HeightCm) / 100.0);
			if (!S.bWater || S.WaterCm > 1.0) { ++Land; Wet += S.Wet; }
		};
		Take(Up);
		for (const double Km : { 3.0, 8.0, 20.0 })
		{
			const double A = Km * 1.0e5 / FMath::Max(RadiusCm, 1.0);
			for (int32 I = 0; I < 8; ++I)
			{
				const double B = I * UE_DOUBLE_TWO_PI / 8.0;
				Take((Up * FMath::Cos(A) + (East * FMath::Cos(B) + North * FMath::Sin(B)) * FMath::Sin(A)).GetSafeNormal());
			}
		}
		Heights.Sort();
		OutLowM = Heights[FMath::Min(3, Heights.Num() - 1)];
		if (OutHighM) { *OutHighM = Heights[FMath::Max(Heights.Num() - 4, 0)]; }
		OutLand = (float)Land / (float)Heights.Num();
		OutMoisture = Land > 0 ? (float)(Wet / Land) : P.Moisture;
	}
}

void UPlanetFogComponent::ReadLand(const APlanetBody& Planet, const FVector& WorldPos, double& OutLowM, float& OutLand, float& OutWet, double* OutHighM)
{
	OutLowM = 0.0; OutLand = 1.f; OutWet = 0.5f;
	if (OutHighM) { *OutHighM = 0.0; }
	if (!Planet.Terrain) { return; }
	const FVector Up = (WorldPos - Planet.GetActorLocation()).GetSafeNormal();
	const FVector UpLocal = Planet.Terrain->GetComponentTransform().InverseTransformVectorNoScale(Up).GetSafeNormal();
	SlonkFogComponentDetail::ReadFogLand(Planet.Terrain->GetParams(), UpLocal, Planet.GetRadiusCm(), OutLowM, OutLand, OutWet, OutHighM);
}

SlonkFog::FFogInput UPlanetFogComponent::InputAt(const APlanetBody& Planet, const FVector& WorldPos, const SlonkPrecip::FSkyOver& Sky, const SlonkPrecip::FPrecip& Precip,
	double LowM, float LandShare, float Wet, double GroundM)
{
	using namespace SlonkFog;
	FFogInput In;
	if (!Planet.Terrain) { return In; }
	const FPlanetTerrainParams& TP = Planet.Terrain->GetParams();
	const FVector Up = (WorldPos - Planet.GetActorLocation()).GetSafeNormal();
	const FVector UpLocal = Planet.Terrain->GetComponentTransform().InverseTransformVectorNoScale(Up).GetSafeNormal();
	In.Sky = Sky;
	In.Precip = Precip;
	In.Solvent = (ESolvent)TP.Solvent;
	In.bClimate = SlonkGenome::HasClimate(Planet.ResolvedArchetype) || Planet.bHazyMoon;
	In.Moisture = Wet;
	// The air's temperature on the ground there (not at the camera's height: the fog lies on the ground).
	In.TempN = SlonkTerrain::TemperatureN(TP, UpLocal, FMath::Max(GroundM, 0.0) * 100.0);
	In.LowM = LowM;
	In.LandShare = LandShare;
	In.CloudBaseM = Planet.RainBaseKm() * 1000.0;
	In.Day = DayAt(Up, Planet.GetStarDirection(), Planet.GetActorUpVector(), FMath::DegreesToRadians((double)Planet.SpinDegPerSec), Planet.IsTidallyLocked());
	In.WindMS = Precip.WindCmS.Size() / 100.0;
	In.Dir = Planet.GetWeatherFrame().InverseTransformVectorNoScale(Up);
	In.RadiusCm = Planet.GetRadiusCm();
	In.TimeSec = Planet.GetWeatherNow();
	In.DaySec = FMath::Abs(Planet.SpinDegPerSec) > 1.0e-9f ? 360.0 / FMath::Abs((double)Planet.SpinDegPerSec) : 0.0;
	In.Seed = GetTypeHash(TP.Seed);
	const FStormLook Look = Planet.GetStormLook();
	if (Sky.Kind == EStormKind::Dust)
	{
		// The storm look darkens the dust as a cloud's colour; the air's murk is the dust's own.
		const FLinearColor C = Look.Tint / 0.85f;
		In.DustColor = FLinearColor(FMath::Min(C.R, 1.f), FMath::Min(C.G, 1.f), FMath::Min(C.B, 1.f), 1.f);
	}
	In.IonGlow = Look.Glow;
	return In;
}

UPlanetFogComponent::UPlanetFogComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool UPlanetFogComponent::EnsureMaterial()
{
	if (MID) { return true; }
	if (bMissing) { return false; }
	UMaterialInterface* Mat = nullptr;
	if (FPackageName::DoesPackageExist(SlonkFog::FogMaterialPackage)) { Mat = LoadObject<UMaterialInterface>(nullptr, SlonkFog::FogMaterialPath); }
	if (!Mat)
	{
		bMissing = true;
		UE_LOG(LogTemp, Log, TEXT("Weather: %s not usable, no fog is drawn about the camera."), SlonkFog::FogMaterialPath);
		return false;
	}
	// The fog may first be needed on the frame of a landing. With on-demand shaders,
	// the first draw would otherwise use DefaultPostProcessMaterial for a frame.
	// Prepare the base shader once when loading this world's fog, before registration.
	Mat->EnsureIsComplete();
	MID = UMaterialInstanceDynamic::Create(Mat, this);
	// Its own post-process, unbound: drawn wherever the camera is while this world is looked at from close by.
	Post = NewObject<UPostProcessComponent>(GetOwner(), NAME_None, RF_Transient);
	Post->bUnbound = true;
	Post->BlendWeight = 1.f;
	Post->Priority = 0.f;
	Post->bEnabled = false;
	Post->Settings.WeightedBlendables.Array.Add(FWeightedBlendable(1.f, MID));
	Post->RegisterComponent();
	return true;
}

void UPlanetFogComponent::Show(bool bOn)
{
	if (Post && Post->bEnabled != bOn) { Post->bEnabled = bOn; }
}

void UPlanetFogComponent::Suspend()
{
	Why = TEXT("the world is not looked at from close by");
	bHaveView = false;
	Show(false);
}

void UPlanetFogComponent::UpdateView(const APlayerController* PC, const FVector& ViewLocationWorld)
{
	using namespace SlonkFog;
	APlanetBody* Planet = Cast<APlanetBody>(GetOwner());
	UWorld* World = GetWorld();
	if (!Planet || !World || !Planet->Terrain) { return; }
	const double Now = World->GetTimeSeconds();
	const double Dt = World->GetDeltaSeconds();
	const FVector FromMiddle = ViewLocationWorld - Planet->GetActorLocation();
	const FVector Up = FromMiddle.GetSafeNormal();
	const double RadiusCm = Planet->GetRadiusCm();
	const double AltitudeCm = FromMiddle.Size() - RadiusCm;
	// A jump or a cut: what hangs at the new place is shown at once, not eased into.
	const bool bJumped = !bHaveView || FVector::Dist(ViewLocationWorld, LastView) > 5.0e6;
	LastView = ViewLocationWorld;
	bHaveView = true;

	Fade = 1.0 - FMath::SmoothStep(1.5e6, 4.0e6, AltitudeCm);
	// Under a deck world's deck its deep air is drawn from any height (SlonkDeckHaze), the fog and the veil faded as ever.
	SlonkFog::FDeckAir Air;
	Planet->GetDeckAir(Air);
	// (Under the deck, or in its cloud while the ground still shows through what of it lies under the camera: some 6
	// optical depths straight down, a km or so over a Venus's base.)
	const float DeckBelow = Air.IsOn() ? Planet->DeckOpticalDepthBelow(ViewLocationWorld) : -1.f;
	const bool bHaze = Air.IsOn() && (AltitudeCm / 100.0 < (double)Air.BaseM || (DeckBelow >= 0.f && DeckBelow < 6.f));
	Why = !Enabled() ? TEXT("slonk.Weather.Fog 0")
		: Fade <= 0.0 && !bHaze ? TEXT("far over the ground")
		: AltitudeCm < -100.0 && !(Planet->Terrain && Planet->Terrain->GetParams().bAirless) ? TEXT("under the sea")
		: nullptr;
	if (Why || !EnsureMaterial())
	{
		if (!Why) { Why = TEXT("no material"); }
		Show(false);
		return;
	}

	// The land about the place, every few seconds or two kilometres.
	const FVector UpLocal = Planet->Terrain->GetComponentTransform().InverseTransformVectorNoScale(Up).GetSafeNormal();
	const double MovedCm = LandDir.IsNearlyZero() ? 1.0e12 : FMath::Acos(FMath::Clamp(FVector::DotProduct(UpLocal, LandDir), -1.0, 1.0)) * RadiusCm;
	if (bJumped || Now - LandAt > 4.0 || Now < LandAt || MovedCm > 2.0e5)
	{
		LandAt = Now;
		LandDir = UpLocal;
		ReadLand(*Planet, ViewLocationWorld, LowM, LandShare, LandMoisture);
	}
	// What hangs here, every second: under the sky the planet's rain read over the camera, and what falls from it.
	if (bJumped || Now - ReadAt > 1.0 || Now < ReadAt)
	{
		ReadAt = Now;
		GroundM = Planet->Terrain->SurfaceHeightAtWorld(ViewLocationWorld) / 100.0;
		FFogInput In = InputAt(*Planet, ViewLocationWorld, Planet->Precip ? Planet->Precip->GetSky() : SlonkPrecip::FSkyOver(),
			Planet->Precip ? Planet->Precip->GetPrecip() : SlonkPrecip::FPrecip(), LowM, LandShare, LandMoisture, GroundM);
		In.Force = (uint8)FMath::Clamp(CVarWeatherFogForce.GetValueOnGameThread(), 0, 2);
		TempN = In.TempN;
		Day = In.Day;
		NightRound = NightFog(Day);
		WindMS = In.WindMS;
		Fog = FogFor(In);
		Shade = Planet->CloudShadeAt(ViewLocationWorld, Planet->GetStarDirection());
		for (TActorIterator<ADirectionalLight> It(World); It; ++It)
		{
			if (const UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(It->GetLightComponent())) { SunLux = L->Intensity; SunColor = L->GetLightColor(); break; }
		}
	}

	// Eased toward what hangs here over a few seconds (shown at once after a jump). A layer thinning away keeps its top
	// and colour as they were; one coming in takes them at once.
	const float K = bJumped || !bShownSet ? 1.f : (float)(1.0 - FMath::Exp(-FMath::Max(Dt, 0.0) / 3.0));
	auto Ease = [K](float& A, float B) { A += (B - A) * K; };
	auto EaseColor = [K](FLinearColor& A, const FLinearColor& B) { A += (B - A) * K; };
	if (Fog.FogExt > 0.f)
	{
		if (Shown.FogExt < 1.0e-7f) { Shown.FogTopM = Fog.FogTopM; Shown.FogSoftM = Fog.FogSoftM; Shown.FogColor = Fog.FogColor; }
		Ease(Shown.FogTopM, Fog.FogTopM);
		Ease(Shown.FogSoftM, Fog.FogSoftM);
		EaseColor(Shown.FogColor, Fog.FogColor);
		Shown.Kind = Fog.Kind;
	}
	Ease(Shown.FogExt, Fog.FogExt);
	if (Fog.VeilExt > 0.f)
	{
		if (Shown.VeilExt < 1.0e-7f) { Shown.VeilTopM = Fog.VeilTopM; Shown.VeilSoftM = Fog.VeilSoftM; Shown.VeilReachM = Fog.VeilReachM; Shown.VeilColor = Fog.VeilColor; }
		Ease(Shown.VeilTopM, Fog.VeilTopM);
		Ease(Shown.VeilSoftM, Fog.VeilSoftM);
		Ease(Shown.VeilReachM, Fog.VeilReachM);
		EaseColor(Shown.VeilColor, Fog.VeilColor);
		Shown.Veil = Fog.Veil;
	}
	Ease(Shown.VeilExt, Fog.VeilExt);
	EaseColor(Shown.Glow, Fog.Glow);
	bShownSet = true;
	// A lightning flash close by lights the cloud's base and the veil (the planet's lightning, updated before this).
	FVector GlowWorld = FVector::ZeroVector;
	FLinearColor GlowLum = FLinearColor::Black;
	float GlowReachM = 2000.f;
	const bool bGlow = Planet->Lightning && Planet->Lightning->GetGlow(GlowWorld, GlowLum, GlowReachM);
	if (Shown.FogExt < 1.0e-6f && Shown.VeilExt < 1.0e-6f && !bGlow && !bHaze)
	{
		Why = TEXT("nothing hangs here");
		Show(false);
		return;
	}

	// Sheltered (on the bridge, aboard): drawn from beyond the windows, not over the deck about the camera.
	bool bSheltered = PC == nullptr;
	if (PC)
	{
		if (const APersonPawn* Person = Cast<APersonPawn>(PC->GetPawn())) { bSheltered = Person->IsAboard(); }
		else if (const AStarshipPawn* Ship = Cast<AStarshipPawn>(PC->GetPawn())) { bSheltered = Ship->GetCameraMode() == EStarshipCameraMode::Bridge; }
	}
	// Lit under a clear sky by the sun at the camera and the sky about it (the material reads both); under a deck by its
	// diffuse light of the clouds' colour, the glint about the sun lost there; at night as bright as the clouds are then
	// (the shell's night level), and an ion storm's glow as its storm look has it, a share of a sunlit cloud's light.
	const float Sunlit = (float)(SunLux / UE_DOUBLE_PI * 0.75);
	const FLinearColor Glow = Shown.Glow * Sunlit + FLinearColor(1.f, 1.f, 1.f) * (float)(SunLux / UE_DOUBLE_PI * 0.002);
	MID->SetVectorParameterValue(TEXT("Up"), FLinearColor((float)Up.X, (float)Up.Y, (float)Up.Z, 0.f));
	MID->SetScalarParameterValue(TEXT("Alt"), (float)(AltitudeCm / 100.0));
	MID->SetScalarParameterValue(TEXT("Radius"), (float)(RadiusCm / 100.0));
	MID->SetScalarParameterValue(TEXT("Start"), bSheltered ? 15.f : 0.f);
	MID->SetScalarParameterValue(TEXT("Fade"), (float)Fade);
	MID->SetScalarParameterValue(TEXT("FogExt"), Shown.FogExt);
	MID->SetScalarParameterValue(TEXT("FogTop"), Shown.FogTopM);
	MID->SetScalarParameterValue(TEXT("FogSoft"), Shown.FogSoftM);
	MID->SetScalarParameterValue(TEXT("VeilExt"), Shown.VeilExt);
	MID->SetScalarParameterValue(TEXT("VeilTop"), Shown.VeilTopM);
	MID->SetScalarParameterValue(TEXT("VeilSoft"), Shown.VeilSoftM);
	MID->SetVectorParameterValue(TEXT("FogColor"), Shown.FogColor);
	MID->SetVectorParameterValue(TEXT("VeilColor"), Shown.VeilColor);
	MID->SetScalarParameterValue(TEXT("VeilReach"), Shown.VeilReachM);
	{
		// The clouds' own colour, and the star's: the deck's light is its brightness through the air (Fog.ush), which keeps
		// the star's tint as the clouds over it do (an orange star's overcast is warm), only not the low air's.
		const FLinearColor C = Planet->Style.CloudColor;
		const float M = FMath::Max3(C.R, C.G, C.B);
		const FLinearColor Tint = M > 1.0e-3f ? FLinearColor(C.R / M, C.G / M, C.B / M, 1.f) : FLinearColor::White;
		const float Lum = 0.2126f * SunColor.R + 0.7152f * SunColor.G + 0.0722f * SunColor.B;
		const FLinearColor Star = Lum > 1.0e-3f ? FLinearColor(SunColor.R / Lum, SunColor.G / Lum, SunColor.B / Lum, 1.f) : FLinearColor::White;
		MID->SetVectorParameterValue(TEXT("DeckTint"), FLinearColor(Tint.R * Star.R, Tint.G * Star.G, Tint.B * Star.B, 1.f));
		// A deck world's deep air under its deck, lit by the deck's light just under its base: the sun's own over the deck
		// (the star's light, SunLux: not the engine's at the camera, dimmed by its air and gone at the camera's sunset, which
		// left the deck's after-sunset glow dark) times the share a deck lets through for the sun's height here
		// (SlonkFog::DeckSunShare: a Venus's some 0.36 of an overhead sun's, slonk.Deck.HazeLight), as a white surface
		// would send it back (over pi), on the clouds' own scale of brightness (slonk.Clouds.LightScale) and in their tint.
		static const IConsoleVariable* LightScale = IConsoleManager::Get().FindConsoleVariable(TEXT("slonk.Clouds.LightScale"));
		const float Share = SlonkFog::DeckSunShare(FVector::DotProduct(Up, Planet->GetStarDirection())) * FMath::Max(CVarDeckHazeLight.GetValueOnGameThread(), 0.f)
			* (LightScale ? LightScale->GetFloat() : 1.f) * (float)SunLux / UE_PI;
		MID->SetVectorParameterValue(TEXT("DeckAirTau"), bHaze ? Air.Tau : FLinearColor::Black);
		MID->SetScalarParameterValue(TEXT("DeckAirH"), Air.ScaleHeightM);
		// (And from inside the deck, how much of its cloud lies under the camera: the share of the ground and the deep air
		// a view down through its base still sees.)
		MID->SetScalarParameterValue(TEXT("DeckBelowTau"), FMath::Max(DeckBelow, 0.f));
		MID->SetVectorParameterValue(TEXT("DeckHazeLight"), FLinearColor(Tint.R * Star.R * Share, Tint.G * Star.G * Share, Tint.B * Star.B * Share, 1.f));
	}
	MID->SetScalarParameterValue(TEXT("Glint"), (float)(0.5 * (1.0 - Shade)));
	MID->SetScalarParameterValue(TEXT("Shade"), (float)Shade);
	MID->SetVectorParameterValue(TEXT("Glow"), Glow);
	// (The haze's own base: the deep air under it is drawn up to there. The showers' (RainBaseKm) tops the veil alone, above.)
	MID->SetScalarParameterValue(TEXT("CloudBase"), Planet->Style.CloudBaseKm * 1000.f);
	{
		const FVector Rel = (GlowWorld - ViewLocationWorld) / 100.0;
		MID->SetVectorParameterValue(TEXT("GlowPos"), FLinearColor((float)Rel.X, (float)Rel.Y, (float)Rel.Z, 0.f));
		MID->SetVectorParameterValue(TEXT("GlowLum"), bGlow ? GlowLum : FLinearColor::Black);
		MID->SetScalarParameterValue(TEXT("GlowReach"), GlowReachM);
	}
	// The fog's top's swells lie on the world (its own frame) and drift at half the wind near the ground.
	{
		const FTransform& TT = Planet->Terrain->GetComponentTransform();
		const FVector WindLocal = TT.InverseTransformVectorNoScale(Planet->GetWeatherFrame().TransformVectorNoScale(Planet->Precip ? Planet->Precip->GetPrecip().WindCmS : FVector::ZeroVector)) / 100.0;
		DriftM += WindLocal * (0.5 * UGameClockSubsystem::Sim(this, (float)FMath::Max(Dt, 0.0)));
		if (DriftM.SizeSquared() > 1.0e12) { DriftM = FVector::ZeroVector; }
		const FVector CamLocal = TT.InverseTransformPositionNoScale(ViewLocationWorld) / 100.0 - DriftM;
		auto V = [](const FVector& A) { return FLinearColor((float)A.X, (float)A.Y, (float)A.Z, 0.f); };
		MID->SetVectorParameterValue(TEXT("CamLocal"), V(CamLocal));
		MID->SetVectorParameterValue(TEXT("LocalX"), V(TT.GetUnitAxis(EAxis::X)));
		MID->SetVectorParameterValue(TEXT("LocalY"), V(TT.GetUnitAxis(EAxis::Y)));
		MID->SetVectorParameterValue(TEXT("LocalZ"), V(TT.GetUnitAxis(EAxis::Z)));
	}
	Show(true);
}

FString UPlanetFogComponent::Describe() const
{
	FString S = FString::Printf(TEXT("fog: %s"), *SlonkFog::Describe(Fog));
	if (Day.bTurns)
	{
		S += FString::Printf(TEXT("\nday: %.1f h from noon (a day's twenty-fourths), sun %.1f deg up, latitude %.1f, the night's fog %.2f; land %.0f%% about (wet %.2f), its low ground %.0f m, here %.0f m; wind %.1f m/s; ground %.3f of the liquid range"),
			Day.HourAngle / (UE_DOUBLE_TWO_PI / 24.0), FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Day.SunUp, -1.0, 1.0))), FMath::RadiansToDegrees(Day.Latitude), NightRound,
			LandShare * 100.f, LandMoisture, LowM, GroundM, WindMS, TempN);
	}
	else
	{
		S += FString::Printf(TEXT("\nno day: sun %.1f deg up, the night's fog %.2f; land %.0f%% about (wet %.2f), its low ground %.0f m, here %.0f m; wind %.1f m/s; ground %.3f of the liquid range"),
			FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Day.SunUp, -1.0, 1.0))), NightRound, LandShare * 100.f, LandMoisture, LowM, GroundM, WindMS, TempN);
	}
	if (Why) { S += FString::Printf(TEXT("\nnone drawn: %s"), Why); }
	else { S += FString::Printf(TEXT("\ndrawn: fog %.4f/m to %.0f m, veil %.5f/m to %.0f m; %.0f m to see; fade %.2f"), Shown.FogExt, Shown.FogTopM, Shown.VeilExt, Shown.VeilTopM, Shown.VisibilityM(), Fade); }
	return S;
}
