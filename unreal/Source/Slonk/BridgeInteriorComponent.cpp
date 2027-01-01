#include "BridgeInteriorComponent.h"
#include "CrewFigure.h"
#include "ConsoleScreens.h"
#include "CrewWalkers.h"
#include "CrewRoster.h"
#include "StarshipPawn.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"

#include "Components/BoxComponent.h"
#include "Components/DynamicMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GeometryScript/MeshNormalsFunctions.h"
#include "GeometryScript/MeshPrimitiveFunctions.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "SlonkMaterials.h"
#include "UDynamicMesh.h"
#include "UObject/ConstructorHelpers.h"

UBridgeInteriorComponent::UBridgeInteriorComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (CubeFinder.Succeeded()) { CubeMesh = CubeFinder.Object; }
	if (CylFinder.Succeeded()) { CylinderMesh = CylFinder.Object; }
	if (SphereFinder.Succeeded()) { SphereMesh = SphereFinder.Object; }

	LitMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_BridgeLit.M_BridgeLit")));
	DisplayMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_BridgeDisplay.M_BridgeDisplay")));
	ButtonsMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_BridgeButtons.M_BridgeButtons")));
	ViewerMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_BridgeViewer.M_BridgeViewer")));
	OkudagramMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_Okudagram.M_Okudagram")));
	RefitMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Slonk/Bridge/SM_BridgeRefit.SM_BridgeRefit")));
}

void UBridgeInteriorComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!IsBuilt())
	{
		Build();
	}
}

// ---- Materials --------------------------------------------------------------------------------

UMaterialInstanceDynamic* UBridgeInteriorComponent::MakeLit(const TCHAR* Name, FLinearColor Base, float Roughness, float Metallic, FLinearColor Emissive, float EmissiveStrength)
{
	UMaterialInterface* Parent = SlonkMaterials::LoadOrFallback(LitMaterial, TEXT("BridgeLit"), true);
	if (!Parent)
	{
		return nullptr;
	}
	UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Parent, this, *FString::Printf(TEXT("Bridge_%s"), Name));
	Mid->SetVectorParameterValue(TEXT("BaseColor"), Base);
	Mid->SetScalarParameterValue(TEXT("Roughness"), Roughness);
	Mid->SetScalarParameterValue(TEXT("Metallic"), Metallic);
	Mid->SetVectorParameterValue(TEXT("EmissiveColor"), Emissive);
	Mid->SetScalarParameterValue(TEXT("EmissiveStrength"), EmissiveStrength);
	Materials.Add(Mid);
	return Mid;
}

UMaterialInstanceDynamic* UBridgeInteriorComponent::MakeScreen(const TSoftObjectPtr<UMaterialInterface>& ParentSoft, const TCHAR* Name, float Seed, float Intensity, float CellScale)
{
	UMaterialInterface* Parent = SlonkMaterials::LoadOrFallback(ParentSoft, Name);
	if (!Parent)
	{
		return nullptr;
	}
	UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Parent, this, *FString::Printf(TEXT("Bridge_%s_%d"), Name, PieceCount));
	Mid->SetScalarParameterValue(TEXT("Seed"), Seed);
	Mid->SetScalarParameterValue(TEXT("Intensity"), Intensity);
	Mid->SetScalarParameterValue(TEXT("CellScale"), CellScale);
	Materials.Add(Mid);
	return Mid;
}

// ---- Primitives -------------------------------------------------------------------------------

void UBridgeInteriorComponent::PrepPrimitive(UPrimitiveComponent* C, bool bShadow)
{
	C->SetupAttachment(this);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetGenerateOverlapEvents(false);
	C->SetMobility(EComponentMobility::Movable);
	C->CastShadow = bShadow;
	C->bCastDynamicShadow = bShadow;
	C->bAffectDistanceFieldLighting = false;
	C->SetReceivesDecals(false);
	C->SetVisibility(IsVisible());
}

UStaticMeshComponent* UBridgeInteriorComponent::Piece(UStaticMesh* Mesh, const FVector& Center, const FVector& Size, const FRotator& Rot, UMaterialInterface* Mat, bool bShadow)
{
	if (!Mesh)
	{
		return nullptr;
	}
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(GetOwner(), *FString::Printf(TEXT("Bridge_%d"), PieceCount++));
	PrepPrimitive(C, bShadow);
	C->SetStaticMesh(Mesh);
	// Engine basic shapes are 100 cm across.
	C->SetRelativeLocationAndRotation(Center, Rot);
	C->SetRelativeScale3D(Size / 100.0);
	if (Mat)
	{
		C->SetMaterial(0, Mat);
	}
	C->RegisterComponent();
	Pieces.Add(C);
	return C;
}

UDynamicMeshComponent* UBridgeInteriorComponent::Revolve(const TArray<FVector2D>& Profile, float StartDeg, float EndDeg, UMaterialInterface* Mat, bool bShadow)
{
	UDynamicMeshComponent* C = NewObject<UDynamicMeshComponent>(GetOwner(), *FString::Printf(TEXT("BridgeRing_%d"), PieceCount++));
	PrepPrimitive(C, bShadow);
	UDynamicMesh* Mesh = C->GetDynamicMesh();
	if (Mesh)
	{
		Mesh->Reset();
		FGeometryScriptPrimitiveOptions Options;
		FGeometryScriptRevolveOptions Rev;
		Rev.RevolveDegrees = EndDeg - StartDeg;
		Rev.DegreeOffset = StartDeg;
		Rev.bHardNormals = true;
		Rev.HardNormalAngle = 35.f;
		const int32 Steps = FMath::Max(4, FMath::RoundToInt(FMath::Abs(Rev.RevolveDegrees) / 3.f));
		UGeometryScriptLibrary_MeshPrimitiveFunctions::AppendRevolvePolygon(Mesh, Options, FTransform::Identity, Profile, Rev, 0.f, Steps);
		FGeometryScriptCalculateNormalsOptions NormalOptions;
		UGeometryScriptLibrary_MeshNormalsFunctions::RecomputeNormals(Mesh, NormalOptions);
		C->NotifyMeshUpdated();
	}
	C->RegisterComponent();
	if (Mat)
	{
		C->SetMaterial(0, Mat);
	}
	Pieces.Add(C);
	return C;
}

void UBridgeInteriorComponent::Light(const FVector& Pos, float Intensity, float Radius)
{
	UPointLightComponent* L = NewObject<UPointLightComponent>(GetOwner(), *FString::Printf(TEXT("BridgeLight_%d"), PieceCount++));
	L->SetupAttachment(this);
	L->SetMobility(EComponentMobility::Movable);
	L->SetIntensityUnits(ELightUnits::Candelas);
	L->SetIntensity(Intensity);
	L->SetLightColor(LightColor);
	L->SetAttenuationRadius(Radius);
	L->SetSourceRadius(20.f);
	L->SetSoftSourceRadius(40.f);
	L->SetCastShadows(false);
	L->bUseInverseSquaredFalloff = true;
	L->SetRelativeLocation(Pos);
	L->SetVisibility(IsVisible());
	L->RegisterComponent();
	Pieces.Add(L);
}

UStaticMeshComponent* UBridgeInteriorComponent::WallBox(float AngleDeg, float Radial, float Z, float Thickness, float Width, float Height, UMaterialInterface* Mat, float PitchDeg, bool bShadow)
{
	const FRotator Rot(PitchDeg, AngleDeg, 0.f);
	const FVector Dir = FRotator(0.f, AngleDeg, 0.f).Vector();
	return Box(Dir * Radial + FVector(0, 0, Z), FVector(Thickness, Width, Height), Rot, Mat, bShadow);
}

// ---- Furniture --------------------------------------------------------------------------------

void UBridgeInteriorComponent::RefreshStationCrew()
{
	if (CrewSeats.IsEmpty() || !GetWorld() || GetWorld()->GetTimeSeconds() < NextCrewRefresh)
		return;
	NextCrewRefresh = GetWorld()->GetTimeSeconds() + .5;
	auto* Ship = Cast<AStarshipPawn>(GetOwner());
	const auto* R = Ship && Ship->HasCrewModel() && Ship->GetGameInstance()
						? Ship->GetGameInstance()->GetSubsystem<UCrewRosterSubsystem>()
						: nullptr;
	using D = ECrewDepartment;
	// Port helm, navigation, two starboard and two port consoles, aft desks.
	const D Roles[] = {D::Helm, D::Helm, D::Tactical, D::Security, D::Operations, D::Command, D::Science, D::Operations};
	TArray<const FCrewMember*> Pool;
	if (R)
		for (const auto& M : R->GetRoster())
		{
			if (M.IsFit() && M.Watch == R->WatchOnDuty() && M.Activity == ECrewActivity::OnWatch &&
				M.Where == TEXT("Main bridge"))
				Pool.Add(&M);
		}
	TArray<const FCrewMember*> Chosen;
	Chosen.Init(nullptr, CrewSeats.Num());
	// Reserve all exact matches before using relief personnel.
	TArray<int32> Priority = {0, 7, 6, 2, 3, 1, 4, 5};
	for (int32 I = 8; I < CrewSeats.Num(); ++I)
		Priority.Add(I);
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		for (int32 I : Priority)
		{
			if (!Chosen.IsValidIndex(I) || Chosen[I])
				continue;
			int32 Pick = INDEX_NONE, Best = -1;
			for (int32 J = 0; J < Pool.Num(); ++J)
			{
				const auto& M = *Pool[J];
				if (!Pass && M.Department != Roles[I % 8])
					continue;
				// Staff the security detail with an enlisted specialist if available.
				const int32 Detail = (I == 3 && Pass == 0 && M.Rank < ECrewRank::Ensign) ? 200 : 0;
				const int32 Score = Detail + (M.bHead ? 100 : 0) + (M.bSecond ? 50 : 0) + int32(M.Rank);
				if (Score > Best || (Score == Best && M.Id < Pool[Pick]->Id))
				{
					Pick = J;
					Best = Score;
				}
			}
			if (Pick != INDEX_NONE)
			{
				Chosen[I] = Pool[Pick];
				Pool.RemoveAtSwap(Pick);
			}
		}
	}
	const int32 Watch = R ? int32(R->WatchOnDuty()) : INDEX_NONE;
	const bool Switch = LastWatch != INDEX_NONE && Watch != LastWatch && Style == EBridgeStyle::RefitMesh;
	LastWatch = Watch;
	if (Switch)
		ArrivalEpoch = -1.;
	for (int32 I = 0; I < CrewSeats.Num(); ++I)
	{
		auto& Slot = CrewSeats[I];
		auto* Body = Slot.Body.Get();
		if (!Body)
			continue;
		const auto* M = Chosen[I];
		const FString Key = M ? FString::Printf(TEXT("%d/%s/%s/%s/%d/%d/%d"), M->Id, *M->FullName(), *M->Species, *M->Pronoun,
												M->Age, int32(M->Department), int32(M->Rank))
							  : FString();
		if (Slot.Start >= 0. && !Switch)
		{
			Slot.Next = M ? M->Id : INDEX_NONE;
			Slot.NextKey = Key;
			continue;
		}
		Slot.Start = -1.;
		Slot.Riding = false;
		if (Slot.Appearance == Key)
			continue;
		if (Switch && (Slot.Member == INDEX_NONE || Slot.Fitted) &&
			(Slot.Member == INDEX_NONE || (R && R->Find(Slot.Member) && R->Find(Slot.Member)->IsFit())))
		{
			const double Delay[] = {0., .24, .74, 1.04, 1.2, 1.5, .54, .6};
			Slot.Delay = Delay[I % 8];
			Slot.Start = GetWorld()->GetTimeSeconds() + Slot.Delay;
			Slot.Next = M ? M->Id : INDEX_NONE;
			Slot.NextKey = Key;
			Slot.Entering = Slot.Member == INDEX_NONE;
			continue;
		}
		if (M)
			FitStation(Slot, *M, Key);
		else
		{
			Slot.Appearance.Reset();
			Slot.Member = INDEX_NONE;
			Body->SetSkinnedAssetAndUpdate(nullptr);
			Body->Mids.Reset();
			Body->EmptyOverrideMaterials();
		}
	}
}

