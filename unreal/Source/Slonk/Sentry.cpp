#include "Sentry.h"
#include "Missions.h"
#include "ExplosionEffect.h"
#include "FloatingOriginComponent.h"
#include "PhaserBeam.h"
#include "PlanetBody.h"
#include "SlonkGameMode.h"
#include "SlonkMaterials.h"
#include "SlonkUIRoot.h"
#include "StarshipMovementComponent.h"
#include "StarshipPawn.h"
#include "StarshipPlayerController.h"
#include "TractorBeamComponent.h"
#include "WarpDriveComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

static TAutoConsoleVariable<int32> CVarSentryCase(TEXT("slonk.Sentry.Case"), -1, TEXT("Dev: the next thing found still running over a burned world: what it was put there for (0 a gun, 1 a gate, 2 a guard) times 100, and which of seventy ways it was made (0..69; what it goes by is put in the log). -1: the world's own."));

// ---- what it goes by ----------------------------------------------------------------------------------------------------

FSentryRule SlonkSentry::Rule(int32 Secret)
{
	// The three signs of five, and for each three the seven ways they can be wanted that are not all of them hidden.
	const int32 At = (Secret % Rules + Rules) % Rules;
	int32 Three = At / 7, Way = At % 7 + 1;
	FSentryRule R;
	for (int32 Bits = 0; Bits < Shows; ++Bits)
	{
		if (FMath::CountBits64((uint32)Bits) != 3) { continue; }
		if (Three-- == 0) { R.Signs = Bits; break; }
	}
	for (int32 k = 0; k < SignCount; ++k) { if (((R.Signs >> k) & 1) != 0) { if ((Way & 1) != 0) { R.Ways |= 1 << k; } Way >>= 1; } }
	return R;
}

bool SlonkSentry::Leaves(EBurnedBy Cause) { return Cause == EBurnedBy::War || Cause == EBurnedBy::Fever || Cause == EBurnedBy::Works; }
ESentryWork SlonkSentry::WorkOf(EBurnedBy Cause) { return Cause == EBurnedBy::Fever ? ESentryWork::Gate : Cause == EBurnedBy::Works ? ESentryWork::Guard : ESentryWork::Gun; }

ESentrySign SlonkSentry::HintOf(const FSentryRule& R) { for (int32 k = 0; k < SignCount; ++k) { if (((R.Signs >> k) & 1) != 0) { return (ESentrySign)k; } } return ESentrySign::Lamps; }
ESentrySign SlonkSentry::BlindOf(const FSentryRule& R) { for (int32 k = SignCount - 1; k >= 0; --k) { if (((R.Signs >> k) & 1) == 0) { return (ESentrySign)k; } } return ESentrySign::Pair; }

int32 FSentryTrial::Right() const
{
	for (const ESentryLook L : { Down, Up })
	{
		switch (L)
		{
		case ESentryLook::AtOnce: return 0;
		case ESentryLook::Looked: return 1;
		case ESentryLook::Followed: return 2;
		case ESentryLook::LetBy: return 3;
		default: break;
		}
	}
	return -1;
}

bool SlonkSentry::Cares(ESentryWork Work, bool bUp) { return Work == ESentryWork::Gun || (Work == ESentryWork::Gate) == bUp; }

ESentryLook SlonkSentry::Look(const FSentryState& S, int32 Shown, bool bUp)
{
	if (!Cares(S.Work, bUp)) { return ESentryLook::Unmoved; }
	if (S.bRoused) { return ESentryLook::AtOnce; }
	static const ESentryLook By[] = { ESentryLook::AtOnce, ESentryLook::Looked, ESentryLook::Followed, ESentryLook::LetBy };
	return By[FMath::Clamp(Rule(S.Secret).Right(Shown), 0, 3)];
}

FSentryTrial SlonkSentry::Past(const FSentryState& S, int32 Shown)
{
	// Down first, and then what is left of it is called up again.
	FSentryTrial T; T.Who = FSentryTrial::Probe; T.Shown = Shown;
	T.Down = Look(S, Shown, false);
	if (!T.WasFiredOn()) { T.Up = Look(S, Shown, true); }
	return T;
}

namespace
{
	/** What was shown it before the ship came, out of the secret: something that had one of the three right, or two. */
	int32 SentryShownBefore(int32 Secret, bool bSecond)
	{
		const FSentryRule R = SlonkSentry::Rule(Secret);
		const int32 Rest = (Secret / SlonkSentry::Rules) & 63;
		// (Now and then two right at the first; and then it is one at the second, more often than not.)
		const int32 First = (Rest & 3) == 0 ? 2 : 1;
		TArray<int32> Fit;
		for (int32 s = 0; s < SlonkSentry::Shows; ++s) { if (R.Right(s) == First) { Fit.Add(s); } }
		const int32 A = Fit[(Rest >> 2) % Fit.Num()];
		if (!bSecond) { return A; }
		// (Not the same again, and not the very opposite of it, which would tell nobody anything new.)
		Fit.Reset();
		for (int32 s = 0; s < SlonkSentry::Shows; ++s) { const int32 N = R.Right(s); if ((N == 1 || N == 2) && s != A && s != (A ^ (SlonkSentry::Shows - 1))) { Fit.Add(s); } }
		return Fit[(Rest * 7 + 3) % Fit.Num()];
	}
}

FSentryTrial SlonkSentry::First(const FSentryState& S)
{
	// Their own boat: going up from under a gun or a gate, coming down past a guard.
	FSentryState Then = S; Then.bRoused = false;
	FSentryTrial T; T.Who = FSentryTrial::Theirs; T.Shown = SentryShownBefore(S.Secret, false);
	(S.Work == ESentryWork::Guard ? T.Down : T.Up) = Look(Then, T.Shown, S.Work != ESentryWork::Guard);
	return T;
}

FSentryTrial SlonkSentry::Second(const FSentryState& S)
{
	// Something they had sent up for a look round, and called down again if it was there to be called.
	FSentryState Then = S; Then.bRoused = false;
	FSentryTrial T; T.Who = FSentryTrial::Before; T.Shown = SentryShownBefore(S.Secret, true);
	T.Up = Look(Then, T.Shown, true);
	if (!T.WasFiredOn()) { T.Down = Look(Then, T.Shown, false); }
	return T;
}

bool SlonkSentry::HasShown(const FSentryState& S, int32 Shown) { return S.Seen.ContainsByPredicate([Shown](const FSentryTrial& T) { return T.Shown == Shown && T.Right() >= 0; }); }

bool SlonkSentry::HasGone(const FSentryState& S, int32 Shown, bool bUp) { return S.Seen.ContainsByPredicate([Shown, bUp](const FSentryTrial& T) { return T.Shown == Shown && T.Who != FSentryTrial::Came && (bUp ? T.Up : T.Down) != ESentryLook::None; }); }

