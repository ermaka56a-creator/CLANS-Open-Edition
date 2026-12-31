#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MiamiReview.generated.h"

UCLASS()
class AMiamiReview : public AActor
{
    GENERATED_BODY()
public:
    AMiamiReview();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    bool View(FMinimalViewInfo& Out) const;
    bool Draw(class AClansHUD* HUD,class UCanvas* Screen) const;
    static AMiamiReview* Find(const UWorld* World);
    void Select(int Action);
private:
    UPROPERTY() TObjectPtr<UStaticMesh> Cube;
    UPROPERTY() TObjectPtr<UStaticMesh> Sphere;
    UPROPERTY() TObjectPtr<UStaticMesh> Tube;
    UPROPERTY() TObjectPtr<UMaterialInterface> Finish;
    UPROPERTY() TArray<TObjectPtr<class UStaticMeshComponent>> Exhibits;
    TMap<FString,class UInstancedStaticMeshComponent*> Groups;
    void District();
    void Gallery();
    void Paint(int Style);
    void CheckRoute();
    void ReviewTest(float Dt);
    UMaterialInterface* Material(uint32 Hex,float Glow=0,float Rough=.65f);
    void Shape(int Type,FVector Position,FVector Size,uint32 Hex,bool Solid=false,FRotator Angle=FRotator::ZeroRotator,float Glow=0);
    int ViewMode=0,StyleIndex=0,Phase=0;
    float Clock=0,Next=0;
    bool Test=false,PhaseCompare=true;
};
