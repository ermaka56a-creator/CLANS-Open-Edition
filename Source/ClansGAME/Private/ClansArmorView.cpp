#include "ClansCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/GameStateBase.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    void ColorPart(UStaticMeshComponent* Part,FLinearColor Color)
    {
        auto* Flat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
        if (auto* Mat=Part->CreateDynamicMaterialInstance(0,Flat))
            Mat->SetVectorParameterValue(TEXT("Base Color"),Color);
    }
}

AClansArmorBench::AClansArmorBench()
{
    Base=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Base"));
    SetRootComponent(Base);
#if !UE_BUILD_SHIPPING
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    Base->SetStaticMesh(Cube.Object);
#endif
}

void AClansArmorBench::BeginPlay()
{
    Super::BeginPlay();
#if UE_BUILD_SHIPPING
    SetActorEnableCollision(false);
    SetActorHiddenInGame(true);
    Destroy();
#else
    if (GetNetMode()==NM_DedicatedServer) return;
    ColorPart(Base,Offer ? Offer->Tint : FLinearColor(.025f,.3f,.32f));
    auto* Label=NewObject<UTextRenderComponent>(this);
    Label->SetupAttachment(Base);
    Label->SetHorizontalAlignment(EHTA_Center);
    Label->SetWorldSize(19);
    Label->SetRelativeLocation(FVector(0,-52,60));
    Label->SetRelativeRotation(FRotator(0,-90,0));
    const TCHAR* Names[]={TEXT("GEAR"),TEXT("PLATES"),TEXT("CHECK"),TEXT("REPAIR"),TEXT("BODY"),TEXT("HEAD")};
    Label->SetText(Offer ? Offer->Title : FText::FromString(Names[int32(Task)]));
    Label->RegisterComponent();
#endif
}

void UClansArmor::Display()
{
    auto* P=CastChecked<AClansCharacter>(GetOwner());
    auto* Mesh=P->GetMesh();
    auto Part=[&](TObjectPtr<UStaticMeshComponent>& View,UStaticMesh* Shape,FName Bone,
                  FVector Size,FVector Offset,FLinearColor Color)
    {
        if (!Shape)
        {
            if (View) View->SetVisibility(false);
            return;
        }
        if (!View)
        {
            View=NewObject<UStaticMeshComponent>(P);
            View->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            View->SetGenerateOverlapEvents(false);
            View->SetupAttachment(Mesh,Bone);
            View->SetAbsolute(false,true,true);
            View->RegisterComponent();
        }
        if (View->GetStaticMesh()!=Shape || !View->IsVisible())
        {
            View->SetStaticMesh(Shape);
            View->SetVisibility(true);
            ColorPart(View,Color);
        }
        if (auto* Mat=Cast<UMaterialInstanceDynamic>(View->GetMaterial(0)))
            Mat->SetVectorParameterValue(TEXT("Base Color"),Color);
        View->SetWorldScale3D(Size/100);
        View->SetWorldRotation(P->GetActorRotation());
        View->SetWorldLocation(Mesh->GetSocketLocation(Bone)+P->GetActorRotation().RotateVector(Offset));
    };
    auto Wear=[&](auto& View,const FClansArmorItem& Item,FName Bone)
    {
        const auto* D=Item.Spec.Get();
        if (D) Part(View,D->Model,Bone,D->Size,D->Offset,Item.Value>0 ? D->Tint : FLinearColor(.04f,.04f,.04f));
        else if (View) View->SetVisibility(false);
    };
    Wear(BodyView,Gear.Vest,TEXT("spine_03"));
    Wear(HeadView,Gear.Helmet,TEXT("head"));
    if (Finish && P->TrainingPlate)
    {
        const auto* D=P->TrainingPlate.Get();
        const auto* State=GetWorld()->GetGameState();
        const float Progress=1-FMath::Clamp(float(Finish-(State ? State->GetServerWorldTimeSeconds() :
            GetWorld()->GetTimeSeconds()))/FMath::Max(.1f,D->Seconds),0.f,1.f);
        Part(PlateView,D->Model,TEXT("spine_03"),FVector(4,26,28),FVector(-19,0,24-30*Progress),
            FLinearColor(.1f,.14f,.18f));
    }
    else if (PlateView) PlateView->SetVisibility(false);
}

