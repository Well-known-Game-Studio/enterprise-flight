// Slonk - what the helm does in a fight: throws her about so that they miss (evasive), finds a way out of it (breaks off), and what is
// to be known for it: who is at us, which of our shields is the strongest, and what there is to get behind. The places that are kept,
// the strongest side to her and a moon between us, are in HelmPlaces.cpp. Design in docs/orders-design.md, 4.
#include "StarshipPawn.h"
#include "CloakContact.h"
#include "Components/BoxComponent.h"
#include "ContactWatch.h"
#include "DockPilot.h"
#include "EngineUtils.h"
#include "PhotonTorpedo.h"
#include "PlanetBody.h"
#include "ShieldComponent.h"
#include "ShipConduct.h"
#include "ShipSystemsComponent.h"
#include "SpaceVessel.h"
#include "StarBody.h"
#include "StarshipMovementComponent.h"
#include "StarshipWeaponsComponent.h"
#include "WarpDriveComponent.h"

namespace SlonkEvade
{
	/** With nobody at us for so long (seconds) there is nothing to throw her about for. */
	static constexpr float AloneSeconds = 20.f;
	/** She is not thrown further off her course than this, and keeps so much room from whoever is near, and from the ground (cm). */
	static constexpr double MostOff = 8.0e4, Room = 1.2e5, Low = 5.0e5;
	/** With a torpedo so near (seconds) she breaks, and the seeker may lose her. */
	static constexpr double Break = 0.9;
	/** So far she leans into it (degrees). */
	static constexpr float Lean = 14.f;
}

// ---------------------------------------------------------------------------------------------------------------------
// Who is at us, and with what

TArray<AActor*> AStarshipPawn::AllAtUs() const
{
	TArray<AActor*> Out; const FVector Here = GetActorLocation();
	for (TActorIterator<ASpaceVessel> It(GetWorld()); It; ++It)
	{
		if (It->IsDying() || !SlonkCloak::CanTrack(*It)) { continue; }
		// (What she is to us is what she is to the Enterprise. In a shuttle it is who is after the shuttle.)
		if (const AProceduralStarship* S = IsShuttle() ? Cast<AProceduralStarship>(*It) : nullptr) { if (!S->Conduct || !S->Conduct->IsEngaged() || S->Conduct->GetMind().GetMood() != SlonkMind::EMood::Fighting || S->Conduct->GetFoe() != this) { continue; } }
		else if (It->GetPosture() == EVesselPosture::Passive) { continue; }
		// (One who is after us is so however far behind she has been left, till she gives it up herself.)
		if (!It->IsA<AProceduralStarship>() && FVector::DistSquared(It->GetActorLocation(), Here) > FMath::Square(UShipConductComponent::NoticeCm)) { continue; }
		Out.Add(*It);
	}
	return Out;
}

AActor* AStarshipPawn::WhoIsAtUs() const
{
	// (Asked every frame by the helm, and looked for a few times a second; or at once, when she that it was is at us no more.)
	const ASpaceVessel* Was = Cast<ASpaceVessel>(AtUs.Get()); const bool bStill = Was ? Was->GetPosture() != EVesselPosture::Passive && !Was->IsDying() : AtUs.IsExplicitlyNull();
	if (bStill && AtUsSeen != 0 && GFrameCounter - AtUsSeen < 12) { return AtUs.Get(); }
	AtUsSeen = GFrameCounter; AtUs = nullptr; double Best = TNumericLimits<double>::Max();
	for (AActor* A : AllAtUs())
	{
		const double Off = FVector::Dist(A->GetActorLocation(), GetActorLocation()) * (CastChecked<ASpaceVessel>(A)->GetPosture() == EVesselPosture::Firing ? 0.1 : 1.0);
		if (Off < Best) { Best = Off; AtUs = A; }
	}
	return AtUs.Get();
}

