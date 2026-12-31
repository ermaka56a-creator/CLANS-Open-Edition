#include "ClansInventory.h"
#include "ClansCharacter.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

using K6=EClansKind;
using G6=EClansGrade;
using C6=EClansContainer;

bool FClansDefinition::Valid() const
{
    if (Id.IsNone() || Stack<1 || Stack>999 || Price<0 || !FMath::IsFinite(Seconds) || Seconds<0) return false;
    if (Kind==K6::Plate) return Grade==G6::Plain;
    if (Grade>G6::Red) return false;
    if (Grade==G6::Red && (Kind==K6::Weapon || Kind==K6::Vest || Kind==K6::Helmet ||
        Kind==K6::Mod || Kind==K6::Bag || Kind==K6::Security || bWear)) return false;
    if ((Kind==K6::Key || Kind==K6::Mod) && Grade<G6::Green) return false;
    if (bWear && !((Kind==K6::Weapon && (Slot==59 || Slot==60)) || (Kind==K6::Bag && Slot==58)
        || (Kind==K6::Helmet && Slot==56) || (Kind==K6::Vest && Slot==57))) return false;
    return Stack==1 || (!bWear && Kind!=K6::Key && Kind!=K6::Weapon && Kind!=K6::Mod &&
        Kind!=K6::PropertyCard && Kind!=K6::VehicleCard && Kind!=K6::Safe && Kind!=K6::Cargo);
}
bool FClansDefinition::Secure() const
{
    return bSecure && !bWear && Kind!=K6::Key && Kind!=K6::Weapon && Kind!=K6::Bag && Kind!=K6::Safe && Kind!=K6::Cargo;
}
bool FClansCell::Matches(const FClansCell& B) const
{
    return Type==B.Type && Origin==B.Origin && Binding==B.Binding && Season==B.Season &&
        Condition==B.Condition && Maximum==B.Maximum && Uses==B.Uses && Parts.IsEmpty() && B.Parts.IsEmpty()
        && !Gun.Definition && !Armor.Spec && !B.Gun.Definition && !B.Armor.Spec;
}
bool FClansCell::Locked() const
{
    return Bound() || Parts.ContainsByPredicate([](const auto& Part){return Part.Bound();});
}

UClansInventoryComponent::UClansInventoryComponent()
{
    SetIsReplicatedByDefault(true);
    ToggleKey=EKeys::Tab; CloseKey=EKeys::Escape; SelectKey=EKeys::LeftMouseButton; MenuKey=EKeys::RightMouseButton;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto Add=[&](FName Name,FString Title,K6 Kind,int Stack,int Cost,G6 Grade=G6::Common,int Slot=-1)
        -> FClansDefinition&
    {
        auto& D=Catalog.AddDefaulted_GetRef();
        D.Id=Name; D.Title=Title; D.Kind=Kind; D.Stack=Stack; D.Price=Cost;
        D.Grade=Grade; D.Slot=Slot; D.bWear=Slot>=0; D.Model=Cube.Object;
        D.Description=Title+TEXT("  /  CLANS");
        return D;
    };
    const TCHAR* Grades[]={TEXT("Common"),TEXT("Green"),TEXT("Blue"),TEXT("Purple"),TEXT("Gold")};
    for(int I=0;I<5;++I)
    {
        Add(FName(*FString::Printf(TEXT("Pack%d"),I)),FString::Printf(TEXT("Сумка %d"),10*(1+I)),K6::Bag,1,100*(I+1),G6(I),Backpack);
        Add(FName(*(FString(TEXT("Vest_"))+Grades[I])),TEXT("Жилет"),K6::Vest,1,100*(I+1),G6(I),Vest);
        Add(FName(*(FString(TEXT("Helmet_"))+Grades[I])),TEXT("Шлем"),K6::Helmet,1,100*(I+1),G6(I),Head);
    }
    Add(TEXT("AR01"),TEXT("AR-01"),K6::Weapon,1,650,G6::Blue,Main);
    Add(TEXT("SMG01"),TEXT("SMG-01"),K6::Weapon,1,450,G6::Green,Main);
    Add(TEXT("PST01"),TEXT("PST-01"),K6::Weapon,1,210,G6::Common,Side);
    for(const TCHAR* Id:{TEXT("AR01"),TEXT("SMG01"),TEXT("PST01")})
        Add(FName(*(FString(TEXT("Test_"))+Id)),FString(TEXT("Запас "))+Id,K6::Ammo,60,2).Compatible.Add(FName(Id));
    Add(TEXT("Lens"),TEXT("Оптика"),K6::Mod,1,120,G6::Green).Compatible={TEXT("AR01"),TEXT("PST01")};
    Add(TEXT("Stabilizer"),TEXT("Стабилизатор"),K6::Mod,1,180,G6::Blue).Compatible={TEXT("AR01"),TEXT("SMG01")};
    auto Med=[&](FName Id,FString Title,int Size,float Seconds,bool Allow,K6 Kind=K6::Medical)
    {
        auto& D=Add(Id,Title,Kind,Size,25,Kind==K6::Plate?G6::Plain:G6::Common);
        D.bUse=true; D.bSecure=Allow; D.Seconds=Seconds;
    };
    Med(TEXT("SmallKit"),TEXT("Аптечка S"),5,1.5,true);
    Med(TEXT("LargeKit"),TEXT("Аптечка L"),2,3,false);
    Med(TEXT("Energy"),TEXT("Энергия"),5,1,true);
    Med(TEXT("Adrenaline"),TEXT("Адреналин"),3,2,false,K6::Adrenaline);
    Med(TEXT("Plate"),TEXT("Пластина"),5,3,false,K6::Plate);
    Add(TEXT("Trade"),TEXT("Товар"),K6::Goods,10,20);
    Add(TEXT("Gold"),TEXT("Слиток"),K6::Gold,5,500,G6::Gold);
    Add(TEXT("Key"),TEXT("Ключ 04"),K6::Key,1,160,G6::Red);
    Add(TEXT("Chip"),TEXT("Плата"),K6::Electronics,1,90,G6::Purple);
    auto& Skin=Add(TEXT("Account"),TEXT("Нашивка"),K6::Cosmetic,1,0,G6::Blue);
    Skin.Origin=EClansOrigin::Paid; Skin.bRetain=true; Skin.bSell=Skin.bTrade=Skin.bDrop=false;
}

