// Slonk - kinematic 6DOF flight model for a capital starship (impulse + warp).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/MovementComponent.h"
#include "StarshipMovementComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnStarshipCollision, const FHitResult&, Hit);

/**
 * Kinematic flight model for a very large ship. Not physics-simulated: speeds at warp are far beyond
 * anything Chaos should see, so the component integrates its own velocity and angular rates and moves
 * the updated component directly. Sweeps for collision at impulse, teleports at warp.
 *
 * Steering input is in the range [-1, 1] per axis and is consumed every tick (set it every frame).
 */
UCLASS(ClassGroup = (Starship), meta = (BlueprintSpawnableComponent))
class SLONK_API UStarshipMovementComponent : public UMovementComponent
{
	GENERATED_BODY()

public:
	UStarshipMovementComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// ---- Impulse drive -------------------------------------------------------------------------

	/** Speed at full (100%) impulse, cm/s. Canon full impulse is 0.25 c. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Impulse")
	double FullImpulseSpeed = 7.4948e9;

	/** Linear acceleration at impulse, cm/s^2. 0 -> full impulse in about 8 s by default. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Impulse")
	double ImpulseAcceleration = 9.4e8;

	/** Speed = FullImpulseSpeed * throttle^ThrottleExponent, so low throttle gives km/s precision near planets. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Impulse", meta = (ClampMin = "1", ClampMax = "5"))
	float ThrottleExponent = 3.f;

	/** Reverse thrust is limited to this fraction of full impulse. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Impulse", meta = (ClampMin = "0", ClampMax = "1"))
	double ReverseThrottleLimit = 0.25;

	/** With this above 0 a speed change also closes exponentially over about this many seconds, whatever its size,
	 *  so a small craft answers the throttle at once instead of grinding through its full acceleration from km/s.
	 *  The acceleration above still applies as the floor (it finishes the tail). 0 = acceleration-limited only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Impulse", meta = (ClampMin = "0", ClampMax = "30"))
	float SpeedResponseSeconds = 0.f;

	/** Scale on the vertical-thruster rate near the ground, which grows with the square root of the height: a
	 *  300 m ship wants tens of metres a second at touchdown height, a 10 m shuttle a few. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Impulse", meta = (ClampMin = "0.05", ClampMax = "5"))
	float VerticalRateScale = 1.f;

	// ---- Attitude control ---------------------------------------------------------------------

	/** Max pitch rate, deg/s. A capital ship, but one that has to be fun to fly: a 180 takes ~6 s. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attitude")
	float MaxPitchRate = 30.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attitude")
	float MaxYawRate = 30.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attitude")
	float MaxRollRate = 50.f;

	/** How quickly angular rates approach their target (1/s). Lower = heavier feel. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attitude")
	float AngularResponse = 3.5f;

	/** Steering authority while at warp, as a fraction of impulse rates. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attitude", meta = (ClampMin = "0", ClampMax = "1"))
	float WarpSteeringScale = 0.35f;

	// ---- Vertical thrust and orbit hold -------------------------------------------------------

	/** Max vertical (ship-up) thruster speed as a fraction of full impulse. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Impulse", meta = (ClampMin = "0", ClampMax = "1"))
	float VerticalThrustFraction = 0.02f;

	/** Vertical input in [-1, 1] as of the last tick (for the HUD). */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	float LastVerticalInput = 0.f;

	/** Per-frame vertical thruster input, +1 = up along the hull. Consumed each tick. */
	UFUNCTION(BlueprintCallable, Category = "Starship|Movement")
	void SetVerticalInput(float Up) { VerticalInput = FMath::Clamp(Up, -1.f, 1.f); }

	// ---- Reaction control thrusters ----------------------------------------------------------

	/** Top speed from the manoeuvring thrusters alone (cm/s): docking speeds, 250 m/s by default. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Thrusters")
	double ThrusterMaxSpeed = 2.5e4;
	/** The most she makes in the harbour of a station with docks (ASpaceStation::InHarbour), by the impulse drive or up and down, cm/s:
	 *  a touch of either is kilometres a second in the open. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Thrusters")
	double HarbourMaxSpeed = 2.5e4;
	/** More than that, for as long as she is under an order for it (UDockPilotComponent): 0 for none. */
	double HarbourLeave = 0.0;
	double HarbourLimit() const { return FMath::Max(HarbourMaxSpeed, HarbourLeave); }
	/** Fast in a berth: nothing that is done at the helm moves her till she is cast off. And somebody is trying to. */
	bool bMoored = false, bPulled = false;
	/** The station whose harbour she is in (AStarshipPawn::TickHarbour); none in the open. */
	TWeakObjectPtr<class ASpaceStation> Harbour;

