// Slonk - a panel that is a list and what is chosen from it: the list wide with a summary beside it while it is being
// looked through, and drawn in to a strip of numbered caps when one of its items is opened, so that what there is to
// read has the panel, with a column at its right for what goes with it. Design in docs/ui-design.md.

#pragma once

#include "CoreMinimal.h"
#include "LcarsPanel.h"
#include "LcarsWidgets.h"
#include "LcarsBrowser.generated.h"

UCLASS(Abstract)
class SLONK_API ULcarsBrowser : public ULcarsPanel
{
	GENERATED_BODY()

public:
	virtual void Refresh() override;
	virtual void Tend(float Dt) override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	/** Open what is chosen, or go back to the list. */
	void SetOpen(bool bYes);
	bool IsOpen() const { return bOpen; }

	// ---- By the captain's words (LcarsAloud.cpp). Each has something to say when it is not done (Reply), and is then false.
	/** The one that is up on this ship's display. */
	static ULcarsBrowser* Up(const AStarshipPawn& Us);
	static TWeakObjectPtr<ULcarsBrowser> StandInUp;
	/** What of it is read to the captain. */
	enum class EAloud : uint8 { Page, CameOf, Choices, Takes, Who, Ordered };
	/** Have it read, as soon as the page is as it is to be; and from then on what comes of each thing that is done by voice as well. */
	bool ReadAloud(FString& Reply, EAloud What = EAloud::Page);
	/** From now on nothing is read till it is asked for. */
	void StopReading() { bReads = bReadSoon = false; }
	/** (It was told to go on.) */
	void KeepReading() { bReads = true; Told(ReadWhat, true); }
	bool IsReading() const { return bReads; }
	/** The one after this, or before it; the one of this number in the list; and the whole list again. */
	bool Step(int32 By, FString& Reply);
	bool OpenRow(int32 Number, FString& Reply);
	bool ToList(FString& Reply);
	/** So many pages down, or up. */
	bool ScrollBy(float Pages);

	// For the tests.
	ULcarsList* GetList() const { return List; }
	UScrollBox* GetReadScroll() const { return ReadScroll; }
	UScrollBox* GetAsideScroll() const { return AsideScroll; }
	UVerticalBox* GetReading() const { return Reading; }
	UVerticalBox* GetAside() const { return Aside; }
	UVerticalBox* GetAsideFoot() const { return AsideFoot; }

protected:
	virtual void BuildContent() override;
	virtual bool OnKey(const FKey& Key, bool bShift) override;
	virtual FString HintText() const override;
	virtual TArray<UPanelWidget*> HoldFirstIn(const FVector2f& Way) const override;
	virtual bool HoldsRowsOf(const ULcarsList* In) const override { return In != List; }   // (Up and Down are the list's as it is)
	virtual bool LetsGoPast(const FVector2f& Way) const override { return Way.X != 0.f; }

	// ---- what the panel lists ----
	/** Gather the rows afresh (the list's key has changed). */
	virtual void GatherRows() {}
	virtual int32 RowCount() const { return 0; }
	virtual FLcarsRow RowAt(int32 Index) const { return FLcarsRow(); }
	virtual int32 ChosenRow() const { return INDEX_NONE; }
	virtual void Choose(int32 Index) {}
	virtual FString ListTitle() const { return FString(); }
	virtual FString EmptyText() const { return FString(); }
	/** A press on a row opens it; otherwise it is chosen, and a second press opens it. */
	virtual bool OpensOnPress() const { return true; }
	/** Whether "the next one" opens its page, so that what is ordered after is about that one. */
	virtual bool OpensOnStep() const { return false; }
	/** What the rows are read from: gathered again when it changes. */
	virtual FString ListKey() const { return FString(); }

