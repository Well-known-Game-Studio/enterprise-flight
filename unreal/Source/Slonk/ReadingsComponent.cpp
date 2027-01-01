#include "ReadingsComponent.h"
#include "AlienProbe.h"
#include "ContactWatch.h"
#include "CrewRoster.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ExplosionEffect.h"
#include "Exploration.h"
#include "Kismet/GameplayStatics.h"
#include "Landmarks.h"
#include "Missions.h"
#include "PlanetBody.h"
#include "PlanetTerrainComponent.h"
#include "ScienceLog.h"
#include "ScienceScannerComponent.h"
#include "ShuttlecraftPawn.h"
#include "SpaceVessel.h"
#include "SpaceTarget.h"
#include "SpaceTraffic.h"
#include "StarSystem.h"
#include "StarfleetProbe.h"
#include "StarshipMovementComponent.h"
#include "StarshipHUD.h"
#include "StarshipPawn.h"
#include "StarshipWeaponsComponent.h"
#include "TerrainScatter.h"
#include "VesselDesign.h"
#include "WarpDriveComponent.h"


AReadingMark::AReadingMark()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root")); RootComponent->SetMobility(EComponentMobility::Movable);
}

// ---------------------------------------------------------------------------------------------------------------------
// What became of them

const TCHAR* UReadingsSubsystem::SlotName = TEXT("Readings");
TWeakObjectPtr<UReadingsSubsystem> UReadingsSubsystem::StandIn;

void UReadingsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection); Collection.InitializeDependency<UCrewRosterSubsystem>();
	if (UGameplayStatics::DoesSaveGameExist(SlotName, 0)) { if (const USlonkReadingsSaveGame* S = Cast<USlonkReadingsSaveGame>(UGameplayStatics::LoadGameFromSlot(SlotName, 0))) { Known = S->Known; Count = S->Count; } }
}

UReadingsSubsystem* UReadingsSubsystem::Get(const UObject* Context)
{
	const UWorld* W = Context ? Context->GetWorld() : nullptr; const UGameInstance* GI = W ? W->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UReadingsSubsystem>() : StandIn.Get();
}

double UReadingsSubsystem::Stardate() const
{
	if (bNoDisk) { return TestStardate; }
	const UCrewRosterSubsystem* R = GetGameInstance() ? GetGameInstance()->GetSubsystem<UCrewRosterSubsystem>() : nullptr;
	return R ? R->GetStardate() : 8305.0;
}

void UReadingsSubsystem::Note(const FString& Key, const FReadingRecord& R)
{
	Known.Add(Key, R);
	// (What came and went is no use to anybody once its time is past: it will not be there again.)
	const double Now = Stardate(); for (auto It = Known.CreateIterator(); It; ++It) { if (It.Key().Contains(TEXT(":s")) && Now - It.Value().Stardate > 2.0 * SlonkReadings::SeasonDays) { It.RemoveCurrent(); } }
	Save();
}

void UReadingsSubsystem::Save()
{
	if (bNoDisk) { return; }
	if (USlonkReadingsSaveGame* S = Cast<USlonkReadingsSaveGame>(UGameplayStatics::CreateSaveGameObject(USlonkReadingsSaveGame::StaticClass()))) { S->Known = Known; S->Count = Count; UGameplayStatics::SaveGameToSlot(S, SlotName, 0); }
}

void UReadingsSubsystem::Reset() { Known.Reset(); Count = 0; Save(); }

// ---------------------------------------------------------------------------------------------------------------------

namespace
{
	FString GroundName(ELandmark Kind)
	{
		switch (Kind)
		{
		case ELandmark::Arch: return TEXT("Stone arch");
		case ELandmark::Monolith: return TEXT("Standing stones");
		case ELandmark::Ring: return TEXT("Half-buried ring");
		case ELandmark::ReefTower: return TEXT("Reef towers");
		case ELandmark::Mound: return TEXT("Mound city");
		case ELandmark::Shell: return TEXT("Giant shell");
		case ELandmark::FloatingRock: return TEXT("Floating rocks");
		default: return TEXT("Something on the ground");
		}
	}
	FString Distance(double Cm) { const double Km = Cm / 1.0e5; return Km >= 1.0e6 ? FString::Printf(TEXT("%.1f million kilometres"), Km / 1.0e6) : Km >= 1000.0 ? FString::Printf(TEXT("%s kilometres"), *FText::AsNumber(FMath::RoundToInt(Km / 100.0) * 100).ToString()) : FString::Printf(TEXT("%.0f kilometres"), FMath::Max(Km, 1.0)); }
}

bool UReadingsComponent::FHeld::IsListed() const
{
	if (State == SlonkReadings::EState::Unseen || bLet || !It.IsValid()) { return false; }
	return State != SlonkReadings::EState::Settled || End == SlonkReadings::EEnd::Told || End == SlonkReadings::EEnd::Named || End == SlonkReadings::EEnd::Read;
}

UReadingsComponent::UReadingsComponent() { PrimaryComponentTick.bCanEverTick = true; }

void UReadingsComponent::BeginPlay()
{
	Super::BeginPlay();
	if (const AStarshipPawn* S = Us(); S && S->Movement) { Round = S->Movement->OnTakenRound.AddUObject(this, &UReadingsComponent::TakenRound); }
}

void UReadingsComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (const AStarshipPawn* S = Us(); S && S->Movement) { S->Movement->OnTakenRound.Remove(Round); }
	Super::EndPlay(Reason);
}

AStarshipPawn* UReadingsComponent::Us() const { return Cast<AStarshipPawn>(GetOwner()); }

UReadingsComponent* UReadingsComponent::Of(const UObject* Context)
{
	const UContactWatchComponent* W = UContactWatchComponent::Of(Context); const AStarshipPawn* P = W ? Cast<AStarshipPawn>(W->GetOwner()) : nullptr;
	return P ? P->Readings : nullptr;
}

