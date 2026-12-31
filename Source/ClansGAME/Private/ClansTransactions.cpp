#include "ClansCharacter.h"
#include "GameFramework/PlayerState.h"

using Kind6=EClansKind;
using Box6=EClansContainer;
using Op6=EClansTxn;

FClansLedgerState UClansInventoryComponent::Snapshot() const
{
    FClansLedgerState S;
    S.Pickups=Pickups; S.Outcome=Outcome; S.Home=Home; S.RaidNumber=RaidNumber;
    S.Owner=Worn.Owner; S.Bag=Bag; S.Secure=Secure; S.Worn=Worn; S.Vault=Vault;
    S.Loss=Loss; S.Version=Version; S.Active=Player()->Equipment->Active;
    return S;
}

bool UClansInventoryComponent::ValidState(const FClansLedgerState& S) const
{
    if (S.Schema!=1 || !S.Owner.IsValid() || S.Worn.Cells.Num()!=5 || S.Secure.Cells.Num()!=SecureSize ||
        S.Worn.Kind!=Box6::Worn || S.Bag.Kind!=Box6::Bag || S.Secure.Kind!=Box6::Secure) return false;
    const auto& Pack=S.Worn.Cells[2];
    const auto* D=Def(Pack.Type);
    if (!Pack.Empty() && (!D || D->Kind!=Kind6::Bag || Pack.Id!=S.Bag.Id)) return false;
    if (S.Bag.Cells.Num()!=(D?10*(int(D->Grade)+1):0)) return false;
    TSet<FGuid> Seen;
    auto Unique=[&](FGuid Id){if (!Id.IsValid() || Seen.Contains(Id)) return false; Seen.Add(Id);return true;};
    auto Check=[&](const FClansBox& Box)
    {
        if (Box.Owner!=S.Owner) return false;
        for(int I=0;I<Box.Cells.Num();++I)
        {
            const auto& X=Box.Cells[I];
            if (X.Empty()) { if (X.Qty!=0 || !X.Type.IsNone()) return false; continue; }
            const auto* Spec=Def(X.Type);
            if (!Spec || !Unique(X.Id) || X.Qty<1 || X.Qty>Spec->Stack ||
                (Box.Kind==Box6::Secure && !Spec->Secure()) ||
                (Box.Kind==Box6::Worn && (!Spec->bWear || Spec->Slot!=Head+I)) ||
                (Spec->Kind==Kind6::Plate && X.Units.Num()!=X.Qty)) return false;
            if (Spec->Kind==Kind6::Weapon && (!X.Gun.Definition || X.Gun.InstanceId!=X.Id ||
                X.Gun.Definition->Id!=X.Type || X.Gun.Loaded<0 || X.Gun.Loaded>X.Gun.Definition->MagazineSize ||
                X.Parts.Num()!=X.Gun.Installed.Num())) return false;
            if ((Spec->Kind==Kind6::Helmet || Spec->Kind==Kind6::Vest) && (!X.Armor.Spec ||
                X.Armor.Guid!=X.Id || X.Armor.Spec->Id!=X.Type || X.Armor.Plates.Num()!=X.Armor.Spec->Slots())) return false;
            if (!FMath::IsFinite(X.Condition) || X.Condition<0 || X.Condition>X.Maximum) return false;
            for(auto Id:X.Units) if (!Unique(Id)) return false;
            for(const auto& P:X.Parts) if (!Unique(P.Id) || !X.Gun.Installed.Contains(P.Type)) return false;
            for(const auto& P:X.Armor.Plates) if (P.Spec && !Unique(P.Guid)) return false;
        }
        return true;
    };
    if (!S.Home.Id.IsValid() || S.Home.Kind!=Box6::Home || !Check(S.Home) || S.RaidNumber<1) return false;
    if (S.Outcome.Id.IsValid() && (S.Outcome.Kind!=Box6::Extracted || !Check(S.Outcome))) return false;
    if (!Check(S.Bag) || !Check(S.Secure) || !Check(S.Worn)) return false;
    for(const auto& Box:S.Vault) if (!Check(Box)) return false;
    return true;
}

