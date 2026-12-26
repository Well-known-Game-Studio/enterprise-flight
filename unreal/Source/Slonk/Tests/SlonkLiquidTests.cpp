// Slonk - what a world's lakes and rivers carry, and their colours (LandLiquids.h).
#include "CoreMinimal.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "../LandLiquids.h"
#include "../PlanetBody.h"
#include "../PlanetTerrain.h"
#include "../PlanetTerrainComponent.h"
#include "../WorldGenome.h"

#if WITH_DEV_AUTOMATION_TESTS

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

namespace
{
	/** The code LiquidUv copies, as terrain_material.py has it now: from its "[branch] if (LiquidN" line to the one that reads the
	 *  map, each line trimmed. OutCode: all of the material's code there, as it stands. Empty if the script or they are not found. */
	FString MaterialLiquidBlock(FString& OutCode)
	{
		FString Py;
		if (!FFileHelper::LoadFileToString(Py, *FPaths::Combine(FPaths::ProjectDir(), TEXT("../tools/planet_materials/terrain_material.py")))) { return FString(); }
		Py.ReplaceInline(TEXT("\r\n"), TEXT("\n"));
		TArray<FString> Lines;
		Py.ParseIntoArrayLines(Lines, false);
		FString Block;
		OutCode.Reset();
		const FString Opens = TEXT("\nCODE = r\"\"\"\n");
		const int32 First = Py.Find(Opens, ESearchCase::CaseSensitive), Last = First == INDEX_NONE ? INDEX_NONE : Py.Find(TEXT("\n\"\"\""), ESearchCase::CaseSensitive, ESearchDir::FromStart, First + Opens.Len());
		if (Last != INDEX_NONE) { OutCode = Py.Mid(First + Opens.Len(), Last - First - Opens.Len()); }
		for (FString& L : Lines)
		{
			L.TrimStartAndEndInline();
			if (Block.IsEmpty() && !L.StartsWith(TEXT("[branch] if (LiquidN > 0.5"))) { continue; }
			Block += L + TEXT("\n");
			if (L.StartsWith(TEXT("float4 lq = LiquidMap."))) { return Block; }
		}
		return FString();
	}
	/** Its CRC (FCrc::StrCrc32) when LiquidUv was last brought in line with it. */
	constexpr uint32 MaterialLiquidBlockCrc = 0xdf4140d3u;

