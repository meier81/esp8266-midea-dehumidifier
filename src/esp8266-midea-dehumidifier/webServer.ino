extern const char* configSaveError;
extern uint32_t minimumFreeHeap;
extern const char* commandSource;
extern String systemResetReason;
void sendSystemLog();
void clearSystemLog();
void logEvent(const char* message);
extern unsigned long uartRxPackets, uartTxPackets, uartChecksumErrors, uartCrcErrors;
extern unsigned long uartLengthErrors, uartTimeouts, uartLastStatus;
extern bool uartStatusSeen;
bool uartDeviceConnected();
bool deviceCommandBusy();
int handleStateUpdateRequest(String requestedState, String mode, String fanSpeed, byte humiditySetpoint);
extern float temperatureCurrent;
extern bool defrosting;
extern byte tankWaterLevelRaw;
extern bool timerOnActive, timerOffActive;
extern uint16_t timerOnMinutes, timerOffMinutes;
extern uint8_t uartMissedReplies;
const char* errorDisplay(byte code);
const char* errorText(byte code);
String uartHistoryText(bool tx);
String htmlEscape(const String &value) {
  String out;
  for (unsigned int i = 0; i < value.length(); i++) {
    switch (value[i]) {
      case '&': out += F("&amp;"); break;
      case '<': out += F("&lt;"); break;
      case '>': out += F("&gt;"); break;
      case 39: out += F("&#39;"); break;
      case 34: out += F("&quot;"); break;
      default: out += value[i];
    }
  }
  return out;
}

void sendRestartPage(bool saved) {
  String html;
  html.reserve(1800);
  html += F("<!DOCTYPE html><html lang='de'><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Neustart</title><style>body{font:16px system-ui,Arial,sans-serif;background:#eef2f6;color:#233044;max-width:680px;margin:30px auto;padding:0 12px}section{background:white;border-radius:12px;padding:18px}a{color:#2563ab}</style></head><body><section><h2>");
  html += saved ? F("Gespeichert") : F("ESP neu starten");
  html += F("</h2><p>Das Gerät wird neu gestartet.</p><p id='wait'>Warte auf den ESP ...</p><p><a href='/'>Zur Weboberfläche</a></p></section><script>"
    "async function check(){try{const c=new AbortController();const t=setTimeout(()=>c.abort(),3000);try{const r=await fetch('/status',{cache:'no-store',signal:c.signal});if(r.ok){const s=await r.json();if(s.uptime){location.replace('/');return;}}}finally{clearTimeout(t)}}catch(e){}setTimeout(check,2000)}setTimeout(check,8000);"
    "</script></body></html>");
  webServer.sendHeader("Cache-Control", "no-store");
  webServer.send(200, "text/html; charset=utf-8", html);
}

