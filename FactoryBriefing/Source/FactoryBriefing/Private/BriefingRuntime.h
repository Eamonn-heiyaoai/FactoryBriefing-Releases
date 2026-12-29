// SPDX-License-Identifier: MPL-2.0
#pragma once
#include "CoreMinimal.h"
#include "EngineUtils.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"
#include "BriefingRates.h"

// Typed reflection only. No offsets or private game binaries are linked into the mod.
namespace BriefingRuntime
{
using FBriefingItemKey = TWeakObjectPtr<UClass>;
using FBriefingMachineKey = TWeakObjectPtr<AActor>;
using FBriefingInventory = TWeakObjectPtr<UObject>;
struct FBriefingChange { FBriefingItemKey Item, Route; uint32 DeviceId; Briefing::Pair Amount; };
struct FBriefingPorts { TStrongObjectPtr<UBriefingTap> Tap; FBriefingInventory Input; FBriefingInventory Output; };

inline UClass* Resolve(const TCHAR* Path)
{
    return FindObject<UClass>(nullptr,Path);
}
struct FTypes
{
    UClass* Storage = Resolve(TEXT("/Script/FactoryGame.FGBuildableStorage"));
    UClass* Reservoir = Resolve(TEXT("/Script/FactoryGame.FGBuildablePipeReservoir"));
    UClass* Depot = Resolve(TEXT("/Script/FactoryGame.FGCentralStorageSubsystem"));
    UClass* Registry = Resolve(TEXT("/Script/FactoryGame.FGBuildableSubsystem"));
    UClass* Manufacturer = Resolve(TEXT("/Script/FactoryGame.FGBuildableManufacturer"));
    UClass* Extractor = Resolve(TEXT("/Script/FactoryGame.FGBuildableResourceExtractor"));
    UClass* Generator = Resolve(TEXT("/Script/FactoryGame.FGBuildableGeneratorFuel"));
    UClass* Nuclear = Resolve(TEXT("/Script/FactoryGame.FGBuildableGeneratorNuclear"));
    UClass* Recipe = Resolve(TEXT("/Script/FactoryGame.FGRecipe"));
    UClass* Descriptor = Resolve(TEXT("/Script/FactoryGame.FGItemDescriptor"));
};
inline const FTypes& Types() { static const FTypes T; return T; }
inline bool Kind(UObject* Obj, UClass* Type) { return Type && Obj && Obj->IsA(Type); }

inline UObject* ObjectField(UObject* Obj, FName Name)
{
    auto* Prop = Obj ? FindFProperty<FObjectPropertyBase>(Obj->GetClass(),Name) : nullptr;
    return Prop ? Prop->GetObjectPropertyValue_InContainer(Obj) : nullptr;
}
// Resource descriptors may supply their texture through the virtual getter
// or the resident large icon, even when the small icon property is empty.
inline UObject* DescriptorIcon(UClass* Item)
{
    auto* Descriptor=Item?Item->GetDefaultObject():nullptr;
    if (!Descriptor) return nullptr;
    auto* Icon=ObjectField(Descriptor,TEXT("mSmallIcon"));
    if (IsValid(Icon)) return Icon;
    Icon=ObjectField(Descriptor,TEXT("mPersistentBigIcon"));
    if (IsValid(Icon)) return Icon;
    for (FName Getter : {FName(TEXT("GetSmallIconFromInstance")), FName(TEXT("GetBigIconFromInstance"))})
    {
        auto* Func=Descriptor->FindFunction(Getter);
        auto* Result=Func?CastField<FObjectPropertyBase>(Func->GetReturnProperty()):nullptr;
        if(!Result || Func->NumParms!=1) continue;
        FStructOnScope Params(Func);
        Descriptor->ProcessEvent(Func,Params.GetStructMemory());
        Icon=Result->GetObjectPropertyValue_InContainer(Params.GetStructMemory());
        if(IsValid(Icon)) return Icon;
    }
    return nullptr;
}
template<typename P,typename T>
T Field(UObject* Obj, FName Name, T Fallback)
{
    auto* Prop = Obj ? FindFProperty<P>(Obj->GetClass(),Name) : nullptr;
    return Prop ? Prop->GetPropertyValue_InContainer(Obj) : Fallback;
}
inline float Rate(UObject* Obj, FName Name)
{
    UFunction* Fn = Obj->FindFunction(Name);
    auto* Out = Fn ? CastField<FFloatProperty>(Fn->GetReturnProperty()) : nullptr;
    if (!Out || Fn->NumParms != 1) return 0;
    FStructOnScope Data(Fn);
    Obj->ProcessEvent(Fn,Data.GetStructMemory());
    return Out->GetPropertyValue_InContainer(Data.GetStructMemory());
}
inline UClass* Resource(UObject* Obj,FName Getter=TEXT("GetResourceClass"))
{
    if (!IsValid(Obj)) return nullptr;
    UFunction* Fn = Obj->FindFunction(Getter);
    auto* Out = Fn ? CastField<FClassProperty>(Fn->GetReturnProperty()) : nullptr;
    if (!Out || Fn->NumParms != 1) return nullptr;
    FStructOnScope Data(Fn);
    Obj->ProcessEvent(Fn,Data.GetStructMemory());
    return Cast<UClass>(Out->GetObjectPropertyValue_InContainer(Data.GetStructMemory()));
}
inline FString DisplayName(UClass* Item)
{
    auto* Descriptor = Types().Descriptor;
    UObject* CDO = Descriptor ? Descriptor->GetDefaultObject() : nullptr;
    auto* Fn = CDO ? CDO->FindFunction(TEXT("GetItemName")) : nullptr;
    auto* Arg = Fn ? FindFProperty<FClassProperty>(Fn,TEXT("inClass")) : nullptr;
    auto* Out = Fn ? CastField<FTextProperty>(Fn->GetReturnProperty()) : nullptr;
    if (Arg && Out && Fn->NumParms == 2)
    {
        FStructOnScope Data(Fn);
        Arg->SetObjectPropertyValue_InContainer(Data.GetStructMemory(),Item);
        CDO->ProcessEvent(Fn,Data.GetStructMemory());
        return Out->GetPropertyValue_InContainer(Data.GetStructMemory()).ToString();
    }
    return Field<FTextProperty>(Item->GetDefaultObject(),TEXT("mDisplayName"),FText()).ToString();
}
inline bool IsBriefingFluid(UClass* Item)
{
    auto* Obj = Item->GetDefaultObject();
    auto* Form = FindFProperty<FEnumProperty>(Item,TEXT("mForm"));
    if (!Form) return false;
    const auto Value = Form->GetUnderlyingProperty()->GetSignedIntPropertyValue(Form->ContainerPtrToValuePtr<void>(Obj));
    const auto Name = Form->GetEnum()->GetNameStringByValue(Value);
    return Name == TEXT("RF_LIQUID") || Name == TEXT("RF_GAS");
}

inline void Listen(UObject* Obj,FName Event,UObject* Receiver,FName Callback,bool Add)
{
    auto* P = FindFProperty<FMulticastDelegateProperty>(Obj->GetClass(),Event);
    auto* Fn = Receiver->FindFunction(Callback);
    if (!P || !P->SignatureFunction || !Fn || Fn->NumParms != P->SignatureFunction->NumParms ||
        Fn->ParmsSize != P->SignatureFunction->ParmsSize)
    {
        UE_LOG(LogTemp,Warning,TEXT("FactoryBriefing: unavailable event %s"),*Event.ToString());
        return;
    }
    FScriptDelegate Binding;
    Binding.BindUFunction(Receiver,Callback);
    void* Value = P->ContainerPtrToValuePtr<void>(Obj);
    if (Add) P->AddDelegate(Binding,Obj,Value);
    else P->RemoveDelegate(Binding,Obj,Value);
}
inline AActor* RegistryFor(UWorld* World)
{
    if (Types().Registry)
        for (TActorIterator<AActor> It(World,Types().Registry); It; ++It) return *It;
    return nullptr;
}
template<class Visitor>
void EachBuilding(AActor* Registry, Visitor Visit)
{
    auto* P = FindFProperty<FArrayProperty>(Registry->GetClass(),TEXT("mBuildables"));
    auto* Inner = P ? CastField<FObjectPropertyBase>(P->Inner) : nullptr;
    if (!Inner) return;
    FScriptArrayHelper All(P,P->ContainerPtrToValuePtr<void>(Registry));
    for (int32 I=0; I<All.Num(); ++I)
        Visit(Cast<AActor>(Inner->GetObjectPropertyValue(All.GetRawPtr(I))));
}

// Snapshot dedicated stores only. Stock movements never enter production events.
// Containers expose inventory units. The reservoir getter already returns cubic metres.
struct FBriefStock { double Local=0; int64 Cloud=0; };
struct FBriefStores
{
    TMap<FBriefingItemKey,FBriefStock> Items;
    TSet<UObject*> Seen;
    int32 Boxes=0, Tanks=0, Depots=0, Missing=0;
    void ReadStacks(UObject* Owner,bool Cloud)
    {
        if (!IsValid(Owner)) { ++Missing; return; }
        if (Seen.Contains(Owner)) return;
        Seen.Add(Owner);
        auto* Array=FindFProperty<FArrayProperty>(Owner->GetClass(),Cloud ? TEXT("mStoredItems") : TEXT("mInventoryStacks"));
        auto* Inner=Array ? CastField<FStructProperty>(Array->Inner) : nullptr;
        if (!Inner) { ++Missing; return; }
        auto* Nested=Cloud ? nullptr : FindFProperty<FStructProperty>(Inner->Struct,TEXT("Item"));
        auto* Type=FindFProperty<FClassProperty>(Nested ? Nested->Struct.Get() : Inner->Struct.Get(),TEXT("ItemClass"));
        auto* Count=FindFProperty<FIntProperty>(Inner->Struct,Cloud ? TEXT("Amount") : TEXT("NumItems"));
        if (!Type || !Count || (!Cloud && !Nested)) { ++Missing; return; }
        if (Cloud) ++Depots; else ++Boxes;
        FScriptArrayHelper Entries(Array,Array->ContainerPtrToValuePtr<void>(Owner));
        for (int32 Index=0;Index<Entries.Num();++Index)
        {
            const void* Entry=Entries.GetRawPtr(Index);
            const int32 Amount=Count->GetPropertyValue_InContainer(Entry);
            if (Amount<=0) continue;
            const void* Data=Nested ? Nested->ContainerPtrToValuePtr<void>(Entry) : Entry;
            auto* Item=Cast<UClass>(Type->GetObjectPropertyValue_InContainer(Data));
            if (!IsValid(Item)) continue;
            auto& Value=Items.FindOrAdd(FBriefingItemKey(Item));
            if (Cloud) Value.Cloud+=Amount;
            else Value.Local+=Amount*Briefing::unit(IsBriefingFluid(Item));
        }
    }
    void ReadBuilding(AActor* Building)
    {
        if (Kind(Building,Types().Storage))
            ReadStacks(ObjectField(Building,TEXT("mStorageInventory")),false);
        else if (Kind(Building,Types().Reservoir))
        {
            ++Tanks;
            const float Volume=Rate(Building,TEXT("GetFluidContent"));
            if (!(Volume>0)) return;
            if (auto* Item=Resource(Building,TEXT("GetFluidDescriptor")))
                Items.FindOrAdd(FBriefingItemKey(Item)).Local+=Volume;
            else ++Missing;
        }
    }
};
struct FPart { UClass* Item; int32 Amount; };
inline TArray<FPart> Parts(UObject* WorldContext,UClass* Recipe,bool Inputs)
{
    TArray<FPart> Result;
    auto* CDO = Types().Recipe ? Types().Recipe->GetDefaultObject() : nullptr;
    auto* Fn = CDO ? CDO->FindFunction(Inputs ? TEXT("GetIngredients") : TEXT("GetProducts")) : nullptr;
    auto* In = Fn ? FindFProperty<FClassProperty>(Fn,TEXT("inClass")) : nullptr;
    auto* Ctx = Fn ? FindFProperty<FObjectPropertyBase>(Fn,TEXT("worldContext")) : nullptr;
    auto* Arr = Fn ? CastField<FArrayProperty>(Fn->GetReturnProperty()) : nullptr;
    auto* Elem = Arr ? CastField<FStructProperty>(Arr->Inner) : nullptr;
    if (!In || !Elem || (Inputs && !Ctx)) return Result;
    auto* Class = FindFProperty<FClassProperty>(Elem->Struct,TEXT("ItemClass"));
    auto* Count = FindFProperty<FIntProperty>(Elem->Struct,TEXT("Amount"));
    if (!Class || !Count) return Result;
    FStructOnScope Data(Fn);
    In->SetObjectPropertyValue_InContainer(Data.GetStructMemory(),Recipe);
    if (Ctx) Ctx->SetObjectPropertyValue_InContainer(Data.GetStructMemory(),WorldContext);
    CDO->ProcessEvent(Fn,Data.GetStructMemory());
    FScriptArrayHelper Array(Arr,Arr->ContainerPtrToValuePtr<void>(Data.GetStructMemory()));
    for (int32 I=0; I<Array.Num(); ++I)
    {
        const void* Entry = Array.GetRawPtr(I);
        Result.Add(FPart{Cast<UClass>(Class->GetObjectPropertyValue_InContainer(Entry)),
                         Count->GetPropertyValue_InContainer(Entry)});
    }
    return Result;
}
struct FBriefingRecipeRates { TArray<FPart> Inputs; TArray<FPart> Outputs; };
struct FBriefDeviceRun
{
    AActor* Building=nullptr; // Borrowed for this RefreshReport only.
    Briefing::Pair Rated;
    bool Made=false, Used=false;
};
struct FBriefRun
{
    TMap<uint32,FBriefDeviceRun> Devices;
    Briefing::Pair Rated;
    int32 Makers=0,Users=0;
};
struct FBriefingCapacity
{
    TMap<FBriefingItemKey, Briefing::Pair> Totals;
    TMap<UClass*, FBriefingRecipeRates> Recipes;
    TMap<FBriefingItemKey,TMap<FBriefingItemKey,FBriefRun>> Runs;
    UClass* DetailItem=nullptr;
    AActor* CurrentBuilding=nullptr;
    uint32 DeviceId=0;
    UClass* Route=nullptr;
    void Add(UClass* Item,Briefing::Pair Amount,bool Out=false)
    {
        if (!Item) return;
        Totals.FindOrAdd(FBriefingItemKey(Item)).add(Amount);
        auto& Run=Runs.FindOrAdd(FBriefingItemKey(Item)).FindOrAdd(FBriefingItemKey(Route));
        Run.Rated.add(Amount);
        if(Item==DetailItem)
        {
            auto& Device=Run.Devices.FindOrAdd(DeviceId);
            Device.Building=CurrentBuilding;
            Device.Rated.add(Amount);
            bool& Included=Out?Device.Made:Device.Used;
            if(Included) return;
            Included=true;
        }
        if (Out) ++Run.Makers; else ++Run.Users;
    }
    void Include(AActor* B,uint32 Id)
    {
        CurrentBuilding=B;
        DeviceId=Id;
        Route=B->GetClass();
        const bool Paused = Field<FBoolProperty>(B,TEXT("mIsProductionPaused"),false);
        if (Kind(B,Types().Manufacturer))
        {
            UClass* Recipe = Cast<UClass>(ObjectField(B,TEXT("mCurrentRecipe")));
            if (!Recipe) return;
            Route=Recipe;
            auto* R = Recipes.Find(Recipe);
            if (!R)
            {
                R = &Recipes.Add(Recipe);
                R->Inputs = Parts(B,Recipe,true);
                R->Outputs = Parts(B,Recipe,false);
            }
            const double Speed = Briefing::cycles(Rate(B,TEXT("GetProductionCycleTime")),Paused);
            const double Boost = Field<FFloatProperty>(B,TEXT("mCurrentProductionBoost"),1.f);
            for (const auto& Part : R->Inputs) Add(Part.Item,Briefing::recipe(0,Part.Amount,Speed,1));
            for (const auto& Part : R->Outputs) Add(Part.Item,Briefing::recipe(Part.Amount,0,Speed,Boost),true);
        }
        else if (Kind(B,Types().Extractor))
        {
            auto* Item = Resource(ObjectField(B,TEXT("mExtractableResource")));
            if (Item)
                Add(Item,{Paused ? 0 : Rate(B,TEXT("GetExtractionPerMinute"))/Briefing::unit(IsBriefingFluid(Item)),0},true);
        }
        else if (Kind(B,Types().Generator))
        {
            if (Field<FBoolProperty>(B,TEXT("mRequiresSupplementalResource"),false))
                Add(Cast<UClass>(ObjectField(B,TEXT("mSupplementalResourceClass"))),
                    {0,Paused ? 0 : Rate(B,TEXT("GetSupplementalConsumptionRateMaximum"))*60000.0});
            UClass* Fuel = Cast<UClass>(ObjectField(B,TEXT("mCurrentFuelClass")));
            if (!Fuel) return;
            auto* CDO = Fuel->GetDefaultObject();
            const double Demand = Briefing::fuelPerMinute(Paused ? 0 : Rate(B,TEXT("GetPowerProductionCapacity")),
                Field<FFloatProperty>(CDO,TEXT("mEnergyValue"),0.f));
            Add(Fuel,{0,Demand});
            if (Kind(B,Types().Nuclear))
                Add(Cast<UClass>(ObjectField(CDO,TEXT("mSpentFuelClass"))),
                    {Demand*Field<FIntProperty>(CDO,TEXT("mAmountOfWaste"),0),0},true);
        }
    }
};
}