	/** Body-frame thruster input (forward, right, up) in [-1, 1] as of the last tick (for FX / HUD). */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	FVector LastThrusterInput = FVector::ZeroVector;

	/** Steering input (pitch, yaw, roll) the last tick consumed (for FX). */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	FVector LastSteeringInput = FVector::ZeroVector;

	/** Per-frame thruster translation input along (forward, right, up), each in [-1, 1]. Consumed each tick. */
	UFUNCTION(BlueprintCallable, Category = "Starship|Movement")
	void SetThrusterInput(const FVector& ForwardRightUp)
	{
		ThrusterInput = FVector(FMath::Clamp(ForwardRightUp.X, -1.0, 1.0), FMath::Clamp(ForwardRightUp.Y, -1.0, 1.0), FMath::Clamp(ForwardRightUp.Z, -1.0, 1.0));
	}

	/** Evasive (AStarshipPawn::Evade): the helm throws her about with the thrusters, this way in the world (cm/s), on top of whatever she
	 *  is doing and whoever steers her; and leans her into it by so much roll. They stand till they are changed. */
	FVector Jink = FVector::ZeroVector;
	/** What the thrusters carry her at, whoever works them (the world's way, cm/s). */
	FVector Thrown = FVector::ZeroVector;
	float Lean = 0.f;

	/** While holding orbit the ship circles OrbitBody at OrbitRadius; the throttle sets the tangential speed. */
	UPROPERTY(BlueprintReadOnly, Category = "Orbit")
	bool bOrbitHold = false;

	UPROPERTY(BlueprintReadOnly, Category = "Orbit")
	TObjectPtr<AActor> OrbitBody;

	UPROPERTY(BlueprintReadOnly, Category = "Orbit")
	FString OrbitBodyName;

	UPROPERTY(BlueprintReadOnly, Category = "Orbit")
	double OrbitRadius = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Orbit")
	double OrbitBodyRadius = 0.0;

	/** True when the held body is a vessel (ship / station): station-keeping on a moving target. */
	UPROPERTY(BlueprintReadOnly, Category = "Orbit")
	bool bFollowingVessel = false;

	/** Closest station-keeping range to a vessel, in multiples of its bounding radius. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbit")
	float FollowMinRadii = 2.5f;

	/** Range the hold eases in to when it engages on a vessel, in bounding radii (so the ship is actually visible). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbit")
	float FollowEngageRadii = 6.f;

	/** Range the hold is easing toward (cm); PgUp/PgDn move it. */
	UPROPERTY(BlueprintReadOnly, Category = "Orbit")
	double OrbitRadiusTarget = 0.0;

	/** While holding orbit and not steering, the nose turns to keep the body ahead (orbit plane level). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbit")
	bool bOrbitFaceBody = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbit")
	float OrbitFaceRate = 1.5f;

	/** Cap on the orbital speed (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbit")
	double OrbitMaxSpeed = 3.0e8;

	/** Start circling Body (radius BodyRadiusCm) at the current distance, prograde along the current heading. */
	UFUNCTION(BlueprintCallable, Category = "Starship|Movement")
	void SetOrbitHold(AActor* Body, double BodyRadiusCm, const FString& BodyName);

	UFUNCTION(BlueprintCallable, Category = "Starship|Movement")
	void ClearOrbitHold();
	double GetOrbitMinRadius() const;

	UFUNCTION(BlueprintPure, Category = "Starship|Movement")
	double GetOrbitSpeed() const
	{
		// Around a vessel the throttle circles at most a quarter turn per second, whatever the range.
		const double Cap = bFollowingVessel ? FMath::Max(OrbitRadius * 1.5, 1.0) : OrbitMaxSpeed;
		return FMath::Clamp(GetImpulseTargetSpeed(), -Cap, Cap);
	}

	/** Orbital period at the current throttle (s), 0 when stationary. */
	UFUNCTION(BlueprintPure, Category = "Starship|Movement")
	double GetOrbitPeriod() const { const double V = FMath::Abs(GetOrbitSpeed()); return V > 1.0 ? 2.0 * PI * OrbitRadius / V : 0.0; }

