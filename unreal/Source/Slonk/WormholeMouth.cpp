// Slonk - a wormhole's mouths in the world (WormholeMouth.h).

#include "WormholeMouth.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UObjectIterator.h"
#include "Components/SceneCaptureComponentCube.h"
#include "Engine/TextureRenderTargetCube.h"
#include "GameFramework/Pawn.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "UDynamicMesh.h"
#include "Components/DynamicMeshComponent.h"
#include "PlanetBody.h"
#include "SlonkGameMode.h"
#include "SlonkMaterials.h"
#include "StarBody.h"
#include "StarSystem.h"
#include "StarshipMovementComponent.h"
#include "StarshipPawn.h"
#include "WarpDriveComponent.h"
#include "FloatingOriginComponent.h"
#include "Engine/DirectionalLight.h"
#include "HAL/PlatformTime.h"
#include "Misc/Crc.h"
#include "PlanetTerrainComponent.h"
#include "PersonPawn.h"

namespace
{
	constexpr double WhMouthLyCm = 9.4607e17;
	/** Within the ship's star sphere (5e11 cm), as AStarBody's surroundings are drawn (its ProxyCm). */
	constexpr double WhMouthProxyCm = 4.5e11;

	/** A float texture of W x H texels, one float each or four, bilinear and clamped: what M_Wormhole reads its tables
	 *  and its list of bright things from. */
	UTexture2D* WhMakeFloatTexture(int32 W, int32 H, bool bFour, const void* Data, const TCHAR* Name)
	{
		UTexture2D* Tex = UTexture2D::CreateTransient(W, H, bFour ? PF_A32B32G32R32F : PF_R32_FLOAT, MakeUniqueObjectName(GetTransientPackage(), UTexture2D::StaticClass(), Name));
		if (!Tex) { return nullptr; }
		Tex->SRGB = false;
		Tex->Filter = TF_Bilinear;
		Tex->AddressX = TA_Clamp;
		Tex->AddressY = TA_Clamp;
		Tex->NeverStream = true;
#if WITH_EDITORONLY_DATA
		Tex->MipGenSettings = TMGS_NoMipmaps;
#endif
		const int64 Bytes = (int64)W * H * (bFour ? 16 : 4);
		FTexture2DMipMap& Mip = Tex->GetPlatformData()->Mips[0];
		void* Dest = Mip.BulkData.Lock(LOCK_READ_WRITE);
		Dest = Mip.BulkData.Realloc(Bytes);
		FMemory::Memcpy(Dest, Data, Bytes);
		Mip.BulkData.Unlock();
		Tex->UpdateResource();
		return Tex;
	}
}

AWormholeMouth::AWormholeMouth()
{
	PrimaryActorTick.bCanEverTick = true;
	// After the camera has moved for the frame: the lens is placed for it.
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Root);
	Lens = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Lens"));
	Lens->SetupAttachment(Root);
	Lens->SetUsingAbsoluteLocation(true);
	Lens->SetUsingAbsoluteScale(true);
	Lens->SetMobility(EComponentMobility::Movable);
	Lens->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Lens->SetGenerateOverlapEvents(false);
	Lens->CastShadow = false;
	Lens->bCastDynamicShadow = false;
	Lens->bAffectDistanceFieldLighting = false;
	Lens->bAffectDynamicIndirectLighting = false;
	Lens->SetReceivesDecals(false);
	// Over everything translucent behind it, as the black hole's lens is: it redraws what is behind.
	Lens->SetTranslucentSortPriority(3);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/ArtTools/RenderToTexture/Meshes/S_1_Unit_Sphere_HI.S_1_Unit_Sphere_HI"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> FallbackSphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereFinder.Succeeded()) { Lens->SetStaticMesh(SphereFinder.Object); MeshUnitRadius = 1.f; }
	else if (FallbackSphereFinder.Succeeded()) { Lens->SetStaticMesh(FallbackSphereFinder.Object); MeshUnitRadius = 50.f; }
}

void AWormholeMouth::SpawnPair(UWorld* World, const FVector& AWorld, const FVector& BWorld, double RhoCm, const FWormholeMetric& Shape, AWormholeMouth*& OutA, AWormholeMouth*& OutB)
{
	OutA = OutB = nullptr;
	if (!World) { return; }
	FActorSpawnParameters Sp;
	Sp.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AWormholeMouth* A = World->SpawnActor<AWormholeMouth>(AWorld, FRotator::ZeroRotator, Sp);
	AWormholeMouth* B = World->SpawnActor<AWormholeMouth>(BWorld, FRotator::ZeroRotator, Sp);
	if (!A || !B) { return; }
	const FWormholeGlue Glue = FWormholeGlue::Straight((BWorld - AWorld).GetSafeNormal());
	const TSharedPtr<FWormholeTables> Tables = MakeShared<FWormholeTables>();
	Tables->Build(Shape);
	for (AWormholeMouth* M : { A, B })
	{
		M->Shape = Shape;
		M->RhoCm = RhoCm;
		M->Glue = Glue;
		M->Tables = Tables;
	}
	A->bIsA = true; A->Twin = B;
	B->bIsA = false; B->Twin = A;
	A->MakeTables();
	B->MakeTables();
	OutA = A;
	OutB = B;
	UE_LOG(LogTemp, Log, TEXT("%s"), *A->Describe());
}

int32 AWormholeMouth::RemoveAll(UWorld* World)
{
	int32 N = 0;
	if (!World) { return 0; }
	for (TActorIterator<AWormholeMouth> It(World); It; ++It) { It->Destroy(); ++N; }
	return N;
}

