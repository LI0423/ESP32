#include "provisioning.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "cJSON.h"
#include "admin_cert.h"
#include "companion_progress.h"
#include "companion_schedule.h"
#include "config_store.h"
#include "esp_app_desc.h"
#include "esp_err.h"
#include "esp_http_server.h"
#include "esp_https_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "network.h"
#include "ota.h"
#include "weather.h"

#define TAG "companion_web"
#define HTTP_BODY_MAX 2048
#define HTTP_BODY_TIMEOUT_US 5000000

static httpd_handle_t s_server;

static const char HTML_PAGE[] =
"<!doctype html><html lang='zh-CN'><head><meta charset='utf-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1'>"
"<title>时光橘小屋 · DeskPal</title><style>"
":root{color-scheme:dark;--bg:#0d1526;--panel:#152038;--edge:#2a3c63;--text:#ffecd6;--muted:#a8b8d0;--accent:#f5d07f;--tangerine:#ee873d;--ok:#5ef2b0;--rose:#f58a8a}"
"*{box-sizing:border-box}"
"body{margin:0;background:radial-gradient(1200px 600px at 50% -10%,#1a2844 0%,var(--bg) 55%);color:var(--text);font:15px/1.5 system-ui,-apple-system,sans-serif}"
"main{max-width:660px;margin:auto;padding:22px 16px 64px}"
"h1{font-size:24px;margin:0;display:flex;align-items:center;gap:10px;flex-wrap:wrap}"
"h2{font-size:17px;margin:0 0 3px;color:var(--accent)}"
"h3{font-size:12px;margin:22px 0 2px;color:var(--muted);text-transform:uppercase;letter-spacing:.08em}"
".hero{margin-bottom:4px}"
".hero-top{display:flex;align-items:center;justify-content:space-between;gap:12px;flex-wrap:wrap}"
".pill-row{display:flex;gap:8px;flex-wrap:wrap;margin-top:6px}"
".sub{color:var(--muted);font-size:13px;margin:6px 0 12px}"
".step{position:relative;background:var(--panel);border:1px solid var(--edge);border-radius:16px;padding:18px 20px;margin:14px 0;transition:opacity .2s,border-color .2s}"
".step.locked{opacity:.52;border-style:dashed}"
".step-head{display:flex;gap:12px;align-items:flex-start;margin-bottom:12px}"
".step-no{flex:0 0 28px;width:28px;height:28px;border-radius:50%;background:var(--tangerine);color:#1b0f05;font-weight:800;display:flex;align-items:center;justify-content:center;font-size:14px;margin-top:1px}"
".step-hint{color:var(--muted);font-size:13px}"
".inline-hint{color:var(--muted);font-size:12px}"
".lock-note{display:none;margin-top:12px;padding:8px 10px;border-radius:8px;background:#0c1426;border:1px dashed var(--edge);color:var(--muted);font-size:12px}"
".locked>.lock-note{display:block}"
".locked>.step-body{display:none}"
".pill{font-size:12px;background:#26375c;color:var(--accent);border:1px solid var(--edge);border-radius:999px;padding:3px 10px;font-weight:600}"
".pill.off{background:#2a2f45;color:#a8b8d0;border-color:#3a4463}"
".pill.warn{background:#3a2f1c;color:#f5d07f;border-color:#7d6838}"
".pill.on{background:#163a30;color:var(--ok);border-color:#2f6b56}"
"#statusbar{position:sticky;top:8px;z-index:20;display:flex;align-items:center;gap:9px;margin:12px 0 4px;padding:9px 12px;background:rgba(13,21,38,.94);backdrop-filter:blur(10px);border:1px solid var(--edge);border-radius:12px}"
"#statusbar .dot{width:9px;height:9px;border-radius:50%;background:#59627d;flex:0 0 9px}"
"#statusbar[data-state='on'] .dot{background:var(--ok);box-shadow:0 0 8px var(--ok)}"
"#statusbar[data-state='warn'] .dot{background:var(--accent);box-shadow:0 0 8px var(--accent)}"
"#statusbar[data-state='off'] .dot{background:#59627d}"
"label{display:block;color:var(--muted);font-size:13px;margin:11px 0 5px}"
"input,select{width:100%;background:#0c1426;color:var(--text);border:1px solid var(--edge);border-radius:10px;padding:10px;font:inherit}"
"input:disabled,select:disabled{opacity:.55}"
"input[type=range]{padding:0}"
".row{display:flex;align-items:center;gap:10px;flex-wrap:wrap}"
".field{flex:1;min-width:140px}"
".check{display:flex;gap:8px;align-items:center;color:var(--muted);margin-top:10px}"
".check input{width:auto}"
"button{border:0;border-radius:10px;padding:10px 15px;background:var(--tangerine);color:#1b0f05;font-weight:700;cursor:pointer;margin:4px 4px 4px 0}"
"button.secondary{background:#24355a;color:var(--text)}"
"button.wide{width:100%;padding:12px}"
"button:disabled{opacity:.4;cursor:not-allowed}"
"pre{white-space:pre-wrap;word-break:break-word;background:#091020;border:1px solid var(--edge);border-radius:10px;padding:12px;max-height:260px;overflow:auto;font-size:12px;color:#b9c9e0}"
"#message{color:var(--accent);font-size:13px}"
".tags{display:flex;gap:8px;flex-wrap:wrap;margin:6px 0 12px}"
".tag{background:#1c2b4d;border:1px solid var(--edge);border-radius:999px;padding:4px 10px;font-size:12px}"
".bars{display:grid;grid-template-columns:1fr 1fr;gap:10px;margin:10px 0 14px}"
".bar-box{background:#0c1426;border:1px solid var(--edge);border-radius:10px;padding:8px 10px}"
".bar-top{display:flex;justify-content:space-between;font-size:12px;color:var(--muted);margin-bottom:6px}"
".track{height:7px;background:#1a2748;border-radius:999px;overflow:hidden}"
".fill{height:100%;border-radius:999px;transition:width .25s}"
".journal{background:#101a30;border-left:3px solid var(--accent);border-radius:8px;padding:12px 14px;margin:8px 0}"
".journal p{margin:0 0 6px;font-size:14px}"
".journal .sig{text-align:right;color:var(--muted);font-size:12px;margin:0}"
".slices{display:grid;grid-template-columns:1fr 1fr;gap:10px}"
".slice{background:#0c1426;border:1px solid var(--edge);border-radius:12px;padding:10px 12px;opacity:.45}"
".slice.on{opacity:1;border-color:#7d6838;background:#18233a}"
".slice-t{font-weight:700;font-size:13px;color:var(--accent);margin-bottom:3px}"
".slice-d{font-size:12px;color:var(--muted);line-height:1.4}"
".divider{border-top:1px solid var(--edge);margin-top:20px;padding-top:12px}"
"details summary{cursor:pointer;color:var(--muted);font-size:13px;padding:4px 0}"
"</style></head><body><main>"
"<header class='hero'>"
"<div class='hero-top'><h1><span id='hero_name'>Tangerine</span></h1><span id='conn_state' class='pill off'>未连接</span></div>"
"<div class='pill-row'><span id='hero_stage' class='pill'>嫩芽期</span><span id='hero_phase' class='pill'>陪伴中</span></div>"
"<div class='sub' id='hero_sub'>桌面微光窗 · 守窗人的手账与调光旋钮</div>"
"</header>"
"<div id='statusbar' data-state='off'><span class='dot'></span><span id='message'>请先连接小窗（BLE）</span></div>"
"<section class='step' id='step-connect'>"
"<div class='step-head'><span class='step-no'>1</span><div><h2>连接小窗</h2><div class='step-hint'>在浏览器弹窗里选择 DeskPal。连接只建立 BLE 通道，不会解锁操作。</div></div></div>"
"<div class='row'><button id='connect_button' class='wide'>连接小窗（BLE）</button></div>"
"</section>"
"<section class='step locked' id='step-token' data-lock='ble'>"
"<div class='step-head'><span class='step-no'>2</span><div><h2>验证守窗令牌</h2><div class='step-hint'>令牌来自串口日志或串口 token 命令；只保存在板端，不会由网络接口返回。</div></div></div>"
"<div class='lock-note'>🔒 完成第 1 步「连接小窗」后，这里才能填写。</div>"
"<div class='step-body'>"
"<input id='admin_token' type='password' maxlength='64' autocomplete='off' placeholder='粘贴守窗令牌'>"
"<div class='row'><button id='token_button'>验证令牌</button><span class='inline-hint'>验证通过后，照护与设置才会解锁</span></div>"
"</div>"
"</section>"
"<section class='step locked' id='step-care' data-lock='ble'>"
"<div class='step-head'><span class='step-no'>3</span><div><h2>状态与照护</h2><div class='step-hint'>先看四条状态，再决定喂食、陪玩、清洁或晚安糖。</div></div></div>"
"<div class='lock-note'>🔒 完成第 1 步「连接小窗」后，这里才能读取状态。</div>"
"<div class='step-body'>"
"<div id='pet_tags' class='tags'></div>"
"<div id='pet_bars' class='bars'></div>"
"<div id='pet_summary' class='sub'>请先连接小窗（BLE）</div>"
"<div data-lock='auth'>"
"<div class='step-body'><div class='row'><button id='feed_button'>喂食</button><button id='play_button'>陪玩</button><button id='clean_button' class='secondary'>擦窗清洁</button><button id='medicine_button' class='secondary'>晚安糖</button></div></div>"
"<div class='lock-note'>🔒 完成第 2 步「验证令牌」后，照护按钮才会解锁。</div>"
"</div>"
"<div class='sub'>你的专注会凝成暖光露与小果粒；休息窗口喂食或陪玩会有额外惊喜。它永远不会离开你。</div>"
"</div>"
"</section>"
"<section class='step locked' id='step-focus' data-lock='auth'>"
"<div class='step-head'><span class='step-no'>4</span><div><h2>专注与陪伴</h2><div class='step-hint'>开始专注后默认单轮结束自动回到陪伴；也可以手动返回，或让它先安睡。</div></div></div>"
"<div class='lock-note'>🔒 完成第 2 步「验证令牌」后解锁。</div>"
"<div class='step-body'>"
"<label class='check'><input id='continuous_focus' type='checkbox'> 连续专注（休息结束后自动续下一轮）</label>"
"<div class='row'><button id='focus_button'>开始专注</button><button id='companion_button' class='secondary'>返回陪伴</button><button id='standby_button' class='secondary'>今晚先安睡</button></div>"
"<div class='sub'>专注中可随时点「结束专注」提前回到陪伴；未完成的本轮不发奖励。</div>"
"<div class='sub'>如果它正饿着，开始专注会先给它一口暖光，不会让它饿着陪你。</div>"
"<div class='sub'>今晚安睡会保持到下一个起床时间。</div>"
"</div>"
"</section>"
"<section class='step locked' id='step-journal' data-lock='ble'>"
"<div class='step-head'><span class='step-no'>5</span><div><h2>手账与时光切片</h2><div class='step-hint'>这里记录它这几天观察到的小事，不是任务清单。</div></div></div>"
"<div class='lock-note'>🔒 完成第 1 步「连接小窗」后，手账才会展开。</div>"
"<div class='step-body'>"
"<div id='journal_box' class='journal'><p>正在倾听窗边的声音…</p></div>"
"<div id='slices_grid' class='slices'></div>"
"<div id='legacy_box' style='margin-top:14px'></div>"
"</div>"
"</section>"
"<section class='step locked' id='step-settings' data-lock='auth'>"
"<div class='step-head'><span class='step-no'>6</span><div><h2>小屋设置</h2><div class='step-hint'>低频设置放这里：网络、外观、作息、天气与固件更新。</div></div></div>"
"<div class='lock-note'>🔒 完成第 2 步「验证令牌」后解锁设置。</div>"
"<div class='step-body'>"
"<h3>网络</h3>"
"<label for='wifi_ssid'>Wi-Fi SSID</label><input id='wifi_ssid' maxlength='32' autocomplete='off'>"
"<label for='wifi_password'>Wi-Fi 密码（留空保持已保存密码）</label><input id='wifi_password' type='password' maxlength='64' autocomplete='new-password'>"
"<label class='check'><input id='clear_wifi_password' type='checkbox'> 明确清除密码</label>"
"<h3>外观与作息</h3>"
"<label for='pet_name'>时光橘昵称</label><input id='pet_name' maxlength='16' placeholder='Tangerine' autocomplete='off'>"
"<label for='accessory'>配饰换装</label><select id='accessory'>"
"<option value='0'>自动（随性格与成长）</option><option value='1'>不佩戴</option>"
"<option value='2'>学霸圆眼镜</option><option value='3'>迷你厨师帽</option>"
"<option value='4'>柔软睡帽</option><option value='5'>元气蝴蝶结</option>"
"<option value='6'>金色小皇冠</option><option value='7'>酷炫墨镜</option></select>"
"<div class='row'><div class='field'><label for='wake_hour'>起床时间（0–22 点）</label><input id='wake_hour' type='number' min='0' max='22' step='1' value='8'></div>"
"<div class='field'><label for='sleep_hour'>安睡时间（1–24 点）</label><input id='sleep_hour' type='number' min='1' max='24' step='1' value='22'></div></div>"
"<label for='brightness'>窗光亮度 <span id='brightness_value'>75</span>%</label>"
"<input id='brightness' type='range' min='5' max='100' value='75'>"
"<label for='daily_goal'>今日专注目标（轮，1–99）</label>"
"<input id='daily_goal' type='number' min='1' max='99' step='1' value='4'>"
"<h3>窗外天气</h3>"
"<label for='weather_preset'>城市预设（坐标仅用于查询天气，不用于其他用途）</label><select id='weather_preset'>"
"<option value=''>关闭（默认晴空）</option>"
"<option value='北京|39.9042|116.4074'>北京</option>"
"<option value='上海|31.2304|121.4737'>上海</option>"
"<option value='深圳|22.5431|114.0579'>深圳</option>"
"<option value='广州|23.1291|113.2644'>广州</option>"
"<option value='杭州|30.2741|120.1551'>杭州</option>"
"<option value='成都|30.5728|104.0668'>成都</option>"
"<option value='custom'>自定义经纬度</option></select>"
"<div class='row'><div class='field'><label for='weather_lat'>纬度 Lat</label><input id='weather_lat' maxlength='16' placeholder='31.2304' autocomplete='off'></div>"
"<div class='field'><label for='weather_lon'>经度 Lon</label><input id='weather_lon' maxlength='16' placeholder='121.4737' autocomplete='off'></div></div>"
"<h3>固件更新</h3>"
"<label for='ota_url'>固件更新地址</label><input id='ota_url' maxlength='256' placeholder='https://192.168.1.20/desktop_companion.bin' autocomplete='off'>"
"<div class='row'><button id='ota_button' class='secondary'>OTA 更新</button><button id='ota_cancel_button' class='secondary'>取消更新</button></div>"
"<div class='sub'>OTA 使用 HTTPS，和 BLE 控制互斥；更新期间 BLE 会暂停。</div>"
"<div class='row divider'><button id='save_button'>保存设置</button><button id='restart_button' class='secondary'>重启</button></div>"
"</div>"
"</section>"
"<section class='step' id='step-debug'>"
"<details><summary>开发者调试信息 (JSON)</summary><pre id='preview'>{}</pre></details>"
"</section>"
"</main>"
"</main><script>const $=id=>document.getElementById(id);let petName='Tangerine',genNum=1,legacyLog='';"
"const SVC='01435653-0045-4c42-006c-61506b736544';"
"const C={status:'54415453-0045-4c42-006c-61506b736544',json:'4e534a53-0045-4c42-006c-61506b736544',"
"control:'4c525443-0045-4c42-006c-61506b736544',event:'544e5645-0045-4c42-006c-61506b736544',"
"token:'4e4b4f54-0045-4c42-006c-61506b736544',config:'464e4f43-0045-4c42-006c-61506b736544'};"
"let device,server,svc,bleReady=false,bleAuthed=false,chars={},pending={},phaseNow='companion',satietyNow=100;"
"const EN=['ok','它刚吃饱或玩累啦，等一会儿再试','窗台上的果粒没了，等晨露凝出来，或专注一会儿就有了',"
"'晚安糖用完了','它现在好好的，不需要药','它现在需要安静休息','肚肚已经圆滚滚啦，先歇一会儿吧',"
"'时间还没对好，稍等一下'];"
"const RN=['ok','cooldown','no_food','no_medicine','not_sick','too_sick','overfed','no_time'];"
"function setMsg(t){$('message').textContent=t}"
"function updatePhaseControls(){const active=phaseNow==='focus'||phaseNow==='celebrate'||phaseNow==='break';"
"const on=bleReady&&bleAuthed;const f=$('focus_button');"
"if(f){f.disabled=!on||active;f.textContent=active?'专注进行中':'开始专注'}"
"const c=$('companion_button');if(c)c.textContent=active?'结束专注':'返回陪伴';"
"const cf=$('continuous_focus');if(cf)cf.disabled=!on||active}"
"function updateControls(){const on=bleReady&&bleAuthed;"
"for(const id of ['feed_button','medicine_button','play_button','clean_button','focus_button',"
"'companion_button','standby_button','save_button','restart_button','ota_button','ota_cancel_button'])"
"{const b=$(id);if(b)b.disabled=!on}"
"if($('admin_token'))$('admin_token').disabled=!bleReady;"
"if($('token_button'))$('token_button').disabled=!bleReady;"
"document.querySelectorAll('[data-lock]').forEach(s=>{const unlocked=s.dataset.lock==='ble'?bleReady:on;"
"s.classList.toggle('locked',!unlocked);s.inert=!unlocked});"
"const cs=$('conn_state');if(cs){cs.textContent=!bleReady?'未连接':on?'已连接 · 已解锁':'已连接 · 待解锁';"
"cs.className='pill '+(on?'on':bleReady?'warn':'off')}"
"const sb=$('statusbar');if(sb)sb.dataset.state=!bleReady?'off':on?'on':'warn';updatePhaseControls()}"
"function onEvent(e){const v=new Uint8Array(e.target.value.buffer);"
"if(v[0]===0){bleAuthed=v[1]===0;const p=pending[0];if(p){delete pending[0];"
"if(bleAuthed)p.ok(v[2]);else p.reject(new Error('守窗令牌不对'))}updateControls();return}"
"const p=pending[v[0]];if(!p)return;delete pending[v[0]];"
"if(v[1]===0)p.ok(v[2]);else p.reject(new Error(EN[v[2]]||('错误 '+v[2])))}"
"function waitEvent(op){return new Promise((resolve,reject)=>{pending[op]={ok:resolve,reject};"
"setTimeout(()=>{if(pending[op]){delete pending[op];reject(new Error('蓝牙响应超时'))}},5000)})}"
"async function verifyToken(){const t=$('admin_token').value.trim();"
"if(!bleReady){setMsg('请先连接小窗（BLE）');return}"
"if(!t){setMsg('请先填写守窗令牌');return}"
"try{const p=waitEvent(0);await chars.token.writeValue(new TextEncoder().encode(t));await p}"
"catch(e){bleAuthed=false;updateControls();setMsg('守窗令牌不对，请从串口 token 确认后重试');return}"
"bleAuthed=true;sessionStorage.setItem('deskpal_token',t);updateControls();"
"setMsg('令牌已通过，现在可以照顾小窗了');"
"try{await loadConfig()}catch(e){}try{await refresh()}catch(e){}}"

