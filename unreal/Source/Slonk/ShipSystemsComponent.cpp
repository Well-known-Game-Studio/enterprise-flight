#include "ShipSystemsComponent.h"
#include "HullScarComponent.h"
#include "BorgCube.h"
#include "Standing.h"
#include "CloakContact.h"
#include "SlonkUIRoot.h"
#include "ContactWatch.h"
#include "CrewSpeech.h"
#include "CrewRoster.h"
#include "DockPilot.h"
#include "GameClock.h"
#include "PlanetBody.h"
#include "EngineUtils.h"
#include "ShipCompartments.h"
#include "EngineUtils.h"
#include "ScienceScannerComponent.h"
#include "SpaceVessel.h"
#include "StarshipMovementComponent.h"
#include "StarshipPawn.h"
#include "StarshipWeaponsComponent.h"
#include "WarpDriveComponent.h"
#include "Missions.h"
#include "Exploration.h"
#include "Frontier.h"
#include "Impactor.h"
#include "GlassWorld.h"
#include "WormholeMouth.h"
#include "StarBody.h"

UShipSystemsComponent::UShipSystemsComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	Systems.SetNum((int32)EShipSystem::Count);
	// Split normal service between the two sides of the ship.
	for (int32 I=0; I<Systems.Num(); ++I) { Lines[I].Active=I%2; }
	Officers = {
		{ TEXT("Lt. Cmdr."), TEXT("Rhys Dahl"), EStation::Engineering, TEXT("Ensign Mara Quill") },
		{ TEXT("Lt."), TEXT("Sorek"), EStation::Tactical, TEXT("Ensign Dax Mbeki") },
		{ TEXT("Cmdr."), TEXT("T'Lara"), EStation::Science, TEXT("Ensign Hollis Rane") },
		{ TEXT("Lt."), TEXT("Imani Okonkwo"), EStation::Helm, TEXT("Ensign Petra Lind") },
		{ TEXT("Lt."), TEXT("Pell Haskins"), EStation::Operations, TEXT("Ensign Tomas Reyes") },
		{ TEXT("Dr."), TEXT("Elena Vasquez"), EStation::Medical, TEXT("Dr. Anand Kessler") },
		{ TEXT("Lt."), TEXT("Vreen"), EStation::Security, TEXT("Ensign Kira Solvay") },
	};
}

FString FOfficer::Speaker() const
{
	return OnDuty() ? FString::Printf(TEXT("%s %s"), *Rank, *Name) : FString::Printf(TEXT("%s (acting)"), *Acting);
}

AStarshipPawn* UShipSystemsComponent::Ship() const { return Cast<AStarshipPawn>(GetOwner()); }

FString UShipSystemsComponent::SystemName(EShipSystem S)
{
	switch (S)
	{
	case EShipSystem::Shields: return TEXT("Shields");
	case EShipSystem::Phasers: return TEXT("Phasers");
	case EShipSystem::Torpedoes: return TEXT("Torpedo launchers");
	case EShipSystem::Warp: return TEXT("Warp drive");
	case EShipSystem::Impulse: return TEXT("Impulse engines");
	case EShipSystem::Sensors: return TEXT("Sensors");
	case EShipSystem::LifeSupport: return TEXT("Life support");
	default: return TEXT("?");
	}
}

FString UShipSystemsComponent::StationName(EStation S)
{
	switch (S)
	{
	case EStation::Engineering: return TEXT("Engineering");
	case EStation::Tactical: return TEXT("Tactical");
	case EStation::Science: return TEXT("Science");
	case EStation::Helm: return TEXT("Helm");
	case EStation::Operations: return TEXT("Operations");
	case EStation::Medical: return TEXT("Sickbay");
	case EStation::Security: return TEXT("Security");
	default: return TEXT("?");
	}
}

FString UShipSystemsComponent::AlertName(EAlertState A)
{
	return A == EAlertState::Red ? TEXT("RED ALERT") : A == EAlertState::Yellow ? TEXT("YELLOW ALERT") : TEXT("CONDITION GREEN");
}

bool UShipSystemsComponent::ParseSystem(const FString& Word, EShipSystem& Out)
{
	const FString W = Word.ToLower();
	if (W.StartsWith(TEXT("shield"))) { Out = EShipSystem::Shields; return true; }
	if (W.StartsWith(TEXT("phaser")) || W == TEXT("weapons")) { Out = EShipSystem::Phasers; return true; }
	if (W.StartsWith(TEXT("torp")) || W.StartsWith(TEXT("launcher"))) { Out = EShipSystem::Torpedoes; return true; }
	if (W.StartsWith(TEXT("warp"))) { Out = EShipSystem::Warp; return true; }
	if (W.StartsWith(TEXT("impulse")) || W == TEXT("engines")) { Out = EShipSystem::Impulse; return true; }
	if (W.StartsWith(TEXT("sensor"))) { Out = EShipSystem::Sensors; return true; }
	if (W.StartsWith(TEXT("life"))) { Out = EShipSystem::LifeSupport; return true; }
	return false;
}

const FOfficer* UShipSystemsComponent::OfficerAt(EStation Station) const
{
	for (const FOfficer& O : Officers) { if (O.Station == Station) { return &O; } }
	return nullptr;
}

void UShipSystemsComponent::Report(EStation From, const FString& ReportText, const FLinearColor& Color, EReportGrade Grade)
{
	ReportLine(From, ReportText, Color, Grade, 0);
}

namespace
{
	constexpr const TCHAR* YellowCall = TEXT("Yellow alert. Shields up.");
	constexpr const TCHAR* ShieldFeed = TEXT("Shield power confirmed.");
	constexpr const TCHAR* StandDown = TEXT("Standing down. Condition green, shields lowered.");
	struct FPowerReply { EShipSystem Load; EStation Post; const TCHAR* Reply; };
	constexpr FPowerReply PowerReplies[] = {
		{ EShipSystem::Shields, EStation::Tactical, ShieldFeed },
		{ EShipSystem::Sensors, EStation::Science, TEXT("I've got the extra power to sensors.") },
		{ EShipSystem::Impulse, EStation::Helm, TEXT("Impulse power is up.") },
		{ EShipSystem::Phasers, EStation::Tactical, TEXT("I've got the extra power to phasers.") },
		{ EShipSystem::Warp, EStation::Helm, TEXT("I've got more power for warp.") },
		{ EShipSystem::Torpedoes, EStation::Tactical, TEXT("Power's up at the launchers.") },
		{ EShipSystem::LifeSupport, EStation::Operations, TEXT("Life support has the extra power.") }
	};

	FString DivertCall(EShipSystem Load)
	{
		return FString::Printf(TEXT("Diverting power to %s."), *UShipSystemsComponent::SystemName(Load).ToLower());
	}
	constexpr const TCHAR* BalancedCall = TEXT("Power balanced across all systems.");

	// Resolve the same officer for a prediction and the eventual report.
	// A change of watch or mood naturally gives the actual line a new key.
	uint64 StationSpeech(UShipSystemsComponent& Systems, EStation From, const FString& Words,
		EReportGrade Grade, bool bPredict, FString* Caption, ECrewSpeechAct Act, uint64 ReplyTo = 0)
	{
		auto* R = Systems.GetRoster();
		auto* Voice = R ? UGameInstance::GetSubsystem<UCrewSpeech>(R->GetTypedOuter<UGameInstance>()) : nullptr;
		const FCrewMember* Member = Voice ? Systems.SpeakerAt(From) : nullptr;
		if (!Member) { return 0; }
		return Voice->Speak(*Member, Words, Grade == EReportGrade::Urgent, bPredict, Caption, false, Act, ReplyTo, Grade == EReportGrade::Warning);
	}

	void PredictStation(UShipSystemsComponent& Systems, EStation From, const FString& Words,
		ECrewSpeechAct Act = ECrewSpeechAct::Auto)
	{
		StationSpeech(Systems, From, Words, EReportGrade::Routine, true, nullptr, Act);
	}
}

const FCrewMember* UShipSystemsComponent::SpeakerAt(EStation At) const
{
	const FOfficer* O = OfficerAt(At); const UCrewRosterSubsystem* R = GetRoster(); if (!O || !R) { return nullptr; }
	const FCrewMember* M = O->OnDuty() ? R->Find(O->RosterId) : R->Second(UCrewRosterSubsystem::DepartmentOf(At));
	return M && (O->OnDuty() || M->Styled() == O->Acting) ? M : nullptr;
}

uint64 UShipSystemsComponent::ReportLine(EStation From, const FString& ReportText, const FLinearColor& Color, EReportGrade Grade, uint64 ReplyTo)
{
	FString Text = ReportText;
	const FOfficer* O = OfficerAt(From);
	const uint64 Turn = StationSpeech(*this, From, ReportText, Grade, false, &Text,
		ReplyTo ? ECrewSpeechAct::Acknowledgement : ECrewSpeechAct::Auto, ReplyTo);
	if (ReplyTo && !Turn) { return 0; }
	const FString Speaker = O ? O->Speaker() : StationName(From);
	FBridgeLogEntry E; E.Time = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f; E.Station = From; E.Speaker = Speaker; E.Text = Text; E.Color = Color; E.Grade = Grade;
	Log.Add(E);
	++LogRevision;
	UE_LOG(LogTemp, Log, TEXT("Bridge log: %s: %s"), *Speaker, *Text);
	if (Log.Num() > 200) { Log.RemoveAt(0, Log.Num() - 200); }
	USlonkUIRoot::Message(this, Text, Color.ToFColor(true), 5.f, Speaker);
	return Turn;
}

void UShipSystemsComponent::ReportAs(const FString& Speaker, const FString& Text, const FLinearColor& Color)
{
	FBridgeLogEntry E; E.Time = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f; E.Station = EStation::Count; E.Speaker = Speaker; E.Text = Text; E.Color = Color;
	Log.Add(E);
	++LogRevision;
	UE_LOG(LogTemp, Log, TEXT("Bridge log: %s: %s"), *Speaker, *Text);
	if (Log.Num() > 200) { Log.RemoveAt(0, Log.Num() - 200); }
	USlonkUIRoot::Message(this, Text, Color.ToFColor(true), 5.f, Speaker);
}

bool UShipSystemsComponent::IsUnderFire() const
{
	return RecentHits.Num() > 0 && GetWorld() && GetWorld()->GetTimeSeconds() - RecentHits.Last().Time < 8.f;
}

void UShipSystemsComponent::UseRosterForTest(UCrewRosterSubsystem* R) { Roster = R; bCrewModel = R != nullptr; }

