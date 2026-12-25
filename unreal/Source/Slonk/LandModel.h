// Slonk - each world's rock, and a stored model of its land.
//
// The land is one function of direction (PlanetTerrain.h), worked out wherever it is needed and storing nothing; but
// nothing in it has run downhill. A stored model lets what water, ice and time have done to it (erosion, phase 8 of
// the Alien Worlds Framework) be worked out once for the whole world and read back wherever the land is: a grid over
// the sphere's cube faces holding how much each place stands higher or lower than the field alone makes it (its
// change), read with a smooth cubic and added to the field's coarse stage (its structure). The field's own detail, its
// ranges, canyons and hills, stays as it is; the model brings what only a whole world's water can make. A model with
// no change leaves the land exactly as it was.
//
// The rock: what each world's crust is made of, from its kind (ECrust), and where each rock lies, from the land's own
// structure: a range's core is granite, a plateau sandstone over shale, a warm shallow coast limestone, the ocean floor
// basalt, a dry basin salt. Each rock has a hardness, an angle it rests at, how readily it dissolves and a colour: what
// erosion and the material will read.

#pragma once

#include "CoreMinimal.h"
#include "PlanetTerrain.h"

enum class EPlanetArchetype : uint8;
enum class EMoonKind : uint8;

/** What a world's crust is made of in the main. */
enum class ECrust : uint8
{
	/** An Earth's: granite shields and ranges, sedimentary basins and plateaus, basalt ocean floors. */
	Continental,
	/** A Mars's or a Venus's: basalt plains and volcanoes, sedimentary basins and layered plateaus. */
	Basaltic,
	/** A lava world's: fresh basalt, sulphur crusts round its molten seas. */
	Volcanic,
	/** An ice world's or an icy moon's: water ice as bedrock, rock showing through in its ranges. */
	Icy,
	/** A rocky moon's: pale anorthosite highlands, dark basalt maria. */
	Lunar,
	Count
};

/** A rock. */
enum class ERock : uint8
{
	Granite,
	Basalt,
	Sandstone,
	Shale,
	Limestone,
	Salt,
	Ice,
	Sulphur,
	Anorthosite,
	Count
};

/** What a rock is like, for erosion and the material. */
struct FRockTraits
{
	/** How hard it wears, 0..1: granite 0.9, shale 0.25, salt 0.15. Erosion's rate goes as one less this. */
	float Hardness = 0.5f;
	/** The steepest its broken pieces rest at, degrees (talus, scree, slumps). */
	float ReposeDeg = 34.f;
	/** How readily a world's rain dissolves it, 0..1 (limestone 0.8, salt 1): caves, sinkholes, karst towers. */
	float Solubility = 0.f;
	/** Its colour, linear. */
	FLinearColor Colour = FLinearColor(0.5f, 0.5f, 0.5f);
	const TCHAR* Name = TEXT("rock");
};

/** The water a world's land model puts at a place (FLandModel::WaterAt): its lakes and rivers. */
struct FLandWater
{
	/** The ground there, cm: the land as the field and the wear make it, its rivers' valleys eased down to their
	 *  floodplains and their channels cut; the bed, under water. */
	double GroundCm = 0.0;
	/** Whether water stands there, and its surface, cm: a lake's level or a river's. */
	bool bWater = false;
	double LevelCm = 0.0;
	/** 0..1: a river's channel (1 mid-stream), its valley's floor (the wet ground along its banks), and a lake. */
	float River = 0.f;
	float Banks = 0.f;
	/** The same as it shows from far off, where the samples lie further apart than a floodplain is wide (SeenFromCm on): spread over the
	 *  ground between them, as much fainter as it is narrower. Read at each point alone, only the points that fell on one had it,
	 *  and small rivers were rows of dots from orbit. */
	float BanksSeen = 0.f;
	float Lake = 0.f;
	/** Whether the water there is a lake's own (not a river's, nor the sea's), and whether the lake there is a salt pan, which is dry. */
	bool bLake = false, bPan = false;
	/** 0..1: a delta's plain (the share of it the delta built there; 0 off any). */
	float Fan = 0.f;
	/** On land by a lake or on a river's floodplain: the level of the water beside it, cm, which the refinement's fine detail
	 *  thins out toward (0 elsewhere: the sea's). */
	double ShoreCm = 0.0;
	/** 0..1: how much that water is beside it: 1 on its floodplain or its lake's shore, easing to 0 out where ShoreCm is no
	 *  longer had (what is laid by it eases out with it, so it ends at no line). */
	float ShoreW = 0.f;
	/** How far down what lies tens of metres off the hillside (the ledges: SlonkTerrain::Refine) may take the ground there, cm, by
	 *  the rivers about it: half the ground's height over each one's level, out to 250 m past its floodplain, and from there more
	 *  and more, FreeCm by 600 m: further than the ledges ever do, and everywhere no river is so near. Not at all where the ground
	 *  lies under that level already; but where it lies more than BelowCm under it, half as far as it is past that: a stream's
	 *  high over a gorge says nothing of the gorge's walls. (In a gorge a river's floodplain, and ShoreCm with it, ends within
	 *  tens of metres, and the ground past it is still low.) */
	static constexpr double FreeCm = 1.0e4, BelowCm = 3.0e3;
	double LowerCm = FreeCm;
	/** How far a lake's rim raised the ground there, cm: the rules' own, where its water would otherwise stand over a drop
	 *  (0 where the land holds it). */
	double RimCm = 0.0;
	/** Its nearest river channel's, where one is near (within its half-width and a sample and a half of it, so every
	 *  triangle a drawn river crosses has it at each corner): how far across it, signed by the side, in its half-widths
	 *  (inside it under 1), and its stem (FLandModel::RiverStems; a delta's channel its own); else 1e4 and 0. What draws the
	 *  land draws the river from these between its points, as finely as the pixels go, however coarse the mesh is. */
	float RiverS = 1.0e4f;
	uint16 RiverStem = 0;
	/** Whether its water is a river's alone (no lake's over it). */
	bool bRiverOnly = false;
	/** 0..1: a salt crust: a salt pan's floor (FLandModel::LakeKind 2, which stands dry and flat at its level), or the
	 *  dried rim just over a salt lake's water (LakeKind 1). */
	float Salt = 0.f;
	/** Where a river's valley cuts the land, on its walls: how high a wall there is to wear, cm (the less of its height
	 *  over the valley's floor and how far under the land it cut, easing out at both: 0 on the floor, off the walls and in
	 *  a lake), and the way up it, out from the rivers, as long as a valley's slope (0.35 cm over cm, a gorge's steeper walls
	 *  too: the gullies read its length as how far the ways up agree, shorter where the ways out from two reaches, or from
	 *  both sides of a bend's inside, meet). */
	float WallCm = 0.f;
	FVector3f WallAway = FVector3f::ZeroVector;
	/** For what grows by the water: how far it lies from the edge of the nearest river channel there is about it, cm (0 in
	 *  it; past either end of its course, from that end; 1e7 where none is), that river's width, cm, and how gently it runs
	 *  there, 0..1 (1 at 1 in 5000 and less, 0 at 1 in 500 and more; a delta's channels 1). */
	float EdgeCm = 1.0e7f;
	float EdgeWdCm = 0.f;
	float EdgeGentle = 0.f;
	/** By an estuary, 0..1: how salt the water beside (the estuary's funnel's share there, 1 at its mouth and falling off up
	 *  it) and how sheltered from the sea's waves, as far out from its water as its width (200 m to 2 km), easing out by twice
	 *  that: the most of the channels about. 0 off any estuary. */
	float EstSalt = 0.f;
	float EstShelter = 0.f;
	/** 0..1: how near a closed basin's water (a salt lake's, a salt pan's) it lies (ClosedBasinNearAt), and that basin's
	 *  level, cm: the ground round it is salt to some metres over its level, where its salt scrub grows. */
	float BasinNear = 0.f;
	double BasinLevelCm = 0.0;
	/** 0..1: how much it lies on a lake's shore whose water is fresh: the lake's points' share of the place, eased to 1 where
	 *  its water may first stand, a closed basin's (a salt lake's or a pan's) left out. */
	float FreshShore = 0.f;
};