"async function connectBle(){try{if(!navigator.bluetooth)throw new Error('请使用 Chrome/Edge 浏览器');"
"device=await navigator.bluetooth.requestDevice({filters:[{name:'DeskPal'}],optionalServices:[SVC]});"
"server=await device.gatt.connect();svc=await server.getPrimaryService(SVC);"
"for(const k of Object.keys(C))chars[k]=await svc.getCharacteristic(C[k]);"
"chars.event.addEventListener('characteristicvaluechanged',onEvent);await chars.event.startNotifications();"
"device.addEventListener('gattserverdisconnected',()=>{bleReady=false;bleAuthed=false;updateControls();setMsg('小窗断开了，请重新连接小窗（BLE）')});"
"bleReady=true;bleAuthed=false;"
"const token=sessionStorage.getItem('deskpal_token')||'';"
"if(token)$('admin_token').value=token;"
"updateControls();await refresh();"
"if(token){setMsg('已连接，正在验证守窗令牌…');await verifyToken()}"
"else setMsg('已连接小窗。请填写守窗令牌并点「验证令牌」解锁操作')"
"}catch(e){setMsg(e.message)}}"

"function decode(v){return JSON.parse(new TextDecoder().decode(new Uint8Array(v.buffer)))}"
"async function readChar(name){return decode(await chars[name].readValue())}"
"async function fetchOnly(path,options){const token=sessionStorage.getItem('deskpal_token')||'';"
"const headers={'Content-Type':'application/json'};if(token)headers.Authorization='Bearer '+token;"
"const r=await fetch(path,{...options,headers});let data={};try{data=await r.json()}catch(e){}"
"if(!r.ok)throw new Error(data.error||('HTTP '+r.status));return data}"
"async function api(path,options={}){const method=options.method||'GET';"
"const body=options.body?JSON.parse(options.body):null;"
"if(path.startsWith('/api/ota'))return fetchOnly(path,options);"
"if(!bleReady)throw new Error('请先点「连接小窗（BLE）」');"
"if(path==='/api/status')return await readChar('json');"
"if(path==='/api/config'&&method==='GET')return await readChar('config');"
"if(!bleAuthed)throw new Error('请先填写守窗令牌');"
"if(path==='/api/config'){await chars.config.writeValue(new TextEncoder().encode(JSON.stringify(body)));await waitEvent(0x06);return {saved:true}}"
"const map={'/api/timer/focus':[0x20,()=>[0x20,body&&body.continuous?1:0]],"
"'/api/timer/companion':[0x21,null],'/api/timer/standby':[0x22,null],'/api/restart':[0x40,null],"
"'/api/pet/legacy':[0x50,null],'/api/pet/feed':[0x10,null],'/api/pet/play':[0x11,null],"
"'/api/pet/clean':[0x12,null],'/api/pet/medicine':[0x13,null]};"
"const m=map[path];if(!m)throw new Error('未知 BLE 操作 '+path);"
"const op=m[0];const p=waitEvent(op);await chars.control.writeValue(new Uint8Array(m[1]?m[1]():[op]));"
"const detail=await p;return {applied:true,result:RN[detail]||'rejected'}}"

