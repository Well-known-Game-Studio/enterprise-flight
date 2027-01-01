// Slonk - the flight display.

#include "FlightDisplay.h"
#include "SlonkUIRoot.h"
#include "StarshipHUD.h"
#include "StarshipPlayerController.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/SizeBoxSlot.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Misc/App.h"

// (In a namespace of its own, and taken in function by function: the build puts several files into one, where names as
// plain as these would be everybody's.)
namespace FlightFace
{
	// The column's measures: the coloured blocks, the well beside them, and within it what a line is, and how it stands.
	static constexpr float EdgeX = 28.f, EdgeY = 24.f, Seam = 5.f;
	static constexpr float RailW = 78.f, BodyW = 356.f, LabelW = 86.f, BarsW = 118.f, PadX = 12.f;
	static constexpr float RailR = 62.f, BodyR = 232.f, LabelR = 72.f;
	static constexpr float MessageW_ = UFlightDisplay::SaidTo - EdgeX, MessageRoom = 170.f;
	static constexpr int32 Cells = 40, RecentLines = 6;
	static const FLinearColor Glass = FLinearColor(Lcars::Panel.R, Lcars::Panel.G, Lcars::Panel.B, 0.62f);

	static void Say(UTextBlock* T, const FString& Text) { if (T && !T->GetText().ToString().Equals(Text, ESearchCase::CaseSensitive)) { T->SetText(FText::FromString(Text)); } }
	static void SetInk(UTextBlock* T, const FLinearColor& C) { if (T && !T->GetColorAndOpacity().GetSpecifiedColor().Equals(C, 0.002f)) { T->SetColorAndOpacity(FSlateColor(C)); } }
	static void Seen(UWidget* W, bool bSee) { const ESlateVisibility V = bSee ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed; if (W && W->GetVisibility() != V) { W->SetVisibility(V); } }
}

USizeBox* UFlightDisplay::Sized(UWidget* In, float W, float H)
{
	USizeBox* B = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	if (W > 0.f) { B->SetWidthOverride(W); }
	if (H > 0.f) { B->SetHeightOverride(H); }
	if (In) { B->AddChild(In); }
	return B;
}

UWidget* UFlightDisplay::Backed(UWidget* Head, float From)
{
	using namespace FlightFace;
	UOverlay* Both = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
	if (UOverlaySlot* S = Both->AddChildToOverlay(Lcars::MakeBlock(WidgetTree, Glass, FVector4(0.f, 9.f, 9.f, 0.f)))) { S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); S->SetPadding(FMargin(From, 0.f, 0.f, 0.f)); }
	if (UOverlaySlot* S = Both->AddChildToOverlay(Head)) { S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); }
	return Both;
}

USizeBox* UFlightDisplay::Corner(UBorder* Block, float W, float H, float Radius, bool bFoot)
{
	USizeBox* B = Sized(Block, W, H);
	const float On = FMath::Max(2.f * Radius - H, 0.f);
	if (USizeBoxSlot* S = Cast<USizeBoxSlot>(Block->Slot)) { S->SetPadding(FMargin(0.f, bFoot ? -On : 0.f, 0.f, bFoot ? 0.f : -On)); }
	B->SetClipping(EWidgetClipping::ClipToBounds);
	return B;
}

UTextBlock* UFlightDisplay::Words(const FString& Text, float Size_, const FLinearColor& Color, bool bBold, bool bUpper)
{
	// (Figures keep their own capitals, km and AU, in the labels' face.)
	UTextBlock* T = Lcars::MakeText(WidgetTree, FString(), Size_, Color, bBold, bUpper);
	T->SetText(FText::FromString(Text));
	return T;
}


