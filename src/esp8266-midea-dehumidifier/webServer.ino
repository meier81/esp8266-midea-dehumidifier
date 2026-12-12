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

void setupWebServer() {
  webServer.on("/", HTTP_GET, []() {
    String html;
    html.reserve(4000);

    html += F("<!DOCTYPE html><html><head>");
    html += F("<meta charset='utf-8'>");
    html += F("<meta name='viewport' content='width=device-width,initial-scale=1'>");
    html += F("<title>Midea Dehumidifier</title>");
    html += F("<style>");
    html += F("body{font-family:Arial,sans-serif;max-width:600px;margin:30px auto;padding:0 15px;}");
    html += F("input{width:100%;box-sizing:border-box;padding:8px;margin:5px 0 15px;}");
    html += F("button{padding:10px 20px;}");
    html += F(".status{background:#eee;padding:15px;margin-bottom:20px;}");
    html += F("body{background:#f4f6f8;color:#233044;} .status,form{background:white;border-radius:8px;padding:15px;margin-bottom:15px;} button{cursor:pointer;} </style></head><body>");

    html += F("<h2>Midea Dehumidifier</h2>");

    html += F("<div class='status'>");
    html += F("<b>Hostname:</b> ");
    html += identifier;
    html += F("<br><b>Firmware:</b> ");
    html += FIRMWARE_VERSION;
    html += F("<br><b>WLAN:</b> ");
    html += htmlEscape(WiFi.SSID());
    html += F("<br><b>IP:</b> ");
    html += WiFi.localIP().toString();
    html += F("<br><b>RSSI:</b> ");
    html += String(WiFi.RSSI());
    html += F(" dBm<br><b>MQTT:</b> ");
    html += mqttClient.connected() ? F("verbunden") : F("nicht verbunden");
    html += F("<br><b>MAC:</b> ");
    html += WiFi.macAddress();
    html += F("<br><b>Laufzeit:</b> ");
    html += getUptimeString(uptimeSeconds());
    html += F("<br><b>Freier Heap:</b> ");
    html += String(ESP.getFreeHeap());
    html += F(" Bytes<br><b>Freier OTA-Speicher:</b> ");
    html += String(ESP.getFreeSketchSpace());
    html += F(" Bytes</div>");
    html += F("<div class='status' id='live'><b>Entfeuchter:</b> ");
    html += state.powerOn ? F("Ein") : F("Aus");
    html += F("<br><b>Feuchte:</b> ");
    html += String(state.currentHumidity);
    html += F(" %<br><b>Sollwert:</b> ");
    html += String(state.humiditySetpoint);
    html += F(" %<br><b>Fehlercode:</b> ");
    html += String(state.errorCode);
    html += F("</div>");

    html += F("<form method='POST' action='/save'>");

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

    html += F("<button type='submit'>Speichern</button>");
    html += F("</form>");

    html += F("<form method='POST' action='/restart' onsubmit=\"return confirm('ESP neu starten?')\"><button>ESP neu starten</button></form>");
    html += F("<form method='POST' action='/reconnect'><button>MQTT neu verbinden</button></form>");
    html += F("<script>setInterval(function(){fetch('/status',{cache:'no-store'}).then(function(r){if(!r.ok)throw Error();return r.json()}).then(function(s){document.getElementById('live').textContent='Entfeuchter: '+s.power+' | Feuchte: '+s.humidity+' % | Soll: '+s.target+' % | Modus: '+s.mode+' | Luefter: '+s.fan+' | Fehler: '+s.error+' | MQTT: '+s.mqtt+' | Laufzeit: '+s.uptime+' | RSSI: '+s.rssi+' dBm | Heap: '+s.heap+' Bytes'}).catch(function(){})},5000);</script></body></html>");

    webServer.send(200, "text/html; charset=utf-8", html);
  });

  webServer.on("/status", HTTP_GET, []() {
    DynamicJsonDocument doc(512);
    doc["power"] = state.powerOn ? "Ein" : "Aus";
    doc["humidity"] = state.currentHumidity;
    doc["target"] = state.humiditySetpoint;
    doc["mode"] = state.mode == setpoint ? "Sollwert" : state.mode == continuous ? "Dauerbetrieb" : state.mode == smart ? "Smart" : state.mode == clothesDrying ? "Waeschetrocknung" : "Unbekannt";
    doc["fan"] = state.fanSpeed == low ? "Niedrig" : state.fanSpeed == medium ? "Mittel" : state.fanSpeed == high ? "Hoch" : "Unbekannt";
    doc["error"] = state.errorCode;
    doc["mqtt"] = mqttClient.connected() ? "verbunden" : "getrennt";
    doc["uptime"] = getUptimeString(uptimeSeconds());
    doc["rssi"] = WiFi.RSSI();
    doc["heap"] = ESP.getFreeHeap();
    String body;
    serializeJson(doc, body);
    webServer.sendHeader("Cache-Control", "no-store");
    webServer.send(200, "application/json", body);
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
      webServer.send(500, "text/plain", "Konfiguration konnte nicht gespeichert werden");
      return;
    }

    webServer.send(
      200,
      "text/html; charset=utf-8",
      "<!DOCTYPE html><html><head><meta charset='utf-8'><meta http-equiv='refresh' content='20;url=/'></head>"
      "<body><h2>Gespeichert</h2>"
      "<p>Das Gerät wird neu gestartet...</p></body></html>"
    );

    requestRestart();
  });

  webServer.on("/restart", HTTP_POST, []() {
    webServer.send(200, "text/html; charset=utf-8", "<meta http-equiv='refresh' content='20;url=/'><p>ESP startet neu...</p>");
    requestRestart();
  });
  webServer.on("/reconnect", HTTP_POST, []() {
    webServer.sendHeader("Location", "/");
    webServer.send(303, "text/plain", "");
    mqttReconnectRequested = true;
  });
  webServer.begin();
}

