#include "Ark.h"
#include "Missions.h"
#include "ExplosionEffect.h"
#include "FloatingOriginComponent.h"
#include "SlonkGameMode.h"
#include "SlonkMaterials.h"
#include "SlonkUIRoot.h"
#include "StarSystem.h"
#include "StarshipMovementComponent.h"
#include "StarshipPawn.h"
#include "StarshipPlayerController.h"
#include "TractorBeamComponent.h"
#include "WarpDriveComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

static TAutoConsoleVariable<int32> CVarArkCause(TEXT("slonk.Ark.Cause"), -1, TEXT("Dev: what burned the world that the next ship of survivors got away from (0 a war, 1 somebody from outside, 2 their own hands, 3 their own works). -1: what burned it."));

int32 SlonkArk::DevCause() { const int32 C = CVarArkCause.GetValueOnGameThread(); return C >= 0 && C < (int32)EBurnedBy::Taken ? C : -1; }

bool SlonkArk::Leaves(EBurnedBy Cause) { return Cause != EBurnedBy::Taken; }

// ---- the stars ----------------------------------------------------------------------------------

namespace
{
	/** What a sun is to look at (FArkStar::Hue), and how bright beside ours. */
	int32 HueOf(EStarClass C)
	{
		switch (C) { case EStarClass::M: return 0; case EStarClass::K: return 1; case EStarClass::G: return 2; case EStarClass::F: case EStarClass::A: return 3; default: return -1; }
	}
	double LightOf(EStarClass C)
	{
		switch (C) { case EStarClass::M: return 0.02; case EStarClass::K: return 0.3; case EStarClass::G: return 1.0; case EStarClass::F: return 3.5; case EStarClass::A: return 22.0; case EStarClass::WhiteDwarf: return 0.001; default: return 0.0; }
	}
	double LightOf(const FArkPlace& P)
	{
		if (P.Kind == EStellarKind::BlackHole) { return 0.0; }
		if (P.Kind == EStellarKind::PlanetaryNebula) { return 5.0; }
		return LightOf(P.Sun) + LightOf(P.Other);
	}
	FString Nth(int32 N)
	{
		static const TCHAR* First[] = { TEXT("brightest"), TEXT("second brightest"), TEXT("third brightest"), TEXT("fourth brightest"), TEXT("fifth brightest"), TEXT("sixth brightest"), TEXT("seventh brightest"), TEXT("eighth brightest"), TEXT("ninth brightest"), TEXT("tenth brightest") };
		return N >= 1 && N <= (int32)UE_ARRAY_COUNT(First) ? FString(First[N - 1]) : FString::Printf(TEXT("%dth brightest"), N);
	}
	const TCHAR* HueName(int32 Hue)
	{
		static const TCHAR* N[] = { TEXT("small and red"), TEXT("orange"), TEXT("yellow"), TEXT("white") };
		return Hue >= 0 && Hue < (int32)UE_ARRAY_COUNT(N) ? N[Hue] : TEXT("dead or dying");
	}
	constexpr int32 RanksEitherWay = 2;
	constexpr double ArkMinDistanceLy = 9.0, ArkMaxDistanceLy = 26.0;
	constexpr int32 SpareMost = 10;
}

TArray<FArkStar> SlonkArk::Sky(const TArray<FArkPlace>& Chart, const FString& Home)
{
	const FArkPlace* From = Chart.FindByPredicate([&](const FArkPlace& P) { return P.Name == Home; });
	TArray<FArkStar> Out;
	if (!From) { return Out; }
	TArray<double> Bright; TArray<FVector> Way;
	for (const FArkPlace& P : Chart)
	{
		FArkStar& S = Out.AddDefaulted_GetRef();
		S.Name = P.Name; S.bOurs = P.bOurs; S.Ly = FVector::Dist(P.At, From->At);
		// (A young star in its disk, a dying one in its shells and a pair that feeds on itself are nothing to go and live by.)
		S.Hue = P.Kind == EStellarKind::Ordinary ? HueOf(P.Sun) : -1;
		S.bTwo = P.Other != EStarClass::None || P.Kind == EStellarKind::ClosePair;
		S.Hue2 = S.bTwo && P.Kind == EStellarKind::Ordinary ? HueOf(P.Other) : -1;
		Way.Add((P.At - From->At).GetSafeNormal());
		Bright.Add(&P == From ? -1.0 : LightOf(P) / FMath::Max(S.Ly * S.Ly, 1.0e-6));
	}
	TArray<int32> By; for (int32 i = 0; i < Out.Num(); ++i) { if (&Chart[i] != From) { By.Add(i); } }
	By.StableSort([&](int32 A, int32 B) { return Bright[A] > Bright[B]; });
	for (int32 k = 0; k < By.Num(); ++k)
	{
		Out[By[k]].Rank = k + 1;
		Out[By[k]].Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Way[By[k]], Way[By[0]]), -1.0, 1.0)));
	}
	return Out;
}

int32 SlonkArk::Reach(const FArkStar& Went, const FArkCase& C) { return 2 * FMath::CeilToInt32((Went.Ly + 1.0 + C.Spare) / 2.0); }
int32 SlonkArk::Side(double Off) { return FMath::Clamp(FMath::FloorToInt32(Off / 45.0), 0, 3); }

bool SlonkArk::Fits(const FArkStar& S, const FArkStar& Went, const FArkCase& C, EArkLine Line)
{
	if (S.bOurs || S.Rank <= 0) { return false; }
	switch (Line)
	{
	case EArkLine::Reach: return S.Ly <= Reach(Went, C);
	case EArkLine::Sun: return S.Hue == Went.Hue || (S.bTwo && S.Hue2 == Went.Hue);   // (nobody has said which of two they went for)
	case EArkLine::Suns: return S.bTwo == Went.bTwo;
	case EArkLine::Side: return Side(S.Off) == Side(Went.Off);
	case EArkLine::Bright: return FMath::Abs(S.Rank - Went.Rank - C.Shift) <= RanksEitherWay;
	default: return false;
	}
}

