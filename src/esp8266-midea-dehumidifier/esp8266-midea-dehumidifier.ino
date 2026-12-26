int handleTimerUpdateRequest(bool onTimer, int minutes);
#include "types.h"
#include "wifi.h"

#include <ESP8266WiFi.h>
#include <DNSServer.h>
#include <ESP8266WebServer.h>
#include <ArduinoJson.h>
#include <WiFiManager.h>
#include <PubSubClient.h>
#include <ArduinoOTA.h>
#include <FS.h>

dehumidifierState_t state;
extern float temperatureCurrent;
extern bool defrosting;
extern byte tankWaterLevelRaw;
bool uartDeviceConnected();
const char* errorDisplay(byte code);
const char* errorText(byte code);
extern bool timerOnActive, timerOffActive;
extern uint16_t timerOnMinutes, timerOffMinutes;
static dehumidifierState_t publishedState;
static bool publishedDefrost = false;
static byte publishedTank = 0;
static bool publishedTimerOn = false, publishedTimerOff = false;
static uint16_t publishedTimerOnMinutes = 0, publishedTimerOffMinutes = 0;
unsigned long lastStatePublish = 0;
bool uartPublished = false;
bool uartPublishedConnected = false;
unsigned long uartPublishAttempt = 0;

byte serialRxBuf[255];
byte serialTxBuf[255];

WiFiManager wifiManager;
WiFiClient wifiClient;
PubSubClient mqttClient;
ESP8266WebServer webServer(80);

unsigned long lastMqttConnectionAttempt = millis();
const long mqttConnectionInterval = 60000;

unsigned long statusPollPreviousMillis = millis();
extern bool uartStatusSeen;

char identifier[24];
#define FIRMWARE_PREFIX "comfee"
#define FIRMWARE_VERSION "2026.12.0-dev5"
extern uint32_t minimumFreeHeap;
extern const char* commandSource;
extern String systemResetReason;
void logEvent(const char* message);
void sampleHeap();
void monitorDiagnostics();
int handleStateUpdateRequest(String requestedState, String mode, String fanSpeed, byte humiditySetpoint);

#define AVAILABILITY_ONLINE "Online"
#define AVAILABILITY_OFFLINE "Offline"
char MQTT_TOPIC_AVAILABILITY[128];
char MQTT_TOPIC_STATE[128];
char MQTT_TOPIC_COMMAND[128];

char MQTT_TOPIC_AUTOCONF_WIFI_SENSOR[128];
char MQTT_TOPIC_AUTOCONF_HUMIDITY_SENSOR[128];

char MQTT_TOPIC_AUTOCONF_FAN[128];
char MQTT_TOPIC_AUTOCONF_HUMIDIFIER[128];

bool shouldSaveConfig = false;
bool restartRequested = false;
bool mqttReconnectRequested = false;
unsigned long restartAt = 0;
unsigned long uptimeLast = 0;
unsigned long uptimeTotal = 0;
unsigned long uptimeRemainder = 0;
bool saveConfig();
void setupWebServer();
void requestRestart();
unsigned long uptimeSeconds();

void saveConfigCallback () {
  shouldSaveConfig = true;
}

void setup() {
  Serial.begin(9600);
  systemResetReason = ESP.getResetReason();
  logEvent("INFO [System] Firmware " FIRMWARE_VERSION " gestartet");
  logEvent((String("INFO [System] Reset: ") + systemResetReason).c_str());
  sampleHeap();

  //Initializing with defaults until we have a status update
  state.powerOn = false;
  state.fanSpeed = low;
  state.mode = setpoint;
  state.humiditySetpoint = 55;
  state.currentHumidity = 45;
  state.errorCode = 0;

  delay(3000);
  updateAndSendNetworkStatus(false);

  snprintf(identifier, sizeof(identifier), "dehumidifier_%X", ESP.getChipId());
  snprintf(MQTT_TOPIC_AVAILABILITY, 127, "%s/%s/LWT", FIRMWARE_PREFIX, identifier);
  snprintf(MQTT_TOPIC_STATE, 127, "%s/%s/STATE", FIRMWARE_PREFIX, identifier);
  snprintf(MQTT_TOPIC_COMMAND, 127, "%s/%s/cmnd", FIRMWARE_PREFIX, identifier);

  snprintf(MQTT_TOPIC_AUTOCONF_HUMIDITY_SENSOR, 127, "homeassistant/sensor/%s/%s_humidity/config", FIRMWARE_PREFIX, identifier);
  snprintf(MQTT_TOPIC_AUTOCONF_WIFI_SENSOR, 127, "homeassistant/sensor/%s/%s_wifi/config", FIRMWARE_PREFIX, identifier);

  snprintf(MQTT_TOPIC_AUTOCONF_FAN, 127, "homeassistant/select/%s/%s_fan/config", FIRMWARE_PREFIX, identifier);
  snprintf(MQTT_TOPIC_AUTOCONF_HUMIDIFIER, 127, "homeassistant/humidifier/%s/%s_dehumidifier/config", FIRMWARE_PREFIX, identifier);

  WiFi.hostname(identifier);

  loadConfig();

  setupWifi();
  monitorDiagnostics();
  setupWebServer();
  setupOTA();

  mqttClient.setServer(mqtt_server, mqtt_port);
  mqttClient.setKeepAlive(10);
  mqttClient.setBufferSize(2048);
  mqttClient.setCallback(mqttCallback);

  mqttReconnect();
}

