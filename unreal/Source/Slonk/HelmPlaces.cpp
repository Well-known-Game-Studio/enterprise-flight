// Slonk - what the helm holds till it is told something else: a place by another ship (behind her, with her on one side of us, or
// in company with her), and a height over the ground. All of it is flown, with the rudder, the throttle and the thrusters that the
// captain has. Design in docs/orders-design.md, 4.
#include "StarshipPawn.h"
#include "CloakContact.h"
#include "ContactWatch.h"
#include "GameClock.h"
#include "PlanetBody.h"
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
	static FVector WayOn(const AActor* A) { const AProceduralStarship* S = Cast<AProceduralStarship>(A); return S ? S->Velocity : A->IsA<ASpaceVessel>() || A->IsA<APlanetBody>() || A->IsA<AStarBody>() ? FVector::ZeroVector : A->GetVelocity(); }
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
	const ASpaceVessel* V = Cast<ASpaceVessel>(By); const double R = V ? (double)V->GetBoundingRadiusCm() : By ? By->GetComponentsBoundingBox(true).GetExtent().Size() : 0.0;
	return (Movement ? (double)Movement->FollowMinRadii : 2.5) * R + Ours;
}

FString AStarshipPawn::WhyNoPlace(const AActor* By, EHelmPlace Kind) const
{
	if (!Movement) { return TEXT("She has no helm to answer."); }
	if (Movement->bLanded) { return TEXT("We're on the ground, Captain."); }
	if (!By || !SlonkCloak::CanTrack(By)) { return TEXT("By whom, Captain?"); }
	if (WarpDrive && WarpDrive->IsWarpEngaged()) { return TEXT("Not at warp, Captain."); }
	if (Movement->Harbour.IsValid()) { return TEXT("Not in harbour, Captain."); }
	const AProceduralStarship* Ship = Cast<AProceduralStarship>(By);
	if (Kind != EHelmPlace::Side && !Ship) { return TEXT("It isn't going anywhere, Captain."); }
	if (Ship && Ship->IsInWarp()) { return TEXT("She's at warp, Captain."); }
	// (Two that each keep their place by the other are nowhere.)
	if (Ship && Ship->Conduct && Ship->Conduct->GoesWithUs()) { return TEXT("She's keeping her place by us, Captain."); }
	if (FVector::Dist(By->GetActorLocation(), GetActorLocation()) > MostPlaceCm + PlaceClearCm(By)) { return TEXT("We're too far off, Captain. Shall I lay in a course?"); }
	return FString();
}

void AStarshipPawn::KeepPlace(AActor* By, FHelmPlace Its)
{
	if (!By || !Movement || Its.Kind == EHelmPlace::None) { return; }
	const FVector Rel = By->GetActorLocation() - GetActorLocation(); const double Clear = PlaceClearCm(By), Dist = Rel.Size();
	// (What the captain has set, and not what the helm was making of it by another.)
	const double Asked = HelmPlace.Kind == EHelmPlace::Side ? HelmPlace.Asked : Movement->Throttle;
	LeaveHeight(); SteerTo(Rel.IsNearlyZero() ? GetActorForwardVector() : Rel, FString(), By);
	// (How far off nobody has said: as far as we are now; and to follow her, near enough to see her by.)
	if (Its.RangeCm <= 0.0) { Its.RangeCm = Its.Kind == EHelmPlace::Behind ? FMath::Min(Dist, FMath::Max(1.0e6, Clear * 2.0)) : Its.bHers ? FMath::Min(Dist, FMath::Max(3.0e5, Clear * 1.5)) : Dist; }
	Its.RangeCm = FMath::Max(Its.RangeCm, Clear);
	if (Its.Kind == EHelmPlace::With)
	{
		// Alongside is on the side of her that we are on; and to match her course and speed is to stay where we are by her.
		Its.Offset = Its.bHers ? FVector(0.0, FVector::DotProduct(-Rel, By->GetActorRightVector()) < 0.0 ? -Its.RangeCm : Its.RangeCm, 0.0) : (Dist > 1.0 ? -Rel / Dist : GetActorRightVector()) * Its.RangeCm;
	}
	Its.Asked = Asked; Its.Set = Movement->Throttle; HelmPlace = Its;
	// (She is to have moved for this frame before we look where she is, as when an orbit is held.)
	PlaceBy = By; AddTickPrerequisiteActor(By); Movement->AddTickPrerequisiteActor(By);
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
	if (HelmPlace.Kind == EHelmPlace::Behind) { ForgetPlace(); } else if (HelmPlace.Kind == EHelmPlace::With || HelmPlace.bRuns) { BelayComeAbout(); }
}

