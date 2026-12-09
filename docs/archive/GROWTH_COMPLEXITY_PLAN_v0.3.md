# 时光橘 · 成长作为复杂系统 — 设计草案

> **历史文档 / ARCHIVED**：本文件保留设计演进记录，不再作为当前实现或数值依据。
> 当前唯一入口见 `docs/README.md`；行为以 `docs/PET_BEHAVIOR_LOGIC.md` 为准，数值以 `docs/BALANCE_SHEET.md` 为准。


> **状态**：`v0.3 · 已与实现对齐（读码核查于提交 744779d）`。设计已结合实机硬件 / BLE / 天气共时架构细化。
> **唯一阻塞项**：「§5 数值提案」（`K = 0.8` 与各阶段基础阈值）待批准；批准前不改动任何现有数值。
> **排期已重整**：原 Batch 6/8/9 的骨架已随 `PET_BEHAVIOR_LOGIC.md` Phase 0–4 落地，剩余工作重新切分为三步，见 §7。
>
> **文档定位**：本文档补全 `WORLDVIEW_AND_GROWTH.md` §3「完整生命弧光」的**行为层**。
> §3 解决的是「它长成什么样」（体型、植物形态、解锁内容），本文档解决的是「它在每个阶段**怎么对待你**」。
>
> **数值口径**：本文档所有阈值均为**提案**。批准后须先写入 `docs/BALANCE_SHEET.md` 新增章节，再改代码，最后回写叙事文档（流程见 `BALANCE_SHEET.md` 开头）。
>
> **依赖**：`WORLDVIEW_AND_GROWTH.md`（叙事与禁止清单）、`BALANCE_SHEET.md`（数值唯一来源）、`PRODUCT_VISION_WINDOW_WORLD.md`（窗内世界与行为池）、`BLE_FIRST_INTERACTION_PLAN.md`（BLE 传输与 `deskpal_service` 边界）。

---

## 0. 一句话

> **成长不是「需求变少」，是「三条需求线以不同速度、不同方向、不同抖动幅度变化」。**

现在的实现里，四个阶段的「被关注需求」是**同一条平线**（`main/companion_pet.h:23` 的 `COMPANION_PET_LONELY_SECONDS` 全阶段固定 3.5 小时），阶段差异只体现在体型、植物形态和行为池白名单上。于是玩家感受到的成长是「它变大了」，不是「它长大了」。

---

## 1. 现状核查（本次实际读码）

| 项 | 现状 | 位置 |
|---|---|---|
| 冷落阈值 | 全阶段固定 `3h30m` | `main/companion_pet.h:23` |
| 冷落判定 | `now_epoch - last_interaction_epoch >= 阈值` | `main/companion_pet.c:618-622` |
| 冷落表现 | 全阶段同一个 `BORED` 精灵 + `LONELY_HEART` 徽章 1Hz 闪 | `main/companion_ui.c:1159`、`:1370` |
| 互动回应 | 全阶段一致：按键 → 立刻执行 → 3 秒短语 | `main/companion_ui.c:1501`、`:1664-1666` |
| 阶段差异 | 体型 76/85/93/100%、行为池白名单、植物形态 | `main/companion_ui.c:568-600`、`:853-856` |
| 亲密度 | 0–1000，只升不降，每日上限 30；**仅参与行为评分加项（`bond/50`），不参与任何阈值** | `BALANCE_SHEET.md` §7、`companion_behavior.c:398` |
| `BABY` 物理约束 | 扎根静止陶土花盆（`blit_baby_potted_sprite` 三层分离），**不可漫游、不可贴窗放大** | `main/companion_ui.c` |
| 屏幕字体上限 | 240×240 屏幕仅支持 **5×7 ASCII 点阵字**（单行约 16–18 字符），**不能显示中文长句** | `assets/deskpal/deskpal_font.h` |
| BLE 状态包余量 | `STATUS_JSON` 当前约 312 B，上限 512 B（剩约 200 B 紧凑扩展空间） | `docs/BLE_FIRST_INTERACTION_PLAN.md` P3 |
| 现实天气共时 | 已落地 `weather.c`（`CLEAR / CLOUDY / RAIN / SNOW`），可作为导演权重输入 | `main/weather.c` |

**结论**：亲密度目前已能影响**评分**，但仍未参与**阈值**，因此还不是一条关系；同时所有新行为必须尊重「`BABY` 在盆内」「板端 ASCII 微提示 + Web 中文手账双通道」「BLE 512B 包上限」三个硬约束。

### 1.5 实现对齐核查（读码于提交 `744779d`）

下表把本文档各章与**已落地代码**逐条对齐，避免重复开发已完成的部分。

