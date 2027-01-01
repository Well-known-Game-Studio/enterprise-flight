#include "ContactWatch.h"

#include "BorgCube.h"
#include "CloakContact.h"
#include "PlanetBody.h"
#include "ReadingsComponent.h"
#include "Snare.h"
#include "StarBody.h"
#include "CrewRoster.h"
#include "EngineUtils.h"
#include "SpaceTarget.h"
#include "StarshipMovementComponent.h"
#include "StarshipPawn.h"
#include "ScienceLog.h"
#include "ScienceScannerComponent.h"
#include "VesselDesign.h"
#include "StarshipWeaponsComponent.h"
#include "WarpDriveComponent.h"

namespace SlonkWatch
{
	/** A design nobody has a record of. */
	static const TCHAR* const Unidentified = TEXT("unidentified vessel");

	FString SayBearing(const FVector& Local)
	{
		const FVector D = Local.GetSafeNormal();
		if (FMath::Abs(D.Z) > 0.866) { return D.Z > 0.0 ? TEXT("above us") : TEXT("below us"); }
		const double Off = FMath::Abs(FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)));
		const TCHAR* Side = D.Y >= 0.0 ? TEXT("starboard") : TEXT("port");
		if (Off < 15.0) { return TEXT("dead ahead"); }
		if (Off < 60.0) { return FString::Printf(TEXT("off the %s bow"), Side); }
		if (Off < 120.0) { return FString::Printf(TEXT("to %s"), Side); }
		if (Off < 165.0) { return FString::Printf(TEXT("off the %s quarter"), Side); }
		return TEXT("dead astern");
	}

	FString SayRange(double Cm)
	{
		const double Km = Cm / 1.0e5;
		if (Km < 1.0) { return TEXT("under a kilometre"); }
		// Two figures: nobody calls out a range to the metre.
		const double Step = FMath::Pow(10.0, FMath::Max(FMath::FloorToDouble(FMath::LogX(10.0, Km)) - 1.0, 0.0));
		FString Text = FString::Printf(TEXT("%.0f"), FMath::RoundToDouble(Km / Step) * Step);
		for (int32 At = Text.Len() - 3; At > 0; At -= 3) { Text.InsertAt(At, TEXT(",")); }
		return Text + TEXT(" km");
	}

	FString WithArticle(const FString& Kind)
	{
		return (Kind.Len() > 0 && FString(TEXT("aeiouAEIOU")).Contains(Kind.Left(1)) ? TEXT("an ") : TEXT("a ")) + Kind;
	}

	FString KindOf(const ASpaceVessel& V)
	{
		if (V.IsA<ABorgCube>()) { return TEXT("Borg cube"); }
		if (V.IsA<ASpaceStation>()) { return TEXT("station"); }
		const AProceduralStarship* Ship = Cast<AProceduralStarship>(&V);
		return KindOf(Ship ? Ship->GetBuiltClass() : EStarshipClass::Auto);
	}

	FString KindOf(EStarshipClass Class)
	{
		if (Class == EStarshipClass::Auto || Class == EStarshipClass::Visitor) { return Unidentified; }
		if (Class == EStarshipClass::Freighter) { return TEXT("freighter"); }
		const FString Name = SlonkDesign::ClassName(Class);
		// (The other peoples' classes carry their people's name already, but for a few.)
		const TCHAR* People = SlonkDesign::IsKlingon(Class) ? TEXT("Klingon ") : SlonkDesign::IsRomulan(Class) ? TEXT("Romulan ") : nullptr;
		if (People) { return Name.StartsWith(People) ? Name : People + Name; }
		return SlonkDesign::IsFleetClass(Class) ? Name + TEXT("-class starship") : Name;
	}

	// -----------------------------------------------------------------------------------------------------------------

	ELevel FHeld::Level() const
	{
		// What cannot be made out cannot be seen to mean harm.
		if (bTrace || Known < EContactKnown::Kind) { return ELevel::None; }
		switch (Posture)
		{
		case EVesselPosture::Firing: return ELevel::Firing;
		case EVesselPosture::Charging: return ELevel::Charging;
		case EVesselPosture::Closing: return ELevel::Closing;
		// (By how near she is, not by how well we see: once made out she is what she is, on hurt sensors as well.)
		default: return bFoe && RangeCm() <= KindCm ? ELevel::Foe : ELevel::None;
		}
	}

	static FString Capital(const FString& S) { return S.Left(1).ToUpper() + S.Mid(1); }

	FString FHeld::Label() const
	{
		if (bTrace) { return TEXT("Sensor distortion"); }
		if (Known == EContactKnown::Name) { return Name; }
		if (Known == EContactKnown::Kind) { return bFoe ? Capital(Kind) : FString::Printf(TEXT("Contact %d, %s"), Number, *Kind); }
		return FString::Printf(TEXT("Contact %d"), Number);
	}

	FString FHeld::Subject() const
	{
		if (Known == EContactKnown::Name && !bFoe) { return Name; }
		// (Of a design nobody knows, her number tells her from the next one.)
		return Known >= EContactKnown::Kind && Kind != Unidentified ? TEXT("The ") + Kind : FString::Printf(TEXT("Contact %d"), Number);
	}

	const FHeld* FWatch::Threat() const
	{
		const FHeld* Best = nullptr; ELevel At = ELevel::None;
		for (const FHeld& H : Held)
		{
			const ELevel L = H.Level();
			if (L > At || (Best && L == At && H.RangeCm() < Best->RangeCm())) { Best = &H; At = L; }
		}
		return Best;
	}

	void FWatch::CaptainSets(EAlertState Alert)
	{
		bRaised = false; SinceOrder = 0.f; bGreenOrdered = Alert == EAlertState::Green;
		bHadThreat = bSaidClear = false; Quiet = 0.f; bFireKnown = SinceFired < FireSeconds;
		for (FHeld& H : Held) { H.Answered = FMath::Max(H.Answered, H.Level()); H.Noticing = H.Since = 0.f; }
	}

	void FWatch::Struck(int32 Facing, uint32 By, float Left, bool bShieldsUp, bool bBlast)
	{
		bStruck = true; Quiet = 0.f;
		if (Facing < 0 || Facing > 3) { return; }
		// (The first of a burst is the one told of: where it began.)
		if (!bStruckPlaced) { bStruckPlaced = true; StruckFacing = Facing; StruckBy = By; bStruckBare = !bShieldsUp; bStruckBlast = true; }
		// (Fired on besides, it is that which is told of.)
		bStruckBlast = bStruckBlast && bBlast;
		FacingLeft[Facing] = Left;
	}

	FString FWatch::Raise(const FShip& Ship)
	{
		if (Ship.Alert != EAlertState::Green || bRaise) { return FString(); }
		bRaise = bRaised = true;
		return Ship.bCaptainAway ? TEXT(" Yellow alert, shields up. Captain to the bridge.") : TEXT(" Yellow alert, shields up.");
	}

	void FWatch::Look(float Dt, TConstArrayView<FSeen> Seen, const FShip& Ship)
	{
		const double Sensors = FMath::Max(Ship.Sensors, 0.05f), Reach = SeeCm * Sensors;
		SinceOrder += Dt; SinceHit += Dt; SinceShieldTold += Dt; SinceRipple += Dt; SinceFired += Dt; Quiet += Dt;

		TSet<uint32> Here;
		for (const FSeen& S : Seen)
		{
			FHeld* H = Held.FindByPredicate([&](const FHeld& K) { return K.Id == S.Id; });
			const double Range = S.Local.Size(); bool bNewRipple = false;
			if (S.bHidden || S.bTrace)
			{
				// One that was in plain sight a moment ago, and near enough to be made out, has gone from the board: that is a
				// thing in itself. And a ripple where nothing was is another.
				const bool bVanished = H && !H->bTrace && H->Known >= EContactKnown::Kind && Range <= KindCm * Sensors;
				const bool bRipple = S.bTrace && (!H || !H->bTrace) && !bVanished && SinceRipple > 20.f;
				if (bVanished && !Ship.bAtWarp)
				{
					Say(EStation::Tactical, H->Subject() + TEXT(" has gone from the board, ") + SayBearing(S.Local) + TEXT(". She's cloaked, Captain.") + Raise(Ship), 1);
					SinceRipple = 0.f;
					Quiet = 0.f; bHadThreat = true;
				}
				if (S.bHidden) { continue; }   // (and is let go of, below)
				bNewRipple = bRipple;
			}
			else if (!H && !S.bDeclares && Range > Reach) { continue; }
			else if (H && !S.bDeclares && Range > Reach * 1.25) { continue; }
			Here.Add(S.Id);
			const bool bWasTrace = H && H->bTrace;
			if (!H)
			{
				H = &Held.AddDefaulted_GetRef();
				const int32 Was = Gone.IndexOfByPredicate([&](const FHeld& G) { return G.Id == S.Id; });
				if (Was != INDEX_NONE) { *H = Gone[Was]; Gone.RemoveAt(Was); H->Answered = ELevel::None; H->Noticing = H->Since = 0.f; }
				else { H->Id = S.Id; if (!S.bDeclares) { H->Number = ++LastNumber; } }
				H->bBack = Was != INDEX_NONE && H->bKindTold;
			}
			// (What a sweep of ours turns up is seen at once: we had all been waiting for it.)
			if (bNewRipple) { H->bRipple = true; H->Noticing = S.bSwept ? 1000.f : 0.f; }
			H->bBack = H->bBack || (bWasTrace && !S.bTrace && H->bKindTold);
			H->Local = S.Local; H->bOnFile = S.bOnFile || S.bScanned; H->bFound = S.bFound; H->Name = S.Name; H->Kind = S.Kind; H->bDeclares = S.bDeclares; H->bFoe = S.bFoe; H->bTrace = S.bTrace; H->Posture = S.Posture;
			// What was once made out is not forgotten while she is there to be seen.
			const EContactKnown Now = S.bTrace ? EContactKnown::Contact : S.bDeclares || S.bScanned || Range <= ReadCm * Sensors ? EContactKnown::Name
				: Range <= KindCm * Sensors ? (S.bOnFile ? EContactKnown::Name : EContactKnown::Kind) : EContactKnown::Contact;
			H->Known = FMath::Max(H->Known, Now);
		}
		for (FHeld& G : Gone) { G.Since += Dt; }
		Gone.RemoveAll([](const FHeld& G) { return G.Since > 600.f; });
		for (const FHeld& H : Held) { if (!Here.Contains(H.Id) && !H.bDeclares) { Gone.Add_GetRef(H).Since = 0.f; } }
		Held.RemoveAll([&](const FHeld& H) { return !Here.Contains(H.Id); });
		if (Gone.Num() == 0 && !Held.ContainsByPredicate([](const FHeld& H) { return !H.bDeclares; })) { LastNumber = 0; }

		Hits(Dt, Ship);
		Threats(Dt, Ship);
		Strangers(Dt, Ship);
		// (A captain who goes to green with the guns going knows that they are: it is only when they begin that it is news.)
		if (Ship.bFiring) { SinceFired = 0.f; } else if (SinceFired >= FireSeconds) { bFireKnown = false; }
		if (Ship.bFiring)
		{
			Quiet = 0.f; bHadThreat = true; bSaidClear = false;
			if (const FString More = bFireKnown ? FString() : Raise(Ship); !More.IsEmpty()) { Say(EStation::Tactical, TEXT("If we're shooting, we'll be shot at.") + More, 1); }
		}

		// Nobody on the board, and a good deal that says there is somebody. (Told to stand down all the same, the watch has said it once.)
		if (bUneasy)
		{
			Quiet = 0.f; bHadThreat = true; bSaidClear = false;
			if (!bToldUneasy && !Ship.bAtWarp && !(bGreenOrdered && SinceOrder < OrderSeconds))
			{
				bToldUneasy = true;
				if (const FString More = Raise(Ship); !More.IsEmpty()) { Say(EStation::Tactical, TEXT("I can't show you anybody, Captain, but I don't like it.") + More, 1); }
			}
		}

		// Quiet again. What the watch raised it lowers; what the captain ordered is the captain's to lower, and is only told of.
		if (Worst() != ELevel::None) { Quiet = 0.f; bHadThreat = true; bSaidClear = false; }
		// (One that would do us harm may still be there, a long way off: then it is not the board that is clear.)
		const FHeld* Far = Held.FindByPredicate([](const FHeld& H) { return H.IsFoe(); });
		const FString Clear = Far ? Far->Subject() + TEXT(" is keeping her distance, Captain.") : FString(TEXT("The board's clear, Captain."));
		if (Ship.Alert == EAlertState::Green) { bRaised = bRaised && bRaise; }
		else if (bRaised && Ship.Alert == EAlertState::Yellow && Quiet >= QuietSeconds)
		{
			bRaised = false; bStandDown = true; bHadThreat = false;
			Say(EStation::Tactical, Clear + TEXT(" Standing down to green, shields lowered."), 0);
		}
		else if (!bRaised && bHadThreat && !bSaidClear && Quiet >= ClearSeconds)
		{
			bSaidClear = true; bHadThreat = false;
			Say(EStation::Tactical, Clear + TEXT(" We can stand down when you give the word."), 0);
		}
	}

	void FWatch::Hits(float Dt, const FShip& Ship)
	{
		static const TCHAR* Sides[4] = { TEXT("forward"), TEXT("aft"), TEXT("port"), TEXT("starboard") };
		static const TCHAR* Where[4] = { TEXT("forward"), TEXT("aft"), TEXT("on the port side"), TEXT("on the starboard side") };
		if (bStruck)
		{
			StruckFor += Dt; bHadThreat = bHadThreat || bStruckPlaced; bSaidClear = false;
			const bool bOrdered = bGreenOrdered && SinceOrder < OrderSeconds;
			// (A blow is felt sooner than a thing on a screen is read.)
			if (StruckFor >= Delay(Ship.Wits) * 0.4f)
			{
				const FHeld* Who = StruckBy ? Find(StruckBy) : nullptr;
				// (One word for a fight, the first blow after half a minute without; the shields are told of as they go.)
				const bool bTell = bStruckPlaced && SinceHit > 30.f, bKnown = Who && Who->Answered >= ELevel::Firing;
				if (bStruckPlaced) { SinceHit = 0.f; }
				const FString More = bOrdered ? FString() : Raise(Ship);
				if (bTell)
				{
					const FString By = bKnown ? FString(bStruckBare || FacingLeft[StruckFacing] <= 0.02f ? TEXT("") : TEXT(" The shields are holding.")) : Who && !Who->bTrace ? TEXT(" ") + Who->Subject() + TEXT(" is firing on us.") : FString(bStruckBlast ? TEXT("") : TEXT(" I can't see who's firing."));
					Say(EStation::Tactical, FString::Printf(TEXT("We're hit %s%s.%s%s"), Where[StruckFacing], bStruckBare ? TEXT(", with the shields down") : TEXT(""), *By, *More), 2);
					// (Said once: that she fires is not told of again as something seen.)
					if (Who) { FHeld& H = Held[(int32)(Who - Held.GetData())]; H.Answered = ELevel::Firing; H.Since = 0.f; }
				}
				else if (!More.IsEmpty()) { Say(EStation::Tactical, TEXT("The hull's taking a beating.") + More, 1); }
				bStruck = bStruckPlaced = false; StruckFor = 0.f;
			}
		}
		// Each shield once as it runs low and once as it goes, a few seconds between any two.
		for (int32 f = 0; f < 4; ++f)
		{
			if (FacingLeft[f] > 0.6f) { FacingTold[f] = 0; continue; }
			const int32 Now = FacingLeft[f] <= 0.02f ? 2 : FacingLeft[f] <= 0.35f ? 1 : 0;
			if (Now <= FacingTold[f] || SinceShieldTold < 4.f || Ship.Alert == EAlertState::Green) { continue; }
			FacingTold[f] = Now; SinceShieldTold = 0.f;
			Say(EStation::Tactical, Now == 2 ? FString::Printf(TEXT("The %s shield is gone, Captain. Put another side to them."), Sides[f])
				: FString::Printf(TEXT("The %s shield is at %d percent."), Sides[f], FMath::RoundToInt(FacingLeft[f] * 100.f)), Now);
		}
		// (Struck no more, the shields come back of themselves.)
		if (!bStruck && Quiet > 8.f) { for (float& L : FacingLeft) { L = 1.f; } }
	}

	void FWatch::Threats(float Dt, const FShip& Ship)
	{
		for (FHeld& H : Held)
		{
			const ELevel L = H.Level();
			if (L <= H.Answered && H.bRipple)
			{
				// (Nobody shouts at the first flicker. How soon they are sure of it is how good they are; and what they have of it by the
				// time she is in the open counts there.)
				if (!Ship.bAtWarp) { H.Noticing += Dt; }
				if (H.Noticing < Delay(Ship.Wits)) { continue; }
				H.bRipple = false; H.Noticing = 0.f;
				if (SinceRipple <= 20.f) { continue; }
				// (It is told of, and is not worth going against an order just given.)
				const FString More = bGreenOrdered && SinceOrder < OrderSeconds ? FString() : Raise(Ship);
				Say(EStation::Tactical, TEXT("There's something out there, ") + SayBearing(H.Local) + TEXT(", close: a ripple, no more. I can't lock on to it.") + More, 1);
				SinceRipple = Quiet = 0.f; bHadThreat = true;
				continue;
			}
			if (L <= H.Answered)
			{
				// Lower than it was for half a minute, and the next time it rises it is news again.
				H.Noticing = 0.f; H.Since = L < H.Answered ? H.Since + Dt : 0.f;
				if (H.Since > 30.f) { H.Answered = L; H.Since = 0.f; }
				continue;
			}
			H.Noticing += Dt;
			if (H.Noticing < Delay(Ship.Wits) || Ship.bAtWarp) { continue; }
			H.Answered = L; H.Noticing = H.Since = 0.f; H.bRipple = false;
			// ("A Klingon D7" the first time, and "the Klingon D7" after.)
			const FString Who = H.bKindTold || H.Known >= EContactKnown::Name ? H.Subject() : Capital(WithArticle(H.Kind));
			const FString Lying = H.bKindTold ? H.Subject() + TEXT(" again") : Capital(WithArticle(H.Kind));
			H.bTold = H.bKindTold = true; H.bBack = false;
			const FString At = SayBearing(H.Local) + TEXT(", ") + SayRange(H.RangeCm());
			FString Text;
			switch (L)
			{
			case ELevel::Foe: Text = Lying + TEXT(", Captain, ") + At + TEXT(". She's only lying there, so far."); break;
			case ELevel::Closing: Text = Who + TEXT(" is coming for us, ") + At + TEXT("."); break;
			case ELevel::Charging: Text = Who + TEXT(" is charging weapons, ") + At + TEXT("."); break;
			default: Text = Who + TEXT(" is firing!"); break;
			}
			const FString More = Raise(Ship);
			Say(EStation::Tactical, Text + More, L >= ELevel::Charging ? 2 : 1);
		}
	}

	/** "Two", "Five", "14". */
	static FString Count(int32 N)
	{
		static const TCHAR* Words[] = { TEXT("No"), TEXT("One"), TEXT("Two"), TEXT("Three"), TEXT("Four"), TEXT("Five"), TEXT("Six"), TEXT("Seven"), TEXT("Eight"), TEXT("Nine"), TEXT("Ten") };
		return N >= 0 && N < (int32)UE_ARRAY_COUNT(Words) ? FString(Words[N]) : FString::FromInt(N);
	}

	/** "Klingon D7s", "Romulan Birds-of-Prey". */
	static FString Plural(const FString& Kind)
	{
		if (Kind.EndsWith(TEXT("Bird-of-Prey"))) { return Kind.LeftChop(12) + TEXT("Birds-of-Prey"); }
		return Kind + (Kind.EndsWith(TEXT("s")) || Kind.EndsWith(TEXT("x")) ? TEXT("es") : TEXT("s"));
	}

	/** "a Klingon D7", "two Klingon D7s and an Orion raider": those of them that are made out, by name where there is one. */
	static FString ListOf(const TArray<FHeld*>& Ships)
	{
		TArray<FString> Parts; TArray<TPair<FString, int32>> Kinds;
		for (const FHeld* H : Ships)
		{
			if (H->Known == EContactKnown::Name) { Parts.Add(TEXT("the ") + H->Name); continue; }
			if (H->Known != EContactKnown::Kind) { continue; }
			TPair<FString, int32>* K = Kinds.FindByPredicate([&](const TPair<FString, int32>& P) { return P.Key == H->Kind; });
			if (K) { ++K->Value; } else { Kinds.Emplace(H->Kind, 1); }
		}
		for (const TPair<FString, int32>& K : Kinds) { Parts.Add(K.Value == 1 ? WithArticle(K.Key) : Count(K.Value).ToLower() + TEXT(" ") + Plural(K.Key)); }
		FString Text;
		for (int32 i = 0; i < Parts.Num(); ++i) { Text += (i == 0 ? TEXT("") : i == Parts.Num() - 1 ? TEXT(" and ") : TEXT(", ")) + Parts[i]; }
		return Text;
	}

	void FWatch::Strangers(float Dt, const FShip& Ship)
	{
		// Ships that do not say who they are, and mean nothing by it that can be seen. One word for as many as turn up together.
		TArray<FHeld*> New, Clearer, Back;
		for (FHeld& H : Held)
		{
			if (H.bDeclares || H.bTrace || H.Answered != ELevel::None || H.Level() != ELevel::None) { continue; }
			// (One that comes back is worth a word near by, and not at the edge of the sensors.)
			if (H.bBack && H.RangeCm() > KindCm) { H.bBack = false; }
			if (!H.bTold) { New.Add(&H); } else if (!H.bKindTold && H.Known >= EContactKnown::Kind) { Clearer.Add(&H); } else if (H.bBack) { Back.Add(&H); }
		}
		if ((New.Num() == 0 && Clearer.Num() == 0 && Back.Num() == 0) || Ship.bAtWarp || Ship.bLow) { Gather = 0.f; return; }
		Gather += Dt;
		if (Gather < 1.5f + Delay(Ship.Wits)) { return; }
		Gather = 0.f;
		// (One thing at a time, and the rest of it in its turn.)
		TArray<FHeld*>& Of = New.Num() > 0 ? New : Clearer.Num() > 0 ? Clearer : Back;
		Of.Sort([](const FHeld& A, const FHeld& B) { return A.RangeCm() < B.RangeCm(); });
		const FHeld& First = *Of[0]; const int32 N = Of.Num();
		const FString At = SayBearing(First.Local) + TEXT(", ") + SayRange(First.RangeCm()), List = ListOf(Of);
		int32 Named = 0, MadeOut = 0; for (const FHeld* H : Of) { Named += H->Known == EContactKnown::Name; MadeOut += H->Known >= EContactKnown::Kind; }
		const TCHAR* None = N == 2 ? TEXT("Neither") : TEXT("None of them");
		FString Text;
		if (&Of == &New && N == 1)
		{
			Text = Named > 0 ? Capital(List) + TEXT(", ") + At + (First.bFound ? TEXT(". There she is.") : First.bOnFile ? TEXT(". We've met her before.") : TEXT(", by the name on her hull."))
				: MadeOut > 0 ? Capital(List) + TEXT(", ") + At + TEXT(". She gives no name.") : TEXT("A contact, ") + At + TEXT(". She gives no name, and she's too far off to make out.");
		}
		else if (&Of == &New)
		{
			Text = FString::Printf(TEXT("%s contacts, the nearest %s%s."), *Count(N), *At, MadeOut > 0 ? *(TEXT(": ") + List) : TEXT(""));
			if (MadeOut == 0) { Text += FString::Printf(TEXT(" %s gives a name, and they're too far off to make out."), None); }
			else if (MadeOut < N) { Text += N - MadeOut == 1 ? TEXT(" The other is too far off to make out.") : TEXT(" The others are too far off to make out."); }
			else if (Named == 0) { Text += FString::Printf(TEXT(" %s gives a name."), None); }
		}
		else if (&Of == &Clearer && N == 1)
		{
			Text = Named > 0 ? FString::Printf(TEXT("Contact %d is %s%s"), First.Number, *List, First.bFound ? TEXT(". There she is.") : First.bOnFile ? TEXT(". We've met her before.") : TEXT(", by the name on her hull."))
				: First.Kind == Unidentified ? FString::Printf(TEXT("I can make out contact %d now, and she's no design we have a record of."), First.Number)
				: FString::Printf(TEXT("I can make out contact %d now: %s."), First.Number, *List);
		}
		else if (&Of == &Clearer && !Of.ContainsByPredicate([](const FHeld* H) { return H->Known != EContactKnown::Kind || H->Kind != Unidentified; }))
		{
			Text = FString::Printf(TEXT("I can make %s of them out now, and they're no design we have a record of."), *Count(N).ToLower());
		}
		else if (&Of == &Clearer) { Text = FString::Printf(TEXT("I can make %s of them out now: %s."), *Count(N).ToLower(), *List); }
		else { Text = N == 1 ? FString::Printf(TEXT("%s is back on the board, %s."), *First.Subject(), *At) : FString::Printf(TEXT("%s of them are back on the board, the nearest %s."), *Count(N), *At); }
		for (FHeld* H : Of) { H->bTold = true; H->bKindTold = H->Known >= EContactKnown::Kind; H->bBack = false; }
		Say(EStation::Science, Text, 0);
	}
}

