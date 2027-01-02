// Slonk - exploration: the catalogue of uncharted stars, revealed on the approach and charted on arrival; the
// sector's events; the peoples met.

#include "Exploration.h"
#include "Civilization.h"
#include "Hand.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "StarBody.h"
#include "PlanetBody.h"
#include "SpaceWeather.h"
#include "ScienceLog.h"
#include "ScienceScannerComponent.h"
#include "CrewRoster.h"
#include "SlonkGameMode.h"
#include "Frontier.h"

const TCHAR* UExplorationSubsystem::SlotName = TEXT("Exploration");

void UExplorationSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Rng.Initialize((int32)(FDateTime::Now().GetTicks() % 1000003));
	Load();
}

UExplorationSubsystem* UExplorationSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UGameInstance* GI = W ? W->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UExplorationSubsystem>() : nullptr;
}

void UExplorationSubsystem::InitForTest(UMissionSubsystem* InMissions, UFrontierSubsystem* InFrontier)
{
	bNoDisk = true; MissionsOverride = InMissions; FrontierOverride = InFrontier;
	Rng.Initialize(13);
	Catalogue = MakeFullCatalogue(CatalogueSeed, CatalogueCount);
	Contacts.Reset();
}

FString UExplorationSubsystem::StateName(EChartState S)
{
	static const TCHAR* N[] = { TEXT("Unknown"), TEXT("Charted"), TEXT("Surveyed") };
	return (int32)S < (int32)EChartState::Count ? N[(int32)S] : TEXT("-");
}

// ---- the catalogue ------------------------------------------------------------------------------

TArray<FCatalogueEntry> UExplorationSubsystem::MakeCatalogue(int32 Seed, int32 Count)
{
	// The three charted neighbours, so no catalogue star sits on top of one.
	struct FKnown { float RA, Dec, Ly; };
	static const FKnown Known[] = { { 14.66f, -60.83f, 4.37f }, { 17.96f, 4.69f, 5.96f }, { 6.75f, -16.72f, 8.6f } };
	FRandomStream R(Seed);
	TArray<FCatalogueEntry> Out;
	TSet<FString> UsedNames; TSet<int32> UsedNumbers;
	TArray<FVector> Placed;
	for (const FKnown& K : Known) { Placed.Add(AStarSystem::DirectionFromSky(K.RA, K.Dec) * (double)K.Ly); }
	for (int32 i = 0; i < Count; ++i)
	{
		FCatalogueEntry E;
		// A bearing and a distance apart from everything placed: at least a light-year and a half.
		for (int32 Attempt = 0; Attempt < 200; ++Attempt)
		{
			E.Spec.RightAscensionHours = R.FRandRange(0.f, 24.f);
			E.Spec.DeclinationDeg = FMath::RadiansToDegrees(FMath::Asin(R.FRandRange(-0.92f, 0.92f)));   // even over the sky
			E.Spec.DistanceLy = 6.f + 24.f * FMath::Pow(R.FRand(), 1.2f);
			const FVector P = AStarSystem::DirectionFromSky(E.Spec.RightAscensionHours, E.Spec.DeclinationDeg) * (double)E.Spec.DistanceLy;
			bool bClear = true; for (const FVector& Q : Placed) { if (FVector::Dist(P, Q) < 1.5) { bClear = false; break; } }
			if (bClear) { Placed.Add(P); break; }
		}
		// Red dwarfs most common, white stars rare; a companion one in four.
		const float C = R.FRand();
		E.Spec.StarClass = C < 0.4f ? EStarClass::M : C < 0.65f ? EStarClass::K : C < 0.85f ? EStarClass::G : C < 0.95f ? EStarClass::F : EStarClass::A;
		if (R.FRand() < 0.25f)
		{
			const float D = R.FRand();
			E.Spec.CompanionClass = D < 0.5f ? EStarClass::M : D < 0.8f ? EStarClass::K : EStarClass::WhiteDwarf;
			E.Spec.CompanionSeparationAU = R.FRandRange(15.f, 40.f);
		}
		int32 Number = 0; do { Number = R.RandRange(1000, 9999); } while (UsedNumbers.Contains(Number));
		UsedNumbers.Add(Number);
		E.Designation = FString::Printf(TEXT("UFC %d"), Number);
		E.Spec.Name = E.Designation;
		E.Spec.Seed = Number * 31 + i;
		E.Spec.bStarOnly = true; E.Spec.bPopulate = false;
		FString Proper = AStarSystem::GenerateWorldName(R, UsedNames);
		Proper.RemoveFromEnd(TEXT(" Prime"));
		E.ProperName = Proper;
		E.bHasBeacon = R.FRand() < 0.34f;
		Out.Add(E);
	}
	return Out;
}