bool UFlightDisplay::Initialize()
{
	using namespace FlightFace;
	const bool bFirst = Super::Initialize();
	if (!bFirst || !WidgetTree || WidgetTree->RootWidget || HasAnyFlags(RF_ClassDefaultObject)) { return bFirst; }
	using namespace Lcars;
	SetVisibility(ESlateVisibility::HitTestInvisible);
	Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
	WidgetTree->RootWidget = Root;

	auto Place = [&](UCanvasPanel* On, UWidget* W, const FVector2D& Anchor, const FVector2D& Pos, const FVector2D& Align)
	{
		if (UCanvasPanelSlot* S = On->AddChildToCanvas(W)) { S->SetAnchors(FAnchors(Anchor.X, Anchor.Y)); S->SetAlignment(Align); S->SetPosition(Pos); S->SetAutoSize(true); }
	};
	auto Fill = [&](UCanvasPanel* On, UWidget* W) { if (UCanvasPanelSlot* S = On->AddChildToCanvas(W)) { S->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f)); S->SetOffsets(FMargin(0.f)); } };
	auto Piece = [&](const FLinearColor& C, const FVector4& Radii) { UBorder* B = MakeBlock(WidgetTree, C, Radii); Trim.Add(B); TrimColors.Add(C); return B; };
	auto Across = [&](UHorizontalBox* In, UWidget* W, float Before, bool bFill, EVerticalAlignment V)
	{
		if (UHorizontalBoxSlot* S = In->AddChildToHorizontalBox(W)) { S->SetPadding(FMargin(Before, 0.f, 0.f, 0.f)); S->SetSize(FSlateChildSize(bFill ? ESlateSizeRule::Fill : ESlateSizeRule::Automatic)); S->SetVerticalAlignment(V); }
	};
	UCanvasPanel* Face = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
	FlightPart = Face; Fill(Root, Face);

	// The ship's column: her name in the head, an elbow over the blocks.
	LeftBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	{
		UHorizontalBox* Head = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		Across(Head, Corner(Piece(Tan, FVector4(30.f, 0.f, 0.f, 0.f)), RailW, 38.f, 30.f, false), 0.f, false, VAlign_Fill);
		TitleText = Words(FString(), 19.f, Orange, true, true); RegistryText = Words(FString(), 13.f, Dim, false, true);
		Across(Head, TitleText, 12.f, false, VAlign_Center); Across(Head, RegistryText, 10.f, false, VAlign_Center);
		Across(Head, Sized(Piece(Lavender, FVector4(0.f, 0.f, 0.f, 0.f)), 0.f, 18.f), 12.f, true, VAlign_Center);
		Across(Head, Sized(Piece(Periwinkle, FVector4(0.f, 9.f, 9.f, 0.f)), 22.f, 18.f), Seam, false, VAlign_Center);
		LeftBox->AddChildToVerticalBox(Sized(Backed(Head, RailW + Seam), RailW + Seam + BodyW, 38.f));
		LeftBlocks = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		LeftBox->AddChildToVerticalBox(LeftBlocks);
		MoreText = Words(FString(), 11.5f, Dim, false, false);
		if (UVerticalBoxSlot* S = LeftBox->AddChildToVerticalBox(MoreText)) { S->SetPadding(FMargin(RailW + Seam + PadX, 4.f, 0.f, 0.f)); }
	}
	Place(Face, LeftBox, FVector2D(0.0, 0.0), FVector2D(EdgeX, EdgeY), FVector2D(0.0, 0.0));

	// The view and the clock, the other way about.
	RightBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	RightBlocks = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	RightBox->AddChildToVerticalBox(RightBlocks);
	HintsText = Words(FString(), 11.5f, Dim, false, false); HintsText->SetWrapTextAt(BodyR - 2.f * PadX);
	{
		UBorder* Under = MakeBlock(WidgetTree, Glass, FVector4(8.f, 0.f, 0.f, 8.f)); Under->SetPadding(FMargin(PadX, 6.f)); Under->AddChild(HintsText);
		HintsPart = Sized(Under, BodyR, 0.f);
		if (UVerticalBoxSlot* S = RightBox->AddChildToVerticalBox(HintsPart)) { S->SetPadding(FMargin(0.f, Seam, 0.f, 0.f)); }
	}
	Place(Face, RightBox, FVector2D(1.0, 0.0), FVector2D(-EdgeX, EdgeY), FVector2D(1.0, 0.0));

	// At the head of the view the course; under the reticle the warp drive's charge.
	{
		UBorder* Under = MakeBlock(WidgetTree, Glass, AllRound(15.f)); Under->SetPadding(FMargin(20.f, 4.f, 20.f, 5.f));
		CourseText = Words(FString(), 15.5f, Lcars::Ink, false, true); CourseText->SetJustification(ETextJustify::Center); Under->AddChild(CourseText); CoursePart = Under;
		Place(Face, Under, FVector2D(0.5, 0.0), FVector2D(0.0, EdgeY), FVector2D(0.5, 0.0));
		UOverlay* Bar = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
		if (UOverlaySlot* S = Bar->AddChildToOverlay(MakeBlock(WidgetTree, Rule, AllRound(5.f)))) { S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); }
		ChargeFill = Sized(MakeBlock(WidgetTree, Orange, AllRound(5.f)), 1.f, 10.f);
		if (UOverlaySlot* S = Bar->AddChildToOverlay(ChargeFill)) { S->SetHorizontalAlignment(HAlign_Left); S->SetVerticalAlignment(VAlign_Fill); }
		ChargePart = Sized(Bar, 260.f, 10.f);
		Place(Face, ChargePart, FVector2D(0.5, 0.5), FVector2D(0.0, 48.0), FVector2D(0.5, 0.0));
	}

	// The map's head; the HUD draws the map under it.
	{
		UHorizontalBox* Head = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		HeadTrim = Trim.Num(); Across(Head, Corner(Piece(Tan, FVector4(18.f, 0.f, 0.f, 0.f)), 40.f, MapHead - Seam, 18.f, false), 0.f, false, VAlign_Fill);
		MapTitle = Words(TEXT("SYSTEM MAP"), 13.f, Peach, true, true); Across(Head, MapTitle, 9.f, false, VAlign_Center);
		Across(Head, Sized(Piece(Lavender, FVector4(0.f, 0.f, 0.f, 0.f)), 0.f, 12.f), 9.f, true, VAlign_Center);
		MapText = Words(FString(), 12.5f, Dim, false, true); Across(Head, MapText, 9.f, false, VAlign_Center);
		MapCap = Corner(Piece(Periwinkle, FVector4(0.f, 18.f, 0.f, 0.f)), 40.f, MapHead - Seam, 18.f, false); Across(Head, MapCap, 9.f, false, VAlign_Fill);
		MapPart = Sized(Backed(Head, 40.f + Seam), MapW, MapHead - Seam);
		Place(Face, MapPart, FVector2D(1.0, 1.0), FVector2D(-MapEdge, -(MapEdge + MapH + Seam)), FVector2D(1.0, 1.0));
	}

	// What is said: the last at the foot, those before it going up.
	MessageBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	MessageHold = Sized(nullptr, MessageW_, 0.f); MessageHold->SetMaxDesiredHeight(MessageRoom); MessageHold->SetClipping(EWidgetClipping::ClipToBounds);
	MessageHold->AddChild(MessageBox); if (USizeBoxSlot* S = Cast<USizeBoxSlot>(MessageBox->Slot)) { S->SetVerticalAlignment(VAlign_Bottom); S->SetHorizontalAlignment(HAlign_Fill); }
	Place(Root, MessageHold, FVector2D(0.0, 1.0), FVector2D(EdgeX, -EdgeX), FVector2D(0.0, 1.0));   // (apart from the figures: it is there with those put away)

	// The loading screen: a frame of its own over everything.
	{
		UBorder* Night = MakeBlock(WidgetTree, FLinearColor(Panel.R, Panel.G, Panel.B, 1.f), NoRadii);
		LoadingPart = Night; Fill(Root, Night);
		UVerticalBox* Frame = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		const float SideW = 170.f;
		UHorizontalBox* Top = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		Across(Top, Corner(MakeBlock(WidgetTree, Tan, FVector4(48.f, 0.f, 0.f, 0.f)), SideW, 48.f, 48.f, false), 0.f, false, VAlign_Fill);
		Across(Top, MakeText(WidgetTree, TEXT("U.S.S. Enterprise"), 31.f, Orange, true, true), 18.f, false, VAlign_Center);
		Across(Top, MakeBlock(WidgetTree, Lavender, NoRadii), 18.f, true, VAlign_Fill);
		UBorder* Number = MakeBlock(WidgetTree, Periwinkle, NoRadii); Number->SetPadding(FMargin(16.f, 0.f, 16.f, 3.f)); Number->SetVerticalAlignment(VAlign_Bottom); Number->AddChild(MakeText(WidgetTree, TEXT("NCC-1701-A"), 14.f, Black, true, true));
		Across(Top, Number, Gap, false, VAlign_Fill);
		Across(Top, Sized(MakeBlock(WidgetTree, Orange, FVector4(0.f, 24.f, 24.f, 0.f)), 60.f, 0.f), Gap, false, VAlign_Fill);
		Frame->AddChildToVerticalBox(Sized(Top, 0.f, 48.f));

		UHorizontalBox* Mid = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		UVerticalBox* Side = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		const FLinearColor SideColors[] = { Peach, Lilac, Sky, Gold };
		for (int32 i = 0; i < 4; ++i)
		{
			if (UVerticalBoxSlot* S = Side->AddChildToVerticalBox(MakeBlock(WidgetTree, SideColors[i], NoRadii))) { FSlateChildSize F(ESlateSizeRule::Fill); F.Value = i == 1 ? 2.2f : 1.f; S->SetSize(F); S->SetPadding(FMargin(0.f, i ? Gap : 0.f, 0.f, 0.f)); }
		}
		Across(Mid, Sized(Side, SideW, 0.f), 0.f, false, VAlign_Fill);
		UVerticalBox* Body = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		auto Down = [&](UWidget* W, float Before) { if (UVerticalBoxSlot* S = Body->AddChildToVerticalBox(W)) { S->SetPadding(FMargin(0.f, Before, 0.f, 0.f)); } };
		Down(MakeText(WidgetTree, TEXT("Starfleet sector database"), 21.f, Peach, false, true), 10.f);
		Down(MakeText(WidgetTree, TEXT("Making the worlds, the ships and the charts of this sector ready."), 15.5f, Lcars::Ink, false, false), 6.f);
		UHorizontalBox* Gauge = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		for (int32 i = 0; i < Cells; ++i)
		{
			UBorder* C = MakeBlock(WidgetTree, Well, i == 0 ? FVector4(11.f, 0.f, 0.f, 11.f) : i == Cells - 1 ? FVector4(0.f, 11.f, 11.f, 0.f) : NoRadii);
			LoadingCells.Add(C); Across(Row, C, i ? 3.f : 0.f, true, VAlign_Fill);
		}
		Across(Gauge, Sized(Row, 0.f, 24.f), 0.f, true, VAlign_Center);
		LoadingShare = MakeText(WidgetTree, TEXT("0%"), 25.f, Peach, true, true); LoadingShare->SetJustification(ETextJustify::Right);
		Across(Gauge, Sized(LoadingShare, 96.f, 0.f), 0.f, false, VAlign_Center);
		Down(Gauge, 30.f);
		UHorizontalBox* Now = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		LoadingNow = MakeText(WidgetTree, FString(), 17.f, Sky, false, true); Cut(LoadingNow); LoadingCount = MakeText(WidgetTree, FString(), 14.f, Dim, false, true);
		Across(Now, LoadingNow, 0.f, true, VAlign_Center); Across(Now, LoadingCount, 12.f, false, VAlign_Center);
		Down(Now, 22.f);
		for (int32 i = 0; i < RecentLines; ++i)
		{
			UTextBlock* T = MakeText(WidgetTree, FString(), 13.5f, Dim, false, false); T->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis); T->SetRenderOpacity(1.f - 0.14f * i);
			LoadingRecent.Add(T); Down(T, i ? 3.f : 8.f);
		}
		Across(Mid, Body, 40.f, true, VAlign_Center);
		if (UVerticalBoxSlot* S = Frame->AddChildToVerticalBox(Sized(Mid, 0.f, 380.f))) { S->SetPadding(FMargin(0.f, Gap, 0.f, Gap)); }
		UHorizontalBox* Foot = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		Across(Foot, Corner(MakeBlock(WidgetTree, Tan, FVector4(0.f, 0.f, 0.f, 48.f)), SideW, 30.f, 48.f, true), 0.f, false, VAlign_Fill);
		Across(Foot, MakeBlock(WidgetTree, Lilac, NoRadii), Gap, true, VAlign_Fill);
		Across(Foot, Sized(MakeBlock(WidgetTree, Salmon, NoRadii), 170.f, 0.f), Gap, false, VAlign_Fill);
		Across(Foot, Sized(MakeBlock(WidgetTree, Tan, FVector4(0.f, 15.f, 15.f, 0.f)), 48.f, 0.f), Gap, false, VAlign_Fill);
		Frame->AddChildToVerticalBox(Sized(Foot, 0.f, 30.f));
		USizeBox* Held = Sized(Frame, 0.f, 0.f); Held->SetMaxDesiredWidth(1180.f); Held->SetMinDesiredWidth(1180.f);
		Night->SetHorizontalAlignment(HAlign_Center); Night->SetVerticalAlignment(VAlign_Center); Night->AddChild(Held);
		Seen(LoadingPart, false);
	}
	Seen(CoursePart, false); Seen(ChargePart, false); Seen(MapPart, false); Seen(MoreText, false);
	return bFirst;
}

