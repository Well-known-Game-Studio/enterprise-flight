#include "ShipSectors.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "BorgCube.h"
#include "ShipMind.h"
#include "VesselDesign.h"
#include "UDynamicMesh.h"
#include "Components/DynamicMeshComponent.h"

namespace SlonkSectors
{
	FString FSector::Readout() const
	{
		if (Power()<=0.f) { return Id.ToString()+(IsStarved() ? TEXT(" no feed") : TEXT(" offline")); }
		return FString::Printf(TEXT("%s %d%%"),*Id.ToString(),FMath::Max(1,FMath::RoundToInt(Power()*100.f)));
	}

	void FLayout::Build(const ASpaceVessel& Ship)
	{
		const auto* Craft=Cast<AProceduralStarship>(&Ship);
		const auto* Cube=Cast<ABorgCube>(&Ship);
		if (!Craft && !Cube) { return; }
		TMap<FName,float> Previous;
		const uint32 Key=HashCombineFast(HashCombineFast(GetTypeHash(Ship.Seed),GetTypeHash(Ship.SizeCm)),
			HashCombineFast(GetTypeHash(Ship.CivilizationSeed),Craft ? uint32(Craft->GetBuiltClass()) : 255u));
		const bool Same=Revision==Key;
		const float Elapsed=Same ? IsolatedSeconds : 0.f;
		if (Same) { Save(Previous); }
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
				Sites.Add({Names[I],I<2 ? ESystem::Drive : I<4 ? ESystem::Beam : ESystem::Launcher,Position,.103*L});
				++I;
			}
		}
		else
		{
			const auto& Mesh=Craft->Hull->GetDynamicMesh()->GetMeshRef();
			if (!Mesh.VertexCount()) { return; }
			const auto Box=Mesh.GetBounds();
			const FVector Span=Box.Max-Box.Min;
			// Local generator coordinates use fractions of working length. Snap
			// to the seeded collision hull, including on ships with moving trim.
			auto BoundsPoint=[&](double X,double Y,double Z) { return Box.Min+Span*FVector(X,Y,Z); };
			auto Place=[&](FName Id,ESystem System,const FVector& Goal,double Radius)
			{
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
			const bool Ring=SlonkDesign::IsVulcan(Type);
			FVector Engine=BoundsPoint(.17,.98,.5);
			FVector Battery=BoundsPoint(.98,.5,.58);
			FVector Grid=BoundsPoint(.57,.5,.99);
			FVector Bank=BoundsPoint(.76,.82,.68);
			if (SlonkDesign::IsKlingon(Type))
			{
				Battery=FVector(.484,0,-.032)*L; // concentric muzzle below the command pod
				Grid=FVector(-.266,0,.15)*L;
				Bank=BoundsPoint(.36,.85,.56);
			}
			else if (SlonkDesign::IsFleetClass(Type))
			{
				Battery=BoundsPoint(.92,.5,.38);
				Bank=BoundsPoint(.81,.83,.78);
				Grid=BoundsPoint(.68,.5,.98);
			}
			else if (SlonkDesign::IsRomulan(Type))
			{
				const bool Warbird=SlonkDesign::IsWarbird(Type);
				const bool Classic=Type==EStarshipClass::RomulanBirdOfPrey;
				Engine=BoundsPoint(Warbird ? .42 : Classic ? .63 : .24,.98,Classic ? .87 : .5);
				Grid=BoundsPoint(Warbird ? .43 : .56,.5,.99);
				Bank=Type==EStarshipClass::RomulanEscort ? FVector(.39,.196,-.031)*L :
					Warbird ? FVector(.31,.116,.05)*L : BoundsPoint(.78,.68,.59);
			}
			else if (SlonkDesign::IsOrion(Type))
			{
				const bool Pirate=Type==EStarshipClass::OrionPirate;
				const double Beam=Type==EStarshipClass::OrionInterceptor ? .125 :
					(Pirate ? .227+.042*(uint32(Ship.Seed)%3) : .126+.009*(uint32(Ship.Seed)%3));
				Engine=FVector(-.357,Beam,0.)*L;
				// The raider's forward claws are salvage tools. Aim at a swivel instead.
				if (Pirate)
				{
					Bank=FVector(.104,Beam,.09)*L;
					Battery=FVector(.20,0,-.05)*L;
				}
				else { Bank=BoundsPoint(.65,.76,.6); }
				Grid=FVector(Pirate ? -.02 : .21,0.,.16)*L;
			}
			else if (SlonkDesign::IsAndorian(Type))
			{
				const double Root=Type==EStarshipClass::AndorianEscort ? -.145 :
					Type==EStarshipClass::AndorianPatrol ? -.287 : -.234;
				constexpr double Offsets[]={-.067,.028,.125};
				Engine=FVector((Root+Offsets[uint32(Ship.Seed)%3])*L,Box.Max.Y,0.);
				Battery=BoundsPoint(.91,.5,.4);
				Bank=FVector(.13,Engine.Y/L*.73,.02)*L;
				Grid=FVector(-.29,0,.095)*L;
			}
			else if (Ring)
			{
				const double Axis=Type==EStarshipClass::VulcanLaunch ? -.245 :
					Type==EStarshipClass::VulcanSurvey ? -.089 : SlonkDesign::VulcanPivotX;
				Engine=FVector(Axis,.24,0.)*L;
				Battery=FVector(.43,0,-.02)*L;
				Bank=FVector(.29,.105,.03)*L;
				Grid=FVector(.16,0,.13)*L;
			}
			else if (SlonkDesign::IsTellarite(Type))
			{
				Engine=FVector(-.373*L,Box.Max.Y,0.);
				Battery=BoundsPoint(.94,.5,.36);
				Bank=BoundsPoint(.78,.79,.48);
				Grid=FVector(-.13,0,.22)*L;
			}
			if (Craft->DriveZones.IsEmpty())
			{
				Place(Ring ? TEXT("Port coil") : TEXT("Port drive"),ESystem::Drive,{Engine.X,-Engine.Y,Engine.Z},.112);
				Place(Ring ? TEXT("Stbd coil") : TEXT("Stbd drive"),ESystem::Drive,Engine,.112);
			}
			const auto Fit=SlonkMind::NatureOf(Type,Ship.Seed);
			if (Fit.TorpedoDamage>0.f) { Place(TEXT("Fore tube"),ESystem::Launcher,Battery,.09); }
			Place(TEXT("Shield grid"),ESystem::Shields,Grid,.118);
			if (Fit.BeamDps>0.f)
			{
				Place(TEXT("Port bank"),ESystem::Beam,{Bank.X,-FMath::Abs(Bank.Y),Bank.Z},.086);
				Place(TEXT("Stbd bank"),ESystem::Beam,{Bank.X,FMath::Abs(Bank.Y),Bank.Z},.086);
			}
		}
		// Drive order is authored by the generator. Do not assume port first.
		if (Sites.Num()>=2 && Sites[0].System==ESystem::Drive && Sites[1].System==ESystem::Drive)
		{
			const uint8 Port=Sites[0].Aim.Y<Sites[1].Aim.Y ? 1 : 2;
			for (auto& Site : Sites)
			{
				if (Site.System==ESystem::Drive) { continue; }
				Site.Feeds=bDistributed || Site.System!=ESystem::Beam ? 3 : Site.Id==TEXT("Port bank") ? Port : 3-Port;
			}
		}
		Restore(Previous);
		if (Same && Elapsed>0.f && FailedDrive!=INDEX_NONE)
		{
			IsolatedSeconds=Elapsed;
			Distribute(3.f,false);
		}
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
			if (Site.System==System) { Sum+=Site.Power(); ++Count; }
		}
		if (Count) { return Sum/Count; }
		return !Sites.IsEmpty() && (System==ESystem::Beam || System==ESystem::Launcher) ? 0.f : 1.f;
	}

	float FLayout::BeamSolution(const FVector& LocalDirection,FVector& Muzzle) const
	{
		const bool Broadside=FMath::Abs(LocalDirection.Y)>.28 && !bDistributed;
		float Sum=0.f,Best=-1.f;
		int32 Count=0;
		for (const auto& Site : Sites)
		{
			if (Site.System!=ESystem::Beam || (Broadside && (Site.Id==TEXT("Port bank"))!=(LocalDirection.Y<0.))) { continue; }
			const float Available=Site.Power();
			const float Rank=Available+(Site.Aim.Y*LocalDirection.Y>0. ? .001f : 0.f);
			if (Available>0.f && Rank>Best) { Muzzle=Site.Aim; Best=Rank; }
			Sum+=Available;
			++Count;
		}
		return Count ? Sum/Count : Sites.IsEmpty() ? 1.f : 0.f;
	}

	void FLayout::RoutePower(float Seconds)
	{
		Distribute(Seconds,true);
	}

	void FLayout::Distribute(float Seconds,bool bAdvance)
	{
		if (Sites.Num()<2 || Seconds<=0.f) { return; }
		// Converters have headroom down to half integrity. An isolated bus
		// runs down first, then shared loads discharge their longer reserves.
		const float A=FMath::Min(1.f,2.f*Sites[0].LocalPower());
		const float B=FMath::Min(1.f,2.f*Sites[1].LocalPower());
		const float Shared=FMath::Min(1.f,(A+B)*(bDistributed ? .8f : .6f));
		// An intact opposing converter can lend power after isolation.
		// Count only simulation time, never a restore or a yard step.
		const int32 Lost=bDistributed ? INDEX_NONE : A==0.f && B==1.f ? 0 : B==0.f && A==1.f ? 1 : INDEX_NONE;
		const int32 Bank=Lost==INDEX_NONE ? INDEX_NONE : Sites.IndexOfByPredicate([Lost](const FSector& S)
		{
			return S.System==ESystem::Beam && S.Feeds==(1<<Lost) && S.LocalPower()>0.f;
		});
		if (Lost!=FailedDrive || Bank==INDEX_NONE) { IsolatedSeconds=0.f; }
		FailedDrive=Lost;
		const float Before=IsolatedSeconds;
		if (bAdvance && Bank!=INDEX_NONE) { IsolatedSeconds=FMath::Min(5.f,IsolatedSeconds+Seconds); }
		ReceivingBank=IsolatedSeconds>=4.f ? Bank : INDEX_NONE;
		const float Transfer=ReceivingBank==INDEX_NONE ? 0.f : FMath::Min(.35f,Sites[ReceivingBank].LocalPower());
		for (auto& Site : Sites)
		{
			if (!Site.Feeds) { continue; }
			const float Direct=Site.Feeds==3 ? Shared : Site.Feeds==1 ? A : B;
			const float Speed=Site.Feeds==3 ? .48f : 1.25f;
			const float Delay=bAdvance ? FMath::Clamp(4.f-Before,0.f,Seconds) : 0.f;
			if (Delay>0.f) { Site.Supply=FMath::FInterpConstantTo(Site.Supply,Direct,Delay,Speed); }
			float Goal=Direct;
			if (Transfer>0.f && Site.Feeds!=3)
			{
				Goal=Direct==0.f ? Transfer : 1.f-Transfer;
			}
			Site.Supply=FMath::FInterpConstantTo(Site.Supply,Goal,Seconds-Delay,Speed);
		}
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
		Distribute(3.f,false);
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
			// R142/143 stored a single battery for all conventional weapons.
			if (!Value && !bDistributed && (Site.System==ESystem::Beam || Site.System==ESystem::Launcher))
			{
				Value=Saved.Find(TEXT("Weapons"));
				if (!Value) { Value=Saved.Find(TEXT("Disruptors")); }
			}
			Site.Integrity=Value && FMath::IsFinite(*Value) ? FMath::Clamp(*Value,0.f,1.f) : 1.f;
		}
		IsolatedSeconds=0.f;
		Distribute(3.f,false);
	}
}