TArray<FCatalogueEntry> UExplorationSubsystem::MakeRemarkable(int32 Seed, const TArray<FCatalogueEntry>& Ordinary)
{
	FRandomStream R((int32)HashCombine((uint32)Seed, 0x510e527fu));
	struct FKnown { float RA, Dec, Ly; };
	static const FKnown Known[] = { { 14.66f, -60.83f, 4.37f }, { 17.96f, 4.69f, 5.96f }, { 6.75f, -16.72f, 8.6f } };
	TSet<FString> UsedNames; TSet<int32> UsedNumbers;
	TArray<FVector> Placed;
	for (const FKnown& K : Known) { Placed.Add(AStarSystem::DirectionFromSky(K.RA, K.Dec) * (double)K.Ly); }
	for (const FCatalogueEntry& O : Ordinary)
	{
		Placed.Add(AStarSystem::DirectionFromSky(O.Spec.RightAscensionHours, O.Spec.DeclinationDeg) * (double)O.Spec.DistanceLy);
		UsedNames.Add(O.ProperName); UsedNames.Add(O.ProperName + TEXT(" Prime"));
		const FString Digits = O.Designation.RightChop(4);
		if (Digits.IsNumeric()) { UsedNumbers.Add(FCString::Atoi(*Digits)); }
	}
	// A young star, a T Tauri star or (one time in three) a Herbig star; a white dwarf in its shells; a close pair; a
	// black hole (its worlds made as a red dwarf's would be: close in, and cold).
	const EStellarKind Kinds[] = { EStellarKind::YoungTTauri, EStellarKind::PlanetaryNebula, EStellarKind::ClosePair, EStellarKind::BlackHole };
	TArray<FCatalogueEntry> Out;
	for (int32 k = 0; k < UE_ARRAY_COUNT(Kinds); ++k)
	{
		FCatalogueEntry E;
		// Farther out than most (they are the sector's sights), apart from everything placed.
		for (int32 Attempt = 0; Attempt < 200; ++Attempt)
		{
			E.Spec.RightAscensionHours = R.FRandRange(0.f, 24.f);
			E.Spec.DeclinationDeg = FMath::RadiansToDegrees(FMath::Asin(R.FRandRange(-0.92f, 0.92f)));
			E.Spec.DistanceLy = R.FRandRange(12.f, 28.f);
			const FVector P = AStarSystem::DirectionFromSky(E.Spec.RightAscensionHours, E.Spec.DeclinationDeg) * (double)E.Spec.DistanceLy;
			bool bClear = true; for (const FVector& Q : Placed) { if (FVector::Dist(P, Q) < 1.5) { bClear = false; break; } }
			if (bClear) { Placed.Add(P); break; }
		}
		E.Spec.Kind = Kinds[k];
		if (E.Spec.Kind == EStellarKind::YoungTTauri)
		{
			const bool bHerbig = R.FRand() < 1.f / 3.f;
			E.Spec.Kind = bHerbig ? EStellarKind::YoungHerbig : EStellarKind::YoungTTauri;
			E.Spec.StarClass = bHerbig ? (R.FRand() < 0.5f ? EStarClass::A : EStarClass::F) : (R.FRand() < 0.5f ? EStarClass::K : EStarClass::M);
		}
		else if (E.Spec.Kind == EStellarKind::ClosePair)
		{
			// An orange or yellow star giving its gas to a white dwarf (the separation is set by the donor's size).
			E.Spec.StarClass = R.FRand() < 0.6f ? EStarClass::K : EStarClass::G;
			E.Spec.CompanionClass = EStarClass::WhiteDwarf;
			E.Spec.CompanionSeparationAU = 0.01f;
		}
		else if (E.Spec.Kind == EStellarKind::BlackHole) { E.Spec.StarClass = EStarClass::M; }
		else { E.Spec.StarClass = EStarClass::WhiteDwarf; }
		int32 Number = 0; do { Number = R.RandRange(1000, 9999); } while (UsedNumbers.Contains(Number));
		UsedNumbers.Add(Number);
		E.Designation = FString::Printf(TEXT("UFC %d"), Number);
		E.Spec.Name = E.Designation;
		E.Spec.Seed = Number * 31 + Ordinary.Num() + k;
		E.Spec.bStarOnly = true; E.Spec.bPopulate = false;
		FString Proper = AStarSystem::GenerateWorldName(R, UsedNames);
		Proper.RemoveFromEnd(TEXT(" Prime"));
		E.ProperName = Proper;
		E.bHasBeacon = R.FRand() < 0.34f;
		Out.Add(E);
	}
	return Out;
}

TArray<FCatalogueEntry> UExplorationSubsystem::MakeFullCatalogue(int32 Seed, int32 Count)
{
	TArray<FCatalogueEntry> Out = MakeCatalogue(Seed, Count);
	Out.Append(MakeRemarkable(Seed, Out));
	return Out;
}

void UExplorationSubsystem::Load()
{
	Catalogue.Reset(); Contacts.Reset();
	if (UGameplayStatics::DoesSaveGameExist(SlotName, 0))
	{
		if (const USlonkExplorationSaveGame* S = Cast<USlonkExplorationSaveGame>(UGameplayStatics::LoadGameFromSlot(SlotName, 0)))
		{
			Catalogue = S->Catalogue; Contacts = S->Contacts;
		}
	}
	{
		// A catalogue saved before it had all of its remarkable stars keeps its charts and has the rest added; one
		// that is not this catalogue's beginning is made anew.
		const TArray<FCatalogueEntry> Full = MakeFullCatalogue(CatalogueSeed, CatalogueCount);
		bool bPrefix = Catalogue.Num() >= CatalogueCount && Catalogue.Num() <= Full.Num();
		for (int32 i = 0; bPrefix && i < Catalogue.Num(); ++i) { bPrefix = Catalogue[i].Designation == Full[i].Designation; }
		if (!bPrefix) { Catalogue = Full; }
		else { for (int32 i = Catalogue.Num(); i < Full.Num(); ++i) { Catalogue.Add(Full[i]); } }
	}
	UE_LOG(LogTemp, Log, TEXT("Exploration: %d stars in the catalogue, %d charted, %d peoples met"), Catalogue.Num(), CountCharted(), Contacts.Num());
	++Revision;
}

