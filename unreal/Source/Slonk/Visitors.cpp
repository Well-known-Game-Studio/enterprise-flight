#include "Visitors.h"
#include "ContactWatch.h"
#include "CrewRoster.h"
#include "EngineUtils.h"
#include "Engine/GameInstance.h"
#include "Missions.h"
#include "PlanetBody.h"
#include "SpaceTarget.h"
#include "ShipConduct.h"
#include "ShipSystemsComponent.h"
#include "SnareComponent.h"
#include "SpaceTraffic.h"
#include "StarSystem.h"
#include "StarshipMovementComponent.h"
#include "StarshipPawn.h"
#include "VesselDesign.h"
#include "WarpDriveComponent.h"

using namespace SlonkMind;

namespace SlonkVisits
{

EStarshipClass Caller(const FVector& Ly, FRandomStream& Rng)
{
	using C = EStarshipClass; using P = SlonkPowers::EPower;
	struct FOdds { float Weight; C Class; };
	auto Draw = [&Rng](TConstArrayView<FOdds> Of)
	{
		float All = 0.f; for (const FOdds& O : Of) { All += O.Weight; }
		float At = Rng.FRand() * All; for (const FOdds& O : Of) { At -= O.Weight; if (At <= 0.f) { return O.Class; } }
		return Of.Last().Class;
	};
	// (About home they are friends and traders, and an empire's ship is there by leave.)
	static const FOdds Home[] = { { 3.f, C::Freighter }, { 1.6f, C::VulcanSurvey }, { 1.f, C::VulcanCruiser }, { 1.2f, C::AndorianEscort }, { 1.f, C::AndorianCruiser }, { 0.6f, C::AndorianPatrol },
		{ 0.8f, C::TellariteCruiser }, { 1.6f, C::TellariteFreighter }, { 0.5f, C::TellariteTug }, { 1.2f, C::OrionMerchant }, { 0.3f, C::D7 }, { 0.15f, C::RomulanScout } };
	static const FOdds Between[] = { { 1.8f, C::Freighter }, { 0.8f, C::VulcanSurvey }, { 0.5f, C::AndorianEscort }, { 0.6f, C::AndorianCruiser }, { 0.5f, C::TellariteCruiser }, { 1.f, C::TellariteFreighter },
		{ 1.4f, C::OrionMerchant }, { 1.3f, C::OrionPirate }, { 0.7f, C::OrionInterceptor }, { 1.f, C::D7 }, { 0.6f, C::Ktinga }, { 0.6f, C::RomulanBirdOfPrey }, { 0.6f, C::RomulanScout }, { 0.3f, C::RomulanStormwing } };
	static const FOdds Klingons[] = { { 3.f, C::D7 }, { 2.f, C::Ktinga }, { 0.4f, C::KtingaFlagship }, { 1.f, C::OrionMerchant }, { 0.4f, C::OrionPirate }, { 0.3f, C::Freighter } };
	static const FOdds Romulans[] = { { 2.5f, C::RomulanBirdOfPrey }, { 1.5f, C::RomulanStormwing }, { 1.5f, C::RomulanScout }, { 1.5f, C::RomulanEscort }, { 0.5f, C::Dderidex }, { 0.15f, C::RomulanHeavyWarbird }, { 0.5f, C::OrionMerchant } };
	const P Holds = SlonkPowers::Holder(Ly);
	return Holds == P::Klingon ? Draw(Klingons) : Holds == P::Romulan ? Draw(Romulans) : Ly.Size() < 9.0 ? Draw(Home) : Draw(Between);
}

FString Recollection(EVoice Voice, EShipDeed Deed, const FString& At)
{
	// (Looked through against her word. Starfleet's do not mind, and a trader has said that her papers are in order.)
	if (Deed == EShipDeed::Scanned)
	{
		const TCHAR* Of = Voice == EVoice::Klingon ? TEXT("You looked through my ship {at} when I had told you not to. I have had my shields seen to since, Captain. Try it again.")
			: Voice == EVoice::Romulan ? TEXT("You were so very curious about us {at}. I have taken an interest in you, in return.")
			: Voice == EVoice::Orion ? TEXT("It's the one who can't keep their sensors to themselves! My holds are empty, before you ask. They are. Don't look.")
			: Voice == EVoice::Andorian ? TEXT("You went through my ship {at} like a customs man. I would sooner that you had asked me.")
			: Voice == EVoice::Vulcan ? TEXT("You scanned us {at} over our objection. We have since published the results, to save you the trouble.")
			: Voice == EVoice::Tellarite ? TEXT("You! You poked about in my ship {at}! Well? What did you find? I have been wondering ever since!")
			: Voice == EVoice::Stranger ? TEXT("You are the ones who looked into us {at}. We have thought about it. We should like to look into you.") : TEXT("");
		return FString(Of).Replace(TEXT("{at}"), *At);
	}
	// Fired on (or fought); struck to us and let go; talked; had us at her mercy; was helped.
	enum EPart { Wronged, Spared, Talked, BeatUs, Helped, Parts };
	const int32 Part = Deed == EShipDeed::FiredOn || Deed == EShipDeed::DroveThem ? Wronged : Deed == EShipDeed::Spared ? Spared : Deed == EShipDeed::Talked || Deed == EShipDeed::Withdrew ? Talked
		: Deed == EShipDeed::BeatUs || Deed == EShipDeed::DroveUs ? BeatUs : Deed == EShipDeed::Helped ? Helped : Parts;
	if (Part == Parts) { return FString(); }
	const TCHAR* Line = TEXT("");
	switch (Voice)
	{
	case EVoice::Klingon:
	{
		static const TCHAR* L[Parts] = { TEXT("You fired on my ship {at}. I have had time to think of what I would say to you, and I find that I would rather not talk."), TEXT("You held your fire {at}, Captain. My crew lives, and some of them have stopped complaining of it."),
			TEXT("You again. You talked {at}, and I listened. Do not make a habit of it."), TEXT("You are mended. Good. It gave me no pleasure to watch you limp away {at}."), TEXT("You came when we called, {at}. There is a song about it. You are in the second verse.") };
		Line = L[Part]; break;
	}
	case EVoice::Romulan:
	{
		static const TCHAR* L[Parts] = { TEXT("There is the matter of what you did {at}, Captain. It was not forgotten. It was filed."), TEXT("You chose not to finish it, {at}. It has been the subject of some discussion at home."),
			TEXT("We spoke {at}, Captain, and nobody died of it. One hopes that the experiment can be repeated."), TEXT("Your charts were most accurate, Captain. Our compliments to your navigator."), TEXT("We have not forgotten what you did for us {at}. It is most inconvenient.") };
		Line = L[Part]; break;
	}
	case EVoice::Orion:
	{
		static const TCHAR* L[Parts] = { TEXT("You put holes in my ship {at}, Starfleet! Holes cost money."), TEXT("It's you! You could have had the lot of us {at}, and you let us go. My mother sends her love."),
			TEXT("The talkers! See, everybody, this is the one I told you about. Nobody hurt, nobody poorer. That's how it's done."), TEXT("Enterprise! You got home, then. No hard feelings? Your spares fetched a very good price."), TEXT("Drinks are on us, Captain, any port, any day. We've not forgotten who came {at}.") };
		Line = L[Part]; break;
	}
	case EVoice::Andorian:
	{
		static const TCHAR* L[Parts] = { TEXT("You fired on us {at}. I have brought you the question that my people put to me. Why?"), TEXT("You had us {at}, and you stayed your hand. That is no small thing, where I come from."),
			TEXT("We parted well {at}. Let us see whether we can do it twice."), TEXT("You look better than you did {at}, Captain. I am glad of it. I was not proud of that fight."), TEXT("You came to us {at}. My house is yours, Captain. It is cold, but it is yours.") };
		Line = L[Part]; break;
	}
	case EVoice::Vulcan:
	{
		static const TCHAR* L[Parts] = { TEXT("You fired on this ship {at}. We have not had an explanation. We should be interested to hear one."), TEXT("You ceased fire {at} when nothing obliged you to. It was noted, and approved of."),
			TEXT("Our conversation {at} was satisfactory. We see no reason why this one should be otherwise."), TEXT("You have made repairs since we saw you {at}. That is well."), TEXT("You gave us assistance {at}. Gratitude is an emotion. We merely mention the fact.") };
		Line = L[Part]; break;
	}
	case EVoice::Tellarite:
	{
		static const TCHAR* L[Parts] = { TEXT("So it's you! You shot at us {at}, and badly! I have had a speech ready ever since!"), TEXT("You let us go {at}. I told my crew that it was incompetence. They say it was manners. Which was it?"),
			TEXT("Enterprise! I haven't had so good an argument since we met {at}."), TEXT("Ha! Still flying? I had money on it that you weren't."), TEXT("You came when we called, {at}. You were late, and I have complained of it to nobody.") };
		Line = L[Part]; break;
	}
	case EVoice::Trader:
	{
		static const TCHAR* L[Parts] = { TEXT("That's them. That's the ship that fired on us {at}. Keep us well clear of them."), TEXT("Enterprise. After what happened {at} I told my people that we'd seen the last of you. I'd hoped it, anyway."),
			TEXT("Morning, Enterprise. No trouble today, any more than there was {at}, I hope."), TEXT(""), TEXT("Enterprise! We'd not be here but for what you did {at}. There's a picture of your ship in our galley.") };
		Line = L[Part]; break;
	}
	default: break;
	}
	return FString(Line).Replace(TEXT("{at}"), *At);
}

const FShipMemory* WhoComesBack(const TArray<FShipMemory>& Ships, double Stardate, const FString& Here, bool bHurt, FRandomStream& Rng)
{
	const FShipMemory* Best = nullptr; float Cause = 0.f;
	for (const FShipMemory& M : Ships)
	{
		// (Starfleet's ships have business of their own, and a people nobody has named has no name to come back by.)
		const EStarshipClass Class = (EStarshipClass)M.Class; const SlonkPowers::EPower P = SlonkPowers::Of(Class);
		if (M.bLost || M.bSpokenOf || P == SlonkPowers::EPower::None || SlonkDesign::IsFleetClass(Class) || M.Name.IsEmpty()) { continue; }
		// (Either way: a calendar begun again has its past ahead of it.)
		if (FMath::Abs(Stardate - M.Stardate) < DaysToThink || (bHurt && (EShipDeed)M.LastDeed == EShipDeed::BeatUs)) { continue; }
		const FNature N = NatureOf(Class, M.Seed);
		if (Recollection(N.Voice, (EShipDeed)M.LastDeed, TEXT("there")).IsEmpty()) { continue; }
		// The strongest feelings come first, and the nearest home to where it was; a timid one that was wronged keeps away.
		if (M.Regard < 0.f && (N.Temper == ETemper::Meek || N.Temper == ETemper::Wary)) { continue; }
		const float C = (0.2f + FMath::Abs(M.Regard)) * (M.System == Here ? 1.5f : 1.f) * Rng.FRandRange(0.6f, 1.4f);
		if (C > Cause) { Cause = C; Best = &M; }
	}
	return Best;
}

}

