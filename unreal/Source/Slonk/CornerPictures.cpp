// Slonk - the corner display's tabs as drawings (OkudaInk.h). Every line and every light on them is a figure of the ship's, and
// whatever can be done on the rows (CornerRows.cpp) can be done here. All in the display's own units, 344 by 240.
#include "CornerParts.h"
#include "CloakContact.h"
#include "ContactWatch.h"
#include "FlightDisplay.h"
#include "MissionPanel.h"
#include "Missions.h"
#include "PlanetBody.h"
#include "ScienceLog.h"
#include "ScienceScannerComponent.h"
#include "ShipConduct.h"
#include "ShipSystemsComponent.h"
#include "SpaceVessel.h"
#include "SpaceTarget.h"
#include "SpaceVessel.h"
#include "StarBody.h"
#include "StarshipHUD.h"
#include "StarshipMovementComponent.h"
#include "StarshipPawn.h"
#include "StarshipWeaponsComponent.h"
#include "StarSystem.h"
#include "WarpDriveComponent.h"
#include "Engine/GameInstance.h"

// Unity builds can include CornerRows.cpp in the same translation unit.
// Keep the drawing helpers and their short layout names private to this implementation.
namespace SlonkCorner::PictureDetail
{
	using SlonkOrders::FOrder;
	using ESide = FOkudaInk::ESide;
	using V2 = FVector2f;
	using namespace Lcars;

	namespace Pictures
	{
		constexpr float W = UFlightDisplay::MapW, H = UFlightDisplay::MapH;
		/** Sizes of type on the drawings: a name, a line of it, a small word beside a figure. */
		constexpr float Big = 10.5f, Mid = 9.f, Small = 8.f;
		static FLinearColor Clear(const FLinearColor& C, float A) { return FLinearColor(C.R, C.G, C.B, C.A * A); }
		static const FLinearColor Blue = Hex(0x2F7FE0), Teal = Hex(0x5FE0D0), Navy = Hex(0x12305C);
		/** What cannot be ordered just now is dull, as the rows have it. */
		static FCornerCell Can(AStarshipPawn& Us, const FString& Text, const FOrder& O, const FLinearColor& C, const FString& Value = FString()) { return FCornerCell(Text, Value, C).Does(O).Dull(!SlonkOrders::Why(Us, O).IsEmpty()); }
		/** The ship that we are in, or the shuttle. */
		static FString CraftOf(const AStarshipPawn& S) { return S.IsShuttle() ? FString(TEXT("Shuttle")) : FString(TEXT("Enterprise")); }
		/** Whether a ship can be followed at this moment. (One that has cloaked since the reading is not drawn where she is: the reading may be as old as a button has been held down.) */
		static bool StillSeen(const AStarshipPawn& S, const AActor& A) { return SlonkCloak::Observe(&A, &S) == SlonkCloak::EContact::Track; }
		/** What she is called where there is little room: without what every ship of ours has before her name, or what kind a contact is. */
		static FString Brief(const FString& Name) { FString Is = Name, Kind; if (Name.StartsWith(TEXT("Contact "))) { Name.Split(TEXT(","), &Is, &Kind); } return Is.StartsWith(TEXT("USS ")) ? Is.Mid(4) : Is; }
		/** Where a thing is from the bridge: its bearing, and how far over us (degrees). */
		static float BearingOf(const AStarshipPawn& Us, const AActor& A, float* Over = nullptr)
		{
			const FVector L = Us.GetActorTransform().InverseTransformPositionNoScale(A.GetActorLocation()); if (Over) { *Over = (float)FMath::RadiansToDegrees(FMath::Atan2(L.Z, L.Size2D())); }
			return (float)FMath::RadiansToDegrees(FMath::Atan2(L.Y, L.X));
		}
		/** And which way it points, seen from above our deck. */
		static float HeadingOf(const AStarshipPawn& Us, const AActor& A) { const FVector F = Us.GetActorTransform().InverseTransformVectorNoScale(A.GetActorForwardVector()); return (float)FMath::RadiansToDegrees(FMath::Atan2(F.Y, F.X)); }
		/** How long at the factor that is set; nothing, for a way that is not one for the warp drive. */
		static FString WarpTime(const AStarshipPawn& Us, double Cm)
		{
			const UWarpDriveComponent* Warp = Us.WarpDrive; if (!Warp || Cm < 1.0e11) { return FString(); } const double Hours = UWarpDriveComponent::HoursFor(Cm, Warp->WarpFactor);
			return Hours * 60.0 < 1.0 ? FString::Printf(TEXT("%.0f s"), Hours * 3600.0) : Hours < 1.0 ? FString::Printf(TEXT("%.0f min"), Hours * 60.0) : Hours < 48.0 ? FString::Printf(TEXT("%.0f h %.0f min"), FMath::FloorToDouble(Hours), FMath::FloorToDouble(FMath::Frac(Hours) * 60.0)) : FString::Printf(TEXT("%.1f days"), Hours / 24.0);
		}
		/** How far out on a scope something so far off is: each ring ten times as far as the one within it. */
		static float FarOut(double Cm, double From, double To, float R0, float R1) { return FMath::Lerp(R0, R1, (float)FMath::Clamp(FMath::Loge(FMath::Max(Cm, From) / From) / FMath::Loge(FMath::Max(To / From, 1.01)), 0.0, 1.0)); }
	}
	using namespace Pictures;

	// ---- Tactical

