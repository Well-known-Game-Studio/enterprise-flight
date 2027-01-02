// Slonk - orders: the table of them. (What is made of the captain's words is in OrderWords.cpp.)
#include "Orders.h"
#include "BorgCube.h"
#include "CloakContact.h"
#include "ContactWatch.h"
#include "DockPilot.h"
#include "CornerDisplay.h"
#include "CrewPanel.h"
#include "FleetCompany.h"
#include "GameClock.h"
#include "GlassWorld.h"
#include "HailPanel.h"
#include "LcarsPanels.h"
#include "CrewSpeech.h"
#include "MissionPanel.h"
#include "MsdPanel.h"
#include "PlanetBody.h"
#include "ScienceScannerComponent.h"
#include "SectorNames.h"
#include "ShipConduct.h"
#include "SlonkUIRoot.h"
#include "SnareComponent.h"
#include "ReadingsComponent.h"
#include "AlienProbe.h"
#include "SpaceTarget.h"
#include "SpaceVessel.h"
#include "StarBody.h"
#include "StarChartPanel.h"
#include "StarshipHUD.h"
#include "StarshipMovementComponent.h"
#include "StarshipPawn.h"
#include "StarshipPlayerController.h"
#include "StarshipWeaponsComponent.h"
#include "TractorBeamComponent.h"
#include "WarpDriveComponent.h"
#include "Engine/World.h"

namespace SlonkOrders
{
	/** An order, with what is wanted to judge it and carry it out. */
	struct FAsk
	{
		AStarshipPawn& Us;
		const FOrder& Order;
		AActor* Of;
		AStarshipHUD* Hud;
		FString The() const { return Named(Us, Of); }
		bool AtWarp() const { return Us.WarpDrive && Us.WarpDrive->IsWarpEngaged(); }
	};
	using FSay = TFunction<FString(const FAsk&)>;
	using FDo = TFunction<bool(const FAsk&, FString&)>;
	/** Say is the whole of it, Word how it stands in a list under the name of the thing. */
	struct FKind { FName Id; EStation To; const TCHAR* Word; FSay Say, Why; FDo Do; };

	static const TCHAR* const SideNames[4] = { TEXT("forward"), TEXT("aft"), TEXT("port"), TEXT("starboard") };

	/** The boards that fill the screen, by what they are asked for as. */
	struct FBoard { const TCHAR* Name; const TCHAR* Words; UClass* (*Class)(); };
	static const FBoard Boards[] = {
		{ TEXT("star chart"), TEXT("star chart|chart|starmap|star map"), [] { return UStarChartPanel::StaticClass(); } },
		{ TEXT("tactical board"), TEXT("tactical board|tactical station|tactical panel"), [] { return UTacticalPanel::StaticClass(); } },
		{ TEXT("engineering board"), TEXT("engineering"), [] { return UEngineeringPanel::StaticClass(); } },
		{ TEXT("communications board"), TEXT("communications board|comms board|hailing board"), [] { return UHailPanel::StaticClass(); } },
		{ TEXT("sickbay board"), TEXT("sickbay|medical"), [] { return UMedicalPanel::StaticClass(); } },
		{ TEXT("crew list"), TEXT("crew|crew list"), [] { return UCrewPanel::StaticClass(); } },
		{ TEXT("mission board"), TEXT("mission board|missions board|missions"), [] { return UMissionPanel::StaticClass(); } },
		{ TEXT("science log"), TEXT("science log|log"), [] { return UScienceLogPanel::StaticClass(); } },
		{ TEXT("systems display"), TEXT("systems display|cutaway|master systems"), [] { return UMsdPanel::StaticClass(); } },
		{ TEXT("controls"), TEXT("controls|help"), [] { return UControlsPanel::StaticClass(); } },
		{ TEXT("settings"), TEXT("settings"), [] { return USettingsPanel::StaticClass(); } },
		{ TEXT("main menu"), TEXT("main menu|menu"), [] { return UMainMenuPanel::StaticClass(); } },
	};

	int32 NumBoards() { return UE_ARRAY_COUNT(Boards); }
	const TCHAR* BoardWords(int32 Which) { return Boards[FMath::Clamp(Which, 0, NumBoards() - 1)].Words; }

	USlonkUIRoot* Interface(const AStarshipPawn& Us)
	{
		const UWorld* World = Us.GetWorld();
		const AStarshipPlayerController* PC = World ? Cast<AStarshipPlayerController>(World->GetFirstPlayerController()) : nullptr;
		return PC ? PC->GetUIRoot() : nullptr;
	}

	static bool IsVessel(const AActor* A) { return A && A->IsA<ASpaceVessel>() && !A->IsA<ASpaceStation>(); }
	static UShipConductComponent* Mind(const AActor* A) { const AProceduralStarship* S = Cast<AProceduralStarship>(A); return S ? S->Conduct.Get() : nullptr; }

	FString Named(AStarshipPawn& Us, const AActor* A)
	{
		if (!A) { return TEXT("it"); }
		if (const UReadingsComponent::FHeld* H = UReadingsComponent::FindIn(&Us, A)) { return UReadingsComponent::Called(*H); }
		FString Label;
		if (AStarshipHUD* H = Us.PlayerHUD())
		{
			if (!A->IsA<ASpaceVessel>()) { if (const FNavObject* O = H->GetNavObjects().FindByPredicate([A](const FNavObject& X) { return X.Actor == A; })) { Label = O->Label; } }
		}
		if (Label.IsEmpty()) { Label = UContactWatchComponent::Label(&Us, A); }
		if (Label.StartsWith(TEXT("Contact ")) || Label.StartsWith(TEXT("Sensor "))) { return Label.Left(1).ToLower() + Label.Mid(1); }
		if (!IsVessel(A)) { return Label; }
		// (A ship is spoken of without her letters: "the Hood".)
		for (const TCHAR* Letters : { TEXT("USS "), TEXT("U.S.S. "), TEXT("SS "), TEXT("S.S. ") }) { if (Label.StartsWith(Letters)) { Label.RightChopInline(FCString::Strlen(Letters)); break; } }
		return Label.StartsWith(TEXT("The ")) ? TEXT("the ") + Label.Mid(4) : TEXT("the ") + Label;
	}

	FString SayHeading(const FVector& Dir)
	{
		const FRotator R = Dir.Rotation();
		const int32 Mark = FMath::RoundToInt(R.Pitch);
		return FString::Printf(TEXT("%03d mark %d"), FMath::RoundToInt(FRotator::ClampAxis(R.Yaw)) % 360, Mark < 0 ? 360 + Mark : Mark);
	}

	FString SayShare(double Share)
	{
		const TCHAR* Of = FMath::IsNearlyEqual(Share, 0.25, 0.01) ? TEXT("one quarter") : FMath::IsNearlyEqual(Share, 0.5, 0.01) ? TEXT("half") : FMath::IsNearlyEqual(Share, 0.75, 0.01) ? TEXT("three quarter") : Share > 0.99 ? TEXT("full") : nullptr;
		return Of ? FString::Printf(TEXT("%s impulse"), Of) : FString::Printf(TEXT("%.3g%% impulse"), Share * 100.0);
	}

	/** "20 degrees to port and 5 up". */
	static FString SayTurn(double Up, double Over)
	{
		FString S;
		if (!FMath::IsNearlyZero(Over, 0.05)) { S = FString::Printf(TEXT("%.0f degrees to %s"), FMath::Abs(Over), Over < 0.0 ? TEXT("port") : TEXT("starboard")); }
		if (!FMath::IsNearlyZero(Up, 0.05)) { S += (S.IsEmpty() ? FString::Printf(TEXT("%.0f degrees "), FMath::Abs(Up)) : FString::Printf(TEXT(" and %.0f "), FMath::Abs(Up))) + (Up < 0.0 ? TEXT("down") : TEXT("up")); }
		return S;
	}

	static FString Capital(const FString& S) { return S.Left(1).ToUpper() + S.Mid(1); }

	/** Weapons go on it when they can: on us and on ours they cannot. */
	static FString WhyNoTarget(const FAsk& K)
	{
		if (!K.Us.Weapons) { return TEXT("We carry no weapons, Captain."); }
		if (!SlonkCloak::WeaponsFree(&K.Us)) { return TEXT("Not from here, Captain."); }
		if (K.Of && UFleetCompanyComponent::SideOf(&K.Us).Contains(K.Of)) { return TEXT("She's one of ours, Captain!"); }
		// (Whatever it may be: that one of them can be locked on to and another not would say what they are.)
		if (UReadingsComponent::IsUnknown(&K.Us, K.Of)) { return TEXT("There isn't enough of it to lock on to, Captain. It wants a scan first."); }
		if (!K.Of || !K.Of->ActorHasTag(ASpaceTarget::TargetableTag) || !SlonkCloak::CanTrack(K.Of)) { return TEXT("There's nothing there to lock on to, Captain."); }
		if (UContactWatchComponent::RangeCm(&K.Us, K.Of) > K.Us.Weapons->TargetScanRange) { return TEXT("Too far off for a lock, Captain."); }
		return FString();
	}
	/** Something to fire at: what is named, or what is locked; and never one of our own, who may have joined us since. */
	static FString WhyNoFire(const FAsk& K)
	{
		if (K.Of && !(K.Us.Weapons && K.Us.Weapons->LockedTarget == K.Of)) { return WhyNoTarget(K); }
		if (!K.Us.Weapons) { return TEXT("We carry no weapons, Captain."); }
		if (!SlonkCloak::WeaponsFree(&K.Us)) { return TEXT("Not from here, Captain."); }
		const AActor* At = K.Us.Weapons->LockedTarget.Get(); if (!At) { return TEXT("Fire at what, Captain? Nothing is locked."); }
		return UFleetCompanyComponent::SideOf(&K.Us).Contains(At) ? FString(TEXT("She's one of ours, Captain!")) : FString();
	}

	// ---- A part of a ship: "her port nacelle".

	/** What is asked for, and on which side of her; false when it is the whole of her. */
	static bool PartOf(const FOrder& O, SlonkSectors::EPart& Part, SlonkSectors::EWhere& Where)
	{
		const int32 a = (int32)O.A - 1, b = (int32)O.B; if (a < 0 || a >= (int32)SlonkSectors::EPart::Count) { return false; }
		Part = (SlonkSectors::EPart)a; Where = b > 0 && b < (int32)SlonkSectors::EWhere::Count ? (SlonkSectors::EWhere)b : SlonkSectors::EWhere::Anywhere; return true;
	}
	/** "The Hood's port engine", "her engines"; or whom it is, when it is the whole of her. */
	static FString ThePart(const FAsk& K)
	{
		SlonkSectors::EPart Part; SlonkSectors::EWhere Where; if (!PartOf(K.Order, Part, Where)) { return K.The(); }
		return (K.Of ? K.The() + TEXT("'s ") : FString(TEXT("her "))) + SlonkSectors::SayPart(Part, Where);
	}
	/** Why no part of her can be aimed at. (One that has not been scanned is, first.) */
	static FString WhyNoPart(const FAsk& K)
	{
		SlonkSectors::EPart Part; SlonkSectors::EWhere Where; if (!PartOf(K.Order, Part, Where)) { return FString(); }
		AActor* At = K.Of ? K.Of : K.Us.Weapons->LockedTarget.Get(); const ASpaceVessel* Her = Cast<ASpaceVessel>(At); const UScienceScannerComponent* Eyes = K.Us.Scanner;
		if (!Her || Her->Sectors.Sites.IsEmpty()) { return TEXT("There's no part of that to pick out, Captain."); }
		if (Eyes && Eyes->HasSectorScan(Her)) { FString No; SlonkSectors::FindPart(Her->Sectors, Part, Where, Her->GetActorTransform().InverseTransformPosition(K.Us.GetActorLocation()), &No); return No; }
		return Eyes && Eyes->IsBusy() && !Eyes->IsQuiet() && Eyes->GetTarget() == At ? FString() : Why(K.Us, FOrder(TEXT("scan.this"), At));
	}
	static FString RecordName(const FAsk& K);
	/** Some would rather not be looked at, and will do something about it: the captain hears that before she says so herself. */
	static bool Minds(const AActor* A) { const AProceduralStarship* S = Cast<AProceduralStarship>(A); return S && S->Conduct && S->Conduct->ResentsScan(); }
	/** Aim at it: now, if she has been scanned, or as soon as she has been. False when nothing comes of it. */
	static bool TakeAim(const FAsk& K, FString& Reply)
	{
		SlonkSectors::EPart Part; SlonkSectors::EWhere Where; if (!PartOf(K.Order, Part, Where)) { return false; }
		UStarshipWeaponsComponent& Arms = *K.Us.Weapons; UScienceScannerComponent* Eyes = K.Us.Scanner; AActor* At = Arms.LockedTarget;
		if (Arms.AimAt(Part, Where)) { Reply = FString::Printf(TEXT("Aiming at her %s."), *SlonkSectors::SaySector(CastChecked<ASpaceVessel>(At)->Sectors.Sites[Arms.SectorNumber() - 1])); return true; }
		if (!Eyes || Eyes->HasSectorScan(At)) { Reply = TEXT("I can't get a fix on that, Captain."); return false; }
		const bool bMinds = Minds(At); FString No; if (!(Eyes->IsBusy() && !Eyes->IsQuiet() && Eyes->GetTarget() == At) && !Eyes->BeginScan(At, RecordName(FAsk{ K.Us, K.Order, At, K.Hud }), No)) { Reply = No.Left(1).ToUpper() + No.Mid(1) + TEXT("."); return false; }
		Arms.AimWhenScanned(Part, Where);
		Reply = Eyes->Faces(At) ? FString::Printf(TEXT("Scanning her first, Captain%s. Then I'll have her %s."), bMinds ? TEXT(", and they may not like it") : TEXT(""), *SlonkSectors::SayPart(Part, Where)) : FString(bMinds ? TEXT("I need a scan of her for that, Captain, and they may not like it. Bring her ahead of us.") : TEXT("I need a scan of her for that, Captain. Bring her ahead of us."));
		return true;
	}
	/** Fire at it, if that is what was ordered. (No shot goes off by itself later on, nor at the whole of her instead: when she has been
	 *  scanned the captain is told, and says so again.) */
	static bool ReadyToFire(const FAsk& K, FString& Reply)
	{
		SlonkSectors::EPart Part; SlonkSectors::EWhere Where; if (K.Of) { K.Us.Weapons->SetLockedTarget(K.Of); } if (!PartOf(K.Order, Part, Where)) { return true; }
		const bool bAims = TakeAim(K, Reply); if (bAims && !K.Us.Weapons->IsToAim()) { return true; }
		if (bAims) { if (K.Us.Weapons->PhaserTarget() == K.Us.Weapons->LockedTarget) { K.Us.Weapons->StopPhasers(); } Reply += TEXT(" Holding fire till then."); } return false;
	}
	static FString WhyNoHelm(const FAsk& K)
	{
		const UStarshipMovementComponent* M = K.Us.Movement;
		return !M ? FString(TEXT("She has no helm to answer.")) : M->bLanded ? FString(TEXT("We're on the ground, Captain.")) : M->bMoored ? FString(TEXT("We're still moored, Captain.")) : FString();
	}
	/** The same for a course, and for impulse through the doors: in a berth the helm takes her out of it first. */
	static FString WhyNoWay(const FAsk& K) { return K.Us.Movement && K.Us.Movement->bMoored ? FString() : WhyNoHelm(K); }
	static bool InHarbour(const FAsk& K) { return K.Us.Movement && K.Us.Movement->Harbour.IsValid(); }
	static FString WhyNoCourse(const FAsk& K)
	{
		if (!K.Hud || !K.Of) { return TEXT("For where, Captain?"); }
		return K.Hud->GetNavObjects().ContainsByPredicate([&](const FNavObject& O) { return O.Actor == K.Of; }) ? FString() : FString(TEXT("It isn't on the charts, Captain."));
	}
	static FString WhyNoHail(const FAsk& K, int32 What)
	{
		const UShipConductComponent* C = Mind(K.Of);
		if (const UReadingsComponent::FHeld* H = UReadingsComponent::FindIn(&K.Us, K.Of)) { return H->State < SlonkReadings::EState::MadeOut ? TEXT("There's no answer, Captain. I can't say that there's anybody there to give one.") : H->T.Kind == SlonkReadings::EKind::Wreck ? TEXT("There's nobody aboard her to answer, Captain.") : TEXT("There's nobody there to talk to, Captain."); }
		if (const AProceduralStarship* Her = Cast<AProceduralStarship>(K.Of); Her && Her->Aboard == 0) { return TEXT("There's no answer from her, Captain."); }
		if (!C || !UShipConductComponent::InHail(K.Us).Contains(C)) { return K.Of ? TEXT("She's out of hail, Captain.") : TEXT("Hail whom, Captain?"); }
		if (What >= 0 && !C->CouldHail((SlonkMind::EHail)What)) { return C->GetMind().DeafLeft() > 0.f ? TEXT("She isn't listening. Give her a moment, Captain.") : TEXT("There's no sense in that now, Captain."); }
		return FString();
	}
	static FString WhyNoAnswer(const FAsk& K, bool bCaller)
	{
		const USnareComponent* S = USnareComponent::Of(&K.Us);
		if (!S || (bCaller ? !S->IsCalling(K.Of) : !S->HasSuspicion())) { return TEXT("There's nobody to say it to, Captain."); }
		return S->Get().DeafLeft() > 0.f ? FString(TEXT("Nobody is listening. Give them a moment, Captain.")) : FString();
	}

	/** So near a thing that it can be gone round, or kept by. (From the far side of the system the hold would be a course and no orbit.) */
	static bool NearEnough(const AStarshipPawn& Us, const AActor* A) { const APlanetBody* World = Cast<APlanetBody>(A); return UContactWatchComponent::RangeCm(&Us, A) <= (World ? World->GetRadiusCm() * 20.0 : 5.0e7); }
	/** What an orbit is held round: what is named, what the course is for if we are there, or the nearest world. */
	static AActor* Round(const FAsk& K)
	{
		if (K.Of || !K.Hud) { return K.Of; }
		if (AActor* A = K.Hud->NavTarget.Get(); A && A != &K.Us && !A->IsA<ASpaceVessel>() && NearEnough(K.Us, A)) { return A; }
		AActor* Best = nullptr; double Least = TNumericLimits<double>::Max();
		for (const FNavObject& O : K.Hud->GetNavObjects())
		{
			const APlanetBody* World = Cast<APlanetBody>(O.Actor); if (!World || !NearEnough(K.Us, World)) { continue; }
			const double Off = FVector::Dist(World->GetActorLocation(), K.Us.GetActorLocation()) - World->GetRadiusCm(); if (Off < Least) { Least = Off; Best = O.Actor; }
		}
		return Best;
	}
	/** The ship is taken out of whatever else has the flying of her, for an order that is about her way. */
	static void TakeHer(const FAsk& K) { K.Us.TakeThrottle(); if (K.Us.AutopilotState != 0) { K.Us.SetAutopilot(0, 0.0, 0.f); } if (K.Us.Movement && K.Us.Movement->bOrbitHold) { K.Us.SetOrbitHold(false); } }

