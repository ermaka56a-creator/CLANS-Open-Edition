#include "ClansCharacter.h"
#include "GameFramework/Controller.h"

using OpInv=EClansTxn;
using BinInv=EClansContainer;

void UClansInventoryComponent::Supply(FName Name,int32 Total)
{
#if !UE_BUILD_SHIPPING
    const auto* D=Def(Name);
    if (!D || !GetOwner()->HasAuthority() || Reservation.IsValid() || Loss.IsValid()) return;
    int Left=Total-Count(Name);
    for(auto& X:Bag.Cells)
    {
        if (Left<=0) break;
        if (X.Type!=Name || X.Qty>=D->Stack) continue;
        auto Extra=Make(Name,FMath::Min(Left,D->Stack-X.Qty));
        if (!X.Matches(Extra)) continue;
        X.Qty+=Extra.Qty; X.Units.Append(Extra.Units); Left-=Extra.Qty;
    }
    while (Left>0 && Vacant()>=0)
    {
        const int N=FMath::Min(Left,D->Stack);
        if (!Grant(Make(Name,N))) break;
        Left-=N;
    }
    Changed(TEXT("training"));
#endif
}

void UClansInventoryComponent::Offer(UClansArmorDefinition* Spec)
{
#if !UE_BUILD_SHIPPING
    if (!Spec || !GetOwner()->HasAuthority() || Reservation.IsValid() || Loss.IsValid()) return;
    Collect();
    const auto* D=Def(Spec->Id);
    if (!D || !At(D->Slot) || int(D->Grade)!=int(Spec->Tier)) return;
    if (At(D->Slot)->Type==Spec->Id) { Move(D->Slot,Vacant(),0); return; }
    for(int I=0;I<Bag.Cells.Num();++I)
        if (Bag.Cells[I].Type==Spec->Id) { Move(I,D->Slot,0); return; }
    if (!At(D->Slot)->Empty() && Vacant()<0) return;
    auto X=Make(Spec->Id);
    X.Armor.Guid=X.Id; X.Armor.Spec=Spec; X.Armor.Plates.SetNum(Spec->Slots());
    X.Maximum=X.Condition=X.Armor.Value=Spec->Capacity;
    auto& Current=Worn.Cells[D->Slot-Head];
    if (!Current.Empty()) Bag.Cells[Vacant()]=Current;
    Current=X; Sync(); Changed(TEXT("outfit"));
#endif
}

void UClansInventoryComponent::SwapTraining()
{
#if !UE_BUILD_SHIPPING
    Collect();
    for(int I=0;I<Bag.Cells.Num();++I)
    {
        auto* D=Def(Bag.Cells[I].Type);
        if (D && D->Slot==Main) { Move(I,Main,0);return; }
    }
#endif
}

void UClansInventoryComponent::Send(OpInv Action,int32 From,int32 To,int32 Number)
{
    if (!At(From) || At(From)->Empty() || !Epoch.IsValid()) return;
    const auto Id=At(From)->Id;
    Transact(Epoch,++Sent,Version,Id,Action,To,Number);
}

void UClansInventoryComponent::Transact_Implementation(FGuid Session,uint32 Sequence,int32 Expected,FGuid Item,
    OpInv Action,int32 To,int32 Number)
{
    auto* P=Player();
    if (bReady && Session==Epoch && Sequence && Sequence<=Accepted)
    {
        UE_LOG(LogTemp,Verbose,TEXT("CLANS_REPLAY %s/%u"),*Epoch.ToString(),Sequence);
        return;
    }
    if (!bReady || Session!=Epoch || !Sequence || Sequence!=Accepted+1 || bWriting ||
        !P->GetController() || P->GetController()->GetPawn()!=P) return;
    Accepted=Sequence;
    const double Now=GetWorld()->GetTimeSeconds();
    if (Now-Window>=1) {Window=Now; Requests=0;}
    if (++Requests>24) {Result(Sequence,false);return;}
    TGuardValue<bool> Guard(bWriting,true);
    Collect();
    const int From=Locate(Item);
    const bool Ok=Expected==Version && From>=0 && P->Health->IsAlive() && !Loss.IsValid() &&
        !P->IsAssisting() && !P->Combat->IsBusy() && !Reservation.IsValid() && !P->Armor->Finish &&
        P->Medicine->CurrentItem.IsNone() && Worn.Owner==Secure.Owner && Bag.Owner==Worn.Owner &&
        Execute(From,Action,To,Number);
    UE_LOG(LogTemp,Display,TEXT("CLANS_REQUEST %s/%u version=%d action=%d %s"),*Epoch.ToString(),
        Sequence,Expected,int(Action),Ok?TEXT("OK"):TEXT("REJECT"));
    Result(Sequence,Ok);
}

void UClansInventoryComponent::Result_Implementation(uint32 Sequence,bool Success)
{
    Message=Success ? TEXT("Готово") : TEXT("Действие недоступно");
    MessageUntil=GetWorld()->GetTimeSeconds()+1.8;
}