void UShipSystemsComponent::SyncOfficersFromRoster()
{
	UCrewRosterSubsystem* R = Roster.Get();
	if (!R) { return; }
	bool bNewWatch = false;
	for (FOfficer& O : Officers)
	{
		const ECrewDepartment D = UCrewRosterSubsystem::DepartmentOf(O.Station);
		const FCrewMember* H = R->Head(D);
		if (!H) { continue; }
		const bool bWasOnDuty = O.OnDuty();
		const FString OldActing = O.Acting;
		const int32 OldId = O.RosterId;
		O.Name = H->FullName();
		O.Rank = H->Department == ECrewDepartment::Medical ? TEXT("Dr.") : UCrewRosterSubsystem::RankShort(H->Rank);
		const FCrewMember* S2 = R->Second(D);
		O.Acting = S2 && S2->IsFit() ? S2->Styled() : TEXT("the duty officer");
		// A new head (the roster promotes a successor the moment one is lost, or a new complement) starts clean;
		// the station's availability is then the head's own condition, however it came about (a hit on their
		// post, the roster's casualty draw, leave).
		if (O.RosterId != H->Id) { O.RosterId = H->Id; O.bLost = false; O.bInjured = false; O.RecoverSeconds = 0.f; }
		O.bInjured = H->Condition != ECrewCondition::Fit;
		if (!O.bInjured) { O.RecoverSeconds = 0.f; }
		bNewWatch |= OldId != O.RosterId || bWasOnDuty != O.OnDuty() || (!O.OnDuty() && OldActing != O.Acting);
	}
	RosterRevisionSeen = R->GetRevision();
	if (!bNewWatch) { return; }
	if (auto* Voice = UGameInstance::GetSubsystem<UCrewSpeech>(R->GetTypedOuter<UGameInstance>()))
	{
		StationSpeech(*this, EStation::Tactical, UCrewSpeech::RedAlert(), EReportGrade::Urgent, true, nullptr, ECrewSpeechAct::Auto);
		PredictStation(*this, EStation::Tactical, YellowCall);
		Voice->PrepareWatch([this]()
		{
			// The early yellow forecast can be cancelled by a slow loading frame.
			// Recheck its key when idle, alongside the rest of the watch.
			PredictStation(*this, EStation::Tactical, YellowCall);
			PredictStation(*this, EStation::Tactical, StandDown);
			PredictStation(*this, EStation::Engineering, BalancedCall);
			for (const auto& Feed : PowerReplies)
			{
				PredictStation(*this, EStation::Engineering, DivertCall(Feed.Load));
				PredictStation(*this, Feed.Post, Feed.Reply, ECrewSpeechAct::Acknowledgement);
			}
		});
	}
}

void UShipSystemsComponent::TickRoster(float DeltaTime, float RealDeltaTime)
{
	UCrewRosterSubsystem* R = Roster.Get();
	AStarshipPawn* S = Ship();
	if (!R || !S) { return; }
	FCrewShipState State;
	State.Alert = Alert;
	State.bUnderFire = IsUnderFire();
	// Alongside: within resupply range of a station and slow, resupplying or not. The roster hears of it once
	// on arrival (mail, recruits, those with people there).
	{
		FString Why; AActor* Station = ResupplyStation.Get();
		const bool bNear = IsResupplying() || CanResupply(Why, &Station);
		const ASpaceVessel* V = bNear ? Cast<ASpaceVessel>(Station) : nullptr;
		State.bAlongside = bNear && V != nullptr;
		State.StationName = V ? V->GetDisplayName() : FString();
		if (State.bAlongside && State.StationName != AlongsideNoted) { AlongsideNoted = State.StationName; R->NoteStarbase(State.StationName); }
		else if (!State.bAlongside) { AlongsideNoted.Empty(); }
	}
	State.MedicalSupplies = Stores.MedicalSupplies;
	State.SickbayBeds = Crew.SickbayBeds;
	// Who and what is within hailing distance, looked up every few seconds; the galaxy's names for the crew's ties
	// elsewhere, once the systems have spawned.
	NearbyTimer -= RealDeltaTime;
	if (NearbyTimer <= 0.f)
	{
		NearbyTimer = 4.f;
		NearbyNames.Reset();
		if (!State.StationName.IsEmpty()) { NearbyNames.Add(State.StationName); }
		const FVector Here = S->GetActorLocation();
		TArray<FString> Worlds, Stations, Ships;
		const bool bBind = R->HasUnboundTies() && GetWorld()->GetTimeSeconds() > 6.f;
		for (TActorIterator<ASpaceVessel> It(GetWorld()); It; ++It)
		{
			if (Cast<AActor>(*It) == Cast<AActor>(S) || It->bReading) { continue; }   // (what is on no chart is nobody's ship)
			const AProceduralStarship* PS = Cast<AProceduralStarship>(*It);
			if (PS && (PS->IsAway() || !SlonkCloak::CanTrack(PS))) { continue; }
			const FString N = It->GetDisplayName();
			// (A ship that has not said who she is, and nobody has found out, is nobody's to know of; and nobody aboard has a
			// sister in one that says it to no one.)
			if (FVector::Dist(It->GetActorLocation(), Here) < 3.0e7 && UContactWatchComponent::KnownOf(this, *It) == EContactKnown::Name) { NearbyNames.AddUnique(N); }
			if (bBind && It->Declares() && !(PS && PS->bPassing)) { (Cast<ASpaceStation>(*It) ? Stations : Ships).Add(N); }
		}
		for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It)
		{
			if (It->IsMoon()) { continue; }
			const FString N = It->GetDisplayName();
			if (FVector::Dist(It->GetActorLocation(), Here) < It->GetRadiusCm() * 6.0) { NearbyNames.AddUnique(N); }
			if (bBind && It->HasSolidSurface()) { Worlds.Add(N); }
		}
		// A rock on a course: within hailing distance like a hull.
		for (TActorIterator<AImpactor> It(GetWorld()); It; ++It) { if (FVector::Dist(It->GetActorLocation(), Here) < 3.0e7) { NearbyNames.AddUnique(It->GetDisplayName()); } }
		// A world under glass, from as far as her signals and her transporters serve; and whether there is a world, a star
		// a station or a wormhole anywhere near (ten stars' breadths, for a star; and clear of a black hole's disk).
		for (TActorIterator<AGlassWorld> It(GetWorld()); It; ++It) { if (It->InReachOf(Here)) { NearbyNames.AddUnique(It->GetDisplayName()); } }
		bDeepSpace = true;
		for (TActorIterator<APlanetBody> It(GetWorld()); It && bDeepSpace; ++It) { bDeepSpace = FVector::Dist(It->GetActorLocation(), Here) > It->GetRadiusCm() + 3.0e9; }
		for (TActorIterator<AStarBody> It(GetWorld()); It && bDeepSpace; ++It) { bDeepSpace = FVector::Dist(It->GetActorLocation(), Here) > It->GetRadiusCm() * 10.0 + 3.0e9; }
		for (TActorIterator<AWormholeMouth> It(GetWorld()); It && bDeepSpace; ++It) { bDeepSpace = FVector::Dist(It->GetActorLocation(), Here) > 3.0e9; }
		for (TActorIterator<ASpaceStation> It(GetWorld()); It && bDeepSpace; ++It) { bDeepSpace = FVector::Dist(It->GetActorLocation(), Here) > 3.0e9; }
		if (bBind && (Worlds.Num() + Stations.Num() + Ships.Num()) > 0) { R->BindPlaces(Worlds, Stations, Ships); }
	}
	State.Nearby = NearbyNames;
	R->AdvanceSeconds(DeltaTime, State, RealDeltaTime);
	// The counts the medical model keeps become people.
	TArray<FString> CasualtyReports;
	R->SyncCasualties(Crew.Injured, Crew.Critical, Crew.Dead, CasualtyReports);
	if (R->GetRevision() != RosterRevisionSeen) { SyncOfficersFromRoster(); }   // a successor speaks, not the one just lost
	// The dead are named at once; the wounded a few seconds apart, under steady fire the names would come every tick.
	for (const FString& L : CasualtyReports) { if (L.StartsWith(TEXT("Lost"))) { Report(EStation::Medical, L, FLinearColor(1.f, 0.6f, 0.5f), EReportGrade::Warning); } else { HeldLines.Add(L); } }
	HeldLineCooldown = FMath::Max(HeldLineCooldown - RealDeltaTime, 0.f);
	if (HeldLines.Num() > 0 && HeldLineCooldown <= 0.f)
	{
		HeldLineCooldown = 6.f;
		Report(EStation::Medical, HeldLines.Num() == 1 ? HeldLines[0] : FString::Printf(TEXT("%s (and %d more lines from sickbay)"), *HeldLines[0], HeldLines.Num() - 1), FLinearColor(1.f, 0.75f, 0.65f));
		HeldLines.Reset();
	}
	// Membership follows the roster (recruits, transfers, leave) while the counts keep their fractional progress.
	const int32 Members = R->CountMembers();
	if (Members != Crew.Complement)
	{
		Crew.Complement = Members;
		Crew.Fit = FMath::Max(0.f, Crew.Complement - Crew.Injured - Crew.Critical - Crew.Dead);
	}
	TArray<FCrewReport> Said;
	R->DrainReports(Said);
	for (const FCrewReport& C : Said)
	{
		const EStation St = UCrewRosterSubsystem::StationOf(C.From);
		if (St != EStation::Count) { Report(St, C.Text, C.Color, C.Grade); }
		else if (const FCrewMember* H = R->Head(C.From)) { ReportAs(H->Styled(), C.Text, C.Color); }
		else { ReportAs(UCrewRosterSubsystem::DepartmentName(C.From), C.Text, C.Color); }
	}
	if (R->GetRevision() != RosterRevisionSeen) { SyncOfficersFromRoster(); }
	TickMissions(DeltaTime, NearbyNames, State.bAlongside, State.StationName, RealDeltaTime);
	const bool Quiet = !bCrippled && Alert != EAlertState::Red && !State.bUnderFire &&
		Pushed == EShipSystem::Count && (Log.IsEmpty() || GetWorld()->GetTimeSeconds() - Log.Last().Time >= 4.f);
	if (const FCrewMember* Speaker = R->TakeBridgeRemark(RealDeltaTime, Quiet))
	{
		if (auto* Voice = UGameInstance::GetSubsystem<UCrewSpeech>(R->GetTypedOuter<UGameInstance>()))
		{
			Voice->Speak(*Speaker, Speaker->Reaction.WatchLine, false, false, nullptr, true);
		}
		ReportAs(Speaker->Styled(), Speaker->Reaction.WatchLine);
	}
}