AClansCharacter* UClansInventoryComponent::Player() const { return CastChecked<AClansCharacter>(GetOwner()); }

void UClansInventoryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UClansInventoryComponent,PackTier);
    DOREPLIFETIME_CONDITION(UClansInventoryComponent,ExitDeadline,COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(UClansInventoryComponent,Outcome,COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(UClansInventoryComponent,Home,COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(UClansInventoryComponent,RaidNumber,COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(UClansInventoryComponent,Bag,COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(UClansInventoryComponent,Secure,COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(UClansInventoryComponent,Worn,COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(UClansInventoryComponent,Version,COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(UClansInventoryComponent,Reservation,COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(UClansInventoryComponent,Epoch,COND_OwnerOnly);
}

const FClansDefinition* UClansInventoryComponent::Def(FName Id) const
{
    if (Id.IsNone()) return nullptr;
    auto* D=Catalog.FindByPredicate([Id](const auto& Entry){return Entry.Id==Id;});
    return D && D->Valid() ? D : nullptr;
}

const FClansCell* UClansInventoryComponent::At(int32 Pos) const
{
    if (Pos<0 || Pos>Side) return nullptr;
    const auto& Box=Pos>=Head ? Worn : Pos>=Pocket ? Secure : Bag;
    const int32 Index=Pos-(Pos>=Head ? Head : Pos>=Pocket ? Pocket : 0);
    return Box.Cells.IsValidIndex(Index) ? &Box.Cells[Index] : nullptr;
}

int32 UClansInventoryComponent::Locate(FGuid Guid) const
{
    if (Guid.IsValid()) for(int I=0;I<=Side;++I) if (At(I) && At(I)->Id==Guid) return I;
    return -1;
}

int32 UClansInventoryComponent::Count(FName Id) const
{
    int Total=0;
    for(int I=0;I<Head;++I) if (At(I) && At(I)->Type==Id) Total+=At(I)->Qty;
    return Total;
}

int32 UClansInventoryComponent::Vacant(bool Pouch) const
{
    const auto& List=Pouch ? Secure.Cells : Bag.Cells;
    for(int I=0;I<List.Num();++I) if (List[I].Empty()) return I+(Pouch?Pocket:0);
    return -1;
}

FClansCell UClansInventoryComponent::Make(FName Name,int32 Qty) const
{
    FClansCell Item;
    const auto* D=Def(Name);
    if (!GetOwner()->HasAuthority() || !D || Qty<=0 || Qty>D->Stack) return Item;
    Item.Type=Name; Item.Qty=Qty; Item.Id=FGuid::NewGuid(); Item.Origin=D->Origin;
    if (Item.Bound()) Item.Binding=Key;
    if (D->Kind==K6::Plate && Player()->TrainingPlate)
        Item.Condition=Item.Maximum=Player()->TrainingPlate->Capacity;
    if (D->Kind==K6::Plate)
        for(int I=0;I<Qty;++I) Item.Units.Add(FGuid::NewGuid());
    return Item;
}

bool UClansInventoryComponent::Grant(FClansCell Item)
{
    if (Item.Empty() || Locate(Item.Id)>=0 || Vacant()<0 || !GetOwner()->HasAuthority()) return false;
    Bag.Cells[Vacant()]=MoveTemp(Item);
    return true;
}

void UClansInventoryComponent::Initialize()
{
    auto* P=Player();
    if (bReady || !P->HasAuthority() || !P->GetPlayerState() || !P->GetController()) return;
    auto* Store=GetWorld()->GetSubsystem<UClansSessionStore>();
    const auto& User=P->GetPlayerState()->GetUniqueId();
    Epoch=FGuid::NewGuid();
    Key=User.IsValid() && User.GetType()!=FName("NULL") ? User.ToString() : Epoch.ToString();
#if !UE_BUILD_SHIPPING
    if (FParse::Param(FCommandLine::Get(),TEXT("C6ReconnectServer"))) Key=TEXT("isolated-reconnect-fixture");
#endif
    if (Store->Sessions.FindRef(Key).IsValid()) return;
    Store->Sessions.Add(Key,P);
    FClansLedgerState Saved;
    bReady=true;
    if (P->IsSlice() && RestoreSlice()) return;
    SpawnTrainingLoot(1);
    if (Store->Records.Contains(Key))
    {
        if (Store->Restore(Key,Saved) && Load(Saved)) return;
        // Never replace an unreadable record with a second starter loadout.
        UE_LOG(LogTemp,Error,TEXT("CLANS inventory restore rejected"));
        bReady=false;
        return;
    }
    const FGuid OwnerId=FGuid::NewGuid();
    auto Init=[OwnerId](FClansBox& Box,C6 Kind,int32 N)
    {
        Box.Id=FGuid::NewGuid(); Box.Owner=OwnerId; Box.Kind=Kind; Box.Cells.SetNum(N);
    };
    bool Training=false;
#if !UE_BUILD_SHIPPING
    Training=P->IsSlice() || GetWorld()->GetMapName().EndsWith(TEXT("L_Training")) || GetWorld()->GetMapName().EndsWith(TEXT("L_Miami500_Review"));
#endif
    Init(Home,C6::Home,0);
    Init(Worn,C6::Worn,5); Init(Secure,C6::Secure,FMath::Clamp(SecureSize,1,6)); Init(Bag,C6::Bag,Training ? 30 : 10);
    Worn.Cells[2]=Make(Training ? TEXT("Pack2") : TEXT("Pack0"));
    Bag.Id=Worn.Cells[2].Id;
#if !UE_BUILD_SHIPPING
    if (Training)
    {
        Supply(TEXT("SmallKit"),5); Supply(TEXT("LargeKit"),2);
        Supply(TEXT("Energy"),5); Supply(TEXT("Adrenaline"),3);
        for(UClansWeaponDefinition* D : P->TestLoadout)
        {
            if (!D || D->Modes.IsEmpty() || !Def(D->Id)) continue;
            auto Item=Make(D->Id);
            Item.Gun.InstanceId=Item.Id; Item.Gun.Definition=D;
            Item.Gun.Loaded=D->MagazineSize; Item.Gun.Mode=D->Modes[0];
            Item.Maximum=Item.Condition=Item.Gun.Durability=D->MaxDurability;
            const int Slot=Def(D->Id)->Slot-Head;
            if (Slot>=3 && Slot<=4 && Worn.Cells[Slot].Empty()) Worn.Cells[Slot]=Item;
            else Grant(Item);
            Supply(D->AmmoType,D->TestReserve);
        }
        for(const auto& Mod:P->TestMods) Grant(Make(Mod.Id));
        if (!P->IsSlice())
        {
        Grant(Make(TEXT("Trade"),8)); Grant(Make(TEXT("Gold"),3)); Grant(Make(TEXT("Key")));
        Grant(Make(TEXT("Chip")));
        for(const TCHAR* Id:{TEXT("Pack0"),TEXT("Pack1"),TEXT("Pack3"),TEXT("Pack4")}) Grant(Make(Id));
        }
    }
#endif
    P->Equipment->Active=Training?0:INDEX_NONE;
    Sync();
    Changed(TEXT("initialize"));
}

void UClansInventoryComponent::Disconnect()
{
    if (!bReady || !GetOwner()->HasAuthority()) return;
    Collect(); Unlock();
    auto* Store=GetWorld()->GetSubsystem<UClansSessionStore>();
    if (Store && Store->Sessions.FindRef(Key).Get()==GetOwner())
    {
        Store->Save(Key,Snapshot());
        Store->Sessions.Remove(Key);
    }
    bReady=false;
}

bool UClansSessionStore::Save(const FString& Key,const FClansLedgerState& State)
{
    TArray<uint8> Bytes;
    FMemoryWriter Writer(Bytes);
    FObjectAndNameAsStringProxyArchive Archive(Writer,false);
    auto Copy=State;
    FClansLedgerState::StaticStruct()->SerializeItem(Archive,&Copy,nullptr);
    if (Archive.IsError()) return false;
    Records.Add(Key,MoveTemp(Bytes));
    return true;
}
bool UClansSessionStore::Restore(const FString& Key,FClansLedgerState& State)
{
    const auto* Data=Records.Find(Key);
    if (!Data) return false;
    FMemoryReader Reader(*Data);
    FObjectAndNameAsStringProxyArchive Archive(Reader,true);
    FClansLedgerState::StaticStruct()->SerializeItem(Archive,&State,nullptr);
    return !Archive.IsError() && State.Schema==1;
}