void setupOTA() {
  ArduinoOTA.setHostname(identifier);

  // Schutz vor versehentlichem OTA-Flashen
  ArduinoOTA.setPassword(identifier);

  ArduinoOTA.onStart([](){ logEvent("INFO [OTA] Update gestartet"); });
  ArduinoOTA.onEnd([](){ logEvent("INFO [OTA] Update abgeschlossen"); });
  ArduinoOTA.onError([](ota_error_t error){ char msg[64]; snprintf(msg,sizeof(msg),"ERROR [OTA] Fehler %u",(unsigned)error); logEvent(msg); });
  ArduinoOTA.begin();
}


unsigned long uptimeSeconds() {
  unsigned long now = millis();
  unsigned long elapsed = now - uptimeLast;
  uptimeLast = now;
  uptimeTotal += elapsed / 1000UL;
  uptimeRemainder += elapsed % 1000UL;
  uptimeTotal += uptimeRemainder / 1000UL;
  uptimeRemainder %= 1000UL;
  return uptimeTotal;
}

void requestRestart() {
  logEvent("INFO [System] Neustart angefordert");
  restartRequested = true;
  restartAt = millis();
}

void loop() {
  uptimeSeconds();
  if (restartRequested && millis() - restartAt >= 1000UL) {
    if (mqttClient.connected()) {
      mqttClient.publish(MQTT_TOPIC_AVAILABILITY, AVAILABILITY_OFFLINE, true);
      mqttClient.disconnect();
    }
    ESP.restart();
  }
  if (mqttReconnectRequested && !restartRequested) {
    mqttReconnectRequested = false;
    logEvent("INFO [MQTT] Manuelle Wiederverbindung");
    if (mqttClient.connected()) {
      mqttClient.publish(MQTT_TOPIC_AVAILABILITY, AVAILABILITY_OFFLINE, true);
      mqttClient.disconnect();
    }
    lastMqttConnectionAttempt = millis();
    mqttReconnect();
  }
  webServer.handleClient();
  ArduinoOTA.handle();
  handleUart();
  mqttClient.loop();
  monitorDiagnostics();
  bool connected = uartDeviceConnected();
  bool critical = connected && (state.errorCode != publishedState.errorCode || defrosting != publishedDefrost || tankWaterLevelRaw != publishedTank);
  bool changed = connected && (state.powerOn != publishedState.powerOn || state.mode != publishedState.mode || state.fanSpeed != publishedState.fanSpeed || state.humiditySetpoint != publishedState.humiditySetpoint || timerOnActive != publishedTimerOn || timerOffActive != publishedTimerOff);
  bool timerChanged = connected && (timerOnActive != publishedTimerOn || timerOffActive != publishedTimerOff || timerOnMinutes != publishedTimerOnMinutes || timerOffMinutes != publishedTimerOffMinutes);
  if (mqttClient.connected() && (!uartPublished || uartPublishedConnected != connected || critical || timerChanged || (mqtt_publish_changes && changed) || millis() - lastStatePublish >= mqtt_publish_interval * 1000UL) && millis() - uartPublishAttempt >= 1000UL) {
    uartPublishAttempt = millis();
    publishState();
  }

  if (uart_poll_interval * 1000UL <= (millis() - statusPollPreviousMillis)) {
    statusPollPreviousMillis = millis();
    getStatus();
  }

  if (!mqttClient.connected() && (mqttConnectionInterval <= (millis() - lastMqttConnectionAttempt)) )  {
    lastMqttConnectionAttempt = millis();
    mqttReconnect();
  }
}

