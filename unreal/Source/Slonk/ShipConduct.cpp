#include "ShipConduct.h"
#include "Components/BoxComponent.h"
#include "HullScarComponent.h"
#include "ContactWatch.h"
#include "CrewRoster.h"
#include "EngineUtils.h"
#include "Engine/GameInstance.h"
#include "Fleet.h"
#include "FleetCompany.h"
#include "FloatingOriginComponent.h"
#include "Kismet/GameplayStatics.h"
#include "PhaserBeam.h"
#include "PhotonTorpedo.h"
#include "PlanetBody.h"
#include "ScienceScannerComponent.h"
#include "ShipSystemsComponent.h"
#include "Snare.h"
#include "SnareComponent.h"
#include "Standing.h"
#include "StarBody.h"
#include "StarSystem.h"
#include "StarshipMovementComponent.h"
#include "StarshipPawn.h"
#include "StarshipWeaponsComponent.h"
#include "VesselDesign.h"
#include "Visitors.h"
#include "WarpDriveComponent.h"

using namespace SlonkMind;

static AStarshipPawn* TheEnterprise(const UObject* Context)
{
	const UContactWatchComponent* W = UContactWatchComponent::Of(Context);
	return W ? Cast<AStarshipPawn>(W->GetOwner()) : nullptr;
}

static FString SystemAt(UWorld* World, const FVector& At) { const AStarSystem* S = World ? AStarSystem::Nearest(World, At) : nullptr; return S ? S->SystemName : FString(); }

UShipConductComponent::UShipConductComponent() { PrimaryComponentTick.bCanEverTick = false; }

AProceduralStarship* UShipConductComponent::Ship() const { return CastChecked<AProceduralStarship>(GetOwner()); }

void UShipConductComponent::EndPlay(const EEndPlayReason::Type Reason) { StopBeam(); Super::EndPlay(Reason); }

UShipConductComponent* UShipConductComponent::AboutUs(const UObject* Context)
{
	const AStarshipPawn* Us = TheEnterprise(Context);
	UShipConductComponent* Best = nullptr; double At = NoticeCm;
	if (!Us) { return nullptr; }
	for (TActorIterator<AProceduralStarship> It(Us->GetWorld()); It; ++It)
	{
		if (!It->Conduct || It->IsDying() || It->IsAway() || !It->Conduct->IsAboutUs()) { continue; }
		// (One that slips off unseen is not to be known of by the clock.)
		if (It->IsCloakActive() && It->Conduct->Mind.GetMood() == EMood::Leaving) { continue; }
		// (One that waits for an answer comes before a nearer one that does not.)
		const double D = FVector::Dist(It->GetActorLocation(), Us->GetActorLocation()) * (It->Conduct->Mind.AwaitsAnswer() ? 0.1 : 1.0);
		if (D < At) { At = D; Best = It->Conduct; }
	}
	return Best;
}

bool UShipConductComponent::IsAboutUs() const { const AStarshipPawn* Us = Cast<AStarshipPawn>(Foe.Get()); return IsEngaged() && Us && !Us->IsShuttle(); }

bool UShipConductComponent::HasFire() const { const AProceduralStarship* S = Ship(); return S->BeamOutput() > 0.f || S->LauncherOutput() > 0.f; }

void UShipConductComponent::SetFoe(AActor* InFoe)
{
	if (InFoe == Foe.Get() && bMinded) { return; }
	const AProceduralStarship* S = Ship();
	if (bAbreast && !(InFoe && InFoe->IsA<AStarshipPawn>())) { FallBack(); }
	// (Where we were when she was last put in her place by us is known.)
	Foe = InFoe; bFoeSeen = bAbreast; bMinded = InFoe != nullptr; bToldBegan = bToldSpared = bFought = bDefied = false; SaidCount = 0; LowFor = BlindFor = RoundFor = 0.f; Behind = nullptr; Track.Forget();
	Mind.Begin(NatureOf(S->GetBuiltClass(), S->Seed), S->Seed, HasFire() ? 0.f : Mind.SpentFor()); Helm.Begin(S->Seed);
}

// ---------------------------------------------------------------------------------------------------------------------
// What she sees

float UShipConductComponent::MightOfUs(const AStarshipPawn& Us)
{
	const float Guns = Us.Weapons ? 50.f : 0.f;
	float Shields = 0.f; for (const float F : Us.ShieldFacing) { Shields += F; }
	return FNature::MightOf(Guns, Us.HullIntegrity * 2.f + Shields * (Us.GetShieldsUp() > 0.5f ? 1.f : 0.5f));
}

FOther UShipConductComponent::Look() const
{
	FOther O;
	const AProceduralStarship* S = Ship(); const AActor* F = Foe.Get();
	if (!F) { O.bGone = true; return O; }
	// (After somebody, she is as far off as she was when she last moved. They have moved since, and she is about to; at the speeds that we go
	// that is hundreds of kilometres, and more of them the slower the frames come.)
	O.RangeCm = bFoeSeen && (bFlying || bAbreast) ? FVector::Dist(FoeLast, S->UniverseOf(S->GetActorLocation())) : FVector::Dist(F->GetActorLocation(), S->GetActorLocation());
	float Theirs = 0.f, Ours = Mind.GetNature().Might();
	if (const AStarshipPawn* Us = Cast<AStarshipPawn>(F))
	{
		O.bLocked = Us->Weapons && Us->Weapons->LockedTarget == S;
		O.bScans = UScienceScannerComponent::IsOpenlyOn(*S);
		O.bGone = (Us->WarpDrive && Us->WarpDrive->IsWarpEngaged()) || LowFor > 45.f || BlindFor > LostSeconds;
		O.bBeaten = Us->HullIntegrity <= 1.01f || (Us->Systems && Us->Systems->IsCrippled() && !bDefied);
		Theirs = MightOfUs(*Us);
	}
	else if (const AProceduralStarship* V = Cast<AProceduralStarship>(F))
	{
		O.bLocked = V->Conduct && V->Conduct->Foe.Get() == S && V->Conduct->Mind.GetMood() == EMood::Fighting;
		O.bGone = V->IsDying() || V->IsAway() || V->IsInWarp() || V->GetCloakPhase() >= 1.f;
		O.bBeaten = V->HadStruck();
		Theirs = NatureOf(V->GetBuiltClass(), V->Seed).Might() * FMath::Max(V->Health / FMath::Max(V->MaxHealth, 1.f), 0.1f);
	}
	else if (const ASpaceVessel* W = Cast<ASpaceVessel>(F)) { O.bGone = W->IsDying(); Theirs = FMath::Sqrt(FMath::Max(W->Health, 0.f) * 30.f); }
	// Whoever stands by either of them counts.
	for (const TWeakObjectPtr<ASpaceVessel>& N : Near)
	{
		const AProceduralStarship* V = Cast<AProceduralStarship>(N.Get());
		if (!V || V == S || V == F || V->IsDying() || V->IsAway() || !V->Conduct || V->Aboard == 0) { continue; }
		const float Worth = NatureOf(V->GetBuiltClass(), V->Seed).Might();
		if (SlonkPowers::AreTogether(*V, *S)) { Ours += Worth; } else if (V->Conduct->Foe.Get() == S && V->Conduct->IsEngaged()) { Theirs += Worth; }
	}
	O.Might = Theirs / FMath::Max(Ours, 1.f);
	return O;
}

FOwn UShipConductComponent::Self() const
{
	const AProceduralStarship* S = Ship();
	FOwn Own;
	Own.Hull = S->Health / FMath::Max(S->MaxHealth, 1.f); Own.Shields = S->MaxShields > 0.f ? S->Shields / S->MaxShields : 0.f;
	// (What she has left to fight and to run with is another matter than how much of her is left.)
	Own.bArmed = HasFire(); Own.bAdrift = !S->HasDrive();
	// (A ship that is there for the sake of something else keeps to it, and minds nobody till she is hurt.)
	if (S->bStays || !Cast<AStarshipPawn>(Foe.Get())) { return Own; }
	const UStandingSubsystem* Standing = UStandingSubsystem::Get(this);
	Own.Regard = Standing ? Standing->WithShip(*S) : SlonkPowers::FirstRegard(SlonkPowers::KeyOf(*S));
	const SlonkPowers::EPower Hers = SlonkPowers::Of(S->GetBuiltClass());
	Own.bHome = Hers != SlonkPowers::EPower::None && GetWorld() && SlonkPowers::Holder(AStarSystem::LyFromHome(GetWorld(), S->GetActorLocation())) == Hers;
	return Own;
}

