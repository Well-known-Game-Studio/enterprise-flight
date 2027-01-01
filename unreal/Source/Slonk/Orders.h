// Slonk - orders: every thing that a captain can have done from the bridge, by its name. A key, a click on a thing in the view, a
// line of the corner display and the captain's own words ("twenty degrees to port") all come to the same order, which knows
// whether it can be given just now, what there is against it if not, who carries it out and what they answer. Design in
// docs/orders-design.md.
#pragma once

#include "CoreMinimal.h"
#include "ShipSystemsComponent.h"

class AStarshipPawn;
namespace SlonkEar { class FSayings; }

namespace SlonkOrders
{
	/** An order as it is given: which, about what, and how much of it. */
	struct FOrder
	{
		FName Id;
		/** The ship, the world or the station that it is about. */
		TWeakObjectPtr<AActor> Of;
		/** How much: degrees up (A) and to starboard (B); a heading (A) and its mark (B); a share of full impulse, a warp factor; which
		 *  shield, system, hail or board; which part of a ship to aim or fire at (A, counted from one: 0 is the whole of her) and on which
		 *  side of her (B), as in SectorNames.h. */
		double A = 0.0, B = 0.0;
		/** A way through space, for the one that is pointed at. */
		FVector Dir = FVector::ZeroVector;

		FOrder() {}
		explicit FOrder(const TCHAR* InId, AActor* InOf = nullptr, double InA = 0.0, double InB = 0.0) : Id(InId), Of(InOf), A(InA), B(InB) {}
		bool operator==(const FOrder& O) const { return Id == O.Id && Of == O.Of && A == O.A && B == O.B && Dir == O.Dir; }
		bool Is(const TCHAR* What) const { return Id == What; }
	};

	/** One that cannot be taken back: a shot, the shields down, words to somebody on the channel. */
	SLONK_API bool IsGrave(const FOrder& Order);
	/** Several, as one sentence: "Raise shields, and come to 213 mark 15". */
	SLONK_API FString SayAll(AStarshipPawn& Us, const TArray<FOrder>& Orders);
	/** What there is to be said against it just now; nothing, when it can be given. */
	SLONK_API FString Why(AStarshipPawn& Us, const FOrder& Order);
	/** Give it. Who carries it out says so (bAloud), or why not; false when it is not done. */
	SLONK_API bool Give(AStarshipPawn& Us, const FOrder& Order, bool bAloud = true);
	/** How it is put: "Hail the Long Haul", "Come to 213 mark 15". And in a list that has the name of the thing at its head: "Hail". */
	SLONK_API FString Say(AStarshipPawn& Us, const FOrder& Order);
	SLONK_API FString Short(AStarshipPawn& Us, const FOrder& Order);
	SLONK_API EStation Whose(const FOrder& Order);
	SLONK_API TArray<FName> All();

	/** What can be ordered of a thing now, what is likeliest first. */
	SLONK_API TArray<FOrder> About(AStarshipPawn& Us, AActor* Thing);

	/** The captain's words made orders of, in the order that they were said in; false when nothing is to be made of them, or not of all
	 *  of them. (Answer: what the bridge says when there is no order in it, as well as it can say why.) */
	SLONK_API bool ReadAll(AStarshipPawn& Us, const FString& Said, TArray<FOrder>& Out, FString* Answer = nullptr);
	/** The same for words that are one order and no more. */
	SLONK_API bool Read(AStarshipPawn& Us, const FString& Said, FOrder& Out);
	/** Said on the bridge: made out and given, or asked for again. */
	SLONK_API bool Hear(AStarshipPawn& Us, const FString& Said);
	/** Who and what there is to be spoken of just now, for the ear (VoiceEar.h). */
	struct SLONK_API FAround
	{
		TArray<FString> Things, Crew;
		/** What stands to be said to whoever is on the channel, if anybody is. */
		TArray<FString> Lines;
		/** Who may be given the helm of her in a dock, as it is said. */
		TArray<FString> Hands;
		bool bChannel = false;
		/** The captain was asked something that is answered with yes or no. */
		bool bAsked = false;
		/** Something is listed that is on no chart. */
		bool bFinds = false;
		static FAround Of(AStarshipPawn& Us);
		bool operator==(const FAround& O) const { return Things == O.Things && Crew == O.Crew && Lines == O.Lines && Hands == O.Hands && bChannel == O.bChannel && bAsked == O.bAsked && bFinds == O.bFinds; }
	};
	/** Everything that may be said of it, made of the same phrases that the words are read with. (On any thread.) */
	SLONK_API void Speakable(const FAround& Around, SlonkEar::FSayings& Out);
	/** What is meant by some words: a name, "her", "the station". */
	SLONK_API AActor* Whom(AStarshipPawn& Us, const FString& Words);

	/** A number that begins at a word: "213", "twenty five", "two one three", "six point five". Goes past it. */
	SLONK_API bool ReadNumber(const TArray<FString>& Words, int32& At, double& Out);
	/** "213 mark 15"; what is below the plane counts down from 360, as it always has. */
	SLONK_API FString SayHeading(const FVector& Dir);
	/** "one quarter impulse". */
	SLONK_API FString SayShare(double Share);
	/** The boards that fill the screen, and what each may be asked for as (with a bar between). */
	int32 NumBoards();
	const TCHAR* BoardWords(int32 Which);
	/** What the bridge calls it in a sentence: "the Long Haul", "contact 3", "Vulcan". */
	SLONK_API FString Named(AStarshipPawn& Us, const AActor* A);
}
