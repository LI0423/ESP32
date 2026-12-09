# 宠物行为逻辑（Behavior Layer）

> 文档定位：只描述**行为决策**，不涉及屏幕布局、颜色、控件或新 UI。
> 行为层输出语义意图，现有渲染层负责映射到已有精灵。
>
> 当前状态：**Phase 0–4 全部已实现**（`main/companion_behavior.c/h`、`main/behavior_store.c/h`）。
>
> 相关：窗外事件导演与 drama budget 见 `BALANCE_SHEET.md` §10 / `main/companion_director.c`；数值唯一来源仍是 `BALANCE_SHEET.md`。

## 1. 目标

1. 宠物有自己的节奏，不靠用户点击也有行为。
2. 用户互动是邀请，不是命令。
3. 行为永不惩罚、不催促、不阻塞照护或专注。
4. 不新增可见属性条，不新增 UI。
5. 纯逻辑可主机测试，低 RAM/CPU，不新增任务。

## 2. 架构位置

```text
companion_pet（数值）
companion_timer（阶段）
time / weather
        │
        ▼
companion_behavior.c/h
   ├─ 三条需求线
   ├─ 行为选择器
   ├─ 冷却与滞后
   ├─ 护理反应
   └─ companion_director.c/h（窗外事件导演）
        │
        │
        ▼
companion_behavior_view_t（语义意图）
        │
        ▼
companion_ui.c（只做映射）
```

行为层不调用 LCD、不调用 BLE、不写屏幕。

## 3. 内部状态

| 字段 | 含义 |
|---|---|
| `approach` | 凑窗：想靠近用户/玻璃 |
| `return_home` | 回窗：想回到安全区 |
| `autonomy` | 自处：想自己探索/玩 |
| `comfort` | 安全/舒适，由四项属性综合 |
| `boredom` | 单调积累，长时间安静时上升 |
| `current` | 当前行为 |
| `cooldown_until[]` | 每个行为的冷却结束时间 |
| `mood_noise` | 平滑随机游走，制造阶段方差 |

这些值**不显示在屏幕上**，只影响行为选择。

## 4. 阶段基线

| 阶段 | 凑窗 | 回窗 | 自处 | 波动 |
|---|---:|---:|---:|---:|
| BABY | 90 | 90 | 10 | 低 |
| CHILD | 75 | 80 | 45 | 中 |
| TEEN 前半（XP < 385） | 35 | 95 | 75 | 高 |
| TEEN 后半（XP ≥ 385） | 55 | 80 | 70 | 中 |
| ADULT | 35 | 55 | 85 | 低 |
| GOLDEN | 20 | 50 | 90 | 低 |

TEEN 前半/后半按阶段内 XP 进度切分，不改成长门槛。

需求每秒向目标移动 1 点；目标叠加：
- 性格修正（学霸/干饭/粘人/夜猫）
- 每日小事件（幸运果/超想玩/赖床/灵感日）
- 时间段（清晨/午后/傍晚/夜间）
- 天气（雨/雪）

## 5. 行为目录

| 行为 | 阶段 | 当前实现 | 主要驱动 |
|---|---|:---:|---|
| `SETTLE` | 全部 | ✅ | 默认/低刺激 |
| `LOOK_AT_USER` | CHILD+ | ✅ | 凑窗、亲密度、傍晚 |
| `WINDOW_WATCH` | CHILD+ | ✅ | 凑窗/自处、天气、时段 |
| `PEEK` | CHILD+ | ✅ | 凑窗中、TEEN |
| `WANDER` | CHILD+ | ✅ | 自处、无聊 |
| `SELF_PLAY` | CHILD+ | ✅ | 自处、心情、超想玩 |
| `NAP` | 全部 | ✅ | 低饱食、赖床日、夜间 |
| `YAWN` | CHILD+ | ✅ | 傍晚、低饱食 |
| `PERSONALITY_RITUAL` | ADULT | ✅ | 性格、自处 |
| `POT_CURIOUS` | BABY | ✅ | 凑窗、好奇 |
| `REACT_TO_CARE` | 全部 | ✅ | 照护成功后 3 秒 |
| `GROOM` | CHILD+ | ✅ Phase 3 | 清洁偏低 |
| `SILL_INSPECT` | CHILD+ | ✅ Phase 3 | 微记忆 |
| `SNACK_LOOK` | CHILD+ | ✅ Phase 2 | 饱食偏低 |
| `WEATHER_WATCH` | CHILD+ | ✅ Phase 2 | 雨雪 |
| `RETURN_TO_SAFE` | 全部 | ✅ Phase 2 | 低舒适/生病 |
| `REVERSE_CARE` | GOLDEN | ✅ Phase 4 | 流金期反向照顾 |