| 本文档条目 | 代码位置 | 状态 |
|---|---|---|
| 三条需求线（凑窗 / 回窗 / 自处） | `companion_behavior.c:207` `stage_targets()`、`companion_behavior.h:76-78` | ✅ 已完成（效用驱动口径） |
| 阶段基线表（含 `TEEN` 前后半） | `companion_behavior.c:209-237`，切分点 `xp < 385` | ✅ 已完成 |
| 阶段方差（`mood_noise` 随机游走） | `companion_behavior.c:313-314` | ✅ 已完成 |
| 8 槽微记忆环 | `companion_behavior.h:103`、`behavior_store.c` | ✅ 已完成（NVS `deskpal_beh/blob`） |
| 记忆偏置行为选择 | `companion_behavior.c:388-451` | ✅ 已完成 |
| `GOLDEN` 反向照顾三件事 | `companion_behavior.c:110,600`；测试 `test_companion_behavior.c:252` | ✅ 已完成 |
| 串口 `behavior` 实机诊断 | `app_main.c:268-304` | ✅ 已完成 |
| **亲密度 → 凑窗阈值乘数** | `companion_pet_proximity_threshold_seconds()`；`K = COMPANION_PET_BOND_THRESHOLD_K`（80） | ✅ 已完成（6-R） |
| **串口 `mood` 曲线打印** | `app_main.c` `print_mood_status()`：三线 + 阈值 + 已过时长 + salience | ✅ 已完成（6-R） |
| **导演（预算 / 相位 / 兜底 / 适应 / 新手保护）** | `companion_director.c` `companion_director_tick()` | ✅ 已完成（7） |
| **8 条事件池** | `companion_director_event_t` 1–8，`behavior_event_label` + `director_event_label` 渲染 | ✅ 已完成（7） |
| **互动回应节律（阶段化）** | `companion_ui.c` `pet_action_label()` 按阶段选 `DEW DROP!`/`YUM!`/`FINE..YUM!`/`COZY!` | ✅ 已完成（7） |
| **`STATUS_JSON` 的 `mood` 对象 + Web 手账** | `ble_transport.c` 新增 `mood{p,s,a,ev,mk,md,dy,ph}`；`provisioning.c` `journalReason()` | ✅ 已完成（8-R） |

---

## 2. 文献依据

调研范围：依恋理论（Bowlby / Ainsworth）、Mahler 分离-个体化、Blos 青春期第二次分离-个体化、虚拟宠物实证研究（Turkle 2007、O'Rourke 1998、Lawson & Chesney 2007、Tost et al. 2024）、以及游戏系统的两个工程范式（Valve 的 AI Director、RimWorld 的故事导演）。

标注：**〔正文〕** = 读了全文；**〔摘要〕** = 只读了摘要与检索片段。

| # | 文献结论 | 出处 | 对本项目的裁决 |
|---|---|---|---|
| L1 | 依恋不是「一个需求」，是三种功能：**趋近**（proximity seeking）、**安全港**（safe haven，受惊时回来）、**安全基地**（secure base，有你在才敢去探索）。原文：人要先有 felt security，"before they can engage in and benefit from other important life tasks such as exploring, playing" | Simpson et al.《Major Principles of Attachment Theory》〔摘要〕 | **推翻单一 `lonely` 阈值**，改为三条独立通道 |
| L2 | Mahler 四相：分化 → 实践期（"occasionally returns to the caregiver for reassurance, encouragement and re-fueling"）→ 和解期（自主的矛盾，发脾气、情绪低落、愤怒）→ 客体恒常（约 36 个月，稳定的内部表征**能在母亲不在场时安慰孩子**） | Lapsley & Stey《Separation-Individuation》〔正文〕 | 实践期 = 我们的 `CHILD`；和解期 = `TEEN`；客体恒常 = **亲密度该有的机制作用** |
| L3 | Blos：青春期是**第二次**分离-个体化，要放弃的是「幼稚依赖」，**不是关系本身**。健康终点是 "autonomous selfhood in the context of ongoing relational commitments" | 同上；McElhaney et al.《Attachment and Autonomy During Adolescence》〔摘要〕 | **叛逆 ≠ 断联**。按键永远有效，变的只能是回应方式 |
| L4 | 分化好的家庭 "flexibly balance the need for individuation with **renegotiated boundaries** and stage-appropriate degrees of connectedness"；把个体化当背叛的是分化差的家庭 | Lapsley & Stey〔正文〕 | 每个阶段是**一次边界重谈**，不是一次能力解锁 |
| L5 | Tamagotchi 的实证生命周期是 欲望 → 购买 → 兴奋 → 上瘾 → 情感依恋 → **厌烦 → 脱离** | O'Rourke《Caring about virtual pets》〔摘要〕 | 厌倦来自「内容看完了」。解法只能是**组合空间**，不是堆素材 |
| L6 | 「irritating qualities」（刻意的不顺从）可以 "disrupt patterns of behavior and thought, support perspective change" | Tost et al.《Caring for a companion as a form of self-care》〔摘要〕 | 叛逆有设计正当性，但必须是**可预期、不伤害、有理由**的摩擦 |
| L7 | AI Director 的核心是 **Structured Unpredictability**：在运行时用「刻意设计的随机约束」从一堆可能性里选；"Low probability + High drama = Memorable"；并明确警告——设计师总想让玩家每次都看到全部内容，**要抵抗这个诱惑** | Booth《The AI Systems of Left 4 Dead》〔摘要〕 | 随机事件不是卡池，是**约束 + 采样**；且要接受「大部分事件这次不会发生」 |
| L8 | RimWorld 三个 storyteller 共用**同一个事件池**，区别只在**何时**和**多大**。Cassandra 10.6 天周期（4.6 天 on / 6.0 天 off）；Randy 无周期，均值 1.35 天，但**13 天没大事则下一次强制是大事**。导演对好事和坏事**一样愿意花点数**——这是它读起来像故事生成器而非难度斜坡的原因 | 《The AI Storyteller (Event Director)》〔正文〕 | 抄三件：**周期 on/off**、**兜底强制**、**好事坏事同池** |
| L9 | 同一套点数还受 **AdaptDays** 调节：做得好就涨，被打倒就掉；且**前 30 天锁死**（新手保护） | 同上〔正文〕 | 抄「适应项 + 新手保护」 |
| L10 | Apophenia：玩家「extract more story meaning from a game event than is really represented in the mechanics」。Sylvester 给角色做精神崩溃时随机挑一条心情当理由——"just two lines of code choosing a random thought creates a reason, a connection" | Wiltshire《How RimWorld Generates Great Stories》〔正文〕 | 我们的屏幕没有文字，**「理由」必须由系统生成**，否则高方差读起来像 bug |
| L11 | 系统要避免过度规划：先做简单版本再迭代 | Lehner《Systems-based game design in Dwarf Fortress》〔摘要〕 | 分三批落地，每批可独立验证、可回滚 |

