// SPDX-License-Identifier: MPL-2.0
// Status and configuration are snapshots. No rate threshold changes a state.
namespace
{
FString BriefIndicator(AActor* Building)
{
    auto* Fn=Building->FindFunction(TEXT("GetProductionIndicatorStatus"));
    auto* Prop=Fn?CastField<FEnumProperty>(Fn->GetReturnProperty()):nullptr;
    if(!Prop || Fn->NumParms!=1 || !Prop->GetEnum()) return {};
    FStructOnScope Params(Fn);
    Building->ProcessEvent(Fn,Params.GetStructMemory());
    auto* Value=Prop->ContainerPtrToValuePtr<void>(Params.GetStructMemory());
    return Prop->GetEnum()->GetNameStringByValue(Prop->GetUnderlyingProperty()->GetSignedIntPropertyValue(Value));
}

EBriefState BriefDeviceStatus(AActor* B,const FString& Lamp)
{
    if(Field<FBoolProperty>(B,TEXT("mIsProductionPaused"),false)) return EBriefState::Paused;
    if(!Kind(B,Types().Generator) && !Field<FBoolProperty>(B,TEXT("mHasPower"),true)) return EBriefState::NoPower;
    auto* Fn=B->FindFunction(TEXT("IsProducing"));
    auto* Out=Fn?CastField<FBoolProperty>(Fn->GetReturnProperty()):nullptr;
    if(Out && Fn->NumParms==1)
    {
        FStructOnScope Args(Fn);
        B->ProcessEvent(Fn,Args.GetStructMemory());
        if(Out->GetPropertyValue_InContainer(Args.GetStructMemory())) return EBriefState::Running;
        return Lamp==TEXT("IS_STANDBY")?EBriefState::Idle:EBriefState::Stopped;
    }
    if(Lamp==TEXT("IS_PRODUCING") || Lamp==TEXT("IS_PRODUCING_WITH_CRYSTAL")) return EBriefState::Running;
    if(Lamp==TEXT("IS_STANDBY")) return EBriefState::Idle;
    return EBriefState::Unknown;
}

double BriefBuffer(UObject* Inventory,UClass* Item,double Scale)
{
    auto* Fn=IsValid(Inventory)?Inventory->FindFunction(TEXT("GetNumItems")):nullptr;
    auto* Class=Fn?FindFProperty<FClassProperty>(Fn,TEXT("itemClass")):nullptr;
    auto* Quantity=Fn?CastField<FIntProperty>(Fn->GetReturnProperty()):nullptr;
    if(!Class || !Quantity || Fn->NumParms!=2 || !Item) return -1;
    FStructOnScope Data(Fn);
    Class->SetObjectPropertyValue_InContainer(Data.GetStructMemory(),Item);
    Inventory->ProcessEvent(Fn,Data.GetStructMemory());
    return Quantity->GetPropertyValue_InContainer(Data.GetStructMemory())*Scale;
}

// Only the construction recipe describes the building. Its current
// manufacturing recipe would yield the product's icon instead.
UObject* BriefBuildingIcon(AActor* Building,TMap<UClass*,UObject*>& ByRecipe)
{
    auto* Recipe=Cast<UClass>(ObjectField(Building,TEXT("mBuiltWithRecipe")));
    if(!IsValid(Recipe) || !Types().Recipe || !Recipe->IsChildOf(Types().Recipe)) return nullptr;
    if(auto* Found=ByRecipe.Find(Recipe)) return *Found;
    UObject* Result=nullptr;
    for(const auto& Product:Parts(Building,Recipe,false))
    {
        if(!IsValid(Product.Item)) continue;
        auto* Type=Cast<UClass>(ObjectField(Product.Item->GetDefaultObject(),TEXT("mBuildableClass")));
        if(!Type || !Building->IsA(Type)) continue;
        Result=DescriptorIcon(Product.Item);
        if(IsValid(Result)) break;
    }
    ByRecipe.Add(Recipe,Result);
    return Result;
}

void FillDevices(FBriefingState& State,FBriefData& Data,int32 Range,const FBriefRun& Now,const FFlowHistory* Past,
                 UClass* Item,double Scale,bool Made,const FBriefRouteView& Route)
{
    auto& Rows=Data.Devices;
    const auto* Series=Past?(Made?&Past->Makers:&Past->Users):nullptr;
    auto* Player=State.Controller.Get();
    APawn* Pawn=nullptr;
    if(Player) Pawn=Player->GetPawn();
    TMap<UClass*,UObject*> BuildingIcons;
    for(const auto& Entry:Now.Devices)
    {
        const auto& Unit=Entry.Value;
        if(!(Made?Unit.Made:Unit.Used)) continue;
        auto* B=Unit.Building;
        if(!IsValid(B)) continue;
        auto& D=Rows.AddDefaulted_GetRef();
        D.Id=Entry.Key;
        D.BuildingClass=B->GetClass()->GetPathName();
        if(auto* Recipe=Cast<UClass>(ObjectField(B,TEXT("mBuiltWithRecipe")))) D.BuildRecipe=Recipe->GetPathName();
        D.Icon=BriefBuildingIcon(B,BuildingIcons);
        D.Name=Field<FTextProperty>(B,TEXT("mDisplayName"),FText()).ToString();
        if(D.Name.IsEmpty()) D.Name=B->GetClass()->GetName();
        D.Rated=(Made?Unit.Rated.production:Unit.Rated.consumption)*Scale;
        D.Clock=Field<FFloatProperty>(B,TEXT("mCurrentPotential"),-1.f);
        D.Position=B->GetActorLocation()/100.;
        if(IsValid(Pawn)) D.Distance=FVector::Distance(B->GetActorLocation(),Pawn->GetActorLocation())/100.;
        D.Indicator=BriefIndicator(B);
        D.Status=BriefDeviceStatus(B,D.Indicator);
        if(const auto* Ports=State.Machines.Find(FBriefingMachineKey(B)))
            D.Buffer=BriefBuffer(Made?Ports->Output.Get():Ports->Input.Get(),Item,Scale);
        if(Series)
            if(const auto* Sample=Series->Find(D.Id))
                D.Actual=Sample->rate(State.LastSecond,Range)*Scale;
    }
    if(Series)
        for(const auto& Entry:*Series)
        {
            const auto* Unit=Now.Devices.Find(Entry.Key);
            if(Unit && (Made?Unit->Made:Unit->Used)) continue;
            const double Amount=Entry.Value.rate(State.LastSecond,Range)*Scale;
            if(Amount<=0) continue;
            auto& D=Rows.AddDefaulted_GetRef();
            D.Id=Entry.Key;
            D.Actual=Amount;
            D.Name=TEXT("历史记录");
        }
    Rows.Sort([](const FBriefDeviceView& A,const FBriefDeviceView& B){
        if((A.Rated<0)!=(B.Rated<0)) return A.Rated>=0;
        return A.Id<B.Id;
    });
    if(State.Probe.Enabled)
    {
        double Actual=0,Rated=0;
        int32 Live=0,Missing=0,Running=0,Indicators=0;
        for(const auto& D:Rows)
        {
            Actual+=D.Actual;
            if(D.Rated<0) continue;
            Rated+=D.Rated;
            ++Live;
            Missing+=D.Status==EBriefState::Unknown || D.Clock<0 || D.Buffer<0 || D.Distance<0;
            Running+=D.Status==EBriefState::Running;
            Indicators+=!D.Indicator.IsEmpty();
        }
        int32 WithIcon=0;
        for(const auto& D:Rows) if(D.Rated>=0 && IsValid(D.Icon)) ++WithIcon;
        UE_LOG(LogFactoryBriefing,Display,TEXT("DeviceIcons live=%d icons=%d"),Live,WithIcon);
        UE_LOG(LogFactoryBriefing,Display,TEXT("DeviceSum side=%s range=%d count=%d live=%d running=%d indicators=%d missing=%d actual=%.4f rated=%.4f error=%.7f"),
            Made?TEXT("made"):TEXT("used"),State.Range,Route.Count,Live,Running,Indicators,Missing,Actual,Rated,
            FMath::Abs(Actual-Route.Actual)+FMath::Abs(Rated-Route.Rated));
    }
}
}