bool AStarshipPawn::MeetsBeam(const FVector& From, const FVector& Ray, double Reach, FHitResult& Out) const
{
	if (!CollisionBox) { return false; }
	Out = FHitResult();
	if (CollisionBox->LineTraceComponent(Out, From, From + Ray * Reach, FCollisionQueryParams(SCENE_QUERY_STAT(MeetsBeam), false))) { return true; }
	// (The shields stand well out from her. One that is down lets it by.)
	if (!Shield || ShieldUp <= 0.5f) { return false; }
	const FTransform& Shell = Shield->GetComponentTransform(); const FVector P = Shell.InverseTransformPosition(From), D = Shell.InverseTransformVector(Ray).GetSafeNormal();
	const double Along = P.Dot(D), Disc = Along * Along + 2500.0 - P.SizeSquared();
	if (D.IsNearlyZero() || Disc < 0.0 || Along > 0.0) { return false; }
	const FVector At = Shell.TransformPosition(P - D * (Along + FMath::Sqrt(Disc)));
	if (FVector::DistSquared(At, From) > FMath::Square(Reach) || ShieldFacing[ShieldFacingOf(At)] <= 0.f) { return false; }
	Out.bBlockingHit = true; Out.TraceStart = From; Out.TraceEnd = From + Ray * Reach; Out.ImpactPoint = Out.Location = At; Out.Distance = (float)FVector::Dist(At, From);
	Out.ImpactNormal = Out.Normal = (At - GetActorLocation()).GetSafeNormal(); Out.Component = CollisionBox; Out.HitObjectHandle = FActorInstanceHandle(const_cast<AStarshipPawn*>(this));
	return true;
}

int32 AStarshipPawn::StrongestTo(const AActor* Her) const
{
	float Most = 0.f; for (int32 i = 0; i < 4; ++i) { Most = FMath::Max(Most, ShieldFacing[i]); }
	const FVector To = Her ? GetActorTransform().InverseTransformVectorNoScale(Her->GetActorLocation() - GetActorLocation()).GetSafeNormal() : FVector::ForwardVector;
	// (Of those that are about as good, the one that she is brought round to the soonest.)
	int32 Best = 0; double Nearest = -2.0;
	for (int32 i = 0; i < 4; ++i)
	{
		if (ShieldFacing[i] < Most * 0.85f - 0.5f) { continue; }
		const double On = FVector::DotProduct(To, FRotator(0.0, BearingOfFacing(i), 0.0).Vector()); if (On > Nearest) { Nearest = On; Best = i; }
	}
	return Best;
}

AActor* AStarshipPawn::NearestCover() const
{
	AActor* Best = nullptr; double Least = TNumericLimits<double>::Max();
	auto Look = [&](AActor* A) { const double Off = FVector::Dist(A->GetActorLocation(), GetActorLocation()) - PlaceClearCm(A); if (Off < Least && Off < MostPlaceCm) { Least = Off; Best = A; } };
	for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It) { Look(*It); }
	// (A station stops what is fired at us, but nobody loses us behind one. It will do where there is no world.)
	if (!Best) { for (TActorIterator<ASpaceStation> It(GetWorld()); It; ++It) { Look(*It); } }
	return Best;
}

// ---------------------------------------------------------------------------------------------------------------------
// Evasive

FString AStarshipPawn::WhyNoEvade() const
{
	if (!Movement) { return TEXT("She has no helm to answer."); }
	if (Movement->bLanded) { return TEXT("We're on the ground, Captain."); }
	if (Movement->bMoored) { return TEXT("We're still moored, Captain."); }
	if (Movement->Harbour.IsValid()) { return TEXT("Not in harbour, Captain."); }
	if (WarpDrive && WarpDrive->IsWarpEngaged()) { return TEXT("Not at warp, Captain."); }
	return FString();
}

void AStarshipPawn::Evade(bool bOn)
{
	if (bOn == Evading.bOn || (bOn && !WhyNoEvade().IsEmpty())) { return; }
	if (bOn && EvadeRng.GetInitialSeed() == 0) { EvadeRng.Initialize(FMath::Rand() + 1); }
	// (What she leans is taken off her again when it is over.)
	const float Bank = Evading.Bank, Rate = Evading.BankRate; Evading = FEvade(); Evading.bOn = bOn; Evading.Bank = Bank; Evading.BankRate = Rate;
	OwnAim.Forget(); if (Movement) { Movement->Jink = FVector::ZeroVector; Movement->Lean = 0.f; }
	// (As quick to begin as he is at putting the rudder over.)
	if (bOn) { Evading.Left = FMath::Lerp(0.9f, 0.15f, HelmWits()); }
}

/** Another way to throw her: across the line of fire, which is where the gunner has to find her again; up or down for the most part, for she
 *  is a flat ship; and mostly back from where she was going, for that is the furthest from where he thinks that she will be. */
