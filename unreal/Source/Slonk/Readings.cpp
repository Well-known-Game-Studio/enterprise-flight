#include "Readings.h"
#include "VesselDesign.h"

namespace SlonkReadings
{
	using SlonkPowers::EPower;

	namespace Detail
	{
		/** Two numbers well stirred: of neighbours nothing is alike. */
		static uint32 Stir(int32 A, int32 B)
		{
			uint32 H = (uint32)A * 0x9E3779B1u ^ ((uint32)B * 0x85EBCA77u + 0x27D4EB2Fu); H ^= H >> 15; H *= 0x85EBCA77u; H ^= H >> 13; H *= 0xC2B2AE3Du; return H ^ (H >> 16);
		}
		/** 0 to 1, by what it is for: one draw more anywhere changes none of the others. */
		static float Roll(int32 Seed, int32 For) { return float(Stir(Seed, For) % 100003u) / 100003.f; }
		static int32 Die(int32 Seed, int32 For, int32 Sides) { return FMath::Min((int32)(Roll(Seed, For) * Sides), Sides - 1); }
		template<int32 N> static FString One(const TCHAR* const (&Of)[N], int32 Seed, int32 For) { return Of[Die(Seed, For, N)]; }

		/** Each people's own, in the order that their probes are listed in, two to a people. */
		static const EPower Makers[] = { EPower::Klingon, EPower::Romulan, EPower::Orion, EPower::Andorian, EPower::Vulcan, EPower::Tellarite };
		static const TCHAR* const Designs[] = { TEXT("scout probe"), TEXT("sentry"), TEXT("glider"), TEXT("watcher"), TEXT("salvage probe"), TEXT("prospector"), TEXT("lance probe"), TEXT("arc probe"), TEXT("meridian probe"), TEXT("observatory"), TEXT("inspector"), TEXT("coring probe") };
		static const TCHAR* const Senders[] = { TEXT("Tereshkova"), TEXT("Nansen"), TEXT("Halley"), TEXT("Amundsen"), TEXT("Kon-Tiki"), TEXT("Ibn Battuta"), TEXT("Beagle"), TEXT("Sacagawea"), TEXT("Zheng He"), TEXT("Fram") };
		static const TCHAR* const Lost[] = { TEXT("Franklin Strait"), TEXT("Lagrange"), TEXT("Merian"), TEXT("Ross Sea"), TEXT("Humboldt"), TEXT("Somerville") };
		static const TCHAR* Adjective(EPower P) { switch (P) { case EPower::Klingon: return TEXT("Klingon"); case EPower::Romulan: return TEXT("Romulan"); case EPower::Orion: return TEXT("Orion"); case EPower::Andorian: return TEXT("Andorian"); case EPower::Vulcan: return TEXT("Vulcan"); case EPower::Tellarite: return TEXT("Tellarite"); default: return TEXT("Federation"); } }
		static const TCHAR* An(EPower P) { return P == EPower::Orion || P == EPower::Andorian ? TEXT("An") : TEXT("A"); }

		/** The ships that are found dead: most of them nobody's pride. */
		static EStarshipClass Hull(int32 Seed)
		{
			using C = EStarshipClass;
			static const C Of[] = { C::Freighter, C::Freighter, C::Freighter, C::Freighter, C::Miranda, C::OrionMerchant, C::OrionMerchant, C::OrionPirate, C::D7, C::RomulanScout, C::AndorianPatrol, C::TellariteFreighter, C::TellariteFreighter, C::TellariteTug, C::VulcanSurvey };
			return Of[Die(Seed, 31, UE_ARRAY_COUNT(Of))];
		}

		/** What is left to go by, and how it is told. */
		static const TCHAR* Evidence(ECause C, int32 Which)
		{
			static const TCHAR* Of[][2] = {
				{ TEXT("One side of her is burned black, and the other is as it was"), TEXT("Her log ends in the week of a great flare") },
				{ TEXT("She's open from within, where the core was"), TEXT("The core was thrown clear, too late") },
				{ TEXT("Holes in a row along her side, all of one width"), TEXT("Her own guns have been fired, and not for long") },
				{ TEXT("The airlock has been cut from outside"), TEXT("The holds are empty, and swept") },
				{ TEXT("Something went in at her bow and out by her stern"), TEXT("There is rock in her, all the way through") },
				{ TEXT("Every boat is gone"), TEXT("There's nothing wrong with her that the cold didn't do") } };
			return Of[FMath::Clamp((int32)C, 0, (int32)ECause::Count - 1)][Which & 1];
		}
		static const TCHAR* Verdict(ECause C)
		{
			static const TCHAR* Of[] = { TEXT("a storm off the star caught her"), TEXT("her reactor went"), TEXT("somebody shot her to pieces"), TEXT("she was boarded and emptied"), TEXT("a rock went through her"), TEXT("nobody can say what became of her people") };
			return Of[FMath::Clamp((int32)C, 0, (int32)ECause::Count - 1)];
		}
		static FString Ago(int32 Years) { return Years == 1 ? FString(TEXT("a year ago")) : FString::Printf(TEXT("%d years ago"), Years); }
	}
	using namespace Detail;

