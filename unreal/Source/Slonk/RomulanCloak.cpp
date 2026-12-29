#include "SpaceVessel.h"
#include "VesselDesign.h"
#include "Components/DynamicMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UDynamicMesh.h"

namespace
{
	constexpr auto CutPath = TEXT("/Game/Slonk/Materials/Plating/M_Cloak_Hull.M_Cloak_Hull");
	constexpr auto FieldPath = TEXT("/Game/Slonk/Materials/Plating/M_Cloak_Field.M_Cloak_Field");
	float LampPower(float Phase, float Reveal = 0.f)
	{
		// Bring fixtures back in a short surge after the last of the bow has rematerialized.
		const float Base = FMath::Square(1.f-FMath::SmoothStep(0.f,.16f,Phase));
		const float Surge = FMath::SmoothStep(0.f,.045f,Phase)*(1.f-FMath::SmoothStep(.045f,.14f,Phase));
		return Base + .76f*Reveal*Surge;
	}
}

bool AProceduralStarship::PrepareCloak()
{
	if (CloakField) { return true; }
	auto* Cut = LoadObject<UMaterialInterface>(nullptr,CutPath);
	auto* Field = LoadObject<UMaterialInterface>(nullptr,FieldPath);
	if (!Cut || !Field || !HullMID || !Hull) { return false; }

	// Keep the plated material settings per slot. Only the transition uses masked shading.
	for (int32 I=0; I<=AccentMIDs.Num(); ++I)
	{
		auto* MID = UMaterialInstanceDynamic::Create(Cut,this);
		MID->CopyParameterOverrides(I ? AccentMIDs[I-1].Get() : HullMID.Get());
		MID->SetScalarParameterValue(TEXT("HullLength"),SizeCm);
		CloakHullMIDs.Add(MID);
	}
	// Only allocate the refracting surface on ships that actually cloak.
	CloakFieldMID = UMaterialInstanceDynamic::Create(Field,this);
	CloakFieldMID->SetScalarParameterValue(TEXT("HullLength"),SizeCm);
	CloakField = NewObject<UDynamicMeshComponent>(this);
	CloakField->SetupAttachment(Hull);
	CloakField->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CloakField->SetGenerateOverlapEvents(false);
	CloakField->SetCastShadow(false);
	CloakField->SetVisibility(false);
	CloakField->GetDynamicMesh()->SetMesh(Hull->GetDynamicMesh()->GetMeshRef());
	CloakField->SetOverrideRenderMaterial(CloakFieldMID);
	CloakField->RegisterComponent();
	return true;
}

bool AProceduralStarship::SetCloaked(bool bEnabled)
{
	if (!bBuilt || bDying || WarpPhase!=EShipWarpPhase::None || !SlonkDesign::IsRomulan(GetBuiltClass()))
	{
		return false;
	}
	if (bCloakRequested==bEnabled) { return true; }
	if (bEnabled && !PrepareCloak()) { return false; }
	bCloakRequested = bEnabled;
	return true;
}

void AProceduralStarship::ApplyCloak()
{
	if (!CloakField) { return; }
	if (CloakPhase>0.f)
	{
		if (Hull->GetMaterial(0)!=CloakHullMIDs[0])
		{
			TArray<UMaterialInterface*> Slots;
			for (auto& MID : CloakHullMIDs) { Slots.Add(MID.Get()); }
			Hull->ConfigureMaterialSet(Slots);
		}
		auto Update = [this](UMaterialInstanceDynamic* MID)
		{
			MID->SetScalarParameterValue(TEXT("CloakPhase"),CloakPhase);
			MID->SetScalarParameterValue(TEXT("RevealWeight"),RevealWeight);
		};
		for (auto& MID : CloakHullMIDs) { Update(MID); }
		Update(CloakFieldMID);
	}
	else
	{
		TArray<UMaterialInterface*> Slots = {HullMID.Get()};
		for (auto& MID : AccentMIDs) { Slots.Add(MID.Get()); }
		Hull->ConfigureMaterialSet(Slots);
	}
	const float Fade = LampPower(CloakPhase,RevealWeight);
	if (GlowMID) { GlowMID->SetScalarParameterValue(TEXT("Intensity"),GlowIntensity*Fade); }
	if (WarmMID) { WarmMID->SetScalarParameterValue(TEXT("Intensity"),GlowIntensity*Fade); }
	if (RunningLights) { RunningLights->SetLightFade(Fade); }
	SetMainVisible(!bBeyondHorizon && !WantsHidden());
}

void AProceduralStarship::ResetCloak()
{
	if (!CloakField) { return; }
	bCloakRequested = false;
	CloakPhase = 0.f;
	RevealWeight = 0.f;
	ApplyCloak();
	CloakField->DestroyComponent();
	CloakField = nullptr;
	CloakFieldMID = nullptr;
	CloakHullMIDs.Reset();
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRomulanCloakTest,"Slonk.Vessel.RomulanCloak",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRomulanCloakTest::RunTest(const FString&)
{
	for (const auto* Path : {CutPath,FieldPath})
	{
		auto* Parent = LoadObject<UMaterialInterface>(nullptr,Path);
		if (!TestNotNull(Path,Parent)) { continue; }
		TestTrue(TEXT("Hull mask and refracting field"),Parent->GetBlendMode()==(Path==CutPath ? BLEND_Masked : BLEND_Translucent));
		auto* MID = UMaterialInstanceDynamic::Create(Parent,GetTransientPackage());
		for (const auto* Param : {TEXT("CloakPhase"),TEXT("HullLength"),TEXT("RevealWeight")})
		{
			float Result = 0.f;
			MID->SetScalarParameterValue(Param,.43f);
			TestTrue(Param,MID->GetScalarParameterValue(FHashedMaterialParameterInfo(Param),Result) && Result==.43f);
		}
	}
	TestEqual(TEXT("Visible power"),LampPower(0.f),1.f);
	TestTrue(TEXT("Partial power"),LampPower(.1f)>0.f && LampPower(.1f)<1.f);
	TestEqual(TEXT("No lights behind wave"),LampPower(.16f),0.f);
	TestEqual(TEXT("No surge in shimmer"),LampPower(.7f,1.f),0.f);
	TestTrue(TEXT("Reveal surge"),LampPower(.045f,1.f)>1.f && LampPower(.045f)<1.f);
	TestEqual(TEXT("Reveal settles"),LampPower(0.f,1.f),1.f);
	return true;
}
#endif