/**
 * A delta's shape as CarveRivers grew it (FLandModel::DeltaShape): a square of G x G cells about its middle O, its axes Ex
 * (the way its river runs there) and Ey; each cell's distance in to the sea (cm: negative out at sea) and the share of it
 * the delta built (0..1, out from what it built over a few cells); its plain rising from half a metre at the sea to its
 * apex's height ApexCm as far in as ApexSdCm; and its channels, the first its river's own run on from its course's end,
 * each as points in the plane (cm along Ex and Ey from O; the first point one before it, the way it comes in) with its
 * water's level at each, its widths at either end and its depth.
 */
struct SLONK_API FLandDeltaShape
{
	FVector O = FVector::ZeroVector, Ex = FVector::ZeroVector, Ey = FVector::ZeroVector;
	int32 G = 0;
	double HalfCm = 0.0, CellCm = 0.0, ReachCm = 0.0, ApexCm = 0.0, ApexSdCm = 0.0, BankCm = 0.0;
	TArray<float> SdCm;
	TArray<float> Built;
	struct FChannel
	{
		TArray<FVector2D> P;
		TArray<float> LevelCm;
		double W0 = 0.0, W1 = 0.0, DepthCm = 0.0;
		bool bTrunk = false;
	};
	TArray<FChannel> Channels;
	/** A point of its plane as a direction, and a direction as a point of its plane. */
	FVector Where(const FVector2D& Local, double RadiusCm) const { return (O + (Ex * Local.X + Ey * Local.Y) / RadiusCm).GetSafeNormal(); }
	FVector2D Local(const FVector& Dir, double RadiusCm) const { const FVector D = Dir - O; return FVector2D(FVector::DotProduct(D, Ex), FVector::DotProduct(D, Ey)) * RadiusCm; }
	/** Its plain's height at a distance in from the sea, cm. */
	double PlainCm(double Sd) const { return 50.0 + (ApexCm - 50.0) * FMath::Clamp(Sd / FMath::Max(ApexSdCm, 1.0), 0.0, 1.0); }
	/** Bilinear over its cells (clamped at its edges). */
	double SdAt(const FVector2D& Local) const;
	double BuiltAt(const FVector2D& Local) const;
};

/** The land without its water at the points a lake's shore is read at (FLandModel::ShoreSub to a cell's edge), read as they
 *  are first asked for and kept while a model's lakes are worked out (LakeSills, then LakeShores): letting a lake down changes
 *  no land. */
struct SLONK_API FLandShorePoints
{
	/** Each cell's points' first index in Height, or -1 (not read). */
	TArray<int32> Slot;
	/** cm, ShoreSub x ShoreSub a cell, row by row. */
	TArray<float> Height;
};

/**
 * A world's stored land model: a grid of N by N cells on each of the six faces of the terrain's cube-sphere
 * (SlonkTerrain::CubeDir), each cell its middle's direction. What it holds, per cell:
 *  - Delta: how much higher (positive) or lower than the field's structure the land stands there, cm, after what has
 *    worn it and laid it down; read with a cubic over the cells (DeltaAt), blended across the faces' edges;
 *  - Rock: the rock there (ERock);
 *  - after erosion, the water: how much gathers there, where it goes, the level it stands at, and the lakes; read as
 *    the lakes and rivers on the land (WaterAt).
 * Shared, read-only, by every chunk built after it is made.
 */
