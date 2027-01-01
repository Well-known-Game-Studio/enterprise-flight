// Slonk - the helm in a station's harbour. All of it is flown, with the rudder, the thrusters and, through the doors on impulse, the
// drive; the way in is the guidance that a captain flying by hand has on the display. See DockPilot.h.
#include "DockPilot.h"

#include "ContactWatch.h"
#include "CrewSpeech.h"
#include "EngineUtils.h"
#include "GameClock.h"
#include "Engine/GameInstance.h"
#include "Orders.h"
#include "ShipSystemsComponent.h"
#include "SlonkLoadSubsystem.h"
#include "SpaceVessel.h"
#include "Spacedock.h"
#include "StarshipHUD.h"
#include "StarshipMovementComponent.h"
#include "StarshipPawn.h"
#include "StarshipPlayerController.h"
#include "WarpDriveComponent.h"

namespace SlonkPilot
{
	using namespace SlonkDock;
	/** In and out of a cradle and across the apron; between the doors; and out in the open before them (cm/s, and a second a second). */
	constexpr double Gently = 6.0e3, Steadily = 1.5e4, InOpen = 1.5e5, Ease = 1.0e3, Brake = 4.0e3, OpenEase = 1.5e4, DashEase = 2.2e4;
	/** Where the lane begins for a ship that comes to it, and where one that leaves is clear of it (diameters). */
	constexpr double LaneStart = 1.32, Clear = 1.26;
	/** As fast as she may go with so far to go, to stop there. */
	static double ToStop(double Cm, double Most, double Accel) { return FMath::Min(Most, FMath::Sqrt(2.0 * Accel * 0.8 * FMath::Max(Cm, 0.0))); }
	static const FLinearColor Warn(1.f, 0.8f, 0.55f);
}

// ---------------------------------------------------------------------------------------------------------------------
// What an officer makes of the order, and how it comes off

float SlonkDock::DoubtOf(const FCrewMember& M, double Share)
{
	float Recall = 0.f; for (const FCrewMemory& Its : M.Memories) { if (Its.Command == TEXT("DoorRun")) { Recall += Its.Weight; } }
	return 0.55f * M.Facet(ECrewFacet::Discipline) * 0.01f - 0.35f * M.Facet(ECrewFacet::Courage) * 0.01f - 0.45f * M.Trust + 0.35f * M.Stress
		- (M.HasTrait(TEXT("ThrillSeeker")) ? 0.35f : 0.f) - FMath::Clamp(Recall, -0.3f, 0.3f) + 0.25f * (float)FMath::Clamp((Share - 0.25) / 0.75, 0.0, 1.0);
}

SlonkDock::ETakes SlonkDock::TakesIt(const FCrewMember& M, double Share) { const float D = DoubtOf(M, Share); return D < -0.05f ? ETakes::Gladly : D > 0.5f ? ETakes::Refuses : ETakes::Asks; }

EDoorRun SlonkDock::RunOf(float Margin) { return Margin >= 10.f ? EDoorRun::Clean : Margin >= -12.f ? EDoorRun::Close : EDoorRun::Scraped; }

double SlonkDock::RoomOf(float Margin)
{
	// (A clean one is down the middle, wherever that is: more room than there can be.)
	return Margin >= 10.f ? 1.0e4 : Margin >= -12.f ? FMath::Lerp(10.0, 45.0, (Margin + 12.0) / 22.0) : 2.5;
}

// ---------------------------------------------------------------------------------------------------------------------

UDockPilotComponent::UDockPilotComponent() { PrimaryComponentTick.bCanEverTick = false; }

AStarshipPawn* UDockPilotComponent::Ship() const { return Cast<AStarshipPawn>(GetOwner()); }
UCrewRosterSubsystem* UDockPilotComponent::Roster() const { const AStarshipPawn* S = Ship(); return S && S->Systems && !S->IsShuttle() ? S->Systems->GetRoster() : nullptr; }
bool UDockPilotComponent::IsMoored() const { const AStarshipPawn* S = Ship(); return S && S->Movement && S->Movement->bMoored; }

const FCrewMember* UDockPilotComponent::Helmsman() const
{
	const UCrewRosterSubsystem* R = Roster(); if (!R) { return nullptr; }
	if (const FCrewMember* M = Given != INDEX_NONE ? R->Find(Given) : nullptr) { return M; }
	const FOfficer* O = Ship()->Systems->OfficerAt(EStation::Helm); const FCrewMember* M = O && O->OnDuty() ? R->Find(O->RosterId) : nullptr;
	if (!M) { M = R->Second(ECrewDepartment::Helm); } if (M && M->IsFit()) { return M; }
	// (Neither of the two that it should be: whoever is best at it of those who can stand.)
	M = nullptr; for (const FCrewMember& Its : R->GetRoster()) { if (Its.Department == ECrewDepartment::Helm && Its.IsFit() && (!M || Its.Skill(ECrewSkill::Helm) > M->Skill(ECrewSkill::Helm))) { M = &Its; } } return M;
}

const FCrewMember* UDockPilotComponent::Junior() const
{
	// The least practised of those who could be given her: an officer if there is one, and first somebody who never has been.
	const UCrewRosterSubsystem* R = Roster(); if (!R) { return nullptr; }
	const FOfficer* O = Ship()->Systems->OfficerAt(EStation::Helm); const FCrewMember* Best = nullptr; const FCrewMember* Now = Helmsman(); float Least = TNumericLimits<float>::Max();
	for (const FCrewMember& M : R->GetRoster())
	{
		if (M.Department != ECrewDepartment::Helm || !M.IsFit() || M.bHead || &M == Now || (O && O->RosterId == M.Id)) { continue; }
		const bool bHas = M.Memories.ContainsByPredicate([](const FCrewMemory& Its) { return Its.Command == TEXT("TookHerOut"); });
		const float Is = M.Skill(ECrewSkill::Helm) + (M.Rank < ECrewRank::Ensign ? 200.f : 0.f) + (bHas ? 100.f : 0.f) + (M.Activity == ECrewActivity::OnWatch ? 0.f : 50.f);
		if (Is < Least) { Least = Is; Best = &M; }
	}
	return Best;
}

FString UDockPilotComponent::SayJunior(const FCrewMember& M)
{
	const TCHAR* const Rank = M.Rank >= ECrewRank::LtCommander ? TEXT("Commander ") : M.Rank >= ECrewRank::LieutenantJG ? TEXT("Lt. ") : M.Rank == ECrewRank::Ensign ? TEXT("Ensign ") : TEXT("Crewman ");
	const FString Name = M.LastName.IsEmpty() ? M.FirstName : M.LastName; return FString::Printf(TEXT("Let %s%s take her out"), Name.Len() > 8 ? TEXT("") : Rank, *Name);
}

FString UDockPilotComponent::WhyNotJunior(int32 Who) const
{
	if (const FString No = WhyNotOut(); !No.IsEmpty() && Run != ERun::Out) { return No; }
	if (!IsInside() || (IsDashing() && bLined) || Within(*Ship(), *Ship()->Movement->Harbour, NearestPort()).X > SlonkDock::MouthX - 0.02) { return IsInside() && IsDashing() && bLined ? TEXT("She's on her way through, Captain. The next time.") : TEXT("She's past the doors already, Captain. The next time."); }
	if (Who == INDEX_NONE) { return Junior() ? FString() : FString(TEXT("There's nobody else fit to take her, Captain.")); }
	const FCrewMember* M = Roster() ? Roster()->Find(Who) : nullptr; if (!M) { return TEXT("There's nobody of that name aboard, Captain."); }
	return M->Department != ECrewDepartment::Helm ? FString::Printf(TEXT("%s is no helm officer, Captain."), *M->Styled()) : !M->IsFit() ? FString::Printf(TEXT("%s isn't fit for it, Captain."), *M->Styled()) : FString();
}

