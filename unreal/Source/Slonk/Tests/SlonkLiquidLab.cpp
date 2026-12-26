// Slonk - headless pictures of what the lakes and rivers of some worlds carry (LandLiquids.h): each world from above, longitude
// across and north up, its water in its colours over a grey land, and a closer look at the four places with the most kinds of
// water side by side. Under "Lab." (it writes pictures, to Saved/LandLab/liquids, and holds nothing): tools/run_tests.sh Lab.Liquids.
// The worlds' land is kept beside the pictures, so a second run takes seconds.
#include "CoreMinimal.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "../LandLiquids.h"
#include "../PlanetBody.h"
#include "../PlanetTerrain.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLiquidLab, "Lab.Liquids", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkLiquidLab::RunTest(const FString& Parameters)
{
	const FString Out = FPaths::ProjectSavedDir() / TEXT("LandLab/liquids"), Kept = Out / TEXT("land");
	IFileManager::Get().MakeDirectory(*Kept, true);
	struct FWorld { const TCHAR* Name; EPlanetArchetype Kind; double Km; int32 Seed; bool bHazy; FLiquidWorld Look; };
	FLiquidWorld Earth, Bare, Desert, Titan;
	Bare.Life = 0.f; Bare.Ground = FLinearColor(0.42f, 0.24f, 0.13f);
	Desert.Life = 0.25f; Desert.Ground = FLinearColor(0.55f, 0.36f, 0.2f);
	Titan.Life = 0.f; Titan.DarkWash = 0.9f; Titan.Fresh = FLinearColor(0.035f, 0.03f, 0.022f); Titan.Ground = FLinearColor(0.4f, 0.27f, 0.14f);
	const FWorld Worlds[] = {
		{ TEXT("earth"), EPlanetArchetype::Terrestrial, 6371.0, 1, false, Earth },
		{ TEXT("lifeless"), EPlanetArchetype::Terrestrial, 6371.0, 1, false, Bare },
		{ TEXT("dry"), EPlanetArchetype::Terrestrial, 6000.0, 2, false, Desert },
		{ TEXT("titan"), EPlanetArchetype::Moon, 2575.0, 1, true, Titan },
	};
	auto Srgb = [](const FLinearColor& C, double Shade) { return FLinearColor(C.R * Shade, C.G * Shade, C.B * Shade).ToFColor(true); };
	for (const FWorld& Wd : Worlds)
	{
		FPlanetTerrainParams P = APlanetBody::ParamsForCheck(Wd.Kind, Wd.Km, Wd.Seed, INDEX_NONE, Wd.bHazy);
		if (FCString::Strcmp(Wd.Name, TEXT("dry")) == 0) { P.Moisture = 0.12f; P.SeaLevel = 0.2f; }
		TSharedRef<FLandModel, ESPMode::ThreadSafe> M = MakeShared<FLandModel, ESPMode::ThreadSafe>();
		const uint64 Fp = SlonkLand::Fingerprint(P, SlonkLand::GameCells);
		if (!SlonkLand::LoadCached(Fp, *M, Kept))
		{
			*M = MoveTemp(SlonkLand::Build(P, SlonkLand::GameCells).Get());
			SlonkLand::Erode(*M, P);
			SlonkLand::SaveCached(*M, Fp, 4LL << 30, Kept);
		}
		const TSharedRef<FLandLiquids, ESPMode::ThreadSafe> L = SlonkLand::MakeLiquids(*M, P, Wd.Look);
		if (!L->IsValid()) { AddError(FString::Printf(TEXT("%s: no waters"), Wd.Name)); continue; }
		const int32 N = M->N, NN = N * N;
		// ---- the card: its lakes by what they are called, how many and how much of the lakes' ground ----
		TMap<FString, FIntPoint> Kinds;
		int32 All = 0;
		for (const FLiquidLake& Lk : L->Lakes)
		{
			if (!Lk.IsWater()) { continue; }
			FIntPoint& K = Kinds.FindOrAdd(FLandLiquids::Describe(Lk.Mix), FIntPoint::ZeroValue);
			++K.X; K.Y += Lk.Cells; All += Lk.Cells;
		}
		Kinds.ValueSort([](const FIntPoint& A, const FIntPoint& B) { return A.Y > B.Y; });
		FString Card = FString::Printf(TEXT("%s: %d lakes, %.2f s, %.4f%% of the water not handed on:"), Wd.Name, L->Lakes.Num(), L->Seconds, 100.0 * L->Lost);
		for (const TPair<FString, FIntPoint>& K : Kinds) { Card += FString::Printf(TEXT(" %s %d (%.0f%%);"), *K.Key, K.Value.X, 100.0 * K.Value.Y / FMath::Max(All, 1)); }
		UE_LOG(LogTemp, Display, TEXT("LAB liquids: %s"), *Card);
		{
			TArray<float> Deep, Shut;
			for (const FLiquidLake& Lk : L->Lakes) { if (Lk.Kind == 0) { Deep.Add(Lk.DepthCm / 100.f); } else if (Lk.Kind == 1) { Shut.Add(Lk.DepthCm / 100.f); } }
			Deep.Sort(); Shut.Sort();
			auto At = [](const TArray<float>& V, double Q) { return V.Num() ? V[FMath::Min((int32)(Q * V.Num()), V.Num() - 1)] : 0.f; };
			UE_LOG(LogTemp, Display, TEXT("LAB liquids: %s: open lakes' depth, m, at each fifth: %.0f %.0f %.0f %.0f %.0f; closed ones' %.0f %.0f %.0f %.0f %.0f"), Wd.Name,
				At(Deep, 0.1), At(Deep, 0.3), At(Deep, 0.5), At(Deep, 0.7), At(Deep, 0.9), At(Shut, 0.1), At(Shut, 0.3), At(Shut, 0.5), At(Shut, 0.7), At(Shut, 0.9));
		}
		auto Paint = [&](const FVector& D, bool bWide)
		{
			const int32 C = M->CellAt(D);
			const FColor Px = L->Map[C];
			const FLinearColor Water(FMath::Square(Px.R / 255.f), FMath::Square(Px.G / 255.f), FMath::Square(Px.B / 255.f));
			const bool bSea = M->Down[C] == 255 && M->Surface[C] <= 0.f;
			const int32* Id = L->LakeOf.Find(C);
			if (bSea)
			{
				const FLinearColor Sea(0.02f, 0.07f, 0.16f);
				return FMath::Lerp(Sea, Water, FMath::SmoothStep(0.3f, 0.9f, Px.A / 255.f)).ToFColor(true);
			}
			if (Id || M->IsRiver(C)) { return Water.ToFColor(true); }
			(void)bWide;
			const int32 E = M->Neighbour(C, 0);
			const double Shade = FMath::Clamp(1.0 + (M->Surface[C] - M->Surface[E]) / 1.2e5, 0.55, 1.3);
			return Srgb(FLinearColor(0.42f, 0.41f, 0.39f), Shade);
		};
		{
			constexpr int32 W = 2048, H = 1024;
			TArray<FColor> Px;
			Px.SetNumUninitialized(W * H);
			for (int32 y = 0; y < H; ++y)
			{
				for (int32 x = 0; x < W; ++x)
				{
					const double Lon = (x + 0.5) / W * UE_DOUBLE_TWO_PI, Lat = (0.5 - (y + 0.5) / H) * UE_DOUBLE_PI;
					Px[y * W + x] = Paint(FVector(FMath::Cos(Lat) * FMath::Cos(Lon), FMath::Cos(Lat) * FMath::Sin(Lon), FMath::Sin(Lat)), true);
				}
			}
			TArray64<uint8> Png;
			FImageUtils::PNGCompressImageArray(W, H, TArrayView64<const FColor>(Px.GetData(), Px.Num()), Png);
			FFileHelper::SaveArrayToFile(Png, *(Out / FString::Printf(TEXT("%s_world.png"), Wd.Name)));
		}
		// ---- four places closer to, side by side: those with the most kinds of lakes within 600 km ----
		{
			TArray<TPair<double, int32>> Best;
			for (int32 i = 0; i < 4000; ++i)
			{
				const int32 C = (int32)(((int64)i * 1000003LL + 77) % (6 * NN));
				if (M->Surface[C] <= 0.f) { continue; }
				TMap<FString, int32> Here;
				const int32 F = C / NN, R = C % NN;
				for (int32 j = -30; j <= 30; j += 2)
				{
					for (int32 k = -30; k <= 30; k += 2)
					{
						const int32 I = R % N + k, J = R / N + j;
						if (I < 0 || J < 0 || I >= N || J >= N) { continue; }
						const FLiquidLake* Lk = L->LakeAt((F * N + J) * N + I);
						if (Lk) { ++Here.FindOrAdd(FLandLiquids::Describe(Lk->Mix)); }
					}
				}
				double Score = 0.0;
				for (const TPair<FString, int32>& K : Here) { Score += FMath::Min(FMath::Sqrt((double)K.Value), 4.0); }
				Best.Emplace(Score, C);
			}
			Best.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key > B.Key; });
			TArray<FVector> At;
			for (const TPair<double, int32>& B : Best)
			{
				const FVector D = M->CellDir(B.Value / NN, (B.Value % NN) % N, (B.Value % NN) / N);
				bool bNear = false;
				for (const FVector& O : At) { bNear |= FVector::DotProduct(O, D) > 0.97; }
				if (!bNear) { At.Add(D); }
				if (At.Num() == 4) { break; }
			}
			constexpr int32 S = 640;
			TArray<FColor> Px;
			Px.Init(FColor::Black, 4 * S * S);
			for (int32 a = 0; a < At.Num(); ++a)
			{
				const FVector E = FVector::CrossProduct(FVector::ZAxisVector, At[a]).GetSafeNormal(), Nn = FVector::CrossProduct(At[a], E);
				for (int32 y = 0; y < S; ++y)
				{
					for (int32 x = 0; x < S; ++x)
					{
						const double Half = 32.0 * UE_DOUBLE_PI / (2.0 * N);
						Px[((a / 2) * S + y) * 2 * S + (a % 2) * S + x] = Paint((At[a] + E * ((x + 0.5) / S * 2.0 - 1.0) * Half * 1.3 - Nn * ((y + 0.5) / S * 2.0 - 1.0) * Half * 1.3).GetSafeNormal(), false);
					}
				}
			}
			TArray64<uint8> Png;
			FImageUtils::PNGCompressImageArray(2 * S, 2 * S, TArrayView64<const FColor>(Px.GetData(), Px.Num()), Png);
			FFileHelper::SaveArrayToFile(Png, *(Out / FString::Printf(TEXT("%s_places.png"), Wd.Name)));
		}
	}
	return true;
}

#endif
