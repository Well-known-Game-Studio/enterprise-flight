// Slonk - the ships that keep company with the Enterprise: Starfleet is called for help or a ship is asked to join us, she leaves
// what she was at, comes, flies with us, does as she is asked or says why not, and goes back to her work. The rules are in FleetAid.h,
// what she does at the helm in ShipConduct.h, her own life in Fleet.h.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "FleetAid.h"
#include "FleetCompany.generated.h"

class AProceduralStarship;
class AStarshipPawn;
class ASpaceVessel;
class UFleetSubsystem;

UCLASS(ClassGroup = (Slonk))
class SLONK_API UFleetCompanyComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UFleetCompanyComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	/** The Enterprise's, from wherever the captain is. */
	static UFleetCompanyComponent* Of(const UObject* Context);

	/** A ship of the fleet's at this star, and what she would say to being asked. */
	struct FOffer
	{
		TWeakObjectPtr<AProceduralStarship> Ship;
		SlonkAid::FAidReply Reply;
		/** Seconds till she would be here, all told. */
		double Seconds = 0.0;
		double Rank = 0.0;
	};
	/** The best to ask first; those who would not come are at the end. */
	TArray<FOffer> Offers(bool bNeed) const;
	/** Somebody is at us. */
	bool UnderAttack() const;
	/** We are being fought, or cannot fight. */
	bool InNeed() const;
	/** Said to all who can hear, which is everybody at this star: whoever is best placed comes. Whether anybody does. */
	bool Call();
	/** That has just been said, and there is no saying it again for a moment. */
	bool IsCalling() const { return Repeat > 0.f; }
	/** One ship asked. Whether she comes. */
	bool Ask(AProceduralStarship& Ship);

	struct FMember
	{
		TWeakObjectPtr<AProceduralStarship> Ship;
		FString Name;
		/** Seconds till she can go, then on her way, then here. */
		float Ready = 0.f;
		bool bUnderWay = false, bHere = false;
		/** She was called to help; she left work for it; she has fought by us. */
		bool bNeed = false, bLeftWork = false, bFought = false;
		float Quiet = 0.f;
		int32 Place = 0;
		bool bCouldWarp = true;
		/** Where she was, for one that nobody has a record of. */
		FVector Was = FVector::ZeroVector;
	};
	const TArray<FMember>& GetMembers() const { return Members; }
	const FMember* Find(const AActor* Ship) const;
	/** The Enterprise and all who are with her, if this is one of them (nobody, if not): none of them hits another by mischance. */
	static TArray<AActor*> SideOf(const AActor* One);
	/** An order given to a ship that is with us. Whether she does it. */
	bool Give(AProceduralStarship& Ship, SlonkAid::EOrder Order);
	/** A line on her for a board: "with us", "with us in 12 seconds". */
	FString StateText(const FMember& M) const;

private:
	TArray<FMember> Members;
	float LookTimer = 0.f, Repeat = 0.f;
	bool bWarp = false;
	int32 Spoken = 0;
	AStarshipPawn* Us() const;
	UFleetSubsystem* Fleet() const;
	SlonkAid::FAsked Seen(const AProceduralStarship& Ship, bool bNeed) const;
	SlonkAid::FMark MarkOf(const AProceduralStarship& Friend, const ASpaceVessel& At) const;
	FMember& Add(AProceduralStarship& Ship, const SlonkAid::FAidReply& Reply, bool bNeed);
	/** Seconds that it would take her to get here at her cruise. */
	double TripOf(const AProceduralStarship& Ship) const;
	/** She comes out of warp by us, wherever we are by then. */
	void Bring(AProceduralStarship& Ship, int32 Place) const;
	/** Those who have just left us, and for how long yet they do not come back of their own accord. */
	TArray<TPair<TWeakObjectPtr<AProceduralStarship>, float>> Gone;
	/** A place near us to come out of warp at, clear of a world. */
	FVector Arrival(int32 Place) const;
	/** She is here, and does what those who are with us do. */
	void Joined(FMember& M);
	/** She leaves us. bGo: and goes back to where she came from. */
	void Release(int32 Index, const FString& Words, bool bGo = true);
	/** Any of the fleet's near enough to see that we are fired on comes without being asked. */
	void LookForFriends();
	void Speak(const AProceduralStarship& Ship, const FString& Words);
};
