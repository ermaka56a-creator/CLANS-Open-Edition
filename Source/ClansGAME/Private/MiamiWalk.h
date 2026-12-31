#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "MiamiWalk.generated.h"

UCLASS()
class AMiamiWalk : public ACharacter
{
    GENERATED_BODY()
public:
    AMiamiWalk();
    virtual void Tick(float D) override;
    virtual void CalcCamera(float D,FMinimalViewInfo& V) override;
    UPROPERTY() TObjectPtr<class USpringArmComponent> Arm;
    UPROPERTY() TObjectPtr<class UCameraComponent> Lens;
    void Inspect(float D);
    int CameraIndex=0,Node=0,Shot=0;
    float Wait=0,Elapsed=0;
};
UCLASS()
class AMiamiWalkMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    AMiamiWalkMode();
};
UCLASS()
class AMiamiPlanHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
};
