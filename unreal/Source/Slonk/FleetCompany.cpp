#include "FleetCompany.h"
#include "ContactWatch.h"
#include "EngineUtils.h"
#include "Engine/GameInstance.h"
#include "Fleet.h"
#include "PlanetBody.h"
#include "ShipConduct.h"
#include "ShipSystemsComponent.h"
#include "SpaceVessel.h"
#include "Standing.h"
#include "StarSystem.h"
#include "StarshipPawn.h"
#include "StarshipWeaponsComponent.h"
#include "VesselDesign.h"
#include "WarpDriveComponent.h"

static FString StarAt(UWorld* World, const FVector& At) { const AStarSystem* S = World ? AStarSystem::Nearest(World, At) : nullptr; return S ? S->SystemName : FString(); }

UFleetCompanyComponent::UFleetCompanyComponent() { PrimaryComponentTick.bCanEverTick = true; }

UFleetCompanyComponent* UFleetCompanyComponent::Of(const UObject* Context)
{
	const UContactWatchComponent* W = UContactWatchComponent::Of(Context);
	const AStarshipPawn* P = W ? Cast<AStarshipPawn>(W->GetOwner()) : nullptr;
	return P ? P->Company : nullptr;
}

AStarshipPawn* UFleetCompanyComponent::Us() const { return Cast<AStarshipPawn>(GetOwner()); }

UFleetSubsystem* UFleetCompanyComponent::Fleet() const { return UFleetSubsystem::Get(this); }

const UFleetCompanyComponent::FMember* UFleetCompanyComponent::Find(const AActor* Ship) const { return Ship ? Members.FindByPredicate([Ship](const FMember& M) { return M.Ship.Get() == Ship; }) : nullptr; }

TArray<AActor*> UFleetCompanyComponent::SideOf(const AActor* One)
{
	TArray<AActor*> Out; const UFleetCompanyComponent* C = Of(One);
	// (A craft of ours is of our side.)
	const AStarshipPawn* Pawn = Cast<AStarshipPawn>(One); const bool bCraft = Pawn && Pawn->IsShuttle();
	if (!C || (One != C->GetOwner() && !bCraft && !C->Find(One))) { return Out; }
	Out.Add(C->GetOwner()); if (bCraft) { Out.Add(const_cast<AActor*>(One)); }
	for (const FMember& M : C->Members) { if (M.Ship.IsValid()) { Out.Add(M.Ship.Get()); } }
	return Out;
}

void UFleetCompanyComponent::Speak(const AProceduralStarship& Ship, const FString& Words)
{
	if (!Words.IsEmpty() && Us() && Us()->Systems) { Us()->Systems->ReportAs(Ship.GetDisplayName(), TEXT("\u201c") + Words + TEXT("\u201d"), FLinearColor(0.7f, 0.9f, 1.f)); }
}

// ---------------------------------------------------------------------------------------------------------------------
// Who would come

/** Longer than this at her cruise, and she is not to be thought of as at this star (which out between them is only the nearest). */
static constexpr double FarSeconds = 300.0;

double UFleetCompanyComponent::TripOf(const AProceduralStarship& Ship) const
{
	return FVector::Dist(Ship.GetActorLocation(), GetOwner()->GetActorLocation()) / FMath::Max(UWarpDriveComponent::SpeedForFactor(Ship.CruiseWarpFactor), 1.0);
}

bool UFleetCompanyComponent::InNeed() const
{
	const AStarshipPawn* S = Us();
	return S && ((S->Systems && S->Systems->IsCrippled()) || UnderAttack());
}

bool UFleetCompanyComponent::UnderAttack() const
{
	for (TActorIterator<ASpaceVessel> It(GetWorld()); It; ++It) { if (!It->IsDying() && It->GetPosture() != EVesselPosture::Passive) { return true; } }
	return false;
}