void setupWifi() {
  wifiManager.setDebugOutput(false);
  wifiManager.setSaveConfigCallback(saveConfigCallback);

  // Die Parameter erst jetzt erzeugen.
  // loadConfig() wurde in setup() bereits vorher ausgeführt,
  // daher enthalten mqtt_server, username und password
  // hier bereits die gespeicherten Werte.
  WiFiManagerParameter custom_mqtt_server(
    "server",
    "mqtt server",
    mqtt_server,
    sizeof(mqtt_server)
  );

  WiFiManagerParameter custom_mqtt_user(
    "user",
    "MQTT username",
    username,
    sizeof(username)
  );

  WiFiManagerParameter custom_mqtt_pass(
    "pass",
    "MQTT password",
    password,
    sizeof(password)
  );

  wifiManager.addParameter(&custom_mqtt_server);
  wifiManager.addParameter(&custom_mqtt_user);
  wifiManager.addParameter(&custom_mqtt_pass);

WiFi.hostname(identifier);

// Konfigurationsportal maximal 5 Minuten geöffnet lassen.
// Dadurch bleibt der Fallback-AP nach einem Stromausfall
// nicht dauerhaft aktiv.
wifiManager.setConfigPortalTimeout(300);

if (!wifiManager.autoConnect(identifier)) {
  ESP.restart();
}

mqttClient.setClient(wifiClient);

  // Nur wenn das Konfigurationsportal tatsächlich neue Werte
  // gespeichert hat, übernehmen und speichern wir diese.
  if (shouldSaveConfig) {
    strlcpy(
      mqtt_server,
      custom_mqtt_server.getValue(),
      sizeof(mqtt_server)
    );

    strlcpy(
      username,
      custom_mqtt_user.getValue(),
      sizeof(username)
    );

    strlcpy(
      password,
      custom_mqtt_pass.getValue(),
      sizeof(password)
    );

    saveConfig();
  }
}

void resetWifiSettingsAndReboot() {
  wifiManager.resetSettings();
  updateAndSendNetworkStatus(false);
  delay(3000);
  ESP.restart();
}

void mqttReconnect() {
  if (mqttClient.connect(
        identifier,
        username,
        password,
        MQTT_TOPIC_AVAILABILITY,
        1,
        true,
        AVAILABILITY_OFFLINE
      )) {

    mqttClient.publish(MQTT_TOPIC_AVAILABILITY, AVAILABILITY_ONLINE, true);
    updateAndSendNetworkStatus(true);
    publishAutoConfig();
    uartPublished = false;

    // Subscribe only after polling the current appliance status.
    mqttClient.subscribe(MQTT_TOPIC_COMMAND);
  } else {
    char msg[64]; snprintf(msg,sizeof(msg),"WARN [MQTT] Verbindungsfehler %d",mqttClient.state()); logEvent(msg);
  }
}

boolean isMqttConnected() {
  return mqttClient.connected();
}

String getUptimeString(unsigned long uptimeSec) {
  unsigned long days = uptimeSec / 86400UL;
  unsigned long hours = (uptimeSec % 86400UL) / 3600UL;
  unsigned long minutes = (uptimeSec % 3600UL) / 60UL;
  unsigned long seconds = uptimeSec % 60UL;

  char uptime[24];

  snprintf(
    uptime,
    sizeof(uptime),
    "%luT%02lu:%02lu:%02lu",
    days,
    hours,
    minutes,
    seconds
  );

  return String(uptime);
}