void AWormholeMouth::MakeTables()
{
	if (!Tables.IsValid() || !Tables->IsBuilt()) { return; }
	// G in the first row, H in the second; F by its rows of 1 / r_camera.
	TArray<float> GH;
	GH.Append(Tables->G);
	GH.Append(Tables->H);
	GHTex = WhMakeFloatTexture(FWormholeTables::N1, 2, false, GH.GetData(), TEXT("WormholeGH"));
	FTex = WhMakeFloatTexture(FWormholeTables::NS, FWormholeTables::NZ, false, Tables->F.GetData(), TEXT("WormholeF"));
	TArray<FLinearColor> Empty;
	Empty.SetNumZeroed(MaxBright * 4);
	BrightTex = WhMakeFloatTexture(MaxBright, 4, true, Empty.GetData(), TEXT("WormholeBright"));
	NearBrightTex = WhMakeFloatTexture(MaxBright, 4, true, Empty.GetData(), TEXT("WormholeNearBright"));
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Slonk/Materials/M_Wormhole.M_Wormhole"));
	if (!Mat)
	{
		UE_LOG(LogTemp, Warning, TEXT("Wormhole: M_Wormhole is not built (tools/planet_materials/wormhole_material.py): the lens is hidden"));
		Lens->SetVisibility(false);
		return;
	}
	LensMID = UMaterialInstanceDynamic::Create(Mat, this);
	Lens->SetMaterial(0, LensMID);
	// The view from inside (stage 3): a post-process, at no weight until the camera rides in (StartRide).
	if (UMaterialInterface* PPMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Slonk/Materials/M_PP_Wormhole.M_PP_Wormhole")))
	{
		// (Ready before it is first drawn, as the ship's warp view is: AStarshipPawn.)
		PPMat->EnsureIsComplete();
		PPMID = UMaterialInstanceDynamic::Create(PPMat, this);
		InsideView = NewObject<UPostProcessComponent>(this, TEXT("WormholeInsideView"));
		InsideView->SetupAttachment(GetRootComponent());
		InsideView->bUnbound = true;
		InsideView->BlendWeight = 1.f;
		InsideView->Priority = 11.f;
		InsideView->Settings.WeightedBlendables.Array.Add(FWeightedBlendable(0.f, PPMID));
		InsideView->RegisterComponent();
	}
	SetScalarAll(TEXT("HalfA"), (float)Shape.HalfLength());
	// (How H's bending falls off past its table: as the tables were built for this shape.)
	SetScalarAll(TEXT("HTailPow"), (float)Tables->HTailPower);
	SetScalarAll(TEXT("LensM"), Shape.Shape == EWormholeShape::Ellis ? -1.f : (float)Shape.M);
	SetTextureAll(TEXT("GHTable"), GHTex);
	SetTextureAll(TEXT("FTable"), FTex);
	SetTextureAll(TEXT("BrightTable"), BrightTex);
	SetTextureAll(TEXT("NearBrightTable"), NearBrightTex);
	LensMID->SetScalarParameterValue(TEXT("LensRadius"), LensRadiusRho);
	SetScalarAll(TEXT("FarSeed"), FarSeed());
	// The galaxy as the far mouth sees it (StarField.ush): its centre 26,000 light-years from the Sun toward Sagittarius,
	// seen from there in the galaxy's plane, its bulge brighter or fainter by the square of how far off it is.
	if (const AWormholeMouth* T = Twin.Get())
	{
		const FVector Pole(-0.86766, -0.19807, 0.45598), HomeCentre(-0.054878, -0.873438, -0.48387);
		FVector Sun = GetActorLocation();
		for (TActorIterator<AStarBody> It(GetWorld()); It; ++It) { if (It->StarName == TEXT("Sol")) { Sun = It->GetActorLocation(); break; } }
		const FVector ToCentre = Sun + HomeCentre * 26000.0 * WhMouthLyCm - T->GetActorLocation();
		const FVector InPlane = (ToCentre - Pole * FVector::DotProduct(ToCentre, Pole)).GetSafeNormal();
		const double Bulge = FMath::Clamp(FMath::Square(26000.0 * WhMouthLyCm / FMath::Max(ToCentre.Size(), 1.0)), 0.05, 20.0);
		SetVectorAll(TEXT("FarCentre"), FLinearColor((float)InPlane.X, (float)InPlane.Y, (float)InPlane.Z, 0.f));
		SetScalarAll(TEXT("FarBulge"), (float)Bulge);
	}
	// The far side's sky, about the twin: the rows of the map a direction here goes to there by.
	const FVector X = ToTwin(FVector::XAxisVector), Y = ToTwin(FVector::YAxisVector), Z = ToTwin(FVector::ZAxisVector);
	SetVectorAll(TEXT("FarRow0"), FLinearColor((float)X.X, (float)Y.X, (float)Z.X, 0.f));
	SetVectorAll(TEXT("FarRow1"), FLinearColor((float)X.Y, (float)Y.Y, (float)Z.Y, 0.f));
	SetVectorAll(TEXT("FarRow2"), FLinearColor((float)X.Z, (float)Y.Z, (float)Z.Z, 0.f));
	Lens->SetVisibility(true);
}

void AWormholeMouth::SetScalarAll(FName Name, float Value)
{
	if (LensMID) { LensMID->SetScalarParameterValue(Name, Value); }
	if (PPMID) { PPMID->SetScalarParameterValue(Name, Value); }
}

void AWormholeMouth::SetVectorAll(FName Name, const FLinearColor& Value)
{
	if (LensMID) { LensMID->SetVectorParameterValue(Name, Value); }
	if (PPMID) { PPMID->SetVectorParameterValue(Name, Value); }
}

void AWormholeMouth::SetTextureAll(FName Name, UTexture* Value)
{
	if (LensMID) { LensMID->SetTextureParameterValue(Name, Value); }
	if (PPMID) { PPMID->SetTextureParameterValue(Name, Value); }
}

void AWormholeMouth::StartRide(double FromL, double ToL, double Seconds)
{
	bRiding = true;
	RideFrom = FromL;
	RideTo = ToL;
	RideSeconds = FMath::Max(Seconds, 0.0);
	RideAge = 0.0;
	RideL = FromL;
	RideRadial = RelCam.IsNearlyZero() ? FVector::ZAxisVector : RelCam.GetSafeNormal();
}

void AWormholeMouth::StopRide()
{
	bRiding = false;
}

float AWormholeMouth::FarSeed() const
{
	const AWormholeMouth* T = Twin.Get();
	if (!T) { return 0.f; }
	const FVector Far = T->GetActorLocation();
	if (FVector::Dist(Far, GetActorLocation()) / WhMouthLyCm < FarSameSkyLy) { return 0.f; }
	// Its own field: seeded by the region (a thousand light-years a side) the far mouth lies in, in the universe's own
	// coordinates (the world's shift as the floating origin rebases, which would change the region and its field).
	const UFloatingOriginComponent* Origin = ASlonkGameMode::FindFloatingOrigin(GetWorld());
	const FVector U = Origin ? Origin->WorldToUniverse(Far) : Far;
	const FIntVector Cell((int32)FMath::FloorToDouble(U.X / (1000.0 * WhMouthLyCm)), (int32)FMath::FloorToDouble(U.Y / (1000.0 * WhMouthLyCm)), (int32)FMath::FloorToDouble(U.Z / (1000.0 * WhMouthLyCm)));
	return (float)(1 + (GetTypeHash(Cell) % 9973u));
}

UDistantStarsComponent* AWormholeMouth::PlayerSky() const
{
	const UWorld* W = GetWorld();
	const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	const APawn* P = PC ? PC->GetPawn() : nullptr;
	if (UDistantStarsComponent* S = P ? P->FindComponentByClass<UDistantStarsComponent>() : nullptr) { return S; }
	// (On foot: the ship's.)
	for (TObjectIterator<UDistantStarsComponent> It; It; ++It) { if (It->GetWorld() == W) { return *It; } }
	return nullptr;
}

int32 AWormholeMouth::PackBright(TArray<FDistantLook>& Looks, UTexture2D* Tex, const UDistantStarsComponent* Sky) const
{
	if (!Tex || !Sky) { return 0; }
	// The brightest first: by the light in the disc and in the glow, over the glow's area as the eye sums it.
	auto Score = [Sky](const FDistantLook& L)
	{
		const double Half = L.Width * 0.5 / Sky->SpriteDistance;
		return (double)L.DiscIntensity * L.DiscFill * FMath::Square(L.DiscFraction * Half) + (double)L.Intensity * FMath::Square(Half) * 0.1;
	};
	Looks.Sort([&Score](const FDistantLook& A, const FDistantLook& B) { return Score(A) > Score(B); });
	if (Looks.Num() > MaxBright) { Looks.SetNum(MaxBright); }
	// Three texels each: its bearing and the disc's angular radius; the disc's light and the glow's angular radius; the
	// glow's light and its falloff.
	TSharedRef<TArray<FLinearColor>, ESPMode::ThreadSafe> Px = MakeShared<TArray<FLinearColor>, ESPMode::ThreadSafe>();
	Px->SetNumZeroed(MaxBright * 4);
	for (int32 I = 0; I < Looks.Num(); ++I)
	{
		const FDistantLook& L = Looks[I];
		const double Glow = FMath::Atan(L.Width * 0.5 / Sky->SpriteDistance);
		const double Disc = FMath::Atan(L.DiscFraction * L.Width * 0.5 / Sky->SpriteDistance);
		(*Px)[I] = FLinearColor((float)L.Dir.X, (float)L.Dir.Y, (float)L.Dir.Z, (float)Disc);
		const FLinearColor DC = L.StarColor * (L.DiscIntensity * L.DiscFill);
		(*Px)[MaxBright + I] = FLinearColor(DC.R, DC.G, DC.B, (float)Glow);
		const FLinearColor GC = L.CoronaColor * L.Intensity;
		(*Px)[2 * MaxBright + I] = FLinearColor(GC.R, GC.G, GC.B, L.Falloff);
		// (And how much its disc darkens to its limb, its own, as M_StarGlow draws it.)
		(*Px)[3 * MaxBright + I] = FLinearColor(L.DiscLimbDarkening, 0.f, 0.f, 0.f);
	}
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, MaxBright, 4);
	Tex->UpdateTextureRegions(0, 1, Region, MaxBright * sizeof(FLinearColor), sizeof(FLinearColor), (uint8*)Px->GetData(),
		[Px](uint8*, const FUpdateTextureRegion2D* R) { delete R; });
	return Looks.Num();
}

void AWormholeMouth::FindBright(UDistantStarsComponent* Sky)
{
	const AWormholeMouth* T = Twin.Get();
	if (!Sky || !T) { return; }
	// The far side's, from the other mouth, where nothing of them is drawn; this side's as the player sees them here.
	// (With worlds set out in the staging area, the sprites leave those within the horizon to them, as here.)
	// (Its stars and nebulae drawn from the list whatever is staged, the far capture holding no star bodies or nebula
	// volumes; its planets handed over to their meshes only where they are staged.)
	Sky->DescribeSky(T->GetActorLocation(), true, Staged.Num() == 0, FarLooks);
	Sky->DescribeSky(GetActorLocation(), false, NearLooks);
	const int32 NFar = PackBright(FarLooks, BrightTex, Sky);
	const int32 NNear = PackBright(NearLooks, NearBrightTex, Sky);
	if (LensMID)
	{
		SetScalarAll(TEXT("BrightCount"), (float)NFar);
		SetScalarAll(TEXT("NearBrightCount"), (float)NNear);
	}
}