const UReadingsComponent::FHeld* UReadingsComponent::Find(const AActor* A) const { return A ? All.FindByPredicate([A](const FHeld& H) { return H.It.Get() == A; }) : nullptr; }
UReadingsComponent::FHeld* UReadingsComponent::FindHeld(const AActor* A) { return const_cast<FHeld*>(Find(A)); }

void UReadingsComponent::Say(const FString& Words, EReportGrade Grade, EStation From) const
{
	static const FLinearColor Colors[3] = { FLinearColor(0.75f, 0.9f, 1.f), FLinearColor(1.f, 0.85f, 0.4f), FLinearColor(1.f, 0.45f, 0.35f) };
	if (const AStarshipPawn* S = Us(); S && S->Systems && !Words.IsEmpty()) { S->Systems->Report(From, Words, Colors[FMath::Clamp((int32)Grade, 0, 2)], Grade); }
}

FString UReadingsComponent::LabelOf(const FHeld& H)
{
	if (H.State < SlonkReadings::EState::MadeOut) { return FString::Printf(TEXT("Reading %d"), H.Number); }
	return H.Name.IsEmpty() ? SlonkReadings::NameOf(H.T) : H.Name;
}

FString UReadingsComponent::Called(const FHeld& H)
{
	if (H.State < SlonkReadings::EState::MadeOut) { return FString::Printf(TEXT("reading %d"), H.Number); }
	switch (H.T.Kind)
	{
	case SlonkReadings::EKind::Wreck: return TEXT("the wreck of the ") + H.T.Name;
	case SlonkReadings::EKind::SpyProbe: return TEXT("the ") + LabelOf(H);
	case SlonkReadings::EKind::Ground: { FString S = LabelOf(H); S[0] = FChar::ToLower(S[0]); return TEXT("the ") + S; }
	default: return LabelOf(H);
	}
}

AActor* UReadingsComponent::OnMind() const { const FHeld* H = SpokenFor < 90.f ? Find(Spoken.Get()) : nullptr; return H && H->IsListed() ? H->It.Get() : nullptr; }

TArray<FString> UReadingsComponent::Names() const
{
	TArray<FString> Out; for (const FHeld& H : All) { if (H.IsListed() && H.State >= SlonkReadings::EState::MadeOut) { Out.Add(FString::Printf(TEXT("Reading %d"), H.Number)); if (H.T.Kind == SlonkReadings::EKind::Wreck) { Out.Add(H.T.Name); } } } return Out;
}

AActor* UReadingsComponent::ByWord(const FString& Word) const
{
	auto Plain = [](const FString& X) { return X.Replace(TEXT("'"), TEXT("")).ToLower(); }; const FString By = Plain(Word);
	AActor* A = nullptr; double Most = TNumericLimits<double>::Max();
	for (const FHeld& H : All)
	{
		if (!H.IsListed()) { continue; }
		if (By == FString::Printf(TEXT("reading %d"), H.Number)) { return H.It.Get(); }
		// (What it is, is not to be had out of anybody by asking for it by name.)
		const bool bKnown = H.State >= SlonkReadings::EState::MadeOut, bProbe = H.T.Kind == SlonkReadings::EKind::LostProbe || H.T.Kind == SlonkReadings::EKind::SpyProbe;
		const bool bFits = Word == TEXT("reading") || Word == TEXT("signal") || Word == TEXT("thing") || (bKnown && ((Word == TEXT("probe") && bProbe) || ((Word == TEXT("wreck") || Word == TEXT("hulk") || Word == TEXT("derelict") || By == Plain(H.T.Name)) && H.T.Kind == SlonkReadings::EKind::Wreck) || ((Word == TEXT("rock") || Word == TEXT("asteroid")) && H.T.Kind == SlonkReadings::EKind::Rock)));
		if (const double Off = FVector::Dist(H.It->GetActorLocation(), GetOwner()->GetActorLocation()); bFits && Off < Most) { Most = Off; A = H.It.Get(); }
	}
	return A;
}

AActor* UReadingsComponent::Likeliest(EWork What) const
{
	AActor* A = nullptr; double Most = TNumericLimits<double>::Max();
	for (const FHeld& H : All)
	{
		if (!H.IsListed()) { continue; }
		const bool bProbe = H.T.Kind == SlonkReadings::EKind::LostProbe || H.T.Kind == SlonkReadings::EKind::SpyProbe, bSuits = H.State < SlonkReadings::EState::MadeOut || (What == EWork::Take || What == EWork::Read ? bProbe : What == EWork::Tell ? H.T.Kind == SlonkReadings::EKind::Wreck : H.T.Kind == SlonkReadings::EKind::Rock);
		const double Off = FVector::Dist(H.It->GetActorLocation(), GetOwner()->GetActorLocation()) + (Why(What, H.It.Get()).IsEmpty() ? 0.0 : 1.0e15) + (bSuits ? 0.0 : 1.0e16); if (Off < Most) { Most = Off; A = H.It.Get(); }
	}
	return A;
}

double UReadingsComponent::SizeOf(const FHeld& H) { const ASpaceVessel* V = Cast<ASpaceVessel>(H.It.Get()); return V ? V->GetBoundingRadiusCm() : H.T.Kind == SlonkReadings::EKind::Rock ? H.T.RadiusCm : 1.0e4; }

FString UReadingsComponent::WorldOf(const FHeld& H) const { return H.World.IsValid() ? H.World->GetDisplayName() : FString(TEXT("this star")); }

float UReadingsComponent::Wits() const { const AStarshipPawn* S = Us(); return S && S->Systems ? S->Systems->WitsAt(EStation::Science) : 0.5f; }

bool UReadingsComponent::IsCalm() const
{
	const AStarshipPawn* S = Us(); if (!S || (S->WarpDrive && S->WarpDrive->IsWarpEngaged()) || (S->Watch && S->Watch->IsThreatened()) || (S->Movement && S->Movement->Harbour.IsValid())) { return false; }
	return !ASpaceTraffic::HasHandsFull(*S);
}

