#include "ClansCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "MiamiReview.h"
#include "ClansLoot.h"
#include "Engine/DamageEvents.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "GameFramework/Controller.h"
#include "GameFramework/GameStateBase.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/DamageType.h"

UClansCameraArm::UClansCameraArm()
{
    TargetArmLength = 285.f;
    bUsePawnControlRotation = true;
    bDoCollisionTest = true;
    ProbeSize = 14.f;
    bEnableCameraLag = true;
    CameraLagSpeed = 16.f;
    CameraLagMaxDistance = 32.f;
    bEnableCameraRotationLag = true;
    CameraRotationLagSpeed = 22.f;
}

void UClansCameraArm::UpdateDesiredArmLocation(bool bTrace, bool bLag, bool bRotationLag, float DeltaTime)
{
    const ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
    const bool bLow = OwnerCharacter && OwnerCharacter->bIsCrouched;
    // CharacterMovement keeps the mesh origin at the foot plane even when the
    // capsule centre changes. The arm is attached to that origin, not a bone.
    const float Standing = OwnerCharacter ? OwnerCharacter->GetClass()->GetDefaultObject<ACharacter>()
        ->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 0.f;
    const float Target = bLow ? 1.f : 0.f;
    StanceBlend = FMath::FInterpConstantTo(StanceBlend,Target,DeltaTime,4.5f);
    TargetOffset.Z = Standing + FMath::Lerp(PivotHeight,CrouchedPivotHeight,StanceBlend);
    SocketOffset.Y = FMath::FInterpTo(SocketOffset.Y, bLeft ? -ShoulderDistance : ShoulderDistance,
                                     DeltaTime, ShoulderSpeed);
    Super::UpdateDesiredArmLocation(bTrace, bLag, bRotationLag, DeltaTime);
}

AClansCharacter::AClansCharacter()
{
    PrimaryActorTick.bCanEverTick = true;
    SetReplicates(true);
    bUseControllerRotationYaw = false;
    GetCapsuleComponent()->InitCapsuleSize(40.f, 92.f);
    auto* Movement = GetCharacterMovement();
    Movement->bOrientRotationToMovement = true;
    Movement->RotationRate = FRotator(0, 560, 0);
    Movement->GetNavAgentPropertiesRef().bCanCrouch = true;
    Movement->SetCrouchedHalfHeight(60.f);
    Movement->MaxWalkSpeed = 235.f;
    Movement->MaxWalkSpeedCrouched = 145.f;
    Movement->MaxAcceleration = 1250.f;
    Movement->BrakingDecelerationWalking = 1050.f;
    Movement->GroundFriction = 4.f;
    Movement->JumpZVelocity = 455.f;
    Movement->AirControl = 0.3f;

    GetMesh()->SetRelativeLocationAndRotation(FVector(0,0,-92), FRotator(0,-90,0));
    GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    // Local Open Edition test avatar. Engine primitive is referenced, not redistributed.
    auto* OpenBody = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("OpenEditionBody"));
    OpenBody->SetupAttachment(GetCapsuleComponent());
    static ConstructorHelpers::FObjectFinder<UStaticMesh> OpenCube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    OpenBody->SetStaticMesh(OpenCube.Object);
    OpenBody->SetRelativeScale3D(FVector(0.55f,0.55f,1.55f));
    OpenBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

    Arm = CreateDefaultSubobject<UClansCameraArm>(TEXT("ShoulderCamera"));
    Arm->SetupAttachment(GetMesh());
    Arm->SetAbsolute(false,false,true);
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("ViewCamera"));
    Camera->SetupAttachment(Arm, USpringArmComponent::SocketName);

    Armor = CreateDefaultSubobject<UClansArmor>(TEXT("Armor"));
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
    Health = CreateDefaultSubobject<UClansHealthComponent>(TEXT("Health"));
    Medicine = CreateDefaultSubobject<UClansMedicine>(TEXT("Medicine"));
    Stamina = CreateDefaultSubobject<UClansStaminaComponent>(TEXT("Stamina"));
    Inventory = CreateDefaultSubobject<UClansInventoryComponent>(TEXT("Inventory"));
    CreateDefaultSubobject<UClansInteractionComponent>(TEXT("Interaction"));
    Combat = CreateDefaultSubobject<UClansCombatComponent>(TEXT("Combat"));
    Equipment = CreateDefaultSubobject<UClansEquipmentComponent>(TEXT("Equipment"));
}

