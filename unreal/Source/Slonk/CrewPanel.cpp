// Slonk - the crew panel.

#include "CrewPanel.h"
#include "LcarsPanels.h"
#include "SlonkUIRoot.h"
#include "StarshipPawn.h"
#include "ShipSystemsComponent.h"
#include "Fleet.h"
#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Engine/GameInstance.h"

UCrewRosterSubsystem* UCrewPanel::Roster() const { return System<UCrewRosterSubsystem>(); }

FLinearColor UCrewPanel::MoodColor(float Mood) { return Mood > 0.65f ? Lcars::Green : Mood > 0.45f ? Lcars::Peach : Mood > 0.3f ? Lcars::Gold : Lcars::Salmon; }

void UCrewPanel::BuildContent()
{
	AddTab(TEXT("Senior Staff"), Lcars::Gold, [this]() { ShowPage(Staff); });
	AddTab(TEXT("In Trouble"), Lcars::Salmon, [this]() { ShowPage(Trouble); });
	AddTab(TEXT("Everyone"), Lcars::Sky, [this]() { ShowPage(Everyone); });
	AddTab(TEXT("Reactions"), Lcars::Peach, [this]() { ShowPage(Reactions); });
	AddTab(TEXT("Command history"), Lcars::Periwinkle, [this]() { ShowPage(Relationships); });
	const FLinearColor Colors[] = { Lcars::Gold, Lcars::Peach, Lcars::Tan, Lcars::Orange, Lcars::Periwinkle, Lcars::Sky, Lcars::Red, Lcars::Lilac, Lcars::Lavender };
	for (int32 d = 0; d < (int32)ECrewDepartment::Count; ++d) { AddTab(UCrewRosterSubsystem::DepartmentName((ECrewDepartment)d), Colors[d % UE_ARRAY_COUNT(Colors)], [this, d]() { ShowPage(FirstDepartment + d); }); }
	SetTab(Show);
	AddSidebarButton(TEXT("Engineering debrief"), Lcars::Gold, [this]()
	{
		if (!OpenDebrief()) { Say(TEXT("No engineer is available to discuss the last decision."), false, 4.f); }
	});
	SortButton = AddSidebarButton(TEXT("Sort: Rank"), Lcars::Lilac, [this]() { Sort = (Sort + 1) % 3; Turned(); });
	AddSidebarButton(TEXT("Sickbay"), Lcars::Sky, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UMedicalPanel>(); } });
	AddSidebarButton(TEXT("Main Menu"), Lcars::Lavender, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UMainMenuPanel>(); } });

	// (Read of the whole roster, so only when it has changed.)
	struct FDay { int32 Revision = -1; FString Aboard, Morale, Trust, Cohesion; };
	TSharedRef<FDay> Day = MakeShared<FDay>();
	auto Of = [this, Day](FString FDay::* What)
	{
		return [this, Day, What]()
		{
			const UCrewRosterSubsystem* R = Roster(); if (!R) { return FString(TEXT("-")); }
			if (R->GetRevision() != Day->Revision)
			{
				Day->Revision = R->GetRevision(); const float Mor = R->Morale();
				Day->Aboard = FString::Printf(TEXT("%d, %d lost"), R->CountAboard(), R->GetLost().Num());
				Day->Morale = FString::Printf(TEXT("%d%%, %s"), FMath::RoundToInt(Mor * 100.f), Mor > 0.7f ? TEXT("high") : Mor > 0.5f ? TEXT("fair") : Mor > 0.35f ? TEXT("low") : TEXT("poor"));
				Day->Trust = FString::Printf(TEXT("%+.0f"), R->MeanTrust() * 100.f); Day->Cohesion = FString::Printf(TEXT("%d%%"), FMath::RoundToInt(R->Cohesion() * 100.f));
			}
			return (*Day).*What;
		};
	};
	AddFigure(TEXT("On duty"), [this]() { const UCrewRosterSubsystem* R = Roster(); return R ? UCrewRosterSubsystem::WatchName(R->WatchOnDuty()) + TEXT(" watch") : FString(TEXT("-")); });
	AddFigure(TEXT("Aboard"), Of(&FDay::Aboard));
	AddFigure(TEXT("Morale"), Of(&FDay::Morale));
	AddFigure(TEXT("Trust in the captain"), Of(&FDay::Trust));
	AddFigure(TEXT("Cohesion"), Of(&FDay::Cohesion));
	Super::BuildContent();
}

