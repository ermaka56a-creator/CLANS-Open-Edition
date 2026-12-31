#include "ClansCombat.h"
#include "ClansCharacter.h"
#include "EnhancedInputComponent.h"
#include "InputMappingContext.h"
#include "InputAction.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

using Action = EClansAction;

UClansCombatComponent::UClansCombatComponent()
{
    SetIsReplicatedByDefault(true);
    ShoulderKey = EKeys::Q;
    Keys = {{Action::Press,EKeys::LeftMouseButton},{Action::Aim,EKeys::RightMouseButton},
            {Action::Reload,EKeys::R},{Action::Mode,EKeys::B},{Action::Primary,EKeys::One},
            {Action::Secondary,EKeys::Two},{Action::Holster,EKeys::V},{Action::Cancel,EKeys::C},
            {Action::Sight,EKeys::Z},{Action::Stabilizer,EKeys::K},{Action::Supply,EKeys::F},
            {Action::Swap,EKeys::G},{Action::Repair,EKeys::T}};
}

void UClansCombatComponent::BeginPlay()
{
    Super::BeginPlay();
    User = CastChecked<AClansCharacter>(GetOwner());
    NormalLength = User->Arm->TargetArmLength;
}

void UClansCombatComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (IsValid(View)) View->Destroy();
    Super::EndPlay(Reason);
}

void UClansCombatComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UClansCombatComponent,ReloadEnd);
    DOREPLIFETIME(UClansCombatComponent,ReadyAt);
    DOREPLIFETIME(UClansCombatComponent,bAiming);
    DOREPLIFETIME(UClansCombatComponent,bLeft);
    DOREPLIFETIME(UClansCombatComponent,LastHit);
}

void UClansCombatComponent::Setup(UEnhancedInputComponent* Input,UInputMappingContext* Mapping)
{
    for (const auto& Pair : Keys)
    {
        if (!Pair.Value.IsValid()) continue;
        auto* Event = NewObject<UInputAction>(Mapping);
        Mapping->MapKey(Event,Pair.Value);
        Input->BindAction(Event,ETriggerEvent::Started,this,&UClansCombatComponent::InputAction,Pair.Key);
        if (Pair.Key == Action::Press || Pair.Key == Action::Aim)
        {
            const Action Up = Pair.Key == Action::Press ? Action::Release : Action::Relax;
            Input->BindAction(Event,ETriggerEvent::Completed,this,&UClansCombatComponent::InputAction,Up);
            Input->BindAction(Event,ETriggerEvent::Canceled,this,&UClansCombatComponent::InputAction,Up);
        }
    }
}

bool UClansCombatComponent::CanUse() const
{
    return User && !User->Armor->Finish && User->Health->IsAlive() && User->Medicine->CurrentItem.IsNone() && !User->IsAssisting();
}

bool UClansCombatComponent::IsBusy() const
{
    const auto* State = GetWorld()->GetGameState();
    const double Now = State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    return ReloadEnd > 0 || ReadyAt > Now;
}

void UClansCombatComponent::InputAction(Action Command)
{
    if (!User || !User->IsLocallyControlled()) return;
    if (User->Inventory->bOpen && Command!=Action::Stop && Command!=Action::Release && Command!=Action::Relax) return;
    if (Command == Action::Stop || Command == Action::Relax) bHoldAim = false;
    if (User->IsMenuOpen() && Command != Action::Stop && Command != Action::Release && Command != Action::Relax) return;
    const auto* Item = User->Equipment->Current();
    if (Command == Action::Aim) bHoldAim = true;
    if (Command == Action::Press && Item && Item->Durability > 0 && Item->Loaded > 0 &&
        CanUse() && !IsBusy() && GetWorld()->TimeSeconds >= NextLocal)
    {
        // Predict presentation only. All inventory changes arrive through replication.
        Feedback(EClansCue::Shot);
        NextLocal = GetWorld()->TimeSeconds + Item->Definition->Interval;
    }
    ServerCommand(Command);
}

void UClansCombatComponent::CancelReload()
{
    ReloadEnd = 0;
    bPressed = false;
}

void UClansCombatComponent::Stop()
{
    bHoldAim = false;
    if (GetOwner()->HasAuthority())
    {
        CancelReload();
        bAiming = false;
    }
}

void UClansCombatComponent::Equip(int32 Index)
{
    auto* Equipment = User->Equipment.Get();
    if (Index != INDEX_NONE && (!Equipment->Items.IsValidIndex(Index) || !Equipment->Items[Index].Definition)) return;
    if (Equipment->Active == Index) return;
    const auto* Previous = Equipment->Current();
    Stop();
    const int32 Old = Equipment->Active;
    Equipment->Active = Index;
    const auto* Current = Equipment->Current();
    const auto* Chosen = Current ? Current : Previous;
    if (Chosen)
    {
        ReadyAt = GetWorld()->TimeSeconds + Chosen->Definition->EquipTime;
        Cue(EClansCue::Equip,User->GetActorLocation(),Current ? Index : Old);
    }
    User->ForceNetUpdate();
}

