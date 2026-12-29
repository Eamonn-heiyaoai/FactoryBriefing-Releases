// SPDX-License-Identifier: MPL-2.0
#pragma once
#include "CoreMinimal.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Engine.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/WidgetPath.h"
#include "Widgets/SWindow.h"
#include "Widgets/SViewport.h"
#include "BriefingPanel.h"

DEFINE_LOG_CATEGORY_STATIC(LogBriefingQA,Log,All);

// Only for an explicitly selected, unattended QA world. No OS input or save writes.
struct FBriefingProbe
{
    bool Enabled = false;
    FVector FixtureTarget=FVector::ZeroVector;
    bool Dump = false;
    int32 WorldTest=0;
    int32 Step = 0;
    FKey Held;
    int64 Until = 0;

    void Begin()
    {
        const TCHAR* Args = FCommandLine::Get();
        if (FParse::Param(Args,TEXT("unattended")) && FParse::Param(Args,TEXT("FactoryBriefingTest"))
            && FParse::Param(Args,TEXT("FactoryBriefingWorldPins")))
        {
            if (FCString::Stristr(Args,TEXT("?loadgame=FBQA01_01.09"))) WorldTest=1;
            if (FCString::Stristr(Args,TEXT("?loadgame=FBQA02_02.09"))) WorldTest=2;
            if (FCString::Stristr(Args,TEXT("?loadgame=FBQA01_autosave_1"))) WorldTest=3;
            Enabled=WorldTest!=0;
            return;
        }
        Enabled = FParse::Param(Args,TEXT("FactoryBriefingTest"))
            && FParse::Param(Args,TEXT("unattended"))
            && FCString::Stristr(Args,TEXT("?loadgame=FBQA01_01.09")) != nullptr;
    }

    bool RestoreFactory = false;
    double NextAction=0;
    int32 Burst=0;
    void CaptureSwitch()
    {
        const FString Name=FString::Printf(TEXT("FB251%sFrame%d_%d.png"),RestoreFactory?TEXT("B"):TEXT("A"),Step-1,5-Burst);
        FScreenshotRequest::RequestScreenshot(Name,true,false);
        --Burst;
    }

    void Pointer(UGameViewportClient* Client,const TSharedPtr<SBriefingPanel>& Panel,
                 FName Id, float Wheel = 0,bool RightButton=false)
    {
        auto Target = Panel ? Panel->Control(Id) : nullptr;
        auto Window = Client->GetWindow();
        if (!Target || !Window) { UE_LOG(LogBriefingQA,Warning,TEXT("No control %s"),*Id.ToString()); return; }
        auto& App = FSlateApplication::Get();
        const auto G = Target->GetCachedGeometry();
        const FVector2D P = G.LocalToAbsolute(G.GetLocalSize()*0.5f);
        auto Path = App.LocateWindowUnderMouse(P,{Window.ToSharedRef()},true,0);
        const bool Hit = Path.IsValid() && Path.ContainsWidget(Target.Get());
        UE_LOG(LogBriefingQA,Display,TEXT("Pointer id=%s wheel=%.0f hit=%d x=%.0f y=%.0f"),
            *Id.ToString(),Wheel,int32(Hit),P.X,P.Y);
        if (!Hit) return;
        const TSet<FKey> None;
        const FKey Mouse=RightButton?EKeys::RightMouseButton:EKeys::LeftMouseButton;
        const TSet<FKey> Left{Mouse};
        const FModifierKeysState Mods;
        const uint32 PointerId = FSlateApplication::CursorPointerIndex;
        App.RoutePointerMoveEvent(Path,FPointerEvent(PointerId,P,P,None,FKey(),0,Mods),false);
        if (Wheel!=0)
            App.RouteMouseWheelOrGestureEvent(Path,FPointerEvent(PointerId,P,P,None,EKeys::MouseWheelAxis,Wheel,Mods));
        else
        {
            App.RoutePointerDownEvent(Path,FPointerEvent(PointerId,P,P,Left,Mouse,0,Mods));
            App.RoutePointerUpEvent(Path,FPointerEvent(PointerId,P,P,None,Mouse,0,Mods));
        }
    }

