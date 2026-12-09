# DeskPal 蓝牙优先交互架构：评估与实施规划

> **历史文档 / ARCHIVED**：本文件保留设计演进记录，不再作为当前实现或数值依据。
> 当前唯一入口见 `docs/README.md`；行为以 `docs/PET_BEHAVIOR_LOGIC.md` 为准，数值以 `docs/BALANCE_SHEET.md` 为准。


> **文档状态**：规划已拍板网页交付方案 **A**。本文不修改代码、不改变当前 HTTPS 行为。目标形态：**所有交互与状态传输走 BLE，板端 HTTPS 仅保留 `GET /` 静态页面与 OTA**。

---

## 1. 现状与结论

| 项目 | 当前 |
| :--- | :--- |
| 芯片 | ESP32-S3（支持 BLE 5.0，不支持经典蓝牙 BR/EDR） |
| 固件 | `CONFIG_BT_ENABLED` 未启用，`main/` 内无任何 BLE/GATT 代码 |
| 交互通道 | USB 串口 + HTTPS（`/api/status`、`/api/pet/*`、`/api/timer/*`、`/api/config`、`/api/restart`、`/api/pet/legacy`…） |
| 网络用途 | WiFi 用于 HTTPS(仅静态页与 OTA)、NTP、天气;mDNS 已关闭 |
| OTA 余量 | 约 439 KB / 28% |

**结论：硬件可行，固件需要从零实现 BLE 传输层。** 目标架构可实现，但浏览器侧 Web Bluetooth 有硬约束，必须先决策页面托管方式。

---

## 2. 必须先决策：网页从哪里来

Web Bluetooth API 要求 **安全上下文（Secure Context）+ 用户手势触发**。因此"完全消灭 HTTPS"要看网页怎么交付：

| 方案 | 说明 | 优点 | 代价 |
| :--- | :--- | :--- | :--- |
| **A. 保留极简 HTTPS 静态页（✅ 已选定）** | 板子仍开 `httpd_ssl_start()`，但**只保留 `GET /` 返回 HTML**（OTA 路由保留），删除所有 `/api/*` 数据接口；页面通过 Web Bluetooth 与板子通信 | 改动最小；沿用现有域名/证书/页面；数据确实不走 HTTPS | 仍需自签名证书与浏览器信任步骤 |
| **B. 静态页托管在可信站点 / PWA** | 页面放到 GitHub Pages 等 HTTPS 静态托管，板端彻底关闭 HTTPS server | 板端省 flash；无自签名警告 | 首次需要联网加载页面；离线需 service worker 缓存 |
| **C. 原生手机/桌面 App** | 用 Flutter / React Native / Electron 直接 BLE，不用浏览器 | 无 Web Bluetooth 限制；iOS 也能用 | 需要新客户端开发，失去"打开网页即用" |

> 若目标是"网页点按钮控制板子"，应选 **A 或 B**；若目标是"手机 App 全面替代网页"，选 **C**。
> 注意：**iOS Safari 不支持 Web Bluetooth**，A/B 在 iPhone 上无法使用，只能走 C 或保守保留 HTTPS。

---

## 3. BLE 架构设计

### 3.1 协议栈选择

- 使用 **NimBLE**（ESP-IDF `esp-nimble`）：比 Bluedroid 省 flash/RAM，适合资源紧张的 ESP32-S3
- 启用 `CONFIG_BT_ENABLED=y`、`CONFIG_BT_NIMBLE_ENABLED=y`
- 设备名：`DeskPal`（可加后缀区分多台）
- 广播间隔：连接前 100–200 ms，连接后停止广播或降频

### 3.2 GATT 服务（自定义 128-bit UUID）

| 特征值 | 属性 | 用途 |
| :--- | :--- | :--- |
| `STATUS` | Read + Notify | 紧凑二进制状态快照（替代 `/api/status`） |
| `CONFIG` | Read + Write | 配置读写（替代 `/api/config`），含 WiFi 凭证与天气坐标 |
| `CONTROL` | Write | 命令入口：照护、计时、重启、结籽传承 |
| `EVENT` | Notify | 命令返回码、3 秒通知、连接/认证状态 |
| `TOKEN` | Write（可选） | 会话令牌写入与校验，兼容现有 Bearer 模型 |

### 3.3 数据格式

