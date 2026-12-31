#include "MiamiReview.h"
#include "Components/TextRenderComponent.h"

void AMiamiReview::District()
{
    const uint32 Road=0x42464c, Pale=0xf5ebd0, Teal=0x127b7c, Aqua=0x63d4bb, Ink=0x15313b,
        Coral=0xe36846, Sun=0xffb942, Steel=0x385059, Glass=0x23505b, Concrete=0xbcbab1, White=0xf5ffff;
    auto Box=[&](double X,double Y,double Z,double A,double B,double C,uint32 Color,bool Solid=false,double Glow=0.)
    {
        Shape(0,{X,Y,Z+C*.5},{A,B,C},Color,Solid,FRotator::ZeroRotator,Glow);
    };
    auto Sign=[&](FVector Point,const TCHAR* Caption,float Size,double Yaw,FColor Color)
    {
        auto* Text=NewObject<UTextRenderComponent>(this);
        Text->SetupAttachment(GetRootComponent());
        Text->SetHorizontalAlignment(EHTA_Center);
        Text->SetVerticalAlignment(EVRTA_TextCenter);
        Text->SetWorldSize(Size);
        Text->SetTextRenderColor(Color);
        Text->SetText(FText::FromString(Caption));
        Text->SetRelativeLocationAndRotation(Point,FRotator(0,Yaw,0));
        Text->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Text->RegisterComponent();
    };
    // Metres 500 x 500. The barrier starts at the outer edge, not inside the floor.
    Box(0,0,-80,50000,50000,80,Road,true);
    for(int S:{-1,1})
    {
        Box(S*25010,0,0,20,50000,305,Teal,true);
        Box(0,S*25010,0,50000,20,305,Teal,true);
        Box(S*24970,0,1,55,50000,2,Sun);
        Box(0,S*24970,1,50000,55,2,Sun);
    }
    FRandomStream R(50008);
    for(int I=-4;I<=4;++I)
    {
        for(int J=-4;J<=4;++J)
        {
            if(J==0 && I>=-1 && I<=0) continue;
            const int X=I*5500,Y=J*5500;
            Box(X,Y,0,4220,4230,14,0x939fa1,true);
            for(int A:{-1,1}) for(int B:{-1,1})
            {
                const int H=R.RandRange(2,8)*340;
                const int XX=X+A*970,YY=Y+B*962;
                const int W=R.RandRange(1310,1810);
                if(R.FRand()<.15f)
                {
                    Box(XX,YY,14,1590,1600,25,0x577a65,true);
                    for(int K=-1;K<=1;++K) Shape(1,{double(XX+K*410),double(YY),295},{480,530,465},0x387762);
                    continue;
                }
                Box(XX,YY,14,1650,W,H,R.FRand()<.5f?0xa9b8bb:0x85969d,true);
                Box(XX,YY,H+14,1680,W+36,54,0xc3ceca);
                Box(XX+340,YY,H+68,420,615,190,0x79878c);
                for(int K=310;K<H;K+=340) Box(XX,YY,K,1660,W+10,24,0x61787c);
            }
            for(int K=-4;K<=4;++K)
            {
                Box(X+K*560,Y+2750,.5,275,14,1,Pale);
                Box(X+2750,Y+K*560,.5,14,275,1,Pale);
            }
        }
    }
    // Port avenue. Repeated bays are assembled from separate trim, glass, door and shade modules.
    auto Palm=[&](double X,double Y,double H)
    {
        Shape(2,{X,Y,H*.5},{33,33,H},0x77523e,true);
        for(double K=40;K<H;K+=33) Shape(2,{X,Y,K},{36,36,6},0x967255);
        for(int K=0;K<15;++K)
        {
            const double A=K*137.5,T=FMath::DegreesToRadians(A);
            const double L=K<9?132.:90.;
            const FVector Axis(FMath::Cos(T),FMath::Sin(T),0);
            const FVector Root=FVector(X,Y,H)+Axis*L*.55;
            const uint32 Leaf=K%3==0?0x57974a:K%3==1?0x267052:0x378755;
            Shape(1,Root+FVector(0,0,27),{L*1.35,48,15},Leaf,false,FRotator(K<9?19:45,A,0));
            Shape(1,FVector(X,Y,H)+Axis*(L*1.55)+FVector(0,0,K<9?8:65),{L*1.43,58,12},Leaf,false,FRotator(K<9?-30:0,A,0));
            for(int J=0;J<6;++J) for(int S:{-1,1})
            {
                const double Q=J*.2;
                Shape(1,FVector(X,Y,H)+Axis*(L*(1.12+Q))+FVector(0,0,(K<9?33-72*Q:70)-15),
                    {105-30*Q,13,7},Leaf,false,FRotator(-43,A+S*38,0));
            }
        }
    };
    for(int S:{-1,1})
    {
        Box(-5420,S*873,0,4200,512,14,Concrete,true);
        for(int I=0;I<21;++I)
        {
            const double X=-7420+I*200;
            Box(X,S*610,0,198,26,17,I%5==1?Sun:Pale,true);
            Box(X,S*865,14,2,475,1,Steel);
            Box(X,S*583,.5,196,10,1,Pale);
        }
        for(int I=0;I<4;++I)
        {
            if(S==1 && I==0) continue;
            const double X=-7010+I*1040;
            const uint32 Color=I%3==0?0xf9be98:I%3==1?0x82cabd:Pale;
            const double H=I%2?1240:940;
            Box(X,S*1670,0,1032,1140,H,Color,true);
            for(int F=0;F<3+(I%2);++F)
            {
                const double Z=F*300;
                Box(X,S*1065,Z+287,1045,118,27,Pale);
                for(int B=-1;B<=1;++B)
                {
                    const double U=X+B*314;
                    Box(U,S*1090,Z+37,253,26,221,Ink);
                    Box(U,S*1071,Z+48,232,18,195,Glass);
                    for(int D:{-1,1}) Box(U+73*D,S*1059,Z+47,7,9,198,Pale);
                    Box(U,S*1059,Z+184,228,10,8,Pale);
                    Box(U,S*1055,Z+35,266,59,15,Pale);
                    if(F>0)
                    {
                        Box(U,S*1000,Z+32,274,212,16,Concrete);
                        for(int J=-4;J<=4;++J) Box(U+31*J,S*902,Z+48,5,6,95,Teal);
                        Box(U,S*902,Z+141,277,8,7,Teal);
                    }
                }
            }
            for(int J=-9;J<=9;++J)
                Shape(0,{X+J*52,S*972.,275},{52,235,20},J%2==0?Pale:I%2?Coral:Teal,false,FRotator(0,0,-S*12));
            Box(X,S*1090,H,1040,44,55,Teal);
            Box(X,S*1640,H,431,518,110,Steel);
            Sign({X,S*1042.,352},I%2?TEXT("CASA   MAR"):TEXT("BAHIA   CLUB"),46,-S*90,FColor::White);
        }
        for(int J=0;J<5;++J)
        {
            const double X=-7320+J*770+S*105;
            Box(X,S*722,14,195,162,44,0xd18d66,true);
            Box(X,S*722,58,205,172,10,Pale);
            Box(X,S*722,68,181,145,5,0x473527);
            Palm(X,S*722,425+R.RandRange(0,210));
            for(int B=0;B<9;++B) Shape(1,{X+R.FRandRange(-80,80),S*722.+R.FRandRange(-65,65),85},{60,55,58},0x488d51);
        }
        for(int J=0;J<3;++J)
        {
            const double X=-6880+1370*J;
            Shape(2,{X,S*628.,250},{14,14,493},Ink,true);
            Box(X,S*545,490,18,180,13,Steel);
            Box(X,S*460,478,54,97,16,Ink);
            Box(X,S*460,473,46,87,6,0xffe6ad,false,4);
            Box(X,S*637,271,8,90,160,S==1?Coral:Teal);
            Sign({X-6,S*637.,356},TEXT("08"),44,180,FColor::White);
        }
    }
    for(int I=0;I<9;++I) Box(-7120+360*I,0,.4,166,13,1,Sun);
    for(int I=-5;I<=5;++I) Box(-4840,I*101,.5,336,56,1,Pale);
    // Dock shed. Two open portal frames on the same accessible centreline.
    Box(-2600,0,-2,2600,2350,3,0x939a96);
    for(int S:{-1,1})
    {
        Box(-2600,S*1140,0,2600,34,760,Teal,true);
        Box(-2600,S*1115,0,2600,30,180,Ink);
        for(int I=0;I<6;++I)
        {
            const double X=-3880+I*510;
            Box(X,S*1065,0,40,59,714,Steel,true);
            Box(X,S*1065,0,55,72,102,Sun);
            Box(X,S*1054,455,374,27,176,Glass);
            for(int J=-3;J<=3;++J) Box(X+J*58,S*1035,455,8,18,178,Pale);
            Box(X,S*1035,530,380,14,9,Concrete);
            Shape(0,{X,S*551.,737},{48,1170,39},Ink,false,FRotator(0,0,S*8));
            Box(X,0,610,44,2200,35,Steel);
            Box(X,S*380,595,47,318,12,Ink);
            Box(X,S*380,587,38,295,9,0xfff4df,false,6);
            Box(X,S*1000,367,28,21,145,Sun);
        }
        Shape(0,{-2600.,S*573.,760},{2700,1185,26},Steel,true,FRotator(0,0,S*8));
        Box(-2600,S*275,1,2530,13,1,Sun);
        Box(-2500,S*281,1,2480,3,1,Pale);
        for(int X:{-3900,-1300})
        {
            Box(X,S*752,0,48,808,692,Teal,true);
            Box(X,S*752,0,60,810,107,Ink);
            for(int K=0;K<21;++K) Box(X-28,S*(380+K*38),107,14,7,560,0x229391);
            Box(X,S*352,0,87,42,502,Ink,true);
            Box(X-51,S*352,0,24,46,502,Sun);
            for(int K=0;K<6;++K) Shape(0,{X-66.,S*352.,20.+40*K},{7,49,20},Ink,false,FRotator(0,0,S*25));
            Shape(2,{X-111.,S*289.,58},{24,24,116},Sun,true);
            Box(X,0,503,64,2310,211,Teal,true);
            Box(X,0,702,120,2400,39,Pale);
            Box(X-42,0,492,120,750,28,Ink);
            Box(X-80,0,487,25,644,6,0xffedb2,false,4);
        }
        for(int I=0;I<9;++I)
        {
            const double X=-3610+I*260;
            Box(X,S*261,1,116,8,1,Pale);
        }
    }
    for(int X:{-3900,-1300})
    {
        Box(X-51,0,531,18,921,148,Ink);
        Sign({X-67.,0,606},X==-3900?TEXT("PIER  08    /    CARGO"):TEXT("EXIT    |    SOUTH QUAY"),74,180,FColor(248,225,164));
    }
    Sign({-3942,760,310},TEXT("08"),264,180,FColor::White);
    Box(-3940,-729,196,26,247,271,Ink,true);
    Box(-3955,-729,212,15,211,237,Glass);
    for(int I=-1;I<=1;++I) Box(-3966,-729+I*55,210,8,5,242,Pale);
    auto Container=[&](double X,double Y,double Z,uint32 Paint)
    {
        Box(X,Y,Z,594,246,264,Paint,true);
        for(int S:{-1,1})
        {
            for(int J=-10;J<=10;++J) Box(X+J*26,Y+S*125,Z+12,12,9,240,Paint);
            for(int J:{0,252}) Box(X,Y+S*125,Z+J,602,14,13,Ink);
            Box(X-302,Y+S*60,Z+9,13,114,245,Paint);
            for(int J:{26,92}) Box(X-314,Y+S*J,Z+14,9,7,231,Concrete);
            Box(X-316,Y+S*58,Z+108,9,76,6,Steel);
            Box(X+S*297,Y,Z,16,260,267,Steel);
            Sign({X,Y+S*132,Z+161},TEXT("MAR  /  08"),42,S*90,FColor::White);
        }
        Box(X-320,Y+61,Z+154,5,54,31,Sun);
    };
    Container(-3190,670,1,Coral);
    Container(-3190,670,268,Teal);
    Container(-1900,-697,1,Sun);
    Container(-4350,-1390,0,Coral);
    Container(230,1070,0,Teal);
    for(int S:{-1,1})
        for(int J=0;J<3;++J)
        {
            const double X=(S>0?-2210:-3530)+J*215;
            for(int K=0;K<(J==1?2:1);++K)
            {
                const double Z=K*159+2;
                Box(X,S*550,Z,180,166,153,0xad7649,true);
                for(int T:{-1,1})
                {
                    Box(X+T*68,S*550,Z,15,171,153,0x795438);
                    Box(X-92,S*550+T*64,Z,10,14,153,0xe6b77c);
                }
                Box(X-98,S*550,Z+86,4,65,41,Pale);
                Box(X-102,S*550,Z+90,4,55,8,Ink);
            }
        }
    for(int S:{-1,1})
    {
        Box(-650,S*432,0,424,12,4,Aqua,false,2);
        Box(-650,S*458,0,52,52,311,Ink,true);
        Box(-650,S*458,100,58,58,207,Aqua,false,2);
        Palm(-435,S*829,611);
        Box(920,S*1117,0,120,2217,247,Pale,true);
    }
    Box(-650,0,310,52,973,86,Ink);
    Sign({-680,0,352},TEXT("EXTRACTION     /     08"),58,180,FColor::White);
    // Closed alcove away from the playable aisle. Inspection uses a dedicated camera.
    Box(-7010,1720,0,30,1050,522,Ink,true);
    Box(-7375,1200,0,742,31,522,Ink,true);
    Box(-7375,2240,0,742,31,522,Ink,true);
    Box(-7375,1720,508,742,1050,15,Steel);
    for(int J=-1;J<=1;++J)
    {
        const double Y=1720+J*243;
        Box(-7032,Y,56,12,231,332,0x243b49);
        Box(-7040,Y,334,4,227,3,J==1?Sun:Aqua,false,1.8);
        for(int I=-7;I<=7;++I) Box(-7040,Y+I*14,71,3,2,248,0x314751);
        Box(-7045,Y,111,12,199,4,Ink);
    }
}
