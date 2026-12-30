// Slonk - what stands on the corner display: a station's tab as rows, read from the ship.
#include "CornerDisplay.h"
#include "CloakContact.h"
#include "ContactWatch.h"
#include "FleetCompany.h"
#include "LcarsPanels.h"
#include "LcarsTheme.h"
#include "MissionPanel.h"
#include "Missions.h"
#include "PlanetBody.h"
#include "SpaceVessel.h"
#include "ScienceLog.h"
#include "ScienceScannerComponent.h"
#include "ShipConduct.h"
#include "ShipSystemsComponent.h"
#include "SnareComponent.h"
#include "VesselDesign.h"
#include "StarshipHUD.h"
#include "StarshipMovementComponent.h"
#include "StarshipPawn.h"
#include "StarshipWeaponsComponent.h"
#include "Engine/GameInstance.h"

namespace SlonkCorner
{
	using SlonkOrders::FOrder;
	using namespace Lcars;

	static FString Percent(double Share) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(FMath::Clamp(Share, 0.0, 9.99) * 100.0)); }
	static FLinearColor Health(double Share) { return Share < 0.35 ? Alarm : Share < 0.7 ? Gold : Green; }
	static FString First(const FString& S) { return S.Left(1).ToUpper() + S.Mid(1); }
	static FCornerCell Line(const FString& Text, const FLinearColor& Color = Dim) { return FCornerCell(Text, FString(), Color); }
	static double FarFrom(const AStarshipPawn& Us, const AActor* A) { const APlanetBody* P = Cast<APlanetBody>(A); return P ? FMath::Max(FVector::Dist(P->GetActorLocation(), Us.GetActorLocation()) - P->GetRadiusCm(), 0.0) : UContactWatchComponent::RangeCm(&Us, A); }
	/** "The rest": all that can be ordered of it opens beside the display. */
	static FCornerCell Rest(AActor* A) { return FCornerCell(TEXT("..."), FString(), Ink, 0.1f).Opens(A); }

	UShipConductComponent* Channel(const AStarshipPawn& Us)
	{
		const TArray<UShipConductComponent*> All = UShipConductComponent::InHail(Us);
		const AStarshipHUD* H = Us.PlayerHUD();
		if (H && H->OnChannel.IsValid()) { for (UShipConductComponent* C : All) { if (C->GetOwner() == H->OnChannel.Get()) { return C; } } }
		for (UShipConductComponent* C : All) { if (C->GetMind().AwaitsAnswer()) { return C; } }
		return nullptr;
	}

	uint32 Needs(const AStarshipPawn& Us)
	{
		uint32 Out = 0;
		for (const UShipConductComponent* C : UShipConductComponent::InHail(Us)) { if (C->GetMind().AwaitsAnswer()) { Out |= FCornerTurn::Bit(ECornerTab::Comms); break; } }
		if (const UContactWatchComponent* W = UContactWatchComponent::Of(&Us)) { if (W->IsThreatened()) { Out |= FCornerTurn::Bit(ECornerTab::Tactical); } }
		return Out;
	}

	// ---- Tactical

	static void Tactical(AStarshipPawn& Us, FCornerReadout& Out)
	{
		const UShipSystemsComponent* Sys = Us.Systems; const UStarshipWeaponsComponent* Arms = Us.Weapons;
		if (Sys)
		{
			const EAlertState Is = Sys->GetAlert(); FCornerRow& R = Out.Row();
			R.Add(FCornerCell(TEXT("Green"), FString(), Green, 0.9f).Does(FOrder(TEXT("alert.green"))).Lit(Is == EAlertState::Green));
			R.Add(FCornerCell(TEXT("Yellow"), FString(), Gold).Does(FOrder(TEXT("alert.yellow"))).Lit(Is == EAlertState::Yellow));
			R.Add(FCornerCell(TEXT("Red"), FString(), Alarm, 0.8f).Does(FOrder(TEXT("alert.red"))).Lit(Is == EAlertState::Red));
			const bool bUp = Us.ShieldsOrdered();
			R.Add(FCornerCell(bUp ? TEXT("Shields up") : TEXT("Shields down"), FString(), Sky, 1.7f).Does(FOrder(bUp ? TEXT("shields.down") : TEXT("shields.up"))).Lit(bUp));
		}
		{
			static const TCHAR* const Sides[4] = { TEXT("Fore"), TEXT("Aft"), TEXT("Port"), TEXT("Stbd") }; const int32 On = Sys ? Sys->GetReinforcedFacing() : -1; FCornerRow& R = Out.Row();
			for (int32 f = 0; f < 4; ++f)
			{
				const float Share = Us.ShieldFacingMax[f] > 0.f ? Us.ShieldFacing[f] / Us.ShieldFacingMax[f] : 0.f;
				FCornerCell& C = R.Add(FCornerCell(Sides[f], FString::FromInt(FMath::RoundToInt(Share * 100.f)), Health(Share)).Gauge(Share).Lit(On == f));
				if (Sys) { C.Does(On == f ? FOrder(TEXT("shields.even")) : FOrder(TEXT("shields.reinforce"), nullptr, f)); }
			}
		}
		if (Arms)
		{
			int32 Ready = 0; for (int32 t = 0; t < Arms->GetNumTubes(); ++t) { Ready += Arms->GetTubeReadiness(t) >= 1.f ? 1 : 0; }
			FCornerRow& R = Out.Row(); const FOrder Beam(TEXT("weapons.phasers")), Tube(TEXT("weapons.torpedo")), Free(TEXT("target.clear"));
			if (Arms->IsFiringPhasers()) { R.Add(FCornerCell(TEXT("Cease fire"), Percent(Arms->GetPhaserEnergy()), Orange).Gauge(Arms->GetPhaserEnergy()).Does(FOrder(TEXT("weapons.cease"))).Lit(true)); }
			else { R.Add(FCornerCell(TEXT("Phasers"), Percent(Arms->GetPhaserEnergy()), Gold).Gauge(Arms->GetPhaserEnergy()).Does(Beam).Dull(!SlonkOrders::Why(Us, Beam).IsEmpty())); }
			R.Add(FCornerCell(TEXT("Torpedo"), FString::FromInt(Ready), Salmon).Does(Tube).Dull(!SlonkOrders::Why(Us, Tube).IsEmpty()));
			R.Add(FCornerCell(TEXT("Release"), FString(), Ink, 0.62f).Does(Free).Dull(!SlonkOrders::Why(Us, Free).IsEmpty()));
		}
		// Who is about: those who mean us harm first, then in the order that they were first seen in, so that nobody changes places
		// under the hand.
		struct FSeen { AActor* A = nullptr; int32 Rank = 0, Number = 0; double Far = 0.0; const SlonkWatch::FHeld* Held = nullptr; bool bTrace = false; };
		TArray<FSeen> Seen; const UContactWatchComponent* Watch = UContactWatchComponent::Of(&Us); TArray<TPair<AActor*, double>> Found; UTacticalPanel::FindContacts(Us, Found);
		for (const TPair<AActor*, double>& F : Found)
		{
			FSeen S; S.A = F.Key; S.Far = F.Value; S.bTrace = SlonkCloak::Observe(F.Key, &Us) == SlonkCloak::EContact::Trace; S.Held = Watch ? Watch->Find(F.Key) : nullptr; S.Number = S.Held ? S.Held->Number : MAX_int32;
			const bool bFoe = S.Held && (S.Held->Level() != SlonkWatch::ELevel::None || S.Held->IsFoe());
			S.Rank = Arms && Arms->LockedTarget == F.Key ? 0 : bFoe ? 1 : S.bTrace ? 2 : Cast<ASpaceVessel>(F.Key) ? 3 : 4; Seen.Add(S);
		}
		Seen.StableSort([](const FSeen& A, const FSeen& B) { return A.Rank != B.Rank ? A.Rank < B.Rank : A.Number < B.Number; });
		const int32 Room = Rows - Out.Rows.Num();
		for (int32 i = 0; i < Seen.Num() && i < Room; ++i)
		{
			const FSeen& S = Seen[i]; FCornerRow& R = Out.Row(); const bool bOn = Arms && Arms->LockedTarget == S.A;
			if (S.bTrace) { R.Add(FCornerCell(TEXT("Sensor distortion"), TEXT("bearing only"), Gold)); continue; }
			const FOrder Lock = bOn ? FOrder(TEXT("target.clear")) : FOrder(TEXT("target.this"), S.A);
			R.Add(FCornerCell(First(UContactWatchComponent::Label(&Us, S.A)), SlonkWatch::SayRange(S.Far), S.Rank == 1 || (bOn && S.Held && S.Held->IsFoe()) ? Red : bOn ? Orange : Periwinkle).Does(Lock).Lit(bOn).Dull(!SlonkOrders::Why(Us, Lock).IsEmpty()));
			R.Add(Rest(S.A));
		}
		if (Seen.Num() == 0) { Out.Row().Add(Line(TEXT("Nobody within reach"))); }
	}

	// ---- Systems

	static void SystemsTab(AStarshipPawn& Us, FCornerReadout& Out)
	{
		const UShipSystemsComponent* Sys = Us.Systems; if (!Sys) { Out.Row().Add(Line(TEXT("Nobody is aboard to see to them"))); return; }
		for (int32 i = 0; i < (int32)EShipSystem::Count && Out.Rows.Num() < Rows - 1; ++i)
		{
			const EShipSystem Which = (EShipSystem)i; const FShipSystemState& Is = Sys->GetSystem(Which); FCornerRow& R = Out.Row();
			R.Add(FCornerCell(UShipSystemsComponent::SystemName(Which), Percent(Is.Integrity), Health(Is.Integrity), 1.6f).Gauge(Is.Integrity).Does(FOrder(TEXT("repair.first"), nullptr, i)).Lit(Sys->GetRepairPriority() == Which || Is.bRepairing));
			R.Add(FCornerCell(TEXT("Power"), Percent(Is.Power), Is.Power > 1.05f ? Orange : Is.Power < 0.95f ? Periwinkle : Ink).Does(FOrder(TEXT("power.to"), nullptr, i)).Lit(Is.Power > 1.05f));
		}
		FCornerRow& R = Out.Row();
		R.Add(FCornerCell(TEXT("Chief's choice"), FString(), Ink, 1.3f).Does(FOrder(TEXT("repair.auto"))).Lit(Sys->GetRepairPriority() == EShipSystem::Count));
		R.Add(FCornerCell(TEXT("Balance"), FString(), Ink).Does(FOrder(TEXT("power.even")))); R.Add(FCornerCell(TEXT("Report"), FString(), Ink).Does(FOrder(TEXT("report"))));
	}

	// ---- Comms

	/** How it stands between us, in as many words as there is room for beside her name. */
	static FString InShort(const UShipConductComponent& Her)
	{
		const SlonkMind::FMind& Mind = Her.GetMind();
		if (Her.IsEngaged() && !Her.IsAboutUs()) { return TEXT("busy"); }
		if (Mind.AwaitsAnswer()) { return Mind.PatienceLeft() > 0.f ? FString::Printf(TEXT("waiting, %.0f s"), FMath::CeilToFloat(Mind.PatienceLeft())) : FString(TEXT("waiting")); }
		switch (Mind.GetMood())
		{
		case SlonkMind::EMood::Warning: return TEXT("wary");
		case SlonkMind::EMood::Fighting: return Mind.IsArming() ? TEXT("arming") : TEXT("fighting");
		case SlonkMind::EMood::Leaving: return TEXT("leaving");
		case SlonkMind::EMood::Yielded: return TEXT("has struck");
		default: return TEXT("at peace");
		}
	}

	static void Comms(AStarshipPawn& Us, FCornerReadout& Out)
	{
		const UFleetCompanyComponent* Company = UFleetCompanyComponent::Of(&Us); const USnareComponent* Snares = USnareComponent::Of(&Us); const FOrder Help(TEXT("help.call"));
		const int32 Suspects = Snares && Snares->HasSuspicion() ? 1 : 0;
		if (const UShipConductComponent* With = Channel(Us))
		{
			AActor* Her = With->GetOwner(); const float Skill = UShipConductComponent::SkillOf(Us); const SlonkMind::EMood Mood = With->GetMind().GetMood();
			FCornerRow& Head = Out.Row(); Head.Add(FCornerCell(First(UContactWatchComponent::Label(&Us, Her)), InShort(*With), With->GetMind().AwaitsAnswer() ? Gold : Mood == SlonkMind::EMood::Fighting ? Red : Sky)); Head.Add(Rest(Her));
			const FString& Said = With->GetLastWords(); Out.Row(2).Add(Line(Said.IsEmpty() ? With->StateText() : TEXT("\u201c") + Said + TEXT("\u201d"), Said.IsEmpty() ? Dim : Ink));
			auto Choice = [&](const FOrder& O, const FString& Text, const FString& Value, bool bLit = false) { if (Out.Height() < Rows - 1 - Suspects) { Out.Row().Add(FCornerCell(Text, Value, Gold).Does(O).Dull(!bLit && !SlonkOrders::Why(Us, O).IsEmpty()).Lit(bLit)); } };
			const bool bCalls = Snares && Snares->IsCalling(Her);
			if (bCalls)
			{
				const SlonkSnare::FSnare& Of = Snares->Get();
				Choice(FOrder(TEXT("dark.prove"), Her), TEXT("Ask what only her captain knows"), FString()); Choice(FOrder(TEXT("dark.accuse"), Her), TEXT("Tell her we know what this is"), FString(UMissionPanel::OddsWord(Of.CallOdds(Skill))).ToLower());
			}
			if (const UFleetCompanyComponent::FMember* Mate = Company ? Company->Find(Her) : nullptr)
			{
				for (int32 o = 0; o < (int32)SlonkAid::EOrder::Count; ++o) { const SlonkAid::EOrder O = (SlonkAid::EOrder)o; if (Mate->bHere || O == SlonkAid::EOrder::Go) { Choice(FOrder(TEXT("company.order"), Her, o), SlonkAid::OrderText(O), FString(), O == With->GetOrder()); } }
			}
			else
			{
				for (int32 h = 0; h < (int32)SlonkMind::EHail::Count; ++h)
				{
					const SlonkMind::EHail H = (SlonkMind::EHail)h; if (!SlonkMind::FMind::HasSense(H, Mood) || (H == SlonkMind::EHail::Greet && bCalls)) { continue; }
					Choice(FOrder(TEXT("hail.say"), Her, h), SlonkMind::HailText(H, Mood), H == SlonkMind::EHail::Greet ? FString() : FString(UMissionPanel::OddsWord(With->OddsOf(H, Skill))).ToLower());
				}
				const AProceduralStarship* V = Cast<AProceduralStarship>(Her);
				if (Company && V && !With->IsAboutUs() && SlonkDesign::IsFleetClass(V->GetBuiltClass()) && !V->bStays) { Choice(FOrder(TEXT("company.ask"), Her), TEXT("Ask her to join us"), FString()); }
			}
		}
		else
		{
			const TArray<UShipConductComponent*> All = UShipConductComponent::InHail(Us);
			for (int32 i = 0; i < All.Num() && Out.Height() < Rows - 1 - Suspects; ++i)
			{
				AActor* Her = All[i]->GetOwner(); FCornerRow& R = Out.Row();
				R.Add(FCornerCell(TEXT("Hail ") + SlonkOrders::Named(Us, Her), SlonkWatch::SayRange(FarFrom(Us, Her)), Company && Company->Find(Her) ? Green : Sky).Does(FOrder(TEXT("hail.open"), Her))); R.Add(Rest(Her));
			}
			if (All.Num() == 0) { Out.Row().Add(Line(TEXT("Nobody within hail"))); }
		}
		if (Suspects) { const FOrder Out_(TEXT("dark.callout")); Out.Row().Add(FCornerCell(TEXT("Call out whoever is there"), FString(UMissionPanel::OddsWord(Snares->Get().CallOdds(UShipConductComponent::SkillOf(Us)))).ToLower(), Gold).Does(Out_).Dull(!SlonkOrders::Why(Us, Out_).IsEmpty())); }
		FCornerRow& Foot = Out.Row(); Foot.Add(FCornerCell(TEXT("Call for help"), FString(), Ink).Does(Help).Dull(!SlonkOrders::Why(Us, Help).IsEmpty()).Lit(Company && Company->InNeed())); Foot.Add(FCornerCell(TEXT("Hailing board"), FString(), Ink).Does(FOrder(TEXT("board"), nullptr, 3)));
	}

	// ---- Science

	static void Science(AStarshipPawn& Us, FCornerReadout& Out)
	{
		const UScienceScannerComponent* Scan = Us.Scanner; AStarshipHUD* H = Us.PlayerHUD(); UScienceLogSubsystem* Log = H ? H->ScienceLog() : nullptr;
		if (!Scan) { Out.Row().Add(Line(TEXT("There is nothing aboard to scan with"))); return; }
		const bool bBusy = Scan->IsBusy(), bHeld = Scan->GetState() == EScanState::Held, bDown = Us.Movement && Us.Movement->bLanded;
		if (bBusy) { Out.Row().Add(FCornerCell(FString::Printf(TEXT("Stop: %s"), *(Cast<ASpaceVessel>(Scan->GetTarget()) ? UContactWatchComponent::Label(&Us, Scan->GetTarget()) : Scan->GetTargetLabel())), bHeld ? Scan->GetStatusText() : Percent(Scan->GetProgress()), bHeld ? Orange : Sky).Gauge(Scan->GetProgress()).Does(FOrder(TEXT("scan.stop"))).Lit(true)); }
		else if (bDown) { const FOrder Ground(TEXT("scan.this")); Out.Row().Add(FCornerCell(TEXT("Survey the ground"), FString(), Gold).Does(Ground).Dull(!SlonkOrders::Why(Us, Ground).IsEmpty())); }
		{
			const FOrder Sweep(TEXT("scan.sweep")), Probe(TEXT("probe.send")); const float Left = Scan->SweepSecondsLeft(); FCornerRow& R = Out.Row();
			R.Add(FCornerCell(TEXT("Sweep"), Left > 0.f ? FString::Printf(TEXT("%.0f s"), FMath::CeilToFloat(Left)) : FString(), Sky).Does(Sweep).Dull(!SlonkOrders::Why(Us, Sweep).IsEmpty()));
			R.Add(FCornerCell(TEXT("Send a probe"), FString(), Sky).Does(Probe).Dull(!SlonkOrders::Why(Us, Probe).IsEmpty()));
			R.Add(FCornerCell(TEXT("Log"), FString(), Ink, 0.5f).Does(FOrder(TEXT("board"), nullptr, 7)));
		}
		// What there is to be scanned: what can be reached and is not in the log yet, the nearest first; then the rest of the sort.
		struct FThing { AActor* A = nullptr; FString Name; int32 Rank = 0; double Far = 0.0; };
		TArray<FThing> Things;
		if (H) { for (const FNavObject& O : H->GetNavObjects())
		{
			EScanKind Kind; if (!O.Actor || !UScienceScannerComponent::ClassifyTarget(O.Actor, Kind)) { continue; }
			double Far = 0.0, Reach = 0.0; const bool bIn = Scan->InRange(O.Actor, Kind, Far, Reach); const ASpaceVessel* V = Cast<ASpaceVessel>(O.Actor);
			const bool bDone = UContactWatchComponent::KnownOf(&Us, O.Actor) == EContactKnown::Name && Log && Log->IsScanned(UScienceScannerComponent::KeyFor(O.Actor, V ? V->GetDisplayName() : O.Label));
			// (What is a whole system away is the chart's business.)
			if (Far > FMath::Max(Reach * 400.0, 3.0e12)) { continue; }
			Things.Add({ O.Actor, V ? UContactWatchComponent::Label(&Us, O.Actor) : O.Label, bDone ? 2 : bIn ? 0 : 1, Far });
		} }
		Things.StableSort([](const FThing& A, const FThing& B) { return A.Rank != B.Rank ? A.Rank < B.Rank : A.Far < B.Far; });
		const int32 Room = Rows - Out.Rows.Num() - 1;
		for (int32 i = 0; i < Things.Num() && i < Room; ++i)
		{
			const FThing& T = Things[i]; const FOrder O(TEXT("scan.this"), T.A); FCornerRow& R = Out.Row();
			R.Add(FCornerCell(First(T.Name), T.Rank == 2 ? FString(TEXT("in the log")) : T.Rank == 0 ? FString(TEXT("in range")) : H->FormatDistance(T.Far), T.Rank == 0 ? Gold : Dim).Does(O).Dull(T.Rank != 0 || !SlonkOrders::Why(Us, O).IsEmpty()).Lit(bBusy && Scan->GetTarget() == T.A)); R.Add(Rest(T.A));
		}
		if (Things.Num() == 0) { Out.Row().Add(Line(TEXT("Nothing near enough to scan"))); }
		if (Log)
		{
			FString System; TArray<FString> Keys; UScienceScannerComponent::SurveyKeys(Us.GetWorld(), Us.GetActorLocation(), System, Keys);
			const int32 Done = Log->CountScanned(Keys); if (Keys.Num() > 0) { Out.Row().Add(FCornerCell(TEXT("The survey of ") + System, FString::Printf(TEXT("%d of %d"), Done, Keys.Num()), Lilac).Gauge((float)Done / Keys.Num())); }
		}
	}

	// ---- Mission

	static void Mission(AStarshipPawn& Us, FCornerReadout& Out)
	{
		const UGameInstance* GI = Us.GetGameInstance(); const UMissionSubsystem* All = GI ? GI->GetSubsystem<UMissionSubsystem>() : nullptr; AStarshipHUD* H = Us.PlayerHUD(); const FOrder Board(TEXT("board"), nullptr, 6);
		const FMission* M = All ? All->Objective() : nullptr;
		if (M)
		{
			Out.Row().Add(FCornerCell(M->Title, FString(), Gold).Does(Board));
			const FMissionStage* St = M->Stages.IsValidIndex(M->Stage) ? &M->Stages[M->Stage] : nullptr;
			Out.Row(3).Add(Line(St && !St->Text.IsEmpty() ? St->Text : M->Brief, Ink));
			if (All->TargetKindOf(*M) != EMissionTarget::None)
			{
				// Where it is to be done: there, or a course for it.
				const FString Where = All->TargetNameOf(*M); const bool bAny = All->TargetKindOf(*M) == EMissionTarget::Station && Where == TEXT("a starbase"); AActor* To = nullptr; double Least = TNumericLimits<double>::Max();
				if (H) { for (const FNavObject& O : H->GetNavObjects()) { if (!O.Actor || !(bAny ? O.Kind == ENavObjectKind::Station : O.Label.Equals(Where, ESearchCase::IgnoreCase))) { continue; } const double Far = FarFrom(Us, O.Actor); if (Far < Least) { Least = Far; To = O.Actor; } } }
				FCornerRow& R = Out.Row();
				if (All->IsAtTarget(*M)) { R.Add(FCornerCell(First(Where), TEXT("in range"), Green)); if (To) { R.Add(Rest(To)); } }
				else if (To) { const FOrder Lay(TEXT("course.lay"), To); const bool bLaid = H->NavTarget == To; R.Add(FCornerCell((bLaid ? TEXT("On course for ") : TEXT("Course for ")) + Where, H->FormatDistance(Least), Sky).Does(Lay).Lit(bLaid)); R.Add(Rest(To)); }
				else { R.Add(FCornerCell(First(Where), TEXT("off our charts"), Dim)); }
			}
			for (const FMission* O : All->Active()) { if (O != M && Out.Height() < Rows - 1) { Out.Row().Add(FCornerCell(O->Title, All->TargetNameOf(*O), Peach).Does(Board)); } }
		}
		else { Out.Row().Add(Line(TEXT("No mission in hand"))); }
		const int32 Offers = All ? All->Open().Num() - All->Active().Num() : 0, Unread = All ? All->Unread() : 0;
		FCornerRow& Foot = Out.Row(); Foot.Add(FCornerCell(TEXT("Board"), Offers > 0 ? FString::Printf(TEXT("%d offered"), Offers) : FString(), Gold).Does(Board));
		if (Unread > 0) { Foot.Add(FCornerCell(TEXT("Messages"), FString::Printf(TEXT("%d unread"), Unread), Gold).Does(Board)); }
	}

	void Read(AStarshipPawn& Us, ECornerTab Tab, FCornerReadout& Out)
	{
		switch (Tab)
		{
		case ECornerTab::Tactical: Tactical(Us, Out); break;
		case ECornerTab::Systems: SystemsTab(Us, Out); break;
		case ECornerTab::Comms: Comms(Us, Out); break;
		case ECornerTab::Science: Science(Us, Out); break;
		case ECornerTab::Mission: Mission(Us, Out); break;
		default: break;
		}
	}

	FString Note(AStarshipPawn& Us, ECornerTab Tab)
	{
		switch (Tab)
		{
		case ECornerTab::Tactical: return Us.Systems ? UShipSystemsComponent::AlertName(Us.Systems->GetAlert()) : FString();
		case ECornerTab::Systems: { if (!Us.Systems) { return FString(); } int32 Hurt = 0; for (int32 i = 0; i < (int32)EShipSystem::Count; ++i) { Hurt += Us.Systems->GetSystem((EShipSystem)i).Integrity < 0.995f ? 1 : 0; } return Hurt ? FString::Printf(TEXT("%d damaged"), Hurt) : FString(TEXT("all in order")); }
		case ECornerTab::Comms: { const UShipConductComponent* C = Channel(Us); return C ? FString(TEXT("channel open")) : FString::Printf(TEXT("%d in hail"), UShipConductComponent::InHail(Us).Num()); }
		case ECornerTab::Science: { const AStarshipHUD* H = Us.PlayerHUD(); const UScienceLogSubsystem* Log = H ? H->ScienceLog() : nullptr; return Log ? FString::Printf(TEXT("%d points"), Log->TotalPoints()) : FString(); }
		case ECornerTab::Mission: { const UGameInstance* GI = Us.GetGameInstance(); const UMissionSubsystem* M = GI ? GI->GetSubsystem<UMissionSubsystem>() : nullptr; return M ? FString::Printf(TEXT("%d in hand"), M->Active().Num()) : FString(); }
		default: return FString();
		}
	}
}