bool SlonkArk::CouldBe(const TArray<FArkStar>& Sky, const FArkCase& C, int32 Star)
{
	if (!Sky.IsValidIndex(Star) || !Sky.IsValidIndex(C.Star) || Sky[Star].bOurs || Sky[Star].Rank <= 0 || (C.Been & (1 << Star)) != 0) { return false; }
	for (int32 k = 0; k < (int32)EArkLine::Count; ++k) { if (C.Has((EArkLine)k) && !Fits(Sky[Star], Sky[C.Star], C, (EArkLine)k)) { return false; } }
	return true;
}

int32 SlonkArk::Left(const TArray<FArkStar>& Sky, const FArkCase& C)
{
	int32 N = 0; for (int32 i = 0; i < Sky.Num(); ++i) { N += CouldBe(Sky, C, i) ? 1 : 0; }
	return N;
}

bool SlonkArk::InReach(const TArray<FArkStar>& Sky, const FArkCase& C, int32 Star)
{
	return Sky.IsValidIndex(Star) && Sky.IsValidIndex(C.Star) && (C.Been & (1 << Star)) == 0 && Fits(Sky[Star], Sky[C.Star], C, EArkLine::Reach);
}

FArkCase SlonkArk::Choose(const TArray<FArkStar>& Sky, uint32 Seed, const TSet<int32>& Not)
{
	// By how good a puzzle it is: the whole book leaves the one and its first two lines three or more; or nearly so; or any sun to
	// live by; or any star at all that is not ours. How far she could have gone past it, and where it stands among the places that the
	// book gives for its brightness, are as the seed has them, of those that make as good a puzzle of it: were they always the same, the
	// answer would be the last star in reach, and the middle one of five.
	TArray<int32> Tier[4]; TMap<int32, TArray<TPair<int32, int32>>> Loose;
	for (int32 i = 0; i < Sky.Num(); ++i)
	{
		const FArkStar& S = Sky[i];
		if (S.bOurs || S.Rank <= 0 || S.Hue < 0 || Not.Contains(i)) { continue; }
		Tier[3].Add(i);
		if (S.Hue == 0 || S.Ly < ArkMinDistanceLy || S.Ly > ArkMaxDistanceLy) { continue; }
		int32 Best = 2;
		for (int32 Spare = 0; Spare <= SpareMost; Spare += 2) for (int32 Shift = -RanksEitherWay; Shift <= RanksEitherWay; ++Shift)
		{
			FArkCase C; C.Star = i; C.Spare = Spare; C.Shift = Shift;
			const int32 First = Left(Sky, C); C.Lines = AllLines; const int32 All = Left(Sky, C);
			const int32 Is = All == 1 && First >= 3 ? 0 : All <= 2 && First >= 2 ? 1 : 2;
			if (Is < Best) { Best = Is; Loose.FindOrAdd(i).Reset(); }
			if (Is == Best) { Loose.FindOrAdd(i).Emplace(Spare, Shift); }
		}
		Tier[Best].Add(i);
	}
	uint32 H = Seed * 2654435761u; H ^= H >> 15; H *= 0x85ebca6bu; H ^= H >> 13;
	FArkCase Out;
	for (const TArray<int32>& T : Tier)
	{
		if (T.Num() == 0) { continue; }
		Out.Star = T[H % (uint32)T.Num()];
		uint32 G = H * 0xc2b2ae35u; G ^= G >> 16;
		if (const TArray<TPair<int32, int32>>* Of = Loose.Find(Out.Star)) { const TPair<int32, int32>& L = (*Of)[G % (uint32)Of->Num()]; Out.Spare = L.Key; Out.Shift = L.Value; }
		break;
	}
	return Out;
}

FString SlonkArk::SunsText(const FArkStar& S)
{
	if (S.Hue < 0) { return S.bTwo ? TEXT("two stars, one feeding on the other") : TEXT("nothing to live by"); }
	if (!S.bTwo) { return FString::Printf(TEXT("one sun, %s"), HueName(S.Hue)); }
	return S.Hue2 == S.Hue ? FString::Printf(TEXT("two suns, both %s"), HueName(S.Hue)) : FString::Printf(TEXT("two suns, one %s and one %s"), HueName(S.Hue), S.Hue2 < 0 ? TEXT("dead") : HueName(S.Hue2));
}

FString SlonkArk::RowText(const FArkStar& S)
{
	// (Nothing is rounded over a line that the book draws: 44.98 degrees is less than 45.)
	return FString::Printf(TEXT("*%s*: %.1f light-years; %s; %s"), *S.Name, S.Ly, *SunsText(S), S.Rank == 1 ? TEXT("the brightest star they had") : *FString::Printf(TEXT("the %s, %d degrees from their brightest"), *Nth(S.Rank), FMath::FloorToInt32(S.Off)));
}

FString SlonkArk::LineText(const TArray<FArkStar>& Sky, const FArkCase& C, EArkLine Line)
{
	if (!Sky.IsValidIndex(C.Star)) { return FString(); }
	const FArkStar& W = Sky[C.Star];
	switch (Line)
	{
	case EArkLine::Reach: return FString::Printf(TEXT("She could go *%d light-years*, and would then have nothing left to stop with."), Reach(W, C));
	case EArkLine::Sun: return FString::Printf(TEXT("They wanted a sun that was *%s*. There is a page on why no other would do."), HueName(W.Hue));
	case EArkLine::Suns: return W.bTwo ? TEXT("There would be *two suns* in its sky, and somebody has drawn the shadows.") : TEXT("There would be *one sun* in its sky, and a night every night.");
	case EArkLine::Side:
	{
		static const TCHAR* Text[] = { TEXT("It stood *less than 45 degrees* from the brightest star they had: a child could be shown it."), TEXT("It stood *between 45 and 90 degrees* from the brightest star they had."), TEXT("It stood *between 90 and 135 degrees* from the brightest star they had: when the one was high, the other was at the edge of the ground."), TEXT("It stood *more than 135 degrees* from the brightest star they had: when the one set, the other rose.") };
		return Text[Side(W.Off)];
	}
	case EArkLine::Bright:
	{
		const int32 From = FMath::Max(W.Rank + C.Shift - RanksEitherWay, 1), To = FMath::Clamp(W.Rank + C.Shift + RanksEitherWay, From + 1, FMath::Max(Sky.Num() - 1, From + 1));
		return FString::Printf(TEXT("It was *from the %s to the %s* of the stars they had."), *Nth(From), *Nth(To));
	}
	default: return FString();
	}
}

