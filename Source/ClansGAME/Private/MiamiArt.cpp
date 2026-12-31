#include "MiamiReview.h"
#include "StaticMeshAttributes.h"
#include "MeshDescriptionBuilder.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"

// Two solid graphic reliefs. Local coordinates describe artwork on a display panel.
namespace DockArt
{
    static UStaticMesh* Relief(UObject* Outer,UMaterialInterface* Surface,bool Long)
    {
        auto* Mesh=NewObject<UStaticMesh>(Outer);
        FMeshDescription MD;
        FStaticMeshAttributes Attr(MD);
        Attr.Register();
        FMeshDescriptionBuilder B;
        B.SetMeshDescription(&MD);
        B.SetNumUVLayers(1);
        TArray<FPolygonGroupID> Groups;
        for(const TCHAR* Slot:{TEXT("Shell"),TEXT("Wave"),TEXT("Shadow"),TEXT("Pearl")})
        {
            Mesh->GetStaticMaterials().Add(FStaticMaterial(Surface,FName(Slot)));
            Mesh->GetStaticMaterials().Last().UVChannelData=FMeshUVChannelInfo(1.f);
            Groups.Add(B.AppendPolygonGroup(FName(Slot)));
        }
        auto Face=[&](FVector A,FVector D,FVector C,int Paint)
        {
            const FVector Normal=FVector::CrossProduct(C-A,D-A).GetSafeNormal();
            auto Vertex=[&](FVector V)
            {
                auto ID=B.AppendInstance(B.AppendVertex(V));
                B.SetInstanceTangentSpace(ID,Normal,(D-A).GetSafeNormal(),1.f);
                B.SetInstanceUV(ID,FVector2D(V.Y,V.Z)*.01);
                return ID;
            };
            B.AppendTriangle(Vertex(A),Vertex(D),Vertex(C),Groups[Paint]);
        };
        auto Panel=[&](int Paint,double Depth,std::initializer_list<FVector2D> Corners)
        {
            const int N=int(Corners.size());
            FVector2D Center(0,0);
            for (auto V:Corners) Center+=V;
            Center/=N;
            auto Point=[&](int I,double X,double Scale)
            {
                auto V=Center+(Corners.begin()[I%N]-Center)*Scale;
                return FVector(X,V.X,V.Y);
            };
            for (int I=0;I<N;++I)
            {
                auto A=Point(I,-Depth,.91),D=Point(I+1,-Depth,.91);
                auto C=Point(I+1,-Depth+1,1),E=Point(I,-Depth+1,1);
                auto F=Point(I,Depth,1),G=Point(I+1,Depth,1);
                Face(FVector(-Depth,Center.X,Center.Y),A,D,Paint);
                Face(A,E,C,Paint); Face(A,C,D,Paint);
                Face(E,F,G,2); Face(E,G,C,2);
                Face(FVector(Depth,Center.X,Center.Y),G,F,2);
            }
        };
        if (Long)
        {
            Panel(2,5,{{-104,14},{-71,10},{-43,16},{-45,-3},{-89,-18},{-103,-12}});
            Panel(0,8,{{-103,13},{-76,10},{-50,11},{-56,1},{-93,-7},{-103,-4}});
            Panel(1,9,{{-97,9},{-62,7},{-89,0},{-97,1}});
            Panel(2,6,{{-39,4},{-20,1},{-32,-32},{-48,-28}});
            Panel(0,7,{{-6,1},{14,4},{22,-30},{2,-34}});
            Panel(1,8,{{2,-21},{19,-18},{20,-24},{4,-28}});
            Panel(2,4,{{39,12},{101,12},{104,5},{97,1},{41,1}});
            Panel(3,5,{{81,10},{101,10},{101,7},{80,7}});
            Panel(0,10,{{-58,15},{-14,22},{28,18},{64,13},{54,-6},{-36,-9},{-56,-3}});
            Panel(2,11,{{-45,12},{-21,16},{5,15},{-4,2},{-41,1}});
            Panel(1,12,{{-16,15},{34,14},{57,11},{50,6},{-21,3}});
            Panel(3,13,{{-20,12},{25,11},{-22,9}});
            Panel(2,7,{{-37,20},{-30,30},{-9,30},{-1,19}});
            Panel(1,8,{{-28,28},{-14,28},{-13,24},{-29,24}});
            for(int I=0;I<5;++I)
            {
                const double U=9+I*8;
                Panel(2,13,{{U,2},{U+4,2},{U+1,-3},{U-3,-3}});
            }
        }
        else
        {
            Panel(2,6,{{-41,13},{-12,9},{-23,-36},{-49,-34}});
            Panel(0,8,{{-38,1},{-19,-1},{-26,-30},{-45,-28}});
            Panel(1,9,{{-43,-21},{-27,-17},{-29,-25},{-44,-26}});
            Panel(2,7,{{-34,12},{42,15},{33,1},{-2,-5},{-24,-5}});
            Panel(0,10,{{-46,23},{-37,30},{39,29},{49,20},{46,9},{-42,7}});
            Panel(1,11,{{-43,22},{-14,27},{41,25},{44,18},{-21,15}});
            Panel(3,12,{{-6,24},{34,24},{31,21},{-11,21}});
            Panel(2,12,{{-38,17},{-16,15},{-26,9},{-37,10}});
            for(int I=0;I<4;++I)
            {
                const double U=11+I*8;
                Panel(2,12,{{U,16},{U+4,16},{U+1,11},{U-3,11}});
            }
        }
        UStaticMesh::FBuildMeshDescriptionsParams Params;
        Params.bFastBuild=true;
        Params.bCommitMeshDescription=false;
        Params.bBuildSimpleCollision=false;
        return Mesh->BuildFromMeshDescriptions({&MD},Params)?Mesh:nullptr;
    }
}

void AMiamiReview::Gallery()
{
    for(bool Long:{true,false})
    {
        auto* Relief=DockArt::Relief(this,Finish,Long);
        if (!Relief) {UE_LOG(LogTemp,Error,TEXT("M500 relief unavailable"));return;}
        for(int I=-1;I<=1;++I)
        {
            auto* Card=NewObject<UStaticMeshComponent>(this);
            Card->SetupAttachment(GetRootComponent());
            Card->SetStaticMesh(Relief);
            Card->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Card->SetRelativeLocation(FVector(-7060,1720+I*243,Long?268:170));
            Card->SetRelativeRotation(FRotator(0,0,Long?-6:6));
            Card->RegisterComponent();
            Exhibits.Add(Card);
        }
    }
    Paint(-1);
}

void AMiamiReview::Paint(int Style)
{
    const uint32 Colors[][4]={
        {0x979fa2,0xe9e3ca,0x293740,0xffffff},
        {0x344354,0x06ebc7,0x101b28,0xcaefff},
        {0xe4e9e9,0x133b71,0x172b47,0x68bbff},
        {0x443738,0xff920b,0x1c1c24,0xffde76}};
    PhaseCompare=Style<0;
    for(int I=0;I<Exhibits.Num();++I)
    {
        int Row=PhaseCompare?I%3+1:Style;
        for(int J=0;J<4;++J)
            Exhibits[I]->SetMaterial(J,Material(Colors[Row][J],J==1?.36f:J==3?.62f:.065f,.32f));
    }
}