SlonkAid::FAsked UFleetCompanyComponent::Seen(const AProceduralStarship& Ship, bool bNeed) const
{
	SlonkAid::FAsked A; A.bNeed = bNeed;
	A.bHere = !Ship.IsAway() && TripOf(Ship) < FarSeconds && StarAt(GetWorld(), Ship.GetActorLocation()) == StarAt(GetWorld(), GetOwner()->GetActorLocation());
	A.Condition = Ship.Health / FMath::Max(Ship.MaxHealth, 1.f); A.bArmed = !Ship.Conduct || Ship.Conduct->HasFire();
	const UFleetSubsystem* F = Fleet();
	if (const FFleetShip* R = F ? F->Find(Ship.GetDisplayName()) : nullptr)
	{
		A.Task = R->Mission.Task; A.Trouble = R->Mission.Trouble; A.Work = R->Mission.Kind; A.Relation = R->Relation; A.Condition = FMath::Min(A.Condition, R->Condition);
	}
	for (TActorIterator<ASpaceVessel> It(GetWorld()); It && !A.bWrong; ++It) { A.bWrong = *It != &Ship && !It->IsDying() && It->bWeBegan && It->GetPosture() != EVesselPosture::Passive && SlonkPowers::AreTogether(Ship, **It); }
	// (One that is fighting has trouble enough.)
	if (Ship.Conduct && Ship.Conduct->IsEngaged()) { A.Trouble = EFleetTrouble::Hostiles; }
	return A;
}

TArray<UFleetCompanyComponent::FOffer> UFleetCompanyComponent::Offers(bool bNeed) const
{
	TArray<FOffer> Out;
	for (TActorIterator<AProceduralStarship> It(GetWorld()); It; ++It)
	{
		AProceduralStarship& S = **It;
		if (!S.Conduct || S.IsDying() || S.bStays || S.bPassing || Find(&S) || !SlonkDesign::IsFleetClass(S.GetBuiltClass()) || !S.GetDisplayName().StartsWith(TEXT("USS "))) { continue; }
		const SlonkAid::FAsked A = Seen(S, bNeed); if (!A.bHere) { continue; }
		FOffer O; O.Ship = &S; O.Reply = SlonkAid::Ask(A);
		const double Trip = TripOf(S);
		O.Seconds = O.Reply.ReadySeconds + Trip; O.Rank = SlonkAid::Rank(O.Reply, Trip, A.Condition);
		// (Of those who would not come, the nearest speaks for the rest.)
		if (O.Reply.Answer != SlonkAid::EAnswer::Coming) { O.Rank = 1.0e12 + Trip; }
		Out.Add(O);
	}
	Out.Sort([](const FOffer& A, const FOffer& B) { return A.Rank < B.Rank; });
	return Out;
}

bool UFleetCompanyComponent::Call()
{
	AStarshipPawn* S = Us(); if (!S || !S->Systems || S->IsShuttle() || Repeat > 0.f) { return false; }
	Repeat = 4.f;
	const bool bNeed = InNeed();
	S->Systems->Report(EStation::Operations, bNeed ? TEXT("Calling any Starfleet ship that can hear us, Captain.") : TEXT("Asking who is free to join us, Captain."));
	if (Members.Num() >= SlonkAid::Most) { S->Systems->Report(EStation::Operations, TEXT("Everybody who can be spared is with us already.")); return false; }
	const TArray<FOffer> All = Offers(bNeed);
	if (All.Num() == 0) { S->Systems->Report(EStation::Operations, TEXT("Nobody answers, Captain. There's no other Starfleet ship at this star."), FLinearColor(1.f, 0.75f, 0.5f)); return false; }
	return Ask(*All[0].Ship);
}

