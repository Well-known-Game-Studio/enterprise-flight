#include "BuildingMeshes.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "Engine/StaticMesh.h"
#include "MeshDescription.h"
#include "PhysicsEngine/BodySetup.h"
#include "ProcMeshBuild.h"

using namespace UE::Geometry;

namespace
{
	UStaticMesh* GMeshes[(int32)EBuildingKind::Count] = {};

	/** What a surface is of: Shaders/Building.ush's SLONK_BD_*. */
	enum class ESurf : uint8 { Wall = 0, Roof, Tiles, Blank, Glass, Thatch, Light, Trim, Gable, Leaf, Turf };

	/** A part of a shape's collision: a box, or the convex hull of some points. */
	struct FPart
	{
		bool bBox = false;
		FVector3d Min, Max;
		TArray<FVector3d> Points;
	};

	/** What a corner carries beside its place: its normal, and the material's numbers (BuildingMeshes.h). */
	struct FCorner
	{
		FVector3f N = FVector3f::ZAxisVector;
		FVector2f Uv[4] = { FVector2f::ZeroVector, FVector2f::ZeroVector, FVector2f::ZeroVector, FVector2f::ZeroVector };
	};

	/** The sides of a box to draw. */
	enum : int32 { SideBottom = 1, SideTop = 2, SideFront = 4, SideRight = 8, SideBack = 16, SideLeft = 32, SidesRound = 60, SidesAll = 63 };