void UCrewPanel::Select(int32 Id)
{
	const UCrewRosterSubsystem* R = Roster(); const FCrewMember* M = R ? R->Find(Id) : nullptr;
	if (!M) { return; }
	ShowPage(M->bHead || M->bSecond ? (int32)Staff : FirstDepartment + (int32)M->Department);
	SelectedId = Id;
	SetOpen(true);
}

bool UCrewPanel::OpenDebrief()
{
	const auto* R = Roster();
	const auto* Officer = R ? R->DebriefOfficer() : nullptr;
	if (!Officer) { return false; }
	ShowPage(Reactions);
	SelectedId = Officer->Id;
	SetOpen(true);
	return IsOpen();
}

bool UCrewPanel::DiscussSelected(FString& Reply)
{
	auto* R = Roster();
	if (!R || Show != Reactions || !IsOpen() || DisplayedMember != SelectedId)
	{
		Reply = TEXT("Open a crew reaction first.");
		return false;
	}
	const auto* Officer = R->Find(SelectedId);
	const auto* S = GetShip();
	if (Officer && S && S->Systems && Officer->Reaction.Advice != ECrewAdvice::None &&
		Officer->Reaction.Subject < EShipSystem::Count && S->Systems->PushedSystem() == Officer->Reaction.Subject)
	{
		Reply = TEXT("Finish the current burst before discussing this system.");
		return false;
	}
	const bool InHand = Officer && S && S->Systems && S->Systems->RepairInHand(Officer->Reaction.Subject);
	return R->DiscussDecision(SelectedId, DisplayedDecision, Reply, InHand);
}

void UCrewPanel::ShowPage(int32 Page)
{
	Show = FMath::Clamp(Page, 0, FirstDepartment + (int32)ECrewDepartment::Count - 1);
	SetOpen(false); SetTab(Show); GatherRows(); Turned();
	if (ChosenRow() == INDEX_NONE && Rows.Num() > 0) { Choose(0); }
}

void UCrewPanel::Refresh()
{
	const UCrewRosterSubsystem* R = Roster();
	if (!R) { return; }
	if (R->GetRevision() != CountRevision)
	{
		CountRevision = R->GetRevision();
		const int32 Latest=R->LatestDecision();
		int32 Heard=0;
		for (const auto& M : R->GetRoster()) { if (Latest && M.Reaction.Sequence==Latest && M.IsAboard()) { ++Heard; } }
		SetTabCount(Reactions,FString::FromInt(Heard));
		int32 Seniors = 0, All = 0, In[(int32)ECrewDepartment::Count] = {};
		for (const FCrewMember& M : R->GetRoster()) { if (M.Condition == ECrewCondition::Transferred || M.Condition == ECrewCondition::Dead) { continue; } ++All; ++In[(int32)M.Department]; Seniors += M.bHead || M.bSecond ? 1 : 0; }
		SetTabCount(Staff, FString::FromInt(Seniors)); SetTabCount(Trouble, FString::FromInt(R->InTrouble().Num())); SetTabCount(Everyone, FString::FromInt(All));
		for (int32 d = 0; d < (int32)ECrewDepartment::Count; ++d) { SetTabCount(FirstDepartment + d, FString::FromInt(In[d])); }
	}
	Lcars::SetLabel(SortButton, Sort == 0 ? TEXT("Sort: Rank") : Sort == 1 ? TEXT("Sort: Mood") : TEXT("Sort: Name"));
	Super::Refresh();
	// (The chosen one has gone from the list: the one that has taken their place.)
	if (const int32 At = ChosenRow(); At != INDEX_NONE) { ChoseAt = At; } else if (Rows.Num() > 0) { Choose(FMath::Clamp(ChoseAt, 0, Rows.Num() - 1)); }
}

FString UCrewPanel::ListKey() const { const UCrewRosterSubsystem* R = Roster(); return FString::Printf(TEXT("%d|%d|%d|%d"), Show, Sort, R ? R->GetRevision() : 0, IsOpen() ? 1 : 0); }

FString UCrewPanel::ListTitle() const
{
	if (Show == Relationships) { return TEXT("Trust in the captain"); }
	if (Show==Reactions) { return TEXT("Last command"); }
	return Show == Staff ? TEXT("The senior staff") : Show == Trouble ? TEXT("In trouble, the worst first") : Show == Everyone ? TEXT("Everyone aboard") : UCrewRosterSubsystem::DepartmentName((ECrewDepartment)(Show - FirstDepartment));
}

