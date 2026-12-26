// UART diagnostics (since boot). CRC is checked on status frames only.
unsigned long uartRxPackets = 0, uartTxPackets = 0;
unsigned long uartChecksumErrors = 0, uartCrcErrors = 0;
unsigned long uartLengthErrors = 0, uartTimeouts = 0;
unsigned long uartLastStatus = 0;
bool uartStatusSeen = false;
uint8_t uartMissedReplies = 0;
static bool uartPollPending = false;
static size_t uartRxLength = 0;
static unsigned long uartLastByte = 0;
static bool uartResetArmed = false;
static unsigned long uartResetAt = 0;

bool uartDeviceConnected() {
  return uartStatusSeen && uartMissedReplies < uart_missed_limit;
}

bool timerOnActive = false, timerOffActive = false;
uint16_t timerOnMinutes = 0, timerOffMinutes = 0;
static fanSpeed_t previousFan = medium;
static bool previousFanKnown = false;
static bool commandPending = false;
static unsigned long commandAt = 0;
const char* commandSource = "MQTT";
void checkCommandTimeout() {
  if (commandPending && millis() - commandAt >= 2000UL) {
    logEvent("ERROR [UART] Keine Steuerbefehl-Antwort innerhalb 2 s");
    commandPending = false;
  }
}
bool deviceCommandBusy() { return commandPending && millis() - commandAt < 2000UL; }
float temperatureCurrent = 0;
bool defrosting = false;
byte tankWaterLevelRaw = 0;

const char* errorDisplay(byte code) {
  switch (code) {
    case 0: return "";
    case 37: return "Eb";
    case 38: return "P2";
    default: return "";
  }
}
const char* errorText(byte code) {
  switch (code) {
    case 0: return "Kein Fehler";
    case 37: return "Wasserbehälter fehlt oder sitzt nicht richtig (modellabhängig)";
    case 38: return "Wasserbehälter voll oder fehlt";
    default: return "Unbekannter Fehlercode";
  }
}

// Ten frames per direction, fixed memory, no heap allocations on UART RX.
static byte uartHistory[2][10][255];
static byte uartHistoryLength[2][10];
static unsigned long uartHistoryTime[2][10];
static byte uartHistoryNext[2];

void recordUartFrame(bool tx, const byte* data, size_t len) {
  byte d = tx ? 1 : 0;
  byte i = uartHistoryNext[d];
  if (len > 255) len = 255;
  memcpy(uartHistory[d][i], data, len);
  uartHistoryLength[d][i] = len;
  uartHistoryTime[d][i] = uptimeSeconds();
  uartHistoryNext[d] = (i + 1) % 10;
}

String uartHistoryText(bool tx) {
  byte d = tx ? 1 : 0;
  String out;
  out.reserve(8000);
  const char hex[] = "0123456789ABCDEF";
  for (byte j = 0; j < 10; ++j) {
    byte i = (uartHistoryNext[d] + 9 - j) % 10;
    if (!uartHistoryLength[d][i]) continue;
    out += String(uartHistoryTime[d][i]);
    out += F(" s: ");
    for (unsigned int k = 0; k < uartHistoryLength[d][i]; ++k) {
      byte v = uartHistory[d][i][k];
      out += hex[v >> 4];
      out += hex[v & 15];
      out += ' ';
    }
    out += '\n';
  }
  return out;
}

byte networkStatus[20];
byte currentHeader[10];
byte getStatusCommand[21] = {
  0x41, 0x81, 0x00, 0xff, 0x03, 0xff,
  0x00, 0x02, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x03
};
byte setStatusCommand[25];

void parseState() {
  dehumMode_t incomingMode = (dehumMode_t)(serialRxBuf[12] & 0x0f);
  fanSpeed_t incomingFan = (fanSpeed_t)(serialRxBuf[13] & 0x7f);
  if (incomingMode != clothesDrying && (incomingFan == low || incomingFan == medium || incomingFan == high)) {
    previousFan = incomingFan;
    previousFanKnown = true;
  }
  timerOnActive = (serialRxBuf[14] & 0x80) != 0;
  timerOffActive = (serialRxBuf[15] & 0x80) != 0;
  timerOnMinutes = timerOnActive ? ((serialRxBuf[14] & 0x7f) + 1) * 15 : 0;
  timerOffMinutes = timerOffActive ? ((serialRxBuf[15] & 0x7f) + 1) * 15 : 0;
  state.powerOn = (serialRxBuf[11] & 0x01) != 0;
  state.mode = (dehumMode_t)(serialRxBuf[12] & 0x0f);
  state.fanSpeed = (fanSpeed_t)(serialRxBuf[13] & 0x7f);

  state.humiditySetpoint = serialRxBuf[17] >= 100 ? 99 : serialRxBuf[17];
  state.currentHumidity = serialRxBuf[26];
  state.errorCode = serialRxBuf[31];
  float base = (int(serialRxBuf[27]) - 50) / 2.0f;
  if (base < -19.0f) base = -20.0f;
  if (base > 50.0f) base = 50.0f;
  float fraction = (serialRxBuf[28] & 0x0F) * 0.1f;
  temperatureCurrent = base >= 0 ? base + fraction : base - fraction;
  defrosting = (serialRxBuf[20] & 0x80) != 0;
  tankWaterLevelRaw = serialRxBuf[20] & 0x7F;

  clearRxBuf();
}

