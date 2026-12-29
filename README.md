# 工业简报 · Factory Briefing

《幸福工厂》简体中文模组。在游戏里按 **F7**，查看全厂每分钟生产了多少、消耗了多少、仓库还剩多少。点开一件物品，可以沿着配方找到具体设备，再把它标到地图上。

**[下载 v2.6.0 安装包 · Steam Win64](https://github.com/Eamonn-heiyaoai/FactoryBriefing-Releases/releases/download/v2.6.0/FactoryBriefing-2.6.0-Steam-Win64.zip)**　·　[发布说明](https://github.com/Eamonn-heiyaoai/FactoryBriefing-Releases/releases/tag/v2.6.0)　·　[安装与回退](docs/Install.md)　·　[反馈问题](https://github.com/Eamonn-heiyaoai/FactoryBriefing-Releases/issues/new?template=bug.md)

| 平台 | 本次测试环境 | 界面 | 联机 |
| --- | --- | --- | --- |
| Windows 64 位 · Steam | 游戏 1.2.5.3（CL 588266） · SML 3.12.1 | 简体中文 | 玩家开房测试中，暂不支持独立服务器 |

> [!IMPORTANT]
> **v2.6.0 为公开测试版。** 联机请先备份存档，房主和好友都装 2.6.0。已验证房主收到查询并生成回复。好友端收包、显示和断线重连仍待双机验证。请先阅读[联机测试说明](docs/Multiplayer.md)。

![工厂橙主题，查看铁锭的生产、消耗、库存与净值](docs/images/overview.png)

*工厂橙主题，v2.5.0 单机实拍。图中铁锭平均每分钟生产 130 件、消耗 133.33 件，净值为 −3.33。每行趋势图独立缩放，跨物品比较时请看数值列。*

## 第一次打开简报

1. 安装 [SML](https://ficsit.app/mod/SML) 和[模组安装包](https://github.com/Eamonn-heiyaoai/FactoryBriefing-Releases/releases/download/v2.6.0/FactoryBriefing-2.6.0-Steam-Win64.zip)。将外层 ZIP 解压到 `FactoryGame/Mods/FactoryBriefing/`，使 `FactoryBriefing.uplugin` 直接位于这个文件夹。完整目录树见[安装指南](docs/Install.md)。
2. 进入世界，关闭背包，按 **F7**。按 **Ctrl+F** 输入物品名，点星标收藏。用 **F8** 只看当前消耗大于生产的物品。
3. 选择 **1 分钟、5 分钟、15 分钟或 1 小时**，悬停曲线查看当时的速率。库存是当前值，产消按所选时段取平均。重新读档后从头采样。
4. 点击物品展开生产来源和消耗去向。点击配方查看原料、产物与用量，点右侧台数查看每台设备的状态、时钟和效率。
5. 解锁地图后，左键点击图钉定位，右键追踪或取消。按 **Esc** 关闭面板，走近目标可见悬浮标签和轮廓。两个效果可分别关闭。

![工业黄主题，查看铁锭配方对应的精炼站、坐标和追踪按钮](docs/images/devices.png)

*工业黄主题，v2.5.1 单机实拍。当前状态反映这一刻，平均速率来自所选时段，因此刚停下的设备仍可能有产量。*

## 使用和反馈

| 想了解什么 | 文档 |
| --- | --- |
| 下载、校验、安装、升级、卸载、F7 无反应 | [安装与常见问题](docs/Install.md) |
| 快捷键、收藏隔离、库存范围、耗尽预测、理论值和效率 | [玩家指南](docs/Guide.md) |
| 好友加入、同步边界、双机核对和日志脱敏 | [联机测试](docs/Multiplayer.md) |
| v2.6.0 新增内容与历史功能 | [更新记录](CHANGELOG.md) |
| 从源码构建、运行测试和校验安装包 | [开发指南](docs/Development.md) |

遇到问题请先[查找已有反馈](https://github.com/Eamonn-heiyaoai/FactoryBriefing-Releases/issues)，或[用中文提交问题](https://github.com/Eamonn-heiyaoai/FactoryBriefing-Releases/issues/new?template=bug.md)。请勿公开存档、完整日志或个人信息。

## 源码与许可

本仓库提供公开版本的源码快照、文档与下载。玩家请选择文件名带 **Steam-Win64** 的安装包。GitHub 自动生成的 Source code 压缩包需要自行编译。

原创软件按 [MPL-2.0](LICENSE) 提供，原创文档文字按 [CC BY 4.0](docs/LICENSE) 提供。引用文档请注明「[工业简报 · Factory Briefing](https://github.com/Eamonn-heiyaoai/FactoryBriefing-Releases) 项目贡献者」、许可和改动。另见[源码获取说明](SOURCE.md)、[品牌说明](TRADEMARKS.md)和[第三方声明](THIRD_PARTY_NOTICES.md)。本项目为独立社区模组。
