// Slonk - the bridge's consoles, drawn onto their glass.
#include "ConsoleScreens.h"
#include "StarshipHUD.h"
#include "LcarsTheme.h"
#include "StarshipPawn.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Framework/Application/SlateApplication.h"
#include "GenerateMips.h"
#include "HAL/IConsoleManager.h"
#include "ImageUtils.h"
#include "Input/HittestGrid.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RenderingThread.h"
#include "Slate/WidgetRenderer.h"
#include "Styling/CoreStyle.h"
#include "TextureResource.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SVirtualWindow.h"

static TAutoConsoleVariable<bool> CVarLiveConsoles(TEXT("slonk.Bridge.LiveConsoles"), true, TEXT("The bridge's consoles show what the ship has to say (0: they stay as they were last drawn; from the start, as they are painted)."));

/** What is at a place of the sheet, on one of its parts as that was drawn. */
static int32 SpotOn(const FConsoleSheet::FPart& P, const FOkudaInk& Drawn, const FVector2f& On)
{
	const FVector2f At = (On - P.At) / P.Scale; if (!P.Cells || (P.Room > 0.f && At.X > P.Room)) { return INDEX_NONE; }
	const FOkudaInk::FSpot* S = Drawn.SpotAt(At); return S && P.Cells->IsValidIndex(S->Which) ? S->Which : INDEX_NONE;
}

/** A console's sheet, as something that can be drawn into a window that is not on the screen. */
class SConsoleGlass : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SConsoleGlass) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&) {}

	FConsoleSheet Sheet;
	/** Where the pointer is on it, in its units. */
	TOptional<FVector2f> Pointer;
	/** It is one that can be clicked. */
	bool bTouch = false;
	/** The pointer was on something there that a click does something with. */
	mutable bool bOnSomething = false;

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(Sheet.Size); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override
	{
		FSlateDrawElement::MakeBox(Out, ++Layer, G.ToPaintGeometry(), FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")), ESlateDrawEffect::None, FLinearColor::Black);
		const float To = (float)G.GetLocalSize().X / FMath::Max(Sheet.Size.X, 1.f); Inks.SetNum(Sheet.Parts.Num()); bOnSomething = false;
		for (int32 i = 0; i < Sheet.Parts.Num(); ++i)
		{
			const FConsoleSheet::FPart& P = Sheet.Parts[i]; const FGeometry Its = G.MakeChild(Sheet.Size / P.Scale, FSlateLayoutTransform(To * P.Scale, P.At * To)); const FVector2f Place(Its.GetAbsolutePosition());
			// (What the pointer is on is found on the drawing as it was the last time, and lights up on this one.)
			FOkudaInk& Ink = Inks[i]; const int32 Under = Pointer ? SpotOn(P, Ink, *Pointer) : INDEX_NONE; bOnSomething |= Under != INDEX_NONE && !(*P.Cells)[Under].bDull; Ink.Begin(Its.GetAccumulatedLayoutTransform().GetScale(), FApp::GetCurrentTime(), FVector2f(FMath::Frac(Place.X), FMath::Frac(Place.Y))); Ink.bMoves = Lcars::Lasts(1.f) > 0.f; Ink.Under = Under; Ink.bOnGlass = bTouch; P.Draw(Ink);
			if (P.Room > 0.f) { Out.PushClip(FSlateClippingZone(Its.MakeChild(FVector2f(P.Room, Sheet.Size.Y / P.Scale), FSlateLayoutTransform()).ToPaintGeometry())); } Layer = Ink.Lay(Its, Out, Layer); if (P.Room > 0.f) { Out.PopClip(); }
		}
		return Layer;
	}

private:
	/** (Kept for the room that they have.) */
	mutable TArray<FOkudaInk> Inks;
};

