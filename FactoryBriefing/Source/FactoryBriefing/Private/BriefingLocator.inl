// SPDX-License-Identifier: MPL-2.0
// Local presentation only. Never register the detached representation with
// the world's manager, add map markers, or change map filters or exploration.
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "Engine/Texture2D.h"
#include "Blueprint/UserWidget.h"
#include "Widgets/SCanvas.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"

class UFGActorRepresentation;
enum class ERepresentationType : uint8;
class AFGActorRepresentationManager
{
public:
    __declspec(dllimport) UFGActorRepresentation* CreateNewRepresentationNoActor(
        FVector,UTexture2D*,FLinearColor,float,bool,bool,ERepresentationType,TSubclassOf<UFGActorRepresentation>);
};
namespace BriefNav
{
inline AActor* Actor(UWorld* World,const TCHAR* Path)
{
    if(auto* C=Resolve(Path))
        for(TActorIterator<AActor> It(World,C);It;++It) return *It;
    return nullptr;
}
inline bool Toggle(APlayerController* PC)
{
    auto* Fn=PC->FindFunction(TEXT("ToggleMap"));
    if(!Fn || Fn->NumParms) return false;
    PC->ProcessEvent(Fn,nullptr);
    return true;
}
inline bool Notify(AHUD* Hud,UObject* Rep,FName Event)
{
    auto* Fn=IsValid(Hud)?Hud->FindFunction(Event):nullptr;
    auto* Arg=Fn?FindFProperty<FObjectProperty>(Fn,TEXT("actorRepresentation")):nullptr;
    if(!Arg || Fn->NumParms!=1 || !IsValid(Rep) || !Rep->IsA(Arg->PropertyClass)) return false;
    FStructOnScope Params(Fn);
    Arg->SetObjectPropertyValue_InContainer(Params.GetStructMemory(),Rep);
    Hud->ProcessEvent(Fn,Params.GetStructMemory());
    return true;
}
inline bool Normalize(UObject* Manager,FVector Point,FVector2D& Result)
{
    auto* C=Resolve(TEXT("/Script/FactoryGame.FGMapFunctionLibrary"));
    auto* CDO=C?C->GetDefaultObject():nullptr;
    auto* Fn=CDO?CDO->FindFunction(TEXT("GetNormalizedPosition")):nullptr;
    auto* Capture=ObjectField(Manager,TEXT("mCachedMinimapCaptureActor"));
    if(!Fn || Fn->NumParms!=3 || !IsValid(Capture)) return false;
    auto* Camera=FindFProperty<FObjectProperty>(Fn,TEXT("minimapCaptureActor"));
    auto* In=FindFProperty<FStructProperty>(Fn,TEXT("worldLocation"));
    auto* Out=CastField<FStructProperty>(Fn->GetReturnProperty());
    if(!In || !Out || !Camera || !Capture->IsA(Camera->PropertyClass) ||
       In->Struct!=TBaseStructure<FVector>::Get() || Out->Struct!=TBaseStructure<FVector2D>::Get()) return false;
    FStructOnScope Scope(Fn);
    auto* Data=Scope.GetStructMemory();
    Camera->SetObjectPropertyValue_InContainer(Data,Capture);
    *In->ContainerPtrToValuePtr<FVector>(Data)=Point;
    CDO->ProcessEvent(Fn,Data);
    Result=*Out->ContainerPtrToValuePtr<FVector2D>(Data);
    return Result.X>=0 && Result.Y>=0 && Result.X<=1 && Result.Y<=1;
}
inline bool IsOpen(UUserWidget* W)
{
    if(!IsValid(W) || !W->IsVisible() || !W->GetCachedWidget()) return false;
    FWidgetPath Path;
    return FSlateApplication::Get().GeneratePathToWidgetUnchecked(W->GetCachedWidget().ToSharedRef(),Path)
        && Path.IsValid();
}
inline UUserWidget* FindMap(UWorld* World)
{
    auto* Type=Resolve(TEXT("/Script/FactoryGame.FGMapWidget"));
    if(!Type) return nullptr;
    TArray<UObject*> Found;
    GetObjectsOfClass(Type,Found,true,RF_ClassDefaultObject);
    for(auto* Obj:Found)
        if(auto* W=Cast<UUserWidget>(Obj); IsValid(W) && W->GetWorld()==World && IsOpen(W)) return W;
    return nullptr;
}
inline void Zoom(UUserWidget* W,double Value)
{
    auto* Fn=W->FindFunction(TEXT("ZoomMap"));
    auto* In=Fn?FindFProperty<FDoubleProperty>(Fn,TEXT("ZoomValue")):nullptr;
    if(!In || Fn->NumParms!=1) return;
    if(Fn->ParmsSize!=sizeof(double) || In->GetOffset_ForInternal()!=0) return;
    W->ProcessEvent(Fn,&Value);
}
inline bool Center(UUserWidget* W,FVector2D UV)
{
    auto* Fn=W->FindFunction(TEXT("CenterMapOnNormalizedLocation"));
    auto* P=Fn?FindFProperty<FStructProperty>(Fn,TEXT("normalizedWorldLocation")):nullptr;
    if(!P || Fn->NumParms!=1 || P->Struct!=TBaseStructure<FVector2D>::Get()) return false;
    if(Fn->ParmsSize!=sizeof(FVector2D) || P->GetOffset_ForInternal()!=0) return false;
    W->ProcessEvent(Fn,&UV);
    return true;
}
// The default HUD style expects a compass material. Device icons are
// UI textures, so supply an image brush only on our own, detached row.
inline bool SetDeviceBrush(AHUD* Owner,UObject* Obj,UTexture2D* Icon,bool Test)
{
    auto* A=FindFProperty<FArrayProperty>(Owner->GetClass(),TEXT("mCompassEntries"));
    auto* S=A?CastField<FStructProperty>(A->Inner):nullptr;
    if(!S) return false;
    auto* Key=FindFProperty<FObjectPropertyBase>(S->Struct,TEXT("RepresentingActor"));
    auto* Style=FindFProperty<FStructProperty>(S->Struct,TEXT("Brush"));
    auto* Scale=FindFProperty<FFloatProperty>(S->Struct,TEXT("Scale"));
    if(!Key || !Style || Style->Struct!=FSlateBrush::StaticStruct() || !Scale) return false;
    FScriptArrayHelper Rows(A,A->ContainerPtrToValuePtr<void>(Owner));
    for(int32 Index=0;Index<Rows.Num();++Index)
    {
        auto* Row=Rows.GetRawPtr(Index);
        if(Key->GetObjectPropertyValue_InContainer(Row)!=Obj) continue;
        auto* Brush=Style->ContainerPtrToValuePtr<FSlateBrush>(Row);
        if(Test) UE_LOG(LogFactoryBriefing,Display,TEXT("Locator brush old=%s size=%.0f scale=%.2f new=%s"),
            *GetNameSafe(Brush->GetResourceObject()),double(Brush->ImageSize.X),Scale->GetPropertyValue_InContainer(Row),*Icon->GetName());
        *Brush=FSlateBrush();
        Brush->DrawAs=ESlateBrushDrawType::Image;
        Brush->SetResourceObject(Icon);
        Brush->ImageSize=FVector2f(54,54);
        Brush->TintColor=FSlateColor(FLinearColor::White);
        Scale->SetPropertyValue_InContainer(Row,1.f);
        return true;
    }
    return false;
}
inline int32 Count(UObject* Obj,FName Name,UObject* Rep=nullptr)
{
    auto* A=Obj?FindFProperty<FArrayProperty>(Obj->GetClass(),Name):nullptr;
    if(!A) return -1;
    FScriptArrayHelper Entries(A,A->ContainerPtrToValuePtr<void>(Obj));
    if(!Rep) return Entries.Num();
    auto* S=CastField<FStructProperty>(A->Inner);
    auto* P=S?FindFProperty<FObjectPropertyBase>(S->Struct,TEXT("RepresentingActor")):nullptr;
    if(!P) return -1;
    int32 N=0;
    for(int32 I=0;I<Entries.Num();++I) N+=P->GetObjectPropertyValue_InContainer(Entries.GetRawPtr(I))==Rep;
    return N;
}
inline TSharedRef<SBorder> Frame(FLinearColor Color,FMargin Padding,TSharedRef<SWidget> Content)
{
    return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Color).Padding(Padding)[Content];
}
#include "BriefingNearby.inl"
struct FLocator
{
    FNearView Near;
    FVector Destination=FVector::ZeroVector;
    FString BuildingClass;
    double NextResolve=0;
    TWeakObjectPtr<AActor> Unlock,Target,Manager,MapManager;
    TWeakObjectPtr<AHUD> Hud;
    TStrongObjectPtr<UObject> Rep;
    TWeakObjectPtr<UUserWidget> Map;
    TWeakObjectPtr<UGameViewportClient> Viewport;
    TSharedPtr<SCanvas> Layer;
    TSharedPtr<SBorder> Badge,Card,Strip;
    TSharedPtr<STextBlock> Readout,Title,Description;
    FVector2D UV{};
    struct FLayout { FVector2D Anchor{},CardAt{},StripAt{}; };
    TSharedPtr<FLayout> Layout;
    FString Name,Info;
    FBriefingItemKey Item;
    bool Output=false;
    double ExpandedUntil=0;
    bool Hover=false;
    uint32 Id=0;
    bool QA=false,Opening=false;
    int32 Phase=0;
    double Deadline=0,NextCheck=0,NextRead=0;
    bool Unlocked(UWorld* World)
    {
        if(!Unlock.IsValid()) Unlock=Actor(World,TEXT("/Script/FactoryGame.FGUnlockSubsystem"));
        return Field<FBoolProperty>(Unlock.Get(),TEXT("mIsMapUnlocked"),false);
    }
    void Audit(const TCHAR* Action)
    {
        if(!QA) return;
        UE_LOG(LogFactoryBriefing,Display,TEXT("Locator %s id=%u compass=%d pins=%d all=%d replicated=%d uv=%.6f,%.6f"),
            Action,Id,Count(Hud.Get(),TEXT("mCompassEntries"),Rep.Get()),Count(MapManager.Get(),TEXT("mMapMarkers")),
            Count(Manager.Get(),TEXT("mAllRepresentations")),Count(Manager.Get(),TEXT("mReplicatedRepresentations")),UV.X,UV.Y);
    }
    void Clear()
    {
        Near.Reset();
        if(Rep.IsValid() && Hud.IsValid())
        {
            Notify(Hud.Get(),Rep.Get(),TEXT("OnActorRepresentationRemoved"));
            Audit(TEXT("removed"));
        }
        if(Layer && Viewport.IsValid()) Viewport->RemoveViewportWidgetContent(Layer.ToSharedRef());
        Layer.Reset(); Badge.Reset(); Card.Reset(); Strip.Reset(); Readout.Reset(); Title.Reset(); Description.Reset();
        Rep.Reset(); Hud.Reset(); Target.Reset(); Map.Reset(); Viewport.Reset();
        Id=0; Phase=0; Opening=false; NextRead=NextCheck=0;
        Info.Reset(); Name.Reset(); Item.Reset(); ExpandedUntil=0; Hover=false;
    }
    void Draw(UGameViewportClient* V,UTexture2D* Icon)
    {
        Viewport=V;
        const FLinearColor Orange=FLinearColor::FromSRGBColor(FColor(255,158,52));
        const FLinearColor Dark(0.013f,0.019f,0.025f,0.96f);
        auto Image=MakeShared<FSlateBrush>();
        Image->SetResourceObject(Icon);
        Image->DrawAs=ESlateBrushDrawType::Image;
        Badge=Frame(Dark,2,Frame(Orange,3,Frame(FLinearColor(0.78f,0.8f,0.81f),1,
            SNew(SImage).Image_Lambda([Image](){return &Image.Get();}))));
        Card=Frame(Orange,FMargin(3,0,0,0),Frame(Dark,FMargin(10,6),
            SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight()[SAssignNew(Title,STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",14)).ColorAndOpacity(Orange)]
            +SVerticalBox::Slot().AutoHeight().Padding(0,2,0,0)[SAssignNew(Description,STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",13)).ColorAndOpacity(FLinearColor::White)]));
        Strip=Frame(Orange,FMargin(3,0,0,0),Frame(Dark,FMargin(9,4),
            SAssignNew(Readout,STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",13)).ColorAndOpacity(FLinearColor::White)));
        // Position in viewport units. No hit target, so map panning, menus and
        // the original marker editor keep ownership of every mouse event.
        Layout=MakeShared<FLayout>();
        Layer=SNew(SCanvas).Visibility(EVisibility::HitTestInvisible)
            +SCanvas::Slot().Position_Lambda([Pos=Layout](){return Pos->Anchor;}).Size(FVector2D(42,42))[Badge.ToSharedRef()]
            +SCanvas::Slot().Position_Lambda([Pos=Layout](){return Pos->CardAt;}).Size_Lambda([Box=Card](){return FVector2D(Box->GetDesiredSize());})[Card.ToSharedRef()]
            +SCanvas::Slot().Position_Lambda([Pos=Layout](){return Pos->StripAt;}).Size_Lambda([Box=Strip](){return FVector2D(Box->GetDesiredSize());})[Strip.ToSharedRef()];
        Badge->SetVisibility(EVisibility::Hidden);
        Card->SetVisibility(EVisibility::Hidden);
        Strip->SetVisibility(EVisibility::Hidden);
        Near.Draw(Layer.ToSharedRef(),Name,Image,Target.Get());
        V->AddViewportWidgetContent(Layer.ToSharedRef(),110);
    }
    bool Start(AActor* B,const FBriefDeviceView& D,APlayerController* PC,UGameViewportClient* V,bool Test)
    {
        auto* World=PC->GetWorld();
        const FVector Location=D.Position*100.;
        if(!Manager.IsValid()) Manager=Actor(World,TEXT("/Script/FactoryGame.FGActorRepresentationManager"));
        if(!MapManager.IsValid()) MapManager=Actor(World,TEXT("/Script/FactoryGame.FGMapManager"));
        auto* Icon=Cast<UTexture2D>(D.Icon);
        auto* H=PC->GetHUD();
        FVector2D Pos;
        if(!Manager.IsValid() || !IsValid(H) || !IsValid(Icon) || !Normalize(MapManager.Get(),Location,Pos))
        {
            if(Test) UE_LOG(LogFactoryBriefing,Warning,TEXT("Locator unavailable rep=%d map=%d icon=%d hud=%d"),Manager.IsValid(),MapManager.IsValid(),IsValid(Icon),IsValid(H));
            return false;
        }
        if(Id==D.Id && Target.Get()==B) return true;
        Clear();
        Destination=Location; BuildingClass=D.BuildingClass; NextResolve=0;
        QA=Test; Target=B; Id=D.Id; Hud=H; UV=Pos;
        Name=FString::Printf(TEXT("%s  #%03u"),*D.Name,D.Id);
        auto* Factory=reinterpret_cast<AFGActorRepresentationManager*>(Manager.Get());
        auto* Detached=Factory->CreateNewRepresentationNoActor(Location,Icon,
            FLinearColor::FromSRGBColor(FColor(255,163,63)),0.f,true,false,static_cast<ERepresentationType>(0),{});
        auto* Obj=reinterpret_cast<UObject*>(Detached);
        if(!IsValid(Obj)){Clear(); return false;}
        Rep.Reset(Obj);
        if(auto* P=FindFProperty<FTextProperty>(Obj->GetClass(),TEXT("mRepresentationText")))
            P->SetPropertyValue_InContainer(Obj,FText::FromString(Name));
        if(auto* E=FindFProperty<FEnumProperty>(Obj->GetClass(),TEXT("mCompassViewDistance")))
        {
            const int64 Always=E->GetEnum()->GetValueByNameString(TEXT("CVD_Always"));
            if(Always>=0) E->GetUnderlyingProperty()->SetIntPropertyValue(E->ContainerPtrToValuePtr<void>(Obj),Always);
        }
        Audit(TEXT("before"));
        if(!Notify(H,Obj,TEXT("OnActorRepresentationAdded"))){Clear(); return false;}
        if(!SetDeviceBrush(H,Obj,Icon,Test) && Test) UE_LOG(LogFactoryBriefing,Warning,TEXT("Locator brush missing"));
        Audit(TEXT("added"));
        Draw(V,Icon);
        return true;
    }
    void Open(APlayerController* PC)
    {
        Opening=Toggle(PC);
        Deadline=FPlatformTime::Seconds()+3;
        NextCheck=0; Phase=0;
    }
    template<class Describe> void Update(APlayerController* PC,UGameViewportClient* V,bool Panel,Describe GetDetails)
    {
        if(!Id) return;
        auto* B=Target.Get();
        const bool Remote=PC->GetNetMode()==NM_Client;
        if(B && B->IsActorBeingDestroyed()) B=nullptr;
        if((!B && !Remote) || !Hud.IsValid() || PC->GetHUD()!=Hud.Get() ||
            Viewport.Get()!=V || !Unlocked(PC->GetWorld())) {Clear(); return;}
        const double Now=FPlatformTime::Seconds();
        if(Remote && !B && Now>=NextResolve)
        {
            NextResolve=Now+1;
            APawn* P=PC->GetPawn();
            if(P && FVector::DistSquared(P->GetActorLocation(),Destination)<FMath::Square(6500.))
                if(auto* Class=FindObject<UClass>(nullptr,*BuildingClass);Class && Class->IsChildOf(AActor::StaticClass()))
                    for(TActorIterator<AActor> It(PC->GetWorld(),Class);It;++It)
                        if(!It->IsActorBeingDestroyed() && It->GetActorLocation().Equals(Destination,2.0))
                        {
                            B=*It; Target=B; Near.Height=LabelHeight(B); break;
                        }
        }
        const bool Cursor=PC->ShouldShowMouseCursor() && !Panel;
        if(!Cursor || Now>=NextCheck)
        {
            if(!Cursor || !IsOpen(Map.Get()))
            {
                Map=Cursor?FindMap(PC->GetWorld()):nullptr;
                if(!Cursor && Phase>0) Opening=false;
                Phase=0;
            }
            NextCheck=Cursor?Now+0.25:0;
        }
        if(Opening && !Map.IsValid() && Now>Deadline) Opening=false;
        auto* W=Map.Get();
        if(W && Opening)
        {
            if(++Phase==2)
            {
                const double Z=Field<FDoubleProperty>(W,TEXT("mCurrentZoom"),1.);
                if(Z<4) Zoom(W,4.);
            }
            if(Phase==5)
            {
                const bool Done=Center(W,UV);
                ExpandedUntil=Now+4;
                Opening=false;
                if(QA) UE_LOG(LogFactoryBriefing,Display,TEXT("Locator center=%d zoom=%.3f"),Done,Field<FDoubleProperty>(W,TEXT("mCurrentZoom"),0.));
            }
        }
        APawn* Pawn=PC->GetPawn();
        const bool Refresh=Now>=NextRead;
        if(Refresh)
        {
            NextRead=Now+0.15;
            FString Delta;
            if(IsValid(Pawn))
            {
                const FVector Diff=(Destination-Pawn->GetActorLocation())/100.;
                const int32 Z=FMath::RoundToInt(Diff.Z);
                Delta=FString::Printf(TEXT("%.0f m    %s %d m"),Diff.Size(),Z>0?TEXT("↑"):Z<0?TEXT("↓"):TEXT("±"),FMath::Abs(Z));
            }
            Info=Name+TEXT("    ")+Delta;
            FString Bearing;
            if(IsValid(Pawn))
            {
                const FVector Dir=Destination-Pawn->GetActorLocation();
                const double Angle=FMath::FindDeltaAngleDegrees(PC->GetControlRotation().Yaw,Dir.Rotation().Yaw);
                if(Dir.Size2D()>100.)
                    Bearing=FMath::Abs(Angle)<3.?TEXT("    正前方"):FString::Printf(TEXT("    %s %.0f°"),Angle>0?TEXT("右"):TEXT("左"),FMath::Abs(Angle));
            }
            Readout->SetText(FText::FromString(Info+Bearing));
            Title->SetText(FText::FromString(Name));
            const bool Expanded=Hover || Now<ExpandedUntil;
            const FString Details=Expanded && W?GetDetails(false):FString();
            Description->SetText(FText::FromString(Expanded && !Details.IsEmpty()?Details+TEXT("\n")+Delta:Delta));
        }
        const auto& G=Layer->GetCachedGeometry();
        const FVector2D Size=G.GetLocalSize();
        Layout->StripAt=FVector2D((Size.X-Strip->GetDesiredSize().X)*.5,FMath::Max(Size.Y*.153,176.));
        const bool Playing=!Cursor && !Panel && !Opening && Pawn && Hud->bShowHUD;
        const bool Tagged=Near.Update(PC,V,B,Playing && B,Size,Now,[&](){return GetDetails(true);});
        Strip->SetVisibility(Playing && !Tagged?EVisibility::HitTestInvisible:EVisibility::Hidden);
        if(QA && Refresh && Playing && B)
        {
            auto* C=ObjectField(Pawn,TEXT("mOutlineComponent"));
            const FString Color=C?FBriefOutline::ColorOf(C,B):TEXT("no_component");
            UE_LOG(LogFactoryBriefing,Display,TEXT("NearView id=%u label=%d highlight=%d range=%d shown=%d owned=%d native=%s height=%.0f pos=%.0f,%.0f meters=%.1f"),
              Id,Near.Label,Near.Highlight,Near.InRange,Tagged,Near.Outline.Device.IsValid(),*Color,Near.Height,
              Near.Position->X,Near.Position->Y,FVector::Distance(Pawn->GetActorLocation(),B->GetActorLocation())/100.);
        }
        bool Show=false;
        if(auto* Surface=Cast<UWidget>(ObjectField(W,TEXT("mMap"))))
        {
            const auto& S=Surface->GetCachedGeometry();
            const FVector2D P=G.AbsoluteToLocal(S.LocalToAbsolute(UV*FVector2D(S.GetLocalSize())));
            Layout->Anchor=P-FVector2D(21,21);
            const FVector2D Box=Card->GetDesiredSize();
            Layout->CardAt=FVector2D(P.X+Box.X+40>Size.X?P.X-Box.X-27:P.X+27,FMath::Clamp(P.Y-Box.Y*.5,0.,FMath::Max(0.,Size.Y-Box.Y)));
            const FVector2D Pointer=G.AbsoluteToLocal(FSlateApplication::Get().GetCursorPos());
            Hover=FMath::Abs(Pointer.X-P.X)<=24 && FMath::Abs(Pointer.Y-P.Y)<=24;
            Show=!Opening && P.X>30 && P.X<Size.X-30 && P.Y>Size.Y*.10 && P.Y<Size.Y*.89;
            // Clip against the native filter list without routing input into it.
            if(Show && P.X<Size.X*.40)
            {
                auto* Outer=W->GetTypedOuter<UUserWidget>();
                auto* Menu=Cast<UWidget>(ObjectField(Outer,TEXT("BPW_MapMenu")));
                if(IsValid(Menu) && Menu->IsVisible() && Menu->GetCachedGeometry().IsUnderLocation(G.LocalToAbsolute(P)))
                    Show=false;
            }
            if(QA && Refresh && Show)
                UE_LOG(LogFactoryBriefing,Display,TEXT("Locator screen=%.1f,%.1f viewport=%.0fx%.0f map=%.0fx%.0f scale=%.3f zoom=%.3f"),
                    P.X,P.Y,Size.X,Size.Y,double(S.GetLocalSize().X),double(S.GetLocalSize().Y),double(S.LocalToAbsolute(FVector2D(1,0)).X-S.LocalToAbsolute(FVector2D::ZeroVector).X),
                    Field<FDoubleProperty>(W,TEXT("mCurrentZoom"),0.));
        }
        Badge->SetVisibility(Show?EVisibility::HitTestInvisible:EVisibility::Hidden);
        Card->SetVisibility(Show?EVisibility::HitTestInvisible:EVisibility::Hidden);
    }
};
}
