// SPDX-License-Identifier: MPL-2.0
#include "BriefingSubsystem.h"
#include "BriefingPanel.h"
#include "BriefingProbe.h"
#include "BriefingRuntime.h"
#include "Containers/Queue.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameStateBase.h"
#include "Misc/SecureHash.h"
#include "InputCoreTypes.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Widgets/SViewport.h"

DEFINE_LOG_CATEGORY_STATIC(LogFactoryBriefing, Log, All);

using namespace BriefingRuntime;

// Opaque imports matching the public Win64 FGSaveSession.h SDK signatures.
// The lightweight build host does not link the full editor project. Never
// instantiate a session or rely on its layout. The game owns this object.
class UFGSaveSession
{
public:
    static __declspec(dllimport) UFGSaveSession* Get(UWorld* World);
    __declspec(dllimport) FString GetSaveIdentifier();
};

#include "BriefingLocator.inl"
struct FFlowHistory
{
    TUniquePtr<Briefing::Window> Samples;
    TStrongObjectPtr<UClass> Recipe;
    TMap<uint32,Briefing::DeviceHistory> Makers,Users;
    int64 Last=0;
};
struct FBriefData
{
    FString WorldToken,ShortText,LongText;
    uint32 Tracked=0;
    bool Exists=false;
    int32 Range=60,Machines=0,Stores=0,Missing=0;
    int64 Second=0;
    FBriefView View;
    TArray<FBriefingRow> Rows;
    TArray<FBriefRouteView> Made,Used;
    TArray<FBriefDeviceView> Devices;
};

struct FBriefRemote
{
    TWeakObjectPtr<UBriefingLink> Channel;
    TSharedPtr<FBriefData> Report;
    int32 Serial=0;
    double Next=0,Sent=0,Received=0,TrackReceived=0;
    FString LastKey,LastRoute,ShortText,LongText;
    int32 LastRange=0;
    uint32 LastId=0;
    bool Waiting=false,Dirty=false,LastOpen=false,Failed=false;
    void Pump(UWorld* World,struct FBriefingState& S);
};
struct FBriefingState
{
    FBriefRemote Remote;
    FString WorldToken;
    FString DescribeDevice(AActor*,uint32,UClass*,bool,int32,bool);
    TWeakObjectPtr<AActor> Registry;
    TMap<FBriefingMachineKey,FBriefingPorts> Machines;
    TSet<FBriefingMachineKey> Pending, Stores;
    TWeakObjectPtr<AActor> Depot;
    TSet<FString> Pinned;
    FString PinFile;
    // This state belongs to one UWorld. Save As and session renames must not
    // switch lists. Retry while a new game is waiting for its first identifier.
    void SyncPinSession(UWorld* World)
    {
        if (!PinFile.IsEmpty()) return;
        if(World->GetNetMode()==NM_Client) return;
        auto* Session=UFGSaveSession::Get(World);
        if (!Session) return;
        const FString Identifier=Session->GetSaveIdentifier();
        if (Identifier.TrimStartAndEnd().IsEmpty()) return;
        const FTCHARToUTF8 Utf8(*Identifier);
        const FString Token=FSHA1::HashBuffer(Utf8.Get(),Utf8.Length()).ToString();
        LoadScope(World,Token);
    }
    void LoadScope(UWorld* World,const FString& Token)
    {
        if(!PinFile.IsEmpty() || Token.Len()!=40) return;
        for(int32 I=0;I<Token.Len();++I) if(!FChar::IsHexDigit(Token[I])) return;
        WorldToken=Token;
        PinFile=FPaths::Combine(FPaths::GetPath(Preference),TEXT("FavoritesById"),Token+TEXT(".txt"));
        const bool PendingPins=!Pinned.IsEmpty();
        TArray<FString> Saved;
        if (FFileHelper::LoadFileToStringArray(Saved,*PinFile))
            for (const auto& Id:Saved) if (!Id.IsEmpty()) Pinned.Add(Id);
        if (PendingPins) SavePins();
        if (Probe.Enabled)
        {
            const FString Label=Field<FStrProperty>(World->GetGameState(),TEXT("mReplicatedSessionName"),FString());
            UE_LOG(LogFactoryBriefing,Display,TEXT("Pin scope=%s loaded=%d label=%s"),*Token,Pinned.Num(),*Label);
        }
    }
    void SavePins()
    {
        if (PinFile.IsEmpty()) return;
        auto Keys=Pinned.Array();
        Keys.Sort();
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(PinFile),true);
        const FString Temp=PinFile+TEXT(".tmp");
        if (!FFileHelper::SaveStringToFile(FString::Join(Keys,TEXT("\n"))+TEXT("\n"),*Temp,
            FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) ||
            !IFileManager::Get().Move(*PinFile,*Temp,true))
            UE_LOG(LogFactoryBriefing,Warning,TEXT("Cannot save favorite items for this world."));
    }
    bool Favorites=false;
    TQueue<FBriefingChange,EQueueMode::Mpsc> Changes;
    TMap<FBriefingItemKey,TUniquePtr<Briefing::Window>> Windows;
    TMap<FBriefingItemKey,TMap<FBriefingItemKey,FFlowHistory>> Flows;
    uint32 NextDeviceId=0;
    bool Forecast=true;
    FString ForecastFile;
    TWeakObjectPtr<UGameViewportClient> Viewport;
    TSharedPtr<SBriefingPanel> Panel;
    TWeakObjectPtr<APlayerController> Controller;
    EMouseCaptureMode Capture = EMouseCaptureMode::CapturePermanently;
    EMouseLockMode Lock = EMouseLockMode::LockOnCapture;
    bool PriorCursor = false, PriorInput = false, PriorHidden = false;
    bool Light = false;
    FString Preference;
    FBriefingProbe Probe;
    double Elapsed = 0;
    int64 LastSecond = -1;
    int32 Page = 0;
    int32 Range = 60;
    bool ShortageOnly = false;
    bool LoggedFirstReport = false;
    bool ToggleHeld = false;
    int32 PageLimit = 0;
    BriefNav::FLocator Locator;
    FBriefView SavedView;
    TArray<FBriefView> SavedTrail;
    FString SavedQuery;
    bool Resume=false;
    FString LocationDetails(bool Compact);
    FString NearPath(bool Tag) const
    {
        return FPaths::Combine(FPaths::GetPath(Preference),Tag?TEXT("NearLabel.txt"):TEXT("NearOutline.txt"));
    }

    void Queue(uint32 DeviceId,UClass* Item, UClass* Route, int32 Quantity, bool Output, bool Transfer)
    {
        const auto Delta = Briefing::event(Output, Quantity, Transfer);
        if (Item && !Delta.empty()) Changes.Enqueue(FBriefingChange{FBriefingItemKey(Item),FBriefingItemKey(Route),DeviceId,Delta});
    }
};

void UBriefingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    State = MakeShared<FBriefingState>();
    State->Probe.Begin();
    State->Preference = FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Config/FactoryBriefing/Theme.txt"));
    State->ForecastFile=FPaths::Combine(FPaths::GetPath(State->Preference),TEXT("Forecast.txt"));
    FString Option;
    if (FFileHelper::LoadFileToString(Option,*State->ForecastFile))
        State->Forecast=Option.TrimStartAndEnd()!=TEXT("off");
    for(bool Tag:{true,false})
    {
        FString Value;
        if(FFileHelper::LoadFileToString(Value,*State->NearPath(Tag)))
            (Tag?State->Locator.Near.Label:State->Locator.Near.Highlight)=Value.TrimStartAndEnd()!=TEXT("off");
    }
    FString Choice;
    if (FFileHelper::LoadFileToString(Choice,*State->Preference))
        State->Light = Choice.TrimStartAndEnd() == TEXT("Industrial");
}

TStatId UBriefingSubsystem::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UBriefingSubsystem, STATGROUP_Tickables);
}

void UBriefingSubsystem::TrackBuilding(AActor* Building)
{
    if (!IsValid(Building)) return;
    if (Kind(Building,Types().Storage) || Kind(Building,Types().Reservoir))
    {
        State->Stores.Add(FBriefingMachineKey(Building));
        return;
    }
    if (!(Kind(Building,Types().Manufacturer) ||
        Kind(Building,Types().Extractor) || Kind(Building,Types().Generator))) return;
    State->Machines.FindOrAdd(FBriefingMachineKey(Building));
    BindInventories(Building);
}

void UBriefingSubsystem::BindInventories(AActor* Building)
{
    FBriefingPorts* Ports = State->Machines.Find(FBriefingMachineKey(Building));
    if (!Ports) return;
    const bool Maker=Kind(Building,Types().Manufacturer);
    if (!Ports->Tap.IsValid())
    {
        Ports->Tap.Reset(NewObject<UBriefingTap>(this));
        Ports->Tap->DeviceId=++State->NextDeviceId;
        Ports->Tap->Owner=State;
        if (Maker) Listen(Building,TEXT("mCurrentRecipeChanged"),Ports->Tap.Get(),GET_FUNCTION_NAME_CHECKED(UBriefingTap,RecipeChanged),true);
    }
    Ports->Tap->Route.Store(Maker ? Cast<UClass>(ObjectField(Building,TEXT("mCurrentRecipe"))) : Building->GetClass());
    const bool Generator = Kind(Building,Types().Generator);
    const bool NeedInput = !Kind(Building,Types().Extractor);
    const bool NeedOutput = !Generator || Kind(Building,Types().Nuclear);
    auto* Input = NeedInput ? ObjectField(Building,Generator ? TEXT("mFuelInventory") : TEXT("mInputInventory")) : nullptr;
    auto* Output = NeedOutput ? ObjectField(Building,TEXT("mOutputInventory")) : nullptr;
    if (Ports->Input.Get() != Input)
    {
        if (auto* Old = Ports->Input.Get()) Listen(Old,TEXT("OnItemRemovedDelegate"),Ports->Tap.Get(),GET_FUNCTION_NAME_CHECKED(UBriefingTap,Input),false);
        Ports->Input = Input;
        if (IsValid(Input)) Listen(Input,TEXT("OnItemRemovedDelegate"),Ports->Tap.Get(),GET_FUNCTION_NAME_CHECKED(UBriefingTap,Input),true);
    }
    if (Ports->Output.Get() != Output)
    {
        if (auto* Old = Ports->Output.Get()) Listen(Old,TEXT("OnItemAddedDelegate"),Ports->Tap.Get(),GET_FUNCTION_NAME_CHECKED(UBriefingTap,Output),false);
        Ports->Output = Output;
        if (IsValid(Output)) Listen(Output,TEXT("OnItemAddedDelegate"),Ports->Tap.Get(),GET_FUNCTION_NAME_CHECKED(UBriefingTap,Output),true);
    }
    if ((NeedInput && !Ports->Input.IsValid()) || (NeedOutput && !Ports->Output.IsValid()))
        State->Pending.Add(FBriefingMachineKey(Building));
}

