// Slonk - the helm in a station's harbour: taken into a berth and out of one by order, the moorings that hold her there, and a
// captain who would sooner go out through the doors on impulse. Who has the helm decides how that comes off, and what they think of
// the captain whether they ask about it first; what the rest of the crew makes of it is in CrewDecisions.cpp. The harbour itself is
// Spacedock.h. Design in docs/orders-design.md, 5.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CrewRoster.h"
#include "DockPilot.generated.h"

class AStarshipPawn;
class ASpaceStation;

namespace SlonkDock
{
	/** How an officer takes an order to go through the doors on impulse: at once, with a question first, or not at all. */
	enum class ETakes : uint8 { Gladly, Asks, Refuses };
	/** What speaks against it in them, less what speaks for it: above 0.5 they will not, below -0.05 they only wait to be told. */
	SLONK_API float DoubtOf(const FCrewMember& M, double Share);
	SLONK_API ETakes TakesIt(const FCrewMember& M, double Share);
	/** How hard it is, on the crew's scale of skill, for a share of impulse. */
	inline float DoorDifficulty(double Share) { return 66.f + 26.f * (float)FMath::Clamp((Share - 0.25) / 0.75, 0.0, 1.0); }
	SLONK_API EDoorRun RunOf(float Margin);
	/** How much room is left between her side and the door, in metres, by how well or badly it went. */
	SLONK_API double RoomOf(float Margin);
	/** The fastest she goes between the doors on a share of impulse, cm/s. */
	inline double DashSpeed(double Share) { return FMath::Lerp(6.0e4, 1.4e5, FMath::Clamp((Share - 0.25) / 0.75, 0.0, 1.0)); }
}

UCLASS(ClassGroup = (Slonk))
class SLONK_API UDockPilotComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UDockPilotComponent();

	enum class ERun : uint8 { None, In, Out };

	// ---- Where she lies.
	/** Fast in a berth, and whose. */
	bool IsMoored() const;
	ASpaceStation* GetDock() const { return Dock.Get(); }
	/** Put into a berth of it, moored, as if she had been brought there: where a session begins. */
	bool BeginIn(ASpaceStation& Station);
	/** The nearest station with berths that would take her (none: null). */
	static ASpaceStation* NearestDock(const AStarshipPawn& Ship, double MostCm = TNumericLimits<double>::Max());

	// ---- What can be ordered, what there is against it, and what the helm says.
	FString WhyNotIn(const AActor* Station, bool bSaid = true) const;
	bool TakeIn(ASpaceStation& Station, FString& Reply);
	FString WhyNotOut() const;
	/** (bJunior: by the least practised of the helm's officers, who is given her for the occasion.) */
	bool TakeOut(FString& Reply, bool bJunior = false, int32 Who = INDEX_NONE);
	FString WhyNotClear() const;
	/** The moorings only: where she goes then is the captain's own affair. */
	void ClearMoorings(FString& Reply);
	/** An order for impulse is an order to go out through the doors on it: as it is anywhere in a harbour. */
	bool IsInside() const;
	/** ...and behind the doors, or being taken out through them. */
	bool IsWithinDoors() const;
	FString WhyNotImpulse() const;
	bool AskImpulse(double Share, FString& Reply);
	/** The one that is meant when no dock is named: the one that is steered for, or one within 250,000 km. */
	ASpaceStation* DockFor(const AActor* Of) const;
	/** The officer has asked about it, and has not been answered. */
	bool IsAsked() const { return Query > 0.0; }
	void Insist(FString& Reply);
	void Relent(FString& Reply);
	/** Who would take her out if the junior is to; and whether somebody can (by their number in the roster, or that one). */
	const FCrewMember* Junior() const;
	FString WhyNotJunior(int32 Who = INDEX_NONE) const;
	/** As it stands in a list, and as it may be said: "Let Ensign Sela take her out". */
	static FString SayJunior(const FCrewMember& M);
	/** Who has the helm: the officer of the watch, or the junior who was given her. */
	const FCrewMember* Helmsman() const;

	// ---- The run.
	ERun GetRun() const { return Run; }
	bool IsBusy() const { return Run != ERun::None; }
	/** On impulse between the doors, or about to be. */
	bool IsDashing() const { return Run == ERun::Out && Dash > 0.0; }
	/** The helm has the stick, the throttle and the thrusters (not while the autopilot brings her there). */
	bool HasHelm() const { return Run != ERun::None && !bByCourse; }
	/** Given up: another order, or a hand on the stick. */
	void Belay();
	void HandTakes();
	void Struck();
	/** A course that is laid in and engaged in the harbour waits till she is out of it: whether it does. */
	bool HoldsCourse(int32 Mode, double StandoffKm, float Seconds);
	bool HasCourse() const { return ThenMode != 0; }
	void DropCourse() { ThenMode = 0; ThenWarp = 0.f; }
	/** Out of the harbour and on that course, though the helm has her still: the autopilot's mode that it will be (0: no such course). To the captain it is a leg like any other. */
	int32 LegMode() const { return bAround ? ThenMode : 0; }
	/** What the helm says to a course that is given in there. */
	FString SayCourse(const FString& Name) const;
	void CourseAt(float Warp) { ThenWarp = Warp; }
	/** What the helm is about, in a few words, for the displays ("" when nothing). */
	FString Doing() const;
	/** How it is to come off, whoever has the helm (tests, and the console). */
	TOptional<float> MarginForTest;
	/** How it came off, once that is settled. */
	float GetMargin() const { return Margin; }
	int32 GetPort() const { return Port; }
	int32 GetSide() const { return Side; }
	/** For one frame, after the rest of the helm has had its say. */
	void Fly(float DeltaTime);

