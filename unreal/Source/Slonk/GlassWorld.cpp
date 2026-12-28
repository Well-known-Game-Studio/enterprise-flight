// Slonk - a world under glass: the rules of its centuries, what is said of them, and its body in space.

#include "GlassWorld.h"
#include "Missions.h"
#include "StarshipPawn.h"
#include "StarshipMovementComponent.h"
#include "PlanetBody.h"
#include "StarBody.h"
#include "WormholeMouth.h"
#include "WarpDriveComponent.h"
#include "SpaceVessel.h"
#include "SlonkGameMode.h"
#include "FloatingOriginComponent.h"
#include "SlonkMaterials.h"
#include "EngineUtils.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

// ---- the rules ----

EGlassTemper SlonkGlass::Temper(int32 Secret) { return (EGlassTemper)(Secret % (int32)EGlassTemper::Count); }

FGlassState SlonkGlass::Start(int32 Secret)
{
	FGlassState S;
	S.Learning = 1 + (Secret / 4) % 2; S.Concord = 2 + (Secret / 8) % 2; S.Awe = 2;
	return S;
}

bool SlonkGlass::CanOpen(const FGlassState& S) { return S.Learning >= OpenLearning && S.Concord >= OpenConcord && S.Awe <= OpenAwe; }
bool SlonkGlass::CanBearBreaking(const FGlassState& S) { return S.Learning >= 2 && S.Concord >= 2; }