void UShipSystemsComponent::TickMissions(float DeltaTime, const TArray<FString>& Nearby, bool bAlongside, const FString& StationName, float RealDeltaTime)
{
	AStarshipPawn* S = Ship();
	UMissionSubsystem* M = S && S->GetGameInstance() ? S->GetGameInstance()->GetSubsystem<UMissionSubsystem>() : nullptr;
	if (!M) { return; }
	FMissionShipState St;
	St.Location = S->GetActorLocation();
	St.SystemName = UScienceScannerComponent::SystemNameAt(GetWorld(), St.Location);
	St.Nearby = Nearby;
	St.bAlongside = bAlongside; St.StationName = StationName;
	St.bAtWarp = S->WarpDrive && S->WarpDrive->IsWarpEngaged();
	St.bUnderFire = IsUnderFire() || (S->Watch && S->Watch->IsThreatened());
	St.bCrippled = bCrippled;
	// (Open space, as the clock tells it: not landed, and not down in a world's air.)
	St.bClearSpace = !(S->Movement && (S->Movement->bLanded || S->Movement->IsLow()));
	St.bDeepSpace = bDeepSpace;
	M->AdvanceSeconds(DeltaTime, St, RealDeltaTime);
	// Something has come alongside: the helm's rote is let go, and the way it had on her with it (a leg that went to
	// warp of itself, or carried on down into a world's air, would leave it astern with nobody having chosen to). A
	// throttle set by hand is the captain's, and is left.
	const EHelmStop Stop = M->TakeHelmStop();
	if (Stop == EHelmStop::All && !St.bAtWarp && !(S->Movement && S->Movement->bLanded))
	{
		// (It stands where it is, and she would be past it in a breath: whoever set the throttle, it comes off.)
		if (S->DockPilot) { S->DockPilot->Belay(); }
		S->SetAutopilot(0, 0.0, 0.f);
		S->SetOrbitHold(false);   // (nor held on anything that is itself under way)
		if (S->GetPlace().Kind != AStarshipPawn::EHelmPlace::None) { S->BelayComeAbout(); }
		if (S->Movement) { S->Movement->SetThrottle(0.0); }
		Report(EStation::Helm, M->IsBeforeTheBench() ? TEXT("All stop, Captain, and I gave no such order. She answers to impulse. The warp drive does not answer at all.") : TEXT("All stop, Captain: at any speed worth the name we should be past it before it was looked at."), FLinearColor(1.f, 0.85f, 0.5f));
	}
	if (Stop == EHelmStop::Rote && (M->IsCompanyAlongside() || M->IsHourComing() || M->IsAtArk()) && (S->AutopilotState != 0 || S->GetPlace().Kind != AStarshipPawn::EHelmPlace::None))   // (not for one already left astern)
	{
		S->SetAutopilot(0, 0.0, 0.f); S->BelayComeAbout();
		if (S->Movement) { S->Movement->SetThrottle(0.0); }
		Report(EStation::Helm, TEXT("Autopilot off and all stop, Captain: it is too close aboard to fly her by rote."), FLinearColor(1.f, 0.85f, 0.5f));
	}
	// A ship held in a fold in time gets nowhere at warp: every heading bends back, and the drive is let go (the once:
	// a drive already dropping is left to it). A cold core does not answer either, until it is lit again.
	if (St.bAtWarp && S->WarpDrive->GetState() != EWarpState::Dropping && (M->IsHeldInTime() || M->IsBeforeTheBench() || M->IsDriveCold())) { S->SetAutopilot(0, 0.0, 0.f); S->WarpDrive->DisengageWarp(); }
	TArray<FCrewReport> Said;
	M->DrainReports(Said);
	// New space: the catalogue's stars revealed on the approach and charted on arrival; its events go through M.
	if (UExplorationSubsystem* X = S->GetGameInstance()->GetSubsystem<UExplorationSubsystem>())
	{
		X->AdvanceSeconds(RealDeltaTime, St);
		TArray<FCrewReport> Theirs; X->DrainReports(Theirs); Said.Append(Theirs);
		M->DrainReports(Theirs); Said.Append(Theirs);   // an event raised by the arrival
	}
	// The frontier: the colonies grow and the works go on by the ship's hours.
	if (UFrontierSubsystem* F = S->GetGameInstance()->GetSubsystem<UFrontierSubsystem>())
	{
		F->AdvanceSeconds(RealDeltaTime, St);
		TArray<FCrewReport> Theirs; F->DrainReports(Theirs); Said.Append(Theirs);
	}
	UCrewRosterSubsystem* R = Roster.Get();
	for (const FCrewReport& C : Said)
	{
		const EStation Stn = UCrewRosterSubsystem::StationOf(C.From);
		if (Stn != EStation::Count) { Report(Stn, C.Text, C.Color, C.Grade); }
		else if (R) { if (const FCrewMember* H = R->Head(C.From)) { ReportAs(H->Styled(), C.Text, C.Color); } else { ReportAs(UCrewRosterSubsystem::DepartmentName(C.From), C.Text, C.Color); } }
		else { ReportAs(TEXT("Operations"), C.Text, C.Color); }
	}
}

bool UShipSystemsComponent::HurtCrewMember(int32 Id, bool bKilled, bool bCritical, const FString& Where)
{
	UCrewRosterSubsystem* R = Roster.Get();
	if (!R || !bCrewModel || Crew.Fit < 1.f) { return false; }
	if (!R->WoundMember(Id, bCritical, bKilled, Where)) { return false; }
	Crew.Fit -= 1.f;
	if (bKilled) { Crew.Dead += 1.f; } else if (bCritical) { Crew.Critical += 1.f; } else { Crew.Injured += 1.f; }
	return true;
}

void UShipSystemsComponent::BeginPlay()
{
	Super::BeginPlay();
	CacheBase();
	// The magazine is ours to keep.
	if (AStarshipPawn* S = Ship()) { if (S->Weapons) { S->Weapons->bUnlimitedTorpedoes = false; S->Weapons->TorpedoesCarried = FMath::Min(S->Weapons->TorpedoesCarried, Stores.TorpedoCapacity); } }
	BuildCompartments();
	if (bCrewModel)
	{
		if (UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr) { Roster = GI->GetSubsystem<UCrewRosterSubsystem>(); }
		if (UCrewRosterSubsystem* R = Roster.Get())
		{
			if (AStarshipPawn* S = Ship()) { R->SetShipName(S->GetCraftName()); }
			ResetCountsFromRoster();
		}
	}
}

void UShipSystemsComponent::ResetCountsFromRoster()
{
	// The medical model's counts start from the saved people: whoever was under treatment still is, the lost
	// of earlier sessions are not fit crew, and the officer list is the roster's heads.
	UCrewRosterSubsystem* R = Roster.Get();
	if (!R) { return; }
	Crew.Injured = (float)R->CountCondition(ECrewCondition::Injured);
	Crew.Critical = (float)R->CountCondition(ECrewCondition::Critical);
	Crew.Dead = (float)R->CountCondition(ECrewCondition::Dead);
	Crew.Complement = R->CountMembers();
	Crew.Fit = FMath::Max(0.f, Crew.Complement - Crew.Injured - Crew.Critical - Crew.Dead);
	PendingWounded = 0.f; PendingDead = 0.f;
	for (FOfficer& O : Officers) { O.RosterId = -1; }
	SyncOfficersFromRoster();
}

void UShipSystemsComponent::CacheBase()
{
	AStarshipPawn* S = Ship();
	if (!S || bBaseCached) { return; }
	BaseMaxShield = S->MaxShieldStrength; BaseShieldRecharge = S->ShieldRechargePerSecond;
	if (S->Weapons) { BasePhaserDps = S->Weapons->PhaserDamagePerSecond; BasePhaserRecharge = S->Weapons->PhaserRechargeSeconds; BaseTorpedoCooldown = S->Weapons->TorpedoCooldown; }
	if (S->WarpDrive) { BaseMaxWarp = S->WarpDrive->MaxWarpFactor; BaseWarpOne = S->WarpDrive->Warp1Speed; }
	if (S->Movement) { BaseImpulse = S->Movement->FullImpulseSpeed; }
	bBaseCached = true;
}

float UShipSystemsComponent::CrewFactor() const
{
	return Crew.Complement > 0 ? FMath::Clamp(Crew.Fit / Crew.Complement, 0.3f, 1.f) : 1.f;
}

float UShipSystemsComponent::Effectiveness(EShipSystem System) const
{
	return EffectAt(System, Systems[(int32)System].Power);
}

float UShipSystemsComponent::EffectAt(EShipSystem System, float Power) const
{
	const FShipSystemState& St = Systems[(int32)System];
	// Power helps a working system more than a broken one; nothing runs on no power. Short-handed crews run it worse.
	float E = St.Integrity * FMath::Min(1.4f * Power, 0.4f + 0.6f * Power) * (0.7f + 0.3f * CrewFactor());
	if (System == EShipSystem::Shields && Alert == EAlertState::Red) { E *= 1.15f; }
	return E;
}

