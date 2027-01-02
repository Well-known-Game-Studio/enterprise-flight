// Slonk - the ship as a crewed machine: subsystems with integrity and power, an alert state, the senior staff who
// carry out the captain's orders and report back, and the bridge log of what they said.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GridCondition.h"
#include "ShipSystemsComponent.generated.h"

UENUM(BlueprintType)
enum class EShipSystem : uint8
{
	Shields = 0,
	Phasers,
	Torpedoes,
	Warp,
	Impulse,
	Sensors,
	LifeSupport,
	Count UMETA(Hidden)
};

// A completed command is evaluated once, when its result is known.
enum class EShipOrderResult : uint8 { Secured, Flushed, ThermalStop, Trip, SupplyLost, Bypass };
struct FCommandDecision
{
	EShipSystem Load = EShipSystem::Count;
	EShipOrderResult Result = EShipOrderResult::Secured;
	float Seconds = 0.f;
	float Heat = 0.f;
	bool bUnderFire = false;
	bool bRescue = false;
	// A transfer was already feeding the load when the burst began.
	bool bFed = false;
};

// A break on one side does not change the other line or repair the load.
struct FShipConduits
{
	float Health[2] = { 1.f, 1.f }; // port, starboard
	int32 Active = 0;
	float Worst() const { return FMath::Min(Health[0], Health[1]); }
	int32 BestSide() const { return Health[1-Active] > Health[Active] ? 1-Active : Active; }
};

/** How much of a line, or of the reactor, is gone, in the steps it is spoken of in: whole enough, worn, failing, dead. */
inline int32 DamageStep(float Is) { return Is<=0.f ? 3 : Is<=.25f ? 2 : Is<=.75f ? 1 : 0; }

UENUM(BlueprintType)
enum class EAlertState : uint8 { Green, Yellow, Red };

UENUM(BlueprintType)
enum class EStation : uint8
{
	Engineering = 0,
	Tactical,
	Science,
	Helm,
	Operations,
	Medical,
	Security,
	Count UMETA(Hidden)
};

USTRUCT(BlueprintType)
struct FShipSystemState
{
	GENERATED_BODY()
	/** 0..1: how much of the system still works. */
	UPROPERTY(BlueprintReadOnly) float Integrity = 1.f;
	/** Power share, 1 = its normal draw. Diverting raises one and lowers the rest. */
	UPROPERTY(BlueprintReadOnly) float Power = 1.f;
	/** A repair team is working on this system or its conduits. */
	UPROPERTY(BlueprintReadOnly) bool bRepairing = false;
};

USTRUCT(BlueprintType)
struct FOfficer
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString Rank;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString Name;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) EStation Station = EStation::Engineering;
	/** The junior who takes the post when the officer is in sickbay or lost. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString Acting;
	UPROPERTY(BlueprintReadOnly) bool bInjured = false;
	UPROPERTY(BlueprintReadOnly) bool bLost = false;
	float RecoverSeconds = 0.f;
	/** The roster member who holds the station now; a change resets the availability. */
	int32 RosterId = -1;
	/** Who answers for the station right now. */
	FString Speaker() const;
	bool OnDuty() const { return !bInjured && !bLost; }
};

USTRUCT(BlueprintType)
struct FShipCrew
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Complement = 502;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 SickbayBeds = 24;
	/** Fractional so casualties can accrue slowly; shown rounded. */
	UPROPERTY(BlueprintReadOnly) float Fit = 502.f;
	UPROPERTY(BlueprintReadOnly) float Injured = 0.f;
	UPROPERTY(BlueprintReadOnly) float Critical = 0.f;
	UPROPERTY(BlueprintReadOnly) float Dead = 0.f;
	int32 Casualties() const { return FMath::RoundToInt(Injured + Critical + Dead); }
};

USTRUCT(BlueprintType)
struct FShipStores
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 TorpedoCapacity = 96;
	/** 0..1 of the lockers: repairs use parts, treatment uses medical supplies. */
	UPROPERTY(BlueprintReadOnly) float SpareParts = 1.f;
	UPROPERTY(BlueprintReadOnly) float MedicalSupplies = 1.f;
};

UENUM(BlueprintType)
enum class ETriage : uint8 { CriticalFirst, WalkingWounded };

/** What the captain has been told of one system: a beam that cuts at it sixty times a second is a few words, and that it
 *  works again is news only of one that was said to be hurt, or was. */
