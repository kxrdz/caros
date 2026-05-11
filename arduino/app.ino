/*!
 * @file  receiveCheck.ino
 * @brief  CAN-BUS Shield, receive data with check mode
 * @n  send data coming to fast, such as less than 10ms, you can use this way
 * @copyright  Copyright (c) 2010 DFRobot Co.Ltd (http://www.dfrobot.com)
 * @license  The MIT License (MIT)
 * @author  Arduinolibrary
 * @maintainer  [qsjhyy](yihuan.huang@dfrobot.com)
 * @version  V1.0
 * @date  2022-05-25
 * @url  https://github.com/DFRobot/DFRobot_MCP2515

 * This code is for Arduino R4 Wifi with seeed studio CAN-Bus shield v2. it sends, receives CAN msgs and stores them on an SD card if available.
 */
#include "DFRobot_MCP2515.h"
#include <SPI.h>
#include <SD.h>
#include <DS3231M.h>
#include <Arduino.h>

#include "WiFiS3.h"
#include "arduino_secrets.h"
#include "html.h"
#include <WiFiUdp.h>

#include "timeHelper.hpp"

#define SEND_INTERVAL_MILLISECOND 1000
#define LOG_INTERVAL_MILLISECOND 250
unsigned long timeSinceLastSend = 0;
unsigned int currentFrame = 0;

//BufferValue for CAN DATA:
unsigned char currentSpeed[2];
unsigned char allSpeed[500];
uint16_t speedIndex = 0;
unsigned char currentCurrent[2];
unsigned char allCurrent[500];
unsigned char currentVoltage[2];
unsigned char allVoltage[500];
uint16_t currentIndex = 0;
unsigned char currentBatteryTemperature[2];
unsigned char allBatteryTemperature[5];
uint8_t batteryTemperatureIndex = 0;
unsigned char currentBatteryCharge[2];
unsigned char allBatteryCharge[500];
uint16_t batteryChargeIndex = 0;
uint8_t currentRecuperation = 0;
unsigned char allRecuperation[250];
uint8_t recuperationIndex = 0;
uint8_t currentMotorTemperature = 0;
unsigned char allMotorTemperature[250];
uint8_t motorTemperatureIndex = 0;

//Buffer for sprintf
char sprintfBuffer[64];
char filePath[64];

//SD card buffer
unsigned int sdBufferlength = 1500;
unsigned char sdBuffer[1500];

// Global Clock
DS3231M_Class RTC;

// Global Variable for SD writing
char fileName[11];   //example 211029           ---> 21:10:29 Uhr 10 bytes for name and one for '\0'
char folderName[9];  //example 20251029             ---> 29th of october 2025. 8 bytes for the name and one for '\0'
char fullPath[20];   //example 20251029/211029  ---> 10 + 1 ('/') + 8 + 1 ('\0') = 20 bytes

// Global variable for frame counting
unsigned long lastCanReadTime = 0;

// CS (Chip select) pins are used for internal functionality. should not be used in code or for other signals
const uint8_t SPI_CS_PIN = 9;
DFRobot_MCP2515 CAN(SPI_CS_PIN);  // Set CS pin
const uint8_t SD_CS_PIN = 4;

// POTTI pins
const uint8_t POTTI_OUT_PIN = 8;
const uint8_t POTTI_IN_PIN = A0;

// vars for Interrupt:
const uint8_t SQW_INTERRUPT_PIN = 2;
const uint16_t WRITE_INTERVAL_SEC = 60;
volatile uint8_t tickCount = 0;  //240 ticks in total becaues the fastest value of speed being recorded every 250ms so 1 min = 240 "ticks"
volatile uint16_t edgeCount = 0;
volatile bool readCANNow = false;

// variables for WIFI
char ssid[] = SECRET_SSID;
char pass[] = SECRET_PASS;
WiFiServer server(80);
WiFiUDP udp;
String targetIP = "192.168.4.2";
IPAddress targetAddr;

