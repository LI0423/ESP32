#include "provisioning.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "cJSON.h"
#include "admin_cert.h"
#include "companion_model.h"
#include "deskpal_service.h"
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
"<!doctype html><html lang=\"zh-CN\"><head><meta charset=\"utf-8\">"
"<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
"<title>时光橘小屋 · DeskPal</title><style>"
":root{color-scheme:dark;--bg:#0d1526;--panel:#152038;--edge:#2a3c63;"
"--text:#ffecd6;--muted:#a8b8d0;--accent:#f5d07f;--tangerine:#ee873d;--ok:#5ef2b0;--rose:#f58a8a}"
"*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--text);"
"font:15px/1.5 system-ui,-apple-system,sans-serif}main{max-width:640px;margin:auto;padding:22px 16px 52px}"
"h1{font-size:24px;margin:0 0 4px;display:flex;align-items:center;gap:10px;flex-wrap:wrap}"
"h2{font-size:17px;margin:0 0 14px;color:var(--accent)}"
".sub{color:var(--muted);font-size:13px;margin:6px 0 12px}.card{background:var(--panel);"
"border:1px solid var(--edge);border-radius:16px;padding:18px 20px;margin:14px 0}"
".pill{font-size:12px;background:#26375c;color:var(--accent);border:1px solid var(--edge);"
"border-radius:999px;padding:3px 10px;font-weight:600}"
"label{display:block;color:var(--muted);font-size:13px;margin:11px 0 5px}"
"input,select{width:100%;background:#0c1426;color:var(--text);border:1px solid var(--edge);"
"border-radius:10px;padding:10px;font:inherit}input[type=range]{padding:0}"
".row{display:flex;align-items:center;gap:10px;flex-wrap:wrap}.check{display:flex;gap:8px;"
"align-items:center;color:var(--muted);margin-top:10px}.check input{width:auto}"
"button{border:0;border-radius:10px;padding:10px 15px;background:var(--tangerine);"
"color:#1b0f05;font-weight:700;cursor:pointer;margin:4px 4px 4px 0}"
"button.secondary{background:#24355a;color:var(--text)}"
"pre{white-space:pre-wrap;word-break:break-word;background:#091020;border:1px solid var(--edge);"
"border-radius:10px;padding:12px;max-height:260px;overflow:auto;font-size:12px;color:#b9c9e0}"
"#message{min-height:22px;color:var(--accent);font-size:13px;margin-top:8px}"
".tags{display:flex;gap:8px;flex-wrap:wrap;margin:6px 0 12px}"
".tag{background:#1c2b4d;border:1px solid var(--edge);border-radius:999px;padding:4px 10px;font-size:12px}"
".bars{display:grid;grid-template-columns:1fr 1fr;gap:10px;margin:10px 0 14px}"
".bar-box{background:#0c1426;border:1px solid var(--edge);border-radius:10px;padding:8px 10px}"
".bar-top{display:flex;justify-content:space-between;font-size:12px;color:var(--muted);margin-bottom:6px}"
".track{height:7px;background:#1a2748;border-radius:999px;overflow:hidden}"
".fill{height:100%;border-radius:999px;transition:width .25s}"
".journal{background:#101a30;border-left:3px solid var(--accent);border-radius:8px;padding:12px 14px;margin:8px 0}"
".journal p{margin:0 0 6px;font-size:14px}.journal .sig{text-align:right;color:var(--muted);font-size:12px;margin:0}"
".slices{display:grid;grid-template-columns:1fr 1fr;gap:10px}"
".slice{background:#0c1426;border:1px solid var(--edge);border-radius:12px;padding:10px 12px;opacity:.45}"
".slice.on{opacity:1;border-color:#7d6838;background:#18233a}"
".slice-t{font-weight:700;font-size:13px;color:var(--accent);margin-bottom:3px}"
".slice-d{font-size:12px;color:var(--muted);line-height:1.4}"
"details summary{cursor:pointer;color:var(--muted);font-size:13px;padding:4px 0}</style></head><body><main>"
"<h1><span id=\"hero_name\">Tangerine</span> <span id=\"hero_stage\" class=\"pill\">嫩芽期</span> <span id=\"hero_phase\" class=\"pill\">陪伴中</span></h1>"
"<div class=\"row\"><button id=\"connect_button\">连接小窗（BLE）</button></div>"
"<div class=\"sub\" id=\"hero_sub\">桌面微光窗 · 守窗人的手账与调光旋钮</div>"
"<div class=\"card\"><h2>时光手账</h2>"
"<div id=\"journal_box\" class=\"journal\"><p>正在倾听窗边的声音…</p></div></div>"
"<div class=\"card\"><h2>状态与照护</h2>"
"<div id=\"pet_tags\" class=\"tags\"></div>"
"<div id=\"pet_bars\" class=\"bars\"></div>"
"<div id=\"pet_summary\" class=\"sub\">正在读取时光橘状态…</div>"
"<div class=\"row\"><button id=\"feed_button\">喂食</button>"
"<button id=\"play_button\">陪玩</button>"
"<button id=\"clean_button\" class=\"secondary\">擦窗清洁</button>"
"<button id=\"medicine_button\" class=\"secondary\">晚安糖</button></div>"
"<div class=\"sub\">你的专注会凝成暖光露与小果粒；休息窗口喂食或陪玩会有额外惊喜。它永远不会离开你。</div></div>"
"<div class=\"card\"><h2>专注与陪伴</h2>"
"<label class=\"check\"><input id=\"continuous_focus\" type=\"checkbox\"> 连续专注（休息结束后自动续下一轮）</label>"
"<div class=\"row\"><button id=\"focus_button\">开始专注</button>"
"<button id=\"companion_button\" class=\"secondary\">返回陪伴</button>"
"<button id=\"standby_button\" class=\"secondary\">今晚先安睡</button></div>"
"<div class=\"sub\">平时静静处于陪伴模式；开始专注后默认单轮休息结束自动返回陪伴，今晚安睡会保持到下一个起床时间。</div></div>"
"<div class=\"card\"><h2>窗边时光切片</h2>"
"<div id=\"slices_grid\" class=\"slices\"></div>"
"<div id=\"legacy_box\" style=\"margin-top:14px\"></div></div>"
"<div class=\"card\"><h2>小屋设置与换装</h2>"
"<label for=\"admin_token\">守窗令牌（首次从串口日志获取）</label>"
"<input id=\"admin_token\" type=\"password\" maxlength=\"64\" autocomplete=\"off\">"
"<label for=\"pet_name\">时光橘昵称</label>"
"<input id=\"pet_name\" maxlength=\"16\" placeholder=\"Tangerine\" autocomplete=\"off\">"
"<label for=\"accessory\">配饰换装</label>"
"<select id=\"accessory\">"
"<option value=\"0\">自动（随性格与成长）</option><option value=\"1\">不佩戴</option>"
"<option value=\"2\">学霸圆眼镜</option><option value=\"3\">迷你厨师帽</option>"
"<option value=\"4\">柔软睡帽</option><option value=\"5\">元气蝴蝶结</option>"
"<option value=\"6\">金色小皇冠</option><option value=\"7\">酷炫墨镜</option></select>"
"<div class=\"row\"><div style=\"flex:1\"><label for=\"wake_hour\">起床时间（0–22 点）</label>"
"<input id=\"wake_hour\" type=\"number\" min=\"0\" max=\"22\" step=\"1\" value=\"8\"></div>"
"<div style=\"flex:1\"><label for=\"sleep_hour\">安睡时间（1–24 点）</label>"
"<input id=\"sleep_hour\" type=\"number\" min=\"1\" max=\"24\" step=\"1\" value=\"22\"></div></div>"
"<label for=\"brightness\">窗光亮度 <span id=\"brightness_value\">75</span>%</label>"
"<input id=\"brightness\" type=\"range\" min=\"5\" max=\"100\" value=\"75\">"
"<label for=\"daily_goal\">今日专注目标（轮，1–99）</label>"
"<input id=\"daily_goal\" type=\"number\" min=\"1\" max=\"99\" step=\"1\" value=\"4\">"
"<label for=\"weather_preset\">窗外天气共时（坐标仅用于查询天气，不用于其他用途）</label>"
"<select id=\"weather_preset\">"
"<option value=\"\">关闭（默认晴空）</option>"
"<option value=\"北京|39.9042|116.4074\">北京</option>"
"<option value=\"上海|31.2304|121.4737\">上海</option>"
"<option value=\"深圳|22.5431|114.0579\">深圳</option>"
"<option value=\"广州|23.1291|113.2644\">广州</option>"
"<option value=\"杭州|30.2741|120.1551\">杭州</option>"
"<option value=\"成都|30.5728|104.0668\">成都</option>"
"<option value=\"custom\">自定义经纬度</option></select>"
"<div class=\"row\"><div style=\"flex:1\"><label for=\"weather_lat\">纬度 Lat</label>"
"<input id=\"weather_lat\" maxlength=\"16\" placeholder=\"31.2304\" autocomplete=\"off\"></div>"
"<div style=\"flex:1\"><label for=\"weather_lon\">经度 Lon</label>"
"<input id=\"weather_lon\" maxlength=\"16\" placeholder=\"121.4737\" autocomplete=\"off\"></div></div>"
"<label for=\"wifi_ssid\">Wi-Fi SSID</label><input id=\"wifi_ssid\" maxlength=\"32\" autocomplete=\"off\">"
"<label for=\"wifi_password\">Wi-Fi 密码（留空保持已保存密码）</label>"
"<input id=\"wifi_password\" type=\"password\" maxlength=\"64\" autocomplete=\"new-password\">"
"<label class=\"check\"><input id=\"clear_wifi_password\" type=\"checkbox\"> 明确清除密码</label>"
"<label for=\"ota_url\">固件更新地址</label><input id=\"ota_url\" maxlength=\"256\" "
"placeholder=\"https://192.168.1.20/desktop_companion.bin\" autocomplete=\"off\">"
"<div class=\"row\" style=\"margin-top:14px\">"
"<button id=\"save_button\">保存设置</button>"
"<button id=\"restart_button\" class=\"secondary\">重启</button>"
"<button id=\"ota_button\" class=\"secondary\">OTA 更新</button>"
"<button id=\"ota_cancel_button\" class=\"secondary\">取消更新</button></div><div id=\"message\"></div></div>"
"<div class=\"card\"><details><summary>开发者调试信息 (JSON)</summary><pre id=\"preview\">{}</pre></details></div>"
"</main><script>const $=id=>document.getElementById(id);let petName='Tangerine',genNum=1,legacyLog='';"
"const SVC='01435653-0045-4c42-006c-61506b736544';"
"const C={status:'54415453-0045-4c42-006c-61506b736544',json:'4e534a53-0045-4c42-006c-61506b736544',"
"control:'4c525443-0045-4c42-006c-61506b736544',event:'544e5645-0045-4c42-006c-61506b736544',"
"token:'4e4b4f54-0045-4c42-006c-61506b736544',config:'464e4f43-0045-4c42-006c-61506b736544'};"
"let device,server,svc,bleReady=false,chars={},pending={};"
"const EN=['ok','它刚吃饱或玩累啦，等一会儿再试','窗台上的果粒没了，专注一会儿就有了',"
"'晚安糖用完了','它现在好好的，不需要药','它现在需要安静休息','肚肚已经圆滚滚啦，先歇一会儿吧',"
"'时间还没对好，稍等一下'];"
"const RN=['ok','cooldown','no_food','no_medicine','not_sick','too_sick','overfed','no_time'];"
"function setMsg(t){$('message').textContent=t}"
"function onEvent(e){const v=new Uint8Array(e.target.value.buffer);const p=pending[v[0]];if(!p)return;"
"delete pending[v[0]];if(v[1]===0)p.ok(v[2]);else p.reject(new Error(EN[v[2]]||('错误 '+v[2])))}"
"function waitEvent(op){return new Promise((resolve,reject)=>{pending[op]={ok:resolve,reject};"
"setTimeout(()=>{if(pending[op]){delete pending[op];reject(new Error('蓝牙响应超时'))}},5000)})}"