void UExplorationSubsystem::Save()
{
	++Revision;
	if (bNoDisk) { return; }
	USlonkExplorationSaveGame* S = Cast<USlonkExplorationSaveGame>(UGameplayStatics::CreateSaveGameObject(USlonkExplorationSaveGame::StaticClass()));
	if (!S) { return; }
	S->Catalogue = Catalogue; S->Contacts = Contacts;
	UGameplayStatics::SaveGameToSlot(S, SlotName, 0);
}

void UExplorationSubsystem::Reset()
{
	// The names given go back to the catalogue numbers everywhere they went (the missions' targets, the science
	// log's records, the stars and worlds in the sky) before the catalogue is made anew; the stars lose their
	// worlds only with a new session.
	for (FCatalogueEntry& E : Catalogue) { if (!E.GivenName.IsEmpty()) { ApplyRename(E, E.GivenName, E.Designation); } }
	Catalogue = MakeFullCatalogue(CatalogueSeed, CatalogueCount); Contacts.Reset();
	for (FCatalogueEntry& E : Catalogue) { if (AStarSystem* S = SystemOf(E)) { S->bCharted = false; } }
	Save();
}

void UExplorationSubsystem::ApplyRename(FCatalogueEntry& E, const FString& OldName, const FString& New)
{
	const FString Old = OldName;   // a copy: Reset passes the entry's own given name, cleared on the next line
	if (Old.IsEmpty() || New.IsEmpty() || Old == New) { return; }
	E.GivenName = New == E.Designation ? FString() : New;
	if (AStarSystem* S = SystemOf(E)) { S->RenameSystem(New); }
	// The lit world the sensors noted carries the system's name too, and the lists of its worlds.
	auto Follow = [&](FString& W) { if (W.StartsWith(Old + TEXT(" "))) { W = New + W.RightChop(Old.Len()); } };
	Follow(E.PreWarpWorld);
	for (FString& W : E.SolidWorlds) { Follow(W); }
	for (FString& W : E.HabitableWorlds) { Follow(W); }
	for (FString& W : E.LitWorlds) { Follow(W); }
	for (FPeopleThere& P : E.Peoples) { Follow(P.World); }
	if (UFrontierSubsystem* F = GetGameInstance() ? GetGameInstance()->GetSubsystem<UFrontierSubsystem>() : nullptr) { F->RenameSystem(Old, New); }
	if (FrontierOverride.IsValid()) { FrontierOverride->RenameSystem(Old, New); }
	if (UScienceLogSubsystem* L = GetGameInstance() ? GetGameInstance()->GetSubsystem<UScienceLogSubsystem>() : nullptr) { L->RenameSystem(Old, New); }
	if (UMissionSubsystem* M = Missions()) { M->RenameTarget(Old, New); }
	// (And a people known only by their world's name, by the name it has now.)
	Follow(E.Contact);
	for (FContactRecord& C : Contacts) { if (C.System == Old) { C.System = New; } Follow(C.Species); }
}

const FCatalogueEntry* UExplorationSubsystem::Find(const FString& NameOrDesignation) const
{
	for (const FCatalogueEntry& E : Catalogue) { if (E.Designation == NameOrDesignation || (!E.GivenName.IsEmpty() && E.GivenName == NameOrDesignation)) { return &E; } }
	return nullptr;
}

const FCatalogueEntry* UExplorationSubsystem::EntryForWorld(const FString& World) const
{
	for (const FCatalogueEntry& E : Catalogue)
	{
		if (E.SolidWorlds.Contains(World) || E.HabitableWorlds.Contains(World) || E.IsLit(World)) { return &E; }
		if (E.State != EChartState::Unknown && World.StartsWith(E.Name() + TEXT(" "))) { return &E; }
	}
	return nullptr;
}

void UExplorationSubsystem::SetWorldsForTest(const FString& NameOrDesignation, const TArray<FString>& Solid, const TArray<FString>& Habitable, const FString& PreWarp, const TArray<FString>& Lit)
{
	if (FCatalogueEntry* E = FindMutable(NameOrDesignation))
	{
		E->SolidWorlds = Solid; E->HabitableWorlds = Habitable; E->PreWarpWorld = PreWarp; E->Worlds = Solid.Num();
		E->LitWorlds = Lit; if (!PreWarp.IsEmpty()) { E->LitWorlds.AddUnique(PreWarp); }
	}
}

FCatalogueEntry* UExplorationSubsystem::FindMutable(const FString& NameOrDesignation)
{
	for (FCatalogueEntry& E : Catalogue) { if (E.Designation == NameOrDesignation || (!E.GivenName.IsEmpty() && E.GivenName == NameOrDesignation)) { return &E; } }
	return nullptr;
}

int32 UExplorationSubsystem::CountCharted() const
{
	int32 N = 0; for (const FCatalogueEntry& E : Catalogue) { if (E.State != EChartState::Unknown) { ++N; } } return N;
}

FVector UExplorationSubsystem::StarLocation(const FCatalogueEntry& E) const
{
	if (const AStarSystem* S = SystemOf(E)) { return S->GetStarLocation(); }
	return AStarSystem::DirectionFromSky(E.Spec.RightAscensionHours, E.Spec.DeclinationDeg) * ((double)E.Spec.DistanceLy * AStarSystem::LightYearCm);
}

