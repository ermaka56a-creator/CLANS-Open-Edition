#include "ClansCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"

void UClansCombatComponent::Feedback(EClansCue Event)
{
    const auto* Item = User->Equipment->Current();
    if (!Item || Event != EClansCue::Shot) return;
    Kick = FMath::Min(6.f,Kick + Item->Definition->Recoil * Item->Stats(User->TestMods).RecoilFactor);
}

void UClansCombatComponent::Cue_Implementation(EClansCue Event, FVector_NetQuantize Point, int32 ItemIndex)
{
    if (!User || GetNetMode() == NM_DedicatedServer || !User->Equipment->Items.IsValidIndex(ItemIndex)) return;
    const auto* Def = User->Equipment->Items[ItemIndex].Definition.Get();
    if (!Def) return;
    if (View) View->OnPresentation(Event);
    if (USoundBase* Sound = Def->Sounds.FindRef(Event))
    {
        auto* Settings = NewObject<USoundAttenuation>(this);
        Settings->Attenuation.bSpatialize = true;
        Settings->Attenuation.bAttenuate = true;
        Settings->Attenuation.AttenuationShapeExtents.X = 250;
        Settings->Attenuation.FalloffDistance = 2800;
        UGameplayStatics::PlaySoundAtLocation(this, Sound,Point,FRotator::ZeroRotator,0.6f,1.f,0.f,Settings);
    }
    if (UAnimSequence* Anim = Def->Animations.FindRef(Event))
    {
        if (auto* Instance = User->GetMesh()->GetAnimInstance())
        {
            const float Rate = Event == EClansCue::Reload ? Anim->GetPlayLength()/Def->ReloadTime : 1.f;
            Instance->PlaySlotAnimationAsDynamicMontage(Anim,TEXT("DefaultSlot"),0.08f,0.12f,Rate);
            NextPose = GetWorld()->TimeSeconds + Anim->GetPlayLength()/Rate - 0.1;
            Pose = nullptr;
        }
    }
    if (Event == EClansCue::Shot)
    {
        if (!User->IsLocallyControlled() || GetWorld()->TimeSeconds >= NextLocal) Feedback(Event);
    }
    if (Event != EClansCue::Impact && Event != EClansCue::Shot) return;
    const bool bImpact = Event == EClansCue::Impact;
    if (auto* FX = (bImpact ? Def->Impact : Def->Flash).Get())
    {
        UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(),FX,Point);
        return;
    }
    auto* Pulse = GetWorld()->SpawnActor<AActor>();
    auto* Sphere = NewObject<UStaticMeshComponent>(Pulse);
    Pulse->SetRootComponent(Sphere);
    Sphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Sphere->SetCastShadow(false);
    Sphere->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
    Sphere->RegisterComponent();
    Pulse->SetActorLocation(Point);
    Pulse->SetActorScale3D(FVector(bImpact ? 0.12 : 0.07));
    if (auto* Mat = Sphere->CreateDynamicMaterialInstance(0))
        Mat->SetVectorParameterValue(TEXT("Color"),bImpact ? FLinearColor(1,0.4f,0.04f) : FLinearColor(4,2,0.4f));
    Pulse->SetLifeSpan(bImpact ? 0.23f : 0.055f);
}

void UClansCombatComponent::Animate(float Delta)
{
    const auto* Item = User->Equipment->Current();
    const int32 Index = Item && User->Health->IsAlive() ? User->Equipment->Active : INDEX_NONE;
    // Replacing an equipped instance can keep its slot index.
    const bool bChange = Shown != Index || (View && Item && !View->ActorHasTag(Item->Definition->Id));
    const bool bLower = bChange || !CanUse();
    DrawAlpha = FMath::FInterpConstantTo(DrawAlpha,bLower ? 0.f : 1.f,Delta,
        Item ? 2.f / FMath::Max(0.1f,Item->Definition->EquipTime) : 6.f);
    Kick = FMath::FInterpTo(Kick,0.f,Delta,9.f);
    if (User->IsLocallyControlled()) User->Camera->SetRelativeRotation(FRotator(Kick,0,0));
    if (bChange && DrawAlpha <= 0.f)
    {
        if (View) View->Destroy();
        View = nullptr;
        Shown = Index;
        if (Index != INDEX_NONE)
        {
            auto* Class = Item->Definition->Presentation.Get();
            View = GetWorld()->SpawnActor<AClansWeaponBase>(Class ? Class : AClansWeaponBase::StaticClass());
            if (View)
            {
                View->Tags.AddUnique(Item->Definition->Id);
                View->Configure(Item->Definition);
            }
        }
    }
    auto* Instance = User->GetMesh()->GetAnimInstance();
    if (!View || !Item || !CanUse())
    {
        if (View && !Item) View->SetActorScale3D(FVector(DrawAlpha));
        if (Instance && Pose) Instance->StopSlotAnimation(0.14f,TEXT("DefaultSlot"));
        Pose = nullptr;
        if (!Item) return;
    }
    if (!View || !Item) return;
    const auto* Def = Item->Definition.Get();
    const FRotator Rotation = User->Inventory->bOpen ? User->GetControlRotation() : User->GetBaseAimRotation();
    const bool bLeftSide = User->IsLocallyControlled() ? User->Arm->bLeft : bLeft;
    const float Height = User->bIsCrouched ? User->Arm->CrouchedPivotHeight : User->Arm->PivotHeight;
    const FVector Origin = User->GetActorLocation() + FVector(0,0,Height);
    const FVector Offset(24, bLeftSide ? -18.f : 18.f,-16.f - 18*(1-DrawAlpha) - (1-AimAlpha)*6);
    FRotator Tilt = Rotation;
    Tilt.Pitch += Kick * 3 - (1-DrawAlpha)*50;
    Tilt.Roll += ReloadEnd > 0 ? 32.f : 0.f;
    View->SetActorLocationAndRotation(Origin + Rotation.RotateVector(Offset),Tilt);
    View->SetActorScale3D(FVector(DrawAlpha));
    if (!Instance || GetWorld()->TimeSeconds < NextPose || !CanUse()) return;
    const double Speed = User->GetVelocity().Size2D();
    UAnimSequence* Wanted = Speed > 320 ? Def->Run.Get() : Speed > 8 ? Def->Walk.Get() : Def->Hold.Get();
    if (User->GetCharacterMovement()->IsFalling()) Wanted = nullptr;
    if (Wanted != Pose)
    {
        if (Wanted) Instance->PlaySlotAnimationAsDynamicMontage(Wanted,TEXT("DefaultSlot"),0.17f,0.15f,1,10000);
        else Instance->StopSlotAnimation(0.15f,TEXT("DefaultSlot"));
        Pose = Wanted;
    }
}

