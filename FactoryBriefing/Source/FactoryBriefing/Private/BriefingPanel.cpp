// SPDX-License-Identifier: MPL-2.0
#include "BriefingPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Layout/ArrangedChildren.h"
#include "Rendering/DrawElements.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "InputCoreTypes.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
FLinearColor RGB(uint32 V)
{
    return FLinearColor::FromSRGBColor(FColor((V>>16)&255,(V>>8)&255,V&255));
}
struct FColors
{
    FLinearColor Base, Bar, Ink, Muted, Accent, Button, Hover, Row, Alternate, Rated, Delta, Blue, Used, Plus, Minus, Danger;
};
const FColors& Palette(bool Light)
{
    static const FColors Factory {
        RGB(0x252b31),RGB(0x333b43),RGB(0xf5f6f7),RGB(0xc1c9cf),RGB(0xf6a343),RGB(0x48525b),
        RGB(0x687683),RGB(0x181e23),RGB(0x1d242a),RGB(0x373f46),RGB(0x30383e),RGB(0x64ccff),
        RGB(0xffb75c),RGB(0x79e1b5),RGB(0xff9687),RGB(0x522f31)};
    static const FColors Industrial {
        RGB(0xedeef0),RGB(0xdcdfe1),RGB(0x232629),RGB(0x4b565d),RGB(0xffdc26),RGB(0xf7f8fa),
        RGB(0xffed94),RGB(0x24272a),RGB(0x2b2e30),RGB(0xdde0e4),RGB(0xe3e6e9),RGB(0x52c8ff),
        RGB(0xffdf37),RGB(0x00795e),RGB(0xc22919),RGB(0xffdcd2)};
    return Light ? Industrial : Factory;
}
constexpr float TableWidth = 1214;
constexpr float ReportPitch=60.f;
constexpr float ReportHeight=ReportPitch*BriefingPageSize;
// Title, range controls, headings and footer include their vertical padding.
constexpr float FrameHeight=70.f+48.f+40.f+ReportHeight+65.f;
static_assert(ReportHeight>=540.f,"Reserve space for four recipes and a four-ingredient card");

// A freshly replaced text cell must draw at its final scale on its first
// paint. Measure using Slate's current prepass, with no previous-frame fit.
class SBriefFitText final : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SBriefFitText) {}
        SLATE_DEFAULT_SLOT(FArguments, Content)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args) { ChildSlot[Args._Content.Widget]; }
    virtual void OnArrangeChildren(const FGeometry& G,FArrangedChildren& Children) const override
    {
        const auto& Widget=ChildSlot.GetWidget();
        if (!Children.Accepts(Widget->GetVisibility())) return;
        const FVector2f Size(Widget->GetDesiredSize());
        const FVector2f Space(G.GetLocalSize());
        if(Size.X<=0 || Size.Y<=0 || Space.X<=0 || Space.Y<=0) return;
        const float Fit=FMath::Min(1.f,FMath::Min(Space.X/Size.X,Space.Y/Size.Y));
        Children.AddWidget(G.MakeChild(Widget,Size,FSlateLayoutTransform(Fit,(Space-Size*Fit)*0.5f)));
    }
};

TSharedRef<SWidget> TextCell(const FString& Caption, float Width, int32 Size, FLinearColor Color,
                             EHorizontalAlignment Alignment = HAlign_Right)
{
    return SNew(SBox).WidthOverride(Width).HeightOverride(38)
        .Padding(FMargin(9,0)).VAlign(VAlign_Center).HAlign(Alignment)
        [
            SNew(SBriefFitText)
            [
                SNew(STextBlock).Text(FText::FromString(Caption))
                .Font(FCoreStyle::GetDefaultFontStyle("Bold",Size))
                .ColorAndOpacity(FSlateColor(Color))
            ]
        ];
}

TSharedRef<SWidget> Background(FLinearColor Color, const TSharedRef<SWidget>& Child)
{
    return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
        .BorderBackgroundColor(Color).Padding(0)[Child];
}

FString Number(double V)
{
    if (FMath::Abs(V) < 0.000001) return TEXT("0");
    if (FMath::Abs(V) < 0.01) return V < 0 ? TEXT(">−0.01") : TEXT("<0.01");
    FString S = FString::Printf(TEXT("%.2f"),V);
    while (S.EndsWith(TEXT("0"))) S.LeftChopInline(1);
    if (S.EndsWith(TEXT("."))) S.LeftChopInline(1);
    return S;
}

