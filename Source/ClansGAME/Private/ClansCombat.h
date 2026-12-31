#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/ActorComponent.h"
#include "Engine/DataAsset.h"
#include "InputCoreTypes.h"
#include "ClansCombat.generated.h"

class AClansCharacter;
class UCameraComponent;
class UEnhancedInputComponent;
class UInputMappingContext;
class USoundBase;
class UAnimSequence;
class UTexture2D;
class UNiagaraSystem;

UENUM(BlueprintType)
enum class EClansTier : uint8 { Common, Green, Blue, Purple, Gold };
UENUM(BlueprintType)
enum class EClansModTier : uint8 { Green, Blue, Purple, Gold };
UENUM(BlueprintType)
enum class EClansSocket : uint8 { Optic, Muzzle, Magazine, Stock, Grip, Forearm, Light, Laser, Extra, Cosmetic };
UENUM(BlueprintType)
enum class EClansFireMode : uint8 { Single, Auto };
UENUM(BlueprintType)
enum class EClansCue : uint8 { Shot, Reload, Empty, Equip, Impact, Broken };
UENUM(BlueprintType)
enum class EClansAction : uint8
{
    Press, Release, Aim, Relax, Reload, Primary, Secondary, Mode, Holster, Cancel,
    Sight, Stabilizer, Supply, Swap, Repair, Left, Right, Stop
};

USTRUCT(BlueprintType)
struct FClansMod
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Id;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) EClansModTier Tier = EClansModTier::Green;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) EClansSocket Socket = EClansSocket::Optic;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.05")) float SpreadFactor = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.05")) float RecoilFactor = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.05")) float ZoomFactor = 1;
};

USTRUCT(BlueprintType)
struct FClansShape
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FVector Center = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FVector Size = FVector(10);
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FLinearColor Color = FLinearColor::White;
};

UCLASS(Blueprintable)
class AClansWeaponBase : public AActor
{
    GENERATED_BODY()
public:
    AClansWeaponBase();
    void Configure(const class UClansWeaponDefinition* Definition);
    UFUNCTION(BlueprintImplementableEvent) void OnPresentation(EClansCue Cue);
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Model;
};

UCLASS(BlueprintType)
class UClansWeaponDefinition : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Id;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FText Title;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FText Description;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Category;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) EClansTier Tier = EClansTier::Common;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float Damage = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.05")) float Interval = 0.3f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="10")) float Range = 1000;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Spread = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Recoil = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1")) int32 MagazineSize = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) int32 TestReserve = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.1")) float ReloadTime = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName AmmoType;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<EClansFireMode> Modes;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float AimSpeed = 10;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float AimFOV = 65;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float AimSpread = 0.4f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float MoveSpread = 1.65f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float EquipTime = 0.4f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1")) float MaxDurability = 100;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float Wear = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float CriticalFraction = 0.2f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> Compatible;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UTexture2D> Icon;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TSubclassOf<AClansWeaponBase> Presentation;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMesh> Mesh;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FClansShape> Shapes;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float TipOffset = 60;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<EClansCue,TObjectPtr<USoundBase>> Sounds;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<EClansCue,TObjectPtr<UAnimSequence>> Animations;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UAnimSequence> Hold;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UAnimSequence> Walk;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UAnimSequence> Run;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UNiagaraSystem> Flash;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UNiagaraSystem> Impact;
};

USTRUCT(BlueprintType)
struct FClansWeaponInstance
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) FGuid InstanceId;
    UPROPERTY(BlueprintReadOnly) TObjectPtr<UClansWeaponDefinition> Definition;
    UPROPERTY(BlueprintReadOnly) int32 Loaded = 0;
    UPROPERTY(NotReplicated,BlueprintReadOnly) int32 Reserve = 0;
    UPROPERTY(BlueprintReadOnly) float Durability = 0;
    UPROPERTY(BlueprintReadOnly) EClansFireMode Mode = EClansFireMode::Single;
    UPROPERTY(BlueprintReadOnly) TArray<FName> Installed;
    UPROPERTY(BlueprintReadOnly) int32 Shots = 0;
    void FinishReload();
    bool Consume();
    bool Toggle(const FClansMod& Mod, const TArray<FClansMod>& Catalog);
    FClansMod Stats(const TArray<FClansMod>& Catalog) const;
};