	/** The name that a thing's record goes by: a ship's own, whatever she is called till it is made. */
	static FString RecordName(const FAsk& K)
	{
		if (const ASpaceVessel* V = Cast<ASpaceVessel>(K.Of)) { return V->GetDisplayName(); }
		if (const ASpaceTarget* T = Cast<ASpaceTarget>(K.Of)) { return T->GetDisplayName(); }
		if (K.Hud) { if (const FNavObject* O = K.Hud->GetNavObjects().FindByPredicate([&](const FNavObject& X) { return X.Actor == K.Of; })) { return O->Label; } }
		return K.Of ? K.Of->GetActorNameOrLabel() : FString();
	}

	/** The sensors are ready, and what they are to look at is not where they look. */
	static FString NotAhead(const FAsk& K, bool bMinds = false) { return bMinds ? TEXT("She has to be ahead of us for that, Captain. I'll scan her when she is, but they may not like it.") : K.Of->IsA<ASpaceVessel>() && !UReadingsComponent::FindIn(&K.Us, K.Of) ? TEXT("She has to be ahead of us for that, Captain. I'll scan her when she is.") : TEXT("It has to be ahead of us for that, Captain. I'll scan it when it is."); }

	static TArray<FKind> Make()
	{
		TArray<FKind> All;
		auto T = [](const TCHAR* Text) { return [Text](const FAsk&) { return FString(Text); }; };
		const FSay Free = [](const FAsk&) { return FString(); };
		auto Add = [&](const TCHAR* Id, EStation To, const TCHAR* Word, FSay Say, FSay Why, FDo Do) { All.Add({ FName(Id), To, Word, MoveTemp(Say), MoveTemp(Why), MoveTemp(Do) }); };
		const EStation Tac = EStation::Tactical, Helm = EStation::Helm, Sci = EStation::Science, Eng = EStation::Engineering, Ops = EStation::Operations;
		const FSay Crewed = [](const FAsk& K) { return K.Us.Systems ? FString() : FString(TEXT("There's nobody aboard to see to it.")); };

		// ---- The alert and the shields. Whoever has the board says what is done.
		auto Alert = [](EAlertState To) { return [To](const FAsk& K, FString&) { K.Us.Systems->SetAlert(To); return true; }; };
		Add(TEXT("alert.green"), Tac, TEXT("Condition green"), T(TEXT("Condition green")), Crewed, Alert(EAlertState::Green));
		Add(TEXT("alert.yellow"), Tac, TEXT("Yellow alert"), T(TEXT("Yellow alert")), Crewed, Alert(EAlertState::Yellow));
		Add(TEXT("alert.red"), Tac, TEXT("Red alert"), T(TEXT("Red alert")), Crewed, Alert(EAlertState::Red));
		Add(TEXT("shields.up"), Tac, TEXT("Raise shields"), T(TEXT("Raise shields")), [](const FAsk& K) { return !K.Us.Systems ? FString(TEXT("They're up, and stay up.")) : K.Us.ShieldsOrdered() ? FString(TEXT("They're up, Captain.")) : FString(); }, Alert(EAlertState::Yellow));
		Add(TEXT("shields.down"), Tac, TEXT("Lower shields"), T(TEXT("Lower shields")), [](const FAsk& K) { return !K.Us.Systems ? FString(TEXT("There's nobody aboard to see to it.")) : K.Us.ShieldsOrdered() ? FString() : FString(TEXT("They're down, Captain.")); }, Alert(EAlertState::Green));
		Add(TEXT("shields.reinforce"), Tac, TEXT("Reinforce"), [](const FAsk& K) { return FString::Printf(TEXT("Reinforce the %s shield"), SideNames[FMath::Clamp((int32)K.Order.A, 0, 3)]); }, Crewed,
			[](const FAsk& K, FString&) { K.Us.Systems->ReinforceShields(FMath::Clamp((int32)K.Order.A, 0, 3)); return true; });
		Add(TEXT("shields.even"), Tac, TEXT("Even them"), T(TEXT("Even the shields")), Crewed, [](const FAsk& K, FString&) { K.Us.Systems->ReinforceShields(-1); return true; });

		// ---- Weapons.
		Add(TEXT("target.this"), Tac, TEXT("Lock weapons on"), [](const FAsk& K) { return FString::Printf(TEXT("Lock weapons on %s"), *K.The()); },
			[](const FAsk& K) { const FString No = WhyNoTarget(K); return !No.IsEmpty() ? No : K.Us.Weapons->LockedTarget == K.Of ? FString(TEXT("Locked already, Captain.")) : FString(); },
			[](const FAsk& K, FString& Reply) { K.Us.Weapons->SetLockedTarget(K.Of); Reply = FString::Printf(TEXT("Target locked: %s."), *K.The()); return true; });
		auto Locked = [](const FAsk& K, FString& Reply) { const AActor* A = K.Us.Weapons->LockedTarget; Reply = A ? FString::Printf(TEXT("Target locked: %s."), *Named(K.Us, A)) : FString(TEXT("No targets in range.")); return A != nullptr; };
		const FSay Armed = [](const FAsk& K) { return K.Us.Weapons ? FString() : FString(TEXT("We carry no weapons, Captain.")); };
		Add(TEXT("target.sector"), Tac, TEXT("Aim at sector"),
			[](const FAsk& K) { return K.Order.A==0. ? FString(TEXT("Aim at center mass")) : FString::Printf(TEXT("Target sector %.0f"),K.Order.A); },
			[](const FAsk& K)
			{
				const auto* Target=K.Us.Weapons ? Cast<ASpaceVessel>(K.Us.Weapons->LockedTarget.Get()) : nullptr;
				if (!Target || (K.Of && K.Of!=Target)) { return FString(TEXT("Lock the ship first, Captain.")); }
				if (K.Order.A==0.) { return FString(); }
				if (!K.Us.Weapons->CanSelectSector()) { return FString(TEXT("We need a completed scan and a stable lock.")); }
				return K.Order.A>=1. && K.Order.A<=Target->Sectors.Sites.Num() && K.Order.A==FMath::FloorToDouble(K.Order.A)
					? FString() : FString(TEXT("No such sector on that ship."));
			},
			[](const FAsk& K, FString& Reply)
			{
				if (!K.Us.Weapons->SelectSector(int32(K.Order.A))) { return false; }
				const int32 On=K.Us.Weapons->SectorNumber();
				Reply=On ? FString::Printf(TEXT("Aiming at her %s."),*SlonkSectors::SaySector(CastChecked<ASpaceVessel>(K.Us.Weapons->LockedTarget)->Sectors.Sites[On-1])) : FString(TEXT("Aiming at the middle of her."));
				return true;
			});
		Add(TEXT("target.part"), Tac, TEXT("Aim at a part of her"), [](const FAsk& K) { return FString::Printf(TEXT("Aim at %s"), *ThePart(K)); },
			[](const FAsk& K)
			{
				const bool bOn = K.Us.Weapons && K.Us.Weapons->LockedTarget && (!K.Of || K.Of == K.Us.Weapons->LockedTarget); if (!K.Of && !bOn) { return FString(TEXT("Aim at whose, Captain? Nothing is locked.")); }
				const FString No = bOn ? FString() : WhyNoTarget(K); return No.IsEmpty() ? WhyNoPart(K) : No;
			},
			[](const FAsk& K, FString& Reply) { if (K.Of) { K.Us.Weapons->SetLockedTarget(K.Of); } return TakeAim(K, Reply); });
		Add(TEXT("target.next"), Tac, TEXT("Next target"), T(TEXT("Next target")), Armed,
			// (With more to follow it has been settled already who that is: see the reader.)
			[Locked](const FAsk& K, FString& Reply) { if (K.Of && WhyNoTarget(K).IsEmpty()) { K.Us.Weapons->SetLockedTarget(K.Of); } else { K.Us.Weapons->CycleTarget(); } return Locked(K, Reply); });
		Add(TEXT("target.nearest"), Tac, TEXT("Lock on the nearest"), [](const FAsk& K) { return FString(K.Order.A > 0.0 ? TEXT("Lock weapons") : TEXT("Lock on the nearest")); }, Armed,
			[Locked](const FAsk& K, FString& Reply) { if (K.Of && WhyNoTarget(K).IsEmpty()) { K.Us.Weapons->SetLockedTarget(K.Of); } else if (K.Order.A <= 0.0 || !K.Us.Weapons->LockedTarget || UFleetCompanyComponent::SideOf(&K.Us).Contains(K.Us.Weapons->LockedTarget)) { K.Us.Weapons->LockNearest(); } return Locked(K, Reply); });
		Add(TEXT("target.clear"), Tac, TEXT("Release the lock"), T(TEXT("Release the lock")), [](const FAsk& K) { return K.Us.Weapons && K.Us.Weapons->LockedTarget ? FString() : FString(TEXT("Nothing is locked, Captain.")); },
			[](const FAsk& K, FString& Reply) { K.Us.Weapons->ClearTarget(); Reply = TEXT("Weapons released."); return true; });
		Add(TEXT("weapons.phasers"), Tac, TEXT("Fire phasers"), [](const FAsk& K) { return K.Of || K.Order.A > 0.0 ? FString::Printf(TEXT("Fire phasers at %s"), *ThePart(K)) : FString(TEXT("Fire phasers")); },
			[](const FAsk& K)
			{
				const FString No = WhyNoFire(K); if (!No.IsEmpty()) { return No; }
				const AActor* At = K.Of ? K.Of : K.Us.Weapons->LockedTarget.Get();
				const double Off = UContactWatchComponent::RangeCm(&K.Us, At);
				return Off > K.Us.Weapons->PhaserRange ? FString::Printf(TEXT("Out of phaser range, Captain: %s, and they reach %.0f km."), *SlonkWatch::SayRange(Off), K.Us.Weapons->PhaserRange / 1.0e5)
					: K.Us.Weapons->GetPhaserEnergy() <= 0.02f ? FString(TEXT("The banks are empty, Captain.")) : WhyNoPart(K);
			},
			[](const FAsk& K, FString& Reply)
			{
				if (!ReadyToFire(K, Reply)) { return false; }
				// (There is one set of banks. Those who were firing at somebody else say that they are not any more.)
				UStarshipWeaponsComponent& W = *K.Us.Weapons; const bool bShifts = W.IsFiringPhasers() && W.PhaserTarget() != W.LockedTarget;
				W.FirePhasersFor(3.f); Reply = bShifts ? FString::Printf(TEXT("Shifting phasers to %s."), *Named(K.Us, W.LockedTarget)) : FString(TEXT("Firing phasers.")); return W.IsFiringPhasers();
			});
		Add(TEXT("weapons.torpedo"), Tac, TEXT("Fire a torpedo"), [](const FAsk& K) { return K.Of || K.Order.A > 0.0 ? FString::Printf(TEXT("Fire a torpedo at %s"), *ThePart(K)) : FString(TEXT("Fire a torpedo")); },
			[](const FAsk& K)
			{
				const FString No = WhyNoFire(K); if (!No.IsEmpty()) { return No; }
				const UStarshipWeaponsComponent& W = *K.Us.Weapons;
				return !W.bUnlimitedTorpedoes && W.TorpedoesCarried <= 0 ? FString(TEXT("Magazine's empty, Captain.")) : W.GetTorpedoReadiness() < 1.f ? FString(TEXT("Tubes reloading.")) : WhyNoPart(K);
			},
			// (Whatever else may be in the way of it has been said already.)
			[](const FAsk& K, FString& Reply) { if (!ReadyToFire(K, Reply)) { return false; } const bool bGone = K.Us.Weapons->FireTorpedo(); if (bGone) { Reply = TEXT("Torpedo away."); } return bGone; });
		Add(TEXT("weapons.cease"), Tac, TEXT("Cease fire"), T(TEXT("Cease fire")), Armed, [](const FAsk& K, FString& Reply) { K.Us.Weapons->StopPhasers(); Reply = TEXT("Holding fire."); return true; });

		// ---- What is said to other ships, and asked of them.
		Add(TEXT("hail.open"), Ops, TEXT("Hail"), [](const FAsk& K) { return FString::Printf(TEXT("Hail %s"), *K.The()); }, [](const FAsk& K) { return WhyNoHail(K, -1); },
			[](const FAsk& K, FString& Reply) { if (K.Hud) { K.Hud->OnChannel = K.Of; K.Hud->HungUp.Remove(K.Of); K.Hud->PickTab(ECornerTab::Comms); } Reply = TEXT("Hailing frequencies open, Captain."); return true; });
		Add(TEXT("hail.close"), Ops, TEXT("Close the channel"), T(TEXT("Close the channel")), [](const FAsk& K) { return K.Hud && SlonkCorner::Channel(K.Us) ? FString() : FString(TEXT("There's no channel open, Captain.")); },
			// (One that waits for an answer goes on waiting; but the captain has heard her.)
			[](const FAsk& K, FString& Reply) { K.Hud->HungUp.AddUnique(SlonkCorner::Channel(K.Us)->GetOwner()); K.Hud->OnChannel = nullptr; Reply = TEXT("Channel closed."); return true; });
		Add(TEXT("hail.say"), Ops, TEXT("Say it"), [](const FAsk& K) { const UShipConductComponent* C = Mind(K.Of); return C ? SlonkMind::HailText((SlonkMind::EHail)(int32)K.Order.A, C->GetMind().GetMood()) : FString(TEXT("Say it")); },
			[](const FAsk& K) { return WhyNoHail(K, FMath::Clamp((int32)K.Order.A, 0, (int32)SlonkMind::EHail::Count - 1)); },
			[](const FAsk& K, FString&) { if (K.Hud) { K.Hud->OnChannel = K.Of; K.Hud->HungUp.Remove(K.Of); } UShipConductComponent::HailFrom(K.Us, *Mind(K.Of), (SlonkMind::EHail)(int32)K.Order.A); return true; });   // (taken or not, it has been said, and she answers for herself)
		Add(TEXT("help.call"), Ops, TEXT("Call for help"), T(TEXT("Call for help")), [](const FAsk& K) { const UFleetCompanyComponent* C = UFleetCompanyComponent::Of(&K.Us); return !C ? FString(TEXT("There's nobody to call, Captain.")) : C->IsCalling() ? FString(TEXT("We're calling now, Captain.")) : FString(); },
			[](const FAsk& K, FString&) { return UFleetCompanyComponent::Of(&K.Us)->Call(); });
		Add(TEXT("company.ask"), Ops, TEXT("Ask her to join us"), [](const FAsk& K) { return FString::Printf(TEXT("Ask %s to join us"), *K.The()); },
			[](const FAsk& K) { const FString No = WhyNoHail(K, -1); return !No.IsEmpty() ? No : UFleetCompanyComponent::Of(&K.Us) ? FString() : FString(TEXT("Not from here, Captain.")); },
			[](const FAsk& K, FString&) { return UFleetCompanyComponent::Of(&K.Us)->Ask(*CastChecked<AProceduralStarship>(K.Of)); });
		Add(TEXT("company.order"), Ops, TEXT("Order her"), [](const FAsk& K) { return FString::Printf(TEXT("%s: %s"), *Capital(K.The()), *SlonkAid::OrderText((SlonkAid::EOrder)(int32)K.Order.A)); },
			[](const FAsk& K)
			{
				const UFleetCompanyComponent* C = UFleetCompanyComponent::Of(&K.Us); if (!C || !C->Find(K.Of)) { return FString(TEXT("She isn't ours to order, Captain.")); }
				return (SlonkAid::EOrder)(int32)K.Order.A == SlonkAid::EOrder::Attack && !(K.Us.Weapons && K.Us.Weapons->LockedTarget) ? FString(TEXT("Attack what, Captain? Nothing is locked.")) : FString();
			},
			[](const FAsk& K, FString&) { return UFleetCompanyComponent::Of(&K.Us)->Give(*CastChecked<AProceduralStarship>(K.Of), (SlonkAid::EOrder)(int32)K.Order.A); });
		Add(TEXT("dark.callout"), Ops, TEXT("Show yourself"), T(TEXT("Whoever is out there, show yourself")), [](const FAsk& K) { return WhyNoAnswer(K, false); }, [](const FAsk& K, FString&) { USnareComponent::Of(&K.Us)->CallOut(); return true; });
		Add(TEXT("dark.prove"), Ops, TEXT("Ask what only her captain would know"), T(TEXT("Ask her what only her captain would know")), [](const FAsk& K) { const FString No = WhyNoAnswer(K, true); return !No.IsEmpty() ? No : USnareComponent::Of(&K.Us)->Get().HasAnswered() ? FString(TEXT("We have heard enough to know, Captain.")) : FString(); },
			[](const FAsk& K, FString&) { USnareComponent::Of(&K.Us)->Prove(); return true; });
		Add(TEXT("dark.accuse"), Ops, TEXT("Tell her we know what this is"), T(TEXT("We know what this is: come out")), [](const FAsk& K) { const FString No = WhyNoAnswer(K, true); return !No.IsEmpty() ? No : USnareComponent::Of(&K.Us)->Get().CanAccuse() ? FString() : FString(TEXT("She has been told so. We need something new to put to her.")); },
			[](const FAsk& K, FString&) { USnareComponent::Of(&K.Us)->Accuse(); return true; });

		// ---- The sensors, and the tractor beam.
		Add(TEXT("scan.this"), Sci, TEXT("Scan"), [](const FAsk& K) { return K.Of ? FString::Printf(TEXT("Scan %s"), *K.The()) : FString(TEXT("Survey the ground")); },
			[](const FAsk& K)
			{
				if (!K.Us.Scanner) { return FString(TEXT("We've nothing to scan it with.")); }
				if (!K.Of) { return K.Us.Movement && K.Us.Movement->bLanded ? FString() : FString(TEXT("Scan what, Captain?")); }
				EScanKind Kind; double Off, Reach;
				if (K.Of->IsA<AGlassWorld>() || !UScienceScannerComponent::ClassifyTarget(K.Of, Kind)) { return FString(TEXT("The scanner makes nothing of it, Captain.")); }
				if (K.AtWarp()) { return FString(TEXT("The sensors are blind at warp, Captain.")); }
				if (K.Us.Scanner->IsBusy() && !K.Us.Scanner->IsQuiet() && K.Us.Scanner->GetTarget() == K.Of) { return FString(TEXT("We're scanning it now, Captain.")); }
				if (!K.Us.Scanner->InRange(K.Of, Kind, Off, Reach)) { return SlonkCloak::CanTrack(K.Of) ? FString::Printf(TEXT("Out of sensor range, Captain. We'd need to be within %s."), *SlonkWatch::SayRange(Reach)) : FString(TEXT("It's too faint for a scan, Captain.")); }
				return FString();
			},
			[](const FAsk& K, FString& Reply)
			{
				const bool bMinds = Minds(K.Of); FString No; const bool bOn = K.Of ? K.Us.Scanner->BeginScan(K.Of, RecordName(K), No) : K.Us.Scanner->BeginSurfaceSurvey(Cast<APlanetBody>(K.Us.Movement->GroundBody.Get()), No);
				Reply = !bOn ? Capital(No) + TEXT(".") : K.Of && !K.Us.Scanner->Faces(K.Of) ? NotAhead(K, bMinds) : FString(bMinds ? TEXT("Scanning. They'll know it, Captain, and they may not like it.") : TEXT("Scanning.")); return bOn;
			});
		// By what comes from her of itself: slower, and it tells less, but she knows nothing of it.
		Add(TEXT("scan.quiet"), Sci, TEXT("Scan her quietly"), [](const FAsk& K) { return K.Of ? FString::Printf(TEXT("Scan %s quietly"), *K.The()) : FString(TEXT("Scan her quietly")); },
			[](const FAsk& K)
			{
				if (!K.Of) { return FString(TEXT("Scan whom, Captain?")); }
				// (Of what nobody has made out yet, nobody can say whether it would notice.)
				const UReadingsComponent::FHeld* Found = UReadingsComponent::FindIn(&K.Us, K.Of);
				if (Found ? Found->State >= SlonkReadings::EState::MadeOut && Found->T.Kind != SlonkReadings::EKind::SpyProbe : !K.Of->IsA<AProceduralStarship>()) { return FString(K.Of->IsA<ABorgCube>() ? TEXT("They know where we are, Captain. An ordinary scan will do.") : K.Of->IsA<ASpaceStation>() ? TEXT("They won't mind a scan, Captain. An ordinary one will do.") : TEXT("There's nobody there to notice, Captain. An ordinary scan will do.")); }
				if (K.Us.Scanner && K.Us.Scanner->IsQuiet() && K.Us.Scanner->GetTarget() == K.Of) { return FString(TEXT("We're at it now, Captain.")); }
				if (const FString No = Why(K.Us, FOrder(TEXT("scan.this"), K.Of)); !No.IsEmpty()) { return No; }
				return !Found && UContactWatchComponent::RangeCm(&K.Us, K.Of) < UScienceScannerComponent::QuietCm ? FString::Printf(TEXT("She'd notice from so near, Captain. Not within %s of her."), *SlonkWatch::SayRange(UScienceScannerComponent::QuietCm)) : FString();
			},
			[](const FAsk& K, FString& Reply)
			{
				FString No; const bool bOn = K.Us.Scanner->BeginScan(K.Of, RecordName(K), No, true);
				Reply = !bOn ? Capital(No) + TEXT(".") : !K.Us.Scanner->Faces(K.Of) ? NotAhead(K) : FString(TEXT("Passive sensors only. It'll take a while, Captain.")); return bOn;
			});
		// What our phasers are set by, if they are to get through her shields: a scan like any other, by what it is for.
		auto IsOnHer = [](const FAsk& K) { return K.Us.Scanner && K.Us.Scanner->IsBusy() && !K.Us.Scanner->IsQuiet() && K.Us.Scanner->GetTarget() == K.Of; };
		Add(TEXT("scan.match"), Sci, TEXT("Match phasers to her shields"), [](const FAsk& K) { return K.Of ? FString::Printf(TEXT("Match phasers to %s's shields"), *K.The()) : FString(TEXT("Match phasers to her shields")); },
			[IsOnHer](const FAsk& K)
			{
				if (!K.Of) { return FString(TEXT("Whose shields, Captain?")); } const AProceduralStarship* Her = Cast<AProceduralStarship>(K.Of);
				if (!Her || Her->MaxShields <= 0.f || Her->Aboard == 0) { return FString(K.Of->IsA<ABorgCube>() ? TEXT("It never holds still, Captain. They change it as we find it.") : TEXT("There's nothing there to match them to, Captain.")); }
				if (K.Us.Scanner && K.Us.Scanner->IsMatchedTo(Her)) { return FString(TEXT("Our phasers are matched to them now, Captain.")); }
				return IsOnHer(K) && !K.Us.Scanner->IsForShields() ? FString() : Why(K.Us, FOrder(TEXT("scan.this"), K.Of));
			},
			[IsOnHer](const FAsk& K, FString& Reply)
			{
				// (It is being found out already, with the rest.)
				if (IsOnHer(K)) { K.Us.Scanner->TellOfShields(); Reply = TEXT("We'll have it when the scan is done, Captain."); return true; }
				const bool bMinds = Minds(K.Of); FString No; const bool bOn = K.Us.Scanner->BeginScan(K.Of, RecordName(K), No); if (bOn) { K.Us.Scanner->TellOfShields(); }
				Reply = !bOn ? Capital(No) + TEXT(".") : !K.Us.Scanner->Faces(K.Of) ? NotAhead(K, bMinds) : FString(bMinds ? TEXT("Scanning for the frequency. They'll know it, Captain, and they may not like it.") : TEXT("Scanning for the frequency of her shields.")); return bOn;
			});
		Add(TEXT("scan.stop"), Sci, TEXT("Stop the scan"), T(TEXT("Stop the scan")), [](const FAsk& K) { return K.Us.Scanner && K.Us.Scanner->IsBusy() ? FString() : FString(TEXT("There's no scan running, Captain.")); }, [](const FAsk& K, FString&) { K.Us.Scanner->Cancel(); return true; });
		Add(TEXT("scan.sweep"), Sci, TEXT("Sweep"), T(TEXT("Sweep with the sensors")), [](const FAsk& K) { return !K.Us.Scanner ? FString(TEXT("We've nothing to sweep with.")) : K.Us.Scanner->SweepSecondsLeft() > 0.f ? FString::Printf(TEXT("The array is still recovering, Captain. %d seconds."), FMath::CeilToInt(K.Us.Scanner->SweepSecondsLeft())) : K.AtWarp() ? FString(TEXT("No sweep at warp, Captain.")) : FString(); },
			[](const FAsk& K, FString&) { K.Us.SensorSweep(); return true; });
		Add(TEXT("probe.send"), Sci, TEXT("Send a probe"), [](const FAsk& K) { return K.Of ? FString::Printf(TEXT("Send a probe to %s"), *K.The()) : FString(TEXT("Send a probe")); }, [](const FAsk& K)
			{
				const USnareComponent* S = USnareComponent::Of(&K.Us); if (!S) { return FString(TEXT("We carry no probes.")); } if (S->HasProbeOut()) { return FString(TEXT("There's one out already, Captain.")); }
				if (S->ProbeIn() > 0.f) { return FString::Printf(TEXT("The next one's being fuelled, Captain. %d seconds."), FMath::CeilToInt(S->ProbeIn())); } if (K.AtWarp()) { return FString(TEXT("Not at warp, Captain.")); }
				if (!S->ProbeText(K.Of).IsEmpty()) { return FString(); } if (!K.Of) { return FString(TEXT("There's nowhere to send it, Captain.")); }
				return FString(K.Of->IsA<APlanetBody>() || K.Of->IsA<AProceduralStarship>() || UReadingsComponent::FindIn(&K.Us, K.Of) ? TEXT("That's further than a probe of ours will go, Captain.") : TEXT("A probe would tell us nothing of that, Captain."));
			},
			[](const FAsk& K, FString&) { return USnareComponent::Of(&K.Us)->SendProbe(K.Of); });
		// What is on no chart: to look for it, and what is done with what is found.
		using EWork = UReadingsComponent::EWork;
		auto Found = [](const FAsk& K) { return UReadingsComponent::Of(&K.Us); };
		auto With = [Found](const FAsk& K, EWork What) { const UReadingsComponent* R = Found(K); return K.Of || !R || What == EWork::Search || What == EWork::Leave ? K.Of : R->Likeliest(What); };
		auto OfFound = [&](const TCHAR* Id, EStation To, const TCHAR* Word, const TCHAR* Whole, EWork What, const TCHAR* Answer)
		{
			Add(Id, To, Word, [With, Whole, What](const FAsk& K) { return FString(Whole).Replace(TEXT("%s"), *Named(K.Us, With(K, What))); }, [Found, With, What](const FAsk& K) { const UReadingsComponent* R = Found(K); return R ? R->Why(What, With(K, What)) : FString(TEXT("We've nothing to look for it with, Captain.")); },
				[Found, With, What, Answer](const FAsk& K, FString& Reply) { Reply = Answer; return Found(K)->Begin(What, With(K, What)); });
		};
		OfFound(TEXT("scan.search"), Sci, TEXT("Search the system"), TEXT("Search the system"), EWork::Search, TEXT("Searching, Captain. I'll tell you what there is that isn't on the chart."));
		OfFound(TEXT("reading.take"), Eng, TEXT("Beam it aboard"), TEXT("Beam %s aboard"), EWork::Take, TEXT("Energizing."));
		OfFound(TEXT("reading.read"), Sci, TEXT("Read its memory"), TEXT("Read the memory of %s"), EWork::Read, TEXT("Reading it now, Captain."));
		OfFound(TEXT("reading.tell"), Ops, TEXT("Tell her people"), TEXT("Tell her people of %s"), EWork::Tell, TEXT(""));
		OfFound(TEXT("reading.name"), Sci, TEXT("Name it after whoever found it"), TEXT("Name %s after whoever found it"), EWork::Name, TEXT(""));
		OfFound(TEXT("reading.leave"), Sci, TEXT("Let it be"), TEXT("Let %s be"), EWork::Leave, TEXT(""));
		Add(TEXT("tractor.on"), Ops, TEXT("Tractor beam"), [](const FAsk& K) { return FString::Printf(TEXT("Tractor beam on %s"), *K.The()); },
			[](const FAsk& K)
			{
				if (!K.Us.TractorBeam) { return FString(TEXT("We've no tractor beam.")); }
				if (UReadingsComponent::IsUnknown(&K.Us, K.Of)) { return FString(TEXT("There isn't enough of it to take hold of, Captain. It wants a scan first.")); }
				if (!K.Of || K.Of->IsA<ASpaceStation>() || !K.Us.TractorBeam->CanHold(K.Of)) { return FString(TEXT("The beam won't hold that, Captain.")); }
				return FVector::Dist(K.Of->GetActorLocation(), K.Us.GetActorLocation()) > K.Us.TractorBeam->MaxRangeCm ? FString::Printf(TEXT("Out of reach of the beam, Captain. It holds to %s."), *SlonkWatch::SayRange(K.Us.TractorBeam->MaxRangeCm)) : FString();
			},
			[](const FAsk& K, FString& Reply) { const bool bOn = K.Us.TractorBeam->Engage(K.Of); Reply = bOn ? TEXT("Tractor beam engaged.") : TEXT("The beam won't hold it, Captain."); return bOn; });
		Add(TEXT("tractor.off"), Ops, TEXT("Release the tractor beam"), T(TEXT("Release the tractor beam")), [](const FAsk& K) { return K.Us.TractorBeam && K.Us.TractorBeam->IsBeamActive() ? FString() : FString(TEXT("The beam's on nothing, Captain.")); }, [](const FAsk& K, FString& Reply) { K.Us.TractorBeam->Release(); Reply = TEXT("Released."); return true; });

		// ---- Courses and orbits.
		// (With a warp factor to it, that is how fast.)
		auto Fast = [](const FAsk& K) { if (K.Order.A >= 1.0 && K.Us.WarpDrive) { K.Us.WarpDrive->SetWarpFactor((float)K.Order.A); } };
		auto Off = [Fast](const FAsk& K)
		{
			Fast(K); K.Us.BelayComeAbout(); K.Us.SetOrbitHold(false); if (K.Us.DockPilot) { K.Us.DockPilot->DropCourse(); } if (K.Us.AutopilotState == 0) { K.Us.ToggleAutopilot(); }
			if (K.Order.A >= 1.0 && K.Us.AutopilotState == 1 && K.Us.WarpDrive) { K.Us.SetAutopilotCruise(K.Us.WarpDrive->WarpFactor); }
			// (From a dock she is to be got out of it first, and then goes.)
			if (K.Us.DockPilot && K.Us.DockPilot->HasCourse()) { if (K.Order.A >= 1.0) { K.Us.DockPilot->CourseAt((float)K.Order.A); } return true; }
			return K.Us.AutopilotState != 0;
		};
		auto Making = [](const FAsk& K, const FString& Name) { return InHarbour(K) && !K.Us.IsShuttle() && K.Us.DockPilot ? K.Us.DockPilot->SayCourse(Name) : FString::Printf(TEXT("Aye, making for %s."), *Name); };
		auto At = [](const FAsk& K) { return K.Order.A >= 1.0 ? FString::Printf(TEXT(", warp %.3g"), K.Order.A) : FString(); };
		Add(TEXT("course.lay"), Helm, TEXT("Lay in a course"), [At](const FAsk& K) { return FString::Printf(TEXT("Lay in a course for %s%s"), *K.The(), *At(K)); },
			[](const FAsk& K) { const FString No = WhyNoCourse(K); return !No.IsEmpty() ? No : K.Hud->NavTarget == K.Of && K.Order.A < 1.0 ? FString(TEXT("It's laid in, Captain.")) : FString(); },
			[Fast](const FAsk& K, FString& Reply) { Fast(K); const bool bIn = K.Hud->SetNavTargetActor(K.Of); Reply = bIn ? FString::Printf(TEXT("Course laid in for %s."), *K.The()) : FString(TEXT("It isn't on the charts, Captain.")); return bIn; });
		Add(TEXT("course.go"), Helm, TEXT("Take us there"), [At](const FAsk& K) { return FString::Printf(TEXT("Take us to %s%s"), *K.The(), *At(K)); },
			[](const FAsk& K) { const FString No = WhyNoWay(K); return !No.IsEmpty() ? No : InHarbour(K) && K.Us.Movement->Harbour == K.Of ? FString(TEXT("We're there, Captain.")) : WhyNoCourse(K); },
			[Off,Making](const FAsk& K, FString& Reply)
			{
				if (!K.Hud->SetNavTargetActor(K.Of)) { Reply = TEXT("It isn't on the charts, Captain."); return false; }
				if (K.Us.AutopilotState != 0) { K.Us.SetAutopilot(0, 0.0, 0.f); }
				Reply = Making(K, K.The()); return Off(K);
			});
		// (Of something: of the course that was given in the same breath, and no other.)
		Add(TEXT("course.engage"), Helm, TEXT("Engage"), [](const FAsk& K) { return K.Order.A >= 1.0 ? FString::Printf(TEXT("Engage, warp %.3g"), K.Order.A) : FString(TEXT("Engage")); },
			[](const FAsk& K) { const FString No = WhyNoWay(K); return !No.IsEmpty() ? No : !K.Hud || !K.Hud->NavTarget.IsValid() || (K.Of && K.Hud->NavTarget != K.Of) ? FString(TEXT("No course is laid in, Captain.")) : InHarbour(K) && K.Us.Movement->Harbour == K.Hud->NavTarget ? FString(TEXT("We're there, Captain.")) : K.Us.IsOnLeg() && K.Order.A < 1.0 ? FString(TEXT("We're under way, Captain.")) : FString(); },
			[Off,Making](const FAsk& K, FString& Reply) { Reply = Making(K, Named(K.Us, K.Hud->NavTarget.Get())); return Off(K); });
		Add(TEXT("course.clear"), Helm, TEXT("Clear the course"), T(TEXT("Clear the course")), [](const FAsk& K) { return K.Hud && K.Hud->NavTarget.IsValid() ? FString() : FString(TEXT("No course is laid in, Captain.")); },
			[](const FAsk& K, FString& Reply) { if (K.Us.AutopilotState != 0) { K.Us.SetAutopilot(0, 0.0, 0.f); } K.Hud->ClearNavTarget(); Reply = TEXT("Course cleared."); return true; });
		Add(TEXT("orbit.hold"), Helm, TEXT("Hold orbit"), [](const FAsk& K) { return !K.Of ? FString(TEXT("Hold orbit")) : IsVessel(K.Of) || UReadingsComponent::FindIn(&K.Us, K.Of) ? FString::Printf(TEXT("Keep station on %s"), *K.The()) : FString::Printf(TEXT("Hold orbit round %s"), *K.The()); },
			[](const FAsk& K)
			{
				const FString No = WhyNoHelm(K); if (!No.IsEmpty()) { return No; }
				if (K.AtWarp()) { return FString(TEXT("Not at warp, Captain.")); }
				if (InHarbour(K)) { return FString(TEXT("Not in harbour, Captain.")); }
				if (K.Us.Movement->bOrbitHold && (!K.Of || K.Us.Movement->OrbitBody == K.Of)) { return FString(TEXT("We're holding, Captain.")); }
				if (!K.Of) { return Round(K) ? FString() : FString(TEXT("There's nothing near enough to go round, Captain.")); }
				return !NearEnough(K.Us, K.Of) ? FString(TEXT("We're too far off, Captain. Shall I lay in a course?")) : WhyNoCourse(K);
			},
			[](const FAsk& K, FString& Reply)
			{
				if (K.Us.AutopilotState != 0) { K.Us.SetAutopilot(0, 0.0, 0.f); }
				K.Us.BelayComeAbout();
				// (The hold is on what the course is laid for, and that is the captain's: put back when it is on something else.)
				const TWeakObjectPtr<AActor> Was = K.Hud ? K.Hud->NavTarget : nullptr;
				AActor* const On = Round(K); if (On && K.Hud) { K.Hud->SetNavTargetActor(On); }
				K.Us.SetOrbitHold(false); K.Us.SetOrbitHold(true);
				if (K.Hud) { K.Hud->NavTarget = Was; }
				const bool bOn = K.Us.Movement->bOrbitHold; Reply = !bOn ? FString(TEXT("Not from here, Captain. We're too far off.")) : IsVessel(K.Of) || UReadingsComponent::FindIn(&K.Us, K.Of) ? FString::Printf(TEXT("Aye, keeping station on %s."), *K.The()) : FString(TEXT("Standard orbit, aye.")); return bOn;
			});
		Add(TEXT("orbit.leave"), Helm, TEXT("Break orbit"), T(TEXT("Break orbit")), [](const FAsk& K) { return K.Us.Movement && K.Us.Movement->bOrbitHold ? FString() : FString(TEXT("We're in no orbit, Captain.")); }, [](const FAsk& K, FString& Reply) { K.Us.SetOrbitHold(false); Reply = TEXT("Breaking orbit, aye."); return true; });

		// ---- The helm: where her head is.
		auto Turn = [](const FAsk& K, const FVector& To, const FString& Goal, AActor* On = nullptr) { K.Us.SteerTo(To, Goal, On); return K.Us.IsComingAbout(); };
		// (Following the ground she turns on the level; told to put her nose up or down, she follows it no more.)
		auto Low = [](const FAsk& K, const FVector& To, bool bClimbs) { if (!K.Us.KeepsHeight()) { return To; } if (bClimbs) { K.Us.LeaveHeight(); return To; } return K.Us.OverGround(To); };
		Add(TEXT("helm.to"), Helm, TEXT("Come to"), [](const FAsk& K) { return TEXT("Come to ") + SayHeading(FRotator(K.Order.B > 180.0 ? K.Order.B - 360.0 : K.Order.B, K.Order.A, 0.0).Vector()); },
			[](const FAsk& K) { const FString No = WhyNoHelm(K); return !No.IsEmpty() ? No : K.Order.A < 0.0 || K.Order.A > 360.0 || (K.Order.B > 90.0 && K.Order.B < 270.0) || K.Order.B > 360.0 ? FString(TEXT("There's no such heading, Captain.")) : FString(); },
			[Turn,Low](const FAsk& K, FString& Reply)
			{
				const FVector To = Low(K, FRotator(K.Order.B > 180.0 ? K.Order.B - 360.0 : K.Order.B, K.Order.A, 0.0).Vector(), !FMath::IsNearlyZero(K.Order.B)), Local = K.Us.GetActorTransform().InverseTransformVectorNoScale(To);
				K.Us.LastTurn = FVector2D(0.0, Local.Y < 0.0 ? -10.0 : 10.0); Reply = FString::Printf(TEXT("Aye, coming to %s."), *SayHeading(To)); return Turn(K, To, SayHeading(To));
			});
		Add(TEXT("helm.turn"), Helm, TEXT("Come round"), [](const FAsk& K) { return Capital(SayTurn(K.Order.A, K.Order.B)); }, WhyNoHelm,
			[Turn,Low](const FAsk& K, FString& Reply)
			{
				const FVector To = Low(K, K.Us.HeadingOff(K.Us.GetActorForwardVector(), FVector2D(K.Order.A, K.Order.B)), !FMath::IsNearlyZero(K.Order.A)); K.Us.LastTurn = FVector2D(K.Order.A, K.Order.B);
				Reply = FString::Printf(TEXT("%s, aye."), *Capital(SayTurn(K.Order.A, K.Order.B))); return Turn(K, To, SayHeading(To));
			});
		// (More of the last, from where she is being brought to: a quarter of it, or five degrees.)
		auto More = [Turn,Low](const FAsk& K, double Sign, FString& Reply)
		{
			const FVector2D Was = K.Us.LastTurn; const double Size = Was.Size(), By = FMath::Clamp(Size * 0.25, 5.0, 20.0) * Sign;
			const FVector2D Of = Was / Size * By; const FVector To = Low(K, K.Us.HeadingOff(K.Us.HeadingFor(), Of), !FMath::IsNearlyZero(Of.X, 0.1));
			Reply = FString::Printf(TEXT("%s, aye."), *Capital(SayTurn(Of.X, Of.Y))); return Turn(K, To, SayHeading(To));
		};
		const FSay Turned = [](const FAsk& K) { const FString No = WhyNoHelm(K); return !No.IsEmpty() ? No : K.Us.LastTurn.IsNearlyZero() ? FString(TEXT("More of what, Captain?")) : FString(); };
		Add(TEXT("helm.more"), Helm, TEXT("A little more"), T(TEXT("A little more")), Turned, [More](const FAsk& K, FString& Reply) { return More(K, 1.0, Reply); });
		Add(TEXT("helm.less"), Helm, TEXT("A little less"), T(TEXT("A little less")), Turned, [More](const FAsk& K, FString& Reply) { return More(K, -1.0, Reply); });
		Add(TEXT("helm.about"), Helm, TEXT("Bring her about"), T(TEXT("Bring her about")), WhyNoHelm, [Turn](const FAsk& K, FString& Reply) { const FVector To = -K.Us.GetActorForwardVector(); K.Us.LastTurn = FVector2D(0.0, 10.0); Reply = TEXT("Coming about, aye."); return Turn(K, To, SayHeading(To)); });
		Add(TEXT("helm.nose"), Helm, TEXT("Put our nose on it"), [](const FAsk& K) { return FString::Printf(TEXT("Put our nose on %s"), *K.The()); },
			[](const FAsk& K) { const FString No = WhyNoHelm(K); return !No.IsEmpty() ? No : !K.Of || !SlonkCloak::CanTrack(K.Of) ? FString(TEXT("On what, Captain?")) : K.Us.GetNoseOn() == K.Of && (K.Us.GetPlace().Kind == AStarshipPawn::EHelmPlace::None || K.Us.GetPlace().Kind == AStarshipPawn::EHelmPlace::Behind) ? FString(TEXT("We're on it, Captain.")) : FString(); },
			[Turn](const FAsk& K, FString& Reply) { Reply = FString::Printf(TEXT("Aye, nose on %s."), *K.The()); return Turn(K, K.Of->GetActorLocation() - K.Us.GetActorLocation(), K.The(), K.Of); });
		Add(TEXT("helm.dir"), Helm, TEXT("Turn there"), T(TEXT("Turn there")), [](const FAsk& K) { const FString No = WhyNoHelm(K); return !No.IsEmpty() ? No : K.Order.Dir.IsNearlyZero() ? FString(TEXT("Where, Captain?")) : FString(); }, [Turn,Low](const FAsk& K, FString& Reply)
			{
				// (Pointed at in the sky, well up from the horizon, she climbs for it.)
				const FVector To = Low(K, K.Order.Dir, FVector::DotProduct(K.Order.Dir.GetSafeNormal(), K.Us.OverGround(K.Order.Dir)) < 0.97 && !K.Us.IsUnder(K.Order.Dir));
				Reply = FString::Printf(TEXT("Aye, coming to %s."), *SayHeading(To)); return Turn(K, To, FString());
			});
		Add(TEXT("helm.steady"), Helm, TEXT("Steady as she goes"), T(TEXT("Steady as she goes")), WhyNoHelm,
			[](const FAsk& K, FString& Reply)
			{
				// (Making for somewhere, to hold the course is to go on as we are.)
				K.Us.Evade(false);
				if (K.Us.IsOnLeg()) { Reply = K.Hud && K.Hud->NavTarget.IsValid() ? FString::Printf(TEXT("Aye, holding our course for %s."), *Named(K.Us, K.Hud->NavTarget.Get())) : FString(TEXT("Aye, holding our course.")); return true; }
				K.Us.BelayComeAbout(); Reply = FString::Printf(TEXT("Steady on %s."), *SayHeading(K.Us.GetActorForwardVector())); return true;
			});
		// ("Stop following her" and "cancel the autopilot" are for that alone: warp that was ordered besides goes on charging.)
		auto Charges = [](const FAsk& K) { return K.Us.WarpDrive && K.Us.WarpDrive->GetState() == EWarpState::Charging && (K.Order.B != 1.0 || K.Us.AutopilotState != 0); };
		auto Busy = [Charges](const FAsk& K) { return K.Us.IsComingAbout() || K.Us.IsEvading() || K.Us.IsBreakingOff() || K.Us.KeepsHeight() || K.Us.AutopilotState != 0 || Charges(K) || (K.Us.DockPilot && (K.Us.DockPilot->IsBusy() || K.Us.DockPilot->IsAsked())); };
		// ("Belay that" is said of what was ordered last: with a scan going on, and nothing ordered since, or nothing else to belay, it is for
		// Science. 1 is for what was said of the autopilot and no more, 2 for whoever has clicked on it in a list of what the helm is doing.)
		auto Scans = [](const FAsk& K) { return K.Order.B == 0.0 && K.Us.Scanner && K.Us.Scanner->IsBusy(); };
		auto Last = [](const FAsk& K) { return K.Us.LastOrder == AStarshipPawn::ELasting::Scan; };
		auto Rounds = [](const FAsk& K) { return K.Order.B == 0.0 && K.Us.LastOrder == AStarshipPawn::ELasting::Orbit && K.Us.Movement && K.Us.Movement->bOrbitHold; };
		Add(TEXT("helm.belay"), Helm, TEXT("Belay that"), [](const FAsk& K) { return FString(K.Order.B != 1.0 ? TEXT("Belay that") : K.Us.AutopilotState != 0 ? TEXT("Cancel the autopilot") : TEXT("Stop following")); }, [Busy, Scans, Rounds](const FAsk& K) { return Busy(K) || Scans(K) || Rounds(K) ? FString() : FString(TEXT("Belay what, Captain?")); },
			[Charges, Busy, Scans, Last, Rounds](const FAsk& K, FString& Reply) { if (Rounds(K)) { K.Us.SetOrbitHold(false); Reply = TEXT("Belayed. Breaking orbit."); return true; } if (Scans(K) && (Last(K) || !Busy(K))) { K.Us.Scanner->Cancel(); if (K.Us.Systems) { K.Us.Systems->Report(EStation::Science, TEXT("The scan is stopped, Captain.")); } return true; } const bool bDock = K.Us.DockHasHelm(); if (K.Us.DockPilot) { K.Us.DockPilot->Belay(); } if (bDock) { K.Us.Movement->SetThrottle(0.0); } K.Us.Evade(false); K.Us.BelayBreak(); if (Charges(K)) { K.Us.WarpDrive->DisengageWarp(); } K.Us.BelayComeAbout(); K.Us.LeaveHeight(); if (K.Us.AutopilotState != 0) { K.Us.SetAutopilot(0, 0.0, 0.f); } Reply = bDock ? TEXT("Belayed. All stop.") : TEXT("Belayed. Steady as she goes."); return true; });

		// ---- A place that she keeps by another ship, and a height over the ground (HelmPlaces.cpp).
		using EPlace = AStarshipPawn::EHelmPlace; using FPlace = AStarshipPawn::FHelmPlace;
		auto Metres = [](double M) { return AStarshipPawn::SayRange(M * 100.0); };
		auto AtM = [Metres](double M) { return M > 0.0 ? TEXT(" at ") + Metres(M) : FString(); };
		auto Keeps = [](const FAsk& K, EPlace Kind) { return K.Of && K.Us.GetNoseOn() == K.Of && K.Us.GetPlace().Kind == Kind; };
		auto Same = [](const FAsk& K, double M) { return M <= 0.0 || FMath::IsNearlyEqual(K.Us.GetPlace().RangeCm - AStarshipPawn::PlaceBaseCm(K.Of), M * 100.0, 1.0); };
		// (Ordered again on the way there it is no more true than it was.)
		auto Already = [](const FAsk& K, const TCHAR* There) { return FString(K.Us.GetPlace().bThere ? There : TEXT("We're on our way, Captain.")); };
		auto TooFar = [](double M) { return M * 100.0 > AStarshipPawn::MostPlaceCm; }; static const TCHAR* const SoFar = TEXT("That's too far off to keep a place by anybody, Captain.");
		// (For more or less distance it is the place that we have by her; and if we have none, behind her.)
		auto Kept = [](const FAsk& K) { return K.Of && K.Us.GetNoseOn() == K.Of && K.Us.GetPlace().Kind != EPlace::None ? K.Us.GetPlace().Kind : EPlace::Behind; };
		// (Nearer than we may come, it is as near as we may.)
		auto Take = [](const FAsk& K, const FPlace& Its, const FString& What, FString& Reply)
		{
			const double Base = AStarshipPawn::PlaceBaseCm(K.Of); const bool bNear = Its.RangeCm > 0.0 && Its.RangeCm + Base < K.Us.PlaceClearCm(K.Of) - 100.0, bStill = FMath::IsNearlyZero(K.Us.OwnSpeed(), 0.01);
			K.Us.KeepPlace(K.Of, Its); const FPlace& Now = K.Us.GetPlace(); if (Now.Kind == EPlace::None) { return false; }
			// (With no way on us it takes some to go round her, or to go to where we are to be: that is said.)
			const bool bGets = bStill && Now.Kind == EPlace::Side && Now.Asked > 0.01 && !Now.bGoes, bLies = Now.Kind == EPlace::Side && !Now.bNamed && !Now.bGoes && FMath::IsNearlyZero(Now.Asked, 0.01);
			Reply = FString::Printf(TEXT("%s %s, %s off."), bNear ? TEXT("No nearer than this, Captain:") : bGets ? TEXT("Aye, getting under way,") : TEXT("Aye,"), *What, *AStarshipPawn::SayRange((bLies ? FVector::Dist(K.Of->GetActorLocation(), K.Us.GetActorLocation()) : Now.RangeCm) - Base)); return true;
		};
		Add(TEXT("helm.follow"), Helm, TEXT("Follow her"), [AtM](const FAsk& K) { return FString::Printf(TEXT("Follow %s%s"), *K.The(), *AtM(K.Order.A)); },
			[Keeps,Same,Already,TooFar](const FAsk& K) { const FString No = K.Us.WhyNoPlace(K.Of, EPlace::Behind); return !No.IsEmpty() ? No : TooFar(K.Order.A) ? FString(SoFar) : Keeps(K, EPlace::Behind) && Same(K, K.Order.A) ? Already(K, TEXT("We're on her, Captain.")) : FString(); },
			[Take](const FAsk& K, FString& Reply) { FPlace P; P.Kind = EPlace::Behind; P.RangeCm = K.Order.A * 100.0; return Take(K, P, TEXT("following ") + K.The(), Reply); });
		Add(TEXT("helm.keep"), Helm, TEXT("Keep her there"), [AtM](const FAsk& K) { return FString::Printf(TEXT("Keep %s %s%s"), *K.The(), *AStarshipPawn::SayPlace(K.Order.A), *AtM(K.Order.B)); },
			[Keeps,Same,Already,TooFar](const FAsk& K) { const FString No = K.Us.WhyNoPlace(K.Of, EPlace::Side); return !No.IsEmpty() ? No : TooFar(K.Order.B) ? FString(SoFar) : Keeps(K, EPlace::Side) && !K.Us.GetPlace().bStrong && FMath::IsNearlyEqual(K.Us.GetPlace().Bearing, K.Order.A, 0.1) && Same(K, K.Order.B) ? Already(K, TEXT("That's where she is, Captain.")) : FString(); },
			[Take](const FAsk& K, FString& Reply) { FPlace P; P.Kind = EPlace::Side; P.Bearing = K.Order.A; P.RangeCm = K.Order.B * 100.0; return Take(K, P, FString::Printf(TEXT("keeping %s %s"), *K.The(), *AStarshipPawn::SayPlace(K.Order.A)), Reply); });
		// (On whichever side of us she is; and with no way on us there is no going round anything.)
		Add(TEXT("helm.circle"), Helm, TEXT("Circle her"), [AtM](const FAsk& K) { return FString::Printf(TEXT("Circle %s%s"), *K.The(), *AtM(K.Order.A)); },
			[Keeps,Same,Already,TooFar](const FAsk& K) { const FString No = K.Us.WhyNoPlace(K.Of, EPlace::Side); return !No.IsEmpty() ? No : TooFar(K.Order.A) ? FString(SoFar) : Keeps(K, EPlace::Side) && FMath::IsNearlyEqual(FMath::Abs(K.Us.GetPlace().Bearing), 90.0) && Same(K, K.Order.A) && K.Us.GetPlace().Asked != 0.0 ? Already(K, K.Us.GetPlace().bRuns ? TEXT("We're running with her, Captain.") : TEXT("We're going round her, Captain.")) : FString(); },
			[Take](const FAsk& K, FString& Reply)
			{
				FPlace P; if (FMath::IsNearlyZero(K.Us.OwnSpeed(), 0.01)) { P.Asked = 0.25; } P.Kind = EPlace::Side; P.Bearing = FVector::DotProduct(K.Of->GetActorLocation() - K.Us.GetActorLocation(), K.Us.GetActorRightVector()) < 0.0 ? -90.0 : 90.0; P.RangeCm = K.Order.A * 100.0;
				// (One that is under way is not gone round, but run with.)
				const bool bDone = Take(K, P, TEXT("circling ") + K.The(), Reply); if (bDone && K.Us.GetPlace().bGoes) { Reply = Reply.Replace(*(TEXT("circling ") + K.The()), *FString::Printf(TEXT("keeping %s %s"), *K.The(), *AStarshipPawn::SayPlace(P.Bearing))); } return bDone;
			});
		Add(TEXT("helm.match"), Helm, TEXT("Match her course and speed"), [](const FAsk& K) { return K.Order.A > 0.0 ? FString::Printf(TEXT("Come alongside %s"), *K.The()) : FString::Printf(TEXT("Match course and speed with %s"), *K.The()); },
			[Keeps,Already](const FAsk& K) { const FString No = K.Us.WhyNoPlace(K.Of, EPlace::With); return !No.IsEmpty() ? No : Keeps(K, EPlace::With) && K.Us.GetPlace().bHers == (K.Order.A > 0.0) ? Already(K, TEXT("We're with her, Captain.")) : FString(); },
			[](const FAsk& K, FString& Reply)
			{
				FPlace P; P.Kind = EPlace::With; P.bHers = K.Order.A > 0.0; K.Us.KeepPlace(K.Of, P); Reply = P.bHers ? FString::Printf(TEXT("Aye, coming alongside %s."), *K.The()) : FString::Printf(TEXT("Aye, matching course and speed with %s."), *K.The());
				return K.Us.GetPlace().Kind != EPlace::None;
			});
		// (Of the place that we keep by her; and if we keep none, behind her.)
		// (What was on no chart lies still, and is not followed: we go as near to it as is said, and stop. To a rock it is from its ground that
		// it is counted. How far off that is from its middle, and how much of it is rock.)
		auto Still = [Kept](const FAsk& K) { return Kept(K) == EPlace::Behind && UReadingsComponent::FindIn(&K.Us, K.Of); };
		auto Reach = [](const FAsk& K, double& Rock)
		{
			const UReadingsComponent::FHeld* H = UReadingsComponent::FindIn(&K.Us, K.Of); Rock = H && H->State >= SlonkReadings::EState::MadeOut && H->T.Kind == SlonkReadings::EKind::Rock ? H->T.RadiusCm : 0.0;
			return Rock + FMath::Max(K.Order.A * 100.0, Rock > 0.0 ? 1.5e5 : K.Us.PlaceClearCm(K.Of));
		};
		Add(TEXT("helm.range"), Helm, TEXT("Keep our distance"), [Metres](const FAsk& K) { return K.Of ? FString::Printf(TEXT("Stay %s from %s"), *Metres(K.Order.A), *K.The()) : FString::Printf(TEXT("Stay %s off"), *Metres(K.Order.A)); },
			[Kept,TooFar,Still,Reach](const FAsk& K)
			{
				const bool bStill = Still(K); const FString No = K.Us.WhyNoPlace(K.Of, bStill ? EPlace::Side : Kept(K)); double Rock = 0.0; const double To = bStill ? Reach(K, Rock) : 0.0;
				if (bStill && No.IsEmpty() && K.Order.A > 0.0)
				{
					// (It is a leg to it, and there is none away from it.)
					const double Now = FVector::Dist(K.Of->GetActorLocation(), K.Us.GetActorLocation()), About = FMath::Min(1.0e5, To * 0.2);
					if (Now < Rock + K.Order.A * 100.0 - About) { return FString(TEXT("We're nearer than that, Captain. Give me somewhere to go and I'll take her off.")); }
					if (Now < To + About) { return FString(TEXT("We're as near as that already, Captain.")); }
				}
				return !No.IsEmpty() ? No : TooFar(K.Order.A) ? FString(SoFar) : K.Order.A <= 0.0 ? FString(TEXT("How far off, Captain?")) : Kept(K) == EPlace::Screen ? FString(TEXT("We're as far off as hides us best, Captain.")) : FString();
			},
			[Take,Kept,Still,Reach](const FAsk& K, FString& Reply)
			{
				if (Still(K))
				{
					double Rock = 0.0; const double To = Reach(K, Rock); if (!K.Hud || !K.Hud->SetNavTargetActor(K.Of)) { Reply = TEXT("It isn't on the charts, Captain."); return false; }
					K.Us.BelayComeAbout(); K.Us.SetOrbitHold(false); K.Us.SetAutopilot(2, To / 1.0e5, 0.5f);
					// (Of a tenth more than was said nothing is said.)
					const bool bNear = To - Rock > K.Order.A * 110.0;
					Reply = FString::Printf(TEXT("%s %s."), bNear ? TEXT("That's closer than I'd take her, Captain. Closing to") : TEXT("Aye, closing to"), *AStarshipPawn::SayRange(bNear ? To - Rock : K.Order.A * 100.0)); return K.Us.AutopilotState == 2 || (K.Us.DockPilot && K.Us.DockPilot->HasCourse());
				}
				FPlace P; if (K.Us.GetNoseOn() == K.Of) { P.Bearing = K.Us.GetPlace().Bearing; P.bHers = K.Us.GetPlace().bHers; } P.Kind = Kept(K);
				P.RangeCm = K.Order.A * 100.0; return Take(K, P, P.Kind == EPlace::Behind ? TEXT("following ") + K.The() : TEXT("keeping our place by ") + K.The(), Reply);
			});
		auto Height = [Metres](const FAsk& K, bool bCanyon, FString& Reply)
		{
			const double Least = K.Us.Movement->GroundClearanceCm * 0.01, Up = K.Us.Movement->AltitudeAGLCm * 0.01; K.Us.KeepHeight(K.Order.A * 100.0, bCanyon); if (!K.Us.KeepsHeight()) { return false; }
			const double To = K.Us.GetHeightCm() * 0.01; const TCHAR* What = bCanyon ? TEXT("following the canyon") : TEXT("following the ground");
			Reply = K.Order.A > 0.0 && K.Order.A < Least - 1.0 ? FString::Printf(TEXT("%s is as low as she'll go, Captain. Taking her there."), *Metres(Least)) : FMath::Abs(To - Up) < FMath::Max(To * 0.03, 10.0) ? FString::Printf(TEXT("Aye, %s at %s."), What, *Metres(To))
				: FString::Printf(TEXT("Aye, %s to %s, and %s."), To < Up ? TEXT("down") : TEXT("up"), *Metres(To), What);
			return true;
		};
		const FSay NoHeight = [](const FAsk& K) { return K.Us.WhyNoHeight(K.Order.A * 100.0); };
		Add(TEXT("helm.height"), Helm, TEXT("Follow the ground"), [AtM](const FAsk& K) { return K.Order.A < 0.0 ? FString(TEXT("Hold this altitude")) : TEXT("Follow the ground") + AtM(K.Order.A); }, NoHeight, [Height](const FAsk& K, FString& Reply) { return Height(K, false, Reply); });
		Add(TEXT("helm.canyon"), Helm, TEXT("Follow the canyon"), [AtM](const FAsk& K) { return TEXT("Follow the canyon") + AtM(K.Order.A); },
			[NoHeight](const FAsk& K) { const FString No = NoHeight(K); return !No.IsEmpty() ? No : K.Us.IsOverCanyon() ? FString() : FString(TEXT("There's no canyon under us, Captain.")); }, [Height](const FAsk& K, FString& Reply) { return Height(K, true, Reply); });

		// ---- In a fight (HelmFight.cpp).
		Add(TEXT("helm.evade"), Helm, TEXT("Evasive manoeuvres"), T(TEXT("Evasive manoeuvres")), [](const FAsk& K) { const FString No = K.Us.WhyNoEvade(); return !No.IsEmpty() ? No : K.Us.IsEvading() ? FString(TEXT("She's dancing as it is, Captain.")) : FString(); },
			[](const FAsk& K, FString& Reply) {
				// (A cube's beam follows us wherever we go.)
				const bool bCube = K.Us.AllAtUs().ContainsByPredicate([](const AActor* A) { return A->IsA<ABorgCube>(); });
				K.Us.Evade(true); Reply = bCube ? TEXT("Evasive, aye. It may throw off their torpedoes, Captain, but not that beam.") : K.Us.Movement->bOrbitHold ? TEXT("Evasive, aye. We'll hold our orbit, near enough.") : TEXT("Evasive, aye."); return K.Us.IsEvading();
			});
		Add(TEXT("helm.settle"), Helm, TEXT("Stop evading"), T(TEXT("Stop evading")), [](const FAsk& K) { return K.Us.IsEvading() ? FString() : FString(TEXT("She's steady now, Captain.")); }, [](const FAsk& K, FString& Reply) { K.Us.Evade(false); Reply = TEXT("Steadying her, aye."); return true; });
		Add(TEXT("helm.screen"), Helm, TEXT("Put it between us"), [](const FAsk& K) { return K.Of ? FString::Printf(TEXT("Put %s between us and them"), *K.The()) : FString(TEXT("Take cover")); },
			[Keeps](const FAsk& K) { const FString No = K.Us.WhyNoPlace(K.Of, EPlace::Screen); return !K.Of ? FString(TEXT("There's nothing near to get behind, Captain.")) : !No.IsEmpty() ? No : Keeps(K, EPlace::Screen) ? FString(K.Us.GetPlace().bThere ? TEXT("It's between us now, Captain.") : TEXT("We're on our way, Captain.")) : FString(); },
			[](const FAsk& K, FString& Reply) { FPlace P; P.Kind = EPlace::Screen; K.Us.KeepPlace(K.Of, P); Reply = FString::Printf(TEXT("Aye, putting %s between us and them.%s"), *K.The(), K.Of->IsA<ASpaceStation>() ? TEXT(" It'll stop some of what they fire, Captain, but they won't lose us behind it.") : TEXT("")); return K.Us.GetPlace().Kind == EPlace::Screen; });
		Add(TEXT("helm.strong"), Helm, TEXT("Our strongest shield to her"), [](const FAsk& K) { return FString::Printf(TEXT("Keep our strongest shield to %s"), *K.The()); },
			[Keeps](const FAsk& K) { const FString No = K.Us.WhyNoPlace(K.Of, EPlace::Side); return !K.Of ? FString(TEXT("To whom, Captain?")) : !No.IsEmpty() ? No : !K.Us.ShieldsOrdered() ? FString(TEXT("Our shields are down, Captain.")) : Keeps(K, EPlace::Side) && K.Us.GetPlace().bStrong ? FString(TEXT("We're at it, Captain.")) : FString(); },
			[](const FAsk& K, FString& Reply) { FPlace P; P.Kind = EPlace::Side; P.bStrong = true; const bool bOrbit = K.Us.Movement->bOrbitHold; K.Us.KeepPlace(K.Of, P); Reply = FString::Printf(TEXT("%she %s shield to %s."), bOrbit ? TEXT("Breaking orbit. T") : TEXT("Aye, t"), SideNames[K.Us.StrongestTo(K.Of)], *K.The()); return K.Us.GetPlace().bStrong; });
		Add(TEXT("helm.away"), Helm, TEXT("Get us out of here"), [](const FAsk& K) { return K.Order.A >= 1.0 ? FString::Printf(TEXT("Get us out of here, warp %.3g"), K.Order.A) : FString(TEXT("Get us out of here")); },
			[](const FAsk& K) { const FString No = K.Us.WhyNoBreak(); return !No.IsEmpty() ? No : K.Us.IsBreakingOff() ? FString(TEXT("As fast as she'll go, Captain.")) : FString(); },
			[](const FAsk& K, FString& Reply) { K.Us.BreakOff((float)K.Order.A); Reply = K.Us.WarpDrive && K.Us.WarpDrive->bEnabled ? FString::Printf(TEXT("Breaking off, aye. Warp %.3g as soon as she's round."), K.Us.WarpDrive->WarpFactor) : FString(TEXT("Breaking off, aye.")); return K.Us.IsBreakingOff(); });

		// ---- And her way.
		// (What ends with it, when it is by her speed that a place was kept.)
		auto Ends = [](const FAsk& K) { const FPlace& P = K.Us.GetPlace(); return P.Kind == EPlace::Behind ? TEXT(" Our nose is on her still, Captain, and how near we come is yours to say.") : P.Kind == EPlace::With || P.bRuns ? TEXT(" We're not keeping our place by her any more.") : TEXT(""); };
		Add(TEXT("helm.impulse"), Helm, TEXT("Ahead"), [](const FAsk& K) { return TEXT("Ahead ") + SayShare(K.Order.A); }, [](const FAsk& K) { const FString No = K.Us.DockPilot && K.Order.A > 0.0 ? K.Us.DockPilot->WhyNotImpulse() : FString(); return !No.IsEmpty() ? No : K.Us.DockPilot && K.Us.DockPilot->IsWithinDoors() && K.Order.A > 0.0 ? FString() : WhyNoHelm(K); },
			[Ends](const FAsk& K, FString& Reply)
			{
				// (Inside a dock's doors it is an order that somebody has to have an opinion of.)
				if (K.Us.DockPilot && K.Us.DockPilot->IsWithinDoors() && K.Order.A > 0.0) { return K.Us.DockPilot->AskImpulse(K.Order.A, Reply); }
				// (Breaking off, with her nose still on its way round, it is how fast we go when it is.)
				if (K.Us.IsTurningAway() && !K.AtWarp() && K.Order.A > 0.0) { K.Us.BreakOnImpulse(FMath::Clamp(K.Order.A, 0.0, 1.0)); Reply = FString::Printf(TEXT("Ahead %s as soon as she's round, aye."), *SayShare(K.Order.A)); return true; }
				const TCHAR* const Then = Ends(K); const bool bRound = K.Us.Movement->bOrbitHold; TakeHer(K);
				if (K.AtWarp()) { K.Us.WarpDrive->DisengageWarp(); }
				K.Us.AskSpeed(FMath::Clamp(K.Order.A, 0.0, 1.0)); Reply = FString::Printf(TEXT("%shead %s, aye.%s"), bRound ? TEXT("Breaking orbit. A") : TEXT("A"), *SayShare(K.Order.A), Then); return true;
			});
		Add(TEXT("helm.liftoff"), Helm, TEXT("Take off"), T(TEXT("Take off")), [](const FAsk& K) { return K.Us.Movement && K.Us.Movement->bLanded ? FString() : FString(TEXT("We're off the ground, Captain.")); }, [](const FAsk& K, FString& Reply) { K.Us.Movement->TakeOff(); Reply = TEXT("Lifting off, aye."); return true; });
		Add(TEXT("helm.stop"), Helm, TEXT("All stop"), T(TEXT("All stop")), [](const FAsk& K) { return K.Us.Movement ? FString() : FString(TEXT("She has no helm to answer.")); }, [](const FAsk& K, FString& Reply) { K.Us.AllStop(); Reply = K.Us.Movement->bOrbitHold ? TEXT("All stop, aye. We're holding where we are.") : TEXT("All stop, aye."); return true; });
		// (A share of it is a share of what she can do astern, which is less than ahead.)
		Add(TEXT("helm.reverse"), Helm, TEXT("Back her off"), [](const FAsk& K) { return K.Order.A > 0.0 ? TEXT("Reverse, ") + SayShare(K.Order.A) : FString(TEXT("Back her off")); }, [](const FAsk& K) { const FString No = WhyNoHelm(K); return !No.IsEmpty() ? No : K.AtWarp() ? FString(TEXT("Not at warp, Captain.")) : FString(); },
			[Ends](const FAsk& K, FString& Reply) { const TCHAR* const Then = Ends(K); TakeHer(K); K.Us.BelayBreak(); K.Us.AskSpeed(-K.Us.Movement->ReverseThrottleLimit * (K.Order.A > 0.0 ? FMath::Min(K.Order.A, 1.0) : 1.0)); Reply = FString(TEXT("Backing her off, aye.")) + Then; return true; });
		auto Speed = [Ends](const FAsk& K, double Sign, FString& Reply)
		{
			if (K.AtWarp()) { K.Us.WarpDrive->AdjustWarpFactor((float)Sign); Reply = FString::Printf(TEXT("Warp %.1f, aye."), K.Us.WarpDrive->WarpFactor); return true; }
			if (K.Us.IsTurningAway()) { const double Share = K.Us.BreakFaster(Sign * 0.1); Reply = FString::Printf(TEXT("Ahead %s as soon as she's round, aye."), *SayShare(Share)); return true; }
			const TCHAR* const Then = Ends(K); K.Us.TakeThrottle(); K.Us.AskSpeed(K.Us.SpeedAsked() + Sign * 0.1); const double Th = K.Us.SpeedAsked(); Reply = FMath::IsNearlyZero(Th, 0.01) ? FString(TEXT("All stop, aye.")) : Th < 0.0 ? FString(TEXT("Astern, aye.")) : FString::Printf(TEXT("Ahead %s, aye."), *SayShare(Th)); Reply += Then; return true;
		};
		// (Held in an orbit she goes at the orbit's pace, whatever the throttle says.)
		// (In a dock the helm goes as fast as is right there; and by hand it is the captain's to say how much.)
		auto Held = [](const FAsk& K, bool bMore) { const FString No = WhyNoHelm(K); return !No.IsEmpty() ? No : K.Us.DockHasHelm() ? FString(TEXT("This is the pace for it in here, Captain.")) : bMore && K.Us.DockPilot && K.Us.DockPilot->IsWithinDoors() ? FString(TEXT("Not inside the doors, Captain. Shall I take us out?")) : K.Us.Movement->bOrbitHold && !K.AtWarp() ? FString(TEXT("We're holding orbit, Captain. Shall I break it?")) : FString(); };
		Add(TEXT("helm.faster"), Helm, TEXT("Faster"), T(TEXT("Faster")), [Held](const FAsk& K) { return Held(K, true); }, [Speed](const FAsk& K, FString& Reply) { return Speed(K, 1.0, Reply); });
		Add(TEXT("helm.slower"), Helm, TEXT("Slower"), T(TEXT("Slower")), [Held](const FAsk& K) { return Held(K, false); }, [Speed](const FAsk& K, FString& Reply) { return Speed(K, -1.0, Reply); });
		const FSay Warps = [](const FAsk& K) { const FString No = WhyNoHelm(K); return !No.IsEmpty() ? No : !K.Us.WarpDrive || !K.Us.WarpDrive->bEnabled ? FString(TEXT("She has no warp drive, Captain.")) : InHarbour(K) ? FString(TEXT("Not in harbour, Captain.")) : K.Us.Movement->GetWormhole() ? FString(TEXT("Not within a wormhole's reach, Captain.")) : FString(); };
		// (On her way out of warp she is not at warp any more, and has to be sent there again.)
		auto ToWarp = [](const FAsk& K) { TakeHer(K); if (!K.AtWarp() || K.Us.WarpDrive->GetState() == EWarpState::Dropping) { K.Us.WarpDrive->EngageWarp(); } return K.AtWarp() && K.Us.WarpDrive->GetState() != EWarpState::Dropping; };
		Add(TEXT("helm.warp"), Helm, TEXT("Warp"), [](const FAsk& K) { return FString::Printf(TEXT("Warp %.3g"), K.Order.A); }, [Warps](const FAsk& K) { const FString No = Warps(K); return !No.IsEmpty() ? No : K.Order.A < 1.0 ? FString(TEXT("That's no warp factor, Captain.")) : FString(); },
			[ToWarp](const FAsk& K, FString& Reply)
			{
				K.Us.WarpDrive->SetWarpFactor((float)K.Order.A); Reply = FString::Printf(TEXT("Warp %.3g, aye."), K.Us.WarpDrive->WarpFactor);
				// (Making for somewhere at warp it is how fast we go there, and not that we go somewhere else.)
				if (K.Us.AutopilotState == 1) { K.Us.SetAutopilotCruise(K.Us.WarpDrive->WarpFactor); return true; }
				if (K.Us.IsTurningAway()) { K.Us.BreakToWarp(); Reply = FString::Printf(TEXT("Warp %.3g as soon as she's round, aye."), K.Us.WarpDrive->WarpFactor); return true; }
				if (K.Us.DockPilot && K.Us.DockPilot->LegMode() == 1) { K.Us.DockPilot->CourseAt((float)K.Order.A); return true; }
				return ToWarp(K);
			});
		Add(TEXT("helm.warpon"), Helm, TEXT("Go to warp"), T(TEXT("Go to warp")), [Warps](const FAsk& K) { const FString No = Warps(K); return !No.IsEmpty() ? No : K.AtWarp() && K.Us.WarpDrive->GetState() != EWarpState::Dropping ? FString(TEXT("We're at warp, Captain.")) : FString(); },
			[ToWarp](const FAsk& K, FString& Reply)
			{
				if (K.Us.IsTurningAway()) { K.Us.BreakToWarp(); Reply = FString::Printf(TEXT("Warp %.3g as soon as she's round, aye."), K.Us.WarpDrive->WarpFactor); return true; }
				Reply = FString::Printf(TEXT("Warp %.3g, aye."), K.Us.WarpDrive->WarpFactor); return K.Us.AutopilotState == 1 || (K.Us.DockPilot && K.Us.DockPilot->LegMode() == 1) || ToWarp(K);
			});   // (on a leg that is to be at warp she is about to)
		Add(TEXT("helm.warpoff"), Helm, TEXT("Drop out of warp"), T(TEXT("Drop out of warp")), [](const FAsk& K) { return K.AtWarp() ? FString() : FString(TEXT("We're on impulse, Captain.")); },
			[](const FAsk& K, FString& Reply) { if (K.Us.AutopilotState != 0) { K.Us.SetAutopilot(0, 0.0, 0.f); } K.Us.WarpDrive->DisengageWarp(); Reply = TEXT("Dropping to impulse, aye."); return true; });

		// ---- A Spacedock: into a berth of it, and out again (DockPilot.h).
		auto DockOf = [](const FAsk& K) -> ASpaceStation* { return K.Us.DockPilot ? K.Us.DockPilot->DockFor(K.Of) : nullptr; };
		auto Pilot = [](const FAsk& K) { return K.Us.DockPilot.Get(); };
		static const TCHAR* const NoPilot = TEXT("She has no helm to answer.");
		Add(TEXT("dock.in"), Helm, TEXT("Take us in and dock"), [](const FAsk& K) { return K.Of ? FString::Printf(TEXT("Dock at %s"), *K.The()) : FString(K.Order.A > 0.0 ? TEXT("Take us into dock") : TEXT("Take us in")); },
			[Pilot](const FAsk& K) { return Pilot(K) ? Pilot(K)->WhyNotIn(K.Of, K.Order.A > 0.0) : FString(NoPilot); },
			[Pilot,DockOf](const FAsk& K, FString& Reply) { ASpaceStation* At = DockOf(K); return At && Pilot(K)->TakeIn(*At, Reply); });
		Add(TEXT("dock.out"), Helm, TEXT("Take us out"), T(TEXT("Take us out")), [Pilot](const FAsk& K) { return !Pilot(K) ? FString(NoPilot) : Pilot(K)->IsAsked() && Pilot(K)->IsInside() ? FString() : Pilot(K)->WhyNotOut(); },
			// (Said to the helm's question, it is an answer.)
			[Pilot](const FAsk& K, FString& Reply) { if (Pilot(K)->IsAsked()) { Pilot(K)->Relent(Reply); return true; } return Pilot(K)->TakeOut(Reply); });
		// (Who it is, A: one more than their number in the roster; nobody named, it is for the helm to say.)
		auto Who = [](const FAsk& K) { return K.Order.A >= 1.0 ? (int32)K.Order.A - 1 : INDEX_NONE; };
		auto Hand = [Who](const FAsk& K) -> const FCrewMember* { const UCrewRosterSubsystem* R = K.Us.Systems ? K.Us.Systems->GetRoster() : nullptr; return R && Who(K) != INDEX_NONE ? R->Find(Who(K)) : nullptr; };
		Add(TEXT("dock.junior"), Helm, TEXT("Let the junior officer take her out"), [Hand](const FAsk& K) { const FCrewMember* M = Hand(K); return M ? UDockPilotComponent::SayJunior(*M) : FString(TEXT("Let the junior officer take her out")); },
			[Pilot,Who](const FAsk& K) { return Pilot(K) ? Pilot(K)->WhyNotJunior(Who(K)) : FString(NoPilot); },
			[Pilot,Who](const FAsk& K, FString& Reply) { return Pilot(K)->TakeOut(Reply, true, Who(K)); });
		Add(TEXT("dock.clear"), Helm, TEXT("Clear all moorings"), T(TEXT("Clear all moorings")), [Pilot](const FAsk& K) { return Pilot(K) ? Pilot(K)->WhyNotClear() : FString(NoPilot); }, [Pilot](const FAsk& K, FString& Reply) { Pilot(K)->ClearMoorings(Reply); return true; });
		// (What the helm has asked about.)
		Add(TEXT("dock.insist"), Helm, TEXT("You heard the order"), T(TEXT("You heard the order")), [Pilot](const FAsk& K) { return Pilot(K) && Pilot(K)->IsAsked() ? FString() : FString(TEXT("Which order, Captain?")); }, [Pilot](const FAsk& K, FString& Reply) { Pilot(K)->Insist(Reply); return true; });
		Add(TEXT("dock.relent"), Helm, TEXT("Thrusters, then"), T(TEXT("Thrusters, then")), [Pilot](const FAsk& K) { return !Pilot(K) ? FString(NoPilot) : Pilot(K)->IsAsked() || Pilot(K)->IsBusy() ? FString() : Pilot(K)->WhyNotOut(); }, [Pilot](const FAsk& K, FString& Reply) { Pilot(K)->Relent(Reply); return true; });

		// ---- The ship herself: engineering says what it does.
		auto Sys = [](const FAsk& K) { return (EShipSystem)FMath::Clamp((int32)K.Order.A, 0, (int32)EShipSystem::Count - 1); };
		auto Source = [](const FAsk& K) { return (EShipSystem)FMath::Clamp((int32)K.Order.B, 0, (int32)EShipSystem::Count - 1); };
		auto CheckSystem = [Crewed](const FAsk& K)
		{
			const FString No = Crewed(K);
			if (!No.IsEmpty()) { return No; }
			auto Valid = [](double N) { return N>=0 && N<int32(EShipSystem::Count) && N==FMath::FloorToDouble(N); };
			return Valid(K.Order.A) && (!K.Order.Is(TEXT("power.route")) || Valid(K.Order.B)) ? FString() : FString(TEXT("Which system, Captain?"));
		};
		Add(TEXT("crew.debrief"),Ops,TEXT("Engineering debrief"),T(TEXT("Open engineering debrief")),
			[](const FAsk& K) -> FString
			{
				if (!Interface(K.Us)) { return TEXT("There's no crew display here."); }
				const auto* R = K.Us.Systems ? K.Us.Systems->GetRoster() : nullptr;
				return R && R->DebriefOfficer() ? FString() : FString(TEXT("No engineer is available to discuss the last decision."));
			},
			[](const FAsk& K,FString&)
			{
				auto* UI=Interface(K.Us);
				auto* Panel=Cast<UCrewPanel>(UI->TopMenu());
				if (!Panel) { UI->CloseAll(); Panel=UI->PushMenu<UCrewPanel>(); }
				return Panel && Panel->OpenDebrief();
			});
		Add(TEXT("crew.listen"),Ops,TEXT("Hear them out"),T(TEXT("Hear them out")),Free,
			[](const FAsk& K,FString&)
			{
				// Even a refusal or a repeated command stays off the public bridge log.
				auto* UI = Interface(K.Us);
				auto* Panel = UI ? Cast<UCrewPanel>(UI->TopMenu()) : nullptr;
				FString Feedback = TEXT("Open a crew reaction first.");
				if (Panel && Panel->DiscussSelected(Feedback)) { return true; }
				K.Us.ScreenMessage(Feedback, FColor::Orange, 4.f);
				return false;
			});
		for (const bool History : {false, true})
		{
			Add(History ? TEXT("crew.history") : TEXT("crew.reactions"),Ops,
				History ? TEXT("Command history") : TEXT("Crew reactions"),
				T(History ? TEXT("Show command history") : TEXT("Show crew reactions")),
				[](const FAsk& K) -> FString { return Interface(K.Us) ? FString() : FString(TEXT("There's no crew display here.")); },
				[History](const FAsk& K,FString&)
				{
					auto* UI=Interface(K.Us);
					auto* Panel=Cast<UCrewPanel>(UI->TopMenu());
					if (!Panel) { UI->CloseAll(); Panel=UI->PushMenu<UCrewPanel>(); }
					if (!Panel) { return false; }
					Panel->ShowPage(History ? UCrewPanel::Relationships : UCrewPanel::Reactions);
					return true;
				});
		}
		Add(TEXT("crew.opinion"),Ops,TEXT("Crew reaction report"),T(TEXT("Crew reaction report")),Crewed,
			[](const FAsk& K,FString&)
			{
				auto* Systems=K.Us.Systems.Get();
				const auto* R=Systems->GetRoster();
				Systems->Report(EStation::Operations,R ? R->DecisionReport() : FString(TEXT("No crew roster aboard.")));
				return true;
			});
		Add(TEXT("power.jumper"),Eng,TEXT("Emergency bypass"),
			[Sys](const FAsk& K) { return TEXT("Emergency bypass to ")+UShipSystemsComponent::SystemName(Sys(K)).ToLower(); },
			[CheckSystem,Sys](const FAsk& K)
			{
				const FString No=CheckSystem(K);
				return No.IsEmpty() ? K.Us.Systems->CheckBypass(Sys(K)) : No;
			},
			[Sys](const FAsk& K,FString&) { return K.Us.Systems->FitBypass(Sys(K)); });
		Add(TEXT("power.unhook"),Eng,TEXT("Disconnect bypass"),T(TEXT("Disconnect bypass")),
			[Crewed](const FAsk& K)
			{
				const FString No=Crewed(K);
				return No.IsEmpty() && K.Us.Systems->BypassLoad()==EShipSystem::Count ? FString(TEXT("There's no bypass fitted, Captain.")) : No;
			},
			[](const FAsk& K,FString&) { K.Us.Systems->ReleaseBypass(); return true; });
		Add(TEXT("power.coolant"),Eng,TEXT("Coolant report"),T(TEXT("Coolant report")),Crewed,
			[](const FAsk& K,FString&)
			{
				auto* Systems = K.Us.Systems.Get();
				Systems->Report(EStation::Engineering, Systems->CoolantReport());
				if (auto* R = Systems->GetRoster()) { R->NoteAdviceAction(ECrewAdvice::CheckCoolant, Systems->PushedSystem()); }
				return true;
			});
		Add(TEXT("power.flush"),Eng,TEXT("Flush coolant"),T(TEXT("Flush coolant")),
			[Crewed](const FAsk& K)
			{
				const FString No=Crewed(K);
				return No.IsEmpty() ? K.Us.Systems->CheckFlush() : No;
			},[](const FAsk& K,FString&) { return K.Us.Systems->FlushCoolant(); });
		Add(TEXT("power.advice"),Eng,TEXT("Engineering advice"),T(TEXT("Engineering advice")),Crewed,
			[](const FAsk& K,FString&) { K.Us.Systems->Report(EStation::Engineering,K.Us.Systems->EngineeringAdvice()); return true; });
		Add(TEXT("power.push"),Eng,TEXT("Overdrive"),
			[Sys](const FAsk& K) { return TEXT("Overdrive ")+UShipSystemsComponent::SystemName(Sys(K)).ToLower(); },
			[CheckSystem,Sys](const FAsk& K)
			{
				const FString No=CheckSystem(K);
				return No.IsEmpty() ? K.Us.Systems->CheckOverdrive(Sys(K)) : No;
			},
			[Sys](const FAsk& K,FString&) { return K.Us.Systems->BeginOverdrive(Sys(K),FMath::FRand()); });
		Add(TEXT("power.safe"),Eng,TEXT("End overdrive"),T(TEXT("End overdrive")),
			[Crewed](const FAsk& K)
			{
				const FString No=Crewed(K);
				return No.IsEmpty() && K.Us.Systems->PushedSystem()==EShipSystem::Count ? FString(TEXT("We're within safe limits, Captain.")) : No;
			},
			[](const FAsk& K,FString&) { K.Us.Systems->StopOverdrive(); return true; });
		Add(TEXT("power.grid"),Eng,TEXT("Reactor report"),T(TEXT("Reactor report")),Crewed,
			[](const FAsk& K,FString&) { K.Us.Systems->Report(EStation::Engineering,K.Us.Systems->ReactorReport()); return true; });
		auto LineOrder = [&](const TCHAR* Id, const TCHAR* Side, int32 Index)
		{
			Add(Id,Eng,Side,
				[Sys,Side](const FAsk& K)
				{
					return FString::Printf(TEXT("Switch %s to %s"),*UShipSystemsComponent::SystemName(Sys(K)).ToLower(),*FString(Side).ToLower());
				},
				[CheckSystem,Sys,Index](const FAsk& K)
				{
					const FString No=CheckSystem(K);
					return No.IsEmpty() ? K.Us.Systems->CheckConduit(Sys(K),Index) : No;
				},
				[Sys,Index](const FAsk& K,FString&) { return K.Us.Systems->SwitchConduit(Sys(K),Index); });
		};
		LineOrder(TEXT("power.port"),TEXT("Port"),0);
		LineOrder(TEXT("power.starboard"),TEXT("Starboard"),1);
		Add(TEXT("power.bypass"), Eng, TEXT("Bypass"), T(TEXT("Bypass damaged conduits")), Crewed,
			[](const FAsk& K,FString&) { K.Us.Systems->BypassDamage(); return true; });
		Add(TEXT("power.faults"), Eng, TEXT("Conduit report"), T(TEXT("Engineering casualty report")), Crewed,
			[](const FAsk& K,FString&)
			{
				auto* Systems = K.Us.Systems.Get();
				Systems->Report(EStation::Engineering, Systems->ConduitReport());
				if (auto* R = Systems->GetRoster()) { R->NoteAdviceAction(ECrewAdvice::CheckFeeds, Systems->PushedSystem()); }
				return true;
			});
		Add(TEXT("power.route"), Eng, TEXT("Transfer"),
			[Sys,Source](const FAsk& K) { return FString::Printf(TEXT("Transfer power from %s to %s"), *UShipSystemsComponent::SystemName(Source(K)).ToLower(), *UShipSystemsComponent::SystemName(Sys(K)).ToLower()); },
			[CheckSystem,Sys,Source](const FAsk& K)
			{
				const FString No=CheckSystem(K);
				return No.IsEmpty() ? K.Us.Systems->CheckTransfer(Source(K),Sys(K)) : No;
			},
			[Sys,Source](const FAsk& K,FString&) { return K.Us.Systems->TransferPower(Source(K),Sys(K)); });
		Add(TEXT("power.reserve"), Eng, TEXT("Emergency power"),
			[Sys](const FAsk& K) { return TEXT("Emergency power to ")+UShipSystemsComponent::SystemName(Sys(K)).ToLower(); },
			[CheckSystem,Sys](const FAsk& K)
			{
				const FString No=CheckSystem(K);
				return No.IsEmpty() ? K.Us.Systems->CheckReserve(Sys(K)) : No;
			},
			[Sys](const FAsk& K,FString&) { return K.Us.Systems->UseReserve(Sys(K)); });
		Add(TEXT("power.secure"), Eng, TEXT("Secure battery"), T(TEXT("Secure emergency power")),
			[Crewed](const FAsk& K)
			{
				const FString No=Crewed(K);
				return No.IsEmpty() && K.Us.Systems->EmergencyLoad()==EShipSystem::Count ? FString(TEXT("The battery isn't connected, Captain.")) : No;
			},
			[](const FAsk& K,FString&) { K.Us.Systems->SecureReserve(); return true; });
		Add(TEXT("power.report"), Eng, TEXT("Power report"), T(TEXT("Power report")), Crewed,
			[](const FAsk& K,FString&)
			{
				auto* Systems = K.Us.Systems.Get();
				Systems->Report(EStation::Engineering, Systems->PowerReport());
				if (auto* R = Systems->GetRoster()) { R->NoteAdviceAction(ECrewAdvice::CheckPower, Systems->PushedSystem()); }
				return true;
			});
		Add(TEXT("repair.second"), Eng, TEXT("Team two"),
			[Sys](const FAsk& K) { return TEXT("Send repair team two to ")+UShipSystemsComponent::SystemName(Sys(K)).ToLower(); },
			CheckSystem,[Sys](const FAsk& K,FString&) { K.Us.Systems->SetSecondPriority(Sys(K)); return true; });
		Add(TEXT("repair.report"), Eng, TEXT("Repair report"), T(TEXT("Repair report")), Crewed,
			[](const FAsk& K,FString&)
			{
				const auto* Systems=K.Us.Systems.Get();
				FString Job[2]={TEXT("available"),TEXT("available")};
				for (int32 I=0; I<int32(EShipSystem::Count); ++I)
				{
					const auto Bus=EShipSystem(I);
					if (const int32 Team=Systems->WorkingTeam(Bus))
					{
						if (Systems->TeamETA(Team)>0.f) { Job[Team-1]=Systems->TeamStatus(Team); continue; }
						const auto& Pair=Systems->Conduits(Bus);
						if (Pair.Worst()<Systems->GetSystem(Bus).Integrity)
						{
							const int32 Side=Pair.Health[Pair.Active]<1.f ? Pair.Active : 1-Pair.Active;
							Job[Team-1]=FString::Printf(TEXT("%s %s conduit at %.0f percent"),*UShipSystemsComponent::SystemName(Bus).ToLower(),
								Side==0 ? TEXT("port") : TEXT("starboard"),Pair.Health[Side]*100.f);
							continue;
						}
						Job[Team-1]=FString::Printf(TEXT("%s at %.0f percent"),*UShipSystemsComponent::SystemName(Bus).ToLower(),Systems->GetSystem(Bus).Integrity*100.f);
					}
				}
				K.Us.Systems->Report(EStation::Engineering,FString::Printf(TEXT("Team one, %s. Team two, %s."),*Job[0],*Job[1]));
				return true;
			});
		Add(TEXT("power.to"), Eng, TEXT("Power"), [Sys](const FAsk& K) { return FString::Printf(TEXT("More power to %s"), *UShipSystemsComponent::SystemName(Sys(K)).ToLower()); },
			[CheckSystem,Sys](const FAsk& K)
			{
				const FString No=CheckSystem(K);
				return No.IsEmpty() ? K.Us.Systems->CheckDivert(Sys(K)) : No;
			}, [Sys](const FAsk& K, FString&) { K.Us.Systems->DivertPower(Sys(K)); return true; });
		Add(TEXT("power.even"), Eng, TEXT("Balance the power"), T(TEXT("Balance the power")), Crewed, [](const FAsk& K, FString&) { K.Us.Systems->BalancePower(); return true; });
		Add(TEXT("repair.first"), Eng, TEXT("Repair"), [Sys](const FAsk& K) { return FString::Printf(TEXT("Repair %s first"), *UShipSystemsComponent::SystemName(Sys(K)).ToLower()); }, CheckSystem, [Sys](const FAsk& K, FString&) { K.Us.Systems->SetRepairPriority(Sys(K)); return true; });
		Add(TEXT("repair.auto"), Eng, TEXT("Repair as you see fit"), T(TEXT("Repair as you see fit")), Crewed, [](const FAsk& K, FString&) { K.Us.Systems->SetRepairPriority(EShipSystem::Count); return true; });
		Add(TEXT("report"), Eng, TEXT("Report"), T(TEXT("Report")), Crewed, [](const FAsk& K, FString&) { FString No; return K.Us.Systems->HandleOrder({ TEXT("order"), TEXT("report") }, No); });
		Add(TEXT("resupply"), Eng, TEXT("Take on stores"), T(TEXT("Take on stores")), [Crewed](const FAsk& K) { FString No = Crewed(K); if (No.IsEmpty() && !K.Us.Systems->CanResupply(No) && No.IsEmpty()) { No = TEXT("Not here, Captain."); } return No; }, [](const FAsk& K, FString&) { return K.Us.Systems->BeginResupply(); });

		// ---- The clock, the view and the boards. (They answer for themselves.)
		Add(TEXT("clock.faster"), Ops, TEXT("Time faster"), T(TEXT("Time faster")), Free, [](const FAsk& K, FString&) { K.Us.StepTimeScale(1); return true; });
		Add(TEXT("clock.slower"), Ops, TEXT("Time slower"), T(TEXT("Time slower")), Free, [](const FAsk& K, FString&) { K.Us.StepTimeScale(-1); return true; });
		Add(TEXT("clock.one"), Ops, TEXT("Time as it is"), T(TEXT("Time as it is")), Free, [](const FAsk& K, FString&) { UGameClockSubsystem* C = UGameClockSubsystem::Get(&K.Us); if (C) { C->SetRequested(1.f); K.Us.StepTimeScale(0); } return C != nullptr; });
		Add(TEXT("view.next"), Ops, TEXT("Another view"), T(TEXT("Another view")), Free, [](const FAsk& K, FString&) { K.Us.CycleCameraMode(); return true; });
		// (From the chair it is the view out of the main viewer, when there is anything between that and the captain.)
		Add(TEXT("view.reset"), Ops, TEXT("The view ahead"), T(TEXT("The view ahead")), Free, [](const FAsk& K, FString&) { if (K.Us.SitsOnBridge() && (K.Us.Leans() != EBridgeLean::Back || K.Us.Displays.IsViewerUp())) { K.Us.Displays.ClearViewer(); K.Us.LeanTo(EBridgeLean::Back); } else { K.Us.ResetCamera(); } return true; });
		Add(TEXT("shuttle"), Ops, TEXT("The shuttle"), T(TEXT("The shuttle")), Free, [](const FAsk& K, FString&) { K.Us.ToggleShuttle(); return true; });
		Add(TEXT("show"), Ops, TEXT("Show"), [](const FAsk& K) { return FString(K.Order.A < 0.5 ? TEXT("Show the ") : TEXT("Show ")) + FString(SlonkCorner::TabName((ECornerTab)(int32)K.Order.A)).ToLower(); }, [](const FAsk& K) { return K.Hud ? FString() : FString(TEXT("There's no display here.")); },
			[](const FAsk& K, FString&) { K.Hud->PickTab((ECornerTab)FMath::Clamp((int32)K.Order.A, 0, (int32)ECornerTab::Count - 1)); return true; });
		// ---- The captain's own display and the main viewer. (Who sees the bridge sees it done; who does not is told.)
		auto Dark = [](const FAsk& K) { return K.Us.HasDisplays() ? FString() : FString(K.Us.IsShuttle() ? TEXT("There's no such display in the shuttle, Captain.") : TEXT("The displays up here are dark, Captain.")); };
		// ("That" is what the captain has before them when it is done, and not when it is said: they may have asked for it in the same breath.)
		auto Which = [](const FAsk& K) { return K.Order.A < 0.0 ? K.Us.Displays.Mine : SlonkPanels::Of(K.Order.A); };
		auto Panel = [Which](const FAsk& K) { return FString(SlonkPanels::Name(Which(K))); };
		static const TCHAR* const On[] = { TEXT("the main viewer"), TEXT("the port side of the main viewer"), TEXT("the starboard side of the main viewer") };
		auto Half = [](const FAsk& K) { return FMath::Clamp((int32)K.Order.B, 0, 2); };
		auto Told = [](const FAsk& K, const FString& What, FString& Reply) { if (!K.Us.SitsOnBridge()) { Reply = What; } return true; };
		Add(TEXT("panel.mine"), Ops, TEXT("On my display"), [Panel](const FAsk& K) { return Panel(K) + TEXT(" on my display"); }, Dark,
			[Panel, Told](const FAsk& K, FString& Reply) { K.Us.ShowOnMine(SlonkPanels::Of(K.Order.A)); return Told(K, Panel(K) + TEXT(" is on your display, Captain."), Reply); });
		Add(TEXT("panel.viewer"), Ops, TEXT("On the main viewer"), [Panel, Half](const FAsk& K) { return K.Order.A < 0.0 ? FString::Printf(TEXT("Put that on %s"), On[Half(K)]) : FString::Printf(TEXT("%s on %s"), *Panel(K), On[Half(K)]); }, Dark,
			[Panel, Half, Told, Which](const FAsk& K, FString& Reply) { K.Us.Displays.PutOnViewer(Which(K), Half(K) - 1); return Told(K, FString::Printf(TEXT("%s is on %s, Captain."), *Panel(K), On[Half(K)]), Reply); });
		// (With nothing left there to be read whoever leans to it sits back.)
		auto Taken = [](AStarshipPawn& Us, int32 Its) { Us.Displays.ClearViewer(Its); if (Us.Leans() == EBridgeLean::Viewer && !Us.Displays.IsViewerUp()) { Us.LeanTo(EBridgeLean::Back); } };
		// ("On screen": what the captain is looking at. That is the main viewer, for who sits before it, and else the corner display.)
		Add(TEXT("panel.screen"), Ops, TEXT("On screen"), [Panel](const FAsk& K) { return Panel(K) + TEXT(" on screen"); }, [](const FAsk& K) { return K.Hud || (K.Us.SitsOnBridge() && K.Us.HasDisplays()) ? FString() : FString(TEXT("There's no display here.")); },
			[](const FAsk& K, FString&) { const EBridgePanel P = SlonkPanels::Of(K.Order.A); if (K.Us.SitsOnBridge() && K.Us.HasDisplays()) { K.Us.Displays.PutOnViewer(P); } else { K.Hud->PickTab(SlonkPanels::TabOf(P)); } return true; });
		Add(TEXT("viewer.clear"), Ops, TEXT("Clear the main viewer"), [Half](const FAsk& K) { return FString::Printf(TEXT("Clear %s"), On[Half(K)]); },
			[Dark, Half](const FAsk& K) { const FString No = Dark(K); const int32 h = Half(K); return !No.IsEmpty() ? No : h == 0 ? (K.Us.Displays.IsViewerUp() ? FString() : FString(TEXT("The main viewer is clear, Captain."))) : K.Us.Displays.Viewer[h - 1].IsSet() ? FString() : FString(TEXT("There's nothing on that side of it, Captain.")); },
			[Half, Told, Taken](const FAsk& K, FString& Reply) { Taken(K.Us, Half(K) - 1); return Told(K, TEXT("The main viewer is clear, Captain."), Reply); });
		// (Of the side that is named; with none named, wherever it is.)
		auto Has = [Half](const FAsk& K, int32 h) { return K.Us.Displays.Viewer[h] == SlonkPanels::Of(K.Order.A) && (Half(K) == 0 || Half(K) == h + 1); };
		Add(TEXT("panel.off"), Ops, TEXT("Off the main viewer"), [Panel, Half](const FAsk& K) { return FString::Printf(TEXT("Take %s off %s"), *Panel(K).ToLower(), On[Half(K)]); },
			[Dark, Panel, Half, Has](const FAsk& K) { const FString No = Dark(K); return !No.IsEmpty() || Has(K, 0) || Has(K, 1) ? No : FString::Printf(TEXT("%s isn't on %s, Captain."), *Panel(K), On[Half(K)]); },
			[Panel, Half, Told, Taken, Has](const FAsk& K, FString& Reply) { for (int32 h = 0; h < 2; ++h) { if (Has(K, h)) { Taken(K.Us, h); } } return Told(K, FString::Printf(TEXT("%s is off %s, Captain."), *Panel(K), On[Half(K)]), Reply); });
		// (From outside the ship, or from any other view of her, the captain is in the chair again first.)
		auto Look = [](EBridgeLean To) { return [To](const FAsk& K, FString&) { if (!K.Us.SitsOnBridge()) { K.Us.SetCameraMode(EStarshipCameraMode::Bridge); } K.Us.LeanTo(To); return K.Us.Leans() == To; }; };
		auto Seated = [Dark](const FAsk& K) { const FString No = Dark(K); return No.IsEmpty() && (K.Us.ActivePerson.IsValid() || !K.Us.IsPlayerControlled()) ? FString(TEXT("Not from here, Captain.")) : No; };
		Add(TEXT("look.mine"), Ops, TEXT("Look at my display"), T(TEXT("Let me see my display")), Seated, Look(EBridgeLean::Mine));
		Add(TEXT("look.viewer"), Ops, TEXT("Look at the main viewer"), T(TEXT("Let me see the main viewer")), Seated, Look(EBridgeLean::Viewer));
		Add(TEXT("look.back"), Ops, TEXT("Sit back"), T(TEXT("Sit back")), Free, [](const FAsk& K, FString&) { K.Us.LeanTo(EBridgeLean::Back); return true; });
		Add(TEXT("board"), Ops, TEXT("Open"), [](const FAsk& K) { return FString::Printf(TEXT("Open the %s"), Boards[FMath::Clamp((int32)K.Order.A, 0, (int32)UE_ARRAY_COUNT(Boards) - 1)].Name); }, [](const FAsk& K) { return Interface(K.Us) ? FString() : FString(TEXT("There's no board here.")); },
			// (Asked to be opened, it is open: one that is up stays up. It is the keys that put it away again.)
			[](const FAsk& K, FString&) { USlonkUIRoot* const UI = Interface(K.Us); const TSubclassOf<ULcarsPanel> Its = Boards[FMath::Clamp((int32)K.Order.A, 0, (int32)UE_ARRAY_COUNT(Boards) - 1)].Class(); if (const UCommonActivatableWidget* Top = UI->TopMenu(); !Top || !Top->IsA(Its)) { UI->TogglePanel(Its); } return true; });
		Add(TEXT("board.close"), Ops, TEXT("Put it away"), T(TEXT("Put it away")), [](const FAsk& K) { const USlonkUIRoot* UI = Interface(K.Us); return UI && UI->IsMenuOpen() ? FString() : FString(TEXT("There's nothing to put away.")); }, [](const FAsk& K, FString&) { Interface(K.Us)->CloseAll(); return true; });

		// ---- The mission board, and any board with a list and a page (MissionVoice.cpp, LcarsAloud.cpp). What it says to each of them
		// it says itself, for what can be done hangs on what is open there.
		using EA = ULcarsBrowser::EAloud; using MP = UMissionPanel;
		auto Sub = [](const FAsk& K) { return ULcarsPanel::SystemFor<UMissionSubsystem>(K.Us); };
		const FSay Boarded = [Sub](const FAsk& K) { return !Sub(K) || !(Interface(K.Us) || ULcarsBrowser::StandInUp.IsValid()) ? FString(TEXT("There's no board here.")) : FString(); };
		const FSay Shown = [](const FAsk& K) { return MP::Up(K.Us) ? FString() : FString(TEXT("The mission board isn't up, Captain.")); };
		const FSay Listed = [](const FAsk& K) { return ULcarsBrowser::Up(K.Us) ? FString() : FString(TEXT("There's nothing up to read from, Captain.")); };
		auto Nth = [](double A) { static const TCHAR* const Is[] = { TEXT("one"), TEXT("two"), TEXT("three"), TEXT("four"), TEXT("five"), TEXT("six"), TEXT("seven"), TEXT("eight"), TEXT("nine"), TEXT("ten"), TEXT("eleven"), TEXT("twelve") }; const int32 k = (int32)A - 1; return k < 0 ? FString(TEXT("the last")) : k < UE_ARRAY_COUNT(Is) ? FString(Is[k]) : FString::FromInt(k + 1); };
		auto Whom_ = [](const FAsk& K) { const UCrewRosterSubsystem* R = ULcarsPanel::SystemFor<UCrewRosterSubsystem>(K.Us); const FCrewMember* C = R ? R->Find((int32)K.Order.A - 1) : nullptr; return C ? MP::Spoken(*C) : FString(TEXT("somebody")); };
		// (The one that is open, if one is; or what the ship is at; or what is on offer, if that is one.)
		auto About = [Sub](const FAsk& K) -> const FMission*
		{
			if (const MP* P = MP::Up(K.Us)) { if (const FMission* M = P->GetMission(); M && M->IsOpen()) { return M; } }
			const UMissionSubsystem* All = Sub(K); const FMission* M = All ? All->Objective() : nullptr; return M ? M : All && All->Open().Num() == 1 ? All->Open()[0] : nullptr;
		};
		auto None = [](const UMissionSubsystem* All) { return All ? MP::InShort(*All) : FString(); };
		Add(TEXT("mission.brief"), Ops, TEXT("Our orders"), T(TEXT("What are our orders?")), [Sub](const FAsk& K) { return Sub(K) ? FString() : FString(TEXT("There's no board here.")); }, [Sub](const FAsk& K, FString& Reply) { Reply = MP::InShort(*Sub(K)); return true; });
		Add(TEXT("mission.read"), Ops, TEXT("Read it"), T(TEXT("Read me the mission")), Boarded, [Sub, About, None](const FAsk& K, FString& Reply)
		{
			const FMission* M = About(K);
			if (!M)
			{
				// (Several on offer, and none in hand: they are put up, to be told by their numbers.)
				Reply = None(Sub(K)); if (Sub(K)->Open().Num() > 1) { if (MP* const P = MP::Bring(K.Us)) { P->ShowPage(MP::Board); } Reply += TEXT(" Which one, Captain?"); } return false;
			}
			MP* const P = MP::Bring(K.Us); if (!P) { return false; } if (P->GetMission() != M || P->GetPage() != MP::Board || !P->IsOpen()) { P->Open(M->Id); } return P->ReadAloud(Reply);
		});
		Add(TEXT("mission.messages"), Ops, TEXT("Messages"), T(TEXT("Read me the messages")), Boarded, [](const FAsk& K, FString& Reply) { MP* const P = MP::Bring(K.Us); return P && P->OpenNewest(Reply) && P->ReadAloud(Reply); });
		Add(TEXT("mission.page"), Ops, TEXT("Open"), [](const FAsk& K) { return FString::Printf(TEXT("Show me the %s"), MP::PageName((int32)K.Order.A)); }, Boarded, [](const FAsk& K, FString&) { MP* const P = MP::Bring(K.Us); if (P) { P->ShowPage((int32)K.Order.A); } return P != nullptr; });
		Add(TEXT("mission.show"), Ops, TEXT("Open it"), [Sub](const FAsk& K) { const UMissionSubsystem* All = Sub(K); const FMission* M = All ? All->Find((int32)K.Order.A) : nullptr; return M ? FString::Printf(TEXT("Show me \"%s\""), *M->Title) : FString(TEXT("Show me that mission")); }, Boarded,
			[Sub](const FAsk& K, FString&) { if (!Sub(K)->Find((int32)K.Order.A)) { return false; } MP* const P = MP::Bring(K.Us); if (P) { P->Open((int32)K.Order.A); } return P != nullptr; });
		auto Lay = [Sub, About, None](const FAsk& K, FString& Reply)
		{
			const FMission* M = About(K); if (!M) { Reply = None(Sub(K)); return false; }
			if (M->State == EMissionState::Offered) { MP* const P = MP::Bring(K.Us); Reply = P ? P->AskToAccept(M->Id, TEXT("That's only an offer yet")) : FString(TEXT("That's only an offer yet, Captain.")); return false; }
			const bool bOk = MP::LayCourse(K.Us, *Sub(K), *M, Reply); Reply += TEXT(", Captain."); if (bOk || Sub(K)->CoursesFor(*M).Num() == 0) { return bOk; }
			// (It may be any of several, which stand on its page with a number each.)
			if (MP* const P = MP::Bring(K.Us)) { P->Open(M->Id); Reply = TEXT("It may be any of several, Captain. They're on the board, with a number each."); if (P->IsReading()) { FString No; P->ReadAloud(No, EA::Choices); } } return false;
		};
		const FSay Flies = [Sub](const FAsk& K) { return !Sub(K) ? FString(TEXT("There's no board here.")) : K.Us.IsShuttle() ? FString(TEXT("Not from here, Captain. That's for the ship.")) : FString(); };
		Add(TEXT("mission.course"), Helm, TEXT("Lay in a course"), T(TEXT("Lay in a course for the mission")), Flies, Lay);
		Add(TEXT("mission.go"), Helm, TEXT("Take us there"), [](const FAsk& K) { return K.Order.A >= 1.0 ? FString::Printf(TEXT("Take us to the mission, warp %.3g"), K.Order.A) : FString(TEXT("Take us to the mission")); }, Flies, [Lay](const FAsk& K, FString& Reply)
		{
			// (Under way, there is no more to be said of it than where to. And who stops her at the door says so.)
			if (!Lay(K, Reply)) { return false; } const FOrder Go(TEXT("course.engage"), nullptr, K.Order.A); if (const FString No = Why(K.Us, Go); !No.IsEmpty()) { Reply = No; return false; }
			Reply.ReplaceInline(TEXT(". Ready to engage"), TEXT("")); return Give(K.Us, Go, false);
		});
		Add(TEXT("mission.accept"), Ops, TEXT("Accept it"), T(TEXT("Accept the mission")), Boarded, [](const FAsk& K, FString& Reply) { const bool bUp = MP::Up(K.Us) != nullptr; MP* const P = MP::Bring(K.Us); return P && P->AcceptThis(Reply, bUp); });
		Add(TEXT("mission.no"), Ops, TEXT("No"), T(TEXT("Not that")), Shown, [](const FAsk& K, FString& Reply) { MP::Up(K.Us)->NotThat(Reply); return true; });
		Add(TEXT("mission.options"), Ops, TEXT("The options"), T(TEXT("What are our options?")), Shown, [](const FAsk& K, FString& Reply) { MP* const P = MP::Up(K.Us); if (!P->GetMission()) { Reply = TEXT("Which mission, Captain?"); return false; } return P->ReadAloud(Reply, EA::Choices); });
		Add(TEXT("mission.choose"), Ops, TEXT("Choose it"), [Nth](const FAsk& K) { return K.Order.A < 0.0 ? FString(TEXT("The last option")) : TEXT("Option ") + Nth(K.Order.A); }, Shown, [](const FAsk& K, FString& Reply) { return MP::Up(K.Us)->PickNumber((int32)K.Order.A, Reply); });
		Add(TEXT("mission.do"), Ops, TEXT("Carry it out"), [](const FAsk& K) { const MP* P = MP::Up(K.Us); const FString Its = P ? P->ChosenText((int32)K.Order.A) : FString(); return Its.IsEmpty() ? FString(TEXT("Carry it out")) : TEXT("Carry it out: ") + Its; }, Shown, [](const FAsk& K, FString& Reply) { return MP::Up(K.Us)->CarryOutChosen((int32)K.Order.A, Reply); });
		Add(TEXT("mission.hear"), Ops, TEXT("Have it heard"), T(TEXT("Let the court hear it")), Shown, [](const FAsk& K, FString& Reply) { return MP::Up(K.Us)->PutChosen(false, (int32)K.Order.A, Reply); });
		Add(TEXT("mission.rest"), Ops, TEXT("Rest on it"), T(TEXT("Rest our case on it")), Shown, [](const FAsk& K, FString& Reply) { return MP::Up(K.Us)->PutChosen(true, (int32)K.Order.A, Reply); });
		Add(TEXT("mission.who"), Ops, TEXT("Who goes"), T(TEXT("Who goes?")), Shown, [](const FAsk& K, FString& Reply) { return MP::Up(K.Us)->ReadAloud(Reply, EA::Who); });
		Add(TEXT("mission.others"), Ops, TEXT("Others"), T(TEXT("Who else is there?")), Shown, [](const FAsk& K, FString& Reply) { MP* const P = MP::Up(K.Us); return P->ShowOthers(Reply, true) && P->ReadAloud(Reply, EA::Who); });
		Add(TEXT("mission.send"), Ops, TEXT("Send"), [Whom_](const FAsk& K) { return TEXT("Send ") + Whom_(K); }, Shown, [](const FAsk& K, FString& Reply) { return MP::Up(K.Us)->SendOne((int32)K.Order.A - 1, true, Reply); });
		Add(TEXT("mission.keep"), Ops, TEXT("Keep here"), [Whom_](const FAsk& K) { return FString::Printf(TEXT("Keep %s here"), *Whom_(K)); }, Shown, [](const FAsk& K, FString& Reply) { return MP::Up(K.Us)->SendOne((int32)K.Order.A - 1, false, Reply); });
		Add(TEXT("mission.dept"), Ops, TEXT("Whoever is best"), T(TEXT("Leave it to the department")), Shown, [](const FAsk& K, FString& Reply) { return MP::Up(K.Us)->LeaveToDepartment(Reply); });
		Add(TEXT("mission.drop"), Ops, TEXT("Abandon it"), T(TEXT("Abandon the mission")), Boarded, [Sub, About, None](const FAsk& K, FString& Reply)
		{
			// (It asks on the display first, and says what that costs.)
			const FMission* M = About(K); if (!M) { Reply = None(Sub(K)); return false; } const int32 Id = M->Id; if (ULcarsPopup::Up(K.Us)) { Reply = ULcarsPopup::Waits(K.Us); return false; }
			MP* const P = MP::Bring(K.Us); if (!P) { return false; } if (P->GetMission() != M || P->GetPage() != MP::Board || !P->IsOpen()) { P->Open(Id); } return P->AskToDrop(Reply);
		});
		Add(TEXT("page.step"), Ops, TEXT("The next"), [](const FAsk& K) { return FString(K.Order.A < 0.0 ? TEXT("The one before") : TEXT("The next one")); }, Listed, [](const FAsk& K, FString& Reply) { return ULcarsBrowser::Up(K.Us)->Step(K.Order.A < 0.0 ? -1 : 1, Reply); });
		Add(TEXT("page.open"), Ops, TEXT("Open it"), [Nth](const FAsk& K) { return K.Order.A < 0.0 ? FString(TEXT("Open the last one")) : TEXT("Open number ") + Nth(K.Order.A); }, Listed, [](const FAsk& K, FString& Reply) { return ULcarsBrowser::Up(K.Us)->OpenRow((int32)K.Order.A, Reply); });
		Add(TEXT("page.list"), Ops, TEXT("The list"), T(TEXT("The whole list")), Listed, [](const FAsk& K, FString& Reply) { return ULcarsBrowser::Up(K.Us)->ToList(Reply); });
		Add(TEXT("page.scroll"), Ops, TEXT("Further"), [](const FAsk& K) { return FString(K.Order.A <= -10.0 ? TEXT("To the top") : K.Order.A >= 10.0 ? TEXT("To the end") : K.Order.A < 0.0 ? TEXT("Further up") : TEXT("Further down")); }, Listed,
			[](const FAsk& K, FString& Reply) { if (ULcarsBrowser::Up(K.Us)->ScrollBy((float)K.Order.A)) { return true; } Reply = K.Order.A < 0.0 ? TEXT("That's the top of it, Captain.") : TEXT("That's the end of it, Captain."); return false; });
		Add(TEXT("page.read"), Ops, TEXT("Read it"), T(TEXT("Read it to me")), Listed, [](const FAsk& K, FString& Reply) { return ULcarsBrowser::Up(K.Us)->ReadAloud(Reply); });
		auto Voices = [](const FAsk& K) { const UGameInstance* GI = K.Us.GetGameInstance(); return GI ? GI->GetSubsystem<UCrewSpeech>() : nullptr; };
		Add(TEXT("read.stop"), Ops, TEXT("Enough"), T(TEXT("That's enough")), Free, [Voices](const FAsk& K, FString&) { if (UCrewSpeech* V = Voices(K)) { V->Hush(); } if (ULcarsBrowser* B = ULcarsBrowser::Up(K.Us)) { B->StopReading(); } if (MP* P = MP::Up(K.Us)) { P->Unask(); } return true; });
		Add(TEXT("read.on"), Ops, TEXT("Go on"), T(TEXT("Go on")), [Voices](const FAsk& K) { const UCrewSpeech* V = Voices(K); return V && V->IsHushed() ? FString() : FString(TEXT("There's no more to read, Captain.")); }, [Voices](const FAsk& K, FString&) { if (!Voices(K)->ReadOn()) { return false; } if (ULcarsBrowser* B = ULcarsBrowser::Up(K.Us)) { B->KeepReading(); } return true; });
		Add(TEXT("popup.answer"), Ops, TEXT("Answer"), [](const FAsk& K) { const ULcarsPopup* P = ULcarsPopup::Up(K.Us); return P && P->Buttons.IsValidIndex((int32)K.Order.A) ? P->Buttons[(int32)K.Order.A] : FString(TEXT("Answer")); },
			[](const FAsk& K) { return ULcarsPopup::Up(K.Us) ? FString() : FString(TEXT("Nothing was asked, Captain.")); }, [](const FAsk& K, FString&) { ULcarsPopup::Up(K.Us)->Answer((int32)K.Order.A); return true; });
		return All;
	}