"const WX={clear:'☀️ 晴空',cloudy:'☁️ 多云',rain:'🌧️ 细雨',snow:'❄️ 飘雪'};"
"const PM={companion:'陪伴中',focus:'专注心流',break:'休息窗口',celebrate:'庆祝时刻',standby:'窗边安睡'};"
"const ST={baby:'嫩芽期',child:'抽叶期',teen:'含苞期',adult:'盛放期'};"
"const PER={growing:'成长中',scholar:'学霸橘',foodie:'干饭橘',cuddly:'粘人橘',night_owl:'夜猫橘'};"
"const QRK={none:'安安静静的日常',lucky_snack:'捡到幸运果',playful_day:'今天特别想玩',cozy_day:'很乖很省粮',study_spark:'窗边灵感满满'};"
"const HINT={scholar:'最近陪你专注了好多轮，我好像越来越喜欢安静翻书了。',foodie:'总能闻到你投喂的暖香，肚子里一直暖乎乎的。',cuddly:'你每次顺手逗我的时候，窗台都像亮起来一样。',night_owl:'最近总陪你在台灯下忙到很晚，我也开始喜欢夜晚的星星了。'};"
"const CARE={baby:{feed:'滴暖光露',play:'轻逗嫩芽',clean:'擦拭花盆',med:'放星光糖'},"
"child:{feed:'放一颗果粒',play:'放个小球',clean:'擦亮草坡',med:'放晚安糖'},"
"teen:{feed:'递一颗果粒',play:'抛个小球',clean:'拂去草屑',med:'放晚安糖'},"
"adult:{feed:'分享果粒',play:'陪它玩球',clean:'整理窗台',med:'备好晚安糖'},"
"golden:{feed:'分它一颗',play:'陪它坐会儿',clean:'拂亮窗台',med:'递上晚安糖'}};"
"function bc(v){return v<30?'#f58a8a':v<60?'#f5d07f':'#5ef2b0'}"
"function cdTxt(name,s){return s>0?`${name} (${Math.ceil(s/60)}m)`:name}"
"const EVJ=['','窗外飞过一只蝴蝶，我追着它的小影子开心了好一会儿。','我把小水碗打翻了，正在窗台上收拾水花。','半夜被雷声惊醒了一下，赶紧往窗边靠了靠。','捡到一片好看的落叶，想留给你看看。','今天有点没力气，懒懒地不太想动。','突然很想去玩球，你回来时陪我拨弄两下吧。','刚才打了个盹，梦见你了。','把窗台的花挪了个位置，觉得这样更好看。'];"
"function evLine(ev){return (ev>=1&&ev<=8)?EVJ[ev]:''}"
"const MKJ={1:'记得你放的暖光果粒，',2:'记得你陪我玩过球，',3:'记得你帮我把窗台擦得亮亮的，',4:'记得你喂我吃过晚安糖，',5:'昨晚陪你在台灯下专注到挺晚的，',6:'好久不见你之后你还记得回来看我，',7:'那天我长大了一点点，',8:'前阵子不舒服过，还好你照顾了我，',9:'被你治好的那天我一直记得，',10:'我们一起听过窗外的雨声，',11:'我们一起看过窗外飘雪的样子，'};"
"function journalReason(s){const m=s.mood;if(!m)return '';"
"const ev=evLine(m.ev)||'';const mk=MKJ[m.mk]||'';const md=(typeof m.md==='number')?m.md:0;"
"const ago=md===0?'今天':(md===1?'昨天':`${md} 天前`);"
"if(mk&&ev)return `${ev}（${ago}的事我记得清清楚楚）`;"
"if(ev)return ev;if(mk)return `${mk}现在想起来还暖暖的。`;return ''}"
"function renderJournal(s){const p=s.p;const lines=[];"
"const hr=parseInt((s.lt||'14:00').slice(0,2),10);"
"if(hr>=6&&hr<=10)lines.push('早安！窗外刚透出浅青色的光，新的一天我们慢慢来。');"
"else if(hr>=17&&hr<=19)lines.push('天边染成了和我一样的橘粉色，今天也辛苦啦。');"
"else if(hr>=20||hr<=5)lines.push('夜深啦，台灯下的星星在眨眼，我陪着你，但也别太累哦。');"
"else lines.push('午后的光落在窗台上暖洋洋的，我就在桌角安安静静陪着你。');"
"if(p.si)lines.push('今天有点没力气打了个小喷嚏，吃颗晚安糖或睡一觉就会好起来的。');"
"else if(p.lo)lines.push('在窗边发了半天呆，你忙完的时候记得回来看看我呀。');"
"else if(p.en)lines.push('肚子暖暖的、心情亮亮的，现在陪你专注效率一定超棒！');"
"if(p.st==='baby')lines.push('我正乖乖待在暖陶花盆里，好奇地打量着你的书桌呢。');"
"else if(p.st==='child')lines.push('从花盆里滚出来以后，草坡上的微风吹起来好舒服呀！');"
"else if(p.st==='teen'&&p.leading_trait&&HINT[p.leading_trait])lines.push(HINT[p.leading_trait]);"
"if(s.wx==='rain')lines.push(p.st==='baby'?'窗外下起细雨啦，我在温暖的小花盆里听着雨声陪你。':'窗外下着细雨，我撑起小荷叶伞在草坡上陪你。');"
"else if(s.wx==='snow')lines.push('窗外飘起了轻轻的雪花，书桌这边却暖洋洋的呢。');"
"if([7,30,100].includes(p.age))lines.push(`今天是我们一起守窗的第 ${p.age} 天，谢谢你一直留在这里。`);"
"const reason=journalReason(s);if(reason)lines.push(reason);"
"$('journal_box').innerHTML=lines.slice(0,3).map(t=>`<p>${t}</p>`).join('')+`<p class=sig>—— ${petName}</p>`}"
"function renderSlices(s){const p=s.p;const rk={baby:0,child:1,teen:2,adult:3}[p.st]||0;"
"const streak=(s.t&&s.t.sk)||0;"
"const list=["
"['🌱 初遇嫩芽',true,'第一天滚进你的桌面小窗，请多指教。'],"
"['🍃 抽叶微光',rk>=1,'吸收了最初的几束专注微光，我长出大叶子啦。'],"
"['🌼 含苞待放',rk>=2,'叶子旁边鼓起了一个小秘密，好像快要开花了。'],"
"['🌸 盛放橘花',rk>=3,'谢谢你一路陪我长大，这朵小白花是专门为你开的。'],"
"['☀️ 晨露暖阳',p.fc>=5,'安静专注的 25 分钟，在窗边凝成了甜丝丝的暖光露。'],"
"['🔥 七日星火',streak>=7,'连续七天都有微光准时亮起，窗台变得好暖和。'],"
"['💝 心有灵犀',p.b>=200,'不用说话，我好像也越来越懂你的节奏了。'],"
"['🌟 流金满愿',p.b>=1000||p.fc>=50,'和你一起度过的每一刻，都在发光。']];"
"$('slices_grid').innerHTML=list.map(([t,on,d])=>`<div class=\"slice${on?' on':''}\"><div class=slice-t>${t}</div><div class=slice-d>${on?d:'等待那段时光到来…'}</div></div>`).join('');"
"let lg='';if(p.go)lg+=`<div class=journal><p>✨ 已进入「流金期 · 慢生活模式」！你可以让它一直留在桌角，也可以自愿留下一颗时光籽。</p><button id=legacy_btn>留下一颗时光籽（开启第 ${genNum+1} 代）</button></div>`;"
"if(legacyLog)lg+=`<div class=sub>📖 家族时光纪念册（第 ${genNum} 代）：${legacyLog}</div>`;"
"$('legacy_box').innerHTML=lg;"
"if($('legacy_btn'))$('legacy_btn').onclick=async()=>{if(!confirm('确定把这一代录入家族时光纪念册，并用新嫩芽开启下一代陪伴吗？'))return;"
"try{await api('/api/pet/legacy',{method:'POST',body:'{}'});setMsg('时光籽已种下，新嫩芽滚进小窗啦');await loadConfig();await refresh()}catch(e){setMsg(e.message)}}}"