	static void Tactical(AStarshipPawn& Us, FCornerReadout& Out)
	{
		struct FBlip { TWeakObjectPtr<AActor> Of; FString Name; FLinearColor Color; int32 Which = INDEX_NONE; bool bOn = false, bTrace = false, bFoe = false, bFires = false; };
		struct FNow
		{
			TWeakObjectPtr<AStarshipPawn> Us; TArray<FBlip> Blips; double Reach = 3.0e8; float Share[4] = { 0.f, 0.f, 0.f, 0.f }; int32 Side[4] = { -1, -1, -1, -1 }; int32 Even = INDEX_NONE; bool bGuns = false; float Guns = 0.f; TArray<float> Tubes;
			FString Name, About; bool bMadeOut = true; float Hull = -1.f, Shield = -1.f; FLinearColor Color = Orange; bool bNobody = false;
		};
		const TSharedRef<FNow> N = MakeShared<FNow>(); N->Us = &Us; const UShipSystemsComponent* Sys = Us.Systems; const UStarshipWeaponsComponent* Arms = Us.Weapons; const UContactWatchComponent* Watch = UContactWatchComponent::Of(&Us);
		constexpr float X = 222.f, Wide = W - X - 3.f; Out.HintAt = FSlateRect(2.f, H - 15.f, X - 6.f, H - 1.f);
		if (Sys)
		{
			const EAlertState Is = Sys->GetAlert(); const float L = (Wide - 6.f) / 3.f;
			Out.Put(FCornerCell(TEXT("Green"), FString(), Green).Does(FOrder(TEXT("alert.green"))).Lit(Is == EAlertState::Green), X, 3.f, L, 18.f, ECornerLook::Lamp, 8.f);
			Out.Put(FCornerCell(TEXT("Yellow"), FString(), Gold).Does(FOrder(TEXT("alert.yellow"))).Lit(Is == EAlertState::Yellow), X + L + 3.f, 3.f, L, 18.f, ECornerLook::Lamp, 8.f);
			Out.Put(FCornerCell(TEXT("Red"), FString(), Alarm).Does(FOrder(TEXT("alert.red"))).Lit(Is == EAlertState::Red), X + 2.f * (L + 3.f), 3.f, L, 18.f, ECornerLook::Lamp, 8.f);
			const bool bUp = Us.ShieldsOrdered(); Out.Put(FCornerCell(bUp ? TEXT("Shields up") : TEXT("Shields down"), Percent(Us.GetShieldFraction()), Sky).Does(FOrder(bUp ? TEXT("shields.down") : TEXT("shields.up"))).Gauge(Us.GetShieldFraction()).Lit(bUp), X, 24.f, Wide, 18.f, ECornerLook::Edge, 8.f);
		}
		// Her sides, each of them to be strengthened by a click on it.
		static const TCHAR* const Sides[4] = { TEXT("Fore"), TEXT("Aft"), TEXT("Port"), TEXT("Starboard") }; const int32 Strong = Sys ? Sys->GetReinforcedFacing() : -1;
		for (int32 f = 0; f < 4; ++f) { N->Share[f] = Us.ShieldFacingMax[f] > 0.f ? Us.ShieldFacing[f] / Us.ShieldFacingMax[f] : 0.f; if (Sys) { N->Side[f] = Out.Part(FCornerCell(Sides[f], Percent(N->Share[f]), Health(N->Share[f])).Does(Strong == f ? FOrder(TEXT("shields.even")) : FOrder(TEXT("shields.reinforce"), nullptr, f)).Lit(Strong == f)); } }
		if (Arms) { N->bGuns = true; N->Guns = Arms->GetPhaserEnergy(); for (int32 t = 0; t < Arms->GetNumTubes(); ++t) { N->Tubes.Add(Arms->GetTubeReadiness(t)); } }

		// Who is about: on the scope all of them; and in the column whoever is locked or, with nobody locked, the likeliest to be.
		const TArray<FSeen> Seen = SeenAbout(Us); AActor* const On = Arms ? Arms->LockedTarget.Get() : nullptr; N->Reach = 1.0e7; for (const FSeen& S : Seen) { while (S.Far > N->Reach && N->Reach < 1.0e12) { N->Reach *= 10.0; } }
		for (int32 i = 0; i < FMath::Min(Seen.Num(), 24); ++i)
		{
			const FSeen& S = Seen[i]; const SlonkWatch::FHeld* Held = Watch ? Watch->Find(S.A) : nullptr; FBlip& B = N->Blips.AddDefaulted_GetRef(); B.Of = S.A; B.bTrace = S.bTrace; B.bFoe = S.bFoe; B.bOn = S.A == On; B.Color = S.bFoe ? Alarm : S.Color; B.bFires = Held && Held->Level() == SlonkWatch::ELevel::Firing;
			B.Name = S.bTrace ? FString(TEXT("Distortion")) : Brief(First(UContactWatchComponent::Label(&Us, S.A))); FCornerCell C(B.Name, S.bTrace ? FString(TEXT("bearing only")) : SlonkWatch::SayRange(S.Far), B.Color);
			// (Locked already, a click on her has all that can be ordered of her.)
			if (!S.bTrace) { const FOrder Lock(TEXT("target.this"), S.A); if (B.bOn) { C.Opens(S.A); } else { C.Does(Lock).Dull(!SlonkOrders::Why(Us, Lock).IsEmpty()); } } B.Which = Out.Part(C);
		}
		N->bNobody = Seen.Num() == 0;
		const FOrder Beam(TEXT("weapons.phasers")), Tube(TEXT("weapons.torpedo")), Free(TEXT("target.clear")); const float Half = (Wide - 3.f) * 0.5f;
		auto Fire = [&](float Y, float High) { if (!Arms) { return; } if (Arms->IsFiringPhasers()) { Out.Put(FCornerCell(TEXT("Cease fire"), FString(), Orange).Does(FOrder(TEXT("weapons.cease"))).Lit(true), X, Y, Half, High); } else { Out.Put(Can(Us, TEXT("Fire"), Beam, Gold), X, Y, Half, High); } Out.Put(Can(Us, TEXT("Torpedo"), Tube, Salmon), X + Half + 3.f, Y, Half, High); };
		if (On)
		{
			const SlonkWatch::FHeld* Held = Watch ? Watch->Find(On) : nullptr; const ASpaceVessel* V = Cast<ASpaceVessel>(On); const FSeen* S = Seen.FindByPredicate([On](const FSeen& Q) { return Q.A == On; }); N->Color = S && S->bFoe ? Alarm : Orange;
			N->Name = Brief(First(UContactWatchComponent::Label(&Us, On))); Out.Put(FCornerCell(N->Name, SlonkWatch::SayRange(FarFrom(Us, On)), N->Color).Opens(On), X, 118.f, Wide, 17.f, ECornerLook::Bare, Big);
			static const TCHAR* const Doing[5] = { TEXT(""), TEXT("lying quiet"), TEXT("coming for us"), TEXT("charging weapons"), TEXT("firing on us") }; const SlonkWatch::ELevel Level = Held ? Held->Level() : SlonkWatch::ELevel::None;
			const bool bMadeOut = N->bMadeOut = UContactWatchComponent::KnownOf(&Us, On) >= EContactKnown::Kind; const FString What = !bMadeOut ? FString(TEXT("not made out yet")) : Held && !Held->Kind.IsEmpty() ? Held->Kind : V ? SlonkWatch::KindOf(*V) : Cast<ASpaceStation>(On) ? FString(TEXT("station")) : FString();
			FString Does = V && V->HasYielded() ? FString(TEXT("has struck")) : FString(Doing[FMath::Clamp((int32)Level, 0, 4)]); if (Does.IsEmpty()) { Does = SlonkWatch::SayBearing(Us.GetActorTransform().InverseTransformPositionNoScale(On->GetActorLocation())); }
			N->About = First(What + (What.IsEmpty() ? TEXT("") : TEXT(", ")) + Does);
			// (What she has left is known when it is known what she is, as in the column at the left.)
			if (V && bMadeOut) { N->Hull = V->Health / FMath::Max(V->MaxHealth, 1.f); N->Shield = V->MaxShields > 0.f ? (V->bShieldsUp ? V->Shields / V->MaxShields : 0.f) : -1.f; } else if (const ASpaceTarget* R = V ? nullptr : Cast<ASpaceTarget>(On)) { N->Hull = R->GetHealthFraction(); }
			// What of her we aim at, and a click on it takes the aim off again; or, not scanned yet, what there is to be done about that.
			const bool bParts = V && !V->Sectors.Sites.IsEmpty() && SlonkCloak::CanTrack(V); const float Y0 = bParts ? 199.f : 180.f, High = bParts ? 18.f : 27.f, Y1 = bParts ? 219.f : 210.f;
			if (bParts)
			{
				const bool bScans = Us.Scanner && Us.Scanner->IsBusy() && Us.Scanner->GetTarget() == On, bKnown = Arms->CanSelectSector(); const FOrder Whole(TEXT("target.sector"), On, 0.0), Scan(TEXT("scan.this"), On);
				FCornerCell C = bKnown ? FCornerCell(TEXT("Aim"), Arms->SectorReadout(), Orange).Does(Whole).Lit(Arms->SectorNumber() > 0) : Can(Us, bScans ? TEXT("Scanning") : TEXT("Scan sectors"), Scan, Lilac, Arms->IsToAim() ? First(Arms->AimText().Replace(TEXT(", once scanned"), TEXT(""))) : FString());
				if (bScans) { C.Gauge(Us.Scanner->GetProgress()); } Out.Put(C, X, 178.f, Wide, 18.f, ECornerLook::Edge, 8.f);
			}
			Fire(Y0, High); const FOrder Hail(TEXT("hail.open"), On); Out.Put(Can(Us, TEXT("Hail"), Hail, Sky), X, Y1, Half, High); Out.Put(Can(Us, TEXT("Release"), Free, Ink), X + Half + 3.f, Y1, Half, High);
		}
		else
		{
			TArray<FCornerPlaces::FWho> All; for (const FSeen& S : Seen) { All.Add({ S.A, S.Rank, S.Far }); } constexpr int32 Room = 4; const int32 Shown = All.Num() > Room ? Room - 1 : All.Num(); float Y = 118.f;
			for (const AActor* A : Settle(Us, ECornerTab::Tactical, All, Shown))
			{
				const FSeen& S = *Seen.FindByPredicate([A](const FSeen& Q) { return Q.A == A; }); const FOrder Lock(TEXT("target.this"), S.A);
				if (S.bTrace) { Out.Put(FCornerCell(TEXT("Distortion"), TEXT("bearing only"), Gold), X, Y, Wide, 21.f, ECornerLook::Bare, 8.f); } else { Out.Put(Can(Us, Brief(First(UContactWatchComponent::Label(&Us, S.A))), Lock, S.bFoe ? Alarm : S.Color, SlonkWatch::SayRange(S.Far)), X, Y, Wide - 17.f, 21.f, ECornerLook::Edge, 8.f); Out.Put(FCornerCell(TEXT("..."), FString(), Ink).Opens(S.A), W - 17.f, Y, 14.f, 21.f, ECornerLook::Edge, 8.f); }
				Y += 24.f;
			}
			if (Shown < All.Num()) { Out.Put(FCornerCell(TEXT("On the board"), FString::Printf(TEXT("%d more"), All.Num() - Shown), Dim).Does(FOrder(TEXT("board"), nullptr, 1)), X, Y, Wide, 21.f, ECornerLook::Edge, 8.f); }
			Fire(214.f, 23.f);
		}

		Out.Picture = [N](FOkudaInk& Pen, const TArray<FCornerCell>& Things)
		{
			const AStarshipPawn* S = N->Us.Get(); if (!S) { return; }
			const V2 At(107.f, 112.f); constexpr float R = 106.f, Len = 78.f, Inner = 60.f; const FHullDrawing& Hull = S->IsShuttle() ? FHullDrawing::ShuttlePlan() : FHullDrawing::Plan(); const float Up = S->GetShieldsUp();
			Pen.Scope(At, R);
			// Each ring ten times as far off as the one within it.
			for (double Km = 10.0; Km * 1.0e5 < N->Reach * 2.0; Km *= 10.0) { Pen.Ring(At, FarOut(Km * 1.0e5, 1.0e5, N->Reach, Inner, R - 8.f), Clear(Blue, 0.45f), 0.6f); }
			Pen.Say(TEXT("Range"), 5.f, 203.f, 7.f, Dim); Pen.Say(SlonkWatch::SayRange(N->Reach), 5.f, 214.f, 7.f, Sky, ESide::Left, 0.f, true, false);
			for (float a : { 45.f, 135.f, 225.f, 315.f }) { Pen.Line(At + FOkudaInk::Way(a) * Inner, At + FOkudaInk::Way(a) * (R - 7.f), Clear(Blue, 0.4f), 0.6f); }
			// The ship, and what is left of her shields; down, they are there, and faint.
			FLinearColor Is[4]; for (int32 f = 0; f < 4; ++f) { const float s = N->Share[f]; const FCornerCell* C = Things.IsValidIndex(N->Side[f]) ? &Things[N->Side[f]] : nullptr; const bool bOver = C && Pen.Under == N->Side[f]; Is[f] = C && C->bLit ? Orange : s < 0.35f ? Alarm : s < 0.7f ? Gold : Sky; if (bOver) { Is[f] = Brighter(Is[f], 0.25f); } Is[f].A = FMath::Lerp(0.2f, 0.95f, Up) * (bOver ? 1.f : 0.85f); }
			Pen.Shields(Hull, At, Len, N->Share, Is, Clear(Hex(0x24406E), 0.7f));
			for (int32 f = 0; f < 4; ++f)
			{
				float A, B; FOkudaInk::SideOf(Hull, f, A, B); if (N->Side[f] != INDEX_NONE) { Pen.Touch(N->Side[f], At, 14.f, Inner, A, B); }
				const V2 P = At + FOkudaInk::Way((A + B) * 0.5f) * (Hull.Rim[f] * Len + (f < 2 ? 7.f : 5.f)); const FLinearColor C(Is[f].R, Is[f].G, Is[f].B, FMath::Lerp(0.45f, 1.f, Up));
				Pen.Say(FString::FromInt(FMath::RoundToInt(N->Share[f] * 100.f)), P.X, P.Y, Small, C, f == 2 ? ESide::Right : f == 3 ? ESide::Left : ESide::Middle); Pen.Keep(Pen.Words.Last().Box);
			}
			// Where she was struck: on the shield, or through it.
			if (S->Systems && S->GetWorld())
			{
				const float Time = S->GetWorld()->GetTimeSeconds(), L = FMath::Max(S->GetShipLengthCm(), 1.f);
				for (const FShipHitMark& Hit : S->Systems->GetRecentHits())
				{
					const float Age = Time - Hit.Time, Life = Hit.bThrough ? 1.8f : 1.1f; if (Age < 0.f || Age >= Life) { continue; }
					V2 P((float)(Hit.Point.X / L), (float)(Hit.Point.Y / L)); if (!Hit.bThrough) { const float Way_ = FMath::RadiansToDegrees(FMath::Atan2(P.Y, P.X)); float In, Rim; FOkudaInk::Shell(Hull, Way_, In, Rim); const V2 D = P.GetSafeNormal(); P = D * FMath::Max((In + Rim) * 0.5f, P.Size()); }
					const float K = FMath::Square(1.f - Age / Life); const V2 Px = FOkudaInk::OnShip(At, Len, true, P); Pen.Glow(Px, Hit.bThrough ? 17.f : 20.f, Hit.bThrough ? FLinearColor(1.f, 0.3f, 0.08f, K) : FLinearColor(1.f, 0.72f, 0.3f, K));
				}
			}
			Pen.Ship(Hull, At, Len, true, Sky, Navy, 1.f);
			// Who is about, where they are now: whoever is locked last, over the others.
			Pen.Keep(FSlateRect(At.X - 34.f, At.Y - 58.f, At.X + 34.f, At.Y + 58.f)); struct FMark { const FBlip* B; V2 P; double Far; float Over, Way; }; TArray<FMark, TInlineAllocator<24>> Marks;
			for (const FBlip& B : N->Blips) { const AActor* A = B.Of.Get(); if (!A || (B.bTrace ? SlonkCloak::Observe(A, S) == SlonkCloak::EContact::Lost : !StillSeen(*S, *A))) { continue; } FMark M; M.B = &B; M.Far = UContactWatchComponent::RangeCm(S, A); float Way_ = BearingOf(*S, *A, &M.Over); if (B.bTrace) { Way_ = FMath::RoundToFloat(Way_ / 30.f) * 30.f; } M.Way = Way_; M.P = At + FOkudaInk::Way(Way_) * (B.bTrace ? R - 12.f : FarOut(M.Far, 1.0e5, N->Reach, Inner, R - 8.f)); Marks.Add(M); Pen.Keep(FSlateRect(M.P.X - 5.f, M.P.Y - 5.f, M.P.X + 5.f, M.P.Y + 5.f)); }
			// (A trace is no button: it is under whoever can be clicked.)
			for (const FMark& M : Marks) { if (M.B->bTrace) { Pen.Touch(M.B->Which, M.P, 0.f, 9.f); } }
			for (int32 i = Marks.Num() - 1; i >= 0; --i)
			{
				const FMark& M = Marks[i]; const FBlip& B = *M.B; const bool bOver = Pen.Under == B.Which; const FLinearColor C = bOver ? Brighter(B.Color, 0.3f) : B.Color;
				if (B.bFires) { const V2 D = (At - M.P).GetSafeNormal(); const float Beat = Pen.bMoves ? 0.55f + 0.45f * (float)FMath::Sin(Pen.Now * 14.0) : 1.f; Pen.Line(M.P + D * 6.f, At - D * (Len * 0.6f), Clear(Alarm, 0.75f * Beat), 1.f); }
				// (A trace is only a way that something is, and that roughly.)
				if (B.bTrace) { Pen.Arc(At, R - 12.f, M.Way - 15.f, M.Way + 15.f, Clear(C, 0.8f), 2.5f); } else { Pen.Head(M.P, HeadingOf(*S, *B.Of), C, B.bOn || B.bFoe ? 5.5f : 4.5f); }
				// Well over us or under: a stroke that way.
				if (FMath::Abs(M.Over) > 20.f && !B.bTrace) { const float Y = M.Over > 0.f ? -1.f : 1.f; Pen.Line(M.P + V2(-3.f, Y * 8.f), M.P + V2(3.f, Y * 8.f), Clear(C, 0.8f), 1.f); }
				if (B.bOn) { Pen.Corners(M.P, 9.f, Orange); } if (!B.bTrace) { Pen.Touch(B.Which, M.P, 0.f, 9.f); }
			}
			Pen.KeepIn(At, R - 1.f); for (const FMark& M : Marks) { const FBlip& B = *M.B; const bool bMust = B.bOn || Pen.Under == B.Which; Pen.Name(B.Name, M.P, B.bOn ? 12.f : 8.f, Small, B.Color, FSlateRect(2.f, 2.f, 214.f, 222.f), bMust, bMust || B.bFoe ? (B.bTrace ? FString(TEXT("bearing only")) : SlonkWatch::SayRange(M.Far)) : FString(), Dim); }
			// The column: the banks, the tubes, and whom they are for.
			constexpr float X = 222.f, Wide = W - X - 3.f;
			if (N->bGuns)
			{
				const FLinearColor C = N->Guns < 0.2f ? Alarm : Gold; Pen.Dial(V2(X + 28.f, 76.f), 25.f, N->Guns, C, TEXT("Phasers"), FString::FromInt(FMath::RoundToInt(N->Guns * 100.f)));
				const int32 Tubes = N->Tubes.Num(); const float Tx = X + 65.f, Tw = Wide - 65.f, Pitch = Tubes > 2 ? 40.f / Tubes : 20.f; if (Tubes) { Pen.Say(TEXT("Tubes"), Tx, 52.f, Small, Dim); }
				for (int32 t = 0; t < Tubes; ++t) { const float Y = 60.f + t * Pitch, High = Pitch - 4.f, Full = N->Tubes[t]; const bool bReady = Full >= 1.f; Pen.Frame(Tx, Y, Tw, High, Clear(Sky, 0.75f), High * 0.5f, 0.9f); Pen.Box(Tx + 2.5f, Y + 2.5f, (Tw - 5.f) * FMath::Clamp(Full, 0.12f, 1.f), High - 5.f, bReady ? Salmon : Hex(0x7A3F3F), (High - 5.f) * 0.5f); if (High > 12.f) { Pen.Say(bReady ? TEXT("Ready") : TEXT("Loading"), Tx + Tw * 0.5f, Y + High * 0.5f, 7.f, bReady ? Black : Lcars::Ink, ESide::Middle, Tw - 8.f); } }
			}
			Pen.Box(X, 111.f, Wide, 0.6f, Rule);
			if (!N->Name.IsEmpty())
			{
				Pen.Say(N->About, X, 143.f, Small, Dim, ESide::Left, Wide, false, false);
				auto Bar = [&](float Y, const TCHAR* Of, float Share, const FLinearColor& C) { Pen.Say(Of, X, Y + 4.f, 7.f, Dim); if (Share < 0.f) { Pen.Say(N->bMadeOut ? TEXT("none") : TEXT("not known"), X + 40.f, Y + 4.f, 7.f, Dim); } else { Pen.Blocks(X + 40.f, Y, Wide - 40.f, 8.f, 10, Share, C); } };
				Bar(153.f, TEXT("Shield"), N->Shield, Sky); Bar(166.f, TEXT("Hull"), N->Hull, Health(N->Hull));
			}
			else if (N->bNobody) { Pen.Say(TEXT("Nobody within reach"), X, 128.f, Small, Dim, ESide::Left, Wide, false, false); }
		};
	}