float AClansCharacter::TakeDamage(float Amount,const FDamageEvent& Event,AController* EventInstigator,AActor* Source)
{
    if (!HasAuthority() || !FMath::IsFinite(Amount) || Amount<=0) return 0;
    bool Upper=Armor->bUpper;
    if (Event.IsOfType(FPointDamageEvent::ClassID))
    {
        const auto& Hit=static_cast<const FPointDamageEvent&>(Event).HitInfo;
        Upper=Hit.ImpactPoint.Z-GetActorLocation().Z >= Armor->UpperZone*GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    }
    TGuardValue<bool> Zone(Armor->bUpper,Upper);
    return Super::TakeDamage(Amount,Event,EventInstigator,Source);
}

void AClansCharacter::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (HasAuthority())
    {
        const double Now = GetWorld()->GetTimeSeconds();
        Health->UpdateLife(Now);
        Medicine->Advance(Now);
        const bool bSprint = bRunning && !bIsCrouched && Medicine->CurrentItem.IsNone()
            && GetVelocity().Size2D() > 5 && GetCharacterMovement()->IsMovingOnGround();
        Stamina->Advance(DeltaSeconds, bSprint, Health->IsAlive());
    }
    ApplyMovementLimit();
#if !UE_BUILD_SHIPPING
    RunVitalsTest(DeltaSeconds);
#endif
    Inventory->Step(DeltaSeconds);
    if (IsLocallyControlled() && IsSlice()) SliceTick(DeltaSeconds);
    Armor->Step(DeltaSeconds);
    Combat->Step(DeltaSeconds);
    if (GetNetMode() == NM_DedicatedServer) return;
#if !UE_BUILD_SHIPPING
    if (IsLocallyControlled()) RunInputTest(DeltaSeconds);
#endif
    // Stand-in until the mannequin has a dedicated crouch animation set.
    const float Height = FMath::FInterpTo(GetMesh()->GetRelativeScale3D().Z,
                                         bIsCrouched ? 0.64f : 1.f, DeltaSeconds, 15.f);
    GetMesh()->SetRelativeScale3D(FVector(1, 1, Height));
}

void AClansCharacter::ClearInput()
{
    if (ActiveInput.IsValid() && Mapping) ActiveInput->RemoveMappingContext(Mapping);
    ActiveInput.Reset();
}

void AClansCharacter::PawnClientRestart()
{
    ClearInput();
    Super::PawnClientRestart();
    auto* PC = Cast<APlayerController>(Controller);
    if (PC && Mapping)
    {
        ActiveInput = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer());
        if (ActiveInput.IsValid()) ActiveInput->AddMappingContext(Mapping, 0);
    }
}

void AClansCharacter::UnPossessed()
{
    ClearInput();
    StopAssisting();
    Armor->Interrupt();
    Combat->Stop();
    Medicine->Interrupt(true);
    SetRunning(false);
    bMenu = false;
    Inventory->Disconnect();
    Super::UnPossessed();
}

void AClansCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
    ClearInput();
    Inventory->Disconnect();
    Super::EndPlay(Reason);
}

void AClansCharacter::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    auto* Enhanced = CastChecked<UEnhancedInputComponent>(Input);
    Mapping = NewObject<UInputMappingContext>(this);
    auto Axis = [this](FKey X, FKey Y)
    {
        auto* Action = NewObject<UInputAction>(Mapping);
        Action->ValueType = EInputActionValueType::Axis2D;
        Mapping->MapKey(Action, X);
        Mapping->MapKey(Action, Y).Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(Mapping));
        return Action;
    };
    auto* MoveAction = Axis(EKeys::D, EKeys::W);
    Mapping->MapKey(MoveAction, EKeys::A).Modifiers.Add(NewObject<UInputModifierNegate>(Mapping));
    auto& Back = Mapping->MapKey(MoveAction, EKeys::S);
    Back.Modifiers.Add(NewObject<UInputModifierNegate>(Mapping));
    Back.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(Mapping));
    Enhanced->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AClansCharacter::Move);
    Enhanced->BindAction(Axis(EKeys::MouseX, EKeys::MouseY), ETriggerEvent::Triggered, this, &AClansCharacter::Look);

    using Handler = void (AClansCharacter::*)();
    auto Bind = [this, Enhanced](FKey Key, Handler Press, Handler Release = nullptr)
    {
        auto* Action = NewObject<UInputAction>(Mapping);
        Mapping->MapKey(Action, Key);
        Enhanced->BindAction(Action, ETriggerEvent::Started, this, Press);
        if (Release)
        {
            Enhanced->BindAction(Action, ETriggerEvent::Completed, this, Release);
            Enhanced->BindAction(Action, ETriggerEvent::Canceled, this, Release);
        }
    };
    Bind(EKeys::LeftShift, &AClansCharacter::StartRun, &AClansCharacter::EndRun);
    Bind(EKeys::LeftControl, &AClansCharacter::Duck, &AClansCharacter::Stand);
    Bind(EKeys::SpaceBar, &AClansCharacter::StartJump, &AClansCharacter::StopJumping);
    Bind(Combat->ShoulderKey, &AClansCharacter::ChangeShoulder);
    Combat->Setup(Enhanced, Mapping);
    Bind(EKeys::L, &AClansCharacter::StartPlate);
    Bind(EKeys::BackSpace, &AClansCharacter::StopPlate);