void AWormholeMouth::UpdateNearCapture(float DeltaSeconds, double CamRadii)
{
	if (!LensMID || CamRadii > NearCaptureLensRadii * LensRadiusRho) { return; }
	if (!NearCapture)
	{
		NearCube = NewObject<UTextureRenderTargetCube>(this, TEXT("WormholeNearCube"));
		NearCube->bHDR = true;
		NearCube->bAutoGenerateMips = true;
		NearCube->ClearColor = FLinearColor::Black;
		NearCube->InitAutoFormat(FMath::Clamp(NearCubeSize, 64, 2048));
		NearCube->UpdateResourceImmediate(true);
		NearCapture = NewObject<USceneCaptureComponentCube>(this, TEXT("WormholeNearCapture"));
		NearCapture->SetupAttachment(GetRootComponent());
		NearCapture->bCaptureEveryFrame = false;
		NearCapture->bCaptureOnMovement = false;
		NearCapture->CaptureSource = ESceneCaptureSource::SCS_SceneColorHDR;
		NearCapture->TextureTarget = NearCube;
		// (One frame alone, nothing before it to blend with.)
		NearCapture->ShowFlags.SetAntiAliasing(false);
		NearCapture->ShowFlags.SetTemporalAA(false);
		NearCapture->ShowFlags.SetMotionBlur(false);
		NearCapture->RegisterComponent();
		SetTextureAll(TEXT("NearCube"), NearCube);
		NearCaptureTimer = 0.f;
	}
	NearCaptureTimer -= DeltaSeconds;
	if (NearCaptureTimer > 0.f) { return; }
	NearCaptureTimer = NearCaptureInterval;
	// The bodies only: the mouths' lenses, and every pawn (the ship carries the star sphere and the distant sprites; the
	// lens draws those itself, sharp, and a ship seen from the mouth's centre would be in the wrong place).
	NearCapture->HiddenActors.Reset();
	NearCapture->HiddenActors.Add(this);
	if (AWormholeMouth* T = Twin.Get()) { NearCapture->HiddenActors.Add(T); }
	for (TActorIterator<APawn> It(GetWorld()); It; ++It) { NearCapture->HiddenActors.Add(*It); }
	NearCapture->SetWorldLocation(GetActorLocation());
	NearCapture->CaptureSceneDeferred();
	SetScalarAll(TEXT("NearCubeOn"), 1.f);
	SetScalarAll(TEXT("NearCubeTexel"), (float)(UE_DOUBLE_HALF_PI / FMath::Max(NearCube->SizeX, 1)));
}

void AWormholeMouth::StageWorld(const APlanetBody* World, const FVector& TwinLoc, const FVector& Stage)
{
	// Its far look as the world draws it from afar (APlanetBody::UpdateShellVisibility): the surface sphere, the cloud
	// shell, the atmosphere, each as it lies about the world, moved from about the far mouth to about this one.
	const FTransform WorldTM = World->GetActorTransform();
	FTransform StagedTM = WorldTM;
	StagedTM.SetLocation(Stage + (WorldTM.GetLocation() - TwinLoc));
	UStaticMesh* Sphere = Lens ? Lens->GetStaticMesh() : nullptr;
	auto Add = [&](const UPrimitiveComponent* Src, UStaticMesh* Mesh, float MeshScale)
	{
		UMaterialInterface* Mat = Src ? Src->GetMaterial(0) : nullptr;
		if (!Mesh || !Mat) { return; }
		UStaticMeshComponent* P = NewObject<UStaticMeshComponent>(this);
		P->SetupAttachment(GetRootComponent());
		P->SetUsingAbsoluteLocation(true);
		P->SetUsingAbsoluteRotation(true);
		P->SetUsingAbsoluteScale(true);
		P->SetMobility(EComponentMobility::Movable);
		P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		P->SetGenerateOverlapEvents(false);
		P->CastShadow = false;
		P->bCastDynamicShadow = false;
		P->bVisibleInSceneCaptureOnly = true;
		P->bVisibleInRayTracing = false;
		P->bAffectDynamicIndirectLighting = false;
		P->bAffectDistanceFieldLighting = false;
		P->SetReceivesDecals(false);
		P->LightingChannels.bChannel0 = false;
		P->LightingChannels.bChannel2 = true;
		P->SetStaticMesh(Mesh);
		P->SetMaterial(0, Mat);
		P->SetTranslucentSortPriority(Src->TranslucencySortPriority);
		const FTransform Rel = Src->GetComponentTransform().GetRelativeTransform(WorldTM);
		const FTransform At = Rel * StagedTM;
		P->SetWorldTransform(FTransform(At.GetRotation(), At.GetLocation(), At.GetScale3D() / MeshScale));
		P->RegisterComponent();
		StageParts.Add(P);
	};
	// The ground as its terrain chose it for the view from the far mouth, where it has (a world made ready for that view,
	// APlanetBody::SetAwaitedView); else the generated far sphere (a unit sphere scaled up), else its static placeholder.
	// (Only where they were chosen for the view from the far mouth: a world beyond the horizon, made ready for that view. A
	// world within it has its ground chosen for the player's camera, which may see another side of it: its far sphere then.)
	// (Only near enough the far mouth to make its ground for it, as the world itself reads it, AwaitedRadii: one further off
	// keeps chunks chosen for another view; and only once its chunks cover all the ground they were chosen for, the far
	// sphere until then: partly built, the rest would be a hole.)
	TArray<UDynamicMeshComponent*> Chunks;
	const bool bAwaitedHere = Twin.IsValid() && APlanetBody::GetAwaitedView() == Twin.Get() && World->MakesAwaitedView();
	if (bAwaitedHere && World->HasTerrain() && World->Terrain && !World->Terrain->GetChosenChunks(Chunks)) { Chunks.Reset(); }
	// (And only once its terrain has chosen them for the far mouth's view: until it updates, it may hold a selection for
	// another, the player's camera on a visit before or another mouth's, which would show another side of it.)
	if (Chunks.Num() > 0)
	{
		const FVector TwinLocal = World->Terrain->GetComponentTransform().InverseTransformPositionNoScale(Twin->GetActorLocation());
		if (FVector::Dist(TwinLocal, World->Terrain->GetLastViewLocal()) > 0.01 * FMath::Max(TwinLocal.Size(), 1.0)) { Chunks.Reset(); }
	}
	for (UDynamicMeshComponent* C : Chunks) { StageChunk(C, WorldTM, StagedTM, World->Terrain->MeshUploadOf(C)); }
	const bool bFar = World->FarBody && World->FarBody->GetDynamicMesh() && World->FarBody->GetDynamicMesh()->GetTriangleCount() > 0;
	if (Chunks.Num() > 0) {}
	else if (bFar) { Add(World->FarBody, Sphere, MeshUnitRadius); }
	else if (World->Body) { Add(World->Body, World->Body->GetStaticMesh(), 1.f); }
	if (World->Style.bClouds)
	{
		const bool bFarClouds = World->CloudsMesh && World->CloudsMesh->GetDynamicMesh() && World->CloudsMesh->GetDynamicMesh()->GetTriangleCount() > 0;
		if (bFarClouds) { Add(World->CloudsMesh, Sphere, MeshUnitRadius); }
		else if (World->Clouds) { Add(World->Clouds, World->Clouds->GetStaticMesh(), 1.f); }
	}
	if (World->Style.bAtmosphere && World->Atmosphere) { Add(World->Atmosphere, World->Atmosphere->GetStaticMesh(), 1.f); }
	// Its auroras, kept moving for the awaited view.
	if (World->ShowsAurora() && World->AuroraMesh && World->AuroraMesh->GetDynamicMesh() && World->AuroraMesh->GetDynamicMesh()->GetTriangleCount() > 0)
	{
		Add(World->AuroraMesh, Sphere, MeshUnitRadius);
	}
}

