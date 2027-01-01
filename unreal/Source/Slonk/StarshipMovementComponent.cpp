#include "StarshipMovementComponent.h"
#include "HullScarComponent.h"

#include "EngineUtils.h"
#include "GameClock.h"
#include "PhotonTorpedo.h"
#include "PlanetBody.h"
#include "PlanetTerrainComponent.h"
#include "StarBody.h"
#include "GlassWorld.h"
#include "FloatingOriginComponent.h"
#include "SlonkGameMode.h"
#include "SpaceVessel.h"
#include "WormholeMouth.h"

#include "Components/SceneComponent.h"
#include "Algo/BinarySearch.h"
#include "Async/ParallelFor.h"
#include "PlanetTerrain.h"
#include "LandDetail.h"

UStarshipMovementComponent::UStarshipMovementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	bUpdateOnlyIfRendered = false;
	bAutoUpdateTickRegistration = true;
}

void UStarshipMovementComponent::SetThrottle(double NewThrottle)
{
	Throttle = FMath::Clamp(NewThrottle, -ReverseThrottleLimit, 1.0);
}

void UStarshipMovementComponent::AdjustThrottle(double Delta)
{
	SetThrottle(Throttle + Delta);
}

void UStarshipMovementComponent::SetSteeringInput(float Pitch, float Yaw, float Roll)
{
	SteeringInput = FVector(FMath::Clamp(Pitch, -1.f, 1.f), FMath::Clamp(Yaw, -1.f, 1.f), FMath::Clamp(Roll, -1.f, 1.f));
}

void UStarshipMovementComponent::AddSteeringInput(float Pitch, float Yaw, float Roll)
{
	SteeringInput.X = FMath::Clamp(SteeringInput.X + Pitch, -1.0, 1.0);
	SteeringInput.Y = FMath::Clamp(SteeringInput.Y + Yaw, -1.0, 1.0);
	SteeringInput.Z = FMath::Clamp(SteeringInput.Z + Roll, -1.0, 1.0);
}

void UStarshipMovementComponent::SetWarp(bool bActive, double InWarpSpeed)
{
	if (bActive)
	{
		ClearOrbitHold();
	}
	bWarpActive = bActive;
	WarpSpeed = FMath::Max(0.0, InWarpSpeed);
}

FVector UStarshipMovementComponent::GetNormalizedAngularVelocity() const
{
	return FVector(
		MaxPitchRate > 0.f ? AngularVelocity.Pitch / MaxPitchRate : 0.f,
		MaxYawRate > 0.f ? AngularVelocity.Yaw / MaxYawRate : 0.f,
		MaxRollRate > 0.f ? AngularVelocity.Roll / MaxRollRate : 0.f);
}

void UStarshipMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!UpdatedComponent || ShouldSkipUpdate(DeltaTime) || DeltaTime <= 0.f)
	{
		SteeringInput = FVector::ZeroVector;
		ThrusterInput = FVector::ZeroVector;
		return;
	}

	// Clamp huge hitches so a frame spike never flings the ship across the system.
	DeltaTime = FMath::Min(DeltaTime, 0.1f);
	// The world's seconds this frame: translation, speed and the orbit run on them; attitude and the inputs keep the
	// frame's own, so the ship steers the same at x3600 as at x1 (docs/time-design.md).
	float SimDt = UGameClockSubsystem::Sim(this, DeltaTime);
	// In a wormhole's reach, or coming into it this frame: the frame's own seconds (the clock's hold for a wormhole takes
	// only from the next frame, and a mouth just made is not yet among those it holds for), so the transit is never taken
	// up with a dilated step that could carry it through and out at once.
	// (The player's ship alone, as only it is taken through: any other near a mouth keeps the clock's seconds.)
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	const bool bPlayerShip = OwnerPawn && OwnerPawn->IsPlayerControlled();
	bool bInReach = false;
	if (bPlayerShip)
	{
		const FVector Here0 = UpdatedComponent->GetComponentLocation(), There0 = Here0 + Velocity * SimDt;
		bInReach = (Wormhole.IsValid() && Wormhole->IsInTransit()) || AWormholeMouth::FindReach(GetWorld(), Here0, nullptr, &There0) != nullptr;
		// (In a station's harbour as well, for the same reason: at rest there she does not hold the clock, and the first touch of the
		// throttle would carry her a sixtieth of a minute's way.)
		if (bInReach || Harbour.IsValid()) { SimDt = DeltaTime; }
	}
	// Within a wormhole's reach no orbit's hold nor glide: they move the ship by their own rules, past the transit (which
	// would keep its view and light and the clock's hold while another moved the ship), and before it is taken up (which
	// would let it pass through the reach without going through).
	if (bInReach)
	{
		if (bOrbitHold) { ClearOrbitHold(); }
		if (bCruising) { UE_LOG(LogTemp, Log, TEXT("Cruise: ended in a wormhole's reach")); }
		bGliding = false;
		bCruising = false;
	}
	// A glide or a cruise takes no steering, and lights no thrusters by what was last steered.
	if (bGliding || bCruising)
	{
		LastSteeringInput = LastThrusterInput = FVector::ZeroVector;
		LastVerticalInput = 0.f;
		bProximityLimited = false;
	}

	if (bLanded)
	{
		HoldLanded(DeltaTime);
		if (bLanded)
		{
			return;
		}
	}

	if (bMoored)
	{
		bPulled = SteeringInput.GetAbsMax() > 0.4 || ThrusterInput.GetAbsMax() > 0.3 || FMath::Abs(VerticalInput) > 0.3f || !FMath::IsNearlyZero(Throttle, 0.001);
		bGliding = bCruising = bOrbitHold = false; Throttle = 0.0; Velocity = FVector::ZeroVector; AngularVelocity = FRotator::ZeroRotator;
		LastSteeringInput = LastThrusterInput = SteeringInput = ThrusterInput = FVector::ZeroVector; LastVerticalInput = VerticalInput = 0.f;
		ApplyTerrainFloor(DeltaTime);
		UpdateComponentVelocity();
		return;
	}

	if (bGliding)
	{
		TickGlide(DeltaTime);
		UpdateComponentVelocity();
		SteeringInput = FVector::ZeroVector;
		VerticalInput = 0.f;
		ThrusterInput = FVector::ZeroVector;
		return;
	}

	if (bCruising)
	{
		TickCruise(DeltaTime);
		ApplyTerrainFloor(DeltaTime);
		UpdateComponentVelocity();
		SteeringInput = FVector::ZeroVector;
		VerticalInput = 0.f;
		ThrusterInput = FVector::ZeroVector;
		return;
	}

	// ---- Attitude ----
	const float SteerScale = bWarpActive ? WarpSteeringScale : 1.f;
	const FRotator TargetRates(
		SteeringInput.X * MaxPitchRate * SteerScale,
		SteeringInput.Y * MaxYawRate * SteerScale,
		FMath::Clamp(SteeringInput.Z + (bWarpActive ? 0.0 : Lean), -1.0, 1.0) * MaxRollRate * SteerScale);

	// Frame-rate independent exponential approach to the target rates.
	const float Alpha = 1.f - FMath::Exp(-AngularResponse * DeltaTime);
	AngularVelocity.Pitch = FMath::Lerp(AngularVelocity.Pitch, TargetRates.Pitch, Alpha);
	AngularVelocity.Yaw = FMath::Lerp(AngularVelocity.Yaw, TargetRates.Yaw, Alpha);
	AngularVelocity.Roll = FMath::Lerp(AngularVelocity.Roll, TargetRates.Roll, Alpha);

	const FQuat CurrentQuat = UpdatedComponent->GetComponentQuat();
	// Body-frame rotation: compose the small delta on the right so pitch/yaw/roll are relative to the hull.
	const FQuat DeltaQuat(FRotator(AngularVelocity.Pitch * DeltaTime, AngularVelocity.Yaw * DeltaTime, AngularVelocity.Roll * DeltaTime));
	const FQuat NewQuat = (CurrentQuat * DeltaQuat).GetNormalized();

	// ---- Linear ----
	const FVector Forward = NewQuat.GetForwardVector();
	const FVector Up = NewQuat.GetUpVector();
	const FVector Here = UpdatedComponent->GetComponentLocation();
	LastVerticalInput = VerticalInput;
	LastThrusterInput = ThrusterInput;
	LastSteeringInput = SteeringInput;
	bProximityLimited = false;

	// Orbit hold: station-keeping around a body. Attitude stays free; translation follows the circle.
	if (bOrbitHold && !bWarpActive)
	{
		if (!OrbitBody)
		{
			ClearOrbitHold();
		}
		else
		{
			const FVector Center = OrbitBody->GetActorLocation();
			const FVector R = Here - Center;
			const double Dist = R.Size();
			const FVector Radial = Dist > 1.0 ? R / Dist : FVector::UpVector;
			// Vertical thrust raises or lowers the orbit.
			const double MinRadius = GetOrbitMinRadius();
			// Range changes scale with the range itself, so a 5 km formation and a 50,000 km orbit both adjust sensibly.
			const double RangeRate = bFollowingVessel ? OrbitRadiusTarget * 0.5 : VerticalThrustFraction * FullImpulseSpeed;
			OrbitRadiusTarget = FMath::Max(OrbitRadiusTarget + VerticalInput * RangeRate * DeltaTime, MinRadius);
			// Ease toward the wanted range (a few seconds) instead of snapping.
			OrbitRadius = FMath::Max(FMath::Lerp(OrbitRadius, OrbitRadiusTarget, 1.0 - FMath::Exp(-1.2 * DeltaTime)), MinRadius);
			const double Speed = GetOrbitSpeed();
			const double Angle = Speed * SimDt / FMath::Max(OrbitRadius, 1.0);
			FVector NewRadial = Radial.RotateAngleAxisRad(Angle, OrbitAxis).GetSafeNormal();
			// (Evading, she is thrown about in it: a little higher or lower, sooner or later, or off to one side, and the orbit goes on from there.)
			Thrown = Jink;
			if (!Jink.IsZero())
			{
				const FVector Moved = NewRadial * OrbitRadius + Jink * DeltaTime; const double Now = FMath::Max(Moved.Size(), MinRadius);
				OrbitRadiusTarget = FMath::Max(OrbitRadiusTarget + Now - OrbitRadius, MinRadius); OrbitRadius = Now; NewRadial = Moved.GetSafeNormal(UE_SMALL_NUMBER, NewRadial);
				OrbitAxis = FVector::VectorPlaneProject(OrbitAxis, NewRadial).GetSafeNormal(UE_SMALL_NUMBER, OrbitAxis);
			}
			const FVector NewPos = Center + NewRadial * OrbitRadius;
			Velocity = (NewPos - Here) / FMath::Max(SimDt, 1e-6f);
			FQuat OrbitQuat = NewQuat;
			if (bOrbitFaceBody && SteeringInput.IsNearlyZero(0.02))
			{
				// Nose on the body, orbit plane level: the planet sits ahead and slides past as we circle.
				const FQuat Want = FRotationMatrix::MakeFromXZ(-NewRadial, OrbitAxis).ToQuat();
				OrbitQuat = FQuat::Slerp(OrbitQuat, Want, 1.f - FMath::Exp(-OrbitFaceRate * DeltaTime)).GetNormalized();
				AngularVelocity = FRotator::ZeroRotator;
			}
			UpdatedComponent->MoveComponent(NewPos - Here, OrbitQuat, /*bSweep*/ false, nullptr, MOVECOMP_NoFlags, ETeleportType::TeleportPhysics);
			if (Angle != 0.0) { OnTakenRound.Broadcast(*OrbitBody, FQuat(OrbitAxis, Angle)); }
			// (She is not carried or held up in an orbit; but how high she is, and over what, is asked of her there as anywhere.)
			ApplyTerrainFloor(DeltaTime);
			UpdateComponentVelocity();
			SteeringInput = FVector::ZeroVector;
			VerticalInput = 0.f;
			ThrusterInput = FVector::ZeroVector;
			return;
		}
	}

	if (bWarpActive)
	{
		// The warp drive owns the speed profile; we follow it exactly unless a body is in the way.
		Velocity = Forward * WarpSpeed;
	}
	else
	{
		// Manoeuvring thrusters add a small body-frame velocity on top of the impulse drive: enough to translate
		// alongside a station or back out of a dock, nothing like the drive itself.
		const FVector Right = NewQuat.GetRightVector();
		if (!Jink.IsZero() && ThrusterMaxSpeed > 0.0)
		{
			const FVector J = NewQuat.UnrotateVector(Jink) / ThrusterMaxSpeed;
			ThrusterInput = FVector(FMath::Clamp(ThrusterInput.X + J.X, -1.0, 1.0), FMath::Clamp(ThrusterInput.Y + J.Y, -1.0, 1.0), FMath::Clamp(ThrusterInput.Z + J.Z, -1.0, 1.0)); LastThrusterInput = ThrusterInput;
		}
		const FVector Thrusters = Thrown = (Forward * ThrusterInput.X + Right * ThrusterInput.Y + Up * ThrusterInput.Z) * ThrusterMaxSpeed;
		// Vertical thrust: a fraction of full impulse in deep space (1500 km/s), but near a planet a climb rate that
		// grows with the square root of the height above ground: 60 m/s at 100 m, 190 at 1 km, 600 at 10 km. The
		// fixed fraction was 1500 km/s next to the ground, and only felt fine going down because the terrain
		// floor swallowed it at the clearance height.
		double VerticalSpeed = VerticalThrustFraction * FullImpulseSpeed;
		if (AltitudeAGLCm >= 0.0)
		{
			VerticalSpeed = FMath::Min(VerticalSpeed, GroundVerticalRate(AltitudeAGLCm));
		}
		double ImpulseSpeed = GetImpulseTargetSpeed();
		if (Harbour.IsValid())
		{
			VerticalSpeed = FMath::Min(VerticalSpeed, HarbourMaxSpeed);
			ImpulseSpeed = FMath::Clamp(ImpulseSpeed, -HarbourMaxSpeed, HarbourLimit());
		}
		const FVector TargetVelocity = Forward * ImpulseSpeed + Up * (VerticalInput * VerticalSpeed) + Thrusters;
		const FVector DeltaV = TargetVelocity - Velocity;
		// Acceleration-limited, and with a response time also a fraction of the gap each tick: the shuttle at
		// 2 g took four minutes to stop from 5 km/s, and a tap of the throttle took seconds to show.
		double MaxDeltaV = ImpulseAcceleration * SimDt;
		if (SpeedResponseSeconds > 0.f)
		{
			MaxDeltaV = FMath::Max(MaxDeltaV, DeltaV.Size() * (1.0 - FMath::Exp(-SimDt / SpeedResponseSeconds)));
		}
		if (TargetVelocity.SizeSquared() > Velocity.SizeSquared()) { MaxDeltaV *= UHullScarComponent::Thrust(GetOwner()); }
		Velocity += DeltaV.GetClampedToMaxSize(MaxDeltaV);
	}
	// Automatic braking: when the heading would carry us into a body, scale the whole velocity so the
	// closing rate never exceeds the cap (scaling keeps the heading; clamping one axis bled thrust sideways).
	{
		const FVector Dir = Velocity.GetSafeNormal();
		const FVector ToBody = UpdateProximity(Here, Dir, SimDt);
		if (!ToBody.IsNearlyZero())
		{
			const double Closing = FVector::DotProduct(Velocity, ToBody);
			if (Closing > ProximityCap)
			{
				Velocity *= ProximityCap / Closing;
				bProximityLimited = true;
			}
			// The unswept warp move never reaches the surface in one step, whatever the step: the floor speed times
			// a dilated frame can be more than what is left (the sweep and the terrain floor stop the impulse move).
			if (bWarpActive && ProximitySurface > 0.0)
			{
				const double Step = FVector::DotProduct(Velocity, ToBody) * SimDt;
				if (Step > ProximitySurface * 0.5)
				{
					Velocity *= ProximitySurface * 0.5 / Step;
					bProximityLimited = true;
				}
			}
		}
	}

	// Within a wormhole's reach: moved in its own terms (unswept: the world's picture of the throat is squeezed to a
	// sphere, and its far mouth's side may be light-years off).
	const FVector MoveEnd = Here + Velocity * SimDt;
	if (AWormholeMouth* Hole = AWormholeMouth::FindReach(GetWorld(), Here, Wormhole.Get(), &MoveEnd))
	{
		if (Hole->MoveShip(*this, Velocity, NewQuat, SimDt))
		{
			Wormhole = Hole;
			// The ground about it as for any move (what it stands over, how high, the air's pressure and the terrain's
			// clearance), so none is left from before a crossing: a floor's push moves the ship, and the wormhole takes it
			// up again from where it is (its move since the transit set it).
			ApplyTerrainFloor(DeltaTime);
			UpdateComponentVelocity();
			SteeringInput = FVector::ZeroVector;
			VerticalInput = 0.f;
			ThrusterInput = FVector::ZeroVector;
			return;
		}
	}
	Wormhole = nullptr;

	const FVector Delta = Velocity * SimDt;

	if (bWarpActive)
	{
		// No sweeping at warp: nothing in a game world should stop a ship doing 10^10 cm/s.
		UpdatedComponent->MoveComponent(Delta, NewQuat, /*bSweep*/ false, nullptr, MOVECOMP_NoFlags, ETeleportType::TeleportPhysics);
	}
	else
	{
		FHitResult Hit;
		SafeMoveUpdatedComponent(Delta, NewQuat, /*bSweep*/ true, Hit);
		// A torpedo that she runs into bursts on her (and may be gone by now), and does not stop her: she goes on for the rest of the way.
		FVector Rest = Delta;
		for (int32 n = 0; n < 4 && Hit.IsValidBlockingHit() && (!Hit.GetActor() || Hit.GetActor()->IsA<APhotonTorpedo>()); ++n)
		{
			if (UPrimitiveComponent* Hull = Hit.GetActor() ? Cast<UPrimitiveComponent>(UpdatedComponent) : nullptr) { Hull->IgnoreActorWhenMoving(Hit.GetActor(), true); }
			Rest *= 1.0 - Hit.Time; Hit = FHitResult(); SafeMoveUpdatedComponent(Rest, NewQuat, /*bSweep*/ true, Hit);
		}
		if (Hit.IsValidBlockingHit())
		{
			// Bounce a little off whatever we hit and kill the throttle.
			ImpactSpeed = FMath::Abs(FVector::DotProduct(Velocity, Hit.Normal));
			const FVector Reflected = FMath::GetReflectionVector(Velocity, Hit.Normal) * 0.1;
			Velocity = Reflected;
			Throttle = 0.0;
			OnCollision.Broadcast(Hit);
		}
	}

	ApplyTerrainFloor(DeltaTime);

	// The ground ahead built before the ship gets there: where it will be in one, two and four seconds at its speed over
	// the ground, while it flies low over a world (under 100 km) faster than a walk; else none.
	{
		APlanetBody* Over = Cast<APlanetBody>(GroundBody.Get());
		TArray<FVector> Points;
		if (Over && !bWarpActive && AltitudeAGLCm >= 0.0 && AltitudeAGLCm < 1.0e7 && Velocity.SizeSquared() > FMath::Square(3000.0))
		{
			const FVector Here2 = UpdatedComponent->GetComponentLocation();
			for (const double Tau : { 1.0, 2.0, 4.0 }) { Points.Add(Here2 + Velocity * Tau); }
		}
		SetLookAhead(Over, Points);
	}

	UpdateComponentVelocity();
	SteeringInput = FVector::ZeroVector;
	VerticalInput = 0.f;
	ThrusterInput = FVector::ZeroVector;
}

