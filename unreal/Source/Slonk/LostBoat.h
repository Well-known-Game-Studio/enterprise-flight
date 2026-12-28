// Slonk - one of the ship's own boats, come back from a loss that has not happened yet. The rules of the mission of that
// kind (Missions.h, EMissionKind::LostBoat): five standing orders for an hour that is coming, two ways each; the losses
// that wait in it, each of two orders together; and the boat's recorder, which says how the ship is lost by the orders
// as they stand. And what is seen of it: the seam it came through, that keeps its distance from the ship and opens at its
// hour, and the boat. Design in docs/missions-design.md §9.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LostBoat.generated.h"

class AStarshipPawn;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/** The standing orders. Each is one way (as she would stand if nobody said anything) or the other. */
enum class EBoatOrder : uint8 { Station = 0, Core, Shields, Bow, Boat, Count };

/** One loss: two orders, each standing a particular way, that together lose the ship. */
struct FBoatLoss
{
	uint8 A = 0, B = 1;             // (EBoatOrder, A before B)
	bool bA = false, bB = false;    // (the way each stands: false as she would be, true the other)
	bool Hits(int32 Orders) const { return (((Orders >> A) & 1) != 0) == bA && (((Orders >> B) & 1) != 0) == bB; }
	bool Of(EBoatOrder O) const { return A == (uint8)O || B == (uint8)O; }
	bool operator==(const FBoatLoss& O) const { return A == O.A && B == O.B && bA == O.bA && bB == O.bB; }
};

/** The hour as it will be: its losses in the order they would come, and the minute of each. */
struct FBoatHour
{
	TArray<FBoatLoss> Losses;
	TArray<int32> Minutes;
};

/** How a mission of the kind stands. */
struct FBoatState
{
	int32 Orders = 0;      // the standing orders (bits by EBoatOrder, set for the other way)
	int32 Known = 0;       // the losses found out (bits by index)
	int32 Pages = 0;       // pages read past the first
	int32 Clean = 0;       // the orders a page was read of with no loss in it, and one more (0: none has been)
	int32 Officer = -1;    // whose older self came in the boat (the roster's id)
	int32 Years = 0;       // and how much the older
	int32 Aboard = 0;      // people aboard the freighter astern
};

/** The rules, with nothing of the world or the ship in them. Orders are a mask, bit EBoatOrder set for the other way. */
namespace SlonkBoat
{
	constexpr int32 OrderCount = (int32)EBoatOrder::Count, Plans = 1 << OrderCount;
	/** Hours of work before it; pages the old one can bear, past the first; minutes the seam stands open. */
	constexpr double HoursBefore = 5.0;
	constexpr int32 PagesBorne = 2, OpenMinutes = 11;
	/** How many losses a question that is carried finds at most. */
	constexpr int32 FindsPerAsk = 2;

	/** The hour of this secret. Two of the thirty-two ways to meet it bring her through; three times in four one of the
	 *  two keeps the boat in the bay, and the fourth time neither does. As she would stand she is lost. */
	SLONK_API FBoatHour Hour(int32 Secret);
	/** The first thing that goes wrong by these orders (an index into the losses), or -1: she comes through. */
	SLONK_API int32 FirstLoss(const FBoatHour& H, int32 Orders);
	/** One of the losses known already is in these orders (Known: bits by index), so that they need not be read. */
	SLONK_API bool KnownLost(const FBoatHour& H, int32 Orders, int32 Known);
	/** The losses a question about one order finds: the next of those not known that turn on it, FindsPerAsk at most (bits by
	 *  index). bOutLast: there are no more that do. */
	SLONK_API int32 Find(const FBoatHour& H, EBoatOrder O, int32 Known, bool& bOutLast);
	/** The state kept in a mission's gauges, and taken from them. */
	SLONK_API void Keep(const FBoatState& S, TArray<int32>& Gauges);
	SLONK_API FBoatState Taken(const TArray<int32>& Gauges);
	inline bool Set(int32 Orders, EBoatOrder O) { return ((Orders >> (int32)O) & 1) != 0; }
	/** "Minute 7, the core lit and her bow to it." and what the recorder has of it. */
	SLONK_API FString LossLine(const FBoatHour& H, int32 Index);
	/** "the core lit", "the boat away": an order as it stands, said shortly. */
	SLONK_API const TCHAR* StandsText(EBoatOrder O, bool bOther);
	/** What the recorder has of it. */
	SLONK_API const TCHAR* LossText(const FBoatLoss& L);
	/** The hour asked for at the console (slonk.Boat.Hour), its ways through put in the log; -1 when none is. */
	int32 DevHour();
}

/** The seam a lost boat came through, off the bow: it goes where the ship goes, nearer if she is ordered close in, opens at
 *  the hour with a wave out of it that passes over her, and closes. And the boat, where it is to be seen. */
UCLASS()
class SLONK_API ALostBoat : public AActor
{
	GENERATED_BODY()
public:
	ALostBoat();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** Off her bow; or off her stern, if she has been ordered to lie so already (a game loaded again). */
	static ALostBoat* Spawn(UWorld* World, AStarshipPawn* Ship, int32 MissionId, int32 Secret, int32 Orders);
	static ALostBoat* FindByMission(UWorld* World, int32 MissionId);

	/** Where the orders have her lie, and whether the boat is out. */
	void SetOrders(int32 Orders);
	/** It opens now. The boat runs for it, if it is to; and a blow is the ship's when the wave gets to her. */
	void Hour(bool bBoatGoes, float Blow);
	/** Left where it is. */
	void LeaveIt();
	/** Its hour has come, or it has been left: nothing more is asked of it. */
	bool IsOver() const { return HourAge >= 0.f || LeftAge >= 0.f; }
	/** Which way it lies from the ship. */
	const FVector& GetBearing() const { return Bearing; }

	int32 MissionId = -1;
	static constexpr double FarCm = 4.0e6;            // forty kilometres
	static constexpr double NearCm = 1.3e6;           // thirteen, close in
	static constexpr double TallCm = 1.4e6;           // its length
	static constexpr double WideCm = 7.0e5;           // the plane it is drawn on
	static constexpr double LostSightCm = 1.0e10;     // a hundred thousand kilometres astern of her there is nothing to draw

private:
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Seam;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Wave;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Boat;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Lamp;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> SeamMat;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> WaveMat;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> LampMat;
	TWeakObjectPtr<AStarshipPawn> Ship;
	/** Which way it lies from the ship, fixed in the world from the start; and how it stands up. */
	FVector Bearing = FVector::ForwardVector, Upright = FVector::UpVector;
	double Range = FarCm;
	/** The eye from the ship, as both stood when the last frame was drawn: the camera moves after this ticks, and she before. */
	FVector EyeOff = FVector::ZeroVector, ShipWas = FVector::ZeroVector;
	bool bShipSeen = false;
	float Age = 0.f, HourAge = -1.f, LeftAge = -1.f, Blow = 0.f;
	bool bNear = false, bBoatOut = false, bBoatGoes = false, bStruck = false;
	int32 Seed = 0;
};
