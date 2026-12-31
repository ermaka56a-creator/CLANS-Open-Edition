#include "ClansCombat.h"
#include "ClansCharacter.h"
#include "Net/UnrealNetwork.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

void FClansWeaponInstance::FinishReload()
{
    if (!Definition) return;
    const int32 Transfer = FMath::Clamp(Definition->MagazineSize - Loaded, 0, Reserve);
    Loaded += Transfer;
    Reserve -= Transfer;
}

bool FClansWeaponInstance::Consume()
{
    if (!Definition || Loaded <= 0 || Durability <= 0) return false;
    --Loaded;
    ++Shots;
    Durability = FMath::Max(0.f, Durability - FMath::Max(0.f,Definition->Wear));
    return true;
}

bool FClansWeaponInstance::Toggle(const FClansMod& Mod, const TArray<FClansMod>& Catalog)
{
    if (!Definition || !Definition->Compatible.Contains(Mod.Id)) return false;
    if (Installed.Remove(Mod.Id)) return true;
    for (const FClansMod& Other : Catalog)
        if (Other.Socket == Mod.Socket && Installed.Contains(Other.Id)) return false;
    Installed.Add(Mod.Id);
    return true;
}

FClansMod FClansWeaponInstance::Stats(const TArray<FClansMod>& Catalog) const
{
    FClansMod Result;
    for (const FClansMod& Mod : Catalog)
    {
        if (Mod.Socket == EClansSocket::Cosmetic || !Installed.Contains(Mod.Id)) continue;
        Result.RecoilFactor *= Mod.RecoilFactor;
        Result.SpreadFactor *= Mod.SpreadFactor;
        Result.ZoomFactor *= Mod.ZoomFactor;
    }
    return Result;
}

UClansEquipmentComponent::UClansEquipmentComponent() { SetIsReplicatedByDefault(true); }

void UClansEquipmentComponent::BeginPlay()
{
    Super::BeginPlay();
    // The inventory materializes the two equipped slots after possession.
}

void UClansEquipmentComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UClansEquipmentComponent, Items);
    DOREPLIFETIME(UClansEquipmentComponent, Active);
    DOREPLIFETIME(UClansEquipmentComponent, Primary);
}

FClansWeaponInstance* UClansEquipmentComponent::Current()
{
    return Items.IsValidIndex(Active) && Items[Active].Definition ? &Items[Active] : nullptr;
}

bool UClansEquipmentComponent::RepairCurrent(float Amount)
{
    auto* Item = Current();
    if (!GetOwner()->HasAuthority() || !Item || !FMath::IsFinite(Amount) || Amount <= 0) return false;
    Item->Durability = FMath::Min(Item->Definition->MaxDurability,Item->Durability+Amount);
    GetOwner()->ForceNetUpdate();
    return true;
}

AClansWeaponBase::AClansWeaponBase()
{
    Model = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Model"));
    SetRootComponent(Model);
    Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Model->SetGenerateOverlapEvents(false);
}

void AClansWeaponBase::Configure(const UClansWeaponDefinition* Definition)
{
    if (Definition->Mesh)
    {
        Model->SetStaticMesh(Definition->Mesh);
        return;
    }
    auto* Cube = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    for (const auto& Shape : Definition->Shapes)
    {
        auto* Piece = NewObject<UStaticMeshComponent>(this);
        Piece->SetupAttachment(Model);
        Piece->SetStaticMesh(Cube);
        Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Piece->SetGenerateOverlapEvents(false);
        Piece->SetRelativeLocation(Shape.Center);
        Piece->SetRelativeScale3D(Shape.Size / 100.f);
        Piece->RegisterComponent();
        if (auto* Material = Piece->CreateDynamicMaterialInstance(0))
            Material->SetVectorParameterValue(TEXT("Color"),Shape.Color);
    }
}

AClansRangeObject::AClansRangeObject()
{
    bReplicates = true;
    SetReplicateMovement(true);
    PrimaryActorTick.bCanEverTick = true;
    Surface = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Surface"));
    SetRootComponent(Surface);
    Surface->SetMobility(EComponentMobility::Movable);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    Surface->SetStaticMesh(Cube.Object);
    Surface->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Surface->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
    Label = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Label"));
    Label->SetupAttachment(Surface);
    Label->SetAbsolute(false,false,true);
    Label->SetHorizontalAlignment(EHTA_Center);
    Label->SetWorldSize(24);
    Label->SetRelativeRotation(FRotator(0,180,0));
    Label->SetRelativeLocation(FVector(-52,0,56));
}

void AClansRangeObject::BeginPlay()
{
    Super::BeginPlay();
    Origin = GetActorLocation();
    SetActorTickEnabled(HasAuthority() && Kind == EClansRangeKind::Moving);
    if (GetNetMode()==NM_DedicatedServer) return;
    if (auto* Material = Surface->CreateDynamicMaterialInstance(0,LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"))))
    {
        const FLinearColor Color = Kind == EClansRangeKind::Barrier ? FLinearColor(0.18f,0.2f,0.22f)
            : Kind == EClansRangeKind::Target || Kind == EClansRangeKind::Moving
                ? FLinearColor(1.f,0.24f,0.04f) : FLinearColor(0.02f,0.55f,0.6f);
        Material->SetVectorParameterValue(TEXT("Base Color"),Color);
    }
    UpdateLabel();
}

void AClansRangeObject::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    SetActorLocation(Origin + FVector(0,300*FMath::Sin(GetWorld()->TimeSeconds),0));
}

float AClansRangeObject::TakeDamage(float Amount,const FDamageEvent& Event,AController* EventInstigator,AActor* Source)
{
    if (!HasAuthority() || (Kind != EClansRangeKind::Target && Kind != EClansRangeKind::Moving)) return 0;
    if (Amount <= 0 || !FMath::IsFinite(Amount)) return 0;
    ++Hits;
    Received += Amount;
    UpdateLabel();
    ForceNetUpdate();
    return Amount;
}

void AClansRangeObject::UpdateLabel()
{
    if (!IsValid(Label) || GetNetMode()==NM_DedicatedServer) return;
    FString Text;
    switch (Kind)
    {
    case EClansRangeKind::Target:
    case EClansRangeKind::Moving: Text = FString::Printf(TEXT("%d  /  %.0f HP"),Hits,Received); break;
    case EClansRangeKind::Supply: Text = TEXT("F   AMMO"); break;
    case EClansRangeKind::Swap: Text = TEXT("G   AR / SMG"); break;
    case EClansRangeKind::Repair: Text = TEXT("T   REPAIR"); break;
    default: break;
    }
    if (Kind==EClansRangeKind::Moving || Kind==EClansRangeKind::Target)
    {
        Label->SetWorldSize(38);
        Label->SetRelativeLocation(FVector(-54,0,29));
    }
    Label->SetText(FText::FromString(Text));
}

void AClansRangeObject::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AClansRangeObject,Kind);
    DOREPLIFETIME(AClansRangeObject,Hits);
    DOREPLIFETIME(AClansRangeObject,Received);
}