void UCrewPanel::GatherRows()
{
	Rows.Reset();
	const UCrewRosterSubsystem* R = Roster(); if (!R) { return; }
	// (Whoever's file is open stays in the list while it is, whatever has been done for them.)
	auto Keep = [&]() { if (IsOpen() && !Rows.Contains(SelectedId) && R->Find(SelectedId)) { Rows.Insert(SelectedId, FMath::Clamp(ChoseAt, 0, Rows.Num())); } };
	if (Show == Trouble) { for (int32 Id : R->InTrouble()) { if (R->Find(Id)) { Rows.Add(Id); } } Keep(); return; }
	const int32 Last=Show==Reactions ? R->LatestDecision() : 0;
	TArray<const FCrewMember*> Found;
	for (const FCrewMember& M : R->GetRoster())
	{
		if (M.Condition == ECrewCondition::Transferred || M.Condition == ECrewCondition::Dead) { continue; }
		if (Show==Reactions && (!Last || M.Reaction.Sequence!=Last || !M.IsAboard())) { continue; }
		if (Show == Relationships && (!M.IsAboard() || M.Rank == ECrewRank::Captain ||
			(!M.bHead && !M.bSecond && !M.Captain.Checkpoints && M.Captain.LastResult.IsEmpty() &&
				M.Captain.Pending == ECrewAdvice::None))) { continue; }
		if (Show == Staff && !(M.bHead || M.bSecond)) { continue; }
		if (Show >= FirstDepartment && (int32)M.Department != Show - FirstDepartment) { continue; }
		Found.Add(&M);
	}
	if (Sort == 0) { Found.Sort([](const FCrewMember& A, const FCrewMember& B) { return A.Rank != B.Rank ? A.Rank > B.Rank : A.LastName + A.FirstName < B.LastName + B.FirstName; }); }
	else if (Sort == 1) { Found.Sort([](const FCrewMember& A, const FCrewMember& B) { return A.Mood < B.Mood; }); }
	else { Found.Sort([](const FCrewMember& A, const FCrewMember& B) { return (A.LastName.IsEmpty() ? A.FirstName : A.LastName) < (B.LastName.IsEmpty() ? B.FirstName : B.LastName); }); }
	for (const FCrewMember* M : Found) { Rows.Add(M->Id); }
	if (Show == Reactions || Show == Relationships)
	{
		if (Rows.IsEmpty()) { SelectedId=INDEX_NONE; }
		else if (ChosenRow()==INDEX_NONE) { Choose(0); }
	}
	else { Keep(); }
}

FLcarsRow UCrewPanel::RowAt(int32 Index) const
{
	FLcarsRow Row; const UCrewRosterSubsystem* R = Roster(); const FCrewMember* M = R && Rows.IsValidIndex(Index) ? R->Find(Rows[Index]) : nullptr;
	if (!M) { return Row; }
	const bool bFit = M->Condition == ECrewCondition::Fit;
	Row.Name = M->FullName(); Row.Title = M->Styled(); Row.Color = bFit ? MoodColor(M->Mood) : Lcars::Gold;
	// (In the strip, their initials: a number says nothing about a person.)
	Row.Cap = M->FirstName.Left(1) + M->LastName.Left(1);
	if (Show == Relationships)
	{
		const auto& Bond = M->Captain;
		Row.Sub = UCrewRosterSubsystem::DepartmentName(M->Department) +
			(Bond.Pending != ECrewAdvice::None ? TEXT("   /   Advice pending") :
				!Bond.Followed && !Bond.PassedOver ? FString() :
				FString::Printf(TEXT("   /   %d followed, %d passed over"), Bond.Followed, Bond.PassedOver));
		Row.Due = FString::Printf(TEXT("%+.1f"), M->Trust * 100.f);
		Row.DueSub = TEXT("trust");
		return Row;
	}
	if (Show==Reactions)
	{
		const auto& View=M->Reaction;
		Row.Color=View.TrustChange>.005f ? Lcars::Green : View.TrustChange<-.005f ? Lcars::Salmon : Lcars::Sky;
		Row.Sub=FString::Printf(TEXT("%s   /   Stress %+.1f"),*UCrewRosterSubsystem::DepartmentName(M->Department),View.StressChange*100.f);
		Row.Due=FString::Printf(TEXT("%+.1f"),View.TrustChange*100.f);
		Row.DueSub=TEXT("trust");
		return Row;
	}
	Row.Sub = FString::Printf(TEXT("%s, %s watch. %s%s"), *M->Posting, *UCrewRosterSubsystem::WatchName(M->Watch).ToLower(), bFit ? *UCrewRosterSubsystem::ActivityName(M->Activity) : *UCrewRosterSubsystem::ConditionName(M->Condition), M->Stress > 0.7f ? TEXT(", under strain") : TEXT(""));
	Row.Due = FString::Printf(TEXT("%d%%"), FMath::RoundToInt(M->Mood * 100.f)); Row.DueSub = TEXT("mood");
	return Row;
}