bool UBridgeInteriorComponent::FitStation(FBridgeSeat& Slot, const FCrewMember& M, const FString& Key)
{
	auto* Body = Slot.Body.Get();
	if (!Body)
		return false;
	Slot.Appearance = Key;
	Slot.Member = M.Id;
	Body->ActiveMorphTargets.Reset();
	Body->MorphTargetWeights.Reset();
	Body->EmptyOverrideMaterials();
	Body->Mids.Reset();
	Body->SetSkinnedAssetAndUpdate(nullptr);
	Body->SetRelativeScale3D(FVector::OneVector);
	Slot.Fitted = Body->SeatMember(M);
	if (!Slot.Fitted)
		Body->Setup(M.Pronoun == TEXT("she"), FLinearColor(.38, .04, .06), FLinearColor(.65, .43, .32));
	if (Body->GetSkinnedAsset())
	{
		Body->CacheBridgePose();
		Slot.Fitted = true;
	}
	Body->SetRelativeLocationAndRotation(Slot.Anchor - FVector(0, 0, 83. * Body->GetRelativeScale3D().Z),
										 FRotator(0, Slot.Yaw - 90, 0));
	return true;
}

bool UBridgeInteriorComponent::OwnsCrew(int32 Id) const
{
	for (const auto& S : CrewSeats)
		if (S.Member == Id && !S.Riding)
			return true;
	return false;
}

void UBridgeInteriorComponent::AdvanceWatch()
{
	RefreshStationCrew();
	if (Style == EBridgeStyle::RefitMesh)
		UpdateBridgeMotion();
}

void UBridgeInteriorComponent::UpdateBridgeMotion()
{
	if (!GetWorld() || CrewSeats.IsEmpty())
		return;
	const double Now = GetWorld()->GetTimeSeconds();
	auto* Ship = Cast<AStarshipPawn>(GetOwner());
	const auto* R = Ship && Ship->GetGameInstance() ? Ship->GetGameInstance()->GetSubsystem<UCrewRosterSubsystem>() : nullptr;
	if (!R)
		return;
	const double Dt = FMath::Clamp(Now - LastMotion, 0., .1);
	LastMotion = Now;
	double DoorGoal[2] = {};
	// A car only departs after every assigned rider is inside and its leaves meet.
	bool LaneReady[2] = {true, true};
	for (const auto& Slot : CrewSeats)
		if (Slot.Start >= 0 && !Slot.Entering && Slot.Body.IsValid() && Slot.Body->GetRelativeLocation().Size2D() < 652.)
			LaneReady[Slot.Anchor.Y < 0 ? 0 : 1] = false;
	if (Leaves.Num() == 4 && Ship && Ship->GetWalkers())
	{
		for (int Car = 0; Car < 2; ++Car)
		{
			if (!LaneReady[Car] || DoorFraction[Car] > 0.)
				continue;
			TArray<int32> Riders;
			for (auto& Slot : CrewSeats)
			{
				if (Slot.Start >= 0 && !Slot.Entering && !Slot.Riding && Slot.Member >= 0 && (Slot.Anchor.Y < 0 ? 0 : 1) == Car)
				{
					Slot.Riding = true;
					Riders.Add(Slot.Member);
				}
			}
			if (!Riders.IsEmpty())
				Ship->GetWalkers()->SynchronizeBridgeRide(Riders);
		}
	}
	// Hold the incoming group until both lanes clear and their deck routes have finished.
	if (ArrivalEpoch < 0.)
	{
		bool Pending = false, Ready = true;
		for (const auto& Slot : CrewSeats)
			if (Slot.Start >= 0.)
			{
				Pending = true;
				if (!Slot.Entering || (Slot.Next >= 0 && Ship->GetWalkers() && !Ship->GetWalkers()->ReachedBridge(Slot.Next)))
					Ready = false;
			}
		if (Pending && Ready)
			ArrivalEpoch = Now;
	}
	for (int32 I = 0; I < CrewSeats.Num(); ++I)
	{
		auto& S = CrewSeats[I];
		auto* Body = S.Body.Get();
		if (!Body)
			continue;
		const double Side = S.Anchor.Y > 0 ? 1. : -1.;
		const FVector F = FRotator(0, S.Yaw, 0).Vector(), L(-F.Y, F.X, 0);
		const double Ground = S.Anchor.Z - 55.;
		FVector Seat = S.Anchor;
		Seat.Z = Ground;
		const double ExitSide = I < 2 ? Side : (I >= 6 ? -Side : Side);
		const FVector Stand = Seat + L * (ExitSide * 49.) + F * 9.;
		double Elapsed = Now - S.Start;
		const bool Change = S.Start >= 0.;
		const bool Out = Change && !S.Entering;
		FVector FootTargets[2];
		bool HasTargets = false;
		double Up = 0, Travel = 0, Remaining = 0, Withdraw = 0;
		FVector Feet = Seat;
		double Heading = S.Yaw;
		const bool MovingSet = Leaves.Num() == 4 && Swivels.IsValidIndex(I);
		auto Swivel = [&](double Alpha) {
			const double ChairTurn = Alpha * ExitSide * 77.;
			if (MovingSet && Swivels[I].IsValid())
				Swivels[I]->SetRelativeRotation(FRotator(0, S.Yaw + ChairTurn, 0));
			return ChairTurn;
		};
		if (!Change)
			Swivel(0.);
		if (Change && S.Entering && S.Member < 0 && ArrivalEpoch < 0.)
			continue;
		if (Change && (Elapsed >= 0. || S.Entering))
		{
			TArray<FVector, TInlineAllocator<12>> Route;
			Route.Add(Stand);
			const FVector Lift = GetLiftSpot(Side < 0 ? 0 : 1).GetLocation();
			if (I < 2)
			{
				Route.Add(FVector(-62, Side * 127, 30));
				Route.Add(FVector(-105, Side * 127, 60));
				Route.Add(FVector(-170, Side * 194, 60));
				Route.Add(FVector(-213, Side * 282, 60));
			}
			else
			{
				const double A = S.Yaw + ExitSide * 7.;
				for (int j = 0; j <= 4; ++j)
				{
					const double Deg = FMath::Lerp(A, Side * 102., j / 4.);
					Route.Add(FRotator(0, Deg, 0).Vector() * 357. + FVector(0, 0, 60));
				}
			}
			Route.Add(Lift);
			Route.Add(FVector(Lift.X * (MovingSet ? 1.72 : 1.235), Lift.Y * (MovingSet ? 1.72 : 1.235), Lift.Z));
			double Total = 0;
			for (int j = 1; j < Route.Num(); ++j)
				Total += (Route[j] - Route[j - 1]).Size();
			constexpr double Velocity = 124., Rise = 1.85;
			const double Duration = Rise + Total / Velocity;
			const bool InTransit = S.Riding && Ship && Ship->GetWalkers() && Ship->GetWalkers()->InTransit(S.Member);
			if (Out && Elapsed >= Duration && (!MovingSet || !Ship || !Ship->GetWalkers() || (S.Riding && !InTransit)))
			{
				Body->SetSkinnedAssetAndUpdate(nullptr);
				Body->Mids.Reset();
				Body->EmptyOverrideMaterials();
				S.Member = INDEX_NONE;
				S.Appearance.Reset();
				S.Riding = false;
				S.Entering = true;
				S.Start = Now;
				Swivel(1.);
				continue;
			}
			if (!Out && S.Member == INDEX_NONE)
			{
				const double Dispatch = ArrivalEpoch + 10.17 - Duration - S.Delay;
				// Preload the entire relief behind the closed doors before the first step.
				S.Start = Dispatch;
				Elapsed = Now - Dispatch;
				const auto* Next = R->Find(S.Next);
				if (!Next || !Next->IsFit() || Next->Watch != R->WatchOnDuty() || Next->Where != TEXT("Main bridge"))
				{
					S.Start = -1;
					continue;
				}
				if (!FitStation(S, *Next, S.NextKey))
				{
					S.Start = -1;
					continue;
				}
			}
			const double Local = Out ? Elapsed : FMath::Clamp(Duration - Elapsed, 0., Duration);
			Withdraw = FMath::SmoothStep(0., .42, Local);
			const double Turn = Swivel(FMath::SmoothStep(.08, .91, Local));
			Up = FMath::SmoothStep(.65, 1.65, Local);
			const double Distance = FMath::Clamp((Local - Rise) * Velocity, 0., Total);
			Travel = Out ? Distance : Total - Distance;
			Remaining = Total - Travel;
			auto Centre = [&](double D) {
				D = FMath::Clamp(D, 0., Total);
				for (int j = 1; j < Route.Num(); ++j)
				{
					const double Len = (Route[j] - Route[j - 1]).Size();
					if (D <= Len)
						return FMath::Lerp(Route[j - 1], Route[j], FMath::Clamp(D / FMath::Max(.01, Len), 0., 1.));
					D -= Len;
				}
				return Route.Last();
			};
			// Two ranks in each car. Preserve the shared aisle timing through the threshold.
			auto Sample = [&](double D) {
				FVector P = Centre(D);
				if (MovingSet && D > Total - 194.)
				{
					const FVector Forward = Lift.GetSafeNormal2D(), Across(-Forward.Y, Forward.X, 0.);
					const bool Back = I >= 5 || I == 3;
					const double Offset = (I >= 6 || I < 2) ? -37. : 37.;
					const double T = FMath::SmoothStep(0., 1., (D - Total + 130.) / 130.);
					P += Across * (Offset * FMath::SmoothStep(0., 1., (D - Total + 194.) / 113.));
					if (!Back)
						P -= Forward * (76. * T);
				}
				return P;
			};
			Feet = FMath::Lerp(Seat, Sample(Distance), FMath::SmoothStep(.72, Rise * .94, Local));
			const FVector Dir = (Sample(Distance + 20) - Sample(Distance - 20)) * (Out ? 1. : -1.);
			Heading = S.Yaw + Turn +
					  FMath::FindDeltaAngleDegrees(S.Yaw + Turn, Dir.Rotation().Yaw) * FMath::SmoothStep(1.24, Rise + .16, Local);
			if (MovingSet)
			{
				// Turn to face the doors after parking. The inside row turns toward the aisle.
				if (Out && Elapsed > Duration)
				{
					const double Spin = (I >= 6 || I < 2) ? 158. : -158.;
					Heading += Spin * FMath::SmoothStep(.06, .85, Elapsed - Duration);
				}
				const int32 Lane = Side < 0 ? 0 : 1;
				const double Gap = FMath::Abs(Centre(Distance).Size2D() - 598.);
				DoorGoal[Lane] = FMath::Max(DoorGoal[Lane], 1. - FMath::SmoothStep(52., 132., Gap));
			}
			// Express each contact in bridge space, then invert the current body transform.
			// Both ends of a swing are fixed points on the path, including around bends.
			const double Unit = Body->GetRelativeScale3D().Z;
			const double StepLength = 54. * Unit;
			const FRotator ToLocal(0., Heading - 90., 0.);
			for (int K = 0; K < 2; ++K)
			{
				const double H = K ? 1. : -1.;
				const double Phase = FMath::Frac(Travel / (2. * StepLength) + (K ? 0. : .5));
				const double Contact = Travel + (0.25 - Phase) * 2. * StepLength;
				auto Plant = [&](double Along) {
					const double D = FMath::Clamp(Out ? Along : Total - Along, 0., Total);
					const FVector Facing = ((Sample(D + 18.) - Sample(D - 18.)) * (Out ? 1. : -1.)).GetSafeNormal2D();
					return Sample(D) + FVector(Facing.Y, -Facing.X, 0.) * (H * 9.8 * Unit);
				};
				const double U = FMath::Clamp((Phase - .5) * 2., 0., 1.);
				const FVector Target = FMath::Lerp(Plant(Contact), Plant(Contact + 2. * StepLength), U * U * (3. - 2. * U));
				FootTargets[K] = ToLocal.UnrotateVector(Target - Feet) / Unit;
			}
			HasTargets = true;
			if (!Out && Elapsed >= Duration)
				S.Start = -1.;
		}
		if (S.Member < 0 || !Body->GetSkinnedAsset())
			continue;
		const double Scale = Body->GetRelativeScale3D().Z;
		const double Stride = FMath::SmoothStep(0., 22., FMath::Min(Travel, Remaining)) * Up;
		Feet.Z += (55. - 83. * Scale) * (1. - Up);
		Body->SetRelativeLocationAndRotation(Feet, FRotator(0, Heading - 90., 0));
		if (S.Fitted)
			Body->WorkStation(I, S.Member, Now, Up, Travel * PI / (54. * Scale), Stride, Withdraw,
							  HasTargets ? FootTargets : nullptr);
	}
	for (int Lane = 0; Lane < 2 && Leaves.Num() == 4; ++Lane)
	{
		DoorFraction[Lane] = FMath::FInterpConstantTo(DoorFraction[Lane], DoorGoal[Lane], Dt, 3.1);
		const FRotator DoorYaw(0, Lane ? 102. : -102., 0);
		for (int j = 0; j < 2; ++j)
			if (auto* Leaf = Leaves[2 * Lane + j].Get())
				Leaf->SetRelativeLocation(
					DoorYaw.RotateVector(FVector(598, (2 * j - 1) * (27.25 + 54. * DoorFraction[Lane]), 160)));
	}
}

