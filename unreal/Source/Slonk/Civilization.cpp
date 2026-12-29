#include "Civilization.h"
#include "PlanetBody.h"
#include "StarSystem.h"

namespace
{
	/** An age from weights over Stone..Starfaring. */
	ETechAge PickAge(FRandomStream& R, const float (&W)[(int32)ETechAge::Count])
	{
		float Sum = 0.f;
		for (float X : W) { Sum += X; }
		float U = R.FRand() * Sum;
		for (int32 i = 0; i < (int32)ETechAge::Count; ++i)
		{
			if (U < W[i]) { return (ETechAge)i; }
			U -= W[i];
		}
		return ETechAge::Modern;
	}
}

FString FCivilization::AgeName() const
{
	switch (Age)
	{
	case ETechAge::Stone: return TEXT("stone-age");
	case ETechAge::Iron: return TEXT("iron-age");
	case ETechAge::Industrial: return TEXT("industrial");
	case ETechAge::Modern: return TEXT("modern");
	default: return TEXT("starfaring");
	}
}

FString FCivilization::BuildsHow() const
{
	if (!HasTowns() || bColonists || StreetGrid <= 0.f || (Massing == EMassing::Plain && Figure == ETownFigure::Square)) { return FString(); }
	FString How;
	switch (Massing)
	{
	case EMassing::Stacked: How = TEXT("cities stacked block on block and disc on disc, wider above than below"); break;
	case EMassing::Hanging: How = TEXT("cities hung from great frames, clear of the ground"); break;
	case EMassing::Buried: How = TEXT("cities dug into the ground, all turf and wells of storeys"); break;
	default: How = Figure == ETownFigure::Hex ? TEXT("cities of six-sided blocks") : Age == ETechAge::Industrial ? TEXT("brick towns, works and chimneys") : TEXT("cities of blocks and towers"); break;
	}
	if (Figure != ETownFigure::Square) { How += Figure == ETownFigure::Hex ? TEXT(", their streets a honeycomb") : TEXT(", their streets in rings about the heart"); }
	return How;
}

FString FCivilization::Describe() const
{
	if (bGlassed && !bInhabited)
	{
		FString Gone = FString::Printf(TEXT("Nobody now. The ruins of a %s people, their cities burned to glass some %d years ago"), *AgeName(), GoneYears);
		const FString Built = BuildsHow();
		if (!Built.IsEmpty()) { Gone += TEXT("; they had built ") + Built; }
		if (BodyScale >= 1.25f || BodyScale <= 0.8f) { Gone += FString::Printf(TEXT("; the doors still standing were made for a people %.1f times our height"), BodyScale); }
		return Gone;
	}
	if (!bInhabited) { return TEXT("No inhabitants"); }
	if (bColonists) { return TEXT("Federation colonists: modern towns on a street grid"); }
	FString Who;
	if (IsOrganic())
	{
		Who = Age == ETechAge::Starfaring ? TEXT("A starfaring people whose cities are grown, not built: living towers, shells and pods")
			: TEXT("A modern people who grow their towns: shells and pods along curving ways");
	}
	else
	{
		switch (Age)
		{
		case ETechAge::Stone: Who = TEXT("A stone-age people in hamlets of huts"); break;
		case ETechAge::Iron: Who = TEXT("An iron-age people in villages round a keep"); break;
		case ETechAge::Industrial: Who = TEXT("An industrial people: brick towns on a grid, works and chimneys"); break;
		case ETechAge::Modern: Who = TEXT("A modern people: blocks, towers and suburbs"); break;
		default: Who = TEXT("A starfaring people: spires and domes of white and glass"); break;
		}
		// (An alien way of building in place of ours, which the line above has.)
		const FString How = BuildsHow();
		if (!How.IsEmpty()) { Who = FString::Printf(TEXT("%s %s people: %s"), Age == ETechAge::Industrial ? TEXT("An") : TEXT("A"), *AgeName(), *How); }
	}
	if (BodyScale >= 1.25f || BodyScale <= 0.8f) { Who += FString::Printf(TEXT(", their doors made for a people %.1f times our height"), BodyScale); }
	if (CliffAffinity >= 0.5f) { Who += TEXT(", many of their towns built into the cliffs"); }
	else if (CliffAffinity >= 0.25f) { Who += TEXT(", some towns built into the cliffs"); }
	return Who;
}

