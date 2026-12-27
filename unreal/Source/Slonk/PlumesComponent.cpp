#include "PlumesComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameClock.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "PlanetTerrain.h"

static TAutoConsoleVariable<float> CVarPlumes(TEXT("slonk.Plumes"), 1.f,
	TEXT("How bright an icy moon's plumes are drawn (1 the default; 0 none)"));

namespace SlonkPlumesDetail
{
	const TCHAR* MaterialPath = TEXT("/Game/Slonk/Materials/M_IcePlume.M_IcePlume");
	const TCHAR* MaterialPackage = TEXT("/Game/Slonk/Materials/M_IcePlume");
	/** Drawn while the jets' height is more than this share of how far off they are: a couple of pixels. */
	constexpr double LeastSeen = 0.0025;
	/** How wide a jet's box is to each side of it, in widths (Plume.ush's SlonkJetSpan's reach). */
	double HalfBoxCm(double HeightCm, double Spread, double VentCm) { return 2.3 * (VentCm + 1.7 * Spread * HeightCm); }
}

UPlanetPlumesComponent::UPlanetPlumesComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UPlanetPlumesComponent::Drop()
{
	for (UStaticMeshComponent* C : Boxes) { if (C) { C->DestroyComponent(); } }
	Boxes.Reset();
	Jets.Reset();
	Land.Reset();
	bShown = false;
	MadePlumes = 0.f;
}

void UPlanetPlumesComponent::SetMoon(const FPlanetTerrainParams& P, double GravityCmS2, const FString& Name)
{
	using namespace SlonkPlumesDetail;
	Drop();
	MadePlumes = P.Plumes; MadeSeed = P.Seed; MadeRadiusCm = P.RadiusCm;
	if (P.Plumes <= 0.f) { return; }
	Land = MakeShared<FPlanetTerrainParams>(P);
	SlonkPlumes::JetsOf(P, GravityCmS2, Jets);
	UE_LOG(LogTemp, Log, TEXT("%s: %s"), *Name, *Describe());
}

