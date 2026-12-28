// Slonk - the assize: a court of the old road's, still riding its circuit, that stops the ship and hears her on her own
// record. The rules of the mission of that kind (Missions.h, EMissionKind::Assize): three seats, each of which hears one
// measure of five and no other; deeds out of the ship's own log, each good or bad by each of the five; and the lamps the
// seats show when one is put. And what is seen of it: three stones off the bow, a lamp at the head of each. Design in
// docs/missions-design.md §10.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Assize.generated.h"

class AStarshipPawn;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
struct FMission;

/** What a deed can be weighed by. */
enum class EMeasure : uint8 { Meant = 0, Came, Paid, Rule, Asked, Count };

/** One deed of the ship's, called before the court. */
struct FAssizeDeed
{
	int32 Mission = -1;    // whose it was (FMission::Id)
	int32 Facts = 0;       // the measures it is good by (bits by EMeasure)
	int32 Lamps = -1;      // the seats that showed white for it (bits, from the left); -1: not heard yet
};

/** How a mission of the kind stands. */
struct FAssizeState
{
	bool bRests = false;   // she rests her case on the next that is put
	int32 Read = -1;       // the seat whose measure Science has off its stone (-1: none)
	int32 Lit = -1;        // the lamps as they were left by the last deed heard (-1: none has been)
	TArray<FAssizeDeed> Deeds;
};

/** The rules, with nothing of the world or the ship in them. */
namespace SlonkAssize
{
	constexpr int32 Measures = (int32)EMeasure::Count, SeatCount = 3, Called = 6;
	constexpr int32 Sittings = 4;
	/** The court's own deed, that can be put to it: it shut the road, on those who were on it. Well meant, by its orders,
	 *  and asked of it; no good came of it, and others paid. */
	constexpr int32 OwnFacts = (1 << (int32)EMeasure::Meant) | (1 << (int32)EMeasure::Rule) | (1 << (int32)EMeasure::Asked);

	/** What each seat hears, from the left: three different measures of the five, by the mission's secret. */
	SLONK_API void Seats(int32 Secret, EMeasure (&Out)[SeatCount]);
	/** The seats that show white for a deed with these facts (bits, from the left). */
	SLONK_API int32 Lamps(int32 Secret, int32 Facts);
	inline int32 White(int32 Lamps) { return FMath::CountBits((uint64)(uint32)Lamps); }
	/** What a closed mission is by each measure, out of what is written in it. (One she went away from, whose end is not yet
	 *  known, is not for judging: Call passes it over.) */
	SLONK_API int32 FactsOf(const FMission& M);
	/** The deeds the court calls out of a record: six of those that are good by some of the measures and bad by others (one,
	 *  two or three of the five) and were not heard at an assize before, chosen so that as many of the measures as can be are
	 *  told apart by them, the latest first; none if they would not tell four apart. */
	SLONK_API TArray<FAssizeDeed> Call(const TArray<FMission>& Record);
	/** The state kept in a mission's gauges, and taken from them. */
	SLONK_API void Keep(const FAssizeState& S, TArray<int32>& Gauges);
	SLONK_API FAssizeState Taken(const TArray<int32>& Gauges);
	/** "well meant", "asked of her": what can be said for a deed by one measure. */
	SLONK_API const TCHAR* FactText(EMeasure M);
	/** "what was meant", "who paid": the measure itself. */
	SLONK_API const TCHAR* MeasureText(EMeasure M);
	/** All that can be said for it: "well meant, asked of her". */
	SLONK_API FString FactsText(int32 Facts);
	/** "the left white, the middle out, the right white". */
	SLONK_API FString LampsText(int32 Lamps);
	/** What the judgment is when so many of the lamps show white (0..3). */
	SLONK_API const TCHAR* PriceText(int32 White);
	/** A measure in as few words as will head a column ("Well meant"). */
	SLONK_API const TCHAR* MeasureHead(EMeasure M);
	/** The bench asked for at the console (slonk.Court.Bench), what it hears put in the log; -1 when none is. */
	int32 DevBench();
}

/** The court as it is seen: three stones five kilometres high, off the bow and going where the ship goes, with a lamp at the
 *  head of each: white for the last deed, and its light down the signs cut in the stone; or out. (Assize.ush draws them,
 *  each in a box a little larger than itself.) */
UCLASS()
class SLONK_API AAssizeBench : public AActor
{
	GENERATED_BODY()
public:
	AAssizeBench();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	static AAssizeBench* Spawn(UWorld* World, AStarshipPawn* Ship, int32 MissionId);
	static AAssizeBench* FindByMission(UWorld* World, int32 MissionId);

	/** The lamps as they are now (bits from the left; -1: none has been lit yet). */
	void Show(int32 Lamps) { Want = Lamps; }
	/** The court has risen: the lamps stand a few seconds as they are, and the stones go; or (it has found against itself)
	 *  they fall; or (one of the crew sits on it now) the middle lamp goes out first, and is lit again another white. */
	void Rise(bool bFalls, bool bSeats = false);

	int32 MissionId = -1;
	static constexpr double OffCm = 3.0e6;            // thirty kilometres off
	static constexpr double ApartCm = 5.2e5;
	static constexpr double TallCm = 5.0e5;
	static constexpr double WideCm = 1.3e5;
	static constexpr double ThickCm = 3.6e4;
	static constexpr float StandsSeconds = 4.5f;      // the lamps, after the judgment
	static constexpr double LostSightCm = 1.0e10;     // a hundred thousand kilometres from her there is nothing to draw

private:
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Stones;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> StoneMats;
	TWeakObjectPtr<AStarshipPawn> Ship;
	FVector Bearing = FVector::ForwardVector, Upright = FVector::UpVector;
	int32 Want = -1;
	float Lit[SlonkAssize::SeatCount] = { 0.12f, 0.12f, 0.12f };
	float Age = 0.f, RisenAge = -1.f;
	bool bFalling = false, bSeated = false;
};
