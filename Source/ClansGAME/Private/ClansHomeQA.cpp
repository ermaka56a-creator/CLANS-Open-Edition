#include "ClansCharacter.h"
#if !UE_BUILD_SHIPPING
#include "ClansLoot.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"

void UClansInventoryComponent::HomeQA(float Delta)
{
    auto* P=Player();
    if (Bag.Cells.Num()!=30 || !Epoch.IsValid()) return;
    Clock+=Delta;
    auto Report=[&](const TCHAR* Stage)
    {
        UE_LOG(LogTemp,Display,TEXT("C10_STATE %s %s %d %s %s %d %d %d"),Stage,*Epoch.ToString(),
            RaidNumber,*Home.Id.ToString(),*Outcome.Id.ToString(),Home.Cells.Num(),Count(TEXT("Chip")),Count(TEXT("Key")));
        for (const auto& X:Home.Cells)
            UE_LOG(LogTemp,Display,TEXT("C10_ITEM %s %s %d %s %s %d"),Stage,*Epoch.ToString(),RaidNumber,*X.Id.ToString(),*X.Type.ToString(),X.Qty);
    };
    if (P->HasAuthority())
    {
        UClansInventoryComponent* Other=nullptr;
        for (TActorIterator<AClansCharacter> It(GetWorld());It;++It)
            if (*It!=P && It->GetPlayerState() && It->Inventory->bReady) Other=It->Inventory;
        if (!Other) return;
        const bool First=Epoch.ToString()<Other->Epoch.ToString();
        auto Place=[&](double XPos)
        {
            P->SetActorLocation(FVector(XPos,First?-300:300,95),false,nullptr,ETeleportType::TeleportPhysics);
        };
        if (Phase==0 && Clock>1)
        {
            Place(-1570);
            Phase=1;
        }
        if (Phase==1 && Pickups.Num()==1)
        {
            if (RaidNumber==1 && First && Other->Pickups.Num()!=1) return;
            if (RaidNumber==1 && !First)
            {
                if (Other->RaidNumber<2) return;
                int Old=0,New=0;
                for (TActorIterator<AClansLoot> It(GetWorld());It;++It)
                {
                    if (It->Round==1 && It->Available.IsValid()) ++Old;
                    if (It->Round==2 && It->Available.IsValid()) ++New;
                }
                UE_LOG(LogTemp,Display,TEXT("C10_OVERLAP %d %d %d %d"),Old,New,Count(TEXT("Key")),Home.Cells.Num());
            }
            Place(-650);
            Phase=2;
        }
        if (Phase==2 && Outcome.Id.IsValid() && Home.Cells.Num()==RaidNumber)
        {
            Report(TEXT("BANK"));
            Phase=3;
        }
        if (Phase==3 && RaidNumber==2 && !Outcome.Id.IsValid())
        {
            UE_LOG(LogTemp,Display,TEXT("C10_SPAWN %s %.0f"),*Epoch.ToString(),P->GetActorLocation().X);
            Next=Clock+1;
            Phase=4;
        }
        if (Phase==4 && Clock>Next) {Place(-1570);Phase=1;}
        return;
    }
    if (!P->IsLocallyControlled() || Clock<Next) return;
    auto Press=[&](FKey Button,bool Down)
    {
        CastChecked<APlayerController>(P->GetController())->InputKey(FInputKeyEventArgs(nullptr,
            FInputDeviceId::CreateFromInternalId(0),Button,Down?IE_Pressed:IE_Released,
            Down?1.f:0.f,false,FPlatformTime::Cycles64()));
        Next=Clock+.18f;
    };
    switch(Phase)
    {
    case 0:
        if (auto* Site=AClansLoot::Nearby(P))
        {
            DragId=Site->Available;
            UE_LOG(LogTemp,Display,TEXT("C10_TARGET %s %d %s %s"),*Epoch.ToString(),RaidNumber,*DragId.ToString(),*Site->Kind.ToString());
            Press(EKeys::E,true);Phase=1;
        }
        break;
    case 1: Press(EKeys::E,false);Phase=2;break;
    case 2:
        if (Outcome.Cells.Num()==1 && Outcome.Cells[0].Id==DragId && Locate(DragId)<0)
        {
            Report(TEXT("ARRIVE"));
            Press(EKeys::Enter,true);Phase=3;
        }
        break;
    case 3: Press(EKeys::Enter,false);Phase=4;break;
    case 4:
        if (Outcome.Cells.Num()==1 && Outcome.Cells[0].Id==DragId)
        {
            Press(EKeys::U,true);Phase=5;
        }
        break;
    case 5: Press(EKeys::U,false);Phase=6;break;
    case 6:
        if (Home.Cells.Num()==RaidNumber && Home.Cells.Last().Id==DragId && Outcome.Cells.IsEmpty())
        {
            Press(EKeys::U,true);Phase=7;
        }
        break;
    case 7: Press(EKeys::U,false);Phase=8;break;
    case 8:
        Report(TEXT("BANK"));
        if (RaidNumber==1) {Press(EKeys::Enter,true);Phase=9;}
        else Phase=11;
        break;
    case 9: Press(EKeys::Enter,false); Phase=10;break;
    case 10: if (RaidNumber==2 && !Outcome.Id.IsValid()) Phase=0;break;
    default: break;
    }
}
#endif