//Calculation constant factors
const float SPEED_FACTOR = 0.00390625;
const float BATTERY_TEMPERATURE_FACTOR = 0.03125;
const int BATTERY_TEMPERATURE_OFFSET = -273;
const float SOC_FACTOR = 0.0015625;
const int MOTOR_TEMPERATUR_OFFSET = -40;
const float DISCHARGE_FACTOR = 0.05;

void on32kSQW() {
  uint16_t c = edgeCount + 1;
  if (c >= 8192) {  // 250ms ~ 32/4=8
    c = 0;
    readCANNow = true;
    tickCount = (tickCount + 1) % 240;
  }
  edgeCount = c;
}

String makeJsonFilename(String filename) {
  int dotIndex = filename.lastIndexOf('.');
  if (dotIndex < 0) {
    return filename + ".json";
  }
  return filename.substring(0, dotIndex) + ".json";
}

void convertByteBufferToJsonUDP(const uint8_t *data, size_t len) {
  if (!targetAddr.fromString(targetIP)) {
    Serial.println("[UDP] ungültige IP: " + targetIP.length());
    return;
  }

  Serial.println(F("=== convertByteBufferToJsonUDP START ==="));

  if (data == nullptr || len == 0) {
    Serial.println(F("[ERROR] data == null or len == 0"));
    udp.beginPacket(targetAddr, 9870);
    udp.print("{\"error\":\"empty_or_null_input\"}");
    udp.endPacket();
    return;
  }

  const uint16_t frameIntervalMs = 250;
  uint32_t timeMs = 0;
  size_t pos = 0;
  uint32_t frameIndex = 0;

  String lastTimestamp = "null";
  uint16_t lastCurrent = 0;
  uint16_t lastSpeed = 0;
  uint8_t lastReku = 0;
  uint16_t lastT_Bat = 0;  // 16-Bit aus zwei Bytes
  uint8_t lastT_Mot = 0;
  uint8_t lastBatt = 0;

  auto available = [&]() {
    return len - pos;
  };
  auto readByte = [&]() -> uint8_t {
    return pos < len ? data[pos++] : 0;
  };
  auto readBytes = [&](char *buf, size_t n) {
    for (size_t i = 0; i < n; i++) buf[i] = (pos < len) ? static_cast<char>(data[pos++]) : 0;
  };

  while (available() > 0) {

    // Timestamp alle 60s (6 ASCII-Bytes HHMMSS)
    if (timeMs % 60000 == 0 && available() >= 6) {
      char tsBuf[7];
      readBytes(tsBuf, 6);
      tsBuf[6] = 0;

      char iso[30];
      snprintf(iso, sizeof(iso),
               "1970-01-01T%02d:%02d:%02dZ",
               (timeMs / 3600000) % 24,  // Stunden
               (timeMs / 60000) % 60,    // Minuten
               (timeMs / 1000) % 60);    // Sekunden
      lastTimestamp = String(iso);
    }

    if (available() < 5) break;

    // Current LOW/HIGH
    uint8_t lo = readByte();
    uint8_t hi = readByte();
    lastCurrent = ((uint16_t)hi << 8) | lo;

    // Speed LOW/HIGH
    lo = readByte();
    hi = readByte();
    lastSpeed = ((uint16_t)hi << 8) | lo;

    // Reku
    lastReku = readByte();

    // Quarter-Daten alle 15s (3 Bytes: T_Bat high+low, T_Mot, Batt)
    if (timeMs % 15000 == 0 && available() >= 4) {
      uint8_t batLo = readByte();
      uint8_t batHi = readByte();
      lastT_Bat = ((uint16_t)batHi << 8) | batLo;

      lastT_Mot = readByte();
      lastBatt = readByte();
    }

    // JSON Frame senden
    udp.beginPacket(targetAddr, 9870);
    udp.print("{");
    udp.print("\"timeMs\":");
    udp.print(timeMs);
    udp.print(",\"Timestamp\":\"");
    udp.print(lastTimestamp);
    udp.print("\"");
    udp.print(",\"Current\":");
    udp.print(lastCurrent);
    udp.print(",\"Speed\":");
    udp.print(lastSpeed);
    udp.print(",\"Reku\":");
    udp.print(lastReku);
    udp.print(",\"T_Bat\":");
    udp.print(lastT_Bat);
    udp.print(",\"T_Mot\":");
    udp.print(lastT_Mot);
    udp.print(",\"Batt\":");
    udp.print(lastBatt);
    udp.print("}");
    udp.endPacket();

    timeMs += frameIntervalMs;
    frameIndex++;
  }

  Serial.println(F("=== convertByteBufferToJsonUDP END ==="));
}

