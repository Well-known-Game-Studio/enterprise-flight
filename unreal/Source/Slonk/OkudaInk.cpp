// Slonk - what the ship's displays are drawn with.
#include "OkudaInk.h"
#include "LcarsTheme.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/App.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Textures/SlateShaderResource.h"

// ---------------------------------------------------------------------------------------------------------------------
// The ship

namespace OkudaShip
{
#include "ShipViews.inl"

	static float Cross(const FVector2f& A, const FVector2f& B, const FVector2f& C) { return (B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X); }
	static bool Within(const FVector2f& P, const FVector2f& A, const FVector2f& B, const FVector2f& C) { return Cross(A, B, P) >= 0.f && Cross(B, C, P) >= 0.f && Cross(C, A, P) >= 0.f; }

	/** Ear by ear. */
	static void Cover(const TArray<FVector2f>& Ring, TArray<FVector2f>& Points, TArray<int32>& Tris)
	{
		const int32 Base = Points.Num(); Points.Append(Ring); TArray<int32> Left; float Area = 0.f;
		for (int32 i = 0; i < Ring.Num(); ++i) { const FVector2f& A = Ring[i]; const FVector2f& B = Ring[(i + 1) % Ring.Num()]; Area += A.X * B.Y - B.X * A.Y; Left.Add(i); }
		if (Area < 0.f) { Algo::Reverse(Left); }
		while (Left.Num() > 2)
		{
			// (Of those that can be cut the fattest: long thin ones show as hairs.)
			int32 Best = INDEX_NONE; float Fat = -1.f; const int32 N = Left.Num();
			for (int32 i = 0; i < N; ++i)
			{
				const FVector2f& A = Ring[Left[(i + N - 1) % N]]; const FVector2f& B = Ring[Left[i]]; const FVector2f& C = Ring[Left[(i + 1) % N]]; const float Twice = Cross(A, B, C); if (Twice <= 0.f) { continue; }
				const float Long = FMath::Max3((B - A).Size(), (C - B).Size(), (A - C).Size()), Is = Twice / FMath::Max(Long * Long, 1.0e-9f); if (Is <= Fat) { continue; }
				bool bEar = true; for (int32 k = 0; k < N && bEar; ++k) { const FVector2f& P = Ring[Left[k]]; if (P != A && P != B && P != C && Within(P, A, B, C)) { bEar = false; } }
				if (bEar) { Best = i; Fat = Is; }
			}
			if (Best == INDEX_NONE) { Best = 0; }   // (what is left of it is a line)
			else { Tris.Append({ Base + Left[(Best + N - 1) % N], Base + Left[Best], Base + Left[(Best + 1) % N] }); }
			Left.RemoveAt(Best);
		}
	}
}

FHullDrawing::FHullDrawing(const TArray<TArray<FVector2f>>& InOutline, const TArray<TArray<FVector2f>>& InLines) : Outline(InOutline), Lines(InLines)
{
	for (const TArray<FVector2f>& R : Outline) { OkudaShip::Cover(R, Points, Tris); for (const FVector2f& P : R) { Half = FMath::Max(Half, FMath::Abs(P.Y)); } }
	for (int32 f = 0; f < 4 && Outline.Num(); ++f) { float A, B; FOkudaInk::SideOf(*this, f, A, B); for (float Aside : { -16.f, -8.f, 0.f, 8.f, 16.f }) { float In, Out; FOkudaInk::Shell(*this, (A + B) * 0.5f + Aside, In, Out); Rim[f] = FMath::Max(Rim[f], Out * FMath::Cos(FMath::DegreesToRadians(Aside))); } }
}

bool FHullDrawing::Has(const FVector2f& P) const
{
	bool bIn = false;
	for (const TArray<FVector2f>& R : Outline) { for (int32 i = 0, j = R.Num() - 1; i < R.Num(); j = i++) { if ((R[i].Y > P.Y) != (R[j].Y > P.Y) && P.X < (R[j].X - R[i].X) * (P.Y - R[i].Y) / (R[j].Y - R[i].Y) + R[i].X) { bIn = !bIn; } } }
	return bIn;
}

float FHullDrawing::Outside(const FVector2f& P) const
{
	if (Has(P)) { return 0.f; }
	float Least = 1.0e9f;
	for (const TArray<FVector2f>& R : Outline) { for (int32 i = 0, j = R.Num() - 1; i < R.Num(); j = i++) { const FVector2f D = R[i] - R[j]; const float T = FMath::Clamp(FVector2f::DotProduct(P - R[j], D) / FMath::Max(D.SizeSquared(), 1.0e-12f), 0.f, 1.f); Least = FMath::Min(Least, (R[j] + D * T - P).SizeSquared()); } }
	return FMath::Sqrt(Least);
}