    void Tick(UWorld* World, UGameViewportClient* Client, APlayerController* Player, int64 Time,
              const TSharedPtr<SBriefingPanel>& Panel, int32 Page, bool Filter, bool Light, int32 Range,bool Favorites,int32 Pins)
    {
        Dump = false;
        if (!Enabled || !Client->Viewport) return;
        auto Send = [Client](FKey Key, EInputEvent Event)
        {
            Client->InputKey(FInputKeyEventArgs(Client->Viewport,FInputDeviceId::CreateFromInternalId(0),Key,Event,FPlatformTime::Cycles64()));
        };
        if (Held.IsValid()) { Send(Held,IE_Released); Held=FKey(); return; }
        if (Burst>0) {CaptureSwitch(); return;}
        if (Time<Until || Time<8 || FPlatformTime::Seconds()<NextAction) return;
        if (Step==0) RestoreFactory = FParse::Param(FCommandLine::Get(),TEXT("FactoryBriefingRestore"));
        auto& App = FSlateApplication::Get();
        const bool Focused = Panel && (App.GetKeyboardFocusedWidget()==Panel || Panel->HasFocusedDescendants());
        UE_LOG(LogBriefingQA,Display,TEXT("QA22 step=%d only=%d pins=%d rows=%d pinned=%d name=%s query=%s"),
            Step,int32(Favorites),Pins,Panel?Panel->VisibleCount:0,int32(Panel && Panel->FirstPinned),
            Panel?*Panel->FirstName:TEXT("-"),Panel?*Panel->Query:TEXT("-"));
        UE_LOG(LogBriefingQA,Display,TEXT("QA2 step=%d t=%lld open=%d page=%d filter=%d light=%d cursor=%d move=%d look=%d ignored=%d focus=%d range=%d"),
            Step,Time,int32(Panel.IsValid()),Page,int32(Filter),int32(Light),int32(Player->ShouldShowMouseCursor()),
            int32(Player->IsMoveInputIgnored()),int32(Player->IsLookInputIgnored()),int32(Client->IgnoreInput()),int32(Focused),Range);
        if (Panel && Step>=47)
            UE_LOG(LogBriefingQA,Display,TEXT("QA23 step=%d name=%s depth=%d forecast=%d prediction=%s range=%d rows=%d"),
                Step,*Panel->ShownName,Panel->Trail.Num(),int32(Panel->Forecast),*Panel->ForecastText,Range,Panel->VisibleCount);
        if (Panel && Step>=50)
        {
            int32 Missing=0;
            for(const auto* Side:{&Panel->Made,&Panel->Used})
                for(const auto& Route:*Side)
                    for(const auto* Parts:{&Route.Inputs,&Route.Outputs})
                        for(const auto& Part:*Parts) Missing+=!IsValid(Part.Icon);
            UE_LOG(LogBriefingQA,Display,TEXT("Cards step=%d made=%d used=%d fourth=%d extra=%d missing=%d"),Step,
                int32(!Panel->View.MadeRecipe.IsEmpty()),int32(!Panel->View.UsedRecipe.IsEmpty()),
                int32(Panel->Control(TEXT("madeInput3")).IsValid()),int32(Panel->Control(TEXT("usedOutput1")).IsValid()),Missing);
        }
        if (Panel && Step>=92)
            UE_LOG(LogBriefingQA,Display,TEXT("Units step=%d open=%d count=%d page=%d card=%d name=%s"),Step,
               int32(!Panel->View.DeviceRoute.IsEmpty()),Panel->Devices.Num(),Panel->View.DevicePage,
               int32(!Panel->View.MadeRecipe.IsEmpty()),*Panel->ShownName);
        auto Key = [&App](FKey K)
        {
            const FKeyEvent E(K,FModifierKeysState(),0u,false,0,0);
            App.ProcessKeyDownEvent(E);
            App.ProcessKeyUpEvent(E);
        };
        auto Click = [&](FName Id){ Pointer(Client,Panel,Id); };
        if (WorldTest)
        {
            Until=Time+1;
            switch(Step++)
            {
            case 0: Held=EKeys::F7; Send(Held,IE_Pressed); break;
            case 1: if (WorldTest!=3) Click(WorldTest==1 ? TEXT("pin0") : TEXT("pin1")); break;
            case 2: Click(TEXT("favorites")); break;
            case 3: Key(EKeys::Escape); break;
            default: Enabled=false; if (GEngine) GEngine->Exec(World,TEXT("quit")); break;
            }
            return;
        }
        auto Shot = [&](const TCHAR* Caption)
        {
            const FString Name = FString::Printf(TEXT("FB251%s%s.png"),RestoreFactory ? TEXT("B") : TEXT("A"),Caption);
            FScreenshotRequest::RequestScreenshot(Name,true,false);
        };
        auto Type=[&](TCHAR Char)
        {
            App.ProcessKeyCharEvent(FCharacterEvent(Char,FModifierKeysState(),0u,false));
        };

        if(FParse::Param(FCommandLine::Get(),TEXT("FactoryBriefingNear")) &&
           FPaths::ProjectSavedDir().Contains(TEXT("WorldTest23")) && World->GetNetMode()==NM_Standalone)
        {
            NextAction=FPlatformTime::Seconds()+.46;
            auto Open=[&](){Held=EKeys::F7;Send(Held,IE_Pressed);};
            auto Close=[&](){Key(EKeys::Escape);};
            auto Move=[&](FVector Offset)
            {
                if(FixtureTarget.IsNearlyZero()) return;
                if(auto* Character=Cast<ACharacter>(Player->GetPawn()))
                {
                    auto* Movement=Character->GetCharacterMovement();
                    Movement->StopMovementImmediately();
                    Movement->DisableMovement();
                    Character->SetActorLocation(FixtureTarget+Offset,false,nullptr,ETeleportType::TeleportPhysics);
                    Player->SetControlRotation((FixtureTarget+FVector(0,0,1200)-Character->GetActorLocation()).Rotation());
                }
            };
            if(Panel) UE_LOG(LogBriefingQA,Display,TEXT("NearQA step=%d label=%d outline=%d id=%u page=%d"),
                Step,Panel->NearLabel,Panel->NearOutline,Panel->Tracked,Panel->View.DevicePage);
            switch(Step++)
            {
            case 0: case 13: case 17: case 21: case 25: case 34: Open(); break;
            case 1: Click(TEXT("search")); break;
            case 2: Type(TEXT('铁')); Type(TEXT('锭')); break;
            case 3: Click(TEXT("row0")); break;
            case 4: Click(TEXT("made0")); break;
            case 5: Click(TEXT("madeDevices0")); break;
            case 6: Click(TEXT("deviceNext")); break;
            case 7:
                if(Panel && Panel->Devices.Num()>10) FixtureTarget=Panel->Devices[10].Position*100.;
                if(Panel && !Panel->NearLabel) Click(TEXT("nearLabel"));
                if(Panel && !Panel->NearOutline) Click(TEXT("nearOutline"));
                Pointer(Client,Panel,TEXT("locate2"),0,true);
                break;
            case 8: Shot(TEXT("Options")); break;
            case 9: case 15: case 19: case 23: case 27: case 37: Close(); break;
            case 10: case 30: Move(FVector(3950,-1150,1480)); NextAction+=1.1; break;
            case 12: Shot(TEXT("Both")); break;
            case 14: case 22: Click(TEXT("nearOutline")); break;
            case 16: Shot(TEXT("Label")); break;
            case 18: case 26: Click(TEXT("nearLabel")); break;
            case 20: Shot(TEXT("Neither")); break;
            case 24: Shot(TEXT("Outline")); break;
            case 28: Move(FVector(5300,-1150,1480)); break;
            case 29: Shot(TEXT("Far")); break;
            case 31: Shot(TEXT("Again")); break;
            case 32: Move(FVector(1700,100,450)); break;
            case 33: Shot(TEXT("Reverse")); break;
            case 35: Click(TEXT("untrack")); break;
            case 36: if(!RestoreFactory) Click(TEXT("nearLabel")); break;
            case 38: Shot(TEXT("Off")); break;
            case 39: Enabled=false; if(GEngine) GEngine->Exec(World,TEXT("quit")); break;
            }
            return;
        }
        if(FParse::Param(FCommandLine::Get(),TEXT("FactoryBriefingLocate")))
        {
            NextAction=FPlatformTime::Seconds()+0.55;
            auto Right=[&](FName Id){ Pointer(Client,Panel,Id,0,true); };
            if(Panel) UE_LOG(LogBriefingQA,Display,TEXT("MapQA step=%d id=%u unlocked=%d page=%d route=%s label=%s"),Step,Panel->Tracked,
                Panel->MapUnlocked,Panel->View.DevicePage,*Panel->View.DeviceRoute,*Panel->TargetLabel);
            switch(Step++)
            {
            case 0: Held=EKeys::F7; Send(Held,IE_Pressed); break;
            case 1: Click(TEXT("search")); break;
            case 2: Type(TEXT('铁')); Type(TEXT('锭')); break;
            case 3: Click(TEXT("row0")); break;
            case 4: Click(TEXT("made0")); break;
            case 5: Click(TEXT("madeDevices0")); break;
            case 6: Click(TEXT("deviceNext")); break;
            case 7: Right(TEXT("locate0")); break;
            case 8: Shot(TEXT("Track")); break;
            case 9: Right(TEXT("locate1")); break;
            case 10: Right(TEXT("locate1")); break;
            case 11:
                if(Panel && Panel->Devices.Num()>10) FixtureTarget=Panel->Devices[10].Position*100.;
                Click(TEXT("locate2")); break;
            case 15: Shot(TEXT("Map")); break;
            case 16: Held=EKeys::MouseScrollUp; Send(Held,IE_Pressed); break;
            case 17: Shot(TEXT("Zoom")); break;
            case 18: if(Player->ShouldShowMouseCursor()) if(auto* F=Player->FindFunction(TEXT("ToggleMap"))) Player->ProcessEvent(F,nullptr); break;
            case 19:
                if(APawn* Pawn=Player->GetPawn())
                    Player->SetControlRotation(FRotator(0,(FixtureTarget-Pawn->GetActorLocation()).Rotation().Yaw,0));
                break;
            case 20: Shot(TEXT("Compass")); break;
            case 21: Held=EKeys::F7; Send(Held,IE_Pressed); break;
            case 22: Shot(TEXT("MapReturn")); break;
            case 23: Click(TEXT("untrack")); break;
            case 24: Key(EKeys::Escape); break;
            case 25: Shot(TEXT("Clear")); break;
            case 26: Enabled=false; if(GEngine)GEngine->Exec(World,TEXT("quit")); break;
            }
            return;
        }
        if(FParse::Param(FCommandLine::Get(),TEXT("FactoryBriefingTransitions")))
        {
            const int32 Frame=Step++;
            if(Frame==0){ Held=EKeys::F7; Send(Held,IE_Pressed); }
            if(Frame==5) Click(TEXT("search"));
            if(Frame==8){ Type(TEXT('铁')); Type(TEXT('锭')); }
            if(Frame==16) Click(TEXT("row0"));
            if(Frame==22) Click(TEXT("made0"));
            if(Frame==28) Click(TEXT("madeDevices0"));
            if(Frame==34) Click(TEXT("back"));
            if(Frame==40) Click(TEXT("collapse"));
            if(Frame>=14 && Frame<=45) Shot(*FString::Printf(TEXT("Switch%02d"),Frame));
            if(Frame==49) Key(EKeys::Escape);
            if(Frame>=52){ Enabled=false; if(GEngine) GEngine->Exec(World,TEXT("quit")); }
            return;
        }
        NextAction=FPlatformTime::Seconds()+0.42;
        switch (Step++)
        {
        case 0: Held=EKeys::F7; break;
        case 1: Click(TEXT("next")); break;
        case 2: Shot(TEXT("Page2")); break;
        case 3: Click(TEXT("prev")); break;
        case 4: Pointer(Client,Panel,TEXT("filter"),-1.f); break;
        case 5: Pointer(Client,Panel,TEXT("filter"),1.f); break;
        case 6: Click(TEXT("page3")); break;
        case 7: Key(EKeys::PageUp); break;
        case 8: Key(EKeys::PageDown); break;
        case 9: Key(EKeys::Home); break;
        case 10: Click(TEXT("filter")); break;
        case 11: Shot(TEXT("Deficit")); break;
        case 12: Key(EKeys::F8); break;
        case 13: Key(EKeys::Escape); break;
        case 14: Held=EKeys::F7; break;
        case 15: Click(RestoreFactory ? TEXT("factory") : TEXT("industrial")); break;
        case 16: Shot(TEXT("Switched")); break;
        case 17: Click(TEXT("close")); break;
        case 18: Held=EKeys::F7; break;
        case 19: Key(EKeys::F7); break;
        case 20: Held=EKeys::F7; break;
        case 21: Key(EKeys::End); break;
        case 22: Shot(TEXT("Last")); break;
        case 23: Key(EKeys::Home); break;
        case 24: Dump=true; Shot(TEXT("Report")); break;
        case 25: Click(TEXT("range300")); break;
        case 26: Shot(TEXT("Minutes5")); break;
        case 27: Click(TEXT("range900")); break;
        case 28: Click(TEXT("range3600")); break;
        case 29: Shot(TEXT("Hour")); break;
        case 30: Key(EKeys::Escape); break;
        case 31: Held=EKeys::F7; break;
        case 32: Click(TEXT("range60")); break;
        case 33: Click(TEXT("search")); break;
        case 34: Type(TEXT('铁')); break;
        case 35: Shot(TEXT("Search")); break;
        case 36: if (!RestoreFactory) Click(TEXT("pin6")); break;
        case 37: Click(TEXT("clear")); break;
        case 38: Shot(TEXT("Pinned")); break;
        case 39: Click(TEXT("favorites")); break;
        case 40: Click(TEXT("search")); break;
        case 41: Type(TEXT('Z')); Type(TEXT('Z')); Type(TEXT('X')); break;
        case 42: Shot(TEXT("Empty")); break;
        case 43: Click(TEXT("clear")); break;
        case 44: Shot(TEXT("Favorites")); break;
        case 45: if (RestoreFactory) Click(TEXT("pin0")); break;
        case 46: Click(TEXT("favorites")); break;
        case 47: Click(TEXT("search")); break;
        case 48: Type(TEXT('铁')); Type(TEXT('锭')); break;
        case 49: Click(TEXT("row0")); break;
        case 50: Shot(TEXT("Iron")); break;
        case 51: Click(TEXT("forecast")); break;
        case 52: Shot(TEXT("SwitchedForecast")); break;
        case 53: Click(TEXT("range300")); break;
        case 54: Click(TEXT("range900")); break;
        case 55: Click(TEXT("range3600")); break;
        case 56: Click(TEXT("used0")); break;
        case 57: Click(TEXT("usedOutput0")); break;
        case 58: Shot(TEXT("Jump")); break;
        case 59: Click(TEXT("back")); break;
        case 60: Click(TEXT("made0")); break;
        case 61: Shot(TEXT("Recipe")); break;
        case 62: Click(TEXT("madeInput0")); break;
        case 63: Shot(TEXT("Mine")); break;
        case 64: Key(EKeys::BackSpace); break;
        case 65: Click(TEXT("row0")); break;
        case 66: Shot(TEXT("Returned")); break;
        case 67: Click(TEXT("clear")); break;
        case 68: Click(TEXT("search")); break;
        case 69: Type(TEXT('原')); Type(TEXT('油')); break;
        case 70: Click(TEXT("row0")); break;
        case 71: Click(TEXT("used0")); break;
        case 72: Shot(TEXT("Oil")); break;
        case 73: Click(TEXT("used1")); break;
        case 74: Shot(TEXT("Plastic")); break;
        case 75: Click(TEXT("used1")); break;
        case 76: Shot(TEXT("Folded")); break;
        case 77: Click(TEXT("used0")); break;
        case 78: Click(TEXT("usedOutput1")); break;
        case 79: Shot(TEXT("Byproduct")); break;
        case 80: Key(EKeys::BackSpace); break;
        case 81: Click(TEXT("collapse")); break;
        case 82: Click(TEXT("clear")); break;
        case 83: Click(TEXT("search")); break;
        case 84: Type(TEXT('重')); Type(TEXT('型')); break;
        case 85: Click(TEXT("row0")); break;
        case 86: Click(TEXT("made0")); break;
        case 87: Click(TEXT("used0")); break;
        case 88: Shot(TEXT("Four")); break;
        case 89: Click(TEXT("made0")); break;
        case 90: Shot(TEXT("Right")); break;
        case 91: Click(TEXT("collapse")); break;
        case 92: Click(TEXT("clear")); break;
        case 93: Click(TEXT("search")); break;
        case 94: Type(TEXT('铁')); Type(TEXT('锭')); break;
        case 95: Click(TEXT("row0")); break;
        case 96: Click(TEXT("made0")); break;
        case 97: Shot(TEXT("Entry")); break;
        case 98: Click(TEXT("madeDevices0")); break;
        case 99: Shot(TEXT("Units")); break;
        case 100: Click(TEXT("deviceNext")); break;
        case 101: Shot(TEXT("Units2")); break;
        case 102: Pointer(Client,Panel,TEXT("devicePrev"),1.f); break;
        case 103: Key(EKeys::End); break;
        case 104: Click(TEXT("devicePrev")); break;
        case 105: Click(TEXT("range60")); break;
        case 106: Click(TEXT("range300")); break;
        case 107: Click(TEXT("range900")); break;
        case 108: Click(TEXT("range3600")); break;
        case 109: Key(EKeys::BackSpace); break;
        case 110: Shot(TEXT("Resume")); break;
        case 111: Click(TEXT("usedDevices0")); break;
        case 112: Shot(TEXT("Consumers")); break;
        case 113: Click(TEXT("back")); break;
        case 114: Click(TEXT("collapse")); break;
        case 115: Click(TEXT("clear")); break;
        case 116: Click(TEXT("search")); break;
        case 117: Type(TEXT('原')); Type(TEXT('油')); break;
        case 118: Click(TEXT("row0")); break;
        case 119: Click(TEXT("madeDevices0")); break;
        case 120: Shot(TEXT("Wells")); break;
        case 121: Click(TEXT("back")); break;
        case 122: Click(TEXT("usedDevices0")); break;
        case 123: Shot(TEXT("Refineries")); break;
        case 124: Click(TEXT("collapse")); break;
        case 125: Key(EKeys::Escape); break;
        default:
            Enabled=false;
            if (GEngine) GEngine->Exec(World,TEXT("quit"));
            return;
        }
        if (Step==96 || Step==97 || Step==99 || Step==110 || Step==115)
        {
            Burst=5;
            CaptureSwitch();
        }
        if (Held.IsValid()) Send(Held,IE_Pressed);
    }
};
