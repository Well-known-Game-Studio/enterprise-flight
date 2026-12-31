// Slonk - calling Starfleet for help, and keeping company: which ship of the fleet's would come and how soon, what she says to it,
// and what she will do when she is asked to fire on somebody. Rules only, with no world about them, so that they can be tested.
#pragma once

#include "CoreMinimal.h"
#include "Missions.h"

enum class EFleetTask : uint8;
enum class EFleetTrouble : uint8;

namespace SlonkAid
{
	/** What a ship that keeps company with us has been asked to do: fly with us, and of those who are at us go for the one that we
	 *  are at; go for what our weapons are on now, and keep at it; stay where she is; fly with us, and take whoever else is at us;
	 *  and go back to her own work. */
	enum class EOrder : uint8 { WithUs, Attack, Hold, Cover, Go, Count };

	/** What comes of asking. Wrong: it is one of their own that we are fighting. Far: at another star, or on her way to one. */
	enum class EAnswer : uint8 { Coming, Busy, Hurt, Unwilling, Wrong, Far, Count };

	/** A ship of the fleet's as she is when she is asked, and what she is asked for. */
	struct FAsked
	{
		/** At this star, and in space where she can be seen to come from. */
		bool bHere = true;
		EFleetTask Task = (EFleetTask)0;
		EFleetTrouble Trouble = (EFleetTrouble)0;
		EMissionKind Work = EMissionKind::Patrol;
		float Condition = 1.f;
		/** Something she carries can be fired. */
		bool bArmed = true;
		/** What they think of us, -1 to 1. */
		float Relation = 0.f;
		/** We are fighting, or crippled: it is a call for help, and not for company. */
		bool bNeed = false;
		/** Whom we are fighting is a friend of theirs, and we began it. */
		bool bWrong = false;
	};

	struct FAidReply
	{
		EAnswer Answer = EAnswer::Far;
		/** Seconds before she can go to warp, if she comes. */
		float ReadySeconds = 0.f;
	};

	/** The same ship asked the same thing gives the same answer: there is no luck in it. */
	SLONK_API FAidReply Ask(const FAsked& Of);
	/** Of two that would come, who is the better to ask: sooner here, and in a state to be of use. Less is better. */
	SLONK_API double Rank(const FAidReply& Reply, double TripSeconds, float Condition);
	/** How a captain puts it. Pick chooses among the ways there are. */
	SLONK_API FString Say(EAnswer Answer, bool bNeed, int32 Pick);

	/** Somebody we would have her fire on. */
	struct FMark
	{
		/** Starfleet's, or of a people that stands with us. */
		bool bFriend = false;
		/** She has struck, or cannot fight any more. */
		bool bBeaten = false;
		/** She has hit one of ours, or is fighting us now. */
		bool bHostile = false;
		/** It was we who fired first. */
		bool bWeBegan = false;
		/** It has been made up between her and us. */
		bool bSettled = false;
	};
	enum class EWill : uint8 { Will, Friend, Beaten, Settled, Harmless, Ours, Count };
	/** Whether a Starfleet captain fires on her because we say so: at whoever is fighting us, unless we began it and she is not sure of us. */
	SLONK_API EWill WillFire(const FMark& At, float Relation);
	SLONK_API FString SayWill(EWill Will, int32 Pick);

	/** The order as it is given, and what it means, for the list. */
	SLONK_API FString OrderText(EOrder Order);
	SLONK_API FString OrderMeans(EOrder Order);
	/** What she is at, as an order carried out: "with us". */
	SLONK_API FString Doing(EOrder Order);
	/** No more than this many are asked away from their work at once. */
	constexpr int32 Most = 3;
}
