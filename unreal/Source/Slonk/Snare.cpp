#include "Snare.h"
#include "ShipSystemsComponent.h"
#include "Standing.h"

using SlonkMind::ETemper;

namespace SlonkSnare
{

float WorthOf(ESign Sign)
{
	switch (Sign)
	{
	case ESign::Flicker: return 0.25f;
	case ESign::Wake: return 0.35f;
	case ESign::Follows: return 0.4f;
	case ESign::Trail: return 0.35f;
	case ESign::Carrier: return 0.35f;
	case ESign::Shelter: return 0.15f;
	case ESign::Repeats: return 0.15f;
	case ESign::Register: return 0.5f;
	case ESign::Reactor: return 0.5f;
	case ESign::Coached: return 0.5f;
	case ESign::Listed: return -0.3f;
	case ESign::Failing: return -0.6f;
	case ESign::Honest: return -0.5f;
	default: return 0.f;
	}
}

EStation StationOf(ESign Sign)
{
	switch (Sign)
	{
	case ESign::Wake: return EStation::Helm;
	case ESign::Follows: case ESign::Shelter: return EStation::Tactical;
	case ESign::Carrier: case ESign::Repeats: case ESign::Register: case ESign::Listed: return EStation::Operations;
	case ESign::Failing: return EStation::Engineering;
	case ESign::Coached: case ESign::Honest: return EStation::Medical;
	default: return EStation::Science;
	}
}

FString SignText(ESign Sign, const FString& At, const FString& World, const FString& Caller, int32 Pick)
{
	static const TCHAR* Lines[(int32)ESign::Count][2] =
	{
		{ TEXT("There's a flicker on the short-range sensors, {at}. There, and then not there. It may be nothing."), TEXT("Something bent the starlight for a moment, {at}. I've lost it again.") },
		{ TEXT("Our wake isn't closing up behind us as it should, Captain. Something is in it, or has been."), TEXT("There's an eddy in our wake that we didn't make. I'd like to know what did.") },
		{ TEXT("That flicker has kept its distance for some minutes now. Things that drift don't do that."), TEXT("Whatever that is, it goes where we go. I don't care for it.") },
		{ TEXT("There's an ion trail going in behind {world}, Captain. I can't find one coming out."), TEXT("Somebody's drive has been at work on the far side of {world}, and not long ago.") },
		{ TEXT("I had a carrier wave there for a moment, very low, from behind {world}. It stopped as soon as I listened to it."), TEXT("Two words in a code I don't know, from the far side of {world}. Then nothing. Somebody told somebody to be quiet.") },
		{ TEXT("If I wanted to wait for somebody, Captain, the far side of {world} is where I'd do it."), TEXT("We can't see behind {world} from here. I thought that I'd mention it.") },
		{ TEXT("That call is the same every time, to the breath. It's a recording. It may be a beacon that somebody set going; it may not."), TEXT("They're not answering, Captain, only repeating. The same words, the same cough.") },
		{ TEXT("Nobody has a flight plan for a {caller} anywhere near here, Captain. Nobody expects her, and nobody has missed her."), TEXT("The {caller} is on the register, but she works out of Rigel. She has no business within forty light-years of here.") },
		{ TEXT("For a ship with no power she has a great deal of it. Her reactor is running as sweetly as ours."), TEXT("I read no leak, no fire and full bottles, Captain. There's nothing the matter with that ship.") },
		{ TEXT("That wasn't an answer, Captain. That was somebody being told what to say."), TEXT("They're not frightened. They're waiting to see whether we believe it.") },
		{ TEXT("The {caller} is on the register, Captain. She's overdue, too, by three days."), TEXT("I've found the {caller}'s flight plan. She's about where she ought to be, and very late.") },
		{ TEXT("Her reactor's going, all right. Nobody could fake that, or would care to sit beside it."), TEXT("I can see the leak from here. If it's a trick, they're killing themselves to play it.") },
		{ TEXT("That's a frightened crew, Captain, and that's all that it is."), TEXT("I believe them. You can't teach a voice to do that.") },
	};
	if (Sign >= ESign::Count) { return FString(); }
	return FString(Lines[(int32)Sign][(uint32)Pick % 2]).Replace(TEXT("{at}"), *At).Replace(TEXT("{world}"), *World).Replace(TEXT("{caller}"), *Caller);
}

bool IsBehind(const FVector& From, const FVector& To, const FVector& Centre, double Radius)
{
	const FVector Way = To - From; const double Long = Way.SizeSquared();
	const double U = Long > 0.0 ? FMath::Clamp(FVector::DotProduct(Centre - From, Way) / Long, 0.0, 1.0) : 0.0;
	return FVector::DistSquared(From + Way * U, Centre) < Radius * Radius;
}

FVector Round(double At, const FVector& Rel, const FVector& Side, double Low, double Off)
{
	const double Far = FMath::Max(Rel.Size(), 1.0); const FVector D = Rel / Far, S = FVector::VectorPlaneProject(Side, D).GetSafeNormal(UE_SMALL_NUMBER, FVector::CrossProduct(D, FMath::Abs(D.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal());
	const double E = FMath::Clamp(At, 0.0, 1.0), A = UE_DOUBLE_PI * (1.0 - E);
	const double R = FMath::Max(FMath::Lerp(Low, Far, FMath::Square(E)), Low);
	return (D * FMath::Cos(A) + S * FMath::Sin(A)) * R + S * Off * E;
}

FOdds OddsAt(const FVector& Ly)
{
	using P = SlonkPowers::EPower;
	const P Holds = SlonkPowers::Holder(Ly);
	if (Holds == P::Romulan) { return { 0.22f, 0.04f, 0.08f, 0.3f }; }
	if (Holds == P::Klingon) { return { 0.f, 0.14f, 0.08f, 0.3f }; }
	// (About home nobody lies in wait for a starship, and hardly a call is false.)
	if (Ly.Size() < 9.0) { return { 0.f, 0.f, 0.12f, 0.1f }; }
	return { 0.08f, 0.14f, 0.16f, 0.45f };
}

EKind Draw(const FOdds& Odds, float SinceLast, float Roll)
{
	if (Roll < Odds.Call) { return EKind::Call; }
	Roll -= Odds.Call; if (SinceLast < ApartSeconds) { return EKind::None; }
	return Roll < Odds.Shadow ? EKind::Shadow : Roll < Odds.Shadow + Odds.Lurk ? EKind::Lurk : EKind::None;
}

// ---------------------------------------------------------------------------------------------------------------------

void FSnare::Begin(EKind InKind, ETemper InTemper, bool bInMeans, int32 Seed)
{
	*this = FSnare();
	Kind = InKind; Temper = InTemper; bMeans = bInMeans; Rng.Initialize(Seed);
	const bool bTurn = Rng.FRand() < 0.5f; Nerve = Rng.FRandRange(0.7f, 1.2f);
	switch (Kind)
	{
	case EKind::Shadow:
		Left = { bTurn ? ESign::Flicker : ESign::Wake, bTurn ? ESign::Wake : ESign::Flicker, ESign::Follows };
		StrikeIn = Rng.FRandRange(100.f, 210.f); NextSign = Rng.FRandRange(30.f, 70.f); break;
	case EKind::Lurk:
		Left = { bTurn ? ESign::Trail : ESign::Carrier, bTurn ? ESign::Carrier : ESign::Trail, ESign::Shelter };
		StrikeIn = Rng.FRandRange(110.f, 220.f); NextSign = Rng.FRandRange(20.f, 60.f); break;
	case EKind::Call:
		// (A call that is meant may be a beacon's too: the one sign that says nothing by itself.)
		if (bMeans) { Left = { bTurn ? ESign::Repeats : ESign::Register, bTurn ? ESign::Register : ESign::Repeats, ESign::Reactor }; }
		else { if (Rng.FRand() < 0.4f) { Left.Add(ESign::Repeats); } Left.Add(ESign::Listed); Left.Add(ESign::Failing); }
		NextSign = Rng.FRandRange(18.f, 40.f); Settle = Rng.FRandRange(4.f, 10.f); break;
	default: break;
	}
}

void FSnare::Finish(EEnd How) { Stage = EStage::Over; End = How; }

void FSnare::Tell(ESign Sign)
{
	Left.Remove(Sign);
	if (Told.Contains(Sign)) { return; }
	Told.Add(Sign); Signs.Add(Sign);
}

bool FSnare::TellNext(const FNow& Now)
{
	for (const ESign S : Left)
	{
		if ((S == ESign::Reactor || S == ESign::Failing) && Now.RangeCm > ReadCm * FMath::Max(Now.Sensors, 0.05f)) { continue; }
		Tell(S); return true;
	}
	return false;
}

float FSnare::Suspicion() const
{
	float Sum = 0.f; for (const ESign S : Told) { Sum += WorthOf(S); }
	return FMath::Clamp(Sum, 0.f, 1.f);
}

bool FSnare::Would(const FNow& Now) const
{
	switch (Temper)
	{
	// (To some it is the fight that matters, and to some the surprise; and to some what there is to be had for it.)
	case ETemper::Proud: return Now.Might < 3.5f;
	case ETemper::Sly: return !Now.bShields && Now.Might < 2.5f;
	case ETemper::Greedy: return Now.Might < (Now.bShields ? Nerve : 1.8f);
	default: return !Now.bShields && Now.Might < 0.8f;
	}
}

void FSnare::Look(float Dt, const FNow& Now)
{
	if (!IsOn()) { return; }
	if (Now.bLeft) { Finish(EEnd::LeftBehind); return; }
	// (What she thinks of what we said she thinks whatever we are at: or that would tell one that means it from one that does not.)
	Deaf = FMath::Max(0.f, Deaf - Dt);
	if (Now.bHeld) { return; }
	Age += Dt;
	if (Suspicion() >= Telling) { First += Dt; }

	const bool bCall = Kind == EKind::Call, bNear = bCall && Now.RangeCm < ReadCm;
	const float Rate = FMath::Lerp(0.6f, 1.5f, FMath::Clamp(Now.Wits, 0.f, 1.f)) * FMath::Clamp(Now.Sensors, 0.2f, 1.f) * ((Kind == EKind::Shadow && Now.bTurning) || bNear ? 3.f : 1.f);
	NextSign -= Dt * Rate;
	if (NextSign <= 0.f && Left.Num() > 0) { NextSign = TellNext(Now) ? Rng.FRandRange(25.f, 60.f) : 2.f; }

	if (bCall)
	{
		CloseFor = Now.RangeCm < CloseCm ? CloseFor + Dt : 0.f;
		if (!bMeans)
		{
			// (Our people are at it for as long as we stay by her, and what they have done is not undone.)
			if (Now.RangeCm < AsideCm) { AsideFor += Dt; if (AsideFor >= AsideSeconds) { Finish(EEnd::Helped); return; } }
			if (Age > CallSeconds && CloseFor <= 0.f) { Finish(EEnd::Late); }
			return;
		}
		if (Age > CallSeconds && CloseFor <= 0.f) { Finish(EEnd::GaveUp); return; }
		if (CloseFor < Settle) { return; }
	}
	else
	{
		StrikeIn -= Dt; if (StrikeIn > 0.f) { return; }
		if (!bMeans) { Finish(EEnd::GaveUp); return; }
	}
	// Now would be the time. But she has given herself away by then, or does so now.
	if (Suspicion() < Telling) { TellNext(Now); return; }
	if (First < GraceSeconds) { return; }
	if (Would(Now)) { Stage = EStage::Struck; return; }
	Waited += Dt; if (Waited > (bCall ? 20.f : 120.f)) { Finish(EEnd::ThoughtBetter); }
}

void FSnare::Show() { if (IsOn()) { Stage = EStage::Found; } }

void FSnare::ReadEngines() { if (IsOn() && Kind == EKind::Call) { Tell(bMeans ? ESign::Reactor : ESign::Failing); } }

float FSnare::CallOdds(float Skill) const { return FMath::Clamp(0.2f + 0.55f * Suspicion() + 0.25f * Skill, 0.f, 0.95f); }

bool FSnare::CallOut(float Roll, float Skill)
{
	if (!IsOn() || Kind == EKind::Call || Deaf > 0.f) { return false; }
	if (Roll < CallOdds(Skill)) { Stage = EStage::Found; return true; }
	// (She has heard it, and does not wait as long as she would have.)
	Deaf = 20.f; StrikeIn = FMath::Min(StrikeIn, 45.f);
	return false;
}

EProof FSnare::Prove(float Roll, float Skill)
{
	if (!IsOn() || Kind != EKind::Call || Deaf > 0.f) { return EProof::Unclear; }
	Deaf = 15.f;
	if (Roll >= 0.4f + 0.4f * Skill + 0.15f * Asked++) { return EProof::Unclear; }
	Tell(bMeans ? ESign::Coached : ESign::Honest);
	return bMeans ? EProof::Hollow : EProof::Honest;
}

bool FSnare::Accuse(float Roll, float Skill)
{
	if (!IsOn() || Kind != EKind::Call || Deaf > 0.f || !CanAccuse()) { return false; }
	Accused = Told.Num(); Deaf = 15.f;
	if (!bMeans || Roll >= CallOdds(Skill)) { return false; }
	Stage = EStage::Found; return true;
}

}