"async function loadConfig(){const c=await api('/api/config');$('wifi_ssid').value=c.wifi_ssid||'';"
"$('brightness').value=c.brightness;$('brightness_value').textContent=c.brightness;"
"$('daily_goal').value=c.daily_goal||4;petName=c.pet_name||'Tangerine';"
"genNum=c.generation||1;legacyLog=c.legacy_log||'';"
"$('pet_name').value=petName;$('hero_name').textContent=petName;"
"$('wake_hour').value=c.wake_hour!=null?c.wake_hour:8;"
"$('sleep_hour').value=c.sleep_hour!=null?c.sleep_hour:22;"
"$('accessory').value=String(c.accessory||0);$('ota_url').value=c.ota_url||'';"
"$('weather_lat').value=c.weather_lat||'';$('weather_lon').value=c.weather_lon||'';"
"const wp=$('weather_preset');let matched='';"
"for(const o of wp.options){const p=o.value.split('|');if(p.length===3&&p[1]===c.weather_lat&&p[2]===c.weather_lon)matched=o.value;}"
"wp.value=matched||(c.weather_lat?'custom':'')}"

"async function refresh(){try{const s=await api('/api/status');$('preview').textContent=JSON.stringify(s,null,2);"
"if(s.p){const p=s.p;const ph=(s.t&&s.t.ph)||'companion';phaseNow=ph;satietyNow=p.sa;updatePhaseControls();"
"$('hero_stage').textContent=p.go?'流金期':(ST[p.st]||p.st);$('hero_phase').textContent=PM[ph]||ph;"
"$('hero_sub').textContent=`已相伴 ${p.age} 天 · 亲密共鸣 ${p.b}/1000 · ${PER[p.pr]||p.pr}`;"
"const wxTag=s.wv?`<span class=tag>${WX[s.wx]||s.wx}${s.wt>-100?' · '+s.wt+'°C':''}</span>`:'';"
"$('pet_tags').innerHTML=`<span class=tag>${QRK[p.q]||p.q}</span><span class=tag>累计专注 ${p.fc} 轮</span><span class=tag>连胜 ${(s.t&&s.t.sk)||0} 天</span>${wxTag}`;"
"$('pet_bars').innerHTML=[['饱食',p.sa],['健康',p.h],['心情',p.mo],['清洁',p.hy]].map(([k,v])=>`<div class=bar-box><div class=bar-top><span>${k}</span><span>${v}%</span></div><div class=track><div class=fill style=\"width:${v}%;background:${bc(v)}\"></div></div></div>`).join('');"
"$('pet_summary').textContent=`暖光果粒 ${p.f} · 晚安糖 ${p.md} · 成长光露 ${p.x} XP${p.en?' · 元气满满':''}${p.lo?' · 趴窗想你了':''}`;"
"const care=CARE[p.go?'golden':(p.st||'adult')]||CARE.adult;"
"$('feed_button').textContent=cdTxt(care.feed,p.fcd);"
"$('medicine_button').textContent=cdTxt(care.med,p.mcd);"
"$('play_button').textContent=cdTxt(care.play,p.pcd);"
"$('clean_button').textContent=cdTxt(care.clean,p.ccd);"
"renderJournal(s);renderSlices(s)}}catch(e){$('preview').textContent=e.message;"
"$('pet_summary').textContent=bleReady?('状态读取失败：'+e.message):'请先点「连接小窗（BLE）」，再读取状态';}}"

