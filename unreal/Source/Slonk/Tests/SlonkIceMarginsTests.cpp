#include "Misc/AutomationTest.h"
#include "../IceMargins.h"
#include "VectorUtil.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkPackIceTest, "Slonk.Terrain.Streaming.PackIce",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkPackIceTest::RunTest(const FString& Parameters)
{
	FPlanetTerrainParams P;
	P.RadiusCm = 6371.e5;
	P.Seed = FVector(11.0, 23.0, 74.0);
	P.IceCapStart = 0.8f;
	P.Solvent = static_cast<uint8>(ESolvent::Water);
	TestTrue(TEXT("Open polar water"), SlonkIce::OpenPack(P));
	P.Solvent = static_cast<uint8>(ESolvent::Methane);
	TestFalse(TEXT("No water bergs on methane"), SlonkIce::OpenPack(P));
	P.Solvent = static_cast<uint8>(ESolvent::Water);
	P.Climate = EClimateModel::Locked;
	TestFalse(TEXT("Locked sea uses solid ice"), SlonkIce::OpenPack(P));
	P.Climate = EClimateModel::Spin;

	FPlanetTerrainSample S;
	S.bWater = true;
	S.Ice = 0.8f;
	S.HeightCm = -2.e4;
	TestTrue(TEXT("Deep cold sea"), SlonkIce::Offshore(S));
	S.bLakeWater = true;
	TestFalse(TEXT("No bergs in lakes"), SlonkIce::Offshore(S));
	S.bLakeWater = false;
	S.RiverS = 0.1f;
	TestFalse(TEXT("Clear of river mouths"), SlonkIce::Offshore(S));
	S.RiverS = 1.e4;
	S.HeightCm = -350.;
	TestFalse(TEXT("Clear of shallows"), SlonkIce::Offshore(S));

	TSet<FVector> Parent, Children;
	int32 Total = 0, Facets = 0, Invalid = 0;
	SlonkIce::VisitCells(P, 4, 9, 256, 256, [&](const FVector& Up, FRandomStream& Stream, double Span)
	{
		Parent.Add(Up);
		TArray<FVector> Vertices;
		SlonkIce::Berg(Up, Stream, Span, [&](const FVector& Pos, const FVector& Normal, double H)
		{
			if (H <= 0. || !Normal.IsNormalized() || Normal.ContainsNaN()) { ++Invalid; }
			return Vertices.Add(Pos);
		}, [&](int32 I, int32 J, int32 K)
		{
			const FVector& A = Vertices[I];
			const FVector& B = Vertices[J];
			const FVector& C = Vertices[K];
			const FVector Normal = UE::Geometry::VectorUtil::Normal(A, B, C);
			++Facets;
			if (Normal.ContainsNaN() || FVector::DotProduct(Normal, A + B + C) <= 0.) { ++Invalid; }
		});
	});
	for (int64 X = 512; X < 514; ++X)
	{
		for (int64 Y = 512; Y < 514; ++Y)
		{
			SlonkIce::VisitCells(P, 4, 10, X, Y, [&](const FVector& Up, FRandomStream&, double) { Children.Add(Up); ++Total; });
		}
	}
	TestTrue(TEXT("Many facets tested"), Parent.Num() > 20 && Facets >= Parent.Num() * 30);
	TestEqual(TEXT("Outward facing ice"), Invalid, 0);
	TestTrue(TEXT("Refinement preserves centres once"), Total == Parent.Num() && Children.Num() == Total);
	for (const FVector& V : Parent) { TestTrue(TEXT("Centre remains fixed"), Children.Contains(V)); }
	return true;
}
#endif