// ---- those aboard --------------------------------------------------------------------------------

int32 SlonkArk::PeopleAfter(const FArkCase& C, double Days)
{
	// (A load every third day, and the first of them the day that she is there.)
	return Days < C.Rival ? FArkCase::Started : FArkCase::Started - FArkCase::Load * FMath::Min(1 + FMath::FloorToInt32((Days - C.Rival) / 3.0), FArkCase::Loads);
}

FString SlonkArk::RivalText(const FArkCase& C, const FString& Rival)
{
	const int32 N = FArkCase::Started - C.People;
	if (N <= 0) { return FString(); }
	FString T = FString::Printf(TEXT("The %s was here before us. A lock has been cut, and there are %d fewer than there were."), *Rival, N);
	switch (C.Cause)
	{
	case EBurnedBy::War: return T + TEXT(" She had dealt with the one half of them only, who had told her that the other was not worth the asking. She went when she saw us.");
	case EBurnedBy::Strangers: return T + TEXT(" She has a hole in her, cut from the inside, and went when she saw us. Those who are left have been told, now, that they were right about everything.");
	case EBurnedBy::Fever: return T + TEXT(" She is lying a light-minute off with her engines cold. Nobody aboard her answers.");
	default: return T + TEXT(" She went in a hurry, with her hold still open. Somebody must have shown her what they warm their hands at.");
	}
}

FString SlonkArk::PeopleText(int32 People)
{
	static const TCHAR* N[] = { TEXT("no"), TEXT("one"), TEXT("two"), TEXT("three"), TEXT("four"), TEXT("five"), TEXT("six"), TEXT("seven"), TEXT("eight"), TEXT("nine") };
	if (People < 1000) { return FString::Printf(TEXT("some %s hundred"), N[FMath::Clamp(FMath::RoundToInt32(People / 100.0), 1, 9)]); }
	const int32 K = FMath::Min(People / 1000, 4), H = (People % 1000) / 100;
	return FString::Printf(TEXT("%s thousand%s"), N[K], H == 0 ? TEXT("") : H < 5 ? TEXT(" and some") : TEXT(" and a good many"));
}

EArkWay SlonkArk::SafeWay(EBurnedBy Cause)
{
	switch (Cause) { case EBurnedBy::War: return EArkWay::Ends; case EBurnedBy::Strangers: return EArkWay::Dark; case EBurnedBy::Fever: return EArkWay::Suits; case EBurnedBy::Works: return EArkWay::Engine; default: return EArkWay::Door; }
}

int32 SlonkArk::LostBy(const FArkCase& C, EArkWay Way)
{
	if (Way == EArkWay::None || Way == SafeWay(C.Cause)) { return 0; }
	switch (C.Cause) { case EBurnedBy::War: return C.People / 4; case EBurnedBy::Strangers: return C.People / 10; case EBurnedBy::Works: return C.People / 3; default: return 0; }
}
int32 SlonkArk::HurtBy(const FArkCase& C, EArkWay Way) { return Way == EArkWay::None || Way == SafeWay(C.Cause) ? 0 : C.Cause == EBurnedBy::Fever ? 6 : C.Cause == EBurnedBy::Works ? 2 : 0; }
float SlonkArk::BlowBy(const FArkCase& C, EArkWay Way) { return Way == EArkWay::None || Way == SafeWay(C.Cause) ? 0.f : C.Cause == EBurnedBy::Strangers ? 40.f : C.Cause == EBurnedBy::Works ? 25.f : 0.f; }

FString SlonkArk::HerText(const FArkCase& C)
{
	return FString(TEXT("She is a mile long, and none of her was made to come down. There is a drum in the middle of her that turns, so that they have some weight, and ")) + (IsBroken(C) ? TEXT("there was an engine behind. There is nothing behind now, and she is going nowhere.")
		: C.Cause == EBurnedBy::Strangers && IsHarmed(C) ? TEXT("an engine behind that has been lit the once since she stopped here, and that was at us.") : TEXT("an engine behind that has not moved her since she stopped here."));
}

FString SlonkArk::HailText(EBurnedBy Cause)
{
	switch (Cause)
	{
	case EBurnedBy::War: return TEXT("Two voices answer, on two bands. Each of them says that it speaks for the ship, and that we are not to listen to the other.");
	case EBurnedBy::Strangers: return TEXT("Nothing answers. There were lamps lit along her when we came, and now there are none.");
	case EBurnedBy::Fever: return TEXT("A voice answers, and asks whether we are well, all of us, and since when. It asks it again, before it will talk of anything else.");
	case EBurnedBy::Works: return TEXT("A voice answers, and is glad of us. It says that they want for nothing. They are warm. They have always been warm.");
	default: return FString();
	}
}

FString SlonkArk::LookText(EBurnedBy Cause)
{
	switch (Cause)
	{
	case EBurnedBy::War: return TEXT("There is a wall across the middle of her that was not there when she was built, as thick as a house, and a door at each end. One pipe goes through the wall, with a valve on either side of it.");
	case EBurnedBy::Strangers: return TEXT("She has been painted black, by hand, more than once. Everything in her that could be heard has been shut off or wrapped up, and there are people at all of the windows.");
	case EBurnedBy::Fever: return TEXT("Every door in her has another behind it, and there is a room between with a drain in the floor. A third of her is shut off and has no air in it, and that is where the beds are.");
	case EBurnedBy::Works: return TEXT("There is a fire in her engine that no engine wants, and it is hotter than it was an hour ago. It is what burned their cities, in a smaller pot. They have been warming their hands at it.");
	default: return FString();
	}
}