const FCatalogueEntry* UExplorationSubsystem::PickUnknown(FRandomStream& R, bool bNearest) const
{
	TArray<const FCatalogueEntry*> Unknown;
	for (const FCatalogueEntry& E : Catalogue) { if (E.State == EChartState::Unknown) { Unknown.Add(&E); } }
	if (Unknown.Num() == 0) { return nullptr; }
	const FVector Here = Last.Location;
	Unknown.Sort([&](const FCatalogueEntry& A, const FCatalogueEntry& B) { return FVector::DistSquared(StarLocation(A), Here) < FVector::DistSquared(StarLocation(B), Here); });
	if (bNearest) { return Unknown[0]; }
	return Unknown[R.RandRange(0, FMath::Min(Unknown.Num(), 4) - 1)];
}

AStarSystem* UExplorationSubsystem::SystemOf(const FCatalogueEntry& E) const
{
	if (const TWeakObjectPtr<AStarSystem>* P = Systems.Find(E.Designation)) { return P->Get(); }
	return nullptr;
}

UMissionSubsystem* UExplorationSubsystem::Missions() const
{
	if (MissionsOverride.IsValid()) { return MissionsOverride.Get(); }
	return GetGameInstance() ? GetGameInstance()->GetSubsystem<UMissionSubsystem>() : nullptr;
}

void UExplorationSubsystem::Report(const FString& Text, const FLinearColor& Color, ECrewDepartment From)
{
	FCrewReport R; R.From = From; R.Text = Text; R.Color = Color;
	Reports.Add(R);
	UE_LOG(LogTemp, Log, TEXT("Exploration: %s"), *Text);
}

// ---- the stars in the world ----------------------------------------------------------------------

void UExplorationSubsystem::SpawnStars(UWorld* World, const FVector& HomeStarLocation)
{
	if (!World) { return; }
	Systems.Reset();
	for (FCatalogueEntry& E : Catalogue)
	{
		FStarSystemSpec Spec = E.Spec;
		Spec.Name = E.Name();
		Spec.bStarOnly = true; Spec.bPopulate = false;
		AStarSystem* S = AStarSystem::Generate(World, Spec, HomeStarLocation);
		if (!S) { continue; }
		S->bCharted = E.State != EChartState::Unknown;
		Systems.Add(E.Designation, S);
	}
	// A charted system has its worlds from the start (the ship may be coming back to one), and the chart its lists of them.
	for (FCatalogueEntry& E : Catalogue) { if (E.State != EChartState::Unknown) { Reveal(E.Designation); } }
	UE_LOG(LogTemp, Log, TEXT("Exploration: %d catalogue stars in the sky"), Systems.Num());
}

/** How heavy a star of a class is, beside ours. */
static double SunsOf(EStarClass C)
{
	switch (C) { case EStarClass::M: return 0.3; case EStarClass::K: return 0.75; case EStarClass::G: return 1.0; case EStarClass::F: return 1.3; case EStarClass::A: return 2.0; case EStarClass::WhiteDwarf: return 0.6; default: return 1.0; }
}

bool UExplorationSubsystem::Reveal(const FString& Designation)
{
	FCatalogueEntry* E = FindMutable(Designation);
	AStarSystem* S = E ? SystemOf(*E) : nullptr;
	if (!E || !S) { return false; }
	if (!S->bRevealed)
	{
		S->Reveal();
		// Revealed after the start: the moons and the nebula the start passes would have given its giants.
		if (ASlonkGameMode* GM = S->GetWorld() ? Cast<ASlonkGameMode>(S->GetWorld()->GetAuthGameMode()) : nullptr) { GM->DressSystem(S); }
	}
	// What the sensors count, kept for the chart: the worlds, the lit one, and which have ground (the habitable
	// first, for whoever would settle there).
	int32 Worlds = 0; FString PreWarp;
	TArray<FString> Habitable, Solid, Other, Lit;
	TArray<FPeopleThere> Peoples;
	for (const APlanetBody* P : S->Planets)
	{
		if (!P || P->IsMoon()) { continue; }
		++Worlds;
		// Someone's world, lit or not (a stone-age people has no lights); the first of a people who have not left it
		// is the pre-warp world (a world lit with no people of its own, hand-styled, counts as one, as it did).
		if (P->IsInhabited())
		{
			Lit.Add(P->GetDisplayName());
			if (P->HasNatives())
			{
				// (Round whichever of two suns it is the nearer to; round both of a close pair.)
				const FVector At = P->GetActorLocation();
				const double Far = FVector::Dist(At, S->GetStarLocation()), Second = S->Companion ? FVector::Dist(At, S->Companion->GetActorLocation()) : Far;
				const bool bClose = AStarSystem::StellarKindFor(E->Spec) == EStellarKind::ClosePair;
				const double Suns = Second < Far && !bClose ? SunsOf(E->Spec.CompanionClass) : SunsOf(E->Spec.StarClass) + (bClose ? SunsOf(E->Spec.CompanionClass) : 0.0);
				FPeopleThere& There = Peoples.AddDefaulted_GetRef();
				There.World = P->GetDisplayName(); There.Species = P->GetPeople().Species; There.Age = (int32)P->GetPeople().Age; There.YearDays = SlonkHand::YearDays((bClose ? Far : FMath::Min(Far, Second)) / AStarSystem::AuCm, Suns);
			}
			const bool bPreWarp = P->HasNatives() ? P->GetPeople().Age < ETechAge::Starfaring : true;
			if (bPreWarp && PreWarp.IsEmpty()) { PreWarp = P->GetDisplayName(); }
		}
		if (!P->HasSolidSurface()) { continue; }
		const EPlanetArchetype A = P->ResolvedArchetype;
		// (A gone people's world is a grave and a find: nobody founds a colony on it.)
		if (!P->IsGlassed() && (A == EPlanetArchetype::Terrestrial || A == EPlanetArchetype::Ocean)) { Habitable.Add(P->GetDisplayName()); }
		else if (A == EPlanetArchetype::Desert || A == EPlanetArchetype::Mars) { Solid.Add(P->GetDisplayName()); }
		else { Other.Add(P->GetDisplayName()); }
	}
	E->Worlds = Worlds; E->PreWarpWorld = PreWarp; E->LitWorlds = Lit;
	E->Peoples = Peoples; E->bPeoplesCounted = true;
	E->HabitableWorlds = Habitable;
	E->SolidWorlds = Habitable; E->SolidWorlds.Append(Solid); E->SolidWorlds.Append(Other);
	return true;
}