void UBridgeInteriorComponent::Crew(const FVector &SeatPos, float YawDeg, UMaterialInterface *UniformMat)
{
	const FRotator R(0.f, YawDeg, 0.f);
	const FVector F = R.Vector();
	// A seated mannequin in the uniform (Manny and Quinn by turns), its pelvis on the seat, facing the station;
	// the asset's front is its +Y, hence the quarter turn. A dark cap on the head stands for hair.
	UCrewFigureComponent *Figure = NewObject<UCrewFigureComponent>(GetOwner() ? static_cast<UObject *>(GetOwner()) : this);
	Figure->SetupAttachment(this);
	Figure->SetRelativeLocationAndRotation(SeatPos - F * 6.f + FVector(0.f, 0.f, -86.f), FRotator(0.f, YawDeg - 90.f, 0.f));
	Figure->SetMobility(EComponentMobility::Movable);
	// Attachment does not pass visibility down: a crew member built while the bridge is hidden stays hidden too.
	Figure->SetVisibility(IsVisible());
	Figure->SetHiddenInGame(bHiddenInGame);
	Figure->RegisterComponent();
	if (const auto *Ship = Cast<AStarshipPawn>(GetOwner()); Ship && Ship->HasCrewModel())
	{
		FBridgeSeat Slot;
		Slot.Body = Figure; Slot.Yaw=YawDeg;
		Slot.Anchor = SeatPos - F * 3.f;
		CrewSeats.Add(Slot);
		Pieces.Add(Figure);
		return;
	}
	Figure->Setup((CrewCount++ & 1) != 0, FLinearColor(0.40f, 0.07f, 0.09f), FLinearColor(0.72f, 0.52f, 0.42f));
	Pieces.Add(Figure);
	// The cap rides the head bone, so a re-posed figure keeps its hair on.
	if (UStaticMeshComponent *Cap =
			Ball(Figure->GetRelativeTransform().TransformPosition(Figure->HeadCentre()) + FVector(0.f, 0.f, 2.f) - F * 2.f, 11.5f,
				 Hair))
	{
		if (Figure->DoesSocketExist(TEXT("head")))
		{
			Cap->AttachToComponent(Figure, FAttachmentTransformRules::KeepWorldTransform, TEXT("head"));
		}
	}
	Box(SeatPos + F * 22.f + FVector(0, 0, 6) + R.RotateVector(FVector(0, -11, 0)), FVector(44, 16, 14), R, ChairBlack);
	Box(SeatPos + F * 22.f + FVector(0, 0, 6) + R.RotateVector(FVector(0, 11, 0)), FVector(44, 16, 14), R, ChairBlack);
}

void UBridgeInteriorComponent::ReposeCrew(float Thigh, float Calf, float UpperArm, float Forearm, float Lean)
{
	for (USceneComponent* C : Pieces)
	{
		if (UCrewFigureComponent* F = Cast<UCrewFigureComponent>(C)) { F->PoseSeated(Thigh, Calf, UpperArm, Forearm, Lean); }
	}
}

void UBridgeInteriorComponent::SwivelChair(const FVector& FloorPos, float YawDeg, bool bCrew, UMaterialInterface* UniformMat)
{
	const FRotator R(0.f, YawDeg, 0.f);
	const FVector F = R.Vector();
	// Four-spoke white base, white pedestal, black moulded seat with a tall wrap-around back.
	for (int32 i = 0; i < 4; ++i)
	{
		const float A = YawDeg + 45.f + i * 90.f;
		Box(FloorPos + FRotator(0.f, A, 0.f).Vector() * 16.f + FVector(0, 0, 2.5f), FVector(34, 6, 5), FRotator(0.f, A, 0.f), LightGrey);
	}
	Cyl(FloorPos + FVector(0, 0, 24), 5.f, 44.f, LightGrey, R);
	Box(FloorPos + FVector(0, 0, 49), FVector(50, 50, 9), R, ChairBlack);
	Box(FloorPos - F * 24.f + FVector(0, 0, 82), FVector(7, 50, 62), R, ChairBlack);
	Box(FloorPos - F * 14.f + FVector(0, 0, 70) + R.RotateVector(FVector(0, -25, 0)), FVector(26, 6, 38), R, ChairBlack);
	Box(FloorPos - F * 14.f + FVector(0, 0, 70) + R.RotateVector(FVector(0, 25, 0)), FVector(26, 6, 38), R, ChairBlack);
	if (bCrew && bShowCrew)
	{
		Crew(FloorPos + FVector(0, 0, 54.f), YawDeg, UniformMat ? UniformMat : ChairBlack);
	}
}

// ---- Build ------------------------------------------------------------------------------------

void UBridgeInteriorComponent::Build()
{
	for (USceneComponent* P : Pieces)
	{
		if (P)
		{
			P->DestroyComponent();
		}
	}
	Pieces.Reset();
	Swivels.Reset();
	Leaves.Reset();
	ArrivalEpoch = -1;
	DoorFraction[0] = DoorFraction[1] = 0;
	CrewSeats.Reset();
	LastWatch = INDEX_NONE;
	CrewCount = 0;
	NextCrewRefresh = 0;
	Materials.Reset();
	TacticalScreens.Reset();
	HelmScreens.Reset();
	bLiveConsoles = false;
	ViewerGlass[0] = ViewerGlass[1] = nullptr;
	WalkBlocks.Reset();
	SetFrame = this;
	RefitStationIndex = 0;
	PieceCount = 0;

	WallBlue = MakeLit(TEXT("WallBlue"), FLinearColor(0.26f, 0.32f, 0.42f), 0.75f);
	CeilingGrey = MakeLit(TEXT("CeilingGrey"), FLinearColor(0.16f, 0.18f, 0.22f), 0.85f);
	Deck = MakeLit(TEXT("Deck"), FLinearColor(0.27f, 0.28f, 0.30f), 0.9f);
	WellFloor = MakeLit(TEXT("WellFloor"), FLinearColor(0.20f, 0.21f, 0.23f), 0.9f);
	ConsoleBlack = MakeLit(TEXT("ConsoleBlack"), FLinearColor(0.03f, 0.03f, 0.035f), 0.5f);
	Red = MakeLit(TEXT("Red"), FLinearColor(0.72f, 0.03f, 0.03f), 0.45f);
	LightGrey = MakeLit(TEXT("LightGrey"), FLinearColor(0.62f, 0.62f, 0.64f), 0.5f);
	ChairBlack = MakeLit(TEXT("ChairBlack"), FLinearColor(0.045f, 0.045f, 0.05f), 0.65f);
	Skin = MakeLit(TEXT("Skin"), FLinearColor(0.55f, 0.38f, 0.28f), 0.6f);
	Hair = MakeLit(TEXT("Hair"), FLinearColor(0.08f, 0.05f, 0.03f), 0.7f);
	LightPanel = MakeLit(TEXT("LightPanel"), FLinearColor(0.9f, 0.9f, 0.9f), 0.9f, 0.f, FLinearColor(1.0f, 0.96f, 0.9f), LightPanelEmissive);
	UniformGold = MakeLit(TEXT("UniformGold"), FLinearColor(0.50f, 0.36f, 0.06f), 0.85f);
	UniformBlue = MakeLit(TEXT("UniformBlue"), FLinearColor(0.08f, 0.22f, 0.55f), 0.85f);
	UniformRed = MakeLit(TEXT("UniformRed"), FLinearColor(0.50f, 0.05f, 0.07f), 0.85f);

	if (Style == EBridgeStyle::RefitMesh)
	{
		BuildRefitMesh();
	}
	else if (Style == EBridgeStyle::Refit)
	{
		BuildRefit();
	}
	else
	{
		BuildOriginal();
	}
	BuildWalkCollision();
}

// ---- Walking the set ---------------------------------------------------------------------------

void UBridgeInteriorComponent::DeckNumbers(float& DeckZ, float& WellR, float& WalkR, float& ChairX, float& LiftDeg, float& LiftR) const
{
	if (Style == EBridgeStyle::RefitMesh && SetFrame != this)
	{
		// The Blender set (build_bridge.py): main deck 0.60 m up, the sunken circle 3.20 m across, the wall at 5.60 m
		// with the stations reaching in from it, the chair at x -2.25 m, the lift alcoves at +-103 degrees.
		DeckZ = 60.f; WellR = 320.f; WalkR = 470.f; ChairX = -196.f; LiftDeg = 102.f; LiftR = 440.f;
	}
	else
	{
		DeckZ = DeckHeight; WellR = 0.f; WalkR = WallRadius - 90.f; ChairX = 0.f; LiftDeg = TurboliftAngle; LiftR = WallRadius - 120.f;
	}
}

namespace
{
	/** The rail's straight part behind the helm (its forward face; it is 16 cm thick), and half the captain's chair's block. */
	constexpr float BridgeRailX = -85.f, BridgeChairHalfX = 42.f;
}

void UBridgeInteriorComponent::WalkBlock(const FVector& Center, const FVector& Half, float YawDeg)
{
	UBoxComponent* B = NewObject<UBoxComponent>(GetOwner(), *FString::Printf(TEXT("BridgeWalk_%d"), PieceCount++));
	B->SetupAttachment(SetFrame ? SetFrame.Get() : this);
	B->SetMobility(EComponentMobility::Movable);
	B->SetBoxExtent(Half, false);
	B->SetRelativeLocationAndRotation(Center, FRotator(0.f, YawDeg, 0.f));
	B->SetGenerateOverlapEvents(false);
	B->SetCollisionObjectType(ECC_WorldDynamic);
	B->SetCollisionResponseToAllChannels(ECR_Ignore);
	B->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Block);
	B->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	B->SetVisibility(false);
	B->SetHiddenInGame(true);
	B->RegisterComponent();
	Pieces.Add(B);
	WalkBlocks.Add(B);
}

void UBridgeInteriorComponent::BuildWalkCollision()
{
	if (!GetOwner()) { return; }
	float DeckZ, WellR, WalkR, ChairX, LiftDeg, LiftR;
	DeckNumbers(DeckZ, WellR, WalkR, ChairX, LiftDeg, LiftR);
	// The floor: one slab under the whole room at deck height.
	WalkBlock(FVector(0.f, 0.f, DeckZ - 10.f), FVector(WallRadius + 100.f, WallRadius + 100.f, 10.f));
	// The outer wall, drawn in to where the stations' desks reach.
	const int32 N = 28;
	for (int32 i = 0; i < N; ++i)
	{
		const float A = 360.f * i / N;
		const float Rad = FMath::DegreesToRadians(A);
		WalkBlock(FVector(FMath::Cos(Rad) * (WalkR + 15.f), FMath::Sin(Rad) * (WalkR + 15.f), DeckZ + 110.f), FVector(15.f, WalkR * PI / N + 6.f, 110.f), A);
	}
	if (WellR > 0.f)
	{
		// The rail round the sunken well, from the helm chord (x = -0.85 m) round the front, and the chord itself.
		const float ChordX = BridgeRailX;
		const float Ac = FMath::RadiansToDegrees(FMath::Acos(ChordX / WellR));
		const int32 M = 12;
		for (int32 i = 0; i < M; ++i)
		{
			const float A = -Ac + 2.f * Ac * (i + 0.5f) / M;
			const float Rad = FMath::DegreesToRadians(A);
			WalkBlock(FVector(FMath::Cos(Rad) * (WellR - 8.f), FMath::Sin(Rad) * (WellR - 8.f), DeckZ + 60.f), FVector(8.f, WellR * FMath::DegreesToRadians(2.f * Ac) / M * 0.5f + 4.f, 60.f), A);
		}
		const float Yp = FMath::Sqrt(FMath::Max(WellR * WellR - ChordX * ChordX, 1.f));
		WalkBlock(FVector(ChordX - 8.f, 0.f, DeckZ + 60.f), FVector(8.f, Yp, 60.f));
	}
	// The captain's chair.
	WalkBlock(FVector(ChairX, 0.f, DeckZ + 40.f), FVector(BridgeChairHalfX, 40.f, 40.f));
}