FString SlonkArk::AboardText(const FArkCase& C)
{
	const FString N = PeopleText(C.People);
	switch (C.Cause)
	{
	case EBurnedBy::War: return IsHarmed(C) || C.People < FArkCase::Started ? FString::Printf(TEXT("There are %s of them. One side of the wall is as full as it was, and the other is not. They are the children of both sides, and each half has always known that it was the other who burned home. They had passed each other water and air through the one pipe for all this time, and never a word%s"), *N, IsHarmed(C) ? TEXT(", till today.") : TEXT("."))
		: FString::Printf(TEXT("There are %s of them, half on one side of the wall and half on the other, and they are the children of both sides. Each half has always known that it was the other who burned home. They have passed each other water and air through the one pipe for all this time, and never a word."), *N);
	case EBurnedBy::Strangers: return FString::Printf(TEXT("There are %s of them, and they whisper. They were told, when they were sent off, that whoever burned home would come looking; to be dark and quiet, and to open to nobody. Nobody ever told them that they could stop."), *N);
	case EBurnedBy::Fever: return FString::Printf(TEXT("There are %s of them. They have it still: it takes one in some hundreds each year, and they shut the door on that one, and are very kind about it. They have not a word for being well. They say *so far*."), *N);
	case EBurnedBy::Works: return FString::Printf(TEXT("There are %s of them, brown and easy, in thin clothes. The fire is %s, and it is getting cold in there, and it is the first cold that any of them has ever felt. The children think that it is wonderful."), *N, IsBroken(C) ? TEXT("gone, and what it was in") : TEXT("out"));
	default: return FString();
	}
}

FString SlonkArk::HarmText(EBurnedBy Cause)
{
	switch (Cause)
	{
	case EBurnedBy::War: return TEXT("We had to do with one half of her. The other half saw it, and somebody there shut the valve.");
	case EBurnedBy::Strangers: return TEXT("She lit her engine with us alongside. It was all that they had been saving to stop with, and some of it was ours to take, and some of it was theirs.");
	case EBurnedBy::Fever: return TEXT("Whatever burned their cities was let on to our boat with the first of them who shook hands. Six of ours are down with it. Medical has a name for it by the evening.");
	case EBurnedBy::Works: return TEXT("Nobody had looked at the fire in her engine since it was lit, and it goes before we have been an hour aboard. The after third of her is open to the stars.");
	default: return FString();
	}
}

FString SlonkArk::ToldText(const FArkCase& C)
{
	if (C.Word == EArkWord::Nothing) { return TEXT("They nod. It never has, they say, and they will go on calling it, on the days for it."); }
	if (C.Word == EArkWord::Gone) { return TEXT("They had thought so for a long time. They ask what it was, and nobody of ours will say, and they look from one of us to the next."); }
	if (!KnowsTruth(C)) { return TEXT("Some of the old ones look at one another. It is not how they had heard it. But it is we who have been there, and it is written down as we say it."); }
	const TCHAR* Own = C.Word == EArkWord::True ? TEXT(" Our own log is put right to match, and Starfleet is told that it was.") : TEXT("");
	switch (C.Cause)
	{
	case EBurnedBy::War: return FString(TEXT("It is read out at both ends of her at once, in the same words: that it was both of them. For a while nobody says anything. Then somebody goes and takes a hammer to the wall, and before long there is a hammer going on the other side of it.")) + Own;
	case EBurnedBy::Strangers: return FString(TEXT("They hear it through to the end. It is what they have always been told. Then one of them asks whether, if it was so long ago, ")) + (IsHarmed(C) ? TEXT("they might light the lamps.") : TEXT("they might stop whispering.")) + Own;
	case EBurnedBy::Fever: return FString(TEXT("They had thought that they were the ones who had been sent away for it. They have to be told twice that the others had it too, and stayed, and burned so that nobody else should.")) + Own;
	case EBurnedBy::Works: return FString(TEXT("They all look at their hands. Somebody asks whether it was the same fire, and it was; and they go ")) + (IsBroken(C) ? TEXT("to the windows, a few at a time, and look at where it had been.") : TEXT("aft, a few at a time, to see for themselves that it is out.")) + Own;
	default: return FString();
	}
}

// ---- what comes of it ------------------------------------------------------------------------------

int32 SlonkArk::RegardNow(const FArkCase& C)
{
	if (C.Fate == EArkFate::Missed) { return 0; }
	if (C.Fate == EArkFate::Left) { return C.Way == EArkWay::None ? -10 : -5; }
	// For having found them, which nobody else would have for their own sake; less for what it cost them to be found, and for a log that
	// has to be put right.
	return FMath::Max(25 - (C.Way == EArkWay::None || C.Way == SafeWay(C.Cause) ? 0 : 15) - (C.Fate == EArkFate::Marked ? 15 : 0) - (C.Word == EArkWord::True ? 5 : 0), 0);
}

int32 SlonkArk::RegardLater(const FArkCase& C)
{
	if (C.Fate == EArkFate::Open || C.Fate == EArkFate::Missed) { return 0; }
	const bool bKnow = KnowsTruth(C);
	int32 R = bKnow ? 10 : C.Word == EArkWord::Log ? -10 : C.Word == EArkWord::Gone ? 3 : C.Word == EArkWord::Nothing ? -5 : 0;
	switch (C.Fate)
	{
	// There is something to go home to only where the place was kept for them; and it is no place to bring anybody who does not know.
	case EArkFate::Home: R += C.Place == EAshesFate::Sealed ? (C.Word == EArkWord::Nothing ? -10 : 10) : -15; break;
	case EArkFate::Settled: R += C.Cause == EBurnedBy::Works && !bKnow ? -5 : 15; break;
	case EArkFate::Mended: R += C.Cause == EBurnedBy::Strangers || C.Cause == EBurnedBy::Fever ? 10 : 5; break;
	case EArkFate::Marked: R -= 5; break;
	// (Nobody has thanks for what was said to people who were then gone away from. What was said wrongly was said, all the same.)
	case EArkFate::Left: R = FMath::Min(R, 0) - 5; break;
	default: break;
	}
	return R;
}

