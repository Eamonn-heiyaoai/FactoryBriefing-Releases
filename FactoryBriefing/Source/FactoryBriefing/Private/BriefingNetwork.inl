// SPDX-License-Identifier: MPL-2.0
// One immutable view per reply. Class names are lookup keys for already
// resident descriptors only. Neither peer loads files named by the other.
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Misc/Compression.h"

namespace BriefNet
{
constexpr int32 Packet=6144, MaxPacked=256*1024, MaxRaw=4*1024*1024;
static bool AllowedRange(int32 N){return N==60 || N==300 || N==900 || N==3600;}
static bool ClassKey(const FString& V)
{
    return V.Len()<=512 && V.StartsWith(TEXT("/")) && V.Contains(TEXT(".")) &&
           !V.Contains(TEXT("..")) && !V.Contains(TEXT(":")) && !V.Contains(TEXT(" "));
}
static UClass* Descriptor(const FString& V)
{
    if(!ClassKey(V) || !Types().Descriptor) return nullptr;
    auto* C=FindObject<UClass>(nullptr,*V);
    return C && C->IsChildOf(Types().Descriptor)?C:nullptr;
}
template<class T,class Func>
static void List(FArchive& Ar,TArray<T>& Rows,int32 Limit,Func Field)
{
    int32 N=Rows.Num();
    Ar<<N;
    if(Ar.IsError() || N<0 || N>Limit){Ar.SetError(); return;}
    if(Ar.IsLoading()) Rows.SetNum(N);
    for(auto& R:Rows)
    {
        Field(R);
        if(Ar.IsError() || Ar.Tell()>MaxRaw){Ar.SetError();return;}
    }
}
static void Transfer(FArchive& A,FBriefData& D)
{
    uint32 Version=0x46420260;
    A<<Version<<D.WorldToken<<D.Second<<D.Range<<D.Machines<<D.Stores<<D.Missing
        <<D.Tracked<<D.Exists<<D.ShortText<<D.LongText<<D.View.Key<<D.View.DeviceRoute;
    if(A.IsError() || Version!=0x46420260 || !AllowedRange(D.Range) || D.Second<0 || D.Second>MAX_int32)
    {A.SetError();return;}
    List(A,D.Rows,4096,[&](FBriefingRow& R)
    {
        A<<R.Key<<R.Name<<R.Fluid<<R.Local<<R.Cloud<<R.Actual.production<<R.Actual.consumption
            <<R.Rated.production<<R.Rated.consumption;
        if(A.IsError() || !ClassKey(R.Key)){A.SetError();return;}
        auto T=Briefing::Window::trend(R.Source,D.Second,D.Range,Briefing::unit(R.Fluid));
        bool Has=R.Source!=nullptr;
        A<<Has;
        if(Has) for(int I=0;I<T.count;++I)
        {
            float P=float(T.values[I].production),C=float(T.values[I].consumption);
            A<<P<<C;
            if(!FMath::IsFinite(P)||!FMath::IsFinite(C)){A.SetError();return;}
            T.values[I]={P,C};
        }
        if(A.IsLoading()) R.NetworkTrend=MakeShared<Briefing::Trend>(T);
    });
    auto Part=[&](FBriefPartView& V){A<<V.Key<<V.Name<<V.Amount<<V.Fluid;};
    auto Flow=[&](FBriefRouteView& V)
    {
        A<<V.Id<<V.Name<<V.Hint<<V.Actual<<V.Rated<<V.Share<<V.Efficiency<<V.Seconds<<V.Count;
        List(A,V.Inputs,128,Part); List(A,V.Outputs,128,Part);
    };
    List(A,D.Made,1024,Flow); List(A,D.Used,1024,Flow);
    List(A,D.Devices,16384,[&](FBriefDeviceView& V)
    {
        uint8 Value=uint8(V.Status);
        A<<V.Id<<V.Name<<V.Indicator<<V.BuildingClass<<V.BuildRecipe<<V.Position<<Value
         <<V.Actual<<V.Rated<<V.Clock<<V.Buffer;
        if(Value>uint8(EBriefState::Historical) || V.Position.ContainsNaN() ||
          (Value!=uint8(EBriefState::Historical) && !ClassKey(V.BuildingClass))) {A.SetError();return;}
        V.Status=EBriefState(Value);
    });
}
static bool Pack(FBriefData& D,TArray<uint8>& Packed,int32& Size)
{
    TArray<uint8> Raw;
    FMemoryWriter Writer(Raw);
    Transfer(Writer,D);
    if(Writer.IsError() || Raw.Num()>MaxRaw) return false;
    Size=Raw.Num();
    int32 Bound=FCompression::CompressMemoryBound(NAME_Zlib,Size);
    Packed.SetNumUninitialized(Bound);
    if(!FCompression::CompressMemory(NAME_Zlib,Packed.GetData(),Bound,Raw.GetData(),Size) || Bound>MaxPacked) return false;
    Packed.SetNum(Bound);
    return true;
}
static bool Unpack(const TArray<uint8>& Packed,int32 Size,FBriefData& D)
{
    if(Size<1 || Size>MaxRaw || Packed.Num()<1 || Packed.Num()>MaxPacked) return false;
    TArray<uint8> Raw;
    Raw.SetNumUninitialized(Size);
    if(!FCompression::UncompressMemory(NAME_Zlib,Raw.GetData(),Size,Packed.GetData(),Packed.Num())) return false;
    struct FBoundedReader : FMemoryReader
    {
        explicit FBoundedReader(const TArray<uint8>& Input):FMemoryReader(Input){ArMaxSerializeSize=8192;}
    } Reader(Raw);
    Transfer(Reader,D);
    return !Reader.IsError() && Reader.Tell()==Size;
}
static bool QA()
{
    static const bool Test=FParse::Param(FCommandLine::Get(),TEXT("FactoryBriefingNetQA")) &&
        FParse::Param(FCommandLine::Get(),TEXT("unattended")) && FPaths::ProjectSavedDir().Contains(TEXT("NetQA/"));
    return Test;
}
static void Audit(const TCHAR* Peer,int32 Ticket,const FBriefData& D,int32 Size)
{
    if(!QA()) return;
    double P=0,C=0,L=0;
    for(const auto& R:D.Rows){P+=R.Actual.production;C+=R.Actual.consumption;L+=R.Local;}
    UE_LOG(LogFactoryBriefing,Display,TEXT("FBNet %s ticket=%d time=%lld range=%d machines=%d stores=%d rows=%d made=%d used=%d devices=%d production=%.5f consumption=%.5f stock=%.5f id=%u valid=%d bytes=%d"),
        Peer,Ticket,D.Second,D.Range,D.Machines,D.Stores,D.Rows.Num(),D.Made.Num(),D.Used.Num(),D.Devices.Num(),P,C,L,D.Tracked,D.Exists,Size);
}
}