EGlassTurn SlonkGlass::Century(EGlassTemper T, FGlassState& S, EGlassSend Send, bool bHeard, FString* OutAccount)
{
	// What reaches them: a sending that went in ragged is weather; and a century given to telling them of the wheels, or
	// to the lamp, is one in which nothing else is sent.
	const EGlassSend Heard = bHeard && (Send == EGlassSend::Sums || Send == EGlassSend::Law || Send == EGlassSend::Name) ? Send : EGlassSend::Quiet;
	const bool bAgain = Heard != EGlassSend::Quiet && Heard == S.Last;
	const bool bOdd = (S.Centuries % 2) == 1;   // (one telling or the other of the same thing)
	const bool bBusy = (Send != EGlassSend::Quiet || !bHeard) && Heard == EGlassSend::Quiet;   // (the ship was at something: it is not to be said that nothing came)
	const TCHAR* Said = TEXT(""); const TCHAR* And = TEXT("");
	int32 dL = 0, dC = 0, dA = 0;
	switch (T)
	{
	case EGlassTemper::Makers:
		if (Heard == EGlassSend::Sums) { dL = 2; dC = -1; Said = bOdd ? TEXT("They had worked it all through in a lifetime and gone on past the end of it, and every valley has its own use for it, which is the next valley.") : TEXT("They had the sums built into engines inside two lifetimes, and the engines into guns inside three."); }
		else if (Heard == EGlassSend::Law) { dC = 1; Said = bOdd ? TEXT("They argued it clause by clause, and signed it, and then kept it. Not much was built.") : TEXT("They took it to heart: there are courts where there were forts. Not much was built while they were at it."); }
		else if (Heard == EGlassSend::Name) { dA = -1; Said = bOdd ? TEXT("There is a drawing of the ship in the schoolbooks now, with her deck lines guessed at, and not badly.") : TEXT("They turned glasses on the ship, measured her, wrote down 'a vessel', and went back to work."); }
		else { dL = 1; dC = -1; Said = bBusy ? TEXT("For the rest they built, as they do, each valley against the next.") : bOdd ? TEXT("With nothing sent they found things out for themselves, and kept them from their neighbours.") : TEXT("Nobody told them anything, and they built all the same, each valley against the next."); }
		break;
	case EGlassTemper::Keepers:
		if (bAgain) { Said = TEXT("It was taken for the last sending come round again: checked against the copy, found the same, and filed. Nothing has changed."); }
		else if (Heard == EGlassSend::Sums) { dL = 1; Said = bOdd ? TEXT("It was learned by heart, worked through, and put to use as sent: that much and no more.") : TEXT("It was copied fair and taught in every school, and is used to the letter; nobody has tried what lies past the last line of it."); }
		else if (Heard == EGlassSend::Law) { dC = 1; Said = bOdd ? TEXT("The articles are read out in every square on the day they came, and kept on the other days.") : TEXT("They adopted it entire, as sent, with the spelling. It is kept."); }
		else if (Heard == EGlassSend::Name) { dA = -1; Said = bOdd ? TEXT("The books are amended again: a ship, it says now, and the date she came.") : TEXT("The books are amended. Where they said 'the star' there is a note now, and the note is taught."); }
		else { Said = bBusy ? TEXT("For the rest nothing has changed: the same towns, the same boats.") : bOdd ? TEXT("Nothing was sent, and nothing is different: a hundred years, and Science had to check the clock.") : TEXT("Nothing was sent, and nothing has changed: the same towns, the same boats, and as near as can be heard the same songs."); }
		break;
	case EGlassTemper::Rivals:
		if (Heard == EGlassSend::Sums) { dL = 1; dC = -1; Said = bOdd ? TEXT("By the time the second house had read it, the first had a fleet built out of it.") : TEXT("One of the two great houses had it first and the other stole it, and both have used it, on each other."); }
		else if (Heard == EGlassSend::Law && S.Concord <= 1) { dC = 2; Said = TEXT("They were tired enough to listen. The two houses met on a bridge with the sending read out between them, and the peace has held."); }
		else if (Heard == EGlassSend::Law) { Said = bOdd ? TEXT("It was read out in both capitals as proof of what the other house was planning. Nothing came of it.") : TEXT("Each of the two great houses took it for a trick of the other's. Nothing came of it."); }
		else if (Heard == EGlassSend::Name) { dA = -1; Said = bOdd ? TEXT("A ship, both houses say, and each has written to her asking for the other to be left out of it.") : TEXT("Both great houses agree that it is a ship, and each has told the other whose side it is on."); }
		else { dC = -1; Said = bBusy ? TEXT("For the rest the two houses went on as they do, one against the other.") : bOdd ? TEXT("The two houses had no new quarrel, and made do with an old one.") : TEXT("With nothing new to fight over, the two great houses fought over the old things."); }
		// Fear is what teaches them: in armed camps, whatever one house has the other has too.
		if (Heard != EGlassSend::Law && S.Concord + dC <= 1) { ++dL; And = TEXT(" Fear has them learning: what one house finds out, the other has in ten years, and better."); }
		break;
	default:
		if (Heard == EGlassSend::Sums && S.Awe <= 1) { dL = 1; dA = 1; Said = bOdd ? TEXT("They worked it, and it came out, and there were thanksgivings.") : TEXT("They used it, and were the better for it, and gave the star the credit."); }
		else if (Heard == EGlassSend::Sums) { dA = 1; Said = bOdd ? TEXT("It is carved over every door. Nobody has worked it.") : TEXT("They have set it to music. It is sung at midwinter, and very fine it is, and nobody has tried to work it."); }
		else if (Heard == EGlassSend::Law && S.Awe <= 1) { dC = 1; Said = bOdd ? TEXT("They did as it said, found that it answered, and by now think it was always so.") : TEXT("They tried it, found that it answered, and have kept it for its own sake."); }
		else if (Heard == EGlassSend::Law) { Said = bOdd ? TEXT("They have built a house to keep it in. It has not been opened.") : TEXT("They took it for a commandment, and left the keeping of it to the star."); }
		else if (Heard == EGlassSend::Name) { dA = -2; Said = S.Awe >= 2 ? TEXT("It was a blow to them. There was a lifetime with no songs in it at all; then somebody asked what else might be looked into.") : TEXT("They know, they say, and thank you; and is there anything the ship needs?"); }
		else if (S.Awe >= 2) { dL = -1; Said = bBusy ? TEXT("For the rest they watched the star for more, and let the mills stand while they watched.") : bOdd ? TEXT("They watched the star for a sign all that time, and the roofs were let go.") : TEXT("They waited for the star to speak, and let the mills stand while they waited."); }
		else { Said = bBusy ? TEXT("For the rest it was a quiet century, and nobody much looked up.") : bOdd ? TEXT("Nothing was sent, and nobody much looked up.") : TEXT("Nothing was sent and nobody waited for it: a quiet century, and much like the last."); }
		break;
	}
	// (A lamp lit again out of the star's own hand is hard to call the work of a ship.)
	if (Send == EGlassSend::Lamp && bHeard) { ++dA; }
	if (Send == EGlassSend::Tell) { S.bTold = true; }
	S.Learning = FMath::Clamp(S.Learning + dL, 0, MaxLearning);
	S.Concord = FMath::Clamp(S.Concord + dC, 0, MaxConcord);
	S.Awe = FMath::Clamp(S.Awe + dA, 0, MaxAwe);
	S.Last = Heard == EGlassSend::Quiet ? EGlassSend::None : Heard;
	++S.Centuries;
	if (OutAccount)
	{
		*OutAccount = Send == EGlassSend::Tell ? TEXT("They have it: there is not a child under the shell who cannot draw the two wheels. ")
			: Send == EGlassSend::Lamp ? (bHeard ? TEXT("The lamp came up white between one of their days and the next, and they saw where it came from. ") : TEXT("")) : TEXT("");
		*OutAccount += Said; *OutAccount += And;
	}
	// No house of theirs left standing with another: with engines it is a war that costs them the engines; with more than
	// engines it is the end of them.
	EGlassTurn Turn = EGlassTurn::On;
	if (S.Concord == 0 && S.Learning >= 4) { return EGlassTurn::Burned; }
	if (S.Concord == 0 && S.Learning == 3)
	{
		S.Learning = 1; S.Concord = 1; ++S.Wars; Turn = EGlassTurn::War;
		if (OutAccount) { *OutAccount += TEXT(" Then it was war from one pole to the other. The lit streets went out town by town, and those who are left farm between the walls."); }
	}
	// The wheels are tried in the first century they can be: by all of them together, or by one house against the rest.
	if (S.bTold && S.Learning >= OpenLearning && S.Awe <= OpenAwe)
	{
		if (S.Concord >= OpenConcord) { return EGlassTurn::Opened; }
		if (S.Concord <= 1) { return EGlassTurn::Armed; }
	}
	return Turn;
}

