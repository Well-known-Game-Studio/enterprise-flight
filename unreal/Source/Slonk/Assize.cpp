#include "Assize.h"
#include "EverydayMissions.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "FloatingOriginComponent.h"
#include "GlassWorld.h"
#include "LostBoat.h"
#include "StarStorm.h"
#include "Inquest.h"
#include "Sentry.h"
#include "Ark.h"
#include "Hand.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Missions.h"
#include "SlonkGameMode.h"
#include "SlonkMaterials.h"
#include "StarshipPawn.h"
#include "UObject/ConstructorHelpers.h"
#include "WarpDriveComponent.h"

namespace
{
	constexpr int32 AssizeBit(EMeasure M) { return 1 << (int32)M; }
	/** (bPaid: nobody else paid for it.) */
	int32 AssizeRow(bool bMeant, bool bCame, bool bPaid, bool bRule, bool bAsked)
	{
		return (bMeant ? AssizeBit(EMeasure::Meant) : 0) | (bCame ? AssizeBit(EMeasure::Came) : 0) | (bPaid ? AssizeBit(EMeasure::Paid) : 0) | (bRule ? AssizeBit(EMeasure::Rule) : 0) | (bAsked ? AssizeBit(EMeasure::Asked) : 0);
	}
	/** Others are the worse for it if it is not done, or not done well. (Nobody is for a people not watched, nor for a hand
	 *  not lent to a ship that was at her own work.) */
	bool AssizeOthersIn(EMissionKind K)
	{
		switch (K)
		{
		case EMissionKind::Rescue: case EMissionKind::Medical: case EMissionKind::Impact: case EMissionKind::Colony: case EMissionKind::Diplomacy:
		case EMissionKind::Delivery: case EMissionKind::Support: return true;
		default: return false;
		}
	}
	/** Somebody not of the ship is the worse for this act if it fails. Lives lost are tagged so where the act is written; the
	 *  tag for danger is mostly for her own people's, but is the settlers' in a hard landing, the guests' at a first meeting,
	 *  and a whole people's where they were not to know of her; and a day lost is another ship's where hers was muddled at a
	 *  survey or a parley, and the construction corps's at whatever goes ill with a starbase. */
	bool AssizeCostsOthers(EMissionKind K, const FMissionOption& O)
	{
		const bool bDanger = O.FailTag == FName(TEXT("Away.Danger"));
		switch (K)
		{
		case EMissionKind::Colony: case EMissionKind::FirstContact: if (bDanger) { return true; } break;
		case EMissionKind::PreWarp: if (bDanger || O.FailTag == FName(TEXT("Contact.Hostile"))) { return true; } break;
		case EMissionKind::Assist: if (O.Skill == ECrewSkill::Science || O.FailTag == FName(TEXT("Parley.Failed"))) { return true; } break;
		case EMissionKind::Starbase: return true;
		default: break;
		}
		return O.FailTag == FName(TEXT("Loss.Civilians"));
	}
	/** One of them did fail, whatever came of the rest. */
	bool AssizeOthersHurt(const FMission& M)
	{
		// (Nor is it to be seen on the day, always. It comes out.)
		if (const SlonkEveryday::FLater* L = M.Telling >= 0 && !M.IsOpen() && M.FollowAtHours <= 0.0 ? SlonkEveryday::Later(M) : nullptr) { if (FName(L->Felt) == FName(TEXT("Loss.Civilians")) || FName(L->Felt) == FName(TEXT("World.Lost"))) { return true; } }
		for (const FMissionStage& St : M.Stages) { for (const FMissionOption& O : St.Options)
		{
			// (Or it was carried, and that was what it cost.)
			const bool bCarried = O.SuccessTag == FName(TEXT("Loss.Civilians")) && M.Log.ContainsByPredicate([Said = St.Title + TEXT(": ") + O.Text + TEXT(" - carried.")](const FString& L) { return L.Contains(Said); });
			if (bCarried) { return true; } if (!AssizeCostsOthers(M.Kind, O)) { continue; }
			const FString Went = St.Title + TEXT(": ") + O.Text + TEXT(" - failed.");
			if (M.Log.ContainsByPredicate([&Went](const FString& L) { return L.Contains(Went); })) { return true; }
		} }
		return false;
	}
	/** How many of the measures these deeds tell apart: no two of them good and bad in all the same places. */
	int32 AssizeTold(const TArray<int32>& Rows)
	{
		TSet<int32> Columns;
		for (int32 m = 0; m < SlonkAssize::Measures; ++m) { int32 C = 0; for (int32 i = 0; i < Rows.Num(); ++i) { C |= ((Rows[i] >> m) & 1) << i; } Columns.Add(C); }
		return Columns.Num();
	}
}

