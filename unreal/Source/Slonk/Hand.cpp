#include "Hand.h"
#include "Civilization.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarHandKept(TEXT("slonk.Hand.Kept"), -1, TEXT("Dev: how those who burned the next world that is asked about keep the night of it (0 as a feast, 1 hidden, 2 mourned, 3 as a victory), or 4 for a world that was taken, and burned by none of them. -1: as it is."));

int32 SlonkHand::DevKept() { const int32 K = CVarHandKept.GetValueOnGameThread(); return K >= 0 && K <= (int32)EHandKept::Count ? K : -1; }

bool SlonkHand::Asks(EBurnedBy Cause) { return Cause == EBurnedBy::Strangers || Cause == EBurnedBy::Taken; }

// ---- what is written --------------------------------------------------------------------------------

namespace
{
	constexpr double DaysInOurs = 365.25;
	/** So near, they would hardly have had to wait for the light. */
	constexpr double LeastFar = 8.0;
	constexpr int32 FewestTheirs = 2;
	/** Too soon by this much is no matter of how anybody rounds. */
	constexpr double SoonerBy = SlonkHand::SureYears - 1.0;

	/** Whole years of theirs, that have gone by since so many of ours ago. */
	int32 CountOf(double YearsAgo, int32 YearTenths) { return FMath::Max(FMath::FloorToInt32(YearsAgo * DaysInOurs * 10.0 / YearTenths), 1); }

	int32 FirstToWrite(const TArray<FHandRow>& Rows, int32 Not)
	{
		int32 Best = INDEX_NONE;
		for (int32 i = 0; i < Rows.Num(); ++i) { if (i != Not && (Best == INDEX_NONE || Rows[i].YearsAgo() > Rows[Best].YearsAgo())) { Best = i; } }
		return Best;
	}
	double LatestBurned(const TArray<FHandRow>& Rows, int32 Not)
	{
		double Most = 0.0; for (int32 i = 0; i < Rows.Num(); ++i) { if (i != Not) { Most = FMath::Max(Most, Rows[i].Burned()); } }
		return Most;
	}
}

double SlonkHand::YearDays(double OrbitAu, double Suns)
{
	return DaysInOurs * FMath::Sqrt(FMath::Max(OrbitAu, 1.0e-3) * FMath::Max(OrbitAu, 1.0e-3) * FMath::Max(OrbitAu, 1.0e-3) / FMath::Max(Suns, 0.05));
}