	// ---- Terrain -----------------------------------------------------------------------------

	/** The ship never gets closer to the ground than this, cm (planets with terrain; the sea-level sphere still blocks). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain")
	double GroundClearanceCm = 3000.0;

	/** Half the hull's length, width and height, cm (the pawn sets them from its own): a glide and the terrain following
	 *  keep the whole hull clear of the ground, not only the point it is flown by. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain")
	FVector HullExtentCm = FVector(15250.0, 7100.0, 3600.0);

	/** Terrain following: hold HoverAltitudeCm above the ground under the ship; PgUp/PgDn (vertical) change it. */
	UPROPERTY(BlueprintReadOnly, Category = "Terrain")
	bool bTerrainFollow = false;

	UPROPERTY(BlueprintReadOnly, Category = "Terrain")
	double HoverAltitudeCm = 0.0;

	/** Nearest planet with a ground under us (within 1.5 radii), else null. */
	UPROPERTY(BlueprintReadOnly, Category = "Terrain")
	TObjectPtr<AActor> GroundBody;

	/** Near a world the craft is carried round with its spin, as if the air held it: the velocity and the HUD speed
	 *  become ground-relative, so zero throttle hovers over one spot and a landing needs no matching of the
	 *  surface's hundreds of metres a second. Full carry below CarryFullRadii from the centre, none above
	 *  CarryZeroRadii, blended between (terrain following and landing are always fully carried). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain", meta = (ClampMin = "1", ClampMax = "3"))
	float CarryFullRadii = 1.05f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Terrain", meta = (ClampMin = "1", ClampMax = "4"))
	float CarryZeroRadii = 1.35f;

	/** How much of the ground's motion the craft is riding this tick, 0..1 (for the HUD). */
	UPROPERTY(BlueprintReadOnly, Category = "Terrain")
	float GroundCarry = 0.f;