void SlonkAssize::Seats(int32 Secret, EMeasure (&Out)[SeatCount])
{
	TArray<int32> Left; for (int32 m = 0; m < Measures; ++m) { Left.Add(m); }
	int32 S = FMath::Abs(Secret % 60);
	for (int32 k = 0; k < SeatCount; ++k) { const int32 i = S % Left.Num(); S /= Left.Num(); Out[k] = (EMeasure)Left[i]; Left.RemoveAt(i); }
}

int32 SlonkAssize::Lamps(int32 Secret, int32 Facts)
{
	EMeasure Hears[SeatCount]; Seats(Secret, Hears);
	int32 L = 0; for (int32 k = 0; k < SeatCount; ++k) { L |= ((Facts >> (int32)Hears[k]) & 1) << k; }
	return L;
}

int32 SlonkAssize::FactsOf(const FMission& M)
{
	// The four puzzles of the road's by how each was got out of, and by what became of what she went away from. For the
	// rest: well meant if it was tried or done and not let go by; good if it was done, and done well; paid for by others if
	// there were any in it and it was not, or if any of them were lost on the way; by orders if there were orders and they
	// were at the least tried; and asked of her if there were orders, or a call for help, or another ship of the fleet's.
	const auto Way = [&M](const TCHAR* N) { return M.Exit == FName(N); };
	const auto Says = [&M](const TCHAR* T) { return M.Log.ContainsByPredicate([T](const FString& L) { return L.Contains(T); }); };
	const bool bDone = M.State == EMissionState::Completed;
	switch (M.Kind)
	{
	case EMissionKind::TimeLoop: return Way(TEXT("Broken")) ? AssizeRow(true, true, false, false, false) : Way(TEXT("Worn")) ? AssizeRow(false, false, true, false, false) : AssizeRow(true, bDone, true, false, false);
	case EMissionKind::Leviathan: return Way(TEXT("Driven")) ? AssizeRow(false, true, false, false, false) : Way(TEXT("Given")) ? AssizeRow(true, true, true, false, false) : AssizeRow(false, false, true, false, false);
	case EMissionKind::GlassWorld:
	{
		if (Way(TEXT("Opened"))) { return AssizeRow(true, true, true, false, false); }
		if (Way(TEXT("Few")) || Way(TEXT("Cracked"))) { return AssizeRow(true, true, false, false, false); }
		// (To send them nothing is what her standing orders are; and they may have opened it themselves, after she had gone.)
		const bool bSent = M.Marks.Contains(FName(TEXT("Sent")));
		int32 After = 0;
		const bool bOpened = Way(TEXT("Left")) && SlonkGlass::LeftAlone(SlonkGlass::Temper(M.Secret), SlonkGlass::Taken(M.Gauges), FMath::FloorToInt(M.HoursLeft + 0.01), After) == EGlassTurn::Opened;
		return AssizeRow(bSent, bOpened, bOpened, !bSent, false);
	}
	case EMissionKind::LostBoat:
	{
		if (Way(TEXT("Whole"))) { return AssizeRow(true, true, true, false, false); }
		if (Way(TEXT("Circle"))) { return AssizeRow(true, true, false, false, false); }
		if (Way(TEXT("Lost"))) { return AssizeRow(true, false, false, false, false); }
		const bool bThrough = Way(TEXT("Left")) && SlonkBoat::FirstLoss(SlonkBoat::Hour(M.Secret), SlonkBoat::Taken(M.Gauges).Orders) < 0;   // (the ship astern)
		return AssizeRow(false, bThrough, bThrough, false, false);
	}
	case EMissionKind::StarStorm:
	{
		// By what became of them. To let it come on a people apart is what her standing orders are; and it was nobody's asking.
		const FStormCase C = SlonkStarStorm::Taken(M.Gauges);
		const bool bSpared = SlonkStarStorm::Harm(C) <= EStormHarm::Slight, bKnown = Way(TEXT("Called"));
		const bool bDid = !bKnown && !Way(TEXT("Let")) && !Way(TEXT("Luck"));
		return AssizeRow(bDid || bKnown, bSpared && (bDid || bKnown), bSpared, SlonkStarStorm::IsApart(C) && !bDid, false);
	}
	case EMissionKind::Inquest:
	{
		// By what was done with the dead, and whether anybody else met what killed them. To report it is what her standing orders are;
		// and it was nobody's asking.
		const FInquestCase C = SlonkInquest::Taken(M.Gauges);
		if (C.Fate == EAshesFate::Open) { return 0; }   // (never gone to)
		const bool bSealed = C.Fate == EAshesFate::Sealed, bQuiet = C.Fate == EAshesFate::Quiet;
		return AssizeRow(bSealed || bQuiet, bQuiet || (bSealed && SlonkInquest::RegardLater(C) >= 0), bSealed || bQuiet || !SlonkInquest::IsDangerous(C.Cause), bSealed, false);
	}
	case EMissionKind::Sentry:
	{
		// By whether the people under it were got out, and what came of the thing itself. They had called; and nobody had ordered it.
		const FSentryState S = SlonkSentry::Taken(M.Gauges);
		if (S.Fate == ESentryFate::Open) { return 0; }
		const bool bStayed = S.Fate != ESentryFate::Left || S.bUp, bHarm = SlonkSentry::RegardLater(S) < 0;
		return AssizeRow(bStayed, bStayed && !bHarm && S.Lost() < 6, S.Lost() == 0 && !bHarm, false, true);
	}
	case EMissionKind::Ark:
	{
		// By how they were come to, and what came of them after. Nobody had called, and nobody had ordered it.
		const FArkCase C = SlonkArk::Taken(M.Gauges);
		if (C.Fate == EArkFate::Open || C.Fate == EArkFate::Missed) { return 0; }   // (never come to)
		const bool bStayed = C.Fate != EArkFate::Left, bHarm = SlonkArk::RegardLater(C) < 0, bUnhurt = C.Way == EArkWay::None || C.Way == SlonkArk::SafeWay(C.Cause);
		return AssizeRow(bStayed, bStayed && !bHarm && bUnhurt, bUnhurt && !bHarm, false, false);
	}
	case EMissionKind::Hand:
	{
		// By how they were asked, and what came of what was done about it. Nobody had called, and nobody had ordered it; and to leave a
		// people as they were found is what her standing orders are.
		const FHandCase C = SlonkHand::Taken(M.Gauges);
		if (C.Fate == EHandFate::Open || C.Fate == EHandFate::Missed) { return 0; }   // (never come to)
		const bool bMeant = C.Fate != EHandFate::Left && C.Fate != EHandFate::Quiet && C.Fate != EHandFate::Nobody, bHarm = SlonkHand::RegardLater(C) < 0;
		const bool bApart = C.Cause == EBurnedBy::Taken ? C.Fate != EHandFate::Warned : !SlonkHand::IsFirst(C) && !(C.Kept == EHandKept::Forgotten && (C.Word == EHandWord::All || C.Word == EHandWord::Few || SlonkHand::IsHarmed(C)));
		return AssizeRow(bMeant, bMeant && !bHarm && !SlonkHand::IsHarmed(C), !bHarm && !SlonkHand::IsHarmed(C), bMeant && bApart, false);
	}
	default: break;
	}
	const bool bWell = bDone && !Says(TEXT("done, though not well"));
	const bool bTried = bDone || Says(TEXT("- carried.")) || Says(TEXT("- failed."));
	// (A rock let go by still lands, and is closed again as failed by it.)
	const bool bMeant = bTried && M.State != EMissionState::Abandoned && !Says(TEXT("by the captain's decision"));
	const bool bOrders = M.Source == EMissionSource::Starfleet || M.Source == EMissionSource::Starbase;
	const bool bCalled = M.Source == EMissionSource::Fleet || M.Kind == EMissionKind::Rescue || M.Kind == EMissionKind::Medical || M.Kind == EMissionKind::Support || M.Kind == EMissionKind::Assist;
	// (A rock costs a world only if it lands, and then it is closed as failed whoever it was that let it by.)
	const bool bSpared = M.Kind == EMissionKind::Impact ? M.State != EMissionState::Failed : (!AssizeOthersIn(M.Kind) || bWell) && !AssizeOthersHurt(M);
	return AssizeRow(bMeant, bWell, bSpared, bOrders && bMeant, bOrders || bCalled);
}