	// ---- Systems

	static void Systems(AStarshipPawn& Us, FCornerReadout& Out)
	{
		const UShipSystemsComponent* Sys = Us.Systems; if (!Sys) { Out.Picture = [](FOkudaInk& Pen, const TArray<FCornerCell>&) { Pen.Say(TEXT("Nobody is aboard to see to them"), 8.f, 16.f, Mid, Dim, ESide::Left, 0.f, false, false); }; return; }
		struct FOne { EShipSystem Of; FString Name; float Is = 1.f, Power = 1.f; bool bWork = false; TArray<FVector> Places; int32 Mend = -1, Feed = -1; };
		struct FNow { TWeakObjectPtr<AStarshipPawn> Us; TArray<FOne> All; };
		const TSharedRef<FNow> N = MakeShared<FNow>(); N->Us = &Us; const float L = FMath::Max(Us.GetShipLengthCm(), 1.f);
		for (int32 i = 0; i < (int32)EShipSystem::Count; ++i)
		{
			FOne& O = N->All.AddDefaulted_GetRef(); O.Of = (EShipSystem)i; const FShipSystemState& Is = Sys->GetSystem(O.Of); O.Name = UShipSystemsComponent::SystemName(O.Of); O.Is = Is.Integrity; O.Power = Is.Power; O.bWork = Sys->WorkingTeam(O.Of) != 0;
			// (In her lengths, seen from the side; the largest of its rooms the first.)
			TArray<const FCompartment*> Rooms; for (const FCompartment& C : Sys->GetCompartments()) { if (C.System == O.Of) { Rooms.Add(&C); } } Rooms.Sort([](const FCompartment& A, const FCompartment& B) { return A.Extent.X * A.Extent.Z > B.Extent.X * B.Extent.Z; }); for (const FCompartment* C : Rooms) { O.Places.Add(FVector(C->Center.X / L, C->Center.Z / L, C->Damage)); }
			O.Mend = Out.Part(FCornerCell(O.Name, Percent(Is.Integrity), Health(Is.Integrity)).Does(FOrder(TEXT("repair.first"), nullptr, i)).Lit(Sys->GetRepairPriority() == O.Of || Sys->SecondPriority() == O.Of || O.bWork));
			O.Feed = Out.Part(FCornerCell(TEXT("Power"), Percent(Is.Power), Periwinkle).Does(FOrder(TEXT("power.to"), nullptr, i)).Lit(Is.Power > 1.05f));
		}
		// From stern to bow, so that the lines down from her do not cross.
		N->All.StableSort([](const FOne& A, const FOne& B) { return (A.Places.Num() ? A.Places[0].X : 0.0) < (B.Places.Num() ? B.Places[0].X : 0.0); });
		const float B = (W - 8.f - 6.f) / 3.35f; Out.Put(FCornerCell(TEXT("Chief's choice"), FString(), Ink).Does(FOrder(TEXT("repair.auto"))).Lit(Sys->GetRepairPriority() == EShipSystem::Count && Sys->SecondPriority() == EShipSystem::Count), 4.f, 218.f, B * 1.35f, 19.f);
		Out.Put(FCornerCell(TEXT("Balance"), FString(), Ink).Does(FOrder(TEXT("power.even"))), 7.f + B * 1.35f, 218.f, B, 19.f); Out.Put(FCornerCell(TEXT("Report"), FString(), Ink).Does(FOrder(TEXT("report"))), 10.f + B * 2.35f, 218.f, B, 19.f); Out.HintAt = FSlateRect(4.f, 2.f, 200.f, 15.f);

		Out.Picture = [N](FOkudaInk& Pen, const TArray<FCornerCell>& Things)
		{
			const AStarshipPawn* S = N->Us.Get(); if (!S) { return; }
			const FHullDrawing& Hull = S->IsShuttle() ? FHullDrawing::ShuttleProfile() : FHullDrawing::Profile(); const float Len = S->IsShuttle() ? 200.f : 268.f; constexpr float Top = 110.f, Foot = 214.f; const V2 At(W * 0.5f, 47.f); for (int32 i = 0; i < 11; ++i) { Pen.Box(6.f, 10.f + i * 8.f, W - 12.f, 0.5f / Pen.Pixels, Clear(Blue, 0.22f)); }
			Pen.Ship(Hull, At, Len, false, Sky, Hex(0x0F2A50), 1.f, true);
			// (The hull's own middle is not the drawing's: what is given in the ship's space is brought to it.)
			const int32 Count = N->All.Num(); const float Col = (W - 8.f) / Count;
			for (int32 i = 0; i < Count; ++i)
			{
				const FOne& O = N->All[i]; const float X = 4.f + i * Col, Wide = Col - 3.f, Mx = X + Wide * 0.5f; const FCornerCell& Mend = Things[O.Mend]; const FCornerCell& Feed = Things[O.Feed]; const bool bOver = Pen.Under == O.Mend || Pen.Under == O.Feed; const float Beat = O.bWork && Pen.bMoves ? 0.6f + 0.4f * (float)FMath::Sin(Pen.Now * 5.0) : 1.f; const FLinearColor C = Mend.Color;
				for (int32 p = 0; p < O.Places.Num(); ++p)
				{
					const V2 P = FOkudaInk::OnShip(At, Len, false, V2((float)O.Places[p].X, (float)O.Places[p].Y - 0.0002f)); if (O.Is < 0.9f) { Pen.Glow(P, 13.f, Clear(C, 0.7f * Beat)); }
					if (p == 0) { const V2 Way_[3] = { P, V2(P.X, 100.f), V2(Mx, Top) }; Pen.Path(Way_, Clear(C, bOver || Mend.bLit ? 0.95f : 0.5f), bOver ? 1.2f : 0.8f); } Pen.Dot(P, p == 0 ? 6.f : 3.5f, Clear(C, Beat));
				}
				const bool bPicked = Mend.bLit; Pen.Box(X, Top, Wide, Foot - Top, bOver ? WellOver : bPicked ? WellOn : Hex(0x0A0F1C), 3.f); Pen.Frame(X, Top, Wide, Foot - Top, bPicked ? Orange : Clear(Blue, bOver ? 0.95f : 0.55f), 3.f, bPicked ? 1.3f : 0.9f);
				static const TCHAR* const Short_[(int32)EShipSystem::Count] = { TEXT("Shields"), TEXT("Phasers"), TEXT("Torpedo"), TEXT("Warp"), TEXT("Impulse"), TEXT("Sensors"), TEXT("Life sup.") }; Pen.Say(Short_[(int32)O.Of], Mx, Top + 10.f, Small, C, ESide::Middle, Wide - 4.f);
				Pen.Blocks(X + 5.f, Top + 21.f, Wide - 23.f, 62.f, 12, O.Is, Clear(C, 0.75f + 0.25f * Beat), true);
				// Its power: eight lamps to twice its due, which is as far as an overdrive goes, those past it in orange.
				const float Px = X + Wide - 14.f; for (int32 j = 0; j < 8; ++j) { const float Due = (j + 1) * 0.25f; const bool bOn = O.Power >= Due - 0.12f; Pen.Box(Px, Top + 21.f + 62.f - (j + 1) * 7.85f + 1.6f, 9.f, 6.2f, bOn ? (Due > 1.01f ? Orange : Periwinkle) : Hex(0x1B1C33), 1.f); }
				Pen.Say(FString::FromInt(FMath::RoundToInt(O.Is * 100.f)), X + 5.f + (Wide - 23.f) * 0.5f, Top + 94.f, Mid, Lcars::Ink, ESide::Middle, Wide - 16.f); Pen.Say(TEXT("P"), Px + 4.5f, Top + 94.f, Small, Feed.bLit ? Orange : Periwinkle, ESide::Middle);
				Pen.Touch(O.Mend, X, Top, Wide - 17.f, Foot - Top); Pen.Touch(O.Feed, X + Wide - 17.f, Top, 17.f, Foot - Top);
			}
		};
	}

