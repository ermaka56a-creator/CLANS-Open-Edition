#include "ClansVitals.h"
#include "ClansCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"

namespace
{
    double Clock(const UWorld* World)
    {
        const auto* State = World->GetGameState();
        return State ? State->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
    }
}

UClansHealthComponent::UClansHealthComponent()
{
    SetIsReplicatedByDefault(true);
}

void UClansHealthComponent::BeginPlay()
{
    Super::BeginPlay();
    if (GetOwner()->HasAuthority())
        GetOwner()->OnTakeAnyDamage.AddDynamic(this, &UClansHealthComponent::Damaged);
}

void UClansHealthComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UClansHealthComponent, HP);
    DOREPLIFETIME(UClansHealthComponent, Life);
    DOREPLIFETIME(UClansHealthComponent, BleedEnd);
    DOREPLIFETIME(UClansHealthComponent, ReviveEnd);
}

void UClansHealthComponent::Notify()
{
    OnHealthChanged.Broadcast(HP, Life);
#if !UE_BUILD_SHIPPING
    if (const auto* Pawn = Cast<APawn>(GetOwner()))
    {
        if (const auto* PS = Pawn->GetPlayerState())
            UE_LOG(LogTemp, Display, TEXT("CLANS_HEALTH id=%d life=%d hp=%.1f"), PS->GetPlayerId(), int32(Life), HP);
    }
#endif
    if (GetOwner()->HasAuthority()) GetOwner()->ForceNetUpdate();
}

float UClansHealthComponent::AfterArmor_Implementation(float Damage, const UDamageType* Type) const
{
    return CastChecked<AClansCharacter>(GetOwner())->Armor->Resolve(Damage);
}

float UClansHealthComponent::DownTimeMultiplier_Implementation() const { return 1.f; }

void UClansHealthComponent::Damaged(AActor* Actor, float Amount, const UDamageType* Type,
                                    AController* Instigator, AActor* Source)
{
    if (!GetOwner()->HasAuthority() || !IsAlive() || !FMath::IsFinite(Amount) || Amount <= 0) return;
    auto* Character = CastChecked<AClansCharacter>(GetOwner());
    auto* Med = Character->Medicine.Get();
    float Damage = FMath::Clamp(AfterArmor(Amount, Type), 0.f, Amount);
    if (Med->Active()) Damage *= 1.f - FMath::Clamp(Med->Boost.DamageReduction, 0.f, 1.f);
    if (Damage <= 0 || !FMath::IsFinite(Damage)) return;
    HP = FMath::Max(0.f, HP - Damage);
    Med->Interrupt(HP == 0.f);
    Character->StopAssisting();
    if (HP == 0.f)
    {
        Life = EClansLife::Downed;
        BleedEnd = Clock(GetWorld()) + FMath::Max(1.f, DownSeconds * DownTimeMultiplier());
        Character->GetCharacterMovement()->DisableMovement();
    }
    Notify();
}

bool UClansHealthComponent::Heal(float Amount)
{
    if (!GetOwner()->HasAuthority() || !IsAlive() || !FMath::IsFinite(Amount) || Amount <= 0 || HP >= 100.f) return false;
    HP = FMath::Min(100.f, HP + Amount);
    Notify();
    return true;
}

bool UClansHealthComponent::CanAssist(AClansCharacter* Helper) const
{
    // Training is a single cooperative team. The GameMode supplies the future team rule.
    auto* Mode = GetWorld()->GetAuthGameMode<AClansGameMode>();
    return IsValid(Helper) && Helper != GetOwner() && Helper->GetController()
        && Helper->Health->IsAlive() && Helper->Medicine->CurrentItem.IsNone()
        && Mode && Mode->AreAllies(Helper, CastChecked<AClansCharacter>(GetOwner()))
        && Helper->GetDistanceTo(GetOwner()) <= 220.f
        && Helper->GetController()->LineOfSightTo(GetOwner());
}