FHandCase SlonkHand::Draw(const TArray<FHandWitness>& Near, EBurnedBy Cause, int32 ByTheGlass, uint32 Seed, const TSet<FString>& Not, TArray<FString>& OutWorlds)
{
	OutWorlds.Reset();
	FHandCase C; C.Cause = Cause;
	uint32 H = Seed * 2654435761u; H ^= H >> 15; H *= 0x85ebca6bu; H ^= H >> 13;
	FRandomStream R((int32)H);
	// The year that it was, somewhere in what the glass leaves open.
	const int32 Open = GlassUnit(ByTheGlass) * 2 / 5;
	C.Years = ByTheGlass + R.RandRange(-Open, Open);

	TArray<FHandWitness> Ours, Theirs;
	for (const FHandWitness& W : Near) { if (W.bOurs) { Ours.Add(W); } else if (W.Ly <= FarthestLy && W.YearDays > 0.0) { Theirs.Add(W); } }
	Theirs.StableSort([](const FHandWitness& A, const FHandWitness& B) { return A.Ly < B.Ly; });
	if (Theirs.Num() > MostTheirs) { Theirs.SetNum(MostTheirs); }
	if (Ours.Num() == 0 || Theirs.Num() < FewestTheirs) { return C; }
	if (Ours.Num() > MostRows - MostTheirs) { Ours.SetNum(MostRows - MostTheirs); }
	for (int32 i = Theirs.Num() - 1; i > 0; --i) { Theirs.Swap(i, R.RandRange(0, i)); }   // (the order that anybody has got round to them in)

	TArray<FHandWitness> All = Ours; All.Append(Theirs);
	auto RowOf = [&](const FHandWitness& W, double YearsAgo)
	{
		FHandRow Row; Row.Tenths = FMath::RoundToInt32(W.Ly * 10.0); Row.YearTenths = FMath::Max(FMath::RoundToInt32(W.YearDays * 10.0), 1);
		if (W.bOurs) { Row.YearTenths = 3653; }
		Row.Count = CountOf(YearsAgo, Row.YearTenths); Row.Age = (int32)W.Age; Row.bOurs = W.bOurs; return Row;
	};
	// Everybody saw it on the night that its light got to them.
	for (const FHandWitness& W : All) { C.Rows.Add(RowOf(W, C.Years - W.Ly)); }

	if (Cause == EBurnedBy::Strangers)
	{
		// But those who did it had it written down as soon as their ships were home, and those were faster than light is. By how good a
		// puzzle it makes: the first to have written of it is somebody else, who only lived nearer; or it is they, and it is too easy.
		TArray<TPair<int32, TArray<int32>>> Tier[2];
		for (int32 i = Ours.Num(); i < All.Num(); ++i)
		{
			if (All[i].Ly < LeastFar || Not.Contains(All[i].World)) { continue; }
			if (All[i].bMet && All[i].Age < ETechAge::Iron) { continue; }   // (they keep nothing but songs, and would have asked us about it)
			TArray<int32> Good[2];
			const FHandRow Saw = C.Rows[i];
			for (int32 Home = 1; Home < (int32)All[i].Ly; ++Home)
			{
				C.Rows[i] = RowOf(All[i], C.Years - Home);
				if (C.Rows[i].Burned() - LatestBurned(C.Rows, i) < SureYears) { continue; }
				const int32 First = FirstToWrite(C.Rows, i);
				Good[C.Rows.IsValidIndex(First) && C.Rows[First].YearsAgo() > C.Rows[i].YearsAgo() ? 0 : 1].Add(Home);
			}
			C.Rows[i] = Saw;
			for (int32 k = 0; k < 2; ++k) { if (Good[k].Num() > 0) { Tier[k].Emplace(i, Good[k]); } }
		}
		const auto& Best = Tier[0].Num() > 0 ? Tier[0] : Tier[1];
		if (Best.Num() == 0) { C.Rows.Reset(); return C; }
		const TPair<int32, TArray<int32>>& It = Best[R.RandRange(0, Best.Num() - 1)];
		C.Who = It.Key; C.Rows[C.Who] = RowOf(All[C.Who], C.Years - It.Value[R.RandRange(0, It.Value.Num() - 1)]);
	}
	// And one of them, where there are enough, was a lifetime late in looking up.
	if (Theirs.Num() >= 3)
	{
		const int32 First = FirstToWrite(C.Rows, C.Who);
		TArray<int32> Could; for (int32 i = Ours.Num(); i < All.Num(); ++i) { if (i != C.Who && i != First) { Could.Add(i); } }
		if (Could.Num() > 1) { const int32 Late = Could[R.RandRange(0, Could.Num() - 1)]; C.Rows[Late] = RowOf(All[Late], C.Years - All[Late].Ly - R.RandRange(20, 70)); }
	}
	// Ours are known; and one of the others has been read already, that is not the answer.
	const int32 Head = Ours.Num();
	if (C.Who == Head) { C.Rows.Swap(Head, Head + 1); All.Swap(Head, Head + 1); C.Who = Head + 1; }
	for (int32 i = 0; i <= Head; ++i) { C.Read |= 1 << i; }
	for (const FHandWitness& W : All) { OutWorlds.Add(W.World); }

	// How they keep it, as those can who are so far along. (To hide a thing takes a government. To answer a call takes something to
	// answer it with. A victory needs only kings, and somebody to carve it. And whoever has ships of their own, or has met us, has heard
	// of ships.)
	C.Why = (EHandWhy)R.RandRange(0, (int32)EHandWhy::Count - 1);
	if (C.Who == INDEX_NONE) { return C; }
	C.bMet = All[C.Who].bMet;
	const ETechAge Age = (ETechAge)C.Rows[C.Who].Age;
	TArray<EHandKept> May;
	if (!IsOpen(C)) { May.Add(EHandKept::Forgotten); }
	if (Age >= ETechAge::Industrial) { May.Add(EHandKept::Hidden); }
	if (Age >= (C.bMet ? ETechAge::Industrial : ETechAge::Modern)) { May.Add(EHandKept::Mourned); }
	if (Age >= ETechAge::Iron) { May.Add(EHandKept::Proud); }
	C.Kept = May[R.RandRange(0, May.Num() - 1)];
	return C;
}