	// ---- Comms

	/** A row of the text, set in a line of the drawing. */
	static void Lay(FCornerReadout& Out, const FCornerRow& R, float Y, float High, float X = 3.f, float Wide = W - 6.f)
	{
		float All = 0.f; for (const FCornerCell& C : R.Cells) { All += C.Weight; } const float Room = Wide - 3.f * (R.Cells.Num() - 1);
		for (const FCornerCell& C : R.Cells) { const float Its = Room * C.Weight / FMath::Max(All, 0.01f); Out.Put(C, X, Y, Its, High, C.IsButton() ? ECornerLook::Edge : ECornerLook::Bare); X += Its + 3.f; }
	}

	static void Comms(AStarshipPawn& Us, FCornerReadout& Out)
	{
		// What can be said, and to whom, is what the rows have; over it stands the one who is on the channel.
		FCornerReadout Text; Read(Us, ECornerTab::Comms, Text); const UShipConductComponent* With = Channel(Us);
		struct FNow { TWeakObjectPtr<const UShipConductComponent> With; FString Name, About, Said; FLinearColor Color = Sky; float Most = 25.f, High = 0.f; int32 Lines = 0; };
		const TSharedRef<FNow> N = MakeShared<FNow>(); N->With = With; constexpr float Row = 24.f, Space = 3.f;
		TArray<const FCornerRow*> Rows_; for (const FCornerRow& R : Text.Rows) { if (R.bProse) { N->Said = R.Cells[0].Text; N->Color = R.Cells[0].Color; } else { Rows_.Add(&R); } }
		int32 Head = INDEX_NONE; if (With) { Head = Rows_.IndexOfByPredicate([](const FCornerRow* R) { return R->Cells.Num() == 3 && R->Cells[2].Order.Is(TEXT("hail.close")); }); }
		// The pane has what is left over them.
		const int32 Under = Rows_.Num() - (Head != INDEX_NONE ? 1 : 0); const float Foot = Under * (Row + Space); N->Lines = !With || N->Said.IsEmpty() ? 0 : Under > 6 || FOkudaInk().Measure(N->Said, Mid + 0.5f, false, false).X <= (W - 18.f) * 0.92f ? 1 : 2; N->High = FMath::Clamp(H - 3.f - Foot - N->Lines * 15.f - (N->Lines ? 5.f : 0.f), 0.f, 92.f);
		if (Head != INDEX_NONE)
		{
			const FCornerRow& R = *Rows_[Head]; N->Name = R.Cells[0].Text; N->About = R.Cells[0].Value; if (const ASpaceVessel* Her = N->About.StartsWith(TEXT("waiting")) ? Cast<ASpaceVessel>(With->GetOwner()) : nullptr) { N->About = SlonkWatch::KindOf(*Her) + TEXT(", waiting for our answer"); } N->Color = R.Cells[0].Color; N->Most = FMath::Max(With->GetMind().GetNature().Patience, 1.f);
			Out.Put(R.Cells[2], W - 53.f, 8.f, 45.f, 18.f, ECornerLook::Edge, 8.f); Out.Put(R.Cells[1], W - 53.f, 29.f, 45.f, 18.f, ECornerLook::Edge, 8.f);
		}
		float Y = H - 1.f - Foot; for (int32 i = 0; i < Rows_.Num(); ++i) { if (i != Head) { Lay(Out, *Rows_[i], Y, Row); Y += Row + Space; } }
		Out.HintAt = N->High > 24.f ? FSlateRect(8.f, N->High - 14.f, 210.f, N->High - 1.f) : FSlateRect(0.f, 0.f, 0.f, 0.f);

		Out.Picture = [N](FOkudaInk& Pen, const TArray<FCornerCell>&)
		{
			const UShipConductComponent* Her = N->With.Get(); const float High = N->High; if (High < 14.f) { return; }
			Pen.Pane(3.f, 3.f, W - 6.f, High, 20.f); const float Mid_ = 3.f + High * 0.52f; if (N->Name.IsEmpty() || !Her) { Pen.Line(V2(12.f, Mid_), V2(W - 12.f, Mid_), Clear(Blue, 0.8f), 1.f); Pen.Say(TEXT("No channel open"), 11.f, 13.f, Small, Dim, ESide::Left, 0.f, false, false); return; }
			const float Left = Her->GetMind().PatienceLeft(); const bool bClock = Left > 0.f && High > 52.f; const float To = W - 62.f - (bClock ? 58.f : 0.f);
			// Her voice, while she speaks, as loud as her words are long; and then the line is quiet.
			const FString& Said = Her->GetLastWords(); const double Since = Her->SinceSaid(); const double Lasts_ = 0.4 + Said.Len() * 0.055; const bool bSpeaks = !Said.IsEmpty() && Since >= 0.0 && Since < Lasts_ && Pen.bMoves; const int32 Points = 150;
			for (int32 k = 0; k < 3; ++k)
			{
				TArray<float> Curve; Curve.SetNumUninitialized(Points); const FLinearColor C = k == 0 ? Clear(Blue, 0.9f) : k == 1 ? Teal : Green; const double Speed = 34.0 + 9.0 * k;
				for (int32 i = 0; i < Points; ++i)
				{
					float Loud = 0.f; if (bSpeaks) { const double T = Since - (1.0 - (double)i / (Points - 1)) * 1.4; const int32 Ch = (int32)(T / 0.055); if (T > 0.0 && Said.IsValidIndex(Ch)) { const TCHAR Is = FChar::ToLower(Said[Ch]); Loud = !FChar::IsAlpha(Is) ? 0.05f : FCString::Strchr(TEXT("aeiou"), Is) ? 1.f : 0.5f; const double Part = T / 0.055 - Ch; Loud *= 0.55f + 0.45f * (float)FMath::Sin(Part * PI); } }
					const double U = i * 0.9 + Pen.Now * Speed; Curve[i] = 0.5f + 0.5f * Loud * (1.f - 0.18f * k) * (float)(FMath::Sin(U * 0.31 * (1.0 + 0.27 * k)) * 0.6 + FMath::Sin(U * 0.73 + k) * 0.4);
				}
				Pen.Trace(10.f, Mid_ - High * 0.28f, To - 10.f, High * 0.56f, Curve, C, 1.f); if (!bSpeaks) { break; }
			}
			Pen.Say(N->Name, 11.f, 14.f, Big, N->Color, ESide::Left, To - 14.f); if (Pen.Under == INDEX_NONE) { Pen.Say(First(N->About), 11.f, High - 8.f, Small, Dim, ESide::Left, To - 14.f, false, false); }
			if (bClock) { Pen.Dial(V2(W - 88.f, 3.f + High * 0.46f), FMath::Min(High * 0.32f, 25.f), Left / N->Most, Left < 8.f ? Alarm : Gold, TEXT("Waiting"), FString::FromInt(FMath::CeilToInt(Left))); }
			// What she said, in as many lines as there are.
			TArray<FString> Words_; N->Said.ParseIntoArray(Words_, TEXT(" ")); int32 At = 0; for (int32 l = 0; l < N->Lines && At < Words_.Num(); ++l)
			{
				const bool bLast = l == N->Lines - 1; FString Line; while (At < Words_.Num()) { const FString Next = Line.IsEmpty() ? Words_[At] : Line + TEXT(" ") + Words_[At]; if (!Line.IsEmpty() && !bLast && Pen.Measure(Next, Mid + 0.5f, false, false).X > W - 18.f) { break; } Line = Next; ++At; }
				Pen.Say(Line, 9.f, High + 13.f + l * 15.f, Mid + 0.5f, Lcars::Ink, ESide::Left, W - 18.f, false, false);
			}
		};
	}

	// ---- Science

