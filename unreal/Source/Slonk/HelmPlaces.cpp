// Slonk - what the helm holds till it is told something else: a place by another ship (behind her, with her on one side of us, or
// in company with her), and a height over the ground. All of it is flown, with the rudder, the throttle and the thrusters that the
// captain has. Design in docs/orders-design.md, 4.
#include "StarshipPawn.h"
#include "CloakContact.h"
#include "ContactWatch.h"
#include "DockPilot.h"
#include "GameClock.h"
#include "PlanetBody.h"
#include "ReadingsComponent.h"
#include "PlanetTerrainComponent.h"
#include "ShipConduct.h"
#include "ShipSystemsComponent.h"
#include "SpaceVessel.h"
#include "Spacedock.h"
#include "StarBody.h"
#include "StarshipMovementComponent.h"
#include "WarpDriveComponent.h"

namespace SlonkPlaces
{
	/** So much of a turn a second she goes round another in, at the most (radians). */
	static constexpr double RoundRate = 0.15;
	/** Going round, she is kept as far off as she is to be by turning in or out by so much, at the most. */
	static constexpr double BendDeg = 35.0;
	static double Degrees(const FVector& A, const FVector& B) { return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(A, B), -1.0, 1.0))); }
	/** (One that is at us goes as we go. For us to go as she goes too would drive us both on without end: by us she has none. Nor has a cube, that comes at us and nowhere else.) */
	static FVector WayOn(const AActor* A, const AActor* Us) { const AProceduralStarship* S = Cast<AProceduralStarship>(A); return S ? (S->Conduct && S->Conduct->FliesBy(Us) ? FVector::ZeroVector : S->Velocity - (S->Conduct ? S->Conduct->CarriedOf(Us) : FVector::ZeroVector)) : A->IsA<ASpaceVessel>() || A->IsA<APlanetBody>() || A->IsA<AStarBody>() ? FVector::ZeroVector : A->GetVelocity(); }
}

FString AStarshipPawn::SayRange(double Cm)
{
	const double M = Cm / 100.0; if (M < 995.0) { return FString::Printf(TEXT("%.0f metres"), FMath::Max(FMath::RoundToDouble(M / 5.0) * 5.0, 5.0)); }
	const double Km = M / 1000.0; if (FMath::Abs(Km - 1.0) < 0.05) { return TEXT("1 kilometre"); }
	return Km < 9.95 && FMath::Abs(Km - FMath::RoundToDouble(Km)) >= 0.05 ? FString::Printf(TEXT("%.1f kilometres"), Km) : FString::Printf(TEXT("%s kilometres"), *FText::AsNumber(FMath::RoundToInt64(Km)).ToString());
}

FString AStarshipPawn::SayPlace(double Deg)
{
	const TCHAR* Side = Deg < 0.0 ? TEXT("port") : TEXT("starboard"); const double Size = FMath::Abs(Deg);
	if (Size < 20.0) { return TEXT("dead ahead"); } if (Size > 160.0) { return TEXT("dead astern"); }
	return Size < 70.0 ? FString::Printf(TEXT("off the %s bow"), Side) : Size > 110.0 ? FString::Printf(TEXT("off the %s quarter"), Side) : FString::Printf(TEXT("to %s"), Side);
}

void AStarshipPawn::HelmSays(const FString& Text) const
{
	if (Systems && !IsShuttle()) { Systems->Report(EStation::Helm, Text); } else { ScreenMessage(Text, FColor::Cyan); }
}

double AStarshipPawn::PlaceClearCm(const AActor* By) const
{
	const double Ours = Movement ? Movement->HullExtentCm.X : 0.0;
	if (const APlanetBody* World = Cast<APlanetBody>(By)) { return World->GetRadiusCm() * 1.3 + Ours; }
	if (const AStarBody* Star = Cast<AStarBody>(By)) { return Star->GetRadiusCm() * 4.0 + Ours; }
	// (Of what nobody has made out yet nobody knows how big it is: we keep well clear of it, whatever it may be.)
	if (UReadingsComponent::IsUnknown(this, By)) { return 2.5e6; }
	// (The Enterprise, from her shuttle: by her hull, and not by the sky that she carries round with her.)
	const ASpaceVessel* V = Cast<ASpaceVessel>(By); const AStarshipPawn* Home = Cast<AStarshipPawn>(By);
	const double R = V ? (double)V->GetBoundingRadiusCm() : Home && Home->Movement ? Home->Movement->HullExtentCm.X : By ? By->GetComponentsBoundingBox(false).GetExtent().Size() : 0.0;
	return (Movement ? (double)Movement->FollowMinRadii : 2.5) * R + Ours;
}

double AStarshipPawn::PlaceBaseCm(const AActor* By)
{
	const APlanetBody* World = Cast<APlanetBody>(By); const AStarBody* Star = Cast<AStarBody>(By); return World ? World->GetRadiusCm() : Star ? Star->GetRadiusCm() : 0.0;
}

FVector AStarshipPawn::PlaceWay(const AActor* By) const { return By ? SlonkPlaces::WayOn(By, this) : FVector::ZeroVector; }

FString AStarshipPawn::WhyNoPlace(const AActor* By, EHelmPlace Kind) const
{
	if (!Movement) { return TEXT("She has no helm to answer."); }
	if (Movement->bLanded) { return TEXT("We're on the ground, Captain."); }
	if (!By || By == this || !SlonkCloak::CanTrack(By)) { return TEXT("By whom, Captain?"); }
	if (WarpDrive && WarpDrive->IsWarpEngaged()) { return TEXT("Not at warp, Captain."); }
	if (Movement->Harbour.IsValid()) { return TEXT("Not in harbour, Captain."); }
	if (Kind == EHelmPlace::Screen)
	{
		if (PlaceBaseCm(By) <= 0.0 && !By->IsA<ASpaceStation>()) { return TEXT("There's nothing of it to get behind, Captain."); }
		if (FVector::Dist(By->GetActorLocation(), GetActorLocation()) > MostPlaceCm + PlaceClearCm(By)) { return TEXT("It's too far off, Captain."); }
		return AllAtUs().Num() == 0 ? FString(TEXT("There's nobody to hide from, Captain.")) : FString();
	}
	const AProceduralStarship* Ship = Cast<AProceduralStarship>(By);
	if (Kind != EHelmPlace::Side && UReadingsComponent::FindIn(this, By)) { return TEXT("It isn't going anywhere, Captain."); }
	if (Kind != EHelmPlace::Side && !Ship) { return By->IsA<ASpaceStation>() || PlaceBaseCm(By) > 0.0 ? TEXT("It isn't going anywhere, Captain.") : TEXT("I can't keep that place by it, Captain."); }
	if (Ship && Ship->IsInWarp()) { return TEXT("She's at warp, Captain."); }
	// (Two that each keep their place by the other are nowhere.)
	if (Ship && Ship->Conduct && (Ship->Conduct->GoesWithUs() || Ship->Conduct->IsCompany())) { return TEXT("She's keeping her place by us, Captain."); }
	if (Kind == EHelmPlace::With && Ship->Conduct && Ship->Conduct->FliesBy(this)) { return TEXT("She's coming at us, Captain. She has no course to match."); }
	if (FVector::Dist(By->GetActorLocation(), GetActorLocation()) > MostPlaceCm + PlaceClearCm(By)) { return TEXT("We're too far off, Captain. Shall I lay in a course?"); }
	return FString();
}

