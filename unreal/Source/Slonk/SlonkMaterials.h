// Slonk - central list of the project's effect materials and a safe loader with engine fallbacks.
// The materials themselves are authored in the editor (see Content/Slonk/Materials); the game never
// hard-fails if one is missing, it just looks worse and logs a warning.

#pragma once

#include "CoreMinimal.h"

class AActor;
class UMaterialInterface;

namespace SlonkMaterials
{
	inline const TCHAR* WarpStreakPath = TEXT("/Game/Slonk/Materials/M_WarpStreak.M_WarpStreak");
	inline const TCHAR* PhaserBeamPath = TEXT("/Game/Slonk/Materials/M_PhaserBeam.M_PhaserBeam");
	inline const TCHAR* TorpedoPath = TEXT("/Game/Slonk/Materials/M_Torpedo.M_Torpedo");
	inline const TCHAR* ExplosionPath = TEXT("/Game/Slonk/Materials/M_Explosion.M_Explosion");
	inline const TCHAR* AsteroidPath = TEXT("/Game/Slonk/Materials/M_Asteroid.M_Asteroid");
	inline const TCHAR* HullPath = TEXT("/Game/Slonk/Materials/M_Hull.M_Hull");
	inline const TCHAR* GlowPath = TEXT("/Game/Slonk/Materials/M_Glow.M_Glow");
	inline const TCHAR* GlassWorldPath = TEXT("/Game/Slonk/Materials/M_GlassWorld.M_GlassWorld");
	inline const TCHAR* AssizeStonePath = TEXT("/Game/Slonk/Materials/M_AssizeStone.M_AssizeStone");
	inline const TCHAR* SeamPath = TEXT("/Game/Slonk/Materials/M_Seam.M_Seam");
	inline const TCHAR* SeamWavePath = TEXT("/Game/Slonk/Materials/M_SeamWave.M_SeamWave");
	inline const TCHAR* ShockwavePath = TEXT("/Game/Slonk/Materials/M_Shockwave.M_Shockwave");
	inline const TCHAR* ShieldPath = TEXT("/Game/Slonk/Materials/M_Shield.M_Shield");
	inline const TCHAR* TractorBeamPath = TEXT("/Game/Slonk/Materials/M_TractorBeam.M_TractorBeam");
	inline const TCHAR* BorgBeamPath = TEXT("/Game/Slonk/Materials/M_BorgBeam.M_BorgBeam");
	inline const TCHAR* RunningLightPath = TEXT("/Game/Slonk/Materials/M_RunningLight.M_RunningLight");
	inline const TCHAR* ThrusterPath = TEXT("/Game/Slonk/Materials/M_Thruster.M_Thruster");
	inline const TCHAR* ThrusterFlarePath = TEXT("/Game/Slonk/Materials/M_ThrusterFlare.M_ThrusterFlare");

	/**
	 * Primitives further than this (cm) from the world origin lose GPU matrix precision (the engine's
	 * double-float relative origin only holds ~2^21 cm of residual, which a float position past ~1.1 AU
	 * cannot provide) and trigger the "precision loss converting matrix" ensure. Bodies hide themselves
	 * beyond it; the sun is covered by UDistantStarsComponent.
	 */
	inline const double RenderHorizonCm = 1.2e13;

	/** Unlit engine material used when a project material is missing. */
	inline const TCHAR* FallbackUnlitPath = TEXT("/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial");
	/** Lit engine material used when a project material is missing. */
	inline const TCHAR* FallbackLitPath = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");

	/** Keeps what is painted on the ground (the hot springs' decals) off everything an actor is made of now. */
	SLONK_API void KeepDecalsOff(const AActor& Actor);

	/** A float texture of W x H texels, one float each or four, bilinear and clamped, made in code: a table for a material to
	 *  read (a wormhole's, the far sky's list). Data: its texels, row by row. */
	SLONK_API class UTexture2D* MakeFloatTexture(int32 W, int32 H, bool bFour, const void* Data, const TCHAR* Name);

	SLONK_API UMaterialInterface* LoadOrFallback(const TSoftObjectPtr<UMaterialInterface>& Material, const TCHAR* DebugName, bool bLitFallback = false);
}