TConstArrayView<UConsoleScreens::FPlace> UConsoleScreens::Places()
{
	// (Where the middle of each is on the modelled bridge, SM_BridgeVI.)
	static const FIntPoint Square(960, 960), Broad(1800, 960), Small(960, 480);
	static const FPlace All[] = {
		{ TEXT("B16Weapons40display"), EConsole::Weapons, FVector(407.0, 342.0, 212.0), 125.f, Square }, { TEXT("B16Tactical54display"), EConsole::Tactical, FVector(313.0, 430.0, 212.0), 118.f, Square },
		{ TEXT("B16Science68display"), EConsole::Science, FVector(202.0, 491.0, 212.0), 125.f, Square }, { TEXT("B16Engineering82display"), EConsole::Engineering, FVector(82.0, 525.0, 212.0), 103.f, Square },
		{ TEXT("B16EnvironmentalMinus40display"), EConsole::Environment, FVector(407.0, -342.0, 212.0), 125.f, Square }, { TEXT("B16NavigationMinus54display"), EConsole::Navigation, FVector(313.0, -430.0, 212.0), 118.f, Square },
		{ TEXT("B16ScienceMinus68display"), EConsole::Sensors, FVector(202.0, -491.0, 212.0), 125.f, Square }, { TEXT("B16CommunicationsMinus82display"), EConsole::Comms, FVector(82.0, -525.0, 212.0), 103.f, Square },
		{ TEXT("B16Science126display"), EConsole::ScienceAft, FVector(-322.0, 418.0, 207.0), 214.f, Broad }, { TEXT("B16CommunicationsMinus126display"), EConsole::Operations, FVector(-322.0, -418.0, 207.0), 214.f, Broad },
		{ TEXT("Tactical"), EConsole::TacticalAft, FVector(-479.0, 212.0, 208.0), 233.f, Broad }, { TEXT("B16MasterSituation180display"), EConsole::Situation, FVector(-528.0, 0.0, 212.0), 207.f, Broad }, { TEXT("B16Engineering205display"), EConsole::EngineeringAft, FVector(-479.0, -212.0, 208.0), 233.f, Broad },
		{ TEXT("Schematic"), EConsole::Plot, FVector(-2.0, 0.0, 96.0), 43.f, FIntPoint(960, 938) }, { TEXT("Helm"), EConsole::Helm, FVector(94.0, -46.0, 125.0), 44.f, Small }, { TEXT("Navigation"), EConsole::Course, FVector(94.0, 46.0, 125.0), 44.f, Small },
		// (No screens of the set's: they stand in the opening that the view ahead is seen through.)
		{ TEXT("ViewerPort"), EConsole::ViewerPort, FVector(461.5, -89.25, 205.25), 178.5f, FIntPoint(1204, 927) }, { TEXT("ViewerStarboard"), EConsole::ViewerStarboard, FVector(461.5, 89.25, 205.25), 178.5f, FIntPoint(1204, 927) },
	};
	return All;
}

bool UConsoleScreens::FaceOf(int32 Which, FVector& Corner, FVector& Across, FVector& Down)
{
	const TConstArrayView<FPlace> All = Places(); if (!All.IsValidIndex(Which)) { return false; } const FPlace& P = All[Which];
	switch (P.What)
	{
	// (The captain's lies back, its head away from the chair.)
	case EConsole::Plot: Corner = FVector(17.6, -21.5, 104.4); Across = FVector(0.0, 43.0, 0.0); Down = FVector(-38.4, 0.0, -17.0); return true;
	case EConsole::ViewerPort: case EConsole::ViewerStarboard: Across = FVector(0.0, P.Broad, 0.0); Down = FVector(0.0, 0.0, -136.5); Corner = P.At - (Across + Down) * 0.5; return true;
	default: return false;
	}
}

bool UConsoleScreens::IsUp(const AStarshipPawn& Us, int32 Which)
{
	const TConstArrayView<FPlace> All = Places(); if (!All.IsValidIndex(Which)) { return false; } const EConsole Is = All[Which].What; return Is == EConsole::ViewerPort ? Us.Displays.Viewer[0].IsSet() : Is == EConsole::ViewerStarboard ? Us.Displays.Viewer[1].IsSet() : true;
}

int32 UConsoleScreens::Met(const AStarshipPawn& Us, const FVector& Eye, const FVector& Way, FVector2f& OutAt, bool bAll)
{
	int32 Best = INDEX_NONE; double First = TNumericLimits<double>::Max();
	for (int32 i = 0; i < Places().Num(); ++i)
	{
		FVector Corner, Across, Down; if (!(bAll || IsUp(Us, i)) || !FaceOf(i, Corner, Across, Down)) { continue; }
		// (From behind there is nothing on it.)
		const FVector Out = FVector::CrossProduct(Across, Down); const double Into = FVector::DotProduct(Way, Out); if (Into >= 0.0) { continue; }
		const double Far = FVector::DotProduct(Corner - Eye, Out) / Into; if (Far <= 0.0 || Far >= First) { continue; }
		const FVector On = Eye + Way * Far - Corner; const double U = FVector::DotProduct(On, Across) / Across.SizeSquared(), V = FVector::DotProduct(On, Down) / Down.SizeSquared();
		if (U >= 0.0 && U <= 1.0 && V >= 0.0 && V <= 1.0) { First = Far; Best = i; OutAt = FVector2f((float)U, (float)V); }
	}
	return Best;
}