FString SlonkArk::WordText(const FArkCase& C, const FString& Star)
{
	const bool bKnow = KnowsTruth(C);
	FString T;
	switch (C.Fate)
	{
	case EArkFate::Home: T = C.Place == EAshesFate::Sealed ? (C.Word == EArkWord::Nothing ? TEXT("They were brought home, and nobody had told them what they would see. Starfleet's people there have asked us not to do that to anybody again.") : TEXT("They were brought home. They have asked for one city to be left as it is, and for the rest to be ploughed.")) : FString::Printf(TEXT("They were brought home. There was nothing there of theirs: %s, and were told."), C.Place == EAshesFate::Robbed ? TEXT("the best of it is in our hold. They asked who had been there before them") : TEXT("it had been sold. They asked who had been let have it")); break;
	case EArkFate::Settled: T = FString::Printf(TEXT("There are lamps on the ground at %s that were not there before, all in one place. They have quarrelled over where the well should be, and nobody has died of it."), *Star); if (C.Cause == EBurnedBy::Works && !bKnow) { T += TEXT(" They have begun to build a fire to keep it warm by, and nobody had told them what the last one did. Starfleet has had to."); } break;
	case EArkFate::Mended: T = TEXT("They have gone on. They sent us a drawing of the next star, and of themselves standing by it, which will be right in about nine hundred years."); break;
	case EArkFate::Marked: T = TEXT("Somebody followed our buoy, and found them. There were fewer than we had said."); break;
	default: T = TEXT("Starfleet has sent a ship to where we left them, and would like to know why it was not us."); break;
	}
	if (C.Fate == EArkFate::Left) { return T; }
	switch (C.Word)
	{
	case EArkWord::Log: case EArkWord::True: T += bKnow ? TEXT(" They have written down what burned home, in the front of the book, in the words that we gave them.") : TEXT(" They have written down what burned home, in the words that we gave them, and it was not so. It will be a long time before anybody can take it out again."); break;
	case EArkWord::Gone: T += TEXT(" They still ask what it was that happened. They ask everybody."); break;
	case EArkWord::Nothing: if (C.Fate != EArkFate::Home) { T += TEXT(" They still call home, on the days for it."); } break;
	default: break;
	}
	return T;
}

const TCHAR* SlonkArk::FateName(EArkFate Fate)
{
	static const TCHAR* N[] = { TEXT("Open"), TEXT("Home"), TEXT("Settled"), TEXT("Mended"), TEXT("Marked"), TEXT("Left"), TEXT("Missed") };
	return (int32)Fate < (int32)EArkFate::Count ? N[(int32)Fate] : TEXT("-");
}

// ---- kept in a mission ------------------------------------------------------------------------------

void SlonkArk::Keep(const FArkCase& C, TArray<int32>& Out)
{
	Out = { (int32)C.Cause, C.Said, C.bSure ? 1 : 0, (int32)C.Place, C.Star, C.Been, C.Lines, C.bSky ? 1 : 0, C.bWorked ? 1 : 0, C.Rival, C.People, C.bLooked ? 1 : 0, (int32)C.Way, (int32)C.Word, (int32)C.Fate, C.Spare, C.Shift };
}

FArkCase SlonkArk::Taken(const TArray<int32>& In)
{
	FArkCase C;
	if (In.Num() < 17) { return C; }
	C.Cause = (EBurnedBy)FMath::Clamp(In[0], 0, (int32)EBurnedBy::Count - 1);
	C.Said = FMath::Clamp(In[1], FInquestCase::Untold, (int32)EBurnedBy::Count - 1); C.bSure = In[2] != 0;
	C.Place = (EAshesFate)FMath::Clamp(In[3], 0, (int32)EAshesFate::Count - 1);
	C.Star = FMath::Clamp(In[4], INDEX_NONE, 30); C.Been = In[5]; C.Lines = In[6] & AllLines; C.bSky = In[7] != 0; C.bWorked = In[8] != 0; C.Rival = FMath::Clamp(In[9], 1, 365);
	C.People = FMath::Clamp(In[10], 0, FArkCase::Started); C.bLooked = In[11] != 0;
	C.Way = (EArkWay)FMath::Clamp(In[12], 0, (int32)EArkWay::Count - 1);
	C.Word = (EArkWord)FMath::Clamp(In[13], 0, (int32)EArkWord::Count - 1);
	C.Fate = (EArkFate)FMath::Clamp(In[14], 0, (int32)EArkFate::Count - 1);
	C.Spare = FMath::Clamp(In[15], 0, SpareMost); C.Shift = FMath::Clamp(In[16], -RanksEitherWay, RanksEitherWay);
	return C;
}

// ---- what is seen of her ------------------------------------------------------------------------------

namespace
{
	constexpr float ArkArrives = 18.f;
	constexpr double ArkSlide = 9.0e6;
	constexpr int32 ArkRibs = 28, ArkLampRows = 7, ArkLampsRound = 18;
	/** An engine shape (a metre across and a metre long, up its Z) laid along her, so wide and so long, its middle so far forward. */
	FTransform ArkAlong(double AtX, double RadiusCm, double LongCm) { return FTransform(FRotator(90.0, 0.0, 0.0), FVector(AtX, 0.0, 0.0), FVector(RadiusCm / 50.0, RadiusCm / 50.0, LongCm / 100.0)); }
}