void UBridgeInteriorComponent::SetWalkCollision(bool bOn)
{
	for (UPrimitiveComponent* B : WalkBlocks)
	{
		if (B) { B->SetCollisionEnabled(bOn ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision); }
	}
}

FVector UBridgeInteriorComponent::GetChairSpot() const
{
	float DeckZ, WellR, WalkR, ChairX, LiftDeg, LiftR;
	DeckNumbers(DeckZ, WellR, WalkR, ChairX, LiftDeg, LiftR);
	const FVector Local(ChairX, 0.f, DeckZ);
	return SetFrame && SetFrame != this ? GetComponentTransform().InverseTransformPosition(SetFrame->GetComponentTransform().TransformPosition(Local)) : Local;
}

FTransform UBridgeInteriorComponent::GetChairStandSpot() const
{
	float DeckZ, WellR, WalkR, ChairX, LiftDeg, LiftR;
	DeckNumbers(DeckZ, WellR, WalkR, ChairX, LiftDeg, LiftR);
	// (Midway between the chair and the rail round the well, where there is one: the walk's blocks for the two.)
	const float Ahead = WellR > 0.f ? 0.5f * (ChairX + BridgeChairHalfX + BridgeRailX - 16.f) : ChairX + 95.f;
	const FTransform Local(FQuat::Identity, FVector(Ahead, 0.f, DeckZ));
	return SetFrame && SetFrame != this ? (Local * SetFrame->GetComponentTransform()).GetRelativeTransform(GetComponentTransform()) : Local;
}

FTransform UBridgeInteriorComponent::GetLiftSpot(int32 Index) const
{
	float DeckZ, WellR, WalkR, ChairX, LiftDeg, LiftR;
	DeckNumbers(DeckZ, WellR, WalkR, ChairX, LiftDeg, LiftR);
	const float A = FMath::DegreesToRadians(Index == 0 ? -LiftDeg : LiftDeg);
	const FVector Feet(FMath::Cos(A) * LiftR, FMath::Sin(A) * LiftR, DeckZ);
	// Facing in along the radius.
	const FTransform Local(FRotationMatrix::MakeFromXZ(-FVector(FMath::Cos(A), FMath::Sin(A), 0.f), FVector::UpVector).ToQuat(), Feet);
	return SetFrame && SetFrame != this ? (Local * SetFrame->GetComponentTransform()).GetRelativeTransform(GetComponentTransform()) : Local;
}

void UBridgeInteriorComponent::BuildRefitMesh()
{
	UStaticMesh* Mesh = RefitMesh.LoadSynchronous();
	if (!Mesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("Bridge: SM_BridgeRefit missing, building the primitive refit instead."));
		BuildRefit();
		return;
	}
	// R16c chair pivots in bridge space, shared by the seat meshes and the roster.
	struct FStationPivot
	{
		FVector Position;
		double Yaw;
	};
	static const FStationPivot Stations[] = {
		{{8.08, -69.22, 30.0}, -14},	{{8.08, 69.22, 30.0}, 14},		  {{332.23, 278.78, 60.0}, 40},
		{{164.27, 401.39, 60.0}, 68},	{{254.92, -350.87, 60.0}, -54},	  {{66.12, -428.63, 60.0}, -82},
		{{-270.08, 322.32, 60.0}, 126}, {{-270.08, -322.32, 60.0}, -126},
	};
	UStaticMesh* Tops[8] = {};
	bool bMovingSet =
		Mesh->GetName() == TEXT("SM_BridgeRefit") && RefitMeshRotation.IsNearlyZero() && FMath::IsNearlyEqual(WallRadius, 560.f);
	if (bMovingSet)
	{
		auto* Shell = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Slonk/Bridge/VI/SM_BridgeVI.SM_BridgeVI"));
		bMovingSet = Shell != nullptr;
		for (int i = 0; i < 8 && bMovingSet; ++i)
		{
			Tops[i] =
				LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Slonk/Bridge/VI/SM_Swivel%d.SM_Swivel%d"), i, i));
			bMovingSet = Tops[i] != nullptr;
		}
		if (bMovingSet)
			Mesh = Shell;
	}
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(GetOwner(), TEXT("BridgeMesh"));
	PrepPrimitive(C, true);
	C->SetStaticMesh(Mesh);
	C->SetRelativeLocationAndRotation(FVector::ZeroVector, RefitMeshRotation);
	C->RegisterComponent();
	Pieces.Add(C);
	SetFrame = C;

	// Bind slots by name: screens to the live Okudagram material, light strips and the clock to emissive instances;
	// everything else keeps the material the import made from the Blender colours.
	UMaterialInterface* Strip = MakeLit(TEXT("MeshStrip"), FLinearColor(0.9f, 0.92f, 0.95f), 0.8f, 0.f, FLinearColor(0.95f, 0.97f, 1.0f), LightPanelEmissive * 2.5f);
	UMaterialInterface* Clock =
		MakeLit(TEXT("MeshClock"), FLinearColor(0.1f, 0.0f, 0.0f), 0.5f, 0.f, FLinearColor(1.0f, 0.1f, 0.05f), 6.f);
	UMaterialInterface* Touch = MakeScreen(ButtonsMaterial, TEXT("MeshTouch"), 7.f, DisplayIntensity * 1.5f, 0.6f);
	// The split mesh and tops already carry their authored material instances.
	if (bMovingSet)
	{
		for (int32 i = 0; i < 8; ++i)
		{
			auto* Chair = Piece(Tops[i], Stations[i].Position, FVector(100), FRotator(0, Stations[i].Yaw, 0), nullptr, true);
			Swivels.Add(Chair);
		}
		auto* DoorPaint = MakeLit(TEXT("DoorPaint"), FLinearColor(.28, .021, .036), .56f);
		auto* Liner = MakeLit(TEXT("CarLiner"), FLinearColor(.08, .095, .11), .72f);
		for (int Lane = 0; Lane < 2; ++Lane)
		{
			const FRotator R(0, Lane ? 102. : -102., 0);
			const FVector F = R.Vector(), L = R.RotateVector(FVector::YAxisVector);
			auto Panel = [&](double Radius, double Y, double Z, FVector Size, UMaterialInterface* M) {
				return Box(F * Radius + L * Y + FVector(0, 0, Z + 60), Size, R, M, false);
			};
			Light(F * 660. + FVector(0, 0, 247), LightIntensity * .085f, 204.f);
			Panel(707, 0, -3.65, {198, 178, 6}, Deck);
			Panel(702, 0, 218, {220, 178, 6}, Liner);
			Panel(805, 0, 109, {6, 179, 220}, Liner);
			Panel(794, 0, 173, {5, 146, 6}, Strip);
			Panel(795, 0, 96, {6, 160, 5}, ChairBlack);
			Panel(602, 0, 219, {10, 178, 38}, CeilingGrey);
			for (int h : {-1, 1})
			{
				Panel(705, h * 89, 108, {213, 6, 220}, Liner);
				Panel(705, h * 85, 96, {211, 4, 5}, ChairBlack);
				Panel(592, h * 74, 101, {4, 36, 202}, CeilingGrey);
				Panel(587, h * 56, 100, {5, 5, 201}, ChairBlack);
				auto* Leaf = Panel(598, h * 27.25, 100, {4, 54, 200}, DoorPaint);
				auto* Band = Panel(595.3, h * 27.25, 95, {1, 53.6, 3}, ConsoleBlack);
				Band->AttachToComponent(Leaf, FAttachmentTransformRules::KeepWorldTransform);
				Leaves.Add(Leaf);
			}
		}
	}

	const TArray<FName> Slots = C->GetMaterialSlotNames();
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		const FString Name = Slots[i].ToString();
		if (Name.StartsWith(TEXT("Screen_")))
		{
			const FString Tex = Name.RightChop(7);
			if (UMaterialInstanceDynamic* Screen = MakeOkuda(*Tex, DisplayIntensity * 2.35f))
			{
				C->SetMaterial(i, Screen);
				// (Live, the whole of it; else as it was painted, with two bars.)
				if (bMovingSet && !Consoles) { Consoles = NewObject<UConsoleScreens>(this); }
				if (UTexture* Glass = bMovingSet ? Consoles->GlassOf(Tex) : nullptr) { Screen->SetTextureParameterValue(TEXT("Screen"), Glass); bLiveConsoles = true; }
				else if (Tex == TEXT("Tactical")) { TacticalScreens.Add(Screen); }
				else if (Tex == TEXT("Helm")) { HelmScreens.Add(Screen); }
			}
		}
		else if (Name == TEXT("LightStrip") && Strip) { C->SetMaterial(i, Strip); }
		else if (Name == TEXT("LightSoft")) { C->SetMaterial(i, MakeLit(TEXT("MeshSoft"), FLinearColor(0.9f, 0.92f, 0.95f), 0.8f, 0.f, FLinearColor(0.95f, 0.97f, 1.0f), LightPanelEmissive * 0.8f)); }
		else if (Name == TEXT("ClockRed") && Clock) { C->SetMaterial(i, Clock); }
		else if (Name == TEXT("TouchPanel") && Touch) { C->SetMaterial(i, Touch); }
	}
	if (bLiveConsoles) { BuildViewerGlass(); }

	if (bShowCrew && bMovingSet)
 {
	 UniformMaroon = MakeLit(TEXT("UniformMaroon"), FLinearColor(0.40f, 0.07f, 0.09f), 0.85f);
	 for (const auto& Station : Stations)
		 Crew(Station.Position + FVector(0, 0, 55), Station.Yaw, UniformMaroon);
 }
 else if (bShowCrew)
 {
	 UniformMaroon = MakeLit(TEXT("UniformMaroon"), FLinearColor(0.40f, 0.07f, 0.09f), 0.85f);
	 for (int32 s = -1; s <= 1; s += 2)
	 {
		 Crew(FVector(30.f, s * 82.f, 30.f + 55.f), 0.f, UniformMaroon);
	 }
	 const float ChairR = WallRadius - 115.f, DeckZ = 60.f + 55.f;
	 const float Seats[] = {40.f, 68.f, -54.f, -82.f};
	 int32 k = 0;
	 for (float A : Seats)
	 {
		 Crew(FRotator(0.f, A, 0.f).Vector() * ChairR + FVector(0, 0, DeckZ), A, (k++ % 2) ? UniformMaroon : UniformRed);
	 }
	 for (float A : {126.f, -126.f})
	 {
		 const float Aft = A > 0.f ? 1.f : -1.f;
		 Crew(FRotator(0.f, A, 0.f).Vector() * ChairR + FRotator(0.f, A + 90.f, 0.f).Vector() * (30.f * Aft) +
				  FVector(0, 0, DeckZ),
			  A, (k++ % 2) ? UniformMaroon : UniformRed);
	 }
 }

	// Lighting as for the primitive refit.
	const float R = WallRadius, H = CeilingHeight;
	for (int32 i = 0; i < 6; ++i)
	{
		const float A = i * 60.f + 30.f;
		Light(FRotator(0.f, A, 0.f).Vector() * (R * 0.6f) + FVector(0, 0, H - 100.f), LightIntensity * 0.7f, 1300.f);
	}
	Light(FVector(0, 0, H - 50.f), LightIntensity * 0.5f, 1200.f);
}