double SlonkHand::TooSoon(const FHandCase& C, int32 Row)
{
	if (!C.Rows.IsValidIndex(Row)) { return 0.0; }
	double Most = -1.0; for (int32 i = 0; i < C.Rows.Num(); ++i) { if (i != Row && C.HasRead(i)) { Most = FMath::Max(Most, C.Rows[i].Burned()); } }
	return Most < 0.0 ? 0.0 : C.Rows[Row].Burned() - Most;
}

int32 SlonkHand::Found(const FHandCase& C)
{
	for (int32 i = 0; i < C.Rows.Num(); ++i) { if (C.HasRead(i) && TooSoon(C, i) >= SoonerBy) { return i; } }
	return INDEX_NONE;
}

int32 SlonkHand::Unread(const FHandCase& C)
{
	int32 N = 0; for (int32 i = 0; i < C.Rows.Num(); ++i) { N += C.HasRead(i) ? 0 : 1; }
	return N;
}

FString SlonkHand::RowText(const FHandCase& C, int32 Row, const FString& World)
{
	if (!C.Rows.IsValidIndex(Row)) { return FString(); }
	const FHandRow& W = C.Rows[Row];
	FString T = FString::Printf(TEXT("*%s*, "), *World);
	T += W.Tenths == 0 ? FString(TEXT("by the same sun as it. ")) : FString::Printf(TEXT("%.1f light-years from it. "), W.Ly());
	if (W.bOurs)
	{
		T += World == TEXT("Earth") ? TEXT("A court astronomer's note, of a guest star") : World == TEXT("Vulcan") ? TEXT("Cut in stone, with the hour: a star that had not been there") : TEXT("Cut in ice, and kept cold since: a star that had not been there");
		return T + FString::Printf(TEXT(", *%d years* ago."), W.YearsAgo());
	}
	static const TCHAR* Kept[] = { TEXT("Notches in a cave, one to a year, from the night of the star"), TEXT("A list of their kings, that begins with the night of the star"), TEXT("A printed almanac, that counts from the night of the star"),
		TEXT("An observatory's book, that counts from the night of the star"), TEXT("Their calendar itself, that begins with the night of the star") };
	T += Kept[FMath::Clamp(W.Age, 0, (int32)UE_ARRAY_COUNT(Kept) - 1)];
	T += C.bOurYears ? FString::Printf(TEXT(": *%d years* ago, in ours."), W.YearsAgo()) : FString::Printf(TEXT(": *%d of their years* ago. A year there is %.1f of our days."), W.Count, W.YearTenths / 10.0);
	if (C.HasBeen(Row) && Row != C.Who) { T += TEXT(" We have been there, and it was not they."); }
	return T;
}

// ---- those who did it ---------------------------------------------------------------------------------

bool SlonkHand::HasHuts(const FHandCase& C) { return C.Rows.IsValidIndex(C.Who) && C.Rows[C.Who].Age < (int32)ETechAge::Iron; }

bool SlonkHand::IsOpen(const FHandCase& C) { return C.bMet || (C.Rows.IsValidIndex(C.Who) && C.Rows[C.Who].Age >= (int32)ETechAge::Starfaring); }