	static const TArray<FKind>& Kinds() { static const TArray<FKind> All = Make(); return All; }
	static const FKind* Find(FName Id) { return Kinds().FindByPredicate([Id](const FKind& K) { return K.Id == Id; }); }
	static FAsk Asked(AStarshipPawn& Us, const FOrder& O) { return FAsk{ Us, O, O.Of.Get(), Us.PlayerHUD() }; }

	TArray<FName> All() { TArray<FName> Out; for (const FKind& K : Kinds()) { Out.Add(K.Id); } return Out; }
	EStation Whose(const FOrder& O) { const FKind* K = Find(O.Id); return K ? K->To : EStation::Operations; }
	FString Say(AStarshipPawn& Us, const FOrder& O) { const FKind* K = Find(O.Id); return K ? K->Say(Asked(Us, O)) : FString(); }

	// (Of a question on the display it is the first answer that does something; where there is but one it has been done.)
	bool IsGrave(const FOrder& O) { if (O.Is(TEXT("popup.answer"))) { return O.A == 0.0 && O.B == 0.0; } if (O.Is(TEXT("mission.do")) || O.Is(TEXT("mission.rest"))) { return true; } for (const TCHAR* X : { TEXT("power.flush"), TEXT("power.push"), TEXT("weapons.phasers"), TEXT("weapons.torpedo"), TEXT("shields.down"), TEXT("alert.green"), TEXT("hail.say"), TEXT("help.call"), TEXT("company.ask"), TEXT("company.order"), TEXT("dark.callout"), TEXT("dark.prove"), TEXT("dark.accuse"), TEXT("helm.away") }) { if (O.Is(X)) { return true; } } return false; }