double UStarshipMovementComponent::GroundVerticalRate(double AltitudeCm) const
{
	// Climb rate near the ground grows with the square root of the height above it: 60 m/s at 100 m, 190 at 1 km,
	// 600 at 10 km for the starship; floored at its own clearance so touchdown height is not a crawl.
	const double Floor = FMath::Max(GroundClearanceCm, 300.0);
	return VerticalRateScale * 6000.0 * FMath::Sqrt(FMath::Max(AltitudeCm, Floor) / 10000.0);
}

namespace
{
	/** A glide keeps the hull's keel this far over the ground on its way (it starts and ends where it is told). */
	constexpr double GlideClearanceCm = 9000.0;
	/** And climbs or descends to clear it no steeper than this (rise over run) on its way... */
	constexpr double GlideSlope = 0.3;
	/** ...but out of its start and into its end, where ground near either stands over the straight way, as steep as
	 *  this: out of a canyon it climbs before it crosses the rim, not through the wall. */
	constexpr double GlideEndSlope = 1.2;
	/** The ground looked at every this far along the way (from 128 to 2048 places). */
	constexpr double GlideSpacingCm = 5000.0;
	/** Smootherstep: no jolt at either end. */
	double GlidePace(double T) { T = FMath::Clamp(T, 0.0, 1.0); return T * T * T * (T * (T * 6.0 - 15.0) + 10.0); }
}

double UStarshipMovementComponent::HullGroundRadius(const APlanetBody* Body, const FVector& DirLocal, const FVector& WayLocal, bool bField) const
{
	// The keel and either side of the hull: the drawn surface where a chunk shows (else the field at full detail), and with
	// bField the field at full detail too, whichever stands higher (a coarse chunk can stand over a valley the field cuts).
	const double Rad = Body->GetRadiusCm();
	const FTransform PlanetT(Body->GetActorQuat(), Body->GetActorLocation());
	FVector Side = FVector::CrossProduct(DirLocal, WayLocal);
	Side = Side.IsNearlyZero() ? FVector::ZeroVector : Side.GetSafeNormal();
	double Highest = -TNumericLimits<double>::Max();
	for (int32 s = -1; s <= 1; ++s)
	{
		const FVector D = (DirLocal + Side * (s * HullExtentCm.Y / Rad)).GetSafeNormal();
		const FVector World = PlanetT.TransformPosition(D * Rad);
		double G = Body->GetSurfaceRadiusCm(World);
		if (bField && Body->Terrain)
		{
			const FVector TD = Body->Terrain->GetComponentTransform().InverseTransformPositionNoScale(World).GetSafeNormal();
			G = FMath::Max(G, Rad + SlonkTerrain::SurfaceHeightCm(Body->Terrain->GetParams(), TD));
		}
		Highest = FMath::Max(Highest, G);
	}
	return Highest;
}

