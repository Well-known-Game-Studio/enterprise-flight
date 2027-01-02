#include "SnareComponent.h"
#include "ReadingsComponent.h"
#include "CloakContact.h"
#include "ContactWatch.h"
#include "CrewRoster.h"
#include "EngineUtils.h"
#include "Engine/GameInstance.h"
#include "FleetCompany.h"
#include "Kismet/GameplayStatics.h"
#include "Missions.h"
#include "StarshipHUD.h"
#include "PlanetBody.h"
#include "ShipConduct.h"
#include "ShipSystemsComponent.h"
#include "ScienceScannerComponent.h"
#include "SpaceTarget.h"
#include "SpaceTraffic.h"
#include "Standing.h"
#include "StarfleetProbe.h"
#include "StarSystem.h"
#include "StarshipMovementComponent.h"
#include "StarshipPawn.h"
#include "StarshipWeaponsComponent.h"
#include "VesselDesign.h"
#include "WarpDriveComponent.h"

using namespace SlonkSnare;

/** How far off a world may be for somebody to wait behind it for us; and how far we go from it before she gives us up. */
static constexpr double WorldCm = 5.0e9, FarFromWorldCm = 2.0e10;
/** Seconds that a probe takes to where it is sent, and that it goes on for; and before the next is ready. */
static constexpr float ProbeSeconds = 12.f, ProbeRoundSeconds = 18.f, ProbeLasts = 40.f, ProbeReady = 45.f;

static FString Capital(const FString& S) { return S.Left(1).ToUpper() + S.Mid(1); }

USnareComponent::USnareComponent() { PrimaryComponentTick.bCanEverTick = true; }

void USnareComponent::EndPlay(const EEndPlayReason::Type Reason) { if (AStarfleetProbe* P = Probe.Get()) { P->Destroy(); } Super::EndPlay(Reason); }

USnareComponent* USnareComponent::Of(const UObject* Context)
{
	const UContactWatchComponent* W = UContactWatchComponent::Of(Context);
	const AStarshipPawn* P = W ? Cast<AStarshipPawn>(W->GetOwner()) : nullptr;
	return P ? P->Snares : nullptr;
}

AStarshipPawn* USnareComponent::Us() const { return Cast<AStarshipPawn>(GetOwner()); }

ASpaceTraffic* USnareComponent::Traffic() const
{
	TActorIterator<ASpaceTraffic> It(GetWorld());
	return It ? *It : nullptr;
}

void USnareComponent::Say(EStation From, const FString& Words, int32 Grade) const
{
	static const FLinearColor Colors[3] = { FLinearColor(0.75f, 0.9f, 1.f), FLinearColor(1.f, 0.85f, 0.4f), FLinearColor(1.f, 0.45f, 0.35f) };
	if (const AStarshipPawn* S = Us(); S && S->Systems && !Words.IsEmpty()) { S->Systems->Report(From, Words, Colors[FMath::Clamp(Grade, 0, 2)], EReportGrade(FMath::Clamp(Grade, 0, 2))); }
}

FString USnareComponent::WorldName() const { return World.IsValid() ? World->GetDisplayName() : FString(TEXT("that world")); }

FVector USnareComponent::SideOf(int32 Which) const
{
	// (Two of them come round the two sides of it.)
	const AStarshipPawn* S = Us(); const FVector Right = S ? S->GetActorRightVector() : FVector::RightVector;
	return Which % 2 == 0 ? Right : -Right;
}

// ---------------------------------------------------------------------------------------------------------------------
// Setting one

APlanetBody* USnareComponent::WorldNear() const
{
	const FVector Here = GetOwner()->GetActorLocation();
	APlanetBody* Best = nullptr; double At = WorldCm;
	for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It)
	{
		// (A rock of a few kilometres hides nobody.)
		if (It->GetRadiusCm() < 1.0e7) { continue; }
		const double Up = FVector::Dist(It->GetActorLocation(), Here) - It->GetRadiusCm();
		if (Up < At) { At = Up; Best = *It; }
	}
	return Best;
}

AProceduralStarship* USnareComponent::Make(EStarshipClass Class, const FVector& At)
{
	ASpaceTraffic* T = Traffic(); AProceduralStarship* S = T ? T->SpawnShip(Class, At, Rng) : nullptr;
	if (!S) { return nullptr; }
	// (In a world that has not begun, nobody has fitted her out.)
	if (!S->HasActorBegunPlay()) { S->Rebuild(); S->FitOut(); }
	S->bPassing = true;
	return S;
}