	/** Triangles with a normal at each corner. Every triangle has vertices of its own, so a corner's normal can be
	 *  kept by vertex id through the turn of orientation at the end. Wound right-handed outward as given; the
	 *  winding is checked against the normals and corrected, so a shape can be written either way. */
	struct FShape
	{
		FDynamicMesh3& M;
		/** The level of detail being built: 0 whole, 1 without what stands on the roofs, 2 its bare bulk. */
		int32 Lod = 0;
		TArray<FCorner> Corners;
		/** The collision, part by part, in the same metres. */
		TArray<FPart> Parts;
		/** A lathe's bays are as wide as the round they are on, not as its widest: for a shape of many rounds. */
		bool bOwnRounds = false;
		FShape(FDynamicMesh3& InM, int32 InLod) : M(InM), Lod(InLod) {}
		void Tri(const FVector3d& A, const FVector3d& B, const FVector3d& C, const FCorner& Ca, const FCorner& Cb, const FCorner& Cc)
		{
			const FVector3d Geo = (B - A).Cross(C - A);
			if (Geo.SquaredLength() < 1e-18) { return; }
			const bool bFlip = Geo.Dot(FVector3d(Ca.N + Cb.N + Cc.N)) < 0.0;
			const int32 Ia = M.AppendVertex(A);
			const int32 Ib = M.AppendVertex(bFlip ? C : B);
			const int32 Ic = M.AppendVertex(bFlip ? B : C);
			Corners.SetNum(M.MaxVertexID());
			Corners[Ia] = Ca; Corners[Ib] = bFlip ? Cc : Cb; Corners[Ic] = bFlip ? Cb : Cc;
			M.AppendTriangle(Ia, Ib, Ic);
		}
		/** A corner of a wall: Along from its middle and half its length Half, in the level direction Ta, between the heights
		 *  Z0 and Z1. (Its lengths go into U by how far the wall runs along the width, into V along the depth.) */
		static FCorner OnWall(const FVector3d& N, const FVector2d& Ta, double Along, double Half, double Z0, double Z1, ESurf Surf)
		{
			FCorner C;
			C.N = (FVector3f)N;
			const double Sx = Ta.X * Ta.X, Sy = Ta.Y * Ta.Y;
			C.Uv[0] = FVector2f((float)(Along * Sx), (float)(Along * Sy));
			C.Uv[1] = FVector2f((float)(Half * Sx), (float)(Half * Sy));
			C.Uv[2] = FVector2f((float)(Z0 + 0.5), (float)(Z1 + 0.5));
			C.Uv[3] = FVector2f((float)(uint8)Surf, 0.f);
			return C;
		}
		/** The level way along a surface facing N: its right hand as it is looked at from inside, as the material has it. */
		static FVector2d AlongOf(const FVector3d& N)
		{
			const FVector2d F(N.X, N.Y);
			return F.SquaredLength() < 1e-12 ? FVector2d(1.0, 0.0) : Normalized(FVector2d(-F.Y, F.X));
		}
		/**
		 * A flat face of three or four corners facing Out (any vector on its outer side), as a stretch of wall (or of tiles)
		 * of its own: its middle and its length are the face's, or Mid and Half along it where they are given (a facet that
		 * narrows as it climbs keeps the bays of its foot); its heights the face's, or Z0 and Z1.
		 */
		void Face(TArrayView<const FVector3d> P, const FVector3d& Out, ESurf Surf, double Z0 = 1.0, double Z1 = -1.0, double Half = -1.0, double Mid = 0.0)
		{
			FVector3d N = (P[1] - P[0]).Cross(P[2] - P[0]);
			if (N.Dot(Out) < 0.0) { N = -N; }
			Normalize(N);
			const FVector2d Ta = AlongOf(FMath::Abs(N.Z) > 0.999 ? Out : N);
			double Lo = 1e9, Hi = -1e9, Zlo = 1e9, Zhi = -1e9;
			for (const FVector3d& V : P)
			{
				const double A = V.X * Ta.X + V.Y * Ta.Y;
				Lo = FMath::Min(Lo, A); Hi = FMath::Max(Hi, A); Zlo = FMath::Min(Zlo, V.Z); Zhi = FMath::Max(Zhi, V.Z);
			}
			if (Z0 > Z1) { Z0 = Zlo; Z1 = Zhi; }
			if (Half < 0.0) { Half = 0.5 * (Hi - Lo); Mid = 0.5 * (Lo + Hi); }
			FCorner C[4];
			for (int32 i = 0; i < P.Num(); ++i) { C[i] = OnWall(N, Ta, P[i].X * Ta.X + P[i].Y * Ta.Y - Mid, Half, Z0, Z1, Surf); }
			for (int32 i = 2; i < P.Num(); ++i) { Tri(P[0], P[i - 1], P[i], C[0], C[i - 1], C[i]); }
		}
		void Quad(const FVector3d& A, const FVector3d& B, const FVector3d& C, const FVector3d& D, const FVector3d& Out, ESurf Surf) { const FVector3d P[4] = { A, B, C, D }; Face(P, Out, Surf); }
		void Flat(const FVector3d& A, const FVector3d& B, const FVector3d& C, const FVector3d& Out, ESurf Surf) { const FVector3d P[3] = { A, B, C }; Face(P, Out, Surf); }
		/** A flat roof: a level rectangle at Z, each corner told where it lies from the roof's middle and how big the roof is. */
		void Top(const FVector2d& Min, const FVector2d& Max, double Z, ESurf Surf = ESurf::Roof)
		{
			const FVector2d Mid = (Min + Max) * 0.5, Half = (Max - Min) * 0.5;
			FVector3d P[4]; FCorner C[4];
			for (int32 i = 0; i < 4; ++i)
			{
				const FVector2d V(i == 1 || i == 2 ? Max.X : Min.X, i >= 2 ? Max.Y : Min.Y);
				P[i] = FVector3d(V.X, V.Y, Z);
				C[i].Uv[0] = FVector2f((float)(V.X - Mid.X), (float)(V.Y - Mid.Y));
				C[i].Uv[1] = FVector2f((float)Half.X, (float)Half.Y);
				C[i].Uv[2] = FVector2f((float)(Z + 0.5), (float)(Z + 0.5));
				C[i].Uv[3] = FVector2f((float)(uint8)Surf, 0.f);
			}
			Tri(P[0], P[1], P[2], C[0], C[1], C[2]);
			Tri(P[0], P[2], P[3], C[0], C[2], C[3]);
		}
		void Solid(const FVector3d& Min, const FVector3d& Max) { FPart& Pt = Parts.AddDefaulted_GetRef(); Pt.bBox = true; Pt.Min = Min; Pt.Max = Max; }
		/** An axis-aligned box, flat-shaded: its sides of Walls, its top of Cap. (Its underside is drawn in the whole shape alone.) */
		void Box(const FVector3d& Min, const FVector3d& Max, ESurf Walls = ESurf::Wall, ESurf Cap = ESurf::Roof, int32 Sides = SidesAll, bool bSolid = true)
		{
			const FVector3d P[8] = { { Min.X, Min.Y, Min.Z }, { Max.X, Min.Y, Min.Z }, { Max.X, Max.Y, Min.Z }, { Min.X, Max.Y, Min.Z },
				{ Min.X, Min.Y, Max.Z }, { Max.X, Min.Y, Max.Z }, { Max.X, Max.Y, Max.Z }, { Min.X, Max.Y, Max.Z } };
			if (Sides & SideFront) { Quad(P[0], P[1], P[5], P[4], FVector3d(0, -1, 0), Walls); }
			if (Sides & SideRight) { Quad(P[1], P[2], P[6], P[5], FVector3d(1, 0, 0), Walls); }
			if (Sides & SideBack) { Quad(P[2], P[3], P[7], P[6], FVector3d(0, 1, 0), Walls); }
			if (Sides & SideLeft) { Quad(P[3], P[0], P[4], P[7], FVector3d(-1, 0, 0), Walls); }
			if (Sides & SideTop) { Top(FVector2d(Min.X, Min.Y), FVector2d(Max.X, Max.Y), Max.Z, Cap); }
			if ((Sides & SideBottom) && Lod == 0) { Quad(P[0], P[3], P[2], P[1], FVector3d(0, 0, -1), ESurf::Blank); }
			if (bSolid) { Solid(Min, Max); }
		}
		/** A box with a parapet round its roof, High up the box and Thick: from the next level of detail on, the box alone. */
		void Tray(const FVector3d& Min, const FVector3d& Max, double High = 0.02, double Thick = 0.012, int32 Sides = SidesAll)
		{
			if (Lod > 0) { Box(Min, Max, ESurf::Wall, ESurf::Roof, Sides); return; }
			Box(Min, Max, ESurf::Wall, ESurf::Roof, Sides & ~SideTop, false);
			const double Zr = Max.Z - High;
			const FVector2d In0(Min.X + Thick, Min.Y + Thick), In1(Max.X - Thick, Max.Y - Thick);
			Top(In0, In1, Zr);
			// The coping, and the parapet's inner face.
			Top(FVector2d(Min.X, Min.Y), FVector2d(Max.X, In0.Y), Max.Z, ESurf::Trim); Top(FVector2d(Min.X, In1.Y), FVector2d(Max.X, Max.Y), Max.Z, ESurf::Trim);
			Top(FVector2d(Min.X, In0.Y), FVector2d(In0.X, In1.Y), Max.Z, ESurf::Trim); Top(FVector2d(In1.X, In0.Y), FVector2d(Max.X, In1.Y), Max.Z, ESurf::Trim);
			const FVector3d L[4] = { { In0.X, In0.Y, Zr }, { In1.X, In0.Y, Zr }, { In1.X, In1.Y, Zr }, { In0.X, In1.Y, Zr } };
			const FVector3d Up(0.0, 0.0, High);
			Quad(L[0], L[1], L[1] + Up, L[0] + Up, FVector3d(0, 1, 0), ESurf::Gable); Quad(L[1], L[2], L[2] + Up, L[1] + Up, FVector3d(-1, 0, 0), ESurf::Gable);
			Quad(L[2], L[3], L[3] + Up, L[2] + Up, FVector3d(0, -1, 0), ESurf::Gable); Quad(L[3], L[0], L[0] + Up, L[3] + Up, FVector3d(1, 0, 0), ESurf::Gable);
			// (Solid up to the roof one stands on; not the parapet, four more shapes to each roof of the hundreds near the view.)
			Solid(Min, FVector3d(Max.X, Max.Y, Zr));
		}
		/** What stands on a roof (a lift's housing, a cooler, a chimney): a box in the whole shape alone, though solid in all. */
		void Plant(double X, double Y, double W, double D, double Z0, double Z1, ESurf Walls = ESurf::Blank)
		{
			if (Lod > 0) { return; }
			Box(FVector3d(X - 0.5 * W, Y - 0.5 * D, Z0), FVector3d(X + 0.5 * W, Y + 0.5 * D, Z1), Walls, ESurf::Trim, SidesRound | SideTop);
		}
		/** A mast with a lamp on it, to warn what flies. */
		void Mast(double X, double Y, double R, double Z0, double Z1)
		{
			if (Lod > 1) { return; }
			const double Lamp = FMath::Min(0.012, 0.25 * (Z1 - Z0));
			Box(FVector3d(X - R, Y - R, Z0), FVector3d(X + R, Y + R, Z1 - Lamp), ESurf::Trim, ESurf::Trim, SidesRound, false);
			Box(FVector3d(X - 1.6 * R, Y - 1.6 * R, Z1 - Lamp), FVector3d(X + 1.6 * R, Y + 1.6 * R, Z1), ESurf::Light, ESurf::Light, SidesAll, false);
		}
		/** A roof prism over a rectangle at Z, its ridge at RidgeZ along X, or along Y: its ends walls without windows, its
		 *  slopes tiled, and under it a soffit. */
		void Roof(const FVector2d& Min, const FVector2d& Max, double Z, double RidgeZ, bool bAlongY = false)
		{
			const FVector3d A(Min.X, Min.Y, Z), B(Max.X, Min.Y, Z), Cc(Max.X, Max.Y, Z), D(Min.X, Max.Y, Z);
			const FVector2d Mid = (Min + Max) * 0.5;
			const FVector3d R0 = bAlongY ? FVector3d(Mid.X, Min.Y, RidgeZ) : FVector3d(Min.X, Mid.Y, RidgeZ), R1 = bAlongY ? FVector3d(Mid.X, Max.Y, RidgeZ) : FVector3d(Max.X, Mid.Y, RidgeZ);
			if (bAlongY)
			{
				Quad(D, A, R0, R1, FVector3d(-1, 0, 1), ESurf::Tiles); Quad(B, Cc, R1, R0, FVector3d(1, 0, 1), ESurf::Tiles);
				Flat(A, B, R0, FVector3d(0, -1, 0), ESurf::Gable); Flat(Cc, D, R1, FVector3d(0, 1, 0), ESurf::Gable);
			}
			else
			{
				Quad(A, B, R1, R0, FVector3d(0, -1, 1), ESurf::Tiles); Quad(Cc, D, R0, R1, FVector3d(0, 1, 1), ESurf::Tiles);
				Flat(A, R0, D, FVector3d(-1, 0, 0), ESurf::Gable); Flat(B, Cc, R1, FVector3d(1, 0, 0), ESurf::Gable);
			}
			if (Lod == 0) { Quad(A, D, Cc, B, FVector3d(0, 0, -1), ESurf::Blank); }
			Parts.AddDefaulted_GetRef().Points = { A, B, Cc, D, R0, R1 };
		}
		/** A roof that slopes four ways to a ridge along X, In from its ends. */
		void HipRoof(const FVector2d& Min, const FVector2d& Max, double Z, double RidgeZ, double In)
		{
			const FVector3d A(Min.X, Min.Y, Z), B(Max.X, Min.Y, Z), Cc(Max.X, Max.Y, Z), D(Min.X, Max.Y, Z);
			const double Ym = 0.5 * (Min.Y + Max.Y);
			const FVector3d R0(Min.X + In, Ym, RidgeZ), R1(Max.X - In, Ym, RidgeZ);
			Quad(A, B, R1, R0, FVector3d(0, -1, 1), ESurf::Tiles); Quad(Cc, D, R0, R1, FVector3d(0, 1, 1), ESurf::Tiles);
			Flat(D, A, R0, FVector3d(-1, 0, 1), ESurf::Tiles); Flat(B, Cc, R1, FVector3d(1, 0, 1), ESurf::Tiles);
			if (Lod == 0) { Quad(A, D, Cc, B, FVector3d(0, 0, -1), ESurf::Blank); }
			Parts.AddDefaulted_GetRef().Points = { A, B, Cc, D, R0, R1 };
		}
		/**
		 * A solid of revolution about Z from a profile of (radius, z) points, bottom to top, in Segments around (half as many
		 * at each further level of detail, six at the least). Smooth: normals from the profile's slope, averaged at each point
		 * (a dome, a pod) except where it turns sharply (a bulb's neck, a rim), which shades as a crease, and one wall runs
		 * all the way round, its middle at the front; not smooth: flat faces (a spire's facets), each a wall of its own.
		 * Surf is what each step of the profile is of. Closed with flat caps where the profile does not reach the axis. Its
		 * collision is the hull of the whole, or of each band of HullBand profile steps (a shape that narrows and widens again).
		 */
		void Lathe(const TArray<FVector2d>& Prof, int32 Segments, bool bSmooth, TFunctionRef<ESurf(int32)> Surf, double Phase = UE_DOUBLE_HALF_PI, int32 HullBand = 0, ESurf Cap = ESurf::Roof)
		{
			const int32 N = Prof.Num();
			if (N < 2) { return; }
			const int32 Whole = Segments;
			if (bSmooth) { Segments = FMath::Max(Segments >> Lod, 6); }
			// Each segment's outward normal, in (r, z): its tangent turned a quarter.
			TArray<FVector2d> Sn; Sn.SetNum(N - 1);
			double Rmax = 0.0;
			for (int32 j = 0; j + 1 < N; ++j)
			{
				const FVector2d T = Prof[j + 1] - Prof[j];
				Sn[j] = Normalized(FVector2d(T.Y, -T.X));
				Rmax = FMath::Max(Rmax, FMath::Max(Prof[j].X, Prof[j + 1].X));
			}
			// At a point, drawing segment j: the mean of the segments either side, or segment j's own where they turn
			// by more than about 37 degrees.
			auto PointNormal = [&](int32 i, int32 j)
			{
				const int32 A = FMath::Max(i - 1, 0), B = FMath::Min(i, N - 2);
				if (A == B || Sn[A].Dot(Sn[B]) < 0.8) { return Sn[j]; }
				return Normalized(Sn[A] + Sn[B]);
			};
			auto At = [&](int32 i, int32 s, int32 Of) { const double A = Phase + 2.0 * PI * s / Of; return FVector3d(Prof[i].X * FMath::Cos(A), Prof[i].X * FMath::Sin(A), Prof[i].Y); };
			// The heights a wall runs between: over the steps of the one surface that follow on.
			auto Span = [&](int32 i, double& Z0, double& Z1)
			{
				int32 A = i, B = i;
				while (A > 0 && Surf(A - 1) == Surf(i)) { --A; }
				while (B + 2 < N && Surf(B + 1) == Surf(i)) { ++B; }
				// (A wall that goes down, as a court's does, all the same runs from its foot to its top.)
				Z0 = FMath::Min(Prof[A].Y, Prof[B + 1].Y); Z1 = FMath::Max(Prof[A].Y, Prof[B + 1].Y);
			};
			for (int32 i = 0; i + 1 < N; ++i)
			{
				double Z0, Z1; Span(i, Z0, Z1);
				const double Round = bOwnRounds ? FMath::Max(Prof[i].X, Prof[i + 1].X) : Rmax;
				for (int32 s = 0; s < Segments; ++s)
				{
					const FVector3d P[4] = { At(i, s, Segments), At(i, s + 1, Segments), At(i + 1, s + 1, Segments), At(i + 1, s, Segments) };
					if (bSmooth)
					{
						FCorner C[4];
						for (int32 k = 0; k < 4; ++k)
						{
							const int32 Ring = i + (k >= 2 ? 1 : 0), Sk = s + (k == 1 || k == 2 ? 1 : 0);
							const FVector2d Pn = PointNormal(Ring, i);
							const double A = Phase + 2.0 * PI * Sk / Segments;
							// (A round is as wide as it is deep: its lengths go by the width.)
							C[k] = OnWall(FVector3d(Pn.X * FMath::Cos(A), Pn.X * FMath::Sin(A), Pn.Y), FVector2d(1.0, 0.0), Round * (2.0 * PI * Sk / Segments - PI), Round * PI, Z0, Z1, Surf(i));
						}
						Tri(P[0], P[1], P[2], C[0], C[1], C[2]);
						Tri(P[0], P[2], P[3], C[0], C[2], C[3]);
					}
					else
					{
						// A facet faces out along the profile's own slope there, and keeps the bays of the shape's foot.
						const FVector3d Mid = (P[0] + P[1] + P[2] + P[3]) * 0.25;
						Face(P, Normalized(FVector3d(Mid.X, Mid.Y, 0.0)) * Sn[i].X + FVector3d(0, 0, Sn[i].Y), Surf(i), Z0, Z1, Rmax * FMath::Sin(PI / Segments), 0.0);
					}
				}
			}
			auto Disc = [&](int32 i, double Up, ESurf Of)
			{
				FCorner C[3];
				for (int32 s = 0; s < Segments; ++s)
				{
					const FVector3d P[3] = { FVector3d(0, 0, Prof[i].Y), At(i, s, Segments), At(i, s + 1, Segments) };
					for (int32 k = 0; k < 3; ++k)
					{
						C[k].N = FVector3f(0.f, 0.f, (float)Up);
						C[k].Uv[0] = FVector2f((float)P[k].X, (float)P[k].Y);
						C[k].Uv[1] = FVector2f((float)Prof[i].X, (float)Prof[i].X);
						C[k].Uv[2] = FVector2f((float)(Prof[i].Y + 0.5), (float)(Prof[i].Y + 0.5));
						C[k].Uv[3] = FVector2f((float)(uint8)Of, 0.f);
					}
					Tri(P[0], P[1], P[2], C[0], C[1], C[2]);
				}
			};
			if (Prof[0].X > 1e-6 && Lod == 0) { Disc(0, -1.0, ESurf::Blank); }
			if (Prof[N - 1].X > 1e-6) { Disc(N - 1, 1.0, Cap); }
			// The collision: a hull of each band (sharing its end rings with the next), or of the whole.
			const int32 Band = HullBand > 0 ? HullBand : N - 1;
			for (int32 i0 = 0; i0 + 1 < N; i0 += Band)
			{
				FPart& Pt = Parts.AddDefaulted_GetRef();
				for (int32 i = i0; i <= FMath::Min(i0 + Band, N - 1); ++i)
				{
					if (Prof[i].X < 1e-6) { Pt.Points.Add(FVector3d(0, 0, Prof[i].Y)); continue; }
					for (int32 s = 0; s < Whole; ++s) { Pt.Points.Add(At(i, s, Whole)); }
				}
			}
		}
		void Lathe(const TArray<FVector2d>& Prof, int32 Segments, bool bSmooth, ESurf Surf, double Phase = UE_DOUBLE_HALF_PI, int32 HullBand = 0, ESurf Cap = ESurf::Roof)
		{
			Lathe(Prof, Segments, bSmooth, [Surf](int32) { return Surf; }, Phase, HullBand, Cap);
		}
		/** What Fn builds, faces and collision, carried by Off (and the heights its walls run between, which their windows go by). */
		void Moved(const FVector3d& Off, TFunctionRef<void()> Fn)
		{
			const int32 V0 = M.MaxVertexID(), P0 = Parts.Num();
			Fn();
			for (int32 v = V0; v < M.MaxVertexID(); ++v) { M.SetVertex(v, M.GetVertex(v) + Off); Corners[v].Uv[2] += FVector2f((float)Off.Z, (float)Off.Z); }
			for (int32 i = P0; i < Parts.Num(); ++i) { Parts[i].Min += Off; Parts[i].Max += Off; for (FVector3d& V : Parts[i].Points) { V += Off; } }
		}
		/** A box's underside, where the box stands out over what is under it: at every level of detail, as Box draws it in the first alone. */
		void Under(const FVector3d& Min, const FVector3d& Max)
		{
			if (Lod > 0) { Quad(FVector3d(Min.X, Min.Y, Min.Z), FVector3d(Min.X, Max.Y, Min.Z), FVector3d(Max.X, Max.Y, Min.Z), FVector3d(Max.X, Min.Y, Min.Z), FVector3d(0, 0, -1), ESurf::Blank); }
		}
		/** A six-sided outline, two of its sides along X: Rx from its middle to its corners there, Ry to those sides. */
		static TStaticArray<FVector2d, 6> Hex(double Rx, double Ry)
		{
			TStaticArray<FVector2d, 6> P;
			P[0] = FVector2d(Rx, 0.0); P[1] = FVector2d(0.5 * Rx, Ry); P[2] = FVector2d(-0.5 * Rx, Ry);
			P[3] = FVector2d(-Rx, 0.0); P[4] = FVector2d(-0.5 * Rx, -Ry); P[5] = FVector2d(0.5 * Rx, -Ry);
			return P;
		}
		/** Six walls from one outline at Z0 to another at Z1, and their hull. */
		void Loft(const TStaticArray<FVector2d, 6>& Lo, double Z0, const TStaticArray<FVector2d, 6>& Hi, double Z1, ESurf Walls, bool bSolid = true)
		{
			FPart Pt;
			for (int32 i = 0; i < 6; ++i)
			{
				const FVector2d &A = Lo[i], &B = Lo[(i + 1) % 6], &C = Hi[(i + 1) % 6], &D = Hi[i];
				const FVector2d Out = A + B;
				Quad(FVector3d(A.X, A.Y, Z0), FVector3d(B.X, B.Y, Z0), FVector3d(C.X, C.Y, Z1), FVector3d(D.X, D.Y, Z1), FVector3d(Out.X, Out.Y, 0.0), Walls);
				Pt.Points.Add(FVector3d(A.X, A.Y, Z0)); Pt.Points.Add(FVector3d(D.X, D.Y, Z1));
			}
			if (bSolid) { Parts.Add(MoveTemp(Pt)); }
		}
		/** A level six-sided face at Z, up or down. */
		void HexCap(const TStaticArray<FVector2d, 6>& P, double Z, ESurf Surf, bool bUp = true)
		{
			FCorner C[6];
			for (int32 i = 0; i < 6; ++i)
			{
				C[i].N = FVector3f(0.f, 0.f, bUp ? 1.f : -1.f);
				C[i].Uv[0] = FVector2f((float)P[i].X, (float)P[i].Y);
				// (Told it is wider than it is: a roof's coping is drawn along the sides of a rectangle.)
				C[i].Uv[1] = FVector2f((float)(1.4 * P[0].X), (float)(1.4 * P[1].Y));
				C[i].Uv[2] = FVector2f((float)(Z + 0.5), (float)(Z + 0.5));
				C[i].Uv[3] = FVector2f((float)(uint8)Surf, 0.f);
			}
			for (int32 i = 2; i < 6; ++i) { Tri(FVector3d(P[0].X, P[0].Y, Z), FVector3d(P[i - 1].X, P[i - 1].Y, Z), FVector3d(P[i].X, P[i].Y, Z), C[0], C[i - 1], C[i]); }
		}
		/** A six-sided block, with a parapet High and Thick round its roof in the whole shape. */
		void HexTray(double Rx, double Ry, double Z0, double Z1, double High = 0.02, double Thick = 0.014, ESurf Cap = ESurf::Roof)
		{
			const TStaticArray<FVector2d, 6> P = Hex(Rx, Ry);
			if (Lod > 0) { Loft(P, Z0, P, Z1, ESurf::Wall); HexCap(P, Z1, Cap); return; }
			Loft(P, Z0, P, Z1, ESurf::Wall, false);
			HexCap(P, Z0, ESurf::Blank, false);
			const TStaticArray<FVector2d, 6> In = Hex(Rx - 1.155 * Thick, Ry - Thick);
			HexCap(In, Z1 - High, Cap);
			FPart Pt;
			for (int32 i = 0; i < 6; ++i)
			{
				const int32 j = (i + 1) % 6;
				const FVector2d Out = P[i] + P[j];
				Quad(FVector3d(P[i].X, P[i].Y, Z1), FVector3d(P[j].X, P[j].Y, Z1), FVector3d(In[j].X, In[j].Y, Z1), FVector3d(In[i].X, In[i].Y, Z1), FVector3d(0, 0, 1), ESurf::Trim);
				Quad(FVector3d(In[i].X, In[i].Y, Z1 - High), FVector3d(In[j].X, In[j].Y, Z1 - High), FVector3d(In[j].X, In[j].Y, Z1), FVector3d(In[i].X, In[i].Y, Z1), FVector3d(-Out.X, -Out.Y, 0.0), ESurf::Gable);
				Pt.Points.Add(FVector3d(P[i].X, P[i].Y, Z0)); Pt.Points.Add(FVector3d(P[i].X, P[i].Y, Z1 - High));
			}
			Parts.Add(MoveTemp(Pt));
		}
		/**
		 * Four walls broken off, each to the heights in Tops (four to a side, from the front left corner on round by the right;
		 * shares of the shape's height), Thick, with a floor at Floor. Each side is one wall from the foot to the top there was, so
		 * its storeys run on level behind the break. The bare bulk takes every other height.
		 */
		void BrokenWalls(TConstArrayView<double> Tops, double Thick, double Floor)
		{
			const int32 N = Tops.Num(), PerSide = N / 4, Step = Lod == 2 ? 2 : 1;
			const FVector2d Corner[5] = { FVector2d(-0.5, -0.5), FVector2d(0.5, -0.5), FVector2d(0.5, 0.5), FVector2d(-0.5, 0.5), FVector2d(-0.5, -0.5) };
			for (int32 s = 0; s < 4; ++s)
			{
				const FVector2d A = Corner[s], B = Corner[s + 1], Out(s == 1 ? 1.0 : s == 3 ? -1.0 : 0.0, s == 0 ? -1.0 : s == 2 ? 1.0 : 0.0);
				const double In = (0.5 - Thick) / 0.5;
				for (int32 k = 0; k < PerSide; k += Step)
				{
					const FVector2d O0 = A + (B - A) * ((double)k / PerSide), O1 = A + (B - A) * ((double)(k + Step) / PerSide);
					const FVector2d I0 = O0 * In, I1 = O1 * In;
					const double H0 = Tops[s * PerSide + k] - 0.5, H1 = Tops[(s * PerSide + k + Step) % N] - 0.5;
					const FVector3d Wall[4] = { FVector3d(O0.X, O0.Y, -0.5), FVector3d(O1.X, O1.Y, -0.5), FVector3d(O1.X, O1.Y, H1), FVector3d(O0.X, O0.Y, H0) };
					Face(Wall, FVector3d(Out.X, Out.Y, 0.0), ESurf::Wall, -0.5, 0.5, 0.5, 0.0);
					const FVector3d Back[4] = { FVector3d(I0.X, I0.Y, -0.5), FVector3d(I1.X, I1.Y, -0.5), FVector3d(I1.X, I1.Y, H1), FVector3d(I0.X, I0.Y, H0) };
					Face(Back, FVector3d(-Out.X, -Out.Y, 0.0), ESurf::Blank);
					Quad(FVector3d(O0.X, O0.Y, H0), FVector3d(O1.X, O1.Y, H1), FVector3d(I1.X, I1.Y, H1), FVector3d(I0.X, I0.Y, H0), FVector3d(0, 0, 1), ESurf::Blank);
					// (Solid length by length, each as high as all of it stands.)
					const FVector2d Lo(FMath::Min(FMath::Min3(O0.X, O1.X, I0.X), I1.X), FMath::Min(FMath::Min3(O0.Y, O1.Y, I0.Y), I1.Y));
					const FVector2d Hi(FMath::Max(FMath::Max3(O0.X, O1.X, I0.X), I1.X), FMath::Max(FMath::Max3(O0.Y, O1.Y, I0.Y), I1.Y));
					Solid(FVector3d(Lo.X, Lo.Y, -0.5), FVector3d(Hi.X, Hi.Y, FMath::Min(H0, H1)));
				}
			}
			const double In = 0.5 - Thick;
			Top(FVector2d(-In, -In), FVector2d(In, In), Floor - 0.5, ESurf::Blank);
			Solid(FVector3d(-In, -In, -0.5), FVector3d(In, In, Floor - 0.5));
			if (Lod == 0) { Quad(FVector3d(-0.5, -0.5, -0.5), FVector3d(-0.5, 0.5, -0.5), FVector3d(0.5, 0.5, -0.5), FVector3d(0.5, -0.5, -0.5), FVector3d(0, 0, -1), ESurf::Blank); }
		}
		/** A floor open to the air: a slab with its underside, which is seen from the street. */
		void Slab(const FVector2d& Min, const FVector2d& Max, double Z, double Thick)
		{
			const FVector3d Lo(Min.X, Min.Y, Z - Thick), Hi(Max.X, Max.Y, Z);
			Box(Lo, Hi, ESurf::Blank, ESurf::Blank);
			Under(Lo, Hi);
		}
		/** A block of what fell, lying as it fell: Half its half-lengths, turned by Yaw and tipped by Pitch. */
		void Chunk(const FVector3d& Mid, const FVector3d& Half, double Yaw, double Pitch)
		{
			const double Cy = FMath::Cos(Yaw), Sy = FMath::Sin(Yaw), Cp = FMath::Cos(Pitch), Sp = FMath::Sin(Pitch);
			const FVector3d X(Cy * Cp, Sy * Cp, Sp), Y(-Sy, Cy, 0.0), Z(-Cy * Sp, -Sy * Sp, Cp);
			FPart& Pt = Parts.AddDefaulted_GetRef();
			auto At = [&](double A, double B, double C) { return Mid + X * (A * Half.X) + Y * (B * Half.Y) + Z * (C * Half.Z); };
			for (int32 i = 0; i < 8; ++i) { Pt.Points.Add(At(i & 1 ? 1.0 : -1.0, i & 2 ? 1.0 : -1.0, i & 4 ? 1.0 : -1.0)); }
			for (const double E : { -1.0, 1.0 })
			{
				Quad(At(E, -1, -1), At(E, 1, -1), At(E, 1, 1), At(E, -1, 1), X * E, ESurf::Blank);
				Quad(At(-1, E, -1), At(1, E, -1), At(1, E, 1), At(-1, E, 1), Y * E, ESurf::Blank);
				Quad(At(-1, -1, E), At(1, -1, E), At(1, 1, E), At(-1, 1, E), Z * E, ESurf::Blank);
			}
		}
		/** A round part of the collision, between a ring at Z0 and one at Z1. */
		void Drum(double R0, double Z0, double R1, double Z1, int32 Num = 12)
		{
			FPart& Pt = Parts.AddDefaulted_GetRef();
			for (int32 s = 0; s < Num; ++s)
			{
				const double A = 2.0 * PI * s / Num, C = FMath::Cos(A), Sn = FMath::Sin(A);
				Pt.Points.Add(FVector3d(R0 * C, R0 * Sn, Z0)); Pt.Points.Add(FVector3d(R1 * C, R1 * Sn, Z1));
			}
		}
	};

