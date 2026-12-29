# 安装与常见问题 · v2.6.0

[下载 Steam Win64 安装包](https://github.com/Eamonn-heiyaoai/FactoryBriefing-Releases/releases/download/v2.6.0/FactoryBriefing-2.6.0-Steam-Win64.zip) · [下载 SHA-256 校验文件](https://github.com/Eamonn-heiyaoai/FactoryBriefing-Releases/releases/download/v2.6.0/FactoryBriefing-2.6.0-Steam-Win64.zip.sha256) · [发布页](https://github.com/Eamonn-heiyaoai/FactoryBriefing-Releases/releases/tag/v2.6.0)

## 安装前

- 本包面向 Windows 64 位 Steam 玩家，测试组合为《幸福工厂》1.2.5.3（CL 588266）与 Satisfactory Mod Loader（SML）3.12.1。其他版本、平台和模组组合未经确认。当前没有独立服务器构建。
- 先备份存档。Windows 玩家可按 **Win+R** 打开 `%LOCALAPPDATA%\FactoryGame\Saved\SaveGames`，在游戏关闭时把存档另存到该目录之外。联机优先用副本。
- 如未安装加载器，先按 [SML 安装指南](https://docs.ficsit.app/satisfactory-modding/latest/ManualInstallDirections.html)准备与游戏匹配的 [SML](https://ficsit.app/mod/SML)。本安装包不包含加载器。游戏更新后请先确认兼容性。

## 安装

1. 完全退出游戏。在 Steam 库右键《幸福工厂》，选择「管理」→「浏览本地文件」，进入 `FactoryGame`，找到 `Mods`。
2. 在 `Mods` 下新建 `FactoryBriefing`。如果已有旧版，先把整个旧目录移到 **Mods 之外** 备份。
3. 下载 **FactoryBriefing-2.6.0-Steam-Win64.zip**，把里面的内容全部解压到刚建的目录。保留内层 `FactoryBriefing-Source.zip` 即可。不要把 GitHub 的 Source code 包当作模组安装。
4. 按下方结构检查目录。启动游戏，进入存档，等角色能移动后关闭背包并按 **F7**。让工厂运行约一分钟，再看平均产量和趋势。

```text
Satisfactory/
└─ FactoryGame/
   └─ Mods/
      ├─ SML/
      │  └─ SML.uplugin
      └─ FactoryBriefing/
         ├─ FactoryBriefing.uplugin
         ├─ Binaries/
         │  └─ Win64/
         │     ├─ FactoryGameSteam-FactoryBriefing-Win64-Shipping.dll
         │     └─ FactoryGameSteam-Win64-Shipping.modules
         ├─ FactoryBriefing-Source.zip
         └─ … 许可与说明文件
```

### 可选校验

把安装包和同名 `.sha256` 文件放在同一文件夹，在该文件夹打开 PowerShell，运行以下命令。输出 `True` 表示校验值一致。若为 `False`，请先停止安装，从发布页重新下载这两个文件。

```powershell
$file = 'FactoryBriefing-2.6.0-Steam-Win64.zip'
$expected = ((Get-Content "$file.sha256" -Raw).Trim() -split '\s+')[0]
(Get-FileHash $file -Algorithm SHA256).Hash -eq $expected
```

## 联机

房主和每位好友都需要安装 **2.6.0**。确认游戏和加载器版本一致，房主先进入存档，再按游戏原有方式邀请好友。好友接收数据、显示与重连仍待实机验证。出现异常时请记录哪一方、哪个阶段发生问题，详见[双机测试清单](Multiplayer.md)。

## 常见问题

| 现象 | 先检查 |
| --- | --- |
| 模组未加载或按 F7 没反应 | 检查 SML 是否加载，确认只有一层 `FactoryBriefing`，里面有描述文件和 DLL。确认选对 Steam 游戏目录。关闭原生菜单，部分键盘需按 Fn+F7。 |
| 刚读档时没有过去一小时的曲线 | 趋势只记录本次进入世界后的模拟时间。面板关闭时继续采样，重新读档后重新开始。 |
| 找不到物品或库存和预期不同 | 清空搜索和两个筛选。玩家背包、设备内部和传送带不计入本地库存，云端单列。详见[统计口径](Guide.md#数据含义)。 |
| 好友卡在加载或长时间显示同步提示 | 记录双方游戏、SML、模组版本及其他模组。先退出，双方移出本模组后用存档副本对照，避免覆盖原存档。 |
| 游戏更新后无法启动 | 先退出游戏，将模组目录移出 Mods，再核对游戏 CL 和 SML。请勿强行修改版本要求。 |

## 卸载和回退

退出游戏，把整个 `FactoryBriefing` 文件夹移出 `Mods`。回退时放回之前备份的版本，联机双方同步操作。模组的收藏、主题和开关保存在 `%LOCALAPPDATA%\FactoryGame\Saved\Config\FactoryBriefing`，普通升级和卸载无需删除。回退至 2.5.1 后好友端没有同步统计。

如需[反馈问题](https://github.com/Eamonn-heiyaoai/FactoryBriefing-Releases/issues/new?template=bug.md)，请提供可复现步骤及脱敏截图。不要公开个人路径、账号、IP 地址、会话标识、完整日志或存档。