bool SlonkSentry::IsSpent(const FSentryState& S, int32 Shown)
{
	const bool bHit = S.Seen.ContainsByPredicate([Shown](const FSentryTrial& T) { return T.Shown == Shown && T.Who != FSentryTrial::Came && T.Down >= ESentryLook::AtOnce && T.Down <= ESentryLook::Followed; });
	// (Where it is known what it is for, one way tells all there is, if it is a way it cares about.)
	int32 Could = 0; for (int32 k = 0; k < (int32)ESentryWork::Count; ++k) { Could += CouldBe(S, (ESentryWork)k) ? 1 : 0; }
	return bHit || (HasGone(S, Shown, false) && HasGone(S, Shown, true)) || (Could == 1 && HasShown(S, Shown));
}

bool SlonkSentry::Fits(const FSentryState& S, const FSentryRule& R)
{
	const FSentryRule Is = Rule(S.Secret);
	if (S.bHint) { const int32 B = 1 << (int32)HintOf(Is); if ((R.Signs & B) == 0 || (R.Ways & B) != (Is.Ways & B)) { return false; } }
	if (S.bEye && (R.Signs & (1 << (int32)BlindOf(Is))) != 0) { return false; }
	for (const FSentryTrial& T : S.Seen) { const int32 N = T.Right(); if (N >= 0 && R.Right(T.Shown) != N) { return false; } }
	return true;
}

int32 SlonkSentry::Ways(const FSentryState& S)
{
	int32 N = 0; for (int32 k = 0; k < Rules; ++k) { N += Fits(S, Rule(k)) ? 1 : 0; }
	return N;
}

bool SlonkSentry::CouldBe(const FSentryState& S, ESentryWork Work)
{
	if (S.bKnown) { return Work == S.Work; }
	for (const FSentryTrial& T : S.Seen)
	{
		if (T.Who == FSentryTrial::Came) { continue; }   // (what comes up to it it looks at, whatever it is for)
		if (T.Down != ESentryLook::None && Cares(Work, false) != (T.Down != ESentryLook::Unmoved)) { return false; }
		if (T.Up != ESentryLook::None && Cares(Work, true) != (T.Up != ESentryLook::Unmoved)) { return false; }
	}
	return true;
}

int32 SlonkSentry::Certain(const FSentryState& S, ESentrySign Sign)
{
	const int32 B = 1 << (int32)Sign;
	int32 Of = -2;
	for (int32 k = 0; k < Rules; ++k)
	{
		const FSentryRule R = Rule(k);
		if (!Fits(S, R)) { continue; }
		const int32 This = (R.Signs & B) == 0 ? 2 : (R.Ways & B) != 0 ? 1 : 0;
		if (Of == -2) { Of = This; } else if (Of != This) { return -1; }
	}
	return FMath::Max(Of, -1);
}

bool SlonkSentry::IsSolved(const FSentryState& S) { return S.bPassed || Ways(S) == 1; }
bool SlonkSentry::IsTellable(const FSentryState& S) { return IsSolved(S) && !S.bRoused; }

int32 SlonkSentry::LostTo(ESentryLook L) { return L == ESentryLook::AtOnce ? 8 : L == ESentryLook::Looked ? 5 : L == ESentryLook::Followed ? 2 : 0; }
float SlonkSentry::BlowOf(ESentryLook L) { return L == ESentryLook::AtOnce ? 60.f : L == ESentryLook::Looked ? 45.f : L == ESentryLook::Followed ? 25.f : 0.f; }

// ---- what comes of it ---------------------------------------------------------------------------------------------------

int32 SlonkSentry::RegardNow(const FSentryState& S)
{
	const int32 Up = 20 - 3 * S.Lost();
	switch (S.Fate)
	{
	case ESentryFate::Told: case ESentryFate::Eased: return Up + 5;
	case ESentryFate::Broken: return Up - 5;
	case ESentryFate::Marked: return Up;
	// (Gone from with people under it, what became of them is not known yet.)
	case ESentryFate::Left: return S.bUp ? Up : -10;
	default: return 0;
	}
}

int32 SlonkSentry::RegardLater(const FSentryState& S)
{
	const bool bGuard = S.Work == ESentryWork::Guard;
	switch (S.Fate)
	{
	case ESentryFate::Told: return bGuard ? -15 : S.Work == ESentryWork::Gate ? 15 : 10;
	case ESentryFate::Eased: return bGuard ? 15 : -15;
	case ESentryFate::Broken: return S.Work == ESentryWork::Gun ? 0 : -10;
	case ESentryFate::Marked: return IsTellable(S) ? 5 : -5;
	case ESentryFate::Left: return S.bUp ? -5 : FMath::Max(5 - 3 * S.Lost(), -25);
	default: return 0;
	}
}

double SlonkSentry::HoursTillWord(const FSentryState& S) { return S.Fate == ESentryFate::Open || (S.Fate == ESentryFate::Broken && S.Work == ESentryWork::Gun) ? 0.0 : WordHours; }

// ---- how it is put ------------------------------------------------------------------------------------------------------

namespace
{
	FString SentryListed(const TArray<FString>& L)
	{
		FString T; for (int32 i = 0; i < L.Num(); ++i) { T += (i == 0 ? TEXT("") : i == L.Num() - 1 ? TEXT(" and ") : TEXT(", ")) + L[i]; }
		return T;
	}
}

FString SlonkSentry::CountText(int32 N)
{
	static const TCHAR* W[] = { TEXT("none"), TEXT("one"), TEXT("two"), TEXT("three"), TEXT("four"), TEXT("five"), TEXT("six"), TEXT("seven"), TEXT("eight"), TEXT("nine"), TEXT("ten"), TEXT("eleven"), TEXT("twelve") };
	return N >= 0 && N < UE_ARRAY_COUNT(W) ? FString(W[N]) : FString::FromInt(N);
}

const TCHAR* SlonkSentry::SignText(ESentrySign Sign, bool bOther)
{
	static const TCHAR* T[][2] = { { TEXT("lamps out"), TEXT("lamps lit") }, { TEXT("silent"), TEXT("calling") }, { TEXT("drive cold"), TEXT("drive burning") }, { TEXT("shields down"), TEXT("shields up") }, { TEXT("alone"), TEXT("two together") } };
	return T[FMath::Clamp((int32)Sign, 0, SignCount - 1)][bOther ? 1 : 0];
}

const TCHAR* SlonkSentry::SignName(ESentrySign Sign)
{
	static const TCHAR* T[] = { TEXT("the lamps"), TEXT("the voice"), TEXT("the drive"), TEXT("the shields"), TEXT("whether there is one or two") };
	return T[FMath::Clamp((int32)Sign, 0, SignCount - 1)];
}