// ---------------------------------------------------------------------------------------------------------------------

UContactWatchComponent::UContactWatchComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

UContactWatchComponent* UContactWatchComponent::Of(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	if (!World) { return nullptr; }
	for (TActorIterator<AStarshipPawn> It(World); It; ++It) { if (!It->IsShuttle() && It->Watch) { return It->Watch; } }
	return nullptr;
}

double UContactWatchComponent::RangeCm(const AActor* From, const AActor* A)
{
	const ASpaceVessel* V = Cast<ASpaceVessel>(A);
	return From && A ? FMath::Max(FVector::Dist(From->GetActorLocation(), A->GetActorLocation()) - (V ? (double)V->GetBoundingRadiusCm() : 0.0), 1.0) : 0.0;
}

FString UContactWatchComponent::Label(const UObject* Context, const AActor* A)
{
	if (!A) { return FString(); }
	if (A->IsA<AReadingMark>()) { if (const UReadingsComponent::FHeld* H = UReadingsComponent::FindIn(Context, A)) { return UReadingsComponent::LabelOf(*H); } }
	if (const ASpaceTarget* T = Cast<ASpaceTarget>(A)) { return T->GetDisplayName(); }
	const ASpaceVessel* V = Cast<ASpaceVessel>(A);
	// (A world and a star by the names that they have been given, and not by what they are called in the level.)
	if (const APlanetBody* World = Cast<APlanetBody>(A)) { return World->GetDisplayName(); }
	if (const AStarBody* Star = Cast<AStarBody>(A); Star && !Star->StarName.IsEmpty()) { return Star->StarName; }
	if (!V) { return A->GetActorNameOrLabel(); }
	const UContactWatchComponent* W = V->Declares() ? nullptr : Of(Context);
	if (!W) { return V->GetDisplayName(); }
	const SlonkWatch::FHeld* H = W->Find(V);
	return H ? H->Label() : FString(TEXT("Unknown contact"));
}

