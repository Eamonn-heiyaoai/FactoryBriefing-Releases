// SPDX-License-Identifier: MPL-2.0
// Included in BriefNav. Only touch the active player's outline for this
// exact actor. Another owner may replace our color at any time.
struct FBriefOutline
{
    TWeakObjectPtr<UObject> Component;
    TWeakObjectPtr<AActor> Device;
    static constexpr const TCHAR* Tint=TEXT("OC_USABLE");

    static FString ColorOf(UObject* C,AActor* B,FName List=TEXT("mActorOutlineStates"))
    {
        auto* A=FindFProperty<FArrayProperty>(C->GetClass(),List);
        auto* S=A?CastField<FStructProperty>(A->Inner):nullptr;
        if(!S) return TEXT("unavailable");
        auto* ActorKey=FindFProperty<FObjectPropertyBase>(S->Struct,TEXT("Actor"));
        auto* Color=FindFProperty<FEnumProperty>(S->Struct,TEXT("OutlineColor"));
        if(!ActorKey || !Color || !Color->GetEnum()) return TEXT("unavailable");
        FScriptArrayHelper States(A,A->ContainerPtrToValuePtr<void>(C));
        for(int I=0;I<States.Num();++I)
        {
            auto* Row=States.GetRawPtr(I);
            if(ActorKey->GetObjectPropertyValue_InContainer(Row)!=B) continue;
            const auto Code=Color->GetUnderlyingProperty()->GetSignedIntPropertyValue(Color->ContainerPtrToValuePtr<void>(Row));
            return Color->GetEnum()->GetNameStringByValue(Code);
        }
        return TEXT("OC_NONE");
    }
    static bool Call(UObject* C,AActor* B,bool Show)
    {
        auto* Fn=C->FindFunction(Show?TEXT("ShowOutline"):TEXT("HideOutline"));
        if(!Fn || Fn->NumParms!=(Show?4:1)) return false;
        auto* TargetArg=FindFProperty<FObjectProperty>(Fn,Show?TEXT("actorToOutline"):TEXT("actor"));
        if(!TargetArg || !B->IsA(TargetArg->PropertyClass)) return false;
        FStructOnScope Args(Fn);
        auto* Data=Args.GetStructMemory();
        TargetArg->SetObjectPropertyValue_InContainer(Data,B);
        if(Show)
        {
            auto* Color=FindFProperty<FEnumProperty>(Fn,TEXT("color"));
            auto* Create=FindFProperty<FBoolProperty>(Fn,TEXT("createDefaultProxies"));
            auto* Only=FindFProperty<FBoolProperty>(Fn,TEXT("onlyHighlightProxies"));
            if(!Color || !Color->GetEnum() || !Create || !Only) return false;
            const int64 Code=Color->GetEnum()->GetValueByNameString(Tint);
            if(Code<=0) return false;
            Color->GetUnderlyingProperty()->SetIntPropertyValue(Color->ContainerPtrToValuePtr<void>(Data),Code);
            Create->SetPropertyValue_InContainer(Data,true);
            Only->SetPropertyValue_InContainer(Data,false);
        }
        C->ProcessEvent(Fn,Data);
        return true;
    }
    void Release()
    {
        auto* C=Component.Get();
        auto* B=Device.Get();
        Component.Reset(); Device.Reset();
        if(!C || !B || !B->GetWorld() || B->GetWorld()->bIsTearingDown || ColorOf(C,B)!=Tint) return;
        // A native use prompt can take over the same white outline without
        // changing its color. In that case the player's interaction owns it.
        auto* Scene=Cast<UActorComponent>(C);
        if(Scene && ObjectField(Scene->GetOwner(),TEXT("mBestUsableActor"))==B) return;
        Call(C,B,false);
    }
    static bool Building(APawn* Pawn)
    {
        auto* Gun=ObjectField(Pawn,TEXT("mBuildGun"));
        auto* Mode=IsValid(Gun)?FindFProperty<FEnumProperty>(Gun->GetClass(),TEXT("mCurrentStateEnum")):nullptr;
        return Mode && Mode->GetUnderlyingProperty()->GetSignedIntPropertyValue(Mode->ContainerPtrToValuePtr<void>(Gun))!=0;
    }
    void Update(APawn* Pawn,AActor* B,bool Wanted)
    {
        auto* C=Wanted?ObjectField(Pawn,TEXT("mOutlineComponent")):nullptr;
        if(!IsValid(C) || ObjectField(Pawn,TEXT("mBestUsableActor"))==B)
        {
            Release();
            return;
        }
        if(Component.Get()!=C || Device.Get()!=B) Release();
        const FString Current=ColorOf(C,B);
        if(Component.IsValid() && Current==Tint) return;
        Component.Reset(); Device.Reset();
        if(Current!=TEXT("OC_NONE") || ColorOf(C,B,TEXT("mComponentSpecifiedActorOutlineStates"))!=TEXT("OC_NONE")) return;
        if(Call(C,B,true))
        {
            Component=C;
            Device=B;
        }
    }
};

// Building origins are usually on the floor. Use the clearance height, since
// instanced factory geometry can be missing from ordinary actor mesh bounds.
inline double LabelHeight(AActor* B)
{
    auto* Fn=B->FindFunction(TEXT("GetCombinedClearanceBox"));
    auto* Out=Fn?CastField<FStructProperty>(Fn->GetReturnProperty()):nullptr;
    if(Out && Fn->NumParms==1 && Out->Struct->GetFName()==TEXT("Box") && Out->GetElementSize()==sizeof(FBox))
    {
        FStructOnScope Args(Fn);
        B->ProcessEvent(Fn,Args.GetStructMemory());
        const auto& Box=*Out->ContainerPtrToValuePtr<FBox>(Args.GetStructMemory());
        if(Box.IsValid && Box.Max.Z>60 && Box.Max.Z<15000) return Box.Max.Z;
    }
    FVector Origin,Extent;
    B->GetActorBounds(false,Origin,Extent);
    return FMath::Clamp(Origin.Z+Extent.Z-B->GetActorLocation().Z,200.,5000.);
}

