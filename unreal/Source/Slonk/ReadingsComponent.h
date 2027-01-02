// Slonk - the readings of the Enterprise's sensors: has the things of Readings.h come to light as she goes about a system, puts each where
// it is, says what the science officer says of it, and has done with it what the captain orders. And what became of each, kept from one
// visit to the next.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/SaveGame.h"
#include "ShipSystemsComponent.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Readings.h"
#include "ReadingsComponent.generated.h"

class APlanetBody;
class AStarshipPawn;
class AStarSystem;
struct FScanRecord;

/** Where something is of which there is nothing to be seen from here: a place on the ground, or an echo. */
UCLASS()
class SLONK_API AReadingMark : public AActor
{
	GENERATED_BODY()
public:
	AReadingMark();
};

/** What we know of one of them. */
USTRUCT()
struct FReadingRecord
{
	GENERATED_BODY()
	UPROPERTY() uint8 State = 0;
	UPROPERTY() uint8 End = 0;
	/** What it was listed as before it was made out, and what it has been named. */
	UPROPERTY() int32 Number = 0;
	UPROPERTY() FString Name;
	/** Which way from the middle of its world it was found; of a thing on the ground, as the world itself has it. */
	UPROPERTY() FVector Dir = FVector::ZeroVector;
	UPROPERTY() double Stardate = 0.0;
	/** Its people have been told that we were at it; and we have said that it is to be let be. */
	UPROPERTY() bool bKnew = false;
	UPROPERTY() bool bLet = false;
};

UCLASS()
class SLONK_API USlonkReadingsSaveGame : public USaveGame
{
	GENERATED_BODY()
public:
	UPROPERTY() TMap<FString, FReadingRecord> Known;
	UPROPERTY() int32 Count = 0;
};

UCLASS()
class SLONK_API UReadingsSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	static UReadingsSubsystem* Get(const UObject* Context);
	/** Tests: what Get gives in a world with no game about it. */
	static TWeakObjectPtr<UReadingsSubsystem> StandIn;
	void InitForTest(double InStardate) { bNoDisk = true; TestStardate = InStardate; Known.Reset(); Count = 0; }
	void SetStardateForTest(double InStardate) { TestStardate = InStardate; }

	double Stardate() const;
	const FReadingRecord* Find(const FString& Key) const { return Known.Find(Key); }
	void Note(const FString& Key, const FReadingRecord& R);
	/** The number of the next to be listed. */
	int32 Next() { return ++Count; }
	int32 Num() const { return Known.Num(); }
	void Reset();

private:
	void Save();
	UPROPERTY() TMap<FString, FReadingRecord> Known;
	int32 Count = 0;
	bool bNoDisk = false;
	double TestStardate = 0.0;
	static const TCHAR* SlotName;
};