FString UCrewPanel::AsideKey() const
{
	if (Show == Reactions && IsOpen())
	{
		const auto* S = GetShip();
		if (S && S->Systems) { return PageKey() + TEXT("|") + S->Systems->EngineeringAdvice(); }
	}
	return PageKey();
}

FString UCrewPanel::PageKey() const
{
	// (Everything in the file is lived through: their stress, their needs, where they are, the hours a wound has to go.)
	const UCrewRosterSubsystem* R = Roster();
	return FString::Printf(TEXT("%d|%d|%d|%s"), Show, SelectedId, R ? R->GetRevision() : 0, *(CameTo == SelectedId ? Came : FString()));
}

void UCrewPanel::PutMeasures(const TArray<FMeasure>& Of)
{
	for (int32 i = 0; i < Of.Num(); i += 2)
	{
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		for (int32 k = i; k < i + 2; ++k)
		{
			UHorizontalBox* Cell = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
			if (Of.IsValidIndex(k))
			{
				if (UHorizontalBoxSlot* S = Cell->AddChildToHorizontalBox(Sized(Lcars::MakeText(WidgetTree, Of[k].Name, 14.f, Lcars::Dim, false, true), 118.f))) { S->SetVerticalAlignment(VAlign_Center); }
				if (UHorizontalBoxSlot* S = Cell->AddChildToHorizontalBox(Sized(Lcars::Bar(WidgetTree, Of[k].Level, Of[k].Color), 0.f, 9.f))) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetVerticalAlignment(VAlign_Center); S->SetPadding(FMargin(0.f, 0.f, 12.f, 0.f)); }
				if (UHorizontalBoxSlot* S = Cell->AddChildToHorizontalBox(Sized(Lcars::MakeText(WidgetTree, Of[k].Figure, 15.f, Lcars::Peach, false, true), 48.f))) { S->SetVerticalAlignment(VAlign_Center); }
			}
			if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Cell)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetPadding(FMargin(0.f, 0.f, k == i ? 30.f : 0.f, 0.f)); }
		}
		Put(Reading, Row, 0.f, 3.f);
	}
}