	/** Where in the map the material reads a direction's water, in texels, step for step. */
	FVector2D LiquidUv(const FVector& U, int32 N)
	{
		const FVector A = U.GetAbs();
		double Fx, Fy, Sx, Sy;
		if (A.X >= A.Y && A.X >= A.Z) { Fx = U.X > 0.0 ? 0.0 : 1.0; Fy = 0.0; Sx = U.Y / U.X; Sy = U.Z / A.X; }
		else if (A.Y >= A.Z) { Fx = U.Y > 0.0 ? 2.0 : 0.0; Fy = U.Y > 0.0 ? 0.0 : 1.0; Sx = -U.X / U.Y; Sy = U.Z / A.Y; }
		else { Fx = U.Z > 0.0 ? 1.0 : 2.0; Fy = 1.0; Sx = U.Y / A.Z; Sy = -U.X / U.Z; }
		auto Along = [N](double S) { return 1.0 + FMath::Clamp((FMath::Atan(S) * 1.2732395447 + 1.0) * 0.5 * N, 0.0, (double)N); };
		return FVector2D(Fx * (N + 2) + Along(Sx), Fy * (N + 2) + Along(Sy));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandLiquidsTest, "Slonk.Land.Liquids", SLONK_TEST_FLAGS)
bool FSlonkLandLiquidsTest::RunTest(const FString& Parameters)
{
	// ---- the colours: a world's own water with nothing in it, whatever its water is; and each thing in it its own way ----
	FLiquidWorld Look;
	for (const FLinearColor& Own : { FLinearColor(0.06f, 0.16f, 0.17f), FLinearColor(0.09f, 0.07f, 0.22f), FLinearColor(0.035f, 0.03f, 0.022f), FLinearColor(0.16f, 0.24f, 0.04f) })
	{
		FLiquidWorld At;
		At.Fresh = Own;
		const FLinearColor C = FLandLiquids::ColourOf(FLiquidMix(), At);
		TestTrue(FString::Printf(TEXT("clear water the world's own (%.3f %.3f %.3f)"), C.R, C.G, C.B), C.Equals(FLinearColor(Own.R, Own.G, Own.B, 1.f), 0.002f));
	}
	double Clear = 0.0;
	const FLinearColor Plain = FLandLiquids::ColourOf(FLiquidMix(), Look, &Clear);
	auto With = [&](TFunctionRef<void(FLiquidMix&)> Put, double& See) { FLiquidMix X; Put(X); return FLandLiquids::ColourOf(X, Look, &See); };
	double See = 0.0;
	FLinearColor C = With([](FLiquidMix& X) { X.Silt = 0.6f; }, See);
	TestTrue(TEXT("mud: brown, brighter, and nothing seen a metre down"), C.R > C.G && C.G > C.B && C.R > 2.f * Plain.R && See < 1.0);
	C = With([](FLiquidMix& X) { X.Flour = 0.4f; }, See);
	TestTrue(TEXT("rock flour: a milky turquoise"), C.G > 2.f * Plain.G && C.B > 2.f * Plain.B && C.B > 1.3f * C.R && See < 0.3 * Clear);
	C = With([](FLiquidMix& X) { X.Humus = 1.f; }, See);
	TestTrue(TEXT("peat: dark, and browner than blue"), C.G < 0.5f * Plain.G && C.R > 2.f * C.B && See < 0.5 * Clear);
	C = With([](FLiquidMix& X) { X.Algae = 1.f; }, See);
	TestTrue(TEXT("algae: green"), C.G > 1.8f * C.R && C.G > 1.8f * C.B);
	C = With([](FLiquidMix& X) { X.Pure = 1.f; }, See);
	TestTrue(TEXT("the purest: blue"), C.B > 1.8f * C.G && C.B > 1.5f * Plain.B);
	C = With([](FLiquidMix& X) { X.Salt = 1.f; X.Pink = 1.f; }, See);
	TestTrue(TEXT("strong brine something lives in: pink"), C.R > 1.4f * C.G && C.R > C.B && C.B > C.G);
	C = With([](FLiquidMix& X) { X.Rust = 1.f; }, See);
	TestTrue(TEXT("iron: rust"), C.R > 1.3f * C.G && C.G > 1.5f * C.B);
	C = With([](FLiquidMix& X) { X.Sulphur = 1.f; }, See);
	TestTrue(TEXT("sulphur: a pale blue green"), C.G > 2.f * C.R && C.B > 1.5f * C.R && C.G > 1.5f * Plain.G);
	for (const double M : { 0.2, 1.0, 5.0, 12.0 }) { TestTrue(TEXT("how far one sees kept in the murk and read back"), FMath::IsNearlyEqual(FLandLiquids::SeeOf(FLandLiquids::MurkOf(M)), M, 1.0e-6)); }

	// ---- an Earth's waters, and the same land with nothing alive on it ----
	const FPlanetTerrainParams P = APlanetBody::ParamsForCheck(EPlanetArchetype::Terrestrial, 6371.0, 1);
	constexpr int32 N = 256, NN = N * N;
	TSharedRef<FLandModel, ESPMode::ThreadSafe> M = SlonkLand::Build(P, N);
	TestFalse(TEXT("a model not worn has no waters"), SlonkLand::MakeLiquids(*M, P, Look)->IsValid());
	SlonkLand::Erode(*M, P);
	const TSharedRef<FLandLiquids, ESPMode::ThreadSafe> L = SlonkLand::MakeLiquids(*M, P, Look), Again = SlonkLand::MakeLiquids(*M, P, Look);
	FLiquidWorld Barren = Look;
	Barren.Life = 0.f;
	const TSharedRef<FLandLiquids, ESPMode::ThreadSafe> Bare = SlonkLand::MakeLiquids(*M, P, Barren);
	if (!TestTrue(TEXT("the waters made"), L->IsValid() && Again->IsValid() && Bare->IsValid() && L->Lakes.Num() > 100)) { return false; }
	TestTrue(TEXT("the same each time"), L->Map == Again->Map);
	auto DirOf = [&](int32 Cell) { return M->CellDir(Cell / NN, (Cell % NN) % N, (Cell % NN) / N); };

	// Which cells drain into each, for what lies above a lake.
	TArray<TArray<int32>> Into;
	Into.SetNum(6 * NN);
	for (int32 X = 0; X < 6 * NN; ++X) { const int32 D = M->DownOf(X); if (D >= 0) { Into[D].Add(X); } }
	int32 Milky = 0, MilkyWarm = 0, Shut = 0, ShutFresh = 0, OpenSalt = 0, Alive = 0, Kinds = 0;
	double Mud[2] = { 0.0, 0.0 };
	TSet<FString> Names;
	for (int32 i = 0; i < L->Lakes.Num(); ++i)
	{
		const FLiquidLake& Lk = L->Lakes[i];
		const FLiquidMix& X = Lk.Mix;
		Names.Add(FLandLiquids::Describe(X));
		if (Lk.Kind == 1) { ++Shut; ShutFresh += X.Salt < 0.08f ? 1 : 0; }
		if (Lk.Kind == 0) { OpenSalt += X.Salt > 0.31f ? 1 : 0; }
		const FLiquidMix& B = Bare->Lakes[i].Mix;
		Alive += B.Humus > 0.f || B.Algae > 0.f || B.Pink > 0.f ? 1 : 0;
		Mud[0] += X.Silt; Mud[1] += B.Silt;
		if (X.Flour < 0.03f) { continue; }
		++Milky;
		// (Ice over rock somewhere on the land that drains to it, its own cells aside.)
		TArray<int32> Look2;
		for (const TPair<int32, int32>& At : L->LakeOf) { if (At.Value == i) { Look2.Add(At.Key); } }
		const int32 Own = Look2.Num();
		bool bIce = false;
		for (int32 k = 0; k < Look2.Num() && !bIce && Look2.Num() < 20000; ++k)
		{
			bIce = (k >= Own || M->Lake[Look2[k]] < 100.f) && (ERock)M->Rock[Look2[k]] != ERock::Ice && SlonkTerrain::TemperatureN(P, DirOf(Look2[k]), M->Surface[Look2[k]]) < 0.0;
			// (Up to the next lakes' own cells, not their arms over the shallows, whose cells drain past them.)
			for (const int32 U : Into[Look2[k]]) { if (M->Lake[U] < 100.f || !L->LakeOf.Contains(U)) { Look2.AddUnique(U); } else if (L->LakeOf[U] != i) { bIce |= L->Lakes[L->LakeOf[U]].Mix.Flour > 0.f; } }
		}
		MilkyWarm += bIce ? 0 : 1;
	}
	Kinds = Names.Num();
	AddInfo(FString::Printf(TEXT("%d lakes of %d kinds: %d milky (%d with no ice over them), %d closed; %.3f of mud on the mean, %.3f with nothing alive; %.2f s"), L->Lakes.Num(), Kinds, Milky, MilkyWarm, Shut, Mud[0] / L->Lakes.Num(), Mud[1] / L->Lakes.Num(), L->Seconds));
	TestTrue(TEXT("lakes of many kinds on one world"), Kinds >= 7);
	TestTrue(TEXT("rock flour only below ice"), Milky > 10 && MilkyWarm == 0);
	TestTrue(TEXT("a closed lake salt, an open one never strongly"), Shut > 0 && ShutFresh == 0 && OpenSalt == 0);
	TestEqual(TEXT("with nothing alive, no peat, no algae and nothing pink"), Alive, 0);
	TestTrue(TEXT("and more mud, with nothing to hold the soil"), Mud[1] > 1.5 * Mud[0]);

	// ---- laid out: a lake's cells all its colour; a river's colour running on down it; the open sea untouched ----
	int32 Odd = 0, Runs = 0, Jumps = 0, Sea = 0, Stained = 0, Glass = 0;
	// (Where each river runs out, and how far its water may reach: 0.8 km for each root of a m3 a second, and a cell and a half.)
	TArray<TPair<FVector, double>> Mouths;
	const double CellCm = P.RadiusCm * UE_DOUBLE_PI / (2.0 * N);
	for (int32 X = 0; X < 6 * NN; ++X)
	{
		const int32 D = M->DownOf(X);
		if (D >= 0 && M->IsRiver(X) && M->Down[D] == 255 && M->Surface[D] <= 0.f) { Mouths.Emplace(DirOf(D), (8.0e4 * FMath::Sqrt(M->DischargeM3s(X)) + 1.6 * CellCm) / P.RadiusCm); }
	}
	int32 Astray = 0, ByTheSea = 0, Stains = 0;
	TMap<int32, FColor> Of;
	for (const TPair<int32, int32>& At : L->LakeOf)
	{
		// (One colour, and one murk but beside the sea, which would be stained by it.)
		FColor Px = L->Map[At.Key];
		bool bBySea = false;
		for (int32 K = 0; K < 8; ++K) { const int32 Nb = M->Neighbour(At.Key, K); bBySea |= M->Down[Nb] == 255 && M->Surface[Nb] <= 0.f; }
		double SeeM = 0.0;
		FLandLiquids::ColourOf(L->Lakes[At.Value].Mix, Look, &SeeM);
		const int32 Murk = FMath::RoundToInt32(255.0 * FLandLiquids::MurkOf(SeeM));
		if (bBySea) { ByTheSea += Murk > FLandLiquids::CoastMurk ? 1 : 0; Stains += Px.A > FLandLiquids::CoastMurk ? 1 : 0; }
		Odd += FMath::Abs(Px.A - (bBySea ? FMath::Min<int32>(Murk, FLandLiquids::CoastMurk) : Murk)) > 1 ? 1 : 0;
		Px.A = 0;
		if (const FColor* Had = Of.Find(At.Value)) { Odd += *Had == Px ? 0 : 1; } else { Of.Add(At.Value, Px); }
	}
	AddInfo(FString::Printf(TEXT("%d places of murky lakes by the sea, %d of them staining it"), ByTheSea, Stains));
	TestTrue(TEXT("no lake by the sea stains it"), ByTheSea > 0 && Stains == 0);
	for (int32 X = 0; X < 6 * NN; ++X)
	{
		if (M->Down[X] == 255 && M->Surface[X] <= 0.f)
		{
			++Sea;
			if (L->Map[X].A == 0) { continue; }
			++Stained;
			const FVector D = DirOf(X);
			Astray += Mouths.ContainsByPredicate([&](const TPair<FVector, double>& At) { return FVector::Dist(At.Key, D) <= At.Value; }) ? 0 : 1;
			continue;
		}
		// (No land without a colour of water that can be seen: the field's own canyon rivers run where the model has none.)
		Glass += L->Map[X].A < 20 || (L->Map[X].R == 0 && L->Map[X].G == 0) ? 1 : 0;
		const int32 D = M->DownOf(X);
		if (D < 0 || !M->IsRiver(X) || !M->IsRiver(D) || L->LakeOf.Contains(X) || L->LakeOf.Contains(D) || M->Flow[X] < 0.985f * M->Flow[D]) { continue; }
		// (Less than one part in 65 joining it: a twentieth, off steep bare ground, is mud enough to cloud it.)
		const FColor A = L->Map[X], B = L->Map[D];
		++Runs;
		Jumps += FMath::Max3(FMath::Abs(A.R - B.R), FMath::Abs(A.G - B.G), FMath::Abs(A.B - B.B)) > 12 ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("%d reaches with next to nothing joining them, %d of them changing colour; %.2f%% of the sea coloured by %d rivers, %d places of it off any; %.4f%% of the water not handed on"), Runs, Jumps, 100.0 * Stained / FMath::Max(Sea, 1), Mouths.Num(), Astray, 100.0 * L->Lost));
	TestEqual(TEXT("each lake one colour"), Odd, 0);
	TestTrue(TEXT("a river keeps its colour where nothing joins it"), Runs > 1000 && Jumps == 0);
	TestTrue(TEXT("the sea coloured off the rivers' mouths and nowhere else"), Stained > 0 && Astray == 0);
	TestEqual(TEXT("clear water, not none, on land off the model's rivers and lakes"), Glass, 0);
	TestTrue(TEXT("the water that falls handed on to the sea or a closed lake"), L->Lost < 1.0e-5);