	/** A profile sampled from a radius function over the unit height (u 0 at the base, 1 at the top). */
	TArray<FVector2d> Profile(int32 Steps, TFunctionRef<double(double)> Radius)
	{
		TArray<FVector2d> P;
		for (int32 i = 0; i <= Steps; ++i) { const double U = (double)i / Steps; P.Add(FVector2d(FMath::Max(Radius(U), 0.0), -0.5 + U)); }
		return P;
	}

	void Build(FDynamicMesh3& M, EBuildingKind Kind, int32 Lod = 0, TArray<FPart>* OutParts = nullptr)
	{
		M.EnableAttributes();
		M.Attributes()->SetNumUVLayers(4);
		FShape S(M, Lod);
		using V2 = FVector2d; using V3 = FVector3d;
		// In metres here, scaled to centimetres below.
		switch (Kind)
		{
		case EBuildingKind::Block:
			S.Tray(V3(-0.5, -0.5, -0.5), V3(0.5, 0.5, 0.46), 0.035);
			S.Plant(0.18, 0.16, 0.24, 0.2, 0.42, 0.5); S.Plant(-0.22, 0.05, 0.12, 0.16, 0.42, 0.465); S.Plant(-0.2, -0.24, 0.16, 0.09, 0.42, 0.455);
			break;
		case EBuildingKind::Tower:
			S.Tray(V3(-0.5, -0.5, -0.5), V3(0.5, 0.5, -0.05));
			S.Tray(V3(-0.38, -0.38, -0.05), V3(0.38, 0.38, 0.28));
			S.Tray(V3(-0.26, -0.26, 0.28), V3(0.26, 0.26, 0.44));
			S.Plant(0.05, 0.04, 0.24, 0.2, 0.42, 0.465);
			S.Mast(-0.12, -0.1, 0.008, 0.42, 0.5);
			break;
		case EBuildingKind::House:
			S.Box(V3(-0.46, -0.46, -0.5), V3(0.46, 0.46, 0.08), ESurf::Wall, ESurf::Roof, SidesRound | SideBottom);
			S.Roof(V2(-0.5, -0.5), V2(0.5, 0.5), 0.06, 0.45);
			S.Plant(0.3, 0.12, 0.07, 0.08, 0.1, 0.5, ESurf::Gable);
			break;
		case EBuildingKind::Hut:
			// A low round wall and a steep cone of thatch overhanging it a little (inside the unit box).
			S.Lathe({ V2(0.44, -0.5), V2(0.44, -0.08) }, 12, true, ESurf::Wall);
			S.Lathe({ V2(0.5, -0.14), V2(0.0, 0.5) }, 12, true, ESurf::Thatch);
			break;
		case EBuildingKind::Pueblo:
			// The ground storey, the second stepped back to the rear half, and a parapet round the lower roof.
			S.Tray(V3(-0.5, -0.5, -0.5), V3(0.5, 0.5, 0.02), 0.05, 0.03);
			S.Tray(V3(-0.42, -0.05, -0.03), V3(0.38, 0.47, 0.5), 0.05, 0.03);
			break;
		case EBuildingKind::RoundTower:
			S.Lathe({ V2(0.42, -0.5), V2(0.42, 0.36) }, 16, true, ESurf::Wall);
			S.Lathe({ V2(0.42, 0.33), V2(0.5, 0.38), V2(0.5, 0.44) }, 16, true, ESurf::Gable);
			// Its merlons.
			for (int32 k = 0; k < 10 && Lod == 0; ++k)
			{
				const double A0 = 2.0 * PI * (k - 0.27) / 10.0, A1 = 2.0 * PI * (k + 0.27) / 10.0;
				const V2 D0(FMath::Cos(A0), FMath::Sin(A0)), D1(FMath::Cos(A1), FMath::Sin(A1));
				const V3 P[4] = { V3(D0.X * 0.42, D0.Y * 0.42, 0.44), V3(D0.X * 0.5, D0.Y * 0.5, 0.44), V3(D1.X * 0.5, D1.Y * 0.5, 0.44), V3(D1.X * 0.42, D1.Y * 0.42, 0.44) };
				const V3 Up(0.0, 0.0, 0.06), Mid((D0.X + D1.X) * 0.23, (D0.Y + D1.Y) * 0.23, 0.47);
				for (int32 e = 0; e < 4; ++e) { const V3 &A = P[e], &B = P[(e + 1) % 4]; S.Quad(A, B, B + Up, A + Up, (A + B) * 0.5 + Up * 0.5 - Mid, ESurf::Gable); }
				S.Quad(P[0] + Up, P[1] + Up, P[2] + Up, P[3] + Up, V3(0, 0, 1), ESurf::Trim);
			}
			break;
		case EBuildingKind::Works:
			// A hall half the height, a sawtooth of north lights over it, and a chimney at one end rising the full height.
			S.Box(V3(-0.5, -0.5, -0.5), V3(0.5, 0.5, -0.05));
			for (int32 k = 0; k < 4 && Lod < 2; ++k)
			{
				const double X0 = -0.5 + k / 4.0, X1 = X0 + 0.25;
				S.Quad(V3(X0, -0.5, -0.05), V3(X0, 0.5, -0.05), V3(X1, 0.5, 0.1), V3(X1, -0.5, 0.1), V3(-0.6, 0, 1), ESurf::Tiles);
				S.Quad(V3(X1, -0.5, 0.1), V3(X1, 0.5, 0.1), V3(X1, 0.5, -0.05), V3(X1, -0.5, -0.05), V3(1, 0, 0), ESurf::Glass);
				S.Flat(V3(X0, -0.5, -0.05), V3(X1, -0.5, 0.1), V3(X1, -0.5, -0.05), V3(0, -1, 0), ESurf::Gable);
				S.Flat(V3(X0, 0.5, -0.05), V3(X1, 0.5, -0.05), V3(X1, 0.5, 0.1), V3(0, 1, 0), ESurf::Gable);
			}
			// The sawtooth's collision: its envelope.
			S.Solid(V3(-0.5, -0.5, -0.05), V3(0.5, 0.5, 0.1));
			S.Lathe({ V2(0.07, -0.05), V2(0.048, 0.48), V2(0.056, 0.48), V2(0.056, 0.5) }, 12, true, ESurf::Gable, UE_DOUBLE_HALF_PI, 0, ESurf::Blank);
			break;
		case EBuildingKind::Spire:
			S.Lathe(Profile(Lod == 2 ? 3 : 12, [](double U) { return U < 0.9 ? 0.46 * FMath::Pow(1.0 - U / 0.9, 0.85) + 0.02 : 0.02 * (1.0 - (U - 0.9) / 0.1); }), 6, false,
				[Lod](int32 i) { return i >= (Lod == 2 ? 2 : 10) ? ESurf::Trim : ESurf::Wall; }, PI / 6.0);
			break;
		case EBuildingKind::Dome:
			S.Lathe(Profile(16, [](double U) { return 0.5 * FMath::Sqrt(FMath::Max(1.0 - U * U, 0.0)); }), 24, true, [](int32 i) { return i < 5 ? ESurf::Wall : ESurf::Glass; });
			break;
		case EBuildingKind::Pod:
			// An egg, broader below, its foot flattened where it grows from the ground.
			S.Lathe(Profile(18, [](double U) { const double V = 0.08 + 0.92 * U; return 0.5 * FMath::Pow(FMath::Sin(PI * V), 0.75) * (1.0 - 0.25 * V); }), 20, true, ESurf::Wall);
			break;
		case EBuildingKind::BulbTower:
			// Three bulbs on a stem, shrinking upward, the stem showing between them: the widest at the foot, its base
			// broadened where it grows from the ground. The collision is a hull per band, bulb by bulb.
			S.Lathe(Profile(48, [](double U)
			{
				auto Bulb = [U](double C, double H, double Rad) { const double T = (U - C) / H; return FMath::Abs(T) < 1.0 ? Rad * FMath::Sqrt(1.0 - T * T) : 0.0; };
				const double Foot = U < 0.18 ? 0.5 * FMath::Sqrt(1.0 - FMath::Square((U - 0.18) / 0.18 * 0.8)) : 0.0;
				const double Stem = 0.07 * (1.0 - FMath::Max(U - 0.96, 0.0) / 0.04);
				return FMath::Max(FMath::Max(FMath::Max(Bulb(0.18, 0.18, 0.5), Foot), FMath::Max(Bulb(0.55, 0.14, 0.36), Bulb(0.83, 0.11, 0.24))), Stem);
			}), 18, true, ESurf::Wall, UE_DOUBLE_HALF_PI, 4);
			break;
		case EBuildingKind::Fire:
			// A low ring of stones and a cone of flame in it.
			S.Lathe({ V2(0.5, -0.5), V2(0.5, -0.38), V2(0.36, -0.38) }, 10, false, ESurf::Blank);
			S.Lathe(Profile(6, [](double U) { return 0.36 * FMath::Pow(1.0 - U, 1.3); }), 10, true, ESurf::Blank);
			// No collision: the crew walk round it, or through.
			S.Parts.Reset();
			break;
		case EBuildingKind::Slab:
			S.Tray(V3(-0.5, -0.5, -0.5), V3(0.5, 0.5, -0.34), 0.015);
			S.Tray(V3(-0.47, -0.2, -0.355), V3(0.47, 0.22, 0.45), 0.02);
			S.Plant(0.2, 0.01, 0.2, 0.2, 0.43, 0.5); S.Plant(-0.25, 0.02, 0.1, 0.22, 0.43, 0.475);
			break;
		case EBuildingKind::Podium:
			S.Tray(V3(-0.5, -0.5, -0.5), V3(0.5, 0.5, -0.36), 0.012);
			S.Tray(V3(-0.42, -0.42, -0.372), V3(0.2, 0.2, 0.45), 0.018);
			S.Plant(-0.1, -0.1, 0.3, 0.26, 0.43, 0.485); S.Plant(0.36, 0.3, 0.12, 0.2, -0.372, -0.345);
			S.Mast(-0.32, -0.32, 0.007, 0.43, 0.5);
			break;
		case EBuildingKind::Stepped:
		{
			const double Hw[5] = { 0.5, 0.42, 0.33, 0.23, 0.13 }, Zt[6] = { -0.5, -0.22, 0.05, 0.25, 0.36, 0.42 };
			for (int32 k = 0; k < 5; ++k) { S.Tray(V3(-Hw[k], -Hw[k], Zt[k]), V3(Hw[k], Hw[k], Zt[k + 1]), 0.008); }
			S.Mast(0.0, 0.0, 0.012, 0.41, 0.5);
			break;
		}
		case EBuildingKind::Court:
			S.Tray(V3(-0.5, -0.5, -0.5), V3(0.5, -0.2, 0.46), 0.035); S.Tray(V3(-0.5, 0.2, -0.5), V3(0.5, 0.5, 0.46), 0.035);
			S.Tray(V3(-0.5, -0.2, -0.5), V3(-0.22, 0.2, 0.38), 0.035, 0.012, SideTop | SideBottom | SideLeft | SideRight); S.Tray(V3(0.22, -0.2, -0.5), V3(0.5, 0.2, 0.38), 0.035, 0.012, SideTop | SideBottom | SideLeft | SideRight);
			S.Plant(0.25, -0.34, 0.16, 0.14, 0.42, 0.5); S.Plant(-0.2, 0.34, 0.2, 0.12, 0.42, 0.48);
			break;
		case EBuildingKind::LBlock:
			S.Tray(V3(-0.5, -0.5, -0.5), V3(0.5, -0.08, 0.46), 0.035);
			S.Tray(V3(0.08, -0.08, -0.5), V3(0.5, 0.5, 0.3), 0.035, 0.012, SidesAll & ~SideFront);
			S.Plant(-0.2, -0.28, 0.2, 0.18, 0.42, 0.5); S.Plant(0.3, 0.2, 0.12, 0.16, 0.26, 0.33);
			break;
		case EBuildingKind::Terrace:
			// (From the first simpler level on, one long house: its bays come out as wide.)
			for (int32 k = 0; k < (Lod == 0 ? 4 : 1); ++k)
			{
				const double X0 = -0.5 + 0.25 * k, X1 = Lod == 0 ? X0 + 0.25 : 0.5;
				S.Box(V3(X0, -0.42, -0.5), V3(X1, 0.44, 0.1), ESurf::Wall, ESurf::Roof, SideFront | SideBack | SideBottom | (k == 0 ? SideLeft : 0) | (Lod > 0 || k == 3 ? SideRight : 0));
				if (Lod == 0)
				{
					S.Box(V3(X0 + 0.03, -0.5, -0.5), V3(X0 + 0.115, -0.42, -0.02), ESurf::Wall, ESurf::Trim, SidesRound | SideTop, false);
					S.Plant(X1 - (k == 3 ? 0.02 : 0.0), 0.1, 0.035, 0.12, 0.2, 0.5, ESurf::Gable);
				}
			}
			S.Roof(V2(-0.5, -0.46), V2(0.5, 0.5), 0.08, 0.44);
			break;
		case EBuildingKind::Gable:
			S.Box(V3(-0.46, -0.12, -0.5), V3(0.46, 0.46, 0.05), ESurf::Wall, ESurf::Roof, SidesRound | SideBottom);
			S.Roof(V2(-0.5, -0.16), V2(0.5, 0.5), 0.03, 0.44);
			S.Box(V3(-0.42, -0.46, -0.5), V3(0.06, -0.12, 0.05), ESurf::Wall, ESurf::Roof, SideFront | SideLeft | SideRight | SideBottom);
			S.Roof(V2(-0.46, -0.5), V2(0.1, 0.17), 0.03, 0.4, true);
			S.Plant(0.34, 0.2, 0.07, 0.08, 0.1, 0.5, ESurf::Gable);
			break;
		case EBuildingKind::Hip:
			S.Box(V3(-0.45, -0.44, -0.5), V3(0.45, 0.44, 0.1), ESurf::Wall, ESurf::Roof, SidesRound | SideBottom);
			S.HipRoof(V2(-0.5, -0.5), V2(0.5, 0.5), 0.08, 0.46, 0.3);
			S.Plant(-0.3, 0.12, 0.07, 0.09, 0.15, 0.5, ESurf::Gable);
			if (Lod == 0) { S.Box(V3(-0.09, -0.4, 0.12), V3(0.09, -0.1, 0.3), ESurf::Wall, ESurf::Trim, SidesRound | SideTop, false); }
			break;
		case EBuildingKind::Round:
			S.Lathe({ V2(0.5, -0.5), V2(0.5, 0.45), V2(0.47, 0.45), V2(0.47, 0.43) }, 32, true, [](int32 i) { return i == 0 ? ESurf::Wall : ESurf::Trim; });
			if (Lod < 2) { S.Lathe({ V2(0.24, 0.42), V2(0.24, 0.5) }, 16, true, ESurf::Blank, UE_DOUBLE_HALF_PI, 0, ESurf::Trim); }
			break;
		case EBuildingKind::Twist:
		{
			// A square that turns by seventy-five degrees as it climbs, inside the round of its corners.
			constexpr double Half = 0.352, Top = 0.47, Turn = 75.0 * PI / 180.0;
			const int32 Steps = Lod == 0 ? 14 : (Lod == 1 ? 7 : 4);
			auto Dir = [&](double U, double Quarter) { const double A = Turn * U + Quarter * UE_DOUBLE_HALF_PI; return V2(FMath::Cos(A), FMath::Sin(A)); };
			for (int32 i = 0; i < Steps; ++i)
			{
				for (int32 q = 0; q < 4; ++q)
				{
					V3 P[4]; FCorner C[4];
					for (int32 k = 0; k < 4; ++k)
					{
						const double U = (double)(i + (k >= 2 ? 1 : 0)) / Steps, Along = k == 1 || k == 2 ? Half : -Half;
						const V2 Out = Dir(U, q), Ta(-Out.Y, Out.X), At = Out * Half + Ta * Along;
						P[k] = V3(At.X, At.Y, FMath::Lerp(-0.5, Top, U));
						C[k] = FShape::OnWall(V3(Out.X, Out.Y, 0.0), V2(1.0, 0.0), Along, Half, -0.5, Top, ESurf::Wall);
					}
					S.Tri(P[0], P[1], P[2], C[0], C[1], C[2]); S.Tri(P[0], P[2], P[3], C[0], C[2], C[3]);
				}
			}
			FCorner C[4]; V3 P[4], Q[4];
			for (int32 k = 0; k < 4; ++k)
			{
				const V2 A = Dir(1.0, k) * Half + Dir(1.0, k + 1) * Half, B = Dir(0.0, k) * Half + Dir(0.0, k + 1) * Half;
				P[k] = V3(A.X, A.Y, Top); Q[k] = V3(B.X, B.Y, -0.5);
				const V2 L(k == 0 || k == 3 ? Half : -Half, k < 2 ? Half : -Half);
				C[k].Uv[0] = FVector2f((float)L.X, (float)L.Y); C[k].Uv[1] = FVector2f((float)Half, (float)Half); C[k].Uv[2] = FVector2f((float)(Top + 0.5), (float)(Top + 0.5)); C[k].Uv[3] = FVector2f((float)(uint8)ESurf::Roof, 0.f);
			}
			S.Tri(P[0], P[1], P[2], C[0], C[1], C[2]); S.Tri(P[0], P[2], P[3], C[0], C[2], C[3]);
			if (Lod == 0) { S.Quad(Q[0], Q[1], Q[2], Q[3], V3(0, 0, -1), ESurf::Blank); }
			for (int32 b = 0; b < 5; ++b)
			{
				FPart& Pt = S.Parts.AddDefaulted_GetRef();
				for (int32 e = 0; e < 2; ++e) for (int32 k = 0; k < 4; ++k) { const double U = (b + e) / 5.0; const V2 A = (Dir(U, k) + Dir(U, k + 1)) * Half; Pt.Points.Add(V3(A.X, A.Y, FMath::Lerp(-0.5, Top, U))); }
			}
			S.Mast(0.0, 0.0, 0.008, Top, 0.5);
			break;
		}
		case EBuildingKind::Garden:
			for (int32 k = 0; k < 5; ++k)
			{
				// Each storey's roof as far as the next one's front: the gardens, and the last's whole.
				const double Y0 = -0.5 + 0.17 * k, Y1 = k < 4 ? Y0 + 0.17 : 0.5, Z0 = -0.5 + 0.2 * k, Z1 = Z0 + 0.2 - (k == 4 ? 0.02 : 0.0), X = 0.5 - 0.035 * k;
				S.Box(V3(-X, Y0, Z0), V3(X, 0.5, Z1), ESurf::Wall, ESurf::Roof, SidesRound | (k == 0 ? SideBottom : 0));
				S.Top(V2(-X, Y0), V2(X, Y1), Z1);
				if (k < 4 && Lod == 0) { S.Box(V3(-X, Y0, Z1), V3(X, Y0 + 0.012, Z1 + 0.02), ESurf::Trim, ESurf::Trim, SidesRound | SideTop, false); }
			}
			S.Plant(0.0, 0.36, 0.3, 0.14, 0.48, 0.5);
			break;
		case EBuildingKind::Needle:
			S.Lathe({ V2(0.34, -0.5), V2(0.2, -0.46), V2(0.1, -0.36), V2(0.075, -0.1), V2(0.07, 0.2), V2(0.42, 0.25), V2(0.5, 0.28), V2(0.5, 0.3), V2(0.4, 0.335), V2(0.06, 0.36), V2(0.02, 0.42), V2(0.0, 0.5) }, 24, true,
				[](int32 i) { return i == 5 || i == 6 ? ESurf::Glass : ESurf::Trim; }, UE_DOUBLE_HALF_PI, 3);
			break;
		case EBuildingKind::Tree:
			// A trunk and a full crown on it, a lesser one leaning out on two of its sides. Its trunk alone stops anyone.
			S.Lathe({ V2(0.045, -0.5), V2(0.032, -0.2), V2(0.27, -0.22), V2(0.4, -0.06), V2(0.42, 0.12), V2(0.31, 0.34), V2(0.14, 0.47), V2(0.0, 0.5) }, 12, true, [](int32 i) { return i == 0 ? ESurf::Trim : ESurf::Leaf; });
			if (Lod == 0)
			{
				for (const FVector2d& At : { V2(0.22, 0.1), V2(-0.17, -0.2) })
				{
					TArray<FVector2d> Ball;
					for (int32 i = 0; i <= 5; ++i) { const double A = PI * (i / 5.0 - 0.5); Ball.Add(V2(0.27 * FMath::Cos(A), -0.03 + At.X * 0.3 + 0.24 * FMath::Sin(A))); }
					const int32 First = M.MaxVertexID();
					S.Lathe(Ball, 8, true, ESurf::Leaf);
					for (int32 v = First; v < M.MaxVertexID(); ++v) { M.SetVertex(v, M.GetVertex(v) + FVector3d(At.X, At.Y, 0.0)); }
				}
			}
			S.Parts.Reset();
			S.Solid(V3(-0.04, -0.04, -0.5), V3(0.04, 0.04, -0.1));
			break;
		case EBuildingKind::Stack:
		{
			const V3 Lo[5] = { V3(-0.42, -0.36, -0.5), V3(-0.28, -0.5, -0.3), V3(-0.5, -0.3, -0.1), V3(-0.2, -0.46, 0.1), V3(-0.38, -0.2, 0.3) };
			const V3 Hi[5] = { V3(0.34, 0.42, -0.3), V3(0.5, 0.24, -0.1), V3(0.2, 0.46, 0.1), V3(0.46, 0.2, 0.3), V3(0.24, 0.5, 0.47) };
			for (int32 k = 0; k < 5; ++k) { S.Tray(Lo[k], Hi[k], 0.012, 0.012); if (k > 0) { S.Under(Lo[k], Hi[k]); } }
			S.Plant(-0.05, 0.2, 0.22, 0.2, 0.455, 0.5);
			break;
		}
		case EBuildingKind::Discs:
		{
			// The stem, and on it disc over disc: an underside, a rim of rooms, a garden, the stem again.
			const double Rd[4] = { 0.32, 0.38, 0.44, 0.5 }, Zd[4] = { -0.38, -0.15, 0.08, 0.31 };
			TArray<V2> Prof = { V2(0.21, -0.5) };
			for (int32 k = 0; k < 4; ++k) { Prof.Append({ V2(0.13, Zd[k]), V2(Rd[k], Zd[k] + 0.035), V2(Rd[k], Zd[k] + 0.155), V2(0.13, Zd[k] + 0.16) }); }
			Prof.Add(V2(0.05, 0.5));
			S.bOwnRounds = true;
			S.Lathe(Prof, 32, true, [](int32 i) { const int32 j = (i + 3) % 4; return i == 0 || j == 0 ? ESurf::Trim : (j == 1 ? ESurf::Wall : (j == 2 ? ESurf::Turf : ESurf::Glass)); }, UE_DOUBLE_HALF_PI, 0, ESurf::Trim);
			S.Parts.Reset();
			S.Drum(0.21, -0.5, 0.13, -0.38);
			S.Drum(0.13, -0.38, 0.13, 0.48);
			for (int32 k = 0; k < 4; ++k) { S.Drum(Rd[k], Zd[k] + 0.035, Rd[k], Zd[k] + 0.155, 16); }
			break;
		}
		case EBuildingKind::Flare:
			S.Loft(FShape::Hex(0.25, 0.25), -0.5, FShape::Hex(0.5, 0.5), 0.36, ESurf::Wall);
			S.HexTray(0.5, 0.5, 0.36, 0.47, 0.02);
			S.Plant(0.08, 0.0, 0.26, 0.24, 0.45, 0.49);
			S.Mast(-0.2, 0.1, 0.007, 0.45, 0.5);
			break;
		case EBuildingKind::Perch:
			S.Tray(V3(-0.3, -0.38, -0.5), V3(0.2, 0.42, 0.0), 0.02, 0.02);
			S.Tray(V3(-0.5, -0.5, 0.0), V3(0.5, 0.18, 0.46), 0.05, 0.02);
			S.Under(V3(-0.5, -0.5, 0.0), V3(0.5, 0.18, 0.46));
			S.Plant(0.26, -0.1, 0.12, 0.14, 0.4, 0.5);
			break;
		case EBuildingKind::Gantry:
		{
			for (int32 k = 0; k < 4; ++k)
			{
				const double X = k & 1 ? 0.455 : -0.455, Y = k & 2 ? 0.43 : -0.43;
				S.Box(V3(X - 0.045, Y - 0.07, -0.5), V3(X + 0.045, Y + 0.07, 0.43), ESurf::Trim, ESurf::Trim, SidesRound);
			}
			S.Tray(V3(-0.5, -0.5, 0.43), V3(0.5, 0.5, 0.49), 0.01);
			S.Under(V3(-0.5, -0.5, 0.43), V3(0.5, 0.5, 0.49));
			// Three hung from it, on cables, no two as low.
			const V3 Lo[3] = { V3(-0.37, -0.36, -0.2), V3(-0.08, -0.1, -0.36), V3(0.2, -0.38, 0.02) }, Hi[3] = { V3(-0.12, 0.08, 0.38), V3(0.16, 0.38, 0.31), V3(0.38, 0.02, 0.36) };
			for (int32 k = 0; k < 3; ++k)
			{
				S.Tray(Lo[k], Hi[k], 0.012); S.Under(Lo[k], Hi[k]);
				if (Lod > 1) { continue; }
				for (int32 c = 0; c < 4; ++c)
				{
					const double X = c & 1 ? Hi[k].X - 0.03 : Lo[k].X + 0.03, Y = c & 2 ? Hi[k].Y - 0.03 : Lo[k].Y + 0.03;
					S.Box(V3(X - 0.006, Y - 0.006, Hi[k].Z - 0.012), V3(X + 0.006, Y + 0.006, 0.43), ESurf::Trim, ESurf::Trim, SidesRound, false);
				}
			}
			S.Mast(0.44, 0.42, 0.007, 0.48, 0.5);
			break;
		}
		case EBuildingKind::Stalk:
			S.bOwnRounds = true;
			S.Lathe({ V2(0.09, -0.5), V2(0.05, -0.42), V2(0.045, 0.46), V2(0.0, 0.5) }, 10, true, ESurf::Trim);
			for (int32 k = 0; k < 3; ++k)
			{
				const double A = -UE_DOUBLE_HALF_PI + 2.0 * PI * k / 3.0;
				S.Moved(V3(0.26 * FMath::Cos(A), 0.26 * FMath::Sin(A), -0.08 + 0.19 * k), [&]()
				{
					S.Lathe({ V2(0.05, -0.17), V2(0.22, -0.1), V2(0.22, 0.1), V2(0.05, 0.16) }, 16, true, [](int32 i) { return i == 1 ? ESurf::Wall : ESurf::Trim; }, UE_DOUBLE_HALF_PI, 0, ESurf::Trim);
				});
			}
			break;
		case EBuildingKind::Mound:
		{
			TArray<V2> Prof;
			for (int32 i = 0; i <= 8; ++i) { const double U = 0.9 * i / 8.0; Prof.Add(V2(0.5 * FMath::Sqrt(1.0 - U), -0.5 + U)); }
			Prof.Append({ V2(0.145, 0.45), V2(0.09, 0.485), V2(0.0, 0.5) });
			S.Lathe(Prof, 24, true, [](int32 i) { return i < 8 ? ESurf::Turf : (i == 8 ? ESurf::Trim : ESurf::Glass); });
			// Its front, and a light on either side.
			S.Box(V3(-0.2, -0.47, -0.5), V3(0.2, -0.1, 0.08), ESurf::Wall, ESurf::Turf, SideFront | SideLeft | SideRight | SideTop);
			S.Box(V3(0.12, -0.1, -0.5), V3(0.44, 0.12, 0.02), ESurf::Wall, ESurf::Turf, SideFront | SideBack | SideRight | SideTop);
			S.Box(V3(-0.44, -0.1, -0.5), V3(-0.12, 0.12, 0.02), ESurf::Wall, ESurf::Turf, SideFront | SideBack | SideLeft | SideTop);
			break;
		}
		case EBuildingKind::Well:
		{
			S.bOwnRounds = true;
			const TArray<V2> Prof = { V2(0.5, -0.5), V2(0.46, -0.1), V2(0.42, 0.3), V2(0.385, 0.5), V2(0.345, 0.5), V2(0.345, 0.12), V2(0.27, 0.1), V2(0.27, -0.44), V2(0.0, -0.45) };
			S.Lathe(Prof, 32, true, [](int32 i) { return i < 3 || i == 5 || i == 7 ? ESurf::Turf : (i == 3 ? ESurf::Trim : ESurf::Wall); });
			// Its bank and its terrace in eight pieces each, so its court is open to who comes down into it.
			S.Parts.Reset();
			for (int32 s = 0; s < 8; ++s)
			{
				for (int32 q = 0; q < 2; ++q)
				{
					FPart& Pt = S.Parts.AddDefaulted_GetRef();
					for (int32 e = 0; e <= 2; ++e)
					{
						const double A = 2.0 * PI * (s + 0.5 * e) / 8.0, C = FMath::Cos(A), Sn = FMath::Sin(A);
						const V2 Bank[4] = { V2(0.5, -0.5), V2(0.385, 0.5), V2(0.345, 0.5), V2(0.345, -0.5) }, Step[4] = { V2(0.345, -0.5), V2(0.345, 0.11), V2(0.27, 0.1), V2(0.27, -0.5) };
						for (const V2& V : q == 0 ? Bank : Step) { Pt.Points.Add(V3(V.X * C, V.X * Sn, V.Y)); }
					}
				}
			}
			S.Drum(0.27, -0.5, 0.27, -0.445);
			break;
		}
		case EBuildingKind::Lantern:
			S.bOwnRounds = true;
			S.Lathe({ V2(0.5, -0.5), V2(0.45, -0.42), V2(0.38, -0.34), V2(0.33, -0.3), V2(0.33, -0.21), V2(0.27, -0.17), V2(0.15, -0.14), V2(0.0, -0.13) }, 28, true, [](int32 i) { return i == 3 ? ESurf::Wall : ESurf::Turf; }, UE_DOUBLE_HALF_PI, 3);
			S.Loft(FShape::Hex(0.16, 0.16), -0.2, FShape::Hex(0.05, 0.05), 0.46, ESurf::Glass);
			S.HexCap(FShape::Hex(0.05, 0.05), 0.46, ESurf::Trim);
			S.Mast(0.0, 0.0, 0.008, 0.46, 0.5);
			break;
		case EBuildingKind::HexBlock:
			S.HexTray(0.5, 0.5, -0.5, 0.46, 0.035);
			S.Plant(0.14, 0.12, 0.2, 0.18, 0.42, 0.5); S.Plant(-0.2, 0.06, 0.12, 0.16, 0.42, 0.47);
			break;
		case EBuildingKind::HexTower:
			S.HexTray(0.5, 0.5, -0.5, -0.24);
			S.HexTray(0.39, 0.39, -0.24, 0.2);
			S.HexTray(0.27, 0.27, 0.2, 0.44);
			S.Plant(0.04, 0.02, 0.2, 0.18, 0.42, 0.465);
			S.Mast(-0.1, -0.1, 0.008, 0.42, 0.5);
			break;
		case EBuildingKind::Stump:
		{
			const double Tops[16] = { 0.62, 0.4, 0.66, 0.34, 0.92, 0.7, 0.44, 0.3, 0.26, 0.46, 0.36, 0.6, 1.0, 0.78, 0.5, 0.72 };
			S.BrokenWalls(Tops, 0.045, 0.14);
			if (Lod < 2) { S.Chunk(V3(0.2, -0.16, -0.3), V3(0.17, 0.1, 0.03), 0.7, 0.35); S.Chunk(V3(-0.2, 0.2, -0.31), V3(0.14, 0.12, 0.03), 2.2, 0.3); }
			break;
		}
		case EBuildingKind::Husk:
		{
			// The corner at its front right is gone nearly to the ground.
			const double Tops[16] = { 0.94, 0.84, 0.56, 0.32, 0.13, 0.32, 0.52, 0.76, 0.97, 0.92, 1.0, 0.95, 0.99, 0.88, 0.97, 0.9 };
			S.BrokenWalls(Tops, 0.03, 0.03);
			// Each floor broken off further back than the one below it.
			const double Front[5] = { -0.42, -0.3, -0.12, 0.08, 0.24 }, Right[5] = { 0.44, 0.4, 0.46, 0.38, 0.3 };
			for (int32 k = 0; k < 5; ++k) { S.Slab(V2(-0.465, Front[k]), V2(Right[k], 0.465), -0.5 + 0.155 * (k + 1), 0.018); }
			break;
		}
		case EBuildingKind::Frame:
		{
			// Three columns by three, a floor to each of seven levels, the upper ones with less and less of it left, and the lifts' shaft.
			const double Col[9] = { 0.98, 0.9, 0.55, 1.0, 0.86, 0.7, 0.9, 0.78, 0.42 };
			for (int32 i = 0; i < 9; ++i)
			{
				const double X = -0.46 + 0.46 * (i % 3), Y = 0.46 - 0.46 * (i / 3), W = 0.03;
				if (Lod == 2 && i % 2 == 1) { continue; }
				S.Box(V3(X - W, Y - W, -0.5), V3(X + W, Y + W, Col[i] - 0.5), ESurf::Blank, ESurf::Blank, SidesRound | SideTop | SideBottom);
			}
			const double Right[7] = { 0.5, 0.5, 0.49, 0.5, 0.3, 0.1, -0.06 }, Front[7] = { -0.5, -0.49, -0.5, -0.38, -0.5, -0.2, 0.08 };
			for (int32 k = 0; k < 7; ++k) { S.Slab(V2(-0.5, Front[k]), V2(Right[k], 0.5), -0.5 + 0.125 * (k + 1), 0.016); }
			S.Box(V3(-0.22, 0.02, -0.5), V3(0.02, 0.26, 0.47), ESurf::Gable, ESurf::Blank);
			break;
		}
		case EBuildingKind::Rubble:
		{
			// A heap on a grid of its own, its heights from a hash of where they are, and slabs sticking out of it.
			constexpr int32 Num = 8;
			const int32 Step = Lod == 2 ? 2 : 1;
			auto At = [](int32 i, int32 j)
			{
				const double X = -0.5 + (double)i / Num, Y = -0.5 + (double)j / Num;
				const uint32 H = ((uint32)i * 73856093u ^ (uint32)j * 19349663u ^ 0x9e37u) * 0x5bd1e995u;
				const double Rim = FMath::Max(1.0 - 4.0 * (X * X + Y * Y), 0.0);
				return V3(X, Y, -0.5 + FMath::Min(Rim * (0.35 + 0.55 * ((H >> 13) & 0xffu) / 255.0), 0.85));
			};
			for (int32 i = 0; i < Num; i += Step) for (int32 j = 0; j < Num; j += Step)
			{
				const V3 A = At(i, j), B = At(i + Step, j), C = At(i + Step, j + Step), D = At(i, j + Step);
				S.Flat(A, B, C, V3(0, 0, 1), ESurf::Blank); S.Flat(A, C, D, V3(0, 0, 1), ESurf::Blank);
			}
			if (Lod == 0) { S.Quad(V3(-0.5, -0.5, -0.5), V3(-0.5, 0.5, -0.5), V3(0.5, 0.5, -0.5), V3(0.5, -0.5, -0.5), V3(0, 0, -1), ESurf::Blank); }
			// (Solid as a low cone of it.)
			S.Drum(0.46, -0.5, 0.18, -0.02);
			if (Lod < 2)
			{
				S.Chunk(V3(0.14, 0.08, 0.2), V3(0.28, 0.13, 0.025), 0.5, 1.1); S.Chunk(V3(-0.2, -0.08, -0.12), V3(0.18, 0.11, 0.025), 2.6, 0.6);
				S.Chunk(V3(0.02, -0.28, -0.22), V3(0.15, 0.1, 0.03), 4.4, 0.4);
			}
			break;
		}
		default:
			S.Box(V3(-0.5, -0.5, -0.5), V3(0.5, 0.5, 0.5));
			break;
		}
		for (int32 V : M.VertexIndicesItr()) { M.SetVertex(V, M.GetVertex(V) * 100.0); }
		// The faces above are wound outward by the right-hand rule, but GeometryCore's triangle normal is
		// (C - A) x (B - A), the left-handed reading, and the renderer shows the side that normal faces: as
		// written every building drew its inside. Turn them so each face's normal leaves the building.
		M.ReverseOrientation(false);
		// What each corner was given (by vertex: no vertex is shared, so the turn keeps them).
		FDynamicMeshNormalOverlay* N = M.Attributes()->PrimaryNormals();
		for (int32 T : M.TriangleIndicesItr())
		{
			const FIndex3i Tv = M.GetTriangle(T);
			N->SetTriangle(T, FIndex3i(N->AppendElement(S.Corners[Tv.A].N), N->AppendElement(S.Corners[Tv.B].N), N->AppendElement(S.Corners[Tv.C].N)));
			for (int32 L = 0; L < 4; ++L)
			{
				FDynamicMeshUVOverlay* Uv = M.Attributes()->GetUVLayer(L);
				const int32 E0 = Uv->AppendElement(S.Corners[Tv.A].Uv[L]), E1 = Uv->AppendElement(S.Corners[Tv.B].Uv[L]), E2 = Uv->AppendElement(S.Corners[Tv.C].Uv[L]);
				Uv->SetTriangle(T, FIndex3i(E0, E1, E2));
			}
		}
		if (OutParts) { *OutParts = MoveTemp(S.Parts); }
	}
}

