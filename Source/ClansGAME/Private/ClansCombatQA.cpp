#include "ClansCharacter.h"
#if !UE_BUILD_SHIPPING
#include "EngineUtils.h"
#include "Engine/NetDriver.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/DamageType.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "UnrealClient.h"

void UClansCombatComponent::TestStep(float Delta)
{
    static const bool Solo = FParse::Param(FCommandLine::Get(),TEXT("ClansCombatQA"));
    static const bool Screen = FParse::Param(FCommandLine::Get(),TEXT("ClansCombatView"));
    static const bool Driver = FParse::Param(FCommandLine::Get(),TEXT("ClansCombatDriver"));
    static const bool Network = Driver || FParse::Param(FCommandLine::Get(),TEXT("ClansCombatNet"));
    if (!(Solo || Screen || Network) || !User->GetPlayerState()) return;
    auto* Gear = User->Equipment.Get();
    if (Solo && Phase==10 && User->Health->Life==EClansLife::Dead)
    {
        ++Phase;
        UE_LOG(LogTemp,Display,TEXT("C4_CASE 14 PASS"));
        UE_LOG(LogTemp,Display,TEXT("C4_DONE"));
        return;
    }
    if (Gear->Items.Num()!=2 || !Gear->Items[0].Definition) return;
    auto& Main = Gear->Items[0];
    const auto* Def = Main.Definition.Get();
    using A = EClansAction;
    auto Send = [this](A Cmd){ InputAction(Cmd); };
    if (Network)
    {
        AClansCharacter* Other = nullptr;
        for (TActorIterator<AClansCharacter> It(GetWorld()); It; ++It)
            if (*It!=User && It->GetPlayerState() && It->Equipment->Items.Num()==2) Other=*It;
        if (!Other) return;
        Clock += Delta;
        if (Phase==0)
        {
#if DO_ENABLE_NET_TEST
            if (auto* Net = GetWorld()->GetNetDriver())
            {
                auto Settings = Net->PacketSimulationSettings;
                if (FParse::Param(FCommandLine::Get(),TEXT("ClansLag")))
                {
                    Settings.PktLag=100;
                    Settings.PktLoss=5;
                    Net->SetPacketSimulationSettings(Settings);
                }
                UE_LOG(LogTemp,Display,TEXT("C4_NET %d %d"), Net->PacketSimulationSettings.PktLag,Net->PacketSimulationSettings.PktLoss);
            }
#endif
            Phase=1;
        }
        if (Driver && User->IsLocallyControlled())
        {
            if (Phase==1 && Clock>1)
            {
                Send(A::Press); Send(A::Release); Send(A::Press); Send(A::Release);
                Send(A::Repair); Send(A::Swap);
                ++Phase;
            }
            else if (Phase==2 && Clock>2.5)
            {
                Send(A::Reload); Send(A::Press); Send(A::Release); Send(A::Reload);
                ++Phase;
            }
            else if (Phase==3 && Clock>5.5) { Send(A::Secondary); ++Phase; }
        }
        if (Clock>=SampleAt)
        {
            SampleAt=Clock+.25f;
            UE_LOG(LogTemp,Display,TEXT("C4_STATE %s %d %d %d %d %.2f %d %d %d"),
                *Main.InstanceId.ToString(),Main.Shots,Main.Loaded,Main.Reserve,Gear->Active,
                Main.Durability,ReloadEnd>0, Gear->Primary,User->IsLocallyControlled());
        }
        return;
    }
    if (GetNetMode()!=NM_Standalone || !User->IsLocallyControlled()) return;
    Clock+=Delta;
    if (Screen)
    {
        if (Clock>4 && !Phase)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("CLANS-v004.png"),true,false);
            ++Phase;
        }
        if (Clock>8) FPlatformMisc::RequestExit(false);
        return;
    }
    if (Clock<SampleAt) return;
    auto Check=[](int N,bool Ok)
    {
        UE_LOG(LogTemp,Display,TEXT("C4_CASE %d %s"),N,Ok ? TEXT("PASS") : TEXT("FAIL"));
    };
    auto Key=[this](bool Down)
    {
        CastChecked<APlayerController>(User->GetController())->InputKey(FInputKeyEventArgs(nullptr,
            FInputDeviceId::CreateFromInternalId(0),ShoulderKey,Down ? IE_Pressed : IE_Released,
            Down ? 1.f : 0.f,false,FPlatformTime::Cycles64()));
    };
    SampleAt=Clock+.65f;
    switch (Phase++)
    {
    case 0: break;
    case 1:
        Send(A::Press);
        Send(A::Release); Send(A::Press);
        Check(4,Main.Shots==1);
        break;
    case 2:
        Check(1,Main.Shots==1 && Main.Loaded==Def->MagazineSize-1);
        Check(15,Main.Durability==Def->MaxDurability-Def->Wear);
        Check(11,LastHit==1);
        Send(A::Release); Send(A::Aim); Key(true);
        break;
    case 3:
        Check(8,bAiming && AimAlpha>.9f && User->Arm->TargetArmLength<NormalLength);
        Check(9,bLeft && User->Arm->SocketOffset.Y<0);
        Key(false); Send(A::Relax);
        Send(A::Sight); Send(A::Stabilizer);
        {
            const bool Changed=Main.Installed.Num()==2 && Main.Stats(User->TestMods).SpreadFactor<1;
            Send(A::Sight); Send(A::Stabilizer);
            Check(17,Changed && Main.Installed.IsEmpty() && Main.Stats(User->TestMods).SpreadFactor==1);
        }
        Send(A::Mode); Send(A::Press);
        break;
    case 4:
        Send(A::Release);
        Check(2,Main.Shots>=3);
        Send(A::Reload);
        break;
    case 5:
    {
        const int Shots=Main.Shots;
        const bool Busy=ReloadEnd>0;
        Send(A::Press); Send(A::Release); Send(A::Cancel);
        Check(6,Busy && ReloadEnd==0 && Main.Shots==Shots && Main.Loaded+Shots==Def->MagazineSize && Main.Reserve==Def->TestReserve);
        Send(A::Reload);
        SampleAt=Clock+Def->ReloadTime+.3f;
        break;
    }
    case 6:
        Check(5,!ReloadEnd && Main.Loaded==Def->MagazineSize && Main.Reserve+Main.Shots==Def->TestReserve);
        Send(A::Secondary);
        break;
    case 7:
        Check(7,Gear->Active==1 && Gear->Current()==&Gear->Items[1]);
        Send(A::Primary);
        break;
    case 8:
    {
        const int Before=Main.Shots;
        Main.Loaded=0;
        Send(A::Press); Send(A::Release);
        Check(3,Main.Shots==Before && !Main.Loaded);
        Main.Loaded=2; Main.Durability=0;
        Send(A::Press); Send(A::Release);
        Check(16,Main.Shots==Before && Main.Loaded==2);
        Gear->RepairCurrent(50);
        auto* Wall=GetWorld()->SpawnActor<AClansRangeObject>(User->GetActorLocation()+FVector(34,0,45),FRotator::ZeroRotator);
        if (Wall)
        {
            Wall->Kind=EClansRangeKind::Barrier;
            Wall->SetActorScale3D(FVector(.1,2,2));
        }
        const int Previous=LastHit;
        Send(A::Press); Send(A::Release);
        Check(10,Wall && Main.Shots==Before+1 && LastHit==Previous);
        User->Medicine->BeginUse(TEXT("Adrenaline"));
        SampleAt=Clock+2.6f;
        break;
    }
    case 9:
        UGameplayStatics::ApplyDamage(User,40,nullptr,nullptr,UDamageType::StaticClass());
        Check(12,User->Health->HP<100 && User->Health->HP>0);
        Check(13,User->Medicine->Active() && FMath::IsNearlyEqual(User->Health->HP,64.f));
        User->Health->DownSeconds=1;
        UGameplayStatics::ApplyDamage(User,200,nullptr,nullptr,UDamageType::StaticClass());
        Check(14,User->Health->Life==EClansLife::Downed && !CanUse());
        SampleAt=Clock+1.6f;
        break;
    case 10:
        Check(14,User->Health->Life==EClansLife::Dead);
        UE_LOG(LogTemp,Display,TEXT("C4_DONE"));
        break;
    default: break;
    }
}
#endif