void UStarshipMovementComponent::LogHullClearance() const
{
	const APlanetBody* Body = Cast<APlanetBody>(GroundBody.Get());
	if (!Body || !UpdatedComponent) { UE_LOG(LogTemp, Log, TEXT("Terrain hull: no ground under the ship")); return; }
	const FTransform Pose = UpdatedComponent->GetComponentTransform();
	const FVector Centre = Pose.GetLocation(), Mid = Body->GetActorLocation();
	const double Rc = FVector::Dist(Centre, Mid), Rad = Body->GetRadiusCm();
	const FVector Up = (Centre - Mid) / FMath::Max(Rc, 1.0);
	SlonkLand::FReadyDetailTiles Ready;
	UE_LOG(LogTemp, Log, TEXT("Terrain hull: middle %.1f m above sea level, %.1f m over the ground under it; clear by the drawn ground at %.1f m, by the land at full detail at %.1f m"),
		(Rc - Rad) / 100.0, (Rc - Body->GetSurfaceRadiusCm(Centre)) / 100.0, (HullClearRadius(Body, Pose, KeelMarginCm()) - Rad) / 100.0, (HullClearRadius(Body, Pose, KeelMarginCm(), true) - Rad) / 100.0);
	// (The face nearer the ground: the keel's, or the top's when the hull is upside down.)
	const double Face = FVector::DotProduct(Pose.GetRotation().GetUpVector(), Up) >= 0.0 ? -HullExtentCm.Z : HullExtentCm.Z;
	for (const double Ax : { -HullExtentCm.X, 0.0, HullExtentCm.X })
	{
		for (const double Ay : { -HullExtentCm.Y, 0.0, HullExtentCm.Y })
		{
			const FVector Pt = Pose.TransformPositionNoScale(FVector(Ax, Ay, Face));
			const double Drawn = Body->GetSurfaceRadiusCm(Pt) - Rad;
			const double Field = Body->Terrain && Body->HasTerrain() ? SlonkTerrain::SurfaceHeightCm(Body->Terrain->GetParams(), Body->Terrain->GetComponentTransform().InverseTransformPositionNoScale(Pt).GetSafeNormal()) : 0.0;
			UE_LOG(LogTemp, Log, TEXT("Terrain hull:   point (%+.0f, %+.0f) m: %.1f m under the middle; ground drawn %.1f m, at full detail %.1f m"), Ax / 100.0, Ay / 100.0, -FVector::DotProduct(Pt - Centre, Up) / 100.0, Drawn / 100.0, Field / 100.0);
		}
	}
}

double UStarshipMovementComponent::HullClearRadius(const APlanetBody* Body, const FTransform& PoseWorld, double KeelMarginCm, bool bField) const
{
	// The hull's underside as it lies in that pose, pitch and roll and all: its keel's nine corners and middles (nose, middle
	// and tail; port, keel line and starboard), and its top's, each held KeelMarginCm over the ground (as drawn) under where
	// it is. How far
	// each stands under or over the pose's middle along the ground's up, so a hull rolled on its side needs its middle a half
	// width over the ground, not its keel's depth.
	if (!Body) { return 0.0; }
	// (With bField, the land at full detail, its fine tiles as far as they are made: a place far off is drawn coarsely, and a
	// coarse chunk's triangles across a cliff stand far over the ground at its foot.)
	const bool bReadField = bField && Body->Terrain && Body->HasTerrain();
	SlonkLand::FReadyDetailTiles Ready;
	const FVector Centre = PoseWorld.GetLocation(), Mid = Body->GetActorLocation();
	const double Rc = FVector::Dist(Centre, Mid);
	if (Rc < 1.0) { return 0.0; }
	const FVector Up = (Centre - Mid) / Rc;
	double Need = -TNumericLimits<double>::Max();
	// (Its top's as well as its keel's: rolled or pitched past a right angle, the top is what faces the ground.)
	for (const double Az : { -HullExtentCm.Z, HullExtentCm.Z })
	{
		for (const double Ax : { -HullExtentCm.X, 0.0, HullExtentCm.X })
		{
			for (const double Ay : { -HullExtentCm.Y, 0.0, HullExtentCm.Y })
			{
				const FVector Pt = PoseWorld.TransformPositionNoScale(FVector(Ax, Ay, Az));
				const double Below = FVector::DotProduct(Pt - Centre, Up);
				const double Ground = bReadField ? Body->GetRadiusCm() + SlonkTerrain::SurfaceHeightCm(Body->Terrain->GetParams(), Body->Terrain->GetComponentTransform().InverseTransformPositionNoScale(Pt).GetSafeNormal()) : Body->GetSurfaceRadiusCm(Pt);
				Need = FMath::Max(Need, Ground + KeelMarginCm - Below);
			}
		}
	}
	return Need;
}

void UStarshipMovementComponent::PlanGlidePath(const TArray<double>& Keel, const TArray<double>& Wide, double Run, double R0, double R1, const FVector& HullExtent, double GroundClearance, FGlidePlan& Out)
{
	const int32 N = Keel.Num() - 1;
	Out = FGlidePlan();
	if (N < 1 || Wide.Num() != Keel.Num()) { return; }
	const double Seg = Run / N;
	// What the hull must clear at each place: the ground under it from its tail to its nose and side to side, its keel's
	// depth and a margin (KeelMarginCm's) at the least over that, and the glide's clearance on its way, easing from the height
	// it starts at and to the one it ends at within a few hull lengths of them. Within a hull's length or two of either end,
	// where the ship turns from its heading there to the way along the ground, the footprint laid along the way narrows to the
	// keel: the hull as it lies there is the start's pose or the end's (StartGlide raises the end where that pose would put the
	// hull in the ground, and the check as it flies holds the hull, as it lies each tick, out of it).
	const double HalfLen = HullExtent.X;
	const double MinClear = HullExtent.Z + FMath::Max(GroundClearance - HullExtent.Z, 100.0);
	const double Clear = FMath::Max(HullExtent.Z + GlideClearanceCm, MinClear);
	const double Taper = FMath::Min(FMath::Max(4.0 * HalfLen, 8.0e4), Run / 3.0);
	TArray<double>& Floor = Out.Floor;
	TArray<double> Under, Clr;
	Floor.SetNum(N + 1); Under.SetNum(N + 1); Clr.SetNum(N + 1);
	// (Each place's floor covers the ground under the hull anywhere on the straight pieces of the way either side of it, out to
	// the next place each way: a way through its places at their floors then clears everything under it between them too, as
	// a piece's every point stands as high as its lower end. Its footprint there as wide as it grows by the next place.)
	const int32 Reach = FMath::CeilToInt32((HalfLen + Seg) / FMath::Max(Seg, 1.0));
	auto FootprintAt = [&](double X) { return FMath::SmoothStep(0.0, FMath::Max(2.0 * HalfLen, 1.0), FMath::Min(X, Run - X)); };
	for (int32 i = 0; i <= N; ++i)
	{
		const double X = i * Seg;
		const double Footprint = FMath::Max3(FootprintAt(X), FootprintAt(FMath::Max(X - Seg, 0.0)), FootprintAt(FMath::Min(X + Seg, Run)));
		double G = FMath::Lerp(Keel[i], FMath::Max(Keel[i], Wide[i]), Footprint);
		for (int32 j = FMath::Max(i - Reach, 0); j <= FMath::Min(i + Reach, N); ++j)
		{
			if (FMath::Abs(j - i) * Seg <= HalfLen * Footprint + Seg + 1.0) { G = FMath::Max(G, FMath::Lerp(Keel[j], FMath::Max(Keel[j], Wide[j]), Footprint)); }
		}
		Under[i] = G;
	}
	// (Where it ends: where it is told, or over the ground under its own keel there by its keel's depth and margin at the
	// least: not over the floor of the piece before it, which may stand over ground the end itself is clear of. StartGlide
	// checks the whole hull as it will lie there. The way comes straight down to it from that piece's floor if need be.)
	const double R1e = FMath::Max(R1, Keel[N] + MinClear);
	Out.EndR = R1e;
	const double StartClear = FMath::Clamp(R0 - Under[0], MinClear, Clear), EndClear = FMath::Clamp(R1e - Under[N], MinClear, Clear);
	for (int32 i = 0; i <= N; ++i)
	{
		const double X = i * Seg;
		Clr[i] = FMath::Min(FMath::Lerp(StartClear, Clear, FMath::SmoothStep(0.0, Taper, X)), FMath::Lerp(EndClear, Clear, FMath::SmoothStep(0.0, Taper, Run - X)));
		Floor[i] = Under[i] + Clr[i];
	}
	// The way over it: the straight run from the start's height to the end's where that clears, every ridge raising the way
	// round it on GlideSlope so the ship climbs before it rather than at it; out of the start and into the end no higher
	// than a climb at GlideEndSlope from there would take it, so the ship keeps low where it can; never under the floor.
	TArray<double>& Way = Out.Way;
	Way.SetNum(N + 1);
	for (int32 i = 0; i <= N; ++i) { Way[i] = FMath::Max(Floor[i], FMath::Lerp(R0, R1e, (double)i / N)); }
	for (int32 i = 1; i <= N; ++i) { Way[i] = FMath::Max(Way[i], Way[i - 1] - GlideSlope * Seg); }
	for (int32 i = N - 1; i >= 0; --i) { Way[i] = FMath::Max(Way[i], Way[i + 1] - GlideSlope * Seg); }
	for (int32 i = 0; i <= N; ++i)
	{
		const double X = i * Seg;
		Way[i] = FMath::Max(Floor[i], FMath::Min(Way[i], FMath::Min(R0 + GlideEndSlope * X, R1e + GlideEndSlope * (Run - X))));
	}
	// Its corners rounded (never under the floor), so the climb and the level run meet without a jolt.
	for (int32 Pass = 0; Pass < 6; ++Pass)
	{
		double Prev = Way[0];
		for (int32 i = 1; i < N; ++i)
		{
			const double Smooth = 0.25 * (Prev + 2.0 * Way[i] + Way[i + 1]);
			Prev = Way[i];
			Way[i] = FMath::Max(Smooth, Floor[i]);
		}
	}
	// The path: from where the ship is, straight up first if it starts lower than the way (under the floor), along the way,
	// and straight down to where it ends if the way ends over it. Its length runs along the path itself.
	auto AddPoint = [&Out](double X, double R, double C)
	{
		const double S = Out.S.Num() > 0 ? Out.S.Last() + FMath::Sqrt(FMath::Square(X - Out.X.Last()) + FMath::Square(R - Out.R.Last())) : 0.0;
		Out.X.Add(X); Out.R.Add(R); Out.S.Add(S); Out.Clear.Add(C);
	};
	AddPoint(0.0, R0, StartClear);
	for (int32 i = 0; i <= N; ++i) { if (i > 0 || FMath::Abs(Way[0] - R0) > 1.0) { AddPoint(i * Seg, Way[i], Clr[i]); } }
	if (FMath::Abs(Way[N] - R1e) > 1.0) { AddPoint(Run, R1e, EndClear); }
	Out.LeastKeelCm = TNumericLimits<double>::Max();
	for (int32 i = 0; i <= N; ++i) { Out.LeastKeelCm = FMath::Min(Out.LeastKeelCm, Way[i] - Under[i] - HullExtent.Z); }
}

