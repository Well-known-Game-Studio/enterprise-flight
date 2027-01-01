#include "Misc/AutomationTest.h"
#include "../RiverMargins.h"
#include "../AlpineTerrain.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkRiverMarginsTest, "Slonk.Terrain.Streaming.RiverMargins",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkRiverMarginsTest::RunTest(const FString& Parameters)
{
	using namespace SlonkMargins;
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
	using namespace SlonkAlpine;
	TestEqual(TEXT("No ice on a crest"), TongueCm(-2000., 5.e5, 4.e5, 1.), 0.);
	TestEqual(TEXT("No ice below terminus"), TongueCm(25000., 3.e5, 4.e5, 1.), 0.);
	const double Toe = TongueCm(25000., 3.7e5, 4.e5, 1.);
	const double Head = TongueCm(25000., 5.e5, 4.e5, 1.);
	TestTrue(TEXT("Bounded tongue thinning below snowline"), Toe > 0. && Toe < Head && Head < 7200.);
	return true;
}
#endif