**一句话总结**：文献给的答案是「**多维度 + 不同向 + 带抖动 + 有导演 + 有理由**」，而不是「更多事件」。

---

## 3. 设计主体

### 3.1 三条需求线（替代单一 `lonely`）

> **实现状态：✅ 已落地**（`companion_behavior.c:207` `stage_targets()`，字段 `approach` / `return_home` / `autonomy`）。
> **口径差异**：代码是「效用驱动 0–100 + 每秒向目标移动 1 点」，不是阈值触发；阈值乘数见 §3.3（仍未实现）。

用世界观语言命名，避免工程词进屏幕：

| 线 | 心理学原型 | 世界观解释 | 屏幕可观察表现（复用现有 49 张精灵） |
|---|---|---|---|
| **凑窗** | proximity seeking | 它想凑近看看你 | `CHILD+`：`VIG_WINDOW_GAZE` 贴窗放大；`BABY`：花盆内仰头张望（`BABY_CURIOUS`）+ 轻快摇晃 + 冒 `?`/爱心 |
| **回窗** | safe haven | 它遇到点事，第一反应是回到你这边 | `CHILD+`：从侧边**加速奔向**中央停在玻璃前；`BABY`：盆内小幅抖动 + 抬头找你 |
| **自处** | secure base | 它敢自己在窗里待着，不粘着玻璃 | `CHILD+`：在窗内两侧慢溜达、停在边缘面朝窗外（`WALK_LEFT/RIGHT` 定格）、打盹；`BABY`：盆内安稳慢呼吸 |

> 这三条线**同时存在**，不是阶段解锁。变化的是它们的**高低、抖动与物理表达方式**（严格保持 `BABY` 不离开花盆）。

### 3.2 阶段不是「均值不同」，是「均值 + 方差」不同

这是本次设计最关键的一条：**只调均值，青春期做不出来。**同时为避免 `TEEN`（第 3–12 天，持续 7–9 天）整段过于别扭，在**不修改 `BALANCE_SHEET.md` 阶段门槛**的前提下，按 `TEEN` 阶段内 XP 进度自然分为前半/后半两段：

| 阶段 | 凑窗 均值 | 凑窗 抖动 | 回窗 | 自处 | 玩家读到的手感 |
|---|---|---|---|---|---|
| **BABY** 嫩芽期 | 极高 | 低 | 高 | 无 | 稳定黏人，在花盆里一会儿看不见你就仰头晃芽找你 |
| **CHILD** 抽叶期 | 高 | 中 | 高 | 中 | 刚滚出花盆，你专注时自己小步探索，回来立刻要抱 |
| **TEEN 前半**（破茧试探） | **低** | **高** | **最高** | 高 | 平时停在窗边面朝外，偶尔突然冲过来看一眼又溜回侧边；受惊/难受时第一个找你 |
| **TEEN 后半**（边界磨合） | 中低 | 中 | 高 | 高 | 抖动收窄，开始出现“嘴硬心软”的默契，丝滑过渡到 `ADULT` |
| **ADULT** 盛放期 | 低 | 低 | 中 | 高 | 各过各的，但都在；叠加 4 性格专属节律 |
| **GOLDEN** 流金期 | 极低 | 低 | 中 | 高 | 关系反转，开始温柔地反过来照看你（见 §3.7） |

