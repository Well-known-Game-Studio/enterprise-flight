// Slonk - what the peoples of the galaxy, and single ships of theirs, think of the Enterprise by what she has done to them:
// who they are, whose space is whose, what each deed is worth, and how long it is remembered. Saved to disk.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "SpaceVessel.h"
#include "Standing.generated.h"

/** Something between us and another ship. */
enum class EShipDeed : uint8
{
	/** We fired on her, with nothing of hers fired first; she was destroyed; destroyed after she had struck. */
	FiredOn, Destroyed, Murdered,
	/** She struck to us and was let go; words ended it, or kept it from beginning; we went when we were asked to; she drove us off, or we her. */
	Spared, Talked, Withdrew, DroveUs, DroveThem,
	/** She had us at her mercy; we came when she called. */
	BeatUs, Helped,
	/** She called for help, and we told her that she lied. */
	Doubted,
	/** She told us to take our sensors off her, and we went on till we had seen it all. */
	Scanned, Count
};

namespace SlonkPowers
{
	enum class EPower : uint8 { None, Starfleet, Klingon, Romulan, Orion, Andorian, Vulcan, Tellarite, Count };

	SLONK_API EPower Of(EStarshipClass Class);
	/** What her people go by in the records: "Klingon"; a people of their own, "People 4711"; NAME_None with nobody behind her. */
	SLONK_API FName KeyOf(const ASpaceVessel& Ship);
	SLONK_API FName KeyOf(EPower Power);
	/** The power that goes by this name; None for any other. */
	SLONK_API EPower Called(FName Name);
	/** What a people with no power behind them go by: those whose ships are made by this number (ASpaceVessel::CivilizationSeed). */
	SLONK_API FName KeyOfPeople(int32 Seed);
	/** Two ships of one side: what is done to the one the other takes to heart. */
	SLONK_API bool AreTogether(const ASpaceVessel& A, const ASpaceVessel& B);
	/** What they think of a Starfleet ship they know nothing of, -1 to 1. */
	SLONK_API float FirstRegard(FName Power);
	/** Whose space a place is, in light-years from Sol: nobody's round about home, and between the empires. */
	SLONK_API EPower Holder(const FVector& Ly);
	/** How somebody who thinks this of us looks at us, in a word or two. */
	SLONK_API const TCHAR* RegardWord(float Regard);
	/** "the Klingon Empire". */
	SLONK_API FString PowerName(EPower Power);
	/** A name for a ship of the class, out of its own people's names: the same for the same number. */
	SLONK_API FString ShipName(EStarshipClass Class, int32 Seed);
	/** Some ship or other goes by it, whether she is anywhere about or not. (Starfleet's: ASpaceTraffic::IsShipName.) */
	SLONK_API bool IsShipName(const FString& Name);
	/** The same name, whatever stands between its letters: "Qorvath" is the Qor'vath. */
	SLONK_API bool IsSameName(const FString& A, const FString& B);

	/** What a deed is worth to her people, and to the ship herself. */
	struct FWorth { float People = 0.f, Ship = 0.f; const TCHAR* Told = TEXT(""); };
	SLONK_API FWorth WorthOf(EShipDeed Deed, EPower Power);
	/** Stardates for what a people thinks to go halfway back to what it was. */
	constexpr double HalfBack = 400.0;
}

/** One ship that has cause to remember us. */
USTRUCT(BlueprintType)
struct FShipMemory
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FString Name;
	UPROPERTY(BlueprintReadOnly) FName Power;
	/** Her class and her number, to be met again as she was. */
	UPROPERTY() uint8 Class = 0;
	UPROPERTY() int32 Seed = 0;
	UPROPERTY(BlueprintReadOnly) float Regard = 0.f;
	UPROPERTY(BlueprintReadOnly) double Stardate = 0.0;
	UPROPERTY(BlueprintReadOnly) FString System;
	/** What passed between us last, as the log has it. */
	UPROPERTY(BlueprintReadOnly) FString Last;
	UPROPERTY() uint8 LastDeed = 0;
	UPROPERTY(BlueprintReadOnly) bool bLost = false;
	/** Times we have met with something in it to remember. */
	UPROPERTY(BlueprintReadOnly) int32 Times = 0;
	/** The day of the last kindnesses done to her (a bit for each deed), and which they were. */
	UPROPERTY() double KindDay = -1000.0;
	UPROPERTY() int32 Kinds = 0;
	/** She has had her say about the last of it. */
	UPROPERTY() bool bSpokenOf = false;
};

USTRUCT()
struct FPowerRegard
{
	GENERATED_BODY()
	UPROPERTY() float Regard = 0.f;
	UPROPERTY() double Stardate = 0.0;
};

UCLASS()
class SLONK_API USlonkStandingSaveGame : public USaveGame
{
	GENERATED_BODY()
public:
	UPROPERTY() TMap<FName, FPowerRegard> Powers;
	UPROPERTY() TArray<FShipMemory> Ships;
};

UCLASS()
class SLONK_API UStandingSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	static UStandingSubsystem* Get(const UObject* Context);
	/** Tests: what Get gives in a world with no game about it. */
	static TWeakObjectPtr<UStandingSubsystem> StandIn;

	/** What this people thinks of us now: moved by what we did, and drifting back with time to what it was at first. */
	float With(FName Power) const;
	/** What this ship thinks of us: her people's mind, and her own on top of it. */
	float WithShip(const ASpaceVessel& Ship) const;
	const FShipMemory* Remembers(const FString& Name) const;
	/** Something has passed between us. Where is the system's name. */
	void Note(EShipDeed Deed, const ASpaceVessel& Ship, const FString& Where);
	/** A people has heard of something that we did, and thinks so much the more of us for it, or the less. */
	void Nudge(SlonkPowers::EPower Power, float By) { Nudge(SlonkPowers::KeyOf(Power), By); }
	/** The same of any people, by what they go by in the records (KeyOf). */
	void Nudge(FName Power, float By);
	void SpokenOf(const FString& Name);
	const TArray<FShipMemory>& GetShips() const { return Ships; }
	const TMap<FName, FPowerRegard>& GetPowers() const { return Powers; }
	int32 GetRevision() const { return Revision; }

	void Reset();
	/** Tests: no save slot, and a stardate of their own. */
	void InitForTest(double InStardate) { bNoDisk = true; TestStardate = InStardate; Powers.Reset(); Ships.Reset(); }
	void SetStardateForTest(double InStardate) { TestStardate = InStardate; }

private:
	double Stardate() const;
	void Load();
	void Save();
	FPowerRegard& Power(FName Key);
	UPROPERTY() TMap<FName, FPowerRegard> Powers;
	UPROPERTY() TArray<FShipMemory> Ships;
	int32 Revision = 0;
	bool bNoDisk = false;
	double TestStardate = 0.0;
	static const TCHAR* SlotName;
};