FString UFlightDisplay::ShapeOf(const TArray<FFlightBlock>& Side)
{
	FString S;
	for (const FFlightBlock& B : Side)
	{
		S += TEXT("|") + B.Name;
		for (const FFlightLine& L : B.Lines) { S += FString::Printf(TEXT(",%s:%d:%d:%d"), *L.Label, L.Rank, L.Bars.Num(), L.Note.IsEmpty() ? 0 : 1); }
	}
	return S;
}

void UFlightDisplay::Build(UVerticalBox* Into, const TArray<FFlightBlock>& From, TArray<FBlockW>& Out, bool bMirror)
{
	using namespace FlightFace;
	using namespace Lcars;
	Into->ClearChildren(); Out.Reset();
	// (The standard face is half as wide again as the narrow ones these widths are made for.)
	const bool bWide = Lcars::GetTypeface() == ELcarsTypeface::Standard;
	const float NameType = bWide ? 9.5f : 12.f, ValueType = bWide ? 13.f : 15.f;
	const float Rail = bMirror ? RailR : RailW, Body = bMirror ? BodyR : BodyW, Label = bMirror ? LabelR : LabelW;
	for (int32 b = 0; b < From.Num(); ++b)
	{
		const FFlightBlock& F = From[b];
		if (F.Lines.Num() == 0) { continue; }
		FBlockW& W = Out.AddDefaulted_GetRef();
		W.Color = F.Color;
		const bool bLast = b == From.Num() - 1, bTop = b == 0;
		// The coloured block, its name at the foot of it as on the frame's own.
		W.Rail = MakeBlock(WidgetTree, F.Color, bMirror ? FVector4(0.f, bTop ? 26.f : 0.f, bLast ? 26.f : 0.f, 0.f) : FVector4(0.f, 0.f, 0.f, bLast ? 26.f : 0.f));
		W.Rail->SetPadding(FMargin(8.f, 2.f, 8.f, 4.f)); W.Rail->SetHorizontalAlignment(bMirror ? HAlign_Left : HAlign_Right); W.Rail->SetVerticalAlignment(VAlign_Bottom);
		W.Name = Words(F.Name.ToUpper(), 13.f, Black, true, true); W.Rail->AddChild(W.Name);
		UVerticalBox* Lines = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		for (const FFlightLine& L : F.Lines)
		{
			FLineW& N = W.Lines.AddDefaulted_GetRef();
			N.Rank = L.Rank; N.bNote = !L.Note.IsEmpty();
			UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
			N.Label = Words(L.Label.ToUpper(), NameType, Dim, false, true); N.LabelW = Label;
			if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Sized(N.Label, Label, 0.f))) { S->SetPadding(FMargin(0.f, 3.f, 0.f, 0.f)); }
			UVerticalBox* Said = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
			const float Room = Body - 2.f * PadX - Label;
			N.Value = Words(L.Value, ValueType, L.Color, false, true); N.Value->SetWrapTextAt(L.Bars.Num() ? Room - BarsW - 8.f : Room);
			Said->AddChildToVerticalBox(N.Value);
			if (N.bNote) { N.Note = Words(L.Note, 11.5f, Dim, false, false); N.Note->SetWrapTextAt(Room); Said->AddChildToVerticalBox(N.Note); }
			if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Said)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); }
			UWidget* Whole = Row;
			if (L.Bars.Num())
			{
				// (Beside the value, on the first line of it, whatever the note under it takes.)
				UOverlay* Both = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
				if (UOverlaySlot* S = Both->AddChildToOverlay(Row)) { S->SetHorizontalAlignment(HAlign_Fill); }
				N.BarBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
				const int32 Count = L.Bars.Num(); N.BarW = (BarsW - 5.f * (Count - 1)) / Count;
				for (int32 i = 0; i < Count; ++i)
				{
					UOverlay* Bar = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
					if (UOverlaySlot* S = Bar->AddChildToOverlay(MakeBlock(WidgetTree, FLinearColor(Rule.R, Rule.G, Rule.B, 0.9f), NoRadii))) { S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); }
					UBorder* In = MakeBlock(WidgetTree, L.BarColor, NoRadii); USizeBox* Fill = Sized(In, 0.f, 9.f); Fill->SetWidthOverride(FMath::Max(N.BarW * FMath::Clamp(L.Bars[i], 0.f, 1.f), 0.01f));
					if (UOverlaySlot* S = Bar->AddChildToOverlay(Fill)) { S->SetHorizontalAlignment(HAlign_Left); S->SetVerticalAlignment(VAlign_Fill); }
					N.Fills.Add(Fill); N.FillInk.Add(In); N.Want.Add(L.Bars[i]); N.Is.Add(L.Bars[i]);
					if (UHorizontalBoxSlot* S = N.BarBox->AddChildToHorizontalBox(Sized(Bar, N.BarW, 9.f))) { S->SetPadding(FMargin(i ? 5.f : 0.f, 0.f, 0.f, 0.f)); }
				}
				if (UOverlaySlot* S = Both->AddChildToOverlay(N.BarBox)) { S->SetHorizontalAlignment(HAlign_Right); S->SetVerticalAlignment(VAlign_Top); S->SetPadding(FMargin(0.f, 9.f, 0.f, 0.f)); }
				Whole = Both;
			}
			N.Whole = Whole;
			Lines->AddChildToVerticalBox(Whole);
		}
		UBorder* Under = MakeBlock(WidgetTree, Glass, bMirror ? FVector4(8.f, 0.f, 0.f, 8.f) : FVector4(0.f, 8.f, 8.f, 0.f));
		Under->SetPadding(FMargin(PadX, 3.f, PadX, 5.f)); Under->AddChild(Lines);
		UHorizontalBox* Side = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		USizeBox* Held = Sized(W.Rail, Rail, 0.f); if (bLast || (bMirror && bTop)) { Held->SetMinDesiredHeight(54.f); }   // (room for the round of its corner)
		UWidget* Pair[2] = { Held, Sized(Under, Body, 0.f) };
		if (bMirror) { Swap(Pair[0], Pair[1]); }
		for (int32 i = 0; i < 2; ++i) { if (UHorizontalBoxSlot* S = Side->AddChildToHorizontalBox(Pair[i])) { S->SetVerticalAlignment(VAlign_Fill); S->SetPadding(FMargin(i ? Seam : 0.f, 0.f, 0.f, 0.f)); } }
		W.Whole = Side;
		if (UVerticalBoxSlot* S = Into->AddChildToVerticalBox(Side)) { S->SetPadding(FMargin(0.f, bMirror && bTop ? 0.f : Seam, 0.f, 0.f)); }
	}
}