void UShipSystemsComponent::ApplyEffects(float Seconds)
{
	AStarshipPawn* S = Ship();
	if (!S) { return; }
	CacheBase();
	const float Sh = Effectiveness(EShipSystem::Shields);
	// Starved of power, the generators let go of their charge a tenth of the whole each second: time to find them
	// another line. (What a hit breaks in them is gone at once, and so is what an overdrive added.)
	ShieldHeld = FMath::Max(Sh, FMath::Min(ShieldHeld - 0.1f * Seconds, EffectAt(EShipSystem::Shields, 1.f)));
	S->MaxShieldStrength = BaseMaxShield * FMath::Max(ShieldHeld, 0.05f);
	// Reinforcing a facing gives it half again at the cost of the other three; the total stays the same.
	for (int32 i = 0; i < 4; ++i) { S->ShieldFacingMax[i] = S->MaxShieldStrength * (ReinforcedFacing < 0 ? 1.f : i == ReinforcedFacing ? 1.5f : 5.f / 6.f); S->ShieldFacing[i] = FMath::Min(S->ShieldFacing[i], S->ShieldFacingMax[i]); }
	S->ShieldStrength = FMath::Min(S->ShieldStrength, S->MaxShieldStrength);
	S->ShieldRechargePerSecond = BaseShieldRecharge * Sh;
	if (S->Weapons)
	{
		const float Ph = Effectiveness(EShipSystem::Phasers);
		S->Weapons->PhaserDamagePerSecond = BasePhaserDps * Ph;
		S->Weapons->PhaserRechargeSeconds = BasePhaserRecharge / FMath::Max(Ph, 0.1f);
		S->Weapons->TorpedoCooldown = BaseTorpedoCooldown / FMath::Max(Effectiveness(EShipSystem::Torpedoes), 0.1f);
	}
	if (S->WarpDrive)
	{
		// Warp holds its top factor until the drive is well hurt, then falls off fast: 9.99 down to 1 at 30 % integrity.
		const float W = Systems[(int32)EShipSystem::Warp].Integrity;
		const float WarpPower=GetSystem(EShipSystem::Warp).Power;
		// Scale the whole curve, including its inverse, without raising the warp factor ceiling.
		S->WarpDrive->Warp1Speed=BaseWarpOne * (1.0 + .4 * FMath::Max(0.f,WarpPower-1.f));
		S->WarpDrive->MaxWarpFactor = FMath::Clamp(FMath::Lerp(1.f, BaseMaxWarp, FMath::Clamp((W - 0.3f) / 0.5f, 0.f, 1.f)) * FMath::Min(FMath::Clamp(0.6f + 0.4f * WarpPower, 0.5f, 1.f), 1.6f * WarpPower), 1.f, BaseMaxWarp);
		// The selected factor drives the cruise speed directly: pull it down to the new limit.
		if (S->WarpDrive->WarpFactor > S->WarpDrive->MaxWarpFactor) { S->WarpDrive->SetWarpFactor(S->WarpDrive->MaxWarpFactor); }
	}
	if (S->Movement) { S->Movement->FullImpulseSpeed = BaseImpulse * FMath::Max(Effectiveness(EShipSystem::Impulse), 0.1f); }
	if (S->Scanner) { S->Scanner->RangeScale = FMath::Max(Effectiveness(EShipSystem::Sensors), 0.15f); }
}

void UShipSystemsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	// The ship's model lives in the world's seconds (repairs, air, sickbay, the yard, the crew's day); the report
	// cooldowns below are the player's and keep the frame's.
	const float Sim = UGameClockSubsystem::Sim(this, DeltaTime);
	TickRepairs(Sim);
	TickResupply(Sim);
	TickGrid(DeltaTime,Sim);
	WatchBreakers(Sim);
	UpdatePower(Sim);
	if (bCrewModel) { TickLifeSupport(Sim); TickCrew(Sim); TickRoster(Sim, DeltaTime); }
	ApplyEffects(DeltaTime);
	for (float& C : ReportCooldown) { C = FMath::Max(0.f, C - DeltaTime); }
	MedicalReportCooldown = FMath::Max(0.f, MedicalReportCooldown - DeltaTime);
	LifeSupportReportCooldown = FMath::Max(0.f, LifeSupportReportCooldown - DeltaTime);
}

void UShipSystemsComponent::TickLifeSupport(float DeltaTime)
{
	if (Atmosphere < 0.6f && !IsUnderFire()) { if (UCrewRosterSubsystem* R = Roster.Get()) { R->NoteMedicalHazard(); } }
	// Life support at half or better keeps the air; below that the decks slowly lose it, and people with it.
	const float Target = AtmosphereTarget();
	const float Rate = Target > Atmosphere ? 0.05f : 0.03f;
	Atmosphere = FMath::Clamp(FMath::FInterpConstantTo(Atmosphere, Target, DeltaTime, Rate), 0.f, 1.f);
	if (Atmosphere < 0.6f)
	{
		const float Hurt = FMath::Min(Crew.Fit, (0.6f - Atmosphere) * 2.f * DeltaTime);
		Crew.Fit -= Hurt; Crew.Injured += Hurt;
		if (Atmosphere < 0.3f)
		{
			const float Die = FMath::Min(Crew.Injured + Crew.Critical, (0.3f - Atmosphere) * 1.f * DeltaTime);
			const float FromCrit = FMath::Min(Crew.Critical, Die);
			Crew.Critical -= FromCrit; Crew.Injured -= (Die - FromCrit); Crew.Dead += Die;
		}
		if (LifeSupportReportCooldown <= 0.f)
		{
			LifeSupportReportCooldown = 15.f; bAirWarned = true;
			Report(EStation::Operations, FString::Printf(TEXT("Life support failing. Atmosphere at %d percent, crew are going down."), FMath::RoundToInt(Atmosphere * 100.f)), FLinearColor(1.f, 0.5f, 0.4f), EReportGrade::Urgent);
		}
	}
	else if (bAirWarned && Atmosphere > 0.9f)
	{
		bAirWarned = false; LifeSupportReportCooldown = 0.f;
		Report(EStation::Operations, TEXT("Atmosphere restored on all decks."), FLinearColor(0.6f, 1.f, 0.6f));
	}
}

float UShipSystemsComponent::AtmosphereTarget() const
{
	const float LS = Effectiveness(EShipSystem::LifeSupport);
	return LS >= 0.5f ? 1.f : LS / 0.5f;
}

float UShipSystemsComponent::TreatRatePerSecond() const
{
	// No supplies, no treatment: sickbay keeps people alive and nothing more.
	if (Stores.MedicalSupplies <= 0.f) { return 0.f; }
	const FOfficer* CMO = OfficerAt(EStation::Medical);
	float R = BaseTreatRate;
	if (CMO && !CMO->OnDuty()) { R *= 0.6f; }
	if (Atmosphere < 0.6f) { R *= 0.5f; }
	return R;
}

void UShipSystemsComponent::TickCrew(float DeltaTime)
{
	// Sickbay: the critical are stabilised into the wounded, the wounded are returned to duty. Triage splits the staff.
	const float R = TreatRatePerSecond() * DeltaTime;
	const float CritShare = Triage == ETriage::CriticalFirst ? 0.7f : 0.3f;
	float Stab = FMath::Min(Crew.Critical, R * CritShare);
	float Heal = FMath::Min(Crew.Injured, R * (1.f - CritShare));
	// Idle staff on one side help the other.
	if (Stab < R * CritShare) { Heal = FMath::Min(Crew.Injured, Heal + (R * CritShare - Stab)); }
	else if (Heal < R * (1.f - CritShare)) { Stab = FMath::Min(Crew.Critical, Stab + (R * (1.f - CritShare) - Heal)); }
	Crew.Critical -= Stab; Crew.Injured += Stab - Heal; Crew.Fit += Heal;
	Stores.MedicalSupplies = FMath::Max(0.f, Stores.MedicalSupplies - Stab * 0.008f - Heal * 0.003f);
	if (Stores.MedicalSupplies <= 0.f && !bSuppliesOutReported) { bSuppliesOutReported = true; Report(EStation::Medical, TEXT("Sickbay is out of supplies. I can keep people alive, not much more."), FLinearColor(1.f, 0.6f, 0.4f)); }
	// The critical beyond the beds, or without supplies, slip away.
	const float Unbedded = FMath::Max(0.f, Crew.Critical - Crew.SickbayBeds) + (Stores.MedicalSupplies <= 0.f ? Crew.Critical * 0.5f : 0.f);
	// The step is the world's seconds and can be minutes at x3600: integrate the rate, so a step never takes more
	// than those without a bed (a rate times a long step took the bedded too).
	const float Lost = FMath::Min(Crew.Critical, Unbedded * (1.f - FMath::Exp(-0.004f * DeltaTime)));
	Crew.Critical -= Lost; Crew.Dead += Lost; PendingDead += Lost;
	// Officers heal in sickbay.
	for (FOfficer& O : Officers)
	{
		if (O.bInjured && !O.bLost && O.RecoverSeconds > 0.f)
		{
			O.RecoverSeconds -= DeltaTime * (Stores.MedicalSupplies > 0.f ? 1.f : 0.5f);
			if (O.RecoverSeconds <= 0.f)
			{
				// The head comes back in person, and the count with them (unless sickbay already returned them).
				UCrewRosterSubsystem* Ros = Roster.Get();
				if (!Ros || Ros->HealHead(UCrewRosterSubsystem::DepartmentOf(O.Station))) { const float Part = FMath::Min(Crew.Injured, 1.f); Crew.Injured -= Part; Crew.Fit += Part; }
				O.bInjured = false;
				Report(O.Station, TEXT("Back on duty, Captain."), FLinearColor(0.6f, 1.f, 0.6f));
			}
		}
	}
	// The doctor's report, batched.
	if (MedicalReportCooldown <= 0.f && (PendingWounded >= 3.f || PendingDead >= 1.f))
	{
		MedicalReportCooldown = 8.f;
		FString T;
		if (PendingWounded >= 3.f)
		{
			T = FString::Printf(TEXT("Casualties coming in: %d wounded, %d critical"), FMath::RoundToInt(Crew.Injured), FMath::RoundToInt(Crew.Critical));
			if (Crew.Dead >= 1.f) { T += FString::Printf(TEXT(", %d dead"), FMath::RoundToInt(Crew.Dead)); }
		}
		else
		{
			// Nobody new came in: these are the critical we could not hold.
			T = FString::Printf(TEXT("We've lost %d in sickbay. %d critical still waiting"), FMath::RoundToInt(PendingDead), FMath::RoundToInt(Crew.Critical));
		}
		if (Crew.Critical > Crew.SickbayBeds) { T += TEXT(". Sickbay is full"); }
		Report(EStation::Medical, T + TEXT("."), FLinearColor(1.f, 0.6f, 0.5f), EReportGrade::Warning);
		PendingWounded = 0.f; PendingDead = 0.f;
	}
}

void UShipSystemsComponent::ApplyCasualties(float ThroughShields, float Scale)
{
	if (!bCrewModel || ThroughShields <= 0.f || Crew.Fit <= 0.f || Scale <= 0.f) { return; }
	const float Brace = (Alert == EAlertState::Red ? 0.6f : 1.f) * Scale;
	// The dead come off the fit pool first, so a harder hit never kills fewer; the wounded take what is left.
	const float Dead = FMath::Min(Crew.Fit, FMath::Max(0.f, ThroughShields - 30.f) * 0.04f * Brace);
	const float Wounded = FMath::Min(Crew.Fit - Dead, ThroughShields * WoundedPerHullPoint * Brace);
	const float Crit = Wounded * 0.33f;
	Crew.Fit -= Wounded + Dead; Crew.Injured += Wounded - Crit; Crew.Critical += Crit; Crew.Dead += Dead;
	PendingWounded += Wounded; PendingDead += Dead;
}