TArray<FPeopleThere> UExplorationSubsystem::PeoplesAt(const FString& NameOrDesignation)
{
	const FCatalogueEntry* E = Find(NameOrDesignation);
	if (!E) { return {}; }
	if (!E->bPeoplesCounted)
	{
		const FString D = E->Designation; const FCatalogueEntry Was = *E;
		if (!Reveal(D)) { return {}; }
		// (Nobody of ours has been there, and nobody has said what there is: that is not in the chart yet.)
		if (FCatalogueEntry* Now = FindMutable(D); Now && Was.State == EChartState::Unknown && Was.Worlds == 0)
		{
			Now->Worlds = 0; Now->PreWarpWorld = Was.PreWarpWorld; Now->LitWorlds = Was.LitWorlds; Now->HabitableWorlds = Was.HabitableWorlds; Now->SolidWorlds = Was.SolidWorlds;
		}
		E = Find(D); Save();
	}
	return E ? E->Peoples : TArray<FPeopleThere>();
}

void UExplorationSubsystem::SetPeoplesForTest(const FString& NameOrDesignation, const TArray<FPeopleThere>& Peoples)
{
	if (FCatalogueEntry* E = FindMutable(NameOrDesignation)) { E->Peoples = Peoples; E->bPeoplesCounted = true; }
}

FString UExplorationSubsystem::ToldOf(const FString& Designation)
{
	if (!Reveal(Designation)) { return FString(); }
	const FCatalogueEntry* E = Find(Designation);
	if (!E) { return FString(); }
	FString T = FString::Printf(TEXT("There %s %d %s at %s, %.1f light-years out"), E->Worlds == 1 ? TEXT("is") : TEXT("are"), E->Worlds, E->Worlds == 1 ? TEXT("world") : TEXT("worlds"), *E->Name(), E->Spec.DistanceLy);
	T += !E->PreWarpWorld.IsEmpty() ? FString::Printf(TEXT(", and a people on %s who have not left it."), *E->PreWarpWorld) : E->LitWorlds.Num() > 0 ? FString(TEXT(", and somebody there already."))
		: E->HabitableWorlds.Num() > 0 ? FString::Printf(TEXT(", and %s could be lived on."), *E->HabitableWorlds[0]) : FString(TEXT(", and nowhere there to live."));
	Save();
	return T;
}

void UExplorationSubsystem::AdvanceSeconds(float RealSeconds, const FMissionShipState& Ship)
{
	Last = Ship;
	StarSaidFor -= RealSeconds;
	ScanTimer -= RealSeconds;
	if (ScanTimer > 0.f) { return; }
	ScanTimer = 2.f;
	WatchTheStar(Ship);
	for (FCatalogueEntry& E : Catalogue)
	{
		AStarSystem* S = SystemOf(E);
		if (!S) { continue; }
		// (Or its worlds are there already, and only not in the chart.)
		if ((!S->bRevealed || E.Worlds == 0) && FVector::Dist(S->GetStarLocation(), Ship.Location) < RevealCm) { Reveal(E.Designation); }
	}
	// Arrival: the system the ship is in is one of the catalogue's. The chart is made on entry (sixteen hundred AU
	// out, still at warp); what the sector holds is raised once she has dropped out, so a hull is spawned where she
	// is and not where she was.
	if (FCatalogueEntry* E = FindMutable(Ship.SystemName))
	{
		if (E->State == EChartState::Unknown) { Chart(E->Designation, false); }
		// The science log's survey of the system, by whatever name it carries, completes the chart.
		if (E->State == EChartState::Charted)
		{
			const UScienceLogSubsystem* L = GetGameInstance() ? GetGameInstance()->GetSubsystem<UScienceLogSubsystem>() : nullptr;
			if (L && L->IsSystemSurveyed(E->Name())) { MarkSurveyed(E->Designation); }
		}
		if (!Ship.bAtWarp && HasPendingEvents(*E)) { RollEvents(*E); }
		// And a world of its whose cities were burned, once whoever lives here has been seen to.
		else if (const AStarSystem* S = Ship.bAtWarp ? nullptr : SystemOf(*E))
		{
			if (UMissionSubsystem* M = Missions(); M && !M->IsDevQuiet() && !M->IsArkBy(E->Name()) && !M->IsHandAt(E->Name())) { for (const APlanetBody* P : S->Planets) { if (P && P->IsGlassed() && M->RaiseInquest(P->GetDisplayName()) >= 0) { break; } } }
		}
	}
}