void UStarshipMovementComponent::StartGlide(APlanetBody* Body, const FTransform& EndWorld, double EndAltitudeCm, float Seconds)
{
	if (!Body || !UpdatedComponent) { return; }
	const double PlanStart = FPlatformTime::Seconds();
	const FTransform PlanetT(Body->GetActorQuat(), Body->GetActorLocation());
	const FTransform Here(UpdatedComponent->GetComponentQuat(), UpdatedComponent->GetComponentLocation());
	GlideStartLocal = Here.GetRelativeTransform(PlanetT);
	GlideEndLocal = FTransform(EndWorld.GetRotation(), EndWorld.GetLocation()).GetRelativeTransform(PlanetT);
	const FVector D0 = GlideStartLocal.GetLocation().GetSafeNormal(), D1 = GlideEndLocal.GetLocation().GetSafeNormal();
	const double R0 = GlideStartLocal.GetLocation().Size(), R1 = GlideEndLocal.GetLocation().Size();
	const double Rad = Body->GetRadiusCm();
	const double Run = FMath::Acos(FMath::Clamp(FVector::DotProduct(D0, D1), -1.0, 1.0)) * Rad;
	const int32 N = FMath::Clamp(FMath::CeilToInt32(Run / GlideSpacingCm), 128, 2048);
	const FQuat Turn = FQuat::FindBetweenNormals(D0, D1);
	auto DirAt = [&](double F) { return FQuat::Slerp(FQuat::Identity, Turn, F).RotateVector(D0).GetSafeNormal(); };
	// The way along the ground (the great circle's), or where start and end are one place, the start's heading.
	FVector Axis = FVector::CrossProduct(D0, D1);
	if (Axis.Size() * Rad < 100.0) { Axis = FVector::CrossProduct(D0, GlideStartLocal.GetRotation().GetForwardVector()); }
	Axis = Axis.GetSafeNormal();
	// The ground under the hull at every place along the way: the land at full detail, what the chunks will draw there once
	// the ship is near (the chunks drawn there now are drawn from far off: a coarse one's triangles across a cliff stand
	// hundreds of metres over the ground at its foot, and would have the glide climb, or end, that much higher), at the keel
	// and to either side, sampled on the workers. (The land's fine tiles as far as they are made: where one is not, its mean
	// lift stands in, which the clearance covers; or, where the land is shaped by its water, the next grid's land, within
	// 300 m of it at nine places in ten in a range and 30 m on a plain, so it is taken for so much higher there; and twice that
	// where not even that is made and the land before its water worked it stands in. The check as the glide flies
	// holds the hull over the ground as it is drawn meanwhile.)
	TArray<FVector> Dirs, TerrainDirs;
	Dirs.SetNum(N + 1); TerrainDirs.SetNum(3 * (N + 1));
	const FTransform TerrainT = Body->Terrain ? Body->Terrain->GetComponentTransform() : PlanetT;
	for (int32 i = 0; i <= N; ++i)
	{
		Dirs[i] = DirAt((double)i / N);
		const FVector Side = FVector::CrossProduct(Dirs[i], FVector::CrossProduct(Axis, Dirs[i])).GetSafeNormal();
		for (int32 s = -1; s <= 1; ++s)
		{
			const FVector D = (Dirs[i] + Side * (s * HullExtentCm.Y / Rad)).GetSafeNormal();
			TerrainDirs[3 * i + s + 1] = TerrainT.InverseTransformPositionNoScale(PlanetT.TransformPosition(D * Rad)).GetSafeNormal();
		}
	}
	TArray<double> Field;
	Field.SetNumZeroed(TerrainDirs.Num());
	if (Body->Terrain && Body->HasTerrain())
	{
		const FPlanetTerrainParams& TP = Body->Terrain->GetParams();
		// (The land's fine tiles as far as they are made, none made or waited for: the game thread waits for these samples.)
		ParallelFor(TerrainDirs.Num(), [&](int32 k)
		{
			SlonkLand::FReadyDetailTiles Ready;
			Field[k] = SlonkTerrain::SurfaceHeightCm(TP, TerrainDirs[k]);
			if (!TP.Detail.IsValid() || Field[k] <= 0.0) { return; }
			const double Unmade = 1.0 - TP.Detail->MadeShare(TerrainDirs[k], 0.0);
			if (Unmade <= 0.0) { return; }
			const double Range = SlonkTerrain::SampleStructure(TP, TerrainDirs[k], 2.0e5).Mountain;
			Field[k] += Unmade * (2.0 - TP.Detail->MadeShare(TerrainDirs[k], 8.0e4)) * FMath::Lerp(3.0e3, 3.0e4, FMath::SmoothStep(0.0, 0.3, Range));
		});
	}
	TArray<double> Keel, Wide;
	Keel.SetNum(N + 1); Wide.SetNum(N + 1);
	for (int32 i = 0; i <= N; ++i)
	{
		double G[3];
		for (int32 s = 0; s < 3; ++s)
		{
			G[s] = Rad + (Body->HasTerrain() ? Field[3 * i + s] : 0.0);
		}
		Keel[i] = G[1];
		Wide[i] = FMath::Max3(G[0], G[1], G[2]);
	}
	// Where it ends: where it was told, or as much higher as the hull, as it will lie there, needs to clear the ground under
	// every point of its underside (the land at full detail: what is drawn there now is drawn from far off).
	const double R1Told = R1;
	const double R1Clear = FMath::Max(R1, HullClearRadius(Body, FTransform(EndWorld.GetRotation(), EndWorld.GetLocation()), KeelMarginCm(), true));
	FGlidePlan Plan;
	PlanGlidePath(Keel, Wide, Run, R0, R1Clear, HullExtentCm, GroundClearanceCm, Plan);
	GlideX = MoveTemp(Plan.X); GlideR = MoveTemp(Plan.R); GlideS = MoveTemp(Plan.S); GlideClear = MoveTemp(Plan.Clear);
	GlideRunCm = Run;
	GlideLift = 0.0;
	GlideLeastKeelCm = TNumericLimits<double>::Max(); GlideMostLiftCm = 0.0;
	GlideBody = Body;
	// (Her place is taken from the ground as it is now, so that what is with her goes round by what it turns from now on.)
	CarryBody = Body; CarryBodyQuat = Body->GetActorQuat();
	GlideEndAltitudeCm = EndAltitudeCm;
	GlideSeconds = FMath::Max(Seconds, 0.5f);
	GlideAge = 0.f;
	GlideLastLocal = GlideStartLocal.GetLocation();
	bGliding = true;
	bCruising = false;
	bLanded = false;
	ClearTerrainFollow();
	ClearOrbitHold();
	Throttle = 0.0;
	AngularVelocity = FRotator::ZeroRotator;
	double Highest = R0;
	for (const double H : GlideR) { Highest = FMath::Max(Highest, H); }
	UE_LOG(LogTemp, Log, TEXT("Glide over %.0f s: %.2f km in %d places, from %.0f m to %.0f m above sea level, %.0f m at the highest, the keel at least %.0f m over the ground the plan saw (%.0f m asked away from the ends), planned in %.0f ms"), GlideSeconds,
		Run / 1.0e5, N + 1, (R0 - Rad) / 100.0, (Plan.EndR - Rad) / 100.0, (Highest - Rad) / 100.0, Plan.LeastKeelCm / 100.0, GlideClearanceCm / 100.0, (FPlatformTime::Seconds() - PlanStart) * 1000.0);
	if (Plan.EndR > R1Told + 100.0)
	{
		UE_LOG(LogTemp, Warning, TEXT("Glide: where it was told to end, the ground under the hull as it would lie there would be in it: it ends %.0f m higher, the hull clear of it"), (Plan.EndR - R1Told) / 100.0);
	}
}

void UStarshipMovementComponent::GlideAt(double Share, double& OutX, double& OutR, double& OutClear) const
{
	const int32 Last = GlideS.Num() - 1;
	if (Last < 1) { OutX = 0.0; OutR = GlideR.Num() > 0 ? GlideR[0] : 0.0; OutClear = 0.0; return; }
	const double S = FMath::Clamp(Share, 0.0, 1.0) * GlideS[Last];
	// (The first point whose length is past S: the path's points run in order of their length.)
	int32 Hi = Algo::UpperBound(GlideS, S);
	Hi = FMath::Clamp(Hi, 1, Last);
	const int32 Lo = Hi - 1;
	const double Len = GlideS[Hi] - GlideS[Lo];
	const double F = Len > 1.0e-6 ? FMath::Clamp((S - GlideS[Lo]) / Len, 0.0, 1.0) : 1.0;
	OutX = FMath::Lerp(GlideX[Lo], GlideX[Hi], F);
	OutR = FMath::Lerp(GlideR[Lo], GlideR[Hi], F);
	OutClear = FMath::Lerp(GlideClear[Lo], GlideClear[Hi], F);
}

void UStarshipMovementComponent::SetLookAhead(APlanetBody* Body, const TArray<FVector>& WorldPoints)
{
	// (The player's craft alone: the terrain keeps one list, and another ship's would take its place.)
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (!OwnerPawn || !OwnerPawn->IsPlayerControlled()) { Body = nullptr; }
	UPlanetTerrainComponent* T = Body && Body->HasTerrain() ? Body->Terrain.Get() : nullptr;
	if (UPlanetTerrainComponent* Old = LookAheadTerrain.Get(); Old && Old != T) { Old->SetLookAhead({}); }
	LookAheadTerrain = T;
	if (T) { T->SetLookAhead(WorldPoints); }
}

