// Slonk - the crew figure. See CrewFigure.h.
#include "CrewFigure.h"
#include "Engine/SkeletalMesh.h"
#include "ReferenceSkeleton.h"
#include "Animation/MorphTarget.h"
#include "Engine/Texture.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

FCrewDress FCrewDress::Uniform(const FLinearColor& Jacket, const FLinearColor& Skin)
{
	FCrewDress D;
	D.Torso = Jacket; D.Legs = FLinearColor(0.03f, 0.03f, 0.035f); D.Head = Skin; D.Hands = Skin; D.Boots = FLinearColor(0.02f, 0.02f, 0.022f);
	D.ClothWeight = 0.7f;
	return D;
}

FCrewDress FCrewDress::Suit(const FLinearColor& Cloth, const FLinearColor& Trim)
{
	FCrewDress D;
	D.Torso = Cloth; D.Legs = Cloth; D.Head = Cloth; D.Hands = Trim; D.Boots = Trim;
	D.ClothWeight = 0.4f;
	D.Detail = 0.3f;
	return D;
}

void SlonkCrew::Dress(USkinnedMeshComponent* Mesh, UObject* Outer, UMaterialInterface* Crew, TArray<TObjectPtr<UMaterialInstanceDynamic>>& Out, UTexture* Base, UTexture* Normal, UTexture* MRA)
{
	Out.Reset();
	USkeletalMesh* Asset = Mesh ? Cast<USkeletalMesh>(Mesh->GetSkinnedAsset()) : nullptr;
	if (!Asset || !Crew) { return; }
	const TArray<FSkeletalMaterial>& Slots = Asset->GetMaterials();
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Crew, Outer);
		// The mannequin's own instances name their maps Base Texture / BNormal / MRA; M_Crew's samplers Base / BNormal / MRA.
		static const TPair<FName, FName> TexParams[] = { { TEXT("Base Texture"), TEXT("Base") }, { TEXT("BNormal"), TEXT("BNormal") }, { TEXT("MRA"), TEXT("MRA") } };
		for (const auto& Pair : TexParams)
		{
			UTexture* Tex = nullptr;
			if (Slots[i].MaterialInterface && Slots[i].MaterialInterface->GetTextureParameterValue(FHashedMaterialParameterInfo(Pair.Key), Tex) && Tex)
			{
				Mid->SetTextureParameterValue(Pair.Value, Tex);
			}
		}
		// A mesh whose material keeps its maps to itself (the UEFN mannequin) takes them by name.
		if (Base) { Mid->SetTextureParameterValue(TEXT("Base"), Base); }
		if (Normal) { Mid->SetTextureParameterValue(TEXT("BNormal"), Normal); }
		if (MRA) { Mid->SetTextureParameterValue(TEXT("MRA"), MRA); }
		Mesh->SetMaterial(i, Mid);
		Out.Add(Mid);
	}
}

void SlonkCrew::SetDress(const TArray<TObjectPtr<UMaterialInstanceDynamic>>& Mids, const FCrewDress& D)
{
	for (UMaterialInstanceDynamic* Mid : Mids)
	{
		if (!Mid) { continue; }
		Mid->SetVectorParameterValue(TEXT("Torso"), D.Torso);
		Mid->SetVectorParameterValue(TEXT("Legs"), D.Legs);
		Mid->SetVectorParameterValue(TEXT("Head"), D.Head);
		Mid->SetVectorParameterValue(TEXT("Hands"), D.Hands);
		Mid->SetVectorParameterValue(TEXT("Boots"), D.Boots);
		Mid->SetScalarParameterValue(TEXT("ClothWeight"), D.ClothWeight);
		Mid->SetScalarParameterValue(TEXT("Detail"), D.Detail);
	}
}

UCrewFigureComponent::UCrewFigureComponent()
{
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	CastShadow = true;
	bAffectDistanceFieldLighting = false;
}

void UCrewFigureComponent::Setup(bool bQuinn, const FLinearColor& Jacket, const FLinearColor& Skin)
{
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, bQuinn ? SlonkCrew::QuinnPath : SlonkCrew::MannyPath);
	if (!Mesh) { UE_LOG(LogTemp, Warning, TEXT("CrewFigure: mannequin missing")); return; }
	SetSkinnedAssetAndUpdate(Mesh);
	if (UMaterialInterface* Crew = LoadObject<UMaterialInterface>(nullptr, SlonkCrew::CrewMaterialPath))
	{
		SlonkCrew::Dress(this, GetOwner() ? static_cast<UObject*>(GetOwner()) : this, Crew, Mids);
		SlonkCrew::SetDress(Mids, FCrewDress::Uniform(Jacket, Skin));
	}
	PoseSeated();
}