void AStarshipPawn::Jinks(const FVector& Line, float Wits)
{
	using namespace SlonkEvade;
	const FVector Here = GetActorLocation(), L = GetActorTransform().InverseTransformVectorNoScale(Line).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	FVector J(EvadeRng.FRandRange(-0.45, 0.45), EvadeRng.FRandRange(-0.8, 0.8), EvadeRng.FRandRange(0.35, 1.0) * (EvadeRng.FRand() < 0.5f ? -1.0 : 1.0));
	J -= L * FVector::DotProduct(J, L);
	// (With a ground near under her, or one that she follows, it is from side to side.)
	const AActor* World = Movement->GroundBody.Get(); const double Alt = Movement->AltitudeAGLCm;
	if (World && Alt >= 0.0 && (Alt < Low || bKeepsHeight || Movement->bTerrainFollow))
	{
		const FVector Up = GetActorTransform().InverseTransformVectorNoScale(Here - World->GetActorLocation()).GetSafeNormal(); J -= Up * FVector::DotProduct(J, Up);
	}
	if (J.IsNearlyZero(0.02)) { J = FVector(0.0, EvadeRng.FRand() < 0.5f ? -1.0 : 1.0, 0.0); }
	J /= J.GetAbsMax();
	FVector Way = GetActorTransform().TransformVectorNoScale(J) * Movement->ThrusterMaxSpeed * FMath::Lerp(0.6, 1.0, (double)Wits);
	if (FVector::DotProduct(Way, Evading.Way) > 0.0 && EvadeRng.FRand() < 0.8f) { Way = -Way; }
	// Not further and further off her course; and not into anybody.
	if (Evading.Off.Size() > MostOff && FVector::DotProduct(Way, Evading.Off) > 0.0) { Way = -Way; }
	for (TActorIterator<ASpaceVessel> It(GetWorld()); It; ++It)
	{
		const FVector To = It->GetActorLocation() - Here; const double Off = To.Size();
		if (Off < It->GetBoundingRadiusCm() + Movement->HullExtentCm.X + Room && FVector::DotProduct(Way, To) > 0.0) { Way = FVector::VectorPlaneProject(Way, To / FMath::Max(Off, 1.0)) - To / FMath::Max(Off, 1.0) * Movement->ThrusterMaxSpeed * 0.3; break; }
	}
	Evading.Way = Way; Evading.BankTo = (float)FMath::Clamp(FVector::DotProduct(Way, GetActorRightVector()) / Movement->ThrusterMaxSpeed, -1.0, 1.0) * Lean;
	// (A good hand goes again when the gunner has just found her. A poor one lets her run on, and he has her.)
	Evading.Left = FMath::Lerp(4.f, 1.5f, Wits) * EvadeRng.FRandRange(1.f, 1.7f);
}