void UStarshipMovementComponent::TickGlide(float DeltaTime)
{
	APlanetBody* Body = GlideBody.Get();
	if (!Body || GlideS.Num() < 2 || !UpdatedComponent) { bGliding = false; SetLookAhead(nullptr, {}); return; }
	GlideAge += DeltaTime;
	const float T = FMath::Clamp(GlideAge / GlideSeconds, 0.f, 1.f);
	const double S = GlidePace(T);
	const FTransform PlanetT(Body->GetActorQuat(), Body->GetActorLocation());
	const FVector D0 = GlideStartLocal.GetLocation().GetSafeNormal(), D1 = GlideEndLocal.GetLocation().GetSafeNormal();
	const FQuat Turn = FQuat::FindBetweenNormals(D0, D1);
	auto DirOf = [&](double X) { return FQuat::Slerp(FQuat::Identity, Turn, GlideRunCm > 1.0 ? FMath::Clamp(X / GlideRunCm, 0.0, 1.0) : S).RotateVector(D0).GetSafeNormal(); };
	double X, Rp, ClearHere;
	GlideAt(S, X, Rp, ClearHere);
	const FVector D = DirOf(X);
	FVector Axis = FVector::CrossProduct(D0, D1);
	if (Axis.Size() * Body->GetRadiusCm() < 100.0) { Axis = FVector::CrossProduct(D0, GlideStartLocal.GetRotation().GetForwardVector()); }
	Axis = Axis.GetSafeNormal();
	// Heading: a run of more than a couple of hundred metres turns to face the way first and to the end's heading
	// last, level on the ground under it; a short one turns straight from the one heading to the other.
	const FQuat Q0 = GlideStartLocal.GetRotation(), Q1 = GlideEndLocal.GetRotation();
	const FVector Chord = FVector::CrossProduct(D0, D1);
	FQuat Q;
	if (Chord.Size() * Body->GetRadiusCm() > 20000.0)
	{
		const FVector Way = FVector::CrossProduct(Chord.GetSafeNormal(), D).GetSafeNormal();
		const FQuat Along = FRotationMatrix::MakeFromXZ(Way, D).ToQuat();
		Q = FQuat::Slerp(Q0, Along, FMath::SmoothStep(0.f, 0.25f, T));
		Q = FQuat::Slerp(Q, Q1, FMath::SmoothStep(0.75f, 1.f, T));
	}
	else
	{
		Q = FQuat::Slerp(Q0, Q1, (float)S);
	}
	const FQuat WorldQ = (PlanetT.GetRotation() * Q).GetNormalized();
	// The ground ahead as it is drawn now: chunks finer than the plan saw, or a hill the field's mean stood in for, lift the
	// ship over the plan before it gets there, by the same slope the plan climbs by; the lift lets go slowly once past.
	// (A look over the next two seconds of the glide, the hull's footprint each time as the plan takes it: from its middle
	// to its nose and side to side, narrowing to the keel near the ends as the plan's does; and half the plan's clearance at
	// the least over it: the plan keeps all of it over the field; this is for the ground the plan did not know.)
	double Need = 0.0;
	for (const float Tau : { 0.4f, 1.f, 2.f })
	{
		double Xk, Rk, Ck;
		GlideAt(GlidePace(T + Tau / GlideSeconds), Xk, Rk, Ck);
		const FVector Dk = DirOf(Xk);
		const FVector Wayk = FVector::CrossProduct(Axis, Dk).GetSafeNormal();
		const double Footprint = FMath::SmoothStep(0.0, FMath::Max(2.0 * HullExtentCm.X, 1.0), FMath::Min(Xk, GlideRunCm - Xk));
		const double Keelk = Body->GetSurfaceRadiusCm(PlanetT.TransformPosition(Dk * Body->GetRadiusCm()));
		const double Wide = FMath::Max(HullGroundRadius(Body, Dk, Wayk, false), HullGroundRadius(Body, (Dk + Wayk * (HullExtentCm.X / Body->GetRadiusCm())).GetSafeNormal(), Wayk, false));
		const double Ground = FMath::Lerp(Keelk, FMath::Max(Keelk, Wide), Footprint);
		Need = FMath::Max(Need, Ground + 0.5 * Ck + 0.5 * HullExtentCm.Z - Rk - GlideSlope * FMath::Abs(Xk - X));
	}
	GlideLift = Need >= GlideLift ? FMath::Lerp(GlideLift, Need, 1.0 - FMath::Exp(-8.0 * DeltaTime)) : FMath::Lerp(GlideLift, Need, 1.0 - FMath::Exp(-0.7 * DeltaTime));
	// Never inside, at once whatever the easing: every point of the hull's underside, as it lies in this tick's pose, its
	// margin over the ground under it.
	const double Margin = KeelMarginCm();
	GlideLift = FMath::Max(GlideLift, HullClearRadius(Body, FTransform(WorldQ, PlanetT.TransformPosition(D * Rp)), Margin) - Rp);
	const FVector Local = D * (Rp + FMath::Max(GlideLift, 0.0));
	// The ground ahead built before the ship gets there: where the glide will be in one, two, four and eight seconds.
	{
		TArray<FVector> Points;
		for (const float Tau : { 1.f, 2.f, 4.f, 8.f })
		{
			if (T >= 1.f) { break; }
			double Xk, Rk, Ck;
			GlideAt(GlidePace(T + Tau / GlideSeconds), Xk, Rk, Ck);
			Points.Add(PlanetT.TransformPosition(DirOf(Xk) * Rk));
		}
		SetLookAhead(Body, Points);
	}
	const FVector World = PlanetT.TransformPosition(Local);
	// The velocity over the ground (the world's turn is carried, not flown, as in ApplyTerrainFloor).
	Velocity = PlanetT.GetRotation().RotateVector(Local - GlideLastLocal) / FMath::Max(DeltaTime, 1.0e-4f);
	GlideLastLocal = Local;
	UpdatedComponent->SetWorldLocationAndRotation(World, WorldQ, false, nullptr, ETeleportType::TeleportPhysics);
	// (It is all flown over the ground, which has turned: what keeps its place by her is taken round with it, as she is.)
	if (CarryBody.Get() == Body)
	{
		const FQuat Round = Body->GetActorQuat() * CarryBodyQuat.Inverse();
		if (!Round.IsIdentity(1e-12)) { OnTakenRound.Broadcast(*Body, Round); }
	}
	// Keep the ground's bookkeeping current, or the first tick after would carry the ship through the whole glide's turn.
	MarkLow(*Body, Local.Size());
	CarryBody = Body;
	CarryBodyQuat = Body->GetActorQuat();
	GroundBody = Body;
	GroundCarry = 1.f;
	const double SurfR = Body->GetSurfaceRadiusCm(World);
	GroundHeightCm = SurfR - Body->GetRadiusCm();
	AltitudeAGLCm = Local.Size() - SurfR;
	// (For the log: how near the hull's underside came to the ground as drawn under it, any point of it, as it lay.)
	GlideLeastKeelCm = FMath::Min(GlideLeastKeelCm, Local.Size() - HullClearRadius(Body, FTransform(WorldQ, World), 0.0));
	GlideMostLiftCm = FMath::Max(GlideMostLiftCm, GlideLift);
	if (T >= 1.f)
	{
		bGliding = false;
		Velocity = FVector::ZeroVector;
		AngularVelocity = FRotator::ZeroRotator;
		Throttle = 0.0;
		SetTerrainFollow(GlideEndAltitudeCm);
		SetLookAhead(nullptr, {});
		UE_LOG(LogTemp, Log, TEXT("Glide done: %.0f m over the ground; on the way the hull's underside came within %.0f m of the ground as drawn under it, lifted up to %.0f m over the plan"),
			AltitudeAGLCm / 100.0, GlideLeastKeelCm / 100.0, GlideMostLiftCm / 100.0);
	}
}

namespace
{
	/** A cruise's pace: gathered over its first seventh, steady, and lost over its last. */
	double CruisePace(double T)
	{
		constexpr double Ramp = 1.0 / 7.0;
		T = FMath::Clamp(T, 0.0, 1.0);
		if (T < Ramp) { return T * T / (2.0 * Ramp * (1.0 - Ramp)); }
		if (T > 1.0 - Ramp) { return 1.0 - (1.0 - T) * (1.0 - T) / (2.0 * Ramp * (1.0 - Ramp)); }
		return (T - 0.5 * Ramp) / (1.0 - Ramp);
	}

	/** Where a plan is by a share of its time. */
	FVector CruiseAt(const UStarshipMovementComponent::FCruisePlan& P, double Share)
	{
		const int32 Last = P.At.Num() - 1;
		const int32 Hi = FMath::Clamp((int32)Algo::UpperBound(P.Time, Share), 1, Last);
		const double Len = P.Time[Hi] - P.Time[Hi - 1];
		return FMath::Lerp(P.At[Hi - 1], P.At[Hi], Len > 0.0 ? FMath::Clamp((Share - P.Time[Hi - 1]) / Len, 0.0, 1.0) : 1.0);
	}
}

double UStarshipMovementComponent::CruiseRoom(const FVector& From, const FVector& To, const TArray<FCruiseMark>& Marks)
{
	double Room = TNumericLimits<double>::Max();
	for (const FCruiseMark& M : Marks)
	{
		const double D = FVector::Dist(M.At, FMath::ClosestPointOnSegment(M.At, From, To));   // (PointDistToSegment gives a float)
		if (M.bCloud) { Room = FMath::Min(Room, FMath::Max(D - M.RadiusCm, 0.25 * M.RadiusCm)); continue; }
		Room = FMath::Min(Room, D - M.RadiusCm);
		if (M.RingOuterCm > 0.0)
		{
			// (The ring is a flat band: over or under it the way to its plane, beside it the way to its nearer edge as well; and
			// where the piece goes through the plane, that place.)
			auto ToRing = [&M](const FVector& P)
			{
				const FVector Rel = P - M.At;
				const double Up = FVector::DotProduct(Rel, M.Pole);
				const double Across = (Rel - M.Pole * Up).Size();
				const double Beside = FMath::Max3(M.RingInnerCm - Across, Across - M.RingOuterCm, 0.0);
				return FMath::Sqrt(Up * Up + Beside * Beside);
			};
			double Ring = FMath::Min(ToRing(From), ToRing(To));
			const double UpA = FVector::DotProduct(From - M.At, M.Pole), UpB = FVector::DotProduct(To - M.At, M.Pole);
			if (UpA * UpB < 0.0) { Ring = FMath::Min(Ring, ToRing(FMath::Lerp(From, To, UpA / (UpA - UpB)))); }
			// (Never less than a fiftieth of its breadth: it is flown through, not stopped at.)
			Room = FMath::Min(Room, FMath::Max(Ring, 0.02 * (M.RingOuterCm - M.RingInnerCm)));
		}
	}
	return Room;
}

bool UStarshipMovementComponent::PlanCruise(const TArray<FVector>& Points, const FVector& StartDir, const TArray<FCruiseMark>& Marks, FCruisePlan& Out, FString& Why)
{
	Out.At.Reset(); Out.Time.Reset();
	const int32 Legs = Points.Num() - 1;
	if (Legs < 1) { Why = TEXT("nowhere to go"); return false; }
	for (int32 i = 0; i < Legs; ++i) { if (FVector::Dist(Points[i], Points[i + 1]) < 1.0e3) { Why = TEXT("two points in one place"); return false; } }
	// A curve through every point: a cubic for each leg, that sets out from each end by the way there. At the points between,
	// that of the centripetal Catmull-Rom curve, which has no loop nor cusp however unequal the legs; at the last straight on,
	// and at the first along the ship's nose (so it had better face the first point, or the way starts with a hairpin).
	auto Gap = [&](int32 i) { return FMath::Sqrt(FVector::Dist(Points[i], Points[i + 1])); };
	TArray<FVector> Way;   // by the square root of the length, which each leg is laid out by
	Way.Add(StartDir.GetSafeNormal() * FMath::Square(Gap(0)) / Gap(0));
	for (int32 i = 1; i < Legs; ++i)
	{
		const double Ta = Gap(i - 1), Tb = Gap(i);
		Way.Add((Points[i] - Points[i - 1]) / Ta - (Points[i + 1] - Points[i - 1]) / (Ta + Tb) + (Points[i + 1] - Points[i]) / Tb);
	}
	Way.Add((Points[Legs] - Points[Legs - 1]) / Gap(Legs - 1));
	// How near the way comes to each ball at the lowest: its surface, or the start's own depth in it.
	TArray<double> Least;
	for (const FCruiseMark& M : Marks) { Least.Add(FMath::Min(M.RadiusCm, FVector::Dist(Points[0], M.At) * (1.0 - 1.0e-9))); }
	// The room about each piece: a kilometre at the least. (The pace takes an astronomical unit of it at the most; how finely the
	// way is laid out goes by all of it, or a way to another star would be cut into millions of pieces in empty space.)
	TArray<double> Room;
	auto RoomOf = [&Marks](const FVector& A, const FVector& B) { return FMath::Max(CruiseRoom(A, B, Marks), 1.0e5); };
	constexpr double RoomMost = 1.495978707e13;
	constexpr int32 Halvings = 16;
	int32 Hit = INDEX_NONE;   // the ball the way goes through, if it does
	constexpr int32 Steps = 768;
	for (int32 i = 0; i < Legs && Hit == INDEX_NONE; ++i)
	{
		const FVector M0 = Way[i] * Gap(i), M1 = Way[i + 1] * Gap(i);
		auto At = [&](double T)
		{
			const double T2 = T * T, T3 = T2 * T;
			return FVector(Points[i] + (Points[i + 1] - Points[i]) * (3.0 * T2 - 2.0 * T3) + M0 * (T3 - 2.0 * T2 + T) + M1 * (T3 - T2));
		};
		// A piece longer than a tenth of the room about it is halved, and its halves again: in the middle of a leg between two
		// worlds a piece is thousands of kilometres long, and a moon on the way would be stepped over.
		auto Fill = [&](auto&& Self, double Ta, const FVector& A, double Tb, const FVector& B, int32 Depth) -> void
		{
			for (int32 m = 0; m < Marks.Num() && Hit == INDEX_NONE; ++m) { if (!Marks[m].bCloud && FVector::Dist(B, Marks[m].At) < Least[m]) { Hit = m; } }
			if (Hit != INDEX_NONE) { return; }
			const double R = RoomOf(A, B);
			const bool bLong = FVector::Dist(A, B) > 0.1 * R;
			if (bLong && Depth < Halvings)
			{
				const double Tm = 0.5 * (Ta + Tb);
				const FVector M = At(Tm);
				Self(Self, Ta, A, Tm, M, Depth + 1);
				Self(Self, Tm, M, Tb, B, Depth + 1);
				return;
			}
			// (As fine as it gets and still long for its room: a small body may lie within it, both its ends outside.)
			for (int32 m = 0; bLong && m < Marks.Num() && Hit == INDEX_NONE; ++m)
			{
				if (!Marks[m].bCloud && FVector::Dist(Marks[m].At, FMath::ClosestPointOnSegment(Marks[m].At, A, B)) < Least[m]) { Hit = m; }
			}
			Out.At.Add(B);
			Room.Add(FMath::Min(R, RoomMost));
		};
		double Last = 0.0;
		if (i == 0) { Out.At.Add(At(0.0)); }
		for (int32 k = 1; k <= Steps && Hit == INDEX_NONE; ++k)
		{
			// (Closer together toward a leg's ends, by the fourth power: one that starts a kilometre over the ground of a world
			// and ends a million off is as fine for its place at the one as at the other.)
			const double X = (double)k / Steps, X4 = X * X * X * X, Y4 = (1.0 - X) * (1.0 - X) * (1.0 - X) * (1.0 - X);
			const double T = X4 / (X4 + Y4);
			Fill(Fill, Last, FVector(Out.At.Last()), T, At(T), 0);
			Last = T;
		}
	}
	if (Hit != INDEX_NONE)
	{
		Why = FString::Printf(TEXT("the way goes through %s"), *Marks[Hit].Name);
		Out.At.Reset();
		return false;
	}
	double Sum = 0.0;
	Out.Time.Add(0.0);
	for (int32 i = 1; i < Out.At.Num(); ++i)
	{
		Sum += FVector::Dist(Out.At[i - 1], Out.At[i]) / Room[i - 1];
		Out.Time.Add(Sum);
	}
	for (double& T : Out.Time) { T /= Sum; }
	return true;
}