FCivilization SlonkCivs::Make(ETechAge Age, float Organic, float CliffAffinity, bool bDesert, uint32 SeedHash)
{
	FCivilization C;
	C.bInhabited = true;
	C.Age = Age;
	// Only a people with power and materials science grows its buildings; earlier ones build with what they find.
	C.Organic = Age >= ETechAge::Modern ? FMath::Clamp(Organic, 0.f, 1.f) : 0.f;
	C.CliffAffinity = FMath::Clamp(CliffAffinity, 0.f, 1.f);
	C.WetMin = bDesert ? -1.f : 0.3f;
	switch (Age)
	{
	case ETechAge::Stone:
		// Hearths and campfires: a dim warm glow over each hamlet from afar, the fires themselves close to.
		C.Density = 0.35f; C.GroundLights = 0.8f; C.StreetGrid = 0.f; C.WindowLit = 0.35f; C.WindowGlow = 9.f;
		C.LightColor = FLinearColor(1.0f, 0.42f, 0.1f);		// firelight in the doorways: faint, but there
		C.ToneA = bDesert ? FLinearColor(0.58f, 0.40f, 0.27f) : FLinearColor(0.40f, 0.33f, 0.24f);
		C.ToneB = bDesert ? FLinearColor(0.70f, 0.52f, 0.36f) : FLinearColor(0.55f, 0.47f, 0.34f);
		break;
	case ETechAge::Iron:
		// Hearths, torches and lamps: a little brighter than the stone age's, still nothing like a city.
		C.Density = 0.6f; C.GroundLights = 1.5f; C.StreetGrid = 0.f; C.WindowLit = 0.4f; C.WindowGlow = 10.f;
		C.LightColor = FLinearColor(1.0f, 0.55f, 0.2f);		// oil lamps
		C.ToneA = bDesert ? FLinearColor(0.62f, 0.45f, 0.30f) : FLinearColor(0.48f, 0.46f, 0.42f);
		C.ToneB = bDesert ? FLinearColor(0.76f, 0.60f, 0.42f) : FLinearColor(0.66f, 0.62f, 0.55f);
		break;
	case ETechAge::Industrial:
		C.Density = 0.85f; C.GroundLights = 4.f; C.StreetGrid = 1.f; C.WindowLit = 0.45f; C.WindowGlow = 10.f;
		C.LightColor = FLinearColor(1.0f, 0.68f, 0.32f);		// sodium and gas
		C.ToneA = FLinearColor(0.42f, 0.20f, 0.14f); C.ToneB = FLinearColor(0.60f, 0.38f, 0.28f);		// brick
		break;
	case ETechAge::Modern:
		C.Density = 1.f; C.GroundLights = 6.f; C.StreetGrid = 1.f; C.WindowLit = 0.55f; C.WindowGlow = 12.f;
		C.LightColor = FLinearColor(1.0f, 0.8f, 0.5f);
		break;
	default:
		C.Density = 0.75f; C.GroundLights = 8.f; C.StreetGrid = 1.f; C.WindowLit = 0.5f; C.WindowGlow = 11.f;
		C.LightColor = FLinearColor(0.82f, 0.9f, 1.0f);
		C.ToneA = FLinearColor(0.78f, 0.80f, 0.84f); C.ToneB = FLinearColor(0.94f, 0.95f, 0.97f);		// white and glass
		break;
	}
	if (C.IsOrganic())
	{
		// Grown: no grid, a softer glow from orbit in a living light (teal, violet or green, from the seed), shells
		// of ivory and moss.
		static const FLinearColor Glows[3] = { FLinearColor(0.3f, 1.0f, 0.8f), FLinearColor(0.7f, 0.45f, 1.0f), FLinearColor(0.5f, 1.0f, 0.4f) };
		C.LightColor = Glows[SeedHash % 3];
		C.GroundLights = 3.f; C.StreetGrid = 0.f; C.WindowLit = 0.6f; C.WindowGlow = 10.f;
		C.Density *= 0.8f;
		C.ToneA = FLinearColor(0.82f, 0.78f, 0.66f); C.ToneB = FLinearColor(0.55f, 0.68f, 0.58f);
	}
	return C;
}

