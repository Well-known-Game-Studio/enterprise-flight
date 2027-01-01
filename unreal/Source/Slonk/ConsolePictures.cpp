// Slonk - what the bridge's consoles show.
#include "ConsolePictures.h"
#include "PictureParts.h"
#include "ContactWatch.h"
#include "ScienceScannerComponent.h"
#include "ShipSectors.h"
#include "ShipSystemsComponent.h"
#include "SpaceVessel.h"
#include "StarshipMovementComponent.h"
#include "StarshipWeaponsComponent.h"

namespace SlonkConsole::Draws
{
	using namespace SlonkCorner;
	using namespace SlonkCorner::PictureDetail;
	using namespace SlonkCorner::PictureDetail::Pictures;

	/** The head of a console: an elbow, its name, and the ship's condition at the far end. At red alert the whole of it is red. */
	constexpr float Head = 24.f;
	static void HeadOf(FOkudaInk& Pen, const AStarshipPawn& Us, const FVector2f& Size, const TCHAR* Title, const FLinearColor& Its)
	{
		const EAlertState Is = Us.Systems ? Us.Systems->GetAlert() : EAlertState::Green; const bool bRed = Is == EAlertState::Red; const float Beat = bRed && Pen.bMoves ? 0.55f + 0.45f * (float)FMath::Abs(FMath::Sin(Pen.Now * 2.4)) : 1.f;
		const FLinearColor C = bRed ? FMath::Lerp(Black, Red, Beat) : Its; Pen.Box(4.f, 4.f, 30.f, 14.f, C, 7.f); Pen.Box(19.f, 4.f, 20.f, 14.f, C); const float X = 46.f + Pen.Say(Title, 46.f, 11.f, 11.f, bRed ? Alarm : Its);
		const FString Word = Is == EAlertState::Red ? TEXT("Red alert") : Is == EAlertState::Yellow ? TEXT("Yellow alert") : TEXT("Condition green"); const float Wide = Pen.Say(Word, Size.X - 24.f, 11.f, Mid, bRed ? Alarm : Is == EAlertState::Yellow ? Gold : Green, ESide::Right);
		Pen.Box(X + 7.f, 9.f, Size.X - 24.f - Wide - 7.f - (X + 7.f), 4.f, FMath::Lerp(Black, C, 0.75f)); Pen.Box(Size.X - 18.f, 4.f, 14.f, 14.f, C, 7.f); Pen.Box(Size.X - 18.f, 4.f, 7.f, 14.f, C);
	}

	/** So much of a text in lines so broad; what there is no line for ends in dots. */
	static void Wrap(const FOkudaInk& Pen, const FString& Text, float Type, float Room, int32 Most, TArray<FString>& Out)
	{
		TArray<FString> Words; Text.ParseIntoArray(Words, TEXT(" ")); int32 At = 0;
		while (At < Words.Num() && Out.Num() < Most)
		{
			FString Line; const bool bLast = Out.Num() == Most - 1;
			while (At < Words.Num()) { const FString Next = Line.IsEmpty() ? Words[At] : Line + TEXT(" ") + Words[At]; if (!Line.IsEmpty() && Pen.Measure(Next + (bLast && At + 1 < Words.Num() ? TEXT("...") : TEXT("")), Type, false, false).X > Room) { break; } Line = Next; ++At; }
			Out.Add(bLast && At < Words.Num() ? Line + TEXT("...") : Line);
		}
	}

	/** The latest from some of the stations (a bit for each), the newest at the top; older ones are dimmer. Over it, who is at the first of them (one station: whose console it is). */
	static void LatestFrom(FOkudaInk& Pen, const AStarshipPawn& Us, uint32 Stations, int32 Whose, float X, float Y, float Wide, float High)
	{
		Pen.Box(X, Y, Wide, 0.8f, Rule); const UShipSystemsComponent* Sys = Us.Systems; if (!Sys) { return; }
		const FOfficer* const Who = Whose < 0 ? nullptr : Sys->GetOfficers().FindByPredicate([Whose](const FOfficer& O) { return (int32)O.Station == Whose; }); const FString Mine = Who ? Who->Speaker() : FString();
		if (Who)
		{
			Pen.Say(Who->Speaker(), X, Y + 11.f, Mid, Who->OnDuty() ? Peach : Gold, ESide::Left, Wide - 96.f, true, false); Pen.Say(Who->OnDuty() ? TEXT("has the station") : TEXT("stands in"), X + Wide, Y + 11.f, Small, Dim, ESide::Right, 90.f, false, false); Y += 15.f; High -= 15.f;
		}
		const TArray<FBridgeLogEntry>& Log = Sys->GetLog(); const float Time = Us.GetWorld() ? Us.GetWorld()->GetTimeSeconds() : 0.f; constexpr float Step = 12.5f; float At = Y + 10.f; bool bAny = false;
		for (int32 i = Log.Num() - 1; i >= 0 && At < Y + High; --i)
		{
			const FBridgeLogEntry& E = Log[i]; if (Stations != MAX_uint32 && !(Stations & (1u << (uint32)E.Station))) { continue; }
			const FString Said = E.Speaker == Mine ? E.Text : E.Speaker + TEXT(": ") + E.Text;   // (somebody else's words: another station's, or whoever had this one then)
			TArray<FString> Lines; Wrap(Pen, Said, Small, Wide - 34.f, FMath::Clamp(FMath::FloorToInt32((Y + High - At) / Step) + 1, 1, 3), Lines); const float Age = FMath::Max(Time - E.Time, 0.f); const float A = Age < 8.f ? 1.f : bAny ? 0.55f : 0.8f; bAny = true;
			Pen.Say(Age < 10.f ? FString(TEXT("now")) : Age < 60.f ? FString::Printf(TEXT("%d s"), FMath::FloorToInt32(Age / 10.f) * 10) : Age < 3600.f ? FString::Printf(TEXT("%.0f min"), FMath::FloorToFloat(Age / 60.f)) : FString::Printf(TEXT("%.0f h"), FMath::FloorToFloat(Age / 3600.f)), X, At, 7.f, Clear(Dim, A), ESide::Left, 30.f, false, false);
			for (const FString& L : Lines) { if (At >= Y + High) { break; } Pen.Say(L, X + 34.f, At, Small, Clear(E.Color, A), ESide::Left, Wide - 34.f, false, false); At += Step; } At += 2.f;
		}
		if (!bAny) { Pen.Say(TEXT("Nothing to report"), X, At, Small, Dim, ESide::Left, Wide, false, false); }
	}

	/** So many lamps, in rows: each of them one of something. */
	static void Lamps(FOkudaInk& Pen, float X, float Y, int32 Across, float Pitch, TConstArrayView<TPair<int32, FLinearColor>> Of)
	{
		int32 i = 0; for (const TPair<int32, FLinearColor>& Some : Of) { for (int32 k = 0; k < Some.Key; ++k, ++i) { Pen.Box(X + (i % Across) * Pitch, Y + (i / Across) * Pitch, Pitch * 0.68f, Pitch * 0.68f, Some.Value); } }
	}