void AClansHUD::DrawCombat(const AClansCharacter& Player)
{
    auto* Item = Player.Equipment->Current();
    if (!Item || !Player.Health->IsAlive()) return;
    const auto* Combat = Player.Combat.Get();
    const auto* Def = Item->Definition.Get();
    const float Scale = FMath::Clamp(Canvas->SizeY / 850.f,0.95f,1.8f);
    const float X = Canvas->SizeX - 256*Scale;
    const float Y = Canvas->SizeY - 103*Scale;
    const FLinearColor White(0.94f,0.97f,1);
    const FLinearColor Warn(1,0.55f,0.1f);
    const FLinearColor Tiers[] = {FLinearColor(0.64f,0.68f,0.72f),FLinearColor(0.25f,0.9f,0.4f),
        FLinearColor(0.2f,0.55f,1),FLinearColor(0.73f,0.34f,1),FLinearColor(1,0.72f,0.17f)};
    const float Ratio = Item->Durability/FMath::Max(1.f,Def->MaxDurability);
    const bool bCritical = Ratio <= Def->CriticalFraction;
    DrawRect(FLinearColor(0.005f,0.012f,0.02f,0.7f),X,Y,232*Scale,77*Scale);
    DrawRect(Tiers[uint8(Def->Tier)],X,Y,3*Scale,77*Scale);
    auto Text = [&](const FString& Value,float Left,float Top,float Size,FLinearColor Color)
    {
        DrawText(Value,Color,X+Left*Scale,Y+Top*Scale,GEngine->GetMediumFont(),Scale*Size);
    };
    Text(Def->Title.ToString(),13,6,1,White);
    Text(Item->Mode == EClansFireMode::Auto ? TEXT("AUTO") : TEXT("1×"),179,6,1,White);
    Text(FString::Printf(TEXT("%02d / %d"),Item->Loaded,Item->Reserve),13,28,1.45f,Item->Loaded ? White : Warn);
    Text(FString::Printf(TEXT("%.0f%%"),100*Ratio),178,33,1,bCritical ? Warn : White);
    DrawRect(FLinearColor(1,1,1,0.18f),X+13*Scale,Y+64*Scale,205*Scale,3*Scale);
    DrawRect(bCritical ? Warn : White,X+13*Scale,Y+64*Scale,205*Scale*Ratio,3*Scale);
    if (Combat->ReloadEnd > 0 || bCritical)
    {
        DrawRect(FLinearColor(0,0,0,0.65f),X,Y-27*Scale,232*Scale,25*Scale);
        Text(Combat->ReloadEnd > 0 ? TEXT("Перезарядка") : Ratio <= 0 ? TEXT("Нужен ремонт") : TEXT("Износ"),12,-24,1,Warn);
    }
    if (!Combat->CanUse() || Combat->IsBusy()) return;
    const float Gap = Scale*(3 + Combat->SpreadDegrees()*4 + Combat->Kick*4);
    const FVector2D Center(Canvas->SizeX*0.5f,Canvas->SizeY*0.5f);
    for (const FVector2D& D : {FVector2D(1,0),FVector2D(-1,0),FVector2D(0,1),FVector2D(0,-1)})
    {
        const auto A = Center + D*Gap;
        const auto B = A + D*(6*Scale);
        DrawLine(A.X,A.Y,B.X,B.Y,FLinearColor::Black,3*Scale);
        DrawLine(A.X,A.Y,B.X,B.Y,White,1.5f*Scale);
    }
}
