#include "SectorSchematic.h"
#include "BorgCube.h"
#include "LcarsTheme.h"
#include "Orders.h"
#include "StarshipPawn.h"
#include "StarshipWeaponsComponent.h"
#include "Components/DynamicMeshComponent.h"
#include "Engine/Texture2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "UDynamicMesh.h"

void USectorSchematic::Observe(AStarshipPawn* Observer)
{
	auto* Arms=Observer ? Observer->Weapons.Get() : nullptr;
	auto* Ship=Arms && Arms->CanSelectSector() ? Cast<ASpaceVessel>(Arms->LockedTarget.Get()) : nullptr;
	if (!Ship || Ship->Sectors.Sites.IsEmpty())
	{
		Pilot.Reset();
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	Pilot=Observer;
	if (Target.Get()!=Ship || Revision!=Ship->Sectors.Revision)
	{
		Target=Ship;
		Revision=Ship->Sectors.Revision;
		Hover=INDEX_NONE;
		bSide=false;
		MapBrush.SetResourceObject(nullptr);
		SideBrush.SetResourceObject(nullptr);
		Block=Lcars::Rounded(FLinearColor::White,FVector4(3,3,3,3));
		Project(*Ship);
	}
	SetVisibility(ESlateVisibility::Visible);
}

void USectorSchematic::Project(const ASpaceVessel& Ship)
{
	Pins.Reset();
	Anchors.Reset();
	if (const auto* Cube=Cast<ABorgCube>(&Ship))
	{
		// Opposing faces share a projection axis. Show the feed in each
		// face's own coordinate system, ordered as in the tactical rows.
		int32 I=0;
		for (const auto& Well : Cube->GetChambers())
		{
			const FVector P=Well.FeedCm/Ship.SizeCm;
			Pins.Add({81.+132.*(I/2)+P[(I/2+1)%3]*81.,80.+110.*(I%2)-P[(I/2+2)%3]*81.});
			++I;
		}
		return;
	}
	const auto& Mesh=Ship.Hull->GetDynamicMesh()->GetMeshRef();
	if (!Mesh.TriangleCount()) { return; }
	const auto Bounds=Mesh.GetBounds();
	const FVector Span=Bounds.Max-Bounds.Min;
	const double Scale=FMath::Min(354./FMath::Max(1.,Span.X),
		(bSide ? 108. : 171.)/FMath::Max(1.,bSide ? Span.Z : Span.Y));
	auto Plan=[&](FVector V)
	{
		const FVector P=V-(Bounds.Max+Bounds.Min)*.5;
		return FVector2D(213.+P.X*Scale,141.+(bSide ? -P.Z : P.Y)*Scale);
	};
	for (const auto& Site : Ship.Sectors.Sites)
	{
		const FVector2D Anchor=Plan(Site.Aim);
		Anchors.Add(Anchor);
		FVector2D Ideal=Anchor;
		if (bSide)
		{
			// Split coincident left/right hardware across two leader rails.
			const bool Above=Site.System==SlonkSectors::ESystem::Shields ||
				(Site.System!=SlonkSectors::ESystem::Launcher && Site.Aim.Y<0.);
			Ideal.Y=Above ? 57. : 225.;
		}
		FVector2D Pin=Ideal;
		auto Clear=[&](FVector2D At)
		{
			return At.X>=23. && At.X<=403. && At.Y>=50. && At.Y<=232. &&
				!Pins.ContainsByPredicate([&](const FVector2D& P)
				{
					return FMath::Abs(P.X-At.X)<41. && FMath::Abs(P.Y-At.Y)<41.;
				});
		};
		// Search nearest free pad. Keep the leader anchored on the real site.
		for (int32 Step=1; !Clear(Pin) && Step<100; ++Step)
		{
			const double D=Step*4.;
			for (const auto Offset : {FVector2D(-D,0),FVector2D(D,0),FVector2D(0,-D),FVector2D(0,D)})
			{
				if (bSide && Offset.Y!=0.) { continue; }
				if (Clear(Ideal+Offset)) { Pin=Ideal+Offset; break; }
			}
		}
		Pins.Add(Pin);
	}
	FSlateBrush& Chart=bSide ? SideBrush : MapBrush;
	if (Chart.GetResourceObject()) { return; }
	// Orthographic depth raster, in local Slate units. No capture camera,
	// render target, or repeated geometry work while the ship turns.
	constexpr int32 W=426,H=218;
	TArray<float> Depth;
	Depth.Init(-1.f,W*H);
	auto Vertex=[&](int32 Id)
	{
		const FVector V=Mesh.GetVertex(Id);
		const double DepthAt=bSide ? (Bounds.Max.Y-V.Y)/FMath::Max(Span.Y,1.) :
			(V.Z-Bounds.Min.Z)/FMath::Max(Span.Z,1.);
		return FVector(Plan(V)-FVector2D(0,32),DepthAt);
	};
	for (int32 Id : Mesh.TriangleIndicesItr())
	{
		const auto Tri=Mesh.GetTriangle(Id);
		const FVector A=Vertex(Tri.A),B=Vertex(Tri.B),C=Vertex(Tri.C);
		const FVector U=B-A,V=C-A;
		const double Det=U.X*V.Y-U.Y*V.X;
		if (FMath::Abs(Det)<1.e-7) { continue; }
		const int32 X0=FMath::Max(0,FMath::CeilToInt(FMath::Min3(A.X,B.X,C.X)));
		const int32 X1=FMath::Min(W-1,FMath::FloorToInt(FMath::Max3(A.X,B.X,C.X)));
		const int32 Y0=FMath::Max(0,FMath::CeilToInt(FMath::Min3(A.Y,B.Y,C.Y)));
		const int32 Y1=FMath::Min(H-1,FMath::FloorToInt(FMath::Max3(A.Y,B.Y,C.Y)));
		for (int32 Y=Y0; Y<=Y1; ++Y)
		{
			for (int32 X=X0; X<=X1; ++X)
			{
				const double S=((X-A.X)*V.Y-(Y-A.Y)*V.X)/Det;
				const double T=((Y-A.Y)*U.X-(X-A.X)*U.Y)/Det;
				if (S<0. || T<0. || S+T>1.) { continue; }
				float& D=Depth[X+W*Y];
				D=FMath::Max(D,float(A.Z+U.Z*S+V.Z*T));
			}
		}
	}
	auto* Tex=UTexture2D::CreateTransient(W,H,PF_B8G8R8A8);
	auto& Data=Tex->GetPlatformData()->Mips[0].BulkData;
	auto* Pixels=static_cast<FColor*>(Data.Lock(LOCK_READ_WRITE));
	FMemory::Memzero(Pixels,W*H*sizeof(FColor));
	for (int32 I=W+1; I<W*(H-1)-1; ++I)
	{
		if (Depth[I]<0.f) { continue; }
		const float Edge=Depth[I]-FMath::Min(FMath::Min(Depth[I-1],Depth[I+1]),FMath::Min(Depth[I-W],Depth[I+W]));
		const int32 Tone=FMath::FloorToInt(Depth[I]*9.f)*9;
		Pixels[I]=Edge>.054f ? FColor(164,206,255) : FColor(40+Tone,53+Tone,98+Tone);
	}
	Data.Unlock();
	Tex->NeverStream=true;
	Tex->UpdateResource();
	Chart.SetResourceObject(Tex);
	Chart.DrawAs=ESlateBrushDrawType::Image;
}

int32 USectorSchematic::Hit(FVector2D Point) const
{
	double Best=24.*24.;
	int32 Found=INDEX_NONE;
	for (int32 I=0; I<Pins.Num(); ++I)
	{
		const double D=FVector2D::DistSquared(Point,Pins[I]);
		if (D<Best) { Best=D; Found=I; }
	}
	return Found;
}

bool USectorSchematic::SelectAt(FVector2D Point)
{
	const int32 I=Hit(Point);
	auto* Ship=Target.Get();
	auto* Us=Pilot.Get();
	if (!Us || !Us->Weapons || !Ship || Us->Weapons->LockedTarget!=Ship ||
		Revision!=Ship->Sectors.Revision || !Us->Weapons->CanSelectSector()) { return false; }
	if (!Ship->IsA<ABorgCube>() && Point.Y>=0. && Point.Y<30. && Point.X>=51. && Point.X<=204.)
	{
		Hover=INDEX_NONE;
		const bool Requested=Point.X>=128.;
		if (Requested!=bSide) { bSide=Requested; Project(*Ship); }
		return true;
	}
	if (!Ship->Sectors.Sites.IsValidIndex(I)) { return false; }
	return SlonkOrders::Give(*Us,SlonkOrders::FOrder(TEXT("target.sector"),Ship,I+1),false);
}

FReply USectorSchematic::NativeOnMouseButtonDown(const FGeometry& Geo,const FPointerEvent& Event)
{
	if (Event.GetEffectingButton()!=EKeys::LeftMouseButton) { return Super::NativeOnMouseButtonDown(Geo,Event); }
	SelectAt(Geo.AbsoluteToLocal(Event.GetScreenSpacePosition()));
	return FReply::Handled();
}

FReply USectorSchematic::NativeOnMouseMove(const FGeometry& Geo,const FPointerEvent& Event)
{
	Hover=Hit(Geo.AbsoluteToLocal(Event.GetScreenSpacePosition()));
	return FReply::Handled();
}

void USectorSchematic::NativeOnMouseLeave(const FPointerEvent& Event)
{
	Hover=INDEX_NONE;
	Super::NativeOnMouseLeave(Event);
}

int32 USectorSchematic::NativePaint(const FPaintArgs& Args,const FGeometry& Geo,const FSlateRect& Clip,
	FSlateWindowElementList& Out,int32 Base,const FWidgetStyle& Style,bool Enabled) const
{
	using namespace Lcars;
	Base=Super::NativePaint(Args,Geo,Clip,Out,Base,Style,Enabled);
	const auto* Ship=Target.Get();
	const auto* Us=Pilot.Get();
	if (!Ship || !Us || !Us->Weapons || Us->Weapons->LockedTarget!=Ship || !Us->Weapons->CanSelectSector() ||
		Ship->Sectors.Revision!=Revision || Pins.Num()!=Ship->Sectors.Sites.Num()) { return Base; }
	const auto& Sites=Ship->Sectors.Sites;
	const int32 Pick=Us->Weapons->SectorNumber()-1;
	const bool Borg=Ship->IsA<ABorgCube>();
	const bool Healing=Ship->IsRegenerating();
	const int32 Transfer=Ship->Sectors.CrossfeedBank();
	const FLinearColor Crossfeed(.14f,.96f,.72f);
	auto Rect=[&](double X,double Y,double W,double H,FLinearColor Color,int32 Z,const FSlateBrush* Brush=nullptr)
	{
		FSlateDrawElement::MakeBox(Out,Base+Z,Geo.ToPaintGeometry(FVector2f(float(W),float(H)),
			FSlateLayoutTransform(FVector2f(float(X),float(Y)))),Brush ? Brush : &Block,ESlateDrawEffect::None,Color);
	};
	auto Label=[&](double X,double Y,FString Text,FLinearColor Color,float Size=14.f)
	{
		FSlateDrawElement::MakeText(Out,Base+9,Geo.ToPaintGeometry(FVector2f(410.f,27.f),
			FSlateLayoutTransform(FVector2f(float(X),float(Y)))),Text.ToUpper(),CapsFont(Size,true),ESlateDrawEffect::None,Color);
	};
	Rect(0,0,Width,Height,Panel,1);
	Rect(0,0,47,26,Tan,2);
	if (Borg)
	{
		Rect(51,0,151,26,Periwinkle,2);
		Label(62,-1,TEXT("Chamber feeds"),Black);
	}
	else
	{
		Rect(51,0,74,26,bSide ? Lilac : Orange,2);
		Rect(129,0,74,26,bSide ? Orange : Lilac,2);
		Label(67,-1,TEXT("Plan"),Black);
		Label(147,-1,TEXT("Side"),Black);
	}
	Label(11,-1,TEXT("TAC"),Black);
	FString Name=Ship->GetDisplayName().ToUpper().Left(26);
	const auto Measure=FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const auto NameFont=CapsFont(14.f,true);
	while (!Name.IsEmpty() && Measure->Measure(Name,NameFont).X>170.f) { Name.LeftChopInline(1); }
	Label(216,-1,Name,Peach);
	Rect(392,0,35,26,Peach,2);
	if (Borg)
	{
		static const TCHAR* Faces[]={TEXT("AFT"),TEXT("FORE"),TEXT("PORT"),TEXT("STBD"),TEXT("LOWER"),TEXT("UPPER")};
		for (int32 I=0; I<Pins.Num() && I<6; ++I)
		{
			const int32 X=33+132*(I/2),Y=33+110*(I%2);
			Rect(X,Y,96,96,I==Pick ? Orange : Lilac,2);
			Rect(X+2,Y+2,92,92,WellOn,3);
			for (int32 J=1; J<5; ++J)
			{
				Rect(X+19*J,Y+2,1,92,Rule,4);
				Rect(X+2,Y+19*J,92,1,Rule,4);
			}
			Label(X+5,Y+69,Faces[I],Sky,12.f);
		}
	}
	else
	{
		for (int32 X=13; X<Width; X+=40) { Rect(X,32,1,218,Well,2); }
		for (int32 Y=41; Y<250; Y+=40) { Rect(9,Y,409,1,Well,2); }
		Rect(0,32,426,218,FLinearColor::White,3,bSide ? &SideBrush : &MapBrush);
		if (bSide)
		{
			if (!Pins.ContainsByPredicate([](FVector2D P){ return P.X<78. && P.Y<100.; })) { Label(9,45,TEXT("PORT"),Lilac,11.f); }
			if (!Pins.ContainsByPredicate([](FVector2D P){ return P.X<78. && P.Y>160.; })) { Label(9,213,TEXT("STBD"),Lilac,11.f); }
		}
		const auto PG=Geo.ToPaintGeometry();
		auto Wire=[&](FVector2D A,FVector2D B,FLinearColor Tint,float Thickness)
		{
			FSlateDrawElement::MakeLines(Out,Base+4,PG,{FVector2f(A),FVector2f(B)},ESlateDrawEffect::None,Tint,true,Thickness);
		};
		for (int32 I=0; I<Anchors.Num(); ++I)
		{
			const FVector2D A=Anchors[I];
			const auto& Site=Sites[I];
			if (FVector2D::Distance(Pins[I],A)>12.)
			{
				const auto LeaderColor=I==Pick ? Orange : Sky;
				Wire(A,Pins[I],Panel,4.f);
				Wire(A,Pins[I],LeaderColor,1.5f);
				Rect(A.X-3,A.Y-3,6,6,LeaderColor,5);
			}
			for (int32 Feed=0; Feed<2 && Feed<Anchors.Num(); ++Feed)
			{
				const bool Bridged=I==Transfer;
				if (Bridged ? Feed!=Ship->Sectors.DonorDrive() :
					!(Site.Feeds & (1<<Feed)) || Sites[Feed].LocalPower()>=.5f) { continue; }
				const FVector2D From=Pins[Feed],To=Pins[I];
				const auto Tint=Bridged ? Crossfeed : Site.Power()<=0.f ? Red : Gold;
				const double T=FMath::Frac(GetWorld()->GetTimeSeconds()*1.25);
				// Keep active circuits clear of the row of elevation markers.
				const double Lane=From.Y<141. ? 1. : -1.;
				const FVector2D Bend((From.X+To.X)*.5,(From.Y+To.Y)*.5+
					(bSide && From.Y==To.Y ? Lane*(Site.Feeds==3 ? 25. : 52.) : 0.));
				const auto Dot=T<.5 ? FMath::Lerp(From,Bend,T*2.) : FMath::Lerp(Bend,To,T*2.-1.);
				Wire(From,Bend,Panel,4.f);
				Wire(Bend,To,Panel,4.f);
				Wire(From,Bend,Tint,1.5f);
				Wire(Bend,To,Tint,1.5f);
				Rect(Dot.X-3,Dot.Y-3,6,6,Tint,5);
			}
		}
	}
	for (int32 I=0; I<Pins.Num(); ++I)
	{
		const FVector2D P=Pins[I];
		const auto& Site=Sites[I];
		const auto Hue=I==Transfer ? Crossfeed : Site.Power()==0.f ? Red : Site.Power()<.99f ? Gold : Sky;
		if (I==Pick || I==Hover) { Rect(P.X-19,P.Y-19,38,38,I==Hover ? Peach : Orange,5); }
		Rect(P.X-16,P.Y-16,32,32,Black,6);
		Rect(P.X-13,P.Y-13,26,22,Hue,7);
		Label(P.X-4,P.Y-17,FString::FromInt(I+1),Black,15.f);
		if (Site.Power()>0.f) { Rect(P.X-13,P.Y+11,26*Site.Power(),3,Hue,7); }
	}
	const int32 Focus=Sites.IsValidIndex(Hover) ? Hover : Pick;
	const bool Fault=Sites.IsValidIndex(Focus) && Sites[Focus].Power()==0.f;
	Rect(0,257,89,31,Hover!=INDEX_NONE ? Peach : Orange,3);
	Label(12,258,Hover!=INDEX_NONE ? TEXT("Select") : TEXT("Locked"),Black);
	Label(102,258,Sites.IsValidIndex(Focus) ? Sites[Focus].Readout() : FString(TEXT("Center mass")),Peach);
	const bool Limited=Sites.ContainsByPredicate([](const auto& S){ return S.IsStarved(); });
	const bool Isolated=Sites.ContainsByPredicate([](const auto& S){ return S.IsStarved() && S.Power()==0.f; });
	const bool Yard=Ship->IsUnderRepair();
	const bool Bridging=Transfer!=INDEX_NONE;
	Rect(297,257,130,31,Yard || Healing ? Green : Bridging ? Crossfeed :
		Isolated || Fault ? Red : Limited ? Gold : Periwinkle,3);
	const FString Status=Yard ? FString::Printf(TEXT("Yard  %d%%"),FMath::FloorToInt(100.f*Ship->Health/Ship->MaxHealth)) :
		Healing ? TEXT("Regenerating") : Bridging ? TEXT("Crossfeed") : Isolated ? TEXT("Bus failure") :
		Limited ? TEXT("Load shed") : Fault ? TEXT("Emergency") : TEXT("Select site");
	Label(308,258,Status,Black,14.f);
	return Base+9;
}