FString SlonkHand::LookText(EHandKept Kept, bool bHuts)
{
	switch (Kept)
	{
	case EHandKept::Forgotten: return bHuts ? TEXT("There are fires on every hill, and by every fire a thing made of sticks and skins, with wings, for burning. The children have hold of the string.") : TEXT("There are lamps on every roof, and in every square a thing made of sticks and paper, with wings, for burning. The children have hold of the string.");
	case EHandKept::Hidden: return TEXT("There is one house, in the largest of their towns, that is on none of their maps. It has no windows. Those who guard it face inward.");
	case EHandKept::Mourned: return TEXT("In every town there is one place where nothing has been built. It is the size of a room, and paved with black glass, and there are always a few people standing at the edge of it.");
	default: return TEXT("There is a column in the largest square of every town, with a ring of little burned houses carved round the foot of it, and flowers.");
	}
}

FString SlonkHand::HearText(EHandKept Kept)
{
	switch (Kept)
	{
	case EHandKept::Forgotten: return TEXT("There is a song for the night. It is sung to children. There is a word in it that nobody who sings it knows the meaning of, and it is a word for a ship.");
	case EHandKept::Hidden: return TEXT("Once a year they are told that there is nothing to be seen in the sky tonight, and that everybody is to stay indoors. Nobody had asked.");
	case EHandKept::Mourned: return TEXT("On the night there is nothing to be heard from them at all, from dusk on. Then one voice reads a list, for most of an hour. It is a list of towns, and none of them is here.");
	default: return TEXT("There are drums for it, and there is a speech. It is the same speech every year, and they cheer in the same places.");
	}
}

EHandWay SlonkHand::SafeWay(EHandKept Kept)
{
	switch (Kept)
	{
	case EHandKept::Forgotten: return EHandWay::Among;
	case EHandKept::Hidden: return EHandWay::Papers;
	case EHandKept::Mourned: return EHandWay::Ask;
	default: return EHandWay::Guests;
	}
}

int32 SlonkHand::HurtBy(EHandKept Kept) { return Kept == EHandKept::Proud ? 3 : 0; }

FString SlonkHand::AskedText(const FHandCase& C)
{
	if (IsHarmed(C))
	{
		// (Those who have only kings, or steam, and have met nobody, have nothing to be called on.)
		const bool bNoCalls = C.Way == EHandWay::Ask && C.Kept != EHandKept::Forgotten && !C.bMet && C.Rows.IsValidIndex(C.Who) && C.Rows[C.Who].Age < (int32)ETechAge::Modern;
		return (bNoCalls ? TEXT("There is nothing down there to answer a call with. It is asked from low over the largest square, and it carries. ") : TEXT("")) + HarmText(C.Kept, C.Way);
	}
	switch (C.Kept)
	{
	case EHandKept::Forgotten: return TEXT("They sit among the children, and hear the song through. There is a very old woman who has the rest of it, that is not sung any more, and she is glad that somebody has asked.");
	case EHandKept::Hidden: return TEXT("It is in a box, in a room with no number, and it is all there, with the names of those who went.");
	case EHandKept::Mourned: return TEXT("For some time nobody answers. Then somebody says that they have been waiting to be asked for a very long time, and that it is all written down, and would we come and see. It is tonight, they say; and all over the world the lamps go out.");
	default: return TEXT("They are shown all of it. There is a room, with a rope across the door, and the rope is taken down for us.");
	}
}

FString SlonkHand::HarmText(EHandKept Kept, EHandWay Way)
{
	FString T;
	switch (Kept)
	{
	case EHandKept::Forgotten:
		T = Way == EHandWay::Papers ? TEXT("There is nothing written down, in any house that they go into. There is a child who has been let sit up late, and who sees them.") : Way == EHandWay::Guests ? TEXT("They come down out of the sky in their best, into the middle of a feast.") : TEXT("There is nobody there who has ever had a call.");
		return T + TEXT(" They had not known that there was anybody up here. By the morning there is a new verse to their song, and we are in it. Of the old ones, nobody will sing the last any more, or say what it had in it.");
	case EHandKept::Hidden:
		return Way == EHandWay::Among ? TEXT("They walk about for six hours, and hear nothing, and the same two people are behind them all the way. When they come by the house with no windows there is smoke coming out of it.")
			: Way == EHandWay::Guests ? TEXT("They are given a very good dinner. It takes five hours to be told nothing, and for all of that dinner there is smoke from a house with no windows.")
			: TEXT("They are very polite. It takes an hour to be told nothing, and for all of that hour there is smoke from a house with no windows.");
	case EHandKept::Mourned:
		T = Way == EHandWay::Among ? TEXT("They stand at the edge with everybody else, and are found out by not knowing the list.") : Way == EHandWay::Guests ? TEXT("They say that they have heard so much about it, and nobody says anything for a long time.") : TEXT("There was no lock on any of it.");
		return T + TEXT(" They would have shown it to anybody who had asked them, and in all that time nobody had; and this was not asking. It has been put away, and they do not say where.");
	default:
		T = Way == EHandWay::Ask ? TEXT("They are glad to be asked, and say to come down and hear it told. Those who go down ask what it was for, and that is not a thing that is asked.") : Way == EHandWay::Among ? TEXT("Somebody gives them something to drink to it with, and they are slow about it.") : TEXT("There is a guard on that room, and he had thought that it was an honour.");
		return T + TEXT(" There are stones, and then there is worse than stones. Three of ours are hurt in getting away, and the room is shut.");
	}
}