void UBriefingSubsystem::ForgetBuilding(AActor* Building)
{
    if(Building && State->Locator.Target.Get()==Building) State->Locator.Clear();
    if (Building) State->Stores.Remove(FBriefingMachineKey(Building));
    FBriefingPorts Ports;
    if (!Building || !State->Machines.RemoveAndCopyValue(FBriefingMachineKey(Building),Ports)) return;
    State->Pending.Remove(FBriefingMachineKey(Building));
    if (!Ports.Tap.IsValid()) return;
    if (Kind(Building,Types().Manufacturer))
        Listen(Building,TEXT("mCurrentRecipeChanged"),Ports.Tap.Get(),GET_FUNCTION_NAME_CHECKED(UBriefingTap,RecipeChanged),false);
    if (auto* Input = Ports.Input.Get()) Listen(Input,TEXT("OnItemRemovedDelegate"),Ports.Tap.Get(),GET_FUNCTION_NAME_CHECKED(UBriefingTap,Input),false);
    if (auto* Output = Ports.Output.Get()) Listen(Output,TEXT("OnItemAddedDelegate"),Ports.Tap.Get(),GET_FUNCTION_NAME_CHECKED(UBriefingTap,Output),false);
}

// Ignore explicit inventory-to-inventory moves. Never count belt input arrivals or output departures.
void UBriefingTap::RecipeChanged(UClass* Recipe)
{
    Route.Store(Recipe);
}
void UBriefingTap::Output(UClass* Item, int32 Amount, UObject* Source)
{
    if (auto S=Owner.Pin()) S->Queue(DeviceId,Item, Route.Load(), Amount, true, Source != nullptr);
}

void UBriefingTap::Input(UClass* Item, int32 Amount, UObject* Destination)
{
    if (auto S=Owner.Pin()) S->Queue(DeviceId,Item, Route.Load(), Amount, false, Destination != nullptr);
}

void UBriefingSubsystem::HideReport()
{
    if (!State->Panel) return;
    if(State->Locator.Id && !State->Panel->View.DeviceRoute.IsEmpty())
    {
        State->SavedView=State->Panel->View;
        State->SavedTrail=State->Panel->Trail;
        State->SavedQuery=State->Panel->Query;
        State->Resume=true;
    }
    auto* Player = State->Controller.Get();
    auto* Viewport = State->Viewport.Get();
    if (Viewport) Viewport->RemoveViewportWidgetContent(State->Panel.ToSharedRef());
    if (Player)
    {
        // Input suppression is reference-counted. Release only our own two requests.
        Player->SetIgnoreMoveInput(false);
        Player->SetIgnoreLookInput(false);
        Player->SetShowMouseCursor(State->PriorCursor);
        if (Viewport && FSlateApplication::IsInitialized() && !GetWorld()->bIsTearingDown)
        {
            Player->FlushPressedKeys();
            Player->SetInputMode(FInputModeGameOnly());
            FSlateApplication::Get().SetKeyboardFocus(Viewport->GetGameViewportWidget(),EFocusCause::SetDirectly);
        }
    }
    if (Viewport)
    {
        Viewport->SetIgnoreInput(State->PriorInput);
        Viewport->SetMouseCaptureMode(State->Capture);
        Viewport->SetMouseLockMode(State->Lock);
        Viewport->SetHideCursorDuringCapture(State->PriorHidden);
    }
    State->Controller.Reset();
    State->Panel.Reset();
    State->Viewport.Reset();
}

void UBriefingSubsystem::Deinitialize()
{
    State->Locator.Clear();
    HideReport();
    if (auto* Registry = State->Registry.Get())
    {
        Listen(Registry,TEXT("mBuildableAddedDelegate"),this,GET_FUNCTION_NAME_CHECKED(UBriefingSubsystem,TrackBuilding),false);
        Listen(Registry,TEXT("mBuildableRemovedDelegate"),this,GET_FUNCTION_NAME_CHECKED(UBriefingSubsystem,ForgetBuilding),false);
    }
    TArray<FBriefingMachineKey> Keys;
    State->Machines.GetKeys(Keys);
    for (const auto& Key : Keys) ForgetBuilding(Key.Get());
    State.Reset();
    Super::Deinitialize();
}

