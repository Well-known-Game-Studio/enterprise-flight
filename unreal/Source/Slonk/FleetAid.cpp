#include "FleetAid.h"
#include "Fleet.h"

namespace SlonkAid
{

FAidReply Ask(const FAsked& Of)
{
	FAidReply R;
	if (!Of.bHere) { return R; }
	// (Whoever cannot help herself is no help to us; and nobody is asked to leave her own people in trouble.)
	if (Of.Trouble != EFleetTrouble::None) { R.Answer = EAnswer::Busy; return R; }
	// (Nor one that would have to break off as soon as she was hit.)
	if (Of.Condition < (Of.bNeed ? 0.45f : 0.5f) || !Of.bArmed) { R.Answer = EAnswer::Hurt; return R; }
	if (Of.bWrong) { R.Answer = EAnswer::Wrong; return R; }
	const bool bAtWork = Of.Task == EFleetTask::OnStation || Of.Task == EFleetTask::UnderWay;
	// Lives that hang on her being where she is.
	const bool bLives = bAtWork && (Of.Work == EMissionKind::Medical || Of.Work == EMissionKind::Rescue);
	if (!Of.bNeed)
	{
		// For company alone she does not leave what she has been sent to do, nor come to somebody she has no time for.
		if (Of.Relation < -0.15f) { R.Answer = EAnswer::Unwilling; return R; }
		if (bAtWork) { R.Answer = EAnswer::Busy; return R; }
	}
	else if (bLives && Of.Relation < 0.4f) { R.Answer = EAnswer::Busy; return R; }
	// A Starfleet ship under fire is come to, whatever is thought of her captain. It may not be hurried.
	R.Answer = EAnswer::Coming;
	R.ReadySeconds = Of.Task == EFleetTask::OnStation ? 18.f : Of.Task == EFleetTask::Idle ? 10.f : 5.f;
	if (bLives) { R.ReadySeconds += 12.f; }
	R.ReadySeconds *= Of.Relation < -0.15f ? 1.6f : Of.Relation > 0.4f ? 0.7f : 1.f;
	return R;
}

double Rank(const FAidReply& Reply, double TripSeconds, float Condition)
{
	return Reply.Answer == EAnswer::Coming ? (Reply.ReadySeconds + TripSeconds) * (1.0 + FMath::Max(0.f, 0.8f - Condition)) : TNumericLimits<double>::Max();
}

template <int32 N> static FString One(const TCHAR* const (&Of)[N], int32 Pick) { return Of[((Pick % N) + N) % N]; }

FString Say(EAnswer Answer, bool bNeed, int32 Pick)
{
	switch (Answer)
	{
	case EAnswer::Coming:
	{
		static const TCHAR* const Need[] = { TEXT("We hear you, Enterprise. Hold on, we're coming."), TEXT("On our way. Keep your shields to them."), TEXT("Understood. Everybody to stations. We'll be with you directly.") };
		static const TCHAR* const Company[] = { TEXT("Glad to, Enterprise. We'll come alongside."), TEXT("We've nothing on that won't keep. On our way."), TEXT("It would make a change, Enterprise. Coming to you.") };
		return bNeed ? One(Need, Pick) : One(Company, Pick);
	}
	case EAnswer::Busy:
	{
		static const TCHAR* const L[] = { TEXT("We can't leave this, Enterprise. There are people here who need us. I'm sorry."), TEXT("Not now, Enterprise. We have our hands full.") };
		return bNeed ? One(L, Pick) : FString(TEXT("We've work to finish here, Enterprise. Ask us again when it's done."));
	}
	case EAnswer::Hurt: return TEXT("We'd be no use to you as we are, Enterprise. We're holding this ship together by hand.");
	case EAnswer::Unwilling: return TEXT("I think we'll keep to our own business, Enterprise.");
	case EAnswer::Wrong: return TEXT("That's one of our own you're fighting, Enterprise. Break it off, and then call us.");
	default: return FString();
	}
}

EWill WillFire(const FMark& At, float Relation)
{
	if (At.bBeaten) { return EWill::Beaten; }
	if (At.bFriend) { return EWill::Friend; }
	if (At.bSettled) { return EWill::Settled; }
	if (At.bHostile) { return At.bWeBegan && Relation < 0.4f ? EWill::Ours : EWill::Will; }
	return EWill::Harmless;
}

FString SayWill(EWill Will, int32 Pick)
{
	switch (Will)
	{
	case EWill::Will: { static const TCHAR* const L[] = { TEXT("We have her. Going in."), TEXT("Understood. She's ours."), TEXT("With pleasure, Enterprise.") }; return One(L, Pick); }
	case EWill::Friend: return TEXT("That's a friend you're pointing at, Enterprise. No.");
	case EWill::Beaten: return TEXT("She's finished, Enterprise. We don't fire on a ship that can't fire back.");
	case EWill::Settled: return TEXT("That's over and done with, Enterprise. We'll leave her be.");
	case EWill::Harmless: return TEXT("She's done nothing to anybody, Enterprise. We'll not fire first.");
	case EWill::Ours: return TEXT("You fired first, Enterprise. We'll keep her off you, but we won't hunt her down for you.");
	default: return FString();
	}
}

FString OrderText(EOrder Order)
{
	static const TCHAR* const L[] = { TEXT("Stay with us"), TEXT("Attack my target"), TEXT("Hold where you are"), TEXT("Cover us"), TEXT("Go back to your work, and thank you") };
	return Order < EOrder::Count ? L[(int32)Order] : TEXT("");
}

FString OrderMeans(EOrder Order)
{
	static const TCHAR* const L[] = { TEXT("She keeps by us, and goes for what we go for"), TEXT("She goes for the ship our weapons are locked on, and keeps at it"), TEXT("She stays there, and looks after herself"),
		TEXT("She keeps by us, and takes on whoever else is at us"), TEXT("She leaves us") };
	return Order < EOrder::Count ? L[(int32)Order] : TEXT("");
}

FString Doing(EOrder Order)
{
	static const TCHAR* const L[] = { TEXT("with us"), TEXT("on our target"), TEXT("holding"), TEXT("covering us"), TEXT("on her way back") };
	return Order < EOrder::Count ? L[(int32)Order] : TEXT("");
}

}