依据：和解期的核心是**矛盾情感**（L2），青春期重演和解期（L3）。矛盾情感的数学表达就是「低均值 + 高方差」，不是「低均值」；拆成前后半后，玩家既能体验到鲜明的青春期弧光，又不会连续 9 天觉得它一直冷冰冰。

**这条同时解决了「叛逆像故障」的问题**：只要每次忽冷忽热都有一条真实记忆当理由（§3.4），高方差就读作「它在闹别扭」，而不是「代码有 bug」。

### 3.2.1 互动回应节律（呼应 L3：按键永远有效，变的是回应方式）

> **实现状态：🟡 文案已实现，位移编排未做**。`pet_action_label()` 已按阶段给出不同台词
> （`DEW DROP!` / `YUM!` / `FINE..YUM!` / `COZY!`）；`TEEN` 的 0.6 秒傲娇停顿与 `ADULT` 性格化行走速度属位移编排，仍未实现。

除了待机自主行为，守窗人发起 `feed / play / clean / medicine` 时的**表现层节律**也随阶段分化（数值依然 0ms 立即落盘、窗台物件 0ms 立刻落台，绝不产生卡顿或失联感）：

| 阶段 | 发起照护后的屏幕回应节律 | 屏幕微短语示例（ASCII） |
|---|---|---|
| **BABY** | 盆内立刻开心摇晃 + 嫩芽冒星光（不离盆） | `DEW DROP!` / `WIGGLE!` |
| **CHILD** | 兴冲冲立刻蹦向右侧果碗/小球（笨拙热情） | `YUM!` / `PLAY!` |
| **TEEN** | **0.6 秒傲娇停顿**（歪头看一眼窗台物件 → 装作顺路走过去吃/拨弄） | `OH, THANKS` / `FINE..YUM!` |
| **ADULT / GOLDEN** | 从容走向物件并按性格微调速度（干饭橘快步、学霸橘慢悠悠、粘人橘附带爱心） | `YUM!` / `COZY!` |

### 3.3 亲密度 = 内部表征的强度（object constancy）

> **实现状态：✅ 乘数已实现（6-R）；🟡 分阶段基础阈值表仍待批准**。
> `companion_pet_proximity_threshold_seconds()` 实现 `阶段基础阈值 × (1 + bond/BOND_MAX × K)`，整数运算、无 libm；
> `K = COMPANION_PET_BOND_THRESHOLD_K = 80`（即 0.8）。`is_lonely()` 与新增的
> `companion_pet_approach_salience()` 均以该阈值为准。
>
> **刻意未做的一步**：`stage_base_threshold_seconds()` 目前四阶段统一返回当前已上线的 `3.5h`。
> §3.3 的分阶段表（1.5/2.5/4.0/4.5/6.0h）是**未批准的产品数值**，且按治理流程要一次性替换
> `BALANCE_SHEET.md` §7 的那一行；在批准前不擅自引入。因此对初始宠物（bond=0）乘数为 ×1.00，
> 打开本机制**不改变现有行为**，回滚只需把 `K` 定义为 0。

给亲密度第一个机制作用，且**只加一个乘数，不动任何现有数值**：

```
凑窗阈值(小时) = 阶段基础阈值 × (1 + bond / 1000 × K)
```

| 阶段 | 基础阈值（提案） | bond=0 | bond=1000 |
|---|---:|---:|---:|
| BABY | 1.5 h | 1.5 h | 2.7 h |
| CHILD | 2.5 h | 2.5 h | 4.5 h |
| TEEN | 4.0 h | 4.0 h | 7.2 h |
| ADULT | 4.5 h | 4.5 h | 8.1 h |
| GOLDEN | 6.0 h | 6.0 h | 10.8 h |

（`K = 0.8`，待定）

**为什么这个公式自洽**：亲密度每日上限 30，所以早期 bond 天然很低——BABY 阶段乘数几乎不起作用；越往后 bond 越高，乘数越大。也就是说「容忍缺席的能力随时间增长」这件事**不需要额外设计，公式自带**。这正是客体恒常的定义（L2）。

**为什么它不破坏现有平衡**：它是乘在**阈值**上，不是加在**分数**上。每日 30 点上限、GOLDEN 的 1000 门槛、只升不降，全部不动。

### 3.4 微记忆 = 理由生成器（双通道叙事）

> **实现状态：🟡 部分落地**。8 槽环 + NVS 持久化已完成（`companion_behavior.h:103`、`behavior_store.c`，命名空间 `deskpal_beh` / key `blob`）；
> 记忆种类为 `FEED/PLAY/CLEAN/MEDICINE/FOCUS_DONE/REUNION/LEVEL_UP/SICK/CURED/RAIN/SNOW`。
> **双通道现已全部打通**：板端 ASCII 短句 + `STATUS_JSON` 的 `mood` 对象，网页 `journalReason()` 用
> `ev`/`mk`/`md` 拼出引用真实事件与真实记忆的中文手账句。

