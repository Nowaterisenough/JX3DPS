# 桌面更新与更新说明

这套组件面向 Qt 6。`ReleaseFeed` 只链接 Core、Network，提供版本筛选、日志解析、缓存和下载校验。`ReleaseWidgets` 额外链接 Widgets，提供独立的深色弹窗。两个目标均不引用模拟引擎、工作台主题或项目仓库地址。

## 接入另一个 Qt 工程

复制这个目录，使用 `add_subdirectory`。如果只需要数据模型和下载，只链接 `ReleaseFeed`。其他界面框架也可以直接读取下文的 JSON。

```cmake
add_subdirectory(components/updates)
target_link_libraries(MyDesktop PRIVATE ReleaseWidgets)
```

下面的例子显示已有的五个版本中的更新记录。`manager`、`feed` 与父窗口同寿命，`cacheFile` 放在应用自己的缓存目录中。

```cpp
#include "github_feed.h"
#include "notes_dialog.h"
#include <QPointer>

auto *manager = new QNetworkAccessManager(window);
auto *feed = new updates::GitHubFeed(*manager, "owner/project", cacheFile);
feed->setParent(window);
updates::NotesDialog::Options options;
options.current = "v1.0.3";
options.target = "v1.0.8";
auto *dialog = new updates::NotesDialog(options, window);
dialog->setAttribute(Qt::WA_DeleteOnClose);
auto read = [feed, windowRef = QPointer<updates::NotesDialog>(dialog), tag = options.target](bool refresh) {
    feed->notes(tag, [windowRef](updates::History rows, QString error) {
        if (windowRef) windowRef->setHistory(rows, error, !error.isEmpty());
    }, refresh);
};
QObject::connect(dialog, &updates::NotesDialog::retryRequested, dialog, [read] { read(true); });
dialog->open();
read(false);
```

- 按应用配置 `QSettings` 的组织和应用名。每次正常启动调用一次 `updates::Session::start`，使用返回的 `after` 和 `showOnce`。安装器成功启动后写入 `updates/confirmed`。`updates/when` 可取 `before`、`after`、`off`。通过 `quietToday` 保存或清除 `updates/quietDay`。
- `current` 是当前运行版，`target` 是候选升级版。没有待安装版本时将两者设为同一值。`after` 是上一次升级前的版本，首次运行留空。`interests` 可传入当前功能名称和对应的提交作用域。
- `GitHubFeed::notes` 每个实例维护一条活动的历史查询，后一次会忽略前一次的迟到结果。成功时会原子写入缓存。读取同一目标可命中缓存，`refresh=true` 强制重试。回调可能同步执行。每个并行窗口可单独持有实例。
- `GitHubFeed::check` 提供 GitHub Release 元数据。`every` 读取最新正式版，`daily` 选最近一次 UTC 20:00 前发布的最高版本，`stable` 选本周一 UTC 00:00 往前推 72 小时之前的最高版本。后两者查看最近 100 条发布记录。三种渠道都排除草稿和预发布。版本支持可选的 `v` 前缀和 2 至 4 段数字。基于提交哈希的项目需替换选版和范围比较规则。
- `ArchiveDownload` 负责异步写入、取消、进度、长度与 SHA-256 校验。调用方先核对官方来源、平台和构建类型，并从独立的发行元数据取得期望摘要。生产安装前再次调用 `matches`。具体的签名要求、空闲判定、安装、权限、回滚及重启由宿主处理。日志只用来展示。
- JX3DPS 的完整接入见 [release_updater.cpp](../../apps/desktop/release_updater.cpp) 和 [workbench.cpp](../../apps/desktop/workbench.cpp)。

## 跨平台日志格式

在每个正式 Release 上发布 UTF-8 的 `changelog.json`，按版本降序，最多保留目标版本及之前 100 个已发布版本。`previous` 记录生成该版日志使用的基线，可为空。客户端仅消费 `version` 和 `changes`。

```json
{
  "schema": 1,
  "releases": [
    {
      "version": "v1.0.8",
      "previous": "v1.0.6",
      "changes": [
        {"type": "feature", "scope": "editor", "title": "支持折叠分段", "breaking": false},
        {"type": "fix", "scope": "window", "title": "恢复上次窗口位置", "breaking": false}
      ]
    }
  ]
}
```

`type` 支持 `feature`、`improvement`、`performance`、`fix`、`security`、`change`、`documentation`、`other`。`title` 是纯文本。客户端按类型和标题去重，保留最新的一条，带 `breaking` 的变更不会折叠。单版隐藏逐条版本尾标。多版按来源标注，默认显示 `after < version <= target`，历史菜单以当前安装版为上界。

生成器 [notes_feed.py](../../tools/release/notes_feed.py) 只依赖 Python 标准库和 Git。可复用 `entries(subjects)` 转换提交标题，或在完整检出中调用 `history(tag, base, subjects, published)`，其中 `base` 是已发布的上一个版本，`subjects` 是本次提交标题，`published` 是已发布正式版的标签集合。`write(path, feed)` 写出 JSON。日志生成无需模型密钥。JX3DPS 另外生成 GitHub 正文和性能报告。

缺少附件时，客户端从 GitHub 版本列表提取 Markdown，每页 50 条，最多请求 4 页。按宿主指定的章节名截去性能表，过滤安装说明、贡献者和提交链接。正文按纯文本展示。断网时保留已取得的内容，允许重试。

## 单独验证

在已配置 Qt 6 和 CMake 的开发环境中，从仓库根目录执行以下命令。

```sh
cmake -S components/updates -B build-updates -DCMAKE_BUILD_TYPE=Release
cmake --build build-updates --config Release
ctest --test-dir build-updates -C Release --output-on-failure
python3 -m unittest discover -s tools/release -p 'test_*.py'
```