double AStarshipPawn::SpeedAsked() const { return !Movement ? 0.0 : HelmPlace.Kind == EHelmPlace::Side && !HelmPlace.bRuns ? HelmPlace.Asked : Movement->Throttle; }

void AStarshipPawn::AskSpeed(double Throttle)
{
	if (!Movement) { return; }
	// (Going round somebody the helm goes no faster than she can turn, not for one frame.)
	if (HelmPlace.Kind == EHelmPlace::Side && !HelmPlace.bRuns) { HelmPlace.Asked = FMath::Clamp(Throttle, -Movement->ReverseThrottleLimit, 1.0); } else { Movement->SetThrottle(Throttle); }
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
	if (AutopilotState != 0 || (WarpDrive && WarpDrive->IsWarpEngaged())) { return Over(FString()); }

	const FVector Rel = By->GetActorLocation() - GetActorLocation(); const double Dist = FMath::Max(Rel.Size(), 1.0); const FVector To = Rel / Dist, F = GetActorForwardVector(), Way = WayOn(By);
	const double Clear = PlaceClearCm(By), Step = UGameClockSubsystem::Sim(this, DeltaTime), Scale = DeltaTime > 1.0e-4f ? FMath::Max(Step / DeltaTime, 1.0) : 1.0;
	const double Turn = FMath::Min(Movement->MaxPitchRate, Movement->MaxYawRate) / Scale, Accel = Movement->ImpulseAcceleration, Full = Movement->FullImpulseSpeed, Power = FMath::Max((double)Movement->ThrottleExponent, 0.1);
	const double Round = RoundRate / Scale * Dist;
	// (Carried off by a wormhole, or left behind by one that is faster than we are.)
	if (Dist > MostPlaceCm * 2.0 + Clear) { return Over(FString::Printf(TEXT("%s is too far off to keep our place by, Captain. Steady as she goes."), *Her)); }

	// A hand on the throttle. Going round her it is how fast we go; by one that is under way it was the helm's to say, and is not any more.
	if (!FMath::IsNearlyEqual(Movement->Throttle, HelmPlace.Set, 1.0e-9))
	{
		if (HelmPlace.Kind == EHelmPlace::Side && !HelmPlace.bRuns) { HelmPlace.Asked = Movement->Throttle; }
		else if (HelmPlace.Kind == EHelmPlace::Behind) { ForgetPlace(); HelmSays(TEXT("The throttle's yours, Captain. Our nose is on her still.")); return true; }
		else { return Over(TEXT("The throttle's yours, Captain. Steady as she goes.")); }
	}

	// Something between us as great as a world: she waits, and does not fly into it.
	const FClockBody* Between = nullptr;
	for (const FClockBody& B : ClockBodies)
	{
		const AActor* A = B.Actor.Get(); if (!A || A == By || !(A->IsA<APlanetBody>() || A->IsA<AStarBody>())) { continue; }
		const FVector At = A->GetActorLocation() - GetActorLocation(); const double T = FVector::DotProduct(At, To);
		if (T > 0.0 && T < Dist && FVector::Dist(To * T, At) < B.RadiusCm) { Between = &B; break; }
	}

	// No nearer to it in one step than half of what is left.
	auto Closing = [&](double Left) { return FMath::Min(UStarshipMovementComponent::ApproachSpeed(Left, Accel, Full, 1.4), Left * 0.5 / FMath::Max(Step, 1.0e-6)); };
	double Speed = 0.0; bool bIn = false; FVector Push = FVector::ZeroVector;
	// To a place that goes as she goes (At, from where we are), and there with her.
	auto Keep = [&](const FVector& Offset, double Near)
	{
		const FVector At = Rel + Offset, Goes = HelmPlace.Was.IsZero() || Step < 1.0e-6 ? FVector::ZeroVector : ((Offset - HelmPlace.Was) / Step).GetClampedToMaxSize(Way.Size()); HelmPlace.Was = Offset;
		const double Left = At.Size(); const bool bUnderWay = Way.SizeSquared() > FMath::Square(1.0e4); const FVector Course = bUnderWay ? Way.GetSafeNormal() : By->GetActorForwardVector();
		// (Ahead of it we ease off, and let her come up; we do not turn round for it.)
		FVector Besides = Left > 1.0 ? At / Left * Closing(Left) : FVector::ZeroVector; const double Back = -FVector::DotProduct(Besides, Course), Ease = 0.6 * Way.Size(); if (bUnderWay && Back > Ease) { Besides *= Ease / Back; }
		const FVector Want = Way + Goes + Besides; const bool bDrive = bUnderWay || Left > 1.5e5;
		ComeAboutTo = bDrive && !Want.IsNearlyZero() ? Want.GetSafeNormal() : Course; const double Off = Degrees(F, ComeAboutTo);
		if (bDrive) { Speed = FMath::Min(FMath::Max(FVector::DotProduct(Want, F), 0.0), Off < 3.0 ? Full : Way.Size() + UStarshipMovementComponent::TurningSpeed(FMath::Max(Left, 1.0e4), Off, Turn)); }
		// (The last of it by the thrusters.)
		if (Left < 2.0e5) { bHelmThrusts = true; Push = (Want - F * Speed).GetClampedToMaxSize(Movement->ThrusterMaxSpeed); }
		bIn = Left < Near && Off < 4.0;
	};
	if (HelmPlace.Kind == EHelmPlace::Behind)
	{
		ComeAboutTo = To; const double Off = Degrees(F, To), Left = Dist - HelmPlace.RangeCm, Along = Off < 60.0 ? FMath::Max(FVector::DotProduct(Way, F), 0.0) : 0.0;
		// As fast as she goes from us, and the faster the further she is ahead of the place. (Coming at us she is let by.)
		Speed = Left > 0.0 ? Along + UStarshipMovementComponent::ImpulseLegSpeed(Left, Dist, Off, Turn, Step, Accel, Full, 1.4) : Along - Closing(-Left);
		bIn = FMath::Abs(Left) < HelmPlace.RangeCm * 0.05 + 2.0e4 && Off < 4.0;
	}
	else if (HelmPlace.Kind == EHelmPlace::Side)
	{
		const double Side = HelmPlace.Bearing < 0.0 ? -1.0 : 1.0, Size = FMath::Abs(HelmPlace.Bearing); const bool bAhead = Size < 20.0, bAstern = Size > 160.0;
		// One that goes too fast to be gone round: we run with her, and she is on that side of us all the way. (Not till she is a good deal slower is it round her again.)
		const double Goes = Way.Size(); HelmPlace.bRuns = !bAstern && Goes > 1.0e4 && Goes > (HelmPlace.bRuns ? 0.25 : 0.4) * Round;
		if (HelmPlace.bRuns)
		{
			// (Her place is on our level as we are when she has us on her own course: up is as near our own as it can be.)
			const FVector Course = Way / Goes; FVector Up = GetActorUpVector() - Course * FVector::DotProduct(GetActorUpVector(), Course); Up = Up.IsNearlyZero(0.01) ? GetActorRightVector() : Up.GetSafeNormal();
			Keep(-Course.RotateAngleAxis(HelmPlace.Bearing, Up) * HelmPlace.RangeCm, HelmPlace.RangeCm * 0.05 + 2.0e4);
		}
		else
		{
			HelmPlace.Was = FVector::ZeroVector;
			const double Sign = HelmPlace.Asked < 0.0 ? -1.0 : 1.0, Asked = FMath::Pow(FMath::Abs(HelmPlace.Asked), Power) * Full, Beam = FMath::IsNearlyEqual(Size, 90.0) ? 1.0 : 0.0;
			// (Carried a long way past, she comes straight back to it, and as fast as that can be done.)
			const double Far = Asked > 0.0 ? Beam * FMath::Clamp((Dist / HelmPlace.RangeCm - 1.3) / 0.7, 0.0, 1.0) : 0.0, Rate = FMath::Max(FMath::Min(Asked, bAstern ? Full : Round), Far > 0.0 ? UStarshipMovementComponent::ImpulseLegSpeed(Dist - HelmPlace.RangeCm, Dist, Degrees(F, To), Turn, Step, Accel, Full, 1.4) : 0.0);
			HelmPlace.bMost = !bAstern && Asked > Round;
			// On the beam she is kept as far off as she was. On any other bearing she is only not run into: near her it is widened till we are going round.
			const double Out = FMath::Clamp((HelmPlace.RangeCm - Dist) / (0.3 * HelmPlace.RangeCm), -1.0, 1.0), Near = FMath::Clamp((Clear * 1.6 - Dist) / (Clear * 0.6), 0.0, 1.0);
			const double Bearing = Side * (Beam > 0.0 ? 90.0 + Sign * (BendDeg * Out - (75.0 - BendDeg) * Far) : bAhead || bAstern ? Size : FMath::Max(Size, 125.0 * Near));
			// (Turned about our own upright, as near as it can be square to her; and what she stands above our wings by, we lean to.)
			FVector Up = GetActorUpVector(); Up = Up - To * FVector::DotProduct(Up, To); Up = Up.IsNearlyZero(0.01) ? FVector::CrossProduct(To, GetActorRightVector()).GetSafeNormal() : Up.GetSafeNormal();
			const FVector Head = To.RotateAngleAxis(-Bearing, Up).GetSafeNormal(), Want = Way + Head * Sign * Rate;
			ComeAboutTo = Sign > 0.0 && Goes > 1.0e4 && Rate > Goes ? Want.GetSafeNormal() : Head; const double Off = Degrees(F, ComeAboutTo);
			Speed = Off < 60.0 ? FVector::DotProduct(Want, F) : Sign * FMath::Min(Rate, Round * 0.5); if (bAhead) { Speed = FMath::Min(Speed, FMath::Max(FVector::DotProduct(Way, F), 0.0) + Closing(FMath::Max(Dist - Clear, 0.0))); }
			const double High = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(To, GetActorUpVector()), -1.0, 1.0)));
			if (Movement->AltitudeAGLCm < 0.0 && !bAhead && !bAstern) { PlaceRoll = FMath::Clamp(-Side * High * 0.05, -0.4, 0.4); }
			bIn = Off < 6.0 && (bAhead || bAstern || FMath::Abs(High) < 10.0);
		}
	}
	else
	{
		// (The captain has moved us with the thrusters: then it is there that we stay.)
		if (bPlaceMoved) { HelmPlace.Offset = HelmPlace.bHers ? By->GetActorTransform().InverseTransformVectorNoScale(-Rel) : -Rel; HelmPlace.RangeCm = HelmPlace.Offset.Size(); }
		const FVector Offset = HelmPlace.bHers ? By->GetActorTransform().TransformVectorNoScale(HelmPlace.Offset) : HelmPlace.Offset; Keep(Offset, HelmPlace.RangeCm * 0.05 + 1.0e4);
	}
	bPlaceMoved = false;
	if (Between) { Speed = 0.0; bIn = false; bHelmThrusts = false; }
	// (The helm has only just been told.)
	if (NoseDelay > 0.f) { bHelmThrusts = false; return true; }

	Movement->SetThrottle(FMath::Sign(Speed) * FMath::Pow(FMath::Min(FMath::Abs(Speed) / Full, 1.0), 1.0 / Power)); HelmPlace.Set = Movement->Throttle;
	if (bHelmThrusts && Movement->ThrusterMaxSpeed > 0.0) { Movement->SetThrusterInput(GetActorTransform().InverseTransformVectorNoScale(Push) / Movement->ThrusterMaxSpeed); }
	// One that will be where we are in a moment is gone over, or under. (Not one that we are only coming up to.)
	const FVector Past = Way - Movement->Velocity; const double Fast = Past.SizeSquared(), T = Fast > 1.0e8 ? -FVector::DotProduct(Rel, Past) / Fast : -1.0;
	if (T > 0.0 && T < 5.0 && Movement->AltitudeAGLCm < 0.0 && (HelmPlace.Kind == EHelmPlace::Behind ? FVector::DotProduct(Way, To) < -1.0e4 : Dist < Clear * 8.0))
	{
		const FVector Miss = Rel + Past * T; const double Room = Clear - Miss.Size();
		if (Room > 0.0)
		{
			bHelmLifts = true; const double Side = FVector::DotProduct(Miss, GetActorUpVector()) > 0.0 ? -1.0 : 1.0;
			Movement->SetVerticalInput((float)FMath::Clamp(Side * Room * 1.5 / FMath::Max(T, 0.3) / (Movement->VerticalThrustFraction * Full), -1.0, 1.0));
		}
	}

	if ((Between != nullptr) != HelmPlace.bWaits)
	{
		HelmPlace.bWaits = Between != nullptr; if (Between) { HelmSays(FString::Printf(TEXT("%s is between us and %s, Captain. Holding till we're clear."), *Between->Name, *Her)); }
	}
	if (bIn && !HelmPlace.bThere)
	{
		HelmPlace.bThere = true;
		HelmSays(HelmPlace.Kind == EHelmPlace::Behind ? FString::Printf(TEXT("We're on her, Captain, %s off."), *SayRange(HelmPlace.RangeCm))
			: HelmPlace.Kind == EHelmPlace::Side ? FString::Printf(TEXT("%s is %s, Captain, %s off."), *Her, *SayPlace(HelmPlace.Bearing), *SayRange(Dist))
			: HelmPlace.bHers ? FString(TEXT("Alongside, Captain.")) : FString(TEXT("Course and speed matched, Captain.")));
	}
	return true;
}