bool UDockPilotComponent::Learns() const
{
	const FCrewMember* M = Given != INDEX_NONE && Roster() ? Roster()->Find(Given) : nullptr; const FOfficer* O = M ? Ship()->Systems->OfficerAt(EStation::Helm) : nullptr; return M && !M->bHead && !(O && O->RosterId == M->Id);
}

void UDockPilotComponent::Says(const FString& Text) const
{
	const AStarshipPawn* S = Ship(); if (!S || Text.IsEmpty()) { return; }
	const FCrewMember* M = Given != INDEX_NONE && Roster() ? Roster()->Find(Given) : nullptr;
	if (!M) { S->HelmSays(Text); return; }
	if (UCrewSpeech* Voice = UGameInstance::GetSubsystem<UCrewSpeech>(S->GetGameInstance())) { Voice->Speak(*M, Text, false, false, nullptr, true); }
	S->Systems->ReportAs(M->Styled(), Text);
}

void UDockPilotComponent::Control(const FString& Text, const FLinearColor& Color) const
{
	const AStarshipPawn* S = Ship(); if (S && S->Systems && !S->IsShuttle() && Dock.IsValid()) { S->Systems->ReportAs(FString::Printf(TEXT("%s control"), *Dock->GetDisplayName()), TEXT("\u201c") + Text + TEXT("\u201d"), Color); }
}

// ---------------------------------------------------------------------------------------------------------------------
// Where she is

FVector UDockPilotComponent::Within(const AStarshipPawn& Ship, const ASpaceStation& Station, int32 Of) { return Station.SizeCm > 0.f ? SlonkDock::Bearing(Of).UnrotateVector(Station.GetActorTransform().InverseTransformPosition(Ship.GetActorLocation()) / Station.SizeCm) : FVector(10.0, 0.0, 0.0); }
FVector UDockPilotComponent::Local(int32 Of) const { const ASpaceStation* D = Dock.Get(); return D ? Within(*Ship(), *D, Of) : FVector(10.0, 0.0, 0.0); }
FVector UDockPilotComponent::World(const FVector& Q) const { const ASpaceStation* D = Dock.Get(); return D ? D->GetActorTransform().TransformPosition(SlonkDock::LocalPoint(Port, D->SizeCm, Q)) : FVector::ZeroVector; }
FVector UDockPilotComponent::Outward() const { const ASpaceStation* D = Dock.Get(); return D ? D->GetActorQuat().RotateVector(SlonkDock::Bearing(Port).Vector()) : FVector::ForwardVector; }

int32 UDockPilotComponent::NearestPort() const { int32 Best = 0; double Most = -TNumericLimits<double>::Max(); for (int32 i = 0; i < SlonkDock::Ports; ++i) { const double X = Local(i).X; if (X > Most) { Most = X; Best = i; } } return Best; }

ASpaceStation* UDockPilotComponent::NearestDock(const AStarshipPawn& Ship, double MostCm)
{
	ASpaceStation* Best = nullptr; double Least = MostCm;
	for (TActorIterator<ASpaceStation> It(Ship.GetWorld()); It; ++It)
	{
		const double D = FVector::Dist(It->GetActorLocation(), Ship.GetActorLocation()); if (D < Least && It->GetBuiltStyle() == EStationStyle::Spacedock && It->FitsBerths(Ship)) { Least = D; Best = *It; }
	}
	return Best;
}

bool UDockPilotComponent::IsInside() const { const AStarshipPawn* S = Ship(); return S && S->Movement && S->Movement->Harbour.IsValid(); }
bool UDockPilotComponent::IsWithinDoors() const
{
	if (!IsInside() || Ship()->IsShuttle()) { return false; } if (Run == ERun::Out) { return true; }
	double X = -1.0; for (int32 i = 0; i < SlonkDock::Ports; ++i) { X = FMath::Max(X, Within(*Ship(), *Ship()->Movement->Harbour, i).X); } return X < 0.5;
}
void UDockPilotComponent::TakeUpCourse()
{
	AStarshipPawn* S = Ship(); const int32 Mode = ThenMode; const double Km = ThenKm; const float Seconds = ThenSeconds, Warp = ThenWarp; const TWeakObjectPtr<AActor> For = ThenFor; const bool bByKind = S->StandsOffByKind(); Done(); DropCourse(); S->Movement->SetThrottle(0.0); if (Mode == 0) { return; }
	// (For somewhere else by now, it is another leg.)
	AStarshipHUD* H = S->PlayerHUD(); if (H && H->NavTarget != For) { S->ToggleAutopilot(); } else { S->SetAutopilot(Mode, Km, Seconds); S->StandOffByKind(bByKind && Mode == 2); }
	if (Warp >= 1.f && S->AutopilotState == 1) { S->SetAutopilotCruise(Warp); }
}

bool UDockPilotComponent::InTheWay(FVector& Round) const
{
	const AStarshipPawn* S = Ship(); AStarshipHUD* H = S->PlayerHUD(); FNavObject Goal; if (!H || !Dock.IsValid() || !H->GetNavTargetInfo(Goal)) { return false; }
	const FVector C = Dock->GetActorLocation(), P = S->GetActorLocation() - C, To = (Goal.Location - S->GetActorLocation()).GetSafeNormal(); const double D = Dock->SizeCm, T = -FVector::DotProduct(P, To);
	if (T <= 0.0 || P.Size() > 9.0 * D || (P + To * T).Size() > D || T > FVector::Dist(Goal.Location, S->GetActorLocation()) || FVector::Dist(Goal.Location, C) < 1.3 * D) { return false; }
	// Round to the side that it lies on, and rather by the top, for the other entrances have their lanes at the sides. (So much of the one and the other that from anywhere
	// about the station it leads to one place, and from there the goal is in sight, wherever that is: there is no other place for her to hang at.)
	const FVector In = -P.GetSafeNormal(), Up = Dock->GetActorUpVector(); FVector Along = FVector::VectorPlaneProject((Goal.Location - C).GetSafeNormal() + Up * 0.6, In);
	if (Along.Size() < 0.01) { Along = FVector::VectorPlaneProject(Up, In); } if (Along.Size() < 0.01) { Along = Dock->GetActorForwardVector(); } Along.Normalize();
	// (No nearer to the middle of it, on the way there, than one that only goes past.)
	const double A = FMath::Asin(FMath::Min(1.1 * D / FMath::Max(P.Size(), 1.0), 1.0)); Round = S->GetActorLocation() + (In * FMath::Cos(A) + Along * FMath::Sin(A)) * D; return true;
}

bool UDockPilotComponent::Leaves()
{
	AStarshipPawn* S = Ship(); const FString Name = Dock->GetDisplayName(); FNavObject Goal; AStarshipHUD* H = S->PlayerHUD(); const bool bCourse = ThenMode != 0 && H && H->GetNavTargetInfo(Goal) && Goal.Actor != S; if (!bCourse) { DropCourse(); }
	Rolled.Reset(); Given = INDEX_NONE; if (bCourse) { Dash = 0.0; bAround = true; Says(FString::Printf(TEXT("Clear of %s, Captain. On course for %s."), *Name, *Goal.Label)); } return bCourse;
}

FString UDockPilotComponent::SayCourse(const FString& Name) const { FVector Round; return bAround ? FString::Printf(TEXT("Aye%s %s."), InTheWay(Round) ? TEXT(". Round the station, and then for") : TEXT(", making for"), *Name) : FString::Printf(TEXT("Aye. Out%s, and then for %s."), IsDashing() ? TEXT("") : TEXT(" on thrusters"), *Name); }

// ---------------------------------------------------------------------------------------------------------------------
// What can be ordered