struct SLONK_API FLandModel
{
	int32 N = 0;
	TArray<float> Delta;
	TArray<uint8> Rock;
	/** The structure's height at each cell as it was baked, cm (what erosion starts from). */
	TArray<float> Ground0;
	/** The field's wetness at each cell as it was baked (the rain erosion gathers); emptied with Ground0 once it is worn. */
	TArray<float> Wet;
	/**
	 * The rain the world's winds bring each place against the field's own, on a map of RainW by RainH (longitude east from
	 * the +X axis, latitude from the south pole; SlonkLand::MakeRain), a byte a point (RainScale of it is 1): windward coasts
	 * and slopes wetter, the lee of a range and the far interior drier, its median over the land 1. Made with the model from
	 * its structure's heights, multiplying the wetness the model wears with (Wet) and the wetness the land is drawn with
	 * (RainAt). Empty where the world lays out no winds: the rain is the field's own.
	 */
	TArray<uint8> Rain;
	static constexpr int32 RainW = 512;
	static constexpr int32 RainH = 256;
	static constexpr float RainScale = 100.f;
	bool HasRain() const { return Rain.Num() == RainW * RainH; }
	/** The rain's share at a direction (bilinear, wrapped round the seam, clamped at the poles): 1 without a map. */
	double RainAt(const FVector& Dir) const;
	/** After erosion (SlonkLand::Erode): the water gathered at each cell, in cells' worth of the world's mean rain (a
	 *  river's flow), and how deep standing water lies there, cm (a lake's: the level its hollow fills to, less the
	 *  ground). Empty before. */
	TArray<float> Flow;
	TArray<float> Lake;
	/** After erosion: which neighbour each cell drains to (0..7, as Neighbour counts them; 255 for none: the sea, or a
	 *  world's lowest cell where it has no sea), and the level the water stands at there, cm: the worn land with its
	 *  hollows filled (a lake's surface, a river's level; 0 over the sea). A lake's cells all stand at its one level, its
	 *  spill's (UpdateWater makes them so: the flood tilts a lake a centimetre a ring). */
	TArray<uint8> Down;
	TArray<float> Surface;
	/** Made from those (UpdateWater): whether a river or a lake lies in or beside each cell, or a mouth's shape lies over
	 *  it, so the rest of the world is passed over at a glance. */
	TArray<uint8> WaterNear;
	/** Made with it: which neighbour each cell's largest inflow comes from (0..7; 255 for none), its main stem's. */
	TArray<uint8> UpK;
	/** After the wear (SlonkLand::CarveRivers): one record a river cell, in cell order (found by RiverBits and RiverRank).
	 *  Its bytes 0..6 hold its level an eighth, two eighths ... seven eighths of the way to the cell it drains to, as 255ths
	 *  of its fall from Surface[C] to Surface[R], never rising; byte 7 the slope its valley's side takes where its water
	 *  stands over the land it crosses and the land is filled up to it, in 720ths (0: nowhere, the valley's own 0.35).
	 *  Empty: every river falls straight from its cell's level to the next's. */
	TArray<uint64> RiverKnots;
	/** Beside each river record: its fall, where the land its course crosses drops away under it (a scarp, or a lake's lip):
	 *  0 for none, else where in its piece (bits 0-7, 1..255 in 256ths), the piece (bits 8-10), whether it is over a lake's
	 *  lip (bit 11), and how far it falls (bits 16-23, 255ths of its piece's fall). Over that piece the river runs on at its
	 *  upper knot's level to just above there, falls so far over about its own width, and runs on down from there to its
	 *  lower knot. Empty: none. */
	TArray<uint32> RiverFalls;
	/** Beside each river record, in the same order (the carve makes them before the records): how its course bends between
	 *  its cell's middle and where its reach runs to, down the land's own valleys there: four ways, one to four half waves
	 *  along it (a byte each from bit 0, int8 in 127ths of BendMax's of its reach), to its left (BendOffset). Empty: every
	 *  course the cubic through the cells' middles. */
	TArray<uint32> RiverBends;
	static constexpr double BendMax[4] = { 0.15, 0.11, 0.09, 0.07 };
	/** Beside each river record, in the same order (the carve makes them after the records): how far the land beside its
	 *  reach stands over its water on each side, in 10 m steps (0..255; its left, looking down it, in bits 0-7, its right in
	 *  8-15): out where its floodplain would end, at five places along it, the second least, or the land its course runs
	 *  through, the middle of five, where that is more (none under the water). Read
	 *  along a reach toward the next one's (RiverGorgeOverCm), so a river runs in a gorge (SlonkLand::GorgeShape) by its
	 *  reach's side as a whole, not by each knoll beside it, nor where the land stands high only over part of it (a fall's
	 *  scarp). Empty: none. */
	TArray<uint16> RiverGorges;
	/** WaterAt passes over a reach whose whole course lies further off than its valley reaches before it finds the nearest
	 *  point of it (true), as it does after (false): the same water either way, for a test to compare on a model of its own. */
	bool bSkipFarReaches = true;
	/** Whether WaterAt draws a river's valley as a gorge where the land beside stands well over it, and the carve fits
	 *  streams joining it so (SlonkLand::GorgeShape; not kept on the disk: Erode sets it from FErosionSettings::bGorges). */
	bool bGorges = true;
	/** Whether WaterAt digs a plunge pool at each fall's foot (not kept on the disk: Erode sets it from
	 *  FErosionSettings::bFallPools). */
	bool bFallPools = true;
	/** The carve's last pass over the streams into greater rivers, fitted again under the floors as fitted (not kept on the
	 *  disk: a model read back has 0s): how many passes it took, and how many streams the last still moved (0: settled). */
	int32 RefitPasses = 0, RefitUnsettled = 0;
	/** How its falls fared (not kept on the disk): summed over its passes, each reach once a pass, their feet brought down and
	 *  falls moved back off the floor to its edge; and as its last look at each reach left it, falls left out on the floor (no
	 *  room at its edge, the floor reaching their piece's top knot, or moved and put back with their reach), reaches left as
	 *  they were for want of room or ramp for their falls, and falls whose ramp from their own place on still stands a metre
	 *  and more over the floor, held up for their room or by the floor in their piece dipping under its lower knot. A fall
	 *  moved to its piece's first place for the floor at its top knot is counted as left out, not as moved. */
	int32 RefitFallsDeepened = 0, RefitFallsMoved = 0, RefitFallsUnmoved = 0, RefitFallsAsTheyWere = 0, RefitFallsRampOver = 0;
	/** The wear's letting its lakes down (not kept on the disk): higher lakes a lower one's way out let out under their lips
	 *  (over all its rounds), lower lakes held over that, and closed lakes over their lips opened and balanced again under them. */
	int32 LakesLetOut = 0, LakesHeld = 0, ClosedOpened = 0, ClosedKept = 0;
	/** After the wear (SlonkLand::CarveRivers): the river cells whose reach runs out into the sea, in cell order; each one's
	 *  record, where it has a shape grown there (a delta its sediment built, or its channel run on across the land to the
	 *  sea where its course ends short of it): where along its course its plain's apex is, and where its course meets the
	 *  coast or ends short of it, the shape's middle (bits 0-7 and 8-15, 255ths of the reach), half the side of the shape's
	 *  square (bits 16-29, in 50 m), and its kind (bits 30-31: 1 a shape; 0, none); or, kind 2, an estuary, with no shape:
	 *  its funnel's length (bits 0-7, in 250 m), where its course meets the coast (bits 8-15, 255ths of the reach) and its
	 *  mouth's width (bits 16-29, in 10 m); where its reach runs out to the sea (its
	 *  outlet), as an offset from its cell's middle in the plane there (LandFrame: east and north, int16 in 25 m, bits 0-15
	 *  and 16-31; 0: the middle of the cell it drains to); and where its shape begins in DeltaShapes (-1: none). Empty:
	 *  none. */
	TArray<int32> MouthCells;
	TArray<uint32> MouthRecords;
	TArray<uint32> MouthOutlets;
	TArray<int32> MouthShapes;
	/** The shapes, one after another (DeltaShape reads one): each a square of cells about its middle, each cell's distance
	 *  to the sea and the share of it the delta built, and its channels as points with their water's levels. */
	TArray<uint8> DeltaShapes;
	/** Made by MarkMouths from the shapes: each one's fields over the cells about what it built and its front (its distance
	 *  in to the sea, and how far it lies from what it built), and where each mouth's begins (-1: none). */
	TArray<uint8> DeltaFields;
	TArray<int32> MouthFields;
	/** Made by MarkMouths: each mouth's shape's middle and axes (DeltaFrame, three a mouth) and where its first channel takes
	 *  its river on (TrunkT), as WaterAt reads them; a model whose rivers' courses change after keeps the shapes where they
	 *  were grown. */
	TArray<FVector> MouthFrames;
	TArray<double> MouthTrunkT;
	/** Made by MarkMouths: the box in each mouth's shape's plane that its channels' valleys may reach (least along and
	 *  across, then most, cm; four a mouth), so a sample outside it and its fields is not counted toward its shapes. */
	TArray<float> MouthChannelBoxes;
	/** Made by MarkMouths: the cells a shape lies over or beside, in cell order, and beside each the shape's mouth (its
	 *  index in MouthCells); a cell may be over more than one. */
	TArray<int32> MouthNearCell;
	TArray<int32> MouthNearIndex;
	/** Made by UpdateWater: whether each cell carries a river (a bit a cell, 64 cells a word), the river cells before each
	 *  word, and how many there are. */
	TArray<uint64> RiverBits;
	TArray<int32> RiverRank;
	int32 NumRiverCells = 0;
	/** Made by UpdateWater: each river cell's stem, a hash of where the river it runs down as the main stem ends (runs into a
	 *  greater one, a lake or the sea), one a river cell in cell order: the same all down one river, so what draws it can
	 *  tell one river from another where two meet. */
	TArray<uint16> RiverStems;
	/** Each river cell's height over its base level (the level of the water it at last runs out into: the sea's, or a
	 *  closed lake's or lowest hollow's), in 50 m steps, in RiverRank order (UpdateWater; not kept). */
	TArray<uint8> RiverRises;
	/** How far each river cell's channel winds off its course at its cell's middle (cm, to its left; 0 where it runs straight
	 *  there, and where no stream joins it there), in RiverRank order: where the streams joining it there end (JoinShift).
	 *  Kept, not read off the levels each time, so a stream's course changes only where UpdateWinds is called, not as the carve
	 *  lowers the levels: it reads the land along the courses as they were before it, and fits the streams again along those
	 *  its levels make (not kept on the disk: UpdateWater). */
	TArray<float> RiverWinds;
	/** After the wear (SlonkLand::LakeShores): where each lake's water stands on the land finer than its cells. The lake is
	 *  flooded at its level over the land at ShoreSub x ShoreSub points a cell, from its own cells on into each cell its water
	 *  reaches, as far as the land under its level is joined to its own water: so it fills the hollows and the arms of valleys
	 *  beside its cells that the land holds it in, and stops where the land rises over its level, or at its lip. One record a cell its water
	 *  reaches (whether a cell has one: a bit a cell, 64 cells a word, in ShoreBits; its records in cell order): its points'
	 *  bits (bit J * ShoreSub + I is the point (I + 0.5) / ShoreSub across the cell and (J + 0.5) / ShoreSub up it), and the
	 *  level of the lake whose water it is, cm. Where two lakes' waters reach one cell, a second record (the 2s) holds the
	 *  other's points there, none of the first's. Empty: the lakes' cells alone are read (LakeMaskAt). */
	static constexpr int32 ShoreSub = 8;
	TArray<uint64> ShoreBits;
	TArray<uint64> ShoreMasks;
	TArray<float> ShoreLevels;
	TArray<uint64> ShoreBits2;
	TArray<uint64> ShoreMasks2;
	TArray<float> ShoreLevels2;
	/** Beside each record, its lake's kind (LakeKind's): 0 open, 1 a salt lake, 2 a salt pan. Empty: all open. */
	TArray<uint8> ShoreKinds;
	TArray<uint8> ShoreKinds2;
	/** After the wear (SlonkLand::Erode's closed basins): each cell of a lake the air takes more from than its water brings,
	 *  its kind: 1 a salt lake, standing short of its lip where what flows in and what the air takes balance; 2 a salt pan,
	 *  where that leaves little water, a flat crust at the level its wet years reach. 0 for an open lake and every other
	 *  cell. Made by the wear and passed to its shores (ShoreKinds), which are what is kept on the disk and read; empty on
	 *  a model read back. */
	TArray<uint8> LakeKind;
	/** After the wear: the beds of the lakes it let out, a plain at the level each stood at as it drained (Erode's lake
	 *  beds): which cells (a bit a cell, 64 a word), each one's plain's level, cm, in cell order, and the records before
	 *  each word (made by UpdateBeds). Empty: none. */
	TArray<uint64> BedBits;
	TArray<float> BedLevels;
	TArray<int32> BedRank;
	/** BedRank from BedBits, or all three let go of where they disagree. */
	void UpdateBeds();
	/** How much of a lake's bed lies at a direction (bilinear over the four cells about it, 0..1), and its plain's level
	 *  there (the beds' cells' among the four, weighed alike). What draws the land buries its finer hills under it. */
	double BedAt(const FVector& Dir, double& OutLevelCm) const;
	/** Made by UpdateWater: the records before each word of ShoreBits (and ShoreBits2). */
	TArray<int32> ShoreRank;
	TArray<int32> ShoreRank2;
	/** A cell's shore record, or -1 (and its second). */
	int32 ShoreIndex(int32 C) const;
	int32 ShoreIndex2(int32 C) const;
	/** Whether a cell's shore point (0..ShoreSub^2-1) is under a lake's water, its level and its lake's kind (ShoreKinds). */
	bool ShoreWet(int32 C, int32 Pt, float* OutLevelCm = nullptr, uint8* OutKind = nullptr) const;
	/** The cell, and the point in it (0..ShoreSub-1 across and up), of a face's shore point (Gx, Gy): ShoreSub to a cell's
	 *  edge from the face's corner, which may run off the face's edge onto the next. */
	void ShorePoint(int32 Face, int32 Gx, int32 Gy, int32& OutCell, int32& OutI, int32& OutJ) const;
	/** Delta averaged over 2 x 2 cells, then 4 x 4, and so on while a face's edge halves evenly down to 4 cells: what a
	 *  far, coarse chunk reads, so a change finer than its vertices never aliases into it (UpdateMips makes them). */
	TArray<TArray<float>> Mips;
	/** The step its change is kept in, cm (SlonkLand::Quantize): a decimetre, coarser where the land is cut deeper. */
	float DeltaStep = 10.f;
	/** The world's radius, cm: a cell's size, against the shortest wavelength a sample wants (0: always the full detail). */
	double RadiusCm = 0.0;
	/** Whether any cell's Delta is not 0: a model without leaves the field as it was, and is not read. */
	bool bAnyDelta = false;