namespace
{
	/** The star system nearest a place made (revealed), if it has not been: a catalogue's far system has no worlds until
	 *  it is. */
	void WhRevealNear(UWorld* World, const FVector& Loc)
	{
		if (!World) { return; }
		AStarSystem* Sys = nullptr;
		double BestD = TNumericLimits<double>::Max();
		for (TActorIterator<AStarSystem> It(World); It; ++It)
		{
			const double D = FVector::DistSquared(It->GetActorLocation(), Loc);
			if (D < BestD) { BestD = D; Sys = *It; }
		}
		if (Sys && !Sys->bRevealed)
		{
			const double T0 = FPlatformTime::Seconds();
			Sys->Reveal();
			UE_LOG(LogTemp, Log, TEXT("Wormhole: the far side's system %s revealed in %.3f s"), *Sys->GetActorNameOrLabel(), FPlatformTime::Seconds() - T0);
		}
	}
}

void AWormholeMouth::UpdateFarStage(float DeltaSeconds, double CamRadii)
{
	// (Its light on only while its stage is caught: every mouth's stage shares its lighting channel, and a directional
	// light reaches everything on it. So only one is caught at a time, the nearest the camera's of those near enough:
	// with two caught at once, each stage was lit by both suns.)
	// (Each other mouth's distance from the camera now, not as its own tick last found it: two coming within range in one
	// frame would each have seen the other out of it.)
	bool bActive = LensMID && CamRadii <= NearCaptureLensRadii * LensRadiusRho;
	const APlayerController* SPC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (bActive && SPC && SPC->PlayerCameraManager)
	{
		const FVector View = SPC->PlayerCameraManager->GetCameraLocation();
		const double Mine = CamRadii * RhoCm;
		for (TActorIterator<AWormholeMouth> It(GetWorld()); It; ++It)
		{
			const AWormholeMouth* O = *It;
			if (O == this || !O->LensMID) { continue; }
			const double Theirs = FVector::Dist(View, O->GetActorLocation());
			if (Theirs > O->NearCaptureLensRadii * O->LensRadiusRho * O->RhoCm) { continue; }
			if (Theirs < Mine || (Theirs == Mine && O->GetUniqueID() < GetUniqueID())) { bActive = false; break; }
		}
	}
	if (StageLight && StageLight->IsVisible() != bActive) { StageLight->SetVisibility(bActive); }
	if (!bActive) { return; }
	FarCaptureTimer -= DeltaSeconds;
	if (FarCaptureTimer > 0.f) { return; }
	FarCaptureTimer = FarCaptureInterval;
	const AWormholeMouth* T = Twin.Get();
	UWorld* W = GetWorld();
	if (!T || !W) { return; }
	const FVector TwinLoc = T->GetActorLocation(), Stage = GetActorLocation();
	// Set out afresh (a few worlds at most, and they move between catches): the worlds within the horizon of the far
	// mouth, where the sprites would leave them to their meshes.
	for (UStaticMeshComponent* P : StageParts) { if (P) { P->DestroyComponent(); } }
	StageParts.Reset();
	Staged.Reset();
	// Through the mouth the view is the far mouth's: the worlds about it make their ground for it, out of sight (the far
	// side's system made first, if it has not been: until then it has no worlds to make).
	APlanetBody::SetAwaitedView(T);
	WhRevealNear(W, TwinLoc);
	for (FStagedChunkFrom& F : StageChunkFrom) { F.bUsed = false; }
	for (TActorIterator<APlanetBody> It(W); It; ++It)
	{
		if (FVector::Dist(It->GetActorLocation(), TwinLoc) < SlonkMaterials::RenderHorizonCm)
		{
			StageWorld(*It, TwinLoc, Stage);
			Staged.Add(*It);
		}
	}
	// The ground no longer chosen let go of.
	for (int32 I = StageChunks.Num() - 1; I >= 0; --I)
	{
		if (StageChunkFrom[I].bUsed) { continue; }
		if (StageChunks[I]) { StageChunks[I]->DestroyComponent(); }
		StageChunks.RemoveAt(I);
		StageChunkFrom.RemoveAt(I);
	}
	if (Staged.Num() == 0)
	{
		SetScalarAll(TEXT("FarCubeOn"), 0.f);
		return;
	}
	// Lit by their own star, as the level's sun light would light them there.
	if (!StageLight)
	{
		StageLight = NewObject<UDirectionalLightComponent>(this, TEXT("WormholeStageLight"));
		StageLight->SetupAttachment(GetRootComponent());
		StageLight->SetUsingAbsoluteRotation(true);
		StageLight->SetMobility(EComponentMobility::Movable);
		StageLight->LightingChannels.bChannel0 = false;
		StageLight->LightingChannels.bChannel2 = true;
		StageLight->SetCastShadows(false);
		// (Never the sky's sun: the engine takes the brightest there is that may be, and the far star would light the near air.)
		StageLight->SetAtmosphereSunLight(false);
		StageLight->RegisterComponent();
	}
	const AStarBody* Star = nullptr;
	double StarD = TNumericLimits<double>::Max();
	for (TActorIterator<AStarBody> It(W); It; ++It) { const double D = FVector::Dist(It->GetActorLocation(), TwinLoc); if (D < StarD) { StarD = D; Star = *It; } }
	if (Star)
	{
		StageLight->SetWorldRotation((TwinLoc - Star->GetActorLocation()).GetSafeNormal().Rotation());
		const ASlonkGameMode* GM = Cast<ASlonkGameMode>(W->GetAuthGameMode());
		const float Lux = GM ? GM->SunlightLuxAt(Star, TwinLoc) : -1.f;
		StageLight->SetIntensity(Lux >= 0.f ? Lux : 10.f);
		StageLight->SetLightColor(ASlonkGameMode::SunlightColorOf(Star));
	}
	if (!FarCapture)
	{
		FarCube = NewObject<UTextureRenderTargetCube>(this, TEXT("WormholeFarCube"));
		FarCube->bHDR = true;
		FarCube->bAutoGenerateMips = true;
		FarCube->ClearColor = FLinearColor::Black;
		FarCube->InitAutoFormat(FMath::Clamp(FarCubeSize, 64, 2048));
		FarCube->UpdateResourceImmediate(true);
		FarCapture = NewObject<USceneCaptureComponentCube>(this, TEXT("WormholeFarCapture"));
		FarCapture->SetupAttachment(GetRootComponent());
		FarCapture->bCaptureEveryFrame = false;
		FarCapture->bCaptureOnMovement = false;
		FarCapture->CaptureSource = ESceneCaptureSource::SCS_SceneColorHDR;
		FarCapture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
		FarCapture->TextureTarget = FarCube;
		FarCapture->ShowFlags.SetAntiAliasing(false);
		FarCapture->ShowFlags.SetTemporalAA(false);
		FarCapture->ShowFlags.SetMotionBlur(false);
		// (This side's air and fog have no place about the far mouth.)
		FarCapture->ShowFlags.SetAtmosphere(false);
		FarCapture->ShowFlags.SetFog(false);
		// (Nor this side's sky light, which the game turns on near a world with air: lighting channels keep the level's
		// sun off the stage, not the sky's light.)
		FarCapture->ShowFlags.SetSkyLighting(false);
		FarCapture->RegisterComponent();
		SetTextureAll(TEXT("FarCube"), FarCube);
	}
	FarCapture->ShowOnlyComponents.Reset();
	for (UStaticMeshComponent* P : StageParts) { FarCapture->ShowOnlyComponents.Add(P); }
	for (UDynamicMeshComponent* P : StageChunks) { FarCapture->ShowOnlyComponents.Add(P); }
	FarCapture->SetWorldLocation(Stage);
	FarCapture->CaptureSceneDeferred();
	SetScalarAll(TEXT("FarCubeOn"), 1.f);
	SetScalarAll(TEXT("FarCubeTexel"), (float)(UE_DOUBLE_HALF_PI / FMath::Max(FarCube->SizeX, 1)));
}

