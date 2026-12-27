#include "SpringsComponent.h"

#include "Async/Async.h"
#include "Camera/PlayerCameraManager.h"
#include "Civilization.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameClock.h"
#include "HAL/IConsoleManager.h"
#include "LandDetail.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "PlanetBody.h"
#include "PlanetTerrain.h"
#include "PlanetTerrainComponent.h"

static TAutoConsoleVariable<int32> CVarSprings(TEXT("slonk.Springs"), 1,
	TEXT("Hot springs and geysers: 1 drawn, 0 none"));
static TAutoConsoleVariable<int32> CVarSpringsPlay(TEXT("slonk.Springs.Play"), 0,
	TEXT("For filming: 1 every geyser near the camera plays all the time, at its highest; 0 each when it does"));

namespace SlonkSpringsDetail
{
	/** How far off the basins are looked for, and the pools drawn on the ground, cm; how far the camera goes before they are looked
	 *  for again; how high over the ground none are. */
	constexpr double BasinReachCm = 1.6e6, PoolReachCm = 7.0e5, AgainCm = 1.5e5, HighestCm = 2.5e6;
	/** How long what is on the ground, and the steam, take to come in and to go, s: none of it all at once. */
	constexpr float ComesIn = 1.6f;
	/** The most boxes of steam made in a frame. */
	constexpr int32 SteamAtOnce = 8;
	/** A decal's half width in its water's (tools/planet_materials/hot_ground_material.py's SPAN), and a basin's in its own. */
	constexpr double Span = 2.8, BasinSpan = 1.3;
	/** The most boxes of steam at once, and the least a column is seen (its height over how far off it is). */
	constexpr int32 MostSteam = 40;
	constexpr double LeastSteam = 0.008;
	/** How long steam hangs about after a geyser plays, s. */
	constexpr double Lingers = 45.0;
}

UPlanetSpringsComponent::UPlanetSpringsComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UPlanetSpringsComponent::FSteam UPlanetSpringsComponent::SteamOf(const FHotVent& V)
{
	FSteam S;
	const double Own = (V.Seed & 0xffffu) / 65535.0;
	switch (V.Kind)
	{
	case EVent::Steam:
		S.TallCm = 2000.0 + 1.1e4 * V.Heat * V.Heat * (0.25 + 0.75 * Own); S.MouthCm = FMath::Clamp(0.5 * V.RadiusCm, 30.0, 90.0); S.Much = 0.55 + 0.4 * V.Heat;
		break;
	case EVent::Geyser:
		S.TallCm = FMath::Max(3000.0, 3.0 * V.HeightCm); S.MouthCm = FMath::Clamp(0.3 * V.RadiusCm, 35.0, 170.0); S.Much = 0.3;
		break;
	case EVent::Pool:
		if (V.Heat > 0.35f && V.RadiusCm > 200.0) { S.TallCm = FMath::Clamp(1.1 * V.RadiusCm + 300.0, 500.0, 3500.0); S.MouthCm = 0.6 * V.RadiusCm; S.Much = 0.2 * (V.Heat - 0.2); }
		break;
	default: break;
	}
	return S;
}

bool UPlanetSpringsComponent::EnsureMaterials()
{
	if (WaterMID && GroundMID && SteamMID) { return true; }
	if (bMissing) { return false; }
	auto Load = [this](const TCHAR* Package, const TCHAR* Path) -> UMaterialInstanceDynamic*
	{
		UMaterialInterface* Mat = FPackageName::DoesPackageExist(Package) ? LoadObject<UMaterialInterface>(nullptr, Path) : nullptr;
		if (!Mat) { UE_LOG(LogTemp, Log, TEXT("Springs: %s not usable, none are drawn."), Path); return nullptr; }
		return UMaterialInstanceDynamic::Create(Mat, this);
	};
	WaterMID = Load(TEXT("/Game/Slonk/Materials/M_HotSpring"), TEXT("/Game/Slonk/Materials/M_HotSpring.M_HotSpring"));
	GroundMID = Load(TEXT("/Game/Slonk/Materials/M_HotGround"), TEXT("/Game/Slonk/Materials/M_HotGround.M_HotGround"));
	SteamMID = Load(TEXT("/Game/Slonk/Materials/M_Steam"), TEXT("/Game/Slonk/Materials/M_Steam.M_Steam"));
	bMissing = !WaterMID || !GroundMID || !SteamMID;
	return !bMissing;
}