void publishState() {
  DynamicJsonDocument stateJson(2048);
  char payload[1536];

  unsigned long uptimeSec = uptimeSeconds();

  bool connected = uartDeviceConnected();
  stateJson["uartConnected"] = connected;
  if (uartStatusSeen) {
  stateJson["state"] = state.powerOn ? "on" : "off";
  stateJson["humiditySetpoint"] = state.humiditySetpoint;
  stateJson["humidityCurrent"] = state.currentHumidity;
  stateJson["errorCode"] = state.errorCode;

    stateJson["temperatureCurrent"] = temperatureCurrent;
    stateJson["defrosting"] = defrosting;
    stateJson["tankWaterLevel"] = tankWaterLevelRaw <= 100 ? tankWaterLevelRaw : 100;
    stateJson["tankStatus"] = state.errorCode == 38 ? "fullOrMissing" : state.errorCode == 37 ? "missing" : "ok";
    stateJson["timerActive"] = timerOnActive || timerOffActive;
    stateJson["timerOnActive"] = timerOnActive;
    stateJson["timerOffActive"] = timerOffActive;
    stateJson["timerOnMinutes"] = timerOnMinutes;
    stateJson["timerOffMinutes"] = timerOffMinutes;
    stateJson["errorDisplay"] = errorDisplay(state.errorCode);
    stateJson["errorText"] = errorText(state.errorCode);

  switch (state.fanSpeed) {
    case low:
      stateJson["fanSpeed"] = "low";
      break;

    case medium:
      stateJson["fanSpeed"] = "medium";
      break;

    case high:
      stateJson["fanSpeed"] = "high";
      break;
  }

  switch (state.mode) {
    case setpoint:
      stateJson["mode"] = "setpoint";
      break;

    case continuous:
      stateJson["mode"] = "continuous";
      break;

    case smart:
      stateJson["mode"] = "smart";
      break;

    case clothesDrying:
      stateJson["mode"] = "clothesDrying";
      break;
  }

  }

  // Systeminformationen im Tasmota-Stil
  stateJson["IPAddress"] = WiFi.localIP().toString();
  stateJson["Wifi_RSSI"] = WiFi.RSSI();
  stateJson["Wifi_SSId"] = WiFi.SSID();
  stateJson["Version"] = FIRMWARE_VERSION;
  sampleHeap();
  stateJson["HeapFree"] = ESP.getFreeHeap();
  stateJson["HeapMin"] = minimumFreeHeap;
  stateJson["ResetReason"] = systemResetReason;
  stateJson["UptimeSec"] = uptimeSec;
  stateJson["Uptime"] = getUptimeString(uptimeSec);

  if (measureJson(stateJson) >= sizeof(payload)) return;
  serializeJson(stateJson, payload, sizeof(payload));
  if (mqttClient.publish(MQTT_TOPIC_STATE, payload, true)) {
    uartPublished = true;
    uartPublishedConnected = connected;
    lastStatePublish = millis();
    publishedState = state;
    publishedDefrost = defrosting;
    publishedTank = tankWaterLevelRaw;
    publishedTimerOn = timerOnActive;
    publishedTimerOff = timerOffActive;
    publishedTimerOnMinutes = timerOnMinutes;
    publishedTimerOffMinutes = timerOffMinutes;
  }
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  if (strcmp(topic, MQTT_TOPIC_COMMAND) == 0) {
    DynamicJsonDocument commandJson(256);

    DeserializationError err = deserializeJson(commandJson, payload, length);

    if (!err) {
      commandSource = "MQTT";
      bool onTimer = commandJson.containsKey("timerOnMinutes");
      bool offTimer = commandJson.containsKey("timerOffMinutes");
      if (onTimer || offTimer) {
        // Timer writes are deliberately separate from ordinary device commands.
        if (onTimer && offTimer) return;
        if (commandJson.as<JsonObject>().size() != 1) return;
        JsonVariant value = commandJson[onTimer ? "timerOnMinutes" : "timerOffMinutes"];
        if (!value.is<int>()) return;
        handleTimerUpdateRequest(onTimer, value.as<int>());
        return;
      }
      handleStateUpdateRequest(
        commandJson["state"].as<String>(),
        commandJson["mode"].as<String>(),
        commandJson["fanSpeed"].as<String>(),
        commandJson["humiditySetpoint"].as<byte>()
      );

    }
  }
}