private:
	AStarshipPawn* Ship() const;
	UCrewRosterSubsystem* Roster() const;
	void Says(const FString& Text) const;
	void Control(const FString& Text, const FLinearColor& Color = FLinearColor(0.75f, 0.9f, 1.f)) const;
	/** Her place in an entrance's frame, in diameters, and back. */
	FVector Local(int32 Of) const;
	static FVector Within(const AStarshipPawn& Ship, const ASpaceStation& Station, int32 Of);
	FVector World(const FVector& Q) const;
	FVector Outward() const;
	int32 NearestPort() const;
	/** The nose to a heading and the deck to the station's, no faster than so many degrees a second. */
	void Steer(const FVector& Nose, double MostDeg);
	/** Her way brought toward one that is wanted (cm/s, in the world), no faster than so much a second. */
	void Push(const FVector& Want, double AccelCm, float DeltaTime, double Share = 0.0);
	void FlyIn(float DeltaTime);
	void FlyOut(float DeltaTime);
	void FlyDash(const FVector& Q, float DeltaTime);
	void TickMoored(float DeltaTime);
	void Begin(ERun Which, ASpaceStation& Station);
	void Moor(const FString& Say);
	void Let();
	void Done();
	void GoOut(double Share);
	/** Clear of the lane: on by the course that was given, if there is one still, and round the station if it lies in the way. */
	bool Leaves();
	bool InTheWay(FVector& Round) const;
	FString SayOdds(const FCrewMember& M, double Share) const;

	TWeakObjectPtr<ASpaceStation> Dock;
	int32 Port = 0, Side = 1;
	ERun Run = ERun::None;
	/** Seconds into the leg that she is on; and since she was told to leave. */
	float Since = 0.f, Still = 0.f, Greeting = -1.f, Waited = 0.f;
	/** On her way there by the autopilot; the doors were asked for; in line with them and on her way through; she is past them. */
	bool bByCourse = false, bAsked = false, bLined = false, bPast = false, bTold = false;
	/** Cast off by order, and not out of the berth yet: she is not made fast again. */
	bool bFree = false, bPulled = false;
	FVector Way = FVector::ZeroVector;
	double Set = 0.0;
	/** The share of impulse that she goes out on (0: thrusters), and the one that was asked about. */
	double Dash = 0.0, Asked = 0.0, Query = 0.0;
	/** Impulse that was ordered where it is too late for it, or too early: taken when she is clear of the doors. */
	double Later = 0.0;
	/** Who was asked about it. */
	int32 AskedOf = INDEX_NONE;
	/** How it comes off, for each officer that it was settled for, and on how much impulse: that is settled once, till she has left. */
	TMap<int32, TPair<double, float>> Rolled;
	/** Impulse that was ordered of whoever had the helm before: who is given her is asked about it. */
	double Again = 0.0;
	/** How long the course has been for somewhere else than the dock that she is bound for. */
	float Strays = 0.f;
	bool Strayed() const;
	/** The run through the doors is known of, to the station and to the crew. */
	bool bNoted = false;
	void Note();
	/** Whoever was given her is new to it: not one whose own work it is. */
	bool Learns() const;
	/** In the doorway with her nose the wrong way: out of it first, and round. Clear, and on her way round the station. The autopilot is set by ourselves. */
	bool bTurnsRound = false, bAround = false, bOurs = false;
	/** Where she lay from the middle of the station in the last frame: who is carried off by the console or the Home key is not flown on from there. */
	TOptional<FVector> WasAt;
	/** How near the leg of the autopilot that brings her here ends. */
	double Stand = 0.0;
	/** What the course was for. */
	TWeakObjectPtr<AActor> ThenFor;
	bool bInsisted = false, bRolled = false;
	float Margin = 0.f;
	double Off = 0.0, Line = 0.0, Away = 0.0;
	void Settle(double From);
	int32 Given = INDEX_NONE;
	int32 ThenMode = 0; double ThenKm = 0.0; float ThenSeconds = 0.f, ThenWarp = 0.f;
	/** That course, taken up now that she is out. */
	void TakeUpCourse();
};