bool UClansHealthComponent::StartRevive(AClansCharacter* Helper)
{
    if (!GetOwner()->HasAuthority() || Life != EClansLife::Downed || !CanAssist(Helper)) return false;
    Life = EClansLife::Reviving;
    Rescuer = Helper;
    ReviveEnd = Clock(GetWorld()) + FMath::Max(0.1f, ReviveSeconds);
    Notify();
    return true;
}

void UClansHealthComponent::CancelRevive(AClansCharacter* Helper)
{
    if (!GetOwner()->HasAuthority() || Life != EClansLife::Reviving || Helper != Rescuer.Get()) return;
    Life = EClansLife::Downed;
    ReviveEnd = 0;
    Rescuer.Reset();
    Notify();
}

void UClansHealthComponent::UpdateLife(double Now)
{
    if (!GetOwner()->HasAuthority() || IsAlive() || Life == EClansLife::Dead) return;
    if (Now >= BleedEnd)
    {
        Life = EClansLife::Dead;
        CastChecked<AClansCharacter>(GetOwner())->Armor->Release();
    }
    else if (Life == EClansLife::Reviving)
    {
        if (!CanAssist(Rescuer.Get()))
        {
            CancelRevive(Rescuer.Get());
            return;
        }
        if (Now < ReviveEnd) return;
        HP = FMath::Clamp(ReviveHP, 1.f, 100.f);
        Life = EClansLife::Alive;
        CastChecked<ACharacter>(GetOwner())->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    }
    else return;
    Rescuer.Reset();
    BleedEnd = ReviveEnd = 0;
    Notify();
}

UClansStaminaComponent::UClansStaminaComponent() { SetIsReplicatedByDefault(true); }

void UClansStaminaComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UClansStaminaComponent, Energy);
    DOREPLIFETIME(UClansStaminaComponent, Capacity);
    DOREPLIFETIME(UClansStaminaComponent, bExhausted);
}

float UClansStaminaComponent::CostFactor() const
{
    const auto* Med = GetOwner()->FindComponentByClass<UClansMedicine>();
    return Med && Med->Active() ? 1.f - FMath::Clamp(Med->Boost.CostReduction, 0.f, 1.f) : 1.f;
}

bool UClansStaminaComponent::MiamiInspection() const
{
#if UE_BUILD_DEVELOPMENT
    static const bool Requested=FParse::Param(FCommandLine::Get(),TEXT("ClansMiamiInspect"));
    const APawn* Pawn=Cast<APawn>(GetOwner());
    return Requested && Pawn && Pawn->HasAuthority() && Pawn->GetNetMode()==NM_Standalone
        && Pawn->IsLocallyControlled() && Pawn->IsPlayerControlled() && GetWorld()->WorldType==EWorldType::Game
        && GetWorld()->GetMapName()==TEXT("L_Miami500_Coast");
#else
    return false;
#endif
}

void UClansStaminaComponent::Spend(float Amount)
{
    if (MiamiInspection()) return;
    if (!GetOwner()->HasAuthority() || Amount <= 0 || !FMath::IsFinite(Amount)) return;
    Energy = FMath::Max(0.f, Energy - Amount * CostFactor());
    ResumeAt = Clock(GetWorld()) + Delay;
    if (Energy <= 0) bExhausted = true;
}

bool UClansStaminaComponent::Restore(float Amount)
{
    if (!GetOwner()->HasAuthority() || Amount <= 0 || !FMath::IsFinite(Amount) || Energy >= Capacity) return false;
    Energy = FMath::Min(Capacity, Energy + Amount);
    if (Energy >= FMath::Min(RecoveryThreshold, Capacity)) bExhausted = false;
    return true;
}

