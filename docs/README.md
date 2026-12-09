# DeskPal 文档索引

> 当前代码以 **BLE-first + 自主行为层 Phase 0–4** 为准。  
> 本页只做导航；数值、行为、验证分别以对应 canonical 文档为唯一来源。

## 1. 当前文档（Canonical）

| 文档 | 作用 | 唯一口径 |
|---|---|---|
| [`WORLDVIEW_AND_GROWTH.md`](WORLDVIEW_AND_GROWTH.md) | 产品灵魂、世界观、四条法则、阶段叙事、禁止清单 | 叙事与原则 |
| [`BALANCE_SHEET.md`](BALANCE_SHEET.md) | 代谢、疾病、奖励、冷却、阶段、性格、需求线、导演数值 | **所有数值** |
| [`PET_BEHAVIOR_LOGIC.md`](PET_BEHAVIOR_LOGIC.md) | 行为层架构、需求线、行为选择、冷却、微记忆、GOLDEN 反向照顾 | **行为决策** |
| [`VALIDATION.md`](VALIDATION.md) | 主机测试、构建、实机验证、已知限制 | 验证记录 |
| [`HARDWARE.md`](HARDWARE.md) | 硬件清单、接线、屏幕、供电 | 硬件 |

## 2. 当前架构速览

```text
BLE / 串口
   │
   ▼
deskpal_service ── companion_model ── companion_pet / timer / progress
   │                    │
   │                    ├─ companion_behavior（需求线 + 行为选择）
   │                    ├─ companion_director（每日事件导演）
   │                    └─ behavior_store（NVS 微记忆）
   ▼
companion_ui（语义意图 → 现有精灵/动作）
```

- HTTPS 只保留 `GET /` 静态页与 OTA；不再有 `/api/status`、`/api/pet/*` 等数据接口。
- BLE 服务 `01435653-0045-4c42-006c-61506b736544`，设备名 `DeskPal`。
- 数值变更顺序：`BALANCE_SHEET` → 代码/测试 → 叙事与行为文档。

## 3. 历史归档（不再作为实现依据）

以下文档保留设计演进记录，已移到 [`archive/`](archive/)：

| 文档 | 原因 |
|---|---|
| [`archive/DESIGN_COMPANION_MODE_v1.md`](archive/DESIGN_COMPANION_MODE_v1.md) | v1.0 设计稿，含已删除的 HTTPS API、旧喂食/饥饿规则 |
| [`archive/BLE_FIRST_INTERACTION_PLAN.md`](archive/BLE_FIRST_INTERACTION_PLAN.md) | BLE 迁移规划；迁移已完成，当前接口见 README |
| [`archive/GROWTH_COMPLEXITY_PLAN_v0.3.md`](archive/GROWTH_COMPLEXITY_PLAN_v0.3.md) | 需求线/导演设计草案；数值已收敛到 `BALANCE_SHEET` §10，行为已落地到 `PET_BEHAVIOR_LOGIC` |
| [`archive/PRODUCT_VISION_WINDOW_WORLD_Batch4.md`](archive/PRODUCT_VISION_WINDOW_WORLD_Batch4.md) | 窗内世界视觉/交互 backlog；当前不以 UI 设计为主线 |

## 4. 素材与验证证据

- `assets/deskpal/pet-v2/`：源 PNG、动作帧、预览、制作规范
- `assets/deskpal/spiffs_image/deskpal.pak`：打包后的运行时素材
- `docs/proofs/`：美术/阶段验收截图与 SHA256
- `docs/hardware/`：硬件选型与洞洞板图片

## 5. 文档维护规则

1. 改数值：先改 `BALANCE_SHEET.md`，再改代码/测试，最后同步叙事与行为文档。
2. 改行为：先改 `PET_BEHAVIOR_LOGIC.md` 的决策规则，再改 `companion_behavior` / `companion_director`。
3. 新增历史设计稿：放进 `docs/archive/`，不要混入 canonical 目录。
4. 验证记录只写已实际执行的结果；未复验的内容明确标注。