"$('connect_button').onclick=connectBle;"
"$('admin_token').value=sessionStorage.getItem('deskpal_token')||'';"
"$('admin_token').oninput=()=>{if(bleAuthed){bleAuthed=false;updateControls();setMsg('令牌已修改，请重新点「验证令牌」')}};"
"$('token_button').onclick=verifyToken;"
"$('admin_token').addEventListener('keydown',e=>{if(e.key==='Enter'){e.preventDefault();verifyToken()}});"
"$('brightness').oninput=()=>{$('brightness_value').textContent=$('brightness').value};"
"$('accessory').onchange=()=>{setMsg('已选好配饰，点「保存设置」让它戴上')};"
"$('continuous_focus').onchange=()=>{setMsg($('continuous_focus').checked?'已勾选连续专注':'已改回单轮专注')};"
"$('save_button').onclick=async()=>{try{await api('/api/config',{method:'POST',body:JSON.stringify({"
"wifi_ssid:$('wifi_ssid').value,wifi_password:$('wifi_password').value,"
"clear_wifi_password:$('clear_wifi_password').checked,brightness:Number($('brightness').value),"
"daily_goal:Number($('daily_goal').value),pet_name:$('pet_name').value,"
"wake_hour:Number($('wake_hour').value),sleep_hour:Number($('sleep_hour').value),"
"accessory:Number($('accessory').value),ota_url:$('ota_url').value,"
"weather_city:($('weather_preset').value.includes('|')?$('weather_preset').value.split('|')[0]:''),"
"weather_lat:$('weather_lat').value.trim(),weather_lon:$('weather_lon').value.trim()})});"
"setMsg('小屋设置已保存');$('wifi_password').value='';await loadConfig();await refresh()}"
"catch(e){setMsg(e.message)}};"
"$('focus_button').onclick=async()=>{try{const continuous=$('continuous_focus').checked;const warm=satietyNow<30;"
"await api('/api/timer/focus',{method:'POST',body:JSON.stringify({continuous})});"
"setMsg(warm?(continuous?'已开启连续专注，先给它一口暖光，我陪着你':'已开启专注心流，先给它一口暖光，我就在桌角陪你'):(continuous?'已开启连续专注，我陪着你':'已开启专注心流，我就在桌角陪你'));await refresh()}catch(e){setMsg(e.message)}};"
"$('companion_button').onclick=async()=>{try{const wasFocus=phaseNow==='focus'||phaseNow==='celebrate'||phaseNow==='break';"
"await api('/api/timer/companion',{method:'POST',body:'{}'});"
"setMsg(wasFocus?'已结束专注，回到窗边陪伴':'已回到窗边陪伴模式');await refresh()}catch(e){setMsg(e.message)}};"
"$('standby_button').onclick=async()=>{try{await api('/api/timer/standby',{method:'POST',body:'{}'});"
"setMsg('晚安，明天窗光亮起时再见');await refresh()}catch(e){setMsg(e.message)}};"
"async function petAction(name){try{const r=await api('/api/pet/'+name,{method:'POST',body:'{}'});"
"setMsg(r.result==='overfed'?'肚肚已经圆滚滚啦，先歇一会儿吧':(r.result==='ok'?'它开心地晃了晃叶子':'现在还不需要哦'));await refresh()}"
"catch(e){setMsg(e.message)}}"
"$('feed_button').onclick=()=>petAction('feed');"
"$('medicine_button').onclick=()=>petAction('medicine');"
"$('play_button').onclick=()=>petAction('play');"
"$('clean_button').onclick=()=>petAction('clean');"
"$('restart_button').onclick=async()=>{try{await api('/api/restart',{method:'POST',body:'{}'});"
"setMsg('正在重启小屋…')}catch(e){setMsg(e.message)}};"
"$('ota_button').onclick=async()=>{try{const url=$('ota_url').value.trim();if(!url)throw new Error('请填写固件更新地址');"
"const r=await api('/api/ota',{method:'POST',body:JSON.stringify({url})});"
"setMsg(r.message||'已开始更新');await refresh()}catch(e){setMsg(e.message)}};"
"$('ota_cancel_button').onclick=async()=>{try{await api('/api/ota/cancel',{method:'POST',body:'{}'});"
"setMsg('已取消更新');await refresh()}catch(e){setMsg(e.message)}};"
"setInterval(()=>{if(bleReady)refresh()},3000);updateControls();setMsg('请先连接小窗（BLE）');</script></body></html>";