bool UClansInventoryComponent::Execute(int32 From,OpInv Action,int32 To,int32 Number)
{
    const auto* X=At(From);
    if (!X || X->Empty()) return false;
    const auto* D=Def(X->Type);
    if (!D) return false;
    switch(Action)
    {
    case OpInv::Wear:
        return D->bWear && Move(From,From>=Head ? Vacant() : D->Slot,0);
    case OpInv::Move: return Move(From,To,Number);
    case OpInv::Transfer: return Move(From,Vacant(From<Pocket),0);
    case OpInv::Split: return X->Qty>1 && Move(From,Vacant(From>=Pocket),X->Qty/2);
    case OpInv::Merge:
        for(int I=0;I<Head;++I)
            if (I!=From && At(I) && X->Matches(*At(I)) && At(I)->Qty<D->Stack) return Move(From,I,0);
        return false;
    case OpInv::Modify:
        if (!Player()->TestMods.IsValidIndex(Number)) return false;
        return TogglePart(From,Player()->TestMods[Number].Id);
    case OpInv::Use:
    {
        if (!D->bUse || From>=Head) return false;
        TGuardValue<FGuid> Preferred(PreferredId,X->Id);
        if (D->Kind==EClansKind::Plate) Player()->Armor->BeginInstall();
        else Player()->Medicine->BeginUse(X->Type);
        return Reservation.IsValid();
    }
    case OpInv::Drop:
    {
        if (X->Locked() || !D->bDrop || From>=Head) return false;
        FClansBox Box;
        Box.Id=FGuid::NewGuid(); Box.Kind=BinInv::Discard; Box.Owner=Worn.Owner;
        Box.Cells.Add(*X);
        Vault.Add(MoveTemp(Box));
        (From<Pocket ? Bag.Cells[From] : Secure.Cells[From-Pocket])=FClansCell();
        Collect(); Changed(TEXT("discard")); return true;
    }
    default:return false;
    }
}

bool UClansInventoryComponent::Impound()
{
    if (!bReady || !GetOwner()->HasAuthority() || Loss.IsValid() || Reservation.IsValid() ||
        Player()->Combat->IsBusy() || !At(Backpack) || At(Backpack)->Empty() ||
        Bag.Cells.ContainsByPredicate([](const auto& X){return X.Locked();}) || At(Backpack)->Locked()) return false;
    Collect();
    auto Held=Bag;
    Held.Kind=BinInv::Escrow; Held.Cells.Add(Worn.Cells[2]);
    Vault.Add(MoveTemp(Held));
    Worn.Cells[2]=FClansCell(); Bag.Id.Invalidate(); Bag.Cells.Reset();
    Sync(); Changed(TEXT("escrow")); return true;
}

bool UClansInventoryComponent::ReturnBag(bool ToPolice)
{
    if (!bReady || !GetOwner()->HasAuthority() || Loss.IsValid() || Reservation.IsValid() ||
        !Worn.Cells[2].Empty() || !Bag.Cells.IsEmpty()) return false;
    const int Index=Vault.IndexOfByPredicate([this](const auto& B){return B.Owner==Worn.Owner && B.Kind==BinInv::Escrow;});
    if (Index<0) return false;
    if (ToPolice) {Vault[Index].Kind=BinInv::Police;Changed(TEXT("custody"));return true;}
    auto S=Snapshot();
    S.Bag=S.Vault[Index]; S.Vault.RemoveAt(Index);
    S.Worn.Cells[2]=S.Bag.Cells.Pop(); S.Bag.Kind=BinInv::Bag;
    return Load(S);
}

void UClansInventoryComponent::Lose()
{
    if (!GetOwner()->HasAuthority() || Loss.IsValid() || !bReady || Player()->Health->Life!=EClansLife::Dead) return;
    Collect(); Unlock();
    Loss=FGuid::NewGuid();
    for(auto* Box:{&Bag,&Worn})
    {
        FClansBox Lost=*Box;
        Lost.Kind=BinInv::Lost;
        for(auto& X:Lost.Cells)
        {
            const auto* D=Def(X.Type);
            if (X.Locked() || (D && D->bRetain))
            {
                auto& Saved=Vault.AddDefaulted_GetRef(); Saved.Owner=Worn.Owner;
                Saved.Id=FGuid::NewGuid(); Saved.Kind=BinInv::Home; Saved.Cells.Add(X); X=FClansCell();
            }
        }
        Vault.Add(MoveTemp(Lost));
        for(auto& X:Box->Cells) X=FClansCell();
    }
    Bag.Cells.Reset(); Bag.Id.Invalidate(); Player()->Equipment->Active=-1;
    Sync(); Changed(TEXT("loss"));
}

void UClansInventoryComponent::Step(float Delta)
{
    auto* P=Player();
    if (P->HasAuthority())
    {
        if (!bReady) Initialize();
        StepRaid();
        Collect();
    }
    else if (P->IsLocallyControlled())
    {
        for(auto& G:P->Equipment->Items) if (G.Definition) G.Reserve=Count(G.Definition->AmmoType);
    }
    if (GetNetMode()!=NM_DedicatedServer) Appearance();
    if (bOpen && !P->Health->IsAlive()) Close();
#if !UE_BUILD_SHIPPING
    QA(Delta);
#endif
}