void UConsoleScreens::LookTo(const AStarshipPawn& Us, EBridgeLean To, FVector& Eye, FRotator& OutWay, float& OutFov)
{
	// (The main viewer with nothing on it is looked at as a whole.)
	FBox All(ForceInit); int32 N = 0;
	for (int32 i = 0; i < Places().Num(); ++i)
	{
		FVector Corner, Across, Down; const bool bMine = Places()[i].What == EConsole::Plot; if (bMine != (To == EBridgeLean::Mine) || (!IsUp(Us, i) && Us.Displays.IsViewerUp()) || !FaceOf(i, Corner, Across, Down)) { continue; }
		++N; for (const FVector& C : { Corner, Corner + Across, Corner + Down, Corner + Across + Down }) { All += C; }
	}
	if (N == 0) { return; }
	// (The captain's own lies back between the two at the helm, and is seen flat from the chair: they come forward and look down on it.)
	if (To == EBridgeLean::Mine) { Eye = All.GetCenter() + FVector(-78.0, 0.0, 104.0); }
	const FVector Way = All.GetCenter() - Eye; OutWay = Way.Rotation();
	// So much of the view's breadth is the display's: one alone is nearly square, and the view is not.
	const double Share = N > 1 ? 0.84 : To == EBridgeLean::Mine ? 0.5 : 0.64;
	// (A camera's angle is that of a view of 16 to 9, and a narrower window shows less to the sides: there it is as much wider as all of it needs to be seen.)
	const AStarshipHUD* Hud = Us.PlayerHUD(); const double Narrow = Hud ? FMath::Max(1.0, 16.0 / 9.0 / FMath::Max(Hud->ViewShape(), 0.1) * Share / 0.94) : 1.0;
	OutFov = (float)FMath::RadiansToDegrees(2.0 * FMath::Atan(All.GetSize().Y * 0.5 * Narrow / (FMath::Max(Way.Size(), 1.0) * Share)));
}

TOptional<FCornerCell> UConsoleScreens::TouchAt(AStarshipPawn& Us, int32 Which, const FVector2f& At)
{
	if (!Places().IsValidIndex(Which)) { return {}; } Targets.SetNum(Places().Num()); Glass.SetNum(Places().Num());
	FConsoleSheet Sheet; SlonkConsole::Compose(Us, Places()[Which].What, Glass[Which].Rows, Sheet); const FVector2f On = At * Sheet.Size; const float To = Places()[Which].Pixels.X / FMath::Max(Sheet.Size.X, 1.f);
	// (What was drawn last is over the others.)
	for (int32 i = Sheet.Parts.Num() - 1; i >= 0; --i) { const FConsoleSheet::FPart& P = Sheet.Parts[i]; if (!P.Cells) { continue; } FOkudaInk Pen(To * P.Scale, FApp::GetCurrentTime()); P.Draw(Pen); if (const int32 k = SpotOn(P, Pen, On); k != INDEX_NONE) { return (*P.Cells)[k]; } }
	return {};
}

bool UConsoleScreens::AreLive() { return CVarLiveConsoles.GetValueOnGameThread(); }

bool UConsoleScreens::IsOnSomething() const
{
	return Glass.IsValidIndex(Pointed) && Glass[Pointed].Its && Glass[Pointed].Its->bOnSomething;
}