bool UClansInventoryComponent::Load(const FClansLedgerState& S)
{
    if (!GetOwner()->HasAuthority() || !ValidState(S) || (Worn.Owner.IsValid() && S.Owner!=Worn.Owner)) return false;
    Pickups=S.Pickups; Outcome=S.Outcome; ExitDeadline=0;
    Home=S.Home; RaidNumber=S.RaidNumber; RefreshSites();
    Bag=S.Bag; Secure=S.Secure; Worn=S.Worn; Vault=S.Vault; Loss=S.Loss;
    Reservation.Invalidate();
    Version=FMath::Max(Version,S.Version);
    Player()->Equipment->Active=S.Active;
    Sync(); Changed(TEXT("restore")); return true;
}

void UClansInventoryComponent::Changed(const TCHAR* What)
{
    ++Version;
    if (Outcome.Id.IsValid() && Player()->IsSlice() && (FCString::Strcmp(What,TEXT("extract"))==0 || FCString::Strcmp(What,TEXT("deposit"))==0)) SaveSlice();
    Bag.Revision=Secure.Revision=Worn.Revision=Version;
    GetOwner()->ForceNetUpdate();
    UE_LOG(LogTemp,Display,TEXT("CLANS_TX %s:%d %s"),*Epoch.ToString(),Version,What);
}

void UClansInventoryComponent::Sync()
{
    auto* P=Player();
    auto* E=P->Equipment.Get();
    const auto* PackSpec=Def(Worn.Cells[2].Type);
    PackTier=PackSpec ? int(PackSpec->Grade) : -1;
    E->Items.SetNum(2); E->Primary=0;
    for(int I=0;I<2;++I)
    {
        E->Items[I]=Worn.Cells[I+3].Gun;
        auto& Gun=E->Items[I];
        if (Gun.Definition) Gun.Reserve=Count(Gun.Definition->AmmoType);
    }
    if (E->Active>=0 && !E->Current()) E->Active=E->Items[0].Definition ? 0 : E->Items[1].Definition ? 1 : -1;
    auto& Gear=P->Armor->Gear;
    Gear.Vest=Worn.Cells[1].Armor; Gear.Helmet=Worn.Cells[0].Armor; Gear.Transfer=Loss;
}

void UClansInventoryComponent::Collect()
{
    if (!bReady || !GetOwner()->HasAuthority() || Worn.Cells.Num()!=5 || Loss.IsValid()) return;
    auto* P=Player();
    bool Dirty=false;
    for(int I=0;I<2;++I)
    {
        auto& X=Worn.Cells[I+3];
        if (!P->Equipment->Items.IsValidIndex(I)) continue;
        auto& G=P->Equipment->Items[I];
        if (G.Definition && G.InstanceId==X.Id)
        {
            G.Reserve=Count(G.Definition->AmmoType);
            if (X.Gun.Shots!=G.Shots || X.Gun.Mode!=G.Mode || X.Gun.Loaded!=G.Loaded ||
                X.Gun.Durability!=G.Durability || X.Gun.Reserve!=G.Reserve)
            { X.Gun=G; X.Condition=G.Durability; Dirty=true; }
        }
        auto& A=Worn.Cells[I];
        const auto& Live=I?P->Armor->Gear.Vest:P->Armor->Gear.Helmet;
        if (Live.Spec && Live.Guid==A.Id)
        {
            bool Modified=Live.Value!=A.Condition || A.Armor.Plates.Num()!=Live.Plates.Num();
            for(int J=0;!Modified && J<Live.Plates.Num();++J)
                Modified=Live.Plates[J].Guid!=A.Armor.Plates[J].Guid || Live.Plates[J].Value!=A.Armor.Plates[J].Value;
            if (Modified) { A.Armor=Live; A.Condition=Live.Value; Dirty=true; }
        }
    }
    if (Dirty) Changed(TEXT("equipment"));
}

