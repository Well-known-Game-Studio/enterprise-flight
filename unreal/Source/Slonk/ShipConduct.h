// Slonk - the captain of another ship: looks at whoever is near, asks the mind (ShipMind.h) what to make of it, and flies, shields,
// fires, cloaks and speaks accordingly. Ships of one side come to each other's help.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "FleetAid.h"
#include "GunAim.h"
#include "ShipMind.h"
#include "ShipConduct.generated.h"

class AProceduralStarship;
class APhaserBeam;
class APlanetBody;
class AStarshipPawn;

/** How she lies in wait (Snare.h): cloaked, in our wake; with a world between us; dark, where she is; and on her way out of it, round the
 *  world to us. */
enum class ELie : uint8 { None, Wake, Behind, Dark, Rush };
/** How it ended between her and us, the last time: she went; she struck; it was agreed; we went, or were lost sight of; or she beat us. */
enum class EParting : uint8 { None, Left, Struck, Agreed, LetGo, BeatUs };

UCLASS()
class SLONK_API UShipConductComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UShipConductComponent();
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	/** How far off a captain takes any notice of another ship (cm), and from how far others of her side come to her help. */
	static constexpr double NoticeCm = 3.0e8;
	static constexpr double HelpCm = 5.0e7;
	/** No ship made for space comes lower than this over a world (cm). */
	static constexpr double FloorCm = 1.2e7;

	/** One frame of it, from the ship's own tick; whether the captain has the helm (the patrol is let be while it is so). */
	bool Conduct(float Dt);
	/** The ship was hit, and what it took of all that she can take. */
	void Struck(float Share, AActor* By);
	/** Our scan of her is done: all there is to know of her, and not by stealth. */
	void Looked();
	/** She would mind being scanned by us, and do something about it: none that has other things to think of, or is with us. */
	bool ResentsScan() const;
	/** She is keeping our sensors out as well as she can. */
	bool IsJamming() const { return IsAboutUs() && Mind.IsJamming(); }
	/** One of her side has been fired on near by. */
	void Alarm(AActor* By);
	/** Those of the victim's side near enough to help take it up with whoever did it. */
	static void RaiseAlarm(const ASpaceVessel& Victim, AActor* By);

	AActor* GetFoe() const { return Foe.Get(); }
	/** Something she carries can be fired. */
	bool HasFire() const;
	const SlonkMind::FMind& GetMind() const { return Mind; }
	/** She is about something that is not her own business: warning, fighting, leaving or beaten. */
	bool IsEngaged() const { return bMinded && Mind.GetMood() != SlonkMind::EMood::Calm; }
	/** It is the Enterprise that she is about. */
	bool IsAboutUs() const;
	EVesselPosture GetPosture() const;
	/** The same towards whoever it is that she is fighting. */
	EVesselPosture GetPostureOf() const;
	/** Any ship that the Enterprise has something to settle with, now: the nearest. */
	static UShipConductComponent* AboutUs(const UObject* Context);

	/** What they may be told, the odds of it with somebody of this skill to say it, and the saying (Roll 0 to 1). */
	bool CanHail(SlonkMind::EHail Hail) const;
	/** The same of one that has had no thought of us till now: she can be wished a good day. */
	bool CouldHail(SlonkMind::EHail Hail) const;
	float OddsOf(SlonkMind::EHail Hail, float Skill) const;
	bool Hail(SlonkMind::EHail Hail, float Roll, float Skill);

	/** What we say to her, by whoever aboard is best at it: said aloud, and answered. Whether she took it. */
	static bool HailFrom(AStarshipPawn& Us, UShipConductComponent& To, SlonkMind::EHail Hail);
	static float SkillOf(const AStarshipPawn& Us);
	/** The ships that could hear us: one that waits for an answer first, then what we have our weapons on, then the nearest. */
	static TArray<UShipConductComponent*> InHail(const AStarshipPawn& Us);
	const FString& GetLastWords() const { return LastWords; }
	/** Seconds since she said them. */
	double SinceSaid() const;
	/** What she is about, for a line on a board. */
	FString StateText() const;

	/** What she thinks of us, whoever she is about: her people's mind and her own, and for a ship of the fleet's what is between her and us. */
	float RegardForUs() const;
	SlonkMind::FOther Look() const;
	SlonkMind::FOwn Self() const;
	/** The Enterprise's worth in a fight as she is, by the measure of FNature::Might. */
	static float MightOfUs(const AStarshipPawn& Us);
	/** She has come to speak to the Enterprise: of the last time they met, or only to pass the time of day. */
	void HasWords() { bHasWords = true; }
	/** No beam outlives the ship that fires it, nor her being here. */
	void StopBeam();
	/** She keeps company with the Enterprise from now on (FleetCompany.h): she does as she is asked, and flies in this place beside us
	 *  (0 to starboard, 1 to port, 2 ahead and over us). */
	void Join(SlonkAid::EOrder InOrder, int32 InPlace);
	void Give(SlonkAid::EOrder InOrder, AActor* InMark = nullptr);
	/** She goes back to being nobody's. */
	void Part();
	/** Somebody that she can fight: there, in reach, and not beaten. */
	bool IsFit(const AActor* A) const;
	/** Somebody that has hit us and not made it up, or is at us now. */
	static bool IsAtUs(const ASpaceVessel& V);
	/** She has made her peace with us, whether she stays or is on her way. */
	bool IsSettled() const;
	/** She moves after we have, and we go by each other; or as before. */
	void GoWithUs(bool bGo);
	/** She is keeping her place by us, and goes as we go. */
	bool IsBeside() const { return bCompany && bBeside; }
	/** Lying by us and going as we go, friend or not: her way is ours, and none of her own. */
	bool GoesWithUs() const { return IsBeside() || bAbreast; }
	bool IsCompany() const { return bCompany; }
	/** So much of her way is ours, taken up to fight us as we go. */
	FVector CarriedOf(const AActor* Whom) const { return Whom && bFlying && Foe.Get() == Whom ? Carried : FVector::ZeroVector; }
	/** She is at Whom, and goes as they go: whatever way she has on her is theirs, and what she does by them. */
	bool FliesBy(const AActor* Whom) const { return Whom && bFlying && Foe.Get() == Whom && Mind.GetMove() == SlonkMind::EMove::Attack; }
	/** She moves in a frame when we have. */
	bool MovesAfterUs() const { return bAfterUs; }
	/** Seconds that her beam has been on us, and that it has gone by us. */
	double GetOnUs() const { return OnUs; }
	double GetWide() const { return Wide; }
	/** A world that is between the two, if there is one. */
	static AActor* WorldBetween(const UWorld& World, const FVector& A, const FVector& B);
	/** How long she has had one between her and whom she is at; and so long, and she has lost them (seconds). */
	float GetBlindFor() const { return BlindFor; }
	static constexpr float LostSeconds = 45.f;
	SlonkAid::EOrder GetOrder() const { return Order; }
	/** The place she keeps, as seen from the Enterprise (cm). */
	static FVector PlaceOf(int32 Place);
	/** Tests: no thinking of her own till she is told of somebody. */
	void SetFoe(AActor* InFoe);

	/** She lies in wait for us from now on, and does nothing else till she is told, or is hit. Which: of several, or they would lie in
	 *  one place. */
	void LieInWait(ELie How, APlanetBody* World = nullptr, int32 Which = 0);
	bool IsLying() const { return Lie != ELie::None; }
	/** Now: she strikes. Round the world first, if there is one between us; Side is which way she comes. */
	void Spring(const FVector& Side, bool bSpeaks = true);
	/** She has been found, and has to say something: from where she is, or come round to where she can be seen. */
	void Caught(const FVector& Side, bool bSpeaks = true, bool bHarm = true);
	EParting GetParting() const { return Parting; }
	/** Up from where she lay, whatever comes of it. */
	void GetUp();
	/** Seconds that it takes her to come round a world; and how far off us she ends (cm). */
	static constexpr float RushSeconds = 13.f;
	static constexpr double RushCm = 1.4e6;