UTexture* UConsoleScreens::GlassOf(const FString& Slot)
{
	const int32 i = Places().IndexOfByPredicate([&](const FPlace& P) { return Slot == P.Slot; }); if (i == INDEX_NONE || !CVarLiveConsoles.GetValueOnGameThread() || !FApp::CanEverRender() || !FSlateApplication::IsInitialized()) { return nullptr; }
	Targets.SetNum(Places().Num()); Glass.SetNum(Places().Num());
	if (!Targets[i])
	{
		// (From the chair a console is a sixth as large as it is drawn: without its smaller copies every line on it would flicker.)
		const FIntPoint Size = Places()[i].Pixels; UTextureRenderTarget2D* T = NewObject<UTextureRenderTarget2D>(this); T->ClearColor = FLinearColor::Black; T->Filter = TF_Trilinear; T->SRGB = true; T->TargetGamma = 1.f; T->bAutoGenerateMips = true; T->MipsSamplerFilter = TF_Bilinear; T->AddressX = T->AddressY = TA_Clamp;
		T->InitCustomFormat(Size.X, Size.Y, PF_B8G8R8A8, false); T->UpdateResourceImmediate(true); Targets[i] = T;
	}
	return Targets[i];
}

void UConsoleScreens::Due(const FTransform& Bridge, const FVector& Eye, const FVector& Look, double Half, TConstArrayView<double> Since, TArray<TPair<int32, double>>& Out)
{
	Out.Reset(); const TConstArrayView<FPlace> All = Places();
	for (int32 i = 0; i < All.Num() && i < Since.Num(); ++i)
	{
		const FVector To = Bridge.TransformPosition(All[i].At) - Eye; const double Far = FMath::Max(To.Size(), 1.0), Broad = All[i].Broad / Far;
		// (Out of the view to the side: a near console reaches into it from without.)
		if (FMath::Acos(FMath::Clamp(FVector::DotProduct(To / Far, Look), -1.0, 1.0)) > Half + 0.1 + FMath::Min(Broad * 0.5, 0.7)) { continue; }
		// (One that is not there is given as less than no time ago, and is never late.)
		const double Every = FMath::Clamp(0.03 / Broad, 1.0 / 30.0, 1.0 / 5.0), Late = Since[i] / Every; if (Late >= 1.0) { Out.Add({ i, Late }); }
	}
	Out.Sort([](const TPair<int32, double>& A, const TPair<int32, double>& B) { return A.Value > B.Value; });
}

FTransform UConsoleScreens::Stood(const FTransform& Now, uint64 Frame)
{
	const FTransform Then = Frame == LastFrame + 1 ? Last : Now; Last = Now; LastFrame = Frame; return Then;
}

double UConsoleScreens::HalfOf(double FovDegrees, double Aspect)
{
	// (The angle is across a window of 16 to 9. A broader one shows more at the sides. A narrower one may show more above and below, as the engine is set.)
	const double T = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(FovDegrees, 5.0, 170.0) * 0.5)), Is = FMath::Clamp(Aspect, 0.3, 6.0), V = T / FMath::Min(Is, 16.0 / 9.0), H = FMath::Max(T, V * Is); return FMath::Atan(FMath::Sqrt(H * H + V * V));
}

/** What the captain has on one of them: with something else on it, it is another picture. */
static int32 OnIt(const AStarshipPawn& Us, int32 Which)
{
	const EConsole Is = UConsoleScreens::Places()[Which].What; const FBridgeDisplays& D = Us.Displays; const TOptional<EBridgePanel>* Half = Is == EConsole::ViewerPort ? &D.Viewer[0] : Is == EConsole::ViewerStarboard ? &D.Viewer[1] : nullptr;
	return Is == EConsole::Plot ? (int32)D.Mine * 2 + (D.IsViewerUp() ? 1 : 0) : Half && Half->IsSet() ? (int32)Half->GetValue() : INDEX_NONE;
}

/** The captain leans to it, to read it. */
static bool IsNear(const AStarshipPawn& Us, int32 Which) { const EConsole Is = UConsoleScreens::Places()[Which].What; return Us.Leans() == EBridgeLean::Mine ? Is == EConsole::Plot : Us.Leans() == EBridgeLean::Viewer && (Is == EConsole::ViewerPort || Is == EConsole::ViewerStarboard); }

