#pragma once
#include "ClansCombat.h"
#include "ClansArmor.generated.h"

UENUM(BlueprintType)
enum class EClansGearSlot : uint8 { Vest, Helmet, Bag, Primary, Secondary };
UENUM()
enum class EClansBench : uint8 { Wear, Supply, Inspect, Repair, Body, Head };
UENUM()
enum class EClansArmorOp : uint8 { Install, Cancel, Use };

UCLASS(BlueprintType)
class UClansPlateDefinition : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere) FName Family = TEXT("Training");
    UPROPERTY(EditAnywhere) float Capacity = 25;
    UPROPERTY(EditAnywhere) float Fraction = .55f;
    UPROPERTY(EditAnywhere) float Seconds = 3;
    UPROPERTY(EditAnywhere) TObjectPtr<UStaticMesh> Model;
};

UCLASS(BlueprintType)
class UClansArmorDefinition : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere,BlueprintReadOnly) FName Id;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) FText Title;
    UPROPERTY(EditAnywhere) FText Description;
    UPROPERTY(EditAnywhere) EClansGearSlot Slot = EClansGearSlot::Vest;
    UPROPERTY(EditAnywhere) EClansTier Tier = EClansTier::Common;
    UPROPERTY(EditAnywhere) FName Family = TEXT("Training");
    UPROPERTY(EditAnywhere) float Capacity = 100;
    UPROPERTY(EditAnywhere) float Fraction = .25f;
    UPROPERTY(EditAnywhere) float WornEfficiency = .5f;
    UPROPERTY(EditAnywhere) int32 Price = 0;
    UPROPERTY(EditAnywhere) TObjectPtr<UTexture2D> Icon;
    UPROPERTY(EditAnywhere) TObjectPtr<UStaticMesh> Model;
    UPROPERTY(EditAnywhere) FLinearColor Tint = FLinearColor::White;
    UPROPERTY(EditAnywhere) FVector Size = FVector(32,45,46);
    UPROPERTY(EditAnywhere) FVector Offset = FVector::ZeroVector;
    int32 Slots() const { return Slot==EClansGearSlot::Vest ? FMath::Clamp(int32(Tier)+1,1,5) : 0; }
};

USTRUCT(BlueprintType)
struct FClansPlate
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) FGuid Guid;
    UPROPERTY(BlueprintReadOnly) TObjectPtr<UClansPlateDefinition> Spec;
    UPROPERTY(BlueprintReadOnly) float Value = 0;
};

USTRUCT(BlueprintType)
struct FClansArmorItem
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) FGuid Guid;
    UPROPERTY(BlueprintReadOnly) TObjectPtr<UClansArmorDefinition> Spec;
    UPROPERTY(BlueprintReadOnly) float Value = 0;
    UPROPERTY(BlueprintReadOnly) TArray<FClansPlate> Plates;
    int32 Available() const;
    float Resolve(float Amount);
};

USTRUCT(BlueprintType)
struct FClansProtection
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) FClansArmorItem Vest;
    UPROPERTY(BlueprintReadOnly) FClansArmorItem Helmet;
    UPROPERTY(BlueprintReadOnly) FGuid Transfer;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FClansProtectionLost,const FClansProtection&,Snapshot);

UCLASS()
class AClansArmorBench : public AActor
{
    GENERATED_BODY()
public:
    AClansArmorBench();
    virtual void BeginPlay() override;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Base;
    UPROPERTY(EditAnywhere) EClansBench Task = EClansBench::Wear;
    UPROPERTY(EditAnywhere) TObjectPtr<UClansArmorDefinition> Offer;
    UPROPERTY(EditAnywhere) float TestAmount = 20;
};

UCLASS(ClassGroup=CLANS,meta=(BlueprintSpawnableComponent))
class UClansArmor : public UActorComponent
{
    GENERATED_BODY()
public:
    UClansArmor();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    UPROPERTY(Replicated,BlueprintReadOnly,Category="Protection") FClansProtection Gear;
    UPROPERTY(Replicated,BlueprintReadOnly,Category="Protection") double Finish = 0;
    UPROPERTY(BlueprintAssignable) FClansProtectionLost OnTransfer;
    UPROPERTY(EditDefaultsOnly,Category="Protection") float UpperZone = .72f;
    UPROPERTY(EditDefaultsOnly,Category="Protection") int32 Limit = 8;
    UPROPERTY(EditDefaultsOnly,Category="Protection") float Radius = 180;
    UFUNCTION(BlueprintPure) FClansProtection Snapshot() const { return Gear; }
    UFUNCTION(BlueprintAuthorityOnly, BlueprintCallable) bool Repair(EClansGearSlot Slot,float Amount);
    void Step(float Delta);
    void Install();
    void BeginInstall() { Start(); }
    void Cancel();
    void Use();
    void Interrupt();
    void Release();
    float Resolve(float Amount);
    bool bUpper = false;
    AClansArmorBench* Nearest() const;
    UFUNCTION(Server,Reliable) void Request(EClansArmorOp Op,uint32 Serial);
private:
    uint32 Sent=0, Accepted=0;
    double NextUse=0;
    int32 Pending=INDEX_NONE;
    FGuid Reserved, Carrier;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> HeadView;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> BodyView;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> PlateView;
    void Display();
    void Start();
    void Complete();
    void Station(AClansArmorBench* Bench);
    bool Eligible() const;
#if !UE_BUILD_SHIPPING
    void Test(float Delta);
    int32 Phase=0;
    float Clock=0, Wake=0;
    int32 Transfers=0;
#endif
};