void AWormholeMouth::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UWorld* W = GetWorld();
	const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	if (!PC || !Lens) { return; }
	FVector View;
	FRotator ViewRot;
	PC->GetPlayerViewPoint(View, ViewRot);
	const FVector Centre = GetActorLocation();
	RelCam = (View - Centre) / RhoCm;
	// Shrunk toward the camera into the ship's star sphere when it is too far to draw where it is (the same angles).
	const double LensCm = LensRadiusRho * RhoCm;
	const double Dist = FVector::Dist(Centre, View);
	const double K = FMath::Min(1.0, WhMouthProxyCm / FMath::Max(Dist + LensCm, 1.0));
	Lens->SetWorldLocation(View + (Centre - View) * K);
	Lens->SetWorldScale3D(FVector(LensCm * K / MeshUnitRadius));
	if (LensMID)
	{
		LensMID->SetVectorParameterValue(TEXT("RelCam"), FLinearColor((float)RelCam.X, (float)RelCam.Y, (float)RelCam.Z, 0.f));
		// (The mouth's true distance from the camera, to its throat: the scene nearer than that along a pixel's ray is kept as
		// drawn, the lens drawing without the depth test over its proxy sphere.)
		LensMID->SetScalarParameterValue(TEXT("MouthDist"), (float)FMath::Max(FVector::Dist(Centre, View) - RhoCm, 0.0));
		SetScalarAll(TEXT("TestSky"), bTestSky ? 1.f : 0.f);
		// (This side's stars as the player's sky shows them: faded out in a world's daylight, as the star sphere is. The far
		// side's sky keeps its own.)
		float NearFade = 1.f;
		const AStarshipPawn* Sky = Cast<AStarshipPawn>(PC->GetPawn());
		if (!Sky) { if (const APersonPawn* Person = Cast<APersonPawn>(PC->GetPawn())) { Sky = Person->Craft.Get(); } }
		if (Sky) { NearFade = Sky->GetStarFieldFade(); }
		SetScalarAll(TEXT("NearStarFade"), NearFade);
		SetScalarAll(TEXT("NearDebug"), (float)NearDebug);
	}
	// The ride: the view from proper distance RideL along the wormhole, eased from one end of the ride to the other.
	if (bRiding)
	{
		RideAge += DeltaSeconds;
		const double U = RideSeconds > 0.0 ? FMath::Clamp(RideAge / RideSeconds, 0.0, 1.0) : 1.0;
		RideL = FMath::Lerp(RideFrom, RideTo, U * U * (3.0 - 2.0 * U));
	}
	// The inside view: a transit's (mouth A sets both mouths' each tick of one), else the ride's.
	if (bIsA && bInTransit)
	{
		// (The ship no longer the player's (stepped out, a shuttle launched) or gone: its transit ends, and with it the view
		// and the light it was given.)
		const APlayerController* TPC = W ? W->GetFirstPlayerController() : nullptr;
		if (!TransitShip.IsValid() || !TPC || TPC->GetPawn() != TransitShip.Get()) { EndTransit(); }
		else { UpdateTransitView(); UpdateTransitLight(); }
	}
	if (!bTransitView) { ApplyInsideView(bRiding, RideL, RideRadial); }
	// (The ship's own hull kept as drawn within the camera's distance from the ship and half its length again, as the warp's
	// view does, whatever the chase camera's zoom: fixed at 1.5 to 4 km, a far zoom faded the hull.)
	if (PPMID)
	{
		if (const AStarshipPawn* Ship = Cast<AStarshipPawn>(PC->GetPawn()))
		{
			const double CamDist = FVector::Dist(View, Ship->GetActorLocation()), ShipL = Ship->GetShipLengthCm();
			PPMID->SetScalarParameterValue(TEXT("HullNear"), (float)(CamDist + 0.6 * ShipL));
			PPMID->SetScalarParameterValue(TEXT("HullFar"), (float)(CamDist + 1.1 * ShipL));
		}
	}
	// (Riding, the view is from inside however far the camera truly is: the captures are kept up for it.)
	const double CapRadii = bRiding ? 0.0 : RelCam.Size();
	UpdateNearCapture(DeltaSeconds, CapRadii);
	UpdateFarStage(DeltaSeconds, CapRadii);
	// Out of the far stage's range: the far mouth's worlds no longer wait for a view from there.
	if (CapRadii > NearCaptureLensRadii * LensRadiusRho && !(bIsA && bInTransit) && Twin.IsValid() && APlanetBody::GetAwaitedView() == Twin.Get())
	{
		APlanetBody::SetAwaitedView(nullptr);
	}
	BrightTimer -= DeltaSeconds;
	if (BrightTimer <= 0.f)
	{
		BrightTimer = BrightInterval;
		FindBright(PlayerSky());
	}
}

FString AWormholeMouth::Describe() const
{
	const AWormholeMouth* T = Twin.Get();
	const double Rc = RelCam.Size();
	const double Ly = T ? FVector::Dist(T->GetActorLocation(), GetActorLocation()) / WhMouthLyCm : 0.0;
	return FString::Printf(TEXT("Wormhole mouth %s: throat %.1f km across the radius, cylinder %.3g, lensing width %.3g (throat radii); the other mouth %.4g ly off (%s sky); the camera at %.2f throat radii (disc %.3f deg, ring %.3f deg); %d bright things beyond; %d worlds staged, %d chunks of their ground"),
		bIsA ? TEXT("A") : TEXT("B"), RhoCm / 1.0e5, 2.0 * Shape.HalfLength(), Shape.M * FWormholeMetric::WidthOverMass(), Ly, FarSeed() > 0.f ? TEXT("its own") : TEXT("this"),
		Rc, Rc > 1.0 ? FMath::RadiansToDegrees(FWormholeMetric::DiscRadius(Rc)) : 90.0, Rc > 1.0 ? FMath::RadiansToDegrees(Shape.RingRadius(Rc)) : 0.0, FarLooks.Num(), Staged.Num(), StageChunks.Num());
}

bool AWormholeMouth::ExportPose(const FString& Path) const
{
	const UWorld* W = GetWorld();
	const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager) { return false; }
	FVector View;
	FRotator Rot;
	PC->GetPlayerViewPoint(View, Rot);
	const FRotationMatrix Mx(Rot);
	const FVector Rel = (View - GetActorLocation()) / RhoCm;
	FVector2D Size(1920.0, 1080.0);
	if (GEngine && GEngine->GameViewport) { GEngine->GameViewport->GetViewportSize(Size); }
	const FVector F = bIsA ? FVector(Glue.Rot.GetRotationAxis()) : -FVector(Glue.Rot.GetRotationAxis());
	FString S;
	S += FString::Printf(TEXT("cam %.9f %.9f %.9f\n"), Rel.X, Rel.Y, Rel.Z);
	S += FString::Printf(TEXT("forward %.9f %.9f %.9f\n"), Mx.GetUnitAxis(EAxis::X).X, Mx.GetUnitAxis(EAxis::X).Y, Mx.GetUnitAxis(EAxis::X).Z);
	S += FString::Printf(TEXT("right %.9f %.9f %.9f\n"), Mx.GetUnitAxis(EAxis::Y).X, Mx.GetUnitAxis(EAxis::Y).Y, Mx.GetUnitAxis(EAxis::Y).Z);
	S += FString::Printf(TEXT("up %.9f %.9f %.9f\n"), Mx.GetUnitAxis(EAxis::Z).X, Mx.GetUnitAxis(EAxis::Z).Y, Mx.GetUnitAxis(EAxis::Z).Z);
	S += FString::Printf(TEXT("hfov %.6f\n"), PC->PlayerCameraManager->GetFOVAngle());
	S += FString::Printf(TEXT("size %d %d\n"), (int32)Size.X, (int32)Size.Y);
	S += FString::Printf(TEXT("glue %.9f %.9f %.9f\n"), F.X, F.Y, F.Z);
	S += FString::Printf(TEXT("shape %d %.9f %.9f\n"), Shape.Shape == EWormholeShape::Ellis ? 1 : 0, 2.0 * Shape.HalfLength(), Shape.M * FWormholeMetric::WidthOverMass());
	S += FString::Printf(TEXT("mouth %s\n"), bIsA ? TEXT("A") : TEXT("B"));
	// (Riding: the camera at proper distance ell along the wormhole, its direction about the mouth the ride's.)
	if (bRiding) { S += FString::Printf(TEXT("ell %.9f\nradial %.9f %.9f %.9f\n"), RideL, RideRadial.X, RideRadial.Y, RideRadial.Z); }
	// (Its folder made first: on a fresh Saved, the lab's has not been yet.)
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	return FFileHelper::SaveStringToFile(S, *Path);
}

