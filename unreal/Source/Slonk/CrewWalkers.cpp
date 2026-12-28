#include "CrewWalkers.h"
#include "BridgeInteriorComponent.h"
#include "CrewFigure.h"
#include "Animation/MorphTarget.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "CrewRoster.h"
#include "ReferenceSkeleton.h"
#include "MeshPrims.h"
#include "PersonPawn.h"
#include "ShipInterior.h"
#include "ShipSystemsComponent.h"
#include "SlonkMaterials.h"
#include "StarshipPawn.h"
#include "ShuttlecraftPawn.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/BlendSpace.h"
#include "Components/DynamicMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GeometryScript/MeshNormalsFunctions.h"
#include "Materials/MaterialInstanceDynamic.h"

// ---- the figure ---------------------------------------------------------------------------------------------

ACrewFigure::ACrewFigure()
{
	PrimaryActorTick.bCanEverTick = false;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Figure = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Figure"));
	Figure->SetupAttachment(Root);
	// The mannequin faces +Y; the figure's root faces +X, at the feet.
	Figure->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	Figure->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Figure->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	Figure->CastShadow = true;
	Figure->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	Hair = CreateDefaultSubobject<UDynamicMeshComponent>(TEXT("Hair"));
	Hair->SetupAttachment(Root);
	Hair->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Hair->CastShadow = false;
}

namespace
{
struct FOfficerFit
{
	const TCHAR* Asset;
	float Scale;
};

FOfficerFit OfficerFit(const FCrewMember& M)
{
	if (M.Rank >= ECrewRank::Count || M.Department >= ECrewDepartment::Count)
		return {nullptr, 1.f};
	if (M.Species == TEXT("Bolian")) return {TEXT("Bolo"), 1.014f};
 if (M.Species == TEXT("Deltan")) return {TEXT("Dela"), .995f};
 if (M.Species == TEXT("Andorian")) return {TEXT("Thren"), 1.014f};
	if (M.Species == TEXT("Klingon")) return {TEXT("Korr"), 1.085f};
	if (M.Species == TEXT("Orion")) return {TEXT("Sela"), .982f};
	const bool bUseA = M.Pronoun == TEXT("she") || (M.Pronoun != TEXT("he") && (M.Id & 1));
	if (M.Species == TEXT("Vulcan"))
		return bUseA ? FOfficerFit{TEXT("Vela"), .993f} : FOfficerFit{TEXT("Teral"), 1.034f};
	// Use a generated humanoid for species without an authored head. Keep their
	// roster identity, department and grade when a species-specific fit is absent.
	// Keep recurring human department heads visually distinct across watches and promotions.
	const FString Full = M.FullName();
	if (Full == TEXT("Ilse Varga")) return {TEXT("Mira"), .944f};
	if (Full == TEXT("Imani Okonkwo")) return {TEXT("Imani"), .988f};
	if (Full == TEXT("Rhys Dahl")) return {TEXT("Jonas"), 1.046f};
	if (Full == TEXT("Elena Vasquez")) return {TEXT("Ellis"), .967f};
	if (Full == TEXT("Pell Haskins")) return {TEXT("Ren"), 1.02f};
	if (bUseA)
	{
		if (M.Age >= 47) return {TEXT("Ellis"), .967f};
		return (M.Id % 3 == 1) ? FOfficerFit{TEXT("Imani"), .988f} : FOfficerFit{TEXT("Mira"), .944f};
	}
	return (M.Age >= 46 || M.Id % 5 == 2) ? FOfficerFit{TEXT("Ren"), 1.02f} : FOfficerFit{TEXT("Jonas"), 1.046f};
}

FString OfficerPath(const TCHAR* Base, const FCrewMember& M)
{
	const FString Name = (M.Rank < ECrewRank::Ensign ? FString(TEXT("E")) : FString()) + Base;
	const bool Relief=M.Species==TEXT("Bolian") || M.Species==TEXT("Deltan");
 return FString::Printf(TEXT("/Game/Slonk/Crew/R32/%sSK_%s.SK_%s"), Relief?TEXT("Relief/"):TEXT(""), *Name, *Name);
}

FLinearColor DivisionColor(ECrewDepartment Dept)
{
	switch (Dept)
	{
	case ECrewDepartment::Command: return FLinearColor(0.8f, 0.68f, 0.49f);
	case ECrewDepartment::Helm: return FLinearColor(0.44f, 0.46f, 0.5f);
	case ECrewDepartment::Operations: return FLinearColor(0.043f, 0.11f, 0.29f);
	case ECrewDepartment::Engineering: return FLinearColor(0.79f, 0.399f, 0.043f);
	case ECrewDepartment::Science: return FLinearColor(0.39f, 0.435f, 0.5f);
	case ECrewDepartment::Medical: return FLinearColor(0.34f, 0.67f, 0.435f);
	case ECrewDepartment::Tactical: return FLinearColor(0.035f, 0.19f, 0.097f);
	case ECrewDepartment::Security: return FLinearColor(0.035f, 0.19f, 0.097f);
	case ECrewDepartment::Services: return FLinearColor(0.235f, 0.55f, 0.77f);
	default: return FLinearColor::White;
	}
}
}