void UFlightDisplay::Dress(const TArray<FFlightBlock>& From, TArray<FBlockW>& Out)
{
	using namespace FlightFace;
	int32 At = 0;
	for (const FFlightBlock& F : From)
	{
		if (F.Lines.Num() == 0) { continue; }
		if (!Out.IsValidIndex(At)) { return; }
		FBlockW& W = Out[At++];
		W.Color = F.Color;
		for (int32 i = 0; i < F.Lines.Num() && i < W.Lines.Num(); ++i)
		{
			const FFlightLine& L = F.Lines[i]; FLineW& N = W.Lines[i];
			Say(N.Value, L.Value); SetInk(N.Value, L.Color);
			if (N.bNote) { Say(N.Note, L.Note); }
			for (int32 k = 0; k < L.Bars.Num() && k < N.Want.Num(); ++k)
			{
				N.Want[k] = FMath::Clamp(L.Bars[k], 0.f, 1.f);
				if (!N.FillInk[k]->GetBrushColor().Equals(L.BarColor, 0.002f)) { N.FillInk[k]->SetBrushColor(L.BarColor); }
			}
		}
	}
}

void UFlightDisplay::Show(const FFlightReadout& Now)
{
	using namespace FlightFace;
	Alert = Now.Alert;
	Say(TitleText, Now.Title.ToUpper()); Say(RegistryText, Now.Registry.ToUpper()); Seen(RegistryText, !Now.Registry.IsEmpty());
	// Built again only when there are other lines than there were, each side for itself. (This is called from the paint, when
	// the frame has been measured already: what is new is measured here, or it would not be drawn till the next. The left
	// is measured in Fit.)
	if (const FString Its = ShapeOf(Now.Left); Its != LeftShape) { LeftShape = Its; Build(LeftBlocks, Now.Left, LeftW, false); ++Built; }
	Dress(Now.Left, LeftW);
	const FString Its = ShapeOf(Now.Right); const bool bNewRight = Its != RightShape;
	if (bNewRight) { RightShape = Its; Build(RightBlocks, Now.Right, RightW, true); ++Built; }
	Dress(Now.Right, RightW);
	if (bNewRight) { RightBox->ForceLayoutPrepass(); }
	Say(HintsText, Now.Hints); Seen(HintsPart, !Now.Hints.IsEmpty());
	// (Between the two columns, on two lines if need be: the pill stands in the middle, and the wider of them is the left.)
	CourseText->SetWrapTextAt(FMath::Max((float)Size.X - 2.f * (EdgeX + FMath::Max(RailW + Seam + BodyW, RailR + Seam + BodyR) + 12.f) - 40.f, 200.f));
	Say(CourseText, Now.Course); SetInk(CourseText, Now.CourseColor); Seen(CoursePart, !Now.Course.IsEmpty());
	Seen(ChargePart, Now.Charge >= 0.f); if (Now.Charge >= 0.f) { ChargeFill->SetWidthOverride(FMath::Max(260.f * FMath::Clamp(Now.Charge, 0.f, 1.f), 0.01f)); }
	Seen(MapPart, Now.bMap); Say(MapTitle, Now.MapName.ToUpper()); Say(MapText, Now.MapNote);
	// (In the colour of the tab that is up.)
	for (int32 k = 0; k < 3; ++k) { TrimColors[HeadTrim + k] = Now.MapColor; }
	// (With tabs beside it the head goes on over them, and its end is as broad as they are.)
	bMapTabs = Now.bTabs; MapPart->SetWidthOverride(MapW + MapIn(bMapTabs)); MapCap->SetWidthOverride(bMapTabs ? TabsW : 40.f);
	Fit();
}