TSharedRef<SWidget> ItemIcon(UObject* Texture,bool Tile=false)
{
    // The descriptor owns this resident game texture. The widget owns only its brush.
    auto Box = SNew(SBox).WidthOverride(43).HeightOverride(38).Padding(Tile?FMargin(1):FMargin(7,2,3,2));
    if (IsValid(Texture))
    {
        auto Brush = MakeShared<FSlateBrush>();
        Brush->SetResourceObject(Texture);
        Brush->DrawAs = ESlateBrushDrawType::Image;
        Box->SetContent(SNew(SImage).Image_Lambda([Brush]() -> const FSlateBrush* { return &Brush.Get(); }));
    }
    return Box;
}

FString Duration(int Seconds)
{
    if (Seconds<60) return FString::Printf(TEXT("%d 秒"),Seconds);
    if (Seconds%60==0) return FString::Printf(TEXT("%d 分钟"),Seconds/60);
    return FString::Printf(TEXT("%d 分 %02d 秒"),Seconds/60,Seconds%60);
}

class SBriefTrend final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SBriefTrend) {}
    SLATE_END_ARGS()
    void Construct(const FArguments&,const Briefing::Trend& InGraph,const FColors* InColors)
    {
        Graph=InGraph;
        Colors=InColors;
        SetCursor(EMouseCursor::Crosshairs);
    }
    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(287,44); }
    virtual FReply OnMouseMove(const FGeometry&,const FPointerEvent&) override
    {
        Invalidate(EInvalidateWidgetReason::Paint);
        return FReply::Handled();
    }
    virtual int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,
        FSlateWindowElementList& Out,int32 Layer,const FWidgetStyle&,bool) const override
    {
        constexpr auto Fx=ESlateDrawEffect::None;
        const float Width=float(G.GetLocalSize().X);
        const float Height=float(G.GetLocalSize().Y);
        const float Left=9, W=Width-18, Bottom=Height-5, H=Height-10;
        if (W<=0 || H<=0) return Layer;
        const auto* White=FCoreStyle::Get().GetBrush("WhiteBrush");
        auto Box=[&](int Offset,float X,float Y,float DX,float DY,FLinearColor Tint)
        {
            if (DX>0 && DY>0)
                FSlateDrawElement::MakeBox(Out,Layer+Offset,
                    G.ToPaintGeometry(FVector2f(DX,DY),FSlateLayoutTransform(FVector2f(X,Y))),White,Fx,Tint);
        };
        Box(0,Left,5,W,H,FLinearColor(0,0,0,0.18f));
        for (int I=0;I<=4;I++) Box(1,Left+I*W*0.25f,5,1,H,FLinearColor(1,1,1,0.09f));
        Box(1,Left,Bottom-H*0.5f,W,1,FLinearColor(1,1,1,0.065f));
        Box(1,Left,Bottom,W,1,FLinearColor(1,1,1,0.2f));
        if (!Graph.count) return Layer+1;
        double Peak=0;
        for (int I=0;I<Graph.count;++I)
            Peak=FMath::Max(Peak,FMath::Max(Graph.values[I].production,Graph.values[I].consumption));
        const float Pitch=W/FMath::Max(1,Graph.count-1);
        auto XAt=[&](int I){ return Left+W-(Graph.count-1-I)*Pitch; };
        for(int Series=0; Series<2 && Peak>0; ++Series)
        {
            const FLinearColor Tint=Series ? Colors->Used : Colors->Blue;
            FLinearColor Fill=Tint;
            Fill.A=0.16f;
            TArray<FVector2f> Points;
            Points.Reserve(Graph.count);
            for (int I=0; I<Graph.count; ++I)
            {
                const auto& V=Graph.values[I];
                const float X=XAt(I);
                const float Y=Bottom-H*float((Series ? V.consumption : V.production)/Peak);
                if (I>0)
                {
                    const float Top=(Y+Points.Last().Y)*0.5f;
                    Box(2,X-Pitch,Top,Pitch,Bottom-Top,Fill);
                }
                Points.Emplace(X,Y);
            }
            const FVector2f Tip=Points.Last();
            if (Graph.count>1)
                FSlateDrawElement::MakeLines(Out,Layer+3+Series,G.ToPaintGeometry(),MoveTemp(Points),Fx,Tint,true,Series ? 1.6f : 2.6f);
            const float R=Series ? 1.7f : 2.4f;
            Box(5+Series,Tip.X-R,Tip.Y-R,R*2,R*2,Tint);
        }
        if (IsHovered())
        {
            const FVector2D Mouse=G.AbsoluteToLocal(FSlateApplication::Get().GetCursorPos());
            const int I=FMath::Clamp(FMath::RoundToInt(float(Mouse.X-Left)/Pitch),0,Graph.count-1);
            const float X=XAt(I);
            Box(7,X-0.75f,2,1.5f,Height-4,FLinearColor::White);
            const float LabelX=X>Width*0.5f ? 4 : Width-139;
            Box(8,LabelX,0,135,Height,FLinearColor(0.007f,0.012f,0.018f,0.96f));
            auto Label=[&](float Y,const FString& S,FLinearColor Color)
            {
                FSlateDrawElement::MakeText(Out,Layer+9,
                    G.ToPaintGeometry(FVector2f(127,14),FSlateLayoutTransform(FVector2f(LabelX+6,Y))),
                    S,FCoreStyle::GetDefaultFontStyle("Bold",9),Fx,Color);
            };
            const int Age=Graph.age(I);
            Label(0,Age ? Duration(Age)+TEXT("前") : FString(TEXT("现在")),FLinearColor::White);
            Label(14,FString(TEXT("生产   "))+Number(Graph.values[I].production),Colors->Blue);
            Label(28,FString(TEXT("消耗   "))+Number(Graph.values[I].consumption),Colors->Used);
        }
        return Layer+9;
    }
