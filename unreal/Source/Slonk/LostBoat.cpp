// Slonk - one of the ship's own boats, come back: the hour it came from, and what its recorder says of it.

#include "LostBoat.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "FloatingOriginComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Missions.h"
#include "ShipSystemsComponent.h"
#include "SlonkGameMode.h"
#include "SlonkMaterials.h"
#include "StarshipPawn.h"
#include "UObject/ConstructorHelpers.h"
#include "WarpDriveComponent.h"

namespace
{
	int32 BoatPlansApart(int32 A, int32 B) { return FMath::CountBits((uint64)(uint32)(A ^ B)); }
	bool BoatIsAway(int32 Orders) { return ((Orders >> (int32)EBoatOrder::Boat) & 1) != 0; }
}

static TAutoConsoleVariable<int32> CVarBoatHour(TEXT("slonk.Boat.Hour"), -1, TEXT("Dev: the hour the next of the ship's own boats comes back from (0 and up; the ways through it go in the log); -1: any"));

int32 SlonkBoat::DevHour()
{
	const int32 Secret = CVarBoatHour.GetValueOnGameThread();
	if (Secret < 0) { return -1; }
	const FBoatHour H = Hour(Secret);
	for (int32 P = 0; P < Plans; ++P)
	{
		if (FirstLoss(H, P) >= 0) { continue; }
		FString T; for (int32 k = 0; k < OrderCount; ++k) { T += (k == 0 ? TEXT("") : TEXT(", ")) + FString(StandsText((EBoatOrder)k, Set(P, (EBoatOrder)k))); }
		UE_LOG(LogTemp, Log, TEXT("Lost boat: hour %d is come through by orders %d (%s)"), Secret, P, *T);
	}
	return Secret;
}

FBoatHour SlonkBoat::Hour(int32 Secret)
{
	// Drawn backwards: the two ways through first, then losses that are in neither, one after another, till every other
	// way is lost by one of them. A loss that would take nothing new is left out; so is one that would close the last way.
	FRandomStream R(Secret * 7919 + 17);
	const bool bNeitherKeeps = R.FRand() < 0.25f;
	TArray<FBoatLoss> All;
	for (uint8 A = 0; A < OrderCount; ++A) { for (uint8 B = A + 1; B < OrderCount; ++B) { for (int32 k = 0; k < 4; ++k) { FBoatLoss L; L.A = A; L.B = B; L.bA = (k & 1) != 0; L.bB = (k & 2) != 0; All.Add(L); } } }
	FBoatHour H;
	for (int32 Try = 0; Try < 4096; ++Try)
	{
		// (Neither is what she would do anyway, nor one word from it: something has to be found out.)
		const int32 First = R.RandRange(0, Plans - 1), Second = R.RandRange(0, Plans - 1);
		if (BoatPlansApart(First, 0) < 2 || BoatPlansApart(Second, 0) < 2 || BoatPlansApart(First, Second) < 2 || !BoatIsAway(Second) || BoatIsAway(First) != bNeitherKeeps) { continue; }
		TArray<FBoatLoss> Deck; for (const FBoatLoss& L : All) { if (!L.Hits(First) && !L.Hits(Second)) { Deck.Add(L); } }
		for (int32 i = Deck.Num() - 1; i > 0; --i) { Deck.Swap(i, R.RandRange(0, i)); }
		H.Losses.Reset();
		TArray<bool> Lost; Lost.Init(false, Plans); int32 Left = Plans;
		for (const FBoatLoss& L : Deck)
		{
			int32 New = 0; for (int32 P = 0; P < Plans; ++P) { New += !Lost[P] && L.Hits(P) ? 1 : 0; }
			if (New == 0) { continue; }
			for (int32 P = 0; P < Plans; ++P) { Lost[P] = Lost[P] || L.Hits(P); }
			Left -= New; H.Losses.Add(L);
		}
		if (Left != 2 || H.Losses.Num() < 6 || H.Losses.Num() > 9) { continue; }
		break;
	}
	// The order they come in is not the order they were drawn in (which took the widest first).
	for (int32 i = H.Losses.Num() - 1; i > 0; --i) { H.Losses.Swap(i, R.RandRange(0, i)); }
	TArray<int32> Clock; for (int32 k = 1; k <= OpenMinutes; ++k) { Clock.Add(k); }
	while (Clock.Num() > H.Losses.Num()) { Clock.RemoveAt(R.RandRange(0, Clock.Num() - 1)); }
	H.Minutes = Clock;
	return H;
}