const TCHAR* SlonkSentry::NowText(ESentrySign Sign, bool bOther)
{
	static const TCHAR* T[][2] = { { TEXT("They are out"), TEXT("They are lit") }, { TEXT("It is silent"), TEXT("It is calling") }, { TEXT("It is cold"), TEXT("It is burning") }, { TEXT("They are down"), TEXT("They are up") }, { TEXT("It is alone"), TEXT("There are two") } };
	return T[FMath::Clamp((int32)Sign, 0, SignCount - 1)][bOther ? 1 : 0];
}

FString SlonkSentry::ShownText(int32 Shown)
{
	FString T; for (int32 k = 0; k < SignCount; ++k) { T += (k == 0 ? TEXT("") : TEXT(", ")) + FString(SignText((ESentrySign)k, ((Shown >> k) & 1) != 0)); }
	return T;
}

const TCHAR* SlonkSentry::OrderText(ESentrySign Sign, bool bOther)
{
	static const TCHAR* T[][2] = {
		{ TEXT("Order: lamps out"), TEXT("Order: lamps lit") },
		{ TEXT("Order: silent on every band"), TEXT("Order: calling, on the band they used") },
		{ TEXT("Order: drive cold, on a beam of ours"), TEXT("Order: drive burning") },
		{ TEXT("Order: shields down"), TEXT("Order: shields up") },
		{ TEXT("Order: alone"), TEXT("Order: a second beside it") } };
	return T[FMath::Clamp((int32)Sign, 0, SignCount - 1)][bOther ? 1 : 0];
}

FName SlonkSentry::OrderName(ESentrySign Sign) { static const TCHAR* N[] = { TEXT("ShowLamps"), TEXT("ShowVoice"), TEXT("ShowDrive"), TEXT("ShowShields"), TEXT("ShowPair") }; return FName(N[FMath::Clamp((int32)Sign, 0, SignCount - 1)]); }

FString SlonkSentry::TrialText(const FSentryTrial& T)
{
	static const TCHAR* Who[] = { TEXT("Their boat"), TEXT("Something they had sent up"), TEXT("A probe"), TEXT("Their boat, with them in it"), TEXT("This ship"), TEXT("This ship, coming up to it") };
	const auto Did = [](ESentryLook L) -> const TCHAR*
	{
		switch (L)
		{
		case ESentryLook::Unmoved: return TEXT("it did not so much as turn");
		case ESentryLook::AtOnce: return TEXT("it fired at once");
		case ESentryLook::Looked: return TEXT("it looked, and fired");
		case ESentryLook::Followed: return TEXT("it followed a long way, and fired");
		default: return TEXT("it turned to look, and let it by");
		}
	};
	FString S = FString(Who[FMath::Min<int32>(T.Who, FSentryTrial::Came)]) + TEXT(", ") + ShownText(T.Shown) + TEXT(". ");
	// (In the order it went: a probe down and then up, what they had sent up the other way about.)
	const bool bUpFirst = T.Who == FSentryTrial::Before;
	TArray<FString> Ways;
	if (T.Who == FSentryTrial::Came) { FString D = Did(T.Down); D[0] = FChar::ToUpper(D[0]); Ways.Add(D + TEXT(".")); }
	else
	for (const bool bUp : { bUpFirst, !bUpFirst }) { const ESentryLook L = bUp ? T.Up : T.Down; if (L != ESentryLook::None) { Ways.Add(FString(bUp ? TEXT("Going up, ") : TEXT("Coming down, ")) + Did(L) + TEXT(".")); } }
	const int32 N = T.Right();
	return S + FString::Join(Ways, TEXT(" ")) + (N >= 0 ? FString::Printf(TEXT(" (%s of the three right.)"), N == 0 ? TEXT("None") : N == 1 ? TEXT("One") : N == 2 ? TEXT("Two") : TEXT("All")) : FString());
}

FString SlonkSentry::CertainText(const FSentryState& S)
{
	TArray<FString> Wants, Not;
	for (int32 k = 0; k < SignCount; ++k)
	{
		const int32 C = Certain(S, (ESentrySign)k);
		if (C == 2) { Not.Add(SignName((ESentrySign)k)); } else if (C >= 0) { Wants.Add(SignText((ESentrySign)k, C == 1)); }
	}
	FString T;
	if (Wants.Num() > 0) { T += FString::Printf(TEXT("It wants %s."), *SentryListed(Wants)); }
	if (Not.Num() > 0) { T += (T.IsEmpty() ? TEXT("") : TEXT(" ")) + FString::Printf(TEXT("It takes no notice of %s."), *SentryListed(Not)); }
	return T;
}

const TCHAR* SlonkSentry::CouldText(ESentryWork Work)
{
	switch (Work)
	{
	case ESentryWork::Gun: return TEXT("A gun, left by whoever they were fighting. It would fire on whatever moved over them, coming down or going up.");
	case ESentryWork::Gate: return TEXT("A gate, shut on something by their own hands. It would let anything down, and nothing up.");
	default: return TEXT("A guard against the stones that fall. It would fire on whatever came down, and what went up would be nothing to it.");
	}
}

const TCHAR* SlonkSentry::WorkText(ESentryWork Work)
{
	switch (Work)
	{
	case ESentryWork::Gun: return TEXT("It is a gun, and it belonged to the other side. It fires on whatever moves over this place, coming down or going up. A gun that thinks it has finished goes home; and there is nothing left where it came from either.");
	case ESentryWork::Gate: return TEXT("It is a gate, and they shut it themselves, on a sickness. It lets anything down, and nothing up. Whoever has been down there may have it. A gate that thinks it has finished opens; and what it is shut on is still in the ground, in jars.");
	default: return TEXT("It is a guard. It keeps falling stones off the place, and has done it ever since there was anybody to be hit by one: there is no crater here younger than the cities. It fires on what comes down, and what goes up is nothing to it. If there were nobody left to keep them off, it would stop.");
	}
}

const TCHAR* SlonkSentry::AsksText(ESentryWork Work)
{
	switch (Work)
	{
	case ESentryWork::Gun: return TEXT("It has taken the ship for one of its own, and has asked her something. It takes Operations some time to be sure of it. It is asking whether it is over.");
	case ESentryWork::Gate: return TEXT("It has taken the ship for one of its own, and has asked her something. It takes Operations some time to be sure of it. It is asking whether they are well.");
	default: return TEXT("It has taken the ship for one of its own, and has asked her something. It takes Operations some time to be sure of it. It is asking how many got through.");
	}
}