struct FNearView
{
    bool Label=true,Highlight=true;
    FBriefOutline Outline;
    TSharedPtr<SBorder> Tag;
    TSharedPtr<STextBlock> Distance,Caption;
    TSharedPtr<FVector2D> Position;
    double Height=0,NextEffect=0;
    bool InRange=false;
    void Hide()
    {
        InRange=false;
        NextEffect=0;
        Outline.Release();
        if(Tag) Tag->SetVisibility(EVisibility::Hidden);
    }
    void Reset()
    {
        Hide();
        Tag.Reset(); Caption.Reset(); Distance.Reset(); Position.Reset();
    }
    void Draw(TSharedRef<SCanvas> Canvas,const FString& Name,const TSharedRef<FSlateBrush>& Icon,AActor* B)
    {
        Height=B?LabelHeight(B):0;
        Position=MakeShared<FVector2D>(0.,0.);
        const auto Orange=FLinearColor::FromSRGBColor(FColor(255,166,66));
        const FLinearColor Dark(0.012f,0.018f,0.024f,.94f);
        const auto Bold=FCoreStyle::GetDefaultFontStyle("Bold",14);
        Tag=Frame(Orange,FMargin(0,0,0,3),Frame(Dark,FMargin(9,6),
            SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth().Padding(0,0,9,0).VAlign(VAlign_Center)
                [Frame(FLinearColor(.76f,.78f,.79f),2,SNew(SBox).WidthOverride(34).HeightOverride(34)
                    [SNew(SImage).Image_Lambda([Icon](){return &Icon.Get();})])]
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
            [SNew(SVerticalBox)
                +SVerticalBox::Slot().AutoHeight()
                [SNew(SHorizontalBox)
                    +SHorizontalBox::Slot().FillWidth(1)[SNew(STextBlock).Text(FText::FromString(Name)).Font(Bold).ColorAndOpacity(Orange)]
                    +SHorizontalBox::Slot().AutoWidth().Padding(18,0,0,0)[SAssignNew(Distance,STextBlock).Font(Bold).ColorAndOpacity(FLinearColor::White)]]
                +SVerticalBox::Slot().AutoHeight().Padding(0,3,0,0)
                    [SAssignNew(Caption,STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",13)).ColorAndOpacity(FLinearColor::White)]
            ]));
        Tag->SetVisibility(EVisibility::Hidden);
        Canvas->AddSlot().Position_Lambda([At=Position](){return *At;})
            .Size_Lambda([Box=Tag](){return FVector2D(Box->GetDesiredSize());})[Tag.ToSharedRef()];
    }
    template<class Describe> bool Update(APlayerController* PC,UGameViewportClient* V,AActor* B,
        bool Visible,FVector2D Size,double Now,Describe GetDetails)
    {
        APawn* Pawn=PC->GetPawn();
        if(!Visible || !IsValid(Pawn) || !(Label||Highlight) || !V->Viewport){Hide();return false;}
        const FVector Base=B->GetActorLocation();
        const double Meters=FVector::Distance(Base,Pawn->GetActorLocation())*.01;
        if(Meters>50. || FBriefOutline::Building(Pawn)){Hide();return false;}
        InRange=true;
        if(Now>=NextEffect)
        {
            NextEffect=Now+.15;
            Outline.Update(Pawn,B,Highlight);
            if(Label)
            {
                Caption->SetText(FText::FromString(GetDetails()));
                Distance->SetText(FText::FromString(FString::Printf(TEXT("%.0f m"),Meters)));
            }
        }
        bool Shown=false;
        const FIntPoint Pixels=V->Viewport->GetSizeXY();
        if(Label && Pixels.X>0 && Pixels.Y>0 && Size.X>1 && Size.Y>1)
        {
            // Use the game viewport's DPI scale, not desktop pixel coordinates.
            const FVector2D Scale(Size.X/Pixels.X,Size.Y/Pixels.Y);
            const FVector2D Box=Tag->GetDesiredSize();
            FVector2D Top,Middle,Foot;
            const bool HasFoot=PC->ProjectWorldLocationToScreen(Base,Foot,true);
            const bool HasTop=PC->ProjectWorldLocationToScreen(Base+FVector::UpVector*(Height+45.),Top,true);
            const bool HasMid=PC->ProjectWorldLocationToScreen(Base+FVector::UpVector*(Height*.45),Middle,true);
            if(HasTop && HasMid && Box.X>0 && Box.X+20<Size.X)
            {
                Top*=Scale; Middle*=Scale;
                const double MinY=Size.Y*.19;
                const double MaxY=Size.Y*.89;
                const double Bottom=HasFoot?FMath::Max(Middle.Y,Foot.Y*Scale.Y):Middle.Y;
                if(Middle.X>0 && Middle.X<Size.X && Top.Y<MaxY && Bottom>=MinY && MaxY>MinY+Box.Y)
                {
                    *Position=FVector2D(FMath::Clamp(Top.X-Box.X*.5,10.,Size.X-Box.X-10.),
                        FMath::Clamp(Top.Y-Box.Y-10.,MinY,MaxY-Box.Y));
                    Shown=true;
                }
            }
        }
        Tag->SetVisibility(Shown?EVisibility::HitTestInvisible:EVisibility::Hidden);
        return Shown;
    }
};
