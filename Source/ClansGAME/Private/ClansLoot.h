#pragma once
#include "ClansInventory.h"
#include "ClansLoot.generated.h"

UCLASS()
class AClansLoot : public AActor
{
    GENERATED_BODY()
public:
    AClansLoot();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    static AClansLoot* Nearby(const class AClansCharacter* P);
    virtual bool IsNetRelevantFor(const AActor* RealViewer,const AActor* ViewTarget,const FVector& SrcLocation) const override;
    UPROPERTY(ReplicatedUsing=Refresh) int32 Round=0;
    UPROPERTY(ReplicatedUsing=Refresh) FName Kind;
    UPROPERTY(ReplicatedUsing=Refresh) FGuid Available;
    UFUNCTION() void Refresh();
    UPROPERTY() FClansCell Item; // Server only. Empty container stays in the scene.
#if !UE_BUILD_SHIPPING
    TSet<FGuid> FullAttempts, Attempts;
#endif
};