ASpaceStation* UDockPilotComponent::DockFor(const AActor* Of) const
{
	const AStarshipPawn* S = Ship(); if (Of) { return const_cast<ASpaceStation*>(Cast<ASpaceStation>(Of)); }
	// (In the harbour of one it is that one, wherever the course is for.)
	if (IsInside()) { return S->Movement->Harbour.Get(); }
	const AStarshipHUD* H = S->PlayerHUD(); ASpaceStation* To = H ? Cast<ASpaceStation>(H->NavTarget.Get()) : nullptr;
	return To && To->GetBuiltStyle() == EStationStyle::Spacedock && To->FitsBerths(*S) ? To : NearestDock(*S, 2.5e10);
}

FString UDockPilotComponent::WhyNotIn(const AActor* Of, bool bSaid) const
{
	const AStarshipPawn* S = Ship(); if (!S || !S->Movement) { return TEXT("She has no helm to answer."); }
	if (S->IsShuttle()) { return TEXT("Not in the shuttle. Bring her in by hand."); }
	const ASpaceStation* To = Cast<ASpaceStation>(Of);
	if (IsMoored()) { return To && To != Dock ? TEXT("We're moored here, Captain. We'd have to leave first.") : TEXT("We're in our berth, Captain."); }
	if (Run == ERun::In && !Strayed() && (!To || To == Dock)) { return TEXT("We're on our way in, Captain."); }
	if (Of && (!To || To->GetBuiltStyle() != EStationStyle::Spacedock)) { return TEXT("There's no berth there that we could go into, Captain."); }
	if (To && !To->FitsBerths(*S)) { return TEXT("She's too long for the berths there, Captain."); }
	if (S->Movement->bLanded) { return TEXT("We're on the ground, Captain."); }
	if (S->WarpDrive && S->WarpDrive->IsWarpEngaged()) { return TEXT("Not at warp, Captain."); }
	if (To && IsInside() && S->Movement->Harbour != To) { return TEXT("We'd have to leave here first, Captain."); }
	if (To) { return FString(); }
	// ("Take us in", and no word of a dock, may be toward whoever is shooting at us.)
	if (!bSaid && S->Watch && S->Watch->IsThreatened()) { return TEXT("Into dock, Captain? Or in toward them?"); }
	if (const ASpaceStation* Its = DockFor(nullptr)) { return Its->FitsBerths(*S) ? FString() : FString(TEXT("She's too long for the berths here, Captain.")); }
	const ASpaceStation* Far = NearestDock(*S); return Far ? FString::Printf(TEXT("There's no dock near us, Captain. The nearest is %s. Say its name, and I'll take her there."), *Far->GetDisplayName()) : FString(TEXT("There's no Spacedock to go into, Captain."));
}

bool UDockPilotComponent::Strayed() const { const AStarshipHUD* H = bByCourse ? Ship()->PlayerHUD() : nullptr; return H && H->NavTarget.Get() != Dock.Get(); }

bool UDockPilotComponent::TakeIn(ASpaceStation& Station, FString& Reply)
{
	AStarshipPawn* S = Ship(); const FString Name = Station.GetDisplayName();
	Begin(ERun::In, Station);
	const double Dist = FVector::Dist(Station.GetActorLocation(), S->GetActorLocation());
	// From further off than she is to be seen from, it is a course first.
	if (Dist > 8.0 * Station.SizeCm)
	{
		AStarshipHUD* H = S->PlayerHUD(); if (!H || !H->SetNavTargetActor(&Station)) { Run = ERun::None; Reply = TEXT("It isn't on the charts, Captain."); return false; }
		bByCourse = true; { TGuardValue<bool> Ours(bOurs, true); S->ToggleAutopilot(); }
		if (S->AutopilotState == 0) { Done(); Reply = TEXT("I can't lay in a course for it, Captain."); return false; }
		Reply = FString::Printf(TEXT("Aye, making for %s. We'll go in when we get there."), *Name); return true;
	}
	Reply = FString::Printf(TEXT("Aye, taking us in to %s."), *Name); return true;
}

FString UDockPilotComponent::WhyNotOut() const
{
	const AStarshipPawn* S = Ship(); if (!S || !S->Movement) { return TEXT("She has no helm to answer."); }
	if (S->IsShuttle()) { return TEXT("Not in the shuttle. Take her out by hand."); }
	if (!IsInside()) { return TEXT("We're not in dock, Captain."); }
	if (Run == ERun::Out) { return TEXT("We're on our way out, Captain."); }
	return FString();
}

bool UDockPilotComponent::TakeOut(FString& Reply, bool bJunior, int32 Who)
{
	AStarshipPawn* S = Ship(); ASpaceStation* At = S->Movement->Harbour.Get(); if (!At) { return false; }
	const FCrewMember* M = bJunior ? (Who != INDEX_NONE && Roster() ? Roster()->Find(Who) : Junior()) : nullptr; if (bJunior && !M) { Reply = TEXT("There's nobody else fit to take her, Captain."); return false; }
	// (Whoever would have her anyway is not given her for the occasion.)
	const FCrewMember* const Now = Helmsman(); const int32 Had = Given; Given = INDEX_NONE; const bool bOwn = M && M == Helmsman(); Given = Had;
	// (What has been ordered of whoever had her, and not been done yet.)
	const double Share = Dash > 0.0 ? Dash : Again > 0.0 ? Again : IsAsked() ? Asked : 0.0;
	if (M && Run == ERun::Out && Dock == At)
	{
		// Under way already, it is only another hand, and where she goes then stands as it was. On how much impulse is for the new one to say something about.
		if (M == Now) { Reply = TEXT("I have her, Captain."); return true; }
		Given = bOwn ? INDEX_NONE : M->Id; Again = Share; Dash = Line = Query = Asked = Off = 0.0; bRolled = bTold = false; Since = 0.f; Reply = FString::Printf(TEXT("%s, you have the helm."), *M->Styled()); return true;
	}
	if (bOwn) { M = nullptr; }
	const bool bWas = IsMoored(); Begin(ERun::Out, *At); Given = M ? M->Id : INDEX_NONE; Again = M ? Share : 0.0;
	if (!M) { Reply = bWas ? TEXT("Clearing moorings. Thrusters ahead, aye.") : TEXT("Taking us out on thrusters, aye."); return true; }
	// (Said by the officer who gives up the chair, and then by the one who has it.)
	Reply = FString::Printf(TEXT("%s, you have the helm."), *M->Styled());
	return true;
}

FString UDockPilotComponent::WhyNotClear() const { return IsMoored() ? FString() : FString(TEXT("We're not moored, Captain.")); }
void UDockPilotComponent::ClearMoorings(FString& Reply) { Let(); bFree = true; Reply = TEXT("All moorings clear, Captain. She's free to move."); }

FString UDockPilotComponent::SayOdds(const FCrewMember& M, double Share) const
{
	const float Is = Roster() ? Roster()->Chance(ECrewSkill::Helm, SlonkDock::DoorDifficulty(Share), { M.Id }) : 1.f;
	return Is >= 0.9f ? FString() : Is >= 0.6f ? FString(TEXT(" I can do it, but it'll be close.")) : FString(TEXT(" I've never flown anything that tight."));
}

// (On her way in there is a wall at the end of it, and nobody would.)
FString UDockPilotComponent::WhyNotImpulse() const { return Run == ERun::In && IsInside() ? FString(TEXT("There's a wall at the far end, Captain. I'll bring her in on thrusters.")) : FString(); }

