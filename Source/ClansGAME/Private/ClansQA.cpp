#include "ClansCharacter.h"

#if !UE_BUILD_SHIPPING
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Components/SkeletalMeshComponent.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"
#include "Camera/CameraComponent.h"

namespace
{
    void LogPawns(UWorld* World)
    {
        for (TActorIterator<AClansCharacter> It(World); It; ++It)
        {
            const APlayerState* State = It->GetPlayerState();
            if (!State) continue;
            const FVector Location = It->GetActorLocation();
            UE_LOG(LogTemp, Display, TEXT("CLANS_SAMPLE id=%d local=%d x=%.1f y=%.1f z=%.1f speed=%.1f crouch=%d shoulder=%.1f yaw=%.1f anim=%d menu=%d fov=%.0f"),
                State->GetPlayerId(), int32(It->IsLocallyControlled()), Location.X, Location.Y, Location.Z,
                It->GetVelocity().Size2D(), int32(It->bIsCrouched), It->Arm->SocketOffset.Y,
                It->GetControlRotation().Yaw, int32(It->GetMesh()->GetAnimInstance() != nullptr),
                int32(It->IsMenuOpen()), It->Arm->FieldOfView);
        }
    }
}

void AClansGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (GetWorld()->TimeSeconds >= NextSample)
    {
        NextSample = GetWorld()->TimeSeconds + 0.1f;
        LogPawns(GetWorld());
    }
}

void AClansCharacter::RunInputTest(float DeltaSeconds)
{
    static const bool bDriver = FParse::Param(FCommandLine::Get(), TEXT("ClansDriverQA"));
    static const bool bObserver = FParse::Param(FCommandLine::Get(), TEXT("ClansObserverQA"));
    static const bool bWallTest = FParse::Param(FCommandLine::Get(), TEXT("ClansWallQA"));
    if (!bDriver && !bObserver && !bWallTest) return;
    auto* PC = Cast<APlayerController>(Controller);
    if (!PC || PC->GetPawn() != this) return;
    if (bWallTest && GetNetMode() == NM_Standalone)
    {
        TestTime += DeltaSeconds;
        auto BackKey = [PC](EInputEvent Event)
        {
            PC->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0),
                EKeys::S, Event, Event == IE_Pressed ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
        };
        if (TestStep == 0 && TestTime > 5.f)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("CLANS-view.png"), false, false);
            ++TestStep;
        }
        else if (TestStep == 1 && TestTime > 7.f)
        {
            BackKey(IE_Pressed);
            ++TestStep;
        }
        else if (TestStep == 2 && TestTime > 12.f)
        {
            BackKey(IE_Released);
            const double BodyX = GetActorLocation().X;
            const double CameraX = Camera->GetComponentLocation().X;
            const bool bPassed = FMath::IsNearlyEqual(BodyX, -2540.0, 3.0)
                && CameraX > -2580.0 && Arm->IsCollisionFixApplied();
            UE_LOG(LogTemp, Display, TEXT("CLANS_WALL %s bodyX=%.1f cameraX=%.1f"),
                bPassed ? TEXT("PASS") : TEXT("FAIL"), BodyX, CameraX);
            ++TestStep;
        }
        else if (TestStep == 3 && TestTime > 13.f)
        {
            ++TestStep;
            FPlatformMisc::RequestExit(false);
        }
        return;
    }
    if (GetNetMode() != NM_Client) return;
    int32 Ready = 0;
    for (TActorIterator<AClansCharacter> It(GetWorld()); It; ++It)
    {
        if (It->GetPlayerState()) ++Ready;
    }
    if (Ready < 2 && TestTime == 0.f) return;
    const float Previous = TestTime;
    TestTime += DeltaSeconds;
    if (int32(Previous * 10) != int32(TestTime * 10)) LogPawns(GetWorld());
    if (!bDriver) return;

    struct FStep { float Time; FKey Key; bool Press; };
    static const FStep Steps[] = {
        {2.f,EKeys::W,true}, {3.f,EKeys::LeftShift,true}, {3.6f,EKeys::SpaceBar,true},
        {3.85f,EKeys::SpaceBar,false}, {4.7f,EKeys::LeftShift,false}, {5.f,EKeys::W,false},
        {5.4f,EKeys::LeftControl,true}, {5.6f,EKeys::Q,true}, {5.8f,EKeys::Q,false},
        {6.6f,EKeys::LeftControl,false}, {7.f,EKeys::Escape,true}, {7.2f,EKeys::Escape,false},
        {7.4f,EKeys::Up,true}, {7.6f,EKeys::Up,false}, {8.f,EKeys::Escape,true},
        {8.2f,EKeys::Escape,false}, {8.5f,EKeys::MouseX,true}, {9.f,EKeys::D,true},
        {9.7f,EKeys::D,false}, {10.f,EKeys::S,true}, {10.5f,EKeys::S,false},
        {11.f,EKeys::A,true}, {11.6f,EKeys::A,false}
    };
    const auto Device = FInputDeviceId::CreateFromInternalId(0);
    while (TestStep < UE_ARRAY_COUNT(Steps) && TestTime >= Steps[TestStep].Time)
    {
        const FStep& Step = Steps[TestStep++];
        if (Step.Key == EKeys::MouseX)
        {
            PC->InputKey(FInputKeyEventArgs(nullptr, Device, Step.Key, 120.f, DeltaSeconds, 1, FPlatformTime::Cycles64()));
        }
        else
        {
            PC->InputKey(FInputKeyEventArgs(nullptr, Device, Step.Key,
                Step.Press ? IE_Pressed : IE_Released, Step.Press ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
        }
    }
}
#endif
