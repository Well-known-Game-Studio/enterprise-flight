// Slonk - a world's worn land model kept on disk (LandModel.h): made once, the first time a player comes near the
// world, and read back on every visit after, so the land is worn from the first frame and its wear is never worked out
// twice.
//
// What is kept is what the wear made, at the steps the wear rounds it to (SlonkLand::Quantize), so a model read back is
// the one made, bit for bit: the rock, the change in 16-bit steps, the flow in 16-bit steps of its logarithm, the lakes'
// depth in decimetres, where each cell drains, the level its water stands at in quarter metres, each river's record of
// its fall (its eight pieces, as the shares of its fall less a straight fall's, its fill's slope, and where it falls over
// a scarp or a lake's lip), each lake's shore on the land finer than its cells (which cells it reaches, its points
// there, and its level), and each river mouth's outlet and shape (where it runs out to the sea, and the delta grown there:
// its square of cells and its channels, kept as they are: a few thousand, some megabytes at most). Each other array is differenced along the faces' rows (smooth land and the open sea leave runs of small numbers) and split into its bytes'
// planes, then compressed together (Oodle). Its name is the fingerprint of what made it (SlonkLand::Fingerprint), and
// the oldest are let go of past a size the game sets.

#include "LandModel.h"
#include "HAL/FileManager.h"
#include "Hash/CityHash.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryWriter.h"

namespace
{
	/** The model's own version: raised whenever the rock's rules, the wear or this format change, so a model kept by an
	 *  older game is made again rather than read. */
	constexpr uint32 LandCacheVersion = 40;
	constexpr uint32 LandCacheMagic = 0x4D4C4C53;	// "SLLM"

	/** The flow's steps: a 1024th of a doubling above a hundredth of a cell's rain. */
	FORCEINLINE uint16 LandFlowQ(float Flow) { return (uint16)FMath::Clamp(FMath::RoundToInt32(FMath::Log2(FMath::Max(Flow, 0.01f) / 0.01f) * 1024.f), 0, 65535); }
	FORCEINLINE float LandFlowOf(uint16 Q) { return 0.01f * FMath::Exp2(Q / 1024.f); }
	FORCEINLINE int16 LandDeltaQ(float Delta, float Step) { return (int16)FMath::Clamp(FMath::RoundToInt32(Delta / Step), -32767, 32767); }
	FORCEINLINE uint16 LandLakeQ(float LakeCm) { return (uint16)FMath::Clamp(FMath::RoundToInt32(LakeCm / 10.f), 0, 65535); }
	FORCEINLINE uint16 LandSurfaceQ(float SurfaceCm) { return (uint16)FMath::Clamp(FMath::RoundToInt32(SurfaceCm / 25.f), 0, 65535); }
	/** A river record's byte B (its level at B + 1 eighths along) on a straight fall: the share of its fall still to come. */
	FORCEINLINE uint8 LandStraightShare(int32 B) { return (uint8)FMath::RoundToInt32(255.0 * (7 - B) / 8.0); }

	/** 16-bit values differenced along each face's rows and split into a low-byte plane and a high-byte plane. */
	void LandPutPlanes(const TArray<uint16>& V, int32 N, TArray<uint8>& Out)
	{
		const int32 NC = V.Num(), Base = Out.Num();
		Out.AddUninitialized(NC * 2);
		for (int32 Row = 0; Row < NC / N; ++Row)
		{
			uint16 Prev = 0;
			for (int32 I = 0; I < N; ++I)
			{
				const int32 C = Row * N + I;
				const uint16 D = (uint16)(V[C] - Prev);
				Prev = V[C];
				Out[Base + C] = (uint8)(D & 0xFF);
				Out[Base + NC + C] = (uint8)(D >> 8);
			}
		}
	}
	bool LandGetPlanes(const uint8* In, int32 NC, int32 N, TArray<uint16>& V)
	{
		V.SetNumUninitialized(NC);
		for (int32 Row = 0; Row < NC / N; ++Row)
		{
			uint16 Prev = 0;
			for (int32 I = 0; I < N; ++I)
			{
				const int32 C = Row * N + I;
				Prev = (uint16)(Prev + (uint16)(In[C] | (In[NC + C] << 8)));
				V[C] = Prev;
			}
		}
		return true;
	}

	struct FLandCacheHeader
	{
		uint32 Magic = LandCacheMagic;
		uint32 Version = LandCacheVersion;
		uint64 Fingerprint = 0;
		int32 N = 0;
		float DeltaStep = 10.f;
		double RadiusCm = 0.0;
		int32 RawSize = 0;
		int32 PackedSize = 0;
		/** The cells' bytes' own hash, before packing, seeded with the header's other fields: a broken file (its cells or
		 *  how they are to be read) is not read as land. */
		uint64 RawHash = 0;
	};