float UShipConductComponent::RegardForUs() const
{
	const AProceduralStarship* S = Ship(); const UStandingSubsystem* Standing = UStandingSubsystem::Get(this);
	const float Hers = Standing ? Standing->WithShip(*S) : SlonkPowers::FirstRegard(SlonkPowers::KeyOf(*S));
	const UFleetSubsystem* F = UFleetSubsystem::Get(this);
	const FFleetShip* R = F && SlonkDesign::IsFleetClass(S->GetBuiltClass()) ? F->Find(S->GetDisplayName()) : nullptr;
	return FMath::Clamp(Hers + (R ? R->Relation : 0.f), -1.f, 1.f);
}

void UShipConductComponent::LookAbout()
{
	const AProceduralStarship* S = Ship(); const FVector Here = S->GetActorLocation();
	Near.Reset(); Over = nullptr;
	for (TActorIterator<ASpaceVessel> It(GetWorld()); It; ++It) { if (*It != S && !It->IsDying() && FVector::DistSquared(It->GetActorLocation(), Here) < FMath::Square(HelpCm)) { Near.Add(*It); } }
	double Best = 5.0e8;
	for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It) { const double A = FVector::Dist(It->GetActorLocation(), Here) - It->GetRadiusCm(); if (A < Best) { Best = A; Over = *It; } }
}

// ---------------------------------------------------------------------------------------------------------------------
// What she makes of it

void UShipConductComponent::Struck(float Share, AActor* By)
{
	AProceduralStarship* S = Ship();
	// (A ship with nobody aboard takes no notice, and nobody takes her part.)
	if (!By || By == S || S->Aboard == 0 || !S->AmbushPair.IsNone()) { return; }
	if (IsLying()) { GetUp(); }
	// (A craft of ours is ours.)
	if (const AStarshipPawn* P = Cast<AStarshipPawn>(By)) { if (P->IsShuttle()) { if (AStarshipPawn* Us = TheEnterprise(this)) { By = Us; } } }
	// Somebody else has the first claim on her while the fight she is in goes on (but not when it is for us that she is in it).
	const bool bOurs = By->IsA<AStarshipPawn>();
	if (By != Foe.Get() && IsEngaged() && Mind.GetMood() == EMood::Fighting && Foe.IsValid() && !(bCompany && bOurs)) { return; }
	// What one who is with us had on its way, when it was settled between us, is nobody's deed. And having struck to one of them she has
	// struck to us, so that a shot of ours is what it would be if she had struck to us herself.
	if (By != Foe.Get() && Foe.IsValid() && (S->HadStruck() || IsSettled()) && UFleetCompanyComponent::SideOf(By).Contains(Foe.Get()))
	{
		if (bOurs) { Mind.Struck(Share); RaiseAlarm(*S, By); }
		return;
	}
	// And running from us, she runs from all of us: a parting shot from one who is with us does not begin it all over again.
	if (By != Foe.Get() && Cast<AStarshipPawn>(Foe.Get()) && Mind.GetMood() == EMood::Leaving && UFleetCompanyComponent::SideOf(By).Contains(Foe.Get()))
	{
		Mind.Struck(Share); RaiseAlarm(*S, By);
		return;
	}
	// (Fired on by us, she takes no more orders from us.)
	if (bCompany && bOurs) { bOnOrders = false; }
	SetFoe(By);
	// (Who is with her, and who with them, is the first thing that she weighs.)
	if (!IsEngaged()) { LookAbout(); ThinkTimer = 0.f; }
	if (const AStarshipPawn* Us = Cast<AStarshipPawn>(By)) { bDefied = bDefied || (Us->Systems && Us->Systems->IsCrippled() && Us->HullIntegrity > 1.01f); }
	Mind.Struck(Share);
	RaiseAlarm(*S, By);
}

void UShipConductComponent::Looked()
{
	if (!bMinded || bCompany || Ship()->bStays || !Cast<AStarshipPawn>(Foe.Get())) { return; }
	const EMood Was = Mind.GetMood();
	if (!Mind.Looked(Look(), Self())) { return; }
	if (UStandingSubsystem* Standing = UStandingSubsystem::Get(this)) { Standing->Note(EShipDeed::Scanned, *Ship(), SystemAt(GetWorld(), Ship()->GetActorLocation())); }
	Follow(Was);
}

bool UShipConductComponent::ResentsScan() const
{
	const AProceduralStarship* S = Ship();
	if (bCompany || S->bStays || IsEngaged() || IsLying() || S->IsInWarp() || S->HadStruck()) { return false; }
	// (Before she has had a thought of us, she is what her captain is.)
	FMind Mine; if (!Cast<AStarshipPawn>(Foe.Get())) { Mine.Begin(NatureOf(S->GetBuiltClass(), S->Seed), S->Seed); }
	FOwn Own; Own.Regard = RegardForUs();
	return (Cast<AStarshipPawn>(Foe.Get()) ? Mind : Mine).ResentsScan(Own);
}

void UShipConductComponent::Alarm(AActor* By)
{
	if (!By || Ship()->bStays || Ship()->Aboard == 0 || !Ship()->AmbushPair.IsNone() || Ship()->IsInWarp()) { return; }
	if (IsLying()) { GetUp(); }
	// (Busy with somebody else, she does not see it; unless it is we who do it, and she is with us.)
	const bool bWrong = bCompany && By->IsA<AStarshipPawn>() && Mind.GetMood() != EMood::Leaving;
	if (IsEngaged() && By != Foe.Get() && !bWrong) { return; }
	if (bWrong) { bOnOrders = false; }
	SetFoe(By); if (!IsEngaged()) { LookAbout(); }
	Mind.Alarmed();
}

void UShipConductComponent::RaiseAlarm(const ASpaceVessel& Victim, AActor* By)
{
	if (!Victim.GetWorld()) { return; }
	// (A craft of ours is ours, to them as well.)
	if (const AStarshipPawn* P = Cast<AStarshipPawn>(By); P && P->IsShuttle()) { if (AStarshipPawn* Us = TheEnterprise(&Victim)) { By = Us; } }
	// (Who is with us has seen who began it, and does not hold it against us that we fire back.)
	const bool bOnlyBack = By && By->IsA<AStarshipPawn>() && Victim.bHasHitUs && !Victim.bWeBegan;
	for (TActorIterator<AProceduralStarship> It(Victim.GetWorld()); It; ++It)
	{
		if (bOnlyBack && It->Conduct && It->Conduct->bCompany) { continue; }
		if (*It == &Victim || *It == By || !It->Conduct || It->IsDying() || It->IsAway() || FVector::DistSquared(It->GetActorLocation(), Victim.GetActorLocation()) > FMath::Square(HelpCm)) { continue; }
		if (SlonkPowers::AreTogether(**It, Victim)) { It->Conduct->Alarm(By); }
	}
}

EVesselPosture UShipConductComponent::GetPosture() const
{
	return IsAboutUs() ? GetPostureOf() : EVesselPosture::Passive;
}

EVesselPosture UShipConductComponent::GetPostureOf() const
{
	if (!IsEngaged() || Mind.GetMood() != EMood::Fighting || Ship()->IsCloakActive()) { return EVesselPosture::Passive; }
	if (Lie == ELie::Rush) { return EVesselPosture::Closing; }
	if (Mind.IsArming()) { return EVesselPosture::Charging; }
	const double Range = Foe.IsValid() ? FVector::Dist(Foe->GetActorLocation(), Ship()->GetActorLocation()) : 0.0;
	return FiredAgo < 6.f ? EVesselPosture::Firing : Range > Mind.GetNature().BeamCm * 2.0 ? EVesselPosture::Closing : EVesselPosture::Charging;
}

bool UShipConductComponent::Conduct(float Dt)
{
	AProceduralStarship* S = Ship();
	FiredAgo += Dt;
	// (Nor has he the conn till she is all the way out of warp.)
	if (S->Aboard == 0 || S->IsDying() || S->IsAway() || S->IsInWarp() || S->GetWarpPhase() == EShipWarpPhase::Arriving || !S->AmbushPair.IsNone()) { StopBeam(); FallBack(); bFlying = false; return false; }
	AboutTimer -= Dt;
	if (IsLying()) { StopBeam(); bFlying = false; return LieStill(Dt); }
	ThinkTimer -= Dt; SinceThought += Dt;
	if (ThinkTimer <= 0.f) { const float Since = SinceThought; SinceThought = 0.f; ThinkTimer = 0.2f; Think(Since); }
	// (Out of all sight of us there is nothing to fly at or to shoot at; but she can still think better of it, and must.)
	if (S->IsBeyondHorizon()) { StopBeam(); FallBack(); bFlying = bBeside = false; return false; }
	if (!IsEngaged()) { StopBeam(); FallBack(); bFlying = false; S->bShieldsUp = bMinded && Mind.ShieldsUp(); return bCompany && KeepPlace(Dt); }
	// (Come to a fight, she is not to be brought to our side at the end of it: she flies there.)
	bBeside = false; S->EndMeet();
	S->bShieldsUp = Mind.ShieldsUp();
	if (AboutTimer <= 0.f) { AboutTimer = 1.f; LookAbout(); }
	const bool bHelm = Fly(Dt);
	Fire(Dt);
	TickDeparture(Dt);
	return bHelm;
}