void UCrewFigureComponent::PoseSeated() { PoseSeated(SeatThigh, SeatCalf, SeatUpperArm, SeatForearm, SeatLean); }

void UCrewFigureComponent::PoseSeated(float Thigh, float Calf, float UpperArm, float Forearm, float Lean)
{
	USkeletalMesh* SM = Cast<USkeletalMesh>(GetSkinnedAsset());
	if (!SM) { return; }
	// Every bone's rest heading in component space from the reference skeleton (the poseable mesh's own cache is
	// only refreshed on request), each turned about the figure's lateral axis (the asset faces +Y, so that is X)
	// by its angle; a bone with no angle keeps its rest heading, so a shin stays vertical when its thigh swings.
	const FReferenceSkeleton& Ref = SM->GetRefSkeleton();
	const TArray<FTransform>& RefPose = Ref.GetRefBonePose();
	const int32 N = Ref.GetNum();
	TArray<FQuat> RestComp; RestComp.SetNum(N);
	TMap<FName, float> Bends = {
		{ TEXT("spine_03"), Lean }, { TEXT("thigh_l"), Thigh }, { TEXT("thigh_r"), Thigh }, { TEXT("calf_l"), Calf }, { TEXT("calf_r"), Calf },
		{ TEXT("foot_l"), 0.f }, { TEXT("foot_r"), 0.f }, { TEXT("upperarm_l"), UpperArm }, { TEXT("upperarm_r"), UpperArm },
		{ TEXT("lowerarm_l"), Forearm }, { TEXT("lowerarm_r"), Forearm }, { TEXT("head"), 0.f } };
	for (int32 b = 0; b < N; ++b)
	{
		const int32 P = Ref.GetParentIndex(b);
		RestComp[b] = P == INDEX_NONE ? RefPose[b].GetRotation() : RestComp[P] * RefPose[b].GetRotation();
		if (const float* Deg = Bends.Find(Ref.GetBoneName(b)))
		{
			const FQuat Q = FQuat(FVector::XAxisVector, FMath::DegreesToRadians(*Deg)) * RestComp[b];
			SetBoneRotationByName(Ref.GetBoneName(b), Q.Rotator(), EBoneSpaces::ComponentSpace);
			// The conversion to bone space reads the parents' cached component transforms: refresh them for the next.
			RefreshBoneTransforms();
		}
	}
}

FVector UCrewFigureComponent::HeadCentre()
{
	return GetBoneLocationByName(TEXT("head"), EBoneSpaces::ComponentSpace) + FVector(0.f, 0.f, 10.f);
}

// Work in component space (+Y forward, +X to the operator's left). Rebuild
// from immutable poses so typing, breathing and gaze never accumulate drift.
void UCrewFigureComponent::CacheBridgePose()
{
	SeatedLocal = BoneSpaceTransforms;
	BindCS.Reset();
	auto* Mesh = Cast<USkeletalMesh>(GetSkinnedAsset());
	if (!Mesh)
		return;
	const auto& Ref = Mesh->GetRefSkeleton();
	BindCS = Ref.GetRefBonePose();
	for (int32 i = 1; i < BindCS.Num(); ++i)
		BindCS[i] *= BindCS[Ref.GetParentIndex(i)];
	for (int32 i = 0; i < Mesh->GetMorphTargets().Num(); ++i)
	{
		const auto* Target = Mesh->GetMorphTargets()[i].Get();
		if (!Target || !MorphTargetWeights.IsValidIndex(i))
			continue;
		const FName N = Target->GetFName();
		if (N == TEXT("Blink") || N == TEXT("LookLeft") || N == TEXT("LookRight") || N == TEXT("LookUp") || N == TEXT("LookDown"))
			ActiveMorphTargets.Add(Target, i);
	}
}