	// (The layout the tests break on purpose: the step at 20, the hash at 40.)
	static_assert(sizeof(FLandCacheHeader) == 48 && offsetof(FLandCacheHeader, DeltaStep) == 20 && offsetof(FLandCacheHeader, RawHash) == 40, "the land cache's header layout");
	/** The cells' hash, seeded with what the header says of them. */
	uint64 LandRawHash(const FLandCacheHeader& Hd, const TArray<uint8>& Raw)
	{
		const double Head[] = { (double)Hd.Magic, (double)Hd.Version, (double)Hd.Fingerprint, (double)Hd.N, (double)Hd.DeltaStep, Hd.RadiusCm, (double)Hd.RawSize };
		const uint64 Seed = CityHash64((const char*)Head, sizeof(Head)) ^ Hd.Fingerprint;
		return CityHash64WithSeed((const char*)Raw.GetData(), (uint32)Raw.Num(), Seed);
	}
}

void SlonkLand::Quantize(FLandModel& M)
{
	if (!M.IsValid()) { return; }
	// The change's step: a decimetre, or coarser where the land is cut deeper than 16 bits of decimetres reach.
	float MaxAbs = 0.f;
	for (const float D : M.Delta) { MaxAbs = FMath::Max(MaxAbs, FMath::Abs(D)); }
	M.DeltaStep = FMath::Max(10.f, FMath::CeilToFloat(MaxAbs / 32000.f));
	for (float& D : M.Delta) { D = (float)LandDeltaQ(D, M.DeltaStep) * M.DeltaStep; }
	for (float& F : M.Flow) { F = LandFlowOf(LandFlowQ(F)); }
	for (float& L : M.Lake) { L = (float)LandLakeQ(L) * 10.f; }
	for (float& S : M.Surface) { S = (float)LandSurfaceQ(S) * 25.f; }
	for (float& B : M.BedLevels) { B = (float)LandSurfaceQ(B) * 25.f; }
}