	/** For what keeps its place by the ship and is not part of her: said as it happens, each time she is taken round a world by
	 *  its turning, or goes round it in an orbit held about it, and by how much. (Told so, it moves in the same breath as she
	 *  does, whichever of them, or of the world, comes first in a frame.) */
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnTakenRound, const AActor& /*World*/, const FQuat& /*Turn*/);
	FOnTakenRound OnTakenRound;

	/** Down by a world: under LowCm over its sea level, or its mean level. (Not over the ground beneath her, which rises and
	 *  falls as it goes by; and she is not down again till she is somewhat under it, nor this side of it and that by turns.) */
	bool IsLow() const { return bLow; }
	static constexpr double LowCm = 2.0e7;

	// ---- Landing ------------------------------------------------------------------------------

	/** Small craft settle: within the clearance height, below LandingSpeed, with no throttle or lift asked for, the
	 *  craft lands, sits on the slope and turns with the planet until throttle or vertical thrust lifts it again. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Landing")
	bool bCanLand = false;

	/** Ground speed below which the craft settles (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Landing")
	double LandingSpeedCm = 600.0;

	UPROPERTY(BlueprintReadOnly, Category = "Landing")
	bool bLanded = false;

	/** Leave the ground: a small upward push, then normal flight. */
	UFUNCTION(BlueprintCallable, Category = "Starship|Movement")
	void TakeOff();

	/** Ground height under the ship above that planet's sea level, cm. */
	UPROPERTY(BlueprintReadOnly, Category = "Terrain")
	double GroundHeightCm = 0.0;

	/** Altitude above the ground under the ship, cm; negative when no planet is near. */
	UPROPERTY(BlueprintReadOnly, Category = "Terrain")
	double AltitudeAGLCm = -1.0;

	UFUNCTION(BlueprintCallable, Category = "Starship|Movement")
	void SetTerrainFollow(double AltitudeCm);

	UFUNCTION(BlueprintCallable, Category = "Starship|Movement")
	void ClearTerrainFollow() { bTerrainFollow = false; bCanyonFollow = false; }
	/** With terrain following on, steer along the canyon: yaw each tick toward the deeper cut ahead. */
	void SetCanyonFollow(bool bOn) { bCanyonFollow = bOn; }

	/**
	 * A glide (for filmed runs: `terrain glide`): fly over Seconds to a pose fixed to a planet's ground, given in the
	 * world now, and hover there EndAltitudeCm above the ground. The ship turns toward it, crosses on a height profile
	 * that clears every ridge on the way by a margin and climbs or descends no steeper than a slope, then turns to the
	 * end's heading; position and heading ease in and out. It all runs in the planet's frame, so the world turns with
	 * it. Inputs are ignored meanwhile.
	 */
	void StartGlide(class APlanetBody* Body, const FTransform& EndWorld, double EndAltitudeCm, float Seconds);
	bool IsGliding() const { return bGliding; }

	/** What a cruise keeps its pace by: a ball (a world, a star), its rings if it has any, or a cloud flown through. */
	struct FCruiseMark { FVector At = FVector::ZeroVector; double RadiusCm = 0.0; bool bCloud = false; FVector Pole = FVector::UpVector; double RingInnerCm = 0.0, RingOuterCm = 0.0; FString Name; };
	/** A cruise's way: places along its curve, and the share of the cruise's time by which each is reached (0 to 1). */
	struct FCruisePlan { TArray<FVector> At; TArray<double> Time; };
	/** How far a place is from the nearest of the marks (its surface, the ring's plane where the ring is, a quarter of a
	 *  cloud's radius within it), cm. */
	static double CruiseRoom(const FVector& At, const TArray<FCruiseMark>& Marks) { return CruiseRoom(At, At, Marks); }
	/** The same along a straight piece of the way, where it comes nearest. */
	static double CruiseRoom(const FVector& From, const FVector& To, const TArray<FCruiseMark>& Marks);
	/** Plans a cruise from Points[0], where the ship lies heading StartDir, through the rest in order: a smooth curve, flown
	 *  the faster the more room there is about it. False, and why, if it would go through a ball (the start's own height above
	 *  one is as low as it may go, for a ship that lies in a basin under a world's datum), and Out is left empty then. The
	 *  hills of a world are not looked at: keep a cruise above them, and come down by a glide. */
	static bool PlanCruise(const TArray<FVector>& Points, const FVector& StartDir, const TArray<FCruiseMark>& Marks, FCruisePlan& Out, FString& Why);
	/** The speed at which the impulse drive (Accel, up to Full) still stops in what is Left of a leg, with a fifth in hand, the last of
	 *  it closed by a like share every moment (all but a third of it in Ease seconds); and the speed to come out of warp at, Left before
	 *  the end when the drive lets go at Entry and takes DropSeconds to ease down, in frames of Step, so that the approach goes on from
	 *  there without a stop; Held is the most she moves at meanwhile, whatever the drive's speed (the governor's hold near a world).
	 *  cm, cm/s. */
	static double ApproachSpeed(double Left, double Accel, double Full, double Ease);
	static double SpeedOutOfWarp(double Left, double Entry, double Held, double DropSeconds, double Step, double Accel, double Full, double Ease);
	/** The most she may do with her nose OffDeg from where she is going, Dist away, and still come round to it, turning at TurnDeg a second of
	 *  the world's: any faster and she is past it before she has turned, and goes round it for good. No bound at all on the bearing. */
	static double TurningSpeed(double Dist, double OffDeg, double TurnDeg);
	/** What the autopilot asks for on impulse: the approach's speed, no more than will let her come round, and never so much that the next
	 *  frame (Step, of the world's seconds) takes her further than half of what is left. */
	static double ImpulseLegSpeed(double Left, double Dist, double OffDeg, double TurnDeg, double Step, double Accel, double Full, double Ease)
	{
		return FMath::Min3(ApproachSpeed(Left, Accel, Full, Ease), TurningSpeed(Dist, OffDeg, TurnDeg), FMath::Max(Left, 0.0) / FMath::Max(2.0 * Step, 1.0e-6));
	}
	/** How fast the clock may run with this many seconds to go to something at the speed she is closing on it: x1 ten seconds away, x100 at
	 *  a hundred, by the square. */
	static double ClockToGo(double Seconds) { return FMath::Max(1.0, FMath::Square(Seconds / 10.0)); }
	/** Where the turn of the ground puts a place of a cruise's way (all from one origin): turned about the world's middle, so it
	 *  is as high over the ground as it was laid. In full where that turn carries a ship, and let go of over the next radii out,
	 *  so little for the way flown there that it is not seen. Turn is what is left of it there. */
	static FVector CruiseTurned(const FVector& Laid, const FVector& Centre, double RadiusCm, double FromRadii, const FQuat& Whole, FQuat& Turn);
	/**
	 * A cruise (for filmed runs: `cruise`): fly over Seconds through Points, offsets from a body's middle along the world's
	 * axes, nose along the way, as fast as there is room: past a world at a few hundred kilometres a second, between two at
	 * thousands. The body is what the way is laid from, so it holds while the world moves. bLevel ends it upright over the
	 * body. Near a world's ground it turns with it, as the ship does in any flight. Steering and throttle do nothing
	 * meanwhile; a stop, the warp drive, an orbit's hold, a wormhole's reach or being put elsewhere ends it, and the ship is
	 * at rest at its end. False, with a warning in the log and whatever flight there was left going, if there is no such way.
	 */
	bool StartCruise(AActor* About, const TArray<FVector>& Points, const TArray<FCruiseMark>& Marks, float Seconds, bool bLevel);
	bool IsCruising() const { return bCruising; }
	/** Ends a glide or a cruise where the ship is, at rest. */
	void EndScriptedFlight();

	/** A glide's path in the vertical plane of its great circle: each point's distance along the ground from the start, its
	 *  radius, its length along the path, the clearance kept there (cm); and at each of the places the ground was looked at,
	 *  the floor the way keeps over (the ground under the hull and the clearance) and the way's own radius; the least the
	 *  keel stood over the ground under it on the way. */
	struct FGlidePlan { TArray<double> X, R, S, Clear, Floor, Way; double LeastKeelCm = 0.0; /** Where it ends: where it was told, or higher where the hull would be in the ground there. */ double EndR = 0.0; };
	/** Plans a glide over ground looked at every Run / (Keel.Num() - 1) along it (Keel: the ground's radius under the keel,
	 *  Wide: the highest across the hull's width, cm), from radius R0 to R1, for a hull of half extents HullExtent and a
	 *  least clearance GroundClearance (cm). StartGlide's, and the tests'. */
	static void PlanGlidePath(const TArray<double>& Keel, const TArray<double>& Wide, double Run, double R0, double R1, const FVector& HullExtent, double GroundClearance, FGlidePlan& Out);
	/** Logs the ground under each point of the hull's underside as it lies now, as drawn and at full detail, and how high its
	 *  middle must stand for each to clear it: the dev command "terrain hull". */
	void LogHullClearance() const;
	UPROPERTY(BlueprintReadOnly, Category = "Terrain")
	bool bCanyonFollow = false;

	// ---- Proximity governor -------------------------------------------------------------------

	/**
	 * Near a planet or star, closing speed is capped so the body fills the view over seconds instead of
	 * being crossed in a frame: cap = max(distance to surface / ApproachSeconds, MinApproachSpeed). The divisor is
	 * at least two simulation steps, so a dilated frame (ten seconds of the world at x600) covers at most half the
	 * distance left, and the unswept warp move is bounded by that distance besides: the clock's own hold for a body
	 * is said by the pawn and applies from the next frame, so this frame has to protect itself.
	 * At warp the cap slows the ship; once it falls below full impulse the warp drive drops out.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Proximity")
	bool bProximityGovernor = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Proximity", meta = (ClampMin = "0.5", ClampMax = "30"))
	float ApproachSeconds = 3.f;

	/** The governor only acts when the current heading would pass within this many radii of the body. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Proximity", meta = (ClampMin = "1", ClampMax = "5"))
	float ThreatRadii = 1.3f;

	/** Floor for the closing-speed cap (cm/s), so the surface can still be reached. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Proximity")
	double MinApproachSpeed = 2.0e5;

	/** True while the governor is holding the ship below what the throttle or warp factor asks for. */
	UPROPERTY(BlueprintReadOnly, Category = "Proximity")
	bool bProximityLimited = false;

	/** Current closing-speed cap toward the nearest body (cm/s), or 0 when no body is near. */
	UPROPERTY(BlueprintReadOnly, Category = "Proximity")
	double ProximityCap = 0.0;
	/** Distance from the hull to that body's surface this frame (0 when none, or inside it). */
	double ProximitySurface = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Proximity")
	FString ProximityBodyName;

	/** Body currently governing the speed, if any. */
	UPROPERTY(BlueprintReadOnly, Category = "Proximity")
	TObjectPtr<AActor> ProximityBody;

	// ---- Runtime state ------------------------------------------------------------------------

	/** Current throttle in [-ReverseThrottleLimit, 1]. */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	double Throttle = 0.0;

	/** Current body-frame angular velocity in deg/s (Pitch, Yaw, Roll). */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	FRotator AngularVelocity = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Category = "State")
	bool bWarpActive = false;
	TWeakObjectPtr<class AWormholeMouth> Wormhole;

	/** Speed commanded by the warp drive while bWarpActive (cm/s). */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	double WarpSpeed = 0.0;

	UPROPERTY(BlueprintAssignable, Category = "Events")
	FOnStarshipCollision OnCollision;
	/** How fast she was going into the last thing she hit (cm/s), before it stopped her; along it does not count. */
	double ImpactSpeed = 0.0;

	// ---- API ----------------------------------------------------------------------------------

	UFUNCTION(BlueprintCallable, Category = "Starship|Movement")
	void SetThrottle(double NewThrottle);

	UFUNCTION(BlueprintCallable, Category = "Starship|Movement")
	void AdjustThrottle(double Delta);

	/** Set the per-frame steering input, each axis in [-1, 1]. +Pitch = nose up, +Yaw = nose right, +Roll = roll right. */
	UFUNCTION(BlueprintCallable, Category = "Starship|Movement")
	void SetSteeringInput(float Pitch, float Yaw, float Roll);

	/** Adds to the per-frame steering input (accumulates until the next tick). */
	UFUNCTION(BlueprintCallable, Category = "Starship|Movement")
	void AddSteeringInput(float Pitch, float Yaw, float Roll);

	/** The wormhole whose reach the ship is in (AWormholeMouth::MoveShip): it moves the ship there in the wormhole's own
	 *  terms, the attitude and the speed still the ship's; none outside any. */
	class AWormholeMouth* GetWormhole() const { return Wormhole.Get(); }

	/** Called by the warp drive. While active, the ship moves at exactly WarpSpeed along its forward axis. */
	UFUNCTION(BlueprintCallable, Category = "Starship|Movement")
	void SetWarp(bool bActive, double InWarpSpeed);

	UFUNCTION(BlueprintPure, Category = "Starship|Movement")
	double GetSpeed() const { return Velocity.Size(); }

	/** Speed the impulse drive is currently trying to reach (cm/s), signed. */
	UFUNCTION(BlueprintPure, Category = "Starship|Movement")
	double GetImpulseTargetSpeed() const { return FMath::Sign(Throttle) * FMath::Pow(FMath::Abs(Throttle), (double)ThrottleExponent) * FullImpulseSpeed; }

	UFUNCTION(BlueprintPure, Category = "Starship|Movement")
	FVector GetSteeringInput() const { return SteeringInput; }

	/** Smoothed steering (what the ship is actually doing), each axis in [-1, 1]. Useful for FX / HUD. */
	UFUNCTION(BlueprintPure, Category = "Starship|Movement")
	FVector GetNormalizedAngularVelocity() const;

	/** How fast she goes up and down on her lifters, so high over the ground (cm/s). */
	double GroundVerticalRate(double AltitudeCm) const;