BABY 只能执行花盆内行为，不走路。

Phase 2 安全模式：当宠物饥饿/生病/脏污/低心情时，行为层不再完全停摆，而是只允许 `SETTLE` / `RETURN_TO_SAFE`，禁止溜达、玩耍和贴窗；不会覆盖现有的饥饿/生病表情。

## 6. 选择算法

每 100ms 读取一次行为视图；行为最短持续 3 秒，正常 4–20 秒。

```text
if 阶段不是 COMPANION 或正在照护/通知:
    暂停行为，输出 SETTLE
else:
    每秒更新需求 + 记录微记忆
    if 内容不安全（饥饿/生病/脏污/低心情）:
        只允许 SETTLE / RETURN_TO_SAFE
    如果当前行为结束:
        当前行为进入冷却
        对每个候选行为:
            跳过阶段不允许/冷却中的行为
            score = 基础分 + 需求加权 + 时间/天气/阶段/性格修正 + 微记忆修正 + 噪声
            if 是当前行为: score += 12（滞后）
        选最高分；低于阈值则 SETTLE
        启动新行为，设置时长与方向
```

关键规则：
- **冷却**：行为结束后进入 15–60 秒冷却，防止连续重复。
- **滞后**：当前行为仍可执行时 +12，避免抖动。
- **噪声**：xorshift32，可设种子，主机测试可复现。
- **阶段门控**：BABY 不允许 `WANDER`/`PEEK`/`SELF_PLAY`。
- **护理反应**：照护成功后，行为层记录 `react_pending`，动作结束后播放 3 秒 `REACT_TO_CARE`。
- **微记忆**：8 槽事件环，记录喂食/陪玩/清洁/用药/专注完成/重逢/升级/生病/治愈/雨雪；按天衰减 40 点。持久化在独立 NVS 命名空间 `deskpal_beh` 的 `blob` key（版本 1），不改 pet wire schema；每 5 秒最多写一次。
- **记忆偏置**：最近喂食 → `SILL_INSPECT`/`SNACK_LOOK`；最近陪玩 → `SELF_PLAY`/`SILL_INSPECT`；最近专注完成/重逢 → `LOOK_AT_USER`；最近清洁 → `GROOM` 权重降低。
- **`SILL_INSPECT`**：有喂食/陪玩记忆时，走到右侧窗台查看；`GROOM`：清洁 <60 时自己整理。

## 7. 优先级与打断

```text
1. FOCUS / CELEBRATE / STANDBY：行为层暂停
2. 照护动作 / 升级通知：行为暂停，结束后 REACT_TO_CARE
3. 饥饿/生病/低心情/脏污：只允许 SETTLE / RETURN_TO_SAFE，由现有表情链接管
4. 用户互动：行为层继续，但下一次选择会受需求变化影响
5. 自主行为：正常调度
```

FOCUS 期间不做自主行为，避免分散注意力；STANDBY 只保留睡眠。

## 8. 更新频率与资源

- 行为 tick：跟随 UI 10Hz，但状态最多每 3–20 秒切换一次
- 需求更新：1Hz
- 无新增任务
- RAM：约 100 B
- Flash：约 5 KB
- CPU：<1%

## 8.5 GOLDEN 反向照顾

- GOLDEN 不再进入 `lonely`；久别回来只安静等你。
- 23:00 之后仍在专注，或专注结束后 10 分钟内：触发 `REST SOON`，`REVERSE_CARE` 靠近玻璃；不强制切待机。
- 完成一轮专注后 25% 概率在右窗台留下一朵雏菊，轻显 `FOR YOU!`；花朵保留 30 秒。
- 久别重逢时，GOLDEN 的 `MISSED YOU!` 文案替换为 `WELCOME HOME`，并保留流金微光。
- 所有触发无弹窗、无红点、无催促。

## 9. 验证

主机测试 `tools/test_companion_behavior.c` 覆盖：

- FOCUS/STANDBY 不产生自主行为
- BABY 只出现 `SETTLE`/`NAP`/`POT_CURIOUS`
- CHILD 能产生自主行为
- 照护后出现 `REACT_TO_CARE`
- 相同种子结果可复现
- 需求值始终在 0–100
- 180 秒内行为变化 ≥5 次（不会卡死在一个行为）
- 雨/雪触发 `WEATHER_WATCH`
- 生病/脏污进入 `RETURN_TO_SAFE`
- 饱食偏低出现 `SNACK_LOOK`
- 喂食记忆触发 `SILL_INSPECT`
- 清洁偏低触发 `GROOM`
- GOLDEN 夜间触发 `REVERSE_CARE` / `REST SOON`
- GOLDEN 专注完成后概率触发雏菊礼物 `FOR YOU!`
- GOLDEN 不再进入 `lonely`