// ---- Going through (stage 4) ----

namespace
{
	const AStarBody* WhNearestStar(const UWorld* World, const FVector& Loc)
	{
		const AStarBody* Best = nullptr;
		double BestD = TNumericLimits<double>::Max();
		for (TActorIterator<AStarBody> It(World); It; ++It)
		{
			const double D = FVector::DistSquared(It->GetActorLocation(), Loc);
			if (D < BestD) { BestD = D; Best = *It; }
		}
		return Best;
	}
}

void AWormholeMouth::ApplyInsideView(bool bOn, double L, const FVector& Radial)
{
	if (PPMID && InsideView)
	{
		PPMID->SetScalarParameterValue(TEXT("CamL"), (float)L);
		PPMID->SetVectorParameterValue(TEXT("CamRadial"), FLinearColor((float)Radial.X, (float)Radial.Y, (float)Radial.Z, 0.f));
		for (FWeightedBlendable& B : InsideView->Settings.WeightedBlendables.Array) { if (B.Object == PPMID) { B.Weight = bOn ? 1.f : 0.f; } }
	}
	// The inside view draws over all the lens would, so the lens is left out while it is on.
	if (LensMID) { Lens->SetVisibility(!bOn); }
}

AWormholeMouth* AWormholeMouth::FindReach(UWorld* World, const FVector& Loc, AWormholeMouth* Current, const FVector* MoveEnd)
{
	// (Within reach of a mouth, or coming within it on the move to MoveEnd: a fast move, at warp, could start and end a
	// frame outside the reach either side of a mouth.)
	auto Within = [&Loc, MoveEnd](const FVector& C, double R)
	{
		const FVector D = MoveEnd ? *MoveEnd - Loc : FVector::ZeroVector;
		const double L2 = D.SizeSquared();
		const double T = L2 > 0.0 ? FMath::Clamp(FVector::DotProduct(C - Loc, D) / L2, 0.0, 1.0) : 0.0;
		return FVector::DistSquared(Loc + D * T, C) < R * R;
	};
	if (Current && IsValid(Current) && Current->bInTransit) { return Current; }
	if (!World) { return nullptr; }
	for (TActorIterator<AWormholeMouth> It(World); It; ++It)
	{
		AWormholeMouth* A = *It;
		const AWormholeMouth* B = A->Twin.Get();
		if (!A->bIsA || !B) { continue; }
		const double Reach = A->ReachRadii * A->RhoCm;
		if (Within(A->GetActorLocation(), Reach) || Within(B->GetActorLocation(), Reach)) { return A; }
	}
	return nullptr;
}

bool AWormholeMouth::MoveShip(UStarshipMovementComponent& Move, FVector& Velocity, const FQuat& Rot, double SimDt)
{
	AWormholeMouth* B = Twin.Get();
	AActor* Ship = Move.GetOwner();
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	// The player's ship alone: going through moves the universe round it.
	if (!bIsA || !B || !Ship || !Move.UpdatedComponent || !PC || PC->GetPawn() != Ship || !Tables.IsValid()) { return false; }
	FVector Loc = Move.UpdatedComponent->GetComponentLocation();
	// (Where the ship stood this tick, which the camera was last set from, before any move into reach.)
	const FVector ShipAt = Loc;
	// Moved since the transit set it (a teleport, a goto): taken up afresh from where it is now.
	if (bInTransit && (TransitShip.Get() != Ship || !(Loc - (WorldSide > 0 ? this : B)->GetActorLocation() - LastRelCm).IsNearlyZero(1000.0)))
	{
		EndTransit();
	}
	if (!bInTransit)
	{
		// Taken up on the side it is nearer: its place, velocity and orientation about that mouth as they are (the space
		// there all but flat).
		double DA = FVector::Dist(Loc, GetActorLocation()), DB = FVector::Dist(Loc, B->GetActorLocation());
		// (Coming into reach on this move, from outside it: taken up where it enters, the rest of the step the transit's.)
		const double Reach = ReachRadii * RhoCm;
		if (FMath::Min(DA, DB) > Reach)
		{
			double Enter = -1.0;
			for (const FVector& C : { GetActorLocation(), B->GetActorLocation() })
			{
				// |Loc + Velocity t - C| = Reach, the earlier root within the step.
				const FVector P = Loc - C;
				const double Aq = Velocity.SizeSquared(), Bq = FVector::DotProduct(P, Velocity), Cq = P.SizeSquared() - Reach * Reach;
				const double Disc = Bq * Bq - Aq * Cq;
				if (Aq <= 0.0 || Disc < 0.0) { continue; }
				const double T = (-Bq - FMath::Sqrt(Disc)) / Aq;
				if (T >= 0.0 && T <= SimDt && (Enter < 0.0 || T < Enter)) { Enter = T; }
			}
			if (Enter < 0.0) { return false; }
			Loc += Velocity * Enter;
			SimDt -= Enter;
			DA = FVector::Dist(Loc, GetActorLocation()); DB = FVector::Dist(Loc, B->GetActorLocation());
		}
		const int32 S = DA <= DB ? 1 : -1;
		const FVector Centre = S > 0 ? GetActorLocation() : B->GetActorLocation();
		// No warp in the wormhole's reach (the tides at warp would tear any hull apart): dropped at once, before it is taken
		// up, the ship at the impulse speed it asks for rather than this tick's warp speed.
		if (UWarpDriveComponent* Warp = Ship->FindComponentByClass<UWarpDriveComponent>())
		{
			if (Warp->IsWarpEngaged()) { Warp->AbortWarp(); Velocity = Rot.GetForwardVector() * FMath::Max(Move.GetImpulseTargetSpeed(), 0.0); }
		}
		Move.SetWarp(false, 0.0);
		Transit = FWormholeTransit::From(Shape, Glue, S, (Loc - Centre) / RhoCm, Velocity / RhoCm, Rot);
		WorldSide = S;
		bInTransit = true;
		TransitShip = Ship;
		LightShip(Ship, true);
		WorstTide = 0.0;
		bTideWarned = false;
		if (const AStarshipPawn* P = Cast<AStarshipPawn>(Ship)) { ShipLengthM = FMath::Max(P->GetShipLengthCm() / 100.0, 1.0); }
		StarOfA = WhNearestStar(World, GetActorLocation());
		StarOfB = WhNearestStar(World, B->GetActorLocation());
		// The far side's system made now, before the ship gets there: through the wormhole it is already near it; and its
		// worlds about the far mouth make their land and ground for the view from there, out of sight, ready for it.
		const FVector FarLoc = S > 0 ? B->GetActorLocation() : GetActorLocation();
		APlanetBody::SetAwaitedView(S > 0 ? (AActor*)B : (AActor*)this);
		WhRevealNear(World, FarLoc);
		UE_LOG(LogTemp, Log, TEXT("Wormhole transit: taken up on %s's side at L %.4f (%.2f throat radii), %.3f km/s, impact parameter %.4f"),
			S > 0 ? TEXT("A") : TEXT("B"), Transit.L, Shape.R(Transit.L), Transit.Speed() * RhoCm / 1.0e5, Shape.R(Transit.L) * Transit.VT.Size() / FMath::Max(Transit.Speed(), 1.0e-12));
	}
	else
	{
		// Its attitude and velocity as the ship set them this tick, as A's frame holds them.
		const FQuat F = Transit.Frame(Glue, WorldSide);
		Transit.Q = (F.Inverse() * Rot).GetNormalized();
		const FVector V = F.UnrotateVector(Velocity) / RhoCm;
		Transit.VL = FVector::DotProduct(V, Transit.N);
		Transit.VT = V - Transit.VL * Transit.N;
	}
	// The camera on its boom from the ship (where it was last drawn from, the ship where it was), as A's frame holds it.
	if (PC->PlayerCameraManager)
	{
		// (From where the ship stood, as the camera was set: taken from where it entered, a fast entry's move would be read as
		// the boom's length, and the camera held back from crossing.)
		CamOff = Transit.Frame(Glue, WorldSide).UnrotateVector(PC->PlayerCameraManager->GetCameraLocation() - ShipAt) / RhoCm;
	}
	const double L0 = Transit.L;
	Transit.Step(Shape, SimDt);
	// (The tides the most they were over the step: at both its ends, and where it passed the end of the cylinder, where a
	// flare is curved most; a step from outside to inside the cylinder ends where there are none.)
	const double TideV = Transit.Speed() * RhoCm / 100.0;
	double Tide = FMath::Max(Shape.TideMs2(L0, TideV, ShipLengthM, RhoCm / 100.0), Shape.TideMs2(Transit.L, TideV, ShipLengthM, RhoCm / 100.0));
	for (const double End : { Shape.HalfLength() + 1.0e-9, -Shape.HalfLength() - 1.0e-9 })
	{
		if ((L0 - End) * (Transit.L - End) <= 0.0) { Tide = FMath::Max(Tide, Shape.TideMs2(End, TideV, ShipLengthM, RhoCm / 100.0)); }
	}
	WorstTide = FMath::Max(WorstTide, Tide);
	if (Tide > HullTideLimitMs2 && !bTideWarned)
	{
		bTideWarned = true;
		UE_LOG(LogTemp, Warning, TEXT("Wormhole transit: the tides stretch the hull %.1f m/s^2 across its %.0f m at L %.4f (%.2f km/s): over the hull's %.1f"), Tide, ShipLengthM, Transit.L, Transit.Speed() * RhoCm / 1.0e5, HullTideLimitMs2);
	}
	// The world is the side the camera is on: when the camera passes the throat's middle, it crosses.
	const FWormholeTransit Cam = Transit.Offset(Shape, CamOff);
	CamL = Cam.L;
	if (Cam.Side() != WorldSide) { Cross(Move, Cam.Side()); }
	AWormholeMouth* Near = WorldSide > 0 ? this : B;
	LastRelCm = RhoCm * Transit.Pos(Shape, Glue, WorldSide);
	Move.UpdatedComponent->SetWorldLocationAndRotation(Near->GetActorLocation() + LastRelCm, Transit.Rot(Glue, WorldSide), false, nullptr, ETeleportType::None);
	Velocity = RhoCm * Transit.Vel(Glue, WorldSide);
	// Out of reach again, heading out: let go (a little past where it was taken up, so it is not taken straight back).
	if (Shape.R(Transit.L) > ReachRadii * 1.02 && Transit.L * Transit.VL > 0.0) { EndTransit(); }
	return true;
}