接上 `WORLDVIEW_AND_GROWTH.md` §2.6 的「双向微记忆」，扩成一个小型环形缓冲：

```c
typedef enum {
    MEM_NONE = 0,
    MEM_LATE_FOCUS,       // 昨晚 22:00 后陪你专注
    MEM_GOAL_MET,         // 完成今日专注目标
    MEM_REUNION,          // 久别重逢（>=8h 后互动）
    MEM_WEATHER_TOGETHER, // 一起经历过雨天或雪天
    MEM_CARE_FEED,        // 你放了暖光果粒 / 滴暖光露
    MEM_CARE_PLAY,        // 你陪它玩球 / 轻逗嫩芽
    MEM_CARE_CLEAN,       // 你帮它擦亮窗台 / 花盆
    MEM_STAGE_EVOLVE,     // 破土/抽叶/含苞/盛放里程碑
} micro_memory_kind_t;

struct micro_memory {
    uint8_t  kind;     // micro_memory_kind_t
    uint16_t day;      // 相遇第几天（age_days）
    uint8_t  weight;   // 强度 1..10
};  // 8 条，32 字节
```

**双通道表达（适配 5×7 ASCII 屏幕 + BLE Web 手账）**：
1. **板端 240×240 屏幕（一瞥即懂）**：事件触发时播放对应位移/姿态，并在 3 秒短句区显示简短温暖的 ASCII 微提示（≤14 字符，不塞中文）。
2. **Web「时光橘小屋」手账（完整理由）**：BLE `STATUS_JSON` 新增约 40–50 字节紧凑字段：
   ```json
   "mood":{"p":72,"s":20,"a":80,"ev":7,"mk":1,"md":1}
   ```
   （`p/s/a` = 凑窗/回窗/自处，`ev` = 当日事件 ID，`mk` = 抽中的记忆 `kind`，`md` = 距今天数）。前端 JS 据此拼出有真实依据的中文手账句，例如：
   - `ev=梦见你了 + mk=MEM_LATE_FOCUS + md=1` → *“昨晚陪你在台灯下专注到挺晚，刚才打盹时又梦见你啦。”*
   - `ev=今天有点没精神 + mk=MEM_WEATHER_TOGETHER + md=0` → *“外面下着细雨有点犯困，窝在窗边发会儿呆就好。”*

Sylvester 的原话是「两行代码创造理由」（L10）。我们照抄，但**理由必须来自真实发生过的玩家行为与天气记忆**——否则就是编的，玩家能闻出来。

### 3.5 导演（节奏引擎 + 天气共时加权）

> **实现状态：✅ 已落地**（`main/companion_director.c/h`，主机测试 `tools/test_companion_director.c`）。
> `companion_director_tick()` 实现每日预算、`S→A→C→C` 相位周期、3 天兜底、`adapt` 与新手保护；
> 天气已作为采样权重（雨 ×3 雷/水花、雪 ×2 梦见/没精神、晴 ×2 蝴蝶/落叶）。
> 事件只扰动三条需求线，**不改任何属性数值**；`enabled = false` 可一键关闭事件池。

不写事件卡池，写四个参数：

| 参数 | 含义 | 提案值 |
|---|---|---|
| `drama_budget` | 今天这只橘子有多少「戏」 | BABY 0 / CHILD 30 / TEEN 60 / ADULT 50 / GOLDEN 40 |
| `phase` | `calm`（平静日）/ `stirring`（有事的日子）/ `after`（余韵） | on/off 交替 |
| `fallback` | 兜底：连续 N 天 `calm` → 强制 `stirring` | 3 天（L8 的 13 天规则按比例缩短） |
| `adapt` | 适应：连续 3 天照护好 → +1（上限 +3）；连续 3 天被忽略 → −1（下限 −1） | 只调**事件频率**，不扣任何数值 |

**现实天气共时联动**：导演采样候选池时，直接读取 `state->weather`（已由 `weather.c` 提供）做轻量权重调制：
- `WEATHER_RAIN`：提升「雷声惊醒 / 打翻水碗（水洼）」权重 ×3；
- `WEATHER_SNOW`：提升「梦见你了 / 窗边发呆」权重 ×2；
- `WEATHER_CLEAR`：提升「窗外蝴蝶 / 捡到落叶」权重 ×2。

**关键约束**：同一个池子既出好事也出坏事（L8）。`adapt` 下降只让橘子**安静下来**，不制造任何损失——这是与 RimWorld 的根本分歧，也是 `Zero Guilt` 的要求。

**事件 = 一次状态扰动，不是一张卡**：

```
事件 = { 改一个内部变量, 挑一条记忆当理由, 专属姿态 + ASCII 微提示, Web 手账完整理由 }
```

不新增精灵、不新增素材。候选池（8 条，全部不违反禁止清单，且每条绑定可区分的屏幕微提示与姿态）：