void sendCurrentDataUDP() {
  if (!targetAddr.fromString(targetIP)) {
    return;
  }

  const uint16_t currentVal = (uint16_t(currentCurrent[1]) << 8) | uint16_t(currentCurrent[0]);
  const uint16_t speedVal   = (uint16_t(currentSpeed[1])   << 8) | uint16_t(currentSpeed[0]);

  const uint16_t tBatVal = (uint16_t(currentBatteryTemperature[1]) << 8) | uint16_t(currentBatteryTemperature[0]);
  const uint16_t battVal = (uint16_t(currentBatteryCharge[1])      << 8) | uint16_t(currentBatteryCharge[0]);
  const uint8_t  tMotVal = uint8_t(currentMotorTemperature);
  const uint8_t  rekuVal = uint8_t(currentRecuperation);

  udp.beginPacket(targetAddr, 9870);
  udp.print('{');
  udp.print(F("\"Current\":")); udp.print(currentVal);
  udp.print(F(",\"Speed\":"));  udp.print(speedVal);
  udp.print(F(",\"Reku\":"));   udp.print(rekuVal);
  udp.print(F(",\"T_Bat\":"));  udp.print(tBatVal);
  udp.print(F(",\"T_Mot\":"));  udp.print(tMotVal);
  udp.print(F(",\"Batt\":"));   udp.print(battVal);
  udp.print('}');
  udp.endPacket();
}


void convertFileToJson(WiFiClient &client, String filename) {
  File f = SD.open(filename, FILE_READ);
  if (!f) {
    client.println("{\"error\":\"file_not_found\"}");
    return;
  }

  client.println("HTTP/1.1 200 OK");
  client.println("Content-Type: application/json");

  int dot = filename.lastIndexOf('.');
  String outName = (dot >= 0 ? filename.substring(0, dot) : filename) + ".json";
  client.print("Content-Disposition: attachment; filename=\"");
  client.print(outName);
  client.println("\"");
  client.println("Connection: close");
  client.println();

  client.print("[");

  const uint16_t frameIntervalMs = 250;
  uint32_t timeMs = 0;
  bool firstFrame = true;

  String lastTimestamp = "null";
  uint16_t lastCurrent = 0;
  uint16_t lastSpeed = 0;
  uint8_t lastReku = 0;
  uint8_t lastT_Bat0 = 0;
  uint8_t lastT_Bat1 = 0;
  uint8_t lastT_Mot = 0;
  uint8_t lastBatt = 0;

  while (f.available()) {

    // ===== TIMESTAMP (alle 60s, 6 ASCII-Bytes HHMMSS) =====
    if (timeMs % 60000 == 0 && f.available() >= 6) {
      char tsBuf[7];
      f.readBytes(tsBuf, 6);
      tsBuf[6] = 0;

      char iso[30];
      snprintf(iso, sizeof(iso),
               "1970-01-01T%.2s:%.2s:%.2sZ",
               tsBuf, tsBuf + 2, tsBuf + 4);

      lastTimestamp = String(iso);
    }

    // ===== CURRENT (LOW, HIGH) =====
    if (f.available() >= 2) {
      uint8_t lo = f.read();
      uint8_t hi = f.read();
      lastCurrent = ((uint16_t)hi << 8) | lo;
    } else break;

    // ===== SPEED (LOW, HIGH) =====
    if (f.available() >= 2) {
      uint8_t lo = f.read();
      uint8_t hi = f.read();
      lastSpeed = ((uint16_t)hi << 8) | lo;
    } else break;

    // ===== REKUPERATION (1 Byte) =====
    if (f.available() >= 1) lastReku = f.read();
    else break;

    // ===== QUARTER-DATEN (alle 15s, 4 Bytes) =====
    if (timeMs % 15000 == 0 && f.available() >= 4) {
      lastT_Bat0 = f.read();
      lastT_Bat1 = f.read();
      lastT_Mot = f.read();
      lastBatt = f.read();
    }

    // ===== JSON AUSGABE =====
    if (!firstFrame) client.print(",");
    firstFrame = false;

    client.print("{");
    client.print("\"timeMs\":");
    client.print(timeMs);
    client.print(",\"Timestamp\":\"");
    client.print(lastTimestamp);
    client.print("\"");
    client.print(",\"Current\":");
    client.print(lastCurrent);
    client.print(",\"Speed\":");
    client.print(lastSpeed);
    client.print(",\"Reku\":");
    client.print(lastReku);
    client.print(",\"T_Bat\":");
    client.print(((uint16_t)lastT_Bat1 << 8) | lastT_Bat0);
    client.print(",\"T_Mot\":");
    client.print(lastT_Mot);
    client.print(",\"Batt\":");
    client.print(lastBatt);
    client.print("}");

    timeMs += frameIntervalMs;
  }

  client.print("]");
  f.close();
}