const TCHAR* SlonkGlass::LearningText(int32 L)
{
	static const TCHAR* T[] = { TEXT("the plough, bronze, and what can be remembered"), TEXT("mills, sails and printed books"), TEXT("steam and iron"), TEXT("engines, wires and lit streets"),
		TEXT("flight and wireless"), TEXT("all that the wheels will ask of them, and more") };
	return T[FMath::Clamp(L, 0, MaxLearning)];
}
const TCHAR* SlonkGlass::ConcordText(int32 C)
{
	static const TCHAR* T[] = { TEXT("at war from pole to pole"), TEXT("in armed camps"), TEXT("as rivals who trade"), TEXT("under treaties, and they keep them"), TEXT("under one council") };
	return T[FMath::Clamp(C, 0, MaxConcord)];
}
const TCHAR* SlonkGlass::AweText(int32 A)
{
	static const TCHAR* T[] = { TEXT("a ship, with people aboard her"), TEXT("a thing to be explained"), TEXT("a sign"), TEXT("a god") };
	return T[FMath::Clamp(A, 0, MaxAwe)];
}
const TCHAR* SlonkGlass::TemperText(EGlassTemper T)
{
	switch (T)
	{
	case EGlassTemper::Makers: return TEXT("They build whatever they learn, twice as far as it was meant to go, and then they turn it on the next valley. Left alone they do the same, slower. What they are told about peace they take to heart, and it holds; but it has to be told them again after every new thing.");
	case EGlassTemper::Keepers: return TEXT("They take a thing exactly as it is given and keep it for ever, and left alone they do not change at all. But send them the same thing twice running and they take it for a copy of the first.");
	case EGlassTemper::Rivals: return TEXT("There are two great houses, and everything belongs to one or the other. Whatever they are given they turn on each other, and left alone they quarrel. In armed camps they learn faster than anyone could teach them. They will not hear of peace until they are down to that; and then they hear it all at once.");
	default: return TEXT("They are waiting. While they think the ship is a sign or a god they do nothing for themselves: what is sent they sing, and what they had they let go. Told plainly what she is, they work. But everything new they learn from her sets them wondering again, and she must keep telling them.");
	}
}
const TCHAR* SlonkGlass::SendText(EGlassSend Send)
{
	switch (Send)
	{
	case EGlassSend::Sums: return TEXT("sums sent");
	case EGlassSend::Law: return TEXT("other worlds' peace sent");
	case EGlassSend::Name: return TEXT("told what the ship is");
	case EGlassSend::Tell: return TEXT("told of the wheels");
	case EGlassSend::Lamp: return TEXT("the lamp fed");
	default: return TEXT("nothing sent");
	}
}