private:
    Briefing::Trend Graph;
    const FColors* Colors=nullptr;
};

class SBriefPin final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SBriefPin) {}
    SLATE_END_ARGS()
    void Construct(const FArguments&,bool Active,const FLinearColor& Accent)
    {
        Pinned=Active;
        Color=Accent;
        SetVisibility(EVisibility::HitTestInvisible);
    }
    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(38,44); }
    virtual int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,
        FSlateWindowElementList& Out,int32 Layer,const FWidgetStyle&,bool) const override
    {
        const FVector2f Center(19,22);
        if (Pinned)
        {
            static const FSlateRoundedBoxBrush Disk(FLinearColor::White);
            FSlateDrawElement::MakeBox(Out,Layer,G.ToPaintGeometry(FVector2f(30,30),FSlateLayoutTransform(FVector2f(4,7))),
                &Disk,ESlateDrawEffect::None,Color);
        }
        else
        {
            TArray<FVector2f> Circle;
            for (int I=0; I<=32; ++I)
            {
                const float A=I*UE_PI/16.f;
                Circle.Add(Center+FVector2f(FMath::Cos(A),FMath::Sin(A))*13.7f);
            }
            FSlateDrawElement::MakeLines(Out,Layer,G.ToPaintGeometry(),MoveTemp(Circle),ESlateDrawEffect::None,RGB(0x64717a),true,1.3f);
        }
        TArray<FVector2f> Star;
        for (int I=0;I<=10;++I)
        {
            const float A=I*UE_PI/5.f-UE_PI*0.5f;
            Star.Add(Center+FVector2f(FMath::Cos(A),FMath::Sin(A))*((I%2)?3.85f:8.4f));
        }
        const auto Ink=Pinned?RGB(0x171b1e):RGB(0xb0bbc3);
        FSlateDrawElement::MakeLines(Out,Layer+1,G.ToPaintGeometry(),MoveTemp(Star),ESlateDrawEffect::None,Ink,true,Pinned?2.4f:1.4f);
        if (Pinned)
        {
            for(int I=0;I<5;++I)
            {
                const float A=I*2.f*UE_PI/5.f-UE_PI*0.5f;
                TArray<FVector2f> Ray{Center,Center+FVector2f(FMath::Cos(A),FMath::Sin(A))*7.5f};
                FSlateDrawElement::MakeLines(Out,Layer+2,G.ToPaintGeometry(),MoveTemp(Ray),ESlateDrawEffect::None,Ink,true,2.7f);
            }
            FSlateDrawElement::MakeBox(Out,Layer+2,G.ToPaintGeometry(FVector2f(6,6),FSlateLayoutTransform(FVector2f(16,19))),
                FCoreStyle::Get().GetBrush("WhiteBrush"),ESlateDrawEffect::None,Ink);
        }
        return Layer+2;
    }
private:
    bool Pinned=false;
    FLinearColor Color;
};

TSharedRef<SWidget> ItemInfo(const FBriefingRow& R)
{
    FString Stock=FString(TEXT("本地库存  "))+Number(R.Local);
    if (R.Cloud>0) Stock+=FString::Printf(TEXT("   云端  %lld"),R.Cloud);
    auto Caption=[](const FString& S,float Height,int Size,FLinearColor Tint)
    {
        return SNew(SBox).WidthOverride(200).HeightOverride(Height).Padding(5,0,9,0)
            .HAlign(HAlign_Right).VAlign(VAlign_Center)
            [SNew(SBriefFitText)
            [SNew(STextBlock).Text(FText::FromString(S)).Font(FCoreStyle::GetDefaultFontStyle("Bold",Size))
             .ColorAndOpacity(Tint)]];
    };
    return SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()[Caption(R.Name,24,14,FLinearColor::White)]
        + SVerticalBox::Slot().AutoHeight()[Caption(Stock,19,11,RGB(0xbfcad0))];
}