bool UDockPilotComponent::AskImpulse(double Share, FString& Reply)
{
	AStarshipPawn* S = Ship(); ASpaceStation* At = S->Movement->Harbour.Get(); if (!At || Share <= 0.0) { return false; }
	Share = FMath::Clamp(Share, 0.1, 1.0); Again = 0.0; const FString Says = SlonkOrders::SayShare(Share);
	const FString Aye = Says.Left(1).ToUpper() + Says.Mid(1);
	if (Reply = WhyNotImpulse(); !Reply.IsEmpty()) { return false; }
	if (Dock != At) { Dock = At; Port = NearestPort(); } if (Run == ERun::None) { Port = NearestPort(); }
	// In the doorway it is too late to be anywhere but where she is in it, and it has to wait. It is the same for more of it, or less, when she is away on it.
	const double X = Local(Port).X; if (IsDashing() ? bLined || X > SlonkDock::MouthX - 0.02 : X > SlonkDock::MouthX - 0.02 && X < 0.5)
	{
		if (Run != ERun::Out) { Begin(ERun::Out, *At); } Later = Share; Query = Asked = 0.0; Reply = FString::Printf(TEXT("%s, as soon as we're clear of the doors, Captain."), *Aye); return true;
	}
	const FCrewMember* M = Helmsman();
	const SlonkDock::ETakes Takes = M && X < 0.5 ? SlonkDock::TakesIt(*M, Share) : SlonkDock::ETakes::Gladly;
	// Ordered again while the question stands, it has been answered. (Not if it is more than was asked about: that is another question.)
	if (IsAsked() && M && M->Id == AskedOf && Share <= Asked + 0.01 && Takes != SlonkDock::ETakes::Refuses) { Asked = Share; Insist(Reply); return true; }
	if (Takes == SlonkDock::ETakes::Gladly)
	{
		GoOut(Share); bInsisted = false;
		Reply = (M && M->Trust > 0.4f ? TEXT("I was hoping you'd say that, Captain. ") : TEXT("Aye, Captain. ")) + Aye + TEXT("."); return true;
	}
	Asked = Share; Query = 20.0; AskedOf = M->Id;
	if (Takes == SlonkDock::ETakes::Refuses)
	{
		Query = 0.0; Asked = 0.0;
		Reply = TEXT("No, Captain. Not inside the doors, with everybody aboard. If that's the order, somebody else can have the helm."); return false;
	}
	Reply = (M->Stress > 0.55f ? TEXT("Impulse, Captain? In here?") : TEXT("Captain, regulations are thrusters only inside Spacedock.")) + SayOdds(*M, Share);
	// The captain's answer is offered, as well as waited for.
	if (AStarshipPlayerController* PC = Cast<AStarshipPlayerController>(S->GetController())) { PC->OfferOrders(TEXT("Thrusters only, by regulation"), { SlonkOrders::FOrder(TEXT("dock.insist")), SlonkOrders::FOrder(TEXT("dock.relent")) }); }
	return true;
}

void UDockPilotComponent::Insist(FString& Reply)
{
	const double Share = Asked; if (!IsInside()) { Query = Asked = 0.0; Reply = TEXT("We're out of the dock, Captain."); return; }
	// (Whoever has the helm now was not asked.)
	const FCrewMember* M = Helmsman(); if ((M ? M->Id : INDEX_NONE) != AskedOf || Local(Port).X > SlonkDock::MouthX - 0.02) { Query = Asked = 0.0; AskImpulse(Share, Reply); return; }
	Query = Asked = 0.0; GoOut(Share); bInsisted = true; const FString Says = SlonkOrders::SayShare(Share);
	Reply = (M && M->Trust < 0.f ? TEXT("On your order, Captain. ") : TEXT("Aye, Captain. ")) + Says.Left(1).ToUpper() + Says.Mid(1) + TEXT(".");
}

void UDockPilotComponent::Relent(FString& Reply)
{
	const bool bWas = IsAsked(); Query = Asked = Later = Again = 0.0;
	if (!IsInside() && Run != ERun::In) { Reply = TEXT("We're out of the dock, Captain."); return; }
	// Said of its own accord, it is how she is flown in there.
	if (Run == ERun::In) { Reply = TEXT("Thrusters, aye. That's how I'm bringing her in."); return; }
	if (IsDashing())
	{
		if (const double X = Local(Port).X; X < 0.5 && (bLined || X > SlonkDock::MouthX - 0.02)) { Reply = TEXT("She's in the doors, Captain! Too late for that."); return; }
		Note(); Dash = Line = 0.0; bRolled = false; Reply = TEXT("Thrusters, aye."); return;
	}
	if (UCrewRosterSubsystem* R = bWas ? Roster() : nullptr) { if (const FCrewMember* M = Helmsman(); M && M->Id == AskedOf) { R->NoteHeeded(M->Id); } }
	if (Run != ERun::Out) { FString Its; TakeOut(Its); }
	Reply = bWas ? TEXT("Thrusters, aye. Thank you, Captain.") : TEXT("On thrusters, aye.");
}

void UDockPilotComponent::GoOut(double Share)
{
	AStarshipPawn* S = Ship(); ASpaceStation* At = S->Movement->Harbour.Get(); if (!At) { return; }
	if (Run != ERun::Out) { const int32 Who = Given; Begin(ERun::Out, *At); Given = Who; }
	Dash = Share; Again = 0.0; bRolled = false; if (Local(Port).X >= 0.5) { Line = 0.0; }
}

// ---------------------------------------------------------------------------------------------------------------------
// Begun, and ended

void UDockPilotComponent::Begin(ERun Which, ASpaceStation& Station)
{
	AStarshipPawn* S = Ship(); Note(); S->BelayComeAbout(); S->LeaveHeight(); S->SetOrbitHold(false); S->Movement->EndScriptedFlight();
	if (S->AutopilotState != 0) { S->SetAutopilot(0, 0.0, 0.f); }
	Dock = &Station; Run = Which; Since = 0.f; Still = 0.f; Waited = 0.f; bByCourse = bAsked = bLined = bPast = bTold = bInsisted = bRolled = bFree = bTurnsRound = bAround = bNoted = false; Dash = Asked = Query = Later = Again = Off = 0.0; Strays = 0.f; Given = INDEX_NONE; Away = Line = 0.0; Greeting = -1.f; WasAt.Reset(); DropCourse();
	Way = S->Movement->Velocity; S->Movement->SetThrottle(0.0); Set = 0.0;
	if (Which == ERun::Out) { Port = NearestPort(); Let(); } else { Port = NearestPort(); }
}

void UDockPilotComponent::Let()
{
	AStarshipPawn* S = Ship(); S->Movement->bMoored = false; if (ASpaceStation* D = Dock.Get()) { D->LetOut(*S); }
}

void UDockPilotComponent::Moor(const FString& Say)
{
	AStarshipPawn* S = Ship(); S->Movement->SetThrottle(0.0); S->Movement->Velocity = FVector::ZeroVector; S->Movement->bMoored = true; S->Movement->HarbourLeave = 0.0;
	Run = ERun::None; Way = FVector::ZeroVector; Given = INDEX_NONE; bFree = bPulled = false; Query = Dash = Later = 0.0; Greeting = -1.f;
	if (!Say.IsEmpty()) { Says(Say); }
}

void UDockPilotComponent::Done()
{
	AStarshipPawn* S = Ship(); Run = ERun::None; Given = INDEX_NONE; Query = Dash = Later = Again = Away = 0.0; Strays = 0.f; Way = FVector::ZeroVector; S->Movement->HarbourLeave = 0.0; bByCourse = bAround = bTurnsRound = false;
}

void UDockPilotComponent::Belay()
{
	Query = Asked = 0.0; DropCourse(); if (Run == ERun::None) { return; }
	// (What way she has on her is taken off: she is among walls, or close to them.)
	// (Not when she is past all that, and on her way as fast as she was told to go: then that is how fast she goes.)
	Note(); AStarshipPawn* S = Ship(); const bool bHad = HasHelm(); const double Goes = Away > 0.0 ? Dash : 0.0; Done(); if (bHad) { S->Movement->SetSteeringInput(0.f, 0.f, 0.f); S->Movement->SetThrusterInput(FVector::ZeroVector); S->Movement->SetThrottle(Goes); }
	UE_LOG(LogTemp, Log, TEXT("Dock pilot: belayed"));
}