private:
	/** Evaluate every body against the heading; returns the unit direction to the governing body (zero if none threatens). */
	FVector UpdateProximity(const FVector& Here, const FVector& Dir, float SimDt);
	void ApplyTerrainFloor(float DeltaTime);
	/** Settle on the ground under the craft: skids on the slope, heading kept, position remembered in the planet's frame. */
	void Land(class APlanetBody* Body, const FVector& Centre, const FVector& Radial, double SurfR);
	/** Where Land would stand the craft: over the ground under it by its clearance, on the slope its skids read. */
	FTransform LandingPose(const class APlanetBody* Body, const FVector& Centre, const FVector& Radial, double SurfR) const;
	/** Each tick while landed: ride the planet's spin, zero the motion, lift off when asked. */
	void HoldLanded(float DeltaTime);
	TWeakObjectPtr<class APlanetBody> LandedBody;
	FTransform LandedLocal;
	/** The ground body's rotation when we last rode it: the carry follows its actual turn since then. */
	TWeakObjectPtr<AActor> CarryBody;
	FQuat CarryBodyQuat = FQuat::Identity;
	/** The glide under way: its body, the start and end in that body's frame (unscaled), the path in the vertical plane
	 *  of the great circle between them (each point's distance along the ground from the start and its radius, cm; a
	 *  point may stand straight over the one before, for a climb out of a canyon before the ship moves off), the path's
	 *  length up to each point (cm, along the path itself, which the glide's pace runs on), and the clock. */
	bool bGliding = false;
	TWeakObjectPtr<class APlanetBody> GlideBody;
	FTransform GlideStartLocal, GlideEndLocal;
	TArray<double> GlideX, GlideR, GlideS;
	/** The clearance the plan kept over the ground at each point (cm, from the point the ship is flown by). */
	TArray<double> GlideClear;
	double GlideRunCm = 0.0;
	double GlideEndAltitudeCm = 0.0;
	float GlideAge = 0.f, GlideSeconds = 1.f;
	FVector GlideLastLocal = FVector::ZeroVector;
	/** How far the ship is lifted over the plan for ground the plan did not know (drawn since, or finer), cm. */
	double GlideLift = 0.0;
	/** For the log: the least the keel cleared the ground drawn under the hull by on the way, and the most it was lifted. */
	double GlideLeastKeelCm = 0.0, GlideMostLiftCm = 0.0;
	void TickGlide(float DeltaTime);
	/** The cruise under way: what its way is laid from, the way, the clock, and whether it ends upright over the body. */
	bool bCruising = false, bCruiseLevel = false;
	TWeakObjectPtr<AActor> CruiseAbout;
	FCruisePlan Cruise;
	FQuat CruiseStartRotation = FQuat::Identity;
	float CruiseAge = 0.f, CruiseSeconds = 1.f;
	/** The world whose ground has carried the ship off the way as it was laid, and how far round (CruiseTurned). */
	TWeakObjectPtr<class APlanetBody> CruiseTurnBody;
	FQuat CruiseTurn = FQuat::Identity;
	/** Where the last tick left the ship: from the body the way is laid from, and in the universe. */
	FVector CruiseLast = FVector::ZeroVector, CruiseLastUniverse = FVector::ZeroVector;
	void MarkCruisePlace();
	void TickCruise(float DeltaTime);
	/** Where on the glide's path a share of its length lies: the distance along the ground, the radius, and the clearance
	 *  the plan kept there. */
	void GlideAt(double Share, double& OutX, double& OutR, double& OutClear) const;
	/** The ground under the hull at a planet-local direction going a way along the ground (unit, planet-local): the highest
	 *  of the drawn surface and the field at full detail, at the keel and to either side, as a radius, cm. */
	double HullGroundRadius(const class APlanetBody* Body, const FVector& DirLocal, const FVector& WayLocal, bool bField) const;
	/** The least radius (cm) the middle of a hull in a pose (world) may stand at, so that every point of its keel's face and its
	 *  top's (which faces the ground past a right angle of roll or pitch), as it lies in that pose, stands KeelMarginCm over
	 *  the ground under it: as drawn, or (bField) the land at full detail. */
	double HullClearRadius(const class APlanetBody* Body, const FTransform& PoseWorld, double KeelMarginCm, bool bField = false) const;
	/** The margin a hull's underside keeps over the ground: what of the ground clearance its keel's depth leaves, a metre at
	 *  the least. */
	double KeelMarginCm() const { return FMath::Max(GroundClearanceCm - HullExtentCm.Z, 100.0); }
	/** The terrain the look-ahead was last given to, so it can be let go of when the ship leaves it or stops. */
	TWeakObjectPtr<class UPlanetTerrainComponent> LookAheadTerrain;
	/** Tells the world's terrain where the ship will be over the next seconds, so its ground is built before it gets there
	 *  (UPlanetTerrainComponent::SetLookAhead); none: let it go. */
	void SetLookAhead(class APlanetBody* Body, const TArray<FVector>& WorldPoints);
	TArray<TWeakObjectPtr<class APlanetBody>> TerrainBodies;
	float TerrainScanTimer = 0.f;

	/** (Pitch, Yaw, Roll) in [-1, 1], consumed each tick. */
	FVector SteeringInput = FVector::ZeroVector;
	float VerticalInput = 0.f;
	FVector ThrusterInput = FVector::ZeroVector;
	FVector OrbitAxis = FVector::UpVector;
	/** She is so far from this world's middle: whether that is low over it (IsLow). */
	void MarkLow(const APlanetBody& Over, double Dist);
	TWeakObjectPtr<const APlanetBody> LowOver;
	bool bLow = false;
	float ProximityScanTimer = 0.f;
	struct FProximityCandidate { TWeakObjectPtr<AActor> Body; double Radius = 0.0; };
	TArray<FProximityCandidate> ProximityCandidates;
};