TSharedRef<SWidget> ReportLine(const FBriefingRow& R, const FColors& C, int64 Completed,int32 Range,bool Odd,const TSharedRef<SWidget>& Pin)
{
    const auto Series=R.NetworkTrend ? *R.NetworkTrend : Briefing::Window::trend(R.Source,Completed,Range,Briefing::unit(R.Fluid));
    const bool Sampling=Completed==0;
    const double Net = R.Actual.production-R.Actual.consumption;
    const FString Wait(TEXT("…"));
    const FString Diff = Sampling ? Wait :
        (Net > 0.000001 ? FString(TEXT("+")) : FString()) + Number(Net);
    const auto DeltaColor = Net < -0.000001 ? C.Minus : (Net > 0.000001 ? C.Plus : C.Muted);
    auto Values = SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Pin]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ItemInfo(R)]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ItemIcon(R.Icon)]
        + SHorizontalBox::Slot().AutoWidth()[TextCell(R.Fluid ? TEXT("m³") : TEXT("件"),52,13,RGB(0xbec6cb),HAlign_Center)]
        + SHorizontalBox::Slot().AutoWidth()[SNew(SBriefTrend,Series,&C)]
        + SHorizontalBox::Slot().AutoWidth()[TextCell(Sampling ? Wait : Number(R.Actual.production),119,16,C.Blue)]
        + SHorizontalBox::Slot().AutoWidth()[TextCell(Sampling ? Wait : Number(R.Actual.consumption),119,16,C.Used)];
    auto Theory = SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth()[TextCell(Number(R.Rated.production),116,15,C.Ink)]
        + SHorizontalBox::Slot().AutoWidth()[TextCell(Number(R.Rated.consumption),116,15,C.Ink)];
    return SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth()[Background(Odd ? C.Alternate : C.Row,Values)]
        + SHorizontalBox::Slot().AutoWidth().Padding(4,0)[Background(C.Rated,Theory)]
        + SHorizontalBox::Slot().AutoWidth()[Background(Net < -0.000001 ? C.Danger : C.Delta,TextCell(Diff,116,16,DeltaColor))];
}

TSharedRef<SWidget> Mark(const FColors& C)
{
    auto Bars = SNew(SHorizontalBox);
    for (int32 H : {10,18,26})
        Bars->AddSlot().AutoWidth().Padding(1.5f,0).VAlign(VAlign_Bottom)
        [SNew(SBox).WidthOverride(6).HeightOverride(H)[Background(RGB(0x252a2e),SNew(SSpacer))]];
    return Background(C.Accent,SNew(SBox).WidthOverride(46).HeightOverride(46)
        .HAlign(HAlign_Center).VAlign(VAlign_Center)[Bars]);
}
}

void SBriefingPanel::Construct(const FArguments& Args)
{
    SetCursor(EMouseCursor::Default);
}

TSharedRef<SWidget> SBriefingPanel::Button(FName Id,FString Label,float Width,EBriefAction Action,
                                           bool Active,bool Enabled,int32 Destination)
{
    const auto& C = Palette(LastLight);
    const auto TextColor = Active ? RGB(0x191d21) : C.Ink;
    auto Widget = SNew(SButton).ButtonStyle(Active ? &Selected : &Normal)
        .ContentPadding(0).IsFocusable(false).IsEnabled(Enabled).Cursor(EMouseCursor::Hand)
        .HAlign(HAlign_Center).VAlign(VAlign_Center)
        .OnClicked_Lambda([Weak=SharedThis(this).ToWeakPtr(),Action,Destination]()
        {
            if (auto Self = Weak.Pin()) Self->Commands.Add({Action,Destination});
            return FReply::Handled();
        })
        [TextCell(Label,Width,Action==EBriefAction::Close ? 20 : 14,TextColor,HAlign_Center)];
    Targets.Add(Id,Widget);
    return Widget;
}

#include "BriefingDetails.inl"