	// ---- Weapons: the banks, the tubes and the magazine, and how far off everybody is that they could be for

	static void Weapons(FOkudaInk& Pen, AStarshipPawn& Us)
	{
		const UStarshipWeaponsComponent* Arms = Us.Weapons; if (!Arms) { Pen.Say(TEXT("She carries no weapons"), 8.f, 16.f, Mid, Dim, ESide::Left, 0.f, false, false); return; }
		const float Guns = Arms->GetPhaserEnergy(); const bool bFires = Arms->IsFiringPhasers(); Pen.Dial(V2(58.f, 56.f), 46.f, Guns, Guns < 0.2f ? Alarm : bFires ? Orange : Gold, TEXT("Phasers"), FString::FromInt(FMath::RoundToInt(Guns * 100.f)));
		if (bFires) { Pen.Say(TEXT("Firing"), 58.f, 80.f, Small, Orange, ESide::Middle); }
		const int32 Tubes = Arms->GetNumTubes(); const float Pitch = 78.f / FMath::Max(Tubes, 2);
		for (int32 t = 0; t < Tubes; ++t)
		{
			const float Y = 16.f + t * Pitch, High = FMath::Min(Pitch - 8.f, 26.f), Full = Arms->GetTubeReadiness(t); const bool bReady = Full >= 1.f; Pen.Frame(124.f, Y, 150.f, High, Clear(Sky, 0.8f), High * 0.5f, 1.1f); Pen.Box(127.f, Y + 3.f, 144.f * FMath::Clamp(Full, 0.06f, 1.f), High - 6.f, bReady ? Salmon : Clear(Gold, 0.7f), (High - 6.f) * 0.5f);
			Pen.Say(FString::Printf(TEXT("Tube %d"), t + 1), 281.f, Y + High * 0.5f - 6.f, Small, Dim); Pen.Say(bReady ? TEXT("Ready") : TEXT("Loading"), 281.f, Y + High * 0.5f + 6.f, Small, bReady ? Salmon : Gold);
		}
		// The magazine: a lamp for every torpedo that she carries.
		if (!Arms->bUnlimitedTorpedoes && Us.Systems)
		{
			const int32 Most = FMath::Clamp(Us.Systems->GetStores().TorpedoCapacity, 0, 192), Has = FMath::Clamp(Arms->TorpedoesCarried, 0, Most); const int32 Across = 48; const float P = 328.f / Across;
			const TPair<int32, FLinearColor> Of[2] = { { Has, Has * 4 < Most ? Gold : Sky }, { Most - Has, Hex(0x14233F) } }; Lamps(Pen, 8.f, 116.f, Across, P, Of); Pen.Say(FString::Printf(TEXT("%d of %d torpedoes"), Has, Us.Systems->GetStores().TorpedoCapacity), 8.f, 116.f + FMath::DivideAndRoundUp(Most, Across) * P + 7.f, Small, Dim, ESide::Left, 0.f, false, false);
		}
		// How far off they are, each mark ten times as far as the last, and how far the beams reach.
		const float X0 = 8.f, X1 = 336.f, Y = 200.f; const double From = 1.0e5, To = 1.0e9; auto Along = [&](double Cm) { return FarOut(Cm, From, To, X0, X1); };
		Pen.Box(X0, Y - 20.f, Along(Arms->PhaserRange) - X0, 34.f, Clear(Gold, 0.13f)); Pen.Box(Along(Arms->PhaserRange), Y - 20.f, 1.f, 34.f, Gold); Pen.Say(TEXT("Phasers reach"), Along(Arms->PhaserRange) - 4.f, Y - 13.f, 7.f, Clear(Gold, 0.8f), ESide::Right);
		Pen.Box(X0, Y + 14.f, X1 - X0, 1.f, Clear(Sky, 0.8f)); int32 k = 0; for (double Km = 1.0; Km <= 10000.0; Km *= 10.0, ++k) { const float X = Along(Km * 1.0e5); Pen.Box(FMath::Min(X, X1 - 1.f), Y + 11.f, 1.f, 7.f, Clear(Sky, 0.8f)); Pen.Say(SlonkWatch::SayRange(Km * 1.0e5), X, Y + 25.f, 7.f, Dim, k == 0 ? ESide::Left : Km >= 10000.0 ? ESide::Right : ESide::Middle, 0.f, false, false); }
		const AActor* On = Arms->LockedTarget.Get();
		for (const FSeen& Who : SeenAbout(Us)) { if (Who.bTrace || Who.A == On) { continue; } const float X = Along(Who.Far); Pen.Box(X - 1.5f, Y - 2.f, 3.f, 14.f, Who.bFoe ? Alarm : Periwinkle); }
		if (On && StillSeen(Us, *On) && UContactWatchComponent::Has(&Us, On)) { const double Far = FarFrom(Us, On); const float X = Along(Far); Pen.Head(V2(X, Y + 6.f), 180.f, Orange, 7.f); const FString Who = Brief(First(UContactWatchComponent::Label(&Us, On))) + TEXT(", ") + SlonkWatch::SayRange(Far); const float Half = Pen.Measure(Who, Mid, true, false).X * 0.5f + 2.f; Pen.Say(Who, FMath::Clamp(X, X0 + Half, FMath::Max(X1 - Half, X0 + Half)), Y - 28.f, Mid, Orange, ESide::Middle, X1 - X0, true, false); }
	}

	// ---- The air, the decks and the people

