// Slonk - a panel of a list and a page, by the captain's words: the next one, the one of a number, the whole list, further down, and the
// page read aloud by one of the crew. Design in docs/voice-design.md.

#include "LcarsBrowser.h"
#include "CrewSpeech.h"
#include "LcarsProse.h"
#include "Orders.h"
#include "SlonkUIRoot.h"
#include "StarshipPawn.h"
#include "Components/Button.h"
#include "Components/RichTextBlock.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"

TWeakObjectPtr<ULcarsBrowser> ULcarsBrowser::StandInUp;

ULcarsBrowser* ULcarsBrowser::Up(const AStarshipPawn& Us)
{
	if (StandInUp.IsValid()) { return StandInUp.Get(); }
	const USlonkUIRoot* UI = SlonkOrders::Interface(Us); return UI ? Cast<ULcarsBrowser>(UI->TopMenu()) : nullptr;
}

bool ULcarsBrowser::ReadAloud(FString& Reply, EAloud What)
{
	bReads = bReadSoon = true; ReadWhat = What;
	if (const AStarshipPawn* Us = GetShip(); Us && Us->IsShuttle()) { Reply = TEXT("It's on your display, Captain. There's nobody aboard here to read it to you."); }
	else if (!CanTell(Us)) { Reply = TEXT("It's on your display, Captain. The crew's voices are off, so nobody can read it to you."); }
	return true;
}

bool ULcarsBrowser::Step(int32 By, FString& Reply)
{
	if (RowCount() == 0) { Reply = TEXT("There's nothing in this list, Captain."); return false; }
	const int32 At = ChosenRow(), To = At < 0 ? 0 : At + By;
	if (To < 0 || To >= RowCount()) { Reply = By > 0 ? TEXT("That's the last of them, Captain.") : TEXT("That's the first of them, Captain."); return false; }
	Choose(To); if (OpensOnStep() && !IsOpen()) { SetOpen(true); } if (GetList()) { GetList()->Show(ChosenRow()); } Then(EAloud::Page); return true;
}

bool ULcarsBrowser::OpenRow(int32 Number, FString& Reply)
{
	const int32 N = RowCount(); if (Number < 0) { Number = N; }   // (the last of them)
	if (Number < 1 || Number > N) { Reply = N == 0 ? FString(TEXT("There's nothing in this list, Captain.")) : N == 1 ? FString(TEXT("There's only the one, Captain.")) : FString::Printf(TEXT("There are only %d, Captain."), N); return false; }
	Choose(Number - 1); SetOpen(true); if (GetList()) { GetList()->Show(ChosenRow()); } Then(EAloud::Page); return true;
}

bool ULcarsBrowser::ToList(FString& Reply) { if (!IsOpen()) { Reply = TEXT("The whole list is up, Captain."); return false; } SetOpen(false); return true; }

bool ULcarsBrowser::ScrollBy(float Pages)
{
	// (The page, and when there is no more of that the column beside it, where what can be done about it is.)
	for (UScrollBox* In : { GetReadScroll(), IsOpen() ? GetAsideScroll() : nullptr })
	{
		if (!In) { continue; }
		const float Was = In->GetScrollOffset(), End = In->GetScrollOffsetOfEnd(), To = FMath::Clamp(Was + Pages * FMath::Max(In->GetCachedGeometry().GetLocalSize().Y, 1.f), 0.f, End);
		if (FMath::Abs(To - Was) > 1.f) { In->SetScrollOffset(To); return true; }
	}
	return false;
}

/** What is to be read in a widget and all that is in it, in its order; not what is on a button. */
static void WordsIn(const UWidget* W, TArray<FString>& Out)
{
	if (!W || !W->IsVisible() || W->IsA<UButton>()) { return; }
	FString Is; if (const UTextBlock* T = Cast<UTextBlock>(W)) { Is = T->GetText().ToString(); }
	else if (const URichTextBlock* R = Cast<URichTextBlock>(W))
	{
		// (Its marks are not said: <b>so</>.)
		const FString All = R->GetText().ToString(); bool bMark = false; for (const TCHAR C : All) { if (C == TEXT('<')) { bMark = true; } else if (C == TEXT('>') && bMark) { bMark = false; } else if (!bMark) { Is += C; } }
		Is.ReplaceInline(TEXT("&lt;"), TEXT("<")); Is.ReplaceInline(TEXT("&gt;"), TEXT(">")); Is.ReplaceInline(TEXT("&quot;"), TEXT("\"")); Is.ReplaceInline(TEXT("&amp;"), TEXT("&"));
	}
	// (Headings are in capitals, which a voice may take for letters to be spelled; and what stands apart on a line is said apart.)
	if (!Is.IsEmpty() && Is.Equals(Is.ToUpper(), ESearchCase::CaseSensitive)) { bool bIn = false; for (TCHAR& C : Is) { if (bIn) { C = FChar::ToLower(C); } bIn = FChar::IsAlpha(C) || C == TEXT('\''); } }
	while (Is.ReplaceInline(TEXT("    "), TEXT("   ")) > 0) {} Is.ReplaceInline(TEXT("   "), TEXT(", "));
	Is.TrimStartAndEndInline(); if (!Is.IsEmpty()) { if (FChar::IsAlnum(Is[Is.Len() - 1])) { Is += TEXT("."); } Out.Add(Is); }
	if (const UPanelWidget* P = Cast<UPanelWidget>(W)) { for (int32 i = 0; i < P->GetChildrenCount(); ++i) { WordsIn(P->GetChildAt(i), Out); } }
}

TArray<FString> ULcarsBrowser::Aloud(EAloud What) const { TArray<FString> All; WordsIn(Reading, All); return All.Num() > 0 ? TArray<FString>{ FString::Join(All, TEXT(" ")) } : All; }