int32 UFlightDisplay::LinesShown() const
{
	int32 N = 0;
	for (const FBlockW& B : LeftW) { for (const FLineW& L : B.Lines) { N += L.Whole && L.Whole->GetVisibility() != ESlateVisibility::Collapsed ? 1 : 0; } }
	return N;
}

const UWidget* UFlightDisplay::LeftPart() const { return LeftBox; }
const UWidget* UFlightDisplay::RightPart() const { return RightBox; }
const UWidget* UFlightDisplay::MessagePart() const { return MessageHold; }

int32 UFlightDisplay::MessagesShown() const
{
	int32 N = 0; for (const FMessageW& W : MessageW) { N += W.Whole->GetVisibility() != ESlateVisibility::Collapsed ? 1 : 0; }
	return N;
}

const UTextBlock* UFlightDisplay::LastMessage() const { return MessageW.Num() ? MessageW.Last().Words.Get() : nullptr; }

void UFlightDisplay::EachLabel(TFunctionRef<void(const UTextBlock&, float)> Do) const
{
	using namespace FlightFace;
	for (const TArray<FBlockW>* Side : { &LeftW, &RightW }) { for (const FBlockW& B : *Side) { for (const FLineW& L : B.Lines) { Do(*L.Label, L.LabelW); } } }
}