bool UShipSystemsComponent::CanResupply(FString& OutWhy, AActor** OutStation) const
{
	AStarshipPawn* S = Ship();
	if (!S) { OutWhy = TEXT("no ship"); return false; }
	AActor* Best = nullptr; double BestD = ResupplyRangeKm * 1e5;
	for (TActorIterator<ASpaceStation> It(S->GetWorld()); It; ++It)
	{
		if (It->IsDying()) { continue; }
		const double D = FVector::Dist(It->GetActorLocation(), S->GetActorLocation());
		if (D < BestD) { BestD = D; Best = *It; }
	}
	if (!Best) { OutWhy = FString::Printf(TEXT("no station within %.0f km"), ResupplyRangeKm); return false; }
	if (!CanResupplyAt(Best, OutWhy)) { return false; }
	if (OutStation) { *OutStation = Best; }
	return true;
}

bool UShipSystemsComponent::CanResupplyAt(const AActor* Station, FString& OutWhy) const
{
	AStarshipPawn* S = Ship();
	const auto* Yard = Cast<ASpaceStation>(Station);
	if (!S || !IsValid(Yard) || Yard->IsDying()) { OutWhy = TEXT("no active station"); return false; }
	if (FVector::Dist(Station->GetActorLocation(), S->GetActorLocation()) > ResupplyRangeKm * 1e5) { OutWhy = FString::Printf(TEXT("we've pulled away from the station, more than %.0f km out"), ResupplyRangeKm); return false; }
	if (S->Movement && S->Movement->GetSpeed() > 2e5) { OutWhy = TEXT("too fast to take on stores, come to all stop"); return false; }
	return true;
}

bool UShipSystemsComponent::BeginResupply()
{
	if (IsResupplying()) { return true; }
	FString Why; AActor* Station = nullptr;
	if (!CanResupply(Why, &Station))
	{
		Report(EStation::Operations, FString::Printf(TEXT("Can't resupply: %s."), *Why), FLinearColor(1.f, 0.7f, 0.5f));
		return false;
	}
	// (A ship in this state is a longer job.)
	ResupplyLeft = ResupplySeconds * (bCrippled ? 3.f : 1.f); ResupplyStation = Station;
	const ASpaceVessel* V = Cast<ASpaceVessel>(Station);
	Report(EStation::Operations, FString::Printf(TEXT("%s has us. Taking on torpedoes, parts and supplies, their repair teams are coming aboard, wounded going across. About %.0f seconds."), V ? *V->GetDisplayName() : TEXT("The station"), ResupplyLeft));
	return true;
}

namespace
{
	// Only completion of station service replaces the temporary plating.
	constexpr float FieldHullLimit = 95.f;
}

void UShipSystemsComponent::TickResupply(float DeltaTime)
{
	if (ResupplyLeft <= 0.f) { return; }
	AStarshipPawn* S = Ship();
	FString Why;
	// The same range and speed that let it start keep it going, against the station that has us.
	if (!S || !CanResupplyAt(ResupplyStation.Get(), Why))
	{
		ResupplyLeft = 0.f;
		Report(EStation::Operations, FString::Printf(TEXT("Resupply broken off: %s."), *Why), FLinearColor(1.f, 0.7f, 0.5f));
		return;
	}
	// Station teams on top of our own: every system four times the team's pace, the hull 1.5 points a second.
	// (A crippled ship is not made whole till the job is done: breaking off leaves her as our own people can have her.)
	for (int32 i = 0; i < Systems.Num(); ++i) { FShipSystemState& St = Systems[i]; St.Integrity = FMath::Max(St.Integrity, FMath::Min(MendsTo((EShipSystem)i), St.Integrity + RepairPerSecond * 4.f * DeltaTime)); }
	S->HullIntegrity = FMath::Max(S->HullIntegrity, FMath::Min(bCrippled ? 40.f : FieldHullLimit, S->HullIntegrity + 1.5f * DeltaTime));
	ResupplyLeft -= DeltaTime;
	if (ResupplyLeft <= 0.f) { FinishResupply(); }
}

void UShipSystemsComponent::FinishResupply()
{
	AStarshipPawn* S = Ship();
	const int32 Replacements = FMath::RoundToInt(Crew.Dead);
	const int32 Treated = FMath::RoundToInt(Crew.Injured + Crew.Critical);
	bCrippled = false;
	Crew.Fit = Crew.Complement; Crew.Injured = 0.f; Crew.Critical = 0.f; Crew.Dead = 0.f;
	Stores.SpareParts = 1.f; Stores.MedicalSupplies = 1.f; bPartsOutReported = false; bSuppliesOutReported = false;
	Parties[0]=Parties[1]=FRepairParty{};
	Jumper=EShipSystem::Count;
	bWarnedHot=false;
	Grid=FGridCondition{};
	Pushed=EShipSystem::Count;
	// (And every load on its own line again, whoever moved it.)
	for (int32 I=0; I<Systems.Num(); ++I) { Lines[I]=FShipConduits{}; Lines[I].Active=I%2; }
	Moved=0;
	for (auto& Told : LineTold) { Told[0]=Told[1]=0; }
	ReactorTold=0;
	for (FShipSystemState& St : Systems) { St.Integrity = 1.f; St.bRepairing=false; }
	AssignTeams();
	for (FHurtTold& H : Hurts) { H = FHurtTold(); }
	for (FOfficer& O : Officers) { O.bInjured = false; O.RecoverSeconds = 0.f; }
	if (S)
	{
		S->HullIntegrity = 100.f;
		if (S->Weapons) { S->Weapons->TorpedoesCarried = Stores.TorpedoCapacity; }
	}
	Report(EStation::Operations, FString::Printf(TEXT("Resupply complete. Full torpedo load, lockers full, all systems at nominal%s%s."),
		Treated ? *FString::Printf(TEXT(", %d wounded transferred to the station's care"), Treated) : TEXT(""),
		Replacements ? *FString::Printf(TEXT(", %d replacements aboard"), Replacements) : TEXT("")), FLinearColor(0.6f, 1.f, 0.6f));
	if (UCrewRosterSubsystem* R = Roster.Get())
	{
		const ASpaceVessel* V = Cast<ASpaceVessel>(ResupplyStation.Get());
		TArray<FString> ServiceReports;
		for (int32 I=0; I<Systems.Num(); ++I) { R->NoteMended(EShipSystem(I)); }
		R->NoteResupplyDone(V ? V->GetDisplayName() : TEXT("the station"), ServiceReports);
		for (const FString& L : ServiceReports) { Report(EStation::Operations, L, FLinearColor(0.6f, 1.f, 0.6f)); }
	}
}

void UShipSystemsComponent::SetTriage(ETriage NewTriage)
{
	Triage = NewTriage;
	Report(EStation::Medical, NewTriage == ETriage::CriticalFirst ? TEXT("Critical cases first. The walking wounded will wait.") : TEXT("Patching up whoever can go back to their post. The critical will have to hold on."));
}

float UShipSystemsComponent::MendsTo(EShipSystem System) const
{
	if (!bCrippled) { return 1.f; }
	switch (System)
	{
	case EShipSystem::Shields: case EShipSystem::Phasers: case EShipSystem::Torpedoes: return 0.25f;
	case EShipSystem::Warp: return 0.45f;   // (warp three, or a little better)
	default: return 0.7f;
	}
}

FString UShipSystemsComponent::Plunder(const ASpaceVessel& By)
{
	const AProceduralStarship* Craft = Cast<AProceduralStarship>(&By); AStarshipPawn* S = Ship();
	if (By.IsA<ABorgCube>()) { return TEXT("They cut a section out of her as neat as a core sample, and then they stopped. I don't think they can see us any more. We aren't worth it to them."); }
	switch (Craft ? SlonkPowers::Of(Craft->GetBuiltClass()) : SlonkPowers::EPower::None)
	{
	case SlonkPowers::EPower::Klingon:
	{
		const int32 Took = S && S->Weapons ? S->Weapons->TorpedoesCarried * 2 / 3 : 0;
		if (Took <= 0) { return TEXT("They went through the magazine, and laughed at what was in it."); }
		S->Weapons->TorpedoesCarried -= Took;
		return FString::Printf(TEXT("They had a boarding party in the magazine before we could stop them: %d torpedoes gone."), Took);
	}
	case SlonkPowers::EPower::Orion:
		Stores.SpareParts *= 0.2f; Stores.MedicalSupplies *= 0.2f;
		return TEXT("They've been through the lockers: parts, medicines, anything that would lift. They left us a receipt.");
	case SlonkPowers::EPower::Romulan: return TEXT("They were in the computers for four minutes. I have to suppose they have the lot: the charts, the codes, the crew list.");
	default: return FString();
	}
}

void UShipSystemsComponent::RestoreDamage(bool bDisabled, TConstArrayView<float> Values, float Charge)
{
	bCrippled = bDisabled;
	for (int32 Index = 0; Index < Systems.Num(); ++Index)
	{
		const float Value = Values.IsValidIndex(Index) && FMath::IsFinite(Values[Index]) ? Values[Index] : 1.f;
		Systems[Index].bRepairing=false;
		Systems[Index].Integrity = FMath::Clamp(Value, 0.f, MendsTo(static_cast<EShipSystem>(Index)));
	}
	Parties[0]=Parties[1]=FRepairParty{};
	Jumper=EShipSystem::Count;
	bWarnedHot=false;
	Grid=FGridCondition{};
	Pushed=EShipSystem::Count;
	Battery = FMath::IsFinite(Charge) ? FMath::Clamp(Charge,0.f,1.f) : 0.f;
	FeedFrom = FeedTo = Auxiliary = EShipSystem::Count;
	for (int32 I=0; I<Systems.Num(); ++I) { Lines[I]=FShipConduits{}; Lines[I].Active=I%2; LineTold[I][0]=LineTold[I][1]=0; DeadLine[I]=0.f; }
	ReactorTold=0;
	Moved=0;
	Working[0]=Working[1]=RepairPriority=TeamTwo=EShipSystem::Count;
	ShieldHeld = EffectAt(EShipSystem::Shields, 1.f);   // (a ship loaded on a cut line has the same moment to switch)
	AssignTeams();
	UpdatePower(0.f);
}