static void ApplyCrewColors(USkinnedMeshComponent *Figure, USkeletalMesh *Asset, const FCrewMember &M,
							TArray<TObjectPtr<UMaterialInstanceDynamic>> &Mids)
{
	const auto Division = DivisionColor(M.Department);
	const FLinearColor Stripe = M.Department == ECrewDepartment::Command ? FLinearColor(.47f, .027f, .036f) : Division;
	FRandomStream Identity(M.Id ^ 0x53710);
	const float Shade = Identity.FRandRange(.86f, 1.12f);
	const float Gray = FMath::Clamp((M.Age - 40.f) / 95.f, 0.f, .4f);
	const auto &Slots = Asset->GetMaterials();
	for (int32 Slot = 0; Slot < Slots.Num(); ++Slot)
	{
		const FString Name = Slots[Slot].MaterialSlotName.ToString();
		const bool bStripe = Name.EndsWith(TEXT("_Stripe"));
		const bool bHair = Name.EndsWith(TEXT("_Hair")) || Name.EndsWith(TEXT("_Lock"));
		const bool bSkin = Name.EndsWith(TEXT("_Skin")) || Name.EndsWith(TEXT("_Lip")) || Name.EndsWith(TEXT("_Shade"));
		if (!bStripe && !Name.EndsWith(TEXT("_Binding")) && !bSkin && !bHair)
			continue;
		if (auto *Mid = Figure->CreateDynamicMaterialInstance(Slot))
		{
			FLinearColor Tint = bStripe ? Stripe : Division;
			if (bHair || bSkin)
			{
				if (!Mid->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Tint")), Tint))
					continue;
				if (bSkin)
					Tint *= Shade;
				else
					Tint = FMath::Lerp(Tint, FLinearColor(.38f, .36f, .34f), Gray);
				Tint.A = 1.f;
			}
			Mid->SetVectorParameterValue(TEXT("Tint"), Tint);
			Mids.Add(Mid);
		}
	}
}

bool UCrewFigureComponent::SeatMember(const FCrewMember &M)
{
	const auto Fit = OfficerFit(M);
	if (!Fit.Asset)
		return false;
	USkeletalMesh *Asset = LoadObject<USkeletalMesh>(nullptr, *OfficerPath(Fit.Asset, M));
	const FName Grade(*FString::Printf(TEXT("Grade%d"), int32(M.Rank)));
	if (!Asset)
		return false;
	EmptyOverrideMaterials();
	Mids.Reset();
	SetSkinnedAssetAndUpdate(Asset);
	SetRelativeScale3D(FVector(Fit.Scale));
	ApplyCrewColors(this, Asset, M, Mids);
	PoseSeated();
	// Aim each segment from its reference axis. UEFN faces +Y in component space.
	const FReferenceSkeleton &Ref = Asset->GetRefSkeleton();
	for (const FString &Suffix : {FString(TEXT("_l")), FString(TEXT("_r"))})
	{
		const FName Thigh(*(FString(TEXT("thigh")) + Suffix));
		const FVector Hip = GetBoneLocationByName(Thigh, EBoneSpaces::ComponentSpace);
		const double Side = FMath::Sign(Hip.X);
		SetBoneLocationByName(Thigh, Hip - FVector(0, 0, 4.65), EBoneSpaces::ComponentSpace);
		RefreshBoneTransforms();
		auto Aim = [&](const TCHAR *Part, const TCHAR *End, FVector Goal) {
			const FName Bone(*(FString(Part) + Suffix));
			const int32 Child = Ref.FindBoneIndex(FName(*(FString(End) + Suffix)));
			const int32 Index = Ref.FindBoneIndex(Bone);
			if (Child == INDEX_NONE || Index == INDEX_NONE)
				return;
			const FQuat Rest = Ref.GetRefBonePose()[Index].GetRotation();
			FQuat Axis = Rest;
			for (int32 I = Ref.GetParentIndex(Index); I != INDEX_NONE; I = Ref.GetParentIndex(I))
				Axis = Ref.GetRefBonePose()[I].GetRotation() * Axis;
			FVector Endpoint = FVector::ZeroVector;
			for (int32 I = Child; I != Index; I = Ref.GetParentIndex(I))
			{
				if (I == INDEX_NONE)
					return;
				Endpoint = Ref.GetRefBonePose()[I].TransformPosition(Endpoint);
			}
			const FVector Ray = Axis.RotateVector(Endpoint);
			SetBoneRotationByName(Bone, (FQuat::FindBetweenVectors(Ray, Goal) * Axis).Rotator(), EBoneSpaces::ComponentSpace);
			RefreshBoneTransforms();
		};
		Aim(TEXT("thigh"), TEXT("calf"), FVector(.10 * Side, 1, -.157));
		Aim(TEXT("calf"), TEXT("foot"), FVector(.036 * Side, -.03, -1));
		Aim(TEXT("upperarm"), TEXT("lowerarm"), FVector(.16 * Side, .70, -1));
		Aim(TEXT("lowerarm"), TEXT("hand"), FVector(-.21 * Side, 1, .15));
		Aim(TEXT("hand"), TEXT("middle_01"), FVector(-.12 * Side, 1, -.18));
	}
	ActiveMorphTargets.Reset();
	MorphTargetWeights.Init(0.f, Asset->GetMorphTargets().Num());
	for (int32 i = 0; i < Asset->GetMorphTargets().Num(); ++i)
	{
		const auto *Target = Asset->GetMorphTargets()[i].Get();
		if (Target && (Target->GetFName() == Grade || Target->GetFName() == TEXT("SeatFold")))
		{
			ActiveMorphTargets.Add(Target, i);
			MorphTargetWeights[i] = 1.f;
		}
	}
	MarkRenderDynamicDataDirty();
	return true;
}

bool ACrewFigure::SetupOfficer(const FCrewMember& M, UBlendSpace* Blend)
{
	const FOfficerFit Fit = OfficerFit(M);
	if (!Fit.Asset || !Blend) return false;
	const FString Path = OfficerPath(Fit.Asset, M);
	USkeletalMesh* Asset = LoadObject<USkeletalMesh>(nullptr, *Path);
	const FName Grade(*FString::Printf(TEXT("Grade%d"), static_cast<int32>(M.Rank)));
	if (!Asset) return false;
	Figure->EmptyOverrideMaterials();
	Figure->SetSkeletalMesh(Asset);
	Figure->ClearMorphTargets();
	Figure->SetRelativeScale3D(FVector(Fit.Scale));
	Hair->SetVisibility(false);
	Mids.Reset();
	ApplyCrewColors(Figure, Asset, M, Mids);
	Figure->PlayAnimation(Blend, true);
	if (Asset->FindMorphTarget(Grade)) { Figure->SetMorphTarget(Grade, 1.f); }
	Speed = -1.f;
	Member = M.Id;
	return true;
}

void ACrewFigure::Setup(USkeletalMesh* Mesh, UBlendSpace* Blend, UMaterialInterface* Crew, UTexture* Base, UTexture* Normal, const FLinearColor& Jacket, const FLinearColor& Skin, const FLinearColor& HairColor)
{
	Figure->EmptyOverrideMaterials();
	Figure->ClearMorphTargets();
	Figure->SetRelativeScale3D(FVector::OneVector);
	Hair->SetVisibility(true);
	Figure->SetSkeletalMesh(Mesh);
	if (Crew && Mesh)
	{
		SlonkCrew::Dress(Figure, this, Crew, Mids, Base, Normal, nullptr);
		SlonkCrew::SetDress(Mids, FCrewDress::Uniform(Jacket, Skin));
	}
	if (Blend) { Figure->PlayAnimation(Blend, true); }
	// A dark cap over the crown stands for hair, as on the person.
	{
		using namespace SlonkMesh;
		UDynamicMesh* M = NewObject<UDynamicMesh>(this);
		CurrentMaterialID() = 0;
		Ellipsoid(M, FVector(-1.f, 0.f, 3.f), FVector(12.5f, 12.f, 8.5f), 14);
		FGeometryScriptCalculateNormalsOptions NO;
		UGeometryScriptLibrary_MeshNormalsFunctions::RecomputeNormals(M, NO);
		Hair->GetDynamicMesh()->SetMesh(MoveTemp(M->GetMeshRef()));
		Hair->NotifyMeshUpdated();
		if (UMaterialInterface* Hull = SlonkMaterials::LoadOrFallback(TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(SlonkMaterials::HullPath)), TEXT("Hull"), true))
		{
			HairMID = UMaterialInstanceDynamic::Create(Hull, this);
			HairMID->SetVectorParameterValue(TEXT("HullColor"), HairColor);
			HairMID->SetScalarParameterValue(TEXT("PanelScale"), 3.f);
			HairMID->SetScalarParameterValue(TEXT("Roughness"), 0.9f);
			HairMID->SetScalarParameterValue(TEXT("Metallic"), 0.f);
			Hair->SetMaterial(0, HairMID);
		}
	}
	Speed = -1.f;
}

void ACrewFigure::Pose(const FTransform& Feet, float SpeedCm)
{
	SetActorTransform(Feet);
	if (!FMath::IsNearlyEqual(Speed, SpeedCm))
	{
		Speed = SpeedCm;
		if (UAnimSingleNodeInstance* Node = Figure->GetSingleNodeInstance()) { Node->SetBlendSpacePosition(FVector(0.f, SpeedCm, 0.f)); }
	}
	if (Hair && Hair->IsVisible() && Figure->DoesSocketExist(TEXT("head")))
	{
		Hair->SetWorldLocationAndRotation(Figure->GetSocketLocation(TEXT("head")) + Feet.GetUnitAxis(EAxis::Z) * 9.0, Feet.GetRotation());
	}
}