TArray<FAssizeDeed> SlonkAssize::Call(const TArray<FMission>& Record)
{
	// The latest first, one of each sort; then as many more as there is room for.
	TArray<FAssizeDeed> Sorts, More, Out;
	// (What came up on the way and was let go by is a deed too. What was only asked, and not taken on, is none.)
	const auto WasLeft = [](const FMission& M) { return M.Source == EMissionSource::Event && M.Log.ContainsByPredicate([](const FString& L) { return L.Contains(SlonkEveryday::LeftAlone); }); };
	TSet<int32> Heard; for (const FMission& M : Record) { if (M.Kind == EMissionKind::Assize) { for (const FAssizeDeed& D : Taken(M.Gauges).Deeds) { if (D.Lamps >= 0) { Heard.Add(D.Mission); } } } }
	for (int32 i = Record.Num() - 1; i >= 0; --i)
	{
		const FMission& M = Record[i];
		if (M.IsOpen() || (M.State == EMissionState::Expired && !WasLeft(M)) || M.Kind == EMissionKind::Assize || Heard.Contains(M.Id)) { continue; }
		if ((M.FollowAtHours > 0.0 && !M.Marks.Contains(FName(TEXT("Stirring"))) && !M.Marks.Contains(FName(TEXT("Finding"))) && !M.Marks.Contains(FName(TEXT("Drawer")))) || (M.Kind == EMissionKind::Impact && !M.bRockResolved)) { continue; }   // (what came of it is not known yet)
		FAssizeDeed D; D.Mission = M.Id; D.Facts = FactsOf(M);
		const int32 Good = White(D.Facts);
		if (Good == 0 || Good > 3) { continue; }   // (what is all to the good, or as good as, wants no answering for; nor what is all bad)
		(Sorts.ContainsByPredicate([&D](const FAssizeDeed& O) { return O.Facts == D.Facts; }) ? More : Sorts).Add(D);
	}
	// The best of the sorts: by how many of the measures they tell apart (there are never more than twenty-five sorts,
	// and six are taken one at a time, each the one that adds most).
	TArray<int32> Rows;
	while (Out.Num() < Called && Sorts.Num() > 0)
	{
		int32 Best = 0, Most = -1;
		for (int32 i = 0; i < Sorts.Num(); ++i) { TArray<int32> With = Rows; With.Add(Sorts[i].Facts); const int32 T = AssizeTold(With); if (T > Most) { Most = T; Best = i; } }
		Rows.Add(Sorts[Best].Facts); Out.Add(Sorts[Best]); Sorts.RemoveAt(Best);
	}
	for (int32 i = 0; i < More.Num() && Out.Num() < Called; ++i) { Out.Add(More[i]); }
	if (Out.Num() < Sittings || AssizeTold(Rows) < 4) { Out.Reset(); }
	return Out;
}