void UDockPilotComponent::HandTakes() { if (!HasHelm()) { return; } Belay(); Ship()->HelmSays(TEXT("She's yours, Captain.")); }

void UDockPilotComponent::Struck() { if (!HasHelm()) { return; } const FString Text = TEXT("We've touched something, Captain. All stop."); Says(Text); Belay(); Ship()->Movement->SetThrottle(0.0); }

bool UDockPilotComponent::HoldsCourse(int32 Mode, double StandoffKm, float Seconds)
{
	// Out of the harbour first, by thrusters: a course from within it goes through the walls.
	// (On her way to a dock, and now for somewhere else: then it is not for the dock any more.)
	if (Mode != 0 && bByCourse && !bOurs) { Done(); }
	if (Mode == 0 || bByCourse || Ship()->IsShuttle() || (!IsInside() && !HasHelm())) { return false; }
	// (In the open before the doors, and she is the helm's: round the station, if that lies in the way, and then on.)
	if (!IsInside()) { Note(); Run = ERun::Out; bAround = true; bTurnsRound = false; Given = INDEX_NONE; Query = Asked = Dash = Later = Again = Away = 0.0; }
	else if (Run != ERun::Out) { FString Its; if (!TakeOut(Its)) { return false; } }
	const AStarshipHUD* H = Ship()->PlayerHUD(); ThenFor = H ? H->NavTarget.Get() : nullptr; ThenMode = Mode; ThenKm = StandoffKm; ThenSeconds = Seconds; return true;
}

bool UDockPilotComponent::BeginIn(ASpaceStation& Station)
{
	AStarshipPawn* S = Ship(); int32 P = 0, At = 1; if (!S || !S->Movement || !Station.GiveBerth(*S, P, At)) { return false; }
	Dock = &Station; Port = P; Side = At;
	const FQuat Is = FRotationMatrix::MakeFromXZ(-Outward(), Station.GetActorUpVector()).ToQuat();
	S->SetActorLocationAndRotation(World(SlonkDock::Berth(Side)), Is, false, nullptr, ETeleportType::TeleportPhysics);
	Moor(FString()); S->Movement->Harbour = &Station; Greeting = 4.f;
	UE_LOG(LogTemp, Log, TEXT("She lies in bay %d of %s"), Port + 1, *Station.GetDisplayName());
	return true;
}

FString UDockPilotComponent::Doing() const
{
	if (IsMoored()) { return TEXT("MOORED"); }
	if (IsAsked()) { return TEXT("AWAITING YOUR WORD"); }
	if (Run == ERun::In) { return Strayed() ? TEXT("") : bByCourse ? TEXT("MAKING FOR THE DOCK") : TEXT("DOCKING"); }
	return Run == ERun::Out ? (bAround ? TEXT("COMING ABOUT") : IsDashing() ? TEXT("OUT ON IMPULSE") : TEXT("LEAVING DOCK")) : FString();
}

// ---------------------------------------------------------------------------------------------------------------------
// The hands on the helm

void UDockPilotComponent::Steer(const FVector& Nose, double MostDeg)
{
	AStarshipPawn* S = Ship(); UStarshipMovementComponent* M = S->Movement; const FVector F = S->GetActorForwardVector(), R = S->GetActorRightVector(), U = S->GetActorUpVector(), Up = Dock->GetActorUpVector();
	const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(Nose, R), FVector::DotProduct(Nose, F))), Pitch = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(Nose, U), -1.0, 1.0))) * FMath::Max(FMath::Cos(FMath::DegreesToRadians(Yaw)), 0.0);
	const double Roll = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(Up, R), FVector::DotProduct(Up, U)));
	auto In = [MostDeg](double Err, double Rate, double Max) { return (float)(FMath::Clamp(Err * 3.0 - Rate * 0.6, -MostDeg, MostDeg) / FMath::Max(Max, 1.0)); };
	M->SetSteeringInput(In(Pitch, M->AngularVelocity.Pitch, M->MaxPitchRate), In(Yaw, M->AngularVelocity.Yaw, M->MaxYawRate), In(Roll, M->AngularVelocity.Roll, M->MaxRollRate));
}

void UDockPilotComponent::Push(const FVector& Want, double AccelCm, float DeltaTime, double Share)
{
	AStarshipPawn* S = Ship(); UStarshipMovementComponent* M = S->Movement; Way += (Want - Way).GetClampedToMaxSize(AccelCm * DeltaTime);
	FVector B = S->GetActorTransform().InverseTransformVectorNoScale(Way); const double Most = M->ThrusterMaxSpeed; double Th = 0.0; M->HarbourLeave = 0.0;
	// (More than the thrusters have is the drive's: as much of it as is asked for, and held to her pace.)
	if (Share > 0.0 || B.X > Most * 0.98)
	{
		const double Ahead = FMath::Max(B.X, 0.0); M->HarbourLeave = Ahead; const double Its = FMath::Pow(Ahead / M->FullImpulseSpeed, 1.0 / FMath::Max((double)M->ThrottleExponent, 0.1));
		Th = Share > 0.0 && M->Harbour.IsValid() && Ahead > M->HarbourMaxSpeed ? FMath::Max(Share, Its) : Its; if (!(M->Harbour.IsValid() && Ahead <= M->HarbourMaxSpeed)) { B.X = 0.0; } else { Th = 0.0; }
	}
	M->SetThrottle(Th); Set = M->Throttle; M->SetThrusterInput(B / FMath::Max(Most, 1.0)); M->SetVerticalInput(0.f);
}

void UDockPilotComponent::TickMoored(float DeltaTime)
{
	AStarshipPawn* S = Ship(); UStarshipMovementComponent* M = S->Movement;
	// Taken from her berth by no hand of ours (the console): then she is not in it.
	if (!Dock.IsValid() || (Local(Port) - SlonkDock::Berth(Side)).Size() > 0.02) { M->bMoored = false; return; }
	const USlonkLoadSubsystem* Load = USlonkLoadSubsystem::Get(this);
	if (Greeting > 0.f && (!Load || Load->IsInitialLoadDone()))
	{
		Greeting -= DeltaTime;
		if (Greeting <= 0.f) { Says(FString::Printf(TEXT("All decks report ready, Captain. We can leave %s on your word."), *Dock->GetDisplayName())); S->ScreenMessage(TEXT("Click the view for your orders, or say \u201cTake us out\u201d"), FColor::Cyan, 12.f); }
	}
	// (A hand on her does nothing, and that is said, once in a while.)
	Waited = FMath::Max(Waited - DeltaTime, 0.f);
	if (M->bPulled && Waited <= 0.f) { Waited = 12.f; Greeting = 0.f; Says(TEXT("We're still moored, Captain. Shall I take us out?")); S->ScreenMessage(TEXT("Click the view for your orders, or say \u201cTake us out\u201d"), FColor::Cyan, 6.f); }
}