	// ---- what is read ----
	/** Which thing the page is about: another, and it comes in anew, from its top. */
	virtual FString Subject() const { return FString::FromInt(ChosenRow()); }
	/** What the page and the column beside it are made from: filled again, where they are, when it changes. */
	virtual FString PageKey() const { return FString(); }
	virtual FString AsideKey() const { return PageKey(); }
	/** The same in words, to be read to the captain: what stands on it, unless a panel knows better. */
	virtual TArray<FString> Aloud(EAloud What) const;
	/** It was read, or begun to be. */
	virtual void Told(EAloud What, bool bHeard) {}
	/** Something was done by voice: this is read of it, if the captain is having things read. */
	void Then(EAloud What) { if (bReads) { bReadSoon = true; ReadWhat = What; } }
	/** Fill Reading: a summary while the list is wide, the whole of it when it is open. */
	virtual void FillReading() {}
	/** Fill AsideTop, Aside (which scrolls) and AsideFoot, when open. */
	virtual void FillAside() {}
	virtual float AsideWidth() const { return 0.f; }
	/** Another list altogether (another tab, another order): it is shown from where the chosen one is, or its top. */
	void Turned() { LastRow = -2; }
	/** Read it all again at the next refresh, as if it were new. */
	void Reread(bool bNew = true) { LastPage = TEXT("?"); LastAside = TEXT("?"); if (bNew) { LastSubject = TEXT("?"); } }

	// ---- setting the page ----
	void PutTitle(const FString& Title);
	/** The line under a title: its state on a ground of its colour, and what else there is to say in a word or two. */
	void PutMeta(const FString& State, const FLinearColor& Color, const TArray<FString>& Rest);
	void PutHeading(const FString& Text, UVerticalBox* Into = nullptr);
	void PutLead(const FString& Text);
	void PutPara(const FString& Text, const FLinearColor& Color = Lcars::Ink, UVerticalBox* Into = nullptr, float Size = Lcars::BodyType);
	void PutPoint(const FString& Text, const FLinearColor& Color = Lcars::Lilac);
	/** A board's text: its paragraphs, and its points as points. */
	void PutText(const FString& Text, bool bLead = false);
	void PutLog(const TArray<FString>& Log, bool bNewestFirst = false);
	/** A fact in the column at the right: what it is, small, and it. */
	void PutFact(const FString& Label, const FString& Value, bool bFigure = true, const FLinearColor& Color = Lcars::Peach);
	/** The names picked out in what is set (LcarsProse.h). */
	TArray<FString> Names;

	UPROPERTY() TObjectPtr<ULcarsList> List;
	UPROPERTY() TObjectPtr<UScrollBox> ReadScroll;
	UPROPERTY() TObjectPtr<UVerticalBox> Reading;
	UPROPERTY() TObjectPtr<UVerticalBox> AsideTop;
	UPROPERTY() TObjectPtr<UScrollBox> AsideScroll;
	UPROPERTY() TObjectPtr<UVerticalBox> Aside;
	UPROPERTY() TObjectPtr<UVerticalBox> AsideFoot;
	float ListWidth = 708.f;
	/** The longest line that is easily read, and the widest a table is let be. */
	float ReadMost = 970.f;

private:
	void Pressed(int32 Index);
	void SetWidths();
	UPROPERTY() TObjectPtr<UTextBlock> ListHead;
	UPROPERTY() TObjectPtr<USizeBox> ListBox;
	UPROPERTY() TObjectPtr<USizeBox> AsideBox;
	UPROPERTY() TObjectPtr<UWidget> BackBox;
	UPROPERTY() TObjectPtr<UCanvasPanel> ReadRoom;
	UPROPERTY() TObjectPtr<UCanvasPanel> AsideRoom;
	UPROPERTY() TObjectPtr<UWidget> AsideWhole;
	bool bOpen = false, bReads = false, bReadSoon = false;
	EAloud ReadWhat = EAloud::Page;
	float Drawn = 0.f, Beside = 0.f;   // how far the list is drawn in, and the column at the right is out (0..1, eased when used)
	float AsideW = 0.f, SetList = -1.f, SetAside = -1.f, SetRead = -1.f;
	int32 LastRow = -2;
	FString LastList = TEXT("?"), LastSubject = TEXT("?"), LastPage = TEXT("?"), LastAside = TEXT("?");
};