void UShipSystemsComponent::Beaten(const ASpaceVessel& By, bool bStruck)
{
	AStarshipPawn* S = Ship();
	if (!S || (bCrippled && !bStruck)) { return; }
	const AProceduralStarship* Craft = Cast<AProceduralStarship>(&By);
	const FString Who = SlonkWatch::KindOf(By), Took = Plunder(By);
	if (!bStruck)
	{
		bCrippled = true;
		for (int32 i = 0; i < (int32)EShipSystem::Count; ++i) { Systems[i].Integrity = FMath::Min(Systems[i].Integrity, MendsTo((EShipSystem)i)); }
		S->HullIntegrity = FMath::Max(S->HullIntegrity, 1.f);
		ApplyCasualties(150.f);
		Report(EStation::Engineering, TEXT("That's all she can take, Captain. The guns are gone, the shields won't hold, and it's warp three if I hold it together with my hands. She needs a station."), FLinearColor(1.f, 0.35f, 0.3f), EReportGrade::Urgent);
	}
	if (!Took.IsEmpty()) { Report(EStation::Security, Took, FLinearColor(1.f, 0.7f, 0.5f)); }
	if (UCrewRosterSubsystem* R = Roster.Get())
	{
		FCrewExperience E; E.Tag = bStruck ? TEXT("Combat.Struck") : TEXT("Combat.Beaten"); E.Intensity = bStruck ? 0.6f : 0.9f; E.bCaptainsChoice = bStruck;
		E.Group = Craft ? SlonkPowers::KeyOf(By) : FName();
		E.Text = bStruck ? FString::Printf(TEXT("we struck to %s, and she took what she liked"), *SlonkWatch::WithArticle(Who)) : FString::Printf(TEXT("we were beaten by %s, and left to get home as we could"), *SlonkWatch::WithArticle(Who));
		E.Text = E.Text.Left(1).ToUpper() + E.Text.Mid(1);
		R->Experience(E);
	}
	UE_LOG(LogTemp, Log, TEXT("Beaten by %s%s"), *By.GetDisplayName(), bStruck ? TEXT(", having struck to her") : TEXT(""));
}

void UShipSystemsComponent::TakeGift(const ASpaceVessel& From, const FString& At)
{
	const FLinearColor Glad(0.6f, 1.f, 0.6f);
	if (Stores.SpareParts < 0.9f) { Stores.SpareParts = FMath::Min(1.f, Stores.SpareParts + 0.35f); bPartsOutReported = false; Report(EStation::Engineering, TEXT("They've put a crate across to us: spare parts, and some of them better than what I'd be replacing."), Glad); }
	else if (Stores.MedicalSupplies < 0.9f) { Stores.MedicalSupplies = FMath::Min(1.f, Stores.MedicalSupplies + 0.35f); bSuppliesOutReported = false; Report(EStation::Medical, TEXT("There's a case of medicines come across, with a note that I've had to have translated. It says thank you."), Glad); }
	else { Report(EStation::Operations, TEXT("They wouldn't go without leaving us something. There's a case of bottles in the cargo bay, and I haven't asked what's in them."), Glad); }
	if (UCrewRosterSubsystem* R = Roster.Get())
	{
		FCrewExperience E; E.Tag = TEXT("Contact.Friendly"); E.Intensity = 0.4f; E.Group = SlonkPowers::KeyOf(From); E.Place = From.GetDisplayName();
		E.Text = FString::Printf(TEXT("The %s came to find us, for what we did %s"), *From.GetDisplayName(), *At);
		R->Experience(E);
	}
}

float UShipSystemsComponent::Urgency(int32 Index) const
{
	// By what the ship feels: a line on standby costs her nothing yet, and comes
	// after anything in service that is below half. Failing air is before all.
	const auto& Pair=Lines[Index];
	// (Integrity against what can be mended out here: a crippled ship's shields are as whole as they will get.)
	const float Live=FMath::Min(Systems[Index].Integrity/FMath::Max(MendsTo(EShipSystem(Index)),.01f),Pair.Health[Pair.Active]);
	return FMath::Min(Live,.5f+.5f*Pair.Worst())-(Index==int32(EShipSystem::LifeSupport) && Live<.5f ? 1.f : 0.f);
}

bool UShipSystemsComponent::NeedsRepair(EShipSystem Sys) const
{
	return Sys<EShipSystem::Count && (Systems[int32(Sys)].Integrity<MendsTo(Sys) || Conduits(Sys).Worst()<1.f);
}

void UShipSystemsComponent::AssignTeams()
{
	// Reserve both valid assignments first. An idle team helps the
	// worst remaining casualty, without displacing the other team.
	auto NeedsWork = [this](EShipSystem Sys) { return NeedsRepair(Sys); };
	const EShipSystem Prior[2]={Working[0],Working[1]};
	Working[0] = NeedsWork(RepairPriority) ? RepairPriority : EShipSystem::Count;
	Working[1] = NeedsWork(TeamTwo) ? TeamTwo : EShipSystem::Count;
	// Finish a dispatch before chasing a worse reading on another deck.
	// An explicit order can still recall either crew immediately.
	for (int32 I=0; I<2; ++I)
	{
		if (Working[I]==EShipSystem::Count && NeedsWork(Prior[I]) && Working[1-I]!=Prior[I]) { Working[I]=Prior[I]; }
	}
	// Except for the air. When it is failing and nobody is on it, the chief takes the
	// crew with the lesser job off it, though never off one the captain gave.
	const EShipSystem Air=EShipSystem::LifeSupport;
	if (NeedsWork(Air) && Urgency(int32(Air))<0.f && Working[0]!=Air && Working[1]!=Air)
	{
		int32 Spare=INDEX_NONE;
		float Least=-1.f;
		for (int32 I=0; I<2; ++I)
		{
			const bool bOrdered=Working[I]!=EShipSystem::Count && Working[I]==(I==0 ? RepairPriority : TeamTwo);
			const float Need=Working[I]==EShipSystem::Count ? 2.f : Urgency(int32(Working[I]));
			if (!bOrdered && Need>Least) { Least=Need; Spare=I; }
		}
		if (Spare!=INDEX_NONE) { Working[Spare]=Air; }
	}
	for (EShipSystem& Job : Working)
	{
		if (Job!=EShipSystem::Count) { continue; }
		float Worst = 1.f;
		for (int32 i=0; i<Systems.Num(); ++i)
		{
			const auto Sys = EShipSystem(i);
			const float Condition=Urgency(i);
			if (Sys!=Working[0] && Sys!=Working[1] && NeedsWork(Sys) && Condition<Worst)
			{
				Worst = Condition;
				Job = Sys;
			}
		}
	}
	DispatchTeams();
}

void UShipSystemsComponent::TickRepairs(float DeltaTime)
{
	for (FCompartment& K : Compartments) { K.Damage = FMath::Max(0.f, K.Damage - RepairPerSecond * 0.6f * CrewFactor() * DeltaTime); }
	AssignTeams();
	const float AtSite[2]={MoveTeam(0,DeltaTime),MoveTeam(1,DeltaTime)};
	// Nothing broken: the team patches the hull, slowly.
	if (Working[0]==EShipSystem::Count && Working[1]==EShipSystem::Count)
	{
		if (AStarshipPawn* S = Ship())
		{
			const float Whole = bCrippled ? 40.f : FieldHullLimit;
			const float PartsK = Stores.SpareParts > 0.f ? 1.f : 0.25f;
			const float Work = RepairPerSecond * 25.f * CrewFactor() * PartsK * DeltaTime;
			if (S->HullIntegrity < Whole)
			{
				const float Before = S->HullIntegrity;
				S->HullIntegrity = FMath::Min(Whole, S->HullIntegrity + Work);
				Stores.SpareParts = FMath::Max(0.f, Stores.SpareParts - (S->HullIntegrity - Before) / 100.f * 0.12f);
				if (Stores.SpareParts <= 0.f && !bPartsOutReported) { bPartsOutReported = true; Report(EStation::Engineering, TEXT("We're out of spare parts. I'm stripping what I can from the shuttles and the lounge."), FLinearColor(1.f, 0.6f, 0.4f)); }
				if (S->HullIntegrity >= Whole) { Report(EStation::Engineering, TEXT("Hull stabilized. We'll need station service to replace the temporary plating."), FLinearColor(0.6f, 1.f, 0.6f)); }
			}
			else if (S->HullIntegrity<100.f && !IsUnderFire())
			{
				UHullScarComponent::PlateAtSea(S,Work);
			}
		}
	}
	for (int32 i = 0; i < (int32)EShipSystem::Count; ++i)
	{
		FShipSystemState& St = Systems[i];
		const int32 Team = WorkingTeam(EShipSystem(i));
		const float Best = MendsTo((EShipSystem)i);
		St.bRepairing = Team && TeamETA(Team)<=0.f;
		if (!Team || AtSite[Team-1]<=0.f) { continue; }
		if (St.Integrity < Best || Lines[i].Worst()<1.f)
		{
			const float Before = St.Integrity;
			// Repairs use spare parts; with the lockers empty the team cannibalises, at a quarter of the pace.
			const float PartsK = Stores.SpareParts > 0.f ? 1.f : 0.25f;
			const float Work = RepairPerSecond * (Team==1 ? 1.f : .67f) * CrewFactor() * PartsK * AtSite[Team-1];
			// Split a single work budget. Chassis repairs keep progressing even with two broken lines.
			const float Need = FMath::Max(0.f,Best-Before);
			const float Used = RepairConduits(i, Work-FMath::Min(Need,Work*.4f));
			St.Integrity += FMath::Min(Need,Work-Used);
			Stores.SpareParts = FMath::Max(0.f, Stores.SpareParts - (Used+St.Integrity-Before) * 0.12f);
			if (Stores.SpareParts <= 0.f && !bPartsOutReported) { bPartsOutReported = true; Report(EStation::Engineering, TEXT("We're out of spare parts. I'm stripping what I can from the shuttles and the lounge."), FLinearColor(1.f, 0.6f, 0.4f)); }
			if (St.Integrity>=Best && Lines[i].Worst()>=1.f && Team)
			{
				St.bRepairing=false; Working[Team-1]=EShipSystem::Count;
				if (bCrewModel && Roster.IsValid()) { Roster->NoteMended(EShipSystem(i)); }
			}
			if (Lines[i].Worst()>=1.f && Hurts[i].Mended(St.Integrity))
			{
				Report(EStation::Engineering, FString::Printf(TEXT("%s back to full."), *SystemName((EShipSystem)i)), FLinearColor(0.6f, 1.f, 0.6f));
				if (UCrewRosterSubsystem* R = Roster.Get()) { R->NoteRepair(SystemName((EShipSystem)i), IsUnderFire()); }
			}
		}
	}
}

