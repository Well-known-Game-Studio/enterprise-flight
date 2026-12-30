#include "Misc/AutomationTest.h"
#include "../StationKit.h"
#include "../ImperialStations.h"
#include "../VesselDesign.h"
#include "../VulcanYards.h"
#include "../TellariteYards.h"
#include "../MeshPrims.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../SpaceTraffic.h"
#include "Engine/World.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkAeriePatrolTest, "Slonk.Vessel.AeriePatrol",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkAeriePatrolTest::RunTest(const FString&)
{
	UWorld* World=UWorld::CreateWorld(EWorldType::Game,false,TEXT("SlonkAerieTest"));
	if (!TestNotNull(TEXT("Patrol world"),World)) { return false; }
	World->AddToRoot();
	ASpaceTraffic* Traffic=World->SpawnActor<ASpaceTraffic>();
	if (TestNotNull(TEXT("Station traffic"),Traffic))
	{
		Traffic->SpawnStation(TEXT("Aerie"),EStationStyle::RomulanAerie,FVector::ZeroVector,3,67);
		TSet<EStarshipClass> Classes;
		for (const auto& Vessel : Traffic->Spawned)
		{
			if (const auto* PatrolShip=Cast<AProceduralStarship>(Vessel.Get()))
			{
				Classes.Add(PatrolShip->ShipClass);
				TestFalse(TEXT("Patrol starts as an unidentified contact"),PatrolShip->Declares());
				TestEqual(TEXT("Patrol uses its class length"),PatrolShip->SizeCm,SlonkDesign::WorkingLength(PatrolShip->ShipClass));
			}
		}
		TestEqual(TEXT("Station and three patrol ships"),Traffic->Spawned.Num(),4);
		TestTrue(TEXT("Preview has all three Romulan classes"),Classes.Contains(EStarshipClass::RomulanScout) &&
			Classes.Contains(EStarshipClass::RomulanEscort) && Classes.Contains(EStarshipClass::RomulanStormwing));
	}
	World->RemoveFromRoot();
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkStationTest, "Slonk.Vessel.StationFamilies",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkStationTest::RunTest(const FString&)
{
	using namespace SlonkStation;
	TSet<EStationStyle> Families;
	FRandomStream Draw(275);
	for (int I=0; I<512; ++I) { Families.Add(SlonkDesign::ResolveStation(EStationStyle::Auto, Draw)); }
	TestEqual(TEXT("All families spawn"), Families.Num(),6);
	for (auto Style : Families)
	{
		TSet<int> Variants;
		for (int Seed=0; Seed<64; ++Seed)
		{
			const FLayout A=Layout(Style,Seed), B=Layout(Style,Seed);
			TestTrue(TEXT("Deterministic attachment points"), A.Reach==B.Reach && A.Arms==B.Arms
				&& A.Spread==B.Spread && A.Bays==B.Bays && A.Levels==B.Levels && A.bService==B.bService);
			if (Style==EStationStyle::K7) { TestEqual(TEXT("K7 arm symmetry"), A.Arms,3); }
			Variants.Add(A.Arms*1000+A.Bays*10+A.Levels);
		}
		TestTrue(TEXT("Seed changes the structure"),Variants.Num()>=8);
		for (int Seed : {42,637})
		{
			auto* H=NewObject<UDynamicMesh>();
			auto* C=NewObject<UDynamicMesh>();
			auto* W=NewObject<UDynamicMesh>();
			SlonkStation::Build(H,C,W,Style,Seed,200000.f);
			int Bad=0;
			const bool Dock=Style==EStationStyle::Spacedock;
			bool HasBlue=false,HasPlate=false;
			for (auto* Part : {H,C,W})
			{
				const auto& Mesh=Part->GetMeshRef();
				for (int I : Mesh.TriangleIndicesItr())
				{
					if (!(Mesh.GetTriArea(I)>.001)) { ++Bad; }
					if (Mesh.HasAttributes() && Mesh.Attributes()->HasMaterialID())
					{
						const int Slot=Mesh.Attributes()->GetMaterialID()->GetValue(I);
						HasBlue|=Part==C && Slot==1;
						HasPlate|=Part==H && Slot==3;
						const int Last=Part==H ? (Dock?3:2) : (Dock && Part==C ? 1:0);
						if (Slot<0 || Slot>Last) { ++Bad; }
					}
				}
				for (int I : Mesh.VertexIndicesItr())
				{
					if (!(Mesh.GetVertex(I).Size() < 200000.)) { ++Bad; }
				}
			}
			TestEqual(TEXT("Spacedock blue glazing"),HasBlue,Dock);
			TestEqual(TEXT("Spacedock weathered panels"),HasPlate,Dock);
			TestEqual(TEXT("Valid faces, material slots and bounds"),Bad,0);
			TestTrue(TEXT("Geometry budget"), H->GetMeshRef().TriangleCount()>100 && H->GetMeshRef().TriangleCount()<40000);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkImperialYardTest, "Slonk.Vessel.ImperialYards",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkImperialYardTest::RunTest(const FString&)
{
	using namespace SlonkYards;
	const auto K=EStationStyle::KlingonFortress, R=EStationStyle::RomulanAerie;
	TestTrue(TEXT("Species mapping"),ForSpecies(TEXT("klingon"))==K && ForSpecies(TEXT("Romulan"))==R
		&& ForSpecies(TEXT("Other"))==EStationStyle::NativeOrbital);
	TestTrue(TEXT("Patrols"),Patrol(K,0)==EStarshipClass::Ktinga && Patrol(K,1)==EStarshipClass::D7
		&& Patrol(R,0)==EStarshipClass::RomulanEscort && Patrol(R,1)==EStarshipClass::RomulanScout
		&& Patrol(R,2)==EStarshipClass::RomulanStormwing && Patrol(R,1,67)==EStarshipClass::RomulanStormwing
		&& Patrol(R,0,68)==EStarshipClass::RomulanStormwing && Patrol(R,1,68)==EStarshipClass::RomulanEscort
		&& Patrol(EStationStyle::NativeOrbital,0)==EStarshipClass::Visitor);
	for(auto Style:{K,R})
	{
		TSet<uint32> Shapes;
		for(int Seed:{67,73,81,67})
		{
			auto* H=NewObject<UDynamicMesh>();
			auto* L=NewObject<UDynamicMesh>();
			auto* W=NewObject<UDynamicMesh>();
			const double D=200000.;
			Geometry(Style,Seed,D,H,L,W);
			uint32 Hash=0;
			int32 Bad=0,Slots=0;
			for(auto* Part:{H,L,W})
			{
				const auto& Mesh=Part->GetMeshRef();
				TestTrue(TEXT("Hull and both emissive meshes"),Mesh.TriangleCount()>0);
				for(int I:Mesh.TriangleIndicesItr())
				{
					if(!(Mesh.GetTriArea(I)>.001)) { ++Bad; }
					const int Slot=Mesh.Attributes()->GetMaterialID()->GetValue(I);
					if(Slot<0 || Slot>(Part==H?3:0)) { ++Bad; }
					else if(Part==H) { Slots|=1<<Slot; }
				}
				for(int I:Mesh.VertexIndicesItr())
				{
					const FVector V=Mesh.GetVertex(I)/D;
					Hash=HashCombineFast(Hash,GetTypeHash(V));
					if(!(V.Size()<.65)) { ++Bad; }
					const bool InLane=Style==K ? V.X>.255 && FMath::Abs(V.Y)<.043 && FMath::Abs(V.Z+.031)<.029 :
						V.X>.07 && FMath::Abs(FMath::Abs(V.Y)-.213)<.035 && FMath::Abs(V.Z)<.026;
					if(InLane) { ++Bad; }
				}
			}
			TestEqual(TEXT("Finite, in bounds, valid materials and unobstructed approach vertices"),Bad,0);
			TestEqual(TEXT("Four hull finishes"),Slots,15);
			// Check the actual faces as well. A bulkhead can span the entire
			// centerline while all its vertices lie outside the approach.
			const auto& Solid=H->GetMeshRef();
			int Blocked=0;
			const int Arms=Style==K?FRandomStream(Seed).RandRange(3,5):2;
			for(int Bay=0;Bay<Arms;++Bay)
			{
				const FRotator Frame(0,Style==K?360.*Bay/Arms:0.,0);
				for(double Offset:{-.023,0.,.023})
				{
					const double Y=Offset+(Style==K?0.:(Bay?.213:-.213));
					const double Z=Style==K?-.031:0.;
					const FVector Start=Frame.RotateVector(FVector(.58,Y,Z))*D;
					const FVector End=Frame.RotateVector(FVector(Style==K?.256:.074,Y,Z))*D;
					for(int I:Solid.TriangleIndicesItr())
					{
						FVector A,B,C,Hit,Normal;
						Solid.GetTriVertices(I,A,B,C);
						if(FMath::SegmentTriangleIntersection(Start,End,A,B,C,Hit,Normal)) { ++Blocked; break; }
					}
				}
			}
			TestEqual(TEXT("Open center and flanking approach rays at every berth"),Blocked,0);
			if(Shapes.Num()==3) { TestTrue(TEXT("Repeatable geometry"),Shapes.Contains(Hash)); }
			Shapes.Add(Hash);
		}
		TestEqual(TEXT("Distinct seeds"),Shapes.Num(),3);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkOrionYardTest, "Slonk.Vessel.OrionYards",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkOrionYardTest::RunTest(const FString&)
{
	using namespace SlonkYards;
	const auto Trade=EStationStyle::OrionExchange, Depot=EStationStyle::OrionRefuge, Scrap=EStationStyle::OrionSalvage;
	TSet<uint32> Variants;
	for(int Seed:{65,80,66,81,67,82})
	{
		const auto Style=ForSpecies(TEXT("ORION"),Seed);
		TestTrue(TEXT("Stable Orion site"),Style==(Seed%5==0?Trade:Seed%5==1?Depot:Scrap));
		TestTrue(TEXT("Interceptor and role-specific lead"),
			Patrol(Style,0)==(Style==Depot?EStarshipClass::OrionPirate:EStarshipClass::OrionMerchant)
			&& Patrol(Style,1)==EStarshipClass::OrionInterceptor);
		const double D=180000.;
		uint32 Original=0;
		for(int Pass=0;Pass<2;++Pass)
		{
			auto* H=NewObject<UDynamicMesh>();
			auto* BeaconMesh=NewObject<UDynamicMesh>();
			auto* W=NewObject<UDynamicMesh>();
			Geometry(Style,Seed,D,H,BeaconMesh,W);
			int Invalid=0;
			uint32 Shape=0;
			for(auto* Part:{H,BeaconMesh,W})
			{
				const auto& Mesh=Part->GetMeshRef();
				TestTrue(TEXT("Populated mesh"),Mesh.TriangleCount()>0);
				for(int I:Mesh.TriangleIndicesItr())
				{
					const int Slot=Mesh.Attributes()->GetMaterialID()->GetValue(I);
					if(Slot<0 || Slot>(Part==H?6:0) || !(Mesh.GetTriArea(I)>.001)) { ++Invalid; }
					Shape=HashCombineFast(Shape,GetTypeHash(Slot));
				}
				for(int I:Mesh.VertexIndicesItr())
				{
					const FVector V=Mesh.GetVertex(I)/D;
					if(!(V.Size()<.60)) { ++Invalid; }
					Shape=HashCombineFast(Shape,GetTypeHash(V));
				}
			}
			TestEqual(TEXT("Material slots, bounds and triangle area"),Invalid,0);
			if(Pass) { TestEqual(TEXT("Repeatable cargo, layout and finish"),Shape,Original); continue; }
			Original=Shape;
			Variants.Add(Shape);
			const int Count=Style==Trade?FRandomStream(Seed).RandRange(3,5):1;
			const double Threshold=Style==Trade?.22:Style==Depot?.05:-.15;
			const auto& Solid=H->GetMeshRef();
			for(int Bay=0;Bay<Count;++Bay)
			{
				const FRotator Frame(0,360.*Bay/Count,0);
				for(double Y:{-.042,0.,.042})
				{
					for(double Z:{-.019,.019})
					{
						const FVector Start=Frame.RotateVector(FVector(.55,Y,Z))*D;
						const FVector End=Frame.RotateVector(FVector(Threshold,Y,Z))*D;
						bool Blocked=false;
						for(int I:Solid.TriangleIndicesItr())
						{
							FVector A,B,C,Hit,Normal;
							Solid.GetTriVertices(I,A,B,C);
							if(FMath::SegmentTriangleIntersection(Start,End,A,B,C,Hit,Normal)) { Blocked=true; break; }
						}
						TestFalse(TEXT("Berth approach unobstructed"),Blocked);
					}
				}
			}
		}
	}
	TestEqual(TEXT("Distinct sites"),Variants.Num(),6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkAndorianYardTest, "Slonk.Vessel.AndorianYards",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkAndorianYardTest::RunTest(const FString&)
{
	using namespace SlonkYards;
	const EStationStyle Styles[]={EStationStyle::AndorianRampart,EStationStyle::AndorianForge,EStationStyle::AndorianWatch};
	TSet<uint32> Variants;
	for(int Index=0;Index<19;++Index)
	{
		// 8484 combines near-maximum wing reach and elevation.
		const int Seed=Index==18?8484:90+Index;
		const int Kind=Seed%3;
		const EStationStyle Style=ForSpecies(TEXT("ANDORIAN"),Seed);
		TestTrue(TEXT("Andorian selection"),Style==Styles[Kind] && IsYard(Style));
		TestTrue(TEXT("Patrols"),Patrol(Style,0)==(Kind==2?EStarshipClass::AndorianPatrol:EStarshipClass::AndorianCruiser)
			&& Patrol(Style,1)==EStarshipClass::AndorianEscort);
		uint32 First=0;
		for(int Pass=0;Pass<2;++Pass)
		{
			const double Diameter=180000.;
			auto* HullPart=NewObject<UDynamicMesh>();
			auto* BluePart=NewObject<UDynamicMesh>();
			auto* WhitePart=NewObject<UDynamicMesh>();
			Geometry(Style,Seed,Diameter,HullPart,BluePart,WhitePart);
			uint32 Shape=0;
			int32 Invalid=0;
			bool HasOutboardStructure=false;
			for(auto* Part:{HullPart,BluePart,WhitePart})
			{
				const auto& Mesh=Part->GetMeshRef();
				TestTrue(TEXT("Hull and both lights populated"),Mesh.TriangleCount()>0);
				for(int I:Mesh.TriangleIndicesItr())
				{
					const int Slot=Mesh.Attributes()->GetMaterialID()->GetValue(I);
					if(Slot<0 || Slot>(Part==HullPart?4:0) || !(Mesh.GetTriArea(I)>.001)) { ++Invalid; }
					Shape=HashCombineFast(Shape,GetTypeHash(Slot));
				}
				for(int I:Mesh.VertexIndicesItr())
				{
					const FVector V=Mesh.GetVertex(I)/Diameter;
					if(Part==HullPart)
					{
						// Distinguish a raised battery, longer forge wing or outboard watch post
						// from cosmetic differences like window spacing or shell count.
						const double Lateral=FMath::Abs(V.Y);
						HasOutboardStructure |= Kind==0 ? (Lateral>.19 && Lateral<.28 && V.Z>.164)
							: Lateral>(Kind==1?.4:.45);
					}
					if(!(V.Size()<.61)) { ++Invalid; }
					Shape=HashCombineFast(Shape,GetTypeHash(V));
				}
			}
			TestEqual(TEXT("Reinforced silhouette follows seed"),HasOutboardStructure,(Seed&1)!=0);
			TestEqual(TEXT("Valid geometry and material indices"),Invalid,0);
			if(Pass) { TestEqual(TEXT("Reproduces seeded geometry"),Shape,First); continue; }
			First=Shape;
			Variants.Add(Shape);
			const double Thresholds[]={.135,-.106,0.};
			const double Beams[]={.038,.065,.026};
			const auto& Solid=HullPart->GetMeshRef();
			for(double Side:{-1.,0.,1.})
			{
				for(double Z:{-.022,0.,.022})
				{
					const double Y=Side*Beams[Kind];
					const FVector Start=FVector(.59,Y,Z)*Diameter;
					const FVector End=FVector(Thresholds[Kind],Y,Z)*Diameter;
					bool Blocked=false;
					for(int I:Solid.TriangleIndicesItr())
					{
						FVector A,B,C,Hit,Normal;
						Solid.GetTriVertices(I,A,B,C);
						if(FMath::SegmentTriangleIntersection(Start,End,A,B,C,Hit,Normal)) { Blocked=true; break; }
					}
					TestFalse(TEXT("Approach clear to lock"),Blocked);
				}
			}
		}
	}
	TestEqual(TEXT("Nineteen unique station layouts"),Variants.Num(),19);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkVulcanYardTest, "Slonk.Vessel.VulcanYards",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkVulcanYardTest::RunTest(const FString&)
{
	using namespace SlonkYards;
	const EStationStyle Sites[]={EStationStyle::VulcanConsulate,EStationStyle::VulcanShipyard,EStationStyle::VulcanObservatory};
	const double Faces[]={.155,-.249,.067};
	const double Diameter=180000.;
	TSet<uint32> Shapes;
	int32 BaseTriangles[3]={};
	float MinRoughness=1.f,MaxRoughness=0.f;
	TSet<uint32> Colors;
	for(int Seed=120;Seed<138;++Seed)
	{
		const int Kind=Seed%3;
		const auto Finish=SlonkVulcanYards::FinishFor(Seed);
		const auto Repeat=SlonkVulcanYards::FinishFor(Seed);
		TestTrue(TEXT("Stable copper finish"),Finish.Body==Repeat.Body && Finish.Trim==Repeat.Trim
			&& Finish.Recess==Repeat.Recess && Finish.Roughness==Repeat.Roughness);
		Colors.Add(Finish.Body.ToFColorSRGB().ToPackedARGB());
		MinRoughness=FMath::Min(MinRoughness,Finish.Roughness);
		MaxRoughness=FMath::Max(MaxRoughness,Finish.Roughness);
		const auto Style=ForSpecies(TEXT("VULCAN"),Seed);
		TestTrue(TEXT("Vulcan species routing"),Style==Sites[Kind] && IsYard(Style));
		TestTrue(TEXT("Vulcan patrol pair"),Patrol(Style,0)==EStarshipClass::VulcanCruiser
			&& Patrol(Style,1)==EStarshipClass::VulcanSurvey);
		// Conservatively reject even triangle bounds entering the central 198 m square channel.
		const FBox Channel(FVector(Faces[Kind]+.044,-.055,-.055)*Diameter,FVector(.61,.055,.055)*Diameter);
		uint32 First=0;
		for(int Pass=0;Pass<2;++Pass)
		{
			auto* Skin=NewObject<UDynamicMesh>();
			auto* Red=NewObject<UDynamicMesh>();
			auto* Amber=NewObject<UDynamicMesh>();
			Geometry(Style,Seed,Diameter,Skin,Red,Amber);
			uint32 Hash=0;
			int Invalid=0,Obstructions=0;
			int Markings=0;
			for(auto* Part:{Skin,Red,Amber})
			{
				const auto& Mesh=Part->GetMeshRef();
				TSet<int32> Slots;
				for(int I:Mesh.TriangleIndicesItr())
				{
					const int Slot=Mesh.Attributes()->GetMaterialID()->GetValue(I);
					Slots.Add(Slot);
					if(Slot<0 || Slot>(Part==Skin?4:0) || !(Mesh.GetTriArea(I)>.001)) { ++Invalid; }
					Hash=HashCombineFast(Hash,GetTypeHash(Slot));
					FVector A,B,C;
					Mesh.GetTriVertices(I,A,B,C);
					if(Channel.Intersect(FBox(EForceInit::ForceInit)+A+B+C)) { ++Obstructions; }
				}
				TestEqual(TEXT("All finishes populated"),Slots.Num(),Part==Skin?5:1);
				for(int I:Mesh.VertexIndicesItr())
				{
					const FVector V=Mesh.GetVertex(I)/Diameter;
					// Both engraved jambs carry amber dots outside the docking lane.
					if(Part==Amber && FMath::Abs(V.X-Faces[Kind]-.024)<.002 && FMath::Abs(V.Z)<.026
						&& FMath::Abs(FMath::Abs(V.Y)-.072)<.006)
					{
						Markings |= V.Y>0 ? 1 : 2;
					}
					if(!(V.Size()<.61)) { ++Invalid; }
					Hash=HashCombineFast(Hash,GetTypeHash(V));
				}
			}
			TestEqual(TEXT("Both port inscriptions lit"),Markings,3);
			TestEqual(TEXT("Valid station geometry"),Invalid,0);
			TestEqual(TEXT("Continuous clear approach to port"),Obstructions,0);
			if(Pass) { TestEqual(TEXT("Stable station and lights"),Hash,First); continue; }
			First=Hash;
			Shapes.Add(Hash);
			const int32 Count=Skin->GetMeshRef().TriangleCount();
			if(Seed<123) { BaseTriangles[Kind]=Count; }
			else if(Seed<126) { TestTrue(TEXT("Alternate layout adds rings"),Seed%2 ? Count>BaseTriangles[Kind] : Count<BaseTriangles[Kind]); }
		}
	}
	TestTrue(TEXT("Copper varies across seeds"),Colors.Num()>=12 && MaxRoughness-MinRoughness>.15f);
	TestEqual(TEXT("Unique Vulcan layouts"),Shapes.Num(),18);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTellariteYardTest, "Slonk.Vessel.TellariteYards",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkTellariteYardTest::RunTest(const FString&)
{
	using namespace SlonkYards;
	const EStationStyle Sites[]={EStationStyle::TellariteFoundry,EStationStyle::TellariteTerminal,EStationStyle::TellariteMine};
	const EStarshipClass Leaders[]={EStarshipClass::TellariteCruiser,EStarshipClass::TellariteFreighter,EStarshipClass::TellariteCruiser};
	const double Faces[]={.206,-.116,.153};
	const double Diameter=180000.;
	TSet<uint32> Shapes;
	int32 Counts[3][2][3]={};
	TSet<uint32> Structures;
	float Low=1.f,High=0.f;
	for(int Seed=150;Seed<168;++Seed)
	{
		const int Kind=Seed%3;
		const float Age=SlonkTellariteYards::Wear(Seed);
		Low=FMath::Min(Low,Age);
		High=FMath::Max(High,Age);
		const auto Style=ForSpecies(TEXT("TELLARITE"),Seed);
		TestTrue(TEXT("Tellarite species routing"),Style==Sites[Kind] && IsYard(Style));
		TestTrue(TEXT("Local traffic"),Patrol(Style,0)==Leaders[Kind] &&
			Patrol(Style,1)==(Kind==2?EStarshipClass::TellariteFreighter:EStarshipClass::TellariteTug));
		const FBox Lane(FVector(Faces[Kind]+.025,-.055,-.055)*Diameter,FVector(.61,.055,.055)*Diameter);
		uint32 First=0;
		for(int Pass=0;Pass<2;++Pass)
		{
			auto* Skin=NewObject<UDynamicMesh>();
			auto* Green=NewObject<UDynamicMesh>();
			auto* Amber=NewObject<UDynamicMesh>();
			Geometry(Style,Seed,Diameter,Skin,Green,Amber);
			int Invalid=0,Blocked=0,Guides=0;
			uint32 Hash=0,Structure=0;
			for(auto* Part:{Skin,Green,Amber})
			{
				const auto& Mesh=Part->GetMeshRef();
				TSet<int32> Slots;
				for(int I:Mesh.TriangleIndicesItr())
				{
					const int Slot=Mesh.Attributes()->GetMaterialID()->GetValue(I);
					Slots.Add(Slot);
					if(Slot<0 || Slot>(Part==Skin?5:0) || !(Mesh.GetTriArea(I)>.001)) { ++Invalid; }
					Hash=HashCombineFast(Hash,GetTypeHash(Slot));
					FVector A,B,C;
					Mesh.GetTriVertices(I,A,B,C);
					if(Lane.Intersect(FBox(EForceInit::ForceInit)+A+B+C)) { ++Blocked; }
				}
				TestEqual(TEXT("All hull and light finishes"),Slots.Num(),Part==Skin?6:1);
				for(int I:Mesh.VertexIndicesItr())
				{
					const FVector V=Mesh.GetVertex(I)/Diameter;
					if(!(V.Size()<.61)) { ++Invalid; }
					if(Part==Green && V.X>Faces[Kind]+.05 && V.Z<-.058) { Guides |= V.Y<0 ? 1 : 2; }
					Hash=HashCombineFast(Hash,GetTypeHash(V));
					if(Part==Skin) { Structure=HashCombineFast(Structure,GetTypeHash(V)); }
				}
			}
			TestEqual(TEXT("Paired guide lights"),Guides,3);
			TestEqual(TEXT("Valid bounded geometry"),Invalid,0);
			TestEqual(TEXT("Continuous clear approach"),Blocked,0);
			if(Pass) { TestEqual(TEXT("Repeatable geometry and finishes"),Hash,First); continue; }
			First=Hash;
			Shapes.Add(Hash);
			Structures.Add(Structure);
			Counts[Kind][Seed%2][(Seed/6)%3]=Skin->GetMeshRef().TriangleCount();
		}
	}
	for(const auto& Pair:Counts)
	{
		for(int I=0;I<3;++I) { TestTrue(TEXT("Heavy variant has additional machinery"),Pair[1][I]>Pair[0][I]); }
	}
	TestTrue(TEXT("Weathering varies"),Low>=0.f && High<=1.f && High-Low>.7f);
	TestEqual(TEXT("Variation independent of materials and lights"),Structures.Num(),18);
	TestEqual(TEXT("Unique Tellarite layouts"),Shapes.Num(),18);
	return true;
}
#endif