void UClansCombatComponent::Service(Action Command)
{
#if !UE_BUILD_SHIPPING
    const double Now = GetWorld()->TimeSeconds;
    if (Now < NextService || IsBusy() || bPressed) return;
    auto* Equipment = User->Equipment.Get();
    auto* Item = Equipment->Current();
    if (!Item) return;
    const EClansRangeKind Kind = Command == Action::Supply ? EClansRangeKind::Supply :
        Command == Action::Swap ? EClansRangeKind::Swap : EClansRangeKind::Repair;
    for (TActorIterator<AClansRangeObject> It(GetWorld()); It; ++It)
    {
        if (It->Kind != Kind || User->GetDistanceTo(*It) > ServiceRadius || !User->GetController()->LineOfSightTo(*It)) continue;
        NextService = Now + 0.5;
        if (Command == Action::Supply) User->Inventory->Supply(Item->Definition->AmmoType,Item->Definition->TestReserve);
        else if (Command == Action::Repair) Equipment->RepairCurrent(Item->Definition->MaxDurability);
        else User->Inventory->SwapTraining();
        User->ForceNetUpdate();
        return;
    }
#endif
}

void UClansCombatComponent::ServerCommand_Implementation(Action Command)
{
    if (!User || !User->GetController() || User->GetController()->GetPawn() != User) return;
    if (Command == Action::Release) { bPressed = false; return; }
    if (Command == Action::Relax) { bAiming = false; return; }
    if (Command == Action::Stop) { Stop(); return; }
    if (Command == Action::Cancel) { CancelReload(); return; }
    const double Now = GetWorld()->TimeSeconds;
    if (Now - BurstWindow >= 1) { Requests = 0; BurstWindow = Now; }
    if (++Requests > 40) return;
    if (Command == Action::Left || Command == Action::Right)
    {
        bLeft = Command == Action::Left;
        return;
    }
    if (!CanUse() || Now < ReadyAt) return;
    auto* Equipment = User->Equipment.Get();
    if (Command == Action::Primary) { Equip(Equipment->Primary); return; }
    if (Command == Action::Secondary) { Equip(1); return; }
    if (Command == Action::Holster) { Equip(Equipment->Current() ? INDEX_NONE : Equipment->Primary); return; }
    auto* Item = Equipment->Current();
    if (!Item || ReloadEnd > 0) return;
    const auto* Def = Item->Definition.Get();
    switch (Command)
    {
    case Action::Aim: bAiming = true; break;
    case Action::Press:
        if (!bPressed)
        {
            bPressed = true;
            Fire();
        }
        break;
    case Action::Mode:
        if (!bPressed && !Def->Modes.IsEmpty())
            Item->Mode = Def->Modes[(Def->Modes.IndexOfByKey(Item->Mode)+1)%Def->Modes.Num()];
        break;
    case Action::Reload:
        if (Item->Loaded < Def->MagazineSize && Item->Reserve > 0 && Item->Durability > 0)
        {
            Stop();
            ReloadEnd = Now + FMath::Max(0.1f,Def->ReloadTime);
            Cue(EClansCue::Reload,User->GetActorLocation(),Equipment->Active);
        }
        break;
    case Action::Sight:
    case Action::Stabilizer:
    {
        const int32 Index = Command == Action::Sight ? 0 : 1;
        if (!bPressed && User->TestMods.IsValidIndex(Index))
            User->Inventory->TogglePart(UClansInventoryComponent::Main+Equipment->Active,User->TestMods[Index].Id);
        break;
    }
    case Action::Supply:
    case Action::Swap:
    case Action::Repair: Service(Command); break;
    default: return;
    }
    User->ForceNetUpdate();
}

float UClansCombatComponent::SpreadDegrees() const
{
    const auto* Item = User->Equipment->Current();
    if (!Item) return 0;
    const auto* Def = Item->Definition.Get();
    const float Motion = User->GetVelocity().Size2D() > 5 ? Def->MoveSpread : 1.f;
    return Def->Spread * Motion * (bAiming ? Def->AimSpread : 1.f) * Item->Stats(User->TestMods).SpreadFactor;
}