void UShipConductComponent::Think(float Dt)
{
	AProceduralStarship* S = Ship();
	// With us gone out of all sight, whatever she is at here is left at that, and she comes after us.
	if (bCompany && S->IsBeyondHorizon() && !IsAboutUs() && Mind.GetMood() != EMood::Leaving)
	{
		if (bOnOrders || IsEngaged()) { Drop(); }
		if (Order == SlonkAid::EOrder::Attack) { Order = SlonkAid::EOrder::WithUs; Mark = nullptr; }
		return;
	}
	// (Hit by us, that is what she thinks of first.)
	if (bCompany && !IsAboutUs() && !(Mind.HasBlow() && Cast<AStarshipPawn>(Foe.Get()))) { Obey(); }
	if (!Foe.IsValid())
	{
		if (bMinded) { SetFoe(nullptr); }
		// (She is with us, and has no other thought of us than that.)
		if (bCompany) { return; }
		// Nobody to think of but the Enterprise, when she is near enough to be of any interest.
		AStarshipPawn* Us = TheEnterprise(this);
		if (!Us || S->bStays || FVector::DistSquared(Us->GetActorLocation(), S->GetActorLocation()) > FMath::Square(NoticeCm)) { return; }
		SetFoe(Us);
	}
	const AStarshipPawn* Us = Cast<AStarshipPawn>(Foe.Get());
	LowFor = Us && Us->Movement && Us->Movement->IsLow() ? LowFor + Dt : 0.f;
	// (With a world between us for long enough, and nobody with her who sees us, she has lost us.)
	Behind = Us && IsEngaged() && !S->bStays ? WorldBetween(*S->GetWorld(), S->GetActorLocation(), Us->GetActorLocation()) : nullptr;
	FOther Other = Look(); Other.bTold = Us && IsEngaged() && (Behind.IsValid() || Other.RangeCm > 2.0e7) && IsToldOf(*Us);
	BlindFor = Behind.IsValid() && !Other.bTold ? BlindFor + Dt : 0.f;
	if (S->bStays)
	{
		Other.bLocked = Other.bScans = false;
		// (She cannot go, so she has done with it when it has been quiet for a while.)
		if (Mind.GetMood() == EMood::Leaving && Mind.SinceHit() > 15.f) { Other.bGone = true; }
	}
	if (!IsEngaged() && Other.RangeCm > NoticeCm * 1.2) { SetFoe(nullptr); return; }
	const EMood Was = Mind.GetMood();
	if (bHasWords && Us && Was == EMood::Calm && !Other.bGone) { SpeakFirst(Other); }
	Mind.Think(Dt, Other, Self());
	Follow(Was);
	// Done with somebody else, she has eyes for us again.
	if (Mind.GetMood() == EMood::Calm && !Cast<AStarshipPawn>(Foe.Get())) { SetFoe(nullptr); }
}

void UShipConductComponent::Follow(EMood Was, bool bAgreed, bool bTalked)
{
	AProceduralStarship* S = Ship();
	const EMood Now = Mind.GetMood();
	// (She says why before she is seen to do it.)
	const bool bWon = Mind.Says.Contains(ESay::Won), bSatisfied = Mind.Says.Contains(ESay::Satisfied);
	const bool bLet = Mind.WasSpared() && !bToldSpared;
	// How it ended, for whoever wants to know when she has forgotten us.
	if (Was != Now)
	{
		if (Now == EMood::Leaving) { Parting = bWon ? EParting::BeatUs : EParting::Left; } else if (Now == EMood::Yielded) { Parting = EParting::Struck; }
		else if (Now != EMood::Calm) { Parting = EParting::None; } else if (Was != EMood::Leaving) { Parting = Mind.Says.Contains(ESay::Truce) ? EParting::Agreed : EParting::LetGo; }
	}
	if (Was != Now && Now == EMood::Warning) { bAsked = !Mind.Says.Contains(ESay::Locked) && !Mind.Says.Contains(ESay::Protest) && !Mind.Says.Contains(ESay::Scanned); }
	SayAll();
	// Whatever either has in flight after the other goes no further, once it is settled: a torpedo takes half a minute, and one that
	// was fired before she struck is no blow struck after it.
	if (const AActor* F = Foe.Get(); F && (bAgreed || bWon || (Was != Now && (Now == EMood::Yielded || Now == EMood::Calm))))
	{
		APhotonTorpedo::StandDown(*S, *F);
		// (That she has thought no more of a warning is no order of ours: a shot that is on its way to her is not called back for it.)
		int32 Ours = bAgreed || Was != EMood::Warning ? APhotonTorpedo::StandDown(*F, *S) : 0; if (!F->IsA<AStarshipPawn>()) { Ours = 0; }
		// And so for those who are in it for our sake, or we for theirs; but that she has lost sight of one of us is nothing to the others.
		const bool bForAll = bAgreed || Now == EMood::Yielded || (F->IsA<AStarshipPawn>() && Was != EMood::Warning);
		for (AActor* A : UFleetCompanyComponent::SideOf(F))
		{
			if (A == F || A == S) { continue; }
			APhotonTorpedo::StandDown(*S, *A); if (!bForAll) { continue; }
			const int32 Theirs = APhotonTorpedo::StandDown(*A, *S); if (A->IsA<AStarshipPawn>()) { Ours += Theirs; }
			if (AProceduralStarship* Mate = Cast<AProceduralStarship>(A); Mate && Mate->Conduct) { Mate->Conduct->CallOff(S); }
		}
		const AStarshipPawn* Us = TheEnterprise(this);
		if (Ours > 0 && Us && Us->Systems) { Us->Systems->Report(EStation::Tactical, Ours > 1 ? TEXT("Our torpedoes are stood down, Captain.") : TEXT("Our torpedo is stood down, Captain.")); }
	}
	if (Cast<AStarshipPawn>(Foe.Get()))
	{
		UStandingSubsystem* Standing = UStandingSubsystem::Get(this);
		const FString Where = SystemAt(GetWorld(), S->GetActorLocation());
		auto Note = [&](EShipDeed Deed) { if (Standing) { Standing->Note(Deed, *S, Where); } };
		bFought = bFought || Now == EMood::Fighting;
		if (Mind.WeBegan() && !bToldBegan) { bToldBegan = S->bWeBegan = true; Note(EShipDeed::FiredOn); }
		if (bLet)
		{
			bToldSpared = true; Note(EShipDeed::Spared);
			const AStarshipPawn* Us = Cast<AStarshipPawn>(Foe.Get());
			if (UCrewRosterSubsystem* R = Us && Us->Systems ? Us->Systems->GetRoster() : nullptr)
			{
				FCrewExperience E; E.Tag = TEXT("Combat.ShipSpared"); E.Intensity = 0.6f; E.bCaptainsChoice = true;
				E.Text = TEXT("The ") + SlonkWatch::KindOf(*S) + TEXT(" struck to us, and we let her go");
				R->Experience(E);
			}
		}
		else if (bWon) { Note(EShipDeed::BeatUs); }
		// (To take our weapons off her again is no more than we owed her.)
		else if (bTalked && (bAsked || bFought || bToldBegan) && Now != EMood::Fighting && Was != EMood::Calm && Now != Was) { Note(EShipDeed::Talked); }
		else if (bSatisfied && bAsked && !bFoundOut && !bFought && !bToldBegan) { Note(EShipDeed::Withdrew); }
		else if (Was == EMood::Fighting && Now == EMood::Leaving) { Note(EShipDeed::DroveThem); }
		// It is over: what was done in it is in the record, and she is nobody's enemy till it begins again.
		if (Was != Now && Now == EMood::Calm) { S->bHasHitUs = S->bWeBegan = false; bToldBegan = bToldSpared = bFought = bDefied = bFoundOut = false; }
	}
	if (Now != Was)
	{
		static const TCHAR* Moods[] = { TEXT("her own business"), TEXT("a warning"), TEXT("fighting"), TEXT("leaving"), TEXT("struck") };
		UE_LOG(LogTemp, Log, TEXT("Conduct: %s (%s): from %s to %s; hull %.0f%%, shields %.0f%%"), *S->GetDisplayName(), SlonkDesign::ClassName(S->GetBuiltClass()), Moods[(int32)Was], Moods[(int32)Now], Self().Hull * 100.f, Self().Shields * 100.f);
		LeavingFor = 0.f; StopBeam(); BeamTimer = 0.f; TorpedoTimer = 2.f;
	}
	if (SlonkDesign::IsRomulan(S->GetBuiltClass()) && (IsEngaged() || Was != Now) && S->IsCloakActive() != Mind.WantsCloak()) { S->SetCloaked(Mind.WantsCloak()); }
}

