#include "MiamiReview.h"
#include "ClansCharacter.h"
#include "ClansLoot.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"
#include "RenderTimer.h"
#include "DynamicRHI.h"

void AMiamiReview::CheckRoute()
{
    auto* W=GetWorld();
    FCollisionQueryParams Params;
    Params.AddIgnoredActor(W->GetFirstPlayerController()->GetPawn());
    auto Hit=[&](FVector A,FVector B)
    {
        return W->LineTraceTestByChannel(A,B,ECC_Visibility,Params);
    };
    bool Border=true;
    for(int I:{-1,1})
    {
        Border&=Hit({I*24800.,0,130},{I*25200.,0,130}) && Hit({0,I*24800.,130},{0,I*25200.,130});
        Border&=Hit({I*24900.,0,100},{I*24900.,0,-90}) && !Hit({I*25100.,0,100},{I*25100.,0,-90});
    }
    const bool Clear=!W->SweepTestByChannel({-7000,0,100},{-650,0,100},FQuat::Identity,ECC_Visibility,
        FCollisionShape::MakeCapsule(42,94),Params);
    UE_LOG(LogTemp,Display,TEXT("M500 BORDER %d AXES_CM 50000 50000 CLEAR %d WALL %d"),Border?1:0,Clear?1:0,
        Hit({-4200,615,155},{-3700,615,155})?1:0);
}

void AMiamiReview::ReviewTest(float Dt)
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    auto* P=PC?Cast<AClansCharacter>(PC->GetPawn()):nullptr;
    if(!P || !P->Inventory->Epoch.IsValid()) return;
    auto* I=P->Inventory.Get();
    Clock+=Dt;
    const auto X=P->GetActorLocation().X;
    static double Cpu=0,Render=0,Gpu=0,Wall=0;
    static int Samples=0;
    if ((Phase==21 || Phase==24 || Phase==34) && Dt<.15f)
    {
        Cpu+=FPlatformTime::ToMilliseconds(GGameThreadTime);
        Render+=FPlatformTime::ToMilliseconds(GRenderThreadTime);
        Gpu+=FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
        Wall+=Dt*1000.;
        ++Samples;
    }
    if (Phase==21 || Phase==24 || Phase==34)
    {
        static float LastTrace=0;
        if(Clock>LastTrace+3) {UE_LOG(LogTemp,Display,TEXT("M500 WALK %d %s"),Phase,*P->GetActorLocation().ToString());LastTrace=Clock;}
    }
    if(Clock>100)
    {
        UE_LOG(LogTemp,Error,TEXT("M500 timed out phase %d at %.1f"),Phase,X);
        FPlatformMisc::RequestExit(false);
        return;
    }
    if(Clock<Next || FScreenshotRequest::IsScreenshotRequested()) return;
    auto Input=[&](FKey Key,bool Down)
    {
        PC->InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),Key,
            Down ? IE_Pressed : IE_Released,Down?1.f:0.f,false,FPlatformTime::Cycles64()));
    };
    auto Shot=[](const TCHAR* Name)
    {
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Screenshots/Windows/")+Name+TEXT(".png"),false,false);
    };
    static int Before=0,Ver=0;
    static FGuid Drop,Home,Main;
    static double Time=0;
    float Wait=.22f;
    switch(Phase)
    {
        case 0: CheckRoute(); Wait=5;break;
        case 1: Shot(TEXT("01_Street"));Before=I->Count(TEXT("Chip"));Home=I->Home.Id;Ver=I->Version;Main=I->At(I->Main)->Id;break;
        case 2: Input(EKeys::O,true);break;
        case 3: Input(EKeys::O,false);Wait=2;break;
        case 4: Shot(TEXT("02_Plan"));break;
        case 5: Input(EKeys::O,true);break;
        case 6: Input(EKeys::O,false);break;
        case 7: Input(EKeys::I,true);break;
        case 8: Input(EKeys::I,false);Wait=2;break;
        case 9: Shot(TEXT("03_Compare"));break;
        case 10: case 12: case 14: Input(EKeys::Y,true);break;
        case 11: case 13: case 15: Input(EKeys::Y,false);break;
        case 16: Input(EKeys::P,true);break;
        case 17: Input(EKeys::P,false);Wait=1;break;
        case 18: Shot(TEXT("04_Standard"));
            UE_LOG(LogTemp,Display,TEXT("M500 COSMETIC_ONLY %d MESHES %d"),I->Home.Id==Home && I->Version==Ver && I->At(I->Main)->Id==Main && StyleIndex==0?1:0,Exhibits.Num());
            Input(EKeys::I,true);break;
        case 19: Input(EKeys::I,false);break;
        case 20: Input(EKeys::W,true);break;
        case 21: if(X < -3470) return; Input(EKeys::W,false); Wait=1.2;break;
        case 22: Shot(TEXT("05_Warehouse"));break;
        case 23: Input(EKeys::W,true);break;
        case 24:
            if(X < -2710) return;
            Input(EKeys::W,false);Wait=.6;break;
        case 25:
            if (auto* Site=AClansLoot::Nearby(P)) Drop=Site->Available;
            Input(EKeys::E,true); break;
        case 26: Input(EKeys::E,false);Wait=.5;break;
        case 27: Input(EKeys::E,true);break;
        case 28: Input(EKeys::E,false);Time=GetWorld()->GetTimeSeconds();Input(EKeys::Tab,true);break;
        case 29: Input(EKeys::Tab,false);Wait=1.65f;break;
        case 30:
            UE_LOG(LogTemp,Display,TEXT("M500 E_ONCE %d TAB_LIVE %d x=%.0f"),Drop.IsValid() && I->Locate(Drop)>=0 && I->Count(TEXT("Chip"))==Before+1?1:0,
                I->bOpen && GetWorld()->GetTimeSeconds()>Time+1?1:0,X);
            Shot(TEXT("06_Tab"));break;
        case 31: Input(EKeys::Tab,true);break;
        case 32: Input(EKeys::Tab,false);break;
        case 33: Input(EKeys::W,true);break;
        case 34: if(X < -725) return; Input(EKeys::W,false);Wait=1.1;break;
        case 35: Shot(TEXT("07_Exit"));break;
        case 36:
            if(!I->Outcome.Id.IsValid()) return;
            Shot(TEXT("08_Result"));
            UE_LOG(LogTemp,Display,TEXT("M500 COMPLETE %d samples %d GAME %.2f RENDER %.2f GPU %.2f FRAME %.2f"),I->Outcome.Cells.Num()==1 && I->Outcome.Cells[0].Id==Drop?1:0,
                Samples,Cpu/FMath::Max(1,Samples),Render/FMath::Max(1,Samples),Gpu/FMath::Max(1,Samples),Wall/FMath::Max(1,Samples));
            Wait=2;break;
        default: FPlatformMisc::RequestExit(false);break;
    }
    Next=Clock+Wait; ++Phase;
}