	FString SayAll(AStarshipPawn& Us, const TArray<FOrder>& All)
	{
		FString Out; for (int32 i = 0; i < All.Num(); ++i) { FString One = Say(Us, All[i]); if (i > 0 && !One.IsEmpty()) { One[0] = FChar::ToLower(One[0]); Out += i == All.Num() - 1 ? TEXT(", and ") : TEXT(", "); } Out += One; }
		return Out;
	}

	FString Short(AStarshipPawn& Us, const FOrder& O)
	{
		const FKind* K = Find(O.Id); if (!K) { return FString(); }
		// (What an order is of besides the thing is to be told with it.)
		if (UReadingsComponent::FindIn(&Us, O.Of.Get())) { if (O.Is(TEXT("helm.nose"))) { return TEXT("Put our nose on it"); } if (O.Is(TEXT("scan.quiet"))) { return TEXT("Scan it quietly"); } }
		if (O.Is(TEXT("orbit.hold")) && IsVessel(O.Of.Get())) { return TEXT("Keep station on her"); }
		if (O.Is(TEXT("helm.nose")) && IsVessel(O.Of.Get())) { return TEXT("Put our nose on her"); }
		if (O.Is(TEXT("helm.match")) && O.A > 0.0) { return TEXT("Come alongside"); }
		// (And where a panel goes is told by where the list is.)
		if (O.Is(TEXT("panel.viewer")) || O.Is(TEXT("panel.mine"))) { return SlonkPanels::Name(O.A < 0.0 ? Us.Displays.Mine : SlonkPanels::Of(O.A)); }
		if (O.Is(TEXT("viewer.clear")) && O.B > 0.0) { return TEXT("Clear this side"); }
		// (Who it is, where it can be seen.)
		if (O.Is(TEXT("dock.junior"))) { return K->Say(Asked(Us, O)); }
		if (O.Is(TEXT("helm.impulse")) && Us.DockPilot && Us.DockPilot->IsWithinDoors()) { return TEXT("Out on ") + SayShare(O.A).Replace(TEXT("one quarter"), TEXT("quarter")); }
		return O.Of.IsValid() && !O.Is(TEXT("hail.say")) ? FString(K->Word) : K->Say(Asked(Us, O));
	}