// ---- the walkers --------------------------------------------------------------------------------------------

UCrewWalkersComponent::UCrewWalkersComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	const FString A = TEXT("/Game/Characters/UEFN_Mannequin/Animations/");
	FigureMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(SlonkCrew::UEFNPath));
	FigureBaseMap = TSoftObjectPtr<UTexture>(FSoftObjectPath(SlonkCrew::UEFNBasePath));
	FigureNormalMap = TSoftObjectPtr<UTexture>(FSoftObjectPath(SlonkCrew::UEFNNormalPath));
	LocomotionBlend = TSoftObjectPtr<UBlendSpace>(FSoftObjectPath(A + TEXT("BS_Crew_Locomotion2D.BS_Crew_Locomotion2D")));
	CrewMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(SlonkCrew::CrewMaterialPath));
}

AStarshipPawn* UCrewWalkersComponent::Ship() const { return Cast<AStarshipPawn>(GetOwner()); }
UShipInteriorComponent* UCrewWalkersComponent::Interior() const { AStarshipPawn* S = Ship(); return S ? S->GetInterior() : nullptr; }
UCrewRosterSubsystem* UCrewWalkersComponent::Roster() const
{
	AStarshipPawn* S = Ship();
	if (!S || !S->HasCrewModel() || !S->GetGameInstance()) { return nullptr; }
	return S->GetGameInstance()->GetSubsystem<UCrewRosterSubsystem>();
}

void UCrewWalkersComponent::PrimeWardrobe(const UCrewRosterSubsystem& People)
{
	TArray<FSoftObjectPath> Paths;
	for (const FCrewMember& M : People.GetRoster())
	{
		const auto Fit = OfficerFit(M);
		if (Fit.Asset) { Paths.AddUnique(FSoftObjectPath(OfficerPath(Fit.Asset, M))); }
	}
	if (Paths == WardrobePaths) { return; }
	WardrobePaths = MoveTemp(Paths);
	WardrobeLoad = WardrobePaths.IsEmpty() ? nullptr :
		UAssetManager::GetStreamableManager().RequestAsyncLoad(WardrobePaths);
}

void UCrewWalkersComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	for (ACrewFigure* F : Pool) { if (F) { F->Destroy(); } }
	Pool.Reset();
	WardrobeLoad.Reset();
	WardrobePaths.Reset();
	Super::EndPlay(Reason);
}

bool UCrewWalkersComponent::InTransit(int32 Id) const
{
	const auto* Index = ByMember.Find(Id);
	return Index && Walkers[*Index].bMoving && Walkers[*Index].bInLift;
}

void UCrewWalkersComponent::SynchronizeBridgeRide(const TArray<int32>& Members)
{
	// The bridge car has one travel clock. Only change the pending first lift leg
	// on each rider's private route. Keep all stops, walking paths and later lifts.
	TArray<FPlanRouteLeg*, TInlineAllocator<4>> Trips;
	double Duration = 0.;
	for (int32 Id : Members)
	{
		const auto* Index = ByMember.Find(Id);
		if (!Index)
			continue;
		auto& W = Walkers[*Index];
		if (W.BridgeRoute && W.bMoving && W.bInLift && W.Leg == 0 && W.Route.Legs.IsValidIndex(0) && W.Route.Legs[0].bLift)
		{
			auto& Leg = W.Route.Legs[0];
			Trips.Add(&Leg);
			Duration = FMath::Max(Duration, Leg.Seconds);
		}
	}
	for (auto* Leg : Trips)
		Leg->Seconds = Duration;
}

bool UCrewWalkersComponent::ReachedBridge(int32 Id) const
{
	const auto* Index = ByMember.Find(Id);
	if (!Index || !Interior())
		return false;
	const auto& W = Walkers[*Index];
	return !W.bMoving && W.Place == Interior()->IndexOf(EShipRoom::Bridge);
}

void UCrewWalkersComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UShipInteriorComponent* I = Interior();
	const auto* People = Roster();
	if (!People) { return; }
	if (bFigures && WardrobePaths.IsEmpty() && People->GetRoster().Num() > 0) { PrimeWardrobe(*People); }
	if (!I || !I->IsBuilt()) { return; }
	if (!Router) { Router = MakeUnique<FPlanRouter>(I->GetPlan()); }
	SyncTimer -= DeltaTime;
	if (SyncTimer <= 0.f) { SyncTimer = 0.5f; Sync(!bSettled); bSettled = true; }
	auto* Bridge = GetOwner()->FindComponentByClass<UBridgeInteriorComponent>();
	if (Bridge)
		Bridge->AdvanceWatch();
	for (auto& W : Walkers)
	{
		if (Bridge && Bridge->OwnsCrew(W.Member))
		{
			Release(W);
			continue;
		}
		Advance(W, DeltaTime);
	}
	UpdateFigures();
}

int32 UCrewWalkersComponent::NumMoving() const { int32 N = 0; for (const FCrewWalker& W : Walkers) { if (W.bMoving) { ++N; } } return N; }
int32 UCrewWalkersComponent::NumInLift() const { int32 N = 0; for (const FCrewWalker& W : Walkers) { if (W.bInLift) { ++N; } } return N; }
int32 UCrewWalkersComponent::FiguresShown() const { int32 N = 0; for (const FCrewWalker& W : Walkers) { if (W.Figure.IsValid()) { ++N; } } return N; }

void UCrewWalkersComponent::Settle()
{
	for (FCrewWalker& W : Walkers) { W.Where.Empty(); W.bMoving = false; W.bInLift = false; }
	bSettled = false; SyncTimer = 0.f;
}

// ---- where the roster's compartments are on the plan ----