	static void Environment(FOkudaInk& Pen, AStarshipPawn& Us)
	{
		const UShipSystemsComponent* Sys = Us.Systems; if (!Sys) { return; }
		// The decks: what is hurt of them, where it is.
		const FHullDrawing& Hull = Us.IsShuttle() ? FHullDrawing::ShuttleProfile() : FHullDrawing::Profile(); const V2 At(172.f, 50.f); const float Len = 318.f, L = FMath::Max(Us.GetShipLengthCm(), 1.f); Pen.Ship(Hull, At, Len, false, Sky, Hex(0x0F2A50), 1.f, true); FString Worst; float Most = 0.05f;
		for (const FCompartment& C : Sys->GetCompartments())
		{
			if (C.Damage <= 0.03f) { continue; } const V2 P = FOkudaInk::OnShip(At, Len, false, V2((float)(C.Center.X / L), (float)(C.Center.Z / L))); const float Beat = Pen.bMoves ? 0.75f + 0.25f * (float)FMath::Sin(Pen.Now * 5.0) : 1.f;
			Pen.Glow(P, 9.f + 14.f * C.Damage, Clear(C.Damage > 0.5f ? Alarm : Gold, 0.9f * Beat)); Pen.Dot(P, 4.f, C.Damage > 0.5f ? Alarm : Gold); if (C.Damage > Most) { Most = C.Damage; Worst = C.Name; }
		}
		Pen.Say(Worst.IsEmpty() ? FString(TEXT("No damage between the decks")) : TEXT("Worst: ") + Worst, 8.f, 102.f, Small, Worst.IsEmpty() ? Dim : Most > 0.5f ? Alarm : Gold, ESide::Left, 328.f, false, false);
		// Everybody aboard, a lamp each: fit, hurt, in danger, lost.
		const FShipCrew& Crew = Sys->GetCrew(); const int32 Lost = FMath::RoundToInt32(Crew.Dead), Bad = FMath::RoundToInt32(Crew.Critical), Hurt = FMath::RoundToInt32(Crew.Injured), Fit = FMath::Max(Crew.Complement - Lost - Bad - Hurt, 0);
		const TPair<int32, FLinearColor> Of[4] = { { Bad, Alarm }, { Hurt, Gold }, { Fit, Hex(0x3E7FC4) }, { Lost, Hex(0x2A2233) } }; constexpr int32 Across = 63; constexpr float P = 328.f / Across; Lamps(Pen, 8.f, 113.f, Across, P, Of);
		const float Y = 113.f + FMath::DivideAndRoundUp(FMath::Max(Crew.Complement, 1), Across) * P + 8.f; Pen.Say(FString::Printf(TEXT("%d fit for duty"), Fit), 8.f, Y, Small, Sky, ESide::Left, 0.f, false, false); FString Others; auto Add = [&](int32 N, const TCHAR* What) { if (N) { Others += (Others.IsEmpty() ? TEXT("") : TEXT(", ")) + FString::Printf(TEXT("%d %s"), N, What); } }; Add(Bad, TEXT("critical")); Add(Hurt, TEXT("hurt")); Add(Lost, TEXT("lost"));
		Pen.Say(Others.IsEmpty() ? FString(TEXT("Nobody hurt")) : Others, 336.f, Y, Small, Bad ? Alarm : Hurt ? Gold : Dim, ESide::Right, 0.f, false, false);
		// What they breathe, what makes it, and where they are mended.
		const float Air = Sys->GetAtmosphere(), Life = Sys->GetSystem(EShipSystem::LifeSupport).Integrity; const V2 A(34.f, 207.f), B(104.f, 207.f); Pen.Dial(A, 24.f, Air, Health(Air), TEXT("Air"), FString::FromInt(FMath::RoundToInt(Air * 100.f))); Pen.Dial(B, 24.f, Life, Health(Life), TEXT("Life sup."), FString::FromInt(FMath::RoundToInt(Life * 100.f)));
		const int32 Beds = FMath::Clamp(Crew.SickbayBeds, 0, 48), Taken = FMath::Min(Sys->SickbayInUse(), Beds); const TPair<int32, FLinearColor> In[2] = { { Taken, Taken >= Beds ? Alarm : Gold }, { Beds - Taken, Hex(0x1B3157) } }; Lamps(Pen, 156.f, 188.f, 12, 9.f, In); Pen.Say(FString::Printf(TEXT("Sickbay, %d of %d beds"), Taken, Crew.SickbayBeds), 156.f, 218.f, Small, Dim, ESide::Left, 0.f, false, false);
		Pen.Say(TEXT("Medicine"), 156.f, 232.f, Small, Dim, ESide::Left, 0.f, false, false); Pen.Blocks(210.f, 228.f, 126.f, 8.f, 20, Sys->GetStores().MedicalSupplies, Health(Sys->GetStores().MedicalSupplies));
	}

	// ---- All that there is round the ship, as it stands from the bridge: ahead in the middle, astern at the sides, what is over us above

