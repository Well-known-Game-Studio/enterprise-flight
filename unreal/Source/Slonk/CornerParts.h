// Slonk - what the corner display's rows (CornerRows.cpp) and its drawings (CornerPictures.cpp) are both made from: whoever is
// about, what there is to be scanned, where the mission is to be done. Not for anybody else.
#pragma once

#include "CornerDisplay.h"
#include "LcarsProse.h"
#include "LcarsTheme.h"
#include "StarshipHUD.h"

class UScienceLogSubsystem;
class UMissionSubsystem;
struct FMission;

namespace SlonkCorner
{
	inline FString Percent(double Share) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(FMath::Clamp(Share, 0.0, 9.99) * 100.0)); }
	inline FLinearColor Health(double Share) { return Share < 0.35 ? Lcars::Alarm : Share < 0.7 ? Lcars::Gold : Lcars::Green; }
	inline FString First(const FString& S) { return S.Left(1).ToUpper() + S.Mid(1); }
	/** What was written for a board, in one paragraph and with nothing marked in it. */
	inline FString Flat(const FString& Text) { FString Out; for (const SlonkProse::FBlock& B : SlonkProse::Blocks(Text)) { Out += (Out.IsEmpty() ? TEXT("") : TEXT(" ")) + SlonkProse::Plain(B.Text); } return Out; }
	double FarFrom(const AStarshipPawn& Us, const AActor* A);
	/** Who stands where: as they stood. */
	TArray<AActor*> Settle(const AStarshipPawn& Us, ECornerTab Tab, const TArray<FCornerPlaces::FWho>& All, int32 Room, FCornerPlaces* Places);
	/** How it stands between us, in as many words as there is room for beside her name. */
	FString InShort(const UShipConductComponent& Her);

	/** Who is about: whom we have locked and those who mean us harm are there whatever else is, then the ships, the nearest first. */
	struct FSeen { AActor* A = nullptr; int32 Rank = 0; double Far = 0.0; bool bTrace = false, bFoe = false; FLinearColor Color = FLinearColor::White; };
	TArray<FSeen> SeenAbout(const AStarshipPawn& Us);

	/** What there is to be scanned: what can be reached and is not in the log yet (rank 0), the nearest first; then what is out of reach (1); then what is in the log (2). */
	struct FThing { AActor* A = nullptr; FString Name; int32 Rank = 0; double Far = 0.0; };
	TArray<FThing> ThingsAbout(const AStarshipPawn& Us);
	/** How much of the system is in the log. */
	bool Survey(const AStarshipPawn& Us, FString& System, int32& Done, int32& All);

	/** Where a mission is to be done: how it is called, and what of all that we have on the charts it is. */
	struct FGoal { bool bIs = false, bHere = false, bLaid = false; FString Where; AActor* To = nullptr; double Far = 0.0; };
	FGoal GoalOf(const AStarshipPawn& Us, const UMissionSubsystem& All, const FMission& M);

}

/** The system map as it stands: where everything is on it, in the display's units (AStarshipHUD::LayMap). */
struct FCornerMap
{
	struct FBody
	{
		TWeakObjectPtr<AActor> Of; FString Name; ENavObjectKind Kind = ENavObjectKind::Planet; FLinearColor Color = FLinearColor::White;
		/** On the plane of the orbits, under it or over it; and how far out it goes round, for a world. */
		FVector2f At = FVector2f::ZeroVector, Foot = FVector2f::ZeroVector; float Orbit = 0.f;
		bool bTo = false, bPointed = false, bFaint = false, bScanned = false;
	};
	TArray<FBody> Bodies;
	TArray<float> Orbits;
	FVector2f Mid = FVector2f::ZeroVector, Ship = FVector2f::ZeroVector, Foot = FVector2f::ZeroVector, Tip = FVector2f::ZeroVector;
	/** How far the circles are flattened, seen from where we see them. */
	float Flat = 1.f, Belt = 0.f;
	bool bThere = false;
};