int32 UCrewWalkersComponent::PlaceFor(const FString& Where, int32 Seed) const
{
	UShipInteriorComponent* I = Interior();
	if (!I || !I->IsBuilt() || Where.IsEmpty()) { return INDEX_NONE; }
	// The roster's compartments (CrewRoster.cpp PostingFor, Place) against the sets and the plan's rooms by
	// name. A compartment with many rooms spreads its people over them by a hash of who they are, so everyone
	// has their own cabin and their own lab. The nacelles, the shore and an away team are nowhere aboard.
	struct FMap { const TCHAR* Where; EShipRoom Set; TArray<const TCHAR*> Names; };
	static const TArray<FMap> Table = {
		{ TEXT("Main bridge"), EShipRoom::Bridge, {} },
		{ TEXT("Sickbay"), EShipRoom::Sickbay, {} },
		{ TEXT("Main engineering"), EShipRoom::Engineering, {} },
		{ TEXT("Shuttle bay"), EShipRoom::ShuttleBay, {} },
		{ TEXT("Cargo bays"), EShipRoom::CargoBay, { TEXT("Cargo"), TEXT("General cargo") } },
		{ TEXT("Torpedo bay"), EShipRoom::TorpedoBay, {} },
		{ TEXT("Rec deck"), EShipRoom::RecDeck, { TEXT("Upper rec deck") } },
		{ TEXT("Officers' mess"), EShipRoom::Mess, { TEXT("Officers' dining mess") } },
		{ TEXT("Crew quarters"), EShipRoom::CrewQuarters, { TEXT("Enlisted quarters") } },
		{ TEXT("Officers' quarters"), EShipRoom::Count, { TEXT("Officers' quarters"), TEXT("Junior officers' quarters"), TEXT("Senior officers' quarters") } },
		{ TEXT("Computer core"), EShipRoom::Count, { TEXT("Computer core"), TEXT("Main computer memory bank") } },
		{ TEXT("Phaser control"), EShipRoom::Count, { TEXT("Phaser control") } },
		{ TEXT("Security and armoury"), EShipRoom::Count, { TEXT("Security control"), TEXT("Armoury"), TEXT("Brig cell"), TEXT("Security lounge") } },
		{ TEXT("Impulse engineering"), EShipRoom::Count, { TEXT("Impulse engineering"), TEXT("Engineering equipment") } },
		{ TEXT("Reactor"), EShipRoom::Count, { TEXT("Reactor"), TEXT("Fusion reactor"), TEXT("Intermix shaft") } },
		{ TEXT("Environmental control"), EShipRoom::Count, { TEXT("Environmental control") } },
		{ TEXT("Deflector"), EShipRoom::Count, { TEXT("Deflector"), TEXT("Engineering systems") } },
		{ TEXT("Sensor bay"), EShipRoom::Count, { TEXT("Lower sensor array"), TEXT("Sensor"), TEXT("Science sensor") } },
		{ TEXT("Shield generators"), EShipRoom::Count, { TEXT("Shield generator"), TEXT("Engineering equipment") } },
	};
	const FMap* M = nullptr;
	for (const FMap& T : Table) { if (Where == T.Where) { M = &T; break; } }
	TArray<int32> Candidates;
	if (M && M->Set != EShipRoom::Count) { const int32 S = I->IndexOf(M->Set); if (S != INDEX_NONE) { Candidates.Add(S); } }
	const TArray<const TCHAR*> Own = { *Where };
	const TArray<const TCHAR*>& Names = M ? M->Names : Own;
	for (int32 p = 0; p < I->NumPlaces(); ++p)
	{
		const FShipRoom* R = I->Place(p);
		if (!R || R->IsSignature() || R->PlanRoom == INDEX_NONE) { continue; }
		for (const TCHAR* N : Names) { if (R->Name.StartsWith(N)) { Candidates.Add(p); break; } }
	}
	if (Candidates.Num() == 0) { return INDEX_NONE; }
	const uint32 H = (uint32)Seed * 2654435761u;
	return Candidates[(int32)(H % (uint32)Candidates.Num())];
}

int32 UCrewWalkersComponent::StopOfPlace(int32 Place) const
{
	UShipInteriorComponent* I = Interior();
	const FShipRoom* R = I ? I->Place(Place) : nullptr;
	if (!R) { return INDEX_NONE; }
	if (R->Stop != INDEX_NONE) { return R->Stop; }
	// The three rooms off deck G's corridor share its door.
	if (R->IsSignature()) { const FShipRoom* C = I->Room(UShipInteriorComponent::LiftStop(R->Id)); return C ? C->Stop : INDEX_NONE; }
	return INDEX_NONE;
}

int32 UCrewWalkersComponent::DeckOfPlace(int32 Place) const
{
	UShipInteriorComponent* I = Interior();
	const FShipRoom* R = I ? I->Place(Place) : nullptr;
	if (!R) { return INDEX_NONE; }
	const FShipPlan& P = I->GetPlan();
	if (R->PlanRoom != INDEX_NONE && P.Rooms.IsValidIndex(R->PlanRoom)) { return P.Rooms[R->PlanRoom].Deck; }
	const int32 St = StopOfPlace(Place);
	return P.Stops.IsValidIndex(St) ? P.Stops[St].Deck : INDEX_NONE;
}

FVector UCrewWalkersComponent::LiftSpot(int32 Place) const
{
	// A set's spot by its lift door, 90 cm inside it; the bridge's spots are the pawn's to set once its set stands,
	// so until then (and for any set without them) its stop's car, which the interior lays at the room's door.
	UShipInteriorComponent* I = Interior();
	const FShipRoom* R = I ? I->Place(Place) : nullptr;
	if (!R) { return FVector::ZeroVector; }
	const FVector L = R->Lift.GetLocation();
	if (!L.IsNearlyZero()) { return L; }
	const int32 St = StopOfPlace(Place);
	return I->GetPlan().Stops.IsValidIndex(St) ? I->GetPlan().Stops[St].Car : R->Center;
}

FVector UCrewWalkersComponent::SpotIn(int32 Place, int32 Seed, double& OutYaw) const
{
	UShipInteriorComponent* I = Interior();
	const FShipRoom* R = I ? I->Place(Place) : nullptr;
	if (!R) { OutYaw = 0.0; return FVector::ZeroVector; }
	// The stream's first draws are near enough linear in its seed that neighbours would stand in a row: scramble.
	uint32 H = (uint32)Seed * 2654435761u ^ ((uint32)Place * 40503u); H ^= H >> 13; H *= 0x5bd1e995u; H ^= H >> 15;
	FRandomStream Rs((int32)H);
	if (R->IsSignature())
	{
		// The clear floor inside the door: a pace to three in, a little to either side. The sets' furniture stands
		// further in (the mess's table, the cabins off the crew quarters' passage), so the straight walk from the
		// door to the spot crosses nothing.
		const FVector L = LiftSpot(Place);
		FVector Fwd = R->Lift.GetRotation().GetForwardVector().GetSafeNormal2D();
		if (Fwd.IsNearlyZero()) { Fwd = FVector(1, 0, 0); }
		const FVector Side(-Fwd.Y, Fwd.X, 0.0);
		// Keep the centre of the doorway open. Use the clear aisles alongside the
		// table and outside the shuttle's wings, with people facing back into the room.
		const double Sign = (H & 1u) ? 1.0 : -1.0;
		double Along = 0.0, Across = 0.0;
		switch (R->Id)
		{
		case EShipRoom::Mess: Along = 135.0 + 125.0 * ((H >> 1) % 5); Across = 206.0; break;
		case EShipRoom::Engineering: Along = 120.0 + 115.0 * ((H >> 1) % 4); Across = 92.0; break;
		case EShipRoom::ShuttleBay: Along = 260.0 + 175.0 * ((H >> 1) % 5); Across = 405.0; break;
		case EShipRoom::Sickbay: Along = 90.0 + 96.0 * ((H >> 1) % 3); Across = 76.0; break;
		default: break;
		}
		if (Across > 0.0)
		{
			OutYaw = Fwd.Rotation().Yaw - Sign * Rs.FRandRange(56.0, 105.0);
			return L + Fwd * Along + Side * (Sign * Across);
		}
		FVector P = L + Fwd * (60.0 + 200.0 * Rs.FRand()) + Side * Rs.FRandRange(-100.0, 100.0);
		P.Z = L.Z;
		OutYaw = FMath::RadiansToDegrees(FMath::Atan2(Fwd.Y, Fwd.X));
		return P;
	}
	// A generated room: anywhere in the middle of its box, facing into the room (its +X runs from the door in).
	const FVector Local(Rs.FRandRange(-0.55, 0.55) * R->Half.X, Rs.FRandRange(-0.6, 0.6) * R->Half.Y, -R->Half.Z);
	const FQuat Q(FVector::UpVector, R->Yaw);
	OutYaw = FMath::RadiansToDegrees(R->Yaw);
	return R->Center + Q.RotateVector(Local);
}

