// SPDX-License-Identifier: MPL-2.0
class SBriefLocationPin final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SBriefLocationPin) {} SLATE_ARGUMENT(FLinearColor, Ink) SLATE_END_ARGS()
    FLinearColor Ink;
    void Construct(const FArguments& Args){ Ink=Args._Ink; SetVisibility(EVisibility::HitTestInvisible); }
    virtual FVector2D ComputeDesiredSize(float) const override {return FVector2D(38,32);}
    virtual int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& Out,
                          int32 Layer,const FWidgetStyle&,bool) const override
    {
        for(int32 Ring=0;Ring<2;++Ring)
        {
            TArray<FVector2f> Path;
            if(!Ring) Path.Add({19,26});
            for(int32 N=0;N<=32;++N)
            {
                const float A=Ring?N*UE_PI/16.f:(0.8f+N*1.4f/32.f)*UE_PI;
                Path.Add(FVector2f(19,13)+FVector2f(FMath::Cos(A),FMath::Sin(A))*(Ring?2.4f:7.5f));
            }
            if(!Ring) Path.Add({19,26});
            FSlateDrawElement::MakeLines(Out,Layer+Ring,G.ToPaintGeometry(),MoveTemp(Path),ESlateDrawEffect::None,Ink,true,1.85f);
        }
        return Layer+1;
    }
};