void UBridgeInteriorComponent::BuildOriginal()
{
	const float R = WallRadius;
	const float RD = DeckRadius;
	const float HD = DeckHeight;
	const float H = CeilingHeight;
	const float VS = ViewscreenHalfAngle;
	const float TL0 = TurboliftAngle - TurboliftHalfAngle;
	const float TL1 = TurboliftAngle + TurboliftHalfAngle;

	// ---- Floors: central well, raised outer deck ring with its red edging, two steps down at the front.
	Cyl(FVector(0, 0, -3), RD + 10.f, 6.f, WellFloor);
	Revolve({ FVector2D(RD, 0), FVector2D(R + 15.f, 0), FVector2D(R + 15.f, HD), FVector2D(RD, HD) }, 0.f, 360.f, Deck);
	Revolve({ FVector2D(RD - 4.f, HD - 6.f), FVector2D(RD + 6.f, HD - 6.f), FVector2D(RD + 6.f, HD + 1.2f), FVector2D(RD - 4.f, HD + 1.2f) }, 0.f, 360.f, Red, false);
	for (int32 s = -1; s <= 1; s += 2)
	{
		const float A = s * (VS + 6.f);
		WallBox(A, RD - 24.f, HD * 0.25f, 46.f, 110.f, HD * 0.5f, Deck);
		WallBox(A, RD - 24.f, HD * 0.5f - 2.f, 46.f, 110.f, 4.f, Red, 0.f, false);
	}

	// ---- Handrail on the deck edge, in four arcs with gaps fore, aft and abeam.
	{
		const float RR = RD + 17.f;
		const float RailZ = HD + 92.f;
		const float Arcs[4][2] = { { 26.f, 86.f }, { 104.f, 170.f }, { 190.f, 256.f }, { 274.f, 334.f } };
		for (const auto& Arc : Arcs)
		{
			Revolve({ FVector2D(RR - 3.5f, RailZ - 4.f), FVector2D(RR + 3.5f, RailZ - 4.f), FVector2D(RR + 3.5f, RailZ + 4.f), FVector2D(RR - 3.5f, RailZ + 4.f) }, Arc[0], Arc[1], Red, false);
			const int32 Posts = FMath::Max(2, FMath::RoundToInt((Arc[1] - Arc[0]) / 15.f) + 1);
			for (int32 i = 0; i < Posts; ++i)
			{
				const float A = FMath::Lerp(Arc[0], Arc[1], (float)i / (Posts - 1));
				Cyl(FRotator(0.f, A, 0.f).Vector() * RR + FVector(0, 0, HD + 46.f), 2.4f, 92.f, ConsoleBlack, FRotator::ZeroRotator, false);
			}
		}
	}

	// ---- Perimeter console ring: black body with a sloped top, broken at the viewscreen and the turbolift.
	{
		const TArray<FVector2D> Body = { FVector2D(R - 58.f, HD), FVector2D(R + 12.f, HD), FVector2D(R + 12.f, HD + 82.f), FVector2D(R - 58.f, HD + 58.f) };
		Revolve(Body, VS, TL0, ConsoleBlack);
		Revolve(Body, TL1, 360.f - VS, ConsoleBlack);
	}
	// Monitor band and upper wall (the upper wall also runs over the turbolift).
	const TArray<FVector2D> MonitorBand = { FVector2D(R + 2.f, HD + 82.f), FVector2D(R + 12.f, HD + 82.f), FVector2D(R + 12.f, HD + 160.f), FVector2D(R + 2.f, HD + 160.f) };
	Revolve(MonitorBand, VS, TL0, ConsoleBlack);
	Revolve(MonitorBand, TL1, 360.f - VS, ConsoleBlack);
	Revolve({ FVector2D(R + 4.f, HD + 160.f), FVector2D(R + 16.f, HD + 160.f), FVector2D(R + 16.f, H + 2.f), FVector2D(R + 4.f, H + 2.f) }, VS, 360.f - VS, WallBlue);
	// Light-grey trim bands at the console lip and above the monitors.
	const TArray<FVector2D> Lip = { FVector2D(R - 60.f, HD + 56.f), FVector2D(R - 56.f, HD + 56.f), FVector2D(R - 56.f, HD + 61.f), FVector2D(R - 60.f, HD + 61.f) };
	Revolve(Lip, VS, TL0, LightGrey, false);
	Revolve(Lip, TL1, 360.f - VS, LightGrey, false);
	Revolve({ FVector2D(R - 1.f, HD + 158.f), FVector2D(R + 5.f, HD + 158.f), FVector2D(R + 5.f, HD + 164.f), FVector2D(R - 1.f, HD + 164.f) }, VS, 360.f - VS, LightGrey, false);

	// Ceiling: dark outer disc, light-blue inner ring, glowing light ring.
	Cyl(FVector(0, 0, H + 6.f), R + 20.f, 12.f, ConsoleBlack);
	Revolve({ FVector2D(0.f, H - 1.f), FVector2D(R * 0.62f, H - 1.f), FVector2D(R * 0.62f, H + 1.f), FVector2D(0.f, H + 1.f) }, 0.f, 360.f, CeilingGrey);
	Revolve({ FVector2D(R * 0.62f, H - 4.f), FVector2D(R * 0.74f, H - 4.f), FVector2D(R * 0.74f, H), FVector2D(R * 0.62f, H) }, 0.f, 360.f, LightPanel, false);
	Revolve({ FVector2D(R * 0.74f, H - 2.f), FVector2D(R + 4.f, H - 2.f), FVector2D(R + 4.f, H), FVector2D(R * 0.74f, H) }, 0.f, 360.f, CeilingGrey);

	// ---- Wall bays: button panels on the console slope, monitors above, framed viewers on the upper wall.
	const int32 N = FMath::Max(8, WallBays);
	const float Step = 360.f / N;
	const float Chord = 2.f * R * FMath::Sin(FMath::DegreesToRadians(Step * 0.5f));
	const float SlopeDeg = FMath::RadiansToDegrees(FMath::Atan2(24.f, 70.f));
	float Seed = 1.f;
	for (int32 k = 0; k < N; ++k)
	{
		const float A = FMath::Fmod(k * Step + Step * 0.5f, 360.f);
		const bool bScreen = (A < VS) || (A > 360.f - VS);
		const bool bLift = (A > TL0 && A < TL1);
		if (bScreen)
		{
			continue;
		}
		if (!bLift)
		{
			// Sloped lamp panel sitting just proud of the console top (slope runs from R-58 at +58 to R+12 at +82).
			const FVector Mid = FRotator(0.f, A, 0.f).Vector() * (R - 23.f) + FVector(0, 0, HD + 70.f);
			const FVector Up = FRotator(0.f, A, 0.f).RotateVector(FVector(-24.f, 0.f, 70.f).GetSafeNormal());
			Box(Mid + Up * 1.2f, FVector(66.f, Chord - 26.f, 2.f), FRotator(-SlopeDeg, A, 0.f), MakeScreen(ButtonsMaterial, TEXT("Buttons"), Seed, DisplayIntensity, 1.f), false);
			WallBox(A, R + 1.f, HD + 121.f, 3.f, Chord - 22.f, 64.f, MakeScreen(DisplayMaterial, TEXT("Monitor"), Seed + 0.5f, DisplayIntensity * 0.8f, 1.f), 0.f, false);
		}
		// Overhead viewer with a pale frame.
		WallBox(A, R + 3.f, HD + 215.f, 5.f, FMath::Min(Chord - 40.f, 150.f), 92.f, LightGrey, 0.f, false);
		WallBox(A, R + 0.f, HD + 215.f, 3.f, FMath::Min(Chord - 56.f, 134.f), 78.f, MakeScreen(ViewerMaterial, TEXT("Viewer"), Seed + 3.f, DisplayIntensity * 0.7f, 1.f), 0.f, false);
		Seed += 7.f;
	}

	// ---- Viewscreen: console-height sill, lintel above, pale pillars either side (the opening itself is empty).
	Revolve({ FVector2D(R + 2.f, HD), FVector2D(R + 12.f, HD), FVector2D(R + 12.f, ViewscreenBottom), FVector2D(R + 2.f, ViewscreenBottom) }, -VS, VS, ConsoleBlack);
	Revolve({ FVector2D(R - 2.f, ViewscreenBottom - 6.f), FVector2D(R + 6.f, ViewscreenBottom - 6.f), FVector2D(R + 6.f, ViewscreenBottom), FVector2D(R - 2.f, ViewscreenBottom) }, -VS, VS, LightGrey, false);
	Revolve({ FVector2D(R + 2.f, ViewscreenTop), FVector2D(R + 16.f, ViewscreenTop), FVector2D(R + 16.f, H + 2.f), FVector2D(R + 2.f, H + 2.f) }, -VS, VS, WallBlue);
	Revolve({ FVector2D(R - 2.f, ViewscreenTop), FVector2D(R + 6.f, ViewscreenTop), FVector2D(R + 6.f, ViewscreenTop + 6.f), FVector2D(R - 2.f, ViewscreenTop + 6.f) }, -VS, VS, LightGrey, false);
	for (int32 s = -1; s <= 1; s += 2)
	{
		WallBox(s * (VS + 1.5f), R + 4.f, (HD + H) * 0.5f, 26.f, 26.f, H - HD, LightGrey);
	}

	// ---- Turbolift alcove: recessed pale doors with a red surround.
	{
		const float A = TurboliftAngle;
		WallBox(A, R + 8.f, HD + 100.f, 6.f, 180.f, 200.f, Red);
		WallBox(A, R + 4.f, HD + 100.f, 4.f, 150.f, 190.f, LightGrey);
		WallBox(A, R + 1.5f, HD + 100.f, 2.f, 3.f, 190.f, ConsoleBlack, 0.f, false);
		// Console-height wall stubs either side of the doors.
		for (int32 s = -1; s <= 1; s += 2)
		{
			WallBox(A + s * TurboliftHalfAngle, R - 20.f, HD + 40.f, 70.f, 10.f, 80.f, ConsoleBlack);
		}
	}

	// ---- Helm (port) and navigation (starboard): one black wedge console in the well, sloped top, astrogator dome.
	{
		const float X0 = 185.f;
		Box(FVector(X0 + 42.f, 0, 42.f), FVector(84, 250, 84), FRotator::ZeroRotator, ConsoleBlack);
		Box(FVector(X0 + 42.f, 0, 92.f), FVector(90, 256, 16), FRotator(-14.f, 0.f, 0.f), ConsoleBlack);
		Box(FVector(X0 + 40.f, -66.f, 101.f), FVector(60, 96, 2), FRotator(-14.f, 0.f, 0.f), MakeScreen(ButtonsMaterial, TEXT("Helm"), 101.f, DisplayIntensity, 0.8f), false);
		Box(FVector(X0 + 40.f, 66.f, 101.f), FVector(60, 96, 2), FRotator(-14.f, 0.f, 0.f), MakeScreen(ButtonsMaterial, TEXT("Nav"), 102.f, DisplayIntensity, 0.8f), false);
		Ball(FVector(X0 + 48.f, 0, 100.f), 15.f, LightGrey);
		Box(FVector(X0 + 36.f, 0, 100.f), FVector(10, 36, 8), FRotator::ZeroRotator, ChairBlack);
		Box(FVector(X0 + 2.f, 0, 60.f), FVector(4, 250, 3), FRotator::ZeroRotator, LightGrey, false);
		SwivelChair(FVector(118.f, -64.f, 0.f), 0.f, true, UniformGold);
		SwivelChair(FVector(118.f, 64.f, 0.f), 0.f, true, UniformGold);
	}

	// ---- Captain's chair on a round platform at the centre, camera at the headrest.
	Cyl(FVector(0, 0, 15.f), 120.f, 30.f, Deck);
	Revolve({ FVector2D(118.f, 24.f), FVector2D(124.f, 24.f), FVector2D(124.f, 31.f), FVector2D(118.f, 31.f) }, 0.f, 360.f, LightGrey, false);
	Box(FVector(-10.f, 0, 46.f), FVector(64, 62, 32), FRotator::ZeroRotator, LightGrey);
	Box(FVector(-6.f, 0, 68.f), FVector(64, 68, 12), FRotator::ZeroRotator, ChairBlack);
	Box(FVector(-36.f, 0, 112.f), FVector(12, 68, 80), FRotator(-6.f, 0.f, 0.f), ChairBlack);
	for (int32 s = -1; s <= 1; s += 2)
	{
		Box(FVector(-8.f, s * 40.f, 92.f), FVector(64, 14, 12), FRotator::ZeroRotator, LightGrey);
		Box(FVector(10.f, s * 40.f, 98.5f), FVector(22, 12, 1.5f), FRotator::ZeroRotator, MakeScreen(ButtonsMaterial, TEXT("Arm"), 200.f + s, DisplayIntensity * 0.8f, 0.5f), false);
	}

	// ---- Perimeter stations: swivel chairs facing their consoles.
	struct FSeat { float Angle; bool bCrew; UMaterialInterface* Uniform; };
	const FSeat Seats[] = {
		{ 52.f, false, nullptr }, { 82.f, true, UniformBlue }, { 112.f, true, UniformBlue },
		{ 180.f, false, nullptr }, { 212.f, true, UniformRed }, { 248.f, true, UniformRed },
		{ 280.f, false, nullptr }, { 308.f, true, UniformGold } };
	for (const FSeat& S : Seats)
	{
		if (S.Angle > TL0 - 8.f && S.Angle < TL1 + 8.f)
		{
			continue;
		}
		SwivelChair(FRotator(0.f, S.Angle, 0.f).Vector() * (R - 128.f) + FVector(0, 0, HD), S.Angle, S.bCrew, S.Uniform);
	}

	// ---- Lighting: even overhead fill from a ring of points plus the glowing ceiling ring.
	for (int32 i = 0; i < 6; ++i)
	{
		const float A = i * 60.f + 30.f;
		Light(FRotator(0.f, A, 0.f).Vector() * (R * 0.55f) + FVector(0, 0, H - 120.f), LightIntensity, 1300.f);
	}
	Light(FVector(0, 0, H - 130.f), LightIntensity * 0.5f, 1200.f);
}

