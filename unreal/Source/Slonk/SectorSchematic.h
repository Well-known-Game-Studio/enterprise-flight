// Tactical plan and elevation. Generated once per surveyed hull, with live power telemetry.
#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SectorSchematic.generated.h"

class ASpaceVessel;
class AStarshipPawn;

UCLASS()
class USectorSchematic : public UUserWidget
{
	GENERATED_BODY()
public:
	static constexpr float Width=427.f, Height=288.f, Bottom=307.f;
	void Observe(AStarshipPawn* Observer);
	bool IsSideView() const { return bSide; }
	bool SelectAt(FVector2D Point);
	TConstArrayView<FVector2D> Markers() const { return Pins; }
protected:
	virtual int32 NativePaint(const FPaintArgs&,const FGeometry&,const FSlateRect&,FSlateWindowElementList&,
		int32,const FWidgetStyle&,bool) const override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry&,const FPointerEvent&) override;
	virtual FReply NativeOnMouseMove(const FGeometry&,const FPointerEvent&) override;
	virtual void NativeOnMouseLeave(const FPointerEvent&) override;
private:
	void Project(const ASpaceVessel& Ship);
	int32 Hit(FVector2D Point) const;
	TWeakObjectPtr<ASpaceVessel> Target;
	TWeakObjectPtr<AStarshipPawn> Pilot;
	uint32 Revision=0;
	int32 Hover=INDEX_NONE;
	bool bSide=false;
	TArray<FVector2D> Anchors;
	TArray<FVector2D> Pins;
	UPROPERTY(Transient) FSlateBrush MapBrush;
	UPROPERTY(Transient) FSlateBrush SideBrush;
	FSlateBrush Block;
};
