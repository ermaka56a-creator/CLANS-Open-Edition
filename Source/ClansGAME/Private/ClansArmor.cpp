#include "ClansArmor.h"
#include "ClansCharacter.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"

namespace
{
    float Absorb(float Input,float Fraction,float& Value)
    {
        if (!FMath::IsFinite(Value) || Value<=0 || !FMath::IsFinite(Fraction)) return Input;
        const float Used=FMath::Min(Value,Input*FMath::Clamp(Fraction,0.f,1.f));
        Value-=Used;
        return Input-Used;
    }
}

float FClansArmorItem::Resolve(float Amount)
{
    if (!FMath::IsFinite(Amount) || Amount<=0) return 0;
    if (!Spec || Value<=0 || Spec->Capacity<=0) return Amount;
    for (auto& Plate: Plates)
    {
        if (!Plate.Spec || Plate.Value<=0 || Plate.Spec->Family!=Spec->Family) continue;
        Amount=Absorb(Amount,Plate.Spec->Fraction,Plate.Value);
        break;
    }
    const float Efficiency=FMath::Lerp(FMath::Clamp(Spec->WornEfficiency,0.f,1.f),1.f,
        FMath::Clamp(Value/Spec->Capacity,0.f,1.f));
    return Absorb(Amount,Spec->Fraction*Efficiency,Value);
}

int32 FClansArmorItem::Available() const
{
    if (!Spec || Value<=0 || Plates.Num()!=Spec->Slots()) return INDEX_NONE;
    int32 Damaged=INDEX_NONE;
    for(int32 I=0;I<Plates.Num();++I)
    {
        const auto& P=Plates[I];
        if (!P.Spec || P.Value<=0) return I;
        if (P.Value<P.Spec->Capacity && (Damaged<0 || P.Value<Plates[Damaged].Value)) Damaged=I;
    }
    return Damaged;
}

UClansArmor::UClansArmor() { SetIsReplicatedByDefault(true); }

void UClansArmor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UClansArmor,Gear);
    DOREPLIFETIME(UClansArmor,Finish);
}

float UClansArmor::Resolve(float Amount)
{
    if (!GetOwner()->HasAuthority() || Gear.Transfer.IsValid()) return Amount;
    Interrupt();
    const float Left=(bUpper ? Gear.Helmet : Gear.Vest).Resolve(Amount);
    GetOwner()->ForceNetUpdate();
    return Left;
}

void UClansArmor::Release()
{
    if (!GetOwner()->HasAuthority() || Gear.Transfer.IsValid() ||
        CastChecked<AClansCharacter>(GetOwner())->Health->Life!=EClansLife::Dead) return;
    Interrupt();
    auto SnapshotBeforeLoss=Gear;
    CastChecked<AClansCharacter>(GetOwner())->Inventory->Lose();
    SnapshotBeforeLoss.Transfer=Gear.Transfer;
    OnTransfer.Broadcast(SnapshotBeforeLoss);
#if !UE_BUILD_SHIPPING
    ++Transfers;
#endif
    GetOwner()->ForceNetUpdate();
}

bool UClansArmor::Repair(EClansGearSlot Slot,float Amount)
{
    if (!GetOwner()->HasAuthority() || Gear.Transfer.IsValid() || !FMath::IsFinite(Amount) || Amount<=0 ||
        (Slot!=EClansGearSlot::Vest && Slot!=EClansGearSlot::Helmet)) return false;
    auto& Item=Slot==EClansGearSlot::Vest ? Gear.Vest : Gear.Helmet;
    if (!Item.Spec || Item.Value>=Item.Spec->Capacity) return false;
    Item.Value=FMath::Min(Item.Spec->Capacity,Item.Value+Amount);
    GetOwner()->ForceNetUpdate();
    return true;
}

bool UClansArmor::Eligible() const
{
    auto* P=CastChecked<AClansCharacter>(GetOwner());
    return P->HasAuthority() && P->GetController() && P->GetController()->GetPawn()==P &&
        P->Health->IsAlive() && !Gear.Transfer.IsValid() && P->Medicine->CurrentItem.IsNone()
        && !P->IsAssisting() && !P->Combat->IsBusy();
}

void UClansArmor::Install() { Request(EClansArmorOp::Install,++Sent); }
void UClansArmor::Cancel() { Request(EClansArmorOp::Cancel,++Sent); }
void UClansArmor::Use() { Request(EClansArmorOp::Use,++Sent); }