"async function connectBle(){try{if(!navigator.bluetooth)throw new Error('请使用 Chrome/Edge 浏览器');"
"device=await navigator.bluetooth.requestDevice({filters:[{name:'DeskPal'}],optionalServices:[SVC]});"
"server=await device.gatt.connect();svc=await server.getPrimaryService(SVC);"
"for(const k of Object.keys(C))chars[k]=await svc.getCharacteristic(C[k]);"
"chars.event.addEventListener('characteristicvaluechanged',onEvent);await chars.event.startNotifications();"
"device.addEventListener('gattserverdisconnected',()=>{bleReady=false;setMsg('小窗断开了，请重新连接小窗（BLE）')});"
"const token=sessionStorage.getItem('deskpal_token')||'';if(token)await chars.token.writeValue(new TextEncoder().encode(token));"
"bleReady=true;setMsg('已连上窗内小世界');await refresh()}catch(e){setMsg(e.message)}}"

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
"if(path==='/api/config'){if(method==='GET')return await readChar('config');"
"await chars.config.writeValue(new TextEncoder().encode(JSON.stringify(body)));await waitEvent(0x06);return {saved:true}}"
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
"function bc(v){return v<30?'#f58a8a':v<60?'#f5d07f':'#5ef2b0'}"
"function cdTxt(name,s){return s>0?`${name} (${Math.ceil(s/60)}m)`:name}"
"function renderJournal(s){const p=s.pet;const lines=[];"
"const hr=parseInt((s.local_time||'14:00').slice(0,2),10);"
"if(hr>=6&&hr<=10)lines.push('早安！窗外刚透出浅青色的光，新的一天我们慢慢来。');"
"else if(hr>=17&&hr<=19)lines.push('天边染成了和我一样的橘粉色，今天也辛苦啦。');"
"else if(hr>=20||hr<=5)lines.push('夜深啦，台灯下的星星在眨眼，我陪着你，但也别太累哦。');"
"else lines.push('午后的光落在窗台上暖洋洋的，我就在桌角安安静静陪着你。');"
"if(p.sick)lines.push('今天有点没力气打了个小喷嚏，吃颗晚安糖或睡一觉就会好起来的。');"
"else if(p.lonely)lines.push('在窗边发了半天呆，你忙完的时候记得回来看看我呀。');"
"else if(p.energetic)lines.push('肚子暖暖的、心情亮亮的，现在陪你专注效率一定超棒！');"
"if(p.stage==='baby')lines.push('我正乖乖待在暖陶花盆里，好奇地打量着你的书桌呢。');"
"else if(p.stage==='child')lines.push('从花盆里滚出来以后，草坡上的微风吹起来好舒服呀！');"
"else if(p.stage==='teen'&&p.leading_trait&&HINT[p.leading_trait])lines.push(HINT[p.leading_trait]);"
"if(s.weather==='rain')lines.push(p.stage==='baby'?'窗外下起细雨啦，我在温暖的小花盆里听着雨声陪你。':'窗外下着细雨，我撑起小荷叶伞在草坡上陪你。');"
"else if(s.weather==='snow')lines.push('窗外飘起了轻轻的雪花，书桌这边却暖洋洋的呢。');"
"if([7,30,100].includes(p.age_days))lines.push(`今天是我们一起守窗的第 ${p.age_days} 天，谢谢你一直留在这里。`);"
"$('journal_box').innerHTML=lines.slice(0,3).map(t=>`<p>${t}</p>`).join('')+`<p class=sig>—— ${petName}</p>`}"
"function renderSlices(s){const p=s.pet;const rk={baby:0,child:1,teen:2,adult:3}[p.stage]||0;"
"const streak=(s.timer&&s.timer.streak)||0;"
"const list=["
"['🌱 初遇嫩芽',true,'第一天滚进你的桌面小窗，请多指教。'],"
"['🍃 抽叶微光',rk>=1,'吸收了最初的几束专注微光，我长出大叶子啦。'],"
"['🌼 含苞待放',rk>=2,'叶子旁边鼓起了一个小秘密，好像快要开花了。'],"
"['🌸 盛放橘花',rk>=3,'谢谢你一路陪我长大，这朵小白花是专门为你开的。'],"
"['☀️ 晨露暖阳',p.focus_count>=5,'安静专注的 25 分钟，在窗边凝成了甜丝丝的暖光露。'],"
"['🔥 七日星火',streak>=7,'连续七天都有微光准时亮起，窗台变得好暖和。'],"
"['💝 心有灵犀',p.bond>=200,'不用说话，我好像也越来越懂你的节奏了。'],"
"['🌟 流金满愿',p.bond>=1000||p.focus_count>=50,'和你一起度过的每一刻，都在发光。']];"
"$('slices_grid').innerHTML=list.map(([t,on,d])=>`<div class=\"slice${on?' on':''}\"><div class=slice-t>${t}</div><div class=slice-d>${on?d:'等待那段时光到来…'}</div></div>`).join('');"
"let lg='';if(p.golden)lg+=`<div class=journal><p>✨ 已进入「流金期 · 慢生活模式」！你可以让它一直留在桌角，也可以自愿留下一颗时光籽。</p><button id=legacy_btn>留下一颗时光籽（开启第 ${genNum+1} 代）</button></div>`;"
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
"if(s.pet){const p=s.pet;const ph=(s.timer&&s.timer.phase)||'companion';"
"$('hero_stage').textContent=p.golden?'流金期':(ST[p.stage]||p.stage);$('hero_phase').textContent=PM[ph]||ph;"
"$('hero_sub').textContent=`已相伴 ${p.age_days} 天 · 亲密共鸣 ${p.bond}/1000 · ${PER[p.personality]||p.personality}`;"
"const wxTag=s.weather_valid?`<span class=tag>${WX[s.weather]||s.weather}${s.weather_temp_c>-100?' · '+s.weather_temp_c+'°C':''}</span>`:'';"
"$('pet_tags').innerHTML=`<span class=tag>${QRK[p.quirk]||p.quirk}</span><span class=tag>累计专注 ${p.focus_count} 轮</span><span class=tag>连胜 ${(s.timer&&s.timer.streak)||0} 天</span>${wxTag}`;"
"$('pet_bars').innerHTML=[['饱食',p.satiety],['健康',p.health],['心情',p.mood],['清洁',p.hygiene]].map(([k,v])=>`<div class=bar-box><div class=bar-top><span>${k}</span><span>${v}%</span></div><div class=track><div class=fill style=\"width:${v}%;background:${bc(v)}\"></div></div></div>`).join('');"
"$('pet_summary').textContent=`暖光果粒 ${p.food} · 晚安糖 ${p.medicine} · 成长光露 ${p.xp} XP${p.energetic?' · 元气满满':''}${p.lonely?' · 趴窗想你了':''}`;"
"$('feed_button').textContent=cdTxt(p.stage==='baby'?'滴暖光露':'放一颗果粒',p.feed_cooldown_seconds);"
"$('medicine_button').textContent=cdTxt(p.stage==='baby'?'放星光糖':'放晚安糖',p.medicine_cooldown_seconds);"
"$('play_button').textContent=cdTxt(p.stage==='baby'?'轻逗嫩芽':'放个小球',p.play_cooldown_seconds);"
"$('clean_button').textContent=cdTxt(p.stage==='baby'?'擦拭花盆':'擦亮草坡',p.clean_cooldown_seconds);"
"renderJournal(s);renderSlices(s)}}catch(e){$('preview').textContent=e.message}}"