void UShipConductComponent::SayAll()
{
	const TArray<ESay> Said = MoveTemp(Mind.Says); Mind.Says.Reset();
	AStarshipPawn* Us = Cast<AStarshipPawn>(Foe.Get());
	if (!Us || !Us->Systems) { return; }
	const AProceduralStarship* S = Ship();
	for (const ESay Say : Said)
	{
		Utter(*Us, Speech(Mind.GetNature().Voice, Say, S->Seed + SaidCount++), Say == ESay::Fight || Say == ESay::Ambush || Say == ESay::KeepOff || Say == ESay::Betrayed || Say == ESay::Refuse || Say == ESay::Looked || (Say == ESay::Scanned && Mind.IsJamming()));
	}
}

void UShipConductComponent::Utter(AStarshipPawn& Us, const FString& Words, bool bHard)
{
	if (Words.IsEmpty() || !Us.Systems) { return; }
	const AProceduralStarship* S = Ship();
	LastWords = Words; SaidAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	// (Whatever she keeps from the board, a captain on the screen can be seen to be a Klingon.)
	const FString Kind = SlonkWatch::KindOf(*S), Who = S->Declares() || UContactWatchComponent::KnownOf(this, S) == EContactKnown::Name ? S->GetDisplayName() : Kind.Left(1).ToUpper() + Kind.Mid(1);
	Us.Systems->ReportAs(Who, TEXT("\u201c") + Words + TEXT("\u201d"), bHard ? FLinearColor(1.f, 0.6f, 0.4f) : FLinearColor(0.85f, 0.85f, 1.f));
}

void UShipConductComponent::SpeakFirst(const FOther& Other)
{
	const FOwn Own = Self(); const FNature& N = Mind.GetNature();
	if (Other.RangeCm > (Own.Regard < 0.3f && N.SpaceCm > 0.0 ? N.SpaceCm : 1.2e8)) { return; }
	bHasWords = false;
	AProceduralStarship* S = Ship(); AStarshipPawn* Us = CastChecked<AStarshipPawn>(Foe.Get());
	UStandingSubsystem* Standing = UStandingSubsystem::Get(this);
	const FShipMemory* M = Standing ? Standing->Remembers(S->GetDisplayName()) : nullptr;
	if (!M || M->bSpokenOf) { if (Own.Regard > 0.35f) { Mind.Says.Add(ESay::Greet); } return; }
	const EShipDeed Deed = (EShipDeed)M->LastDeed;
	const FString At = M->System.IsEmpty() ? FString(TEXT("the last time we met")) : TEXT("at ") + M->System;
	const bool bGift = Us->Systems && Own.Regard > 0.2f && M->Regard > 0.f && (Deed == EShipDeed::Spared || Deed == EShipDeed::Helped);
	Standing->SpokenOf(S->GetDisplayName());
	// (One that speaks of the last time is one we know when we hear her.)
	if (Us->Watch) { Us->Watch->NoteScan(S); }
	Utter(*Us, SlonkVisits::Recollection(N.Voice, Deed, At), Own.Regard < -0.3f);
	Mind.Meet(Other, Own);
	if (bGift) { Us->Systems->TakeGift(*S, At); }
}

bool UShipConductComponent::CouldHail(EHail Hail) const { return bMinded ? CanHail(Hail) : Hail == EHail::Greet && !Ship()->IsInWarp(); }

bool UShipConductComponent::CanHail(EHail Hail) const { return bMinded && Cast<AStarshipPawn>(Foe.Get()) && Mind.CanHear(Hail); }

float UShipConductComponent::OddsOf(EHail Hail, float Skill) const { return bMinded ? Mind.Odds(Hail, Skill, Look(), Self()) : 0.f; }

bool UShipConductComponent::Hail(EHail Hail, float Roll, float Skill)
{
	if (!CanHail(Hail)) { return false; }
	const EMood Was = Mind.GetMood();
	const bool bTaken = Mind.Hear(Hail, Roll, Skill, Look(), Self());
	// (Let go, we are not gone along with.)
	if (bTaken && Hail == EHail::Withdraw) { FallBack(); }
	Follow(Was, bTaken && Hail != EHail::Greet, bTaken && (Hail == EHail::Peace || Hail == EHail::Withdraw));
	return bTaken;
}

float UShipConductComponent::SkillOf(const AStarshipPawn& Us)
{
	const UCrewRosterSubsystem* R = Us.Systems ? Us.Systems->GetRoster() : nullptr;
	if (!R) { return 0.5f; }
	float Best = 0.f;
	for (int32 d = 0; d < (int32)ECrewDepartment::Count; ++d) { const FCrewMember* M = R->Head((ECrewDepartment)d); if (M && M->IsFit()) { Best = FMath::Max(Best, UCrewRosterSubsystem::Able(*M, ECrewSkill::Diplomacy)); } }
	return FMath::Clamp((Best - 20.f) / 60.f, 0.f, 1.f);
}

bool UShipConductComponent::HailFrom(AStarshipPawn& From, UShipConductComponent& To, EHail Hail)
{
	AProceduralStarship* S = To.Ship();
	// (From a craft of ours it goes by way of the ship.)
	AStarshipPawn* Own = From.IsShuttle() ? TheEnterprise(&From) : &From; if (!Own) { return false; }
	AStarshipPawn& Us = *Own;
	// (One that had no thought of us has one now.)
	if (!To.bMinded && !S->IsInWarp()) { To.SetFoe(&Us); }
	if (To.Foe.Get() != &Us || !To.CanHail(Hail)) { return false; }
	if (Us.Systems) { Us.Systems->ReportAs(TEXT("Captain"), TEXT("\u201c") + HailText(Hail, To.Mind.GetMood()) + TEXT(".\u201d"), FLinearColor(0.75f, 0.9f, 1.f)); }
	const bool bTaken = To.Hail(Hail, FMath::FRand(), SkillOf(Us));
	if (bTaken && Hail == EHail::Strike && Us.Systems) { Us.Systems->Beaten(*S, true); }
	// Somebody who has given us a good day has told us who she is.
	if (bTaken && Hail == EHail::Greet && Us.Watch) { Us.Watch->NoteScan(S); }
	return bTaken;
}

TArray<UShipConductComponent*> UShipConductComponent::InHail(const AStarshipPawn& Us)
{
	TArray<TPair<double, UShipConductComponent*>> Found;
	const AActor* Locked = Us.Weapons ? Us.Weapons->LockedTarget.Get() : nullptr;
	const double HailReach=NoticeCm * (Us.Systems ? Us.Systems->HailScale() : 1.f);
	const USnareComponent* Snares = USnareComponent::Of(&Us);
	for (TActorIterator<AProceduralStarship> It(Us.GetWorld()); It; ++It)
	{
		AProceduralStarship* S = *It; UShipConductComponent* C = S->Conduct;
		const double D = FVector::Dist(S->GetActorLocation(), Us.GetActorLocation());
		if (!C || S->Aboard == 0 || S->IsDying() || S->IsAway() || S->IsInWarp() || S->IsCloakActive() || S->bDark || (D > HailReach && !(Snares && Snares->IsCalling(S))) || !UContactWatchComponent::Has(&Us, S)) { continue; }
		Found.Add({ D * (C->IsAboutUs() ? (C->Mind.AwaitsAnswer() ? 1.0e-6 : 1.0e-4) : S == Locked ? 1.0e-2 : 1.0), C });
	}
	Found.Sort([](const TPair<double, UShipConductComponent*>& A, const TPair<double, UShipConductComponent*>& B) { return A.Key < B.Key; });
	TArray<UShipConductComponent*> Out; for (const TPair<double, UShipConductComponent*>& F : Found) { Out.Add(F.Value); }
	return Out;
}

double UShipConductComponent::SinceSaid() const { return GetWorld() ? GetWorld()->GetTimeSeconds() - SaidAt : 1.0e6; }

