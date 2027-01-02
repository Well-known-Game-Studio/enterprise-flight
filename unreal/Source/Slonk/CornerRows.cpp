// Slonk - what stands on the corner display: a station's tab as rows, read from the ship.
#include "CornerParts.h"
#include "CloakContact.h"
#include "ContactWatch.h"
#include "FleetCompany.h"
#include "LcarsPanels.h"
#include "MissionPanel.h"
#include "Missions.h"
#include "PlanetBody.h"
#include "SpaceVessel.h"
#include "ScienceLog.h"
#include "ScienceScannerComponent.h"
#include "ShipConduct.h"
#include "ShipSystemsComponent.h"
#include "SnareComponent.h"
#include "ReadingsComponent.h"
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

	static FCornerCell Line(const FString& Text, const FLinearColor& Color = Dim) { return FCornerCell(Text, FString(), Color); }
	double FarFrom(const AStarshipPawn& Us, const AActor* A) { const APlanetBody* P = Cast<APlanetBody>(A); return P ? FMath::Max(FVector::Dist(P->GetActorLocation(), Us.GetActorLocation()) - P->GetRadiusCm(), 0.0) : UContactWatchComponent::RangeCm(&Us, A); }
	/** "The rest": all that can be ordered of it opens beside the display. */
	static FCornerCell Rest(AActor* A) { return FCornerCell(TEXT("..."), FString(), Ink, 0.1f).Opens(A); }

	/** There is more than there is room for, and this is how much; and the board that has all of it. */
	static FCornerCell More(int32 N, int32 Board) { return FCornerCell(TEXT("On the board"), FString::Printf(TEXT("%d more"), N), Dim).Does(FOrder(TEXT("board"), nullptr, Board)); }
	TArray<AActor*> Settle(const AStarshipPawn& Us, ECornerTab Tab, const TArray<FCornerPlaces::FWho>& All, int32 Room, FCornerPlaces* Places) { FCornerPlaces Fresh; AStarshipHUD* H = Us.PlayerHUD(); return (Places ? *Places : H ? H->CornerPlaces : Fresh).Settle(Tab, All, Room); }

	// (One that has struck has nothing more to ask, and is told nothing.)
	bool Waits(const UShipConductComponent& Her) { return Her.IsAboutUs() && Her.GetMind().AwaitsAnswer() && Her.GetMind().GetMood() != SlonkMind::EMood::Yielded; }

	UShipConductComponent* Channel(const AStarshipPawn& Us)
	{
		const TArray<UShipConductComponent*> All = UShipConductComponent::InHail(Us);
		const AStarshipHUD* H = Us.PlayerHUD();
		if (H && H->OnChannel.IsValid()) { for (UShipConductComponent* C : All) { if (C->GetOwner() == H->OnChannel.Get()) { return C; } } }
		for (UShipConductComponent* C : All) { if (Waits(*C) && !(H && H->HungUp.Contains(C->GetOwner()))) { return C; } }
		return nullptr;
	}

	void Tend(const AStarshipPawn& Us)
	{
		AStarshipHUD* H = Us.PlayerHUD(); if (!H || (!H->OnChannel.IsValid() && H->HungUp.Num() == 0)) { return; }
		bool bHeard = false; TArray<TWeakObjectPtr<AActor>> Still; for (const UShipConductComponent* C : UShipConductComponent::InHail(Us)) { bHeard |= C->GetOwner() == H->OnChannel.Get(); if (Waits(*C) && H->HungUp.Contains(C->GetOwner())) { Still.Add(C->GetOwner()); } }
		if (!bHeard) { H->OnChannel = nullptr; }
		H->HungUp = MoveTemp(Still);
	}

	TArray<FNeed> Needs(const AStarshipPawn& Us)
	{
		TArray<FNeed> Out;
		for (const UShipConductComponent* C : UShipConductComponent::InHail(Us)) { if (Waits(*C)) { Out.Add({ ECornerTab::Comms, C->GetOwner()->GetUniqueID() }); } }
		if (const UContactWatchComponent* W = UContactWatchComponent::Of(&Us)) { for (const SlonkWatch::FHeld& X : W->Get().Contacts()) { if (X.Level() >= SlonkWatch::ELevel::Closing) { Out.Add({ ECornerTab::Tactical, X.Id }); } } }
		return Out;
	}

	// ---- Tactical

	TArray<FSeen> SeenAbout(const AStarshipPawn& Us)
	{
		TArray<FSeen> Seen; const UStarshipWeaponsComponent* Arms = Us.Weapons; const UContactWatchComponent* Watch = UContactWatchComponent::Of(&Us); TArray<TPair<AActor*, double>> Found; UTacticalPanel::FindContacts(Us, Found);
		for (const TPair<AActor*, double>& F : Found)
		{
			FSeen S; S.A = F.Key; S.Far = F.Value; S.bTrace = SlonkCloak::Observe(F.Key, &Us) == SlonkCloak::EContact::Trace; const SlonkWatch::FHeld* Held = Watch ? Watch->Find(F.Key) : nullptr; const bool bOn = Arms && Arms->LockedTarget == F.Key;
			S.bFoe = Held && (Held->Level() != SlonkWatch::ELevel::None || Held->IsFoe());
			S.Rank = bOn ? 0 : S.bFoe ? 1 : S.bTrace ? 2 : Cast<ASpaceVessel>(F.Key) ? 3 : 4; S.Color = S.bTrace ? Gold : S.bFoe ? Red : bOn ? Orange : Periwinkle; Seen.Add(S);
		}
		Seen.StableSort([](const FSeen& A, const FSeen& B) { return A.Rank < B.Rank; });   // (as they come, the nearest is first)
		return Seen;
	}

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
			// (With somebody at us, and for as long as she is thrown about, there is that in the place of the release: as it is drawn.)
			if (Us.IsEvading() || Us.WhoIsAtUs()) { const FOrder Dodge(Us.IsEvading() ? TEXT("helm.settle") : TEXT("helm.evade")); R.Add(FCornerCell(TEXT("Evasive"), FString(), Periwinkle, 0.7f).Does(Dodge).Lit(Us.IsEvading()).Dull(!SlonkOrders::Why(Us, Dodge).IsEmpty())); }
			else { R.Add(FCornerCell(TEXT("Release"), FString(), Ink, 0.62f).Does(Free).Dull(!SlonkOrders::Why(Us, Free).IsEmpty())); }
		}
		auto* Target = Arms ? Cast<ASpaceVessel>(Arms->LockedTarget.Get()) : nullptr;
		if (Target && !Target->Sectors.Sites.IsEmpty() && SlonkCloak::CanTrack(Target))
		{
			if (Arms->CanSelectSector())
			{
				const int32 Number = Arms->SectorNumber();
				FCornerRow& Whole = Out.Row(); Whole.Add(FCornerCell(TEXT("Center mass"),Number ? FString(TEXT("Reset aim")) : FString(TEXT("Locked")),Orange)
					.Does(FOrder(TEXT("target.sector"),Target,0)).Lit(Number==0));
				// (Her shields: what our phasers are matched to, or may be. Beside it, for every row there is has its use.)
				if (const AProceduralStarship* Her = Cast<AProceduralStarship>(Target); Her && Us.Scanner && Her->bShieldsUp && Her->MaxShields > 0.f)
				{
					const FOrder Tune(TEXT("scan.match"), Target);
					if (Us.Scanner->IsMatchedTo(Her)) { Whole.Add(FCornerCell(TEXT("Matched"), FString::Printf(TEXT("%.0f s"), FMath::CeilToFloat(Us.Scanner->GetMatchedFor())), Green).Lit(true)); }
					else if (UShipConductComponent::IsAtUs(*Her)) { const bool bOn = Us.Scanner->IsBusy() && !Us.Scanner->IsQuiet() && Us.Scanner->GetTarget() == Her; Whole.Add(FCornerCell(TEXT("Match phasers"), bOn ? TEXT("Scanning") : TEXT(""), Periwinkle).Does(Tune).Dull(!SlonkOrders::Why(Us, Tune).IsEmpty())); }
				}
				const auto& Sites = Target->Sectors.Sites;
				for (int32 I=0; I<Sites.Num(); I+=2)
				{
					FCornerRow& Row = Out.Row();
					for (int32 J=I; J<FMath::Min(I+2,Sites.Num()); ++J)
					{
						const auto& Site=Sites[J];
						const FString Label=FString::Printf(TEXT("%d  %s"),J+1,*Site.Id.ToString());
						Row.Add(FCornerCell(Label,Site.Power()>0.f ? Percent(FMath::Max(.01f,Site.Power())) :
							FString(Site.IsStarved() ? TEXT("No feed") : TEXT("Offline")),Health(Site.Power()))
							.Gauge(Site.Power()).Does(FOrder(TEXT("target.sector"),Target,J+1)).Lit(Number==J+1));
					}
				}
			}
			else
			{
				const FOrder Scan(TEXT("scan.this"),Target);
				const bool Active=Us.Scanner && Us.Scanner->IsBusy() && Us.Scanner->GetTarget()==Target;
				// (Looked at quietly, she is not to be looked at openly for a click on what only says so.)
				if (Us.Scanner && Us.Scanner->IsQuietlyOn(Target)) { Out.Row().Add(FCornerCell(TEXT("Quiet scan"),TEXT("Scanning"),Periwinkle).Opens(Target)); }
				else { Out.Row().Add(FCornerCell(TEXT("Scan sectors"),Active ? TEXT("Scanning") : TEXT("Science"),Periwinkle)
					.Does(Scan).Dull(!SlonkOrders::Why(Us,Scan).IsEmpty())); }
			}
		}
		// (Once there they keep their places.)
		const TArray<FSeen> Seen = SeenAbout(Us);
		TArray<FCornerPlaces::FWho> All; for (const FSeen& S : Seen) { All.Add({ S.A, S.Rank, S.Far }); }
		const int32 Room = Rows - Out.Rows.Num(), Shown = All.Num() > Room ? Room - 1 : All.Num();
		for (const AActor* A : Settle(Us, ECornerTab::Tactical, All, Shown, Out.Places))
		{
			const FSeen& S = *Seen.FindByPredicate([A](const FSeen& X) { return X.A == A; }); FCornerRow& R = Out.Row(); const bool bOn = Arms && Arms->LockedTarget == S.A;
			if (S.bTrace) { R.Add(FCornerCell(TEXT("Sensor distortion"), TEXT("bearing only"), Gold)); continue; }
			const FOrder Lock = bOn ? FOrder(TEXT("target.clear")) : FOrder(TEXT("target.this"), S.A);
			R.Add(FCornerCell(First(UContactWatchComponent::Label(&Us, S.A)), SlonkWatch::SayRange(S.Far), S.Color).Does(Lock).Lit(bOn).Dull(!SlonkOrders::Why(Us, Lock).IsEmpty()));
			R.Add(Rest(S.A));
		}
		if (Shown < All.Num()) { Out.Row().Add(More(All.Num() - Shown, 1)); }
		if (Seen.Num() == 0) { Out.Row().Add(Line(TEXT("Nobody within reach"))); }
	}

	// ---- Systems

	static void SystemsTab(AStarshipPawn& Us, FCornerReadout& Out)
	{
		const UShipSystemsComponent* Sys = Us.Systems; if (!Sys) { Out.Row().Add(Line(TEXT("Nobody is aboard to see to them"))); return; }
		for (int32 i = 0; i < (int32)EShipSystem::Count && Out.Rows.Num() < Rows - 1; ++i)
		{
			const EShipSystem Which = (EShipSystem)i; const FShipSystemState& Is = Sys->GetSystem(Which); FCornerRow& R = Out.Row();
			R.Add(FCornerCell(UShipSystemsComponent::SystemName(Which), Percent(Is.Integrity), Health(Is.Integrity), 1.6f).Gauge(Is.Integrity).Does(FOrder(TEXT("repair.first"), nullptr, i)).Lit(Sys->GetRepairPriority() == Which || Sys->SecondPriority() == Which || Sys->WorkingTeam(Which)!=0));
			R.Add(FCornerCell(TEXT("Power"), Percent(Is.Power), Is.Power > 1.05f ? Orange : Is.Power < 0.95f ? Periwinkle : Ink).Does(FOrder(TEXT("power.to"), nullptr, i)).Lit(Is.Power > 1.05f));
		}
		FCornerRow& R = Out.Row();
		R.Add(FCornerCell(TEXT("Chief's choice"), FString(), Ink, 1.3f).Does(FOrder(TEXT("repair.auto"))).Lit(Sys->GetRepairPriority() == EShipSystem::Count && Sys->SecondPriority() == EShipSystem::Count));
		R.Add(FCornerCell(TEXT("Balance"), FString(), Ink).Does(FOrder(TEXT("power.even")))); R.Add(FCornerCell(TEXT("Report"), FString(), Ink).Does(FOrder(TEXT("report"))));
	}

	// ---- Comms

	FString InShort(const UShipConductComponent& Her)
	{
		const SlonkMind::FMind& Mind = Her.GetMind();
		if (Her.IsEngaged() && !Her.IsAboutUs()) { return TEXT("busy"); }
		if (Waits(Her)) { return Mind.PatienceLeft() > 0.f ? FString::Printf(TEXT("waiting, %.0f s"), FMath::CeilToFloat(Mind.PatienceLeft())) : FString(TEXT("waiting")); }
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
		int32 Suspects = Snares && Snares->HasSuspicion() ? 1 : 0; const FOrder Callout(TEXT("dark.callout")); const TArray<UShipConductComponent*> All = UShipConductComponent::InHail(Us); int32 Others = 0;
		if (const UShipConductComponent* With = Channel(Us))
		{
			AActor* Her = With->GetOwner(); const float Skill = UShipConductComponent::SkillOf(Us); const SlonkMind::EMood Mood = With->GetMind().GetMood();
			// Somebody else, who waits for an answer while we talk to her.
			for (const UShipConductComponent* C : All) { if (C != With && Waits(*C)) { FCornerRow& R = Out.Row(); R.Add(FCornerCell(First(UContactWatchComponent::Label(&Us, C->GetOwner())), InShort(*C), Gold).Does(FOrder(TEXT("hail.open"), C->GetOwner()))); R.Add(Rest(C->GetOwner())); break; } }
			FCornerRow& Head = Out.Row(); Head.Add(FCornerCell(First(UContactWatchComponent::Label(&Us, Her)), InShort(*With), Waits(*With) ? Gold : Mood == SlonkMind::EMood::Fighting ? Red : Sky)); Head.Add(Rest(Her)).Weight = 0.13f; Head.Add(FCornerCell(TEXT("Close"), FString(), Ink, 0.22f).Does(FOrder(TEXT("hail.close"))));
			// What can be said to her: all of it is there, and her own words take what is left.
			FCornerReadout Say; auto Choice = [&](FCornerRow& R, const FOrder& O, const FString& Text, const FString& Value = FString(), bool bLit = false) { R.Add(FCornerCell(Text, Value, Gold).Does(O).Dull(!bLit && !SlonkOrders::Why(Us, O).IsEmpty()).Lit(bLit)); };
			const bool bCalls = Snares && Snares->IsCalling(Her);
			if (bCalls)
			{
				const SlonkSnare::FSnare& Of = Snares->Get();
				Choice(Say.Row(), FOrder(TEXT("dark.prove"), Her), TEXT("Ask what only her captain knows")); Choice(Say.Row(), FOrder(TEXT("dark.accuse"), Her), TEXT("Tell her we know what this is"), FString(UMissionPanel::OddsWord(Of.CallOdds(Skill))).ToLower());
			}
			if (const UFleetCompanyComponent::FMember* Mate = Company ? Company->Find(Her) : nullptr)
			{
				// (Two to a row, and by herself the one that sends her home.)
				for (int32 o = 0; o < (int32)SlonkAid::EOrder::Count; ++o)
				{
					const SlonkAid::EOrder O = (SlonkAid::EOrder)o; const bool bGo = O == SlonkAid::EOrder::Go; if (!Mate->bHere && !bGo) { continue; }
					FCornerRow& R = bGo || Say.Rows.Num() == 0 || Say.Rows.Last().Cells.Num() == 2 ? Say.Row() : Say.Rows.Last(); Choice(R, FOrder(TEXT("company.order"), Her, o), SlonkAid::OrderText(O), FString(), O == With->GetOrder());
				}
			}
			else
			{
				for (int32 h = 0; h < (int32)SlonkMind::EHail::Count; ++h)
				{
					const SlonkMind::EHail H = (SlonkMind::EHail)h; if (!SlonkMind::FMind::HasSense(H, Mood) || (H == SlonkMind::EHail::Greet && bCalls)) { continue; }
					Choice(Say.Row(), FOrder(TEXT("hail.say"), Her, h), SlonkMind::HailText(H, Mood), H == SlonkMind::EHail::Greet ? FString() : FString(UMissionPanel::OddsWord(With->OddsOf(H, Skill))).ToLower());
				}
				const AProceduralStarship* V = Cast<AProceduralStarship>(Her);
				if (Company && V && !With->IsAboutUs() && SlonkDesign::IsFleetClass(V->GetBuiltClass()) && !V->bStays) { Choice(Say.Row(), FOrder(TEXT("company.ask"), Her), TEXT("Ask her to join us")); }
			}
			// (With another waiting and a fight on there is a row too few: whoever is out there is then called out from beside the call for help.)
			if (Suspects && Out.Height() + Say.Height() + 1 + Suspects + 1 > Rows) { Suspects = -1; }
			const FString& Said = With->GetLastWords();
			Out.Prose(FMath::Clamp(Rows - 1 - FMath::Max(Suspects, 0) - Out.Height() - Say.Height(), 1, 2), Said.IsEmpty() ? With->StateText() : TEXT("\u201c") + Flat(Said) + TEXT("\u201d"), Said.IsEmpty() ? Dim : Ink);
			Out.Rows.Append(MoveTemp(Say.Rows));
		}
		else
		{
			TArray<AActor*> Who; TArray<FCornerPlaces::FWho> Likely; for (const UShipConductComponent* C : All) { Who.Add(C->GetOwner()); Likely.Add({ C->GetOwner(), Waits(*C) ? 0 : C->IsAboutUs() ? 1 : Us.Weapons && Us.Weapons->LockedTarget == C->GetOwner() ? 2 : 3, FarFrom(Us, C->GetOwner()) }); }
			Likely.StableSort([](const FCornerPlaces::FWho& A, const FCornerPlaces::FWho& B) { return A.Rank != B.Rank ? A.Rank < B.Rank : A.Far < B.Far; });
			for (AActor* Her : Settle(Us, ECornerTab::Comms, Likely, Rows - 1 - Suspects, Out.Places))
			{
				const UShipConductComponent* C = All[Who.Find(Her)]; const bool bWaits = Waits(*C); FCornerRow& R = Out.Row();
				R.Add(FCornerCell(TEXT("Hail ") + SlonkOrders::Named(Us, Her), bWaits ? InShort(*C) : SlonkWatch::SayRange(FarFrom(Us, Her)), bWaits ? Gold : Company && Company->Find(Her) ? Green : Sky).Does(FOrder(TEXT("hail.open"), Her))); R.Add(Rest(Her));
			}
			Others = All.Num() - Out.Rows.Num();
			if (All.Num() == 0) { Out.Row().Add(Line(TEXT("Nobody within hail"))); }
		}
		if (Suspects > 0) { Out.Row().Add(FCornerCell(TEXT("Call out whoever is there"), FString(UMissionPanel::OddsWord(Snares->Get().CallOdds(UShipConductComponent::SkillOf(Us)))).ToLower(), Gold).Does(Callout).Dull(!SlonkOrders::Why(Us, Callout).IsEmpty())); }
		FCornerRow& Foot = Out.Row(); Foot.Add(FCornerCell(TEXT("Call for help"), FString(), Ink, Others > 0 && Suspects >= 0 ? 0.8f : 1.f).Does(Help).Dull(!SlonkOrders::Why(Us, Help).IsEmpty()).Lit(Company && Company->InNeed())); if (Suspects < 0) { Foot.Add(FCornerCell(TEXT("Call them out"), FString(), Gold).Does(Callout).Dull(!SlonkOrders::Why(Us, Callout).IsEmpty())); }
		// (Three beside each other have no room for the whole of its name.)
		Foot.Add(FCornerCell(Suspects < 0 ? TEXT("Board") : TEXT("Hailing board"), Others <= 0 ? FString() : Suspects < 0 ? FString::Printf(TEXT("+%d"), Others) : FString::Printf(TEXT("%d more"), Others), Ink, Suspects < 0 ? 0.75f : 1.f).Does(FOrder(TEXT("board"), nullptr, 3)));
	}

	// ---- Science

	TArray<FThing> ThingsAbout(const AStarshipPawn& Us)
	{
		TArray<FThing> Things; const UScienceScannerComponent* Scan = Us.Scanner; AStarshipHUD* H = Us.PlayerHUD(); const UScienceLogSubsystem* Log = H ? H->ScienceLog() : nullptr; if (!Scan || !H) { return Things; }
		for (const FNavObject& O : H->GetNavObjects())
		{
			// (With the captain out of the chair the ship herself is one of what is about them; she is not about herself.)
			EScanKind Kind; if (!O.Actor || O.Actor == &Us || !UScienceScannerComponent::ClassifyTarget(O.Actor, Kind) || Things.ContainsByPredicate([&O](const FThing& X) { return X.A == O.Actor; })) { continue; }
			double Far = 0.0, Reach = 0.0; const bool bIn = Scan->InRange(O.Actor, Kind, Far, Reach); const ASpaceVessel* V = Cast<ASpaceVessel>(O.Actor);
			const bool bDone = UContactWatchComponent::KnownOf(&Us, O.Actor) == EContactKnown::Name && Log && Log->IsScanned(UScienceScannerComponent::KeyFor(O.Actor, V ? V->GetDisplayName() : O.Label));
			// (What is a whole system away is the chart's business.)
			if (Far > FMath::Max(Reach * 400.0, 3.0e12)) { continue; }
			Things.Add({ O.Actor, V ? UContactWatchComponent::Label(&Us, O.Actor) : O.Label, bDone ? 2 : bIn ? 0 : 1, Far });
		}
		Things.StableSort([](const FThing& A, const FThing& B) { return A.Rank != B.Rank ? A.Rank < B.Rank : A.Far < B.Far; });
		return Things;
	}

	bool Survey(const AStarshipPawn& Us, FString& System, int32& Done, int32& All)
	{
		AStarshipHUD* H = Us.PlayerHUD(); const UScienceLogSubsystem* Log = H ? H->ScienceLog() : nullptr; if (!Log) { return false; }
		TArray<FString> Keys; UScienceScannerComponent::SurveyKeys(Us.GetWorld(), Us.GetActorLocation(), System, Keys); Done = Log->CountScanned(Keys); All = Keys.Num(); return All > 0;
	}

	static void Science(AStarshipPawn& Us, FCornerReadout& Out)
	{
		const UScienceScannerComponent* Scan = Us.Scanner; AStarshipHUD* H = Us.PlayerHUD();
		if (!Scan) { Out.Row().Add(Line(TEXT("There is nothing aboard to scan with"))); return; }
		const bool bBusy = Scan->IsBusy(), bHeld = Scan->GetState() == EScanState::Held, bDown = Us.Movement && Us.Movement->bLanded;
		if (bBusy) { Out.Row().Add(FCornerCell(FString::Printf(TEXT("Stop: %s"), *(Cast<ASpaceVessel>(Scan->GetTarget()) ? UContactWatchComponent::Label(&Us, Scan->GetTarget()) : Scan->GetTargetLabel())), bHeld || Scan->IsJammed() ? Scan->GetStatusText() : Percent(Scan->GetProgress()), bHeld || Scan->IsJammed() ? Orange : Sky).Gauge(Scan->GetProgress()).Does(FOrder(TEXT("scan.stop"))).Lit(true)); }
		else if (bDown) { const FOrder Ground(TEXT("scan.this")); Out.Row().Add(FCornerCell(TEXT("Survey the ground"), FString(), Gold).Does(Ground).Dull(!SlonkOrders::Why(Us, Ground).IsEmpty())); }
		{
			const FOrder Sweep(TEXT("scan.sweep")), Probe(TEXT("probe.send")); const float Left = Scan->SweepSecondsLeft(); FCornerRow& R = Out.Row();
			R.Add(FCornerCell(TEXT("Sweep"), Left > 0.f ? FString::Printf(TEXT("%.0f s"), FMath::CeilToFloat(Left)) : FString(), Sky, 0.85f).Does(Sweep).Dull(!SlonkOrders::Why(Us, Sweep).IsEmpty()));
			R.Add(FCornerCell(TEXT("Send a probe"), FString(), Sky, 1.2f).Does(Probe).Dull(!SlonkOrders::Why(Us, Probe).IsEmpty()));
			const FOrder Search(TEXT("scan.search")); const bool bSearch = UReadingsComponent::Of(&Us) && UReadingsComponent::Of(&Us)->Doing() == UReadingsComponent::EWork::Search;
			R.Add(FCornerCell(TEXT("Search"), bSearch ? FString::Printf(TEXT("%.0f s"), FMath::CeilToFloat(UReadingsComponent::Of(&Us)->WorkLeft())) : FString(), Sky, 0.85f).Does(Search).Dull(!SlonkOrders::Why(Us, Search).IsEmpty()));
			R.Add(FCornerCell(TEXT("Log"), FString(), Ink, 0.5f).Does(FOrder(TEXT("board"), nullptr, 7)));
		}
		// What there is to be scanned: what can be reached and is not in the log yet, the nearest first; then the rest of the sort. (And
		// once there it keeps its place, though it be done with.)
		const TArray<FThing> Things = ThingsAbout(Us);
		TArray<FCornerPlaces::FWho> All; for (const FThing& T : Things) { All.Add({ T.A, T.Rank, T.Far }); }
		const int32 Room = Rows - Out.Rows.Num() - 1, Shown = All.Num() > Room ? Room - 1 : All.Num();
		for (const AActor* A : Settle(Us, ECornerTab::Science, All, Shown, Out.Places))
		{
			const FThing& T = *Things.FindByPredicate([A](const FThing& X) { return X.A == A; }); const FOrder O(TEXT("scan.this"), T.A); FCornerRow& R = Out.Row();
			FCornerCell C(First(T.Name), T.Rank == 2 ? FString(TEXT("in the log")) : T.Rank == 0 ? FString(TEXT("in range")) : H->FormatDistance(T.Far), T.Rank == 0 ? Gold : Dim); C.Lit(bBusy && Scan->GetTarget() == T.A);
			if (Scan->IsQuietlyOn(T.A)) { C.Opens(T.A); } else { C.Does(O).Dull(T.Rank != 0 || !SlonkOrders::Why(Us, O).IsEmpty()); }
			R.Add(C); R.Add(Rest(T.A));
		}
		if (Shown < All.Num()) { FCornerCell& C = Out.Row().Add(More(All.Num() - Shown, 0)); C.Text = TEXT("On the star chart"); }
		if (Things.Num() == 0) { Out.Row().Add(Line(TEXT("Nothing near enough to scan"))); }
		FString System; int32 Done = 0, Whole = 0; if (Survey(Us, System, Done, Whole)) { Out.Row().Add(FCornerCell(TEXT("The survey of ") + System, FString::Printf(TEXT("%d of %d"), Done, Whole), Lilac).Gauge((float)Done / Whole)); }
	}

	// ---- Mission

	FGoal GoalOf(const AStarshipPawn& Us, const UMissionSubsystem& All, const FMission& M)
	{
		FGoal G; if (All.TargetKindOf(M) == EMissionTarget::None) { return G; }
		G.bIs = true; G.Where = All.TargetNameOf(M); G.bHere = All.IsAtTarget(M); AStarshipHUD* H = Us.PlayerHUD(); if (!H) { return G; }
		const bool bAny = All.TargetKindOf(M) == EMissionTarget::Station && G.Where == TEXT("a starbase"); double Least = TNumericLimits<double>::Max();
		for (const FNavObject& O : H->GetNavObjects()) { if (!O.Actor || !(bAny ? O.Kind == ENavObjectKind::Station : O.Label.Equals(G.Where, ESearchCase::IgnoreCase))) { continue; } const double Far = FarFrom(Us, O.Actor); if (Far < Least) { Least = Far; G.To = O.Actor; } }
		G.Far = G.To ? Least : 0.0; G.bLaid = G.To && H->NavTarget == G.To; return G;
	}

	/** The star of a world that is on nobody's chart yet, where the star is. */
	static const FNavObject* StarFor(AStarshipHUD& H, const UMissionSubsystem& All, const FMission& M)
	{
		const FString Star = All.TargetKindOf(M) == EMissionTarget::World ? All.StarBy(All.TargetNameOf(M)) : FString(); if (Star.IsEmpty()) { return nullptr; }
		return H.GetNavObjects().FindByPredicate([&Star](const FNavObject& O) { return O.Actor && O.Label.Equals(Star, ESearchCase::IgnoreCase); });
	}

	static void Mission(AStarshipPawn& Us, FCornerReadout& Out)
	{
		const UMissionSubsystem* All = ULcarsPanel::SystemFor<UMissionSubsystem>(Us); AStarshipHUD* H = Us.PlayerHUD(); const FOrder Board(TEXT("board"), nullptr, 6);
		const FMission* M = All ? All->Objective() : nullptr; int32 Others = 0;
		if (M)
		{
			Out.Row().Add(FCornerCell(M->Title, FString(), Gold).Does(FOrder(TEXT("mission.show"), nullptr, M->Id)));
			const FMissionStage* St = M->Stages.IsValidIndex(M->Stage) ? &M->Stages[M->Stage] : nullptr;
			Out.Prose(3, Flat(St && !St->Text.IsEmpty() ? St->Text : M->Brief), Ink);
			if (const FGoal G = GoalOf(Us, *All, *M); G.bIs)
			{
				// Where it is to be done: there, or a course for it.
				FCornerRow& R = Out.Row();
				if (G.bHere) { R.Add(FCornerCell(First(G.Where), TEXT("in range"), Green)); if (G.To) { R.Add(Rest(G.To)); } }
				else if (G.To) { R.Add(FCornerCell((G.bLaid ? TEXT("On course for ") : TEXT("Course for ")) + G.Where, H->FormatDistance(G.Far), Sky).Does(FOrder(TEXT("course.lay"), G.To)).Lit(G.bLaid)); R.Add(Rest(G.To)); }
				else if (const FNavObject* Star = StarFor(*H, *All, *M)) { R.Add(FCornerCell(TEXT("Course for ") + Star->Label, TEXT("the star of ") + First(G.Where), Sky).Does(FOrder(TEXT("course.lay"), Star->Actor.Get())).Lit(H->NavTarget == Star->Actor.Get())); }
				else { R.Add(FCornerCell(First(G.Where), TEXT("off our charts"), Dim)); }
			}
			for (const FMission* O : All->Active()) { if (O == M) { continue; } if (Out.Height() >= Rows - 1) { ++Others; } else { Out.Row().Add(FCornerCell(O->Title, All->TargetNameOf(*O), Peach).Does(FOrder(TEXT("mission.show"), nullptr, O->Id))); } }
		}
		else { Out.Row().Add(Line(TEXT("No mission in hand"))); }
		const int32 Offers = All ? All->Open().Num() - All->Active().Num() : 0, Unread = All ? All->Unread() : 0;
		FCornerRow& Foot = Out.Row(); Foot.Add(FCornerCell(TEXT("Board"), Others > 0 ? FString::Printf(TEXT("%d more in hand"), Others) : Offers > 0 ? FString::Printf(TEXT("%d offered"), Offers) : FString(), Gold).Does(Board));
		if (Unread > 0) { Foot.Add(FCornerCell(TEXT("Messages"), FString::Printf(TEXT("%d unread"), Unread), Gold).Does(FOrder(TEXT("mission.page"), nullptr, UMissionPanel::Inbox))); }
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