String getSDFilesHTML() {
  String html = "";
  File root = SD.open("/");
  if (!root) return "<p>SD Fehler!</p>";

  File entry = root.openNextFile();
  while (entry) {
    if (!entry.isDirectory()) {
      String fname = entry.name();

      // "_" Dateien ausblenden
      if (!fname.startsWith("_")) {

        html += "<div class='file-btn' ";
        html += "data-name='" + fname + "' ";
        html += "data-size='" + String(entry.size()) + "' ";
        html += "onclick=\"sendFile('" + fname + "')\">";

        html += fname;
        html += "<br><span style='font-size:12px;color:#6b7280'>";
        html += String(entry.size() / 1024.0, 1) + " KB</span>";
        html += "</div>";
      }
    }
    entry = root.openNextFile();
  }

  return html;
}

void sendHTML(WiFiClient &client) {
  String page = MAIN_page;
  page.replace("__FILES__", getSDFilesHTML());

  client.println("HTTP/1.1 200 OK");
  client.println("Content-Type: text/html");
  client.println("Connection: close");
  client.println();
  client.print(page);
}


String readFullRequest(WiFiClient &client, unsigned long timeoutMs = 2000) {
  String req;
  unsigned long start = millis();
  while (client.connected() && (millis() - start) < timeoutMs) {
    while (client.available()) {
      char c = client.read();
      req += c;
      start = millis();
    }
    delay(0);
  }
  return req;
}

String getRequestLine(const String &req) {
  int idx = req.indexOf("\r\n");
  if (idx < 0) return req;
  return req.substring(0, idx);
}

String extractBody(const String &req) {
  int idx = req.indexOf("\r\n\r\n");
  if (idx < 0) return "";
  return req.substring(idx + 4);
}

String urlDecode(const String &s) {
  String out = "";
  char temp[3] = { 0, 0, 0 };
  for (unsigned int i = 0; i < s.length(); i++) {
    char c = s.charAt(i);
    if (c == '+') {
      out += ' ';
    } else if (c == '%' && i + 2 < s.length()) {
      temp[0] = s.charAt(i + 1);
      temp[1] = s.charAt(i + 2);
      char val = (char)strtol(temp, NULL, 16);
      out += val;
      i += 2;
    } else {
      out += c;
    }
  }
  return out;
}

void setTime(DS3231M_Class &RTC, int year, int month, int day, int hour, int min, int sec) {
  return;
};

String parseFilenameFromQuery(const String &line) {
  int q = line.indexOf('?');
  if (q < 0) return "";
  int fpos = line.indexOf("file=", q);
  if (fpos < 0) return "";
  String file = line.substring(fpos + 5);
  int sp = file.indexOf(' ');
  if (sp >= 0) file = file.substring(0, sp);
  return urlDecode(file);
}

String parseFormValue(const String &body, const char *key) {
  String search = String(key) + "=";
  int pos = body.indexOf(search);
  if (pos < 0) return "";
  String val = body.substring(pos + search.length());
  int amp = val.indexOf('&');
  if (amp >= 0) val = val.substring(0, amp);
  return urlDecode(val);
}