	bool IsValid() const { return N > 0 && Delta.Num() == 6 * N * N && Rock.Num() == 6 * N * N; }
	/** A cell's index, and its middle's direction (unit, planet-local). */
	int32 Index(int32 Face, int32 I, int32 J) const { return (Face * N + J) * N + I; }
	FVector CellDir(int32 Face, int32 I, int32 J) const;
	/** The cell a direction falls in. */
	int32 CellAt(const FVector& Dir) const;
	/** The cell at (I, J) of a face, where I or J may run a few cells off its edge onto the next face: the cell there. */
	int32 CellOff(int32 Face, int32 I, int32 J) const;
	/**
	 * The land's change at a direction, cm, as a sample whose shortest wavelength is MinWavelengthCm reads it (0: the
	 * full detail): a cubic (Catmull-Rom) over the cells about it, or, where the cells are finer than half that
	 * wavelength, over their averages (Mips), eased from one level to the next. Within a few cells of a face's edge the
	 * cubic of each face that meets there is read, and they are blended by how far inside its own face the direction
	 * lies, so the faces meet without a step (one face's cubic alone would stop at its edge, where the next face's cells
	 * lie between its own).
	 */
	double DeltaAt(const FVector& Dir, double MinWavelengthCm = 0.0) const;
	/** The rock at a direction (the nearest cell's). */
	ERock RockAt(const FVector& Dir) const;
	/** The water gathered there (Flow) and the standing water's depth, cm (Lake), at the nearest cell; 0 before erosion. */
	float FlowAt(const FVector& Dir) const { return IsValid() && Flow.Num() == Delta.Num() ? Flow[CellAt(Dir)] : 0.f; }
	float LakeAt(const FVector& Dir) const { return IsValid() && Lake.Num() == Delta.Num() ? Lake[CellAt(Dir)] : 0.f; }
	/** Delta laid out from a function of the cell's direction (tests, and the erosion to come); remakes the Mips. */
	void SetDelta(TFunctionRef<float(const FVector&)> F);
	/** Remakes Mips and bAnyDelta from Delta, after it is changed. */
	void UpdateMips();