UBriefingLink::UBriefingLink()
{
    SetIsReplicatedByDefault(true);
    PrimaryComponentTick.bCanEverTick=false;
}

void UBriefingLink::ServerRead_Implementation(int32 Serial,int32 Range,bool Visible,
    const FString& Item,const FString& Route,uint32 Track,const FString& TrackItem,bool Output)
{
    if(!GetOwner() || !GetOwner()->HasAuthority() || GetWorld()->GetNetMode()!=NM_ListenServer ||
       !BriefNet::AllowedRange(Range) || Serial<=0 || (!Visible && !Track) ||
       (!Item.IsEmpty() && !BriefNet::ClassKey(Item)) || Route.Len()>513 ||
       (!TrackItem.IsEmpty() && !BriefNet::ClassKey(TrackItem))) return;
    // Queue only the latest read. Never collect inside network dispatch.
    Pending=Serial; Span=Range; Open=Visible; Selected=Item; SelectedRoute=Route;
    Follow=Track; FollowItem=TrackItem; Made=Output;
}
void UBriefingLink::FlushPart()
{
    if(Bytes.IsEmpty()) return;
    const int32 N=FMath::Min(BriefNet::Packet,Bytes.Num()-Cursor);
    TArray<uint8> Slice;
    Slice.Append(Bytes.GetData()+Cursor,N);
    ClientPart(Ticket,Cursor,Bytes.Num(),RawSize,Slice);
    Cursor+=N;
    if(Cursor==Bytes.Num()){Bytes.Reset();Cursor=0;}
}
void UBriefingSubsystem::ServePeers()
{
    const double Now=FPlatformTime::Seconds();
    for(auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
    {
        auto* PC=It->Get();
        if(!IsValid(PC) || PC->IsLocalController() || !PC->GetNetConnection() || !PC->GetPawn()) continue;
        auto* L=PC->FindComponentByClass<UBriefingLink>();
        if(!L)
        {
            L=NewObject<UBriefingLink>(PC,NAME_None,RF_Transient);
            L->RegisterComponent();
            PC->ForceNetUpdate();
            UE_LOG(LogFactoryBriefing,Display,TEXT("FBNet host channel registered"));
        }
        if(!L->Bytes.IsEmpty()){L->FlushPart();continue;}
        if(!L->Pending || Now<L->Earliest) continue;
        L->Ticket=L->Pending; L->Pending=0; L->Earliest=Now+.45;
        FBriefData D;
        D.WorldToken=State->WorldToken;
        D.Second=State->LastSecond;
        D.Range=L->Span;
        D.Tracked=L->Follow;
        if(D.Tracked)
        {
            for(const auto& M:State->Machines)
            {
                if(!M.Value.Tap.IsValid() || M.Value.Tap->DeviceId!=D.Tracked || !M.Key.IsValid()) continue;
                auto* Selected=BriefNet::Descriptor(L->FollowItem);
                D.Exists=true;
                D.ShortText=State->DescribeDevice(M.Key.Get(),D.Tracked,Selected,L->Made,D.Range,true);
                D.LongText=State->DescribeDevice(M.Key.Get(),D.Tracked,Selected,L->Made,D.Range,false);
                break;
            }
        }
        if(L->Open)
        {
            if(BriefNet::Descriptor(L->Selected))
            {
                D.View.Key=L->Selected;
                D.View.DeviceRoute=L->SelectedRoute;
            }
            CollectReport(D,true);
        }
        L->Cursor=0;
        if(!BriefNet::Pack(D,L->Bytes,L->RawSize))
        {
            L->Bytes.Reset();
            L->ClientPart(L->Ticket,0,0,0,TArray<uint8>());
            continue;
        }
        BriefNet::Audit(TEXT("host"),L->Ticket,D,L->Bytes.Num());
        L->FlushPart();
    }
}
void UBriefingLink::ClientPart_Implementation(int32 Serial,int32 Offset,int32 Size,int32 Raw,const TArray<uint8>& Data)
{
    if(!GetWorld() || GetWorld()->GetNetMode()!=NM_Client) return;
    auto* System=GetWorld()->GetSubsystem<UBriefingSubsystem>();
    if(!System || !System->State) return;
    auto& S=*System->State;
    auto& R=S.Remote;
    if(R.Channel.Get()!=this || !R.Waiting || R.Serial!=Serial) return;
    if(!Offset){Bytes.Reset();Ticket=Serial;RawSize=Raw;}
    if(Ticket!=Serial || Raw!=RawSize || Offset!=Bytes.Num() || Size<=0 || Size>BriefNet::MaxPacked ||
       Data.Num()<=0 || Data.Num()>BriefNet::Packet || Data.Num()+Offset>Size)
    {
        R.Waiting=false; R.Failed=R.Dirty=true;Bytes.Reset();return;
    }
    Bytes.Append(Data);
    if(Bytes.Num()<Size) return;
    auto D=MakeShared<FBriefData>();
    R.Waiting=false;
    R.Dirty=true;
    R.Failed=!BriefNet::Unpack(Bytes,Raw,*D);
    Bytes.Reset();
    if(R.Failed) return;
    BriefNet::Audit(TEXT("guest"),Serial,*D,Size);
    S.LoadScope(GetWorld(),D->WorldToken);
    const double Now=FPlatformTime::Seconds();
    if(D->Tracked && D->Tracked==S.Locator.Id)
    {
        if(!D->Exists) S.Locator.Clear();
        R.ShortText=D->ShortText;
        R.LongText=D->LongText;
        R.TrackReceived=Now;
    }
    if(R.LastOpen && S.Panel && S.Range==D->Range && S.Panel->View.Key==R.LastKey &&
        S.Panel->View.DeviceRoute==R.LastRoute)
    {
        if(D->View.Key!=R.LastKey) S.Panel->ResetView();
        else if(D->View.DeviceRoute!=R.LastRoute) S.Panel->View.DeviceRoute.Reset();
        R.Report=D;
        R.Received=Now;
    }
}

void FBriefRemote::Pump(UWorld* World,FBriefingState& S)
{
    auto* PC=World->GetFirstPlayerController();
    if(!IsValid(PC) || !PC->IsLocalController()) return;
    auto* L=PC->FindComponentByClass<UBriefingLink>();
    if(L!=Channel.Get() || (!L && (Report || Waiting)))
    {
        *this=FBriefRemote();
        Channel=L;
        Dirty=true;
        if(L) UE_LOG(LogFactoryBriefing,Display,TEXT("FBNet guest channel ready"));
    }
    const double Now=FPlatformTime::Seconds();
    const auto& Panel=S.Panel;
    const bool Visible=Panel.IsValid();
    const uint32 Id=S.Locator.Id;
    if(!Visible) Report.Reset();
    if(Id!=LastId || Now-TrackReceived>5){ShortText.Reset();LongText.Reset();}
    if(!Visible && !Id){LastOpen=false;LastId=0;return;}
    if(!L || (Waiting && Now-Sent<8)) return;
    const FString Key=Visible?Panel->View.Key:FString();
    const FString Route=Visible?Panel->View.DeviceRoute:FString();
    const bool Changed=Visible!=LastOpen || Key!=LastKey || Route!=LastRoute || Id!=LastId || S.Range!=LastRange;
    if(Now<Next && (!Changed || Now-Sent<.16)) return;
    Next=Now+1.;Sent=Now; Waiting=true;
    LastOpen=Visible;LastKey=Key;LastRoute=Route;LastId=Id;LastRange=S.Range;
    Serial=Serial==MAX_int32?1:Serial+1;
    L->ServerRead(Serial,S.Range,Visible,Key,Route,Id,S.Locator.Item.IsValid()?S.Locator.Item->GetPathName():FString(),S.Locator.Output);
}

void UBriefingSubsystem::RefreshRemote()
{
    auto& S=*State;
    auto& P=*S.Panel;
    auto& Net=S.Remote;
    auto D=Net.Report;
    P.NetworkNotice.Reset();
    const double Age=FPlatformTime::Seconds()-Net.Received;
    if(!Net.Channel.IsValid()) P.NetworkNotice=TEXT("正在连接房主，请确认双方已启用相同版本的工业简报");
    else if(Net.Failed) P.NetworkNotice=TEXT("未能读取房主数据，正在重试");
    else if(!D || D->Range!=S.Range || D->View.Key!=P.View.Key || D->View.DeviceRoute!=P.View.DeviceRoute)
        P.NetworkNotice=TEXT("正在同步房主数据…");
    else if(Age>5) P.NetworkNotice=TEXT("房主数据暂未更新，等待同步…");
    if(!P.NetworkNotice.IsEmpty())
    {
        P.Present({},0,0,S.Range,0,S.ShortageOnly,S.Light,S.Favorites,0,0);
        return;
    }
    auto Rows=D->Rows;
    const bool Expanded=!P.View.Key.IsEmpty();
    const FString Query=P.Query.TrimStartAndEnd();
    if(!Expanded)
    {
        for(const FString& Key:S.Pinned)
        {
            if(Rows.ContainsByPredicate([&](const FBriefingRow& R){return R.Key==Key;})) continue;
            if(auto* Item=BriefNet::Descriptor(Key))
            {
                auto& R=Rows.AddDefaulted_GetRef();
                R.Key=Key;R.Name=DisplayName(Item);R.Fluid=IsBriefingFluid(Item);
            }
        }
    }
    for(auto& R:Rows)
    {
        R.Pinned=S.Pinned.Contains(R.Key);
        if(auto* Item=BriefNet::Descriptor(R.Key))
        {
            R.Icon=DescriptorIcon(Item);
            const auto LocalName=DisplayName(Item);
            if(!LocalName.IsEmpty()) R.Name=LocalName;
        }
    }
    if(!Expanded) Rows.RemoveAll([&](const FBriefingRow& R)
    {
        return (S.Favorites && !R.Pinned) || (S.ShortageOnly && R.Actual.production>=R.Actual.consumption-.000001)
           || (!Query.IsEmpty() && !R.Name.Contains(Query,ESearchCase::IgnoreCase));
    });
    Rows.Sort([](const FBriefingRow& A,const FBriefingRow& B)
    {
        if(A.Pinned!=B.Pinned) return A.Pinned;
        return A.Name==B.Name?A.Key<B.Key:A.Name<B.Name;
    });
    if(!Expanded)
    {
        S.PageLimit=FMath::Max(0,(Rows.Num()-1)/BriefingPageSize);
        S.Page=FMath::Clamp(S.Page,0,S.PageLimit);
    }
    P.Made=D->Made; P.Used=D->Used; P.Devices=D->Devices;
    for(auto* Routes:{&P.Made,&P.Used})
        for(auto& Route:*Routes)
            for(auto* PartsList:{&Route.Inputs,&Route.Outputs})
                for(auto& Part:*PartsList)
                    if(auto* Item=BriefNet::Descriptor(Part.Key)) Part.Icon=DescriptorIcon(Item);
    auto* PC=S.Controller.Get();
    APawn* Pawn=PC?PC->GetPawn():nullptr;
    TMap<FString,UObject*> Icons;
    for(auto& V:P.Devices)
    {
        if(V.Status==EBriefState::Historical) continue;
        if(IsValid(Pawn)) V.Distance=FVector::Distance(V.Position,Pawn->GetActorLocation()*.01);
        if(auto* Cached=Icons.Find(V.BuildRecipe)){V.Icon=*Cached;continue;}
        if(BriefNet::ClassKey(V.BuildRecipe) && Types().Recipe)
            if(auto* Type=FindObject<UClass>(nullptr,*V.BuildRecipe);Type && Type->IsChildOf(Types().Recipe))
                for(const auto& Part:Parts(GetWorld(),Type,false))
                    if(Part.Item && ObjectField(Part.Item->GetDefaultObject(),TEXT("mBuildableClass")))
                    {V.Icon=DescriptorIcon(Part.Item);break;}
        Icons.Add(V.BuildRecipe,V.Icon);
    }
    P.Present(Rows,Expanded?0:S.Page,D->Second,S.Range,D->Machines,S.ShortageOnly,S.Light,S.Favorites,D->Stores,D->Missing);
}