	static void Sky_(FOkudaInk& Pen, AStarshipPawn& Us)
	{
		constexpr float X0 = 8.f, X1 = 336.f, Y0 = 6.f, Y1 = 186.f; auto Put = [&](float Bearing, float Over) { return V2(FMath::Lerp(X0, X1, (FRotator::NormalizeAxis(Bearing) + 180.f) / 360.f), FMath::Lerp(Y1, Y0, (Over + 90.f) / 180.f)); };
		Pen.Box(X0, Y0, X1 - X0, Y1 - Y0, Hex(0x050B1C)); for (int32 a = -180; a <= 180; a += 30) { const float X = Put(a == 180 ? 179.99f : (float)a, 0.f).X; Pen.Box(X, Y0, a % 90 ? 0.6f : 1.f, Y1 - Y0, Clear(Blue, a % 90 ? 0.25f : 0.5f)); } for (int32 e = -60; e <= 60; e += 30) { Pen.Box(X0, Put(0.f, (float)e).Y, X1 - X0, e ? 0.6f : 1.2f, Clear(Blue, e ? 0.25f : 0.8f)); }
		const TCHAR* const Ways[5] = { TEXT("Astern"), TEXT("Port"), TEXT("Ahead"), TEXT("Starboard"), TEXT("Astern") }; for (int32 i = 0; i < 5; ++i) { const float X = FMath::Lerp(X0, X1, i / 4.f); Pen.Say(Ways[i], X, Y1 + 9.f, 7.f, Dim, i == 0 ? ESide::Left : i == 4 ? ESide::Right : ESide::Middle); }
		struct FName_ { FString Name; V2 P; float Off; FLinearColor Color; int32 Rank; }; TArray<FName_> Names; const FSlateRect Within(X0 + 1.f, Y0 + 1.f, X1 - 1.f, Y1 - 1.f); int32 Worlds = 0; constexpr double Near = 3.0e15;   // (two hundred times as far as the Earth is from the Sun: all of one system)
		if (AStarshipHUD* Hud = Us.PlayerHUD())
		{
			for (const FNavObject& O : Hud->GetNavObjects())
			{
				const APlanetBody* World = Cast<APlanetBody>(O.Actor.Get()); const bool bStar = O.Kind == ENavObjectKind::Star; if (!O.Actor.Get() || (!World && !bStar)) { continue; } const double Off = FVector::Dist(O.Location, Us.GetActorLocation()); if (!bStar && Off > Near) { continue; } float Over = 0.f; const float Way = BearingOf(Us, *O.Actor.Get(), &Over); const V2 P = Put(Way, Over);
				// (As broad as it is in the sky, and never so small that it is not seen.)
				const float Wide = World ? (float)FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(World->GetRadiusCm() / FMath::Max(Off, 1.0), 0.0, 1.0))) : 0.f; const float R = FMath::Clamp(Wide * (X1 - X0) / 360.f, World && World->IsMoon() ? 1.5f : 2.6f, 60.f); const FLinearColor C = bStar ? Hex(0xFFD98A) : LookOf(*World);
				if (bStar && Off > Near) { Pen.Dot(P, 1.5f, Clear(C, 0.6f)); continue; } Worlds += bStar ? 0 : 1;
				if (R > 8.f) { TArray<V2> Rim; for (int32 a = 0; a < 48; ++a) { const V2 W_ = P + FOkudaInk::Way(a * 7.5f) * R; Rim.Add(V2(FMath::Clamp(W_.X, X0, X1), FMath::Clamp(W_.Y, Y0, Y1))); } Pen.Path(Rim, Clear(C, 0.9f), 1.2f, true); } else { if (bStar) { Pen.Glow(P, 9.f, Clear(C, 0.8f)); } Pen.Disc(P, R, C); }
				if (!World || !World->IsMoon() || R > 4.f) { Names.Add({ O.Label, P, FMath::Min(R, 8.f) + 3.f, C, 2 }); }
			}
		}
		const TArray<FSeen> Seen = SeenAbout(Us); const AActor* On = Us.Weapons ? Us.Weapons->LockedTarget.Get() : nullptr;
		for (const FSeen& S : Seen)
		{
			float Over = 0.f; const float Way = BearingOf(Us, *S.A, &Over); const V2 P = Put(Way, Over); if (S.bTrace) { Pen.Box(P.X - 14.f, P.Y - 10.f, 28.f, 20.f, Clear(Gold, 0.22f), 6.f); continue; }
			const FLinearColor C = S.A == On ? Orange : S.bFoe ? Alarm : S.Color; Pen.Dot(P, S.bFoe || S.A == On ? 5.f : 4.f, C); if (S.A == On) { Pen.Corners(P, 7.f, Orange, 1.1f); } Names.Add({ Brief(First(UContactWatchComponent::Label(&Us, S.A))), P, S.A == On ? 9.f : 6.f, C, S.A == On ? 0 : 1 });
		}
		// (The ship's own nose.)
		Pen.Ring(Put(0.f, 0.f), 4.f, Clear(Sky, 0.9f), 1.f); Names.StableSort([](const FName_& A, const FName_& B) { return A.Rank < B.Rank; }); for (const FName_& N : Names) { Pen.Name(N.Name, N.P, N.Off, 7.f, N.Color, Within, N.Rank == 0); }
		// What it is seen with.
		const float Eyes = Us.Systems ? Us.Systems->GetSystem(EShipSystem::Sensors).Integrity : 1.f; const int32 Ships = Seen.FilterByPredicate([](const FSeen& S) { return !S.bTrace; }).Num(); Pen.Say(TEXT("Sensors"), X0, 213.f, Small, Dim); Pen.Blocks(54.f, 209.f, 96.f, 8.f, 16, Eyes, Health(Eyes)); Pen.Say(FString::Printf(TEXT("%d world%s, %d contact%s"), Worlds, Worlds == 1 ? TEXT("") : TEXT("s"), Ships, Ships == 1 ? TEXT("") : TEXT("s")), X1, 213.f, Small, Lcars::Ink, ESide::Right, 176.f, false, false);
		const UScienceScannerComponent* Scan = Us.Scanner; const bool bScans = Scan && Scan->IsBusy() && Scan->GetTarget(); Pen.Say(bScans ? TEXT("Scan") : TEXT("No scan in progress"), X0, 230.f, Small, Dim, ESide::Left, 0.f, bScans, bScans); if (bScans) { Pen.Blocks(54.f, 226.f, 282.f, 8.f, 46, Scan->GetProgress(), Lilac); }
	}

	// ---- The power: the reactor, a trunk line down each side, and what each of them feeds

	static void Power(FOkudaInk& Pen, AStarshipPawn& Us)
	{
		const UShipSystemsComponent* Sys = Us.Systems; if (!Sys) { return; } const FGridCondition& Grid = Sys->GridState(); const V2 Core(42.f, 104.f); const float LineY[2] = { 30.f, 178.f }, X1 = 338.f; static const TCHAR* const Sides[2] = { TEXT("Port"), TEXT("Starboard") };
		const float Gives = Sys->Output(), Can_ = FMath::Max(Sys->ReactorRating(), 0.01f);
		for (int32 s = 0; s < 2; ++s)
		{
			const float Is = s ? Grid.Starboard : Grid.Port, Draws_ = Sys->TrunkDraw(s), Rated = Sys->TrunkRating(s), Y = LineY[s]; const FLinearColor C = Is <= 0.f ? Hex(0x3A2730) : Health(Is); const V2 Way_[3] = { V2(Core.X, Core.Y + (s ? 41.f : -38.f)), V2(Core.X, Y), V2(X1, Y) };
			Pen.Path(Way_, Clear(C, 0.35f), 5.f); if (Is > 0.f && Draws_ > 0.01f) { Pen.Dashed(Way_, 7.f, 6.f, C, 2.2f, Pen.bMoves ? (float)FMath::Fmod(Pen.Now * -9.0 * Draws_, 13.0) : 0.f); }
			const bool bOver = Draws_ > Rated + 0.005f; Pen.Say(Sides[s], 64.f, Y + (s ? 12.f : -12.f), Small, Dim); Pen.Say(Is <= 0.f ? FString(TEXT("Out")) : FString::Printf(TEXT("%.1f of %.1f"), Draws_, Rated), X1, Y + (s ? 12.f : -12.f), Small, Is <= 0.f || bOver ? Alarm : Lcars::Ink, ESide::Right, 0.f, true, false);
		}
		Pen.Disc(Core, 32.f, Panel); Pen.Dial(Core, 32.f, FMath::Min(Gives / Can_, 1.f), Gives > Can_ + 0.005f ? Alarm : Health(Grid.Reactor), TEXT("Reactor"), FString::Printf(TEXT("%.1f"), Gives));
		// Each load hangs on one of the two lines; the other is there if that one goes.
		static const TCHAR* const Short[(int32)EShipSystem::Count] = { TEXT("Shields"), TEXT("Phasers"), TEXT("Torp."), TEXT("Warp"), TEXT("Impulse"), TEXT("Sensors"), TEXT("Life") }; const int32 N = (int32)EShipSystem::Count; const float From = 82.f, Col = (X1 - From) / N;
		for (int32 i = 0; i < N; ++i)
		{
			const EShipSystem Of = (EShipSystem)i; const FShipConduits& Line = Sys->Conduits(Of); const FShipSystemState& Is = Sys->GetSystem(Of); const float X = From + i * Col, Wide = Col - 3.f, Mx = X + Wide * 0.5f, Top = 76.f, Foot = 132.f;
			for (int32 s = 0; s < 2; ++s)
			{
				const float H_ = Line.Health[s], A = s ? Foot : LineY[0] + 3.f, B = s ? LineY[1] - 3.f : Top; const bool bOn = Line.Active == s; const FLinearColor C = H_ <= 0.f ? Alarm : H_ <= 0.25f ? Alarm : H_ <= 0.75f ? Gold : bOn ? Green : Blue;
				if (H_ <= 0.f) { const float M = (A + B) * 0.5f; Pen.Box(Mx - 0.6f, A, 1.2f, M - A - 5.f, Clear(C, 0.6f)); Pen.Box(Mx - 0.6f, M + 5.f, 1.2f, B - M - 5.f, Clear(C, 0.6f)); Pen.Line(V2(Mx - 4.f, M - 4.f), V2(Mx + 4.f, M + 4.f), Alarm, 1.6f); Pen.Line(V2(Mx + 4.f, M - 4.f), V2(Mx - 4.f, M + 4.f), Alarm, 1.6f); }
				else if (bOn) { Pen.Box(Mx - 1.5f, A, 3.f, B - A, C); } else { Pen.Box(Mx - 0.5f, A, 1.f, B - A, Clear(C, 0.55f)); }
			}
			const bool bPushed = Sys->PushedSystem() == Of; const FLinearColor C = Health(Is.Integrity); Pen.Box(X, Top, Wide, Foot - Top, Hex(0x0A0F1C), 3.f); Pen.Frame(X, Top, Wide, Foot - Top, bPushed ? Orange : Clear(C, 0.8f), 3.f, bPushed ? 1.6f : 1.f);
			float Type = 7.5f; while (Type > 5.f && Pen.Measure(Short[i], Type).X > Wide - 3.f) { Type -= 0.25f; } Pen.Say(Short[i], Mx, Top + 11.f, Type, C, ESide::Middle); Pen.Say(FString::FromInt(FMath::RoundToInt(Is.Power * 100.f)), Mx, Top + 28.f, Big, Is.Power > 1.05f ? Orange : Is.Power < 0.95f ? Gold : Lcars::Ink, ESide::Middle, Wide - 3.f); Pen.Blocks(X + 4.f, Foot - 13.f, Wide - 8.f, 7.f, 6, Is.Integrity, C);
		}
		// What is held back, and what keeps it cool.
		const float Y = 212.f; Pen.Say(TEXT("Reserve"), 8.f, Y, Small, Dim); Pen.Blocks(54.f, Y - 4.f, 100.f, 8.f, 16, Sys->ReserveCharge(), Periwinkle); Pen.Say(TEXT("Heat"), 8.f, Y + 17.f, Small, Dim); Pen.Blocks(54.f, Y + 13.f, 100.f, 8.f, 16, Grid.Heat, Grid.Heat > 0.6f ? Alarm : Grid.Heat > 0.3f ? Gold : Teal);
		Pen.Say(TEXT("Coolant"), 176.f, Y, Small, Dim); for (int32 i = 0; i < 4; ++i) { Pen.Frame(222.f + i * 29.f, Y - 7.f, 25.f, 14.f, Clear(Teal, 0.7f), 7.f, 1.f); if (i < Grid.Coolant) { Pen.Box(224.5f + i * 29.f, Y - 4.5f, 20.f, 9.f, Teal, 4.5f); } } const float Trips = Sys->TripChance(); Pen.Say(Trips > 0.f ? FString::Printf(TEXT("May trip: %d in 100"), FMath::RoundToInt(Trips * 100.f)) : FString(TEXT("Within her limits")), 176.f, Y + 17.f, Small, Trips > 0.f ? Alarm : Dim, ESide::Left, 160.f, false, false);
	}

	// ---- The helm: which way, how fast

	static void Helm(FOkudaInk& Pen, AStarshipPawn& Us)
	{
		const UStarshipMovementComponent* Move = Us.Movement; AStarshipHUD* Hud = Us.PlayerHUD(); const FRotator Is = Us.GetActorRotation(); const V2 At(80.f, 74.f); constexpr float R = 66.f; const float Way = FRotator::ClampAxis(Is.Yaw);
		// The card turns and the mark at the top stands. In it the ship's wings against the level of the charts.
		Pen.Glow(At, R, FLinearColor(0.012f, 0.05f, 0.18f, 0.8f), FLinearColor(0.003f, 0.008f, 0.03f, 0.9f)); Pen.Ring(At, R, Sky, 1.3f);
		for (int32 a = 0; a < 360; a += 10) { const V2 D = FOkudaInk::Way(a - Way); Pen.Line(At + D * R, At + D * (R - (a % 30 ? 4.f : 8.f)), Clear(Sky, a % 30 ? 0.6f : 1.f), 1.f); if (a % 30 == 0) { const V2 P = At + D * (R - 15.f); Pen.Say(FString::Printf(TEXT("%02d"), a / 10), P.X, P.Y, 7.f, Dim, ESide::Middle); } }
		const float Roll = FMath::DegreesToRadians(-Is.Roll), Up = FMath::Clamp(Is.Pitch, -45.f, 45.f) / 45.f * 30.f; const V2 Along(FMath::Cos(Roll), FMath::Sin(Roll)), Over(-Along.Y, Along.X), M = At + Over * Up; Pen.Line(M - Along * 26.f, M + Along * 26.f, Teal, 1.5f); Pen.Line(At - V2(14.f, 0.f), At - V2(5.f, 0.f), Orange, 2.f); Pen.Line(At + V2(5.f, 0.f), At + V2(14.f, 0.f), Orange, 2.f); Pen.Dot(At, 2.f, Orange);
		Pen.Head(At - V2(0.f, R + 1.f), 180.f, Orange, 6.f); FNavObject To; if (Hud && Hud->GetNavTargetInfo(To) && To.Actor.Get()) { Pen.Head(At + FOkudaInk::Way(BearingOf(Us, *To.Actor.Get())) * (R - 3.f), BearingOf(Us, *To.Actor.Get()), Gold, 6.f); }
		Pen.Say(FString::Printf(TEXT("%03d mark %d"), FMath::RoundToInt(Way) % 360, (FMath::RoundToInt(Is.Pitch) + 360) % 360), At.X, 153.f, Big, Lcars::Ink, ESide::Middle, 0.f, true, false);
		if (!Move) { return; } const UWarpDriveComponent* Warp = Us.WarpDrive; const bool bWarp = Warp && Warp->IsWarpEngaged(); const float Push = (float)Move->Throttle;
		Pen.Blocks(172.f, 10.f, 26.f, 118.f, 16, FMath::Abs(Push), bWarp ? Clear(Peach, 0.4f) : Push < 0.f ? Salmon : Peach, true); Pen.Say(Push < 0.f ? TEXT("Astern") : TEXT("Impulse"), 185.f, 138.f, 7.f, Dim, ESide::Middle);
		if (Warp) { Pen.Blocks(216.f, 10.f, 26.f, 118.f, 9, Warp->WarpFactor / 9.f, bWarp ? Sky : Clear(Sky, 0.32f), true); Pen.Say(TEXT("Warp"), 229.f, 138.f, 7.f, Dim, ESide::Middle); }
		const FString Order = bWarp ? FString::Printf(TEXT("Warp %.1f"), Warp->WarpFactor) : Move->Throttle == 0.0 ? FString(TEXT("All stop")) : FMath::Abs(Push) < 0.01f ? FString(Push < 0.f ? TEXT("Slow astern") : TEXT("Dead slow")) : Push < 0.f ? FString(TEXT("Astern")) : Push >= 0.99f ? FString(TEXT("Full impulse")) : FString::Printf(TEXT("%d%% impulse"), FMath::RoundToInt(Push * 100.f));
		Pen.Say(Order, 256.f, 24.f, Big, bWarp ? Sky : Peach, ESide::Left, 84.f); if (Hud) { Pen.Say(Hud->FormatSpeed(Move->GetSpeed()), 256.f, 42.f, Mid, Lcars::Ink, ESide::Left, 84.f, true, false); }
		const FString Does = Us.AutopilotState ? FString(TEXT("Autopilot")) : Us.GetPlace().Kind != AStarshipPawn::EHelmPlace::None ? FString(TEXT("Keeping place")) : Us.GetNoseOn() ? FString(Us.GetNoseOn()->IsA<ASpaceVessel>() ? TEXT("Nose on her") : TEXT("Nose on it")) : Us.IsComingAbout() ? FString(TEXT("Coming about")) : Move->bLanded ? FString(TEXT("Landed")) : Move->bOrbitHold ? FString(Move->bFollowingVessel ? TEXT("In formation") : TEXT("In orbit")) : Us.KeepsHeight() ? FString(TEXT("Keeping height")) : Move->bTerrainFollow ? FString(TEXT("Over the ground")) : FString(TEXT("By hand")); Pen.Say(Does, 256.f, 66.f, Small, Gold, ESide::Left, 84.f);
		if (Hud && Move->GroundBody && !Move->bLanded && Move->AltitudeAGLCm >= 0.0 && Move->AltitudeAGLCm < 1.0e8) { Pen.Say(TEXT("Height"), 256.f, 90.f, 7.f, Dim); Pen.Say(Hud->FormatDistance(Move->AltitudeAGLCm), 256.f, 103.f, Mid, Lcars::Ink, ESide::Left, 84.f, true, false); }
	}

	// ---- The course: what it is laid for, and how far that is

	static void Course(FOkudaInk& Pen, AStarshipPawn& Us)
	{
		AStarshipHUD* Hud = Us.PlayerHUD(); FNavObject To; const bool bTo = Hud && Hud->GetNavTargetInfo(To) && To.Actor.Get(); constexpr float X0 = 18.f, X1 = 318.f, Y = 84.f; Pen.Box(X0, Y, X1 - X0, 1.2f, Clear(Blue, 0.9f));
		// Each mark ten times as far from it as the one before.
		const double From = 1.0e7, Most = 1.0e15; auto Along = [&](double Cm) { return X1 - FarOut(Cm, From, Most, 0.f, X1 - X0); }; for (double Cm = From; Cm <= Most; Cm *= 10.0) { Pen.Box(Along(Cm), Y - 4.f, 0.8f, 9.f, Clear(Blue, 0.9f)); }
		const float W3 = (X1 - X0) / 3.f; auto Fact = [&](int32 i, const TCHAR* Of, const FString& Is, const FLinearColor& Ink_, int32 Cols = 1) { Pen.Say(Of, X0 + i * W3, 122.f, 7.f, Dim); Pen.Say(Is, X0 + i * W3, 138.f, Big, Ink_, ESide::Left, W3 * Cols - 8.f, true, false); };
		if (!bTo)
		{
			// (Where we are, then: the world that is nearest.)
			Pen.Say(TEXT("No course laid"), X0, 24.f, 13.f, Dim); const FNavObject* Near = nullptr; double Best = 1.0e15; if (Hud) { for (const FNavObject& O : Hud->GetNavObjects()) { const APlanetBody* World = Cast<APlanetBody>(O.Actor.Get()); const double Far = World ? FVector::Dist(O.Location, Us.GetActorLocation()) - World->GetRadiusCm() : Best; if (Far < Best) { Best = Far; Near = &O; } } }
			if (Near) { const FLinearColor C = LookOf(*CastChecked<APlanetBody>(Near->Actor.Get())); Pen.Disc(V2(Along(Best), Y + 0.5f), 6.f, C); Pen.Head(V2(X1, Y + 0.5f), 90.f, Sky, 8.f); Fact(0, TEXT("The nearest world"), First(Near->Label), C, 2); Fact(2, TEXT("Distance"), Hud->FormatDistance(FMath::Max(Best, 0.0)), Lcars::Ink); } return;
		}
		const double Far = Hud->RangeOfTarget(&Us); const float X = Along(Far); const APlanetBody* World = Cast<APlanetBody>(To.Actor.Get()); const FLinearColor C = World ? LookOf(*World) : To.Kind == ENavObjectKind::Star ? Hex(0xFFD98A) : Orange; Pen.Glow(V2(X1, Y + 0.5f), 20.f, Clear(C, 0.5f)); Pen.Disc(V2(X1, Y + 0.5f), 9.f, C);
		if (X1 - X > 18.f) { const V2 Way_[2] = { V2(X + 9.f, Y + 0.5f), V2(X1 - 11.f, Y + 0.5f) }; Pen.Dashed(Way_, 5.f, 4.f, Orange, 2.f, Pen.bMoves ? (float)FMath::Fmod(Pen.Now * -12.0, 9.0) : 0.f); } Pen.Head(V2(FMath::Min(X, X1 - 14.f), Y + 0.5f), 90.f, Sky, 8.f);
		Pen.Say(First(To.Label), X0, 24.f, 13.f, Orange, ESide::Left, X1 - X0); const FString Time = WarpTime(Us, Far);
		Fact(0, TEXT("Distance"), Hud->FormatDistance(Far), Lcars::Ink); Fact(1, TEXT("At the factor set"), Time.IsEmpty() ? FString(TEXT("no warp")) : Time, Sky); Fact(2, TEXT("Autopilot"), Us.AutopilotState ? TEXT("has the helm") : TEXT("off"), Us.AutopilotState ? Green : Dim);
	}

	/** The ship as a whole, beside her systems: her shields round her, and what it all comes to. */
	static void Whole(FOkudaInk& Pen, AStarshipPawn& Us)
	{
		const FHullDrawing& Hull = Us.IsShuttle() ? FHullDrawing::ShuttlePlan() : FHullDrawing::Plan(); const V2 At(83.f, 82.f); constexpr float Len = 104.f; float Share[4]; FLinearColor Is[4]; for (int32 f = 0; f < 4; ++f) { Share[f] = Us.ShieldFacingMax[f] > 0.f ? Us.ShieldFacing[f] / Us.ShieldFacingMax[f] : 0.f; Is[f] = Clear(Share[f] < 0.35f ? Alarm : Share[f] < 0.7f ? Gold : Sky, FMath::Lerp(0.3f, 1.f, Us.GetShieldsUp())); }
		Pen.Shields(Hull, At, Len, Share, Is, Clear(Hex(0x24406E), 0.7f)); Pen.Ship(Hull, At, Len, true, Sky, Navy, 1.f);
		const float Y = 198.f, Hull_ = Us.GetHullFraction(), Shield = Us.GetShieldFraction(); Pen.Dial(V2(40.f, Y), 28.f, Hull_, Health(Hull_), TEXT("Hull"), FString::FromInt(FMath::RoundToInt(Hull_ * 100.f))); Pen.Dial(V2(126.f, Y), 28.f, Shield, Us.ShieldsOrdered() ? Health(Shield) : Clear(Sky, 0.6f), Us.ShieldsOrdered() ? TEXT("Shields") : TEXT("Shields down"), FString::FromInt(FMath::RoundToInt(Shield * 100.f)));
	}
}

