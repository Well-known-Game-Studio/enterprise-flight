// Slonk - tests of the helm in a station's harbour: in to a berth and out of it at every entrance, flown against the station's own walls;
// the moorings; impulse through the doors, by how well it goes; and what the officers and the crew make of that.
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "SlonkHelmStage.h"
#include "../CrewRoster.h"
#include "../DockPilot.h"
#include "../Orders.h"
#include "../Spacedock.h"
#include "../WarpDriveComponent.h"
#include "Engine/GameInstance.h"
#include "Components/DynamicMeshComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/CameraComponent.h"

namespace SlonkDockStage
{
	using namespace SlonkTest;
	using ERun = UDockPilotComponent::ERun;

	/** A Spacedock that lies as it likes, and the Enterprise somewhere about it. */
	struct FDockStage : FHelmStage
	{
		ASpaceStation* Station = nullptr;
		UDockPilotComponent* Pilot = nullptr;
		/** What her side has come nearest to the jambs of the doors by, in metres; the fastest that she was between them, m/s; how often she struck something. */
		double Room = 1.0e9, DoorSpeed = 0.0, MostTurn = 0.0; int32 Struck = 0;
		FDockStage(const TCHAR* Name, double SizeCm = 450000.0, const FRotator& Lies = FRotator(0.0, 25.0, 0.0), int32 Seed = 42, float Asked = 1.f) : FHelmStage(Name, Asked)
		{
			Station = World->SpawnActor<ASpaceStation>(FVector(3.0e6, -2.0e6, 1.0e6), Lies); Station->Seed = Seed; Station->SizeCm = (float)SizeCm; Station->Style = EStationStyle::Spacedock; Station->Rebuild();
			// (Her plating is made solid in the background, which in a world like this is never: without this there is nothing to run into.)
			TInlineComponentArray<UDynamicMeshComponent*> All(Station); for (UDynamicMeshComponent* C : All) { if (C->IsQueryCollisionEnabled() && C->bUseAsyncCooking) { C->bUseAsyncCooking = false; C->UpdateCollision(false); } }
			Pilot = Us->DockPilot; Put(0, FVector(3.0, 0.0, SlonkDock::Mid));
		}
		FVector At(int32 Port, const FVector& Q) const { return Station->GetActorTransform().TransformPosition(SlonkDock::LocalPoint(Port, Station->SizeCm, Q)); }
		FVector Q(int32 Port) const { return SlonkDock::Bearing(Port).UnrotateVector(Station->GetActorTransform().InverseTransformPosition(Us->GetActorLocation()) / Station->SizeCm); }
		void Put(int32 Port, const FVector& Where, bool bIn = true)
		{
			const FVector Out = Station->GetActorQuat().RotateVector(SlonkDock::Bearing(Port).Vector());
			Us->SetActorLocationAndRotation(At(Port, Where), FRotationMatrix::MakeFromXZ(bIn ? -Out : Out, Station->GetActorUpVector()).ToQuat()); Us->Movement->Velocity = FVector::ZeroVector;
		}
		/** The lens, when it is looked after: how often the station stood between it and her, how near it came, and how often it was nearer than half its arm. */
		bool bLens = false; int32 Lens = 0, Cut = 0, Short = 0; double Nearest = 1.0e9;
		void Look(float Dt)
		{
			Us->CamerasForTest(Dt); Us->ChaseArm->TickComponent(Dt, LEVELTICK_All, nullptr); if (!Us->Movement->Harbour.IsValid()) { return; }
			const FVector Eye = Us->ChaseCamera->GetComponentLocation(), Her = Us->GetActorLocation(); FHitResult H; FCollisionQueryParams P(NAME_None, false, Us); ++Lens;
			Cut += World->LineTraceSingleByChannel(H, Her, Eye, ECC_Pawn, P) && H.GetActor() == Station ? 1 : 0; const double Far = FVector::Dist(Eye, Her) * 0.01; Nearest = FMath::Min(Nearest, Far); Short += Far < Us->ShipLengthMeters ? 1 : 0;
		}
		void Step(float Dt = 1.f / 24.f)
		{
			Station->Tick(Dt); const FRotator Nose = Us->GetActorRotation(); Us->Movement->ImpactSpeed = 0.0; Frame(Dt); if (Us->Movement->ImpactSpeed > 0.0) { ++Struck; }
			if (bLens) { Look(Dt); }
			MostTurn = FMath::Max(MostTurn, FMath::RadiansToDegrees(Us->GetActorQuat().AngularDistance(Nose.Quaternion())) / Dt);
			for (int32 i = 0; i < SlonkDock::Ports; ++i)
			{
				const FVector P = Q(i); if (P.X < SlonkDock::MouthX || P.X > 0.43 || FMath::Abs(P.Y) > 0.1) { continue; }
				const FVector Across = Station->GetActorQuat().RotateVector(SlonkDock::Bearing(i).RotateVector(FVector::YAxisVector)); const double Yawed = FMath::Abs(FVector::DotProduct(Us->GetActorForwardVector(), Across));
				Room = FMath::Min(Room, (SlonkDock::MouthHalf - FMath::Abs(P.Y)) * Station->SizeCm * 0.01 - Us->ShipLengthMeters * 0.5 * Yawed - Us->ShipWidthMeters * 0.5 * FMath::Sqrt(1.0 - Yawed * Yawed));
				DoorSpeed = FMath::Max(DoorSpeed, Us->Movement->GetSpeed() * 0.01);
			}
		}
		/** So long as the helm is about it: the seconds that it took, or -1 when it took more than that. */
		float Go(float Most = 500.f) { float T = 0.f; while (Pilot->IsBusy() && T < Most) { Step(); T += 1.f / 24.f; } return Pilot->IsBusy() ? -1.f : T; }
		void Wait(float T) { for (float t = 0.f; t < T; t += 1.f / 24.f) { Step(); } }
		FString Where() const { int32 B = 0; for (int32 i = 1; i < SlonkDock::Ports; ++i) { if (Q(i).X > Q(B).X) { B = i; } } const FVector P = Q(B); return FString::Printf(TEXT("bay %d, %.4f %.4f %.4f"), B + 1, P.X, P.Y, P.Z - SlonkDock::Mid); }
		FString Last() const { const TArray<FBridgeLogEntry>& L = Us->Systems->GetLog(); return L.Num() ? L.Last().Speaker + TEXT(": ") + L.Last().Text : FString(); }
		bool Heard(const TCHAR* Text) const { return Us->Systems->GetLog().ContainsByPredicate([&](const FBridgeLogEntry& L) { return L.Text.Contains(Text); }); }
	};