void UClansArmor::Request_Implementation(EClansArmorOp Op,uint32 Serial)
{
    if (Serial!=Accepted+1) return;
    Accepted=Serial;
    if (Op==EClansArmorOp::Cancel) { Interrupt(); return; }
    const double Now=GetWorld()->GetTimeSeconds();
    if (Finish || !Eligible() || Now<NextUse) return;
    NextUse=Now+.25;
    if (Op==EClansArmorOp::Install) Start();
    else if (Op==EClansArmorOp::Use) Station(Nearest());
}

void UClansArmor::Start()
{
    const int32 Slot=Gear.Vest.Available();
    auto* Pawn=CastChecked<AClansCharacter>(GetOwner());
    const auto* Spec=Pawn->TrainingPlate.Get();
    if (Finish || Slot<0 || !Eligible() || !Spec || Spec->Capacity<=0 || Spec->Family!=Gear.Vest.Spec->Family ||
        !Pawn->Inventory->Reserve(TEXT("Plate"))) return;
    Reserved=Pawn->Inventory->Reservation;
    Carrier=Gear.Vest.Guid;
    Pending=Slot;
    Finish=GetWorld()->GetTimeSeconds()+FMath::Max(.1f,Spec->Seconds);
    CastChecked<AClansCharacter>(GetOwner())->Combat->Stop();
    GetOwner()->ForceNetUpdate();
}

void UClansArmor::Interrupt()
{
    if (!GetOwner()->HasAuthority() || !Finish) return;
    Finish=0;
    auto* Inv=CastChecked<AClansCharacter>(GetOwner())->Inventory.Get();
    if (Reserved==Inv->Reservation) Inv->Unlock();
    Reserved.Invalidate();
    Carrier.Invalidate();
    Pending=INDEX_NONE;
    GetOwner()->ForceNetUpdate();
}

void UClansArmor::Complete()
{
    if (!Finish || GetWorld()->GetTimeSeconds()<Finish) return;
    auto* Pawn=CastChecked<AClansCharacter>(GetOwner());
    if (Eligible() && Pawn->Inventory->Reservation==Reserved && Gear.Vest.Guid==Carrier &&
        Gear.Vest.Plates.IsValidIndex(Pending) && Gear.Vest.Available()==Pending &&
        Pawn->TrainingPlate && Gear.Vest.Spec->Family==Pawn->TrainingPlate->Family)
        Pawn->Inventory->ConsumePlate(Gear.Vest.Plates[Pending]);
    Interrupt();
}

void UClansArmor::Step(float Delta)
{
    if (GetOwner()->HasAuthority() && Finish)
    {
        if (!Eligible()) Interrupt();
        else Complete();
    }
    if (GetNetMode()!=NM_DedicatedServer) Display();
#if !UE_BUILD_SHIPPING
    Test(Delta);
#endif
}

AClansArmorBench* UClansArmor::Nearest() const
{
    AClansArmorBench* Found=nullptr;
#if !UE_BUILD_SHIPPING
    float Best=Radius;
    for (TActorIterator<AClansArmorBench> It(GetWorld());It;++It)
    {
        const float Distance=GetOwner()->GetDistanceTo(*It);
        if (Distance>=Best) continue;
        FHitResult Hit;
        if (GetWorld()->LineTraceSingleByChannel(Hit,GetOwner()->GetActorLocation(),It->GetActorLocation(),
            ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(ClansBench),false,GetOwner())) && Hit.GetActor()!=*It) continue;
        Best=Distance;
        Found=*It;
    }
#endif
    return Found;
}

void UClansArmor::Station(AClansArmorBench* Bench)
{
#if !UE_BUILD_SHIPPING
    if (!Bench || Finish || !Eligible()) return;
    auto* P=CastChecked<AClansCharacter>(GetOwner());
    if (Bench->Task==EClansBench::Wear && Bench->Offer)
    {
        P->Inventory->Offer(Bench->Offer);
    }
    else if (Bench->Task==EClansBench::Supply && P->TrainingPlate)
    {
        P->Inventory->Supply(TEXT("Plate"),Limit);
    }
    else if (Bench->Task==EClansBench::Repair)
    {
        Repair(EClansGearSlot::Vest,MAX_flt);
        Repair(EClansGearSlot::Helmet,MAX_flt);
    }
    else if (Bench->Task==EClansBench::Head || Bench->Task==EClansBench::Body)
    {
        TGuardValue<bool> Zone(bUpper,Bench->Task==EClansBench::Head);
        UGameplayStatics::ApplyDamage(P,Bench->TestAmount,nullptr,Bench,UDamageType::StaticClass());
    }
    P->ForceNetUpdate();
#endif
}