void AWormholeMouth::Cross(UStarshipMovementComponent& Move, int32 NewSide)
{
	AWormholeMouth* B = Twin.Get();
	UWorld* World = GetWorld();
	if (!B || !World) { return; }
	const double T0 = FPlatformTime::Seconds();
	const int32 From = WorldSide;
	WorldSide = NewSide;
	++Crossings;
	// The ship at the other mouth, as its place, velocity and orientation are drawn there, and the universe shifted so it is
	// by the origin again: the far system about it now, this one light-years off.
	AWormholeMouth* To = NewSide > 0 ? this : B;
	const FVector Loc = To->GetActorLocation() + RhoCm * Transit.Pos(Shape, Glue, NewSide);
	Move.UpdatedComponent->SetWorldLocationAndRotation(Loc, Transit.Rot(Glue, NewSide), false, nullptr, ETeleportType::TeleportPhysics);
	if (UFloatingOriginComponent* Origin = ASlonkGameMode::FindFloatingOrigin(World)) { Origin->ShiftWorld(-Loc); }
	// The camera: a cut (no history to blend or blur across the jump), and the chase arm's lag let go for the frame (the
	// ship's world orientation turned by the glue, its camera with it).
	APlayerController* PC = World->GetFirstPlayerController();
	if (PC && PC->PlayerCameraManager) { PC->PlayerCameraManager->SetGameCameraCutThisFrame(); }
	if (AStarshipPawn* P = Cast<AStarshipPawn>(Move.GetOwner())) { P->SnapCameraThisFrame(); }
	// The new side's captures caught this frame; the light from the new side's star, found again now.
	To->CatchNow();
	APlanetBody::SetAwaitedView(NewSide > 0 ? (AActor*)B : (AActor*)this);
	UpdateTransitView();
	UpdateTransitLight();
	if (ASlonkGameMode* GM = World->GetAuthGameMode<ASlonkGameMode>()) { GM->RelightNow(); }
	UE_LOG(LogTemp, Log, TEXT("Wormhole transit: crossed from %s's side to %s's at L %.5f (the camera at %.5f), %.3f km/s, in %.2f ms"),
		From > 0 ? TEXT("A") : TEXT("B"), NewSide > 0 ? TEXT("A") : TEXT("B"), Transit.L, CamL, Transit.Speed() * RhoCm / 1.0e5, (FPlatformTime::Seconds() - T0) * 1000.0);
}

void AWormholeMouth::EndTransit()
{
	if (!bInTransit) { return; }
	bInTransit = false;
	for (AWormholeMouth* M : { this, Twin.Get() })
	{
		if (M) { M->bTransitView = false; M->ApplyInsideView(false, 0.0, FVector::ZAxisVector); }
	}
	if (SunA) { SunA->SetVisibility(false); }
	if (SunB) { SunB->SetVisibility(false); }
	if (AActor* Ship = TransitShip.Get()) { LightShip(Ship, false); }
	TransitShip = nullptr;
	// (The awaited view is kept while the camera is near a mouth: its far stage lets it go, out of range.)
	UE_LOG(LogTemp, Log, TEXT("Wormhole transit: out of reach on %s's side at %.2f throat radii; crossed %d times; the tides at most %.2f m/s^2 across %.0f m"),
		WorldSide > 0 ? TEXT("A") : TEXT("B"), Shape.R(Transit.L), Crossings, WorstTide, ShipLengthM);
}

void AWormholeMouth::Destroyed()
{
	if (bInTransit) { EndTransit(); }
	Super::Destroyed();
}

void AWormholeMouth::UpdateTransitView()
{
	AWormholeMouth* B = Twin.Get();
	if (!B) { return; }
	// From inside while the camera is near the throat (or in the cylinder), drawn by the mouth of its side; through the
	// lens beyond.
	const FWormholeTransit Cam = Transit.Offset(Shape, CamOff);
	CamL = Cam.L;
	const int32 S = WorldSide;
	const bool bInside = Shape.R(Cam.L) < InsideViewRadii || FMath::Abs(Cam.L) <= Shape.HalfLength();
	AWormholeMouth* Near = S > 0 ? this : B;
	AWormholeMouth* Far = S > 0 ? B : this;
	Near->bTransitView = true;
	Near->ApplyInsideView(bInside, FMath::Max(S * Cam.L, 0.0), Cam.Dir(Glue, S));
	Far->bTransitView = true;
	Far->ApplyInsideView(false, 0.0, FVector::ZAxisVector);
}

UDirectionalLightComponent* AWormholeMouth::MakeShipSun(const TCHAR* Name)
{
	UDirectionalLightComponent* L = NewObject<UDirectionalLightComponent>(this, Name);
	L->SetupAttachment(GetRootComponent());
	L->SetUsingAbsoluteRotation(true);
	L->SetMobility(EComponentMobility::Movable);
	L->SetAtmosphereSunLight(false);
	L->SetCastShadows(true);
	L->LightingChannels.bChannel0 = false;
	L->LightingChannels.bChannel1 = true;
	L->LightingChannels.bChannel2 = false;
	// Shadows as the level's sun light casts them.
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		if (const UDirectionalLightComponent* Sun = Cast<UDirectionalLightComponent>(It->GetLightComponent()))
		{
			L->DynamicShadowDistanceMovableLight = Sun->DynamicShadowDistanceMovableLight;
			L->DynamicShadowCascades = Sun->DynamicShadowCascades;
			break;
		}
	}
	L->SetVisibility(false);
	L->RegisterComponent();
	return L;
}