void SlonkGlass::Keep(const FGlassState& S, TArray<int32>& Out) { Out = { S.Learning, S.Concord, S.Awe, S.bTold ? 1 : 0, (int32)S.Last, S.Centuries, S.Wars }; }

FGlassState SlonkGlass::Taken(const TArray<int32>& In)
{
	FGlassState S;
	if (In.Num() < 7) { return S; }
	S.Learning = FMath::Clamp(In[0], 0, MaxLearning); S.Concord = FMath::Clamp(In[1], 0, MaxConcord); S.Awe = FMath::Clamp(In[2], 0, MaxAwe);
	S.bTold = In[3] != 0; S.Last = (EGlassSend)FMath::Clamp(In[4], 0, (int32)EGlassSend::Lamp); S.Centuries = FMath::Max(In[5], 0); S.Wars = FMath::Max(In[6], 0);
	return S;
}

EGlassTurn SlonkGlass::LeftAlone(EGlassTemper T, FGlassState S, int32 Hours, int32& OutAfter)
{
	for (OutAfter = 1; OutAfter <= Hours; ++OutAfter)
	{
		const EGlassTurn Turn = Century(T, S, EGlassSend::Quiet, true);
		if (Turn != EGlassTurn::On && Turn != EGlassTurn::War) { return Turn; }
	}
	OutAfter = FMath::Max(Hours, 0);
	return EGlassTurn::On;
}

// ---- its body ----

static TAutoConsoleVariable<float> CVarGlassRadiance(TEXT("slonk.Glass.Radiance"), 10.f, TEXT("The radiance of white ground under the lamp of a world under glass (a cloud in full sun is about 7)"));
static TAutoConsoleVariable<FString> CVarGlassLook(TEXT("slonk.Glass.Look"), TEXT(""), TEXT("Dev: a world under glass drawn as this, whatever the mission has it: learning,concord,awe,lamp,year,fire,opened,cracks (as many as are given)"));

AGlassWorld::AGlassWorld()
{
	// (After the ship has moved this frame, while it is still being placed from her: as a leviathan is.)
	PrimaryActorTick.TickGroup = TG_DuringPhysics;
	Radius = (float)RadiusCm; TumbleRate = FRotator::ZeroRotator;
	MaxHealth = BreakDamage; Health = BreakDamage;
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetCastShadow(false);
	Body->bAffectDistanceFieldLighting = false;
	Wall = CreateDefaultSubobject<USphereComponent>(TEXT("Wall"));
	Wall->SetupAttachment(Body);
	Wall->SetUsingAbsoluteScale(true);
	Wall->InitSphereRadius((float)WallCm);
	Wall->SetCollisionObjectType(ECC_WorldDynamic);
	Wall->SetCollisionResponseToAllChannels(ECR_Block);
	Wall->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Wall->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Wall->SetGenerateOverlapEvents(false);
}