// Run only on a private candidate snapshot. A rejection never edits live storage.
bool UClansInventoryComponent::StageTransfer(FClansBox& From,int32 Source,FClansBox& To,int32 Target,
    int32 Number,int32 Expected) const
{
    if (!GetOwner()->HasAuthority() || !From.Owner.IsValid() || From.Owner!=Worn.Owner || To.Owner!=Worn.Owner ||
        From.Revision!=Expected || To.Revision!=Expected || Number<0 ||
        !From.Cells.IsValidIndex(Source) || !To.Cells.IsValidIndex(Target)) return false;
    auto& A=From.Cells[Source];
    auto& B=To.Cells[Target];
    const auto* D=Def(A.Type);
    if (!D || A.Empty() || &A==&B || A.Id==Reservation || (!B.Empty() && B.Id==Reservation)) return false;
    auto Allowed=[&](const FClansBox& Box,const FClansCell& Item,int Index)
    {
        if (Box.Kind==Box6::Lost || Box.Kind==Box6::Police || Box.Kind==Box6::Escrow || Box.Kind==Box6::Discard) return false;
        if (Item.Empty()) return true;
        const auto* Rule=Def(Item.Type);
        if (!Rule || Item.Id==Box.Id) return false;
        if (Box.Kind==Box6::Secure) return Rule->Secure();
        if (Box.Kind==Box6::Worn) return Rule->bWear && Rule->Slot==Head+Index;
        if (Box.Kind==Box6::Bag) return Rule->Kind!=Kind6::Bag || bSpareBags;
        return !Item.Locked();
    };
    if (!Allowed(To,A,Target) || !Allowed(From,B,Source)) return false;
    if (!B.Empty() && A.Type==B.Type && D->Stack>1)
    {
        if (!A.Matches(B)) return false;
        const int N=Number ? Number : FMath::Min(A.Qty,D->Stack-B.Qty);
        if (N<=0 || N>A.Qty || N>D->Stack-B.Qty) return false;
        if (A.Units.Num()) for(int J=0;J<N;++J) B.Units.Add(A.Units.Pop());
        B.Qty+=N; A.Qty-=N;
        if (!A.Qty) A=FClansCell();
    }
    else if (Number && Number<A.Qty)
    {
        if (!B.Empty() || D->Stack<=1) return false;
        B=A; B.Id=FGuid::NewGuid(); B.Qty=Number; A.Qty-=Number;
        B.Units.Reset();
        if (A.Units.Num()) for(int J=0;J<Number;++J) B.Units.Add(A.Units.Pop());
    }
    else
    {
        if (Number>A.Qty) return false;
        Swap(A,B);
    }
    return true;
}

bool UClansInventoryComponent::CanTrade(const FClansCell& Item,bool Sale) const
{
    const auto* Stored=At(Locate(Item.Id));
    const auto* Rule=Stored ? Def(Stored->Type) : nullptr;
    return GetOwner()->HasAuthority() && Rule && !Stored->Locked() && Item.Id!=Reservation &&
        Locate(Item.Id)>=0 && (Sale ? Rule->bSell : Rule->bTrade);
}

bool UClansInventoryComponent::Move(int32 From,int32 To,int32 Number)
{
    if (From==To || Number<0 || !At(From) || !At(To) || At(From)->Empty()) return false;
    const auto& Source=*At(From);
    const auto& Target=*At(To);
    const auto* D=Def(Source.Type);
    if (!D || Source.Id==Reservation || (!Target.Empty() && Target.Id==Reservation)) return false;
    if ((From==Backpack || To==Backpack) && (!bSpareBags || D->Kind!=Kind6::Bag ||
        !Def(Target.Type) || Def(Target.Type)->Kind!=Kind6::Bag)) return false;
    auto S=Snapshot();
    auto Cell=[&](int Pos)->FClansCell& {return Pos>=Head?S.Worn.Cells[Pos-Head]:Pos>=Pocket?S.Secure.Cells[Pos-Pocket]:S.Bag.Cells[Pos];};
    auto& A=Cell(From); auto& B=Cell(To);
    if (From==Backpack || To==Backpack)
    {
        if (B.Empty() || Number || !bTransferContents || Source.Locked() || Target.Locked()) return false;
        Swap(A,B);
        const auto& NewBag=S.Worn.Cells[2];
        int Max=10*(int(Def(NewBag.Type)->Grade)+1);
        TArray<FClansCell> Packed;
        for(const auto& X:S.Bag.Cells) if (!X.Empty()) Packed.Add(X);
        if (Packed.Num()>Max) return false;
        Packed.SetNum(Max); S.Bag.Cells=MoveTemp(Packed); S.Bag.Id=NewBag.Id;
    }
    else
    {
        auto Box=[&](int Pos)->FClansBox& {return Pos>=Head?S.Worn:Pos>=Pocket?S.Secure:S.Bag;};
        auto Index=[](int Pos){return Pos>=Head?Pos-Head:Pos>=Pocket?Pos-Pocket:Pos;};
        if (!StageTransfer(Box(From),Index(From),Box(To),Index(To),Number,Version)) return false;
    }
    if (!ValidState(S)) return false;
    Bag=MoveTemp(S.Bag); Secure=MoveTemp(S.Secure); Worn=MoveTemp(S.Worn);
    if (To==Main || To==Side) Player()->Equipment->Active=To-Main;
    Sync(); Changed(TEXT("move")); return true;
}