FString UShipConductComponent::StateText() const
{
	if (IsEngaged() && !IsAboutUs()) { return TEXT("She has her hands full with somebody else."); }
	switch (Mind.GetMood())
	{
	case EMood::Warning: return Mind.PatienceLeft() > 0.f ? FString::Printf(TEXT("Shields up, and waiting for an answer: %.0f seconds, by the look of her."), FMath::CeilToFloat(Mind.PatienceLeft())) : FString(TEXT("Shields up, and waiting to hear what we have to say."));
	case EMood::Fighting: return Mind.IsArming() ? TEXT("Charging weapons.") : TEXT("Fighting.");
	case EMood::Leaving: return TEXT("Getting away from us.");
	case EMood::Yielded: return TEXT("She has struck, and is waiting to see what we do. Her shields are down.");
	default: return TEXT("About her own business.");
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// The helm

bool UShipConductComponent::Fly(float Dt)
{
	AProceduralStarship* S = Ship(); const AActor* F = Foe.Get();
	const EMove Move = Mind.GetMove();
	// (Held by somebody else, she goes nowhere by herself, and how we go while she is held is nothing to her.)
	if (!F || S->bStays || S->IsTractored()) { FallBack(); bFoeSeen = false; }
	if (S->IsTractored() && Dt > 0.f)
	{
		const FVector Now = S->UniverseOf(S->GetActorLocation()), V = bTowed ? (Now - TowedFrom) / Dt : FVector::ZeroVector;
		if (V.Size() < 8.0e9) { S->SetVelocityOf(V); }
		TowedFrom = Now; bTowed = true;
	}
	else if (!S->IsTractored()) { bTowed = false; }
	if (!F || S->bStays || S->IsTractored() || Move == EMove::Own || Dt <= 0.f) { bFlying = false; return S->bStays || Move != EMove::Own; }
	const FVector Here = S->GetActorLocation(), There = F->GetActorLocation(), Known = S->UniverseOf(There);
	// How they move, from where they were: carried round with a world, or under way, it is all one. (A jump is not a speed.)
	const FVector Gone = bFoeSeen ? (Known - FoeLast) / Dt : FVector::ZeroVector, CarriedWas = bFlying ? Carried : FVector::ZeroVector;
	if (bFoeSeen) { const FVector V = Gone; if (V.Size() < 8.0e9) { FoeVelocity += (V - FoeVelocity) * FMath::Min(1.f, Dt * 6.f); } } else { FoeVelocity = FVector::ZeroVector; }
	FoeLast = Known; bFoeSeen = true;
	if (!bFlying) { bFlying = true; Carried = FVector::ZeroVector; }
	const AStarshipPawn* Ours = bAbreast ? Cast<AStarshipPawn>(F) : nullptr;
	if (bAbreast) { AbreastFor += Dt; if (!Ours || Move == EMove::Away || (Ours->WarpDrive && Ours->WarpDrive->IsWarpEngaged()) || (AbreastFor > 12.f && Mind.GetMood() != EMood::Warning)) { FallBack(); } }
	// After them she goes as they go, a moment behind; otherwise she keeps her own way.
	if (bAbreast) { Carried = FoeVelocity = Gone; } else { Carried += ((Move == EMove::Attack ? FoeVelocity : FVector::ZeroVector) - Carried) * FMath::Min(1.f, Dt * 1.5f); }
	if (GoRound(Dt)) { return true; }
	const FNature& N = Mind.GetNature();
	const ASpaceVessel* FV = Cast<ASpaceVessel>(F);
	const double Theirs = FV ? FV->GetBoundingRadiusCm() : F->GetComponentsBoundingBox().GetExtent().GetMax(), Keep = S->GetBoundingRadiusCm() + Theirs + 1.0e4;
	FVector Rel = Here + Carried * Dt - There, Vel = S->Velocity - (bAbreast ? CarriedWas : Carried), Face = FVector::ForwardVector;
	const FVector Before = Vel;
	Helm.Fly(Dt, N, Move, Keep, Rel, Vel, Face, S->DriveOutput());
	FVector To = There + Rel;
	if (const APlanetBody* World = Move == EMove::Attack && !bAbreast ? Over.Get() : nullptr)
	{
		const double Most = MostBy(*World, FVector::Dist(Here, World->GetActorLocation())), Goes = (To - Here).Size() / Dt;
		if (Goes > Most) { const double Part = Most / Goes; To = Here + (To - Here) * Part; Vel *= Part; Carried *= Part; }
	}
	// Not down into the air of a world, and not through anybody.
	if (const APlanetBody* World = Over.Get())
	{
		const FVector Up = (To - World->GetActorLocation()).GetSafeNormal(); const double Low = World->GetRadiusCm() + FloorCm - FVector::Dist(To, World->GetActorLocation());
		if (Low > 0.0) { To += Up * Low * FMath::Min(1.f, Dt * 0.8f); Vel -= Up * FMath::Min(FVector::DotProduct(Vel, Up), 0.0); }
	}
	for (const TWeakObjectPtr<ASpaceVessel>& W : Near)
	{
		const ASpaceVessel* V = W.Get(); if (!V || V == F) { continue; }
		const FVector Off = To - V->GetActorLocation(); const double Room = (S->GetBoundingRadiusCm() + V->GetBoundingRadiusCm()) * 1.3 + 2.0e4 - Off.Size();
		if (Room > 0.0) { const FVector Out = Off.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector); To += Out * Room * FMath::Min(1.f, Dt * 1.5f); Vel -= Out * FMath::Min(FVector::DotProduct(Vel, Out), 0.0); }
	}
	// (Nor through the Enterprise, when it is somebody else that she is at.)
	if (const AStarshipPawn* Us = bCompany ? TheEnterprise(this) : nullptr; Us && Us != F)
	{
		const FVector Off = To - Us->GetActorLocation(); const double Room = S->GetBoundingRadiusCm() + 6.0e4 - Off.Size();
		if (Room > 0.0) { const FVector Out = Off.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector); To += Out * Room * FMath::Min(1.f, Dt * 1.5f); Vel -= Out * FMath::Min(FVector::DotProduct(Vel, Out), 0.0); }
	}
	S->SetVelocityOf(Carried + Vel);
	// She leans into her turns.
	Lean += ((Vel - Before) / Dt / FMath::Max(N.AccelCmS2, 1.0) * 0.45 - Lean) * FMath::Min(1.f, Dt * 2.f);
	const FQuat Want = FRotationMatrix::MakeFromXZ(Face, FVector::UpVector + Lean.GetClampedToMaxSize(0.9)).ToQuat();
	S->SetActorLocationAndRotation(To, FQuat::Slerp(S->GetActorQuat(), Want, FMath::Clamp(N.TurnRate * 1.6f * Dt, 0.f, 1.f)));
	return true;
}

AActor* UShipConductComponent::WorldBetween(const UWorld& World, const FVector& A, const FVector& B)
{
	// (The edge of it hides nobody: it is a little less than all of it that does.)
	auto Hides = [&](const AActor* W) { return FMath::PointDistToSegmentSquared(W->GetActorLocation(), A, B) < FMath::Square(AStarshipPawn::PlaceBaseCm(W) * 0.98); };
	for (TActorIterator<APlanetBody> It(&World); It; ++It) { if (Hides(*It)) { return *It; } }
	for (TActorIterator<AStarBody> It(&World); It; ++It) { if (Hides(*It)) { return *It; } }
	return nullptr;
}

bool UShipConductComponent::IsToldOf(const AActor& Them) const
{
	const AProceduralStarship* S = Ship();
	for (TActorIterator<AProceduralStarship> It(S->GetWorld()); It; ++It)
	{
		// (Who is done with the fight tells nobody anything; and one who has been left behind as well has nothing to tell.)
		const UShipConductComponent* C = It->Conduct; if (*It == S || !C || !C->bMinded || C->Mind.GetMood() != EMood::Fighting || C->Foe.Get() != &Them || C->Behind.IsValid() || It->IsDying() || It->IsAway()) { continue; }
		if (!SlonkPowers::AreTogether(**It, *S) || C->Look().RangeCm >= C->Mind.GetNature().FarCm()) { continue; }
		// (One who keeps her station goes round nothing, and is not asked what is between us elsewhere.)
		if (!It->bStays || !WorldBetween(*S->GetWorld(), It->GetActorLocation(), Them.GetActorLocation())) { return true; }
	}
	return false;
}

double UShipConductComponent::MostBy(const AActor& World, double R) const
{
	return FMath::Max(0.07 * Mind.GetNature().TurnRate * R, 1.0e6) + 0.5 * FMath::Max(R - 2.0 * AStarshipPawn::PlaceBaseCm(&World), 0.0);
}