串口 `behavior` 可实时打印当前行为、三条需求、微记忆、事件和礼物状态，便于实机调参。

## 9.5 窗外事件导演（`companion_director.c/h`）

行为层决定「它此刻在做什么」，导演决定「今天这扇窗发生了什么」。两者正交：
导演只**扰动三条需求线**，从不改任何属性数值，也不直接选行为。

| 参数 | 实现 | 说明 |
|---|---|---|
| `budget` | `companion_director_budget_for_stage()`：BABY 0 / CHILD 30 / TEEN 60 / ADULT 50 / GOLDEN 40 | 每日重置；BABY 预算为 0，因此永不触发事件 |
| `phase` | `STIRRING`(1d) → `AFTER`(1d) → `CALM`(2d) → `STIRRING` | 约每 4 天一次事件，绝不连续两天 stirring |
| `fallback` | 连续 3 天 `CALM` → 强制 `STIRRING` | 抄 RimWorld 的兜底规则 |
| `adapt` | 连续 3 天照护好 `+1`（上限 +3）；连续 3 天无照护 `−1`（下限 −1） | **只调事件频率**，不产生任何损失 |
| 新手保护 | `age_days < 3` 只出「温柔」事件 | 前三天不出现雷声/水花/没精神 |
| 天气加权 | 雨 ×3 雷/水花；雪 ×2 梦见/没精神；晴 ×2 蝴蝶/落叶 | 读 `state->weather`，纯权重不新增素材 |

**触发链路**：每天最多 1 条 → 相位必须是 `STIRRING` → 必须是 `COMPANION` 相位（专注/睡眠绝不打扰）
→ 本机时钟 `≥` 当日抽签时刻（抽签范围 `11:00–20:00`）**且 `< 21:00`** → 按权重采样并扣预算 → 显示 12 秒。
  上限是必需的：板子在 22:00 才校时成功时，不得补发一条 11:00 的事件。

**事件 = 一次需求扰动 + 一句 ASCII 微提示**，不新增精灵：

| # | 事件 | 需求扰动 | 屏幕短句 |
|---|---|---|---|
| 1 | 窗外飞过一只蝴蝶 | 凑窗 ↑ | `BUTTERFLY!` |
| 2 | 打翻了小水碗 | 自处 ↓ | `SPLASH!` |
| 3 | 半夜被雷声惊醒 | 回窗 ↑ | `THUNDER?` |
| 4 | 捡到一片好看的落叶 | 凑窗 ↑ | `LEAF GIFT` |
| 5 | 今天有点没精神 | 自处 ↑ 凑窗 ↓ | `SLEEPY DAY` |
| 6 | 突然很想玩 | 自处 ↑ | `PLAY TIME?` |
| 7 | 梦见你了 | 凑窗 ↑↑ | `DREAMT OF U` |
| 8 | 把窗台的花挪了位置 | 自处 ↑ | `TIDYING UP` |

实机验收：串口 `event <1-8>` 强制触发；串口 `mood` 打印相位、预算、当日事件与三条需求线。
可回滚性：`behavior->director.enabled = false` 即完全退回没有导演的行为层。

## 9.6 互动回应节律（阶段化台词）

同一次照护邀请，按阶段给出不同回应（`companion_ui.c` `pet_action_label()`）：

| 阶段 | 喂食 | 陪玩 |
|---|---|---|
| BABY | `DEW DROP!` | `WIGGLE!` |
| CHILD | `YUM!` | `PLAY!` |
| TEEN | `FINE..YUM!`（嘴硬心软） | `OH, THANKS` |
| ADULT / GOLDEN | `COZY!` | `PLAY!` |

位移编排（`TEEN` 的 0.6 秒傲娇停顿、`ADULT` 性格化行走速度）尚未实现，属屏幕层工作。

## 10. 后续阶段

- 行为层 Phase 0–4 已全部完成；导演与阶段化回应台词已完成（见 §9.5 / §9.6）。
- 后续只做手感调参和实机观察，不再新增阶段。

## 11. 非目标

- 不新增 UI 布局/控件/颜色
- 不新增通知、推送、每日任务、货币、排行榜
- 不用行为惩罚用户或阻塞照护/专注
- 不让宠物在 FOCUS 期间自主走动
