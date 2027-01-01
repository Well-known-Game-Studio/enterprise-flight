// The provisional surface must stay intact while the cached world takes its place.
#include "Misc/AutomationTest.h"
#include "Algo/Count.h"
#include "../PlanetTerrainComponent.h"
#include "Components/DynamicMeshComponent.h"
#include "Engine/World.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandHandoffTest, "Slonk.Terrain.LandHandoff",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkLandHandoffTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("SlonkLandHandoff"));
	World->AddToRoot();
	AActor* Owner = World->SpawnActor<AActor>();
	UPlanetTerrainComponent* Terrain = NewObject<UPlanetTerrainComponent>(Owner);
	Owner->SetRootComponent(Terrain);
	Terrain->RegisterComponent();
	Terrain->GridSteps = 8;
	Terrain->MaxDepth = 0;
	Terrain->MaxUploadsPerUpdate = 1; // force a partial replacement across frames
	FPlanetTerrainParams Params;
	Params.bBareSphere = true;
	Params.RadiusCm = 1.e8;
	const FVector View(Params.RadiusCm * 4, 0, 0);
	auto Visible = [Owner]()
	{
		TInlineComponentArray<UDynamicMeshComponent*> All(Owner);
		return (int32)Algo::CountIf(All, [](const UDynamicMeshComponent* Mesh) { return Mesh->IsVisible(); });
	};
	auto Settle = [&](int32 Expected)
	{
		TArray<UDynamicMeshComponent*> Chosen;
		const double Deadline = FPlatformTime::Seconds() + 5;
		do
		{
			Terrain->UpdateView(View, View);
			Chosen.Reset();
			const bool bCovered = Terrain->GetChosenChunks(Chosen);
			if (Expected && Visible() != Expected) { AddError(TEXT("Hole or double draw during replacement")); break; }
			if (bCovered) { return Chosen; }
			FPlatformProcess::Sleep(0.001f);
		} while (FPlatformTime::Seconds() < Deadline);
		AddError(TEXT("Terrain did not reach full coverage"));
		return Chosen;
	};
	Terrain->Configure(Params, nullptr);
	const auto Before = Settle(0);
	TestTrue(TEXT("Multiple faces drawn"), Before.Num() > 1);
	Terrain->Configure(Params, nullptr, true);
	TestEqual(TEXT("Old surface survives reconfiguration"), Visible(), Before.Num());
	// A second adoption can arrive while the first is still building hidden chunks.
	Terrain->UpdateView(View, View);
	Terrain->Configure(Params, nullptr, true);
	TestEqual(TEXT("Old surface survives a second pending replacement"), Visible(), Before.Num());
	double Drawn = 0;
	TestTrue(TEXT("Retained mesh still answers height queries"), Terrain->DrawnHeightAtLocalDir(View.GetSafeNormal(), Drawn));
	const auto After = Settle(Before.Num());
	TestEqual(TEXT("Same coverage after replacement"), After.Num(), Before.Num());
	for (UDynamicMeshComponent* Old : Before) { TestFalse(TEXT("Old surface retired"), Old->IsVisible()); }
	for (UDynamicMeshComponent* New : After) { TestTrue(TEXT("Replacement visible"), New->IsVisible()); }
	Terrain->Configure(Params, nullptr, true);
	Terrain->Configure(Params, nullptr, false);
	TestEqual(TEXT("Explicit reset drops the retained surface"), Visible(), 0);
	TestFalse(TEXT("Retired grid no longer answers ground queries"), Terrain->DrawnHeightAtLocalDir(View.GetSafeNormal(), Drawn));
	Settle(0);
	Terrain->Configure(Params, nullptr, true);
	Terrain->SetTerrainVisible(false);
	TestEqual(TEXT("Hiding a world also hides the retained surface"), Visible(), 0);
	Terrain->SetTerrainVisible(true);
	Settle(0);
	World->DestroyWorld(false);
	World->RemoveFromRoot();
	return true;
}
#endif