void UDockPilotComponent::Fly(float DeltaTime)
{
	AStarshipPawn* S = Ship(); if (!S || !S->Movement || DeltaTime <= 0.f) { return; } UStarshipMovementComponent* M = S->Movement; const double Took = UGameClockSubsystem::Sim(S, DeltaTime); DeltaTime = FMath::Min(DeltaTime, 0.1f);
	if (Query > 0.0) { Query -= DeltaTime; if (Query <= 0.0) { Asked = 0.0; if (Run == ERun::None) { Says(TEXT("Standing by, Captain.")); } } }
	if (M->bMoored) { TickMoored(DeltaTime); return; }
	if (Run == ERun::None)
	{
		M->HarbourLeave = 0.0; if (!M->Harbour.IsValid()) { Rolled.Reset(); } if (!S->IsPlayerControlled()) { Still = 0.f; return; }
		// Brought alongside by hand and let lie, she is made fast.
		ASpaceStation* At = M->Harbour.Get(); int32 Its = 0; FVector To; bool bThere = false; const int32 Bay = At && !S->IsShuttle() && S->IsPlayerControlled() ? At->DockingGuidance(S, Its, To, bThere) : 0;
		if (Bay <= 0 || !bThere) { bFree = bFree && Bay > 0 && (Dock != At || (Local(Port) - SlonkDock::Berth(Side)).Size() < 0.02); Still = 0.f; return; }
		if (bFree || S->AutopilotState != 0) { return; }
		Dock = At; Port = Bay - 1; Side = Its;
		const bool bLies = M->GetSpeed() < 200.0 && FMath::IsNearlyZero(M->Throttle, 0.001) && M->LastThrusterInput.IsNearlyZero(0.05) && M->LastSteeringInput.IsNearlyZero(0.05) && FMath::IsNearlyZero(M->LastVerticalInput, 0.05f) && FMath::Abs(FVector::DotProduct(S->GetActorForwardVector(), Outward())) > 0.995;
		Still = bLies ? Still + DeltaTime : 0.f; if (Still > 3.f) { Still = 0.f; Moor(TEXT("Alongside, Captain. Moorings secured.")); }
		return;
	}
	if (!Dock.IsValid()) { Belay(); return; }
	Since += DeltaTime;
	if (bByCourse)
	{
		if (S->AutopilotState != 0)
		{
			// (Another course has been laid in, and she is flown by that one. It may only have been looked at in passing.)
			Strays = Strayed() ? Strays + DeltaTime : 0.f; if (Strays > 3.f) { const AActor* To = S->PlayerHUD()->NavTarget.Get(); Done(); if (To) { Says(FString::Printf(TEXT("We're for %s now, Captain, and not into dock."), *SlonkOrders::Named(*S, To))); } return; }
			if (Strays <= 0.f) { Stand = S->GetAutopilotStandoff(); } return;
		}
		// (The leg is over. Somebody has called it off, or it was as near as one at warp goes, and there is another to fly; or there she is, and goes on in.)
		const double Dist = FVector::Dist(Dock->GetActorLocation(), S->GetActorLocation()); const bool bArrived = Dist - Stand <= FMath::Max(2.0e5, Stand * 0.011);
		if (!bArrived && Dist > 2.0 * Dock->SizeCm) { Done(); return; }
		if (Dist > 9.0 * Dock->SizeCm) { if (Strayed()) { Done(); return; } { TGuardValue<bool> Ours(bOurs, true); S->ToggleAutopilot(); } if (S->AutopilotState == 0 || S->GetAutopilotStandoff() >= Stand) { Done(); } return; }
		bByCourse = false; Since = 0.f; Way = M->Velocity; M->SetThrottle(0.0); Set = 0.0; Port = NearestPort(); Says(FString::Printf(TEXT("%s ahead, Captain. Taking us in."), *Dock->GetDisplayName()));
	}
	// (Carried off somewhere by no hand of ours: further in one frame than any way that she has on her could take her.)
	const FVector Lies = S->GetActorLocation() - Dock->GetActorLocation(); const bool bCarried = WasAt.IsSet() && FVector::Dist(Lies, *WasAt) > 2.0 * Dock->SizeCm + 4.0 * FMath::Max(Way.Size(), M->GetSpeed()) * Took; WasAt = Lies; if (bCarried) { Belay(); M->SetThrottle(0.0); return; }
	// (The throttle is where we left it, or somebody has had a hand on it. So has who began a course, a turn or an orbit: those give us up themselves.)
	if (!FMath::IsNearlyEqual(M->Throttle, Set, 1.0e-4)) { const double Theirs = M->Throttle; HandTakes(); M->SetThrottle(Theirs); return; }
	if (S->AutopilotState != 0 || M->bOrbitHold || M->bLanded || M->IsGliding() || M->IsCruising() || (S->WarpDrive && S->WarpDrive->IsWarpEngaged())) { Belay(); return; }
	if (Run == ERun::In) { FlyIn(DeltaTime); } else { FlyOut(DeltaTime); }
}

// ---------------------------------------------------------------------------------------------------------------------
// In

void UDockPilotComponent::FlyIn(float DeltaTime)
{
	using namespace SlonkPilot;
	AStarshipPawn* S = Ship(); const double D = Dock->SizeCm; const FVector Here = S->GetActorLocation(); FVector Q = Local(Port);
	// Who has come in by another entrance than the one that we were making for (or was in it when the order came) goes on by that one.
	const bool bLane = Q.X < LaneStart + 0.01 && Q.X > 0.15 && FMath::Abs(Q.Y) < 0.1 && FMath::Abs(Q.Z - Mid) < 0.06;
	FVector To = World(FVector(LaneStart, 0.0, Mid)), Nose = -Outward(); double Most = InOpen, Accel = OpenEase;
	if (!bLane)
	{
		// Round it, never through it: first out from under the crown or off its shoulder, then round to the entrance, then to the lane's beginning.
		const double R = Q.Size2D(), Az = FMath::RadiansToDegrees(FMath::Atan2(Q.Y, Q.X));
		FVector Next(LaneStart, 0.0, Mid);
		if (R < 1.25 && R > 1.0e-3) { Next = FVector(Q.X / R * 1.4, Q.Y / R * 1.4, Q.Z); }
		else if (FMath::Abs(Az) > 50.0) { const double A = FMath::DegreesToRadians(Az - FMath::Sign(Az) * 45.0); Next = FVector(FMath::Cos(A) * 1.5, FMath::Sin(A) * 1.5, Mid); }
		To = World(Next); const double Left = FVector::Dist(To, Here); const bool bLast = Next.Y == 0.0;
		Nose = Left > 0.15 * D ? (To - Here).GetSafeNormal() : Nose;
		// (Round a corner she need not stop for it.)
		const double V = FMath::Max(ToStop(Left, InOpen, OpenEase), bLast ? 0.0 : Steadily); const double Off1 = FVector::DotProduct(S->GetActorForwardVector(), Nose);
		// (She may have come here fast, by a course or under the captain's own hand: that is taken off her at once, before it has taken her into the station.)
		const FVector Goes = (To - Here).GetSafeNormal(); const double Has = Way.Size(); const bool bFast = Has > InOpen * 1.02 || (Has > 2.0e4 && FVector::DotProduct(Way, Goes) < 0.5 * Has);
		if (bFast) { Steer(Nose, 18.0); Push(FVector::ZeroVector, FMath::Max(5.0e4, Has * 4.0), DeltaTime); return; }
		Steer(Nose, 18.0); Push(Goes * (Off1 > 0.7 ? V : FMath::Min(V, 1.0e4)), Accel, DeltaTime);
		if (bLast && Left < 0.03 * D) { bLined = true; }
		return;
	}
	// In the doorway, or near it, with her nose out: there is no room to turn there. Out of it first.
	const double Facing = FVector::DotProduct(S->GetActorForwardVector(), -Outward());
	if (Q.X > ApronX + 0.008 && Q.X < 0.62 && Facing < 0.9) { bTurnsRound = true; }
	if (bTurnsRound)
	{
		if (Q.X < ApronX + 0.006 || (Q.X > 0.64 && Facing > 0.9997)) { bTurnsRound = false; }
		else
		{
			// (Hardly in it yet, she backs off to the apron, and turns there.)
			const bool bBack = Q.X < 0.37, bFar = Q.X > 0.66; const FVector Next = World(FVector(bBack ? ApronX : FMath::Max(Q.X, 0.7), bBack ? Q.Y : 0.0, Mid)); const double Left = FVector::Dist(Next, Here); Dock->TurnBack(*S);
			Steer(bFar ? -Outward() : Outward(), 14.0); Push((Next - Here).GetSafeNormal() * (bFar ? 0.0 : ToStop(Left, bBack ? Gently : Steadily, Brake * 0.5)), Brake, DeltaTime); return;
		}
	}
	// In the lane, by the station's own guidance. (She may have been on her way out.)
	Dock->TurnBack(*S);
	int32 Its = 0; bool bThere = false; FVector Mark; const int32 Bay = Dock->DockingGuidance(S, Its, Mark, bThere); Most = Steadily; Accel = Ease;
	if (Bay > 0) { if (Bay - 1 != Port) { Port = Bay - 1; Q = Local(Port); } Side = Its; To = Mark; if (!bTold) { bTold = true; Control(FString::Printf(TEXT("Enterprise, bay %d is yours. Thrusters only inside the doors, please."), Bay)); } }
	else if (Bay < 0 || (Q.X > 1.15 && Dock->ServiceComesAbout(Port)))
	{
		// (A vessel that comes about before the doors takes all the room there is to 1.17: outside of that while she does.)
		To = World(FVector(Dock->ServiceComesAbout(Port) ? FMath::Clamp(Q.X, 1.215, LaneStart) : FMath::Clamp(Q.X, 1.08, 1.2), 0.0, Mid));
		if (!bAsked) { bAsked = true; Says(TEXT("There's a ship in the channel, Captain. Lying off until it's clear.")); }
	}
	else { To = World(FVector(0.8, 0.0, Mid)); }
	// (The guidance cuts the corner of the apron. She is long, and has the wall close behind her: first in to the middle of it, and then across.)
	if (Bay > 0 && Q.X > CradleEnd) { const double AtX = SlonkDock::Bearing(Port).UnrotateVector(Dock->GetActorTransform().InverseTransformPosition(To) / D).X; if (FMath::IsNearlyEqual(AtX, TransferX, 0.001)) { To = World(FVector(ApronX, Q.X > ApronX + 0.003 ? 0.0 : Side * BerthY, Mid)); } }
	if (Q.X < TransferX + 0.02) { Most = Gently; }
	const double Left = FVector::Dist(To, Here); const FVector Goes = (To - Here).GetSafeNormal();
	const bool bNosed = FVector::DotProduct(S->GetActorForwardVector(), -Outward()) > 0.9997;
	// (To the middle of the lane first, where she is not in it; and not in among the cradles till she is straight.)
	const bool bStraight = bNosed || Q.X > 0.6;
	Steer(-Outward(), 14.0); Push(Goes * (bStraight ? ToStop(Left, Most, Brake * 0.5) : 0.0), Way.SizeSquared() > FMath::Square(ToStop(Left, Most, Brake * 0.5)) ? Brake : Accel, DeltaTime);
	if (bThere && bNosed && Way.Size() < 300.0 && S->Movement->AngularVelocity.Euler().Size() < 0.5) { Moor(FString::Printf(TEXT("We're alongside in bay %d, Captain. Moorings secured."), Port + 1)); }
}