bool USnareComponent::Set(EKind Kind, FRandomStream& From, TOptional<bool> Means)
{
	using C = EStarshipClass; using P = SlonkPowers::EPower;
	AStarshipPawn* S = Us(); if (!S || S->IsShuttle() || bOn || !Traffic()) { return false; }
	Rng.Initialize(From.RandRange(1, 1 << 24)); Pick = Rng.RandRange(0, 7);
	const FVector Here = S->GetActorLocation(), Ly = AStarSystem::LyFromHome(GetWorld(), Here); const P Holds = SlonkPowers::Holder(Ly);
	Ships.Reset(); Caller = nullptr; World = nullptr; bToldAside = bToldFaint = bWronged = bParting = bFree = bElsewhere = false; Done = ElseTimer = 0.f; Heading = S->GetActorForwardVector();
	bool bMeans = Means.Get(true);
	if (Kind == EKind::Shadow)
	{
		// (A people that has no quarrel with us still likes to know what we are about.)
		const UStandingSubsystem* Standing = UStandingSubsystem::Get(this); const FName Key = SlonkPowers::KeyOf(P::Romulan);
		if (!Means.IsSet()) { bMeans = (Standing ? Standing->With(Key) : SlonkPowers::FirstRegard(Key)) < 0.15f && Rng.FRand() < 0.75f; }
		AProceduralStarship* One = Make(Rng.FRand() < 0.7f ? C::RomulanBirdOfPrey : C::RomulanStormwing, S->GetActorTransform().TransformPositionNoScale(FVector(-9.0e5, 1.2e5, 9.0e4)));
		if (!One) { return false; }
		// (Not to be seen is all there is to her: one that cannot do it is no use here.)
		if (!One->BeginCloaked()) { One->Destroy(); return false; }
		Ships.Add(One); One->Conduct->LieInWait(ELie::Wake);
	}
	else if (Kind == EKind::Lurk)
	{
		APlanetBody* W = WorldNear(); if (!W) { return false; }
		World = W;
		const bool bKlingon = Holds == P::Klingon || (Holds == P::None && Rng.FRand() < 0.35f), bRomulan = Holds == P::Romulan;
		const FVector Behind = W->GetActorLocation() - (Here - W->GetActorLocation()).GetSafeNormal() * (W->GetRadiusCm() + 4.0e7);
		TArray<C> Which; if (bKlingon) { Which = { Rng.FRand() < 0.6f ? C::D7 : C::Ktinga }; } else if (bRomulan) { Which = { C::RomulanEscort }; } else { Which = { C::OrionPirate, Rng.FRand() < 0.5f ? C::OrionPirate : C::OrionInterceptor }; }
		for (const C Class : Which) { if (AProceduralStarship* One = Make(Class, Behind)) { One->Conduct->LieInWait(ELie::Behind, W, Ships.Num()); Ships.Add(One); } }
		if (Ships.Num() == 0) { return false; }
	}
	else if (Kind == EKind::Call)
	{
		if (!Means.IsSet()) { bMeans = Rng.FRand() < OddsAt(Ly).False; }
		// Somewhere ahead of us, some way off, and clear of every world.
		const FVector Way = (S->GetActorForwardVector() + Rng.GetUnitVector() * 0.7).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		FVector At = Here + Way * Rng.FRandRange(5.0e8f, 2.5e9f);
		for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It)
		{
			const FVector Up = At - It->GetActorLocation(); const double Clear = It->GetRadiusCm() * 1.2 + 1.0e8;
			if (Up.Size() < Clear) { At = It->GetActorLocation() + ((Here - It->GetActorLocation()).GetSafeNormal() * 0.8 + Up.GetSafeNormal() * 0.6).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector) * Clear; }
		}
		AProceduralStarship* Ship = Make(C::Freighter, At); if (!Ship) { return false; }
		// (She lies where she is, whatever is done about her, till it is over.)
		Ship->bStays = true; Ship->Aboard = 11; Caller = Ship;
		// (With a course for somewhere else laid in, that is not to be meddled with.)
		FNavObject Laid; AStarshipHUD* H = Display(); bMark = H && !H->GetNavTargetInfo(Laid);
		if (bMeans)
		{
			const FVector Off = (At - Here).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector); FVector Side, Up; Off.FindBestAxisVectors(Side, Up);
			for (int32 i = 0; i < 2; ++i) { if (AProceduralStarship* One = Make(i == 0 || Rng.FRand() < 0.5f ? C::OrionPirate : C::OrionInterceptor, At + Off * 9.0e5 + Side * (i == 0 ? 7.0e5 : -7.0e5) + Up * 2.0e5)) { One->Conduct->LieInWait(ELie::Dark); Ships.Add(One); } }
			if (Ships.Num() == 0) { Ship->Destroy(); return false; }
		}
		Say(EStation::Operations, FString::Printf(TEXT("Distress call, Captain: the freighter %s, %s, %s. No engines, she says, and the air going. %s"), *Ship->GetDisplayName(),
			*SlonkWatch::SayBearing(S->GetActorTransform().InverseTransformPositionNoScale(At)), *SlonkWatch::SayRange(FVector::Dist(At, Here)), bMark ? TEXT("I'm marking her for the helm.") : TEXT("She is on the nav list.")));
	}
	else { return false; }
	const SlonkMind::ETemper Temper = Ships.Num() > 0 ? SlonkMind::NatureOf(Ships[0]->GetBuiltClass(), Ships[0]->Seed).Temper : SlonkMind::ETemper::Meek;
	Snare.Begin(Kind, Temper, bMeans, Rng.RandRange(1, 1 << 24)); bOn = true;
	UE_LOG(LogTemp, Log, TEXT("Snare: kind %d%s, %d of them%s%s"), (int32)Kind, bMeans ? TEXT(", and means it") : TEXT(""), Ships.Num(), World.IsValid() ? *(TEXT(", behind ") + WorldName()) : TEXT(""), Caller.IsValid() ? *(TEXT(", by the ") + Caller->GetDisplayName()) : TEXT(""));
	return true;
}

void USnareComponent::Clear()
{
	for (const TWeakObjectPtr<AProceduralStarship>& W : Ships) { if (AProceduralStarship* S = W.Get()) { S->Conduct->GetUp(); S->Destroy(); } }
	if (AProceduralStarship* C = Caller.Get()) { C->Destroy(); }
	Ships.Reset(); Caller = nullptr; World = nullptr; bOn = false; Snare = FSnare();
	if (const AStarshipPawn* S = Us(); S && S->Watch) { S->Watch->Uneasy(false); }
}

// ---------------------------------------------------------------------------------------------------------------------
// While it is on

void USnareComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const AStarshipPawn* S = Us();
	if (!S || S->IsShuttle() || !GetWorld() || !GetWorld()->IsGameWorld()) { return; }
	Run(DeltaTime);
}