FString SlonkHand::WhyText(const FHandCase& C)
{
	if (C.Way == EHandWay::None) { return FString(); }
	if (!HasBook(C)) { return TEXT("Why it was done nobody can tell us now. What there was about that is gone, or shut away."); }
	switch (C.Why)
	{
	case EHandWhy::Fear: return TEXT("Why it was done is there as well. A ship was being built on that world, *a mile long*, and nobody here could think of a good reason for one. It was to be seen to before she was finished.");
	case EHandWhy::Answer: return TEXT("Why it was done is there as well. Something had come out of that part of the sky, a lifetime before, and burned a town of theirs. *This was the answer*. Nobody had gone to see whether it was the same people.");
	case EHandWhy::Mistake: return C.Kept == EHandKept::Forgotten ? TEXT("Why it was done is there as well. *Another world was meant*. The last verse is about a pilot, who had counted from the wrong side.") : TEXT("Why it was done is there as well. *Another world was meant*. There is a line in the margin, in another hand, that says that the pilot had counted from the wrong side.");
	default: return TEXT("Why it was done is there as well. *They wanted the place*. By the time that it was cool enough to stand on, they did not want it any more.");
	}
}

FString SlonkHand::ToldText(const FHandCase& C)
{
	// (There is no box to put it back in, nor a paper to be read out, where it was gone about wrongly.)
	const bool bHarmed = IsHarmed(C);
	if (bHarmed && C.Kept == EHandKept::Hidden) { return C.Word == EHandWord::All ? TEXT("All of them are told, on whatever they have to be told by. There is no paper to be shown to anybody, and those who lead them say that there never was one.") : C.Word == EHandWord::Few ? TEXT("Those who lead them are told what we know. They ask how much we want.") : TEXT("They are thanked for their time."); }
	if (bHarmed && C.Kept == EHandKept::Mourned && C.Word != EHandWord::All) { return TEXT("They are told that we are sorry, and that we are going."); }
	if (bHarmed && C.Kept == EHandKept::Proud) { return C.Word == EHandWord::All ? TEXT("They are shown what it looks like now, from up here, street by street. They throw things at it, up to about the fourth street.") : TEXT("Nothing else is said to them. They go on shouting up at us for some time."); }
	if (bHarmed && C.Kept == EHandKept::Forgotten && C.Word == EHandWord::None) { return TEXT("Nothing else is said to them. They have begun to ask the sky for things."); }
	switch (C.Kept)
	{
	case EHandKept::Forgotten:
		return C.Word == EHandWord::All ? TEXT("They hear all of it. Then somebody asks what the place was called, and there is nobody who can say.") : C.Word == EHandWord::Few ? TEXT("Those who keep the song are told. They say that they had wondered about that line.") : TEXT("They are thanked for the singing.");
	case EHandKept::Hidden:
		return C.Word == EHandWord::All ? TEXT("It is read out to all of them, from the first name to the last. It takes most of a day, and nobody goes away.") : C.Word == EHandWord::Few ? TEXT("Those who lead them are told that it has been read. They ask how much we want.") : TEXT("It is put back in its box, the way that it was lying.");
	case EHandKept::Mourned:
		return C.Word == EHandWord::All ? TEXT("They are told what is there now, and shown it. They ask whether they might keep the pictures.") : TEXT("They are told that it has been heard. They had not asked for anything else.");
	default:
		return C.Word == EHandWord::All ? TEXT("They are shown what it looks like now, street by street. The drums stop at about the fourth street.") : TEXT("They are thanked for the evening, and asked to be sure and come again.");
	}
}

