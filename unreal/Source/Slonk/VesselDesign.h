#pragma once

#include "SpaceVessel.h"

struct FFleetShip;

namespace SlonkDesign
{
	// The fleet keeps the physical recipe separate from its crew and operational state.
	struct FRecipe
	{
		EStarshipClass Class;
		int32 Seed;
		float LengthCm;
		int32 Version = 1;
	};

	inline bool IsFleetClass(EStarshipClass Class)
	{
		return Class == EStarshipClass::Constitution || Class == EStarshipClass::Miranda || Class == EStarshipClass::Excelsior;
	}

	inline bool IsKtinga(EStarshipClass Class)
	{
		return Class == EStarshipClass::Ktinga || Class == EStarshipClass::KtingaFlagship;
	}

	inline bool IsKlingon(EStarshipClass Class)
	{
		return Class == EStarshipClass::D7 || IsKtinga(Class);
	}

	inline bool IsWarbird(EStarshipClass Class)
	{
		return Class == EStarshipClass::Dderidex || Class == EStarshipClass::RomulanHeavyWarbird;
	}

	inline bool IsRomulan(EStarshipClass Class)
	{
		return Class == EStarshipClass::RomulanBirdOfPrey || Class == EStarshipClass::RomulanStormwing ||
			Class == EStarshipClass::RomulanScout || Class == EStarshipClass::RomulanEscort || IsWarbird(Class);
	}

	inline bool IsOrion(EStarshipClass Class)
	{
		return Class==EStarshipClass::OrionPirate || Class==EStarshipClass::OrionMerchant ||
			Class==EStarshipClass::OrionInterceptor;
	}

	void BuildOrion(EStarshipClass Class, int32 Seed, float Length, UDynamicMesh* Hull,
		UDynamicMesh* Glow, UDynamicMesh* Warm, TArray<FRunningLight>& Lamps, TArray<FHullFloodlight>& Floods);

	inline bool IsAndorian(EStarshipClass Class)
	{
		return Class==EStarshipClass::AndorianEscort || Class==EStarshipClass::AndorianCruiser ||
			Class==EStarshipClass::AndorianPatrol;
	}

	void TellariteFinish(UMaterialInstanceDynamic* Mat,float Length,int32 Seed,int Slot);
	void VulcanFinish(UMaterialInstanceDynamic* Mat,float Length,int32 Seed,int Slot);
	void AndorianFinish(UMaterialInstanceDynamic* Mat,float Length,int32 Seed,int Slot);
	void BuildAndorian(EStarshipClass Class, int32 Seed, float Length, UDynamicMesh* Hull,
		UDynamicMesh* Glow, UDynamicMesh* Warm, TArray<FRunningLight>& Lamps);

	inline bool IsVulcan(EStarshipClass Class)
	{
		return Class==EStarshipClass::VulcanSurvey || Class==EStarshipClass::VulcanCruiser ||
			Class==EStarshipClass::VulcanLaunch;
	}

	// Normalized launch cycle. Travel is relative to the cruiser so floating
	// origin shifts and carrier movement do not displace the craft.
	inline constexpr float VulcanLaunchScale=.085f;
	inline float VulcanCycleFold(float T)
	{
		return FMath::Clamp(FMath::Min(T,1.f-T)/.15f,0.f,1.f);
	}

	FTransform VulcanLaunchPose(float Length,float Phase);

	inline constexpr double VulcanPivotX=-.154;
	inline FTransform VulcanDrivePose(float Length,float Phase)
	{
		const FVector Pivot(VulcanPivotX*Length,0,0);
		const FQuat Rotation=FRotator(90.*FMath::SmoothStep(0.f,1.f,Phase),0,0).Quaternion();
		return FTransform(Rotation,Pivot-Rotation.RotateVector(Pivot));
	}

	void BuildVulcan(EStarshipClass Class,int32 Seed,float Length,UDynamicMesh* Hull,
		UDynamicMesh* Glow,UDynamicMesh* Warm,TArray<FRunningLight>& Lamps,
		UDynamicMesh* Rotor=nullptr,UDynamicMesh* Liner=nullptr);

	inline bool IsTellarite(EStarshipClass Class)
	{
		return Class==EStarshipClass::TellariteCruiser || Class==EStarshipClass::TellariteFreighter ||
			Class==EStarshipClass::TellariteTug;
	}

	void BuildTellarite(EStarshipClass Class,int32 Seed,float Length,UDynamicMesh* Hull,
		UDynamicMesh* Glow,UDynamicMesh* Warm,TArray<FRunningLight>& Lamps);

	inline bool UsesPlating(EStarshipClass Class)
	{
		return IsFleetClass(Class) || IsKlingon(Class) || IsRomulan(Class) || IsOrion(Class) || IsTellarite(Class) || IsVulcan(Class) || IsAndorian(Class);
	}

	void BuildRomulan(EStarshipClass Class, int32 Seed, float Length, UDynamicMesh* Hull,
		UDynamicMesh* Glow, UDynamicMesh* Warm, TArray<FRunningLight>& Lamps, TArray<FHullFloodlight>& Floods,
		TArray<FIntPoint>* FineRanges=nullptr);

	void BuildKlingon(EStarshipClass Class, int32 Seed, float Length, UDynamicMesh* Hull,
		UDynamicMesh* Glow, UDynamicMesh* Warm, TArray<FRunningLight>& Lamps, TArray<FHullFloodlight>& Floods,
		AProceduralStarship* Vessel = nullptr);

	FRecipe Patrol(const FString& Registry, const FFleetShip* Record);
	/** The length each class was drawn to (docs/vessel-generation.md), in cm. */
	float WorkingLength(EStarshipClass Class);
	const TCHAR* ClassName(EStarshipClass Class);
	EStarshipClass ResolveShip(EStarshipClass Class, FRandomStream& Stream);
	EStationStyle ResolveStation(EStationStyle Style, FRandomStream& Stream);

	// Construction dimensions are fractions of overall length, in ship-local coordinates.
	struct FLayout
	{
		int32 Count;
		float Span;
		float Rake;
	};
	FLayout Layout(EStarshipClass Class, int32 Seed);
	void BuildEncounter(EStarshipClass Class, const FLayout& Plan, float Length, UDynamicMesh* Hull,
		UDynamicMesh* Glow, UDynamicMesh* Warm, TArray<FRunningLight>& Lamps);
}