struct FHurtTold
{
	float Told = 1.f, Lowest = 1.f;
	bool bTold = false, bOutTold = false;
	/** Worth a word: one good blow, or a tenth gone since the last, or that it has stopped altogether. */
	bool IsNews(float Before, float Now) { Lowest = FMath::Min(Lowest, Now); return Before - Now > 0.02f || Told - Now >= 0.1f || (Now <= 0.f && !bOutTold); }
	void Tell(float Now) { Told = Now; bTold = true; bOutTold = bOutTold || Now <= 0.f; }
	/** Mended to here: true when it is whole again and that is worth a word. */
	bool Mended(float Now)
	{
		// (Out, and out again a moment after the team had it turning over, is said once.)
		if (Now < 1.f) { Told = FMath::Max(Told, Now); bOutTold = bOutTold && Now < 0.1f; return false; }
		const bool bNews = bTold || Lowest < 0.9f; *this = FHurtTold(); return bNews;
	}
};

/** How much a report matters to whoever hears it. Urgent ones are spoken at once, and are all that is spoken with "Emergencies" chosen.
 *  A warning is kept before a routine line when more is said than can be spoken. (The colour is for the eye alone.) */
UENUM(BlueprintType)
enum class EReportGrade : uint8 { Routine, Warning, Urgent };

USTRUCT(BlueprintType)
struct FBridgeLogEntry
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) float Time = 0.f;
	UPROPERTY(BlueprintReadOnly) EStation Station = EStation::Engineering;
	UPROPERTY(BlueprintReadOnly) FString Speaker;
	UPROPERTY(BlueprintReadOnly) FString Text;
	UPROPERTY(BlueprintReadOnly) FLinearColor Color = FLinearColor::White;
	UPROPERTY(BlueprintReadOnly) EReportGrade Grade = EReportGrade::Routine;
};

class AStarshipPawn;
class UCrewRosterSubsystem;

/** A place inside the ship, in pawn space, with what lives there. See ShipCompartments.h for the map. */
struct FCompartment
{
	FString Name;
	FString Deck;
	/** The system that lives here, or Count for quarters, bays and the like. */
	EShipSystem System = EShipSystem::Count;
	/** The senior officer whose post is here, or Count. The bridge holds several; see bBridge. */
	EStation Station = EStation::Count;
	bool bBridge = false;
	/** Pawn-space box, cm. */
	FVector Center = FVector::ZeroVector;
	FVector Extent = FVector::ZeroVector;
	/** Share of the complement normally in here, for casualties. */
	float CrewShare = 0.f;
	/** Visible damage 0..1 for the display; eases off with repairs. */
	float Damage = 0.f;
	float LastHitTime = -1000.f;

	bool Contains(const FVector& P) const { return FMath::Abs(P.X - Center.X) <= Extent.X && FMath::Abs(P.Y - Center.Y) <= Extent.Y && FMath::Abs(P.Z - Center.Z) <= Extent.Z; }
	FBox Box() const { return FBox(Center - Extent, Center + Extent); }
};

/** Where a hit landed, in pawn space, for the display's flash. */
struct FShipHitMark
{
	FVector Point = FVector::ZeroVector;
	float Time = -1000.f;
	int32 Facing = -1;
	/** Whether any of it reached the hull, or the shield took it all. */
	bool bThrough = false;
};

