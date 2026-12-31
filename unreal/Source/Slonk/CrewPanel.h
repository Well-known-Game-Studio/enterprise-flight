// Slonk - the crew panel: the roster by department, a personnel file for whoever is chosen, the captain's actions.

#pragma once

#include "CoreMinimal.h"
#include "LcarsBrowser.h"
#include "CrewRoster.h"
#include "CrewPanel.generated.h"

/** = : the crew. A tab for the senior staff, for those in trouble, for everyone and for each department; a file for the
 *  person chosen, and beside it what the captain can do for them. */
UCLASS()
class SLONK_API UCrewPanel : public ULcarsBrowser
{
	GENERATED_BODY()

public:
	/** Open on a person (from another board). */
	void Select(int32 Id);
	/** The pages: the senior staff, those in trouble, everyone, reactions, and then the departments in their order. */
	enum EShow : int32 { Staff = 0, Trouble, Everyone, Reactions, Relationships, FirstDepartment };
	void ShowPage(int32 Page);
	bool OpenDebrief();
	bool DiscussSelected(FString& Reply);
	int32 GetSelected() const { return SelectedId; }

protected:
	virtual void BuildContent() override;
	virtual void Refresh() override;
	virtual FString PanelTitle() const override { return TEXT("Crew"); }
	virtual FLinearColor FrameColor() const override { return Lcars::Tan; }

	virtual void GatherRows() override;
	virtual int32 RowCount() const override { return Rows.Num(); }
	virtual FLcarsRow RowAt(int32 Index) const override;
	virtual int32 ChosenRow() const override { return Rows.IndexOfByKey(SelectedId); }
	virtual void Choose(int32 Index) override { if (Rows.IsValidIndex(Index)) { SelectedId = Rows[Index]; ChoseAt = Index; } }
	virtual FString ListTitle() const override;
	virtual FString EmptyText() const override { return Show == Reactions ? TEXT("No engineering decisions yet.") : Show == Trouble ? TEXT("Nobody is in trouble.") : TEXT("Nobody."); }
	virtual FString ListKey() const override;
	virtual FString Subject() const override { return FString::FromInt(SelectedId); }
	virtual FString AsideKey() const override;
	virtual FString PageKey() const override;
	virtual void FillReading() override;
	virtual void FillAside() override;
	virtual float AsideWidth() const override { return 400.f; }

private:
	UCrewRosterSubsystem* Roster() const;
	static FLinearColor MoodColor(float Mood);
	/** Measured things, two to a line: what, how much of a bar, and the figure. */
	struct FMeasure { FString Name; float Level = 0.f; FString Figure; FLinearColor Color = Lcars::Sky; };
	void PutMeasures(const TArray<FMeasure>& Of);
	/** One of the captain's actions, and what came of it said. */
	void PutAction(const FString& Label, const FString& Price, const FLinearColor& Color, TFunction<bool(UCrewRosterSubsystem&, FString&)> Do);

	TArray<int32> Rows;
	int32 Show = Staff, Sort = 0, SelectedId = -1;
	int32 DisplayedDecision = 0;
	int32 DisplayedMember = INDEX_NONE;
	int32 CountRevision = -1;
	/** Where in the list the chosen one is, or was. */
	int32 ChoseAt = 0;
	UPROPERTY() TObjectPtr<UButton> SortButton;
	/** What came of the last thing done for them. */
	FString Came; int32 CameTo = -1; bool bCameWell = true;
};