uint64 SlonkLand::Fingerprint(const FPlanetTerrainParams& P, int32 N, const FErosionSettings& S)
{
	// What the model is made from: every setting of the world's land (the params, all of them but the model itself), the
	// field's own version (SlonkTerrain::FieldVersion, raised with any change to the field's code), the land as the field
	// makes it read at a spread of places (its height, wet, ice, rock and warmth there: a last check that the field makes
	// the land the settings say), the grid, the wear's settings and the model's version.
	FPlanetTerrainParams Bare = P;
	Bare.Land.Reset();
	// (As the model is built: without the small valleys and the ranges' gullies.)
	Bare.bSmallValleys = false;
	TArray<uint8> Buf;
	FMemoryWriter W(Buf);
	uint32 Version = LandCacheVersion, Field = SlonkTerrain::FieldVersion;
	int32 Cells = N, Passes = S.Passes;
	float Rate = S.Rate, Creep = S.Creep, Start = S.ChannelStart, MaxCut = S.MaxCut, OutletWear = S.OutletWear, BedFall = S.BedFall;
	int32 OutletCells = S.OutletCells;
	uint8 Carve = S.bCarveRivers ? 1 : 0, Lower = S.bLowerLakes ? 1 : 0, Close = S.bCloseBasins ? 1 : 0, Beds = S.bLakeBeds ? 1 : 0;
	W << Version << Field << Cells << Passes << Rate << Creep << Start << MaxCut << Carve << Lower << Close << OutletWear << OutletCells << Beds << BedFall;
	// (Each setting by name: one added to the params is to be added here too, as the params say beside their fields.)
	FVector Seed = Bare.Seed, Axis = Bare.ClimateAxis;
	double Radius = Bare.RadiusCm, Relief = Bare.ReliefCm, Ocean = Bare.OceanDepthCm, CanyonDepth = Bare.CanyonDepthCm, CanyonWidth = Bare.CanyonWidthCm, Snow = Bare.SnowlineCm;
	float Floats[] = { Bare.SeaLevel, Bare.ContinentScale, Bare.Mountains, Bare.MountainHeight, Bare.Canyons, Bare.Strata, Bare.Craters, Bare.CraterScale,
		Bare.Maria, Bare.Lineae, Bare.IceCapStart, Bare.Moisture, Bare.WarmthN, Bare.DayN, Bare.TermN, Bare.NightN, Bare.NightWidth, Bare.GeoStrength };
	uint8 Bytes[] = { (uint8)Bare.bLava, (uint8)Bare.bAirless, (uint8)Bare.Climate, (uint8)Bare.Geology, (uint8)Bare.bBareSphere, Bare.Crust, Bare.Solvent };
	int32 WindCells = Bare.WindCells;
	float WindSense = Bare.WindSense;
	uint8 RainWinds = Bare.bRainWinds ? 1 : 0;
	W << Seed << Axis << Radius << Relief << Ocean << CanyonDepth << CanyonWidth << Snow << WindCells << WindSense << RainWinds;
	for (float& F : Floats) { W << F; }
	for (uint8& B : Bytes) { W << B; }
	// (How a world without rain is worn, on such a world alone, so the models kept for the others stand.)
	// (And how a Titan's land is made, by a number of its own, raised with any change to that alone: PolarLie, PitsAt, what its air takes.)
	if (Bare.PolarSeas > 0.f) { float Polar = Bare.PolarSeas; uint32 Titan = 2; W << Polar << Titan; }
	// (And the cracks of a moon with plumes.)
	if (Bare.Plumes > 0.f) { float Plumes = Bare.Plumes; W << Plumes; }
	if (!Bare.bRained)
	{
		float Wear[] = { Bare.CraterDepth, Bare.Volcanic };
		double CraterMin = Bare.CraterMinCm;
		for (float& F : Wear) { W << F; }
		W << CraterMin;
	}
	const double CellCm = Bare.RadiusCm * UE_DOUBLE_PI / (2.0 * FMath::Max(N, 4));
	for (int32 i = 0; i < 96; ++i)
	{
		const double Z = 1.0 - 2.0 * (i + 0.5) / 96.0, Rxy = FMath::Sqrt(FMath::Max(0.0, 1.0 - Z * Z)), Phi = i * 2.399963229728653;
		const FVector D(Rxy * FMath::Cos(Phi), Rxy * FMath::Sin(Phi), Z);
		const FPlanetTerrainSample Sm = SlonkTerrain::SampleStructure(Bare, D, CellCm);
		double H = Sm.HeightCm, T = SlonkTerrain::TemperatureN(Bare, D, FMath::Max(Sm.HeightCm, 0.0));
		float Wet = Sm.Wet, Ice = Sm.Ice, Rk = Sm.Rock;
		uint8 Rock = (uint8)RockAt(Bare, D, Sm);
		W << H << T << Wet << Ice << Rk << Rock;
	}
	return CityHash64((const char*)Buf.GetData(), (uint32)Buf.Num());
}

