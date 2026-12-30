// Slonk - orders: the table of them, and the captain's words.
#include "Orders.h"
#include "CloakContact.h"
#include "ContactWatch.h"
#include "CornerDisplay.h"
#include "CrewPanel.h"
#include "FleetCompany.h"
#include "GameClock.h"
#include "GlassWorld.h"
#include "HailPanel.h"
#include "LcarsPanels.h"
#include "MissionPanel.h"
#include "MsdPanel.h"
#include "PlanetBody.h"
#include "ScienceScannerComponent.h"
#include "ShipConduct.h"
#include "SlonkUIRoot.h"
#include "SnareComponent.h"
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
		{ TEXT("crew list"), TEXT("crew"), [] { return UCrewPanel::StaticClass(); } },
		{ TEXT("mission board"), TEXT("mission board|missions board|missions"), [] { return UMissionPanel::StaticClass(); } },
		{ TEXT("science log"), TEXT("science log|log"), [] { return UScienceLogPanel::StaticClass(); } },
		{ TEXT("systems display"), TEXT("systems display|cutaway|master systems"), [] { return UMsdPanel::StaticClass(); } },
		{ TEXT("controls"), TEXT("controls|help"), [] { return UControlsPanel::StaticClass(); } },
		{ TEXT("settings"), TEXT("settings"), [] { return USettingsPanel::StaticClass(); } },
		{ TEXT("main menu"), TEXT("main menu|menu"), [] { return UMainMenuPanel::StaticClass(); } },
	};

	static USlonkUIRoot* Interface(const AStarshipPawn& Us)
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
		return Of ? FString::Printf(TEXT("%s impulse"), Of) : FString::Printf(TEXT("%.0f%% impulse"), Share * 100.0);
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
		if (!K.Of || !K.Of->ActorHasTag(ASpaceTarget::TargetableTag) || !SlonkCloak::CanTrack(K.Of)) { return TEXT("There's nothing there to lock on to, Captain."); }
		if (UContactWatchComponent::RangeCm(&K.Us, K.Of) > K.Us.Weapons->TargetScanRange) { return TEXT("Too far off for a lock, Captain."); }
		return FString();
	}
	/** Something to fire at: what is named, or what is locked. */
	static FString WhyNoFire(const FAsk& K)
	{
		if (K.Of && !(K.Us.Weapons && K.Us.Weapons->LockedTarget == K.Of)) { return WhyNoTarget(K); }
		if (!K.Us.Weapons) { return TEXT("We carry no weapons, Captain."); }
		return SlonkCloak::WeaponsFree(&K.Us) ? FString() : FString(TEXT("Not from here, Captain."));
	}
	static FString WhyNoHelm(const FAsk& K)
	{
		const UStarshipMovementComponent* M = K.Us.Movement;
		return !M ? FString(TEXT("She has no helm to answer.")) : M->bLanded ? FString(TEXT("We're on the ground, Captain.")) : FString();
	}
	static FString WhyNoCourse(const FAsk& K)
	{
		if (!K.Hud || !K.Of) { return TEXT("For where, Captain?"); }
		return K.Hud->GetNavObjects().ContainsByPredicate([&](const FNavObject& O) { return O.Actor == K.Of; }) ? FString() : FString(TEXT("It isn't on the charts, Captain."));
	}
	static FString WhyNoHail(const FAsk& K, int32 What)
	{
		const UShipConductComponent* C = Mind(K.Of);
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

	/** The name that a thing's record goes by: a ship's own, whatever she is called till it is made. */
	static FString RecordName(const FAsk& K)
	{
		if (const ASpaceVessel* V = Cast<ASpaceVessel>(K.Of)) { return V->GetDisplayName(); }
		if (const ASpaceTarget* T = Cast<ASpaceTarget>(K.Of)) { return T->GetDisplayName(); }
		if (K.Hud) { if (const FNavObject* O = K.Hud->GetNavObjects().FindByPredicate([&](const FNavObject& X) { return X.Actor == K.Of; })) { return O->Label; } }
		return K.Of ? K.Of->GetActorNameOrLabel() : FString();
	}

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
			[](const FAsk& K, FString& Reply) { K.Us.Weapons->LockedTarget = K.Of; Reply = FString::Printf(TEXT("Target locked: %s."), *K.The()); return true; });
		auto Locked = [](const FAsk& K, FString& Reply) { const AActor* A = K.Us.Weapons->LockedTarget; Reply = A ? FString::Printf(TEXT("Target locked: %s."), *Named(K.Us, A)) : FString(TEXT("No targets in range.")); return A != nullptr; };
		const FSay Armed = [](const FAsk& K) { return K.Us.Weapons ? FString() : FString(TEXT("We carry no weapons, Captain.")); };
		Add(TEXT("target.next"), Tac, TEXT("Next target"), T(TEXT("Next target")), Armed, [Locked](const FAsk& K, FString& Reply) { K.Us.Weapons->CycleTarget(); return Locked(K, Reply); });
		Add(TEXT("target.nearest"), Tac, TEXT("Lock on the nearest"), T(TEXT("Lock on the nearest")), Armed, [Locked](const FAsk& K, FString& Reply) { K.Us.Weapons->LockNearest(); return Locked(K, Reply); });
		Add(TEXT("target.clear"), Tac, TEXT("Release the lock"), T(TEXT("Release the lock")), [](const FAsk& K) { return K.Us.Weapons && K.Us.Weapons->LockedTarget ? FString() : FString(TEXT("Nothing is locked, Captain.")); },
			[](const FAsk& K, FString& Reply) { K.Us.Weapons->ClearTarget(); Reply = TEXT("Weapons released."); return true; });
		Add(TEXT("weapons.phasers"), Tac, TEXT("Fire phasers"), T(TEXT("Fire phasers")),
			[](const FAsk& K)
			{
				const FString No = WhyNoFire(K); if (!No.IsEmpty()) { return No; }
				const AActor* At = K.Of ? K.Of : K.Us.Weapons->LockedTarget.Get(); if (!At) { return FString(TEXT("Fire at what, Captain? Nothing is locked.")); }
				const double Off = UContactWatchComponent::RangeCm(&K.Us, At);
				return Off > K.Us.Weapons->PhaserRange ? FString::Printf(TEXT("Out of phaser range, Captain: %s, and they reach %.0f km."), *SlonkWatch::SayRange(Off), K.Us.Weapons->PhaserRange / 1.0e5)
					: K.Us.Weapons->GetPhaserEnergy() <= 0.02f ? FString(TEXT("The banks are empty, Captain.")) : FString();
			},
			[](const FAsk& K, FString& Reply) { if (K.Of) { K.Us.Weapons->LockedTarget = K.Of; } K.Us.Weapons->FirePhasersFor(3.f); Reply = TEXT("Firing phasers."); return K.Us.Weapons->IsFiringPhasers(); });
		Add(TEXT("weapons.torpedo"), Tac, TEXT("Fire a torpedo"), T(TEXT("Fire a torpedo")),
			[](const FAsk& K)
			{
				const FString No = WhyNoFire(K); if (!No.IsEmpty()) { return No; }
				const UStarshipWeaponsComponent& W = *K.Us.Weapons;
				return !W.bUnlimitedTorpedoes && W.TorpedoesCarried <= 0 ? FString(TEXT("Magazine's empty, Captain.")) : W.GetTorpedoReadiness() < 1.f ? FString(TEXT("Tubes reloading.")) : FString();
			},
			// (Whatever else may be in the way of it has been said already.)
			[](const FAsk& K, FString& Reply) { if (K.Of) { K.Us.Weapons->LockedTarget = K.Of; } const bool bGone = K.Us.Weapons->FireTorpedo(); if (bGone) { Reply = TEXT("Torpedo away."); } return bGone; });
		Add(TEXT("weapons.cease"), Tac, TEXT("Cease fire"), T(TEXT("Cease fire")), Armed, [](const FAsk& K, FString& Reply) { K.Us.Weapons->StopPhasers(); Reply = TEXT("Holding fire."); return true; });

		// ---- What is said to other ships, and asked of them.
		Add(TEXT("hail.open"), Ops, TEXT("Hail"), [](const FAsk& K) { return FString::Printf(TEXT("Hail %s"), *K.The()); }, [](const FAsk& K) { return WhyNoHail(K, -1); },
			[](const FAsk& K, FString& Reply) { if (K.Hud) { K.Hud->OnChannel = K.Of; K.Hud->PickTab(ECornerTab::Comms); } Reply = TEXT("Hailing frequencies open, Captain."); return true; });
		Add(TEXT("hail.say"), Ops, TEXT("Say it"), [](const FAsk& K) { const UShipConductComponent* C = Mind(K.Of); return C ? SlonkMind::HailText((SlonkMind::EHail)(int32)K.Order.A, C->GetMind().GetMood()) : FString(TEXT("Say it")); },
			[](const FAsk& K) { return WhyNoHail(K, FMath::Clamp((int32)K.Order.A, 0, (int32)SlonkMind::EHail::Count - 1)); },
			[](const FAsk& K, FString&) { UShipConductComponent::HailFrom(K.Us, *Mind(K.Of), (SlonkMind::EHail)(int32)K.Order.A); return true; });   // (taken or not, it has been said, and she answers for herself)
		Add(TEXT("help.call"), Ops, TEXT("Call for help"), T(TEXT("Call for help")), [](const FAsk& K) { return UFleetCompanyComponent::Of(&K.Us) ? FString() : FString(TEXT("There's nobody to call, Captain.")); },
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
				if (K.Us.Scanner->IsBusy() && K.Us.Scanner->GetTarget() == K.Of) { return FString(TEXT("We're scanning it now, Captain.")); }
				if (!K.Us.Scanner->InRange(K.Of, Kind, Off, Reach)) { return SlonkCloak::CanTrack(K.Of) ? FString::Printf(TEXT("Out of sensor range, Captain. We'd need to be within %s."), *SlonkWatch::SayRange(Reach)) : FString(TEXT("It's too faint for a scan, Captain.")); }
				return FString();
			},
			[](const FAsk& K, FString& Reply)
			{
				FString No; const bool bOn = K.Of ? K.Us.Scanner->BeginScan(K.Of, RecordName(K), No) : K.Us.Scanner->BeginSurfaceSurvey(Cast<APlanetBody>(K.Us.Movement->GroundBody.Get()), No);
				Reply = bOn ? FString(TEXT("Scanning.")) : Capital(No) + TEXT("."); return bOn;
			});
		Add(TEXT("scan.stop"), Sci, TEXT("Stop the scan"), T(TEXT("Stop the scan")), [](const FAsk& K) { return K.Us.Scanner && K.Us.Scanner->IsBusy() ? FString() : FString(TEXT("There's no scan running, Captain.")); }, [](const FAsk& K, FString&) { K.Us.Scanner->Cancel(); return true; });
		Add(TEXT("scan.sweep"), Sci, TEXT("Sweep"), T(TEXT("Sweep with the sensors")), [](const FAsk& K) { return !K.Us.Scanner ? FString(TEXT("We've nothing to sweep with.")) : K.Us.Scanner->SweepSecondsLeft() > 0.f ? FString::Printf(TEXT("The array is still recovering, Captain. %d seconds."), FMath::CeilToInt(K.Us.Scanner->SweepSecondsLeft())) : K.AtWarp() ? FString(TEXT("No sweep at warp, Captain.")) : FString(); },
			[](const FAsk& K, FString&) { K.Us.SensorSweep(); return true; });
		Add(TEXT("probe.send"), Sci, TEXT("Send a probe"), T(TEXT("Send a probe")), [](const FAsk& K) { const USnareComponent* S = USnareComponent::Of(&K.Us); return !S ? FString(TEXT("We carry no probes.")) : S->HasProbeOut() ? FString(TEXT("There's one out already, Captain.")) : S->ProbeText().IsEmpty() ? FString(TEXT("There's nowhere to send it, Captain.")) : FString(); },
			[](const FAsk& K, FString&) { return USnareComponent::Of(&K.Us)->SendProbe(); });
		Add(TEXT("tractor.on"), Ops, TEXT("Tractor beam"), [](const FAsk& K) { return FString::Printf(TEXT("Tractor beam on %s"), *K.The()); },
			[](const FAsk& K)
			{
				if (!K.Us.TractorBeam) { return FString(TEXT("We've no tractor beam.")); }
				if (!K.Of || K.Of->IsA<ASpaceStation>() || !K.Us.TractorBeam->CanHold(K.Of)) { return FString(TEXT("The beam won't hold that, Captain.")); }
				return FVector::Dist(K.Of->GetActorLocation(), K.Us.GetActorLocation()) > K.Us.TractorBeam->MaxRangeCm ? FString::Printf(TEXT("Out of reach of the beam, Captain. It holds to %s."), *SlonkWatch::SayRange(K.Us.TractorBeam->MaxRangeCm)) : FString();
			},
			[](const FAsk& K, FString& Reply) { const bool bOn = K.Us.TractorBeam->Engage(K.Of); Reply = bOn ? TEXT("Tractor beam engaged.") : TEXT("The beam won't hold it, Captain."); return bOn; });
		Add(TEXT("tractor.off"), Ops, TEXT("Release the tractor beam"), T(TEXT("Release the tractor beam")), [](const FAsk& K) { return K.Us.TractorBeam && K.Us.TractorBeam->IsBeamActive() ? FString() : FString(TEXT("The beam's on nothing, Captain.")); }, [](const FAsk& K, FString& Reply) { K.Us.TractorBeam->Release(); Reply = TEXT("Released."); return true; });

		// ---- Courses and orbits.
		Add(TEXT("course.lay"), Helm, TEXT("Lay in a course"), [](const FAsk& K) { return FString::Printf(TEXT("Lay in a course for %s"), *K.The()); },
			[](const FAsk& K) { const FString No = WhyNoCourse(K); return !No.IsEmpty() ? No : K.Hud->NavTarget == K.Of ? FString(TEXT("It's laid in, Captain.")) : FString(); },
			[](const FAsk& K, FString& Reply) { const bool bIn = K.Hud->SetNavTargetActor(K.Of); Reply = bIn ? FString::Printf(TEXT("Course laid in for %s."), *K.The()) : FString(TEXT("It isn't on the charts, Captain.")); return bIn; });
		Add(TEXT("course.go"), Helm, TEXT("Take us there"), [](const FAsk& K) { return FString::Printf(TEXT("Take us to %s"), *K.The()); },
			[](const FAsk& K) { const FString No = WhyNoHelm(K); return !No.IsEmpty() ? No : WhyNoCourse(K); },
			[](const FAsk& K, FString& Reply)
			{
				if (!K.Hud->SetNavTargetActor(K.Of)) { Reply = TEXT("It isn't on the charts, Captain."); return false; }
				if (K.Us.AutopilotState != 0) { K.Us.SetAutopilot(0, 0.0, 0.f); }
				K.Us.BelayComeAbout(); K.Us.SetOrbitHold(false); K.Us.ToggleAutopilot(); Reply = FString::Printf(TEXT("Aye, making for %s."), *K.The()); return K.Us.AutopilotState != 0;
			});
		Add(TEXT("course.engage"), Helm, TEXT("Engage"), T(TEXT("Engage")),
			[](const FAsk& K) { const FString No = WhyNoHelm(K); return !No.IsEmpty() ? No : !K.Hud || !K.Hud->NavTarget.IsValid() ? FString(TEXT("No course is laid in, Captain.")) : K.Us.AutopilotState != 0 ? FString(TEXT("We're under way, Captain.")) : FString(); },
			[](const FAsk& K, FString& Reply) { K.Us.BelayComeAbout(); K.Us.SetOrbitHold(false); K.Us.ToggleAutopilot(); Reply = FString::Printf(TEXT("Aye, making for %s."), *Named(K.Us, K.Hud->NavTarget.Get())); return K.Us.AutopilotState != 0; });
		Add(TEXT("course.clear"), Helm, TEXT("Clear the course"), T(TEXT("Clear the course")), [](const FAsk& K) { return K.Hud && K.Hud->NavTarget.IsValid() ? FString() : FString(TEXT("No course is laid in, Captain.")); },
			[](const FAsk& K, FString& Reply) { if (K.Us.AutopilotState != 0) { K.Us.SetAutopilot(0, 0.0, 0.f); } K.Hud->ClearNavTarget(); Reply = TEXT("Course cleared."); return true; });
		Add(TEXT("orbit.hold"), Helm, TEXT("Hold orbit"), [](const FAsk& K) { return !K.Of ? FString(TEXT("Hold orbit")) : IsVessel(K.Of) ? FString::Printf(TEXT("Keep station on %s"), *K.The()) : FString::Printf(TEXT("Hold orbit round %s"), *K.The()); },
			[](const FAsk& K)
			{
				const FString No = WhyNoHelm(K); if (!No.IsEmpty()) { return No; }
				if (K.AtWarp()) { return FString(TEXT("Not at warp, Captain.")); }
				if (K.Us.Movement->bOrbitHold && (!K.Of || K.Us.Movement->OrbitBody == K.Of)) { return FString(TEXT("We're holding, Captain.")); }
				if (!K.Of) { return FString(); }
				// (Named, it is to be somewhere near: from the far side of the system the hold would be a course and no orbit.)
				const double Off = UContactWatchComponent::RangeCm(&K.Us, K.Of); const APlanetBody* World = Cast<APlanetBody>(K.Of);
				return Off > (World ? World->GetRadiusCm() * 20.0 : 5.0e7) ? FString(TEXT("We're too far off, Captain. Shall I lay in a course?")) : WhyNoCourse(K);
			},
			[](const FAsk& K, FString& Reply)
			{
				if (K.Us.AutopilotState != 0) { K.Us.SetAutopilot(0, 0.0, 0.f); }
				K.Us.BelayComeAbout();
				// (The hold is on what the course is laid for, and that is the captain's: put back when it is on something else.)
				const TWeakObjectPtr<AActor> Was = K.Hud ? K.Hud->NavTarget : nullptr;
				if (K.Of && K.Hud) { K.Hud->SetNavTargetActor(K.Of); }
				K.Us.SetOrbitHold(false); K.Us.SetOrbitHold(true);
				if (K.Hud && Was.IsValid()) { K.Hud->NavTarget = Was; }
				const bool bOn = K.Us.Movement->bOrbitHold; Reply = !bOn ? FString(TEXT("Not from here, Captain. We're too far off.")) : IsVessel(K.Of) ? FString::Printf(TEXT("Aye, keeping station on %s."), *K.The()) : FString(TEXT("Standard orbit, aye.")); return bOn;
			});
		Add(TEXT("orbit.leave"), Helm, TEXT("Break orbit"), T(TEXT("Break orbit")), [](const FAsk& K) { return K.Us.Movement && K.Us.Movement->bOrbitHold ? FString() : FString(TEXT("We're in no orbit, Captain.")); }, [](const FAsk& K, FString& Reply) { K.Us.SetOrbitHold(false); Reply = TEXT("Breaking orbit, aye."); return true; });

		// ---- The helm: where her head is.
		auto Turn = [](const FAsk& K, const FVector& To, const FString& Goal, AActor* On = nullptr) { K.Us.SteerTo(To, Goal, On); return K.Us.IsComingAbout(); };
		Add(TEXT("helm.to"), Helm, TEXT("Come to"), [](const FAsk& K) { return TEXT("Come to ") + SayHeading(FRotator(K.Order.B > 180.0 ? K.Order.B - 360.0 : K.Order.B, K.Order.A, 0.0).Vector()); },
			[](const FAsk& K) { const FString No = WhyNoHelm(K); return !No.IsEmpty() ? No : K.Order.A < 0.0 || K.Order.A > 360.0 || (K.Order.B > 90.0 && K.Order.B < 270.0) || K.Order.B > 360.0 ? FString(TEXT("There's no such heading, Captain.")) : FString(); },
			[Turn](const FAsk& K, FString& Reply)
			{
				const FVector To = FRotator(K.Order.B > 180.0 ? K.Order.B - 360.0 : K.Order.B, K.Order.A, 0.0).Vector(), Local = K.Us.GetActorTransform().InverseTransformVectorNoScale(To);
				K.Us.LastTurn = FVector2D(0.0, Local.Y < 0.0 ? -10.0 : 10.0); Reply = FString::Printf(TEXT("Aye, coming to %s."), *SayHeading(To)); return Turn(K, To, SayHeading(To));
			});
		Add(TEXT("helm.turn"), Helm, TEXT("Come round"), [](const FAsk& K) { return Capital(SayTurn(K.Order.A, K.Order.B)); }, WhyNoHelm,
			[Turn](const FAsk& K, FString& Reply)
			{
				const FVector To = K.Us.HeadingOff(K.Us.GetActorForwardVector(), FVector2D(K.Order.A, K.Order.B)); K.Us.LastTurn = FVector2D(K.Order.A, K.Order.B);
				Reply = FString::Printf(TEXT("%s, aye."), *Capital(SayTurn(K.Order.A, K.Order.B))); return Turn(K, To, SayHeading(To));
			});
		// (More of the last, from where she is being brought to: a quarter of it, or five degrees.)
		auto More = [Turn](const FAsk& K, double Sign, FString& Reply)
		{
			const FVector2D Was = K.Us.LastTurn; const double Size = Was.Size(), By = FMath::Clamp(Size * 0.25, 5.0, 20.0) * Sign;
			const FVector2D Of = Was / Size * By; const FVector To = K.Us.HeadingOff(K.Us.HeadingFor(), Of);
			Reply = FString::Printf(TEXT("%s, aye."), *Capital(SayTurn(Of.X, Of.Y))); return Turn(K, To, SayHeading(To));
		};
		const FSay Turned = [](const FAsk& K) { const FString No = WhyNoHelm(K); return !No.IsEmpty() ? No : K.Us.LastTurn.IsNearlyZero() ? FString(TEXT("More of what, Captain?")) : FString(); };
		Add(TEXT("helm.more"), Helm, TEXT("A little more"), T(TEXT("A little more")), Turned, [More](const FAsk& K, FString& Reply) { return More(K, 1.0, Reply); });
		Add(TEXT("helm.less"), Helm, TEXT("A little less"), T(TEXT("A little less")), Turned, [More](const FAsk& K, FString& Reply) { return More(K, -1.0, Reply); });
		Add(TEXT("helm.about"), Helm, TEXT("Bring her about"), T(TEXT("Bring her about")), WhyNoHelm, [Turn](const FAsk& K, FString& Reply) { const FVector To = -K.Us.GetActorForwardVector(); K.Us.LastTurn = FVector2D(0.0, 10.0); Reply = TEXT("Coming about, aye."); return Turn(K, To, SayHeading(To)); });
		Add(TEXT("helm.nose"), Helm, TEXT("Put our nose on it"), [](const FAsk& K) { return FString::Printf(TEXT("Put our nose on %s"), *K.The()); },
			[](const FAsk& K) { const FString No = WhyNoHelm(K); return !No.IsEmpty() ? No : !K.Of || !SlonkCloak::CanTrack(K.Of) ? FString(TEXT("On what, Captain?")) : K.Us.GetNoseOn() == K.Of ? FString(TEXT("We're on it, Captain.")) : FString(); },
			[Turn](const FAsk& K, FString& Reply) { Reply = FString::Printf(TEXT("Aye, nose on %s."), *K.The()); return Turn(K, K.Of->GetActorLocation() - K.Us.GetActorLocation(), K.The(), K.Of); });
		Add(TEXT("helm.dir"), Helm, TEXT("Turn there"), T(TEXT("Turn there")), [](const FAsk& K) { const FString No = WhyNoHelm(K); return !No.IsEmpty() ? No : K.Order.Dir.IsNearlyZero() ? FString(TEXT("Where, Captain?")) : FString(); }, [Turn](const FAsk& K, FString& Reply) { Reply = FString::Printf(TEXT("Aye, coming to %s."), *SayHeading(K.Order.Dir)); return Turn(K, K.Order.Dir, FString()); });
		Add(TEXT("helm.steady"), Helm, TEXT("Steady as she goes"), T(TEXT("Steady as she goes")), WhyNoHelm, [](const FAsk& K, FString& Reply) { K.Us.BelayComeAbout(); if (K.Us.AutopilotState != 0) { K.Us.SetAutopilot(0, 0.0, 0.f); } Reply = FString::Printf(TEXT("Steady on %s."), *SayHeading(K.Us.GetActorForwardVector())); return true; });
		Add(TEXT("helm.belay"), Helm, TEXT("Belay that"), T(TEXT("Belay that")), [](const FAsk& K) { return K.Us.IsComingAbout() || K.Us.AutopilotState != 0 ? FString() : FString(TEXT("Belay what, Captain?")); },
			[](const FAsk& K, FString& Reply) { K.Us.BelayComeAbout(); if (K.Us.AutopilotState != 0) { K.Us.SetAutopilot(0, 0.0, 0.f); } Reply = TEXT("Belayed. Steady as she goes."); return true; });

		// ---- And her way.
		Add(TEXT("helm.impulse"), Helm, TEXT("Ahead"), [](const FAsk& K) { return TEXT("Ahead ") + SayShare(K.Order.A); }, [](const FAsk& K) { return K.Us.Movement ? FString() : FString(TEXT("She has no helm to answer.")); },
			[](const FAsk& K, FString& Reply)
			{
				if (K.Us.AutopilotState != 0) { K.Us.SetAutopilot(0, 0.0, 0.f); }
				if (K.AtWarp()) { K.Us.WarpDrive->DisengageWarp(); }
				K.Us.Movement->SetThrottle(FMath::Clamp(K.Order.A, 0.0, 1.0)); Reply = FString::Printf(TEXT("Ahead %s, aye."), *SayShare(K.Order.A)); return true;
			});
		Add(TEXT("helm.stop"), Helm, TEXT("All stop"), T(TEXT("All stop")), [](const FAsk& K) { return K.Us.Movement ? FString() : FString(TEXT("She has no helm to answer.")); }, [](const FAsk& K, FString& Reply) { K.Us.AllStop(); Reply = TEXT("All stop, aye."); return true; });
		Add(TEXT("helm.reverse"), Helm, TEXT("Back her off"), T(TEXT("Back her off")), [](const FAsk& K) { return !K.Us.Movement ? FString(TEXT("She has no helm to answer.")) : K.AtWarp() ? FString(TEXT("Not at warp, Captain.")) : FString(); },
			[](const FAsk& K, FString& Reply) { if (K.Us.AutopilotState != 0) { K.Us.SetAutopilot(0, 0.0, 0.f); } K.Us.Movement->SetThrottle(-K.Us.Movement->ReverseThrottleLimit); Reply = TEXT("Backing her off, aye."); return true; });
		auto Speed = [](const FAsk& K, double Sign, FString& Reply)
		{
			if (K.AtWarp()) { K.Us.WarpDrive->AdjustWarpFactor((float)Sign); Reply = FString::Printf(TEXT("Warp %.1f, aye."), K.Us.WarpDrive->WarpFactor); return true; }
			K.Us.Movement->AdjustThrottle(Sign * 0.1); const double Th = K.Us.Movement->Throttle; Reply = FMath::IsNearlyZero(Th, 0.01) ? FString(TEXT("All stop, aye.")) : Th < 0.0 ? FString(TEXT("Astern, aye.")) : FString::Printf(TEXT("Ahead %s, aye."), *SayShare(Th)); return true;
		};
		Add(TEXT("helm.faster"), Helm, TEXT("Faster"), T(TEXT("Faster")), WhyNoHelm, [Speed](const FAsk& K, FString& Reply) { return Speed(K, 1.0, Reply); });
		Add(TEXT("helm.slower"), Helm, TEXT("Slower"), T(TEXT("Slower")), WhyNoHelm, [Speed](const FAsk& K, FString& Reply) { return Speed(K, -1.0, Reply); });
		const FSay Warps = [](const FAsk& K) { const FString No = WhyNoHelm(K); return !No.IsEmpty() ? No : K.Us.WarpDrive && K.Us.WarpDrive->bEnabled ? FString() : FString(TEXT("She has no warp drive, Captain.")); };
		Add(TEXT("helm.warp"), Helm, TEXT("Warp"), [](const FAsk& K) { return FString::Printf(TEXT("Warp %.3g"), K.Order.A); }, [Warps](const FAsk& K) { const FString No = Warps(K); return !No.IsEmpty() ? No : K.Order.A < 1.0 ? FString(TEXT("That's no warp factor, Captain.")) : FString(); },
			[](const FAsk& K, FString& Reply)
			{
				if (K.Us.AutopilotState != 0) { K.Us.SetAutopilot(0, 0.0, 0.f); }
				K.Us.WarpDrive->SetWarpFactor((float)K.Order.A); if (!K.AtWarp()) { K.Us.WarpDrive->EngageWarp(); }
				Reply = FString::Printf(TEXT("Warp %.3g, aye."), K.Us.WarpDrive->WarpFactor); return K.AtWarp();
			});
		Add(TEXT("helm.warpon"), Helm, TEXT("Go to warp"), T(TEXT("Go to warp")), [Warps](const FAsk& K) { const FString No = Warps(K); return !No.IsEmpty() ? No : K.AtWarp() ? FString(TEXT("We're at warp, Captain.")) : FString(); },
			[](const FAsk& K, FString& Reply) { if (K.Us.AutopilotState != 0) { K.Us.SetAutopilot(0, 0.0, 0.f); } K.Us.WarpDrive->EngageWarp(); Reply = FString::Printf(TEXT("Warp %.3g, aye."), K.Us.WarpDrive->WarpFactor); return K.AtWarp(); });
		Add(TEXT("helm.warpoff"), Helm, TEXT("Drop out of warp"), T(TEXT("Drop out of warp")), [](const FAsk& K) { return K.AtWarp() ? FString() : FString(TEXT("We're on impulse, Captain.")); },
			[](const FAsk& K, FString& Reply) { if (K.Us.AutopilotState != 0) { K.Us.SetAutopilot(0, 0.0, 0.f); } K.Us.WarpDrive->DisengageWarp(); Reply = TEXT("Dropping to impulse, aye."); return true; });

		// ---- The ship herself: engineering says what it does.
		auto Sys = [](const FAsk& K) { return (EShipSystem)FMath::Clamp((int32)K.Order.A, 0, (int32)EShipSystem::Count - 1); };
		Add(TEXT("power.to"), Eng, TEXT("Power"), [Sys](const FAsk& K) { return FString::Printf(TEXT("More power to %s"), *UShipSystemsComponent::SystemName(Sys(K)).ToLower()); }, Crewed, [Sys](const FAsk& K, FString&) { K.Us.Systems->DivertPower(Sys(K)); return true; });
		Add(TEXT("power.even"), Eng, TEXT("Balance the power"), T(TEXT("Balance the power")), Crewed, [](const FAsk& K, FString&) { K.Us.Systems->BalancePower(); return true; });
		Add(TEXT("repair.first"), Eng, TEXT("Repair"), [Sys](const FAsk& K) { return FString::Printf(TEXT("Repair %s first"), *UShipSystemsComponent::SystemName(Sys(K)).ToLower()); }, Crewed, [Sys](const FAsk& K, FString&) { K.Us.Systems->SetRepairPriority(Sys(K)); return true; });
		Add(TEXT("repair.auto"), Eng, TEXT("Repair as you see fit"), T(TEXT("Repair as you see fit")), Crewed, [](const FAsk& K, FString&) { K.Us.Systems->SetRepairPriority(EShipSystem::Count); return true; });
		Add(TEXT("report"), Eng, TEXT("Report"), T(TEXT("Report")), Crewed, [](const FAsk& K, FString&) { FString No; return K.Us.Systems->HandleOrder({ TEXT("order"), TEXT("report") }, No); });
		Add(TEXT("resupply"), Eng, TEXT("Take on stores"), T(TEXT("Take on stores")), [Crewed](const FAsk& K) { FString No = Crewed(K); if (No.IsEmpty() && !K.Us.Systems->CanResupply(No) && No.IsEmpty()) { No = TEXT("Not here, Captain."); } return No; }, [](const FAsk& K, FString&) { return K.Us.Systems->BeginResupply(); });

		// ---- The clock, the view and the boards. (They answer for themselves.)
		Add(TEXT("clock.faster"), Ops, TEXT("Time faster"), T(TEXT("Time faster")), Free, [](const FAsk& K, FString&) { K.Us.StepTimeScale(1); return true; });
		Add(TEXT("clock.slower"), Ops, TEXT("Time slower"), T(TEXT("Time slower")), Free, [](const FAsk& K, FString&) { K.Us.StepTimeScale(-1); return true; });
		Add(TEXT("clock.one"), Ops, TEXT("Time as it is"), T(TEXT("Time as it is")), Free, [](const FAsk& K, FString&) { UGameClockSubsystem* C = UGameClockSubsystem::Get(&K.Us); if (C) { C->SetRequested(1.f); K.Us.StepTimeScale(0); } return C != nullptr; });
		Add(TEXT("view.next"), Ops, TEXT("Another view"), T(TEXT("Another view")), Free, [](const FAsk& K, FString&) { K.Us.CycleCameraMode(); return true; });
		Add(TEXT("view.reset"), Ops, TEXT("The view ahead"), T(TEXT("The view ahead")), Free, [](const FAsk& K, FString&) { K.Us.ResetCamera(); return true; });
		Add(TEXT("shuttle"), Ops, TEXT("The shuttle"), T(TEXT("The shuttle")), Free, [](const FAsk& K, FString&) { K.Us.ToggleShuttle(); return true; });
		Add(TEXT("show"), Ops, TEXT("Show"), [](const FAsk& K) { return FString(K.Order.A < 0.5 ? TEXT("Show the ") : TEXT("Show ")) + FString(SlonkCorner::TabName((ECornerTab)(int32)K.Order.A)).ToLower(); }, [](const FAsk& K) { return K.Hud ? FString() : FString(TEXT("There's no display here.")); },
			[](const FAsk& K, FString&) { K.Hud->PickTab((ECornerTab)FMath::Clamp((int32)K.Order.A, 0, (int32)ECornerTab::Count - 1)); return true; });
		Add(TEXT("board"), Ops, TEXT("Open"), [](const FAsk& K) { return FString::Printf(TEXT("Open the %s"), Boards[FMath::Clamp((int32)K.Order.A, 0, (int32)UE_ARRAY_COUNT(Boards) - 1)].Name); }, [](const FAsk& K) { return Interface(K.Us) ? FString() : FString(TEXT("There's no board here.")); },
			[](const FAsk& K, FString&) { Interface(K.Us)->TogglePanel(Boards[FMath::Clamp((int32)K.Order.A, 0, (int32)UE_ARRAY_COUNT(Boards) - 1)].Class()); return true; });
		Add(TEXT("board.close"), Ops, TEXT("Put it away"), T(TEXT("Put it away")), [](const FAsk& K) { const USlonkUIRoot* UI = Interface(K.Us); return UI && UI->IsMenuOpen() ? FString() : FString(TEXT("There's nothing to put away.")); }, [](const FAsk& K, FString&) { Interface(K.Us)->CloseAll(); return true; });
		return All;
	}

	static const TArray<FKind>& Kinds() { static const TArray<FKind> All = Make(); return All; }
	static const FKind* Find(FName Id) { return Kinds().FindByPredicate([Id](const FKind& K) { return K.Id == Id; }); }
	static FAsk Asked(AStarshipPawn& Us, const FOrder& O) { return FAsk{ Us, O, O.Of.Get(), Us.PlayerHUD() }; }

	TArray<FName> All() { TArray<FName> Out; for (const FKind& K : Kinds()) { Out.Add(K.Id); } return Out; }
	EStation Whose(const FOrder& O) { const FKind* K = Find(O.Id); return K ? K->To : EStation::Operations; }
	FString Say(AStarshipPawn& Us, const FOrder& O) { const FKind* K = Find(O.Id); return K ? K->Say(Asked(Us, O)) : FString(); }

	FString Short(AStarshipPawn& Us, const FOrder& O)
	{
		const FKind* K = Find(O.Id); if (!K) { return FString(); }
		// (What an order is of besides the thing is to be told with it.)
		if (O.Is(TEXT("orbit.hold")) && IsVessel(O.Of.Get())) { return TEXT("Keep station on her"); }
		if (O.Is(TEXT("helm.nose")) && IsVessel(O.Of.Get())) { return TEXT("Put our nose on her"); }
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
		FString Reply; const bool bDone = K->Do(Asked(Us, O), Reply);
		if (!Reply.IsEmpty() && (bAloud || !bDone)) { Answer(Us, K->To, Reply, bDone); }
		return bDone;
	}

	TArray<FOrder> About(AStarshipPawn& Us, AActor* Thing)
	{
		TArray<FOrder> Out;
		if (!Thing) { return Out; }
		const bool bLocked = Us.Weapons && Us.Weapons->LockedTarget == Thing, bShip = IsVessel(Thing);
		TArray<FOrder> Could;
		if (bShip)
		{
			Could = { FOrder(TEXT("hail.open"), Thing), FOrder(TEXT("scan.this"), Thing) };
			// (To fire on a ship is to have locked on her first: nobody is shot at by a slip of the hand.)
			if (bLocked) { Could.Append({ FOrder(TEXT("weapons.phasers"), Thing), FOrder(TEXT("weapons.torpedo"), Thing), FOrder(TEXT("target.clear")) }); }
			else if (!UFleetCompanyComponent::SideOf(&Us).Contains(Thing)) { Could.Add(FOrder(TEXT("target.this"), Thing)); }
		}
		else { Could.Add(FOrder(TEXT("scan.this"), Thing)); if (bLocked) { Could.Append({ FOrder(TEXT("weapons.phasers"), Thing), FOrder(TEXT("weapons.torpedo"), Thing), FOrder(TEXT("target.clear")) }); } else if (Thing->IsA<ASpaceTarget>()) { Could.Add(FOrder(TEXT("target.this"), Thing)); } }
		Could.Add(Us.TractorBeam && Us.TractorBeam->IsBeamActive() ? FOrder(TEXT("tractor.off")) : FOrder(TEXT("tractor.on"), Thing));
		const AStarshipHUD* H = Us.PlayerHUD();
		if (H && H->NavTarget == Thing) { Could.Append({ Us.AutopilotState != 0 ? FOrder(TEXT("helm.belay")) : FOrder(TEXT("course.engage")), FOrder(TEXT("course.clear")) }); }
		else { Could.Append({ FOrder(TEXT("course.go"), Thing), FOrder(TEXT("course.lay"), Thing) }); }
		if (Us.Movement && Us.Movement->bOrbitHold && Us.Movement->OrbitBody == Thing) { Could.Add(FOrder(TEXT("orbit.leave"))); } else if (bShip || Thing->IsA<APlanetBody>() || Thing->IsA<ASpaceStation>()) { Could.Add(FOrder(TEXT("orbit.hold"), Thing)); }
		Could.Add(FOrder(TEXT("helm.nose"), Thing));
		if (Thing->IsA<ASpaceStation>()) { Could.Add(FOrder(TEXT("resupply"))); }
		for (const FOrder& O : Could) { if (Why(Us, O).IsEmpty()) { Out.Add(O); } }
		return Out;
	}

	// ---------------------------------------------------------------------------------------------------------------------
	// The captain's words
	// ---------------------------------------------------------------------------------------------------------------------

	static int32 Digit(const FString& W)
	{
		static const TCHAR* const Names[] = { TEXT("zero"), TEXT("one"), TEXT("two"), TEXT("three"), TEXT("four"), TEXT("five"), TEXT("six"), TEXT("seven"), TEXT("eight"), TEXT("nine") };
		for (int32 i = 0; i < 10; ++i) { if (W == Names[i]) { return i; } }
		if (W == TEXT("oh")) { return 0; }
		if (W == TEXT("niner")) { return 9; }
		return W.Len() == 1 && FChar::IsDigit(W[0]) ? W[0] - TEXT('0') : -1;
	}
	static int32 Teen(const FString& W)
	{
		static const TCHAR* const Names[] = { TEXT("ten"), TEXT("eleven"), TEXT("twelve"), TEXT("thirteen"), TEXT("fourteen"), TEXT("fifteen"), TEXT("sixteen"), TEXT("seventeen"), TEXT("eighteen"), TEXT("nineteen") };
		for (int32 i = 0; i < 10; ++i) { if (W == Names[i]) { return 10 + i; } }
		return -1;
	}
	static int32 Tens(const FString& W)
	{
		static const TCHAR* const Names[] = { TEXT("twenty"), TEXT("thirty"), TEXT("forty"), TEXT("fifty"), TEXT("sixty"), TEXT("seventy"), TEXT("eighty"), TEXT("ninety") };
		for (int32 i = 0; i < 8; ++i) { if (W == Names[i]) { return 20 + 10 * i; } }
		return -1;
	}

	bool ReadNumber(const TArray<FString>& W, int32& At, double& Out)
	{
		auto Is = [&](int32 i, const TCHAR* What) { return W.IsValidIndex(i) && W[i] == What; };
		int32 i = At; double N = 0.0;
		if (!W.IsValidIndex(i)) { return false; }
		if (W[i].Len() > 1 && W[i].IsNumeric()) { N = FCString::Atod(*W[i]); ++i; }
		else if (Digit(W[i]) >= 0 && W.IsValidIndex(i + 1) && Digit(W[i + 1]) >= 0)
		{
			// Read out a figure at a time: "two one three".
			for (; W.IsValidIndex(i) && Digit(W[i]) >= 0; ++i) { N = N * 10.0 + Digit(W[i]); }
		}
		else
		{
			bool bAny = false;
			auto Under = [&](double& Sum)
			{
				if (!W.IsValidIndex(i)) { return false; }
				if (const int32 T = Tens(W[i]); T >= 0) { Sum += T; ++i; if (W.IsValidIndex(i) && Digit(W[i]) > 0) { Sum += Digit(W[i]); ++i; } return true; }
				if (const int32 T = Teen(W[i]); T >= 0) { Sum += T; ++i; return true; }
				if (const int32 D = Digit(W[i]); D >= 0) { Sum += D; ++i; return true; }
				return false;
			};
			bAny = Under(N);
			if (Is(i, TEXT("hundred"))) { N = (bAny ? N : 1.0) * 100.0; bAny = true; ++i; if (Is(i, TEXT("and"))) { ++i; } Under(N); }
			if (!bAny) { return false; }
		}
		if (Is(i, TEXT("point")) && W.IsValidIndex(i + 1) && Digit(W[i + 1]) >= 0) { ++i; for (double Place = 0.1; W.IsValidIndex(i) && Digit(W[i]) >= 0; ++i, Place *= 0.1) { N += Digit(W[i]) * Place; } }
		At = i; Out = N; return true;
	}

	/** In small letters, a space between words and at each end, nothing else in it but figures; and what is only manners left out. */
	static FString Plain(const FString& Said, bool bNames = false)
	{
		FString S;
		for (const TCHAR C : Said.ToLower()) { S += FChar::IsAlnum(C) || C == TEXT('%') ? FString(1, &C) : C == TEXT('.') || C == TEXT('\'') ? FString(1, &C) : FString(TEXT(" ")); }
		TArray<FString> W; S.ParseIntoArrayWS(W);
		FString Out = TEXT(" ");
		for (FString& X : W)
		{
			// (A point in a number stays, one at the end of a sentence goes, and "we're" is a word.)
			while (X.EndsWith(TEXT("."))) { X.LeftChopInline(1); }
			if (!X.IsNumeric()) { X.ReplaceInline(TEXT("."), TEXT("")); }
			X.ReplaceInline(TEXT("'"), TEXT(""));
			static const TCHAR* const Manners[] = { TEXT("please"), TEXT("captain"), TEXT("mister"), TEXT("mr"), TEXT("ensign"), TEXT("lieutenant"), TEXT("commander"), TEXT("the"), TEXT("a"), TEXT("an"), TEXT("our"), TEXT("us"), TEXT("now"), TEXT("helm"), TEXT("ok"), TEXT("okay"), TEXT("and") };
			bool bDrop = X.IsEmpty(); for (const TCHAR* M : Manners) { bDrop = bDrop || (!bNames ? X == M : X == M && X == TEXT("the")); }
			if (!bDrop) { Out += X + TEXT(" "); }
		}
		return Out;
	}

	AActor* Whom(AStarshipPawn& Us, const FString& Words)
	{
		AStarshipHUD* H = Us.PlayerHUD(); if (!H) { return nullptr; }
		const FString S = Plain(Words, true); const FVector Here = Us.GetActorLocation();
		// "contact three" is contact 3.
		FString Figures = TEXT(" "); { TArray<FString> W; S.ParseIntoArrayWS(W); for (int32 i = 0; i < W.Num();) { double N; int32 To = i; if (ReadNumber(W, To, N)) { Figures += FString::Printf(TEXT("%.0f "), N); i = To; } else { Figures += W[i++] + TEXT(" "); } } }
		auto Has = [](const FString& In, const TCHAR* Any) { TArray<FString> All; FString(Any).ParseIntoArray(All, TEXT("|")); for (const FString& X : All) { if (In.Contains(TEXT(" ") + X + TEXT(" "))) { return true; } } return false; };
		// By name, the longest that is there, and the nearest of those that share it.
		AActor* Best = nullptr; int32 BestLen = 0; double BestOff = TNumericLimits<double>::Max();
		for (const FNavObject& O : H->GetNavObjects(true))
		{
			if (!O.Actor) { continue; }
			FString Its = Plain(O.Label, true); for (const TCHAR* Letters : { TEXT(" uss "), TEXT(" ss ") }) { if (Its.StartsWith(Letters)) { Its = TEXT(" ") + Its.Mid(FCString::Strlen(Letters)); } }
			const double Off = FVector::DistSquared(O.Location, Here);
			if (Its.Len() > 2 && (S.Contains(Its) || Figures.Contains(Its)) && (Its.Len() > BestLen || (Its.Len() == BestLen && Off < BestOff))) { Best = O.Actor; BestLen = Its.Len(); BestOff = Off; }
		}
		if (Best) { return Best; }
		// By what it is, the nearest there is.
		auto Nearest = [&](TFunctionRef<bool(ENavObjectKind)> Of) { AActor* A = nullptr; double D = TNumericLimits<double>::Max(); for (const FNavObject& O : H->GetNavObjects()) { const double Off = FVector::DistSquared(O.Location, Here); if (O.Actor && Of(O.Kind) && Off < D) { D = Off; A = O.Actor; } } return A; };
		if (Has(S, TEXT("station|starbase|spacedock|outpost|dock"))) { return Nearest([](ENavObjectKind K) { return K == ENavObjectKind::Station; }); }
		if (Has(S, TEXT("moon"))) { return Nearest([](ENavObjectKind K) { return K == ENavObjectKind::Moon; }); }
		if (Has(S, TEXT("planet|world"))) { return Nearest([](ENavObjectKind K) { return K == ENavObjectKind::Planet; }); }
		if (Has(S, TEXT("star|sun"))) { return Nearest([](ENavObjectKind K) { return K == ENavObjectKind::Star; }); }
		if (Has(S, TEXT("nebula"))) { return Nearest([](ENavObjectKind K) { return K == ENavObjectKind::Nebula; }); }
		if (Has(S, TEXT("enemy|hostile|attacker"))) { AActor* Foe = nullptr; if (Us.Watch) { Us.Watch->Threat(&Foe); } return Foe ? Foe : Nearest([](ENavObjectKind K) { return K == ENavObjectKind::Hostile; }); }
		// Or what we have been about all along.
		if (Has(S, TEXT("her|them|him|it|that|target|ship|vessel|contact")))
		{
			if (Us.Weapons && Us.Weapons->LockedTarget) { return Us.Weapons->LockedTarget; }
			if (H->OnChannel.IsValid()) { return H->OnChannel.Get(); }
			if (H->NavTarget.IsValid()) { return H->NavTarget.Get(); }
			return Nearest([](ENavObjectKind K) { return K == ENavObjectKind::Ship || K == ENavObjectKind::Stranger || K == ENavObjectKind::Hostile; });
		}
		return nullptr;
	}

	bool Read(AStarshipPawn& Us, const FString& Said, FOrder& Out)
	{
		const FString S = Plain(Said);
		TArray<FString> W; S.ParseIntoArrayWS(W);
		if (W.Num() == 0) { return false; }
		auto Has = [&](const TCHAR* Any) { TArray<FString> All; FString(Any).ParseIntoArray(All, TEXT("|")); for (const FString& X : All) { if (S.Contains(TEXT(" ") + X + TEXT(" "))) { return true; } } return false; };
		auto Is = [&](const TCHAR* Any) { TArray<FString> All; FString(Any).ParseIntoArray(All, TEXT("|")); for (const FString& X : All) { if (S == TEXT(" ") + X + TEXT(" ")) { return true; } } return false; };
		auto Take = [&](const TCHAR* Id, AActor* Of = nullptr, double A = 0.0, double B = 0.0) { Out = FOrder(Id, Of, A, B); return true; };
		// The first number after any of these words (or the first of all).
		auto Number = [&](const TCHAR* After, double& N, int32* End = nullptr)
		{
			TArray<FString> All; if (After) { FString(After).ParseIntoArray(All, TEXT("|")); }
			bool bOn = All.Num() == 0;
			for (int32 i = 0; i < W.Num(); ++i) { if (bOn) { int32 To = i; if (ReadNumber(W, To, N)) { if (End) { *End = To; } return true; } } bOn = bOn || All.Contains(W[i]); }
			return false;
		};
		auto System = [&](EShipSystem& Sys) { for (const FString& X : W) { if (X.Len() > 3 && UShipSystemsComponent::ParseSystem(X, Sys)) { return true; } } return false; };
		auto Side = [&]() { return Has(TEXT("forward|fore|front|bow")) ? 0 : Has(TEXT("aft|rear|stern")) ? 1 : Has(TEXT("port|left")) ? 2 : Has(TEXT("starboard|right")) ? 3 : -1; };
		const bool bWay = Has(TEXT("port|starboard|left|right|up|down"));
		double N = 0.0; EShipSystem Sys;

		// (A question is not an order.)
		for (const TCHAR* Q : { TEXT("what"), TEXT("whats"), TEXT("why"), TEXT("who"), TEXT("how"), TEXT("when"), TEXT("where"), TEXT("is"), TEXT("are") }) { if (W[0] == Q) { return false; } }

		if (Has(TEXT("belay|as you were|cancel that|belay that"))) { return Take(TEXT("helm.belay")); }

		// What another ship is to be told is for her, and never an order to ourselves: "stand down" is one thing, and "tell her to
		// stand down" another.
		{
			AStarshipHUD* H = Us.PlayerHUD(); UShipConductComponent* Line = SlonkCorner::Channel(Us);
			auto Put = [&](UShipConductComponent& Her, SlonkMind::EHail What) { return Take(TEXT("hail.say"), Her.GetOwner(), (int32)What); };
			// (As it stands on the display, to whoever is on the channel.)
			if (Line) { for (int32 h = 0; h < (int32)SlonkMind::EHail::Count; ++h) { if (S == Plain(SlonkMind::HailText((SlonkMind::EHail)h, Line->GetMind().GetMood()))) { return Put(*Line, (SlonkMind::EHail)h); } } }
			auto Any = [](const FString& X, const TCHAR* Of) { TArray<FString> All; FString(Of).ParseIntoArray(All, TEXT("|")); return All.Contains(X); };
			int32 To = INDEX_NONE;
			for (int32 i = 0; i < W.Num() && To == INDEX_NONE; ++i) { if (Any(W[i], TEXT("tell|ask|order|signal|inform")) && W.IsValidIndex(i + 1) && (i == 0 ? W[1] != TEXT("for") : Any(W[i + 1], TEXT("her|him|them|that")))) { To = i + 1; } }
			if (To != INDEX_NONE)
			{
				// Whom: the words up to what she is to be told.
				FString Who; for (int32 i = To; i < W.Num() && !Any(W[i], TEXT("to|that|we|were|well|what|if")); ++i) { Who += W[i] + TEXT(" "); }
				// (The helm is spoken to by leaving it out: "tell the helm to" has come down to "tell to".)
				const bool bOurs = Any(W[To], TEXT("to|conn|navigation|engineering|engine|tactical|weapons|science|sickbay|security|operations|ops|crew|everyone|all|bridge|shuttle|shuttlebay|starfleet")) || (W[To - 1] == TEXT("order") && !Whom(Us, Who));
				if (!bOurs)
				{
					const bool bPronoun = Any(W[To], TEXT("her|him|them")); AActor* Her = bPronoun && Line ? Line->GetOwner() : Whom(Us, Who); UShipConductComponent* C = Mind(Her);
					// (A people named, "the Klingons": whoever is on the channel.)
					if (!Her && W[To] != TEXT("me")) { C = Line; Her = Line ? Line->GetOwner() : nullptr; }
					if (!C) { return false; }
					const UFleetCompanyComponent* Company = UFleetCompanyComponent::Of(&Us);
					if (Has(TEXT("join"))) { return Take(TEXT("company.ask"), Her); }
					if (Company && Company->Find(Her))
					{
						auto Tell = [&](SlonkAid::EOrder O) { return Take(TEXT("company.order"), Her, (int32)O); };
						if (Has(TEXT("cover|protect"))) { return Tell(SlonkAid::EOrder::Cover); }
						if (Has(TEXT("attack|open fire|fire on|engage"))) { return Tell(SlonkAid::EOrder::Attack); }
						if (Has(TEXT("go back|go home|return to|stand down|dismissed"))) { return Tell(SlonkAid::EOrder::Go); }
						if (Has(TEXT("stay with|keep with|keep by|form up|follow|escort|come with"))) { return Tell(SlonkAid::EOrder::WithUs); }
						if (Has(TEXT("hold|wait|stay"))) { return Tell(SlonkAid::EOrder::Hold); }
						return false;
					}
					if (Has(TEXT("we know what this is|we know who|its trap|it is trap|come out"))) { return Take(TEXT("dark.accuse"), Her); }
					if (Has(TEXT("only her would know|only her knows|only she would know|only she knows|prove it|prove who|prove herself"))) { return Take(TEXT("dark.prove"), Her); }
					if (Has(TEXT("we surrender|we give up|we give in|we strike|we yield"))) { return Put(*C, SlonkMind::EHail::Strike); }
					if (Has(TEXT("we are leaving|were leaving|we are going|were going|we shall go|we will go|well go|we shall leave|we will leave|well leave|we are withdrawing|were withdrawing|let go|let pass"))) { return Put(*C, SlonkMind::EHail::Withdraw); }
					if (Has(TEXT("stand down|surrender|give up|give in|yield|strike|stand aside|heave to|drop her shields|lower her shields|drop their shields|lower their shields"))) { return Put(*C, SlonkMind::EHail::StandDown); }
					if (Has(TEXT("cease fire|hold fire|hold her fire|hold their fire|stop firing|stop shooting|talk|no harm|peace|truce|friends|parley"))) { return Put(*C, SlonkMind::EHail::Peace); }
					if (Has(TEXT("good day|good morning|good evening|hello|greetings|regards|welcome"))) { return Put(*C, SlonkMind::EHail::Greet); }
					return false;
				}
			}
		}

		// The alert, the shields and the power.
		if (Has(TEXT("condition green|green alert|stand down|cancel alert|cancel red alert|cancel yellow alert|secure from red alert|secure from yellow alert|secure from battle stations"))) { return Take(TEXT("alert.green")); }
		if (Has(TEXT("red alert|battle stations|condition red"))) { return Take(TEXT("alert.red")); }
		if (Has(TEXT("yellow alert|condition yellow"))) { return Take(TEXT("alert.yellow")); }
		if (Has(TEXT("power")) && !Has(TEXT("impulse power")) && !Has(TEXT("full power ahead")))
		{
			if (Has(TEXT("balance|even|normal|equal"))) { return Take(TEXT("power.even")); }
			if (System(Sys)) { return Take(TEXT("power.to"), nullptr, (int32)Sys); }
		}
		if (Has(TEXT("shield|shields")) && !Has(TEXT("repair|fix|mend")))
		{
			if (Has(TEXT("even|balance|equal"))) { return Take(TEXT("shields.even")); }
			if (Has(TEXT("reinforce|strengthen|double")) && Side() >= 0) { return Take(TEXT("shields.reinforce"), nullptr, Side()); }
			if (Has(TEXT("raise|up|on"))) { return Take(TEXT("shields.up")); }
			if (Has(TEXT("lower|down|drop|off"))) { return Take(TEXT("shields.down")); }
			if (Side() >= 0) { return Take(TEXT("shields.reinforce"), nullptr, Side()); }
			return false;
		}
		if (Has(TEXT("repair|fix|mend"))) { return System(Sys) ? Take(TEXT("repair.first"), nullptr, (int32)Sys) : Take(TEXT("repair.auto")); }
		if (Has(TEXT("report"))) { return Take(TEXT("report")); }
		if (Has(TEXT("resupply|take on stores|take on supplies"))) { return Take(TEXT("resupply")); }

		// Weapons.
		if (Has(TEXT("cease fire|cease firing|hold fire|hold your fire|stop firing"))) { return Take(TEXT("weapons.cease")); }
		if (Has(TEXT("fire")) || Is(TEXT("torpedoes away|torpedo away")))
		{
			AActor* At = Whom(Us, Said);
			return Take(Has(TEXT("torpedo|torpedoes|photon|photons")) ? TEXT("weapons.torpedo") : TEXT("weapons.phasers"), At);
		}
		if (Has(TEXT("tractor")))
		{
			if (Has(TEXT("release|off|disengage|drop|stop|cut"))) { return Take(TEXT("tractor.off")); }
			return Take(TEXT("tractor.on"), Whom(Us, Said.Replace(TEXT("tractor beam"), TEXT(""), ESearchCase::IgnoreCase)) ? Whom(Us, Said) : Whom(Us, TEXT("her")));
		}
		if (Has(TEXT("release lock|clear target|release target|drop target|unlock|release weapons lock|drop lock"))) { return Take(TEXT("target.clear")); }
		if (Has(TEXT("next target"))) { return Take(TEXT("target.next")); }
		if (Has(TEXT("nearest target|target nearest|lock on nearest|lock nearest"))) { return Take(TEXT("target.nearest")); }
		if (Has(TEXT("target|lock|lock on|lock weapons|lock phasers")) && !Has(TEXT("course"))) { AActor* On = Whom(Us, Said); return On ? Take(TEXT("target.this"), On) : Take(TEXT("target.nearest")); }

		// Other ships, and the sensors.
		if (Has(TEXT("call for help|distress call|send distress call|call for assistance|request assistance"))) { return Take(TEXT("help.call")); }
		if (Has(TEXT("show yourself|show yourselves"))) { return Take(TEXT("dark.callout")); }
		if (Has(TEXT("hail|hailing frequencies|open channel|channel"))) { return Take(TEXT("hail.open"), Whom(Us, Said) ? Whom(Us, Said) : Whom(Us, TEXT("her"))); }
		if (Has(TEXT("probe"))) { return Take(TEXT("probe.send")); }
		if (Has(TEXT("sweep"))) { return Take(TEXT("scan.sweep")); }
		if (Has(TEXT("scan|scans|scanning|survey"))) { return Has(TEXT("stop|cancel|end|belay")) ? Take(TEXT("scan.stop")) : Take(TEXT("scan.this"), Whom(Us, Said) || (Us.Movement && Us.Movement->bLanded) ? Whom(Us, Said) : Whom(Us, TEXT("her"))); }

		// The clock.
		if (Has(TEXT("time|clock")))
		{
			if (Has(TEXT("faster|up|speed|quicker|forward"))) { return Take(TEXT("clock.faster")); }
			if (Has(TEXT("slower|down|slow"))) { return Take(TEXT("clock.slower")); }
			if (Has(TEXT("normal|one|1|as it is"))) { return Take(TEXT("clock.one")); }
		}

		// What is on the display. ("Show me tactical" is the corner, "open the tactical board" the board.)
		if (Has(TEXT("close|put that away|put it away"))) { return Take(TEXT("board.close")); }
		if (Has(TEXT("show|open|display|on screen|bring up")))
		{
			if (!Has(TEXT("open|board|chart|log"))) { for (int32 t = 0; t < (int32)ECornerTab::Count; ++t) { if (Has(SlonkCorner::TabWords((ECornerTab)t))) { return Take(TEXT("show"), nullptr, t); } } }
			for (int32 b = 0; b < (int32)UE_ARRAY_COUNT(Boards); ++b) { if (Has(Boards[b].Words)) { return Take(TEXT("board"), nullptr, b); } }
			for (int32 t = 0; t < (int32)ECornerTab::Count; ++t) { if (Has(SlonkCorner::TabWords((ECornerTab)t))) { return Take(TEXT("show"), nullptr, t); } }
		}
		if (Has(TEXT("next view|another view|change view|switch view"))) { return Take(TEXT("view.next")); }
		if (Has(TEXT("reset view|view ahead"))) { return Take(TEXT("view.reset")); }
		if (Has(TEXT("shuttle|shuttlecraft"))) { return Take(TEXT("shuttle")); }

		// Orbits.
		if (Has(TEXT("orbit")))
		{
			if (Has(TEXT("break|leave|out of|release"))) { return Take(TEXT("orbit.leave")); }
			return Take(TEXT("orbit.hold"), Whom(Us, Said));
		}
		if (Has(TEXT("keep station|hold station|station keeping"))) { return Take(TEXT("orbit.hold"), Whom(Us, Said.Replace(TEXT("station keeping"), TEXT("")).Replace(TEXT("station"), TEXT("")))); }

		// Her way.
		if (Has(TEXT("all stop|full stop|stop engines|dead stop")) || Is(TEXT("stop|stop her|stop ship"))) { return Take(TEXT("helm.stop")); }
		if (Has(TEXT("drop out of warp|out of warp|drop to impulse|disengage warp|leave warp|come out of warp|slow to impulse"))) { return Take(TEXT("helm.warpoff")); }
		if (Has(TEXT("warp"))) { return Number(TEXT("warp|factor"), N) ? Take(TEXT("helm.warp"), nullptr, N) : Take(TEXT("helm.warpon")); }
		if (Has(TEXT("astern|back off|back her off|back away|reverse engines|reverse thrust|in reverse|back up")) || Is(TEXT("reverse|full reverse|back"))) { return Take(TEXT("helm.reverse")); }
		if (Has(TEXT("ahead|impulse|throttle")))
		{
			double Share = -1.0;
			if (Has(TEXT("three quarter|three quarters|3 quarter|3 quarters"))) { Share = 0.75; }
			else if (Has(TEXT("quarter"))) { Share = 0.25; }
			else if (Has(TEXT("half"))) { Share = 0.5; }
			else if (Has(TEXT("two thirds|2 thirds"))) { Share = 2.0 / 3.0; }
			else if (Has(TEXT("third"))) { Share = 1.0 / 3.0; }
			else if (Has(TEXT("full|flank|maximum"))) { Share = 1.0; }
			else if (Has(TEXT("slow|dead slow"))) { Share = 0.1; }
			else if (Has(TEXT("percent|per cent")) && Number(nullptr, N)) { Share = N / 100.0; }
			else { for (const FString& X : W) { if (X.EndsWith(TEXT("%")) && X.LeftChop(1).IsNumeric()) { Share = FCString::Atod(*X) / 100.0; } } }
			if (Share >= 0.0) { return Take(TEXT("helm.impulse"), nullptr, FMath::Clamp(Share, 0.0, 1.0)); }
			if (!Has(TEXT("steady"))) { return Us.WarpDrive && Us.WarpDrive->IsWarpEngaged() ? Take(TEXT("helm.warpoff")) : Take(TEXT("helm.impulse"), nullptr, 0.25); }
		}
		if (Is(TEXT("full speed|half speed"))) { return Take(TEXT("helm.impulse"), nullptr, Has(TEXT("half")) ? 0.5 : 1.0); }
		if (Has(TEXT("faster|more speed|increase speed|speed up"))) { return Take(TEXT("helm.faster")); }
		if (Has(TEXT("slower|less speed|reduce speed|slow down|slow her down|slow"))) { return Take(TEXT("helm.slower")); }

		// Her head. Corrections first: "a little more to port" is more of nothing but itself.
		if (Has(TEXT("come about|bring about|bring her about|bring ship about|turn around|turn her around|turn about|reverse course|hard about"))) { return Take(TEXT("helm.about")); }
		if (!bWay && Has(TEXT("little more|bit more|touch more")) ) { return Take(TEXT("helm.more")); }
		if (Is(TEXT("more|keep going|further"))) { return Take(TEXT("helm.more")); }
		if (!bWay && Has(TEXT("little less|bit less|touch less|little back|too far|back little|back bit"))) { return Take(TEXT("helm.less")); }
		if (Has(TEXT("steady|hold course|hold this course|hold heading|hold this heading|maintain course|maintain heading|hold her there|straighten out"))) { return Take(TEXT("helm.steady")); }
		if (bWay)
		{
			FVector2D To = FVector2D::ZeroVector; double Much = -1.0;
			const bool bHard = Has(TEXT("hard|hard over")), bLittle = Has(TEXT("little|bit|touch"));
			for (int32 i = 0; i < W.Num(); ++i)
			{
				int32 End = i;
				if (ReadNumber(W, End, N)) { Much = N; i = End - 1; continue; }
				const double Over = W[i] == TEXT("port") || W[i] == TEXT("left") ? -1.0 : W[i] == TEXT("starboard") || W[i] == TEXT("right") ? 1.0 : 0.0, Up = W[i] == TEXT("up") ? 1.0 : W[i] == TEXT("down") ? -1.0 : 0.0;
				if (Over == 0.0 && Up == 0.0) { continue; }
				double By = Much; Much = -1.0;
				// (The number after it: "port ten degrees". Not when it is some other way's: "port, ten degrees up".)
				if (By < 0.0) { int32 To2 = i + 1; if (W.IsValidIndex(To2) && W[To2] == TEXT("by")) { ++To2; } if (ReadNumber(W, To2, N)) { By = N; i = To2 - 1; } }
				if (By < 0.0) { By = bHard ? 90.0 : bLittle ? 5.0 : 10.0; }
				To += FVector2D(Up, Over) * By;
			}
			if (FMath::Abs(To.X) <= 90.0 && FMath::Abs(To.Y) <= 360.0 && !To.IsNearlyZero()) { return Take(TEXT("helm.turn"), nullptr, To.X, To.Y); }
			return false;
		}
		if (Has(TEXT("nose|bow|point|face|turn toward|turn towards|turn to face|bring to bear")) && !Has(TEXT("mark"))) { if (AActor* On = Whom(Us, Said)) { return Take(TEXT("helm.nose"), On); } }
		{
			// "Come to 213 mark 15", "heading 045", "steer 90".
			int32 End = 0;
			const bool bAsked = Has(TEXT("come to|heading|steer|course|mark|bearing|bring to|bring her to|turn to"));
			if (bAsked && Number(nullptr, N, &End) && !Whom(Us, Said))
			{
				double Mark = 0.0; if (W.IsValidIndex(End) && W[End] == TEXT("degrees")) { ++End; }
				if (W.IsValidIndex(End) && W[End] == TEXT("mark")) { ++End; if (!ReadNumber(W, End, Mark)) { Mark = 0.0; } }
				return Take(TEXT("helm.to"), nullptr, N, Mark);
			}
		}

		// Where to.
		if (Has(TEXT("clear course|cancel course"))) { return Take(TEXT("course.clear")); }
		if (Has(TEXT("course|lay in|plot"))) { return Take(TEXT("course.lay"), Whom(Us, Said)); }
		if (Is(TEXT("engage|make it so|punch it|go|execute|lets go|lets see what shes got|energize"))) { return Take(TEXT("course.engage")); }
		if (Has(TEXT("take to|take in to|take over to|go to|get to|fly to|head for|head to|head toward|head towards|make for|making for|set out for|on to"))) { if (AActor* To = Whom(Us, Said)) { return Take(TEXT("course.go"), To); } }
		if (Has(TEXT("engage"))) { return Take(TEXT("course.engage")); }
		return false;
	}

	bool Hear(AStarshipPawn& Us, const FString& Said)
	{
		FOrder O;
		if (Read(Us, Said, O)) { UE_LOG(LogTemp, Log, TEXT("Heard \"%s\": %s"), *Said, *Say(Us, O)); return Give(Us, O); }
		UE_LOG(LogTemp, Log, TEXT("Heard \"%s\", and made nothing of it"), *Said);
		Answer(Us, EStation::Operations, TEXT("Say again, Captain?"), false);
		return false;
	}
}
