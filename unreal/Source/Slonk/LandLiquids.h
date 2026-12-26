// Copyright Well-Known Game Studio.
//
// What a world's lakes and rivers carry, and so what colour they are. The rain running off each place takes up what lies
// there (mud off steep bare ground, rock flour from under ice, the brown of peat and leaf litter off wet flat woods, lime off
// limestone, sulphur off hot ground), and it runs down the land model's own drainage: where two rivers meet they mix by how
// much each brings, a lake lets its mud settle and passes on what will not, and one with no way out keeps its salt. So a
// world's waters differ from one to the next, and each is of a piece with the land above it. The colour is then worked out
// from what is in the water, about the world's own (FPlanetStyle::FreshColor), whatever its rivers are of.
#pragma once

#include "CoreMinimal.h"
#include "LandModel.h"

struct FPlanetTerrainParams;

/** What a water carries, each 0 for none and about 1 for as much as is ever seen (more is allowed). */
struct FLiquidMix
{
	/** Mud and sand, and its own colour (the rocks' it is worn off), linear. */
	float Silt = 0.f;
	FLinearColor SiltColour = FLinearColor(0.45f, 0.36f, 0.26f);
	/** Rock ground to flour under ice: it hangs in the water for years, and makes it a milky turquoise. */
	float Flour = 0.f;
	/** What leaches out of peat and leaf litter: tea to black, and clear. */
	float Humus = 0.f;
	/** Lime: clear, and a paler, bluer green. */
	float Lime = 0.f;
	/** Sulphur and acid off hot ground: opaque blue green, or rust where it has had air and iron. */
	float Sulphur = 0.f;
	float Rust = 0.f;
	/** Green algae in it: a warm, shallow, well fed lake's. */
	float Algae = 0.f;
	/** How salt it is: 0 fresh, 1 brine; and how much of the pink that lives in the strongest brine. */
	float Salt = 0.f;
	float Pink = 0.f;
	/** How pure: a deep cold lake with nothing in it, bluer than the world's other water. */
	float Pure = 0.f;
};

/** What the colours are worked out from, besides the land: a world's own (APlanetBody gives its style's). */
struct FLiquidWorld
{
	/** Its water with nothing in it (FPlanetStyle::FreshColor), linear. */
	FLinearColor Fresh = FLinearColor(0.06f, 0.16f, 0.17f);
	/** Its bare ground (FPlanetStyle::LandColor2), which its mud takes half its colour from, linear. */
	FLinearColor Ground = FLinearColor(0.45f, 0.36f, 0.24f);
	/** 0..1: how much lives on it (APlanetBody::GroundLife): without life there is no peat and no algae, and nothing holds the soil. */
	float Life = 1.f;
	/** 0..1: how much of a dark dust its rain washes down (FPlanetStyle::DarkWash). */
	float DarkWash = 0.f;
	bool operator==(const FLiquidWorld& O) const { return Fresh == O.Fresh && Ground == O.Ground && Life == O.Life && DarkWash == O.DarkWash; }
};

/** One of a world's lakes. */
struct FLiquidLake
{
	/** Its deepest cell, how many cells it has, its level (cm over the sea), its greatest depth (cm), and its kind (FLandModel::LakeKind). */
	int32 Cell = -1;
	int32 Cells = 0;
	float LevelCm = 0.f;
	float DepthCm = 0.f;
	uint8 Kind = 0;
	/** Whether the ground draws it: some lakes of the model have no shore of their own in it (FLandModel::ShoreLevels). */
	bool bDrawn = true;
	FLiquidMix Mix;
	/** Whether there is water to be seen: not a dry pan's crust, nor one not drawn. */
	bool IsWater() const { return Kind != 2 && bDrawn; }
};

/** A world's waters: a colour and a murk at every cell of its land model, and what each of its lakes holds. */
struct SLONK_API FLandLiquids
{
	int32 N = 0;
	/** At each cell (FLandModel::Index): the colour of the water there, each channel the square root of the linear one, and in A
	 *  its murk (MurkOf); on the land beside the water, that water's, and further off clear water's; out at sea, what the rivers
	 *  bring, its murk fading to 0 past their plumes. A lake's no more than CoastMurk where it lies by the sea. Laid out for a
	 *  texture by ToTexture. */
	TArray<FColor> Map;
	/** The most the murk may be and stain no sea (seen 7 m into): the material's plume starts at 0.3. */
	static constexpr uint8 CoastMurk = 76;
	TArray<FLiquidLake> Lakes;
	/** Which of Lakes each lake's cell is of (the game lets it go too: some 25 MB on a world of many lakes). */
	TMap<int32, int32> LakeOf;
	/** What they were worked out for. */
	FLiquidWorld World;
	/** How much of the water that ran into the rivers and lakes came neither to the sea nor to a lake with no way out (a share of
	 *  it all): next to none. */
	double Lost = 0.0;
	/** How long it took, s. */
	double Seconds = 0.0;

	/** Whether there are any; and whether the Map is had too (the game lets it go once its texture is made: 24 MB at 1024 cells). */
	bool IsValid() const { return N > 0; }
	bool HasMap() const { return N > 0 && Map.Num() == 6 * N * N; }
	/** The lake a cell is of, or null. */
	const FLiquidLake* LakeAt(int32 Cell) const { const int32* I = LakeOf.Find(Cell); return I ? &Lakes[*I] : nullptr; }
	/** The faces side by side, three across and two down, each with a texel more about it of the faces it meets, so that what is
	 *  read between two texels runs on over the cube's edges: 3 by 2 Sides, what the ground's material reads (LiquidMap). The
	 *  model it was made for. */
	void ToTexture(const FLandModel& M, TArray<FColor>& Out) const;
	int32 Side() const { return N + 2; }

	/** A mix's colour (deep water's, linear) on a world, and how far down one sees in it, m. */
	static FLinearColor ColourOf(const FLiquidMix& Mix, const FLiquidWorld& World, double* OutSeeM = nullptr);
	/** How far one sees as the map keeps it, 0 (clear) to 1, and back. */
	static double MurkOf(double SeeM) { return 1.0 / (1.0 + FMath::Max(SeeM, 0.0) / 3.0); }
	static double SeeOf(double Murk) { return 3.0 * (1.0 / FMath::Clamp(Murk, 0.004, 1.0) - 1.0); }
	/** What to call it, for the scanner and the log: "clear", "milky with rock flour", "stained black with peat"... */
	static const TCHAR* Describe(const FLiquidMix& Mix);
	/** Its lakes in a line for the scanner: how many, and the commonest kinds of them that are not plain clear water. */
	FString Summary() const;
	/** How hot the ground is from below, 0 to 1: a few provinces along lines round the world, in fields some tens of km across. */
	static double HeatAt(const FPlanetTerrainParams& P, const FVector& Dir);
};

namespace SlonkLand
{
	/** Works out a world's waters from its worn land model. Off the game thread, a few tenths of a second; the same each time.
	 *  Not valid where the model holds no water. */
	SLONK_API TSharedRef<FLandLiquids, ESPMode::ThreadSafe> MakeLiquids(const FLandModel& M, const FPlanetTerrainParams& P, const FLiquidWorld& World);
}