// ---- The Enterprise-A bridge of Star Trek VI --------------------------------------------------
//
// After Donny Versiga's renders of the 2293 bridge. Light-grey cabinets and pilasters, a dark upper wall and
// ceiling with square recessed light panels, white light bars everywhere (three stacked at every console's
// foot, vertical runs up the pilaster edges, under the deck lips), large raked black display banks with teal
// graphics, a black-railed command platform with a chevron stair down the front and lamp posts either side,
// the shallow-V helm/navigation console with its central schematic display, the tall quilted captain's chair
// flanked by two smaller chairs, burgundy turbolift doors aft with a burgundy bench under the aft stations,
// and a red digital clock above. Same frame as the original: origin under the captain's chair, +X forward.

UMaterialInstanceDynamic* UBridgeInteriorComponent::MakeOkuda(const TCHAR* TextureName, float Intensity)
{
	UMaterialInterface* Parent = OkudagramMaterial.LoadSynchronous();
	UTexture* Tex = LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("/Game/Slonk/Bridge/T_Okuda_%s.T_Okuda_%s"), TextureName, TextureName));
	if (!Parent || !Tex)
	{
		return nullptr;
	}
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Parent, this, *FString::Printf(TEXT("Bridge_Okuda_%s_%d"), TextureName, PieceCount));
	M->SetTextureParameterValue(TEXT("Screen"), Tex);
	M->SetScalarParameterValue(TEXT("Intensity"), Intensity);
	M->SetScalarParameterValue(TEXT("UVMode"), ScreenUVMode);
	Materials.Add(M);
	return M;
}

void UBridgeInteriorComponent::BuildViewerGlass()
{
	for (int32 i = 0; i < UConsoleScreens::Places().Num(); ++i)
	{
		const EConsole Is = UConsoleScreens::Places()[i].What; if (Is != EConsole::ViewerPort && Is != EConsole::ViewerStarboard) { continue; }
		FVector Corner, Across, Down; UTexture* Glass = Consoles->GlassOf(UConsoleScreens::Places()[i].Slot); UMaterialInstanceDynamic* M = Glass && UConsoleScreens::FaceOf(i, Corner, Across, Down) ? MakeOkuda(TEXT("Schematic"), DisplayIntensity * 2.35f) : nullptr; if (!M) { continue; }
		// (The engine's plane has its picture's breadth along X and goes down it along Y.)
		M->SetTextureParameterValue(TEXT("Screen"), Glass); UStaticMesh* const Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
		UStaticMeshComponent* G = Piece(Plane, Corner + (Across + Down) * 0.5, FVector(Across.Size(), Down.Size(), 100.0), FRotationMatrix::MakeFromXY(Across, Down).Rotator(), M, false); if (G) { G->SetHiddenInGame(true); }
		ViewerGlass[Is == EConsole::ViewerPort ? 0 : 1] = G;
	}
}

UConsoleScreens* UBridgeInteriorComponent::GetDisplays() const { return (bLiveConsoles || !FApp::CanEverRender()) && UConsoleScreens::AreLive() && SetFrame && SetFrame != this ? Consoles : nullptr; }

FTransform UBridgeInteriorComponent::GetSetTransform() const { return SetFrame ? SetFrame->GetComponentTransform() : GetComponentTransform(); }

void UBridgeInteriorComponent::TickConsoles(AStarshipPawn& Us, const APlayerController& Whose)
{
	const APlayerCameraManager* Cam = Whose.PlayerCameraManager; if (!bLiveConsoles || !Consoles || !SetFrame || !Cam) { return; }
	int32 W = 0, H = 0; Whose.GetViewportSize(W, H); Consoles->Tick(Us, SetFrame->GetComponentTransform(), Cam->GetCameraLocation(), Cam->GetCameraRotation().Vector(), UConsoleScreens::HalfOf(Cam->GetFOVAngle(), W > 0 && H > 0 ? (double)W / H : 16.0 / 9.0));
	// (After they are drawn: what comes up has its picture on it already.)
	for (int32 h = 0; h < 2; ++h) { if (ViewerGlass[h]) { ViewerGlass[h]->SetHiddenInGame(!Us.Displays.Viewer[h].IsSet() || !UConsoleScreens::AreLive()); } }
}

FTransform UBridgeInteriorComponent::BeforeConsole(int32 Which) const
{
	const TConstArrayView<UConsoleScreens::FPlace> All = UConsoleScreens::Places(); if (!SetFrame || !All.IsValidIndex(Which)) { return GetComponentTransform(); }
	// (The stations are round the upper deck; the last three are in the middle, and looked at from the chair.)
	const FVector At = All[Which].At; const bool bMiddle = At.Z < 150.0; const FVector In = bMiddle ? FVector(-1.0, 0.0, 0.0) : -At.GetSafeNormal2D(), Feet = FVector(At.X, At.Y, bMiddle ? 0.0 : 60.0) + In * (bMiddle ? 90.0 : All[Which].Broad > 150.f ? 185.0 : 135.0);
	return FTransform((-In).Rotation(), Feet) * SetFrame->GetComponentTransform();
}

void UBridgeInteriorComponent::SetLiveReadouts(float ShieldFraction, float HullFraction, float Throttle, float WarpFraction, bool bAlert)
{

	for (UMaterialInstanceDynamic* M : TacticalScreens)
	{
		if (M)
		{
			M->SetScalarParameterValue(TEXT("BarA"), FMath::Clamp(ShieldFraction, 0.f, 1.f));
			M->SetScalarParameterValue(TEXT("BarB"), FMath::Clamp(HullFraction, 0.f, 1.f));
			M->SetScalarParameterValue(TEXT("Flash"), bAlert ? 1.f : 0.f);
		}
	}
	for (UMaterialInstanceDynamic* M : HelmScreens)
	{
		if (M)
		{
			M->SetScalarParameterValue(TEXT("BarA"), FMath::Clamp(FMath::Abs(Throttle), 0.f, 1.f));
			M->SetScalarParameterValue(TEXT("BarB"), FMath::Clamp(WarpFraction, 0.f, 1.f));
		}
	}
}

void UBridgeInteriorComponent::SetAlertLighting(int32 Level, float Time)
{
	// Gather the point lights once (or again after a rebuild).
	int32 Count = 0;
	for (USceneComponent* P : Pieces) { if (Cast<UPointLightComponent>(P)) { ++Count; } }
	bool bStale = Count != AlertLights.Num();
	for (const FAlertLight& A : AlertLights) { if (bStale) { break; } UPointLightComponent* L = A.Light.Get(); bStale = !L || !Pieces.Contains(L); }
	if (bStale)
	{
		AlertLights.Reset();
		for (USceneComponent* P : Pieces) { if (UPointLightComponent* L = Cast<UPointLightComponent>(P)) { AlertLights.Add({ L, L->Intensity }); } }
	}
	if (Level == 0 && LastAlertLevel == 0) { return; }
	LastAlertLevel = Level;
	FLinearColor Col = LightColor; float Scale = 1.f;
	if (Level == 1) { Col = FLinearColor::LerpUsingHSV(LightColor, FLinearColor(1.f, 0.72f, 0.35f), 0.6f); Scale = 0.85f; }
	else if (Level == 2) { Col = FLinearColor(1.f, 0.22f, 0.16f); Scale = 0.55f + 0.3f * (0.5f + 0.5f * FMath::Sin(Time * 2.4f)); }
	for (const FAlertLight& A : AlertLights)
	{
		if (UPointLightComponent* L = A.Light.Get()) { L->SetLightColor(Col); L->SetIntensity(A.BaseIntensity * Scale); }
	}
}

UMaterialInstanceDynamic* UBridgeInteriorComponent::RefitScreen(const TCHAR* Name, float Seed, float Intensity, float CellScale, float Gap)
{
	UMaterialInstanceDynamic* M = MakeScreen(DisplayMaterial, Name, Seed, Intensity, CellScale);
	if (M)
	{
		M->SetScalarParameterValue(TEXT("Gap"), Gap);
		M->SetVectorParameterValue(TEXT("PanelColor"), FLinearColor(0.004f, 0.006f, 0.008f));
		M->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(0.2f, 0.95f, 0.75f));
		M->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(0.15f, 0.6f, 1.0f));
		M->SetVectorParameterValue(TEXT("ColorC"), FLinearColor(0.3f, 0.9f, 0.35f));
		M->SetVectorParameterValue(TEXT("ColorD"), FLinearColor(0.6f, 0.95f, 0.9f));
	}
	return M;
}

void UBridgeInteriorComponent::LightBars(float AngleDeg, float Radial, float Z, float Width, int32 Count, float Pitch)
{
	for (int32 i = 0; i < Count; ++i)
	{
		WallBox(AngleDeg, Radial, Z + i * Pitch, 2.f, Width, 5.f, StripWhite, 0.f, false);
	}
}

void UBridgeInteriorComponent::RefitChair(const FVector& FloorPos, float YawDeg, bool bCrew, UMaterialInterface* UniformMat)
{
	const FRotator R(0.f, YawDeg, 0.f);
	const FVector F = R.Vector();
	// Round black base, black column, grey upholstered seat and an egg-shaped grey back on a black spine,
	// with black hoop arms.
	Cyl(FloorPos + FVector(0, 0, 3.f), 27.f, 6.f, ChairBlack, R);
	Cyl(FloorPos + FVector(0, 0, 26), 6.f, 46.f, ChairBlack, R);
	Box(FloorPos + FVector(0, 0, 50), FVector(46, 46, 9), R, SeatGrey);
	Box(FloorPos - F * 20.f + FVector(0, 0, 62), FVector(6, 14, 30), R, ChairBlack);
	Piece(SphereMesh, FloorPos - F * 23.f + FVector(0, 0, 90), FVector(12, 44, 64), R, SeatGrey);
	for (int32 s = -1; s <= 1; s += 2)
	{
		Box(FloorPos - F * 4.f + FVector(0, 0, 72) + R.RotateVector(FVector(0, s * 25.f, 0)), FVector(34, 3.5f, 3.5f), R, ChairBlack);
		Box(FloorPos - F * 20.f + FVector(0, 0, 62) + R.RotateVector(FVector(0, s * 25.f, 0)), FVector(3.5f, 3.5f, 22), R, ChairBlack);
	}
	if (bCrew && bShowCrew)
	{
		Crew(FloorPos + FVector(0, 0, 55.f), YawDeg, UniformMat ? UniformMat : ChairBlack);
	}
}