// ---------------------------------------------------------------------------------------------------------------------

AProceduralStarship* ASpaceTraffic::CallVisitor(const AStarshipPawn& Us, FRandomStream& Rng, const FShipMemory* Back, TOptional<EStarshipClass> Class)
{
	UWorld* World = GetWorld(); if (!World) { return nullptr; }
	// (She cannot come by while she is here.)
	if (Back) { for (TActorIterator<ASpaceVessel> It(World); It; ++It) { if (!It->IsDying() && It->GetDisplayName() == Back->Name) { UE_LOG(LogTemp, Log, TEXT("Visitors: the %s is here already"), *Back->Name); return nullptr; } } }
	const double T0 = FPlatformTime::Seconds();
	const FVector Here = Us.GetActorLocation(), Ly = AStarSystem::LyFromHome(World, Here);
	const EStarshipClass What = Back ? (EStarshipClass)Back->Class : Class.Get(SlonkVisits::Caller(Ly, Rng));
	const FNature Nature = NatureOf(What, Back ? Back->Seed : 1);
	const UStandingSubsystem* Standing = UStandingSubsystem::Get(this);
	const SlonkPowers::EPower Hers = SlonkPowers::Of(What);
	const FName Key = SlonkPowers::KeyOf(Hers);
	const float Regard = FMath::Clamp((Standing ? Standing->With(Key) : SlonkPowers::FirstRegard(Key)) + (Back ? Back->Regard : 0.f), -1.f, 1.f);
	// A patrol in her own people's space comes to see who we are; one that knows us comes to say so; a friend may pass the time of day.
	const bool bPatrol = Hers == SlonkPowers::Holder(Ly) && Hers != SlonkPowers::EPower::None && Regard < 0.3f, bToUs = Back || bPatrol || (Regard > 0.35f && Rng.FRand() < 0.4f);
	const double Off = bToUs ? (Regard < 0.3f && Nature.SpaceCm > 0.0 ? Nature.SpaceCm * Rng.FRandRange(0.5f, 0.75f) : Rng.FRandRange(3.0e7f, 8.0e7f)) : Rng.FRandRange(1.5e8f, 9.0e8f);
	FVector Way = Rng.GetUnitVector(); Way.Z *= 0.4; Way = Way.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	FVector At = Here + Way * Off;
	// (Clear of a world and its air: over our side of it, or she would come out of warp behind it or in it.)
	for (TActorIterator<APlanetBody> It(World); It; ++It)
	{
		const FVector Up = At - It->GetActorLocation(); const double Clear = It->GetRadiusCm() * 1.05 + 6.0e7;
		if (Up.Size() < Clear) { At = It->GetActorLocation() + ((Here - It->GetActorLocation()).GetSafeNormal() * 0.8 + Up.GetSafeNormal() * 0.6).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector) * FMath::Max(Clear, (Here - It->GetActorLocation()).Size()); }
	}
	// Out of the dark, from the far side of where she is going.
	const FVector From = At + (At - Here).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector) * 6.0e13;
	AProceduralStarship* Ship = SpawnShip(What, From, Rng, Back);
	if (!Ship) { return nullptr; }
	Ship->bPassing = true;
	Ship->CruiseSpeed = Rng.FRandRange(1.0e6f, 2.5e6f); Ship->PatrolRadiusCm = bToUs ? 1.2e7 : 8.0e7;
	Ship->WarpTo(At);
	if (Ship->Conduct && bToUs) { Ship->Conduct->HasWords(); }
	FVisit& V = Visits.AddDefaulted_GetRef(); V.Ship = Ship; V.StaysFor = Rng.FRandRange(300.f, 700.f);
	UE_LOG(LogTemp, Log, TEXT("Visitors: %s (%s) comes by%s, %.0f km off; regard %.2f; made in %.0f ms"), *Ship->GetDisplayName(), SlonkDesign::ClassName(What), Back ? TEXT(" again") : bPatrol ? TEXT(" on patrol") : bToUs ? TEXT(" to us") : TEXT(""),
		FVector::Dist(At, Here) / 1.0e5, Regard, (FPlatformTime::Seconds() - T0) * 1000.0);
	return Ship;
}