| # | 事件 | 扰动 | 屏幕 ASCII 短语 & 姿态 | 可解决动作 | 不解决会怎样 |
|---|---|---|---|---|---|
| 1 | 窗外飞过一只蝴蝶 | 凑窗 ↑ | `BUTTERFLY!` · 左右小跳追望 | 任意互动 | 余韵：自己趴在窗边 |
| 2 | 打翻了小水碗 | 清洁 −（微降） | `SPLASH!` · 原地晃身 + 小水花 | 擦窗台（`clean`） | 窗台短暂留水渍，仅视觉 |
| 3 | 半夜被雷声惊醒 | 回窗 ↑ | `THUNDER?` · 加速奔向中央（`BABY` 盆内抖一下） | 任意互动安抚 | 余韵：慢慢睡回去 |
| 4 | 捡到一片好看的落叶 | 凑窗 ↑ | `LEAF GIFT` · 贴近玻璃展示 | 任意互动 | 窗台多一枚临时落叶，次日消失 |
| 5 | 今天有点没精神 | 心情 −（微降） | `SLEEPY DAY` · 慢速打哈欠 | 陪玩（`play`） | 余韵：安静一天 |
| 6 | 突然很想玩 | 陪玩需求 ↑ | `PLAY TIME?` · 原地连跳 + 音符 | `play` | 余韵：自己拨弄小球 |
| 7 | 梦见你了 | 凑窗 ↑ 强脉冲 | `DREAMT OF U` · 贴窗凝视 + 爱心 | 无（纯好事） | — |
| 8 | 把窗台的花挪了位置 | 无（纯性格） | `TIDYING UP` · 走到左窗角停顿 | 无 | — |

> 注意：以上**没有一条是惩罚**。最“坏”的两条（打翻水碗、没精神）都是**已存在机制的自然来源**，且都有明确解法。不解决也不恶化——只进入余韵。

### 3.6 屏幕可观察性（严格对齐现有 49 张精灵）

240×240、无中文长句、`Glanceable & Calm`。三条线必须在**一眼之内**可区分，且**不依赖不存在的“背对精灵”**：

| 要表达 | 现有精灵编排 | 需要新增的代码逻辑 |
|---|---|---|
| `BABY` 凑窗高 | `BABY_CURIOUS` + 盆内轻快摇晃 + `?`/爱心 | 无（复用 `blit_baby_potted_sprite`） |
| `CHILD+` 凑窗高 | `VIG_WINDOW_GAZE`（116% 贴窗凝视） | 无 |
| `CHILD+` 凑窗低 + 自处高 | `WALK_LEFT/RIGHT` 走到画面左右边缘停住面朝窗外 + 慢速 `YAWN` | 约 15 行（边缘停顿态） |
| `CHILD+` 回窗高 | `WALK_LEFT/RIGHT` → 中央 `GAZE` | **「从侧边加速奔向中央」的缓动位移曲线（约 35 行）** |
| `TEEN` 高抖动 | 侧边面朝外停顿 → 奔向中央偷看 1.5s → 转身溜回侧边 | 约 25 行（三段式序列） |

**整套表现层只需新增约 75 行位移编排代码，零新精灵素材。**

### 3.7 `GOLDEN` 流金期「反向照顾」规格（终局防厌倦）

> **实现状态：✅ 已落地**（`companion_behavior.c:110`、`:600`；测试 `test_companion_behavior.c:252`）。
> 事件枚举为 `REST_SOON` / `FOR_YOU` / `WELCOME_HOME`。

进入流金期（`age >= 30d` 或 `bond >= 1000`）后，关系从“你照顾它”自然升华为“它替你守着这扇窗”。所有触发严格遵守 Zero Guilt（不弹窗、不红点、不说教）：

1. **深夜守候**：23:00 之后你仍在 `FOCUS` 或刚结束专注时，它悄悄靠近玻璃并亮起柔和暖光，轻显 `REST SOON`（不强制切入待机）。
2. **专注回礼**：完成一轮专注后偶发（25% 概率）在右窗台留下一片小花/落叶并轻显 `FOR YOU!`。
3. **久别重逢反转**：即使超过阈值很久没互动，`GOLDEN` 也不再进入 `lonely` 求关注，等你回来时安静亮起 `WELCOME HOME` + 柔和金光。

---

## 4. 禁止清单自检（`WORLDVIEW_AND_GROWTH.md` §6.3 逐条）

| 禁止项 | 本方案是否触碰 | 说明 |
|---|---|---|
| 推送通知 / 红点 / 催促打卡 | ❌ 不触碰 | 无任何通知 |
| 断签 / 掉级 / 永久失去 | ❌ 不触碰 | `adapt` 只降事件频率，不掉任何数值 |
| 死亡 / 消失 / 哭泣不止 | ❌ 不触碰 | 事件池无负面动画 |
| 社交排行 | ❌ 不触碰 | 无 |
| 付费解锁 | ❌ 不触碰 | 无 |
| 持续联网 | ❌ 不触碰 | 纯本地 |