void UClansStaminaComponent::Advance(float Delta, bool bSprinting, bool bAlive)
{
    if (!GetOwner()->HasAuthority()) return;
    const auto* Med = GetOwner()->FindComponentByClass<UClansMedicine>();
    const bool bBoost = Med && Med->Active();
    Capacity = BaseCapacity * (bBoost ? 1.f + Med->Boost.ExtraCapacity : 1.f);
    if (MiamiInspection())
    {
        Energy=Capacity;
        bExhausted=false;
        ResumeAt=0;
        return;
    }
    Energy = FMath::Min(Energy, Capacity);
    if (!bAlive) return;
    if (bSprinting && !bExhausted) Spend(Drain * Delta);
    else if (Clock(GetWorld()) >= ResumeAt) Restore(Regen * Delta * (bBoost ? 1.f + Med->Boost.ExtraRegen : 1.f));
}

FClansUseHistory& UClansUsageLedger::History(APlayerController* Player)
{
    const auto* State = Player->GetPlayerState<APlayerState>();
    if (State && State->GetUniqueId().IsValid() && State->GetUniqueId().GetType() != FName("NULL"))
        return Records.FindOrAdd(State->GetUniqueId().ToString());

    // Anonymous LAN players have no account. Reuse a disconnected slot at the same address.
    FString Address = Player->GetPlayerNetworkAddress();
    int32 Port;
    if (Address.FindLastChar(':', Port)) Address.LeftInline(Port);
    auto& Slots = Guests.FindOrAdd(Address);
    for (auto& Slot : Slots)
        if (Slot.Guest.Get() == Player) return Slot;
    for (auto& Slot : Slots)
    {
        if (!Slot.Guest.IsValid())
        {
            Slot.Guest = Player;
            return Slot;
        }
    }
    auto& Slot = Slots.AddDefaulted_GetRef();
    Slot.Guest = Player;
    return Slot;
}

UClansMedicine::UClansMedicine()
{
    SetIsReplicatedByDefault(true);
    auto Add = [this](FName Id, const TCHAR* Label, EClansItemIcon Icon, EClansEffect Effect, float Time, float Amount, float Duration)
    {
        auto& Item = Items.AddDefaulted_GetRef();
        Item.Id = Item.InventoryId = Id;
        Item.Label = FText::FromString(Label);
        Item.Effect = Effect;
        Item.UseSeconds = Time;
        Item.Amount = Amount;
        Item.Duration = Duration;
        Item.Icon = Icon;
    };
    Add(TEXT("SmallKit"), TEXT("Малая аптечка"), EClansItemIcon::Cross, EClansEffect::Heal, 1.5f, 30, 0);
    Add(TEXT("LargeKit"), TEXT("Большая аптечка"), EClansItemIcon::DoubleCross, EClansEffect::Heal, 3.f, 70, 0);
    Add(TEXT("Energy"), TEXT("Восстановление выносливости"), EClansItemIcon::Bolt, EClansEffect::RestoreStamina, 1.f, 40, 0);
    Add(TEXT("Adrenaline"), TEXT("Адреналин"), EClansItemIcon::Pulse, EClansEffect::Adrenaline, 2.f, 0, 60.f);
}

void UClansMedicine::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UClansMedicine, BoostEnd);
    DOREPLIFETIME(UClansMedicine, UseEnd);
    DOREPLIFETIME(UClansMedicine, CurrentItem);
}

bool UClansMedicine::Active() const { return BoostEnd > Clock(GetWorld()); }

FClansUseHistory* UClansMedicine::Ledger() const
{
    if (!GetOwner()->HasAuthority()) return nullptr;
    auto* PC = Cast<APlayerController>(CastChecked<APawn>(GetOwner())->GetController());
    return PC ? &GetWorld()->GetSubsystem<UClansUsageLedger>()->History(PC) : nullptr;
}

void UClansMedicine::Reconnect()
{
    if (const auto* Record = Ledger()) BoostEnd = Record->Expires;
}