#if !UE_BUILD_SHIPPING
    Bind(EKeys::N, &AClansCharacter::UseBench);
#endif
    if (IsSlice())
    {
        auto* ToggleAction = NewObject<UInputAction>(Mapping);
        Mapping->MapKey(ToggleAction,Inventory->ToggleKey);
        Enhanced->BindAction(ToggleAction,ETriggerEvent::Started,Inventory.Get(),&UClansInventoryComponent::Toggle);
    }
    else Bind(Inventory->ToggleKey, &AClansCharacter::OpenInventory);
    Bind(Inventory->CloseKey, &AClansCharacter::ToggleMenu);
    Bind(EKeys::F10, &AClansCharacter::ToggleMenu); // PIE intercepts Escape.
    Bind(EKeys::Up, &AClansCharacter::IncreaseFov);
    Bind(EKeys::Down, &AClansCharacter::DecreaseFov);
    Bind(EKeys::Right, &AClansCharacter::IncreaseSensitivity);
    Bind(EKeys::Left, &AClansCharacter::DecreaseSensitivity);
    if (GetWorld()->GetMapName().EndsWith(TEXT("L_Miami500_Review")))
    {
        Bind(EKeys::O,&AClansCharacter::ReviewPlan);
        Bind(EKeys::I,&AClansCharacter::ReviewGallery);
        Bind(EKeys::Y,&AClansCharacter::ReviewNext);
        Bind(EKeys::P,&AClansCharacter::ReviewReset);
    }
    Bind(EKeys::U, &AClansCharacter::DepositLoot);
    Bind(EKeys::Enter, &AClansCharacter::NextRaid);
    if (IsSlice())
    {
        Bind(EKeys::E,&AClansCharacter::SliceUse,&AClansCharacter::EndAssist);
        Bind(EKeys::Y,&AClansCharacter::SliceAlt,&AClansCharacter::EndAssist);
    }
    else Bind(EKeys::E, &AClansCharacter::BeginAssist, &AClansCharacter::EndAssist);
#if !UE_BUILD_SHIPPING
    const FKey TestKeys[] = {EKeys::Five,EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::X,EKeys::H,EKeys::J};
    for (uint8 Index = 0; Index < UE_ARRAY_COUNT(TestKeys); ++Index)
    {
        auto* Action = NewObject<UInputAction>(Mapping);
        Mapping->MapKey(Action, TestKeys[Index]);
        Enhanced->BindAction(Action, ETriggerEvent::Started, this, &AClansCharacter::TestAction, Index);
    }
#endif
}

void AClansCharacter::Move(const FInputActionValue& Value)
{
    if (bDriving || IsMenuOpen() || !Controller) return;
    const FVector2D Axis = Value.Get<FVector2D>().GetClampedToMaxSize(1.f);
    const FRotator Yaw(0, Controller->GetControlRotation().Yaw, 0);
    AddMovementInput(Yaw.RotateVector(FVector(Axis.Y, Axis.X, 0)));
}

void AClansCharacter::Look(const FInputActionValue& Value)
{
    if (IsMenuOpen()) return;
    const FVector2D Delta = Value.Get<FVector2D>() * Arm->Sensitivity;
    AddControllerYawInput(Delta.X);
    AddControllerPitchInput(bInvert ? -Delta.Y : Delta.Y);
}

void AClansCharacter::SetRunning(bool bEnabled)
{
    bRunning = bEnabled;
    ApplyMovementLimit();
}

void AClansCharacter::ServerSetRunning_Implementation(bool bEnabled)
{
    // Actor ownership gates the RPC. Only the server selects the speed limit.
    if (Controller && Controller->GetPawn() == this) SetRunning(bEnabled);
}

