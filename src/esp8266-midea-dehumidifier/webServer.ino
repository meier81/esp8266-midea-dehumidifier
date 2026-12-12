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
    html += F("<div class='status'><b>Entfeuchter:</b> ");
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
    html += F("</body></html>");

    webServer.send(200, "text/html; charset=utf-8", html);
  });

  webServer.on("/save", HTTP_POST, []() {
    if (!webServer.hasArg("mqtt_server")) {
      webServer.send(400, "text/plain", "MQTT Server fehlt");
      return;
    }

    webServer.arg("mqtt_server").toCharArray(mqtt_server, sizeof(mqtt_server));
    webServer.arg("username").toCharArray(username, sizeof(username));

    if (webServer.hasArg("password") && webServer.arg("password").length() > 0) {
      webServer.arg("password").toCharArray(password, sizeof(password));
    }

    saveConfig();

    webServer.send(
      200,
      "text/html; charset=utf-8",
      "<!DOCTYPE html><html><head><meta charset='utf-8'></head>"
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

