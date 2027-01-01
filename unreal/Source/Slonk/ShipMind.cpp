#include "ShipMind.h"
#include "VesselDesign.h"

namespace SlonkMind
{

float FNature::Might() const
{
	const float Beam = BeamDps * BeamSeconds / FMath::Max(BeamSeconds + BeamPause, 0.1f), Torpedo = TorpedoDamage / FMath::Max(TorpedoSeconds, 0.1f);
	return MightOf(Beam + Torpedo, Hull + Shields);
}

FNature NatureOf(EStarshipClass Class, int32 Seed)
{
	using C = EStarshipClass;
	FNature N;
	FRandomStream Rng(Seed * 53 + 29);
	const auto Build = [&N](float Hull, float Shields, float Dps, float Torpedo, float Every) { N.Hull = Hull; N.Shields = Shields; N.BeamDps = Dps; N.TorpedoDamage = Torpedo; N.TorpedoSeconds = Every; };
	const auto Fly = [&N](double MetresS, double MetresS2, float Turn) { N.SpeedCmS = MetresS * 100.0; N.AccelCmS2 = MetresS2 * 100.0; N.TurnRate = Turn; };
	if (SlonkDesign::IsKlingon(Class))
	{
		N.Temper = ETemper::Proud; N.Voice = EVoice::Klingon; N.Weapon = FLinearColor(0.25f, 1.f, 0.3f);
		N.Patience = 22.f; N.ArmSeconds = 3.f; N.Aim = 0.78f; N.SpaceCm = 5.0e7; N.BreakAt = 0.2f;
		Build(380.f, 320.f, 20.f, 22.f, 8.f); Fly(480.0, 260.0, 1.2f);
		if (Class == C::Ktinga) { Build(420.f, 380.f, 22.f, 24.f, 8.f); }
		if (Class == C::KtingaFlagship) { Build(560.f, 520.f, 22.f, 26.f, 8.f); Fly(420.0, 220.0, 1.f); }
	}
	else if (SlonkDesign::IsRomulan(Class))
	{
		N.Temper = ETemper::Sly; N.Voice = EVoice::Romulan; N.Weapon = FLinearColor(0.07f, 1.f, 0.32f); N.bCloaks = true;
		N.Patience = 30.f; N.ArmSeconds = 2.5f; N.Aim = 0.84f; N.SpaceCm = 6.0e7; N.BreakAt = 0.45f;
		Build(260.f, 240.f, 18.f, 40.f, 12.f); Fly(520.0, 300.0, 1.3f);
		if (Class == C::RomulanStormwing) { Build(420.f, 420.f, 22.f, 34.f, 10.f); Fly(440.0, 220.0, 1.f); }
		if (Class == C::RomulanScout) { Build(140.f, 140.f, 12.f, 0.f, 9.f); N.Temper = ETemper::Wary; Fly(640.0, 380.0, 1.6f); }
		if (Class == C::RomulanEscort) { Build(320.f, 300.f, 20.f, 22.f, 9.f); }
		if (SlonkDesign::IsWarbird(Class))
		{
			const bool bHeavy = Class == C::RomulanHeavyWarbird;
			Build(bHeavy ? 1700.f : 1400.f, bHeavy ? 1700.f : 1400.f, bHeavy ? 20.f : 16.f, bHeavy ? 28.f : 24.f, 9.f); Fly(180.0, 70.0, 0.45f);
			N.bGreat = true; N.BeamCm = 2.4e6; N.BreakAt = 0.55f;
		}
	}
	else if (SlonkDesign::IsOrion(Class))
	{
		N.Temper = ETemper::Greedy; N.Voice = EVoice::Orion; N.Weapon = FLinearColor(1.f, 0.72f, 0.1f);
		N.Patience = 18.f; N.ArmSeconds = 2.5f; N.Aim = 0.66f; N.SpaceCm = 2.5e7; N.BreakAt = 0.5f; N.YieldAt = 0.35f;
		Build(240.f, 220.f, 20.f, 0.f, 9.f); Fly(600.0, 360.0, 1.6f);
		if (Class == C::OrionMerchant) { Build(260.f, 160.f, 6.f, 0.f, 9.f); N.Temper = ETemper::Meek; N.YieldAt = 0.5f; Fly(260.0, 90.0, 0.7f); }
		if (Class == C::OrionInterceptor) { Build(80.f, 80.f, 12.f, 0.f, 9.f); Fly(780.0, 500.0, 2.2f); }
	}
	else if (SlonkDesign::IsAndorian(Class))
	{
		N.Temper = ETemper::Proud; N.Voice = EVoice::Andorian; N.Weapon = FLinearColor(0.35f, 0.75f, 1.f);
		N.Patience = 25.f; N.Aim = 0.84f; N.SpaceCm = 2.0e7; N.BreakAt = 0.3f; N.YieldAt = 0.12f;
		Build(260.f, 240.f, 22.f, 0.f, 9.f); Fly(560.0, 320.0, 1.4f);
		if (Class == C::AndorianCruiser) { Build(460.f, 440.f, 22.f, 22.f, 9.f); Fly(420.0, 200.0, 1.f); }
		if (Class == C::AndorianPatrol) { Build(130.f, 110.f, 14.f, 0.f, 9.f); Fly(660.0, 420.0, 1.9f); }
	}
	else if (SlonkDesign::IsVulcan(Class))
	{
		N.Temper = ETemper::Steady; N.Voice = EVoice::Vulcan; N.Weapon = FLinearColor(1.f, 0.35f, 0.1f);
		N.SpaceCm = 1.0e7; N.BreakAt = 0.5f; N.YieldAt = 0.25f; N.Aim = 0.88f;
		Build(240.f, 300.f, 8.f, 0.f, 9.f); Fly(360.0, 160.0, 0.9f);
		if (Class == C::VulcanCruiser) { Build(460.f, 560.f, 24.f, 0.f, 9.f); }
		if (Class == C::VulcanLaunch) { Build(40.f, 40.f, 0.f, 0.f, 9.f); N.Temper = ETemper::Meek; }
	}
	else if (SlonkDesign::IsTellarite(Class))
	{
		N.Temper = ETemper::Steady; N.Voice = EVoice::Tellarite; N.Weapon = FLinearColor(1.f, 0.45f, 0.2f);
		N.SpaceCm = 1.0e7; N.BreakAt = 0.35f; N.YieldAt = 0.2f; N.Aim = 0.65f;
		Build(460.f, 300.f, 20.f, 22.f, 9.f); Fly(380.0, 180.0, 0.9f);
		if (Class != C::TellariteCruiser) { const bool bTug = Class == C::TellariteTug; Build(bTug ? 200.f : 300.f, bTug ? 80.f : 140.f, 0.f, 0.f, 9.f); N.Temper = ETemper::Meek; N.YieldAt = 0.5f; Fly(240.0, 80.0, 0.6f); }
	}
	else if (Class == C::Freighter)
	{
		N.Temper = ETemper::Meek; N.Voice = EVoice::Trader; Build(260.f, 80.f, 0.f, 0.f, 9.f); Fly(220.0, 70.0, 0.5f);
		N.SpaceCm = 1.0e7; N.BreakAt = 0.9f; N.YieldAt = 0.6f;
	}
	else if (Class == C::Visitor)
	{
		// (Nobody knows what a people is like till somebody meets them.)
		const float P = Rng.FRand();
		N.Temper = P < 0.35f ? ETemper::Wary : P < 0.65f ? ETemper::Steady : P < 0.85f ? ETemper::Proud : ETemper::Meek;
		N.Voice = EVoice::Stranger; N.Weapon = FLinearColor(0.75f, 0.35f, 1.f);
		Build(Rng.FRandRange(260.f, 520.f), Rng.FRandRange(200.f, 560.f), Rng.FRandRange(12.f, 24.f), Rng.FRand() < 0.5f ? Rng.FRandRange(16.f, 30.f) : 0.f, 10.f);
		Fly(Rng.FRandRange(280.f, 560.f), Rng.FRandRange(120.f, 320.f), Rng.FRandRange(0.7f, 1.5f));
		N.YieldAt = 0.2f;
	}
	else
	{
		N.Temper = ETemper::Steady; N.Voice = EVoice::Starfleet;
		N.SpaceCm = 0.0; N.BreakAt = 0.35f; N.YieldAt = 0.f; N.Patience = 30.f; N.Aim = 0.8f;
		Build(400.f, 400.f, 22.f, 22.f, 8.f); Fly(460.0, 240.0, 1.1f);
		if (Class == C::Miranda) { Build(340.f, 320.f, 20.f, 20.f, 9.f); Fly(500.0, 280.0, 1.2f); }
		if (Class == C::Excelsior) { Build(560.f, 560.f, 26.f, 24.f, 7.f); Fly(400.0, 200.0, 0.9f); }
	}
	// (Our own two banks give sixty a second between them, and a torpedo sixty: what will stand up to that for a minute or so.)
	N.Hull *= Stout; N.Shields *= Stout;
	// One captain is not another: a little more or less nerve in each.
	N.BreakAt = FMath::Clamp(N.BreakAt + Rng.FRandRange(-0.08f, 0.08f), 0.05f, 0.95f);
	if (N.YieldAt > 0.f) { N.YieldAt = FMath::Clamp(N.YieldAt + Rng.FRandRange(-0.06f, 0.06f), 0.05f, N.BreakAt - 0.02f); }
	N.Patience *= Rng.FRandRange(0.8f, 1.25f);
	N.Aim *= Rng.FRandRange(0.9f, 1.1f);
	return N;
}

// ---------------------------------------------------------------------------------------------------------------------
// The mind

void FMind::Begin(const FNature& InNature, int32 Seed, float InSpent)
{
	*this = FMind();
	Nature = InNature; Spent = InSpent;
}

void FMind::Struck(float Share)
{
	if (SinceFirst > 60.f) { SinceFirst = 0.f; Taken = 0.f; }
	bStruck = true; Taken += Share; SinceStruck = 0.f;
}

void FMind::Alarmed()
{
	// (What is done to one of them is done to her, near enough: she does not think it over while it is going on.)
	if ((Mood == EMood::Calm || Mood == EMood::Warning) && Able()) { bAlarmed = true; SinceStruck = 0.f; }
}

void FMind::Ordered()
{
	if (!Able() || Mood == EMood::Leaving || Mood == EMood::Yielded) { return; }
	if (Mood != EMood::Fighting) { Enter(EMood::Fighting); ArmLeft = Nature.ArmSeconds; }
	bOrdered = true;
}

void FMind::Released()
{
	if (Mood == EMood::Warning || Mood == EMood::Fighting) { Enter(EMood::Calm); Truce = 0.f; }
}

void FMind::Spring(float Arm)
{
	if (!Able()) { return; }
	Enter(EMood::Fighting); Say(ESay::Ambush); ArmLeft = Arm; bWeBegan = false;
}

void FMind::Caught(const FOther& Other, bool bHarm)
{
	// (A blow that found her has its own answer.)
	if (Mood != EMood::Calm) { return; }
	bCaught = true; bOnlyWatched = !bHarm;
	// (A long way off there is nothing to stay for: she is found, and she goes.)
	const bool bWould = Dares(Other), bStays = Other.RangeCm < Nature.SpaceCm * 1.2 && (bWould || Nature.Temper == ETemper::Proud || Nature.Temper == ETemper::Sly || Nature.Temper == ETemper::Steady);
	if (bStays) { Warn(ESay::Caught, bWould); bCaught = true; bOnlyWatched = !bHarm; } else { Leave(ESay::Caught); }
}

bool FMind::Looked(const FOther& Other, const FOwn& Own)
{
	if (Mood != EMood::Warning || !bScanWarned || bLooked) { return false; }
	// (Who would fight for it gives us a last chance to put it right; the others have no more reason to stay.)
	if (Dares(Other) && Own.Regard < -0.1f && Nature.Temper != ETemper::Sly) { bLooked = true; Say(ESay::Looked); Patience = FMath::Clamp(Patience, 10.f, 15.f); bWillAct = bAwaits = true; }
	else if (Nature.Temper == ETemper::Proud) { Enter(EMood::Calm); Say(ESay::Looked); ScannedFor = 0.f; }
	else { Leave(ESay::Looked); }
	return true;
}

void FMind::Meet(const FOther& Other, const FOwn& Own)
{
	if (Mood != EMood::Calm || !Unwelcome(Other, Own) || Nature.Temper == ETemper::Meek || Nature.Temper == ETemper::Wary) { return; }
	Enter(EMood::Warning);
	bWillAct = WouldFire(Other); Patience = Nature.Patience * 1.5f; bAwaits = true;
}

void FMind::Enter(EMood To)
{
	if (To == Mood) { return; }
	Mood = To; InMood = FarFor = 0.f; bAwaits = false; Refusals = 0; Deaf = 0.f; bWillAct = false; Content = 0.f;
	bCloak = bOrdered = bCaught = bOnlyWatched = bScanWarned = bLooked = false; ArmLeft = 0.f;
	Move = To == EMood::Fighting ? EMove::Attack : To == EMood::Leaving ? EMove::Away : To == EMood::Calm ? EMove::Own : EMove::Stand;
	if (To == EMood::Yielded) { bShields = false; } else if (To != EMood::Calm) { bShields = true; }
	// (Whatever had been agreed is not worth much now.)
	if (To == EMood::Fighting) { Truce = 0.f; bLeave = false; }
	// It is over, and what comes after is another matter.
	if (To == EMood::Calm) { bToldScanned = bToldLocked = false; bWeBegan = bSpared = bBetrayed = false; Promises = 0; }
}

void FMind::Warn(ESay What, bool bAct)
{
	Enter(EMood::Warning); Say(What);
	bWillAct = bAct; Patience = Nature.Patience; bAwaits = true;
}

void FMind::Fight()
{
	if (Mood == EMood::Fighting) { return; }
	Enter(EMood::Fighting); Say(ESay::Fight);
	ArmLeft = Nature.ArmSeconds;
	if (Nature.bCloaks) { bCloak = true; CloakLeft = 9.f; ArmLeft += CloakLeft; }
}

void FMind::Leave(ESay What)
{
	Enter(EMood::Leaving); Say(What);
	// (One that can go unseen does.)
	bCloak = Nature.bCloaks;
}

void FMind::Yield()
{
	Enter(EMood::Yielded); Say(ESay::Yield); bAwaits = true; Truce = 0.f;
}

void FMind::Peace(ESay What, float Seconds)
{
	Enter(EMood::Calm); Say(What);
	Truce = Seconds; LockedFor = ScannedFor = 0.f; Taken = 0.f; SinceFirst = 1000.f; bToldLocked = bToldScanned = false;
}

bool FMind::Unwelcome(const FOther& Other, const FOwn& Own, double Margin) const
{
	if (Nature.SpaceCm <= 0.0 || Truce > 0.f || Other.bGone || Other.bBeaten) { return false; }
	// A sworn enemy anywhere; and in their own space, for those who are jealous of it, anybody who is not a friend.
	const bool bJealous = Nature.Temper == ETemper::Proud || Nature.Temper == ETemper::Sly;
	const bool bUnloved = Own.Regard < -0.5f || (Own.bHome && bJealous && Own.Regard < 0.3f);
	return bUnloved && Other.RangeCm < Nature.SpaceCm * Margin;
}

bool FMind::WouldFire(const FOther& Other) const
{
	if (!Able()) { return false; }
	switch (Nature.Temper)
	{
	case ETemper::Proud: return Other.Might < 3.5f;
	case ETemper::Sly: return Other.Might < 2.5f;
	case ETemper::Greedy: return Other.Might < 1.2f;
	default: return false;
	}
}

void FMind::Provoked(const FOther& Other, const FOwn& Own)
{
	bWeBegan = true; Truce = 0.f;
	switch (Nature.Temper)
	{
	case ETemper::Proud: case ETemper::Sly: if (Able()) { Fight(); } else { Leave(ESay::Leave); } break;
	case ETemper::Greedy: if (Able() && Other.Might < 1.3f) { Fight(); } else { Leave(ESay::Leave); } break;
	case ETemper::Steady: if (Able()) { Warn(ESay::Protest, false); } else { Leave(ESay::Help); } break;
	case ETemper::Wary: if (Able() && Other.Might < 0.8f) { Fight(); } else { Leave(ESay::Protest); } break;
	default: Leave(ESay::Help); break;
	}
}

void FMind::Think(float Dt, const FOther& Other, const FOwn& Own)
{
	InMood += Dt; SinceStruck += Dt; SinceFirst += Dt; Spent = Own.bArmed ? 0.f : Spent + Dt;
	Truce = FMath::Max(0.f, Truce - Dt); Deaf = FMath::Max(0.f, Deaf - Dt);
	const bool bHit = bStruck; bStruck = false;
	const bool bAlarm = bAlarmed; bAlarmed = false;
	const bool bLocked = Other.bLocked && !Other.bGone && Other.RangeCm < 1.5e7;
	LockedFor = bLocked ? FMath::Min(LockedFor + Dt, 4.f) : FMath::Max(0.f, LockedFor - Dt);
	const bool bScans = Other.bScans && !Other.bGone;
	ScannedFor = bScans ? ScannedFor + Dt : 0.f;
	if (Mood == EMood::Calm)
	{
		if (InMood > 20.f) { bShields = false; }
		// (What was on its way when it was made up is not a new blow.)
		if (bHit && (Truce <= 0.f || InMood > 1.5f)) { Provoked(Other, Own); return; }
		if (bAlarm) { Warn(ESay::Protest, false); return; }
		// (Whatever has been agreed between us, it was not that we might look through her.)
		if (ScannedFor > 1.f && !bToldScanned && MindsScan(Own))
		{
			bToldScanned = true;
			if (ResentsScan(Own)) { Warn(ESay::Scanned, WouldFire(Other)); bScanWarned = true; return; }
			Say(ESay::Scanned);
		}
		if (Truce > 0.f || Other.bGone) { return; }
		if (bLocked && LockedFor > 3.f && !bToldLocked) { bToldLocked = true; Warn(ESay::Locked, WouldFire(Other)); return; }
		if (Unwelcome(Other, Own))
		{
			if (Nature.Temper == ETemper::Meek || Nature.Temper == ETemper::Wary) { Leave(ESay::Leave); } else { Warn(ESay::KeepOff, WouldFire(Other)); }
		}
	}
	else if (Mood == EMood::Warning)
	{
		if (bHit)
		{
			bWeBegan = true;
			// (One that stands on the law gives us the time to see that it was a mistake; and not if it is half the ship.)
			const bool bSteady = Nature.Temper == ETemper::Steady;
			if (!bSteady || SinceFirst > 2.5f || Taken > 0.2f)
			{
				if (!Able() || Nature.Temper == ETemper::Meek || (Nature.Temper == ETemper::Wary && Other.Might > 0.8f)) { Leave(ESay::Help); } else { Fight(); }
				return;
			}
		}
		// (At odds with us over something else, she has this against us as well.)
		if (ScannedFor > 1.f && !bToldScanned && ResentsScan(Own)) { bToldScanned = bScanWarned = true; Say(ESay::Scanned); }
		const bool bLooks = bScans && !bLeave, bNear = Unwelcome(Other, Own, 1.2) || (bCaught && Other.RangeCm < Nature.SpaceCm * 1.2);
		// (What she spoke of is put right, and our weapons are on her still: she says so, and gives us the time to do something about that.)
		if (bLocked && LockedFor > 3.f && !bToldLocked && bScanWarned && !bLooks && !bLooked && !bNear) { bToldLocked = true; Say(ESay::Locked); Patience = FMath::Max(Patience, 12.f); bAwaits = true; }
		const bool bTrouble = bLocked || bLooks || bLooked || bNear || SinceStruck < 10.f;
		Content = bTrouble ? 0.f : Content + Dt;
		if (Content > 4.f) { Peace(ESay::Satisfied, 90.f); return; }
		// (One that stands on the law stands there for as long as it takes. The others do something about it, or go.)
		if (bTrouble && SinceStruck >= 10.f && Nature.Temper != ETemper::Steady)
		{
			bWillAct = Dares(Other); Patience -= Dt;
			if (Patience <= 0.f) { if (bWillAct) { Fight(); } else { Leave(ESay::Leave); } }
		}
	}
	else if (Mood == EMood::Fighting)
	{
		if (CloakLeft > 0.f) { CloakLeft -= Dt; if (CloakLeft <= 0.f) { bCloak = false; } }
		if (ArmLeft > 0.f) { ArmLeft -= Dt; }
		// (One who fights because she was asked to has done what she was asked.)
		if (bOrdered && (Other.bBeaten || Other.bGone || Other.RangeCm > 3.0e8)) { Released(); return; }
		if (Other.bBeaten) { Leave(ESay::Won); return; }
		// (However far off they are, whoever is still hitting her is not gone.)
		// (Nor is one who has only got ahead of her for a moment, or gone behind a world: she goes after them for as long as she has patience, and for as long as another with her has them in sight.)
		FarFor = !Other.bTold && Other.RangeCm > Nature.FarCm() && SinceStruck > 10.f ? FarFor + Dt : 0.f;
		if (!bOrdered && (Other.bGone || FarFor > Nature.Patience)) { Enter(EMood::Calm); Truce = 60.f; return; }
		if (Own.Hull < Nature.YieldAt) { Yield(); return; }
		if (Own.Hull < Nature.BreakAt || (Own.Shields < 0.15f && Other.Might > 2.2f)) { Leave(ESay::Leave); return; }
		// Nothing left to fight with: she runs for it, and if there is nothing to run with either, gives in, if she is one who ever does.
		if (Nature.IsArmed() && !Able()) { if (Own.bAdrift && Nature.YieldAt > 0.f) { Yield(); } else { Leave(ESay::Leave); } return; }
		// Those who never wanted it leave off as soon as we do.
		const bool bUnwilling = !bOrdered && (Nature.Temper == ETemper::Steady || Nature.Temper == ETemper::Wary);
		if (bUnwilling && SinceStruck > 8.f && !bLocked) { Peace(ESay::Truce, 60.f); }
	}
	else if (Mood == EMood::Leaving)
	{
		if (CloakLeft > 0.f) { CloakLeft = 0.f; }
		// (Nobody strikes twice to the one who fired on her for it.)
		if (bHit && Nature.YieldAt > 0.f && (Own.Hull < Nature.YieldAt || Own.bAdrift) && !bSpared && !bBetrayed) { Yield(); return; }
		// She does not need to be hidden to be gone, and cannot go to warp till she can be seen.
		if (bCloak && InMood > 14.f && SinceStruck > 6.f && Other.RangeCm > 4.0e6) { bCloak = false; }
		if (Other.bGone || Other.RangeCm > 3.0e8) { Enter(EMood::Calm); Truce = FMath::Max(Truce, 120.f); }
	}
	else
	{
		// She has struck. Fired on all the same, she runs for it with what she has.
		if (bHit && InMood > 1.5f) { bBetrayed = true; Leave(ESay::Betrayed); return; }
		// (Waiting to see what we do, she waits: at the speed of a chase she is two hundred kilometres off as soon as she has stopped.)
		if ((SinceStruck > 60.f && !bLocked) || (Other.RangeCm > 2.0e7 && InMood > 30.f) || Other.bGone) { bSpared = true; Leave(ESay::Leave); }
	}
}

bool FMind::HasSense(EHail Hail, EMood Mood)
{
	switch (Hail)
	{
	case EHail::Greet: return Mood == EMood::Calm;
	case EHail::Peace: return Mood == EMood::Warning || Mood == EMood::Fighting || Mood == EMood::Leaving;
	case EHail::StandDown: return Mood == EMood::Warning || Mood == EMood::Fighting || Mood == EMood::Leaving;
	case EHail::Withdraw: return Mood == EMood::Warning || Mood == EMood::Fighting;
	case EHail::Strike: return Mood == EMood::Fighting;
	default: return false;
	}
}

float FMind::Odds(EHail Hail, float Skill, const FOther& Other, const FOwn& Own) const
{
	const int32 T = (int32)Nature.Temper;   // Meek, Wary, Steady, Proud, Sly, Greedy
	const bool bFight = Mood == EMood::Fighting;
	const float Fresh = FMath::Clamp(1.f - SinceStruck / 6.f, 0.f, 1.f);   // (words with a beam still warm behind them)
	float P = 1.f;
	switch (Hail)
	{
	case EHail::Peace:
	{
		static const float Base[6] = { 0.85f, 0.7f, 0.8f, 0.3f, 0.3f, 0.45f };
		P = Base[T] + Skill * 0.35f + Own.Regard * 0.3f - (bWeBegan ? 0.2f : 0.f) - (bFight ? 0.1f : 0.f) - (Other.bLocked ? 0.2f : 0.f) - Fresh * 0.3f + (1.f - Own.Hull) * 0.35f;
		break;
	}
	case EHail::StandDown:
	{
		static const float Base[6] = { 0.7f, 0.4f, 0.1f, -0.05f, 0.1f, 0.35f };
		P = Base[T] + Skill * 0.2f + FMath::Clamp((Other.Might - 1.f) * 0.25f, -0.3f, 0.35f) + (1.f - Own.Hull) * 0.55f + (1.f - Own.Shields) * 0.2f - FMath::Max(Own.Regard, 0.f) * 0.2f;
		break;
	}
	case EHail::Withdraw:
	{
		// (Told to go, going is all that was asked. In a fight it is asking for a favour.)
		static const float Base[6] = { 1.f, 0.95f, 1.f, 0.45f, 0.6f, 0.4f };
		P = bFight ? Base[T] + Skill * 0.2f + Own.Regard * 0.2f - (bWeBegan ? 0.15f : 0.f) + (1.f - Own.Hull) * 0.3f - 0.25f * Promises : 1.f - 0.4f * Promises;
		break;
	}
	default: return 1.f;
	}
	if (P < 1.f) { P -= Refusals * 0.12f; }
	return P >= 1.f && Hail == EHail::Withdraw ? 1.f : FMath::Clamp(P, 0.03f, 0.95f);
}

bool FMind::Hear(EHail Hail, float Roll, float Skill, const FOther& Other, const FOwn& Own)
{
	if (!CanHear(Hail)) { return false; }
	if (Hail == EHail::Greet) { Say(ESay::Greet); return true; }
	if (Roll >= Odds(Hail, Skill, Other, Own)) { ++Refusals; Deaf = 10.f; bAwaits = false; Say(ESay::Refuse); return false; }
	switch (Hail)
	{
	case EHail::Peace:
		// (Told that it is only to look, she lets us look.)
		bLeave = bLeave || bScanWarned;
		if (Mood == EMood::Leaving) { Say(ESay::Truce); Truce = 300.f; } else { Peace(ESay::Truce, 300.f); }
		break;
	case EHail::StandDown:
		if (Mood != EMood::Leaving && Nature.YieldAt <= 0.f) { Leave(ESay::Leave); }
		else if (Own.Hull < 0.6f || Own.Shields < 0.25f || !Able()) { Yield(); }
		else { Leave(ESay::Leave); }
		break;
	case EHail::Withdraw:
	{
		// She holds her fire while we go; and goes on where she was if we do not.
		const bool bWas = Mood == EMood::Fighting || bWillAct;
		if (Mood == EMood::Fighting) { Enter(EMood::Warning); }
		++Promises; bWillAct = bWas; Patience = 45.f; bAwaits = bLooked = false; SinceStruck = FMath::Max(SinceStruck, 10.f); Say(ESay::Truce);
		break;
	}
	case EHail::Strike: Leave(ESay::Won); break;
	default: break;
	}
	// (She goes because it was agreed that she should.)
	if (Mood == EMood::Leaving) { Truce = FMath::Max(Truce, 120.f); }
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// The helm

void FHelm::NextLeg(const FNature& Nature, double Keep, const FVector& Rel, const FVector& Vel)
{
	const FVector Off = Rel.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	FVector Side = FVector::CrossProduct(Off, Rng.GetUnitVector()).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector); Side.Z *= 0.5;
	Leg = 0.f; From = Off;
	// In past them on one side, then out beyond and round for another go.
	if (bIn) { Goal = Side.GetSafeNormal() * (Keep + Rng.FRandRange(1.2e5f, 2.2e5f)) - Off * 1.5e5; }
	else { Goal = ((Vel.GetSafeNormal(UE_SMALL_NUMBER, -Off) + Side * Rng.FRandRange(0.3f, 0.9f)).GetSafeNormal()) * (Keep + Rng.FRandRange(6.0e5f, 9.0e5f)); }
}

void FHelm::Fly(float Dt, const FNature& Nature, EMove Move, double Keep, FVector& Rel, FVector& Vel, FVector& OutFace, float Thrust)
{
	const double Dist = FMath::Max(Rel.Size(), 1.0);
	const FVector Off = Rel / Dist;
	if (!bBegun) { bBegun = true; bIn = true; Around = (FVector::UpVector + Rng.GetUnitVector() * 0.5).GetSafeNormal(); NextLeg(Nature, Keep, Rel, Vel); }
	// What she was about before has nothing to do with what she is about now.
	if (Move != Last) { Last = Move; Leg = 0.f; if (Move == EMove::Attack) { bIn = true; NextLeg(Nature, Keep, Rel, Vel); } }
	Leg += Dt;
	FVector Want = FVector::ZeroVector;
	double Pull = Nature.AccelCmS2;
	OutFace = -Off;
	// A long way off, straight for a place from which a run can begin, as fast as is any use.
	const double Out = Keep + (Nature.bGreat ? 1.0e6 : 7.5e5);
	// (Never faster than will let her stop, and up to two hundred kilometres a second with room for it.)
	auto Toward = [&](const FVector& Place, double Slowest) { const FVector To = Place - Rel; const double D = To.Size(); return To.GetSafeNormal() * FMath::Clamp(D / 4.0, Slowest, 2.0e7); };
	switch (Move)
	{
	case EMove::Attack:
		if (Dist > Out * 1.8) { Want = Toward(Off * Out, Nature.SpeedCmS); Pull = FMath::Max(Pull, Want.Size() * 0.5 + (Vel - Want).Size() * 0.5); }
		else if (Nature.bGreat)
		{
			// Round them at the distance that suits her guns.
			const FVector Along = FVector::CrossProduct(Around, Off).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
			Want = Along * Nature.SpeedCmS + Off * FMath::Clamp((Out - Dist) / 8.0, -Nature.SpeedCmS, Nature.SpeedCmS);
		}
		else
		{
			const FVector To = Goal - Rel;
			if (To.Size() < 1.5e5 || (bIn && FVector::DotProduct(To, From) > 0.0) || Leg > 40.f) { bIn = !bIn; NextLeg(Nature, Keep, Rel, Vel); }
			Want = (Goal - Rel).GetSafeNormal() * Nature.SpeedCmS * (bIn ? 1.0 : 1.15);
			if (!bIn) { OutFace = Vel.GetSafeNormal(UE_SMALL_NUMBER, Off); }
		}
		break;
	case EMove::Away:
		Want = Off * FMath::Min(Nature.SpeedCmS * 1.5 + FMath::Square((double)Leg) * 1.0e4, 2.0e7);
		Pull = FMath::Max(Pull, Want.Size() * 0.3);
		OutFace = Off;
		break;
	// (Lying to: she takes the way off her, with her bow to them; and from the speeds of a chase in seconds, not in an hour.)
	default: Pull = FMath::Max(Pull, Vel.Size() * 0.5); break;
	}
	// Off their hull, whatever else she is about.
	const double Near = Keep * 1.25 + 4.0e4;
	if (Dist < Near) { Want += Off * Nature.SpeedCmS * 2.0 * (Near - Dist) / Near; Pull *= 2.5; }
	Vel += (Want - Vel).GetClampedToMaxSize(Pull * Dt * (Dist < Near ? 1.f : Thrust));
	Rel += Vel * Dt;
	if (Rel.Size() < Keep) { Rel = Rel.GetSafeNormal(UE_SMALL_NUMBER, Off) * Keep; Vel = FVector::VectorPlaneProject(Vel, Rel.GetSafeNormal()); }
}

// ---------------------------------------------------------------------------------------------------------------------
// What is said

FString Speech(EVoice Voice, ESay What, int32 Pick)
{
	// Whose voice across, what is said down, and two ways of saying it.
	static const TCHAR* Lines[(int32)EVoice::Count][(int32)ESay::Count][2] =
	{
		{	// Starfleet
			{ TEXT("Enterprise, you are standing into danger. Keep clear of us, please."), TEXT("Enterprise, give us some room.") },
			{ TEXT("Enterprise, your weapons are locked on us. Tell me that is a drill."), TEXT("Enterprise, we are reading a weapons lock. Yours. What is going on over there?") },
			{ TEXT("Enterprise, cease fire! You are firing on a Starfleet ship!"), TEXT("Cease fire, Enterprise, cease fire! We are on your side!") },
			{ TEXT("Enterprise, you leave me no choice. I will not have my people killed."), TEXT("We are returning fire, Enterprise. Stop this, for pity's sake.") },
			{ TEXT("Any ship, any ship: we are under attack by the Enterprise!"), TEXT("To all ships: the Enterprise has opened fire on us.") },
			{ TEXT("We are breaking off. Starfleet will want to hear about this, and so will I."), TEXT("We are withdrawing. There will be a board of inquiry, Captain.") },
			{ TEXT("We can do no more. Our shields are down and we have wounded. Hold your fire."), TEXT("Enough. We strike. See to my people.") },
			{ TEXT("Thank God. Hold your fire and we will hold ours, and then you can explain it."), TEXT("Agreed. Weapons are cold here. Now tell me what that was.") },
			{ TEXT("After that? Not until I see your weapons go cold."), TEXT("I would like to believe you, Captain. I don't.") },
			{ TEXT("Understood, Enterprise. No harm done."), TEXT("Very well. Let us call it a drill.") },
			{ TEXT("It's over, Enterprise. Stand by for assistance."), TEXT("Cease fire, all of you. She's done. Get the medics across.") },
			{ TEXT("Good to see you, Enterprise. Quiet out here, and long may it last."), TEXT("Enterprise! A friendly face. Our compliments to your captain.") },
			{ TEXT("We struck! In God's name, Enterprise, we struck!"), TEXT("We have surrendered! What are you doing?") },
			{ TEXT("Forgive the welcome, Enterprise. We had orders to see how you would take it."), TEXT("Weapons free. I am sorry for this.") },
			{ TEXT("Well spotted, Enterprise. That was to have been an exercise."), TEXT("You have good eyes over there. We were told to be harder to find.") },
			{ TEXT("Enterprise, you are scanning us. You might have asked; our books are open."), TEXT("We read your scan, Enterprise. Is there something that we should know?") },
			{ TEXT("You have all of it now, Enterprise. I hope that it was worth the asking."), TEXT("You could have had that for a word, Captain.") },
		},
		{	// Klingon
			{ TEXT("You have come far enough. Turn, or be turned."), TEXT("This is no road for Starfleet. Go back the way you came.") },
			{ TEXT("You point your weapons at me. Use them, or put them away."), TEXT("I see your lock, Captain. Is it courage, or bad manners?") },
			{ TEXT("You dare?"), TEXT("That was a poor shot, and a worse idea.") },
			{ TEXT("Good. Let us see what you are made of."), TEXT("Then it is a fight. I had begun to think you had forgotten how.") },
			{ TEXT("To any ship of the Empire: come, there is glory here."), TEXT("Kinsmen! To me!") },
			{ TEXT("Not today. But I have your name, Captain, and you have mine."), TEXT("My ship is hurt. My memory is not.") },
			{ TEXT("We strike. Be quick, before my first officer hears of it."), TEXT("Take the ship, then. I will not beg for her.") },
			{ TEXT("Hm. You speak plainly. I will hold, while you do."), TEXT("Enough, then. There is no honour in killing somebody who is talking.") },
			{ TEXT("Words! Come and say them closer."), TEXT("I did not come here to talk.") },
			{ TEXT("Wise. Do not make me ask again."), TEXT("Good. You can be taught.") },
			{ TEXT("Is that all? Live, then, and tell them who left you alive."), TEXT("You fought well enough. Crawl home, and come back when you are mended.") },
			{ TEXT("Enterprise. I have nothing to say to you, and no reason to shoot you. Enjoy the day."), TEXT("You are a long way from your comfortable bases, Captain.") },
			{ TEXT("You fire on a ship that has struck! Your name will be spat on from here to the homeworld!"), TEXT("Coward! We had struck!") },
			{ TEXT("Now, Enterprise! Today is a good day, and I have waited for it behind a rock!"), TEXT("You were so long in coming that my gunners were falling asleep. They are awake now.") },
			{ TEXT("You looked behind the door. Good. I was growing ashamed of standing there."), TEXT("So you have eyes. Then let us talk face to face, or do the other thing.") },
			{ TEXT("Your sensors crawl over my ship like lice. Call them off."), TEXT("You count my guns, Captain? Stop it, or I shall let you count them from the front.") },
			{ TEXT("You were told, and you looked. Now give me a reason not to answer that."), TEXT("So. You know what I carry. Shall I show you that it works?") },
		},
		{	// Romulan
			{ TEXT("You are mistaken in your position, Captain. Correct it."), TEXT("This space is watched. You will find it healthier elsewhere.") },
			{ TEXT("You have a weapon trained on us. We should so dislike a misunderstanding."), TEXT("One of us is about to make an error, Captain. Let it not be you.") },
			{ TEXT("So. That is how it is to be."), TEXT("How very direct of you.") },
			{ TEXT("You will not see us again, Captain. You will only hear of it."), TEXT("Look well at the stars. One of them is not there.") },
			{ TEXT("The Senate will learn of this within the hour."), TEXT("We are observed, Captain, and so are you.") },
			{ TEXT("We have what we came for. Good day."), TEXT("Another time. We are patient.") },
			{ TEXT("We yield. You will find nothing aboard, I assure you."), TEXT("The ship is yours, for the moment.") },
			{ TEXT("Reason, from Starfleet. I shall report it as a curiosity."), TEXT("Acceptable. Let us both forget where we were today.") },
			{ TEXT("No doubt you believe that."), TEXT("You will forgive me if I look at your weapons and not at your face.") },
			{ TEXT("Quite so."), TEXT("Then there has been no incident.") },
			{ TEXT("Your charts and your logs will do nicely. We leave you the rest."), TEXT("You are alive because it is convenient. Remember it.") },
			{ TEXT("Captain. You are being civil. What is it you want?"), TEXT("We are not here, and you have not seen us. Good day.") },
			{ TEXT("We had yielded, Captain. It is being recorded."), TEXT("And they call us treacherous.") },
			{ TEXT("You were so quiet, Captain. It seemed a pity to announce ourselves."), TEXT("You should look behind you more often.") },
			{ TEXT("How observant. We were merely passing, Captain, at some length."), TEXT("You see us. That is a thing which I shall not put in my report, and I advise you to do the same.") },
			{ TEXT("You are scanning this vessel. I am sure that it is an oversight. Correct it."), TEXT("Curiosity, Captain? It is not a healthy habit out here. Put it away.") },
			{ TEXT("You have seen what you came to see, Captain. So have we."), TEXT("You were asked, and you went on. That is what will be remembered of it.") },
		},
		{	// Orion
			{ TEXT("Private business, friend. Move along."), TEXT("You're bad for trade, Starfleet. Go and be it somewhere else.") },
			{ TEXT("Easy, easy! There's no profit in pointing that at me."), TEXT("Put it away, Captain. We're all friends, or could be.") },
			{ TEXT("Hey! That's my hull!"), TEXT("What was that for? I haven't even robbed you!") },
			{ TEXT("Right. I'll take it out of your cargo."), TEXT("Your mistake, Starfleet. Boys, there's a bonus in it.") },
			{ TEXT("Robbery! Piracy! Somebody help an honest merchant!"), TEXT("We're being attacked! By Starfleet! Is that not rich?") },
			{ TEXT("Nothing here is worth dying for. We're gone."), TEXT("I know a bad bargain when I see one. Goodbye.") },
			{ TEXT("All right, all right! We give up. Mind the paintwork."), TEXT("You win. Nobody needs to get hurt over a few crates.") },
			{ TEXT("Now that's sensible. See? Everybody goes home."), TEXT("Done. And if anyone asks, we never met.") },
			{ TEXT("Talk's cheap, Captain, and I don't deal in cheap."), TEXT("Lovely speech. No.") },
			{ TEXT("Pleasure doing business."), TEXT("That's better. No harm done, no refunds.") },
			{ TEXT("Load it up, boys, and leave them the air. We're not animals."), TEXT("Thank you kindly. We'll see ourselves out.") },
			{ TEXT("Starfleet! Whatever you've heard, it wasn't us."), TEXT("Good day to you, Captain. Nothing to declare.") },
			{ TEXT("We gave up! That's not how it's done!"), TEXT("Hey! There are rules!") },
			{ TEXT("Surprise, Starfleet! Hands up, holds open!"), TEXT("Now, boys, now, while their shields are down!") },
			{ TEXT("Ah. You saw us. We were only resting, friend. It is a very restful spot."), TEXT("All right, all right, there you have us. No law against sitting in the dark, is there?") },
			{ TEXT("Hey, hey! What's in my holds is between me and my customers. Switch that off."), TEXT("Looking costs, Starfleet. Everything costs. Turn it off and we'll call it a sample.") },
			{ TEXT("Had a good look? Then you'll have seen that we don't like being looked at."), TEXT("Now you know what we carry, and I know that you can't be told. Bad for both of us.") },
		},
		{	// Andorian
			{ TEXT("You crowd us, Enterprise. Stand off."), TEXT("That is close enough.") },
			{ TEXT("Allies do not aim at one another. Explain yourself, and briefly."), TEXT("My antennae itch, Captain. Take your weapons off my ship.") },
			{ TEXT("You would fire on an ally?"), TEXT("The ice take you! We are of the Federation!") },
			{ TEXT("Then you have earned what is coming."), TEXT("So be it. My blade is out.") },
			{ TEXT("Any ship: the Enterprise has lost her mind!"), TEXT("We are fired on by Starfleet! Come to us!") },
			{ TEXT("I must think of my crew. This is not finished."), TEXT("We go. Andoria will ask you why.") },
			{ TEXT("We can fight no more. It gives me no joy to say so."), TEXT("Enough. We strike, and I will remember who asked it.") },
			{ TEXT("An apology is a hard thing to say well. I accept yours."), TEXT("Then we were both hasty. Let it lie.") },
			{ TEXT("No. You have not earned that yet."), TEXT("Say it with your shields down, and I may listen.") },
			{ TEXT("Good. I should have hated to be the first."), TEXT("We understand each other.") },
			{ TEXT("It is done. Look to your wounded."), TEXT("You will live. Learn from it.") },
			{ TEXT("Enterprise! Cold skies to you, and a warm bridge."), TEXT("Well met, Captain. It is good to see a ship with some teeth.") },
			{ TEXT("We had struck! Is there no shame in you?"), TEXT("That was murder, Captain.") },
			{ TEXT("You did not think to look for us. Think of it now."), TEXT("The cold comes from behind, Enterprise.") },
			{ TEXT("You found us. Then there is a use for your sensors after all."), TEXT("We watch who comes and goes. You have seen us do it, and that is all that there is to it.") },
			{ TEXT("One does not go through an ally's pockets, Captain. Ask, or leave off."), TEXT("We feel your sensors on us. At home that is an insult. Here, I will take it for a mistake. Once.") },
			{ TEXT("You had your answer, and you went on looking. I shall not forget it."), TEXT("Now you have seen it all. I hope that you are ashamed of it.") },
		},
		{	// Vulcan
			{ TEXT("Your present course serves no purpose. We ask that you alter it."), TEXT("You are nearer than is prudent, Enterprise.") },
			{ TEXT("Your weapons are locked on this vessel. We assume a malfunction."), TEXT("We note a targeting lock. It is illogical. Please correct it.") },
			{ TEXT("You have fired on us. Cease, and state your reasons."), TEXT("Enterprise, there is no cause for this. Cease fire.") },
			{ TEXT("We regret this. We will nevertheless defend ourselves."), TEXT("Reason having failed, we are left with the alternative.") },
			{ TEXT("To any vessel: we are under attack, without cause, by the Enterprise."), TEXT("We require assistance. The Enterprise is firing on us.") },
			{ TEXT("To remain would be illogical. We are leaving."), TEXT("We withdraw. The matter will be raised where it can be judged.") },
			{ TEXT("Further resistance would cost lives and gain nothing. We surrender."), TEXT("We strike. There are injured aboard; we ask your help with them.") },
			{ TEXT("That is sensible. We shall both be the better for it."), TEXT("Agreed. We bear no grudge; it would serve nothing.") },
			{ TEXT("Your words and your weapons do not agree. We shall believe the weapons."), TEXT("We see no reason to credit that.") },
			{ TEXT("Thank you."), TEXT("The matter is closed.") },
			{ TEXT("You are disabled. We will send our physicians across, if you will have them."), TEXT("It is over. It need not have begun.") },
			{ TEXT("Peace and long life, Captain. Our survey proceeds."), TEXT("Enterprise. Your presence is agreeable.") },
			{ TEXT("We had surrendered. There is no logic that excuses this."), TEXT("You fire on the helpless. We had thought better of you.") },
			{ TEXT("Your inattention was predictable. We regret that we have to make use of it."), TEXT("We have calculated this moment with some care.") },
			{ TEXT("You have detected us. Concealment has no more purpose; we shall explain ourselves."), TEXT("We were observing you. It seemed courteous not to mention it.") },
			{ TEXT("You are scanning this vessel. We have nothing to hide. It would have been polite to ask."), TEXT("Your sensors are on us. If there is a question, Captain, it can be put in words.") },
			{ TEXT("You now have a complete description of us. We trust that it will be put to some use."), TEXT("We had objected. It is recorded that you continued.") },
		},
		{	// Tellarite
			{ TEXT("Are you lost, or only rude? Give us room!"), TEXT("You fly like a cargo pod. Do it further off.") },
			{ TEXT("Aiming at us! I've had better threats from my grandchildren."), TEXT("Point that somewhere useful, like your own foot.") },
			{ TEXT("You shot us! What sort of argument is that?"), TEXT("Of all the stupid, cloth-eared, ham-handed - stop shooting!") },
			{ TEXT("Fine! You want an argument? Here's mine!"), TEXT("Let me put it in words you'll understand.") },
			{ TEXT("Help! We're being shot at by idiots!"), TEXT("Somebody come and take this fool off us!") },
			{ TEXT("I'm leaving. Not because of you. I have better things to do."), TEXT("You win the argument. You're still wrong.") },
			{ TEXT("All right! We give up. I'd like it noted that you started it."), TEXT("Stop, stop. You've made your point, and most of it's in my engine room.") },
			{ TEXT("That's the first sensible thing anybody's said all day."), TEXT("Apology accepted. It was a poor one.") },
			{ TEXT("Ha! Try again, with more thought in it."), TEXT("No. And your grammar is dreadful.") },
			{ TEXT("Hmph. Was that so hard?"), TEXT("Better. Not good. Better.") },
			{ TEXT("Told you so. Do you need a tow?"), TEXT("And that is why you don't start what you can't finish.") },
			{ TEXT("Enterprise. She looked bigger in the pictures."), TEXT("You again! What do you want? Don't answer, I'm enjoying the quiet.") },
			{ TEXT("We surrendered, you lunatics!"), TEXT("We'd stopped! There's no arguing with some people!") },
			{ TEXT("Ha! Asleep on your feet, the lot of you!"), TEXT("You never looked up, you fools! Nobody ever looks up!") },
			{ TEXT("You took your time! We have been sitting here for hours!"), TEXT("Yes, yes, you found us. Do you want a medal?") },
			{ TEXT("Oi! Who said that you could look in there? Were you raised in an airlock?"), TEXT("If you want to know what we carry, ask! Then I can have the pleasure of not telling you!") },
			{ TEXT("Well? Seen enough? I want it back when you've finished with it!"), TEXT("No manners. None. I shall be dining out on this for a year.") },
		},
		{	// Trader
			{ TEXT("Enterprise, we're heavy and we don't turn well. Give us room, would you?"), TEXT("Stand clear, please, Enterprise. This tub takes an hour to stop.") },
			{ TEXT("Enterprise? Our board says you're aiming at us. We're carrying grain!"), TEXT("Don't shoot! We'll open the holds, look all you like!") },
			{ TEXT("You hit us! We're a freighter!"), TEXT("What have we done? We're civilians!") },
			{ TEXT("We've nothing to fight you with!"), TEXT("Leave us alone!") },
			{ TEXT("Mayday, mayday! We're under fire!"), TEXT("Mayday! Any ship! They're shooting at us!") },
			{ TEXT("We're going, we're going!"), TEXT("Full speed, whatever she'll give us. Get us out of here.") },
			{ TEXT("We surrender! Please, there are families aboard!"), TEXT("Stop! Take the cargo! Take it!") },
			{ TEXT("Thank you. Oh, thank you. We'll be on our way."), TEXT("All right. All right. My hands are shaking, Captain.") },
			{ TEXT("We're not stopping to find out!"), TEXT("You'll forgive us if we don't wait and see.") },
			{ TEXT("You gave us a fright, there."), TEXT("No harm done, Enterprise. Safe flying.") },
			{ TEXT("Is it over?"), TEXT("They've stopped. They've stopped!") },
			{ TEXT("Morning, Enterprise! Nice to have you about."), TEXT("All well here, Captain. Slow, but well.") },
			{ TEXT("We gave up! Why are you still shooting?"), TEXT("Please! Please stop!") },
			{ TEXT("We are sorry. They said that they would let us go if we did it."), TEXT("God forgive us. Now!") },
			{ TEXT("Do not shoot! We only did as we were told!"), TEXT("We were hiding, that is all. There are people out here worth hiding from.") },
			{ TEXT("Enterprise, is that you scanning us? Our papers are in order, Captain, all of them."), TEXT("You gave my operator a turn, there. Look all you like, we're only hauling grain.") },
			{ TEXT("Did you find anything? No? Well, there you are, then."), TEXT("All in order, Captain? Only, we've a schedule.") },
		},
		{	// Stranger
			{ TEXT("You are near. We are not used to near. Go back a little."), TEXT("The space between us is ours. Leave it so.") },
			{ TEXT("Something of yours is looking at us, and it is not your eyes. Take it away."), TEXT("We feel your weapons on us. Is this how you greet?") },
			{ TEXT("You have hurt us. Was it meant?"), TEXT("Why?") },
			{ TEXT("We know this custom also."), TEXT("Then we shall answer in your own language.") },
			{ TEXT("We are hurt. We are hurt. Let somebody come."), TEXT("Tell the others. Do not come to this place.") },
			{ TEXT("We will not stay to learn more of you."), TEXT("We go. We shall tell of you at home.") },
			{ TEXT("We stop. We stop. What do you do with those who stop?"), TEXT("It is enough. We put ourselves in your hands. Have you hands?") },
			{ TEXT("Then it was an error. We make them also."), TEXT("Good. We should rather have met than fought.") },
			{ TEXT("We do not understand you well enough to believe you."), TEXT("The words are kind. The ship is not.") },
			{ TEXT("Thank you. It is easier to think, now."), TEXT("That is well.") },
			{ TEXT("You are quiet now. We did not wish it."), TEXT("It is finished. We leave you your lights.") },
			{ TEXT("We greet you. We do not know yet what else to say."), TEXT("You are many, and warm, and loud. We are pleased.") },
			{ TEXT("We had stopped. We had stopped!"), TEXT("So that is what you do with them.") },
			{ TEXT("We waited until you looked away. That is how it is done here."), TEXT("You did not see us. Now you do.") },
			{ TEXT("You have found us. We had not thought that you could."), TEXT("We were being small. It did not help.") },
			{ TEXT("You are looking at our insides. We do not do that to one another. Please stop."), TEXT("Something of yours goes through our walls. It frightens the young ones. Take it back.") },
			{ TEXT("You have seen all of us now, and we have seen none of you. That is not even."), TEXT("We asked. You did not stop. Now we know something of you as well.") },
		},
	};
	return Lines[(int32)Voice][(int32)What][(uint32)Pick % 2];
}

FString HailText(EHail Hail, EMood Mood)
{
	switch (Hail)
	{
	case EHail::Greet: return TEXT("Give her a good day");
	case EHail::Peace: return Mood == EMood::Warning ? TEXT("We mean you no harm") : TEXT("Cease fire, and let us talk");
	case EHail::StandDown: return Mood == EMood::Warning ? TEXT("Stand aside, or we shall make you") : TEXT("Stand down and surrender");
	case EHail::Withdraw: return Mood == EMood::Warning ? TEXT("We are leaving") : TEXT("Hold your fire, and we shall go");
	case EHail::Strike: return TEXT("We surrender");
	default: return FString();
	}
}

}