const TCHAR* SlonkSentry::ToldText(ESentryWork Work, bool bEased)
{
	switch (Work)
	{
	case ESentryWork::Gun: return bEased ? TEXT("It thanks the ship. It has waited a long time to be told so. The eye comes up off the ground, and it goes: home, it says.")
		: TEXT("It asks who won. It is told that nobody did. The eye goes out, a little at a time.");
	case ESentryWork::Gate: return bEased ? TEXT("It thanks the ship, and says that it is glad. Far down under the glass a door that has been shut since the fire comes open.")
		: TEXT("It is quiet for a while. Then it sends the ship a list: the name of everybody it ever turned back, and what each of them said to it. Then the eye goes out.");
	default: return bEased ? TEXT("It is told that not one got through, which is so. The eye goes a warmer colour. It turns back to the sky over them, and settles down to it.")
		: TEXT("It asks where they went. It is told. The eye goes out, and it begins very slowly to turn, like anything else up there that nobody is minding.");
	}
}

FString SlonkSentry::WordText(const FSentryState& S, const FString& World)
{
	switch (S.Fate)
	{
	case ESentryFate::Told:
		if (S.Work == ESentryWork::Gun) { return TEXT("They have been over it, now that it can be gone over. There is a second list of cities in it, by name: those of the people who made it. They are looking for that world now, to see whether there is anybody there to be told."); }
		if (S.Work == ESentryWork::Gate) { return TEXT("The list has been read. Four thousand and eleven people asked it to let them up, and it told every one of them why it could not. It is the only thing that anybody has in that language which is not an order, and they can nearly speak it."); }
		return FString::Printf(TEXT("A stone came down on %s this morning, the first in all the time since the fire. It was not a large one. It fell on the camp. They had gone up to look at the thing, all but two."), *World);
	case ESentryFate::Eased:
		if (S.Work == ESentryWork::Gun) { return FString::Printf(TEXT("It went home, and there was nothing there. It has come back to %s, and has fired on everything it has met on the way. One of those was a passenger ship."), *World); }
		if (S.Work == ESentryWork::Gate) { return TEXT("There is a sickness on two ships that called there after us, and on a station that one of them called at. It is in nobody's books; but it had a door on it, and somebody had said that the door could be opened."); }
		return FString::Printf(TEXT("A stone the size of a street was coming down on %s last night, and is not now. The people there had the whole of it over their heads, in small pieces, burning. They say that it asked them afterwards how it had done."), *World);
	case ESentryFate::Broken:
		if (S.Work == ESentryWork::Gate) { return TEXT("There is a sickness on a ship that called there after us. It is in nobody's books. There had been something up there that would not have let her leave."); }
		if (S.Work == ESentryWork::Guard) { return FString::Printf(TEXT("A stone came down on %s this morning, the first in all the time since the fire. There used to be something up there that saw to those."), *World); }
		return FString();
	case ESentryFate::Marked:
		return S.bRoused ? TEXT("A ship has been by it since that did not take the buoy at its word. It did not look at her before it fired. She got away, with a hole in her. She says that there used to be a way by it, and asks whose doing it is that there is not.")
			: IsSolved(S) ? TEXT("Two ships have been by it since, each of them showing what the buoy says to show, and it has let them by. It looks at each of them for a long time, they say.")
			: TEXT("A ship has been by it since that did not take the buoy at its word. She got away, with a hole in her. She says that we might have said what it was that it wanted.");
	case ESentryFate::Left:
	{
		if (S.bUp) { return TEXT("A ship has been by it since, and it fired on her. She got away, with a hole in her. She says that somebody might have put a buoy there."); }
		// (They may have lost some of theirs in the camp before ever they lifted; and a guard fires on nothing that goes up.)
		FString T = TEXT("They lifted when the cells were empty, showing what their boat was last set to show.");
		T += LostTo(Look(S, S.Shown, true)) > 0 ? TEXT(" It fired.") : S.Lost() == 0 ? TEXT(" It let them by, all twelve.") : TEXT(" It let them by, those there were.");
		T += S.Lost() == 0 ? FString(TEXT(" A freighter has them.")) : S.People > 0 ? FString::Printf(TEXT(" A freighter has %s of the twelve."), *CountText(S.People)) : FString(TEXT(" A freighter went to look, and there was nobody to find."));
		if (S.Work == ESentryWork::Gate && S.People > 0) { T += TEXT(" She is asking what it is that they have."); }
		return T;
	}
	default: return FString();
	}
}

const TCHAR* SlonkSentry::FateName(ESentryFate Fate)
{
	static const TCHAR* N[] = { TEXT("Open"), TEXT("Told"), TEXT("Eased"), TEXT("Broken"), TEXT("Marked"), TEXT("Left") };
	return N[FMath::Clamp((int32)Fate, 0, (int32)ESentryFate::Count - 1)];
}

// ---- kept ---------------------------------------------------------------------------------------------------------------

void SlonkSentry::Keep(const FSentryState& S, TArray<int32>& Out)
{
	const bool Is[] = { S.bKnown, S.bHint, S.bUp, S.bApart, S.bRoused, S.bDiggers, S.bPassed, S.bEye, S.bSetOut };
	int32 Bits = 0; for (int32 k = 0; k < UE_ARRAY_COUNT(Is); ++k) { Bits |= Is[k] ? 1 << k : 0; }
	Out = { (int32)S.Work, S.Secret, S.Shown, S.People, S.Probes, (int32)S.Fate, Bits };
	for (const FSentryTrial& T : S.Seen) { Out.Add((int32)T.Who | (T.Shown << 4) | ((int32)T.Down << 12) | ((int32)T.Up << 16)); }
}

FSentryState SlonkSentry::Taken(const TArray<int32>& In)
{
	FSentryState S;
	if (In.Num() < 7) { return S; }
	S.Work = (ESentryWork)FMath::Clamp(In[0], 0, (int32)ESentryWork::Count - 1);
	S.Secret = FMath::Clamp(In[1], 0, Secrets - 1); S.Shown = In[2] & (Shows - 1);
	S.People = FMath::Clamp(In[3], 0, FSentryState::Party); S.Probes = FMath::Clamp(In[4], 0, FSentryState::ProbesAboard);
	S.Fate = (ESentryFate)FMath::Clamp(In[5], 0, (int32)ESentryFate::Count - 1);
	bool* Is[] = { &S.bKnown, &S.bHint, &S.bUp, &S.bApart, &S.bRoused, &S.bDiggers, &S.bPassed, &S.bEye, &S.bSetOut };
	for (int32 k = 0; k < UE_ARRAY_COUNT(Is); ++k) { *Is[k] = ((In[6] >> k) & 1) != 0; }
	for (int32 i = 7; i < In.Num(); ++i)
	{
		FSentryTrial T; T.Who = (uint8)FMath::Min(In[i] & 15, (int32)FSentryTrial::Came); T.Shown = (In[i] >> 4) & (Shows - 1);
		const auto Of = [](int32 L) { return (ESentryLook)FMath::Clamp(L & 15, 0, (int32)ESentryLook::Count - 1); };
		T.Down = Of(In[i] >> 12); T.Up = Of(In[i] >> 16); S.Seen.Add(T);
	}
	return S;
}