int32 SlonkBuildings::Sides(EBuildingKind Kind)
{
	switch (Kind)
	{
	case EBuildingKind::Flare: case EBuildingKind::HexBlock: case EBuildingKind::HexTower: return 6;
	case EBuildingKind::Discs: case EBuildingKind::Mound: case EBuildingKind::Well: case EBuildingKind::Lantern: return 0;
	default: return 4;
	}
}

const TCHAR* SlonkBuildings::KindName(EBuildingKind Kind)
{
	static const TCHAR* Names[(int32)EBuildingKind::Count] = { TEXT("Block"), TEXT("Tower"), TEXT("House"), TEXT("Hut"), TEXT("Pueblo"), TEXT("RoundTower"),
		TEXT("Works"), TEXT("Spire"), TEXT("Dome"), TEXT("Pod"), TEXT("BulbTower"), TEXT("Fire"), TEXT("Footing"),
		TEXT("Pad"), TEXT("Slab"), TEXT("Podium"), TEXT("Stepped"), TEXT("Court"), TEXT("LBlock"), TEXT("Terrace"), TEXT("Gable"), TEXT("Hip"), TEXT("Round"), TEXT("Twist"), TEXT("Garden"), TEXT("Needle"), TEXT("Tree"),
		TEXT("Stack"), TEXT("Discs"), TEXT("Flare"), TEXT("Perch"), TEXT("Gantry"), TEXT("Stalk"), TEXT("Mound"), TEXT("Well"), TEXT("Lantern"), TEXT("HexBlock"), TEXT("HexTower"),
		TEXT("Stump"), TEXT("Husk"), TEXT("Frame"), TEXT("Rubble") };
	return (int32)Kind < (int32)EBuildingKind::Count ? Names[(int32)Kind] : TEXT("?");
}

