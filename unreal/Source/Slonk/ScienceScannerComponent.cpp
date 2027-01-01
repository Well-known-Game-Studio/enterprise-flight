// Slonk - science sensors.

#include "ScienceScannerComponent.h"
#include "ReadingsComponent.h"
#include "SpaceTarget.h"
#include "CloakContact.h"
#include "ContactWatch.h"
#include "VesselDesign.h"
#include "SlonkUIRoot.h"
#include "CrewRoster.h"
#include "PlanetBody.h"
#include "StarBody.h"
#include "StarSystem.h"
#include "Aurora.h"
#include "SpaceWeather.h"
#include "HotGround.h"
#include "IcePlumes.h"
#include "LandModel.h"
#include "GameClock.h"
#include "Exploration.h"
#include "Impactor.h"
#include "GlassWorld.h"
#include "Leviathan.h"
#include "BeltField.h"
#include "Nebula.h"
#include "SpaceVessel.h"
#include "Missions.h"
#include "ShipConduct.h"
#include "BorgCube.h"
#include "StarshipPawn.h"
#include "WarpDriveComponent.h"
#include "StarshipMovementComponent.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/Crc.h"

namespace
{
	const TCHAR* StarClassName(EStarClass C)
	{
		switch (C)
		{
		case EStarClass::M: return TEXT("M, red dwarf");
		case EStarClass::K: return TEXT("K, orange dwarf");
		case EStarClass::G: return TEXT("G, yellow dwarf");
		case EStarClass::F: return TEXT("F, yellow-white");
		case EStarClass::A: return TEXT("A, blue-white");
		case EStarClass::WhiteDwarf: return TEXT("D, white dwarf");
		default: return TEXT("unknown");
		}
	}

	int32 StarTemperatureK(EStarClass C)
	{
		switch (C)
		{
		case EStarClass::M: return 3300;
		case EStarClass::K: return 4800;
		case EStarClass::G: return 5700;
		case EStarClass::F: return 6800;
		case EStarClass::A: return 9000;
		case EStarClass::WhiteDwarf: return 15000;
		default: return 5000;
		}
	}

	/** Surface gravity in g. */
	double GravityG(const APlanetBody* P) { return P ? P->GetSurfaceGravityCmS2() / 981.0 : 0.0; }

	/** A Starfleet planetary class and short description for a world. */
	FString WorldClass(const APlanetBody* P)
	{
		const FPlanetStyle& S = P->Style;
		switch (P->ResolvedArchetype)
		{
		case EPlanetArchetype::GasGiant: return TEXT("Class J gas giant");
		case EPlanetArchetype::IceGiant: return TEXT("Class I ice giant");
		case EPlanetArchetype::Ocean: return TEXT("Class O ocean world");
		case EPlanetArchetype::Desert: return TEXT("Class H desert world");
		case EPlanetArchetype::Ice: return TEXT("Class P glaciated world");
		case EPlanetArchetype::Lava: return TEXT("Class Y volcanic world");
		case EPlanetArchetype::Venus: return TEXT("Class N greenhouse world");
		case EPlanetArchetype::Mars: return TEXT("Class K marginal world");
		case EPlanetArchetype::Moon:
			switch (P->ResolvedMoonKind)
			{
			case EMoonKind::Icy: return TEXT("Class P ice moon");
			case EMoonKind::Lava: return TEXT("Class Y volcanic moon");
			default: return TEXT("Class D rocky moon");
			}
		default:
			return (S.bAtmosphere && S.SeaLevel > 0.1f) ? TEXT("Class M terrestrial world") : TEXT("Class L terrestrial world");
		}
	}

	FString Km(double Cm)
	{
		const double KmV = Cm / 1.0e5;
		if (KmV >= 1.0e6) { return FString::Printf(TEXT("%.2f million km"), KmV / 1.0e6); }
		if (KmV >= 1000.0) { return FString::Printf(TEXT("%.0f km"), KmV); }
		return FString::Printf(TEXT("%.1f km"), KmV);
	}
}

UScienceScannerComponent::UScienceScannerComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// Star, Planet, Moon, Station, Ship, Hostile, Belt, Nebula, Surface; (a mission's reward is no scan); what was on no chart.
	SecondsByKind = { 15.f, 12.f, 8.f, 6.f, 5.f, 5.f, 8.f, 12.f, 10.f, 1.f, 8.f };
}

float UScienceScannerComponent::Duration() const
{
	const int32 I = (int32)Kind;
	const float S = SecondsByKind.IsValidIndex(I) ? SecondsByKind[I] : 10.f;
	return FMath::Max(S / FMath::Max(SpeedFactor, 0.05f), 0.5f) * (bQuiet ? QuietTimes : 1.f);
}

float UScienceScannerComponent::Roll(const FString& Key, int32 Salt)
{
	const uint32 H = FCrc::StrCrc32(*Key) ^ (0x9E3779B9u * (uint32)(Salt + 1));
	return (float)((H * 2654435761u) >> 8) / 16777216.f;
}

bool UScienceScannerComponent::ClassifyTarget(const AActor* Actor, EScanKind& OutKind)
{
	if (!Actor) { return false; }
	if (const ASpaceVessel* V = Cast<ASpaceVessel>(Actor); (V && V->bReading) || Actor->IsA<AReadingMark>() || (Actor->IsA<ASpaceTarget>() && UReadingsComponent::FindIn(Actor, Actor))) { OutKind = EScanKind::Find; return true; }
	if (const APlanetBody* P = Cast<APlanetBody>(Actor)) { OutKind = P->IsMoon() ? EScanKind::Moon : EScanKind::Planet; return true; }
	if (Actor->IsA<AStarBody>()) { OutKind = EScanKind::Star; return true; }
	if (Actor->IsA<ABorgCube>()) { OutKind = EScanKind::Hostile; return true; }
	if (Actor->IsA<ASpaceStation>()) { OutKind = EScanKind::Station; return true; }
	if (Actor->IsA<ASpaceVessel>() || Actor->IsA<AStarshipPawn>()) { OutKind = EScanKind::Ship; return true; }
	if (Actor->IsA<ABeltField>() || Actor->IsA<AImpactor>()) { OutKind = EScanKind::Belt; return true; }
	if (Actor->IsA<ANebula>()) { OutKind = EScanKind::Nebula; return true; }
	return false;
}

FString UScienceScannerComponent::SystemNameAt(const UWorld* World, const FVector& Location)
{
	if (const AStarSystem* Sys = AStarSystem::Nearest(const_cast<UWorld*>(World), Location))
	{
		if (Sys->DistanceFrom(Location) <= Sys->RadiusCm * 4.0) { return Sys->SystemName; }
	}
	return TEXT("Deep space");
}

FString UScienceScannerComponent::KeyFor(const AActor* Actor, const FString& Label)
{
	// (What was on no chart is known by where it was found: it is called one thing today and another tomorrow.)
	// (One that was put there by hand, for a film, has no place of its own.)
	if (const UReadingsComponent::FHeld* H = UReadingsComponent::FindIn(Actor, Actor)) { return TEXT("find/") + (H->T.Key.IsEmpty() ? FString::Printf(TEXT("laid:%d:%d"), (int32)H->T.Kind, H->T.Seed) : H->T.Key); }
	return UScienceLogSubsystem::MakeKey(SystemNameAt(Actor->GetWorld(), Actor->GetActorLocation()), Label);
}

void UScienceScannerComponent::SurveyKeys(const UWorld* World, const FVector& Location, FString& OutSystem, TArray<FString>& OutKeys)
{
	OutKeys.Reset();
	OutSystem = SystemNameAt(World, Location);
	const AStarSystem* Sys = AStarSystem::Nearest(const_cast<UWorld*>(World), Location);
	if (!Sys || OutSystem == TEXT("Deep space")) { return; }
	auto StarLabel = [](const AStarBody* S) { return S->StarName.IsEmpty() ? S->GetActorNameOrLabel() : S->StarName; };
	if (Sys->Star) { OutKeys.Add(UScienceLogSubsystem::MakeKey(OutSystem, StarLabel(Sys->Star))); }
	if (Sys->Companion) { OutKeys.Add(UScienceLogSubsystem::MakeKey(OutSystem, StarLabel(Sys->Companion))); }
	for (const APlanetBody* P : Sys->Planets)
	{
		if (P && !P->IsMoon()) { OutKeys.Add(UScienceLogSubsystem::MakeKey(OutSystem, P->GetDisplayName())); }
	}
}