"$('connect_button').onclick=connectBle;"
"$('admin_token').value=sessionStorage.getItem('deskpal_token')||'';"
"$('admin_token').oninput=()=>sessionStorage.setItem('deskpal_token',$('admin_token').value.trim());"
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
"$('focus_button').onclick=async()=>{try{const continuous=$('continuous_focus').checked;"
"await api('/api/timer/focus',{method:'POST',body:JSON.stringify({continuous})});"
"setMsg(continuous?'已开启连续专注，我陪着你':'已开启专注心流，我就在桌角陪你');await refresh()}catch(e){setMsg(e.message)}};"
"$('companion_button').onclick=async()=>{try{await api('/api/timer/companion',{method:'POST',body:'{}'});"
"setMsg('回到窗边陪伴模式啦');await refresh()}catch(e){setMsg(e.message)}};"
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
"setInterval(()=>{if(bleReady)refresh()},3000);</script></body></html>";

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

static bool copy_field_string(const cJSON *root, const char *key, char *out,
                              size_t capacity, bool required)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(root, key);
    if (!item) return !required;
    if (!cJSON_IsString(item) || !item->valuestring ||
        strnlen(item->valuestring, capacity) >= capacity) return false;
    strlcpy(out, item->valuestring, capacity);
    return true;
}