	// ---- as the ground's material finds it (terrain_material.py's reading of LiquidMap, step for step) ----
	FString Code;
	const FString Block = MaterialLiquidBlock(Code);
	const uint32 BlockCrc = FCrc::StrCrc32(*Block);
	AddInfo(FString::Printf(TEXT("terrain_material.py's reading of the map: %d characters, CRC 0x%08x (0x%08x when the copy was made)"), Block.Len(), BlockCrc, MaterialLiquidBlockCrc));
	TestFalse(TEXT("the material's reading of the map is found in terrain_material.py"), Block.IsEmpty());
	TestEqual(TEXT("the copy is of the material's reading as it is now"), BlockCrc, MaterialLiquidBlockCrc);
	// (And the material the game loads is the one made from the script as it is now: it keeps its code as plain text.)
	{
		TArray<uint8> Asset;
		FFileHelper::LoadFileToArray(Asset, *FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Slonk/Materials/M_PlanetTerrain.uasset")));
		const FTCHARToUTF8 Want(*Code);
		const FAnsiStringView Bytes(reinterpret_cast<const ANSICHAR*>(Asset.GetData()), Asset.Num());
		TestTrue(TEXT("the material holds the script's code as it is now (else run tools/planet_materials/terrain_material.py)"), Want.Length() > 50000 && Bytes.Contains(FAnsiStringView(reinterpret_cast<const ANSICHAR*>(Want.Get()), Want.Length()), ESearchCase::CaseSensitive));
	}
	if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Slonk/Materials/M_PlanetTerrain.M_PlanetTerrain")))
	{
		float Had = -1.f;
		UTexture* Tx = nullptr;
		TestTrue(TEXT("the material has the map and its size"), Mat->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("LiquidN")), Had) && Had == 0.f && Mat->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("LiquidMap")), Tx) && Tx);
	}
	else { AddError(TEXT("no ground material")); }
	TArray<FColor> Tex;
	L->ToTexture(*M, Tex);
	const int32 Wide = 3 * L->Side();
	if (!TestEqual(TEXT("three faces by two, each with a texel more about it"), Tex.Num(), Wide * 2 * L->Side())) { return false; }
	int32 Wrong = 0;
	for (int32 i = 0; i < 20000; ++i)
	{
		const double Z = 1.0 - 2.0 * (i + 0.5) / 20000.0, R = FMath::Sqrt(1.0 - Z * Z), Ph = i * 2.399963229728653;
		const FVector U(R * FMath::Cos(Ph), R * FMath::Sin(Ph), Z);
		const FVector2D At = LiquidUv(U, N);
		Wrong += Tex[(int32)At.Y * Wide + (int32)At.X] == L->Map[M->CellAt(U)] ? 0 : 1;
	}
	// (A place on the line between two cells may fall either side of it.)
	TestTrue(FString::Printf(TEXT("the material reads each place its own cell (%d of 20000 not)"), Wrong), Wrong < 10);
	// (And over the cube's edges it runs on: read just either side of one, between the texels as the card does, the same.)
	auto Read = [&](const FVector& U)
	{
		const FVector2D At = LiquidUv(U, N) - FVector2D(0.5, 0.5);
		const int32 X0 = FMath::FloorToInt32(At.X), Y0 = FMath::FloorToInt32(At.Y);
		const float Tx = (float)(At.X - X0), Ty = (float)(At.Y - Y0);
		auto Px = [&](int32 X, int32 Y) { const FColor& C0 = Tex[Y * Wide + X]; return FVector4f(C0.R, C0.G, C0.B, C0.A); };
		return FMath::Lerp(FMath::Lerp(Px(X0, Y0), Px(X0 + 1, Y0), Tx), FMath::Lerp(Px(X0, Y0 + 1), Px(X0 + 1, Y0 + 1), Tx), Ty);
	};
	int32 Steps = 0, Near = 0, Apart = 0;
	for (int32 F = 0; F < 6; ++F)
	{
		for (int32 i = 0; i < 4 * 4000; ++i)
		{
			const double Along = -0.999 + 1.998 * ((i / 4) + 0.5) / 4000.0, Out = i % 2 ? 1.0 : -1.0;
			auto Edge = [&](double Over) { return i % 4 < 2 ? SlonkTerrain::CubeDir(F, Out * Over, Along) : SlonkTerrain::CubeDir(F, Along, Out * Over); };
			const FVector In = Edge(1.0 - 1.0e-6), Past = Edge(1.0 + 1.0e-6);
			const FVector4f Da = Read(In) - Read(Past);
			++Near;
			Steps += FMath::Max(FMath::Max3(FMath::Abs(Da.X), FMath::Abs(Da.Y), FMath::Abs(Da.Z)), FMath::Abs(Da.W)) > 12.f ? 1 : 0;
			const FColor Ca = L->Map[M->CellAt(In)], Cb = L->Map[M->CellAt(Past)];
			Apart += FMath::Max(FMath::Max3(FMath::Abs(Ca.R - Cb.R), FMath::Abs(Ca.G - Cb.G), FMath::Abs(Ca.B - Cb.B)), FMath::Abs(Ca.A - Cb.A)) > 12 ? 1 : 0;
		}
	}
	AddInfo(FString::Printf(TEXT("%d places on the cube's edges: at %d the cells either side differ, at %d the water steps"), Near, Apart, Steps));
	TestTrue(TEXT("the water's colour runs on over the cube's edges"), Apart > 500 && Steps < Apart / 20);

	// ---- and tells a lake from the sea by its mesh: the sea's points marked, a lake's not, both as still water ----
	{
		FPlanetTerrainParams Pl = P;
		Pl.Land = M;
		// (Well in: the cell and all about it in the one lake, or all in the sea. A lake has its islands there, and a tenth of it dry.)
		auto LakeWellIn = [&](int32 X) { const int32* Id = L->LakeOf.Find(X); bool bIn = Id != nullptr; for (int32 K = 0; K < 8 && bIn; ++K) { const int32* Nb = L->LakeOf.Find(M->Neighbour(X, K)); bIn = Nb && *Nb == *Id; } return bIn; };
		auto IsSea = [&](int32 X) { return M->Down[X] == 255 && M->Surface[X] <= 0.f; };
		auto SeaWellIn = [&](int32 X) { bool bIn = IsSea(X); for (int32 K = 0; K < 8 && bIn; ++K) { bIn = IsSea(M->Neighbour(X, K)); } return bIn; };
		constexpr int32 Depth = 7, Side = 1 << Depth;
		int32 Chunks[2] = { 0, 0 }, Points[2] = { 0, 0 }, Wet[2] = { 0, 0 }, Mismarked[2] = { 0, 0 };
		TArray<FVector> Dirs;
		TArray<FVector3f> Water;
		for (int32 q = 0; q < 6 * NN && (Chunks[0] < 6 || Chunks[1] < 6); ++q)
		{
			const int32 X = (int32)(((int64)q * 100003LL + 77) % (6 * NN)), Of2 = LakeWellIn(X) ? 0 : SeaWellIn(X) ? 1 : -1;
			if (Of2 < 0 || Chunks[Of2] >= 6) { continue; }
			++Chunks[Of2];
			int32 F = 0; double U = 0.0, V = 0.0;
			SlonkTerrain::FaceUV(DirOf(X), F, U, V);
			UPlanetTerrainComponent::BuildChunkWaterForTest(Pl, F, Depth, FMath::Clamp((int64)((U + 1.0) * 0.5 * Side), 0, Side - 1), FMath::Clamp((int64)((V + 1.0) * 0.5 * Side), 0, Side - 1), 64, Dirs, Water);
			for (int32 k = 0; k < Dirs.Num(); ++k)
			{
				const int32 At = M->CellAt(Dirs[k]);
				if (Of2 == 0 ? !LakeWellIn(At) : !SeaWellIn(At)) { continue; }
				++Points[Of2];
				Wet[Of2] += Water[k].Y > 0.f ? 1 : 0;
				Mismarked[Of2] += Water[k].X != (Of2 == 1 && Water[k].Y > 0.f ? 1.f : 0.f) ? 1 : 0;
			}
		}
		AddInfo(FString::Printf(TEXT("the mesh's marks: %d points well inside %d lakes, %d of them under water, %d marked as the sea's; %d well out in %d places of the sea, %d under water, %d not marked so"),
			Points[0], Chunks[0], Wet[0], Mismarked[0], Points[1], Chunks[1], Wet[1], Mismarked[1]));
		TestTrue(TEXT("a lake's points are still water and never the sea's"), Points[0] > 1000 && Wet[0] > 0.8 * Points[0] && Mismarked[0] == 0);
		TestTrue(TEXT("the sea's are marked"), Points[1] > 1000 && Wet[1] > 0.9 * Points[1] && Mismarked[1] == 0);
	}

	// ---- and none on a world without water ----
	const FPlanetTerrainParams Dry = APlanetBody::ParamsForCheck(EPlanetArchetype::Moon, 1737.0, 1);
	const TSharedRef<FLandModel, ESPMode::ThreadSafe> Airless = SlonkLand::Build(Dry, 64);
	SlonkLand::Erode(*Airless, Dry);
	TestFalse(TEXT("an airless moon has no waters"), SlonkLand::MakeLiquids(*Airless, Dry, Look)->IsValid());

	// ---- a Titan's: methane, which dissolves no salt, over ice, which grinds to no flour ----
	{
		const FPlanetTerrainParams Pt = APlanetBody::ParamsForCheck(EPlanetArchetype::Moon, 2575.0, 1, INDEX_NONE, true);
		const TSharedRef<FLandModel, ESPMode::ThreadSafe> Mt = SlonkLand::Build(Pt, 128);
		SlonkLand::Erode(*Mt, Pt);
		FLiquidWorld Hazy;
		Hazy.Fresh = FLinearColor(0.035f, 0.03f, 0.022f); Hazy.Life = 0.f; Hazy.DarkWash = 0.9f;
		const TSharedRef<FLandLiquids, ESPMode::ThreadSafe> Lt = SlonkLand::MakeLiquids(*Mt, Pt, Hazy);
		int32 Closed = 0, Wrongly = 0;
		for (const FLiquidLake& Lk : Lt->Lakes) { Closed += Lk.Kind == 1 ? 1 : 0; Wrongly += Lk.Mix.Salt > 0.f || Lk.Mix.Pink > 0.f || Lk.Mix.Flour > 0.f || Lk.Mix.Sulphur > 0.f || Lk.Mix.Rust > 0.f || Lk.Mix.Pure > 0.f ? 1 : 0; }
		AddInfo(FString::Printf(TEXT("a Titan: %d lakes, %d closed"), Lt->Lakes.Num(), Closed));
		TestTrue(TEXT("a Titan's lakes hold no brine, no flour, no sulphur and no iron"), Lt->Lakes.Num() > 100 && Closed > 0 && Wrongly == 0);
	}
	return true;
}

#endif
