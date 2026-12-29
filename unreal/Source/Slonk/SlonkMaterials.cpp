#include "SlonkMaterials.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/Texture2D.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"

UMaterialInterface* SlonkMaterials::LoadOrFallback(const TSoftObjectPtr<UMaterialInterface>& Material, const TCHAR* DebugName, bool bLitFallback)
{
	if (UMaterialInterface* Loaded = Material.LoadSynchronous())
	{
		return Loaded;
	}
	UE_LOG(LogTemp, Warning, TEXT("Slonk: material '%s' for %s not found, using engine fallback."), *Material.ToString(), DebugName);
	return LoadObject<UMaterialInterface>(nullptr, bLitFallback ? FallbackLitPath : FallbackUnlitPath);
}

void SlonkMaterials::KeepDecalsOff(const AActor& Actor)
{
	TInlineComponentArray<UPrimitiveComponent*> Parts(&Actor);
	for (UPrimitiveComponent* Part : Parts) { Part->SetReceivesDecals(false); }
}

UTexture2D* SlonkMaterials::MakeFloatTexture(int32 W, int32 H, bool bFour, const void* Data, const TCHAR* Name)
{
	UTexture2D* Tex = UTexture2D::CreateTransient(W, H, bFour ? PF_A32B32G32R32F : PF_R32_FLOAT, MakeUniqueObjectName(GetTransientPackage(), UTexture2D::StaticClass(), Name));
	if (!Tex) { return nullptr; }
	Tex->SRGB = false;
	Tex->Filter = TF_Bilinear;
	Tex->AddressX = TA_Clamp;
	Tex->AddressY = TA_Clamp;
	Tex->NeverStream = true;
#if WITH_EDITORONLY_DATA
	Tex->MipGenSettings = TMGS_NoMipmaps;
#endif
	const int64 Bytes = (int64)W * H * (bFour ? 16 : 4);
	FTexture2DMipMap& Mip = Tex->GetPlatformData()->Mips[0];
	void* Dest = Mip.BulkData.Lock(LOCK_READ_WRITE);
	Dest = Mip.BulkData.Realloc(Bytes);
	FMemory::Memcpy(Dest, Data, Bytes);
	Mip.BulkData.Unlock();
	Tex->UpdateResource();
	return Tex;
}
