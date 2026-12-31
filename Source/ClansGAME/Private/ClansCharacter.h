#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/SpringArmComponent.h"
#include "ClansVitals.h"
#include "ClansCombat.h"
#include "ClansArmor.h"
#include "ClansInventory.h"
#include "ClansCharacter.generated.h"

class UInputMappingContext;
class UCameraComponent;
class UInputAction;
struct FInputActionValue;


UCLASS(ClassGroup=CLANS, meta=(BlueprintSpawnableComponent))
class UClansInteractionComponent : public UActorComponent
{
    GENERATED_BODY()
};

UCLASS()
class UClansCameraArm : public USpringArmComponent
{
    GENERATED_BODY()
public:
    UClansCameraArm();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="View", meta=(ClampMin="0.01", ClampMax="5"))
    float Sensitivity = 0.18f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="View", meta=(ClampMin="55", ClampMax="120"))
    float FieldOfView = 90.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="View")
    float ShoulderDistance = 52.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="View", meta=(ClampMin="1"))
    float ShoulderSpeed = 10.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="View")
    float PivotHeight = 60.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="View")
    float CrouchedPivotHeight = 27.f;

    bool bLeft = false;

private:
    float StanceBlend = 0.f;

protected:
    virtual void UpdateDesiredArmLocation(bool bTrace, bool bLag, bool bRotationLag, float DeltaTime) override;
};

UCLASS()
class AClansCharacter : public ACharacter
{
    GENERATED_BODY()
public:
    AClansCharacter();
    bool IsSlice() const;
    void SliceTick(float Dt);
    void SliceTest(float Dt);
    void SliceLight();
    void SliceRide();
    void SliceUse(){ if(!bDriving && !bAlternate) BeginAssist(); }
    void SliceAlt(){ if(!bDriving && bAlternate) BeginAssist(); }
    bool bSliceInit=false,bEvening=false,bWet=true,bInvert=false,bAlternate=false,bDriving=false;
    float SliceVolume=1,DriveSpeed=0,SliceWait=0,SliceElapsed=0;
    int32 SliceNode=0;
    bool bTourInput=false,bTourDrain=false;
    float TourRun=0,TourLongest=0;
    TWeakObjectPtr<AActor> SliceCar;
    void SliceHUD(class AClansHUD* H,class UCanvas* Screen) const;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Inventory") TObjectPtr<UClansInventoryComponent> Inventory;
    virtual void CalcCamera(float DeltaTime,FMinimalViewInfo& OutResult) override;
    void ReviewAction(int Action);
    void ReviewPlan(){ReviewAction(1);}
    void ReviewGallery(){ReviewAction(2);}
    void ReviewNext(){ReviewAction(3);}
    void ReviewReset(){ReviewAction(4);}
    void DepositLoot() { if (!IsMenuOpen()) Inventory->HomeAction(false); }
    void NextRaid() { if (!IsMenuOpen()) Inventory->HomeAction(true); }
    void OpenInventory() { if (!IsMenuOpen()) Inventory->Toggle(); }
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Protection") TObjectPtr<UClansArmor> Armor;
    UPROPERTY(EditDefaultsOnly, Category="Protection") TObjectPtr<UClansPlateDefinition> TrainingPlate;
    virtual float TakeDamage(float Amount,const FDamageEvent& Event,AController* EventInstigator,AActor* Source) override;
    void StartPlate() { if (!IsMenuOpen()) Armor->Install(); }
    void StopPlate() { Armor->Cancel(); }
    void UseBench() { if (!IsMenuOpen()) Armor->Use(); }
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat") TObjectPtr<UClansCombatComponent> Combat;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat") TObjectPtr<UClansEquipmentComponent> Equipment;
    UPROPERTY(EditDefaultsOnly, Category="Combat") TArray<TObjectPtr<UClansWeaponDefinition>> TestLoadout;
    UPROPERTY(EditDefaultsOnly, Category="Combat") TArray<FClansMod> TestMods;
    virtual void PossessedBy(AController* NewController) override;
    virtual bool CanJumpInternal_Implementation() const override;
    virtual void OnJumped_Implementation() override;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Vitals") TObjectPtr<UClansHealthComponent> Health;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Vitals") TObjectPtr<UClansStaminaComponent> Stamina;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Vitals") TObjectPtr<UClansMedicine> Medicine;
    bool IsAssisting() const;
    void StopAssisting();
    UFUNCTION(Server, Reliable) void ServerAssist(bool bStart, FGuid Requested);
    UFUNCTION(Server, Reliable) void ServerTestAction(uint8 Code);
    void ApplyMovementLimit();
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    virtual void PawnClientRestart() override;
    virtual void UnPossessed() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaSeconds) override;
    bool IsMenuOpen() const { return bMenu || Inventory->bOpen; }
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="View")
    TObjectPtr<UClansCameraArm> Arm;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="View")
    TObjectPtr<UCameraComponent> Camera;

private:
#if !UE_BUILD_SHIPPING
    void RunInputTest(float DeltaSeconds);
    void RunVitalsTest(float DeltaSeconds);
    float VitalTime = 0.f;
    float NextVitalLog = 0.f;
    int32 VitalStep = 0;
    float TestTime = 0.f;
    int32 TestStep = 0;
#endif
    UPROPERTY(Transient)
    TObjectPtr<UInputMappingContext> Mapping;

    TWeakObjectPtr<class UEnhancedInputLocalPlayerSubsystem> ActiveInput;
    TWeakObjectPtr<UClansHealthComponent> Assisted;
    double NextAssist = 0;
    double NextHit = 0;
    void BeginAssist();
    void EndAssist();
    void TestAction(uint8 Code);
    bool bMenu = false;
    bool bRunning = false;
    void ClearInput();
    void Move(const FInputActionValue& Value);
    void Look(const FInputActionValue& Value);
    void StartRun();
    void EndRun();
    void StartJump();
    void Duck();
    void Stand();
    void ChangeShoulder();
    void ToggleMenu();
    void IncreaseFov();
    void DecreaseFov();
    void IncreaseSensitivity();
    void DecreaseSensitivity();
    void SetRunning(bool bEnabled);
    UFUNCTION(Server, Reliable)
    void ServerSetRunning(bool bEnabled);
};

UCLASS()
class AClansHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
    void DrawCombat(const AClansCharacter& Player);
    void DrawVitals(const AClansCharacter& Player);
};

UCLASS()
class AClansGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    AClansGameMode();
    UFUNCTION(BlueprintNativeEvent) bool AreAllies(AClansCharacter* A, AClansCharacter* B) const;
#if !UE_BUILD_SHIPPING
    virtual void Tick(float DeltaSeconds) override;
private:
    float NextSample = 0.f;
#endif
};