bool UFleetCompanyComponent::Ask(AProceduralStarship& Ship)
{
	AStarshipPawn* S = Us(); if (!S || !S->Systems || S->IsShuttle() || Find(&Ship)) { return false; }
	const bool bNeed = InNeed(); const SlonkAid::FAsked A = Seen(Ship, bNeed); const SlonkAid::FAidReply R = SlonkAid::Ask(A);
	if (R.Answer == SlonkAid::EAnswer::Coming && Members.Num() >= SlonkAid::Most) { S->Systems->Report(EStation::Operations, TEXT("Starfleet won't spare us another ship, Captain.")); return false; }
	Speak(Ship, SlonkAid::Say(R.Answer, bNeed, Spoken++));
	UE_LOG(LogTemp, Log, TEXT("Company: %s asked%s: answer %d, ready in %.0f s"), *Ship.GetDisplayName(), bNeed ? TEXT(" for help") : TEXT(""), (int32)R.Answer, R.ReadySeconds);
	if (R.Answer != SlonkAid::EAnswer::Coming) { return false; }
	Add(Ship, R, bNeed);
	return true;
}

UFleetCompanyComponent::FMember& UFleetCompanyComponent::Add(AProceduralStarship& Ship, const SlonkAid::FAidReply& Reply, bool bNeed)
{
	FMember& M = Members.AddDefaulted_GetRef();
	M.Ship = &Ship; M.Name = Ship.GetDisplayName(); M.Ready = Reply.ReadySeconds; M.bNeed = bNeed; M.bCouldWarp = Ship.bCanWarp; M.Was = Ship.UniverseOf(Ship.GetActorLocation());
	for (int32 p = 0; p < SlonkAid::Most; ++p) { if (!Members.ContainsByPredicate([&](const FMember& O) { return &O != &M && O.Place == p; })) { M.Place = p; break; } }
	// (She does not take it into her head to go somewhere else.)
	Ship.bCanWarp = false; Ship.Conduct->GoWithUs(true);
	if (UFleetSubsystem* F = Fleet())
	{
		if (const FFleetShip* R = F->Find(M.Name)) { M.bLeftWork = R->Mission.Task == EFleetTask::OnStation || R->Mission.Task == EFleetTask::UnderWay; }
		F->Lend(M.Name, bNeed);
	}
	return M;
}

// ---------------------------------------------------------------------------------------------------------------------
// Coming, and going

FVector UFleetCompanyComponent::Arrival(int32 Place) const
{
	const FVector Here = GetOwner()->GetActorLocation();
	FVector At = Here + GetOwner()->GetActorQuat().RotateVector(UShipConductComponent::PlaceOf(Place).GetSafeNormal()) * 1.5e6;
	for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It)
	{
		const FVector Up = At - It->GetActorLocation(); const double Clear = It->GetRadiusCm() + UShipConductComponent::FloorCm * 1.5;
		if (Up.Size() < Clear) { At = It->GetActorLocation() + Up.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector) * Clear; }
	}
	return At;
}

void UFleetCompanyComponent::Bring(AProceduralStarship& Ship, int32 Place) const
{
	// (To this star, and not to another that we have gone on to since.)
	Ship.WarpToMeet([Company = TWeakObjectPtr<const UFleetCompanyComponent>(this), Place, Star = StarAt(GetWorld(), GetOwner()->GetActorLocation())](FVector& Out)
	{
		const UFleetCompanyComponent* C = Company.Get(); const AStarshipPawn* S = C ? C->Us() : nullptr;
		if (!S || (S->WarpDrive && S->WarpDrive->IsWarpEngaged()) || StarAt(S->GetWorld(), S->GetActorLocation()) != Star) { return false; }
		Out = C->Arrival(Place); return true;
	});
}

void UFleetCompanyComponent::Joined(FMember& M)
{
	AProceduralStarship* S = M.Ship.Get(); if (!S || !S->Conduct) { return; }
	const bool bFirst = !M.bHere;
	M.bHere = true; M.bUnderWay = false; M.Quiet = 0.f;
	if (!bFirst) { return; }
	S->Conduct->Join(SlonkAid::EOrder::WithUs, M.Place);
	if (Us() && Us()->Systems) { Us()->Systems->Report(EStation::Tactical, FString::Printf(TEXT("The %s is with us, Captain."), *M.Name.RightChop(4)), FLinearColor(0.7f, 1.f, 0.8f)); }
	UE_LOG(LogTemp, Log, TEXT("Company: %s is with us, %.0f km off"), *M.Name, FVector::Dist(S->GetActorLocation(), GetOwner()->GetActorLocation()) / 1.0e5);
}