int32 SlonkBoat::FirstLoss(const FBoatHour& H, int32 Orders)
{
	for (int32 i = 0; i < H.Losses.Num(); ++i) { if (H.Losses[i].Hits(Orders)) { return i; } }
	return -1;
}

bool SlonkBoat::KnownLost(const FBoatHour& H, int32 Orders, int32 Known)
{
	for (int32 i = 0; i < H.Losses.Num(); ++i) { if (((Known >> i) & 1) != 0 && H.Losses[i].Hits(Orders)) { return true; } }
	return false;
}

int32 SlonkBoat::Find(const FBoatHour& H, EBoatOrder O, int32 Known, bool& bOutLast)
{
	int32 New = 0, Found = 0; bOutLast = true;
	for (int32 i = 0; i < H.Losses.Num(); ++i)
	{
		if (((Known >> i) & 1) != 0 || !H.Losses[i].Of(O)) { continue; }
		if (Found < FindsPerAsk) { New |= 1 << i; ++Found; } else { bOutLast = false; }
	}
	return New;
}

void SlonkBoat::Keep(const FBoatState& S, TArray<int32>& G) { G = { S.Orders, S.Known, S.Pages, S.Clean, S.Officer, S.Years, S.Aboard }; }

FBoatState SlonkBoat::Taken(const TArray<int32>& G)
{
	FBoatState S;
	auto At = [&G](int32 i, int32 Else) { return G.IsValidIndex(i) ? G[i] : Else; };
	S.Orders = At(0, 0) & (Plans - 1); S.Known = At(1, 0); S.Pages = At(2, 0); S.Clean = At(3, 0); S.Officer = At(4, -1); S.Years = At(5, 0); S.Aboard = At(6, 0);
	return S;
}

FString SlonkBoat::LossLine(const FBoatHour& H, int32 i)
{
	if (!H.Losses.IsValidIndex(i) || !H.Minutes.IsValidIndex(i)) { return FString(); }
	const FBoatLoss& L = H.Losses[i];
	return FString::Printf(TEXT("Minute %d, %s and %s. %s"), H.Minutes[i], StandsText((EBoatOrder)L.A, L.bA), StandsText((EBoatOrder)L.B, L.bB), LossText(L));
}

const TCHAR* SlonkBoat::StandsText(EBoatOrder O, bool bOther)
{
	static const TCHAR* T[][2] = {
		{ TEXT("the ship standing off"), TEXT("the ship close in") },
		{ TEXT("the core lit"), TEXT("the core cold") },
		{ TEXT("the shields up"), TEXT("the shields down") },
		{ TEXT("her bow to it"), TEXT("her stern to it") },
		{ TEXT("the boat in the bay"), TEXT("the boat away") } };
	return T[FMath::Clamp((int32)O, 0, OrderCount - 1)][bOther ? 1 : 0];
}

