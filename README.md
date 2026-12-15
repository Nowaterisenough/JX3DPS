# JX3DPS

[![Desktop CI](https://github.com/Nowaterisenough/JX3DPS/actions/workflows/desktop.yml/badge.svg?branch=master)](https://github.com/Nowaterisenough/JX3DPS/actions/workflows/desktop.yml)

|[License][license-link]| [Release][release-link]|[Download][download-link]|[Issues][issues-link]|
|-----------------|-----------------|-----------------|-----------------|
|![license-badge] |![release-badge] | ![download-badge]|![issues-badge]|

[release-link]: https://github.com/Nowaterisenough/JX3DPS/releases "Release status"
[release-badge]: https://img.shields.io/github/release/Nowaterisenough/JX3DPS.svg?style=flat-square "Release status"

[download-link]: https://github.com/Nowaterisenough/JX3DPS/releases/latest "Download status"
[download-badge]: https://img.shields.io/github/downloads/Nowaterisenough/JX3DPS/total.svg?style=flat-square "Download status"

[license-link]: https://github.com/Nowaterisenough/JX3DPS/blob/master/LICENSE "LICENSE"
[license-badge]: https://img.shields.io/badge/license-MIT-blue.svg "MIT"

[issues-link]: https://github.com/Nowaterisenough/JX3DPS/issues "Issues"
[issues-badge]: https://img.shields.io/badge/github-issues-red.svg?maxAge=60 "Issues"


桌面工作台在「设置 → 关于」管理更新。启动时和之后每 6 小时检查一次，发现新版后会在顶栏显示「更新」。可以关闭自动检查、隐藏提示，或手动检查更新。检查间隔可选 30 分钟、1 小时、6 小时、24 小时。默认跟随每个正式版，也可选每日版或稳定版。

「更新内容」优先展示从当前版本到待安装版本的变化。没有待安装版本时展示上次升级的变化。右上角可以切到当前版本及之前 10、20、50、100 个版本。多版日志按类别合并，标出每条变更的来源版本，当前心法相关条目优先。文档和构建记录可展开查看，性能对比链接通向发布页。可以选择在更新前、更新后显示说明，或关闭自动展示。

自动下载默认关闭，开启后普通后台下载间隔至少 24 小时。下载可以取消，校验通过后显示「重启以更新」。模拟和调试期间不能安装，任务结束后可手动确认重启。工作台在重启前重新校验下载包，解压并检查平台、编译器和版本，再从原路径启动。更新需要程序目录可写。下载、验证或安装失败时请在「关于」查看状态并重试。

推送到 `master` 后，五种桌面构建及 WASM/Web 构建和性能校验全部通过时，GitHub Actions 会自动创建 Release，上传发行包和 `changelog.json`，并展示分类变更日志和性能图。推送 Git 标签也可以按该标签发布。历史日志格式、渠道规则与复用说明见[通用更新组件](components/updates/README.md)。需要构建旧版独立动态库时，请使用[合并前的主分支源码](https://github.com/Nowaterisenough/JX3DPS/tree/03d529ff4e7077f9b6fafce28d8fec8c7b643bd0)。

## 代码与入口

| 目录 | 职责 |
|---|---|
| `include/jx3dps.h`、`src/engine/` | 会话式 C ABI、配置解析和批次结果 |
| `src/core/runtime/` | 宏编译、模拟、事件队列、记录、批跑与属性收益 |
| `src/class/` | 主工作台 23 个苍生铸世旗舰心法的逐帧施法、资源、DOT 和增益规则。[使用与覆盖范围](docs/season50_runtime.md) · [默认宏、面板与在线木桩实测](docs/season50_presets.md) · [分山与各心法循环复盘](docs/season50_rotations.md) |
| `apps/desktop/`、`apps/cli/`、`apps/web/` | Qt 工作台、命令行和浏览器工作台 |
| `tests/engine/`、`tests/runtime/`、`tests/desktop/` | C 客户端、战斗内核和桌面集成回归 |
| `tools/release/` | 发布包基准、跨端校验与性能图生成 |

Web 版在浏览器 Worker 内执行相同的 C++ 引擎。用 Emscripten 构建后可直接部署静态文件。发布时，GitHub Actions 在每个构建任务的同一台机器上编译本版和上一正式版，逐心法交替跑分。发布页只展示同机复测的变化，缺少可比样本时仅列本版耗时。[Web 构建与使用](apps/web/README.md) · [发布基准说明](docs/engine_api.md#release-性能图)

## For Developer
1. git代码仓
```git
git clone --recurse-submodules git@github.com:Nowaterisenough/JX3DPS.git
```

已有检出可执行 `git submodule update --init 3rd/bqlog` 补齐桌面日志依赖。运行时测试、CLI 独立构建和 Web 构建不需要 BqLog。桌面端可在「设置 → 关于 → 程序日志」打开本机日志目录。

2. CMake编译

桌面版可选用 GCC Release 的 PGO。运行 `python tools/desktop_pgo.py` 自动构建、训练并生成优化版，加上 `--benchmark` 可以与普通 Release 逐项对照。[桌面 PGO 构建与验证](docs/desktop_pgo.md)

