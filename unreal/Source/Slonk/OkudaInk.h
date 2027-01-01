// Slonk - what the ship's displays are drawn with: lines, arcs, blocks, dials, scopes, traces and the ship herself, as one mesh
// with soft edges and the words over it. The corner display is drawn with it (CornerPictures.cpp), and any screen can be. A
// drawing is made anew every frame from what the ship has to say, and knows where on it can be clicked.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Fonts/SlateFontInfo.h"
#include "OkudaInk.generated.h"

/** A ship seen from above or from the side: her outline, the lines on her, and how far a place is from her skin. In ship lengths,
 *  from the middle of her: along her, the bow at +0.5; and across, to starboard from above, up from the side. */
struct SLONK_API FHullDrawing
{
	TArray<TArray<FVector2f>> Outline, Lines;
	/** The outline filled. */
	TArray<FVector2f> Points;
	TArray<int32> Tris;
	/** Half her breadth, or her height. */
	float Half = 0.f;
	/** How far from her middle the figures of her four shields stand, clear of the shields. */
	float Rim[4] = { 0.f, 0.f, 0.f, 0.f };

	FHullDrawing() {}
	FHullDrawing(const TArray<TArray<FVector2f>>& InOutline, const TArray<TArray<FVector2f>>& InLines);
	bool Has(const FVector2f& P) const;
	/** How far outside her it is; 0 within. */
	float Outside(const FVector2f& P) const;

	/** The Enterprise (ShipViews.inl, traced from her own model). */
	static const FHullDrawing& Plan();
	static const FHullDrawing& Profile();
	/** The shuttle: a boat with a pod along each side. */
	static const FHullDrawing& ShuttlePlan();
	static const FHullDrawing& ShuttleProfile();
};

class SLONK_API FOkudaInk
{
public:
	enum class ESide : uint8 { Left, Middle, Right };
	struct FPoint { FVector2f At; FColor Color; };
	struct FWord { FString Text; FVector2f At, Size; FSlateFontInfo Font; FLinearColor Color; float Room = 0.f; bool bCut = false; /** All of what it was to say; and the room that its capitals take. */ FString Full; FSlateRect Box; };
	/** A place that can be clicked: a box, or a part of a ring. Which: the drawing's own number for what is there. */
	struct FSpot
	{
		int32 Which = INDEX_NONE; bool bRing = false; FSlateRect Box; FVector2f At = FVector2f::ZeroVector; float From = 0.f, To = 0.f, A = 0.f, B = 360.f, Weight = 0.f;
		bool Has(const FVector2f& P) const;
		/** A place in the middle of it. */
		FVector2f Middle() const;
	};

	/** Pixels to a unit, the time, and where the drawing's corner is on the screen: straight edges fall on whole pixels. */
	explicit FOkudaInk(float InPixels = 1.f, double InNow = 0.0, const FVector2f& InCorner = FVector2f::ZeroVector) : Pixels(FMath::Max(InPixels, 0.05f)), Now(InNow), Corner(InCorner) {}
	/** Anew, with the room that it had. */
	void Begin(float InPixels, double InNow, const FVector2f& InCorner)
	{
		Pixels = FMath::Max(InPixels, 0.05f); Now = InNow; Corner = InCorner; bMoves = true; bOnGlass = false; Under = Held = INDEX_NONE; Points.Reset(); Tris.Reset(); Words.Reset(); Spots.Reset(); Kept.Reset(); RimR = 0.f;
	}

	float Pixels = 1.f;
	/** Drawn on a screen in the world, whose dark is darker than the display's own: what can be clicked there, and what is under the pointer, has to be told from it all the same. */
	bool bOnGlass = false;
	/** Seconds, for what moves. */
	double Now = 0.0;
	/** Whether anything moves that need not (the settings' motion). */
	bool bMoves = true;
	/** What the pointer is on (FSpot::Which). */
	int32 Under = INDEX_NONE;
	/** And what it has a button down on. */
	int32 Held = INDEX_NONE;

	TArray<FPoint> Points;
	TArray<uint32> Tris;
	TArray<FWord> Words;
	TArray<FSpot> Spots;

	// ---- Shapes. Angles are bearings: degrees from the top, clockwise.

