#include "MiamiWalk.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimInstance.h"
#include "UObject/ConstructorHelpers.h"
#include "UnrealClient.h"

AMiamiWalkMode::AMiamiWalkMode()
{
    DefaultPawnClass=AMiamiWalk::StaticClass();
    HUDClass=AMiamiPlanHUD::StaticClass();
}
AMiamiWalk::AMiamiWalk()
{
    PrimaryActorTick.bCanEverTick=true;
    bUseControllerRotationYaw=false;
    auto* Move=GetCharacterMovement();
    Move->bOrientRotationToMovement=true;
    Move->RotationRate=FRotator(0,540,0);
    Move->MaxStepHeight=43;
    // Open Edition intentionally omits the licensed mannequin and animation assets.
    GetMesh()->SetRelativeLocationAndRotation(FVector(0,0,-88),FRotator(0,-90,0));
    Arm=CreateDefaultSubobject<USpringArmComponent>(TEXT("WalkArm"));
    Arm->SetupAttachment(GetRootComponent());
    Arm->TargetArmLength=315;
    Arm->TargetOffset=FVector(0,0,76);
    Arm->SocketOffset=FVector(0,52,15);
    Arm->bUsePawnControlRotation=true;
    Lens=CreateDefaultSubobject<UCameraComponent>(TEXT("WalkCamera"));
    Lens->SetupAttachment(Arm);
    Lens->FieldOfView=82;
}
void AMiamiWalk::Tick(float D)
{
    Super::Tick(D);
    auto* PC=Cast<APlayerController>(GetController());
    if(!PC || !IsLocallyControlled()) return;
    if (FParse::Param(FCommandLine::Get(),TEXT("WalkPIE")) && GetWorld()->WorldType==EWorldType::PIE)
    {
        Inspect(D);return;
    }
    float DX,DY;PC->GetInputMouseDelta(DX,DY);
    auto R=PC->GetControlRotation();
    PC->SetControlRotation(FRotator(FMath::Clamp(FRotator::NormalizeAxis(R.Pitch)-DY*.16f,-65.f,65.f),R.Yaw+DX*.16f,0));
    GetCharacterMovement()->MaxWalkSpeed=PC->IsInputKeyDown(EKeys::LeftShift)?850:370;
    const auto V=FRotator(0,R.Yaw,0).Vector();
    AddMovementInput(V,PC->IsInputKeyDown(EKeys::W)-PC->IsInputKeyDown(EKeys::S));
    AddMovementInput(V.RotateAngleAxis(90,FVector::UpVector),PC->IsInputKeyDown(EKeys::D)-PC->IsInputKeyDown(EKeys::A));
}
void AMiamiWalk::CalcCamera(float D,FMinimalViewInfo& V)
{
    Super::CalcCamera(D,V);
    if (!CameraIndex) return;
    V.FOV=80;
    V.PostProcessBlendWeight=1;
    V.PostProcessSettings.bOverride_MotionBlurAmount=true;
    V.PostProcessSettings.MotionBlurAmount=0;
    V.PostProcessSettings.bOverride_AutoExposureBias=true;
    V.PostProcessSettings.AutoExposureBias=CameraIndex==1 ? .3f : -.4f;
    const FVector Photo[]={{},{0,0,69000},{-20200,-15800,166},{-3730,13950,167},{4200,14400,-189},{9350,15200,180},{-17200,17700,175}};
    const FRotator Angles[]={{},{-90,0,0},{4,-2,0},{-6,0,0},{6,90,0},{4,13,0},{1,38,0}};
    V.Location=Photo[CameraIndex];V.Rotation=Angles[CameraIndex];
    if(CameraIndex==1)
    {
        int32 W=0,H=0;
        CastChecked<APlayerController>(GetController())->GetViewportSize(W,H);
        V.Location.Z=46500.*FMath::Max(1.3,double(W)/FMath::Max(1,H));
    }
}
void AMiamiWalk::Inspect(float D)
{
    Elapsed+=D;
    if(Elapsed>220){UE_LOG(LogTemp,Error,TEXT("WALK_TIMEOUT %d %s"),Node,*GetActorLocation().ToString());Elapsed=-500;return;}
    if(Shot<=7 && CameraIndex!=Shot)
    {
        if(Shot<=6) CameraIndex=Shot;
        else if(!FScreenshotRequest::IsScreenshotRequested()) {CameraIndex=0; Shot=8;}
        return;
    }
    if(Shot<7)
    {
        Wait+=D;
        if(Wait<2.2f || FScreenshotRequest::IsScreenshotRequested()) return;
        Wait=0;
        if(Shot && CameraIndex==Shot)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Walk/Review%d.png"),Shot),false,false);
        }
        ++Shot;
        return;
    }
    if (FParse::Param(FCommandLine::Get(),TEXT("WalkPhotosOnly"))) {Elapsed=0;return;}
    // Real character movement, one continuous walk; never set the pawn transform.
    const FVector2D Path[]={
        {-150,-150},{-150,-141},{-128,-141},{-128,-125},{-128,-75},{-46,-75},{-46,75},{109,75},{109,139},
        {165,139},{165,163},{112,163},{112,193},{-155,193},
        {-155,208},{-38,208},{-38,0},{18,0},{18,13},{18,36},{-36,36},{-36,140},
        {15,140},{42,140},{42,169},{42,193},{-155,193}};
    if(Node>=UE_ARRAY_COUNT(Path)) return;
    const auto Pos=GetActorLocation();
    const auto Delta=Path[Node]*100-FVector2D(Pos.X,Pos.Y);
    if(Delta.Size()<58)
    {
        UE_LOG(LogTemp,Display,TEXT("WALK_NODE %d %s"),Node,*Pos.ToString());
        if (Node==13 || Node==26) UE_LOG(LogTemp,Display,TEXT("WALK_PASS %d"),Node);
        ++Node;return;
    }
    auto* M=GetCharacterMovement();
    M->MaxWalkSpeed=Delta.Size()<400?335:1460;
    M->BrakingDecelerationWalking=6000;
    M->MaxAcceleration=7500;
    const FVector Forward(Delta.GetSafeNormal(),0);
    GetController()->SetControlRotation(FRotator(-9,Forward.Rotation().Yaw,0));
    AddMovementInput(Forward);
}

