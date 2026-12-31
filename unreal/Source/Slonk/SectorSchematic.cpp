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
		Block=Lcars::Rounded(FLinearColor::White,FVector4(3,3,3,3));
		Project(*Ship);
	}
	SetVisibility(ESlateVisibility::Visible);
}

void USectorSchematic::Project(const ASpaceVessel& Ship)
{
	Pins.Reset();
	MapBrush.SetResourceObject(nullptr);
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
	const double Scale=FMath::Min(364./FMath::Max(1.,Span.X),182./FMath::Max(1.,Span.Y));
	auto Plan=[&](FVector V)
	{
		const FVector P=V-(Bounds.Max+Bounds.Min)*.5;
		return FVector2D(213.+P.X*Scale,141.+P.Y*Scale);
	};
	for (const auto& Site : Ship.Sectors.Sites)
	{
		FVector2D P=Plan(Site.Aim);
		// Keep independently selectable pads even on narrow paired drives.
		for (const auto& Other : Pins)
		{
			if (FVector2D::Distance(P,Other)<36.) { P.Y=Other.Y+(P.Y>=Other.Y ? 36. : -36.); }
		}
		Pins.Add(P);
	}
	// Orthographic depth raster, in local Slate units. No capture camera,
	// render target, or repeated geometry work while the ship turns.
	constexpr int32 W=426,H=218;
	TArray<float> Depth;
	Depth.Init(-1.f,W*H);
	auto Vertex=[&](int32 Id)
	{
		const FVector V=Mesh.GetVertex(Id);
		return FVector(Plan(V)-FVector2D(0,32),(V.Z-Bounds.Min.Z)/FMath::Max(Span.Z,1.));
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
	MapBrush.SetResourceObject(Tex);
	MapBrush.DrawAs=ESlateBrushDrawType::Image;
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
		Revision!=Ship->Sectors.Revision || !Ship->Sectors.Sites.IsValidIndex(I)) { return false; }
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
	Rect(51,0,151,26,Periwinkle,2);
	Label(11,-1,TEXT("TAC"),Black);
	Label(62,-1,Borg ? TEXT("Chamber feeds") : TEXT("Sector targeting"),Black);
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
		Rect(0,32,426,218,FLinearColor::White,3,&MapBrush);
		Label(10,26,TEXT("DORSAL"),Lilac,12.f);
		Label(379,26,TEXT("FWD >"),Lilac,12.f);
	}
	for (int32 I=0; I<Pins.Num(); ++I)
	{
		const FVector2D P=Pins[I];
		const auto& Site=Sites[I];
		const auto Hue=Site.Power()==0.f ? Red : Site.Integrity<.99f ? Gold : Sky;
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
	Rect(297,257,130,31,Healing ? Green : Fault ? Red : Periwinkle,3);
	Label(309,258,Healing ? TEXT("Regenerating") : Fault ? TEXT("Emergency") : TEXT("Select site"),Black,14.f);
	return Base+9;
}