APlanetBody* UReadingsComponent::WorldNear() const
{
	const FVector At = GetOwner()->GetActorLocation(); APlanetBody* Best = nullptr; double Most = TNumericLimits<double>::Max();
	for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It)
	{
		const double R = It->GetRadiusCm(), Off = FVector::Dist(It->GetActorLocation(), At); if (Off > FMath::Max(SlonkReadings::NoticeCm, R * SlonkReadings::NoticeRadii)) { continue; }
		if (Off - R < Most) { Most = Off - R; Best = *It; }
	}
	return Best;
}

FVector UReadingsComponent::PlaceOf(const FHeld& H) const
{
	const APlanetBody* W = H.World.Get(); if (!W) { return GetOwner()->GetActorLocation(); }
	// (What is on the ground goes round with it.)
	if (H.T.Kind == SlonkReadings::EKind::Ground) { return W->GetActorLocation() + W->GetActorQuat().RotateVector(H.Dir) * W->GetRadiusCm(); }
	return W->GetActorLocation() + H.Dir * W->GetRadiusCm() * (1.0 + H.T.Up);
}

// ---------------------------------------------------------------------------------------------------------------------
// What there is here

void UReadingsComponent::Lay()
{
	All.Reset(); bLaid = true; Near = 0.f; AStarSystem* S = Here.Get(); const UReadingsSubsystem* Mind = UReadingsSubsystem::Get(this); if (!S || !Mind) { return; }
	TArray<SlonkReadings::FWorld> Worlds; TArray<APlanetBody*> Bodies;
	for (APlanetBody* P : S->Planets)
	{
		if (!P) { continue; }
		SlonkReadings::FWorld& W = Worlds.AddDefaulted_GetRef(); Bodies.Add(P); W.Name = P->GetDisplayName(); W.bGround = P->Terrain != nullptr && !P->IsGiant(); W.bPeople = P->IsInhabited(); W.bLandmarks = W.bGround && P->LandmarkProfile.Any();
		for (TActorIterator<ASpaceStation> It(GetWorld()); It && !W.bStation; ++It) { W.bStation = FVector::Dist(It->GetActorLocation(), P->GetActorLocation()) < P->GetRadiusCm() * 8.0; }
	}
	// (By its number, and not by its name: a star is given another when it is charted.)
	for (const SlonkReadings::FThing& T : SlonkReadings::At(TEXT("s"), S->Seed, Worlds, AStarSystem::LyFromHome(GetWorld(), S->GetStarLocation()), SlonkReadings::SeasonOf(Mind->Stardate())))
	{
		FHeld H; H.T = T; H.World = Bodies[T.World]; H.Dir = T.Dir;
		Recall(H);
		All.Add(MoveTemp(H));
	}
	PutBack();
}

void UReadingsComponent::Recall(FHeld& H)
{
	const UReadingsSubsystem* Mind = UReadingsSubsystem::Get(this); const SlonkReadings::FThing& T = H.T;
	if (const FReadingRecord* R = Mind ? Mind->Find(T.Key) : nullptr)
	{
		H.State = (SlonkReadings::EState)FMath::Min<uint8>(R->State, (uint8)SlonkReadings::EState::Settled); H.End = (SlonkReadings::EEnd)R->End; H.Number = R->Number; H.Dir = R->Dir; H.Name = R->Name; H.bKnew = R->bKnew; H.bLet = R->bLet;
		// (One that had found us out when we left did not wait for us to come back.)
		if (const SlonkReadings::EAct What = SlonkReadings::ActOf(T); T.Kind == SlonkReadings::EKind::SpyProbe && H.bKnew && H.State != SlonkReadings::EState::Settled && What != SlonkReadings::EAct::Calls && What != SlonkReadings::EAct::Answers) { Settle(H, SlonkReadings::EEnd::Gone, false); }
		if (T.Kind == SlonkReadings::EKind::Ground && !R->Name.IsEmpty()) { H.T.Name = R->Name; }
	}
}

void UReadingsComponent::PutBack()
{
	// What we knew of when we left is where it was.
	for (FHeld& H : All) { if (H.State != SlonkReadings::EState::Unseen && (H.State != SlonkReadings::EState::Settled || H.End == SlonkReadings::EEnd::Told || H.End == SlonkReadings::EEnd::Named || (H.End == SlonkReadings::EEnd::Read && H.T.Kind != SlonkReadings::EKind::Ghost))) { Set(H); } }
}

void UReadingsComponent::Take(FHeld& H) { if (AActor* A = H.It.Get()) { H.It = nullptr; if (!A->IsActorBeingDestroyed()) { A->Destroy(); } } }

void UReadingsComponent::Drop() { Stop(); for (FHeld& H : All) { Take(H); } All.Reset(); bLaid = false; }

void UReadingsComponent::Clear() { Drop(); Here = nullptr; HereSeed = 0; Near = 0.f; Since = 1.0e6f; }

void UReadingsComponent::SetForTest(const TArray<SlonkReadings::FThing>& Things, APlanetBody* By, bool bRecall)
{
	Drop(); bLaid = true; Here = AStarSystem::Nearest(GetWorld(), GetOwner()->GetActorLocation()); HereSeed = Here.IsValid() ? Here->Seed : 0;
	for (const SlonkReadings::FThing& T : Things) { FHeld& H = All.AddDefaulted_GetRef(); H.T = T; H.World = By; H.Dir = T.Dir; if (bRecall) { Recall(H); } }
	if (bRecall) { PutBack(); }
}

bool UReadingsComponent::FindGround(FHeld& H) const
{
	const APlanetBody* W = H.World.Get(); SlonkScatter::FLandmarkStand Stand;
	// (From high up there is nothing to be made of the ground.)
	if (!W || !W->Terrain || FVector::Dist(W->GetActorLocation(), GetOwner()->GetActorLocation()) > W->GetRadiusCm() * 1.6) { return false; }
	if (!W->Terrain->FindLandmark(ELandmark::Count, W->GetActorQuat().UnrotateVector((GetOwner()->GetActorLocation() - W->GetActorLocation()).GetSafeNormal()), Stand)) { return false; }
	H.Dir = Stand.Up * (1.0 + FMath::Max(Stand.BaseCm, 0.0) / W->GetRadiusCm()); H.T.Name = H.Name = GroundName(Stand.Kind); return true;
}

