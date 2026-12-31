// Slonk - a stage for tests of the helm: the Enterprise with somebody in the chair, the display, the clock and other ships.
#pragma once

#include "SlonkMeeting.h"
#include "../GameClock.h"
#include "../StarshipHUD.h"
#include "../StarshipMovementComponent.h"
#include "../StarshipPlayerController.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "UObject/Script.h"

namespace SlonkTest
{
	/** The Enterprise with somebody at her helm, a display with a mark on it, and the clock: her own autopilot, her own movement. */
	struct FHelmStage : FMeeting
	{
		/** (What one tells another by the engine's own events is heard, as in a game: that she has run into something, that a torpedo has.) */
		FEditorScriptExecutionGuard Events;
		AStarshipPlayerController* Captain = nullptr; AStarshipHUD* Hud = nullptr; UGameClockSubsystem* Clock = nullptr; float Least = 1.0e9f, Fastest = 0.f, Seconds = 0.f;
		FHelmStage(const TCHAR* Name, float Asked = 60.f) : FMeeting(Name)
		{
			AStarshipPlayerController* PC = Captain = World->SpawnActor<AStarshipPlayerController>(); PC->PlayerState = World->SpawnActor<APlayerState>();
			Hud = World->SpawnActor<AStarshipHUD>(); Hud->PlayerOwner = PC; Hud->CornerDrawnForTest = false; PC->MyHUD = Hud; PC->Possess(Us);
			FScriptDelegate Hit; Hit.BindUFunction(Us, TEXT("HandleCollision")); Us->Movement->OnCollision.Add(Hit);
			Clock = UGameClockSubsystem::Get(Us); Clock->SetRequested(Asked);
		}
		/** Every ship goes on by the way that she has on her; and in the order of the game: they move, we move, and then the helm looks where
		 *  everybody is and says what is to be done in the next. */
		void Frame(float Dt = 1.f / 24.f)
		{
			World->DeltaTimeSeconds = Dt; ++GFrameCounter; const float Sim = UGameClockSubsystem::Sim(Us, Dt);
			for (AProceduralStarship* S : Ships) { S->SetActorLocation(S->GetActorLocation() + S->Velocity * Sim); }
			Us->Movement->TickComponent(Dt, LEVELTICK_All, nullptr); Us->HelmForTest(Dt); Seconds += Dt; Least = FMath::Min(Least, Clock->GetScale()); Fastest = FMath::Max(Fastest, Clock->GetScale());
		}
		/** To the mark on impulse. How many seconds it took her, or -1. */
		float Leg(AActor* Mark, double StandoffKm, float Most = 200.f)
		{
			Hud->NavTarget = Mark; Us->SetAutopilot(2, StandoffKm, 0.5f); Seconds = 0.f;
			while (Us->AutopilotState == 2 && Seconds < Most) { Frame(); }
			return Us->AutopilotState == 0 ? Seconds : -1.f;
		}
	};
}