void SlonkLand::Pack(const FLandModel& M, uint64 Fp, TArray<uint8>& Out)
{
	Out.Reset();
	if (!M.IsValid()) { return; }
	const int32 N = M.N, NC = 6 * N * N;
	TArray<uint8> Raw;
	Raw.Reserve(NC * 10);
	Raw.Append(M.Rock);
	TArray<uint16> V;
	V.SetNumUninitialized(NC);
	for (int32 C = 0; C < NC; ++C) { V[C] = (uint16)LandDeltaQ(M.Delta[C], M.DeltaStep); }
	LandPutPlanes(V, N, Raw);
	const bool bRivers = M.Flow.Num() == NC && M.Lake.Num() == NC && M.Down.Num() == NC && M.Surface.Num() == NC;
	if (bRivers)
	{
		for (int32 C = 0; C < NC; ++C) { V[C] = LandFlowQ(M.Flow[C]); }
		LandPutPlanes(V, N, Raw);
		for (int32 C = 0; C < NC; ++C) { V[C] = LandLakeQ(M.Lake[C]); }
		LandPutPlanes(V, N, Raw);
		Raw.Append(M.Down);
		for (int32 C = 0; C < NC; ++C) { V[C] = LandSurfaceQ(M.Surface[C]); }
		LandPutPlanes(V, N, Raw);
		// The rivers' records, a plane a byte: the shares of each one's fall less a straight fall's (a straight reach is
		// all zeros), and its fill's slope.
		const int32 NR = M.RiverKnots.Num();
		Raw.Append((const uint8*)&NR, sizeof(NR));
		const int32 Base = Raw.Num();
		Raw.AddUninitialized(8 * NR);
		for (int32 i = 0; i < NR; ++i)
		{
			const uint64 K = M.RiverKnots[i];
			for (int32 b = 0; b < 7; ++b) { Raw[Base + b * NR + i] = (uint8)(((K >> (8 * b)) & 0xFF) - LandStraightShare(b)); }
			Raw[Base + 7 * NR + i] = (uint8)((K >> 56) & 0xFF);
		}
		// Their falls, a plane a byte (none kept, none read).
		const int32 FBase = Raw.Num();
		Raw.AddZeroed(4 * NR);
		if (M.RiverFalls.Num() == NR)
		{
			for (int32 i = 0; i < NR; ++i) { for (int32 b = 0; b < 4; ++b) { Raw[FBase + b * NR + i] = (uint8)((M.RiverFalls[i] >> (8 * b)) & 0xFF); } }
		}
		// Their bends, a plane a byte (none kept, none read).
		const int32 BBase = Raw.Num();
		Raw.AddZeroed(4 * NR);
		if (M.RiverBends.Num() == NR)
		{
			for (int32 i = 0; i < NR; ++i) { for (int32 b = 0; b < 4; ++b) { Raw[BBase + b * NR + i] = (uint8)((M.RiverBends[i] >> (8 * b)) & 0xFF); } }
		}
		// Their gorges, a plane a byte (none kept, none read).
		const int32 GBase = Raw.Num();
		Raw.AddZeroed(2 * NR);
		if (M.RiverGorges.Num() == NR)
		{
			for (int32 i = 0; i < NR; ++i) { Raw[GBase + i] = (uint8)(M.RiverGorges[i] & 0xFF); Raw[GBase + NR + i] = (uint8)(M.RiverGorges[i] >> 8); }
		}
		// The lakes' shores, and the second lakes' where two reach one cell: which cells have one (a bit a cell), their
		// points (a plane a byte), their lake's level (in quarter metres, as the lakes' own are kept, a plane a byte) and its
		// kind (a closed basin's salt lake or pan, a plane; 0 for an open lake).
		const int32 NW = (NC + 63) / 64;
		auto PutShores = [&](bool bHave, const TArray<uint64>& Bits, const TArray<uint64>& Masks, const TArray<float>& Levels, const TArray<uint8>& Kinds)
		{
			const int32 NS = bHave ? Masks.Num() : 0;
			Raw.Append((const uint8*)&NS, sizeof(NS));
			if (NS == 0) { return; }
			const int32 B0 = Raw.Num();
			Raw.AddUninitialized(8 * NW + 11 * NS);
			for (int32 w = 0; w < NW; ++w) { for (int32 b = 0; b < 8; ++b) { Raw[B0 + b * NW + w] = (uint8)((Bits[w] >> (8 * b)) & 0xFF); } }
			const int32 B1 = B0 + 8 * NW;
			for (int32 i = 0; i < NS; ++i)
			{
				for (int32 b = 0; b < 8; ++b) { Raw[B1 + b * NS + i] = (uint8)((Masks[i] >> (8 * b)) & 0xFF); }
				const uint16 Lq = LandSurfaceQ(Levels[i]);
				Raw[B1 + 8 * NS + i] = (uint8)(Lq & 0xFF);
				Raw[B1 + 9 * NS + i] = (uint8)(Lq >> 8);
				Raw[B1 + 10 * NS + i] = Kinds.IsValidIndex(i) ? Kinds[i] : 0;
			}
		};
		PutShores(M.ShoreRank.Num() > 0, M.ShoreBits, M.ShoreMasks, M.ShoreLevels, M.ShoreKinds);
		PutShores(M.ShoreRank.Num() > 0 && M.ShoreRank2.Num() > 0, M.ShoreBits2, M.ShoreMasks2, M.ShoreLevels2, M.ShoreKinds2);
		// The lakes' beds: how many, which cells (a bit a cell, a plane a byte) and each one's plain's level (in quarter
		// metres, as the lakes' are kept, a plane a byte).
		{
			const int32 NBd = M.BedRank.Num() > 0 ? M.BedLevels.Num() : 0;
			Raw.Append((const uint8*)&NBd, sizeof(NBd));
			if (NBd > 0)
			{
				const int32 B0 = Raw.Num();
				Raw.AddUninitialized(8 * NW + 2 * NBd);
				for (int32 w = 0; w < NW; ++w) { for (int32 b = 0; b < 8; ++b) { Raw[B0 + b * NW + w] = (uint8)((M.BedBits[w] >> (8 * b)) & 0xFF); } }
				const int32 B1 = B0 + 8 * NW;
				for (int32 i = 0; i < NBd; ++i)
				{
					const uint16 Lq = LandSurfaceQ(M.BedLevels[i]);
					Raw[B1 + i] = (uint8)(Lq & 0xFF);
					Raw[B1 + NBd + i] = (uint8)(Lq >> 8);
				}
			}
		}
		// The rivers' mouths into the sea: how many, each one's cell, its record, its outlet and where its shape begins; and
		// the shapes' bytes, how many and they.
		const int32 NM = M.MouthCells.Num() == M.MouthRecords.Num() && M.MouthCells.Num() == M.MouthOutlets.Num() && M.MouthCells.Num() == M.MouthShapes.Num() ? M.MouthCells.Num() : 0;
		Raw.Append((const uint8*)&NM, sizeof(NM));
		if (NM > 0)
		{
			Raw.Append((const uint8*)M.MouthCells.GetData(), NM * sizeof(int32));
			Raw.Append((const uint8*)M.MouthRecords.GetData(), NM * sizeof(uint32));
			Raw.Append((const uint8*)M.MouthOutlets.GetData(), NM * sizeof(uint32));
			Raw.Append((const uint8*)M.MouthShapes.GetData(), NM * sizeof(int32));
		}
		const int32 NB = NM > 0 ? M.DeltaShapes.Num() : 0;
		Raw.Append((const uint8*)&NB, sizeof(NB));
		if (NB > 0) { Raw.Append(M.DeltaShapes.GetData(), NB); }
	}
	// The rain its winds bring (none where it lays out no winds), then how many points of it: last, so the rest is read
	// to where it begins.
	const int32 NRain = M.HasRain() ? M.Rain.Num() : 0;
	if (NRain > 0) { Raw.Append(M.Rain); }
	Raw.Append((const uint8*)&NRain, sizeof(NRain));
	FLandCacheHeader Hd;
	Hd.Fingerprint = Fp; Hd.N = N; Hd.DeltaStep = M.DeltaStep; Hd.RadiusCm = M.RadiusCm; Hd.RawSize = Raw.Num();
	Hd.RawHash = LandRawHash(Hd, Raw);
	int32 Bound = FCompression::CompressMemoryBound(NAME_Oodle, Raw.Num());
	Out.SetNumUninitialized(sizeof(FLandCacheHeader) + Bound);
	int32 Packed = Bound;
	if (!FCompression::CompressMemory(NAME_Oodle, Out.GetData() + sizeof(FLandCacheHeader), Packed, Raw.GetData(), Raw.Num(), COMPRESS_BiasSize))
	{
		Out.Reset();
		return;
	}
	Hd.PackedSize = Packed;
	FMemory::Memcpy(Out.GetData(), &Hd, sizeof(Hd));
	Out.SetNum(sizeof(FLandCacheHeader) + Packed);
}