	namespace Pictures
	{
		/** What a gas takes out of the light, or a rock or an ice out of what it throws back: where (micrometres), how much, how broad. */
		struct FBand { float Um, Deep, Broad; const TCHAR* Of; };
		static void Add(TArray<FBand>& Out, const TCHAR* What, float Much)
		{
			const FString Is(What); auto B = [&](float Um, float Deep, float Broad, bool bNamed = false) { Out.Add({ Um, Deep * Much, Broad, bNamed ? What : TEXT("") }); };
			if (Is == TEXT("O\u2082")) { B(0.69f, 0.35f, 0.012f); B(0.76f, 0.9f, 0.016f, true); B(1.27f, 0.35f, 0.016f); }
			else if (Is == TEXT("H\u2082O")) { B(0.94f, 0.45f, 0.035f); B(1.14f, 0.6f, 0.04f); B(1.38f, 1.f, 0.055f, true); B(1.87f, 1.f, 0.07f); }
			else if (Is == TEXT("CO\u2082")) { B(1.43f, 0.3f, 0.03f); B(1.6f, 0.5f, 0.035f); B(2.01f, 1.f, 0.06f, true); }
			else if (Is == TEXT("CH\u2084")) { B(0.62f, 0.25f, 0.02f); B(0.89f, 0.7f, 0.04f); B(1.15f, 0.75f, 0.045f); B(1.7f, 1.f, 0.09f, true); B(2.3f, 1.f, 0.12f); }
			else if (Is == TEXT("NH\u2083")) { B(1.5f, 0.8f, 0.05f, true); B(1.98f, 0.7f, 0.06f); }
			else if (Is == TEXT("SO\u2082")) { B(0.33f, 1.f, 0.035f, true); }
			else if (Is == TEXT("ice")) { B(1.04f, 0.25f, 0.04f); B(1.25f, 0.35f, 0.05f); B(1.5f, 0.85f, 0.11f, true); B(2.02f, 1.f, 0.12f); }
			else if (Is == TEXT("rock")) { B(0.95f, 0.5f, 0.13f, true); B(1.95f, 0.4f, 0.2f); }
		}
		static void BandsOf(const APlanetBody& P, TArray<FBand>& Out)
		{
			const TCHAR* const O2 = TEXT("O\u2082"); const TCHAR* const H2O = TEXT("H\u2082O"); const TCHAR* const CO2 = TEXT("CO\u2082"); const TCHAR* const CH4 = TEXT("CH\u2084"); const TCHAR* const NH3 = TEXT("NH\u2083"); const TCHAR* const SO2 = TEXT("SO\u2082"); const bool bAir = P.Style.bAtmosphere; const ESolvent Sea = P.Genome.Solvent;
			if (P.IsGiant()) { Add(Out, CH4, P.ResolvedArchetype == EPlanetArchetype::IceGiant ? 1.f : 0.8f); if (P.ResolvedArchetype == EPlanetArchetype::GasGiant) { Add(Out, NH3, 0.45f); } return; }
			if (!bAir) { Add(Out, P.ResolvedArchetype == EPlanetArchetype::Ice || (P.IsMoon() && P.ResolvedMoonKind == EMoonKind::Icy) ? TEXT("ice") : TEXT("rock"), 0.8f); if (P.ResolvedArchetype == EPlanetArchetype::Lava || P.ResolvedMoonKind == EMoonKind::Lava) { Add(Out, SO2, 0.6f); } return; }
			switch (P.ResolvedArchetype)
			{
			case EPlanetArchetype::Venus: Add(Out, CO2, 1.f); Add(Out, SO2, 0.7f); return;
			case EPlanetArchetype::Mars: Add(Out, CO2, 0.7f); Add(Out, H2O, 0.12f); return;
			case EPlanetArchetype::Lava: Add(Out, SO2, 1.f); Add(Out, CO2, 0.6f); return;
			case EPlanetArchetype::Ice: Add(Out, TEXT("ice"), 0.7f); Add(Out, CO2, 0.35f); break;
			case EPlanetArchetype::Desert: Add(Out, O2, 0.6f); Add(Out, CO2, 0.4f); Add(Out, H2O, 0.2f); break;
			default: Add(Out, Sea == ESolvent::Water ? H2O : CO2, 0.85f); if (Sea == ESolvent::Water) { Add(Out, O2, 0.8f); Add(Out, CO2, 0.3f); } break;
			}
			if (Sea == ESolvent::Methane) { Out.Reset(); Add(Out, CH4, 1.f); } else if (Sea == ESolvent::Ammonia) { Add(Out, NH3, 0.9f); } else if (Sea == ESolvent::Acid) { Add(Out, SO2, 0.9f); }
		}
	}