void AWormholeMouth::LightShip(AActor* Ship, bool bTransit)
{
	if (!Ship) { return; }
	if (bTransit)
	{
		ShipPrimChannels.Reset();
		ShipLightChannels.Reset();
		TArray<AActor*> Actors = { Ship };
		Ship->GetAttachedActors(Actors, false, true);
		for (AActor* A : Actors)
		{
			if (!A) { continue; }
			TArray<UPrimitiveComponent*> Prims;
			A->GetComponents(Prims);
			for (UPrimitiveComponent* P : Prims)
			{
				ShipPrimChannels.Emplace(P, P->LightingChannels);
				P->SetLightingChannels(false, true, false);
			}
			// Its own lights (running lights, the bridge) light it on its new channel too.
			TArray<ULightComponent*> Lights;
			A->GetComponents(Lights);
			for (ULightComponent* L : Lights)
			{
				ShipLightChannels.Emplace(L, L->LightingChannels);
				L->LightingChannels.bChannel1 = true;
				L->MarkRenderStateDirty();
			}
		}
		return;
	}
	for (const TPair<TWeakObjectPtr<UPrimitiveComponent>, FLightingChannels>& E : ShipPrimChannels)
	{
		if (UPrimitiveComponent* P = E.Key.Get()) { P->SetLightingChannels(E.Value.bChannel0, E.Value.bChannel1, E.Value.bChannel2); }
	}
	for (const TPair<TWeakObjectPtr<ULightComponent>, FLightingChannels>& E : ShipLightChannels)
	{
		if (ULightComponent* L = E.Key.Get()) { L->LightingChannels = E.Value; L->MarkRenderStateDirty(); }
	}
	ShipPrimChannels.Reset();
	ShipLightChannels.Reset();
}

void AWormholeMouth::UpdateTransitLight()
{
	UWorld* World = GetWorld();
	AWormholeMouth* B = Twin.Get();
	ASlonkGameMode* GM = World ? World->GetAuthGameMode<ASlonkGameMode>() : nullptr;
	const AStarBody* SA = StarOfA.Get();
	const AStarBody* SB = StarOfB.Get();
	const AActor* Ship = TransitShip.Get();
	if (!GM || !B || !SA || !SB || !Ship || !Tables.IsValid()) { return; }
	if (!SunA) { SunA = MakeShipSun(TEXT("WormholeSunA")); }
	if (!SunB) { SunB = MakeShipSun(TEXT("WormholeSunB")); }
	// Each star where its image shows to the ship (the least bent), its light weighted by its side's share of the sky
	// about the ship: half each at the throat, the far side's falling as 1 / 4r^2 outside.
	const int32 S = WorldSide;
	const FQuat F = Transit.Frame(Glue, S);
	const FVector SkyA = (SA->GetActorLocation() - GetActorLocation()).GetSafeNormal();
	const FVector SkyB = Glue.BToA((SB->GetActorLocation() - B->GetActorLocation()).GetSafeNormal());
	const FVector EA = F.RotateVector(Tables->ImageDir(Shape, Transit.L, Transit.N, 1, SkyA));
	const FVector EB = F.RotateVector(Tables->ImageDir(Shape, Transit.L, Transit.N, -1, SkyB));
	const double Rr = Shape.R(Transit.L);
	const double CosC = FMath::Abs(Transit.L) <= Shape.HalfLength() ? 0.0 : FMath::Sqrt(FMath::Max(0.0, 1.0 - 1.0 / (Rr * Rr)));
	const double WA = Transit.Side() > 0 ? 0.5 * (1.0 + CosC) : 0.5 * (1.0 - CosC);
	// Each star's light as the level's sun would give it at its own mouth (the ship is a few throat radii from either).
	auto Shine = [&](UDirectionalLightComponent* L, const AStarBody* Star, const AWormholeMouth* At, const FVector& E, double W)
	{
		const FVector Dir = -E;
		if (FVector::DotProduct(L->GetForwardVector(), Dir) < FMath::Cos(FMath::DegreesToRadians(0.1))) { L->SetWorldRotation(Dir.Rotation()); }
		L->SetLightColor(ASlonkGameMode::SunlightColorOf(Star));
		L->SetIntensity(FMath::Max(GM->SunlightLuxAt(Star, At->GetActorLocation()), 0.f) * (float)W);
		L->SetVisibility(W > 1.0e-4);
	};
	Shine(SunA, SA, this, EA, WA);
	Shine(SunB, SB, B, EB, 1.0 - WA);
}

FString AWormholeMouth::DescribeTransit() const
{
	if (!bInTransit) { return FString::Printf(TEXT("Wormhole transit: none (reach %.0f throat radii; crossed %d times so far)"), ReachRadii, Crossings); }
	const double Speed = Transit.Speed() * RhoCm / 100.0;
	return FString::Printf(TEXT("Wormhole transit: the ship at L %.5f (r %.4f) on %s's side, the world %s's, the camera at L %.5f; %.3f km/s; the tides %.2f m/s^2 across %.0f m (at most %.2f so far); crossed %d times"),
		Transit.L, Shape.R(Transit.L), Transit.Side() > 0 ? TEXT("A") : TEXT("B"), WorldSide > 0 ? TEXT("A") : TEXT("B"), CamL, Speed / 1000.0,
		Shape.TideMs2(Transit.L, Speed, ShipLengthM, RhoCm / 100.0), ShipLengthM, WorstTide, Crossings);
}

void AWormholeMouth::StageChunk(UDynamicMeshComponent* Src, const FTransform& WorldTM, const FTransform& StagedTM, uint32 Upload)
{
	if (!Src || !Src->GetDynamicMesh()) { return; }
	// What the chunk is now: its mesh (its counts, its change stamp, a point of it) and its place on the world (its data):
	// copied again only when that changes (the terrain's components are pooled, each showing one chunk and then another).
	uint32 HA = 0, HB = 0;
	Src->GetDynamicMesh()->ProcessMesh([&HA, &HB](const UE::Geometry::FDynamicMesh3& M)
	{
		HA = HashCombine(GetTypeHash(M.GetChangeStamp()), HashCombine(GetTypeHash(M.VertexCount()), GetTypeHash(M.TriangleCount())));
		for (int32 V : M.VertexIndicesItr()) { HB = GetTypeHash(FVector(M.GetVertex(V))); break; }
	});
	const FCustomPrimitiveData& Cpd = Src->GetCustomPrimitiveData();
	HB = HashCombine(HB, FCrc::MemCrc32(Cpd.Data.GetData(), Cpd.Data.Num() * sizeof(float)));
	// (With the terrain's upload of it: a chunk built again the same in counts and change stamp is still another mesh.)
	HA = HashCombine(HA, GetTypeHash(Upload));
	const uint64 Key = ((uint64)HA << 32) | HB;
	int32 I = StageChunkFrom.IndexOfByPredicate([Src](const FStagedChunkFrom& F) { return F.Src.Get() == Src; });
	if (I == INDEX_NONE)
	{
		UDynamicMeshComponent* D = NewObject<UDynamicMeshComponent>(this);
		D->SetupAttachment(GetRootComponent());
		D->SetUsingAbsoluteLocation(true);
		D->SetUsingAbsoluteRotation(true);
		D->SetUsingAbsoluteScale(true);
		D->SetMobility(EComponentMobility::Movable);
		D->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		D->SetGenerateOverlapEvents(false);
		D->CastShadow = false;
		D->bCastDynamicShadow = false;
		D->bVisibleInSceneCaptureOnly = true;
		D->bVisibleInRayTracing = false;
		D->bAffectDynamicIndirectLighting = false;
		D->bAffectDistanceFieldLighting = false;
		D->SetReceivesDecals(false);
		D->LightingChannels.bChannel0 = false;
		D->LightingChannels.bChannel2 = true;
		D->RegisterComponent();
		I = StageChunks.Add(D);
		StageChunkFrom.Add({ Src, 0, false });
	}
	UDynamicMeshComponent* D = StageChunks[I];
	FStagedChunkFrom& F = StageChunkFrom[I];
	if (F.Key != Key)
	{
		UE::Geometry::FDynamicMesh3 Copy;
		Src->GetDynamicMesh()->ProcessMesh([&Copy](const UE::Geometry::FDynamicMesh3& M) { Copy = M; });
		D->SetMesh(MoveTemp(Copy));
		for (int32 K = 0; K < Cpd.Data.Num(); ++K) { D->SetCustomPrimitiveDataFloat(K, Cpd.Data[K]); }
		F.Key = Key;
	}
	// (Its material as the chunk's now, mesh or not: the terrain makes its material anew when it is configured again, and
	// hands its pooled chunks the new one, which takes the terrain's live parameters.)
	if (D->GetMaterial(0) != Src->GetMaterial(0)) { D->SetMaterial(0, Src->GetMaterial(0)); }
	F.bUsed = true;
	// As it lies about its world, moved from about the far mouth to about this one.
	const FTransform Rel = Src->GetComponentTransform().GetRelativeTransform(WorldTM);
	D->SetWorldTransform(Rel * StagedTM);
}
