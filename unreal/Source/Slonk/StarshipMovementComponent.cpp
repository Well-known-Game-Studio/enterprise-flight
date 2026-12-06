#include "StarshipMovementComponent.h"

#include "EngineUtils.h"
#include "GameClock.h"
#include "PlanetBody.h"
#include "PlanetTerrainComponent.h"
#include "StarBody.h"
#include "SpaceVessel.h"
#include "WormholeMouth.h"

#include "Components/SceneComponent.h"
#include "Algo/BinarySearch.h"
#include "Async/ParallelFor.h"
#include "PlanetTerrain.h"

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
		if (bInReach) { SimDt = DeltaTime; }
	}
	// Within a wormhole's reach no orbit's hold nor glide: they move the ship by their own rules, past the transit (which
	// would keep its view and light and the clock's hold while another moved the ship), and before it is taken up (which
	// would let it pass through the reach without going through).
	if (bInReach)
	{
		if (bOrbitHold) { ClearOrbitHold(); }
		bGliding = false;
	}

	if (bLanded)
	{
		HoldLanded(DeltaTime);
		if (bLanded)
		{
			return;
		}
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

	// ---- Attitude ----
	const float SteerScale = bWarpActive ? WarpSteeringScale : 1.f;
	const FRotator TargetRates(
		SteeringInput.X * MaxPitchRate * SteerScale,
		SteeringInput.Y * MaxYawRate * SteerScale,
		SteeringInput.Z * MaxRollRate * SteerScale);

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
			const FVector NewRadial = Radial.RotateAngleAxisRad(Angle, OrbitAxis).GetSafeNormal();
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
		const FVector Thrusters = (Forward * ThrusterInput.X + Right * ThrusterInput.Y + Up * ThrusterInput.Z) * ThrusterMaxSpeed;
		// Vertical thrust: a fraction of full impulse in deep space (1500 km/s), but near a planet a climb rate that
		// grows with the square root of the height above ground: 60 m/s at 100 m, 190 at 1 km, 600 at 10 km. The
		// fixed fraction was 1500 km/s next to the ground, and only felt fine going down because the terrain
		// floor swallowed it at the clearance height.
		double VerticalSpeed = VerticalThrustFraction * FullImpulseSpeed;
		if (AltitudeAGLCm >= 0.0)
		{
			VerticalSpeed = FMath::Min(VerticalSpeed, GroundVerticalRate(AltitudeAGLCm));
		}
		const FVector TargetVelocity = Forward * GetImpulseTargetSpeed() + Up * (VerticalInput * VerticalSpeed) + Thrusters;
		const FVector DeltaV = TargetVelocity - Velocity;
		// Acceleration-limited, and with a response time also a fraction of the gap each tick: the shuttle at
		// 2 g took four minutes to stop from 5 km/s, and a tap of the throttle took seconds to show.
		double MaxDeltaV = ImpulseAcceleration * SimDt;
		if (SpeedResponseSeconds > 0.f)
		{
			MaxDeltaV = FMath::Max(MaxDeltaV, DeltaV.Size() * (1.0 - FMath::Exp(-SimDt / SpeedResponseSeconds)));
		}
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
		if (Hit.IsValidBlockingHit())
		{
			// Bounce a little off whatever we hit and kill the throttle.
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

double UStarshipMovementComponent::HullFootprintRadius(const APlanetBody* Body) const
{
	// The hull as it lies: its nose and tail along its heading across the ground, and its middle, each with its sides.
	if (!Body || !UpdatedComponent) { return 0.0; }
	const FTransform PlanetT(Body->GetActorQuat(), Body->GetActorLocation());
	const FVector Up = (UpdatedComponent->GetComponentLocation() - Body->GetActorLocation()).GetSafeNormal();
	FVector Fwd = UpdatedComponent->GetForwardVector();
	Fwd = (Fwd - Up * FVector::DotProduct(Fwd, Up)).GetSafeNormal();
	if (Fwd.IsNearlyZero()) { Fwd = (UpdatedComponent->GetUpVector() - Up * FVector::DotProduct(UpdatedComponent->GetUpVector(), Up)).GetSafeNormal(); }
	if (Fwd.IsNearlyZero()) { return Body->GetSurfaceRadiusCm(UpdatedComponent->GetComponentLocation()); }
	const FVector DirLocal = PlanetT.InverseTransformVectorNoScale(Up), WayLocal = PlanetT.InverseTransformVectorNoScale(Fwd);
	double Highest = -TNumericLimits<double>::Max();
	for (const double Along : { -HullExtentCm.X, 0.0, HullExtentCm.X })
	{
		Highest = FMath::Max(Highest, HullGroundRadius(Body, (DirLocal + WayLocal * (Along / Body->GetRadiusCm())).GetSafeNormal(), WayLocal, false));
	}
	return Highest;
}

void UStarshipMovementComponent::PlanGlidePath(const TArray<double>& Keel, const TArray<double>& Wide, double Run, double R0, double R1, const FVector& HullExtent, double GroundClearance, FGlidePlan& Out)
{
	const int32 N = Keel.Num() - 1;
	Out = FGlidePlan();
	if (N < 1 || Wide.Num() != Keel.Num()) { return; }
	const double Seg = Run / N;
	// What the hull must clear at each place: the ground under it from its tail to its nose and side to side, its keel's
	// depth and a margin over that. Within a hull's length or two of either end, where the ship is told to be, its footprint
	// narrows to the keel there and the margin to the height it is told to start or end at (a glide may end beside a cliff).
	const double HalfLen = HullExtent.X;
	const double Clear = HullExtent.Z + GlideClearanceCm;
	const double Taper = FMath::Min(FMath::Max(4.0 * HalfLen, 8.0e4), Run / 3.0);
	const double StartClear = FMath::Clamp(R0 - Keel[0], GroundClearance, Clear), EndClear = FMath::Clamp(R1 - Keel[N], GroundClearance, Clear);
	TArray<double>& Floor = Out.Floor;
	TArray<double> Clr;
	Floor.SetNum(N + 1); Clr.SetNum(N + 1);
	const int32 Reach = FMath::CeilToInt32(HalfLen / FMath::Max(Seg, 1.0));
	for (int32 i = 0; i <= N; ++i)
	{
		const double X = i * Seg;
		const double EndNear = FMath::Min(X, Run - X);
		const double Footprint = FMath::SmoothStep(0.0, FMath::Max(2.0 * HalfLen, 1.0), EndNear);
		double G = Keel[i];
		for (int32 j = FMath::Max(i - Reach, 0); j <= FMath::Min(i + Reach, N); ++j)
		{
			if (FMath::Abs(j - i) * Seg <= HalfLen * Footprint + 1.0) { G = FMath::Max(G, FMath::Lerp(Keel[j], Wide[j], Footprint)); }
		}
		Clr[i] = FMath::Min(FMath::Lerp(StartClear, Clear, FMath::SmoothStep(0.0, Taper, X)), FMath::Lerp(EndClear, Clear, FMath::SmoothStep(0.0, Taper, Run - X)));
		Floor[i] = G + Clr[i];
	}
	// The way over it: the straight run from the start's height to the end's where that clears, every ridge raising the way
	// round it on GlideSlope so the ship climbs before it rather than at it; out of the start and into the end no higher
	// than a climb at GlideEndSlope from there would take it, so the ship keeps low where it can; never under the floor.
	TArray<double>& Way = Out.Way;
	Way.SetNum(N + 1);
	for (int32 i = 0; i <= N; ++i) { Way[i] = FMath::Max(Floor[i], FMath::Lerp(R0, R1, (double)i / N)); }
	for (int32 i = 1; i <= N; ++i) { Way[i] = FMath::Max(Way[i], Way[i - 1] - GlideSlope * Seg); }
	for (int32 i = N - 1; i >= 0; --i) { Way[i] = FMath::Max(Way[i], Way[i + 1] - GlideSlope * Seg); }
	for (int32 i = 0; i <= N; ++i)
	{
		const double X = i * Seg;
		Way[i] = FMath::Max(Floor[i], FMath::Min(Way[i], FMath::Min(R0 + GlideEndSlope * X, R1 + GlideEndSlope * (Run - X))));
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
	// and straight down to where it is told to end if the way ends over it. Its length runs along the path itself.
	auto AddPoint = [&Out](double X, double R, double C)
	{
		const double S = Out.S.Num() > 0 ? Out.S.Last() + FMath::Sqrt(FMath::Square(X - Out.X.Last()) + FMath::Square(R - Out.R.Last())) : 0.0;
		Out.X.Add(X); Out.R.Add(R); Out.S.Add(S); Out.Clear.Add(C);
	};
	AddPoint(0.0, R0, StartClear);
	for (int32 i = 0; i <= N; ++i) { if (i > 0 || FMath::Abs(Way[0] - R0) > 1.0) { AddPoint(i * Seg, Way[i], Clr[i]); } }
	if (FMath::Abs(Way[N] - R1) > 1.0) { AddPoint(Run, R1, EndClear); }
	Out.LeastKeelCm = TNumericLimits<double>::Max();
	for (int32 i = 0; i <= N; ++i) { Out.LeastKeelCm = FMath::Min(Out.LeastKeelCm, Way[i] - (Floor[i] - Clr[i]) - HullExtent.Z); }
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
	// The ground under the hull at every place along the way: the drawn surface and the field at full detail (a chunk drawn
	// coarser than the land is can stand over it or under it, and the chunks still to come draw the field), at the keel and
	// to either side, the field's samples on the workers. (The land's fine tiles not waited for: where one is not made yet,
	// its mean lift stands in, which the clearance covers; the check as the glide flies takes the ground as it is drawn.)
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
		ParallelFor(TerrainDirs.Num(), [&](int32 k) { Field[k] = SlonkTerrain::SurfaceHeightCm(TP, TerrainDirs[k]); });
	}
	TArray<double> Keel, Wide;
	Keel.SetNum(N + 1); Wide.SetNum(N + 1);
	for (int32 i = 0; i <= N; ++i)
	{
		double G[3];
		for (int32 s = 0; s < 3; ++s)
		{
			double Drawn = -TNumericLimits<double>::Max();
			if (Body->Terrain) { Body->Terrain->DrawnHeightAtLocalDir(TerrainDirs[3 * i + s], Drawn); }
			G[s] = Rad + FMath::Max(Drawn, Body->HasTerrain() ? Field[3 * i + s] : 0.0);
		}
		Keel[i] = G[1];
		Wide[i] = FMath::Max3(G[0], G[1], G[2]);
	}
	FGlidePlan Plan;
	PlanGlidePath(Keel, Wide, Run, R0, R1, HullExtentCm, GroundClearanceCm, Plan);
	GlideX = MoveTemp(Plan.X); GlideR = MoveTemp(Plan.R); GlideS = MoveTemp(Plan.S); GlideClear = MoveTemp(Plan.Clear);
	GlideRunCm = Run;
	GlideLift = 0.0;
	GlideLeastKeelCm = TNumericLimits<double>::Max(); GlideMostLiftCm = 0.0;
	GlideBody = Body;
	GlideEndAltitudeCm = EndAltitudeCm;
	GlideSeconds = FMath::Max(Seconds, 0.5f);
	GlideAge = 0.f;
	GlideLastLocal = GlideStartLocal.GetLocation();
	bGliding = true;
	bLanded = false;
	ClearTerrainFollow();
	ClearOrbitHold();
	Throttle = 0.0;
	AngularVelocity = FRotator::ZeroRotator;
	double Highest = R0;
	for (const double H : GlideR) { Highest = FMath::Max(Highest, H); }
	UE_LOG(LogTemp, Log, TEXT("Glide over %.0f s: %.2f km in %d places, from %.0f m to %.0f m above sea level, %.0f m at the highest, the keel at least %.0f m over the ground the plan saw (%.0f m asked away from the ends), planned in %.0f ms"), GlideSeconds,
		Run / 1.0e5, N + 1, (R0 - Rad) / 100.0, (R1 - Rad) / 100.0, (Highest - Rad) / 100.0, Plan.LeastKeelCm / 100.0, GlideClearanceCm / 100.0, (FPlatformTime::Seconds() - PlanStart) * 1000.0);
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
	// The ground ahead as it is drawn now: chunks finer than the plan saw, or a hill the field's mean stood in for, lift the
	// ship over the plan before it gets there, by the same slope the plan climbs by; the lift lets go slowly once past.
	// (A look over the next two seconds of the glide, from here, the hull's footprint each time.)
	double Need = 0.0;
	TArray<FVector> Ahead;
	for (const float Tau : { 0.f, 0.4f, 1.f, 2.f })
	{
		double Xk, Rk, Ck;
		GlideAt(GlidePace(T + Tau / GlideSeconds), Xk, Rk, Ck);
		const FVector Dk = DirOf(Xk);
		const FVector Wayk = FVector::CrossProduct(Axis, Dk).GetSafeNormal();
		// (From the tail to the nose at the place now; the places ahead by the keel and sides alone.)
		double Ground = HullGroundRadius(Body, Dk, Wayk, false);
		if (Tau == 0.f)
		{
			for (const double Along : { -HullExtentCm.X, HullExtentCm.X })
			{
				Ground = FMath::Max(Ground, HullGroundRadius(Body, (Dk + Wayk * (Along / Body->GetRadiusCm())).GetSafeNormal(), Wayk, false));
			}
		}
		// (Half the plan's clearance at the least: the plan's own keeps to its margin over the field; this is for the ground
		// the plan did not know.)
		Need = FMath::Max(Need, Ground + 0.5 * Ck + 0.5 * HullExtentCm.Z - Rk - GlideSlope * FMath::Abs(Xk - X));
	}
	GlideLift = Need >= GlideLift ? FMath::Lerp(GlideLift, Need, 1.0 - FMath::Exp(-8.0 * DeltaTime)) : FMath::Lerp(GlideLift, Need, 1.0 - FMath::Exp(-0.7 * DeltaTime));
	// (Never inside: whatever the easing, the keel over the ground under the hull now.)
	GlideLift = FMath::Max(GlideLift, HullGroundRadius(Body, D, FVector::CrossProduct(Axis, D).GetSafeNormal(), false) + GroundClearanceCm - Rp);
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
	const FVector World = PlanetT.TransformPosition(Local);
	// The velocity over the ground (the world's turn is carried, not flown, as in ApplyTerrainFloor).
	Velocity = PlanetT.GetRotation().RotateVector(Local - GlideLastLocal) / FMath::Max(DeltaTime, 1.0e-4f);
	GlideLastLocal = Local;
	UpdatedComponent->SetWorldLocationAndRotation(World, (PlanetT.GetRotation() * Q).GetNormalized(), false, nullptr, ETeleportType::TeleportPhysics);
	// Keep the ground's bookkeeping current, or the first tick after would carry the ship through the whole glide's turn.
	CarryBody = Body;
	CarryBodyQuat = Body->GetActorQuat();
	GroundBody = Body;
	GroundCarry = 1.f;
	const double SurfR = Body->GetSurfaceRadiusCm(World);
	GroundHeightCm = SurfR - Body->GetRadiusCm();
	AltitudeAGLCm = Local.Size() - SurfR;
	// (For the log: how near the hull's keel came to the ground as drawn under it, from its tail to its nose and side to side.)
	{
		const FVector WayNow = FVector::CrossProduct(Axis, D).GetSafeNormal();
		double Under = HullGroundRadius(Body, D, WayNow, false);
		for (const double Along : { -HullExtentCm.X, HullExtentCm.X }) { Under = FMath::Max(Under, HullGroundRadius(Body, (D + WayNow * (Along / Body->GetRadiusCm())).GetSafeNormal(), WayNow, false)); }
		GlideLeastKeelCm = FMath::Min(GlideLeastKeelCm, Local.Size() - HullExtentCm.Z - Under);
		GlideMostLiftCm = FMath::Max(GlideMostLiftCm, GlideLift);
	}
	if (T >= 1.f)
	{
		bGliding = false;
		Velocity = FVector::ZeroVector;
		AngularVelocity = FRotator::ZeroRotator;
		Throttle = 0.0;
		SetTerrainFollow(GlideEndAltitudeCm);
		SetLookAhead(nullptr, {});
		UE_LOG(LogTemp, Log, TEXT("Glide done: %.0f m over the ground; on the way the keel came within %.0f m of the ground as drawn under the hull, lifted up to %.0f m over the plan"),
			AltitudeAGLCm / 100.0, GlideLeastKeelCm / 100.0, GlideMostLiftCm / 100.0);
	}
}

void UStarshipMovementComponent::SetTerrainFollow(double AltitudeCm)
{
	bTerrainFollow = true;
	HoverAltitudeCm = FMath::Max(AltitudeCm, GroundClearanceCm);
	ClearOrbitHold();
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
	if (!Near) { CarryBody = nullptr; return; }
	const FVector Centre = Near->GetActorLocation();
	const FVector Rv = Here - Centre;
	const double Dist = Rv.Size();
	if (Dist < 1.0) { return; }
	const FVector Radial = Rv / Dist;
	const double SurfR = Near->GetSurfaceRadiusCm(Here);
	GroundBody = Near;
	GroundHeightCm = SurfR - Near->GetRadiusCm();
	AltitudeAGLCm = Dist - SurfR;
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
			if (!Q.IsIdentity(1e-12))
			{
				if (GroundCarry < 1.f) { Q = FQuat::Slerp(FQuat::Identity, Q, GroundCarry); }
				UpdatedComponent->SetWorldLocationAndRotation(Centre + Q.RotateVector(Rv), Q * UpdatedComponent->GetComponentQuat(), false, nullptr, ETeleportType::TeleportPhysics);
				Velocity = Q.RotateVector(Velocity);
			}
		}
		CarryBodyQuat = PlanetQ;
	}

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
		// The ground under the hull and ahead of it: from the tail to the nose and side to side, and where the ship will be
		// in half a second, one and two, each place ahead counting for less by the slope a glide climbs by (so a rise ahead
		// is climbed toward before it is reached, not met as a wall the hover eases up as it passes under).
		double Ground = FMath::Max(SurfR, HullFootprintRadius(Near));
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
					const FVector At = (DirLocal + WayLocal * ((HullExtentCm.X + Ahead) / Near->GetRadiusCm())).GetSafeNormal();
					Ground = FMath::Max(Ground, HullGroundRadius(Near, At, WayLocal, false) - 0.3 * Ahead);
				}
			}
		}
		const double Target = Ground + HoverAltitudeCm;
		// Ease onto the contour over about half a second; up at once where the hull would otherwise be in the ground.
		WantDist = FMath::Max(FMath::Lerp(Dist, Target, 1.0 - FMath::Exp(-2.5 * DeltaTime)), Ground + FMath::Min(HoverAltitudeCm, GroundClearanceCm + HullExtentCm.Z));
	}
	else if (bCanLand && Near->HasTerrain() && Dist < SurfR + GroundClearanceCm + 100.0 && Velocity.Size() < LandingSpeedCm && VerticalInput <= 0.05f && Throttle < 0.02)
	{
		Land(Near, Centre, Radial, SurfR);
		return;
	}
	else if (Dist < SurfR + GroundClearanceCm + HullExtentCm.X)
	{
		// Low enough that the hull's nose, tail or sides could be in rising ground beside the point it is flown by: the
		// floor is over the highest ground under the whole hull (a ship flown at a hillside stopped with its nose in it).
		const double Under = FMath::Max(SurfR, HullFootprintRadius(Near));
		if (Dist < Under + GroundClearanceCm) { WantDist = Under + GroundClearanceCm; }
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
	return BestDir;
}

void UStarshipMovementComponent::Land(APlanetBody* Body, const FVector& Centre, const FVector& Radial, double SurfR)
{
	if (!Body || !UpdatedComponent) { return; }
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
	const FVector Pos = Centre + Up * (SurfR + GroundClearanceCm);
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
	UE_LOG(LogTemp, Log, TEXT("Landed on %s, ground %.0f m above sea, slope %.1f deg"), *Body->GetDisplayName(), GroundHeightCm / 100.0, FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(Normal, Up))));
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