void SBriefingPanel::BuildFrame(int32 Page,int32 Pages,bool Filtered,bool Light)
{
    Targets.Reset();
    const auto& C = Palette(Light);
    auto Style = [](FLinearColor Base,FLinearColor Hover,FLinearColor Down)
    {
        FButtonStyle S;
        S.SetNormal(FSlateColorBrush(Base)).SetHovered(FSlateColorBrush(Hover)).SetPressed(FSlateColorBrush(Down))
         .SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));
        return S;
    };
    RecipeLink = Style(FLinearColor::Transparent,C.Hover,C.Hover);
    Normal = Style(C.Button,C.Hover,C.Accent);
    Selected = Style(C.Accent,C.Accent * 1.15f,C.Accent * 0.86f);
    auto Weak=SharedThis(this).ToWeakPtr();
    Search=SNew(SEditableText).HintText(FText::FromString(TEXT("搜索物品  Ctrl+F")))
        .Text(FText::FromString(Query)).Font(FCoreStyle::GetDefaultFontStyle("Regular",14))
        .ColorAndOpacity(FSlateColor(FLinearColor::White)).SelectAllTextWhenFocused(true)
        .OnTextChanged_Lambda([Weak](const FText& Value)
        {
            if (auto Self=Weak.Pin())
            {
                Self->Query=Value.ToString();
                Self->SearchDirty=true;
            }
        });
    Targets.Add(TEXT("search"),Search);
    auto Clear=SNew(SButton).ButtonStyle(&Normal).ContentPadding(0).IsFocusable(false).Cursor(EMouseCursor::Hand)
        .OnClicked_Lambda([Weak]()
        {
            if (auto Self=Weak.Pin())
            {
                Self->Search->SetText(FText::GetEmpty());
                Self->Query.Reset();
                Self->SearchDirty=true;
                return FReply::Handled().SetUserFocus(Self.ToSharedRef());
            }
            return FReply::Handled();
        })[TextCell(TEXT("清空"),59,12,C.Ink,HAlign_Center)];
    Targets.Add(TEXT("clear"),Clear);
    auto Top = SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Mark(C)]
        + SHorizontalBox::Slot().AutoWidth().Padding(6,0).VAlign(VAlign_Center)
            [TextCell(TEXT("工业简报"),149,24,C.Ink,HAlign_Left)]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SAssignNew(Status,SBox)]
        + SHorizontalBox::Slot().FillWidth(1)[SNew(SSpacer)]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
            [Background(RGB(0x1c2329),SNew(SBox).WidthOverride(211).HeightOverride(38)
                .Padding(10,0).VAlign(VAlign_Center)[Search.ToSharedRef()])]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2,0,12,0)[Clear]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,3,0)
            [Button(TEXT("favorites"),TEXT("仅看收藏"),107,EBriefAction::Favorites,LastFavorites)]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,12,0)
            [Button(TEXT("filter"),TEXT("仅看赤字  F8"),132,EBriefAction::Filter,Filtered)]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
            [Button(TEXT("factory"),TEXT("工厂橙"),93,EBriefAction::Factory,!Light)]
        + SHorizontalBox::Slot().AutoWidth().Padding(2,0,15,0).VAlign(VAlign_Center)
            [Button(TEXT("industrial"),TEXT("工业黄"),93,EBriefAction::Industrial,Light)]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
            [Button(TEXT("close"),TEXT("×"),42,EBriefAction::Close)];
    auto Ranges = SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth()[TextCell(TEXT("时间范围"),106,14,C.Muted,HAlign_Left)];
    for (int32 Interval : {60,300,900,3600})
        Ranges->AddSlot().AutoWidth().Padding(0,0,3,0)
            [Button(FName(*FString::Printf(TEXT("range%d"),Interval)),Interval==3600 ? FString(TEXT("1 小时")) : Duration(Interval),
                96,EBriefAction::Range,LastRange==Interval,true,Interval)];
    Ranges->AddSlot().AutoWidth().Padding(13,0,0,0)
        [Button(TEXT("forecast"),Forecast ? TEXT("耗尽预测  开") : TEXT("耗尽预测  关"),148,EBriefAction::Forecast,Forecast)];
    Ranges->AddSlot().FillWidth(1).HAlign(HAlign_Right)[SAssignNew(Coverage,SBox)];
    auto Head = SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth()[TextCell(TEXT("收藏           物品信息  /  库存"),281,14,C.Muted,HAlign_Left)]
        + SHorizontalBox::Slot().AutoWidth()[TextCell(TEXT("单位"),52,13,C.Muted,HAlign_Center)]
        + SHorizontalBox::Slot().AutoWidth()[TextCell(TEXT("产消趋势  /  每分钟     →  现在"),287,13,C.Muted,HAlign_Center)]
        + SHorizontalBox::Slot().AutoWidth()[TextCell(TEXT("平均生产"),119,14,Light ? RGB(0x006e9b) : C.Blue)]
        + SHorizontalBox::Slot().AutoWidth()[TextCell(TEXT("平均消耗"),119,14,Light ? RGB(0x805e00) : C.Used)]
        + SHorizontalBox::Slot().AutoWidth().Padding(4,0,0,0)[TextCell(TEXT("理论生产"),116,14,C.Muted)]
        + SHorizontalBox::Slot().AutoWidth().Padding(0,0,4,0)[TextCell(TEXT("理论消耗"),116,14,C.Muted)]
        + SHorizontalBox::Slot().AutoWidth()[TextCell(TEXT("平均净值"),116,14,C.Muted)];
    auto Footer = SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1).HAlign(HAlign_Left)[SAssignNew(Summary,SBox)]
        + SHorizontalBox::Slot().AutoWidth()[SAssignNew(NavHost,SBox)]
        + SHorizontalBox::Slot().FillWidth(1).HAlign(HAlign_Right)[SAssignNew(FooterRight,SBox)];
    auto Layout = SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()[Background(C.Bar,SNew(SBox).Padding(16,12)[Top])]
        + SVerticalBox::Slot().AutoHeight().Padding(16,10,16,0)[Ranges]
        + SVerticalBox::Slot().AutoHeight().Padding(16,2,16,0)[Head]
        + SVerticalBox::Slot().AutoHeight().Padding(16,0)[SAssignNew(Body,SBox).WidthOverride(TableWidth)
            .HeightOverride(ReportHeight)]
        + SVerticalBox::Slot().AutoHeight().Padding(16,12,16,15)[Footer];
    // The outer viewport scaler and its fixed-size child live for the
    // lifetime of the panel. A change of tab never changes the fit scale.
    if(!FrameHost)
    {
        ChildSlot
        [
            SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .BorderBackgroundColor(FLinearColor(0.005f,0.008f,0.011f,0.44f))
            .Padding(20).HAlign(HAlign_Center).VAlign(VAlign_Center)
            [
                SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
                [
                    SNew(SDPIScaler).DPIScale(1.35f)
                    [SAssignNew(FrameHost,SBox).WidthOverride(TableWidth+32.f).HeightOverride(FrameHeight)]
                ]
            ]
        ];
    }
    FrameHost->SetContent(Background(C.Base,Layout));
}