FVector UCrewWalkersComponent::CorridorPoint(const FShipRoom& C, const FVector& P) const
{
	// The nearest point of deck G's corridor's centre lines to P: the athwartships leg (the place's own box) and
	// the forward leg (its first further box).
	const double Z = C.Lift.GetLocation().Z;
	FVector A(C.Center.X, FMath::Clamp(P.Y, C.Center.Y - C.Half.Y, C.Center.Y + C.Half.Y), Z);
	if (C.Legs.Num() == 0) { return A; }
	const FBox& L = C.Legs[0];
	const FVector B(FMath::Clamp(P.X, L.Min.X, L.Max.X), (L.Min.Y + L.Max.Y) * 0.5, Z);
	return FVector::DistSquared2D(A, P) <= FVector::DistSquared2D(B, P) ? A : B;
}

void UCrewWalkersComponent::AlongCorridor(const FShipRoom& C, const FVector& From, const FVector& To, TArray<FVector>& Out) const
{
	// From one point on the corridor's centre lines to another: round the corner when they lie on different legs.
	if (C.Legs.Num())
	{
		const double LegY = (C.Legs[0].Min.Y + C.Legs[0].Max.Y) * 0.5;
		auto OnForwardLeg = [&](const FVector& P) { return FMath::Abs(P.Y - LegY) < 60.0 && P.X > C.Center.X + 60.0; };
		if (OnForwardLeg(From) != OnForwardLeg(To)) { Out.Add(FVector(C.Center.X, LegY, C.Lift.GetLocation().Z)); }
	}
	Out.Add(To);
}

bool UCrewWalkersComponent::ViaCorridor(int32 Place) const
{
	UShipInteriorComponent* I = Interior();
	const FShipRoom* R = I ? I->Place(Place) : nullptr;
	return R && R->IsSignature() && (R->Id == EShipRoom::Corridor || UShipInteriorComponent::LiftStop(R->Id) == EShipRoom::Corridor);
}

bool UCrewWalkersComponent::OnPassageDeck(int32 Place) const
{
	UShipInteriorComponent* I = Interior();
	const FShipRoom* R = I ? I->Place(Place) : nullptr;
	return R && !R->IsSignature() && R->PlanRoom != INDEX_NONE && Router && !Router->DeckHasStop(DeckOfPlace(Place));
}

void UCrewWalkersComponent::SetToCorridor(int32 Place, const FVector& From, TArray<FVector>& Out) const
{
	// Out of a room off deck G's corridor: spot → the doorway (the spot stands 90 cm inside it) → the corridor's
	// centre line. The corridor itself: to its centre line where it stands.
	UShipInteriorComponent* I = Interior();
	const FShipRoom* R = I ? I->Place(Place) : nullptr;
	if (!R) { return; }
	Out.Add(From);
	if (R->Id == EShipRoom::Corridor)
	{
		const FVector P = CorridorPoint(*R, From);
		if (FVector::DistSquared2D(P, From) > FMath::Square(30.0)) { Out.Add(P); }
		return;
	}
	const FVector L = LiftSpot(Place);
	const FVector In = R->Lift.GetRotation().GetForwardVector().GetSafeNormal2D();
	const FVector Door = L - In * 90.0;
	Out.Add(L); Out.Add(Door);
	if (const FShipRoom* C = I->Room(EShipRoom::Corridor)) { Out.Add(CorridorPoint(*C, Door)); }
}

void UCrewWalkersComponent::SetExit(int32 Place, const FVector& From, TArray<FVector>& Out) const
{
	// Out of a set to the lift door it rides from: its own (a pace inside the door), or deck G's corridor's for
	// the rooms off that corridor: through the doorway onto the centre line, along the leg and round its corner.
	UShipInteriorComponent* I = Interior();
	const FShipRoom* R = I ? I->Place(Place) : nullptr;
	if (!R) { return; }
	if (ViaCorridor(Place))
	{
		SetToCorridor(Place, From, Out);
		if (const FShipRoom* C = I->Room(EShipRoom::Corridor)) { AlongCorridor(*C, Out.Last(), C->Lift.GetLocation(), Out); }
		return;
	}
	Out.Add(From);
	const FVector Lift = LiftSpot(Place);
	if (R->Id == EShipRoom::Mess || R->Id == EShipRoom::ShuttleBay)
	{
		Out.Add(FVector(Lift.X, From.Y, Lift.Z));
	}
	Out.Add(Lift);
}

bool UCrewWalkersComponent::PassageToCorridor(int32 Place, const FVector& From, TArray<FVector>& Out) const
{
	// From a room off deck G's generated passage along it to its open end, where the authored corridor begins.
	UShipInteriorComponent* I = Interior();
	const FShipRoom* R = I ? I->Place(Place) : nullptr;
	if (!R || !Router || !OnPassageDeck(Place)) { return false; }
	const FShipPlan& P = I->GetPlan();
	const FPlanRoom& Pr = P.Rooms[R->PlanRoom];
	const FPlanStretch& S = P.Stretches[Pr.Stretch];
	if (S.Bays.Num() == 0 || S.bEnd0) { return false; }
	TArray<FVector> Along;
	if (!Router->Walk(Router->NodeOf(Pr.Stretch, Pr.Bay), Router->NodeOf(Pr.Stretch, 0), Along)) { return false; }
	Out.Add(From); Out.Add(Pr.Door); Out.Append(Along); Out.Add(S.Bays[0].P0);
	return true;
}

bool UCrewWalkersComponent::CorridorToPassage(int32 Place, const FVector& To, TArray<FVector>& Out) const
{
	TArray<FVector> Back;
	if (!PassageToCorridor(Place, To, Back)) { return false; }
	for (int32 i = Back.Num() - 1; i >= 0; --i) { Out.Add(Back[i]); }
	return true;
}

void UCrewWalkersComponent::SetEntry(int32 Place, const FVector& To, TArray<FVector>& Out) const
{
	TArray<FVector> Back;
	SetExit(Place, To, Back);
	for (int32 i = Back.Num() - 1; i >= 0; --i) { Out.Add(Back[i]); }
}