void UCrewPanel::FillReading()
{
	const UCrewRosterSubsystem* R = Roster(); const FCrewMember* M = R ? R->Find(SelectedId) : nullptr;
	if (!M || ChosenRow() == INDEX_NONE) { PutPara(TEXT("Choose a crew member."), Lcars::Dim); return; }
	Names.Reset();
	for (const FCrewTie& T : M->Ties) { Names.AddUnique(T.Name); Names.AddUnique(T.Place); }
	for (const FCrewRelationship& B : M->Relationships) { if (const FCrewMember* O = R->Find(B.Other)) { Names.AddUnique(O->Styled()); Names.AddUnique(O->FullName()); } }
	Names.RemoveAll([](const FString& N) { return N.Len() < 3; });
	auto Hundred = [](float F) { return FMath::RoundToInt(F * 100.f); };

	const bool bFit = M->Condition == ECrewCondition::Fit;
	const FString State = bFit ? UCrewRosterSubsystem::ActivityName(M->Activity) : UCrewRosterSubsystem::ConditionName(M->Condition);
	PutTitle(M->Styled());
	PutMeta(State, bFit ? MoodColor(M->Mood) : Lcars::Gold, { UCrewRosterSubsystem::RankName(M->Rank), FString::Printf(TEXT("%s, %s"), *UCrewRosterSubsystem::DepartmentName(M->Department), *M->Posting), UCrewRosterSubsystem::WatchName(M->Watch) + TEXT(" watch") });
	if (Show == Relationships)
	{
		const auto& Bond = M->Captain;
		PutLead(Bond.Outlook());
		PutPoint(FString::Printf(TEXT("Trust now %+.1f    /    %d followed    /    %d passed over"),
			M->Trust * 100.f, Bond.Followed, Bond.PassedOver), Lcars::Peach);
		if (Bond.Pending != ECrewAdvice::None)
		{
			PutHeading(TEXT("Waiting for a decision"));
			PutPara(Bond.Request(), Lcars::Gold);
		}
		if (!Bond.LastResult.IsEmpty())
		{
			PutHeading(TEXT("Last recommendation reviewed"));
			PutPara(Bond.LastResult, Lcars::Sky);
		}
		if (!Bond.Milestones.IsEmpty())
		{
			PutHeading(TEXT("Trust at mission close"));
			for (const auto& Line : Bond.Milestones) { PutPara(Line); }
			PutPara(TEXT("Changes since the previous entry include other events aboard."), Lcars::Dim, nullptr, 14.f);
		}
		else { PutPara(TEXT("The first mission to close sets a baseline."), Lcars::Dim); }
		if (!Bond.Followed && !Bond.PassedOver && Bond.Pending == ECrewAdvice::None)
		{
			PutPara(TEXT("Open a reaction and choose Hear them out to track a recommendation."), Lcars::Sky);
		}
		if (!IsOpen()) { return; }
		PutHeading(TEXT("Personnel file"));
	}
	if (Show==Reactions)
	{
		const auto& View=M->Reaction;
		DisplayedDecision = View.Sequence;
		DisplayedMember = M->Id;
		PutLead(View.Order);
		PutPara(View.Reason,Lcars::Ink);
		PutPoint(FString::Printf(TEXT("At the time   /   Trust %+.1f   /   Stress %+.1f"),
			100.f*View.TrustChange,100.f*View.StressChange),Lcars::Peach);
		if (View.bCreditHeld) { PutPara(View.Subject != EShipSystem::Count ? TEXT("Trust for a burst like this was already counted in the last 15 minutes.") : TEXT("Trust for a run like this was already counted in the last day."), Lcars::Dim); }
		if (!View.FollowUp.IsEmpty()) { PutPoint(View.FollowUp, Lcars::Green); }
		if (!View.Exchange.IsEmpty())
		{
			PutHeading(TEXT("On the watch"));
			PutPara(M->Styled() + TEXT("  /  ") + View.WatchLine, Lcars::Sky);
			PutPara(View.Exchange);
		}
		PutMeasures({ {TEXT("Discipline"),M->Facet(ECrewFacet::Discipline)*.01f,FString::FromInt(FMath::RoundToInt(M->Facet(ECrewFacet::Discipline))),Lcars::Sky},
			{TEXT("Courage"),M->Facet(ECrewFacet::Courage)*.01f,FString::FromInt(FMath::RoundToInt(M->Facet(ECrewFacet::Courage))),Lcars::Gold} });
		PutPara(FString::Printf(TEXT("Service record    /    Engagements %d    /    Missions %d"),M->Service.Engagements,M->Service.Missions),Lcars::Dim);
		PutHeading(TEXT("Personnel file"));
	}
	PutLead(FString::Printf(TEXT("%s, %d, of %s (%s). %s."), *M->Species, M->Age, *M->Home, *M->Pronoun, *(M->Backstory.Left(1).ToUpper() + M->Backstory.Mid(1))));
	if (M->bHead || M->bSecond) { PutPara(FString::Printf(TEXT("%s %s."), M->bHead ? TEXT("Head of") : TEXT("Second in"), *UCrewRosterSubsystem::DepartmentName(M->Department).ToLower()), Lcars::Gold); }
	PutPara(FString::Printf(TEXT("Now: %s."), *M->Where), Lcars::Dim);
	if (M->Condition == ECrewCondition::Injured || M->Condition == ECrewCondition::Critical) { PutPara(M->ConditionHours > 0.5f ? FString::Printf(TEXT("Under treatment, about %.0f hours to go."), M->ConditionHours) : FString(TEXT("Under treatment in sickbay.")), Lcars::Gold); }
	PutMeasures({ { TEXT("Mood"), M->Mood, FString::Printf(TEXT("%d%%"), Hundred(M->Mood)), MoodColor(M->Mood) }, { TEXT("Stress"), M->Stress, FString::Printf(TEXT("%d%%"), Hundred(M->Stress)), M->Stress > 0.7f ? Lcars::Salmon : Lcars::Lilac } });

	PutHeading(TEXT("What they are good at"));
	{
		TArray<FMeasure> Of;
		for (int32 i = 0; i < M->Skills.Num(); ++i) { Of.Add({ UCrewRosterSubsystem::SkillName((ECrewSkill)i), M->Skills[i] / 100.f, FString::FromInt(FMath::RoundToInt(M->Skills[i])), Lcars::Sky }); }
		Of.Sort([](const FMeasure& A, const FMeasure& B) { return A.Level > B.Level; });
		Of.SetNum(FMath::Min(Of.Num(), 6)); PutMeasures(Of);
	}
	if (!IsOpen())
	{
		UVerticalBox* Pills = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Pills->AddChildToVerticalBox(MakePill(TEXT("Open the file"), TEXT("Enter"), Lcars::Orange, [this]() { SetOpen(true); }, Lcars::AllRound(31.f), 62.f, 456.f));
		Put(Reading, Pills, 18.f, 0.f);
		return;
	}
	PutHeading(TEXT("What they are like"));
	{
		TArray<FMeasure> Of; for (int32 i = 0; i < M->Facets.Num(); ++i) { Of.Add({ UCrewRosterSubsystem::FacetName((ECrewFacet)i), M->Facets[i] / 100.f, FString::FromInt(FMath::RoundToInt(M->Facets[i])), Lcars::Lavender }); }
		PutMeasures(Of);
		for (FName T : M->Traits) { PutPoint(UCrewRosterSubsystem::TraitText(T)); }
	}
	PutHeading(TEXT("What they need"));
	{
		TArray<FMeasure> Of; for (int32 i = 0; i < M->Needs.Num(); ++i) { Of.Add({ UCrewRosterSubsystem::NeedName((ECrewNeed)i), M->Needs[i], FString::Printf(TEXT("%d%%"), Hundred(M->Needs[i])), M->Needs[i] < 0.25f ? Lcars::Salmon : Lcars::Peach }); }
		PutMeasures(Of);
	}
	if (M->Wants.Num() > 0)
	{
		PutHeading(TEXT("Wants and fears"));
		for (const FCrewWant& W : M->Wants)
		{
			if (W.bFear) { PutPoint(FString::Printf(TEXT("Fears %s."), *W.Text), Lcars::Salmon); }
			else if (W.bGranted) { PutPoint(FString::Printf(TEXT("Had %s."), *W.Text), Lcars::Green); }
			else { PutPoint(FString::Printf(TEXT("Wants %s, since day %d."), *W.Text, W.SinceDay), Lcars::Gold); }
		}
	}
	PutHeading(TEXT("What they think"));
	PutPoint(FString::Printf(TEXT("Of the captain (%+.0f): %s."), M->Trust * 100.f, M->Trust > 0.5f ? TEXT("would follow you anywhere") : M->Trust > 0.2f ? TEXT("believes in you") : M->Trust > -0.1f ? TEXT("reserving judgement") : M->Trust > -0.4f ? TEXT("has doubts") : TEXT("has lost faith")), M->Trust < -0.1f ? Lcars::Salmon : Lcars::Green);
	for (const FCrewBias& B : M->Biases) { if (FMath::Abs(B.Disposition) >= 0.08f) { PutPoint(FString::Printf(TEXT("%s %ss (%+.0f): %s."), B.Disposition < -0.4f ? TEXT("Hates") : B.Disposition < 0.f ? TEXT("Wary of") : B.Disposition > 0.4f ? TEXT("Admires") : TEXT("Warm to"), *B.Group.ToString(), B.Disposition * 100.f, *B.Reason), B.Disposition < -0.3f ? Lcars::Salmon : Lcars::Lilac); } }
	for (const FCrewSuspicion& Su : M->Suspicions) { if (const FCrewMember* O = R->Find(Su.Of)) { PutPoint(FString::Printf(TEXT("Suspects %s: %s."), *O->Styled(), *Su.Why), Lcars::Gold); } }
	if (M->Relationships.Num() > 0)
	{
		PutHeading(TEXT("Who they are close to, and who they are not"));
		TArray<FCrewRelationship> Rel = M->Relationships;
		Rel.Sort([](const FCrewRelationship& A, const FCrewRelationship& B) { return FMath::Abs(A.Affinity) > FMath::Abs(B.Affinity); });
		for (int32 i = 0; i < Rel.Num() && i < 8; ++i)
		{
			const FCrewMember* O = R->Find(Rel[i].Other);
			FString Name = O ? O->Styled() : TEXT("someone lost");
			if (!O) { for (const FCrewMember& L : R->GetLost()) { if (L.Id == Rel[i].Other) { Name = L.Styled() + TEXT(" (lost)"); } } }
			PutPoint(FString::Printf(TEXT("%s, %s (%+.0f)"), *Name, *UCrewRosterSubsystem::RelationName(Rel[i].Kind), Rel[i].Affinity * 100.f), Rel[i].Affinity < 0.f ? Lcars::Salmon : Lcars::Green);
		}
	}
	if (M->Ties.Num() > 0)
	{
		PutHeading(TEXT("Elsewhere"));
		const UFleetSubsystem* F = System<UFleetSubsystem>();
		for (const FCrewTie& T : M->Ties)
		{
			const int32 Since = R->GetDay() - T.LastContactDay;
			FString Line = FString::Printf(TEXT("%s%s, %s %s%s."), T.bFamily ? TEXT("") : TEXT("A friend: "), *T.Name, *T.Relation, *T.Where(), Since < 60 ? *FString::Printf(TEXT("; last word %d day%s ago"), Since, Since == 1 ? TEXT("") : TEXT("s")) : TEXT(""));
			if (T.Kind == ECrewTiePlace::Ship && F)
			{
				for (const FFleetPerson* P : F->TiedTo(T.Place, M->Id)) { if (P->Person.FullName() == T.Name) { const FFleetShip* S = F->Find(T.Place); Line += FString::Printf(TEXT(" Serving as %s, %s%s."), *P->Person.Styled(), *P->Person.Posting, S ? *FString::Printf(TEXT("; the ship is %s"), *S->TaskText()) : TEXT("")); } }
			}
			PutPoint(Line, T.bFamily ? Lcars::Peach : Lcars::Lilac);
		}
	}
	if (M->Memories.Num() > 0)
	{
		PutHeading(TEXT("On their mind"));
		TArray<FCrewMemory> Mem = M->Memories;
		Mem.Sort([](const FCrewMemory& A, const FCrewMemory& B) { return FMath::Abs(A.Weight) > FMath::Abs(B.Weight); });
		for (int32 i = 0; i < Mem.Num() && i < 6; ++i) { PutPoint(FString::Printf(TEXT("%s (%+.0f)%s"), *Mem[i].Text, Mem[i].Weight * 100.f, Mem[i].bPermanent ? TEXT(", for good") : TEXT("")), Mem[i].Weight < 0.f ? Lcars::Salmon : Lcars::Green); }
	}
	if (M->History.Num() > 0)
	{
		PutHeading(TEXT("Their service"));
		const int32 From = FMath::Max(0, M->History.Num() - 24);
		for (int32 i = M->History.Num() - 1; i >= From; --i)
		{
			const FCrewEvent& E = M->History[i];
			SlonkProse::FEntry Line; Line.When = FString::Printf(TEXT("%.1f"), E.Stardate); Line.Body = E.Text; Line.Mark = E.bMilestone ? SlonkProse::EMark::Done : SlonkProse::EMark::None;
			Put(Reading, Lcars::Entry(WidgetTree, Line, Names, i == From));
		}
	}
}