void AStarshipPawn::TickEvade(float DeltaTime)
{
	using namespace SlonkEvade;
	if (!Movement) { return; }
	FEvade& E = Evading;
	// She leans into it, and by no more than is taken off again: what the helm puts on is reckoned as she answers to it. (Held in an orbit she lies as the orbit has her.)
	auto LeanTo = [&](float To)
	{
		const float Dt = FMath::Min(DeltaTime, 0.1f); Movement->Lean = FMath::Clamp((To - E.Bank) * 0.05f - E.BankRate * 0.02f, -0.5f, 0.5f);
		E.BankRate = FMath::Lerp(E.BankRate, Movement->Lean * Movement->MaxRollRate, 1.f - FMath::Exp(-Movement->AngularResponse * Dt)); E.Bank += E.BankRate * Dt;
	};
	const bool bFlown = !WhyNoEvade().IsEmpty() || Movement->IsGliding() || Movement->IsCruising();
	if (!E.bOn || bFlown)
	{
		if (E.bOn) { Evade(false); }
		if (E.Bank == 0.f && E.BankRate == 0.f) { return; }
		if (bFlown || Movement->bOrbitHold || (FMath::Abs(E.Bank) < 0.2f && FMath::Abs(E.BankRate) < 0.2f)) { E.Bank = E.BankRate = 0.f; Movement->Lean = 0.f; } else { LeanTo(0.f); }
		return;
	}
	const float Wits = HelmWits(); const AActor* Foe = WhoIsAtUs();
	// (In an orbit the thrusters only make it a higher or a lower one: there it is still the helm that throws her about.)
	if (Movement->bOrbitHold) { E.Hand = 0.f; }
	E.Hand = FMath::Max(E.Hand - DeltaTime, 0.f); E.Quiet = FMath::Max(E.Quiet - DeltaTime, 0.f); E.Left -= DeltaTime;
	const FVector Line = Foe ? (Foe->GetActorLocation() - GetActorLocation()).GetSafeNormal() : GetActorForwardVector();
	// A torpedo that is nearly on us: hard over, and its seeker may not come round with her.
	bool bTorpedo = false;
	// (One that has lost her may still be on its way to where she is. It is said when it has gone by.)
	for (int32 i = E.Astray.Num() - 1; i >= 0; --i)
	{
		const APhotonTorpedo* T = E.Astray[i].Get(); if (T && FVector::DotProduct(GetActorLocation() - T->GetActorLocation(), T->GetWay() - Movement->Velocity) > 0.0) { continue; }
		E.Astray.RemoveAtSwap(i); if (!T) { continue; }
		++E.Shaken; if (E.Quiet <= 0.f) { E.Quiet = 15.f; HelmSays(TEXT("That torpedo's lost us, Captain.")); }
	}
	if (APhotonTorpedo::NumInFlight() > 0)
	{
		for (TActorIterator<APhotonTorpedo> It(GetWorld()); It; ++It)
		{
			if (It->GetSeekTarget() != this) { continue; }
			bTorpedo = true; const FVector To = GetActorLocation() - It->GetActorLocation(), Way = It->GetWay() - Movement->Velocity;
			if (It->bTried || FVector::DotProduct(To, Way) <= 0.0 || To.Size() > Way.Size() * Break) { continue; }
			// (With a hand on the thrusters it is what the captain does with them that throws it off.)
			if (E.Hand > 0.f && Movement->Thrown.Size() < Movement->ThrusterMaxSpeed * 0.5) { continue; }
			It->bTried = true; if (E.Hand <= 0.f) { Jinks(To.GetSafeNormal(), Wits); }
			if (EvadeRng.FRand() >= FMath::Lerp(0.15f, 0.65f, Wits)) { continue; }
			// (It goes on for where she was going, and she has been thrown the other way.)
			It->LoseHer(It->GetWay().GetSafeNormal() - (E.Hand > 0.f ? Movement->Thrown : E.Way).GetSafeNormal() * 0.7); E.Astray.Add(*It);
		}
	}
	E.Alone = Foe || bTorpedo ? 0.f : E.Alone + DeltaTime;
	if (E.Alone > AloneSeconds) { Evade(false); HelmSays(TEXT("Nobody's firing on us, Captain. Steadying her.")); return; }
	if (E.Left <= 0.f) { Jinks(Line, Wits); }
	// (With a hand on the thrusters they are the captain's.)
	const FVector Way = E.Hand > 0.f ? FVector::ZeroVector : E.Way; Movement->Jink = Way; E.Off += Way * DeltaTime;
	if (Movement->bOrbitHold) { E.Bank = E.BankRate = 0.f; Movement->Lean = 0.f; } else { LeanTo(E.Hand > 0.f ? 0.f : E.BankTo); }
	// Our own gunners know what is coming, and are out by less, and for less long.
	OwnAim.Follow(DeltaTime, Way, FMath::Lerp(1.6, 4.0, Systems ? (double)Systems->WitsAt(EStation::Tactical) : 0.5));
}

// ---------------------------------------------------------------------------------------------------------------------
// Breaking off

FString AStarshipPawn::WhyNoBreak() const
{
	if (const FString No = WhyNoEvade(); !No.IsEmpty()) { return No; }
	return AllAtUs().Num() == 0 ? FString(TEXT("There's nobody after us, Captain.")) : FString();
}