bool UScienceScannerComponent::InRange(const AActor* Actor, EScanKind K, double& OutDistCm, double& OutRangeCm) const
{
	const AActor* Owner = GetOwner();
	if (!Owner || !Actor) { return false; }
	if (!SlonkCloak::CanTrack(Actor)) { OutDistCm = OutRangeCm = 0.; return false; }
	const FVector ShipLoc = Owner->GetActorLocation();
	const FVector To = Actor->GetActorLocation() - ShipLoc;
	switch (K)
	{
	case EScanKind::Planet:
	case EScanKind::Moon:
	case EScanKind::Surface:
	{
		const APlanetBody* P = CastChecked<APlanetBody>(Actor);
		OutDistCm = To.Size() - P->GetRadiusCm();
		OutRangeCm = FMath::Max((double)WorldRangeRadii * P->GetRadiusCm(), WorldMinRangeCm);
		break;
	}
	case EScanKind::Star:
	{
		const AStarBody* S = CastChecked<AStarBody>(Actor);
		OutDistCm = To.Size() - S->GetRadiusCm();
		OutRangeCm = StarRangeAu * AStarSystem::AuCm;
		break;
	}
	case EScanKind::Belt:
	{
		// Distance from the ring's centre line, in the belt's own plane; a lone rock (an impactor) from its surface.
		if (const ABeltField* B = Cast<ABeltField>(Actor))
		{
			const FVector Rel = B->GetActorTransform().InverseTransformPosition(ShipLoc);
			const double Radial = FMath::Abs(FVector2D(Rel.X, Rel.Y).Size() - B->BeltRadiusCm);
			OutDistCm = FMath::Sqrt(Radial * Radial + Rel.Z * Rel.Z);
			OutRangeCm = BeltRangeHalfWidths * B->BeltHalfWidthCm;
		}
		else
		{
			const AImpactor* I = CastChecked<AImpactor>(Actor);
			OutDistCm = To.Size() - I->Radius;
			OutRangeCm = 5.0e7;   // five hundred kilometres
		}
		break;
	}
	case EScanKind::Nebula:
	{
		const ANebula* N = CastChecked<ANebula>(Actor);
		OutDistCm = To.Size();
		OutRangeCm = NebulaRangeRadii * N->GetRadiusCm();
		break;
	}
	case EScanKind::Find:
	{
		const UReadingsComponent::FHeld* H = UReadingsComponent::FindIn(Actor, Actor);
		OutDistCm = To.Size() - (H ? UReadingsComponent::SizeOf(*H) : 0.0);
		OutRangeCm = SlonkReadings::ScanCm;
		break;
	}
	default:
		OutDistCm = To.Size();
		OutRangeCm = VesselRangeCm;
		break;
	}
	OutRangeCm *= FMath::Max(RangeScale, 0.01f);
	return OutDistCm <= OutRangeCm;
}

bool UScienceScannerComponent::Faces(const AActor* Actor) const
{
	const AActor* Ship = GetOwner(); if (!Ship || !Actor) { return false; }
	return FVector::DotProduct((Actor->GetActorLocation() - Ship->GetActorLocation()).GetSafeNormal(), Ship->GetActorForwardVector()) >= FMath::Cos(FMath::DegreesToRadians(ConeDeg));
}

bool UScienceScannerComponent::IsJammed() const
{
	const AProceduralStarship* S = IsBusy() && !bQuiet ? Cast<AProceduralStarship>(Target.Get()) : nullptr;
	return S && S->Conduct && S->Conduct->IsJamming();
}

bool UScienceScannerComponent::IsOpenlyOn(const AActor& Ship)
{
	for (TActorIterator<AStarshipPawn> It(Ship.GetWorld()); It; ++It)
	{
		const UScienceScannerComponent* S = It->Scanner;
		if (S && S->State == EScanState::Scanning && !S->bQuiet && S->Target.Get() == &Ship) { return true; }
	}
	return false;
}

float UScienceScannerComponent::EdgeOn(const AActor& Ship)
{
	if (!IsMatchedTo(&Ship)) { return 1.f; }
	bEdgeUsed = true;
	const AStarshipPawn* Us = Cast<AStarshipPawn>(GetOwner());
	if (!bToldEdge && Us && Us->Systems) { bToldEdge = true; Us->Systems->Report(EStation::Science, TEXT("Our phasers are matched to her shields, Captain. She won't be long in finding out.")); }
	return Edge;
}

void UScienceScannerComponent::Match(ASpaceVessel& Ship)
{
	Matched = &Ship; MatchedFor = EdgeSeconds; bEdgeUsed = bToldEdge = false;
}

void UScienceScannerComponent::TickMatched(float DeltaTime)
{
	// (She has no reason to change them till she feels it.)
	if (MatchedFor <= 0.f || !bEdgeUsed) { return; }
	MatchedFor = FMath::Max(0.f, MatchedFor - DeltaTime);
	const ASpaceVessel* Her = Cast<ASpaceVessel>(Matched.Get());
	if (MatchedFor > 0.f) { return; }
	const AStarshipPawn* Ship = Cast<AStarshipPawn>(GetOwner());
	// (Of one who is past shielding herself there is nothing to be said.)
	if (Her && !Her->IsDying() && Her->bShieldsUp && Her->Shields > 0.f && Ship && Ship->Systems) { Ship->Systems->Report(EStation::Science, TEXT("She's changed the frequency of her shields, Captain. We'd have to scan her again.")); }
}

bool UScienceScannerComponent::BeginScan(AActor* NewTarget, const FString& Label, FString& OutReason, bool bInQuiet)
{
	EScanKind K;
	// (What is to be learned of a leviathan alongside is learned by the work on the mission board.)
	if (NewTarget && NewTarget->IsA<ALeviathan>()) { OutReason = TEXT("the scanner makes nothing of it: what is to be learned of it is on the mission board"); return false; }
	if (NewTarget && NewTarget->IsA<AGlassWorld>()) { OutReason = TEXT("a survey of it is a century old before it is filed: what is known of it is on the mission board"); return false; }
	if (!ClassifyTarget(NewTarget, K)) { OutReason = TEXT("nothing to scan: pick a nav target or lock a target"); return false; }
	if (!SlonkCloak::CanTrack(NewTarget)) { OutReason = TEXT("signal too weak for a scan"); return false; }
	if (NewTarget == GetOwner()) { OutReason = TEXT("sensors cannot scan this ship"); return false; }
	double Dist, Range;
	if (!InRange(NewTarget, K, Dist, Range))
	{
		const FString Who = UContactWatchComponent::Label(this, NewTarget); OutReason = UContactWatchComponent::Has(this, NewTarget) ? FString::Printf(TEXT("%s is out of sensor range: %s away, scan within %s"), *Who, *Km(Dist), *Km(Range)) : FString::Printf(TEXT("%s is out of sight"), *Who);
		return false;
	}
	if (const AStarshipPawn* Ship = Cast<AStarshipPawn>(GetOwner()))
	{
		if (Ship->WarpDrive && Ship->WarpDrive->IsWarpEngaged()) { OutReason = TEXT("sensors are blind at warp"); return false; }
	}
	const bool bShip = K != EScanKind::Find && NewTarget->IsA<AProceduralStarship>();
	if (bInQuiet && bShip && Dist < QuietCm) { OutReason = FString::Printf(TEXT("from so near she would notice: it wants %s between us"), *Km(QuietCm)); return false; }
	// (Nobody else is there to notice anything.)
	bQuiet = bInQuiet && (bShip || K == EScanKind::Find); bToldJammed = bForShields = false;
	Target = NewTarget;
	Kind = K;
	TargetLabel = Label;
	Progress = 0.f;
	State = EScanState::Scanning;
	if (AStarshipPawn* By = Cast<AStarshipPawn>(GetOwner())) { By->LastOrder = AStarshipPawn::ELasting::Scan; }
	Status = TEXT("scanning");
	UE_LOG(LogTemp, Log, TEXT("Science: scanning %s%s (%s) at %s, %.0f s"), *Label, bQuiet ? TEXT(" quietly") : TEXT(""), UScienceLogSubsystem::KindName(K), *Km(Dist), Duration());
	return true;
}

bool UScienceScannerComponent::BeginSurfaceSurvey(APlanetBody* Body, FString& OutReason)
{
	if (!Body || !GetOwner()) { OutReason = TEXT("no ground under the craft"); return false; }
	Target = Body; bQuiet = false;
	Kind = EScanKind::Surface;
	TargetLabel = Body->GetDisplayName() + TEXT(" surface");
	SurfacePoint = GetOwner()->GetActorLocation();
	Progress = 0.f;
	State = EScanState::Scanning;
	if (AStarshipPawn* By = Cast<AStarshipPawn>(GetOwner())) { By->LastOrder = AStarshipPawn::ELasting::Scan; }
	Status = TEXT("sampling");
	UE_LOG(LogTemp, Log, TEXT("Science: surface survey on %s, %.0f s"), *Body->GetDisplayName(), Duration());
	return true;
}

void UScienceScannerComponent::Cancel()
{
	if (IsBusy()) { Finish(TEXT("scan cancelled")); }
}

void UScienceScannerComponent::RenameSystem(const FString& Old, const FString& New)
{
	if (!IsBusy() || Old.IsEmpty() || New.IsEmpty() || Old == New) { return; }
	// The star carries the bare name; its worlds, their surfaces and its clouds the name and a space.
	if (TargetLabel == Old) { TargetLabel = New; }
	else if (TargetLabel.StartsWith(Old + TEXT(" "))) { TargetLabel = New + TargetLabel.RightChop(Old.Len()); }
	else { return; }
	UE_LOG(LogTemp, Log, TEXT("Science: the scan in progress is now of %s"), *TargetLabel);
}

AActor* UScienceScannerComponent::JustOn(double Within) const
{
	return IsBusy() ? Target.Get() : GetWorld() && GetWorld()->GetTimeSeconds() - WasAt < Within ? Was.Get() : nullptr;
}

void UScienceScannerComponent::NoteOn(AActor* A)
{
	Was = A; WasAt = GetWorld() ? GetWorld()->GetTimeSeconds() : -1.0e9;
}