void AClansCharacter::StartRun()
{
    if (IsMenuOpen() || bRunning || !Health->IsAlive()) return;
    SetRunning(true);
    if (!HasAuthority()) ServerSetRunning(true);
}

void AClansCharacter::EndRun()
{
    if (!bRunning) return;
    SetRunning(false);
    if (!HasAuthority()) ServerSetRunning(false);
}

void AClansCharacter::StartJump() { if (!IsMenuOpen()) Jump(); }
void AClansCharacter::Duck() { if (!IsMenuOpen()) Crouch(); }
void AClansCharacter::Stand() { UnCrouch(); }
void AClansCharacter::ChangeShoulder()
{
    if (IsMenuOpen()) return;
    Arm->bLeft = !Arm->bLeft;
    Combat->InputAction(Arm->bLeft ? EClansAction::Left : EClansAction::Right);
}

void AClansCharacter::ToggleMenu()
{
    if (Inventory->bOpen) {Inventory->Close();return;}
    bMenu = !bMenu;
    if (bMenu) Armor->Cancel();
    if (bMenu) Combat->InputAction(EClansAction::Stop);
    if (bMenu)
    {
        EndRun();
        StopJumping();
        Stand();
    }
}

void AClansCharacter::IncreaseFov() { if (bMenu) Arm->FieldOfView = FMath::Min(120.f, Arm->FieldOfView + 5.f); }
void AClansCharacter::DecreaseFov() { if (bMenu) Arm->FieldOfView = FMath::Max(55.f, Arm->FieldOfView - 5.f); }
void AClansCharacter::IncreaseSensitivity() { if (bMenu) Arm->Sensitivity = FMath::Min(5.f, Arm->Sensitivity + 0.02f); }
void AClansCharacter::DecreaseSensitivity() { if (bMenu) Arm->Sensitivity = FMath::Max(0.01f, Arm->Sensitivity - 0.02f); }

void AClansCharacter::ReviewAction(int Action)
{
    if (auto* Site=AMiamiReview::Find(GetWorld())) Site->Select(Action);
}

void AClansHUD::DrawHUD()
{
    Super::DrawHUD();
    const auto* Player = Cast<AClansCharacter>(GetOwningPawn());
    if (!Canvas || !Player) return;
    if (Player->Inventory->bOpen) {Player->Inventory->Draw(this,Canvas);return;}
    if (auto* Site=AMiamiReview::Find(GetWorld());Site && Site->Draw(this,Canvas)) return;
    DrawVitals(*Player);
    if (Player->IsSlice()) Player->SliceHUD(this,Canvas);
    if (!Player->IsMenuOpen())
    {
        DrawCombat(*Player);
        Player->Inventory->DrawRaid(this,Canvas);
        if (Player->Health->IsAlive() && !Player->Inventory->Outcome.Id.IsValid())
            if (auto* Site=AClansLoot::Nearby(Player))
            {
                const bool Full=Player->Inventory->Vacant()<0;
                const TCHAR* Label=Full ? TEXT("Сумка заполнена") :
                    Player->bAlternate ? TEXT("[Y] Забрать предмет") :
                    Site->Kind==TEXT("Key") ? TEXT("[E] Ящик / Ключ 04") : TEXT("[E] Поднять плату");
                DrawRect(FLinearColor(0,0,0,.8f),Canvas->SizeX*.5f-112,Canvas->SizeY*.62f,224,34);
                DrawText(Label,FLinearColor::White,Canvas->SizeX*.5f-100,Canvas->SizeY*.62f+7,nullptr,1.2f);
            }
    }
    if (!Player->IsMenuOpen()) return;
    const float X = Canvas->SizeX * 0.5f - 180.f;
    const float Y = Canvas->SizeY * 0.5f - 90.f;
    DrawRect(FLinearColor(0.015f,0.02f,0.03f,0.93f), X,Y,360,180);
    DrawText(TEXT("CLANS     /     CAMERA"), FLinearColor::White, X+24,Y+18,nullptr,1.4f);
    DrawText(FString::Printf(TEXT("Up / Down     FOV   %.0f"),Player->Arm->FieldOfView), FLinearColor::White,X+24,Y+62);
    DrawText(FString::Printf(TEXT("Left / Right    Sensitivity   %.2f"),Player->Arm->Sensitivity), FLinearColor::White,X+24,Y+91);
    DrawText(TEXT("Esc     Return to game"), FLinearColor::White,X+24,Y+134);
}

