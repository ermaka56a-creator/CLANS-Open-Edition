#include "ClansCharacter.h"

#if !UE_BUILD_SHIPPING
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/GameStateBase.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"

void AClansCharacter::RunVitalsTest(float DeltaSeconds)
{
    static const bool bServerTest = FParse::Param(FCommandLine::Get(), TEXT("ClansVitalsServer"));
    static const bool bDriverTest = FParse::Param(FCommandLine::Get(), TEXT("ClansVitalsDriver"));
    static const bool bObserverTest = FParse::Param(FCommandLine::Get(), TEXT("ClansVitalsObserver"));
    static const bool bRejoinTest = FParse::Param(FCommandLine::Get(), TEXT("ClansVitalsRejoin"));
    static const bool bView = FParse::Param(FCommandLine::Get(), TEXT("ClansVitalsView"));
    if (!(bServerTest || bDriverTest || bObserverTest || bRejoinTest || bView)) return;
    if (!GetPlayerState()) return;
    const auto* State = GetWorld()->GetGameState();
    if (!State) return;

    if (bView && IsLocallyControlled() && GetNetMode() == NM_Standalone)
    {
        VitalTime += DeltaSeconds;
        if (VitalStep == 0 && VitalTime > 1.f)
        {
            ServerTestAction(5);
            ServerTestAction(3);
            ++VitalStep;
        }
        else if (VitalStep == 1 && VitalTime > 6.f)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("CLANS-v003.png"),true,false);
            ++VitalStep;
        }
        else if (VitalStep == 2 && VitalTime > 9.f)
        {
            FPlatformMisc::RequestExit(false);
            ++VitalStep;
        }
        return;
    }
    if (GetWorld()->TimeSeconds >= NextVitalLog)
    {
        NextVitalLog = GetWorld()->TimeSeconds + 0.1f;
        UE_LOG(LogTemp, Display, TEXT("VITAL id=%d local=%d t=%.2f hp=%.1f life=%d en=%.2f cap=%.1f lock=%d speed=%.1f use=%d end=%.3f cost=%.2f"),
            GetPlayerState()->GetPlayerId(), int32(IsLocallyControlled()), State->GetServerWorldTimeSeconds(),
            Health->HP, int32(Health->Life), Stamina->Energy, Stamina->Capacity,
            int32(Stamina->bExhausted), GetVelocity().Size2D(), int32(!Medicine->CurrentItem.IsNone()),
            Medicine->BoostEnd, Stamina->CostFactor());
    }
    if (!IsLocallyControlled() || GetNetMode() != NM_Client) return;
    AClansCharacter* Other = nullptr;
    for (TActorIterator<AClansCharacter> It(GetWorld()); It; ++It)
        if (*It != this && It->GetPlayerState()) Other = *It;
    if (!Other) return;
    VitalTime += DeltaSeconds;
    if (bObserverTest)
    {
        if (VitalStep == 0 && Other->Health->Life == EClansLife::Downed)
        {
            // Leave time for an observable downed phase before the teammate reacts.
            VitalTime = 0.f;
            ++VitalStep;
        }
        else if (VitalStep == 1 && VitalTime >= 0.9f)
        {
            ServerAssist(true,FGuid());
            ++VitalStep;
        }
        return;
    }
    struct FCommand { float At; int32 Action; };
    static const FCommand Driver[] = {
        {1, 100}, {6.6f,101}, {6.8f,2}, {8.5f,5}, {9,0}, {9.5f,4},
        {11.3f,0}, {13.4f,1}, {17,255}, {17.6f,5}, {18,3}, {21,5},
        {22,3}, {25,3}, {28,102}
    };
    static const FCommand Rejoin[] = {
        {1,3}, {58,7}, {59,6}, {65,6}, {88,103}
    };
    const TConstArrayView<FCommand> Sequence = bRejoinTest ? MakeConstArrayView(Rejoin) : MakeConstArrayView(Driver);
    if (!Sequence.IsValidIndex(VitalStep) || VitalTime < Sequence[VitalStep].At) return;
    const int32 Action = Sequence[VitalStep++].Action;
    UE_LOG(LogTemp, Display, TEXT("VITAL_STEP %d at=%.2f"), Action, State->GetServerWorldTimeSeconds());
    if (Action == 100 || Action == 101)
    {
        auto* PC = CastChecked<APlayerController>(Controller);
        const bool bDown = Action == 100;
        for (const FKey& Key : {EKeys::W, EKeys::LeftShift})
            PC->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), Key,
                bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
    }
    else if (Action == 102 || Action == 103) FPlatformMisc::RequestExit(false);
    else ServerTestAction(uint8(Action));
}
#endif
