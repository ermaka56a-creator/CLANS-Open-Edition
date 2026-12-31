// Included from AClansCharacter::SliceTest only for local development.
if (GetNetMode()==NM_Standalone && GetWorld()->WorldType==EWorldType::Game &&
    GetWorld()->GetMapName()==TEXT("L_Miami500_Coast") && Slice::Flag(TEXT("CoastProbe")))
{
    auto* Driver=Cast<APlayerController>(Controller);
    if (!Driver || !Driver->IsLocalController()) return;
    auto Input=[Driver](FKey Key,bool Down){
        Driver->InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),Key,
            Down?IE_Pressed:IE_Released,Down?1.f:0.f,false,FPlatformTime::Cycles64()));
    };
    static TArray<FString> Rows;
    static double ClockStart=FPlatformTime::Seconds();
    static int Frames=0;
    ++Frames;
    const FVector P=GetActorLocation(), Eye=Camera->GetComponentLocation();
    const float Previous=SliceElapsed;
    SliceElapsed+=Dt;
    if (Slice::Flag(TEXT("CtrlProbe")))
    {
        const double RenderZ=Driver->PlayerCameraManager->GetCameraLocation().Z;
        static double LastRender=RenderZ,RenderPeak=0;
        static double LastZ=Eye.Z,Peak=0,Idle=0;
        static int Down=0,Up=0;
        static bool WasLow=false;
        if(SliceElapsed>1.3f)
        {
            RenderPeak=FMath::Max(RenderPeak,FMath::Abs(RenderZ-LastRender));
            if(SliceElapsed<8.f)Idle=FMath::Max(Idle,FMath::Abs(Eye.Z-LastZ));
            else Peak=FMath::Max(Peak,FMath::Abs(Eye.Z-LastZ));
        }
        LastZ=Eye.Z;LastRender=RenderZ;
        if (WasLow!=bIsCrouched)
        {
            if(bIsCrouched)++Down; else ++Up;
            WasLow=bIsCrouched;
        }
        Driver->SetControlRotation(FRotator(0,180,0));
        auto At=[&](float T){return Previous<T && SliceElapsed>=T;};
        if(At(8.f))Input(EKeys::W,true);
        for(int I=0;I<10;I++){
            if(At(1.6f+I*1.3f))Input(EKeys::LeftControl,true);
            if(At(2.25f+I*1.3f))Input(EKeys::LeftControl,false);
        }
        if(SliceElapsed>14.8f)
        {
            Input(EKeys::W,false);
            UE_LOG(LogTemp,Display,TEXT("CTRL_RESULT down=%d up=%d idlePeak=%.2f movingPeak=%.2f x=%.1f frames=%d viewPeak=%.2f"),Down,Up,Idle,Peak,P.X,Frames,RenderPeak);
            SliceNode=-1;FGenericPlatformMisc::RequestExit(false);
        }
        return;
    }
    if (Rows.IsEmpty())
    {
        if (!FFileHelper::LoadFileToStringArray(Rows,*(FPaths::ProjectSavedDir()/TEXT("Pilot.route"))) || Rows.IsEmpty())
        { UE_LOG(LogTemp,Error,TEXT("PROBE missing route"));FGenericPlatformMisc::RequestExit(false);return; }
    }
    TArray<FString> V;
    Rows[SliceNode].ParseIntoArrayWS(V);
    if(V.Num()!=6){UE_LOG(LogTemp,Error,TEXT("PROBE invalid row"));FGenericPlatformMisc::RequestExit(false);return;}
    FVector Goal(FCString::Atod(*V[0])*100,FCString::Atod(*V[1])*100,FCString::Atod(*V[2])*100);
    const FVector D=Goal-P;
    const bool Shot=V[5]!=TEXT("-") && Slice::Flag(TEXT("ProbeFrames"));
    if(SliceElapsed>55.f)
    {
        UE_LOG(LogTemp,Error,TEXT("PROBE_TIMEOUT %d pos=%s target=%s"),SliceNode,*P.ToString(),*Goal.ToString());
        SliceNode=-1;FGenericPlatformMisc::RequestExit(false);return;
    }
    if(!bTourInput){StartRun();bTourInput=true;}
    if(D.Size2D()>44 && !SliceWait)
    {
        Driver->SetControlRotation(FRotator(-7,D.Rotation().Yaw,0));
        AddMovementInput(D.GetSafeNormal2D(),1.f);
        return;
    }
    if(!SliceWait) GetCharacterMovement()->StopMovementImmediately();
    const float Last=SliceWait;SliceWait+=Dt;
    Driver->SetControlRotation(FRotator(FCString::Atod(*V[4]),FCString::Atod(*V[3]),0));
    // Art preview only. Preserve the intact pane's collision and restore it on the next stop.
    static TWeakObjectPtr<UStaticMeshComponent> Pane,Preview;
    if (Shot && Last==0.f && Preview.IsValid())
    {
        if (Pane.IsValid()) Pane->SetVisibility(true);
        Preview->DestroyComponent();
        Preview.Reset();
    }
    if (Shot && Last==0.f && V[5]==TEXT("Fractured"))
    {
        double Near=800;
        Pane.Reset();
        for(TActorIterator<AStaticMeshActor> It(GetWorld());It;++It)
        {
            auto* C=It->GetStaticMeshComponent();
            if(!C || !C->GetStaticMesh() || C->GetStaticMesh()->GetName()!=TEXT("SM_Coral_PA_StoreGlass"))continue;
            const double Dist=FVector::Dist(P,C->GetComponentLocation());
            if(Dist<Near){Near=Dist;Pane=C;}
        }
        if(Pane.IsValid())
        {
            if(auto* Asset=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/CLANS/Coral/SM_Coral_PA_StoreGlassCrazed.SM_Coral_PA_StoreGlassCrazed")))
            {
                auto* Glass=NewObject<UStaticMeshComponent>(Pane->GetOwner());
                Glass->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Glass->SetStaticMesh(Asset);
                Glass->SetWorldTransform(Pane->GetComponentTransform());
                Glass->RegisterComponent();
                Pane->SetVisibility(false);
                Preview=Glass;
                UE_LOG(LogTemp,Display,TEXT("PROBE_GLASS %s"),*Glass->GetComponentLocation().ToString());
            }
        }
    }
    if(Shot && Last<2.1 && SliceWait>=2.1)
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("CoastEvidence")/(FPaths::GetCleanFilename(V[5])+TEXT(".png")),true,false);
    if(SliceWait<(Shot?2.65f:.20f))return;
    UE_LOG(LogTemp,Display,TEXT("PROBE_NODE %d %s pos=%s gap=%.1f camera=%.2f fps=%.1f"),SliceNode,*V[5],*P.ToString(),D.Z,FVector::Dist(P,Eye),Frames/(FPlatformTime::Seconds()-ClockStart));
    if(FMath::Abs(D.Z)>53 || ++SliceNode==Rows.Num())
    {
        UE_LOG(LogTemp,Display,TEXT("PROBE_END %d/%d zError=%.1f dt=%.2f fps=%.1f"),SliceNode,Rows.Num(),D.Z,FPlatformTime::Seconds()-ClockStart,Frames/(FPlatformTime::Seconds()-ClockStart));
        SliceNode=-1;FGenericPlatformMisc::RequestExit(false);return;
    }
    SliceWait=0;SliceElapsed=0;
    return;
}