void UConsoleScreens::Tick(AStarshipPawn& Us, const FTransform& Bridge, const FVector& Eye, const FVector& Look, double Half)
{
	if (!CVarLiveConsoles.GetValueOnGameThread() || Glass.Num() != Places().Num()) { return; }
	// (Nobody has pointed at one since: whoever did is out of the chair.)
	if (GFrameCounter > PointedFrame + 2) { Pointed = INDEX_NONE; }
	// (By the time that what they show goes by: a film is made slower than it runs.)
	const double Now = FApp::GetCurrentTime(); TArray<double, TInlineAllocator<32>> Since;
	// Something else put on one is there at once; and under the pointer, or leaned to, it goes with the hand.
	for (int32 i = 0; i < Glass.Num(); ++i) { const double Is = Now - Glass[i].At; Since.Add(!IsUp(Us, i) ? -1.0 : OnIt(Us, i) != Glass[i].Had ? 1.0e6 : i == Pointed || IsNear(Us, i) ? Is * 8.0 : Is); }
	TArray<TPair<int32, double>> Late; Choose(Bridge, GFrameCounter, Eye, Look, Half, Since, Late); int32 Did = 0; for (const TPair<int32, double>& L : Late) { if (Did == AtOnce) { break; } if (Targets[L.Key]) { DrawOne(Us, L.Key); ++Did; } }
}

void UConsoleScreens::DrawOne(AStarshipPawn& Us, int32 i)
{
	const double From = FPlatformTime::Seconds(); FGlass& G = Glass[i]; const FPlace& P = Places()[i]; const FVector2D Size(P.Pixels);
	if (!G.Its) { G.Its = SNew(SConsoleGlass); G.Window = SNew(SVirtualWindow).Size(Size); G.Window->SetContent(G.Its.ToSharedRef()); G.Window->Resize(Size); G.Grid = MakeShared<FHittestGrid>(); }
	if (!Renderer) { Renderer = new FWidgetRenderer(false, true); }
	SlonkConsole::Compose(Us, P.What, G.Rows, G.Its->Sheet); G.Had = OnIt(Us, i); G.Its->Pointer = i == Pointed ? TOptional<FVector2f>(PointedAt * G.Its->Sheet.Size) : TOptional<FVector2f>();
	{ FVector A, B, C; G.Its->bTouch = FaceOf(i, A, B, C); }
	Renderer->DrawWindow(Targets[i], *G.Grid, G.Window.ToSharedRef(), 1.f, Size, 0.f); G.Its->Sheet.Parts.Reset();
	if (FTextureRenderTargetResource* R = Targets[i]->GameThread_GetRenderTargetResource())
	{
		ENQUEUE_RENDER_COMMAND(SlonkConsoleMips)([R](FRHICommandListImmediate& RHI)
		{
			FTextureRHIRef Its = R->GetRenderTargetTexture(); if (!Its || Its->GetDesc().NumMips < 2) { return; }
			FRDGBuilder Graph(RHI); FRDGTextureRef T = RegisterExternalTexture(Graph, Its, TEXT("SlonkConsole")); FGenerateMips::Execute(Graph, GMaxRHIFeatureLevel, T, FGenerateMipsParams(), EGenerateMipsPass::Raster); Graph.Execute();
		});
	}
	G.At = FApp::GetCurrentTime(); ++Drawn; Spent += FPlatformTime::Seconds() - From;
}

int32 UConsoleScreens::Save(AStarshipPawn& Us, const FString& Folder)
{
	int32 N = 0; for (int32 i = 0; i < Places().Num(); ++i)
	{
		if (!IsUp(Us, i)) { continue; } if (!GlassOf(Places()[i].Slot) && !(Targets.IsValidIndex(i) && Targets[i])) { continue; } DrawOne(Us, i); FlushRenderingCommands(); TArray<FColor> Pixels; FTextureRenderTargetResource* R = Targets[i]->GameThread_GetRenderTargetResource(); FReadSurfaceDataFlags How(RCM_UNorm); How.SetLinearToGamma(false); if (!R || !R->ReadPixels(Pixels, How)) { continue; }
		for (FColor& C : Pixels) { C.A = 255; } TArray64<uint8> File; const FIntPoint S = Places()[i].Pixels; FImageUtils::PNGCompressImageArray(S.X, S.Y, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), File); N += FFileHelper::SaveArrayToFile(File, *(Folder / FString::Printf(TEXT("%02d_%s.png"), i, Places()[i].Slot))) ? 1 : 0;
	}
	return N;
}

void UConsoleScreens::BeginDestroy()
{
	if (Renderer) { BeginCleanup(Renderer); Renderer = nullptr; } Glass.Empty(); Super::BeginDestroy();
}
