#include "ContactWatch.h"

#include "BorgCube.h"
#include "CloakContact.h"
#include "CrewRoster.h"
#include "EngineUtils.h"
#include "SpaceTarget.h"
#include "StarshipMovementComponent.h"
#include "StarshipPawn.h"
#include "ScienceScannerComponent.h"
#include "VesselDesign.h"
#include "StarshipWeaponsComponent.h"
#include "WarpDriveComponent.h"

namespace SlonkWatch
{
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
		if (Class == EStarshipClass::Auto || Class == EStarshipClass::Visitor) { return TEXT("unidentified vessel"); }
		if (Class == EStarshipClass::Freighter) { return TEXT("freighter"); }
		const FString Name = SlonkDesign::ClassName(Class);
		// (The other peoples' classes carry their people's name already, but for a few.)
		const TCHAR* People = SlonkDesign::IsKlingon(Class) ? TEXT("Klingon ") : SlonkDesign::IsRomulan(Class) ? TEXT("Romulan ") : nullptr;
		if (People) { return Name.StartsWith(People) ? Name : People + Name; }
		return SlonkDesign::IsFleetClass(Class) ? Name + TEXT("-class starship") : Name;
	}

	// -----------------------------------------------------------------------------------------------------------------

	ELevel FHeld::Level(float Sensors) const
	{
		// What cannot be made out cannot be seen to mean harm.
		if (bTrace || Known < EContactKnown::Kind) { return ELevel::None; }
		switch (Posture)
		{
		case EVesselPosture::Firing: return ELevel::Firing;
		case EVesselPosture::Charging: return ELevel::Charging;
		case EVesselPosture::Closing: return ELevel::Closing;
		default: return bFoe && RangeCm() <= KindCm * Sensors ? ELevel::Foe : ELevel::None;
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
		return Known >= EContactKnown::Kind ? TEXT("The ") + Kind : FString::Printf(TEXT("Contact %d"), Number);
	}

	const FHeld* FWatch::Threat() const
	{
		const FHeld* Best = nullptr; ELevel At = ELevel::None;
		for (const FHeld& H : Held)
		{
			const ELevel L = H.Level(LastSensors);
			if (L > At || (Best && L == At && H.RangeCm() < Best->RangeCm())) { Best = &H; At = L; }
		}
		return Best;
	}

	void FWatch::CaptainSets(EAlertState Alert)
	{
		bRaised = false; SinceOrder = 0.f; bGreenOrdered = Alert == EAlertState::Green;
		bHadThreat = bSaidClear = false; Quiet = 0.f;
		for (FHeld& H : Held) { H.Answered = FMath::Max(H.Answered, H.Level(LastSensors)); H.Noticing = H.Since = 0.f; }
	}

	void FWatch::Struck(int32 Facing, uint32 By, float Left, bool bShieldsUp)
	{
		bStruck = true; Quiet = 0.f;
		if (Facing < 0 || Facing > 3) { return; }
		// (The first of a burst is the one told of: where it began.)
		if (!bStruckPlaced) { bStruckPlaced = true; StruckFacing = Facing; StruckBy = By; bStruckBare = !bShieldsUp; }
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
		LastSensors = FMath::Max(Ship.Sensors, 0.05f);
		const double Reach = SeeCm * LastSensors;
		SinceOrder += Dt; SinceHit += Dt; SinceShieldTold += Dt; SinceRipple += Dt; Quiet += Dt;

		TSet<uint32> Here;
		for (const FSeen& S : Seen)
		{
			FHeld* H = Held.FindByPredicate([&](const FHeld& K) { return K.Id == S.Id; });
			const double Range = S.Local.Size();
			if (S.bHidden || S.bTrace)
			{
				// One that was in plain sight a moment ago, and near enough to be made out, has gone from the board: that is a
				// thing in itself. And a ripple where nothing was is another.
				const bool bVanished = H && !H->bTrace && H->Known >= EContactKnown::Kind && Range <= KindCm * LastSensors;
				const bool bRipple = S.bTrace && (!H || !H->bTrace) && !bVanished && SinceRipple > 20.f;
				if ((bVanished || bRipple) && !Ship.bAtWarp)
				{
					const FString What = bVanished ? H->Subject() + TEXT(" has gone from the board, ") + SayBearing(S.Local) + TEXT(". She's cloaked, Captain.")
						: TEXT("There's something out there, ") + SayBearing(S.Local) + TEXT(", close: a ripple, no more. I can't lock on to it.");
					const FString More = Raise(Ship);
					Say(EStation::Tactical, What + More, 1);
					SinceRipple = 0.f;
					Quiet = 0.f; bHadThreat = true;
				}
				if (S.bHidden) { continue; }   // (and is let go of, below)
			}
			else if (!H && !S.bDeclares && Range > Reach) { continue; }
			else if (H && !S.bDeclares && Range > Reach * 1.25) { continue; }
			Here.Add(S.Id);
			if (!H) { H = &Held.AddDefaulted_GetRef(); H->Id = S.Id; if (!S.bDeclares) { H->Number = ++LastNumber; } }
			H->Local = S.Local; H->Name = S.Name; H->Kind = S.Kind; H->bDeclares = S.bDeclares; H->bFoe = S.bFoe; H->bTrace = S.bTrace; H->Posture = S.Posture;
			// What was once made out is not forgotten while she is there to be seen.
			const EContactKnown Now = S.bTrace ? EContactKnown::Contact : S.bDeclares || S.bScanned || Range <= ReadCm * LastSensors ? EContactKnown::Name
				: Range <= KindCm * LastSensors ? EContactKnown::Kind : EContactKnown::Contact;
			H->Known = FMath::Max(H->Known, Now);
		}
		Held.RemoveAll([&](const FHeld& H) { return !Here.Contains(H.Id); });
		if (!Held.ContainsByPredicate([](const FHeld& H) { return !H.bDeclares; })) { LastNumber = 0; }

		Hits(Dt, Ship);
		Threats(Dt, Ship);
		Strangers(Dt, Ship);
		if (Ship.bFiring)
		{
			Quiet = 0.f; bHadThreat = true; bSaidClear = false;
			if (const FString More = Raise(Ship); !More.IsEmpty()) { Say(EStation::Tactical, TEXT("If we're shooting, we'll be shot at.") + More, 1); }
		}

		// Quiet again. What the watch raised it lowers; what the captain ordered is the captain's to lower, and is only told of.
		if (Worst() != ELevel::None) { Quiet = 0.f; bHadThreat = true; bSaidClear = false; }
		if (Ship.Alert == EAlertState::Green) { bRaised = bRaised && bRaise; }
		else if (bRaised && Ship.Alert == EAlertState::Yellow && Quiet >= QuietSeconds)
		{
			bRaised = false; bStandDown = true; bHadThreat = false;
			Say(EStation::Tactical, TEXT("The board's clear, Captain. Standing down to green, shields lowered."), 0);
		}
		else if (!bRaised && bHadThreat && !bSaidClear && Quiet >= ClearSeconds)
		{
			bSaidClear = true; bHadThreat = false;
			Say(EStation::Tactical, TEXT("The board's clear, Captain. We can stand down when you give the word."), 0);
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
					const FString By = bKnown ? FString(bStruckBare || FacingLeft[StruckFacing] <= 0.02f ? TEXT("") : TEXT(" The shields are holding.")) : Who && !Who->bTrace ? TEXT(" ") + Who->Subject() + TEXT(" is firing on us.") : FString(TEXT(" I can't see who's firing."));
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
			const ELevel L = H.Level(LastSensors);
			if (L <= H.Answered)
			{
				// Lower than it was for half a minute, and the next time it rises it is news again.
				H.Noticing = 0.f; H.Since = L < H.Answered ? H.Since + Dt : 0.f;
				if (H.Since > 30.f) { H.Answered = L; H.Since = 0.f; }
				continue;
			}
			H.Noticing += Dt;
			if (H.Noticing < Delay(Ship.Wits) || Ship.bAtWarp) { continue; }
			H.Answered = L; H.Noticing = H.Since = 0.f;
			// ("A Klingon D7" the first time, and "the Klingon D7" after.)
			const FString Who = H.bTold || H.Known >= EContactKnown::Name ? H.Subject() : Capital(WithArticle(H.Kind));
			H.bTold = H.bKindTold = true;
			const FString At = SayBearing(H.Local) + TEXT(", ") + SayRange(H.RangeCm());
			FString Text;
			switch (L)
			{
			case ELevel::Foe: Text = Capital(WithArticle(H.Kind)) + TEXT(", Captain, ") + At + TEXT(". She's only lying there, so far."); break;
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

	void FWatch::Strangers(float Dt, const FShip& Ship)
	{
		// Ships that do not say who they are, and mean nothing by it that can be seen. One word for as many as turn up together.
		TArray<FHeld*> New, Clearer;
		for (FHeld& H : Held)
		{
			if (H.bDeclares || H.bTrace || H.Answered != ELevel::None || H.Level(LastSensors) != ELevel::None) { continue; }
			if (!H.bTold) { New.Add(&H); } else if (!H.bKindTold && H.Known >= EContactKnown::Kind) { Clearer.Add(&H); }
		}
		if ((New.Num() == 0 && Clearer.Num() == 0) || Ship.bAtWarp || Ship.bLow) { Gather = 0.f; return; }
		Gather += Dt;
		if (Gather < 1.5f + Delay(Ship.Wits)) { return; }
		Gather = 0.f;
		auto Nearer = [](const FHeld& A, const FHeld& B) { return A.RangeCm() < B.RangeCm(); };
		if (New.Num() > 0)
		{
			New.Sort(Nearer);
			const FHeld& First = *New[0];
			bool bKinds = true; for (const FHeld* H : New) { bKinds = bKinds && H->Known >= EContactKnown::Kind && H->Kind == First.Kind; }
			const FString At = SayBearing(First.Local) + TEXT(", ") + SayRange(First.RangeCm());
			FString Text;
			if (New.Num() == 1) { Text = bKinds ? Capital(WithArticle(First.Kind)) + TEXT(", ") + At + TEXT(". She gives no name.") : TEXT("A contact, ") + At + TEXT(". She gives no name, and she's too far off to make out."); }
			else { Text = FString::Printf(TEXT("%s contacts, the nearest %s. %s gives a name%s."), *Count(New.Num()), *At, New.Num() == 2 ? TEXT("Neither") : TEXT("None of them"), bKinds ? TEXT("") : TEXT(", and they're too far off to make out")); }
			for (FHeld* H : New) { H->bTold = true; H->bKindTold = bKinds; }
			Say(EStation::Science, Text, 0);
			return;   // (and the rest of it in its turn)
		}
		Clearer.Sort(Nearer);
		const FString Kind = Clearer[0]->Kind; int32 Same = 0;
		for (FHeld* H : Clearer) { if (H->Kind == Kind) { ++Same; H->bKindTold = true; } }
		if (Same == 1) { Say(EStation::Science, FString::Printf(TEXT("I can make out contact %d now: %s."), Clearer[0]->Number, *WithArticle(Kind)), 0); }
		else { Say(EStation::Science, FString::Printf(TEXT("I can make %s of them out now, and each is %s."), *Count(Same).ToLower(), *WithArticle(Kind)), 0); }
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
	if (const ASpaceTarget* T = Cast<ASpaceTarget>(A)) { return T->GetDisplayName(); }
	const ASpaceVessel* V = Cast<ASpaceVessel>(A);
	if (!V) { return A->GetActorNameOrLabel(); }
	const UContactWatchComponent* W = V->Declares() ? nullptr : Of(Context);
	if (!W) { return V->GetDisplayName(); }
	const SlonkWatch::FHeld* H = W->Find(V);
	return H ? H->Label() : FString(TEXT("Unknown contact"));
}

bool UContactWatchComponent::Has(const UObject* Context, const AActor* A)
{
	const ASpaceVessel* V = Cast<ASpaceVessel>(A);
	if (!V || V->Declares()) { return true; }
	const UContactWatchComponent* W = Of(Context);
	return !W || W->Find(V) != nullptr;
}

const SlonkWatch::FHeld* UContactWatchComponent::Find(const AActor* A) const { return A ? Watch.Find(A->GetUniqueID()) : nullptr; }

const SlonkWatch::FHeld* UContactWatchComponent::Threat(AActor** OutActor) const
{
	const SlonkWatch::FHeld* H = Watch.Threat();
	if (OutActor) { const TWeakObjectPtr<AActor>* A = H ? Actors.Find(H->Id) : nullptr; *OutActor = A ? A->Get() : nullptr; }
	return H;
}

void UContactWatchComponent::Struck(int32 Facing, const AActor* By, float Left, bool bShieldsUp)
{
	// (A torpedo's owner fired it.)
	const AActor* Who = By && !By->IsA<ASpaceVessel>() && By->GetOwner() ? By->GetOwner() : By;
	Watch.Struck(Facing, Who ? Who->GetUniqueID() : 0, Left, bShieldsUp);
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
		const ASpaceVessel* At = Cast<ASpaceVessel>(Guns->LockedTarget);
		Us.bFiring = At && !At->IsDying() && (Guns->IsFiringPhasers() || Guns->GetTorpedoesFired() > TorpedoesSeen);
		TorpedoesSeen = Guns->GetTorpedoesFired();
	}

	TArray<FSeen> Seen; Actors.Reset();
	const FTransform& T = Ship->GetActorTransform();
	for (TActorIterator<ASpaceVessel> It(GetWorld()); It; ++It)
	{
		ASpaceVessel* V = *It;
		const AProceduralStarship* Craft = Cast<AProceduralStarship>(V);
		if (V->IsDying() || V->IsActorBeingDestroyed() || (Craft && Craft->IsAway())) { continue; }
		// Those that say who they are and mean no harm need no watching: their names are on every list.
		const EVesselPosture Posture = V->GetPosture();
		const SlonkCloak::EContact Contact = SlonkCloak::Observe(V, Ship);
		if (V->Declares() && Posture == EVesselPosture::Passive && Contact == SlonkCloak::EContact::Track && !Watch.Find(V->GetUniqueID())) { continue; }
		FSeen& S = Seen.AddDefaulted_GetRef();
		S.Id = V->GetUniqueID();
		// (To her near side, as every range is given.)
		S.Local = T.InverseTransformPositionNoScale(V->GetActorLocation()).GetSafeNormal() * RangeCm(Ship, V);
		S.Name = V->GetDisplayName(); S.Kind = KindOf(*V);
		S.bDeclares = V->Declares(); S.bFoe = V->IsSwornFoe(); S.bScanned = Scanned.Contains(V);
		S.bTrace = Contact == SlonkCloak::EContact::Trace; S.bHidden = Contact == SlonkCloak::EContact::Lost;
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
	for (const FLine& L : Lines) { Systems->Report(Us.bCaptainAway && L.Grade > 0 ? Systems->ConnStation() : L.From, L.Text, Colors[FMath::Clamp(L.Grade, 0, 2)]); }
}