const FHullDrawing& FHullDrawing::Plan() { static const FHullDrawing Is(OkudaShip::PlanOutline, OkudaShip::PlanLines); return Is; }
const FHullDrawing& FHullDrawing::Profile() { static const FHullDrawing Is(OkudaShip::ProfileOutline, OkudaShip::ProfileLines); return Is; }
const FHullDrawing& FHullDrawing::ShuttlePlan()
{
	// (One side of her from the bow aft, and the other as it is in a mirror.)
	using P = FVector2f; TArray<P> Side = { { 0.5f, 0.09f }, { 0.46f, 0.13f }, { 0.36f, 0.155f }, { 0.16f, 0.16f }, { 0.16f, 0.195f }, { 0.33f, 0.2f }, { 0.35f, 0.215f }, { 0.35f, 0.255f }, { 0.33f, 0.27f }, { -0.45f, 0.27f }, { -0.48f, 0.255f }, { -0.48f, 0.21f }, { -0.45f, 0.195f }, { -0.36f, 0.195f }, { -0.36f, 0.16f }, { -0.48f, 0.155f }, { -0.5f, 0.135f } };
	auto Both = [](const TArray<P>& One) { TArray<P> All = One; for (int32 i = One.Num() - 1; i >= 0; --i) { All.Add(P(One[i].X, -One[i].Y)); } return All; };
	static const FHullDrawing Is({ Both(Side) }, { Both({ { 0.42f, 0.09f }, { 0.31f, 0.115f } }), Both({ { 0.27f, 0.05f }, { -0.3f, 0.05f } }), { { -0.44f, -0.11f }, { -0.44f, 0.11f } }, { { 0.29f, 0.2f }, { 0.29f, 0.27f } }, { { 0.29f, -0.2f }, { 0.29f, -0.27f } } }); return Is;
}
const FHullDrawing& FHullDrawing::ShuttleProfile()
{
	static const FHullDrawing Is({ { { 0.5f, -0.02f }, { 0.48f, -0.08f }, { 0.4f, -0.125f }, { -0.45f, -0.125f }, { -0.5f, -0.07f }, { -0.5f, 0.1f }, { -0.47f, 0.135f }, { -0.3f, 0.145f }, { -0.27f, 0.185f }, { 0.24f, 0.185f }, { 0.27f, 0.145f }, { 0.34f, 0.135f }, { 0.48f, 0.02f } } },
		{ { { 0.36f, 0.1f }, { 0.44f, 0.03f }, { 0.31f, 0.03f }, { 0.31f, 0.1f }, { 0.36f, 0.1f } }, { { -0.46f, -0.09f }, { 0.33f, -0.09f }, { 0.35f, -0.06f }, { 0.33f, -0.03f }, { -0.46f, -0.03f }, { -0.46f, -0.09f } }, { { 0.27f, 0.145f }, { -0.3f, 0.145f } }, { { -0.42f, 0.02f }, { -0.42f, 0.12f } } }); return Is;
}

// ---------------------------------------------------------------------------------------------------------------------
// Shapes

namespace OkudaShape
{
	static FColor Of(const FLinearColor& C, float Alpha = 1.f) { return FLinearColor(C.R, C.G, C.B, FMath::Clamp(C.A * Alpha, 0.f, 1.f)).ToFColor(true); }
	static FVector2f Side(const FVector2f& D) { return FVector2f(-D.Y, D.X); }
	/** A box with its corners rounded, clockwise. */
	static void Corners(float X, float Y, float W, float H, float R, float Pixels, TArray<FVector2f, TInlineAllocator<64>>& Out)
	{
		R = FMath::Min(R, FMath::Min(W, H) * 0.5f); if (R * Pixels < 0.6f) { Out.Append({ FVector2f(X, Y), FVector2f(X + W, Y), FVector2f(X + W, Y + H), FVector2f(X, Y + H) }); return; }
		const int32 N = FMath::Clamp(FMath::CeilToInt32(FMath::Sqrt(R * Pixels) * 1.7f), 2, 12); const FVector2f At[4] = { { X + R, Y + R }, { X + W - R, Y + R }, { X + W - R, Y + H - R }, { X + R, Y + H - R } };
		for (int32 k = 0; k < 4; ++k) { for (int32 i = 0; i <= N; ++i) { Out.Add(At[k] + FOkudaInk::Way(-90.f + 90.f * k + 90.f * i / N) * R); } }
	}
}

bool FOkudaInk::FSpot::Has(const FVector2f& P) const
{
	if (!bRing) { return P.X >= Box.Left && P.X < Box.Right && P.Y >= Box.Top && P.Y < Box.Bottom; }
	const FVector2f D = P - At; const float R = D.Size(); if (R < From || R > To) { return false; }
	return B - A >= 360.f || FMath::Fmod(FMath::RadiansToDegrees(FMath::Atan2(D.X, -D.Y)) - A + 720.f, 360.f) <= B - A;
}

const FOkudaInk::FSpot* FOkudaInk::SpotAt(const FVector2f& P) const
{
	const int32 Last = Spots.FindLastByPredicate([&P](const FSpot& S) { return S.Has(P); }); if (Last == INDEX_NONE) { return nullptr; } const FSpot* Best = &Spots[Last]; if (Best->Weight <= 0.f) { return Best; }
	float Least = (Best->At - P).Size(); for (const FSpot& S : Spots) { if (S.Weight > 0.f && S.Has(P)) { Least = FMath::Min(Least, (S.At - P).Size()); } }
	Best = nullptr; for (const FSpot& S : Spots) { if (S.Weight > 0.f && S.Has(P) && (S.At - P).Size() <= Least + 0.4f && (!Best || S.Weight > Best->Weight)) { Best = &S; } }
	return Best;
}

FVector2f FOkudaInk::FSpot::Middle() const { return !bRing ? FVector2f(Box.GetCenter()) : B - A >= 360.f && From <= 0.f ? At : At + Way((A + B) * 0.5f) * (From + To) * 0.5f; }

void FOkudaInk::Fill(TConstArrayView<FVector2f> P, const FLinearColor& C)
{
	const int32 N = P.Num(); if (N < 3 || C.A <= 0.f) { return; }
	float Area = 0.f; for (int32 i = 0; i < N; ++i) { const FVector2f& A = P[i]; const FVector2f& B = P[(i + 1) % N]; Area += A.X * B.Y - B.X * A.Y; }
	const float Soft = (Area > 0.f ? 0.5f : -0.5f) / Pixels; const FColor In = OkudaShape::Of(C), Out = OkudaShape::Of(C, 0.f); const uint32 Base = Points.Num();
	for (int32 i = 0; i < N; ++i)
	{
		const FVector2f A = (P[i] - P[(i + N - 1) % N]).GetSafeNormal(), B = (P[(i + 1) % N] - P[i]).GetSafeNormal(); FVector2f M = OkudaShape::Side(A) + OkudaShape::Side(B); M = M / FMath::Max(M.SizeSquared() * 0.5f, 0.3f);
		Add(P[i] + M * Soft, In); Add(P[i] - M * Soft, Out);
	}
	for (int32 i = 0; i < N; ++i) { const uint32 a = Base + 2 * i, b = Base + 2 * ((i + 1) % N); if (i > 1) { Tri(Base, Base + 2 * (i - 1), a); } Tri(a, a + 1, b + 1); Tri(a, b + 1, b); }
}

