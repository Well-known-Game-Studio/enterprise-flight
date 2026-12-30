#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "StarSystem.generated.h"

class AStarBody;
class APlanetBody;
struct FStarActivity;

/** Spectral class of a system's star: sets its size, colour and brightness. */
UENUM(BlueprintType)
enum class EStarClass : uint8
{
	M UMETA(DisplayName = "M (red dwarf)"),
	K UMETA(DisplayName = "K (orange)"),
	G UMETA(DisplayName = "G (yellow)"),
	F UMETA(DisplayName = "F (yellow-white)"),
	A UMETA(DisplayName = "A (white)"),
	WhiteDwarf UMETA(DisplayName = "White dwarf"),
	None UMETA(DisplayName = "None")
};

/** What else a star is, beyond its class: young and still in its birth disk, a dying star's shed shells, a close
 *  pair trading gas. Drawn from the system's seed on a stream of its own (StellarKindFor), so a catalogue made before
 *  there were kinds keeps every star where it was. */
UENUM(BlueprintType)
enum class EStellarKind : uint8
{
	Ordinary,
	/** A young sun-like star (T Tauri): an orange or red star still in its protoplanetary disk, jets from its poles. */
	YoungTTauri,
	/** A young hot star (Herbig Ae/Be): white or yellow-white, its disk the larger and brighter. */
	YoungHerbig,
	/** A white dwarf in the planetary nebula it shed as a dying giant, a glowing shell about its system. */
	PlanetaryNebula,
	/** A close pair: an orange or yellow star filling its Roche lobe, drawn into a teardrop, its gas streaming from
	 *  the inner Lagrange point onto a white dwarf's accretion disk; the two go round in hours, the worlds round both. */
	ClosePair,
	/** A black hole of a few suns' mass, what a great star left: a shadow ringed with bent light in a hot
	 *  accretion disk, the stars behind it drawn round it. Its worlds dark and cold. */
	BlackHole,
};

/** Where a neighbouring system sits: a real-sky bearing (right ascension, declination) and distance in light-years. */
USTRUCT(BlueprintType)
struct FStarSystemSpec
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "System") FString Name;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "System") float RightAscensionHours = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "System") float DeclinationDeg = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "System") float DistanceLy = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "System") EStarClass StarClass = EStarClass::G;
	/** A companion star (None for a single star) this many AU from the primary. The primary's planets stay
	 *  inside a third of the separation, where orbits are stable; the companion gets a few worlds of its own. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "System") EStarClass CompanionClass = EStarClass::None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "System") float CompanionSeparationAU = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "System") int32 Seed = 1;
	/** Only the star (and companion) now; the worlds come with Reveal() (the catalogue's uncharted stars). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "System") bool bStarOnly = false;
	/** Starfleet is here: a station with its ships at each world. False for space nobody has reached. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "System") bool bPopulate = true;
	/** What else its star is, when the spec says (the catalogue's remarkable stars); Ordinary leaves it to the
	 *  seed (StellarKindFor). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "System") EStellarKind Kind = EStellarKind::Ordinary;
};

/**
 * One star system: an anchor every body of the system hangs from, and the generator that fills it.
 *
 * Bodies are attached to the anchor so the floating origin moves one transform per system and the bodies keep
 * their exact relative positions: at light-year distances a double has a few metres of resolution, and moving
 * each body on its own would let them drift apart by metres over a long warp leg. The anchor has no primitive
 * of its own, so it never trips the GPU precision ensure however far away it sits; the bodies are far bodies
 * and hide themselves beyond the render horizon.
 */