void UPlanetSpringsComponent::LetGo(UDecalComponent* Decal)
{
	// (It fades out and is gone by itself.)
	if (Decal) { Decal->SetFadeOut(0.f, SlonkSpringsDetail::ComesIn, false); }
}

void UPlanetSpringsComponent::LetSteamGo(uint32 Vent)
{
	TObjectPtr<UStaticMeshComponent> C;
	FDrawn D;
	Steams.RemoveAndCopyValue(Vent, C);
	Drawn.RemoveAndCopyValue(Vent, D);
	if (!C) { return; }
	if (D.Much <= 0.f && D.Jet <= 0.f) { C->DestroyComponent(); return; }
	D.Since = GetWorld()->GetTimeSeconds();
	Going.Add(C);
	GoingAs.Add(D);
}

void UPlanetSpringsComponent::FadeGoing()
{
	if (Going.Num() == 0) { return; }
	const double Now = GetWorld()->GetTimeSeconds();
	for (int32 i = Going.Num() - 1; i >= 0; --i)
	{
		const float Left = 1.f - (float)FMath::SmoothStep(0.0, (double)SlonkSpringsDetail::ComesIn, Now - GoingAs[i].Since);
		if (Going[i] && Left > 0.f)
		{
			Going[i]->SetCustomPrimitiveDataFloat(3, Left * GoingAs[i].Jet);
			Going[i]->SetCustomPrimitiveDataFloat(4, Left * GoingAs[i].Much);
			continue;
		}
		if (Going[i]) { Going[i]->DestroyComponent(); }
		Going.RemoveAtSwap(i);
		GoingAs.RemoveAtSwap(i);
	}
}

void UPlanetSpringsComponent::DropDrawn()
{
	for (const TPair<uint32, TObjectPtr<UDecalComponent>>& D : Grounds) { LetGo(D.Value); }
	TArray<uint32> Vents;
	Steams.GetKeys(Vents);
	for (const uint32 V : Vents) { LetSteamGo(V); }
	Grounds.Reset(); Steams.Reset(); Drawn.Reset();
	bGroundDone = false;
	ChosenAt = -1.0e9;
}

void UPlanetSpringsComponent::Suspend()
{
	DropDrawn();
	FadeGoing();
	Sites = SlonkHot::FHotSites();
	FoundFor = FVector(1.0e30, 0.0, 0.0);
}

void UPlanetSpringsComponent::Take(FFound& Found)
{
	// (On another land, or for other people, the same springs lie elsewhere: none of those drawn are kept.)
	if (Found.On != DrawnOn) { DropDrawn(); }
	DrawnOn = Found.On;
	Sites = MoveTemp(Found.Sites);
	FoundFor = Found.Centre;
	bGroundDone = false;
	ChosenAt = -1.0e9;
	int32 Vents = 0;
	for (const auto& V : Sites.Vents) { Vents += V.IsValid() ? V->Num() : 0; }
	UE_LOG(LogTemp, Verbose, TEXT("Springs: %d basins about the camera, %d vents"), Sites.Basins.Num(), Vents);
}

