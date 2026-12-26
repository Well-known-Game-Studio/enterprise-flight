// Slonk - what a world's lakes and rivers carry, and so their colours (LandLiquids.h).
//
// The colour is a deep water's as seen from over it: what it scatters back over all it scatters and takes, each thing in it
// adding its own share of both (Kubelka and Munk's mixing, the ocean's own reflectance to the first order).

#include "LandLiquids.h"
#include "Async/ParallelFor.h"
#include "PlanetTerrain.h"
#include "WorldGenome.h"

namespace
{
	/** What a place gives the water running off it: how much runs off (a cell's worth of rain is 1), and how much each thing
	 *  is in it, in 255ths of what FLiquidMix calls 1 (the mud in 255ths of 2). */
	struct FRunoff { uint8 Water = 0, Silt = 0, Flour = 0, Humus = 0, Lime = 0, Sulphur = 0, Rust = 0, Salt = 0; };

	/** A river's cell, or a lake: what has run into it. */
	struct FWaters
	{
		double Water = 0.0;
		float Silt = 0.f, Flour = 0.f, Humus = 0.f, Lime = 0.f, Sulphur = 0.f, Rust = 0.f, Salt = 0.f;
		/** The mud's colour, by how much of it there is of each. */
		FVector3f Mud = FVector3f::ZeroVector;

		void Add(const FWaters& O, float Share)
		{
			Water += O.Water * Share;
			Silt += O.Silt * Share; Flour += O.Flour * Share; Humus += O.Humus * Share; Lime += O.Lime * Share;
			Sulphur += O.Sulphur * Share; Rust += O.Rust * Share; Salt += O.Salt * Share; Mud += O.Mud * Share;
		}
	};

	constexpr float LiquidLakeCm = 100.f;

	/** A cell's own chance, 0 to 1: the same each time. */
	double LiquidRoll(int32 C, uint32 Which)
	{
		uint32 H = (uint32)C * 2654435761u ^ (Which * 0x9E3779B9u + 0x68E31DA4u);
		H ^= H >> 15; H *= 2246822519u; H ^= H >> 13; H *= 3266489917u; H ^= H >> 16;
		return (H & 0xFFFFFF) / 16777215.0;
	}

	/** How wet the land is and how hot from below, over the world, at every eighth cell of its model. */
	struct FLiquidClimate
	{
		int32 N = 0;
		TArray<FVector2f> At;

		void Make(const FLandModel& M, const FPlanetTerrainParams& P)
		{
			N = FMath::Max(M.N / 8, 8);
			At.SetNumUninitialized(6 * N * N);
			FPlanetTerrainParams Bare = P;
			Bare.Land.Reset();
			Bare.Detail.Reset();
			Bare.bSmallValleys = false;
			const double CellCm = P.RadiusCm * UE_DOUBLE_PI / (2.0 * N);
			ParallelFor(6 * N, [&](int32 Row)
			{
				const int32 F = Row / N, J = Row % N;
				for (int32 I = 0; I < N; ++I)
				{
					const FVector D = SlonkTerrain::CubeDir(F, -1.0 + (I + 0.5) * 2.0 / N, -1.0 + (J + 0.5) * 2.0 / N);
					const double Wet = FMath::Clamp(SlonkTerrain::SampleStructure(Bare, D, CellCm).Wet * M.RainAt(D), 0.0, 1.0);
					// (Hot ground under a crust of ice brings up water, not sulphur.)
					At[Row * N + I] = FVector2f((float)Wet, P.Crust == (uint8)ECrust::Icy ? 0.f : (float)FLandLiquids::HeatAt(P, D));
				}
			}, EParallelForFlags::BackgroundPriority);
		}

		FVector2f Read(int32 F, double U, double V) const
		{
			const double X = FMath::Clamp((U + 1.0) * 0.5 * N - 0.5, 0.0, N - 1.0), Y = FMath::Clamp((V + 1.0) * 0.5 * N - 0.5, 0.0, N - 1.0);
			const int32 I = FMath::Min((int32)X, N - 2), J = FMath::Min((int32)Y, N - 2), B = (F * N + J) * N + I;
			return FMath::Lerp(FMath::Lerp(At[B], At[B + 1], (float)(X - I)), FMath::Lerp(At[B + N], At[B + N + 1], (float)(X - I)), (float)(Y - J));
		}
	};

	/** The colour of the mud off a rock: half the rock's own, half the world's bare ground; a dark dust's on a world whose rain washes one down. */
	FLinearColor MudOf(ERock Rock, const FLiquidWorld& World)
	{
		const FLinearColor Own = FMath::Lerp(SlonkLand::Traits(Rock).Colour, World.Ground, 0.5f);
		return FMath::Lerp(Own, FLinearColor(0.075f, 0.048f, 0.028f), FMath::Clamp(World.DarkWash, 0.f, 1.f));
	}