void AStarshipPawn::KeepPlace(AActor* By, FHelmPlace Its)
{
	if (!By || !Movement || Its.Kind == EHelmPlace::None) { return; }
	const FVector Rel = By->GetActorLocation() - GetActorLocation(); const double Clear = PlaceClearCm(By), Dist = Rel.Size();
	const double Own = OwnSpeed(); Its.bNamed = Its.RangeCm > 0.0; if (Its.bNamed) { Its.RangeCm += PlaceBaseCm(By); }
	// (Out of an orbit the throttle is as it was for that, and she would go wherever her nose is, which is on the world: to turn our best side to somebody there is no need of it.)
	if (Its.bStrong && (Movement->bOrbitHold || Movement->bTerrainFollow)) { Movement->SetThrottle(0.0); }
	// (Nor is she held over the ground any longer, if somebody else than the helm has put her there.)
	LeaveHeight(); Movement->ClearTerrainFollow(); SteerTo(Rel.IsNearlyZero() ? GetActorForwardVector() : Rel, FString(), By);
	// (As near in behind it as we go to it, and no further: the nearer, the more of the sky it covers. And to show her our best side we lie still and turn.)
	if (Its.Kind == EHelmPlace::Screen) { Its.RangeCm = Clear; Its.Shade = -Rel.GetSafeNormal(); }
	if (Its.bStrong) { Its.Bearing = BearingOfFacing(StrongestTo(By)); Its.RangeCm = Dist; }
	// (How far off nobody has said: as far as we are now; and to follow her, near enough to see her by.)
	if (Its.RangeCm <= 0.0) { Its.RangeCm = Its.Kind == EHelmPlace::Behind ? FMath::Min(Dist, FMath::Max(1.0e6, Clear * 2.0)) : Its.bHers ? FMath::Min(Dist, FMath::Max(8.0e4, Clear * 1.1)) : Dist; }
	Its.RangeCm = FMath::Max(Its.RangeCm, Clear);
	if (Its.Kind == EHelmPlace::With)
	{
		// Alongside is on the side of her that we are on; and to match her course and speed is to stay where we are by her.
		Its.Offset = Its.bHers ? FVector(0.0, FVector::DotProduct(-Rel, By->GetActorRightVector()) < 0.0 ? -Its.RangeCm : Its.RangeCm, 0.0) : (Dist > 1.0 ? -Rel / Dist : GetActorRightVector()) * Its.RangeCm;
	}
	// (What is asked with it, or else what she had.)
	if (Its.Asked == 0.0 && !Its.bStrong) { Its.Asked = Own; }
	if (Its.Kind == EHelmPlace::Side && !Its.bStrong) { const double Goes = SlonkPlaces::WayOn(By, this).Size() * FMath::Max((double)UGameClockSubsystem::ScaleOf(this), 1.0); Its.bGoes = FMath::Abs(Its.Bearing) <= 160.0 && Goes > 1.0e4 && Goes > 0.4 * SlonkPlaces::RoundRate * Dist; GetUnderWay(Its, Dist - Its.RangeCm, PlaceBaseCm(By)); }
	Its.Set = Movement->Throttle; bStruck = false; HelmPlace = Its;
	// (She is to have moved for this frame before we look where she is, as when an orbit is held.)
	PlaceBy = By; const AProceduralStarship* Ship = Cast<AProceduralStarship>(By); if (!(Ship && Ship->Conduct && Ship->Conduct->MovesAfterUs())) { AddTickPrerequisiteActor(By); Movement->AddTickPrerequisiteActor(By); }
}

void AStarshipPawn::GetUnderWay(FHelmPlace& Its, double Left, double Base)
{
	// (With no way on us we come to no distance that was named, nor stay with one that drifts away from us: then it is at a quarter. It is the helm's to give, when she has turned, and not hers at once.)
	if (Its.Kind == EHelmPlace::Side && (Its.bNamed || (Left > 0.0 && FMath::IsNearlyEqual(FMath::Abs(Its.Bearing), 90.0))) && !Its.bGoes && !Its.bHand && FMath::IsNearlyZero(Its.Asked, 0.01) && FMath::Abs(Left) > PlaceNearCm(Its.RangeCm - Base)) { Its.Asked = 0.25; Its.bOwn = true; }
}

void AStarshipPawn::MovesBefore(AActor* Her)
{
	if (Her && PlaceBy.Get() == Her) { RemoveTickPrerequisiteActor(Her); if (Movement) { Movement->RemoveTickPrerequisiteActor(Her); } }
}

void AStarshipPawn::BelayComeAbout()
{
	ComeAboutTime = 0.f; NoseOn = nullptr; bNoseKept = false; ForgetPlace();
}

void AStarshipPawn::ForgetPlace()
{
	if (HelmPlace.Kind == EHelmPlace::None) { return; }
	HelmPlace = FHelmPlace(); PlaceRoll = 0.0; bHelmLifts = bHelmThrusts = bPlaceMoved = false;
	if (AActor* By = PlaceBy.Get(); By && Movement) { RemoveTickPrerequisiteActor(By); Movement->RemoveTickPrerequisiteActor(By); }
	PlaceBy = nullptr;
}

void AStarshipPawn::TakeThrottle()
{
	if (DockPilot) { DockPilot->Belay(); }
	if (HelmPlace.Kind == EHelmPlace::Behind) { ForgetPlace(); } else if (HelmPlace.Kind == EHelmPlace::With || HelmPlace.bRuns) { BelayComeAbout(); }
}

double AStarshipPawn::SpeedAsked() const { return !Movement ? 0.0 : IsRounding() ? HelmPlace.Asked : Movement->Throttle; }