void SBriefingPanel::UpdateNav(int32 Page,int32 Pages)
{
    auto Nav = SNew(SHorizontalBox);
    Nav->AddSlot().AutoWidth().Padding(2,0)[Button(TEXT("prev"),TEXT("<  上一页"),99,EBriefAction::Prev,false,Page>0)];
    const int32 Start = FMath::Clamp(Page-3,0,FMath::Max(0,Pages-7));
    for (int32 I=Start; I<FMath::Min(Pages,Start+7); ++I)
        Nav->AddSlot().AutoWidth().Padding(2,0)[Button(FName(*FString::Printf(TEXT("page%d"),I+1)),
            FString::FromInt(I+1),44,EBriefAction::Page,I==Page,true,I)];
    Nav->AddSlot().AutoWidth().Padding(2,0)[Button(TEXT("next"),TEXT("下一页  >"),99,EBriefAction::Next,false,Page+1<Pages)];
    NavHost->SetContent(Nav);
}

void SBriefingPanel::Present(const TArray<FBriefingRow>& Rows,int32 Page,int64 Completed,int32 Range,
                             int32 Machines,bool Filtered,bool Light,bool Favorites,int32 Stores,int32 Missing)
{
    const int32 Pages = FMath::Max(1,(Rows.Num()+BriefingPageSize-1)/BriefingPageSize);
    const int32 Seconds=Briefing::Window::coverage(Completed,Range);
    VisibleCount=Rows.Num();
    FirstName=Rows.IsEmpty() ? FString() : Rows[0].Name;
    FirstPinned=!Rows.IsEmpty() && Rows[0].Pinned;
    const bool Expanded=!View.Key.IsEmpty();
    const bool Units=Expanded && !View.DeviceRoute.IsEmpty();
    const int32 UnitPages=FMath::Max(1,(Devices.Num()+DevicesPerPage-1)/DevicesPerPage);
    View.DevicePage=FMath::Clamp(View.DevicePage,0,UnitPages-1);
    const bool Rebuild=LastForecast!=Forecast || LastRange!=Range || Filtered!=LastFilter || Light!=LastLight || Favorites!=LastFavorites;
    if (Rebuild)
    {
        if (Search && Search->HasKeyboardFocus())
            FSlateApplication::Get().SetKeyboardFocus(SharedThis(this));
        LastForecast=Forecast;
        LastRange=Range; LastFilter=Filtered; LastLight=Light; LastFavorites=Favorites;
        BuildFrame(Page,Pages,Filtered,Light);
    }
    const int32 Mode=Units?2:(Expanded?1:0);
    const int32 NavPage=Units?View.DevicePage:(Expanded?0:Page);
    const int32 NavCount=Units?UnitPages:(Expanded?0:Pages);
    const bool CanReturn=Units || !Trail.IsEmpty();
    if(Rebuild || Mode!=LastMode || LastPage!=NavPage || LastCount!=NavCount || CanReturn!=LastReturn)
    {
        LastMode=Mode; LastPage=NavPage; LastCount=NavCount; LastReturn=CanReturn;
        if(Expanded)
        {
            auto Links=SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().Padding(3,0)[Button(TEXT("back"),Units?TEXT("<  返回配方"):TEXT("<  返回上一级"),160,EBriefAction::Back,false,CanReturn)]
                + SHorizontalBox::Slot().AutoWidth().Padding(3,0)[Button(TEXT("collapse"),TEXT("收起明细"),141,EBriefAction::Expand)];
            NavHost->SetContent(Links);
        }
        else UpdateNav(Page,Pages);
        if(Units && UnitPages>1)
        {
            auto Pager=SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth()[Button(TEXT("devicePrev"),TEXT("<"),46,EBriefAction::Prev,false,View.DevicePage>0)]
                + SHorizontalBox::Slot().AutoWidth()[TextCell(FString::Printf(TEXT("%d / %d"),View.DevicePage+1,UnitPages),90,14,Palette(Light).Ink,HAlign_Center)]
                + SHorizontalBox::Slot().AutoWidth()[Button(TEXT("deviceNext"),TEXT(">"),46,EBriefAction::Next,false,View.DevicePage+1<UnitPages)];
            FooterRight->SetContent(Pager);
        }
        else FooterRight->SetContent(TextCell(Expanded?TEXT("退格键返回    Esc 关闭"):TEXT("点击物品查看明细    Esc 关闭"),286,13,Palette(Light).Muted));
    }
    const auto& C=Palette(Light);
    if(!Expanded) Summary->SetContent(TextCell(FString::Printf(TEXT("%d 种物品    %d / %d"),Rows.Num(),Page+1,Pages),212,14,C.Muted,HAlign_Left));
    if (Units) Summary->SetContent(TextCell(FString::Printf(TEXT("设备明细    ·    %d 条"),Devices.Num()),220,14,C.Ink,HAlign_Left));
    else if (Expanded) Summary->SetContent(TextCell(FString::Printf(TEXT("产消明细    ·    第 %d 层"),Trail.Num()+1),232,14,C.Muted,HAlign_Left));
    if(Rebuild || LastMachines!=Machines || LastStores!=Stores || LastMissing!=Missing)
    {
        LastMachines=Machines; LastStores=Stores; LastMissing=Missing;
        Status->SetContent(TextCell(FString::Printf(TEXT("%d 台设备 · %d 座仓储%s"),Machines,Stores,Missing ? TEXT(" (部分缺失)") : TEXT("")),202,13,Missing?C.Minus:C.Muted,HAlign_Left));
    }
    const auto Info=Briefing::Window::trend(nullptr,Completed,Range,1);
    const FString Detail=FString::Printf(TEXT("%s %s    ·    曲线按 %d 秒平滑    ·    悬停查看数值"),
        Seconds<Range ? TEXT("采样中，已记录") : TEXT("最近"), *Duration(Seconds), Info.smoothing);
    if(!NetworkNotice.IsEmpty()) Coverage->SetContent(TextCell(NetworkNotice,531,13,C.Accent));
    else if(Tracked)
    {
        Coverage->SetContent(SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth()[TextCell(MapNotice.IsEmpty()?TargetLabel:MapNotice,398,13,C.Ink)]
            + SHorizontalBox::Slot().AutoWidth()[Button(TEXT("untrack"),TEXT("取消追踪"),126,EBriefAction::Untrack,true)]);
    }
    else Coverage->SetContent(TextCell(MapNotice.IsEmpty()?Detail:MapNotice,531,13,C.Muted));
    ShownName.Reset(); ForecastText.Reset();
    auto List = SNew(SVerticalBox);
    const int32 Start = Page*BriefingPageSize;
    for (int32 I=Start; I<FMath::Min(Start+BriefingPageSize,Rows.Num()); ++I)
    {
        auto Pin=SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
            .ContentPadding(0).IsFocusable(false).Cursor(EMouseCursor::Hand).ClickMethod(EButtonClickMethod::MouseDown)
            .OnClicked_Lambda([Weak=SharedThis(this).ToWeakPtr(),Id=Rows[I].Key]()
            {
                if (auto Self=Weak.Pin()) Self->Commands.Add({EBriefAction::Pin,0,Id});
                return FReply::Handled();
            })[SNew(SBriefPin,Rows[I].Pinned,C.Accent)];
        Targets.Add(FName(*FString::Printf(TEXT("pin%d"),I-Start)),Pin);
        auto Line=SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
            .ContentPadding(0).HAlign(HAlign_Fill).VAlign(VAlign_Fill).IsFocusable(false).Cursor(EMouseCursor::Hand).ClickMethod(EButtonClickMethod::MouseDown)
            .OnClicked_Lambda([Weak=SharedThis(this).ToWeakPtr(),Id=Rows[I].Key]()
            {
                if (auto Self=Weak.Pin()) Self->Commands.Add({EBriefAction::Expand,0,Id});
                return FReply::Handled();
            })[ReportLine(Rows[I],C,Completed,Range,I%2!=0,Pin)];
        Targets.Add(FName(*FString::Printf(TEXT("row%d"),I-Start)),Line);
        List->AddSlot().AutoHeight().Padding(0,2)[SNew(SBox).HeightOverride(ReportPitch-4.f)[Line]];
        if (Expanded)
        {
            ShownName=Rows[I].Name;
            List->AddSlot().FillHeight(1)[DetailView(Rows[I],Seconds,Missing)];
        }
    }
    if (Rows.IsEmpty())
        List->AddSlot().FillHeight(1).VAlign(VAlign_Center)
            [TextCell(!NetworkNotice.IsEmpty() ? NetworkNotice : !Query.TrimStartAndEnd().IsEmpty() ? TEXT("没有匹配的物品，请检查关键词或筛选条件") : Favorites ? (Filtered ? TEXT("收藏中暂无赤字物品") : TEXT("还没有收藏，点击物品左侧的星标即可置顶")) : Filtered ? TEXT("当前没有赤字物品") : TEXT("等待生产设备或仓储物品…"),TableWidth,16,C.Muted,HAlign_Center)];
    Body->SetContent(List);
}