AGlassWorld* AGlassWorld::Spawn(UWorld* W, AStarshipPawn* InShip, const FString& Name, int32 InMissionId, int32 Secret)
{
	if (!W || !InShip) { return nullptr; }
	const FVector Ahead = InShip->GetActorForwardVector(), Side = InShip->GetActorRightVector(), Up = InShip->GetActorUpVector();
	// Off the bow, to starboard, and far enough round that her course goes by it; or whichever way there is room for it,
	// where there is a world, a star or a road's mouth that way.
	FVector Off = FVector::ZeroVector;
	for (const FVector& Way : { Ahead + 0.46 * Side + 0.04 * Up, Ahead - 0.8 * Side, Side, -Side, Up, -Up, -Ahead })
	{
		const FVector Try = Way.GetSafeNormal() * OffCm, Where = InShip->GetActorLocation() + Try;
		bool bRoom = true;
		for (TActorIterator<APlanetBody> It(W); It && bRoom; ++It) { bRoom = FVector::Dist(It->GetActorLocation(), Where) > It->GetRadiusCm() * 1.05 + 1.5 * RadiusCm; }
		for (TActorIterator<ASpaceStation> It(W); It && bRoom; ++It) { bRoom = FVector::Dist(It->GetActorLocation(), Where) > 1.5 * RadiusCm; }
		for (TActorIterator<AStarBody> It(W); It && bRoom; ++It) { bRoom = FVector::Dist(It->GetActorLocation(), Where) > It->GetRadiusCm() * (It->bBlackHole ? 1.2 * It->DiskOuterRs : 1.05) + 1.5 * RadiusCm; }
		for (TActorIterator<AWormholeMouth> It(W); It && bRoom; ++It) { bRoom = FVector::Dist(It->GetActorLocation(), Where) > It->RhoCm * It->LensRadiusRho + 1.5 * RadiusCm; }
		for (TActorIterator<AGlassWorld> It(W); It && bRoom; ++It) { bRoom = FVector::Dist(It->GetActorLocation(), Where) > 3.0 * RadiusCm; }
		if (bRoom) { Off = Try; break; }
	}
	if (Off.IsZero()) { return nullptr; }   // (asked again as the ship moves on)
	// Its axis leans, and lies across the line of sight, so that both its poles' snows are seen come and go; and its own +X
	// is to the ship, wherever there was room for it (the fires they light under her are drawn there).
	const FTransform At(FRotationMatrix::MakeFromXZ(-Off.GetSafeNormal(), (Up + 0.28 * Side - 0.15 * Ahead).GetSafeNormal()).ToQuat(), InShip->GetActorLocation() + Off);
	AGlassWorld* A = W->SpawnActorDeferred<AGlassWorld>(AGlassWorld::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!A) { return nullptr; }
	A->DisplayName = Name; A->MissionId = InMissionId; A->Ship = InShip; A->Off = Off; A->Seed = Secret;
	A->FinishSpawning(At);
	if (UFloatingOriginComponent* Origin = ASlonkGameMode::FindFloatingOrigin(W)) { A->AddTickPrerequisiteComponent(Origin); }
	UE_LOG(LogTemp, Log, TEXT("Glass world %s: off the bow at %.0f km, for mission %d"), *Name, OffCm / 1.0e5, InMissionId);
	return A;
}

AGlassWorld* AGlassWorld::FindByMission(UWorld* World, int32 InMissionId)
{
	if (!World) { return nullptr; }
	for (TActorIterator<AGlassWorld> It(World); It; ++It) { if (It->MissionId == InMissionId) { return *It; } }
	return nullptr;
}

void AGlassWorld::BeginPlay()
{
	const TObjectPtr<UStaticMesh> Sphere = Body->GetStaticMesh();
	Super::BeginPlay();   // (which gives a target a rock's shape: this one is a sphere, and its material draws it)
	Body->SetStaticMesh(Sphere);
	if (UMaterialInterface* M = SlonkMaterials::LoadOrFallback(TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(SlonkMaterials::GlassWorldPath)), TEXT("GlassWorld")))
	{
		Mat = UMaterialInstanceDynamic::Create(M, this);
		if (Mat) { Mat->SetScalarParameterValue(TEXT("Seed"), (float)(Seed % 977)); Body->SetMaterial(0, Mat); }
	}
	Year = (Seed % 97) / 97.f;
}

void AGlassWorld::Show(const FGlassState& S, float Lamp, bool bAtOnce)
{
	Want = FVector4f((float)S.Learning, (float)S.Concord, (float)S.Awe, FMath::Clamp(Lamp, 0.f, 1.f));
	if (bAtOnce) { Now = Want; }
}

void AGlassWorld::Burn() { Fire = 1.f; }

void AGlassWorld::LetBe() { bLetBe = true; Tags.Remove(TargetableTag); }

void AGlassWorld::Open(bool bBroken)
{
	bGone = true;
	if (bBroken) { Cracks = 1.f; }
	Tags.Remove(TargetableTag);
}