void UBridgeInteriorComponent::RefitStation(float A, float Chord, float& Seed, bool bConsole)
{
	const float R = WallRadius;
	const float HD = DeckHeight;
	if (bConsole)
	{
		// Cabinet: light-grey block with three light bars at its foot, a black desk top with lit touch panels,
		// and the big raked display bank leaning back against the wall above a black bezel.
		WallBox(A, R - 40.f, HD + 40.f, 60.f, Chord - 12.f, 80.f, PanelGrey);
		LightBars(A, R - 71.f, HD + 8.f, Chord - 24.f);
		WallBox(A, R - 48.f, HD + 81.5f, 48.f, Chord - 14.f, 3.f, ScreenDark, 0.f, false);
		WallBox(A, R - 52.f, HD + 83.6f, 36.f, Chord - 30.f, 1.5f, MakeScreen(ButtonsMaterial, TEXT("RefitTouch"), Seed, DisplayIntensity * 0.8f, 0.7f), 0.f, false);
		WallBox(A, R - 12.f, HD + 132.f, 10.f, Chord - 10.f, 108.f, ScreenDark, -16.f, false);
		// Okudagram screens, dealt round the ring from the starboard bow: weapons, tactical (live), communications,
		// then science, engineering, environmental, navigation on the port side.
		static const TCHAR* Order[] = { TEXT("Weapons"), TEXT("Tactical"), TEXT("Communications"), TEXT("Science"), TEXT("Engineering"), TEXT("Environmental"), TEXT("Navigation") };
		const TCHAR* TexName = Order[RefitStationIndex % UE_ARRAY_COUNT(Order)];
		++RefitStationIndex;
		UMaterialInstanceDynamic* Screen = MakeOkuda(TexName, DisplayIntensity * 2.35f);
		if (Screen && FCString::Strcmp(TexName, TEXT("Tactical")) == 0)
		{
			TacticalScreens.Add(Screen);
		}
		UMaterialInterface* BankMat = Screen ? static_cast<UMaterialInterface*>(Screen) : RefitScreen(TEXT("RefitBank"), Seed + 0.5f, DisplayIntensity * 0.7f, 2.4f, 0.6f);
		// The bank is twice as wide as tall, like the textures.
		WallBox(A, R - 18.4f, HD + 132.f, 2.f, Chord - 22.f, (Chord - 22.f) * 0.5f, BankMat, -16.f, false);
	}
	else
	{
		// The master situation display alone over the aft bench.
		WallBox(A, R - 4.f, HD + 150.f, 8.f, Chord - 10.f, 104.f, ScreenDark, -6.f, false);
		UMaterialInstanceDynamic* Screen = MakeOkuda(TEXT("MasterSituation"), DisplayIntensity * 2.35f);
		UMaterialInterface* BankMat = Screen ? static_cast<UMaterialInterface*>(Screen) : RefitScreen(TEXT("RefitAftBank"), Seed + 0.5f, DisplayIntensity * 0.7f, 2.4f, 0.6f);
		WallBox(A, R - 8.6f, HD + 150.f, 2.f, Chord - 22.f, (Chord - 22.f) * 0.5f, BankMat, -6.f, false);
	}
	Seed += 7.f;
}

