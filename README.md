# Desktop Companion / DeskPal

ESP32-S3 桌面电子宠物：240×240 单屏像素角色、实时生理消耗、照护与成长、NVS 持久化、WiFi 网络校时和 OTA。番茄钟保留为获取照护资源与经验的辅助系统。

## 文档

完整索引见 [`docs/README.md`](docs/README.md)。当前 canonical 文档：

- 世界观与原则：`docs/WORLDVIEW_AND_GROWTH.md`
- 数值唯一来源：`docs/BALANCE_SHEET.md`
- 行为层：`docs/PET_BEHAVIOR_LOGIC.md`
- 验证记录：`docs/VALIDATION.md`
- 硬件：`docs/HARDWARE.md`

旧设计稿与 BLE 迁移规划已归档到 `docs/archive/`，不再作为实现依据。

## 当前功能

- 无实体按键、旋转编码器、触摸或音频；通过 BLE 与 USB 串口交互，OTA 走 HTTPS
- 板端独立运行，不依赖 PC Agent
- 宠物属性：饱食度、健康、心情、清洁度、食物、药品、经验、年龄与成长阶段
- 照护动作：喂食、用药、陪玩、清洁；动作有冷却时间，食物和药品为限量库存
- 专注完成奖励：每轮 `+20 XP`、`+1 食物`；每 4 轮额外 `+1 药品`；每天本地日界自动获得 `+3 晨露果粒`，清晨醒来就能用，不依赖专注
- 忽视会导致可恢复的生病，不会死亡或逃跑；健康最低为 10
- 时区默认 `CST-8`；白天（**08:00–22:00**）默认处于 **陪伴模式**（展示成长外观、自然眨眼与呼吸微动、实时时钟 `HH:MM` 与渐进生长的亲密度像素爱心）
- 用户主动开启 **专注模式** 后执行：专注 25 分钟 → 庆祝 8 秒 → 休息 5 分钟（互动黄金窗口）→ 默认自动回到陪伴模式；网页端与串口支持可选的 **连续专注**；专注期间角色继续使用当前成长阶段外观，由倒计时与进度条表达专注状态
- 自主行为层：三条内部需求线（凑窗/回窗/自处）+ 效用选择 + 行为冷却 + NVS 持久化微记忆；支持天气观察、饥饿看食、生病回窗、自己整理、查看窗台；GOLDEN 解锁深夜守候、专注回礼与久别反转；专注/安睡时自动暂停，不打扰
- 窗外事件导演：每日戏剧预算 + `S→A→C→C` 相位周期 + 3 天兜底 + `adapt` 自适应 + 新手保护；8 条事件（蝴蝶/水花/雷声/落叶/没精神/想玩/梦见你/整理）按天气加权采样，每天最多 1 条，只扰动需求线、**不改任何属性数值**；串口 `event <1-8>` 可强制触发，`director.enabled=false` 可一键关闭
- 亲密度参与「凑窗阈值」：`阈值 = 阶段基础阈值 × (1 + bond/1000 × 0.8)`，越亲密越能容忍你的缺席；`K` 为单个宏 `COMPANION_PET_BOND_THRESHOLD_K`
- 网页手账引用真实经历：BLE `STATUS_JSON` 的 `mood{ev,mk,md}` 让你看到「昨夜陪它专注到很晚」这类**有依据**的中文句子，而不是随机文案
- **22:00–次日 08:00** 自动夜间睡眠：双帧打呼噜睡觉表情 + 漂浮 `Zzz` + 屏幕降亮；宠物按睡眠速度消耗饱食度
- 长期亲密度 `bond`（0–1000）、冷落 3.5 小时求陪伴、隔 8 小时重逢双倍亲密度、成年 4 种性格分支（学霸/干饭/粘人/夜猫子）与每日随机小事件
- 全部 107 张 128×128 索引精灵 + 13 枚 32×32 徽章 + 4 张背景已打包进 6 MB `assets` SPIFFS 分区（`deskpal.pak`），开机一次性加载到 8 MB PSRAM；NVS 自动兼容 schema v2 → v3 平滑迁移
- 时间未同步/无效时，不按错误墙钟切换待命、成长或执行照护动作
- WiFi 离线时计时继续；网络状态仅体现在右上角在线指示点
- 当前阶段、日程、目标统计和宠物状态保存在 NVS；属性变化或阶段切换时写入，不每秒擦写
- WiFi 仅使用 STA;配网通过 BLE 的 `CONFIG` 通道完成,不再有 `DeskPal-Setup` 热点
- mDNS 已关闭：网页按设备 IP 访问(板子 IP 见串口 `status` 中的 `ip` 字段或路由器 DHCP 列表)

## 宠物规则

| 行为 | 效果 | 冷却 |
| --- | --- | --- |
| 喂食 | 饱食 `+50`、心情 `+1`、`+5 XP`，消耗 1 食物 | 10 分钟 |
| 用药 | 健康 `+45`、心情 `+5`、`+10 XP`，消耗 1 药品；仅生病时可用 | 6 小时 |
| 陪玩 | 心情 `+15`、饱食 `-2`、`+8 XP`；生病时不可用 | 30 分钟 |
| 清洁 | 清洁 `+50`、心情 `+3`、`+5 XP` | 1 小时 |