double AStarshipPawn::OwnSpeed() const
{
	if (!Movement || HelmPlace.Kind == EHelmPlace::None || HelmPlace.bStrong || IsRounding()) { return SpeedAsked(); }
	const AActor* By = PlaceBy.Get(); const double Goes = By ? SlonkPlaces::WayOn(By, this).Size() : 0.0;
	return Goes < 1.0e4 ? 0.0 : FMath::Pow(FMath::Min(Goes / Movement->FullImpulseSpeed, 1.0), 1.0 / FMath::Max((double)Movement->ThrottleExponent, 0.1));
}

void AStarshipPawn::AskSpeed(double Throttle)
{
	if (!Movement) { return; }
	// (Going round somebody the helm goes no faster than she can turn, not for one frame.)
	if (IsRounding()) { HelmPlace.Asked = FMath::Clamp(Throttle, -Movement->ReverseThrottleLimit, 1.0); HelmPlace.bHand = true; } else { Movement->SetThrottle(Throttle); }
}

/** The place that the helm keeps, for one frame: where her head is to be (ComeAboutTo), how far she is to lean, and how fast she goes.
 *  False when nothing is kept any more, nor her nose. */
bool AStarshipPawn::TickPlace(float DeltaTime)
{
	using namespace SlonkPlaces;
	AActor* By = NoseOn.Get(); if (!By || !Movement) { return false; }
	PlaceRoll = 0.0; bHelmLifts = bHelmThrusts = false;
	auto Over = [this](const FString& Text) { BelayComeAbout(); Movement->SetSteeringInput(0.f, 0.f, 0.f); if (!Text.IsEmpty()) { HelmSays(Text); } return false; };
	const FString Her = UContactWatchComponent::Label(this, By); const AProceduralStarship* Ship = Cast<AProceduralStarship>(By);
	if (Ship && Ship->IsInWarp()) { return Over(FString::Printf(TEXT("%s has gone to warp, Captain. Steady as she goes."), *Her)); }
	if (AutopilotState != 0 || Movement->bLanded || Movement->IsGliding() || Movement->IsCruising() || (WarpDrive && WarpDrive->IsWarpEngaged())) { return Over(FString()); }
	// (Two that each keep their place by the other are nowhere.)
	if (Ship && Ship->Conduct && (Ship->Conduct->GoesWithUs() || Ship->Conduct->IsCompany())) { return Over(FString::Printf(TEXT("%s is keeping her place by us now, Captain. Steady as she goes."), *Her)); }
	if (HelmPlace.Kind == EHelmPlace::With && Ship && Ship->Conduct && Ship->Conduct->FliesBy(this)) { return Over(FString::Printf(TEXT("%s is coming at us, Captain. She has no course to match. Steady as she goes."), *Her)); }
	if (Movement->Harbour.IsValid()) { Movement->SetThrottle(0.0); return Over(TEXT("We're in harbour, Captain. All stop.")); }
	if (bStruck) { bStruck = false; Movement->SetThrottle(0.0); return Over(FString::Printf(TEXT("All stop, Captain. We're not keeping our place by %s any more."), *Her)); }

	const FVector Rel = By->GetActorLocation() - GetActorLocation(); const double Dist = FMath::Max(Rel.Size(), 1.0); const FVector To = Rel / Dist, F = GetActorForwardVector(), Way = WayOn(By, this);
	const double Clear = PlaceClearCm(By), Step = UGameClockSubsystem::Sim(this, DeltaTime), Scale = DeltaTime > 1.0e-4f ? FMath::Max(Step / DeltaTime, 1.0) : 1.0;
	const double Turn = FMath::Min(Movement->MaxPitchRate, Movement->MaxYawRate) / Scale, Accel = Movement->ImpulseAcceleration, Full = Movement->FullImpulseSpeed, Power = FMath::Max((double)Movement->ThrottleExponent, 0.1);
	// (One that is slower than this lies still, as the captain sees it.)
	const double Round = RoundRate / Scale * Dist, Slow = 1.0e4 / Scale;
	// (Carried off by a wormhole, or left behind by one that is faster than we are.)
	if (Dist > MostPlaceCm * 2.0 + Clear) { return Over(FString::Printf(TEXT("%s is too far off to keep our place by, Captain. Steady as she goes."), *Her)); }

	// A hand on the throttle. Going round her it is how fast we go; by one that is under way it was the helm's to say, and is not any more.
	if (!HelmPlace.bStrong && !FMath::IsNearlyEqual(Movement->Throttle, HelmPlace.Set, 1.0e-9))
	{
		if (HelmPlace.Kind == EHelmPlace::Side && !HelmPlace.bRuns) { HelmPlace.Asked = Movement->Throttle; HelmPlace.bHand = true; }
		else if (HelmPlace.Kind == EHelmPlace::Behind) { ForgetPlace(); HelmSays(TEXT("The throttle's yours, Captain. Our nose is on her still.")); return true; }
		else { return Over(TEXT("The throttle's yours, Captain. Steady as she goes.")); }
	}

	if (HelmPlace.bStrong)
	{
		// The strongest of our shields to her; and another, when that one has taken more than the rest: but not to and fro.
		HelmPlace.Alone = FMath::Max(HelmPlace.Alone - DeltaTime, 0.f); HelmPlace.RangeCm = Dist;
		if (const double Best = BearingOfFacing(StrongestTo(By)); Best != HelmPlace.Bearing && HelmPlace.Alone <= 0.f) { HelmPlace.Bearing = Best; HelmPlace.Alone = 3.f; HelmPlace.bThere = false; }
		const double Across = FMath::IsNearlyEqual(FMath::Abs(HelmPlace.Bearing), 90.0) ? FMath::Sign(HelmPlace.Bearing) : 0.0;
		FVector Up = FVector::VectorPlaneProject(GetActorUpVector(), To); Up = Up.IsNearlyZero(0.01) ? FVector::CrossProduct(To, GetActorRightVector()).GetSafeNormal() : Up.GetSafeNormal();
		ComeAboutTo = To.RotateAngleAxis(-HelmPlace.Bearing, Up).GetSafeNormal();
		const double High = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(To, GetActorUpVector()), -1.0, 1.0)));
		if (Across != 0.0 && (Movement->AltitudeAGLCm < 0.0 || Movement->AltitudeAGLCm > 5.0e6)) { PlaceRoll = FMath::Clamp(-Across * High * 0.05, -0.4, 0.4); }
		if (!HelmPlace.bThere && NoseDelay <= 0.f && Degrees(F, ComeAboutTo) < 15.0)
		{
			HelmPlace.bThere = true; HelmPlace.Quiet = FMath::Max(HelmPlace.Quiet, 0.f);
			if (HelmPlace.Quiet <= 0.f) { HelmPlace.Quiet = 12.f; HelmSays(FString::Printf(TEXT("Our %s shield is to her, Captain."), *UShipSystemsComponent::FacingName(StrongestTo(By)))); }
		}
		HelmPlace.Quiet = FMath::Max(HelmPlace.Quiet - DeltaTime, 0.f); HelmPlace.Set = Movement->Throttle; bPlaceMoved = false; return true;
	}

	// A world, a star or a station that a line from us meets, before so much of it is behind us.
	auto InWay = [&](const FVector& Dir, double Reach, bool bToHer) -> const FClockBody*
	{
		for (const FClockBody& B : ClockBodies)
		{
			const AActor* A = B.Actor.Get(); const ASpaceStation* St = Cast<ASpaceStation>(A); if (!A || A == By || !(St || A->IsA<APlanetBody>() || A->IsA<AStarBody>())) { continue; }
			const FVector At = A->GetActorLocation() - GetActorLocation(); double R = B.RadiusCm, Far = Reach; const double T = FVector::DotProduct(At, Dir), Off2 = At.SizeSquared() - T * T;
			// (We keep well off a station. If she is nearer to it than that, she is still not on the far side of it: then it is only what is nearer to its middle than she is; and if we are, it is only the station itself. That is always in the way, from the
			// top of its mast to the foot of its shaft, and if she lies in the very body of it, only as far as the place that we go to.)
			if (St)
			{
				const double Ours = Movement->HullExtentCm.X, Off = St->GetBoundingRadiusCm() * 1.1 + Ours, Body = St->SizeCm * 0.5 + Ours, We = At.Size(), She = bToHer ? FVector::Dist(At, Rel) : We;
				const FVector Mast = St->GetActorUpVector() * FMath::Max(St->GetBoundingRadiusCm() - St->SizeCm * 0.5, 0.0), Top = At + Mast, Foot = At - Mast; const double Near = FMath::ClosestPointOnSegment(FVector::ZeroVector, Top, Foot).Size(); FVector Here, There;
				if (bToHer && FMath::PointDistToSegment(Rel, Top, Foot) < Body) { Far = FMath::Max(Reach - HelmPlace.RangeCm, 0.0); }
				FMath::SegmentDistToSegmentSafe(FVector::ZeroVector, Dir * Far, Top, Foot, Here, There);
				// (As near as we are already we may be, to go by it or away from it: but no nearer little by little.)
				if (FVector::Dist(Here, There) < FMath::Min(Body, Near - 0.05 * FMath::Min(Near, Far)) - 1.0) { return &B; }
				if (We < Off) { continue; }
				R = FMath::Min(Off, FMath::Max(Body, 0.95 * FMath::Min(We, She)));
			}
			if (T > 0.0 && Off2 < R * R && T - FMath::Sqrt(R * R - FMath::Max(Off2, 0.0)) < Far) { return &B; }
		}
		return nullptr;
	};

	// No nearer to it in one step than half of what is left.
	auto Closing = [&](double Left) { return FMath::Min(UStarshipMovementComponent::ApproachSpeed(Left, Accel, Full, 1.4), Left * 0.5 / FMath::Max(Step, 1.0e-6)); };
	// (Leg: how far she has to go to her place, for whatever is beyond that is not in her way. Where that itself is under way, it is as much further as it goes.)
	double Speed = 0.0, Leg = Dist; bool bIn = false; FVector Push = FVector::ZeroVector; const bool bHigh = Movement->AltitudeAGLCm < 0.0 || Movement->AltitudeAGLCm > 5.0e6;
	// To a place that goes as she goes (At, from where we are), and there with her.
	auto Keep = [&](const FVector& Offset, double Near)
	{
		const FVector At = Rel + Offset, Goes = HelmPlace.Was.IsZero() || Step < 1.0e-6 ? FVector::ZeroVector : ((Offset - HelmPlace.Was) / Step).GetClampedToMaxSize(Way.Size()); HelmPlace.Was = Offset;
		const double Left = Leg = At.Size(); const bool bUnderWay = Way.Size() > Slow; const FVector Course = bUnderWay ? Way.GetSafeNormal() : By->GetActorForwardVector();
		// (Ahead of it we ease off, and let her come up; we do not turn round for it. And our nose follows no faster for a fast clock: gone to any quicker, the place would be past before we have turned, and that without end.)
		FVector Besides = Left > 1.0 ? At / Left * FMath::Min(Closing(Left), Left / (1.4 * Scale)) : FVector::ZeroVector; const double Back = -FVector::DotProduct(Besides, Course), Ease = 0.6 * Way.Size(); if (bUnderWay && Back > Ease) { Besides *= Ease / Back; }
		const FVector Want = Way + Goes + Besides; const bool bDrive = bUnderWay || Left > 1.5e5;
		ComeAboutTo = bDrive && !Want.IsNearlyZero() ? Want.GetSafeNormal() : Course; const double Off = Degrees(F, ComeAboutTo);
		if (bDrive) { Speed = FMath::Min(FMath::Max(FVector::DotProduct(Want, F), 0.0), Off < 3.0 ? Full : Way.Size() + UStarshipMovementComponent::TurningSpeed(FMath::Max(Left, 1.0e4), Off, Turn)); }
		// (The last of it by the thrusters.)
		if (Left < 2.0e5) { bHelmThrusts = true; Push = (Want - F * Speed).GetClampedToMaxSize(Movement->ThrusterMaxSpeed); }
		bIn = Left < Near && Off < 4.0;
	};
	if (HelmPlace.Kind == EHelmPlace::Behind)
	{
		ComeAboutTo = To; const double Off = Degrees(F, To), Left = Dist - HelmPlace.RangeCm, Along = Off < 60.0 ? FMath::Max(FVector::DotProduct(Way, F), 0.0) : 0.0; Leg = FMath::Abs(Left);
		// As fast as she goes from us, and the faster the further she is ahead of the place. (Coming at us she is let by; and to back away from her she has to be before us, so till then we turn.)
		Speed = Left > 0.0 ? Along + UStarshipMovementComponent::ImpulseLegSpeed(Left, Dist, Off, Turn, Step, Accel, Full, 1.4) : Off < 60.0 ? Along - Closing(-Left) * FMath::Cos(FMath::DegreesToRadians(Off)) : 0.0;
		bIn = FMath::Abs(Left) < HelmPlace.RangeCm * 0.05 + 2.0e4 && Off < 4.0;
	}
	else if (HelmPlace.Kind == EHelmPlace::Side)
	{
		const double Side = HelmPlace.Bearing < 0.0 ? -1.0 : 1.0, Size = FMath::Abs(HelmPlace.Bearing); const bool bAhead = Size < 20.0, bAstern = Size > 160.0;
		// One that goes too fast to be gone round: we run with her, and she is on that side of us all the way. (Not till she is a good deal slower is it round her again.)
		const double Goes = Way.Size(); HelmPlace.bRuns = !bAstern && Goes > Slow && Goes > (HelmPlace.bRuns ? 0.25 : 0.4) * Round; HelmPlace.bGoes = HelmPlace.bRuns;
		// (The captain has moved us with the thrusters or the lifters, and nobody has said how far off: then it is as far as this.)
		if (bPlaceMoved && !HelmPlace.bNamed) { HelmPlace.RangeCm = Dist; }
		// (By a world it is over its ground that she is so far off.)
		const double Base = PlaceBaseCm(By), Wide = FMath::Max(HelmPlace.RangeCm - Base, 0.1 * HelmPlace.RangeCm), Now = FMath::Max(Dist - Base, 0.1 * Dist), Circle = Round * Now / Dist, From = Dist - HelmPlace.RangeCm;
		if (HelmPlace.bRuns)
		{
			// (Her place is on our level as we are when she has us on her own course: up is as near our own as it can be.)
			const FVector Course = Way / Goes; FVector Up = GetActorUpVector() - Course * FVector::DotProduct(GetActorUpVector(), Course); Up = Up.IsNearlyZero(0.01) ? GetActorRightVector() : Up.GetSafeNormal();
			Keep(-Course.RotateAngleAxis(HelmPlace.Bearing, Up) * HelmPlace.RangeCm, HelmPlace.RangeCm * 0.05 + 2.0e4);
		}
		else
		{
			HelmPlace.Was = FVector::ZeroVector; GetUnderWay(HelmPlace, Dist - HelmPlace.RangeCm, Base);
			const double Sign = HelmPlace.Asked < 0.0 ? -1.0 : 1.0, Asked = FMath::Pow(FMath::Abs(HelmPlace.Asked), Power) * Full, Beam = FMath::IsNearlyEqual(Size, 90.0) ? 1.0 : 0.0;
			// (Carried a long way past, she comes straight back to it, and as fast as that can be done.)
			const double Far = Asked > 0.0 ? Beam * FMath::Clamp((From / Wide - 0.3) / 0.7, 0.0, 1.0) : 0.0, Rate = FMath::Max(FMath::Min(Asked, bAstern ? Full : Circle), Far > 0.0 ? UStarshipMovementComponent::ImpulseLegSpeed(From, Dist, Degrees(F, To), Turn, Step, Accel, Full, 1.4) : 0.0);
			HelmPlace.bMost = !bAstern && Asked > Circle && (HelmPlace.bHand || !HelmPlace.bOwn); Leg = FMath::Max(FMath::Abs(From), 0.2 * Dist);
			// On the beam she is kept as far off as she was. On any other bearing she is only not run into: near her it is widened till we are going round.
			const double Out = FMath::Clamp(-From / (0.3 * Wide), -1.0, 1.0), Near = FMath::Clamp((Clear * 1.6 - Dist) / (Clear * 0.6), 0.0, 1.0);
			// (Where a distance was named we come to it with her on the bearing that was asked, and go round her at it.)
			const bool bNamed = HelmPlace.bNamed, bToIt = Out * (Size - 90.0) * Sign > 0.0;
			// (And with no way on us, and none to come, we only turn till she bears as she was to.)
			const bool bLies = FMath::IsNearlyZero(HelmPlace.Asked, 0.01);
			const double Bearing = Side * (bLies ? Size : Beam > 0.0 ? 90.0 + Sign * (BendDeg * Out - (75.0 - BendDeg) * Far) : bAhead || bAstern ? Size : !bNamed ? (Sign > 0.0 ? FMath::Max(Size, 125.0 * Near) : FMath::Min(Size, 180.0 - 125.0 * Near)) : bToIt ? FMath::Lerp(90.0, Size, FMath::Abs(Out)) : 90.0 + Sign * BendDeg * Out);
			// (Turned about our own upright, as near as it can be square to her; and what she stands above our wings by, we lean to.)
			FVector Up = GetActorUpVector(); Up = Up - To * FVector::DotProduct(Up, To); Up = Up.IsNearlyZero(0.01) ? FVector::CrossProduct(To, GetActorRightVector()).GetSafeNormal() : Up.GetSafeNormal();
			const FVector Head = To.RotateAngleAxis(-Bearing, Up).GetSafeNormal(), Want = Way + Head * Sign * Rate;
			ComeAboutTo = Sign > 0.0 && Goes > Slow && Rate > Goes ? Want.GetSafeNormal() : Head; const double Off = Degrees(F, ComeAboutTo);
			// (To have her ahead or astern she goes to or from her, and not till she has turned.)
			// (Nor does she go nearer, too near as she is, only because that is where her nose is yet.)
			const bool bWorse = From < -0.1 * Wide && FVector::DotProduct(F, To) * Sign > 0.0;
			Speed = Off < 60.0 ? FVector::DotProduct(Want, F) : bAhead || bAstern || bWorse ? 0.0 : Sign * FMath::Min(Rate, Circle * 0.5);
			if (bAhead || bAstern)
			{
				// (Ahead of us we close by going ahead, and astern of us by going astern. To come to a distance the way to go is the helm's, and only how fast is the captain's; and nobody is run into.)
				const double Nearer = bAhead ? 1.0 : -1.0, On = FVector::DotProduct(Way, F), Most = UStarshipMovementComponent::TurningSpeed(Dist, Off, Turn); Leg = FMath::Abs(From);
				if (bNamed) { Speed = Off < 60.0 ? On + Nearer * FMath::Sign(From) * FMath::Min3(Closing(FMath::Abs(From)), Asked, Most) * FMath::Cos(FMath::DegreesToRadians(Off)) : 0.0; }
				else { Leg = Speed * Nearer > 0.0 ? FMath::Max(Dist - Clear, 0.0) : UE_BIG_NUMBER; Speed = Nearer * FMath::Min(Speed * Nearer, FMath::Max(On * Nearer, 0.0) + FMath::Min(Closing(FMath::Max(Dist - Clear, 0.0)), Most)); }
			}
			const double High = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(To, GetActorUpVector()), -1.0, 1.0)));
			if (bHigh && !bAhead && !bAstern) { PlaceRoll = FMath::Clamp(-Side * High * 0.05, -0.4, 0.4); }
			// (There she is as far off as she is to be, and where she is to be: not only on the way round to it. Unless we lie still, for then there is no more to come.)
			const bool bAbeam = FMath::Abs(FMath::Abs(Bearing) - 90.0) < 10.0;
			bIn = Off < 6.0 && (bAhead || bAstern || FMath::Abs(High) < 10.0) && (!(bNamed || Beam > 0.0) || (FMath::Abs(From) < PlaceNearCm(HelmPlace.RangeCm - Base) && (bAhead || bAstern || bAbeam || bLies)));
		}
	}
	else if (HelmPlace.Kind == EHelmPlace::Screen)
	{
		// Away from all who are at us, as it sees them, the nearer the more.
		FVector Shade = FVector::ZeroVector; const FVector C = By->GetActorLocation();
		for (const AActor* A : AllAtUs()) { const FVector Off = C - A->GetActorLocation(); const double D = FMath::Max(Off.Size(), 1.0); Shade += Off / D / D; }
		if (!Shade.IsNearlyZero(1.0e-30)) { HelmPlace.Shade = Shade.GetSafeNormal(1.0e-60); HelmPlace.Alone = 0.f; HelmPlace.From = WhoIsAtUs(); }
		else
		{
			// Nobody is at us. They have lost us; or they have gone, or done with us, or been done with. And one who has cloaked may be anywhere: we stay where she cannot see us from where she was, for a while.
			const ASpaceVessel* Last = Cast<ASpaceVessel>(HelmPlace.From.Get()); const AProceduralStarship* Hers = Cast<AProceduralStarship>(Last);
			const bool bGone = !Last || Last->IsDying() || (Hers && (Hers->IsAway() || Hers->IsInWarp() || Hers->HadStruck())), bDark = !bGone && !SlonkCloak::CanTrack(Last);
			// (One who breaks off the fight herself has not lost us, nor one who has made peace.)
			if (HelmPlace.Alone == 0.f) { HelmPlace.bLost = !bGone && !bDark && (!Hers || !Hers->Conduct || (!Hers->Conduct->IsEngaged() && Hers->Conduct->GetParting() != EParting::Agreed)) && UShipConductComponent::WorldBetween(*GetWorld(), Last->GetActorLocation(), GetActorLocation()) != nullptr; }
			if ((HelmPlace.Alone += DeltaTime) > (bDark ? 60.f : 3.f)) { Movement->SetThrottle(0.0); return Over(bDark ? TEXT("No sign of them, Captain. All stop.") : HelmPlace.bLost ? TEXT("They've lost us, Captain. All stop.") : TEXT("There's nobody after us any more, Captain. All stop.")); }
		}
		const double Hold = HelmPlace.RangeCm, Way_ = Degrees(-To, HelmPlace.Shade); const FVector There = Rel + HelmPlace.Shade * Hold;
		// There, we lie still till they have come so far round that it is time to go: then it is round again, and by no more than is needed.
		const bool bLies = HelmPlace.bThere && Way_ < 22.0 && Dist < Hold * 1.15;
		bIn = Way_ < 6.0 && Dist < Hold * 1.1; if (!bLies && !bIn) { HelmPlace.bThere = false; }
		// (Her nose along the way that she has come, and will have to go on: not at the world, which she would go nearer to as she got under way.)
		if (bLies || bIn) { ComeAboutTo = FVector::CrossProduct(HelmPlace.Axis, -To).GetSafeNormal(UE_SMALL_NUMBER, F); Leg = 0.0; }
		else
		{
			// The shorter way round. With them on our heels one way is as short as the other, and it is the one that she has begun: so long as they keep up there is no far side.
			FVector Axis = FVector::VectorPlaneProject(Way_ > 140.0 ? HelmPlace.Axis : FVector::CrossProduct(-To, HelmPlace.Shade), To);
			if (Axis.Size() < 0.05) { Axis = FVector::CrossProduct(-To, FVector::VectorPlaneProject(F + GetActorRightVector() * 0.1, To)); }
			HelmPlace.Axis = Axis.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector); const FVector Round_ = FVector::CrossProduct(HelmPlace.Axis, -To).GetSafeNormal();
			const bool bRound = FMath::PointDistToSegment(Rel, FVector::ZeroVector, There) < Hold * 0.95; double Left = There.Size(), Most = Full;
			if (bRound)
			{
				// Along the edge of it, no nearer than we may; and no faster than she can turn as she goes.
				const double Edge = Dist > Hold ? FMath::Asin(FMath::Clamp(Hold / Dist, 0.0, 1.0)) : UE_DOUBLE_HALF_PI + FMath::Clamp((Hold - Dist) / (0.2 * Hold), 0.0, 1.0) * 0.8;
				ComeAboutTo = To * FMath::Cos(Edge) + Round_ * FMath::Sin(Edge); Left = FMath::Max(Dist - Hold, 0.0) + Hold * FMath::DegreesToRadians(Way_); Most = FMath::DegreesToRadians(Turn) * FMath::Lerp(0.3, 0.55, (double)HelmWits()) * FMath::Max(Dist, Hold) + FMath::Max(Dist - Hold * 1.3, 0.0) * 0.5;
			}
			else { ComeAboutTo = There.GetSafeNormal(UE_SMALL_NUMBER, To); }
			const double Off = Degrees(F, ComeAboutTo); Leg = Left; Speed = Off < (bRound && Dist < Hold * 1.3 ? 25.0 : 60.0) ? FMath::Min(Most, UStarshipMovementComponent::ImpulseLegSpeed(Left, FMath::Max(Left, 0.3 * Hold), Off, Turn, Step, Accel, Full, 1.4)) : 0.0;
		}
	}
	else
	{
		// (The captain has moved us with the thrusters or the lifters: then it is there that we stay.)
		if (bPlaceMoved) { HelmPlace.Offset = HelmPlace.bHers ? By->GetActorTransform().InverseTransformVectorNoScale(-Rel) : -Rel; HelmPlace.RangeCm = HelmPlace.Offset.Size(); }
		const FVector Offset = HelmPlace.bHers ? By->GetActorTransform().TransformVectorNoScale(HelmPlace.Offset) : HelmPlace.Offset; Keep(Offset, HelmPlace.RangeCm * 0.05 + 1.0e4);
	}
	bPlaceMoved = false;
	// (The last of it is not crept over for minutes: at rest she is at rest.)
	if (FMath::Abs(Speed) < 200.0 / Scale) { Speed = 0.0; }
	// Something as great as a station between us, or where we are going: she waits, and does not fly into it. (Not for what her nose only goes past as she turns.)
	const bool bOnIt = Degrees(F, ComeAboutTo) < 3.0; const FClockBody* Between = InWay(To, Dist, true);
	// (However slowly: at a fast clock that is far. And the thrusters carry her into it as well.)
	const FVector Flown = F * Speed + (bHelmThrusts ? Push : FVector::ZeroVector); const double Flies = Flown.Size();
	if (const FClockBody* Next = !Between && Flies > 1.0 ? InWay(Flown / Flies, FMath::Min(Flies, Leg / (3.0 * Scale) + Way.Size()) * 3.0 * Scale, false) : nullptr) { Speed = 0.0; bIn = false; bHelmThrusts = false; if (bOnIt || HelmPlace.bWaits) { Between = Next; } }
	if (Between && HelmPlace.Kind == EHelmPlace::Side && !HelmPlace.bRuns && HelmPlace.Asked != 0.0) { Movement->SetThrottle(0.0); return Over(FString::Printf(TEXT("%s is in the way, Captain: there's no going round %s here. All stop."), *Between->Name, *Her)); }
	if (Between) { Speed = 0.0; bIn = false; bHelmThrusts = false; }
	// (The helm has only just been told.)
	if (NoseDelay > 0.f) { bHelmThrusts = false; return true; }

	Movement->SetThrottle(FMath::Sign(Speed) * FMath::Pow(FMath::Min(FMath::Abs(Speed) / Full, 1.0), 1.0 / Power)); HelmPlace.Set = Movement->Throttle;
	if (bHelmThrusts && Movement->ThrusterMaxSpeed > 0.0) { Movement->SetThrusterInput(GetActorTransform().InverseTransformVectorNoScale(Push) / Movement->ThrusterMaxSpeed); }
	// One that will be where we are in a moment is gone over, or under. (Not one that we are only coming up to.)
	const FVector Past = Way - Movement->Velocity; const double Fast = Past.SizeSquared(), T = Fast > 1.0e8 ? -FVector::DotProduct(Rel, Past) / Fast : -1.0;
	if (T > 0.0 && T < 5.0 && bHigh && HelmPlace.Kind != EHelmPlace::Screen && (HelmPlace.Kind == EHelmPlace::Behind ? FVector::DotProduct(Way, To) < -1.0e4 : Dist < Clear * 8.0))
	{
		const FVector Miss = Rel + Past * T; const double Room = Clear - Miss.Size();
		if (Room > 0.0)
		{
			bHelmLifts = true; const double Side = FVector::DotProduct(Miss, GetActorUpVector()) > 0.0 ? -1.0 : 1.0;
			const double Lift = Movement->AltitudeAGLCm < 0.0 ? Movement->VerticalThrustFraction * Full : FMath::Min(Movement->VerticalThrustFraction * Full, Movement->GroundVerticalRate(Movement->AltitudeAGLCm));
			Movement->SetVerticalInput((float)FMath::Clamp(Side * Room * 1.5 / FMath::Max(T, 0.3) / Lift, -1.0, 1.0));
		}
	}

	// (At the edge of it that may come and go: then it is said once, and again when it lasts.)
	HelmPlace.bWaits = Between != nullptr; HelmPlace.bSaid &= HelmPlace.bWaits; HelmPlace.Quiet = FMath::Max(HelmPlace.Quiet - DeltaTime, 0.f);
	if (Between && !HelmPlace.bSaid && HelmPlace.Quiet <= 0.f) { HelmPlace.bSaid = true; HelmPlace.Quiet = 20.f; HelmSays(FString::Printf(TEXT("%s is between us and %s, Captain. Holding till we're clear."), *Between->Name, *Her)); }
	if (bIn && !HelmPlace.bThere)
	{
		HelmPlace.bThere = true;
		HelmSays(HelmPlace.Kind == EHelmPlace::Behind ? FString::Printf(TEXT("We're on her, Captain, %s off."), *SayRange(HelmPlace.RangeCm))
			: HelmPlace.Kind == EHelmPlace::Screen ? FString::Printf(TEXT("%s is between us and them, Captain."), *Her)
			: HelmPlace.Kind == EHelmPlace::Side ? FString::Printf(TEXT("%s is %s, Captain, %s off."), *Her, *SayPlace(FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(To, GetActorRightVector()), FVector::DotProduct(To, F)))), *SayRange(Dist - PlaceBaseCm(By)))
			: HelmPlace.bHers ? FString(TEXT("Alongside, Captain.")) : FString(TEXT("Course and speed matched, Captain.")));
	}
	return true;
}