	FString Why(AStarshipPawn& Us, const FOrder& O)
	{
		const FKind* K = Find(O.Id); if (!K) { return TEXT("Say again, Captain?"); }
		// (Something that has gone since it was pointed at.)
		if (O.Of.IsStale()) { return TEXT("It's gone, Captain."); }
		return K->Why(Asked(Us, O));
	}

	static void Answer(AStarshipPawn& Us, EStation From, const FString& Text, bool bDone)
	{
		if (Us.Systems && !Us.IsShuttle()) { if (bDone) { Us.Systems->Report(From, Text); } else { Us.Systems->Report(From, Text, FLinearColor(1.f, 0.85f, 0.5f)); } }
		else { Us.ScreenMessage(Text, bDone ? FColor::Cyan : FColor::Orange); }
	}

	bool Give(AStarshipPawn& Us, const FOrder& O, bool bAloud)
	{
		const FKind* K = Find(O.Id); if (!K) { return false; }
		const FString No = Why(Us, O);
		if (!No.IsEmpty()) { Answer(Us, K->To, No, false); return false; }
		UE_LOG(LogTemp, Log, TEXT("Order: %s"), *Say(Us, O));
		// ("It" is this, from now on; and if this is none of what was on no chart, then none of them is.)
		if (UReadingsComponent* Finds = O.Of.IsValid() ? UReadingsComponent::Of(&Us) : nullptr) { Finds->Speak(Finds->Find(O.Of.Get()) ? O.Of.Get() : nullptr); }
		// (Whoever reads to the captain stops for any other order, and can be told to go on.)
		bool bBoards = false; for (const TCHAR* Of : { TEXT("page."), TEXT("read."), TEXT("popup."), TEXT("mission.") }) { bBoards |= O.Id.ToString().StartsWith(Of); }
		bBoards &= K->To != EStation::Helm; if (UMissionPanel* P = bBoards ? nullptr : UMissionPanel::Up(Us)) { P->Forget(); }   // (and "make it so" is of this, from now on)
		if (const UGameInstance* GI = Us.GetGameInstance()) { if (UCrewSpeech* V = GI->GetSubsystem<UCrewSpeech>()) { if (!bBoards && V->IsReciting()) { V->Hush(); } V->Settled(); } }
		FString Reply; const bool bDone = K->Do(Asked(Us, O), Reply);
		// (A scan says so itself, when it begins.)
		if (bDone)
		{
			using EL = AStarshipPawn::ELasting; const FString Id = O.Id.ToString(); bool bHelms = Us.LastOrder == EL::Orbit; for (const TCHAR* Of : { TEXT("helm."), TEXT("course."), TEXT("orbit."), TEXT("dock.") }) { bHelms |= Id.StartsWith(Of); }
			if (bHelms) { Us.LastOrder = O.Is(TEXT("orbit.hold")) ? EL::Orbit : EL::Helm; }
		}
		if (!Reply.IsEmpty() && (bAloud || !bDone)) { Answer(Us, K->To, Reply, bDone); }
		return bDone;
	}

