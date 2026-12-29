# 开发与构建

所有命令从仓库根目录运行。使用 Windows x64、PowerShell 7 和 Visual Studio 2022 的桌面 C++ 工具及 Windows SDK。构建脚本不下载游戏或引擎。

## 先测试统计逻辑

```powershell
pwsh -NoProfile -File ./Build.ps1 -CoreOnly
```

此模式只需本机 C++ 工具链。覆盖滚动时段、每台机器的历史、改配方、流体单位、耗尽时间、趋势采样与 360 万次事件。也可以在有 C++20 编译器的环境直接运行以下测试。

```sh
c++ -std=c++20 -O2 -IFactoryBriefing/Source/FactoryBriefing/Private Tests/Rates.cpp -o /tmp/briefing-rates
/tmp/briefing-rates
```

## 编译 Steam 模组

另外需要 Node.js、Steam 游戏本体、已安装的 SML，以及通过授权渠道取得的定制引擎。已验证组合为 CL 588266、SML 3.12.1 和 5.6.1-CSS-87。普通 UE 版本未经验证。

设置当前 PowerShell 会话的路径，或直接传入 `-GameRoot` 与 `-EngineRoot`。前者指向包含 `FactoryGame` 和 `CommunityResources` 的游戏根目录，后者指向包含 `Engine` 的引擎根目录。

```powershell
$env:FB_GAME = Read-Host 'Steam 游戏根目录'
$env:FB_ENGINE = Read-Host '定制 UE 根目录'
pwsh -NoProfile -File ./Build.ps1 -TestsOnly
pwsh -NoProfile -File ./Build.ps1
```

- `-TestsOnly` 从本机游戏的 `CommunityResources/Docs/zh-Hans.json` 生成数值断言，运行核心测试。不启动游戏，不需要引擎。
- 默认命令先测试，再调用 `BuildSteam.ps1`。它检查游戏导出的存档标识和 HUD 接口，生成导入库，调用 UnrealBuildTool，输出到 `Dist/`，并生成 SHA-256 校验文件。构建完成时自动运行 `tools/VerifyPackage.ps1`。
- `-Deploy` 额外写入本机游戏。请先退出游戏。脚本只更新由该工作区部署且 DLL 校验值匹配的安装。若来自其他目录，先将旧模组移动到 Mods 之外备份。
- `Tests/Verify*.ps1` 用于核对已有的隔离测试日志及画面。它们依赖本地测试材料，不属于常规构建。游戏启动脚本和含个人信息的原始材料不入库。

## 随包源码

Steam 安装包根目录含[源码说明](../SOURCE.md)、两份许可全文、品牌及第三方声明。将其中的 `FactoryBriefing-Source.zip` 单独解压到游戏目录之外，即可按上面的步骤构建。引擎、游戏与 SML 仍需自行安装。生成的测试数据由脚本从本机游戏读取。

新增、删除或重命名源码时，同步更新 [打包文件清单](../tools/PackageFiles.ps1)。构建会校验编译目录的文件列表。校验脚本按当前工作区逐项比对包内声明和源码的 SHA-256，复核历史包时请使用对应版本和相同的换行格式。

## 代码入口

| 位置 | 职责 |
| --- | --- |
| [FactoryBriefing.uplugin](../FactoryBriefing/FactoryBriefing.uplugin) | 版本、SML 依赖、远端版本要求和测试版标志 |
| [SteamProject](../SteamProject) | 轻量构建宿主。运行时由游戏提供实际 FactoryGame 模块 |
| [BriefingSubsystem.cpp](../FactoryBriefing/Source/FactoryBriefing/Private/BriefingSubsystem.cpp) | 世界生命周期、事件采集、用户偏好、面板与报表 |
| [BriefingRates.h](../FactoryBriefing/Source/FactoryBriefing/Private/BriefingRates.h) | 不依赖 UE 的滚动统计与单位换算 |
| [BriefingNetwork.inl](../FactoryBriefing/Source/FactoryBriefing/Private/BriefingNetwork.inl) | 房主查询、压缩、分包、好友端重组和显示 |
| [BriefingPanel.cpp](../FactoryBriefing/Source/FactoryBriefing/Private/BriefingPanel.cpp) | Slate 总表、交互和趋势图。配方和设备布局在同目录的 Details 和 DeviceTable 文件 |
| [BriefingLocator.inl](../FactoryBriefing/Source/FactoryBriefing/Private/BriefingLocator.inl) | 地图与指南针。近距离标签和描边由 BriefingNearby.inl 处理 |

修改程序请编辑根目录的 `FactoryBriefing/`。构建时会复制到 `SteamProject/Mods/`，该副本不纳入版本控制。若删除或重命名源文件，发布前请从干净的检出目录重新构建，避免旧副本残留。
