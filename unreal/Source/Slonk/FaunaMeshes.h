// Slonk - the meshes a world's animals are drawn with: built in code once a process and cached by body plan
// (FFaunaBodyPlan::Hash), as the plants' are (PlantMeshes.h). Each is the unit mesh's metre across (a flier's
// wingspan, a walker's length), nose along +x, back up +z, so an instance's scale is its span in metres; three LODs, the
// last a couple of triangles for a speck. The vertex colours follow FaunaTypes.h's contract (SlonkFauna::Vc): a wing's
// green rises from 0 on its hinge, which stands Vc::WingRootCm out from the body's axis, to 1 at its tip, and the material
// beats the wing about that hinge by it; a walker's legs, neck and tail flex from their roots, its legs' blue their place
// in the gait (SlonkFauna::Walker); a fish bends from its middle to its tail's tip as its tail flicks; a sky-jelly is its
// span across and its middle the origin, its bell pulsing from its crown down and its tentacles waving from their roots
// (SlonkFauna::Floater).

#pragma once

#include "CoreMinimal.h"
#include "FaunaTypes.h"

class UStaticMesh;
namespace UE::Geometry { class FDynamicMesh3; }

namespace SlonkFaunaMeshes
{
	// Shared distance tiers. Herd animals prepend one close tier at runtime.
	constexpr int32 NumLods = 3;
	constexpr int32 GrazerBreeds = 4;
	constexpr uint8 NumGrazerBuilds = GrazerBreeds + 4;
	constexpr uint8 StalkerBuild = NumGrazerBuilds;
	constexpr uint8 LongEarBuild = StalkerBuild + 1;
	constexpr uint8 NumEarthBuilds = LongEarBuild + 1;
	/** Build a rendered herd tier, including the close view at zero. Breed selects the Earth herd silhouette.
	 *  Alien silhouettes follow the species genome. BuildLod alone builds the original shared distance shapes. */
	SLONK_API bool BuildHerdLod(const FFaunaBodyPlan& Plan, uint8 Breed, int32 Lod, UE::Geometry::FDynamicMesh3& Out);
	SLONK_API bool BuildCloseGrazer(const FFaunaBodyPlan& Plan, uint8 Breed, UE::Geometry::FDynamicMesh3& Out);
	/** Optional four-legged grazer variant. The ornament bit is part of the mesh key. */
	constexpr uint8 GrazerStudy = 4;
	/** The mesh for a kind's body plan, its LOD screen sizes the kind's (SlonkFauna::FFaunaKindDesc::LodScreenSize):
	 *  nullptr for a plan nothing is built for yet (only the winged fliers', the walkers', the finned fish's and the radial,
	 *  tentacled jellies' so far: a bird of 60, 12 and 2 triangles, a four-winged flier of 92 to 96, 40 and 6, a
	 *  membrane-winged one of 82 to 101, 42 to 50 and 6 (SlonkFauna::Wings); a herd animal with four tiers
	 *  (close, middle, distant, then a shared 2 to 5 triangle speck, see BuildHerdLod); a fish of 55, 19
	 *  and 2, an eel of 82 or 84, 38 and 3, a spinefin of 63 or 66, 21 and 5 (SlonkFauna::FishForm); a jelly of 308 to 312,
	 *  56 to 68 and 16: JellyTriangles). Cached by plan and, for Earth grazers, herd build. Transient and
	 *  rooted, so it survives PIE sessions; never reference it from anything saved. A strange world's are let go once no
	 *  world holds its plan (HoldPlans); the Earth's are kept for good. */
	SLONK_API UStaticMesh* GetMesh(const FFaunaBodyPlan& Plan, EFaunaKind Kind, uint64 GroupId = 0,
	                               SlonkFauna::Walker::ERole Role = SlonkFauna::Walker::ERole::Grazer);
	/**
	 * The plans a holder (a world's fauna: UPlanetFaunaComponent, its profile's species) draws now, in place of those it
	 * held before. Every cached mesh of a plan no holder holds, but an Earth plan's, is let go: out of the cache and the
	 * root set, under a name of its own (so a world that comes back makes its plan's mesh again under the plan's), and freed
	 * by the garbage collector once nothing draws it. So the meshes kept are the Earth's and the live worlds' species', not
	 * every strange world's ever visited. With bLetGoNow false (from a holder's own destruction, in the garbage collector)
	 * it only forgets the holder's plans, and the meshes are let go at the next call.
	 */
	SLONK_API void HoldPlans(const void* Holder, TConstArrayView<TPair<FFaunaBodyPlan, EFaunaKind>> Plans, bool bLetGoNow = true);
	/** How many meshes of plans are cached now, and whether a plan's is. */
	SLONK_API int32 NumCachedMeshes();
	SLONK_API bool HasHerdMesh(const FFaunaBodyPlan& Plan, uint64 GroupId, SlonkFauna::Walker::ERole Role);
	SLONK_API bool IsMeshCached(const FFaunaBodyPlan& Plan, EFaunaKind Kind);
	/** A plan's LOD as built, for the tests: false if nothing is built for the plan. */
	SLONK_API bool BuildLod(const FFaunaBodyPlan& Plan, int32 Lod, UE::Geometry::FDynamicMesh3& Out);
	/** The row of a plan's glow organs along its flanks in its mesh's UV (SlonkFauna::GlowOrgan): along its flier's
	 *  abdomen or body, its fish's lateral line, its walker's barrel or abdomen, where its speck's side stands too; no
	 *  spots for a plan without them. */
	SLONK_API SlonkFauna::GlowOrgan::FRow GlowRowOf(const FFaunaBodyPlan& Plan);
	/** How many triangles a jelly of the plan has at a LOD: its bell's (24 sides of a fan and three bands at LOD 0, 12 of a
	 *  fan and one at LOD 1) and its tentacles' (72 quads among them at LOD 0, 12 at LOD 1, at least one each); or at LOD 2
	 *  16 (two crossed planes of a pentagon's 3, its ring canal's strip's 2 and a quad's 2, and a level diamond's 2). */
	inline int32 JellyTriangles(const FFaunaBodyPlan& Plan, int32 Lod)
	{
		if (Lod >= 2) { return 16; }
		const int32 T = SlonkFauna::Floater::TentacleCount(Plan);
		const int32 Quads = FMath::Max(FMath::RoundToInt32((Lod == 0 ? 72.0 : 12.0) / T), 1);
		return (Lod == 0 ? 24 + 3 * 48 : 12 + 24) + 2 * T * Quads;
	}