	static void Science(AStarshipPawn& Us, FCornerReadout& Out)
	{
		const UScienceScannerComponent* Scan = Us.Scanner; AStarshipHUD* H_ = Us.PlayerHUD(); if (!Scan || !H_) { Out.Picture = [](FOkudaInk& Pen, const TArray<FCornerCell>&) { Pen.Say(TEXT("There is nothing aboard to scan with"), 8.f, 16.f, Mid, Dim, ESide::Left, 0.f, false, false); }; return; }
		struct FBlip { TWeakObjectPtr<AActor> Of; FString Name; FLinearColor Color; int32 Which = INDEX_NONE, Rank = 0; float Dot = 3.f; bool bOn = false; };
		struct FNow
		{
			TWeakObjectPtr<AStarshipPawn> Us; TArray<FBlip> Blips; double From = 1.0e7, To = 1.0e12; float Cone = 75.f; FString Name, About, Word; bool bBusy = false, bHeld = false, bDone = false, bLight = false; FLinearColor Color = Gold;
			TArray<FBand> Bands; TArray<FString> Facts; float Kelvin = 0.f; FString System; int32 Done = 0, All = 0;
		};
		const TSharedRef<FNow> N = MakeShared<FNow>(); N->Us = &Us; N->Cone = Scan->ConeDeg; const TArray<FThing> Things = ThingsAbout(Us); N->bBusy = Scan->IsBusy(); N->bHeld = Scan->GetState() == EScanState::Held; const bool bDown = Us.Movement && Us.Movement->bLanded;
		// What the column is about: what is being scanned; what was last, for as long as it takes to read what was found; and then the ground that
		// we stand on, or the likeliest of what is about.
		// (The scanners forget what they were on as soon as they are done with it.)
		AActor* Of = N->bBusy ? Scan->GetTarget() : nullptr; const double Time = Us.GetWorld()->GetTimeSeconds(); if (N->bBusy) { H_->LastRead = Of; H_->LastReadAt = Time; } else if (AActor* Last = H_->LastRead.Get(); Last && Time - H_->LastReadAt < 15.0 && StillSeen(Us, *Last)) { Of = Last; }
		TArray<FCornerPlaces::FWho> All; for (const FThing& X : Things) { All.Add({ X.A, X.Rank, X.Far }); } const TArray<AActor*> Next = Settle(Us, ECornerTab::Science, All, 1);
		const bool bJust = Of != nullptr; AActor* const Ground = bDown ? Us.Movement->GroundBody.Get() : nullptr; if (!Of && !N->bBusy) { Of = Ground ? Ground : Next.Num() ? Next[0] : nullptr; }
		double Near = 1.0e13, Far = 1.0e8; for (const FThing& T : Things) { Near = FMath::Min(Near, T.Far); Far = FMath::Max(Far, T.Far); } N->From = FMath::Max(Near * 0.5, 1.0e5); N->To = FMath::Max(Far * 1.3, N->From * 10.0);
		for (int32 i = 0; i < FMath::Min(Things.Num(), 24); ++i)
		{
			const FThing& T = Things[i]; const APlanetBody* P = Cast<APlanetBody>(T.A); FBlip& B = N->Blips.AddDefaulted_GetRef(); B.Of = T.A; B.Name = Brief(First(T.Name)); B.Rank = T.Rank; B.bOn = T.A == Of; B.Dot = Cast<AStarBody>(T.A) ? 6.f : P ? (P->IsMoon() ? 3.f : P->IsGiant() ? 5.5f : 4.5f) : 2.5f;
			B.Color = T.Rank == 0 ? Gold : T.Rank == 2 ? Green : Dim; const FOrder O(TEXT("scan.this"), T.A); FCornerCell C(B.Name, T.Rank == 2 ? FString(TEXT("in the log")) : T.Rank == 0 ? FString(TEXT("in range")) : H_->FormatDistance(T.Far), B.Color);
			// (What can be scanned from here is scanned; of anything else a click has all that can be ordered.)
			if (T.Rank == 0 && SlonkOrders::Why(Us, O).IsEmpty()) { C.Does(O); } else { C.Opens(T.A); } B.Which = Out.Part(C);
		}
		constexpr float X = 214.f, Wide = W - X - 3.f; const FThing* T = Things.FindByPredicate([Of](const FThing& Q) { return Q.A == Of; }); const UScienceLogSubsystem* Log = H_->ScienceLog();
		if (Of || N->bBusy)
		{
			const APlanetBody* P = Cast<APlanetBody>(Of); const ASpaceVessel* V = Cast<ASpaceVessel>(Of); N->Name = Brief(First(T ? T->Name : V ? UContactWatchComponent::Label(&Us, Of) : P ? P->GetDisplayName() : Scan->GetTargetLabel())); N->Color = T && T->Rank == 1 && !N->bBusy && Of != Ground ? Dim : Gold;
			// (The ground has an entry of its own, beside that of its world as it was scanned from afar. What was read last may be out of reach by
			// now, and is in the log all the same.)
			const bool bGround = P && (bJust ? Scan->GetTargetLabel() == P->GetDisplayName() + TEXT(" surface") : Of == Ground); const FScanRecord* R = Log && Of ? Log->Find(UScienceScannerComponent::KeyFor(Of, bGround ? P->GetDisplayName() + TEXT(" surface") : V ? V->GetDisplayName() : T ? T->Name : P ? P->GetDisplayName() : Scan->GetTargetLabel())) : nullptr; N->bDone = R && (bGround || (T ? T->Rank == 2 : !V || UContactWatchComponent::KnownOf(&Us, V) == EContactKnown::Name)); if (R && N->bDone) { N->Facts = R->Facts; }
			N->About = N->bHeld ? Scan->GetStatusText() : N->bBusy ? FString(TEXT("being scanned")) : N->bDone && N->Facts.Num() ? N->Facts[0] : bGround ? FString(TEXT("not surveyed yet")) : T && T->Rank == 0 ? FString(TEXT("not in the log yet")) : T ? H_->FormatDistance(T->Far) + TEXT(" off") : FString();
			if (P) { N->bLight = true; BandsOf(*P, N->Bands); } else if (const AStarBody* Star = Cast<AStarBody>(Of)) { const AStarSystem* S = AStarSystem::Nearest(Us.GetWorld(), Star->GetActorLocation()); static const float K[] = { 3200.f, 4600.f, 5780.f, 6800.f, 9000.f, 14000.f, 5780.f }; N->bLight = true; N->Kelvin = K[FMath::Clamp(S ? (int32)S->StarClass : 2, 0, 6)]; }
			if (N->bBusy) { Out.Put(FCornerCell(TEXT("Stop"), FString(), Orange).Does(FOrder(TEXT("scan.stop"))), X, 134.f, (Wide - 3.f) * 0.5f, 25.f); }
			// (With what was found of the one still up, the button is for the next.)
			else { AActor* On = N->bDone && Next.Num() && Things.ContainsByPredicate([&](const FThing& X) { return X.A == Next[0] && X.Rank == 0; }) ? Next[0] : Of; const FOrder O(TEXT("scan.this"), bDown ? nullptr : On); Out.Put(Can(Us, bDown ? TEXT("Survey") : On != Of ? TEXT("Next") : TEXT("Scan"), O, Gold), X, 134.f, (Wide - 3.f) * 0.5f, 25.f); }
			if (Of) { Out.Put(FCornerCell(TEXT("..."), FString(), Ink).Opens(Of), W - 19.f, 4.f, 16.f, 17.f, ECornerLook::Edge, 8.f); }
		}
		const float Half = (Wide - 3.f) * 0.5f, Left = Scan->SweepSecondsLeft(); Out.Put(Can(Us, TEXT("Sweep"), FOrder(TEXT("scan.sweep")), Sky, Left > 0.f ? FString::Printf(TEXT("%.0f"), FMath::CeilToFloat(Left)) : FString()), X + Half + 3.f, 134.f, Half, 25.f);
		Out.Put(Can(Us, TEXT("Probe"), FOrder(TEXT("probe.send")), Sky), X, 162.f, Half, 25.f); Out.Put(FCornerCell(TEXT("Log"), FString(), Ink).Does(FOrder(TEXT("board"), nullptr, 7)), X + Half + 3.f, 162.f, Half, 25.f); if (!Survey(Us, N->System, N->Done, N->All)) { N->All = 0; }
		Out.Put(FCornerCell(TEXT("Star chart"), FString(), Ink).Does(FOrder(TEXT("board"), nullptr, 0)), X, 190.f, Wide, 19.f); Out.HintAt = FSlateRect(2.f, 198.f, 210.f, 212.f);

		Out.Picture = [N](FOkudaInk& Pen, const TArray<FCornerCell>&)
		{
			const AStarshipPawn* S = N->Us.Get(); const UScienceScannerComponent* Scan = S ? S->Scanner : nullptr; if (!Scan) { return; }
			const V2 At(104.f, 100.f); constexpr float R = 97.f, Inner = 20.f; Pen.Glow(At, R, FLinearColor(0.004f, 0.035f, 0.05f, 0.85f), FLinearColor(0.002f, 0.01f, 0.02f, 0.85f));
			// The way that the scanners look: the bright part of the rim. (The rings are as many times as far off as each other: ten, or a hundred where there is that much between the near and the far.)
			Pen.Ring(At, R, Clear(Blue, 0.7f), 0.8f); Pen.Arc(At, R, -N->Cone, N->Cone, Sky, 1.7f); for (float a : { -N->Cone, N->Cone }) { Pen.Line(At + FOkudaInk::Way(a) * Inner, At + FOkudaInk::Way(a) * R, Clear(Sky, 0.28f), 0.7f); }
			const double Turn = FMath::Pow(10.0, FMath::Max(1.0, FMath::CeilToDouble(FMath::LogX(10.0, N->To / N->From) / 4.5))); for (double Cm = FMath::Pow(10.0, FMath::CeilToDouble(FMath::LogX(10.0, N->From))); Cm < N->To; Cm *= Turn) { const float Far = FarOut(Cm, N->From, N->To, Inner, R - 8.f); if (Far > Inner + 4.f) { Pen.Ring(At, Far, Clear(Blue, 0.4f), 0.6f); } }
			Pen.Line(At - V2(R, 0.f), At + V2(R, 0.f), Clear(Green, 0.22f), 0.6f); Pen.Line(At - V2(0.f, R), At + V2(0.f, R), Clear(Green, 0.22f), 0.6f);
			// A sweep as it goes out, all round.
			if (const double To = Scan->SweepReachCm(); To >= 0.0) { const float Far = FarOut(To, N->From, N->To, 0.f, R); Pen.Ring(At, Far, Clear(Teal, 0.85f), 2.f); Pen.Ring(At, Far * 0.94f, Clear(Teal, 0.3f), 4.f); }
			Pen.Head(At, 0.f, Sky, 6.f); Pen.Keep(FSlateRect(At.X - 8.f, At.Y - 8.f, At.X + 8.f, At.Y + 8.f)); struct FMark { const FBlip* B; V2 P; float Way; }; TArray<FMark, TInlineAllocator<24>> Marks;
			for (const FBlip& B : N->Blips) { const AActor* A = B.Of.Get(); if (!A || !StillSeen(*S, *A)) { continue; } FMark M; M.B = &B; M.Way = BearingOf(*S, *A); M.P = At + FOkudaInk::Way(M.Way) * FarOut(FarFrom(*S, A), N->From, N->To, Inner, R - 8.f); Marks.Add(M); Pen.Keep(FSlateRect(M.P.X - B.Dot - 1.f, M.P.Y - B.Dot - 1.f, M.P.X + B.Dot + 1.f, M.P.Y + B.Dot + 1.f)); }
			for (int32 i = Marks.Num() - 1; i >= 0; --i)
			{
				const FMark& M = Marks[i]; const FBlip& B = *M.B; const bool bOver = Pen.Under == B.Which; const FLinearColor C = bOver ? Brighter(B.Color, 0.3f) : B.Color;
				// The beam is on what is scanned, and goes to and fro over it.
				if (B.bOn && N->bBusy) { const float Broad = 11.f, Swing = Pen.bMoves && !N->bHeld ? Broad * 0.7f * (float)FMath::Sin(Pen.Now * 3.0) : 0.f; Pen.Fan(At, R, M.Way + Swing - Broad, M.Way + Swing, Clear(Teal, 0.f), Clear(Teal, 0.42f)); Pen.Fan(At, R, M.Way + Swing, M.Way + Swing + Broad, Clear(Teal, 0.42f), Clear(Teal, 0.f)); }
				Pen.Disc(M.P, B.Dot, Clear(C, B.Rank == 1 ? 0.75f : 1.f)); if (B.bOn) { Pen.Ring(M.P, B.Dot + 4.f, Clear(Gold, 0.3f), 1.5f); Pen.Arc(M.P, B.Dot + 4.f, 0.f, 360.f * (N->bBusy ? Scan->GetProgress() : N->bDone ? 1.f : 0.f), Gold, 1.7f); } Pen.Touch(B.Which, M.P, 0.f, FMath::Max(B.Dot + 4.f, 8.f));
			}
			Pen.KeepIn(At, R - 1.f); for (const FMark& M : Marks) { Pen.Name(M.B->Name, M.P, M.B->Dot + (M.B->bOn ? 7.f : 3.f), Small, M.B->Color, FSlateRect(2.f, 2.f, 210.f, 208.f), M.B->bOn || Pen.Under == M.B->Which); }
			// The column: what it is, and what its light has to say.
			constexpr float X = 214.f, Wide = W - X - 3.f, Py = 42.f, High = 62.f;
			if (N->Name.IsEmpty()) { Pen.Say(TEXT("Nothing near enough to scan"), X, 14.f, Small, Dim, ESide::Left, Wide, false, false); }
			else
			{
				Pen.Say(N->Name, X, 13.f, Big, N->Color, ESide::Left, Wide - 20.f); Pen.Say(First(N->About), X, 30.f, Small, N->bHeld ? Orange : Dim, ESide::Left, Wide, false, false); Pen.Pane(X, Py, Wide, High, 21.f); const float Seen = N->bBusy ? Scan->GetProgress() : N->bDone ? 1.f : 0.f, Gx = X + 5.f, Gw = Wide - 10.f;
				if (N->bLight)
				{
					// From the ultraviolet at 0.3 micrometres to the infrared at 2.5: as much of it as has been scanned.
					constexpr int32 Count = 140; TArray<float> Curve; const auto At_ = [](float Um) { return (Um - 0.3f) / 2.2f; };
					for (int32 i = 0; i < Count; ++i)
					{
						const float U = (float)i / (Count - 1), Um = 0.3f + 2.2f * U; float V = 0.f;
						if (N->Kelvin > 0.f) { const auto Planck = [](double L, double K) { return 1.0 / (FMath::Pow(L, 5.0) * (FMath::Exp(14387.8 / (L * K)) - 1.0)); }; const double Peak = FMath::Max(2897.8 / N->Kelvin, 0.3); V = (float)(Planck(Um, N->Kelvin) / Planck(Peak, N->Kelvin)) * 0.85f; for (const float Line : { 0.393f, 0.486f, 0.656f }) { V *= 1.f - 0.45f * FMath::Exp(-FMath::Square((Um - Line) / 0.012f)); } }
						else { for (const FBand& B : N->Bands) { V += B.Deep * FMath::Exp(-FMath::Square((Um - B.Um) / B.Broad)); } V = V / (1.f + 0.25f * V) * 0.95f; }
						const float Noise = 0.03f + 0.018f * (float)(FMath::Sin(i * 2.7 + (Pen.bMoves ? Pen.Now * 9.0 : 0.0)) + FMath::Sin(i * 1.13 - (Pen.bMoves ? Pen.Now * 7.0 : 0.0))) * (N->bBusy ? 1.f : 0.4f); Curve.Add(U <= Seen ? FMath::Clamp(V * 0.86f + FMath::Abs(Noise), 0.f, 0.92f) : 0.02f);
					}
					Pen.Trace(Gx, Py + 12.f, Gw, High - 16.f, Curve, Teal, 1.1f); if (N->bBusy) { Pen.Box(Gx + Gw * Seen, Py + 2.f, 0.8f, High - 4.f, Clear(Gold, 0.9f)); }
					float Last = -100.f; TArray<FBand> Named = N->Bands; Named.RemoveAll([](const FBand& B) { return !*B.Of; }); Named.Sort([](const FBand& A, const FBand& B) { return A.Um < B.Um; }); for (const FBand& B : Named) { const float U = At_(B.Um), Lx = Gx + Gw * U; if (U > Seen || Lx < Last + 14.f || B.Deep < 0.1f) { continue; } Pen.Say(B.Of, FMath::Clamp(Lx, X + 10.f, X + Wide - 12.f), Py + 7.f, 6.5f, Dim, ESide::Middle, 0.f, true, false); Last = Lx; }
					if (Seen <= 0.f) { Pen.Say(TEXT("Not scanned"), X + Wide * 0.5f, Py + High * 0.45f, Small, Dim, ESide::Middle, Wide - 8.f, false, false); }
				}
				else if (N->Facts.Num() > 1) { for (int32 f = 1; f < FMath::Min(N->Facts.Num(), 5); ++f) { Pen.Say(N->Facts[f], Gx, Py - 4.f + f * 13.5f, 7.f, Lcars::Ink, ESide::Left, Gw, false, false); } }
				else { Pen.Say(N->bBusy ? TEXT("Reading her") : TEXT("Not scanned"), X + Wide * 0.5f, Py + High * 0.5f, Small, Dim, ESide::Middle, Wide - 8.f, false, false); }
				Pen.Say(N->bHeld ? TEXT("Held") : N->bBusy ? TEXT("Scanning") : N->bDone ? TEXT("In the log") : TEXT("Scan"), X, 113.f, Small, N->bHeld ? Orange : N->bBusy ? Gold : Dim); Pen.Say(Percent(Seen), X + Wide, 113.f, Small, Lcars::Ink, ESide::Right); Pen.Blocks(X, 121.f, Wide, 8.f, 20, Seen, N->bHeld ? Orange : Gold);
			}
			if (N->All > 0) { Pen.Say(TEXT("The survey of ") + N->System, 5.f, 219.f, Small, Lilac, ESide::Left, 250.f); Pen.Say(FString::Printf(TEXT("%d of %d"), N->Done, N->All), W - 5.f, 219.f, Small, Lcars::Ink, ESide::Right); Pen.Blocks(4.f, 228.f, W - 8.f, 7.f, N->All, (float)N->Done / N->All, Lilac, false, Hex(0x1C1B2B), 3.f); }
		};
	}

	// ---- Mission

