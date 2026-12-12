bool saveConfig() {
  DynamicJsonDocument json(512);
  json["mqtt_server"] = mqtt_server;
  json["username"] = username;
  json["mqtt_port"] = mqtt_port;
  json["password"] = password;

  File configFile = SPIFFS.open("/config.tmp", "w");
  if (!configFile) {
    return false;
  }

  size_t written = serializeJson(json, configFile);
  configFile.close();
  if (written != measureJson(json)) { SPIFFS.remove("/config.tmp"); return false; }
  if (!SPIFFS.rename("/config.tmp", "/config.json")) { SPIFFS.remove("/config.tmp"); return false; }
  return true;
}

void loadConfig() {
  if (!SPIFFS.begin()) {
    return;
  }

  if (!SPIFFS.exists("/config.json")) {
    return;
  }

  File configFile = SPIFFS.open("/config.json", "r");
  if (!configFile) {
    return;
  }

  DynamicJsonDocument json(512);
  DeserializationError error = deserializeJson(json, configFile);
  configFile.close();

  if (error) {
    return;
  }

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