void setup() {
  delay(1000);
  Serial.begin(115200);
  Serial.println("SERIAL STARTED");

  while (CAN.begin(CAN_500KBPS)) {  // init can bus : baudrate = 500k
    Serial.println("[ERRO] DFROBOT's CAN BUS Shield init fail");
    Serial.println("[ERRO] Please Init CAN BUS Shield again");
    delay(3000);
  }
  CAN.initMask(MCP2515_RXM0, 1, 0x1FFFFFFF);  // Full mask for extended
  Serial.println("[INFO] DFROBOT's CAN BUS Shield init ok!\n");

  while (!RTC.begin()) {  // Initialize RTC communications
    Serial.println(F("Unable to find DS3231M. Checking again in 3s."));
    delay(3000);
  }
  Serial.println("[INFO] DS3231M Clock found.");

  // BEGIN SD SETUP
  pinMode(10, OUTPUT);  //Hardware SS (Slave Select) pin must be output for SD lib to work
  pinMode(POTTI_OUT_PIN, OUTPUT);
  digitalWrite(POTTI_OUT_PIN, HIGH);

  while (!SD.begin(SD_CS_PIN)) {
    Serial.println("[WARN] SD card not available!");
    delay(3000);
  }
  Serial.println("[INFO] SD card found.");
  DateTime now = RTC.now();
  sprintf(fileName, "%02d%02d%02d", now.hour(), now.minute(), now.second());
  sprintf(folderName, "%04d%02d%02d", now.year(), now.month(), now.day());
  strcpy(fullPath, folderName);
  strcat(fullPath, "/");
  strcat(fullPath, fileName);

  Serial.print("[INFO] checking for directory: ");
  Serial.println(folderName);
  if (!SD.exists(folderName)) {
    if (SD.mkdir(folderName)) {
      Serial.print("[INFO] Created directory: ");
      Serial.println(folderName);
    } else {
      Serial.print("[ERRO] Failed to create directory: ");
      Serial.println(folderName);
    }
  } else {
    Serial.print("[INFO] Directory ");
    Serial.print(folderName);
    Serial.println(" already exists.");
  }

  Serial.print("[INFO] checking for file: ");
  Serial.println(fullPath);
  if (!SD.exists(fullPath)) {
    File file = SD.open(fullPath, FILE_WRITE);
    if (file) {
      Serial.print("[INFO] Created file: ");
      Serial.println(fullPath);
    } else {
      Serial.print("[ERRO] Failed to create file: ");
      Serial.println(fullPath);
    }
    file.close();
  } else {
    Serial.print("[INFO] File ");
    Serial.print(fullPath);
    Serial.println(" already exists.");
  }
  //Start Webserver
  Serial.println("Starte Access Point...");

  if (WiFi.beginAP(ssid, pass) != WL_AP_LISTENING) {
    Serial.println("Fehler beim Starten!");
    while (true)
      ;
  }
  if (!targetAddr.fromString(targetIP)) {
    Serial.println("[UDP] ungültige IP: " + targetIP.length());
    return;
  }
  delay(1500);
  server.begin();
  udp.begin(5006);
  Serial.println("AP läuft!");
  Serial.print("SSID: ");
  Serial.println(ssid);
  Serial.print("IP: ");
  Serial.println(WiFi.localIP());

  unsigned char tempBuff[8] = { 0, 55, 0, 0, 0, 0, 0, 0 };
  CAN.sendMsgBuf(0x02F0A202, 1, 8, tempBuff);
}