UCLASS()
class SLONK_API AStarSystem : public AActor
{
	GENERATED_BODY()

public:
	AStarSystem();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "System") FString SystemName;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "System") int32 Seed = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "System") EStarClass StarClass = EStarClass::G;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "System") TObjectPtr<AStarBody> Star;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "System") TObjectPtr<AStarBody> Companion;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "System") TArray<TObjectPtr<APlanetBody>> Planets;
	/** Everything within this radius of the star belongs to the system (cm). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "System") double RadiusCm = 6.0e15;
	/** The spec it was generated from (Reveal fills the rest from it). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "System") FStarSystemSpec Spec;
	/** Starfleet has been here: missions and the fleet may name its places. The catalogue's stars start false. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "System") bool bCharted = true;
	/** The worlds exist (a star-only system until Reveal). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "System") bool bRevealed = false;

	static constexpr double LightYearCm = 9.4607e17;
	static constexpr double AuCm = 1.495978707e13;

	/** The anchor for the hand-made home system: at the origin, adopting every body already in the level. */
	static AStarSystem* CreateHome(UWorld* World, const FString& Name);
	/** The level's own worlds in an order of theirs: those it leaves to be named, then those it names, each by its object's
	 *  name. A cooked level hands its actors out in another order than the editor's does, and what is laid about the worlds
	 *  is seeded by their place in the list: a ringed giant's nebula, and which starbase stands off which world. */
	static void OrderLevelWorlds(TArray<TObjectPtr<APlanetBody>>& Worlds);
	/** A new system generated from its spec, at the spec's bearing and distance from the home star. */
	static AStarSystem* Generate(UWorld* World, const FStarSystemSpec& Spec, const FVector& HomeStarLocation);
	/** Direction (unit vector) of a sky bearing: X toward the vernal equinox, Z to the north celestial pole. */
	static FVector DirectionFromSky(float RightAscensionHours, float DeclinationDeg);

	/** The worlds, the belt and (when the spec says Starfleet is here) the stations, from the seed; once. */
	void Reveal();
	/** A new name for the system: the star, the companion and the worlds that carry the old name follow. */
	void RenameSystem(const FString& NewName);
	/** Attach a body to this anchor, keeping its world transform. */
	void Adopt(AActor* Body);
	/** Attach every unattached far body within RadiusCm of the star (moons, nebulae, ships spawned later). */
	int32 AdoptLoose();
	/** The system whose star is nearest to a location, or null. */
	static AStarSystem* Nearest(UWorld* World, const FVector& Location);
	/** Where a place is, in light-years from home (Sol). */
	static FVector LyFromHome(const UWorld* World, const FVector& Location);
	/** Where a named place is: a system (its star), a world, a station or a ship by display name. */
	static bool FindNamedLocation(UWorld* World, const FString& Name, FVector& OutLocation);
	FVector GetStarLocation() const;
	double DistanceFrom(const FVector& Location) const { return FVector::Dist(GetStarLocation(), Location); }

	/** sqrt of a class's luminosity relative to the Sun: orbit radii scale by it so the temperate band stays put. */
	static double LuminosityScale(EStarClass Class);
	/** What else the star of a spec is (see EStellarKind): the spec's own Kind, or else one young star in twelve
	 *  among the cool and the hot. */
	static EStellarKind StellarKindFor(const FStarSystemSpec& Spec);
	/** The activity of the primary star or the companion (Aurora.h): its wind, cycle and flares, from its class, its kind
	 *  and the system's seed. What its worlds' auroras answer to, and what the scanner reads off it. */
	FStarActivity StarActivityOf(bool bPrimary) const;

	/** Roman numeral for a planet or moon's place (0-based), "I".."XII". */
	static const TCHAR* Numeral(int32 Index);
	/** A proper name for a world, Trek-flavoured syllables from the stream; never one already in Used. */
	static FString GenerateWorldName(FRandomStream& Rng, TSet<FString>& Used);
	/** "<Primary> <numeral>" with the first numeral no moon of that primary carries yet. */
	static FString MoonDesignation(UWorld* World, const APlanetBody* Primary);
	/** The planet a moon orbits: the nearest non-moon world within 400 of its radii, else null. */
	static APlanetBody* PrimaryOf(UWorld* World, const APlanetBody* Moon);
	/** Give every unnamed world of this system a name: planets a generated one in orbit order, moons their primary's designation. */
	void NameUnnamedWorlds();

	/** A star's size, colour and brightness for its class (one draw for its size from the stream). */
	static void ApplyStarClass(AStarBody* S, EStarClass Class, FRandomStream& Rng);

private:
	/** Planets on geometric orbits out from `StartAu` about `Centre`, named "<Prefix> I, II, ..." until MaxAu. */
	void SpawnPlanets(UWorld* World, FRandomStream& Rng, const FVector& Centre, const FString& Prefix, EStarClass Class, int32 Count, double MaxAu, const FVector& SeedShift, TArray<APlanetBody*>& Out);
	UPROPERTY() TObjectPtr<USceneComponent> Anchor;
	/** The stream's state after the stars, so a revealed system is the one Generate would have made at once. */
	int32 RevealSeed = 0;
	/** The star's location when the system was generated, before the floating origin moved anything: the worlds'
	 *  seed coordinates (terrain, rings, lights) are measured from it, so a system revealed later or in another
	 *  session is the same system. */
	FVector SeedOrigin = FVector::ZeroVector;
};