	static void Mission(AStarshipPawn& Us, FCornerReadout& Out)
	{
		const UGameInstance* GI = Us.GetGameInstance(); const UMissionSubsystem* All = GI ? GI->GetSubsystem<UMissionSubsystem>() : nullptr; AStarshipHUD* Hud = Us.PlayerHUD(); FCornerReadout Text; Read(Us, ECornerTab::Mission, Text); const FMission* M = All ? All->Objective() : nullptr;
		struct FNow { TWeakObjectPtr<AStarshipPawn> Us; TWeakObjectPtr<AActor> To; FString Title, Said, Where, Far, Time; int32 Stage = 0, Stages = 0; bool bGoal = false, bHere = false, bLaid = false, bNone = false; float High = 0.f; };
		const TSharedRef<FNow> N = MakeShared<FNow>(); N->Us = &Us; constexpr float Row = 21.f, Space = 3.f; TArray<const FCornerRow*> Under; for (int32 i = M ? 1 : 0; i < Text.Rows.Num(); ++i) { if (!Text.Rows[i].bProse) { Under.Add(&Text.Rows[i]); } else { N->Said = Text.Rows[i].Cells[0].Text; } }
		float Y = H - 1.f - Under.Num() * (Row + Space); if (!M) { N->bNone = true; const FCornerCell* Board = Under.Num() ? Under.Last()->Cells.FindByPredicate([](const FCornerCell& C) { return C.Order.Is(TEXT("board")); }) : nullptr; const int32 Offers = Board && Board->Value.EndsWith(TEXT(" offered")) ? FCString::Atoi(*Board->Value) : 0; N->Said = Offers == 0 ? FString(TEXT("Nothing is offered us just now")) : Offers == 1 ? FString(TEXT("One is offered us on the board")) : FString::Printf(TEXT("%d are offered us on the board"), Offers); for (int32 i = Under.Num() - 1; i >= 0; --i) { if (!Under[i]->Cells.ContainsByPredicate([](const FCornerCell& C) { return C.IsButton(); })) { Under.RemoveAt(i); Y += Row + Space; } } N->High = Y - 8.f; }
		else
		{
			N->Title = M->Title; N->Stage = M->Stage; N->Stages = M->Stages.Num(); Out.Put(FCornerCell(M->Title, FString(), Gold).Does(FOrder(TEXT("board"), nullptr, 6)), 4.f, 3.f, 252.f, 20.f, ECornerLook::Bare, 11.5f); const FGoal G = GoalOf(Us, *All, *M); N->bGoal = G.bIs; N->Where = First(G.Where); N->To = G.To; N->bHere = G.bHere; N->bLaid = G.bLaid; N->High = Y - 88.f - 4.f;
			if (G.To && Hud) { N->Far = Hud->FormatDistance(G.Far); const FString Time = G.bHere ? FString() : WarpTime(Us, G.Far); if (!Time.IsEmpty()) { N->Time = FString::Printf(TEXT("%s at warp %.3g"), *Time, Us.WarpDrive->WarpFactor); } }
		}
		for (const FCornerRow* R : Under) { Lay(Out, *R, Y, Row); Y += Row + Space; } Out.HintAt = N->High > 30.f ? FSlateRect(6.f, 90.f, W - 6.f, 104.f) : FSlateRect(0.f, 0.f, 0.f, 0.f);

		Out.Picture = [N](FOkudaInk& Pen, const TArray<FCornerCell>&)
		{
			const AStarshipPawn* S = N->Us.Get(); if (!S) { return; }
			if (N->bNone) { Pen.Pane(3.f, 3.f, W - 6.f, N->High, 22.f); Pen.Say(TEXT("No mission in hand"), W * 0.5f, 3.f + N->High * 0.44f, Big, Gold, ESide::Middle, W - 30.f); Pen.Say(N->Said, W * 0.5f, 3.f + N->High * 0.44f + 18.f, Mid, Dim, ESide::Middle, W - 30.f, false, false); return; }
			if (N->Stages > 1) { Pen.Say(FString::Printf(TEXT("Stage %d of %d"), FMath::Min(N->Stage + 1, N->Stages), N->Stages), W - 6.f, 13.f, Small, Dim, ESide::Right); }
			const int32 Count = FMath::Max(N->Stages, 1); const float Wide = (W - 10.f + 3.f) / Count - 3.f; for (int32 i = 0; i < Count; ++i) { Pen.Box(5.f + i * (Wide + 3.f), 26.f, Wide, 5.f, i < N->Stage ? Gold : i == N->Stage ? Orange : Hex(0x2A2333), 2.f); }
			// What there is to do: three lines of it, and the last ends in dots where there is more.
			TArray<FString> Words_; N->Said.ParseIntoArray(Words_, TEXT(" ")); int32 At = 0; for (int32 l = 0; l < 3 && At < Words_.Num(); ++l)
			{
				FString Line; while (At < Words_.Num()) { const FString Next = Line.IsEmpty() ? Words_[At] : Line + TEXT(" ") + Words_[At]; if (!Line.IsEmpty() && l < 2 && Pen.Measure(Next, Mid + 0.5f, false, false).X > W - 14.f) { break; } Line = Next; ++At; if (l == 2 && Pen.Measure(Line, Mid + 0.5f, false, false).X > W * 1.4f) { break; } }
				Pen.Say(Line, 7.f, 43.f + l * 16.f, Mid + 0.5f, Lcars::Ink, ESide::Left, W - 14.f, false, false);
			}
			const float Py = 88.f, High = N->High; if (High < 30.f) { return; }
			// The way there: the ship as she points at it or away from it, and how far she has to go.
			Pen.Pane(3.f, Py, W - 6.f, High, 22.f); const V2 A(38.f, Py + High * 0.62f), B(W - 60.f, Py + High * 0.38f); if (!N->bGoal) { Pen.Say(TEXT("Wherever we are"), W * 0.5f, Py + High * 0.5f, Mid, Dim, ESide::Middle, W - 20.f, false, false); return; }
			const AActor* To = N->To.Get(); const FLinearColor C = N->bHere ? Green : N->bLaid ? Orange : Sky; const V2 Ship = N->bHere ? B - V2(24.f, 0.f) : A;
			if (!N->bHere && To) { TArray<V2> Way_; for (int32 i = 0; i <= 24; ++i) { const float T = i / 24.f; Way_.Add(FMath::Lerp(A + V2(11.f, -1.f), B - V2(17.f, 0.f), T) - V2(0.f, FMath::Sin(T * PI) * High * 0.1f)); } Pen.Dashed(Way_, 5.f, 4.f, C, 1.4f, N->bLaid && Pen.bMoves ? (float)FMath::Fmod(Pen.Now * -7.0, 9.0) : 0.f); }
			const float Turn = !To || N->bHere ? 90.f : 90.f + FRotator::NormalizeAxis(-BearingOf(*S, *To)); Pen.Ring(Ship, 9.f, Clear(Sky, 0.8f), 1.f); Pen.Head(Ship, Turn, Sky, 6.f); Pen.Say(CraftOf(*S), Ship.X + (N->bHere ? -13.f : 0.f), Ship.Y + (N->bHere ? 0.f : High > 52.f ? 17.f : -15.f), Small, Sky, N->bHere ? ESide::Right : ESide::Middle, 72.f);
			Pen.Box(B.X - 4.f, B.Y - 4.f, 8.f, 8.f, To || N->bHere ? Gold : Dim, 1.5f); Pen.Ring(B, 9.f, Clear(Gold, 0.8f), 1.f); Pen.Arc(B, 13.f, 20.f, 160.f, Gold, 1.4f); Pen.Arc(B, 13.f, 200.f, 340.f, Gold, 1.4f);
			Pen.Say(N->Where, W - 9.f, B.Y + 21.f, Small, Gold, ESide::Right, 130.f); if (High > 56.f) { Pen.Say(N->bHere ? FString(TEXT("in range")) : To ? N->Far : FString(TEXT("off our charts")), W - 9.f, B.Y + 32.f, Small, Dim, ESide::Right, 130.f, false, false); } else if (!N->bHere) { Pen.Say(To ? N->Far : FString(TEXT("off our charts")), W * 0.5f, Py + High - 9.f, Small, Dim, ESide::Middle, 110.f, false, false); }
			if (!N->Time.IsEmpty() && Pen.Under == INDEX_NONE) { Pen.Say(N->Time, W * 0.46f, Py + 9.f, Small, Dim, ESide::Middle, 150.f, false, false); }
		};
	}

	// ---- The map

	namespace Pictures
	{
		/** What a world looks like from far off. */
		static FLinearColor LookOf(const APlanetBody& P)
		{
			if (P.IsMoon()) { return P.ResolvedMoonKind == EMoonKind::Icy ? Hex(0xD6E6F2) : P.ResolvedMoonKind == EMoonKind::Lava ? Hex(0xD9683A) : Hex(0xA8A49C); }
			switch (P.ResolvedArchetype)
			{
			case EPlanetArchetype::Terrestrial: return Hex(0x72C488); case EPlanetArchetype::Ocean: return Hex(0x5B9EF0); case EPlanetArchetype::Desert: return Hex(0xD9A566); case EPlanetArchetype::Ice: return Hex(0xBFE2F5);
			case EPlanetArchetype::Lava: return Hex(0xE8663A); case EPlanetArchetype::GasGiant: return Hex(0xDDB184); case EPlanetArchetype::Venus: return Hex(0xF0DE9C); case EPlanetArchetype::Mars: return Hex(0xD07A55); case EPlanetArchetype::IceGiant: return Hex(0x7FA8FF); default: return Hex(0xA8A49C);
			}
		}
	}
}