TSharedRef<SWidget> SBriefingPanel::DeviceTable(const FBriefingRow& Row,const FBriefRouteView& Route)
{
    const auto& C=Palette(LastLight);
    const bool Produce=Route.Id.StartsWith(TEXT("+"));
    const auto Tint=Produce?C.Blue:C.Used;
    const auto TitleColor=LastLight?(Produce?RGB(0x006e9b):RGB(0x805e00)):Tint;
    const FString Unit=Row.Fluid?TEXT("m³"):TEXT("件");
    const FString Dash=TEXT("—");
    int32 Running=0;
    for(const auto& D:Devices) Running+=D.Status==EBriefState::Running;
    auto Box=SNew(SVerticalBox);
    auto Title=SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth()[TextCell(Produce?TEXT("生产设备"):TEXT("消耗设备"),121,16,TitleColor,HAlign_Left)]
        + SHorizontalBox::Slot().FillWidth(1)[TextCell(Route.Name,310,15,C.Ink,HAlign_Left)]
        + SHorizontalBox::Slot().AutoWidth()[TextCell(FString::Printf(TEXT("当前运行  %d / %d 台"),Running,Route.Count),205,14,C.Ink)]
        + SHorizontalBox::Slot().AutoWidth()[TextCell(TEXT("实际 / 理论    ")+Number(Route.Actual)+TEXT(" / ")+Number(Route.Rated)+TEXT(" ")+Unit+TEXT("/分"),405,14,TitleColor)];
    Box->AddSlot().AutoHeight()[Background(C.Bar,Title)];
    auto Head=SNew(SHorizontalBox);
    auto Column=[&](FString Name,float Width,EHorizontalAlignment Align=HAlign_Right)
    {
        Head->AddSlot().AutoWidth()[TextCell(Name,Width,13,C.Muted,Align)];
    };
    Column(TEXT("编号"),76,HAlign_Left); Column(TEXT("设备"),162,HAlign_Left);
    Column(TEXT("当前状态"),127,HAlign_Center); Column(TEXT("时钟"),91);
    Column(Produce?TEXT("平均产量"):TEXT("平均消耗"),105); Column(TEXT("理论"),93);
    Column(TEXT("效率"),91); Column((Produce?TEXT("输出仓 "):TEXT("输入仓 "))+Unit,117);
    Column(TEXT("坐标   X  /  Y  /  Z  (米)"),216,HAlign_Center); Column(TEXT("距离"),86); Column(TEXT("定位"),48,HAlign_Center);
    Box->AddSlot().AutoHeight()[Head];
    const int32 First=View.DevicePage*DevicesPerPage;
    for(int32 I=First;I<FMath::Min(First+DevicesPerPage,Devices.Num());++I)
    {
        const auto& D=Devices[I];
        const bool Past=D.Status==EBriefState::Historical;
        FLinearColor Ink=RGB(0xc4cdd4);
        FString StatusName;
        switch(D.Status)
        {
        case EBriefState::Running: StatusName=TEXT("运行中"); Ink=RGB(0x80e0b7); break;
        case EBriefState::Idle: StatusName=TEXT("待机"); Ink=RGB(0xffce7d); break;
        case EBriefState::Paused: StatusName=TEXT("手动待机"); Ink=RGB(0xcdc0fa); break;
        case EBriefState::NoPower: StatusName=TEXT("未供电"); Ink=RGB(0xffa08b); break;
        case EBriefState::Stopped: StatusName=TEXT("未运行"); break;
        case EBriefState::Historical: StatusName=TEXT("历史"); break;
        default: StatusName=TEXT("未知"); break;
        }
        auto Line=SNew(SHorizontalBox);
        const auto Grey=RGB(0xc4cdd4);
        const auto White=FLinearColor::White;
        auto Cell=[&](FString S,float W,FLinearColor Color,EHorizontalAlignment Align=HAlign_Right,int Size=14){
            Line->AddSlot().AutoWidth()[TextCell(S,W,Size,Color,Align)];
        };
        Cell(FString::Printf(TEXT("#%03u"),D.Id),76,Grey,HAlign_Left,12);
        if(IsValid(D.Icon))
        {
            Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4,0,0,0)
                [Background(RGB(0xd6dbde),SNew(SBox).WidthOverride(34).HeightOverride(34)[ItemIcon(D.Icon,true)])];
            Cell(D.Name,124,White,HAlign_Left);
        }
        else Cell(D.Name,162,White,HAlign_Left);
        auto Badge=SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
              [SNew(SBox).WidthOverride(5).HeightOverride(16)[Background(Ink,SNew(SSpacer))]]
            + SHorizontalBox::Slot().AutoWidth()[TextCell(StatusName,106,13,Ink,HAlign_Center)];
        Line->AddSlot().AutoWidth()[SNew(SBox).WidthOverride(127).HAlign(HAlign_Center)
            [Background(RGB(0x313a42),Badge)]];
        Cell(D.Clock<0?Dash:Number(D.Clock*100)+TEXT("%"),91,White);
        Cell(Number(D.Actual),105,Tint);
        Cell(Past?Dash:Number(D.Rated),93,White);
        Cell(BriefPercent(Briefing::percent(D.Actual,D.Rated)),91,White);
        Cell(D.Buffer<0?Dash:Number(D.Buffer),117,White);
        Cell(Past?Dash:FString::Printf(TEXT("%.0f  /  %.0f  /  %.0f"),D.Position.X,D.Position.Y,D.Position.Z),216,Grey,HAlign_Center,13);
        Cell(D.Distance<0?Dash:FString::Printf(TEXT("%.0f m"),D.Distance),86,Grey,HAlign_Right,13);
        const bool Active=!Past && Tracked==D.Id;
        const bool Enabled=!Past && MapUnlocked;
        auto Weak=SharedThis(this).ToWeakPtr();
        auto Pin=SNew(SButton).ButtonStyle(Active?&Selected:&Normal).ContentPadding(0).IsFocusable(false)
            .IsEnabled(Enabled).Cursor(EMouseCursor::Hand)
            .OnClicked_Lambda([Weak,Id=D.Id](){
                if(auto Self=Weak.Pin()) Self->Commands.Add({EBriefAction::Locate,int32(Id)});
                return FReply::Handled();
            })[SNew(SBriefLocationPin).Ink(Active?RGB(0x1a2025):Enabled?C.Ink:RGB(0x838990))];
        auto Hit=SNew(SBorder).Padding(0).BorderImage(FCoreStyle::Get().GetBrush("NoBrush"))
            .ToolTipText(FText::FromString(Past?TEXT("历史记录不可定位"):!Enabled?TEXT("尚未解锁地图"):
                Active?TEXT("左键  查看地图    右键  取消追踪"):TEXT("左键  查看地图    右键  指南针追踪")))
            .OnMouseButtonDown_Lambda([Weak,Id=D.Id,Enabled](const FGeometry&,const FPointerEvent& E){
                if(Enabled && E.GetEffectingButton()==EKeys::RightMouseButton)
                {
                    if(auto Self=Weak.Pin()) Self->Commands.Add({EBriefAction::Track,int32(Id)});
                    return FReply::Handled();
                }
                return FReply::Unhandled();
            })[Pin];
        Targets.Add(FName(*FString::Printf(TEXT("locate%d"),I-First)),Hit);
        Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(5,0)[Hit];
        FString Tip=Past?FString(TEXT("该设备已不属于本组，仅保留所选时段内的实际产消量。")):
            FString::Printf(TEXT("%s   #%03u    ·    %s\n世界坐标（米）   X %.1f    Y %.1f    Z %.1f\n%s为该设备中%s的当前数量。"),
                *D.Name,D.Id,*StatusName,D.Position.X,D.Position.Y,D.Position.Z,
                Produce?TEXT("输出仓"):TEXT("输入仓"),*Row.Name);
        if(!D.Indicator.IsEmpty())
        {
            FString Lamp=D.Indicator;
            if(Lamp==TEXT("IS_PRODUCING")) Lamp=TEXT("生产中");
            else if(Lamp==TEXT("IS_PRODUCING_WITH_CRYSTAL")) Lamp=TEXT("生产中（装有能量碎片）");
            else if(Lamp==TEXT("IS_STANDBY")) Lamp=TEXT("待机");
            else if(Lamp==TEXT("IS_ERROR")) Lamp=TEXT("异常");
            else if(Lamp==TEXT("IS_NONE")) Lamp=TEXT("无");
            Tip+=TEXT("\n游戏指示灯    ")+Lamp;
        }
        Line->SetToolTipText(FText::FromString(Tip));
        Box->AddSlot().AutoHeight().Padding(0,1)[Background(I%2?C.Alternate:C.Row,Line)];
    }
    auto TagButton=Button(TEXT("nearLabel"),NearLabel?TEXT("悬浮标签   开"):TEXT("悬浮标签   关"),145,EBriefAction::NearLabel,NearLabel);
    auto Halo=Button(TEXT("nearOutline"),NearOutline?TEXT("轮廓高亮   开"):TEXT("轮廓高亮   关"),145,EBriefAction::NearOutline,NearOutline);
    TagButton->SetToolTipText(FText::FromString(TEXT("追踪设备进入 50 米范围时，在设备上方显示编号、配方、状态与距离。")));
    Halo->SetToolTipText(FText::FromString(TEXT("仅高亮 50 米内的追踪设备。建造、拆除和交互时优先使用游戏提示。")));
    Box->AddSlot().FillHeight(1).VAlign(VAlign_Bottom)
        [SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1)[TextCell(TEXT("本次读档编号    ·    直线距离    ·    图钉左键查看地图，右键追踪或取消"),708,12,C.Muted,HAlign_Left)]
            + SHorizontalBox::Slot().AutoWidth()[TextCell(TEXT("追踪设备   /   50 m 内"),182,13,C.Muted)]
            + SHorizontalBox::Slot().AutoWidth().Padding(6,0)[TagButton]
            + SHorizontalBox::Slot().AutoWidth()[Halo]];
    return Box;
}