**§9 决策自检三问**：

1. **对应哪条原则？** → `Zero Guilt`（无惩罚、无催促）+ `Synchronicity`（它的情绪跟着真实时辰和你的作息走）。
2. **世界观里是什么？** → 落在 §2.5 法则 1「微光守恒」（你的专注是它唯一的口粮）与 §2.4「守窗人」三层关系：从「观察 → 邀请式互动 → 双向奔赴」，本方案是把第 3 层做实。
3. **会不会制造焦虑？** → 不会。三条线只影响**它主动靠近你的方式**，不影响任何数值产出；不互动不会让它变差，只会让它安静。

---

## 5. 数值提案（待批准，尚未写入 BALANCE_SHEET）

批准后，作为 `BALANCE_SHEET.md` **新增 §10「需求三线与节奏引擎」**：

| 项目 | 提案 |
|---|---|
| 凑窗基础阈值 | BABY 1.5h / CHILD 2.5h / TEEN 4.0h / ADULT 4.5h / GOLDEN 6.0h |
| 亲密度乘数 | `× (1 + bond/1000 × 0.8)` |
| 回窗触发 | 事件发生后 10 分钟内未获互动 → 回窗线拉满，表现持续至互动 |
| 自处触发 | 专注进行中且未生病 → 自处线拉满 |
| 戏剧预算 | BABY 0 / CHILD 30 / TEEN 60 / ADULT 50 / GOLDEN 40（每日重置） |
| on/off 周期 | `stirring` 1–2 天 / `calm` 2–3 天 |
| 兜底 | 连续 3 天 `calm` → 强制 `stirring` |
| 适应 | 连续 3 天照护好 → `adapt` +1（≤+3）；连续 3 天无互动 → `adapt` −1（≥−1） |
| 微记忆容量 | 8 条环形，保留最近 7 天 |
| 新手保护 | 相遇前 3 天 `adapt` 锁死为 0，事件池只出好事 |

> 现有 §7「冷落求关注：白天清醒连续 3.5 小时」将被本条取代，`WORLDVIEW_AND_GROWTH.md` §2.3 翻译表中那一行同步改写为「连续 N 小时未互动，N 随阶段与亲密度变化」。

---

## 6. 实现代价（估算）

| 项 | 估算 | 依据 |
|---|---|---|
| RAM | ≈ 48 B | 3×uint8 三线 + 4×uint8 导演 + 8×4B 微记忆 |
| NVS | 新增 1 个 blob ≈ 56 B | 新 key（`mood_blob`），**不动现有 schema** |
| BLE 状态包 | +40 ~ 50 B | 当前 `STATUS_JSON` 312 B → 约 360 B（远低于 512 B 上限） |
| Flash | +6 ~ 9 KB | 当前余量 285,472 B（18.15%） |
| 代码 | ≈ 380 行 | 新增 `main/companion_mood.c/h`（纯逻辑可主机单测），`main/companion_ui.c` 加 ≈ 75 行，`deskpal_service.c` 透传 |
| 任务 | 0 个新增 | 复用 `service_task` 的 50ms tick |
| NVS 写入 | 不变 | 微记忆只在事件发生时写，≤ 2 次/天 |

---

## 7. 分批落地

### 7.1 已完成，不再排期

`PET_BEHAVIOR_LOGIC.md` 的 Phase 0–4 已交付本文档原 Batch 6 / 8 / 9 的**逻辑骨架**：

- 三条需求线 + 阶段基线 + `TEEN` 按 XP 前后半切分 → 原 Batch 6 主体
- 8 槽微记忆环 + NVS 持久化 + 记忆偏置 → 原 Batch 8 的板端部分
- `GOLDEN` 反向照顾三件事 → 原 Batch 9 全部
- 串口 `behavior` 实机诊断

**这些无需重做**。下表只列剩余工作。

### 7.2 剩余三步

| 步 | 内容 | 触及文件 | 验证方式 | 阻塞 |
|---|---|---|---|---|
| ~~**6-R** 阈值乘数~~ | ✅ **已完成**：`companion_pet_proximity_threshold_seconds()` + salience + 串口 `mood` | `companion_pet.c/h`、`companion_serial.c/h`、`app_main.c`、`test_companion_pet.c` | `test_bond_raises_proximity_threshold()`：bond 0/500/1000、salience 线性与饱和、bond 越界钳制 | 仅「分阶段基础阈值表」仍待 §5 批准 |
| ~~**7** 导演 + 事件池~~ | ✅ **已完成**：`companion_director.c/h`（预算 / `S→A→C→C` 相位 / 3 天兜底 / `adapt` / 新手保护）+ 8 事件 + 天气加权 + 阶段化回应台词 | `companion_director.c/h`、`companion_behavior.c/h`、`companion_ui.c`、`app_main.c`、`test_companion_director.c` | `test_companion_director.c` 11 项；串口 `event <1-8>` 逐条实机验收；`director.enabled=false` 一键关闭 | 无 |
| ~~**8-R** Web 手账~~ | ✅ **已完成**：BLE `mood{p,s,a,ev,mk,md,dy,ph}` + 网页 `journalReason()` 中文理由 | `ble_transport.c`、`provisioning.c` | `journalReason()` 用例验证：事件+记忆拼接、仅事件、仅记忆、空数据；包体 < 500 B 告警 | 无 |