bool UClansInventoryComponent::Reserve(FName Id,FGuid Preferred)
{
    if (!bReady || !GetOwner()->HasAuthority() || Reservation.IsValid() || Loss.IsValid()) return false;
    if (!Preferred.IsValid()) Preferred=PreferredId;
    for(int I=0;I<Head;++I)
    {
        const auto* X=At(I);
        if (X && X->Type==Id && X->Qty>0 && (!Preferred.IsValid() || X->Id==Preferred))
        {
            Reservation=X->Id; Changed(TEXT("reserve")); return true;
        }
    }
    return false;
}

void UClansInventoryComponent::Unlock()
{
    if (GetOwner()->HasAuthority() && Reservation.IsValid())
    { Reservation.Invalidate(); Changed(TEXT("unlock")); }
}

bool UClansInventoryComponent::Consume(FName Id,int32 Qty)
{
    const int Pos=Locate(Reservation);
    if (!GetOwner()->HasAuthority() || Pos<0 || Pos>=Head || Qty<=0 || At(Pos)->Type!=Id || At(Pos)->Qty<Qty) return false;
    auto& X=Pos<Pocket ? Bag.Cells[Pos] : Secure.Cells[Pos-Pocket];
    X.Qty-=Qty;
    if (X.Units.Num()) X.Units.SetNum(X.Qty);
    if (!X.Qty) X=FClansCell();
    Reservation.Invalidate(); Changed(TEXT("consume")); return true;
}

bool UClansInventoryComponent::ConsumePlate(FClansPlate& Out)
{
    const auto* X=At(Locate(Reservation));
    if (!X || X->Units.IsEmpty() || !Player()->TrainingPlate) return false;
    const auto Guid=X->Units.Last();
    if (!Consume(TEXT("Plate"),1)) return false;
    Out.Guid=Guid; Out.Spec=Player()->TrainingPlate; Out.Value=Out.Spec->Capacity;
    return true;
}

void UClansInventoryComponent::Reload(FClansWeaponInstance& Gun)
{
    if (!Gun.Definition || !GetOwner()->HasAuthority() || Reservation.IsValid()) return;
    int Left=Gun.Definition->MagazineSize-Gun.Loaded;
    const auto Type=Gun.Definition->AmmoType;
    for(int I=0;I<Head && Left>0;++I)
    {
        const auto* X=At(I);
        if (!X || X->Type!=Type) continue;
        const int N=FMath::Min(Left,X->Qty);
        if (Reserve(Type,X->Id) && Consume(Type,N)) { Left-=N; Gun.Loaded+=N; }
    }
    Gun.Reserve=Count(Type);
    Collect();
}

bool UClansInventoryComponent::TogglePart(int32 Slot,FName Name)
{
    if (!GetOwner()->HasAuthority() || !At(Slot) || Reservation.IsValid() || Player()->Combat->IsBusy()) return false;
    Collect();
    auto* P=Player();
    auto* M=P->TestMods.FindByPredicate([Name](const auto& X){return X.Id==Name;});
    if (!M || !At(Slot)->Gun.Definition || !Def(Name) || !Def(Name)->Compatible.Contains(At(Slot)->Type)) return false;
    auto S=Snapshot();
    if (Slot>=Pocket && Slot<Main) return false;
    auto& Gun=Slot< Pocket ? S.Bag.Cells[Slot] : S.Worn.Cells[Slot-Head];
    const int Index=Gun.Parts.IndexOfByPredicate([Name](const auto& I){return I.Type==Name;});
    if (Index>=0)
    {
        const int Place=Vacant();
        if (Place<0) return false;
        auto& Part=S.Bag.Cells[Place];
        static_cast<FClansIdentity&>(Part)=Gun.Parts[Index]; Part.Qty=1;
        Gun.Parts.RemoveAt(Index);
    }
    else
    {
        int Place=S.Bag.Cells.IndexOfByPredicate([Name](const auto& I){return I.Type==Name;});
        if (Place<0) return false;
        Gun.Parts.Add(S.Bag.Cells[Place]); S.Bag.Cells[Place]=FClansCell();
    }
    if (!Gun.Gun.Toggle(*M,P->TestMods) || !ValidState(S)) return false;
    Bag=MoveTemp(S.Bag); Worn=MoveTemp(S.Worn); Sync(); Changed(TEXT("modify")); return true;
}