FNow USnareComponent::Now(float Dt)
{
	const AStarshipPawn* S = Us(); FNow N;
	N.Wits = S->Systems ? S->Systems->WatchWits() : 0.5f;
	N.Sensors = S->Scanner ? S->Scanner->RangeScale : 1.f;
	N.bShields = S->GetShieldsUp() > 0.5f;
	const bool bWarp = S->WarpDrive && S->WarpDrive->IsWarpEngaged();
	const FVector Here = S->GetActorLocation();
	switch (Snare.GetKind())
	{
	case EKind::Shadow: N.bLeft = bWarp; break;
	case EKind::Lurk: N.bLeft = bWarp || !World.IsValid() || FVector::Dist(World->GetActorLocation(), Here) - World->GetRadiusCm() > FarFromWorldCm; break;
	// (She can be heard from anywhere at this star.)
	default: N.bLeft = !Caller.IsValid() || FVector::Dist(Caller->GetActorLocation(), Here) > 1.0e16; break;
	}
	if (Caller.IsValid()) { N.RangeCm = UContactWatchComponent::RangeCm(S, Caller.Get()); }
	// (One that is down in a world's air, or has her hands full, or has nothing left to take, is let be for now; and so is a ship with her
	// captain out of her. But whoever calls for help goes on calling.)
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const bool bBusy = (S->Movement && (S->Movement->bLanded || S->Movement->IsLow() || S->Movement->Harbour.IsValid())) || (S->Systems && S->Systems->IsCrippled()) || (S->Watch && S->Watch->IsThreatened()) || (Player && Player != S);
	// (And with something on her hands that nobody is to break in upon, nothing else goes on at all.)
	const bool bCall = Snare.GetKind() == EKind::Call;
	ElseTimer -= Dt; if (ElseTimer <= 0.f) { ElseTimer = 1.f; const ASpaceTraffic* T = bCall ? nullptr : Traffic(); bElsewhere = (T && T->IsElsewhere(*S)) || ASpaceTraffic::HasHandsFull(*S); }
	N.bHeld = bElsewhere || (bBusy && (!bCall || Snare.MeansHarm()));
	// Turning: how far her bow has come round in the last second or so.
	const FVector Ahead = S->GetActorForwardVector();
	Heading = (Heading + (Ahead - Heading) * FMath::Min(1.f, Dt * 0.8f)).GetSafeNormal(UE_SMALL_NUMBER, Ahead);
	N.bTurning = FVector::DotProduct(Ahead, Heading) < 0.9986;   // (three degrees)
	float Ours = UShipConductComponent::MightOfUs(*S), Theirs = 0.f;
	if (S->Company) { for (const UFleetCompanyComponent::FMember& M : S->Company->GetMembers()) { if (const AProceduralStarship* V = M.bHere ? M.Ship.Get() : nullptr) { Ours += SlonkMind::NatureOf(V->GetBuiltClass(), V->Seed).Might(); } } }
	for (const TWeakObjectPtr<AProceduralStarship>& W : Ships) { if (const AProceduralStarship* V = W.Get()) { Theirs += SlonkMind::NatureOf(V->GetBuiltClass(), V->Seed).Might(); } }
	N.Might = Ours / FMath::Max(Theirs, 1.f);
	return N;
}

void USnareComponent::Run(float Dt)
{
	ProbeWait = FMath::Max(0.f, ProbeWait - Dt);
	TickProbe(Dt);
	if (!bOn) { return; }
	AStarshipPawn* S = Us();
	// (Whatever comes of it afterwards, it is not forgotten.)
	bWronged = bWronged || (Caller.IsValid() && Caller->bWeBegan);
	if (Snare.GetStage() != EStage::Waiting) { Settle(); if (bOn) { Done += Dt; } return; }
	// (One of them gone some other way, or fired on where she lies, is a snare no more.)
	bool bUp = false; for (const TWeakObjectPtr<AProceduralStarship>& W : Ships) { const AProceduralStarship* V = W.Get(); bUp = bUp || !V || V->IsDying() || !V->Conduct->IsLying(); }
	if (bUp) { Snare.Show(); Found(); return; }
	// (Run right up to one that lies dark, and there is no more hiding for her.)
	for (const TWeakObjectPtr<AProceduralStarship>& W : Ships) { if (W->bDark && FVector::Dist(W->GetActorLocation(), S->GetActorLocation()) < 4.0e5) { Snare.Show(); Found(); return; } }

	if (bWronged && Caller.IsValid()) { Wronged(); return; }
	if (bMark) { FNavObject Laid; AStarshipHUD* H = Display(); if (!H || !Caller.IsValid() || H->GetNavTargetInfo(Laid) || H->SetNavTargetActor(Caller.Get())) { bMark = false; } }
	const FNow N = Now(Dt);
	Snare.Look(Dt, N);
	Tell();
	if (Snare.GetKind() == EKind::Call && !Snare.MeansHarm() && Snare.IsOn())
	{
		if (!bToldAside && Snare.Aside() > 0.f) { bToldAside = true; Say(EStation::Engineering, FString::Printf(TEXT("We're in reach of the %s, Captain. Hold us here for half a minute, and we'll have her running and her people breathing."), *Caller->GetDisplayName()), 0); }
		if (!bToldFaint && Snare.GetAge() > CallSeconds * 0.6f && Snare.Aside() <= 0.f) { bToldFaint = true; Say(EStation::Operations, FString::Printf(TEXT("The %s is still calling, Captain. She's fainter."), *Caller->GetDisplayName())); }
	}
	if (S->Watch) { S->Watch->Uneasy(Snare.IsOn() && Snare.Suspicion() >= Sure && (Snare.GetKind() != EKind::Call || N.RangeCm < ReadCm)); }
	switch (Snare.GetStage())
	{
	case EStage::Struck: Strike(); break;
	case EStage::Found: Found(); break;
	case EStage::Over: Over(); break;
	default: break;
	}
}

void USnareComponent::Tell()
{
	const AStarshipPawn* S = Us();
	const FVector At = Ships.Num() > 0 && Ships[0].IsValid() ? S->GetActorTransform().InverseTransformPositionNoScale(Ships[0]->GetActorLocation()) : -FVector::ForwardVector;
	for (const ESign Sign : Snare.Signs)
	{
		Say(StationOf(Sign), SignText(Sign, SlonkWatch::SayBearing(At), WorldName(), Caller.IsValid() ? Caller->GetDisplayName() : FString(TEXT("ship")), Pick++), WorthOf(Sign) > 0.f ? 1 : 0);
		UE_LOG(LogTemp, Log, TEXT("Snare: sign %d told after %.0f s; suspicion %.2f"), (int32)Sign, Snare.GetAge(), Snare.Suspicion());
	}
	Snare.Signs.Reset();
}

bool USnareComponent::HasSuspicion() const { return bOn && Snare.IsOn() && Snare.GetKind() != EKind::Call && Snare.Suspicion() > 0.f; }

FString USnareComponent::Board() const
{
	const FString T = Text();
	// (While it comes to blows there is no more to be said of it.)
	return !T.IsEmpty() || (bOn && Snare.GetStage() != EStage::Waiting) ? T : FString(NothingText);
}

