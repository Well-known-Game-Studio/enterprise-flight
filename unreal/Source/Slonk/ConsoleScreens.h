// Slonk - the bridge's consoles, drawn onto their glass: what ConsolePictures.h has for each of them goes into a texture of its own,
// which the console's material shows. Only what can be seen from where the captain is is drawn, the nearest the most often, and never
// more than a few of them in one frame.
#pragma once

#include "CoreMinimal.h"
#include "ConsolePictures.h"
#include "UObject/Object.h"
#include "ConsoleScreens.generated.h"

class FHittestGrid;
class FWidgetRenderer;
class SConsoleGlass;
class SVirtualWindow;
class UTextureRenderTarget2D;

UCLASS()
class SLONK_API UConsoleScreens : public UObject
{
	GENERATED_BODY()

public:
	/** One of the set's screens: the slot of its material, without "Screen_"; what it shows; and where it is on the bridge, and how broad (cm). */
	struct FPlace { const TCHAR* Slot; EConsole What; FVector At; float Broad; FIntPoint Pixels; };
	static TConstArrayView<FPlace> Places();

	/** What the material of a slot is to show; nothing for one that stays as it was painted (the keys), or where nothing can be drawn. */
	UTexture* GlassOf(const FString& Slot);
	/** The consoles of a bridge that stands so are seen from there, in a view that reaches so far to every side (radians). Every frame. */
	void Tick(AStarshipPawn& Us, const FTransform& Bridge, const FVector& Eye, const FVector& Look, double Half);
	/** Where the bridge stood when the eye was last put in its place. The camera comes after the ship in a frame: what it has while the ship
	 *  ticks is where it was at the end of the frame before, and at a few kilometres a second the bridge is a hundred metres on by then. */
	FTransform Stood(const FTransform& Now, uint64 Frame);
	/** Those to be drawn in this frame, for an eye that is where the frame before left it. */
	void Choose(const FTransform& Bridge, uint64 Frame, const FVector& Eye, const FVector& Look, double Half, TConstArrayView<double> Since, TArray<TPair<int32, double>>& Out) { Due(Stood(Bridge, Frame), Eye, Look, Half, Since, Out); }
	/** How far a view reaches from its middle into a corner: its angle, as the camera has it, and how broad the window is for its height. */
	static double HalfOf(double FovDegrees, double Aspect);
	/** Which of them are due, seen so, and how overdue each is (1: just now); the most overdue first. */
	static void Due(const FTransform& Bridge, const FVector& Eye, const FVector& Look, double Half, TConstArrayView<double> Since, TArray<TPair<int32, double>>& Out);

	/** So many of them in a frame, at most. */
	static constexpr int32 AtOnce = 2;
	int32 TimesDrawn() const { return Drawn; }
	double MillisecondsEach() const { return Drawn ? Spent * 1000.0 / Drawn : 0.0; }
	/** Dev: every one of them as it is now, as pictures in a folder. */
	int32 Save(AStarshipPawn& Us, const FString& Folder);

	virtual void BeginDestroy() override;

private:
	struct FGlass { TSharedPtr<SConsoleGlass> Its; TSharedPtr<SVirtualWindow> Window; TSharedPtr<FHittestGrid> Grid; FCornerPlaces Rows; double At = -1.0e9; };
	void DrawOne(AStarshipPawn& Us, int32 Which);
	/** One for each of Places(); made when it is first asked for. */
	UPROPERTY(Transient) TArray<TObjectPtr<UTextureRenderTarget2D>> Targets;
	TArray<FGlass> Glass;
	FWidgetRenderer* Renderer = nullptr;
	int32 Drawn = 0;
	double Spent = 0.0;
	FTransform Last;
	uint64 LastFrame = 0;
};