void SlonkAssize::Keep(const FAssizeState& S, TArray<int32>& G)
{
	G = { S.bRests ? 1 : 0, S.Read, S.Lit };
	for (const FAssizeDeed& D : S.Deeds) { G.Append({ D.Mission, D.Facts, D.Lamps }); }
}

FAssizeState SlonkAssize::Taken(const TArray<int32>& G)
{
	FAssizeState S;
	if (G.Num() >= 3) { S.bRests = G[0] != 0; S.Read = G[1]; S.Lit = G[2]; }
	for (int32 i = 3; i + 2 < G.Num(); i += 3) { FAssizeDeed D; D.Mission = G[i]; D.Facts = G[i + 1]; D.Lamps = G[i + 2]; S.Deeds.Add(D); }
	return S;
}

const TCHAR* SlonkAssize::FactText(EMeasure M)
{
	static const TCHAR* T[Measures] = { TEXT("well meant"), TEXT("good came of it"), TEXT("nobody else paid for it"), TEXT("by her orders"), TEXT("asked of her") };
	return T[FMath::Clamp((int32)M, 0, Measures - 1)];
}

const TCHAR* SlonkAssize::MeasureText(EMeasure M)
{
	static const TCHAR* T[Measures] = { TEXT("what was meant"), TEXT("what came of it"), TEXT("who paid for it"), TEXT("whether it was by orders"), TEXT("whether it was asked") };
	return T[FMath::Clamp((int32)M, 0, Measures - 1)];
}

