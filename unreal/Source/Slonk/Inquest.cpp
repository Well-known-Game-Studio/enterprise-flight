#include "Inquest.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarInquestCase(TEXT("slonk.Inquest.Case"), -1, TEXT("Dev: the next inquest on a burned world: what burned it (0 a war, 1 somebody from outside, 2 their own hands, 3 their own works, 4 taken) times 4, and which of four things their last record says (0..3). -1: the world's own."));

int32 SlonkInquest::DevCase() { const int32 C = CVarInquestCase.GetValueOnGameThread(); return C >= 0 && C < 4 * (int32)EBurnedBy::Count ? C : -1; }

EBurnedBy SlonkInquest::CauseOf(uint32 WorldSeed)
{
	static const EBurnedBy InEight[8] = { EBurnedBy::War, EBurnedBy::Strangers, EBurnedBy::Fever, EBurnedBy::Works, EBurnedBy::Taken, EBurnedBy::Fever, EBurnedBy::War, EBurnedBy::Strangers };
	uint32 H = WorldSeed * 2654435761u;
	H ^= H >> 15; H *= 0x85ebca6bu; H ^= H >> 13;
	return InEight[H >> 29];
}

bool SlonkInquest::InAnHour(EBurnedBy Cause) { return Cause == EBurnedBy::War || Cause == EBurnedBy::Works; }
bool SlonkInquest::FromAbove(EBurnedBy Cause) { return Cause != EBurnedBy::Fever && Cause != EBurnedBy::Works; }
bool SlonkInquest::GotReady(EBurnedBy Cause) { return Cause == EBurnedBy::War || Cause == EBurnedBy::Fever; }

EBurnedBy SlonkInquest::Claim(const FInquestCase& C)
{
	using B = EBurnedBy;
	static const B Says[(int32)B::Count][4] = {
		{ B::War, B::War, B::Strangers, B::Works },
		{ B::Strangers, B::Strangers, B::War, B::Works },
		{ B::Fever, B::Fever, B::War, B::Strangers },
		{ B::Works, B::Works, B::War, B::Strangers },
		// (They saw it come, and had no more notion than anybody what it was.)
		{ B::Strangers, B::Strangers, B::War, B::Works } };
	return Says[FMath::Clamp((int32)C.Cause, 0, (int32)B::Count - 1)][C.Secret & 3];
}

bool SlonkInquest::Fits(const FInquestCase& C, EBurnedBy Could)
{
	if (C.Has(FInquestCase::When) && InAnHour(Could) != InAnHour(C.Cause)) { return false; }
	if (C.Has(FInquestCase::How) && FromAbove(Could) != FromAbove(C.Cause)) { return false; }
	if (C.Has(FInquestCase::Ready) && GotReady(Could) != GotReady(C.Cause)) { return false; }
	if (C.Has(FInquestCase::Metal) && (Could == EBurnedBy::Taken) != (C.Cause == EBurnedBy::Taken)) { return false; }
	if (C.Has(FInquestCase::Record) && Claim(C) == EBurnedBy::Fever && Could != EBurnedBy::Fever) { return false; }
	return true;
}

bool SlonkInquest::IsSettled(const FInquestCase& C)
{
	int32 N = 0;
	for (int32 k = 0; k < (int32)EBurnedBy::Count; ++k)
	{
		// (Nobody thinks of a world being taken till there is something odd to make them.)
		if (k == (int32)EBurnedBy::Taken && C.Cause != EBurnedBy::Taken) { continue; }
		N += Fits(C, (EBurnedBy)k) ? 1 : 0;
	}
	return N == 1;
}

bool SlonkInquest::IsRight(const FInquestCase& C) { return C.Said == (int32)C.Cause; }
bool SlonkInquest::IsDangerous(EBurnedBy Cause) { return Cause != EBurnedBy::Strangers; }

int32 SlonkInquest::RegardNow(const FInquestCase& C)
{
	switch (C.Fate)
	{
	case EAshesFate::Sealed: return 10;
	case EAshesFate::Robbed: return -15;
	case EAshesFate::Let: case EAshesFate::Stripped: return -5;
	default: return 0;
	}
}

