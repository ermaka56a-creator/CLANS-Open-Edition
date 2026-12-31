#include "ClansCharacter.h"
#include "ClansLoot.h"
#include "EngineUtils.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Canvas.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PointLight.h"
#include "Camera/CameraComponent.h"
#include "Camera/CameraActor.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Misc/ConfigCacheIni.h"

#include "Components/SkeletalMeshComponent.h"
namespace Slice
{
    // Use bone-local offsets so that the jacket and armbands follow the existing animation.
    void Outfit(USkeletalMeshComponent* Mesh)
    {
        auto Add=[&](FName Bone,FVector Offset,FVector Scale,const TCHAR* Color)
        {
            if(!Mesh->DoesSocketExist(Bone))return;
            auto* Cloth=NewObject<UStaticMeshComponent>(Mesh->GetOwner());
            Cloth->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Cloth->SetupAttachment(Mesh,Bone);
            Cloth->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
            Cloth->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,*(FString(TEXT("/Game/CLANS/Review/MI_Slice_"))+Color+TEXT(".MI_Slice_")+Color)));
            Cloth->SetRelativeScale3D(Scale);
            Cloth->SetRelativeLocation(Offset);
            Cloth->RegisterComponent();
        };
        Add(TEXT("spine_03"),FVector::ZeroVector,{.41,.4,.36},TEXT("1a3039"));
        for(const TCHAR* Bone:{TEXT("upperarm_l"),TEXT("upperarm_r")})
        {
            const float Sign=FCString::Strcmp(Bone,TEXT("upperarm_l"))==0?1.f:-1.f;
            Add(FName(Bone),{Sign*8,0,0},{.29,.19,.19},TEXT("197776"));
            Add(Bone,{Sign*14,0,0},{.059,.185,.185},TEXT("eca633"));
        }
    }

    // Follow the centreline through the doors, without gating extraction on waypoints.
    FVector Guide(FVector Loc,bool Carrying,FString& Label)
    {
        static const FVector2D Route[]={{7,0},{-46,0},{-46,-190},{-188,-190},{-188,-150},{-150,-150},
            {-150,-141},{-128,-141},{-128,-75},{-46,-75},{-46,75},{109,75},{109,139},{165,139},
            {165,163},{112,163},{112,193},{90,193},{90,95},{-36,95},{-36,140},{17,140},{42,140},
            {42,169},{42,193},{-155,193}};
        const int32 Last=Carrying?int32(UE_ARRAY_COUNT(Route))-1:5;
        int32 Index=Last;
        double Best=MAX_dbl;
        const FVector2D At(Loc.X*.01,Loc.Y*.01);
        for(int32 I=Carrying?6:1;I<=Last;++I)
        {
            const FVector2D A=Route[I-1],Line=Route[I]-A;
            const double T=FMath::Clamp(FVector2D::DotProduct(At-A,Line)/Line.SizeSquared(),0.,1.);
            const double D=(At-A-Line*T).SizeSquared();
            if(D<Best){Best=D;Index=I;}
        }
        if(Index<Last && (Route[Index]-At).Size()<2.3)++Index;
        Label=Index<=5?TEXT("01  Мотель"):Index<=16?TEXT("03  Склад"):Index<=23?TEXT("04  Паркинг"):TEXT("05  Павильон");
        return FVector(Route[Index]*100,0);
    }
}

namespace Slice
{
    bool Flag(const TCHAR* Name){return FParse::Param(FCommandLine::Get(),Name);}
    FString Root()
    {
        const bool QA=Flag(TEXT("CoastSprintQA")) || Flag(TEXT("CoastOverview")) || Flag(TEXT("SliceQA")) || Flag(TEXT("SliceRestore")) || Flag(TEXT("SliceLoss"));
        return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/(QA?TEXT("SliceTest"):TEXT("Miami500")));
    }
    FString Slot(){return Root()/TEXT("Extraction.bin");}
}

bool AClansCharacter::IsSlice() const
{
    return GetNetMode()==NM_Standalone && (GetWorld()->GetMapName().EndsWith(TEXT("L_Miami500_Playtest")) || (GetWorld()->GetMapName().EndsWith(TEXT("L_Miami500_Art")) || GetWorld()->GetMapName().EndsWith(TEXT("L_Miami500_Coast"))));
}