bool UExplorationSubsystem::Chart(const FString& NameOrDesignation, bool bRollEvents)
{
	FCatalogueEntry* E = FindMutable(NameOrDesignation);
	if (!E || E->State != EChartState::Unknown) { return false; }
	Reveal(E->Designation);
	if (AStarSystem* S = SystemOf(*E)) { S->bCharted = true; }
	UMissionSubsystem* M = Missions();
	// The first chart of the game carries the first contact, however long the roll waits for her to drop out of warp; and so does
	// the next one, where the ship was laid up in the middle of it.
	E->bContactGuaranteed = CountCharted() == 0;
	if (UMissionSubsystem* Board = Missions(); Board && Board->TakeLostContact()) { E->bContactGuaranteed = true; }
	E->State = EChartState::Charted;
	E->ChartedStardate = M ? M->Stardate() : 0.0;
	const FString StarWord = E->Spec.StarClass == EStarClass::M ? TEXT("a red dwarf") : E->Spec.StarClass == EStarClass::K ? TEXT("an orange star") : E->Spec.StarClass == EStarClass::G ? TEXT("a yellow star") : E->Spec.StarClass == EStarClass::F ? TEXT("a yellow-white star") : TEXT("a white star");
	FString T = FString::Printf(TEXT("Entering %s, Captain: %s%s, %d world%s. No one has been here. It is ours to chart."), *E->Designation, *StarWord, E->Spec.CompanionClass != EStarClass::None ? TEXT(" with a companion") : TEXT(""), E->Worlds, E->Worlds == 1 ? TEXT("") : TEXT("s"));
	if (!E->PreWarpWorld.IsEmpty()) { T += FString::Printf(TEXT(" And a people on %s, who have not left it."), *E->PreWarpWorld); }
	Report(T, FLinearColor(0.7f, 1.f, 0.8f));
	// The chart's worth: regard, science, and the crew's own sense of it.
	if (M) { M->AddStanding(10, FString::Printf(TEXT("%s charted"), *E->Designation)); }
	if (UScienceLogSubsystem* L = GetGameInstance() ? GetGameInstance()->GetSubsystem<UScienceLogSubsystem>() : nullptr) { L->AddReward(FString::Printf(TEXT("chart/%s"), *E->Designation), E->Designation, TEXT("System charted"), 150, TEXT("First Starfleet vessel in the system")); }
	if (UCrewRosterSubsystem* R = GetGameInstance() ? GetGameInstance()->GetSubsystem<UCrewRosterSubsystem>() : nullptr)
	{
		FCrewExperience X; X.Tag = TEXT("Discovery"); X.Intensity = 0.4f; X.Place = E->Designation; X.Text = FString::Printf(TEXT("First into %s"), *E->Designation);
		R->Experience(X);
	}
	if (bRollEvents) { RollEvents(*E); }
	Save();
	return true;
}