int32 UShipSystemsComponent::PickRandomSystem() const
{
	// By weight; the big systems are big targets.
	static const float Weights[(int32)EShipSystem::Count] = { 2.f, 2.f, 1.f, 1.5f, 1.5f, 1.f, 0.7f };
	float Total = 0.f; for (float W : Weights) { Total += W; }
	float Pick = FMath::FRand() * Total;
	for (int32 i = 0; i < (int32)EShipSystem::Count; ++i) { Pick -= Weights[i]; if (Pick <= 0.f) { return i; } }
	return 0;
}

void UShipSystemsComponent::DamageSystem(int32 Hit, float Loss, const FString& Where)
{
	FShipSystemState& St = Systems[Hit];
	const float Before = St.Integrity;
	St.Integrity = FMath::Max(0.f, St.Integrity - Loss);
	AssignTeams();
	UpdatePower(0.f);
	if (Hurts[Hit].IsNews(Before, St.Integrity) && ReportCooldown[Hit] <= 0.f)
	{
		ReportCooldown[Hit] = 6.f; Hurts[Hit].Tell(St.Integrity);
		const int32 Pct = FMath::RoundToInt(St.Integrity * 100.f);
		const FString Lead = Where.IsEmpty() ? FString() : FString::Printf(TEXT("Hit in %s: "), *Where.ToLower());
		Report(EStation::Engineering, Lead + (St.Integrity <= 0.f ? FString::Printf(TEXT("%s are out!"), *SystemName((EShipSystem)Hit))
			: FString::Printf(TEXT("%s at %d percent."), *SystemName((EShipSystem)Hit), Pct)), FLinearColor(1.f, 0.7f, 0.5f), St.Integrity <= 0.f ? EReportGrade::Urgent : EReportGrade::Routine);
	}
}

void UShipSystemsComponent::OnHit(float Applied, float ThroughShields)
{
	// No position (crush, scripted): the old spread.
	if (ThroughShields <= 0.f) { return; }
	if (UCrewRosterSubsystem* R = Roster.Get()) { R->NoteHitCompartment(FString()); }
	ApplyCasualties(ThroughShields);
	InjureOfficer(ThroughShields, nullptr);
	DamageSystem(PickRandomSystem(), ThroughShields * DamagePerHullPoint * (Alert == EAlertState::Red ? 0.5f : 1.f), FString());
}

void UShipSystemsComponent::OnHitAt(float Applied, float ThroughShields, const FVector& LocalPoint, const FVector& LocalDir)
{
	if (ThroughShields <= 0.f) { return; }
	AStarshipPawn* S = Ship();
	const int32 Ki = SlonkCompartments::Hit(Compartments, LocalPoint, LocalDir, S ? S->GetShipLengthCm() : 30500.f);
	if (Ki == INDEX_NONE) { OnHit(Applied, ThroughShields); return; }
	FCompartment& K = Compartments[Ki];
	const float Loss = ThroughShields * DamagePerHullPoint * (Alert == EAlertState::Red ? 0.5f : 1.f);
	K.Damage = FMath::Min(1.f, K.Damage + Loss * 2.5f);
	K.LastHitTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	// Local Y is negative to port. Even a hit in an unpowered space
	// can break the line running to the nearest machinery compartment.
	EShipSystem Load=K.System;
	if (Load==EShipSystem::Count)
	{
		double BestDistance=TNumericLimits<double>::Max();
		for (const auto& Bay : Compartments)
		{
			if (Bay.System==EShipSystem::Count) { continue; }
			const double Distance=Bay.Box().ComputeSquaredDistanceToPoint(LocalPoint);
			if (Distance<BestDistance) { BestDistance=Distance; Load=Bay.System; }
		}
	}
	// A penetrating hit also stresses the trunk on the struck side. Only the
	// reactor and engineering spaces can take generating capacity off line.
	float& Trunk=LocalPoint.Y>0.0 ? Grid.Starboard : Grid.Port;
	// (By what the hit is worth: at half as much again, a fight on the port side left the shields under a third.)
	Trunk=FMath::Max(0.f,Trunk-Loss);
	if (K.Station==EStation::Engineering || K.Name==TEXT("Reactor"))
	{
		// (By no more than her systems lose: at three times it, one enemy abeam put out every light in a ship
		// with half her hull left.)
		Grid.Reactor=FMath::Max(0.f,Grid.Reactor-Loss);
		if (const int32 Step=DamageStep(Grid.Reactor); Step>ReactorTold)
		{
			ReactorTold=Step;
			Report(EStation::Engineering,FString::Printf(TEXT("Reactor damaged. Rated output %.0f percent."),100.f*Grid.Reactor),FLinearColor(1.f,.57f,.3f),EReportGrade::Warning);
		}
	}
	DamageConduit(Load,LocalPoint.Y>0.0 ? 1 : 0,Loss*8.f);
	if (K.System != EShipSystem::Count) { DamageSystem((int32)K.System, Loss * 0.7f, K.Name); DamageSystem(PickRandomSystem(), Loss * 0.3f, FString()); }
	else { DamageSystem(PickRandomSystem(), Loss * 0.4f, K.Name); }
	// Casualties follow the people: a hit on the quarters hurts twice the usual, one on a nacelle under half.
	if (UCrewRosterSubsystem* R = Roster.Get()) { R->NoteHitCompartment(K.Name); }
	ApplyCasualties(ThroughShields, FMath::Clamp(0.4f + K.CrewShare * 10.f, 0.4f, 2.f));
	InjureOfficer(ThroughShields, &K);
}

void UShipSystemsComponent::MarkHit(const FVector& LocalPoint, int32 Facing, bool bThrough)
{
	RecentHits.Add({ LocalPoint, GetWorld() ? (float)GetWorld()->GetTimeSeconds() : 0.f, Facing, bThrough });
	if (RecentHits.Num() > 12) { RecentHits.RemoveAt(0); }
}

void UShipSystemsComponent::InjureOfficer(float ThroughShields, const FCompartment* Where)
{
	// A heavy hit can put a senior officer in sickbay, or worse: only the ones whose post is where it landed.
	// Craft without the crew model (the shuttle) keep their borrowed staff out of it.
	if (!bCrewModel || ThroughShields <= 40.f || FMath::FRand() >= ThroughShields / 400.f) { return; }
	TArray<int32> Up;
	for (int32 i = 0; i < Officers.Num(); ++i)
	{
		if (!Officers[i].OnDuty()) { continue; }
		if (Where)
		{
			const EStation St = Officers[i].Station;
			const bool bBridgePost = St == EStation::Tactical || St == EStation::Helm || St == EStation::Operations || St == EStation::Science;
			if (!(Where->Station == St || (Where->bBridge && bBridgePost))) { continue; }
		}
		Up.Add(i);
	}
	if (Up.Num() == 0) { return; }
	FOfficer& O = Officers[Up[FMath::RandHelper(Up.Num())]];
	const FString Who = FString::Printf(TEXT("%s %s"), *O.Rank, *O.Name);
	// The officer is one of the crew: the counts move with them, so the roster finds them in the counts rather
	// than undoing the wound on the next tick.
	if (ThroughShields > 100.f && FMath::FRand() < 0.15f)
	{
		O.bLost = true;
		if (Crew.Fit >= 1.f) { Crew.Fit -= 1.f; Crew.Dead += 1.f; }
		Report(EStation::Medical, FString::Printf(TEXT("%s is dead, Captain. %s has %s."), *Who, *O.Acting, *StationName(O.Station).ToLower()), FLinearColor(1.f, 0.4f, 0.4f), EReportGrade::Warning);
		if (UCrewRosterSubsystem* R = Roster.Get()) { R->NoteHeadHurt(UCrewRosterSubsystem::DepartmentOf(O.Station), true, 0.f); }
	}
	else
	{
		O.bInjured = true; O.RecoverSeconds = 90.f + ThroughShields;
		if (Crew.Fit >= 1.f) { Crew.Fit -= 1.f; Crew.Injured += 1.f; }
		Report(EStation::Medical, FString::Printf(TEXT("%s is down, we have them in sickbay. %s has %s."), *Who, *O.Acting, *StationName(O.Station).ToLower()), FLinearColor(1.f, 0.6f, 0.5f), EReportGrade::Warning);
		if (UCrewRosterSubsystem* R = Roster.Get()) { R->NoteHeadHurt(UCrewRosterSubsystem::DepartmentOf(O.Station), false, O.RecoverSeconds); }
	}
}

void UShipSystemsComponent::BuildCompartments()
{
	AStarshipPawn* S = Ship();
	if (!S) { return; }
	SlonkCompartments::BuildRefit(Compartments, S->GetShipLengthCm(), S->TorpedoTubeCentre, S->ShuttleBayOffset, S->BridgeCameraOffset);
}

FString UShipSystemsComponent::FacingName(int32 F)
{
	return F == 0 ? TEXT("forward") : F == 1 ? TEXT("aft") : F == 2 ? TEXT("port") : F == 3 ? TEXT("starboard") : TEXT("even");
}

void UShipSystemsComponent::ReinforceShields(int32 Facing)
{
	const int32 Was = ReinforcedFacing;
	ReinforcedFacing = FMath::Clamp(Facing, -1, 3);
	// The grid moves its charge, it does not throw it away: the same total, shared out in the new facings' proportions
	// (the four limits always sum to four times the ship's figure, so the share fits under each one).
	if (AStarshipPawn* S = Ship(); S && ReinforcedFacing != Was)
	{
		const float Total = S->ShieldFacing[0] + S->ShieldFacing[1] + S->ShieldFacing[2] + S->ShieldFacing[3];
		ApplyEffects();
		const float SumMax = S->ShieldFacingMax[0] + S->ShieldFacingMax[1] + S->ShieldFacingMax[2] + S->ShieldFacingMax[3];
		if (SumMax > 0.f) { for (int32 i = 0; i < 4; ++i) { S->ShieldFacing[i] = FMath::Min(S->ShieldFacingMax[i], Total * S->ShieldFacingMax[i] / SumMax); } }
		S->ShieldStrength = (S->ShieldFacing[0] + S->ShieldFacing[1] + S->ShieldFacing[2] + S->ShieldFacing[3]) * 0.25f;
	}
	const AStarshipPawn* Craft = Ship();
	Report(EStation::Tactical, (ReinforcedFacing < 0 ? FString(TEXT("Shields balanced on all facings")) : FString::Printf(TEXT("Reinforcing the %s shield"), *FacingName(ReinforcedFacing)))
		+ (Craft && !Craft->ShieldsOrdered() ? TEXT(", when they go up.") : TEXT(".")));
}

