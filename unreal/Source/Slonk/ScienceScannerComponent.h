// Slonk - the ship's science sensors: a timed scan of one object that writes a record into the science log.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ScienceLog.h"
#include "ScienceScannerComponent.generated.h"

class APlanetBody;
class ASpaceVessel;
struct FPlanetTerrainParams;

UENUM(BlueprintType)
enum class EScanState : uint8
{
	Idle,
	/** Progress is running. */
	Scanning,
	/** The target is in range but off the sensor cone: progress holds until the ship turns back. */
	Held
};

/**
 * Point the ship at something within sensor range and start a scan; after a kind-dependent number of seconds the
 * readings go into the UScienceLogSubsystem and earn points. Letting the target drift out of the sensor cone pauses
 * the scan; leaving range, going to warp or losing the target cancels it. A landed craft surveys the ground under
 * it instead (a separate record from the orbital scan of the same world).
 */
UCLASS(ClassGroup = (Slonk), meta = (BlueprintSpawnableComponent))
class SLONK_API UScienceScannerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UScienceScannerComponent();
	UFUNCTION(BlueprintCallable, Category = "Science")
	bool ActiveSweep();
	/** Till the next one can be made (0: it can). */
	float SweepSecondsLeft() const { return SweepCooldown; }
	/** How far out the one that is under way has come (cm); below 0 there is none. */
	double SweepReachCm() const;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Start scanning Target (its nav label is used for the record). False, with a reason in OutReason, if it cannot be scanned from here.
	 *  Of a ship, quietly: by what comes from her of itself, which takes four times as long, tells what she is and how she is, and not how
	 *  she is put together; and she knows nothing of it. */
	bool BeginScan(AActor* Target, const FString& Label, FString& OutReason, bool bInQuiet = false);
	/** Survey the ground under a landed craft. */
	bool BeginSurfaceSurvey(APlanetBody* Body, FString& OutReason);
	void Cancel();
	bool IsBusy() const { return State != EScanState::Idle; }
	bool IsQuiet() const { return IsBusy() && bQuiet; }
	/** That one is being looked at quietly. */
	bool IsQuietlyOn(const AActor* A) const { return A && IsQuiet() && Target.Get() == A; }
	/** It is for the frequency of her shields that she is scanned: the captain hears when we have it. */
	void TellOfShields() { bForShields = true; }
	bool IsForShields() const { return IsBusy() && bForShields; }
	/** What we knew of anybody's shields is no more good. */
	void ForgetMatch() { Matched = nullptr; MatchedFor = 0.f; }
	/** Whoever is scanned keeps our sensors out as well as they can. */
	bool IsJammed() const;
	/** The sensors of some craft of ours are on this ship, for anybody aboard her to see. */
	static bool IsOpenlyOn(const AActor& Ship);
	/** No nearer to her than this (cm), or she notices a quiet one as well; and how many times as long it takes. */
	/** Something that was on no chart is made out. */
	void CompleteFind(class AStarshipPawn& Ship, AActor& It);
	static constexpr double QuietCm = 3.0e6;
	static constexpr float QuietTimes = 4.f;
	/** What is left of the sensors' speed against somebody who wants them kept out. */
	static constexpr float Jammed = 0.4f;

	/** Our phasers are matched to the shields of this ship, as we scanned them: so much more they take from them. */
	static constexpr float Edge = 1.4f;
	static constexpr float EdgeSeconds = 40.f;
	bool IsMatchedTo(const AActor* Ship) const { return Ship && Matched.Get() == Ship && MatchedFor > 0.f; }
	float GetMatchedFor() const { return MatchedFor; }
	/** A beam of ours is on her shields: how much more it does there; and it is from now on that she can find out why. */
	float EdgeOn(const AActor& Ship);
	/** Whether a thing is far enough ahead of us for the sensors to work on it. */
	bool Faces(const AActor* Actor) const;
	/** A system was renamed under a scan in progress: the label the record will carry follows it (so the record
	 *  matches the migrated log and counts toward the survey), the surface survey's included. */
	void RenameSystem(const FString& Old, const FString& New);

	UFUNCTION(BlueprintPure, Category = "Science") EScanState GetState() const { return State; }
	UFUNCTION(BlueprintPure, Category = "Science") float GetProgress() const { return Progress; }
	UFUNCTION(BlueprintPure, Category = "Science") FString GetTargetLabel() const { return TargetLabel; }
	UFUNCTION(BlueprintPure, Category = "Science") AActor* GetTarget() const { return Target.Get(); }
	/** What the sensors are on, or were on until so many seconds ago: what there is to read on every display that tells of it. */
	AActor* JustOn(double Within) const;
	/** They are done with that. */
	void NoteOn(AActor* A);
	/** Short status for the HUD: "align to target", "hold position"... */
	UFUNCTION(BlueprintPure, Category = "Science") FString GetStatusText() const { return Status; }

	/** Classify any actor the nav list can hold; Surface never comes from here. False if it is not scannable. */
	static bool ClassifyTarget(const AActor* Actor, EScanKind& OutKind);
	/** The log key for an actor: "<system>/<label>", the system being the nearest star system anchor. */
	static FString KeyFor(const AActor* Actor, const FString& Label);
	/** Name of the star system an object (or the ship) is in; "Deep space" without one. */
	static FString SystemNameAt(const UWorld* World, const FVector& Location);
	/** Keys of everything that counts toward a system's survey: its star(s) and planets. */
	static void SurveyKeys(const UWorld* World, const FVector& Location, FString& OutSystem, TArray<FString>& OutKeys);
	/** What a world scan says of its surface from its terrain's climate: on a tidally locked world the night side's
	 *  ice, a hot (past half the liquid range) or baked (past 0.72) day side, and the temperate ring; nothing on a world
	 *  that turns. */
	static void ClimateSurfaceFacts(const FPlanetTerrainParams& TP, TArray<FString>& OutSurface);
	/** Range test used both to start and to keep a scan: the distance left to the surface and the range allowed. */
	bool InRange(const AActor* Actor, EScanKind Kind, double& OutDistCm, double& OutRangeCm) const;

	/** Half-angle of the sensor cone about the ship's nose (deg); outside it the scan holds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Science") float ConeDeg = 75.f;
	/** Worlds: within this many radii of the surface, never closer than WorldMinRangeCm allows. */
	/** Multiplies every range below; the ship systems set it from the sensors' state. */
	UPROPERTY(BlueprintReadWrite, Category = "Science") float RangeScale = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Science") float WorldRangeRadii = 6.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Science") double WorldMinRangeCm = 2.0e8;
	/** Stars: within this many AU of the photosphere. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Science") float StarRangeAu = 1.0f;
	/** Stations, ships, hostiles: within this of their centre (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Science") double VesselRangeCm = 1.5e7;
	/** Belts: within this many half-widths of the ring's centre line. Nebulae: within this many radii of the centre. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Science") float BeltRangeHalfWidths = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Science") float NebulaRangeRadii = 1.5f;
	/** Scan durations in seconds by kind (index = EScanKind). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Science") TArray<float> SecondsByKind;
	/** Multiplier on every duration (the shuttle's short-range sensors are quicker up close). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Science") float SpeedFactor = 1.f;

	/** A completed scan belongs to this observer and the installed hull. */
	bool HasSectorScan(const AActor* Ship) const;

