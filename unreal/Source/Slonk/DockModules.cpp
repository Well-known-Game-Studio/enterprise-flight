#include "DockModules.h"
#include "MeshPrims.h"

namespace SlonkDock
{
	using namespace SlonkMesh;

	FVector FModule::Point(FVector Local) const
	{
		return (Origin+FRotator(0,Yaw,0).RotateVector(Local*Scale))*Diameter;
	}

	void FModule::Part(FVector At,FVector Size,int Slot,FRotator Rotation) const
	{
		TGuardValue<int32> Material(CurrentMaterialID(),Slot);
		Rotation.Yaw+=Yaw;
		Box(Hull,Point(At),Size*(Scale*Diameter),Rotation);
	}

	void FModule::Light(FVector At,FVector Size,bool Amber) const
	{
		TGuardValue<int32> Material(CurrentMaterialID(),0);
		Box(Amber ? Warm : Cool,Point(At),Size*(Scale*Diameter),FRotator(0,Yaw,0));
	}

	void FModule::Blue(FVector At,FVector Size,double Pitch) const
	{
		TGuardValue<int32> Material(CurrentMaterialID(),1);
		Box(Cool,Point(At),Size*(Scale*Diameter),FRotator(Pitch,Yaw,0));
	}

	void FModule::Brace(FVector A,FVector B,double Width,int Slot) const
	{
		Part((A+B)*.5,{(B-A).Size(),Width,Width},Slot,(B-A).Rotation());
	}

	void FModule::Cradle(int Sections) const
	{
		const double Pitch=.018;
		const double Length=Pitch*Sections;
		Part({0,0,.030},{Length+.01,.011,.006},1);
		Part({0,0,.033},{Length-.004,.007,.002},2);
		for (int S : {-1,1})
		{
			Part({0,S*.032,.017},{Length+.004,.003,.003});
			Part({0,S*.032,-.017},{Length+.004,.003,.003},2);
			Part({0,S*.025,-.023},{Length+.004,.005,.003},1);
		}
		for (int J=0; J<=Sections; ++J)
		{
			const double X=Pitch*J-Length*.5;
			Part({X,0,.026},{.003,.046,.004});
			for (int S : {-1,1})
			{
				Brace({X,S*.021,.026},{X,S*.032,.017},.003,0);
				Part({X,S*.032,0},{.003,.004,.036},1);
				Brace({X,S*.032,-.017},{X,S*.025,-.023},.003,0);
				if (J==Sections) { continue; }
				const double C=X+Pitch*.5;
				const double Z=(J%2 ? 1 : -1)*.014;
				Brace({X,S*.034,Z},{X+Pitch,S*.034,-Z},.00085,2);
				Part({C,S*.015,.026},{.014,.010,.002},1);
				Light({C,S*.015,.0248},{.011,.007,.0006});
				Part({C,S*.032,Z*.75},{.010,.003,.008});
				Light({C,S*.0304,Z*.75},{.007,.0006,.005},J%3==0);
				Light({C,S*.0336,Z*.75},{.006,.0005,.0009},true);
				Light({C,S*.025,-.0246},{.007,.001,.0005},true);
			}
		}
	}

	void FModule::Hangar(int Index) const
	{
		Part({0,0,0},{.004,.056,.024},1);
		for (int S : {-1,1})
		{
			Part({.016,S*.027,0},{.032,.005,.024},1);
			Part({.016,0,S*.012},{.033,.059,.003});
			Part({.028,S*.029,0},{.009,.006,.025},2);
			Light({.0327,S*.027,0},{.001,.0015,.017},true);
			Light({.016,S*.019,-.0104},{.028,.0007,.0005});
			for (int J=0; J<3; ++J)
			{
				Part({.006+.008*J,S*.024,0},{.002,.003,.021},0);
			}
		}
		for (int J=-2; J<=2; ++J)
		{
			Part({.002,J*.008,0},{.002,.007,.016});
			Light({.0031,J*.008,.005},{.0004,.005,.001});
		}
		for (int J=0; J<=Index%3; ++J)
		{
			Light({.0327,(J-.5*(Index%3))*.006,.012},{.0008,.004,.0014});
		}
	}
}
