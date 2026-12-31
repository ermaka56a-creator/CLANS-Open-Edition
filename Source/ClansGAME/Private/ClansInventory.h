#pragma once
#include "ClansArmor.h"
#include "Subsystems/WorldSubsystem.h"
#include "ClansInventory.generated.h"

UENUM(BlueprintType)
enum class EClansKind : uint8
{
    Weapon, Ammo, Mod, Vest, Helmet, Plate, Bag, Medical, Adrenaline, Goods, Valuable,
    Electronics, Gold, Jewelry, Key, Safe, Cargo, Tool, Security, Resource, PropertyCard,
    VehicleCard, Cosmetic
};
UENUM(BlueprintType)
enum class EClansGrade : uint8 { Common, Green, Blue, Purple, Gold, Red, Plain };
UENUM(BlueprintType)
enum class EClansOrigin : uint8 { Earned, Seasonal, Permanent, Paid, Training };
UENUM(BlueprintType)
enum class EClansContainer : uint8 { Bag, Secure, Worn, Lost, Escrow, Police, Home, Vehicle, Clan, Production, World, Discard, Extracted };
UENUM()
enum class EClansTxn : uint8 { Move, Use, Wear, Drop, Modify, Split, Merge, Transfer };

USTRUCT(BlueprintType)
struct FClansDefinition
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FName Id;
    UPROPERTY(EditAnywhere) FString Title;
    UPROPERTY(EditAnywhere) FString Description;
    UPROPERTY(EditAnywhere) EClansKind Kind=EClansKind::Goods;
    UPROPERTY(EditAnywhere) EClansGrade Grade=EClansGrade::Common;
    UPROPERTY(EditAnywhere) TObjectPtr<UTexture2D> Icon;
    UPROPERTY(EditAnywhere) TObjectPtr<UStaticMesh> Model;
    UPROPERTY(EditAnywhere) int32 Price=0;
    UPROPERTY(EditAnywhere) int32 Stack=1;
    UPROPERTY(EditAnywhere) bool bUse=false;
    UPROPERTY(EditAnywhere) bool bWear=false;
    UPROPERTY(EditAnywhere) bool bSell=true;
    UPROPERTY(EditAnywhere) bool bTrade=true;
    UPROPERTY(EditAnywhere) bool bDrop=true;
    UPROPERTY(EditAnywhere) bool bSecure=false;
    UPROPERTY(EditAnywhere) float Seconds=0;
    UPROPERTY(EditAnywhere) TArray<FName> Compatible;
    UPROPERTY(EditAnywhere) EClansOrigin Origin=EClansOrigin::Earned;
    UPROPERTY(EditAnywhere) bool bRetain=false;
    UPROPERTY(EditAnywhere) int32 Slot=-1;
    bool Valid() const;
    bool Secure() const;
};

USTRUCT()
struct FClansIdentity
{
    GENERATED_BODY()
    UPROPERTY() FName Type;
    UPROPERTY() FGuid Id;
    UPROPERTY() EClansOrigin Origin=EClansOrigin::Earned;
    UPROPERTY() FString Binding;
    UPROPERTY() int32 Season=1;
    UPROPERTY() int32 Uses=1;
    UPROPERTY() float Condition=0;
    UPROPERTY() float Maximum=0;
    bool Bound() const { return !Binding.IsEmpty() || Origin==EClansOrigin::Paid || Origin==EClansOrigin::Permanent; }
};

USTRUCT()
struct FClansCell : public FClansIdentity
{
    GENERATED_BODY()
    UPROPERTY() int32 Qty=0;
    UPROPERTY() FClansWeaponInstance Gun;
    UPROPERTY() FClansArmorItem Armor;
    UPROPERTY() TArray<FClansIdentity> Parts;
    UPROPERTY() TArray<FGuid> Units;
    bool Empty() const { return !Id.IsValid(); }
    bool Matches(const FClansCell& B) const;
    bool Locked() const;
    int64 Wealth(const FClansDefinition& D) const { return Bound() ? 0 : int64(D.Price)*Qty; }
};