bool UCrewWalkersComponent::PlanRoute(FCrewWalker& W, int32 ToPlace)
{
	UShipInteriorComponent* I = Interior();
	if (!I || !Router) { return false; }
	const FShipPlan& P = I->GetPlan();
	const FShipRoom* A = I->Place(W.Place);
	const FShipRoom* B = I->Place(ToPlace);
	W.bMoving = false; W.bInLift = false; W.Route.Legs.Reset(); W.Leg = 0; W.Point = 0; W.LegTime = 0.0;
	W.Pace = 0.f;
	W.LaneShift = FVector::ZeroVector;
	W.BridgeRoute = A && B && (A->Id == EShipRoom::Bridge || B->Id == EShipRoom::Bridge);
	if (!B)
	{
		W.Place = INDEX_NONE;
		W.Target = INDEX_NONE;
		W.bOffstage = true;
		return false;
	}
	double SpotYaw = 0.0;
	const FVector Spot = SpotIn(ToPlace, W.Member, SpotYaw);
	W.bOffstage = false;
	auto Arrive = [&]() { W.Place = ToPlace; W.Target = ToPlace; W.Pos = Spot; W.Spot = Spot; W.Yaw = SpotYaw; W.SpotYaw = SpotYaw; };
	if (!A || W.Place == ToPlace) { Arrive(); return true; }   // from nowhere, or a new spot in the same room
	++Planned;
	auto Fail = [&]() { ++Fallbacks; Arrive(); return false; };
	// Deck G's generated passage has no lift: its rooms reach the authored corridor's door on foot, and the sets
	// off that corridor on foot the same way, through the corridor.
	const FShipRoom* Corr = I->Room(EShipRoom::Corridor);
	const bool bAOnG = OnPassageDeck(W.Place), bBOnG = OnPassageDeck(ToPlace);
	if (Corr && ((bAOnG && ViaCorridor(ToPlace)) || (ViaCorridor(W.Place) && bBOnG)))
	{
		TArray<FVector> Pts;
		if (bAOnG)
		{
			if (!PassageToCorridor(W.Place, W.Pos, Pts)) { return Fail(); }
			TArray<FVector> In; SetToCorridor(ToPlace, Spot, In);   // spot → door → the corridor's centre line
			AlongCorridor(*Corr, Pts.Last(), In.Last(), Pts);
			for (int32 i = In.Num() - 2; i >= 0; --i) { Pts.Add(In[i]); }
		}
		else
		{
			SetToCorridor(W.Place, W.Pos, Pts);
			TArray<FVector> OutP;
			if (!CorridorToPassage(ToPlace, Spot, OutP)) { return Fail(); }
			AlongCorridor(*Corr, Pts.Last(), OutP[0], Pts);
			for (int32 i = 1; i < OutP.Num(); ++i) { Pts.Add(OutP[i]); }
		}
		FPlanRouteLeg L; L.Points = Pts; W.Route.Legs.Add(L);
		W.Target = ToPlace; W.Spot = Spot; W.SpotYaw = SpotYaw; W.Leg = 0; W.Point = 1; W.bMoving = true;
		return true;
	}
	// The ends: a set rides from its own door; a plan room is left and entered by its doorway; a room off deck
	// G's passage rides from the corridor's door, reached along the passage.
	const bool bAByCorr = bAOnG && !bBOnG && Corr, bBByCorr = bBOnG && !bAOnG && Corr;
	const int32 FromStop = A->IsSignature() ? StopOfPlace(W.Place) : bAByCorr ? Corr->Stop : INDEX_NONE;
	const int32 ToStop = B->IsSignature() ? StopOfPlace(ToPlace) : bBByCorr ? Corr->Stop : INDEX_NONE;
	const int32 FromDeck = DeckOfPlace(W.Place), ToDeck = DeckOfPlace(ToPlace);
	if (FromDeck == INDEX_NONE || ToDeck == INDEX_NONE || (A->IsSignature() && FromStop == INDEX_NONE) || (B->IsSignature() && ToStop == INDEX_NONE)) { return Fail(); }
	TArray<FVector> Pre, Post;
	FVector From, To;
	if (A->IsSignature()) { SetExit(W.Place, W.Pos, Pre); From = Pre.Last(); }
	else if (bAByCorr) { if (!PassageToCorridor(W.Place, W.Pos, Pre)) { return Fail(); } AlongCorridor(*Corr, Pre.Last(), Corr->Lift.GetLocation(), Pre); From = Pre.Last(); }
	else { From = P.Rooms.IsValidIndex(A->PlanRoom) ? P.Rooms[A->PlanRoom].Door : W.Pos; Pre = { W.Pos, From }; }
	if (B->IsSignature()) { SetEntry(ToPlace, Spot, Post); To = Post[0]; }
	else if (bBByCorr)
	{
		TArray<FVector> OutP;
		if (!CorridorToPassage(ToPlace, Spot, OutP)) { return Fail(); }
		Post.Add(Corr->Lift.GetLocation()); AlongCorridor(*Corr, Post.Last(), OutP[0], Post);
		for (int32 i = 1; i < OutP.Num(); ++i) { Post.Add(OutP[i]); }
		To = Post[0];
	}
	else { To = P.Rooms.IsValidIndex(B->PlanRoom) ? P.Rooms[B->PlanRoom].Door : Spot; Post = { To, Spot }; }
	FPlanRoute R;
	if (!Router->Route(FromDeck, From, FromStop, ToDeck, To, ToStop, R) || R.Legs.Num() == 0) { return Fail(); }
	// The way through the rooms at either end joins the first and last legs on foot (or stands as legs of its
	// own when the route begins or ends in a lift: a set's door).
	if (R.Legs[0].bLift) { FPlanRouteLeg L; L.Points = Pre; R.Legs.Insert(L, 0); }
	else { Pre.Pop(EAllowShrinking::No); R.Legs[0].Points.Insert(Pre, 0); }
	if (R.Legs.Last().bLift) { FPlanRouteLeg L; L.Points = Post; R.Legs.Add(L); }
	else { Post.RemoveAt(0); R.Legs.Last().Points.Append(Post); }
	// The bridge operator handles the walk between station and car. Keep the actual lift leg.
	if (A->Id == EShipRoom::Bridge && R.Legs.Num() > 1 && R.Legs[1].bLift)
		R.Legs.RemoveAt(0);
	if (B->Id == EShipRoom::Bridge && R.Legs.Num() > 1 && R.Legs[R.Legs.Num() - 2].bLift)
		R.Legs.Pop();
	W.bInLift = R.Legs[0].bLift;
	W.Route = MoveTemp(R);
	W.Target = ToPlace;
	W.Spot = Spot;
	W.SpotYaw = SpotYaw;
	W.Leg = 0;
	W.Point = 1;
	W.bMoving = true;
	return true;
}

void UCrewWalkersComponent::Advance(FCrewWalker& W, float Dt)
{
	if (!W.bMoving || !W.Route.Legs.IsValidIndex(W.Leg)) { W.bMoving = false; return; }
	auto Arrived = [&]() { W.bMoving = false; W.bInLift = false; W.Place = W.Target; W.Pos = W.Spot; W.Yaw = W.SpotYaw; W.Route.Legs.Reset(); };
	auto NextLeg = [&]()
	{
		++W.Leg; W.Point = 1; W.LegTime = 0.0;
		if (!W.Route.Legs.IsValidIndex(W.Leg)) { Arrived(); return; }
		const FPlanRouteLeg& N = W.Route.Legs[W.Leg];
		if (!N.bLift && N.Points.Num())
		{
			W.Pos = N.Points[0];
			if (W.BridgeRoute && N.Points.Num() > 1)
			{
				W.Yaw = (N.Points[1] - W.Pos).Rotation().Yaw;
				W.Pace = 0.f;
			}
		}
	};
	const FPlanRouteLeg& L = W.Route.Legs[W.Leg];
	if (L.bLift)
	{
		W.bInLift = true;
		W.LegTime += Dt;
		if (W.LegTime >= L.Seconds) { W.bInLift = false; NextLeg(); }
		return;
	}
	// Scale the locomotion blend to the actual pace on watch routes.
	W.Pace = W.BridgeRoute ? FMath::FInterpConstantTo(W.Pace, FMath::Min(WalkSpeedCm, 138.f), Dt, 340.f) : WalkSpeedCm;
	double Step = W.Pace * Dt;
	while (Step > 0.0 && W.Point < L.Points.Num())
	{
		const FVector T = L.Points[W.Point];
		const FVector D = T - W.Pos;
		const double Dist = D.Size();
		if (Dist <= Step) { W.Pos = T; Step -= Dist; ++W.Point; }
		else
		{
			W.Pos += D / Dist * Step;
			if (Dist > 1.0)
			{
				const double Aim = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
				W.Yaw =
					W.BridgeRoute ? W.Yaw + FMath::Clamp(FMath::FindDeltaAngleDegrees(W.Yaw, Aim), -260. * Dt, 260. * Dt) : Aim;
			}
			Step = 0.0;
		}
	}
	if (W.Point >= L.Points.Num()) { NextLeg(); }
}