void clearRxBuf() {
  //Clear everything for the next message
  memset(serialRxBuf, 0, sizeof(serialRxBuf));
}
void clearTxBuf() {
  //Clear everything for the next message
  memset(serialTxBuf, 0, sizeof(serialTxBuf));
}

// Process one complete binary frame. Never interpret a partial frame.
void processUartFrame(size_t len) {
  recordUartFrame(false, serialRxBuf, len);
  byte sum = 0;
  for (size_t i = 1; i < len; ++i) sum += serialRxBuf[i];
  if (sum != 0) {
    ++uartChecksumErrors; logEvent("WARN [UART] Prüfsummenfehler");
    uartResetArmed = false;
    return;
  }
  ++uartRxPackets;

  if (serialRxBuf[2] != 0xA1) {
    uartResetArmed = false;
    return;
  }

  if (len >= 12 && serialRxBuf[10] == 0xC8) {
    uartResetArmed = false;
    // Error code at byte 31 must precede CRC and checksum.
    if (len < 34) {
      ++uartLengthErrors; logEvent("WARN [UART] Ungültige Paketlänge");
      return;
    }
    if (crc8(serialRxBuf + 10, len - 12) != serialRxBuf[len - 2]) {
      ++uartCrcErrors; logEvent("WARN [UART] CRC-Fehler");
      return;
    }
    uartLastStatus = millis();
    uartStatusSeen = true;
    uartMissedReplies = 0;
    if (serialRxBuf[9] == 0x03) uartPollPending = false;
    bool confirmation = serialRxBuf[9] == 0x02;
    parseState();
    if (confirmation && commandPending) {
      logEvent("INFO [UART] Steuerbefehl-Antwort empfangen");
      commandPending = false;
    }
    return;
  }

  // Preserve the legacy two-frame reset signature, but only on valid frames.
  bool reset = uartResetArmed && millis() - uartResetAt < 1000UL &&
      len == 31 && serialRxBuf[9] == 0x64 &&
      serialRxBuf[8] == 0x03 && serialRxBuf[11] == 0x01 &&
      serialRxBuf[15] == 0x01;
  uartResetArmed = len == 50 && serialRxBuf[10] == 0x00;
  if (uartResetArmed) uartResetAt = millis();
  if (reset) {
    resetWifiSettingsAndReboot();
    return;
  }

  if (serialRxBuf[9] == 0x63 || (len >= 12 && serialRxBuf[10] == 0x63)) {
    updateAndSendNetworkStatus(isMqttConnected());
  }
}

void handleUart() {
  checkCommandTimeout();
  // At 9600 baud a maximum-size frame takes about 267 ms on the wire.
  // Timeout applies to inactivity, not total frame duration.
  if (uartRxLength && !Serial.available() && millis() - uartLastByte > 350UL) {
    uartRxLength = 0;
    uartResetArmed = false;
    ++uartTimeouts; logEvent("WARN [UART] Empfangs-Timeout");
  }
  // Limit work per loop so MQTT, OTA and HTTP remain responsive.
  for (unsigned int count = 0; count < 256 && Serial.available(); ++count) {
    int value = Serial.read();
    if (value < 0) break;
    byte incoming = (byte)value;
    if (uartRxLength == 0 && incoming != 0xAA) continue;
    serialRxBuf[uartRxLength++] = incoming;
    uartLastByte = millis();

    if (uartRxLength == 2) {
      size_t expected = (size_t)serialRxBuf[1] + 1;
      if (expected < 11 || expected > sizeof(serialRxBuf)) {
        ++uartLengthErrors; logEvent("WARN [UART] Ungültige Paketlänge");
        uartResetArmed = false;
        uartRxLength = incoming == 0xAA ? 1 : 0;
        if (uartRxLength) serialRxBuf[0] = 0xAA;
        continue;
      }
    }
    if (uartRxLength >= 2 && uartRxLength == (size_t)serialRxBuf[1] + 1) {
      size_t frameLength = uartRxLength;
      uartRxLength = 0;
      processUartFrame(frameLength);
    }
  }
}

