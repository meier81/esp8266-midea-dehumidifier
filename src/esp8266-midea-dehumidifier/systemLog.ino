// Fixed-size RAM ring; never write diagnostics to flash or appliance UART.
struct SystemLogEntry {
  uint32_t seconds;
  char message[76];
};
static SystemLogEntry systemLogEntries[50];
static uint8_t systemLogNext = 0, systemLogCount = 0;
uint32_t minimumFreeHeap = 0;
String systemResetReason;

void logEvent(const char* message) {
  SystemLogEntry &entry = systemLogEntries[systemLogNext];
  entry.seconds = uptimeSeconds();
  strlcpy(entry.message, message, sizeof(entry.message));
  systemLogNext = (systemLogNext + 1) % 50;
  if (systemLogCount < 50) ++systemLogCount;
}

void sampleHeap() {
  uint32_t freeHeap = ESP.getFreeHeap();
  if (!minimumFreeHeap || freeHeap < minimumFreeHeap) minimumFreeHeap = freeHeap;
}

void clearSystemLog() {
  systemLogNext = 0;
  systemLogCount = 0;
}

void sendSystemLog() {
  webServer.sendHeader("Cache-Control", "no-store");
  webServer.setContentLength(CONTENT_LENGTH_UNKNOWN);
  webServer.send(200, "text/plain; charset=utf-8", "");
  char line[112];
  for (uint8_t i = 0; i < systemLogCount; ++i) {
    const SystemLogEntry &entry = systemLogEntries[(systemLogNext + 50 - systemLogCount + i) % 50];
    snprintf(line, sizeof(line), "%02lu:%02lu:%02lu  %s\n", (unsigned long)(entry.seconds / 3600UL), (unsigned long)(entry.seconds / 60UL % 60UL), (unsigned long)(entry.seconds % 60UL), entry.message);
    webServer.sendContent(line);
  }
  webServer.sendContent("");
}

void monitorDiagnostics() {
  static bool wifi = false, mqtt = false, uart = false;
  static bool timerOn = false, timerOff = false, power = false, seen = false;
  static uint16_t onMinutes = 0, offMinutes = 0;
  bool w = WiFi.status() == WL_CONNECTED;
  bool m = mqttClient.connected();
  bool u = uartDeviceConnected();
  if (w != wifi) {
    if (w) {
      String message = String("INFO [WLAN] Verbunden: ") + WiFi.localIP().toString();
      logEvent(message.c_str());
    } else logEvent("WARN [WLAN] Verbindung verloren");
    wifi = w;
  }
  if (m != mqtt) {
    logEvent(m ? "INFO [MQTT] Verbunden" : "WARN [MQTT] Verbindung verloren");
    mqtt = m;
  }
  if (u != uart) {
    logEvent(u ? "INFO [UART] Gerät verbunden" : "WARN [UART] Kommunikation ausgefallen");
    uart = u;
  }
  if (u) {
    if (seen) {
      if (timerOn != timerOnActive || timerOff != timerOffActive ||
          timerOnMinutes > onMinutes || timerOffMinutes > offMinutes) {
        char message[76];
        snprintf(message, sizeof(message), "INFO [Timer] Ein: %u min, Aus: %u min", (unsigned)timerOnMinutes, (unsigned)timerOffMinutes);
        logEvent(message);
      }
      if (power != state.powerOn) logEvent(state.powerOn ? "INFO [Gerät] Eingeschaltet" : "INFO [Gerät] Ausgeschaltet");
    }
    seen = true;
    power = state.powerOn;
    timerOn = timerOnActive; timerOff = timerOffActive;
    onMinutes = timerOnMinutes; offMinutes = timerOffMinutes;
  } else seen = false;
  sampleHeap();
}