void UShipSystemsComponent::SetAlert(EAlertState NewAlert, bool bByWatch)
{
	if (const AStarshipPawn* S = Ship(); S && S->Watch && !bByWatch) { S->Watch->CaptainSets(NewAlert); }   // (given again, it is the captain's order now)
	if (Alert == NewAlert) { return; }
	Alert = NewAlert;
	if (UCrewRosterSubsystem* R = Roster.Get()) { R->NoteAlert(Alert); }
	if (bByWatch) { return; }
	switch (Alert)
	{
	case EAlertState::Red:
		Report(EStation::Tactical, UCrewSpeech::RedAlert(), FLinearColor(1.f, 0.35f, 0.3f), EReportGrade::Urgent);
		// Predict the next all-clear without playing it, changing the log or advancing the take.
		PredictStation(*this, EStation::Tactical, StandDown);
		break;
	case EAlertState::Yellow:
		Report(EStation::Tactical, YellowCall, FLinearColor(1.f, 0.85f, 0.4f));
		PredictStation(*this, EStation::Engineering, DivertCall(EShipSystem::Shields));
		PredictStation(*this, EStation::Tactical, ShieldFeed, ECrewSpeechAct::Acknowledgement);
		break;
	default: Report(EStation::Tactical, StandDown, FLinearColor(0.6f, 1.f, 0.6f)); break;
	}
}

void UShipSystemsComponent::HandOverConn()
{
	if (Conn != EStation::Count) { return; }
	for (EStation St : { EStation::Tactical, EStation::Helm, EStation::Science, EStation::Operations })
	{
		const FOfficer* O = OfficerAt(St);
		if (O && O->OnDuty())
		{
			Conn = St;
			Report(St, TEXT("I have the conn, Captain."), FLinearColor(1.f, 0.85f, 0.5f));
			return;
		}
	}
	// Everyone senior is in sickbay or lost: the acting helm officer holds her.
	Conn = EStation::Helm;
	Report(EStation::Helm, TEXT("Helm has the conn, sir."), FLinearColor(1.f, 0.85f, 0.5f));
}

void UShipSystemsComponent::TakeConn()
{
	if (Conn == EStation::Count) { return; }
	const EStation Was = Conn;
	Conn = EStation::Count;
	Report(Was, TEXT("Captain has the conn."), FLinearColor(1.f, 0.85f, 0.5f));
}

FString UShipSystemsComponent::ConnName() const
{
	if (Conn == EStation::Count) { return TEXT("the captain"); }
	const FOfficer* O = OfficerAt(Conn);
	return O ? O->Speaker() : StationName(Conn);
}

float UShipSystemsComponent::WitsAt(EStation Station) const
{
	const UCrewRosterSubsystem* R = Roster.Get();
	const ECrewDepartment D = UCrewRosterSubsystem::DepartmentOf(Station);
	return R ? WitsOf(R->Head(D), R->Second(D), Station) : WitsForTest;
}

float UShipSystemsComponent::WitsOf(const FCrewMember* Head, const FCrewMember* Second, EStation Station)
{
	// (With neither fit to stand it, somebody else has an eye on the board, and is slow.)
	const FCrewMember* M = Head && Head->IsFit() ? Head : Second && Second->IsFit() ? Second : nullptr;
	return M ? FMath::Clamp((UCrewRosterSubsystem::Able(*M, UCrewRosterSubsystem::SkillOf(UCrewRosterSubsystem::DepartmentOf(Station))) - 20.f) / 60.f, 0.f, 1.f) : 0.f;
}

void UShipSystemsComponent::ReportPower(EShipSystem Load, float Before, const FString& Words)
{
	const FLinearColor Color(.75f, .9f, 1.f);
	const uint64 Turn = ReportLine(EStation::Engineering, Words, Color, EReportGrade::Routine, 0);
	const auto& After = GetSystem(Load);
	if (!Turn || After.Integrity <= 0.f || After.Power <= Before + .001f) { return; }
	PredictStation(*this, EStation::Engineering, BalancedCall);
	// Confirm the actual feed. This says nothing about weapons readiness or shield state.
	for (const auto& Feed : PowerReplies)
	{
		if (Feed.Load == Load) { ReportLine(Feed.Post, Feed.Reply, Color, EReportGrade::Routine, Turn); break; }
	}
}

void UShipSystemsComponent::DivertPower(EShipSystem To)
{
	if (To>=EShipSystem::Count) { return; }
	if (const FString No=CheckDivert(To); !No.IsEmpty()) { Report(EStation::Engineering,No); return; }
	const float Before=GetSystem(To).Power;
	FeedFrom = EShipSystem::Count;
	FeedTo = To;
	UpdatePower(0.f);
	CreditTransfer(To,Before);
	ReportPower(To, Before, DivertCall(To));
}

void UShipSystemsComponent::BalancePower()
{
	Jumper=EShipSystem::Count;
	FinishBurst(EShipOrderResult::Secured);
	FeedFrom = FeedTo = Auxiliary = EShipSystem::Count;
	UpdatePower(0.f);
	Report(EStation::Engineering, BalancedCall);
}

void UShipSystemsComponent::SetRepairPriority(EShipSystem System)
{
	if (System>EShipSystem::Count) { return; }
	if (System==EShipSystem::Count) { TeamTwo=EShipSystem::Count; }
	else if (System==TeamTwo) { TeamTwo=RepairPriority; }
	RepairPriority = System;
	AssignTeams();
	if (bCrewModel && Roster.IsValid() && System != EShipSystem::Count && Working[0]==System)
	{
		Roster->NoteAdviceAction(ECrewAdvice::Repair, System);
	}
	if (System == EShipSystem::Count) { Report(EStation::Engineering, TEXT("Damage control on the worst of it, as I see fit.")); }
	else if (Working[0]==System) { Report(EStation::Engineering, TEXT("Team one. ")+TeamStatus(1)); }
	else { Report(EStation::Engineering, SystemName(System)+TEXT(" ready. Team one will prioritize any new damage there.")); }
}

bool UShipSystemsComponent::HandleOrder(const TArray<FString>& Args, FString& OutReply)
{
	// Args[0] is "order"; the rest is the order.
	if (Args.Num() < 2) { OutReply = TEXT("order alert red|yellow|green | power <system>|balance | repair <system>|auto"); return false; }
	const FString What = Args[1].ToLower();
	const FString Arg = Args.Num() > 2 ? Args[2].ToLower() : FString();
	EShipSystem Sys;
	if (What == TEXT("alert") || What == TEXT("red") || What == TEXT("yellow") || What == TEXT("green"))
	{
		const FString Level = What == TEXT("alert") ? Arg : What;
		if (Level.StartsWith(TEXT("red"))) { SetAlert(EAlertState::Red); }
		else if (Level.StartsWith(TEXT("yel"))) { SetAlert(EAlertState::Yellow); }
		else if (Level.StartsWith(TEXT("gre")) || Level.StartsWith(TEXT("stand"))) { SetAlert(EAlertState::Green); }
		else { OutReply = TEXT("alert red|yellow|green"); return false; }
		return true;
	}
	if (What == TEXT("power"))
	{
		if (Arg == TEXT("balance") || Arg == TEXT("normal")) { BalancePower(); return true; }
		if (ParseSystem(Arg, Sys)) { DivertPower(Sys); return true; }
		OutReply = TEXT("power shields|phasers|torpedoes|warp|impulse|sensors|life|balance"); return false;
	}
	if (What == TEXT("balance")) { BalancePower(); return true; }
	if (What == TEXT("repair"))
	{
		if (Arg == TEXT("auto") || Arg.IsEmpty()) { SetRepairPriority(EShipSystem::Count); return true; }
		if (ParseSystem(Arg, Sys)) { SetRepairPriority(Sys); return true; }
		OutReply = TEXT("repair <system>|auto"); return false;
	}
	if (What == TEXT("report") || What == TEXT("status"))
	{
		FString R;
		for (int32 i = 0; i < (int32)EShipSystem::Count; ++i)
		{
			R += FString::Printf(TEXT("%s %d%% (%d%% power)%s  "), *SystemName((EShipSystem)i), FMath::RoundToInt(Systems[i].Integrity * 100.f), FMath::RoundToInt(Systems[i].Power * 100.f), Systems[i].bRepairing ? TEXT(" repairing") : TEXT(""));
		}
		Report(EStation::Engineering, R + FString::Printf(TEXT("Parts %d%%."), FMath::RoundToInt(Stores.SpareParts * 100.f)));
		Report(EStation::Medical, FString::Printf(TEXT("%d fit for duty, %d wounded, %d critical, %d dead. Sickbay %d of %d beds, supplies %d%%. Atmosphere %d%%."),
			FMath::RoundToInt(Crew.Fit), FMath::RoundToInt(Crew.Injured), FMath::RoundToInt(Crew.Critical), FMath::RoundToInt(Crew.Dead), SickbayInUse(), Crew.SickbayBeds, FMath::RoundToInt(Stores.MedicalSupplies * 100.f), FMath::RoundToInt(Atmosphere * 100.f)));
		return true;
	}
	if (What == TEXT("triage"))
	{
		if (Arg.StartsWith(TEXT("crit"))) { SetTriage(ETriage::CriticalFirst); return true; }
		if (Arg.StartsWith(TEXT("walk")) || Arg.StartsWith(TEXT("duty"))) { SetTriage(ETriage::WalkingWounded); return true; }
		OutReply = TEXT("triage critical|walking"); return false;
	}
	if (What == TEXT("shields") || What == TEXT("reinforce"))
	{
		if (Arg.StartsWith(TEXT("fore")) || Arg.StartsWith(TEXT("forw")) || Arg.StartsWith(TEXT("front"))) { ReinforceShields(0); return true; }
		if (Arg.StartsWith(TEXT("aft")) || Arg.StartsWith(TEXT("rear"))) { ReinforceShields(1); return true; }
		if (Arg.StartsWith(TEXT("port"))) { ReinforceShields(2); return true; }
		if (Arg.StartsWith(TEXT("star"))) { ReinforceShields(3); return true; }
		if (Arg.StartsWith(TEXT("even")) || Arg.StartsWith(TEXT("bal")) || Arg.IsEmpty()) { ReinforceShields(-1); return true; }
		OutReply = TEXT("shields fore|aft|port|starboard|even"); return false;
	}
	if (What == TEXT("resupply"))
	{
		if (BeginResupply()) { return true; }
		CanResupply(OutReply);
		OutReply = TEXT("resupply: ") + OutReply;
		return false;
	}
	OutReply = TEXT("order alert|power|repair|shields|report|triage|resupply");
	return false;
}
