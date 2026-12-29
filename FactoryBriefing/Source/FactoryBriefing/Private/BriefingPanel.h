// SPDX-License-Identifier: MPL-2.0
#pragma once
#include "CoreMinimal.h"
#include "BriefingRates.h"

#include "Widgets/SCompoundWidget.h"
#include "Styling/SlateTypes.h"
class SBox;
class SEditableText;
struct FBriefPartView
{
    FString Key,Name;
    double Amount=0;
    bool Fluid=false;
    UObject* Icon=nullptr;
};
struct FBriefRouteView
{
    FString Id,Name,Hint;
    double Actual=0, Rated=0, Share=-1, Efficiency=-1, Seconds=0;
    int32 Count=0;
    TArray<FBriefPartView> Inputs, Outputs;
};
enum class EBriefState : uint8 { Running, Idle, Paused, NoPower, Stopped, Unknown, Historical };
struct FBriefDeviceView
{
    uint32 Id=0;
    FString Name,Indicator,BuildingClass,BuildRecipe;
    UObject* Icon=nullptr;
    EBriefState Status=EBriefState::Historical;
    double Actual=0,Rated=-1,Clock=-1,Buffer=-1,Distance=-1;
    FVector Position=FVector::ZeroVector;
};
constexpr int32 DevicesPerPage=8;
struct FBriefView
{
    FString Key,MadeRecipe,UsedRecipe,DeviceRoute;
    int32 DevicePage=0;
    int32 MadeParts=0,UsedParts=0;
    int32 MadePage=0,UsedPage=0;
};
struct FBriefingRow
{
    FString Name;
    FString Key;
    bool Fluid = false;
    Briefing::Pair Actual;
    Briefing::Pair Rated;
    UObject* Icon = nullptr;
    double Local = 0;
    int64 Cloud = 0;
    bool Pinned = false;
    const Briefing::Window* Source = nullptr; // Borrowed only during Present.
    TSharedPtr<Briefing::Trend> NetworkTrend{};
};

constexpr int32 BriefingPageSize = 9;
enum class EBriefAction : uint8 { Close, Filter, Prev, Next, Factory, Industrial, Page, Range, Pin, Favorites, Expand, Jump, Back, Recipe, PartsPage, FlowPage, Devices, Forecast, Locate, Track, Untrack, NearLabel, NearOutline };
struct FBriefCommand { EBriefAction Action; int32 Page = 0; FString Item{}; };

class SBriefingPanel final : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SBriefingPanel) {}
    SLATE_END_ARGS()
    void Construct(const FArguments& Args);
    void Present(const TArray<FBriefingRow>& Rows, int32 Page, int64 Completed, int32 Range, int32 Machines,
                 bool Filtered, bool Light, bool Favorites, int32 Stores, int32 Missing);
    virtual bool SupportsKeyboardFocus() const override { return true; }
    FString Query;
    FBriefView View;
    TArray<FBriefView> Trail;
    TArray<FBriefRouteView> Made,Used;
    TArray<FBriefDeviceView> Devices;
    uint32 Tracked=0;
    FString TargetLabel,MapNotice,NetworkNotice;
    bool MapUnlocked=false;
    bool NearLabel=true,NearOutline=true;
    bool Forecast=true;
    void ResetView(){ View={}; Trail.Reset(); }
    void Navigate(const FBriefCommand& Command);
    FString ShownName, ForecastText;
    bool LastForecast=true;
    bool SearchDirty=false;
    int32 VisibleCount=0;
    FString FirstName;
    bool FirstPinned=false;
    virtual FReply OnPreviewKeyDown(const FGeometry&,const FKeyEvent&) override;
    virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent&) override;
    virtual FReply OnKeyUp(const FGeometry&, const FKeyEvent&) override { return FReply::Handled(); }
    virtual FReply OnMouseWheel(const FGeometry&, const FPointerEvent&) override;
    virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override;
    virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
    TArray<FBriefCommand> Commands;
    TSharedPtr<SWidget> Control(FName Name) const { return Targets.FindRef(Name).Pin(); }

private:
    TSharedPtr<SEditableText> Search;
    bool LastFavorites=false;
    TSharedPtr<SBox> Body,FrameHost,FooterRight;
    int32 LastMachines=-1,LastStores=-1,LastMissing=-1;
    int32 LastMode=-1;
    bool LastReturn=false;
    TSharedPtr<SBox> Summary;
    TSharedPtr<SBox> Status, Coverage, NavHost;
    TSharedRef<SWidget> DetailView(const FBriefingRow& Row,int32 Seconds,int32 Missing);
    TSharedRef<SWidget> DeviceTable(const FBriefingRow& Row,const FBriefRouteView& Route);
    void UpdateNav(int32 Page,int32 Pages);
    int32 LastRange = 0;
    TMap<FName,TWeakPtr<SWidget>> Targets;
    FButtonStyle Normal, Selected, RecipeLink;
    int32 LastPage = -1, LastCount = -1;
    bool LastLight = false, LastFilter = false;
    void BuildFrame(int32 Page, int32 Pages, bool Filtered, bool Light);
    TSharedRef<SWidget> Button(FName Id, FString Label, float Width, EBriefAction Action,
                               bool Active = false, bool Enabled = true, int32 Destination = 0);
};
