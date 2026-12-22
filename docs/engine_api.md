# JX3DPS 引擎接口

原生库目标为 `JX3DPS`。C 调用者只需包含 `include/jx3dps.h` 并链接该目标；WASM 从同一目标导出相同符号。默认输出静态库；原生构建加 `-DJX3DPS_SHARED_ENGINE=ON` 可生成 DLL、dylib 或 so。ABI 版本为 1。旧版依赖全局结果的 `jx3dps_simulate(...)` 等可变参数接口已经移除，旧调用方需要重新编译并改用会话句柄。[C 调用示例](../example/example_api.c)

## 生命周期

查询 `{"op":"schools"}` 可取得 50 级心法的代号、可施放招式、资源名、可用奇穴、秘籍、装备选项、默认宏、整数面板（`attributes`）、已选奇穴（`defaultTalents`）和秘籍（`defaultRecipes`）。将代号作为 `scenario` 即可通过同一会话执行或调试。[50 级配置与逐帧记录](season50_runtime.md)

1. `jx3dps_create()` 创建独立会话，分配失败返回空指针。
2. `jx3dps_call(handle, request)` 接收以零结尾的 UTF-8 JSON 并返回 UTF-8 JSON。出现错误时读取字符串字段 `error`。返回内存归会话所有，在下一次调用或销毁前复制需要保留的结果。
3. 不同句柄可以同时运行。对单个句柄串行调用 `call`。在原生批跑期间，另一线程可以读取 `jx3dps_completed` 或调用 `jx3dps_cancel`。取消后创建新句柄再执行；工作线程退出后才可销毁。
4. `jx3dps_destroy(handle)` 释放会话、日志、宏程序和返回字符串。

50 级分山默认预铺二档月照、满怒起手。凌海的默认起手保留战前撑伞、游仙与抟空，无方五寒起手，笑尘以三醉意、昊破和触类起手，易筋预铺金刚日轮。毒经预设提前一帧挂凤凰蛊，冰心以五剑舞和化冰起手。`config.precombat=false` 可让这些心法从无预铺的基础开场起步。原生 `batch` 的技能条目同时返回 `skill` 槽位和 `name`；`debug/trace` 的 `initial` 给出首条宏前的资源和气劲，`changes` 按事件顺序记录资源变动、技能就绪帧、充能及公共调息组。

50 级规则的 `schools` 响应还包含 `permanents`（按类别列出的可选名称）、`defaultEquipment` 和 `equipmentSlots`。同一类别只可选一项，同部位武器或腕、鞋的两档效果互斥。食物、药品、阵法默认均为空。可以在命令行的 `--config` 文件或 C API 的 `config` 中传入以下对象。省略 `base_major` 时，主属性加成以该心法的默认主属性为基数，自定义或导入面板时可以显式传入自己的主属性点数。

```json
{"permanents":{"药品增强":"巴山凝神丹·精（会心)","阵法":"刀宗阵"}}
```

## Web 与原生均可用的请求

`{"op":"defaults"}` 按心法代号返回 20 个旗舰心法的默认宏。以下请求设置一个批次：

```json
{"op":"start","scenario":"tx","macro":"/cast 三柴剑法","seconds":300,"iterations":1000,"seed":"42","attributes":{}}
```

- `scenario` 取 `schools` 返回的旗舰心法代号，太虚用 `tx`，莫问用 `mw`。内核以 16 帧/秒推进。种子使用无符号 64 位整数的十进制字符串，包含最大值的种子也能由 JavaScript 精确传递。
- `start` 支持 1～1800 秒、1～100000 场和最多 64 KiB 的宏。50 级场景省略 `macro` 时使用该心法的魔盒适配宏，`config.attributes` 按字段覆盖该心法预设。顶层 `attributes` 可覆盖 `attack`、`crit`、`haste`。每场由基础种子和迭代号独立派生。
- 循环调用 `{"op":"next"}`，每次最多推进 128 场。最后一个响应中包含 `skills`、`meanDps`、`sdDps`、最低和最高伤害、24 桶 DPS 分布及 `checksum`。伤害总量和校验值按十进制字符串返回。
- 在 `start` 增加 `"debug":true,"breakpoints":[2,4]`，即可用同一批次的第一个种子进入调试。后续调用 `{"op":"debug","action":"into"}`，或将 action 设为 `over`、`continue`。响应含完成状态、当前帧、源行、事件数及结束时的总伤害。继续执行有单次步数上限，可再次调用。

## 原生多线程批跑

```json
{"op":"batch","scenario":"mw","frames":4800,"iterations":100000,"workers":4,"seed":"42","collectSkills":true}
```