static void security_headers(httpd_req_t *request)
{
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    httpd_resp_set_hdr(request, "X-Content-Type-Options", "nosniff");
    httpd_resp_set_hdr(request, "X-Frame-Options", "DENY");
    httpd_resp_set_hdr(request, "Referrer-Policy", "no-referrer");
    httpd_resp_set_hdr(request, "Content-Security-Policy",
                       "default-src 'self'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; connect-src 'self'");
}

static esp_err_t send_json(httpd_req_t *request, cJSON *json)
{
    char *text = cJSON_PrintUnformatted(json);
    cJSON_Delete(json);
    if (!text) {
        httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "allocation failed");
        return ESP_FAIL;
    }
    security_headers(request);
    httpd_resp_set_type(request, "application/json; charset=utf-8");
    esp_err_t err = httpd_resp_send(request, text, HTTPD_RESP_USE_STRLEN);
    free(text);
    return err;
}

static esp_err_t send_error(httpd_req_t *request, int status, const char *message)
{
    cJSON *root = cJSON_CreateObject();
    if (root) cJSON_AddStringToObject(root, "error", message);
    httpd_resp_set_status(request, status == 400 ? "400 Bad Request" :
                                  status == 401 ? "401 Unauthorized" :
                                  status == 404 ? "404 Not Found" :
                                  status == 405 ? "405 Method Not Allowed" :
                                  status == 408 ? "408 Request Timeout" :
                                  status == 409 ? "409 Conflict" :
                                  status == 411 ? "411 Length Required" :
                                  status == 413 ? "413 Payload Too Large" :
                                  status == 415 ? "415 Unsupported Media Type" :
                                  "500 Internal Server Error");
    return send_json(request, root);
}