FString USnareComponent::Text() const
{
	if (!bOn) { return FString(); }
	// (On their way round a world they are behind it still, for all that anybody here can see.)
	bool bRound = false; for (const TWeakObjectPtr<AProceduralStarship>& W : Ships) { const AProceduralStarship* V = W.Get(); bRound = bRound || (V && V->Conduct->IsLying()); }
	if (Snare.GetKind() == EKind::Lurk && bRound && Snare.GetStage() == EStage::Found) { return (Ships.Num() > 1 ? TEXT("They are coming round ") : TEXT("She is coming round ")) + WorldName() + TEXT("."); }
	if (!Snare.IsOn() && !(Snare.GetKind() == EKind::Lurk && bRound)) { return FString(); }
	const float D = Snare.Suspicion(); const bool bSure = D >= Sure;
	switch (Snare.GetKind())
	{
	case EKind::Shadow: return D <= 0.f ? FString() : FString(bSure ? TEXT("Somebody is following us, and does not mean to be seen.") : TEXT("There may be somebody in our wake."));
	case EKind::Lurk: return D <= 0.f ? FString() : FString(bSure ? TEXT("Somebody is waiting") : TEXT("There may be somebody")) + TEXT(" behind ") + WorldName() + TEXT(".");
	case EKind::Call:
	{
		const FString Name = Caller.IsValid() ? Caller->GetDisplayName() : FString(TEXT("ship"));
		const bool bGood = Snare.GetTold().Contains(ESign::Failing) || Snare.GetTold().Contains(ESign::Honest);
		return TEXT("The ") + Name + (bSure ? TEXT("'s call is a trap.") : D > 0.2f ? TEXT(" is calling for help. There is something wrong with it.") : bGood ? TEXT(" is calling for help, and needs it.") : TEXT(" is calling for help."));
	}
	default: return FString();
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// What comes of it

void USnareComponent::Strike()
{
	Done = 0.f;
	const AStarshipPawn* S = Us(); if (S->Watch) { S->Watch->Uneasy(false); }
	if (Caller.IsValid())
	{
		// (Those aboard her had no choice about it.)
		S->Systems->ReportAs(Caller->GetDisplayName(), TEXT("\u201c") + SlonkMind::Speech(SlonkMind::EVoice::Trader, SlonkMind::ESay::Ambush, Pick) + TEXT("\u201d"), FLinearColor(1.f, 0.6f, 0.4f));
		Say(EStation::Tactical, Ships.Num() > 1 ? TEXT("Two ships, coming up out of nothing behind her! They were lying dark!") : TEXT("There's a ship behind her, coming up out of nothing! She was lying dark!"), 2);
	}
	int32 i = 0; for (const TWeakObjectPtr<AProceduralStarship>& W : Ships) { if (AProceduralStarship* V = W.Get()) { V->Conduct->Spring(SideOf(i), i == 0); } ++i; }
	UE_LOG(LogTemp, Log, TEXT("Snare: struck after %.0f s, shields %s, %.0f s after we could have known"), Snare.GetAge(), S->GetShieldsUp() > 0.5f ? TEXT("up") : TEXT("down"), Snare.SinceFirst());
}

void USnareComponent::Found()
{
	Done = 0.f;
	const AStarshipPawn* S = Us(); if (S->Watch) { S->Watch->Uneasy(false); }
	if (Snare.GetKind() == EKind::Lurk && Ships.Num() > 0) { Say(EStation::Helm, (Ships.Num() > 1 ? TEXT("They're coming round ") : TEXT("She's coming round ")) + WorldName() + (Ships.Num() > 1 ? TEXT(", Captain, to where we can see them.") : TEXT(", Captain, to where we can see her."))); }
	int32 i = 0; for (const TWeakObjectPtr<AProceduralStarship>& W : Ships) { if (AProceduralStarship* V = W.Get()) { if (S->Watch) { S->Watch->NoteFound(V); } V->Conduct->Caught(SideOf(i), i == 0, Snare.MeansHarm()); } ++i; }
	UE_LOG(LogTemp, Log, TEXT("Snare: found after %.0f s"), Snare.GetAge());
}

void USnareComponent::Over()
{
	const bool bKnew = Snare.Suspicion() > 0.f; const EEnd End = Snare.GetEnd();
	const AStarshipPawn* S = Us(); if (S->Watch) { S->Watch->Uneasy(false); }
	UE_LOG(LogTemp, Log, TEXT("Snare: over after %.0f s, end %d"), Snare.GetAge(), (int32)End);
	if (Snare.GetKind() == EKind::Call)
	{
		const FString Name = Caller.IsValid() ? Caller->GetDisplayName() : FString(TEXT("ship"));
		// (Lying dark, they are seen when they go.)
		const bool bWent = End == EEnd::ThoughtBetter;
		for (const TWeakObjectPtr<AProceduralStarship>& W : Ships)
		{
			AProceduralStarship* V = W.Get(); if (!V) { continue; }
			V->Conduct->GetUp(); SeeOff(V, 0.f);
		}
		if (bWent)
		{
			Say(EStation::Tactical, FString::Printf(TEXT("Drive flares behind the %s: %s, going away, and in a hurry. They were lying dark. They were waiting for us, Captain, and thought better of it."), *Name, Ships.Num() > 1 ? TEXT("two ships") : TEXT("a ship")));
			Freed(TEXT("They've gone? They've gone! They had a gun on us, Captain. They made us say it. Thank you for coming all the same."));
		}
		else if (End == EEnd::Helped) { Freed(TEXT("We have lights! We have air! Bless you, Enterprise. We'll limp home from here.")); }
		else if (End == EEnd::Late) { Lost(TEXT("The {name} has stopped calling, Captain. There were eleven people aboard her.")); }
		else if (Snare.MeansHarm())
		{
			if (End == EEnd::GaveUp) { Say(EStation::Operations, FString::Printf(TEXT("The %s has stopped calling, Captain. Three ships have gone to warp from where she was. She didn't sound to me like three."), *Name)); }
			else if (Caller.IsValid()) { Say(EStation::Operations, FString::Printf(TEXT("We can't hear the %s from here, Captain. She was calling still."), *Name)); }
			SeeOff(Caller.Get(), 0.f);
		}
		else { Lost(TEXT("We can't hear the {name} from here, Captain. She was calling still.")); }
	}
	else
	{
		// (Never seen, they go as they came.)
		if (bKnew && Snare.GetKind() == EKind::Shadow && End != EEnd::LeftBehind) { Say(EStation::Science, TEXT("Whatever was behind us isn't there any more, Captain."), 0); }
		if (bKnew && Snare.GetKind() == EKind::Shadow && End == EEnd::LeftBehind) { Say(EStation::Helm, TEXT("If there was anybody in our wake, Captain, they're not in it now."), 0); }
		if (bKnew && Snare.GetKind() == EKind::Lurk && End == EEnd::ThoughtBetter) { Say(EStation::Tactical, FString::Printf(TEXT("A warp signature, from behind %s, going away. Somebody was waiting for us there, and thought better of it."), *WorldName())); }
		for (const TWeakObjectPtr<AProceduralStarship>& W : Ships) { if (AProceduralStarship* V = W.Get()) { V->Conduct->GetUp(); V->Destroy(); } }
	}
	Ships.Reset(); Caller = nullptr; World = nullptr; bOn = false;
}

void USnareComponent::Settle()
{
	const AStarshipPawn* S = Us();
	// Somebody of them is still about something with us, or on the way to it.
	for (const TWeakObjectPtr<AProceduralStarship>& W : Ships)
	{
		const AProceduralStarship* V = W.Get(); if (!V || V->IsDying() || V->IsAway() || V->IsInWarp()) { continue; }
		const SlonkMind::EMood M = V->Conduct->GetMind().GetMood();
		if (V->Conduct->IsLying() || (V->Conduct->IsAboutUs() && (M == SlonkMind::EMood::Warning || M == SlonkMind::EMood::Fighting))) { Done = 0.f; bParting = false; return; }
	}
	if (Done < 4.f) { return; }
	// Whose the freighter is now is what became of each of them: gone, beaten, or talked round, and not only out of our sight.
	if (!bParting)
	{
		bParting = true; bFree = !bWronged;
		for (const TWeakObjectPtr<AProceduralStarship>& W : Ships)
		{
			AProceduralStarship* V = W.Get(); if (!V || V->IsDying()) { continue; }
			const EParting How = V->Conduct->GetParting(); bFree = bFree && (How == EParting::Left || How == EParting::Struck || How == EParting::Agreed);
			SeeOff(V, How == EParting::Struck ? 20.f : 0.f);
		}
	}
	if (Caller.IsValid() && !Caller->IsDying())
	{
		// (She does not say it with them beside her yet.)
		const int32 Here = NumHere(); if (bFree && Here > 0 && Done < 30.f) { return; }
		const FString Name = Caller->GetDisplayName();
		if (bFree) { Freed(TEXT("They've gone! They took us off Rigel nine days ago, Captain. They made us call you. I don't know what to say to you. Thank you.")); }
		else
		{
			Say(EStation::Operations, bWronged ? FString::Printf(TEXT("The %s is under way, Captain. She doesn't answer us."), *Name)
				: FString::Printf(TEXT("The %s is under way again, Captain%s. She isn't calling any more."), *Name, Here > 1 ? TEXT(", with the others close on either side of her") : Here > 0 ? TEXT(", with the other close beside her") : TEXT("")));
			SeeOff(Caller.Get(), 0.f);
		}
	}
	Ships.Reset(); Caller = nullptr; World = nullptr; bOn = false;
}

AStarshipHUD* USnareComponent::Display() const { const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0); return PC ? Cast<AStarshipHUD>(PC->GetHUD()) : nullptr; }

int32 USnareComponent::NumHere() const
{
	int32 N = 0;
	for (const TWeakObjectPtr<AProceduralStarship>& W : Ships) { const AProceduralStarship* V = W.Get(); N += V && !V->IsDying() && !V->IsAway() && !V->IsInWarp() && !V->HadStruck() && (!Caller.IsValid() || FVector::Dist(V->GetActorLocation(), Caller->GetActorLocation()) < 1.0e8); }
	return N;
}

void USnareComponent::SeeOff(AProceduralStarship* Ship, float StaysFor) const { if (ASpaceTraffic* T = Traffic(); T && Ship) { Ship->bStays = false; T->SeeOff(*Ship, StaysFor); } }

void USnareComponent::Freed(const FString& Thanks)
{
	AProceduralStarship* C = Caller.Get(); const AStarshipPawn* S = Us(); if (!C || !S->Systems) { return; }
	S->Systems->ReportAs(C->GetDisplayName(), TEXT("\u201c") + (Snare.WasDoubted() ? FString(TEXT("We have lights. We have air. And there was nobody behind us, Captain, as you see. Thank you for coming, when you came.")) : Thanks) + TEXT("\u201d"), FLinearColor(0.85f, 0.85f, 1.f));
	const AStarSystem* In = AStarSystem::Nearest(GetWorld(), C->GetActorLocation());
	if (UStandingSubsystem* Standing = UStandingSubsystem::Get(this)) { if (Snare.WasDoubted()) { Standing->Note(EShipDeed::Doubted, *C, In ? In->SystemName : FString()); } Standing->Note(EShipDeed::Helped, *C, In ? In->SystemName : FString()); }
	if (UCrewRosterSubsystem* R = S->Systems->GetRoster())
	{
		FCrewExperience E; E.Tag = TEXT("Rescue"); E.Intensity = 0.7f; E.bCaptainsChoice = true; E.Place = C->GetDisplayName();
		E.Text = FString::Printf(TEXT("The freighter %s called for help, and we came"), *C->GetDisplayName());
		R->Experience(E);
	}
	SeeOff(C, 25.f);
}

void USnareComponent::Wronged()
{
	AProceduralStarship* C = Caller.Get(); const AStarshipPawn* S = Us();
	if (S->Watch) { S->Watch->Uneasy(false); }
	// (Those who hold her have seen what we do to a ship that calls, and that there is no more to be waited for.)
	if (Snare.MeansHarm()) { Snare.Show(); Found(); return; }
	Say(EStation::Operations, FString::Printf(TEXT("The %s has stopped calling, Captain. We fired on her."), *C->GetDisplayName()), 2);
	SeeOff(C, 0.f); Ships.Reset(); Caller = nullptr; World = nullptr; bOn = false; Snare = FSnare();
}

void USnareComponent::Lost(const FString& Words)
{
	AProceduralStarship* C = Caller.Get(); if (!C) { return; }
	const FString Name = C->GetDisplayName(); const AStarshipPawn* S = Us();
	Say(EStation::Operations, Words.Replace(TEXT("{name}"), *Name), 2);
	if (UCrewRosterSubsystem* R = S->Systems ? S->Systems->GetRoster() : nullptr)
	{
		FCrewExperience E; E.Tag = TEXT("Loss.Civilians"); E.Intensity = Snare.WasDoubted() ? 1.f : 0.8f; E.bCaptainsChoice = true; E.Place = Name;
		E.Text = TEXT("The freighter ") + Name + (Snare.WasDoubted() ? TEXT(" called for help, and we told her that she lied") : TEXT(" called for help, and nobody came"));
		R->Experience(E);
	}
	C->Destroy();
}

// ---------------------------------------------------------------------------------------------------------------------
// What we do about it

bool USnareComponent::CallOut()
{
	const AStarshipPawn* S = Us(); if (!S || !S->Systems) { return false; }
	if (Snare.DeafLeft() > 0.f) { Say(EStation::Operations, TEXT("Give them a moment to think about it, Captain."), 0); return false; }
	S->Systems->ReportAs(TEXT("Captain"), TEXT("\u201cTo whoever is out there: we know that you are. Show yourselves, and we shall talk.\u201d"), FLinearColor(0.75f, 0.9f, 1.f));
	if (Snare.CallOut(Roll(), UShipConductComponent::SkillOf(*S))) { Found(); return true; }
	Say(EStation::Operations, TEXT("No answer on any channel, Captain. That needn't mean that there's nobody to give one."), 0);
	return false;
}

bool USnareComponent::Prove()
{
	const AStarshipPawn* S = Us(); if (!S || !S->Systems || !Caller.IsValid() || !Snare.IsOn()) { return false; }
	if (Snare.DeafLeft() > 0.f) { Say(EStation::Operations, TEXT("They're still thinking about the last question, Captain."), 0); return false; }
	if (Snare.HasAnswered()) { Say(EStation::Medical, TEXT("I've heard enough to know, Captain."), 0); return false; }
	// What she is asked, what her captain says to it, and what one says who has been told what to say.
	static const TCHAR* Asks[][4] = {
		{ TEXT("Before we come any nearer: who loaded you, and what is your cook's name?"), TEXT("Who - it was the yard at Vega, and Maro does the cooking, and she's down there with the pumps! What does it matter?"), TEXT("The - we don't - there's no time for that, Enterprise! Please hurry."), TEXT("The cook? I can hardly see my own hands in here, and he asks about the cook! Enterprise, please!") },
		{ TEXT("What do your own people call that ship, when her owners aren't listening?"), TEXT("The Bathtub. We call her the Bathtub, all right? Because of the pumps. Are you coming or not?"), TEXT("Call her? She's called - she's called what she's called. Enterprise, how long till you are here?"), TEXT("Now? You want to know that now? Come and help us, and I'll tell you anything you like!") },
		{ TEXT("Tell me the last port that you were glad to see the back of, and why."), TEXT("Rigel! They charged us double for the pumps. The pumps, Enterprise! They're why I'm talking to you at all!"), TEXT("We're not - I was only to say that we've no engines. We have no engines. Please come."), TEXT("I can't think of ports! The air is going, Enterprise, I can't think of anything!") } };
	const TCHAR* const* Ask = Asks[Snare.GetAsked() % UE_ARRAY_COUNT(Asks)];
	S->Systems->ReportAs(TEXT("Captain"), TEXT("\u201c") + FString(Ask[0]) + TEXT("\u201d"), FLinearColor(0.75f, 0.9f, 1.f));
	const EProof P = Snare.Prove(Roll(), UShipConductComponent::SkillOf(*S));
	// (When nobody can tell what it means, it is what either of them would say.)
	const TCHAR* Answer = Ask[P == EProof::Unclear ? 3 : Snare.MeansHarm() ? 2 : 1];
	S->Systems->ReportAs(Caller->GetDisplayName(), TEXT("\u201c") + FString(Answer) + TEXT("\u201d"), FLinearColor(0.85f, 0.85f, 1.f));
	if (P == EProof::Unclear) { Say(EStation::Medical, TEXT("I couldn't tell you, Captain. People sound like that for all sorts of reasons."), 0); }
	Tell();
	return P != EProof::Unclear;
}

bool USnareComponent::Accuse()
{
	const AStarshipPawn* S = Us(); if (!S || !S->Systems || !Caller.IsValid() || !Snare.IsOn()) { return false; }
	if (Snare.DeafLeft() > 0.f) { Say(EStation::Operations, TEXT("They're still thinking about the last question, Captain."), 0); return false; }
	if (!Snare.CanAccuse()) { Say(EStation::Operations, TEXT("We've told them that, Captain. We'd need something new to put to them."), 0); return false; }
	S->Systems->ReportAs(TEXT("Captain"), TEXT("\u201cThis has gone on long enough. Whoever is behind that ship, come out where we can see you.\u201d"), FLinearColor(0.75f, 0.9f, 1.f));
	if (Snare.Accuse(Roll(), UShipConductComponent::SkillOf(*S))) { Found(); return true; }
	// (Whichever she is, it is what she would say.)
	S->Systems->ReportAs(Caller->GetDisplayName(), TEXT("\u201cBehind us? There's nobody behind us! There's nobody anywhere! Enterprise, please, we have two hours of air!\u201d"), FLinearColor(1.f, 0.6f, 0.4f));
	return false;
}

void USnareComponent::Swept(AProceduralStarship& Ship)
{
	if (!bOn || !Snare.IsOn() || !Ships.Contains(&Ship)) { return; }
	const AStarshipPawn* S = Us(); const FVector At = S->GetActorTransform().InverseTransformPositionNoScale(Ship.GetActorLocation());
	Say(EStation::Science, TEXT("There! ") + Capital(SlonkWatch::SayBearing(At)) + TEXT(", ") + SlonkWatch::SayRange(At.Size()) + (Ship.bDark ? TEXT(", with everything turned off but her weapons!") : TEXT(": that echo's a ship, and she's cloaked!")));
	Snare.Show(); Found();
}

// ---------------------------------------------------------------------------------------------------------------------
// The probe

USnareComponent::EProbeTo USnareComponent::ProbeGoes(AProceduralStarship*& OutShip, APlanetBody*& OutWorld, AActor*& OutThing, AActor* To) const
{
	OutShip = nullptr; OutWorld = nullptr; OutThing = nullptr;
	const AStarshipPawn* S = Us(); if (!S) { return EProbeTo::Nowhere; }
	// What we have our eye on, if it is a ship; whoever calls; where somebody may be lying; and otherwise round whatever is near.
	const double Reach = 5.0e9; AActor* const Locked = S->Weapons ? S->Weapons->LockedTarget.Get() : nullptr; const AStarshipHUD* H = Display();
	// (It goes where it is told to, if it is told.)
	if (To)
	{
		const double Off = FVector::Dist(To->GetActorLocation(), S->GetActorLocation());
		if (S->Readings && S->Readings->Find(To)) { OutThing = Off < Reach * 2.0 ? To : nullptr; return OutThing ? EProbeTo::Thing : EProbeTo::Nowhere; }
		if (APlanetBody* W = Cast<APlanetBody>(To)) { OutWorld = Off - W->GetRadiusCm() < Reach ? W : nullptr; return OutWorld ? EProbeTo::World : EProbeTo::Nowhere; }
		OutShip = Off < Reach ? Cast<AProceduralStarship>(To) : nullptr; return OutShip ? EProbeTo::Ship : EProbeTo::Nowhere;
	}
	auto IsOurs = [&](AActor* A) { return A && S->Readings && S->Readings->Find(A) && FVector::Dist(A->GetActorLocation(), S->GetActorLocation()) < Reach * 2.0; };
	if (IsOurs(Locked)) { OutThing = Locked; return EProbeTo::Thing; }
	AProceduralStarship* On = Cast<AProceduralStarship>(Locked);
	if (!On && IsWaiting()) { On = Caller.Get(); }
	const bool bWake = IsWaiting() && Snare.GetKind() == EKind::Shadow && Snare.Suspicion() > 0.f;
	if (On && FVector::Dist(On->GetActorLocation(), S->GetActorLocation()) < 5.0e9) { OutShip = On; return EProbeTo::Ship; }
	if (bWake) { return EProbeTo::Wake; }
	for (AActor* A : { H ? H->NavTarget.Get() : nullptr, S->Readings ? S->Readings->OnMind() : nullptr }) { if (IsOurs(A) && !IsWaiting() && (A == (H ? H->NavTarget.Get() : nullptr) || UReadingsComponent::IsUnknown(S, A))) { OutThing = A; return EProbeTo::Thing; } }
	OutWorld = IsWaiting() && World.IsValid() ? World.Get() : WorldNear();
	return OutWorld ? EProbeTo::World : EProbeTo::Nowhere;
}

FString USnareComponent::ProbeText(AActor* To) const
{
	AProceduralStarship* Ship; APlanetBody* W; AActor* Thing;
	switch (ProbeGoes(Ship, W, Thing, To))
	{
	case EProbeTo::Thing: return TEXT("to ") + UReadingsComponent::Called(*Us()->Readings->Find(Thing));
	case EProbeTo::Ship: return TEXT("to ") + UContactWatchComponent::Label(this, Ship);
	case EProbeTo::World: return TEXT("round ") + W->GetDisplayName();
	case EProbeTo::Wake: return TEXT("back along our wake");
	default: return FString();
	}
}

bool USnareComponent::SendProbe(AActor* At)
{
	AStarshipPawn* S = Us(); if (!S || !GetWorld()) { return false; }
	if (Probe.IsValid() || ProbeWait > 0.f) { Say(EStation::Science, Probe.IsValid() ? FString(TEXT("We have one out already, Captain.")) : FString::Printf(TEXT("The next one's being fuelled, Captain. %d seconds."), FMath::CeilToInt(ProbeWait)), 0); return false; }
	if (S->WarpDrive && S->WarpDrive->IsWarpEngaged()) { Say(EStation::Science, TEXT("Not at warp, Captain."), 0); return false; }
	AProceduralStarship* Ship = nullptr; APlanetBody* W = nullptr; AActor* Thing = nullptr;
	const FString Where = ProbeText(At); ProbeTo = ProbeGoes(Ship, W, Thing, At);
	if (ProbeTo == EProbeTo::Nowhere) { Say(EStation::Science, TEXT("There's nothing near enough to send a probe to, Captain."), 0); return false; }
	ProbeFrom = FVector(2.4e4, 0.0, -5.0e3);
	AStarfleetProbe* P = AStarfleetProbe::SpawnProbe(GetWorld(), FTransform(S->GetActorQuat(), S->GetActorTransform().TransformPositionNoScale(ProbeFrom)), EProbeMission::Reconnaissance, FMath::Rand());
	if (!P) { return false; }
	// (Nobody is to lock on to it or run into it.)
	P->Tags.Remove(ASpaceTarget::TargetableTag); P->SetActorEnableCollision(false); P->SetEnginePower(1.f);
	Probe = P; ProbeShip = Ship; ProbeThing = Thing; ProbeWorld = W; ProbeFor = 0.f; bProbeLooked = false; ProbeWait = ProbeReady;
	Say(EStation::Science, FString::Printf(TEXT("Probe away, %s."), *Where), 0);
	return true;
}

void USnareComponent::TickProbe(float Dt)
{
	AStarfleetProbe* P = Probe.Get(); if (!P) { return; }
	const AStarshipPawn* S = Us(); const FVector Here = S->GetActorLocation(), Was = P->GetActorLocation();
	ProbeFor += Dt;
	const float Takes = ProbeTo == EProbeTo::World ? ProbeRoundSeconds : ProbeSeconds;
	const double U = FMath::Clamp(ProbeFor / Takes, 0.f, 1.f), E = U * U * U * (U * (U * 6.0 - 15.0) + 10.0);
	const FVector Start = S->GetActorTransform().TransformPositionNoScale(ProbeFrom);
	FVector To = Was; bool bThere = ProbeFor >= Takes;
	const AProceduralStarship* After = ProbeShip.Get(); const bool bGone = ProbeTo == EProbeTo::Thing ? !ProbeThing.IsValid() : ProbeTo == EProbeTo::Ship && (!After || After->IsDying() || After->IsAway() || After->IsInWarp());
	if (ProbeTo == EProbeTo::World && ProbeWorld.IsValid())
	{
		const FVector Middle = ProbeWorld->GetActorLocation(), Rel = Here - Middle;
		// (Out from under our bow, and into its way round.)
		To = FMath::Lerp(Start, Middle + Round(1.0 - E, Rel, S->GetActorForwardVector(), FMath::Min(ProbeWorld->GetRadiusCm() + 6.0e7, Rel.Size()), 0.0), FMath::Min(1.0, U * 5.0));
	}
	else if (ProbeTo == EProbeTo::Ship && !bGone) { const FVector At = After->GetActorLocation(); To = FMath::Lerp(Start, At + (Here - At).GetSafeNormal() * 2.5e5, E); }
	else if (ProbeTo == EProbeTo::Thing && !bGone) { const FVector At = ProbeThing->GetActorLocation(); const UReadingsComponent::FHeld* H = S->Readings->Find(ProbeThing.Get()); To = FMath::Lerp(Start, At + (Here - At).GetSafeNormal() * ((H ? UReadingsComponent::SizeOf(*H) : 0.0) + 3.0e4), E); }
	else if (ProbeTo == EProbeTo::Wake) { To = S->GetActorTransform().TransformPositionNoScale(FMath::Lerp(ProbeFrom, FVector(-8.0e5, 1.2e5, 8.0e4), E)); }
	else
	{
		if (bGone && !bProbeLooked) { Say(EStation::Science, ProbeTo == EProbeTo::Thing ? TEXT("It's gone, Captain. The probe has nothing left to look at.") : TEXT("She's gone, Captain. The probe has nothing left to look at."), 0); }
		bThere = bProbeLooked = true; ProbeFor = ProbeLasts;
	}
	const FVector Way = To - Was;
	P->SetActorLocationAndRotation(To, Way.Size() > 1.0 ? FQuat::Slerp(P->GetActorQuat(), Way.ToOrientationQuat(), FMath::Min(1.f, Dt * 4.f)) : P->GetActorQuat());
	if (bThere && !bProbeLooked) { bProbeLooked = true; ProbeLooks(); }
	if (ProbeFor >= ProbeLasts) { P->Destroy(); Probe = nullptr; }
}

void USnareComponent::ProbeLooks()
{
	const AStarshipPawn* S = Us();
	if (ProbeTo == EProbeTo::Thing) { if (ProbeThing.IsValid() && S->Readings) { S->Readings->Probed(*ProbeThing); } return; }
	const bool bSnare = IsWaiting();
	auto Kinds = [this]() { const FString K = Ships.Num() > 0 && Ships[0].IsValid() ? SlonkWatch::WithArticle(SlonkWatch::KindOf(*Ships[0])) : FString(TEXT("a ship")); return Ships.Num() > 1 ? K + TEXT(" and another with her") : K; };
	if (ProbeTo == EProbeTo::World && ProbeWorld.IsValid())
	{
		const FString Name = ProbeWorld->GetDisplayName();
		if (bSnare && Snare.GetKind() == EKind::Lurk && World == ProbeWorld)
		{
			Say(EStation::Science, FString::Printf(TEXT("The probe has them, Captain: %s, behind %s, with everything turned off but the weapons."), *Kinds(), *Name));
			Snare.Show(); Found(); return;
		}
		// (And whoever else is on that side of it.)
		for (TActorIterator<AProceduralStarship> It(GetWorld()); It; ++It)
		{
			if (It->Declares() || It->IsAway() || It->IsDying() || !SlonkCloak::CanTrack(*It) || FVector::Dist(It->GetActorLocation(), ProbeWorld->GetActorLocation()) > ProbeWorld->GetRadiusCm() + 5.0e8 || !IsBehind(S->GetActorLocation(), It->GetActorLocation(), ProbeWorld->GetActorLocation(), ProbeWorld->GetRadiusCm())) { continue; }
			if (S->Watch) { S->Watch->NoteScan(*It); }
			Say(EStation::Science, FString::Printf(TEXT("There's %s on the far side of %s, Captain, about her own business."), *SlonkWatch::WithArticle(SlonkWatch::KindOf(**It)), *Name)); return;
		}
		Say(EStation::Science, FString::Printf(TEXT("The probe has been right round %s, Captain. There's nobody there."), *Name), 0); return;
	}
	if (ProbeTo == EProbeTo::Wake)
	{
		if (bSnare && Snare.GetKind() == EKind::Shadow) { Say(EStation::Science, FString::Printf(TEXT("The probe has flown into something that isn't there, Captain: %s, cloaked."), *Kinds())); Snare.Show(); Found(); return; }
		Say(EStation::Science, TEXT("There's nothing in our wake but our wake, Captain."), 0); return;
	}
	if (ProbeTo == EProbeTo::Ship && ProbeShip.IsValid())
	{
		if (bSnare && Caller == ProbeShip)
		{
			Snare.ReadEngines(); Tell();
			if (Snare.MeansHarm()) { Say(EStation::Science, FString::Printf(TEXT("And she isn't alone. The probe has %s, close behind her, lying dark."), *Kinds()), 2); Snare.Show(); Found(); }
			else { Say(EStation::Science, FString::Printf(TEXT("And there's nobody near the %s, Captain. Nobody at all."), *ProbeShip->GetDisplayName()), 0); }
			return;
		}
		if (S->Watch) { S->Watch->NoteScan(ProbeShip.Get()); }
		Say(EStation::Science, FString::Printf(TEXT("The probe is close to her: %s, the %s."), *SlonkWatch::WithArticle(SlonkWatch::KindOf(*ProbeShip)), *ProbeShip->GetDisplayName()), 0);
	}
}