EContactKnown UContactWatchComponent::KnownOf(const UObject* Context, const AActor* A)
{
	const ASpaceVessel* V = Cast<ASpaceVessel>(A);
	if (V && V->bReading && UReadingsComponent::IsUnknown(Context, V)) { return EContactKnown::Contact; }
	const UContactWatchComponent* W = !V || V->Declares() ? nullptr : Of(Context);
	if (!W) { return EContactKnown::Name; }
	const SlonkWatch::FHeld* H = W->Find(V);
	return !H ? EContactKnown::Nothing : H->bTrace ? EContactKnown::Contact : H->Known;
}

bool UContactWatchComponent::Has(const UObject* Context, const AActor* A)
{
	const ASpaceVessel* V = Cast<ASpaceVessel>(A);
	if (!V || V->Declares()) { return true; }
	const UContactWatchComponent* W = Of(Context);
	return !W || W->Find(V) != nullptr;
}

const SlonkWatch::FHeld* UContactWatchComponent::Find(const AActor* A) const { const FNote* N = A ? Notes.Find(A) : nullptr; return N ? Watch.Find(N->Id) : nullptr; }

UContactWatchComponent::FNote& UContactWatchComponent::Note(const AActor* A)
{
	if (FNote* N = Notes.Find(A)) { return *N; }
	FNote& N = Notes.Add(A); N.Id = ++LastId;
	// (One scanned on another day is in the science log by her own name, which the watch then knows her by.)
	const ASpaceVessel* V = Cast<ASpaceVessel>(A);
	const UGameInstance* Game = V && !V->Declares() && GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	const UScienceLogSubsystem* Log = Game ? Game->GetSubsystem<UScienceLogSubsystem>() : nullptr;
	N.bOnFile = Log && Log->IsScanned(UScienceScannerComponent::KeyFor(V, V->GetDisplayName()));
	return N;
}