	static FVector2f Way(float Bearing) { float S, C; FMath::SinCos(&S, &C, FMath::DegreesToRadians(Bearing)); return FVector2f(S, -C); }
	void Box(float X, float Y, float W, float H, const FLinearColor& C, float Radius = 0.f);
	void Frame(float X, float Y, float W, float H, const FLinearColor& C, float Radius = 0.f, float Wide = 1.f);
	void Line(const FVector2f& A, const FVector2f& B, const FLinearColor& C, float Wide = 1.f) { const FVector2f P[2] = { A, B }; Path(P, C, Wide); }
	void Path(TConstArrayView<FVector2f> P, const FLinearColor& C, float Wide = 1.f, bool bRing = false);
	void Dashed(TConstArrayView<FVector2f> P, float On, float Off, const FLinearColor& C, float Wide = 1.f, float Moved = 0.f);
	void Arc(const FVector2f& At, float R, float A, float B, const FLinearColor& C, float Wide = 1.f, float Flat = 1.f);
	void Ring(const FVector2f& At, float R, const FLinearColor& C, float Wide = 1.f, float Flat = 1.f) { Arc(At, R, 0.f, 360.f, C, Wide, Flat); }
	void Disc(const FVector2f& At, float R, const FLinearColor& C);
	/** A disc from one colour in the middle to another at its rim. */
	void Glow(const FVector2f& At, float R, const FLinearColor& In, const FLinearColor& Rim);
	void Glow(const FVector2f& At, float R, const FLinearColor& C) { Glow(At, R, C, FLinearColor(C.R, C.G, C.B, 0.f)); }
	/** A sector, from one colour at its first edge to another at its last. */
	void Fan(const FVector2f& At, float R, float A, float B, const FLinearColor& First, const FLinearColor& Last);
	/** A small square on whole pixels. */
	void Dot(const FVector2f& At, float Size, const FLinearColor& C);

	// ---- Words. Y is the middle of the capitals.

	/** In no more than so much room (0: as much as it likes): set smaller, and then cut. How broad it is. */
	float Say(const FString& Text, float X, float Y, float Size, const FLinearColor& C, ESide Side = ESide::Left, float Room = 0.f, bool bBold = true, bool bCaps = true);
	/** At this screen's scale: letters stand on whole pixels, so that a word is as much as a tenth broader or narrower on another. */
	FVector2f Measure(const FString& Text, float Size, bool bBold = true, bool bCaps = true) const;

	// ---- What the displays are made of

	/** A dark pane with a grid in it. */
	void Pane(float X, float Y, float W, float H, float Grid = 24.f);
	/** So many blocks in a row (or, up, in a column), and a share of them lit. */
	void Blocks(float X, float Y, float W, float H, int32 N, float Share, const FLinearColor& C, bool bUp = false, const FLinearColor& Dark = FLinearColor(0.0065f, 0.0137f, 0.0497f), float Gap = 1.4f);
	/** A dial: an arc that fills, its figure in the middle and its name at the foot. */
	void Dial(const FVector2f& At, float R, float Share, const FLinearColor& C, const FString& Name, const FString& Figure);
	/** The scope's ground: a disc, its rim with its ticks. */
	void Scope(const FVector2f& At, float R);
	/** The ship, so long, with her bow up (or to the right). */
	void Ship(const FHullDrawing& Hull, const FVector2f& At, float Length, bool bBowUp, const FLinearColor& LineColor, const FLinearColor& Fill, float Wide = 1.f, bool bBars = false);
	/** Where on such a drawing a place on the ship is (in ship lengths). */
	static FVector2f OnShip(const FVector2f& At, float Length, bool bBowUp, const FVector2f& P) { return bBowUp ? At + FVector2f(P.Y, -P.X) * Length : At + FVector2f(P.X, -P.Y) * Length; }
	/** Her shields round her, in dots, from above with her bow up: each side (fore, aft, port, starboard) as far out as it is whole. */
	void Shields(const FHullDrawing& Hull, const FVector2f& At, float Length, const float (&Share)[4], const FLinearColor (&Colors)[4], const FLinearColor& Spent);
	/** The bearings that a side of her takes up: she is long, and it is fore or aft only what is clearly ahead of her beam or behind it. */
	static void SideOf(const FHullDrawing& Hull, int32 Facing, float& A, float& B) { const float Bow = FMath::RadiansToDegrees(FMath::Atan2(Hull.Half, 0.5f)); if (Facing < 2) { A = (Facing ? 180.f : 0.f) - Bow; B = A + 2.f * Bow; } else { A = (Facing == 2 ? 180.f : 0.f) + Bow; B = A + 180.f - 2.f * Bow; } }
	/** From the middle of her, so far out her shields begin and end (in her lengths) along a bearing. */
	static void Shell(const FHullDrawing& Hull, float Bearing, float& In, float& Out);
	/** An arrowhead, pointing a way (a bearing); and the four corners round something that is locked. */
	void Head(const FVector2f& At, float Bearing, const FLinearColor& C, float Size = 5.f);
	void Corners(const FVector2f& At, float R, const FLinearColor& C, float Wide = 1.3f);
	/** A curve across a box: its values from 0 at the foot to 1 at the top. */
	void Trace(float X, float Y, float W, float H, TConstArrayView<float> Values, const FLinearColor& C, float Wide = 1.f);
	/** A name beside a mark, where there is room for it among those that are there; false when there is none (and it is not said). */
	bool Name(const FString& Text, const FVector2f& At, float Off, float Size, const FLinearColor& C, const FSlateRect& Within, bool bMust = false, const FString& Under_ = FString(), const FLinearColor& UnderColor = FLinearColor::White);
	/** Nothing is to be written over this. */
	void Keep(const FSlateRect& R) { Kept.Add(R); }
	/** Names keep within a scope's rim if they can; no more of that with 0. */
	void KeepIn(const FVector2f& At, float R) { RimAt = At; RimR = R; }

