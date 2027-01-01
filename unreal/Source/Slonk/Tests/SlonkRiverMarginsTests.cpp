#include "Misc/AutomationTest.h"
#include "../RiverMargins.h"
#include "../AlpineTerrain.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkRiverMarginsTest, "Slonk.Terrain.Streaming.RiverMargins",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkRiverMarginsTest::RunTest(const FString& Parameters)
{
	using namespace SlonkMargins;
	TestEqual(TEXT("No migration at fork"), MigrationCm(0., 1.e5, 2000., 13, true), 0.);
	TestEqual(TEXT("Anchor the mouth"), MigrationCm(1.e5, 1.e5, 2000., 13, true), 0.);
	TestEqual(TEXT("No bend on a short arm"), MigrationCm(5000., 10000., 2000., 13, true), 0.);
	double Left = 0., Right = 0.;
	for (int32 Step = 1; Step < 100; ++Step)
	{
		const double Shift = MigrationCm(1000. * Step, 1.e5, 2000., 13, false);
		Left = FMath::Min(Left, Shift); Right = FMath::Max(Right, Shift);
	}
	TestTrue(TEXT("Alternating bends keep the trunk wet"), Left < -100. && Right > 100. && Left >= -460. && Right <= 460.);
	const FVector2D A(0., 0.), B(2., 0.), C(1., -1.), D(1., 1.);
	TestTrue(TEXT("Reject crossing routes"), Crosses(A, B, C, D));
	TestFalse(TEXT("Allow a fork at a knot"), Crosses(A, B, B, D));
	TestEqual(TEXT("Do not deposit across the open channel"), Deposit(1., 0., 1., 0.), 0.);
	TestTrue(TEXT("Asymmetric bar"), Deposit(1., 1.6, 1., 0.8) > Deposit(1., -1.6, 1., 0.8));
	TestTrue(TEXT("Larger outlets carry sediment farther"), Deposit(3., 1.6, 1., 0.) > Deposit(3., 1.6, 0.1, 0.));
	TestEqual(TEXT("Finite seaward reach"), Deposit(5., 1.6, 1., 0.), 0.);
	const FBank Inner = Bank(-5000., 10000., 1., 0., 1.);
	const FBank Outer = Bank(5000., 10000., 1., 0., 1.);
	TestTrue(TEXT("Inside shelf and eroded outside bank"), Inner.Run > Outer.Run && Inner.Width < Outer.Width && Inner.Bar > Outer.Bar);
	TestEqual(TEXT("Reversing bend exchanges bank profiles"), Bank(5000., 10000., -1., 0., 1.).Width, Inner.Width);
	TestEqual(TEXT("Coarse widths preserved"), Bank(5000., 10000., 1., 1., 0.).Width, 1.);
	TestEqual(TEXT("Braid begins on the parent"), BraidOffset(0., 4.e5, 5000.), 0.);
	TestEqual(TEXT("Braid rejoins the parent"), BraidOffset(1., 4.e5, 5000.), 0.);
	TestTrue(TEXT("Braid leaves a dry bar"), BraidOffset(0.5, 4.e5, 5000.) > 5000.);
	TestEqual(TEXT("Mouth continues across sea level"), Mouth(0., 25000., 0., 1.), 1.);
	TestEqual(TEXT("Beyond the plume"), Mouth(50000., 25000., 0., 1.), 0.);
	TestEqual(TEXT("Deep shelf unmodified"), Mouth(0., 25000., 4000., 1.), 0.);
	TestEqual(TEXT("A separated outlet retains its mask past the bed cutoff"), OutletCoverage(1100., 1000.), 1.);
	TestTrue(TEXT("A distant outlet fades"), OutletCoverage(1600., 1000.) > 0.5);
	TestEqual(TEXT("No unresolved outlet"), OutletCoverage(2700., 1000.), 0.);
	TestEqual(TEXT("Skip unresolved branches"), ArmDetail(2000., 1000.), 0.);
	TestEqual(TEXT("Resolved branches keep their water"), ArmDetail(500., 1000.), 1.);
	TestTrue(TEXT("Arm fades between levels"), ArmDetail(1000., 1000.) > 0. && ArmDetail(1000., 1000.) < 1.);
	using namespace SlonkAlpine;
	TestEqual(TEXT("No ice on a crest"), TongueCm(-2000., 5.e5, 4.e5, 1.), 0.);
	TestEqual(TEXT("No ice below terminus"), TongueCm(25000., 3.e5, 4.e5, 1.), 0.);
	TestEqual(TEXT("No ice across a ridge between tributaries"), ConfinementCm(-100., 30000.), 0.);
	TestTrue(TEXT("Trunk gets more ice than isolated hanging hollow"),
		ConfinementCm(8000., 24000.) > ConfinementCm(8000., -4000.));
	const double Toe = TongueCm(25000., 3.7e5, 4.e5, 1.);
	const double Head = TongueCm(25000., 5.e5, 4.e5, 1.);
	TestTrue(TEXT("Bounded tongue thinning below snowline"), Toe > 0. && Toe < Head && Head < 7200.);
	return true;
}
#endif