static bool json_int_range(const cJSON *item, int minimum, int maximum, int *out)
{
    if (!item || !cJSON_IsNumber(item) || !isfinite(item->valuedouble) ||
        item->valuedouble < minimum || item->valuedouble > maximum ||
        item->valuedouble != (double)(int)item->valuedouble) return false;
    *out = (int)item->valuedouble;
    return true;
}

static esp_err_t root_handler(httpd_req_t *request)
{
    security_headers(request);
    httpd_resp_set_type(request, "text/html; charset=utf-8");
    return httpd_resp_send(request, HTML_PAGE, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t config_get_handler(httpd_req_t *request)
{
    companion_config_t config;
    if (companion_config_get(&config) != ESP_OK) return send_error(request, 500, "config unavailable");
    cJSON *root = cJSON_CreateObject();
    if (!root) return send_error(request, 500, "out of memory");
    cJSON_AddStringToObject(root, "wifi_ssid", config.wifi_ssid);
    cJSON_AddBoolToObject(root, "wifi_password_set", config.wifi_password[0] != '\0');
    cJSON_AddStringToObject(root, "ota_url", config.ota_url);
    cJSON_AddBoolToObject(root, "admin_token_set", config.admin_token[0] != '\0');
    cJSON_AddNumberToObject(root, "brightness", config.brightness);
    cJSON_AddNumberToObject(root, "daily_goal", config.daily_goal);
    cJSON_AddStringToObject(root, "pet_name", config.pet_name);
    cJSON_AddNumberToObject(root, "wake_hour", config.wake_hour);
    cJSON_AddNumberToObject(root, "sleep_hour", config.sleep_hour);
    cJSON_AddNumberToObject(root, "accessory", config.accessory);
    cJSON_AddNumberToObject(root, "generation", config.generation);
    cJSON_AddStringToObject(root, "legacy_log", config.legacy_log);
    cJSON_AddStringToObject(root, "weather_city", config.weather_city);
    cJSON_AddStringToObject(root, "weather_lat", config.weather_lat);
    cJSON_AddStringToObject(root, "weather_lon", config.weather_lon);
    return send_json(request, root);
}

static const char *wifi_mode_name(wifi_mode_t mode)
{
    if (mode == WIFI_MODE_AP) return "AP";
    if (mode == WIFI_MODE_APSTA) return "AP+STA";
    if (mode == WIFI_MODE_STA) return "STA";
    return "off";
}

static const char *ota_state_name(pad_ota_state_t state)
{
    static const char *const names[] = {"idle", "queued", "downloading", "validating",
                                         "ready", "rebooting", "failed"};
    return state >= PAD_OTA_IDLE && state <= PAD_OTA_FAILED ? names[state] : "unknown";
}

static uint32_t cooldown_remaining(int64_t last_epoch, uint32_t cooldown_seconds)
{
    int64_t now = (int64_t)time(NULL);
    if (last_epoch <= 0) return 0;
    if (now < last_epoch) return cooldown_seconds;
    uint64_t elapsed = (uint64_t)(now - last_epoch);
    return elapsed >= cooldown_seconds ? 0u : cooldown_seconds - (uint32_t)elapsed;
}

static cJSON *pet_json(const companion_pet_t *pet)
{
    cJSON *root = cJSON_CreateObject();
    if (!root) return NULL;
    cJSON_AddStringToObject(root, "stage",
        companion_pet_stage_name((companion_pet_stage_t)pet->stage));
    cJSON_AddStringToObject(root, "personality",
        companion_pet_personality_name((companion_pet_personality_t)pet->personality));
    const char *leading = "scholar";
    if (pet->night_focus_count >= 4u) leading = "night_owl";
    else if (pet->feed_count > pet->focus_count && pet->feed_count >= pet->care_count) leading = "foodie";
    else if (pet->care_count > pet->focus_count && pet->care_count > pet->feed_count) leading = "cuddly";
    cJSON_AddStringToObject(root, "leading_trait", leading);
    cJSON_AddStringToObject(root, "quirk",
        companion_pet_quirk_name((companion_pet_quirk_t)pet->daily_quirk));
    cJSON_AddNumberToObject(root, "age_days", pet->age_days);
    cJSON_AddNumberToObject(root, "bond", pet->bond);
    cJSON_AddBoolToObject(root, "energetic", companion_pet_is_energetic(pet));
    cJSON_AddBoolToObject(root, "golden", companion_pet_is_golden(pet));
    cJSON_AddBoolToObject(root, "lonely",
        companion_pet_is_lonely(pet, companion_network_time_valid(), (int64_t)time(NULL)));
    cJSON_AddNumberToObject(root, "satiety", pet->satiety);
    cJSON_AddNumberToObject(root, "health", pet->health);
    cJSON_AddNumberToObject(root, "mood", pet->mood);
    cJSON_AddNumberToObject(root, "hygiene", pet->hygiene);
    cJSON_AddNumberToObject(root, "food", pet->food);
    cJSON_AddNumberToObject(root, "medicine", pet->medicine);
    cJSON_AddNumberToObject(root, "xp", pet->xp);
    cJSON_AddNumberToObject(root, "focus_count", pet->focus_count);
    cJSON_AddBoolToObject(root, "sick", pet->sick);
    cJSON_AddStringToObject(root, "sick_reason",
        companion_pet_sick_reason_name((companion_pet_sick_reason_t)pet->sick_reason));
    cJSON_AddNumberToObject(root, "feed_cooldown_seconds",
        cooldown_remaining(pet->last_fed_epoch, COMPANION_PET_FEED_COOLDOWN_SECONDS));
    cJSON_AddNumberToObject(root, "medicine_cooldown_seconds",
        cooldown_remaining(pet->last_medicine_epoch, COMPANION_PET_MEDICINE_COOLDOWN_SECONDS));
    cJSON_AddNumberToObject(root, "play_cooldown_seconds",
        cooldown_remaining(pet->last_played_epoch, COMPANION_PET_PLAY_COOLDOWN_SECONDS));
    cJSON_AddNumberToObject(root, "clean_cooldown_seconds",
        cooldown_remaining(pet->last_cleaned_epoch, COMPANION_PET_CLEAN_COOLDOWN_SECONDS));
    return root;
}

static esp_err_t status_get_handler(httpd_req_t *request)
{
    companion_state_t state;
    companion_model_snapshot(&state);
    pad_ota_status_t ota;
    pad_ota_get_status(&ota);
    wifi_mode_t mode = WIFI_MODE_NULL;
    esp_wifi_get_mode(&mode);
    const char *if_key = mode == WIFI_MODE_AP ? "WIFI_AP_DEF" : "WIFI_STA_DEF";
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey(if_key);
    esp_netif_ip_info_t ip_info = {0};
    if (netif && esp_netif_get_ip_info(netif, &ip_info) == ESP_OK && ip_info.ip.addr == 0)
        memset(&ip_info, 0, sizeof(ip_info));
    char ip[16] = "-";
    if (netif && ip_info.ip.addr) esp_ip4addr_ntoa(&ip_info.ip, ip, sizeof(ip));
    int rssi = 0;
    if (companion_network_is_connected()) {
        wifi_ap_record_t ap = {0};
        if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) rssi = ap.rssi;
    }
    const esp_app_desc_t *app = esp_app_get_description();
    const esp_partition_t *running = esp_ota_get_running_partition();

    cJSON *root = cJSON_CreateObject();
    cJSON *timer = cJSON_AddObjectToObject(root, "timer");
    cJSON *ota_json = cJSON_AddObjectToObject(root, "ota");
    cJSON *pet = root ? pet_json(&state.pet) : NULL;
    if (!root || !timer || !ota_json || !pet) {
        cJSON_Delete(root);
        cJSON_Delete(pet);
        return send_error(request, 500, "out of memory");
    }
    cJSON_AddItemToObject(root, "pet", pet);
    cJSON_AddStringToObject(root, "vitality", companion_vitality_name(state.vitality));
    cJSON_AddBoolToObject(root, "connected", companion_network_is_connected());
    cJSON_AddStringToObject(root, "wifi_mode", wifi_mode_name(mode));
    cJSON_AddStringToObject(root, "ip", ip);
    cJSON_AddNumberToObject(root, "rssi", rssi);
    cJSON_AddBoolToObject(root, "time_valid", state.time_valid);
    cJSON_AddStringToObject(root, "local_time", state.clock);
    cJSON_AddStringToObject(root, "local_date", state.date);
    static const char *const k_wx_names[4] = {"clear", "cloudy", "rain", "snow"};
    cJSON_AddStringToObject(root, "weather", k_wx_names[(unsigned)state.weather % 4u]);
    cJSON_AddNumberToObject(root, "weather_temp_c", state.weather_temp_c);
    cJSON_AddBoolToObject(root, "weather_valid", state.weather_valid);
    cJSON_AddStringToObject(root, "firmware", app ? app->version : "unknown");
    cJSON_AddNumberToObject(root, "uptime_ms", (double)(esp_timer_get_time() / 1000));
    cJSON_AddNumberToObject(root, "free_heap", (double)esp_get_free_heap_size());
    cJSON_AddStringToObject(timer, "phase", companion_phase_name(state.phase));
    cJSON_AddNumberToObject(timer, "remaining_seconds", state.remaining_seconds);
    cJSON_AddNumberToObject(timer, "total_seconds", state.total_seconds);
    cJSON_AddNumberToObject(timer, "completed_sessions", state.completed_sessions);
    cJSON_AddNumberToObject(timer, "daily_goal", state.daily_goal);
    cJSON_AddNumberToObject(timer, "streak", state.streak);
    cJSON_AddBoolToObject(timer, "standby", state.standby);
    cJSON_AddBoolToObject(timer, "continuous_focus", state.continuous_focus);
    cJSON_AddBoolToObject(timer, "work_hours_override", state.work_hours_override);
    cJSON_AddStringToObject(ota_json, "state", ota_state_name(ota.state));
    cJSON_AddNumberToObject(ota_json, "state_code", ota.state);
    cJSON_AddNumberToObject(ota_json, "bytes_written", ota.bytes_written);
    cJSON_AddNumberToObject(ota_json, "total_bytes", ota.total_bytes);
    cJSON_AddNumberToObject(ota_json, "error", ota.error);
    cJSON_AddBoolToObject(ota_json, "rollback_supported", ota.rollback_supported);
    cJSON_AddStringToObject(ota_json, "running_partition", running ? running->label : "unknown");
    return send_json(request, root);
}

static esp_err_t config_post_handler(httpd_req_t *request)
{
    esp_err_t preflight = reject_oversized_body(request);
    if (preflight != ESP_OK) return preflight;
    esp_err_t auth = require_admin(request);
    if (auth != ESP_OK) return auth;
    cJSON *root = read_json_body(request);
    if (!root) return ESP_OK;
    companion_config_t next = {0};
    bool valid = companion_config_get(&next) == ESP_OK &&
                 copy_field_string(root, "wifi_ssid", next.wifi_ssid, sizeof(next.wifi_ssid), false) &&
                 copy_field_string(root, "ota_url", next.ota_url, sizeof(next.ota_url), false);
    int brightness = next.brightness;
    const cJSON *brightness_item = cJSON_GetObjectItemCaseSensitive(root, "brightness");
    if (brightness_item && !json_int_range(brightness_item, 5, 100, &brightness)) valid = false;
    next.brightness = (uint8_t)brightness;
    int daily_goal = next.daily_goal;
    const cJSON *goal_item = cJSON_GetObjectItemCaseSensitive(root, "daily_goal");
    if (goal_item && !json_int_range(goal_item, (int)COMPANION_DAILY_GOAL_MIN,
                                     (int)COMPANION_DAILY_GOAL_MAX, &daily_goal))
        valid = false;
    next.daily_goal = (uint8_t)daily_goal;
    if (!copy_field_string(root, "pet_name", next.pet_name, sizeof(next.pet_name), false))
        valid = false;
    if (!copy_field_string(root, "weather_city", next.weather_city, sizeof(next.weather_city), false) ||
        !copy_field_string(root, "weather_lat", next.weather_lat, sizeof(next.weather_lat), false) ||
        !copy_field_string(root, "weather_lon", next.weather_lon, sizeof(next.weather_lon), false))
        valid = false;
    if ((next.weather_lat[0] == '\0') != (next.weather_lon[0] == '\0'))
        valid = false;
    int wake_hour = next.wake_hour;
    const cJSON *wake_item = cJSON_GetObjectItemCaseSensitive(root, "wake_hour");
    if (wake_item && !json_int_range(wake_item, 0, 22, &wake_hour)) valid = false;
    next.wake_hour = (uint8_t)wake_hour;
    int sleep_hour = next.sleep_hour;
    const cJSON *sleep_item = cJSON_GetObjectItemCaseSensitive(root, "sleep_hour");
    if (sleep_item && !json_int_range(sleep_item, 1, 24, &sleep_hour)) valid = false;
    next.sleep_hour = (uint8_t)sleep_hour;
    int accessory = next.accessory;
    const cJSON *acc_item = cJSON_GetObjectItemCaseSensitive(root, "accessory");
    if (acc_item && !json_int_range(acc_item, 0, COMPANION_ACC_COUNT - 1, &accessory)) valid = false;
    next.accessory = (uint8_t)accessory;

    const cJSON *password = cJSON_GetObjectItemCaseSensitive(root, "wifi_password");
    if (password && (!cJSON_IsString(password) || !password->valuestring)) valid = false;
    else if (password && password->valuestring[0] &&
             !copy_field_string(root, "wifi_password", next.wifi_password,
                                sizeof(next.wifi_password), false)) valid = false;
    const cJSON *clear_password = cJSON_GetObjectItemCaseSensitive(root, "clear_wifi_password");
    if (clear_password && !cJSON_IsBool(clear_password)) valid = false;
    if (cJSON_IsBool(clear_password) && cJSON_IsTrue(clear_password)) {
        if (password && cJSON_IsString(password) && password->valuestring && password->valuestring[0])
            valid = false;
        else next.wifi_password[0] = '\0';
    }
    const cJSON *reboot = cJSON_GetObjectItemCaseSensitive(root, "reboot");
    bool reboot_after_save = false;
    if (reboot) {
        if (!cJSON_IsBool(reboot)) valid = false;
        else reboot_after_save = cJSON_IsTrue(reboot);
    }
    if (valid) valid = companion_config_validate(&next) == ESP_OK;
    esp_err_t result = valid ? companion_network_apply_config(&next) : ESP_ERR_INVALID_ARG;
    if (result == ESP_OK) {
        companion_model_set_daily_goal(next.daily_goal);
        companion_schedule_set_hours(next.wake_hour, next.sleep_hour);
        companion_model_set_accessory(next.accessory);
        companion_weather_trigger_refresh();
    }
    cJSON_Delete(root);
    if (result != ESP_OK) return send_error(request, result == ESP_ERR_INVALID_ARG ? 400 : 500,
                                            result == ESP_ERR_INVALID_ARG ? "invalid settings" : "failed to save settings");
    cJSON *response = cJSON_CreateObject();
    cJSON_AddBoolToObject(response, "saved", true);
    cJSON_AddBoolToObject(response, "connected", companion_network_is_connected());
    cJSON_AddBoolToObject(response, "rebooting", reboot_after_save);
    esp_err_t send_result = send_json(request, response);
    if (reboot_after_save && send_result == ESP_OK) deskpal_service_request_restart();
    return send_result;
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

static esp_err_t restart_post_handler(httpd_req_t *request)
{
    esp_err_t preflight = reject_oversized_body(request);
    if (preflight != ESP_OK) return preflight;
    esp_err_t auth = require_admin(request);
    if (auth != ESP_OK) return auth;
    deskpal_service_request_restart();
    cJSON *response = cJSON_CreateObject();
    cJSON_AddBoolToObject(response, "accepted", true);
    return send_json(request, response);
}

static esp_err_t timer_focus_post_handler(httpd_req_t *request)
{
    esp_err_t preflight = reject_oversized_body(request);
    if (preflight != ESP_OK) return preflight;
    esp_err_t auth = require_admin(request);
    if (auth != ESP_OK) return auth;
    bool continuous = false;
    /* Body is optional; accept empty, {}, or {"continuous": true|false}. */
    if (request->content_len > 0) {
        cJSON *root = read_json_body(request);
        if (!root) return ESP_OK;
        const cJSON *cont = cJSON_GetObjectItemCaseSensitive(root, "continuous");
        if (cont && cJSON_IsBool(cont)) continuous = cJSON_IsTrue(cont);
        cJSON_Delete(root);
    }
    deskpal_service_timer_focus(continuous);
    cJSON *response = cJSON_CreateObject();
    cJSON_AddBoolToObject(response, "accepted", true);
    cJSON_AddStringToObject(response, "phase", "focus");
    cJSON_AddBoolToObject(response, "continuous", continuous);
    return send_json(request, response);
}

static esp_err_t timer_companion_post_handler(httpd_req_t *request)
{
    esp_err_t preflight = reject_oversized_body(request);
    if (preflight != ESP_OK) return preflight;
    esp_err_t auth = require_admin(request);
    if (auth != ESP_OK) return auth;
    if (request->content_len > 0) {
        cJSON *root = read_json_body(request);
        if (!root) return ESP_OK;
        cJSON_Delete(root);
    }
    deskpal_service_timer_companion();
    cJSON *response = cJSON_CreateObject();
    cJSON_AddBoolToObject(response, "accepted", true);
    cJSON_AddStringToObject(response, "phase", "companion");
    return send_json(request, response);
}

static esp_err_t timer_standby_post_handler(httpd_req_t *request)
{
    esp_err_t preflight = reject_oversized_body(request);
    if (preflight != ESP_OK) return preflight;
    esp_err_t auth = require_admin(request);
    if (auth != ESP_OK) return auth;
    if (request->content_len > 0) {
        cJSON *root = read_json_body(request);
        if (!root) return ESP_OK;
        cJSON_Delete(root);
    }
    deskpal_service_timer_standby();
    cJSON *response = cJSON_CreateObject();
    cJSON_AddBoolToObject(response, "accepted", true);
    cJSON_AddStringToObject(response, "phase", "standby");
    return send_json(request, response);
}

static esp_err_t pet_action_post_handler(httpd_req_t *request)
{
    esp_err_t preflight = reject_oversized_body(request);
    if (preflight != ESP_OK) return preflight;
    esp_err_t auth = require_admin(request);
    if (auth != ESP_OK) return auth;
    if (request->content_len > 0) {
        cJSON *root = read_json_body(request);
        if (!root) return ESP_OK;
        cJSON_Delete(root);
    }

    companion_pet_action_t action;
    const char *action_name = NULL;
    if (!strcmp(request->uri, "/api/pet/feed")) {
        action = COMPANION_PET_ACTION_FEED;
        action_name = "feed";
    } else if (!strcmp(request->uri, "/api/pet/medicine")) {
        action = COMPANION_PET_ACTION_MEDICINE;
        action_name = "medicine";
    } else if (!strcmp(request->uri, "/api/pet/play")) {
        action = COMPANION_PET_ACTION_PLAY;
        action_name = "play";
    } else if (!strcmp(request->uri, "/api/pet/clean")) {
        action = COMPANION_PET_ACTION_CLEAN;
        action_name = "clean";
    } else {
        return send_error(request, 404, "unknown pet action");
    }

    companion_pet_action_result_t result = deskpal_service_pet_action(action);
    if (result != COMPANION_PET_ACTION_OK && result != COMPANION_PET_ACTION_OVERFED)
        return send_error(request, 409, companion_pet_action_result_name(result));

    companion_state_t state;
    companion_model_snapshot(&state);
    cJSON *response = cJSON_CreateObject();
    cJSON *pet = response ? pet_json(&state.pet) : NULL;
    if (!response || !pet) {
        cJSON_Delete(response);
        cJSON_Delete(pet);
        return send_error(request, 500, "out of memory");
    }
    cJSON_AddBoolToObject(response, "applied", true);
    cJSON_AddStringToObject(response, "action", action_name);
    cJSON_AddStringToObject(response, "result",
                            companion_pet_action_result_name(result));
    cJSON_AddItemToObject(response, "pet", pet);
    return send_json(request, response);
}

static esp_err_t pet_legacy_post_handler(httpd_req_t *request)
{
    esp_err_t preflight = reject_oversized_body(request);
    if (preflight != ESP_OK) return preflight;
    esp_err_t auth = require_admin(request);
    if (auth != ESP_OK) return auth;
    if (request->content_len > 0) {
        cJSON *root = read_json_body(request);
        if (!root) return ESP_OK;
        cJSON_Delete(root);
    }
    companion_state_t state;
    companion_model_snapshot(&state);
    if (!companion_pet_is_golden(&state.pet)) {
        return send_error(request, 409, "pet has not reached golden stage yet");
    }
    companion_config_t cfg;
    char entry[80];
    if (companion_config_get(&cfg) == ESP_OK) {
        snprintf(entry, sizeof(entry), "G%u %s(%s,%lud,%luF)",
                 cfg.generation, cfg.pet_name[0] ? cfg.pet_name : "Tangerine",
                 companion_pet_personality_name((companion_pet_personality_t)state.pet.personality),
                 (unsigned long)state.pet.age_days,
                 (unsigned long)state.pet.focus_count);
        companion_config_record_legacy(entry);
    }
    if (!deskpal_service_start_legacy()) {
        return send_error(request, 409, "legacy transition unavailable");
    }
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
    config.httpd.max_uri_handlers = 16;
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
    httpd_uri_t config_get = {.uri = "/api/config", .method = HTTP_GET, .handler = config_get_handler};
    httpd_uri_t config_post = {.uri = "/api/config", .method = HTTP_POST, .handler = config_post_handler};
    httpd_uri_t status = {.uri = "/api/status", .method = HTTP_GET, .handler = status_get_handler};
    httpd_uri_t ota = {.uri = "/api/ota", .method = HTTP_POST, .handler = ota_post_handler};
    httpd_uri_t ota_cancel = {.uri = "/api/ota/cancel", .method = HTTP_POST, .handler = ota_cancel_handler};
    httpd_uri_t restart = {.uri = "/api/restart", .method = HTTP_POST, .handler = restart_post_handler};
    httpd_uri_t focus = {.uri = "/api/timer/focus", .method = HTTP_POST, .handler = timer_focus_post_handler};
    httpd_uri_t companion = {.uri = "/api/timer/companion", .method = HTTP_POST, .handler = timer_companion_post_handler};
    httpd_uri_t standby = {.uri = "/api/timer/standby", .method = HTTP_POST, .handler = timer_standby_post_handler};
    httpd_uri_t feed = {.uri = "/api/pet/feed", .method = HTTP_POST, .handler = pet_action_post_handler};
    httpd_uri_t medicine = {.uri = "/api/pet/medicine", .method = HTTP_POST, .handler = pet_action_post_handler};
    httpd_uri_t play = {.uri = "/api/pet/play", .method = HTTP_POST, .handler = pet_action_post_handler};
    httpd_uri_t clean = {.uri = "/api/pet/clean", .method = HTTP_POST, .handler = pet_action_post_handler};
    httpd_uri_t legacy = {.uri = "/api/pet/legacy", .method = HTTP_POST, .handler = pet_legacy_post_handler};
    httpd_register_uri_handler(s_server, &root);
    httpd_register_uri_handler(s_server, &config_get);
    httpd_register_uri_handler(s_server, &config_post);
    httpd_register_uri_handler(s_server, &status);
    httpd_register_uri_handler(s_server, &ota);
    httpd_register_uri_handler(s_server, &ota_cancel);
    httpd_register_uri_handler(s_server, &restart);
    httpd_register_uri_handler(s_server, &focus);
    httpd_register_uri_handler(s_server, &companion);
    httpd_register_uri_handler(s_server, &standby);
    httpd_register_uri_handler(s_server, &feed);
    httpd_register_uri_handler(s_server, &medicine);
    httpd_register_uri_handler(s_server, &play);
    httpd_register_uri_handler(s_server, &clean);
    httpd_register_uri_handler(s_server, &legacy);
    ESP_LOGI(TAG, "settings HTTPS server started");
}