namespace SlonkConsole
{
	const TCHAR* Name(EConsole Which)
	{
		static const TCHAR* const Names[(int32)EConsole::Count] = { TEXT("Weapons"), TEXT("Tactical"), TEXT("Science"), TEXT("Engineering"), TEXT("Environment"), TEXT("Navigation"), TEXT("Sensors"), TEXT("Communications"), TEXT("Science"), TEXT("Operations"), TEXT("Tactical"), TEXT("Master situation"), TEXT("Engineering"), TEXT("Plot"), TEXT("Helm"), TEXT("Course"), TEXT("Main viewer"), TEXT("Main viewer") };
		return Names[FMath::Clamp((int32)Which, 0, (int32)EConsole::Count - 1)];
	}

	FVector2f SizeOf(EConsole Which)
	{
		switch (Which)
		{
		case EConsole::ScienceAft: case EConsole::Operations: case EConsole::TacticalAft: case EConsole::Situation: case EConsole::EngineeringAft: return FVector2f(645.f, 344.f);
		case EConsole::Plot: return FVector2f(344.f, 336.f); case EConsole::ViewerPort: case EConsole::ViewerStarboard: return FVector2f(344.f, 265.f); case EConsole::Helm: case EConsole::Course: return FVector2f(344.f, 172.f); default: return FVector2f(344.f, 344.f);
		}
	}

