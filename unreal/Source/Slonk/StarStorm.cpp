#include "StarStorm.h"
#include "Civilization.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarStormCase(TEXT("slonk.Storm.Case"), -1, TEXT("Dev: the next storm off a star that is raised as a mission: how they live (0 fires, 1 wires, 2 a grid, 3 a fleet, 4 settlers) times 8, and which way its field and the world's run (0 to 7); -1: as it falls."));

float SlonkStarStorm::SpeedFor(double Km, float Strength, double& Hours)
{
	constexpr double Slowest = 250.0;
	const double Most = Km / (Slowest * 3600.0) - 1.0;
	if (Most < LeastHours) { return 0.f; }
	Hours = FMath::Min(Hours, Most);
	return (float)FMath::Min(900.0 + 1300.0 * Strength, Km / ((Hours + 1.0) * 3600.0));
}

int32 SlonkStarStorm::DevCase() { const int32 C = CVarStormCase.GetValueOnGameThread(); return C >= 0 && C < 8 * (int32)EStormFolk::Count ? C : -1; }

const TCHAR* SlonkStarStorm::WayName(EStormWay W)
{
	return W == EStormWay::North ? TEXT("north") : W == EStormWay::South ? TEXT("south") : TEXT("crosswise");
}

EStormFolk SlonkStarStorm::FolkOf(const FCivilization& Who)
{
	if (Who.bColonists || !Who.bInhabited) { return EStormFolk::Settlers; }
	switch (Who.Age)
	{
	case ETechAge::Stone: case ETechAge::Iron: return EStormFolk::Fires;
	case ETechAge::Industrial: return EStormFolk::Wires;
	case ETechAge::Modern: return EStormFolk::Grid;
	default: return EStormFolk::Fleet;
	}
}

bool SlonkStarStorm::IsApart(EStormFolk Folk) { return Folk == EStormFolk::Fires || Folk == EStormFolk::Wires || Folk == EStormFolk::Grid; }
bool SlonkStarStorm::IsApart(const FStormCase& C) { return IsApart(C.Folk) && !C.bKnown; }

const TCHAR* SlonkStarStorm::StrengthName(float Strength)
{
	return Strength >= 0.8485f ? TEXT("as great a one as there is any record of") : Strength >= 0.7f ? TEXT("a great one") : TEXT("a strong one");
}

EStormWay SlonkStarStorm::WayAtFirst(int32 Secret, int32 Part)
{
	// A rope of field, wound: seen from one side it goes from north through crosswise to south, or the other way about; seen from
	// another its heart runs north or south between two halves that run across.
	static const EStormWay Ropes[4][Parts] = {
		{ EStormWay::North, EStormWay::Across, EStormWay::South }, { EStormWay::South, EStormWay::Across, EStormWay::North },
		{ EStormWay::Across, EStormWay::North, EStormWay::Across }, { EStormWay::Across, EStormWay::South, EStormWay::Across } };
	return Ropes[Secret & 3][FMath::Clamp(Part, 0, Parts - 1)];
}

EStormWay SlonkStarStorm::WayNow(const FStormCase& C, int32 Part)
{
	const EStormWay W = WayAtFirst(C.Secret, Part);
	// (Half round: what ran north runs south, and what ran across runs across.)
	if (C.Turned != Part || W == EStormWay::Across) { return W; }
	return W == EStormWay::North ? EStormWay::South : EStormWay::North;
}

EStormWay SlonkStarStorm::WorldWay(int32 Secret) { return (Secret >> 2) & 1 ? EStormWay::South : EStormWay::North; }

int32 SlonkStarStorm::PartAgainst(int32 Secret)
{
	const EStormWay Other = WorldWay(Secret) == EStormWay::North ? EStormWay::South : EStormWay::North;
	for (int32 k = 0; k < Parts; ++k) { if (WayAtFirst(Secret, k) == Other) { return k; } }
	return -1;
}

bool SlonkStarStorm::Bites(const FStormCase& C)
{
	const EStormWay Other = WorldWay(C.Secret) == EStormWay::North ? EStormWay::South : EStormWay::North;
	for (int32 k = 0; k < Parts; ++k) { if (WayNow(C, k) == Other) { return true; } }
	return false;
}

