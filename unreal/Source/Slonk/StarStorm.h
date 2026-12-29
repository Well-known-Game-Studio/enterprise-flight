// Slonk - a storm from a star, on its way to a world with people on it (SpaceWeather.h). The rules of the mission of that kind
// (Missions.h, EMissionKind::StarStorm): which part of the storm bites, which goes by what way its field runs and what way the
// world's own does; what it would do to them, which goes by how they live; and what the ship has done about it. Design in
// docs/missions-design.md.

#pragma once

#include "CoreMinimal.h"

struct FCivilization;

/** How the people it is coming to live, as far as a storm is concerned. */
enum class EStormFolk : uint8 { Fires = 0, Wires, Grid, Fleet, Settlers, Count };

/** Which way the field runs in a part of the storm: toward the world's north, across, or toward its south. */
enum class EStormWay : uint8 { North = 0, Across, South };

/** What became of them. */
enum class EStormHarm : uint8 { None = 0, Slight, Hard, Ruin };

/** How things stand: what is so (who they are, how the storm and the world lie, how hard it is), and what the ship has done. */
struct FStormCase
{
	EStormFolk Folk = EStormFolk::Grid;
	int32 Secret = 0;
	float Strength = 0.7f;
	/** The part turned about by the ship, -1 for none. */
	int32 Turned = -1;
	bool bDark = false;		// their lights put out before it comes
	bool bWarned = false;	// they have been told
	bool bStands = false;	// the ship in its way
	bool bSeen = false;		// somebody down there saw something they should not have
	bool bKnown = false;	// a people that has not left its world, but has met us already
	/** How long it takes to go by, hours, and how fast it goes. */
	int32 LastsHours = 24;
	int32 SpeedKmS = 1500;
	bool operator==(const FStormCase& O) const
	{
		return Folk == O.Folk && Secret == O.Secret && FMath::IsNearlyEqual(Strength, O.Strength, 0.001f) && Turned == O.Turned && bDark == O.bDark && bWarned == O.bWarned && bStands == O.bStands && bSeen == O.bSeen && bKnown == O.bKnown && LastsHours == O.LastsHours && SpeedKmS == O.SpeedKmS;
	}
};

/** The rules, with nothing of the world or the ship in them. */
namespace SlonkStarStorm
{
	/** The storm's parts: its front, its heart and its tail. */
	constexpr int32 Parts = 3;
	/** Hours the ship needs to have before it comes, for there to be anything to do about it; and the most there may be left when
	 *  it is brought to the captain. */
	constexpr double LeastHours = 8.0, MostHours = 15.0;
	/** The weakest there is a mission of. */
	constexpr float LeastStrength = 0.6f;
	/** How fast a storm of that strength comes that gets to a world so many km from its star in Hours, having left it an hour ago
	 *  or more: the stronger the faster, and to a world close in the slower. A world closer still is given fewer hours (Hours is
	 *  cut), and one the slowest there is would be on in under LeastHours has none: 0. */
	SLONK_API float SpeedFor(double Km, float Strength, double& Hours);

	SLONK_API EStormFolk FolkOf(const FCivilization& Who);
	/** Whether they are nobody the Federation may speak to: a people that has not left its own world. */
	SLONK_API bool IsApart(EStormFolk Folk);
	/** The same of a case: such a people, and one that has not met us already. */
	SLONK_API bool IsApart(const FStormCase& C);
	/** The way the field runs in a part of the storm as it left the star; and as it is, what the ship has turned turned. */
	SLONK_API EStormWay WayAtFirst(int32 Secret, int32 Part);
	SLONK_API EStormWay WayNow(const FStormCase& C, int32 Part);
	/** The way the world's own lines run over its equator (North, as the Earth's, or South). */
	SLONK_API EStormWay WorldWay(int32 Secret);
	/** The part that runs against the world's lines, as the storm left its star (-1: no part of it does, and it will go by);
	 *  and whether any part does as it is. */
	SLONK_API int32 PartAgainst(int32 Secret);
	SLONK_API bool Bites(const FStormCase& C);
	/** What it does to them, 0 (nothing) .. 1, and in a word. */
	SLONK_API float HarmOf(const FStormCase& C);
	SLONK_API EStormHarm Harm(const FStormCase& C);
	/** Whether it would have hurt them, had nobody done anything. */
	SLONK_API bool IsNeeded(const FStormCase& C);
	/** Starfleet's regard for how it was met. bKnew: it was read, and so was the world, before anything was decided. */
	SLONK_API int32 Regard(const FStormCase& C, bool bKnew);
	/** The way the captain took, for the record: Called (left alone, and rightly known to be harmless), Luck (the same, not known),
	 *  Turned, Dark, Stood, Warned, Let (left to it). */
	SLONK_API FName WayTaken(const FStormCase& C, bool bKnew);

	SLONK_API const TCHAR* PartName(int32 Part);			// "front", "heart", "tail"
	SLONK_API const TCHAR* WayName(EStormWay Way);			// "north", "south", "crosswise"
	SLONK_API FString ReadText(const FStormCase& C);		// what a probe makes of it as it is
	/** "a strong one"; "a great one", from where to stand in its way is not enough for a colony; and "as great a one as there is any
	 *  record of", from where to tell them is not enough for a grid. */
	SLONK_API const TCHAR* StrengthName(float Strength);
	SLONK_API const TCHAR* MapText(int32 Secret);			// what the map of the world's field shows
	SLONK_API const TCHAR* LivesText(EStormFolk Folk);		// what is heard of how they live
	/** How it went; bThere: with the ship at the world to see it. */
	SLONK_API FString EndText(const FStormCase& C, const FString& World, bool bThere = true);
	/** The share of their lights that burn, so many hours after it came (under 0: before): put out from orbit from then till the
	 *  night after it has come, by themselves who were told for the night it comes, or by the storm for a day or three. */
	SLONK_API float LightsLeft(const FStormCase& C, double HoursSince);
	/** What is left of a storm on the world's field: all of it where some part of it bites, a third where none does. */
	SLONK_API float StrengthThere(const FStormCase& C);
	/** The case asked for with slonk.Storm.Case (folk * 8 + secret), -1 for none. */
	SLONK_API int32 DevCase();

	/** The state kept in a mission's own numbers (FMission::Gauges), and taken out of them. */
	SLONK_API void Keep(const FStormCase& C, TArray<int32>& Out);
	SLONK_API FStormCase Taken(const TArray<int32>& In);
}
