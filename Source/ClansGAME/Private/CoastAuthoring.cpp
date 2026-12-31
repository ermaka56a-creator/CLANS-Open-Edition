#include "CoastAuthoring.h"
#include "Engine/Texture2D.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "StaticMeshAttributes.h"
#include "MeshDescriptionBuilder.h"
#include "PhysicsEngine/BodySetup.h"

namespace Coral
{
    template<class T> T* NewAsset(const FString& Label)
    {
        if(Label.IsEmpty() || Label.Contains(TEXT("/")) || Label.Contains(TEXT("."))) return nullptr;
        FString Path=TEXT("/Game/CLANS/Coral/")+Label;
        if(FPackageName::DoesPackageExist(Path) || FindPackage(nullptr,*Path)) return nullptr;
        return NewObject<T>(CreatePackage(*Path),FName(*Label),RF_Public|RF_Standalone|RF_Transactional);
    }

    // Periodic value noise. The same height profile drives normal and microsurface variation.
    float Noise(int X,int Y,int Step)
    {
        auto Sample=[Step](int I,int J)
        {
            uint32 H=uint32((I*Step)&511)*0x9e3779b9u+uint32((J*Step)&511)*0x85ebca6bu;
            H=(H^(H>>16))*0x7feb352du; H=(H^(H>>15))*0x846ca68bu; H^=H>>16;
            return (H&65535)/65535.f-.5f;
        };
        int I=X/Step,J=Y/Step;
        float A=(X%Step)/float(Step),B=(Y%Step)/float(Step);
        A=A*A*(3-2*A); B=B*B*(3-2*B);
        return FMath::Lerp(FMath::Lerp(Sample(I,J),Sample(I+1,J),A),FMath::Lerp(Sample(I,J+1),Sample(I+1,J+1),A),B);
    }
}
#endif

UStaticMesh* UCoastAuthoring::MakeModule(const FString& Label,const TArray<FVector>& Positions,
    const TArray<int32>& Slots,const TArray<UMaterialInterface*>& Surfaces)
{
#if WITH_EDITOR
    if(Positions.Num()!=Slots.Num()*3 || !Slots.Num() || Surfaces.IsEmpty()) return nullptr;
    for(int32 I:Slots) if(!Surfaces.IsValidIndex(I) || !Surfaces[I])return nullptr;
    auto* Mesh=Coral::NewAsset<UStaticMesh>(Label);
    if(!Mesh)return nullptr;
    Mesh->InitResources();
    Mesh->SetLightingGuid();
    auto& Settings=Mesh->AddSourceModel().BuildSettings;
    Settings.bRecomputeNormals=false;
    Settings.bRecomputeTangents=true;
    Settings.bGenerateLightmapUVs=false;
    Settings.bUseFullPrecisionUVs=true;
    FMeshDescription MD;
    FStaticMeshAttributes Attr(MD); Attr.Register();
    FMeshDescriptionBuilder B; B.SetMeshDescription(&MD); B.SetNumUVLayers(1);
    TArray<FPolygonGroupID> Groups;
    for(auto* Mat:Surfaces)
    {
        const FName Slot=Mat->GetFName();
        Mesh->GetStaticMaterials().Add(FStaticMaterial(Mat,Slot,Slot));
        Groups.Add(B.AppendPolygonGroup(Slot));
    }
    for(int32 I=0;I<Slots.Num();++I)
    {
        const FVector A=Positions[I*3]*100,D=Positions[I*3+1]*100,C=Positions[I*3+2]*100;
        const FVector N=FVector::CrossProduct(C-A,D-A).GetSafeNormal();
        if(N.IsNearlyZero())continue;
        FVector U=FMath::Abs(N.Z)>.8?FVector::ForwardVector:FVector::CrossProduct(N,FVector::UpVector).GetSafeNormal();
        const FVector V=FVector::CrossProduct(U,N).GetSafeNormal();
        U=FVector::CrossProduct(N,V).GetSafeNormal();
        auto Vertex=[&](FVector Point)
        {
            auto ID=B.AppendInstance(B.AppendVertex(Point));
            B.SetInstanceTangentSpace(ID,N,U,-1.f);
            B.SetInstanceUV(ID,FVector2D(Point|U,Point|V)/240.);
            return ID;
        };
        B.AppendTriangle(Vertex(A),Vertex(D),Vertex(C),Groups[Slots[I]]);
    }
    Mesh->CreateMeshDescription(0,MoveTemp(MD));
    Mesh->CommitMeshDescription(0);
    Mesh->CreateBodySetup();
    Mesh->GetBodySetup()->CollisionTraceFlag=CTF_UseComplexAsSimple;
    Mesh->Build(true);
    Mesh->MarkPackageDirty();
    FAssetRegistryModule::AssetCreated(Mesh);
    return Mesh;
#else
    return nullptr;
#endif
}

