#include "ClansCharacter.h"
#if !UE_BUILD_SHIPPING
#include "ClansLoot.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"

void UClansInventoryComponent::RaidQA(float Delta)
{
    auto* P=Player();
    if (Bag.Cells.Num()!=30) return;
    Clock+=Delta;
    auto Report=[&](const TCHAR* Stage)
    {
        const auto* Item=Outcome.Cells.Num() ? &Outcome.Cells[0] : nullptr;
        UE_LOG(LogTemp,Display,TEXT("C8_STATE %s %s %s %s %s %d %d %d %d"),Stage,*Epoch.ToString(),
            *Outcome.Id.ToString(),Item?*Item->Id.ToString():TEXT("none"),Item?*Item->Type.ToString():TEXT("none"),
            Outcome.Cells.Num(),Count(TEXT("Chip")),Count(TEXT("Key")),Locate(DragId));
    };
    // Three connections under the isolated v006 test identity, one server world.
    static const bool Rejoin=FParse::Param(FCommandLine::Get(),TEXT("C9Rejoin"));
    if (Rejoin)
    {
        if (P->HasAuthority())
        {
            if (Phase==0)
            {
                const bool Fresh=Pickups.IsEmpty() && !Outcome.Id.IsValid();
                P->SetActorLocation(FVector(Fresh?-1570:-1120,-300,95),false,nullptr,ETeleportType::TeleportPhysics);
                Phase=1;
            }
            if (Phase==1 && Clock>2 && (!Pickups.IsEmpty() || Outcome.Id.IsValid()))
            {
                DragId=Pickups.Num()?Pickups[0]:Outcome.Cells.Num()?Outcome.Cells[0].Id:FGuid();
                Report(TEXT("READY"));
                P->SetActorLocation(FVector(-650,-300,95),false,nullptr,ETeleportType::TeleportPhysics);
                Phase=2;
            }
            if (Phase==2 && Clock>8)
            {
                Report(TEXT("FINAL"));
                Phase=3;
            }
            return;
        }
        if (!P->IsLocallyControlled()) return;
        const bool Initial=FParse::Param(FCommandLine::Get(),TEXT("C9Initial"));
        if (!Initial && Phase==0 && Clock>.5f)
        {
            Report(TEXT("RESTORED"));
            Phase=10;
        }
        if ((Initial && Phase==3 && ExitDeadline>0) || (!Initial && Phase==10 && Clock>9))
        {
            Report(TEXT("LEAVE"));
            UE_LOG(LogTemp,Display,TEXT("C9_SESSION %s %d"),*Bag.Id.ToString(),ExitDeadline>0?1:0);
            Phase=11;
            FPlatformMisc::RequestExit(false);
            return;
        }
        if (!Initial || Phase>3) return;
    }
    if (!P->HasAuthority())
    {
        if (!P->IsLocallyControlled()) return;
        auto Press=[&](bool Down)
        {
            CastChecked<APlayerController>(P->GetController())->InputKey(FInputKeyEventArgs(nullptr,
                FInputDeviceId::CreateFromInternalId(0),EKeys::E,Down?IE_Pressed:IE_Released,
                Down?1.f:0.f,false,FPlatformTime::Cycles64()));
        };
        if (Phase==0 && Clock>1)
        {
            if (auto* Site=AClansLoot::Nearby(P))
            {
                DragId=Site->Available;
                UE_LOG(LogTemp,Display,TEXT("C8_TARGET %s %s %s"),*Epoch.ToString(),*DragId.ToString(),*Site->Kind.ToString());
                Press(true);Phase=1;
            }
        }
        else if (Phase==1) {Press(false);Phase=2;}
        else if (Phase==2 && Locate(DragId)>=0) {Report(TEXT("GOT"));Phase=3;}
        else if (Phase==3 && ExitDeadline>0) {Report(TEXT("TIMER"));Phase=4;}
        else if (Phase==4 && !Outcome.Id.IsValid() && ExitDeadline==0 && Locate(DragId)>=0)
        {
            Report(TEXT("CANCEL"));Phase=3;
        }
        else if (Phase==4 && Outcome.Id.IsValid() && Locate(DragId)<0)
        {
            Report(TEXT("DONE"));Next=Clock+7;Phase=5;
        }
        else if (Phase==5 && Clock>=Next) {Report(TEXT("END"));Phase=6;}
        return;
    }

    UClansInventoryComponent* Other=nullptr;
    for(TActorIterator<AClansCharacter> It(GetWorld());It;++It)
        if (*It!=P && It->GetPlayerState() && It->Inventory->bReady) Other=It->Inventory;
    if (!Other) return;
    const bool First=Epoch.ToString()<Other->Epoch.ToString();
    auto Place=[&](double XPos)
    {
        P->SetActorLocation(FVector(XPos,First?-300:300,95),false,nullptr,ETeleportType::TeleportPhysics);
    };
    if (Phase==0) {Place(-1570);Phase=1;}
    if (Phase==1 && Pickups.Num()==1)
    {
        DragId=Pickups[0]; Report(TEXT("GOT")); Next=Clock+1;Phase=2;
    }
    if (Phase==2 && Other->Phase>=2 && Clock>=Next && (First || Other->Outcome.Id.IsValid()))
    {
        if (!First) Report(TEXT("WAIT"));
        Place(-650);Next=Clock+2;Phase=3;
    }
    if (Phase==3 && Clock>=Next)
    {
        Place(-1120);Next=Clock+1;Phase=4;
    }
    if (Phase==4 && Clock>=Next)
    {
        Report(TEXT("CANCEL"));Place(-650);Phase=5;
    }
    if (Phase==5 && Outcome.Id.IsValid())
    {
        Report(TEXT("DONE"));Place(-1120);Next=Clock+.65f;Phase=6;
    }
    if (Phase==6 && Clock>=Next)
    {
        Place(-650);Next=Clock+5.6f;Phase=7;
    }
    if (Phase==7 && Clock>=Next)
    {
        Report(TEXT("END"));Phase=8;
    }
}
#endif

#if !UE_BUILD_SHIPPING
// Optional standalone walkthrough. One Up tap holds real forward input for a short stride.
void UClansInventoryComponent::WalkQA(float Delta)
{
    if (GetNetMode()!=NM_Standalone || !Player()->IsLocallyControlled()) return;
    auto* PC=Cast<APlayerController>(Player()->GetController());
    if (!PC) return;
    Clock+=Delta;
    const bool Press=Phase==0 && PC->WasInputKeyJustPressed(EKeys::Up);
    if (!Press && (Phase==0 || Clock<Next)) return;
    PC->InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),EKeys::W,
        Press?IE_Pressed:IE_Released,Press?1.f:0.f,false,FPlatformTime::Cycles64()));
    Phase=Press?1:0;
    Next=Clock+1.68f;
}
#endif
