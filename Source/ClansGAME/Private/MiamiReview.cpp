#include "MiamiReview.h"
#include "ClansCharacter.h"
#include "ClansLoot.h"
#include "Engine/Canvas.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "UnrealClient.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/PlatformTime.h"

AMiamiReview::AMiamiReview()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Pier08")));
    PrimaryActorTick.bCanEverTick=true;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> A(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> B(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> C(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> D(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    Cube=A.Object; Sphere=B.Object; Tube=C.Object; Finish=D.Object;
}

AMiamiReview* AMiamiReview::Find(const UWorld* W)
{
    if (W && W->GetMapName().EndsWith(TEXT("L_Miami500_Review")))
        for(TActorIterator<AMiamiReview> It(W);It;++It) return *It;
    return nullptr;
}

UMaterialInterface* AMiamiReview::Material(uint32 Hex,float Glow,float Rough)
{
    auto* M=UMaterialInstanceDynamic::Create(Finish,this);
    M->SetVectorParameterValue(TEXT("Tint"),FLinearColor::FromSRGBColor(FColor(Hex>>16,(Hex>>8)&255,Hex&255)));
    M->SetScalarParameterValue(TEXT("Glow"),Glow);
    M->SetScalarParameterValue(TEXT("Rough"),Rough);
    return M;
}

void AMiamiReview::Shape(int Type,FVector Pos,FVector Size,uint32 Hex,bool Solid,FRotator Angle,float Glow)
{
    const FString Id=FString::Printf(TEXT("%d-%x-%d-%.2f"),Type,Hex,Solid?1:0,Glow);
    auto*& Batch=Groups.FindOrAdd(Id);
    if (!Batch)
    {
        Batch=NewObject<UInstancedStaticMeshComponent>(this);
        Batch->SetupAttachment(GetRootComponent());
        Batch->SetStaticMesh(Type==1 ? Sphere.Get() : Type==2 ? Tube.Get() : Cube.Get());
        Batch->SetMaterial(0,Material(Hex,Glow,Hex==0x23505b?.18f:.72f));
        Batch->SetCollisionProfileName(Solid?TEXT("BlockAll"):TEXT("NoCollision"));
        Batch->SetCanEverAffectNavigation(false);
        Batch->SetCastShadow(Glow<1);
        Batch->RegisterComponent();
    }
    Batch->AddInstance(FTransform(Angle,Pos,Size/100.),true);
}

void AMiamiReview::BeginPlay()
{
    Super::BeginPlay();
    District();
    Gallery();
    Test=FParse::Param(FCommandLine::Get(),TEXT("MiamiCheck"));
    UE_LOG(LogTemp,Display,TEXT("M500 DISTRICT %d groups"),Groups.Num());
}

static AClansCharacter* Visitor(const AActor* A)
{
    const auto* PC=A->GetWorld()->GetFirstPlayerController();
    return PC ? Cast<AClansCharacter>(PC->GetPawn()) : nullptr;
}

static const TCHAR* PaletteName(int Index)
{
    const TCHAR* Names[]={TEXT("Стандарт"),TEXT("Ночной причал"),TEXT("Белый прибой"),TEXT("Портовый янтарь")};
    return Names[Index];
}

void AMiamiReview::Select(int Action)
{
    const auto* P=Visitor(this);
    if (!P || P->IsMenuOpen()) return;
    if (Action==1) ViewMode=ViewMode==1?0:1;
    if (Action==2)
    {
        if (ViewMode!=2 && FVector::Dist2D(P->GetActorLocation(),FVector(-7000,0,0))>1000) return;
        ViewMode=ViewMode==2 ? 0 : 2;
        if(ViewMode==2) {StyleIndex=0;Paint(-1);}
    }
    if (ViewMode==2 && (Action==3 || Action==4))
    {
        StyleIndex=Action==4?0:StyleIndex%3+1;
        Paint(StyleIndex);
    }
    UE_LOG(LogTemp,Display,TEXT("M500 VIEW %d STYLE %d"),ViewMode,StyleIndex);
}

bool AMiamiReview::View(FMinimalViewInfo& V) const
{
    if (!ViewMode) return false;
    V.Rotation=FRotator(ViewMode==1?-90:0,0,0);
    V.Location=ViewMode==1?FVector(0,0,66600):FVector(-7600,1720,222);
    V.FOV=ViewMode==1 ? 76.f : 71.f;
    if(ViewMode==1)
    {
        V.PostProcessSettings.bOverride_VignetteIntensity=true;
        V.PostProcessSettings.VignetteIntensity=0;
        V.PostProcessBlendWeight=1;
    }
    return true;
}

bool AMiamiReview::Draw(AClansHUD* H,UCanvas* C) const
{
    const auto* P=Visitor(this);
    if(!P) return false;
    const float W=C->SizeX,Height=C->SizeY,S=FMath::Clamp(W/1440.f,.67f,2.f);
    const FLinearColor Ink(.008,.021,.032,.93),Mint(.17,1,.75),White(.92,.97,1),Gold(1,.65,.16);
    auto Tag=[&](float X,float Y,float Width,const FString& Title,FLinearColor Color,float Font=1.f)
    {
        H->DrawRect(Ink,X,Y,Width*S,36*S);
        H->DrawRect(Color,X,Y,3*S,36*S);
        H->DrawText(Title,Color,X+12*S,Y+8*S,nullptr,Font*S);
    };
    Tag(20*S,18*S,396,TEXT("КЛАНЫ    /    МАЙАМИ 500    •    НА СОГЛАСОВАНИЕ"),Gold,.94f);
    if (ViewMode==1)
    {
        Tag(20*S,62*S,235,TEXT("500 × 500 м    /    25 га"),White,1.14f);
        Tag(20*S,106*S,235,TEXT("КВАРТАЛЫ    /    БЛОКИНГ"),Gold);
        Tag(20*S,Height-62*S,208,TEXT("[ O ]    Вернуться"),Mint);
        auto Project=[H](double X,double Y){return H->Project(FVector(X,Y,20));};
        for(int I:{-1,1})
        {
            auto A=Project(25000*I,-25000),B=Project(25000*I,25000),D=Project(-25000,25000*I);
            H->DrawLine(A.X,A.Y,B.X,B.Y,Mint,2);
            H->DrawLine(D.X,D.Y,Project(25000,25000*I).X,Project(25000,25000*I).Y,Mint,2);
        }
        auto A=Project(-7000,0),B=Project(-650,0);
        H->DrawLine(A.X,A.Y,B.X,B.Y,Gold,5);
        for(auto V:{A,B}) H->DrawRect(Gold,V.X-5,V.Y-5,10,10);
        Tag(A.X+15,A.Y-14,218,TEXT("08    /    МАРШРУТ  64 м"),Gold);
        return true;
    }
    if (ViewMode==2)
    {
        Tag(20*S,62*S,336,FString(TEXT("ВИТРИНА    /    "))+((!StyleIndex && PhaseCompare)?TEXT("Сравнение"):PaletteName(StyleIndex)),Mint);
        if (PhaseCompare)
            for(int I=1;I<=3;++I) Tag(W*(.5f+(I-2)*.295f)-102*S,Height*.77f,204,PaletteName(I),I==3?Gold:White,1.16f);
        Tag(W*.5f-295*S,Height-67*S,590,TEXT("[ Y ]   Сменить стиль      [ P ]   Стандарт      [ I ]   К улице"),White,1.06f);
        return true;
    }
    if(!P->Inventory->Outcome.Id.IsValid())
    {
        const auto Loc=P->GetActorLocation();
        const bool Start=FVector::Dist2D(Loc,FVector(-7000,0,0))<1000;
        const bool Outer=Loc.X < -7900 || Loc.X>1000 || FMath::Abs(Loc.Y)>1900;
        Tag(20*S,62*S,380,Outer?TEXT("БЛОКИНГ   /   [ O ]  План района"):Start?
            TEXT("[ I ]  Витрина     [ O ]  План     •     Склад 08   ↑"):
            TEXT("ПРИЧАЛ 08     /     [ O ]  План     [ TAB ]  Сумка"),Mint);
    }
    return false;
}

void AMiamiReview::Tick(float D)
{
    Super::Tick(D);
    auto* P=Visitor(this);
    if (!P) return;
    if(ViewMode) P->ConsumeMovementInputVector();
    if(Test) ReviewTest(D);
}