FString SlonkCivs::SpeciesName(FRandomStream& R)
{
	static const TCHAR* AfterVowel[] = { TEXT("n"), TEXT("ni"), TEXT("ri"), TEXT("th"), TEXT("ssi"), TEXT("x") };
	static const TCHAR* AfterConsonant[] = { TEXT("i"), TEXT("an"), TEXT("ari"), TEXT("ese"), TEXT("ar"), TEXT("ai") };
	TSet<FString> Scratch;
	FString Root = AStarSystem::GenerateWorldName(R, Scratch);
	Root.RemoveFromEnd(TEXT(" Prime"));
	if (Root.Len() > 7) { Root = Root.Left(R.RandRange(4, 6)); }
	const TCHAR Tail = FChar::ToLower(Root[Root.Len() - 1]);
	const bool bVowel = Tail == 'a' || Tail == 'e' || Tail == 'i' || Tail == 'o' || Tail == 'u';
	return Root + (bVowel ? AfterVowel[R.RandRange(0, UE_ARRAY_COUNT(AfterVowel) - 1)] : AfterConsonant[R.RandRange(0, UE_ARRAY_COUNT(AfterConsonant) - 1)]);
}

void SlonkCivs::Alienate(FCivilization& Civ, float Strangeness, uint32 SeedHash)
{
	if (!Civ.HasTowns() || Civ.bColonists || Strangeness <= 0.f) { return; }
	const float S = FMath::Min(Strangeness, 1.f);
	FRandomStream R((int32)(SeedHash * 61u + 23u));
	// Drawn in a fixed order, all of them, so each comes out the same whatever the others do.
	const float UMassing = R.FRand(), UWhich = R.FRand(), UFigure = R.FRand(), UHex = R.FRand(), UBody = R.FRand(), UFar = R.FRand();
	// Who lays out cities and builds them, builds them strangely: a village's huts and a grown town are as they were. (A chance
	// that begins a little way out and is three in four at the furthest.)
	if (Civ.StreetGrid > 0.f)
	{
		const float Odd = 0.75f * FMath::SmoothStep(0.1f, 0.8f, S);
		if (UMassing < Odd) { Civ.Massing = UWhich < 0.36f ? EMassing::Stacked : UWhich < 0.68f ? EMassing::Hanging : EMassing::Buried; }
		if (UFigure < 0.8f * Odd) { Civ.Figure = UHex < 0.55f ? ETownFigure::Hex : ETownFigure::Rings; }
	}
	// Their size, whatever their age: near ours for most, half our height or three times it at the furthest. As often small as
	// great, and by ratio, so that half is as far from us as twice.
	const float Reach = S * FMath::Pow(UFar, 0.7f);
	const float Size = UBody < 0.5f ? FMath::Pow(0.5f, Reach) : FMath::Pow(3.f, Reach);
	if (Size < 0.9f || Size > 1.12f) { Civ.BodyScale = Size; }
}

void SlonkCivs::Glass(FCivilization& Civ, int32 Years)
{
	Civ.bInhabited = false;
	Civ.bColonists = false;
	Civ.bGlassed = true;
	Civ.GoneYears = FMath::Max(Years, 1);
	Civ.GroundLights = 0.f;
	Civ.WindowLit = 0.f;
	Civ.WindowGlow = 0.f;
	// (None in the cliffs: the fire was meant for cities.)
	Civ.CliffAffinity = 0.f;
	// (Nobody is left to say what they were called.)
	Civ.Species.Empty();
}

void SlonkCivs::Perish(FCivilization& Civ, EPlanetArchetype Kind, float Strangeness, uint32 SeedHash)
{
	if (Civ.HasTowns() || Strangeness <= 0.f) { return; }
	float Most = 0.f;
	switch (Kind)
	{
	case EPlanetArchetype::Terrestrial: case EPlanetArchetype::Desert: case EPlanetArchetype::Ocean: Most = 0.125f; break;
	case EPlanetArchetype::Ice: Most = 0.05f; break;
	default: return;
	}
	FRandomStream R((int32)(SeedHash * 83u + 29u));
	// Drawn in a fixed order so each comes out the same whatever the others do.
	const float UGone = R.FRand(), UAge = R.FRand(), UYears = R.FRand();
	if (UGone >= Most * FMath::SmoothStep(0.1f, 0.6f, FMath::Min(Strangeness, 1.f))) { return; }
	// Far enough along to burn a world, or to be worth it to somebody else.
	Civ = Make(UAge < 0.6f ? ETechAge::Modern : ETechAge::Starfaring, 0.f, 0.f, Kind == EPlanetArchetype::Desert, SeedHash);
	// From a few lifetimes to ten thousand years, as often in one tenfold as in the next; to two figures, as a dating gives it.
	const double Years = 200.0 * FMath::Pow(50.0, (double)UYears), Unit = Years < 1000.0 ? 10.0 : 100.0;
	Glass(Civ, FMath::RoundToInt32(Years / Unit) * (int32)Unit);
}