int32 SlonkInquest::RegardLater(const FInquestCase& C)
{
	if (C.Fate == EAshesFate::Let || C.Fate == EAshesFate::Stripped) { return IsDangerous(C.Cause) ? -10 : 0; }
	if (C.Fate != EAshesFate::Sealed) { return 0; }
	// (That it could not be told is an honest answer where it could not, and a poor one where it could.)
	if (C.Said == FInquestCase::Untold) { return IsSettled(C) ? 0 : 5; }
	if (!IsRight(C)) { return -20; }
	return IsSettled(C) ? (C.Cause == EBurnedBy::Taken ? 40 : 30) : 15;
}

double SlonkInquest::HoursTillWord(const FInquestCase& C)
{
	return C.Fate == EAshesFate::Sealed ? SealedHours : C.Fate == EAshesFate::Let || C.Fate == EAshesFate::Stripped ? StrippedHours : 0.0;
}

FString SlonkInquest::FindingText(const FInquestCase& C, FInquestCase::EFinding Finding)
{
	const bool bTaken = C.Cause == EBurnedBy::Taken;
	switch (Finding)
	{
	case FInquestCase::When:
		return InAnHour(C.Cause) ? FString(TEXT("All of them inside the one hour. Whatever it was did not have to get from one to the next."))
			: FString(TEXT("One after another, the first of them most of a day before the last. Something went from city to city, or somebody did.")) + (bTaken ? TEXT(" One thing more: glass made out of a city has iron in it, and this has none.") : TEXT(""));
	case FInquestCase::How:
		return FromAbove(C.Cause) ? FString(TEXT("It came down. The ground under the glass is pressed and not lifted, and what walls there are were pushed over from the top.")) + (bTaken ? TEXT(" One thing more: under the glass the edge of the pit is square.") : TEXT(""))
			: FString(TEXT("It came up. The ground is lifted all round the middle of every one, and the glass ran outward from below the streets."));
	case FInquestCase::Ready:
		return GotReady(C.Cause) ? FString(TEXT("They had been getting ready for something. Windows are bricked up, there is food laid in below ground for months, and the roads were closed off with whatever there was."))
			: FString(TEXT("They had got nothing ready. There are tables laid, and a school with the next week's lessons on the wall.")) + (bTaken ? TEXT(" One thing more: in a town that had no warning there ought to be bones, and there are none.") : TEXT(""));
	case FInquestCase::Record:
		switch (Claim(C))
		{
		case EBurnedBy::War: return TEXT("It says that the others have done it, and that ours are on their way to them. It does not say who the others were.");
		case EBurnedBy::Strangers: return TEXT("It says that there is a light over the city that was not there yesterday, and that nobody knows whose it is.");
		case EBurnedBy::Works: return TEXT("It says that there has been an accident, that it is in hand, and that everybody is to stay indoors. It says so four times.");
		default: return TEXT("It says that this is being done by their own order, that there was no other way left to stop it, and that they are sorry.");
		}
	default:
		return bTaken ? TEXT("There is no metal. Not a girder, not a nail, not a spoon, in any city on this world; and under the glass the ground has been cut away square, down to the rock. The landing party has gone very quiet. Two of them have seen it before.")
			: TEXT("Nothing is. Girders, rails, pots and pans: it is all there, run together or lying where it fell. Nobody has been through it since.");
	}
}

const TCHAR* SlonkInquest::SaidText(int32 Said)
{
	switch (Said)
	{
	case (int32)EBurnedBy::War: return TEXT("a war among themselves");
	case (int32)EBurnedBy::Strangers: return TEXT("somebody from outside");
	case (int32)EBurnedBy::Fever: return TEXT("their own hands, to stop something there");
	case (int32)EBurnedBy::Works: return TEXT("a thing of their own that failed");
	case (int32)EBurnedBy::Taken: return TEXT("the Borg");
	default: return TEXT("nobody can tell what");
	}
}

const TCHAR* SlonkInquest::TruthText(EBurnedBy Cause)
{
	switch (Cause)
	{
	case EBurnedBy::War: return TEXT("They did it to each other. Each side had the other's cities down on a list, by name.");
	case EBurnedBy::Strangers: return TEXT("Somebody came, and went from city to city, and left. Nobody they have asked knows who.");
	case EBurnedBy::Fever: return TEXT("There was a sickness, and they burned their own cities so that it should stop there. It stopped there.");
	case EBurnedBy::Works: return TEXT("It was the power stations: one design under every city, and one fault in all of them. Somebody had written to say so. They found the letter.");
	default: return TEXT("The cities were gone before the fire was lit. It was the Borg.");
	}
}