饱食度超过 90 时继续喂食会吃撑：健康 `-10`、心情 `-5`；2 小时内吃撑 2 次会生病。

清醒时饱食度每小时 `-9`，夜间睡眠时每小时 `-2`。每天本地日界窗台会自动凝出 `3` 颗晨露果粒，清晨醒来就能用；喂食一次 `+50` 饱食，因此不专注也能维持基本三餐；**饥饿不再扣健康或触发疾病**。清洁度低于 20 持续 12 小时仍会因脏污生病。药品可以治病，但不会代替喂食或清洁；脏污生病也可通过清洁恢复。

离线生理模拟最多补算 48 小时，年龄按真实本地日界增长。短期断网不会造成死亡或库存清空。

## 成长阶段

成长必须同时满足年龄和累计经验：

| 阶段 | 年龄 | 累计 XP |
| --- | ---: | ---: |
| 幼年 Baby | 0 天 | 0 |
| 童年 Child | 1 天 | 60 |
| 青年 Teen | 3 天 | 220 |
| 成年 Adult | 7 天 | 550 |

四阶段素材（Baby / Child / Teen / Adult）已接入索引精灵生成器并打包进 `deskpal.pak`：休息/待命显示对应阶段外观，喂食、用药、陪玩、清洁显示阶段动作素材；成年喂食使用最终 year-ring 帧，旧的橄榄叶 4 帧不参与打包。

## 重启恢复策略（stale-save gap）

NVS 的阶段快照只在阶段切换等事件时写入，`saved_epoch` 不是精确断电时刻，也不能据此判断用户是否离开。

| 条件 | 计时器行为 |
| --- | --- |
| 时间未同步/无效 | 安全恢复已保存阶段与剩余秒数；不按墙钟切入待命、不快进、不虚增轮次 |
| 距上次保存 **< 约 30 分钟** | 按保存的阶段剩余时间恢复；再结合工作时段规则处理待命 |
| 距上次保存 **≥ 约 30 分钟**，且在工作时段 | 不快进；从一轮全新专注开始，保留当日已统计轮次 |
| 距上次保存 **≥ 约 30 分钟**，且非工作时段 | 不快进；进入待命 |

宠物独立按 `last_update_epoch` 补算生理消耗，最多 48 小时；不会把旧版“未达今日目标”直接迁移成宠物生病。

## NVS schema v2

- 计时器记录保持原有版本化格式
- 宠物记录使用 schema v2 版本字节和定长、显式小端编码的 55 字节 `pet_state` 负载
- 完整 blob 为 56 字节，只占三个 BLOB_DATA 跨度项和一个 blob 索引项；阶段与小数累积时间不持久化，加载时重建
- NVS 空间不足时先清理已废弃的 DesktopStatusPad 键，再重试宠物记录写入
- 读取时校验长度、字段范围、阶段/经验关系、生病原因和时间戳
- 旧设备没有宠物记录时，从旧计时器迁移累计专注轮次为经验和 `focus_count`，使用默认初始库存
- 旧 `missed_day` 只保留为今日目标统计，不再驱动宠物生病

## 构建与烧录

使用 ESP-IDF v5.5.4。先导出本机的 IDF 环境：

```bash
. "$IDF_PATH/export.sh"
```

`main/admin_cert.h` 内嵌管理 HTTPS 的证书和私钥，已在 `.gitignore` 中，干净检出里没有这个文件。构建前在本机生成，不要把该头文件或私钥提交到 git：

```bash
bash tools/gen_admin_cert.sh
```

脚本用 OpenSSL 生成一张 CN 为 `deskpal.local` 的自签名证书（SAN 包含 `deskpal.local` 和配网地址 `192.168.4.1`），并写入 `main/admin_cert.h`。再次运行会替换本机证书。

```bash
idf.py set-target esp32s3
idf.py build
```

`sdkconfig` 同样被忽略。没有私有 `sdkconfig` 时，`sdkconfig.defaults` 会指定 ESP32-S3、16MB Flash、自定义 `partitions.csv`、八线 PSRAM 和尺寸优化。Secure Boot 与 Flash Encryption 保持关闭。

烧录串口用环境变量 `ESPPORT`：

```bash
export ESPPORT=/dev/cu.usbmodem*
idf.py flash
idf.py monitor
```

应用输出为 `build/desktop_companion.bin`。当前固件约 **1.29MB**，1.5MB OTA 槽剩余约 **18%**。

## 测试

```bash
bash tools/run_tests.sh
# OTA 端到端（需板子在线并已知 IP/令牌）
DESKPAL_ADMIN_TOKEN=<token> python tools/lan_ota_test.py \
  --device-ip <board-ip> --firmware build/desktop_companion.bin
```

网页交互已全部走 BLE，验证方式是在 Chrome/Edge 中连接 `DeskPal` 并完成「连接 → 验证令牌 → 操作」流程；`tools/http_smoke_test.py` 属于旧 HTTP API 时代，当前接口已移除，不再作为验收步骤。

