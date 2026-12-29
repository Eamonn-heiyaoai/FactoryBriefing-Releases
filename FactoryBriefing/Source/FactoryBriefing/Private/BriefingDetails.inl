// SPDX-License-Identifier: MPL-2.0
// The list's query, filters and page remain intact while following item links.
void SBriefingPanel::Navigate(const FBriefCommand& Command)
{
    switch (Command.Action)
    {
    case EBriefAction::Expand:
        if (!View.Key.IsEmpty()) ResetView();
        else View.Key=Command.Item;
        break;
    case EBriefAction::Jump:
        if (!Command.Item.IsEmpty() && View.Key!=Command.Item)
        {
            if (Trail.Num()>=64) Trail.RemoveAt(0);
            Trail.Add(View);
            View={}; View.Key=Command.Item;
        }
        break;
    case EBriefAction::Devices:
        View.DeviceRoute=Command.Item;
        View.DevicePage=0;
        break;
    case EBriefAction::Back:
        if(!View.DeviceRoute.IsEmpty()) {View.DeviceRoute.Reset(); View.DevicePage=0;}
        else if (!Trail.IsEmpty()) View=Trail.Pop();
        break;
    case EBriefAction::Recipe:
    case EBriefAction::PartsPage:
    {
        const bool MadeSide=Command.Item.StartsWith(TEXT("+"));
        auto& Id=MadeSide?View.MadeRecipe:View.UsedRecipe;
        auto& Parts=MadeSide?View.MadeParts:View.UsedParts;
        if (Command.Action==EBriefAction::Recipe)
        {
            if(Id==Command.Item) Id.Reset(); else Id=Command.Item;
            Parts=0;
        }
        else if(Id==Command.Item) Parts=Command.Page;
        break;
    }
    case EBriefAction::FlowPage:
    {
        const bool MadeSide=Command.Item==TEXT("+");
        (MadeSide?View.MadePage:View.UsedPage)=Command.Page;
        (MadeSide?View.MadeRecipe:View.UsedRecipe).Reset();
        (MadeSide?View.MadeParts:View.UsedParts)=0;
        break;
    }
    default: break;
    }
}

namespace
{
// Draw the disclosure mark independently of the locale's font coverage.
class SBriefChevron final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SBriefChevron) {} SLATE_END_ARGS()
    void Construct(const FArguments&,bool Open,FLinearColor Ink)
    {
        Down=Open; Color=Ink;
        SetVisibility(EVisibility::HitTestInvisible);
    }
    virtual FVector2D ComputeDesiredSize(float) const override {return FVector2D(19,20);}
    virtual int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& Out,
        int32 Layer,const FWidgetStyle&,bool) const override
    {
        TArray<FVector2f> Points=Down ? TArray<FVector2f>{{5,8},{10,13},{15,8}} : TArray<FVector2f>{{8,5},{13,10},{8,15}};
        FSlateDrawElement::MakeLines(Out,Layer,G.ToPaintGeometry(),MoveTemp(Points),ESlateDrawEffect::None,Color,true,1.9f);
        return Layer;
    }
private:
    bool Down=false;
    FLinearColor Color;
};

FString RecipeValue(double V)
{
    FString S=FString::Printf(TEXT("%.4f"),V);
    while (S.EndsWith(TEXT("0"))) S.LeftChopInline(1);
    if (S.EndsWith(TEXT("."))) S.LeftChopInline(1);
    if (S==TEXT("0") && V>0) return TEXT("<0.0001");
    return S;
}
FString BriefPercent(double P)
{
    return P<0?FString(TEXT("—")):FString::Printf(TEXT("%.1f%%"),P);
}
FString BriefForecast(const FBriefingRow& Row,int32 Seconds,int32 Missing,FLinearColor& Color,const FColors& C)
{
    if (Missing) return TEXT("库存数据不完整");
    if (Seconds<10) return TEXT("采样中");
    const double M=Briefing::depletion(Row.Local,Row.Actual);
    if (M<0)
    {
        if (Row.Actual.production>Row.Actual.consumption+1.e-6)
        { Color=C.Plus; return TEXT("产量有余"); }
        return Row.Actual.empty()?TEXT("暂无活动"):TEXT("产消平衡");
    }
    Color=M<10?C.Minus:(M<30?RGB(0xffb75c):C.Ink);
    if (M==0) return TEXT("本地库存为零");
    if (M<1) return TEXT("不足 1 分钟");
    if (M>1440000) return TEXT("超过 1000 天");
    const int32 Min=FMath::FloorToInt(M);
    if (Min>=1440) return FString::Printf(TEXT("约 %d 天 %d 小时"),Min/1440,(Min/60)%24);
    if (Min>=60) return FString::Printf(TEXT("约 %d 小时 %02d 分"),Min/60,Min%60);
    return FString::Printf(TEXT("约 %d 分钟"),Min);
}
}