// ---------------------------------------------------------------------------------------------------------------------
// Out

void UDockPilotComponent::FlyOut(float DeltaTime)
{
	using namespace SlonkPilot;
	AStarshipPawn* S = Ship(); UCrewRosterSubsystem* R = Roster(); const double D = Dock->SizeCm; const FVector Here = S->GetActorLocation(), Q = Local(Port), Out = Outward();
	if (bAround)
	{
		// Her course is through the station: round it, till it is not. (And so near it she is not given to the autopilot with her nose somewhere else: that turns her with way on her.)
		FVector To; const bool bRound = InTheWay(To); AStarshipHUD* H = S->PlayerHUD(); FNavObject Goal; if (ThenMode == 0 || !H || !H->GetNavTargetInfo(Goal)) { TakeUpCourse(); return; } if (!bRound) { To = Goal.Location; }
		const FVector Goes = (To - Here).GetSafeNormal(), From = Here - Dock->GetActorLocation(), Off1 = From.GetSafeNormal(), F = S->GetActorForwardVector(); const double Bow = FVector::DotProduct(F, Goes), Has = Way.Size();
		// (With her stern to it, as she comes out of it, there is no way to turn that is toward it.)
		if (!bRound && !IsInside() && (Bow > 0.94 || From.Size() > 9.0 * D || FVector::DotProduct(F, Off1) > 0.85)) { TakeUpCourse(); return; }
		// (What way she has on her toward the walls is taken off her harder than she gathers it.)
		Steer(Goes, 18.0); Push(Bow > 0.7 ? Goes * InOpen : Off1 * 1.0e4, FVector::DotProduct(Way, Bow > 0.7 ? Goes : Off1) < 0.9 * Has ? FMath::Max(5.0e4, Has) : OpenEase, DeltaTime); return;
	}
	if (Away > 0.0)
	{
		// Past the harbour: on as she was told to, and no faster than she can be seen to go.
		Away += DeltaTime; const double From = FMath::Pow(FMath::Max(Way.Size(), 1.0e4) / S->Movement->FullImpulseSpeed, 1.0 / FMath::Max((double)S->Movement->ThrottleExponent, 0.1));
		S->Movement->HarbourLeave = 0.0; S->Movement->SetThrottle(FMath::Lerp(From, Dash, FMath::Min((Away - DeltaTime) / 4.0, 1.0))); Set = S->Movement->Throttle; Steer(Out, 10.0);
		if (Away > 4.0) { Done(); } return;
	}
	if ((Given != INDEX_NONE || Again > 0.0) && !bTold && Since > 1.5f) { bTold = true; const FCrewMember* M = Helmsman(); if (Again > 0.0) { const double Share = Again; Again = 0.0; FString Its; AskImpulse(Share, Its); Says(Its); } else { Says(M && M->Trust > 0.25f && Learns() ? TEXT("Me, Captain? Aye! Thrusters ahead.") : TEXT("Aye, Captain. Thrusters ahead.")); } }
	if (!bAsked && Since > 3.f) { bAsked = true; if (Q.X < 0.45) { Control(TEXT("Enterprise, you're cleared to depart. The doors are opening.")); } }
	// (What was ordered in the doorway. The doors have been gone through on thrusters, and nobody has anything to say about it.)
	if (Later > 0.0 && Dash <= 0.0 && Q.X >= 0.5) { Dash = Later; Later = 0.0; Line = 0.0; bRolled = false; bLined = true; }
	// (Who is in a hurry does not bring her quite to the middle. How far off it is settled as it begins: the officer's hand, their nerves, and a bridge that works together or does not.)
	if (Dash > 0.0 && !bRolled && Q.X < MouthX - 0.02) { Settle(Q.Y); if (bLined && FMath::Abs(Q.Y - Line) > 0.003) { bLined = false; } }
	if (bLined && Dash > 0.0) { FlyDash(Q, DeltaTime); return; }
	// (Bow out already, she needs no room to turn.)
	const double Bow = FVector::DotProduct(S->GetActorForwardVector(), Out); const bool bOut = Bow > 0.9994;
	if (!bLined)
	{
		// The moorings take a moment to let go.
		if (Since < 2.5f && Q.X < TransferX - 0.02) { Push(FVector::ZeroVector, Brake, DeltaTime); return; }
		// Out of the cradle, across the apron, and about where there is room for it: outside, if she is by the doors already.
		const bool bIn = Q.X < 0.345; const double X = !bIn ? (bOut ? Q.X : FMath::Max(Q.X, 0.56)) : ApronX, Y = bIn && Dash > 0.0 ? Line : 0.0; const bool bCross = Q.X > X - 0.003 && (!bIn || Q.X < X + 0.003);
		const FVector Next(X, bCross || !bIn ? Y : Q.Y, Mid); const FVector To = World(Next); const double Left = FVector::Dist(To, Here);
		const bool bTurns = FMath::Abs(Q.Y - Y) < 0.02 && Q.X > X - 0.003; Steer(bTurns || Bow > 0.0 ? Out : -Out, 14.0);
		// (Round a corner what way she has on her the old way is taken off her as hard as she brakes, or she is carried past it.)
		const FVector Goes = (To - Here).GetSafeNormal(); const double V = ToStop(Left, Gently, Brake * 0.5), Has = Way.Size(); Push(Goes * V, Has > V || FVector::DotProduct(Way, Goes) < 0.9 * Has ? Brake : Ease, DeltaTime);
		const bool bDoors = Q.X > 0.47 || Dock->DoorsOf(Port) >= 1.0;
		// (A junior, or anybody: on the line, still, and the doors wide.)
		if (bOut && bCross && FMath::Abs(Q.Y - Y) < 0.0012 && FMath::Abs(Q.Z - Mid) < 0.004 && bDoors) { bLined = true; }
		return;
	}
	// Ahead, on the line; whoever is new to it is a little off, and comes back.
	if (Given != INDEX_NONE && !bRolled && R && Q.X < 0.5) { bRolled = true; const FCrewCheck Is = R->Check(ECrewSkill::Helm, 28.f, { Given }); Margin = Is.Margin; Off = Margin >= 15.f ? 0.0 : FMath::Lerp(0.0025, 0.008, FMath::Clamp((15.0 - Margin) / 30.0, 0.0, 1.0)) * (Given % 2 ? 1.0 : -1.0); }
	const double Y = Off * (FMath::SmoothStep(0.33, 0.42, Q.X) - FMath::SmoothStep(0.44, 0.7, Q.X)) ; const double Aside = FMath::Clamp((Y - Q.Y) * D * 0.5, -1.5e3, 1.5e3), Lift = FMath::Clamp((Mid - Q.Z) * D * 0.5, -1.5e3, 1.5e3);
	const FVector Across = Dock->GetActorQuat().RotateVector(SlonkDock::Bearing(Port).RotateVector(FVector::YAxisVector)); const double On = FMath::Min(Steadily, S->Movement->ThrusterMaxSpeed * 0.9);
	Steer((Out + Across * (Aside / On)).GetSafeNormal(), 10.0); Push(Out * On + Across * Aside + Dock->GetActorUpVector() * Lift, Way.Size() > On * 1.2 ? 5.0e4 : Ease * 1.3, DeltaTime);
	if (!bPast && Q.X > 0.47) { bPast = true; if (Given != INDEX_NONE) { Says(Off == 0.0 ? TEXT("Clear of the doors, Captain. Thank you.") : TEXT("Clear of the doors. Sorry about the wobble, Captain.")); if (R && Learns()) { R->NoteTookHerOut(Given, Off == 0.0); } } }
	if (Q.X > Clear)
	{
		// (Somebody who was given her for it gives her back.)
		const FString Name = Dock->GetDisplayName(); if (Leaves()) { return; }
		Says(FString::Printf(TEXT("We're clear of %s, Captain. All stop."), *Name)); TakeUpCourse();
	}
}