const TCHAR* SlonkBoat::LossText(const FBoatLoss& L)
{
	// By the pair, then the first of them one way or the other, then the second.
	struct FSaid { EBoatOrder A, B; const TCHAR* T[2][2]; };
	static const FSaid Said[] = {
		{ EBoatOrder::Station, EBoatOrder::Core, {
			{ TEXT("It had forty kilometres to come, and it came for the light. The core ran up to meet it and would not be shut."),
			  TEXT("In forty kilometres the wave had steepened, and she had no way on her to ride it. It rolled her, and she broke at the neck.") },
			{ TEXT("That near, the core and the seam found that they were the same fire."),
			  TEXT("She had nothing to hold her station with. She fell into it, quite slowly.") } } },
		{ EBoatOrder::Station, EBoatOrder::Shields, {
			{ TEXT("By the time it had come so far it was one long note, and the shields took it up. They shook themselves to pieces, and then the decks they stand on."),
			  TEXT("It came through the bare hull from one end to the other. Nobody forward of the neck had time to sit down.") },
			{ TEXT("The seam went to close, and the shields were in the way of it. It closed."),
			  TEXT("The light of it, that close, on a bare hull. They were on their feet for an hour yet, all of them, and it made no difference.") } } },
		{ EBoatOrder::Station, EBoatOrder::Bow, {
			{ TEXT("The dish gathered it. All that it had thrown for forty kilometres round came to a point, and the point was in Engineering."),
			  TEXT("It overtook her. The nacelles went, one and then the other, like doors in a draught.") },
			{ TEXT("The lip of it curls inward. It had the saucer off her as neatly as a lid."),
			  TEXT("The impulse deck was looking straight down into it. What came up the vents was not flame. They wrote it down as flame.") } } },
		{ EBoatOrder::Station, EBoatOrder::Boat, {
			{ TEXT("Somebody has to be near it to see which way it turns. Nobody was, and it turned toward her."),
			  TEXT("The boat had forty kilometres to run. The wave met it half way, and brought it back to her a good deal faster than it went.") },
			{ TEXT("That near, the old boat and the new one were one boat. The bay was where they met."),
			  TEXT("The boat lit its drive in the mouth of it, and the seam took that for the hour, and opened all the way, with the ship on the sill.") } } },
		{ EBoatOrder::Core, EBoatOrder::Shields, {
			{ TEXT("The shields held. They held it in, with the core."),
			  TEXT("There was nothing between it and a lit core but plate.") },
			{ TEXT("The shields were on the batteries, and there was not enough in the batteries, by about a minute."),
			  TEXT("Dark and bare as she was, she was not there at all, so far as it could tell. It came through her as if that were so.") } } },
		{ EBoatOrder::Core, EBoatOrder::Bow, {
			{ TEXT("The dish was lit, because the core was, and it took that for an answer. It came to see who had spoken."),
			  TEXT("The fire in the nacelles leaned toward it like grass in a wind, and then went where it was leaning.") },
			{ TEXT("With the core cold the dish was dark, and what it sweeps out of her way it did not sweep. Gravel, mostly. There was a great deal of gravel."),
			  TEXT("She was held stern to it on the thrusters alone, and they could not keep her there. It had her broadside in the end.") } } },
		{ EBoatOrder::Core, EBoatOrder::Boat, {
			{ TEXT("The boats are tuned to the core, as they all are, and the old one is tuned to the seam as well. It came down that line like a pull on a bell rope."),
			  TEXT("The boat went out through the core's own field, as they always do, and for once was not let go of. It came back through the starboard nacelle.") },
			{ TEXT("With the core cold the brightest thing aboard was the cell in the boat. It came for that, through the bay doors."),
			  TEXT("There was no beam to see the boat clear, with the core cold. It drifted back under her, and lit its drive there.") } } },
		{ EBoatOrder::Shields, EBoatOrder::Bow, {
			{ TEXT("The shields are thickest forward, and they stopped it dead, and it went round. It met itself again at the stern."),
			  TEXT("The shields are thin aft. It found that out.") },
			{ TEXT("The bridge is forward. There is nobody to say what came after that."),
			  TEXT("It came in at the bay doors, and there is nothing behind those that would stop anything.") } } },
		{ EBoatOrder::Shields, EBoatOrder::Boat, {
			{ TEXT("The shields came up round two boats, and they are the same boat. Something had to give, and it was the bay."),
			  TEXT("The boat was let out by a gap in the shields, and something else was let in by it.") },
			{ TEXT("It went through the bare hull without much interest until it came to the boat."),
			  TEXT("The boat's wash came back on a bare hull, with the wave behind it.") } } },
		{ EBoatOrder::Bow, EBoatOrder::Boat, {
			{ TEXT("It took her by the head and stopped her, and the boat did not stop. It went through the hangar wall and all that was forward of it."),
			  TEXT("The boat had the whole length of her to come round before it could get to it. It was late.") },
			{ TEXT("The bay doors were toward it. It had seen that boat before, and knew the way in."),
			  TEXT("The boat went out by the bay doors, straight into it, and the doors have to be open for that.") } } } };
	for (const FSaid& S : Said) { if (L.A == (uint8)S.A && L.B == (uint8)S.B) { return S.T[L.bA ? 1 : 0][L.bB ? 1 : 0]; } }
	return TEXT("");
}

// ---- what is seen of it ------------------------------------------------------------------------------------------------

