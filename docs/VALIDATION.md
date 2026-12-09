# Desktop Companion 验证记录

验证日期：2026-12-09  
环境：ESP-IDF v5.5.4 / ESP32-S3 / USB Serial-JTAG `/dev/cu.usbmodem1401`

## 1. 当前范围

当前固件是 **BLE-first** 架构：

- 交互与状态读取走 BLE GATT；HTTPS 仅保留 `GET /` 静态页与 OTA
- 宠物 v2 数值、四阶段成长、照护、冷却、库存、NVS 持久化
- 每日晨露、软饥饿（饥饿不致病、不扣健康）
- 专注模式使用当前成长阶段身体，支持主动结束
- 自主行为层 Phase 0–4：需求线、效用选择、冷却、天气观察、安全回窗、微记忆、GOLDEN 反向照顾
- 窗外事件导演与 bond-scaled proximity（最新 main，已过主机测试与构建，硬件待复验）

### 导演节奏实测（主机模拟，`tools/director_sim.c`）

30 天模拟（ADULT，预算 50）：**8 条事件 / 30 天 = 26.7%**，相位天数 `calm=14 / stirring=8 / after=8`。
200 天 × 3 个种子：**50 / 200 = 25.0%**（每个种子都精确 25.0%），8 条事件全部出现过。
每 4 天一条事件是 `STIRRING(1) → AFTER(1) → CALM(2)` 的必然结果；30 天样本里少数事件未出现属抽样+天气偏好，非权重缺陷。
回归门：`test_event_cadence()` 对 5 个种子断言 40 天精确 10 条。

## 2. 主机测试

命令：

```bash
bash tools/run_tests.sh
```

实测输出：

```text
deskpal_sprites.c is up to date
companion timer tests passed
companion pet tests passed
companion feed sprite tests passed
companion behavior tests passed
companion director tests passed
deskpal pak sha256 1beb9f88e5135293355311bb05b10762eb8b7ff6c8e1ac7103cfb218fa85243c
deskpal pak index tests passed
```

覆盖：

- 专注/庆祝/休息循环、08:00/22:00 边界、跨午夜待命、stale-save gap 恢复
- 今日日界、目标、连续天数、旧 vitality 回归
- 清醒 `-9/h`、睡眠 `-2/h`、48 小时离线补算上限
- 饥饿软状态、脏污 12 小时生病、2 小时内吃撑 2 次生病
- 药品/清洁恢复、健康下限、冷却、库存、无效时间与时钟回拨保护
- 每日晨露、喂食 `+50`、专注开始暖光
- 每轮专注奖励、每 4 轮药品、年龄 + XP 阶段门槛
- 自主行为层：阶段门控、BABY 花盆限制、行为变化、护理反应、确定性、需求边界
- 天气观察、安全回窗、饥饿看食、微记忆、窗台查看、自己整理
- GOLDEN 深夜守候、专注回礼、久别反转
- 窗外事件导演、drama budget、相位循环、天气加权、新手保护
- 107 张索引精灵、13 枚徽章、4 张背景的数据/调色板与 pak 槽位一致性

## 3. 固件构建

```bash
source /Users/litengjiang/.espressif/v5.5.4/esp-idf/export.sh
idf.py build
```

结果：**Project build complete**

```text
desktop_companion.bin binary size: 0x13f140
smallest app partition:           0x180000
free in app partition:            0x40ee0 (17%)
```

## 4. 实机验证

最后一次完整硬件验证覆盖行为层 Phase 0–4、NVS 微记忆、串口诊断：

- BLE 广播、连接、令牌验证、STATUS/STATUS_JSON、CONTROL、EVENT 正常
- 串口 `behavior` 输出当前行为、三条需求、微记忆、事件与礼物状态
- 喂食后进入 `REACT_TO_CARE`，微记忆记录 `feed:100`
- 重启后 `memory feed:100 reunion:100` 恢复，NVS 持久化通过
- 饥饿时行为层进入 `RETURN_TO_SAFE`，不玩耍、不扣健康
- 清洁度偏低时出现 `GROOM`
- 专注期间自主行为暂停

> 最新 main 增加了窗外事件导演与 bond-scaled proximity；主机测试与构建通过，但尚未重新烧录做硬件复验。

## 5. 已知限制

- 浏览器 Web Bluetooth 全流程（连接 → 令牌 → 照护/专注/设置）尚未完成最终人工验收
- 最新 director / bond-scaled proximity 未在板端复验
- OTA 端到端、OTA 后 NVS 恢复未复验
- 跨午夜年龄增长、夜间半速、48 小时离线补算仍需长时间板端观察
- Secure Boot / Flash Encryption 尚未规划

## 6. 素材

- 源素材：`assets/deskpal/pet-v2/`
- 打包：`tools/gen_deskpal_sprites.py` → `deskpal.pak`
- 当前 pak：107 张 128×128 索引精灵 + 13 枚徽章 + 4 张背景
- 成年喂食使用最终 year-ring 帧；旧橄榄叶 4 帧不参与打包
- 制作规范：`assets/deskpal/pet-v2/ART_REQUIREMENTS.md`

## 7. 后续验证清单

1. Chrome/Edge 完成 BLE 全流程
2. 烧录最新 director / bond 版本，观察事件频率与相位
3. 验证 OTA 后宠物与行为记忆恢复
4. 长时间观察跨午夜、夜间消耗与离线补算
5. 生产环境规划 Secure Boot / Flash Encryption
