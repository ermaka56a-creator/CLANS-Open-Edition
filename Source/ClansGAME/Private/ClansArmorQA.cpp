#include "ClansCharacter.h"
#if !UE_BUILD_SHIPPING
#include "EngineUtils.h"
#include "Engine/NetDriver.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "UnrealClient.h"

void UClansArmor::Test(float Delta)
{
    static const bool View=FParse::Param(FCommandLine::Get(),TEXT("C5View"));
    static const bool Solo=FParse::Param(FCommandLine::Get(),TEXT("C5Solo"));
    static const bool Net=FParse::Param(FCommandLine::Get(),TEXT("C5Net"));
    static const bool Driver=FParse::Param(FCommandLine::Get(),TEXT("C5Driver"));
    if (!(View || Solo || Net)) return;
    auto* P=CastChecked<AClansCharacter>(GetOwner());
    if (!P->GetPlayerState()) return;
    auto Find=[&](EClansBench Kind,int Tier=0,bool Head=false)->AClansArmorBench*
    {
        for(TActorIterator<AClansArmorBench> It(GetWorld());It;++It)
        {
            if (It->Task!=Kind) continue;
            if (Kind!=EClansBench::Wear || (It->Offer && int(It->Offer->Tier)==Tier &&
                (It->Offer->Slot==EClansGearSlot::Helmet)==Head)) return *It;
        }
        return nullptr;
    };
    using B=EClansBench;
    auto& V=Gear.Vest;
    auto& H=Gear.Helmet;
    auto* HP=P->Health.Get();
    if (Net)
    {
        if (GetWorld()->GetGameState()->PlayerArray.Num()<2) return;
        Clock+=Delta;
        if (!Phase)
        {
#if DO_ENABLE_NET_TEST
            auto* ND=GetWorld()->GetNetDriver();
            if (!ND) return;
            auto Config=ND->PacketSimulationSettings;
            if (FParse::Param(FCommandLine::Get(),TEXT("C5Lag")))
            {
                Config.PktLag=100;
                Config.PktLoss=5;
                ND->SetPacketSimulationSettings(Config);
            }
            UE_LOG(LogTemp,Display,TEXT("C5_NET %d %d"),ND->PacketSimulationSettings.PktLag,ND->PacketSimulationSettings.PktLoss);
#endif
            if (P->HasAuthority())
            {
                Station(Find(B::Wear,4)); Station(Find(B::Wear,2,true)); Station(Find(B::Supply));
                P->Medicine->BeginUse(TEXT("Adrenaline"));
            }
            Phase=1;
        }
        if (!V.Spec || !H.Spec || V.Plates.Num()!=5) return;
        if (Driver && P->IsLocallyControlled() && Phase==1 && Clock>4 && P->Medicine->Active())
        {
            Use();
            Phase=2; Wake=Clock+.8f;
        }
        if (Driver && P->IsLocallyControlled() && Phase==2 && Clock>=Wake)
        {
            Install(); Request(EClansArmorOp::Install,Sent); Install();
            Phase=3;
        }
        if (P->HasAuthority() && Phase==1 && V.Plates[0].Guid.IsValid())
        {
            Station(Find(B::Body));
            Phase=2;
        }
        if (P->HasAuthority() && Phase==2 && Accepted>=3)
        {
            // Repeat a previously consumed transaction number after completion.
            Request_Implementation(EClansArmorOp::Install,2);
            Phase=3;
        }
        UE_LOG(LogTemp,Display,TEXT("C5_STATE %s %s %s %d %d %.2f %.2f %.2f %.2f %d %d %d %d"),
            *V.Guid.ToString(),*H.Guid.ToString(),*V.Plates[0].Guid.ToString(),P->Inventory->Count(TEXT("Plate")),Finish>0,
            V.Plates[0].Value,V.Value,H.Value,HP->HP,P->Medicine->Active(),P->IsLocallyControlled(),
            V.Plates.Num(),Accepted);
        return;
    }
    if (!P->IsLocallyControlled() || GetNetMode()!=NM_Standalone) return;
    Clock+=Delta;
    if (Clock<Wake) return;
    if (View)
    {
        if (Phase==0)
        {
            Station(Find(B::Wear,4)); Station(Find(B::Wear,2,true)); Station(Find(B::Supply)); Install();
            Wake=Clock+3.4f;
        }
        else if (Phase==1)
        {
            Station(Find(B::Body)); Install();
            Wake=Clock+1.4f;
        }
        else if (Phase==2)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("CLANS-v005.png"),true,false);
            Wake=Clock+3;
        }
        else FPlatformMisc::RequestExit(false);
        ++Phase;
        return;
    }
    auto Check=[](int N,bool Ok)
    {
        UE_LOG(LogTemp,Display,TEXT("C5_CASE %d %s"),N,Ok ? TEXT("PASS") : TEXT("FAIL"));
    };
    auto Damage=[&](float Amount)
    {
        UGameplayStatics::ApplyDamage(P,Amount,nullptr,nullptr,UDamageType::StaticClass());
    };
    Wake=Clock+.4f;
    switch(Phase++)
    {
    case 0:
    {
        Damage(20); Check(7,HP->HP==80); HP->Heal(100);
        bool Sizes=true;
        for(int I=0;I<5;++I)
        {
            Station(Find(B::Wear,I));
            Sizes &= V.Spec && V.Plates.Num()==I+1;
            if (!I) Check(1,V.Guid.IsValid() && V.Plates.Num()==1);
        }
        Check(3,Sizes);
        Check(2,V.Spec && V.Spec->Tier==EClansTier::Gold);
        if (!V.Spec || V.Plates.Num()!=5) return;
        Start(); Check(13,!Finish);
        Station(Find(B::Supply));
        Start(); const bool Started=Finish>0; Interrupt();
        Check(12,Started && !Finish && P->Inventory->Count(TEXT("Plate"))==Limit && !V.Plates[0].Spec);
        break;
    }
    case 1: case 2: case 3: case 4: case 5:
        if (!V.Spec || V.Plates.Num()!=5) {Phase=30;return;}
        if (Phase==3) Check(4,V.Plates[0].Guid.IsValid() && P->Inventory->Count(TEXT("Plate"))==Limit-1);
        Install(); Wake=Clock+3.3f; break;
    case 6:
    {
        Check(5,V.Available()<0 && P->Inventory->Count(TEXT("Plate"))==Limit-5);
        Install(); Check(6,!Finish && P->Inventory->Count(TEXT("Plate"))==Limit-5);
        Station(Find(B::Body));
        Check(8,HP->HP>80 && HP->HP<100 && V.Value<V.Spec->Capacity);
        Check(9,V.Plates[0].Value>0 && V.Plates[0].Value<25);
        HP->Heal(100); Start(); Wake=Clock+3.3f; break;
    }
    case 7:
    {
        Check(11,V.Plates[0].Value==25 && P->Inventory->Count(TEXT("Plate"))==Limit-6);
        Damage(50); Check(10,V.Plates[0].Value==0 && V.Plates[0].Guid.IsValid());
        HP->Heal(100);
        Station(Find(B::Wear,4,true));
        const float Old=V.Value;
        Station(Find(B::Head)); Check(14,H.Spec && H.Value<H.Spec->Capacity && Old==V.Value);
        if (!H.Spec) {Phase=30;return;}
        V.Resolve(10000); H.Resolve(10000);
        Check(15,V.Value==0 && H.Value==0 && V.Resolve(10)==10);
        Station(Find(B::Repair));
        Check(16,V.Value==V.Spec->Capacity && H.Value==H.Spec->Capacity && V.Plates[0].Value==0);
        const FGuid Id=V.Guid;
        Station(Find(B::Wear,4)); Station(Find(B::Wear,4));
        Check(24,Id==V.Guid && V.Plates[0].Value==0 && !P->Inventory->Bag.Cells.ContainsByPredicate([Id](const auto& X){return X.Id==Id;}));
        HP->Heal(100); P->Medicine->BeginUse(TEXT("Adrenaline")); Wake=Clock+2.6f;
        break;
    }
    case 8:
    {
        const float Old=V.Value;
        Damage(20);
        Check(17,P->Medicine->Active() && FMath::IsNearlyEqual(HP->HP,94.33f,.01f) && V.Value<Old);
        HP->DownSeconds=1; Damage(5000);
        Check(18,HP->Life==EClansLife::Downed);
        Wake=Clock+1.6f;
        break;
    }
    case 9:
        Release(); Release();
        Check(19,HP->Life==EClansLife::Dead && Transfers==1 && Gear.Transfer.IsValid());
        UE_LOG(LogTemp,Display,TEXT("C5_DONE"));
        break;
    default: break;
    }
}
#endif