UCLASS(ClassGroup = (Slonk))
class SLONK_API UReadingsComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	/** What can be done about one. */
	enum class EWork : uint8 { None, Search, Take, Read, Tell, Name, Leave };

	struct FHeld
	{
		SlonkReadings::FThing T;
		SlonkReadings::EState State = SlonkReadings::EState::Unseen;
		SlonkReadings::EEnd End = SlonkReadings::EEnd::None;
		TWeakObjectPtr<APlanetBody> World;
		TWeakObjectPtr<AActor> It;
		int32 Number = 0;
		FString Name;
		FVector Dir = FVector::ForwardVector;
		/** Its people have been told that we were at it; and how long it has been about what it does when it is found out (s), below nought when it is not. */
		bool bKnew = false;
		float ActFor = -1.f;
		/** The captain would have it let be: it is there still, and off the list till somebody looks for it again. */
		bool bLet = false;
		/** It is on the chart: seen, and not done with in a way that leaves nothing there. */
		bool IsListed() const;
	};

	UReadingsComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	void Run(float Dt);

	/** The Enterprise's, from wherever the captain is. */
	static UReadingsComponent* Of(const UObject* Context);
	const TArray<FHeld>& GetAll() const { return All; }
	const FHeld* Find(const AActor* A) const;
	/** The one of the Enterprise's readings that this is, if it is one. */
	static const FHeld* FindIn(const UObject* Context, const AActor* A) { const UReadingsComponent* R = A ? Of(Context) : nullptr; return R ? R->Find(A) : nullptr; }
	/** Nobody knows yet what this is: it is one of them, and a number. */
	static bool IsUnknown(const UObject* Context, const AActor* A) { const FHeld* H = FindIn(Context, A); return H && H->State < SlonkReadings::EState::MadeOut; }
	/** The one that the bridge has been speaking of in the last minute or so: what anybody means by "it". */
	AActor* OnMind() const;
	void Speak(AActor* Of) { Spoken = Of; SpokenFor = 0.f; }
	/** What is meant by a word for one of them ("probe", "wreck", "reading"): the nearest. */
	AActor* ByWord(const FString& Word) const;
	/** What else they go by, once we know what they are: a dead ship by her own name, and each by the number that it had. */
	TArray<FString> Names() const;
	/** Of which that is to be done, if nobody says of which: the nearest that it can be done with, or else the nearest that it would suit. */
	AActor* Likeliest(EWork What) const;
	bool HasAny() const { return All.ContainsByPredicate([](const FHeld& H) { return H.IsListed(); }); }
	/** What it is listed as: "Reading 3", and later what it is. */
	static FString LabelOf(const FHeld& H);
	/** What the bridge calls it in a sentence: "reading 3", "the wreck of the Merian". */
	static FString Called(const FHeld& H);
	/** How far round it a ship that is sent there keeps (cm). */
	static double SizeOf(const FHeld& H);

	/** A scan of it is complete: it is made out, and R is what there is to be put in the log. False when there was nothing there after all. */
	bool Scanned(AActor& It, bool bOpen, FScanRecord& R);
	/** Our own probe is beside it. */
	void Probed(AActor& It);

	/** What there is against it; nothing when it can be done. And have it done. */
	FString Why(EWork What, const AActor* Of) const;
	bool Begin(EWork What, AActor* Of);
	EWork Doing() const { return Work; }
	float WorkLeft() const { return WorkFor; }
	/** What is being worked at is let be. */
	void Stop();

	/** Dev: one of a kind is found near us at once. */
	bool Force(SlonkReadings::EKind Kind, int32 Seed);
	/** Tests, and a new beginning: everything goes, and is thought of again. */
	void Clear();
	/** Tests: these are what there is here, by this world. */
	/** The world that we go about has taken us round, by this much: what goes about it as well goes with us. */
	void TakenRound(const AActor& World, const FQuat& Turn);
	void MakeOutForTest(const AActor& It) { if (FHeld* H = FindHeld(&It)) { MakeOut(*H); } }
	void SetForTest(const TArray<SlonkReadings::FThing>& Things, APlanetBody* By, bool bRecall = false);

private:
	TArray<FHeld> All;
	TWeakObjectPtr<AStarSystem> Here;
	int32 HereSeed = 0;
	bool bLaid = false;
	float Look = 0.f, Near = 0.f, Since = 1.0e6f, SpokenFor = 0.f;
	TWeakObjectPtr<AActor> Spoken;
	EWork Work = EWork::None;
	float WorkFor = 0.f;
	TWeakObjectPtr<AActor> WorkOn;
	FDelegateHandle Round;

	AStarshipPawn* Us() const;
	FHeld* FindHeld(const AActor* A);
	void Say(const FString& Words, EReportGrade Grade = EReportGrade::Routine, EStation From = EStation::Science) const;
	void Lay();
	/** What we have on record of it; and all that we knew of when we left is where it was. */
	void Recall(FHeld& H);
	void PutBack();
	void Drop();
	/** Nobody has anything better to do. */
	bool IsCalm() const;
	float Wits() const;
	APlanetBody* WorldNear() const;
	FVector PlaceOf(const FHeld& H) const;
	bool FindGround(FHeld& H) const;
	/** It is put where it is, as a thing that can be pointed at. */
	AActor* Set(FHeld& H);
	void Take(FHeld& H);
	/** What it is called, to whoever asks the thing itself. */
	void Call(const FHeld& H) const;
	/** How far whichever of us is nearest to it is from the outside of it: the ship, or the shuttle if she is out (cm). */
	double NearestOf(const FHeld& H) const;
	bool Notice(FHeld& H, bool bAloud);
	void MakeOut(FHeld& H, bool bAloud = true);
	void Settle(FHeld& H, SlonkReadings::EEnd End, bool bStays);
	void Keep(const FHeld& H) const;
	void LeaveOff(const AActor* Of);
	void Searched();
	void Done();
	void Act(FHeld& H, float Dt);
	void Credit(const FHeld& H, const SlonkReadings::FOutcome& O);
	FString WorldOf(const FHeld& H) const;
	FString Elsewhere() const;
};