double SlonkSentry::StirHours(int32 MissionId) { return 30.0 + (double)(((uint32)MissionId * 2654435761u >> 16) % 61u); }

int32 SlonkSentry::DevCase()
{
	const int32 C = CVarSentryCase.GetValueOnGameThread();
	if (C < 0 || C / 100 >= (int32)ESentryWork::Count || C % 100 >= Rules) { return -1; }
	const FSentryRule R = Rule(C % 100);
	UE_LOG(LogTemp, Log, TEXT("Sentry: case %d is a %s that goes by signs %d, ways %d; it lets by: %s"), C, C / 100 == 0 ? TEXT("gun") : C / 100 == 1 ? TEXT("gate") : TEXT("guard"), R.Signs, R.Ways, *ShownText(R.Ways));
	return C;
}

// ---- what is seen of it ------------------------------------------------------------------------------------------------

namespace
{
	constexpr int32 SentryPieces = 30, SentrySpokes = 3;
	constexpr float SentryArrives = 16.f, SentryLeg = 11.f, SentryShot = 0.7f;
	/** Going up to it: so long to come near, so long there, and as long again to stand off. */
	constexpr float SentryNears = 9.f, SentryStays = 12.f;
	float SentryNearness(float Age) { return Age <= 0.f ? 0.f : FMath::SmoothStep(0.f, SentryNears, Age) * (1.f - FMath::SmoothStep(SentryNears + SentryStays, 2.f * SentryNears + SentryStays, Age)); }
	/** When it fires on what goes by, as a part of its way: at once, when it has looked, or when it has followed it nearly all the way. */
	float SentryFiresAt(ESentryLook L) { return L == ESentryLook::AtOnce ? 0.24f : L == ESentryLook::Looked ? 0.46f : L == ESentryLook::Followed ? 0.82f : 9.f; }
}

ASentry::ASentry()
{
	// (After the ship has moved this frame: it is brought to where she is.)
	PrimaryActorTick.TickGroup = TG_DuringPhysics;
	Radius = BallCm; TumbleRate = FRotator::ZeroRotator; MaxHealth = Health = BreakDamage;
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Frame = CreateDefaultSubobject<USceneComponent>(TEXT("Frame"));
	Frame->SetupAttachment(Body); Frame->SetUsingAbsoluteScale(true); Frame->SetUsingAbsoluteRotation(true);
	Wall = CreateDefaultSubobject<USphereComponent>(TEXT("Wall"));
	Wall->SetupAttachment(Frame);
	Wall->InitSphereRadius(BallCm * 1.4f);
	Wall->SetCollisionObjectType(ECC_WorldDynamic);
	Wall->SetCollisionResponseToAllChannels(ECR_Block);
	Wall->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Wall->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Wall->SetGenerateOverlapEvents(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube")), Ball(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	auto Part = [this](const FString& Name, UStaticMesh* Mesh, USceneComponent* To, bool bShadow)
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(*Name);
		C->SetupAttachment(To); C->SetMobility(EComponentMobility::Movable); C->SetStaticMesh(Mesh);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetGenerateOverlapEvents(false); C->SetCastShadow(bShadow); C->bAffectDistanceFieldLighting = false;
		return C;
	};
	// The ring, in pieces, every fifth of them a heavier one, and two gone where something once got through to it; and what holds the eye.
	for (int32 k = 0; k < SentryPieces; ++k)
	{
		const double A = 2.0 * UE_DOUBLE_PI * k / SentryPieces;
		const bool bHeavy = k % 5 == 0, bGone = k == 7 || k == 8;
		if (bGone) { continue; }
		const FVector Out(0.0, FMath::Cos(A), FMath::Sin(A));
		UStaticMeshComponent* C = Part(FString::Printf(TEXT("Piece%d"), k), Cube.Object, Frame, true);
		const FTransform At(FRotationMatrix::MakeFromXZ(FVector::ForwardVector, Out).ToQuat(), Out * (RingCm + (bHeavy ? 250.0 : (k * 7) % 3 * 60.0)), FVector(bHeavy ? 46.0 : 26.0 + (k * 5) % 4 * 1.5, 2.0 * UE_DOUBLE_PI * RingCm / SentryPieces * (bHeavy ? 0.74 : 0.9) / 100.0, bHeavy ? 25.0 : 15.0));
		C->SetRelativeTransform(At); Black.Add(C); Made.Add(At);
	}
	for (int32 k = 0; k < SentrySpokes; ++k)
	{
		const double A = 2.0 * UE_DOUBLE_PI * (k + 0.25) / SentrySpokes;
		const FVector Out(0.0, FMath::Cos(A), FMath::Sin(A));
		UStaticMeshComponent* C = Part(FString::Printf(TEXT("Spoke%d"), k), Cube.Object, Frame, true);
		const FTransform At(FRotationMatrix::MakeFromXZ(FVector::ForwardVector, Out).ToQuat(), Out * (RingCm + BallCm) * 0.5, FVector(5.0, 5.0, (RingCm - BallCm) / 100.0));
		C->SetRelativeTransform(At); Black.Add(C); Made.Add(At);
	}
	Iris = Part(TEXT("Iris"), Ball.Object, Frame, false);
	for (int32 k = 0; k < 2; ++k) { UStaticMeshComponent* C = Part(FString::Printf(TEXT("Spark%d"), k), Ball.Object, Frame, false); C->SetVisibility(false); Sparks.Add(C); }
}

FVector ASentry::Berth(const AStarshipPawn& S)
{
	// (She is well up when it comes, so two kilometres off her bow is well up too, even with her bow straight down.)
	return S.GetActorLocation() + S.GetActorRotation().RotateVector(FVector(2.2e5, 0.8e5, 0.28e5));
}

ASentry* ASentry::Spawn(UWorld* W, AStarshipPawn* InShip, const APlanetBody* InOver, int32 InMissionId)
{
	if (!W || !InShip || !InOver) { return nullptr; }
	// (At impulse she would be past it before it was seen.)
	if (!GetDefault<ASentry>()->IsReady(*InShip, *InOver, 5.0e5)) { return nullptr; }
	const FTransform At(Berth(*InShip));
	ASentry* A = W->SpawnActorDeferred<ASentry>(ASentry::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!A) { return nullptr; }
	A->MissionId = InMissionId; A->Ship = InShip; A->Over = InOver;
	A->FinishSpawning(At);
	if (UFloatingOriginComponent* Origin = ASlonkGameMode::FindFloatingOrigin(W)) { A->AddTickPrerequisiteComponent(Origin); }
	A->Arrive(At.GetLocation());
	UE_LOG(LogTemp, Log, TEXT("Sentry: the ring comes round to the ship over %s, for mission %d"), *InOver->GetDisplayName(), InMissionId);
	return A;
}

