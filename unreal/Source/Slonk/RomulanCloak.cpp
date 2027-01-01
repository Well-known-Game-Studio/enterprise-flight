#include "SpaceVessel.h"
#include "VesselDesign.h"
#include "CloakContact.h"
#include "StarshipPawn.h"
#include "StarshipWeaponsComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Components/DynamicMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UDynamicMesh.h"

namespace
{
	constexpr auto CutPath = TEXT("/Game/Slonk/Materials/Plating/M_Cloak_Hull.M_Cloak_Hull");
	constexpr auto FieldPath = TEXT("/Game/Slonk/Materials/Plating/M_Cloak_Field.M_Cloak_Field");
	bool SustainedLock(float& Seconds, bool Threat, float DeltaTime)
	{
		Seconds = Threat ? Seconds+DeltaTime : 0.f;
		return Seconds >= .75f;
	}

	float LampPower(float Phase, float Reveal = 0.f)
	{
		// Bring fixtures back in a short surge after the last of the bow has rematerialized.
		const float Base = FMath::Square(1.f-FMath::SmoothStep(0.f,.16f,Phase));
		const float Surge = FMath::SmoothStep(0.f,.045f,Phase)*(1.f-FMath::SmoothStep(.045f,.14f,Phase));
		return Base + .76f*Reveal*Surge;
	}
}

bool ASpaceVessel::PrepareCloak()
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
	// (There is nobody aboard to do it, nor the power for it.)
	if (bEnabled && Aboard == 0) { return false; }
	AmbushTarget.Reset();
	// Explicit orders take ownership even if the ship is already evading.
	if (bEvading) { EvadeCooldown = 20.f; }
	bEvading = false;
	LockSeconds = 0.f;
	if (bCloakRequested==bEnabled) { return true; }
	if (bEnabled && !PrepareCloak()) { return false; }
	bCloakRequested = bEnabled;
	return true;
}

bool AProceduralStarship::BeginCloaked()
{
	// (Her hull is made in the frames after she is, and there is nothing to be seen of her till then. No more is there for the sensors.)
	if (!bBuilt)
	{
		if (!SlonkDesign::IsRomulan(GetBuiltClass())) { return false; }
		bCloakedUnbuilt = bCloakRequested = true; CloakPhase = 1.f; RevealWeight = 0.f;
		return true;
	}
	if (!SetCloaked(true)) { return false; }
	CloakPhase = 1.f; RevealWeight = 0.f; ApplyCloak();
	return true;
}

void AProceduralStarship::TickCloakAI(float DeltaTime)
{
	EvadeCooldown = FMath::Max(0.f,EvadeCooldown-DeltaTime);
	if (bEvading)
	{
		if (CloakPhase >= 1.f) { EvadeRemaining -= DeltaTime; }
		if (!bAutoEvade || EvadeRemaining <= 0.f)
		{
			if (!bAutoEvade) { AmbushTarget.Reset(); }
			bEvading = false;
			bCloakRequested = false;
			EvadeCooldown = 20.f;
		}
		return;
	}
	if (!bBuilt || IsCloakActive() || IsAway() || bBeyondHorizon || bTractored ||
		WarpPhase != EShipWarpPhase::None || EvadeCooldown > 0.f)
	{
		LockSeconds = 0.f;
		return;
	}
	auto* Player = Cast<AStarshipPawn>(UGameplayStatics::GetPlayerPawn(this,0));
	const auto* Guns = Player ? Player->Weapons.Get() : nullptr;
	const bool Threat = Guns && Guns->LockedTarget==this &&
		FVector::DistSquared(Player->GetActorLocation(),GetActorLocation()) <= FMath::Square(Guns->TargetScanRange);
	if (SustainedLock(LockSeconds,Threat,DeltaTime) && SetCloaked(true))
	{
		bEvading = true;
		EvadeRemaining = 6.f;
		if (!AmbushPair.IsNone()) { StartAmbush(Player); }
	}
}

void ASpaceVessel::ApplyCloak()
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
	bEvading = false;
	LockSeconds = EvadeRemaining = EvadeCooldown = EchoTime = 0.f;
	AmbushTarget.Reset();
	EchoObserver.Reset();
	ReturnMID = nullptr;
	bCloakRequested = false;
	ReleaseCloakVisuals();
}

void ASpaceVessel::ReleaseCloakVisuals()
{
	if (!CloakField) { return; }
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRomulanContactTest,"Slonk.Vessel.RomulanContact",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRomulanContactTest::RunTest(const FString&)
{
	using namespace SlonkCloak;
	float Held = 0.f;
	TestFalse(TEXT("Brief lock ignored"),SustainedLock(Held,true,.5f));
	TestFalse(TEXT("Broken lock resets timer"),SustainedLock(Held,false,.1f));
	TestFalse(TEXT("Separate locks do not accumulate"),SustainedLock(Held,true,.5f));
	TestTrue(TEXT("Continuous lock triggers evasion"),SustainedLock(Held,true,.25f));
	TestTrue(TEXT("Visible distant ship"),Classify(0.f,1.e18)==EContact::Track);
	TestTrue(TEXT("Lock breaks first"),Classify(BreakLock,1.e14)==EContact::Trace);
	TestTrue(TEXT("Far signal drops"),Classify(LoseBearing,1.e14)==EContact::Lost);
	TestTrue(TEXT("Five km boundary"),Classify(1.f,FMath::Square(NearCm))==EContact::Trace);
	TestTrue(TEXT("Outside five km"),Classify(1.f,FMath::Square(NearCm+1.))==EContact::Lost);
	TestTrue(TEXT("Even point blank gives no lock"),Classify(1.f,0.)==EContact::Trace);
	return true;
}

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