UTexture2D* UCoastAuthoring::SurfaceMap(const FString& Label,int32 Pattern,bool Normal)
{
#if WITH_EDITOR
    auto* T=Coral::NewAsset<UTexture2D>(Label);
    if(!T)return nullptr;
    TArray<float> Height; Height.SetNumUninitialized(512*512);
    TArray<FColor> Pixels; Pixels.SetNumUninitialized(512*512);
    for(int Y=0;Y<512;++Y) for(int X=0;X<512;++X)
    {
        using Coral::Noise;
        float Fine=Noise(X,Y,1),Grain=Noise(X,Y,4),Cloud=Noise(X,Y,64)+.5f*Noise(X,Y,16);
        float H=.45f*Fine+.42f*Grain+.35f*Cloud;
        float Value=.79f+H*.28f,Rough=.75f+Fine*.25f;
        if(Pattern==0)
        {
            H+=Noise(X,Y,2)*.75f;
            Value=.68f+H*.46f+Cloud*.17f;
            Rough=.67f+H*.28f;
        }
        if(Pattern==1)
        {
            H=Fine*.39f+Noise(X,Y,2)*.21f+Cloud*.12f;
            Value=.89f+H*.21f+Cloud*.11f;
        }
        if(Pattern==2)
        {
            float Joint=((X%128)<2 || (Y%128)<2)?1.f:0.f;
            H=H*.07f-Joint*.6f;
            Value=.86f+Cloud*.12f+Fine*.13f-Joint*.41f;
            Rough=.32f+Cloud*.18f+Joint*.4f;
        }
        if(Pattern==3)
        {
            float Stripe=FMath::Sin((X+Cloud*8)*PI/3.2f)*.1f+Noise(X,(Y/16)*16,2)*.45f;
            H=.25f*Stripe;Value=.74f+Stripe*.6f+Cloud*.2f;Rough=.48f+Grain*.12f;
        }
        if(Pattern==4)
        {
            H=Fine*.025f+Cloud*.04f;
            Value=.89f+Cloud*.1f+Fine*.04f;Rough=.28f+Cloud*.09f+Fine*.12f;
        }
        Height[X+512*Y]=H;
        auto Byte=[](float In){return uint8(FMath::Clamp(In*255,0.f,255.f));};
        Pixels[X+512*Y]=FColor(Byte(Value),Byte(Rough),Byte(.8f+Cloud*.17f),255);
    }
    if(Normal) for(int Y=0;Y<512;++Y) for(int X=0;X<512;++X)
    {
        auto Z=[&](int I,int J){return Height[(I&511)+512*(J&511)];};
        FVector N=FVector(Z(X-1,Y)-Z(X+1,Y),Z(X,Y-1)-Z(X,Y+1),1).GetSafeNormal();
        Pixels[X+512*Y]=FColor(uint8(127.5*(1+N.X)),uint8(127.5*(1+N.Y)),uint8(127.5*(1+N.Z)),255);
    }
    T->Source.Init(512,512,1,1,TSF_BGRA8,reinterpret_cast<uint8*>(Pixels.GetData()));
    T->SRGB=false;
    T->CompressionSettings=Normal?TC_Normalmap:TC_Masks;
    T->PostEditChange();
    T->MarkPackageDirty();
    FAssetRegistryModule::AssetCreated(T);
    return T;
#else
    return nullptr;
#endif
}