void writeHeader(byte msgType, byte agreementVersion, byte packetLength) {
  currentHeader[0] = 0xAA; //Sync Header
  currentHeader[1] = 10 + packetLength + 1;
  currentHeader[2] = 0xA1; //ApplianceType
  currentHeader[3] = 0x00; //Frame sync check (not used)
  currentHeader[4] = 0x00; //Reserved
  currentHeader[5] = 0x00; //Reserved
  currentHeader[6] = 0x00; //MsgId
  currentHeader[7] = 0x00; //ProtocolVersion
  currentHeader[8] = agreementVersion;
  currentHeader[9] = msgType;
}

int handleStateUpdateRequest(String requestedState, String mode, String fanSpeed, byte humiditySetpoint) {
  checkCommandTimeout();
  if (!uartDeviceConnected()) return 503;
  if (commandPending && millis() - commandAt < 2000UL) return 409;
  commandPending = false;
  dehumidifierState_t newState;

  newState.powerOn = state.powerOn;
  newState.mode = state.mode;
  newState.fanSpeed = state.fanSpeed;
  newState.humiditySetpoint = state.humiditySetpoint;

  if (requestedState == "on") {
    newState.powerOn = true;
  } else if (requestedState == "off") {
    newState.powerOn = false;
  }

  if (mode == "setpoint") {
    newState.mode = (dehumMode_t)setpoint;
  } else if (mode == "continuous") {
    newState.mode = (dehumMode_t)continuous;
  } else if (mode == "smart") {
    newState.mode = (dehumMode_t)smart;
  } else if (mode == "clothesDrying") {
    newState.mode = (dehumMode_t)clothesDrying;
  }

  if (state.mode == clothesDrying && newState.mode != clothesDrying && previousFanKnown) newState.fanSpeed = previousFan;
  if (fanSpeed == "low") {
    newState.fanSpeed = (fanSpeed_t)low;
  } else if (fanSpeed == "medium") {
    newState.fanSpeed = (fanSpeed_t)medium;
  } else if (fanSpeed == "high") {
    newState.fanSpeed = (fanSpeed_t)high;
  }

  if (humiditySetpoint && humiditySetpoint >= 35 && humiditySetpoint <= 85 && humiditySetpoint % 5 == 0) {
    newState.humiditySetpoint = humiditySetpoint;
  }

  if ( //Only send if we have updates
    newState.powerOn != state.powerOn ||
    newState.mode != state.mode ||
    newState.fanSpeed != state.fanSpeed ||
    newState.humiditySetpoint != state.humiditySetpoint
  ) {
    updateSetStatus(
      newState.powerOn,
      newState.mode,
      newState.fanSpeed,
      newState.humiditySetpoint
    );
    sendSetStatus();
    char msg[76];
    if (newState.powerOn != state.powerOn) { snprintf(msg,sizeof(msg),"INFO [%s] Betriebszustand: %s",commandSource,newState.powerOn?"Ein":"Aus"); logEvent(msg); }
    if (newState.mode != state.mode) { snprintf(msg,sizeof(msg),"INFO [%s] Modus: %s",commandSource,newState.mode==setpoint?"Sollwert":newState.mode==continuous?"Dauerbetrieb":newState.mode==smart?"Automatik":"Wäschetrocknung"); logEvent(msg); }
    if (newState.fanSpeed != state.fanSpeed) { snprintf(msg,sizeof(msg),"INFO [%s] Lüfter: %s",commandSource,newState.fanSpeed==low?"Niedrig":newState.fanSpeed==medium?"Mittel":"Hoch"); logEvent(msg); }
    if (newState.humiditySetpoint != state.humiditySetpoint) { snprintf(msg,sizeof(msg),"INFO [%s] Soll-Feuchte: %u %%",commandSource,(unsigned)newState.humiditySetpoint); logEvent(msg); }

    commandPending = true;
    commandAt = millis();
    return 202;
  }
  return 200;
}

// Experimental V1 timer write: explicit apply bit, zero disables timer.
// Do not rewrite an independently active opposite timer until verified on hardware.
int handleTimerUpdateRequest(bool onTimer, int minutes) {
  checkCommandTimeout();
  if (minutes != 0 && (minutes < 30 || minutes > 1440 || minutes % 30 != 0)) return 400;
  if (!uartDeviceConnected()) return 503;
  if (deviceCommandBusy()) return 409;
  if (minutes == 0 && !(onTimer ? timerOnActive : timerOffActive)) return 200;
  if (minutes != 0 && onTimer == state.powerOn) return 422;
  if (onTimer ? timerOffActive : timerOnActive) return 409;
  updateSetStatus(state.powerOn, state.mode, state.fanSpeed, state.humiditySetpoint);
  setStatusCommand[3] |= 0x80;
  setStatusCommand[onTimer ? 4 : 5] = minutes == 0 ? 0 : (byte)(0x80 | (minutes / 15 - 1));
  sendSetStatus();
  char msg[76];
  snprintf(msg,sizeof(msg),"INFO [%s] %s-Timer %s: %d min",commandSource,onTimer?"Ein":"Aus",minutes==0?"deaktivieren":(onTimer?timerOnActive:timerOffActive)?"ändern":"starten",minutes);
  logEvent(msg);
  commandPending = true;
  commandAt = millis();
  return 202;
}