void UBriefingSubsystem::Tick(float DeltaTime)
{
    UWorld* World = GetWorld();
    if(!World || !World->HasBegunPlay() || World->GetNetMode()==NM_DedicatedServer ||
       World->GetMapName().Contains(TEXT("Map_Menu"))) return;
    const bool Guest=World->GetNetMode()==NM_Client;
    bool Dirty=false;
    if(!Guest)
    {
        if (!State->Registry.IsValid())
        {
            auto* Registry = RegistryFor(World);
            if (!IsValid(Registry) || !Registry->HasActorBegunPlay()) return;
            State->Registry = Registry;
            // Only the unattended fixture runs use this in-memory rename. The save
            // header label is overwritten by GameState during deserialization.
            if (State->Probe.Enabled && State->Probe.WorldTest>=2 &&
                FParse::Param(FCommandLine::Get(),TEXT("FactoryBriefingRenameFixture")) &&
                FPaths::ProjectSavedDir().Contains(TEXT("WorldIdChecks")))
            {
                if (auto* GS=World->GetGameState())
                    if (auto* Label=FindFProperty<FStrProperty>(GS->GetClass(),TEXT("mReplicatedSessionName")))
                        Label->SetPropertyValue_InContainer(GS,State->Probe.WorldTest==2 ? FString(TEXT("FB-Original")) : FString(TEXT("FB-New")));
            }
            Listen(Registry,TEXT("mBuildableAddedDelegate"),this,GET_FUNCTION_NAME_CHECKED(UBriefingSubsystem,TrackBuilding),true);
            Listen(Registry,TEXT("mBuildableRemovedDelegate"),this,GET_FUNCTION_NAME_CHECKED(UBriefingSubsystem,ForgetBuilding),true);
            EachBuilding(Registry,[this](AActor* Building){ TrackBuilding(Building); });
            UE_LOG(LogFactoryBriefing,Display,TEXT("Tracking %d machines. F7 toggles report."),State->Machines.Num());
        }

        FBriefingChange Change;
        const int64 Bucket = static_cast<int64>(State->Elapsed);
        while (State->Changes.Dequeue(Change))
            if (Change.Item.IsValid())
            {
                auto& History=State->Windows.FindOrAdd(Change.Item);
                if (!History) History=MakeUnique<Briefing::Window>();
                History->record(Bucket,Change.Amount);
                auto& Flow=State->Flows.FindOrAdd(Change.Item).FindOrAdd(Change.Route);
                if (!Flow.Samples)
                {
                    Flow.Samples=MakeUnique<Briefing::Window>();
                    Flow.Recipe.Reset(Change.Route.Get());
                }
                Flow.Last=Bucket;
                Flow.Samples->record(Bucket,Change.Amount);
                auto& Devices=Change.Amount.production>0?Flow.Makers:Flow.Users;
                Devices.FindOrAdd(Change.DeviceId).record(Bucket,uint32(Change.Amount.production+Change.Amount.consumption));
            }
        State->Elapsed += DeltaTime;
        const int64 Second = static_cast<int64>(State->Elapsed);
        Dirty = State->LastSecond != Second;
        if (Dirty)
        {
            State->LastSecond = Second;
            if (Second%60==0)
                for (auto& ByItem:State->Flows)
                    for (auto It=ByItem.Value.CreateIterator();It;++It)
                    {
                        auto& Flow=It.Value();
                        if (Second-Flow.Last>Briefing::MaxHistory) {It.RemoveCurrent(); continue;}
                        for(auto* Group:{&Flow.Makers,&Flow.Users})
                            for(auto D=Group->CreateIterator();D;++D)
                                if(D.Value().expire(Second)) D.RemoveCurrent();
                    }
            State->SyncPinSession(World);
            if (!State->Pending.IsEmpty())
            {
                const auto Retry = State->Pending.Array();
                State->Pending.Reset();
                for (const auto& Key : Retry) if (auto* Building = Key.Get()) BindInventories(Building);
            }
        }
        if(World->GetNetMode()==NM_ListenServer) ServePeers();
    }
    else
    {
        State->Elapsed+=DeltaTime;
        State->Remote.Pump(World,*State);
        Dirty=State->Remote.Dirty || int64(State->Elapsed)!=State->LastSecond;
        State->Remote.Dirty=false;
        State->LastSecond=int64(State->Elapsed);
    }
    const int64 Second=State->LastSecond;
    auto* Player = World->GetFirstPlayerController();
    auto* Viewport = World->GetGameViewport();
    if (!IsValid(Player) || !Player->IsLocalController() || !IsValid(Viewport))
    {
        State->Locator.Clear();
        HideReport();
        return;
    }
    if (State->Panel && (State->Controller.Get()!=Player || State->Viewport.Get()!=Viewport))
        HideReport();
    auto& Loc=State->Locator;
    if(Loc.Id) Loc.Update(Player,Viewport,State->Panel.IsValid(),[this](bool Compact){return State->LocationDetails(Compact);});
    if (State->Probe.Enabled)
        State->Probe.Tick(World,Viewport,Player,Second,State->Panel,State->Page,State->ShortageOnly,State->Light,State->Range,State->Favorites,State->Pinned.Num());
    const bool Down = Player->IsInputKeyDown(EKeys::F7);
    const bool Toggle = Down && !State->ToggleHeld;
    State->ToggleHeld = Down;

    if (!State->Panel)
    {
        // Never steal focus from a native menu or another cursor-owning overlay.
        if (!Toggle || Player->ShouldShowMouseCursor() || Viewport->IgnoreInput() ||
            !FSlateApplication::IsInitialized()) return;
        State->LoggedFirstReport = false;
        State->Viewport = Viewport;
        State->Controller = Player;
        State->PriorCursor = Player->bShowMouseCursor;
        State->PriorInput = Viewport->IgnoreInput();
        State->Capture = Viewport->GetMouseCaptureMode();
        State->Lock = Viewport->GetMouseLockMode();
        State->PriorHidden = Viewport->HideCursorDuringCapture();
        if(Loc.Id) Loc.Near.Hide();
        State->Panel = SNew(SBriefingPanel);
        if(State->Resume)
        {
            State->Panel->Query=MoveTemp(State->SavedQuery);
            State->Panel->View=MoveTemp(State->SavedView);
            State->Panel->Trail=MoveTemp(State->SavedTrail);
            State->Resume=false;
        }
        RefreshReport();
        Viewport->AddViewportWidgetContent(State->Panel.ToSharedRef(),200);
        Player->FlushPressedKeys();
        Player->SetIgnoreMoveInput(true);
        Player->SetIgnoreLookInput(true);
        Player->SetShowMouseCursor(true);
        FInputModeUIOnly Mode;
        Mode.SetWidgetToFocus(State->Panel).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        Player->SetInputMode(Mode);
        FSlateApplication::Get().SetKeyboardFocus(State->Panel,EFocusCause::SetDirectly);
        return;
    }

    // Defer layout changes until Slate has finished dispatching the click.
    const auto Panel = State->Panel;
    if (Panel->SearchDirty)
    {
        Panel->ResetView();
        Panel->SearchDirty=false;
        State->Page=0;
        Dirty=true;
    }
    for (const FBriefCommand& Command : Panel->Commands)
    {
        Dirty = true;
        if (Command.Action==EBriefAction::Filter || Command.Action==EBriefAction::Favorites)
            Panel->ResetView();
        if (!Panel->View.Key.IsEmpty() && (Command.Action==EBriefAction::Prev || Command.Action==EBriefAction::Next || Command.Action==EBriefAction::Page))
        {
            if(!Panel->View.DeviceRoute.IsEmpty())
            {
                int32& Index=Panel->View.DevicePage;
                Index=Command.Action==EBriefAction::Page?Command.Page:Index+(Command.Action==EBriefAction::Next?1:-1);
                Index=FMath::Clamp(Index,0,FMath::Max(0,(Panel->Devices.Num()-1)/DevicesPerPage));
            }
            continue;
        }
        switch (Command.Action)
        {
        case EBriefAction::Untrack:
            Loc.Clear();
            Panel->MapNotice.Reset();
            break;
        case EBriefAction::Locate:
        case EBriefAction::Track:
        {
            Panel->MapNotice.Reset();
            const uint32 Id=uint32(Command.Page);
            if(Command.Action==EBriefAction::Track && Id && Id==Loc.Id){Loc.Clear(); break;}
            const auto* D=Panel->Devices.FindByPredicate([Id](const FBriefDeviceView& Row){return Row.Id==Id;});
            AActor* Device=nullptr;
            if(D && D->Status!=EBriefState::Historical && Loc.Unlocked(World))
                for(const auto& M:State->Machines)
                    if(M.Value.Tap.IsValid() && M.Value.Tap->DeviceId==Id){Device=M.Key.Get(); break;}
            if(!D || D->Status==EBriefState::Historical || !Loc.Unlocked(World) ||
               (!Guest && (!Device || Device->IsActorBeingDestroyed())) || !Loc.Start(Device,*D,Player,Viewport,State->Probe.Enabled))
            {
                Panel->MapNotice=TEXT("当前无法定位该设备");
                break;
            }
            Loc.Item=FindObject<UClass>(nullptr,*Panel->View.Key);
            Loc.Output=Panel->View.DeviceRoute.StartsWith(TEXT("+"));
            if(Command.Action==EBriefAction::Locate)
            {
                HideReport();
                Loc.Open(Player);
                return;
            }
            break;
        }
        case EBriefAction::NearLabel:
        case EBriefAction::NearOutline:
        {
            const bool Tag=Command.Action==EBriefAction::NearLabel;
            bool& Value=Tag?Loc.Near.Label:Loc.Near.Highlight;
            Value=!Value;
            const FString Path=State->NearPath(Tag);
            IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path),true);
            if(!FFileHelper::SaveStringToFile(Value?TEXT("on"):TEXT("off"),*Path,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
                Panel->MapNotice=TEXT("本次设置已生效，未能保存到本机");
            else Panel->MapNotice.Reset();
            break;
        }
        case EBriefAction::Forecast:
            State->Forecast=!State->Forecast;
            IFileManager::Get().MakeDirectory(*FPaths::GetPath(State->ForecastFile),true);
            if (!FFileHelper::SaveStringToFile(State->Forecast ? TEXT("on") : TEXT("off"),*State->ForecastFile,
                    FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
                UE_LOG(LogFactoryBriefing,Warning,TEXT("Cannot save forecast setting."));
            break;
        case EBriefAction::Expand:
        case EBriefAction::Jump:
        case EBriefAction::Back:
        case EBriefAction::Devices:
        case EBriefAction::Recipe:
        case EBriefAction::PartsPage:
        case EBriefAction::FlowPage:
            Panel->Navigate(Command);
            break;
        case EBriefAction::Close: HideReport(); return;
        case EBriefAction::Prev: State->Page = FMath::Max(0,State->Page-1); break;
        case EBriefAction::Next: State->Page = FMath::Min(State->PageLimit,State->Page+1); break;
        case EBriefAction::Page: State->Page = Command.Page; break;
        case EBriefAction::Favorites:
            State->Favorites=!State->Favorites;
            State->Page=0;
            break;
        case EBriefAction::Pin:
        {
            State->SyncPinSession(World);
            if (Command.Item.IsEmpty()) break;
            if (!State->Pinned.Remove(Command.Item))
            {
                State->Pinned.Add(Command.Item);
                if (Panel->View.Key.IsEmpty()) State->Page=0;
            }
            State->SavePins();
            break;
        }
        case EBriefAction::Range:
            State->Range = Command.Page;
            break;
        case EBriefAction::Filter:
            State->ShortageOnly = !State->ShortageOnly;
            State->Page = 0;
            break;
        case EBriefAction::Factory:
        case EBriefAction::Industrial:
            State->Light = Command.Action==EBriefAction::Industrial;
            IFileManager::Get().MakeDirectory(*FPaths::GetPath(State->Preference),true);
            if (!FFileHelper::SaveStringToFile(State->Light ? TEXT("Industrial") : TEXT("Factory"),
                                              *State->Preference,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
                UE_LOG(LogFactoryBriefing,Warning,TEXT("Cannot save theme preference."));
            break;
        }
    }
    Panel->Commands.Reset();
    if (Dirty || State->Probe.Dump) RefreshReport();
}

#include "GameFramework/Pawn.h"
#include "BriefingDevices.inl"
#include "BriefingBreakdown.inl"

FString FBriefingState::LocationDetails(bool Compact)
{
    if(Remote.Channel.IsValid()) return Compact?Remote.ShortText:Remote.LongText;
    return DescribeDevice(Locator.Target.Get(),Locator.Id,Locator.Item.Get(),Locator.Output,Range,Compact);
}
FString FBriefingState::DescribeDevice(AActor* B,uint32 Id,UClass* Selected,bool Made,int32 Span,bool Compact)
{
    if(!B) return {};
    const auto Status=BriefDeviceStatus(B,BriefIndicator(B));
    FString Recipe;
    if(Kind(B,Types().Manufacturer))
        if(auto* Type=Cast<UClass>(ObjectField(B,TEXT("mCurrentRecipe")))) Recipe=BriefRecipeName(Type);
    const TCHAR* Label=Status==EBriefState::Running?TEXT("运行中"):Status==EBriefState::Idle?TEXT("待机"):
        Status==EBriefState::Paused?TEXT("手动待机"):Status==EBriefState::NoPower?TEXT("未供电"):
        Status==EBriefState::Stopped?TEXT("未运行"):TEXT("未知");
    FString Result=Recipe.IsEmpty()?FString(Label):Recipe+TEXT("    ·    ")+Label;

    if(Compact)
    {
        if(Recipe.IsEmpty() && Selected && !Kind(B,Types().Manufacturer))
            return DisplayName(Selected)+TEXT("    ·    ")+Label;
        return Result;
    }
    if(!Selected) return Result;
    FBriefingCapacity C;
    C.DetailItem=Selected;
    C.Include(B,Id);
    const auto* Runs=C.Runs.Find(FBriefingItemKey(Selected));
    const auto Key=FBriefingItemKey(C.Route);
    const auto* Run=Runs?Runs->Find(Key):nullptr;

    if(!Run || (Made?Run->Makers:Run->Users)==0) return Result;
    const bool Fluid=IsBriefingFluid(Selected);
    const double Scale=Briefing::unit(Fluid);
    double Actual=0;
    if(auto* Routes=Flows.Find(FBriefingItemKey(Selected)))
        if(auto* Flow=Routes->Find(Key))
            if(auto* Series=(Made?Flow->Makers:Flow->Users).Find(Id))
                Actual=Series->rate(LastSecond,Span)*Scale;
    const double Rated=(Made?Run->Rated.production:Run->Rated.consumption)*Scale;
    Result+=FString::Printf(TEXT("\n%s   ·   %s   %d 分钟均值 / 理论\n%.2f  /  %.2f %s/分"),
        *DisplayName(Selected),Made?TEXT("生产"):TEXT("消耗"),Span/60,Actual,Rated,Fluid?TEXT("m³"):TEXT("件"));
    return Result;
}

void UBriefingSubsystem::CollectReport(FBriefData& Data,bool ForGuest)
{
    Data.Second=State->LastSecond;
    FBriefingCapacity Capacity;
    if (!Data.View.Key.IsEmpty())
        Capacity.DetailItem=FindObject<UClass>(nullptr,*Data.View.Key);
    for (auto It = State->Machines.CreateIterator(); It; ++It)
    {
        if (auto* Building = It.Key().Get())
        {
            BindInventories(Building);
            Capacity.Include(Building,It.Value().Tap->DeviceId);
        }
        else It.RemoveCurrent();
    }

    // Retain activity from recently removed buildings for the rest of the moving window.
    for (auto It = State->Windows.CreateIterator(); It; ++It)
    {
        if (!It.Key().IsValid()) { It.RemoveCurrent(); continue; }
        if (!Capacity.Totals.Contains(It.Key()) && !It.Value()->rate(State->LastSecond,Data.Range).empty())
            Capacity.Totals.FindOrAdd(It.Key());
    }
    FBriefStores Stock;
    for (auto It=State->Stores.CreateIterator();It;++It)
    {
        if (auto* Building=It->Get()) Stock.ReadBuilding(Building);
        else It.RemoveCurrent();
    }
    if (!State->Depot.IsValid() && Types().Depot)
        for (TActorIterator<AActor> It(GetWorld(),Types().Depot);It;++It) { State->Depot=*It; break; }
    if (auto* Depot=State->Depot.Get()) Stock.ReadStacks(Depot,true);
    for (const auto& Entry:Stock.Items) Capacity.Totals.FindOrAdd(Entry.Key);
    // Keep a loaded favorite discoverable even after the last stack was withdrawn.
    if(!ForGuest) for (const FString& Id:State->Pinned)
        if (Id.StartsWith(TEXT("/")) && Id.Contains(TEXT(".")) && Types().Descriptor)
            if (auto* Item=FindObject<UClass>(nullptr,*Id); Item && Item->IsChildOf(Types().Descriptor))
                Capacity.Totals.FindOrAdd(FBriefingItemKey(Item));
    auto& Panel=Data;
    if (!Panel.View.Key.IsEmpty())
    {
        UClass* Selected=FindObject<UClass>(nullptr,*Panel.View.Key);
        if (Selected && Types().Descriptor && Selected->IsChildOf(Types().Descriptor))
            Capacity.Totals.FindOrAdd(FBriefingItemKey(Selected));
        else Panel.View={};
    }
    const bool Expanded=!Panel.View.Key.IsEmpty();
    const FString Query=ForGuest?FString():State->Panel->Query.TrimStartAndEnd();
    auto& Rows=Data.Rows;
    for (const auto& Entry : Capacity.Totals)
    {
        UClass* Item(Entry.Key.Get());
        if (!Item) continue;
        const bool Fluid = IsBriefingFluid(Item);
        const double Scale = Briefing::unit(Fluid);
        const auto* Source = State->Windows.Find(Entry.Key);
        const auto* Window = Source ? Source->Get() : nullptr;
        auto Actual = Window ? Window->rate(State->LastSecond,Data.Range).scaled(Scale) : Briefing::Pair{};
        if (!ForGuest && !Expanded && State->ShortageOnly && Actual.production >= Actual.consumption - 0.000001) continue;
        const FString Key = Item->GetPathName();
        if (Expanded && Key!=Panel.View.Key) continue;
        FString Label = DisplayName(Item);
        if (Label.IsEmpty()) Label = Item->GetName();
        const bool Pinned=!ForGuest && State->Pinned.Contains(Key);
        if (!ForGuest && !Expanded && State->Favorites && !Pinned) continue;
        if (!Expanded && !Query.IsEmpty() && !Label.Contains(Query,ESearchCase::IgnoreCase)) continue;
        const FBriefStock Stored=Stock.Items.FindRef(Entry.Key);
        Rows.Add(FBriefingRow{Label,Key,Fluid,Actual,Entry.Value.scaled(Scale),
            DescriptorIcon(Item),Stored.Local,Stored.Cloud,Pinned,Window});
    }
    Data.Machines=State->Machines.Num();
    Data.Stores=Stock.Boxes+Stock.Tanks;
    Data.Missing=Stock.Missing;
    if(Expanded && !Rows.IsEmpty())
        BuildFlowDetails(*State,Data,Data.Range,Capacity,Rows[0],GetWorld());
    if(ForGuest) return;
    if (State->Probe.Dump)
    {
        // In the isolated QA world compare reflected stack sums with the game's own queries.
        int32 Checked=0, Errors=0;
        for (const auto& Entry:Capacity.Totals)
        {
            auto* Type=Entry.Key.Get();
            if (!Type || IsBriefingFluid(Type)) continue;
            int64 Local=0,Cloud=0;
            for (auto* Owner:Stock.Seen)
            {
                const bool Central=Owner==State->Depot.Get();
                auto* Func=Owner->FindFunction(Central ? TEXT("GetNumItemsFromCentralStorage") : TEXT("GetNumItems"));
                auto* Arg=Func ? FindFProperty<FClassProperty>(Func,TEXT("itemClass")) : nullptr;
                auto* Out=Func ? CastField<FIntProperty>(Func->GetReturnProperty()) : nullptr;
                if (!Arg || !Out || Func->NumParms!=2) { ++Errors; continue; }
                FStructOnScope QueryData(Func);
                Arg->SetObjectPropertyValue_InContainer(QueryData.GetStructMemory(),Type);
                Owner->ProcessEvent(Func,QueryData.GetStructMemory());
                const int32 Amount=Out->GetPropertyValue_InContainer(QueryData.GetStructMemory());
                if (Central) Cloud+=Amount; else Local+=Amount;
                ++Checked;
            }
            const auto Value=Stock.Items.FindRef(Entry.Key);
            if (Local!=Value.Local || Cloud!=Value.Cloud) ++Errors;
        }
        UE_LOG(LogFactoryBriefing,Display,TEXT("Stock cross-check: queries=%d mismatches=%d"),Checked,Errors);
        for (const auto& Row : Rows)
            UE_LOG(LogFactoryBriefing,Display,TEXT("Stock|%s|%.4f|%lld"),*Row.Name,Row.Local,Row.Cloud);
        for (const auto& Row : Rows)
            UE_LOG(LogFactoryBriefing,Display,TEXT("QA|%s|%s|%.4f|%.4f|%.4f|%.4f"),*Row.Name,*Row.Key,
                Row.Actual.production,Row.Actual.consumption,Row.Rated.production,Row.Rated.consumption);
    }
    if (!State->LoggedFirstReport)
    {
        UE_LOG(LogFactoryBriefing, Display, TEXT("Report ready: %d items, %d machines, %d pending inventory bindings, %d descriptors with recorded activity."),
            Rows.Num(),State->Machines.Num(),State->Pending.Num(),State->Windows.Num());
        UE_LOG(LogFactoryBriefing,Display,TEXT("Stock ready: boxes=%d tanks=%d depots=%d distinct=%d missing=%d"),
            Stock.Boxes,Stock.Tanks,Stock.Depots,Stock.Items.Num(),Stock.Missing);
        State->LoggedFirstReport = true;
    }
}

void UBriefingSubsystem::RefreshReport()
{
    auto& Panel=*State->Panel;
    Panel.NearLabel=State->Locator.Near.Label;
    Panel.NearOutline=State->Locator.Near.Highlight;
    Panel.Forecast=State->Forecast;
    Panel.Tracked=State->Locator.Id;
    Panel.TargetLabel=TEXT("追踪中   ")+(State->Locator.Info.IsEmpty()?State->Locator.Name:State->Locator.Info);
    Panel.MapUnlocked=State->Locator.Unlocked(GetWorld());
    Panel.Devices.Reset();
    Panel.Made.Reset();
    Panel.Used.Reset();
    if(GetWorld()->GetNetMode()==NM_Client){ RefreshRemote(); return; }
    FBriefData Data;
    Data.Range=State->Range;
    Data.View=Panel.View;
    CollectReport(Data,false);
    Panel.View=MoveTemp(Data.View);
    Panel.Made=MoveTemp(Data.Made); Panel.Used=MoveTemp(Data.Used);
    Panel.Devices=MoveTemp(Data.Devices);
    auto& Rows=Data.Rows;
    const bool Expanded=!Panel.View.Key.IsEmpty();
    Rows.Sort([](const FBriefingRow& A,const FBriefingRow& B)
    {
        if (A.Pinned!=B.Pinned) return A.Pinned;
        return A.Name == B.Name ? A.Key < B.Key : A.Name < B.Name;
    });
    const int32 LastPage = FMath::Max(0,(Rows.Num()-1)/BriefingPageSize);
    if (!Expanded)
    {
        State->PageLimit = LastPage;
        State->Page = FMath::Clamp(State->Page,0,LastPage);
    }
    Panel.Present(Rows,Expanded?0:State->Page,Data.Second,Data.Range,Data.Machines,
        State->ShortageOnly,State->Light,State->Favorites,Data.Stores,Data.Missing);
}
#include "BriefingNetwork.inl"