const UTextBlock* UFlightDisplay::ValueOf(const FString& Label) const
{
	for (const FBlockW& B : LeftW) { for (const FLineW& L : B.Lines) { if (L.Whole->GetVisibility() != ESlateVisibility::Collapsed && L.Label->GetText().ToString().Equals(Label, ESearchCase::IgnoreCase)) { return L.Value; } } }
	return nullptr;
}

void UFlightDisplay::Fit()
{
	using namespace FlightFace;
	// The column has the height of the window, less room for what is said under it. What does not go in is left out by
	// its rank: first the notes, then the lines that matter least, and only then the last of the rest.
	const float Room = FMath::Max((float)Size.Y - EdgeY - EdgeX - MessageRoom, 200.f);
	auto Take = [&](int32 Cut, int32 Most)
	{
		int32 Shown = 0; Hidden = 0;
		for (FBlockW& B : LeftW)
		{
			bool bAny = false;
			for (FLineW& L : B.Lines)
			{
				const bool bSee = L.Rank <= (Cut <= 1 ? 9 : Cut == 2 ? 2 : Cut == 3 ? 1 : 0) && Shown < Most;
				Seen(L.Whole, bSee); if (L.Note) { Seen(L.Note, Cut == 0 || (Cut < 3 && L.Rank == 0)); }
				if (bSee) { ++Shown; bAny = true; } else { ++Hidden; }
			}
			Seen(B.Whole, bAny);
		}
		Seen(MoreText, Hidden > 0);
		if (Hidden > 0) { Say(MoreText, FString::Printf(TEXT("%d more, on the boards"), Hidden)); }
		LeftBox->ForceLayoutPrepass();
		return (float)LeftBox->GetDesiredSize().Y;
	};
	float H = 0.f; int32 Cut = 0;
	for (; Cut <= 4; ++Cut) { H = Take(Cut, MAX_int32); if (H <= Room) { break; } }
	if (Cut > 4) { int32 Most = 0; for (const FBlockW& B : LeftW) { for (const FLineW& L : B.Lines) { Most += L.Rank == 0 ? 1 : 0; } } while (H > Room && Most > 1) { H = Take(4, --Most); } }
	// (What the column does not take, what is said may have.)
	MessageRoomNow = FMath::Max((float)Size.Y - EdgeY - H - EdgeX - 20.f, MessageRoom - 20.f);
	MessageHold->SetMaxDesiredHeight(MessageRoomNow);
}

