#pragma once
#include "CoreMinimal.h"

class UDynamicMesh;

namespace SlonkDock
{
	// Each module has its own station-local origin, heading and scale.
	// A unit of length is the nominal diameter multiplied by the module scale.
	struct FModule
	{
		UDynamicMesh *Hull, *Cool, *Warm;
		double Diameter;
		FVector Origin;
		double Yaw;
		double Scale = 1.;
		FVector Point(FVector Local) const;
		void Part(FVector At, FVector Size, int Slot=0, FRotator Rotation=FRotator::ZeroRotator) const;
		void Light(FVector At, FVector Size, bool Amber=false) const;
		void Blue(FVector At,FVector Size,double Pitch=0.) const;
		void Brace(FVector A, FVector B, double Width, int Slot=1) const;
		// Keel is along X. Both ends and the space below the keel are open.
		void Cradle(int Sections) const;
		// The mouth faces +X. The back wall is at local X=0.
		void Hangar(int Index) const;
	};
}