// ---- what comes of it ---------------------------------------------------------------------------------

int32 SlonkHand::RegardNow(const FHandCase& C)
{
	switch (C.Fate)
	{
	case EHandFate::Open: case EHandFate::Missed: case EHandFate::Nobody: return 0;
	case EHandFate::Coded: return 25;
	case EHandFate::Warned: return 10;
	default: break;
	}
	if (C.Cause == EBurnedBy::Taken) { return 0; }
	if (C.Fate == EHandFate::Quiet) { return 0; }   // (nobody thanks her for what they have not been told, or blames her for it)
	int32 By = C.Fate == EHandFate::Left ? -5 : 25;
	if (IsHarmed(C)) { By -= C.Kept == EHandKept::Forgotten ? 25 : 15; }
	// (To tell a people from the sky what they are is the first of the things that she is not to do.)
	if (C.Word == EHandWord::All) { By -= C.Kept == EHandKept::Forgotten ? 10 : C.Kept == EHandKept::Hidden ? 5 : 0; }
	if (C.Word == EHandWord::Few && C.Kept == EHandKept::Forgotten) { By -= 5; }
	if (IsFirst(C) && C.Kept != EHandKept::Forgotten) { By -= 5; }   // (nor to be the first ship that anybody has heard of)
	return FMath::Max(By, -25);
}

int32 SlonkHand::RegardLater(const FHandCase& C)
{
	switch (C.Fate)
	{
	case EHandFate::Open: case EHandFate::Missed: return 0;
	case EHandFate::Nobody: return -15;
	case EHandFate::Coded: return C.bTraced ? 30 : 20;
	case EHandFate::Warned: return C.bTraced ? 15 : 10;
	default: break;
	}
	if (C.Cause == EBurnedBy::Taken) { return -20; }
	int32 By = 0;
	if (C.Word == EHandWord::All) { By += C.Kept == EHandKept::Forgotten ? -10 : C.Kept == EHandKept::Hidden && IsHarmed(C) ? 0 : 5; }   // (they have only our word for it)
	if (C.Word == EHandWord::Few) { By += C.Kept == EHandKept::Forgotten ? 5 : -5; }
	switch (C.Fate)
	{
	case EHandFate::Bring: By += !IsSorry(C) ? -10 : HasBook(C) && C.Why != EHandWhy::Want ? 20 : 5; break;
	case EHandFate::Amends: By += C.Place == EAshesFate::Let || C.Place == EAshesFate::Stripped ? 5 : 15; break;
	case EHandFate::Log: By += HasBook(C) ? 10 : 0; break;
	case EHandFate::Quiet: By += (C.Place == EAshesFate::Sealed ? -15 : -5) - (IsHarmed(C) ? 10 : 0); break;   // (and then how it was gone about comes out as well)
	default: By -= 5; break;
	}
	return By;
}