void FOkudaInk::Box(float X, float Y, float W, float H, const FLinearColor& C, float Radius)
{
	// Its edges on whole pixels, and never none of it.
	const float X0 = Whole(X, Corner.X), Y0 = Whole(Y, Corner.Y), X1 = FMath::Max(Whole(X + W, Corner.X), X0 + 1.f / Pixels), Y1 = FMath::Max(Whole(Y + H, Corner.Y), Y0 + 1.f / Pixels);
	if (W <= 0.f || H <= 0.f || C.A <= 0.f) { return; }
	if (Radius * Pixels < 0.6f) { const FColor Is = OkudaShape::Of(C); const uint32 B = Add({ X0, Y0 }, Is); Add({ X1, Y0 }, Is); Add({ X1, Y1 }, Is); Add({ X0, Y1 }, Is); Tri(B, B + 1, B + 2); Tri(B, B + 2, B + 3); return; }
	TArray<FVector2f, TInlineAllocator<64>> P; OkudaShape::Corners(X0, Y0, X1 - X0, Y1 - Y0, Radius, Pixels, P); Fill(P, C);
}

void FOkudaInk::Frame(float X, float Y, float W, float H, const FLinearColor& C, float Radius, float Wide)
{
	// (The line's middle on the middle of a pixel, inside the box.)
	const float Half = 0.5f / Pixels, X0 = Whole(X, Corner.X) + Half, Y0 = Whole(Y, Corner.Y) + Half, X1 = Whole(X + W, Corner.X) - Half, Y1 = Whole(Y + H, Corner.Y) - Half;
	TArray<FVector2f, TInlineAllocator<64>> P; OkudaShape::Corners(X0, Y0, X1 - X0, Y1 - Y0, Radius, Pixels, P); Path(P, C, Wide, true);
}

void FOkudaInk::Path(TConstArrayView<FVector2f> In, const FLinearColor& C, float Wide, bool bRing)
{
	TArray<FVector2f, TInlineAllocator<128>> P; for (const FVector2f& V : In) { if (P.Num() == 0 || !P.Last().Equals(V, 0.02f / Pixels)) { P.Add(V); } }
	if (bRing && P.Num() > 2 && P.Last().Equals(P[0], 0.02f / Pixels)) { P.Pop(); }
	const int32 N = P.Num(); if (N < 2 || C.A <= 0.f || Wide <= 0.f) { return; } bRing &= N > 2;
	// As broad as it is, and soft over a pixel; what is thinner than one is fainter instead.
	const float Px = Wide * Pixels, Inner = FMath::Max(Px - 1.f, 0.f) * 0.5f / Pixels, Outer = Inner + 1.f / Pixels; const FColor Full = OkudaShape::Of(C, FMath::Min(Px, 1.f)), None = OkudaShape::Of(C, 0.f);
	auto Across = [&](const FVector2f& At, const FVector2f& M) { const uint32 B = Add(At - M * Outer, None); Add(At - M * Inner, Full); Add(At + M * Inner, Full); Add(At + M * Outer, None); return B; };
	auto Join = [&](uint32 A, uint32 B) { for (uint32 k = 0; k < 3; ++k) { Tri(A + k, A + k + 1, B + k + 1); Tri(A + k, B + k + 1, B + k); } };
	uint32 First = 0, Prev = 0; bool bAny = false;
	for (int32 i = 0; i < N; ++i)
	{
		const bool bIn = bRing || i > 0, bOut = bRing || i < N - 1; const FVector2f A = bIn ? (P[i] - P[(i + N - 1) % N]).GetSafeNormal() : FVector2f::ZeroVector, B = bOut ? (P[(i + 1) % N] - P[i]).GetSafeNormal() : FVector2f::ZeroVector;
		if (bIn && bOut && FVector2f::DotProduct(A, B) < 0.f)
		{
			// Round a sharp corner it is two lines that end there.
			const uint32 End = Across(P[i], OkudaShape::Side(A)); if (bAny) { Join(Prev, End); } else { First = End; } Prev = Across(P[i], OkudaShape::Side(B)); bAny = true; continue;
		}
		FVector2f M = OkudaShape::Side(A) + OkudaShape::Side(B); if (bIn && bOut) { M = M / FMath::Max(M.SizeSquared() * 0.5f, 0.5f); }
		const uint32 At = Across(P[i], M); if (bAny) { Join(Prev, At); } else { First = At; bAny = true; } Prev = At;
	}
	if (bRing) { Join(Prev, First); }
}

void FOkudaInk::Dashed(TConstArrayView<FVector2f> P, float On, float Off, const FLinearColor& C, float Wide, float Moved)
{
	const float Turn = On + Off; float Left = Turn - FMath::Fmod(FMath::Fmod(Moved, Turn) + Turn, Turn); bool bOn = true;   // Left: till the next dash begins, or this ends
	if (Left > Off) { Left -= Off; } else { bOn = false; }
	TArray<FVector2f, TInlineAllocator<32>> Dash; if (bOn && P.Num()) { Dash.Add(P[0]); }
	for (int32 i = 1; i < P.Num(); ++i)
	{
		const float L = (P[i] - P[i - 1]).Size(); float At = 0.f;
		while (L - At > Left) { At += Left; const FVector2f Here = FMath::Lerp(P[i - 1], P[i], At / L); if (bOn) { Dash.Add(Here); Path(Dash, C, Wide); Dash.Reset(); } else { Dash.Add(Here); } bOn = !bOn; Left = bOn ? On : Off; }
		Left -= L - At; if (bOn) { Dash.Add(P[i]); }
	}
	if (bOn) { Path(Dash, C, Wide); }
}