#include "BriefingDeviceTable.inl"

TSharedRef<SWidget> SBriefingPanel::DetailView(const FBriefingRow& Row,int32 Seconds,int32 Missing)
{
    const auto& C=Palette(LastLight);
    const auto Blue=LastLight?RGB(0x006e9b):C.Blue;
    const auto Warm=LastLight?RGB(0x805e00):C.Used;
    const auto Weak=SharedThis(this).ToWeakPtr();
    auto Click=[&](FName Id,EBriefAction Action,FString Key,int32 Page,const TSharedRef<SWidget>& Child,bool Enabled=true)
    {
        auto Btn=SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
            .ContentPadding(0).IsFocusable(false).Cursor(Enabled?EMouseCursor::Hand:EMouseCursor::Default)
            .ClickMethod(EButtonClickMethod::MouseDown)
            .OnClicked_Lambda([Weak,Action,Key,Page,Enabled]()
            {
                if (auto Self=Weak.Pin(); Self && Enabled) Self->Commands.Add({Action,Page,Key});
                return FReply::Handled();
            })[Child];
        Targets.Add(Id,Btn);
        return Btn;
    };
    auto Small=[](const FString& S,float Width,int Size,FLinearColor Color,EHorizontalAlignment Align=HAlign_Right)
    {
        return SNew(SBox).WidthOverride(Width).HeightOverride(28).Padding(5,0)
            .VAlign(VAlign_Center).HAlign(Align)
            [SNew(SBriefFitText)
              [SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",Size)).ColorAndOpacity(Color)
               .Text(FText::FromString(S))]];
    };
    auto Info=SNew(SHorizontalBox);
    Info->AddSlot().AutoWidth()[TextCell(View.DeviceRoute.IsEmpty()?TEXT("按配方分组    ·    效率 = 时段均速 / 当前理论速率"):TEXT("实时状态    ·    效率 = 时段均速 / 当前理论速率"),475,13,C.Muted,HAlign_Left)];
    Info->AddSlot().FillWidth(1)[TextCell(View.DeviceRoute.IsEmpty()?TEXT("点配方看用料   ·   点台数看设备"):TEXT("速率按所选时段平均，单位为每分钟"),327,13,C.Muted,HAlign_Center)];
    if (Forecast)
    {
        FLinearColor Color=C.Muted;
        ForecastText=BriefForecast(Row,Seconds,Missing,Color,C);
        if (LastLight && Color==RGB(0xffb75c)) Color=Warm;
        auto ForecastCell=TextCell(TEXT("本地库存耗尽    ")+ForecastText,396,14,Color);
        ForecastCell->SetToolTipText(FText::FromString(TEXT("按本地库存除以时段净消耗估算，不含云端。不同仓库可能互不连通，手动取放与物流中断会影响结果。")));
        Info->AddSlot().AutoWidth()[ForecastCell];
    }
    if(!View.DeviceRoute.IsEmpty())
    {
        const auto& Routes=View.DeviceRoute.StartsWith(TEXT("+"))?Made:Used;
        if(const auto* Target=Routes.FindByPredicate([&](const FBriefRouteView& V){return V.Id==View.DeviceRoute;}))
            return SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight()[Info]
                + SVerticalBox::Slot().FillHeight(1)[DeviceTable(Row,*Target)];
    }
    auto Label=[](FString S,float W,float H,int32 Size,FLinearColor Color,EHorizontalAlignment Align=HAlign_Left)
    {
        return SNew(SBox).WidthOverride(W).HeightOverride(H).VAlign(VAlign_Center).HAlign(Align)
            [SNew(SBriefFitText)
                [SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",Size))
                .ColorAndOpacity(Color).Text(FText::FromString(S))]];
    };
    auto InlineRecipe=[&](const FBriefRouteView& V,const FString& Prefix,int32& PartPage)->TSharedRef<SWidget>
    {
        const auto Paper=LastLight?RGB(0xfafbfc):RGB(0x313a42);
        const auto Rule=LastLight?RGB(0xd8dde0):RGB(0x49545d);
        if (V.Inputs.IsEmpty() && V.Outputs.IsEmpty())
            return Background(Paper,TextCell(V.Hint,584,13,C.Ink,HAlign_Left));
        // Each side paginates independently. Keep short lists in view even
        // when the other half of a modded recipe spans multiple pages.
        const int32 Pages=FMath::Max(1,(FMath::Max(V.Inputs.Num(),V.Outputs.Num())+3)/4);
        PartPage=FMath::Clamp(PartPage,0,Pages-1);
        auto Header=SNew(SHorizontalBox);
        Header->AddSlot().AutoWidth()[Label(TEXT("原料"),62,26,12,Warm)];
        FString Cycle=V.Seconds>0?TEXT("标准周期  ")+RecipeValue(V.Seconds)+TEXT(" 秒     ·     单机 100%"):FString(TEXT("单次用量"));
        Header->AddSlot().FillWidth(1)[Label(Cycle,300,26,12,C.Muted,HAlign_Center)];
        if (Pages>1)
        {
            for(int32 D:{-1,1})
            {
                if(D>0) Header->AddSlot().AutoWidth()[Label(FString::Printf(TEXT("%d / %d"),PartPage+1,Pages),54,26,11,C.Ink,HAlign_Center)];
                const bool Enabled=PartPage+D>=0 && PartPage+D<Pages;
                Header->AddSlot().AutoWidth()[Click(FName(*(Prefix+(D<0?TEXT("PartPrev"):TEXT("PartNext")))),
                    EBriefAction::PartsPage,V.Id,PartPage+D,Background(C.Button,Label(D<0?TEXT("<"):TEXT(">"),30,26,13,Enabled?C.Ink:C.Muted,HAlign_Center)),Enabled)];
            }
        }
        Header->AddSlot().AutoWidth()[Label(TEXT("产物"),62,26,12,Blue,HAlign_Right)];
        auto Parts=[&](bool Input,const TArray<FBriefPartView>& Items)
        {
            auto Stack=SNew(SVerticalBox);
            const int32 First=4*FMath::Min(PartPage,FMath::Max(0,(Items.Num()-1)/4));
            for(int32 I=First;I<FMath::Min(First+4,Items.Num());++I)
            {
                const auto& P=Items[I];
                const bool Jump=P.Key!=Row.Key;
                const FString Qty=RecipeValue(P.Amount);
                const FString Unit=P.Fluid?TEXT(" m³"):TEXT(" 件");
                const FString Rate=V.Seconds>0?RecipeValue(P.Amount*Briefing::cycles(V.Seconds,false))+Unit+TEXT("/分钟"):Qty+Unit+TEXT("/次");
                const FString Role=Input?TEXT("原料"):(I>0?TEXT("副产物"):TEXT("产物"));
                const FString Name=(!Input && I>0?FString(TEXT("副产物 · ")):FString())+P.Name;
                auto Icon=SNew(SOverlay)
                    + SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center)
                    [Background(RGB(0xd9dcde),SNew(SBox).WidthOverride(38).HeightOverride(38).Padding(1)
                        [IsValid(P.Icon)?ItemIcon(P.Icon,true):TSharedRef<SWidget>(Label(P.Name.Left(1),34,34,15,RGB(0x303840),HAlign_Center))])]
                    + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom)
                    [Background(RGB(0x20262c),Label(Qty,FMath::Clamp(8.f+8.f*Qty.Len(),18.f,45.f),17,11,FLinearColor::White,HAlign_Center))];
                auto Text=SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight()[Label(Name,180,21,13,C.Ink)]
                    + SVerticalBox::Slot().AutoHeight()[Label(Rate,180,18,11,Input?Warm:Blue)];
                auto Content=SNew(SHorizontalBox);
                Content->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(44).HeightOverride(40)[Icon]];
                Content->AddSlot().FillWidth(1).VAlign(VAlign_Center).Padding(8,0,2,0)[Text];
                if(Jump) Content->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBriefChevron,false,C.Muted)];
                auto Link=Click(FName(*(Prefix+(Input?TEXT("Input"):TEXT("Output"))+FString::FromInt(I))),
                    EBriefAction::Jump,P.Key,0,SNew(SBox).HeightOverride(45).Padding(4,1)[Content],Jump);
                if (Jump) Link->SetButtonStyle(&RecipeLink);
                Link->SetToolTipText(FText::FromString(Role+TEXT("  ·  ")+P.Name+TEXT("   ")+Qty+Unit+TEXT("/次    ")+Rate+
                    (Jump?TEXT("\n点击查看该物品的产消明细"):TEXT(""))));
                Stack->AddSlot().AutoHeight()[Background(Rule,SNew(SBox).HeightOverride(1)[SNew(SSpacer)])];
                Stack->AddSlot().AutoHeight()[Link];
            }
            return Stack;
        };
        auto Diagram=SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Parts(true,V.Inputs)]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(TEXT("→"),44,38,21,LastLight?C.Ink:C.Accent,HAlign_Center)]
            + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Parts(false,V.Outputs)];
        return Background(C.Accent,SNew(SBox).Padding(3,0,0,0)[Background(Paper,
            SNew(SBox).Padding(10,1,10,6)[SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight()[Header]
                + SVerticalBox::Slot().AutoHeight()[Diagram]])]);
    };
    auto Side=[&](bool Produce,const TArray<FBriefRouteView>& Flows,int32& Page)
    {
        const FString Prefix=Produce?TEXT("made"):TEXT("used");
        const FString Dir=Produce?TEXT("+"):TEXT("-");
        const auto Tint=Produce?Blue:Warm;
        const int32 Pages=FMath::Max(1,(Flows.Num()+3)/4);
        Page=FMath::Clamp(Page,0,Pages-1);
        auto& OpenId=Produce?View.MadeRecipe:View.UsedRecipe;
        auto& PartPage=Produce?View.MadeParts:View.UsedParts;
        const int32 OpenIndex=Flows.IndexOfByPredicate([&](const FBriefRouteView& V){return V.Id==OpenId;});
        if(OpenIndex==INDEX_NONE) {OpenId.Reset(); PartPage=0;}
        else Page=OpenIndex/4;
        auto Box=SNew(SVerticalBox);
        auto Title=SNew(SHorizontalBox);
        Title->AddSlot().AutoWidth()[TextCell(Produce?TEXT("生产来源"):TEXT("消耗去向"),116,16,Tint,HAlign_Left)];
        const auto Total=Produce?Row.Actual.production:Row.Actual.consumption;
        const auto Rated=Produce?Row.Rated.production:Row.Rated.consumption;
        Title->AddSlot().FillWidth(1)[TextCell(Number(Total)+TEXT(" / ")+Number(Rated)+(Row.Fluid?TEXT(" m³/分"):TEXT(" 件/分")),235,14,C.Ink,HAlign_Left)];
        if (Pages>1)
        {
            for(int32 D : {-1,1})
            {
                if (D>0) Title->AddSlot().AutoWidth()[TextCell(FString::Printf(TEXT("%d / %d"),Page+1,Pages),68,12,C.Muted,HAlign_Center)];
                const bool Enabled=Page+D>=0 && Page+D<Pages;
                Title->AddSlot().AutoWidth().Padding(2,0)[Click(FName(*(Prefix+(D<0?TEXT("Prev"):TEXT("Next")))),
                    EBriefAction::FlowPage,Dir,Page+D,Background(Enabled?C.Button:C.Bar,
                    TextCell(D<0?TEXT("<"):TEXT(">"),39,15,Enabled?C.Ink:C.Muted,HAlign_Center)),Enabled)];
            }
        }
        Box->AddSlot().AutoHeight()[Background(C.Bar,Title)];
        auto Cols=SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth()[Small(TEXT("  配方 / 设备"),184,12,C.Muted,HAlign_Left)]
            + SHorizontalBox::Slot().AutoWidth()[Small(TEXT("实际"),84,12,C.Muted)]
            + SHorizontalBox::Slot().AutoWidth()[Small(TEXT("理论"),84,12,C.Muted)]
            + SHorizontalBox::Slot().AutoWidth()[Small(TEXT("效率"),84,12,C.Muted)]
            + SHorizontalBox::Slot().AutoWidth()[Small(TEXT("占比"),76,12,C.Muted)]
            + SHorizontalBox::Slot().AutoWidth()[Small(TEXT("设备明细"),89,12,C.Muted,HAlign_Center)];
        Box->AddSlot().AutoHeight()[Cols];
        for(int32 I=Page*4;I<FMath::Min(Page*4+4,Flows.Num());++I)
        {
            const auto& V=Flows[I];
            const bool Active=V.Id==OpenId;
            auto Caption=SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(5)[Background(Active?C.Accent:C.Row,SNew(SSpacer))]]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBriefChevron,Active,Active?C.Accent:RGB(0xbcc6ce))]
                + SHorizontalBox::Slot().AutoWidth()[Small(V.Name,160,14,Active?C.Accent:FLinearColor::White,HAlign_Left)]
                + SHorizontalBox::Slot().AutoWidth()[Small(Number(V.Actual),84,14,Produce?C.Blue:C.Used)]
                + SHorizontalBox::Slot().AutoWidth()[Small(Number(V.Rated),84,13,FLinearColor::White)]
                + SHorizontalBox::Slot().AutoWidth()[Small(BriefPercent(V.Efficiency),84,13,FLinearColor::White)]
                + SHorizontalBox::Slot().AutoWidth()[Small(BriefPercent(V.Share),76,13,Produce?C.Blue:C.Used)];
            auto Bar=SNew(SHorizontalBox);
            Bar->AddSlot().AutoWidth()[SNew(SBox).WidthOverride(float(FMath::Clamp(V.Share,0.,100.)*5.02)).HeightOverride(3)
                [Background(Produce?C.Blue:C.Used,SNew(SSpacer))]];
            auto Display=SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight()[Caption]
                + SVerticalBox::Slot().AutoHeight().Padding(5,2,5,4)[Background(RGB(0x39434a),Bar)];
            auto Btn=Click(FName(*(Prefix+FString::FromInt(I%4))),EBriefAction::Recipe,V.Id,0,
                Background(Active?RGB(0x3c4750):(I%2?C.Alternate:C.Row),Display));
            Btn->SetToolTipText(FText::FromString(V.Hint));
            auto DeviceLink=SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Small(FString::FromInt(V.Count)+TEXT(" 台"),64,13,C.Ink,HAlign_Center)]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBriefChevron,false,C.Ink)];
            auto Open=Click(FName(*(Prefix+TEXT("Devices")+FString::FromInt(I%4))),EBriefAction::Devices,V.Id,0,
                SNew(SBox).WidthOverride(86).HeightOverride(37).Padding(2,0)[DeviceLink]);
            Open->SetButtonStyle(&Normal);
            Open->SetToolTipText(FText::FromString(TEXT("查看单台设备的运行状态与产消明细")));
            Box->AddSlot().AutoHeight().Padding(0,1)[SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1)[Btn]
                + SHorizontalBox::Slot().AutoWidth().Padding(3,0,0,0)[Open]];
            if(Active) Box->AddSlot().AutoHeight().Padding(0,0,0,3)[InlineRecipe(V,Prefix,PartPage)];
        }
        if (Flows.IsEmpty()) Box->AddSlot().FillHeight(1).VAlign(VAlign_Center)
            [TextCell(Produce?TEXT("当前时段无生产来源"):TEXT("当前时段无消耗去向"),584,14,C.Muted,HAlign_Center)];
        return Box;
    };
    auto Columns=SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1).Padding(0,0,6,0)[Side(true,Made,View.MadePage)]
        + SHorizontalBox::Slot().FillWidth(1).Padding(6,0,0,0)[Side(false,Used,View.UsedPage)];
    return SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()[Info]
        + SVerticalBox::Slot().FillHeight(1)[Columns];
}