private:
	AProceduralStarship* Ship() const;
	void Think(float Dt);
	/** What has come of the last of it: the words said, and what it is to be remembered as. */
	/** bAgreed: she took what we said; bTalked: and it was that which ended it. */
	void Follow(SlonkMind::EMood Was, bool bAgreed = false, bool bTalked = false);
	void SayAll();
	void Utter(AStarshipPawn& Us, const FString& Words, bool bHard);
	void SpeakFirst(const SlonkMind::FOther& Other);
	bool Fly(float Dt);
	void Fire(float Dt);
	/** As fast as she goes by a world, so far from its middle (cm/s): she keeps an eye on the ground, and no faster than she can turn round it. So a
	 *  ship with a good hand at the helm can leave her behind there, who in the open is never left. */
	double MostBy(const AActor& World, double R) const;
	/** Somebody who is at them together with her, and has them in sight, tells her where they are. */
	bool IsToldOf(const AActor& Them) const;
	/** Round the world that is between her and whom she is at: whether she flew so. */
	bool GoRound(float Dt);
	/** Under way out of here at warp, once she is clear. */
	void TickDeparture(float Dt);
	void LookAbout();
	/** What she was asked to do, done: whom she fights for us, if anybody. */
	void Obey();
	AActor* Whom() const;
	/** She is done with whom she was sent at, and what she has in flight goes no further. */
	void Drop();
	/** It has been settled with this one, and at once: a beam that is on her for one breath longer would begin it again. */
	void CallOff(const AActor* At);
	/** Beside us, wherever we go. */
	bool KeepPlace(float Dt);
	/** Not down into the air of a world. */
	FVector Above(const FVector& At) const;

	SlonkMind::FMind Mind;
	SlonkMind::FHelm Helm;
	TWeakObjectPtr<AActor> Foe;
	TWeakObjectPtr<APhaserBeam> Beam;
	TWeakObjectPtr<APlanetBody> Over;
	TArray<TWeakObjectPtr<ASpaceVessel>> Near;
	FVector FoeLast = FVector::ZeroVector, FoeVelocity = FVector::ZeroVector, Carried = FVector::ZeroVector, Lean = FVector::ZeroVector;
	float ThinkTimer = 0.f, SinceThought = 0.f, AboutTimer = 0.f, BeamTimer = 0.f, TorpedoTimer = 3.f, FiredAgo = 100.f, LowFor = 0.f, LeavingFor = 0.f;
	int32 SaidCount = 0;
	FString LastWords;
	double SaidAt = -1.0e6;
	bool bMinded = false, bFoeSeen = false, bFlying = false, bHasWords = false, bToldBegan = false, bToldSpared = false, bFought = false;
	/** We have fired on her since we were beaten: she owes us no mercy. */
	bool bDefied = false;
	/** She asked us to go: it was not that we had our weapons on her. */
	bool bAsked = false;
	bool bAfterUs = false;
	SlonkAim::FTrack Track;
	double OnUs = 0.0, Wide = 0.0;
	float BlindFor = 0.f, RoundFor = 0.f;
	TWeakObjectPtr<AActor> Behind;
	/** About which she goes round it, and how fast (cm/s). */
	FVector RoundAxis = FVector::ZeroVector;
	double RoundSpeed = 0.0;
	bool bCompany = false, bOnOrders = false;
	SlonkAid::EOrder Order = SlonkAid::EOrder::WithUs;
	TWeakObjectPtr<AActor> Mark;
	int32 Place = 0;
	/** Where she is from us, and which way we have been heading, a moment behind. */
	FVector Beside = FVector::ZeroVector;
	FQuat Heading = FQuat::Identity;
	bool bBeside = false;
	ELie Lie = ELie::None;
	TWeakObjectPtr<APlanetBody> LieBy;
	FVector RushSide = FVector::RightVector;
	float RushFor = 0.f;
	int32 LieAs = 0;
	bool bRushStrikes = false;
	/** (Of several, one does the talking.) */
	bool bSpeaksForThem = true;
	/** She was up to no good there; and she has been found, so that it was she who had to explain herself, and not we to go. */
	bool bMeantHarm = true, bFoundOut = false;
	EParting Parting = EParting::None;
	/** Out of our wake, or come round a world to our side, she goes as we go for a while, to the last centimetre of it: at the speeds that
	 *  we go she would be left behind before she had said a word. */
	bool bAbreast = false;
	float AbreastFor = 0.f;
	void FallBack();
	/** Held in a beam, where she was a moment ago: let go, she has the way on her that she was towed at. */
	FVector TowedFrom = FVector::ZeroVector;
	bool bTowed = false;
	bool LieStill(float Dt);
	/** She is where she can see us: what she came for. */
	void Out(bool bStrikes);
};
