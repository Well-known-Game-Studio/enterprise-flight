// Slonk - a world under glass: a small world shut in a shell where a century goes by to the ship's hour, lit by a lamp
// that is failing. The rules of the mission of that kind (Missions.h, EMissionKind::GlassWorld): what a century makes of
// what the ship sends in, which depends on what sort of people they are; and its body in space. Design in
// docs/missions-design.md §8.

#pragma once

#include "CoreMinimal.h"
#include "SpaceTarget.h"
#include "GlassWorld.generated.h"

class AStarshipPawn;
class UMaterialInstanceDynamic;
class USphereComponent;

/** What sort of people they are, which is what the captain has to find out: how a century takes what it is sent.
 *  Makers build whatever they learn at once, and fall out over it. Keepers take a thing exactly as it is given, and
 *  the same thing twice running for a copy of the first. Rivals turn everything on each other, learn from fear, and
 *  hear talk of peace only when they are tired of war. Waiters do nothing for themselves while they think the ship a
 *  power. */
enum class EGlassTemper : uint8 { Makers = 0, Keepers, Rivals, Waiters, Count };

/** What an hour of the ship's work puts into a century of theirs. */
enum class EGlassSend : uint8 { None = 0, Sums, Law, Name, Quiet, Tell, Lamp };

/** What a century came to, where it came to an end of something. */
enum class EGlassTurn : uint8 { On = 0, War, Opened, Armed, Burned };

/** How they stand: what they know (0..5), how they live with each other (0..4), what they make of the ship (0..3: a
 *  ship, a thing to be explained, a sign, a god); whether they have been told that the shell opens; what was last sent
 *  and heard; and how many centuries have gone by, and wars in them, since the ship came. */
struct FGlassState
{
	int32 Learning = 1, Concord = 2, Awe = 2;
	bool bTold = false;
	EGlassSend Last = EGlassSend::None;
	int32 Centuries = 0, Wars = 0;
	bool operator==(const FGlassState& O) const { return Learning == O.Learning && Concord == O.Concord && Awe == O.Awe && bTold == O.bTold && Last == O.Last; }
};

/** The rules, with nothing of the world or the ship in them. */
namespace SlonkGlass
{
	constexpr int32 MaxLearning = 5, MaxConcord = 4, MaxAwe = 3;
	/** What it takes to open the shell from within. */
	constexpr int32 OpenLearning = 4, OpenConcord = 3, OpenAwe = 1;
	/** Centuries of light in the lamp, and those the ship's core puts back into it. */
	constexpr double LampHours = 8.0, FedHours = 3.0;
	/** A year of theirs, in seconds of the ship's. */
	constexpr float YearSeconds = 36.f;

	SLONK_API EGlassTemper Temper(int32 Secret);
	SLONK_API FGlassState Start(int32 Secret);
	/** A century: what was sent and whether it was heard (a sending that went in ragged is a century with nothing
	 *  sent). The state moves; OutAccount says what they made of it. */
	SLONK_API EGlassTurn Century(EGlassTemper T, FGlassState& S, EGlassSend Send, bool bHeard, FString* OutAccount = nullptr);
	/** They would open it as they stand, once they are told. */
	SLONK_API bool CanOpen(const FGlassState& S);
	/** They would live through the shell being broken over them: engines, and some habit of peace. */
	SLONK_API bool CanBearBreaking(const FGlassState& S);
	SLONK_API const TCHAR* LearningText(int32 L);
	SLONK_API const TCHAR* ConcordText(int32 C);
	SLONK_API const TCHAR* AweText(int32 A);
	/** What somebody who has lived among them says of them. */
	SLONK_API const TCHAR* TemperText(EGlassTemper T);
	SLONK_API const TCHAR* SendText(EGlassSend Send);
	/** The state kept in a mission's own numbers (FMission::Gauges), and taken out of them. */
	SLONK_API void Keep(const FGlassState& S, TArray<int32>& Out);
	SLONK_API FGlassState Taken(const TArray<int32>& In);
	/** Left to themselves for these many centuries of light, with nothing more sent: how it ends for them (On: the lamp
	 *  goes out first), and in how many centuries. */
	SLONK_API EGlassTurn LeftAlone(EGlassTemper T, FGlassState S, int32 Hours, int32& OutAfter);
}

/** The shell and the world in it. It lies off the ship's bow until she has come to rest, and stays where it is in the
 *  world from then. The mission tells it how they stand, and it shows it: the lights of the towns, the ground between
 *  the armed camps, the snows that come and go every thirty-six seconds, the ring the lamp makes going round. */
UCLASS()
class SLONK_API AGlassWorld : public ASpaceTarget
{
	GENERATED_BODY()
public:
	AGlassWorld();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	/** Her guns: the first shot into it, and the shot that breaks it, are the mission's to answer. */
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	virtual FString GetDisplayName() const override { return DisplayName; }

	static AGlassWorld* Spawn(UWorld* World, AStarshipPawn* Ship, const FString& Name, int32 MissionId, int32 Secret);
	static AGlassWorld* FindByMission(UWorld* World, int32 MissionId);

	/** How they stand now, and how much of the lamp is left (1: as the ship found it). It comes to it over a few
	 *  seconds: a century going by. */
	void Show(const FGlassState& S, float Lamp, bool bAtOnce = false);
	/** War from pole to pole: the lights go out in a ring. */
	void Burn();
	/** Left to themselves: no longer anything of the ship's to shoot at. */
	void LetBe();
	/** It has come to rest where it is, and is no longer placed from the ship. */
	bool IsAtRest() const { return bAnchored; }
	/** The shell is gone, opened or broken: their days are the stars' now, and the star their light. */
	void Open(bool bBroken);
	/** Within reach of the ship's signals and transporters; and so far off that she has gone away from it (a million
	 *  kilometres: a dozen seconds at full impulse), which it is not to be judged by before it has come to rest. */
	bool InReachOf(const FVector& Where) const { return FVector::Dist(GetActorLocation(), Where) < ReachCm; }
	bool IsLeftBy(const FVector& Where) const { return bAnchored && FVector::Dist(GetActorLocation(), Where) > LeftCm; }

	int32 MissionId = -1;
	/** The bridge has been told that she is out of hail of it. */
	bool bToldAstray = false;
	static constexpr double RadiusCm = 2.0e7;        // two hundred kilometres
	static constexpr double WallCm = 2.025e7;
	static constexpr double OffCm = 6.4e7;           // its middle from the ship, when she comes to rest
	static constexpr double ReachCm = 3.0e9;         // thirty thousand kilometres
	static constexpr double LeftCm = 1.0e11;
	static constexpr float BreakDamage = 900.f;

private:
	UPROPERTY() FString DisplayName;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Mat;
	/** What a hull or a beam meets: a little outside the sphere it is drawn on, so that a ship against the shell has her
	 *  camera outside it too. (The shell gone, it is where their air begins, and the sphere is drawn there still: she comes
	 *  no nearer.) */
	UPROPERTY() TObjectPtr<USphereComponent> Wall;
	TWeakObjectPtr<AStarshipPawn> Ship;
	/** Where it lies from the ship until she is at rest. */
	FVector Off = FVector::ForwardVector;
	bool bAnchored = false, bGone = false, bStruck = false, bLetBe = false;
	float Age = 0.f, DamageTaken = 0.f, Year = 0.f, Fire = 0.f, Opened = 0.f, Cracks = 0.f;
	FVector4f Now = FVector4f(1.f, 2.f, 2.f, 1.f), Want = FVector4f(1.f, 2.f, 2.f, 1.f);   // learning, concord, awe, lamp
	int32 Seed = 0;
};