	/** ...and a crew for her. */
	struct FCrewed
	{
		UGameInstance* Outer = nullptr; UCrewRosterSubsystem* R = nullptr;
		FCrewed(AStarshipPawn* Us, int32 Seed = 7)
		{
			Outer = NewObject<UGameInstance>(GetTransientPackage()); Outer->AddToRoot(); R = NewObject<UCrewRosterSubsystem>(Outer); R->AddToRoot(); R->InitForTest(Seed); if (Us) { Us->Systems->UseRosterForTest(R); }
		}
		~FCrewed() { R->RemoveFromRoot(); Outer->RemoveFromRoot(); }
		/** An officer of one kind: everything in the middle but what is said. */
		static void Make(FCrewMember& M, float Discipline, float Courage, float Trust, float Stress, float Skill)
		{
			M.Condition = ECrewCondition::Fit; M.Activity = ECrewActivity::OnWatch; M.Facets.Init(50.f, (int32)ECrewFacet::Count); M.Facets[(int32)ECrewFacet::Discipline] = Discipline; M.Facets[(int32)ECrewFacet::Courage] = Courage; M.Traits.Reset(); M.Memories.Reset();
			M.Trust = Trust; M.Stress = Stress; M.Skills[(int32)ECrewSkill::Helm] = Skill;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkDockPilotRoundTest, "Slonk.Vessel.DockPilot.InAndOut", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkDockPilotRoundTest::RunTest(const FString&)
{
	using namespace SlonkDockStage;
	struct FLies { double Size; FRotator As; int32 Seed; };
	for (const FLies& L : { FLies{ 450000.0, FRotator(0.0, 25.0, 0.0), 42 }, FLies{ 650000.0, FRotator(14.0, -110.0, 9.0), 7 } })
	{
		FDockStage K(TEXT("SlonkDockPilotRound"), L.Size, L.As, L.Seed);
		// There are walls: put to one and sent at it, she strikes it.
		for (const FVector& From : { FVector(SlonkDock::BerthX, SlonkDock::BerthY, SlonkDock::Mid), FVector(SlonkDock::TransferX, 0.0, SlonkDock::Mid), FVector(0.9, 0.2, SlonkDock::Mid) })
		{
			K.Struck = 0; K.Put(0, From); if (From.Y == 0.0) { K.Us->AddActorWorldRotation(FRotator(0.0, 90.0, 0.0)); } K.Us->Movement->SetThrottle(0.2); K.Wait(15.f); TestTrue(FString::Printf(TEXT("There is a wall ahead of %.2f, %.2f (she came to %s)"), From.X, From.Y, *K.Where()), K.Struck > 0); K.Us->Movement->SetThrottle(0.0);
		}
		for (int32 Port = 0; Port < SlonkDock::Ports; ++Port)
		{
			const FString Of = FString::Printf(TEXT("%.0f m, bay %d: "), L.Size * 0.01, Port + 1);
			K.Us->HullIntegrity = 100.f; K.Struck = 0; K.Room = 1.0e9; K.MostTurn = 0.0; K.Put(Port, FVector(2.4, 0.4, SlonkDock::Mid + 0.3), Port != 1); K.Wait(20.f * Port + 1.f);
			FString Reply; TestEqual(Of + TEXT("nothing against it"), K.Pilot->WhyNotIn(K.Station), FString()); TestTrue(Of + TEXT("in, aye"), K.Pilot->TakeIn(*K.Station, Reply));
			const float In = K.Go(); const FString There = K.Where();
			TestTrue(Of + TEXT("moored"), In > 0.f && K.Pilot->IsMoored()); TestTrue(Of + TEXT("in a berth"), (K.Q(Port) - SlonkDock::Berth(K.Pilot->GetSide())).Size() < 0.006); TestEqual(Of + TEXT("struck nothing on the way in"), K.Struck, 0);
			K.Wait(20.f); TestEqual(Of + TEXT("the doors are shut behind her"), K.Station->DoorsOf(Port), 0.0); TestEqual(Of + TEXT("and she lies still"), K.Where(), There);
			K.Station->SpinDegPerSec = 0.4f; TestTrue(Of + TEXT("out, aye"), K.Pilot->TakeOut(Reply)); const float Out = K.Go();
			TestTrue(Of + TEXT("clear of it"), Out > 0.f && K.Q(Port).X > 1.25); TestEqual(Of + TEXT("struck nothing on the way out"), K.Struck, 0);
			AddInfo(FString::Printf(TEXT("%sin %.0f s (%s), out %.0f s, nearest the doors %.0f m, turning at most %.0f deg/s"), *Of, In, *There, Out, K.Room, K.MostTurn));
			TestTrue(Of + TEXT("in the middle of the doors"), K.Room > 70.0); TestTrue(Of + TEXT("without being thrown about"), K.MostTurn < 24.0); TestTrue(Of + TEXT("in a time that one can watch"), Out < 130.f && In < 300.f);
			K.Wait(10.f); TestTrue(Of + TEXT("and at rest there"), K.Us->Movement->GetSpeed() < 100.0);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkDockPilotGaugeTest, "Slonk.Vessel.DockPilot.Gauge", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkDockPilotGaugeTest::RunTest(const FString&)
{
	using namespace SlonkDockStage;
	for (const double Size : { 450000.0, 650000.0 })
	{
		// What the helm takes for granted of the place is what there is.
		FDockStage K(TEXT("SlonkDockPilotGauge"), Size); K.Put(1, FVector(0.8, 0.0, SlonkDock::Mid)); K.Wait(15.f); K.Us->SetActorLocation(FVector(9.0e8, 0.0, 0.0)); TestEqual(TEXT("The doors are open"), K.Station->DoorsOf(1), 1.0);
		auto Free = [&](const FVector& From, const FVector& Dir, double Most) { double Least = Most; for (double Z = -0.012; Z < 0.0121; Z += 0.003) { FHitResult H; if (K.World->LineTraceSingleByChannel(H, K.At(1, From + FVector(0.0, 0.0, Z)), K.At(1, From + FVector(0.0, 0.0, Z) + Dir * Most), ECC_Pawn)) { Least = FMath::Min(Least, H.Distance / Size); } } return Least; };
		double Narrow = 1.0; for (double X = SlonkDock::MouthX + 0.001; X < 0.6; X += 0.002) { for (const double Way : { -1.0, 1.0 }) { Narrow = FMath::Min(Narrow, Free(FVector(X, 0.0, SlonkDock::Mid), FVector(0.0, Way, 0.0), 0.2)); } }
		double In = 0.0, Out = 1.0; for (double Y = -0.084; Y < 0.0841; Y += 0.004) { In = FMath::Max(In, SlonkDock::ApronX - Free(FVector(SlonkDock::ApronX, Y, SlonkDock::Mid), FVector(-1.0, 0.0, 0.0), 0.2)); Out = FMath::Min(Out, SlonkDock::ApronX + Free(FVector(SlonkDock::ApronX, Y, SlonkDock::Mid), FVector(1.0, 0.0, 0.0), 0.2)); }
		AddInfo(FString::Printf(TEXT("%.0f m: the mouth is %.4f to a side, the apron free from %.4f to %.4f"), Size * 0.01, Narrow, In, Out));
		TestEqual(TEXT("The mouth is as narrow as that"), Narrow, SlonkDock::MouthHalf, 0.0004); TestEqual(TEXT("The cradles end there"), In, SlonkDock::CradleEnd, 0.001); TestEqual(TEXT("and the wall begins there"), Out, SlonkDock::MouthX, 0.001); TestEqual(TEXT("She crosses in the middle of it"), SlonkDock::ApronX, (In + Out) * 0.5, 0.002);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkDockPilotRoundItTest, "Slonk.Vessel.DockPilot.FromAnywhere", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkDockPilotRoundItTest::RunTest(const FString&)
{
	using namespace SlonkDockStage;
	// From wherever she lies about it, over it and under it and close in between two entrances, round to one and in: and never through it.
	FDockStage K(TEXT("SlonkDockPilotAbout"), 450000.0, FRotator(-11.0, 70.0, 6.0)); FRandomStream Rng(11);
	for (int32 n = 0; n < 12; ++n)
	{
		const double Az = Rng.FRandRange(0.f, 360.f), R = n < 4 ? 0.85 : Rng.FRandRange(1.f, 6.f), Z = n < 4 ? SlonkDock::Mid : n == 4 ? 1.6 : n == 5 ? -1.6 : Rng.FRandRange(-1.5f, 2.f); const FVector Flat = FRotator(0.0, n < 4 ? 60.0 + 30.0 * n : Az, 0.0).RotateVector(FVector(n == 4 || n == 5 ? 0.05 : R, 0.0, 0.0));
		K.Us->HullIntegrity = 100.f; K.Struck = 0; K.Us->Movement->Velocity = FVector::ZeroVector; K.Us->SetActorLocationAndRotation(K.Station->GetActorTransform().TransformPosition(FVector(Flat.X, Flat.Y, Z) * K.Station->SizeCm), FRotator(Rng.FRandRange(-60.f, 60.f), Rng.FRandRange(0.f, 360.f), 0.0));
		K.Wait(1.f); FString Reply;
		// (Half of them with way on her, whichever way: toward it as well.)
		const double Fast = n < 6 || n % 2 == 0 ? 0.0 : FMath::Min(3.0e5, 0.5 * (R - 0.8) * K.Station->SizeCm); if (Fast > 0.0) { const FVector To = (K.Station->GetActorLocation() - K.Us->GetActorLocation()).GetSafeNormal(); K.Us->Movement->Velocity = (n == 9 ? To : (To + Rng.VRand()).GetSafeNormal()) * Fast; }
		const FString From = FString::Printf(TEXT("From %.2f %.2f %.2f at %.1f km/s: "), Flat.X, Flat.Y, Z, Fast * 1.0e-5); K.Pilot->TakeIn(*K.Station, Reply); const float T = K.Go(700.f);
		TestTrue(From + TEXT("moored"), T > 0.f && K.Pilot->IsMoored()); TestEqual(From + TEXT("struck nothing"), K.Struck, 0); AddInfo(FString::Printf(TEXT("%s%.0f s, %s"), *From, T, *K.Where()));
		if (!K.Pilot->IsMoored()) { K.Pilot->Belay(); }
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkDockPilotLensTest, "Slonk.Vessel.DockPilot.Lens", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkDockPilotLensTest::RunTest(const FString&)
{
	using namespace SlonkDockStage;
	// From the chase camera she is seen all the way: no wall of the station comes between it and her, in neither size of station, at no berth.
	for (const double Size : { 450000.0, 650000.0 })
	{
		FDockStage K(TEXT("SlonkDockPilotLens"), Size); K.bLens = true; FString Reply;
		for (int32 n = 0; n < 4; ++n)
		{
			K.Lens = K.Cut = K.Short = 0; K.Nearest = 1.0e9; K.Put(n % 3, FVector(1.0, 0.0, SlonkDock::Mid)); K.Wait(1.f); if (n == 2) { K.Wait(40.f); } K.Pilot->TakeIn(*K.Station, Reply); K.Go(300.f); K.Wait(8.f); TestTrue(TEXT("Moored"), K.Pilot->IsMoored()); K.Pilot->TakeOut(Reply); K.Go(300.f);
			AddInfo(FString::Printf(TEXT("LENS %.0f m, %s side %d: of %d frames %d cut off, %d nearer than her length; nearest %.0f m"), Size * 0.01, *K.Where(), K.Pilot->GetSide(), K.Lens, K.Cut, K.Short, K.Nearest));
			TestTrue(TEXT("Hardly ever is anything between"), K.Cut <= K.Lens / 100); TestTrue(TEXT("nor is it pressed close to her"), K.Short <= K.Lens / 20);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkDockPilotTrafficTest, "Slonk.Vessel.DockPilot.Traffic", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkDockPilotTrafficTest::RunTest(const FString&)
{
	using namespace SlonkDockStage;
	// The bay's own vessel goes out, comes about and goes in again, a hundred seconds to the round: at whatever point of it we come or go, we and she never touch.
	for (const double Share : { 0.0, 1.0 })
	{
		FDockStage K(TEXT("SlonkDockPilotTraffic")); FString Reply; double MostIn = 0.0, MostOut = 0.0;
		for (int32 n = 0; n < 18; ++n)
		{
			const FString Of = FString::Printf(TEXT("%s, %d: "), Share > 0.0 ? TEXT("on impulse") : TEXT("on thrusters"), n); K.Struck = 0; K.Us->HullIntegrity = 100.f; K.Us->Movement->SetThrottle(0.0);
			K.Put(n % 3, FVector(1.32, n % 2 ? 0.3 : -0.3, SlonkDock::Mid)); K.Wait(1.f + 6.f * n); K.Pilot->TakeIn(*K.Station, Reply); const float In = K.Go(300.f); TestTrue(Of + TEXT("in"), In > 0.f && K.Pilot->IsMoored()); TestEqual(Of + TEXT("nothing struck on the way in"), K.Struck, 0);
			double Near = 1.0e9; for (float T = 0.f; T < 6.f * n + 0.1f; T += 1.f / 24.f) { K.Step(); Near = FMath::Min(Near, FVector::Dist(K.Station->ServiceVessel(K.Pilot->GetPort())->GetComponentLocation(), K.Us->GetActorLocation()) * 0.01); } TestTrue(Of + TEXT("and she leaves us room in the berth"), Near > 200.0); K.Pilot->MarginForTest = 40.f; if (Share > 0.0) { K.Pilot->AskImpulse(Share, Reply); } else { K.Pilot->TakeOut(Reply); }
			const float Out = K.Go(300.f); TestTrue(Of + TEXT("out"), Out > 0.f); TestEqual(Of + TEXT("nothing struck on the way out"), K.Struck, 0); MostIn = FMath::Max(MostIn, (double)In); MostOut = FMath::Max(MostOut, (double)Out);
		}
		AddInfo(FString::Printf(TEXT("TRAFFIC %.1f: in at most %.0f s, out at most %.0f s"), Share, MostIn, MostOut));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkDockPilotMooredTest, "Slonk.Vessel.DockPilot.Moorings", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkDockPilotMooredTest::RunTest(const FString&)
{
	using namespace SlonkDockStage; using SlonkOrders::FOrder;
	FDockStage K(TEXT("SlonkDockPilotMoored")); AStarshipPawn& Us = *K.Us; UStarshipMovementComponent& M = *Us.Movement; FString Reply; K.Wait(1.f);
	TestTrue(TEXT("Given a berth"), K.Pilot->BeginIn(*K.Station)); K.Wait(12.f); const int32 Bay = K.Pilot->GetPort(); const FVector At = K.Q(Bay);
	TestTrue(TEXT("In it, moored"), K.Pilot->IsMoored() && (At - SlonkDock::Berth(K.Pilot->GetSide())).Size() < 0.001); TestTrue(TEXT("In harbour"), M.Harbour == K.Station);
	K.Wait(10.f); TestEqual(TEXT("Behind shut doors"), K.Station->DoorsOf(Bay), 0.0);
	// A day in the life of a berth: the bay's own vessel comes and goes at its side, and keeps to that.
	double Least = 1.0e9; for (float T = 0.f; T < 150.f; T += 1.f / 24.f) { K.Step(); if (const USceneComponent* C = K.Station->ServiceVessel(Bay)) { Least = FMath::Min(Least, FVector::Dist(C->GetComponentLocation(), Us.GetActorLocation()) * 0.01); } } AddInfo(FString::Printf(TEXT("The bay's vessel came within %.0f m of her"), Least)); TestTrue(TEXT("and keeps to its own side"), Least > 200.0 && Least < 1.0e6); TestTrue(TEXT("Left as she lies"), K.Pilot->IsMoored() && K.Struck == 0 && K.Q(Bay).Equals(At, 1.0e-6));
	// Nothing that is done at the helm moves her, and the helm says why.
	M.SetThrottle(1.0); M.SetSteeringInput(1.f, 1.f, 1.f); M.SetThrusterInput(FVector(1.0, 1.0, 0.0)); M.SetVerticalInput(1.f); K.Wait(3.f); TestTrue(TEXT("She does not move"), K.Q(Bay).Equals(At, 1.0e-6)); TestTrue(TEXT("and the helm says that she is moored"), K.Heard(TEXT("still moored"))); TestEqual(TEXT("The throttle is shut"), M.Throttle, 0.0);
	for (const TCHAR* Id : { TEXT("helm.about"), TEXT("helm.steady"), TEXT("helm.reverse"), TEXT("helm.faster"), TEXT("helm.warpon"), TEXT("orbit.hold") }) { TestFalse(*FString::Printf(TEXT("%s: not in a berth"), Id), SlonkOrders::Why(Us, FOrder(Id)).IsEmpty()); }
	TestTrue(TEXT("No warp from in here by any way"), [&] { Us.WarpDrive->EngageWarp(); return !Us.WarpDrive->IsWarpEngaged(); }());
	// Its list says how to leave, first.
	const TArray<FOrder> List = SlonkOrders::About(Us, K.Station); TestTrue(TEXT("The dock's list"), List.Num() > 3 && List[0].Is(TEXT("dock.out")) && List.ContainsByPredicate([](const FOrder& O) { return O.Is(TEXT("helm.impulse")); }) && !List.ContainsByPredicate([](const FOrder& O) { return O.Is(TEXT("dock.in")) || O.Is(TEXT("course.go")) || O.Is(TEXT("dock.junior")); }));
	// The moorings alone: then she is the captain's, and is not made fast again under their hands.
	TestTrue(TEXT("Cast off"), SlonkOrders::Give(Us, FOrder(TEXT("dock.clear")))); K.Wait(10.f); TestFalse(TEXT("Free, and left so"), K.Pilot->IsMoored()); for (int32 i = 0; i < 24 * 12; ++i) { M.SetThrusterInput(FVector(-0.15, 0.0, 0.0)); K.Step(); } TestTrue(TEXT("By hand out of the cradle"), K.Q(Bay).X > At.X + 0.03);
	// Brought back by hand and let lie, she is made fast.
	K.Put(Bay, FVector(At.X, At.Y, At.Z)); K.Wait(6.f); TestTrue(TEXT("Made fast again"), K.Pilot->IsMoored() && K.Heard(TEXT("Alongside")));
	// A hand on the stick takes her; what was begun is not gone on with.
	K.Pilot->TakeOut(Reply); K.Wait(12.f); TestTrue(TEXT("Under way"), K.Pilot->HasHelm() && M.GetSpeed() > 500.0); Us.HandOnHelm(FVector(0.0, 0.9, 0.0), 0.f, false); K.Step(); TestFalse(TEXT("Given up to the captain's hand"), K.Pilot->IsBusy()); TestTrue(TEXT("and that is said"), K.Heard(TEXT("She's yours")));
	K.Put(Bay, At); K.Pilot->TakeOut(Reply); K.Wait(5.f); M.SetThrottle(0.3); K.Step(); TestFalse(TEXT("And to the throttle"), K.Pilot->IsBusy()); TestEqual(TEXT("which stays where it was put"), M.Throttle, 0.3, 1.0e-6); M.SetThrottle(0.0);
	K.Put(Bay, At); K.Pilot->TakeOut(Reply); K.Wait(2.f); TestTrue(TEXT("Belay that"), SlonkOrders::Give(Us, FOrder(TEXT("helm.belay"))) && !K.Pilot->IsBusy()); K.Pilot->TakeOut(Reply); K.Wait(2.f); SlonkOrders::Give(Us, FOrder(TEXT("helm.stop"))); K.Wait(4.f); TestTrue(TEXT("All stop"), !K.Pilot->IsBusy() && M.GetSpeed() < 50.0);
	// Taken elsewhere by no hand of ours, she is not moored there.
	K.Put(Bay, At); K.Wait(6.f); TestTrue(TEXT("Moored once more"), K.Pilot->IsMoored()); Us.SetActorLocation(FVector(9.0e8, 0.0, 0.0)); K.Wait(1.f); TestFalse(TEXT("and not out there"), K.Pilot->IsMoored()); K.Wait(1.f); TestFalse(TEXT("No way out of nowhere"), K.Pilot->WhyNotOut().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkDockPilotCourseTest, "Slonk.Vessel.DockPilot.Course", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkDockPilotCourseTest::RunTest(const FString&)
{
	using namespace SlonkDockStage; using SlonkOrders::FOrder;
	FDockStage K(TEXT("SlonkDockPilotCourse")); AStarshipPawn& Us = *K.Us; AProceduralStarship* Haul = K.Add(EStarshipClass::Freighter, TEXT("Long Haul"), FVector(900.0, 300.0, 0.0)); K.Wait(1.f); K.Pilot->BeginIn(*K.Station); K.Wait(2.f);
	// A course from a berth: out first, and then for it.
	TestTrue(TEXT("Nothing against a course"), SlonkOrders::Why(Us, FOrder(TEXT("course.go"), Haul)).IsEmpty()); TestTrue(TEXT("Take us there"), SlonkOrders::Give(Us, FOrder(TEXT("course.go"), Haul)));
	TestTrue(TEXT("She is got out of the dock first"), Us.AutopilotState == 0 && K.Pilot->HasCourse() && K.Pilot->GetRun() == ERun::Out); TestTrue(TEXT("and that is said"), K.Last().Contains(TEXT("Out on thrusters")));
	const float T = K.Go(); TestTrue(TEXT("Out, and on her way"), T > 0.f && Us.AutopilotState != 0 && K.Struck == 0); K.Wait(10.f); TestTrue(TEXT("Further from it by and by"), K.Station->GetDistanceTo(&Us) > 2.0 * K.Station->SizeCm);
	// To dock from far off is a course first.
	Us.SetAutopilot(0, 0.0, 0.f); Us.Movement->SetThrottle(0.0); Us.SetActorLocation(K.Station->GetActorLocation() + FVector(1.2e8, 3.0e7, 0.0)); K.Wait(1.f); TestTrue(TEXT("Dock"), SlonkOrders::Give(Us, FOrder(TEXT("dock.in"), K.Station)));
	TestTrue(TEXT("By the autopilot, to begin with"), Us.AutopilotState != 0 && K.Pilot->IsBusy() && !K.Pilot->HasHelm()); const float In = K.Go(900.f); TestTrue(TEXT("and then in to a berth"), In > 0.f && K.Pilot->IsMoored() && K.Struck == 0); AddInfo(FString::Printf(TEXT("Out %.0f s; from 1200 km in %.0f s, %s"), T, In, *K.Where()));
	// Called off on the way there, it is called off.
	K.Put(0, FVector(3.0, 0.0, 0.5)); K.Wait(1.f); Us.SetActorLocation(K.Station->GetActorLocation() + FVector(1.2e8, 3.0e7, 0.0)); K.Wait(1.f); SlonkOrders::Give(Us, FOrder(TEXT("dock.in"), K.Station)); K.Wait(1.f); SlonkOrders::Give(Us, FOrder(TEXT("helm.stop"))); K.Wait(1.f); TestFalse(TEXT("All stop ends it"), K.Pilot->IsBusy());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkDockPilotImpulseTest, "Slonk.Vessel.DockPilot.Impulse", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkDockPilotImpulseTest::RunTest(const FString&)
{
	using namespace SlonkDockStage; using namespace SlonkDock;
	// However it goes she gets out, at the speed that was asked for, with the room that it leaves her, and strikes nothing that stops her.
	for (const double Size : { 450000.0, 650000.0 }) { for (const double Share : { 0.25, 1.0 }) { for (const float Margin : { 40.f, 0.f, -11.f, -40.f })
	{
		FDockStage K(TEXT("SlonkDockPilotImpulse"), Size, FRotator(8.0, 200.0, -5.0)); const FString Of = FString::Printf(TEXT("%.0f m, %.2f impulse, margin %.0f: "), Size * 0.01, Share, Margin); K.Wait(1.f); K.Pilot->BeginIn(*K.Station); K.Wait(1.f); K.Pilot->MarginForTest = Margin;
		FString Reply; TestTrue(Of + TEXT("aye"), K.Pilot->AskImpulse(Share, Reply)); TestTrue(Of + TEXT("by the officer there is"), K.Pilot->IsDashing());
		const int32 Bay = K.Pilot->GetPort(); float T = 0.f; double OutAt = -1.0; while (K.Pilot->IsBusy() && T < 300.f) { K.Step(1.f / 30.f); T += 1.f / 30.f; if (OutAt < 0.0 && K.Q(Bay).X > 1.26) { OutAt = T; } }
		AddInfo(FString::Printf(TEXT("%s%.0f s, %.0f m from the door at %.0f m/s, hull %.1f, turning at most %.0f deg/s; %s"), *Of, OutAt, K.Room, K.DoorSpeed, K.Us->HullIntegrity, K.MostTurn, *K.Where()));
		TestTrue(Of + TEXT("out"), OutAt > 0.0); TestTrue(Of + TEXT("far faster than on thrusters"), K.DoorSpeed > 400.0); TestTrue(Of + TEXT("not through the door"), K.Room > 0.5); TestTrue(Of + TEXT("on impulse out there"), K.Us->Movement->Throttle > Share * 0.95 && K.Us->Movement->GetSpeed() > 1.0e5);
		const EDoorRun Is = RunOf(Margin); if (Is == EDoorRun::Clean) { TestTrue(Of + TEXT("down the middle"), K.Room > 70.0); } else if (Is == EDoorRun::Close) { TestEqual(Of + TEXT("as near as that"), K.Room, RoomOf(Margin), 8.0); } else { TestTrue(Of + TEXT("touching it"), K.Room < 9.0); }
		TestEqual(Of + TEXT("the plating has it only when she touched"), K.Us->HullIntegrity < 99.9f, Is == EDoorRun::Scraped); TestTrue(Of + TEXT("and not for much"), K.Us->HullIntegrity > 94.f); TestEqual(Of + TEXT("and nothing stops her"), K.Struck, 0);
	} } }
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkDockPilotOfficerTest, "Slonk.Vessel.DockPilot.Officers", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkDockPilotOfficerTest::RunTest(const FString&)
{
	using namespace SlonkDockStage; using namespace SlonkDock; using SlonkOrders::FOrder;
	FDockStage K(TEXT("SlonkDockPilotOfficers")); AStarshipPawn& Us = *K.Us; FCrewed C(&Us); UCrewRosterSubsystem& R = *C.R; Us.Systems->TickComponent(0.05f, LEVELTICK_All, nullptr); K.Wait(1.f); K.Pilot->BeginIn(*K.Station); K.Wait(1.f);
	const FOfficer* O = Us.Systems->OfficerAt(EStation::Helm); FCrewMember* M = O ? R.FindMutable(O->RosterId) : nullptr; if (!TestNotNull(TEXT("Somebody at the helm"), M)) { return false; }
	const FOrder Impulse(TEXT("helm.impulse"), nullptr, 0.25); K.Pilot->MarginForTest = 30.f;
	// One who would follow the captain anywhere does it; one who goes by the book asks; one who believes in neither does not.
	FCrewed::Make(*M, 40.f, 80.f, 0.7f, 0.1f, 85.f); TestTrue(TEXT("Gladly"), TakesIt(*M, 0.25) == ETakes::Gladly); TestTrue(TEXT("Aye"), SlonkOrders::Give(Us, Impulse) && K.Pilot->IsDashing() && !K.Pilot->IsAsked()); AddInfo(K.Last()); SlonkOrders::Give(Us, FOrder(TEXT("helm.belay"))); TestFalse(TEXT("Belayed"), K.Pilot->IsBusy());
	FCrewed::Make(*M, 80.f, 45.f, 0.2f, 0.2f, 60.f); TestTrue(TEXT("Asks"), TakesIt(*M, 0.25) == ETakes::Asks); TestTrue(TEXT("Asked about"), SlonkOrders::Give(Us, Impulse) && K.Pilot->IsAsked() && !K.Pilot->IsDashing()); AddInfo(K.Last()); TestTrue(TEXT("By the book"), K.Last().Contains(TEXT("regulations")));
	// Heeded: on thrusters, and it is remembered.
	const float Was = M->Trust; TestTrue(TEXT("Thrusters, then"), SlonkOrders::Give(Us, FOrder(TEXT("dock.relent"))) && K.Pilot->GetRun() == ERun::Out && !K.Pilot->IsDashing()); TestTrue(TEXT("and the officer thinks the better of the captain"), M->Trust > Was); SlonkOrders::Give(Us, FOrder(TEXT("helm.belay")));
	// Not answered, nothing comes of it.
	SlonkOrders::Give(Us, Impulse); K.Wait(22.f); TestTrue(TEXT("Not answered: as we were"), !K.Pilot->IsAsked() && !K.Pilot->IsBusy()); TestFalse(TEXT("Which order?"), SlonkOrders::Why(Us, FOrder(TEXT("dock.insist"))).IsEmpty());
	TestFalse(TEXT("Nothing was asked: that is talk"), SlonkOrders::Hear(Us, TEXT("Do it"))); SlonkOrders::Give(Us, Impulse); TestTrue(TEXT("Asked, it is an answer"), K.Pilot->IsAsked() && SlonkOrders::Hear(Us, TEXT("Do it")) && K.Pilot->IsDashing()); SlonkOrders::Give(Us, FOrder(TEXT("helm.belay"))); K.Put(K.Pilot->GetPort(), SlonkDock::Berth(K.Pilot->GetSide())); K.Wait(5.f);
	// Ordered again in any way, it is done.
	SlonkOrders::Give(Us, Impulse); TestTrue(TEXT("You heard the order"), SlonkOrders::Give(Us, FOrder(TEXT("dock.insist"))) && K.Pilot->IsDashing()); SlonkOrders::Give(Us, FOrder(TEXT("helm.belay"))); SlonkOrders::Give(Us, Impulse); TestTrue(TEXT("Or given once more"), SlonkOrders::Give(Us, Impulse) && K.Pilot->IsDashing()); SlonkOrders::Give(Us, FOrder(TEXT("helm.belay")));
	// However the captain puts it, and whoever is called in it; and what is another order is not an answer to this one.
	SlonkOrders::Give(Us, Impulse); TestTrue(TEXT("The question stands"), K.Pilot->IsAsked());
	for (const FString& Said : { FString(TEXT("You heard the order")), FString(TEXT("You heard the order, Lieutenant")), TEXT("You heard me, Mr. ") + M->LastName, TEXT("Mr. ") + M->LastName + TEXT(", you heard the order"), FString(TEXT("You heard me, do it")), FString(TEXT("You heard me. Do it.")), FString(TEXT("That's an order")) })
	{
		TArray<FOrder> All; const bool bRead = SlonkOrders::ReadAll(Us, Said, All); TestTrue(*FString::Printf(TEXT("\"%s\" is an answer (%d)"), *Said, All.Num()), bRead && All.Num() == 1 && All[0].Is(TEXT("dock.insist")));
	}
	for (const TCHAR* Said : { TEXT("You heard me, one quarter impulse"), TEXT("Take us out on one quarter impulse, that's an order") }) { TArray<FOrder> All; const bool bRead = SlonkOrders::ReadAll(Us, Said, All); TestTrue(*FString::Printf(TEXT("\"%s\": once (%d)"), Said, All.Num()), bRead && All.Num() == 1 && All[0].Is(TEXT("helm.impulse")) && All[0].A == 0.25); }
	{ TArray<FOrder> All; TestTrue(TEXT("The shields, and nothing else"), SlonkOrders::ReadAll(Us, TEXT("Raise the shields, that's an order"), All) && All.Num() == 1 && !All[0].Is(TEXT("dock.insist"))); TestTrue(TEXT("Both"), SlonkOrders::ReadAll(Us, TEXT("Do it. Raise the shields."), All) && All.Num() == 2 && All[0].Is(TEXT("dock.insist"))); }
	SlonkOrders::Give(Us, FOrder(TEXT("helm.belay")));
	FCrewed::Make(*M, 90.f, 20.f, -0.5f, 0.6f, 60.f); TestTrue(TEXT("Refuses"), TakesIt(*M, 1.0) == ETakes::Refuses); TestFalse(TEXT("No"), SlonkOrders::Give(Us, FOrder(TEXT("helm.impulse"), nullptr, 1.0))); TestTrue(TEXT("and goes nowhere"), !K.Pilot->IsBusy() && !K.Pilot->IsAsked()); AddInfo(K.Last());
	// More is asked of them by more impulse, and by a run that went badly; less after one that went well.
	FCrewed::Make(*M, 60.f, 50.f, 0.2f, 0.2f, 60.f); const float D0 = DoubtOf(*M, 0.25); TestTrue(TEXT("More at full"), DoubtOf(*M, 1.0) > D0 + 0.1f); FCrewMemory Mem; Mem.Command = TEXT("DoorRun"); Mem.Weight = -0.18f; M->Memories.Add(Mem); TestTrue(TEXT("Once bitten"), DoubtOf(*M, 0.25) > D0 + 0.1f); M->Memories.Last().Weight = 0.15f; TestTrue(TEXT("Done it before"), DoubtOf(*M, 0.25) < D0 - 0.1f);
	// The junior: somebody else, who is given her, and takes her out.
	const FCrewMember* J = K.Pilot->Junior(); if (!TestTrue(TEXT("A junior officer"), J && J->Id != M->Id && !J->bHead && J->Department == ECrewDepartment::Helm)) { return false; } const int32 Id = J->Id; const float Trust = J->Trust, Skill = J->Skill(ECrewSkill::Helm);
	const FOrder Give(TEXT("dock.junior"), nullptr, Id + 1.0); TestTrue(TEXT("Named in the list"), SlonkOrders::Short(Us, Give).Contains(J->LastName) && SlonkOrders::About(Us, K.Station).ContainsByPredicate([&](const FOrder& X) { return X.Is(TEXT("dock.junior")) && X.A == Give.A; }));
	// Every line of that list may be said as it stands, and is the same order then.
	for (const FOrder& Its : SlonkOrders::About(Us, K.Station)) { if (!Its.Id.ToString().StartsWith(TEXT("dock."))) { continue; } const FString Line = SlonkOrders::Short(Us, Its); FOrder Back; const bool bRead = SlonkOrders::Read(Us, Line, Back); TestTrue(*FString::Printf(TEXT("\"%s\" is %s (%s, %.0f)"), *Line, *Its.Id.ToString(), *Back.Id.ToString(), Back.A), bRead && Back.Id == Its.Id && (Back.A == Its.A || Its.Of.IsValid())); }
	// By name, with a rank or without; and the one who has the helm anyway only takes her out.
	auto Reads = [&](const FString& Said, const TCHAR* As, double A) { FOrder Back; const bool bRead = SlonkOrders::Read(Us, Said, Back); TestTrue(*FString::Printf(TEXT("\"%s\": %s, %.0f"), *Said, *Back.Id.ToString(), Back.A), bRead && Back.Is(As) && Back.A == A); };
	Reads(FString::Printf(TEXT("Let Ensign %s take her out"), *J->LastName), TEXT("dock.junior"), Give.A); Reads(FString::Printf(TEXT("Have %s %s take us out of Spacedock"), *J->FirstName, *J->LastName), TEXT("dock.junior"), Give.A); Reads(FString::Printf(TEXT("Give Mr. %s the helm"), *J->LastName), TEXT("dock.junior"), Give.A); Reads(FString::Printf(TEXT("Let %s take her out"), *M->LastName), TEXT("dock.out"), 0.0);
	{ const FCrewMember* Doc = R.Head(ECrewDepartment::Medical); TArray<FOrder> All; SlonkOrders::ReadAll(Us, FString::Printf(TEXT("Let %s take her out"), *Doc->LastName), All); TestTrue(TEXT("No doctor at the helm"), All.Num() != 1 || !All[0].Is(TEXT("dock.junior")) || !SlonkOrders::Why(Us, All[0]).IsEmpty() || R.Find((int32)All[0].A - 1)->Department == ECrewDepartment::Helm); }
	K.Pilot->MarginForTest.Reset(); TestTrue(TEXT("You have the helm"), SlonkOrders::Give(Us, Give)); AddInfo(K.Last()); const float T = K.Go();
	TestTrue(TEXT("Out"), T > 0.f && K.Struck == 0 && K.Room > 30.0); J = R.Find(Id); AddInfo(FString::Printf(TEXT("%s, %.0f s, %.0f m from the door: trust %.3f to %.3f, skill %.1f to %.1f"), *J->Styled(), T, K.Room, Trust, J->Trust, Skill, J->Skill(ECrewSkill::Helm)));
	TestTrue(TEXT("and it is not forgotten"), J->Trust > Trust + 0.05f && J->Skill(ECrewSkill::Helm) > Skill && J->Memories.ContainsByPredicate([](const FCrewMemory& Its) { return Its.Command == TEXT("TookHerOut"); }));
	// Nobody gets better by the same doors twice in a day.
	const float Once = J->Trust; R.NoteTookHerOut(Id, true); TestEqual(TEXT("Once in a day"), R.Find(Id)->Trust, Once);
	TestTrue(TEXT("The next time it is somebody else's turn, or there is nobody else"), !K.Pilot->Junior() || K.Pilot->Junior()->Id != Id);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkDockPilotTurnsBackTest, "Slonk.Vessel.DockPilot.TurnsBack", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkDockPilotTurnsBackTest::RunTest(const FString&)
{
	using namespace SlonkDockStage; using SlonkOrders::FOrder;
	// On her way out, on thrusters or on impulse, and told to come in again: wherever that is, she lies in a berth in the end, and has touched nothing.
	for (const double Share : { 0.0, 0.25, 1.0 }) { for (const double X : { 0.25, 0.30, 0.33, 0.36, 0.40, 0.46, 0.55, 0.63, 0.80, 1.10 })
	{
		FDockStage K(TEXT("SlonkDockPilotTurnsBack"), 450000.0, FRotator(5.0, 40.0, 3.0)); const FString Of = FString::Printf(TEXT("Back from %.2f, %.2f impulse: "), X, Share); K.Wait(1.f); K.Pilot->BeginIn(*K.Station); K.Wait(1.f); K.Pilot->MarginForTest = 30.f;
		const int32 Bay = K.Pilot->GetPort(); FString Reply; if (Share > 0.0) { K.Pilot->AskImpulse(Share, Reply); } else { K.Pilot->TakeOut(Reply); }
		for (float T = 0.f; T < 200.f && K.Q(Bay).X < X; T += 1.f / 24.f) { K.Step(); } TestTrue(Of + TEXT("she is there"), K.Q(Bay).X >= X && K.Pilot->IsBusy());
		const double Was = K.Us->Movement->GetSpeed() * 0.01; TestTrue(Of + TEXT("back in"), SlonkOrders::Give(*K.Us, FOrder(TEXT("dock.in"), K.Station)) && K.Pilot->GetRun() == ERun::In); const float T = K.Go(400.f);
		AddInfo(FString::Printf(TEXT("%sfrom %.0f m/s, %.0f s, %.0f m from the door, %s"), *Of, Was, T, K.Room, *K.Where())); TestTrue(Of + TEXT("in a berth"), T > 0.f && K.Pilot->IsMoored()); TestEqual(Of + TEXT("nothing touched"), K.Struck, 0); TestTrue(Of + TEXT("nor the doors"), K.Room > 5.0);
	} }
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkDockPilotSecondThoughtsTest, "Slonk.Vessel.DockPilot.SecondThoughts", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkDockPilotSecondThoughtsTest::RunTest(const FString&)
{
	using namespace SlonkDockStage; using namespace SlonkDock; using SlonkOrders::FOrder;
	FDockStage K(TEXT("SlonkDockPilotSecondThoughts")); AStarshipPawn& Us = *K.Us; UStarshipMovementComponent& M = *Us.Movement; FString Reply; K.Wait(1.f); K.Pilot->BeginIn(*K.Station); K.Wait(1.f); const int32 Bay = K.Pilot->GetPort(); const FVector At = SlonkDock::Berth(K.Pilot->GetSide());
	auto To = [&](double X) { for (float T = 0.f; T < 200.f && K.Q(Bay).X < X; T += 1.f / 24.f) { K.Step(); } }; auto Back = [&] { K.Pilot->Belay(); K.Put(Bay, At); K.Wait(6.f); TestTrue(TEXT("In her berth again"), K.Pilot->IsMoored()); K.Struck = 0; }; const FOrder Belay(TEXT("helm.belay")), Quarter(TEXT("helm.impulse"), nullptr, 0.25);
	// Belayed in the middle of it, on impulse or on thrusters, she stops, and is not left to run on.
	for (const double Share : { 0.0, 0.25, 1.0 }) { K.Pilot->MarginForTest = 30.f; if (Share > 0.0) { K.Pilot->AskImpulse(Share, Reply); } else { K.Pilot->TakeOut(Reply); } To(0.36); const double Was = M.GetSpeed(); TestTrue(TEXT("Under way"), Was > 2000.0 && SlonkOrders::Give(Us, Belay)); TestTrue(TEXT("and that is what is said"), K.Last().Contains(TEXT("All stop"))); K.Wait(12.f); TestTrue(*FString::Printf(TEXT("From %.0f m/s, and twelve seconds later %.1f"), Was * 0.01, M.GetSpeed() * 0.01), M.GetSpeed() < 100.0 && M.Throttle == 0.0); TestEqual(TEXT("with nothing touched"), K.Struck, 0); Back(); }
	// How fast is the helm's own business in there.
	K.Pilot->TakeOut(Reply); K.Wait(8.f); for (const TCHAR* Id : { TEXT("helm.faster"), TEXT("helm.slower") }) { TestFalse(Id, SlonkOrders::Give(Us, FOrder(Id))); } TestTrue(TEXT("She goes on as she went"), K.Pilot->GetRun() == ERun::Out && K.Pilot->HasHelm()); Back();
	// "Ahead", and "slow ahead", are on thrusters; more than that has to be said.
	for (const TCHAR* What : { TEXT("Slow ahead"), TEXT("Dead slow ahead"), TEXT("Ahead"), TEXT("Thrusters ahead"), TEXT("Ahead on thrusters") }) { FOrder O; const bool bRead = SlonkOrders::Read(Us, What, O); TestTrue(*FString::Printf(TEXT("\"%s\" is no run on impulse (%s)"), What, *O.Id.ToString()), bRead && O.Is(TEXT("dock.relent"))); TestTrue(What, SlonkOrders::Give(Us, O) && K.Pilot->GetRun() == ERun::Out && !K.Pilot->IsDashing()); Back(); }
	{ FOrder O; TestTrue(TEXT("Ahead one quarter impulse"), SlonkOrders::Read(Us, TEXT("Ahead one quarter impulse"), O) && O.Is(TEXT("helm.impulse")) && O.A == 0.25); TestTrue(TEXT("Ahead full"), SlonkOrders::Read(Us, TEXT("Ahead full"), O) && O.Is(TEXT("helm.impulse")) && O.A == 1.0); }
	// Thrusters after all, while there is time for it; and not when she is on her way through.
	SlonkOrders::Give(Us, Quarter); K.Wait(6.f); TestTrue(TEXT("Away on it"), K.Pilot->IsDashing()); SlonkOrders::Give(Us, FOrder(TEXT("dock.relent"))); TestTrue(TEXT("On thrusters after all"), !K.Pilot->IsDashing() && K.Pilot->GetRun() == ERun::Out); { K.DoorSpeed = 0.0; const float T = K.Go(); TestTrue(*FString::Printf(TEXT("and out so (%.0f s, %.0f m/s)"), T, K.DoorSpeed), T > 0.f && K.DoorSpeed < 250.0 && K.Struck == 0); } Back();
	SlonkOrders::Give(Us, Quarter); To(0.36); SlonkOrders::Give(Us, FOrder(TEXT("dock.relent"))); TestTrue(TEXT("Too late"), K.Pilot->IsDashing() && K.Last().Contains(TEXT("Too late"))); Back();
	// Not with a wall ahead.
	K.Pilot->TakeOut(Reply); To(0.7); SlonkOrders::Give(Us, FOrder(TEXT("dock.in"), K.Station)); TestFalse(TEXT("No impulse on the way in"), SlonkOrders::Give(Us, Quarter)); TestTrue(TEXT("and she goes on in"), K.Pilot->GetRun() == ERun::In && SlonkOrders::Give(Us, FOrder(TEXT("dock.relent"))) && K.Pilot->GetRun() == ERun::In); { const float T = K.Go(); TestTrue(TEXT("to a berth"), T > 0.f && K.Pilot->IsMoored()); } Back();
	// Impulse, with her bow in the doors: when she is through them.
	K.Pilot->MarginForTest.Reset(); K.DoorSpeed = 0.0; K.Pilot->TakeOut(Reply); To(0.35); TestTrue(TEXT("In the doorway"), SlonkOrders::Give(Us, Quarter) && !K.Pilot->IsDashing() && K.Last().Contains(TEXT("clear of the doors"))); To(0.48); TestTrue(*FString::Printf(TEXT("Through them on thrusters (%.0f m/s)"), K.DoorSpeed), K.DoorSpeed < 250.0 && !K.Pilot->IsDashing()); To(0.56); TestTrue(TEXT("and then away"), K.Pilot->IsDashing()); K.Go(); K.Wait(6.f); TestTrue(TEXT("on a quarter"), M.Throttle > 0.24 && M.Throttle < 0.27 && K.Struck == 0); M.SetThrottle(0.0); M.Velocity = FVector::ZeroVector; Back();
	// Taken elsewhere, or left by her captain, she is not flown on.
	K.Pilot->TakeOut(Reply); To(0.26); Us.SetActorLocation(Us.GetActorLocation() + FVector(4.0e8, 0.0, 0.0)); K.Wait(0.5f); TestTrue(TEXT("Carried off: nothing is flown from there"), !K.Pilot->IsBusy() && M.Throttle == 0.0); Back();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkDockPilotFarTest, "Slonk.Vessel.DockPilot.FarAndNear", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkDockPilotFarTest::RunTest(const FString&)
{
	using namespace SlonkDockStage; using SlonkOrders::FOrder;
	FDockStage K(TEXT("SlonkDockPilotFar")); AStarshipPawn& Us = *K.Us; const FVector C = K.Station->GetActorLocation(), Aside = FVector(0.6, -0.8, 0.0); const double D = K.Station->SizeCm; AProceduralStarship* Haul = K.Add(EStarshipClass::Freighter, TEXT("Long Haul"), FVector(9000.0, 300.0, 0.0)); K.Wait(1.f);
	const FOrder In(TEXT("dock.in"), K.Station); auto From = [&](double Km) { Us.SetAutopilot(0, 0.0, 0.f); K.Pilot->Belay(); Us.Movement->SetThrottle(0.0); Us.Movement->Velocity = FVector::ZeroVector; Us.SetActorLocation(C + Aside * Km * 1.0e5); K.Step(); };
	// A leg at warp ends far off; there is another to fly then. (There is no warp in a world like this: she is put where it ends.)
	From(9.0e5); TestTrue(TEXT("Dock"), SlonkOrders::Give(Us, In) && K.Pilot->IsBusy()); K.Step(); TestEqual(TEXT("At warp, from so far"), Us.AutopilotState, 1); const double Stand = Us.GetAutopilotStandoff(); AddInfo(FString::Printf(TEXT("That leg ends %.0f km off"), Stand * 1.0e-5)); TestTrue(TEXT("It ends well short of the dock"), Stand > 20.0 * D);
	Us.SetActorLocation(C + Aside * Stand * 1.002); Us.AutopilotState = 0; K.Step(); K.Step(); TestTrue(TEXT("and then there is another"), K.Pilot->IsBusy() && Us.AutopilotState == 2); { const float T = K.Go(900.f); TestTrue(*FString::Printf(TEXT("and in to a berth (%.0f s, %s)"), T, *K.Where()), T > 0.f && K.Pilot->IsMoored() && K.Struck == 0); }
	// Called off on the way, it is called off, wherever that is.
	From(9.0e5); SlonkOrders::Give(Us, In); K.Step(); Us.SetActorLocation(C + Aside * Stand * 2.0); K.Step(); Us.SetAutopilot(0, 0.0, 0.f); K.Wait(1.f); TestTrue(TEXT("Called off"), !K.Pilot->IsBusy() && Us.AutopilotState == 0);
	// Bound for the dock, and then for somewhere else: it is for there, and she goes into no dock at the end of it.
	From(1200.0); SlonkOrders::Give(Us, In); K.Step(); TestTrue(TEXT("Bound for the dock"), K.Pilot->IsBusy() && Us.AutopilotState != 0); TestTrue(TEXT("Belay that, to the Long Haul"), SlonkOrders::Give(Us, FOrder(TEXT("course.go"), Haul))); K.Step(); TestTrue(TEXT("Not for the dock any more"), !K.Pilot->IsBusy() && Us.AutopilotState != 0);
	// "Take us in": the dock that is steered for, or one that is near, and not one at the other end of everywhere; and not with somebody at our throat.
	From(1200.0); K.Hud->NavTarget = nullptr; FOrder O; TestTrue(TEXT("Take us in"), SlonkOrders::Read(Us, TEXT("Take us in"), O) && O.Is(TEXT("dock.in")) && SlonkOrders::Why(Us, O).IsEmpty()); From(6.0e5); TestTrue(*SlonkOrders::Why(Us, O), SlonkOrders::Why(Us, O).Contains(K.Station->GetDisplayName())); K.Hud->NavTarget = K.Station; TestTrue(TEXT("Steered for, it is that one"), SlonkOrders::Why(Us, O).IsEmpty());
	// A course to what lies behind the station goes round the station.
	for (const int32 Bay : { 0, 1 })
	{
		const FVector Out = K.Station->GetActorQuat().RotateVector(SlonkDock::Bearing(Bay).Vector()); Haul->SetActorLocation(C - Out * 9.0e7); Haul->Velocity = FVector::ZeroVector; K.Hud->NavTarget = nullptr; From(20.0); K.Put(Bay, FVector(SlonkDock::ApronX, 0.0, SlonkDock::Mid), false); K.Wait(1.f); K.Struck = 0;
		TestTrue(TEXT("Take us to her"), SlonkOrders::Give(Us, FOrder(TEXT("course.go"), Haul)) && K.Pilot->HasCourse()); double Least = 1.0e9; float T = 0.f; bool bOut = false;
		while (T < 400.f && (K.Pilot->IsBusy() || (Us.AutopilotState != 0 && T < 400.f))) { K.Step(); T += 1.f / 24.f; const double R = FVector::Dist(Us.GetActorLocation(), C) / D; bOut |= R > 1.2; if (bOut) { Least = FMath::Min(Least, R); } }
		TestTrue(*FString::Printf(TEXT("She is there (%.0f s, %.0f km from her), and came no nearer to the middle of the station than %.2f of it"), T, FVector::Dist(Us.GetActorLocation(), Haul->GetActorLocation()) * 1.0e-5, Least), Us.AutopilotState == 0 && !K.Pilot->IsBusy() && Least > 1.0 && K.Struck == 0 && FVector::Dist(Us.GetActorLocation(), Haul->GetActorLocation()) < 2.0e7);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkDockPilotSameHandTest, "Slonk.Vessel.DockPilot.SameHand", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkDockPilotSameHandTest::RunTest(const FString&)
{
	using namespace SlonkDockStage; using namespace SlonkDock; using SlonkOrders::FOrder;
	FDockStage K(TEXT("SlonkDockPilotSameHand")); AStarshipPawn& Us = *K.Us; FCrewed C(&Us); UCrewRosterSubsystem& R = *C.R; Us.Systems->TickComponent(0.05f, LEVELTICK_All, nullptr); K.Wait(1.f); K.Pilot->BeginIn(*K.Station); K.Wait(1.f); const int32 Bay = K.Pilot->GetPort(); const FVector At = SlonkDock::Berth(K.Pilot->GetSide());
	const FOfficer* O = Us.Systems->OfficerAt(EStation::Helm); FCrewMember* M = O ? R.FindMutable(O->RosterId) : nullptr; if (!TestNotNull(TEXT("Somebody at the helm"), M)) { return false; } FCrewed::Make(*M, 40.f, 80.f, 0.7f, 0.1f, 70.f);
	auto Settled = [&](double Share) { K.Pilot->Belay(); K.Put(Bay, At); K.Wait(6.f); SlonkOrders::Give(Us, FOrder(TEXT("helm.impulse"), nullptr, Share)); K.Wait(3.f); return K.Pilot->GetMargin(); };
	// Belayed and ordered again is no second throw of the dice, and nothing is learnt by it.
	const float First = Settled(0.25), Skill = M->Skill(ECrewSkill::Helm); for (int32 i = 0; i < 4; ++i) { TestEqual(TEXT("As it was"), Settled(0.25), First); } TestEqual(TEXT("and no wiser"), M->Skill(ECrewSkill::Helm), Skill); TestEqual(TEXT("More asked of it, it is that much harder"), Settled(1.0), First - (DoorDifficulty(1.0) - DoorDifficulty(0.25)), 0.01f); TestEqual(TEXT("and no harder than that the next time"), Settled(0.25), First, 0.01f);
	// Asked about a quarter, and answered with full: that is another question, and one that may be refused.
	FCrewed::Make(*M, 90.f, 30.f, 0.05f, 0.3f, 60.f); K.Pilot->Belay(); K.Put(Bay, At); K.Wait(6.f); AddInfo(FString::Printf(TEXT("Doubt: %.2f at a quarter, %.2f at full"), DoubtOf(*M, 0.25), DoubtOf(*M, 1.0))); TestTrue(TEXT("Such a one"), TakesIt(*M, 0.25) == ETakes::Asks && TakesIt(*M, 1.0) == ETakes::Refuses);
	SlonkOrders::Give(Us, FOrder(TEXT("helm.impulse"), nullptr, 0.25)); TestTrue(TEXT("Asks"), K.Pilot->IsAsked()); SlonkOrders::Give(Us, FOrder(TEXT("helm.impulse"), nullptr, 1.0)); TestTrue(TEXT("Refuses"), !K.Pilot->IsBusy() && !K.Pilot->IsAsked());
	// "Take us out" is an answer to it as well; and who is asked is who has to do it.
	SlonkOrders::Give(Us, FOrder(TEXT("helm.impulse"), nullptr, 0.25)); TestTrue(TEXT("Take us out: on thrusters"), SlonkOrders::Give(Us, FOrder(TEXT("dock.out"))) && K.Pilot->GetRun() == ERun::Out && !K.Pilot->IsDashing() && !K.Pilot->IsAsked()); AddInfo(K.Last());
	// Past the doors there is nothing to give to anybody.
	for (float T = 0.f; T < 200.f && K.Q(Bay).X < 0.4; T += 1.f / 24.f) { K.Step(); } TestFalse(TEXT("The next time"), SlonkOrders::Why(Us, FOrder(TEXT("dock.junior"))).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkDockPilotOtherHandTest, "Slonk.Vessel.DockPilot.AnotherHand", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkDockPilotOtherHandTest::RunTest(const FString&)
{
	using namespace SlonkDockStage; using namespace SlonkDock; using SlonkOrders::FOrder;
	FDockStage K(TEXT("SlonkDockPilotAnotherHand")); AStarshipPawn& Us = *K.Us; FCrewed C(&Us); UCrewRosterSubsystem& R = *C.R; Us.Systems->TickComponent(0.05f, LEVELTICK_All, nullptr); AProceduralStarship* Haul = K.Add(EStarshipClass::Freighter, TEXT("Long Haul"), FVector(9000.0, 300.0, 0.0)); K.Wait(1.f); K.Pilot->BeginIn(*K.Station); K.Wait(1.f);
	const int32 Bay = K.Pilot->GetPort(); const FVector At = SlonkDock::Berth(K.Pilot->GetSide()); const FOfficer* O = Us.Systems->OfficerAt(EStation::Helm); FCrewMember* M = O ? R.FindMutable(O->RosterId) : nullptr; const FCrewMember* Young = K.Pilot->Junior(); if (!TestTrue(TEXT("Two for the helm"), M && Young)) { return false; }
	const int32 Own = M->Id, Other = Young->Id; FCrewed::Make(*M, 40.f, 80.f, 0.7f, 0.1f, 70.f); FCrewMember* J = R.FindMutable(Other);
	auto To = [&](double X) { for (float T = 0.f; T < 200.f && K.Q(Bay).X < X; T += 1.f / 24.f) { K.Step(); } }; auto Back = [&] { K.Pilot->Belay(); Us.SetAutopilot(0, 0.0, 0.f); Us.Movement->SetThrottle(0.0); K.Put(Bay, At); K.Wait(6.f); TestTrue(TEXT("In her berth again"), K.Pilot->IsMoored()); K.Struck = 0; };
	const FOrder Quarter(TEXT("helm.impulse"), nullptr, 0.25), Full(TEXT("helm.impulse"), nullptr, 1.0), Hers(TEXT("dock.junior"), nullptr, Other + 1.0);
	auto Runs = [&](int32 Id) { return R.Find(Id)->Memories.FilterByPredicate([](const FCrewMemory& Its) { return Its.Command == TEXT("TookHerOut"); }).Num(); };
	// On her way out, for somewhere: given to somebody else she is still for there.
	TestTrue(TEXT("Take us to her"), SlonkOrders::Give(Us, FOrder(TEXT("course.go"), Haul)) && K.Pilot->HasCourse()); K.Wait(5.f); TestTrue(*SlonkOrders::Why(Us, Hers), SlonkOrders::Give(Us, Hers)); AddInfo(K.Last()); TestTrue(TEXT("Another hand, and the same course"), K.Pilot->HasCourse() && K.Pilot->GetRun() == ERun::Out && K.Pilot->Helmsman()->Id == Other);
	{ float T = 0.f; while (T < 400.f && K.Pilot->IsBusy()) { K.Step(); T += 1.f / 24.f; } TestTrue(*FString::Printf(TEXT("and out, and on by it (%.0f s)"), T), Us.AutopilotState != 0 && K.Struck == 0); TestEqual(TEXT("which is remembered"), Runs(Other), 1); } Back();
	// On impulse: the one who is given her was not asked, and is.
	FCrewed::Make(*J, 80.f, 45.f, 0.3f, 0.2f, 60.f); AddInfo(FString::Printf(TEXT("Doubt: %.2f at a quarter, %.2f at full"), DoubtOf(*J, 0.25), DoubtOf(*J, 1.0))); TestTrue(TEXT("One who asks at either"), TakesIt(*J, 0.25) == ETakes::Asks && TakesIt(*J, 1.0) == ETakes::Asks); K.Pilot->MarginForTest = 30.f;
	TestTrue(TEXT("Gladly, by the one"), SlonkOrders::Give(Us, Quarter) && K.Pilot->IsDashing()); K.Wait(1.f); TestTrue(TEXT("Given to the other"), SlonkOrders::Give(Us, Hers) && !K.Pilot->IsDashing()); K.Wait(2.f); TestTrue(TEXT("who asks"), K.Pilot->IsAsked() && K.Pilot->Helmsman()->Id == Other); AddInfo(K.Last());
	// More than was asked about is another question; and the same again is an answer.
	TestTrue(TEXT("Full, then"), SlonkOrders::Give(Us, Full)); TestTrue(TEXT("is asked about as well"), K.Pilot->IsAsked() && !K.Pilot->IsDashing()); TestTrue(TEXT("and given again"), SlonkOrders::Give(Us, Full) && K.Pilot->IsDashing() && !K.Pilot->IsAsked()); { const float T = K.Go(); TestTrue(*FString::Printf(TEXT("Out (%.0f s, %.0f m/s)"), T, K.DoorSpeed), T > 0.f && K.DoorSpeed > 500.0 && K.Struck == 0); } Back();
	// Given on before anybody has answered: what was ordered is not lost, and nobody answers for the captain.
	TestTrue(TEXT("A quarter"), SlonkOrders::Give(Us, Quarter) && SlonkOrders::Give(Us, Hers) && K.Pilot->Helmsman()->Id == Other); K.Wait(0.5f); TestTrue(TEXT("To the first again"), SlonkOrders::Give(Us, FOrder(TEXT("dock.junior"), nullptr, Own + 1.0)) && K.Pilot->Helmsman()->Id == Own); K.Wait(2.5f); TestTrue(TEXT("who goes on it"), K.Pilot->IsDashing()); Back();
	FCrewed::Make(*M, 80.f, 45.f, 0.3f, 0.2f, 60.f); SlonkOrders::Give(Us, Quarter); TestTrue(TEXT("Asked about by the one"), K.Pilot->IsAsked()); SlonkOrders::Give(Us, Hers); TestFalse(TEXT("and given to the other"), K.Pilot->IsAsked()); K.Wait(2.f); TestTrue(TEXT("who has the same to ask"), K.Pilot->IsAsked() && K.Pilot->Helmsman()->Id == Other); FCrewed::Make(*M, 40.f, 80.f, 0.7f, 0.1f, 70.f); Back();
	SlonkOrders::Give(Us, Quarter); SlonkOrders::Give(Us, Hers); SlonkOrders::Give(Us, Full); TestTrue(TEXT("Asked about full"), K.Pilot->IsAsked()); K.Wait(3.f); TestTrue(TEXT("and it is the captain who is to answer"), K.Pilot->IsAsked() && !K.Pilot->IsDashing()); Back();
	// Whose own work it is, is not given her as if for the first time, and hands her back as they would to nobody.
	TestTrue(TEXT("To the junior"), SlonkOrders::Give(Us, Hers)); K.Wait(1.f); TestTrue(TEXT("and back"), SlonkOrders::Give(Us, FOrder(TEXT("dock.junior"), nullptr, Own + 1.0)) && K.Pilot->Helmsman()->Id == Own); K.Go(); TestEqual(TEXT("No first time for that one"), Runs(Own), 0); Back();
	TestTrue(TEXT("Nor from the berth"), K.Pilot->TakeOut(*MakeUnique<FString>(), true, Own) && K.Pilot->GetRun() == ERun::Out); K.Go(); TestEqual(TEXT("nor then"), Runs(Own), 0); Back(); K.Pilot->MarginForTest.Reset();
	// Settled once for each of them, and not again when they take turns.
	FCrewed::Make(*M, 40.f, 80.f, 0.7f, 0.1f, 70.f); FCrewed::Make(*J, 40.f, 80.f, 0.7f, 0.1f, 50.f); auto Settled = [&](bool bOther) { Back(); if (bOther) { SlonkOrders::Give(Us, Hers); } SlonkOrders::Give(Us, Quarter); K.Wait(3.f); TestEqual(TEXT("It is that one"), K.Pilot->Helmsman()->Id, bOther ? Other : Own); return K.Pilot->GetMargin(); };
	const float A = Settled(false), B = Settled(true); for (int32 i = 0; i < 3; ++i) { TestEqual(TEXT("The one, as it was"), Settled(false), A, 0.01f); TestEqual(TEXT("and the other"), Settled(true), B, 0.01f); } AddInfo(FString::Printf(TEXT("By %.1f, and by %.1f"), A, B)); Back();
	// A door that has been struck is known of, whatever the captain orders after it.
	for (const TCHAR* Then : { TEXT("helm.belay"), TEXT("dock.in"), TEXT("dock.relent") })
	{
		const bool bRelents = FString(Then) == TEXT("dock.relent"); FCrewed::Make(*M, 40.f, 80.f, 0.7f, 0.1f, 70.f); K.Pilot->MarginForTest = -30.f; const int32 Was = R.LatestDecision(); TestTrue(TEXT("Away"), SlonkOrders::Give(Us, Quarter) && K.Pilot->IsDashing()); To(bRelents ? 0.505 : 0.40); SlonkOrders::Give(Us, FOrder(Then)); K.Step();
		TestTrue(*FString::Printf(TEXT("%s: it is known of, once (%d)"), Then, R.LatestDecision() - Was), R.LatestDecision() == Was + 1); TestTrue(TEXT("and the station has seen it"), K.Heard(TEXT("struck my doors"))); if (bRelents) { TestFalse(TEXT("Through them, thrusters are thrusters"), K.Pilot->IsDashing()); K.Go(); TestEqual(TEXT("and it is still once"), R.LatestDecision(), Was + 1); } Back();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkDockPilotTwoDocksTest, "Slonk.Vessel.DockPilot.TwoDocks", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkDockPilotTwoDocksTest::RunTest(const FString&)
{
	using namespace SlonkDockStage; using SlonkOrders::FOrder;
	FDockStage K(TEXT("SlonkDockPilotTwoDocks")); AStarshipPawn& Us = *K.Us; UStarshipMovementComponent& M = *Us.Movement; const FVector C = K.Station->GetActorLocation(); const double D = K.Station->SizeCm; FString Reply;
	ASpaceStation* Two = K.World->SpawnActor<ASpaceStation>(C + FVector(0.6, -0.8, 0.0) * 8.0e7, FRotator::ZeroRotator); Two->Seed = 7; Two->SizeCm = (float)D; Two->Style = EStationStyle::Spacedock; Two->Rebuild();
	AProceduralStarship* Haul = K.Add(EStarshipClass::Freighter, TEXT("Long Haul"), FVector(9000.0, 300.0, 0.0)); K.Wait(1.f); K.Pilot->BeginIn(*K.Station); K.Wait(1.f); const int32 Bay = K.Pilot->GetPort();
	auto Runs = [&](const TFunctionRef<bool()>& While, float Most = 400.f) { float T = 0.f; while (T < Most && While()) { K.Step(); T += 1.f / 24.f; } return T; };
	// Bound for the other one and not out of this: "take us in" is back.
	K.Hud->NavTarget = Two; TestTrue(TEXT("Out"), K.Pilot->TakeOut(Reply)); Runs([&] { return K.Q(Bay).X < 0.3; }); FOrder O; TestTrue(TEXT("Take us in"), SlonkOrders::Read(Us, TEXT("Take us in"), O) && SlonkOrders::Give(Us, O)); K.Step();
	TestTrue(TEXT("It is this one"), K.Pilot->GetDock() == K.Station && Us.AutopilotState == 0 && K.Pilot->HasHelm()); K.Go(); TestTrue(TEXT("and she lies in it again"), K.Pilot->IsMoored() && K.Pilot->GetDock() == K.Station && K.Struck == 0);
	TestTrue(TEXT("Into dock"), SlonkOrders::Read(Us, TEXT("Into dock"), O) && O.Is(TEXT("dock.in")) && O.A > 0.0);
	// Before this one, and by a course on her way to the other, told to dock here: here it is.
	Us.Movement->bMoored = false; K.Pilot->Belay(); Us.SetActorLocation(C + FVector(-0.6, 0.8, 0.0) * D * 30.0); K.Step(); TestTrue(TEXT("For the other"), SlonkOrders::Give(Us, FOrder(TEXT("dock.in"), Two)) && K.Pilot->GetDock() == Two && Us.AutopilotState != 0);
	Us.SetActorLocation(C + FVector(-0.6, 0.8, 0.0) * D * 5.0); K.Step(); TestTrue(TEXT("Dock here"), SlonkOrders::Give(Us, FOrder(TEXT("dock.in"), K.Station))); K.Step(); K.Step(); TestTrue(TEXT("It is here"), K.Pilot->GetDock() == K.Station && K.Pilot->IsBusy() && Us.AutopilotState == 0);
	// Taken in by the helm in the open, and then sent elsewhere: round the station to it, where that is in the way, and no hand of anybody's.
	const FVector Out = K.Station->GetActorQuat().RotateVector(SlonkDock::Bearing(Bay).Vector());
	for (const double Way : { -1.0, 1.0 })
	{
		Us.SetAutopilot(0, 0.0, 0.f); K.Pilot->Belay(); K.Put(Bay, FVector(2.2, 0.0, SlonkDock::Mid)); Haul->SetActorLocation(C + Out * Way * 9.0e7); Haul->Velocity = FVector::ZeroVector; K.Step(); K.Struck = 0; TestTrue(TEXT("In"), K.Pilot->TakeIn(*K.Station, Reply)); K.Wait(1.f);
		TestTrue(TEXT("To her instead"), SlonkOrders::Give(Us, FOrder(TEXT("course.go"), Haul))); double Least = 1.0e9; const float T = Runs([&] { Least = FMath::Min(Least, FVector::Dist(Us.GetActorLocation(), C) / D); return K.Pilot->IsBusy() || Us.AutopilotState != 0; });
		TestTrue(*FString::Printf(TEXT("%s: there in %.0f s, and no nearer to the station's middle than %.2f of it"), Way < 0.0 ? TEXT("Behind it") : TEXT("Before it"), T, Least), FVector::Dist(Us.GetActorLocation(), Haul->GetActorLocation()) < 2.0e7 && Least > 0.98 && K.Struck == 0); TestFalse(TEXT("Nobody has taken her from the helm"), K.Heard(TEXT("She's yours")));
	}
	// To what lies close behind the station, and from straight over it to what is straight under it.
	{
		const FVector Up = K.Station->GetActorUpVector(), Fore = K.Station->GetActorForwardVector(); struct FGoes { const TCHAR* What; FVector From; double Out, High; FVector Aside; bool bOut; }; const FVector No = FVector::ZeroVector;
		for (const FGoes& G : { FGoes{ TEXT("Close behind"), No, -2.3, 0.45, No, true }, FGoes{ TEXT("Close behind, and low"), No, -2.0, -1.2, No, true }, FGoes{ TEXT("Close, 14 degrees from straight under"), No, -0.48, -1.94, No, true }, FGoes{ TEXT("Close, 22 degrees from straight under"), No, -0.75, -1.85, No, true }, FGoes{ TEXT("26 degrees from straight under"), No, -3.5, -7.2, No, true }, FGoes{ TEXT("Straight under"), Up * 2.5 + Fore * 0.05, 0.0, -200.0, No, false }, FGoes{ TEXT("Under, and a little aside"), Up * 2.5, 0.0, -200.0, Fore * 0.6, false } })
		{
			Us.SetAutopilot(0, 0.0, 0.f); K.Pilot->Belay(); M.SetThrottle(0.0); if (G.bOut) { bool bIn = false; Runs([&] { bIn = K.Pilot->BeginIn(*K.Station); return !bIn; }, 600.f); TestTrue(TEXT("In a berth, as soon as a service ship has left one"), bIn); } else { K.Put(Bay, FVector(2.2, 0.0, SlonkDock::Mid)); Us.SetActorLocation(C + G.From * D); } Haul->SetActorLocation(C + (K.Station->GetActorQuat().RotateVector(SlonkDock::Bearing(G.bOut ? K.Pilot->GetPort() : Bay).Vector()) * G.Out + Up * G.High + G.Aside) * D); K.Hud->NavTarget = nullptr; K.Wait(1.f); K.Struck = 0; if (!G.bOut) { K.Pilot->TakeIn(*K.Station, Reply); K.Step(); }
			TestTrue(TEXT("To her"), SlonkOrders::Give(Us, FOrder(TEXT("course.go"), Haul))); double Least = 1.0e9; bool bOut = !G.bOut; const float T = Runs([&] { const double R = FVector::Dist(Us.GetActorLocation(), C) / D; bOut |= R > 1.3; if (bOut) { Least = FMath::Min(Least, R); } return K.Pilot->IsBusy() || Us.AutopilotState != 0; }, 300.f);
			AddInfo(FString::Printf(TEXT("%s: %.0f s, no nearer than %.2f"), G.What, T, Least));
			TestTrue(*FString::Printf(TEXT("%s: %.0f s, %.1f km from her, and no nearer to the middle than %.2f"), G.What, T, FVector::Dist(Us.GetActorLocation(), Haul->GetActorLocation()) * 1.0e-5, Least), T < 200.f && FVector::Dist(Us.GetActorLocation(), Haul->GetActorLocation()) < 2.0e7 && Least > 0.9 && K.Struck == 0);
		}
	}
	// Out of the dock and on her course she is on a leg, whoever has her: at once where nothing is in the way, and by the helm where the station is. An order for warp is for that course.
	for (const double Way : { 1.0, -1.0 })
	{
		auto Slow = [&] { Us.SetAutopilot(0, 0.0, 0.f); Us.WarpDrive->DisengageWarp(); Runs([&] { return Us.WarpDrive->IsWarpEngaged(); }, 60.f); M.SetThrottle(0.0); K.Step(); TestFalse(TEXT("Out of warp"), Us.WarpDrive->IsWarpEngaged()); }; Slow(); K.Pilot->Belay(); Haul->SetActorLocation(C + Out * Way * 9.0e10); K.Put(Bay, FVector(SlonkDock::ApronX, 0.0, SlonkDock::Mid), false); K.Hud->NavTarget = nullptr; K.Step(); TestTrue(TEXT("To her, far off"), SlonkOrders::Give(Us, FOrder(TEXT("course.go"), Haul)) && !Us.IsOnLeg());
		Runs([&] { return !Us.IsOnLeg(); }); if (Way > 0.0) { K.Step(); K.Step(); TestEqual(TEXT("Nothing in the way: the autopilot has her"), Us.AutopilotState, 1); Slow(); continue; }
		TestTrue(TEXT("The station in the way: the helm has her"), Us.AutopilotState == 0 && K.Pilot->LegMode() == 1); for (const FOrder& Its : { FOrder(TEXT("helm.warp"), nullptr, 6.0), FOrder(TEXT("helm.warpon")), FOrder(TEXT("helm.steady")) }) { TestTrue(*Its.Id.ToString(), SlonkOrders::Give(Us, Its) && K.Pilot->LegMode() == 1); }
		TestFalse(TEXT("Engage: we are"), SlonkOrders::Why(Us, FOrder(TEXT("course.engage"))).IsEmpty()); Runs([&] { return Us.AutopilotState == 0 && K.Pilot->IsBusy(); }); TestTrue(TEXT("and then the autopilot, for the same place"), Us.AutopilotState == 1 && K.Hud->NavTarget == Haul); Slow();
	}
	// Bound for a dock by a course, and another course is laid in: she is flown by that, and it is said, and she may be sent to the dock again.
	Us.SetAutopilot(0, 0.0, 0.f); Us.SetActorLocation(C + FVector(-0.6, 0.8, 0.0) * 3.0e10); Haul->SetActorLocation(C + FVector(-0.6, 0.8, 0.3) * 9.0e8); K.Step(); TestTrue(TEXT("Dock"), SlonkOrders::Give(Us, FOrder(TEXT("dock.in"), K.Station)) && K.Pilot->IsBusy()); K.Step();
	TestTrue(TEXT("A course for her"), SlonkOrders::Give(Us, FOrder(TEXT("course.lay"), Haul))); K.Step(); TestTrue(TEXT("It may be looked at in passing"), K.Pilot->IsBusy() && K.Pilot->Doing().IsEmpty()); K.Hud->NavTarget = K.Station; K.Wait(4.f); TestTrue(TEXT("For the dock still"), K.Pilot->IsBusy());
	SlonkOrders::Give(Us, FOrder(TEXT("course.lay"), Haul)); TestTrue(TEXT("and it may be ordered again"), SlonkOrders::Why(Us, FOrder(TEXT("dock.in"), K.Station)).IsEmpty()); K.Wait(3.5f); TestTrue(TEXT("Not for the dock any more"), !K.Pilot->IsBusy() && Us.AutopilotState != 0 && K.Heard(TEXT("not into dock")));
	// Out on impulse, and turned as soon as she is clear: as fast as she was told to go.
	Us.SetAutopilot(0, 0.0, 0.f); M.SetThrottle(0.0); K.Hud->NavTarget = nullptr; K.Pilot->BeginIn(*K.Station); K.Wait(1.f); K.Pilot->MarginForTest = 30.f; const int32 Here = K.Pilot->GetPort(); K.Pilot->AskImpulse(0.5, Reply); Runs([&] { return K.Q(Here).X < 1.3; }); TestTrue(TEXT("On her way"), K.Pilot->IsBusy()); const FVector Aside = Us.GetActorRightVector(); Us.SteerTo(Aside, FString()); K.Step();
	TestTrue(*FString::Printf(TEXT("Half impulse still (%.2f)"), M.Throttle), !K.Pilot->IsBusy() && FMath::IsNearlyEqual(M.Throttle, 0.5, 0.01)); M.SetThrottle(0.0); M.Velocity = FVector::ZeroVector;
	// (And all stop is all stop.)
	{ bool bIn = false; Runs([&] { bIn = K.Pilot->BeginIn(*K.Station); return !bIn; }, 600.f); TestTrue(TEXT("In a berth again"), bIn); } K.Wait(1.f); K.Pilot->AskImpulse(0.5, Reply); Runs([&] { return K.Q(K.Pilot->GetPort()).X < 1.3; }); K.Pilot->Struck(); TestTrue(TEXT("Struck: all stop"), M.Throttle == 0.0 && !K.Pilot->IsBusy()); M.Velocity = FVector::ZeroVector;
	// By hand in there, she may be told to go slower, and not faster.
	K.Pilot->BeginIn(*K.Station); K.Wait(1.f); K.Pilot->ClearMoorings(Reply); M.SetThrottle(0.3); K.Step(); TestFalse(TEXT("Faster"), SlonkOrders::Give(Us, FOrder(TEXT("helm.faster")))); TestTrue(TEXT("Slower"), SlonkOrders::Give(Us, FOrder(TEXT("helm.slower"))) && M.Throttle < 0.25);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkDockPilotCrewTest, "Slonk.Crew.DoorRuns", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkDockPilotCrewTest::RunTest(const FString&)
{
	using namespace SlonkDockStage; using namespace SlonkDock;
	// Of one run three officers make three things.
	auto After = [](float Discipline, float Courage, float Trust, EDoorRun Result, bool bFlew, bool bInsisted, float Share, FString* Why = nullptr)
	{
		FCrewed C(nullptr); const FCrewMember* Sci = C.R->Head(ECrewDepartment::Science); const FCrewMember* Hlm = C.R->Head(ECrewDepartment::Helm); FCrewMember& M = *C.R->FindMutable(bFlew ? Hlm->Id : Sci->Id); FCrewed::Make(M, Discipline, Courage, Trust, 0.2f, 60.f); M.Relationships.Reset();
		FDoorRun D; D.Share = Share; D.Result = Result; D.bInsisted = bInsisted; D.Helm = Hlm->Id; C.R->NoteDoorRun(D); if (Why) { *Why = M.Reaction.Reason + TEXT(" / ") + M.Reaction.WatchLine; } return FVector2D(M.Trust - Trust, M.Stress - 0.2);
	};
	FString Why; const FVector2D Bold = After(30.f, 90.f, 0.5f, EDoorRun::Clean, false, false, 0.25f, &Why); AddInfo(FString::Printf(TEXT("Bold, clean: %.3f %.3f  %s"), Bold.X, Bold.Y, *Why)); TestTrue(TEXT("The bold are won by it"), Bold.X > 0.015 && Bold.Y <= 0.0);
	const FVector2D Book = After(95.f, 25.f, 0.0f, EDoorRun::Clean, false, false, 0.25f, &Why); AddInfo(FString::Printf(TEXT("By the book, clean: %.3f %.3f  %s"), Book.X, Book.Y, *Why)); TestTrue(TEXT("Who goes by the book is not"), Book.X < -0.01 && Book.Y > 0.0);
	const FVector2D Close = After(60.f, 50.f, 0.2f, EDoorRun::Close, false, false, 0.25f, &Why); AddInfo(FString::Printf(TEXT("Middling, close: %.3f %.3f  %s"), Close.X, Close.Y, *Why)); const FVector2D Even = After(60.f, 50.f, 0.2f, EDoorRun::Clean, false, false, 0.25f, &Why); AddInfo(FString::Printf(TEXT("Middling, clean: %.3f %.3f  %s"), Even.X, Even.Y, *Why));
	const FVector2D Hit = After(60.f, 50.f, 0.2f, EDoorRun::Scraped, false, false, 0.25f, &Why); AddInfo(FString::Printf(TEXT("Middling, scraped: %.3f %.3f  %s"), Hit.X, Hit.Y, *Why)); TestTrue(TEXT("The worse it goes the worse it is taken"), Even.X > Close.X && Close.X > Hit.X && Even.Y < Close.Y && Close.Y < Hit.Y && Hit.X < -0.03);
	TestTrue(TEXT("and the more so at full impulse"), After(60.f, 50.f, 0.2f, EDoorRun::Scraped, false, false, 1.f).X < Hit.X); TestTrue(TEXT("Who trusts the captain forgives more"), After(60.f, 50.f, 0.9f, EDoorRun::Scraped, false, false, 0.25f).X > Hit.X);
	const FVector2D Mine = After(60.f, 50.f, 0.2f, EDoorRun::Clean, true, false, 0.25f, &Why); AddInfo(FString::Printf(TEXT("At the helm, clean: %.3f %.3f  %s"), Mine.X, Mine.Y, *Why)); TestTrue(TEXT("Who flew it is proud of it"), Mine.X > Even.X + 0.01);
	TestTrue(TEXT("and who said so before, and was told to, holds it against the captain"), After(60.f, 50.f, 0.2f, EDoorRun::Scraped, true, true, 0.25f).X < After(60.f, 50.f, 0.2f, EDoorRun::Scraped, true, false, 0.25f).X);
	// It is a thing to talk about once in an hour, and no way to win a crew by going in and out; and a scrape is one every time.
	FCrewed C(nullptr); FCrewMember& M = *C.R->FindMutable(C.R->Head(ECrewDepartment::Science)->Id); FCrewed::Make(M, 30.f, 90.f, 0.3f, 0.2f, 60.f); FDoorRun D; D.Helm = C.R->Head(ECrewDepartment::Helm)->Id; C.R->NoteDoorRun(D); const float Once = M.Trust; for (int32 i = 0; i < 20; ++i) { C.R->NoteDoorRun(D); } TestEqual(TEXT("Once"), M.Trust, Once);
	D.Result = EDoorRun::Scraped; C.R->NoteDoorRun(D); const float Twice = M.Trust; C.R->NoteDoorRun(D); TestTrue(TEXT("but every scrape"), Twice < Once && M.Trust < Twice); TestTrue(TEXT("The crew page has it as the last order"), C.R->LatestDecision() > 0 && M.Reaction.Order.Contains(TEXT("Spacedock")) && M.Reaction.Subject == EShipSystem::Count);
	AddInfo(C.R->DecisionReport()); TestFalse(TEXT("It is no matter for engineering"), M.Reaction.bEngineering);
	// A day later it is worth something again, and no sooner.
	const int32 Id = M.Id; const FCrewShipState Quiet; auto Again = [&](int32 Hours) { C.R->DevAdvanceHours(Hours, Quiet); FCrewMember& Its = *C.R->FindMutable(Id); FCrewed::Make(Its, 30.f, 90.f, 0.3f, 0.2f, 60.f); D.Result = EDoorRun::Clean; C.R->NoteDoorRun(D); return Its.Trust - 0.3f; };
	TestTrue(TEXT("Not after eighteen hours"), Again(18) <= 0.f); TestTrue(TEXT("but the day after"), Again(4) > 0.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkDockPilotOddsTest, "Slonk.Vessel.DockPilot.Odds", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkDockPilotOddsTest::RunTest(const FString&)
{
	using namespace SlonkDockStage; using namespace SlonkDock;
	// How it comes off for the crews that a new game gives: a quarter of impulse is for a good helmsman, and full is for the best there are.
	int32 Takes[3] = {}, Quarter[3] = {}, Full[3] = {}, N = 0; float Head = 0.f;
	for (int32 Seed = 1; Seed <= 60; ++Seed)
	{
		FCrewed C(nullptr, Seed); const FCrewMember* M = C.R->Head(ECrewDepartment::Helm); if (!M) { continue; } ++N; Head += M->Skill(ECrewSkill::Helm); ++Takes[(int32)TakesIt(*M, 0.25)];
		for (int32 i = 0; i < 4; ++i) { ++Quarter[(int32)RunOf(C.R->Check(ECrewSkill::Helm, DoorDifficulty(0.25), { M->Id }, (C.R->Cohesion() - 0.5f) * 12.f).Margin)]; ++Full[(int32)RunOf(C.R->Check(ECrewSkill::Helm, DoorDifficulty(1.0), { M->Id }, (C.R->Cohesion() - 0.5f) * 12.f).Margin)]; }
	}
	const float P = 100.f / (4 * N); AddInfo(FString::Printf(TEXT("%d new crews, the helm's skill %.0f: gladly %d, asks %d, refuses %d. A quarter: clean %.0f%%, close %.0f%%, scraped %.0f%%. Full: %.0f%%, %.0f%%, %.0f%%"), N, Head / N, Takes[0], Takes[1], Takes[2], Quarter[0] * P, Quarter[1] * P, Quarter[2] * P, Full[0] * P, Full[1] * P, Full[2] * P));
	TestTrue(TEXT("A quarter comes off more often than not"), Quarter[0] + Quarter[1] > 4 * N * 0.75); TestTrue(TEXT("and can go wrong"), Quarter[0] < 4 * N * 0.95); TestTrue(TEXT("Full is another matter"), Full[2] > Quarter[2] && Full[0] < Quarter[0]); TestTrue(TEXT("Most ask about it first"), Takes[1] > N / 2);
	return true;
}
#endif
