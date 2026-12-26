const char* configSaveError = "";
bool logConfigFailure() {
  char msg[76];
  snprintf(msg,sizeof(msg),"ERROR [Konfiguration] %s",configSaveError);
  logEvent(msg);
  return false;
}
bool saveConfig() {
  configSaveError = "Temporäre Datei konnte nicht geöffnet werden";
  DynamicJsonDocument json(768);
  json["mqtt_server"] = mqtt_server;
  json["username"] = username;
  json["mqtt_port"] = mqtt_port;
  json["password"] = password;
  json["mqtt_publish_interval"] = mqtt_publish_interval;
  json["mqtt_publish_changes"] = mqtt_publish_changes;
  json["uart_poll_interval"] = uart_poll_interval;
  json["uart_missed_limit"] = uart_missed_limit;

  File configFile = SPIFFS.open("/config.tmp", "w");
  if (!configFile) {
    return logConfigFailure();
  }

  size_t written = serializeJson(json, configFile);
  configFile.close();
  if (written != measureJson(json)) {
    configSaveError = "Temporäre Datei unvollständig";
    SPIFFS.remove("/config.tmp");
    return logConfigFailure();
  }
  if (SPIFFS.exists("/config.json")) {
    if (SPIFFS.exists("/config.bak") && !SPIFFS.remove("/config.bak")) {
      configSaveError = "Alte Sicherung konnte nicht entfernt werden";
      return logConfigFailure();
    }
    if (!SPIFFS.rename("/config.json", "/config.bak")) {
      configSaveError = "Konfiguration konnte nicht gesichert werden";
      return logConfigFailure();
    }
  }
  if (!SPIFFS.rename("/config.tmp", "/config.json")) {
    configSaveError = "Neue Konfiguration konnte nicht übernommen werden";
    if (SPIFFS.exists("/config.bak") && !SPIFFS.rename("/config.bak", "/config.json"))
      configSaveError = "Übernahme fehlgeschlagen; Sicherung bleibt erhalten";
    return logConfigFailure();
  }
  configSaveError = "";
  logEvent("INFO [Konfiguration] Einstellungen gespeichert");
  return true;
}

void loadConfig() {
  if (!SPIFFS.begin()) {
    return;
  }

  File configFile = SPIFFS.open(SPIFFS.exists("/config.json") ? "/config.json" : "/config.bak", "r");
  if (!configFile) {
    return;
  }

  DynamicJsonDocument json(768);
  DeserializationError error = deserializeJson(json, configFile);
  configFile.close();

  if (error) {
    configFile = SPIFFS.open("/config.bak", "r");
    if (!configFile) return;
    json.clear();
    error = deserializeJson(json, configFile);
    configFile.close();
    if (error) return;
  }

  unsigned long poll = json["uart_poll_interval"] | 5UL;
  unsigned long missed = json["uart_missed_limit"] | 6UL;
  uart_poll_interval = poll >= 1 && poll <= 60 ? poll : 5;
  uart_missed_limit = missed >= 2 && missed <= 20 ? missed : 6;
  unsigned long interval = json["mqtt_publish_interval"] | 60UL;
  mqtt_publish_interval = interval >= 5 && interval <= 3600 ? interval : 60;
  mqtt_publish_changes = json["mqtt_publish_changes"] | true;
  unsigned long savedPort = json["mqtt_port"] | 1883UL;
  mqtt_port = (savedPort > 0 && savedPort <= 65535) ? savedPort : 1883;

  const char* savedMqttServer = json["mqtt_server"];
  const char* savedUsername   = json["username"];
  const char* savedPassword   = json["password"];

  if (savedMqttServer != nullptr) {
    strlcpy(mqtt_server, savedMqttServer, sizeof(mqtt_server));
  }

  if (savedUsername != nullptr) {
    strlcpy(username, savedUsername, sizeof(username));
  }

  if (savedPassword != nullptr) {
    strlcpy(password, savedPassword, sizeof(password));
  }
}