static bool json_depth_ok(const char *json, size_t len)
{
    int depth = 0;
    bool in_string = false, escaped = false;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)json[i];
        if (in_string) {
            if (escaped) escaped = false;
            else if (c == '\\') escaped = true;
            else if (c == '"') in_string = false;
            continue;
        }
        if (c == '"') in_string = true;
        else if (c == '{' || c == '[') {
            if (++depth > 8) return false;
        } else if (c == '}' || c == ']') {
            if (--depth < 0) return false;
        }
    }
    return depth == 0 && !in_string && !escaped;
}

static esp_err_t reject_oversized_body(httpd_req_t *request)
{
    if (httpd_req_get_hdr_value_len(request, "Transfer-Encoding") == 0 &&
        request->content_len <= HTTP_BODY_MAX) return ESP_OK;
    esp_err_t result = send_error(request,
        httpd_req_get_hdr_value_len(request, "Transfer-Encoding") != 0 ? 411 : 413,
        httpd_req_get_hdr_value_len(request, "Transfer-Encoding") != 0 ?
            "Transfer-Encoding is not supported" : "JSON body too large");
    int sockfd = httpd_req_to_sockfd(request);
    if (sockfd >= 0) httpd_sess_trigger_close(s_server, sockfd);
    return result;
}

static bool token_equal(const char *a, const char *b)
{
    size_t la = strlen(a), lb = strlen(b);
    unsigned char diff = (unsigned char)(la ^ lb);
    for (size_t i = 0; i < la || i < lb; i++) {
        unsigned char ca = i < la ? (unsigned char)a[i] : 0;
        unsigned char cb = i < lb ? (unsigned char)b[i] : 0;
        diff |= ca ^ cb;
    }
    return diff == 0;
}

static esp_err_t require_admin(httpd_req_t *request)
{
    companion_config_t config;
    if (companion_config_get(&config) != ESP_OK || config.admin_token[0] == '\0')
        return send_error(request, 401, "admin token required");
    size_t length = httpd_req_get_hdr_value_len(request, "Authorization");
    char header[COMPANION_ADMIN_TOKEN_MAX + 16];
    if (length < 7 || length >= sizeof(header) ||
        httpd_req_get_hdr_value_str(request, "Authorization", header, sizeof(header)) != ESP_OK ||
        strncmp(header, "Bearer ", 7) != 0 ||
        !token_equal(header + 7, config.admin_token)) {
        httpd_resp_set_hdr(request, "WWW-Authenticate", "Bearer");
        return send_error(request, 401, "invalid admin token");
    }
    return ESP_OK;
}