// A completed raid is the only checkpoint. Reuse validation and the session codec.
void UClansInventoryComponent::SaveSlice()
{
    auto* Store=GetWorld()->GetSubsystem<UClansSessionStore>();
    const FString File=Slice::Slot(), Temp=File+TEXT(".tmp");
    IFileManager::Get().MakeDirectory(*Slice::Root(),true);
    if (!Store->Save(Key,Snapshot()) || !FFileHelper::SaveArrayToFile(Store->Records.FindChecked(Key),*Temp) ||
        !IFileManager::Get().Move(*File,*Temp,true))
    {
        UE_LOG(LogTemp,Error,TEXT("SLICE_SAVE_FAILED"));
        return;
    }
    UE_LOG(LogTemp,Display,TEXT("SLICE_SAVE %s loot=%d home=%d"),*Outcome.Id.ToString(),Outcome.Cells.Num(),Home.Cells.Num());
}

bool UClansInventoryComponent::RestoreSlice()
{
    if (Slice::Flag(TEXT("SliceQA")) || Slice::Flag(TEXT("SliceLoss")) || !FPaths::FileExists(Slice::Slot())) return false;
    auto* Store=GetWorld()->GetSubsystem<UClansSessionStore>();
    FClansLedgerState Data;
    if (IFileManager::Get().FileSize(*Slice::Slot())>1024*1024 ||
        !FFileHelper::LoadFileToArray(Store->Records.FindOrAdd(Key),*Slice::Slot()) ||
        !Store->Restore(Key,Data) || !Data.Outcome.Id.IsValid() || Data.RaidNumber<1 || !Load(Data))
    {
        UE_LOG(LogTemp,Error,TEXT("SLICE_RESTORE_FAILED"));
        return true;
    }
    Store->HighestRaid=RaidNumber;
    UE_LOG(LogTemp,Display,TEXT("SLICE_RESTORE %s loot=%d home=%d"),*Outcome.Id.ToString(),Outcome.Cells.Num(),Home.Cells.Num());
    return true;
}

void AClansCharacter::SliceLight()
{
    const bool Art=(GetWorld()->GetMapName().EndsWith(TEXT("L_Miami500_Art")) || GetWorld()->GetMapName().EndsWith(TEXT("L_Miami500_Coast")));
    for(TActorIterator<ADirectionalLight> It(GetWorld());It;++It)
    {
        auto* Sun=CastChecked<UDirectionalLightComponent>(It->GetLightComponent());
        Sun->SetIntensity(Art?(bEvening?1.8f:7.f):bEvening?1.1f:6.f);
        Sun->SetWorldRotation(FRotator(bEvening?-5:-28,48,0));
        Sun->SetLightColor(bEvening?FLinearColor(1,.49f,.28f):FLinearColor(1,.79f,.60f));
    }
    for(TActorIterator<APointLight> It(GetWorld());It;++It)
    {
        const auto Pos=It->GetActorLocation();
        if (!Art && Pos.X < -13000 && Pos.Y < -11000)
            It->GetLightComponent()->SetIntensity(Pos.X < -16500 ? 410.f : 1250.f);
    }
    for(TActorIterator<AActor> It(GetWorld());It;++It)
        if(It->ActorHasTag(TEXT("AfterRain"))) It->SetActorHiddenInGame(!bWet);
}

void AClansCharacter::SliceHUD(AClansHUD* H,UCanvas* Screen) const
{
    if(Inventory->Outcome.Id.IsValid()) return;
    FString Line;
    if (bMenu)
        Line=FString::Printf(TEXT("I  Инверсия %s   •   O  Громкость %.0f%%   •   P  Подбор %s"),bInvert?TEXT("да"):TEXT("нет"),SliceVolume*100,bAlternate?TEXT("Y"):TEXT("E"));
    else if (bDriving) Line=TEXT("W/S  Ход     A/D  Поворот     M  Выйти");
    else if(SliceCar.IsValid() && FVector::Dist(GetActorLocation(),SliceCar->GetActorLocation())<350)
        Line=TEXT("M   Сесть за руль");
    else
    {
        const FVector Loc=GetActorLocation();
        const bool Chip=Inventory->Count(TEXT("Chip"))>0;
        FString NextPoint;
        const FVector Goal=Slice::Guide(Loc,Chip,NextPoint);
        const float Angle=FRotator::NormalizeAxis((Goal-Loc).Rotation().Yaw-GetControlRotation().Yaw);
        Line=FString::Printf(TEXT("%s   %.0f м    %s    |    , день / вечер     . покрытие"),*NextPoint,FVector::Dist2D(Goal,Loc)/100,
            FMath::Abs(Angle)<12?TEXT("вперёд"):Angle>0?TEXT("вправо"):TEXT("влево"));
    }
    H->DrawRect(FLinearColor(.01f,.025f,.04f,.86f),Screen->SizeX*.5f-238,8,476,30);
    if(Stamina->MiamiInspection())
        H->DrawText(TEXT("ОСМОТР  /  МАЙАМИ     •     Выносливость MAX"),FLinearColor(.8f,1,.82f),28,48,nullptr,1.f);
    H->DrawText(Line,FLinearColor(.75f,1,.95f),Screen->SizeX*.5f-226,16,nullptr,1.f);
}
#include "AudioDevice.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"