void UCrewFigureComponent::WorkStation(int32 Station, int32 Id, double Seconds, double Up, double Step, double Stride,
									   double Withdraw, const FVector* Contacts)
{
	auto* Mesh = Cast<USkeletalMesh>(GetSkinnedAsset());
	if (!Mesh || BindCS.IsEmpty() || BindCS.Num() != BoneSpaceTransforms.Num() || SeatedLocal.Num() != BindCS.Num())
		return;
	const auto& Ref = Mesh->GetRefSkeleton();
	auto Index = [&](FName N) { return Ref.FindBoneIndex(N); };
	const double Scale = GetRelativeScale3D().Z;
	const double T = Seconds + .791 * (Id % 113) + Station * .431;
	const double Breath = FMath::Sin(T * 1.67);
	const double Gait = FMath::Cos(Step - .12) * Stride;
	const double ArmLag = Stride * FMath::Cos(Step - .39);
	const double Sway = Stride * FMath::Sin(Step);
	const double Work = 1. - Up;
	auto Pulse = [](double x) {
		x = FMath::Clamp(1. - FMath::Abs(x), 0., 1.);
		return x * x * (3. - 2. * x);
	};
	const double Blink = Pulse((FMath::Fmod(T, 3.61 + .12 * (Id % 6)) - .55) / .105);
	const double Look = FMath::SmoothStep(-.32, .22, FMath::Sin(T * 1.16) + .32 * FMath::Sin(T * 2.3));
	const double Read = FMath::Sin(1.86 * T) * .64 + .32 * FMath::Sin(3.6 * T);
	const double Bias = Station == 0 ? -1. : Station == 1 ? 1. : 0.;
	const double Shift = Work * (.9 * FMath::Sin(.87 * T) + .45 * Breath);
	const double Resting = Up * (1. - Stride);
	const double Pitch = .8 * Resting * Breath + Work * FMath::Lerp(-16., Station < 2 ? 2. : 5., Look);
	const double Yaw = Resting * Read * 5. + Work * (Read * 8. + Bias * 12. * (1. - Look));
	const FQuat Head =
		FQuat(FVector::UpVector, FMath::DegreesToRadians(-Yaw)) * FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Pitch));
	const FVector Eyes =
		FMath::Lerp(FVector(Bias * 15. + Read * 13., 53., -42.), FVector(Read * 26., 100., Station < 2 ? 5. : 22.), Look);
	const FVector Ray = Head.UnrotateVector(Eyes);
	for (const auto& Pair : ActiveMorphTargets)
	{
		const FName N = Pair.Key->GetFName();
		double Value = 0.;
		if (N == TEXT("SeatFold"))
			Value = Work;
		else if (N == TEXT("Blink"))
			Value = Blink;
		else if (N == TEXT("LookLeft"))
			Value = Ray.X / Ray.Y * 2. * Work * (1. - Blink);
		else if (N == TEXT("LookRight"))
			Value = -Ray.X / Ray.Y * 2. * Work * (1. - Blink);
		else if (N == TEXT("LookDown"))
			Value = -Ray.Z / Ray.Y * 1.9 * Work * (1. - Blink);
		else if (N == TEXT("LookUp"))
			Value = Ray.Z / Ray.Y * 1.9 * Work * (1. - Blink);
		else
			continue;
		MorphTargetWeights[Pair.Value] = float(FMath::Clamp(Value, 0., 1.));
	}
	// Compose locally, then write one coherent bone buffer to the renderer.
	TArray<FTransform, TInlineAllocator<128>> C;
	C.SetNumUninitialized(BindCS.Num());
	const int32 PelvisIndex = Index(TEXT("pelvis")), SpineIndex = Index(TEXT("spine_03")), HeadIndex = Index(TEXT("head"));
	for (int32 i = 0; i < C.Num(); ++i)
	{
		C[i].Blend(SeatedLocal[i], Ref.GetRefBonePose()[i], Up);
		if (i)
			C[i] *= C[Ref.GetParentIndex(i)];
		if (i == PelvisIndex)
		{
			C[i].AddToTranslation(FVector(2.15 * Sway + .52 * Resting * Breath, 0.,
										  -Up * 1.6 - Stride * (1.45 + 3.85 * FMath::Square(FMath::Cos(Step)))));
			C[i].SetRotation(FQuat(FVector::UpVector, .063 * Gait) * C[i].GetRotation());
		}
		if (i == SpineIndex)
		{
			C[i].SetRotation(
				FQuat(FVector::UpVector, -.147 * Gait) *
				FQuat(FVector::YAxisVector, FMath::DegreesToRadians(Shift) + .024 * Sway) *
				FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-Work * (1.45 + .75 * Breath) - 12. * Up * Work * 4.)) *
				C[i].GetRotation());
		}
		if (i == HeadIndex)
			C[i].SetRotation(Head * BindCS[i].GetRotation());
	}
	auto Point = [&](int32 I, int32 Child, FVector D) {
		const FVector Old = BindCS[Child].GetLocation() - BindCS[I].GetLocation();
		return FQuat::FindBetweenVectors(Old, D) * BindCS[I].GetRotation();
	};
	auto Rotate = [&](int32 I, FQuat Rotation) {
		const FTransform Old = C[I];
		C[I].SetRotation(Rotation);
		// Move the descendants as a rigid group until their own joint is solved.
		for (int32 j = I + 1; j < C.Num(); ++j)
		{
			int32 p = Ref.GetParentIndex(j);
			while (p > I)
				p = Ref.GetParentIndex(p);
			if (p == I)
				C[j] = C[j].GetRelativeTransform(Old) * C[I];
		}
	};
	for (int32 Side = 0; Side < 2; ++Side)
	{
		auto Bone = [&](const TCHAR* Part) { return Index(FName(*(FString(Part) + (Side ? TEXT("_r") : TEXT("_l"))))); };
		const int32 A = Bone(TEXT("upperarm")), B = Bone(TEXT("lowerarm")), W = Bone(TEXT("hand")), Tip = Bone(TEXT("index_03"));
		if (A < 0 || B < 0 || W < 0 || Tip < 0)
			continue;
		const double H = FMath::Sign(BindCS[A].GetLocation().X);
		if (Up > 0)
		{
			const int32 Hip = Bone(TEXT("thigh")), Knee = Bone(TEXT("calf")), Foot = Bone(TEXT("foot"));
			if (Hip < 0 || Knee < 0 || Foot < 0)
				continue;
			// Advance one stance length per half cycle. In stance the sole travels
			// backwards at walking speed. During swing the ankle clears the deck.
			const double Phase = FMath::Frac(Step / (2. * PI) + (H < 0 ? .5 : 0.));
			const bool Swing = Phase >= .5;
			const double U = Swing ? 2. * Phase - 1. : 2. * Phase;
			const double Reach = Swing ? FMath::Lerp(-28., 28., U * U * (3. - 2. * U)) : 28. - 56. * U;
			const double Clearance = Swing ? 8.4 * FMath::Square(FMath::Sin(PI * U)) * (1.2 - .4 * U) : 0.;
			const FVector Rest(H * 9.8, 0., 0.);
			const FVector Contact = Contacts ? Contacts[H > 0 ? 1 : 0] : FVector(H * 9.8, Reach, 0.);
			const FVector Ankle = FMath::Lerp(Rest, Contact, Stride) + FVector(0., 0., 9.4 + Stride * Clearance);
			const FVector Start = C[Hip].GetLocation();
			const double Thigh = FVector::Distance(BindCS[Hip].GetLocation(), BindCS[Knee].GetLocation());
			const double Calf = FVector::Distance(BindCS[Knee].GetLocation(), BindCS[Foot].GetLocation());
			const FVector LegAxis = (Ankle - Start).GetSafeNormal();
			const double Length = FMath::Clamp((Ankle - Start).Size(), FMath::Abs(Thigh - Calf) + .01, Thigh + Calf - .01);
			const double Extension = (Thigh * Thigh - Calf * Calf + Length * Length) / (2. * Length);
			const FVector Bend = FVector::VectorPlaneProject(FVector(.05 * H, 1., 0), LegAxis).GetSafeNormal();
			const FVector Shin = LegAxis * Extension + Bend * FMath::Sqrt(FMath::Max(0., Thigh * Thigh - Extension * Extension));
			Rotate(Hip, FQuat::Slerp(C[Hip].GetRotation(), Point(Hip, Knee, Shin), Up));
			Rotate(Knee, FQuat::Slerp(C[Knee].GetRotation(), Point(Knee, Foot, LegAxis * Length - Shin), Up));
			Rotate(Foot, FQuat::Slerp(C[Foot].GetRotation(),
									  FQuat(FVector::XAxisVector,
											Stride * (Swing ? -.31 * FMath::Sin(2. * PI * U) * FMath::Sin(PI * U) : 0.)) *
										  BindCS[Foot].GetRotation(),
									  Up));
		}
		const double Beat = T * (2.33 + .12 * (Station % 3)) + Side * .52;
		const double Tap = Pulse((FMath::Frac(Beat) - .49) / .42) *
						   FMath::SmoothStep(.05, .63, FMath::Sin(T * 2.17 + Side * 1.7)) * (1. - .91 * Look);
		const double Sweep = FMath::Sin(T * 1.92 + Side * 2.5);
		// Arc radii and slopes from the refit mesh, all distances in centimetres.
		const double Offset[] = {0, 0, 2, -1, 3, -3, 6, -6};
		const double X = Station < 2 ? Bias * 16. + H * 10. + 2.3 * Sweep : H * 16. + Offset[Station % 8] + 3.5 * Sweep;
		const double Y = Station < 2 ? 55. + 2.6 * Sweep - H * Bias * 2. : 51. + 3. * Sweep + Station % 3;
		const double Radius = Station < 2 ? FMath::Sqrt(FMath::Square(27. + Y) + FMath::Square(Bias * 82. - X))
										  : FMath::Sqrt(FMath::Square(442. + Y) + FMath::Square((Station == 6	? 30.
																								 : Station == 7 ? -30.
																												: 0.) -
																								X));
		const double Z = Station < 2 ? 80.5 + .322 * (Radius - 91.) : 86.4 + .358 * (Radius - 490.);
		const FVector Key = FVector(X, Y, Z - 55. + 83. * Scale + 3.05 - 1.85 * Tap + .36 * Look) / Scale;
		const FVector Shoulder = C[A].GetLocation();
		const FQuat Palm = Point(W, Tip, FVector(-H * .095 + Bias * .23, 1., -.24 - .058 * Tap));
		const FVector Finger = BindCS[W].InverseTransformPosition(BindCS[Tip].GetLocation());
		const FVector Wrist = FMath::Lerp(Key - Palm.RotateVector(Finger * 1.17), FVector(H * 22., 21., 107.), Withdraw);
		const FVector Dir = (Wrist - Shoulder).GetSafeNormal();
		const double L1 = FVector::Distance(BindCS[A].GetLocation(), BindCS[B].GetLocation());
		const double L2 = FVector::Distance(BindCS[B].GetLocation(), BindCS[W].GetLocation());
		const double D = FMath::Clamp((Wrist - Shoulder).Size(), FMath::Abs(L1 - L2) + .2, L1 + L2 - .15);
		const double Along = (L1 * L1 - L2 * L2 + D * D) / (2. * D);
		const FVector Bend = FVector::VectorPlaneProject(FVector(H * .32, -.24, -1.), Dir).GetSafeNormal();
		const FVector Elbow = Shoulder + Dir * Along + Bend * FMath::Sqrt(FMath::Max(0., L1 * L1 - Along * Along));
		Rotate(A, FQuat::Slerp(Point(A, B, Elbow - Shoulder), Point(A, B, FVector(.115 * H, -H * Gait * .30 - .10, -1.)), Up));
		Rotate(B, FQuat::Slerp(Point(B, W, Shoulder + Dir * D - Elbow),
							   Point(B, W, FVector(-.055 * H, .24 - H * ArmLag * .39 + .08 * Stride, -1.)), Up));
		Rotate(W, FQuat::Slerp(Palm, Point(W, Tip, FVector(-.09 * H, .10 - H * ArmLag * .32, -1.)), Up));
		for (const auto* Part : {TEXT("index_01"), TEXT("middle_01")})
		{
			const int32 Joint = Bone(Part);
			const double Press =
				Joint == Bone(TEXT("index_01")) ? Tap : Pulse((FMath::Frac(Beat + .39) - .47) / .40) * (1. - Look) * .82;
			if (Joint >= 0)
				Rotate(Joint, FQuat(FVector::XAxisVector, Work * (.082 - .20 * Press)) * C[Joint].GetRotation());
		}
	}
	for (int32 i = 1; i < C.Num(); ++i)
		BoneSpaceTransforms[i] = C[i].GetRelativeTransform(C[Ref.GetParentIndex(i)]);
	MarkRefreshTransformDirty();
	RefreshBoneTransforms();
}