AActor* UReadingsComponent::Set(FHeld& H)
{
	UWorld* W = GetWorld(); if (!W) { return nullptr; }
	const FVector At = PlaceOf(H); const FRotator Turn(float(H.T.Seed % 60) - 30.f, float(H.T.Seed % 360), float(H.T.Seed % 90) - 45.f); AActor* A = nullptr;
	switch (H.T.Kind)
	{
	case SlonkReadings::EKind::LostProbe:
		if (AStarfleetProbe* P = AStarfleetProbe::SpawnProbe(W, FTransform(Turn, At), (EProbeMission)FMath::Clamp(H.T.Design, 0, 2), H.T.Seed)) { P->SetEnginePower(0.f); A = P; } break;
	case SlonkReadings::EKind::SpyProbe:
		// (Its instruments are on the world.)
		if (AAlienProbe* P = AAlienProbe::SpawnProbe(W, FTransform((-H.Dir).ToOrientationQuat(), At), (EAlienProbeType)FMath::Clamp(H.T.Design, 0, 11), H.T.Seed)) { P->SetEnginePower(0.f); P->DeploySensors(true); A = P; } break;
	case SlonkReadings::EKind::Wreck:
	{
		AProceduralStarship* S = W->SpawnActorDeferred<AProceduralStarship>(AProceduralStarship::StaticClass(), FTransform(Turn, At), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn); if (!S) { break; }
		S->ShipClass = H.T.Class; S->Seed = H.T.Seed; S->SizeCm = SlonkDesign::WorkingLength(H.T.Class); S->bCanWarp = false; S->PatrolRadiusCm = 0.0; S->CruiseSpeed = 0.0; S->bStays = true; S->Aboard = 0; S->bReading = true;
		S->FinishSpawning(FTransform(Turn, At)); S->Shields = 0.f; S->bShieldsUp = false; S->Health = S->MaxHealth * 0.3f; A = S; break;
	}
	case SlonkReadings::EKind::Rock:
		if (ASpaceTarget* R = W->SpawnActorDeferred<ASpaceTarget>(ASpaceTarget::StaticClass(), FTransform(Turn, At), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn)) { R->Radius = H.T.RadiusCm; R->MaxHealth = R->Health = 2.0e4f; R->TumbleRate = FRotator(0.05f, 0.12f, 0.03f); R->FinishSpawning(FTransform(Turn, At)); A = R; } break;
	default: A = W->SpawnActor<AReadingMark>(At, Turn); break;
	}
	if (!A) { return nullptr; }
	H.It = A; if (ASpaceVessel* V = Cast<ASpaceVessel>(A)) { V->bReading = true; } Call(H);
	if (H.T.Kind == SlonkReadings::EKind::Ground && H.World.IsValid()) { A->AttachToActor(H.World.Get(), FAttachmentTransformRules::KeepWorldTransform); } else if (Here.IsValid()) { Here->Adopt(A); }
	return A;
}

void UReadingsComponent::Call(const FHeld& H) const
{
	if (ASpaceVessel* V = Cast<ASpaceVessel>(H.It.Get())) { V->VesselName = LabelOf(H); } else if (ASpaceTarget* T = Cast<ASpaceTarget>(H.It.Get())) { T->CalledAs = LabelOf(H); }
}

double UReadingsComponent::NearestOf(const FHeld& H) const
{
	const AStarshipPawn* S = Us(); if (!S || !H.It.IsValid()) { return TNumericLimits<double>::Max(); }
	const FVector At = H.It->GetActorLocation(); double Off = FVector::Dist(At, S->GetActorLocation()); if (const AActor* Boat = S->ActiveShuttle.Get()) { Off = FMath::Min(Off, FVector::Dist(At, Boat->GetActorLocation())); }
	return Off - SizeOf(H);
}

void UReadingsComponent::TakenRound(const AActor& World, const FQuat& Turn)
{
	// (What goes about the world that we go about keeps its bearing from us, like every ship there: from where it is now, which is not where it was
	// found if somebody has had it in tow. One that runs is on its own way.)
	for (FHeld& H : All) { AActor* A = H.It.Get(); if (!A || H.World.Get() != &World || H.T.Kind == SlonkReadings::EKind::Ground) { continue; } H.Dir = Turn.RotateVector(H.Dir); if (H.ActFor >= 2.f && SlonkReadings::ActOf(H.T) == SlonkReadings::EAct::Runs) { continue; } A->SetActorLocationAndRotation(World.GetActorLocation() + Turn.RotateVector(A->GetActorLocation() - World.GetActorLocation()), Turn * A->GetActorQuat(), false, nullptr, ETeleportType::TeleportPhysics); }
}

void UReadingsComponent::Keep(const FHeld& H) const
{
	UReadingsSubsystem* Mind = UReadingsSubsystem::Get(this); if (!Mind || H.T.Key.IsEmpty()) { return; }
	FReadingRecord R; R.State = (uint8)H.State; R.End = (uint8)H.End; R.Number = H.Number; R.Name = H.Name; R.Dir = H.Dir; R.bKnew = H.bKnew; R.bLet = H.bLet; R.Stardate = Mind->Stardate(); Mind->Note(H.T.Key, R);
}

// ---------------------------------------------------------------------------------------------------------------------
// How they come to light