	/** A cell's neighbour K (0..7: the four sides, then the four corners, by these steps in I and J), across a face's
	 *  edge where it runs off. The wear's Down counts them the same. */
	static constexpr int32 NbDI[8] = { 1, -1, 0, 0, 1, 1, -1, -1 };
	static constexpr int32 NbDJ[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
	int32 Neighbour(int32 C, int32 K) const;
	/** The cell a cell drains to, or -1 (a sink: the sea, a world's lowest cell, or a model not worn). */
	int32 DownOf(int32 C) const { return Down.IsValidIndex(C) && Down[C] < 8 ? Neighbour(C, Down[C]) : -1; }
	/** Whether the model holds water to read (after erosion, with WaterNear made). */
	bool HasWater() const { return IsValid() && WaterNear.Num() == Delta.Num() && Surface.Num() == Delta.Num() && Down.Num() == Delta.Num(); }
	/** A river's flow there, m3/s, from the water gathered at a cell (in cells' worth of the world's mean rain, taken as
	 *  0.8 m a year), and whether a cell carries a river: one of RiverStartM3s or more, not under a lake (or a lake's
	 *  outlet, which carries its river on from the shore). */
	double DischargeM3s(int32 C) const;
	bool IsRiver(int32 C) const;
	static constexpr double RiverStartM3s = 50.0;
	/** A lake's water stands wherever the land lies under its level and its share of the four points about the place passes
	 *  this (LakeMaskAt: its shore's points, or without them its cells): as far as the land holds it; a rim is raised to
	 *  hold its water there, and out over the band past it, where its points give out. The carve reads the same
	 *  edge. */
	static constexpr double LakeEdge = 0.05;
	/** What lies by its rivers is drawn by its share of the ground, not at the points that fall on it, by samples as coarse as this, cm. */
	static constexpr double SeenFromCm = 1.0e5;
	/** The widest wavelength asked by the chunks of the level a sample is for (anything from 0.7 to 1 of it counts as that level's):
	 *  what changes with how far off the land is seen goes by this, or chunks of a level side by side would differ. */
	double LevelAskCm(double AskedCm) const
	{
		if (AskedCm <= 0.0) { return 0.0; }
		const double Widest = RadiusCm * UE_DOUBLE_HALF_PI / 32.0;
		return Widest / FMath::Pow(2.0, FMath::FloorToDouble(FMath::Log2(Widest / AskedCm) + 0.25));
	}
	/**
	 * The lakes and rivers at a direction (planet-local, unit), over ground GroundCm (the field's, as worn), as a sample
	 * whose shortest wavelength is MinWavelengthCm reads them (0: the full detail). Continuous in the direction wherever
	 * the land is.
	 *  - A lake fills its hollow to its one level wherever the ground lies below it (over the field's sea too), so its
	 *    shores follow the land finer than the cells; its edge is held to where its shore's points reach (the land under
	 *    its level joined to its water), and where the ground there still lies under its level a rim is raised to just over
	 *    it.
	 *  - A river runs down its cells to the cell each drains to, along a smooth curve through their middles (a cubic
	 *    through the cell it comes from and the one it goes on to), winding in meanders on its flats. Its width and depth
	 *    go as its flow (about 3 m x sqrt(Q) wide, 0.35 m x Q^0.4 deep: 20 m and 2 m for 50 m3/s, 700 m and 25 m for
	 *    50,000); they, its meanders and its level all run on from each cell's to the next's along its main stem (read at
	 *    where along its course it lies, eased across the inside of a bend). Its level falls along it from its cell's level
	 *    to the next's, in the eight pieces its record keeps under the land it crosses (CarveRivers), straight without one;
	 *    where channels overlap their water's levels blend; it meets a lake at the lake's level, coming in or going out,
	 *    and into the sea stands no higher than the land about its mouth (four times as high), so it reaches the sea's at
	 *    the coast. The land about it is held to its valley: a floodplain at its level and a bank over it, eight widths and
	 *    200 m to a side, and sides rising and falling from the floodplain's edge at a slope of 0.35 until they meet the
	 *    land (cut down to them, or filled up: where its water must stand over the land, by a lake, the fill's side is as
	 *    gentle as its record says, and its sides past the floodplain fade out toward the coast), faded out between 0.3 and 0.45 of a
	 *    cell from it; its channel is cut into the floor.
	 *  - Where the sample is coarser than a river, its channel is not cut (it would alias into the chunk's vertices);
	 *    coarser than its valley (its floodplain and its sides out to the land there), the valley is left too.
	 *  - On land by a lake or on a floodplain, the water's level beside it (ShoreCm), for the refinement's fine detail.
	 * Settled, 0..1: how much of the ground given is this water's already (land shaped to it, LandShape.h, whose floodplains lie
	 * at their rivers' levels). A river's say goes by how far it moves the ground, so on a floodplain laid already it had next
	 * to none, and a river beside it at another level took the plain its way; settled, it keeps its say there. 0: as ever.
	 * Off the game thread, on every chunk worker; a direction far from any water is passed over at once.
	 */
	FLandWater WaterAt(const FVector& Dir, double MinWavelengthCm, double GroundCm, double Settled = 0.0) const;
	/** The four cells about a direction (planet-local, unit), bilinearly: each one's middle, the way its water runs from
	 *  there (toward the cell it drains to, in the plane at its middle, unit; zero where it drains nowhere) and its weight.
	 *  Returns how many (0 where the model has none). For the small valleys the field cuts between the rivers. */
	int32 DrainageAbout(const FVector& Dir, FVector OutMid[4], FVector OutWay[4], double OutWeight[4]) const;
	/** The middle of a river's course from a river cell (T 0) to the cell it drains to (T 1), before its meanders: the cubic
	 *  WaterAt runs it along, through the cell it comes from (its largest inflow) and the one it goes on to. A stream joining
	 *  a greater river comes over along the last of it to where that river's channel runs at the cell's middle (JoinShift,
	 *  JoinSpan). */
	FVector RiverPoint(int32 C, double T) const;
	/** Where a stream running into a greater river ends, from the next cell's middle (on the unit sphere; zero for any other
	 *  reach): the greater river's channel there, wound off its course as WaterAt winds it (JoinWindCm). */
	FVector JoinShift(int32 C) const;
	/** How far that river's channel winds off its course there (RiverWinds; 0 for any other reach). Not into a lake, nor out
	 *  of one (the carve reads a lake's outflow's course for its lip). */
	double JoinWindCm(int32 C) const;
	/** How much of its reach a stream comes over to JoinShift along, Shift its JoinShift: whole eighths, so WaterAt's straight
	 *  pieces of its course run on the way over, as many as turn it no more than a quarter of its way across (14 degrees),
	 *  one to four; 0 without one. */
	double JoinSpan(int32 C, const FVector& Shift) const;
	/** How much of JoinShift a stream's course has come over at T along its reach, over the last Span of it (JoinSpan):
	 *  none before, all at its end, evenly between. */
	static double JoinRamp(double T, double Span) { return Span > 0.0 ? FMath::Clamp((T - (1.0 - Span)) / Span, 0.0, 1.0) : 0.0; }
	/** The cell a cell's largest inflow comes from, or -1 (a source). */
	int32 UpOf(int32 C) const;
	/** Remakes WaterNear, UpK and the river cells' bits from the rest, after erosion or a model read back (keeping the
	 *  rivers' records where there is one for each river cell, and letting them go where not); and, but for a model read
	 *  back (bLevelLakes false), sets each lake at one level, a closed lake apart from an open one beside it (by LakeKind,
	 *  which the disk does not keep: its levels are kept as they were set). */
	void UpdateWater(bool bLevelLakes = true);
	/** Remakes RiverRises from the river cells' levels as they stand (UpdateWater does; the carve, once it has lowered them,
	 *  so the floors it fits streams to are those WaterAt draws). */
	void UpdateRises();
	/** How much of its estuary a river cell's reach has at T along it (1 at its mouth, falling off up its funnel; 0 without
	 *  one), and the mouth's record it is by (0: none). ReachCm and NextReachCm: how long its reach and the next one's are. */
	double EstuaryAt(int32 C, double T, double ReachCm, double NextReachCm, uint32& OutRecord) const;
	/** Remakes RiverWinds from the river cells' levels, heights over their bases and falls as they stand (UpdateWater does;
	 *  the carve, once it has lowered them, with the falls it keeps, FallWordOf, before its record of them is made), less where
	 *  a reach's channel is straightened at its start for its mouth's shape or its estuary; and marks the cells a stream's
	 *  valley reaches past its own ring for its end lying off the cell's middle (LandWideBit: marks only added, so
	 *  UpdateWater last, for them as a model read back has them). */
	void UpdateWinds(TFunctionRef<uint32(int32)> FallWordOf);
	void UpdateWinds() { UpdateWinds([this](int32 X) { return RiverFall(X); }); }
	/** Keeps the mouths' records and shapes only where each is a river cell's and each shape whole (letting all go where
	 *  one is not), and marks the cells each shape lies over in WaterNear and MouthNearCell: UpdateWater does, and the carve
	 *  once it has made them. */
	void MarkMouths();
	/** A mouth's index in MouthCells (-1: not a mouth), and its shape read out (false: none). */
	int32 MouthIndex(int32 C) const;
	bool DeltaShape(int32 I, struct FLandDeltaShape& Out) const;
	/** The middle of what a mouth's delta built and how far it reaches from where its river meets the coast, from the fields
	 *  MarkMouths made (cheap: no shape read out); false where it built nothing. */
	bool DeltaMiddle(int32 I, FVector& OutAt, double& OutReachCm) const;
	/** Where a mouth's shape lies: its middle (where its course meets the coast, or ends short of it, by its record) and its
	 *  axes there, the way its river runs and across it to the left. */
	void DeltaFrame(int32 C, uint32 Record, FVector& OutO, FVector& OutEx, FVector& OutEy) const;
	/** Where along a mouth's course its shape's first channel takes its river on (600 m past where its course meets the
	 *  coast, or its course's end where that is nearer, or it ends short of the sea): the river's own channel ends there. */
	double TrunkT(int32 C, uint32 Record) const;
	/** A river cell's record (RiverKnots), or false where it has none. */
	bool RiverRecord(int32 C, uint64& OutRecord) const;
	/** A river's level from cell C (T 0) to R, the cell it drains to (T 1), cm: by its record, or straight from Surface[C]
	 *  to Surface[R] where it has none. */
	double RiverLevelAt(int32 C, int32 R, double T) const;
	/** Whether a river's water stands over the land it crosses somewhere, so the land is filled up under it (its record
	 *  gives the fill's side a slope of its own). */
	bool RiverHeld(int32 C) const;
	/** A record's level at T from A (T 0) to B (T 1), and its fill's side slope. */
	static double RecordLevel(uint64 Record, double A, double B, double T, uint32 Fall = 0, double FallHalfT = 0.0, double ReachCm = 0.0);
	/** In the piece a river falls in, at U of it (0..1), from its upper knot Top down to its lower knot Bot, falling at Uf
	 *  to Under (Top less its fall's height, HfCm): at Top to just above Uf, falling over about its water's width there
	 *  (FallHalfT of its reach, ReachCm), one under 10 m spread out to 1 in 3, and on down from Under to Bot: RecordLevel's,
	 *  in its shares of the reach's fall. */
	static double FallPieceLevel(double Top, double Under, double Bot, double U, double Uf, double FallHalfT, double HfCm, double ReachCm);
	/** How long a river cell's reach is, cm: from its middle to the cell it drains to's. */
	double RiverReachCm(int32 C) const;
	/** A river cell's fall (RiverFalls; 0: none), and half the way its water falls over, as a share of its
	 *  reach (half its width, and 10 m at the least). */
	uint32 RiverFall(int32 C) const;
	/** A river cell's bend (RiverBends; 0: none), and how far a bend takes its course to its left at T, as a share of its
	 *  reach (none within 15% of either end, fading in to 35%). */
	uint32 RiverBend(int32 C) const;
	/** How many straight pieces WaterAt reads a river cell's course in (CoursePieces): past either end of it, its way on is its
	 *  first or last piece's. Final once the mouths are marked: the carve, before them, reads a mouth that will end in a shape
	 *  of its own as one that will not (8 pieces unless it bends), though only past its upper end, as its lower is the sea's. */
	int32 RiverCoursePieces(int32 C) const;
	/** 32 pieces where a course bends or ends in its own mouth's shape, else 8. */
	static int32 CoursePieces(uint32 Bend, bool bOwnShape) { return Bend != 0 || bOwnShape ? 32 : 8; }
	static double BendOffset(uint32 Bend, double T);
	/** A river cell's stem (RiverStems; 0 where it has none). */
	uint16 RiverStem(int32 C) const;
	/** How far the land beside a river cell's reach stands over its water at T along it, on its left or right, cm
	 *  (RiverGorges): its own reach's, toward the one it runs into (where that is a river's), 0 where it has none. */
	double RiverGorgeOverCm(int32 C, double T, bool bLeft) const;
	/** How hard the rock is under a river cell's reach at T along it (FRockTraits::Hardness): its own cell's, toward the
	 *  next river cell's; 0.5 without rock. */
	float RiverHardness(int32 C, double T) const;
	/** How high a river cell's reach runs over its base level at T along it, cm (RiverRises): its own cell's, toward the next
	 *  river cell's; 0 off the rivers. */
	double RiverRiseCm(int32 C, double T) const;
	/**
	 * How far a river's channel winds off its course at T along reach C, cm to its left (WaterAt's meanders: SlonkLand::
	 * RiverMeanderCm, by how much of them it has there: its flatness, MeanderFlatness; none within ten widths of a reach's end
	 * into a river it is not the main stem of, nor within a twentieth of its reach of a fall, fading in to three twentieths).
	 * But for its mouth's shape and its estuary's funnel, which straighten it further: the carve reads it before it makes
	 * them. WidthCm its width there, Fall its fall, FallWord its reach's fall (RiverFalls'; 0 none). And how far a gorge's
	 * walls follow its channel there (OutFollow: 1 along its reach, 0 at its cells' middles, over ten widths).
	 */
	double RiverMeanderCm(int32 C, double T, double WidthCm, double Fall, uint32 FallWord, double* OutFollow = nullptr) const;
	double RiverFallHalfT(int32 C) const;
	/** A river cell's mouth record (MouthRecords; 0: none). */
	uint32 MouthOf(int32 C) const;
	/** Where a river cell's reach runs to: its outlet where it runs out to the sea (MouthOutlets), else the middle of the
	 *  cell it drains to. */
	FVector NextPoint(int32 C) const;
	static double RecordFillSlope(uint64 Record);
	/** The cell a river cell's valley has its reach by, cm: its own, or on cells finer than FErosionSettings::CellsFor's, for a
	 *  great river or one held high over its land, wider, up to those. */
	double ValleyCellCm(int32 C) const;
	/** A lake's share of the four points of its shore about a direction (bilinear: where it passes LakeEdge, its water
	 *  stands over land under its level; without shores, of the four lake cells), the level of the lake weighing most there,
	 *  and the sea's cells' share of the four cells; and of the lake's share, a salt pan's and a salt lake's (ShoreKinds). */
	double LakeMaskAt(const FVector& Dir, double* OutLevelCm = nullptr, double* OutSeaShare = nullptr, double* OutPanShare = nullptr, double* OutSaltLakeShare = nullptr) const;
	/** How near a closed basin's water (a salt lake's, a salt pan's) a direction lies, 0..1: whole within a step of its shore's
	 *  points (ShoreSub to a cell's edge), none past three; and that basin's level. Without shores, of the lake cells about
	 *  it, whole within a cell of their middles, none past two. Quick where none is about. Of two basins about at different
	 *  levels, the one whose salt reaches furthest up the ground there (GroundCm: its height, as near as the model reads
	 *  it): the nearer may be the lower, its salt given out at this height, where the higher's still lies. */
	double ClosedBasinNearAt(const FVector& Dir, double GroundCm, double& OutLevelCm) const;
	/** How near any lake's water a direction lies, 0..1, as ClosedBasinNearAt (whole within a step of its shore's points,
	 *  none past three; without shores, whole within half a cell of its cells' middles, none past a cell and a half), and
	 *  the nearest's level. */
	double LakeNearAt(const FVector& Dir, double& OutLevelCm) const;
	/** A cut into the land there (CutCm, under 0), held by the lakes near (LakeNearAt's): toward taking the land (GroundCm) no
	 *  further than half its height from a lake's level, over it or under, by how near that lake is; the strongest hold. */
	double LakeHeldCut(const FVector& Dir, double GroundCm, double CutCm) const;
	/** How far down what lies tens of metres off the hillside may take the ground there (FLandWater::LowerCm, as the rivers about it
	 *  leave it: LowerCm), by the lakes near as well: half its height over each one's level, as near as LakeNearAt has it, and
	 *  FLandWater::FreeCm past that; free again on ground well under the level, down the far side of what holds the lake. */
	double LakeLowerCm(const FVector& Dir, double GroundCm, double LowerCm) const;
	/** How salt a closed basin leaves the ground over its level (by its nearness, BasinNear): all of it to 4 m over, none
	 *  past 12 m. */
	static double BasinSaltOver(double OverCm) { return 1.0 - FMath::SmoothStep(400.0, 1200.0, OverCm); }
};

/** How a world's land is worn (SlonkLand::Erode). */
struct FErosionSettings
{
	/** The cells on a face's edge the settings in cells are for: a model of finer cells wears as this one would, its channels
	 *  starting on as much land and its slopes creeping as far. */
	static constexpr int32 CellsFor = 512;
	/** Passes of the wear, and how much each cuts: a channel's fall toward the cell it drains to, per pass, as a share
	 *  of the drop, is Rate x its rock's softness x its solvent's strength x sqrt(its flow in cells). */
	int32 Passes = 40;
	float Rate = 0.012f;
	/** How fast its slopes creep (a share of the difference from its neighbours' mean, per pass), filling the hollows and
	 *  softening the banks (a glacier's valley three times as fast). */
	float Creep = 0.004f;
	/** How much water gathers before a channel starts, in cells' worth of the world's rain: above it rivers cut, below it
	 *  only the slopes creep (a ridge keeps its height). */
	float ChannelStart = 3.f;
	/** The most the wear may lower a place below where the field put it, as a share of the world's relief. */
	float MaxCut = 0.35f;
	/** Whether the rivers' levels are then brought down onto the land they cross (SlonkLand::CarveRivers): the cells'
	 *  levels are the land's at their middles, and between them the land dips below a straight fall. */
	bool bCarveRivers = true;
	/** Whether a lake that stands over the land its water would run out across (between the cells, where the model does
	 *  not see) is let down to its lip there first (SlonkLand::LakeSills): its water then runs out there, and the cells of
	 *  it left shallower than a metre are land its river crosses. */
	bool bLowerLakes = true;
	/** Whether a lake the air takes more from than its water brings is closed (its basin has no outlet): its water let down
	 *  to where what flows in (its catchment's rain) and what its surface gives the air (more where it is warm and dry)
	 *  balance, a salt lake; or where that leaves little water, a salt pan, a flat crust at the level twice that inflow
	 *  would reach. Its basin then drains into it, and none of its water runs on. (FLandModel::LakeKind.) */
	bool bCloseBasins = true;
	/** How much faster a lake's way out wears than a river elsewhere would (the OutletCells cells, of CellsFor's, from its lip on down: its
	 *  lip alone, as the river checks hold best), as long as the lake runs out at all: its whole river runs over its lip,
	 *  in floods as well, and its rim gives way. A bowl among a range's ridges, whose way out runs down the range's flank,
	 *  drains; a basin whose river leaves over a plain keeps its lake. 1: no faster, as worlds are made: 6 with bLakeBeds
	 *  drains a quarter of an Earth's lakes, but on some worlds sends a river where it stands over its land or cuts a
	 *  wall in it. */
	float OutletWear = 1.f;
	int32 OutletCells = 1;
	/** Whether the lakes the wear let out leave their beds: a plain at the level each stood at as it drained, falling
	 *  BedFall (m) a cell of CellsFor's to where its water ran out (FLandModel::BedBits), over which what draws the land buries its finer
	 *  hills, rather than the field's bowl under it, whose hills a river crossing it would cut its floodplain through. */
	bool bLakeBeds = false;
	float BedFall = 2.f;
	/** Whether a lake's way out notched down to its lip leaves a higher lake beside it standing (FLakeSillsWays::bHoldHigher). */
	bool bHoldHigherLakes = false;
	/** Whether a closed lake over its lip on the land finer than its cells is balanced again under that lip (its water where
	 *  what flows in and what the air takes balance under it, a pan's crust no higher), and opened only where what flows in
	 *  would still brim over it. */
	bool bClosedUnderFineLips = true;
	/** Whether rivers run in gorges where the land beside stands well over them (FLandModel::bGorges; the lab's switch). */
	bool bGorges = true;
	/** Whether falls have plunge pools at their feet (FLandModel::bFallPools; the lab's switch). */
	bool bFallPools = true;