	FLiquidMix MixOf(const FWaters& W)
	{
		FLiquidMix X;
		const float Per = W.Water > 0.0 ? (float)(1.0 / W.Water) : 0.f;
		X.Silt = W.Silt * Per; X.Flour = W.Flour * Per; X.Humus = W.Humus * Per; X.Lime = W.Lime * Per;
		X.Sulphur = W.Sulphur * Per; X.Rust = W.Rust * Per; X.Salt = W.Salt * Per;
		if (W.Silt > 1.0e-9f) { X.SiltColour = FLinearColor(W.Mud.X / W.Silt, W.Mud.Y / W.Silt, W.Mud.Z / W.Silt); }
		return X;
	}
}

double FLandLiquids::HeatAt(const FPlanetTerrainParams& P, const FVector& Dir)
{
	// Lines round the world where a slow noise crosses nought, as its plates' edges run, and along them fields of hot ground
	// some tens of km across.
	const double Slow = SlonkTerrain::Fbm(Dir * 1.9 + P.Seed * 2.3 + FVector(31.7, 8.4, 12.9), 4, 2.0, 0.5);
	const double Line = 1.0 - FMath::SmoothStep(0.02, 0.075, FMath::Abs(Slow));
	const double Crust = P.Crust == (uint8)ECrust::Volcanic ? 0.5 : 0.0;
	if (Line + Crust <= 0.0) { return 0.0; }
	const double Fields = SlonkTerrain::Fbm(Dir * (P.RadiusCm / 1.6e7) + P.Seed * 3.1 + FVector(4.2, 27.5, 16.1), 2, 2.0, 0.5);
	return FMath::Min(Line + Crust, 1.0) * FMath::SmoothStep(0.08, 0.3, Fields);
}

FLinearColor FLandLiquids::ColourOf(const FLiquidMix& Mix, const FLiquidWorld& World, double* OutSeeM)
{
	// (What the whitest water gives back; and the world's own water scatters 1, and takes what leaves it the colour it has.)
	constexpr double White = 0.55;
	const FVector Fresh(World.Fresh.R, World.Fresh.G, World.Fresh.B);
	FVector Takes, Gives(1.0, 1.0, 1.0);
	for (int32 k = 0; k < 3; ++k) { Takes[k] = FMath::Max(White / FMath::Clamp(Fresh[k], 0.004, 0.5) - 1.0, 0.05); }
	const FVector Clear = Takes + Gives;
	// The purest, with nothing green in it to take the blue, is blue.
	const double Pure = FMath::Clamp((double)Mix.Pure, 0.0, 1.0);
	Takes *= FVector(1.0 + 0.9 * Pure, 1.0 + 0.75 * Pure, 1.0 - 0.72 * Pure);
	// Strong brine lies shallow over its own salt, which shows pale through it.
	const double Salt = FMath::Clamp((double)Mix.Salt, 0.0, 1.0), Pink = FMath::Clamp((double)Mix.Pink, 0.0, 1.0);
	Takes *= 1.0 - 0.45 * Salt - 0.35 * Pink;
	Gives += FVector(1.6, 2.8, 2.6) * Salt;
	const double Silt = FMath::Max((double)Mix.Silt, 0.0);
	for (int32 k = 0; k < 3; ++k)
	{
		const double Mud = FMath::Clamp((double)(&Mix.SiltColour.R)[k], 0.02, 0.95);
		Gives[k] += 100.0 * Silt * FMath::Sqrt(Mud);
		Takes[k] += 100.0 * Silt * FMath::Sqrt(Mud) * (1.0 - Mud) / Mud * 0.6;
	}
	const double Flour = FMath::Max((double)Mix.Flour, 0.0), Humus = FMath::Max((double)Mix.Humus, 0.0), Lime = FMath::Max((double)Mix.Lime, 0.0);
	const double Algae = FMath::Max((double)Mix.Algae, 0.0), Sulphur = FMath::Max((double)Mix.Sulphur, 0.0), Rust = FMath::Max((double)Mix.Rust, 0.0);
	Gives += FVector(15.0, 21.0, 23.0) * Flour + FVector(1.0, 3.2, 3.6) * Lime + FVector(2.0, 3.0, 1.5) * Algae + FVector(6.0, 10.0, 12.0) * Sulphur + FVector(10.0, 3.5, 2.0) * Rust + FVector(8.0, 7.0, 7.5) * Pink;
	Takes += FVector(3.5, 13.0, 46.0) * Humus + FVector(9.0, 2.8, 17.0) * Algae + FVector(20.0, 1.5, 1.5) * Sulphur + FVector(0.0, 22.0, 50.0) * Rust + FVector(0.0, 17.0, 9.0) * Pink;
	FLinearColor Out;
	for (int32 k = 0; k < 3; ++k) { (&Out.R)[k] = (float)(White * Gives[k] / (Gives[k] + Takes[k])); }
	Out.A = 1.f;
	// (How far down one sees: some 12 m in clear water, by the channel it lets through best.)
	if (OutSeeM)
	{
		double Best = 0.0;
		for (int32 k = 0; k < 3; ++k) { Best = FMath::Max(Best, 1.0 / (Gives[k] + Takes[k])); }
		*OutSeeM = 12.0 * Best * FMath::Min3(Clear.X, Clear.Y, Clear.Z);
	}
	return Out;
}

