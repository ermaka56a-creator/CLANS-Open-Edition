#include "ClansCharacter.h"
#include "ClansLoot.h"
#include "Engine/Canvas.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/PlayerController.h"

void UClansInventoryComponent::RefreshSites()
{
    if (!Player()->IsLocallyControlled()) return;
    for (TActorIterator<AClansLoot> It(GetWorld());It;++It) It->Refresh();
}

void UClansInventoryComponent::HomeAction(bool Start)
{
    if (Outcome.Id.IsValid()) ServerHome(Epoch,Outcome.Id,Start);
}

void UClansInventoryComponent::HomeDenied_Implementation(FGuid Receipt)
{
    if (Receipt==Outcome.Id) RetryUntil=GetWorld()->GetTimeSeconds()+2;
}

void UClansInventoryComponent::ServerHome_Implementation(FGuid Session,FGuid Receipt,bool Start)
{
    auto* P=Player();
    const double Now=GetWorld()->GetTimeSeconds();
    if (!P->HasAuthority() || !bReady || bWriting || Epoch!=Session || !Receipt.IsValid() ||
        !P->GetController() || P->GetController()->GetPawn()!=P || Now<NextHomeAction) return;
    NextHomeAction=Now+.15;
    auto Reject=[&]()
    {
        UE_LOG(LogTemp,Display,TEXT("C10_REJECT %s %s %d %d %d"),*Epoch.ToString(),*Receipt.ToString(),Start?1:0,Outcome.Cells.Num(),Home.Cells.Num());
        HomeDenied(Receipt);
    };
    if (Outcome.Id!=Receipt || Home.Owner!=Worn.Owner || Outcome.Owner!=Worn.Owner ||
        !P->Health->IsAlive() || Loss.IsValid() || Reservation.IsValid()) {Reject();return;}
    TGuardValue<bool> Guard(bWriting,true);
    if (!Start)
    {
        if (Outcome.Cells.IsEmpty()) {Reject();return;}
        auto Candidate=Snapshot();
        auto& From=Candidate.Outcome;
        auto& To=Candidate.Home;
        From.Revision=To.Revision=Version;
        for (int I=0;I<From.Cells.Num();++I)
        {
            const int Target=To.Cells.AddDefaulted();
            if (!StageTransfer(From,I,To,Target,0,Version)) {Reject();return;}
        }
        From.Cells.Reset();
        if (!ValidState(Candidate)) {Reject();return;}
        From.Revision=To.Revision=Version+1;
        Home=MoveTemp(To);
        Outcome=MoveTemp(From);
        Changed(TEXT("deposit"));
        UE_LOG(LogTemp,Display,TEXT("C10_STORE %s %s %s %d %d"),*Epoch.ToString(),*Receipt.ToString(),*Home.Id.ToString(),RaidNumber,Home.Cells.Num());
        return;
    }
    if (!Outcome.Cells.IsEmpty() || RaidNumber==MAX_int32 || !SpawnTrainingLoot(RaidNumber+1))
    {
        Reject();return;
    }
    for (TActorIterator<APlayerStart> It(GetWorld());It;++It)
    {
        if (!P->TeleportTo(It->GetActorLocation(),It->GetActorRotation())) continue;
        P->GetCharacterMovement()->StopMovementImmediately();
        P->GetController()->SetControlRotation(It->GetActorRotation());
        if (auto* PC=Cast<APlayerController>(P->GetController())) PC->ClientSetRotation(It->GetActorRotation());
        ++RaidNumber;
        Outcome=FClansBox();
        ExitDeadline=0;
        Pickups.Reset();
        RefreshSites();
        Changed(TEXT("new-raid"));
        UE_LOG(LogTemp,Display,TEXT("C10_START %s %d"),*Epoch.ToString(),RaidNumber);
        return;
    }
    Reject();
}

void UClansInventoryComponent::DrawHome(AClansHUD* H,UCanvas* Screen) const
{
    const FLinearColor Ink(.008f,.019f,.029f,.97f),Mint(.17f,1,.65f),Soft(.62f,.76f,.8f),Gold(1,.74f,.25f);
    const float L=Screen->SizeX*.5f-222,T=FMath::Max(20.f,Screen->SizeY*.5f-152);
    auto Label=[&](const FString& S,float Y,FLinearColor Color,float Scale=1.f)
    {
        H->DrawText(S,Color,L+26,T+Y,nullptr,Scale);
    };
    H->DrawRect(Ink,L,T,444,280);
    H->DrawRect(Mint,L,T,444,4);
    Label(FString::Printf(TEXT("ДОМА     /     РЕЙД %02d"),RaidNumber),20,Mint,1.5f);
    Label(TEXT("Эвакуация успешна"),53,Soft,1.12f);
    const bool Waiting=!Outcome.Cells.IsEmpty();
    FString Cargo;
    for (const auto& Item:Outcome.Cells)
        if (const auto* D=Def(Item.Type)) Cargo+=D->Title+TEXT("   ");
    Label(Waiting ? FString(TEXT("Вынесено: "))+Cargo : FString(TEXT("К переносу нет предметов")),84,Gold,1.1f);
    H->DrawRect(FLinearColor(.07f,.13f,.16f),L+26,T+119,392,1);
    Label(FString::Printf(TEXT("ЛИЧНЫЙ ЯЩИК     /     %d шт."),Home.Cells.Num()),136,Soft,1.05f);
    int Chips=0,Keys=0;
    for (const auto& X:Home.Cells)
    {
        if (X.Type==TEXT("Chip")) Chips+=X.Qty;
        if (X.Type==TEXT("Key")) Keys+=X.Qty;
    }
    Label(FString::Printf(TEXT("Плата   × %d          Ключ 04   × %d"),Chips,Keys),163,FLinearColor::White,1.2f);
    H->DrawRect(Mint,L+26,T+202,392,40);
    Label(Waiting ? TEXT("[ U ]    Положить всё в ящик") : TEXT("[ Enter ]    Начать новый рейд"),211,Ink,1.13f);
    Label(GetWorld()->GetTimeSeconds()<RetryUntil ? TEXT("Действие отклонено. Предметы сохранены.") :
        TEXT("Ящик доступен до конца сессии"),251,Soft);
}