bool UStarshipMovementComponent::StartCruise(AActor* About, const TArray<FVector>& Points, const TArray<FCruiseMark>& Marks, float Seconds, bool bLevel)
{
	if (!About || !UpdatedComponent) { return false; }
	TArray<FVector> All;
	All.Add(UpdatedComponent->GetComponentLocation() - About->GetActorLocation());
	All.Append(Points);
	FString Why;
	// (Planned aside: a cruise under way is flown by its own plan until there is another.)
	FCruisePlan Plan;
	if (!PlanCruise(All, UpdatedComponent->GetForwardVector(), Marks, Plan, Why))
	{
		UE_LOG(LogTemp, Warning, TEXT("Cruise: not flown: %s"), *Why);
		return false;
	}
	Cruise = MoveTemp(Plan);
	const double Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(UpdatedComponent->GetForwardVector(), (All[1] - All[0]).GetSafeNormal()), -1.0, 1.0)));
	if (Off > 90.0) { UE_LOG(LogTemp, Warning, TEXT("Cruise: the ship faces %.0f degrees away from the first point, and turns back in a hairpin"), Off); }
	bCruising = true; bCruiseLevel = bLevel;
	CruiseAbout = About;
	CruiseStartRotation = UpdatedComponent->GetComponentQuat();
	CruiseAge = 0.f; CruiseSeconds = FMath::Max(Seconds, 1.f);
	CruiseTurnBody = nullptr; CruiseTurn = FQuat::Identity;
	MarkCruisePlace();
	bGliding = false; bLanded = false;
	SetLookAhead(nullptr, {});
	ClearTerrainFollow();
	ClearOrbitHold();
	Throttle = 0.0;
	AngularVelocity = FRotator::ZeroRotator;
	double Length = 0.0;
	for (int32 i = 1; i < Cruise.At.Num(); ++i) { Length += FVector::Dist(Cruise.At[i - 1], Cruise.At[i]); }
	UE_LOG(LogTemp, Log, TEXT("Cruise over %.0f s: %.0f km through %d points"), CruiseSeconds, Length / 1.0e5, Points.Num());
	return true;
}

double UStarshipMovementComponent::ApproachSpeed(double Left, double Accel, double Full, double Ease)
{
	// (Braking evenly at four fifths of what the engines give, to where the speed is what is left over Ease; from there in proportion
	// to it, which asks for that braking at the most, there, and less and less after. Taken as the lesser of the two laws from rest at
	// the end, as it was, the second asked for twice the first's where it took over, more than the engines have, and she ran past.)
	const double Brake = 0.8 * Accel, Soft = Brake * Ease * Ease;
	Left = FMath::Max(Left, 0.0);
	return FMath::Min(Left < Soft ? Left / FMath::Max(Ease, 0.01) : FMath::Sqrt(2.0 * Brake * (Left - 0.5 * Soft)), Full);
}

double UStarshipMovementComponent::TurningSpeed(double Dist, double OffDeg, double TurnDeg)
{
	// (On the circle through both places, that she leaves along her nose, she turns by Speed * 2 sin(Off) / Dist. A quarter of her rate and not
	// half of it: the last degrees are steered more gently than the first. Beyond abeam she turns first: the further round it
	// is the slower she goes away from it, and with it dead astern not at all.)
	const double Off = FMath::Clamp(FMath::Abs(OffDeg), 0.0, 180.0), S = FMath::Sin(FMath::DegreesToRadians(FMath::Min(Off, 90.0)));
	return S < 1.0e-6 ? TNumericLimits<double>::Max() : 0.25 * FMath::DegreesToRadians(FMath::Max(TurnDeg, 0.0)) * FMath::Max(Dist, 0.0) / S * FMath::Min((180.0 - Off) / 90.0, 1.0);
}

double UStarshipMovementComponent::SpeedOutOfWarp(double Left, double Entry, double Held, double DropSeconds, double Step, double Accel, double Full, double Ease)
{
	// (The drive comes down from Entry to the speed V as the cube of the time left (UWarpDriveComponent, Dropping), so it covers a
	// quarter of its time at the one and three quarters at the other: V is the approach's for what is left after that. The faster
	// it comes out the less is left, so there is one such speed: halved in on. By the frame's Step it covers up to half a frame of the
	// difference more, where the ship moves before the drive has its new speed: held back. While the drive is faster than the ship is
	// let go, the ship goes at Held, until the drive has come down to that, with the part Q of its time left. Taken as coming down
	// from Held itself, she was for the first third of a second faster than that, and ended up to six thousand km inside her standoff.)
	const double Top = FMath::Min(Entry, Held);
	const auto Covers = [=](double V)
	{
		if (Held >= Entry || Entry <= V) { return DropSeconds * (0.25 * Entry + 0.75 * V); }
		if (Held <= V) { return DropSeconds * Held; }
		const double Q = FMath::Pow((Held - V) / (Entry - V), 1.0 / 3.0);
		return DropSeconds * (Held * (1.0 - Q) + V * Q + 0.25 * (Entry - V) * Q * Q * Q * Q);
	};
	double Slow = 0.0, Fast = Full;
	for (int32 i = 0; i < 24; ++i)
	{
		const double V = 0.5 * (Slow + Fast);
		(ApproachSpeed(Left - Covers(V) - 0.5 * Step * FMath::Max(Top - V, 0.0), Accel, Full, Ease) > V ? Slow : Fast) = V;
	}
	return Slow;
}

FVector UStarshipMovementComponent::CruiseTurned(const FVector& Laid, const FVector& Centre, double RadiusCm, double FromRadii, const FQuat& Whole, FQuat& Turn)
{
	const double Radii = FVector::Dist(Laid, Centre) / FMath::Max(RadiusCm, 1.0);
	Turn = FQuat::Slerp(FQuat::Identity, Whole, 1.0 - FMath::SmoothStep(FromRadii, FromRadii + 3.0, Radii)).GetNormalized();
	return Centre + Turn.RotateVector(Laid - Centre);
}

void UStarshipMovementComponent::MarkCruisePlace()
{
	const AActor* About = CruiseAbout.Get();
	if (!About || !UpdatedComponent) { return; }
	const FVector Here = UpdatedComponent->GetComponentLocation();
	const UFloatingOriginComponent* Origin = ASlonkGameMode::FindFloatingOrigin(GetWorld());
	CruiseLast = Here - About->GetActorLocation();
	CruiseLastUniverse = Origin ? Origin->WorldToUniverse(Here) : Here;
}

void UStarshipMovementComponent::TickCruise(float DeltaTime)
{
	AActor* About = CruiseAbout.Get();
	if (!About || Cruise.At.Num() < 2 || !UpdatedComponent) { EndScriptedFlight(); return; }
	// Put somewhere else meanwhile (a jump, a goto): that is where it stays. By the universe's places as well as the target's,
	// for a target may move of itself (a star of a close pair, a ship), and the way goes along with it; unless it has gone
	// farther than the ship was from it, as a ship does that leaves at warp, and then the ship stays behind.
	const FVector Found = UpdatedComponent->GetComponentLocation();
	const double Parted = FVector::Dist(Found - About->GetActorLocation(), CruiseLast);
	if (Parted > 1.0e5)
	{
		const UFloatingOriginComponent* Origin = ASlonkGameMode::FindFloatingOrigin(GetWorld());
		const bool bPut = FVector::Dist(Origin ? Origin->WorldToUniverse(Found) : Found, CruiseLastUniverse) > 1.0e5;
		if (bPut || Parted > CruiseLast.Size())
		{
			UE_LOG(LogTemp, Log, TEXT("Cruise: ended, %s"), bPut ? TEXT("the ship was put elsewhere") : TEXT("what it was laid from has left"));
			// (Its throttle is left: whoever put the ship there may have set it since.)
			bCruising = false;
			Velocity = FVector::ZeroVector;
			return;
		}
	}
	CruiseAge += DeltaTime;
	const double T = FMath::Clamp((double)CruiseAge / CruiseSeconds, 0.0, 1.0);
	FVector Here = CruiseAt(Cruise, CruisePace(T));
	FQuat Turn = FQuat::Identity;
	if (const APlanetBody* World = CruiseTurnBody.Get())
	{
		Here = CruiseTurned(Here, World->GetActorLocation() - About->GetActorLocation(), World->GetRadiusCm(), CarryZeroRadii, CruiseTurn, Turn);
	}
	// The nose along the way as it runs over the half second about now; turned to it from where it lay over the first two.
	const double Look = 0.25 / CruiseSeconds;
	const FVector Way = Turn.RotateVector((CruiseAt(Cruise, CruisePace(T + Look)) - CruiseAt(Cruise, CruisePace(T - Look))).GetSafeNormal());
	const FQuat Was = UpdatedComponent->GetComponentQuat();
	FQuat Now = Was;
	if (!Way.IsNearlyZero())
	{
		// (Its own up carried along, so it never rolls over of itself; or eased to the body's from three fifths of the time on.)
		FVector Up = Was.GetUpVector();
		if (bCruiseLevel) { Up = FMath::Lerp(Up, Here.GetSafeNormal(), (1.0 - FMath::Exp(-2.0 * DeltaTime)) * FMath::SmoothStep(0.6, 0.8, T)).GetSafeNormal(); }
		const FQuat Along = FRotationMatrix::MakeFromXZ(Way, Up).ToQuat();
		const double Turned = FMath::SmoothStep(0.0, FMath::Min(2.0, 0.25 * CruiseSeconds), (double)CruiseAge);
		Now = Turned < 1.0 ? FQuat::Slerp(CruiseStartRotation, Along, Turned).GetNormalized() : Along;
	}
	const FVector World = About->GetActorLocation() + Here;
	Velocity = (World - UpdatedComponent->GetComponentLocation()) / FMath::Max(DeltaTime, 1.0e-4f);
	UpdatedComponent->SetWorldLocationAndRotation(World, Now, false, nullptr, ETeleportType::TeleportPhysics);
	MarkCruisePlace();
	if (T >= 1.0)
	{
		EndScriptedFlight();
		UE_LOG(LogTemp, Log, TEXT("Cruise done"));
	}
}