const TCHAR* FLandLiquids::Describe(const FLiquidMix& X)
{
	struct FWord { float Weight; const TCHAR* Word; };
	const FWord Words[] = {
		{ 0.22f, TEXT("clear") },
		{ X.Rust * 1.3f, TEXT("rust red with iron") },
		{ X.Sulphur * 0.9f, TEXT("sour with sulphur") },
		{ X.Pink * 1.5f, TEXT("pink with what lives in its brine") },
		{ X.Salt * 0.5f, TEXT("brine") },
		{ X.Flour * 1.5f, TEXT("milky with rock flour") },
		{ X.Algae, TEXT("green with algae") },
		{ X.Humus, TEXT("stained dark with peat") },
		{ X.Silt * 3.0f, TEXT("thick with mud") },
		{ X.Pure * 0.45f, TEXT("deep blue and pure") },
		{ X.Lime * 0.6f, TEXT("clear over lime") },
	};
	const FWord* Best = &Words[0];
	for (const FWord& W : Words) { if (W.Weight > Best->Weight) { Best = &W; } }
	return Best->Word;
}

FString FLandLiquids::Summary() const
{
	TMap<FString, int32> Kinds;
	int32 Num = 0;
	for (const FLiquidLake& Lk : Lakes) { if (Lk.IsWater()) { ++Num; ++Kinds.FindOrAdd(Describe(Lk.Mix)); } }
	if (Num == 0) { return FString(); }
	Kinds.Remove(TEXT("clear"));
	TArray<TPair<FString, int32>> Order = Kinds.Array();
	Order.Sort([](const TPair<FString, int32>& A, const TPair<FString, int32>& B) { return A.Value > B.Value || (A.Value == B.Value && A.Key < B.Key); });
	TArray<FString> Parts;
	for (int32 k = 0; k < FMath::Min(Order.Num(), 4); ++k) { Parts.Add(FString::Printf(TEXT("%d %s"), Order[k].Value, *Order[k].Key)); }
	return FString::Printf(TEXT("%d lakes%s%s"), Num, Parts.Num() > 0 ? TEXT(": ") : TEXT(""), *FString::Join(Parts, TEXT(", ")));
}

void FLandLiquids::ToTexture(const FLandModel& M, TArray<FColor>& Out) const
{
	const int32 S = Side();
	Out.SetNumUninitialized(6 * S * S);
	for (int32 F = 0; F < 6; ++F)
	{
		FColor* const At = &Out[((F / 3) * S * 3 + F % 3) * S];
		for (int32 J = -1; J <= N; ++J)
		{
			FColor* const Row = At + (J + 1) * 3 * S;
			if (J >= 0 && J < N) { FMemory::Memcpy(Row + 1, &Map[(F * N + J) * N], N * sizeof(FColor)); Row[0] = Map[M.CellOff(F, -1, J)]; Row[N + 1] = Map[M.CellOff(F, N, J)]; continue; }
			for (int32 I = -1; I <= N; ++I) { Row[I + 1] = Map[M.CellOff(F, I, J)]; }
		}
	}
}

