// Slonk - the people of a world: who lives there, how far along they are, what they build and how it shines at
// night. One per inhabited world, rolled from its seed like its style; the settlements (PlanetCities.h) take their
// layout and building shapes from it, the building material its colours and lights, the terrain its night glow.
#pragma once

#include "CoreMinimal.h"

enum class EPlanetArchetype : uint8;

/** How far a people has come: what they build with and what lights their nights. */
enum class ETechAge : uint8
{
	Stone,			// hamlets of huts round their fires; firelight
	Iron,			// villages of stone, timber or adobe round a keep; hearths, torches and lamps
	Industrial,		// brick towns on a grid, works and chimneys; sodium light
	Modern,			// blocks, towers and suburbs; a landing pad in a city
	Starfaring,		// spires and domes; cool white light
	Count
};

/** How a people's ways run, in their towns and between them (the terrain material's WayStyle, PlanetCities' FWays):
 *  a street grid and straight paved roads; a village's dirt lanes and winding tracks; a hamlet's footpaths; a grown
 *  town's ring ways and spiral spokes round a plaza, and S-curved roads of pale stone that glow at night. */
enum class EWayStyle : uint8
{
	Grid = 0,
	Lanes = 1,
	Paths = 2,
	Grown = 3
};

/** How a people who build their cities (not grow them) mass them: as we do, or as no people of ours has. */
enum class EMassing : uint8
{
	Plain,			// walls up from the ground, a roof over them
	Stacked,		// discs and blocks piled one on another, the upper ones wider than what they stand on
	Hanging,		// rooms hung from masts and frames, the ground under them open
	Buried			// mounds, and wells of storeys sunk in the ground
};

/** The figure their streets are laid out in. */
enum class ETownFigure : uint8
{
	Square,			// blocks on a grid
	Hex,			// cells of a honeycomb
	Rings			// rings about the heart, and spokes
};

struct FCivilization
{
	/** Anyone at all. A world with nobody of its own can still be settled by the Federation (Colonists()). */
	bool bInhabited = false;
	/** The Federation's settlers, not a native people. */
	bool bColonists = false;
	/** A people who are gone, their cities burned to glass (SlonkCivs::Perish): nobody lives there (bInhabited is false), and what
	 *  they built stands as it was left, laid out as the rest of this says they laid it out. */
	bool bGlassed = false;
	/** How many years ago that was, by the decay of what is in the glass. */
	int32 GoneYears = 0;
	ETechAge Age = ETechAge::Modern;
	/** 0 built (masonry, concrete, glass, straight lines) .. 1 grown (living shells and pods, curves, no grid). */
	float Organic = 0.f;
	/** The share of their towns built into cliff faces where there are cliffs near: Mesa Verde's ledges for a stone-age
	 *  people, a facade of glass set into the rock for a starfaring one, pods grown on the face for a grown one. */
	float CliffAffinity = 0.f;
	/** The share of the settlement field's town points they live at. */
	float Density = 1.f;
	/** The driest ground (the sample's Wet) they settle; a desert people none at all. */
	float WetMin = 0.3f;
	/** The terrain's own night glow under their towns (its NightLightIntensity), seen from orbit: a city's electric
	 *  light, or the dim warm glow of a fire-lit people's hearths. */
	float GroundLights = 0.f;
	/** 1 paves and lights a street grid under their towns (the terrain material), 0 lays none. */
	float StreetGrid = 0.f;
	/** Their night lights. */
	FLinearColor LightColor = FLinearColor(1.f, 0.8f, 0.5f);
	/** Wall colours: each building takes one between the two. */
	FLinearColor ToneA = FLinearColor(0.52f, 0.48f, 0.44f);
	FLinearColor ToneB = FLinearColor(0.78f, 0.76f, 0.72f);
	/** The share of windows lit at night, and how bright. */
	float WindowLit = 0.55f;
	float WindowGlow = 12.f;
	/** What is alien in how they build (SlonkCivs::Alienate): how their cities are massed and laid out, and how big they are
	 *  themselves to us, which their doors, storeys and streets go by. A people of a world at strangeness 0 has none of it. */
	EMassing Massing = EMassing::Plain;
	ETownFigure Figure = ETownFigure::Square;
	float BodyScale = 1.f;
	/** What they call themselves: nobody learns it from orbit, but a first contact with them does. Empty for nobody and for
	 *  the Federation's settlers. */
	FString Species;

	bool IsOrganic() const { return Organic > 0.5f; }
	/** Whether what they built stands on their world: a living people's towns, or a gone one's ruins. */
	bool HasTowns() const { return bInhabited || bGlassed; }
	EWayStyle Ways() const { return IsOrganic() ? EWayStyle::Grown : Age == ETechAge::Stone ? EWayStyle::Paths : Age == ETechAge::Iron ? EWayStyle::Lanes : EWayStyle::Grid; }
	/** "stone-age", "iron-age", "industrial", "modern", "starfaring". */
	FString AgeName() const;
	/** A sentence for the science scanner: who they are and how they build. */
	FString Describe() const;
	/** What is strange in how their cities are built, as a phrase ("cities hung from great frames, ... laid out in hexagons"); empty
	 *  where they build as we do. */
	FString BuildsHow() const;
};

namespace SlonkCivs
{
	/** A world's own people, or nobody, from its kind and its seed's hash. bLitByStyle: an Earth-like world the style
	 *  already rolled lit keeps its lights (an industrial people or later); one rolled dark may still be home to a
	 *  people without electric light. Deserts, ocean and ice worlds have their own odds and peoples. */
	SLONK_API FCivilization Natives(EPlanetArchetype Kind, uint32 SeedHash, bool bLitByStyle);
	/** The Federation's settlers on a world with nobody of its own: modern, built, on the grid. */
	SLONK_API FCivilization Colonists();
	/** A people of a given age and style, the rest following from them (for the debug command and the tests);
	 *  bDesert gives adobe walls and no need of wet ground. */
	SLONK_API FCivilization Make(ETechAge Age, float Organic, float CliffAffinity, bool bDesert, uint32 SeedHash = 0);
	/** Makes a native people as strange as its world: at strangeness 0 (home, the charted neighbours) nothing changes, and the
	 *  further out the more often they build as nobody of ours does, and the further from our size they may be: from half our
	 *  height to three times it. The Federation's settlers stay as they are. A stream of its own, so nothing else rolled moves. */
	SLONK_API void Alienate(FCivilization& Civ, float Strangeness, uint32 SeedHash);
	/** Who lived on a world where nobody does now, if anyone did: a modern or a starfaring people whose cities were burned to
	 *  glass. Only on a world their kind could have lived on, never at strangeness 0 (home, the charted neighbours), and seldom
	 *  anywhere: at the furthest one empty world in eight. A stream of its own, so nothing else rolled moves. */
	SLONK_API void Perish(FCivilization& Civ, EPlanetArchetype Kind, float Strangeness, uint32 SeedHash);
	/** Makes a people a gone one, Years ago: their lights out, their cities ruins. */
	SLONK_API void Glass(FCivilization& Civ, int32 Years);
	/** A people's name for itself. */
	SLONK_API FString SpeciesName(FRandomStream& R);
	/** The words of the debug command for a massing or a figure ("stacked", "hex"); false when it is neither. */
	SLONK_API bool ParseStyle(const FString& Word, FCivilization& InOut);
}
