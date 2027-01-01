// Slonk - what the corner display's drawings (CornerPictures.cpp) and the consoles' (ConsolePictures.cpp) are both drawn with: the sizes
// of their type, their colours, what a ship or a world looks like on them and where it stands. Not for anybody else.
#pragma once

#include "CornerParts.h"
#include "CloakContact.h"
#include "FlightDisplay.h"
#include "PlanetBody.h"
#include "StarshipPawn.h"
#include "WarpDriveComponent.h"

namespace SlonkCorner::PictureDetail
{
	using SlonkOrders::FOrder;
	using ESide = FOkudaInk::ESide;
	using V2 = FVector2f;
	using namespace Lcars;

	/** One of the things on a drawing, as it looks; and the place where it can be clicked (FOkudaInk::FSpot::Which is i). */
	void PutThing(FOkudaInk& Pen, int32 i, const FCornerCell& C);

	namespace Pictures
	{
		constexpr float W = UFlightDisplay::MapW, H = UFlightDisplay::MapH;
		/** Sizes of type on the drawings: a name, a line of it, a small word beside a figure. */
		constexpr float Big = 10.5f, Mid = 9.f, Small = 8.f;
		inline FLinearColor Clear(const FLinearColor& C, float A) { return FLinearColor(C.R, C.G, C.B, C.A * A); }
		inline const FLinearColor Blue = Hex(0x2F7FE0), Teal = Hex(0x5FE0D0), Navy = Hex(0x12305C);
		/** What cannot be ordered just now is dull, as the rows have it. */
		inline FCornerCell Can(AStarshipPawn& Us, const FString& Text, const FOrder& O, const FLinearColor& C, const FString& Value = FString()) { return FCornerCell(Text, Value, C).Does(O).Dull(!SlonkOrders::Why(Us, O).IsEmpty()); }
		/** The ship that we are in, or the shuttle. */
		inline FString CraftOf(const AStarshipPawn& S) { return S.IsShuttle() ? FString(TEXT("Shuttle")) : FString(TEXT("Enterprise")); }
		/** Whether a ship can be followed at this moment. (One that has cloaked since the reading is not drawn where she is: the reading may be as old as a button has been held down.) */
		inline bool StillSeen(const AStarshipPawn& S, const AActor& A) { return SlonkCloak::Observe(&A, &S) == SlonkCloak::EContact::Track; }
		/** What she is called where there is little room: without what every ship of ours has before her name, or what kind a contact is. */
		inline FString Brief(const FString& Name) { FString Is = Name, Kind; if (Name.StartsWith(TEXT("Contact "))) { Name.Split(TEXT(","), &Is, &Kind); } return Is.StartsWith(TEXT("USS ")) ? Is.Mid(4) : Is; }
		/** Where a thing is from the bridge: its bearing, and how far over us (degrees). */
		inline float BearingOf(const AStarshipPawn& Us, const AActor& A, float* Over = nullptr)
		{
			const FVector L = Us.GetActorTransform().InverseTransformPositionNoScale(A.GetActorLocation()); if (Over) { *Over = (float)FMath::RadiansToDegrees(FMath::Atan2(L.Z, L.Size2D())); }
			return (float)FMath::RadiansToDegrees(FMath::Atan2(L.Y, L.X));
		}
		/** And which way it points, seen from above our deck. */
		inline float HeadingOf(const AStarshipPawn& Us, const AActor& A) { const FVector F = Us.GetActorTransform().InverseTransformVectorNoScale(A.GetActorForwardVector()); return (float)FMath::RadiansToDegrees(FMath::Atan2(F.Y, F.X)); }
		/** How long at the factor that is set; nothing, for a way that is not one for the warp drive. */
		inline FString WarpTime(const AStarshipPawn& Us, double Cm)
		{
			const UWarpDriveComponent* Warp = Us.WarpDrive; if (!Warp || Cm < 1.0e11) { return FString(); } const double Hours = UWarpDriveComponent::HoursFor(Cm, Warp->WarpFactor);
			return Hours * 60.0 < 1.0 ? FString::Printf(TEXT("%.0f s"), Hours * 3600.0) : Hours < 1.0 ? FString::Printf(TEXT("%.0f min"), Hours * 60.0) : Hours < 48.0 ? FString::Printf(TEXT("%.0f h %.0f min"), FMath::FloorToDouble(Hours), FMath::FloorToDouble(FMath::Frac(Hours) * 60.0)) : FString::Printf(TEXT("%.1f days"), Hours / 24.0);
		}
		/** How far out on a scope something so far off is: each ring ten times as far as the one within it. */
		inline float FarOut(double Cm, double From, double To, float R0, float R1) { return FMath::Lerp(R0, R1, (float)FMath::Clamp(FMath::Loge(FMath::Max(Cm, From) / From) / FMath::Loge(FMath::Max(To / From, 1.01)), 0.0, 1.0)); }
		/** What a world looks like from far off. */
		inline FLinearColor LookOf(const APlanetBody& P)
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