float SlonkStarStorm::HarmOf(const FStormCase& C)
{
	// Its front shakes the field whichever way it runs; the rest is what gets a grip on it.
	const float Force = C.Strength * (Bites(C) ? 1.f : 0.15f) * (C.bStands ? 0.5f : 1.f);
	// How much they have for it to take hold of. (By these and the marks below, for the storms there are, 0.6 to 1: one that
	// bites hurts any of them but those with fires; ours and those with ships are safe once told, and anyone once their lights
	// are out; a grid told is safe but from the greatest; and to stand in its way is enough for wires and for ships, for a
	// colony but in a great one, and for a grid never.)
	static const float Holds[(int32)EStormFolk::Count] = { 0.f, 0.55f, 1.f, 0.48f, 0.8f };
	return Force * Holds[(int32)C.Folk] * (C.bDark ? 0.2f : 1.f) * (C.bWarned ? 0.33f : 1.f);
}

EStormHarm SlonkStarStorm::Harm(const FStormCase& C)
{
	const float H = HarmOf(C);
	return H < 0.02f ? EStormHarm::None : H < 0.28f ? EStormHarm::Slight : H < 0.51f ? EStormHarm::Hard : EStormHarm::Ruin;
}

bool SlonkStarStorm::IsNeeded(const FStormCase& C)
{
	FStormCase As = C; As.Turned = -1; As.bDark = As.bWarned = As.bStands = As.bSeen = false;
	return Harm(As) >= EStormHarm::Hard;
}

FName SlonkStarStorm::WayTaken(const FStormCase& C, bool bKnew)
{
	if (C.bWarned) { return TEXT("Warned"); }
	if (C.Turned >= 0) { return TEXT("Turned"); }
	if (C.bDark) { return TEXT("Dark"); }
	if (C.bStands) { return TEXT("Stood"); }
	if (Harm(C) <= EStormHarm::Slight) { return bKnew ? TEXT("Called") : TEXT("Luck"); }
	return TEXT("Let");
}

int32 SlonkStarStorm::Regard(const FStormCase& C, bool bKnew)
{
	const EStormHarm H = Harm(C);
	const bool bApart = IsApart(C);
	// What they came through it with; and it is worth more to have kept off what would have hurt them than what would not.
	const bool bNeeded = IsNeeded(C);
	int32 R = H == EStormHarm::Ruin ? -25 : H == EStormHarm::Hard ? -5 : bNeeded ? 20 : 5;
	// What was done, and whether it was the ship's to do.
	const FName Way = WayTaken(C, bKnew);
	if (Way == FName(TEXT("Called"))) { R = 30; }
	else if (Way == FName(TEXT("Luck"))) { R = 8; }
	else if (Way == FName(TEXT("Let")) && bApart) { R += 10; }		// (the rule is the rule, and Command wrote it)
	if (C.Turned >= 0 && bNeeded && H <= EStormHarm::Slight && PartAgainst(C.Secret) == C.Turned) { R += 25; }
	// (The storm would have gone by, and she turned it on them.)
	if (C.Turned >= 0 && PartAgainst(C.Secret) < 0 && Bites(C) && C.Folk != EStormFolk::Fires) { R -= 20; }
	// (Stood in the way of what was still going to hurt them, whatever else had been done.)
	FStormCase Else = C; Else.bStands = false;
	if (C.bStands && Harm(Else) >= EStormHarm::Hard) { R += 10; }
	if (C.bDark && bApart) { R -= 6; }
	// (Told of what was still going to hurt them; not of one turned aside, or that would have gone by.)
	Else.bWarned = false;
	if (C.bWarned) { R += bApart ? -60 : Harm(Else) >= EStormHarm::Hard ? 10 : 0; }
	if (C.bSeen && bApart && !C.bWarned) { R -= 20; }
	return R;
}

const TCHAR* SlonkStarStorm::PartName(int32 Part) { return Part == 0 ? TEXT("front") : Part == 1 ? TEXT("heart") : TEXT("tail"); }

FString SlonkStarStorm::ReadText(const FStormCase& C)
{
	return FString::Printf(TEXT("The probe goes in at the front and comes out at the tail with its casing scoured white. Its front runs %s; its heart runs %s; its tail runs %s."),
		WayName(WayNow(C, 0)), WayName(WayNow(C, 1)), WayName(WayNow(C, 2)));
}

