#include "ClansCharacter.h"
#include "MiamiReview.h"
#include "Camera/CameraTypes.h"
#include "GameFramework/PlayerController.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"

void AClansCharacter::CalcCamera(float DeltaTime,FMinimalViewInfo& OutResult)
{
    Super::CalcCamera(DeltaTime,OutResult);
    if (!Inventory || !Inventory->bOpen)
    {
        if(auto* Site=AMiamiReview::Find(GetWorld())) Site->View(OutResult);
        return;
    }
    // Keep the collision probe at torso height. Frame the pawn above the grid
    // using the projection, independently of zoom and floor height.
    const FVector Focus=GetActorLocation()+FVector(0,0,bIsCrouched ? 0.f : 3.f);
    FRotator Rot(-6,GetActorRotation().Yaw+Inventory->Yaw,0);
    const auto Probe=FCollisionShape::MakeSphere(8);
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(InventoryCamera),false,this);
    float Best=-1;
    for (float Offset : {0.f,45.f,-45.f,90.f,-90.f,135.f,-135.f,180.f})
    {
        const FRotator Angle(Rot.Pitch,Rot.Yaw+Offset,0);
        const FVector Wanted=Focus-Angle.Vector()*Inventory->Distance;
        FHitResult Hit;
        const bool Block=GetWorld()->SweepSingleByChannel(Hit,Focus,Wanted,FQuat::Identity,ECC_Camera,Probe,Query);
        const float Travel=Block ? Hit.Distance : Inventory->Distance;
        if (Travel>Best)
        {
            Best=Travel;
            OutResult.Location=Block?Hit.Location:Wanted;
            OutResult.Rotation=Angle;
        }
        if (Best>=Inventory->Distance*.8f) break;
    }
    OutResult.OffCenterProjectionOffset.Y=-.38f;
    OutResult.FOV=78;
}

void UClansInventoryComponent::Toggle()
{
    auto* P=Player();
    if (bOpen) {Close();return;}
    if (P->IsMenuOpen() || P->bDriving) return;
    auto* PC=Cast<APlayerController>(P->GetController());
    if (!PC || !P->IsLocallyControlled() || !P->Health->IsAlive()) return;
    P->Combat->InputAction(EClansAction::Stop);
    P->StopJumping();
    bOpen=true;
    PC->SetShowMouseCursor(true);
    PC->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
}
void UClansInventoryComponent::Close()
{
    if (!bOpen) return;
    bOpen=false; Selected=Context=-1;
    Orbit=bDragging=bDown=bRight=false;
    if (auto* PC=Cast<APlayerController>(Player()->GetController()))
    {
        PC->SetShowMouseCursor(false);
        PC->SetInputMode(FInputModeGameOnly());
    }
}

namespace
{
    FLinearColor GradeColor6(int Tier)
    {
        const FLinearColor Colors[]={FLinearColor(0.61f,0.69f,0.74f),FLinearColor(0.18f,0.84f,0.42f),FLinearColor(0.17f,0.53f,1),
            FLinearColor(0.68f,0.35f,1),FLinearColor(1,0.62f,0.12f),FLinearColor(1,0.16f,0.12f),FLinearColor(0.66f,0.7f,0.72f)};
        return Colors[FMath::Clamp(Tier,0,6)];
    }
}