void UExplorationSubsystem::WatchTheStar(const FMissionShipState& Ship)
{
	UWorld* W = GetWorld();
	AStarSystem* Sys = W && !Ship.bAtWarp ? AStarSystem::Nearest(W, Ship.Location) : nullptr;
	// (Two hundred AU: past the last of any system's worlds, well short of the next star.)
	if (!Sys || FVector::Dist(Sys->GetStarLocation(), Ship.Location) > 200.0 * AStarSystem::AuCm) { Watched.Reset(); return; }
	const double Now = SlonkSpaceWeather::Now(this);
	// Come in from elsewhere, everything still on its way is news.
	const bool bArrived = Watched.Get() != Sys;
	const double From = bArrived ? -TNumericLimits<double>::Max() : FMath::Min(WatchedToS, Now);
	// (Or the calendar has gone back. A hop at warp from one of its worlds to another is no arrival: it has said what it had to.)
	if (SaidOf.Get() != Sys || Now < WatchedToS) { StarSaid.Reset(); }
	SaidOf = Sys; Watched = Sys; WatchedToS = Now;
	StarSaid.RemoveAll([Now](const TPair<FString, double>& S) { return S.Value < Now - 3600.0; });
	auto Said = [this](const FString& World, double ArrivesS) { return StarSaid.ContainsByPredicate([&](const TPair<FString, double>& S) { return S.Key == World && FMath::Abs(S.Value - ArrivesS) < 120.0; }); };
	const APlanetBody* At = nullptr; double AtD = TNumericLimits<double>::Max();
	for (const APlanetBody* P : Sys->Planets)
	{
		const double D = P ? FVector::Dist(P->GetActorLocation(), Ship.Location) : AtD;
		if (P && D < 30.0 * P->GetRadiusCm() && D < AtD) { AtD = D; At = P; }
	}
	const APlanetBody* Over = nullptr; const APlanetBody* Toward = nullptr;
	FWorldStorm Front, Coming;
	UMissionSubsystem* Board = Missions();
	bool bRaised = false;
	for (const APlanetBody* P : Sys->Planets)
	{
		if (!P || (P != At && (P->IsMoon() || !P->IsInhabited()))) { continue; }
		TArray<FWorldStorm> Storms;
		P->GetStorms(Storms);
		for (const FWorldStorm& S : Storms)
		{
			if (P == At && !bArrived && S.ArrivesS > From && S.ArrivesS <= Now && S.Strength >= SlonkSpaceWeather::StormFrom) { Over = P; Front = S; }
			// (The world she is at before the others, then the strongest.)
			// (Not one the board has sent, which has been told of there; and each of the others the once, one after another.)
			const bool bBoards = Board && Board->TellsOf(P->GetDisplayName(), S.ArrivesS);
			if (S.ArrivesS > Now && S.Strength >= 0.5f && !bBoards && !Said(P->GetDisplayName(), S.ArrivesS) && (!Toward || (P == At && Toward != At) || (Toward != At && S.Strength > Coming.Strength))) { Toward = P; Coming = S; }
			// One with people in the way of it and hours in hand is the captain's to do something about.
			if (Board && !bRaised && S.ArrivesS > Now && P->IsInhabited() && !P->IsMoon())
			{
				bRaised = Board->RaiseStorm(P->GetDisplayName(), S) >= 0;
				if (bRaised) { StarSaid.Emplace(P->GetDisplayName(), S.ArrivesS); }
			}
		}
	}
	const FLinearColor Amber(1.f, 0.85f, 0.5f);
	if (Over)
	{
		const FAuroraSpec& Au = Over->GetAurora();
		FString Lights;
		if (Au.bOn)
		{
			FAuroraNow N = SlonkAurora::At(Au, 0.0, Front.Strength);
			Lights = FString::Printf(TEXT(" There will be auroras down to %.0f degrees tonight."), FMath::Max(90.f - FMath::RadiansToDegrees(N.ColatNight + N.WidthNight), 0.f));
		}
		Report(FString::Printf(TEXT("The star's storm is on %s now, Captain%s.%s"), *Over->GetDisplayName(), Front.Strength > 0.7f ? TEXT(", and it is a great one") : TEXT(""), *Lights), Amber);
		StarSaidFor = 60.f;
	}
	else if (bRaised) { StarSaidFor = 180.f; }   // (said already, with the board)
	else if (Toward && StarSaidFor <= 0.f)
	{
		Report(FString::Printf(TEXT("The star has thrown off %s, Captain, %s ago. It reaches %s in %s."), Coming.Strength > 0.7f ? TEXT("a great storm") : TEXT("a storm"),
			*SlonkSpaceWeather::Say(Now - Coming.LeftS), *Toward->GetDisplayName(), *SlonkSpaceWeather::Say(Coming.ArrivesS - Now)), Amber);
		StarSaid.Emplace(Toward->GetDisplayName(), Coming.ArrivesS);
		StarSaidFor = 180.f;
	}
}

void UExplorationSubsystem::RollEvents(FCatalogueEntry& E)
{
	UMissionSubsystem* M = Missions();
	if (!M || M->IsDevQuiet() || M->IsInAFight()) { return; }   // (it keeps till the shooting is over)
	// One thing at a time: an encounter already open keeps the rest for the next visit.
	for (const FMission& X : M->GetMissions()) { if (UMissionSubsystem::IsInHand(X)) { return; } }
	if (M->IsArkBy(E.Name()) || M->IsHandAt(E.Name())) { return; }   // (nor is she who is about to be found here to be found in a crowd)
	// A first contact: always in the first system charted, then one in two.
	if (!E.bContactRolled)
	{
		E.bContactRolled = true;
		if (E.bContactGuaranteed || Rng.FRand() < 0.5f)
		{
			if (M->RaiseEvent(EMissionKind::FirstContact) >= 0) { Save(); return; }
		}
	}
	if (!E.bPreWarpRaised && !E.PreWarpWorld.IsEmpty())
	{
		E.bPreWarpRaised = true;
		if (M->RaiseEvent(EMissionKind::PreWarp) >= 0) { Save(); return; }
	}
	if (!E.bBeaconRaised && E.bHasBeacon)
	{
		E.bBeaconRaised = true;
		if (M->RaiseEvent(EMissionKind::Beacon) >= 0) { Save(); return; }
	}
	// Something was rolled and nothing raised: the flags are still worth keeping.
	Save();
}

bool UExplorationSubsystem::Name(const FString& NameOrDesignation, const FString& NewName, FString& OutReply)
{
	FCatalogueEntry* E = FindMutable(NameOrDesignation);
	if (!E) { OutReply = FString::Printf(TEXT("%s is not in the catalogue"), *NameOrDesignation); return false; }
	if (E->State == EChartState::Unknown) { OutReply = FString::Printf(TEXT("%s has not been charted; nobody names a star they have not seen"), *E->Designation); return false; }
	FString Want = NewName.TrimStartAndEnd();
	if (Want.IsEmpty()) { Want = E->ProperName; }
	if (Want.Len() > 24) { OutReply = TEXT("A name of twenty-four letters at most"); return false; }
	if (!IsNameFree(*E, Want)) { OutReply = FString::Printf(TEXT("%s is taken"), *Want); return false; }
	ApplyRename(*E, E->Name(), Want);
	Report(FString::Printf(TEXT("%s is entered in the chart as %s."), *E->Designation, *Want), FLinearColor(0.7f, 1.f, 0.8f), ECrewDepartment::Operations);
	OutReply = FString::Printf(TEXT("%s is now %s"), *E->Designation, *Want);
	Save();
	return true;
}

