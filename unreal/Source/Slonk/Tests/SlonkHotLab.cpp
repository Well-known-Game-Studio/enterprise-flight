// Slonk - headless pictures of where the hot springs lie (HotGround.h): a field of basins from above, and one basin close to.
// Under "Lab." (it writes pictures, to Saved/LandLab/hot, and holds nothing): tools/run_tests.sh Lab.Hot. The worlds' land is
// the one Lab.Liquids keeps.
#include "CoreMinimal.h"
#include "Async/ParallelFor.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "../HotGround.h"
#include "../LandLiquids.h"
#include "../PlanetBody.h"
#include "../PlanetTerrain.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkHotLab, "Lab.Hot", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkHotLab::RunTest(const FString& Parameters)
{
	const FString Out = FPaths::ProjectSavedDir() / TEXT("LandLab/hot"), Kept = FPaths::ProjectSavedDir() / TEXT("LandLab/liquids/land");
	IFileManager::Get().MakeDirectory(*Out, true);
	IFileManager::Get().MakeDirectory(*Kept, true);
	struct FWorld { const TCHAR* Name; double Km; int32 Seed; bool bDry; };
	for (const FWorld& Wd : { FWorld{ TEXT("earth"), 6371.0, 1, false }, FWorld{ TEXT("dry"), 6000.0, 2, true } })
	{
		FPlanetTerrainParams P = APlanetBody::ParamsForCheck(EPlanetArchetype::Terrestrial, Wd.Km, Wd.Seed, INDEX_NONE, false);
		if (Wd.bDry) { P.Moisture = 0.12f; P.SeaLevel = 0.2f; }
		TSharedRef<FLandModel, ESPMode::ThreadSafe> M = MakeShared<FLandModel, ESPMode::ThreadSafe>();
		const uint64 Fp = SlonkLand::Fingerprint(P, SlonkLand::GameCells);
		if (!SlonkLand::LoadCached(Fp, *M, Kept))
		{
			*M = MoveTemp(SlonkLand::Build(P, SlonkLand::GameCells).Get());
			SlonkLand::Erode(*M, P);
			SlonkLand::SaveCached(*M, Fp, 4LL << 30, Kept);
		}
		P.Land = M;
		// ---- how much of the land is hot, and how far the nearest basin is from a place on it ----
		constexpr int32 Num = 4000;
		int32 Land = 0, Hot = 0, Wet = 0;
		FVector Hottest = FVector::ZAxisVector;
		double Most = 0.0;
		TArray<double> Far;
		for (int32 i = 0; i < Num; ++i)
		{
			const double Z = 1.0 - 2.0 * (i + 0.5) / Num, Rr = FMath::Sqrt(1.0 - Z * Z), A = i * UE_DOUBLE_PI * (3.0 - FMath::Sqrt(5.0));
			const FVector D(Rr * FMath::Cos(A), Rr * FMath::Sin(A), Z);
			const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, D, 2.0e5);
			if (S.bWater) { continue; }
			++Land;
			const double Heat = FLandLiquids::HeatAt(P, D);
			Hot += Heat > 0.1 ? 1 : 0;
			if (Heat * (0.5 + S.Wet) > Most) { Most = Heat * (0.5 + S.Wet); Hottest = D; }
		}
		TArray<FHotBasin> Basins;
		const double T0 = FPlatformTime::Seconds();
		SlonkHot::BasinsAround(P, Hottest, 6.0e6, Basins);
		const double T1 = FPlatformTime::Seconds();
		int32 Kinds[(int32)EVent::Count] = {}, Vents = 0, Best = -1, BestNum = 0;
		double Greatest = 0.0, Highest = 0.0;
		for (int32 b = 0; b < Basins.Num(); ++b)
		{
			TArray<FHotVent> V;
			SlonkHot::VentsOf(P, Basins[b], V);
			int32 Pools = 0;
			for (const FHotVent& X : V) { ++Kinds[(int32)X.Kind]; ++Vents; Greatest = FMath::Max(Greatest, X.RadiusCm); Highest = FMath::Max(Highest, X.HeightCm); Pools += X.Kind != EVent::Steam ? 1 : 0; }
			if (Pools > BestNum) { BestNum = Pools; Best = b; }
		}
		const double T2 = FPlatformTime::Seconds();
		UE_LOG(LogTemp, Display, TEXT("LAB hot: %s: %.1f%% of the land hot; within 60 km of the hottest: %d basins (%.0f ms), %d vents (%.0f ms): %d pools, %d geysers, %d steam, %d mud; the greatest %.0f m across, the highest geyser %.0f m"),
			Wd.Name, 100.0 * Hot / FMath::Max(Land, 1), Basins.Num(), (T1 - T0) * 1000.0, Vents, (T2 - T1) * 1000.0, Kinds[0], Kinds[1], Kinds[2], Kinds[3], Greatest / 50.0, Highest / 100.0);
		// ---- how many of them have water within the reach of what is drawn on the ground: a basin's stain, a pool's apron ----
		{
			const int32 Take = FMath::Min(Basins.Num(), 300);
			TArray<FIntVector4> Wets; Wets.SetNumZeroed(Take);
			ParallelFor(Take, [&](int32 b)
			{
				const FHotBasin& B = Basins[b];
				auto IsWet = [&](const FVector& Mid, double Reach, double Step)
				{
					const FVector E = FVector::CrossProduct(FMath::Abs(Mid.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, Mid).GetSafeNormal(), N = FVector::CrossProduct(Mid, E);
					int32 In = 0, Of = 0;
					for (double Y = -Reach; Y <= Reach; Y += Step)
					{
						for (double X = -Reach; X <= Reach; X += Step)
						{
							if (X * X + Y * Y > Reach * Reach) { continue; }
							const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, (Mid + (E * X + N * Y) / P.RadiusCm).GetSafeNormal(), 1.0e3);
							++Of; In += S.bWater || FMath::Abs(S.RiverS) < 1.f ? 1 : 0;
						}
					}
					return (double)In / FMath::Max(Of, 1);
				};
				const double Share = IsWet(B.Dir, 1.3 * B.RadiusCm, FMath::Max(0.05 * B.RadiusCm, 1.0e3));
				TArray<FHotVent> V;
				SlonkHot::VentsOf(P, B, V);
				Wets[b].X = Share > 0.0 ? 1 : 0; Wets[b].Y = Share > 0.05 ? 1 : 0; Wets[b].Z = V.Num();
				for (const FHotVent& X : V) { const double Across = X.Kind == EVent::Steam ? 2.6 * X.RadiusCm + 100.0 : X.RadiusCm; Wets[b].W += IsWet(X.Dir, 2.3 * Across, 0.46 * Across) > 0.0 ? 1 : 0; }
			});
			FIntVector4 Sum(0, 0, 0, 0);
			for (const FIntVector4& W : Wets) { Sum += W; }
			UE_LOG(LogTemp, Display, TEXT("LAB hot: %s: of %d basins %d have water within their stain, %d over a twentieth of it; of %d vents %d within their apron"), Wd.Name, Take, Sum.X, Sum.Y, Sum.Z, Sum.W);
		}
		if (Best < 0) { continue; }
		// ---- a picture of a square of ground, hills shaded, with what is on it ----
		auto Picture = [&](const FVector& Mid, double AcrossCm, bool bVents, const TCHAR* Name)
		{
			constexpr int32 S = 900;
			const FVector E = FVector::CrossProduct(FMath::Abs(Mid.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, Mid).GetSafeNormal(), N = FVector::CrossProduct(Mid, E);
			const double Px = AcrossCm / S;
			auto DirOf = [&](double X, double Y) { return (Mid + (E * ((X - S / 2) * Px) + N * ((S / 2 - Y) * Px)) / P.RadiusCm).GetSafeNormal(); };
			TArray<double> H; H.SetNumUninitialized((S + 1) * (S + 1));
			TArray<FColor> Img; Img.SetNumUninitialized(S * S);
			TArray<uint8> Water; Water.SetNumZeroed((S + 1) * (S + 1));
			ParallelFor(S + 1, [&](int32 y) { for (int32 x = 0; x <= S; ++x) { const FPlanetTerrainSample G = SlonkTerrain::SampleStructure(P, DirOf(x, y), Px); H[y * (S + 1) + x] = G.HeightCm; Water[y * (S + 1) + x] = G.bWater ? 1 : 0; } });
			for (int32 y = 0; y < S; ++y)
			{
				for (int32 x = 0; x < S; ++x)
				{
					const int32 K = y * (S + 1) + x;
					const double Shade = FMath::Clamp(0.75 + (H[K] - H[K + 1] + H[K + S + 1] - H[K]) / Px * 0.9, 0.25, 1.3);
					const double Heat = bVents ? 0.0 : FLandLiquids::HeatAt(P, DirOf(x, y));
					FLinearColor C = Water[K] ? FLinearColor(0.05f, 0.12f, 0.25f) : FMath::Lerp(FLinearColor(0.22f, 0.26f, 0.16f), FLinearColor(0.6f, 0.25f, 0.1f), 0.7f * (float)Heat) * (float)Shade;
					Img[y * S + x] = C.ToFColor(true);
				}
			}
			auto Disc = [&](const FVector& D, double Rcm, const FLinearColor& C, bool bRing)
			{
				const FVector O = (D / FVector::DotProduct(D, Mid) - Mid) * P.RadiusCm;
				const double Cx = S / 2 + FVector::DotProduct(O, E) / Px, Cy = S / 2 - FVector::DotProduct(O, N) / Px, R = FMath::Max(Rcm / Px, 1.5);
				for (int32 y = FMath::Max(0, (int32)(Cy - R - 1)); y <= FMath::Min(S - 1, (int32)(Cy + R + 1)); ++y)
				for (int32 x = FMath::Max(0, (int32)(Cx - R - 1)); x <= FMath::Min(S - 1, (int32)(Cx + R + 1)); ++x)
				{
					const double Q = FMath::Sqrt(FMath::Square(x + 0.5 - Cx) + FMath::Square(y + 0.5 - Cy));
					if (Q <= R && (!bRing || Q > R - 2.0)) { Img[y * S + x] = C.ToFColor(true); }
				}
			};
			for (const FHotBasin& B : Basins)
			{
				if (!bVents) { Disc(B.Dir, B.RadiusCm, FMath::Lerp(FLinearColor(0.2f, 0.7f, 1.f), FLinearColor(1.f, 0.85f, 0.1f), B.Acid), false); continue; }
				if (FVector::Dist(B.Dir, Mid) * P.RadiusCm > AcrossCm) { continue; }
				TArray<FHotVent> V;
				SlonkHot::VentsOf(P, B, V);
				for (const FHotVent& X : V)
				{
					if (X.Kind != EVent::Steam) { Disc(X.Dir, X.RadiusCm * 1.5 + 200.0, FLinearColor(0.8f, 0.76f, 0.68f), false); }
				}
				for (const FHotVent& X : V)
				{
					Disc(X.Dir, X.RadiusCm, X.Kind == EVent::Pool ? FLinearColor(0.02f, 0.35f, 0.75f) : X.Kind == EVent::Geyser ? FLinearColor(1.f, 0.1f, 0.1f) : X.Kind == EVent::Mud ? FLinearColor(0.25f, 0.16f, 0.1f) : FLinearColor::White, false);
				}
			}
			TArray64<uint8> Png;
			FImageUtils::PNGCompressImageArray(S, S, TArrayView64<const FColor>(Img.GetData(), Img.Num()), Png);
			FFileHelper::SaveArrayToFile(Png, *(Out / FString::Printf(TEXT("%s_%s.png"), Wd.Name, Name)));
		};
		Picture(Hottest, 1.2e7, false, TEXT("field"));
		Picture(Basins[Best].Dir, 2.6 * Basins[Best].RadiusCm, true, TEXT("basin"));
		UE_LOG(LogTemp, Display, TEXT("LAB hot: %s: the basin drawn, %d vents with water, %.0f m across, acid %.2f, dir:%.6f,%.6f,%.6f"), Wd.Name, BestNum, Basins[Best].RadiusCm / 50.0, Basins[Best].Acid, Basins[Best].Dir.X, Basins[Best].Dir.Y, Basins[Best].Dir.Z);
	}
	return true;
}

#endif