void UClansInventoryComponent::Appearance()
{
    if (PackTier<0) { if (PackModel) PackModel->SetVisibility(false);return; }
    auto* P=Player();
    if (!PackModel)
    {
        PackModel=NewObject<UStaticMeshComponent>(P);
        PackModel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        PackModel->SetGenerateOverlapEvents(false);
        PackModel->SetupAttachment(P->GetMesh(),TEXT("spine_03"));
        UStaticMesh* DayBag=nullptr;
        if (P->GetWorld()->GetMapName().EndsWith(TEXT("L_Miami500_Coast")))
            DayBag=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/CLANS/Coral/SM_Coral_PA_Daypack.SM_Coral_PA_Daypack"));
        PackModel->SetStaticMesh(DayBag ? DayBag : LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
        if (DayBag) PackModel->ComponentTags.Add(TEXT("CoastBag"));
        PackModel->SetAbsolute(false,true,true);
        PackModel->RegisterComponent();
        if (!DayBag) PackModel->CreateDynamicMaterialInstance(0,LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")));
    }
    PackModel->SetVisibility(!P->Armor->Finish);
    PackModel->SetWorldLocation(P->GetMesh()->GetSocketLocation(TEXT("spine_03"))+
        P->GetActorRotation().RotateVector(FVector(-21,0,15)));
    PackModel->SetWorldRotation(P->GetActorRotation());
    if (PackModel->ComponentHasTag(TEXT("CoastBag")))
    {
        PackModel->SetWorldScale3D(FVector(1.f+.025f*PackTier));
        return;
    }
    PackModel->SetWorldScale3D(FVector(0.14f,0.29f,.26+.03*PackTier));
    if (auto* M=Cast<UMaterialInstanceDynamic>(PackModel->GetMaterial(0)))
        M->SetVectorParameterValue(TEXT("Base Color"),GradeColor6(PackTier)*.22f);
}

void UClansInventoryComponent::Draw(AClansHUD* HUD,UCanvas* Screen)
{
    const double Start=FPlatformTime::Seconds();
    auto* PC=Cast<APlayerController>(Player()->GetController());
    if (!PC || !Screen || !HUD || !bOpen) return;
    const float S=FMath::Min(Screen->SizeX/1280.f,Screen->SizeY/720.f);
    if (S<=0) return;
    const float O=(Screen->SizeX-1280*S)*.5f;
    const float T=(Screen->SizeY-720*S)*.5f;
    float MX=-1,MY=-1;
    PC->GetMousePosition(MX,MY);
    FVector2D Mouse((MX-O)/S,(MY-T)/S);
    bool Down=PC->IsInputKeyDown(SelectKey);
    bool Right=PC->IsInputKeyDown(MenuKey);
#if !UE_BUILD_SHIPPING
    // Exercise the same hit-testing path as player input, without moving the desktop pointer.
    if (FParse::Param(FCommandLine::Get(),TEXT("C6View")))
    {
        Down=(Frames>=10 && Frames<16) || (Frames>=24 && Frames<30);
        Right=Frames==20;
        Mouse=Frames>=10 && Frames<13 ? FVector2D(80,470) :
            Frames>=13 && Frames<=21 ? FVector2D(1110,275) : FVector2D(Frames>=24 && Frames<30 ? 630+(Frames-24)*9 : 635,280);
        if (Frames==32) UE_LOG(LogTemp,Display,TEXT("C6_ROTATE %s"),Yaw>170?TEXT("PASS"):TEXT("FAIL"));
        if (Frames==18) UE_LOG(LogTemp,Display,TEXT("C6_DRAG %s"),At(Pocket+1) && At(Pocket+1)->Qty==3 ? TEXT("PASS"):TEXT("FAIL"));
        if (Frames==22) {UE_LOG(LogTemp,Display,TEXT("C6_CONTEXT %s"),Context==Pocket+1 ? TEXT("PASS"):TEXT("FAIL"));Context=-1;Selected=-1;}
    }
#endif
    const bool Pressed=Down && !bDown;
    const bool Released=!Down && bDown;
    const bool Menu=Right && !bRight;
    bDown=Down; bRight=Right;
    const FLinearColor White(.94f,.96f,.95f),Muted(.60f,.70f,.75f),Accent(.54f,.95f,.77f);
    const FLinearColor Panel(.008f,.016f,.024f,.91f),Tile(.038f,.056f,.071f,.91f),Dim(.1f,.14f,.16f);
    auto Rect=[&](float X,float Y,float W,float H,FLinearColor C){HUD->DrawRect(C,O+X*S,T+Y*S,W*S,H*S);};
    auto Text=[&](FString V,float X,float Y,FLinearColor C,float Size=1.f)
    {
        HUD->DrawText(V,C,O+X*S,T+Y*S,GEngine->GetMediumFont(),S*Size);
    };
    auto Hit=[&](float X,float Y,float W,float H){return Mouse.X>=X && Mouse.Y>=Y && Mouse.X<X+W && Mouse.Y<Y+H;};
    auto Icon=[&](EClansKind K,float X,float Y,FLinearColor C)
    {
        using Kind=EClansKind;
        auto B=[&](float A,float D,float W,float H){Rect(X+A,Y+D,W,H,C);};
        switch(K)
        {
        case Kind::Medical:B(0,7,22,7);B(7,0,7,21);break;
        case Kind::Adrenaline: B(9,0,4,22);B(4,4,14,10);B(6,0,10,2);break;
        case Kind::Ammo: for(int I=0;I<3;++I){B(7*I,4,5,15);B(7*I+1,1,3,3);}break;
        case Kind::Weapon: B(-3,6,25,7);B(0,13,5,7);B(12,13,5,5);B(22,8,6,3);break;
        case Kind::Bag: B(1,4,20,16);B(5,1,12,3);Rect(X+4,Y+11,14,2,Tile);break;
        case Kind::Helmet: B(2,6,18,8);B(5,3,12,3);B(0,14,22,3);break;
        case Kind::Vest: B(1,1,6,6);B(15,1,6,6);B(1,7,20,14);break;
        case Kind::Key: B(1,3,10,10);B(9,8,13,4);B(18,12,4,5);Rect(X+4,Y+6,4,4,Tile);break;
        case Kind::Plate: B(0,2,18,16);B(3,19,18,2);break;
        case Kind::Mod: B(3,2,16,16);Rect(X+6,Y+5,10,10,Tile);B(0,18,22,3);break;
        case Kind::Gold:B(1,12,20,7);B(5,4,12,6);break;
        default:B(2,2,18,18);Rect(X+5,Y+5,12,12,Tile);B(8,8,6,6);break;
        }
    };
    const TCHAR* Grade[]={TEXT("Обычный"),TEXT("Зелёный"),TEXT("Синий"),TEXT("Фиолетовый"),TEXT("Золотой"),TEXT("Красный"),TEXT("Стандарт")};
    const TCHAR* Kinds[]={TEXT("Оружие"),TEXT("Боезапас"),TEXT("Модуль"),TEXT("Бронежилет"),TEXT("Шлем"),TEXT("Пластина"),
        TEXT("Сумка"),TEXT("Медицина"),TEXT("Адреналин"),TEXT("Товар"),TEXT("Ценность"),TEXT("Электроника"),TEXT("Золото"),
        TEXT("Украшение"),TEXT("Ключ"),TEXT("Сейф"),TEXT("Груз"),TEXT("Инструмент"),TEXT("Охрана"),TEXT("Ресурс"),TEXT("Недвижимость"),TEXT("Транспорт"),TEXT("Внешность")};
    auto Line=[&](float X,float Y,float W){Rect(X,Y,W,1,Dim);};
    Rect(-O/S,-T/S,Screen->SizeX/S,Screen->SizeY/S,FLinearColor(.005f,.012f,.02f,.27f));
    Rect(32,23,344,351,Panel); Rect(904,23,344,351,Panel);
    Text(TEXT("ИНВЕНТАРЬ"),54,40,White,1.55f);
    Text(TEXT("01   /   ЭКИПИРОВКА"),54,81,Accent,.87f);
    Text(TEXT("02   /   ОРУЖИЕ"),925,42,Accent);
    Text(TEXT("03   /   ЗАЩИЩЁННЫЙ КАРМАН"),925,222,Accent,.91f);
    int Hover=-1;
    auto Slot=[&](int Pos,float X,float Y,float W,float H,FString Title)
    {
        const auto* Cell=At(Pos);
        if (!Cell) return;
        const auto* D=Def(Cell->Type);
        const bool Hot=Hit(X,Y,W,H);
        if (Hot) Hover=Pos;
        const auto Color=D?GradeColor6(int(D->Grade)):Muted;
        Rect(X,Y,W,H,Hot || Pos==Selected?Dim:Tile);
        if (D) Rect(X,Y+H-3,W,3,Color);
        if (Pos==Selected || Hot) Rect(X,Y,W,2,Accent);
        const bool Wide=!Title.IsEmpty();
        if (Wide) Text(Title,X+56,Y+8,Muted,.85f);
        if (D)
        {
            if (D->Id==TEXT("Energy"))
            {
                const float EY=Y+(Wide?23:9);
                HUD->DrawLine(O+(X+27)*S,T+EY*S,O+(X+18)*S,T+(EY+11)*S,Color,4*S);
                Rect(X+17,EY+9,15,4,Color);
                HUD->DrawLine(O+(X+30)*S,T+(EY+11)*S,O+(X+20)*S,T+(EY+22)*S,Color,4*S);
            }
            else if (D->Icon) HUD->DrawTextureSimple(D->Icon,O+(X+10)*S,T+(Y+6)*S,24*S/FMath::Max(1,D->Icon->GetSizeX()));
            else Icon(D->Kind,X+13,Y+(Wide?23:9),Color);
            if (Wide)
            {
                const FString Caption=D->Kind==EClansKind::Helmet || D->Kind==EClansKind::Vest ?
                    FString(Grade[int(D->Grade)]) : D->Title;
                Text(Caption,X+56,Y+29,White,1.12f);
                if (Cell->Maximum>0) Text(FString::Printf(TEXT("%.0f%%"),100*Cell->Condition/Cell->Maximum),X+W-60,Y+29,Color);
            }
            else
            {
                if (W>85) Text(D->Title.Left(15),X+9,Y+H-23,White,.86f);
                if (D->Stack>1) Text(FString::FromInt(Cell->Qty),X+W-30,Y+6,White);
            }
            if (Cell->Id==Reservation) Rect(X,Y,W,4,Accent);
        }
        else if (Wide) Text(TEXT("Свободно"),X+56,Y+29,Muted);
        else Text(FString::Printf(TEXT("%02d"),1+Pos%50),X+9,Y+7,Muted,.8f);
    };
    Slot(Head,52,111,304,68,TEXT("ШЛЕМ"));
    Slot(Vest,52,188,304,68,TEXT("БРОНЕЖИЛЕТ"));
    Slot(Backpack,52,265,304,68,TEXT("СУМКА"));
    Slot(Main,924,72,304,65,TEXT("ОСНОВНОЕ"));
    Slot(Side,924,145,304,65,TEXT("ДОПОЛНИТЕЛЬНОЕ"));
    const int Columns=FMath::Max(1,Secure.Cells.Num());
    for(int I=0;I<Secure.Cells.Num();++I) Slot(Pocket+I,924+I*310.f/Columns,250,310.f/Columns-6,64,TEXT(""));
    Text(TEXT("Сохраняется при гибели"),925,329,Muted,.9f);
    Rect(32,395,1216,303,Panel);
    int Occupied=0,Total=0;
    for(const auto& X:Bag.Cells){Occupied+=!X.Empty(); Total+=X.Qty;}
    Text(TEXT("04   /   СУМКА"),52,411,Accent);
    Text(FString::Printf(TEXT("%d / %d ячеек     •     %d шт."),Occupied,Bag.Cells.Num(),Total),237,411,White);
    Text(TEXT("ЛКМ   Перенос      ПКМ   Действия      TAB   Закрыть"),802,411,Muted,.93f);
    Line(52,441,1174);
    if (!Occupied) Text(TEXT("Сумка пуста"),555,411,Muted);
    const int Rows=FMath::Max(1,(Bag.Cells.Num()+9)/10);
    const float H=FMath::Min(74.f,238.f/Rows);
    for(int I=0;I<Bag.Cells.Num();++I) Slot(I,52+118*(I%10),450+H*(I/10),112,H-4,TEXT(""));
    Rect(459,23,362,29,Panel);
    Text(TEXT("Мышь   Поворот     /     Колесо   Масштаб"),478,29,White,.9f);
    if (PC->WasInputKeyJustPressed(EKeys::MouseScrollUp)) Distance=FMath::Max(145.f,Distance-24);
    if (PC->WasInputKeyJustPressed(EKeys::MouseScrollDown)) Distance=FMath::Min(580.f,Distance+24);
    if (Reservation.IsValid())
    {
        const auto* Pending=At(Locate(Reservation));
        if (Pending && Def(Pending->Type))
        {
            Rect(32,343,344,31,Panel);
            Text(TEXT("Используется  •  ")+Def(Pending->Type)->Title,52,347,Accent,.87f);
        }
    }
    if (MessageUntil>GetWorld()->GetTimeSeconds())
    {
        Rect(459,23,362,32,FLinearColor(.008f,.016f,.024f));
        Text(Message,478,29,Accent);
    }
    const bool WasMenu=Context>=0;
    if (Menu)
    {
        Context=At(Hover) && !At(Hover)->Empty()?Hover:-1;
        Selected=Context; ContextPoint=Mouse;
        ContextRevision=Version;
        ContextId=At(Context)?At(Context)->Id:FGuid();
    }
    if (Context>=0 && (!At(Context) || At(Context)->Id!=ContextId || Version!=ContextRevision)) Context=-1;
    if (Context>=0)
    {
        using Op=EClansTxn;
        const auto* X=At(Context);
        auto* D=Def(X->Type);
        if (!D) {Context=-1;return;}
        float X0=FMath::Clamp(float(ContextPoint.X),30.f,978.f);
        float Y0=FMath::Clamp(float(ContextPoint.Y),20.f,382.f);
        int Choice=-1;
        Op Chosen=Op::Move;
        auto Entry=[&](FString Label,Op Act,int N=0)
        {
            const bool Over=Hit(X0,Y0,265,32);
            Rect(X0,Y0,265,32,Over?Dim:FLinearColor(.012f,.027f,.036f));
            Text(Label,X0+14,Y0+7,Over?Accent:White,.97f);
            if (Over && Pressed) {Choice=N;Chosen=Act;}
            Y0+=32;
        };
        Entry(TEXT("Осмотреть"),Op::Move);
        if (D->bUse) Entry(TEXT("Использовать"),Op::Use);
        if (D->bWear && Context!=Backpack) Entry(Context>=Head?TEXT("Снять"):TEXT("Экипировать"),Op::Wear);
        if (X->Qty>1) Entry(TEXT("Разделить пополам"),Op::Split);
        if (D->Stack>1) Entry(TEXT("Объединить"),Op::Merge);
        if (Context<Head && (Context>=Pocket || D->Secure())) Entry(Context>=Pocket?TEXT("В сумку"):TEXT("В карман"),Op::Transfer);
        if (X->Gun.Definition)
        {
            for(int I=0;I<Player()->TestMods.Num();++I)
            {
                const FName Id=Player()->TestMods[I].Id;
                const auto* Mod=Def(Id);
                if (Mod && X->Gun.Definition->Compatible.Contains(Id))
                    Entry(FString(X->Gun.Installed.Contains(Id)?TEXT("Снять • "):TEXT("Установить • "))+Mod->Title,Op::Modify,I);
            }
        }
        if (D->bDrop && !X->Locked() && Context<Head) Entry(TEXT("Выбросить"),Op::Drop);
        if (Pressed)
        {
            if (Choice>=0 && Chosen!=Op::Move) Send(Chosen,Context,-1,Choice);
            Context=-1;
        }
    }
    if (Pressed && !WasMenu)
    {
        Selected=Hover; Anchor=Mouse;
        DragRevision=Version;
        DragId=At(Hover)?At(Hover)->Id:FGuid();
        Orbit=Hover<0 && Hit(376,0,528,395);
    }
    if (Orbit && Down)
    {
        Yaw+=float(Mouse.X-Anchor.X)*.55f; Anchor=Mouse;
    }
    if (Down && DragId.IsValid() && (Mouse-Anchor).Size()>5) bDragging=true;
    if (bDragging && Down)
    {
        Rect(Mouse.X-22,Mouse.Y-20,44,40,Panel);
        const auto* Source=At(Locate(DragId));
        if (Source && Def(Source->Type)) Icon(Def(Source->Type)->Kind,Mouse.X-10,Mouse.Y-10,Accent);
    }
    if (Released)
    {
        const int From=Locate(DragId);
        if (bDragging && DragRevision==Version && From>=0 && Hover>=0 && From!=Hover)
            Send(EClansTxn::Move,From,Hover,PC->IsInputKeyDown(EKeys::LeftShift)?1:0);
        bDragging=Orbit=false; DragId.Invalidate();
    }
    const int Inspect=Hover>=0 ? Hover : Selected;
    const auto* X=At(Inspect);
    if (X && !X->Empty() && Context<0 && !bDragging && !Orbit)
    {
        if (const auto* D=Def(X->Type))
        {
            const auto Tint=GradeColor6(int(D->Grade));
            const float X0=Mouse.X<640?904:32;
            Rect(X0,23,344,351,FLinearColor(.009f,.018f,.027f));
            Rect(X0,23,344,4,Tint);
            Icon(D->Kind,X0+22,50,Tint);
            Text(D->Title,X0+60,45,White,1.28f);
            float Y=86;
            auto Info=[&](FString Label){Text(Label,X0+20,Y,White,.95f); Y+=23;};
            Info(FString(Kinds[int(D->Kind)])+TEXT("   /   ")+Grade[int(D->Grade)]);
            Info(D->Description.Left(34));
            if (D->Kind==EClansKind::Key) Info(FString::Printf(TEXT("Применений  %d"),X->Uses));
            if (D->Kind==EClansKind::Mod || D->Kind==EClansKind::Ammo)
            {
                FString Fits=TEXT("Совместимо   ");
                for(FName Name:D->Compatible) Fits+=Name.ToString()+TEXT("  ");
                Info(Fits);
            }
            Line(X0+20,Y,300);Y+=8;
            Info(FString::Printf(TEXT("%d шт.      %d DD / шт."),X->Qty,D->Price));
            if (X->Maximum>0) Info(FString::Printf(TEXT("Прочность  %.0f / %.0f"),X->Condition,X->Maximum));
            if (D->bUse) Info(FString::Printf(TEXT("%.1f с     Применений  %d"),D->Seconds,X->Qty*X->Uses));
            if (D->Kind==EClansKind::Bag) Info(FString::Printf(TEXT("Вместимость   %d"),10*(1+int(D->Grade))));
            if (X->Armor.Spec) Info(FString::Printf(TEXT("Защита %.0f%%   Слотов %d"),X->Armor.Spec->Fraction*100,X->Armor.Plates.Num()));
            if (auto* Gun=X->Gun.Definition.Get())
            {
                // A fixed-scale side view uses the same procedural parts as the training model.
                for (const FClansShape& Part:Gun->Shapes)
                    Rect(X0+208+float(Part.Center.X-Part.Size.X*.5)*2,
                         59-float(Part.Center.Z+Part.Size.Z*.5)*1.5f,
                         float(Part.Size.X)*2,float(Part.Size.Z)*1.5f,
                         Part.Color.R+Part.Color.G+Part.Color.B>.5f?Tint:Muted);
                Info(FString::Printf(TEXT("Урон %.0f    Заряд %d / %d"),Gun->Damage,X->Gun.Loaded,Gun->MagazineSize));
                for(const auto& Id:Gun->Compatible)
                    if (Def(Id)) Info(Def(Id)->Title+(X->Gun.Installed.Contains(Id)?TEXT("   •   установлен"):TEXT("   •   свободно")));
            }
            const auto* Equipped=At(D->Slot);
            if (Equipped && !Equipped->Empty() && Equipped!=X && Def(Equipped->Type))
                Info(FString::Printf(TEXT("Надето   %s  %.0f"),*Def(Equipped->Type)->Title,Equipped->Condition));
            Info(X->Locked()?TEXT("Привязано к аккаунту"):D->Secure()?TEXT("Можно в карман"):TEXT("Карман недоступен"));
        }
    }
    ProfileTime+=FPlatformTime::Seconds()-Start;
    if (++Frames==120) UE_LOG(LogTemp,Display,TEXT("C6_HUD CPU_ms=%.4f frames=120"),1000*ProfileTime/120);
}