static cJSON *read_json_body(httpd_req_t *request)
{
    if (httpd_req_get_hdr_value_len(request, "Transfer-Encoding") != 0) {
        send_error(request, 411, "Transfer-Encoding is not supported");
        return NULL;
    }
    size_t length = request->content_len;
    if (length == 0) {
        send_error(request, 411, "JSON body required");
        return NULL;
    }
    if (length > HTTP_BODY_MAX) {
        send_error(request, 413, "JSON body too large");
        return NULL;
    }
    size_t type_len = httpd_req_get_hdr_value_len(request, "Content-Type");
    char content_type[64];
    if (type_len == 0 || type_len >= sizeof(content_type) ||
        httpd_req_get_hdr_value_str(request, "Content-Type", content_type, sizeof(content_type)) != ESP_OK ||
        strncasecmp(content_type, "application/json", 16) != 0) {
        send_error(request, 415, "Content-Type must be application/json");
        return NULL;
    }
    char *body = malloc(length + 1);
    if (!body) {
        send_error(request, 500, "out of memory");
        return NULL;
    }
    size_t received = 0;
    int64_t deadline = esp_timer_get_time() + HTTP_BODY_TIMEOUT_US;
    while (received < length) {
        if (esp_timer_get_time() >= deadline) {
            free(body);
            send_error(request, 408, "request body timeout");
            return NULL;
        }
        int count = httpd_req_recv(request, body + received, length - received);
        if (count <= 0) {
            free(body);
            send_error(request, 400, "incomplete request body");
            return NULL;
        }
        received += (size_t)count;
    }
    body[length] = '\0';
    if (memchr(body, '\0', length) || !json_depth_ok(body, length)) {
        free(body);
        send_error(request, 400, "invalid JSON");
        return NULL;
    }
    const char *end = NULL;
    cJSON *root = cJSON_ParseWithLengthOpts(body, length + 1, &end, true);
    if (!root || !cJSON_IsObject(root)) {
        cJSON_Delete(root);
        free(body);
        send_error(request, 400, "JSON object required");
        return NULL;
    }
    while (end && *end && isspace((unsigned char)*end)) end++;
    if (!end || *end != '\0') {
        cJSON_Delete(root);
        free(body);
        send_error(request, 400, "invalid JSON");
        return NULL;
    }
    free(body);
    return root;
}

static esp_err_t root_handler(httpd_req_t *request)
{
    security_headers(request);
    httpd_resp_set_type(request, "text/html; charset=utf-8");
    return httpd_resp_send(request, HTML_PAGE, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t ota_post_handler(httpd_req_t *request)
{
    esp_err_t preflight = reject_oversized_body(request);
    if (preflight != ESP_OK) return preflight;
    esp_err_t auth = require_admin(request);
    if (auth != ESP_OK) return auth;
    cJSON *root = read_json_body(request);
    if (!root) return ESP_OK;
    const cJSON *url = cJSON_GetObjectItemCaseSensitive(root, "url");
    esp_err_t result = ESP_ERR_INVALID_ARG;
    if (cJSON_IsString(url) && url->valuestring) result = pad_ota_start(url->valuestring);
    cJSON_Delete(root);
    if (result != ESP_OK) return send_error(request, result == ESP_ERR_INVALID_ARG ? 400 : 409,
                                            result == ESP_ERR_INVALID_ARG ? "invalid URL" : "OTA is busy or unsupported");
    cJSON *response = cJSON_CreateObject();
    cJSON_AddBoolToObject(response, "accepted", true);
    cJSON_AddStringToObject(response, "message", "OTA accepted");
    return send_json(request, response);
}

static esp_err_t ota_cancel_handler(httpd_req_t *request)
{
    esp_err_t preflight = reject_oversized_body(request);
    if (preflight != ESP_OK) return preflight;
    esp_err_t auth = require_admin(request);
    if (auth != ESP_OK) return auth;
    esp_err_t result = pad_ota_cancel();
    if (result != ESP_OK) return send_error(request, 409, "OTA is not active");
    cJSON *response = cJSON_CreateObject();
    cJSON_AddBoolToObject(response, "accepted", true);
    return send_json(request, response);
}

void companion_provisioning_start(void)
{
    if (s_server) return;
    httpd_ssl_config_t config = HTTPD_SSL_CONFIG_DEFAULT();
    config.httpd.stack_size = 12288;
    config.httpd.recv_wait_timeout = 2;
    config.httpd.send_wait_timeout = 5;
    /* Browsers open several sockets at once (speculative preconnect, favicon,
     * parallel fetches). With a single slot the extra connections are accepted
     * and then dropped without a response, which the browser reports as
     * ERR_SOCKET_NOT_CONNECTED and which also blocks concurrent clients. */
    config.httpd.max_open_sockets = 3;
    config.httpd.lru_purge_enable = true;
    config.httpd.max_uri_handlers = 3;
    /* mbedtls PEM parsing requires the length to include the trailing NUL,
     * so pass the full array size. The generated header ends both arrays with
     * an explicit 0x00, and a plain string literal carries an implicit one. */
    config.servercert = admin_server_cert;
    config.servercert_len = sizeof(admin_server_cert);
    config.prvtkey_pem = admin_server_key;
    config.prvtkey_len = sizeof(admin_server_key);
    if (httpd_ssl_start(&s_server, &config) != ESP_OK) {
        ESP_LOGE(TAG, "HTTPS server start failed");
        return;
    }
    httpd_uri_t root = {.uri = "/", .method = HTTP_GET, .handler = root_handler};
    httpd_uri_t ota = {.uri = "/api/ota", .method = HTTP_POST, .handler = ota_post_handler};
    httpd_uri_t ota_cancel = {.uri = "/api/ota/cancel", .method = HTTP_POST, .handler = ota_cancel_handler};
    httpd_register_uri_handler(s_server, &root);
    httpd_register_uri_handler(s_server, &ota);
    httpd_register_uri_handler(s_server, &ota_cancel);
    ESP_LOGI(TAG, "settings HTTPS server started");
}