AArk::AArk()
{
	// (After the ship has moved this frame: she is brought to where the ship is.)
	PrimaryActorTick.TickGroup = TG_DuringPhysics;
	Radius = 4000.f; TumbleRate = FRotator::ZeroRotator; MaxHealth = Health = 1000.f;
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Frame = CreateDefaultSubobject<USceneComponent>(TEXT("Frame"));
	Frame->SetupAttachment(Body); Frame->SetUsingAbsoluteScale(true); Frame->SetUsingAbsoluteRotation(true);
	Drum = CreateDefaultSubobject<USceneComponent>(TEXT("Drum")); Drum->SetupAttachment(Frame);
	Solid = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Solid"));
	Solid->SetupAttachment(Frame);
	Solid->InitCapsuleSize(DrumCm * 1.1f, LongCm * 0.5f);
	Solid->SetRelativeRotation(FRotator(90.0, 0.0, 0.0));
	Solid->SetCollisionObjectType(ECC_WorldDynamic);
	Solid->SetCollisionResponseToAllChannels(ECR_Block);
	Solid->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Solid->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Solid->SetGenerateOverlapEvents(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube")), Ball(TEXT("/Engine/BasicShapes/Sphere.Sphere")), Tube(TEXT("/Engine/BasicShapes/Cylinder.Cylinder")), Cone(TEXT("/Engine/BasicShapes/Cone.Cone"));
	auto Dress = [](UStaticMeshComponent* C, UStaticMesh* Mesh, USceneComponent* To, bool bShadow)
	{
		C->SetupAttachment(To); C->SetMobility(EComponentMobility::Movable); C->SetStaticMesh(Mesh);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetGenerateOverlapEvents(false); C->SetCastShadow(bShadow); C->bAffectDistanceFieldLighting = false;
	};
	auto Part = [this, &Dress](const TCHAR* Name, UStaticMesh* Mesh, USceneComponent* To, const FTransform& At, bool bAfter = false)
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Dress(C, Mesh, To, true); C->SetRelativeTransform(At); Hull.Add(C); if (bAfter) { After.Add(C); }
		return C;
	};
	// The drum, with a band round it at each end and two between; and the ribs along it.
	const double DrumFrom = -2.4e4, DrumTo = 4.6e4, DrumMid = 0.5 * (DrumFrom + DrumTo), DrumLong = DrumTo - DrumFrom;
	Part(TEXT("Shell"), Tube.Object, Drum, ArkAlong(DrumMid, DrumCm, DrumLong));
	static const TCHAR* BandNames[] = { TEXT("Band0"), TEXT("Band1"), TEXT("Band2"), TEXT("Band3") };
	for (int32 k = 0; k < 4; ++k) { Part(BandNames[k], Tube.Object, Drum, ArkAlong(FMath::Lerp(DrumFrom, DrumTo, k / 3.0), DrumCm * 1.045, 1500.0)); }
	Ribs = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Ribs")); Dress(Ribs, Cube.Object, Drum, true);
	Lamps = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Lamps")); Dress(Lamps, Cube.Object, Drum, false);
	Wall = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Wall")); Dress(Wall, Tube.Object, Drum, true);
	Wall->SetRelativeTransform(ArkAlong(DrumMid, DrumCm * 1.09, 2600.0)); Wall->SetVisibility(false);
	// What does not turn: a shield before her that has taken all there was to take, a spine through the middle, and the tanks, the wings
	// that let the heat go and the engine behind.
	Part(TEXT("Shield"), Tube.Object, Frame, ArkAlong(6.9e4, 3.0e4, 3600.0));
	Part(TEXT("Neck"), Cone.Object, Frame, FTransform(FRotator(90.0, 0.0, 0.0), FVector(6.1e4, 0.0, 0.0), FVector(320.0, 320.0, 120.0)));
	Part(TEXT("Spine"), Tube.Object, Frame, ArkAlong(0.0, 3600.0, 1.36e5));
	static const TCHAR* TankNames[] = { TEXT("Tank0"), TEXT("Tank1"), TEXT("Tank2"), TEXT("Tank3"), TEXT("Tank4"), TEXT("Tank5") };
	for (int32 k = 0; k < 6; ++k)
	{
		const double A = UE_DOUBLE_PI * 2.0 * k / 6.0;
		Part(TankNames[k], Ball.Object, Frame, FTransform(FRotator::ZeroRotator, FVector(-3.6e4, FMath::Cos(A) * 1.15e4, FMath::Sin(A) * 1.15e4), FVector(172.0)), true);
	}
	Part(TEXT("WingA"), Cube.Object, Frame, FTransform(FRotator(0.0, 0.0, 30.0), FVector(-5.4e4, 0.0, 0.0), FVector(150.0, 640.0, 3.0)), true);
	Part(TEXT("WingB"), Cube.Object, Frame, FTransform(FRotator(0.0, 0.0, 120.0), FVector(-5.4e4, 0.0, 0.0), FVector(150.0, 640.0, 3.0)), true);
	Part(TEXT("Engine"), Tube.Object, Frame, ArkAlong(-6.4e4, 6400.0, 1.1e4), true);
	Part(TEXT("Bell"), Cone.Object, Frame, FTransform(FRotator(-90.0, 0.0, 0.0), FVector(-7.3e4, 0.0, 0.0), FVector(250.0, 250.0, 150.0)), true)->SetRelativeRotation(FRotator(90.0, 0.0, 0.0));
	Fire = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Fire")); Dress(Fire, Tube.Object, Frame, false);
	Fire->SetRelativeTransform(ArkAlong(-8.06e4, 9000.0, 200.0));
}

FVector AArk::Berth(const AStarshipPawn& S) { return S.GetActorLocation() + S.GetActorRotation().RotateVector(FVector(4.2e5, 1.5e5, 0.22e5)); }

bool AArk::IsReady(const AStarshipPawn& S, double CmS)
{
	const bool bRound = S.Movement && S.Movement->bOrbitHold;
	return (bRound || !(S.Movement && S.Movement->Velocity.Size() > CmS)) && !(S.WarpDrive && S.WarpDrive->IsWarpEngaged()) && !(S.Movement && S.Movement->IsLow());
}

AArk* AArk::Spawn(UWorld* W, AStarshipPawn* InShip, EBurnedBy InCause, bool bBroken, int32 InMissionId)
{
	if (!W || !InShip || !IsReady(*InShip, 5.0e5)) { return nullptr; }
	const FTransform At(Berth(*InShip));
	AArk* A = W->SpawnActorDeferred<AArk>(AArk::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!A) { return nullptr; }
	A->MissionId = InMissionId; A->Ship = InShip; A->Cause = InCause; A->bGone = bBroken;
	A->FinishSpawning(At);
	if (UFloatingOriginComponent* Origin = ASlonkGameMode::FindFloatingOrigin(W)) { A->AddTickPrerequisiteComponent(Origin); }
	if (InShip->Movement) { InShip->Movement->OnTakenRound.AddUObject(A, &AArk::TakenRound); }
	A->Arrive(At.GetLocation());
	UE_LOG(LogTemp, Log, TEXT("Ark: the old ship is off the bow, for mission %d"), InMissionId);
	return A;
}