USTRUCT()
struct FClansBox
{
    GENERATED_BODY()
    UPROPERTY() FGuid Id;
    UPROPERTY() FGuid Owner;
    UPROPERTY() EClansContainer Kind=EClansContainer::Bag;
    UPROPERTY() int32 Revision=0;
    UPROPERTY() TArray<FClansCell> Cells;
};

USTRUCT()
struct FClansLedgerState
{
    GENERATED_BODY()
    UPROPERTY() int32 Schema=1;
    UPROPERTY() TArray<FGuid> Pickups;
    UPROPERTY() FClansBox Outcome;
    UPROPERTY() FClansBox Home;
    UPROPERTY() int32 RaidNumber=1;
    UPROPERTY() FGuid Owner;
    UPROPERTY() FClansBox Bag;
    UPROPERTY() FClansBox Secure;
    UPROPERTY() FClansBox Worn;
    UPROPERTY() TArray<FClansBox> Vault;
    UPROPERTY() FGuid Loss;
    UPROPERTY() int32 Active=0;
    UPROPERTY() int32 Version=0;
};

class IClansInventoryStore
{
public:
    virtual ~IClansInventoryStore()=default;
    virtual bool Save(const FString& Key,const FClansLedgerState& State)=0;
    virtual bool Restore(const FString& Key,FClansLedgerState& State)=0;
};

UCLASS()
class UClansSessionStore : public UWorldSubsystem, public IClansInventoryStore
{
    GENERATED_BODY()
public:
    virtual bool Save(const FString& Key,const FClansLedgerState& State) override;
    virtual bool Restore(const FString& Key,FClansLedgerState& State) override;
    int32 HighestRaid=0;
    TMap<FString,TArray<uint8>> Records;
    TMap<FString,TWeakObjectPtr<AActor>> Sessions;
};

