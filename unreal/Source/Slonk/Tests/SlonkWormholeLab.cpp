// Slonk - the wormhole lab: the set-ups of "Visualizing Interstellar's Wormhole" (James et al. 2015) drawn on the CPU from
// the tables the game will read (Wormhole.h), headless, in seconds, to look at before anything is drawn in the engine.
// Two procedural skies stand in for the paper's: this side's (mouth A's) a deep blue sky ruled in 15-degree latitude and
// longitude, its equator gold and its zero meridian red, with a bright star straight behind the wormhole (it becomes the
// Einstein ring); the far side's (B's) a warm chequer of 10-degree cells with a ringed planet straight ahead.
//
//   fig7_short, fig7_medium, fig7_long  the lensing width 0.05 throat radii, the cylinder 0.01, 1 and 10 long (Fig. 7)
//   fig9_narrow, fig9_wide              the cylinder 1 long, the width 0.014 and 0.43 (Fig. 9)
//   fig11_ring                          Interstellar's wormhole, with the disc's edge (green) and the ring (magenta) as
//                                       the model puts them (Figs. 11 and 12)
//   trip_0 .. trip_7                    through a wormhole with a = 0.5, W = 0.05, looking ahead (Fig. 13)
//   fig3_embedding                      the embedding diagram for a = 1, M = 0.5, the lensing width marked (Fig. 3)
//   sheet, trip_sheet                   the figures side by side
//   card.txt                            the disc and ring against distance, the tables' build times and accuracy
//
// The cameras stand 6.25 throat radii off the mouth's edge, as the paper's do, looking at the wormhole's centre. A run's
// pictures go to Saved/WormholeLab/latest, the run before's to prev.