AArk* AArk::FindByMission(UWorld* World, int32 InMissionId)
{
	if (!World) { return nullptr; }
	for (TActorIterator<AArk> It(World); It; ++It) { if (It->MissionId == InMissionId) { return *It; } }
	return nullptr;
}

void AArk::BeginPlay()
{
	const TObjectPtr<UStaticMesh> Sphere = Body->GetStaticMesh();
	Super::BeginPlay();   // (which gives a target a rock's shape: this one is all in her parts)
	Body->SetStaticMesh(Sphere); Body->SetVisibility(false);
	auto Made = [this](const TCHAR* Path, const TCHAR* Name) -> UMaterialInstanceDynamic*
	{
		UMaterialInterface* M = SlonkMaterials::LoadOrFallback(TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(Path)), Name);
		return M ? UMaterialInstanceDynamic::Create(M, this) : nullptr;
	};
	// (Those who were told to hide have painted her.)
	const bool bBlack = Cause == EBurnedBy::Strangers;
	if (UMaterialInstanceDynamic* Skin = Made(SlonkMaterials::HullPath, TEXT("Hull")))
	{
		Skin->SetVectorParameterValue(TEXT("HullColor"), bBlack ? FLinearColor(0.018f, 0.018f, 0.02f) : FLinearColor(0.23f, 0.21f, 0.185f));
		for (UStaticMeshComponent* C : Hull) { C->SetMaterial(0, Skin); }
		Ribs->SetMaterial(0, Skin);
	}
	if (UMaterialInstanceDynamic* Newer = Made(SlonkMaterials::HullPath, TEXT("Hull"))) { Newer->SetVectorParameterValue(TEXT("HullColor"), FLinearColor(0.34f, 0.2f, 0.12f)); Wall->SetMaterial(0, Newer); }
	Wall->SetVisibility(Cause == EBurnedBy::War);
	LampMat = Made(SlonkMaterials::GlowPath, TEXT("ArkLamps")); FireMat = Made(SlonkMaterials::GlowPath, TEXT("ArkFire"));
	if (LampMat) { LampMat->SetVectorParameterValue(TEXT("GlowColor"), FLinearColor(1.f, 0.72f, 0.4f)); LampMat->SetScalarParameterValue(TEXT("Intensity"), 0.f); Lamps->SetMaterial(0, LampMat); }
	if (FireMat) { FireMat->SetVectorParameterValue(TEXT("GlowColor"), FLinearColor(1.f, 0.42f, 0.14f)); FireMat->SetScalarParameterValue(TEXT("Intensity"), 0.f); Fire->SetMaterial(0, FireMat); }
	const double DrumFrom = -2.4e4, DrumTo = 4.6e4;
	for (int32 k = 0; k < ArkRibs; ++k)
	{
		const double A = 2.0 * UE_DOUBLE_PI * k / ArkRibs; const FVector Out(0.0, FMath::Cos(A), FMath::Sin(A));
		Ribs->AddInstance(FTransform(FRotationMatrix::MakeFromXZ(FVector::ForwardVector, Out).ToQuat(), Out * (DrumCm + 300.0) + FVector(0.5 * (DrumFrom + DrumTo), 0.0, 0.0), FVector((DrumTo - DrumFrom) / 100.0, k % 7 == 0 ? 22.0 : 9.0, 14.0)));
	}
	// A window here and there, by her own reckoning of who is at home: about one in three; and none in the part a sick house has shut.
	FRandomStream R(9176 + (int32)Cause);
	for (int32 Row = 0; Row < ArkLampRows; ++Row)
	{
		for (int32 k = 0; k < ArkLampsRound; ++k)
		{
			const bool bLit = R.FRand() < 0.34f;
			if (!bLit || (Cause == EBurnedBy::Fever && k < ArkLampsRound / 3)) { continue; }
			const double A = 2.0 * UE_DOUBLE_PI * (k + 0.5 + 0.2 * R.FRandRange(-1.f, 1.f)) / ArkLampsRound; const FVector Out(0.0, FMath::Cos(A), FMath::Sin(A));
			Lamps->AddInstance(FTransform(FRotationMatrix::MakeFromXZ(FVector::ForwardVector, Out).ToQuat(), Out * (DrumCm + 60.0) + FVector(FMath::Lerp(DrumFrom, DrumTo, (Row + 0.5) / ArkLampRows) + R.FRandRange(-2500.f, 2500.f), 0.0, 0.0), FVector(R.FRandRange(24.f, 60.f), 11.0, 2.0)));
		}
	}
	if (bGone) { for (UStaticMeshComponent* C : After) { C->SetVisibility(false); } Fire->SetVisibility(false); }
}

void AArk::Arrive(const FVector& At)
{
	// The ship comes up to her, and she lies across the bow, a little from ahead.
	const AStarshipPawn* S = Ship.Get();
	const FVector To = S ? (S->GetActorLocation() - At).GetSafeNormal(UE_SMALL_NUMBER, FVector::BackwardVector) : FVector::BackwardVector;
	const FVector Up = S ? S->GetActorUpVector() : FVector::UpVector;
	const FVector Across = FVector::CrossProduct(Up, To).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
	Frame->SetWorldRotation(FRotationMatrix::MakeFromXZ((Across + 0.5 * To + 0.12 * Up).GetSafeNormal(), Up).ToQuat());
	OffShip = S ? At - S->GetActorLocation() : FVector::ZeroVector; bArriving = S != nullptr;
	ArriveAge = 0.f; Slid = -To * ArkSlide;
	SetActorLocation(At + Slid, false, nullptr, ETeleportType::TeleportPhysics);
}

void AArk::TakenRound(const AActor& World, const FQuat& Turn)
{
	// (Only with the ship: left lying somewhere by herself she is in nobody's orbit.)
	if (!Ship.IsValid() || FVector::DistSquared(Ship->GetActorLocation(), GetActorLocation()) > FMath::Square(1.0e7 + ArkSlide)) { return; }
	const FVector Centre = World.GetActorLocation();
	SetActorLocation(Centre + Turn.RotateVector(GetActorLocation() - Centre), false, nullptr, ETeleportType::TeleportPhysics);
	Frame->SetWorldRotation(Turn * Frame->GetComponentQuat());
	for (FVector* V : { &OffShip, &Slid }) { *V = Turn.RotateVector(*V); }
}

