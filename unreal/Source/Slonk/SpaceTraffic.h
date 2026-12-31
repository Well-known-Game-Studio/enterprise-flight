// Slonk - populates the system with stations and patrolling ships at game start.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SpaceVessel.h"
#include "SpaceTraffic.generated.h"

class ASpaceVessel;
class APlanetBody;

UCLASS()
class SLONK_API ASpaceTraffic : public AActor
{
	GENERATED_BODY()

public:
	ASpaceTraffic();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** A station and its patrol ships at each of these planets (moons skipped), from its own seed: used by the
	 *  star-system generator for systems made after the level's own planets were populated. */
	void PopulatePlanets(const TArray<TObjectPtr<APlanetBody>>& Planets, int32 SeedValue);
	/** The home system's deep-space stations (K-7, Regula, Epsilon IX, Vanguard): out on their own beyond
	 *  MinDeepSpaceAu, beside a nebula where one lies that far out. Called once the nebulae exist. */
	void SpawnDeepSpaceStations();
	/** Mission encounter at rest. Alien contacts and civilian transports have dedicated hulls. */
	ASpaceVessel* SpawnNamedShip(const FString& Name, const FVector& Loc, bool bCivilian, bool bAlien = false, FName Group = NAME_None);
	/** A station of this style at Loc with Ships patrol hulls about it (the frontier's outposts and starbases). */
	class ASpaceStation* SpawnStation(const FString& Name, EStationStyle Style, const FVector& Loc, int32 Ships, int32 SeedValue, TOptional<int32> YardSeed = {});
	/** Patrol hulls about a place (a starbase commissioned after its station was spawned). */
	void SpawnPatrols(const FVector& Loc, double SizeCm, int32 Ships, int32 SeedValue);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traffic") int32 Seed = 11;
	/** One station orbits each non-moon planet at this many radii. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traffic") float StationOrbitRadii = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traffic") int32 ShipsPerStation = 2;
	/** Deep-space stations keep at least this far from their star. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traffic") float MinDeepSpaceAu = 7.f;
	/** Ships spawned around the player's start so there is traffic to look at straight away. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traffic") int32 ShipsNearStart = 3;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traffic") float StartSpreadCm = 4.0e6f;
	/** Distance (cm) from the player start to a Borg cube; 0, the rule, spawns none: the Borg are met seldom, and not by habit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traffic") float BorgDistanceCm = 0.f;
	class ABorgCube* SpawnBorg(const FVector& Loc, FRandomStream& Rng);
	/** One ship of a class at a place, lying there under a name of her own. */
	class AProceduralStarship* SpawnShip(EStarshipClass Class, const FVector& Loc, FRandomStream& Rng, const struct FShipMemory* As = nullptr);
	/** A ship of another people comes out of warp somewhere about us, for a while (Visitors.h): one that has met us before, one of a
	 *  class asked for, or whoever would come by here. */
	class AProceduralStarship* CallVisitor(const class AStarshipPawn& Us, FRandomStream& Rng, const FShipMemory* Back = nullptr, TOptional<EStarshipClass> Class = {});
	/** Whether they come of themselves. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traffic") bool bVisitors = true;
	int32 NumVisitors() const { return Visits.Num(); }
	/** A ship that has done what she came for goes on her way like any that came by, after so long. */
	void SeeOff(class AProceduralStarship& Ship, float StaysFor);
	void TickVisitors(float Dt);
	/** There is something else out here for her to look at: a ship that is there for the sake of a mission, a derelict, a rock on its way down. */
	bool IsElsewhere(const class AStarshipPawn& Us) const;
	/** A mission keeps the ship busy with something that nobody else is to break in upon. */
	static bool HasHandsFull(const class AStarshipPawn& Us);
	/** A ship of Starfleet's goes by it ("Hood"), whether she is anywhere about or not. */
	static bool IsShipName(const FString& Name);
	/** Seconds since anybody last lay in wait for us, by a ship that calls or not. */
	float SinceAmbush() const { return SinceSnare; }

	UPROPERTY(BlueprintReadOnly, Category = "Traffic") TArray<TObjectPtr<ASpaceVessel>> Spawned;

private:
	void Populate();
	void PopulateWith(const TArray<APlanetBody*>& Planets, FRandomStream& Rng, bool bNameStationsByPlanet);
	/** A station of the style StyleName at Loc with its patrol ships. */
	class ASpaceStation* SpawnStationAt(const FString& Name, const FString& StyleName, const FVector& Loc, FRandomStream& Rng);
	void SpawnPatrolShip(FRandomStream& Rng, const FVector& Loc, const FVector& Home, double Patrol, const ASpaceStation* Orbital = nullptr, int32 Index = 0);
	bool bDeepSpaceSpawned = false;
	int32 ShipIndex = 0;
	/** The next name from the table that no spawned ship carries (the fleet keys its records by name). */
	FString NextShipName();
	/** A name from the far end of the table, for a ship called up by hand: the names of those to come stay as they were. */
	FString SpareShipName() const;
	/** Names drawn for ships that go by another (a native people's patrols): as good as taken. */
	TArray<FString> PassedNames;
	int32 StationIndex = 0;
	/** Ships and the Borg cube near the player's start; re-queues itself until the player pawn exists. */
	void SpawnStartShips();
	struct FVisit { TWeakObjectPtr<AProceduralStarship> Ship; float StaysFor = 0.f; bool bBusy = false, bGoing = false; };
	TArray<FVisit> Visits;
	float VisitTimer = 150.f;
	/** Seconds since anybody lay in wait for us: it is not to be a habit. */
	float SinceSnare = 600.f;
	FString VisitSystem;
	/** (No two sessions alike, and apart from the stream that lays out the stations and the patrols.) */
	FRandomStream VisitRng;
	bool bPopulated = false;
	bool bStartShips = false;
	float StartTimer = 0.5f;
};
