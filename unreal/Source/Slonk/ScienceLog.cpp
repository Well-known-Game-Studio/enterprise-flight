// Slonk - the science log subsystem.

#include "ScienceLog.h"
#include "Kismet/GameplayStatics.h"

const TCHAR* UScienceLogSubsystem::SlotName = TEXT("ScienceLog");
TWeakObjectPtr<UScienceLogSubsystem> UScienceLogSubsystem::StandIn;
const TCHAR* UScienceLogSubsystem::SurveyLabel = TEXT("System survey");

namespace
{
	struct FRating { int32 Points; const TCHAR* Title; };
	// Starfleet Science ratings, lowest first.
	const FRating Ratings[] = {
		{ 0, TEXT("Field Researcher") },
		{ 500, TEXT("Surveyor") },
		{ 1500, TEXT("Senior Surveyor") },
		{ 3500, TEXT("Science Officer") },
		{ 7000, TEXT("Chief Science Officer") },
		{ 12000, TEXT("Science Fellow") },
		{ 20000, TEXT("Daystrom Fellow") },
	};
}

void UScienceLogSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Load();
}

const TCHAR* UScienceLogSubsystem::KindName(EScanKind Kind)
{
	switch (Kind)
	{
	case EScanKind::Star: return TEXT("Star");
	case EScanKind::Planet: return TEXT("Planet");
	case EScanKind::Moon: return TEXT("Moon");
	case EScanKind::Station: return TEXT("Station");
	case EScanKind::Ship: return TEXT("Ship");
	case EScanKind::Hostile: return TEXT("Hostile");
	case EScanKind::Belt: return TEXT("Belt");
	case EScanKind::Nebula: return TEXT("Nebula");
	case EScanKind::Surface: return TEXT("Surface");
	case EScanKind::Reward: return TEXT("Mission");
	case EScanKind::Find: return TEXT("Find");
	}
	return TEXT("?");
}

int32 UScienceLogSubsystem::BasePoints(EScanKind Kind)
{
	switch (Kind)
	{
	case EScanKind::Star: return 150;
	case EScanKind::Planet: return 120;
	case EScanKind::Moon: return 80;
	case EScanKind::Station: return 50;
	case EScanKind::Ship: return 40;
	case EScanKind::Hostile: return 100;
	case EScanKind::Belt: return 90;
	case EScanKind::Nebula: return 200;
	case EScanKind::Surface: return 180;
	case EScanKind::Reward: case EScanKind::Find: return 0;
	}
	return 0;
}

const FScanRecord* UScienceLogSubsystem::Find(const FString& Key) const
{
	return Records.FindByPredicate([&Key](const FScanRecord& R) { return R.Key == Key; });
}

int32 UScienceLogSubsystem::CountScanned(const TArray<FString>& Keys) const
{
	int32 N = 0;
	for (const FString& K : Keys) { if (IsScanned(K)) { ++N; } }
	return N;
}

int32 UScienceLogSubsystem::Add(FScanRecord& Record)
{
	if (FScanRecord* Old = Records.FindByPredicate([&Record](const FScanRecord& R) { return R.Key == Record.Key; }))
	{
		// Keep the original discovery and score, but refresh ship condition on a rescan. (Of a find, what an open look has to add to a
		// quiet one; and not the other way about.)
		if (Old->Kind == Record.Kind && Old->Facts != Record.Facts && (Record.Kind == EScanKind::Ship || Record.Kind == EScanKind::Hostile
			|| (Record.Kind == EScanKind::Find && Record.Facts.Num() >= Old->Facts.Num())))
		{
			Old->Facts = Record.Facts;
			Save();
		}
		Record.Points = 0; Record.Bonus = 0; Record.BonusNotes.Reset();
		Record.Discovery = Old->Discovery;
		return 0;
	}
	if (Record.Kind != EScanKind::Find) { Record.Points = BasePoints(Record.Kind); }
	const bool bFirstOfKind = !Records.ContainsByPredicate([&Record](const FScanRecord& R) { return R.Kind == Record.Kind && R.Label != SurveyLabel && !R.Key.StartsWith(TEXT("reading/")); });   // (what was done about one is no scan of it)
	if (bFirstOfKind)
	{
		Record.Bonus += FirstOfKindBonus;
		Record.BonusNotes.Add(FString::Printf(TEXT("first %s scanned +%d"), KindName(Record.Kind), FirstOfKindBonus));
	}
	Record.When = FDateTime::UtcNow();
	Records.Add(Record);
	Recount();
	Save();
	return Record.Total();
}