不要直接塞 JSON（状态 JSON 约 700+ 字节，BLE 默认 MTU 23 字节，分片重组复杂）。建议：

- **状态**：版本化紧凑二进制 TLV 或固定结构体，约 120–220 字节；MTU 协商到 247 后可单包或两包完成
- **命令**：1 字节 opcode + 0–16 字节参数
- **配置**：与 `companion_config_t` 对应的定长小端编码（NVS 已有类似实现可复用）
- 所有多字节字段显式小端，版本号置顶，便于演进

### 3.4 命令映射（与现有 API 一一对应）

| 现有 HTTP | BLE opcode |
| :--- | :--- |
| `POST /api/pet/feed` | `0x10 FEED` |
| `POST /api/pet/play` | `0x11 PLAY` |
| `POST /api/pet/clean` | `0x12 CLEAN` |
| `POST /api/pet/medicine` | `0x13 MEDICINE` |
| `POST /api/timer/focus` | `0x20 FOCUS {continuous}` |
| `POST /api/timer/companion` | `0x21 COMPANION` |
| `POST /api/timer/standby` | `0x22 STANDBY` |
| `POST /api/pet/legacy` | `0x30 LEGACY` |
| `POST /api/restart` | `0x40 REBOOT` |
| `POST /api/config` | `0x50 SET_CONFIG` |
| `GET /api/config` | `CONFIG` 特征值 Read |
| `GET /api/status` | `STATUS` 特征值 Read / Notify 订阅 |

OTA **不进入 BLE**：仍走 HTTPS + WiFi，板端保留 OTA 分区与 `ota.c`。

### 3.5 安全

- 保留 admin token 语义：每次连接后先写 `TOKEN` 特征值，常量时间比较；未认证时 `CONTROL/CONFIG` 写操作拒绝
- 建议启用 **BLE 绑定 + LE Secure Connections**，链路加密后再传 WiFi 密码与令牌
- 不把 token 写回 NVS 以外的地方；Web 端仍用 `sessionStorage`

### 3.6 与现有代码的耦合方式

关键重构：**抽出共享服务层**。

```
HTTP handler ─┐
              ├─> deskpal_service.c（纯逻辑，调用 companion_model_* / config_store_*）
BLE handler ──┘
```

- 现有 `provisioning.c` 里的 handler 逐步改成薄壳，调用 `deskpal_service_*`
- BLE 的 `CONTROL` 处理器调用同一套函数，保证两种通道行为一致
- 主机测试可覆盖服务层，BLE 只做传输，不再出现"逻辑只在 HTTP 里"的情况

---

## 4. 网页端改造

- 保留现有「时光橘小屋」UI 与中文反馈机制
- 把 `api(path, options)` 从 `fetch()` 改成 BLE 客户端：
  1. 用户点「连接小窗」按钮 → `navigator.bluetooth.requestDevice()`（满足用户手势）
  2. 连接 GATT、发现服务、订阅 `STATUS/EVENT` 通知
  3. 读 `STATUS` 解析成与当前 `/api/status` 等价的 JS 对象，现有 `refresh()`、`renderJournal()` 等几乎不用改
  4. 写 `CONTROL` 代替 POST，`EVENT` 通知代替响应
- 断线处理：自动重连（需再次用户手势时提示"请点连接"），保留 `#message` 中文反馈
- 所有现有错误码映射继续复用

---

## 5. 资源与风险

| 风险 | 评估 | 对策 |
| :--- | :--- | :--- |
| Flash 不够 | OTA 余量约 439 KB；NimBLE + GATT 通常需 80–150 KB | 先做最小原型实测；第二阶段删除 HTTP API 后还能回收 `esp_https_server`、cJSON 路由代码 |
| RAM | NimBLE 控制器+主机约需数十 KB；PSRAM 已用于精灵，不受影响 | 监控 `free_heap`，必要时降低 `max_files`/缓冲 |
| WiFi/BLE 共存 | 2.4 GHz 共用射频，OTA 时 BLE 延迟上升 | OTA 期间暂停广播或降低连接频率；OTA 与 BLE 不并发大流量 |
| Web Bluetooth 兼容性 | 仅 Chrome/Edge；iOS Safari 不支持 | 若需 iPhone，规划原生 App（方案 C） |
| 安全上下文 | HTTP 页面不能调用 Web Bluetooth | 采用方案 A（保留静态 HTTPS）或 B（可信托管） |
| 分片重组 | 状态包超过 MTU | 用紧凑二进制，避免 JSON；MTU 协商到 247 |
| 调试难度 | BLE 抓包比 HTTP 麻烦 | 用 nRF Connect / Chrome 蓝牙日志；保留串口 `status` 作为诊断后门 |