	TArray<FOrder> About(AStarshipPawn& Us, AActor* Thing)
	{
		TArray<FOrder> Out;
		if (!Thing) { return Out; }
		const bool bLocked = Us.Weapons && Us.Weapons->LockedTarget == Thing, bShip = IsVessel(Thing);
		TArray<FOrder> Could;
		// (A dock is a place to be got out of first, or into.)
		if (const ASpaceStation* Station = Us.DockPilot ? Cast<ASpaceStation>(Thing) : nullptr)
		{
			if (Us.DockPilot->IsAsked()) { Could.Append({ FOrder(TEXT("dock.insist")), FOrder(TEXT("dock.relent")) }); }
			if (Us.Movement && Us.Movement->Harbour == Station)
			{
				if (Us.DockPilot->IsBusy()) { Could.Add(FOrder(TEXT("helm.belay"), nullptr, 0.0, 2.0)); } if (!Us.DockPilot->IsAsked()) { Could.Add(FOrder(TEXT("dock.out"))); }
				if (const FCrewMember* M = Us.DockPilot->IsBusy() ? nullptr : Us.DockPilot->Junior()) { Could.Add(FOrder(TEXT("dock.junior"), nullptr, M->Id + 1.0)); } if (Us.DockPilot->IsWithinDoors() && !Us.DockPilot->IsAsked() && !Us.DockPilot->IsDashing() && Us.DockPilot->GetRun() != UDockPilotComponent::ERun::In) { Could.Add(FOrder(TEXT("helm.impulse"), nullptr, 0.25)); }
				Could.Add(FOrder(TEXT("dock.clear")));
			}
			if (Station->GetBuiltStyle() == EStationStyle::Spacedock) { Could.Add(FOrder(TEXT("dock.in"), Thing)); }
		}
		// (What is on no chart has orders of its own, by what it is.)
		if (const UReadingsComponent::FHeld* H = UReadingsComponent::FindIn(&Us, Thing))
		{
			const bool bKnown = H->State >= SlonkReadings::EState::MadeOut, bSpy = H->T.Kind == SlonkReadings::EKind::SpyProbe;
			if (!bKnown || !bSpy) { Could.Add(FOrder(TEXT("scan.this"), Thing)); } Could.Add(FOrder(TEXT("scan.quiet"), Thing)); if (bKnown && bSpy) { Could.Add(FOrder(TEXT("scan.this"), Thing)); }
			if (!bKnown) { Could.Add(FOrder(TEXT("probe.send"), Thing)); }
			if (bKnown) { Could.Append({ FOrder(TEXT("reading.take"), Thing), FOrder(TEXT("reading.read"), Thing), FOrder(TEXT("reading.tell"), Thing), FOrder(TEXT("reading.name"), Thing) }); }
			const AStarshipHUD* Hud = Us.PlayerHUD(); if (Hud && Hud->NavTarget == Thing) { Could.Append({ Us.IsOnLeg() ? FOrder(TEXT("helm.belay"), nullptr, 0.0, 2.0) : FOrder(TEXT("course.engage")), FOrder(TEXT("course.clear")) }); } else { Could.Append({ FOrder(TEXT("course.go"), Thing), FOrder(TEXT("course.lay"), Thing) }); }
			Could.Add(FOrder(TEXT("helm.nose"), Thing));
			if (bLocked) { Could.Append({ FOrder(TEXT("weapons.phasers"), Thing), FOrder(TEXT("weapons.torpedo"), Thing), FOrder(TEXT("target.clear")) }); } else if (bKnown) { Could.Add(FOrder(TEXT("target.this"), Thing)); } if (bKnown) { Could.Add(FOrder(TEXT("tractor.on"), Thing)); }
			Could.Add(FOrder(TEXT("reading.leave"), Thing)); for (const FOrder& O : Could) { if (Why(Us, O).IsEmpty()) { Out.AddUnique(O); } } return Out;
		}
		if (bShip)
		{
			Could = { FOrder(TEXT("hail.open"), Thing), FOrder(TEXT("scan.this"), Thing) };
			// (To one who is at us there is nothing in being quiet about it.)
			if (Thing->IsA<AProceduralStarship>() && !UShipConductComponent::IsAtUs(*Cast<AProceduralStarship>(Thing)) && !UFleetCompanyComponent::SideOf(&Us).Contains(Thing)) { Could.Add(FOrder(TEXT("scan.quiet"), Thing)); }
			// (To fire on a ship is to have locked on her first: nobody is shot at by a slip of the hand.)
			if (bLocked) { Could.Append({ FOrder(TEXT("weapons.phasers"), Thing), FOrder(TEXT("weapons.torpedo"), Thing), FOrder(TEXT("target.clear")) }); }
			else if (!UFleetCompanyComponent::SideOf(&Us).Contains(Thing)) { Could.Add(FOrder(TEXT("target.this"), Thing)); }
		}
		else { Could.Add(FOrder(TEXT("scan.this"), Thing)); if (bLocked) { Could.Append({ FOrder(TEXT("weapons.phasers"), Thing), FOrder(TEXT("weapons.torpedo"), Thing), FOrder(TEXT("target.clear")) }); } else if (Thing->IsA<ASpaceTarget>()) { Could.Add(FOrder(TEXT("target.this"), Thing)); } }
		Could.Add(Us.TractorBeam && Us.TractorBeam->IsBeamActive() ? FOrder(TEXT("tractor.off")) : FOrder(TEXT("tractor.on"), Thing));
		const AStarshipHUD* H = Us.PlayerHUD();
		if (H && H->NavTarget == Thing) { Could.Append({ Us.IsOnLeg() ? FOrder(TEXT("helm.belay"), nullptr, 0.0, 2.0) : FOrder(TEXT("course.engage")), FOrder(TEXT("course.clear")) }); }
		else if (!Us.Movement || Us.Movement->Harbour != Thing) { Could.Append({ FOrder(TEXT("course.go"), Thing), FOrder(TEXT("course.lay"), Thing) }); }
		if (Us.Movement && Us.Movement->bOrbitHold && Us.Movement->OrbitBody == Thing) { Could.Add(FOrder(TEXT("orbit.leave"))); } else if (bShip || Thing->IsA<APlanetBody>() || Thing->IsA<ASpaceStation>()) { Could.Add(FOrder(TEXT("orbit.hold"), Thing)); }
		// (With somebody at us, what there is to be done about it comes before what there is to be done at leisure.)
		const TArray<AActor*> AtUs = Us.AllAtUs(); const bool bHers = Us.GetNoseOn() == Thing;
		// (Behind a station is the last thing to be thought of: nobody is lost there.)
		if (AtUs.Num() > 0 && (Thing->IsA<APlanetBody>() || Thing->IsA<ASpaceStation>() || Thing->IsA<AStarBody>())) { Could.Insert(bHers && Us.GetPlace().Kind == AStarshipPawn::EHelmPlace::Screen ? FOrder(TEXT("helm.belay"), nullptr, 0.0, 2.0) : FOrder(TEXT("helm.screen"), Thing), Thing->IsA<ASpaceStation>() ? Could.Num() : 0); }
		else if (AtUs.Contains(Thing) || (bShip && Us.IsEvading())) { Could.Append({ Us.IsEvading() ? FOrder(TEXT("helm.settle")) : FOrder(TEXT("helm.evade")), FOrder(TEXT("helm.strong"), Thing), FOrder(TEXT("helm.away")) }); }
		Could.Add(FOrder(TEXT("helm.nose"), Thing));
		if (const AProceduralStarship* Ship = Cast<AProceduralStarship>(Thing))
		{
			if (Us.GetNoseOn() == Thing && Us.GetPlace().Kind != AStarshipPawn::EHelmPlace::None) { Could.AddUnique(FOrder(TEXT("helm.belay"), nullptr, 0.0, 2.0)); }
			// (One that lies still has no course to be matched.)
			Could.Append({ FOrder(TEXT("helm.follow"), Thing), FOrder(TEXT("helm.circle"), Thing), FOrder(TEXT("helm.match"), Thing, Us.PlaceWay(Ship).SizeSquared() > 1.0e8 ? 0.0 : 1.0) });
		}
		else if (Thing->IsA<ABorgCube>()) { Could.Add(Us.GetNoseOn() == Thing && Us.GetPlace().Kind != AStarshipPawn::EHelmPlace::None ? FOrder(TEXT("helm.belay"), nullptr, 0.0, 2.0) : FOrder(TEXT("helm.circle"), Thing)); }
		// (Of the ground and the canyon that is over it, the one that she is not following.)
		if (Us.Movement && Us.Movement->GroundBody == Thing)
		{
			if (!Us.KeepsHeight() || Us.FollowsCanyon()) { Could.Add(FOrder(TEXT("helm.height"))); } if (!Us.FollowsCanyon()) { Could.Add(FOrder(TEXT("helm.canyon"))); }
			if (Us.KeepsHeight()) { Could.AddUnique(FOrder(TEXT("helm.belay"), nullptr, 0.0, 2.0)); }
		}
		if (Thing->IsA<ASpaceStation>()) { Could.Add(FOrder(TEXT("resupply"))); }
		for (const FOrder& O : Could) { if (Why(Us, O).IsEmpty()) { Out.AddUnique(O); } }
		return Out;
	}

	// (What the captain's words are made of is in OrderWords.cpp.)
	bool Hear(AStarshipPawn& Us, const FString& Said)
	{
		TArray<FOrder> All; FString No;
		if (ReadAll(Us, Said, All, &No))
		{
			// One after another; and what cannot be done is no reason to leave the others undone, for each is judged by itself.
			bool bDone = true; for (const FOrder& O : All) { bDone &= Give(Us, O); }
			if (!No.IsEmpty()) { Answer(Us, EStation::Operations, No, false); return false; }
			return bDone;
		}
		Answer(Us, EStation::Operations, No, false);
		return false;
	}
}