const SlonkWatch::FHeld* UContactWatchComponent::Threat(AActor** OutActor) const
{
	const SlonkWatch::FHeld* H = Watch.Threat();
	if (OutActor) { const TWeakObjectPtr<AActor>* A = H ? Actors.Find(H->Id) : nullptr; *OutActor = A ? A->Get() : nullptr; }
	return H;
}

void UContactWatchComponent::Struck(int32 Facing, const AActor* By, float Left, bool bShieldsUp, bool bBlast)
{
	// (A torpedo's owner fired it.)
	const AActor* Who = By && !By->IsA<ASpaceVessel>() && By->GetOwner() ? By->GetOwner() : By;
	Watch.Struck(Facing, Who ? Note(Who).Id : 0, Left, bShieldsUp, bBlast);
}

void UContactWatchComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Timer += DeltaTime;
	if (Timer >= 0.2f) { const float Dt = Timer; Timer = 0.f; Look(Dt); }
}

void UContactWatchComponent::Look(float Dt)
{
	using namespace SlonkWatch;
	AStarshipPawn* Ship = Cast<AStarshipPawn>(GetOwner());
	if (!Ship || Ship->IsShuttle() || !Ship->Systems || !GetWorld()) { return; }
	UShipSystemsComponent* Systems = Ship->Systems;

	FShip Us;
	Us.Alert = Systems->GetAlert();
	Us.bAtWarp = Ship->WarpDrive && Ship->WarpDrive->IsWarpEngaged();
	Us.bLow = Ship->Movement && (Ship->Movement->bLanded || Ship->Movement->IsLow());
	Us.bCaptainAway = !Systems->CaptainHasConn();
	Us.Wits = Systems->WatchWits();
	Us.Sensors = Ship->Scanner ? Ship->Scanner->RangeScale : 1.f;
	if (const UStarshipWeaponsComponent* Guns = Ship->Weapons)
	{
		const ASpaceVessel* At = Cast<ASpaceVessel>(Guns->IsFiringPhasers() ? Guns->PhaserTarget() : Guns->LockedTarget.Get());
		Us.bFiring = At && !At->IsDying() && (Guns->IsFiringPhasers() || Guns->GetTorpedoesFired() > TorpedoesSeen);
		TorpedoesSeen = Guns->GetTorpedoesFired();
	}

	TArray<FSeen> Seen; Actors.Reset();
	for (auto It = Notes.CreateIterator(); It; ++It) { if (!It.Key().IsValid()) { It.RemoveCurrent(); } }
	const FTransform& T = Ship->GetActorTransform();
	TArray<TPair<FVector, double>> Worlds; bool bWorlds = false;
	for (TActorIterator<ASpaceVessel> It(GetWorld()); It; ++It)
	{
		ASpaceVessel* V = *It;
		const AProceduralStarship* Craft = Cast<AProceduralStarship>(V);
		if (V->bReading || V->IsDying() || V->IsActorBeingDestroyed() || (Craft && Craft->IsAway())) { continue; }
		// Those that say who they are and mean no harm need no watching: their names are on every list.
		const EVesselPosture Posture = V->GetPosture();
		const SlonkCloak::EContact Contact = SlonkCloak::Observe(V, Ship);
		if (V->Declares() && Posture == EVesselPosture::Passive && Contact == SlonkCloak::EContact::Track && !Find(V)) { continue; }
		const FNote& Known = Note(V);
		FSeen& S = Seen.AddDefaulted_GetRef();
		S.Id = Known.Id;
		// (To her near side, as every range is given.)
		S.Local = T.InverseTransformPositionNoScale(V->GetActorLocation()).GetSafeNormal() * RangeCm(Ship, V);
		S.Name = V->GetDisplayName(); S.Kind = KindOf(*V);
		S.bDeclares = V->Declares(); S.bFoe = V->IsSwornFoe(); S.bScanned = Known.bScanned; S.bOnFile = Known.bOnFile; S.bFound = Known.bFound;
		S.bTrace = Contact == SlonkCloak::EContact::Trace; S.bHidden = Contact == SlonkCloak::EContact::Lost;
		if (const AProceduralStarship* Other = Cast<AProceduralStarship>(V)) { S.bSwept = Other->HasSweepReturn(Ship); }
		// (One that we have not seen yet, and that has a world between her and us, we do not see now. Where she goes who is on the board
		// already is known well enough, though it be behind a moon.)
		if (!S.bDeclares && !S.bHidden && !Find(V))
		{
			// (Down in a hollow we may be lower than the world is wide, and have the sky over us all the same.)
			if (!bWorlds) { bWorlds = true; for (TActorIterator<APlanetBody> W(GetWorld()); W; ++W) { Worlds.Add({ W->GetActorLocation(), FMath::Clamp(FVector::Dist(W->GetActorLocation(), Ship->GetActorLocation()) - 100.0, 0.0, W->GetRadiusCm()) }); } }
			S.bHidden = Worlds.ContainsByPredicate([&](const TPair<FVector, double>& W) { return SlonkSnare::IsBehind(Ship->GetActorLocation(), V->GetActorLocation(), W.Key, W.Value); });
		}
		S.Posture = Posture;
		Actors.Add(S.Id, V);
	}
	Watch.Look(Dt, Seen, Us);

	const FLinearColor Colors[3] = { FLinearColor(0.75f, 0.9f, 1.f), FLinearColor(1.f, 0.85f, 0.4f), FLinearColor(1.f, 0.45f, 0.35f) };
	TArray<FLine> Lines = MoveTemp(Watch.Lines); Watch.Lines.Reset();
	const bool bRaise = Watch.bRaise, bStandDown = Watch.bStandDown; Watch.bRaise = Watch.bStandDown = false;
	if (bRaise) { Systems->SetAlert(EAlertState::Yellow, true); }
	if (bStandDown) { Systems->SetAlert(EAlertState::Green, true); }
	// (With the captain out of the chair, whoever has the conn does the telling.)
	for (const FLine& L : Lines) { Systems->Report(Us.bCaptainAway && L.Grade > 0 ? Systems->ConnStation() : L.From, L.Text, Colors[FMath::Clamp(L.Grade, 0, 2)], EReportGrade(FMath::Clamp(L.Grade, 0, 2))); }
}
