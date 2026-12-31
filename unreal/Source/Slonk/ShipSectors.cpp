#include "ShipSectors.h"
#include "BorgCube.h"
#include "VesselDesign.h"
#include "UDynamicMesh.h"
#include "Components/DynamicMeshComponent.h"

namespace SlonkSectors
{
	FString FSector::Readout() const
	{
		return Integrity <= 0.f ? Id.ToString()+TEXT(" offline") :
			FString::Printf(TEXT("%s %d%%"),*Id.ToString(),FMath::Max(1,FMath::RoundToInt(Integrity*100.f)));
	}

	void FLayout::Build(const ASpaceVessel& Ship)
	{
		const auto* Craft=Cast<AProceduralStarship>(&Ship);
		const auto* Cube=Cast<ABorgCube>(&Ship);
		if (!Craft && !Cube) { return; }
		TMap<FName,float> Previous;
		const uint32 Key=HashCombineFast(HashCombineFast(GetTypeHash(Ship.Seed),GetTypeHash(Ship.SizeCm)),
			HashCombineFast(GetTypeHash(Ship.CivilizationSeed),Craft ? uint32(Craft->GetBuiltClass()) : 255u));
		if (Revision==Key) { Save(Previous); }
		Revision=Key;
		Sites.Reset();
		bDistributed=Cube!=nullptr;
		const double L=Ship.SizeCm;
		if (Cube)
		{
			// The actual hit plane is the collision skin above each recessed feed.
			static const TCHAR* Names[]={TEXT("Aft drive"),TEXT("Fore drive"),TEXT("Port cutter"),
				TEXT("Stbd cutter"),TEXT("Lower launcher"),TEXT("Upper launcher")};
			int32 I=0;
			for (const auto& Well : Cube->GetChambers())
			{
				FVector Position=Well.FeedCm;
				Position[I/2]=(I%2 ? .5 : -.5)*L;
				Sites.Add({Names[I],I<2 ? ESystem::Drive : ESystem::Weapons,Position,.103*L});
				++I;
			}
		}
		else
		{
			const auto& Mesh=Craft->Hull->GetDynamicMesh()->GetMeshRef();
			if (!Mesh.VertexCount()) { return; }
			const auto Box=Mesh.GetBounds();
			const FVector Span=Box.Max-Box.Min;
			// Prefer authored axes. For families without engine metadata, sample
			// the actual skin near the drive pods, bow and dorsal hull. This
			// avoids locking empty space inside a warbird or a ring drive.
			auto Place=[&](FName Id,ESystem System,const FVector& Hint,double Radius)
			{
				const FVector Goal=Box.Min+Span*Hint;
				double Best=TNumericLimits<double>::Max();
				FVector Aim=Goal;
				for (int32 V : Mesh.VertexIndicesItr())
				{
					const FVector P=Mesh.GetVertex(V);
					const double D=FVector::DistSquared(P,Goal);
					if (D>=Best) { continue; }
					if (Sites.ContainsByPredicate([&](const FSector& Other)
						{ return FVector::DistSquared(Other.Aim,P)<FMath::Square(.105*L); })) { continue; }
					Aim=P;
					Best=D;
				}
				if (Best<TNumericLimits<double>::Max()) { Sites.Add({Id,System,Aim,Radius*L}); }
			};
			for (int32 I=0; I<Craft->DriveZones.Num(); ++I)
			{
				const auto& Zone=Craft->DriveZones[I];
				const FVector Mid=(Zone.A+Zone.B)*.5;
				const FName Id=Craft->DriveZones.Num()==2 ? FName(Mid.Y<0. ? TEXT("Port drive") : TEXT("Stbd drive")) :
					FName(*FString::Printf(TEXT("Drive %d"),I+1));
				Sites.Add({Id,ESystem::Drive,Mid,FMath::Max(Zone.Radius,L*.06)});
			}
			const auto Type=Craft->GetBuiltClass();
			if (Craft->DriveZones.IsEmpty())
			{
				const bool Ring=SlonkDesign::IsVulcan(Type);
				const double X=SlonkDesign::IsWarbird(Type) ? .42 : Ring ? .37 : .17;
				Place(Ring ? TEXT("Port coil") : TEXT("Port drive"),ESystem::Drive,{X,.02,.5},.112);
				Place(Ring ? TEXT("Stbd coil") : TEXT("Stbd drive"),ESystem::Drive,{X,.98,.5},.112);
			}
			Place(SlonkDesign::IsKlingon(Type) || SlonkDesign::IsRomulan(Type) ? TEXT("Disruptors") : TEXT("Weapons"),
				ESystem::Weapons,{.98,.5,.58},.114);
			Place(TEXT("Shield grid"),ESystem::Shields,{SlonkDesign::IsKlingon(Type) ? .24 : .57,.5,.99},.118);
		}
		Restore(Previous);
	}

	int32 FLayout::Strike(const FVector& Local,float Penetration,float Capacity)
	{
		if (Penetration<=0.f || Capacity<=0.f) { return INDEX_NONE; }
		int32 Index=INDEX_NONE;
		double Best=1.;
		for (int32 I=0; I<Sites.Num(); ++I)
		{
			const FSector& Sector=Sites[I];
			const double Ratio=FVector::DistSquared(Sector.Aim,Local)/FMath::Square(Sector.Radius);
			if (Ratio<=Best) { Best=Ratio; Index=I; }
		}
		if (Index!=INDEX_NONE)
		{
			auto& Sector=Sites[Index];
			const float Cost=Capacity*(bDistributed ? .045f : .16f);
			Sector.Integrity=FMath::Max(0.f,Sector.Integrity-Penetration/Cost);
		}
		return Index;
	}

	float FLayout::Output(ESystem System) const
	{
		float Sum=0.f;
		int32 Count=0;
		for (const auto& Site : Sites)
		{
			if (Site.System==System) { Sum+=Site.Integrity; ++Count; }
		}
		return Count ? Sum/Count : 1.f;
	}

	void FLayout::Regenerate(float Seconds)
	{
		if (bDistributed && Seconds>0.f)
		{
			for (auto& Site : Sites) { Site.Integrity=FMath::Min(1.f,Site.Integrity+Seconds/90.f); }
		}
	}

	void FLayout::Repair(float Share)
	{
		for (auto& Site : Sites) { Site.Integrity=FMath::Lerp(Site.Integrity,1.f,FMath::Clamp(Share,0.f,1.f)); }
	}

	void FLayout::Save(TMap<FName,float>& Out) const
	{
		Out.Reset();
		for (const auto& Site : Sites) { if (Site.Integrity<1.f) { Out.Add(Site.Id,Site.Integrity); } }
	}

	void FLayout::Restore(const TMap<FName,float>& Saved)
	{
		for (auto& Site : Sites)
		{
			const float* Value=Saved.Find(Site.Id);
			Site.Integrity=Value && FMath::IsFinite(*Value) ? FMath::Clamp(*Value,0.f,1.f) : 1.f;
		}
	}
}