void ASpaceTraffic::SeeOff(AProceduralStarship& Ship, float StaysFor)
{
	Ship.bPassing = true;
	if (Visits.ContainsByPredicate([&](const FVisit& V) { return V.Ship.Get() == &Ship; })) { return; }
	FVisit& V = Visits.AddDefaulted_GetRef(); V.Ship = &Ship; V.StaysFor = StaysFor;
}

bool ASpaceTraffic::HasHandsFull(const AStarshipPawn& Us)
{
	const UGameInstance* Game = Us.GetGameInstance(); const UMissionSubsystem* Orders = Game ? Game->GetSubsystem<UMissionSubsystem>() : nullptr;
	return Orders && Orders->HasHandsFull();
}

bool ASpaceTraffic::IsElsewhere(const AStarshipPawn& Us) const
{
	const FVector Here = Us.GetActorLocation();
	for (const TObjectPtr<ASpaceVessel>& S : Spawned) { const AProceduralStarship* P = Cast<AProceduralStarship>(S); if (IsValid(P) && P->bStays && FVector::Dist(P->GetActorLocation(), Here) < 1.0e8) { return true; } }
	for (TActorIterator<ASpaceTarget> It(GetWorld()); It; ++It) { if (It->GetClass() != ASpaceTarget::StaticClass() && FVector::Dist(It->GetActorLocation(), Here) < 1.0e9) { return true; } }
	return false;
}