bool SlonkCivs::ParseStyle(const FString& Word, FCivilization& InOut)
{
	const FString W = Word.ToLower();
	if (W == TEXT("stacked")) { InOut.Massing = EMassing::Stacked; return true; }
	if (W == TEXT("hanging")) { InOut.Massing = EMassing::Hanging; return true; }
	if (W == TEXT("buried")) { InOut.Massing = EMassing::Buried; return true; }
	if (W == TEXT("hex")) { InOut.Figure = ETownFigure::Hex; return true; }
	if (W == TEXT("rings")) { InOut.Figure = ETownFigure::Rings; return true; }
	if (W == TEXT("small")) { InOut.BodyScale = 0.6f; return true; }
	if (W == TEXT("big")) { InOut.BodyScale = 2.f; return true; }
	return false;
}

FCivilization SlonkCivs::Colonists()
{
	// On the open land of the grid they lay out, never into a cliff.
	FCivilization C = Make(ETechAge::Modern, 0.f, 0.f, false);
	C.bColonists = true;
	return C;
}

FCivilization SlonkCivs::Natives(EPlanetArchetype Kind, uint32 SeedHash, bool bLitByStyle)
{
	// A stream of its own, so nothing the style already rolls moves.
	FRandomStream R((int32)(SeedHash * 53u + 11u));
	float Chance = 0.f;
	float W[(int32)ETechAge::Count] = { 0.f, 0.f, 0.f, 0.f, 0.f };
	float Cliff = 0.f;
	const bool bDesert = Kind == EPlanetArchetype::Desert;
	switch (Kind)
	{
	case EPlanetArchetype::Terrestrial:
		// A world the style lit has an electric people; one it left dark is home to a people before electricity
		// half the time.
		if (bLitByStyle) { Chance = 1.f; W[2] = 0.25f; W[3] = 0.45f; W[4] = 0.30f; }
		else { Chance = 0.5f; W[0] = 0.5f; W[1] = 0.5f; }
		Cliff = R.FRand() < 0.25f ? 0.6f : 0.1f;
		break;
	case EPlanetArchetype::Desert:
		Chance = 0.4f; W[0] = 0.3f; W[1] = 0.35f; W[2] = 0.1f; W[3] = 0.1f; W[4] = 0.15f;
		Cliff = 0.85f;
		break;
	case EPlanetArchetype::Ocean:
		Chance = 0.35f; W[0] = 0.15f; W[1] = 0.25f; W[2] = 0.15f; W[3] = 0.2f; W[4] = 0.25f;
		Cliff = 0.15f;
		break;
	case EPlanetArchetype::Ice:
		Chance = 0.15f; W[1] = 0.4f; W[2] = 0.3f; W[4] = 0.3f;
		Cliff = 0.4f;
		break;
	default:
		return FCivilization();
	}
	// Drawn in a fixed order so each comes out the same whatever the others do.
	const float UInhabited = R.FRand(), UOrganic = R.FRand(), UOrganicAmount = R.FRand();
	if (UInhabited >= Chance) { return FCivilization(); }
	const ETechAge Age = PickAge(R, W);
	const float Organic = Age >= ETechAge::Modern && UOrganic < 0.35f ? 0.75f + 0.25f * UOrganicAmount : 0.f;
	// The later peoples of a desert keep to the cliffs less; a grown one grows into them.
	if (bDesert && Age >= ETechAge::Industrial) { Cliff = Organic > 0.5f ? 0.7f : 0.45f; }
	FCivilization C = Make(Age, Organic, Cliff, bDesert, SeedHash);
	// (Their name from a stream of its own too.)
	FRandomStream Name((int32)(SeedHash * 71u + 5u));
	C.Species = SpeciesName(Name);
	return C;
}