FReply SBriefingPanel::OnPreviewKeyDown(const FGeometry&,const FKeyEvent& Event)
{
    if (Event.IsControlDown() && Event.GetKey()==EKeys::F && Search)
        return FReply::Handled().SetUserFocus(Search.ToSharedRef(),EFocusCause::SetDirectly);
    if (Search && Search->HasKeyboardFocus())
    {
        if (Event.GetKey()==EKeys::Enter)
            return FReply::Handled().SetUserFocus(SharedThis(this));
        if (Event.GetKey()==EKeys::Escape || Event.GetKey()==EKeys::F7 || Event.GetKey()==EKeys::F8)
            return OnKeyDown(GetCachedGeometry(),Event);
    }
    return FReply::Unhandled();
}

FReply SBriefingPanel::OnKeyDown(const FGeometry&, const FKeyEvent& Event)
{
    const FKey Key = Event.GetKey();
    if (!Event.IsRepeat())
    {
        if (Key==EKeys::Escape || Key==EKeys::F7) Commands.Add({EBriefAction::Close});
        else if (Key==EKeys::BackSpace && !View.Key.IsEmpty() && !Search->HasKeyboardFocus())
            Commands.Add({(View.DeviceRoute.IsEmpty() && Trail.IsEmpty())?EBriefAction::Expand:EBriefAction::Back});
        else if (Key==EKeys::F8) Commands.Add({EBriefAction::Filter});
        else if (Key==EKeys::PageDown || Key==EKeys::Right) Commands.Add({EBriefAction::Next});
        else if (Key==EKeys::PageUp || Key==EKeys::Left) Commands.Add({EBriefAction::Prev});
        else if (Key==EKeys::Home) Commands.Add({EBriefAction::Page,0});
        else if (Key==EKeys::End) Commands.Add({EBriefAction::Page,View.DeviceRoute.IsEmpty()?LastCount-1:Devices.Num()/DevicesPerPage});
    }
    return FReply::Handled();
}

FReply SBriefingPanel::OnMouseWheel(const FGeometry&, const FPointerEvent& Event)
{
    const float Step = Event.GetWheelDelta();
    if (Step!=0) Commands.Add({Step>0 ? EBriefAction::Prev : EBriefAction::Next});
    return FReply::Handled();
}

FReply SBriefingPanel::OnMouseButtonDown(const FGeometry&,const FPointerEvent&)
{
    return FReply::Handled().SetUserFocus(SharedThis(this));
}