bool UReadingsComponent::Notice(FHeld& H, bool bAloud)
{
	if (H.State != SlonkReadings::EState::Unseen || !H.World.IsValid()) { return false; }
	const FVector Ours = GetOwner()->GetActorLocation();
	if (H.T.Kind == SlonkReadings::EKind::Ground) { if (!FindGround(H)) { return false; } } else { H.Dir = SlonkReadings::InSight(H.T.Dir, Ours - H.World->GetActorLocation()); }
	UReadingsSubsystem* Mind = UReadingsSubsystem::Get(this); H.Number = Mind ? Mind->Next() : 1; H.State = SlonkReadings::EState::Noticed;
	if (!Set(H)) { H.State = SlonkReadings::EState::Unseen; return false; }
	Keep(H); Since = 0.f; Near = 0.f;
	if (bAloud) { Speak(H.It.Get()); Say(FString::Printf(TEXT("Captain, I have %s, %s off, near %s. It's on no chart. I've listed it as reading %d."), *SlonkReadings::Hint(H.T), *Distance(FVector::Dist(PlaceOf(H), Ours)), *WorldOf(H), H.Number), EReportGrade::Warning); }
	UE_LOG(LogTemp, Log, TEXT("Readings: %d is %s (%d) at %s"), H.Number, *SlonkReadings::NameOf(H.T), (int32)H.T.Kind, *WorldOf(H));
	return true;
}

void UReadingsComponent::MakeOut(FHeld& H, bool bAloud)
{
	if (H.State >= SlonkReadings::EState::MadeOut) { return; }
	H.State = SlonkReadings::EState::MadeOut; H.bLet = false; Speak(H.It.Get()); if (bAloud) { Say(SlonkReadings::MadeOut(H.T, WorldOf(H))); }
	if (H.T.Kind == SlonkReadings::EKind::Ghost) { Settle(H, SlonkReadings::EEnd::Gone, false); return; }
	Call(H); Keep(H);
}

void UReadingsComponent::Settle(FHeld& H, SlonkReadings::EEnd End, bool bStays)
{
	H.State = SlonkReadings::EState::Settled; H.End = End; H.ActFor = -1.f; if (!bStays) { Take(H); } Keep(H);
}

bool UReadingsComponent::Scanned(AActor& It, bool bOpen, FScanRecord& R)
{
	FHeld* H = FindHeld(&It); if (!H) { return true; }
	if (H->bLet) { H->bLet = false; Keep(*H); } MakeOut(*H); Speak(&It); if (H->T.Kind == SlonkReadings::EKind::Ghost) { return false; }
	R.Kind = EScanKind::Find; R.Label = LabelOf(*H); R.Key = UScienceScannerComponent::KeyFor(&It, R.Label); R.Points = SlonkReadings::PointsFor(H->T.Kind); R.Facts = SlonkReadings::Facts(H->T, WorldOf(*H), bOpen);
	// (Somebody's probe has felt that; and it does what it was made to do.)
	if (bOpen && H->T.Kind == SlonkReadings::EKind::SpyProbe && H->State == SlonkReadings::EState::MadeOut && H->ActFor < 0.f && !H->bKnew) { H->ActFor = 0.f; H->bKnew = true; Keep(*H); Say(SlonkReadings::Alarm(H->T), SlonkReadings::ActOf(H->T) == SlonkReadings::EAct::Answers ? EReportGrade::Routine : EReportGrade::Warning); }
	return true;
}

/** Nobody goes on with it: no scan, no lock, no course. */
void UReadingsComponent::LeaveOff(const AActor* Of)
{
	AStarshipPawn* const S = Us(); if (!S) { return; }
	for (AStarshipPawn* By : { S, Cast<AStarshipPawn>(S->ActiveShuttle.Get()) })
	{
		if (!By) { continue; } if (By->Scanner && By->Scanner->IsBusy() && By->Scanner->GetTarget() == Of) { By->Scanner->Cancel(); } if (By->Weapons && By->Weapons->LockedTarget == Of) { By->Weapons->ClearTarget(); }
		AStarshipHUD* Hud = By->PlayerHUD(); if (!Hud || Hud->NavTarget != Of) { continue; }
		if (By->AutopilotState != 0) { By->SetAutopilot(0, 0.0, 0.f); if (By->Movement) { By->Movement->SetThrottle(0.0); } } Hud->ClearNavTarget();
	}
}

// (Let be since it was sent, it has nothing to tell us.)
void UReadingsComponent::Probed(AActor& It) { if (FHeld* H = FindHeld(&It); H && !H->bLet) { if (H->State < SlonkReadings::EState::MadeOut) { MakeOut(*H); } else { Say(FString::Printf(TEXT("The probe is beside %s, Captain. It is what we took it for."), *Called(*H))); } } }

void UReadingsComponent::Searched()
{
	TArray<FString> Where; int32 Found = 0; AActor* Last = nullptr;
	for (FHeld& H : All)
	{
		// (What was let be is on the list again, for whoever looks.)
		if (H.bLet && H.It.IsValid()) { H.bLet = false; Keep(H); ++Found; Last = H.It.Get(); Where.AddUnique(WorldOf(H)); continue; }
		// (What hides is not to be had from across a system; nor is the ground.)
		if (H.State != SlonkReadings::EState::Unseen || (H.T.Kind == SlonkReadings::EKind::SpyProbe && SlonkReadings::ActOf(H.T) == SlonkReadings::EAct::Hides && WorldNear() != H.World.Get())) { continue; }
		if (Notice(H, false)) { ++Found; Last = H.It.Get(); Where.AddUnique(WorldOf(H)); }
	}
	// (What he cannot have seen he does not say is not there.)
	if (Found == 0) { Say(TEXT("I've been through all of it, Captain, and there's nothing in the open that isn't on the chart already. What's on the ground, or hides, I'd have to be near for.")); return; }
	// ("It" is the one there is; of several it is none.)
	Speak(Found == 1 ? Last : nullptr);
	FString At; for (int32 i = 0; i < Where.Num(); ++i) { At += (i == 0 ? TEXT("") : i == Where.Num() - 1 ? TEXT(" and ") : TEXT(", ")) + Where[i]; }
	Say(Found == 1 ? FString::Printf(TEXT("There's one thing that isn't on the chart, Captain, near %s. I've listed it."), *At) : FString::Printf(TEXT("There are %d things that aren't on the chart, Captain: near %s. I've listed them."), Found, *At), EReportGrade::Warning);
}