TSharedRef<FLandLiquids, ESPMode::ThreadSafe> SlonkLand::MakeLiquids(const FLandModel& M, const FPlanetTerrainParams& P, const FLiquidWorld& World)
{
	const double T0 = FPlatformTime::Seconds();
	TSharedRef<FLandLiquids, ESPMode::ThreadSafe> Made = MakeShared<FLandLiquids, ESPMode::ThreadSafe>();
	FLandLiquids& L = Made.Get();
	const int32 N = M.N, NN = N * N, NC = 6 * NN;
	if (!M.HasWater() || M.Lake.Num() != NC || M.Rock.Num() != NC || M.Flow.Num() != NC || N < 16) { return Made; }
	const double CellCm = P.RadiusCm * UE_DOUBLE_PI / (2.0 * N);

	// ---- the lakes: their cells joined at their one level, and what the shores' records say each is ----
	constexpr int32 NoWater = -1, Unknown = -2, TheSea = -3;
	auto IsSea = [&M](int32 C) { return M.Down[C] == 255 && M.Surface[C] <= 0.f; };
	TArray<int32> NodeAt;
	NodeAt.Init(Unknown, NC);
	TArray<int32> LakeCells, LakeFirst, Across;
	{
		for (int32 C = 0; C < NC; ++C)
		{
			if (NodeAt[C] != Unknown || M.Lake[C] < LiquidLakeCm) { continue; }
			const int32 Id = L.Lakes.Num(), First = LakeCells.Num();
			FLiquidLake& Lk = L.Lakes.AddDefaulted_GetRef();
			Lk.LevelCm = M.Surface[C];
			Lk.bDrawn = M.ShoreLevels.IsEmpty();
			auto Record = [&](int32 Sh, const TArray<float>& Levels, const TArray<uint8>& Kinds)
			{
				if (!Levels.IsValidIndex(Sh) || FMath::Abs(Levels[Sh] - Lk.LevelCm) >= 30.f) { return; }
				Lk.bDrawn = true;
				if (Kinds.IsValidIndex(Sh)) { Lk.Kind = FMath::Max(Lk.Kind, Kinds[Sh]); }
			};
			LakeFirst.Add(First);
			LakeCells.Add(C);
			NodeAt[C] = Id;
			int32 k = First;
			for (bool bMore = true; bMore;)
			{
				for (; k < LakeCells.Num(); ++k)
				{
					const int32 X = LakeCells[k];
					if (M.Lake[X] > Lk.DepthCm) { Lk.DepthCm = M.Lake[X]; Lk.Cell = X; }
					Record(M.ShoreIndex(X), M.ShoreLevels, M.ShoreKinds);
					Record(M.ShoreIndex2(X), M.ShoreLevels2, M.ShoreKinds2);
					for (int32 K = 0; K < 8; ++K)
					{
						const int32 Nb = M.Neighbour(X, K);
						if (NodeAt[Nb] == Unknown && M.Lake[Nb] >= LiquidLakeCm && FMath::Abs(M.Surface[Nb] - Lk.LevelCm) < 30.f) { NodeAt[Nb] = Id; LakeCells.Add(Nb); }
					}
				}
				// (And its shallows between two deeper parts of it, which its water runs over from the one into the other: taken for a
				// river's, they led it out of the lake and back into it, and what went that way was handed on to nowhere.)
				bMore = false;
				for (int32 q = First; q < k; ++q)
				{
					Across.Reset();
					int32 X = M.DownOf(LakeCells[q]);
					while (X >= 0 && NodeAt[X] == Unknown && !IsSea(X) && FMath::Abs(M.Surface[X] - Lk.LevelCm) < 30.f && Across.Num() < NC) { Across.Add(X); X = M.DownOf(X); }
					if (X < 0 || NodeAt[X] != Id || Across.IsEmpty()) { continue; }
					for (const int32 Y : Across) { NodeAt[Y] = Id; LakeCells.Add(Y); }
					bMore = true;
				}
			}
			Lk.Cells = LakeCells.Num() - First;
		}
		LakeFirst.Add(LakeCells.Num());
	}
	const int32 NL = L.Lakes.Num();

	// ---- the rivers' cells, each a node after the lakes', and where every other place's water first runs into either ----
	TArray<int32> RiverCell;
	for (int32 C = 0; C < NC; ++C) { if (NodeAt[C] == Unknown && M.IsRiver(C)) { NodeAt[C] = NL + RiverCell.Num(); RiverCell.Add(C); } }
	{
		TArray<int32> Path;
		for (int32 C = 0; C < NC; ++C)
		{
			if (NodeAt[C] != Unknown) { continue; }
			Path.Reset();
			int32 X = C, To = NoWater;
			while (true)
			{
				if (NodeAt[X] != Unknown) { To = NodeAt[X]; break; }
				Path.Add(X);
				const int32 D = M.DownOf(X);
				if (D < 0 || Path.Num() > NC) { To = IsSea(X) ? TheSea : NoWater; break; }
				X = D;
			}
			for (const int32 Y : Path) { NodeAt[Y] = To; }
		}
	}
	const int32 Nodes = NL + RiverCell.Num();

	// ---- what each place gives the water that runs off it ----
	FLiquidClimate Climate;
	Climate.Make(M, P);
	const double Life = FMath::Clamp((double)World.Life, 0.0, 1.0);
	const bool bSnow = P.SnowlineCm > 0.0 && P.Solvent <= (uint8)ESolvent::Methane;
	// (Liquid methane dissolves neither salt nor lime, nor iron, nor what hot ground's water brings up.)
	const bool bDissolves = P.Solvent != (uint8)ESolvent::Methane;
	TArray<FRunoff> Off;
	Off.SetNumUninitialized(NC);
	auto Byte = [](double V) { return (uint8)FMath::Clamp(FMath::RoundToInt32(V * 255.0), 0, 255); };
	ParallelFor(6 * N, [&](int32 Row)
	{
		const int32 F = Row / N, J = Row % N;
		for (int32 I = 0; I < N; ++I)
		{
			const int32 C = Row * N + I;
			FRunoff& O = Off[C];
			O = FRunoff();
			if (NodeAt[C] < 0) { continue; }
			const FVector2f Here = Climate.Read(F, -1.0 + (I + 0.5) * 2.0 / N, -1.0 + (J + 0.5) * 2.0 / N);
			const double Wet = Here.X, Heat = Here.Y;
			const FVector D = M.CellDir(F, I, J);
			const double Warm = SlonkTerrain::TemperatureN(P, D, M.Surface[C]);
			double Rise = 0.0;
			for (int32 K = 0; K < 4; ++K) { Rise = FMath::Max(Rise, (double)FMath::Abs(M.Surface[M.Neighbour(C, K)] - M.Surface[C])); }
			const double Slope = Rise / CellCm, Steep = Slope / (Slope + 0.025);
			const ERock Rock = (ERock)M.Rock[C];
			const FRockTraits& Tr = SlonkLand::Traits(Rock);
			// (What grows holds the ground, where it is wet enough and not frozen.)
			const double Green = Life * FMath::SmoothStep(0.05, 0.45, Wet) * FMath::SmoothStep(-0.02, 0.08, Warm);
			const bool bIce = bSnow && Warm < 0.0;
			O.Water = Byte(0.13 + 0.87 * Wet);
			// (The rain on a lake itself runs over nothing.)
			if (NodeAt[C] < NL && M.Lake[C] >= LiquidLakeCm) { continue; }
			// Mud: off soft rock, steep ground, and bare.
			O.Silt = Byte(1.1 * FMath::Pow(1.0 - (double)Tr.Hardness, 1.3) * (0.1 + 1.5 * Steep) * (1.0 - 0.9 * Green) * (bIce ? 0.4 : 1.0));
			// Rock flour: off ice that moves over rock, on a slope.
			O.Flour = Byte(bIce && Rock != ERock::Ice ? 0.25 + 0.75 * Steep : 0.0);
			// Peat: off wet flat ground where something grows, but on limestone, which takes the acid out of it.
			O.Humus = Byte(Green * FMath::SmoothStep(0.42, 0.8, Wet) * FMath::Square(1.0 - Steep) * (1.0 - 0.85 * FMath::Min(1.0, 1.25 * (double)Tr.Solubility)));
			O.Lime = Byte(bDissolves && Rock == ERock::Limestone ? 1.0 : 0.0);
			O.Salt = Byte(bDissolves && Rock == ERock::Salt ? 0.35 : 0.0);
			// Hot ground: sulphur, and iron out of dark rock.
			const double Sour = bDissolves ? FMath::Max(Heat * Heat, Rock == ERock::Sulphur ? 0.6 : 0.0) : 0.0;
			O.Sulphur = Byte(Sour);
			O.Rust = Byte(Sour * (Rock == ERock::Basalt ? 1.0 : Rock == ERock::Shale ? 0.6 : 0.25));
		}
	}, EParallelForFlags::BackgroundPriority);

	// ---- gathered to the river or lake each runs into, and carried down from there ----
	TArray<FWaters> W;
	W.SetNum(Nodes);
	{
		FVector3f Mud[(int32)ERock::Count];
		for (int32 r = 0; r < (int32)ERock::Count; ++r) { const FLinearColor Cm = MudOf((ERock)r, World); Mud[r] = FVector3f(Cm.R, Cm.G, Cm.B); }
		for (int32 C = 0; C < NC; ++C)
		{
			if (NodeAt[C] < 0) { continue; }
			const FRunoff& O = Off[C];
			FWaters& To = W[NodeAt[C]];
			const float Q = O.Water / 255.f, Per = Q / 255.f;
			To.Water += Q;
			const float Silt = 2.f * O.Silt * Per;
			To.Silt += Silt; To.Mud += Mud[FMath::Min((int32)M.Rock[C], (int32)ERock::Count - 1)] * Silt;
			To.Flour += O.Flour * Per; To.Humus += O.Humus * Per; To.Lime += O.Lime * Per; To.Sulphur += O.Sulphur * Per; To.Rust += O.Rust * Per; To.Salt += O.Salt * Per;
		}
	}
	Off.Empty();
	// (Which each runs on into: a river's cell into one; a lake by each of its ways out, by how much goes there.)
	struct FWay { int32 From, To; float Share; };
	TArray<FWay> Ways;
	Ways.Reserve(Nodes + NL);
	TArray<int32> WayFirst;
	WayFirst.Reserve(Nodes + 1);
	// (What part of each one's water ends there: in the sea, by whatever small stream it comes there, or in a lake with no way out.)
	TArray<float> Ends;
	Ends.SetNumZeroed(Nodes);
	for (int32 i = 0; i < Nodes; ++i)
	{
		const int32 First = Ways.Num();
		WayFirst.Add(First);
		if (i >= NL)
		{
			const int32 D = M.DownOf(RiverCell[i - NL]);
			if (D >= 0 && NodeAt[D] >= 0 && NodeAt[D] != i) { Ways.Add({ i, NodeAt[D], 1.f }); }
			else if (D >= 0 && NodeAt[D] == TheSea) { Ends[i] = 1.f; }
			continue;
		}
		if (L.Lakes[i].Kind != 0) { Ends[i] = 1.f; continue; }
		double Sum = 0.0, ToSea = 0.0;
		for (int32 k = LakeFirst[i]; k < LakeFirst[i + 1]; ++k)
		{
			const int32 C = LakeCells[k], D = M.DownOf(C);
			if (D < 0 || NodeAt[D] == i) { continue; }
			Sum += M.Flow[C];
			if (NodeAt[D] >= 0) { Ways.Add({ i, NodeAt[D], M.Flow[C] }); }
			else if (NodeAt[D] == TheSea) { ToSea += M.Flow[C]; }
		}
		for (int32 k = First; k < Ways.Num(); ++k) { Ways[k].Share = Sum > 0.0 ? (float)(Ways[k].Share / Sum) : 0.f; }
		// (One the model has no way out of ends what comes to it, whatever its shore's records say.)
		Ends[i] = Sum > 0.0 ? (float)(ToSea / Sum) : 1.f;
	}
	WayFirst.Add(Ways.Num());
	TArray<int32> Waits, Ready;
	Waits.SetNumZeroed(Nodes);
	for (const FWay& Wy : Ways) { ++Waits[Wy.To]; }
	Ready.Reserve(Nodes);
	for (int32 i = 0; i < Nodes; ++i) { if (Waits[i] == 0) { Ready.Add(i); } }
	TArray<uint8> Done;
	Done.SetNumZeroed(Nodes);
	auto Settle = [&](int32 Id)
	{
		// A lake lets what is in it settle by how much water runs through it for its size: mud that sinks some 150 m a year
		// nearly all, but where the lake is so shallow that its waves stir it up again; flour that sinks some 8 m a year, the
		// part of it that has the time; and the sun bleaches the peat's brown, slower still. (A cell's worth of water is some
		// 0.8 m a year over it.)
		FLiquidLake& Lk = L.Lakes[Id];
		FWaters& X = W[Id];
		const double Over = Lk.Cells / FMath::Max(X.Water, 1.0e-3);
		const double Deep = Lk.DepthCm / 100.0, Still = FMath::SmoothStep(1.5, 9.0, Deep);
		const double Mud = FMath::Lerp(0.35, FMath::Exp(-190.0 * Over), 0.5 + 0.5 * Still), Fl = FMath::Exp(-10.0 * Over), Hu = FMath::Exp(-0.8 * Over);
		X.Silt *= (float)Mud; X.Mud *= (float)Mud; X.Flour *= (float)Fl; X.Humus *= (float)Hu; X.Rust *= 0.6f;
		Lk.Mix = MixOf(X);
		const FVector D = M.CellDir(Lk.Cell / NN, (Lk.Cell % NN) % N, (Lk.Cell % NN) / N);
		double U = 0.0, V = 0.0;
		int32 F = 0;
		SlonkTerrain::FaceUV(D, F, U, V);
		const FVector2f Here = Climate.Read(F, U, V);
		const double Wet = Here.X, Heat = Here.Y, Warm = SlonkTerrain::TemperatureN(P, D, Lk.LevelCm);
		const double Hot = FMath::SmoothStep(0.1, 0.45, Warm);
		if (Lk.Kind != 0 && bDissolves)
		{
			// No way out: its salt stays. The drier it lies the stronger, and in some of the strongest and shallowest something pink lives.
			const double Strong = FMath::Clamp(1.15 - 1.6 * Wet + 0.5 * (LiquidRoll(Lk.Cell, 1) - 0.5), 0.0, 1.0);
			// (A deep one holds so much water that it is never so strong.)
			Lk.Mix.Salt = FMath::Max(Lk.Mix.Salt, (float)(FMath::Lerp(0.35, 1.0, Strong) * (1.0 - 0.75 * FMath::SmoothStep(15.0, 200.0, Deep))));
			Lk.Mix.Pink = (float)(FMath::SmoothStep(0.0, 0.2, Life) * FMath::SmoothStep(0.8, 0.95, Strong) * (1.0 - FMath::SmoothStep(4.0, 18.0, Deep)) * (LiquidRoll(Lk.Cell, 4) < 0.55 ? 1.0 : 0.1) * (0.4 + 0.6 * Hot));
		}
		else
		{
			Lk.Mix.Salt = FMath::Min(Lk.Mix.Salt, 0.3f);
		}
		// Algae: warm, shallow, and fed by soft low ground; not under brown water, nor in strong brine, nor sour.
		const double Fed = FMath::SmoothStep(0.45, 0.95, LiquidRoll(Lk.Cell, 2) + 0.25 * (1.0 - FMath::SmoothStep(5.0, 40.0, Deep)) + 0.25 * (Hot - 0.5));
		Lk.Mix.Algae = (float)(Life * Fed * FMath::SmoothStep(0.05, 0.3, Warm) * (1.0 - FMath::SmoothStep(0.4, 0.9, (double)Lk.Mix.Salt)) * FMath::Exp(-3.0 * Lk.Mix.Humus - 5.0 * Lk.Mix.Sulphur - 6.0 * Lk.Mix.Flour) * (1.0 - 0.7 * FMath::SmoothStep(15.0, 80.0, Deep)));
		// A deep cold lake that little feeds is the purest.
		Lk.Mix.Pure = P.Solvent != (uint8)ESolvent::Water ? 0.f : (float)(FMath::SmoothStep(80.0, 600.0, Deep) * FMath::SmoothStep(0.25, 0.85, LiquidRoll(Lk.Cell, 5)) * (1.0 - 0.6 * Fed) * FMath::Exp(-6.0 * Lk.Mix.Humus - 8.0 * Lk.Mix.Flour - 3.0 * Lk.Mix.Silt - 4.0 * Lk.Mix.Sulphur - 3.0 * Lk.Mix.Algae));
		// Hot ground's lakes, fed by what comes up under them too: some with air in them, and rust red; the rest without, and blue green.
		Lk.Mix.Sulphur = FMath::Max(Lk.Mix.Sulphur, (float)(bDissolves ? 0.8 * FMath::SmoothStep(0.45, 0.95, Heat) : 0.0));
		Lk.Mix.Rust = FMath::Max(Lk.Mix.Rust, 0.7f * Lk.Mix.Sulphur);
		if (LiquidRoll(Lk.Cell, 3) < 0.6) { Lk.Mix.Rust *= 0.15f; } else { Lk.Mix.Sulphur *= 0.4f; Lk.Mix.Rust *= 1.6f; }
	};
	auto Pass = [&](int32 i)
	{
		Done[i] = 1;
		if (i < NL) { Settle(i); }
		double Rest = 1.0 - Ends[i];
		for (int32 k = WayFirst[i]; k < WayFirst[i + 1]; ++k)
		{
			if (!Done[Ways[k].To]) { Rest -= Ways[k].Share; }
			W[Ways[k].To].Add(W[i], Ways[k].Share);
			if (--Waits[Ways[k].To] == 0 && !Done[Ways[k].To]) { Ready.Add(Ways[k].To); }
		}
		L.Lost += W[i].Water * FMath::Max(Rest, 0.0);
	};
	double Ran = 0.0;
	for (const FWaters& X : W) { Ran += X.Water; }
	int32 Next0 = 0;
	auto Run = [&]() { for (; Next0 < Ready.Num(); ++Next0) { if (!Done[Ready[Next0]]) { Pass(Ready[Next0]); } } };
	Run();
	// (Lakes that run into one another round a ring, which one with two ways out may: none on the worlds looked at. The highest first,
	// and after each all that waited on it alone, so only what comes round the ring again is not handed on.)
	{
		TArray<int32> Left;
		for (int32 i = 0; i < Nodes; ++i) { if (!Done[i]) { Left.Add(i); } }
		auto LevelOf = [&](int32 i) { return i < NL ? L.Lakes[i].LevelCm : M.Surface[RiverCell[i - NL]]; };
		Left.Sort([&](int32 A, int32 B) { const float La = LevelOf(A), Lb = LevelOf(B); return La > Lb || (La == Lb && A < B); });
		for (const int32 i : Left) { if (!Done[i]) { Pass(i); Run(); } }
	}
	L.Lost /= FMath::Max(Ran, 1.0);

	// ---- laid out over the cells ----
	auto Pack = [&](const FLiquidMix& X)
	{
		double SeeM = 0.0;
		const FLinearColor Cl = FLandLiquids::ColourOf(X, World, &SeeM);
		auto Root = [](float V) { return (uint8)FMath::Clamp(FMath::RoundToInt32(FMath::Sqrt(FMath::Max(V, 0.f)) * 255.f), 0, 255); };
		return FColor(Root(Cl.R), Root(Cl.G), Root(Cl.B), (uint8)FMath::Clamp(FMath::RoundToInt32(FLandLiquids::MurkOf(SeeM) * 255.0), 1, 255));
	};
	L.N = N;
	L.World = World;
	const FColor Plain = Pack(FLiquidMix());
	auto ByTheSea = [&](int32 C) { for (int32 K = 0; K < 8; ++K) { if (IsSea(M.Neighbour(C, K))) { return true; } } return false; };
	// (Clear water's everywhere at first, for what runs where the model has no river, the field's own canyons'; none at sea.)
	L.Map.SetNumUninitialized(NC);
	for (int32 C = 0; C < NC; ++C) { L.Map[C] = FColor(Plain.R, Plain.G, Plain.B, IsSea(C) ? 0 : Plain.A); }
	TArray<uint8> Laid;
	Laid.SetNumZeroed(NC);
	TArray<int32> Edge, Next;
	for (int32 Id = 0; Id < NL; ++Id)
	{
		// (A dry pan's crust is no water. One that is not drawn is laid all the same, for the river that runs out of it.)
		if (L.Lakes[Id].Kind == 2) { continue; }
		const FColor Px = Pack(L.Lakes[Id].Mix);
		for (int32 k = LakeFirst[Id]; k < LakeFirst[Id + 1]; ++k) { const int32 C = LakeCells[k]; L.Map[C] = Px; Laid[C] = 1; L.LakeOf.Add(C, Id); }
	}
	// (Then its arms, the cells past its own that its shore's records say its water reaches.)
	{
		TArray<int32> Reach;
		for (int32 k = 0; k < LakeCells.Num(); ++k) { if (Laid[LakeCells[k]]) { Reach.Add(LakeCells[k]); } }
		for (int32 r = 0; r < Reach.Num(); ++r)
		{
			const int32 C = Reach[r];
			const int32 Id = L.LakeOf.FindChecked(C);
			for (int32 K = 0; K < 8; ++K)
			{
				const int32 Nb = M.Neighbour(C, K);
				if (Laid[Nb]) { continue; }
				const int32 Sh = M.ShoreIndex(Nb);
				if (Sh < 0 || !M.ShoreLevels.IsValidIndex(Sh) || FMath::Abs(M.ShoreLevels[Sh] - L.Lakes[Id].LevelCm) > 30.f) { continue; }
				Laid[Nb] = 1; L.Map[Nb] = L.Map[C]; L.LakeOf.Add(Nb, Id); Reach.Add(Nb);
			}
		}
		// (Where it lies by the sea, no murkier than the sea is stained by (CoastMurk): the sea drawn in its cells is not its water.)
		for (const int32 C : Reach) { if (L.Map[C].A > FLandLiquids::CoastMurk && ByTheSea(C)) { L.Map[C].A = FLandLiquids::CoastMurk; } }
		Edge = MoveTemp(Reach);
	}
	TArray<int32> Mouths;
	for (int32 i = 0; i < RiverCell.Num(); ++i)
	{
		const int32 C = RiverCell[i];
		if (Laid[C]) { continue; }
		L.Map[C] = Pack(MixOf(W[NL + i])); Laid[C] = 1;
		Edge.Add(C);
		const int32 D = M.DownOf(C);
		if (D >= 0 && IsSea(D)) { Mouths.Add(i); }
	}
	// Out to sea: each river's water spreads from its mouth as far as it is great (0.8 km for each root of a m3 a second), thinning.
	{
		struct FSea { FVector3f Sum = FVector3f::ZeroVector; float Weight = 0.f, Most = 0.f; };
		TMap<int32, FSea> Seas;
		TMap<int32, int32> Seen;
		TArray<int32> Out;
		for (const int32 i : Mouths)
		{
			const int32 C = RiverCell[i], S = M.DownOf(C);
			const double ReachCells = FMath::Min(8.0e4 * FMath::Sqrt(M.DischargeM3s(C)) / CellCm, 40.0);
			const FColor Px = L.Map[C];
			// (A small river's stains only its own share of the cell it runs out into.)
			const double Whole = FMath::Min(1.5 * ReachCells * ReachCells, 1.0);
			const FVector From = M.CellDir(S / NN, (S % NN) % N, (S % NN) / N);
			Seen.Reset(); Out.Reset();
			Seen.Add(S, 0); Out.Add(S);
			for (int32 k = 0; k < Out.Num(); ++k)
			{
				const int32 X = Out[k];
				const bool bSea = IsSea(X);
				const double Far = FVector::Dist(From, M.CellDir(X / NN, (X % NN) % N, (X % NN) / N)) * P.RadiusCm / CellCm;
				const float Share = (float)(Whole * FMath::Square(FMath::Max(1.0 - Far / (ReachCells + 1.0), 0.0)));
				if (Share <= 0.f) { continue; }
				FSea& At = Seas.FindOrAdd(X);
				At.Sum += FVector3f(Px.R, Px.G, Px.B) * Share;
				At.Weight += Share;
				At.Most = FMath::Max(At.Most, Share * Px.A);
				for (int32 K = 0; K < 8; ++K)
				{
					// (The coast's own land cells beside it too, whose edges its water stands over; but no further in.)
					const int32 Nb = M.Neighbour(X, K);
					if (!bSea || Laid[Nb] || Seen.Contains(Nb)) { continue; }
					Seen.Add(Nb, 0); Out.Add(Nb);
				}
			}
		}
		for (const TPair<int32, FSea>& At : Seas)
		{
			// (On the coast's land no clearer than clear water: a stream of the field's own may run there.)
			const FVector3f Mean = At.Value.Sum / At.Value.Weight;
			const uint8 Murk = (uint8)FMath::RoundToInt32(At.Value.Most);
			L.Map[At.Key] = FColor((uint8)FMath::RoundToInt32(Mean.X), (uint8)FMath::RoundToInt32(Mean.Y), (uint8)FMath::RoundToInt32(Mean.Z), IsSea(At.Key) ? Murk : FMath::Max(Murk, Plain.A));
			Laid[At.Key] = 1;
		}
	}
	// (And three cells out over the land about each water, so what is read between two cells is that water's alone.)
	for (int32 Ring = 0; Ring < 3; ++Ring)
	{
		Next.Reset();
		for (const int32 C : Edge)
		{
			for (int32 K = 0; K < 8; ++K)
			{
				const int32 Nb = M.Neighbour(C, K);
				if (Laid[Nb]) { continue; }
				Laid[Nb] = 1; L.Map[Nb] = L.Map[C];
				if (IsSea(Nb)) { L.Map[Nb].A = 0; continue; }
				Next.Add(Nb);
				// (By the sea, no murkier than clear water: its edge is the sea's, which a muddy lake inland does not stain.)
				if (ByTheSea(Nb)) { L.Map[Nb].A = FMath::Min(L.Map[Nb].A, Plain.A); }
			}
		}
		Swap(Edge, Next);
	}
	L.Seconds = FPlatformTime::Seconds() - T0;
	return Made;
}