void setupWebServer() {
  webServer.on("/", HTTP_GET, []() {
    String html;
    html.reserve(19500);
    html += F("<!DOCTYPE html><html lang=\"de\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>Comfee / Midea</title><style>\n"
      "*{box-sizing:border-box}body{font:16px system-ui,Arial,sans-serif;background:#eef2f6;color:#233044;max-width:680px;margin:20px auto;padding:0 12px}h1{font-size:25px;margin-bottom:4px}h2{font-size:19px;margin:0 0 15px}section,form{background:white;border-radius:12px;padding:18px;margin:14px 0}dl{margin:0}dl div{display:flex;justify-content:space-between;gap:12px;padding:7px 0;border-bottom:1px solid #eef2f6}dt{color:#536174}dd{margin:0;text-align:right;overflow-wrap:anywhere}.tiles{display:grid;grid-template-columns:1fr 1fr;gap:10px;margin-bottom:12px}.tile{background:#edf4fa;border-radius:8px;padding:12px}.tile strong{display:block;font-size:30px;color:#1768a5}input{width:100%;padding:10px;margin:5px 0 15px;border:1px solid #aab5c2;border-radius:6px;font:inherit}button{width:100%;padding:12px;border:0;border-radius:7px;background:#2563ab;color:white;font:inherit;cursor:pointer}.restart{background:#a65a17}.muted{color:#536174;font-size:13px}form.system{padding:0;margin:10px 0}.good{color:#18733b;font-weight:600}.bad{color:#b42318;font-weight:600}.inactive{color:#687586}.warning{color:#a65a17;font-weight:600}\n"
      ".controls{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:8px}.controls>div:nth-child(2){text-align:center}.controls>div:last-child{text-align:right}.controls label{display:block;margin-bottom:8px;font-size:14px}.control button,.control select{width:auto;padding:6px 10px;border:1px solid #aab5c2;border-radius:16px;background:white;color:#233044;font:14px system-ui;cursor:pointer}.control button.active{background:#2563ab;color:white;border-color:#2563ab}.control button:disabled,.control select:disabled{opacity:.5;cursor:default}.control select{max-width:100%;width:170px}.control .group{display:flex;gap:4px}.controls>div:last-child .group{justify-content:flex-end}.targetControl{border-top:1px solid #eef2f6;margin-top:16px;padding-top:12px}.targetRow{display:flex;align-items:center;gap:12px}.targetRow>div{flex:1;text-align:center}.targetRow strong{font-size:26px;color:#1768a5}.targetRow input{padding:0;margin:6px 0;accent-color:#2563ab}.rangeLabels{display:flex;justify-content:space-between;font-size:12px;color:#536174}@media(max-width:570px){.controls{grid-template-columns:1fr}.controls>div:nth-child(2),.controls>div:last-child{text-align:left}.controls>div:last-child .group{justify-content:flex-start}.control button,.control select{min-height:40px}}"
      "</style></head><body><h1>Comfee / Midea Entfeuchter</h1><div class=\"muted\">");
    html += htmlEscape(identifier);
    html += F("</div><section><h2>Gerätestatus</h2><div class=\"tiles\"><div class=\"tile\">Ist-Feuchte<strong id=\"humidity\">–</strong></div><div class=\"tile\">Soll-Feuchte<strong id=\"target\">–</strong></div></div><dl><div><dt>Betriebszustand</dt><dd id=\"power\">–</dd></div><div><dt>Betriebsmodus</dt><dd id=\"mode\">–</dd></div><div><dt>Lüfterstufe</dt><dd id=\"fan\">–</dd></div><div><dt>Temperatur</dt><dd id=\"temperature\">–</dd></div><div><dt>Abtauung</dt><dd id=\"defrost\">–</dd></div><div><dt>Behälterfüllstand</dt><dd id=\"tank\">–</dd></div><div><dt>Einschalt-Timer</dt><dd id=\"timerOn\">–</dd></div><div><dt>Ausschalt-Timer</dt><dd id=\"timerOff\">–</dd></div><div><dt>Fehlercode</dt><dd id=\"error\">–</dd></div></dl></section><section class='control' id='control'><h2>Gerätesteuerung</h2><div class='controls'><div><label>Betriebszustand</label><div class='group'><button disabled data-key='state' data-value='off'>Aus</button><button disabled data-key='state' data-value='on'>Ein</button></div></div><div><label for='controlMode'>Betriebsmodus</label><select disabled id='controlMode'><option value='setpoint'>Sollwert</option><option value='continuous'>Dauerbetrieb</option><option value='smart'>Automatik</option><option value='clothesDrying'>Wäschetrocknung</option></select></div><div><label>Lüfterstufe</label><div class='group'><button disabled data-key='fanSpeed' data-value='low'>Niedrig</button><button disabled data-key='fanSpeed' data-value='medium'>Mittel</button><button disabled data-key='fanSpeed' data-value='high'>Hoch</button></div></div></div><div class='targetControl'><label for='controlTarget'>Soll-Feuchte</label><div class='targetRow'><button disabled id='targetMinus' aria-label='Soll-Feuchte senken'>−</button><div><strong id='controlValue'>–</strong><input disabled id='controlTarget' type='range' min='35' max='85' step='5' value='60'><div class='rangeLabels'><span>35 %</span><span>85 %</span></div></div><button disabled id='targetPlus' aria-label='Soll-Feuchte erhöhen'>+</button></div></div><div id='controlMessage' class='muted' role='status'></div></section><section class='control' id='timerControl'><h2>Timersteuerung</h2><div style='text-align:center'><strong id='timerType'>–</strong><p class='muted' id='timerRemaining'>–</p></div><div class='targetRow'><button disabled id='timerMinus' aria-label='Timer verkürzen'>−</button><div><strong id='timerValue'>2 h</strong><input disabled id='timerRange' type='range' min='30' max='1440' step='30' value='120'><div class='rangeLabels'><span>0,5 h</span><span>24 h</span></div></div><button disabled id='timerPlus' aria-label='Timer verlängern'>+</button></div><div style='display:flex;gap:8px;margin-top:12px'><button disabled class='active' style='flex:1' id='timerStart'>Timer starten</button><button disabled style='flex:1' id='timerStop'>Timer deaktivieren</button></div><div class='muted' role='status' id='timerMessage'></div></section><section><h2>Systeminformationen</h2><dl><div><dt>Firmware</dt><dd>");
    html += FIRMWARE_VERSION;
    html += F("</dd></div><div><dt>MAC-Adresse</dt><dd>");
    html += WiFi.macAddress();
    html += F("</dd></div><div><dt>IP-Adresse</dt><dd id=\"ip\">–</dd></div><div><dt>WLAN</dt><dd id=\"ssid\">–</dd></div><div><dt>Signalstärke</dt><dd id=\"rssi\">–</dd></div><div><dt>MQTT</dt><dd id=\"mqtt\">–</dd></div><div><dt>Laufzeit</dt><dd id=\"uptime\">–</dd></div><div><dt>Freier Heap</dt><dd id=\"heap\">–</dd></div><div><dt>Minimaler freier Heap</dt><dd id=\"heapMin\">–</dd></div><div><dt>Freier OTA-Speicher</dt><dd id=\"ota\">–</dd></div><div><dt>Neustartursache</dt><dd id=\"resetReason\">–</dd></div><div><dt>Systemprotokoll</dt><dd><a style='color:#2563ab' href='/log'>Anzeigen</a></dd></div></dl></section>");
    html += F("<section><h2>UART-Kommunikation (V1)</h2><dl><div><dt>Gerätekommunikation</dt><dd id=\"uart\">–</dd></div><div><dt>Abfrageintervall</dt><dd id=\"uartInterval\">–</dd></div><div><dt>Fehlende Antworten in Folge</dt><dd id=\"uartMissed\">–</dd></div><div><dt>Letzte gültige Antwort</dt><dd id=\"uartAge\">–</dd></div><div><dt>Gesendete Pakete</dt><dd id=\"uartTx\">–</dd></div><div><dt>Empfangene Pakete</dt><dd id=\"uartRx\">–</dd></div><div><dt>Prüfsummenfehler</dt><dd id=\"uartSum\">–</dd></div><div><dt>CRC-Fehler</dt><dd id=\"uartCrc\">–</dd></div><div><dt>Längenfehler</dt><dd id=\"uartLen\">–</dd></div><div><dt>Empfangs-Timeouts</dt><dd id=\"uartTimeout\">–</dd></div></dl></section>");
    html += F("<section><h2>UART-Rohdaten</h2><p><a href='/uart/rx'>Letzte 10 RX-Pakete</a></p><p><a href='/uart/tx'>Letzte 10 TX-Pakete</a></p></section>");
    html += F("<form method='POST' action='/save'><h2>MQTT-Konfiguration</h2>");

    html += F("<label>MQTT Server</label>");
    html += F("<input name='mqtt_server' value='");
    html += htmlEscape(mqtt_server);
    html += F("' maxlength='79'>");

    html += F("<label>MQTT Port</label><input type='number' name='mqtt_port' min='1' max='65535' required value='");
    html += String(mqtt_port);
    html += F("'>");
    html += F("<label>MQTT Benutzername</label>");
    html += F("<input name='username' value='");
    html += htmlEscape(username);
    html += F("' maxlength='23'>");

    html += F("<label>MQTT Passwort</label>");
    html += F("<input type='password' name='password' value='' maxlength='23' "
              "placeholder='Leer lassen = Passwort beibehalten'>");

    html += F("<label>MQTT Sendeintervall (Sekunden)</label><input type='number' name='interval' min='5' max='3600' required value='");
    html += String(mqtt_publish_interval);
    html += F("'><label><input style='width:auto' type='checkbox' name='changes' value='1'");
    if (mqtt_publish_changes) html += F(" checked");
    html += F("> Zustandsänderungen sofort senden</label>");
    html += F("<h2 style='margin-top:20px'>UART-Konfiguration</h2><label>Abfrageintervall (Sekunden)</label><input id='uartPoll' name='uart_poll' type='number' min='1' max='60' required value='");
    html += String(uart_poll_interval);
    html += F("'><label>Fehlende Antworten bis Ausfallerkennung</label><input id='uartLimit' name='uart_limit' type='number' min='2' max='20' required value='");
    html += String(uart_missed_limit);
    html += F("'><p class='muted'>Resultierende Ausfallzeit (ca.): <span id='uartEstimate'></span></p><button type='submit'>Speichern und neu starten</button>");
    html += F("</form>");

    html += F("<section><h2>System</h2>");
    html += F("<form method='POST' class='system' action='/restart' onsubmit=\"return confirm('ESP neu starten?')\"><button class='restart'>ESP neu starten</button></form>");
    html += F("<form method='POST' class='system' action='/reconnect'><button>MQTT neu verbinden</button></form></section>");
    html += F("<p class=\"muted\" id=\"poll\">Status wird geladen …</p><script>\n"
      "function estimate(){put('uartEstimate',Number(document.getElementById('uartPoll').value)*Number(document.getElementById('uartLimit').value)+' s')}document.getElementById('uartPoll').oninput=estimate;document.getElementById('uartLimit').oninput=estimate;estimate();\n"
      "function put(k,v){document.getElementById(k).textContent=v}\n"
      "let controlState=null,controlBusy=false,dragging=false,controlEpoch=0,timerChoice=120,timerSignature='';const el=k=>document.getElementById(k);const buttons=[...document.querySelectorAll('#control button[data-key]')];function renderControl(s){controlState=s;renderTimer(s);const enabled=!!(s&&s.uart&&!controlBusy);buttons.forEach(b=>{const k=b.dataset.key;const active=!!(s&&s.uart&&s[k]===b.dataset.value);b.classList.toggle('active',active);b.setAttribute('aria-pressed',String(active));b.disabled=!enabled||(k==='fanSpeed'&&s.modeKey==='clothesDrying')});el('controlMode').disabled=!enabled;if(s&&s.uart)el('controlMode').value=s.modeKey;else el('controlMode').selectedIndex=-1;el('controlTarget').disabled=!enabled;el('targetMinus').disabled=!enabled||s.target<=35;el('targetPlus').disabled=!enabled||s.target>=85;if(!dragging){if(s&&s.uart)el('controlTarget').value=s.target;put('controlValue',s&&s.uart?s.target+' %':'–')}}function timerKey(s){return s.state==='on'?'timerOff':'timerOn'}function timerPreview(){el('timerRange').value=timerChoice;put('timerValue',String(timerChoice/60).replace('.',',')+' h');const enabled=!!(controlState&&controlState.uart&&!controlBusy&&!controlState.commandBusy);el('timerMinus').disabled=!enabled||timerChoice<=30;el('timerPlus').disabled=!enabled||timerChoice>=1440}function renderTimer(s){const valid=!!(s&&s.uart);const enabled=valid&&!controlBusy&&!s.commandBusy;const k=valid?timerKey(s):'';const remaining=valid?s[k]:0;const sig=valid?k+':'+remaining:'';if(sig!==timerSignature){if(remaining>0)timerChoice=Math.min(1440,Math.max(30,Math.ceil(remaining/30)*30));timerSignature=sig}put('timerType',valid?(k==='timerOn'?'Einschalt-Timer':'Ausschalt-Timer'):'–');put('timerRemaining',valid?(remaining>0?'Restlaufzeit: '+remaining+' Min. (ca.)':'Inaktiv'):'Keine gültige Geräteantwort');el('timerRange').disabled=!enabled;el('timerStart').disabled=!enabled;el('timerStop').disabled=!enabled||!remaining;put('timerStart',remaining>0?'Timer ändern':'Timer starten');timerPreview()}el('timerRange').oninput=e=>{timerChoice=Number(e.target.value);timerPreview()};el('timerMinus').onclick=()=>{timerChoice=Math.max(30,timerChoice-30);timerPreview()};el('timerPlus').onclick=()=>{timerChoice=Math.min(1440,timerChoice+30);timerPreview()};el('timerStart').onclick=()=>command(timerKey(controlState)+'Minutes',timerChoice);el('timerStop').onclick=()=>command(timerKey(controlState)+'Minutes',0);async function controlFetch(url,opts={}){const c=new AbortController();const t=setTimeout(()=>c.abort(),3000);try{return await fetch(url,{...opts,signal:c.signal,cache:'no-store'})}finally{clearTimeout(t)}}async function command(k,v){if(controlBusy||!controlState||!controlState.uart)return;controlBusy=true;controlEpoch++;renderControl(controlState);const timerCommand=k==='timerOnMinutes'||k==='timerOffMinutes';const message=timerCommand?'timerMessage':'controlMessage';put(message,'Warte auf Geräteantwort …');try{const r=await controlFetch('/control',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:encodeURIComponent(k)+'='+encodeURIComponent(v)});if(!r.ok)throw Error('HTTP '+r.status+': '+(await r.text()||'Keine Antwort'));let matched=false;for(let i=0;i<10;i++){await new Promise(resolve=>setTimeout(resolve,250));const q=await controlFetch('/status');if(!q.ok)throw Error('Status nicht erreichbar');const s=await q.json();renderControl(s);if(!s.uart)throw Error('Keine gültige Geräteantwort');if(String(s[k==='humiditySetpoint'?'target':k==='mode'?'modeKey':timerCommand?k.slice(0,-7):k])===String(v)&&!s.commandBusy){matched=true;break}}if(!matched)throw Error('Änderung nicht bestätigt');put(message,'')}catch(e){put(message,e.message||'Steuerung fehlgeschlagen');}finally{controlBusy=false;controlEpoch++;renderControl(controlState)}}buttons.forEach(b=>b.onclick=()=>command(b.dataset.key,b.dataset.value));el('controlMode').onchange=e=>command('mode',e.target.value);el('controlTarget').oninput=e=>{dragging=true;put('controlValue',e.target.value+' %')};el('controlTarget').onchange=e=>{dragging=false;command('humiditySetpoint',e.target.value)};el('controlTarget').onpointercancel=()=>{dragging=false;renderControl(controlState)};el('targetMinus').onclick=()=>command('humiditySetpoint',Math.max(35,controlState.target-5));el('targetPlus').onclick=()=>command('humiditySetpoint',Math.min(85,controlState.target+5));"
      "async function refresh(){const epoch=controlEpoch;try{const r=await fetch('/status',{cache:'no-store'});if(!r.ok)throw Error();const s=await r.json();if(epoch===controlEpoch&&!controlBusy)renderControl(s);['mode','fan','ip','ssid'].forEach(k=>put(k,s[k]));put('power',s.power);document.getElementById('power').className=s.power==='Ein'?'good':'inactive';put('mqtt',s.mqtt==='verbunden'?'Verbunden':'Getrennt');document.getElementById('mqtt').className=s.mqtt==='verbunden'?'good':'bad';put('error',s.error+' '+(s.errorDisplay||'')+' – '+s.errorText);put('temperature',s.temperature===null?'–':s.temperature.toFixed(1)+' °C');put('defrost',s.defrost===null?'–':s.defrost?'Aktiv':'Nicht aktiv');put('tank',s.tank===null?'–':s.tank+' %'+(s.error===38?' (voll oder fehlt)':s.error===37?' (fehlt)':''));['timerOn','timerOff'].forEach(k=>put(k,s[k]===null?'–':s[k]===0?'Inaktiv':s[k]+' Min. (ca.)'));put('uartInterval',s.uartInterval+' s');put('uartMissed',s.uartMissed+' / '+s.uartLimit);['mode','fan','humidity','target'].forEach(k=>document.getElementById(k).className='');document.getElementById('error').className=s.error===0?'good':(s.error===37||s.error===38)?'warning':'bad';const u=s.uptime.split('T');put('uptime',u[0]+(u[0]==='1'?' Tag, ':' Tage, ')+u[1]);put('humidity',s.humidity+' %');put('target',s.target+' %');put('rssi',s.rssi+' dBm');put('resetReason',({'Software/System restart':'Software-/Systemneustart','Power on':'Einschalten','External System':'Externer Reset','Hardware Watchdog':'Hardware-Watchdog','Software Watchdog':'Software-Watchdog','Exception':'Systemausnahme','Deep-Sleep Wake':'Aufwachen aus Tiefschlaf'})[s.resetReason]||s.resetReason);['heap','heapMin','ota'].forEach(k=>put(k,(s[k]/1024).toFixed(1)+' KiB ('+s[k]+' B)'));put('uart',s.uart?'Verbunden':'Keine gültige Antwort');document.getElementById('uart').className=s.uart?'good':'bad';put('uartAge',s.uartAge===null?'Noch keine':s.uartAge+' s');['uartTx','uartRx','uartSum','uartCrc','uartLen','uartTimeout'].forEach(k=>put(k,s[k]));if(!s.uart){['power','mode','fan','error','humidity','target'].forEach(k=>{put(k,'–');document.getElementById(k).className='inactive'})}put('poll','Automatische Aktualisierung alle 5 Sekunden');}catch(e){if(epoch===controlEpoch&&!controlBusy)renderControl(null);put('poll','Status nicht erreichbar – Werte möglicherweise veraltet');}finally{setTimeout(refresh,5000)}}refresh();\n"
      "</script></body></html>");


    webServer.send(200, "text/html; charset=utf-8", html);
  });

  webServer.on("/log", HTTP_GET, []() {
    webServer.sendHeader("Cache-Control", "no-store");
    webServer.send_P(200, PSTR("text/html; charset=utf-8"), PSTR("<!DOCTYPE html><html lang=\"de\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>Systemprotokoll</title><style>*{box-sizing:border-box}body{font:16px system-ui,Arial,sans-serif;background:#eef2f6;color:#233044;max-width:680px;margin:20px auto;padding:0 12px}section{background:white;border-radius:12px;padding:18px;margin:14px 0}h2{margin:0 0 16px;font-size:20px}.actions{display:flex;flex-wrap:wrap;gap:6px;margin-bottom:12px}.actions button,.actions a{box-sizing:border-box;padding:6px 10px;border:1px solid #aab5c2;border-radius:16px;background:white;color:#233044;font:14px system-ui;text-decoration:none;cursor:pointer}.actions button:disabled{opacity:.5}.actions button.active{background:#2563ab;color:white;border-color:#2563ab}#lines{background:#18212b;color:#e2e8f0;padding:12px;border-radius:8px;min-height:220px;max-height:60vh;overflow:auto;font:13px/1.6 monospace}.entry{display:grid;grid-template-columns:9ch 5ch minmax(0,1fr);gap:8px;overflow-wrap:anywhere;white-space:pre-wrap}.time{color:#aab8c7}.INFO{color:#86efac}.WARN{color:#fbbf24}.ERROR{color:#fca5a5}small{display:block;color:#536174;margin-top:12px}@media(max-width:480px){section{padding:12px}.entry{gap:5px;font-size:12px;grid-template-columns:9ch 5ch minmax(0,1fr)}}</style></head><body><section><h2>Systemprotokoll</h2><div class=\"actions\"><a href=\"/\">Zur Weboberfläche</a><button id=\"pause\">Pausieren</button><button id=\"copy\">Kopieren</button><a href=\"/log/data\" download=\"systemlog.txt\">Herunterladen</a><button id=\"clear\">Löschen</button></div><div id=\"lines\">Lade …</div><small id=\"info\" role=\"status\"></small></section><script>let paused=false,busy=false,epoch=0,raw='';const el=id=>document.getElementById(id),lines=el('lines'),info=el('info');function render(t){raw=t;const bottom=lines.scrollHeight-lines.scrollTop-lines.clientHeight<30;lines.textContent='';const entries=t.trim()?t.trimEnd().split('\\n'):[];for(const line of entries){const m=line.match(/^(\\d+:\\d\\d:\\d\\d)\\s+(INFO|WARN|ERROR)\\s+(.*)$/);const row=document.createElement('div');if(m){row.className='entry';for(let i=1;i<=3;i++){const span=document.createElement('span');span.textContent=m[i];span.className=i===1?'time':i===2?m[2]:'';row.appendChild(span)}}else row.textContent=line;lines.appendChild(row)}if(!entries.length)lines.textContent='Keine Einträge';if(bottom)lines.scrollTop=lines.scrollHeight;info.textContent=entries.length+' von 50 Einträgen · '+(paused?'Pausiert':'Live')}async function request(url,options={}){const c=new AbortController(),timer=setTimeout(()=>c.abort(),3000);try{const r=await fetch(url,{...options,cache:'no-store',signal:c.signal});if(!r.ok)throw Error();return await r.text()}finally{clearTimeout(timer)}}async function refresh(){if(paused||busy)return;busy=true;const e=epoch;try{const t=await request('/log/data');if(e===epoch&&!paused)render(t)}catch(err){if(e===epoch&&!paused)info.textContent='Protokoll nicht erreichbar – Werte möglicherweise veraltet'}finally{busy=false}}el('pause').onclick=e=>{paused=!paused;epoch++;e.target.textContent=paused?'Fortsetzen':'Pausieren';e.target.classList.toggle('active',paused);render(raw);if(!paused)refresh()};el('copy').onclick=async()=>{try{if(navigator.clipboard&&window.isSecureContext){await navigator.clipboard.writeText(raw)}else{const t=document.createElement('textarea');t.value=raw;t.style.position='fixed';t.style.opacity='0';document.body.appendChild(t);t.select();let ok=false;try{ok=document.execCommand('copy')}finally{t.remove()}if(!ok)throw Error()}info.textContent='Protokoll kopiert'}catch(e){info.textContent='Kopieren nicht möglich – bitte herunterladen'}};el('clear').onclick=async()=>{if(!confirm('Systemprotokoll löschen?'))return;epoch++;el('clear').disabled=true;const wasPaused=paused;paused=true;try{await request('/log/clear',{method:'POST'});render('')}catch(e){info.textContent='Löschen fehlgeschlagen'}finally{paused=wasPaused;el('clear').disabled=false;if(!paused)refresh()}};async function tick(){await refresh();setTimeout(tick,5000)}tick();</script></body></html>"));
  });
  webServer.on("/log/data", HTTP_GET, [](){ sendSystemLog(); });
  webServer.on("/log/clear", HTTP_POST, [](){ clearSystemLog(); webServer.send(200,"text/plain","OK"); });
  webServer.on("/control", HTTP_POST, []() {
    commandSource = "WEB";
    String key, value, power, mode, fan;
    unsigned int count=0;
    const char* keys[]={"state","mode","fanSpeed","humiditySetpoint","timerOnMinutes","timerOffMinutes"};
    for (const char* k : keys) { if(webServer.hasArg(k)) { key=k; value=webServer.arg(k); ++count; } }
    if(count!=1) { webServer.send(400,"text/plain","Genau eine Einstellung erforderlich"); return; }
    if (key=="timerOnMinutes" || key=="timerOffMinutes") {
      long n=value.toInt();
      if (String(n)!=value || n<0 || n>1440 || n%30!=0) { webServer.send(400,"text/plain","Ungueltige Timerdauer"); return; }
      int result=handleTimerUpdateRequest(key=="timerOnMinutes", (int)n);
      webServer.sendHeader("Cache-Control","no-store");
      webServer.send(result,"text/plain",result==503?"Keine UART-Verbindung":result==422?"Timer passt nicht zum Betriebszustand":result==409?"Steuerung beschaeftigt oder anderer Timer aktiv":result==202?"Befehl gesendet":"Unveraendert");
      return;
    }
    byte target=0;
    bool valid=false;
    if (key=="state") { valid=value=="on"||value=="off"; power=value; }
    else if (key=="mode") { valid=value=="setpoint"||value=="continuous"||value=="smart"||value=="clothesDrying"; mode=value; }
    else if (key=="fanSpeed") { valid=value=="low"||value=="medium"||value=="high"; fan=value; }
    else if (key=="humiditySetpoint") { long n=value.toInt(); valid=String(n)==value&&n>=35&&n<=85&&n%5==0; if(valid)target=n; }
    if (!valid) { webServer.send(400,"text/plain","Ungueltige Einstellung"); return; }
    if (key=="fanSpeed" && state.mode==clothesDrying) { webServer.send(409,"text/plain","Luefterstufe im Trocknungsmodus gesperrt"); return; }
    int result=handleStateUpdateRequest(power,mode,fan,target);
    webServer.sendHeader("Cache-Control","no-store");
    webServer.send(result,"text/plain",result==503?"Keine UART-Verbindung":result==409?"Steuerung beschaeftigt":result==202?"Befehl gesendet":"Unveraendert");
  });
  webServer.on("/status", HTTP_GET, []() {
    DynamicJsonDocument doc(2048);
    doc["state"] = state.powerOn ? "on" : "off";
    doc["modeKey"] = state.mode == setpoint ? "setpoint" : state.mode == continuous ? "continuous" : state.mode == smart ? "smart" : state.mode == clothesDrying ? "clothesDrying" : "";
    doc["fanSpeed"] = state.fanSpeed == low ? "low" : state.fanSpeed == medium ? "medium" : state.fanSpeed == high ? "high" : "";
    doc["commandBusy"] = deviceCommandBusy();
    doc["power"] = state.powerOn ? "Ein" : "Aus";
    doc["humidity"] = state.currentHumidity;
    doc["target"] = state.humiditySetpoint;
    doc["mode"] = state.mode == setpoint ? "Sollwert" : state.mode == continuous ? "Dauerbetrieb" : state.mode == smart ? "Smart" : state.mode == clothesDrying ? "Wäschetrocknung" : "Unbekannt";
    doc["fan"] = state.fanSpeed == low ? "Niedrig" : state.fanSpeed == medium ? "Mittel" : state.fanSpeed == high ? "Hoch" : "Unbekannt";
    doc["error"] = state.errorCode;
    doc["mqtt"] = mqttClient.connected() ? "verbunden" : "getrennt";
    doc["uptime"] = getUptimeString(uptimeSeconds());
    doc["rssi"] = WiFi.RSSI();
    doc["heap"] = ESP.getFreeHeap();
    doc["heapMin"] = minimumFreeHeap;
    doc["resetReason"] = systemResetReason;
    doc["ota"] = ESP.getFreeSketchSpace();
    doc["ip"] = WiFi.localIP().toString();
    doc["ssid"] = WiFi.SSID();
    doc["uart"] = uartDeviceConnected();
    doc["uartMissed"] = uartMissedReplies;
    doc["uartLimit"] = uart_missed_limit;
    doc["uartInterval"] = uart_poll_interval;
    if (uartDeviceConnected()) {
      doc["temperature"] = temperatureCurrent;
      doc["defrost"] = defrosting;
      doc["tank"] = tankWaterLevelRaw;
      doc["timerOn"] = timerOnMinutes;
      doc["timerOff"] = timerOffMinutes;
      doc["errorDisplay"] = errorDisplay(state.errorCode);
      doc["errorText"] = errorText(state.errorCode);
    } else {
      doc["temperature"] = nullptr;
      doc["defrost"] = nullptr;
      doc["tank"] = nullptr;
      doc["timerOn"] = nullptr;
      doc["timerOff"] = nullptr;
      doc["errorDisplay"] = nullptr;
      doc["errorText"] = nullptr;
    }
    if (uartStatusSeen) doc["uartAge"] = (millis() - uartLastStatus) / 1000UL;
    else doc["uartAge"] = nullptr;
    doc["uartTx"] = uartTxPackets;
    doc["uartRx"] = uartRxPackets;
    doc["uartSum"] = uartChecksumErrors;
    doc["uartCrc"] = uartCrcErrors;
    doc["uartLen"] = uartLengthErrors;
    doc["uartTimeout"] = uartTimeouts;
    String body;
    serializeJson(doc, body);
    webServer.sendHeader("Cache-Control", "no-store");
    webServer.send(200, "application/json", body);
  });
  webServer.on("/uart/rx", HTTP_GET, []() {
    webServer.sendHeader("Cache-Control", "no-store");
    webServer.send(200, "text/plain; charset=utf-8", uartHistoryText(false));
  });
  webServer.on("/uart/tx", HTTP_GET, []() {
    webServer.sendHeader("Cache-Control", "no-store");
    webServer.send(200, "text/plain; charset=utf-8", uartHistoryText(true));
  });
  webServer.on("/save", HTTP_POST, []() {
    if (!webServer.hasArg("mqtt_server")) {
      webServer.send(400, "text/plain", "MQTT Server fehlt");
      return;
    }

    String portText = webServer.arg("mqtt_port");
    unsigned long port = 0;
    bool valid = portText.length() > 0 && portText.length() <= 5;
    for (unsigned int i = 0; valid && i < portText.length(); i++) {
      if (portText[i] < '0' || portText[i] > '9') valid = false;
      else port = port * 10 + portText[i] - '0';
    }
    if (!valid || port == 0 || port > 65535 || webServer.arg("mqtt_server").length() == 0 ||
        webServer.arg("mqtt_server").length() >= sizeof(mqtt_server) ||
        webServer.arg("username").length() >= sizeof(username) ||
        webServer.arg("password").length() >= sizeof(password)) {
      webServer.send(400, "text/plain", "Ungueltige MQTT-Einstellungen");
      return;
    }
    String intervalText = webServer.arg("interval");
    unsigned long interval = 0;
    bool intervalValid = intervalText.length() > 0 && intervalText.length() <= 4;
    for (unsigned int i = 0; intervalValid && i < intervalText.length(); ++i) {
      if (intervalText[i] < '0' || intervalText[i] > '9') intervalValid = false;
      else interval = interval * 10 + intervalText[i] - '0';
    }
    if (!intervalValid || interval < 5 || interval > 3600) { webServer.send(400, "text/plain", "Ungueltiges MQTT-Intervall"); return; }
    String pollText = webServer.arg("uart_poll"), limitText = webServer.arg("uart_limit");
    bool uartValid = pollText.length() > 0 && pollText.length() <= 2 && limitText.length() > 0 && limitText.length() <= 2;
    for (unsigned int i=0; i<pollText.length(); ++i) if (pollText[i]<'0' || pollText[i]>'9') uartValid=false;
    for (unsigned int i=0; i<limitText.length(); ++i) if (limitText[i]<'0' || limitText[i]>'9') uartValid=false;
    long poll = pollText.toInt(), limit = limitText.toInt();
    if (!uartValid || poll < 1 || poll > 60 || limit < 2 || limit > 20) { webServer.send(400, "text/plain", "Ungueltige UART-Einstellungen"); return; }
    uint16_t oldPoll = uart_poll_interval;
    uint8_t oldLimit = uart_missed_limit;
    uart_poll_interval = poll;
    uart_missed_limit = limit;
    uint16_t oldInterval = mqtt_publish_interval;
    bool oldChanges = mqtt_publish_changes;
    mqtt_publish_interval = interval;
    mqtt_publish_changes = webServer.hasArg("changes");
    char oldServer[sizeof(mqtt_server)], oldUser[sizeof(username)], oldPassword[sizeof(password)];
    memcpy(oldServer, mqtt_server, sizeof(mqtt_server));
    memcpy(oldUser, username, sizeof(username));
    memcpy(oldPassword, password, sizeof(password));
    uint16_t oldPort = mqtt_port;
    mqtt_port = port;
    webServer.arg("mqtt_server").toCharArray(mqtt_server, sizeof(mqtt_server));
    webServer.arg("username").toCharArray(username, sizeof(username));

    if (webServer.hasArg("password") && webServer.arg("password").length() > 0) {
      webServer.arg("password").toCharArray(password, sizeof(password));
    }

    if (!saveConfig()) {
      memcpy(mqtt_server, oldServer, sizeof(mqtt_server));
      memcpy(username, oldUser, sizeof(username));
      memcpy(password, oldPassword, sizeof(password));
      mqtt_port = oldPort;
      uart_poll_interval = oldPoll;
      uart_missed_limit = oldLimit;
      mqtt_publish_interval = oldInterval;
      mqtt_publish_changes = oldChanges;
      webServer.send(500, "text/plain; charset=utf-8", String("Konfiguration konnte nicht gespeichert werden: ") + configSaveError);
      return;
    }

    sendRestartPage(true);

    requestRestart();
  });

  webServer.on("/restart", HTTP_POST, []() {
    sendRestartPage(false);
    requestRestart();
  });
  webServer.on("/reconnect", HTTP_POST, []() {
    webServer.sendHeader("Location", "/");
    webServer.send(303, "text/plain", "");
    mqttReconnectRequested = true;
  });
  webServer.begin();
}