void loop() {
  unsigned char len = 0;
  unsigned char sendBuf[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
  unsigned char buf[8];
  unsigned char msgToSendBuffer[8] = { 'S', 'h', 'i', 'e', 'l', 'd', ':', 'D' };
  uint8_t lastSpeed = 0;
  while (CAN_MSGAVAIL == CAN.checkReceive())  // Drain chip buffer since pi sends 4msg at a time
  {
    CAN.readMsgBuf(&len, buf);  // read data,  len: data length, buf: data buf
    uint32_t msgID = CAN.getCanId();
    for (int i = 0; i < 8; i++) {
      sendBuf[i] = 0;
    }
   switch (msgID) {

      // ── 0x257 (599) DIspeed — Fahrzeuggeschwindigkeit ──────────────────────
      case 0x257:
      {
        // DIvehicleSpeed: Bits 12..23 (12 Bit), factor 0.08, offset -40, kph
        // Little-Endian: Byte1[7:0] = bits8-15, Byte2[3:0] = bits16-23
        uint16_t rawSpeed = ((uint16_t)(buf[2] & 0x0F) << 8) | buf[1];
        float kmhSpeed = (rawSpeed * 0.08f) - 40.0f;
        if (kmhSpeed < 0.0f) kmhSpeed = 0.0f;
        float mphSpeed = kmhSpeed * 0.6213711922f;

        lastSpeedMph = (uint8_t)(mphSpeed + 0.5f);
        sendBuf[7] = lastSpeedMph;
        CAN.sendMsgBuf(0x02F0A001, 1, 8, sendBuf);
        break;
      }

      // ── 0x266 (614) DIpower — Elektrische Leistung + 12V ──────────────────
      case 0x266:
      {
        // DIelecPower: Bits 16..26 (11 Bit, signed), factor 0.5, offset 0, kW
        // DIaps12V:    Bits 0..7  (8 Bit),           factor 0.1, offset 0, V
        int16_t rawPower = (int16_t)((buf[3] & 0x03) << 9 | buf[2] << 1 | buf[1] >> 7);
        if (rawPower & 0x0400) rawPower |= 0xF800;  // Sign-Extension auf 16 Bit
        int16_t power_10 = (int16_t)(rawPower * 5);  // * 0.5 * 10 für 0.1kW-Einheit
        uint8_t lower = power_10 & 0xFF;
        uint8_t upper = (power_10 >> 8) & 0xFF;
        sendBuf[7] = lower;
        sendBuf[6] = upper;
        CAN.sendMsgBuf(0x02F0A209, 1, 8, sendBuf);

        // 12V Bordnetz (DIaps12V): Byte 0, factor 0.1 V
        float volt = buf[0] * 0.1f;
        memset(sendBuf, 0, 8);
        sendBuf[5] = (uint8_t)(volt * 10.0f);  // SpeedHut-Scaling 0.1V
        sendBuf[7] = lastSpeedMph;
        CAN.sendMsgBuf(0x02F0A001, 1, 8, sendBuf);

        // Poti für manuelle Rekuperation (bleibt wie bisher)
        int rawPotti = analogRead(POTTI_IN_PIN);
        uint16_t mapRec = map(rawPotti, 970, 1024, 0, 100);
        currentRecuperation = mapRec;
        memset(sendBuf, 0, 8);
        sendBuf[4] = mapRec;
        Serial.println("Send Poti");
        CAN.sendMsgBuf(0x2F0A200, 1, 8, sendBuf);
        break;
      }

      // ── 0x268 (616) DIsystemPower — Reku-Leistung ─────────────────────────
      case 0x268:
      {
        // DIsysRegenPowerMax: Bits 32..43 (12 Bit), factor 1, offset -100, kW
        // Little-Endian: Byte4[7:0], Byte5[3:0]
        uint16_t rawRegen = ((uint16_t)(buf[5] & 0x0F) << 8) | buf[4];
        float regenKw = (float)rawRegen - 100.0f;
        if (regenKw < 0.0f) regenKw = 0.0f;
        float recu_pct = (regenKw / 50.0f) * 100.0f;
        recu_pct = constrain(recu_pct, 0.0f, 100.0f);

        memset(sendBuf, 0, 8);
        sendBuf[4] = (uint8_t)recu_pct;
        CAN.sendMsgBuf(0x02F0A200, 1, 8, sendBuf);
        break;
      }

      // ── 0x302 (770) BatterySOC — Ladestand ───────────────────────────────
      case 0x302:
      {
        // SOCUI: Bits 10..19 (10 Bit), factor 0.01, offset 0  → 0..100%
        // Byte1[7:2] = bits10-15, Byte2[1:0] = bits16-17 (vereinfacht: 2 Bytes)
        currentBatteryCharge[0] = buf[1];
        currentBatteryCharge[1] = buf[2];
        uint16_t soc_raw = ((uint16_t)(buf[2] & 0x03) << 8) | (buf[1] >> 2);
        uint8_t soc = (uint8_t)(soc_raw * 0.01f + 0.5f);  // 0..100
        sendBuf[1] = soc;

        // Batterietemperatur aus letztem DItemperature-Frame mitschicken
        uint16_t temp_16 = currentBatteryTemperature[1] << 8 | currentBatteryTemperature[0];
        sendBuf[6] = (uint8_t)(temp_16);  // bereits °C (Offset -40 schon verrechnet)
        CAN.sendMsgBuf(0x02F0A202, 1, 8, sendBuf);
        break;
      }

      // ── 0x376 (886) DItemperature — Inverter- & Motortemperatur ───────────
      case 0x376:
      {
        // DIinverterT: Bits 8..15  (8 Bit), factor 1, offset -40, °C
        // DIheatsinkT: Bits 32..39 (8 Bit), factor 1, offset -40, °C  (= "Motortemp")
        int8_t inverterTemp = (int8_t)buf[1] - 40;
        int8_t heatsinkTemp = (int8_t)buf[4] - 40;

        // Batterietemperatur: DIpcbT (Byte0), als Annäherung
        currentBatteryTemperature[0] = buf[1];  // inverterT als Rohwert speichern
        currentBatteryTemperature[1] = 0;

        // Motortemperatur → SpeedHut 0x02F0A005 Byte3
        sendBuf[3] = (uint8_t)(heatsinkTemp + MOTOR_TEMPERATUR_OFFSET);
        CAN.sendMsgBuf(0x02F0A005, 1, 8, sendBuf);

        // Invertertemperatur + SOC → 0x02F0A202
        memset(sendBuf, 0, 8);
        uint16_t soc_16 = currentBatteryCharge[1] << 8 | currentBatteryCharge[0];
        sendBuf[1] = (uint8_t)(((soc_16 >> 2) & 0x3FF) * 0.01f + 0.5f);
        sendBuf[6] = (uint8_t)(inverterTemp);
        CAN.sendMsgBuf(0x02F0A202, 1, 8, sendBuf);
        break;
      }

      default:
      {
        Serial.print("[WARN] Unknown signal - id: ");
        Serial.print(msgID);
        Serial.print(" - msg: ");
        for (int bufInd = 0; bufInd < 8; bufInd++) {
          Serial.print(buf[bufInd]);
        }
        Serial.println();
      }
      
  }

  if (millis() - lastCanReadTime >= 250) {  // add the current values to a buffer (no Interrupt version)
    lastCanReadTime = millis();
    readCANNow = true;
    int localTickCopy = tickCount;

    allSpeed[speedIndex++] = currentSpeed[0];
    allSpeed[speedIndex++] = currentSpeed[1];

    allCurrent[currentIndex++] = currentCurrent[0];
    allCurrent[currentIndex++] = currentCurrent[1];

    allRecuperation[recuperationIndex++] = currentRecuperation;

    if (localTickCopy % 60 == 0) {  // add the curretn Quarterly values to a buffer
      allBatteryCharge[batteryChargeIndex++] = currentBatteryCharge[0];
      allBatteryCharge[batteryChargeIndex++] = currentBatteryCharge[1];

      allBatteryTemperature[batteryTemperatureIndex++] = currentBatteryTemperature[0];
      allBatteryTemperature[batteryTemperatureIndex++] = currentBatteryTemperature[1];

      allMotorTemperature[motorTemperatureIndex++] = currentMotorTemperature;
    }
    //every tick = 250 ms
    //Send Only Current Data through UDP every 1 s
    if (localTickCopy % 4 == 0) {
      // sendCurrentDataUDP();
    }
    if (localTickCopy == 0) {  // PRINT TIMESTAMP and Save to SD
      File logFile = SD.open(fullPath, FILE_WRITE);
      if (logFile) {
        DateTime now = RTC.now();
        sprintf(sprintfBuffer, "%02d%02d%02d", now.hour(), now.minute(), now.second());
        logFile.write(sprintfBuffer);

        //combine all buffers in correct format:
        int sdIndex = 0;
        for (int quarter = 0; quarter < 4; quarter++) {
          for (int loopIndex = 0; loopIndex < 60; loopIndex++) {  //first quarter
            sdBuffer[sdIndex++] = allCurrent[quarter * 60 + loopIndex];
            sdBuffer[sdIndex++] = allCurrent[quarter * 60 + loopIndex + 1];
            sdBuffer[sdIndex++] = allSpeed[quarter * 60 + loopIndex];
            sdBuffer[sdIndex++] = allSpeed[quarter * 60 + loopIndex + 1];
            sdBuffer[sdIndex++] = allRecuperation[quarter * 60 + loopIndex];
          }
          sdBuffer[sdIndex++] = allBatteryTemperature[quarter];
          sdBuffer[sdIndex++] = allBatteryTemperature[quarter + 1];
          sdBuffer[sdIndex++] = allMotorTemperature[quarter];
          sdBuffer[sdIndex++] = allBatteryCharge[quarter];
        }
        logFile.write(sdBuffer, sizeof(sdBuffer));
        Serial.println("[INFO] Wrote to SD!");
        logFile.close();
      } else {
        Serial.print("[ERRO] Failed to open the logfile: ");
        Serial.println(fullPath);
      }
      //Reset all indexes since its end of 240 frame
      speedIndex = 0;
      currentIndex = 0;
      recuperationIndex = 0;
      batteryChargeIndex = 0;
      batteryTemperatureIndex = 0;
      motorTemperatureIndex = 0;
    }
    tickCount = (tickCount + 1) % 240;
  }

  ////*WIFI BEGIN*////

  /*

  uint16_t speed = currentSpeed[1] << 8 | currentSpeed[0];
  if(speed==0){
    WiFiClient client = server.available();
    if(!client) return;

    String req = readFullRequest(client);
    if (req.length() == 0) {
      client.stop();
      return;
    }

    String reqLine = getRequestLine(req);
    Serial.print("[REQ] ");
    Serial.println(reqLine);

    if (reqLine.startsWith("GET / ") || reqLine.startsWith("GET /HTTP") || reqLine == "GET /" || reqLine.startsWith("GET / HTTP")) {
      sendHTML(client);
    }

    else if (reqLine.startsWith("GET /download")) {
      String filename = parseFilenameFromQuery(reqLine);
      Serial.print("[DOWNLOAD REQ] ");
      Serial.println(filename);

      convertFileToJson(client, filename);
    }

    else if (reqLine.startsWith("GET /files")) {
      String list = getSDFilesHTML();
      client.println("HTTP/1.1 200 OK");
      client.println("Content-Type: text/html");
      client.println("Connection: close");
      client.println();
      client.print(list);
    }
  
  // ---------------------------
  // POST /setTime  (body: time=...)
  // setTime through function call and answer OK
  // ---------------------------
    else if (reqLine.startsWith("POST /setTime")) {
      String body = extractBody(req);
      String timeStr = parseFormValue(body, "time");
      timeStr.trim();

      Serial.print("[SET TIME] ");
      Serial.println(timeStr);

    // setTime(timeStr);

      client.println("HTTP/1.1 200 OK");
      client.println("Content-Type: text/plain");
      client.println("Connection: close");
      client.println();
      client.println("OK");
    }

  // ---------------------------
  // POST /sendfile  (body: file=...)
  // redirect to GET /download?file=...
  // ---------------------------
    else if (reqLine.startsWith("POST /sendfile")) {
      String body = extractBody(req);
      String filename = parseFormValue(body, "file");
      filename.trim();
      Serial.print("[SEND FILE REQ] ");
      Serial.println(filename);


        String loc = "/download?file=" + filename;
        client.println("HTTP/1.1 302 Found");
        client.print("Location: ");
        client.println(loc);
        client.println("Connection: close");
        client.println();
        Serial.println("[DOWNLOAD FALLBACK] Redirecting to " + loc);
        }
  else {
    sendHTML(client);
  }

  client.stop(); 
}
  */
}