int32 UScienceLogSubsystem::AddReward(const FString& Key, const FString& System, const FString& Label, int32 Points, const FString& Note, EScanKind Kind)
{
	if (Points <= 0 || Find(Key)) { return 0; }
	FScanRecord R;
	R.Key = Key; R.System = System; R.Label = Label; R.Kind = Kind;
	R.Points = Points; R.Discovery = Note;
	R.When = FDateTime::UtcNow();
	Records.Add(R);
	Recount();
	Save();
	return Points;
}

int32 UScienceLogSubsystem::MarkSystemSurveyed(const FString& System)
{
	if (IsSystemSurveyed(System)) { return 0; }
	FScanRecord R;
	R.Key = MakeKey(System, SurveyLabel);
	R.System = System;
	R.Label = SurveyLabel;
	R.Kind = EScanKind::Star;
	R.Facts.Add(FString::Printf(TEXT("Every star and planet of %s catalogued"), *System));
	R.Bonus = SystemSurveyBonus;
	R.BonusNotes.Add(FString::Printf(TEXT("system survey complete +%d"), SystemSurveyBonus));
	R.When = FDateTime::UtcNow();
	Records.Add(R);
	Recount();
	Save();
	return SystemSurveyBonus;
}

FString UScienceLogSubsystem::RatingTitle() const
{
	const TCHAR* Title = Ratings[0].Title;
	for (const FRating& R : Ratings) { if (Total >= R.Points) { Title = R.Title; } }
	return Title;
}

int32 UScienceLogSubsystem::NextRatingPoints() const
{
	for (const FRating& R : Ratings) { if (Total < R.Points) { return R.Points; } }
	return 0;
}

void UScienceLogSubsystem::RenameSystem(const FString& OldName, const FString& NewName)
{
	if (OldName.IsEmpty() || NewName.IsEmpty() || OldName == NewName) { return; }
	int32 N = 0;
	for (FScanRecord& R : Records)
	{
		if (R.System != OldName) { continue; }
		// The star carries the system's name, its companion and its worlds the name with a suffix: all follow, and
		// a scan's key (system/label) with them, so the survey still counts them. A reward's own key stays.
		FString Label = R.Label;
		if (Label == OldName) { Label = NewName; }
		else if (Label.StartsWith(OldName + TEXT(" "))) { Label = NewName + Label.RightChop(OldName.Len()); }
		if (R.Key == MakeKey(OldName, R.Label)) { R.Key = MakeKey(NewName, Label); }
		R.System = NewName; R.Label = Label;
		++N;
	}
	if (N > 0) { Save(); }
}

void UScienceLogSubsystem::Reset()
{
	Records.Reset();
	Recount();
	if (bNoDisk) { return; }
	UGameplayStatics::DeleteGameInSlot(SlotName, 0);
	UE_LOG(LogTemp, Log, TEXT("Science log reset"));
}

void UScienceLogSubsystem::Recount()
{
	Total = 0;
	for (const FScanRecord& R : Records) { Total += R.Total(); }
}

void UScienceLogSubsystem::Load()
{
	Records.Reset();
	if (UGameplayStatics::DoesSaveGameExist(SlotName, 0))
	{
		if (const USlonkScienceSaveGame* Save = Cast<USlonkScienceSaveGame>(UGameplayStatics::LoadGameFromSlot(SlotName, 0)))
		{
			Records = Save->Records;
		}
	}
	Recount();
	UE_LOG(LogTemp, Log, TEXT("Science log: %d records, %d points, %s"), Records.Num(), Total, *RatingTitle());
}

void UScienceLogSubsystem::Save() const
{
	if (bNoDisk) { return; }
	USlonkScienceSaveGame* Save = Cast<USlonkScienceSaveGame>(UGameplayStatics::CreateSaveGameObject(USlonkScienceSaveGame::StaticClass()));
	if (!Save) { return; }
	Save->Records = Records;
	UGameplayStatics::SaveGameToSlot(Save, SlotName, 0);
}