**顺序理由**（L11）：6-R 是纯逻辑、成本最低、有主机测试兜底，先做；7 是最贵也最容易做错的一步（上屏幕），必须逐条实机验收；8-R 的文案依赖 7 的事件 ID，最后接。

### 7.3 本次之后仍未做的三件事

按 6-R → 7 → 8-R 的顺序已全部落地。**明确未做**、需要单独开工的只剩下面三项：

| # | 未做项 | 原因 |
|---|---|---|
| 1 | **§3.3 的分阶段基础阈值表**（BABY 1.5h / CHILD 2.5h / TEEN 4.0h / ADULT 4.5h / GOLDEN 6.0h） | 属未批准的产品数值，且需一次性替换 `BALANCE_SHEET.md` §7 那一行。代码里 `stage_base_threshold_seconds()` 已留好唯一改动点，四阶段目前统一返回 3.5h |
| 2 | **§3.2.1 的位移编排**（`TEEN` 0.6 秒傲娇停顿、`ADULT` 性格化行走速度） | 属 §3.6 的屏幕编排工作，约 75 行，需实机看手感；本次只做了台词分化 |
| 3 | **§3.6 的三条线位移表达**（侧边停留、加速奔向中央、贴窗放大序列） | 同上，必须实机验收，不能只靠代码判断 |

阈值表与位移编排**按 `BALANCE_SHEET.md` 的治理流程**需要先批准数值 / 实机确认，故未擅自动工。

---

## 8. 风险与待决

| # | 风险 / 待决 | 影响 | v0.3 处置 / 待拍板 |
|---|---|---|---|
| 1 | `TEEN` 持续 7–9 天太长（`BALANCE_SHEET` §5） | 一周的「别扭」可能被读成坏了 | **已解**：内部按 XP 切为前半（试探）/ 后半（磨合），不改阶段门槛 |
| 2 | 高方差读起来像 bug | 玩家以为是故障而不是性格 | 靠微记忆的 Web 中文「理由」+ 屏幕清晰微提示兜住；6-R 先在串口验曲线，7 再上屏幕 |
| 3 | `GOLDEN` 要不要反向照顾 | 终局体验分水岭 | **已完成**：§3.7 随 Phase 4 落地（`companion_behavior.c:110,600`，测试 `:252`） |
| 4 | 无中文屏幕的表达上限 | 三条线与理由在屏幕上说不清 | **已解**：拆为「板端 ASCII 微提示 + 姿态」与「Web BLE 中文理由手账」双通道 |
| 5 | 与现有 `lonely` 的兼容 | 旧代码路径与测试 | 保留 `lonely` 作为「凑窗线超阈值」的聚合信号，不删现有接口 |
| 6 | 8 个事件在 240×240 上雷同 | 视觉区分度不足 | **已解**：§3.5 为每条事件绑定独立 ASCII 微提示 + 差异化位移/姿态 |
| 7 | **唯一待拍板项**：`BALANCE_SHEET.md` §10 的提案数值（尤其是 `K = 0.8` 与各阶段基础阈值） | 只阻塞 6-R；7 / 8-R 可先行 | 审阅 §5 提案表确认后，按规范先写入 `BALANCE_SHEET.md` 再开工；`K` 先以 `#define` 落地，便于一行回滚 |

---

## 9. 给评估的检查清单

**开发看这四条**：
1. 是否全部走 `deskpal_service_*`，有没有绕开 `s_lock`（`main/companion_model.c:13`）
2. 是否新增任务（不应新增）、是否新增 NVS key 导致 schema 迁移（不应）
3. 串口 `status` 是否仍能打印（Batch 1 要求的堆字段不冲突）
4. 关掉导演后，行为是否退回当前版本（可回滚性）

**评审看这三条**：
1. 事件池逐条对照 §6.3 禁止清单（本文档 §4 已自查，需二次确认）
2. 高方差是否有对应的「理由」路径，无理由的随机不得上线
3. 三条线在屏幕上的表现是否可区分（需实机看，不能只看代码）

---

## 10. 本文档不改动的东西

- 不改 `BALANCE_SHEET.md` 任何现有数值
- 不改 `WORLDVIEW_AND_GROWTH.md` §3 的阶段门槛与植物形态
- 不改 `PRODUCT_VISION_WINDOW_WORLD.md` 的窗内世界规格
- 不改 NVS schema
- 不新增精灵素材（素材归 owner）