void AStarshipPawn::BreakOff(float Warp)
{
	const TArray<AActor*> All = AllAtUs(); if (All.Num() == 0 || !WhyNoBreak().IsEmpty()) { return; }
	// Away from all of them, the nearer the more; and not into a world or a star: then it is as little to one side of that as will do.
	const FVector Here = GetActorLocation(); FVector Away = FVector::ZeroVector;
	for (const AActor* A : All) { const FVector Off = Here - A->GetActorLocation(); const double D = FMath::Max(Off.Size(), 1.0); Away += Off / D / D; }
	Away = Away.GetSafeNormal(1.0e-60, GetActorForwardVector());   // (one over a distance: small, and no less a direction)
	double Near = UE_BIG_NUMBER; FVector Up = Away;
	auto Free = [&](const FVector& Dir)
	{
		for (const FClockBody& B : ClockBodies)
		{
			const AActor* A = B.Actor.Get(); if (!A || A->IsA<AProceduralStarship>()) { continue; }
			// (Nearer to it than we would pass it by, it is up and away from it, and the steeper the nearer: not along the ground, and not into it.)
			const FVector To = A->GetActorLocation() - Here; const double R = B.RadiusCm * 1.5 + Movement->HullExtentCm.X, D = FMath::Max(To.Size(), 1.0);
			const double Least = D > R ? FMath::Asin(R / D) : UE_DOUBLE_HALF_PI + FMath::Min((R - D) / FMath::Max(B.RadiusCm * 0.5, 1.0), 1.0) * FMath::DegreesToRadians(15.0);
			if (D / R < Near) { Near = D / R; Up = -To / D; }
			if (FVector::DotProduct(To, Dir) > D * FMath::Cos(Least)) { return false; }
		}
		return true;
	};
	FVector Dir = Away; const FVector Side = FVector::CrossProduct(Away, FVector::UpVector).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
	for (int32 i = 1; !Free(Dir); ++i) { if (i > 96) { Dir = Up; break; } Dir = Away.RotateAngleAxis(15.0 * ((i + 7) / 8), Side.RotateAngleAxis(45.0 * (i % 8), Away)); }
	if (AutopilotState != 0) { SetAutopilot(0, 0.0, 0.f); }
	// (Nor is she held over the ground any longer: she would only creep along it.)
	SetOrbitHold(false); LeaveHeight(); Movement->ClearTerrainFollow(); SteerTo(Dir); Movement->SetThrottle(0.0);
	BreakFor = 0.f; bBreakAway = false; bBreakWarps = true; BreakShare = 1.0;
	if (WarpDrive) { WarpDrive->SetWarpFactor(Warp >= 1.f ? Warp : FMath::Max(WarpDrive->WarpFactor, 5.f)); }
}

void AStarshipPawn::BelayBreak()
{
	if (BreakFor < 0.f) { return; }
	if (bBreakAway && WarpDrive && WarpDrive->IsWarpEngaged() && WarpDrive->GetState() != EWarpState::AtWarp) { WarpDrive->DisengageWarp(); }
	BreakFor = -1.f;
}

void AStarshipPawn::TickBreakOff(float DeltaTime)
{
	if (BreakFor < 0.f || !Movement) { return; }
	BreakFor += DeltaTime; const bool bWarp = WarpDrive && WarpDrive->IsWarpEngaged();
	if (!bBreakAway)
	{
		// (Another order, or a hand on the stick, and it is that which is done.)
		if (!IsComingAbout() || NoseOn.IsValid() || AutopilotState != 0 || Movement->Harbour.IsValid() || Movement->bLanded) { BreakFor = -1.f; return; }
		const double Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(GetActorForwardVector(), ComeAboutTo), -1.0, 1.0)));
		if (Off > 25.0) { return; }
		// (The drive is given her while her nose comes the rest of the way: they are firing at us.)
		Movement->SetThrottle(BreakShare); if (Off > 3.0) { return; }
		bBreakAway = true; BreakFor = 0.f;
		if (bBreakWarps && WarpDrive && WarpDrive->bEnabled && !Movement->GetWormhole()) { WarpDrive->EngageWarp(); }
		return;
	}
	// (The captain has taken the way off her, or she goes somewhere.)
	if ((!bWarp && Movement->Throttle < BreakShare * 0.5) || AutopilotState != 0 || Movement->bOrbitHold || Movement->Harbour.IsValid() || Movement->bLanded) { BreakFor = -1.f; return; }
	if (bWarp && WarpDrive->GetState() == EWarpState::AtWarp) { BreakFor = -1.f; HelmSays(FString::Printf(TEXT("We're clear, Captain, at warp %.3g. Where to?"), WarpDrive->WarpFactor)); }
	else if (!bWarp && BreakFor > 4.f && AllAtUs().Num() == 0) { BreakFor = -1.f; HelmSays(TEXT("We're clear, Captain. Where to?")); }
	else if (BreakFor > 60.f) { BreakFor = -1.f; HelmSays(TEXT("They're still with us, Captain.")); }
}
