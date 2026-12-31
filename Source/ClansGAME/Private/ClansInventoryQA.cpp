#include "ClansCharacter.h"
#if !UE_BUILD_SHIPPING
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/DamageType.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "UnrealClient.h"

void UClansInventoryComponent::QA(float Delta)
{
    static const bool HomeTest=FParse::Param(FCommandLine::Get(),TEXT("C10Home"));
    if (HomeTest) {HomeQA(Delta);return;}
    static const bool Walk=FParse::Param(FCommandLine::Get(),TEXT("C8Walk"));
    if (Walk) { WalkQA(Delta); return; }
    static const bool Raid=FParse::Param(FCommandLine::Get(),TEXT("C8Raid"));
    if (Raid) { RaidQA(Delta); return; }
    static const bool Loot=FParse::Param(FCommandLine::Get(),TEXT("C7Loot"));
    if (Loot) { LootQA(Delta); return; }
    static const bool Screen=FParse::Param(FCommandLine::Get(),TEXT("C6View"));
    static const bool Solo=FParse::Param(FCommandLine::Get(),TEXT("C6Solo"));
    static const bool Network=FParse::Param(FCommandLine::Get(),TEXT("C6Net"));
    static const bool Driver=FParse::Param(FCommandLine::Get(),TEXT("C6Driver"));
    static const bool Before=FParse::Param(FCommandLine::Get(),TEXT("C6Before"));
    static const bool After=FParse::Param(FCommandLine::Get(),TEXT("C6After"));
    if (!(Screen || Solo || Network || Before || After)) return;
    auto* P=Player();
    auto Check=[](int N,bool Ok)
    {
        UE_LOG(LogTemp,Display,TEXT("C6_CASE %d %s"),N,Ok?TEXT("PASS"):TEXT("FAIL"));
    };
    auto Find=[&](FName Name)
    {
        return Bag.Cells.IndexOfByPredicate([Name](const auto& X){return X.Type==Name;});
    };
    if ((Before || After) && P->IsLocallyControlled() && Worn.Cells.Num()==5)
    {
        Clock+=Delta;
        if (Before && Clock>1 && !Phase)
        {
            Send(EClansTxn::Transfer,Find(TEXT("SmallKit")));
            ++Phase;
        }
        if (Before && Phase==1 && At(Pocket) && At(Pocket)->Qty==5)
        {
            Send(EClansTxn::Use,Find(TEXT("Adrenaline")));
            ++Phase;
        }
        if (Before && !Reservation.IsValid()) return;
        if (At(Pocket) && At(Pocket)->Qty==5 && (Before || Clock>2))
        {
            Check(34,Before ? Reservation.IsValid() : !Reservation.IsValid() && Count(TEXT("Adrenaline"))==3 && !P->Medicine->Active());
            UE_LOG(LogTemp,Display,TEXT("C6_REJOIN %s %s"),*At(Pocket)->Id.ToString(),*Bag.Id.ToString());
            FPlatformMisc::RequestExit(false);
        }
        return;
    }
    if (Network)
    {
        AClansCharacter* Other=nullptr;
        for(TActorIterator<AClansCharacter> It(GetWorld());It;++It)
            if (*It!=P && It->GetPlayerState()) Other=*It;
        if (!Other || !P->GetPlayerState()) return;
        Clock+=Delta;
        if (!P->HasAuthority() && !P->IsLocallyControlled())
        {
            if (Clock>4 && !Phase)
            {
                Check(32,Bag.Cells.IsEmpty() && Secure.Cells.IsEmpty() && Worn.Cells.IsEmpty() && !Epoch.IsValid());
                ++Phase;
            }
            return;
        }
        if (Worn.Cells.Num()!=5 || !Epoch.IsValid()) return;
        if (!P->HasAuthority() && P->IsLocallyControlled() && !Phase && Clock>1 && Other->Equipment->Items.Num()==2)
        {
            const auto Foreign=Other->Equipment->Items[0].InstanceId;
            UE_LOG(LogTemp,Display,TEXT("C6_FOREIGN %s"),*Foreign.ToString());
            Transact(Epoch,++Sent,Version,Foreign,EClansTxn::Move,Vacant(),0);
            if (Driver)
            {
                const auto Id=At(Find(TEXT("SmallKit")))->Id;
                Transact(Epoch,++Sent,Version,Id,EClansTxn::Transfer,-1,0);
                Transact(Epoch,Sent,Version,Id,EClansTxn::Transfer,-1,0);
                Transact(Epoch,++Sent,Version,Id,EClansTxn::Move,Vacant(),0);
            }
            ++Phase;
        }
        if (!Driver && !P->HasAuthority() && P->IsLocallyControlled() && Phase==1 && Clock>2.7 && Other->Equipment->Items.Num()==2)
        {
            const FGuid Shared=Other->Equipment->Items[0].InstanceId;
            UE_LOG(LogTemp,Display,TEXT("C6_CONFLICT %s"),*Shared.ToString());
            Transact(Epoch,++Sent,Version,Shared,EClansTxn::Modify,-1,0);
            Phase=2;
        }
        if (Driver && !P->HasAuthority() && P->IsLocallyControlled() && Phase==1 && Clock>2.7 && At(Pocket)->Qty==5)
        {
            UE_LOG(LogTemp,Display,TEXT("C6_OWN %s"),*At(Main)->Id.ToString());
            Send(EClansTxn::Modify,Main,-1,0);
            Phase=2;
        }
        if (Clock>5 && Phase<3)
        {
            UE_LOG(LogTemp,Display,TEXT("C6_STATE %s %d %d %d %s %d"),
                *Bag.Id.ToString(),At(Pocket)->Qty,Count(TEXT("SmallKit")),At(Main)->Gun.Loaded,
                *At(Main)->Id.ToString(),Accepted);
            UE_LOG(LogTemp,Display,TEXT("C6_PARTS %d"),At(Main)->Parts.Num());
            Phase=3;
        }
        return;
    }
    if (!P->IsLocallyControlled() || !bReady || GetNetMode()!=NM_Standalone) return;
    Clock+=Delta;
    if (Clock<Next) return;
    auto Outfit=[&](bool Helmet)
    {
        for(TActorIterator<AClansArmorBench> It(GetWorld());It;++It)
            if (It->Offer && It->Offer->Slot==(Helmet?EClansGearSlot::Helmet:EClansGearSlot::Vest)
                && It->Offer->Tier==(Helmet?EClansTier::Blue:EClansTier::Gold)) {Offer(It->Offer);break;}
    };
    auto KeyEvent=[&](FKey Button,bool Held)
    {
        CastChecked<APlayerController>(P->GetController())->InputKey(FInputKeyEventArgs(nullptr,
            FInputDeviceId::CreateFromInternalId(0),Button,Held?IE_Pressed:IE_Released,Held?1.f:0.f,false,FPlatformTime::Cycles64()));
    };
    if (Screen)
    {
        if (Phase==0)
        {
            Outfit(true); Outfit(false); Supply(TEXT("Plate"),5);
            Move(Find(TEXT("SmallKit")),Pocket,2); Next=Clock+1;
        }
        else if (Phase==1) {KeyEvent(ToggleKey,true);Next=Clock+.2f;}
        else if (Phase==2) { KeyEvent(ToggleKey,false);Next=Clock+4; }
        else if (Phase==3)
        {
            Check(2,bOpen && Clock>4 && GetWorld()->TimeSeconds>4);
            Check(3,bOpen && Frames>1 && PackModel && P->Armor->Gear.Vest.Spec);
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("CLANS-v006.png"),true,false);
            Next=Clock+2;
        }
        else if (Phase==4) {KeyEvent(CloseKey,true);Next=Clock+.5f;}
        else {Check(1,!bOpen && Frames>1);FPlatformMisc::RequestExit(false);}
        ++Phase;
        return;
    }
    auto Damage=[&](float N){UGameplayStatics::ApplyDamage(P,N,nullptr,nullptr,UDamageType::StaticClass());};
    Next=Clock+.4f;
    using Op=EClansTxn;
    switch(Phase++)
    {
    case 0:
    {
        auto Base=Snapshot();
        bool Sizes=true;
        for(int I=0;I<5;++I)
        {
            auto X=Make(FName(*FString::Printf(TEXT("Pack%d"),I)));
            Worn.Cells[2]=X; Bag.Id=X.Id;
            Bag.Cells.Reset(); Bag.Cells.SetNum((I+1)*10);
            Sizes &= ValidState(Snapshot());
        }
        FClansDefinition Invalid=*Def(TEXT("AR01"));
        Invalid.Grade=EClansGrade::Red;
        Check(4,Sizes && !Invalid.Valid());
        Load(Base);
        Check(14,Move(Find(TEXT("Pack4")),Backpack,0) && Bag.Cells.Num()==50);
        Check(15,!Move(Find(TEXT("Pack0")),Backpack,0) && Bag.Cells.Num()==50);
        Check(21,TogglePart(Main,TEXT("Lens")) && At(Main)->Parts.Num()==1);
        while(Vacant()>=0) if (!Grant(Make(TEXT("Chip")))) break;
        Check(5,Vacant()<0);
        Check(6,!Grant(Make(TEXT("Key"))));
        Check(22,!TogglePart(Main,TEXT("Lens")) && At(Main)->Parts.Num()==1);
        Load(Base);
        const auto GunId=At(Main)->Id;
        int Place=Vacant();
        Check(11,Move(Main,Place,0) && Move(Place,Main,0) && At(Main)->Id==GunId && At(Main)->Gun.Loaded==12);
        Place=Vacant();
        Check(7,Move(Find(TEXT("Chip")),Place,0) && At(Place)->Type==TEXT("Chip"));
        int Goods=Find(TEXT("Trade"));
        int OtherSlot=Vacant();
        Check(9,Move(Goods,OtherSlot,3) && At(Goods)->Qty==5 && At(OtherSlot)->Id!=At(Goods)->Id);
        Bag.Cells[OtherSlot].Origin=EClansOrigin::Seasonal;
        const bool Separate=!Move(OtherSlot,Goods,0);
        Bag.Cells[OtherSlot].Origin=Bag.Cells[Goods].Origin;
        Check(8,Separate && Move(OtherSlot,Goods,0) && At(Goods)->Qty==8);
        Grant(Make(TEXT("Trade"),5));
        Check(10,!Move(OtherSlot,Goods,4) && At(Goods)->Qty==8);
        Check(23,Move(Find(TEXT("SmallKit")),Pocket,1) && At(Pocket)->Qty==1);
        Check(24,!Move(Find(TEXT("Key")),Pocket+1,0));
        auto Id=Bag.Id;
        const auto SavedKit=At(Pocket)->Id;
        Check(27,Impound() && Bag.Cells.IsEmpty() && At(Pocket)->Id==SavedKit && ReturnBag() && Bag.Id==Id);
        auto* Store=GetWorld()->GetSubsystem<UClansSessionStore>();
        Check(28,Store->Save(TEXT("QA"),Snapshot()));
        FClansLedgerState Copy;
        Check(29,Store->Restore(TEXT("QA"),Copy) && Load(Copy) && At(Main)->Id==GunId && At(Pocket)->Id==SavedKit);
        Copy.Bag.Cells[0]=Copy.Worn.Cells[3];
        Check(33,!Load(Copy) && ValidState(Snapshot()));
        int Paid=Vacant(); Grant(Make(TEXT("Account")));
        Check(35,At(Paid) && !CanTrade(*At(Paid),false) && !CanTrade(*At(Paid),true) && At(Paid)->Wealth(*Def(At(Paid)->Type))==0 && !Execute(Paid,Op::Drop,-1,0) && !Impound() && At(Paid)->Locked());
        Load(Base);
        Outfit(false); Check(12,At(Vest)->Armor.Spec && At(Vest)->Armor.Plates.Num()==5);
        Outfit(true); Check(13,At(Head)->Armor.Spec && At(Head)->Armor.Value>0);
        Supply(TEXT("Plate"),5);
        Send(Op::Use,Find(TEXT("Plate")));
        Next=Clock+3.4f;
        break;
    }
    case 1:
    {
        Check(19,Count(TEXT("Plate"))==4 && At(Vest)->Armor.Plates.Num()==5 && At(Vest)->Armor.Plates[0].Guid.IsValid());
        Move(Vest,Vacant(),0);
        Damage(40);
        int Med=Find(TEXT("SmallKit"));
        Send(Op::Use,Med);
        const bool Busy=Reservation.IsValid() && !Move(Med,Pocket,0);
        P->Medicine->Interrupt(true);
        Check(18,Busy && Count(TEXT("SmallKit"))==5 && P->Health->HP==60 && !Reservation.IsValid());
        break;
    }
    case 2: Send(Op::Use,Find(TEXT("SmallKit")));Next=Clock+1.9f;break;
    case 3:
        Check(16,Count(TEXT("SmallKit"))==4 && P->Health->HP==90);
        Send(Op::Use,Find(TEXT("Adrenaline"))); Next=Clock+2.4f;break;
    case 4:
        Check(17,P->Medicine->Active() && Count(TEXT("Adrenaline"))==2);
        P->Equipment->Items[0].Loaded-=3;
        P->Combat->InputAction(EClansAction::Reload);
        Next=Clock+2;break;
    case 5:
        Check(20,Count(TEXT("Test_AR01"))==32 && P->Equipment->Items[0].Loaded==12);
        Move(Find(TEXT("SmallKit")),Pocket,0);
        P->Health->DownSeconds=1;
        Damage(5000);
        Check(25,!Loss.IsValid() && !At(Main)->Empty());
        Next=Clock+1.5f;break;
    case 6:
        Lose();
        Check(25,Loss.IsValid() && Bag.Cells.IsEmpty() && At(Main)->Empty() && Vault.Num()==2);
        Check(26,At(Pocket)->Qty==4);
        UE_LOG(LogTemp,Display,TEXT("C6_DONE"));
        break;
    default:break;
    }
}
#endif