AClansGameMode::AClansGameMode()
{
    DefaultPawnClass = AClansCharacter::StaticClass();
    HUDClass = AClansHUD::StaticClass();
#if !UE_BUILD_SHIPPING
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = FParse::Param(FCommandLine::Get(), TEXT("ClansServerQA"));
#endif
}

void AClansCharacter::PossessedBy(AController* NewController)
{
    Super::PossessedBy(NewController);
    Medicine->Reconnect();
}

void AClansCharacter::ApplyMovementLimit()
{
    auto* Movement = GetCharacterMovement();
    const bool bUsing = !Medicine->CurrentItem.IsNone() || IsAssisting();
    const float Speed = bRunning && !Stamina->bExhausted ? 560.f : 235.f;
    Movement->MaxWalkSpeed = Health->IsAlive() ? (bUsing ? 130.f : Speed) : 0.f;
    Movement->MaxWalkSpeedCrouched = FMath::Min(145.f, Movement->MaxWalkSpeed);
}

bool AClansCharacter::CanJumpInternal_Implementation() const
{
    return Health && Stamina && Health->IsAlive() && !Stamina->bExhausted
        && Stamina->Energy >= Stamina->JumpCost * Stamina->CostFactor()
        && Medicine->CurrentItem.IsNone() && !IsAssisting() && Super::CanJumpInternal_Implementation();
}

void AClansCharacter::OnJumped_Implementation()
{
    Super::OnJumped_Implementation();
    if (HasAuthority()) Stamina->Spend(Stamina->JumpCost);
}

bool AClansGameMode::AreAllies_Implementation(AClansCharacter* A, AClansCharacter* B) const
{
    return A != B; // Single team in L_Training.
}

bool AClansCharacter::IsAssisting() const
{
    return Assisted.IsValid() && Assisted->Life == EClansLife::Reviving;
}

void AClansCharacter::StopAssisting()
{
    if (Assisted.IsValid()) Assisted->CancelRevive(this);
    Assisted.Reset();
}

void AClansCharacter::BeginAssist()
{
    if (IsMenuOpen()) return;
    auto* Site=AClansLoot::Nearby(this);
    ServerAssist(true,Site ? Site->Available : FGuid());
}
void AClansCharacter::EndAssist() { ServerAssist(false,FGuid()); }

void AClansCharacter::ServerAssist_Implementation(bool bStart, FGuid Requested)
{
    if (!bStart) { StopAssisting(); return; }
    const double Now = GetWorld()->GetTimeSeconds();
    if (Armor->Finish || Now < NextAssist || IsAssisting() || !Health->IsAlive()) return;
    NextAssist = Now + 0.25;
    for (TActorIterator<AClansCharacter> It(GetWorld()); It; ++It)
    {
        if (It->Health->StartRevive(this))
        {
            Assisted = It->Health;
            return;
        }
    }
    Inventory->TryLoot(Requested);
}

void AClansCharacter::TestAction(uint8 Code)
{
#if !UE_BUILD_SHIPPING
    if (!IsMenuOpen()) ServerTestAction(Code);
#endif
}

void AClansCharacter::ServerTestAction_Implementation(uint8 Code)
{
#if !UE_BUILD_SHIPPING
    if (!Controller || Controller->GetPawn() != this || !Health->IsAlive()) return;
    static const FName ItemIds[] = {TEXT("SmallKit"),TEXT("LargeKit"),TEXT("Energy"),TEXT("Adrenaline")};
    if (Code < UE_ARRAY_COUNT(ItemIds)) Medicine->BeginUse(ItemIds[Code]);
    else if (Code == 4) Medicine->Interrupt();
    else if (Code == 5 || Code == 6)
    {
        const double Now = GetWorld()->GetTimeSeconds();
        if (Now < NextHit) return;
        NextHit = Now + 0.25;
        UGameplayStatics::ApplyDamage(this, Code == 5 ? 40.f : 150.f, Controller, this, UDamageType::StaticClass());
    }
    else if (Code == 7 && FParse::Param(FCommandLine::Get(), TEXT("ClansVitalsServer")))
    {
        for (TActorIterator<AClansCharacter> It(GetWorld()); It; ++It)
        {
            if (*It != this)
            {
                TeleportTo(It->GetActorLocation() + FVector(135,0,0), FRotator::ZeroRotator);
                break;
            }
        }
    }
    else UE_LOG(LogTemp, Display, TEXT("CLANS_REJECT unknown-action"));
#endif
}