void UFlightDisplay::ShowMessages(const TArray<FFlightMessage>& All)
{
	using namespace FlightFace;
	using namespace Lcars;
	const double Now = FApp::GetCurrentTime();
	auto Stands = [&](const FFlightMessage& M) { return Now < M.At + M.Seconds; };
	for (int32 i = MessageW.Num() - 1; i >= 0; --i)
	{
		const FFlightMessage* M = All.FindByPredicate([&](const FFlightMessage& X) { return X.At == MessageW[i].At && X.Text == MessageW[i].Text && X.Speaker == MessageW[i].Speaker; });
		if (!M || !Stands(*M)) { MessageBox->RemoveChild(MessageW[i].Whole); MessageW.RemoveAt(i); }
	}
	for (const FFlightMessage& M : All)
	{
		if (!Stands(M)) { continue; }
		FMessageW* W = MessageW.FindByPredicate([&](const FMessageW& X) { return X.At == M.At && X.Text == M.Text && X.Speaker == M.Speaker; });
		if (!W)
		{
			UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
			if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Sized(MakeBlock(WidgetTree, M.Color, FVector4(7.f, 0.f, 0.f, 7.f)), 14.f, 0.f))) { S->SetVerticalAlignment(VAlign_Fill); S->SetPadding(FMargin(0.f, 0.f, Seam, 0.f)); }
			UVerticalBox* In = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
			if (!M.Speaker.IsEmpty()) { In->AddChildToVerticalBox(Words(M.Speaker.ToUpper(), 12.5f, Gold, false, true)); }
			UTextBlock* T = Words(M.Text, 14.5f, Lcars::Ink, false, false); T->SetWrapTextAt(MessageW_ - 14.f - Seam - 28.f); T->SetLineHeightPercentage(1.08f);
			// (What is too long for all the room there is ends in dots.)
			T->SetTextOverflowPolicy(ETextOverflowPolicy::MultilineEllipsis);
			USizeBox* Most = Sized(T, 0.f, 0.f); In->AddChildToVerticalBox(Most);
			UBorder* Under = MakeBlock(WidgetTree, FLinearColor(Panel.R, Panel.G, Panel.B, 0.78f), FVector4(0.f, 8.f, 8.f, 0.f)); Under->SetPadding(FMargin(14.f, 5.f, 14.f, 7.f)); Under->AddChild(In);
			Row->AddChildToHorizontalBox(Under);
			if (UVerticalBoxSlot* S = MessageBox->AddChildToVerticalBox(Row)) { S->SetPadding(FMargin(0.f, Seam, 0.f, 0.f)); }
			FMessageW N; N.At = M.At; N.Text = M.Text; N.Speaker = M.Speaker; N.Whole = Row; N.Room = Most; N.Words = T; MessageW.Add(N); W = &MessageW.Last();
		}
		// In from the side, and out by fading; at once when nothing is to move.
		const float InFor = Lasts(0.3f), OutFor = Lasts(0.6f);
		const float In = InFor > 0.f ? Ease((float)(Now - M.At) / InFor) : 1.f, Out = OutFor > 0.f ? FMath::Clamp((float)(M.At + M.Seconds - Now) / OutFor, 0.f, 1.f) : 1.f;
		W->Whole->SetRenderOpacity(FMath::Min(In, Out)); W->Whole->SetRenderTranslation(FVector2D(-36.0 * (1.0 - In), 0.0));
	}
	// The last said has the room it needs, those before it what is left: one that has none goes.
	float Left = MessageRoomNow > 0.f ? MessageRoomNow : MessageRoom - 20.f;
	for (int32 i = MessageW.Num() - 1; i >= 0; --i)
	{
		FMessageW& W = MessageW[i];
		if (i == MessageW.Num() - 1) { W.Room->SetMaxDesiredHeight(FMath::Max(Left - 40.f, 40.f)); }
		Seen(W.Whole, true); W.Whole->ForceLayoutPrepass();
		const float Its = (float)W.Whole->GetDesiredSize().Y + Seam;
		if (Its > Left + 0.5f && i < MessageW.Num() - 1) { for (int32 k = i; k >= 0; --k) { Seen(MessageW[k].Whole, false); } break; }
		Left -= Its;
	}
}

void UFlightDisplay::ShowLoading(const FLoadingReadout& Now)
{
	using namespace FlightFace;
	using namespace Lcars;
	bLoading = Now.bOn;
	if (!Now.bOn) { return; }
	LoadingFade = 1.f; Seen(LoadingPart, true); LoadingPart->SetRenderOpacity(1.f);
	for (int32 i = 0; i < LoadingCells.Num(); ++i)
	{
		const FLinearColor C = FMath::Lerp(Well, Orange, FMath::Clamp(Now.Progress * LoadingCells.Num() - i, 0.f, 1.f));
		if (!LoadingCells[i]->GetBrushColor().Equals(C, 0.002f)) { LoadingCells[i]->SetBrushColor(C); }
	}
	Say(LoadingShare, FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Now.Progress * 100.f)));
	Say(LoadingNow, Now.Now.IsEmpty() ? FString(TEXT("STAND BY")) : Now.Now.ToUpper());
	Say(LoadingCount, FString::Printf(TEXT("%d OF %d   %.0f S"), Now.Done, Now.Total, Now.Elapsed));
	for (int32 i = 0; i < LoadingRecent.Num(); ++i) { const int32 k = Now.Recent.Num() - 1 - i; Say(LoadingRecent[i], Now.Recent.IsValidIndex(k) ? Now.Recent[k] : FString(TEXT(" "))); }
}

void UFlightDisplay::SetShown(bool bShow, bool bSaid) { bShown = bShow; FlightFace::Seen(FlightPart, bShow); FlightFace::Seen(MessageHold, bSaid); }