float AStarshipPawn::PlaceClock() const
{
	// (In a frame of a thirtieth she goes no more than a small part of the way that there is between them.)
	const AActor* By = HelmPlace.Kind != EHelmPlace::None ? NoseOn.Get() : nullptr; if (!By || !Movement) { return TNumericLimits<float>::Max(); }
	return (float)FMath::Max(1.0, 0.15 * 30.0 * HelmPlace.RangeCm / FMath::Max(Movement->Velocity.Size() + SlonkPlaces::WayOn(By, this).Size(), 1.0));
}

// ---------------------------------------------------------------------------------------------------------------------
// A height over the ground

FString AStarshipPawn::WhyNoHeight(double AltitudeCm) const
{
	if (!Movement) { return TEXT("She has no helm to answer."); }
	if (Movement->bLanded) { return TEXT("We're on the ground, Captain."); }
	if (WarpDrive && WarpDrive->IsWarpEngaged()) { return TEXT("Not at warp, Captain."); }
	const APlanetBody* World = Cast<APlanetBody>(Movement->GroundBody.Get());
	if (!World || Movement->AltitudeAGLCm < 0.0) { return TEXT("There's no ground under us, Captain."); }
	if (World->IsGiant()) { return TEXT("There's no ground down there, Captain. It's cloud all the way."); }
	if (Movement->AltitudeAGLCm > MostDescentCm) { return FString::Printf(TEXT("We're %s up, Captain. Bring us under %s first."), *SayRange(Movement->AltitudeAGLCm), *SayRange(MostDescentCm)); }
	if (AltitudeCm <= 0.0 && Movement->AltitudeAGLCm > MostHeightCm && !(AltitudeCm == 0.0 && bKeepsHeight)) { return FString::Printf(TEXT("We're %s up, Captain, too high to follow the ground. Give me a height."), *SayRange(Movement->AltitudeAGLCm)); }
	if (AltitudeCm > MostHeightCm) { return FString::Printf(TEXT("That's no height to follow the ground at, Captain. %s is the most."), *SayRange(MostHeightCm)); }
	return FString();
}