// ---------------------------------------------------------------------------------------------------------------------
// What is done about them

FString UReadingsComponent::Why(EWork What, const AActor* Of) const
{
	const AStarshipPawn* S = Us(); if (!S || S->IsShuttle()) { return TEXT("That's for the Enterprise, Captain."); }
	const bool bWarp = S->WarpDrive && S->WarpDrive->IsWarpEngaged();
	if (What == EWork::Search) { return bWarp ? TEXT("Not at warp, Captain.") : S->Movement && S->Movement->Harbour.IsValid() ? TEXT("Not from in here, Captain.") : Work == EWork::Search ? TEXT("I'm searching now, Captain.") : !bLaid ? TEXT("There's nothing out here to search, Captain.") : TEXT(""); }
	const FHeld* H = Find(Of); if (!H) { return Of ? TEXT("That's on every chart, Captain.") : TEXT("There's nothing like that on our list, Captain."); }
	if (H->State < SlonkReadings::EState::MadeOut && What != EWork::Leave) { return TEXT("We don't know what it is yet, Captain. It wants a scan."); }
	const bool bProbe = H->T.Kind == SlonkReadings::EKind::LostProbe || H->T.Kind == SlonkReadings::EKind::SpyProbe; const double Off = FVector::Dist(H->It.IsValid() ? H->It->GetActorLocation() : PlaceOf(*H), S->GetActorLocation());
	if (Work == What && WorkOn.Get() == Of) { return TEXT("We're at it, Captain."); }
	switch (What)
	{
	case EWork::Take:
		if (!bProbe) { return TEXT("It's rather large to have aboard, Captain."); }
		return bWarp ? TEXT("Not at warp, Captain.") : Off > SlonkReadings::TakeCm ? FString::Printf(TEXT("It's too far off to be beamed aboard, Captain: it has to be within %s."), *Distance(SlonkReadings::TakeCm)) : S->GetShieldsUp() > 0.5f ? TEXT("Not through our own shields, Captain.") : TEXT("");
	case EWork::Read:
		if (!bProbe) { return TEXT("There's no memory in it to be read, Captain."); }
		if (H->T.Kind == SlonkReadings::EKind::SpyProbe && SlonkReadings::ActOf(H->T) != SlonkReadings::EAct::Answers) { return TEXT("It would know, Captain, and wipe it. We'd have to have it aboard."); }
		return H->End == SlonkReadings::EEnd::Read ? TEXT("We've read it, Captain. There's no more in it.") : Off > SlonkReadings::ReadCm ? FString::Printf(TEXT("It's too weak to be read from here, Captain: within %s."), *Distance(SlonkReadings::ReadCm)) : TEXT("");
	case EWork::Tell: return H->T.Kind != SlonkReadings::EKind::Wreck ? H->T.Kind == SlonkReadings::EKind::LostProbe ? TEXT("They know that they've lost it, Captain. They'd sooner hear what's in it.") : TEXT("There's nobody to tell of it, Captain.") : H->End == SlonkReadings::EEnd::Told ? TEXT("They've been told, Captain.") : TEXT("");
	case EWork::Name: return H->T.Kind != SlonkReadings::EKind::Rock ? TEXT("It has a name, Captain.") : H->End == SlonkReadings::EEnd::Named ? FString::Printf(TEXT("It's %s now, Captain."), *H->Name) : TEXT("");
	case EWork::Leave: return H->bLet ? TEXT("It's off the board, Captain.") : TEXT("");
	default: return TEXT("");
	}
}

void UReadingsComponent::Stop() { Work = EWork::None; WorkFor = 0.f; WorkOn = nullptr; }

bool UReadingsComponent::Begin(EWork What, AActor* Of)
{
	if (const FString No = Why(What, Of); !No.IsEmpty()) { return false; }
	FHeld* H = FindHeld(Of); if (H) { Speak(Of); }
	switch (What)
	{
	case EWork::Search: Stop(); Work = What; WorkFor = SlonkReadings::SearchSeconds / FMath::Lerp(0.8f, 1.3f, Wits()); return true;
	case EWork::Take: Stop(); Work = What; WorkFor = SlonkReadings::TakeSeconds; WorkOn = Of; return true;
	case EWork::Read: Stop(); Work = What; WorkFor = SlonkReadings::ReadSeconds; WorkOn = Of; return true;
	case EWork::Tell: { const SlonkReadings::FOutcome O = SlonkReadings::Told(H->T, WorldOf(*H)); Settle(*H, SlonkReadings::EEnd::Told, true); Credit(*H, O); Say(O.Text, EReportGrade::Routine, EStation::Operations); return true; }
	case EWork::Name:
	{
		// (Whoever has the sensors found it. An officer with no name has it called after the ship.)
		const AStarshipPawn* S = Us(); const UCrewRosterSubsystem* R = S->Systems ? S->Systems->GetRoster() : nullptr; const FCrewMember* M = R ? R->Head(ECrewDepartment::Science) : nullptr;
		const FString Who = M ? (M->LastName.IsEmpty() ? M->FirstName : M->LastName) : FString(TEXT("Enterprise"));
		H->Name = Who + (Who.EndsWith(TEXT("s")) ? TEXT("' Rock") : TEXT("'s Rock")); Settle(*H, SlonkReadings::EEnd::Named, true); Call(*H); SlonkReadings::FOutcome O; O.Points = 15; O.Text = FString::Printf(TEXT("%s, found and named"), *H->Name); Credit(*H, O);
		Say(M ? FString::Printf(TEXT("%s. Thank you, Captain. I'll have to write home about it."), *H->Name) : FString::Printf(TEXT("It's on the chart as %s, Captain."), *H->Name)); return true;
	}
	case EWork::Leave: Say(FString::Printf(TEXT("We'll let %s be, Captain. It's off the board."), *Called(*H))); if (WorkOn.Get() == Of) { Stop(); } H->bLet = true; Keep(*H); LeaveOff(Of); return true;
	default: return false;
	}
}