const FClansItem* UClansMedicine::Find(FName Id) const
{
    return Items.FindByPredicate([Id](const FClansItem& Item) { return Item.Id == Id; });
}

bool UClansMedicine::Eligible(const FClansItem& Item) const
{
    const auto* User = CastChecked<AClansCharacter>(GetOwner());
    if (User->Armor->Finish || !User->Health->IsAlive() || User->IsAssisting()) return false;
    if (Item.Effect == EClansEffect::Heal) return User->Health->HP < 100;
    if (Item.Effect == EClansEffect::RestoreStamina) return User->Stamina->Energy < User->Stamina->Capacity;
    auto* Record = Ledger();
    if (!Record) return false;
    const double Now = Clock(GetWorld());
    Record->Successes.RemoveAll([this,Now](double T) { return Now - T >= Boost.WindowSeconds; });
    return Record->Successes.Num() < Boost.Uses;
}

void UClansMedicine::BeginUse(FName Id)
{
    if (!GetOwner()->HasAuthority() || !CurrentItem.IsNone()) return;
    const double Now = Clock(GetWorld());
    if (Now < NextRequest) return;
    NextRequest = Now + 0.15;
    const FClansItem* Item = Find(Id);
    if (!Item || !Eligible(*Item)) return;
    auto* Inventory=CastChecked<AClansCharacter>(GetOwner())->Inventory.Get();
    const auto* Rule=Inventory->Def(Item->InventoryId);
    if (!Rule || !Inventory->Reserve(Item->InventoryId)) return;
    CurrentItem = Id;
    UseEnd = Now + FMath::Max(0.1f, Rule->Seconds);
    GetOwner()->ForceNetUpdate();
}

void UClansMedicine::Interrupt(bool bForce)
{
    if (!GetOwner()->HasAuthority() || CurrentItem.IsNone()) return;
    const auto* Item = Find(CurrentItem);
    if (!bForce && Item && !Item->bInterruptible) return;
    CastChecked<AClansCharacter>(GetOwner())->Inventory->Unlock();
    CurrentItem = NAME_None;
    UseEnd = 0;
    GetOwner()->ForceNetUpdate();
}

void UClansMedicine::Advance(double Now)
{
    if (!GetOwner()->HasAuthority()) return;
    if (BoostEnd && BoostEnd <= Now) BoostEnd = 0;
    if (CurrentItem.IsNone() || Now < UseEnd) return;
    const auto* Item = Find(CurrentItem);
    auto* User = CastChecked<AClansCharacter>(GetOwner());
    // Validate every effect prerequisite on the game thread before committing the reserved stack.
    if (!Item || !Eligible(*Item) ||
        (Item->Effect!=EClansEffect::Adrenaline && (!FMath::IsFinite(Item->Amount) || Item->Amount<=0)) ||
        (Item->Effect==EClansEffect::Adrenaline && (!FMath::IsFinite(Item->Duration) || Item->Duration<=0 || !Ledger())) ||
        !User->Inventory->Consume(Item->InventoryId,Item->Units))
    { Interrupt(true); return; }
    CurrentItem=NAME_None;
    UseEnd=0;
    switch (Item->Effect)
    {
    case EClansEffect::Heal:
        if (!User->Health->Heal(Item->Amount)) return;
        break;
    case EClansEffect::RestoreStamina:
        if (!User->Stamina->Restore(Item->Amount)) return;
        break;
    case EClansEffect::Adrenaline:
        if (auto* Record = Ledger())
        {
            Record->Successes.Add(Now);
            BoostEnd = Record->Expires = Now + Item->Duration;
        }
        else return;
        break;
    }
#if !UE_BUILD_SHIPPING
    UE_LOG(LogTemp, Display, TEXT("CLANS_USED %s t=%.3f ends=%.3f"), *Item->Id.ToString(), Now, BoostEnd);
#endif
    OnConsumed.Broadcast(Item->InventoryId, Item->Units);
}