void ASpaceTraffic::TickVisitors(float Dt)
{
	const UContactWatchComponent* Watch = UContactWatchComponent::Of(this);
	const AStarshipPawn* Us = Watch ? Cast<AStarshipPawn>(Watch->GetOwner()) : nullptr;
	if (!Us) { return; }
	const FVector Here = Us->GetActorLocation();
	const bool bAtWarp = Us->WarpDrive && Us->WarpDrive->IsWarpEngaged();
	// (From the end of the last one, however it came about.)
	SinceSnare = Us->Snares && Us->Snares->IsOn() && (Us->Snares->Get().GetKind() != SlonkSnare::EKind::Call || Us->Snares->Get().MeansHarm()) ? 0.f : SinceSnare + Dt;
	for (int32 i = Visits.Num() - 1; i >= 0; --i)
	{
		FVisit& V = Visits[i]; AProceduralStarship* S = V.Ship.Get();
		if (!S || S->IsDying()) { Visits.RemoveAt(i); continue; }
		const double Off = FVector::Dist(S->GetActorLocation(), Here);
		const bool bBusy = S->Conduct && S->Conduct->IsEngaged();
		// Far from us, and about nothing of ours, she is gone. (So far off that she is not drawn, whatever she was about.)
		if (!S->IsInWarp() && (Off > 1.0e13 || (!bBusy && V.bGoing && Off > 2.0e10))) { Spawned.Remove(S); S->Destroy(); Visits.RemoveAt(i); continue; }
		if (V.bGoing) { continue; }
		// (What was between us being settled, there is nothing to keep her.)
		if (V.bBusy && !bBusy) { V.StaysFor = FMath::Min(V.StaysFor, 45.f); }
		V.bBusy = bBusy;
		if (S->IsInWarp()) { continue; }
		V.StaysFor -= Dt;
		if (Off > 4.0e10) { V.bGoing = true; }
		// (Without an engine she stays where she is, until we have gone.)
		else if (V.StaysFor <= 0.f && !bBusy && !S->IsTractored() && S->HasDrive()) { V.bGoing = true; S->GoFrom((S->GetActorLocation() - Here).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector)); }
	}
	// One at a time and then another, when there is nothing else going on: not at warp or between the stars, nor with the ship on the ground.
	const AStarSystem* In = AStarSystem::Nearest(GetWorld(), Here);
	if (!In || bAtWarp || In->DistanceFrom(Here) > 80.0 * AStarSystem::AuCm) { return; }
	if (In->SystemName != VisitSystem) { VisitSystem = In->SystemName; VisitTimer = VisitRng.FRandRange(80.f, 220.f); }
	VisitTimer -= Dt;
	if (VisitTimer > 0.f || Visits.Num() >= 2 || !bVisitors) { return; }
	if ((Us->Movement && (Us->Movement->bLanded || Us->Movement->IsLow())) || UShipConductComponent::AboutUs(this) || Watch->IsThreatened()) { VisitTimer = 20.f; return; }
	// (Nor beside a ship that is there for the sake of a mission, nor while there is anything else out here to be looked at.)
	if (IsElsewhere(*Us)) { VisitTimer = 30.f; return; }
	if (HasHandsFull(*Us)) { VisitTimer = 30.f; return; }
	// (Nor while somebody lies in wait for us, or calls.)
	if (Us->Snares && Us->Snares->IsOn()) { VisitTimer = 60.f; return; }
	VisitTimer = VisitRng.FRandRange(260.f, 620.f);
	// Now and then it is not a visitor, but somebody who does not mean to be seen, or somebody who calls.
	if (Us->Snares && !(Us->Systems && Us->Systems->IsCrippled()))
	{
		const SlonkSnare::EKind Kind = SlonkSnare::Draw(SlonkSnare::OddsAt(AStarSystem::LyFromHome(GetWorld(), Here)), SinceSnare, VisitRng.FRand());
		// (Too soon after the last ambush, whoever calls means it.)
		if (Kind != SlonkSnare::EKind::None && Us->Snares->Set(Kind, VisitRng, SinceSnare < SlonkSnare::ApartSeconds ? TOptional<bool>(false) : TOptional<bool>())) { return; }
	}
	const UStandingSubsystem* Standing = UStandingSubsystem::Get(this); const UGameInstance* GI = GetGameInstance();
	const UCrewRosterSubsystem* Roster = GI ? GI->GetSubsystem<UCrewRosterSubsystem>() : nullptr;
	const FShipMemory* Back = Standing && Roster && VisitRng.FRand() < 0.5f ? SlonkVisits::WhoComesBack(Standing->GetShips(), Roster->GetStardate(), In->SystemName, Us->Systems && Us->Systems->IsCrippled(), VisitRng) : nullptr;
	if (Back && Spawned.ContainsByPredicate([&](const TObjectPtr<ASpaceVessel>& S) { return IsValid(S) && S->GetDisplayName() == Back->Name; })) { Back = nullptr; }
	const TOptional<FShipMemory> Kept = Back ? TOptional<FShipMemory>(*Back) : TOptional<FShipMemory>();
	CallVisitor(*Us, VisitRng, Kept.GetPtrOrNull());
}