bool UExplorationSubsystem::IsNameFree(const FCatalogueEntry& E, const FString& Want) const
{
	// Not the scanner's word for nowhere, not another entry's, not a system already in the sky by any name.
	if (Want.Equals(TEXT("Deep space"), ESearchCase::IgnoreCase)) { return false; }
	for (const FCatalogueEntry& O : Catalogue) { if (&O != &E && (O.Designation.Equals(Want, ESearchCase::IgnoreCase) || O.GivenName.Equals(Want, ESearchCase::IgnoreCase))) { return false; } }
	if (UWorld* W = GetWorld())
	{
		const AStarSystem* Mine = SystemOf(E);
		for (TActorIterator<AStarSystem> It(W); It; ++It)
		{
			if (*It == Mine) { continue; }
			if (It->SystemName.Equals(Want, ESearchCase::IgnoreCase)) { return false; }
			if (It->Star && It->Star->StarName.Equals(Want, ESearchCase::IgnoreCase)) { return false; }
		}
	}
	return true;
}

void UExplorationSubsystem::MarkSurveyed(const FString& NameOrDesignation)
{
	FCatalogueEntry* E = FindMutable(NameOrDesignation);
	if (!E || E->State == EChartState::Surveyed) { return; }
	if (E->State == EChartState::Unknown) { Chart(E->Designation); }
	E->State = EChartState::Surveyed;
	Report(FString::Printf(TEXT("The survey of %s is complete, Captain. The chart can be filed."), *E->Name()), FLinearColor(0.7f, 1.f, 0.8f));
	Save();
}

// ---- the peoples ---------------------------------------------------------------------------------

FString UExplorationSubsystem::NewSpeciesName(FRandomStream& R) const
{
	TSet<FString> Used;
	for (const FContactRecord& C : Contacts) { Used.Add(C.Species); }
	if (UWorld* W = GetWorld()) { for (TActorIterator<APlanetBody> It(W); It; ++It) { if (It->HasNatives()) { Used.Add(It->GetPeople().Species); } } }
	for (int32 Attempt = 0; Attempt < 32; ++Attempt)
	{
		const FString Name = SlonkCivs::SpeciesName(R);
		if (!Used.Contains(Name)) { return Name; }
	}
	return FString::Printf(TEXT("People %d"), Contacts.Num() + 1);
}

const FCivilization* UExplorationSubsystem::NativesHere(const FString& World) const
{
	const FCatalogueEntry* E = Here();
	const AStarSystem* S = E ? SystemOf(*E) : nullptr;
	if (!S) { return nullptr; }
	for (const APlanetBody* P : S->Planets) { if (P && P->GetDisplayName() == World) { return P->HasNatives() ? &P->GetPeople() : nullptr; } }
	return nullptr;
}

const FCivilization* UExplorationSubsystem::SpacefarersHere(const FString& Species) const
{
	const FCatalogueEntry* E = Here();
	const AStarSystem* S = E ? SystemOf(*E) : nullptr;
	TArray<const FCivilization*> Peoples;
	if (S) { for (const APlanetBody* P : S->Planets) { if (P && P->HasNatives()) { Peoples.Add(&P->GetPeople()); } } }
	return PickSpacefarers(Peoples, Contacts, Species);
}

const FCivilization* UExplorationSubsystem::PickSpacefarers(const TArray<const FCivilization*>& Peoples, const TArray<FContactRecord>& Met, const FString& Species)
{
	const FCivilization* Of = nullptr;
	for (const FCivilization* C : Peoples)
	{
		if (!C || !C->bInhabited || C->bColonists || C->Age != ETechAge::Starfaring || C->Species.IsEmpty()) { continue; }
		if (!Species.IsEmpty() ? C->Species != Species : Met.ContainsByPredicate([C](const FContactRecord& M) { return M.Species == C->Species; })) { continue; }
		if (!Of || C->Species < Of->Species) { Of = C; }
	}
	return Of;
}

void UExplorationSubsystem::HaveMet(const FString& World)
{
	for (FCatalogueEntry& E : Catalogue) { if (E.PreWarpWorld == World && !E.bPreWarpRaised) { E.bPreWarpRaised = true; Save(); } }
}

void UExplorationSubsystem::RecordContact(const FString& Species, const FString& System, int32 Relation, const FString& Note)
{
	for (FContactRecord& C : Contacts) { if (C.Species == Species) { C.Relation = Relation; C.Note = Note; Save(); return; } }
	FContactRecord C; C.Species = Species; C.System = System; C.Relation = Relation; C.Note = Note;
	C.Stardate = Missions() ? Missions()->Stardate() : 0.0;
	Contacts.Add(C);
	if (FCatalogueEntry* E = FindMutable(System)) { E->Contact = Species; }
	Save();
}

const FContactRecord* UExplorationSubsystem::ContactWith(const FString& Species) const
{
	for (const FContactRecord& C : Contacts) { if (C.Species == Species) { return &C; } }
	return nullptr;
}

const FContactRecord* UExplorationSubsystem::ContactWith(const FString& Species, const FString& World) const
{
	const FContactRecord* C = Species.IsEmpty() ? nullptr : ContactWith(Species);
	return C ? C : ContactWith(FString::Printf(TEXT("%s people"), *World));
}