void UDockPilotComponent::Settle(double From)
{
	AStarshipPawn* S = Ship(); UCrewRosterSubsystem* R = Roster(); const FCrewMember* M = Helmsman(); bRolled = true; bPast = bNoted = false; Margin = 40.f;
	// (Called off and ordered again, it is the same hand on the same doors: only more is asked of it, or less.)
	if (const TPair<double, float>* Was = M ? Rolled.Find(M->Id) : nullptr) { Margin = Was->Value + SlonkDock::DoorDifficulty(Was->Key) - SlonkDock::DoorDifficulty(Dash); }
	else if (R && M) { const FCrewCheck Is = R->Check(ECrewSkill::Helm, SlonkDock::DoorDifficulty(Dash), { M->Id }, (R->Cohesion() - 0.5f) * 12.f); Margin = Is.Margin; Rolled.Add(M->Id, TPair<double, float>(Dash, Margin)); UE_LOG(LogTemp, Log, TEXT("Through the doors on %.2f impulse: %s"), Dash, *Is.Summary); }
	if (MarginForTest.IsSet()) { Margin = MarginForTest.GetValue(); }
	// (On the side that she comes from: so far off the middle that no more room is left beside her than that.)
	Line = FMath::Max(SlonkDock::MouthHalf * Dock->SizeCm - S->ShipWidthMeters * 50.0 - SlonkDock::RoomOf(Margin) * 100.0, 0.0) / Dock->SizeCm * (From < 0.0 ? -1.0 : 1.0);
}

void UDockPilotComponent::Note()
{
	// Once, and whatever becomes of her after it: she has been through the doors by then, or has struck one.
	if (Dash <= 0.0 || !bRolled || !bPast || bNoted || !Dock.IsValid()) { return; }
	bNoted = true; const EDoorRun Is = SlonkDock::RunOf(Margin); const FCrewMember* M = Helmsman(); UCrewRosterSubsystem* R = Roster();
	Control(Is == EDoorRun::Scraped ? TEXT("Enterprise, you have struck my doors! That's going to Starfleet Command.") : TEXT("Enterprise, that was impulse inside my doors! It goes in the log, Captain."), SlonkPilot::Warn);
	if (!R) { return; }
	FDoorRun Its; Its.Share = (float)Dash; Its.Result = Is; Its.bInsisted = bInsisted; Its.Helm = M ? M->Id : INDEX_NONE; R->NoteDoorRun(Its); if (Learns()) { R->NoteTookHerOut(Given, Is == EDoorRun::Clean); }
}

void UDockPilotComponent::FlyDash(const FVector& Q, float DeltaTime)
{
	using namespace SlonkPilot;
	AStarshipPawn* S = Ship(); const double D = Dock->SizeCm; const FVector Out = Outward();
	const FVector Across = Dock->GetActorQuat().RotateVector(SlonkDock::Bearing(Port).RotateVector(FVector::YAxisVector)); const bool bDoors = Q.X < 0.5;
	if (!bRolled && bDoors) { Settle(Q.Y); Line = Q.Y; }
	// Straight through, on the line that she came about on; and back to the middle of the lane when she is past them.
	const double Step = 0.004, Y = Line * (1.0 - FMath::SmoothStep(0.49, 0.85, Q.X)), Lean = Line * (1.0 - FMath::SmoothStep(0.49, 0.85, Q.X + Step)) - Y;
	const double Goes = FMath::Min(FMath::Max(FVector::DotProduct(Way, Out), 0.0) + DashEase * (1.0 + 2.5 * FMath::Clamp((Dash - 0.25) / 0.75, 0.0, 1.0)) * DeltaTime, DashSpeed(Dash)), Aside = Lean / Step * Goes + (Y - Q.Y) * D * 2.5, Lift = (Mid - Q.Z) * D * 1.5;
	Way = Out * Goes + Across * Aside + Dock->GetActorUpVector() * Lift; Steer((Out + Across * FMath::Clamp(0.45 * Lean / Step, -0.25, 0.25)).GetSafeNormal(), 28.0); Push(Way, 0.0, DeltaTime, Dash);
	const EDoorRun Is = RunOf(Margin);
	if (!bPast && Q.X > MouthX + 0.02)
	{
		bPast = true; S->AddCameraShake(Is == EDoorRun::Scraped ? 1.f : Is == EDoorRun::Close ? 0.35f : 0.12f);
		if (bRolled && Is == EDoorRun::Scraped) { S->Graze(1.5f + 3.f * (float)Dash); }
	}
	if (bRolled && !bNoted && Q.X > 0.52)
	{
		Says(Is == EDoorRun::Clean ? TEXT("Clear of the doors, Captain. Right down the middle.") : Is == EDoorRun::Close ? TEXT("Clear of the doors. That was nearer than I meant it to be, Captain.") : TEXT("I touched the door, Captain. I'm sorry. We're clear."));
		Note();
	}
	if (Q.X > Clear)
	{
		if (Leaves()) { return; }
		if (!bNoted) { Says(TEXT("Clear of the dock, Captain.")); }
		if (Later > 0.0) { Dash = Later; Later = 0.0; } Away = DeltaTime;
	}
}