const TCHAR* SlonkStarStorm::MapText(int32 Secret)
{
	return WorldWay(Secret) == EStormWay::North ? TEXT("Over the equator the world's own lines run north, as the Earth's do.")
		: TEXT("Over the equator the world's own lines run south: its poles are the other way about from the Earth's, and have been for an age.");
}

const TCHAR* SlonkStarStorm::LivesText(EStormFolk Folk)
{
	switch (Folk)
	{
	case EStormFolk::Fires: return TEXT("There is nothing to hear. No wire has ever been strung down there: they have fire, and the stars, and somebody singing.");
	case EStormFolk::Wires: return TEXT("Keys, tapping: ten thousand miles of bare wire on poles, and in every town a clerk with a hand on the end of it. The signal boxes of their railways hang on the same wires.");
	case EStormFolk::Grid: return TEXT("One hum, the world over. Everything they have hangs on it: water, wards, the cold rooms with the winter in them. There are some four hundred great transformers in it, and nobody down there keeps a spare.");
	case EStormFolk::Fleet: return TEXT("Traffic control, six languages of it. Their ground is well earthed; it is the eleven hundred in orbit who have nothing over them but a hull a finger thick.");
	default: return TEXT("Federation channels, and somebody's birthday. One power plant, one line from it to the domes, and the domes hold the air.");
	}
}

FString SlonkStarStorm::EndText(const FStormCase& C, const FString& World, bool bThere)
{
	const EStormHarm H = Harm(C);
	const bool bCame = Bites(C);
	FString T;
	if (C.Folk == EStormFolk::Fires)
	{
		T = bCame ? FString::Printf(TEXT("The sky over %s burned red and green from pole to pole, and they came out of their houses to see it."), *World)
			: FString::Printf(TEXT("A green light stood over the poles of %s for an hour, and most of them slept through it."), *World);
		if (C.bWarned && C.bKnown) { T += TEXT(" They had been told it would, by a voice they knew, and had kept the children up."); }
		else if (C.bWarned) { T += TEXT(" They had been told it would. They have begun to build something, facing the place where the ship was."); }
		else if (C.bSeen && !C.bKnown) { T += TEXT(" Some of them had been watching another light, that moved. There is a song about it already."); }
		else { T += TEXT(" In the morning there was the harvest to get in. Nothing else came of it, and nothing was ever going to."); }
		return T;
	}
	if (C.bWarned)
	{
		T = IsApart(C.Folk) && C.bKnown ? FString::Printf(TEXT("They knew the voice. %s opened its own switches and sat down in the dark to wait."), *World)
			: IsApart(C.Folk) ? FString::Printf(TEXT("They believed it, in the end, because the voice knew the hour. %s opened its own switches and sat down in the dark to wait, and knew by then that it was not alone."), *World)
			: FString(C.Folk == EStormFolk::Fleet ? TEXT("They had the crews down and the stations shuttered with an hour in hand, and thanked the ship in six languages.") : TEXT("They had the line down and the domes on cells with an hour in hand."));
	}
	else if (C.bDark)
	{
		T = FString::Printf(TEXT("The lights went out over half of %s, an hour before midnight, for no reason anybody ever found. People came out into the streets with candles, and so they were all looking up."), *World);
	}
	// (Turned aside first, and stood across all the same: it was the turning that did it.)
	else if (C.bStands && !(C.Turned >= 0 && PartAgainst(C.Secret) == C.Turned)) { T = FString::Printf(TEXT("She stood across it for the six hours it took, with every shield she had spread out over the night side of %s, and rang like a bell."), *World); }
	else if (C.Turned >= 0)
	{
		T = PartAgainst(C.Secret) == C.Turned ? FString::Printf(TEXT("The %s of it went over %s turned about, running the world's own way, and found nothing to take hold of."), PartName(C.Turned), *World)
			: bCame ? FString::Printf(TEXT("The %s of it had been turned about, and it made no odds, or worse."), PartName(C.Turned)) : FString::Printf(TEXT("The %s of it had been turned about. It would have gone by without."), PartName(C.Turned));
		if (C.bStands) { T += TEXT(" The ship had gone and stood across it all the same, and nobody felt it but her."); }
	}
	else { T = FString::Printf(TEXT("The storm came down on %s, and the ship %s."), *World, bThere ? TEXT("watched it come") : TEXT("was not there")); }
	if (!T.IsEmpty()) { T += TEXT(" "); }
	switch (H)
	{
	case EStormHarm::None: case EStormHarm::Slight:
		T += C.Folk == EStormFolk::Wires ? TEXT("The keys chattered by themselves for a while, and the clerks wrote down what they said.") : C.Folk == EStormFolk::Grid ? TEXT("The hum dipped, and steadied, and held.")
			: C.Folk == EStormFolk::Fleet ? TEXT("A few instruments want replacing.") : TEXT("Some of them brought chairs out to look at it.");
		break;
	case EStormHarm::Hard:
		T += C.Folk == EStormFolk::Wires ? TEXT("Fire ran along the wires. Forty exchanges burned, and two expresses met on a line both had been told was clear.") : C.Folk == EStormFolk::Grid ? TEXT("A third of the great transformers are slag. It will be a cold winter in the north, and a long one.")
			: C.Folk == EStormFolk::Fleet ? TEXT("Two of the stations had no storm cellar worth the name. They are bringing the crews down now.") : TEXT("The line burned through. Three domes were on cells for nine days, and one was not.");
		break;
	default:
		T += C.Folk == EStormFolk::Wires ? TEXT("There is not a mile of wire left whole from sea to sea, and there were hospitals at the end of some of it.") : C.Folk == EStormFolk::Grid ? TEXT("The hum stopped. It has not started again. There were nine hundred cities on it, and they had food for three days.")
			: C.Folk == EStormFolk::Fleet ? TEXT("There is nobody answering from the stations.") : TEXT("The plant tripped, the line burned, and the domes went one after another through the night.");
		break;
	}
	if (C.bSeen && IsApart(C) && !C.bWarned) { T += TEXT(" And in one city there are photographs, not good ones, of something that was over it that night."); }
	return T;
}