UCLASS(ClassGroup = (Slonk), meta = (BlueprintSpawnableComponent))
class SLONK_API UShipSystemsComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UShipSystemsComponent();
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// ---- the captain's orders ----
	/** The captain's order; or, bByWatch, the officer on watch's doing, who has said so already. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Orders") void SetAlert(EAlertState NewAlert, bool bByWatch = false);
	/** "Divert power to shields": that system to 150 %, the others share what is left of the budget. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Orders") void DivertPower(EShipSystem To);
	UFUNCTION(BlueprintCallable, Category = "Ship|Orders") void BalancePower();
	// One switchable tie between two buses, plus an independent battery.
	const FShipConduits& Conduits(EShipSystem System) const { return Lines[int32(System)]; }
	void DamageConduit(EShipSystem System, int32 Side, float Loss);
	FString CheckConduit(EShipSystem System, int32 Side) const;
	bool SwitchConduit(EShipSystem System, int32 Side);
	void BypassDamage();
	FString ConduitReport() const;
	void RestoreConduits(TConstArrayView<float> Values, uint8 Starboard, uint8 ByChief = 0);
	uint8 MovedFeeds() const { return Moved; }
	const FGridCondition& GridState() const { return Grid; }
	void RestoreGrid(const FGridCondition& Saved);
	float ReactorRating() const { return Grid.Reactor * float(EShipSystem::Count); }
	float TrunkRating(int32 Side) const { return 4.25f * (Side==0 ? Grid.Port : Grid.Starboard); }
	float TrunkDraw(int32 Side) const { return Draw[Side]; }
	float Output() const { return Draw[0]+Draw[1]; }
	float HailScale() const;
	EShipSystem PushedSystem() const { return Pushed; }
	FString CheckOverdrive(EShipSystem System) const;
	bool BeginOverdrive(EShipSystem System, float Roll);
	void StopOverdrive();
	FString ReactorReport() const;
	FString LimitStatus() const;
	float TripChance() const;
	float FeedCapacity(EShipSystem System) const;
	float ReserveCharge() const { return Battery; }
	EShipSystem Donor() const { return FeedFrom; }
	EShipSystem Recipient() const { return FeedTo; }
	EShipSystem EmergencyLoad() const { return Auxiliary; }
	FString CheckTransfer(EShipSystem From, EShipSystem To) const;
	FString CheckDivert(EShipSystem To) const;
	FString CheckReserve(EShipSystem To) const;
	bool TransferPower(EShipSystem From, EShipSystem To);
	bool UseReserve(EShipSystem To);
	void SecureReserve();
	FString PowerReport() const;
	void SetSecondPriority(EShipSystem System);
	EShipSystem SecondPriority() const { return TeamTwo; }
	// Team numbers match the two crew stations on the engineering board.
	float TeamETA(int32 Team) const;
	FString TeamStatus(int32 Team) const;
	EShipSystem BypassLoad() const { return Jumper; }
	FString CheckBypass(EShipSystem System) const;
	bool FitBypass(EShipSystem System);
	void ReleaseBypass();
	FString CoolantReport() const;
	FString CheckFlush() const;
	bool FlushCoolant();
	FString EngineeringAdvice() const;
	int32 WorkingTeam(EShipSystem System) const;
	/** The equipment or one of its lines can still be mended out here. */
	bool NeedsRepair(EShipSystem System) const;
	/** A team is on it, or there is nothing left to do. */
	bool RepairInHand(EShipSystem System) const { return WorkingTeam(System) || !NeedsRepair(System); }
	/** Count releases both assignments to the chief engineer. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Orders") void SetRepairPriority(EShipSystem System);
	/** Sickbay works the critical first (default) or returns the walking wounded to duty first. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Orders") void SetTriage(ETriage NewTriage);
	/** Take on torpedoes, parts, supplies and replacements from a station within reach; a minute alongside. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Orders") bool BeginResupply();
	/** Is a station within ResupplyRangeKm and the ship slow enough? OutWhy says what is missing. */
	bool CanResupply(FString& OutWhy, AActor** OutStation = nullptr) const;
	/** The range and speed conditions against one station in particular. */
	bool CanResupplyAt(const AActor* Station, FString& OutWhy) const;
	/** An order typed at the console: "alert red", "power shields", "repair warp", "balance", "triage", "resupply". */
	bool HandleOrder(const TArray<FString>& Args, FString& OutReply);
	/** Shields: reinforce one facing (0 fore, 1 aft, 2 port, 3 starboard) at the others' expense, or -1 for even. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Orders") void ReinforceShields(int32 Facing);
	int32 GetReinforcedFacing() const { return ReinforcedFacing; }
	static FString FacingName(int32 Facing);
	/** Dev: set a system's integrity outright. */
	void DevSetIntegrity(EShipSystem System, float Integrity) { Systems[(int32)System].Integrity = FMath::Clamp(Integrity, 0.f, 1.f); UpdatePower(0.f); }

	// ---- what happens to the ship ----
	/** Called by the pawn when a hit lands: some of what got through the shields breaks something. */
	void OnHit(float Applied, float ThroughShields);
	/** A located hit: LocalPoint and LocalDir in pawn space pick the compartment, and what is in it suffers. */
	void OnHitAt(float Applied, float ThroughShields, const FVector& LocalPoint, const FVector& LocalDir);
	const TArray<FCompartment>& GetCompartments() const { return Compartments; }
	/** The last few located hits, newest last; the pawn marks every one, shields or not. */
	const TArray<FShipHitMark>& GetRecentHits() const { return RecentHits; }
	void MarkHit(const FVector& LocalPoint, int32 Facing, bool bThrough);
	TArray<FCompartment>& MutableCompartments() { return Compartments; }
	/** Rebuild the compartment map from the pawn's hull anchors (called at BeginPlay; again if the hull changes). */
	void BuildCompartments();
	/** The scale a system's output should have now: integrity and power together, with the alert's posture. */
	UFUNCTION(BlueprintPure, Category = "Ship") float Effectiveness(EShipSystem System) const;
	UFUNCTION(BlueprintPure, Category = "Ship") EAlertState GetAlert() const { return Alert; }

	// ---- The conn ----
	/** Whether the captain is in the chair; otherwise an officer holds the conn while the captain is about the ship. */
	UFUNCTION(BlueprintPure, Category = "Ship") bool CaptainHasConn() const { return Conn == EStation::Count; }
	EStation ConnStation() const { return Conn; }
	/** The captain leaves the chair: the senior officer on the bridge takes the conn and says so. */
	void HandOverConn();
	/** The captain sits down again. */
	void TakeConn();
	/** "the captain", or the rank and name of whoever has the conn. */
	FString ConnName() const;
	/** 0 to 1: how quick the officer at tactical is to see a thing for what it is (their junior, with them in sickbay). */
	float WatchWits() const { return WitsAt(EStation::Tactical); }
	/** The same of any station: the best there is at it of the two who stand it, and how well they are. */
	float WitsAt(EStation Station) const;
	/** Tests: how quick the watch is with no crew aboard to ask. */
	float WitsForTest = 0.f;
	/** The head of the department's, else the second's, whichever is fit to stand it; 0 with neither. */
	static float WitsOf(const struct FCrewMember* Head, const struct FCrewMember* Second, EStation Station = EStation::Tactical);
	UFUNCTION(BlueprintPure, Category = "Ship") const FShipSystemState& GetSystem(EShipSystem System) const { return Systems[(int32)System]; }
	UFUNCTION(BlueprintPure, Category = "Ship") EShipSystem GetRepairPriority() const { return RepairPriority; }
	const TArray<FOfficer>& GetOfficers() const { return Officers; }
	const FShipCrew& GetCrew() const { return Crew; }
	const FShipStores& GetStores() const { return Stores; }
	/** Beaten: the hull has taken all it can, and whoever did it has the ship at her mercy. She is not lost: people are, and something is
	 *  taken, and what is left of her is a slow warp and next to no guns, till a station has had her in hand. bStruck: we gave in before
	 *  it came to that, and only what they wanted is gone. */
	void Beaten(const class ASpaceVessel& By, bool bStruck);
	bool IsCrippled() const { return bCrippled; }
	/** Something within hail goes by another name now: who and what is there is looked at again on the next tick. */
	void LookAround() { NearbyTimer = 0.f; }
	void RestoreDamage(bool bDisabled, TConstArrayView<float> Values, float Charge = 1.f);
	/** Something from a ship that has cause to be grateful, for what we did (At: "at Sirius"). */
	void TakeGift(const class ASpaceVessel& From, const FString& At);
	/** As far as her own people can mend a system: all the way, unless she is crippled. */
	float MendsTo(EShipSystem System) const;
	/** Breathable air across the decks, 0..1; falls when life support cannot keep up. */
	float GetAtmosphere() const { return Atmosphere; }
	/** Where the air is heading given life support's effectiveness right now. */
	float AtmosphereTarget() const;
	ETriage GetTriage() const { return Triage; }
	bool IsResupplying() const { return ResupplyLeft > 0.f; }
	float ResupplySecondsLeft() const { return ResupplyLeft; }
	/** Fit crew over complement, floored: fewer hands means slower repairs and sloppier systems. */
	float CrewFactor() const;
	/** Wounded treated per second right now, after supplies, staff and air. */
	float TreatRatePerSecond() const;
	int32 SickbayInUse() const { return FMath::Min(FMath::RoundToInt(Crew.Critical + Crew.Injured * 0.25f), Crew.SickbayBeds); }
	const TArray<FBridgeLogEntry>& GetLog() const { return Log; }
	/** Counts every report ever made; the log itself is capped, so watch this to know it changed. */
	int32 GetLogRevision() const { return LogRevision; }
	/** The officer at a station, or null if the post is empty. */
	const FOfficer* OfficerAt(EStation Station) const;
	/** An officer speaks: on the screen, and into the bridge log. */
	/** Whoever stands at that station now, by the roster; nobody, where there is no roster or no one fit for it. */
	const FCrewMember* SpeakerAt(EStation At) const;
	void Report(EStation From, const FString& Text, const FLinearColor& Color = FLinearColor(0.75f, 0.9f, 1.f), EReportGrade Grade = EReportGrade::Routine);
	/** A line from someone without a station of their own (the first officer, the chief of the boat). */
	void ReportAs(const FString& Speaker, const FString& Text, const FLinearColor& Color = FLinearColor(0.75f, 0.9f, 1.f));
	/** The crew roster behind the counts and the officers' names (null on craft without the crew model). */
	UCrewRosterSubsystem* GetRoster() const { return Roster.Get(); }
	void UseRosterForTest(UCrewRosterSubsystem* R);
	/** The ship was hit within the last few seconds. */
	bool IsUnderFire() const;
	/** Names and ranks of the officer list from the roster's heads and seconds. */
	void SyncOfficersFromRoster();
	/** The medical counts and the officer list from the roster as it is (a session's start, a new complement). */
	void ResetCountsFromRoster();
	/** One named person hurt or killed off the ship (a mission): the medical counts and the roster move together. */
	bool HurtCrewMember(int32 Id, bool bKilled, bool bCritical, const FString& Where);
	static FString SystemName(EShipSystem System);
	static FString StationName(EStation Station);
	static FString AlertName(EAlertState Alert);
	static bool ParseSystem(const FString& Word, EShipSystem& Out);

	/** The senior staff. Edit here to rename the crew. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Crew")
	TArray<FOfficer> Officers;
	/** First team rate. Second team works at two thirds, local crews at one third. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship") float RepairPerSecond = 0.008f;
	/** How much integrity one point of hull damage takes from a system it hits. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship") float DamagePerHullPoint = 0.004f;
	/** Wounded per point of damage through the shields; a third of them critical. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Crew") float WoundedPerHullPoint = 0.12f;
	/** Treatment rate at full staff and supplies, people per second. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Crew") float BaseTreatRate = 0.15f;
	/** Off for small craft: no casualties, no sickbay, no air model; repairs and orders still work. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Crew") bool bCrewModel = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Crew") FShipCrew Crew;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Stores") FShipStores Stores;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Stores") float ResupplyRangeKm = 50.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Stores") float ResupplySeconds = 45.f;

private:
	UPROPERTY() TArray<FShipSystemState> Systems;
	EAlertState Alert = EAlertState::Green;
	EStation Conn = EStation::Count;
	EShipSystem RepairPriority = EShipSystem::Count;		// Count = the chief picks
	EShipSystem TeamTwo = EShipSystem::Count;
	EShipSystem Working[2] = { EShipSystem::Count, EShipSystem::Count };
	EShipSystem FeedFrom = EShipSystem::Count, FeedTo = EShipSystem::Count;
	EShipSystem Auxiliary = EShipSystem::Count;
	float Battery = 1.f;
	FShipConduits Lines[int32(EShipSystem::Count)];
	/** How bad each line and the reactor were when last spoken of. A beam strikes every frame, and a team mends a hair
	 *  of a cut line between two frames: only what is worse than was told is told. */
	int32 LineTold[int32(EShipSystem::Count)][2] = {};
	int32 ReactorTold = 0;
	/** How long each system has sat on a dead line with a sound one beside it, in the ship's seconds. */
	float DeadLine[int32(EShipSystem::Count)] = {};
	/** Which systems were put on their other line by the chief, or by a breaker, and not by the captain: a bit each. */
	uint8 Moved = 0;
	void WatchBreakers(float Seconds);
	float Urgency(int32 Index) const;
	float RepairConduits(int32 Index, float Work);
	struct FRepairParty
	{
		bool Started = false;
		FVector Position = FVector::ZeroVector;
		FVector Goal = FVector::ZeroVector;
		FString Destination;
		float Remaining = 0.f;
	};
	FRepairParty Parties[2];
	void DispatchTeams();
	/** What the chief would do about one system short of power or worn out; nothing when there is nothing to be done. */
	FString AdviceOn(EShipSystem Load) const;
	float MoveTeam(int32 Slot, float Seconds);
	EShipSystem Jumper = EShipSystem::Count;
	FCommandDecision Burst;
	bool OnRescueCourse(EShipSystem Load) const;
	void FinishBurst(EShipOrderResult Result);
	void RecordDecision(const FCommandDecision& Decision);
	void CreditTransfer(EShipSystem To, float Before);
	bool bWarnedHot = false;
	FGridCondition Grid;
	EShipSystem Pushed = EShipSystem::Count;
	float Draw[2] = {4.f,3.f};
	float Local[int32(EShipSystem::Count)] = {1.f,1.f,1.f,1.f,1.f,1.f,1.f};
	float ExposureLeft = 0.f;
	float AddedPower = 0.f;
	bool bLimited = false;
	void SupplyGrid();
	void TickGrid(float DeltaTime, float Sim);
	void DrawExtra();
	float StressRate() const;
	float Exposure(float Seconds) const;
	float PushRoom(EShipSystem System) const;
	void ReportPower(EShipSystem Load, float Before, const FString& Words);
	uint64 ReportLine(EStation From, const FString& Words, const FLinearColor& Color, EReportGrade Grade, uint64 ReplyTo);
	void UpdateBasePower(float Seconds);
	void UpdatePower(float Seconds);
	TArray<FBridgeLogEntry> Log;
	int32 LogRevision = 0;
	float ReportCooldown[(int32)EShipSystem::Count] = { 0 };
	FHurtTold Hurts[(int32)EShipSystem::Count];
	UPROPERTY(VisibleAnywhere, Category = "Ship|Crew") float Atmosphere = 1.f;
	ETriage Triage = ETriage::CriticalFirst;
	float ResupplyLeft = 0.f;
	TWeakObjectPtr<AActor> ResupplyStation;
	float MedicalReportCooldown = 0.f, LifeSupportReportCooldown = 0.f, PendingWounded = 0.f, PendingDead = 0.f;
	bool bPartsOutReported = false, bSuppliesOutReported = false, bAirWarned = false;
	TArray<FCompartment> Compartments;
	TArray<FShipHitMark> RecentHits;
	int32 ReinforcedFacing = -1;
	/** Break a system by Loss, with the chief's report; Where names the compartment when known. */
	void DamageSystem(int32 Index, float Loss, const FString& Where);
	/** The roster lives the ship's time, names the casualties and lends its heads to the officer list. */
	void TickRoster(float DeltaTime, float RealDeltaTime);
	TWeakObjectPtr<UCrewRosterSubsystem> Roster;
	int32 RosterRevisionSeen = -1;
	/** The missions live the ship's time too and speak through the same log. */
	void TickMissions(float DeltaTime, const TArray<FString>& Nearby, bool bAlongside, const FString& StationName, float RealDeltaTime);
	float NearbyTimer = 0.f;
	TArray<FString> NearbyNames;
	/** Nothing with a name for thirty thousand kilometres about (looked up with the names). */
	bool bDeepSpace = false;
	FString AlongsideNoted;
	TArray<FString> HeldLines;
	float HeldLineCooldown = 0.f;
	int32 PickRandomSystem() const;
	void InjureOfficer(float ThroughShields, const FCompartment* Where);
	/** Wound and kill in proportion to what got through; Scale weights it by how many people are where it landed. */
	void ApplyCasualties(float ThroughShields, float Scale = 1.f);
	void TickCrew(float DeltaTime);
	void TickLifeSupport(float DeltaTime);
	void TickResupply(float DeltaTime);
	void FinishResupply();
	// the pawn's own numbers before any system scales them
	float BaseMaxShield = 100.f, BaseShieldRecharge = 5.f, BasePhaserDps = 30.f, BasePhaserRecharge = 8.f, BaseTorpedoCooldown = 2.5f, BaseMaxWarp = 9.99f;
	double BaseWarpOne = 2.99792458e10;
	double BaseImpulse = 7.4948e9;
	bool bBaseCached = false;
	void CacheBase();
	void ApplyEffects(float Seconds = 0.f);
	float EffectAt(EShipSystem System, float Power) const;
	/** What of her shields' reach the generators still hold: it follows their power up at once, and down slowly. */
	float ShieldHeld = 0.f;
	void AssignTeams();
	void TickRepairs(float DeltaTime);
	bool bCrippled = false;
	/** What By takes off us, in words. */
	FString Plunder(const class ASpaceVessel& By);
	AStarshipPawn* Ship() const;
};