float AStarshipPawn::PlaceClock() const
{
	// (In a frame of a thirtieth she goes no more than a small part of the way that there is between them.)
	const AActor* By = HelmPlace.Kind != EHelmPlace::None ? NoseOn.Get() : nullptr; if (!By || !Movement) { return TNumericLimits<float>::Max(); }
	return (float)FMath::Max(1.0, 0.15 * 30.0 * HelmPlace.RangeCm / FMath::Max(Movement->Velocity.Size() + SlonkPlaces::WayOn(By).Size(), 1.0));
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
	if (Movement->AltitudeAGLCm > MostHeightCm) { return FString::Printf(TEXT("We're %s up, Captain. Bring us under %s first."), *SayRange(Movement->AltitudeAGLCm), *SayRange(MostHeightCm)); }
	if (AltitudeCm > MostHeightCm) { return FString::Printf(TEXT("That's no height to follow the ground at, Captain. %s is the most."), *SayRange(MostHeightCm)); }
	return FString();
}

void AStarshipPawn::KeepHeight(double AltitudeCm, bool bCanyon)
{
	if (!WhyNoHeight(AltitudeCm).IsEmpty()) { return; }
	if (AutopilotState != 0) { SetAutopilot(0, 0.0, 0.f); }
	SetOrbitHold(false); BelayComeAbout(); Movement->EndScriptedFlight();
	bKeepsHeight = true; bHeightThere = false; bHeightCanyon = bCanyon; HelmHand = FVector::ZeroVector; HeightCm = FMath::Max(AltitudeCm > 0.0 ? AltitudeCm : Movement->AltitudeAGLCm, Movement->GroundClearanceCm);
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
		const double Diff = HeightCm - Movement->AltitudeAGLCm; bHelmLifts = FMath::Abs(Diff) >= FMath::Max(1.0e3, HeightCm * 0.03);
		if (bHelmLifts) { Movement->SetVerticalInput((float)FMath::Clamp(Diff / FMath::Max(Movement->GroundVerticalRate(Movement->AltitudeAGLCm) * 0.8, 1.0), -1.0, 1.0)); }
		else { bHeightThere = true; Movement->SetTerrainFollow(HeightCm); Movement->SetCanyonFollow(bHeightCanyon); HelmSays(FString::Printf(TEXT("%s, Captain. Following the %s."), *SayRange(HeightCm), bHeightCanyon ? TEXT("canyon") : TEXT("ground"))); }
	}
	else if (!Movement->bTerrainFollow) { LeaveHeight(); return; }   // (something else has had her)
	else { bHelmLifts = false; HeightCm = Movement->HoverAltitudeCm; }   // (PgUp and PgDn)
	// On an even keel as the world goes round under her; to port or starboard, and for as long as the stick is over, as the captain has it.
	if (ComeAboutTime > 0.f) { return; }
	const FVector Up = (GetActorLocation() - World->GetActorLocation()).GetSafeNormal();
	const double Nose = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(GetActorForwardVector(), Up), -1.0, 1.0))), Lean = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(GetActorRightVector(), Up), FVector::DotProduct(GetActorUpVector(), Up)));
	Movement->SetSteeringInput(!FMath::IsNearlyZero(HelmHand.X, 0.02) ? (float)HelmHand.X : (float)FMath::Clamp(-Nose * 0.08, -0.6, 0.6), (float)HelmHand.Y, !FMath::IsNearlyZero(HelmHand.Z, 0.02) ? (float)HelmHand.Z : (float)FMath::Clamp(Lean * 0.04, -0.5, 0.5));
}

void AStarshipPawn::HandOnHelm(const FVector& Stick, float Lift, bool bThrusters)
{
	HelmHand = Stick;
	// (Half way down, a hand on the lifters is the captain's own height. There, it moves the height that she keeps.)
	if (FMath::Abs(Lift) > 0.15f) { if (bKeepsHeight && !bHeightThere) { LeaveHeight(); } bHelmLifts = false; }
	if (bThrusters && HelmPlace.Kind != EHelmPlace::None) { bHelmThrusts = false; bPlaceMoved = true; }
}