void UPlanetPlumesComponent::MakeBoxes()
{
	using namespace SlonkPlumesDetail;
	if (Boxes.Num() > 0 || !Land.IsValid() || bMissing) { return; }
	const FPlanetTerrainParams& P = *Land;
	if (!MID)
	{
		UMaterialInterface* Mat = FPackageName::DoesPackageExist(MaterialPackage) ? LoadObject<UMaterialInterface>(nullptr, MaterialPath) : nullptr;
		if (!Mat) { UE_LOG(LogTemp, Log, TEXT("Plumes: %s not usable, none are drawn."), MaterialPath); bMissing = true; return; }
		MID = UMaterialInstanceDynamic::Create(Mat, this);
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	USceneComponent* Root = GetOwner() ? GetOwner()->GetRootComponent() : nullptr;
	if (!Cube || !Root) { return; }
	const FVector RootScale = Root->GetComponentScale().ComponentMax(FVector(UE_SMALL_NUMBER));
	auto Add = [&](const FVector& Dir, const FVector& Axis, double HeightCm, double Spread, double VentCm, float Strength, uint32 Seed)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
		C->SetStaticMesh(Cube);
		C->SetMobility(EComponentMobility::Movable);
		C->SetupAttachment(Root);
		C->SetUsingAbsoluteScale(true);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetCastShadow(false);
		C->bAffectDistanceFieldLighting = false;
		C->bReceivesDecals = false;
		C->SetTranslucentSortPriority(2);
		C->SetMaterial(0, MID);
		// The box's x toward the way it leans from upright (any way, where it stands straight up).
		const double GroundCm = SlonkTerrain::SampleStructure(P, Dir, 1.0e4).HeightCm;
		FVector X = Dir - Axis * FVector::DotProduct(Dir, Axis);
		if (!X.Normalize(1.0e-4)) { X = FVector::CrossProduct(Axis, FMath::Abs(Axis.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal(); }
		const double Half = HalfBoxCm(HeightCm, Spread, VentCm);
		C->SetRelativeLocationAndRotation((Dir * (P.RadiusCm + GroundCm) + Axis * (0.5 * HeightCm)) / RootScale, FRotationMatrix::MakeFromZX(Axis, X).ToQuat());
		C->SetRelativeScale3D(FVector(2.0 * Half, 2.0 * Half, HeightCm) / 100.0);
		const float Data[7] = { (float)HeightCm, (float)Spread, (float)VentCm, Strength, (float)(Seed % 977u) * 0.37f, (float)FMath::Sqrt(FMath::Max(0.0, 1.0 - FMath::Square(FVector::DotProduct(Dir, Axis)))), (float)P.RadiusCm };
		for (int32 i = 0; i < 7; ++i) { C->SetDefaultCustomPrimitiveDataFloat(i, Data[i]); }
		C->SetVisibility(false);
		C->RegisterComponent();
		Boxes.Add(C);
	};
	double Top = 0.0;
	for (const FIceJet& J : Jets)
	{
		Add(J.Dir, J.Axis, J.HeightCm, J.Spread, 6.0e3 + 1.6e4 * J.Strength, J.Strength, J.Seed);
		Top = FMath::Max(Top, J.HeightCm);
	}
	// What all of them throw up together, and the cracks between them: a thin veil over the whole of the ground they stand on.
	const FIceCracks K = SlonkPlumes::CracksOf(P);
	Add(K.Pole, K.Pole, 1.15 * Top, 0.32, 0.3 * K.LengthCm, 0.1f * P.Plumes, 7u);
}

void UPlanetPlumesComponent::Suspend()
{
	if (!bShown) { return; }
	for (UStaticMeshComponent* C : Boxes) { if (C) { C->SetVisibility(false); } }
	bShown = false;
}

void UPlanetPlumesComponent::UpdateView(const FVector& ViewLocationWorld, const FVector& SunDirectionWorld, float SunlitRadiance, double FovDeg)
{
	const float Gain = CVarPlumes.GetValueOnGameThread();
	const AActor* Moon = GetOwner();
	if (!Moon || Gain <= 0.f) { Suspend(); return; }
	const double Dist = FVector::Dist(ViewLocationWorld, Moon->GetActorLocation());
	// (Seen from further off through a longer lens.)
	const double Lens = FMath::Clamp(FMath::Tan(FMath::DegreesToRadians(0.5 * FovDeg)), 0.02, 1.0);
	const bool bShow = Jets.Num() > 0 && Jets[0].HeightCm > SlonkPlumesDetail::LeastSeen * Lens * Dist;
	if (!bShow) { Suspend(); return; }
	// (Made the first time they are near enough to be seen.)
	MakeBoxes();
	if (Boxes.Num() == 0 || !MID) { return; }
	if (!bShown)
	{
		for (UStaticMeshComponent* C : Boxes) { if (C) { C->SetVisibility(true); } }
		bShown = true;
	}
	UGameClockSubsystem* Clock = UGameClockSubsystem::Get(this);
	const double Breath = SlonkPlumes::BreathAt(Clock ? Clock->GetSeconds() : 0.0, 1.2e5 + 60.0 * (MadeRadiusCm / 1.0e5));
	MID->SetVectorParameterValue(TEXT("SunDirection"), FLinearColor(SunDirectionWorld.X, SunDirectionWorld.Y, SunDirectionWorld.Z, 0.f));
	MID->SetScalarParameterValue(TEXT("Radiance"), Gain * SunlitRadiance * (float)Breath);
}

FString UPlanetPlumesComponent::Describe() const
{
	double Top = 0.0;
	for (const FIceJet& J : Jets) { Top = FMath::Max(Top, J.HeightCm); }
	return Jets.Num() > 0 ? FString::Printf(TEXT("plumes from %d vents along %d cracks, the highest %.0f km"), Jets.Num(), FIceCracks::Num, Top / 1.0e5) : FString(TEXT("no plumes"));
}