void UReadingsComponent::Credit(const FHeld& H, const SlonkReadings::FOutcome& O)
{
	const UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr; const FString What = LabelOf(H), In = Here.IsValid() ? Here->SystemName : FString(TEXT("Deep space"));
	if (UScienceLogSubsystem* Log = GI ? GI->GetSubsystem<UScienceLogSubsystem>() : UScienceLogSubsystem::StandIn.Get(); Log && O.Points > 0)
	{
		// (What was done, and not how it was said.)
		const FString Note = H.End == SlonkReadings::EEnd::Told ? TEXT("Her people know where she lies") : H.End == SlonkReadings::EEnd::Taken ? TEXT("Taken aboard") : H.End == SlonkReadings::EEnd::Read ? (H.T.bWhole || H.T.Kind == SlonkReadings::EKind::SpyProbe ? TEXT("Its memory read") : TEXT("What was left of its memory read")) : *O.Text;
		Log->AddReward(FString::Printf(TEXT("reading/%s/%d"), *H.T.Key, (int32)H.End), In, What, O.Points, Note, EScanKind::Find);
	}
	if (UMissionSubsystem* M = GI ? GI->GetSubsystem<UMissionSubsystem>() : UMissionSubsystem::StandIn.Get(); M && O.Starfleet != 0) { M->AddStanding(O.Starfleet, What); }
	if (UStandingSubsystem* St = UStandingSubsystem::Get(this); St && O.Owners != 0.f) { St->Nudge(H.T.Whose, O.Owners); }
	if (UCrewRosterSubsystem* Crew = Us() && Us()->Systems ? Us()->Systems->GetRoster() : nullptr; Crew && O.Points >= 50) { FCrewExperience E; E.Tag = TEXT("Discovery"); E.Intensity = 0.4f; E.Text = FString::Printf(TEXT("%s, at %s"), *What, *In); Crew->Experience(E); }
}

FString UReadingsComponent::Elsewhere() const
{
	// A star near by of which nobody knows anything yet: it was on its way there, or came from there.
	UExplorationSubsystem* X = UExplorationSubsystem::Get(this); if (!X || !Here.IsValid()) { return FString(); }
	const FVector Ly = AStarSystem::LyFromHome(GetWorld(), Here->GetStarLocation()); const FCatalogueEntry* Best = nullptr; double Off = 25.0;
	for (const FCatalogueEntry& E : X->GetCatalogue()) { if (E.State != EChartState::Unknown || E.Worlds > 0) { continue; } const double D = FVector::Dist(AStarSystem::DirectionFromSky(E.Spec.RightAscensionHours, E.Spec.DeclinationDeg) * E.Spec.DistanceLy, Ly); if (D < Off) { Off = D; Best = &E; } }
	return Best ? X->ToldOf(Best->Designation) : FString();
}

void UReadingsComponent::Done()
{
	const EWork What = Work; AActor* Of = WorkOn.Get(); Stop(); if (What == EWork::Search) { Searched(); return; }
	FHeld* H = FindHeld(Of); if (!H) { return; }
	const SlonkReadings::FOutcome O = What == EWork::Take ? SlonkReadings::Taken(H->T, WorldOf(*H), H->bKnew) : SlonkReadings::Read(H->T, WorldOf(*H), H->T.Kind == SlonkReadings::EKind::LostProbe && H->T.bWhole ? Elsewhere() : FString());
	Settle(*H, What == EWork::Take ? SlonkReadings::EEnd::Taken : SlonkReadings::EEnd::Read, What != EWork::Take); Credit(*H, O); Say(O.Text, EReportGrade::Routine, What == EWork::Take ? EStation::Engineering : EStation::Science);
}

void UReadingsComponent::Act(FHeld& H, float Dt)
{
	AAlienProbe* P = Cast<AAlienProbe>(H.It.Get()); if (!P) { H.ActFor = -1.f; return; }
	const SlonkReadings::EAct What = SlonkReadings::ActOf(H.T); const float Takes = SlonkReadings::SecondsTo(What), Was = H.ActFor; H.ActFor += Dt; AStarshipPawn* S = Us();
	if (What == SlonkReadings::EAct::Runs)
	{
		if (Was < 2.f && H.ActFor >= 2.f) { P->SetEnginePower(1.f); P->DeploySensors(false); }
		// (Away from us, and up from the world.)
		if (H.ActFor >= 2.f) { const double T = H.ActFor - 2.0; const FVector Way = ((P->GetActorLocation() - S->GetActorLocation()).GetSafeNormal() + H.Dir).GetSafeNormal(UE_SMALL_NUMBER, H.Dir); P->SetActorLocationAndRotation(P->GetActorLocation() + Way * (4.0e4 * T * T * T * T) * Dt, FQuat::Slerp(P->GetActorQuat(), Way.ToOrientationQuat(), FMath::Min(1.f, Dt * 2.f))); }
	}
	else if (What == SlonkReadings::EAct::Hides && Was < 3.f && H.ActFor >= 3.f) { P->SetProbeCloaked(true); }
	if (H.ActFor < Takes) { return; }
	const FString Name = Called(H); SlonkReadings::FOutcome O;
	switch (What)
	{
	case SlonkReadings::EAct::Runs: Settle(H, SlonkReadings::EEnd::Gone, false); Say(FString::Printf(TEXT("It's gone, Captain: %s, and in a hurry. They'll know that somebody was here."), *Name)); break;
	case SlonkReadings::EAct::Hides: Settle(H, SlonkReadings::EEnd::Gone, false); Say(FString::Printf(TEXT("I've lost it, Captain. It may be there still, and it may not."))); break;
	case SlonkReadings::EAct::Blows:
	{
		const FVector At = P->GetActorLocation(); bool bFelt = false; AExplosionEffect::SpawnExplosion(GetWorld(), At, 3.0e4f, 1.6f); Settle(H, SlonkReadings::EEnd::Gone, false);
		for (AStarshipPawn* By : { S, Cast<AStarshipPawn>(S->ActiveShuttle.Get()) })
		{
			const double Off = By ? FVector::Dist(At, By->GetActorLocation()) : SlonkReadings::BlastCm; if (Off >= SlonkReadings::BlastCm) { continue; }
			bFelt = true; FRadialDamageEvent E; E.Origin = At; E.Params.BaseDamage = SlonkReadings::BlastDamage; By->TakeHit(SlonkReadings::BlastDamage * float(1.0 - 0.7 * Off / SlonkReadings::BlastCm), E, nullptr);
		}
		Say(bFelt ? TEXT("It's blown itself to pieces, Captain, and we were near enough to feel it.") : TEXT("It's blown itself to pieces, Captain. There's nothing left to say whose it was. But we know."), bFelt ? EReportGrade::Warning : EReportGrade::Routine); break;
	}
	case SlonkReadings::EAct::Calls:
	{
		H.ActFor = -1.f; TActorIterator<ASpaceTraffic> T(GetWorld()); FRandomStream Rng(H.T.Seed + 91); AProceduralStarship* Who = T && S ? T->CallVisitor(*S, Rng, nullptr, EStarshipClass::OrionInterceptor) : nullptr;
		Say(Who ? TEXT("Somebody's heard it, Captain. There's a ship coming out of warp.") : TEXT("It's told them, Captain. Nobody's come. Nobody yet."), EReportGrade::Warning); break;
	}
	default: H.ActFor = -1.f; break;
	}
}