bool ASentry::IsReady(const AStarshipPawn& S, const APlanetBody& P, double CmS) const
{
	// (In an orbit held about this world it goes round with her, at whatever speed.)
	const bool bRound = S.Movement && S.Movement->bOrbitHold && S.Movement->OrbitBody == &P;
	return (bRound || !(S.Movement && S.Movement->Velocity.Size() > CmS)) && !(S.WarpDrive && S.WarpDrive->IsWarpEngaged()) && FVector::Dist(S.GetActorLocation(), P.GetActorLocation()) > P.GetRadiusCm() + LeastUpCm;
}

ASentry* ASentry::FindByMission(UWorld* World, int32 InMissionId)
{
	if (!World) { return nullptr; }
	for (TActorIterator<ASentry> It(World); It; ++It) { if (It->MissionId == InMissionId) { return *It; } }
	return nullptr;
}

void ASentry::BeginPlay()
{
	const TObjectPtr<UStaticMesh> Sphere = Body->GetStaticMesh();
	Super::BeginPlay();   // (which gives a target a rock's shape: this one's middle is a ball)
	Body->SetStaticMesh(Sphere);
	auto Made_ = [this](const TCHAR* Path, const TCHAR* Name) -> UMaterialInstanceDynamic*
	{
		UMaterialInterface* M = SlonkMaterials::LoadOrFallback(TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(Path)), Name);
		return M ? UMaterialInstanceDynamic::Create(M, this) : nullptr;
	};
	if (UMaterialInstanceDynamic* Hull = Made_(SlonkMaterials::HullPath, TEXT("Hull")))
	{
		Hull->SetVectorParameterValue(TEXT("HullColor"), FLinearColor(0.02f, 0.021f, 0.024f));
		Body->SetMaterial(0, Hull);
		for (UStaticMeshComponent* C : Black) { C->SetMaterial(0, Hull); }
	}
	IrisMat = Made_(SlonkMaterials::GlowPath, TEXT("SentryEye")); SparkMat = Made_(SlonkMaterials::GlowPath, TEXT("SentrySpark"));
	if (IrisMat) { Iris->SetMaterial(0, IrisMat); }
	if (SparkMat) { SparkMat->SetVectorParameterValue(TEXT("GlowColor"), FLinearColor(1.f, 0.85f, 0.6f)); SparkMat->SetScalarParameterValue(TEXT("Intensity"), 90.f); for (UStaticMeshComponent* C : Sparks) { C->SetMaterial(0, SparkMat); } }
}

void ASentry::Arrive(const FVector& At)
{
	// It comes along the edge of the world to her, and stands so that she sees the ring a little from the side.
	const AStarshipPawn* S = Ship.Get(); const APlanetBody* P = Over.Get();
	const FVector Up = P ? (At - P->GetActorLocation()).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector) : FVector::UpVector;
	const FVector To = S ? (S->GetActorLocation() - At).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector) : FVector::ForwardVector;
	Along = FVector::CrossProduct(To, Up).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
	Frame->SetWorldRotation(FRotationMatrix::MakeFromXZ((To + 0.55 * Along + 0.18 * Up).GetSafeNormal(), Up).ToQuat());
	Gaze = -Up;
	OffShip = S ? At - S->GetActorLocation() : FVector::ZeroVector; bArriving = S != nullptr;
	ArriveAge = 0.f; Slid = Along * 7.0e6;
	if (S && S->Movement && P) { const auto Now = S->Movement->CarriedNow(*P); WorldWas = Now.World; OrbitWas = Now.Orbit; }
	SetActorLocation(At + Slid, false, nullptr, ETeleportType::TeleportPhysics);
}

void ASentry::GoesBy(const FSentryTrial& T)
{
	if (IsOver()) { return; }
	const bool bUpFirst = T.Who == FSentryTrial::Before;
	// (Of what went by while the board was open, the last is what is seen.)
	if (Legs.Num() > 0 && LegAge > 0.f) { Legs.SetNum(1); } else { Legs.Reset(); LegAge = 0.f; bShot = false; Waited = 0.f; }
	for (const bool bUp : { bUpFirst, !bUpFirst })
	{
		const ESentryLook L = bUp ? T.Up : T.Down;
		if (L == ESentryLook::None) { continue; }
		FLeg& Leg = Legs.AddDefaulted_GetRef();
		// (A probe that is hit is gone; a boat with people in it is hit, and comes on.)
		Leg.bUp = bUp; Leg.Look = L; Leg.bPair = ((T.Shown >> (int32)ESentrySign::Pair) & 1) != 0; Leg.bThrough = T.Who == FSentryTrial::Boat;
	}
}

void ASentry::End(ESentryFate InFate, ESentryWork InWork)
{
	if (IsOver()) { return; }
	EndAge = 0.f; Fate = InFate; Work = InWork;
	Tags.Remove(TargetableTag);
	if (Fate == ESentryFate::Broken) { Wall->SetCollisionEnabled(ECollisionEnabled::NoCollision); Legs.Reset(); LegAge = 0.f; for (UStaticMeshComponent* C : Sparks) { C->SetVisibility(false); } }
	Waited = 0.f;
}

float ASentry::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	// (Only the ship's own guns are the captain's choice: Leviathan.cpp.)
	const bool bHers = EventInstigator ? EventInstigator->IsPlayerController() : (Cast<AStarshipPawn>(DamageCauser) != nullptr || (DamageCauser && Cast<AStarshipPawn>(DamageCauser->GetOwner()) != nullptr));
	if (IsOver() || DamageAmount <= 0.f || !bHers) { return 0.f; }
	const float Applied = AActor::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	UMissionSubsystem* Ms = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMissionSubsystem>() : nullptr;
	if (!Ms || Applied <= 0.f) { return Applied; }
	if (!bStruck) { bStruck = true; Ms->SentryOutcome(MissionId, ESentryOutcome::Struck); }
	DamageTaken += Applied;
	Health = FMath::Max(MaxHealth - DamageTaken, 1.f);
	if (DamageTaken >= BreakDamage) { Ms->SentryOutcome(MissionId, ESentryOutcome::Broken); }
	else if (FMath::FloorToInt(DamageTaken / AnswerDamage) > Answers) { ++Answers; Ms->SentryOutcome(MissionId, ESentryOutcome::Again); }
	return Applied;
}