namespace
{
	/** The hour, as it is seen, in seconds: it opens, the wave leaves it and is at the ship so long after, it shuts, it is gone. */
	constexpr float BoatOpens = 1.4f, BoatWaveTakes = 1.6f, BoatShuts = 7.f, BoatGone = 12.f, BoatOver = 15.f;
	/** How long the boat takes to run to it; and to fade, one that is left. */
	constexpr float BoatRuns = 1.9f, BoatLeft = 8.f;
	UStaticMeshComponent* BoatPart(AActor* A, const TCHAR* Name)
	{
		UStaticMeshComponent* C = A->CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetCastShadow(false);
		C->bAffectDistanceFieldLighting = false;
		C->SetUsingAbsoluteLocation(true); C->SetUsingAbsoluteRotation(true); C->SetUsingAbsoluteScale(true);
		return C;
	}
}

ALostBoat::ALostBoat()
{
	// (After the ship has moved this frame: placed from her, as a leviathan is.)
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_DuringPhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Seam = BoatPart(this, TEXT("Seam")); Wave = BoatPart(this, TEXT("Wave")); Boat = BoatPart(this, TEXT("Boat")); Lamp = BoatPart(this, TEXT("Lamp"));
	for (UStaticMeshComponent* C : { Seam.Get(), Wave.Get(), Boat.Get(), Lamp.Get() }) { C->SetupAttachment(RootComponent); }
	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneFinder(TEXT("/Engine/BasicShapes/Plane.Plane"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	// (The wave is seen from beside its edge: the fine sphere the worlds are made on, a centimetre in radius.)
	static ConstructorHelpers::FObjectFinder<UStaticMesh> FineFinder(TEXT("/Engine/ArtTools/RenderToTexture/Meshes/S_1_Unit_Sphere_HI.S_1_Unit_Sphere_HI"));
	if (PlaneFinder.Succeeded()) { Seam->SetStaticMesh(PlaneFinder.Object); }
	if (FineFinder.Succeeded()) { Wave->SetStaticMesh(FineFinder.Object); }
	if (SphereFinder.Succeeded()) { Lamp->SetStaticMesh(SphereFinder.Object); }
	Boat->SetCastShadow(true);
	Wave->SetVisibility(false); Boat->SetVisibility(false); Lamp->SetVisibility(false);
}

ALostBoat* ALostBoat::Spawn(UWorld* W, AStarshipPawn* InShip, int32 InMissionId, int32 Secret, int32 Orders)
{
	if (!W || !InShip) { return nullptr; }
	const FVector Ahead = InShip->GetActorForwardVector(), Side = InShip->GetActorRightVector(), Up = InShip->GetActorUpVector();
	const FVector Way = SlonkBoat::Set(Orders, EBoatOrder::Bow) ? -Ahead : (Ahead + 0.38 * Side + 0.05 * Up).GetSafeNormal();
	const FTransform At(InShip->GetActorLocation() + Way * FarCm);
	ALostBoat* A = W->SpawnActorDeferred<ALostBoat>(ALostBoat::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!A) { return nullptr; }
	A->MissionId = InMissionId; A->Ship = InShip; A->Bearing = Way; A->Seed = Secret;
	// (It stands a little off the ship's own upright, so that it is not taken for part of her.)
	A->Upright = (Up + 0.22 * FVector::CrossProduct(Up, Way)).GetSafeNormal();
	A->FinishSpawning(At);
	A->SetOrders(Orders);
	if (UFloatingOriginComponent* Origin = ASlonkGameMode::FindFloatingOrigin(W)) { A->AddTickPrerequisiteComponent(Origin); }
	UE_LOG(LogTemp, Log, TEXT("Lost boat: the seam stands off at %.0f km, for mission %d"), FarCm / 1.0e5, InMissionId);
	return A;
}

ALostBoat* ALostBoat::FindByMission(UWorld* World, int32 InMissionId)
{
	if (!World) { return nullptr; }
	for (TActorIterator<ALostBoat> It(World); It; ++It) { if (It->MissionId == InMissionId) { return *It; } }
	return nullptr;
}

void ALostBoat::BeginPlay()
{
	Super::BeginPlay();
	auto Made = [this](const TCHAR* Path, const TCHAR* Name) -> UMaterialInstanceDynamic*
	{
		UMaterialInterface* M = SlonkMaterials::LoadOrFallback(TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(Path)), Name);
		return M ? UMaterialInstanceDynamic::Create(M, this) : nullptr;
	};
	SeamMat = Made(SlonkMaterials::SeamPath, TEXT("Seam")); WaveMat = Made(SlonkMaterials::SeamWavePath, TEXT("SeamWave")); LampMat = Made(SlonkMaterials::GlowPath, TEXT("BoatLamp"));
	for (UMaterialInstanceDynamic* M : { SeamMat.Get(), WaveMat.Get() }) { if (M) { M->SetScalarParameterValue(TEXT("Seed"), (float)(Seed % 977)); } }
	if (SeamMat) { Seam->SetMaterial(0, SeamMat); }
	if (WaveMat) { Wave->SetMaterial(0, WaveMat); }
	if (LampMat) { LampMat->SetVectorParameterValue(TEXT("GlowColor"), FLinearColor(1.f, 0.55f, 0.2f)); Lamp->SetMaterial(0, LampMat); }
	// The ship's own boat, burned: the one in the bay, with everything on it that was paint or glass gone black.
	if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Slonk/Rooms/SM_RoomBayShuttle.SM_RoomBayShuttle")))
	{
		Boat->SetStaticMesh(Mesh);
		if (UMaterialInstanceDynamic* Burned = Made(SlonkMaterials::HullPath, TEXT("Hull")))
		{
			Burned->SetVectorParameterValue(TEXT("HullColor"), FLinearColor(0.055f, 0.048f, 0.042f));
			for (int32 i = 0; i < Boat->GetNumMaterials(); ++i) { Boat->SetMaterial(i, Burned); }
		}
	}
}

void ALostBoat::SetOrders(int32 Orders)
{
	bNear = SlonkBoat::Set(Orders, EBoatOrder::Station);
	bBoatOut = SlonkBoat::Set(Orders, EBoatOrder::Boat);
}

void ALostBoat::Hour(bool bInBoatGoes, float InBlow)
{
	if (IsOver()) { return; }
	HourAge = 0.f; bBoatGoes = bInBoatGoes; Blow = InBlow;
}

void ALostBoat::LeaveIt() { if (!IsOver()) { LeftAge = 0.f; } }

void ALostBoat::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Age += DeltaTime;
	AStarshipPawn* S = Ship.Get();
	const UMissionSubsystem* Ms = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMissionSubsystem>() : nullptr;
	const FMission* M = Ms ? Ms->Find(MissionId) : nullptr;
	if (!IsOver() && (!S || !M || M->State != EMissionState::Active)) { LeaveIt(); }
	if (HourAge >= 0.f) { HourAge += DeltaTime; }
	if (LeftAge >= 0.f) { LeftAge += DeltaTime; }
	if (HourAge > BoatOver || LeftAge > BoatLeft) { Destroy(); return; }
	// It keeps its distance whichever way she goes, until she leaves it (at warp, or down in air): then it stays.
	Range = FMath::FInterpTo((float)Range, (float)(bNear ? NearCm : FarCm), DeltaTime, 0.7f);
	const bool bGone = !S || LeftAge >= 0.f || (S->WarpDrive && S->WarpDrive->IsWarpEngaged());
	if (!bGone) { SetActorLocation(S->GetActorLocation() + Bearing * Range, false, nullptr, ETeleportType::TeleportPhysics); }
	// (Left at rest it draws off, so that it is she who is clear of it. Out of sight astern it is done with: at warp she would
	// have it past where anything can be drawn within a breath or two.)
	else if (LeftAge >= 0.f && S && !(S->WarpDrive && S->WarpDrive->IsWarpEngaged())) { AddActorWorldOffset(Bearing * (6.0e5 * LeftAge * DeltaTime), false, nullptr, ETeleportType::TeleportPhysics); }
	const FVector At = GetActorLocation();
	if (S && FVector::DistSquared(At, S->GetActorLocation()) > FMath::Square(LostSightCm))
	{
		// (A ship that has met it and runs has been hit by it all the same.)
		if (Blow > 0.f && !bStruck && S->Systems) { S->Systems->OnHit(Blow, Blow); }
		Destroy(); return;
	}
	// The eye: she has moved this frame and the camera has not yet, so it is taken from where it stood by her when both were
	// last drawn. (A camera a long way from her, or one the origin has just been moved under, tells nothing: the last is kept.)
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (S && bShipSeen && PC && PC->PlayerCameraManager) { const FVector Off = PC->PlayerCameraManager->GetCameraLocation() - ShipWas; if (Off.SizeSquared() < FMath::Square(3.0e7)) { EyeOff = Off; } }
	if (S) { ShipWas = S->GetActorLocation(); bShipSeen = true; }
	const FVector Eye = S ? S->GetActorLocation() + EyeOff : At + FVector::ForwardVector;
	Seam->SetWorldLocationAndRotation(At, FRotationMatrix::MakeFromZY((Eye - At).GetSafeNormal(), Upright).ToQuat());
	Seam->SetWorldScale3D(FVector(WideCm / 100.0, TallCm / 100.0, 1.0));
	const float T = HourAge;
	const float Opens = T < 0.f ? 0.f : FMath::SmoothStep(0.f, BoatOpens, T) * (1.f - FMath::SmoothStep(BoatShuts, BoatGone, T));
	const float Fades = LeftAge >= 0.f ? LeftAge / BoatLeft : T < 0.f ? 0.f : FMath::SmoothStep(BoatGone - 1.5f, BoatGone, T);
	if (SeamMat)
	{
		SeamMat->SetScalarParameterValue(TEXT("Open"), FMath::Lerp(0.05f + 0.012f * FMath::Sin(Age * 0.9f), 1.f, Opens));
		SeamMat->SetScalarParameterValue(TEXT("Flash"), T < 0.f ? 0.f : FMath::Exp(-FMath::Square((T - BoatOpens) / 0.45f)));
		SeamMat->SetScalarParameterValue(TEXT("Gone"), Fades);
	}
	// The wave: out from it at a pace that has it at the ship in a breath or two, and four times as far before it is nothing.
	const float Out = T < 0.f ? 0.f : (T - BoatOpens) / BoatWaveTakes;
	Wave->SetVisibility(Out > 0.f && Out < 4.f);
	if (Out > 0.f && Out < 4.f)
	{
		Wave->SetWorldLocation(At);
		Wave->SetWorldScale3D(FVector(FMath::Max(Range * Out, 1.0)));
		if (WaveMat) { WaveMat->SetScalarParameterValue(TEXT("Wave"), FMath::Square(1.f - Out / 4.f)); }
	}
	if (Out >= 1.f && !bStruck)
	{
		bStruck = true;
		if (Blow > 0.f && S && S->Systems) { S->Systems->OnHit(Blow, Blow); }
	}
	// The boat: out on her beam while it is ordered so; and at the hour in, ahead of everything, if it is to go.
	const bool bRunning = T >= 0.f && bBoatGoes && T < BoatRuns;
	const bool bSeen = S && LeftAge < 0.f && (bRunning || (T < 0.f && bBoatOut));
	Boat->SetVisibility(bSeen); Lamp->SetVisibility(bSeen && (bRunning || FMath::Frac(Age * 0.7f) < 0.4f));
	if (bSeen)
	{
		const FVector Lies = S->GetActorLocation() + S->GetActorForwardVector() * 6.0e3 + S->GetActorRightVector() * 1.5e4 - S->GetActorUpVector() * 1.2e3;
		const double Run = bRunning ? FMath::Pow(T / BoatRuns, 3.f) : 0.0;
		const FVector Here = FMath::Lerp(Lies, At, Run);
		const FQuat Facing = (bRunning ? FRotationMatrix::MakeFromXZ((At - Lies).GetSafeNormal(), S->GetActorUpVector()) : FRotationMatrix::MakeFromXZ(S->GetActorForwardVector(), S->GetActorUpVector())).ToQuat();
		Boat->SetWorldLocationAndRotation(Here + Facing.RotateVector(FVector(-150.0, 0.0, -150.0))   /* the model's own middle, as the shuttle has it */, Facing);
		Boat->SetWorldScale3D(FVector::OneVector);
		Lamp->SetWorldLocation(Here - Facing.GetForwardVector() * 420.0 + Facing.GetUpVector() * 160.0);
		Lamp->SetWorldScale3D(FVector((bRunning ? 6.0 : 4.0) * FMath::Max(FVector::Dist(Here, Eye) / 6.0e4, 1.0)));
		if (LampMat) { LampMat->SetScalarParameterValue(TEXT("Intensity"), bRunning ? 160.f : 60.f); }
	}
}
