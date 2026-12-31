#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Subsystems/WorldSubsystem.h"
#include "ClansVitals.generated.h"

class AClansCharacter;
class UDamageType;


UENUM(BlueprintType)
enum class EClansLife : uint8 { Alive, Downed, Dead, Reviving };

UENUM(BlueprintType)
enum class EClansEffect : uint8 { Heal, RestoreStamina, Adrenaline };

UENUM(BlueprintType)
enum class EClansItemIcon : uint8 { Cross, DoubleCross, Bolt, Pulse };

USTRUCT(BlueprintType)
struct FClansItem
{
    GENERATED_BODY()

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FName Id;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FText Label;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) EClansEffect Effect = EClansEffect::Heal;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin="0.1")) float UseSeconds = 1.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin="0")) float Amount = 0.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin="0")) float Duration = 0.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) bool bInterruptible = true;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) EClansItemIcon Icon = EClansItemIcon::Cross;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FName InventoryId;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin="1")) int32 Units = 1;
};

USTRUCT(BlueprintType)
struct FClansBoost
{
    GENERATED_BODY()

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin="1")) float WindowSeconds = 180;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin="1")) int32 Uses = 2;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin="0")) float ExtraCapacity = 0.30f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin="0")) float ExtraRegen = 0.50f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin="0", ClampMax="1")) float CostReduction = 0.25f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin="0", ClampMax="1")) float DamageReduction = 0.10f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin="0", ClampMax="1")) float FutureResistance = 0.30f;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FClansHealthChanged, float, HP, EClansLife, Life);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FClansItemConsumed, FName, InventoryId, int32, Units);

UCLASS(ClassGroup=CLANS, meta=(BlueprintSpawnableComponent))
class UClansHealthComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UClansHealthComponent();
    virtual void BeginPlay() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Health") float MaxHealth = 100.f;
    UPROPERTY(ReplicatedUsing=Notify, BlueprintReadOnly, Category="Health") float HP = 100.f;
    UPROPERTY(ReplicatedUsing=Notify, BlueprintReadOnly, Category="Health") EClansLife Life = EClansLife::Alive;
    UPROPERTY(Replicated, BlueprintReadOnly, Category="Health") double BleedEnd = 0;
    UPROPERTY(Replicated, BlueprintReadOnly, Category="Health") double ReviveEnd = 0;
    UPROPERTY(EditDefaultsOnly, Category="Health", meta=(ClampMin="1")) float DownSeconds = 20.f;
    UPROPERTY(EditDefaultsOnly, Category="Health", meta=(ClampMin="0.1")) float ReviveSeconds = 3.f;
    UPROPERTY(EditDefaultsOnly, Category="Health", meta=(ClampMin="1", ClampMax="100")) float ReviveHP = 30.f;
    UPROPERTY(BlueprintAssignable) FClansHealthChanged OnHealthChanged;
    UFUNCTION(BlueprintNativeEvent) float AfterArmor(float Damage, const UDamageType* Type) const;
    UFUNCTION(BlueprintNativeEvent) float DownTimeMultiplier() const;

    bool Heal(float Amount);
    void UpdateLife(double Now);
    bool StartRevive(AClansCharacter* Helper);
    void CancelRevive(AClansCharacter* Helper);
    bool IsAlive() const { return Life == EClansLife::Alive; }
private:
    UFUNCTION() void Notify();
    UFUNCTION() void Damaged(AActor* Actor, float Amount, const UDamageType* Type,
                             AController* Instigator, AActor* Source);
    TWeakObjectPtr<AClansCharacter> Rescuer;
    bool CanAssist(AClansCharacter* Helper) const;
};

UCLASS(ClassGroup=CLANS, meta=(BlueprintSpawnableComponent))
class UClansStaminaComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UClansStaminaComponent();
    bool MiamiInspection() const;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UPROPERTY(Replicated, BlueprintReadOnly, Category="Stamina") float Energy = 100.f;
    UPROPERTY(Replicated, BlueprintReadOnly, Category="Stamina") float Capacity = 100.f;
    UPROPERTY(Replicated, BlueprintReadOnly, Category="Stamina") bool bExhausted = false;
    UPROPERTY(EditDefaultsOnly, Category="Stamina", meta=(ClampMin="1")) float BaseCapacity = 100.f;
    UPROPERTY(EditDefaultsOnly, Category="Stamina", meta=(ClampMin="0")) float Drain = 20.f;
    UPROPERTY(EditDefaultsOnly, Category="Stamina", meta=(ClampMin="0")) float Regen = 16.f;
    UPROPERTY(EditDefaultsOnly, Category="Stamina", meta=(ClampMin="0")) float Delay = 1.5f;
    UPROPERTY(EditDefaultsOnly, Category="Stamina", meta=(ClampMin="0")) float JumpCost = 12.f;
    UPROPERTY(EditDefaultsOnly, Category="Stamina", meta=(ClampMin="1")) float RecoveryThreshold = 20.f;
    void Advance(float Delta, bool bSprinting, bool bAlive);
    void Spend(float Amount);
    bool Restore(float Amount);
    float CostFactor() const;
private:
    double ResumeAt = 0;
};

struct FClansUseHistory
{
    TWeakObjectPtr<APlayerController> Guest;
    TArray<double> Successes;
    double Expires = 0;
};

UCLASS()
class UClansUsageLedger : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    FClansUseHistory& History(APlayerController* Player);
private:
    TMap<FString, FClansUseHistory> Records;
    TMap<FString, TArray<FClansUseHistory>> Guests;
};

UCLASS(ClassGroup=CLANS, meta=(BlueprintSpawnableComponent))
class UClansMedicine : public UActorComponent
{
    GENERATED_BODY()
public:
    UClansMedicine();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Medicine") TArray<FClansItem> Items;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Medicine") FClansBoost Boost;
    UPROPERTY(Replicated, BlueprintReadOnly, Category="Medicine") double BoostEnd = 0;
    UPROPERTY(Replicated, BlueprintReadOnly, Category="Medicine") double UseEnd = 0;
    UPROPERTY(Replicated, BlueprintReadOnly, Category="Medicine") FName CurrentItem;
    UPROPERTY(BlueprintAssignable) FClansItemConsumed OnConsumed;
    bool Active() const;
    void BeginUse(FName Id);
    void Interrupt(bool bForce = false);
    void Advance(double Now);
    void Reconnect();
    const FClansItem* Find(FName Id) const;
private:
    double NextRequest = 0;
    bool Eligible(const FClansItem& Item) const;
    FClansUseHistory* Ledger() const;
};