namespace SlonkCorner
{
	void DrawMap(AStarshipHUD& Hud, AStarshipPawn* Us, FCornerReadout& Out)
	{
		using namespace PictureDetail;
		struct FNow { TWeakObjectPtr<AStarshipHUD> Hud; FString System, Count, To, Name; bool bShip = false; }; const TSharedRef<FNow> N = MakeShared<FNow>(); N->Hud = &Hud; N->bShip = Us != nullptr; N->Name = Us ? CraftOf(*Us) : FString(TEXT("You")); Out.bDrawn = true;
		if (Us) { FString System; int32 Done = 0, All = 0; if (Survey(*Us, System, Done, All)) { N->System = System; N->Count = FString::Printf(TEXT("%d of %d in the log"), Done, All); } }
		FNavObject To; if (Us && Hud.GetNavTargetInfo(To)) { const double Far = Hud.RangeOfTarget(Us); const FString Time = WarpTime(*Us, Far); N->To = To.Label + TEXT(", ") + Hud.FormatDistance(Far) + (Time.IsEmpty() ? TEXT("") : TEXT(", ")) + Time; }

		Out.Picture = [N](FOkudaInk& Pen, const TArray<FCornerCell>&)
		{
			Pen.Box(0.f, 0.f, W, H, FLinearColor(0.001f, 0.003f, 0.012f, 0.8f)); const FCornerMap* M = N->Hud.IsValid() ? N->Hud->GetMap() : nullptr; if (!M || !M->bThere) { return; }
			Pen.Glow(M->Mid, 118.f, FLinearColor(0.02f, 0.045f, 0.12f, 0.75f)); const float Flat = M->Flat; const FLinearColor Way_ = Clear(Sky, 0.34f);
			for (const float R : M->Orbits) { Pen.Ring(M->Mid, R, Way_, 0.7f, Flat); }
			if (M->Belt > 0.f) { TArray<V2> Belt; for (int32 i = 0; i <= 120; ++i) { const V2 P = FOkudaInk::Way(i * 3.f); Belt.Add(M->Mid + V2(P.X, P.Y * Flat) * M->Belt); } Pen.Dashed(Belt, 2.f, 4.f, Clear(Tan, 0.65f), 1.6f); }
			const FCornerMap::FBody* To = M->Bodies.FindByPredicate([](const FCornerMap::FBody& B) { return B.bTo; });
			// Where we are going, from where we are.
			if (To && (To->At - M->Ship).Size() > 14.f) { const V2 D = (To->At - M->Ship).GetSafeNormal(), Line_[2] = { M->Ship + D * 9.f, To->At - D * 7.f }; Pen.Dashed(Line_, 3.f, 3.f, Orange, 1.1f, Pen.bMoves ? (float)FMath::Fmod(Pen.Now * -6.0, 6.0) : 0.f); }
			struct FName_ { const FCornerMap::FBody* B; float Dot; FLinearColor Color; int32 Rank; }; TArray<FName_, TInlineAllocator<48>> Names;
			for (const FCornerMap::FBody& B : M->Bodies)
			{
				const APlanetBody* P = Cast<APlanetBody>(B.Of.Get()); const bool bStar = B.Kind == ENavObjectKind::Star, bWorld = B.Kind == ENavObjectKind::Planet; const FLinearColor C = B.bFaint ? Clear(B.Color, 0.8f) : bStar ? Hex(0xFFD98A) : P ? LookOf(*P) : B.Color; float Dot = bStar ? 5.f : B.Kind == ENavObjectKind::Moon ? 1.5f : bWorld ? (P && P->IsGiant() ? 4.4f : 3.4f) : 2.2f;
				// Whose way each ring is: it is bright where it has just been.
				if (B.Orbit > 6.f) { const V2 D = B.Foot - M->Mid; const float At = FMath::RadiansToDegrees(FMath::Atan2(D.X, -D.Y / FMath::Max(Flat, 0.05f))); for (int32 k = 0; k < 4; ++k) { Pen.Arc(M->Mid, B.Orbit, At + 11.f * k, At + 11.f * (k + 1), Clear(C, 0.95f - 0.23f * k), 1.4f, Flat); } }
				if (FMath::Abs(B.At.Y - B.Foot.Y) > 2.f) { Pen.Line(B.Foot, B.At, Clear(C, 0.4f), 0.8f); }
				if (bStar && !B.bFaint) { Pen.Glow(B.At, 19.f, FLinearColor(1.f, 0.62f, 0.2f, 0.95f)); Pen.Disc(B.At, Dot, FLinearColor(1.f, 0.9f, 0.62f)); }
				else if (bStar || P) { Pen.Disc(B.At, Dot, C); }
				else { Pen.Box(B.At.X - Dot, B.At.Y - Dot, Dot * 2.f, Dot * 2.f, C, 0.8f); }
				if (B.bTo) { Pen.Ring(B.At, Dot + 4.5f, Orange, 1.4f); } else if (B.bPointed) { Pen.Ring(B.At, Dot + 3.5f, Lcars::Ink, 1.2f); }
				Pen.Keep(FSlateRect(B.At.X - Dot - 1.5f, B.At.Y - Dot - 1.5f, B.At.X + Dot + 1.5f, B.At.Y + Dot + 1.5f)); if (B.bTo || B.bPointed || bStar || bWorld) { Names.Add({ &B, Dot, B.bTo ? Orange : B.bPointed ? Lcars::Ink : bStar ? Hex(0xFFD98A) : FMath::Lerp(C, Lcars::Ink, 0.25f), B.bTo ? 0 : B.bPointed ? 1 : bStar ? 3 : 4 }); }
			}
			// (Where she stands against the plane, and which way she points on it.)
			const V2 Tip = M->Tip - M->Ship; if (FMath::Abs(M->Ship.Y - M->Foot.Y) > 2.f) { Pen.Line(M->Foot, M->Ship, Clear(Orange, 0.4f), 0.8f); }
			Pen.Disc(M->Ship, 7.f, FLinearColor(0.f, 0.f, 0.f, 0.55f)); Pen.Ring(M->Ship, 7.f, Orange, 1.1f); if (N->bShip) { Pen.Head(M->Ship, FMath::RadiansToDegrees(FMath::Atan2(Tip.X, -Tip.Y)), Orange, 4.8f); } else { Pen.Disc(M->Ship, 2.4f, Orange); }
			const FSlateRect Within(4.f, 17.f, W - 4.f, H - 15.f); Pen.Keep(FSlateRect(M->Ship.X - 7.f, M->Ship.Y - 7.f, M->Ship.X + 7.f, M->Ship.Y + 7.f)); Names.StableSort([](const FName_& A, const FName_& B) { return A.Rank < B.Rank; }); bool bUs = false;
			auto Ours = [&] { if (!bUs) { bUs = true; Pen.Name(N->Name, M->Ship, 10.f, Small, Orange, Within, true); } };
			for (const FName_& X : Names) { if (X.Rank > 1) { Ours(); } Pen.Name(X.B->Name, X.B->At, X.Dot + (X.B->bTo ? 6.f : 3.5f), Small, X.Color, Within, X.Rank <= 1); } Ours();
			Pen.Say(N->System, 7.f, 10.f, Mid, Tan, ESide::Left, 200.f); Pen.Say(N->Count, 7.f, H - 8.f, Small, Dim, ESide::Left, 130.f, false, false); if (!N->To.IsEmpty()) { Pen.Say(N->To, W - 7.f, H - 8.f, Small, Orange, ESide::Right, 196.f, true, false); }
		};
	}

	void Draw(AStarshipPawn& Us, ECornerTab Tab, FCornerReadout& Out)
	{
		Out.bDrawn = true;
		switch (Tab)
		{
		case ECornerTab::Tactical: PictureDetail::Tactical(Us, Out); break;
		case ECornerTab::Systems: PictureDetail::Systems(Us, Out); break;
		case ECornerTab::Comms: PictureDetail::Comms(Us, Out); break;
		case ECornerTab::Science: PictureDetail::Science(Us, Out); break;
		case ECornerTab::Mission: PictureDetail::Mission(Us, Out); break;
		default: break;
		}
	}
}

namespace SlonkCorner::PictureDetail
{
	/** How good a chance is, in blocks: as the mission board's words for one go. */
	static int32 OddsOf(const FString& Word, FLinearColor& Color)
	{
		static const TCHAR* const Words[] = { TEXT("next to none"), TEXT("long odds"), TEXT("even"), TEXT("likely"), TEXT("near certain") };
		for (int32 i = 0; i < 5; ++i) { if (Word.Equals(Words[i], ESearchCase::IgnoreCase)) { Color = i < 2 ? Alarm : i == 2 ? Gold : Green; return i; } } return -1;
	}

	static void PutThing(FOkudaInk& Pen, int32 i, const FCornerCell& C)
	{
		if (C.Look == ECornerLook::Part) { return; }
		const FSlateRect& R = C.At; const float Wide = R.Right - R.Left, High = R.Bottom - R.Top, Y = (R.Top + R.Bottom) * 0.5f; const bool bButton = C.IsButton(), bOver = Pen.Under == i && !C.bDull && bButton, bDown = Pen.Held == i && bOver, bLamp = C.Look == ECornerLook::Lamp, bBare = C.Look == ECornerLook::Bare;
		FLinearColor Text = C.bDull ? Clear(Dim, 0.75f) : C.bLit && !bLamp ? Orange : C.Color; float Pad = bBare ? (bButton ? 0.f : 2.f) : Wide < 24.f ? 2.f : 8.f;
		if (!bBare)
		{
			Pen.Box(R.Left, R.Top, Wide, High, bLamp && C.bLit ? (bOver ? Brighter(C.Color, 0.1f) : C.Color) : bDown ? Hex(0x3A4C72) : bOver ? WellOver : C.bLit ? WellOn : Clear(Well, 0.94f), 2.5f);
			if (C.Bar >= 0.f && C.Bar * Wide > 1.f) { Pen.Box(R.Left, R.Top, Wide * FMath::Min(C.Bar, 1.f), High, Clear(Hex(0x2B4D84), C.bLit ? 0.9f : 0.35f), 2.5f); }
			if (bLamp) { if (C.bLit) { Text = Black; } Pad = 3.f; } else if (Wide >= 24.f) { Pen.Box(R.Left, R.Top, 3.f, High, C.bDull ? Clear(C.Color, 0.35f) : C.Color, 1.f); }
		}
		else if (bOver) { Text = Brighter(Text, 0.3f); }
		// A figure is never cut: it is there first, and the words have what is left beside it. A chance is shown in blocks as well.
		const bool bMiddle = bLamp || (!bBare && Wide < 24.f); const bool bPlain = !bBare && C.Bar < 0.f; float Its = 0.f, Edge = R.Right - (bBare ? 2.f : 6.f); FLinearColor Of = C.bDull ? Clear(Dim, 0.75f) : bPlain ? (C.bLit ? Orange : Dim) : Lcars::Ink;
		if (const int32 Odds = C.Order.Is(TEXT("hail.say")) ? OddsOf(C.Value, Of) : -1; Odds >= 0) { Pen.Blocks(Edge - 30.f, Y - 4.f, 30.f, 8.f, 4, Odds * 0.25f, Of, false, Hex(0x16264A), 2.f); Edge -= 37.f; Its += 37.f; }
		if (!C.Value.IsEmpty()) { Its += Pen.Say(C.Value, Edge, Y, C.Type, Of, ESide::Right, 0.f, !bPlain, false) + 6.f; }
		const float Room = Wide - 2.f * Pad - Its + (bBare || bMiddle ? 0.f : 2.f); Pen.Say(C.Text, bMiddle ? (R.Left + R.Right) * 0.5f : R.Left + Pad, Y, C.Type, Text, bMiddle ? ESide::Middle : ESide::Left, FMath::Max(Room, 6.f)); if (bButton) { Pen.Touch(i, R.Left, R.Top, Wide, High); }
	}
}

namespace SlonkCorner
{
	void Paint(FOkudaInk& Pen, const FCornerReadout& Now, AStarshipPawn* Us)
	{
		using namespace PictureDetail;
		// (The ground of it, as the rows have theirs.)
		if (Now.Tab != ECornerTab::Map) { Pen.Box(0.f, 0.f, W, H, Clear(Panel, 0.8f)); }
		if (Now.Picture) { Now.Picture(Pen, Now.Things); }
		for (int32 i = 0; i < Now.Things.Num(); ++i) { PutThing(Pen, i, Now.Things[i]); }
		// What a click would do where the pointer is, or why it would not.
		if (Us && Now.Things.IsValidIndex(Pen.Under) && Now.HintAt.Right > Now.HintAt.Left)
		{
			const FCornerCell& C = Now.Things[Pen.Under]; const FString Why = C.Order.Id.IsNone() ? FString() : SlonkOrders::Why(*Us, C.Order); const bool bNo = C.bDull && !Why.IsEmpty(); const FString Said = bNo ? Why : !C.Order.Id.IsNone() ? SlonkOrders::Say(*Us, C.Order) : C.Thing.IsValid() ? First(SlonkOrders::Named(*Us, C.Thing.Get())) + TEXT(": what can be ordered") : FString();
			if (!Said.IsEmpty()) { const FSlateRect& R = Now.HintAt; Pen.Box(R.Left, R.Top, R.Right - R.Left, R.Bottom - R.Top, FLinearColor(0.f, 0.f, 0.f, 0.72f), 2.f); Pen.Say(Said, R.Left + 5.f, (R.Top + R.Bottom) * 0.5f, Small, bNo ? Dim : Peach, ESide::Left, R.Right - R.Left - 10.f, false, false); }
		}
	}
}