void UScienceScannerComponent::Rest()
{
	State = EScanState::Idle; NoteOn(Target.Get()); Target = nullptr; Progress = 0.f; Status.Reset();
}

void UScienceScannerComponent::Finish(const FString& Why)
{
	if (AStarshipPawn* Ship = Cast<AStarshipPawn>(GetOwner()))
	{
		Ship->ScreenMessage(FString::Printf(TEXT("Science: %s"), *Why), FColor::Orange);
	}
	UE_LOG(LogTemp, Log, TEXT("Science: %s"), *Why);
	Rest();
}

void UScienceScannerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (SweepCooldown>0.f || SweepAge>=0.f) { TickSweep(DeltaTime); }
	TickMatched(DeltaTime);
	if (State == EScanState::Idle) { return; }
	AActor* T = Target.Get();
	const AStarshipPawn* Ship = Cast<AStarshipPawn>(GetOwner());
	if (!SlonkCloak::CanTrack(T)) { Finish(TEXT("scan lost as the signal faded")); return; }
	if (!T || !Ship) { Finish(TEXT("scan lost: target gone")); return; }
	if (Ship->WarpDrive && Ship->WarpDrive->IsWarpEngaged()) { Finish(TEXT("scan aborted: sensors are blind at warp")); return; }

	if (Kind == EScanKind::Surface)
	{
		// The craft has to stay on the ground (world positions are no use here: the floating origin and the body's
		// spin both move a landed craft). The sample point is read at completion.
		if (!Ship->Movement || !Ship->Movement->bLanded) { Finish(TEXT("survey aborted: the craft lifted off")); return; }
		SurfacePoint = Ship->GetActorLocation();
		State = EScanState::Scanning;
	}
	else
	{
		double Dist, Range;
		if (!InRange(T, Kind, Dist, Range)) { Finish(FString::Printf(TEXT("scan lost: %s left sensor range"), *UContactWatchComponent::Label(this, T))); return; }
		if (!Faces(T))
		{
			State = EScanState::Held;
			Status = TEXT("bring the target ahead");
			return;
		}
		if (bQuiet && Kind != EScanKind::Find && Dist < QuietCm * 0.8) { Finish(TEXT("we're too near her to be quiet about it: the scan is stopped")); return; }
		State = EScanState::Scanning;
		Status = TEXT("scanning");
	}

	const bool bJammed = IsJammed();
	if (bJammed) { Status = TEXT("she is jamming us"); }
	if (bJammed && !bToldJammed && Ship->Systems) { bToldJammed = true; Ship->Systems->Report(EStation::Science, TEXT("She's trying to keep our sensors out, Captain. It'll take longer.")); }
	Progress += DeltaTime / Duration() * (bJammed ? Jammed : 1.f);
	if (Progress >= 1.f)
	{
		Progress = 1.f;
		Complete();
	}
}

bool UScienceScannerComponent::HasSectorScan(const AActor* Ship) const
{
	const auto* Vessel = Cast<ASpaceVessel>(Ship);
	const uint32* Known = Vessel ? SectorScans.Find(Ship) : nullptr;
	return Known && *Known == Vessel->Sectors.Revision && !Vessel->Sectors.Sites.IsEmpty();
}

void UScienceScannerComponent::Complete()
{
	AStarshipPawn* Ship = Cast<AStarshipPawn>(GetOwner());
	UScienceLogSubsystem* Log = GetWorld() && GetWorld()->GetGameInstance() ? GetWorld()->GetGameInstance()->GetSubsystem<UScienceLogSubsystem>() : UScienceLogSubsystem::StandIn.Get();
	AActor* T = Target.Get();
	// (From a shuttle as well: it is the Enterprise's board that says who is who.)
	if (UContactWatchComponent* Watch = T ? UContactWatchComponent::Of(this) : nullptr) { Watch->NoteScan(T); }
	if (!Ship || !T) { Finish(TEXT("scan failed")); return; }
	if (Kind == EScanKind::Find) { CompleteFind(*Ship, *T); return; }
	// Tactical data is local to the observing ship. It does not rely on
	// a matching display name in the persistent science catalog.
	auto* Vessel = Cast<ASpaceVessel>(T);
	// (What can be had quietly is what she is and how she is: nothing of what is under her plates.)
	const bool bOpen = !bQuiet;
	if (AProceduralStarship* Craft = bOpen ? Cast<AProceduralStarship>(T) : nullptr)
	{
		const bool bPower = Craft->MaxShields > 0.f && Craft->Aboard != 0; if (bPower) { Match(*Craft); }
		const bool bAtUs = UShipConductComponent::IsAtUs(*Craft);
		if (Ship->Systems && bPower && (bForShields || (bAtUs && Craft->bShieldsUp))) { bToldEdge = true; Ship->Systems->Report(EStation::Science, TEXT("I have the frequency of her shields, Captain. Our phasers are matched to it.")); }
		if (Craft->Conduct) { Craft->Conduct->Looked(); }
	}
	if (Vessel && bOpen && !Vessel->Sectors.Sites.IsEmpty())
	{
		for (auto It = SectorScans.CreateIterator(); It; ++It) { if (!It.Key().IsValid()) { It.RemoveCurrent(); } }
		SectorScans.Add(T,Vessel->Sectors.Revision);
	}
	if (!Log) { Finish(TEXT("scan complete, science log unavailable")); return; }

	FScanRecord R;
	R.Kind = Kind;
	R.Label = TargetLabel;
	R.System = SystemNameAt(GetWorld(), T->GetActorLocation());
	R.Key = UScienceLogSubsystem::MakeKey(R.System, TargetLabel);
	const bool bRepeat = Log->IsScanned(R.Key);
	BuildRecord(R);
	// (Without power there is nothing to be read of what it should go to.)
	const AProceduralStarship* Hulk = Cast<AProceduralStarship>(T); if (Vessel && bOpen && !(Hulk && Hulk->Aboard == 0))
	{
		const auto& Sites=Vessel->Sectors.Sites;
		for (int32 I=0; I<Sites.Num(); I+=2)
		{
			FString Line=FString::Printf(TEXT("%d  %s"),I+1,*Sites[I].Readout());
			if (Sites.IsValidIndex(I+1)) { Line+=FString::Printf(TEXT("     %d  %s"),I+2,*Sites[I+1].Readout()); }
			R.Facts.Add(Line);
		}
	}
	// (What was learned of her with all our sensors, and cannot be had quietly, is not lost for a glance at her since: who is aboard, and how
	// she is put together, though not what each part of her was good for then. How she is, is how she is now; and what her shields were is
	// nothing to go by.)
	if (const FScanRecord* Old = bQuiet && bRepeat ? Log->Find(R.Key) : nullptr)
	{
		auto IsPart = [](const FString& F) { int32 k = 0; while (k < F.Len() && FChar::IsDigit(F[k])) { ++k; } return k > 0 && F.Mid(k, 2) == TEXT("  "); };
		for (const FString& F : Old->Facts) { if (F.EndsWith(TEXT(" aboard"))) { R.Facts.Add(F); } }
		if (Vessel && Old->Facts.ContainsByPredicate(IsPart)) { const auto& Sites = Vessel->Sectors.Sites; for (int32 I = 0; I < Sites.Num(); I += 2) { R.Facts.Add(FString::Printf(TEXT("%d  %s"), I + 1, *Sites[I].Id.ToString()) + (Sites.IsValidIndex(I + 1) ? FString::Printf(TEXT("     %d  %s"), I + 2, *Sites[I + 1].Id.ToString()) : FString())); } }
	}
	const int32 Earned = Log->Add(R);
	UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	if (UMissionSubsystem* Missions = !Vessel ? nullptr : GI ? GI->GetSubsystem<UMissionSubsystem>() : UMissionSubsystem::StandIn.Get()) { Missions->NoteScan(Vessel->GetDisplayName()); }
	if (UCrewRosterSubsystem* Crew = GI ? GI->GetSubsystem<UCrewRosterSubsystem>() : nullptr)
	{
		// The science watch grows with every scan; a sight some of them wanted is theirs now.
		Crew->NoteScan(TargetLabel, Earned, !R.Discovery.IsEmpty() && !bRepeat);
		if (Kind == EScanKind::Nebula) { Crew->NoteSight(TEXT("SeeNebula"), FString::Printf(TEXT("The %s nebula, close enough to touch"), *TargetLabel)); }
		if (const APlanetBody* PB = Cast<APlanetBody>(T)) { if (PB->IsGiant()) { Crew->NoteSight(TEXT("SeeGiant"), FString::Printf(TEXT("%s filling the viewports"), *TargetLabel)); } }
	}

	// The system survey: every star and planet scanned pays once.
	int32 SurveyBonus = 0;
	FString System; TArray<FString> Keys;
	SurveyKeys(GetWorld(), T->GetActorLocation(), System, Keys);
	if (Keys.Num() > 0 && !Log->IsSystemSurveyed(System) && Log->CountScanned(Keys) == Keys.Num())
	{
		SurveyBonus = Log->MarkSystemSurveyed(System);
		// A catalogue system's chart is complete with its survey.
		if (UExplorationSubsystem* X = UExplorationSubsystem::Get(this)) { X->MarkSurveyed(System); }
	}

	// The report: what it comes to first, for a world has more facts than the display may have room for (the science log has
	// them all).
	TArray<FString> Lines;
	Lines.Add(bRepeat ? FString::Printf(TEXT("%s: already catalogued, readings refreshed"), *R.Label)
					 : FString::Printf(TEXT("%s catalogued: +%d science  (%d total, %s)"), *R.Label, Earned, Log->TotalPoints(), *Log->RatingTitle()));
	if (!R.Discovery.IsEmpty()) { Lines.Add(TEXT("   Discovery: ") + R.Discovery); }
	for (const FString& N : R.BonusNotes) { Lines.Add(TEXT("   ") + N); }
	if (SurveyBonus > 0) { Lines.Add(FString::Printf(TEXT("%s survey complete: +%d science"), *System, SurveyBonus)); }
	for (const FString& F : R.Facts) { Lines.Add(TEXT("   ") + F); }
	{
		TArray<FString> Said; for (const FString& L : Lines) { Said.Add(L.TrimStart()); }
		USlonkUIRoot::Message(Ship, FString::Join(Said, TEXT("\n")), FColor::Cyan, 12.f, TEXT("Science"));
	}
	UE_LOG(LogTemp, Log, TEXT("Science: %s"), *FString::Join(Lines, TEXT(" | ")));

	Rest();
}