void UCrewPanel::PutAction(const FString& Label, const FString& Price, const FLinearColor& Color, TFunction<bool(UCrewRosterSubsystem&, FString&)> Do)
{
	Put(Aside, MakeChoice(Label, Price, Color, false, [this, ApplyChoice = MoveTemp(Do)]()
	{
		UCrewRosterSubsystem* R = Roster(); if (!R || SelectedId < 0) { return; }
		FString Reply; bCameWell = ApplyChoice(*R, Reply);
		Came = Reply; CameTo = SelectedId; Say(Reply, bCameWell, 8.f);
	}), 0.f, 6.f);
}

void UCrewPanel::FillAside()
{
	const UCrewRosterSubsystem* R = Roster(); const FCrewMember* M = R ? R->Find(SelectedId) : nullptr;
	if (!M) { return; }
	const int32 Id = SelectedId;
	if (Show == Reactions)
	{
		const auto& View = M->Reaction;
		PutHeading(TEXT("Private debrief"), AsideTop);
		if (!M->IsFit()) { PutPara(TEXT("Unavailable for a conversation."), Lcars::Dim, Aside); return; }
		if (!View.Recommendation.IsEmpty())
		{
			PutPara(TEXT("For next time"), Lcars::Peach, Aside);
			PutPara(View.Recommendation, Lcars::Ink, Aside);
		}
		if (View.FollowUp.IsEmpty())
		{
			const int32 Sequence = View.Sequence;
			Put(Aside, MakeChoice(TEXT("Hear them out"), TEXT("once"), Lcars::Gold, false, [this, Id, Sequence]()
			{
				FString Reply;
				if (DisplayedMember == Id && DisplayedDecision == Sequence && !DiscussSelected(Reply)) { Say(Reply, false, 4.f); }
			}), 0.f, 8.f);
			PutPara(TEXT("Listen privately. This can ease strain and recover some lost trust."), Lcars::Dim, Aside, 15.f);
		}
		else
		{
			PutPara(TEXT("Conversation recorded"), Lcars::Green, Aside);
			if (M->Captain.Pending != ECrewAdvice::None)
			{
				PutPara(M->Captain.Request(), Lcars::Gold, Aside, 15.f);
			}
			else if (!M->Captain.LastResult.IsEmpty()) { PutPara(M->Captain.LastResult, Lcars::Sky, Aside, 15.f); }
			Put(Aside, MakeChoice(TEXT("Command history"), TEXT("view"), Lcars::Periwinkle, false,
				[this]() { ShowPage(Relationships); }), 2.f, 6.f);
		}
		if (const auto* S = GetShip(); S && S->Systems)
		{
			PutHeading(TEXT("Current engineering advice"), AsideFoot);
			PutPara(S->Systems->EngineeringAdvice(), Lcars::Sky, AsideFoot, 15.f);
		}
		return;
	}
	Put(AsideTop, Lcars::MakeText(WidgetTree, TEXT("The captain's hand"), 15.f, Lcars::Peach, false, true), 4.f, 8.f);
	PutAction(TEXT("Commend"), TEXT("on the record"), Lcars::Gold, [Id](UCrewRosterSubsystem& Of, FString& Reply) { return Of.Commend(Id, FString(), Reply); });
	PutAction(TEXT("Promote"), TEXT("a rank"), Lcars::Peach, [Id](UCrewRosterSubsystem& Of, FString& Reply) { return Of.Promote(Id, Reply); });
	PutAction(TEXT("Talk: Listen"), TEXT("in person"), Lcars::Periwinkle, [Id](UCrewRosterSubsystem& Of, FString& Reply) { return Of.Talk(Id, TEXT("listen"), Reply); });
	PutAction(TEXT("Talk: Encourage"), TEXT("in person"), Lcars::Periwinkle, [Id](UCrewRosterSubsystem& Of, FString& Reply) { return Of.Talk(Id, TEXT("encourage"), Reply); });
	PutAction(TEXT("Leave: 3 days"), TEXT("off watch"), Lcars::Sky, [Id](UCrewRosterSubsystem& Of, FString& Reply) { return Of.GrantLeave(Id, 3, Reply); });
	PutAction(TEXT("Reprimand"), TEXT("on the record"), Lcars::Salmon, [Id](UCrewRosterSubsystem& Of, FString& Reply) { return Of.Reprimand(Id, FString(), Reply); });
	for (int32 i = 0; i < Crowd(); ++i) { Put(Aside, MakeChoice(FString::Printf(TEXT("A spare action, number %d"), i + 1), TEXT("spare"), Lcars::Lilac, false, []() {}), 0.f, 6.f); }
	if (CameTo == SelectedId && !Came.IsEmpty()) { Put(AsideFoot, Lcars::Point(WidgetTree, SlonkProse::Marked(Came, Names), bCameWell ? Lcars::Green : Lcars::Salmon, 14.f), 12.f, 0.f); }
	Put(AsideFoot, Lcars::Heading(WidgetTree, TEXT("Their record")), 14.f, 4.f);
	AddRow(AsideFoot, TEXT("Joined"), FString::Printf(TEXT("%.1f"), M->Service.JoinedStardate));
	AddRow(AsideFoot, TEXT("Missions"), FString::FromInt(M->Service.Missions));
	AddRow(AsideFoot, TEXT("Commendations"), FString::FromInt(M->Service.Commendations));
	AddRow(AsideFoot, TEXT("Reprimands"), FString::FromInt(M->Service.Reprimands));
	AddRow(AsideFoot, TEXT("Wounds"), FString::FromInt(M->Service.Wounds));
}