	/**
	 * The LOD screen sizes of a mote cloud (the engine's: the diameter over the screen's of the sphere round the box an
	 * instance's LOD is picked by). On the terrain's GPU instances (UPlanetInstancesComponent) that box is the mesh's
	 * bounds (its motes' reach included) padded by 15% and 20 cm of the unit mesh (1.35 m at a 6.75 m cloud's scale), and
	 * the sphere round it is 22 m across for a cloud 6.75 m across, which through a 90-degree view at 16:9 keeps its 24
	 * cards out to about 123 m, 8 from there and 2 from about 615 m (a 6 m cloud's about 110 m and 545 m, a 9 m one's
	 * 165 m and 820 m). The engine's own instances (slonk.Scatter.GPUInstances 0) pick it by the bounds alone, about two
	 * thirds the size, and so come down to 8 cards from about 85 m and to 2 from about 425 m. Slonk.Fauna.MoteCloud holds
	 * both paths to these figures.
	 */
	inline constexpr float MoteLodScreenSize[NumLods] = { 1.f, 0.16f, 0.032f };
	/**
	 * A cloud of motes (SlonkFauna::Mote): the unit mesh's metre across, its ground at z 0 and up +z. LOD 0 is 24 cards,
	 * 18 spread over a disc half a span round and from 0.04 to 0.3 of a span up (0.3 to 2.5 m at a cloud's span), and 6 in
	 * a gnats' swarm about 0.2 of a span up; LOD 1 is 8 cards each standing for three motes, two of them the swarm's; LOD 2
	 * two cards for nine motes each, the swarm left out. Each card is a quad in the xz plane, its corners in its UV, its
	 * front toward -y (U to the right and V up, as the material lays it out turned to the camera, so the camera sees its
	 * front) and its normal up, so the sun lights a speck from above whichever way the material turns it. Its bounds are
	 * grown by Mote::ReachCm each way, so every instance's box holds its motes as they move.
	 */
	SLONK_API void BuildMoteCloudLod(int32 Lod, UE::Geometry::FDynamicMesh3& Out);
	/** The mote cloud's mesh, built once a process (transient and rooted, as GetMesh's). */
	SLONK_API UStaticMesh* GetMoteCloudMesh();
}