	void Compose(AStarshipPawn& Us, EConsole Which, FCornerPlaces& Places, FConsoleSheet& Out)
	{
		using namespace Draws; using FDraw = void (*)(FOkudaInk&, AStarshipPawn&); Out.Size = SizeOf(Which); Out.Parts.Reset(); const FVector2f Size = Out.Size; AStarshipPawn* const S = &Us;
		auto Add = [&](float X, float Y, float Scale, TFunction<void(FOkudaInk&)> Draw) { FConsoleSheet::FPart& P = Out.Parts.AddDefaulted_GetRef(); P.At = FVector2f(X, Y); P.Scale = Scale; P.Draw = MoveTemp(Draw); };
		auto Own = [&](float X, float Y, float Scale, FDraw Draw) { Add(X, Y, Scale, [S, Draw](FOkudaInk& Pen) { Draw(Pen, *S); }); };
		// A tab of the corner display's, as it would be there.
		auto Tab = [&](float X, float Y, float Scale, ECornerTab T)
		{
			const TSharedRef<FCornerReadout> R = MakeShared<FCornerReadout>(); R->Tab = T; R->bUp = true; R->Places = &Places;
			if (T != ECornerTab::Map) { SlonkCorner::Draw(Us, T, *R); } else if (AStarshipHUD* Hud = Us.PlayerHUD()) { SlonkCorner::DrawMap(*Hud, S, *R, Hud->MapFor(S)); }
			R->Places = nullptr; Add(X, Y, Scale, [S, R](FOkudaInk& Pen) { SlonkCorner::Paint(Pen, *R, S); }); Out.Parts.Last().Cells = TSharedPtr<const TArray<FCornerCell>>(R, &R->Things);
		};
		auto Named = [&](float Y, const TCHAR* Its, const FLinearColor& Color) { Add(0.f, Y, 1.f, [S, Size, Its, Color](FOkudaInk& Pen) { HeadOf(Pen, *S, Size, Its, Color); }); };
		auto Title = [&](const FLinearColor& Its) { Named(0.f, Name(Which), Its); };
		auto Latest = [&](std::initializer_list<EStation> Of, float X, float Y, float Wide, float High)
		{
			uint32 Bits = 0; for (const EStation E : Of) { Bits |= 1u << (uint32)E; } const int32 Whose = Of.size() ? (int32)*Of.begin() : -1; if (!Bits) { Bits = MAX_uint32; }
			Add(0.f, 0.f, 1.f, [=](FOkudaInk& Pen) { LatestFrom(Pen, *S, Bits, Whose, X, Y, Wide, High); });
		};
		// The scope of the tactical display alone, its middle there: what the tab has beside it is left out.
		auto Scope = [&](float X, float Y, float Scale) { Tab(X - 107.f * Scale, Y - 112.f * Scale, Scale, ECornerTab::Tactical); Out.Parts.Last().Room = 214.f; };
		// What the captain has chosen, in the room that a tab has, from there down. (The lesser drawings have what their station has said beside them.)
		auto Chosen = [&](EBridgePanel P, float Y)
		{
			switch (P)
			{
			case EBridgePanel::Scope: Scope(172.f, Y + 120.f, 1.1f); break;
			case EBridgePanel::Weapons: Own(0.f, Y, 1.f, &Draws::Weapons); break; case EBridgePanel::Power: Own(0.f, Y, 1.f, &Draws::Power); break;
			case EBridgePanel::Decks: Own(0.f, Y, 1.f, &Draws::Environment); break; case EBridgePanel::Sensors: Own(0.f, Y, 1.f, &Draws::Sky_); break;
			case EBridgePanel::Ship: Own(0.f, Y, 1.f, &Draws::Whole); Latest({}, 176.f, Y + 6.f, 162.f, 226.f); break;
			case EBridgePanel::Helm: Own(0.f, Y, 1.f, &Draws::Helm); Latest({ EStation::Helm }, 6.f, Y + 178.f, Size.X - 12.f, 56.f); break;
			case EBridgePanel::Course: Own(0.f, Y, 1.f, &Draws::Course); Latest({ EStation::Helm }, 6.f, Y + 178.f, Size.X - 12.f, 56.f); break;
			default: Tab(0.f, Y, 1.f, (ECornerTab)P); break;
			}
		};
		// A station: its drawing under its name, and what it has said under that. A broad one has two of them.
		constexpr float Top = Head, Foot = Head + 240.f + 8.f, Left = 6.f; const float Under = Size.Y - Foot - 8.f, Half = 0.915f, Second = 645.f - 344.f * 0.915f - 3.f, FootOfTwo = Head + 240.f * 0.915f + 8.f;
		switch (Which)
		{
		case EConsole::Weapons: Title(Lcars::Salmon); Own(0.f, Top, 1.f, &Draws::Weapons); Latest({ EStation::Tactical }, Left, Foot, Size.X - 12.f, Under); break;
		case EConsole::Tactical: Title(Lcars::Salmon); Tab(0.f, Top, 1.f, ECornerTab::Tactical); Latest({ EStation::Tactical, EStation::Security }, Left, Foot, Size.X - 12.f, Under); break;
		case EConsole::Science: Title(Lcars::Lilac); Tab(0.f, Top, 1.f, ECornerTab::Science); Latest({ EStation::Science }, Left, Foot, Size.X - 12.f, Under); break;
		case EConsole::Engineering: Title(Lcars::Peach); Own(0.f, Top, 1.f, &Draws::Power); Latest({ EStation::Engineering }, Left, Foot, Size.X - 12.f, Under); break;
		case EConsole::Environment: Title(Lcars::Green); Own(0.f, Top, 1.f, &Draws::Environment); Latest({ EStation::Medical, EStation::Operations }, Left, Foot, Size.X - 12.f, Under); break;
		case EConsole::Navigation: Title(Lcars::Tan); Tab(0.f, Top, 1.f, ECornerTab::Map); Latest({ EStation::Helm }, Left, Foot, Size.X - 12.f, Under); break;
		case EConsole::Sensors: Title(Lcars::Lilac); Own(0.f, Top, 1.f, &Draws::Sky_); Latest({ EStation::Science }, Left, Foot, Size.X - 12.f, Under); break;
		case EConsole::Comms: Title(Lcars::Sky); Tab(0.f, Top, 1.f, ECornerTab::Comms); Latest({ EStation::Operations, EStation::Count }, Left, Foot, Size.X - 12.f, Under); break;
		case EConsole::ScienceAft: Title(Lcars::Lilac); Tab(3.f, Top, Half, ECornerTab::Science); Own(Second, Top, Half, &Draws::Sky_); Latest({ EStation::Science }, Left, FootOfTwo, Size.X - 12.f, Size.Y - FootOfTwo - 8.f); break;
		case EConsole::Operations: Title(Lcars::Gold); Tab(3.f, Top, Half, ECornerTab::Mission); Tab(Second, Top, Half, ECornerTab::Map); Latest({}, Left, FootOfTwo, Size.X - 12.f, Size.Y - FootOfTwo - 8.f); break;
		case EConsole::TacticalAft: Title(Lcars::Salmon); Tab(3.f, Top, Half, ECornerTab::Tactical); Own(Second, Top, Half, &Draws::Weapons); Latest({ EStation::Tactical, EStation::Security }, Left, FootOfTwo, Size.X - 12.f, Size.Y - FootOfTwo - 8.f); break;
		case EConsole::EngineeringAft: Title(Lcars::Peach); Tab(3.f, Top, Half, ECornerTab::Systems); Own(Second, Top, Half, &Draws::Power); Latest({ EStation::Engineering }, Left, FootOfTwo, Size.X - 12.f, Size.Y - FootOfTwo - 8.f); break;
		case EConsole::Situation: Title(Lcars::Orange); Tab(4.f, Top, 1.32f, ECornerTab::Systems); Own(470.f, Top, 1.f, &Draws::Whole); Latest({}, 470.f, Foot, 169.f, Under); break;
		// The captain's own: all that it can show is there to be touched, at its head; and, of the main viewer, to put this there as well, and to clear it.
		case EConsole::Plot:
		{
			const EBridgePanel Is = Us.Displays.Mine; const TSharedRef<TArray<FCornerCell>> Keys = MakeShared<TArray<FCornerCell>>(); constexpr int32 InRow = 6; constexpr float Apart = 2.f, High = 19.f; const float Wide = (Size.X - 4.f - Apart * (InRow - 1)) / InRow; int32 Place = 0;
			auto Key = [&](const TCHAR* Word, const FLinearColor& Color, const FOrder& O, int32 Places = 1) -> FCornerCell& { FCornerCell& C = Keys->Add_GetRef(FCornerCell(Word, FString(), Color).Does(O)); const float X = 2.f + (Place % InRow) * (Wide + Apart), Y = 2.f + (Place / InRow) * (High + Apart); C.At = FSlateRect(X, Y, X + Wide * Places + Apart * (Places - 1), Y + High); C.Look = ECornerLook::Lamp; Place += Places; return C; };
			for (int32 p = 0; p < (int32)EBridgePanel::Count; ++p) { Key(SlonkPanels::Name((EBridgePanel)p), SlonkPanels::Color((EBridgePanel)p), FOrder(TEXT("panel.mine"), nullptr, p)).Lit(p == (int32)Is); }
			// (Beside what is there already, as long as there is room.)
			if (const int32 On = Us.Displays.HalfWith(Is); On != INDEX_NONE) { Key(TEXT("Off main viewer"), Lcars::Ink, FOrder(TEXT("viewer.clear"), nullptr, 0.0, On + 1), 2); } else { Key(TEXT("To main viewer"), Lcars::Ink, FOrder(TEXT("panel.viewer"), nullptr, (double)Is, Us.Displays.FreeHalf() + 1), 2); }
			Key(TEXT("Clear viewer"), Lcars::Ink, FOrder(TEXT("viewer.clear")), 2).Dull(!Us.Displays.IsViewerUp());
			// (The scope fills what is left; over the others stands what they are.)
			if (Is == EBridgePanel::Scope) { Scope(172.f, 201.f, 1.24f); } else { Named(68.f, SlonkPanels::Name(Is), SlonkPanels::Color(Is)); Chosen(Is, 94.f); }
			Add(0.f, 0.f, 1.f, [Keys](FOkudaInk& Pen) { for (int32 i = 0; i < Keys->Num(); ++i) { PutThing(Pen, i, (*Keys)[i]); } }); Out.Parts.Last().Cells = Keys;
			break;
		}
		case EConsole::ViewerPort: case EConsole::ViewerStarboard:
			if (const TOptional<EBridgePanel>& Is = Us.Displays.Viewer[Which == EConsole::ViewerPort ? 0 : 1]) { Named(0.f, SlonkPanels::Name(*Is), SlonkPanels::Color(*Is)); Chosen(*Is, 23.f); }
			break;
		case EConsole::Helm: Own(0.f, 0.f, 1.f, &Draws::Helm); break;
		case EConsole::Course: Own(0.f, 0.f, 1.f, &Draws::Course); break;
		default: break;
		}
	}
}