namespace Slice
{
    AActor* Car(UWorld* W)
    {
        auto* A=W->SpawnActor<AActor>();
        auto* Body=NewObject<UBoxComponent>(A);
        A->SetRootComponent(Body);
        Body->InitBoxExtent(FVector(205,94,58));
        Body->SetCollisionProfileName(TEXT("BlockAllDynamic"));
        Body->SetCollisionResponseToChannel(ECC_Camera,ECR_Ignore);
        Body->RegisterComponent();
        A->SetActorLocation(FVector(1800,14250,-282));
        auto Part=[&](FVector Pos,FVector Scale,const TCHAR* Color,bool Wheel=false)
        {
            auto* C=NewObject<UStaticMeshComponent>(A);
            C->SetupAttachment(Body);
            C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,Wheel?TEXT("/Engine/BasicShapes/Cylinder.Cylinder"):TEXT("/Engine/BasicShapes/Cube.Cube")));
            C->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,*(FString(TEXT("/Game/CLANS/Review/MI_Slice_"))+Color+TEXT(".MI_Slice_")+Color)));
            C->SetRelativeLocation(Pos);
            C->SetRelativeScale3D(Scale);
            if(Wheel) C->SetRelativeRotation(FRotator(0,0,90));
            C->RegisterComponent();
        };
        Part({0,0,-13},{4.1,1.88,.68},TEXT("d46b57"));
        Part({-20,0,46},{2.36,1.7,.54},TEXT("223d48"));
        Part({-20,0,75},{2.45,1.76,.08},TEXT("efe8d8"));
        for(int S:{-1,1})
        {
            for(int E:{-1,1}) Part({E*135.,S*91.,-43},{.7,.7,.21},TEXT("1a3039"),true);
            Part({206,S*64.,2},{.05,.42,.18},TEXT("ffe69d"));
            Part({-206,S*64.,2},{.05,.5,.18},TEXT("ed7327"));
            Part({-20,S*85.,46},{.1,.05,.54},TEXT("d46b57"));
        }
        return A;
    }
}