FVector ASentry::PathAt(const FLeg& Leg, float U) const
{
	const float K = FMath::Clamp(Leg.bUp ? 1.f - U : U, 0.f, 1.f);
	const FVector Loc = GetActorLocation();
	const FVector Down = Over.IsValid() ? (Over->GetActorLocation() - Loc).GetSafeNormal() : FVector::DownVector;
	const FVector A = Ship.IsValid() ? Ship->GetActorLocation() - Loc : -Along * 3.0e5, Near = Along * -5.5e4 + Down * 1.0e4 + A * 0.12, B = Down * 1.6e6 - Along * 2.6e5;
	// (By the ship, past the ring near enough to be seen, and away down.)
	return K < 0.5f ? FMath::Lerp(FMath::Lerp(A, Near, K * 2.f), Near, K * 2.f) : FMath::Lerp(Near, FMath::Lerp(Near, B, (K - 0.5f) * 2.f), (K - 0.5f) * 2.f);
}

bool ASentry::IsViewTaken() const
{
	const AStarshipPlayerController* PC = GetWorld() ? Cast<AStarshipPlayerController>(GetWorld()->GetFirstPlayerController()) : nullptr;
	const USlonkUIRoot* UI = PC ? PC->GetUIRoot() : nullptr;
	return UI && UI->IsMenuOpen() && Waited < 120.f;
}

void ASentry::Fire(const FVector& From, const FVector& To, float Thick)
{
	if (!Beam && GetWorld())
	{
		const FTransform At(From);
		Beam = GetWorld()->SpawnActorDeferred<APhaserBeam>(APhaserBeam::StaticClass(), At, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Beam) { Beam->BeamColor = FLinearColor(0.72f, 0.6f, 1.f); Beam->FinishSpawning(At); }
	}
	if (Beam) { Beam->BeamThickness = Thick; Beam->SetBeam(From, To, true); }
}