UCLASS(ClassGroup=CLANS,meta=(BlueprintSpawnableComponent))
class UClansInventoryComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UClansInventoryComponent();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    UPROPERTY(EditDefaultsOnly,Category="Inventory") TArray<FClansDefinition> Catalog;
    UPROPERTY(EditDefaultsOnly,Category="Inventory",meta=(ClampMin="1",ClampMax="6")) int32 SecureSize=2;
    UPROPERTY(EditDefaultsOnly,Category="Inventory") bool bSpareBags=true;
    UPROPERTY(EditDefaultsOnly,Category="Inventory") bool bTransferContents=true;
    UPROPERTY(EditDefaultsOnly,Category="Inventory") FKey ToggleKey;
    UPROPERTY(EditDefaultsOnly,Category="Inventory") FKey CloseKey;
    UPROPERTY(EditDefaultsOnly,Category="Inventory") FKey SelectKey;
    UPROPERTY(EditDefaultsOnly,Category="Inventory") FKey MenuKey;
    UPROPERTY(Replicated) int32 PackTier=-1;
    UPROPERTY(Replicated) FClansBox Bag;
    UPROPERTY(Replicated) FClansBox Secure;
    UPROPERTY(Replicated) FClansBox Worn;
    UPROPERTY(Replicated) int32 Version=0;
    UPROPERTY(Replicated) FGuid Reservation;
    UPROPERTY(Replicated) FGuid Epoch;
    UPROPERTY() FGuid Loss;
    UPROPERTY() TArray<FClansBox> Vault;
    bool CanTrade(const FClansCell& Item,bool Sale) const;
    static constexpr int32 Pocket=50, Head=56, Vest=57, Backpack=58, Main=59, Side=60;
    const FClansDefinition* Def(FName Id) const;
    const FClansCell* At(int32 Pos) const;
    int32 Locate(FGuid Guid) const;
    int32 Count(FName Id) const;
    int32 Vacant(bool Pouch=false) const;
    bool Reserve(FName Id,FGuid Preferred=FGuid());
    void Unlock();
    bool Consume(FName Id,int32 Qty);
    bool ConsumePlate(FClansPlate& Out);
    void Reload(FClansWeaponInstance& Gun);
    bool TogglePart(int32 Slot,FName Name);
    bool RestoreSlice();
    void SaveSlice();
    void TryLoot(FGuid Requested);
    void DrawRaid(class AClansHUD* HUD,class UCanvas* Screen) const;
    UPROPERTY(Replicated) double ExitDeadline=0;
    UPROPERTY(Replicated) FClansBox Outcome;
    UPROPERTY(Replicated) FClansBox Home;
    UPROPERTY(ReplicatedUsing=RefreshSites) int32 RaidNumber=1;
    UFUNCTION() void RefreshSites();
    void HomeAction(bool Start);
    UFUNCTION(Server,Reliable) void ServerHome(FGuid Session,FGuid Receipt,bool Start);
    UFUNCTION(Client,Reliable) void HomeDenied(FGuid Receipt);
    void Initialize();
    void Disconnect();
    void Step(float Delta);
    void Collect();
    void Lose();
    bool Impound();
    bool ReturnBag(bool ToPolice=false);
    void Offer(UClansArmorDefinition* Spec);
    void Supply(FName Name,int32 Total);
    void SwapTraining();
    FClansLedgerState Snapshot() const;
    bool Load(const FClansLedgerState& State);
    void Send(EClansTxn Action,int32 From,int32 To=-1,int32 Number=0);
    UFUNCTION(Server,Reliable) void Transact(FGuid Session,uint32 Sequence,int32 Expected,FGuid Item,EClansTxn Action,int32 To,int32 Number);
    UFUNCTION(Client,Reliable) void Result(uint32 Sequence,bool Success);
    bool bOpen=false;
    bool bDragging=false;
    float Yaw=154,Distance=468;
    double MessageUntil=0;
    FString Message;
    int32 Selected=-1;
    int32 Context=-1;
    void Toggle();
    void Close();
    void Draw(class AClansHUD* HUD,class UCanvas* Screen);
private:
    class AClansCharacter* Player() const;
    bool bReady=false;
    bool bWriting=false;
    FString Key;
    uint32 Sent=0,Accepted=0;
    double Window=0;
    int32 Requests=0;
    FGuid PreferredId;
    FGuid DragId, ContextId;
    int32 DragRevision=0, ContextRevision=0;
    FVector2D Anchor=FVector2D::ZeroVector;
    FVector2D ContextPoint=FVector2D::ZeroVector;
    bool Orbit=false;
    bool bDown=false;
    bool bRight=false;
    double ProfileTime=0;
    int32 Frames=0;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> PackModel;
    TArray<FGuid> Pickups;
    bool SpawnTrainingLoot(int32 Round);
    double RetryUntil=0;
    double NextHomeAction=0;
    void DrawHome(class AClansHUD* HUD,class UCanvas* Screen) const;
    void StepRaid();
    void Appearance();
    void Sync();
    void Changed(const TCHAR* What);
    bool StageTransfer(FClansBox& From,int32 Source,FClansBox& To,int32 Target,int32 Qty,int32 Expected) const;
    bool Move(int32 From,int32 To,int32 Number);
    bool Execute(int32 From,EClansTxn Action,int32 To,int32 Number);
    FClansCell Make(FName Name,int32 Qty=1) const;
    bool Grant(FClansCell Item);
    bool ValidState(const FClansLedgerState& State) const;
#if !UE_BUILD_SHIPPING
    void LootQA(float Delta);
    void RaidQA(float Delta);
    void HomeQA(float Delta);
    void WalkQA(float Delta);
    void QA(float Delta);
    int32 Phase=0;
    float Clock=0,Next=0;
#endif
};