private:
	TMap<TWeakObjectPtr<const AActor>,uint32> SectorScans;
	void TickSweep(float DeltaTime);
	float SweepCooldown = 0.f;
	float SweepAge = -1.f;
	UPROPERTY(Transient) TObjectPtr<class UStaticMeshComponent> SweepMesh;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> SweepMID;
	TSet<TWeakObjectPtr<AActor>> SweepHits;
	void Complete();
	void Finish(const FString& Why);
	/** However a scan ended. */
	void Rest();
	void BuildRecord(FScanRecord& R) const;
	void FactsForWorld(const APlanetBody* P, FScanRecord& R) const;
	void FactsForSurface(const APlanetBody* P, FScanRecord& R) const;
	void FactsForStar(const AActor* S, FScanRecord& R) const;
	void FactsForVessel(const AActor* V, FScanRecord& R) const;
	void FactsForBelt(const AActor* B, FScanRecord& R) const;
	void FactsForNebula(const AActor* N, FScanRecord& R) const;
	/** Deterministic 0..1 from the record key and a salt. */
	static float Roll(const FString& Key, int32 Salt);
	float Duration() const;

	EScanState State = EScanState::Idle;
	bool bQuiet = false, bToldJammed = false, bForShields = false;
	/** Whose shields we have the measure of, for how much longer, and whether she has been hit with it yet. */
	TWeakObjectPtr<AActor> Matched;
	float MatchedFor = 0.f;
	bool bEdgeUsed = false, bToldEdge = false;
	void TickMatched(float DeltaTime);
	void Match(ASpaceVessel& Ship);
	TWeakObjectPtr<AActor> Target;
	TWeakObjectPtr<AActor> Was;
	double WasAt = -1.0e9;
	EScanKind Kind = EScanKind::Planet;
	FString TargetLabel;
	FString Status;
	float Progress = 0.f;
	/** Where the ship sat when a surface survey began (the sample point). */
	FVector SurfacePoint = FVector::ZeroVector;
};