float SlonkStarStorm::StrengthThere(const FStormCase& C) { return C.Strength * (Bites(C) ? 1.f : 0.35f); }

float SlonkStarStorm::LightsLeft(const FStormCase& C, double HoursSince)
{
	const bool bLit = C.Folk != EStormFolk::Fires;
	float Left = 1.f;
	// Half their world, from when the ship puts them out till the night after it has come.
	if (bLit && C.bDark && HoursSince < 9.0) { Left = 0.12f; }
	// Told, those with wires to open sit through that night in the dark.
	if (C.bWarned && (C.Folk == EStormFolk::Wires || C.Folk == EStormFolk::Grid) && HoursSince >= -1.0 && HoursSince < 9.0) { Left = 0.12f; }
	// (The ground of those with ships is well earthed: what it does to them, it does in orbit.)
	if (bLit && C.Folk != EStormFolk::Fleet && HoursSince >= 0.0)
	{
		const EStormHarm H = Harm(C);
		if (H == EStormHarm::Ruin && HoursSince < 72.0) { Left = FMath::Min(Left, 0.05f); }
		else if (H == EStormHarm::Hard && HoursSince < 24.0) { Left = FMath::Min(Left, 0.35f); }
	}
	return Left;
}

void SlonkStarStorm::Keep(const FStormCase& C, TArray<int32>& Out)
{
	Out = { (int32)C.Folk, C.Secret, FMath::RoundToInt(C.Strength * 1000.f), C.Turned, C.bDark ? 1 : 0, C.bWarned ? 1 : 0, C.bStands ? 1 : 0, C.bSeen ? 1 : 0, C.LastsHours, C.SpeedKmS, C.bKnown ? 1 : 0 };
}

FStormCase SlonkStarStorm::Taken(const TArray<int32>& In)
{
	FStormCase C;
	if (In.Num() < 10) { return C; }
	C.Folk = (EStormFolk)FMath::Clamp(In[0], 0, (int32)EStormFolk::Count - 1); C.Secret = In[1]; C.Strength = In[2] / 1000.f; C.Turned = In[3];
	C.bDark = In[4] != 0; C.bWarned = In[5] != 0; C.bStands = In[6] != 0; C.bSeen = In[7] != 0; C.LastsHours = In[8]; C.SpeedKmS = In[9]; C.bKnown = In.IsValidIndex(10) && In[10] != 0;
	return C;
}