void FOkudaInk::Arc(const FVector2f& At, float R, float A, float B, const FLinearColor& C, float Wide, float Flat)
{
	if (B <= A || R <= 0.f) { return; }
	const float Turn = FMath::Min(B - A, 360.f); const bool bRing = Turn >= 359.99f; const int32 N = FMath::Clamp(FMath::CeilToInt32(FMath::Sqrt(R * Pixels) * 6.5f * Turn / 360.f), 2, 128);
	TArray<FVector2f, TInlineAllocator<130>> P; for (int32 i = 0; i < N + (bRing ? 0 : 1); ++i) { const FVector2f W = Way(A + Turn * i / N); P.Add(At + FVector2f(W.X, W.Y * Flat) * R); }
	Path(P, C, Wide, bRing);
}

void FOkudaInk::Disc(const FVector2f& At, float R, const FLinearColor& C)
{
	const int32 N = FMath::Clamp(FMath::CeilToInt32(FMath::Sqrt(R * Pixels) * 6.5f), 8, 96); TArray<FVector2f, TInlineAllocator<96>> P; for (int32 i = 0; i < N; ++i) { P.Add(At + Way(360.f * i / N) * R); }
	Fill(P, C);
}

void FOkudaInk::Glow(const FVector2f& At, float R, const FLinearColor& In, const FLinearColor& Rim)
{
	// (Falling off as a light does, and not in a straight line: a few rings of it.)
	constexpr int32 Rings = 5; const int32 N = FMath::Clamp(FMath::CeilToInt32(FMath::Sqrt(R * Pixels) * 5.f), 12, 64); const uint32 Mid = Add(At, OkudaShape::Of(In));
	for (int32 r = 1; r <= Rings; ++r) { const float T = (float)r / Rings, K = FMath::Square(1.f - T); const FColor Is = OkudaShape::Of(FMath::Lerp(Rim, In, K)); for (int32 i = 0; i < N; ++i) { Add(At + Way(360.f * i / N) * R * T, Is); } }
	for (int32 r = 0; r < Rings; ++r) { for (int32 i = 0; i < N; ++i) { const uint32 a = Mid + 1 + r * N + i, b = Mid + 1 + r * N + (i + 1) % N; if (r == 0) { Tri(Mid, a, b); } else { Tri(a - N, a, b); Tri(a - N, b, b - N); } } }
}

void FOkudaInk::Fan(const FVector2f& At, float R, float A, float B, const FLinearColor& First, const FLinearColor& Last)
{
	const int32 N = FMath::Clamp(FMath::CeilToInt32(FMath::Abs(B - A) / 4.f), 2, 90); uint32 Was = 0, WasMid = 0;
	for (int32 i = 0; i <= N; ++i) { const float T = (float)i / N; const FColor C = OkudaShape::Of(FMath::Lerp(First, Last, T)); const uint32 Mid = Add(At, C), Rim = Add(At + Way(FMath::Lerp(A, B, T)) * R, C); if (i) { Tri(WasMid, Was, Rim); } Was = Rim; WasMid = Mid; }
}

void FOkudaInk::Dot(const FVector2f& At, float Size, const FLinearColor& C)
{
	const float Px = FMath::Max(FMath::RoundToFloat(Size * Pixels), 1.f), X = (FMath::RoundToFloat(At.X * Pixels + Corner.X - Px * 0.5f) - Corner.X) / Pixels, Y = (FMath::RoundToFloat(At.Y * Pixels + Corner.Y - Px * 0.5f) - Corner.Y) / Pixels, S = Px / Pixels;
	const FColor Is = OkudaShape::Of(C); const uint32 B = Add({ X, Y }, Is); Add({ X + S, Y }, Is); Add({ X + S, Y + S }, Is); Add({ X, Y + S }, Is); Tri(B, B + 1, B + 2); Tri(B, B + 2, B + 3);
}

// ---------------------------------------------------------------------------------------------------------------------
// Words

namespace OkudaType
{
	/** (The plain face is the broadest, and is set smaller for it: a drawing's places are as wide as they are.) */
	static FSlateFontInfo Face(float Size, bool bBold, bool bCaps) { if (bCaps && Lcars::GetTypeface() == ELcarsTypeface::Standard) { Size *= 0.84f; } return bCaps ? Lcars::CapsFont(Size, bBold, 15) : Lcars::Font(Size, bBold); }
	/** Capitals, as they are set. (The narrow ones have a space of a fifth of their height, which is one pixel or none where they are small: they have two there.) */
	static FString Capitals(const FString& Text, float InPixels) { const FString Is = Text.ToUpper(); return InPixels < 7.5f && Lcars::GetTypeface() != ELcarsTypeface::Standard ? Is.Replace(TEXT(" "), TEXT("  ")) : Is; }
	static FSlateFontMeasure* Service() { return FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer() ? &FSlateApplication::Get().GetRenderer()->GetFontMeasureService().Get() : nullptr; }
}

FVector2f FOkudaInk::Measure(const FString& Text, float Size, bool bBold, bool bCaps) const
{
	const FSlateFontMeasure* M = OkudaType::Service(); return M ? FVector2f(M->Measure(Text, OkudaType::Face(Size, bBold, bCaps), Pixels)) / Pixels : FVector2f(Text.Len() * Size * 0.6f, Size * 1.6f);
}

