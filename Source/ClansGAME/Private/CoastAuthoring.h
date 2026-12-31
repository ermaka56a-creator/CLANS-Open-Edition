#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "CoastAuthoring.generated.h"

// Editor utility for building original static modules. No geometry generated at runtime.
UCLASS()
class UCoastAuthoring final : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable,Category="CLANS|Art")
    static UStaticMesh* MakeModule(const FString& Label,const TArray<FVector>& Positions,
        const TArray<int32>& Slots,const TArray<UMaterialInterface*>& Surfaces);
    UFUNCTION(BlueprintCallable,Category="CLANS|Art")
    static UTexture2D* SurfaceMap(const FString& Label,int32 Pattern,bool Normal);
};