	// ---- What can be clicked. The last drawn is over the others.

	void Touch(int32 Which, float X, float Y, float W, float H) { FSpot& S = Spots.AddDefaulted_GetRef(); S.Which = Which; S.Box = FSlateRect(X, Y, X + W, Y + H); }
	void Touch(int32 Which, const FVector2f& At, float From, float To, float A = 0.f, float B = 360.f) { FSpot& S = Spots.AddDefaulted_GetRef(); S.Which = Which; S.bRing = true; S.At = At; S.From = From; S.To = To; S.A = A; S.B = B; }
	/** As the round one, where many lie close together and none is over another: of these it is the nearest that is met, and of those in one place the weightiest. */
	void TouchNear(int32 Which, const FVector2f& At, float To, float Weight) { Touch(Which, At, 0.f, To); Spots.Last().Weight = FMath::Max(Weight, 0.01f); }
	/** What is there: what was drawn last is over the rest. */
	const FSpot* SpotAt(const FVector2f& P) const;

	/** All of it into a window's list of things to draw. */
	int32 Lay(const FGeometry& G, FSlateWindowElementList& Out, int32 Layer, const FLinearColor& Tint = FLinearColor::White) const;

private:
	FVector2f Corner = FVector2f::ZeroVector;
	TArray<FSlateRect> Kept;
	FVector2f RimAt = FVector2f::ZeroVector; float RimR = 0.f;
	uint32 Add(const FVector2f& At, const FColor& C) { Points.Add({ At, C }); return Points.Num() - 1; }
	void Tri(uint32 A, uint32 B, uint32 C) { Tris.Add(A); Tris.Add(B); Tris.Add(C); }
	/** A shape that is nowhere hollow, filled; its edge softened over a pixel. */
	void Fill(TConstArrayView<FVector2f> P, const FLinearColor& C);
	float Whole(float V, float From) const { return (FMath::RoundToFloat(V * Pixels + From) - From) / Pixels; }
};

/** A drawing in the interface: whatever it is given to draw, every frame, in units that are its own geometry's. */
UCLASS()
class SLONK_API UOkudaPicture : public UUserWidget
{
	GENERATED_BODY()

public:
	void Draw(TFunction<void(FOkudaInk&)> With) { Drawer = MoveTemp(With); }
	/** What is done with a click: the number of what was clicked (down on it and up on it). A part of a drawing that moves is the same
	 *  part wherever it is by then. */
	TFunction<void(int32)> OnTouch;
	/** A button is down on some part of it. */
	bool IsHeld() const { return Held != INDEX_NONE; }
	void Forget() { Held = INDEX_NONE; Pointer.Reset(); }
	/** As it was last drawn. */
	const FOkudaInk& Last() const { return Ink; }
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;

protected:
	virtual FReply NativeOnMouseButtonDown(const FGeometry& G, const FPointerEvent& E) override;
	virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& G, const FPointerEvent& E) override { return NativeOnMouseButtonDown(G, E); }
	virtual FReply NativeOnMouseButtonUp(const FGeometry& G, const FPointerEvent& E) override;
	virtual FReply NativeOnMouseMove(const FGeometry& G, const FPointerEvent& E) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& E) override;
	virtual void NativeOnMouseCaptureLost(const FCaptureLostEvent& E) override;

private:
	int32 At(const TOptional<FVector2f>& P) const { const FOkudaInk::FSpot* S = P ? Ink.SpotAt(*P) : nullptr; return S ? S->Which : INDEX_NONE; }
	TFunction<void(FOkudaInk&)> Drawer;
	TOptional<FVector2f> Pointer;
	int32 Held = INDEX_NONE;
	mutable FOkudaInk Ink;
};