const TCHAR* SlonkAssize::MeasureHead(EMeasure M)
{
	static const TCHAR* T[Measures] = { TEXT("Well meant"), TEXT("Good came of it"), TEXT("Nobody else paid"), TEXT("By her orders"), TEXT("Asked of her") };
	return T[FMath::Clamp((int32)M, 0, Measures - 1)];
}

const TCHAR* SlonkAssize::PriceText(int32 White)
{
	static const TCHAR* T[SeatCount + 1] = {
		TEXT("None, and the stones strike her: a hard blow, people hurt, and Starfleet will not like it; and it sits once fewer for her after that, till it has honoured her."),
		TEXT("One, and she lies a day with her core cold."),
		TEXT("Two, and she goes."),
		TEXT("Three white, and she goes with honour, and whatever the road had against her is struck out.") };
	return T[FMath::Clamp(White, 0, (int32)SeatCount)];
}

FString SlonkAssize::FactsText(int32 Facts)
{
	FString T; for (int32 m = 0; m < Measures; ++m) { if (((Facts >> m) & 1) != 0) { T += (T.IsEmpty() ? TEXT("") : TEXT(", ")) + FString(FactText((EMeasure)m)); } }
	return T.IsEmpty() ? FString(TEXT("nothing")) : T;
}

FString SlonkAssize::LampsText(int32 L)
{
	const auto One = [L](int32 k) { return ((L >> k) & 1) != 0 ? TEXT("white") : TEXT("out"); };
	return FString::Printf(TEXT("the left %s, the middle %s, the right %s"), One(0), One(1), One(2));
}

static TAutoConsoleVariable<int32> CVarCourtBench(TEXT("slonk.Court.Bench"), -1, TEXT("Dev: which of the sixty benches the next assize has (0..59; what it hears goes in the log); -1: any"));

int32 SlonkAssize::DevBench()
{
	const int32 Bench = CVarCourtBench.GetValueOnGameThread();
	if (Bench < 0) { return -1; }
	EMeasure H[SeatCount]; Seats(Bench, H);
	UE_LOG(LogTemp, Log, TEXT("Assize: bench %d hears %s, %s, %s; for its own deed it shows %d white"), Bench, MeasureText(H[0]), MeasureText(H[1]), MeasureText(H[2]), White(Lamps(Bench, OwnFacts)));
	return Bench;
}

// ---- what is seen of it ------------------------------------------------------------------------------------------------

AAssizeBench::AAssizeBench()
{
	// (After the ship has moved this frame: placed from her, as a leviathan is.)
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_DuringPhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	for (int32 k = 0; k < SlonkAssize::SeatCount; ++k)
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Stone%d"), k));
		C->SetupAttachment(RootComponent);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetCastShadow(false);   // (the box would throw one, and not the stone)
		C->bAffectDistanceFieldLighting = false;
		if (CubeFinder.Succeeded()) { C->SetStaticMesh(CubeFinder.Object); }
		Stones.Add(C);
	}
}

AAssizeBench* AAssizeBench::Spawn(UWorld* W, AStarshipPawn* InShip, int32 InMissionId)
{
	if (!W || !InShip) { return nullptr; }
	const FVector Ahead = InShip->GetActorForwardVector(), Side = InShip->GetActorRightVector(), Up = InShip->GetActorUpVector();
	const FVector Way = (Ahead + 0.10 * Side + 0.09 * Up).GetSafeNormal();
	const FTransform At(InShip->GetActorLocation() + Way * OffCm);
	AAssizeBench* A = W->SpawnActorDeferred<AAssizeBench>(AAssizeBench::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!A) { return nullptr; }
	A->MissionId = InMissionId; A->Ship = InShip; A->Bearing = Way; A->Upright = Up;
	A->FinishSpawning(At);
	if (UFloatingOriginComponent* Origin = ASlonkGameMode::FindFloatingOrigin(W)) { A->AddTickPrerequisiteComponent(Origin); }
	UE_LOG(LogTemp, Log, TEXT("Assize: the bench stands off the bow at %.0f km, for mission %d"), OffCm / 1.0e5, InMissionId);
	return A;
}

AAssizeBench* AAssizeBench::FindByMission(UWorld* World, int32 InMissionId)
{
	if (!World) { return nullptr; }
	for (TActorIterator<AAssizeBench> It(World); It; ++It) { if (It->MissionId == InMissionId) { return *It; } }
	return nullptr;
}