void UClansCombatComponent::Fire()
{
    auto* Equipment = User->Equipment.Get();
    auto* Item = Equipment->Current();
    const double Now = GetWorld()->TimeSeconds;
    if (!User->HasAuthority() || !Item || !CanUse() || !bPressed || IsBusy() || Now < NextShot) return;
    const auto* Def = Item->Definition.Get();
    if (!Item->Consume())
    {
        bPressed = false;
        if (Now >= NextCue)
        {
            Cue(Item->Durability <= 0 ? EClansCue::Broken : EClansCue::Empty,User->GetActorLocation(),Equipment->Active);
            NextCue = Now + 0.3;
        }
        return;
    }
    NextShot = Now + FMath::Max(0.05f,Def->Interval);
    const FRotator Rotation = User->GetBaseAimRotation();
    const FVector Forward = Rotation.Vector();
    const auto* Arm = User->Arm.Get();
    const FVector Pivot = User->GetActorLocation() + FVector(0,0,User->bIsCrouched ? Arm->CrouchedPivotHeight : Arm->PivotHeight);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ClansTrace),true,User);
    if (View) Query.AddIgnoredActor(View);
    const FVector Wanted = Pivot + Rotation.RotateVector(FVector(-FMath::Lerp(NormalLength,AimArmLength,AimAlpha),
        bLeft ? -Arm->ShoulderDistance : Arm->ShoulderDistance,0));
    FHitResult Obstacle;
    const bool bBlocked = GetWorld()->SweepSingleByChannel(Obstacle,Pivot,Wanted,FQuat::Identity,ECC_Camera,
        FCollisionShape::MakeSphere(Arm->ProbeSize),Query);
    const FVector Eye = bBlocked ? Obstacle.Location : Wanted;
    FHitResult Focus;
    const FVector Center = Eye + Forward * Def->Range;
    const bool bFocus = GetWorld()->LineTraceSingleByChannel(Focus,Eye,Center,ECC_Visibility,Query);
    const FVector AimPoint = bFocus ? Focus.ImpactPoint : Center;
    const FVector Tip = Pivot + Rotation.RotateVector(FVector(Def->TipOffset, bLeft ? -18.f : 18.f,-16.f));
    // Both the character-to-tip segment and the tip-to-focus segment must be unobstructed.
    FHitResult Hit;
    bool bHit = GetWorld()->LineTraceSingleByChannel(Hit,Pivot,Tip,ECC_Visibility,Query);
    if (!bHit)
    {
        const FVector Desired = (AimPoint - Tip).GetSafeNormal();
        const FVector Direction = FMath::VRandCone((Desired | Forward) > 0 ? Desired : Forward,
            FMath::DegreesToRadians(FMath::Max(0.f,SpreadDegrees())));
        bHit = GetWorld()->LineTraceSingleByChannel(Hit,Tip,Tip + Direction*Def->Range,ECC_Visibility,Query);
    }
    Cue(EClansCue::Shot,Tip,Equipment->Active);
    if (bHit)
    {
        if (AActor* Victim = Hit.GetActor())
        {
            const float Applied = UGameplayStatics::ApplyPointDamage(Victim, Def->Damage, Forward, Hit,
                User->GetController(),User,UDamageType::StaticClass());
            if (Applied > 0) ++LastHit;
        }
        Cue(EClansCue::Impact,Hit.ImpactPoint,Equipment->Active);
    }
    User->ForceNetUpdate();
}

void UClansCombatComponent::Step(float Delta)
{
    if (!User) return;
    auto* Item = User->Equipment->Current();
    const bool bAllowed = Item && CanUse();
    if (User->HasAuthority())
    {
        if (!bAllowed || !User->GetController()) Stop();
        else if (ReloadEnd > 0 && GetWorld()->TimeSeconds >= ReloadEnd)
        {
            User->Inventory->Reload(*Item);
            ReloadEnd = 0;
            User->ForceNetUpdate();
        }
        else if (bPressed && Item->Mode == EClansFireMode::Auto) Fire();
    }
    const bool bLocal = User->IsLocallyControlled();
    const bool bZoom = bAllowed && !IsBusy() && (bLocal ? bHoldAim : bAiming);
    AimAlpha = FMath::FInterpTo(AimAlpha,bZoom ? 1.f : 0.f,Delta,Item ? Item->Definition->AimSpeed : 10.f);
    if (bLocal)
    {
        auto* Arm = User->Arm.Get();
        Arm->TargetArmLength = FMath::Lerp(NormalLength,AimArmLength,AimAlpha);
        float Target = Item ? Item->Definition->AimFOV * Item->Stats(User->TestMods).ZoomFactor : Arm->FieldOfView;
        User->Camera->SetFieldOfView(FMath::Lerp(Arm->FieldOfView,FMath::Clamp(Target,30.f,120.f),AimAlpha));
    }
    if (GetNetMode() != NM_DedicatedServer) Animate(Delta);
#if !UE_BUILD_SHIPPING
    TestStep(Delta);
#endif
}