void AStarshipPawn::KeepHeight(double AltitudeCm, bool bCanyon)
{
	if (!WhyNoHeight(AltitudeCm).IsEmpty()) { return; }
	// (None said, it is the one that was ordered before, there or on our way to it; and less than none is the one we have.)
	const double Had = bKeepsHeight && (AltitudeCm == 0.0 || bHeightThere) ? HeightCm : Movement->AltitudeAGLCm;
	if (AutopilotState != 0) { SetAutopilot(0, 0.0, 0.f); }
	SetOrbitHold(false); BelayComeAbout(); Movement->EndScriptedFlight(); Movement->ClearTerrainFollow();
	bKeepsHeight = true; bHeightThere = false; bHeightCanyon = bCanyon; HelmHand = FVector::ZeroVector; HeightCm = FMath::Max(AltitudeCm > 0.0 ? AltitudeCm : Had, Movement->GroundClearanceCm); HeightLeast = Movement->AltitudeAGLCm; HeightHeld = 0.f;
}

void AStarshipPawn::LeaveHeight()
{
	if (!bKeepsHeight) { return; }
	bKeepsHeight = bHelmLifts = false; if (Movement) { Movement->ClearTerrainFollow(); }
}

FVector AStarshipPawn::OverGround(const FVector& Dir) const
{
	const AActor* World = Movement ? Movement->GroundBody.Get() : nullptr; if (!World) { return Dir; }
	const FVector Up = (GetActorLocation() - World->GetActorLocation()).GetSafeNormal(), Flat = Dir - Up * FVector::DotProduct(Dir, Up); return Flat.IsNearlyZero(1.0e-3) ? Dir : Flat.GetSafeNormal();
}