UCLASS(ClassGroup=CLANS, meta=(BlueprintSpawnableComponent))
class UClansEquipmentComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UClansEquipmentComponent();
    virtual void BeginPlay() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    UPROPERTY(Replicated, BlueprintReadOnly, Category="Equipment") TArray<FClansWeaponInstance> Items;
    UPROPERTY(Replicated, BlueprintReadOnly, Category="Equipment") int32 Active = INDEX_NONE;
    UPROPERTY(Replicated, BlueprintReadOnly, Category="Equipment") int32 Primary = 0;
    FClansWeaponInstance* Current();
    bool RepairCurrent(float Amount);
};

UENUM(BlueprintType)
enum class EClansRangeKind : uint8 { Target, Moving, Supply, Swap, Repair, Barrier };

UCLASS()
class AClansRangeObject : public AActor
{
    GENERATED_BODY()
public:
    AClansRangeObject();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual float TakeDamage(float Amount, const FDamageEvent& Event, AController* EventInstigator, AActor* Source) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    UPROPERTY(EditAnywhere, Replicated, BlueprintReadOnly, Category="Range") EClansRangeKind Kind = EClansRangeKind::Target;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Surface;
    UPROPERTY(VisibleAnywhere) TObjectPtr<class UTextRenderComponent> Label;
    UPROPERTY(ReplicatedUsing=UpdateLabel) int32 Hits = 0;
    UPROPERTY(ReplicatedUsing=UpdateLabel) float Received = 0;
    UFUNCTION() void UpdateLabel();
private:
    FVector Origin;
};

UCLASS(ClassGroup=CLANS, meta=(BlueprintSpawnableComponent))
class UClansCombatComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UClansCombatComponent();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    UPROPERTY(EditDefaultsOnly, Category="Controls") TMap<EClansAction,FKey> Keys;
    UPROPERTY(EditDefaultsOnly, Category="Controls") FKey ShoulderKey;
    UPROPERTY(EditDefaultsOnly, Category="View") float AimArmLength = 175;
    UPROPERTY(EditDefaultsOnly, Category="Range") float ServiceRadius = 240;
    UPROPERTY(Replicated, BlueprintReadOnly, Category="Combat") double ReloadEnd = 0;
    UPROPERTY(Replicated, BlueprintReadOnly, Category="Combat") double ReadyAt = 0;
    UPROPERTY(Replicated, BlueprintReadOnly, Category="Combat") bool bAiming = false;
    UPROPERTY(Replicated) bool bLeft = false;
    UPROPERTY(Replicated) int32 LastHit = 0;
    void Setup(UEnhancedInputComponent* Input,UInputMappingContext* Mapping);
    void InputAction(EClansAction Action);
    void Step(float Delta);
    void Stop();
    float AimAlpha = 0;
    float Kick = 0;
    float SpreadDegrees() const;
    bool IsBusy() const;
    bool CanUse() const;
    UFUNCTION(Server,Reliable) void ServerCommand(EClansAction Action);
    UFUNCTION(NetMulticast,Unreliable) void Cue(EClansCue Event, FVector_NetQuantize Point, int32 ItemIndex);
private:
    UPROPERTY() TObjectPtr<AClansCharacter> User;
    UPROPERTY() TObjectPtr<AClansWeaponBase> View;
    UPROPERTY() TObjectPtr<UAnimSequence> Pose;
    int32 Shown = INDEX_NONE;
    bool bPressed = false;
    bool bHoldAim = false;
    double NextShot = 0;
    double NextService = 0;
    double NextLocal = 0;
    double NextCue = 0;
    double NextPose = 0;
    double BurstWindow = 0;
    int32 Requests = 0;
    float NormalLength = 0;
    float DrawAlpha = 0;
    void Equip(int32 Index);
    void Fire();
    void Animate(float Delta);
    void Feedback(EClansCue Event);
    void Service(EClansAction Action);
    void CancelReload();
    friend class AClansHUD;
#if !UE_BUILD_SHIPPING
    void TestStep(float Delta);
    int32 Phase = 0;
    float Clock = 0;
    float SampleAt = 0;
#endif
};