void UCrewWalkersComponent::Sync(bool bAll)
{
	UCrewRosterSubsystem* R = Roster();
	if (!R) { return; }
	const TArray<FCrewMember>& Roster = R->GetRoster();
	bool bRecheckFits = false;
	TBitArray<> Seen(false, Walkers.Num());
	for (const FCrewMember& M : Roster)
	{
		int32* Idx = ByMember.Find(M.Id);
		if (!Idx)
		{
			FCrewWalker W; W.Member = M.Id;
			// A face of their own: the skin by a hash of who they are, the hair likewise.
			FRandomStream Rs(M.Id * 48271 + 7);
			const float T = Rs.FRand();
			W.Skin = FMath::Lerp(FLinearColor(0.86f, 0.68f, 0.56f), FLinearColor(0.32f, 0.2f, 0.14f), T * T);
			W.Hair = Rs.FRand() < 0.2f ? FLinearColor(0.55f, 0.5f, 0.42f) : FLinearColor(0.09f, 0.06f, 0.045f);
			Idx = &ByMember.Add(M.Id, Walkers.Add(W));
			Seen.Add(false);
		}
		Seen[*Idx] = true;
		FCrewWalker& W = Walkers[*Idx];
		// Refit pooled figures after promotion, reassignment, aging or a fresh complement.
		const uint32 Key = HashCombineFast(HashCombineFast(GetTypeHash(M.Species), GetTypeHash(M.Pronoun)),
			HashCombineFast(GetTypeHash(M.Age), (uint32(M.Department) << 8) | uint32(M.Rank)));
		if (W.Appearance != Key) { Release(W); W.Appearance = Key; bRecheckFits = true; }
		if (W.Where != M.Where) { W.Where = M.Where; W.bReplan = true; }
	}
	if (bFigures && bRecheckFits) { PrimeWardrobe(*R); }
	// Those gone from the roster (dead, transferred) leave the ship.
	for (int32 i = 0; i < Walkers.Num(); ++i) { if (!Seen[i] && !Walkers[i].bOffstage) { Release(Walkers[i]); Walkers[i].bOffstage = true; Walkers[i].bMoving = false; Walkers[i].Place = INDEX_NONE; } }
	// New places: four dozen routes a sync (a watch change moves a third of the ship in seconds), all when settling.
	int32 Budget = bAll ? INT32_MAX : 48;
	for (FCrewWalker& W : Walkers)
	{
		if (!W.bReplan || Budget <= 0) { continue; }
		// A walker on its way finishes the route first (a route from mid-passage would start at the old room's
		// door, through whatever lies between); the new place waits for the next sync after arrival.
		if (W.bMoving && !bAll) { continue; }
		W.bReplan = false; --Budget;
		const int32 P = PlaceFor(W.Where, W.Member);
		if (P == INDEX_NONE) { Release(W); W.bOffstage = true; W.bMoving = false; W.bInLift = false; W.Place = INDEX_NONE; W.Target = INDEX_NONE; continue; }
		if (!bAll && ((W.bMoving && P == W.Target) || (!W.bMoving && P == W.Place))) { continue; }
		if (bAll || W.Place == INDEX_NONE) { W.Place = INDEX_NONE; PlanRoute(W, P); }   // settle: straight there
		else { PlanRoute(W, P); }
	}
	if (Planned > 0) { UE_LOG(LogTemp, Log, TEXT("Crew walkers: %d routes planned, %d fell back to arriving at once"), Planned, Fallbacks); Planned = Fallbacks = 0; }
	if (bAll)
	{
		int32 Off = 0; TMap<FString, int32> Nowhere;
		for (const FCrewWalker& W : Walkers) { if (W.bOffstage) { ++Off; ++Nowhere.FindOrAdd(W.Where); } }
		FString Where; for (const TPair<FString, int32>& N : Nowhere) { Where += FString::Printf(TEXT(" %s %d;"), *N.Key, N.Value); }
		UE_LOG(LogTemp, Log, TEXT("Crew walkers: %d settled, %d off the plan:%s"), Walkers.Num() - Off, Off, *Where);
	}
}

bool UCrewWalkersComponent::Rendered(const FCrewWalker& W) const
{
	if (W.bOffstage || W.bInLift) { return false; }
	if (auto* Bridge = GetOwner()->FindComponentByClass<UBridgeInteriorComponent>(); Bridge && Bridge->OwnsCrew(W.Member))
		return false;
	// The bridge has its seated officers already: nobody is drawn standing in it.
	UShipInteriorComponent* I = Interior();
	if (!W.bMoving && I && W.Place == I->IndexOf(EShipRoom::Bridge)) { return false; }
	return true;
}

ACrewFigure* UCrewWalkersComponent::Acquire(FCrewWalker& W)
{
	if (W.Figure.IsValid()) { return W.Figure.Get(); }
	ACrewFigure* F = nullptr;
	for (ACrewFigure* C : Pool) { if (C && C->Member == INDEX_NONE) { F = C; break; } }
	if (!F)
	{
		if (Pool.Num() >= MaxFigures || !GetWorld()) { return nullptr; }
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		F = GetWorld()->SpawnActor<ACrewFigure>(ACrewFigure::StaticClass(), FTransform::Identity, SP);
		if (!F) { return nullptr; }
		Pool.Add(F);
	}
	const auto* People = Roster();
	const FCrewMember* Person = People ? People->Find(W.Member) : nullptr;
	UBlendSpace* Blend = LocomotionBlend.LoadSynchronous();
	if (!Person || !F->SetupOfficer(*Person, Blend))
	{
		F->Setup(FigureMesh.LoadSynchronous(), Blend, CrewMaterial.LoadSynchronous(), FigureBaseMap.LoadSynchronous(), FigureNormalMap.LoadSynchronous(), Jacket, W.Skin, W.Hair);
	}
	F->Member = W.Member;
	F->SetActorHiddenInGame(false);
	W.Figure = F;
	return F;
}

void UCrewWalkersComponent::Release(FCrewWalker& W)
{
	if (ACrewFigure* F = W.Figure.Get()) { F->Member = INDEX_NONE; F->SetActorHiddenInGame(true); }
	W.Figure = nullptr;
	W.LaneShift = FVector::ZeroVector;
}