bool SlonkLand::Unpack(const TArray<uint8>& In, uint64 Fp, FLandModel& M)
{
	if (In.Num() < (int32)sizeof(FLandCacheHeader)) { return false; }
	FLandCacheHeader Hd;
	FMemory::Memcpy(&Hd, In.GetData(), sizeof(Hd));
	if (Hd.Magic != LandCacheMagic || Hd.Version != LandCacheVersion || Hd.Fingerprint != Fp || Hd.N < 4 || Hd.N > 4096
		|| Hd.PackedSize != In.Num() - (int32)sizeof(FLandCacheHeader) || Hd.PackedSize <= 0
		// (The step is a whole number of cm, a decimetre or more, as Quantize makes it; the radius a world's.)
		|| !FMath::IsFinite(Hd.DeltaStep) || Hd.DeltaStep < 10.f || Hd.DeltaStep != FMath::RoundToFloat(Hd.DeltaStep)
		|| !FMath::IsFinite(Hd.RadiusCm) || Hd.RadiusCm <= 0.0) { return false; }
	const int32 N = Hd.N, NC = 6 * N * N;
	if (Hd.RawSize < NC * 3 + (int32)sizeof(int32)) { return false; }
	TArray<uint8> Raw;
	Raw.SetNumUninitialized(Hd.RawSize);
	if (!FCompression::UncompressMemory(NAME_Oodle, Raw.GetData(), Hd.RawSize, In.GetData() + sizeof(FLandCacheHeader), Hd.PackedSize)
		|| LandRawHash(Hd, Raw) != Hd.RawHash) { return false; }
	// (The rain last, its count at the very end: the cells and the rivers' records end where it begins.)
	int32 NRain = 0;
	FMemory::Memcpy(&NRain, Raw.GetData() + Hd.RawSize - sizeof(int32), sizeof(NRain));
	if (NRain != 0 && NRain != FLandModel::RainW * FLandModel::RainH) { return false; }
	const int64 End = (int64)Hd.RawSize - (int64)sizeof(int32) - NRain;
	const bool bRivers = End >= NC * 10 + (int64)sizeof(int32);
	if (!bRivers && End != NC * 3) { return false; }
	FLandModel L;
	L.N = N;
	L.RadiusCm = Hd.RadiusCm;
	L.DeltaStep = Hd.DeltaStep;
	L.Rock = TArray<uint8>(Raw.GetData(), NC);
	TArray<uint16> V;
	LandGetPlanes(Raw.GetData() + NC, NC, N, V);
	L.Delta.SetNumUninitialized(NC);
	for (int32 C = 0; C < NC; ++C) { L.Delta[C] = (float)(int16)V[C] * L.DeltaStep; }
	if (bRivers)
	{
		LandGetPlanes(Raw.GetData() + NC * 3, NC, N, V);
		L.Flow.SetNumUninitialized(NC);
		for (int32 C = 0; C < NC; ++C) { L.Flow[C] = LandFlowOf(V[C]); }
		LandGetPlanes(Raw.GetData() + NC * 5, NC, N, V);
		L.Lake.SetNumUninitialized(NC);
		for (int32 C = 0; C < NC; ++C) { L.Lake[C] = (float)V[C] * 10.f; }
		L.Down = TArray<uint8>(Raw.GetData() + NC * 7, NC);
		LandGetPlanes(Raw.GetData() + NC * 8, NC, N, V);
		L.Surface.SetNumUninitialized(NC);
		for (int32 C = 0; C < NC; ++C) { L.Surface[C] = (float)V[C] * 25.f; }
		int32 NR = 0;
		FMemory::Memcpy(&NR, Raw.GetData() + NC * 10, sizeof(NR));
		if (NR < 0 || NR > NC) { return false; }
		const int64 AtShores = (int64)NC * 10 + (int64)sizeof(int32) + 18 * (int64)NR;
		if (End < AtShores + (int64)sizeof(int32)) { return false; }
		const uint8* Rk = Raw.GetData() + NC * 10 + sizeof(int32);
		L.RiverKnots.SetNumUninitialized(NR);
		for (int32 i = 0; i < NR; ++i)
		{
			uint64 K = (uint64)Rk[7 * NR + i] << 56;
			for (int32 b = 0; b < 7; ++b) { K |= (uint64)(uint8)(Rk[b * NR + i] + LandStraightShare(b)) << (8 * b); }
			L.RiverKnots[i] = K;
		}
		const uint8* Fb = Rk + 8 * NR;
		L.RiverFalls.SetNumUninitialized(NR);
		bool bAnyFall = false;
		for (int32 i = 0; i < NR; ++i)
		{
			L.RiverFalls[i] = (uint32)Fb[i] | ((uint32)Fb[NR + i] << 8) | ((uint32)Fb[2 * NR + i] << 16) | ((uint32)Fb[3 * NR + i] << 24);
			// (A fall's place inside its piece 1..255, its piece one of eight, the lip's bit, nothing else set.)
			if (L.RiverFalls[i] != 0 && ((L.RiverFalls[i] & 0xFF) == 0 || (L.RiverFalls[i] & 0xFF00F000u) != 0)) { return false; }
			bAnyFall |= L.RiverFalls[i] != 0;
		}
		if (!bAnyFall) { L.RiverFalls.Reset(); }
		const uint8* Bb = Fb + 4 * NR;
		L.RiverBends.SetNumUninitialized(NR);
		bool bAnyBend = false;
		for (int32 i = 0; i < NR; ++i) { L.RiverBends[i] = (uint32)Bb[i] | ((uint32)Bb[NR + i] << 8) | ((uint32)Bb[2 * NR + i] << 16) | ((uint32)Bb[3 * NR + i] << 24); bAnyBend |= L.RiverBends[i] != 0; }
		if (!bAnyBend) { L.RiverBends.Reset(); }
		const uint8* Gb = Bb + 4 * NR;
		L.RiverGorges.SetNumUninitialized(NR);
		bool bAnyGorge = false;
		for (int32 i = 0; i < NR; ++i) { L.RiverGorges[i] = (uint16)(Gb[i] | (Gb[NR + i] << 8)); bAnyGorge |= L.RiverGorges[i] != 0; }
		if (!bAnyGorge) { L.RiverGorges.Reset(); }
		const int32 NW = (NC + 63) / 64;
		int64 At = AtShores;
		auto GetShores = [&](TArray<uint64>& Bits, TArray<uint64>& Masks, TArray<float>& Levels, TArray<uint8>& Kinds)
		{
			int32 NS = 0;
			if (End < At + (int64)sizeof(int32)) { return false; }
			FMemory::Memcpy(&NS, Raw.GetData() + At, sizeof(NS));
			At += sizeof(int32);
			if (NS < 0 || NS > NC || End < At + (NS > 0 ? 8 * (int64)NW + 11 * (int64)NS : 0)) { return false; }
			if (NS == 0) { return true; }
			const uint8* B0 = Raw.GetData() + At;
			Bits.SetNumZeroed(NW);
			for (int32 w = 0; w < NW; ++w) { for (int32 b = 0; b < 8; ++b) { Bits[w] |= (uint64)B0[b * NW + w] << (8 * b); } }
			const uint8* B1 = B0 + 8 * NW;
			Masks.SetNumZeroed(NS);
			Levels.SetNumUninitialized(NS);
			Kinds.SetNumUninitialized(NS);
			bool bAnyKind = false;
			for (int32 i = 0; i < NS; ++i)
			{
				for (int32 b = 0; b < 8; ++b) { Masks[i] |= (uint64)B1[b * NS + i] << (8 * b); }
				Levels[i] = (float)(B1[8 * NS + i] | (B1[9 * NS + i] << 8)) * 25.f;
				Kinds[i] = B1[10 * NS + i];
				if (Kinds[i] > 2) { return false; }
				bAnyKind |= Kinds[i] != 0;
			}
			// (All open: none kept, as the wear leaves them.)
			if (!bAnyKind) { Kinds.Reset(); }
			At += 8 * (int64)NW + 11 * (int64)NS;
			return true;
		};
		if (!GetShores(L.ShoreBits, L.ShoreMasks, L.ShoreLevels, L.ShoreKinds) || !GetShores(L.ShoreBits2, L.ShoreMasks2, L.ShoreLevels2, L.ShoreKinds2)) { return false; }
		// (The lakes' beds.)
		{
			int32 NBd = 0;
			if (End < At + (int64)sizeof(int32)) { return false; }
			FMemory::Memcpy(&NBd, Raw.GetData() + At, sizeof(NBd));
			At += sizeof(int32);
			if (NBd < 0 || NBd > NC || End < At + (NBd > 0 ? 8 * (int64)NW + 2 * (int64)NBd : 0)) { return false; }
			if (NBd > 0)
			{
				const uint8* B0 = Raw.GetData() + At;
				L.BedBits.SetNumZeroed(NW);
				for (int32 w = 0; w < NW; ++w) { for (int32 b = 0; b < 8; ++b) { L.BedBits[w] |= (uint64)B0[b * NW + w] << (8 * b); } }
				const uint8* B1 = B0 + 8 * NW;
				L.BedLevels.SetNumUninitialized(NBd);
				for (int32 i = 0; i < NBd; ++i) { L.BedLevels[i] = (float)(B1[i] | (B1[NBd + i] << 8)) * 25.f; }
				At += 8 * (int64)NW + 2 * (int64)NBd;
				L.UpdateBeds();
				if (L.BedLevels.Num() != NBd) { return false; }
			}
		}
		// (The mouths: their cells in order, each a cell of the model; UpdateWater lets them all go where one is not a river
		// cell's, and the model is then not this one.)
		int32 NM = 0;
		if (End < At + (int64)sizeof(int32)) { return false; }
		FMemory::Memcpy(&NM, Raw.GetData() + At, sizeof(NM));
		At += sizeof(int32);
		if (NM < 0 || NM > NC || End < At + 16 * (int64)NM + (int64)sizeof(int32)) { return false; }
		L.MouthCells.SetNumUninitialized(NM);
		L.MouthRecords.SetNumUninitialized(NM);
		L.MouthOutlets.SetNumUninitialized(NM);
		L.MouthShapes.SetNumUninitialized(NM);
		if (NM > 0)
		{
			FMemory::Memcpy(L.MouthCells.GetData(), Raw.GetData() + At, NM * sizeof(int32));
			FMemory::Memcpy(L.MouthRecords.GetData(), Raw.GetData() + At + NM * sizeof(int32), NM * sizeof(uint32));
			FMemory::Memcpy(L.MouthOutlets.GetData(), Raw.GetData() + At + 2 * NM * sizeof(int32), NM * sizeof(uint32));
			FMemory::Memcpy(L.MouthShapes.GetData(), Raw.GetData() + At + 3 * NM * sizeof(int32), NM * sizeof(int32));
		}
		At += 16 * (int64)NM;
		int32 NB = 0;
		FMemory::Memcpy(&NB, Raw.GetData() + At, sizeof(NB));
		At += sizeof(int32);
		if (NB < 0 || End != At + NB) { return false; }
		L.DeltaShapes.SetNumUninitialized(NB);
		if (NB > 0) { FMemory::Memcpy(L.DeltaShapes.GetData(), Raw.GetData() + At, NB); }
	}
	if (NRain > 0) { L.Rain = TArray<uint8>(Raw.GetData() + End, NRain); }
	L.UpdateMips();
	const int32 Records = L.RiverKnots.Num(), Shores = L.ShoreMasks.Num(), Shores2 = L.ShoreMasks2.Num(), Mouths = L.MouthCells.Num();
	// (Its lakes' levels as they were set when it was made: levelled again without the lakes' kinds, a closed lake beside
	// an open one would be run in with it.)
	L.UpdateWater(false);
	// (A record for each river cell, or none, and for each cell its shores mark: a model whose rivers or shores and records
	// disagree is not this model.)
	if ((Records > 0 && L.RiverKnots.Num() != Records) || L.ShoreMasks.Num() != Shores || L.ShoreMasks2.Num() != Shores2 || L.MouthCells.Num() != Mouths) { return false; }
	M = MoveTemp(L);
	return true;
}