返回 `stats` 与 `skills`。统计字段包括 count、mean_damage、m2_damage、min_damage、max_damage 和字符串 checksum。各技能返回总伤害、次数、会心、命中、识破和偏离。可选 `increments` 接收八项正整数增量，按攻击、会心、会效、破防、无双、破招、加速、武器的顺序返回 gains；`hotspots:true` 附带分阶段耗时、合并调用树和线程样本数。用户配置在 C++ 客户端由 `src/engine/config_json.hpp` 编解码，保留装备、奇穴、秘籍、团队及目标时间线字段。

CLI 普通批跑及桌面批跑、收益、热点走这个 C 接口。原生客户端的交互式调试和逐事件历史视图还直接消费同一内核的 C++ 类型，以取得完整状态和断点观察记录。Web 调试通过会话接口调用同一调试器。

## Release 性能图

Release 正文先列出相对上一个已发布正式版本的 CHANGELOG。它按提交类型分类并统计数量，同一分类、作用域和标题的提交合并展示，保留每位作者和每个提交的链接。首次发布覆盖当前提交可达的历史，合并提交不重复计数。

发布工作流开始时，`version` 作业按提交历史选出上一正式版，固定它的标签和提交 SHA。五个桌面构建任务和 Web 任务各自在同一台 GitHub Actions runner 上检出两份源码、用同一套工具链分别编译，再在同一个测量进程中交替执行两版程序。各任务之间可以使用不同机器。发布任务复用固定的标签生成 CHANGELOG，只汇总本次跑分，不读取上次发布的计时文件。

桌面版运行工作台的批跑入口。两版 Web 各自加载独立的 Worker，共用同一个 Chromium 实例。每版都用对应心法的默认宏和配置，按单线程、种子 42、每场 300 秒运行。每个心法先预热 256 场，再测三轮，每轮 10 万场。计时包含批跑和结果汇总，排除编译、训练、浏览器或桌面进程启动时间。GCC 在同一任务里分别为两版训练 PGO，另测本版普通 Release 作为优化对照。

每张柱状图只比较同一构建的两个版本，变化为本版耗时中位数除以上版同机复测中位数再减一。汇总图展示各构建相对各自上版的变化，不做跨机器速度排名。首次发布、上版无法重建或心法缺失时只列本版数据。两版的测试参数、心法名、总伤害或批次校验值不一致时，该心法不计算变化。

`performance.json` 中每个构建保存本次测量的 `session`、工具链、CPU 和逐轮数据。存在同机复测时，`previous` 包含上一正式版的标签、提交、同一个 `session` 和复测样本。相同 CPU 型号或 runner 标签不能替代同一次测量。若本版六种构建缺失、采样不完整或伤害校验不一致，发布仍会失败。

50 级配置支持 `{"raid_full":true}` 开启本心法「开荒拉满」；`schools[].raidPermanents` 给出该心法的默认阵眼和消耗品，`config.permanents` 中手选的同类选项优先。逐云寒蕊默认使用该心法预设装分，可用非负整数 `config.gear_score` 覆盖。属性收益沿用原有 `batch` 和 `increments` 接口。50 级不再使用装备破招。为兼容旧客户端，八项顺序及正整数校验保持不变，基准完成后 `gains[5]` 返回基准统计，不参与排名。[副本时间轴与重算结果](season50_pve_attribute_audit.md#副本开荒拉满)

## 按帧切换主目标

`config.encounter` 可省略。以下示例在第 80 帧切换至第二个目标，第 320 帧回到第一个目标。每秒 16 帧，切换表的第一项应为第 0 帧。索引 `index` 从 0 开始，宏条件 `target_id`、调试响应 `targetId` 和命中记录 `hits[].target` 从 1 开始。调试回放在 `initial.targetId` 返回开场主目标，实际切换通过 `changes[].targetId` 记录。一次命中的目标可以与当时的主目标不同。

```json
{
  "targets": [
    {"name":"首领","max_life":10000000,"enter":0,"leave":480,"initial":{},"events":[]},
    {"name":"小怪","max_life":1000000,"enter":80,"leave":320,"initial":{"distance":4},"events":[]}
  ],
  "switches": [{"frame":0,"index":0},{"frame":80,"index":1},{"frame":320,"index":0}],
  "windows": []
}
```

第一个目标使用原有 `config.target` 和 `config.target_events`。其余目标使用各自的 `initial` 和 `events`。气血、距离事件按帧更新，目标在场区间为 `[enter, leave)`。每个切换时点只能选择一个在场目标。