#include "Misc/AutomationTest.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Async/ParallelFor.h"
#include "ImageUtils.h"
#include "../Wormhole.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace SlonkWormholeLab
{
	constexpr double LabDeg = UE_DOUBLE_PI / 180.0;

	FLinearColor Mix(const FLinearColor& A, const FLinearColor& B, double T) { return A + (B - A) * (float)FMath::Clamp(T, 0.0, 1.0); }

	/** Latitude and longitude of a direction, radians (Z up, longitude from +X toward +Y). */
	void LatLong(const FVector& D, double& Lat, double& Lon)
	{
		Lat = FMath::Asin(FMath::Clamp(D.Z, -1.0, 1.0));
		Lon = FMath::Atan2(D.Y, D.X);
	}

	/** How near a grid line of spacing Step a value lies, in the value's units. */
	double FromLine(double V, double Step)
	{
		const double F = FMath::Fmod(FMath::Abs(V), Step);
		return FMath::Min(F, Step - F);
	}

	/** This side's sky: deep blue, a 15-degree grid, a gold equator and a red zero meridian; a bright star at +X (straight
	 *  behind the wormhole from the cameras), and a few coloured ones. */
	FLinearColor SkyA(const FVector& D)
	{
		double Lat, Lon;
		LatLong(D, Lat, Lon);
		FLinearColor C = Mix(FLinearColor(0.01f, 0.015f, 0.06f), FLinearColor(0.04f, 0.07f, 0.2f), 0.5 + 0.5 * D.Z);
		const double W = 0.22 * LabDeg;
		const double DLat = FromLine(Lat, 15.0 * LabDeg), DLon = FromLine(Lon, 15.0 * LabDeg) * FMath::Cos(Lat);
		if (DLat < W || DLon < W) { C = Mix(C, FLinearColor(0.3f, 0.45f, 0.8f), 0.8); }
		if (FMath::Abs(Lat) < 0.35 * LabDeg) { C = FLinearColor(0.9f, 0.7f, 0.15f); }
		if (FMath::Abs(Lon) * FMath::Cos(Lat) < 0.35 * LabDeg) { C = FLinearColor(0.85f, 0.12f, 0.1f); }
		struct FStar { FVector Dir; FLinearColor Col; double Rad; };
		static const FStar Stars[] = {
			{ FVector(1.0, 0.0, 0.0), FLinearColor(4.0f, 4.0f, 4.0f), 0.7 },
			{ FVector(0.9, 0.35, 0.25), FLinearColor(3.0f, 1.2f, 0.4f), 0.5 },
			{ FVector(0.85, -0.4, -0.3), FLinearColor(0.6f, 1.4f, 3.0f), 0.5 },
			{ FVector(-0.2, 0.7, 0.68), FLinearColor(2.0f, 2.0f, 0.6f), 0.6 } };
		for (const FStar& S : Stars)
		{
			const double A = FMath::Acos(FMath::Clamp(FVector::DotProduct(D, S.Dir.GetSafeNormal()), -1.0, 1.0)) / LabDeg;
			if (A < S.Rad) { C = S.Col; }
			else if (A < 3.0 * S.Rad) { C += S.Col * (float)(0.15 * (3.0 * S.Rad - A) / (2.0 * S.Rad)); }
		}
		return C;
	}

	/** The far side's sky: a warm chequer of 10-degree cells, and a ringed planet a few degrees above +X. */
	FLinearColor SkyB(const FVector& D)
	{
		double Lat, Lon;
		LatLong(D, Lat, Lon);
		const int32 Ci = FMath::FloorToInt32(Lat / (10.0 * LabDeg)) + FMath::FloorToInt32(Lon / (10.0 * LabDeg));
		FLinearColor C = (Ci & 1) ? FLinearColor(0.35f, 0.12f, 0.03f) : FLinearColor(0.75f, 0.38f, 0.08f);
		C = Mix(C, FLinearColor(0.95f, 0.85f, 0.6f), 0.15 + 0.1 * D.Z);
		// The planet: a lit disc 6 degrees across the radius, its ring an ellipse round it in a plane tipped toward the view.
		const FVector P = FVector(1.0, 0.0, 0.1).GetSafeNormal();
		const FVector U = FVector::CrossProduct(FVector::ZAxisVector, P).GetSafeNormal(), V = FVector::CrossProduct(P, U);
		const double Along = FVector::DotProduct(D, P);
		if (Along > 0.0)
		{
			const double X = FVector::DotProduct(D, U) / Along / LabDeg, Y = FVector::DotProduct(D, V) / Along / LabDeg;
			const double Tilt = 0.32;
			const double Ring = FMath::Sqrt(X * X + (Y / Tilt) * (Y / Tilt));
			const bool bRing = Ring > 8.0 && Ring < 12.5 && !(Ring < 10.0 && Ring > 9.4);
			const double Disc = FMath::Sqrt(X * X + Y * Y);
			// (The ring passes in front of the planet below its middle, behind it above.)
			if (bRing && (Y < 0.0 || Disc > 6.0)) { return FLinearColor(0.85f, 0.8f, 0.65f) * (float)(0.6 + 0.4 * (Ring - 8.0) / 4.5); }
			if (Disc < 6.0)
			{
				const double Lit = 0.35 + 0.65 * FMath::Clamp(0.5 + 0.5 * (X / 6.0 * 0.6 + Y / 6.0 * 0.8), 0.0, 1.0);
				const double Band = 0.85 + 0.15 * FMath::Sin(Y * 1.7);
				return FLinearColor(0.95f, 0.8f, 0.5f) * (float)(Lit * Band);
			}
		}
		return C;
	}

	FColor ToSrgb(const FLinearColor& C)
	{
		// (A soft knee so the stars keep their colour.)
		auto Q = [](float V) { const float T = V / (1.f + 0.25f * FMath::Max(V - 1.f, 0.f)); return (uint8)FMath::Clamp(FMath::RoundToInt32(255.f * FMath::Pow(FMath::Clamp(T, 0.f, 1.f), 1.f / 2.2f)), 0, 255); };
		return FColor(Q(C.R), Q(C.G), Q(C.B), 255);
	}

	void SavePng(const TArray<FColor>& Px, int32 W, int32 H, const FString& Path)
	{
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(W, H, TArrayView64<const FColor>(Px.GetData(), Px.Num()), Png);
		FFileHelper::SaveArrayToFile(Png, *Path);
	}

	/** A view from proper distance L (on A's side if positive), looking toward the wormhole's centre and along -e_l, with
	 *  a horizontal field of view; 3 x 3 samples a pixel. The camera's own direction about the centre is -X, so the
	 *  view is along +X, +Z up. Rays are looked up in the tables; this side's sky by the direction they leave in, the far
	 *  side's through the gluing. */
	TArray<FColor> RenderView(const FWormholeMetric& W, const FWormholeTables& T, const FWormholeGlue& Glue, double L, double HFovDeg, int32 Wd, int32 Ht)
	{
		TArray<FColor> Px;
		Px.SetNumUninitialized(Wd * Ht);
		const FVector N0 = -FVector::XAxisVector;
		const double Tx = FMath::Tan(0.5 * HFovDeg * LabDeg), Ty = Tx * Ht / Wd;
		const int32 SS = 3;
		ParallelFor(Ht, [&](int32 Row)
		{
			for (int32 Col = 0; Col < Wd; ++Col)
			{
				FLinearColor Sum(0.f, 0.f, 0.f, 0.f);
				for (int32 Sy = 0; Sy < SS; ++Sy)
				{
					for (int32 Sx = 0; Sx < SS; ++Sx)
					{
						const double U = (Col + (Sx + 0.5) / SS) / Wd * 2.0 - 1.0, V = 1.0 - (Row + (Sy + 0.5) / SS) / Ht * 2.0;
						const FVector N = FVector(1.0, U * Tx, V * Ty).GetSafeNormal();
						const double CosChi = FVector::DotProduct(N, N0);
						FVector Tan = N - CosChi * N0;
						Tan = Tan.SizeSquared() > 1.0e-20 ? Tan.GetSafeNormal() : FVector::YAxisVector;
						const FWormholeRay Ray = T.Look(W, L, CosChi);
						const double Psi = FMath::Min(Ray.Psi, 1.0e6);
						const FVector E = FMath::Cos(Psi) * N0 + FMath::Sin(Psi) * Tan;
						Sum += Ray.Side > 0 ? SkyA(E) : SkyB(Glue.AToB(E));
					}
				}
				Px[Row * Wd + Col] = ToSrgb(Sum / (float)(SS * SS));
			}
		});
		return Px;
	}

	/** A view from anywhere outside mouth A: the camera at P (throat radii, A's world axes) looking along Fwd with Right
	 *  and Up, HFovDeg across, as M_Wormhole draws it with its test skies (the game's `wormhole pose`). */
	TArray<FColor> RenderPose(const FWormholeMetric& W, const FWormholeTables& T, const FWormholeGlue& Glue, const FVector& P, const FVector& Fwd, const FVector& Right, const FVector& Up, double HFovDeg, int32 Wd, int32 Ht, double RideL = TNumericLimits<double>::Max())
	{
		TArray<FColor> Px;
		Px.SetNumUninitialized(Wd * Ht);
		const double Rc = FMath::Max(P.Size(), 1.0001);
		const FVector N0 = P.GetSafeNormal();
		// (Riding, the camera is at proper distance RideL along the wormhole, its direction about the mouth P's.)
		const double L = RideL < TNumericLimits<double>::Max() ? RideL : W.LOfR(Rc);
		const double Tx = FMath::Tan(0.5 * HFovDeg * LabDeg), Ty = Tx * Ht / Wd;
		const int32 SS = 2;
		ParallelFor(Ht, [&](int32 Row)
		{
			for (int32 Col = 0; Col < Wd; ++Col)
			{
				FLinearColor Sum(0.f, 0.f, 0.f, 0.f);
				for (int32 Sy = 0; Sy < SS; ++Sy)
				{
					for (int32 Sx = 0; Sx < SS; ++Sx)
					{
						const double U = (Col + (Sx + 0.5) / SS) / Wd * 2.0 - 1.0, V = 1.0 - (Row + (Sy + 0.5) / SS) / Ht * 2.0;
						const FVector N = (Fwd + U * Tx * Right + V * Ty * Up).GetSafeNormal();
						const double CosChi = FVector::DotProduct(N, N0);
						FVector Tan = N - CosChi * N0;
						Tan = Tan.SizeSquared() > 1.0e-20 ? Tan.GetSafeNormal() : FVector::YAxisVector;
						const FWormholeRay Ray = T.Look(W, L, CosChi);
						const double Psi = FMath::Min(Ray.Psi, 1.0e6);
						const FVector E = FMath::Cos(Psi) * N0 + FMath::Sin(Psi) * Tan;
						Sum += Ray.Side > 0 ? SkyA(E) : SkyB(Glue.AToB(E));
					}
				}
				Px[Row * Wd + Col] = ToSrgb(Sum / (float)(SS * SS));
			}
		});
		return Px;
	}

	/** Circles about the view's centre at angular radii (degrees), drawn into a view from RenderView. */
	void DrawCircle(TArray<FColor>& Px, int32 Wd, int32 Ht, double HFovDeg, double RadiusDeg, const FColor& Col)
	{
		const double Tx = FMath::Tan(0.5 * HFovDeg * LabDeg), Ty = Tx * Ht / Wd;
		const double PxPerRad = Wd / (2.0 * Tx);
		for (int32 Row = 0; Row < Ht; ++Row)
		{
			for (int32 C = 0; C < Wd; ++C)
			{
				const double U = ((C + 0.5) / Wd * 2.0 - 1.0) * Tx, V = (1.0 - (Row + 0.5) / Ht * 2.0) * Ty;
				const double A = FMath::Atan(FMath::Sqrt(U * U + V * V));
				const double Off = FMath::Abs(A - RadiusDeg * LabDeg) * PxPerRad;
				if (Off < 0.7)
				{
					FColor& P = Px[Row * Wd + C];
					P = FColor((P.R + Col.R) / 2, (P.G + Col.G) / 2, (P.B + Col.B) / 2, 255);
				}
			}
		}
	}

	/** The embedding diagram: the wormhole's surface cut through its axis (r across, z up), the lensing width's bounds
	 *  dashed. */
	TArray<FColor> RenderEmbedding(const FWormholeMetric& W, int32 S)
	{
		TArray<FColor> Px;
		Px.Init(FColor(250, 250, 246, 255), S * S);
		const double Span = 4.5;
		auto Plot = [&](double X, double Z, const FColor& C, int32 Thick)
		{
			const int32 Cx = FMath::RoundToInt32((X / Span * 0.5 + 0.5) * (S - 1)), Cy = FMath::RoundToInt32((0.5 - Z / Span * 0.5) * (S - 1));
			for (int32 Dy = -Thick; Dy <= Thick; ++Dy) { for (int32 Dx = -Thick; Dx <= Thick; ++Dx)
			{
				const int32 X2 = Cx + Dx, Y2 = Cy + Dy;
				if (X2 >= 0 && X2 < S && Y2 >= 0 && Y2 < S) { Px[Y2 * S + X2] = C; }
			} }
		};
		for (int32 K = 0; K < S; ++K)
		{
			const double V = (double)K / (S - 1) * 2.0 * Span - Span;
			Plot(V, 0.0, FColor(200, 200, 200, 255), 0);
			Plot(0.0, V, FColor(200, 200, 200, 255), 0);
		}
		const double Wd = W.M * FWormholeMetric::WidthOverMass();
		for (int32 K = 0; K < S; K += 6)
		{
			const double Z = (double)K / (S - 1) * 2.0 * Span - Span;
			Plot(1.0 + Wd, Z, FColor(220, 120, 40, 255), 0);
			Plot(-(1.0 + Wd), Z, FColor(220, 120, 40, 255), 0);
			Plot(1.0, Z, FColor(120, 160, 220, 255), 0);
			Plot(-1.0, Z, FColor(120, 160, 220, 255), 0);
		}
		for (int32 K = 0; K <= 4000; ++K)
		{
			const double L = -6.0 + 12.0 * K / 4000.0;
			const double R = W.R(L), Z = W.EmbeddingZ(L);
			Plot(R, Z, FColor(20, 30, 60, 255), 1);
			Plot(-R, Z, FColor(20, 30, 60, 255), 1);
		}
		return Px;
	}

	/** Tiles side by side, Cols to a row, with a gap. */
	TArray<FColor> Sheet(const TArray<TArray<FColor>>& Tiles, int32 Wd, int32 Ht, int32 Cols, int32& OutW, int32& OutH)
	{
		const int32 Gap = 6, Rows = (Tiles.Num() + Cols - 1) / Cols;
		OutW = Cols * Wd + (Cols + 1) * Gap;
		OutH = Rows * Ht + (Rows + 1) * Gap;
		TArray<FColor> Px;
		Px.Init(FColor(30, 30, 30, 255), OutW * OutH);
		for (int32 I = 0; I < Tiles.Num(); ++I)
		{
			const int32 X0 = Gap + (I % Cols) * (Wd + Gap), Y0 = Gap + (I / Cols) * (Ht + Gap);
			for (int32 Y = 0; Y < Ht; ++Y) { for (int32 X = 0; X < Wd; ++X) { Px[(Y0 + Y) * OutW + X0 + X] = Tiles[I][Y * Wd + X]; } }
		}
		return Px;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWormholeLabFigures, "Lab.Wormhole.Figures", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkWormholeLabFigures::RunTest(const FString& Parameters)
{
	using namespace SlonkWormholeLab;
	const double T0 = FPlatformTime::Seconds();
	const FString Root = FPaths::ProjectSavedDir() / TEXT("WormholeLab"), Out = Root / TEXT("latest"), Prev = Root / TEXT("prev");
	IFileManager& Fm = IFileManager::Get();
	Fm.DeleteDirectory(*Prev, false, true);
	if (Fm.DirectoryExists(*Out)) { Fm.Move(*Prev, *Out); }
	Fm.MakeDirectory(*Out, true);
	const FWormholeGlue Glue = FWormholeGlue::Straight(FVector::XAxisVector);
	const int32 Wd = 640, Ht = 360;
	FString Card = TEXT("Wormhole lab: the set-ups of James et al. 2015, from the tables (Wormhole.h)\n\n");
	Card += FString::Printf(TEXT("Lensing width over lensing mass: %.6f\n\n"), FWormholeMetric::WidthOverMass());

	struct FFig { FString Name; FWormholeMetric W; double HFov; };
	const TArray<FFig> Figs = {
		{ TEXT("fig7_short"), FWormholeMetric::Dneg(0.01, 0.05), 45.0 },
		{ TEXT("fig7_medium"), FWormholeMetric::Dneg(1.0, 0.05), 45.0 },
		{ TEXT("fig7_long"), FWormholeMetric::Dneg(10.0, 0.05), 45.0 },
		{ TEXT("fig9_narrow"), FWormholeMetric::Dneg(1.0, 0.014), 45.0 },
		{ TEXT("fig9_wide"), FWormholeMetric::Dneg(1.0, 0.43), 45.0 },
		{ TEXT("fig11_ring"), FWormholeMetric::Interstellar(), 45.0 } };
	TArray<TArray<FColor>> Tiles;
	Card += TEXT("figure       2a     W      tables s   camera r   disc deg   ring deg\n");
	for (const FFig& F : Figs)
	{
		const double Tb = FPlatformTime::Seconds();
		FWormholeTables T;
		T.Build(F.W);
		const double Built = FPlatformTime::Seconds() - Tb;
		const double L = F.W.A + 6.25, Rc = F.W.R(L);
		const double Disc = FWormholeMetric::DiscRadius(Rc) / LabDeg, Ring = F.W.RingRadius(Rc) / LabDeg;
		TArray<FColor> Px = RenderView(F.W, T, Glue, L, F.HFov, Wd, Ht);
		SavePng(Px, Wd, Ht, Out / (F.Name + TEXT(".png")));
		if (F.Name == TEXT("fig11_ring"))
		{
			DrawCircle(Px, Wd, Ht, F.HFov, Disc, FColor(40, 230, 60, 255));
			DrawCircle(Px, Wd, Ht, F.HFov, Ring, FColor(240, 40, 220, 255));
			SavePng(Px, Wd, Ht, Out / TEXT("fig11_ring_marked.png"));
		}
		Tiles.Add(MoveTemp(Px));
		Card += FString::Printf(TEXT("%-12s %-6.3g %-6.3g %-10.2f %-10.4f %-10.4f %.4f\n"), *F.Name, 2.0 * F.W.A, F.W.M * FWormholeMetric::WidthOverMass(), Built, Rc, Disc, Ring);
	}

	// Through a wormhole with a = 0.5 and W = 0.05 (the paper's Fig. 13), looking ahead.
	{
		const FWormholeMetric W = FWormholeMetric::Dneg(1.0, 0.05);
		FWormholeTables T;
		T.Build(W);
		const TArray<double> Ls = { 6.75, 2.5, 1.0, 0.5, 0.0, -0.5, -1.5, -6.75 };
		TArray<TArray<FColor>> Trip;
		Card += TEXT("\nThe trip (2a 1, W 0.05, 90 degrees across): l ");
		for (int32 I = 0; I < Ls.Num(); ++I)
		{
			TArray<FColor> Px = RenderView(W, T, Glue, Ls[I], 90.0, Wd / 2, Ht / 2);
			SavePng(Px, Wd / 2, Ht / 2, Out / FString::Printf(TEXT("trip_%d.png"), I));
			Trip.Add(MoveTemp(Px));
			Card += FString::Printf(TEXT("%g%s"), Ls[I], I + 1 < Ls.Num() ? TEXT(", ") : TEXT("\n"));
		}
		int32 Sw, Sh;
		const TArray<FColor> S = Sheet(Trip, Wd / 2, Ht / 2, 4, Sw, Sh);
		SavePng(S, Sw, Sh, Out / TEXT("trip_sheet.png"));
	}
	{
		int32 Sw, Sh;
		const TArray<FColor> S = Sheet(Tiles, Wd, Ht, 3, Sw, Sh);
		SavePng(S, Sw, Sh, Out / TEXT("sheet.png"));
	}
	SavePng(RenderEmbedding(FWormholeMetric::Dneg(2.0, 0.5 * FWormholeMetric::WidthOverMass()), 512), 512, 512, Out / TEXT("fig3_embedding.png"));

	// The disc and the ring against distance, Interstellar's wormhole and an Ellis one of the same throat.
	Card += TEXT("\nD (off the mouth's edge)   Interstellar disc / ring / ratio      Ellis disc / ring / ratio\n");
	const FWormholeMetric Is = FWormholeMetric::Interstellar(), El = FWormholeMetric::Ellis();
	for (const double D : { 6.25, 25.0, 100.0, 400.0 })
	{
		const double Ri = Is.R(Is.A + D), Re = El.R(D);
		const double Di = FWormholeMetric::DiscRadius(Ri) / LabDeg, Gi = Is.RingRadius(Ri) / LabDeg;
		const double De = FWormholeMetric::DiscRadius(Re) / LabDeg, Ge = El.RingRadius(Re) / LabDeg;
		Card += FString::Printf(TEXT("%-26.2f %.4f / %.4f / %.3f          %.4f / %.4f / %.3f\n"), D, Di, Gi, Gi / Di, De, Ge, Ge / De);
	}
	Card += FString::Printf(TEXT("\nIn %.1f s.\n"), FPlatformTime::Seconds() - T0);
	FFileHelper::SaveStringToFile(Card, *(Out / TEXT("card.txt")));
	AddInfo(Card);
	return true;
}

#endif

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWormholeLabPose, "Lab.Wormhole.Pose", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkWormholeLabPose::RunTest(const FString& Parameters)
{
	// The game's view of mouth A (`wormhole pose` writes Saved/WormholeLab/pose.txt), drawn from the tables with the test
	// skies M_Wormhole draws under `wormhole sky test`: Saved/WormholeLab/latest/pose.png, to set beside the game's frame.
	using namespace SlonkWormholeLab;
	const FString Root = FPaths::ProjectSavedDir() / TEXT("WormholeLab");
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *(Root / TEXT("pose.txt"))))
	{
		AddWarning(TEXT("No Saved/WormholeLab/pose.txt: run `wormhole pose` in the game first"));
		return true;
	}
	TMap<FString, TArray<double>> Keys;
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	for (const FString& Line : Lines)
	{
		TArray<FString> Parts;
		Line.ParseIntoArrayWS(Parts);
		if (Parts.Num() < 2) { continue; }
		TArray<double>& V = Keys.Add(Parts[0]);
		for (int32 I = 1; I < Parts.Num(); ++I) { V.Add(FCString::Atod(*Parts[I])); }
	}
	auto Vec = [&Keys](const TCHAR* K) { const TArray<double>* V = Keys.Find(K); return V && V->Num() >= 3 ? FVector((*V)[0], (*V)[1], (*V)[2]) : FVector::ZeroVector; };
	auto Num = [&Keys](const TCHAR* K, int32 I, double Def) { const TArray<double>* V = Keys.Find(K); return V && V->Num() > I ? (*V)[I] : Def; };
	const FWormholeMetric W = Num(TEXT("shape"), 0, 0.0) > 0.5 ? FWormholeMetric::Ellis() : FWormholeMetric::Dneg(Num(TEXT("shape"), 1, 0.01), Num(TEXT("shape"), 2, 0.05));
	FWormholeTables T;
	T.Build(W);
	const FWormholeGlue Glue = FWormholeGlue::Straight(Vec(TEXT("glue")));
	const int32 Wd = FMath::Clamp((int32)Num(TEXT("size"), 0, 1920.0), 64, 4096) / 2, Ht = FMath::Clamp((int32)Num(TEXT("size"), 1, 1080.0), 64, 4096) / 2;
	const bool bRide = Keys.Contains(TEXT("ell"));
	const FVector At = bRide ? Vec(TEXT("radial")) : Vec(TEXT("cam"));
	const TArray<FColor> Px = RenderPose(W, T, Glue, At, Vec(TEXT("forward")), Vec(TEXT("right")), Vec(TEXT("up")), Num(TEXT("hfov"), 0, 90.0), Wd, Ht,
		bRide ? Num(TEXT("ell"), 0, 0.0) : TNumericLimits<double>::Max());
	IFileManager::Get().MakeDirectory(*(Root / TEXT("latest")), true);
	SavePng(Px, Wd, Ht, Root / TEXT("latest") / TEXT("pose.png"));
	AddInfo(FString::Printf(TEXT("pose.png: the camera at %.4f throat radii%s, %.1f degrees across, %d x %d"), Vec(TEXT("cam")).Size(),
		bRide ? *FString::Printf(TEXT(", riding at L %.4f"), Num(TEXT("ell"), 0, 0.0)) : TEXT(""), Num(TEXT("hfov"), 0, 90.0), Wd, Ht));
	return true;
}

#endif