void UStarshipMovementComponent::EndScriptedFlight()
{
	if (!bGliding && !bCruising) { return; }
	if (bGliding) { SetLookAhead(nullptr, {}); }
	bGliding = bCruising = false;
	Velocity = FVector::ZeroVector;
	AngularVelocity = FRotator::ZeroRotator;
	Throttle = 0.0;
}

void UStarshipMovementComponent::SetTerrainFollow(double AltitudeCm)
{
	bTerrainFollow = true;
	HoverAltitudeCm = FMath::Max(AltitudeCm, GroundClearanceCm);
	ClearOrbitHold();
}

void UStarshipMovementComponent::MarkLow(const APlanetBody& Over, double Dist)
{
	// (Low over one world says nothing of the next.)
	const bool bWas = bLow && LowOver.Get() == &Over;
	LowOver = &Over;
	bLow = Dist - Over.GetRadiusCm() < (bWas ? LowCm : LowCm - 5.0e5);
}

void UStarshipMovementComponent::ApplyTerrainFloor(float DeltaTime)
{
	GroundBody = nullptr;
	AltitudeAGLCm = -1.0;
	GroundCarry = 0.f;
	if (!UpdatedComponent) { return; }
	TerrainScanTimer -= DeltaTime;
	if (TerrainScanTimer <= 0.f)
	{
		TerrainScanTimer = 1.f;
		TerrainBodies.Reset();
		if (UWorld* World = GetWorld())
		{
			for (TActorIterator<APlanetBody> It(World); It; ++It) { TerrainBodies.Add(*It); }
		}
	}
	const FVector Here = UpdatedComponent->GetComponentLocation();
	APlanetBody* Near = nullptr;
	double NearDist = TNumericLimits<double>::Max();
	for (const TWeakObjectPtr<APlanetBody>& W : TerrainBodies)
	{
		APlanetBody* P = W.Get();
		if (!P) { continue; }
		const double D = FVector::Dist(Here, P->GetActorLocation());
		if (D < P->GetRadiusCm() * 1.5 && D < NearDist) { Near = P; NearDist = D; }
	}
	if (!Near) { CarryBody = nullptr; bLow = false; return; }
	const FVector Centre = Near->GetActorLocation();
	const FVector Rv = Here - Centre;
	const double Dist = Rv.Size();
	if (Dist < 1.0) { return; }
	const FVector Radial = Rv / Dist;
	const double SurfR = Near->GetSurfaceRadiusCm(Here);
	GroundBody = Near;
	GroundHeightCm = SurfR - Near->GetRadiusCm();
	AltitudeAGLCm = Dist - SurfR;
	MarkLow(*Near, Dist);
	if (bWarpActive || bOrbitHold) { CarryBody = nullptr; return; }

	// Ride the ground: the planet turns under us (its spin is about its local Z), so near it turn with it, hull,
	// position and velocity together. The surface of an Earth-size world does close to half a kilometre a second;
	// nobody wants to match that by hand to set down, and a parked mothership should still be over the same
	// valley when the shuttle comes back.
	{
		const double Radii = Dist / FMath::Max(Near->GetRadiusCm(), 1.0);
		GroundCarry = bTerrainFollow ? 1.f : (float)FMath::Clamp((CarryZeroRadii - Radii) / FMath::Max(CarryZeroRadii - CarryFullRadii, 0.01f), 0.0, 1.0);
		// The world's actual turn since our last tick (not its rate times a clamped frame time, which fell behind
		// the ground on every long frame), scaled by the carry.
		const FQuat PlanetQ = Near->GetActorQuat();
		if (CarryBody.Get() != Near)
		{
			CarryBody = Near;
			CarryBodyQuat = PlanetQ;
		}
		else if (GroundCarry > 0.f)
		{
			FQuat Q = PlanetQ * CarryBodyQuat.Inverse();
			if (bCruising && CruiseTurnBody.Get() != Near)
			{
				// (Taken up afresh about each world. One close by another, whose turn is not yet let go of there, waits for it:
				// the ship goes past its ground meanwhile, but never leaps.)
				FQuat Left = FQuat::Identity;
				if (const APlanetBody* Old = CruiseTurnBody.Get()) { CruiseTurned(Here, Old->GetActorLocation(), Old->GetRadiusCm(), CarryZeroRadii, CruiseTurn, Left); }
				if (Left.IsIdentity(1e-9)) { CruiseTurnBody = Near; CruiseTurn = FQuat::Identity; }
				else { Q = FQuat::Identity; }
			}
			if (!Q.IsIdentity(1e-12))
			{
				if (GroundCarry < 1.f) { Q = FQuat::Slerp(FQuat::Identity, Q, GroundCarry); }
				UpdatedComponent->SetWorldLocationAndRotation(Centre + Q.RotateVector(Rv), Q * UpdatedComponent->GetComponentQuat(), false, nullptr, ETeleportType::TeleportPhysics);
				Velocity = Q.RotateVector(Velocity);
				OnTakenRound.Broadcast(*Near, Q);
				if (bCruising)
				{
					CruiseTurn = (Q * CruiseTurn).GetNormalized();
					CruiseStartRotation = Q * CruiseStartRotation;
					MarkCruisePlace();
				}
			}
		}
		CarryBodyQuat = PlanetQ;
	}
	// (A cruise keeps its own height.)
	if (bCruising) { return; }

	double WantDist = -1.0;
	if (bTerrainFollow)
	{
		// Canyon autopilot: compare the depth of the cut 400 m ahead-left, ahead and ahead-right, and yaw the hull
		// (and the velocity with it) toward the deeper side, up to 20 degrees a second. The gorge bends a few
		// hundred metres per kilometre, which a straight run leaves within seconds.
		if (bCanyonFollow && Near->Terrain && Velocity.SizeSquared() > 1.0e6)
		{
			const FVector Up = Rv.GetSafeNormal();
			const FVector Fwd = (Velocity - Up * FVector::DotProduct(Velocity, Up)).GetSafeNormal();
			if (!Fwd.IsNearlyZero())
			{
				const FVector Right = FVector::CrossProduct(Up, Fwd).GetSafeNormal();
				const double W = 4.0e4;
				auto CutAt = [&](const FVector& Pw) { return (double)Near->Terrain->SampleAtWorld(Pw, 1.0e4).CutCm; };
				const double CutL = CutAt(Here + Fwd * W - Right * W), CutC = CutAt(Here + Fwd * W), CutR = CutAt(Here + Fwd * W + Right * W);
				const double Deepest = FMath::Max3(CutL, CutC, CutR);
				if (Deepest > 1.0)
				{
					const double Diff = FMath::Clamp((CutR - CutL) / Deepest * 2.0, -1.0, 1.0);
					const double Turn = Diff * FMath::DegreesToRadians(20.0) * DeltaTime;
					if (!FMath::IsNearlyZero(Turn))
					{
						const FQuat Q(Up, Turn);
						UpdatedComponent->SetWorldRotation(Q * UpdatedComponent->GetComponentQuat(), false, nullptr, ETeleportType::TeleportPhysics);
						Velocity = Q.RotateVector(Velocity);
					}
				}
			}
		}
		// Vertical thrust moves the hover height at the same square-root rate as free flight (the old 60% of the
		// height per second compounded: a climb doubled every second and a descent crawled).
		if (!FMath::IsNearlyZero(VerticalInput))
		{
			HoverAltitudeCm = FMath::Max(HoverAltitudeCm + VerticalInput * GroundVerticalRate(HoverAltitudeCm) * DeltaTime, GroundClearanceCm);
		}
		// The height it holds is over the ground under it (as "hover" asks), and over the ground it will be over in half a second,
		// one and two, each counting for less by the slope a glide climbs by, so a rise ahead is climbed toward before it is
		// reached rather than met as a wall the hover eases up as it passes under. And never lower than its whole hull clears:
		// the highest ground under the hull, here and ahead (its keel's depth and margin over it), and its underside as it lies
		// now, at once rather than eased (rising ground drawn finer under its nose would else be in the hull before it was up).
		const double Margin = KeelMarginCm();
		const FTransform Pose = UpdatedComponent->GetComponentTransform();
		const double HullNow = HullClearRadius(Near, Pose, Margin);
		double Target = FMath::Max(SurfR + HoverAltitudeCm, HullNow);
		{
			const FVector Up = Radial;
			const FVector Way = Velocity - Up * FVector::DotProduct(Velocity, Up);
			const double Speed = Way.Size();
			if (Speed > 100.0)
			{
				const FTransform PlanetT(Near->GetActorQuat(), Centre);
				const FVector DirLocal = PlanetT.InverseTransformVectorNoScale(Up), WayLocal = PlanetT.InverseTransformVectorNoScale(Way / Speed);
				for (const double Ahead : { Speed * 0.5, Speed * 1.0, Speed * 2.0 })
				{
					const FVector At = (DirLocal + WayLocal * (Ahead / Near->GetRadiusCm())).GetSafeNormal();
					const FVector AtHull = (DirLocal + WayLocal * ((HullExtentCm.X + Ahead) / Near->GetRadiusCm())).GetSafeNormal();
					const double Under = Near->GetSurfaceRadiusCm(PlanetT.TransformPosition(At * Near->GetRadiusCm()));
					Target = FMath::Max(Target, Under + HoverAltitudeCm - 0.3 * Ahead);
					Target = FMath::Max(Target, HullGroundRadius(Near, AtHull, WayLocal, false) + HullExtentCm.Z + Margin - 0.3 * Ahead);
				}
			}
		}
		// Ease onto the contour over about half a second; up at once where the hull would otherwise be in the ground.
		WantDist = FMath::Max(FMath::Lerp(Dist, Target, 1.0 - FMath::Exp(-2.5 * DeltaTime)), HullNow);
	}
	else
	{
		// The floor: the point the ship is flown by its clearance over the ground under it, and every point of the hull's
		// underside, as it lies, its margin over the ground under each (a ship flown at a hillside stopped with its nose in it,
		// rolled or pitched lower still). Looked at whenever the ship is low enough that ground beside or ahead of its middle
		// could reach its hull: within the world's relief and the hull's size of the ground under its middle, since a wall
		// beside a canyon floor can stand that high.
		double Floor = SurfR + GroundClearanceCm;
		const double Relief = Near->Terrain ? Near->Terrain->GetParams().ReliefCm : 0.0;
		if (Dist < SurfR + GroundClearanceCm + Relief + HullExtentCm.X + HullExtentCm.Y + HullExtentCm.Z)
		{
			Floor = FMath::Max(Floor, HullClearRadius(Near, UpdatedComponent->GetComponentTransform(), KeelMarginCm()));
		}
		// (A craft that lands settles within a metre of that floor, so on a slope, where the hull's ends hold it over the ground
		// under its middle, it still comes down onto its skids, Land standing it on the slope; but only where the hull, as Land
		// would stand it, is clear of the ground under every point of it, give or take half its keel's depth (the ground's own
		// bumps under a corner, which the skids' slope reads over a few metres): a rock under a corner, or ground rising more
		// sharply than that slope, keeps it hovering on the floor.)
		if (bCanLand && Near->HasTerrain() && Dist < Floor + 100.0 && Velocity.Size() < LandingSpeedCm && VerticalInput <= 0.05f && Throttle < 0.02)
		{
			const FTransform Settled = LandingPose(Near, Centre, Radial, SurfR);
			if (HullClearRadius(Near, Settled, -0.5 * HullExtentCm.Z) <= FVector::Dist(Settled.GetLocation(), Centre) + 1.0)
			{
				Land(Near, Centre, Radial, SurfR);
				return;
			}
		}
		if (Dist < Floor) { WantDist = Floor; }
	}
	if (WantDist > 0.0)
	{
		const FVector RvNow = UpdatedComponent->GetComponentLocation() - Centre;
		const FVector RadialNow = RvNow.GetSafeNormal();
		const FVector NewPos = Centre + RadialNow * WantDist;
		UpdatedComponent->SetWorldLocation(NewPos, false, nullptr, ETeleportType::TeleportPhysics);
		// Keep the along-ground speed; drop whatever was carrying us into the ground.
		const double Inward = FVector::DotProduct(Velocity, Radial);
		if (bTerrainFollow || Inward < 0.0)
		{
			Velocity -= Radial * Inward;
		}
		AltitudeAGLCm = WantDist - SurfR;
	}
}