void UFleetCompanyComponent::Release(int32 Index, const FString& Words, bool bGo)
{
	const FMember M = Members[Index]; Members.RemoveAt(Index);
	AProceduralStarship* S = M.Ship.Get();
	UE_LOG(LogTemp, Log, TEXT("Company: %s leaves us%s%s"), *M.Name, bGo ? TEXT("") : TEXT(", and is not going far"), M.bFought ? TEXT("; she fought by us") : TEXT(""));
	if (S && !S->IsDying())
	{
		Speak(*S, Words);
		if (S->Conduct) { S->Conduct->Part(); }
		S->bCanWarp = M.bCouldWarp; S->EndMeet();
		// (Sent away, or too badly hurt to stay, she is not back the next moment because there is still a fight to be seen.)
		Gone.Emplace(S, 180.f);
	}
	else if (S && S->Conduct) { S->Conduct->GoWithUs(false); }
	UFleetSubsystem* F = Fleet();
	const bool bKnown = F && F->GiveBack(M.Name, M.bFought, S && !S->IsDying() ? S->Health / FMath::Max(S->MaxHealth, 1.f) : 0.f, bGo);
	if (!bKnown && bGo && S && !S->IsDying()) { S->WarpTo(S->WorldOf(M.Was)); }
}

SlonkAid::FMark UFleetCompanyComponent::MarkOf(const AProceduralStarship& Friend, const ASpaceVessel& At) const
{
	SlonkAid::FMark K;
	K.bFriend = SlonkPowers::AreTogether(Friend, At); K.bBeaten = At.HadStruck(); K.bWeBegan = At.bWeBegan;
	K.bHostile = UShipConductComponent::IsAtUs(At);
	if (const AProceduralStarship* P = Cast<AProceduralStarship>(&At); P && P->Conduct) { K.bSettled = P->Conduct->IsSettled(); }
	return K;
}

bool UFleetCompanyComponent::Give(AProceduralStarship& Ship, SlonkAid::EOrder Order)
{
	AStarshipPawn* S = Us(); const int32 i = Members.IndexOfByPredicate([&Ship](const FMember& M) { return M.Ship.Get() == &Ship; });
	if (!S || !S->Systems || i == INDEX_NONE || !Ship.Conduct) { return false; }
	if (Order == SlonkAid::EOrder::Go) { Release(i, Members[i].bFought ? TEXT("Glad we were near, Enterprise. Good hunting.") : TEXT("Safe journey, Enterprise.")); return true; }
	// (Told while she is still coming, she can only be told not to.)
	if (!Members[i].bHere) { S->Systems->Report(EStation::Operations, FString::Printf(TEXT("The %s isn't here yet, Captain."), *Members[i].Name.RightChop(4))); return false; }
	if (Order != SlonkAid::EOrder::Attack)
	{
		Ship.Conduct->Give(Order);
		Speak(Ship, Order == SlonkAid::EOrder::Hold ? TEXT("Holding here, Enterprise.") : Order == SlonkAid::EOrder::Cover ? TEXT("We'll keep them off your back.") : TEXT("Right beside you, Enterprise."));
		return true;
	}
	ASpaceVessel* At = S->Weapons ? Cast<ASpaceVessel>(S->Weapons->LockedTarget.Get()) : nullptr;
	if (!At || At->IsDying() || At == &Ship) { S->Systems->Report(EStation::Tactical, TEXT("We've no target for them, Captain.")); return false; }
	const UFleetSubsystem* F = Fleet(); const FFleetShip* R = F ? F->Find(Members[i].Name) : nullptr;
	const SlonkAid::EWill Will = SlonkAid::WillFire(MarkOf(Ship, *At), R ? R->Relation : 0.f);
	if (Will == SlonkAid::EWill::Will && !Ship.Conduct->IsFit(At)) { Speak(Ship, TEXT("We can't get at her from here, Enterprise.")); return false; }
	Speak(Ship, SlonkAid::SayWill(Will, Spoken++));
	if (Will != SlonkAid::EWill::Will) { return false; }
	Ship.Conduct->Give(SlonkAid::EOrder::Attack, At);
	return true;
}