FString SlonkInquest::WordText(const FInquestCase& C, const FString& Salvager)
{
	if (C.Fate == EAshesFate::Sealed)
	{
		if (C.Said == FInquestCase::Untold) { return FString(IsSettled(C) ? TEXT("Starfleet's people have been over it, with what we had found, and cannot think why we did not say. ") : TEXT("Starfleet's people have been over it, and can say what we could not. ")) + TruthText(C.Cause); }
		if (IsRight(C))
		{
			// (Command does not talk about these.)
			if (C.Cause == EBurnedBy::Taken) { return TEXT("Starfleet's people have been over it, and it is as our log has it. Command has thanked us, and has asked that it not be talked about. Every ship in the sector was told this morning to keep a deep watch."); }
			return FString(TEXT("Starfleet's people have been over it, and it is as our log has it. ")) + TruthText(C.Cause);
		}
		FString T = FString::Printf(TEXT("Starfleet's people have been over it, and it is not as our log has it. We put it down to %s. "), SaidText(C.Said)) + TruthText(C.Cause);
		if (C.Cause == EBurnedBy::Taken) { T += TEXT(" Three days went by in which nobody was told to look out for them."); }
		else if (C.Said == (int32)EBurnedBy::Strangers || C.Said == (int32)EBurnedBy::Taken) { T += TEXT(" Two ships had been sent to look for somebody who was never there."); }
		return T;
	}
	if (C.Fate == EAshesFate::Let || C.Fate == EAshesFate::Stripped)
	{
		switch (C.Cause)
		{
		case EBurnedBy::War: return FString::Printf(TEXT("The %s has been found in pieces. Something she had cut out of the ground still knew what it was for."), *Salvager);
		case EBurnedBy::Strangers: return FString::Printf(TEXT("The %s has been selling what she cut out of the glass, a street at a time. There was a child's shoe among it."), *Salvager);
		case EBurnedBy::Fever: return FString::Printf(TEXT("The %s is calling, and has asked that nobody come. There is a sickness aboard her that is in nobody's books."), *Salvager);
		case EBurnedBy::Works: return FString::Printf(TEXT("The %s lit up a thing she had cut out of the ground, to see whether it would still go. It went."), *Salvager);
		default: return FString::Printf(TEXT("The %s has been found adrift with her lights on. There is nobody aboard her, and no metal in her holds."), *Salvager);
		}
	}
	return FString();
}

const TCHAR* SlonkInquest::HarmText(EBurnedBy Cause)
{
	switch (Cause)
	{
	case EBurnedBy::War: return TEXT("One of the things in the hold is a weapon, and it has woken up among strangers.");
	case EBurnedBy::Fever: return TEXT("By the evening watch there are people in sickbay with something that is in nobody's books, and all of them had been down there.");
	case EBurnedBy::Works: return TEXT("One of the things in the hold is an engine of theirs. It has found the ship's own power, and done with it what it did to them.");
	case EBurnedBy::Taken: return TEXT("There is one thing in the hold that nobody remembers bringing up. It has been calling somebody, for an hour, before it is found and put over the side.");
	default: return TEXT("");
	}
}

const TCHAR* SlonkInquest::FateName(EAshesFate Fate)
{
	static const TCHAR* N[] = { TEXT("Open"), TEXT("Sealed"), TEXT("Quiet"), TEXT("Robbed"), TEXT("Let"), TEXT("Stripped") };
	return N[FMath::Clamp((int32)Fate, 0, (int32)EAshesFate::Count - 1)];
}

void SlonkInquest::Keep(const FInquestCase& C, TArray<int32>& Out)
{
	Out = { (int32)C.Cause, C.Secret, C.Years, C.Found, C.Said, (int32)C.Fate };
}

FInquestCase SlonkInquest::Taken(const TArray<int32>& In)
{
	FInquestCase C;
	if (In.Num() < 6) { return C; }
	C.Cause = (EBurnedBy)FMath::Clamp(In[0], 0, (int32)EBurnedBy::Count - 1);
	C.Secret = In[1] & 3; C.Years = In[2]; C.Found = In[3] & 31;
	C.Said = FMath::Clamp(In[4], FInquestCase::Untold, (int32)EBurnedBy::Count - 1);
	C.Fate = (EAshesFate)FMath::Clamp(In[5], 0, (int32)EAshesFate::Count - 1);
	return C;
}