bool ASpaceVessel::IsRegenerating() const
{
	return SinceStruck>8.f && IsA<ABorgCube>() && !IsDying() &&
		Sectors.Sites.ContainsByPredicate([](const auto& Site){ return Site.Integrity<1.f; });
}

void ASpaceVessel::RefreshSectorPower(bool bRebuilt)
{
	// Match sector_power.hlsl. Update only on a breaker change or a visible
	// step in repair. A rebuilt mesh may have acquired a new set of MIDs.
	const int32 Count=FMath::Min(6,Sectors.Sites.Num());
	uint64 Signature=0;
	for (int32 I=0; I<Count; ++I)
	{
		Signature |= uint64(FMath::CeilToInt(100.f*(1.f-Sectors.Sites[I].Power()))) << (8*I);
	}
	const bool Healing=Signature && IsRegenerating();
	if (Healing) { Signature |= uint64(1)<<48; }
	if (Signature==LastSectorPower && (!bRebuilt || !Signature)) { return; }
	LastSectorPower=Signature;
	const auto* Cube=Cast<ABorgCube>(this);
	static const FName Hub[]={TEXT("SectorHub0"),TEXT("SectorHub1"),TEXT("SectorHub2"),
		TEXT("SectorHub3"),TEXT("SectorHub4"),TEXT("SectorHub5")};
	FLinearColor Loss[2]={FLinearColor::Black,FLinearColor::Black};
	FLinearColor Reach[2]={FLinearColor::Black,FLinearColor::Black};
	FLinearColor Center[6];
	FLinearColor Span=FLinearColor::Black;
	if (const auto* Craft=Cast<AProceduralStarship>(this); Craft && Craft->DriveZones.Num()==2)
	{
		for (int32 I=0; I<2; ++I)
		{
			const auto& Zone=Craft->DriveZones[I];
			Span.Component(I)=float(FMath::Abs(Zone.B.X-Zone.A.X)*.5);
		}
		Span.B=float(1./FMath::Max(1.,Craft->DriveZones[0].Radius*1.1));
	}
	for (int32 I=0; I<Count; ++I)
	{
		const auto& Site=Sectors.Sites[I];
		const FVector P=Cube && Cube->GetChambers().IsValidIndex(I) ? Cube->GetChambers()[I].FeedCm : Site.Aim;
		Center[I]=FLinearColor(float(P.X),float(P.Y),float(P.Z));
		Loss[I/3].Component(I%3)=(Healing ? -1.f : 1.f)*(1.f-Site.Power());
		Reach[I/3].Component(I%3)=float(1./FMath::Max(Site.Radius*1.85,SizeCm*.175));
	}
	for (auto* Part : {Hull.Get(),Glow.Get(),GlowWarm.Get()})
	{
		if (!Part) { continue; }
		for (int32 Slot=0; Slot<Part->GetNumMaterials(); ++Slot)
		{
			auto* Mat=Cast<UMaterialInstanceDynamic>(Part->GetMaterial(Slot));
			if (!Mat) { continue; }
			for (int32 I=0; I<Count; ++I) { Mat->SetVectorParameterValue(Hub[I],Center[I]); }
			if (Part==Glow.Get()) { Mat->SetVectorParameterValue(TEXT("SectorDriveSpan"),Span); }
			Mat->SetVectorParameterValue(TEXT("SectorLossA"),Loss[0]);
			Mat->SetVectorParameterValue(TEXT("SectorLossB"),Loss[1]);
			Mat->SetVectorParameterValue(TEXT("SectorReachA"),Reach[0]);
			Mat->SetVectorParameterValue(TEXT("SectorReachB"),Reach[1]);
		}
	}
}