void UFleetCompanyComponent::LookForFriends()
{
	const AStarshipPawn* S = Us(); if (Members.Num() >= SlonkAid::Most || !S || S->IsShuttle()) { return; }
	TArray<const ASpaceVessel*, TInlineAllocator<4>> By;
	for (TActorIterator<ASpaceVessel> It(GetWorld()); It; ++It) { if (!It->IsDying() && It->bHasHitUs && It->GetPosture() != EVesselPosture::Passive) { By.Add(*It); } }
	if (By.Num() == 0) { return; }
	const UFleetSubsystem* F = Fleet();
	for (const FOffer& O : Offers(true))
	{
		AProceduralStarship* V = O.Ship.Get();
		if (!V || O.Reply.Answer != SlonkAid::EAnswer::Coming || V->IsInWarp() || FVector::DistSquared(V->GetActorLocation(), S->GetActorLocation()) > FMath::Square(UShipConductComponent::HelpCm)) { continue; }
		if (Gone.ContainsByPredicate([V](const auto& G) { return G.Key.Get() == V; })) { continue; }
		const FFleetShip* R = F ? F->Find(V->GetDisplayName()) : nullptr;
		// (One of them that she would fire on is enough.)
		if (!By.ContainsByPredicate([&](const ASpaceVessel* B) { return SlonkAid::WillFire(MarkOf(*V, *B), R ? R->Relation : 0.f) == SlonkAid::EWill::Will; })) { continue; }
		// (She is near enough to be with us as soon as she says so.)
		Speak(*V, TEXT("We see it, Enterprise. Coming in."));
		Joined(Add(*V, O.Reply, true));
		return;
	}
}

void UFleetCompanyComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	AStarshipPawn* S = Us(); if (!S || S->IsShuttle() || !GetWorld()) { return; }
	Repeat = FMath::Max(0.f, Repeat - DeltaTime);
	for (FMember& M : Members) { M.Ready = FMath::Max(0.f, M.Ready - DeltaTime); }
	for (int32 i = Gone.Num() - 1; i >= 0; --i) { Gone[i].Value -= DeltaTime; if (Gone[i].Value <= 0.f || !Gone[i].Key.IsValid()) { Gone.RemoveAt(i); } }
	LookTimer += DeltaTime; if (LookTimer < 0.25f) { return; }
	const float Dt = LookTimer; LookTimer = 0.f;
	const bool bAtWarp = S->WarpDrive && S->WarpDrive->IsWarpEngaged(), bOut = bWarp && !bAtWarp; bWarp = bAtWarp;
	const bool bAttacked = UnderAttack(), bCrippled = S->Systems && S->Systems->IsCrippled();
	for (int32 i = Members.Num() - 1; i >= 0; --i)
	{
		FMember& M = Members[i]; AProceduralStarship* V = M.Ship.Get();
		if (V && V->IsDying() && M.bHere)
		{
			S->Systems->Report(EStation::Tactical, FString::Printf(TEXT("We've lost the %s, Captain. %s"), *M.Name.RightChop(4), M.bNeed ? TEXT("She came because we needed her.") : TEXT("She was with us.")), FLinearColor(1.f, 0.5f, 0.4f), EReportGrade::Warning);
			if (UFleetSubsystem* F = Fleet()) { F->LostBesideUs(M.Name); }
			if (V->Conduct) { V->Conduct->GoWithUs(false); }
			UE_LOG(LogTemp, Log, TEXT("Company: %s is lost with us"), *M.Name);
			Members.RemoveAt(i); continue;
		}
		if (!V || V->IsDying() || !V->Conduct) { Release(i, FString(), false); continue; }
		// We have fired on her, or on one of her own.
		if (V->Conduct->IsAboutUs()) { Release(i, FString(), false); continue; }
		const FVector Here = S->GetActorLocation(); const double Off = FVector::Dist(V->GetActorLocation(), Here);
		// At another star: she has her orders, and they are not there. (What is said of it is said when we are out of warp.)
		const bool bComing = V->IsInWarp() || V->IsMeeting(), bBeside = V->Conduct->IsBeside();
		if (!bAtWarp && !bComing && !bBeside && (TripOf(*V) > FarSeconds || StarAt(GetWorld(), V->GetActorLocation()) != StarAt(GetWorld(), Here))) { Release(i, TEXT("You've left us behind, Enterprise. We'll get back to our own work. Safe journey.")); continue; }
		if (!M.bHere)
		{
			if (!M.bUnderWay) { if (M.Ready <= 0.f && !V->IsInWarp() && !bAtWarp) { M.bUnderWay = true; if (Off > 2.0e7) { Bring(*V, M.Place); } } }
			// (We may have gone to warp in the meantime. How far off she is says nothing while she is being brought: we have moved, and she not yet.)
			else if (!V->IsInWarp()) { if (Off > 1.0e8 && !bComing) { if (!bAtWarp) { Bring(*V, M.Place); } } else { Joined(M); } }
			continue;
		}
		const SlonkMind::EMood Mood = V->Conduct->GetMind().GetMood(); const bool bEngaged = V->Conduct->IsEngaged();
		if (bEngaged && Mood == SlonkMind::EMood::Leaving) { Release(i, TEXT("We're badly hurt, Enterprise. We have to break off."), false); continue; }
		// (With nothing to fire she would only be somebody else for us to look after, and she is not mended while she is with us.)
		if (V->Conduct->GetMind().IsSpent() && !V->Conduct->HasFire()) { Release(i, TEXT("We've nothing left to fire, Enterprise. We'd better go and see to it.")); continue; }
		M.bFought = M.bFought || (bEngaged && V->Conduct->GetPostureOf() == EVesselPosture::Firing);
		if (bEngaged) { M.Quiet = 0.f; continue; }
		// We are out of warp somewhere else at this star: she comes after us.
		if (V->Conduct->GetOrder() != SlonkAid::EOrder::Hold && Off > 1.0e8 && !bBeside && !bComing && !bAtWarp && !bOut) { Bring(*V, M.Place); continue; }
		// It is over, and there is work that she left. (One that is crippled is not left alone so soon.)
		M.Quiet = bAttacked ? 0.f : M.Quiet + Dt;
		if (M.bNeed && M.bLeftWork && M.Quiet > (bCrippled ? 600.f : 60.f)) { Release(i, TEXT("If you can manage from here, Enterprise, we left something half done.")); }
	}
	if (bAttacked && !bAtWarp) { LookForFriends(); }
}

FString UFleetCompanyComponent::StateText(const FMember& M) const
{
	const AProceduralStarship* V = M.Ship.Get(); if (!V || !V->Conduct) { return FString(); }
	if (!M.bHere) { return M.bUnderWay ? FString(TEXT("on her way")) : FString::Printf(TEXT("getting under way, %.0f s"), FMath::CeilToFloat(M.Ready)); }
	return V->Conduct->IsEngaged() ? FString(TEXT("fighting")) : V->IsInWarp() || (!V->Conduct->IsBeside() && V->Conduct->GetOrder() != SlonkAid::EOrder::Hold && FVector::DistSquared(V->GetActorLocation(), GetOwner()->GetActorLocation()) > FMath::Square(1.0e8)) ? FString(TEXT("coming after us")) : SlonkAid::Doing(V->Conduct->GetOrder());
}