	FThing Make(EKind Kind, int32 Seed, const FVector& Ly)
	{
		FThing T; T.Kind = Kind; T.Seed = Seed;
		FRandomStream R(Seed * 31 + 5); T.Dir = R.VRand(); T.Dir.Z *= 0.5; T.Dir = T.Dir.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector); T.Up = R.FRandRange(0.25f, 1.4f);
		const int32 Number = 100 + Die(Seed, 3, 900);
		switch (Kind)
		{
		case EKind::LostProbe:
			T.Whose = EPower::Starfleet; T.Design = 1 + Die(Seed, 11, 2); T.Years = 4 + Die(Seed, 12, 46); T.bWhole = Roll(Seed, 13) < 0.65f; T.Name = FString::Printf(TEXT("Probe %d"), Number); break;
		case EKind::SpyProbe:
		{
			// (In an empire's space it is mostly theirs who look.)
			const EPower Holds = SlonkPowers::Holder(Ly); static const float Share[] = { 0.24f, 0.44f, 0.6f, 0.74f, 0.87f, 1.f }; int32 Who = 0; const float P = Roll(Seed, 21); while (Who < 5 && P > Share[Who]) { ++Who; }
			if (Holds != EPower::None && Roll(Seed, 22) < 0.65f) { for (int32 i = 0; i < 6; ++i) { if (Makers[i] == Holds) { Who = i; } } }
			T.Whose = Makers[Who]; T.Design = Who * 2 + Die(Seed, 23, 2); T.Years = 1 + Die(Seed, 24, 3); T.Name = FString::Printf(TEXT("%s %s %d"), Adjective(T.Whose), Designs[T.Design], Number); break;
		}
		case EKind::Wreck:
		{
			T.Class = Hull(Seed); T.Whose = SlonkPowers::Of(T.Class); T.Years = 1 + Die(Seed, 32, 60); T.Cause = (ECause)Die(Seed, 33, (int32)ECause::Count); T.Up += 0.3;
			T.Name = SlonkPowers::ShipName(T.Class, Seed); if (T.Name.IsEmpty()) { T.Name = One(Lost, Seed, 34); } break;
		}
		case EKind::Rock: T.RadiusCm = FMath::Lerp(1.5e5, 9.0e5, (double)FMath::Square(Roll(Seed, 41))); T.Up += 0.8; T.Name = FString::Printf(TEXT("Rock %d"), Number); break;
		case EKind::Ground: T.Up = 0.0; break;
		default: break;
		}
		return T;
	}

	TArray<FThing> At(const FString& Star, int32 SystemSeed, TConstArrayView<FWorld> Worlds, const FVector& Ly, int32 Season)
	{
		TArray<FThing> Out; if (Worlds.Num() == 0) { return Out; }
		auto Put = [&](EKind Kind, int32 W, int32 Seed, const FString& When)
		{
			FThing T = Make(Kind, Seed, Ly); T.World = W; T.Key = FString::Printf(TEXT("%s:%d:%d%s"), *Star, SystemSeed, W, *When);
			// (No two of one name at one star: the log would take them for one.)
			if (!Out.ContainsByPredicate([&T](const FThing& X) { return !T.Name.IsEmpty() && X.Name == T.Name; })) { Out.Add(MoveTemp(T)); }
		};
		// (A few of each, however many worlds there are: of a dozen none is worth a word. Which worlds have them goes by the roll.)
		auto SeedAt = [SystemSeed](int32 W) { return (int32)(Stir(SystemSeed, W + 1000) & 0x3fffffffu); };
		auto NowAt = [&SeedAt, Season](int32 W) { return (int32)(Stir(SeedAt(W), Season + 2000) & 0x3fffffffu); };
		auto Some = [&Worlds](int32 Most, TFunctionRef<int32(int32)> Of, TFunctionRef<bool(int32, int32)> Is)
		{
			TArray<int32> Have; for (int32 W = 0; W < Worlds.Num(); ++W) { if (Is(W, Of(W))) { Have.Add(W); } }
			Have.Sort([&Of](int32 A, int32 B) { const float a = Roll(Of(A), 3), b = Roll(Of(B), 3); return a != b ? a < b : A < B; }); if (Have.Num() > Most) { Have.SetNum(Most); } return Have;
		};
		auto IsWatched = [&Worlds](int32 W, int32 Seed) { return Roll(Seed, 1) < (Worlds[W].bPeople || Worlds[W].bStation ? 0.4f : 0.05f); };
		// What has been there for years, and stays till somebody takes it away. (Before what comes and goes, or that would have a say in it.)
		for (const int32 W : Some(MostLasting, SeedAt, [](int32, int32 Seed) { return Roll(Seed, 1) < 0.27f; })) { const int32 Seed = SeedAt(W); const float P = Roll(Seed, 2); Put(P < 0.38f ? EKind::LostProbe : P < 0.7f ? EKind::Wreck : EKind::Rock, W, Seed, TEXT("")); }
		if (!Out.ContainsByPredicate([](const FThing& T) { return T.Kind == EKind::LostProbe || T.Kind == EKind::Wreck || T.Kind == EKind::Rock; }))
		{
			const int32 Seed = FMath::Abs(SystemSeed * 53 + 29); Put(Seed % 2 ? EKind::LostProbe : EKind::Wreck, Seed % Worlds.Num(), Seed, TEXT(":a"));
		}
		for (int32 W = 0; W < Worlds.Num(); ++W) { if (Worlds[W].bGround && Worlds[W].bLandmarks) { Put(EKind::Ground, W, SeedAt(W) + 1, TEXT(":g")); } }
		// And what comes and goes: whoever there is anybody to watch is watched, now and then; and not everything that is seen is there.
		for (const int32 W : Some(MostSpies, NowAt, IsWatched)) { Put(EKind::SpyProbe, W, NowAt(W), FString::Printf(TEXT(":s%d"), Season)); }
		for (const int32 W : Some(MostGhosts, NowAt, [&IsWatched](int32 W, int32 Seed) { return !IsWatched(W, Seed) && Roll(Seed, 2) < 0.06f; })) { Put(EKind::Ghost, W, NowAt(W), FString::Printf(TEXT(":s%d"), Season)); }
		return Out;
	}

	FString Hint(const FThing& T)
	{
		static const TCHAR* const Probes[] = { TEXT("metal, no bigger than a shuttle, and no power"), TEXT("something small and cold, in an orbit that somebody chose") };
		static const TCHAR* const Spies[] = { TEXT("a carrier wave, very low, and it stops when I listen for it"), TEXT("something small that would rather not be seen") };
		static const TCHAR* const Hulls[] = { TEXT("metal, a good deal of it, and as cold as space"), TEXT("a hull, by the size of it, and nothing running") };
		static const TCHAR* const Rocks[] = { TEXT("a mass that has no business there"), TEXT("something big and dark, in nobody's tables") };
		static const TCHAR* const Lands[] = { TEXT("a shape on the ground that is too regular"), TEXT("something on the ground that throws the wrong shadow") };
		static const TCHAR* const Ghosts[] = { TEXT("something that comes and goes"), TEXT("an echo, and I can't say of what") };
		switch (T.Kind)
		{
		case EKind::LostProbe: return One(Probes, T.Seed, 51);
		case EKind::SpyProbe: return One(Spies, T.Seed, 51);
		case EKind::Wreck: return One(Hulls, T.Seed, 51);
		case EKind::Rock: return One(Rocks, T.Seed, 51);
		case EKind::Ground: return One(Lands, T.Seed, 51);
		default: return One(Ghosts, T.Seed, 51);
		}
	}

	FString NameOf(const FThing& T)
	{
		switch (T.Kind)
		{
		case EKind::Wreck: return FString::Printf(TEXT("Wreck of the %s"), *T.Name);
		case EKind::Ground: return T.Name.IsEmpty() ? FString(TEXT("Something on the ground")) : T.Name;
		case EKind::Ghost: return TEXT("Sensor ghost");
		default: return T.Name;
		}
	}

	FString MadeOut(const FThing& T, const FString& World)
	{
		switch (T.Kind)
		{
		case EKind::LostProbe:
			return FString::Printf(TEXT("It's one of ours, Captain: %s, sent out by the %s %s. It hasn't been heard from since. We could read its memory from here, or beam it aboard."), *T.Name, *One(Senders, T.Seed, 14), *Ago(T.Years));
		case EKind::SpyProbe:
			return ActOf(T) == EAct::Answers ? FString::Printf(TEXT("%s %s %s, Captain, and it's working. It has its instruments on %s, and makes no secret of it."), An(T.Whose), Adjective(T.Whose), Designs[T.Design % 12], *World)
				: FString::Printf(TEXT("%s %s %s, Captain. It's watching %s, and it doesn't know that we've seen it. It will if we scan it openly."), An(T.Whose), Adjective(T.Whose), Designs[T.Design % 12], *World);
		case EKind::Wreck:
			return FString::Printf(TEXT("It's a ship, Captain, or it was: the %s. She's been dead for %d %s. By the look of her, %s."), *T.Name, T.Years, T.Years == 1 ? TEXT("year") : TEXT("years"), Verdict(T.Cause));
		case EKind::Rock:
			return FString::Printf(TEXT("A rock, Captain, %.0f kilometres across, and nobody has ever put it on a chart. It has no name. Whoever finds one may give it one."), FMath::Max(T.RadiusCm * 2.0e-5, 1.0));
		case EKind::Ground:
			return FString::Printf(TEXT("%s, Captain, down on %s. That's worth going to see."), *NameOf(T), *World);
		default:
		{
			static const TCHAR* const Of[] = { TEXT("It's nothing, Captain. Our own echo, off the top of the air."), TEXT("There's nothing there, Captain. A knot in the solar wind, and it's come undone."), TEXT("I'm sorry, Captain. It was a fault in the array, and I've found it.") };
			return One(Of, T.Seed, 52);
		}
		}
	}

	TArray<FString> Facts(const FThing& T, const FString& World, bool bOpen)
	{
		TArray<FString> F;
		switch (T.Kind)
		{
		case EKind::LostProbe:
			F.Add(T.Design == 2 ? TEXT("Starfleet long-range science probe") : TEXT("Starfleet planetary survey probe")); F.Add(FString::Printf(TEXT("Sent by the %s, %s"), *One(Senders, T.Seed, 14), *Ago(T.Years)));
			F.Add(T.bWhole ? TEXT("Cells dead, memory whole") : TEXT("Cells dead, memory damaged")); break;
		case EKind::SpyProbe:
			F.Add(FString::Printf(TEXT("%s %s"), Adjective(T.Whose), Designs[T.Design % 12])); F.Add(FString::Printf(TEXT("Watching %s"), *World)); F.Add(FString::Printf(TEXT("There for about %d %s"), T.Years * 3, TEXT("months")));
			// (What is inside it is not to be had without its knowing.)
			if (bOpen) { const EAct A = ActOf(T); F.Add(A == EAct::Blows ? TEXT("Carries a charge, for itself") : A == EAct::Runs ? TEXT("Fuelled, and ready to go") : A == EAct::Hides ? TEXT("Has a cloak") : A == EAct::Calls ? TEXT("Has a transmitter for somebody near") : TEXT("Carries its maker's name for all to read")); }
			break;
		case EKind::Wreck:
			F.Add(FString::Printf(TEXT("%s ship, lost %s"), Adjective(T.Whose), *Ago(T.Years))); F.Add(Evidence(T.Cause, 0)); F.Add(Evidence(T.Cause, 1)); F.Add(FString::Printf(TEXT("Most likely %s"), Verdict(T.Cause))); break;
		case EKind::Rock:
		{
			static const TCHAR* const Of[] = { TEXT("Nickel and iron"), TEXT("Ice over rock"), TEXT("Carbon, black as a coal hole"), TEXT("Rubble, held together by nothing much"), TEXT("Rock, with a trace of dilithium") };
			F.Add(FString::Printf(TEXT("%.0f km across"), FMath::Max(T.RadiusCm * 2.0e-5, 1.0))); F.Add(One(Of, T.Seed, 42)); F.Add(TEXT("On no chart")); break;
		}
		case EKind::Ground: F.Add(NameOf(T)); F.Add(FString::Printf(TEXT("On %s"), *World)); break;
		default: break;
		}
		return F;
	}

	int32 PointsFor(EKind Kind) { switch (Kind) { case EKind::LostProbe: return 40; case EKind::SpyProbe: return 70; case EKind::Wreck: return 60; case EKind::Rock: return 50; case EKind::Ground: return 90; default: return 0; } }

	EAct ActOf(const FThing& T)
	{
		switch (T.Whose)
		{
		case EPower::Klingon: return T.Design % 2 ? EAct::Blows : EAct::Runs;
		case EPower::Romulan: return EAct::Hides;
		case EPower::Orion: return EAct::Calls;
		default: return EAct::Answers;
		}
	}

	float SecondsTo(EAct Act) { switch (Act) { case EAct::Runs: return 8.f; case EAct::Blows: return 20.f; case EAct::Hides: return 9.f; case EAct::Calls: return 15.f; default: return 2.f; } }

	FString Alarm(const FThing& T)
	{
		switch (ActOf(T))
		{
		case EAct::Runs: return TEXT("It knows, Captain. It's warming its engine.");
		case EAct::Blows: return TEXT("It knows, Captain, and there's something building up inside it. I'd not be near it in twenty seconds.");
		case EAct::Hides: return TEXT("It knows, Captain. I'm losing the edges of it: it has a cloak.");
		case EAct::Calls: return TEXT("It knows, Captain, and it's telling somebody.");
		default:
			return T.Whose == EPower::Tellarite ? TEXT("It's answering, Captain. It says that it was here first, and asks who is in charge of us.")
				: T.Whose == EPower::Andorian ? TEXT("It's answering, Captain. The Imperial Guard's, on a survey, and we're to keep our hands off it.")
				: TEXT("It's answering, Captain. It gives its number, and the address of the academy that sent it. Anybody may read it out.");
		}
	}

	FOutcome Taken(const FThing& T, const FString& World, bool bKnew)
	{
		FOutcome O;
		if (T.Kind == EKind::LostProbe)
		{
			O.Points = 60; O.Starfleet = 4;
			O.Text = FString::Printf(TEXT("%s is aboard, after %d years. %s"), *T.Name, T.Years, T.bWhole ? TEXT("There isn't a mark on it. Whoever built it would like to know.") : TEXT("The memory is burned, but there's enough in the rest of it to say what burned it."));
		}
		else if (ActOf(T) == EAct::Answers)
		{
			// (It had its maker's name on it, and we took it all the same.)
			O.Points = 50; O.Starfleet = -4; O.Owners = -0.15f; O.Text = FString::Printf(TEXT("We have the %s probe aboard, Captain. It's still telling us whose it is."), Adjective(T.Whose));
		}
		else
		{
			O.Points = 140; O.Starfleet = 8; O.Owners = bKnew ? -0.1f : 0.f;
			O.Text = FString::Printf(TEXT("We have it, Captain. It's been counting ships at %s, and everything it sent home is still in it.%s"), *World, bKnew ? TEXT(" They'll know who took it.") : TEXT(" They'll think it failed."));
		}
		return O;
	}

	FOutcome Read(const FThing& T, const FString& World, const FString& Elsewhere)
	{
		FOutcome O;
		if (T.Kind == EKind::LostProbe)
		{
			O.Points = T.bWhole ? 90 : 25; O.Starfleet = T.bWhole ? 3 : 1;
			O.Text = T.bWhole ? FString::Printf(TEXT("It's all there, Captain: %d months of %s, till the cells ran down.%s"), 2 + T.Seed % 30, *World, Elsewhere.IsEmpty() ? TEXT("") : *(TEXT(" And ") + Elsewhere))
				: FString(TEXT("There's not much left of it, Captain. A few days, and then noise."));
		}
		else
		{
			O.Points = 70; O.Owners = 0.02f; O.Text = FString::Printf(TEXT("They've been thorough, Captain. There's more about %s in this than in our own library."), *World);
		}
		return O;
	}

	FOutcome Told(const FThing& T, const FString& World)
	{
		FOutcome O; const bool bOurs = T.Whose == EPower::Starfleet; O.Points = 20; O.Starfleet = bOurs ? 5 : 2; O.Owners = bOurs ? 0.f : 0.08f;
		O.Text = bOurs ? FString::Printf(TEXT("Word of the %s has gone to Starfleet, Captain. There'll be somebody who's waited %d %s for it."), *T.Name, T.Years, T.Years == 1 ? TEXT("year") : TEXT("years"))
			: FString::Printf(TEXT("We've told %s where the %s lies, Captain. They didn't say much. They did say thank you."), *SlonkPowers::PowerName(T.Whose), *T.Name);
		return O;
	}

	FVector InSight(const FVector& Dir, const FVector& From)
	{
		// (Seventy degrees round is over the horizon of nothing that is any way up.)
		const FVector D = Dir.GetSafeNormal(UE_SMALL_NUMBER, From), F = From.GetSafeNormal(UE_SMALL_NUMBER, D); constexpr double Most = 55.0; const double Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(D, F), -1.0, 1.0)));
		if (Off <= Most) { return D; }
		const FVector Axis = FVector::CrossProduct(F, D).GetSafeNormal(UE_SMALL_NUMBER, FVector::CrossProduct(F, FMath::Abs(F.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal());
		return F.RotateAngleAxis(Most, Axis);
	}
}