void UBridgeInteriorComponent::BuildRefit()
{
	PanelGrey = MakeLit(TEXT("PanelGrey"), FLinearColor(0.52f, 0.53f, 0.55f), 0.6f);
	PanelDark = MakeLit(TEXT("PanelDark"), FLinearColor(0.14f, 0.15f, 0.165f), 0.75f);
	Carpet = MakeLit(TEXT("Carpet"), FLinearColor(0.11f, 0.115f, 0.12f), 0.9f);
	StripWhite = MakeLit(TEXT("StripWhite"), FLinearColor(0.9f, 0.92f, 0.95f), 0.8f, 0.f, FLinearColor(0.95f, 0.97f, 1.0f), LightPanelEmissive * 2.5f);
	Burgundy = MakeLit(TEXT("Burgundy"), FLinearColor(0.28f, 0.045f, 0.055f), 0.7f);
	SeatGrey = MakeLit(TEXT("SeatGrey"), FLinearColor(0.58f, 0.58f, 0.59f), 0.95f);
	RailGrey = MakeLit(TEXT("RailGrey"), FLinearColor(0.45f, 0.45f, 0.47f), 0.35f, 0.4f);
	ScreenDark = MakeLit(TEXT("ScreenDark"), FLinearColor(0.012f, 0.014f, 0.018f), 0.3f);
	UniformMaroon = MakeLit(TEXT("UniformMaroon"), FLinearColor(0.40f, 0.07f, 0.09f), 0.85f);
	ClockRed = MakeLit(TEXT("ClockRed"), FLinearColor(0.1f, 0.0f, 0.0f), 0.5f, 0.f, FLinearColor(1.0f, 0.1f, 0.05f), 6.f);

	const float R = WallRadius;
	const float HD = DeckHeight;          // perimeter deck above the helm floor
	const float HC = HD + 26.f;           // command platform
	const float H = CeilingHeight;
	const float VS = ViewscreenHalfAngle;
	const float RC = 215.f;               // command platform radius
	const float RD = DeckRadius;          // inner edge of the perimeter deck
	const float Lifts[2] = { 150.f, 210.f };
	const float LiftHalf = 12.f;

	// ---- Floors. Helm floor, perimeter deck ring with a black riser and a light strip under its lip, the two-tier
	// command platform behind the helm with black risers, and a chevron stair down the front.
	Cyl(FVector(0, 0, -3), RD + 10.f, 6.f, Carpet);
	Revolve({ FVector2D(RD, 0), FVector2D(R + 15.f, 0), FVector2D(R + 15.f, HD), FVector2D(RD, HD) }, 0.f, 360.f, Carpet);
	Revolve({ FVector2D(RD - 1.5f, 0.f), FVector2D(RD + 1.f, 0.f), FVector2D(RD + 1.f, HD - 5.f), FVector2D(RD - 1.5f, HD - 5.f) }, 0.f, 360.f, ChairBlack);
	Revolve({ FVector2D(RD - 1.f, HD - 5.f), FVector2D(RD + 3.f, HD - 5.f), FVector2D(RD + 3.f, HD - 1.f), FVector2D(RD - 1.f, HD - 1.f) }, 0.f, 360.f, StripWhite, false);
	Revolve({ FVector2D(0.f, 0.f), FVector2D(RC, 0.f), FVector2D(RC, HC), FVector2D(0.f, HC) }, 46.f, 314.f, Carpet);
	Revolve({ FVector2D(RC - 1.f, 0.f), FVector2D(RC + 1.5f, 0.f), FVector2D(RC + 1.5f, HC - 5.f), FVector2D(RC - 1.f, HC - 5.f) }, 46.f, 314.f, ChairBlack);
	Revolve({ FVector2D(RC - 1.f, HC - 5.f), FVector2D(RC + 2.5f, HC - 5.f), FVector2D(RC + 2.5f, HC - 1.f), FVector2D(RC - 1.f, HC - 1.f) }, 46.f, 314.f, StripWhite, false);
	for (int32 s = -1; s <= 1; s += 2)
	{
		// Squared shoulders either side of the stair, black-faced.
		Box(FVector(100.f, s * 170.f, HC * 0.5f), FVector(96.f, 112.f, HC), FRotator::ZeroRotator, Carpet);
		Box(FVector(149.f, s * 170.f, HC * 0.5f - 2.5f), FVector(2.f, 112.f, HC - 5.f), FRotator::ZeroRotator, ChairBlack);
		Box(FVector(149.5f, s * 170.f, HC - 3.f), FVector(2.f, 110.f, 4.f), FRotator::ZeroRotator, StripWhite, false);
	}
	// Two steps, chevron-pointed toward the helm.
	for (int32 st = 0; st < 2; ++st)
	{
		const float Top = HC * (st == 0 ? 0.5f : 1.0f);
		const float X = st == 0 ? 160.f : 136.f;
		Box(FVector(X, 0.f, Top * 0.5f), FVector(28.f, 232.f - st * 20.f, Top), FRotator::ZeroRotator, Carpet);
		for (int32 s = -1; s <= 1; s += 2)
		{
			Box(FVector(X + 12.f, s * 50.f, Top * 0.5f), FVector(28.f, 100.f, Top), FRotator(0.f, s * -22.f, 0.f), Carpet);
		}
		Box(FVector(X + 26.f, 0.f, Top - 2.5f), FVector(2.f, 60.f, 4.f), FRotator::ZeroRotator, StripWhite, false);
	}

	// ---- Handrail round the command platform: black round top rail and a thin lower rail on flat grey posts,
	// open at the front; a black lamp post with light bars at each stair end.
	{
		const float RR = RC + 10.f;
		const float Arc0 = 50.f, Arc1 = 310.f;
		Revolve({ FVector2D(RR - 3.f, HC + 93.f), FVector2D(RR + 3.f, HC + 93.f), FVector2D(RR + 3.f, HC + 99.f), FVector2D(RR - 3.f, HC + 99.f) }, Arc0, Arc1, ChairBlack, false);
		Revolve({ FVector2D(RR - 1.5f, HC + 52.f), FVector2D(RR + 1.5f, HC + 52.f), FVector2D(RR + 1.5f, HC + 55.f), FVector2D(RR - 1.5f, HC + 55.f) }, Arc0, Arc1, RailGrey, false);
		const int32 Posts = 16;
		for (int32 i = 0; i < Posts; ++i)
		{
			const float A = FMath::Lerp(Arc0, Arc1, (float)i / (Posts - 1));
			Box(FRotator(0.f, A, 0.f).Vector() * RR + FVector(0, 0, HC + 47.f), FVector(2.f, 7.f, 94.f), FRotator(0.f, A, 0.f), RailGrey, false);
		}
		for (int32 s = -1; s <= 1; s += 2)
		{
			const FVector P(176.f, s * 132.f, 0.f);
			Cyl(P + FVector(0, 0, HC * 0.5f + 60.f), 7.f, 120.f, ChairBlack, FRotator::ZeroRotator, false);
			for (int32 k = 0; k < 3; ++k)
			{
				Cyl(P + FVector(0, 0, HC * 0.5f + 70.f + k * 14.f), 7.6f, 5.f, StripWhite, FRotator::ZeroRotator, false);
			}
			// Small black side table beside each post.
			Cyl(P + FVector(-30.f, s * 30.f, HC + 55.f), 4.f, 60.f, ChairBlack, FRotator::ZeroRotator, false);
			Piece(CylinderMesh, P + FVector(-30.f, s * 30.f, HC + 86.f), FVector(70.f, 34.f, 4.f), FRotator(0.f, s * 30.f, 0.f), ChairBlack, false);
		}
	}

	// ---- Walls and ceiling: light-grey wall behind the cabinets, dark grey above the display banks and overhead,
	// square recessed light panels in a ring, a ribbed grey dome at the centre.
	Revolve({ FVector2D(R + 4.f, HD), FVector2D(R + 16.f, HD), FVector2D(R + 16.f, HD + 150.f), FVector2D(R + 4.f, HD + 150.f) }, VS, 360.f - VS, PanelGrey);
	Revolve({ FVector2D(R + 4.f, HD + 150.f), FVector2D(R + 16.f, HD + 150.f), FVector2D(R + 16.f, H + 2.f), FVector2D(R + 4.f, H + 2.f) }, VS, 360.f - VS, PanelDark);
	Revolve({ FVector2D(R - 2.f, H - 36.f), FVector2D(R + 6.f, H - 36.f), FVector2D(R + 6.f, H - 32.f), FVector2D(R - 2.f, H - 32.f) }, VS, 360.f - VS, StripWhite, false);
	Cyl(FVector(0, 0, H + 6.f), R + 20.f, 12.f, PanelDark);
	Revolve({ FVector2D(0.f, H - 1.f), FVector2D(R * 0.98f, H - 1.f), FVector2D(R * 0.98f, H + 1.f), FVector2D(0.f, H + 1.f) }, 0.f, 360.f, PanelDark);
	for (int32 i = 0; i < 10; ++i)
	{
		const float A = i * 36.f + 18.f;
		Box(FRotator(0.f, A, 0.f).Vector() * (R * 0.72f) + FVector(0, 0, H - 2.f), FVector(70.f, 44.f, 3.f), FRotator(0.f, A, 0.f), StripWhite, false);
	}
	Piece(SphereMesh, FVector(0, 0, H + 20.f), FVector(240.f, 240.f, 90.f), FRotator::ZeroRotator, PanelGrey, false);
	Revolve({ FVector2D(90.f, H - 22.f), FVector2D(122.f, H - 22.f), FVector2D(122.f, H - 18.f), FVector2D(90.f, H - 18.f) }, 0.f, 360.f, StripWhite, false);
	Cyl(FVector(0, 0, H - 26.f), 52.f, 4.f, StripWhite, FRotator::ZeroRotator, false);

	// ---- Perimeter stations every 32 degrees, pilasters with vertical light bars between them; the turbolifts
	// and the viewscreen are left clear.
	const float Step = 32.f;
	const float Chord = 2.f * R * FMath::Sin(FMath::DegreesToRadians(Step * 0.5f));
	float Seed = 11.f;
	TArray<float> StationAngles;
	for (float A = VS + Step * 0.5f + 4.f; A < 360.f - VS - Step * 0.4f; A += Step)
	{
		bool bLift = false;
		for (float L : Lifts)
		{
			if (FMath::Abs(FMath::FindDeltaAngleDegrees(A, L)) < LiftHalf + Step * 0.45f)
			{
				bLift = true;
			}
		}
		if (bLift)
		{
			continue;
		}
		const bool bAft = FMath::Abs(FMath::FindDeltaAngleDegrees(A, 180.f)) < 8.f;
		RefitStation(A, Chord, Seed, !bAft);
		if (!bAft)
		{
			StationAngles.Add(A);
		}
	}
	for (float A = VS + 4.f; A <= 360.f - VS - 3.f; A += Step)
	{
		bool bNearLift = false;
		for (float L : Lifts)
		{
			bNearLift |= FMath::Abs(FMath::FindDeltaAngleDegrees(A, L)) < LiftHalf + 8.f;
		}
		if (bNearLift)
		{
			continue;
		}
		WallBox(A, R - 30.f, (HD + H) * 0.5f, 64.f, 16.f, H - HD, PanelGrey);
		// A vertical light bar up each edge of the pilaster's inner face.
		for (int32 s = -1; s <= 1; s += 2)
		{
			const FVector Dir = FRotator(0.f, A, 0.f).Vector();
			const FVector Side = FRotator(0.f, A + 90.f, 0.f).Vector();
			Box(Dir * (R - 63.f) + Side * (s * 6.5f) + FVector(0, 0, HD + 90.f + (H - HD - 110.f) * 0.5f), FVector(2.f, 2.5f, H - HD - 110.f), FRotator(0.f, A, 0.f), StripWhite, false);
		}
	}

	// ---- Viewscreen: a wide opening in a light-grey frame with a sill console under it and a dark lintel.
	Revolve({ FVector2D(R + 2.f, HD), FVector2D(R + 12.f, HD), FVector2D(R + 12.f, ViewscreenBottom), FVector2D(R + 2.f, ViewscreenBottom) }, -VS, VS, PanelGrey);
	LightBars(0.f, R - 1.f, HD + 8.f, 200.f);
	Revolve({ FVector2D(R - 6.f, ViewscreenBottom - 10.f), FVector2D(R + 8.f, ViewscreenBottom - 10.f), FVector2D(R + 8.f, ViewscreenBottom), FVector2D(R - 6.f, ViewscreenBottom) }, -VS, VS, LightGrey, false);
	Revolve({ FVector2D(R + 2.f, ViewscreenTop), FVector2D(R + 16.f, ViewscreenTop), FVector2D(R + 16.f, H + 2.f), FVector2D(R + 2.f, H + 2.f) }, -VS, VS, PanelDark);
	Revolve({ FVector2D(R - 6.f, ViewscreenTop), FVector2D(R + 8.f, ViewscreenTop), FVector2D(R + 8.f, ViewscreenTop + 10.f), FVector2D(R - 6.f, ViewscreenTop + 10.f) }, -VS, VS, LightGrey, false);
	for (int32 s = -1; s <= 1; s += 2)
	{
		WallBox(s * (VS + 1.5f), R + 1.f, (HD + H) * 0.5f, 34.f, 24.f, H - HD, LightGrey);
		WallBox(s * (VS - 0.8f), R - 2.f, (ViewscreenBottom + ViewscreenTop) * 0.5f, 2.f, 2.5f, ViewscreenTop - ViewscreenBottom, StripWhite, 0.f, false);
	}

	// ---- Turbolifts aft: burgundy doors in pale surrounds with a small lit sign, light bars up the surround edges.
	for (float A : Lifts)
	{
		WallBox(A, R + 8.f, HD + 110.f, 8.f, 150.f, 220.f, LightGrey);
		WallBox(A, R + 1.f, HD + 100.f, 4.f, 110.f, 200.f, Burgundy);
		WallBox(A, R - 1.5f, HD + 100.f, 1.f, 2.f, 196.f, ChairBlack, 0.f, false);
		WallBox(A, R - 1.f, HD + 212.f, 2.f, 40.f, 7.f, ClockRed, 0.f, false);
		for (int32 s = -1; s <= 1; s += 2)
		{
			WallBox(A + s * 7.6f, R + 3.f, HD + 110.f, 2.f, 3.f, 216.f, StripWhite, 0.f, false);
		}
	}
	// The burgundy bench under the aft display, between the lifts, and the red clock above the aft centre.
	{
		const float A = 180.f;
		WallBox(A, R - 32.f, HD + 22.f, 52.f, 300.f, 44.f, Burgundy);
		WallBox(A, R - 10.f, HD + 62.f, 14.f, 300.f, 44.f, Burgundy);
		LightBars(A, R - 59.f, HD + 8.f, 296.f);
		WallBox(A, R + 2.f, H - 48.f, 2.f, 36.f, 9.f, ClockRed, 0.f, false);
	}

	// ---- Helm and navigation: a shallow-V console of two light-grey wings with black tops outlined in white,
	// slanted ends with three diagonal light bars, a grey base with a lit panel, and between the two chairs a
	// pedestal carrying the round ship schematic that faces the captain.
	{
		const float X0 = 236.f;
		for (int32 s = -1; s <= 1; s += 2)
		{
			const FRotator Rw(0.f, s * 20.f, 0.f);
			const FVector C = FVector(X0, s * 78.f, 0.f);
			Box(C + FVector(0, 0, 44.f), FVector(62.f, 168.f, 88.f), Rw, PanelGrey);
			Box(C + FVector(0, 0, 90.f), FVector(70.f, 174.f, 4.f), FRotator(-8.f, s * 20.f, 0.f), ScreenDark);
			Box(C + FVector(0, 0, 92.5f), FVector(72.f, 176.f, 1.2f), FRotator(-8.f, s * 20.f, 0.f), StripWhite, false);
			Box(C + FVector(1.f, 0, 93.2f), FVector(62.f, 166.f, 1.2f), FRotator(-8.f, s * 20.f, 0.f), ScreenDark, false);
			{
				UMaterialInstanceDynamic* Wing = MakeOkuda(s < 0 ? TEXT("Helm") : TEXT("Navigation"), DisplayIntensity * 0.5f);
				if (Wing && s < 0)
				{
					HelmScreens.Add(Wing);
				}
				UMaterialInterface* WingMat = Wing ? static_cast<UMaterialInterface*>(Wing) : MakeScreen(ButtonsMaterial, s < 0 ? TEXT("RefitHelm") : TEXT("RefitNav"), 101.f + s, DisplayIntensity * 0.9f, 0.7f);
				Box(C + FVector(4.f, 0, 94.2f), FVector(60.f, 120.f, 1.f), FRotator(-8.f, s * 20.f, 0.f), WingMat, false);
			}
			// Three diagonal light bars on the outboard end face.
			for (int32 k = 0; k < 3; ++k)
			{
				Box(C + Rw.RotateVector(FVector(-10.f + k * 12.f, s * 85.f, 0.f)) + FVector(0, 0, 40.f + k * 10.f), FVector(4.f, 2.f, 26.f), FRotator(0.f, s * 20.f, s * 35.f), StripWhite, false);
			}
		}
		Box(FVector(X0 - 20.f, 0.f, 44.f), FVector(60.f, 60.f, 88.f), FRotator::ZeroRotator, PanelGrey);
		Box(FVector(X0 - 51.f, 0.f, 40.f), FVector(2.f, 40.f, 48.f), FRotator::ZeroRotator, StripWhite, false);
		// Schematic pedestal between the helm chairs: tall enough that its screen clears the platform edge from
		// the captain's chair, with a small touch panel above the screen.
		Box(FVector(X0 - 92.f, 0.f, 70.f), FVector(28.f, 46.f, 140.f), FRotator::ZeroRotator, PanelGrey);
		Box(FVector(X0 - 106.5f, 0.f, 92.f), FVector(1.5f, 40.f, 84.f), FRotator::ZeroRotator, ScreenDark, false);
		{
			UMaterialInstanceDynamic* Sch = MakeOkuda(TEXT("Schematic"), DisplayIntensity * 1.5f);
			UMaterialInterface* SchMat = Sch ? static_cast<UMaterialInterface*>(Sch) : RefitScreen(TEXT("RefitSchematic"), 77.f, DisplayIntensity, 1.4f, 0.3f);
			Box(FVector(X0 - 107.5f, 0.f, 84.f), FVector(1.f, 34.f, 34.f), FRotator::ZeroRotator, SchMat, false);
			Box(FVector(X0 - 107.5f, 0.f, 118.f), FVector(1.f, 30.f, 10.f), FRotator::ZeroRotator, MakeScreen(ButtonsMaterial, TEXT("RefitPedestal"), 303.f, DisplayIntensity * 1.5f, 0.5f), false);
		}
		for (int32 s = -1; s <= 1; s += 2)
		{
			RefitChair(FVector(X0 - 92.f, s * 70.f, 0.f), 0.f, true, UniformMaroon);
		}
	}

	// ---- Captain's chair at the platform centre: tall quilted grey back with a headrest, black arms with small
	// touch panels, a grey pedestal; the camera sits at its headrest. Two smaller grey chairs flank it.
	Cyl(FVector(0, 0, HC + 2.5f), 60.f, 5.f, ChairBlack);
	Cyl(FVector(0, 0, HC + 22.f), 14.f, 36.f, PanelGrey);
	Box(FVector(-4.f, 0, HC + 46.f), FVector(60, 58, 12), FRotator::ZeroRotator, SeatGrey);
	// The back stays below the eye line (z 165 at the headrest) so the view aft is not our own chair.
	for (int32 k = 0; k < 4; ++k)
	{
		Box(FVector(-33.f - k * 1.0f, 0, HC + 52.f + k * 11.f), FVector(12, 54 - k * 2.f, 10), FRotator(-6.f, 0.f, 0.f), SeatGrey);
	}
	Box(FVector(-41.f, 0, HC + 58.f), FVector(4, 58, 76), FRotator(-6.f, 0.f, 0.f), ChairBlack);
	for (int32 s = -1; s <= 1; s += 2)
	{
		Box(FVector(-4.f, s * 36.f, HC + 70.f), FVector(56, 10, 9), FRotator::ZeroRotator, ChairBlack);
		Box(FVector(12.f, s * 36.f, HC + 75.f), FVector(18, 8, 1.5f), FRotator::ZeroRotator, MakeScreen(ButtonsMaterial, TEXT("RefitArm"), 200.f + s, DisplayIntensity * 0.7f, 0.5f), false);
		RefitChair(FVector(-20.f, s * 128.f, HC), 0.f, false, nullptr);
	}

	// ---- Perimeter crew: chairs at the stations, some occupied.
	int32 k = 0;
	for (float A : StationAngles)
	{
		const bool bCrew = (k % 3) != 1;
		UMaterialInterface* Uni = (k % 2 == 0) ? UniformMaroon : UniformRed;
		RefitChair(FRotator(0.f, A, 0.f).Vector() * (R - 132.f) + FVector(0, 0, HD), A, bCrew, Uni);
		++k;
	}

	// ---- Lighting: cool, fairly dim fill; the strips and panels do the accenting.
	for (int32 i = 0; i < 6; ++i)
	{
		const float A = i * 60.f + 30.f;
		Light(FRotator(0.f, A, 0.f).Vector() * (R * 0.6f) + FVector(0, 0, H - 100.f), LightIntensity * 0.7f, 1300.f);
	}
	Light(FVector(0, 0, H - 50.f), LightIntensity * 0.5f, 1200.f);
}