FString SlonkHand::WordText(const FHandCase& C, const FString& World, const FString& Site, const FString& Star, const FString& Seller)
{
	switch (C.Fate)
	{
	case EHandFate::Open: case EHandFate::Missed: return FString();
	case EHandFate::Nobody: return FString::Printf(TEXT("The %s has sold the answer, to four buyers. It was those of %s who burned %s. It was in the drawer with the rest."), *Seller, *World, *Site);
	case EHandFate::Coded: return FString::Printf(TEXT("Command has had it from hand to hand, and has asked that it not be talked about. There is a watch kept at %s now, by people who have been told what they are watching for."), *Star) + (C.bTraced ? TEXT(" They have been told how long they have. It is longer than anybody had feared.") : TEXT(""));
	case EHandFate::Warned: return FString::Printf(TEXT("All the way out to %s they have begun to put their lights out at night. Starfleet has had to answer for it to four governments that had never heard of Starfleet. Nobody has lit them again."), *Star);
	default: break;
	}
	if (C.Cause == EBurnedBy::Taken) { return FString::Printf(TEXT("A freighter that was bound for %s has not come in. There was nothing in anybody's log to say that she should not have gone."), *Star); }
	FString T;
	switch (C.Kept)
	{
	case EHandKept::Forgotten: T = C.Word == EHandWord::All ? TEXT("They do not keep the night any more. Nobody had told them to stop.") : IsHarmed(C) ? TEXT("They kept their night, and sang the new verse to it.") : C.Word == EHandWord::Few ? TEXT("They kept their night as they always had. There is one more line in the song.") : TEXT("They kept their night as they always had."); break;
	case EHandKept::Hidden: T = C.Word == EHandWord::All && IsHarmed(C) ? TEXT("About half of them believe it. Those who led them are leading them still.") : C.Word == EHandWord::Few && IsHarmed(C) ? TEXT("Those who lead them have sent to say that there was never any such house.") : C.Word == EHandWord::All ? TEXT("There are other people leading them now, and the paper is on the wall of every school.") : C.Word == EHandWord::Few ? TEXT("There has been a fire in a house that was on none of their maps. Those who lead them are sorry to say that nothing was saved.") : TEXT("They were told, as they are every year, that there was nothing to be seen in the sky."); break;
	case EHandKept::Mourned: T = C.Word == EHandWord::All ? TEXT("There was a longer list to be read, on their night. It has the streets in it now.") : TEXT("They kept their night, with the lamps out."); break;
	default: T = C.Word == EHandWord::All ? TEXT("There were no drums this year. The column is still there. Somebody has been leaving children's shoes at the foot of it.") : TEXT("They kept their night, with drums."); break;
	}
	if (C.Word == EHandWord::Unsaid) { T.Empty(); } else { T += TEXT(" "); }
	switch (C.Fate)
	{
	case EHandFate::Bring:
		T += TEXT("Those who got away have been told who it was. ");
		if (!HasBook(C)) { T += TEXT("They asked why, and nobody could say."); }
		else
		{
			switch (C.Why)
			{
			case EHandWhy::Fear: T += TEXT("They had not known that it was on account of their ship."); break;
			case EHandWhy::Answer: T += TEXT("They had never burned a town of anybody's. They have sent to say so, and were kind about it."); break;
			case EHandWhy::Mistake: T += C.Kept == EHandKept::Forgotten ? TEXT("They have been sent the last verse of it. One of them began to laugh, and could not stop.") : TEXT("They have read the line in the margin. One of them began to laugh, and could not stop."); break;
			default: T += TEXT("They asked what it had been wanted for, and nobody could tell them."); break;
			}
		}
		T += IsSorry(C) ? (HasBook(C) && C.Why == EHandWhy::Want ? TEXT(" Somebody has gone from the one people to the other, to say that they were sorry. The door was not opened; but it was not shut.") : TEXT(" Somebody has gone from the one people to the other, and has been let in."))
			: IsAware(C) ? TEXT(" Then they went to ask; and they were taken to see the column, and had the speech read to them.")
			: TEXT(" Then they went to ask; and those whom they asked did not know what they were being asked about.");
		return T;
	case EHandFate::Amends:
		return T + (C.Place == EAshesFate::Let || C.Place == EAshesFate::Stripped ? FString::Printf(TEXT("Starfleet has taken forty of them to %s, who had asked to go. There was not much left to look after. They are buying it back, a piece at a time."), *Site)
			: FString::Printf(TEXT("Starfleet has taken forty of them to %s, who had asked to go. They wanted nothing but brooms. They have begun at one end of a street."), *Site));
	case EHandFate::Log:
		return T + (HasBook(C) ? TEXT("Starfleet has all of it, with the reason, and has put it away for a hundred years.") : TEXT("Starfleet has a name and a date, and no reason. It would have liked to have the reason."));
	case EHandFate::Quiet:
		return T + (C.Place == EAshesFate::Sealed ? FString::Printf(TEXT("Starfleet's people at %s have bought the same calendars, and done the same sum. They ask what we had made of it, and when."), *Site) : FString(TEXT("Somebody at Starfleet has bought the same calendars, and done the same sum, and has seen that we were there.")));
	default:
		return T + TEXT("Starfleet has sent somebody else to ask them, and they have had time to think what to say.");
	}
}