UStaticMesh* SlonkBuildings::GetMesh(EBuildingKind Kind)
{
	const int32 K = (int32)Kind;
	if (K < 0 || K >= (int32)EBuildingKind::Count) { return nullptr; }
	if (GMeshes[K]) { return GMeshes[K]; }
	constexpr int32 NumLods = 3;
	FDynamicMesh3 Lods[NumLods];
	TArray<FPart> Parts;
	for (int32 L = 0; L < NumLods; ++L) { Build(Lods[L], Kind, L, L == 0 ? &Parts : nullptr); }
	// By how big the building is on the screen, taking those of its kind together (their mean size): a block of 40 m goes
	// without its parapet and what stands on its roof from about a kilometre off, and is bare bulk from about four.
	const float ScreenSizes[NumLods] = { 1.f, 0.05f, 0.013f };
	UStaticMesh* Mesh = SlonkProcMesh::MakeStaticMesh(*FString::Printf(TEXT("SlonkBuilding%d"), K), TEXT("Walls"), Lods, ScreenSizes, FVector::ZeroVector);
	Mesh->CreateBodySetup();
	if (UBodySetup* BS = Mesh->GetBodySetup())
	{
		// A box or a convex hull per part, in cm.
		for (const FPart& Pt : Parts)
		{
			if (Pt.bBox)
			{
				const FVector3d Size = (Pt.Max - Pt.Min) * 100.0;
				FKBoxElem B((float)Size.X, (float)Size.Y, (float)Size.Z);
				B.Center = FVector((Pt.Min + Pt.Max) * 50.0);
				BS->AggGeom.BoxElems.Add(B);
				continue;
			}
			FKConvexElem C;
			for (const FVector3d& V : Pt.Points) { C.VertexData.Add(FVector(V * 100.0)); }
			C.UpdateElemBox();
			BS->AggGeom.ConvexElems.Add(MoveTemp(C));
		}
		BS->CollisionTraceFlag = CTF_UseSimpleAsComplex;
		SlonkProcMesh::MakeHulls(*BS);
	}
	GMeshes[K] = Mesh;
	return Mesh;
}