void UScienceScannerComponent::CompleteFind(AStarshipPawn& Ship, AActor& It)
{
	UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr; UScienceLogSubsystem* Log = GI ? GI->GetSubsystem<UScienceLogSubsystem>() : UScienceLogSubsystem::StandIn.Get(); UReadingsComponent* Found = UReadingsComponent::Of(this);
	FScanRecord R; R.System = SystemNameAt(GetWorld(), It.GetActorLocation()); const bool bOpen = !bQuiet;
	if (!Found || !Found->Scanned(It, bOpen, R) || R.Label.IsEmpty()) { Rest(); return; }
	TargetLabel = R.Label;
	// (A glance at it takes nothing away from what was learned with everything we have.)
	const bool bRepeat = Log && Log->IsScanned(R.Key); const int32 Earned = Log && (bOpen || !bRepeat) ? Log->Add(R) : 0;
	if (UCrewRosterSubsystem* Crew = GI ? GI->GetSubsystem<UCrewRosterSubsystem>() : nullptr) { Crew->NoteScan(R.Label, Earned, !bRepeat); }
	TArray<FString> Lines; Lines.Add(bRepeat || !Log ? FString::Printf(TEXT("%s: already catalogued, readings refreshed"), *R.Label) : FString::Printf(TEXT("%s catalogued: +%d science  (%d total, %s)"), *R.Label, Earned, Log->TotalPoints(), *Log->RatingTitle())); Lines.Append(R.Facts);
	USlonkUIRoot::Message(&Ship, FString::Join(Lines, TEXT("\n")), FColor::Cyan, 12.f, TEXT("Science")); UE_LOG(LogTemp, Log, TEXT("Science: %s"), *FString::Join(Lines, TEXT(" | ")));
	Rest();
}

void UScienceScannerComponent::BuildRecord(FScanRecord& R) const
{
	const AActor* T = Target.Get();
	switch (Kind)
	{
	case EScanKind::Planet:
	case EScanKind::Moon: FactsForWorld(CastChecked<APlanetBody>(T), R); break;
	case EScanKind::Surface: FactsForSurface(CastChecked<APlanetBody>(T), R); break;
	case EScanKind::Star: FactsForStar(T, R); break;
	case EScanKind::Belt: FactsForBelt(T, R); break;
	case EScanKind::Nebula: FactsForNebula(T, R); break;
	default: FactsForVessel(T, R); break;
	}
}

void UScienceScannerComponent::ClimateSurfaceFacts(const FPlanetTerrainParams& TP, TArray<FString>& OutSurface)
{
	// A locked world's climate is its own: the far side's ice, the side under the star dried as its heat runs from
	// half the liquid range to 0.85 of it (baked once the ground keeps under 0.3 of its wet, past 0.72), and the ring
	// between where its seas stay liquid.
	if (TP.Climate != EClimateModel::Locked) { return; }
	if (TP.NightN < 0.f) { OutSurface.Add(TEXT("an ice cap over the night side")); }
	if (TP.DayN > 0.72f) { OutSurface.Add(TEXT("a baked day side")); }
	else if (TP.DayN > 0.5f) { OutSurface.Add(TEXT("a hot day side")); }
	if (TP.TermN > 0.f) { OutSurface.Add(TEXT("a temperate ring along the terminator")); }
}