	/** How a model of N cells on a face's edge is worn. From twice CellsFor on, twice as long and four times as hard in all,
	 *  and deeper: rivers whose valleys the cells see drain their lakes by it and keep to them (over eight worlds, 12.6% of
	 *  their reaches cut 200 m and more through land on their way, against 21% in CellsFor, and 4.5% of the land is under
	 *  lakes, against 7.7%). In CellsFor the same wear cuts more of them through land the cells do not see (28%). */
	static FErosionSettings For(int32 N)
	{
		FErosionSettings S;
		if (N >= 2 * CellsFor) { S.Passes = 80; S.Rate = 0.024f; S.MaxCut = 0.6f; }
		return S;
	}
};

/** How SlonkLand::LakeSills notches the lakes' ways out. */
struct FLakeSillsWays
{
	/** A cell beside a higher lake, or under a higher lake's shallow water, notched no lower than that lake may stand: its
	 *  level, or where it stands over its own lip, just under that. A lower lake whose way out must cross there comes down
	 *  only so far, rather than letting the higher one out under its lip (or, through its spill, all of its water). */
	bool bHoldHigher = false;
};

/** What SlonkLand::LakeSills did (the lab's): the higher lakes a lower one's way out was notched beside, under what they may
 *  stand (let out under their own lips); and the lower lakes a notch was held over that for. And for each closed lake over
 *  its lip, in OutClosed's order: its lip (cm). */
struct FLakeSillsReport
{
	int32 LetOut = 0, Held = 0;
	TArray<float> ClosedLipCm;
};

namespace SlonkLand
{
	SLONK_API const FRockTraits& Traits(ERock R);
	/** The steepest a valley's side is eased to where the hills stand over its river (rise over run): a gorge's are steeper
	 *  (GorgeShape). */
	constexpr double ValleySlope = 0.35;
	/**
	 * A river's valley where the land beside it stands well over its water: a gorge, where it has cut down through high land
	 * and had no room to lay a floodplain. As the land stands over its level (OverCm) from a tenth of its floodplain's width
	 * (eight widths and 200 m, WidthCm its width) to two fifths of it, its flat floor narrows from PlainCm (its half-width
	 * where the land beside is low) to its banks and half its width again (15 m at the least, more as its walls are steeper,
	 * so they rise from its banks), and its walls steepen from a valley's
	 * (1 in 0.35) to as steep as its rock stands in a gorge (Hardness, FRockTraits: 1 in 0.45 for shale to 0.85 for granite).
	 * Returns how much of a gorge it is (0..1), its floor's half-width there and its walls' slope. HoldCm: how much further its
	 * floor must reach in a gorge (where its channel winds off its course and its walls do not follow it).
	 */
	SLONK_API double GorgeShape(double PlainCm, double WidthCm, double OverCm, float Hardness, double& OutPlainCm, double& OutSlope, double HoldCm = 0.0);
	/** How much of a reach's left side's gorge a place has against its right's (RiverGorges: 1 all the left's): beside its
	 *  course, the side it lies on, by SignedCm (from its channel, 0 and more its left); past either end of it, OffCm from
	 *  that end and BeyondCm past it along its way, the two by how far to either side of its line run on it lies, so that
	 *  line is no edge between them. */
	SLONK_API double GorgeLean(double SignedCm, double OffCm, double BeyondCm);
	/** How much wider or narrower a valley's floor is than its rule here (FLandModel::WaterAt reads its floors by it): 1, give or
	 *  take about a sixth, wandering over a few kilometres. Dir a direction from the world's middle. */
	SLONK_API double FloorWander(const FVector& Dir, double RadiusCm);
	/** How far a river's flat floor reaches to a side of its middle, cm: its whole floodplain (eight widths and 200 m) where
	 *  it runs gently (1 in 2000 and less) over soft rock near its base level, less of it as it steepens (none from 1 in 200:
	 *  a V-shaped valley, its walls rising from its banks, 30 m or its width past them), as its rock is harder
	 *  (granite's leaving three tenths of it) and as it runs higher over its base level (RiseCm, FLandModel::RiverRiseCm: a
	 *  young river still cutting down, from 400 m, keeping two fifths of it from 2.5 km): a floodplain is what a river has
	 *  had the time and the soft ground to widen, not what every river has. (Where the land beside stands well over it,
	 *  still narrower: GorgeShape.) */
	SLONK_API double ValleyFloorCm(double WidthCm, double Fall, float Hardness, double RiseCm);
	/** How much of a gently running river's floodplain its rock and its age leave it (ValleyFloorCm), and so how widely it
	 *  winds (WaterAt's meanders): 1 on soft rock near its base level, three tenths on granite, two fifths 2.5 km and more
	 *  over its base; 1 with GPlainsByRock off. */
	SLONK_API double PlainShare(float Hardness, double RiseCm);
	/** How much of its full meanders a river has where it falls Fall (1 in 5000 and less: all; none from 1 in 500), its rock
	 *  is as hard as Hardness and it runs RiseCm over its base level (PlainShare). */
	SLONK_API double MeanderFlatness(double Fall, float Hardness, double RiseCm);
	/** WaterAt's meanders at a point OnCourse of a river's course (a direction from the world's middle), cm to its left: a
	 *  wander about its curve of up to two widths and two fifths, eleven widths long, on a longer swing of up to three widths,
	 *  forty widths long, WidthCm its width, each times Share (MeanderFlatness and its fades). */
	SLONK_API double RiverMeanderCm(const FVector& OnCourse, double RadiusCm, double WidthCm, double Share);
	/** How much of its meanders a river has at T along the reach its mouth's shape takes over at TrunkT (coming straight to
	 *  there over its last ten widths), and in an estuary's funnel, by its share of it (FLandModel::EstuaryAt). */
	SLONK_API double MouthEndFade(double TrunkT, double WidthCm, double ReachCm, double T);
	SLONK_API double InFunnelFade(double Estuary);
	/**
	 * How far a place is from the middle of a reach's channel, which winds WindCm off its course (to its left): beside the
	 * course (BeyondCm 0), LatCm to its left; past either end of it, BeyondCm on along its last straight piece, from where
	 * the channel ends there. Not from the course's end less the winding, which would draw the channel on round the end in a
	 * ring; but round the outside of a turn, as far as the way through the cell's middle that it shares with the reach it
	 * meets there, Turn the angle to that from its last piece's (to the left at its start, to the right at its end): the two
	 * reaches' channels come round to the same place, so the river runs on unbroken between them.
	 */
	SLONK_API double ChannelAcrossCm(double BeyondCm, double LatCm, double WindCm, double Turn);
	/** Whether a fall 10 m and more high drops over a face a quarter as long as it is high (8 m at the least, and never
	 *  longer than its river's width), rather than over its river's width: a sheer fall, not a ramp. The labs' switch
	 *  ("sheer=0"); on by default. */
	SLONK_API extern bool GSheerFalls;
	/** Whether a river's floor narrows on hard rock and high over its base level (ValleyFloorCm), as well as as it steepens;
	 *  the labs' switch ("plains=0": by its steepness alone, as it was). On by default. */
	SLONK_API extern bool GPlainsByRock;
	/** Whether the land left standing beside a river below a fall comes down to its water no steeper than its rock stands,
	 *  rather than sheer; the labs' switch ("cliffs=1"). Off by default: the notch it cuts back into a scarp has a head
	 *  standing across the valley as a wall the land has not (walls beside falls 0.10% -> 1.35% of places over four worlds,
	 *  the worst 9 -> 216 m), where the slot as wide as the river below a fall is a gorge's own shape. */
	SLONK_API extern bool GFallCliffs;
	SLONK_API const TCHAR* CrustName(ECrust C);
	/** A world's crust by its kind (and a moon's by its moon's kind), as APlanetBody::MakeTerrainParams gives it. */
	SLONK_API ECrust CrustFor(EPlanetArchetype Archetype, EMoonKind MoonKind);
	/** The rock at a direction from the land's structure there (S, SlonkTerrain::SampleStructure) and the world's crust
	 *  (P.Crust): where its ranges, plateaus, coasts, basins and sea floors are, broken into provinces by noise of its own. */
	SLONK_API ERock RockAt(const FPlanetTerrainParams& P, const FVector& Dir, const FPlanetTerrainSample& S);
	/** A world's land model, N cells on a face's edge: its rock read from the structure at each cell (at the cell's own
	 *  scale), its change 0 everywhere, its rain from its winds (MakeRain). Off the game thread, in parallel. */
	SLONK_API TSharedRef<FLandModel, ESPMode::ThreadSafe> Build(const FPlanetTerrainParams& P, int32 N);
	/**
	 * The rain the world's winds bring its land (FLandModel::Rain), from its structure's heights as baked (Ground0), and
	 * the wetness it wears with (Wet) times it. At each point of the map the prevailing wind at the ground (RainWindAt) is
	 * followed back upwind some 2,500 km on an Earth, along five ways fanned 24 degrees either side of it (the wind wanders),
	 * and the air's moisture carried down each: filled again over the sea, a little lost over each stretch of land (an
	 * e-fold in 6,000 km), and held under what air lifted to the land's height can keep (an e-fold in 3 km), so a range takes
	 * the rain out of the air crossing it. What reaches the point, times how near it is to what air at the point's height
	 * holds (air come down off a range rains little), raised up to 1.6 times on a slope rising into the wind (for a rise of
	 * 1.5 km over a step of the map), and more where the circulation's air rises and less where it sinks
	 * (SlonkWeather::RisingAt, 1.6 times to 0.4), is its rain, softened over some 80 km. Over the land its median is made 1:
	 * the land's typical place keeps the field's rain, windward coasts and the rising air's bands wetter, the lee of ranges,
	 * the subtropics and the far inland drier. None where no winds are laid out (P.WindCells 0 on a world that turns, an
	 * airless or a dry world).
	 */
	SLONK_API void MakeRain(const FPlanetTerrainParams& P, FLandModel& M);
	/** The prevailing wind at the ground that brings a world's rain (MakeRain's): its circulation's, as the weather lays it
	 *  out without storms (SlonkWeather::WindAt; a jet's core is about 1), or on a world held to its star the inflow at
	 *  the ground toward the star. Zero where no winds are laid out. */
	SLONK_API FVector RainWindAt(const FPlanetTerrainParams& P, const FVector& Dir);
	/** The share of a world's land of each rock (sampled on a Fibonacci sphere of Samples points; the sea floor left
	 *  out), for the scanner. */
	SLONK_API void RockShares(const FPlanetTerrainParams& P, int32 Samples, float OutShares[(int32)ERock::Count]);
	/** How hard a world's solvent wears its land, 0..1.5: water 1; ammonia and methane less (but methane cuts ice, a
	 *  Titan's bedrock, as water cuts rock); sulphuric acid more, dissolving what will; molten rock and none, 0 (a lava
	 *  world's channels are lava's, not rain's, and a dry world has only wind). Airless worlds, 0. */
	SLONK_API float SolventStrength(const FPlanetTerrainParams& P, ERock Rock);
	/** Whether anything wears a world's land: a solvent that does (SolventStrength), under air. A world nothing wears
	 *  keeps the land the field makes, and is given no model. */
	SLONK_API bool Wears(const FPlanetTerrainParams& P);
	/** Wears a world's land model as its water would over a long time: each pass the rain gathers down the land (each
	 *  cell draining to its steepest neighbour over the land with its hollows filled, so all of it reaches the sea or a
	 *  lake), channels cut down toward where they drain as fast as their flow, rock and solvent allow (an implicit stream
	 *  power law, so a big river grades its whole valley), glaciers above the snowline cut and widen, and slopes creep
	 *  into the hollows. A river's mouth is graded to the sea's surface, and no land that stood above the sea is worn
	 *  below it; the sea floor stays as it was. Leaves the change in Delta (and its Mips), and the rivers' flow and the
	 *  lakes in Flow and Lake: both empty on a world nothing wears, which is left as it was. Off the game thread;
	 *  deterministic. */
	SLONK_API void Erode(FLandModel& M, const FPlanetTerrainParams& P, const FErosionSettings& S);
	inline void Erode(FLandModel& M, const FPlanetTerrainParams& P) { Erode(M, P, FErosionSettings::For(M.N)); }
	/** The cells on a face's edge of a world's model in the game (slonk.Land.Cells' default), and so in the tests and the
	 *  lab: about 10 km on an Earth, the rivers' valleys through its ranges seen (over eight worlds, 6% of their reaches cut
	 *  200 m and more through land on their way, against 14% at 512). */
	constexpr int32 GameCells = 1024;
	/**
	 * Brings a worn model's rivers down onto the land they cross (Erode does this last, unless its settings say not):
	 * the land without its water is read along each river's course about every 500 m, and across its floodplain, and each
	 * river's level is lowered to lie on it, carried down the rivers so that none rises again downstream; each reach keeps
	 * its fall as eight straight pieces under the land (RiverKnots), one of them with a fall in it where the land drops
	 * away under its course (RiverFalls), and its cell's level (Surface) is lowered with it. Last, where a river runs out
	 * into the sea, how far the sediment it brings has built a delta out into it (MouthCells, MouthRecords).
	 * Lakes keep their levels: a river runs out of one at its level as far as the cell it spills to, and into one no lower
	 * than it, and where its water must so stand over the land, the land is filled up under it with a gentle side sized to
	 * reach the land within its valley. Off the game thread; deterministic.
	 */
	SLONK_API void CarveRivers(FLandModel& M, const FPlanetTerrainParams& P);
	/**
	 * Where a worn model's lakes stand over the land their water would run out across (the model's cells see a lake's
	 * hollow, and between them the land it spills over dips lower): each lake flooded over the land without its water at
	 * its shore's points (FLandModel::ShoreSub to a cell's edge), rising from its deep water and reading on into each cell
	 * its water reaches, until it first runs out into the sea or a cell whose water stands lower: its lip, the highest land
	 * on the lowest way out. Where the lake stands a quarter metre and more over its lip, the cells that way out crosses are
	 * notched down to it in InOutNotchM (m, per cell: the ground the water's flood reads, lowered there). Returns how many
	 * lakes stand over their lips, and in OutClosed the cells of the closed ones that do (LakeKind). A cell a higher lake
	 * spills to is notched only where bThroughSpills, as that lake then runs out lower too, or drains. (Erode floods the land
	 * again with the notches, and again, until none does.) The points read are kept in Points. Ways: how (FLakeSillsWays; none:
	 * as it always has); Report: what it did (the lab's).
	 */
	SLONK_API int32 LakeSills(const FLandModel& M, const FPlanetTerrainParams& P, TArray<float>& InOutNotchM, FLandShorePoints& Points, TArray<int32>* OutClosed = nullptr, bool bThroughSpills = false,
		const FLakeSillsWays* Ways = nullptr, FLakeSillsReport* Report = nullptr);
	/** Each lake's shore on the land finer than its cells (FLandModel::ShoreMasks): its water flooded at its level over its
	 *  shore's points from its own cells, as far as the land under it is joined, and no further than its lip. Erode does this
	 *  after letting its lakes down; the points already read are taken from Points. */
	SLONK_API void LakeShores(FLandModel& M, const FPlanetTerrainParams& P, FLandShorePoints& Points);
	/** Rounds a model's change, flow and lakes to the steps it is kept on disk in (its change a decimetre's, or coarser
	 *  where it is cut deeper; its flow a 1024th of a doubling; its lakes a decimetre's), so a model read back is the one
	 *  made. The wear does this itself. */
	SLONK_API void Quantize(FLandModel& M);
	/** What a world's model is made from, as one number: its land as the field makes it at a spread of places, what the
	 *  wear reads beside it, the grid, the wear's settings and the model's version. A model kept under it is the one the
	 *  world would make. */
	SLONK_API uint64 Fingerprint(const FPlanetTerrainParams& P, int32 N, const FErosionSettings& S);
	inline uint64 Fingerprint(const FPlanetTerrainParams& P, int32 N) { return Fingerprint(P, N, FErosionSettings::For(N)); }
	/** A worn model packed for the disk (LandCache.cpp), and read back: false where the bytes are not a model of that
	 *  fingerprint and this version. */
	SLONK_API void Pack(const FLandModel& M, uint64 Fingerprint, TArray<uint8>& Out);
	SLONK_API bool Unpack(const TArray<uint8>& In, uint64 Fingerprint, FLandModel& Out);
	/** Where a world's model is kept (Saved/LandCache/<fingerprint>.land, or in Dir); reading it back (and marking it visited),
	 *  and keeping one, letting go of the longest unvisited there past MaxBytes in all (0: no limit). */
	SLONK_API FString CachePath(uint64 Fingerprint, const FString& Dir = FString());
	SLONK_API bool LoadCached(uint64 Fingerprint, FLandModel& Out, const FString& Dir = FString());
	SLONK_API bool SaveCached(const FLandModel& M, uint64 Fingerprint, int64 MaxBytes, const FString& Dir = FString());
}