bool AStarshipPawn::IsUnder(const FVector& Dir) const
{
	const AActor* World = Movement ? Movement->GroundBody.Get() : nullptr; return World && FVector::DotProduct(Dir, GetActorLocation() - World->GetActorLocation()) < 0.0;
}

bool AStarshipPawn::IsOverCanyon() const
{
	const APlanetBody* World = Movement ? Cast<APlanetBody>(Movement->GroundBody.Get()) : nullptr; return World && World->Terrain && World->Terrain->SampleAtWorld(GetActorLocation(), 1.0e4).CutCm > 1.0;
}

void AStarshipPawn::TickHeight(float DeltaTime)
{
	if (!bKeepsHeight || !Movement) { return; }
	const APlanetBody* World = Cast<APlanetBody>(Movement->GroundBody.Get());
	if (!World || Movement->AltitudeAGLCm < 0.0 || Movement->bLanded || Movement->bOrbitHold || AutopilotState != 0 || Movement->IsGliding() || Movement->IsCruising() || (WarpDrive && WarpDrive->IsWarpEngaged())) { LeaveHeight(); return; }
	if (!bHeightThere)
	{
		// Down or up on the lifters, the slower the nearer.
		// (Near the ground on a slope her hull is down on what is under one end of it before her middle is as low as that: then it is as low as she comes.)
		const double Diff = HeightCm - Movement->AltitudeAGLCm; if (Movement->AltitudeAGLCm < HeightLeast - 10.0) { HeightLeast = Movement->AltitudeAGLCm; HeightHeld = 0.f; } else { HeightHeld += DeltaTime; }
		const bool bDown = Diff < 0.0 && Movement->AltitudeAGLCm < HeightCm + 3.0e4 && HeightHeld > 0.7f; bHelmLifts = !bDown && FMath::Abs(Diff) >= FMath::Max(1.0e3, HeightCm * 0.03);
		if (bHelmLifts) { Movement->SetVerticalInput((float)FMath::Clamp(Diff / FMath::Max(Movement->GroundVerticalRate(Movement->AltitudeAGLCm) * 0.8, 1.0), -1.0, 1.0)); }
		else { bHeightThere = true; Movement->SetTerrainFollow(HeightCm); Movement->SetCanyonFollow(bHeightCanyon); HelmSays(FString::Printf(TEXT("%s, Captain. Following the %s."), *SayRange(bDown ? Movement->AltitudeAGLCm : HeightCm), bHeightCanyon ? TEXT("canyon") : TEXT("ground"))); }
	}
	else if (!Movement->bTerrainFollow) { LeaveHeight(); return; }   // (something else has had her)
	else { bHelmLifts = false; HeightCm = Movement->HoverAltitudeCm; }   // (PgUp and PgDn)
	// On an even keel as the world goes round under her; to port or starboard, and for as long as the stick is over, as the captain has it.
	if (ComeAboutTime > 0.f) { HelmHand = FVector::ZeroVector; return; }
	const FVector Up = (GetActorLocation() - World->GetActorLocation()).GetSafeNormal();
	const double Nose = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(GetActorForwardVector(), Up), -1.0, 1.0))), Lean = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(GetActorRightVector(), Up), FVector::DotProduct(GetActorUpVector(), Up)));
	Movement->SetSteeringInput(!FMath::IsNearlyZero(HelmHand.X, 0.02) ? (float)HelmHand.X : (float)FMath::Clamp(-Nose * 0.08, -0.6, 0.6), (float)HelmHand.Y, !FMath::IsNearlyZero(HelmHand.Z, 0.02) ? (float)HelmHand.Z : (float)FMath::Clamp(Lean * 0.04, -0.5, 0.5));
	// (It is told us every frame by whoever has the chair. When nobody has there is no hand.)
	HelmHand = FVector::ZeroVector;
}

void AStarshipPawn::HandOnHelm(const FVector& Stick, float Lift, bool bThrusters)
{
	HelmHand = Stick;
	if (DockPilot && DockPilot->HasHelm() && (bThrusters || FMath::Abs(Lift) > 0.3f || Stick.GetAbsMax() > 0.3)) { DockPilot->HandTakes(); }
	// (Half way down, a hand on the lifters is the captain's own height. There, it moves the height that she keeps.)
	if (FMath::Abs(Lift) > 0.15f) { if (bKeepsHeight && !bHeightThere) { LeaveHeight(); } bHelmLifts = false; bPlaceMoved = HelmPlace.Kind != EHelmPlace::None; }
	if (bThrusters && HelmPlace.Kind != EHelmPlace::None) { bHelmThrusts = false; bPlaceMoved = true; }
	if (bThrusters || FMath::Abs(Lift) > 0.15f) { Evading.Hand = 0.5f; }
}