// ---------------------------------------------------------------------------------------------------------------------

void UReadingsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const AStarshipPawn* S = Us(); if (!S || S->IsShuttle() || !GetWorld() || !GetWorld()->IsGameWorld()) { return; }
	Run(DeltaTime);
}

void UReadingsComponent::Run(float Dt)
{
	AStarshipPawn* S = Us(); Since += Dt; SpokenFor += Dt;
	if (Work != EWork::None)
	{
		// (What has changed since may have made it impossible; and whoever was at it says why.)
		const EWork Was = Work; AActor* Of = WorkOn.Get(); Work = EWork::None; const FString No = Why(Was, Of); Work = Was;
		if (!No.IsEmpty()) { Stop(); Say(No, EReportGrade::Routine, Was == EWork::Take ? EStation::Engineering : EStation::Science); } else if ((WorkFor -= Dt) <= 0.f) { Done(); }
	}
	for (FHeld& H : All)
	{
		if (H.ActFor >= 0.f) { Act(H, Dt); }
		// Somebody has shot it to pieces.
		const ASpaceVessel* V = Cast<ASpaceVessel>(H.It.Get());
		if (H.State != SlonkReadings::EState::Unseen && ((V && V->IsDying()) || (H.State == SlonkReadings::EState::Settled ? H.It.IsStale() : !H.It.IsValid())))
		{
			// (Whatever had been done about it before: that it was read does not make it ours to shoot at.)
			const bool bKnown = H.State >= SlonkReadings::EState::MadeOut; const FString Name = Called(H); H.It = nullptr; Settle(H, SlonkReadings::EEnd::Destroyed, true); SlonkReadings::FOutcome O; if (bKnown && H.T.Kind == SlonkReadings::EKind::SpyProbe) { O.Owners = -0.08f; O.Starfleet = SlonkReadings::ActOf(H.T) == SlonkReadings::EAct::Answers ? -6 : 3; } Credit(H, O);
			Say(bKnown ? FString::Printf(TEXT("That's the end of %s, Captain."), *Name) : FString::Printf(TEXT("That's the end of %s, Captain. We'll never know what it was."), *Name));
		}
		// One that we are close enough to is seen for what it is, or for nothing.
		else if (H.State == SlonkReadings::EState::Noticed && !H.bLet && NearestOf(H) < SlonkReadings::EyeCm) { MakeOut(H); }
	}
	Look -= Dt; if (Look > 0.f) { return; }
	const float Passed = 0.5f - Look; Look = 0.5f;
	AStarSystem* In = AStarSystem::Nearest(GetWorld(), S->GetActorLocation()); if (In && In->DistanceFrom(S->GetActorLocation()) > In->RadiusCm * 2.0) { In = nullptr; }
	if (In != Here.Get() || (In && In->Seed != HereSeed)) { Drop(); Here = In; HereSeed = In ? In->Seed : 0; }
	if (Here.IsValid() && !bLaid && Here->Planets.Num() > 0) { Lay(); }
	if (!bLaid || Since < SlonkReadings::BetweenSeconds || !IsCalm()) { return; }
	const APlanetBody* W = WorldNear(); FHeld* Next = W ? All.FindByPredicate([W](const FHeld& H) { return H.State == SlonkReadings::EState::Unseen && H.World.Get() == W; }) : nullptr; if (!Next) { Near = 0.f; return; }
	Near += Passed; if (Near < SlonkReadings::SecondsToNotice(Wits(), Next->T.Seed)) { return; }
	// (If the first of them is not to be had from here, another may be.)
	Near = 0.f; for (FHeld& H : All) { if (H.State == SlonkReadings::EState::Unseen && H.World.Get() == W && Notice(H, true)) { return; } }
}

bool UReadingsComponent::Force(SlonkReadings::EKind Kind, int32 Seed)
{
	APlanetBody* W = WorldNear(); if (!W) { return false; }
	FHeld H; H.T = SlonkReadings::Make(Kind, Seed, AStarSystem::LyFromHome(GetWorld(), GetOwner()->GetActorLocation())); H.World = W; H.Dir = H.T.Dir; const int32 i = All.Add(H); if (Notice(All[i], true)) { return true; } All.RemoveAt(i); return false;
}