void UCrewWalkersComponent::UpdateFigures()
{
	AStarshipPawn* S = Ship();
	APersonPawn* P = S ? S->GetActivePerson() : nullptr;
	const bool bAboard = bFigures && P && P->IsAboard();
	// The bay camera still sees the deck crew after control passes to the shuttle.
	UShipInteriorComponent* I = Interior();
	const AShuttlecraftPawn* Shuttle = S ? S->ActiveShuttle.Get() : nullptr;
	const FShipRoom* Bay = bFigures && !bAboard && I && Shuttle && Shuttle->IsPlayerControlled()
		&& Shuttle->GetCameraMode() == EStarshipCameraMode::Bay ? I->Room(EShipRoom::ShuttleBay) : nullptr;
	if (!bAboard && !Bay)
	{
		for (FCrewWalker& W : Walkers) { if (W.Figure.IsValid()) { Release(W); } }
		return;
	}
	const FVector Feet = Bay ? Bay->Use.GetLocation() : P->FeetInCraft();
	// The walkers that can be seen get the figures, nearest first: those on the move (in the passages), and those
	// standing in the player's own place or a room off it (seen through its doorway). Someone standing in a
	// cabin three walls away would spend a figure on nothing, and a watch change has dozens passing by.
	const int32 Here = Bay ? Bay->Index : P->GetPlace();
	const FShipRoom* HereRoom = I ? I->Place(Here) : nullptr;
	TArray<TPair<double, int32>> Near;
	// Reserve a single visible figure per standing position in roster order. The
	// simulation retains all assignments, including people waiting for a free slot.
	TArray<FVector> Standing;
	for (int32 i = 0; i < Walkers.Num(); ++i)
	{
		const FCrewWalker& W = Walkers[i];
		if (!Rendered(W) || FMath::Abs(W.Pos.Z - Feet.Z) > 150.0) { continue; }
		const bool bSeen = Bay ? (W.bMoving ? I->RoomAt(W.Pos) : W.Place) == Here
			: W.bMoving || W.Place == Here || (HereRoom && HereRoom->Neighbours.Contains(W.Place));
		if (!bSeen) { continue; }
		if (!W.bMoving && I)
		{
			const FShipRoom* InSet = I->Place(W.Place);
			if (InSet && InSet->IsSignature())
			{
				if (Standing.ContainsByPredicate([&](const FVector& V) { return FVector::DistSquared(V, W.Pos) < 80.0 * 80.0; })) { continue; }
				Standing.Add(W.Pos);
			}
		}
		const double D2 = FVector::DistSquared2D(W.Pos, Feet);
		if (D2 < FMath::Square((double)ShowRadiusCm)) { Near.Add(TPair<double, int32>(W.bMoving ? D2 : D2 + 1e9, i)); }
	}
	Near.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
	TBitArray<> Keep(false, Walkers.Num());
	for (int32 k = 0; k < Near.Num() && k < MaxFigures; ++k) { Keep[Near[k].Value] = true; }
	for (int32 i = 0; i < Walkers.Num(); ++i) { if (!Keep[i] && Walkers[i].Figure.IsValid()) { Release(Walkers[i]); } }
	const FTransform Craft = S->CraftFrame();
	for (int32 i = 0; i < Walkers.Num(); ++i)
	{
		if (!Keep[i]) { continue; }
		FCrewWalker& W = Walkers[i];
		if (ACrewFigure* F = Acquire(W))
		{
			// The planner describes a corridor by its centreline. Render two passing lanes
			// on generated stretches and ease back to centre at room thresholds.
			const FRotator Facing(0., W.Yaw, 0.);
			FVector Desired = FVector::ZeroVector;
			if (W.bMoving && I)
			{
				const int32 Segment = I->RoomAt(W.Pos);
				const FShipRoom* Passage = I->Place(Segment);
				if (Passage && Passage->Id == EShipRoom::Corridor)
				{
					// Leave the centre clear for the player in the authored Deck G passage.
					const FVector Right = Facing.RotateVector(FVector::YAxisVector);
					if (I->RoomAt(W.Pos + Right * 86.) == Segment)
						Desired = Right * 54.;
				}
				else if (Passage && Passage->Stretch >= 0 && Passage->PlanRoom < 0)
				{
					const FVector Right = Facing.RotateVector(FVector::YAxisVector);
					if (I->RoomAt(W.Pos + Right * 65.) == Segment)
						Desired = Right * 36.;
				}
			}
			W.LaneShift = FMath::VInterpConstantTo(W.LaneShift, Desired, GetWorld()->GetDeltaSeconds(), 105.f);
			F->Pose(FTransform(Facing, W.Pos + W.LaneShift) * Craft, W.bMoving ? W.Pace : 0.f);
		}
	}
}

FString UCrewWalkersComponent::Describe(const FVector& Feet, int32 MaxLines) const
{
	UCrewRosterSubsystem* R = Roster();
	UShipInteriorComponent* I = Interior();
	TArray<TPair<double, int32>> Near;
	for (int32 i = 0; i < Walkers.Num(); ++i) { if (!Walkers[i].bOffstage) { Near.Add(TPair<double, int32>(FVector::Dist(Walkers[i].Pos, Feet), i)); } }
	Near.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
	FString Out;
	for (int32 k = 0; k < Near.Num() && k < MaxLines; ++k)
	{
		const FCrewWalker& W = Walkers[Near[k].Value];
		const FCrewMember* M = R ? R->Find(W.Member) : nullptr;
		Out += FString::Printf(TEXT("\n   %3d %-24s %5.0f m %s %s%s -> %s (%s)"), W.Member, M ? *M->FullName() : TEXT("?"), Near[k].Key / 100.0, W.Figure.IsValid() ? TEXT("*") : TEXT(" "),
			W.bInLift ? TEXT("in a lift ") : W.bMoving ? TEXT("walking ") : TEXT(""), I ? *I->NameOf(W.Place) : TEXT("?"), W.bMoving && I ? *I->NameOf(W.Target) : TEXT("-"), *W.Where);
	}
	return Out;
}

FString UCrewWalkersComponent::DescribeRoute(int32 Member) const
{
	const int32* Idx = ByMember.Find(Member);
	if (!Idx) { return TEXT("no such walker"); }
	const FCrewWalker& W = Walkers[*Idx];
	UShipInteriorComponent* I = Interior();
	FString Out = FString::Printf(TEXT("%s: at (%.0f, %.0f, %.0f) in %s, for %s; %s"), *W.Where, W.Pos.X, W.Pos.Y, W.Pos.Z, I ? *I->NameOf(W.Place) : TEXT("?"), I ? *I->NameOf(W.Target) : TEXT("?"), W.bOffstage ? TEXT("off the plan") : W.bInLift ? TEXT("in a lift") : W.bMoving ? TEXT("walking") : TEXT("standing"));
	for (int32 l = 0; l < W.Route.Legs.Num(); ++l)
	{
		const FPlanRouteLeg& L = W.Route.Legs[l];
		if (L.bLift) { Out += FString::Printf(TEXT("\n   leg %d: lift stop %d -> %d, %.1f s"), l, L.FromStop, L.ToStop, L.Seconds); }
		else
		{
			double D = 0.0; for (int32 i = 1; i < L.Points.Num(); ++i) { D += FVector::Dist2D(L.Points[i - 1], L.Points[i]); }
			Out += FString::Printf(TEXT("\n   leg %d: %d points, %.0f m on foot%s"), l, L.Points.Num(), D / 100.0, l == W.Leg ? *FString::Printf(TEXT(" (at point %d)"), W.Point) : TEXT(""));
		}
	}
	return Out;
}
