#include "ClansCharacter.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/GameStateBase.h"

void AClansHUD::DrawVitals(const AClansCharacter& Player)
{
    const auto& Health = *Player.Health;
    const auto& Stamina = *Player.Stamina;
    const auto& Medicine = *Player.Medicine;
    const auto* State = GetWorld()->GetGameState();
    const double Now = State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    const float S = FMath::Clamp(Canvas->SizeY / 900.f, 0.9f, 2.f);
    const float X = 34 * S;
    const float Y = Canvas->SizeY - 94 * S;
    const FLinearColor White(0.94f,0.97f,1.f);
    const FLinearColor Mint(0.17f,0.88f,0.76f);
    const FLinearColor Red(1.f,0.19f,0.12f);
    const FLinearColor Amber(1.f,0.65f,0.15f);
    const FLinearColor Back(0.005f,0.012f,0.02f,0.68f);
    auto Rect = [&](float Left, float Top, float W, float H, FLinearColor Color)
    {
        DrawRect(Color, X + Left*S, Y + Top*S, W*S, H*S);
    };
    auto Label = [&](const FString& Text, float Left, float Top, FLinearColor Color)
    {
        DrawText(Text, Color, X+Left*S, Y+Top*S, GEngine->GetMediumFont(), S);
    };
    auto Bar = [&](float Top, float Height, float Amount, FLinearColor Color)
    {
        Rect(22,Top,196,Height, FLinearColor(1,1,1,0.16f));
        Rect(22,Top,196*FMath::Clamp(Amount,0.f,1.f),Height,Color);
    };
    const auto* Armor=Player.Armor.Get();
    const auto& Gear=Armor->Gear;
    const auto& Slots=Gear.Vest.Plates;
    const FLinearColor Steel(.75f,.8f,.84f);
    Rect(-10,-52,278,117,Back);
    const auto Percent=[](const FClansArmorItem& Item)
    {
        return Item.Spec ? FString::Printf(TEXT("%.0f%%"),100*Item.Value/FMath::Max(1.f,Item.Spec->Capacity)) : FString(TEXT("—"));
    };
    // Small vest and helmet silhouettes. Space above the status stack stays free for chat.
    Rect(0,-38,15,12,Steel);
    Rect(1,-42,4,5,Steel); Rect(10,-42,4,5,Steel);
    Label(Percent(Gear.Vest),22,-44,White);
    Rect(88,-39,14,9,Steel); Rect(91,-42,8,4,Steel); Rect(86,-31,19,3,Steel);
    Label(Percent(Gear.Helmet),112,-44,White);
    Rect(199,-41,10,14,Steel); Rect(202,-38,10,14,Back);
    Label(FString::Printf(TEXT("× %d"),Player.Inventory->Count(TEXT("Plate"))),220,-44,White);
    for (int32 I=0;I<Slots.Num();++I)
    {
        const auto& Plate=Slots[I];
        const float Width=200.f/Slots.Num()-4;
        const float Left=22+I*(Width+4);
        Rect(Left,-18,Width,9,FLinearColor(1,1,1,.18f));
        if (!Plate.Spec) continue;
        if (Plate.Value<=0)
        {
            Rect(Left,-15,Width,2,Red);
            Rect(Left+Width*.5f-1,-18,2,9,Red);
        }
        else Rect(Left,-18,Width*FMath::Clamp(Plate.Value/FMath::Max(1.f,Plate.Spec->Capacity),0.f,1.f),9,Steel);
    }
    if (!Slots.Num()) Label(TEXT("Без жилета"),22,-22,Steel);
    const FLinearColor HealthColor = Health.HP <= 30.f ? Red : White;
    Rect(0,6,14,4,HealthColor);
    Rect(5,1,4,14,HealthColor);
    Bar(3,10,Health.HP/100.f,HealthColor);
    Label(FString::FromInt(FMath::CeilToInt(Health.HP)),228,-1,White);
    const FLinearColor EnergyColor = Stamina.bExhausted ? Amber : Mint;
    DrawLine(X+9*S,Y+22*S,X+4*S,Y+29*S,EnergyColor,2*S);
    Rect(4,28,7,2,EnergyColor);
    DrawLine(X+10*S,Y+29*S,X+5*S,Y+36*S,EnergyColor,2*S);
    Bar(26,6,Stamina.Energy/FMath::Max(Stamina.Capacity,1.f),EnergyColor);
    Label(FString::FromInt(FMath::CeilToInt(Stamina.Energy)),228,20,EnergyColor);
    float Line = -80;
    auto Status = [&](const FString& Text, FLinearColor Color)
    {
        Rect(-10,Line,278,25,Back);
        Rect(-10,Line,3,25,Color);
        Label(Text,0,Line+3,Color);
        Line -= 28;
    };
    auto Remaining = [Now](double End){ return FMath::Max(0,FMath::CeilToInt32(End - Now)); };
    if (Armor->Finish)
        Status(FString::Printf(TEXT("Установка   %d с     Backspace"),Remaining(Armor->Finish)),White);
#if !UE_BUILD_SHIPPING
    if (const auto* Bench=Armor->Nearest())
    {
        const TCHAR* Names[]={TEXT("Сменить"),TEXT("Взять пластины"),TEXT("Проверка"),TEXT("Ремонт"),TEXT("Тест корпуса"),TEXT("Тест шлема")};
        if (Bench->Task==EClansBench::Inspect)
            Status(FString::Printf(TEXT("Жилет %.1f   Шлем %.1f"),Gear.Vest.Value,Gear.Helmet.Value),White);
        else Status(FString(TEXT("N   "))+(Bench->Offer ? Bench->Offer->Title.ToString() : FString(Names[int32(Bench->Task)])),White);
    }
#endif
    if (Health.Life == EClansLife::Dead) Status(TEXT("Погиб"),Red);
    else if (Health.Life == EClansLife::Reviving)
        Status(FString::Printf(TEXT("Помощь союзника   %d с"),Remaining(Health.ReviveEnd)),Mint);
    else if (Health.Life == EClansLife::Downed)
        Status(FString::Printf(TEXT("Критическое состояние   %d с"),Remaining(Health.BleedEnd)),Red);
    if (const auto* Item = Medicine.Find(Medicine.CurrentItem))
    {
        const float Top = Line + 12;
        Status(FString::Printf(TEXT("        %s   %d с"),*Item->Label.ToString(),Remaining(Medicine.UseEnd)),White);
        auto Stroke = [&](float A, float B, float C, float D)
        {
            DrawLine(X+A*S,Y+(Top+B)*S,X+C*S,Y+(Top+D)*S,White,2*S);
        };
        switch (Item->Icon)
        {
        case EClansItemIcon::DoubleCross:
            Stroke(12,0,20,0);
            Stroke(16,-4,16,4);
            [[fallthrough]];
        case EClansItemIcon::Cross:
            Stroke(0,0,8,0);
            Stroke(4,-4,4,4);
            break;
        case EClansItemIcon::Bolt:
            Stroke(9,-7,4,0);
            Stroke(4,0,10,0);
            Stroke(10,0,5,7);
            break;
        case EClansItemIcon::Pulse:
            Stroke(0,0,5,0);
            Stroke(5,0,8,-6);
            Stroke(8,-6,12,6);
            Stroke(12,6,15,0);
            Stroke(15,0,20,0);
            break;
        }
    }
    if (Medicine.BoostEnd > Now)
        Status(FString::Printf(TEXT("+  Адреналин   %d с"),Remaining(Medicine.BoostEnd)),Amber);
}