bool UShipConductComponent::GoRound(float Dt)
{
	AProceduralStarship* S = Ship(); const AActor* F = Foe.Get(); const AActor* World = Behind.Get();
	if (!World || !F || Mind.GetMove() != EMove::Attack || bAbreast) { RoundFor = 0.f; RoundSpeed = 0.0; return false; }
	const FVector C = World->GetActorLocation(), Out = S->GetActorLocation() - C, U = Out.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector), To = (F->GetActorLocation() - C).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	// The shorter way round, and once begun she keeps to it: whoever goes round before her is run after, and not met by turning back each time
	// that he is past the far side. (Right opposite one way is as short as another, and she takes her own.)
	RoundFor -= Dt;
	FVector Axis = FVector::CrossProduct(U, To);
	if (Axis.Size() < 0.05) { Axis = FVector::VectorPlaneProject(FRandomStream(S->Seed * 31 + 7).GetUnitVector(), U); }
	Axis = Axis.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	if (RoundFor > 0.f && FVector::DotProduct(Axis, RoundAxis) < 0.0) { Axis = -Axis; } else if (RoundFor <= 0.f) { RoundFor = 20.f; }
	RoundAxis = Axis;
	const double R = Out.Size(), Base = AStarshipPawn::PlaceBaseCm(World), Low = Base + FloorCm * 2.0;
	// (Who does not see where we are gropes for us, and goes no faster than that; nor faster than what is left of her engines takes her.)
	RoundSpeed = FMath::Min3((RoundSpeed > 0.0 ? RoundSpeed : S->Velocity.Size()) + 1.0e7 * Dt, 2.0e7 * S->DriveOutput(), MostBy(*World, R) * 0.7 * S->DriveOutput());
	const double Angle = RoundSpeed * Dt / FMath::Max(R, 1.0), High = R + (FMath::Max(Low, FMath::Min(R, Base * 1.25)) - R) * FMath::Min(1.f, Dt * 0.5f * S->DriveOutput());
	const FVector Next = U.RotateAngleAxisRad(Angle, Axis), Way = FVector::CrossProduct(Axis, Next).GetSafeNormal();
	S->SetVelocityOf(Way * RoundSpeed); Carried = FVector::ZeroVector;
	S->SetActorLocationAndRotation(C + Next * High, FQuat::Slerp(S->GetActorQuat(), FRotationMatrix::MakeFromXZ(Way, Next).ToQuat(), FMath::Clamp(Mind.GetNature().TurnRate * 1.6f * Dt, 0.f, 1.f)));
	return true;
}

void UShipConductComponent::TickDeparture(float Dt)
{
	AProceduralStarship* S = Ship();
	if (Mind.GetMood() != EMood::Leaving || S->bStays || S->IsTractored() || S->IsCloakActive()) { LeavingFor = 0.f; return; }
	LeavingFor += Dt;
	const AActor* F = Foe.Get(); const FVector Off = F ? S->GetActorLocation() - F->GetActorLocation() : S->GetActorForwardVector();
	// She needs a few seconds and some room; and one hurt as badly as this, or with no engine left, has no warp to go to.
	if (LeavingFor < 9.f || Off.Size() < 2.0e6 || S->Health < S->MaxHealth * 0.2f || !S->HasDrive()) { return; }
	LeavingFor = 0.f; bFlying = false;
	S->GoFrom(Off.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector));
}

// ---------------------------------------------------------------------------------------------------------------------
// In company

void UShipConductComponent::Join(SlonkAid::EOrder InOrder, int32 InPlace)
{
	bCompany = true; bOnOrders = bBeside = false; Place = InPlace;
	// (Whatever was between us before is not the matter now.)
	if (Cast<AStarshipPawn>(Foe.Get())) { SetFoe(nullptr); }
	GoWithUs(true);
	Give(InOrder);
}

void UShipConductComponent::Give(SlonkAid::EOrder InOrder, AActor* InMark) { Order = InOrder; Mark = InMark; ThinkTimer = 0.f; }

void UShipConductComponent::GoWithUs(bool bGo)
{
	AStarshipPawn* Us = TheEnterprise(this); if (!Us) { return; }
	// She keeps her place by where we are, so we move first, or at speed she would shake by what we go in a frame; and we, going
	// further in a frame than she is from us, do not run into where she was in the last one.
	bAfterUs = bGo; if (bGo) { Us->MovesBefore(Ship()); }
	if (Us->CollisionBox) { Us->CollisionBox->IgnoreActorWhenMoving(Ship(), bGo); }
	if (bGo) { Ship()->AddTickPrerequisiteActor(Us); if (Us->Movement) { Ship()->AddTickPrerequisiteComponent(Us->Movement); } }
	else { Ship()->RemoveTickPrerequisiteActor(Us); if (Us->Movement) { Ship()->RemoveTickPrerequisiteComponent(Us->Movement); } }
}

void UShipConductComponent::Part()
{
	bCompany = bBeside = false; Mark = nullptr;
	GoWithUs(false);
	// (Hurt, and on her way out of it, she goes on with that; and whoever hurt her is still there.)
	if (bOnOrders && Mind.GetMood() == EMood::Leaving) { bOnOrders = false; return; }
	if (bOnOrders) { Drop(); }
}

void UShipConductComponent::Drop()
{
	bOnOrders = false; StopBeam();
	if (const AActor* F = Foe.Get()) { APhotonTorpedo::StandDown(*Ship(), *F); }
	Mind.Released(); SetFoe(nullptr);
}

void UShipConductComponent::CallOff(const AActor* At)
{
	if (Order == SlonkAid::EOrder::Attack && Mark.Get() == At) { Order = SlonkAid::EOrder::WithUs; Mark = nullptr; }
	if (bOnOrders && Foe.Get() == At && Mind.GetMood() != EMood::Leaving) { Drop(); }
}

bool UShipConductComponent::IsSettled() const { return Cast<AStarshipPawn>(Foe.Get()) && Mind.HasTruce(); }

bool UShipConductComponent::IsAtUs(const ASpaceVessel& V)
{
	if (const AProceduralStarship* P = Cast<AProceduralStarship>(&V); P && P->Conduct && P->Conduct->IsSettled()) { return false; }
	return V.bHasHitUs || V.GetPosture() != EVesselPosture::Passive || V.IsSwornFoe();
}

bool UShipConductComponent::IsFit(const AActor* A) const
{
	const ASpaceVessel* V = Cast<ASpaceVessel>(A); if (!V || V == Ship() || V->IsDying() || V->HadStruck()) { return false; }
	const AProceduralStarship* P = Cast<AProceduralStarship>(V);
	return !(P && (P->IsAway() || P->IsInWarp() || P->GetCloakPhase() >= 1.f)) && FVector::DistSquared(V->GetActorLocation(), Ship()->GetActorLocation()) < FMath::Square(NoticeCm);
}

AActor* UShipConductComponent::Whom() const
{
	const AStarshipPawn* Us = TheEnterprise(this);
	if (!Us || Order == SlonkAid::EOrder::Hold || Order == SlonkAid::EOrder::Go) { return nullptr; }
	if (Order == SlonkAid::EOrder::Attack) { return Mark.Get(); }
	// Of those who are at us, the one that we are at ourselves; or, to cover us, any but that one, if there is another.
	const AActor* Ours = Us->Weapons ? Us->Weapons->LockedTarget.Get() : nullptr;
	const bool bOther = Order == SlonkAid::EOrder::Cover;
	AActor* Best = nullptr; double At = TNumericLimits<double>::Max();
	for (TActorIterator<ASpaceVessel> It(GetWorld()); It; ++It)
	{
		// (A friend that has turned on us is a friend still, and for us to settle with.)
		if (It->GetPosture() == EVesselPosture::Passive || !IsFit(*It) || SlonkPowers::AreTogether(**It, *Ship())) { continue; }
		const double D = FVector::Dist(It->GetActorLocation(), Us->GetActorLocation()) * ((*It == Ours) == bOther ? 1.0e3 : 1.0) * (*It == Foe.Get() ? 0.7 : 1.0);
		if (D < At) { At = D; Best = *It; }
	}
	return Best;
}

void UShipConductComponent::Obey()
{
	// (That one done with, or at peace with us, she is with us as she was.)
	if (Order == SlonkAid::EOrder::Attack)
	{
		const ASpaceVessel* M = Cast<ASpaceVessel>(Mark.Get()); const AProceduralStarship* P = Cast<AProceduralStarship>(M);
		const bool bAtHer = P && P->Conduct && P->Conduct->IsEngaged() && P->Conduct->GetFoe() == Ship();
		if (!IsFit(M) || !(IsAtUs(*M) || bAtHer)) { Order = SlonkAid::EOrder::WithUs; Mark = nullptr; }
	}
	if (AActor* Want = Whom())
	{
		// (Somebody that is at her on her own account is seen to first.)
		if (Foe.Get() != Want && (bOnOrders || !IsEngaged())) { StopBeam(); SetFoe(Want); LookAbout(); }
		if (Foe.Get() == Want) { bOnOrders = true; Mind.Ordered(); }
		return;
	}
	if (bOnOrders) { Drop(); }
}

