#include "ClansLoot.h"
#if !UE_BUILD_SHIPPING
#include "ClansCharacter.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"

void UClansInventoryComponent::LootQA(float Delta)
{
    auto* P=Player();
    if (!P->HasAuthority() && !P->IsLocallyControlled()) return;
    if (Bag.Cells.Num()!=30) return;
    AClansLoot *Chip=nullptr,*Box=nullptr;
    for(TActorIterator<AClansLoot> It(GetWorld());It;++It)
    {
        if (It->Kind==TEXT("Chip")) Chip=*It;
        if (It->Kind==TEXT("Key")) Box=*It;
    }
    if (!Chip || !Box) return;
    Clock+=Delta;
    auto Report=[&](const TCHAR* Stage)
    {
        UE_LOG(LogTemp,Display,TEXT("C7_STATE %s %s %s %s %d %d %d"),Stage,*Epoch.ToString(),
            *Chip->Available.ToString(),*Box->Available.ToString(),Count(TEXT("Chip")),Count(TEXT("Key")),Vacant());
        for(const auto& X:Bag.Cells)
            if (X.Type==TEXT("Chip") || X.Type==TEXT("Key"))
                UE_LOG(LogTemp,Display,TEXT("C7_ITEM %s %s %s %s %d"),Stage,*Epoch.ToString(),*X.Type.ToString(),*X.Id.ToString(),X.Qty);
        for(const auto& X:Secure.Cells)
            if (X.Type==TEXT("Key")) UE_LOG(LogTemp,Error,TEXT("C7_KEY_IN_POCKET"));
    };
    if (P->HasAuthority())
    {
        const double SideOffset=P->GetActorLocation().Y> -300 ? 75 : -75;
        if (Phase==0 && Clock>1)
        {
            double Offset=75;
            for (TActorIterator<AClansCharacter> It(GetWorld());It;++It)
                if (*It!=P && It->Inventory->Phase>0) Offset=-75;
            P->SetActorLocation(FVector(-1570,-300+Offset,95),false,nullptr,ETeleportType::TeleportPhysics);
            while (Vacant()>=0 && Grant(Make(TEXT("Trade")))) {}
            Changed(TEXT("fixture-full"));
            Report(TEXT("START"));
            Phase=1;
        }
        if (Phase==1 && Chip->FullAttempts.Num()==2)
        {
            Report(TEXT("FULL"));
            Next=Clock+1;
            Phase=2;
        }
        if (Phase==2 && Clock>=Next)
        {
            for (int I:{28,29})
            {
                check(Bag.Cells[I].Type==TEXT("Trade"));
                Bag.Cells[I]=FClansCell();
            }
            Changed(TEXT("fixture-space"));
            Phase=3;
        }
        if (Phase==3 && Chip->Attempts.Num()==2)
        {
            P->SetActorLocation(FVector(-1570,300+SideOffset,95),false,nullptr,ETeleportType::TeleportPhysics);
            Phase=4;
        }
        if (Phase==4 && !Box->Available.IsValid())
        {
            Next=Clock+3;
            Phase=5;
        }
        if (Phase==5 && Clock>=Next) {Report(TEXT("END"));Phase=6;}
        return;
    }

    auto Input=[&](bool Down)
    {
        CastChecked<APlayerController>(P->GetController())->InputKey(FInputKeyEventArgs(nullptr,
            FInputDeviceId::CreateFromInternalId(0),EKeys::E,Down?IE_Pressed:IE_Released,
            Down?1.f:0.f,false,FPlatformTime::Cycles64()));
    };
    if (Phase==1 || Phase==3 || Phase==5) {Input(false);++Phase;return;}
    if (Phase==0 && Vacant()<0 && AClansLoot::Nearby(P)==Chip)
    {
        Report(TEXT("START")); Input(true); Phase=1;
    }
    else if (Phase==2 && Vacant()>=0 && Chip->Available.IsValid())
    {
        Report(TEXT("RACE")); Input(true); Phase=3;
    }
    else if (Phase==4 && !Chip->Available.IsValid() && AClansLoot::Nearby(P)==Box)
    {
        DragId=Box->Available;
        if (FParse::Param(FCommandLine::Get(),TEXT("C7Driver")))
        {
            Input(true); Phase=5;
        }
        else Phase=6;
    }
    else if (Phase==6 && !Box->Available.IsValid())
    {
        if (FParse::Param(FCommandLine::Get(),TEXT("C7Driver")))
        {
            if (Locate(DragId)<0 || Vacant(true)<0) return;
            Send(EClansTxn::Move,Locate(DragId),Vacant(true));
        }
        Next=Clock+2; Phase=7;
    }
    else if (Phase==7 && Clock>Next) {Report(TEXT("END"));Phase=8;}
}
#endif