void AArk::Flare(bool bInGoes) { if (!bGone) { FlareAge = 0.f; bGoes = bInGoes; Waited = 0.f; } }

void AArk::End(EArkFate InFate)
{
	if (IsOver()) { return; }
	EndAge = 0.f; Fate = InFate; Waited = 0.f;
}

float AArk::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	const AStarshipPawn* S = Ship.Get();
	if (Refused <= 0.f && S && S->Systems) { Refused = 6.f; S->Systems->Report(EStation::Tactical, TEXT("There are people in her, Captain."), FLinearColor(1.f, 0.6f, 0.5f)); }
	return 0.f;
}

bool AArk::IsViewTaken() const
{
	const AStarshipPlayerController* PC = GetWorld() ? Cast<AStarshipPlayerController>(GetWorld()->GetFirstPlayerController()) : nullptr;
	const USlonkUIRoot* UI = PC ? PC->GetUIRoot() : nullptr;
	return UI && UI->IsMenuOpen() && Waited < 120.f;
}

void AArk::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	AStarshipPawn* S = Ship.Get();
	const UMissionSubsystem* Ms = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMissionSubsystem>() : nullptr;
	const FMission* M = Ms ? Ms->Find(MissionId) : nullptr;
	if (!M || !S) { Destroy(); return; }
	if (!IsOver() && M->State != EMissionState::Active) { End(EArkFate::Left); }
	const bool bWarp = S->WarpDrive && S->WarpDrive->IsWarpEngaged();
	const double Far = FVector::Dist(GetActorLocation(), S->GetActorLocation());
	if (Far > LostSightCm && (IsOver() || bWarp)) { Destroy(); return; }
	if (!IsOver() && !bArriving && Far > FarCm && IsReady(*S, RestCmS)) { Arrive(Berth(*S)); }
	ArriveAge += DeltaTime; Refused -= DeltaTime;
	if (bWarp || IsOver()) { bArriving = false; }
	if (bArriving)
	{
		SetActorLocation(S->GetActorLocation() + OffShip + Slid, false, nullptr, ETeleportType::TeleportPhysics);
		if (ArriveAge > ArkArrives && (IsReady(*S, RestCmS) || !IsReady(*S, 5.0e5))) { bArriving = false; }
	}
	{
		const float K = FMath::Clamp(1.f - ArriveAge / ArkArrives, 0.f, 1.f);
		const FVector Now = Slid.GetSafeNormal() * (ArkSlide * K * K * K);
		SetActorLocation(GetActorLocation() - Slid + Now, false, nullptr, ETeleportType::TeleportPhysics); Slid = Now;
	}
	Drum->AddRelativeRotation(FRotator(0.0, 0.0, TurnDegS * DeltaTime));
	// A beam gets a hold of her, and nothing comes of that: the ship's, or her shuttle's.
	BeamCooldown -= DeltaTime;
	for (TActorIterator<AStarshipPawn> It(GetWorld()); It; ++It)
	{
		if (!(It->TractorBeam && It->TractorBeam->IsBeamActive() && It->TractorBeam->Target == this)) { continue; }
		It->TractorBeam->Release();
		if (BeamCooldown <= 0.f && S->Systems) { BeamCooldown = 4.f; S->Systems->Report(EStation::Engineering, TEXT("The beam has a hold of her, Captain, and it is we who are moving. She is a mile long."), FLinearColor(1.f, 0.75f, 0.5f)); }
	}
	// (With the board open over the view, what there is to be seen of what was done from it is still to begin.)
	const bool bTaken = IsViewTaken(); if (bTaken) { Waited += DeltaTime; }
	if (FlareAge > 0.f || (FlareAge == 0.f && !bTaken)) { FlareAge += DeltaTime; }
	if (EndAge > 0.f || (EndAge == 0.f && !bTaken && FlareAge < 0.f)) { EndAge += DeltaTime; }
	float WantHot = Cause == EBurnedBy::Works && !bGone && !bOut && !IsOver() ? 14.f + 3.f * FMath::Sin(ArriveAge * 1.7f) : 0.f;
	if (FlareAge > 0.f)
	{
		WantHot = bGoes ? 260.f * FMath::Min(FlareAge / 2.f, 1.f) : 180.f * (1.f - FMath::SmoothStep(5.f, 8.f, FlareAge));
		if (bGoes && !bGone && FlareAge > 2.2f)
		{
			bGone = true;
			AExplosionEffect::SpawnExplosion(GetWorld(), Frame->GetComponentTransform().TransformPosition(FVector(-5.4e4, 0.0, 0.0)), 5.0e4f, 3.f);
			for (UStaticMeshComponent* C : After) { C->SetVisibility(false); }
			Fire->SetVisibility(false);
		}
		if (FlareAge > (bGoes ? 6.f : 8.5f)) { FlareAge = -1.f; }
	}
	if (EndAge > 0.f && Fate == EArkFate::Mended)
	{
		// She goes on as she came: hardly to be seen to move, and then well away.
		WantHot = 90.f * FMath::SmoothStep(3.f, 9.f, EndAge);
		if (EndAge > 6.f) { AddActorWorldOffset(Frame->GetForwardVector() * FMath::Min(FMath::Square(EndAge - 6.0) * 260.0, 3.0e6) * DeltaTime, false, nullptr, ETeleportType::TeleportPhysics); }
	}
	Hot = FMath::FInterpTo(Hot, WantHot, DeltaTime, 1.8f);
	Bright = FMath::FInterpTo(Bright, bDark ? 0.f : EndAge > 0.f && Fate != EArkFate::Left ? 90.f : 60.f, DeltaTime, bDark ? 5.f : 0.7f);
	if (LampMat) { LampMat->SetScalarParameterValue(TEXT("Intensity"), Bright); }
	if (FireMat) { FireMat->SetScalarParameterValue(TEXT("Intensity"), Hot); }
}