FVector UShipConductComponent::PlaceOf(int32 Place)
{
	// (Off the bow, where she is seen from the bridge and from astern; and well clear of a turn.)
	return Place == 0 ? FVector(1.7e5, 1.05e5, 1.5e4) : Place == 1 ? FVector(1.7e5, -1.05e5, 1.5e4) : Place == 2 ? FVector(2.8e5, 0.0, 8.0e4) : FVector(-9.0e5, 1.2e5, 9.0e4);   // (and in our wake)
}

FVector UShipConductComponent::Above(const FVector& At) const
{
	const APlanetBody* World = Over.Get(); if (!World) { return At; }
	const FVector Up = At - World->GetActorLocation(); const double Least = World->GetRadiusCm() + FloorCm;
	return Up.Size() < Least ? World->GetActorLocation() + Up.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector) * Least : At;
}

bool UShipConductComponent::KeepPlace(float Dt)
{
	AProceduralStarship* S = Ship(); const AStarshipPawn* Us = TheEnterprise(this);
	if (AboutTimer <= 0.f) { AboutTimer = 1.f; LookAbout(); }
	if (!Us || S->IsTractored() || Dt <= 0.f) { bBeside = false; S->EndMeet(); return false; }
	const FVector Here = S->GetActorLocation(), Of = Us->GetActorLocation();
	const FNature N = NatureOf(S->GetBuiltClass(), S->Seed);
	const bool bWarp = Us->WarpDrive && Us->WarpDrive->IsWarpEngaged();
	// Out of warp, and brought to us, she takes it from there.
	if (FVector There; !bBeside && !bWarp && S->TakeMeet(There)) { bBeside = true; Beside = There - Of; Heading = Us->GetActorQuat(); }
	S->EndMeet();
	// Told to stay, or with us gone where she cannot follow, she lies where she is. (Beside us, how far off we are just now says nothing:
	// it is what we have gone in this frame, which with the clock run fast is thousands of kilometres.)
	if (Order == SlonkAid::EOrder::Hold || Order == SlonkAid::EOrder::Go || bWarp || (!bBeside && FVector::DistSquared(Here, Of) > FMath::Square(1.0e8)))
	{
		bBeside = false; S->SetVelocityOf(S->Velocity * FMath::Max(0.f, 1.f - Dt * 0.5f)); S->SetActorLocation(Above(Here + S->Velocity * Dt));
		return true;
	}
	// Where she is from us is what she steers by, so that she goes as we go, however fast that is.
	if (!bBeside) { bBeside = true; Beside = Here - Of; Heading = Us->GetActorQuat(); }
	Heading = FQuat::Slerp(Heading, Us->GetActorQuat(), FMath::Min(1.f, Dt * 0.35f)).GetNormalized();
	const FVector Off = Heading.RotateVector(PlaceOf(Place)) - Beside, Was = Beside;
	// (Fast from far off, and gently at the end of it.)
	const FVector Go = Off.GetClampedToMaxSize(FMath::Min(Off.Size() * 0.4, N.SpeedCmS * 4.0 + Off.Size() * 0.05) * Dt);
	Beside += Go;
	// (Not through us to the other side of us.)
	const double Room = S->GetBoundingRadiusCm() + 6.0e4;
	if (Beside.Size() < Room) { Beside = Beside.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector) * Room; }
	// (Nor through whoever else is lying there: a station that we are alongside of is gone round.)
	for (const TWeakObjectPtr<ASpaceVessel>& W : Near)
	{
		const ASpaceVessel* V = W.Get(); if (!V || V == S || V->IsDying() || Us->Company->Find(V)) { continue; }
		if (const AProceduralStarship* P = Cast<AProceduralStarship>(V); P && P->IsAway()) { continue; }
		const FVector Out = Of + Beside - V->GetActorLocation(); const double Least = (S->GetBoundingRadiusCm() + V->GetBoundingRadiusCm()) * 1.1 + 1.0e4;
		if (Out.Size() < Least) { Beside = V->GetActorLocation() + Out.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector) * Least - Of; }
	}
	const FVector To = Above(Of + Beside);
	S->SetVelocityOf(((Beside - Was) / Dt).GetClampedToMaxSize(N.SpeedCmS * 4.0 + Off.Size() * 0.05));
	const FVector Face = Off.Size() > 2.0e5 ? Go.GetSafeNormal(UE_SMALL_NUMBER, Heading.GetForwardVector()) : Heading.GetForwardVector();
	S->SetActorLocationAndRotation(To, FQuat::Slerp(S->GetActorQuat(), FRotationMatrix::MakeFromXZ(Face, Heading.GetUpVector()).ToQuat(), FMath::Clamp(N.TurnRate * Dt, 0.f, 1.f)));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// In wait

void UShipConductComponent::LieInWait(ELie How, APlanetBody* World, int32 Which)
{
	AProceduralStarship* S = Ship();
	StopBeam(); FallBack(); SetFoe(nullptr);
	Parting = EParting::None; bFoundOut = false; Lie = How; LieBy = World; LieAs = Which; RushFor = 0.f; bBeside = false; Order = SlonkAid::EOrder::WithUs;
	S->bShieldsUp = false; S->SetDark(How == ELie::Behind || How == ELie::Dark);
	S->SetVelocityOf(FVector::ZeroVector);
	if (How == ELie::Wake)
	{
		Place = 3; GoWithUs(true);
		if (const AStarshipPawn* Us = TheEnterprise(this)) { S->SetActorLocationAndRotation(Us->GetActorTransform().TransformPositionNoScale(PlaceOf(Place)), Us->GetActorQuat()); }
	}
	LieStill(0.f);
}

void UShipConductComponent::FallBack() { if (bAbreast) { bAbreast = false; GoWithUs(false); } }

void UShipConductComponent::GetUp()
{
	if (Lie == ELie::None) { return; }
	bAbreast = Lie == ELie::Wake; AbreastFor = 0.f;
	if (Lie == ELie::Rush) { GoWithUs(false); }
	Lie = ELie::None; LieBy = nullptr; bBeside = false; Ship()->SetDark(false);
	// (What she was thinking of while she lay there was nothing.)
	SinceThought = 0.f; ThinkTimer = 0.f;
}

void UShipConductComponent::Spring(const FVector& Side, bool bSpeaks)
{
	bSpeaksForThem = bSpeaks;
	AStarshipPawn* Us = TheEnterprise(this); if (!Us || !IsLying()) { return; }
	APlanetBody* World = LieBy.Get(); const bool bRound = Lie == ELie::Behind && World;
	GetUp(); SetFoe(Us); LookAbout();
	if (!bRound) { Out(true); return; }
	Lie = ELie::Rush; LieBy = World; RushSide = Side; RushFor = 0.f; bRushStrikes = true; GoWithUs(true);
	// (She is at it from now on, for whoever sees her come; what she has to say she says when she is there.)
	Mind.Spring(1.f); Mind.Says.Reset(); Ship()->bShieldsUp = true;
}

void UShipConductComponent::Caught(const FVector& Side, bool bSpeaks, bool bHarm)
{
	bSpeaksForThem = bSpeaks; bMeantHarm = bHarm;
	AStarshipPawn* Us = TheEnterprise(this); if (!Us || !IsLying()) { return; }
	APlanetBody* World = LieBy.Get(); const bool bRound = Lie == ELie::Behind && World;
	GetUp(); SetFoe(Us); LookAbout();
	if (!bRound) { Out(false); return; }
	Lie = ELie::Rush; LieBy = World; RushSide = Side; RushFor = 0.f; bRushStrikes = false; GoWithUs(true);
}

void UShipConductComponent::Out(bool bStrikes)
{
	const EMood Was = EMood::Calm;
	if (bStrikes)
	{
		// (A great ship or a small one, the first salvo is laid already.)
		Mind.Spring(0.6f); if (!bSpeaksForThem) { Mind.Says.Reset(); } Follow(Was); TorpedoTimer = 0.2f;
	}
	else
	{
		bFoundOut = true; Mind.Caught(Look(), bMeantHarm); if (!bSpeaksForThem) { Mind.Says.Reset(); } Follow(Was);
		// (Whoever goes unseen comes out to be spoken to.)
		if (Ship()->IsCloakActive() && !Mind.WantsCloak()) { Ship()->SetCloaked(false); }
	}
}