float FOkudaInk::Say(const FString& Text, float X, float Y, float Size, const FLinearColor& C, ESide Side, float Room, bool bBold, bool bCaps)
{
	if (Text.IsEmpty()) { return 0.f; }
	FWord W; W.Text = bCaps ? OkudaType::Capitals(Text, Size * Pixels) : Text; W.Color = C; W.Room = Room; FVector2f Is = Measure(W.Text, Size, bBold, bCaps);
	const float Least = Size * 0.84f; while (Room > 0.f && Is.X > Room && Size > Least) { Size = FMath::Max(Size - 0.25f, Least); Is = Measure(W.Text, Size, bBold, bCaps); }
	if (Room > 0.f && Is.X > Room) { const FString Full = W.Text; W.bCut = true; for (int32 n = Full.Len() - 1; n > 0 && Is.X > Room; --n) { W.Text = Full.Left(n).TrimEnd() + TEXT("\u2026"); Is = Measure(W.Text, Size, bBold, bCaps); } }
	W.Font = OkudaType::Face(Size, bBold, bCaps); W.Size = Is;
	// Its capitals stand about the middle: they are some seven tenths of a face's size over the line that it is written on.
	const FSlateFontMeasure* M = OkudaType::Service(); const float Line = M ? (float)M->GetBaseline(W.Font, Pixels) / Pixels : -Is.Y * 0.22f, Up = W.Font.Size * 96.f / 72.f * (Lcars::GetTypeface() == ELcarsTypeface::Standard || (!bCaps && Lcars::GetTypeface() == ELcarsTypeface::Lcars) ? 0.711f : 0.86f);
	W.At = FVector2f(X - (Side == ESide::Right ? Is.X : Side == ESide::Middle ? Is.X * 0.5f : 0.f), Y - (Is.Y + Line - Up * 0.5f));
	W.Full = bCaps ? Text.ToUpper() : Text; W.Box = FSlateRect(W.At.X, Y - Up * 0.5f, W.At.X + Is.X, Y + Up * 0.5f); Words.Add(W); return Is.X;
}