FLinearColor UFlightDisplay::Dressed(const FLinearColor& C) const
{
	if (Alert == 0) { return C; }
	// The whole frame takes the alert's colour, and at red it breathes.
	const float Beat = Alert == 2 && Lcars::GetMotion() == ELcarsMotion::Full ? 0.5f + 0.5f * FMath::Cos((float)Clock * 4.2f) : 1.f;
	const FLinearColor To = Alert == 2 ? Lcars::Red : Lcars::Gold;
	FLinearColor D = FMath::Lerp(C, To, 0.92f);
	const float K = 0.55f + 0.45f * Beat; D.R *= K; D.G *= K; D.B *= K;
	return D;
}

void UFlightDisplay::Advance(float Dt)
{
	using namespace FlightFace;
	Clock += Dt;
	for (TArray<FBlockW>* Of : { &LeftW, &RightW })
	{
		for (FBlockW& B : *Of)
		{
			const FLinearColor C = Dressed(B.Color);
			if (B.Rail && !B.Rail->GetBrushColor().Equals(C, 0.004f)) { B.Rail->SetBrushColor(C); }
			for (FLineW& L : B.Lines)
			{
				for (int32 i = 0; i < L.Fills.Num(); ++i)
				{
					const float To = Lcars::GetMotion() == ELcarsMotion::Off ? L.Want[i] : FMath::FInterpTo(L.Is[i], L.Want[i], Dt, 12.f);
					if (FMath::Abs(To - L.Is[i]) * L.BarW > 0.02f || (To != L.Is[i] && To == L.Want[i])) { L.Is[i] = To; L.Fills[i]->SetWidthOverride(FMath::Max(L.BarW * To, 0.01f)); }
				}
			}
		}
	}
	for (int32 i = 0; i < Trim.Num(); ++i) { const FLinearColor C = Dressed(TrimColors[i]); if (!Trim[i]->GetBrushColor().Equals(C, 0.004f)) { Trim[i]->SetBrushColor(C); } }
	if (!bLoading && LoadingFade > 0.f)
	{
		const float T = Lcars::Lasts(0.6f);
		LoadingFade = T > 0.f ? FMath::Max(LoadingFade - Dt / T, 0.f) : 0.f;
		LoadingPart->SetRenderOpacity(LoadingFade); if (LoadingFade <= 0.f) { Seen(LoadingPart, false); }
	}
}

void UFlightDisplay::NativeTick(const FGeometry& Geometry, float Dt)
{
	Super::NativeTick(Geometry, Dt);
	if (Geometry.GetLocalSize().Y > 10.0) { Size = FVector2D(Geometry.GetLocalSize()); }
	if (const AStarshipPlayerController* PC = Cast<AStarshipPlayerController>(GetOwningPlayer()))
	{
		AStarshipHUD* HUD = Cast<AStarshipHUD>(PC->GetHUD()); const USlonkUIRoot* UI = PC->GetUIRoot();
		FLoadingReadout Load; if (HUD) { HUD->ReadLoading(Load); }
		ShowLoading(Load);
		// (What is said is said with the figures put away as well; over a panel it is said on the panel's own foot.)
		const bool bFlying = HUD && !Load.bOn && UI && !UI->IsMenuOpen();
		SetShown(bFlying && HUD->ShowsFlight(), bFlying);
		if (bShown && FApp::GetCurrentTime() >= NextRead)
		{
			NextRead = FApp::GetCurrentTime() + 0.08;
			FFlightReadout Now; HUD->Read(Now); Show(Now);
		}
		if (UI) { ShowMessages(UI->GetMessages()); }
	}
	Advance((float)FMath::Min(FApp::GetDeltaTime(), 0.1));
	Measure(Geometry.Scale);
}

const UWidget* UFlightDisplay::MapWidget() const { return MapPart; }

void UFlightDisplay::Measure(float Scale)
{
	// (The tick comes from the paint, after the frame has been measured: what has come, gone or changed its size since is
	// measured now, or what stands beside it would be drawn once in its old place.)
	if (const TSharedPtr<SWidget> Its = Root ? Root->GetCachedWidget() : nullptr) { Its->MarkPrepassAsDirty(); Its->SlatePrepass(Scale); }
}

void UFlightDisplay::Covers(TArray<FSlateRect>& Out) const
{
	using namespace FlightFace;
	if (!bShown) { return; }
	auto Of = [](const UWidget* W) { return W && W->GetVisibility() != ESlateVisibility::Collapsed ? FVector2f(W->GetDesiredSize()) : FVector2f::ZeroVector; };
	const float W = (float)Size.X, H = (float)Size.Y;
	const FVector2f L = Of(LeftBox), R = Of(RightBox), M = Of(MessageHold), C = Of(CoursePart);
	if (L.Y > 0.f) { Out.Add(FSlateRect(EdgeX, EdgeY, EdgeX + L.X, EdgeY + L.Y)); }
	if (R.Y > 0.f) { Out.Add(FSlateRect(W - EdgeX - R.X, EdgeY, W - EdgeX, EdgeY + R.Y)); }
	if (M.Y > 1.f) { Out.Add(FSlateRect(EdgeX, H - EdgeX - M.Y, EdgeX + M.X, H - EdgeX)); }
	if (C.Y > 0.f) { Out.Add(FSlateRect(W * 0.5f - C.X * 0.5f, EdgeY, W * 0.5f + C.X * 0.5f, EdgeY + C.Y)); }
	if (MapPart && MapPart->GetVisibility() != ESlateVisibility::Collapsed) { Out.Add(FSlateRect(W - MapEdge - MapW - MapIn(bMapTabs), H - MapEdge - MapH - MapHead, W - MapEdge, H - MapEdge)); }
}