UDecalComponent* UPlanetSpringsComponent::MakeDecal(const FVector& Dir, double GroundCm, double HalfCm, double DeepCm, const FLinearColor& Me, int32 Order)
{
	APlanetBody* Planet = Cast<APlanetBody>(GetOwner());
	UDecalComponent* D = NewObject<UDecalComponent>(Planet, NAME_None, RF_Transient);
	D->SetMobility(EComponentMobility::Movable);
	D->SetupAttachment(Planet->Terrain);
	// (Bare ground, a basin's or a steam vent's, faces the light as it lies; water and mud lie level.)
	const int32 Kind = FMath::FloorToInt32(Me.R + 0.001f);
	D->SetDecalMaterial(Kind == 2 || Kind == 4 ? GroundMID : WaterMID);
	D->DecalSize = FVector(DeepCm, HalfCm, HalfCm);
	D->SortOrder = Order;
	D->FadeScreenSize = 0.0025f;
	D->SetDecalColor(Me);
	const FVector E = FVector::CrossProduct(FMath::Abs(Dir.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, Dir).GetSafeNormal();
	D->SetRelativeLocationAndRotation(Dir * (Planet->GetRadiusCm() + GroundCm), FRotationMatrix::MakeFromXY(-Dir, E).ToQuat());
	D->RegisterComponent();
	D->SetFadeIn(0.f, SlonkSpringsDetail::ComesIn);
	return D;
}

void UPlanetSpringsComponent::PlaceGround(const FVector& ViewLocal, int32 Most)
{
	using namespace SlonkSpringsDetail;
	if (bGroundDone) { return; }
	const APlanetBody* Planet = Cast<APlanetBody>(GetOwner());
	const double R = Planet->GetRadiusCm();
	TSet<uint32> Want;
	int32 Made = 0;
	bool bAll = true;
	for (int32 b = 0; b < Sites.Basins.Num(); ++b)
	{
		const FHotBasin& Basin = Sites.Basins[b];
		const uint32 Key = Basin.Seed ^ 0x80000000u;
		Want.Add(Key);
		if (!Grounds.Contains(Key))
		{
			if (Made >= Most) { bAll = false; continue; }
			const double Half = BasinSpan * Basin.RadiusCm;
			Grounds.Add(Key, MakeDecal(Basin.Dir, Basin.GroundCm, Half, 3.0e3 + 0.16 * Half, FLinearColor(4.f + (Basin.Seed & 1023u) / 1100.f, Basin.Heat, Basin.Acid, (float)(Half / Span / 100.0)), 0));
			++Made;
		}
		if (FVector::Dist(Basin.Dir * R, ViewLocal) > PoolReachCm + Basin.RadiusCm) { continue; }
		for (const FHotVent& V : *Sites.Vents[b])
		{
			Want.Add(V.Seed);
			if (Grounds.Contains(V.Seed)) { continue; }
			if (Made >= Most) { bAll = false; continue; }
			// (A steam vent's stain is wider than its hole.)
			const double Across = V.Kind == EVent::Steam ? 2.6 * V.RadiusCm + 100.0 : V.RadiusCm;
			const float Kind = V.Kind == EVent::Pool ? 0.f : V.Kind == EVent::Geyser ? 1.f : V.Kind == EVent::Steam ? 2.f : 3.f;
			Grounds.Add(V.Seed, MakeDecal(V.Dir, V.GroundCm, Span * Across, 250.0 + 0.3 * Span * Across, FLinearColor(Kind + (V.Seed & 1023u) / 1100.f, V.Heat, V.Acid, (float)(Across / 100.0)), 1 + (int32)(V.Seed & 7u)));
			++Made;
		}
	}
	for (auto It = Grounds.CreateIterator(); It; ++It)
	{
		if (!Want.Contains(It.Key())) { LetGo(It.Value()); It.RemoveCurrent(); }
	}
	bGroundDone = bAll;
}

void UPlanetSpringsComponent::ChooseSteam(const FVector& ViewLocal, double Zoom)
{
	using namespace SlonkSpringsDetail;
	APlanetBody* Planet = Cast<APlanetBody>(GetOwner());
	const double R = Planet->GetRadiusCm();
	struct FPick { double Seen; const FHotVent* Vent; FSteam Steam; };
	TArray<FPick> Picks;
	for (const TSharedPtr<const TArray<FHotVent>, ESPMode::ThreadSafe>& Vents : Sites.Vents)
	{
		for (const FHotVent& V : *Vents)
		{
			const FSteam St = SteamOf(V);
			if (St.Much <= 0.0) { continue; }
			// (One drawn already is let go only once it is a little less seen than another would need to be.)
			const double Seen = St.TallCm * FMath::Sqrt(St.Much) / FMath::Max(FVector::Dist(V.Dir * (R + V.GroundCm), ViewLocal), 100.0) * Zoom * (Drawn.Contains(V.Seed) ? 1.25 : 1.0);
			if (Seen > LeastSteam) { Picks.Add({ Seen, &V, St }); }
		}
	}
	Picks.Sort([](const FPick& A, const FPick& B) { return A.Seen > B.Seen; });
	if (Picks.Num() > MostSteam) { Picks.SetNum(MostSteam); }
	TSet<uint32> Want;
	for (const FPick& K : Picks) { Want.Add(K.Vent->Seed); }
	TArray<uint32> Vents;
	Steams.GetKeys(Vents);
	for (const uint32 V : Vents) { if (!Want.Contains(V)) { LetSteamGo(V); } }
	// The way a box is turned: its x downwind, along the ground there. Those drawn turn as the wind does.
	auto Turned = [this](const FVector& Up)
	{
		FVector X = Downwind - Up * FVector::DotProduct(Downwind, Up);
		if (!X.Normalize(1.0e-4)) { X = FVector::CrossProduct(Up, FMath::Abs(Up.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal(); }
		return FRotationMatrix::MakeFromZX(Up, X).ToQuat();
	};
	for (const TPair<uint32, FDrawn>& D : Drawn) { if (UStaticMeshComponent* C = Steams.FindRef(D.Key)) { C->SetRelativeRotation(Turned(D.Value.Vent.Dir)); } }
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	int32 Made = 0;
	for (const FPick& K : Picks)
	{
		const FHotVent& V = *K.Vent;
		if (!Cube || Steams.Contains(V.Seed)) { continue; }
		// (The rest the next frame.)
		if (++Made > SteamAtOnce) { ChosenAt = -1.0e9; break; }
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Planet, NAME_None, RF_Transient);
		C->SetStaticMesh(Cube);
		C->SetMobility(EComponentMobility::Movable);
		C->SetupAttachment(Planet->Terrain);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetCastShadow(false);
		C->bAffectDistanceFieldLighting = false;
		C->bReceivesDecals = false;
		// (After what is in the sky behind it: the stars, a sun's corona and its lens, up to 3, which would shine through it else. What
		// glows or flies about near by, thrusters, dust and spray, is at 3 as well, and so drawn by how near it is.)
		C->SetTranslucentSortPriority(3);
		C->SetMaterial(0, SteamMID);
		const double Reach = 2.3 * (K.Steam.MouthCm + 0.23 * K.Steam.TallCm) + 0.9 * K.Steam.TallCm;
		C->SetRelativeLocationAndRotation(V.Dir * (R + V.GroundCm + 0.5 * K.Steam.TallCm), Turned(V.Dir));
		C->SetRelativeScale3D(FVector(2.0 * Reach, 2.0 * Reach, K.Steam.TallCm) / 100.0);
		const float Data[6] = { (float)K.Steam.TallCm, (float)Reach, (float)K.Steam.MouthCm, 0.f, 0.f, (float)(V.Seed % 991u) * 0.31f };
		for (int32 i = 0; i < 6; ++i) { C->SetDefaultCustomPrimitiveDataFloat(i, Data[i]); }
		C->RegisterComponent();
		Steams.Add(V.Seed, C);
		FDrawn& D = Drawn.Add(V.Seed);
		D.Vent = V; D.Steam = K.Steam; D.Much = 0.f; D.Since = GetWorld()->GetTimeSeconds();
	}
}

void UPlanetSpringsComponent::UpdateView(const APlayerController* PC, const FVector& ViewLocationWorld)
{
	using namespace SlonkSpringsDetail;
	APlanetBody* Planet = Cast<APlanetBody>(GetOwner());
	if (!Planet || !Planet->Terrain || !PC || CVarSprings.GetValueOnGameThread() == 0 || !SlonkHot::HasSprings(Planet->Terrain->GetParams())) { Suspend(); return; }
	const FVector Local = Planet->Terrain->GetComponentTransform().InverseTransformPositionNoScale(ViewLocationWorld);
	const FPlanetTerrainParams& P = Planet->Terrain->GetParams();
	// (Let go of a little higher than they are looked for, so hovering there does not make them over and over.)
	if (Local.Size() - P.RadiusCm > HighestCm * (FoundFor.X < 1.0e29 ? 1.08 : 1.0)) { Suspend(); return; }
	if (!EnsureMaterials()) { return; }
	const FVector Under = Local.GetSafeNormal() * P.RadiusCm;
	if (Finding.IsValid() && Finding.IsReady())
	{
		TSharedPtr<FFound, ESPMode::ThreadSafe> Found = Finding.Get();
		Finding = {};
		if (Found.IsValid()) { Take(*Found); }
	}
	// (Again once the world's worn land is there, whose ground is not what it was, or its people are others.)
	const FCivilization People = Planet->GetPeople();
	const bool bPeople = Planet->HasCities();
	uint32 On = PointerHash(P.Land.Get());
	if (bPeople) { for (const float X : { (float)People.Age, People.Density, People.CliffAffinity, People.StreetGrid, People.WetMin }) { On = HashCombineFast(On, GetTypeHash(X)); } }
	if (!Finding.IsValid() && (FVector::Dist(Under, FoundFor) > AgainCm || FoundOn != On))
	{
		FoundOn = On;
		Finding = Async(EAsyncExecution::ThreadPool, [Pc = P, Under, People, bPeople, On]()
		{
			TSharedPtr<FFound, ESPMode::ThreadSafe> Found = MakeShared<FFound, ESPMode::ThreadSafe>();
			Found->Centre = Under; Found->On = On;
			SlonkHot::SitesAround(Pc, bPeople ? &People : nullptr, Under.GetSafeNormal(), BasinReachCm, true, Found->Sites);
			// (Each basin's stain laid on the ground as it is drawn, which may stand well off what the basin was chosen by.)
			SlonkLand::FWaitForDetailTiles Wait;
			for (FHotBasin& B : Found->Sites.Basins) { B.GroundCm = SlonkTerrain::Sample(Pc, B.Dir, 400.0).HeightCm; }
			return Found;
		});
	}
	if (Sites.Basins.Num() == 0) { if (Grounds.Num() + Steams.Num() > 0) { const FVector Was = FoundFor; Suspend(); FoundFor = Was; } return; }
	const double Now = GetWorld()->GetTimeSeconds();
	FadeGoing();
	// The air near the ground goes with the wind at the clouds, slowed by the ground; the steam rises some 3 m a second in it.
	if (Now - ChosenAt > 0.5)
	{
		FVector WindWorld = FVector::ZeroVector;
		Planet->CloudWindAt(ViewLocationWorld, &WindWorld);
		const FVector Wind = Planet->Terrain->GetComponentTransform().InverseTransformVectorNoScale(WindWorld), Up = Local.GetSafeNormal();
		const FVector Flat = 0.3 * (Wind - Up * FVector::DotProduct(Wind, Up));
		// (Coming round to it over some ten seconds.)
		if (!Flat.IsNearlyZero(1.0)) { Downwind = Drawn.Num() == 0 ? Flat.GetSafeNormal() : FMath::Lerp(Downwind, Flat.GetSafeNormal(), 0.05).GetSafeNormal(UE_SMALL_NUMBER, Flat.GetSafeNormal()); }
		Lean = (float)FMath::Clamp(Flat.Size() / 700.0, 0.08, 0.85);
		ChosenAt = Now;
		// (Seen from further off through a longer lens.)
		const double Fov = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetFOVAngle() : 90.0;
		ChooseSteam(Local, FMath::Max(1.0, 1.0 / FMath::Max(FMath::Tan(FMath::DegreesToRadians(0.5 * Fov)), 0.02)));
		// (And the pools the view has come near enough to since: straight down on them, it has gone nowhere along the ground.)
		bGroundDone = false;
	}
	PlaceGround(Local, 24);
	WaterMID->SetScalarParameterValue(TEXT("Life"), Planet->GroundLife());
	SteamMID->SetScalarParameterValue(TEXT("Lean"), Lean);
	SteamMID->SetScalarParameterValue(TEXT("Shade"), FMath::Clamp(Planet->CloudShadeAt(ViewLocationWorld, Planet->GetStarDirection()), 0.f, 1.f));
	// (By night as bright as the clouds are drawn: APlanetBody's CloudNightLevel.)
	SteamMID->SetScalarParameterValue(TEXT("Floor"), 0.0025f * Planet->GetSunlitRadiance());
	// The geysers.
	UGameClockSubsystem* Clock = UGameClockSubsystem::Get(this);
	const double Time = Clock ? Clock->GetSeconds() : Now;
	const bool bAll = CVarSpringsPlay.GetValueOnGameThread() != 0;
	for (TPair<uint32, FDrawn>& D : Drawn)
	{
		UStaticMeshComponent* C = Steams.FindRef(D.Key);
		if (!C) { continue; }
		const double In = FMath::SmoothStep(0.0, (double)ComesIn, Now - D.Value.Since);
		double Much = D.Value.Steam.Much;
		if (D.Value.Vent.Kind == EVent::Geyser)
		{
			const double Plays = bAll ? 1.0 : SlonkHot::PlaysAt(D.Value.Vent, Time);
			if (Plays > 0.0) { D.Value.Played = Now; }
			// (It gutters: the column pulses as each surge comes up.)
			const double Surge = 0.86 + 0.14 * FMath::Sin(Now * 2.7 + D.Value.Vent.Seed % 31u) * FMath::Sin(Now * 1.1);
			const float Jet = (float)(In * Plays * Surge * D.Value.Vent.HeightCm);
			if (Jet != D.Value.Jet) { C->SetCustomPrimitiveDataFloat(3, Jet); D.Value.Jet = Jet; }
			Much += 0.8 * FMath::Exp(-FMath::Max(Now - D.Value.Played, 0.0) / Lingers * 2.0);
		}
		Much *= In;
		if (FMath::Abs(Much - D.Value.Much) > 0.004 || (Much == D.Value.Steam.Much && D.Value.Much != (float)Much)) { C->SetCustomPrimitiveDataFloat(4, (float)Much); D.Value.Much = (float)Much; }
	}
}

FString UPlanetSpringsComponent::Describe() const
{
	int32 Vents = 0, Geysers = 0, Play = 0;
	for (const TSharedPtr<const TArray<FHotVent>, ESPMode::ThreadSafe>& List : Sites.Vents) { Vents += List->Num(); for (const FHotVent& V : *List) { Geysers += V.Kind == EVent::Geyser ? 1 : 0; } }
	for (const TPair<uint32, FDrawn>& D : Drawn) { Play += D.Value.Jet > 0.f ? 1 : 0; }
	return FString::Printf(TEXT("%d basins of hot springs within 16 km: %d vents, %d geysers, %d of them playing in sight"), Sites.Basins.Num(), Vents, Geysers, Play);
}