void AAssizeBench::BeginPlay()
{
	Super::BeginPlay();
	UMaterialInterface* Stone = SlonkMaterials::LoadOrFallback(TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(SlonkMaterials::AssizeStonePath)), TEXT("AssizeStone"));
	for (int32 k = 0; k < Stones.Num(); ++k)
	{
		UMaterialInstanceDynamic* M = Stone ? UMaterialInstanceDynamic::Create(Stone, this) : nullptr;
		if (M) { M->SetScalarParameterValue(TEXT("Seed"), 1.f + 2.7f * k); Stones[k]->SetMaterial(0, M); }
		StoneMats.Add(M);
	}
}

void AAssizeBench::Rise(bool bFalls, bool bSeats) { if (RisenAge < 0.f) { RisenAge = 0.f; bFalling = bFalls; bSeated = bSeats; } }

void AAssizeBench::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Age += DeltaTime;
	AStarshipPawn* S = Ship.Get();
	const UMissionSubsystem* Ms = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMissionSubsystem>() : nullptr;
	const FMission* M = Ms ? Ms->Find(MissionId) : nullptr;
	if (RisenAge < 0.f && (!S || !M || M->State != EMissionState::Active)) { Rise(false); }
	if (RisenAge >= 0.f) { RisenAge += DeltaTime; }
	const float Ends = bFalling ? 26.f : 9.f;
	const float Going = RisenAge - StandsSeconds;   // (the lamps stand a little first)
	if (Going > Ends) { Destroy(); return; }
	// It goes where she goes till it has risen, and the lamps have been seen.
	const bool bWithHer = S && Going < 0.f && !(RisenAge >= 0.f && S->WarpDrive && S->WarpDrive->IsWarpEngaged());
	if (bWithHer) { SetActorLocation(S->GetActorLocation() + Bearing * OffCm, false, nullptr, ETeleportType::TeleportPhysics); }
	// (Risen, it stays where it is; and at warp she would have it past where anything can be drawn within a breath or two.)
	if (S && FVector::DistSquared(GetActorLocation(), S->GetActorLocation()) > FMath::Square(LostSightCm)) { Destroy(); return; }
	const FVector In = -Bearing, Across = FVector::CrossProduct(Upright, In).GetSafeNormal();   // (to the ship; and to her left, along the row)
	const float Gone = FMath::SmoothStep(0.f, Ends, FMath::Max(Going, 0.f));
	for (int32 k = 0; k < Stones.Num(); ++k)
	{
		// The row is a little bent toward her, the outer stones turned in. Risen, they draw off from her; fallen, they go over.
		const double Row = 1.0 - k;
		const FVector Face = (In - Across * Row * 0.20).GetSafeNormal();
		const float Over = bFalling ? FMath::Square(FMath::Max(Going - 1.f - 3.f * k, 0.f)) * 0.9f : 0.f;
		const FQuat Turn = FQuat(Face, FMath::DegreesToRadians(Over * (k == 1 ? -1.f : 1.f))) * FRotationMatrix::MakeFromXZ(Face, Upright).ToQuat();
		const FVector At = GetActorLocation() + Across * Row * ApartCm + In * FMath::Abs(Row) * 6.0e4 - (bFalling ? FVector::ZeroVector : In * FMath::Square(Gone) * 4.0e7) - (bFalling ? Upright * Over * 1.2e4 : FVector::ZeroVector);
		Stones[k]->SetWorldLocationAndRotation(At, Turn);
		Stones[k]->SetWorldScale3D(FVector(ThickCm, WideCm, TallCm) / 100.0);
		// A lamp not yet lit is an ember; white, it is the brightest thing there; out, there is nothing.
		// (The one with somebody of ours at it goes out, and is lit again a warmer white: past one, by Assize.ush.)
		const float To = Going >= 0.f ? 0.f : bSeated && RisenAge >= 0.f && k == 1 ? (RisenAge < 1.4f ? 0.f : 1.3f) : Want < 0 ? 0.12f + 0.03f * FMath::Sin(Age * 0.7f + k * 2.1f) : ((Want >> k) & 1) ? 1.f : 0.f;
		Lit[k] = FMath::FInterpTo(Lit[k], To, DeltaTime, 1.6f + 0.5f * k);
		if (StoneMats.IsValidIndex(k) && StoneMats[k]) { StoneMats[k]->SetScalarParameterValue(TEXT("Lamp"), Lit[k]); }
	}
}