#include "Engine/Canvas.h"
void AMiamiPlanHUD::DrawHUD()
{
    const auto* P=Cast<AMiamiWalk>(GetOwningPawn());
    if(!Canvas || !P || P->CameraIndex!=1) return;
    const auto A=Project(FVector(25000,-25000,0)),B=Project(FVector(-25000,25000,0));
    const FLinearColor Sea(.07f,.88f,.76f),Ink(.01f,.025f,.04f,.93f),Sun(1,.52f,.09f);
    for(double X:{A.X,B.X}) DrawLine(X,A.Y,X,B.Y,Sea,3);
    for(double Y:{A.Y,B.Y}) DrawLine(A.X,Y,B.X,Y,Sea,3);
    DrawRect(Ink,A.X,A.Y-56,512,50);
    DrawText(TEXT("МАЙАМИ   /   500 × 500 м    •    СЕВЕР ↑"),Sea,A.X+18,A.Y-48,nullptr,1.58f);
    auto Flag=[&](int North,int East,const TCHAR* Caption,int Width)
    {
        const auto V=Project(FVector(North*100,East*100,30));
        const double Left=East>100?V.X-Width:V.X;
        DrawRect(Ink,Left,V.Y-51,Width,38);
        DrawText(Caption,Sun,Left+10,V.Y-45,nullptr,1.22f);
        DrawLine(V.X,V.Y-51,V.X,V.Y,Sun,3);
        DrawRect(Sun,V.X-5,V.Y-5,10,10);
    };
    Flag(-150,-150,TEXT("01  МОТЕЛЬ"),148);
    Flag(12,10,TEXT("02  ДОМ"),110);
    Flag(152,151,TEXT("03  СКЛАД"),137);
    Flag(16,144,TEXT("04  ПАРКИНГ"),155);
    Flag(-155,193,TEXT("05  ПАВИЛЬОН"),172);
}