FString SlonkLand::CachePath(uint64 Fp, const FString& Dir)
{
	return (Dir.IsEmpty() ? FPaths::ProjectSavedDir() / TEXT("LandCache") : Dir) / FString::Printf(TEXT("%016llx.land"), Fp);
}

bool SlonkLand::LoadCached(uint64 Fp, FLandModel& M, const FString& Dir)
{
	TArray<uint8> Bytes;
	const FString Path = CachePath(Fp, Dir);
	if (!FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent)) { return false; }
	if (!Unpack(Bytes, Fp, M))
	{
		// (Kept by another version, or broken: made again, and this one let go of.)
		IFileManager::Get().Delete(*Path, false, true, true);
		return false;
	}
	// (Touched, so the oldest let go of are the ones longest unvisited.)
	IFileManager::Get().SetTimeStamp(*Path, FDateTime::UtcNow());
	return true;
}

bool SlonkLand::SaveCached(const FLandModel& M, uint64 Fp, int64 MaxBytes, const FString& Dir)
{
	TArray<uint8> Bytes;
	Pack(M, Fp, Bytes);
	if (Bytes.Num() == 0) { return false; }
	const FString Path = CachePath(Fp, Dir);
	const FString Folder = FPaths::GetPath(Path);
	// (Written beside it under a name of its own and moved into place, so a model half written is never read, and two
	// games keeping the same world never write the same file. A move that cannot be made at once is given up, not
	// retried on a pool thread: the world is kept next time.)
	const FString Temp = Path + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".tmp");
	IFileManager::Get().MakeDirectory(*Folder, true);
	if (!FFileHelper::SaveArrayToFile(Bytes, *Temp) || !IFileManager::Get().Move(*Path, *Temp, true, true, false, true))
	{
		IFileManager::Get().Delete(*Temp, false, true, true);
		return false;
	}
	// The oldest let go of past the size the game keeps; and what a game cut off mid-write left behind, an hour on.
	if (MaxBytes > 0)
	{
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(Folder / TEXT("*.tmp")), true, false);
		for (const FString& F : Files)
		{
			const FString P = Folder / F;
			if ((FDateTime::UtcNow() - IFileManager::Get().GetTimeStamp(*P)).GetTotalHours() > 1.0) { IFileManager::Get().Delete(*P, false, true, true); }
		}
		Files.Reset();
		IFileManager::Get().FindFiles(Files, *(Folder / TEXT("*.land")), true, false);
		struct FKept { FString Path; FDateTime When; int64 Size; };
		TArray<FKept> Kept;
		int64 Total = 0;
		for (const FString& F : Files)
		{
			const FString P = Folder / F;
			const int64 Size = IFileManager::Get().FileSize(*P);
			if (Size < 0) { continue; }
			Kept.Add({ P, IFileManager::Get().GetTimeStamp(*P), Size });
			Total += Size;
		}
		Kept.Sort([](const FKept& A, const FKept& B) { return A.When < B.When; });
		for (const FKept& K : Kept)
		{
			if (Total <= MaxBytes) { break; }
			if (K.Path == Path) { continue; }
			if (IFileManager::Get().Delete(*K.Path, false, true, true)) { Total -= K.Size; }
		}
	}
	return true;
}