主机测试覆盖：

- 专注/庆祝/休息循环、工作时段边界、跨午夜手动待命和重启恢复
- 今日日界、目标、连续天数与旧版 vitality 回归
- 清醒/睡眠消耗、饥饿软状态、脏污生病、吃撑、药品与清洁恢复
- 动作冷却、限量库存、专注奖励、年龄 + XP 成长和 48 小时离线上限
- 串口照护命令解析
- 107 张索引精灵的数据/调色板访问、阶段动作差异与生成文件一致性；pak 槽位与枚举顺序一致性

HTTPS 证书/私钥长度已改为传入含结尾 NUL 的完整数组大小（`sizeof(...)`），与 ESP-IDF v5.5.4 和 mbedTLS 的 PEM 解析要求一致；原 `sizeof(...)-1` 会丢掉 NUL 并导致启动失败。网页交互已迁移到 BLE，HTTPS 仅保留静态页与 OTA 路由；BLE 页面流程仍需最终浏览器复验。

## 首次配网 / 连接

板子**不再发出 `DeskPal-Setup` 热点**。设备以纯 STA 模式工作:

1. 用 Chrome/Edge 打开管理页(与板子同一网络时用板子 IP;或用本地静态页),点「连接小窗(BLE)」,在弹窗中选择名为 `DeskPal` 的设备
2. 首次启动的随机管理令牌从串口日志或串口 `token` 命令读取,填入网页「守窗令牌」并点「验证令牌」;验证通过前照护/专注/保存/重启/OTA 按钮全部禁用
3. 通过 BLE 的 `CONFIG` 通道填写 WiFi SSID/密码并保存;板子会自动连接

板端静态页仍使用自签名证书,浏览器首次会提示不受信任;生产部署应替换受信任证书。已有 WiFi 凭据会从旧项目的 NVS 命名空间自动继承。

令牌只保存在板端 NVS,网络 API 不会返回它。

## USB 串口命令

每行一条，回车结束；效果与网页相同并写入 NVS：

```text
goal <1-99>          设置今日目标，例如 goal 6
focus [continuous]   开始单轮专注（加 continuous 开启连续专注）
companion / stop     退出专注/睡眠，返回陪伴模式
standby              今晚先待命，直到下一个本地 08:00
feed                 喂食
medicine             用药
play                 陪玩
clean                清洁
time <unix_epoch>    USB 离线校时（无需 Wi-Fi）
status               打印一行状态 JSON（包含 pet 对象）
behavior             打印当前行为、需求值、微记忆、事件与礼物状态
mood                 打印三条需求线、亲密度阈值、已过时长、salience 与导演状态（调参用）
event <1-8>          强制触发一条窗外事件（逐条实机验收用）
token                打印管理令牌
```

`goal` 只接受 1–99 的整数；照护命令不接受参数；`event` 只接受 1–8。无效输入不会改变状态。

## BLE GATT 接口

除 OTA 外,所有交互走 BLE。设备名 `DeskPal`,自定义服务 `01435653-...`:

| 特征 | 属性 | 用途 |
| --- | --- | --- |
| `STATUS` | Read + Notify | 16 字节紧凑状态 |
| `STATUS_JSON` | Read | 完整状态 JSON(约 380 字节，含 `mood` 手账对象；超 500 字节会告警) |
| `CONFIG` | Read + Write | 配置读写(JSON) |
| `CONTROL` | Write | 照护/计时/重启/传承 opcode |
| `EVENT` | Notify | `[opcode, status, detail]` 结果 |
| `TOKEN` | Write | 会话令牌 |

令牌校验通过后才接受 `CONTROL/CONFIG` 写操作。BLE 启用绑定与 LE Secure Connections,密钥持久化在 NVS;OTA 期间暂停 BLE 广播与控制。OTA 仍走 HTTPS:`POST /api/ota`、`POST /api/ota/cancel`。

冷却、缺物品、未生病等拒绝通过 `EVENT` 返回对应 detail,网页会翻译成中文提示。

## OTA 与安全

生产固件默认只接受 HTTPS OTA。本地开发测试如需 HTTP OTA，在 menuconfig 启用 `COMPANION_OTA_ALLOW_HTTP`，然后运行：

```bash
DESKPAL_ADMIN_TOKEN=<token> python tools/lan_ota_test.py \
  --device-ip <board-ip> --allow-http
```

OTA 支持取消、总超时和无进展超时。Secure Boot V2 与 Flash Encryption 属于不可逆 eFuse 配置，当前未自动启用；生产部署前应单独规划签名密钥并开启。

## 时间与持久化

- 时区默认 `CST-8`，可在 menuconfig 修改
- NTP 默认 `ntp.aliyun.com`，备用 `162.159.200.1`
- SNTP 初始化失败会每 5 秒重试
- 计时器阶段、日程、目标统计和宠物属性在事件变化时写入 NVS
- 宠物在有效网络时间下补算离线消耗；无效时间只保留状态，不执行照护动作