bool FOkudaInk::Name(const FString& Text, const FVector2f& At, float Off, float Size, const FLinearColor& C, const FSlateRect& Within, bool bMust, const FString& Below, const FLinearColor& BelowColor)
{
	const FVector2f A = Measure(OkudaType::Capitals(Text, Size * Pixels), Size), B = Below.IsEmpty() ? FVector2f::ZeroVector : Measure(Below, Size * 0.9f); const float W = FMath::Max(A.X, B.X), High = Size * 1.35f, H = High * (Below.IsEmpty() ? 1.f : 2.f);
	// To the right of it, to the left, under it, over it, and at its corners: the first that is free; and for a name that has to be there
	// the one with the least under it. (Lying over a scope's rim is worse than not, and better than lying over anything else.)
	const float D = Off * 0.6f; const FVector2f Try[8] = { { At.X + Off, At.Y - High * 0.5f }, { At.X - Off - W, At.Y - High * 0.5f }, { At.X - W * 0.5f, At.Y + Off }, { At.X - W * 0.5f, At.Y - Off - H }, { At.X + D, At.Y - D - H }, { At.X - D - W, At.Y - D - H }, { At.X + D, At.Y + D }, { At.X - D - W, At.Y + D } }; int32 Pick = INDEX_NONE; float Least = TNumericLimits<float>::Max();
	float Clash = 0.f; for (int32 i = 0; i < 8 && Least > 0.f; ++i)
	{
		const FSlateRect R(Try[i].X, Try[i].Y, Try[i].X + W, Try[i].Y + H); if (R.Left < Within.Left || R.Right > Within.Right || R.Top < Within.Top || R.Bottom > Within.Bottom) { continue; }
		float Over = 0.f; for (const FSlateRect& K : Kept) { Over += FMath::Max(FMath::Min(R.Right, K.Right) - FMath::Max(R.Left, K.Left), 0.f) * FMath::Max(FMath::Min(R.Bottom, K.Bottom) - FMath::Max(R.Top, K.Top), 0.f); } const float Lies = Over; if (RimR > 0.f) { const float X = FMath::Max(FMath::Abs(R.Left - RimAt.X), FMath::Abs(R.Right - RimAt.X)), Y = FMath::Max(FMath::Abs(R.Top - RimAt.Y), FMath::Abs(R.Bottom - RimAt.Y)); if (X * X + Y * Y > RimR * RimR) { Over += 0.01f; } }
		if (Over < Least) { Least = Over; Clash = Lies; Pick = i; }
	}
	if (Pick == INDEX_NONE || Clash > 0.f)
	{
		if (!bMust) { return false; }
		// A long one that lies over something in any place has one without its last words, if that is enough: "Kesh'dar..." of the House of Mogh.
		// (Not one whose last word is what tells it from others: "Alpha Centauri II", "Deep Space 12".)
		TArray<FString> Parts; Text.ParseIntoArray(Parts, TEXT(" ")); if (Parts.Num() < 3 || Parts.Last().Len() < 4 || Parts.Last().IsNumeric()) { Parts.Reset(); } while (Parts.Num() > 1)
		{
			Parts.Pop(); if (Parts.Num() > 1 && Parts.Last().Len() < 4) { continue; } if (Name(FString::Join(Parts, TEXT(" ")) + TEXT("\u2026"), At, Off, Size, C, Within, false, Below, BelowColor)) { return true; }
		}
	}
	Pick = FMath::Max(Pick, 0);
	const FVector2f To(FMath::Clamp(Try[Pick].X, Within.Left, FMath::Max(Within.Right - W, Within.Left)), FMath::Clamp(Try[Pick].Y, Within.Top, FMath::Max(Within.Bottom - H, Within.Top))); Kept.Add(FSlateRect(To.X, To.Y, To.X + W, To.Y + H));
	static const ESide Sides[8] = { ESide::Left, ESide::Right, ESide::Middle, ESide::Middle, ESide::Left, ESide::Right, ESide::Left, ESide::Right }; const ESide Side = Sides[Pick]; const float X = Side == ESide::Left ? To.X : Side == ESide::Right ? To.X + W : To.X + W * 0.5f;
	Say(Text, X, To.Y + High * 0.5f, Size, C, Side); if (!Below.IsEmpty()) { Say(Below, X, To.Y + High * 1.5f, Size * 0.9f, BelowColor, Side, 0.f, false, false); }
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// What the displays are made of

namespace OkudaTone
{
	static const FLinearColor Blue = Lcars::Hex(0x2F7FE0), Night = Lcars::Hex(0x050D1C), Dark = Lcars::Hex(0x13233F);
	/** The shields: so far off her skin, and so deep, in her lengths. */
	constexpr float ShellFrom = 0.1f, ShellDeep = 0.105f;
	static FLinearColor At(const FLinearColor& C, float A) { return FLinearColor(C.R, C.G, C.B, C.A * A); }
}

void FOkudaInk::Pane(float X, float Y, float W, float H, float Grid)
{
	using namespace OkudaTone; Box(X, Y, W, H, At(Night, 0.92f), 5.f);
	if (Grid > 0.f) { for (float i = Grid; i < W - 2.f; i += Grid) { Box(X + i, Y + 1.f, 0.5f / Pixels, H - 2.f, At(Blue, 0.16f)); } for (float i = Grid; i < H - 2.f; i += Grid) { Box(X + 1.f, Y + i, W - 2.f, 0.5f / Pixels, At(Blue, 0.16f)); } }
	Frame(X, Y, W, H, At(Blue, 0.75f), 5.f);
}

void FOkudaInk::Blocks(float X, float Y, float W, float H, int32 N, float Share, const FLinearColor& C, bool bUp, const FLinearColor& Dark, float Gap)
{
	// (All of one breadth in whole pixels, and what is over left at the end.)
	const float All = bUp ? H : W; const int32 G = FMath::Max(FMath::RoundToInt32(Gap * Pixels), 1), Px = FMath::Max(FMath::RoundToInt32(All * Pixels), 1); while (N > 1 && (Px + G) / N - G < 1) { --N; } const float Turn = (float)(Px + G) / N;
	const float Lit = FMath::Clamp(Share, 0.f, 1.f) * N; const float X0 = Whole(X, Corner.X), Y1 = Whole(Y + H, Corner.Y), Y0 = Whole(Y, Corner.Y);
	for (int32 i = 0; i < N; ++i)
	{
		const float A = FMath::RoundToFloat(i * Turn) / Pixels, B = (FMath::RoundToFloat((i + 1) * Turn) - G) / Pixels, On = FMath::Clamp(Lit - i, 0.f, 1.f);
		auto Block = [&](float From, float To, const FLinearColor& Is) { if (bUp) { Box(X, Y1 - To, W, To - From, Is); } else { Box(X0 + From, Y0, To - From, H, Is); } };
		// (The last one that is lit is lit as far as it is; something of it whatever is left at all.)
		Block(A, B, Dark); if (On > 0.02f) { Block(A, On > 0.98f ? B : FMath::Max(A + (B - A) * On, A + 1.f / Pixels), C); }
	}
}

void FOkudaInk::Dial(const FVector2f& At, float R, float Share, const FLinearColor& C, const FString& Label, const FString& Figure)
{
	using namespace OkudaTone; const float A = 225.f, Turn = 270.f, Band = FMath::Max(R * 0.2f, 3.f);
	for (int32 i = 0; i <= 30; ++i) { const FVector2f W = Way(A + Turn * i / 30); Line(At + W * (R + 2.f), At + W * (R + (i % 5 ? 4.f : 5.8f)), OkudaTone::At(Blue, 0.9f), 0.8f); }
	Arc(At, R - Band * 0.5f, A, A + Turn, Dark, Band); if (Share > 0.004f) { Arc(At, R - Band * 0.5f, A, A + Turn * FMath::Min(Share, 1.f), C, Band); }
	Arc(At, R - Band - 2.5f, A, A + Turn, OkudaTone::At(Lcars::Sky, 0.5f), 0.8f);
	Say(Figure, At.X, At.Y, FMath::Max(R * 0.42f, 9.f), Lcars::Ink, ESide::Middle, (R - Band - 4.f) * 2.f); Say(Label, At.X, At.Y + R * 0.98f, FMath::Max(R * 0.3f, 7.5f), C, ESide::Middle, R * 2.4f);
}

void FOkudaInk::Scope(const FVector2f& At, float R)
{
	using namespace OkudaTone; Glow(At, R, FLinearColor(0.012f, 0.065f, 0.24f, 0.75f), FLinearColor(0.003f, 0.008f, 0.03f, 0.85f)); Ring(At, R, OkudaTone::At(Lcars::Sky, 0.85f), 1.2f);
	for (int32 a = 0; a < 360; a += 10) { const FVector2f W = Way((float)a); Line(At + W * R, At + W * (R - (a % 30 ? 3.f : 6.f)), OkudaTone::At(Lcars::Sky, 0.75f), 0.8f); }
}

void FOkudaInk::Ship(const FHullDrawing& Hull, const FVector2f& At, float Length, bool bBowUp, const FLinearColor& LineColor, const FLinearColor& Within, float Wide, bool bBars)
{
	const FColor In = OkudaShape::Of(Within); const uint32 Base = Points.Num(); for (const FVector2f& P : Hull.Points) { Add(OnShip(At, Length, bBowUp, P), In); }
	for (int32 i = 0; i + 2 < Hull.Tris.Num(); i += 3) { Tri(Base + Hull.Tris[i], Base + Hull.Tris[i + 1], Base + Hull.Tris[i + 2]); }
	if (bBars && !bBowUp)
	{
		// Her decks: bars across her, between where a level line goes into her and where it comes out.
		const float Step = FMath::Max(FMath::RoundToFloat(2.2f * Pixels), 2.f) / Pixels; const FLinearColor Bar(LineColor.R, LineColor.G, LineColor.B, LineColor.A * 0.2f);
		for (float Y = Whole(At.Y - Hull.Half * Length, Corner.Y); Y < At.Y + Hull.Half * Length; Y += Step)
		{
			const float V = (At.Y - Y - 0.5f / Pixels) / Length; TArray<float, TInlineAllocator<16>> Cut; for (const TArray<FVector2f>& R : Hull.Outline) { for (int32 i = 0, j = R.Num() - 1; i < R.Num(); j = i++) { if ((R[i].Y > V) != (R[j].Y > V)) { Cut.Add((R[j].X - R[i].X) * (V - R[i].Y) / (R[j].Y - R[i].Y) + R[i].X); } } }
			Cut.Sort(); for (int32 i = 0; i + 1 < Cut.Num(); i += 2) { Box(At.X + Cut[i] * Length, Y, (Cut[i + 1] - Cut[i]) * Length, Step * 0.5f, Bar); }
		}
	}
	TArray<FVector2f, TInlineAllocator<256>> P; auto Draw = [&](const TArray<FVector2f>& L, bool bRing, float W, float A) { P.Reset(); for (const FVector2f& V : L) { P.Add(OnShip(At, Length, bBowUp, V)); } Path(P, FLinearColor(LineColor.R, LineColor.G, LineColor.B, LineColor.A * A), W, bRing); };
	// (So small that her lines run together they are fainter, and her outline is what is seen.)
	const float Fine = FMath::Clamp(Length * Pixels / 220.f, 0.35f, 1.f); for (const TArray<FVector2f>& L : Hull.Lines) { Draw(L, false, Wide * 0.8f, 0.85f * Fine); } for (const TArray<FVector2f>& R : Hull.Outline) { Draw(R, true, Wide, 1.f); }
}

void FOkudaInk::Shields(const FHullDrawing& Hull, const FVector2f& At, float Length, const float (&Share)[4], const FLinearColor (&Colors)[4], const FLinearColor& Spent)
{
	// Where the dots are is worked out once for a size of hers.
	struct FDots { const FHullDrawing* Of = nullptr; int32 Key = 0; TArray<FVector3f> At; }; static TArray<FDots> Known;
	const int32 Pitch = FMath::Max(FMath::RoundToInt32(2.1f * Pixels), 3), Px = FMath::Max(FMath::RoundToInt32(Pitch * 0.62f), 1), Long = FMath::Max(FMath::RoundToInt32(Length * Pixels), 8), Key = Long * 64 + Pitch; constexpr float From = OkudaTone::ShellFrom, Deep = OkudaTone::ShellDeep;
	FDots* D = Known.FindByPredicate([&](const FDots& X) { return X.Of == &Hull && X.Key == Key; });
	if (!D)
	{
		// (Not between two parts of her: from the one nacelle to the other, or from the saucer aft to a nacelle, there is no shield of its own.)
		auto Reach = [&](float Where, bool bAlong)
		{
			// (Along a line through her, the first of her and the last.)
			FVector2f Its(1.0e9f, -1.0e9f); for (const TArray<FVector2f>& R : Hull.Outline) { for (int32 i = 0, j = R.Num() - 1; i < R.Num(); j = i++) { const float Ai = bAlong ? R[i].Y : R[i].X, Aj = bAlong ? R[j].Y : R[j].X; if ((Ai > Where) != (Aj > Where)) { const float Bi = bAlong ? R[i].X : R[i].Y, Bj = bAlong ? R[j].X : R[j].Y, Is = Bi + (Bj - Bi) * (Where - Ai) / (Aj - Ai); Its.X = FMath::Min(Its.X, Is); Its.Y = FMath::Max(Its.Y, Is); } } } return Its;
		};
		if (Known.Num() > 23) { Known.RemoveAt(0); } D = &Known.AddDefaulted_GetRef(); D->Of = &Hull; D->Key = Key; const int32 N = FMath::CeilToInt32((0.5f + From + Deep) * Long / Pitch);
		// (X and Y as it is drawn, in pixels; Z how far out it is, 0 to 1.)
		TArray<FVector2f> Across_; for (int32 x = -N; x <= N; ++x) { Across_.Add(Reach((float)(x * Pitch) / Long, true)); }
		for (int32 y = -N; y <= N; ++y) { const FVector2f Row = Reach((float)(-y * Pitch) / Long, false); for (int32 x = -N; x <= N; ++x) { const FVector2f P((float)(-y * Pitch) / Long, (float)(x * Pitch) / Long); if (FMath::Abs(P.Y) > Hull.Half + From + Deep) { continue; } const FVector2f& Col = Across_[x + N]; if ((P.X > Col.X && P.X < Col.Y) || (P.Y > Row.X && P.Y < Row.Y)) { continue; } const float Off = (Hull.Outside(P) - From) / Deep; if (Off > 0.f && Off < 1.f) { D->At.Add(FVector3f((float)(x * Pitch), (float)(y * Pitch), Off)); } } }
	}
	const FVector2f Mid((FMath::RoundToFloat(At.X * Pixels + Corner.X) - Corner.X) / Pixels, (FMath::RoundToFloat(At.Y * Pixels + Corner.Y) - Corner.Y) / Pixels); const float S = Px / Pixels;
	FColor On[4], Off = OkudaShape::Of(Spent); for (int32 f = 0; f < 4; ++f) { On[f] = OkudaShape::Of(Colors[f]); }
	Points.Reserve(Points.Num() + D->At.Num() * 4); Tris.Reserve(Tris.Num() + D->At.Num() * 6);
	for (const FVector3f& P : D->At)
	{
		// (Whose side it is on, as AStarshipPawn::ShieldFacingOfLocal has it.)
		const float Across = P.X, Down = P.Y; const int32 f = FMath::Abs(Down) * Hull.Half >= FMath::Abs(Across) * 0.5f ? (Down < 0.f ? 0 : 1) : Across < 0.f ? 2 : 3;
		const FColor C = P.Z < Share[f] ? On[f] : Off; const float X = Mid.X + P.X / Pixels - S * 0.5f, Y = Mid.Y + P.Y / Pixels - S * 0.5f; const float X0 = Whole(X, Corner.X), Y0 = Whole(Y, Corner.Y);
		const uint32 B = Add({ X0, Y0 }, C); Add({ X0 + S, Y0 }, C); Add({ X0 + S, Y0 + S }, C); Add({ X0, Y0 + S }, C); Tri(B, B + 1, B + 2); Tri(B, B + 2, B + 3);
	}
}

void FOkudaInk::Shell(const FHullDrawing& Hull, float Bearing, float& In, float& Out)
{
	// (From the outside in: a bearing may leave her and meet her again.)
	const FVector2f W = Way(Bearing), D(-W.Y, W.X); In = 0.f; Out = 0.f; for (float R = 0.8f; R > 0.05f; R -= 0.01f) { const float Off = Hull.Outside(D * R); if (Out <= 0.f && Off <= OkudaTone::ShellFrom + OkudaTone::ShellDeep) { Out = R; } if (Off <= OkudaTone::ShellFrom) { In = R; return; } }
}

void FOkudaInk::Head(const FVector2f& At, float Bearing, const FLinearColor& C, float Size)
{
	// (Hollow at the back, so it is two halves.)
	const FVector2f F = Way(Bearing), R = Way(Bearing + 90.f), Tip = At + F * Size, Back = At - F * Size * 0.4f; const FVector2f L[3] = { Tip, Back, At - F * Size * 0.8f - R * Size * 0.8f }, M[3] = { Tip, At - F * Size * 0.8f + R * Size * 0.8f, Back }; Fill(L, C); Fill(M, C);
}

void FOkudaInk::Corners(const FVector2f& At, float R, const FLinearColor& C, float Wide)
{
	const float L = R * 0.5f; for (const FVector2f& S : { FVector2f(-1.f, -1.f), FVector2f(1.f, -1.f), FVector2f(1.f, 1.f), FVector2f(-1.f, 1.f) }) { const FVector2f K = At + S * R, P[3] = { K - FVector2f(0.f, S.Y * L), K, K - FVector2f(S.X * L, 0.f) }; Path(MakeArrayView(P, 2), C, Wide); Path(MakeArrayView(P + 1, 2), C, Wide); }
}

void FOkudaInk::Trace(float X, float Y, float W, float H, TConstArrayView<float> V, const FLinearColor& C, float Wide)
{
	if (V.Num() < 2) { return; }
	TArray<FVector2f, TInlineAllocator<256>> P; for (int32 i = 0; i < V.Num(); ++i) { P.Add(FVector2f(X + W * i / (V.Num() - 1), Y + H * (1.f - FMath::Clamp(V[i], 0.f, 1.f)))); } Path(P, C, Wide);
}

// ---------------------------------------------------------------------------------------------------------------------
// Onto the screen

int32 FOkudaInk::Lay(const FGeometry& G, FSlateWindowElementList& Out, int32 Layer, const FLinearColor& Tint) const
{
	if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer()) { return Layer; }
	if (Tris.Num() > 0)
	{
		const FSlateResourceHandle White = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"))); const FSlateShaderResourceProxy* P = White.GetResourceProxy(); const FVector2f Uv = P ? FVector2f(P->StartUV) + FVector2f(P->SizeUV) * 0.5f : FVector2f(0.5f, 0.5f);
		const FSlateRenderTransform& To = G.GetAccumulatedRenderTransform(); TArray<FSlateVertex> V; V.Reserve(Points.Num()); TArray<SlateIndex> I; I.Reserve(Tris.Num()); const bool bTint = Tint != FLinearColor::White;
		for (const FPoint& Q : Points) { FColor C = Q.Color; if (bTint) { C.A = (uint8)FMath::RoundToInt(C.A * FMath::Clamp(Tint.A, 0.f, 1.f)); } V.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(To, Q.At, Uv, C)); }
		for (const uint32 k : Tris) { I.Add((SlateIndex)k); }
		FSlateDrawElement::MakeCustomVerts(Out, ++Layer, White, V, I, nullptr, 0, 0);
	}
	++Layer; for (const FWord& W : Words) { FSlateDrawElement::MakeText(Out, Layer, G.ToPaintGeometry(W.Size + FVector2f(4.f, 0.f), FSlateLayoutTransform(W.At)), W.Text, W.Font, ESlateDrawEffect::None, W.Color * Tint); }
	return Layer;
}