float AGlassWorld::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	// (Only the ship's own guns are the captain's choice: Leviathan.cpp.)
	const bool bHers = EventInstigator ? EventInstigator->IsPlayerController()
		: (Cast<AStarshipPawn>(DamageCauser) != nullptr || (DamageCauser && Cast<AStarshipPawn>(DamageCauser->GetOwner()) != nullptr));
	if (bGone || bLetBe || DamageAmount <= 0.f || !bHers) { return 0.f; }
	const float Applied = AActor::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	UMissionSubsystem* Ms = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMissionSubsystem>() : nullptr;
	if (!Ms || Applied <= 0.f) { return Applied; }
	if (!bStruck) { bStruck = true; Ms->GlassOutcome(MissionId, EGlassOutcome::Struck); }
	DamageTaken += Applied;
	Health = FMath::Max(MaxHealth - DamageTaken, 1.f);
	Cracks = FMath::Clamp(DamageTaken / BreakDamage, 0.f, 1.f) * 0.8f;
	if (DamageTaken >= BreakDamage) { Ms->GlassOutcome(MissionId, EGlassOutcome::Broken); }
	return Applied;
}

void AGlassWorld::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Age += DeltaTime;
	AStarshipPawn* S = Ship.Get();
	const UMissionSubsystem* Ms = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMissionSubsystem>() : nullptr;
	const FMission* M = Ms ? Ms->Find(MissionId) : nullptr;
	// It lies off her bow until she has come to rest by it (at impulse she crosses its whole width in a frame); from
	// then it stays where it is, and it is she who comes and goes. A ship that goes to warp first, or is done with it, does
	// not take it with her; nor one that will not stop.
	if (!bAnchored && S)
	{
		const double Speed = S->Movement ? S->Movement->Velocity.Size() : 0.0;
		const bool bGoing = (S->WarpDrive && S->WarpDrive->IsWarpEngaged()) || !M || !M->IsOpen();
		if (!bGoing) { SetActorLocation(S->GetActorLocation() + Off, false, nullptr, ETeleportType::TeleportPhysics); }
		if (bGoing || Speed < 5.0e5 || (Age > 30.f && S->Movement && S->Movement->Throttle != 0.0)) { bAnchored = true; UE_LOG(LogTemp, Log, TEXT("Glass world %s: at rest off it, %.0f km"), *DisplayName, FVector::Dist(GetActorLocation(), S->GetActorLocation()) / 1.0e5); }
	}
	// Left behind for good, it is gone from the world with its mission; and at once if the mission is struck off the board.
	if (!M || (!M->IsOpen() && (!S || !InReachOf(S->GetActorLocation())))) { Destroy(); return; }
	// (Its mission over, there is nothing more for the ship to do to it.)
	if (!M->IsOpen() && !bLetBe) { LetBe(); }
	// How they stand comes to what it is over a few seconds: a century of it going by.
	const float K = 1.f - FMath::Exp(-DeltaTime / 1.6f);
	Now = Now + (Want - Now) * K;
	Fire = FMath::Max(Fire - DeltaTime / 14.f, 0.f);
	Opened = FMath::Clamp(Opened + (bGone ? DeltaTime / 6.f : 0.f), 0.f, 1.f);
	// The year goes round in thirty-six seconds, until their time is the stars'.
	Year = FMath::Frac(Year + DeltaTime / SlonkGlass::YearSeconds * (1.f - Opened));
	if (!Mat) { return; }
	Mat->SetScalarParameterValue(TEXT("Radiance"), CVarGlassRadiance.GetValueOnGameThread());
	float Look[8] = { Now.X, Now.Y, Now.Z, Now.W, Year, Fire, Opened, Cracks };
	{
		TArray<FString> Given; CVarGlassLook.GetValueOnGameThread().ParseIntoArray(Given, TEXT(","));
		for (int32 k = 0; k < FMath::Min(Given.Num(), 8); ++k) { Look[k] = FCString::Atof(*Given[k]); }
	}
	static const TCHAR* Names[8] = { TEXT("Learning"), TEXT("Concord"), TEXT("Awe"), TEXT("Lamp"), TEXT("Year"), TEXT("Fire"), TEXT("Opened"), TEXT("Cracks") };
	for (int32 k = 0; k < 8; ++k) { Mat->SetScalarParameterValue(Names[k], Look[k]); }
}