void UScienceScannerComponent::FactsForWorld(const APlanetBody* P, FScanRecord& R) const
{
	const FPlanetStyle& S = P->Style;
	const bool bGiant = P->ResolvedArchetype == EPlanetArchetype::GasGiant || P->ResolvedArchetype == EPlanetArchetype::IceGiant;
	R.Facts.Add(WorldClass(P));
	const double Gravity = GravityG(P);
	R.Facts.Add(FString::Printf(TEXT("Diameter %s, surface gravity %.2f g (est.)"), *Km(2.0 * P->GetRadiusCm()), Gravity));
	if (P->IsTidallyLocked())
	{
		R.Facts.Add(TEXT("Tidally locked: one face always turned to the star"));
	}
	else if (FMath::Abs(P->SpinDegPerSec) > 1.0e-6f)
	{
		// (A world turning the other way, as a Venus may, retrograde.)
		const double Hours = 360.0 / FMath::Abs(P->SpinDegPerSec) / 3600.0;
		const TCHAR* Sense = P->SpinDegPerSec < 0.f ? TEXT(", retrograde") : TEXT("");
		R.Facts.Add(Hours < 48.0 ? FString::Printf(TEXT("Rotation period %.1f h%s"), Hours, Sense) : FString::Printf(TEXT("Rotation period %.1f days%s"), Hours / 24.0, Sense));
	}
	// Orbit and temperature band from the system's star and its class (the hand-made home worlds have no Star set).
	const AStarSystem* Sys = AStarSystem::Nearest(P->GetWorld(), P->GetActorLocation());
	const AActor* Star = P->Star.Get() ? P->Star.Get() : (Sys ? Sys->Star.Get() : nullptr);
	if (Star)
	{
		const double OrbitAu = FVector::Dist(P->GetActorLocation(), Star->GetActorLocation()) / AStarSystem::AuCm;
		const double LumScale = Sys ? AStarSystem::LuminosityScale(Sys->StarClass) : 1.0;
		const double Band = OrbitAu / FMath::Max(LumScale, 0.01);
		const TCHAR* Zone = Band < 0.6 ? TEXT("hot zone") : Band < 1.8 ? TEXT("temperate zone") : TEXT("cold zone");
		if (P->IsMoon())
		{
			// A moon's orbit is about its planet: report the planet instead.
			const APlanetBody* Primary = nullptr; double Best = TNumericLimits<double>::Max();
			for (TActorIterator<APlanetBody> It(P->GetWorld()); It; ++It)
			{
				if (*It == P || It->IsMoon()) { continue; }
				const double D = FVector::Dist(It->GetActorLocation(), P->GetActorLocation());
				if (D < Best) { Best = D; Primary = *It; }
			}
			if (Primary && Best < 400.0 * Primary->GetRadiusCm())
			{
				R.Facts.Add(FString::Printf(TEXT("Orbits %s at %s, %s"), *Primary->GetDisplayName(), *Km(Best), Zone));
			}
			else { R.Facts.Add(FString::Printf(TEXT("%.2f AU from the star, %s"), OrbitAu, Zone)); }
		}
		else
		{
			R.Facts.Add(FString::Printf(TEXT("Orbit %.2f AU, %s"), OrbitAu, Zone));
			int32 Moons = 0;
			for (TActorIterator<APlanetBody> It(P->GetWorld()); It; ++It)
			{
				if (*It != P && It->IsMoon() && FVector::Dist(It->GetActorLocation(), P->GetActorLocation()) < 400.0 * P->GetRadiusCm()) { ++Moons; }
			}
			if (Moons > 0) { R.Facts.Add(FString::Printf(TEXT("%d moon%s"), Moons, Moons == 1 ? TEXT("") : TEXT("s"))); }
		}
	}
	if (bGiant)
	{
		R.Facts.Add(TEXT("Banded hydrogen-helium atmosphere, no solid surface"));
	}
	else if (S.bAtmosphere)
	{
		const TCHAR* Thick = S.CloudDensity > 1.5f ? TEXT("dense") : S.CloudDensity < 0.5f ? TEXT("thin") : TEXT("breathable-density");
		FString A = FString::Printf(TEXT("Atmosphere: %s"), Thick);
		if (S.bClouds && S.CloudCoverage > 0.02f) { A += FString::Printf(TEXT(", %d%% cloud cover"), FMath::RoundToInt(S.CloudCoverage * 100.f)); }
		R.Facts.Add(A);
	}
	else
	{
		R.Facts.Add(TEXT("No appreciable atmosphere"));
	}
	// Its magnetic field and the auroras its star's wind lights in it (Aurora.h).
	const FAuroraSpec& Au = P->GetAurora();
	if (Au.Field.HasField())
	{
		FString Mag = FString::Printf(TEXT("Magnetic field %.2g of Earth's, tilted %.0f deg from the spin axis"), Au.Field.Strength, Au.Field.TiltDeg());
		if (!Au.Field.Offset.IsNearlyZero()) { Mag += FString::Printf(TEXT(", centred %.2f radii off the core"), Au.Field.Offset.Size()); }
		R.Facts.Add(Mag);
		if (Au.bOn)
		{
			const FAuroraNow N = P->GetAuroraNow();
			R.Facts.Add(FString::Printf(TEXT("Auroras: ovals at %.0f deg magnetic latitude, %s%s"), SlonkAurora::OvalLatitudeDeg(N), Au.Colours,
				N.Brightness > 2.f ? TEXT(", brilliant") : N.Brightness < 0.4f ? TEXT(", faint") : TEXT("")));
		}
	}
	else if (S.bAtmosphere && !bGiant)
	{
		R.Facts.Add(TEXT("No global magnetic field"));
	}
	// What its star has thrown at it (SpaceWeather.h).
	{
		TArray<FWorldStorm> Storms;
		P->GetStorms(Storms);
		const double Now = SlonkSpaceWeather::Now(P);
		const float Blows = SlonkSpaceWeather::StrengthNow(Storms, Now);
		if (Blows > 0.1f)
		{
			R.Facts.Add(FString::Printf(TEXT("%s storm from its star is going by%s"), Blows > 0.7f ? TEXT("A great") : Blows > SlonkSpaceWeather::StormFrom ? TEXT("A") : TEXT("A slight"),
				Au.bOn ? TEXT(": the ovals driven toward the equator") : TEXT("")));
		}
		if (const FWorldStorm* Next = SlonkSpaceWeather::NextOf(Storms, Now))
		{
			R.Facts.Add(FString::Printf(TEXT("%s storm from its star, thrown off %s ago at %.0f km/s, gets here in %s"), Next->Strength > 0.7f ? TEXT("A great") : TEXT("A"),
				*SlonkSpaceWeather::Say(Now - Next->LeftS), Next->SpeedKmS, *SlonkSpaceWeather::Say(Next->ArrivesS - Now)));
		}
	}
	if (!bGiant)
	{
		TArray<FString> Surface;
		const FPlanetTerrainParams TP = P->MakeTerrainParams();
		if (TP.PolarSeas > 0.f) { Surface.Add(TEXT("methane seas at its poles")); }
		else if (S.SeaLevel > 0.95f) { Surface.Add(TEXT("global ocean")); }
		else if (S.SeaLevel > 0.05f) { Surface.Add(FString::Printf(TEXT("oceans over ~%d%%"), FMath::RoundToInt(S.SeaLevel * 100.f))); }
		if (TP.Dunes > 0.f) { Surface.Add(TEXT("dune seas about its equator")); }
		if (S.IceCapStart < 1.5f) { Surface.Add(TEXT("polar ice caps")); }
		const bool bLocked = TP.Climate == EClimateModel::Locked;
		ClimateSurfaceFacts(TP, Surface);
		if (S.LavaEmissive > 0.01f) { Surface.Add(TEXT("active volcanism")); }
		if (TP.Volcanic > 0.2f) { Surface.Add(TEXT("shield volcanoes and lava plains")); }
		// (As its terrain has them, not as its look was rolled: a lava moon buries its craters as fast as they come.)
		if (TP.Craters > 0.3f) { Surface.Add(TEXT("heavily cratered")); }
		if (S.MariaStrength > 0.3f) { Surface.Add(TEXT("basaltic maria")); }
		if (S.Lineae > 0.05f) { Surface.Add(TEXT("surface lineae")); }
		if (SlonkHot::HasSprings(TP)) { Surface.Add(TEXT("hot springs and geysers")); }
		// A strange world's own geology, as its terrain has it (EGeology): crystal fields, spire forests and the rest.
		if (TP.Geology != EGeology::None) { Surface.Add(SlonkGenome::GeologyName((uint8)TP.Geology)); }
		// What stands on a strange world (Landmarks.h): its rock's own arches with the surface; what its life has built
		// and what a vanished people left, on lines of their own.
		const FLandmarkProfile& Marks = P->LandmarkProfile;
		if (Marks.Has(ELandmark::Arch)) { Surface.Add(TEXT("natural arches")); }
		if (Marks.Has(ELandmark::FloatingRock)) { Surface.Add(TEXT("rock hanging in the air")); }
		if (Surface.Num() > 0) { R.Facts.Add(TEXT("Surface: ") + FString::Join(Surface, TEXT(", "))); }
		if (TP.Plumes > 0.f)
		{
			TArray<FIceJet> Jets;
			SlonkPlumes::JetsOf(TP, P->GetSurfaceGravityCmS2(), Jets);
			double Top = 0.0;
			for (const FIceJet& J : Jets) { Top = FMath::Max(Top, J.HeightCm); }
			R.Facts.Add(FString::Printf(TEXT("Plumes: vapour and ice from %d vents about its %s pole, up to %.0f km high"), Jets.Num(), SlonkPlumes::CracksOf(TP).Pole.Z < 0.0 ? TEXT("south") : TEXT("north"), Top / 1.0e5));
		}
		// What its crust is made of (LandModel.h): its kind, and its land's commonest rocks.
		{
			float Shares[(int32)ERock::Count];
			SlonkLand::RockShares(TP, 400, Shares);
			TArray<int32> Order;
			for (int32 r = 0; r < (int32)ERock::Count; ++r) { if (Shares[r] >= 0.08f) { Order.Add(r); } }
			Order.Sort([&Shares](int32 A, int32 B) { return Shares[A] > Shares[B]; });
			TArray<FString> Parts;
			for (int32 k = 0; k < FMath::Min(Order.Num(), 4); ++k) { Parts.Add(FString::Printf(TEXT("%s %d%%"), SlonkLand::Traits((ERock)Order[k]).Name, FMath::RoundToInt(Shares[Order[k]] * 100.f))); }
			if (Parts.Num() > 0) { R.Facts.Add(FString::Printf(TEXT("Crust: %s; %s"), SlonkLand::CrustName((ECrust)TP.Crust), *FString::Join(Parts, TEXT(", ")))); }
		}
		// What its lakes hold (LandLiquids.h), once its land is near enough to be worked out.
		if (P->GetLiquids().IsValid())
		{
			const FString Lakes = P->GetLiquids()->Summary();
			if (!Lakes.IsEmpty()) { R.Facts.Add(TEXT("Lakes: ") + Lakes); }
		}
		if (Marks.Has(ELandmark::ReefTower) || Marks.Has(ELandmark::Mound))
		{
			R.Facts.Add(FString::Printf(TEXT("Biostructures: %s%s%s"), Marks.Has(ELandmark::ReefTower) ? TEXT("reef towers in the shallows") : TEXT(""),
				Marks.Has(ELandmark::ReefTower) && Marks.Has(ELandmark::Mound) ? TEXT(", ") : TEXT(""), Marks.Has(ELandmark::Mound) ? TEXT("mound cities on the plains") : TEXT("")));
		}
		if (Marks.Has(ELandmark::Shell)) { R.Facts.Add(TEXT("Remains: the shells of sea animals a hundred metres across, long dead")); }
		if (Marks.Has(ELandmark::Monolith) || Marks.Has(ELandmark::Ring))
		{
			R.Facts.Add(FString::Printf(TEXT("Worked stone on the surface, of no living people: %s%s%s"), Marks.Has(ELandmark::Monolith) ? TEXT("standing monoliths") : TEXT(""),
				Marks.Has(ELandmark::Monolith) && Marks.Has(ELandmark::Ring) ? TEXT(", ") : TEXT(""), Marks.Has(ELandmark::Ring) ? TEXT("great rings") : TEXT("")));
		}
		if (bLocked)
		{
			// The sea-level temperatures, in kelvin of the world's own seas' freezing point and liquid range.
			const float F = SlonkGenome::FreezeK(P->Genome.Solvent), Rk = SlonkGenome::RangeK(P->Genome.Solvent);
			R.Facts.Add(FString::Printf(TEXT("Surface temperature %.0f K under the star, %.0f K on the terminator, %.0f K on the far side"), F + Rk * TP.DayN, F + Rk * TP.TermN, F + Rk * TP.NightN));
		}
	}
	if (S.bRings) { R.Facts.Add(FString::Printf(TEXT("Ring system from %.1f to %.1f radii"), S.RingInner, S.RingOuter)); }
	// Who lives here, and how they build; the lights alone for the Federation's own colonists.
	const FCivilization& Who = P->GetPeople();
	if (Who.bInhabited && !Who.bColonists)
	{
		R.Facts.Add(TEXT("Inhabited: ") + Who.Describe());
		// (Who talks by radio is heard to say who they are.)
		if (Who.Age >= ETechAge::Modern && !Who.Species.IsEmpty()) { R.Facts.Add(FString::Printf(TEXT("Their broadcasts name them: the %s"), *Who.Species)); }
	}
	if (P->IsGlassed())
	{
		R.Facts.Add(Who.Describe());
		R.Facts.Add(TEXT("The glass is all of one age: every city burned within a day of the others. Nothing found says who did it"));
	}
	if (S.NightLightIntensity > 0.001f) { R.Facts.Add(Who.bColonists ? TEXT("Artificial lighting on the night side: a Federation colony") : TEXT("Artificial lighting on the night side")); }

	// Discoveries: certain ones from what the world is, otherwise a seeded roll. A native people is the find, worth
	// more the earlier they are (a first contact the Prime Directive keeps at arm's length) and the more unusual
	// their building.
	struct FFind { const TCHAR* Text; int32 Points; };
	if (Who.bInhabited && !Who.bColonists)
	{
		const bool bPreWarp = Who.Age < ETechAge::Starfaring;
		const FString Age = Who.AgeName();
		const bool bVowel = Age.Len() > 0 && FString(TEXT("aeiou")).Contains(Age.Left(1));
		R.Discovery = FString::Printf(TEXT("%s %s %s%s%s%s"), bVowel ? TEXT("An") : TEXT("A"), *Age, Who.Age <= ETechAge::Iron ? TEXT("people") : TEXT("civilisation"), Who.IsOrganic() ? TEXT(" that grows its cities") : TEXT(""),
			bPreWarp ? TEXT(", pre-warp") : TEXT(", warp-capable"), Who.CliffAffinity >= 0.5f ? TEXT(", cliff dwellers") : TEXT(""));
		const FString How = Who.BuildsHow();
		if (!How.IsEmpty()) { R.Discovery += TEXT(": ") + How; }
		R.Bonus += 200 + (Who.Age <= ETechAge::Iron ? 100 : 0) + (Who.IsOrganic() || Who.CliffAffinity >= 0.5f || !How.IsEmpty() ? 50 : 0);
	}
	// A people who are gone, and how.
	else if (!bGiant && P->IsGlassed())
	{
		R.Discovery = FString::Printf(TEXT("Ruins of an unknown culture: the cities of a %s people, burned to glass"), *Who.AgeName());
		R.Bonus += 350;
	}
	// A vanished people's stones, where the world has them standing: the find is certain, and there to be landed beside.
	else if (!bGiant && (P->LandmarkProfile.Has(ELandmark::Monolith) || P->LandmarkProfile.Has(ELandmark::Ring)))
	{
		R.Discovery = P->LandmarkProfile.Has(ELandmark::Monolith) ? TEXT("Ruins of an unknown culture: monoliths standing on the plains") : TEXT("Ruins of an unknown culture: great rings half sunk in the ground");
		R.Bonus += 300;
	}
	else if (S.Plumes > 0.f) { R.Discovery = TEXT("An ocean under the ice, venting to space in plumes"); R.Bonus += 250; }
	else if (S.Lineae > 0.05f) { R.Discovery = TEXT("Subsurface ocean under the ice"); R.Bonus += 200; }
	// What the seas' giants left, there to be landed beside: certain too, where the world has them.
	else if (!bGiant && P->LandmarkProfile.Has(ELandmark::Shell)) { R.Discovery = TEXT("The shells of sea animals a hundred metres across, long dead"); R.Bonus += 250; }
	else if (Roll(R.Key, 1) < 0.4f)
	{
		static const FFind Rocky[] = {
			{ TEXT("Dilithium deposits in the crust"), 150 }, { TEXT("Microbial life in the regolith"), 250 },
			{ TEXT("Ruins of an unknown culture"), 300 }, { TEXT("Strong magnetic anomaly"), 100 },
			{ TEXT("Rich tritanium ore"), 120 }, { TEXT("Crystalline formations of unknown origin"), 180 },
		};
		static const FFind Giant[] = {
			{ TEXT("Deuterium-rich upper atmosphere"), 120 }, { TEXT("Atmospheric life forms"), 300 },
			{ TEXT("A storm older than the colony records"), 100 }, { TEXT("Metallic hydrogen core resonance"), 150 },
		};
		const FFind* Table = bGiant ? Giant : Rocky;
		const int32 N = bGiant ? UE_ARRAY_COUNT(Giant) : UE_ARRAY_COUNT(Rocky);
		const FFind& F = Table[FMath::Clamp((int32)(Roll(R.Key, 2) * N), 0, N - 1)];
		R.Discovery = F.Text; R.Bonus += F.Points;
	}
	if (R.Bonus > 0) { R.BonusNotes.Add(FString::Printf(TEXT("discovery +%d"), R.Bonus)); }
}