bool UShipConductComponent::LieStill(float Dt)
{
	AProceduralStarship* S = Ship(); const AStarshipPawn* Us = TheEnterprise(this); APlanetBody* World = LieBy.Get();
	if (!Us) { return true; }
	if (Lie == ELie::Wake) { if (Dt > 0.f) { KeepPlace(Dt); } FoeLast = S->UniverseOf(Us->GetActorLocation()); return true; }
	if (Lie == ELie::Dark || !World) { if (Lie != ELie::Dark) { GetUp(); } return true; }
	const FVector Middle = World->GetActorLocation(), Rel = Us->GetActorLocation() - Middle; const double Low = World->GetRadiusCm() + 4.0e7;
	if (Lie == ELie::Behind)
	{
		// The world is kept between us, wherever we go round it.
		const FVector Out = -Rel.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		const FVector Along = FVector::CrossProduct(Out, FVector::UpVector).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
		S->SetActorLocationAndRotation(Middle + Out * Low + Along * (LieAs * 1.2e6), FRotationMatrix::MakeFromXZ(Along, Out).ToQuat());
		return true;
	}
	// (Talked out of it on the way, or hit, she takes it from where she is.)
	if (bRushStrikes && Mind.GetMood() != EMood::Fighting) { GetUp(); return true; }
	// (Gone to warp, or as good as out of sight, we are not to be come round to: where we are going she does not follow.)
	if ((Us->WarpDrive && Us->WarpDrive->IsWarpEngaged()) || Rel.Size() > World->GetRadiusCm() + 2.0e10)
	{
		GetUp(); S->SetVelocityOf(FVector::ZeroVector); Mind.Released(); SetFoe(nullptr); return true;
	}
	const FVector Was = S->GetActorLocation();
	RushFor += Dt; FoeLast = S->UniverseOf(Us->GetActorLocation());
	const double U = RushFor / RushSeconds;
	const FVector To = Middle + SlonkSnare::Round(SlonkSnare::Hurry(U), Rel, RushSide, FMath::Min(Low, FMath::Max(Rel.Size(), World->GetRadiusCm() + FloorCm)), RushCm * (1.0 + 0.3 * LieAs));
	const FVector Way = To - Was;
	const FVector Face = U < 0.8 ? Way.GetSafeNormal(UE_SMALL_NUMBER, S->GetActorForwardVector()) : (Us->GetActorLocation() - To).GetSafeNormal(UE_SMALL_NUMBER, S->GetActorForwardVector());
	S->SetActorLocationAndRotation(To, FQuat::Slerp(S->GetActorQuat(), FRotationMatrix::MakeFromXZ(Face, Rel).ToQuat(), FMath::Clamp(Dt * 2.5f, 0.f, 1.f)));
	if (U < 1.0) { return true; }
	const bool bStrikes = bRushStrikes;
	GetUp(); S->SetVelocityOf(FVector::ZeroVector); GoWithUs(true); bAbreast = bFoeSeen = true;
	if (bStrikes) { Mind.Released(); }
	Out(bStrikes);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Her guns

void UShipConductComponent::StopBeam() { if (APhaserBeam* B = Beam.Get()) { B->Destroy(); } Beam = nullptr; }

void UShipConductComponent::Fire(float Dt)
{
	AProceduralStarship* S = Ship(); AActor* F = Foe.Get(); UWorld* World = GetWorld();
	const FNature& N = Mind.GetNature();
	// (Her gunners keep their glass on us whether they fire or not. Of anybody else they know where she is, as she does of them.)
	const AStarshipPawn* Ours = Cast<AStarshipPawn>(F);
	if (Ours && Ours->Movement) { Track.Follow(Dt, Ours->Movement->Thrown, N.Aim); } else { Track.Forget(); }
	if (!F || !World || !Mind.WeaponsFree() || S->IsCloakActive()) { StopBeam(); return; }
	const FVector Here = S->GetActorLocation(), To = F->GetActorLocation() - Here; const double Range = To.Size(); const FVector Dir = To / FMath::Max(Range, 1.0);
	const bool bBears = N.bGreat || FVector::DotProduct(S->GetActorForwardVector(), Dir) > 0.9;
	BeamTimer += Dt; TorpedoTimer -= Dt;
	if (BeamTimer > N.BeamSeconds + N.BeamPause) { BeamTimer = 0.f; }
	// (A burst that has nothing to shoot at waits for it.)
	if (!bBears || Range > N.BeamCm) { if (BeamTimer < N.BeamSeconds) { BeamTimer = 0.f; } StopBeam(); return; }
	FVector LocalEmitter(.48*S->SizeCm,0.,0.);
	const float Bank=S->Sectors.BeamSolution(S->GetActorQuat().UnrotateVector(Dir),LocalEmitter);
	const float Tube=S->LauncherOutput();
	const FVector Bow=S->GetActorTransform().TransformPosition(LocalEmitter);
	const FVector Launch= N.bGreat ? Here + Dir * S->SizeCm * 0.55 : S->GetActorTransform().TransformPosition(FVector(0.55 * S->SizeCm, 0.0, 0.0));
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ShipFire), false, S);
	const bool bBeam = Bank>0.f && N.BeamDps > 0.f && BeamTimer < N.BeamSeconds, bTorpedo = Tube>0.f && N.TorpedoDamage > 0.f && TorpedoTimer <= 0.f && FoeVelocity.Size() < 5.0e5;
	if (!bBeam) { StopBeam(); }
	if (!bBeam && !bTorpedo) { return; }
	// Anything in the way is in the way: a moon, a station, another ship. (Our own hull answers to a pawn's trace.)
	FHitResult Hit; const bool bUs = F->IsA<AStarshipPawn>();
	const float Hard = bUs ? 1.f : Stout;
	auto ClearShot=[&](FVector From)
	{
		Hit=FHitResult();
		if (World->LineTraceSingleByChannel(Hit,From,F->GetActorLocation(),bUs ? ECC_Pawn : ECC_Visibility,Params))
		{
			return Hit.GetActor()==F;
		}
		if (bUs) { return false; }
		Hit.ImpactPoint=Hit.Location=F->GetActorLocation();
		Hit.ImpactNormal=Hit.Normal=-Dir;
		Hit.HitObjectHandle=FActorInstanceHandle(F);
		return true;
	};
	if (bBeam && ClearShot(Bow))
	{
		// Where they think that we are. Thrown about we may be somewhere else, and then it goes by.
		const bool bOff = Ours && Track.Off.SizeSquared() > 1.0e4;
		const FVector Ray=(F->GetActorLocation()+(bOff ? Track.Off : FVector::ZeroVector)-Bow).GetSafeNormal();
		const bool bBy = bOff && !Ours->MeetsBeam(Bow, Ray, N.BeamCm * 1.5, Hit);
		APhaserBeam* B = Beam.Get();
		if (!B)
		{
			B = World->SpawnActorDeferred<APhaserBeam>(APhaserBeam::StaticClass(), FTransform(Bow), S, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (!B) { return; }
			B->BeamColor = N.Weapon; B->BeamThickness = FMath::Clamp(S->SizeCm * 0.015f, 180.f, 700.f);
			B->FinishSpawning(FTransform(Bow)); Beam = B;
		}
		FiredAgo = 0.f; if (Ours) { (bBy ? Wide : OnUs) += Dt; }
		if (bBy)
		{
			// (On past us, to whatever is behind us, which is too far off to be hurt by it.)
			FHitResult Far; FCollisionQueryParams Past(SCENE_QUERY_STAT(ShipFireWide), false, S); const FVector End = Bow + Ray * (N.BeamCm * 1.5);
			B->SetBeam(Bow, World->LineTraceSingleByChannel(Far, Bow, End, ECC_Visibility, Past) ? Far.ImpactPoint : End, false);
		}
		else
		{
			B->SetBeam(Bow, SlonkImpact::BeamFrom(Bow, F, Hit.ImpactPoint, Ray), true);
			B->ApplyHit(F, N.BeamDps * Hard * Bank * Dt, Ray, Hit, nullptr, S);
		}
	}
	else if (bBeam) { StopBeam(); }
	if (bTorpedo && ClearShot(Launch))
	{
		TorpedoTimer = N.TorpedoSeconds; FiredAgo = 0.f;
		const FTransform At(Dir.Rotation(),Launch);
		if (APhotonTorpedo* T = World->SpawnActorDeferred<APhotonTorpedo>(APhotonTorpedo::StaticClass(), At, S, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			T->GlowColor = N.Weapon; T->Damage = N.TorpedoDamage * Hard * Tube;
			UGameplayStatics::FinishSpawningActor(T, At);
			T->Launch(Dir, S->Velocity.Size(), F, Dir);
		}
	}
}