FReply UOkudaPicture::NativeOnMouseButtonDown(const FGeometry& G, const FPointerEvent& E)
{
	// (Whatever is pressed on it goes no further: behind it is the view, and there it is a trigger.)
	Pointer = FVector2f(G.AbsoluteToLocal(E.GetScreenSpacePosition())); if (E.GetEffectingButton() != EKeys::LeftMouseButton) { return FReply::Handled(); }
	Held = At(Pointer); return Held == INDEX_NONE ? FReply::Handled() : FReply::Handled().CaptureMouse(TakeWidget());
}

FReply UOkudaPicture::NativeOnMouseButtonUp(const FGeometry& G, const FPointerEvent& E)
{
	Pointer = FVector2f(G.AbsoluteToLocal(E.GetScreenSpacePosition())); if (E.GetEffectingButton() != EKeys::LeftMouseButton || Held == INDEX_NONE) { return FReply::Unhandled(); }
	const int32 Was = Held; Held = INDEX_NONE; if (At(Pointer) == Was && OnTouch) { OnTouch(Was); } return FReply::Handled().ReleaseMouseCapture();
}

FReply UOkudaPicture::NativeOnMouseMove(const FGeometry& G, const FPointerEvent& E) { Pointer = FVector2f(G.AbsoluteToLocal(E.GetScreenSpacePosition())); return FReply::Unhandled(); }
void UOkudaPicture::NativeOnMouseLeave(const FPointerEvent& E) { Pointer.Reset(); Super::NativeOnMouseLeave(E); }
void UOkudaPicture::NativeOnMouseCaptureLost(const FCaptureLostEvent& E) { Held = INDEX_NONE; Super::NativeOnMouseCaptureLost(E); }

int32 UOkudaPicture::NativePaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	Layer = Super::NativePaint(Args, G, Cull, Out, Layer, Style, bEnabled);
	// (What the pointer is on is what was there when it was last drawn.)
	const int32 Under = At(Pointer); const FVector2f Place(G.GetAbsolutePosition()); Ink.Begin(G.GetAccumulatedLayoutTransform().GetScale(), FApp::GetCurrentTime(), FVector2f(FMath::Frac(Place.X), FMath::Frac(Place.Y))); Ink.bMoves = Lcars::Lasts(1.f) > 0.f; Ink.Under = Under; Ink.Held = Held;
	if (Drawer) { Drawer(Ink); }
	return Ink.Lay(G, Out, Layer, Style.GetColorAndOpacityTint());
}