void UScienceScannerComponent::FactsForSurface(const APlanetBody* P, FScanRecord& R) const
{
	const FVector Centre = P->GetActorLocation();
	const FVector Up = (SurfacePoint - Centre).GetSafeNormal();
	const double SurfR = P->GetSurfaceRadiusCm(SurfacePoint);
	const double Elev = (SurfR - P->GetRadiusCm()) / 100.0;
	// Slope from central differences 4 m out along two tangents.
	FVector T1 = FVector::CrossProduct(Up, FMath::Abs(Up.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
	FVector T2 = FVector::CrossProduct(Up, T1);
	const double Step = 400.0;
	const double DX = (P->GetSurfaceRadiusCm(Centre + (Up * SurfR + T1 * Step)) - P->GetSurfaceRadiusCm(Centre + (Up * SurfR - T1 * Step))) / (2.0 * Step);
	const double DY = (P->GetSurfaceRadiusCm(Centre + (Up * SurfR + T2 * Step)) - P->GetSurfaceRadiusCm(Centre + (Up * SurfR - T2 * Step))) / (2.0 * Step);
	const double SlopeDeg = FMath::RadiansToDegrees(FMath::Atan(FMath::Sqrt(DX * DX + DY * DY)));
	// (By its datum, the height its radius is given to, where it has no sea.)
	const bool bSea = !P->MakeTerrainParams().bAirless;
	R.Facts.Add(FString::Printf(TEXT("Landing site %.0f m %s %s, slope %.1f deg"), FMath::Abs(Elev), Elev >= 0 ? TEXT("above") : TEXT("below"), bSea ? TEXT("sea level") : TEXT("the datum"), SlopeDeg));
	R.Facts.Add(FString::Printf(TEXT("Local gravity %.2f g"), GravityG(P)));
	const FPlanetStyle& S = P->Style;
	const TCHAR* Ground;
	switch (P->ResolvedArchetype)
	{
	case EPlanetArchetype::Ice: Ground = TEXT("water ice over silicate bedrock"); break;
	case EPlanetArchetype::Lava: Ground = TEXT("fresh basalt, still warm"); break;
	case EPlanetArchetype::Desert: Ground = TEXT("silicate sand and wind-cut rock"); break;
	case EPlanetArchetype::Mars: Ground = TEXT("iron-oxide regolith"); break;
	case EPlanetArchetype::Venus: Ground = TEXT("basalt plains under a crushing atmosphere"); break;
	case EPlanetArchetype::Moon:
		Ground = P->bHazyMoon ? TEXT("water ice, hard as rock, under dark hydrocarbon dust") : P->ResolvedMoonKind == EMoonKind::Icy ? TEXT("fractured water ice") : P->ResolvedMoonKind == EMoonKind::Lava ? TEXT("sulphur-crusted basalt") : TEXT("anorthosite regolith"); break;
	default: Ground = S.SeaLevel > 0.5f ? TEXT("sedimentary rock and soil") : TEXT("granite and weathered soil"); break;
	}
	R.Facts.Add(FString::Printf(TEXT("Core sample: %s"), Ground));
	if (S.bAtmosphere && P->ResolvedArchetype != EPlanetArchetype::Venus && P->ResolvedArchetype != EPlanetArchetype::Lava)
	{
		R.Facts.Add(P->bHazyMoon ? TEXT("Air sample: nitrogen and methane at -180 C, suits required") : S.SeaLevel > 0.1f && S.CloudDensity < 1.5f ? TEXT("Air sample: oxygen-nitrogen, breathable") : TEXT("Air sample: not breathable, suits required"));
	}
	struct FFind { const TCHAR* Text; int32 Points; };
	static const FFind Finds[] = {
		{ TEXT("Mineral sample carries dilithium traces"), 200 }, { TEXT("Fossilised microorganisms in the core sample"), 300 },
		{ TEXT("An artefact of unknown manufacture"), 400 }, { TEXT("Ice core with a trapped ancient atmosphere"), 150 },
		{ TEXT("Seismic readings: a hollow beneath the site"), 180 }, { TEXT("Lichen-like growth on the shaded rock"), 250 },
	};
	if (Roll(R.Key, 3) < 0.5f)
	{
		const FFind& F = Finds[FMath::Clamp((int32)(Roll(R.Key, 4) * UE_ARRAY_COUNT(Finds)), 0, (int32)UE_ARRAY_COUNT(Finds) - 1)];
		R.Discovery = F.Text; R.Bonus += F.Points;
		R.BonusNotes.Add(FString::Printf(TEXT("discovery +%d"), F.Points));
	}
}

void UScienceScannerComponent::FactsForStar(const AActor* A, FScanRecord& R) const
{
	const AStarBody* S = CastChecked<AStarBody>(A);
	const AStarSystem* Sys = AStarSystem::Nearest(A->GetWorld(), A->GetActorLocation());
	EStarClass Class = Sys ? Sys->StarClass : EStarClass::G;
	if (Sys && Sys->Companion == S)
	{
		// The companion's class is not stored: tell it from its size.
		Class = S->RadiusKm < 20000.f ? EStarClass::WhiteDwarf : S->RadiusKm < 500000.f ? EStarClass::M : EStarClass::K;
	}
	bool bEjecting = false, bFlaring = false, bSpotted = false;
	if (S->bBlackHole)
	{
		R.Facts.Add(FString::Printf(TEXT("Black hole: %.1f solar masses, event horizon %.0f km across"), S->GetMassSuns(), S->RadiusKm * 2.f));
		R.Facts.Add(FString::Printf(TEXT("Accretion disk from the innermost stable orbit, %.0f km, to %.0f km; ~%.0f K at its inner edge"), S->RadiusKm * 3.f, S->RadiusKm * S->DiskOuterRs, S->DiskTempK));
		R.Facts.Add(TEXT("Light bent round it: an Einstein ring of the stars behind; its shadow 2.6 horizon radii across"));
	}
	else
	{
		R.Facts.Add(FString::Printf(TEXT("Spectral class %s"), StarClassName(Class)));
		R.Facts.Add(FString::Printf(TEXT("Diameter %.2f solar, photosphere ~%d K"), S->RadiusKm / 695700.f, StarTemperatureK(Class)));
		// Its activity (Aurora.h), as its worlds' auroras answer to it.
		const FStarActivity Act = Sys ? Sys->StarActivityOf(Sys->Companion != S) : FStarActivity();
		const double Now = UGameClockSubsystem::Get(A) ? UGameClockSubsystem::Get(A)->GetSeconds() : 0.0;
		// ("a cycle of 11 years, rising; stellar wind 1.0 of the Sun's", "a flare star, its cycle 6 years, ...; stellar
		// wind 1.3 of the Sun's, 6 flares a day", "young and violent; stellar wind 240 times the Sun's".)
		FString Activity = FString::Printf(TEXT("Activity: %s"), Act.Kind);
		if (Act.CycleYears > 0.f)
		{
			const float C = Act.CycleAt(Now);
			const TCHAR* Where = C > 0.7f ? TEXT("near its maximum") : C < -0.7f ? TEXT("near its minimum") : Act.CycleRising(Now) ? TEXT("rising") : TEXT("falling");
			if (FString(Act.Kind).Contains(TEXT("cycle"))) { Activity += FString::Printf(TEXT(" of %.0f years, %s"), Act.CycleYears, Where); }
			else { Activity += FString::Printf(TEXT(", its cycle %.0f years, %s"), Act.CycleYears, Where); }
		}
		Activity += Act.Wind >= 10.f ? FString::Printf(TEXT("; stellar wind %.0f times the Sun's"), Act.Wind) : FString::Printf(TEXT("; stellar wind %.2g of the Sun's"), Act.Wind);
		if (Act.FlaresPerDay >= 1.f) { Activity += FString::Printf(TEXT(", %.0f flares a day"), Act.FlaresPerDay); }
		R.Facts.Add(Activity);
		// What it has thrown off in the last day (SpaceWeather.h), and whose way that has gone: the last of it, for the find below.
		TArray<FStarFlare> Flares;
		const double Calendar = SlonkSpaceWeather::Now(A);
		SlonkSpaceWeather::FlaresBetween(Act, Calendar - 86400.0, Calendar, Flares);
		const FStarFlare* Thrown = nullptr;
		for (const FStarFlare& F : Flares) { if (F.bEjection) { Thrown = &F; } if (F.Strength > 0.6f) { bFlaring = true; } }
		if (Thrown)
		{
			bEjecting = true;
			FString Line = FString::Printf(TEXT("Threw off an ejection %s ago, at %.0f km/s"), *SlonkSpaceWeather::Say(Calendar - Thrown->TimeS), Thrown->SpeedKmS);
			const FWorldStorm* First = nullptr; const APlanetBody* Whose = nullptr;
			TArray<FWorldStorm> Hits; Hits.Reserve(Sys ? Sys->Planets.Num() : 0);
			for (const APlanetBody* P : Sys ? Sys->Planets : TArray<TObjectPtr<APlanetBody>>())
			{
				// (Its own worlds: another star's in the same system are blown on by that one.)
				if (!P || P->IsMoon() || P->GetAurora().Star.Seed != Act.Seed) { continue; }
				const FVector Out = P->GetActorLocation() - S->GetActorLocation();
				FWorldStorm Hit;
				if (!SlonkSpaceWeather::Reaches(*Thrown, Out.GetSafeNormal(), Out.Size() / AStarSystem::AuCm, Hit) || Hit.ArrivesS <= Calendar) { continue; }
				Hits.Add(Hit);
				if (!First || Hit.ArrivesS < First->ArrivesS) { First = &Hits.Last(); Whose = P; }
			}
			if (First) { Line += FString::Printf(TEXT(": it reaches %s in %s"), *Whose->GetDisplayName(), *SlonkSpaceWeather::Say(First->ArrivesS - Calendar)); }
			R.Facts.Add(Line);
		}
		// (And one the board has told of, which came of no flare of its own reckoning.)
		for (const APlanetBody* P : Sys ? Sys->Planets : TArray<TObjectPtr<APlanetBody>>())
		{
			if (!P || P->GetAurora().Star.Seed != Act.Seed) { continue; }
			const FWorldStorm& Sent = P->GetSentStorm();
			if (Sent.Strength <= 0.f || Sent.LeftS > Calendar || Sent.ArrivesS <= Calendar) { continue; }
			const FVector Out = P->GetActorLocation() - S->GetActorLocation();
			FWorldStorm Hit;
			if (Thrown && SlonkSpaceWeather::Reaches(*Thrown, Out.GetSafeNormal(), Out.Size() / AStarSystem::AuCm, Hit)) { continue; }
			bEjecting = true;
			R.Facts.Add(FString::Printf(TEXT("Threw off an ejection %s ago, at %.0f km/s: it reaches %s in %s"), *SlonkSpaceWeather::Say(Calendar - Sent.LeftS), Sent.SpeedKmS, *P->GetDisplayName(), *SlonkSpaceWeather::Say(Sent.ArrivesS - Calendar)));
		}
		bSpotted = Act.CycleYears > 0.f && Act.CycleAt(Now) > 0.4f;
	}
	// What else it is: young in its disk, or a dying star's core in the shells it shed.
	if (S->bYoung)
	{
		R.Facts.Add(FString::Printf(TEXT("%s: protoplanetary disk to %.1f AU, %d gap%s, bipolar jets %.1f AU"),
			Class == EStarClass::A || Class == EStarClass::F ? TEXT("Young Herbig star") : TEXT("Young T Tauri star"),
			S->DiskOuterAu, S->DiskGaps, S->DiskGaps == 1 ? TEXT("") : TEXT("s"), S->JetLengthAu));
	}
	if (S->bShell)
	{
		R.Facts.Add(FString::Printf(TEXT("Planetary nebula: %s shell, %.0f AU, ionised oxygen within, hydrogen and nitrogen without"),
			S->ShellLobes > 0.4f ? TEXT("bipolar") : TEXT("ring"), S->ShellRadiusAu));
	}
	if (S->Tide > 0.f && S->Partner)
	{
		R.Facts.Add(FString::Printf(TEXT("Filling its Roche lobe: drawn toward %s, losing gas from the inner Lagrange point"), *S->Partner->StarName));
	}
	if (S->bAccreting && S->Partner)
	{
		R.Facts.Add(FString::Printf(TEXT("Accretion disk fed by a stream from %s; orbit %.1f h, separation %.0f km"), *S->Partner->StarName, S->OrbitPeriodS / 3600.f, S->OrbitRadiusCm / 1.0e5));
	}
	if (Sys)
	{
		int32 Planets = 0;
		for (const APlanetBody* P : Sys->Planets) { if (P && !P->IsMoon()) { ++Planets; } }
		FString Line = FString::Printf(TEXT("%d planet%s"), Planets, Planets == 1 ? TEXT("") : TEXT("s"));
		if (Sys->Companion && Sys->Star) { Line += FString::Printf(TEXT(", binary with %s"), Sys->Companion == S ? *Sys->Star->StarName : *Sys->Companion->StarName); }
		R.Facts.Add(Line);
	}
	// What it is doing now, if it is doing anything; else, once in a while, something odd about it.
	struct FFind { const TCHAR* Text; int32 Points; };
	const FFind Found = bEjecting ? FFind{ TEXT("Coronal mass ejection in progress"), 150 } : bFlaring ? FFind{ TEXT("Unusually strong flare activity"), 100 }
		: bSpotted && Roll(R.Key, 6) < 0.5f ? FFind{ TEXT("A large sunspot group, cycle maximum"), 80 } : FFind{ TEXT("Anomalous neutrino flux from the core"), 200 };
	if (bEjecting || bFlaring || Roll(R.Key, 5) < 0.2f)
	{
		R.Discovery = Found.Text; R.Bonus += Found.Points;
		R.BonusNotes.Add(FString::Printf(TEXT("discovery +%d"), Found.Points));
	}
}

void UScienceScannerComponent::FactsForVessel(const AActor* A, FScanRecord& R) const
{
	if (const ABorgCube* Cube = Cast<ABorgCube>(A))
	{
		R.Facts.Add(FString::Printf(TEXT("Borg cube, %.0f m on a side"), Cube->SizeCm / 100.f));
		R.Facts.Add(FString::Printf(TEXT("Cutting beam range %s, hull %d%%"), *Km(Cube->BeamRangeCm), FMath::RoundToInt(100.f * Cube->Health / FMath::Max(Cube->MaxHealth, 1.f))));
		R.Facts.Add(TEXT("Threat assessment: extreme"));
		R.Discovery = TEXT("Collective subspace signal recorded"); R.Bonus += 200;
		R.BonusNotes.Add(TEXT("discovery +200"));
		return;
	}
	if (const ASpaceStation* St = Cast<ASpaceStation>(A))
	{
		const TCHAR* Style = TEXT("Starfleet");
		switch (St->GetBuiltStyle())
		{
		case EStationStyle::Spacedock: Style = TEXT("Spacedock-type"); break;
		case EStationStyle::K7: Style = TEXT("K-type deep space"); break;
		case EStationStyle::Regula: Style = TEXT("Regula-type research"); break;
		case EStationStyle::Campus: Style = TEXT("Jupiter-type research"); break;
		case EStationStyle::Relay: Style = TEXT("Epsilon-type relay"); break;
		case EStationStyle::NativeOrbital: Style = TEXT("Indigenous orbital"); break;
		case EStationStyle::Ring: Style = TEXT("ring-type"); break;
		default: break;
		}
		R.Facts.Add(FString::Printf(TEXT("%s station, %.0f m across"), Style, St->SizeCm / 100.f));
		const int32 Crew = 60 + (int32)(Roll(R.Key, 7) * 1200.f);
		R.Facts.Add(FString::Printf(TEXT("Hull %d%%, crew complement ~%d"), FMath::RoundToInt(100.f * St->Health / FMath::Max(St->MaxHealth, 1.f)), Crew));
		static const TCHAR* Finds[] = { TEXT("Trade manifests acquired"), TEXT("Starfleet science archive synchronised"), TEXT("Unregistered cargo in bay three") };
		if (Roll(R.Key, 8) < 0.5f) { R.Discovery = Finds[FMath::Clamp((int32)(Roll(R.Key, 9) * 3), 0, 2)]; R.Bonus += 60; R.BonusNotes.Add(TEXT("discovery +60")); }
		return;
	}
	if (const AProceduralStarship* Sh = Cast<AProceduralStarship>(A))
	{
		const EStarshipClass Type = Sh->GetBuiltClass();
		const FString Description = Type == EStarshipClass::Visitor ? TEXT("Unidentified vessel") :
			Type == EStarshipClass::Freighter ? TEXT("Civilian cargo vessel") :
			FString::Printf(TEXT("%s-class starship"), SlonkDesign::ClassName(Type));
		R.Facts.Add(FString::Printf(TEXT("%s, %.0f m"), *Description, Sh->SizeCm / 100.f));
		R.Facts.Add(FString::Printf(TEXT("Hull %d%%, %s"), FMath::RoundToInt(100.f * Sh->Health / FMath::Max(Sh->MaxHealth, 1.f)), Sh->Aboard == 0 ? TEXT("no power") : Sh->IsInWarp() ? TEXT("at warp") : Sh->Velocity.Size() > 100.0 ? TEXT("under impulse") : TEXT("station keeping")));
		// What she has to fight with, and who is aboard.
		const SlonkMind::FNature Is = SlonkMind::NatureOf(Type, Sh->Seed);
		R.Facts.Add(!Is.IsArmed() ? FString(TEXT("Unarmed")) : FString::Printf(TEXT("Armed: beams to %s%s%s"), *Km(Is.BeamCm), Is.TorpedoDamage > 0.f ? TEXT(", torpedoes") : TEXT(""), Is.bCloaks ? TEXT(", a cloak") : TEXT("")));
		if (!bQuiet && Sh->Aboard == 0) { R.Facts.Add(TEXT("Nobody aboard")); }
		else if (!bQuiet)
		{
			const bool bHauls = !Is.IsArmed() || Is.Temper == SlonkMind::ETemper::Meek;
			const int32 Aboard = Sh->Aboard > 0 ? Sh->Aboard : FMath::Max(3, FMath::RoundToInt(FMath::Square(Sh->SizeCm / 2.16e4) * (SlonkDesign::IsFleetClass(Type) ? 215.0 : bHauls ? 24.0 : 430.0) * (0.85 + 0.3 * Roll(R.Key, 16))));
			R.Facts.Add(FString::Printf(TEXT("%s%d aboard"), Sh->Aboard > 0 ? TEXT("") : TEXT("About "), Aboard));
			if (Sh->MaxShields > 0.f) { R.Facts.Add(FString::Printf(TEXT("Shields %s, at %.1f megahertz"), Sh->bShieldsUp ? *FString::Printf(TEXT("%d%%"), FMath::RoundToInt(100.f * Sh->Shields / Sh->MaxShields)) : TEXT("down"), 180.0 + 190.0 * FMath::Frac(Roll(R.Key, 17) + (GetWorld() ? GetWorld()->GetTimeSeconds() * 0.0137 : 0.0)))); }
		}
		if (Type != EStarshipClass::Visitor && !SlonkDesign::IsKlingon(Type) && !SlonkDesign::IsRomulan(Type) && Roll(R.Key, 10) < 0.35f) { R.Discovery = TEXT("Registry and crew roster cross-referenced"); R.Bonus += 40; R.BonusNotes.Add(TEXT("discovery +40")); }
		return;
	}
	if (const AStarshipPawn* Craft = Cast<AStarshipPawn>(A))
	{
		R.Facts.Add(FString::Printf(TEXT("%s, %.0f m"), *Craft->GetCraftName(), Craft->ShipLengthMeters));
		R.Facts.Add(FString::Printf(TEXT("Hull %d%%, shields %s"), FMath::RoundToInt(100.f * Craft->GetHullFraction()), *Craft->ShieldText().ToLower()));
		return;
	}
	if (const ASpaceVessel* V = Cast<ASpaceVessel>(A))
	{
		R.Facts.Add(FString::Printf(TEXT("Vessel %.0f m, hull %d%%"), V->SizeCm / 100.f, FMath::RoundToInt(100.f * V->Health / FMath::Max(V->MaxHealth, 1.f))));
	}
}

void UScienceScannerComponent::FactsForBelt(const AActor* A, FScanRecord& R) const
{
	if (const AImpactor* I = Cast<AImpactor>(A))
	{
		R.Facts.Add(FString::Printf(TEXT("%s, %s across"), I->IsComet() ? TEXT("Dirty ice and dust") : TEXT("Nickel-iron and silicate"), *Km(2.0 * I->Radius)));
		R.Facts.Add(FString::Printf(TEXT("On a course for %s: %.1f h to closest approach, %s"), *I->GetWorldName(), I->HoursToClosest(), I->WillHit() ? TEXT("on course") : *FString::Printf(TEXT("missing by %s"), *Km(I->MissDistanceCm()))));
		return;
	}
	const ABeltField* B = CastChecked<ABeltField>(A);
	R.Facts.Add(FString::Printf(TEXT("Orbit %.2f AU, %s wide"), B->BeltRadiusCm / AStarSystem::AuCm, *Km(2.0 * B->BeltHalfWidthCm)));
	R.Facts.Add(FString::Printf(TEXT("Bodies from %.0f m to %s across"), B->MinRockRadiusCm / 50.0, *Km(2.0 * B->MaxRockRadiusCm)));
	static const TCHAR* Kinds[] = { TEXT("nickel-iron"), TEXT("carbonaceous chondrite"), TEXT("silicate, ice-rich"), TEXT("mixed rubble piles") };
	R.Facts.Add(FString::Printf(TEXT("Composition: mostly %s"), Kinds[FMath::Clamp((int32)(Roll(R.Key, 11) * 4), 0, 3)]));
	if (Roll(R.Key, 12) < 0.4f) { R.Discovery = TEXT("Dilithium-bearing asteroids"); R.Bonus += 150; R.BonusNotes.Add(TEXT("discovery +150")); }
}

void UScienceScannerComponent::FactsForNebula(const AActor* A, FScanRecord& R) const
{
	const ANebula* N = CastChecked<ANebula>(A);
	R.Facts.Add(FString::Printf(TEXT("Diameter %s"), *Km(2.0 * N->GetRadiusCm())));
	R.Facts.Add(FString::Printf(TEXT("Optical depth %.2f, emission %.2f"), N->Density, N->Emission));
	static const TCHAR* Gas[] = { TEXT("hydrogen and ionised oxygen"), TEXT("metreon gas"), TEXT("sirillium and hydrogen"), TEXT("dust and molecular hydrogen") };
	R.Facts.Add(FString::Printf(TEXT("Composition: %s"), Gas[FMath::Clamp((int32)(Roll(R.Key, 13) * 4), 0, 3)]));
	struct FFind { const TCHAR* Text; int32 Points; };
	static const FFind Finds[] = { { TEXT("A protostar forming in the core"), 250 }, { TEXT("Pockets of sirillium gas"), 150 }, { TEXT("Subspace eddies in the filaments"), 120 } };
	if (Roll(R.Key, 14) < 0.5f)
	{
		const FFind& F = Finds[FMath::Clamp((int32)(Roll(R.Key, 15) * 3), 0, 2)];
		R.Discovery = F.Text; R.Bonus += F.Points; R.BonusNotes.Add(FString::Printf(TEXT("discovery +%d"), F.Points));
	}
}
