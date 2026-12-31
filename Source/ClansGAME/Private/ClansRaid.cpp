#include "ClansCharacter.h"
#include "ClansLoot.h"
#include "Engine/Canvas.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"

namespace TrainingExit
{
    FVector Exit(const AClansCharacter* P){ return P->IsSlice()?FVector(-15500,19300,12):FVector(-650,0,0); }
    constexpr double X=210,Y=430,Seconds=5;
    bool Contains(FVector At,FVector Center)
    {
        const FVector D=At-Center;
        return FMath::Abs(D.X)<=X && FMath::Abs(D.Y)<=Y && D.Z>=0 && D.Z<=200;
    }
}

void UClansInventoryComponent::StepRaid()
{
    auto* P=Player();
    if (!bReady || !P->HasAuthority() || Outcome.Id.IsValid() ||
        GetWorld()->GetSubsystem<UClansSessionStore>()->HighestRaid<RaidNumber) return;
    if (!TrainingExit::Contains(P->GetActorLocation(),TrainingExit::Exit(P)) || !P->Health->IsAlive() ||
        !P->GetController() || P->GetController()->GetPawn()!=P || Loss.IsValid())
    {
        if (ExitDeadline>0)
        {
            ExitDeadline=0;
            P->ForceNetUpdate();
            UE_LOG(LogTemp,Display,TEXT("C8_CANCEL %s"),*Epoch.ToString());
        }
        return;
    }
    const double Now=GetWorld()->GetTimeSeconds();
    if (ExitDeadline==0)
    {
        ExitDeadline=Now+TrainingExit::Seconds;
        P->ForceNetUpdate();
        UE_LOG(LogTemp,Display,TEXT("C8_START %s %.5f"),*Epoch.ToString(),Now);
        return;
    }
    if (Now<ExitDeadline || bWriting) return;
    TGuardValue<bool> Guard(bWriting,true);
    // The two training drops are non-stackable. Move only surviving, carried GUIDs.
    FClansBox ResultBox;
    ResultBox.Id=FGuid::NewGuid();
    ResultBox.Kind=EClansContainer::Extracted;
    ResultBox.Owner=Worn.Owner;
    ResultBox.Revision=Version+1;
    for (auto* Box:{&Bag,&Secure})
        for (auto& Cell:Box->Cells)
            if (!Cell.Empty() && Pickups.Contains(Cell.Id))
            {
                ResultBox.Cells.Add(MoveTemp(Cell));
                Cell=FClansCell();
            }
    Outcome=MoveTemp(ResultBox);
    Pickups.Reset();
    ExitDeadline=0;
    Changed(TEXT("extract"));
    UE_LOG(LogTemp,Display,TEXT("C8_DONE %s %.5f %s %d"),*Epoch.ToString(),Now,*Outcome.Id.ToString(),Outcome.Cells.Num());
}

void UClansInventoryComponent::DrawRaid(AClansHUD* H,UCanvas* Screen) const
{
    using namespace TrainingExit;
    const auto* P=Player();
    auto* PC=Cast<APlayerController>(P->GetController());
    const FVector Center=Exit(P);
    if (!PC || (!P->IsSlice() && !GetWorld()->GetMapName().EndsWith(TEXT("L_Training")) && !GetWorld()->GetMapName().EndsWith(TEXT("L_Miami500_Review")))) return;
    const float Mid=Screen->SizeX*.5f;
    const FLinearColor Mint(.13f,1,.62f), Ink(.007f,.022f,.036f,.94f), Gold(1,.72f,.14f);
    if (Outcome.Id.IsValid())
    {
        DrawHome(H,Screen);
        return;
    }
    auto Project=[PC](FVector Point,FVector2D& V)
    {
        return PC->ProjectWorldLocationToScreen(Point,V,true);
    };
    auto Marker=[&](FVector Point,const FString& Title,FLinearColor Tint,float Width)
    {
        FVector2D V;
        if (!Project(Point,V)) return;
        H->DrawRect(Ink,V.X-Width/2,V.Y-28,Width,30);
        H->DrawRect(Tint,V.X-Width/2,V.Y+2,Width,3);
        H->DrawText(Title,Tint,V.X-Width/2+10,V.Y-22,nullptr,1.06f);
        H->DrawLine(V.X,V.Y+5,V.X,V.Y+22,Tint,2);
    };
    // Subdivide the perimeter so the visible edges survive near-plane clipping.
    const FVector Corners[]={{-X,-Y,4},{X,-Y,4},{X,Y,4},{-X,Y,4}};
    for (int I=0;I<4;++I)
    {
        FVector2D A,B;
        const FVector Start=Center+Corners[I],StepVector=(Corners[(I+1)%4]-Corners[I])/16;
        for(int J=0;J<16;++J)
            if (Project(Start+StepVector*J,A) && Project(Start+StepVector*(J+1),B))
                H->DrawLine(A.X,A.Y,B.X,B.Y,Mint,4);
        if (Project(Start,A) && Project(Start+FVector(0,0,150),B))
            H->DrawLine(A.X,A.Y,B.X,B.Y,Mint,4);
    }
    // The E prompt already labels the nearest pickup.
    const auto* Prompt=P->Health->IsAlive() ? AClansLoot::Nearby(P) : nullptr;
    for (TActorIterator<AClansLoot> It(GetWorld());It;++It)
        if (It->Round==RaidNumber && It->Available.IsValid() && *It!=Prompt && FVector::Dist2D(P->GetActorLocation(),It->GetActorLocation())<3200)
            Marker(It->GetActorLocation()+FVector(0,0,85),It->Kind==TEXT("Key") ?
                TEXT("ЯЩИК  /  КЛЮЧ") : TEXT("ПЛАТА"),Gold,It->Kind==TEXT("Key")?148:88);
    if (ExitDeadline>0)
    {
        const auto* State=GetWorld()->GetGameState();
        const double Remaining=FMath::Clamp(ExitDeadline-(State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds()),0.,Seconds);
        const float Top=Screen->SizeY*.16f;
        H->DrawRect(Ink,Mid-152,Top,304,58);
        H->DrawText(FString::Printf(TEXT("ЭВАКУАЦИЯ    %.1f с"),Remaining),Mint,Mid-119,Top+14,nullptr,1.35f);
        H->DrawRect(Mint,Mid-152,Top+54,304*(1-Remaining/Seconds),4);
    }
    else
    {
        const double Meters=FVector::Dist2D(Center,P->GetActorLocation())/100.;
        Marker(Center+FVector(0,0,250),FString::Printf(TEXT("ВЫХОД   %.0f м"),Meters),Mint,146);
    }
}
