#include "ClansLoot.h"
#include "GameFramework/PlayerController.h"
#include "ClansCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

AClansLoot::AClansLoot()
{
    bReplicates=true;
    auto* Body=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
    SetRootComponent(Body);
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    Body->SetStaticMesh(Cube.Object);
}

void AClansLoot::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AClansLoot,Round);
    DOREPLIFETIME(AClansLoot,Kind);
    DOREPLIFETIME(AClansLoot,Available);
}

bool AClansLoot::IsNetRelevantFor(const AActor* RealViewer,const AActor* ViewTarget,const FVector& SrcLocation) const
{
    const auto* P=Cast<AClansCharacter>(ViewTarget);
    return P && P->Inventory->RaidNumber==Round && Super::IsNetRelevantFor(RealViewer,ViewTarget,SrcLocation);
}

void AClansLoot::Refresh()
{
    const bool Box=Kind==TEXT("Key");
    SetActorScale3D(Box ? FVector(.72,.94,.64) : FVector(.42,.32,.08));
    const auto* PC=GetWorld()->GetFirstPlayerController();
    const auto* P=PC ? Cast<AClansCharacter>(PC->GetPawn()) : nullptr;
    GetRootComponent()->SetVisibility((P ? P->Inventory->RaidNumber==Round : Round==1) && (Box || Available.IsValid()));
}

AClansLoot* AClansLoot::Nearby(const AClansCharacter* P)
{
    AClansLoot* Best=nullptr;
    double Limit=210.*210.;
    for(TActorIterator<AClansLoot> It(P->GetWorld());It;++It)
    {
        if (It->Round!=P->Inventory->RaidNumber || !It->Available.IsValid()) continue;
        const double D=FVector::DistSquared(P->GetActorLocation(),It->GetActorLocation());
        if (D>Limit) continue;
        FCollisionQueryParams Params;
        Params.AddIgnoredActor(P);
        if (P->GetWorld()->LineTraceTestByChannel(P->GetActorLocation(),It->GetActorLocation(),
            ECC_Visibility,Params)) continue;
        Best=*It;
        Limit=D;
    }
    return Best;
}

bool UClansInventoryComponent::SpawnTrainingLoot(int32 Round)
{
#if !UE_BUILD_SHIPPING
    auto* World=GetWorld();
    const bool Miami=World->GetMapName().EndsWith(TEXT("L_Miami500_Review"));
    const bool Slice=Player()->IsSlice();
    if (!Slice && !Miami && !World->GetMapName().EndsWith(TEXT("L_Training"))) return false;
    auto* Store=World->GetSubsystem<UClansSessionStore>();
    if (Round<=Store->HighestRaid) return true;
    if (Round!=Store->HighestRaid+1) return false;
    TArray<AClansLoot*> Created;
    for(bool Box:{false,true})
    {
        auto Cell=Make(Box ? TEXT("Key") : TEXT("Chip"));
        if (Cell.Empty()) break;
        const FVector Point=Slice ? FVector(-15000,Box?-14600:-15000,Box?35:7) : FVector(Miami?-2600:-1470,Miami?(Box?474:0):(Box?300:-300),Box?32:4);
        if (auto* Site=World->SpawnActor<AClansLoot>(Point,FRotator::ZeroRotator))
        {
            Created.Add(Site);
            Site->Round=Round;
            Site->Item=Cell;
            Site->Kind=Cell.Type;
            Site->Available=Cell.Id;
            Site->Refresh();
        }
    }
    if (Created.Num()==2) {Store->HighestRaid=Round;return true;}
    for (auto* Site:Created) Site->Destroy();
#endif
    return false;
}

void UClansInventoryComponent::TryLoot(FGuid Requested)
{
    auto* P=Player();
    if (Outcome.Id.IsValid() || !Requested.IsValid() || !P->HasAuthority() || !bReady || bWriting ||
        !P->GetController() || P->GetController()->GetPawn()!=P || !P->Health->IsAlive() ||
        Loss.IsValid() || P->IsAssisting() || P->Combat->IsBusy() || Reservation.IsValid() ||
        P->Armor->Finish || !P->Medicine->CurrentItem.IsNone() || Bag.Owner!=Worn.Owner) return;
    auto* Site=AClansLoot::Nearby(P);
    const bool Match=Site && Site->Available==Requested && Site->Item.Id==Requested;
    TGuardValue<bool> Guard(bWriting,true);
    const bool Full=Vacant()<0;
    // Game thread, no callbacks between Grant and clearing the world slot.
    const bool Taken=Match && Grant(Site->Item);
    if (Taken)
    {
        Pickups.Add(Requested);
        Site->Item=FClansCell();
        Site->Available.Invalidate();
        Site->Refresh();
        Site->ForceNetUpdate();
        Changed(TEXT("pickup"));
    }
#if !UE_BUILD_SHIPPING
    if (FParse::Param(FCommandLine::Get(),TEXT("C7Loot")))
    {
        UE_LOG(LogTemp,Display,TEXT("C7_E %s %s %s %.4f"),*Epoch.ToString(),*Requested.ToString(),
            Taken?TEXT("OK"):Match && Full?TEXT("FULL"):TEXT("STALE"),GetWorld()->GetTimeSeconds());
        for(TActorIterator<AClansLoot> It(GetWorld());It;++It)
            if (It->Kind==TEXT("Chip"))
            {
                if (Match && Full) It->FullAttempts.Add(Epoch);
                else It->Attempts.Add(Epoch);
            }
    }
#endif
}