void sendSetStatus() {
  sendMessage(0x02, 0x03, 25, setStatusCommand);
}

void updateSetStatus(boolean powerOn, dehumMode_t dehumMode, fanSpeed_t fanSpeed, byte humiditySetpoint) {
  memset(setStatusCommand, 0, sizeof(setStatusCommand));

  setStatusCommand[0] = 0x48; //Magic
  setStatusCommand[1] = powerOn ? 0x01 : 0x00;
  setStatusCommand[2] = (byte)(dehumMode & 0x0f);
  setStatusCommand[3] = (byte)fanSpeed;
  setStatusCommand[7] = humiditySetpoint;
}

void updateAndSendNetworkStatus(boolean isConnected) {
  updateNetworkStatus(isConnected);
  sendMessage(0x0D, 0x03, 20, networkStatus);
}

void getStatus() {
  if (uartPollPending) {
    if (uartMissedReplies < 255) ++uartMissedReplies;
    char msg[76];
    snprintf(msg,sizeof(msg),"WARN [UART] Statusantwort fehlt (%u in Folge)",(unsigned)uartMissedReplies);
    logEvent(msg);
  }
  uartPollPending = true;
  statusPollPreviousMillis = millis();
  sendMessage(0x03, 0x03, 21, getStatusCommand);
}

void updateNetworkStatus(boolean isConnected) {
  memset(networkStatus, 0, sizeof(networkStatus));

  // Byte 0: Module type:
  // - 0x00 RF module
  // - 0x01 WiFi module
  networkStatus[0] = 0x01;

  // Byte 1: WiFi module working mode:
  // - 0x01 Client mode
  // - 0x02 Configuration mode
  // - 0x03 AP mode
  networkStatus[1] = 0x01;

  // Byte 2: WiFi signal strength
  // - 0x00 No signal
  // - 0x01 Weak
  // - 0x02 Low
  // - 0x03 Medium
  // - 0x04 Strong
  // - 0xFF WiFi is not supported
  networkStatus[2] = 0x04;

  // Byte 3-6: IPv4 address of client in reverse order
  networkStatus[3] = 1;
  networkStatus[4] = 0;
  networkStatus[5] = 0;
  networkStatus[6] = 127;

  // Byte 7: RF Signal strength
  // - 0x00, no signal
  // - 0x01, weak
  // - 0x02, low
  // - 0x03, medium
  // - 0x04, strong
  // - 0xFF, RF is not supported
  networkStatus[7] = 0xff;

  // Byte 8: Router status
  // - 0x00, wireless router is connected
  // - 0x01, wireless router not connected
  // - 0x02, connecting to a wireless router
  // - 0x03, password verification error
  // - 0x04, no wireless router found
  // - 0x05, IP cannot be obtained
  // - 0x06, wireless unstable
  // - 0xFF, WI-FI failure
  networkStatus[8] = isConnected ? 0x00 : 0x01;

  // Byte 9: Cloud service connection status:
  // - 0x00, connected to the cloud service center
  // - 0x01, not connected to the cloud service center
  // - 0x02, unstable internet connection
  // - 0x03, domain name resolution error
  // - 0x04, cloud service connection refused
  // - 0x05, cloud service maintenance
  // - 0xFF, cloud service failure
  networkStatus[9] = isConnected ? 0x00 : 0x01;

  // Byte 10: Direct LAN connection status
  // - 0x00: No connection/connection has been disconnected
  // - 0x01: connected/connected with mobile terminal
  networkStatus[10] = 0x00;

  // Byte 11 Number of TCP connections between the module and the mobile terminal
  networkStatus[11] = 0x00;

  // Byte 12 - 19 Reserved
}

void sendMessage(byte msgType, byte agreementVersion, byte payloadLength, byte *payload) {
  clearTxBuf();

  writeHeader(msgType, agreementVersion, payloadLength);
  memcpy(serialTxBuf, currentHeader, 10);
  memcpy(serialTxBuf + 10, payload, payloadLength);
  serialTxBuf[10 + payloadLength] = crc8(serialTxBuf + 10, payloadLength);
  serialTxBuf[10 + payloadLength + 1] = checksum(serialTxBuf, 10 + payloadLength + 1);

  Serial.write(serialTxBuf, 10 + payloadLength + 2);
  recordUartFrame(true, serialTxBuf, 10 + payloadLength + 2);
  ++uartTxPackets;
}
