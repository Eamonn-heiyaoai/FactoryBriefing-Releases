// SPDX-License-Identifier: MPL-2.0
// Included once after FBriefingState. Read only the selected item's historical
// groups; current recipe capacity is independent of past output.
namespace
{
FString BriefRecipeName(UClass* Type)
{
    auto* Recipe=Types().Recipe;
    auto* CDO=Recipe ? Recipe->GetDefaultObject() : nullptr;
    auto* Fn=CDO ? CDO->FindFunction(TEXT("GetRecipeName")) : nullptr;
    auto* In=Fn ? FindFProperty<FClassProperty>(Fn,TEXT("inClass")) : nullptr;
    auto* Out=Fn ? CastField<FTextProperty>(Fn->GetReturnProperty()) : nullptr;
    if (!In || !Out || Fn->NumParms!=2) return {};
    FStructOnScope Params(Fn);
    In->SetObjectPropertyValue_InContainer(Params.GetStructMemory(),Type);
    CDO->ProcessEvent(Fn,Params.GetStructMemory());
    return Out->GetPropertyValue_InContainer(Params.GetStructMemory()).ToString();
}

void FillFlowRecipe(FBriefRouteView& View,UClass* Type,UWorld* World,const FBriefingCapacity& Capacity)
{
    if (!Type)
    {
        View.Name=TEXT("未分配配方");
        View.Hint=TEXT("物品发生变化时没有有效配方");
        return;
    }
    if (!Types().Recipe || !Type->IsChildOf(Types().Recipe))
    {
        const bool Generator=Types().Generator && Type->IsChildOf(Types().Generator);
        auto* Object=Type->GetDefaultObject();
        View.Name=Field<FTextProperty>(Object,TEXT("mDisplayName"),FText()).ToString();
        if (View.Name.IsEmpty()) View.Name=Generator ? TEXT("燃料发电") : TEXT("资源开采");
        View.Hint=Generator ? TEXT("发电机燃料与辅助物资消耗，核废料单列为产出") : TEXT("资源开采或抽取，速率受资源纯度和时钟影响");
        return;
    }
    View.Seconds=Field<FFloatProperty>(Type->GetDefaultObject(),TEXT("mManufactoringDuration"),0.f);
    FBriefingRecipeRates Archived;
    const auto* Recipe=Capacity.Recipes.Find(Type);
    if (!Recipe)
    {
        Archived.Inputs=Parts(World,Type,true);
        Archived.Outputs=Parts(World,Type,false);
        Recipe=&Archived;
    }
    auto Read=[](const TArray<FPart>& PartsList,TArray<FBriefPartView>& Dest)
    {
        for (const auto& Part:PartsList)
        {
            if (!IsValid(Part.Item)) continue;
            const bool Fluid=IsBriefingFluid(Part.Item);
            Dest.Add({Part.Item->GetPathName(),DisplayName(Part.Item),Part.Amount*Briefing::unit(Fluid),Fluid,DescriptorIcon(Part.Item)});
        }
    };
    Read(Recipe->Inputs,View.Inputs);
    Read(Recipe->Outputs,View.Outputs);
    FString Name=BriefRecipeName(Type);
    if (Name.IsEmpty()) Name=View.Outputs.IsEmpty()?Type->GetName():View.Outputs[0].Name;
    const bool Alt=Type->GetPathName().Contains(TEXT("/AlternateRecipes/")) || Type->GetName().Contains(TEXT("Alternate"));
    if (Alt && !Name.Contains(TEXT("替代")) && !Name.Contains(TEXT("替换"))) Name=TEXT("替代 · ")+Name;
    View.Name=Name;
    View.Hint=FString::Printf(TEXT("%s配方  ·  %s  ·  标准周期 %g 秒"),Alt?TEXT("替代"):TEXT("标准"),*Name,View.Seconds);
    auto Describe=[&](const TArray<FBriefPartView>& PartsList,const TCHAR* Role)
    {
        for(int32 I=0;I<PartsList.Num();++I)
        {
            const auto& P=PartsList[I];
            const bool Extra=I>0 && &PartsList==&View.Outputs;
            View.Hint+=FString::Printf(TEXT("\n%s  %s   %g %s/次   %.2f /分钟"),Extra?TEXT("副产物"):Role,*P.Name,
                P.Amount,P.Fluid?TEXT("m³"):TEXT("件"),P.Amount*Briefing::cycles(View.Seconds,false));
        }
    };
    Describe(View.Inputs,TEXT("输入")); Describe(View.Outputs,TEXT("产出"));
}

void BuildFlowDetails(FBriefingState& State,FBriefData& Data,int32 Range,const FBriefingCapacity& Capacity,const FBriefingRow& Row,UWorld* World)
{
    const auto Key=FBriefingItemKey(FindObject<UClass>(nullptr,*Row.Key));
    auto& Panel=Data;
    const auto* Current=Capacity.Runs.Find(Key);
    const auto* History=State.Flows.Find(Key);
    TSet<FBriefingItemKey> Keys;
    if (Current) for(const auto& Entry:*Current) Keys.Add(Entry.Key);
    if (History) for(const auto& Entry:*History) Keys.Add(Entry.Key);
    const double Scale=Briefing::unit(Row.Fluid);
    bool FoundDeviceRoute=false;
    const FBriefRun Empty;
    for(const auto& Route:Keys)
    {
        const auto* Match=Current?Current->Find(Route):nullptr;
        const auto& Now=Match?*Match:Empty;
        const auto* Past=History ? History->Find(Route) : nullptr;
        const auto Actual=Past ? Past->Samples->rate(State.LastSecond,Range).scaled(Scale) : Briefing::Pair{};
        const auto Rated=Now.Rated.scaled(Scale);
        for(int32 Side=0;Side<2;++Side)
        {
            const bool Made=Side==0;
            FBriefRouteView View;
            View.Count=Made?Now.Makers:Now.Users;
            View.Actual=Made?Actual.production:Actual.consumption;
            if (!View.Count && View.Actual==0) continue;
            View.Rated=Made?Rated.production:Rated.consumption;
            View.Efficiency=Briefing::percent(View.Actual,View.Rated);
            View.Share=Briefing::percent(View.Actual,Made?Row.Actual.production:Row.Actual.consumption);
            View.Id=FString(Made?TEXT("+"):TEXT("-"))+GetPathNameSafe(Route.Get());
            FillFlowRecipe(View,Route.Get(),World,Capacity);
            if(View.Id==Panel.View.DeviceRoute)
            {
                FoundDeviceRoute=true;
                FillDevices(State,Data,Range,Now,Past,Key.Get(),Scale,Made,View);
            }
            (Made?Panel.Made:Panel.Used).Add(MoveTemp(View));
        }
    }
    if(!FoundDeviceRoute) {Panel.View.DeviceRoute.Reset(); Panel.View.DevicePage=0;}
    auto Sort=[](const FBriefRouteView& A,const FBriefRouteView& B)
    {
        if (A.Rated!=B.Rated) return A.Rated>B.Rated;
        return A.Id<B.Id;
    };
    Panel.Made.Sort(Sort); Panel.Used.Sort(Sort);
    if (State.Probe.Enabled)
    {
        Briefing::Pair A,R;
        for(const auto& Path:Panel.Made){ A.production+=Path.Actual; R.production+=Path.Rated; }
        for(const auto& Path:Panel.Used){ A.consumption+=Path.Actual; R.consumption+=Path.Rated; }
        const double Error=FMath::Abs(A.production-Row.Actual.production)+FMath::Abs(A.consumption-Row.Actual.consumption)
            +FMath::Abs(R.production-Row.Rated.production)+FMath::Abs(R.consumption-Row.Rated.consumption);
        UE_LOG(LogFactoryBriefing,Display,TEXT("Balance item=%s range=%d sources=%d uses=%d error=%.6f"),
            *Row.Name,Range,Panel.Made.Num(),Panel.Used.Num(),Error);
    }
}
}