void publishAutoConfig() {
  char mqttPayload[2048];

  DynamicJsonDocument device(256);
  DynamicJsonDocument autoconfPayload(1024);

  StaticJsonDocument<64> identifiersDoc;
  JsonArray identifiers = identifiersDoc.to<JsonArray>();
  identifiers.add(identifier);

  // Gemeinsame Geräteinformationen
  device["identifiers"] = identifiers;
  device["manufacturer"] = "Midea Group Co., Ltd.";
  device["model"] = "Generic Dehumidifier";
  device["name"] = identifier;
  device["sw_version"] = FIRMWARE_VERSION;


  // ---------------------------------------------------------
  // WiFi-Signal
  // ---------------------------------------------------------

  autoconfPayload["device"] = device.as<JsonObject>();
  autoconfPayload["availability_topic"] = MQTT_TOPIC_AVAILABILITY;
  autoconfPayload["state_topic"] = MQTT_TOPIC_STATE;
  autoconfPayload["name"] = "WiFi";
  autoconfPayload["value_template"] = "{{value_json.Wifi_RSSI}}";
  autoconfPayload["unique_id"] = identifier + String("_wifi");
  autoconfPayload["unit_of_measurement"] = "dBm";
  autoconfPayload["json_attributes_topic"] = MQTT_TOPIC_STATE;
  autoconfPayload["json_attributes_template"] =
    "{\"ssid\": \"{{value_json.Wifi_SSId}}\", \"ip\": \"{{value_json.IPAddress}}\"}";
  autoconfPayload["icon"] = "mdi:wifi";

  serializeJson(autoconfPayload, mqttPayload, sizeof(mqttPayload));
  mqttClient.publish(MQTT_TOPIC_AUTOCONF_WIFI_SENSOR, mqttPayload, true);

  autoconfPayload.clear();


  // ---------------------------------------------------------
  // Luftfeuchtigkeit
  // ---------------------------------------------------------

  autoconfPayload["device"] = device.as<JsonObject>();
  autoconfPayload["availability_topic"] = MQTT_TOPIC_AVAILABILITY;
  autoconfPayload["state_topic"] = MQTT_TOPIC_STATE;
  autoconfPayload["name"] = "Humidity";
  autoconfPayload["device_class"] = "humidity";
  autoconfPayload["unit_of_measurement"] = "%";
  autoconfPayload["value_template"] = "{{value_json.humidityCurrent}}";
  autoconfPayload["unique_id"] = identifier + String("_humidity");

  serializeJson(autoconfPayload, mqttPayload, sizeof(mqttPayload));
  mqttClient.publish(MQTT_TOPIC_AUTOCONF_HUMIDITY_SENSOR, mqttPayload, true);

  autoconfPayload.clear();


  // ---------------------------------------------------------
  // Lüfterstufe
  // ---------------------------------------------------------

  StaticJsonDocument<64> optionsDoc;
  JsonArray speedOptions = optionsDoc.to<JsonArray>();

  speedOptions.add("low");
  speedOptions.add("medium");
  speedOptions.add("high");

  autoconfPayload["device"] = device.as<JsonObject>();
  autoconfPayload["availability_topic"] = MQTT_TOPIC_AVAILABILITY;
  autoconfPayload["name"] = "Fan";
  autoconfPayload["unique_id"] = identifier + String("_fan");
  autoconfPayload["icon"] = "mdi:fan";

  autoconfPayload["state_topic"] = MQTT_TOPIC_STATE;
  autoconfPayload["command_topic"] = MQTT_TOPIC_COMMAND;
  autoconfPayload["options"] = speedOptions;
  autoconfPayload["value_template"] = "{{value_json.fanSpeed}}";
  autoconfPayload["command_template"] = "{\"fanSpeed\": \"{{value}}\"}";

  serializeJson(autoconfPayload, mqttPayload, sizeof(mqttPayload));
  mqttClient.publish(MQTT_TOPIC_AUTOCONF_FAN, mqttPayload, true);

  autoconfPayload.clear();


  // ---------------------------------------------------------
  // Entfeuchter
  // ---------------------------------------------------------

  autoconfPayload["device"] = device.as<JsonObject>();
  autoconfPayload["availability_topic"] = MQTT_TOPIC_AVAILABILITY;
  autoconfPayload["name"] = "Dehumidifier";
  autoconfPayload["unique_id"] = identifier + String("_dehumidifier");
  autoconfPayload["device_class"] = "dehumidifier";

  autoconfPayload["min_humidity"] = 35;
  autoconfPayload["max_humidity"] = 85;

  autoconfPayload["state_topic"] = MQTT_TOPIC_STATE;
  autoconfPayload["command_topic"] = MQTT_TOPIC_COMMAND;
  autoconfPayload["state_value_template"] =
    "{\"state\": \"{{value_json.state}}\"}";
  autoconfPayload["payload_on"] = "{\"state\": \"on\"}";
  autoconfPayload["payload_off"] = "{\"state\": \"off\"}";

  autoconfPayload["target_humidity_state_topic"] = MQTT_TOPIC_STATE;
  autoconfPayload["target_humidity_command_topic"] = MQTT_TOPIC_COMMAND;
  autoconfPayload["target_humidity_state_template"] =
    "{{value_json.humiditySetpoint | int}}";
  autoconfPayload["target_humidity_command_template"] =
    "{\"humiditySetpoint\": {{value | int}}}";

  StaticJsonDocument<64> modesDoc;
  JsonArray modes = modesDoc.to<JsonArray>();

  modes.add("setpoint");
  modes.add("continuous");
  modes.add("smart");
  modes.add("clothesDrying");

  autoconfPayload["modes"] = modes;
  autoconfPayload["mode_state_topic"] = MQTT_TOPIC_STATE;
  autoconfPayload["mode_command_topic"] = MQTT_TOPIC_COMMAND;
  autoconfPayload["mode_state_template"] = "{{value_json.mode}}";
  autoconfPayload["mode_command_template"] =
    "{\"mode\": \"{{value}}\"}";

  serializeJson(autoconfPayload, mqttPayload, sizeof(mqttPayload));
  mqttClient.publish(MQTT_TOPIC_AUTOCONF_HUMIDIFIER, mqttPayload, true);
}