const TCHAR* SlonkHand::FateName(EHandFate Fate)
{
	static const TCHAR* N[] = { TEXT("Open"), TEXT("Bring"), TEXT("Amends"), TEXT("Log"), TEXT("Quiet"), TEXT("Nobody"), TEXT("Left"), TEXT("Missed"), TEXT("Coded"), TEXT("Warned") };
	static_assert(UE_ARRAY_COUNT(N) == (int32)EHandFate::Count, "a name for each");
	return N[FMath::Clamp((int32)Fate, 0, (int32)EHandFate::Count - 1)];
}

// ---- kept ----------------------------------------------------------------------------------------------

namespace { constexpr int32 HandHead = 20, HandRow = 5; }

void SlonkHand::Keep(const FHandCase& C, TArray<int32>& Out)
{
	Out = { (int32)C.Cause, C.Years, C.Who, C.Read, C.Been, C.bOurYears ? 1 : 0, C.bWorked ? 1 : 0, (int32)C.Kept, (int32)C.Why, C.bLooked ? 1 : 0, C.bHeard ? 1 : 0, (int32)C.Way, (int32)C.Word, (int32)C.Fate, (int32)C.Place, (int32)C.Kin, C.Far, C.bTraced ? 1 : 0, C.bMet ? 1 : 0, C.Rows.Num() };
	for (const FHandRow& W : C.Rows) { Out.Append({ W.Tenths, W.YearTenths, W.Count, W.Age, W.bOurs ? 1 : 0 }); }
}

FHandCase SlonkHand::Taken(const TArray<int32>& In)
{
	FHandCase C;
	if (In.Num() < HandHead) { return C; }
	C.Cause = (EBurnedBy)FMath::Clamp(In[0], 0, (int32)EBurnedBy::Count - 1); C.Years = FMath::Max(In[1], 1);
	C.Read = In[3]; C.Been = In[4]; C.bOurYears = In[5] != 0; C.bWorked = In[6] != 0;
	C.Kept = (EHandKept)FMath::Clamp(In[7], 0, (int32)EHandKept::Count - 1); C.Why = (EHandWhy)FMath::Clamp(In[8], 0, (int32)EHandWhy::Count - 1);
	C.bLooked = In[9] != 0; C.bHeard = In[10] != 0;
	C.Way = (EHandWay)FMath::Clamp(In[11], 0, (int32)EHandWay::Count - 1); C.Word = (EHandWord)FMath::Clamp(In[12], 0, (int32)EHandWord::Count - 1);
	C.Fate = (EHandFate)FMath::Clamp(In[13], 0, (int32)EHandFate::Count - 1); C.Place = (EAshesFate)FMath::Clamp(In[14], 0, (int32)EAshesFate::Count - 1);
	C.Kin = (EArkFate)FMath::Clamp(In[15], 0, (int32)EArkFate::Count - 1); C.Far = In[16]; C.bTraced = In[17] != 0; C.bMet = In[18] != 0;
	const int32 N = FMath::Clamp(In[19], 0, FMath::Min(MostRows, (In.Num() - HandHead) / HandRow));
	for (int32 i = 0; i < N; ++i)
	{
		const int32 At = HandHead + i * HandRow; FHandRow& W = C.Rows.AddDefaulted_GetRef();
		W.Tenths = FMath::Max(In[At], 0); W.YearTenths = FMath::Max(In[At + 1], 1); W.Count = FMath::Max(In[At + 2], 0); W.Age = In[At + 3]; W.bOurs = In[At + 4] != 0;
	}
	C.Who = C.Rows.IsValidIndex(In[2]) ? In[2] : INDEX_NONE;
	return C;
}