double SlonkBuildings::WorstWallSpan(EBuildingKind Kind)
{
	FDynamicMesh3 Dm;
	Build(Dm, Kind, 0, nullptr);
	double Worst = 0.0;
	const FDynamicMeshUVOverlay* Span = Dm.Attributes()->GetUVLayer(2);
	const FDynamicMeshUVOverlay* Surf = Dm.Attributes()->GetUVLayer(3);
	for (int32 T : Dm.TriangleIndicesItr())
	{
		const FIndex3i Tv = Dm.GetTriangle(T), Es = Span->GetTriangle(T), Ef = Surf->GetTriangle(T);
		for (int32 k = 0; k < 3; ++k)
		{
			if (FMath::RoundToInt32(Surf->GetElement(Ef[k]).X) != (int32)ESurf::Wall) { continue; }
			const FVector2f Z = Span->GetElement(Es[k]);
			const double At = Dm.GetVertex(Tv[k]).Z / 100.0 + 0.5;
			Worst = FMath::Max3(Worst, (double)Z.X - At, At - (double)Z.Y);
		}
	}
	return Worst;
}

double SlonkBuildings::OpenWall(EBuildingKind Kind)
{
	FDynamicMesh3 Dm;
	TArray<FPart> Parts;
	Build(Dm, Kind, 0, &Parts);
	const FDynamicMeshUVOverlay* Surf = Dm.Attributes()->GetUVLayer(3);
	double All = 0.0, Open = 0.0;
	for (int32 T : Dm.TriangleIndicesItr())
	{
		if (FMath::RoundToInt32(Surf->GetElement(Surf->GetTriangle(T).A).X) != (int32)ESurf::Wall) { continue; }
		const FIndex3i Tv = Dm.GetTriangle(T);
		const FVector3d A = Dm.GetVertex(Tv.A) / 100.0, B = Dm.GetVertex(Tv.B) / 100.0, C = Dm.GetVertex(Tv.C) / 100.0;
		constexpr int32 Num = 12;
		const double Each = Dm.GetTriArea(T) / (0.5 * Num * (Num + 1));
		for (int32 i = 0; i < Num; ++i) for (int32 j = 0; i + j < Num; ++j)
		{
			const double U = (i + 1.0 / 3.0) / Num, V = (j + 1.0 / 3.0) / Num;
			const FVector3d P = A + (B - A) * U + (C - A) * V;
			bool bIn = false;
			for (const FPart& Pt : Parts)
			{
				if (!Pt.bBox) { continue; }
				constexpr double Eps = 0.001;
				if (P.X > Pt.Min.X - Eps && P.Y > Pt.Min.Y - Eps && P.Z > Pt.Min.Z - Eps && P.X < Pt.Max.X + Eps && P.Y < Pt.Max.Y + Eps && P.Z < Pt.Max.Z + Eps) { bIn = true; break; }
			}
			All += Each; Open += bIn ? 0.0 : Each;
		}
	}
	return All > 0.0 ? Open / All : 0.0;
}

void SlonkBuildings::ShapeStats(EBuildingKind Kind, double& OutVolume, double& OutWorstFacing, int32& OutCollisionParts)
{
	FDynamicMesh3 Dm;
	TArray<FPart> Parts;
	Build(Dm, Kind, 0, &Parts);
	OutCollisionParts = Parts.Num();
	OutVolume = 0.0;
	OutWorstFacing = 1.0;
	const FDynamicMeshNormalOverlay* N = Dm.Attributes()->PrimaryNormals();
	for (int32 T : Dm.TriangleIndicesItr())
	{
		// The face's normal as the mesh reads its winding (the side the renderer shows), against its corners' normals.
		FVector3d Fn, Centroid; double Area;
		Dm.GetTriInfo(T, Fn, Area, Centroid);
		OutVolume += Area * Fn.Dot(Centroid) / 3.0 / 1.0e6;
		const FIndex3i E = N->GetTriangle(T);
		const FVector3d Corner = Normalized(FVector3d(N->GetElement(E.A) + N->GetElement(E.B) + N->GetElement(E.C)));
		OutWorstFacing = FMath::Min(OutWorstFacing, Fn.Dot(Corner));
	}
}