void UStarshipMovementComponent::SetOrbitHold(AActor* Body, double BodyRadiusCm, const FString& BodyName)
{
	if (!Body || !UpdatedComponent)
	{
		return;
	}
	EndScriptedFlight();
	const FVector Here = UpdatedComponent->GetComponentLocation();
	const FVector R = Here - Body->GetActorLocation();
	const double Dist = R.Size();
	if (Dist < 1.0)
	{
		return;
	}
	const FVector Radial = R / Dist;
	// Prograde along the current heading; if we are pointed straight at or away from the body, use the right vector.
	FVector Axis = FVector::CrossProduct(Radial, UpdatedComponent->GetForwardVector());
	if (Axis.SizeSquared() < 1e-4)
	{
		Axis = FVector::CrossProduct(Radial, UpdatedComponent->GetRightVector());
	}
	OrbitAxis = Axis.GetSafeNormal();
	OrbitBody = Body;
	OrbitBodyRadius = BodyRadiusCm;
	OrbitBodyName = BodyName;
	bFollowingVessel = Body->IsA<ASpaceVessel>();
	OrbitRadius = FMath::Max(Dist, GetOrbitMinRadius());
	// Planets: hold the current altitude. Vessels: close to a range where the ship fills some of the view.
	OrbitRadiusTarget = bFollowingVessel ? FMath::Clamp(OrbitRadius, GetOrbitMinRadius(), BodyRadiusCm * FMath::Max(FollowEngageRadii, FollowMinRadii)) : OrbitRadius;
	bOrbitHold = true;
}

double UStarshipMovementComponent::GetOrbitMinRadius() const
{
	return bFollowingVessel ? OrbitBodyRadius * FMath::Max(FollowMinRadii, 1.2f) : OrbitBodyRadius * 1.01 + 5.0e5;
}

void UStarshipMovementComponent::ClearOrbitHold()
{
	bOrbitHold = false;
	bFollowingVessel = false;
	OrbitBody = nullptr;
	OrbitBodyName.Empty();
}

FVector UStarshipMovementComponent::UpdateProximity(const FVector& Here, const FVector& Dir, float SimDt)
{
	ProximityBody = nullptr;
	ProximityCap = 0.0;
	ProximitySurface = 0.0;
	ProximityBodyName.Empty();
	if (!bProximityGovernor)
	{
		return FVector::ZeroVector;
	}
	ProximityScanTimer -= GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f;
	if (ProximityScanTimer <= 0.f)
	{
		ProximityScanTimer = 1.f;
		ProximityCandidates.Reset();
		if (UWorld* World = GetWorld())
		{
			for (TActorIterator<APlanetBody> It(World); It; ++It) { ProximityCandidates.Add({ *It, It->GetRadiusCm() }); }
			for (TActorIterator<AStarBody> It(World); It; ++It) { ProximityCandidates.Add({ *It, It->GetRadiusCm() }); }
			for (TActorIterator<AGlassWorld> It(World); It; ++It) { ProximityCandidates.Add({ *It, AGlassWorld::WallCm }); }
		}
	}
	// Among the bodies our straight-line path would pass through (within ThreatRadii), keep the tightest cap.
	FVector BestDir = FVector::ZeroVector;
	double BestCap = TNumericLimits<double>::Max(), BestSurface = 0.0;
	AActor* BestBody = nullptr;
	// The approach interval is at least two steps of the world's time, so one dilated frame covers at most half of
	// what is left; at x1 a frame is a sixtieth and the three seconds govern as before.
	const double Approach = FMath::Max((double)FMath::Max(ApproachSeconds, 0.5f), 2.0 * SimDt);
	for (const FProximityCandidate& C : ProximityCandidates)
	{
		AActor* Body = C.Body.Get();
		if (!Body)
		{
			continue;
		}
		const FVector To = Body->GetActorLocation() - Here;
		const double Dist = To.Size();
		if (Dist < 1.0)
		{
			continue;
		}
		const FVector ToDir = To / Dist;
		const double Dot = Dir.IsNearlyZero() ? 1.0 : FVector::DotProduct(Dir, ToDir);
		const double Surface = FMath::Max(Dist - C.Radius, 0.0);
		const bool bInside = Surface <= 0.0;
		if (!bInside)
		{
			if (Dot <= 0.0)
			{
				continue; // moving away
			}
			const double Periapsis = Dist * FMath::Sqrt(FMath::Max(1.0 - Dot * Dot, 0.0));
			if (Periapsis >= C.Radius * FMath::Max(ThreatRadii, 1.f))
			{
				continue; // the path misses it
			}
		}
		const double Cap = FMath::Max(Surface / Approach, MinApproachSpeed);
		if (Cap < BestCap)
		{
			BestCap = Cap;
			BestSurface = Surface;
			BestBody = Body;
			BestDir = ToDir;
		}
	}
	if (!BestBody)
	{
		return FVector::ZeroVector;
	}
	ProximityBody = BestBody;
	ProximityCap = BestCap;
	ProximitySurface = BestSurface;
	ProximityBodyName = BestBody->GetActorNameOrLabel();
	if (const APlanetBody* Planet = Cast<APlanetBody>(BestBody)) { if (!Planet->PlanetName.IsEmpty()) { ProximityBodyName = Planet->PlanetName; } }
	if (const AStarBody* Star = Cast<AStarBody>(BestBody)) { if (!Star->StarName.IsEmpty()) { ProximityBodyName = Star->StarName; } }
	if (const AGlassWorld* Glass = Cast<AGlassWorld>(BestBody)) { ProximityBodyName = Glass->GetDisplayName(); }
	return BestDir;
}

FTransform UStarshipMovementComponent::LandingPose(const APlanetBody* Body, const FVector& Centre, const FVector& Radial, double SurfR) const
{
	// The slope under the skids, from the ground height a few metres out along two tangents.
	const FVector Up = Radial;
	FVector T1 = FVector::CrossProduct(Up, UpdatedComponent->GetForwardVector()).GetSafeNormal();
	if (T1.IsNearlyZero()) { T1 = FVector::CrossProduct(Up, FVector::RightVector).GetSafeNormal(); }
	const FVector T2 = FVector::CrossProduct(T1, Up).GetSafeNormal();
	const double D = 400.0;
	auto H = [&](const FVector& T) { return Body->GetSurfaceRadiusCm(Centre + Up * SurfR + T * D); };
	const double S1 = (H(T1) - H(-T1)) / (2.0 * D);
	const double S2 = (H(T2) - H(-T2)) / (2.0 * D);
	const FVector Normal = (Up - T1 * S1 - T2 * S2).GetSafeNormal();
	// Keep the heading; stand the hull on the slope.
	FVector Fwd = UpdatedComponent->GetForwardVector();
	Fwd = (Fwd - Normal * FVector::DotProduct(Fwd, Normal)).GetSafeNormal();
	if (Fwd.IsNearlyZero()) { Fwd = T2; }
	const FQuat Rot = FRotationMatrix::MakeFromXZ(Fwd, Normal).ToQuat();
	return FTransform(Rot, Centre + Up * (SurfR + GroundClearanceCm));
}

void UStarshipMovementComponent::Land(APlanetBody* Body, const FVector& Centre, const FVector& Radial, double SurfR)
{
	if (!Body || !UpdatedComponent) { return; }
	const FTransform Pose = LandingPose(Body, Centre, Radial, SurfR);
	const FQuat Rot = Pose.GetRotation();
	const FVector Pos = Pose.GetLocation();
	UpdatedComponent->SetWorldLocationAndRotation(Pos, Rot, false, nullptr, ETeleportType::TeleportPhysics);
	const FTransform PlanetT(Body->GetActorQuat(), Centre);
	LandedLocal = FTransform(Rot, Pos).GetRelativeTransform(PlanetT);
	if (LandedBody.Get() != Body)
	{
		if (AActor* Old = LandedBody.Get()) { PrimaryComponentTick.RemovePrerequisite(Old, Old->PrimaryActorTick); }
		// Hold to this frame's planet transform, not last frame's: the hull would otherwise sit a frame's worth of
		// the ground's speed (metres) behind whoever stands beside it.
		PrimaryComponentTick.AddPrerequisite(Body, Body->PrimaryActorTick);
	}
	LandedBody = Body;
	bLanded = true;
	Velocity = FVector::ZeroVector;
	AngularVelocity = FRotator::ZeroRotator;
	Throttle = 0.0;
	ClearTerrainFollow();
	GroundBody = Body;
	AltitudeAGLCm = GroundClearanceCm;
	GroundHeightCm = SurfR - Body->GetRadiusCm();
	UE_LOG(LogTemp, Log, TEXT("Landed on %s, ground %.0f m above sea, slope %.1f deg"), *Body->GetDisplayName(), GroundHeightCm / 100.0, FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Rot.GetUpVector(), Radial), -1.0, 1.0))));
}

void UStarshipMovementComponent::HoldLanded(float DeltaTime)
{
	APlanetBody* Body = LandedBody.Get();
	if (!Body || !UpdatedComponent)
	{
		bLanded = false;
		return;
	}
	// Throttle or lift asked for: let go of the ground.
	if (VerticalInput > 0.1f || Throttle > 0.02 || ThrusterInput.Z > 0.1 || ThrusterInput.X > 0.1)
	{
		TakeOff();
		return;
	}
	// The planet turns under us: sit where we landed in its frame.
	const FTransform PlanetT(Body->GetActorQuat(), Body->GetActorLocation());
	const FTransform W = LandedLocal * PlanetT;
	UpdatedComponent->SetWorldLocationAndRotation(W.GetLocation(), W.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
	Velocity = FVector::ZeroVector;
	AngularVelocity = FRotator::ZeroRotator;
	LastSteeringInput = FVector::ZeroVector;
	LastThrusterInput = FVector::ZeroVector;
	LastVerticalInput = VerticalInput;
	SteeringInput = FVector::ZeroVector;
	ThrusterInput = FVector::ZeroVector;
	VerticalInput = 0.f;
	GroundBody = Body;
	CarryBody = Body;
	CarryBodyQuat = Body->GetActorQuat(); // in step for the take-off
	AltitudeAGLCm = GroundClearanceCm;
	const FVector Here = W.GetLocation();
	GroundHeightCm = Body->GetSurfaceRadiusCm(Here) - Body->GetRadiusCm();
}

void UStarshipMovementComponent::TakeOff()
{
	if (!bLanded) { return; }
	bLanded = false;
	if (UpdatedComponent && LandedBody.IsValid())
	{
		// A push off the skids, so the floor does not catch us again before the thrusters take over.
		const FVector Up = (UpdatedComponent->GetComponentLocation() - LandedBody->GetActorLocation()).GetSafeNormal();
		Velocity = Up * FMath::Max(LandingSpeedCm, 300.0);
	}
	if (AActor* Old = LandedBody.Get()) { PrimaryComponentTick.RemovePrerequisite(Old, Old->PrimaryActorTick); }
	LandedBody = nullptr;
}