void ASentry::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	AStarshipPawn* S = Ship.Get(); const APlanetBody* P = Over.Get();
	const UMissionSubsystem* Ms = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMissionSubsystem>() : nullptr;
	const FMission* M = Ms ? Ms->Find(MissionId) : nullptr;
	if (!M || !S || !P) { if (Beam) { Beam->Destroy(); } Destroy(); return; }
	if (!IsOver() && M->State != EMissionState::Active) { End(ESentryFate::Left, Work); }
	const bool bWarp = S->WarpDrive && S->WarpDrive->IsWarpEngaged();
	const double Far = FVector::Dist(GetActorLocation(), S->GetActorLocation());
	if (Far > LostSightCm && (IsOver() || bWarp)) { if (Beam) { Beam->Destroy(); } Destroy(); return; }
	// She has moved on over the same world, and come to rest: it comes round to where she is.
	if (!IsOver() && !bArriving && Far > FarCm && Legs.Num() == 0 && IsReady(*S, *P, RestCmS)) { Arrive(Berth(*S)); }
	ArriveAge += DeltaTime;
	{
		// Near a world she is carried round with its turning, and reads as at rest while she is (StarshipMovementComponent's
		// GroundCarry). It is carried as she is, by the same share, or it would slide off her bow at the speed of the ground; and
		// where she holds an orbit of it, it goes round with her.
		UStarshipMovementComponent::FCarriedWas Was; Was.World = WorldWas; Was.Orbit = OrbitWas;
		const FQuat Q = S->Movement ? S->Movement->CarriedSince(*P, Was) : FQuat::Identity;
		WorldWas = Was.World; OrbitWas = Was.Orbit;
		if (!Q.IsIdentity(1.0e-12))
		{
			const FVector Centre = P->GetActorLocation();
			SetActorLocation(Centre + Q.RotateVector(GetActorLocation() - Centre), false, nullptr, ETeleportType::TeleportPhysics);
			Frame->SetWorldRotation(Q * Frame->GetComponentQuat());
			for (FVector* V : { &Gaze, &Slid, &Along, &Nearer, &OffShip }) { *V = Q.RotateVector(*V); }
		}
	}
	// (It comes to her while she is still coming to rest, and keeps its place off her bow till she has: then it stays where it is.)
	if (bWarp || IsOver()) { bArriving = false; }
	if (bArriving)
	{
		SetActorLocation(S->GetActorLocation() + OffShip + Slid, false, nullptr, ETeleportType::TeleportPhysics);
		if (ArriveAge > SentryArrives && (IsReady(*S, *P, RestCmS) || !IsReady(*S, *P, 5.0e5))) { bArriving = false; }
	}
	{
		const float K = FMath::Clamp(1.f - ArriveAge / SentryArrives, 0.f, 1.f);
		if (GreetAge == 0.f) { Nearer = (S->GetActorLocation() - (GetActorLocation() - Slid)) * 0.6; }
		const FVector Now = Along * (7.0e6 * K * K * K) + Nearer * (double)SentryNearness(GreetAge);
		SetActorLocation(GetActorLocation() - Slid + Now, false, nullptr, ETeleportType::TeleportPhysics); Slid = Now;
	}
	// A beam gets a hold of it, and nothing comes of that: the ship's, or her shuttle's.
	BeamCooldown -= DeltaTime;
	for (TActorIterator<AStarshipPawn> It(GetWorld()); It; ++It)
	{
		if (!(It->TractorBeam && It->TractorBeam->IsBeamActive() && It->TractorBeam->Target == this)) { continue; }
		It->TractorBeam->Release();
		if (BeamCooldown <= 0.f && S->Systems) { BeamCooldown = 4.f; S->Systems->Report(EStation::Engineering, TEXT("The beam has a hold of it, Captain, and it does not come. We might as well pull at the world."), FLinearColor(1.f, 0.75f, 0.5f)); }
	}
	const FVector Loc = GetActorLocation(), ToGround = (P->GetActorLocation() - Loc).GetSafeNormal(), ToShip = (S->GetActorLocation() - Loc).GetSafeNormal();
	// (With the board open over the view, what there is to be seen of what was done from it is still to begin.)
	const bool bTaken = IsViewTaken(); if (bTaken) { Waited += DeltaTime; }
	if (EndAge > 0.f || (EndAge == 0.f && !bTaken && Legs.Num() == 0 && (GreetAge < 0.f || GreetAge > SentryNears + 3.f))) { EndAge += DeltaTime; }
	if (EndAge > 0.f && Fate == ESentryFate::Broken && !bBurst) { bBurst = true; AExplosionEffect::SpawnExplosion(GetWorld(), Loc, RingCm * 0.9f, 2.4f); }
	FVector Look = ToGround; float Turn = 1.4f, Want = 60.f; FLinearColor To(0.5f, 0.75f, 1.f);
	bool bBeam = false;
	// What is going by.
	if (Legs.Num() > 0 && (LegAge > 0.f || !bTaken))
	{
		const FLeg Leg = Legs[0];
		LegAge += DeltaTime;
		const float U = LegAge / SentryLeg, Fires = SentryFiresAt(Leg.Look);
		const FVector At = PathAt(Leg, U);
		const bool bHit = bShot && ShotAge > 0.25f, bGone = bHit && !Leg.bThrough;
		if (Leg.Look != ESentryLook::Unmoved && U > (Leg.Look == ESentryLook::AtOnce ? 0.18f : 0.26f) && !(Leg.Look == ESentryLook::LetBy && U > 0.88f) && !(bShot && ShotAge > 2.f)) { Look = At.GetSafeNormal(); Turn = Leg.Look == ESentryLook::AtOnce ? 9.f : 3.2f; Want = 130.f; }
		if (!bShot && U >= Fires) { bShot = true; ShotAge = 0.f; }
		if (bShot)
		{
			const float Was = ShotAge; ShotAge += DeltaTime;
			if (ShotAge < SentryShot) { bBeam = true; Fire(Loc + Gaze * BallCm * 1.2, Loc + At, 1000.f); Want = 400.f; }
			if (Was <= 0.25f && ShotAge > 0.25f) { AExplosionEffect::SpawnExplosion(GetWorld(), Loc + At, Leg.bThrough ? 4500.f : 9000.f, 1.3f); }
		}
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : S->GetActorLocation();
		for (int32 k = 0; k < Sparks.Num(); ++k)
		{
			const FVector Here = Loc + At + (k == 0 ? FVector::ZeroVector : Along * 5.0e3 + ToGround * 1.5e3);
			Sparks[k]->SetVisibility(U < 1.f && !bGone && (k == 0 || Leg.bPair) && !(bHit && FMath::Frac(LegAge * 5.f) < 0.4f));
			// (Drawn out along its way, so that it is seen which way that is.)
			const double Size = FMath::Max(8.0, FVector::Dist(Here, Eye) / 2.4e4);
			Sparks[k]->SetWorldLocationAndRotation(Here, FRotationMatrix::MakeFromX((PathAt(Leg, FMath::Min(U + 0.02f, 1.f)) - PathAt(Leg, FMath::Max(U - 0.02f, 0.f))).GetSafeNormal(UE_SMALL_NUMBER, ToGround)).ToQuat());
			Sparks[k]->SetWorldScale3D(FVector(Size * 7.0, Size, Size));
		}
		// (What is hit on the way down does not come up again; a while is given to look at where it was.)
		if (U >= 1.f || (bGone && ShotAge > 3.f)) { Legs.RemoveAt(0); LegAge = 0.f; bShot = false; ShotAge = -1.f; for (UStaticMeshComponent* C : Sparks) { C->SetVisibility(false); } }
	}
	// The ship herself: looked at, and taken for its own; or fired on.
	if (GreetAge > 0.f || (GreetAge == 0.f && !bTaken)) 
	{
		GreetAge += DeltaTime;
		if (GreetAge > 3.f && GreetAge < SentryNears + SentryStays) { Look = ToShip; Want = 110.f + 60.f * FMath::Sin(GreetAge * 2.2f); }
		if (GreetAge > 2.f * SentryNears + SentryStays) { GreetAge = -1.f; }
	}
	if (ShipFireAge >= 0.f)
	{
		ShipFireAge += DeltaTime; Look = ToShip; Turn = 9.f; To = FLinearColor(1.f, 0.5f, 0.35f); Want = 160.f;
		if (ShipFireAge > 0.45f && ShipFireAge < 0.45f + SentryShot) { bBeam = true; Want = 420.f; Fire(Loc + Gaze * BallCm * 1.2, S->GetActorLocation(), 450.f); }
		if (ShipFireAge > 3.f) { ShipFireAge = -1.f; }
	}
	else if (bStruck && !IsOver()) { Look = ToShip; To = FLinearColor(1.f, 0.4f, 0.25f); Want = 120.f; }
	// How it goes.
	float Apart = 0.f;
	if (EndAge > 0.f)
	{
		const bool bOut = Fate == ESentryFate::Broken || Fate == ESentryFate::Told || (Fate == ESentryFate::Eased && Work == ESentryWork::Gate);
		if (bOut) { Want = 0.f; }
		if (Fate == ESentryFate::Eased && Work == ESentryWork::Guard) { Look = -ToGround; To = FLinearColor(1.f, 0.68f, 0.35f); Want = 70.f; }
		if (Fate == ESentryFate::Told) { Frame->AddWorldRotation(FQuat(Along, 0.035 * DeltaTime * FMath::Min(EndAge / 8.0, 1.0))); }
		// (A gun that has done goes home: away up, and faster and faster.)
		if (Fate == ESentryFate::Eased && Work == ESentryWork::Gun)
		{
			Look = -ToGround;
			if (EndAge > 4.f) { AddActorWorldOffset((Along * 0.8 - ToGround).GetSafeNormal() * FMath::Min(FMath::Pow((EndAge - 4.0) , 3.0) * 1.5e3, 4.0e7) * DeltaTime, false, nullptr, ETeleportType::TeleportPhysics); }
		}
		if (Fate == ESentryFate::Broken) { Apart = EndAge; }
	}
	if (Apart > 0.f)
	{
		Body->SetVisibility(false); Iris->SetVisibility(false);
		for (int32 k = 0; k < Black.Num(); ++k)
		{
			const FVector Out = Made[k].GetLocation().GetSafeNormal();
			const FVector Drift = Out * (900.0 + 170.0 * (k * 5 % 7)) + FVector(1.0, 0.0, 0.0) * (260.0 * ((k * 3) % 5 - 2));
			const FVector Axis = FVector((k * 7) % 5 - 2, (k * 3) % 7 - 3, (k * 11) % 5 - 1.5).GetSafeNormal();
			Black[k]->SetRelativeLocationAndRotation(Made[k].GetLocation() + Drift * Apart, FQuat(Axis, Apart * (0.12 + 0.05 * (k % 5))) * Made[k].GetRotation());
		}
		if (Apart > 90.f) { if (Beam) { Beam->Destroy(); } Destroy(); return; }
	}
	if (Beam && !bBeam) { Beam->Destroy(); Beam = nullptr; }
	Gaze = FMath::VInterpNormalRotationTo(Gaze, Look, DeltaTime, 40.f * Turn);
	// A bright collar round a black ball: from in front of it an iris about a pupil, and from behind it a thin ring of light.
	Iris->SetWorldLocationAndRotation(Loc + Gaze * BallCm * 0.34, FRotationMatrix::MakeFromX(Gaze).ToQuat());
	Iris->SetWorldScale3D(FVector(0.12, 1.26, 1.26) * (BallCm * 2.0 / 100.0));
	Bright = FMath::FInterpTo(Bright, Want, DeltaTime, Want > Bright ? 9.f : EndAge > 0.f ? 0.8f : 2.5f);
	Hue += (To - Hue) * FMath::Min(DeltaTime * 2.f, 1.f);
	if (IrisMat) { IrisMat->SetVectorParameterValue(TEXT("GlowColor"), Hue); IrisMat->SetScalarParameterValue(TEXT("Intensity"), Bright); }
}