void AClansCharacter::SliceRide()
{
    auto* Car=SliceCar.Get();
    if (!Car || IsMenuOpen() || !Health->IsAlive() || Inventory->Outcome.Id.IsValid()) return;
    if (!bDriving)
    {
        if (FVector::Dist(GetActorLocation(),Car->GetActorLocation())>350 || !GetCharacterMovement()->IsMovingOnGround()) return;
        GetCharacterMovement()->DisableMovement();
        SetActorEnableCollision(false);
        GetMesh()->SetHiddenInGame(true,true);
        Arm->TargetArmLength+=220;
        bDriving=true;
    }
    else
    {
        for(int Sign:{-1,1})
        {
            FVector Spot=Car->GetActorLocation()+Car->GetActorRightVector()*(Sign*170.)+FVector(0,0,22);
            if(GetWorld()->OverlapBlockingTestByChannel(Spot,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(42,94))) continue;
            FHitResult Floor;
            if(!GetWorld()->LineTraceSingleByChannel(Floor,Spot,Spot-FVector(0,0,145),ECC_Visibility)) continue;
            SetActorLocation(Spot);
            SetActorEnableCollision(true);
            GetMesh()->SetHiddenInGame(false,true);
            GetCharacterMovement()->SetMovementMode(MOVE_Walking);
            Arm->TargetArmLength-=220;
            DriveSpeed=0;
            bDriving=false;
            break;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("SLICE_CAR driving=%d %s"),bDriving,*Car->GetActorLocation().ToString());
}

void AClansCharacter::SliceTick(float Dt)
{
    auto* PC=Cast<APlayerController>(Controller);
    if(!PC) return;
    const auto Press=[PC](FKey K){return PC->WasInputKeyJustPressed(K);};
    const FString Ini=Slice::Root()/TEXT("Controls.ini");
    const TCHAR* Section=TEXT("Player");
    if(!bSliceInit)
    {
        bSliceInit=true;
        SliceCar=Slice::Car(GetWorld());
        if (!GetWorld()->GetMapName().EndsWith(TEXT("L_Miami500_Coast")))
            Slice::Outfit(GetMesh());
        auto& Post=Camera->PostProcessSettings;
        Post.bOverride_BloomIntensity=true;
        Post.BloomIntensity=.14f;
        Post.bOverride_AutoExposureSpeedUp=true;
        Post.bOverride_AutoExposureSpeedDown=true;
        Post.AutoExposureSpeedUp=2.8f;
        Post.AutoExposureSpeedDown=1.5f;
        IFileManager::Get().MakeDirectory(*(FPaths::ProjectSavedDir()/TEXT("Playtest")),true);
        IFileManager::Get().MakeDirectory(*Slice::Root(),true);
        GConfig->GetBool(Section,TEXT("Invert"),bInvert,Ini);
        GConfig->GetBool(Section,TEXT("Alternate"),bAlternate,Ini);
        GConfig->GetFloat(Section,TEXT("Sound"),SliceVolume,Ini);
        GConfig->GetFloat(Section,TEXT("Sensitivity"),Arm->Sensitivity,Ini);
        GConfig->GetFloat(Section,TEXT("FOV"),Arm->FieldOfView,Ini);
        Arm->Sensitivity=FMath::Clamp(Arm->Sensitivity,.01f,5.f);
        Arm->FieldOfView=FMath::Clamp(Arm->FieldOfView,55.f,120.f);
        SliceVolume=FMath::Clamp(SliceVolume,0.f,1.f);
        if(auto Device=GetWorld()->GetAudioDevice()) Device->SetTransientPrimaryVolume(SliceVolume);
        SliceLight();
        UE_LOG(LogTemp,Display,TEXT("SLICE_READY %s"),*GetActorLocation().ToString());
    }
    if(GetWorld()->GetMapName().EndsWith(TEXT("L_Miami500_Coast")))
    {
        // Approach the courtyard exposure while the observer is still behind the shade screen.
        auto& Post=Camera->PostProcessSettings;
        const FVector Point=GetActorLocation();
        const float Shade=FMath::Clamp(float((1300.-FMath::Abs(Point.X+14300.))/500.),0.f,1.f)
                         * FMath::Clamp(float((750.-FMath::Abs(Point.Y+14100.))/390.),0.f,1.f);
        Post.bOverride_AutoExposureBias=true;
        Post.AutoExposureBias=FMath::FInterpTo(Post.AutoExposureBias,.35f-1.42f*Shade,Dt,4.2f);
        Post.AutoExposureSpeedUp=4.2f;
        Post.BloomIntensity=.065f;
    }
    if(bMenu)
    {
        if(Press(EKeys::I)) bInvert=!bInvert;
        if(Press(EKeys::P)) bAlternate=!bAlternate;
        if(Press(EKeys::O))
        {
            SliceVolume=SliceVolume<.25f?1.f:SliceVolume-.25f;
            if(auto Device=GetWorld()->GetAudioDevice()) Device->SetTransientPrimaryVolume(SliceVolume);
        }
        if(Press(EKeys::I)||Press(EKeys::P)||Press(EKeys::O)||Press(EKeys::Left)||Press(EKeys::Right)||Press(EKeys::Up)||Press(EKeys::Down))
        {
            GConfig->SetBool(Section,TEXT("Invert"),bInvert,Ini);
            GConfig->SetBool(Section,TEXT("Alternate"),bAlternate,Ini);
            GConfig->SetFloat(Section,TEXT("Sound"),SliceVolume,Ini);
            GConfig->SetFloat(Section,TEXT("Sensitivity"),Arm->Sensitivity,Ini);
            GConfig->SetFloat(Section,TEXT("FOV"),Arm->FieldOfView,Ini);
            GConfig->Flush(false,Ini);
        }
    }
    if(!IsMenuOpen())
    {
        if(Press(EKeys::Comma)){bEvening=!bEvening;SliceLight();}
        if(Press(EKeys::Period)){bWet=!bWet;SliceLight();}
        if(Press(EKeys::M)) SliceRide();
    }
    if(bDriving && SliceCar.IsValid())
    {
        auto* Car=SliceCar.Get();
        const float Throttle=IsMenuOpen()?0:PC->IsInputKeyDown(EKeys::W)-PC->IsInputKeyDown(EKeys::S);
        const float Turn=IsMenuOpen()?0:PC->IsInputKeyDown(EKeys::D)-PC->IsInputKeyDown(EKeys::A);
        DriveSpeed=FMath::FInterpConstantTo(DriveSpeed,Throttle*920,Dt,900);
        FRotator Rotation=Car->GetActorRotation();
        Rotation.Yaw+=Dt*Turn*FMath::Clamp(DriveSpeed*.16f,-80.f,80.f);
        const FVector Next=Car->GetActorLocation()+Rotation.Vector()*DriveSpeed*Dt;
        FCollisionQueryParams Params;
        Params.AddIgnoredActor(Car);
        // Keep this test car on the flat lower deck.
        if(Next.X>750 && Next.X<6100 && Next.Y>11400 && Next.Y<14800 &&
            !GetWorld()->OverlapBlockingTestByChannel(Next,Rotation.Quaternion(),ECC_WorldDynamic,FCollisionShape::MakeBox(FVector(206,99,63)),Params))
            Car->SetActorLocationAndRotation(Next,Rotation,true);
        else DriveSpeed=0;
        SetActorLocation(Car->GetActorLocation()+FVector(0,0,44));
    }
#if !UE_BUILD_SHIPPING
    SliceTest(Dt);
#endif
}
#include "UnrealClient.h"
#include "Engine/GameViewportClient.h"
void AClansCharacter::SliceTest(float Dt)
{
#if !UE_BUILD_SHIPPING
    if (SliceNode<0 || !Inventory->Bag.Id.IsValid()) return;
    #if UE_BUILD_DEVELOPMENT
#include "CoastProbe.inl"
    if(Slice::Flag(TEXT("CoastOverview")) && GetWorld()->GetMapName().EndsWith(TEXT("L_Miami500_Coast")))
    {
        SliceElapsed+=Dt;
        if(!bTourInput)
        {
            auto* View=GetWorld()->SpawnActor<ACameraActor>(FVector(-32000.,0.,49100.),FRotator(-58.,0.,0.));
            if(!View) return;
            View->GetCameraComponent()->SetFieldOfView(94.f);
            CastChecked<APlayerController>(Controller)->SetViewTarget(View);
            bTourInput=true;
        }
        if(SliceElapsed>=6.f && !SliceNode)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("CoastEvidence/Aerial.png"),false,false);
            SliceNode=1;
        }
        if(SliceElapsed>8.f) FGenericPlatformMisc::RequestExit(false);
        return;
    }
    if (Slice::Flag(TEXT("CoastSprintQA")) && GetWorld()->GetMapName().EndsWith(TEXT("L_Miami500_Coast")))
    {
        auto* Driver=Cast<APlayerController>(Controller);
        if (!Driver || !HasAuthority() || GetNetMode()!=NM_Standalone) return;
        // Full steering through Enhanced Input. No speed or stamina writes here.
        const FVector2D Course[]={{-46,0},{-46,-190},{109,-190},{109,-75},{109,75},{-46,75}};
        auto Input=[Driver](FKey Key,bool Down){
            Driver->InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),Key,
                Down?IE_Pressed:IE_Released,Down?1.f:0.f,false,FPlatformTime::Cycles64()));
        };
        SliceElapsed+=Dt;
        if(SliceElapsed<1.f)return;
        if(!bTourInput)
        {
            Input(EKeys::LeftShift,true);Input(EKeys::W,true);
            bTourInput=true;
        }
        const FVector2D Here(GetActorLocation());
        const FVector2D Offset=Course[SliceNode]*100-Here;
        Driver->SetControlRotation(FRotator(-6,FMath::RadiansToDegrees(FMath::Atan2(Offset.Y,Offset.X)),0));
        const double Speed=GetVelocity().Size2D();
        if (Stamina->Energy!=Stamina->Capacity || Stamina->bExhausted) bTourDrain=true;
        if (bRunning && Speed>350 && GetCharacterMovement()->IsMovingOnGround()) TourRun+=Dt;
        else TourRun=0;
        TourLongest=FMath::Max(TourLongest,TourRun);
        if (Slice::Flag(TEXT("CoastFrames")))
        {
            static double Begin=FPlatformTime::Seconds();
            static int32 Count=0;
            ++Count;
            if (SliceNode>0 && Offset.Size()>1900 && Offset.Size()<=3500 && Count%43==0)
            {
                const FString Filename=FPaths::ProjectSavedDir()/TEXT("CoastEvidence")/FString::Printf(TEXT("Perimeter%d.png"),SliceNode);
                FScreenshotRequest::RequestScreenshot(Filename,true,false);
            }
            if (Offset.Size()<105)
                UE_LOG(LogTemp,Display,TEXT("TOUR_FRAME node=%d frames=%d wall=%.2f fps=%.2f camera=%s"),SliceNode,Count,FPlatformTime::Seconds()-Begin,Count/(FPlatformTime::Seconds()-Begin),*Camera->GetComponentLocation().ToString());
        }
        if (Offset.Size()<105)
        {
            UE_LOG(LogTemp,Display,TEXT("TOUR_NODE %d speed=%.1f energy=%.1f longest=%.2f at=%s"),SliceNode,Speed,Stamina->Energy,TourLongest,*GetActorLocation().ToString());
            ++SliceNode;
        }
        const bool Inspect=Stamina->MiamiInspection();
        const bool End=SliceNode==UE_ARRAY_COUNT(Course);
        if (End || SliceElapsed>210 || (!Inspect && SliceElapsed>6))
        {
            Input(EKeys::W,false);Input(EKeys::LeftShift,false);
            const bool Passed=Inspect?(End && TourLongest>=60 && !bTourDrain):(bTourDrain && TourLongest>1);
            UE_LOG(LogTemp,Display,TEXT("TOUR_RESULT pass=%d inspect=%d drain=%d longest=%.2f energy=%.1f pos=%s"),Passed,Inspect,bTourDrain,TourLongest,Stamina->Energy,*GetActorLocation().ToString());
            SliceNode=-1;
            FGenericPlatformMisc::RequestExit(false);
        }
        return;
    }
    #endif
    if(Slice::Flag(TEXT("SliceRestore")))
    {
        UE_LOG(LogTemp,Display,TEXT("SLICE_RESTART valid=%d home=%d"),Inventory->Outcome.Id.IsValid(),Inventory->Home.Cells.Num());
        SliceNode=-1;return;
    }
    const bool LossTest=Slice::Flag(TEXT("SliceLoss"));
    if(!Slice::Flag(TEXT("SliceQA")) && !LossTest) return;
    const FVector2D Path[]={{-46,0},{-46,-190},{-188,-190},{-188,-150},{-188,-150},{-156,-150},{-150,-150},
        {-150,-141},{-128,-141},{-128,-75},{-46,-75},{-46,75},{109,75},{109,139},{165,139},{165,163},
        {112,163},{112,193},{90,193},{90,95},{-36,95},{-36,140},{17,140},{42,140},{42,169},{42,193},{-155,193}};
    const bool Art=(GetWorld()->GetMapName().EndsWith(TEXT("L_Miami500_Art")) || GetWorld()->GetMapName().EndsWith(TEXT("L_Miami500_Coast")));
    if(Art && SliceNode==5)
    {
        static double Start=0;
        static int Frames=0;
        if(!Start)Start=FPlatformTime::Seconds();
        ++Frames;
        if(Slice::Flag(TEXT("CoralMovie")) && SliceWait==0)
        {
            static int32 LastFrame=-1;
            const int32 CurrentFrame=FMath::FloorToInt(SliceElapsed*24);
            if(CurrentFrame>LastFrame && !FScreenshotRequest::IsScreenshotRequested())
            {
                LastFrame=CurrentFrame;
                const FString Folder=FPaths::ProjectSavedDir()/TEXT("CoralMovie");
                if(CurrentFrame==0) IFileManager::Get().MakeDirectory(*Folder,true);
                auto Handle=MakeShared<FDelegateHandle>();
                *Handle=UGameViewportClient::OnScreenshotCaptured().AddLambda(
                    [Folder,Handle,CurrentFrame](int32 W,int32 H,const TArray<FColor>& Pixels)
                    {
                        const FString Name=Folder/FString::Printf(TEXT("View_%04d_%dx%d.bgra"),CurrentFrame,W,H);
                        TArray<uint8> Data;
                        Data.Append(reinterpret_cast<const uint8*>(Pixels.GetData()),Pixels.Num()*4);
                        if(!FFileHelper::SaveArrayToFile(Data,*Name))
                        {
                            UE_LOG(LogTemp,Error,TEXT("CORAL_WRITE_FAILED"));
                        }
                        UGameViewportClient::OnScreenshotCaptured().Remove(*Handle);
                    });
                FScreenshotRequest::RequestScreenshot(false);
            }
        }
        else if(Slice::Flag(TEXT("CoralClip")) && SliceWait==0)
        {
            static int32 Index=0;
            const int32 Target=FMath::FloorToInt(SliceElapsed*12);
            if(Target>=Index && !FScreenshotRequest::IsScreenshotRequested())
            {
                const FString Clip=FPaths::ProjectSavedDir()/TEXT("CoralClip");
                if(!Index) IFileManager::Get().MakeDirectory(*Clip,true);
                Index=Target+1;
                FScreenshotRequest::RequestScreenshot(Clip/FString::Printf(TEXT("Walk_%04d.png"),Target),false,false);
            }
        }
        if(SliceWait==0 && FVector::Dist2D(GetActorLocation(),FVector(-15600,-15000,0))<=55)
        {
            const double Duration=FPlatformTime::Seconds()-Start;
            UE_LOG(LogTemp,Display,TEXT("CORAL_WALK frames=%d wall_seconds=%.3f fps=%.2f"),Frames,Duration,Frames/FMath::Max(.001,Duration));
            Start=0;Frames=0;
        }
    }
    SliceElapsed+=Dt;
    const FVector Pos=GetActorLocation();
    if(SliceElapsed>45)
    {
        UE_LOG(LogTemp,Error,TEXT("SLICE_TIMEOUT node=%d %s"),SliceNode,*Pos.ToString());
        SliceNode=-1;return;
    }
    auto* PC=CastChecked<APlayerController>(Controller);
    auto KeyEvent=[PC](FKey Button,bool Down)
    {
        PC->InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),Button,Down?IE_Pressed:IE_Released,Down?1.f:0.f,false,FPlatformTime::Cycles64()));
    };
    const FVector2D Delta=Path[SliceNode]*100-FVector2D(Pos.X,Pos.Y);
    auto* M=GetCharacterMovement();
    if(SliceWait==0 && Delta.Size()>55)
    {
        M->MaxWalkSpeed=Art && SliceNode==5?235:(Delta.Size()<450?320:1580);
        M->BrakingDecelerationWalking=7000;
        M->MaxAcceleration=8000;
        FVector Dir(Delta.GetSafeNormal(),0);
        PC->SetControlRotation(FRotator(-7,Dir.Rotation().Yaw,0));
        AddMovementInput(Dir);return;
    }
    const float Prev=SliceWait;
    SliceWait+=Dt;
    auto At=[&](float T){return Prev<T && SliceWait>=T;};
    auto Tap=[&](float T,FKey Key){if(At(T)) KeyEvent(Key,true);if(At(T+.25f)) KeyEvent(Key,false);};
    auto Shot=[&](const TCHAR* Name)
    {
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/(Slice::Flag(TEXT("CoastAutoExit"))?TEXT("CoastEvidence"):TEXT("Playtest"))/(FString(Name)+TEXT(".png")),GetWorld()->WorldType!=EWorldType::PIE,false);
    };
    if(GetWorld()->GetMapName().EndsWith(TEXT("L_Miami500_Coast")) &&
        (SliceNode==9 || SliceNode==10 || SliceNode==11 || SliceNode==12 || SliceNode==16))
    {
        if(!Prev)
        {
            M->StopMovementImmediately();
            const float Yaw=SliceNode==9?8.f:SliceNode==11?-6.f:SliceNode==16?78.f:84.f;
            PC->SetControlRotation(FRotator(-4,Yaw,0));
            SetActorRotation(FRotator(0,Yaw,0));
        }
        if(At(2.4f)) Shot(SliceNode==9?TEXT("Market"):SliceNode==10?TEXT("MainStreet"):
            SliceNode==11?TEXT("Arcade"):SliceNode==12?TEXT("PortApproach"):TEXT("Boardwalk"));
        if(SliceWait<3.1f)return;
    }
    if(Art && (SliceNode==0 || SliceNode==2 || SliceNode==8 || SliceNode==7 || SliceNode==13 || SliceNode==17 || SliceNode==25))
    {
        if(!Prev)
        {
            M->StopMovementImmediately();
            const float Yaw=SliceNode==0?6.f:SliceNode==2?45.f:SliceNode==8?-78.f:SliceNode==17?159.f:SliceNode==25?173.f:3.f;
            PC->SetControlRotation(FRotator(-4,Yaw,0));
            SetActorRotation(FRotator(0,Yaw,0));
        }
        if(At(2.4f)) Shot(SliceNode==0?TEXT("Home"):SliceNode==2?TEXT("District"):SliceNode==8?TEXT("Court"):SliceNode==7?TEXT("Passage"):SliceNode==13?TEXT("Staff"):SliceNode==17?TEXT("Dock"):TEXT("Quay"));
        if(SliceWait<3.1f)return;
    }
    if (SliceNode==3 || SliceNode==4 || SliceNode==5 || SliceNode==21 || SliceNode==24)
    {
        if(!Prev)
        {
            M->StopMovementImmediately();
            PC->SetControlRotation(FRotator(SliceNode==21?-12:-5,SliceNode==24?90:SliceNode==5?(Art?-25:-19):SliceNode<5?(Art?-8:-12):0,0));
            SetActorRotation(FRotator(0,PC->GetControlRotation().Yaw,0));
            bWet=SliceNode!=3;bEvening=SliceNode==4;SliceLight();
        }
        if(At(2.4f)) Shot(SliceNode==3?TEXT("Street"):SliceNode==4?TEXT("AfterRain"):SliceNode==5?TEXT("Lobby"):SliceNode==21?TEXT("Ramp"):TEXT("Stairs"));
        if(SliceWait<3.1f)return;
    }
    if(SliceNode==6)
    {
        Tap(.2f,EKeys::E);Tap(.85f,EKeys::E);Tap(1.5f,EKeys::Tab);
        if(At(2.25f))
        {
            Shot(TEXT("Bag"));
            UE_LOG(LogTemp,Display,TEXT("SLICE_PICKUP chips=%d tab=%d"),Inventory->Count(TEXT("Chip")),Inventory->bOpen);
        }
        Tap(2.8f,EKeys::Tab);
        if(SliceWait<3.4f)return;
        UE_LOG(LogTemp,Display,TEXT("SLICE_TAB_CLOSED %d"),!Inventory->bOpen);
        if(LossTest)
        {
            const FGuid Secure=Inventory->Secure.Id;
            Health->Life=EClansLife::Dead;
            Inventory->Lose();Inventory->Lose();
            int32 Copies=0;
            for(const auto& Box:Inventory->Vault) for(const auto& Item:Box.Cells) if(Item.Type==TEXT("Chip")) ++Copies;
            UE_LOG(LogTemp,Display,TEXT("SLICE_LOSS lost=%d secure=%d vaultChips=%d"),!Inventory->Bag.Id.IsValid() && Inventory->Loss.IsValid(),Secure==Inventory->Secure.Id,Copies);
            SliceNode=-1;return;
        }
    }
    if(SliceNode==22)
    {
        if(!Prev){M->StopMovementImmediately();PC->SetControlRotation(FRotator(-9,33,0));}
        if(At(1.5f))Shot(TEXT("Garage"));
        Tap(2,EKeys::M);
        if(At(2.6f)) KeyEvent(EKeys::W,true);
        if(At(3.55f)) KeyEvent(EKeys::W,false);
        Tap(4.9f,EKeys::M);
        if(SliceWait<5.6f)return;
    }
    if(SliceNode==26)
    {
        if(!Inventory->Outcome.Id.IsValid())return;
        if(At(5.6f))Shot(TEXT("Result"));
        Tap(6.4f,EKeys::U);Tap(7.1f,EKeys::U);
        if(SliceWait<8)return;
        UE_LOG(LogTemp,Display,TEXT("SLICE_END home=%d results=%d"),Inventory->Home.Cells.Num(),Inventory->Outcome.Cells.Num());
        if (Slice::Flag(TEXT("CoastAutoExit"))) FGenericPlatformMisc::RequestExit(false);
        SliceNode=-1;return;
    }
    UE_LOG(LogTemp,Display,TEXT("SLICE_NODE %d %s"),SliceNode,*Pos.ToString());
    ++SliceNode;SliceWait=0;SliceElapsed=0;
#endif
}
