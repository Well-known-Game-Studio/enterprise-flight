// Slonk - who lies in wait for the Enterprise, and who calls for her: sets the ships where they are to be, passes on what the officers
// notice of them, and has them strike, come out, or go, by the rules in Snare.h. And the probe that is sent to look where we cannot.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Snare.h"
#include "SpaceVessel.h"
#include "SnareComponent.generated.h"

class APlanetBody;
class AProceduralStarship;
class AStarfleetProbe;
class AStarshipPawn;
class ASpaceTraffic;

UCLASS(ClassGroup = (Slonk))
class SLONK_API USnareComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	USnareComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	/** The Enterprise's, from wherever the captain is. */
	static USnareComponent* Of(const UObject* Context);

	/** Sets one, with whoever would do it here; Means, whether harm is meant by it, if that is not to be left to chance. False when there is
	 *  no place for it, or there is one already. */
	bool Set(SlonkSnare::EKind Kind, FRandomStream& Rng, TOptional<bool> Means = {});
	/** Everybody in it goes, and nothing has been. */
	void Clear();
	void Run(float Dt);

	const SlonkSnare::FSnare& Get() const { return Snare; }
	/** One is set, or what came of it is not over yet. */
	bool IsOn() const { return bOn; }
	const TArray<TWeakObjectPtr<AProceduralStarship>>& GetShips() const { return Ships; }
	AProceduralStarship* GetCaller() const { return Caller.Get(); }
	/** A ship that calls for help, whom we can speak to from anywhere at this star. */
	bool IsCalling(const AActor* A) const { return A && Caller.Get() == A && IsWaiting(); }
	/** We have been told of enough to call into the dark for somebody. */
	bool HasSuspicion() const;
	/** What the bridge makes of it, for a board; empty with nothing. */
	FString Text() const;
	/** The same for the tactical board, which has a word for it when there is nothing too: the same word whether there is nothing or nobody has
	 *  noticed anything, or it would be the board that gave them away. */
	FString Board() const;
	static constexpr const TCHAR* NothingText = TEXT("Nothing out there but what is listed, as far as we know.");

	/** What we can do about it: call to whoever is out there; ask a ship that calls to prove herself; or tell her that we know. Whether
	 *  it came to anything. */
	bool CallOut();
	bool Prove();
	bool Accuse();
	/** A sweep has gone over her. */
	void Swept(AProceduralStarship& Ship);

	/** A probe is sent: to what it is told to go to, or to the ship that is on our board, to what was listed last, round the world that lies nearest,
	 *  or back along our wake. Whether one went. */
	bool SendProbe(AActor* To = nullptr);
	bool HasProbeOut() const { return Probe.IsValid(); }
	/** Seconds till the next one is fuelled. */
	float ProbeIn() const { return ProbeWait; }
	/** Where the next would go, in words ("round Vulcan"); empty with nowhere to send it. */
	FString ProbeText(AActor* To = nullptr) const;
	/** Tests: what is thrown for whatever we say to them. */
	float RollForTest = -1.f;

private:
	SlonkSnare::FSnare Snare;
	TArray<TWeakObjectPtr<AProceduralStarship>> Ships;
	TWeakObjectPtr<AProceduralStarship> Caller;
	TWeakObjectPtr<APlanetBody> World;
	/** She who calls is to be marked for the helm, as soon as the watch has her. */
	bool bMark = false;
	class AStarshipHUD* Display() const;
	bool bOn = false, bToldAside = false, bToldFaint = false;
	/** We have fired on the ship that calls. They are on their way; and the ship that calls is free of them. */
	bool bWronged = false, bParting = false, bFree = false;
	/** There is something else out here to be seen to, looked for now and then. */
	bool bElsewhere = false;
	float ElseTimer = 0.f;
	/** Which way we were heading a moment ago. */
	FVector Heading = FVector::ZeroVector;
	/** Seconds that nobody of them has had anything to do with us. */
	float Done = 0.f;
	int32 Pick = 0;
	FRandomStream Rng;

	AStarshipPawn* Us() const;
	ASpaceTraffic* Traffic() const;
	void Say(EStation From, const FString& Words, int32 Grade = 1) const;
	FString WorldName() const;
	SlonkSnare::FNow Now(float Dt);
	void Tell();
	void Strike();
	void Found();
	void Over();
	/** They have had it out with us, and it is over one way or another. */
	void Settle();
	/** The ship that calls is out of her trouble, or lost. */
	void Freed(const FString& Thanks);
	/** We fired on her ourselves, and she wants no more of us. */
	void Wronged();
	/** One is set and nothing has come of it yet. */
	bool IsWaiting() const { return bOn && Snare.IsOn(); }
	void Lost(const FString& Words);
	/** Of them, those who are still somewhere hereabouts. */
	int32 NumHere() const;
	float Roll() const { return RollForTest >= 0.f ? RollForTest : FMath::FRand(); }
	/** She goes on her way, when she has been here for so long yet. */
	void SeeOff(AProceduralStarship* Ship, float StaysFor) const;
	AProceduralStarship* Make(EStarshipClass Class, const FVector& At);
	/** The nearest world that somebody could be behind. */
	APlanetBody* WorldNear() const;
	FVector SideOf(int32 Which) const;

	/** The probe that is out, and what it is after. */
	TWeakObjectPtr<AStarfleetProbe> Probe;
	TWeakObjectPtr<APlanetBody> ProbeWorld;
	TWeakObjectPtr<AProceduralStarship> ProbeShip;
	TWeakObjectPtr<AActor> ProbeThing;
	FVector ProbeFrom = FVector::ZeroVector;
	float ProbeFor = 0.f, ProbeWait = 0.f;
	bool bProbeLooked = false;
	enum class EProbeTo : uint8 { Nowhere, Ship, World, Wake, Thing };
	EProbeTo ProbeGoes(AProceduralStarship*& OutShip, APlanetBody*& OutWorld, AActor*& OutThing, AActor* To) const;
	EProbeTo ProbeTo = EProbeTo::Nowhere;
	void TickProbe(float Dt);
	void ProbeLooks();
};