---

## 6. 分期实施

| 阶段 | 内容 | 验收标准 |
| :--- | :--- | :--- |
| **P0 决策** | ~~确认页面托管方案~~ **已选 A：板端只留静态 HTTPS 页**；仍需确认是否要求 iOS 支持 | ✅ 方案已拍板 |
| **P1 原型（✅ 已完成）** | `main/ble_transport.c/.h`：NimBLE 外设，设备名 `DeskPal`，GATT 服务 + `STATUS` 特征值（16 字节紧凑状态，Read + Notify）。已用 Bleak 实测：扫描到 `DeskPal`、连接成功、发现服务 `01435653…` 与特征 `54415453…`、Read 返回 16 字节状态、订阅后收到通知。踩坑修复：WiFi modem sleep 必须开启（`WIFI_PS_MIN_MODEM`）、关闭 WiFi IRAM 优化、开启 `ESP_COEX_POWER_MANAGEMENT`、主任务栈提升到 8192、GATT 服务需在 host task 启动前注册。mDNS 已关闭。固件约 1.285 MB，OTA 余量 18% | ✅ 连接、读、通知全部实测通过 |
| **P2 服务层（✅ 已完成）** | 新增 `deskpal_service.c/.h`;HTTP handler 与 BLE CONTROL 均调用同一套服务函数。GATT 增加 CONTROL(写)、EVENT(通知)、TOKEN(写);opcode:0x10 feed/0x11 play/0x12 clean/0x13 medicine/0x20 focus/0x21 companion/0x22 standby/0x40 reboot/0x50 legacy。Bleak 实测:错误 token→`000100`,正确 token→`000000`,照护/计时→`100000`/`210000`/`200000`,板端状态同步变化 | ✅ 双通道共用服务层，主机测试通过 |
| **P3 网页 BLE 化（✅ 已完成）** | 网页新增「连接小窗（BLE）」按钮；`api()` 改为 Web Bluetooth 客户端，除 OTA 仍走 HTTPS 外，状态/设置/照护/计时/重启/传承全部走 BLE GATT。STATUS_JSON 已压缩到 312 字节(<512 上限)，CONFIG 读写实测通过，网页 JS 通过 `node --check`；令牌/控制/事件链路实测 `000100/000000/210000/200000/100302` | ✅ 网页脚本与 BLE 端到端通过 |
| **P4 收缩 HTTPS（✅ 已完成）** | HTTP 仅保留 `GET /` 静态页与 `/api/ota`、`/api/ota/cancel`;其余 `/api/config`、`/api/status`、`/api/pet/*`、`/api/timer/*`、`/api/restart`、`/api/pet/legacy` 全部删除;同时移除配网 AP(纯 STA)。BLE 控制实测仍正常(令牌/计时/照护事件) | ✅ 交互数据不再走 HTTP,OTA 仍走 HTTPS |
| **P5 稳定化（✅ 已完成）** | 启用 BLE 绑定 + LE Secure Connections(Just Works,无显示屏),并开启 `CONFIG_BT_NIMBLE_NVS_PERSIST`,绑定密钥写入 NVS 的 `nimble_bond` 命名空间;设备使用固定随机静态地址避免旧配对冲突;OTA 期间停止广播并拒绝 CONTROL 命令,重启后恢复;网页错误码已中文化、断线有重连提示 | ✅ Bleak 配对/令牌/控制实测通过;重启后无需重新配对;NVS 已确认存在 `nimble_bond` |

---

## 7. 待拍板问题

1. ~~网页托管选 A/B/C？~~ **已定 A：板端只留静态 HTTPS 页（GET /），API 数据全部走 BLE。**
2. 是否必须支持 **iOS**？若是，Web Bluetooth 路线不成立，需要 C。
3. BLE 是否启用 **绑定 + LE Secure Connections**？还是继续用 token 写特征值即可？
4. 是否保留串口作为调试后门？（建议保留）
5. OTA 期间是否禁止 BLE 交互？（建议禁止或降频）

> 确认前不改任何代码。本文只做评估与规划。
