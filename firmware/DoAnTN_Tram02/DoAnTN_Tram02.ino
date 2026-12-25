#define TINY_GSM_MODEM_A7670
#define TINY_GSM_DEBUG SerialMon
#define SerialMon Serial
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <HardwareSerial.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <TinyGsmClient.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <time.h>
#include <sys/time.h>
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
LiquidCrystal_I2C lcd(0x27, 16, 2);
HardwareSerial sim(2);
TaskHandle_t bgTaskHandle = NULL;
bool phoneAlertDue();
TinyGsm modem(sim);
#define TRIG_PIN 18
#define ECHO_PIN 19
#define SIM_RX 16
#define SIM_TX 17
#define BUZZER_PIN 25
const uint8_t BUZZER_ON  = LOW;
const uint8_t BUZZER_OFF = HIGH;
const char* WIFI_SSID     = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
#define ENABLE_WIFI_FALLBACK 1
const char* APN_NAME = "v-internet";
const char* APN_USER = "";
const char* APN_PASS = "";
const char* FIREBASE_HOST = "https://YOUR_PROJECT_ID-default-rtdb.asia-southeast1.firebasedatabase.app";
const char* STATION_PATH  = "/Stations/station-2";
const char* NTP_SERVER = "pool.ntp.org";
const long  GMT_OFFSET_SEC = 7 * 3600;
const int   DAYLIGHT_OFFSET_SEC = 0;
bool MODEM_TIME_IS_UTC = false;
const char*  TZ_VIETNAM = "<+07>-7";
const time_t VALID_EPOCH_MIN = 1704067200;
const unsigned long CLOCK_RETRY_MS  = 30000UL;
const unsigned long CLOCK_RESYNC_MS = 3600000UL;
const uint32_t MIN_INTERVAL_SEC      = 60UL;
const uint32_t MAX_INTERVAL_SEC      = 86400UL;
const float    MIN_THRESHOLD_DIST_M  = 0.40f;
const unsigned long CONFIG_POLL_INTERVAL_MS = 30000UL;
const uint32_t DEFAULT_BASE_INTERVAL_SEC = 300UL;
const float    DEFAULT_THRESHOLD_DIST_1  = 1.40f;
const float    DEFAULT_THRESHOLD_DIST_2  = 1.00f;
const float    DEFAULT_THRESHOLD_DIST_3  = 0.60f;
uint32_t baseIntervalSec = DEFAULT_BASE_INTERVAL_SEC;
float    thresholdDist1  = DEFAULT_THRESHOLD_DIST_1;
float    thresholdDist2  = DEFAULT_THRESHOLD_DIST_2;
volatile bool configChanged = false;
volatile bool remeasureRequested = false;
const float CYCLE_NEAR_THRESHOLD_M = 0.20f;
const float CYCLE_RETURN_HYST_M    = 0.05f;
uint8_t  cycleLevel = 0;
bool     cycleBlind = false;
float    cycleLastValidDist = -1;
volatile uint32_t appliedIntervalSec = DEFAULT_BASE_INTERVAL_SEC;
const char PHONE_NUMBER[] = "0XXXXXXXXX";
const char PHONE_NUMBER_INTL[] = "+84XXXXXXXXX";
const uint16_t TRIG_PULSE_US      = 20;
const uint32_t ECHO_TIMEOUT_US    = 65000UL;
const float    SENSOR_MIN_RANGE_M = 0.25f;
const float    SENSOR_MAX_RANGE_M = 6.00f;
#define FILTER_MAX_SAMPLES 15
const uint8_t  FILTER_SAMPLE_COUNT = 15;
const uint16_t FILTER_SAMPLE_GAP_MS = 60;
const uint8_t  FILTER_MIN_VALID_SAMPLES = 9;
const float    FILTER_OUTLIER_M = 0.03f;
const uint8_t  FILTER_MIN_KEPT_SAMPLES = 6;
const float    JUMP_CONFIRM_M = 0.30f;
const float SOUND_TEMP_C = 25.5f;
const float SOUND_SPEED_MPS = 331.3f + 0.606f * SOUND_TEMP_C;
const float SOUND_CM_PER_US = SOUND_SPEED_MPS / 10000.0f;
struct ValidReading {
  float    distance;
  uint64_t atMs;
};
const uint8_t VALID_HISTORY_SIZE = 3;
ValidReading validHistory[VALID_HISTORY_SIZE];
uint8_t validHistoryCount = 0;
uint8_t validHistoryHead  = 0;
const float   OOR_NEAR_LIMIT_M        = 1.00f;
const float   OOR_FAR_LIMIT_MARGIN_M  = 0.50f;
const float   OOR_TREND_MIN_CHANGE_M  = 0.02f;
const uint8_t OOR_TREND_POINTS        = 3;
enum OutOfRangeKind { OOR_UNKNOWN, OOR_NEAR, OOR_FAR };
enum AlarmReason : uint8_t { ALARM_REASON_THRESHOLD = 0, ALARM_REASON_BLIND_ZONE = 1 };
volatile uint8_t alarmReason = ALARM_REASON_THRESHOLD;
const uint8_t  MODEM_FAIL_STREAK_TO_FALLBACK = 3;
const unsigned long MODEM_RETRY_COOLDOWN_MS  = 20000UL;
const unsigned long WIFI_STAY_MIN_MS         = 60000UL;
const unsigned long WIFI_RETRY_COOLDOWN_MS   = 20000UL;
#define PENDING_QUEUE_SIZE 1000
struct PendingMeasurement {
  float    distance;
  uint64_t measuredAtUptimeMs;
};
PendingMeasurement pendingQueue[PENDING_QUEUE_SIZE];
uint16_t pendingHead  = 0;
uint16_t pendingCount = 0;
SemaphoreHandle_t dataMutex;
float warningLevel = DEFAULT_THRESHOLD_DIST_3;
float currentDistance = 0;
float lastLevel1 = -1;
float lastLevel2 = -1;
const float EPISODE_END_DROP_M = 0.20f;
bool phoneEpisode  = false;
bool buzzerEpisode = false;
bool lastConditionMet = false;
uint8_t lastConditionReason = 0;
volatile bool phoneEpisodeActive = false;
volatile bool callRefreshRequested = false;
bool buzzerRecheckPending = false;
enum BuzzerCmd : uint8_t { BUZ_NONE = 0, BUZ_START = 1, BUZ_STOP = 2 };
uint8_t buzzerCmd = BUZ_NONE;
const unsigned long BUZZER_MAX_ON_MS      = 5UL * 60UL * 1000UL;
const unsigned long BUZZER_HALF_PERIOD_MS = 500UL;
struct BuzzerState {
  bool active;
  unsigned long startedAt;
  bool level;
};
volatile bool alarmTriggerRequested = false;
struct OfficialMeasurement {
  float    distance;
  uint64_t measuredAtUptimeMs;
};
const UBaseType_t MEASUREMENT_QUEUE_LEN = 10;
QueueHandle_t measurementQueue;
uint32_t publishSeq = 0;
enum TransportMode { TRANSPORT_4G, TRANSPORT_WIFI, TRANSPORT_NONE };
volatile TransportMode currentTransport = TRANSPORT_NONE;
#define BUTTON_PIN 23
const uint16_t BUTTON_POLL_MS     = 10;
const uint16_t BUTTON_DEBOUNCE_MS = 50;
volatile bool lcdShowHistory = false;
SemaphoreHandle_t lcdMutex;
unsigned long lastSensor = 0;
void initSensor() {
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  digitalWrite(TRIG_PIN, LOW);
}
float readDistanceRaw() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(TRIG_PULSE_US);
  digitalWrite(TRIG_PIN, LOW);
  unsigned long duration = pulseIn(ECHO_PIN, HIGH, ECHO_TIMEOUT_US);
  if (duration == 0) {
    return -1.00;
  }
  float distance = (duration * SOUND_CM_PER_US / 2.0f) / 100.0f;
  if (distance < SENSOR_MIN_RANGE_M || distance > SENSOR_MAX_RANGE_M) {
    return -1.00;
  }
  return distance;
}
uint8_t lastFilterValid = 0;
uint8_t lastFilterKept = 0;
float medianOf(const float *v, uint8_t n) {
  float t[FILTER_MAX_SAMPLES];
  for (uint8_t i = 0; i < n; i++) {
    float x = v[i];
    uint8_t j = i;
    while (j > 0 && t[j - 1] > x) { t[j] = t[j - 1]; j--; }
    t[j] = x;
  }
  if (n % 2 == 1) return t[n / 2];
  return (t[n / 2 - 1] + t[n / 2]) / 2.0f;
}
float readDistanceFiltered() {
  float samples[FILTER_MAX_SAMPLES];
  uint8_t validCount = 0;
  lastFilterValid = 0;
  lastFilterKept = 0;
  for (uint8_t i = 0; i < FILTER_SAMPLE_COUNT; i++) {
    float d = readDistanceRaw();
    if (!isOutOfRange(d)) {
      samples[validCount++] = d;
    }
    if (i < FILTER_SAMPLE_COUNT - 1) {
      delay(FILTER_SAMPLE_GAP_MS);
    }
  }
  lastFilterValid = validCount;
  if (validCount < FILTER_MIN_VALID_SAMPLES) {
    return -1.00;
  }
  float med = medianOf(samples, validCount);
  float sum = 0;
  uint8_t kept = 0;
  for (uint8_t i = 0; i < validCount; i++) {
    float diff = samples[i] - med;
    if (diff < 0) diff = -diff;
    if (diff <= FILTER_OUTLIER_M) {
      sum += samples[i];
      kept++;
    }
  }
  lastFilterKept = kept;
  if (kept < FILTER_MIN_KEPT_SAMPLES) {
    return -1.00;
  }
  return sum / kept;
}
float readDistanceConfirmed(float prevOfficial) {
  float r = readDistanceFiltered();
  if (isOutOfRange(r) || isOutOfRange(prevOfficial)) return r;
  float diff = r - prevOfficial;
  if (diff < 0) diff = -diff;
  if (diff <= JUMP_CONFIRM_M) return r;
  Serial.print("[LOC] Nhay lon ");
  Serial.print(prevOfficial, 2);
  Serial.print("m -> ");
  Serial.print(r, 2);
  Serial.println("m: do lai 1 lan de xac nhan");
  float r2 = readDistanceFiltered();
  return isOutOfRange(r2) ? r : r2;
}
bool isOutOfRange(float distance) {
  return distance < 0;
}
void pushValidReading(float distance, uint64_t atMs) {
  validHistory[validHistoryHead].distance = distance;
  validHistory[validHistoryHead].atMs = atMs;
  validHistoryHead = (validHistoryHead + 1) % VALID_HISTORY_SIZE;
  if (validHistoryCount < VALID_HISTORY_SIZE) validHistoryCount++;
}
const ValidReading &recentValid(uint8_t k) {
  return validHistory[(validHistoryHead + VALID_HISTORY_SIZE - 1 - k) % VALID_HISTORY_SIZE];
}
OutOfRangeKind classifyOutOfRange(float warn) {
  uint8_t n = validHistoryCount < OOR_TREND_POINTS ? validHistoryCount : OOR_TREND_POINTS;
  if (n < 2) return OOR_UNKNOWN;
  float newest = recentValid(0).distance;
  float oldest = recentValid(n - 1).distance;
  float change = oldest - newest;
  float nearLimit = OOR_NEAR_LIMIT_M;
  if (warn > nearLimit) nearLimit = warn;
  if (change >= OOR_TREND_MIN_CHANGE_M && newest <= nearLimit) return OOR_NEAR;
  if (-change >= OOR_TREND_MIN_CHANGE_M && newest >= SENSOR_MAX_RANGE_M - OOR_FAR_LIMIT_MARGIN_M) return OOR_FAR;
  return OOR_UNKNOWN;
}
uint32_t intervalForLevel(uint8_t level, uint32_t baseSec) {
  double v = (double)baseSec;
  if (level == 1) v = baseSec * 2.0 / 3.0;
  else if (level == 2) v = baseSec * 0.5;
  else if (level == 3) v = (double)MIN_INTERVAL_SEC;
  uint32_t sec = (uint32_t)(v + 0.5);
  if (sec < MIN_INTERVAL_SEC) sec = MIN_INTERVAL_SEC;
  return sec;
}
uint8_t levelForDistance(float d, uint8_t currentLevel, float d1, float d2, float d3) {
  float limit[3] = { d1, d2, d3 + CYCLE_NEAR_THRESHOLD_M };
  uint8_t level = 0;
  for (uint8_t k = 1; k <= 3; k++) {
    float lim = limit[k - 1] + (currentLevel >= k ? CYCLE_RETURN_HYST_M : 0.0f);
    if (d <= lim) level = k;
  }
  return level;
}
void updateCycleAfterMeasurement(float newDistance) {
  uint32_t base;
  float d1, d2, d3;
  xSemaphoreTake(dataMutex, portMAX_DELAY);
  base = baseIntervalSec; d1 = thresholdDist1; d2 = thresholdDist2; d3 = warningLevel;
  xSemaphoreGive(dataMutex);
  if (!isOutOfRange(newDistance)) {
    cycleBlind = false;
    cycleLastValidDist = newDistance;
    cycleLevel = levelForDistance(newDistance, cycleLevel, d1, d2, d3);
  } else if (classifyOutOfRange(d3) == OOR_NEAR) {
    cycleBlind = true;
    cycleLevel = 3;
  }
  appliedIntervalSec = intervalForLevel(cycleLevel, base);
}
void reapplyCycleAfterConfigChange() {
  uint32_t base;
  float d1, d2, d3;
  xSemaphoreTake(dataMutex, portMAX_DELAY);
  base = baseIntervalSec; d1 = thresholdDist1; d2 = thresholdDist2; d3 = warningLevel;
  xSemaphoreGive(dataMutex);
  if (!cycleBlind && cycleLastValidDist >= 0) {
    cycleLevel = levelForDistance(cycleLastValidDist, cycleLevel, d1, d2, d3);
  }
  appliedIntervalSec = intervalForLevel(cycleLevel, base);
  Serial.println("[CHU KY] Cau hinh doi -> chu ky co so " + String((unsigned long)base) +
                 " s, dang ap dung " + String((unsigned long)appliedIntervalSec) + " s (muc " + String((int)cycleLevel) + ").");
}
void printLcdLine(int row, const String &text) {
  lcd.setCursor(0, row);
  String line = text;
  if (line.length() > 16) line = line.substring(0, 16);
  while (line.length() < 16) line += ' ';
  lcd.print(line);
}
void showCurrentScreen() {
  float dist, warn;
  xSemaphoreTake(dataMutex, portMAX_DELAY);
  dist = currentDistance;
  warn = warningLevel;
  xSemaphoreGive(dataMutex);
  String line0, line1;
  if (isOutOfRange(dist)) {
    line0 = "Muc nuoc: Ngoai";
  } else {
    line0 = "Muc nuoc:" + String(dist, 2) + "m";
  }
  line1 = "Nguong:" + String(warn, 2) + "m";
  printLcdLine(0, line0);
  printLcdLine(1, line1);
}
void showHistoryScreen() {
  float l1, l2;
  xSemaphoreTake(dataMutex, portMAX_DELAY);
  l1 = lastLevel1;
  l2 = lastLevel2;
  xSemaphoreGive(dataMutex);
  String line0, line1;
  line0 = "Lan 2:";
  line0 += isOutOfRange(l1) ? "Ngoai" : (String(l1, 2) + "m");
  line1 = "Lan 3:";
  line1 += isOutOfRange(l2) ? "Ngoai" : (String(l2, 2) + "m");
  printLcdLine(0, line0);
  printLcdLine(1, line1);
}
void renderLcd() {
  xSemaphoreTake(lcdMutex, portMAX_DELAY);
  if (lcdShowHistory) {
    showHistoryScreen();
  } else {
    showCurrentScreen();
  }
  xSemaphoreGive(lcdMutex);
}
void buttonTask(void *parameter) {
  bool stableState = digitalRead(BUTTON_PIN);
  bool lastRead = stableState;
  unsigned long lastChangeAt = millis();
  for (;;) {
    bool reading = digitalRead(BUTTON_PIN);
    if (reading != lastRead) {
      lastRead = reading;
      lastChangeAt = millis();
    }
    if (reading != stableState && millis() - lastChangeAt >= BUTTON_DEBOUNCE_MS) {
      stableState = reading;
      lcdShowHistory = (stableState == LOW);
      renderLcd();
      Serial.println(lcdShowHistory ? "[CONG TAC] Gat len -> LCD: LICH SU DO"
                                    : "[CONG TAC] Gat xuong -> LCD: MUC NUOC HIEN TAI");
    }
    vTaskDelay(pdMS_TO_TICKS(BUTTON_POLL_MS));
  }
}
String atCore(const String &cmd, unsigned long timeoutMs, bool verbose,
              const char *done1 = "OK", const char *done2 = "ERROR") {
  if (bgTaskHandle != NULL && xTaskGetCurrentTaskHandle() != bgTaskHandle) {
    Serial.println("[CANH BAO] Lenh AT gui tu task khac backgroundTask - co the tranh chap UART: " + cmd);
  }
  String leftover;
  while (sim.available()) { char c = (char)sim.read(); if (verbose && leftover.length() < 200) leftover += c; }
  leftover.trim();
  if (verbose && leftover.length() > 0) Serial.println("[UART-BO] " + leftover);
  if (cmd.length()) sim.println(cmd);
  bool isDial = cmd.startsWith("ATD");
  String r; r.reserve(128);
  unsigned long t0 = millis();
  while (millis() - t0 < timeoutMs) {
    while (sim.available()) r += (char)sim.read();
    if (done1 && r.indexOf(done1) >= 0) break;
    if (done2 && r.indexOf(done2) >= 0) break;
    if (isDial && (r.indexOf("NO CARRIER") >= 0 || r.indexOf("BUSY") >= 0 || r.indexOf("NO ANSWER") >= 0)) break;
    delay(10);
  }
  if (verbose) {
    String shown = r; shown.trim();
    Serial.println("[AT] " + cmd + " -> " + shown);
  }
  return r;
}
String atTalk(const String &cmd, unsigned long timeoutMs,
              const char *done1 = "OK", const char *done2 = "ERROR") {
  return atCore(cmd, timeoutMs, true, done1, done2);
}
int modemRegStat(const char *which) {
  String r = atCore(String("AT+") + which + "?", 1500, false);
  String tag = String("+") + which + ":";
  int i = r.indexOf(tag);
  if (i < 0) return -1;
  String fmt = tag + " %d,%d";
  int n = 0, stat = -1;
  if (sscanf(r.c_str() + i, fmt.c_str(), &n, &stat) != 2) return -1;
  return stat;
}
bool modemRegisteredQuiet() {
  int st = modemRegStat("CEREG");
  if (st == 1 || st == 5) return true;
  st = modemRegStat("CGREG");
  return st == 1 || st == 5;
}
int modemCsq() {
  String r = atCore("AT+CSQ", 1500, false);
  int i = r.indexOf("+CSQ:");
  int rssi = -1, ber = 0;
  if (i < 0 || sscanf(r.c_str() + i, "+CSQ: %d,%d", &rssi, &ber) < 1) return -1;
  return rssi;
}
void modemStatusLine() {
  atTalk("AT+CPIN?", 3000);
  atTalk("AT+CSQ", 1500);
  atTalk("AT+CEREG?", 1500);
}
void modemDiagnostics() {
  atTalk("AT+CIMI", 2000);
  atTalk("AT+CSQ", 1000);
  atTalk("AT+CREG?", 1000);
  atTalk("AT+CGREG?", 1000);
  atTalk("AT+CEREG?", 1000);
  atTalk("AT+COPS?", 3000);
  atTalk("AT+CPSI?", 2000);
  atTalk("AT+CSCA?", 1000);
}
bool waitModemRegistered(unsigned long maxMs) {
  unsigned long t0 = millis();
  int tries = 0;
  for (;;) {
    if (modemRegisteredQuiet()) {
      if (tries > 0) Serial.println("[MANG] Da dang ky mang sau " + String((millis() - t0) / 1000UL) + " s.");
      return true;
    }
    tries++;
    if (millis() - t0 >= maxMs) break;
    delay(2000);
  }
  Serial.println("[MANG] KHONG dang ky duoc mang LTE sau " + String(maxMs / 1000UL) + " s.");
  modemStatusLine();
  return false;
}
bool sendSMSOnce(const String &msg) {
  sim.write(27); delay(200);
  atTalk("AT+CMGF=1", 2000);
  atTalk("AT+CSCS=\"GSM\"", 2000);
  while (sim.available()) sim.read();
  sim.print("AT+CMGS=\""); sim.print(PHONE_NUMBER_INTL); sim.println("\"");
  String r; unsigned long t0 = millis();
  while (millis() - t0 < 5000 && r.indexOf('>') < 0 && r.indexOf("ERROR") < 0) {
    while (sim.available()) r += (char)sim.read();
    delay(10);
  }
  if (r.indexOf('>') < 0) {
    r.trim();
    Serial.println("[SMS] Khong nhan duoc dau '>' (lenh CMGS bi tu choi): " + r);
    sim.write(27);
    return false;
  }
  sim.print(msg);
  sim.write(26);
  r = ""; t0 = millis();
  while (millis() - t0 < 40000UL && r.indexOf("+CMGS:") < 0 && r.indexOf("ERROR") < 0) {
    while (sim.available()) r += (char)sim.read();
    delay(20);
  }
  r.trim();
  bool ok = r.indexOf("+CMGS:") >= 0;
  Serial.println(ok ? String("[SMS] DA GUI: ") + r : String("[SMS] THAT BAI (+CMS ERROR/het gio): ") + r);
  return ok;
}
bool sendSMS(String msg) {
  unsigned long t0 = millis();
  if (!waitModemRegistered(15000UL)) {
    Serial.println("[SMS] Bo qua lan nay: modem chua dang ky mang.");
    return false;
  }
  Serial.println("[SMS] Song CSQ=" + String(modemCsq()) + " (0..31, 99=khong song).");
  for (int k = 1; k <= 2; k++) {
    Serial.println("[SMS] Gui lan " + String(k) + "/2 den " + String(PHONE_NUMBER_INTL));
    if (sendSMSOnce(msg)) return true;
    if (millis() - t0 > 70000UL) break;
    delay(3000);
  }
  return false;
}
void checkAlarm() {
  xSemaphoreTake(dataMutex, portMAX_DELAY);
  float dist = currentDistance;
  float d3 = warningLevel;
  bool conditionMet = false;
  bool episodeEnds = false;
  uint8_t reason = ALARM_REASON_THRESHOLD;
  if (isOutOfRange(dist)) {
    OutOfRangeKind kind = classifyOutOfRange(d3);
    if (kind == OOR_NEAR) {
      conditionMet = true;
      reason = ALARM_REASON_BLIND_ZONE;
    } else if (kind == OOR_FAR) {
      episodeEnds = true;
    }
  } else if (dist <= d3) {
    conditionMet = true;
  } else if (dist + 0.0005f >= d3 + EPISODE_END_DROP_M) {
    episodeEnds = true;
  }
  lastConditionMet = conditionMet;
  lastConditionReason = reason;
  if (episodeEnds) {
    if (phoneEpisode || buzzerEpisode) {
      Serial.println("[DOT] Nuoc da ha xuong/rut xa -> KET THUC dot canh bao (dung goi lai, tat coi).");
    }
    phoneEpisode = false;
    phoneEpisodeActive = false;
    buzzerEpisode = false;
    buzzerCmd = BUZ_STOP;
    buzzerRecheckPending = false;
  }
  bool startPhone = false;
  if (conditionMet) {
    if (!phoneEpisode) {
      phoneEpisode = true;
      phoneEpisodeActive = true;
      startPhone = true;
    }
    if (!buzzerEpisode) {
      buzzerEpisode = true;
      buzzerCmd = BUZ_START;
      buzzerRecheckPending = false;
    }
  }
  if (buzzerRecheckPending) {
    buzzerRecheckPending = false;
    if (conditionMet) {
      buzzerEpisode = true;
      buzzerCmd = BUZ_START;
      Serial.println("[COI] Kiem tra lai: van thoa dieu kien -> keu lai 5 phut.");
    } else {
      Serial.println("[COI] Kiem tra lai: khong con thoa dieu kien -> coi giu im den dot moi.");
    }
  }
  xSemaphoreGive(dataMutex);
  if (startPhone) {
    alarmReason = reason;
    alarmTriggerRequested = true;
    Serial.println(reason == ALARM_REASON_BLIND_ZONE
                       ? "[DOT] Mo dot canh bao moi: ket qua -1 sau xu huong dang -> nuoc da vao vung mu."
                       : "[DOT] Mo dot canh bao moi: muc nuoc cham nguong.");
  }
}
void handleCallRefreshCommand() {
  if (!callRefreshRequested) return;
  callRefreshRequested = false;
  bool start = false;
  uint8_t reason = ALARM_REASON_THRESHOLD;
  xSemaphoreTake(dataMutex, portMAX_DELAY);
  phoneEpisode = false;
  phoneEpisodeActive = false;
  if (lastConditionMet) {
    phoneEpisode = true;
    phoneEpisodeActive = true;
    start = true;
    reason = lastConditionReason;
  }
  xSemaphoreGive(dataMutex);
  if (start) {
    alarmReason = reason;
    alarmTriggerRequested = true;
    Serial.println("[DOT] Web lam moi canh bao cuoc goi: ket qua gan nhat con thoa dieu kien -> mo dot dien thoai MOI (SMS + goi).");
  } else {
    Serial.println("[DOT] Web lam moi canh bao cuoc goi: ket qua gan nhat KHONG thoa dieu kien -> dong dot, dot moi mo khi vuot nguong lai.");
  }
}
void buzzerStep(BuzzerState &s) {
  uint8_t cmd;
  xSemaphoreTake(dataMutex, portMAX_DELAY);
  cmd = buzzerCmd;
  buzzerCmd = BUZ_NONE;
  xSemaphoreGive(dataMutex);
  if (cmd == BUZ_START) {
    s.active = true;
    s.startedAt = millis();
  } else if (cmd == BUZ_STOP) {
    s.active = false;
  }
  bool want = false;
  if (s.active) {
    unsigned long elapsed = millis() - s.startedAt;
    if (elapsed >= BUZZER_MAX_ON_MS) {
      s.active = false;
    } else {
      want = ((elapsed / BUZZER_HALF_PERIOD_MS) % 2) == 0;
    }
  }
  if (want != s.level) {
    s.level = want;
    digitalWrite(BUZZER_PIN, want ? BUZZER_ON : BUZZER_OFF);
  }
}
void buzzerTask(void *parameter) {
  BuzzerState s = { false, 0, false };
  for (;;) {
    buzzerStep(s);
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}
const unsigned long HTTP_AT_ACTION_TIMEOUT_MS = 20000UL;
const unsigned long HTTP_AT_CMD_TIMEOUT_MS    = 8000UL;
String g_uartDiscard = "";
void http4gFlushInput() {
  String dropped;
  while (sim.available()) {
    char c = (char)sim.read();
    if (dropped.length() < 200) dropped += c;
  }
  if (g_uartDiscard.length() < 200) g_uartDiscard += dropped;
  dropped.trim();
  if (dropped.length() > 0) Serial.println("[UART-BO] " + dropped);
}
bool http4gSendAndWait(const String &cmd, const char *expected,
                        unsigned long timeoutMs, String *outResponse = nullptr,
                        bool abortOnAlarm = false) {
  if (cmd.length() > 0) {
    http4gFlushInput();
    sim.println(cmd);
  }
  String resp = "";
  unsigned long start = millis();
  while (millis() - start < timeoutMs) {
    while (sim.available()) {
      char c = (char)sim.read();
      resp += c;
      if (resp.indexOf(expected) != -1) {
        if (outResponse) *outResponse = resp;
        return true;
      }
      if (resp.indexOf("ERROR") != -1) {
        if (outResponse) *outResponse = resp;
        Serial.println("[HTTP4G] Modem tra ve ERROR cho lenh: " + (cmd.length() > 0 ? cmd : String("(cho phan hoi)")));
        return false;
      }
    }
    if (abortOnAlarm && phoneAlertDue()) {
      if (outResponse) *outResponse = resp;
      Serial.println("[HTTP4G] Ngat cho phan hoi vi co canh bao SMS/goi can xu ly ngay: " + (cmd.length() > 0 ? cmd : String("(cho phan hoi)")));
      return false;
    }
    delay(10);
  }
  if (outResponse) *outResponse = resp;
  Serial.println("[HTTP4G] Timeout cho lenh: " + (cmd.length() > 0 ? cmd : String("(cho phan hoi)")));
  return false;
}
void http4gCleanupSession() {
  sim.println("AT+HTTPTERM");
  delay(300);
  http4gFlushInput();
}
const unsigned long CALL_RING_TIMEOUT_MS        = 45000UL;
const unsigned long CALL_NO_INFO_TIMEOUT_MS     = 15000UL;
const unsigned long CALL_POLL_INTERVAL_MS       = 1000UL;
const unsigned long CALL_HANGUP_AFTER_ANSWER_MS = 5000UL;
const unsigned long CALL_REDIAL_INTERVAL_MS     = 10UL * 60UL * 1000UL;
int parseOutgoingCallState(const String &resp) {
  int pos = 0;
  while (true) {
    int idx = resp.indexOf("+CLCC:", pos);
    if (idx < 0) return -1;
    int eol = resp.indexOf('\n', idx);
    String line = (eol < 0) ? resp.substring(idx) : resp.substring(idx, eol);
    pos = idx + 6;
    int c1 = line.indexOf(',');
    int c2 = (c1 < 0) ? -1 : line.indexOf(',', c1 + 1);
    int c3 = (c2 < 0) ? -1 : line.indexOf(',', c2 + 1);
    if (c1 < 0 || c2 < 0 || c3 < 0) continue;
    int dir = line.substring(c1 + 1, c2).toInt();
    int stat = line.substring(c2 + 1, c3).toInt();
    if (dir == 0) return stat;
  }
}
bool g_callNotPlaced = false;
bool callPhoneAndWaitAnswer() {
  g_callNotPlaced = false;
  if (!waitModemRegistered(15000UL)) {
    Serial.println("[GOI] Bo qua lan nay: modem chua dang ky mang.");
    g_callNotPlaced = true;
    return false;
  }
  http4gFlushInput();
  Serial.println("[GOI] Dang quay so " + String(PHONE_NUMBER_INTL) + " (CSQ=" + String(modemCsq()) + ")...");
  String dialResp = atTalk(String("ATD") + PHONE_NUMBER_INTL + ";", 8000, "OK", "ERROR");
  if (dialResp.indexOf("ERROR") >= 0 || dialResp.indexOf("NO CARRIER") >= 0 ||
      dialResp.indexOf("BUSY") >= 0 || dialResp.indexOf("NO ANSWER") >= 0) {
    Serial.println("[GOI] Modem tu choi/khong goi duoc (xem dong [AT] ATD ben tren: +CME ERROR / NO CARRIER / BUSY).");
    g_callNotPlaced = true;
    sim.println("ATH");
    delay(500);
    http4gFlushInput();
    return false;
  }
  unsigned long startAt = millis();
  bool answered = false;
  bool sawCall = false;
  uint8_t missCount = 0;
  while (millis() - startAt < CALL_RING_TIMEOUT_MS) {
    delay(CALL_POLL_INTERVAL_MS);
    String resp;
    g_uartDiscard = "";
    bool ok = http4gSendAndWait("AT+CLCC", "OK", 1500, &resp);
    int stat = ok ? parseOutgoingCallState(resp) : -1;
    if (stat == 0) {
      answered = true;
      break;
    }
    String seen = g_uartDiscard + resp;
    seen.trim();
    if (seen.indexOf("NO CARRIER") >= 0 || seen.indexOf("BUSY") >= 0 || seen.indexOf("NO ANSWER") >= 0) {
      Serial.println("[GOI] Cuoc goi ket thuc, ly do: " + seen);
      break;
    }
    if (stat > 0) {
      sawCall = true;
      missCount = 0;
    } else {
      missCount++;
      if (sawCall && missCount >= 2) {
        Serial.println("[GOI] Cuoc goi da ket thuc ma chua nghe may.");
        break;
      }
      if (!sawCall && millis() - startAt >= CALL_NO_INFO_TIMEOUT_MS) {
        Serial.println("[GOI] Khong doc duoc trang thai cuoc goi sau 15 s -> cup may.");
        break;
      }
    }
  }
  if (answered) {
    Serial.println("[GOI] Co nguoi nghe may (AT+CLCC stat=0).");
    delay(CALL_HANGUP_AFTER_ANSWER_MS);
  }
  sim.println("ATH");
  delay(500);
  http4gFlushInput();
  if (!answered) Serial.println("[GOI] Chua co nguoi nghe may (hoac khong xac dinh duoc).");
  return answered;
}
bool phoneCallAnswered = false;
bool phoneRedialPending = false;
unsigned long phoneNextRedialAt = 0;
bool phoneSmsDone = true;
uint8_t phoneSmsRetries = 0;
unsigned long phoneNextSmsRetryAt = 0;
uint8_t phoneAlarmReasonSaved = ALARM_REASON_THRESHOLD;
const unsigned long PHONE_SMS_RETRY_MS = 120000UL;
const uint8_t PHONE_SMS_MAX_RETRIES    = 10;
String phoneAlertText(uint8_t reason) {
  if (reason == ALARM_REASON_BLIND_ZONE) {
    return "CANH BAO! Muc nuoc vuot nguong - nuoc da dang vao vung mu cam bien (cach cam bien duoi 0.25 m).";
  }
  return "CANH BAO! Muc nuoc vuot nguong.";
}
bool phoneAlertDue() {
  if (alarmTriggerRequested) return true;
  if (!phoneEpisodeActive) return false;
  unsigned long now = millis();
  if (!phoneSmsDone && phoneSmsRetries < PHONE_SMS_MAX_RETRIES && (long)(now - phoneNextSmsRetryAt) >= 0) return true;
  if (!phoneCallAnswered && phoneRedialPending && (long)(now - phoneNextRedialAt) >= 0) return true;
  return false;
}
void handlePhoneAlerts() {
  if (alarmTriggerRequested) {
    alarmTriggerRequested = false;
    uint8_t reason = alarmReason;
    phoneAlarmReasonSaved = reason;
    phoneCallAnswered = false;
    phoneRedialPending = false;
    phoneSmsDone = false;
    phoneSmsRetries = 0;
    phoneNextSmsRetryAt = 0;
    Serial.println("[CANH BAO] Mo dot moi! Dang gui SMS va goi dien...");
    phoneSmsDone = sendSMS(phoneAlertText(reason));
    if (!phoneSmsDone) {
      phoneNextSmsRetryAt = millis() + PHONE_SMS_RETRY_MS;
      Serial.println("[CANH BAO] SMS CHUA gui duoc - van tiep tuc GOI DIEN, se thu gui lai SMS sau 2 phut.");
    }
    if (callPhoneAndWaitAnswer()) {
      phoneCallAnswered = true;
    } else if (phoneEpisodeActive) {
      phoneRedialPending = true;
      phoneNextRedialAt = millis() + (g_callNotPlaced ? PHONE_SMS_RETRY_MS : CALL_REDIAL_INTERVAL_MS);
    }
    return;
  }
  if (!phoneEpisodeActive) {
    phoneCallAnswered = false;
    phoneRedialPending = false;
    phoneSmsDone = true;
    return;
  }
  if (!phoneSmsDone && phoneSmsRetries < PHONE_SMS_MAX_RETRIES && (long)(millis() - phoneNextSmsRetryAt) >= 0) {
    phoneSmsRetries++;
    Serial.println("[CANH BAO] Thu gui lai SMS (lan " + String(phoneSmsRetries) + "/" + String(PHONE_SMS_MAX_RETRIES) + ")...");
    phoneSmsDone = sendSMS(phoneAlertText(phoneAlarmReasonSaved));
    if (!phoneSmsDone) phoneNextSmsRetryAt = millis() + PHONE_SMS_RETRY_MS;
  }
  if (!phoneCallAnswered && phoneRedialPending && (long)(millis() - phoneNextRedialAt) >= 0) {
    Serial.println("[CANH BAO] Dot van mo, chua co nguoi nghe may -> goi lai (khong gui SMS moi).");
    if (callPhoneAndWaitAnswer()) {
      phoneCallAnswered = true;
      phoneRedialPending = false;
    } else if (phoneEpisodeActive) {
      phoneNextRedialAt = millis() + (g_callNotPlaced ? PHONE_SMS_RETRY_MS : CALL_REDIAL_INTERVAL_MS);
    } else {
      phoneRedialPending = false;
    }
  }
}
int httpsRequestAT(const char *method, const String &url,
                    const String &extraHeader, const String &jsonBody,
                    String *outBody = nullptr) {
  http4gCleanupSession();
  if (!http4gSendAndWait("AT+HTTPINIT", "OK", HTTP_AT_CMD_TIMEOUT_MS)) {
    Serial.println("[HTTP4G] AT+HTTPINIT that bai.");
    return -1;
  }
  http4gSendAndWait("AT+HTTPPARA=\"CID\",1", "OK", HTTP_AT_CMD_TIMEOUT_MS);
  String urlCmd = "AT+HTTPPARA=\"URL\",\"" + url + "\"";
  if (!http4gSendAndWait(urlCmd, "OK", HTTP_AT_CMD_TIMEOUT_MS)) {
    Serial.println("[HTTP4G] AT+HTTPPARA URL that bai.");
    http4gCleanupSession();
    return -1;
  }
  if (jsonBody.length() > 0) {
    http4gSendAndWait("AT+HTTPPARA=\"CONTENT\",\"application/json\"", "OK", HTTP_AT_CMD_TIMEOUT_MS);
  }
  if (extraHeader.length() > 0) {
    String userdataCmd = "AT+HTTPPARA=\"USERDATA\",\"" + extraHeader + "\"";
    http4gSendAndWait(userdataCmd, "OK", HTTP_AT_CMD_TIMEOUT_MS);
  }
  if (jsonBody.length() > 0) {
    String dataCmd = "AT+HTTPDATA=" + String(jsonBody.length()) + ",10000";
    if (!http4gSendAndWait(dataCmd, "DOWNLOAD", HTTP_AT_CMD_TIMEOUT_MS)) {
      Serial.println("[HTTP4G] AT+HTTPDATA khong nhan duoc DOWNLOAD.");
      http4gCleanupSession();
      return -1;
    }
    http4gFlushInput();
    sim.print(jsonBody);
    http4gSendAndWait("", "OK", HTTP_AT_CMD_TIMEOUT_MS);
  }
  int methodCode = (strcmp(method, "GET") == 0) ? 0 : 1;
  String actionCmd = "AT+HTTPACTION=" + String(methodCode);
  String actionResp;
  if (!http4gSendAndWait(actionCmd, "+HTTPACTION:", HTTP_AT_ACTION_TIMEOUT_MS, &actionResp, true)) {
    Serial.println("[HTTP4G] AT+HTTPACTION khong nhan duoc phan hoi (mat mang/timeout).");
    http4gCleanupSession();
    return -1;
  }
  delay(200);
  while (sim.available()) {
    actionResp += (char)sim.read();
  }
  int idx = actionResp.indexOf("+HTTPACTION:");
  int httpStatus = -1;
  int dataLen = 0;
  if (idx != -1) {
    String line = actionResp.substring(idx);
    int firstComma = line.indexOf(',');
    int secondComma = line.indexOf(',', firstComma + 1);
    if (firstComma != -1 && secondComma != -1) {
      httpStatus = line.substring(firstComma + 1, secondComma).toInt();
      int endLine = line.indexOf('\r', secondComma);
      if (endLine == -1) endLine = line.length();
      dataLen = line.substring(secondComma + 1, endLine).toInt();
    }
  }
  if (outBody != nullptr && dataLen > 0) {
    String readCmd = "AT+HTTPREAD=0," + String(dataLen);
    String readResp;
    if (http4gSendAndWait(readCmd, "+HTTPREAD:", HTTP_AT_CMD_TIMEOUT_MS, &readResp)) {
      unsigned long readStart = millis();
      while (millis() - readStart < 3000UL && readResp.indexOf("+HTTPREAD: 0") == -1) {
        while (sim.available()) {
          readResp += (char)sim.read();
        }
        delay(10);
      }
      int hdr = readResp.indexOf("+HTTPREAD:");
      int bodyStart = (hdr == -1) ? -1 : readResp.indexOf('\n', hdr);
      if (bodyStart != -1) {
        bodyStart += 1;
        int endRead = readResp.indexOf("\r\n+HTTPREAD:", bodyStart);
        int endOk = readResp.indexOf("\r\nOK", bodyStart);
        int bodyEnd = readResp.length();
        if (endRead != -1 && endRead < bodyEnd) bodyEnd = endRead;
        if (endOk != -1 && endOk < bodyEnd) bodyEnd = endOk;
        if (bodyEnd > bodyStart) {
          *outBody = readResp.substring(bodyStart, bodyEnd);
          outBody->trim();
        }
      }
    }
  }
  http4gCleanupSession();
  if (httpStatus > 0) {
    Serial.println("[HTTP4G] " + String(method) + " " + url + " -> HTTP " + String(httpStatus));
  } else {
    Serial.println("[HTTP4G] Khong doc duoc ma HTTP hop le tu phan hoi modem.");
  }
  return httpStatus;
}
int atWaitAny(const String &cmd, unsigned long timeoutMs, const char *okTag, const char *okTag2,
              const char *failPrefix, String &out) {
  while (sim.available()) sim.read();
  if (cmd.length()) sim.println(cmd);
  out = "";
  unsigned long t0 = millis();
  while (millis() - t0 < timeoutMs) {
    while (sim.available()) out += (char)sim.read();
    if (okTag && out.indexOf(okTag) >= 0) return 1;
    if (okTag2 && out.indexOf(okTag2) >= 0) return 1;
    if (failPrefix) {
      int j = out.indexOf(failPrefix);
      int pl = (int)strlen(failPrefix);
      if (j >= 0 && (int)out.length() > j + pl && out[j + pl] != '0') return 0;
    }
    if (out.indexOf("ERROR") >= 0) return 0;
    if (phoneAlertDue()) {
      Serial.println("[MANG] Ngat buoc cho '" + cmd + "' vi co canh bao SMS/goi can xu ly ngay.");
      return -1;
    }
    delay(20);
  }
  return 0;
}
bool dataIsOpenQuiet() {
  String r = atCore("AT+NETOPEN?", 2000, false);
  int i = r.indexOf("+NETOPEN:");
  if (i < 0) return false;
  return r.substring(i + 9).toInt() == 1;
}
bool modemLinkUpQuiet() {
  return modemRegisteredQuiet() && dataIsOpenQuiet();
}
bool modemDataConnect(const char *apn, const char *user, const char *pwd, bool &interrupted) {
  interrupted = false;
  if (dataIsOpenQuiet()) return true;
  if (user && strlen(user) > 0) {
    atTalk(String("AT+CGAUTH=1,0,\"") + (pwd ? pwd : "") + "\",\"" + user + "\"", 3000);
  }
  atTalk(String("AT+CGDCONT=1,\"IP\",\"") + apn + "\",\"0.0.0.0\",0,0", 3000);
  atTalk("AT+CIPMODE=0", 2000);
  atTalk("AT+CIPSENDMODE=0", 2000);
  atTalk("AT+CIPCCFG=10,0,0,0,1,0,75000", 2000);
  atTalk("AT+CIPTIMEOUT=75000,15000,15000", 2000);
  String out;
  int r = atWaitAny("AT+CGACT=1,1", 30000UL, "OK", nullptr, nullptr, out);
  out.trim();
  Serial.println("[MANG] AT+CGACT=1,1 -> " + out);
  if (r < 0) { interrupted = true; return false; }
  if (r == 0) return false;
  r = atWaitAny("AT+NETOPEN", 75000UL, "+NETOPEN: 0", "already opened", "+NETOPEN: ", out);
  out.trim();
  Serial.println("[MANG] AT+NETOPEN -> " + out);
  if (r < 0) { interrupted = true; return false; }
  return r == 1;
}
bool modemInitDone = false;
unsigned long lastModemInitTryAt = 0;
bool initModem(int maxAttempts = 5) {
  Serial.println("Dang khoi dong modem A7680C...");
  static bool uartStarted = false;
  if (!uartStarted) {
    uartStarted = true;
    sim.setRxBufferSize(1024);
    sim.begin(115200, SERIAL_8N1, SIM_RX, SIM_TX);
  }
  bool simReady = false;
  for (int attempt = 1; attempt <= maxAttempts && !simReady; attempt++) {
    delay(2000);
    if (!modem.testAT(3000)) {
      Serial.println("Modem khong phan hoi AT (lan " + String(attempt) + "/" + String(maxAttempts) + ") - kiem tra day cap/nguon SIM A7680C.");
      continue;
    }
    atTalk("ATE0", 1000);
    atTalk("AT+CMEE=2", 1000);
    atTalk("ATI", 3000);
    String cpinResp = atTalk("AT+CPIN?", 8000);
    if (cpinResp.indexOf("+CPIN: READY") >= 0) { simReady = true; break; }
    Serial.println("SIM chua san sang (lan " + String(attempt) + "/" + String(maxAttempts) + ") - kiem tra da lap SIM dung chua, co bi khoa PIN khong. Phan hoi: " + cpinResp);
  }
  if (!simReady) return false;
  Serial.println("SIM san sang.");
  modemDiagnostics();
  http4gSendAndWait("AT+CTZU=1", "OK", 3000);
  return true;
}
unsigned long lastModemRetryAt = 0;
uint8_t modemFailStreak = 0;
uint16_t regFailStreak = 0;
uint8_t  dataFailStreak = 0;
unsigned long nextDataTryAt = 0;
unsigned long dataRetryDelayMs() {
  uint8_t sft = dataFailStreak <= 1 ? 0 : (dataFailStreak - 1 > 4 ? 4 : dataFailStreak - 1);
  unsigned long d = 60000UL << sft;
  return d > 600000UL ? 600000UL : d;
}
bool ensureModemConnected() {
  if (!modemInitDone && (lastModemInitTryAt == 0 || millis() - lastModemInitTryAt >= 60000UL)) {
    lastModemInitTryAt = millis();
    modemInitDone = initModem(1);
  }
  if (!modemRegisteredQuiet()) {
    regFailStreak++;
    if (regFailStreak == 1 || regFailStreak % 24 == 0) {
      Serial.println("[MANG] Modem CHUA dang ky mang LTE (lan " + String(regFailStreak) + "). Chan doan:");
      modemDiagnostics();
    }
    if (regFailStreak % 120 == 60) {
      Serial.println("[MANG] Khoi dong lai phan vo tuyen (AT+CFUN=0/1) - chua kiem chung tren A7680C.");
      atTalk("AT+CFUN=0", 8000);
      delay(1000);
      atTalk("AT+CFUN=1", 8000);
    }
    return false;
  }
  if (regFailStreak > 0) {
    Serial.println("[MANG] Modem da dang ky mang LTE.");
    regFailStreak = 0;
  }
  if (dataIsOpenQuiet()) {
    dataFailStreak = 0;
    nextDataTryAt = 0;
    return true;
  }
  if (nextDataTryAt != 0 && (long)(millis() - nextDataTryAt) < 0) return false;
  Serial.println("[MANG] Da dang ky mang, dang mo data (APN: " + String(APN_NAME) + ")...");
  bool interrupted = false;
  if (modemDataConnect(APN_NAME, APN_USER, APN_PASS, interrupted)) {
    Serial.println("Da ket noi mang 4G + data thanh cong.");
    dataFailStreak = 0;
    nextDataTryAt = 0;
    return true;
  }
  if (interrupted) {
    nextDataTryAt = millis() + 10000UL;
    return false;
  }
  if (dataFailStreak < 250) dataFailStreak++;
  unsigned long d = dataRetryDelayMs();
  nextDataTryAt = millis() + d;
  Serial.println("[MANG] Da dang ky mang nhung MO DATA THAT BAI (SIM khong co goi data / sai APN?) - SMS va goi dien van hoat dong binh thuong. Thu lai data sau " +
                 String(d / 1000UL) + " s.");
  return false;
}
void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Dang ket noi WiFi (du phong)");
  unsigned long startAttempt = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startAttempt < 15000UL && !phoneAlertDue()) {
    delay(500);
    Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWiFi du phong da ket noi, IP: " + WiFi.localIP().toString());
    configTime(GMT_OFFSET_SEC, DAYLIGHT_OFFSET_SEC, NTP_SERVER);
    Serial.println("Da yeu cau dong bo gio NTP qua WiFi (may chu: " + String(NTP_SERVER) + ").");
  } else {
    Serial.println("\nKhong ket noi duoc WiFi du phong.");
  }
}
unsigned long lastWifiRetryAt = 0;
void updateTransportState() {
  bool wifiIsCurrent = false;
#if ENABLE_WIFI_FALLBACK
  wifiIsCurrent = (currentTransport == TRANSPORT_WIFI);
#endif
  if (wifiIsCurrent) {
    if (WiFi.status() == WL_CONNECTED) {
      return;
    }
    Serial.println("[TRUYEN TAI] WiFi vua mat ket noi -> bat dau do lai duong truyen...");
    currentTransport = TRANSPORT_NONE;
  } else if (currentTransport == TRANSPORT_4G) {
    if (modemLinkUpQuiet()) {
      return;
    }
    Serial.println("[TRUYEN TAI] 4G vua mat ket noi -> bat dau do lai duong truyen...");
    currentTransport = TRANSPORT_NONE;
  }
#if ENABLE_WIFI_FALLBACK
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("[TRUYEN TAI] WiFi san sang -> dung WiFi.");
    currentTransport = TRANSPORT_WIFI;
    return;
  }
  if (lastWifiRetryAt == 0 || millis() - lastWifiRetryAt >= WIFI_RETRY_COOLDOWN_MS) {
    lastWifiRetryAt = millis();
    Serial.println("[TRUYEN TAI] Dang thu ket noi WiFi...");
    connectWiFi();
    if (WiFi.status() == WL_CONNECTED) {
      currentTransport = TRANSPORT_WIFI;
      Serial.println("[TRUYEN TAI] WiFi ket noi thanh cong -> dung WiFi.");
      return;
    }
    Serial.println("[TRUYEN TAI] WiFi khong ket noi duoc lan nay, chuyen sang xet 4G...");
  }
#endif
  bool modemOk = ensureModemConnected();
  if (modemOk) {
    Serial.println("[TRUYEN TAI] Khong co WiFi, 4G san sang -> dung 4G.");
    currentTransport = TRANSPORT_4G;
    return;
  }
  currentTransport = TRANSPORT_NONE;
}
WiFiClientSecure& getWifiClient() {
  static WiFiClientSecure wifiSecureClient;
  wifiSecureClient.setInsecure();
  return wifiSecureClient;
}
uint64_t uptimeMs() {
  return (uint64_t)(esp_timer_get_time() / 1000LL);
}
bool isClockValid() {
  return time(nullptr) >= VALID_EPOCH_MIN;
}
uint32_t ageSecOf(uint64_t measuredAtUptimeMs) {
  uint64_t nowUp = uptimeMs();
  if (nowUp <= measuredAtUptimeMs) return 0;
  return (uint32_t)((nowUp - measuredAtUptimeMs + 500ULL) / 1000ULL);
}
bool timestampForUptime(uint64_t measuredAtUptimeMs, String &out) {
  if (!isClockValid()) {
    out = "N/A";
    return false;
  }
  time_t t = time(nullptr) - (time_t)ageSecOf(measuredAtUptimeMs);
  struct tm tmv;
  localtime_r(&t, &tmv);
  char buf[25];
  strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tmv);
  out = String(buf);
  return true;
}
bool syncClockFromModem() {
  if (!modemRegisteredQuiet()) return false;
  int year, month, day, hour, minute, second;
  float timezone;
  if (!modem.getNetworkTime(&year, &month, &day, &hour, &minute, &second, &timezone)) {
    return false;
  }
  if (year < 2024) {
    return false;
  }
  struct tm t = {};
  t.tm_year  = year - 1900;
  t.tm_mon   = month - 1;
  t.tm_mday  = day;
  t.tm_hour  = hour;
  t.tm_min   = minute;
  t.tm_sec   = second;
  t.tm_isdst = 0;
  time_t epoch = mktime(&t);
  if (MODEM_TIME_IS_UTC) epoch += GMT_OFFSET_SEC;
  struct timeval tv = { epoch, 0 };
  settimeofday(&tv, nullptr);
  char buf[25];
  struct tm chk;
  localtime_r(&epoch, &chk);
  strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &chk);
  Serial.println("[DONG HO] Da dat gio tu mang di dong: " + String(buf));
  return true;
}
void maintainClock() {
  static unsigned long lastAttemptAt = 0;
  static unsigned long lastModemSyncAt = 0;
  static bool reportedValid = false;
  bool valid = isClockValid();
  if (!valid) {
    if (lastAttemptAt == 0 || millis() - lastAttemptAt >= CLOCK_RETRY_MS) {
      lastAttemptAt = millis();
      if (syncClockFromModem()) lastModemSyncAt = millis();
      valid = isClockValid();
    }
  } else if (currentTransport == TRANSPORT_4G &&
             (lastModemSyncAt == 0 || millis() - lastModemSyncAt >= CLOCK_RESYNC_MS)) {
    lastModemSyncAt = millis();
    syncClockFromModem();
  }
  if (valid && !reportedValid) {
    reportedValid = true;
    Serial.println("[DONG HO] Da co gio thuc. " + String(pendingCount) +
                   " diem do trong hang doi se duoc gan gio theo uptime khi gui bu.");
  }
}
void sendWaterLevelToFirebase(float level, const String &timestamp, uint32_t ageSec) {
  String url = String(FIREBASE_HOST) + String(STATION_PATH) + "/FloodSystem.json";
  publishSeq++;
  String payload = "{\"WaterLevel\":" + String(level, 2) +
                    ",\"LastUpdate\":\"" + timestamp + "\"" +
                    ",\"AgeSec\":" + String(ageSec) +
                    ",\"Seq\":" + String(publishSeq) +
                    ",\"IntervalSec\":" + String((unsigned long)appliedIntervalSec) +
                    ",\"UpdatedAt\":{\".sv\":\"timestamp\"}}";
  if (currentTransport == TRANSPORT_WIFI) {
    HTTPClient http;
    if (!http.begin(getWifiClient(), url)) {
      Serial.println("Khong khoi tao duoc ket noi FloodSystem (WiFi).");
      return;
    }
    http.addHeader("Content-Type", "application/json");
    int httpCode = http.sendRequest("PATCH", payload);
    if (httpCode > 0) {
      Serial.println("Da cap nhat FloodSystem (WiFi), ma HTTP: " + String(httpCode));
    } else {
      Serial.println("Loi cap nhat FloodSystem (WiFi): " + http.errorToString(httpCode));
    }
    http.end();
    return;
  }
  int httpCode = httpsRequestAT("POST", url, "X-HTTP-Method-Override: PATCH", payload);
  if (httpCode > 0) {
    Serial.println("Da cap nhat FloodSystem (4G), ma HTTP: " + String(httpCode));
  } else {
    Serial.println("Loi cap nhat FloodSystem (4G).");
  }
}
bool pushMeasurementToFirebase(float level, const String &timestamp, uint32_t ageSec) {
  String url = String(FIREBASE_HOST) + String(STATION_PATH) + "/Measurement.json";
  String payload = "{\"WaterLevel\":" + String(level, 2) +
                    ",\"Timestamp\":\"" + timestamp + "\"" +
                    ",\"AgeSec\":" + String(ageSec) +
                    ",\"ServerTs\":{\".sv\":\"timestamp\"}}";
  if (currentTransport == TRANSPORT_WIFI) {
    HTTPClient http;
    if (!http.begin(getWifiClient(), url)) {
      Serial.println("Khong khoi tao duoc ket noi Measurement (WiFi).");
      return false;
    }
    http.addHeader("Content-Type", "application/json");
    int httpCode = http.POST(payload);
    bool ok = (httpCode > 0 && httpCode < 300);
    if (httpCode > 0) {
      Serial.println("Da luu Measurement (WiFi), ma HTTP: " + String(httpCode));
    } else {
      Serial.println("Loi luu Measurement (WiFi): " + http.errorToString(httpCode));
    }
    http.end();
    return ok;
  }
  int httpCode = httpsRequestAT("POST", url, "", payload);
  bool ok = (httpCode > 0 && httpCode < 300);
  if (httpCode > 0) {
    Serial.println("Da luu Measurement (4G), ma HTTP: " + String(httpCode));
  } else {
    Serial.println("Loi luu Measurement (4G).");
  }
  return ok;
}
void queueMeasurement(float distance, uint64_t measuredAtUptimeMs) {
  if (pendingCount < PENDING_QUEUE_SIZE) {
    uint16_t idx = (uint16_t)((pendingHead + pendingCount) % PENDING_QUEUE_SIZE);
    pendingQueue[idx].distance = distance;
    pendingQueue[idx].measuredAtUptimeMs = measuredAtUptimeMs;
    pendingCount++;
    Serial.println("[HANG DOI] Da luu tam 1 diem do (mat mang), dang cho: " + String(pendingCount));
  } else {
    pendingQueue[pendingHead].distance = distance;
    pendingQueue[pendingHead].measuredAtUptimeMs = measuredAtUptimeMs;
    pendingHead = (uint16_t)((pendingHead + 1) % PENDING_QUEUE_SIZE);
    Serial.println("[HANG DOI] Hang doi day, da bo diem cu nhat de luu diem moi.");
  }
}
bool sendOldestPendingMeasurement() {
  if (pendingCount == 0) return true;
  const PendingMeasurement &oldest = pendingQueue[pendingHead];
  String ts;
  timestampForUptime(oldest.measuredAtUptimeMs, ts);
  uint32_t ageSec = ageSecOf(oldest.measuredAtUptimeMs);
  Serial.println("[HANG DOI] Gui bu diem do cach day " + String(ageSec) + " s, Timestamp = " + ts);
  bool ok = pushMeasurementToFirebase(oldest.distance, ts, ageSec);
  if (!ok) {
    Serial.println("[HANG DOI] Gui bu that bai, se thu lai sau. Con " + String(pendingCount) + " diem cho.");
    return false;
  }
  pendingHead = (uint16_t)((pendingHead + 1) % PENDING_QUEUE_SIZE);
  pendingCount--;
  Serial.println("[HANG DOI] Da gui bu 1 diem, con lai " + String(pendingCount) + " diem cho.");
  return true;
}
const char* SHEETS_URL   = "https://script.google.com/macros/s/DAN_ID_TRIEN_KHAI_VAO_DAY/exec";
const char* SHEETS_TOKEN = "";
#define SHEETS_QUEUE_SIZE 1000
const uint8_t  SHEETS_BATCH_MAX            = 10;
const unsigned long SHEETS_RETRY_MIN_MS    = 15000UL;
const unsigned long SHEETS_RETRY_MAX_MS    = 120000UL;
const int32_t  SHEETS_HTTP_CONNECT_TIMEOUT_MS = 5000;
const uint16_t SHEETS_HTTP_TIMEOUT_MS      = 10000;
struct SheetsRecord {
  float    distance;
  uint64_t measuredAtUptimeMs;
};
SheetsRecord sheetsQueue[SHEETS_QUEUE_SIZE];
uint16_t sheetsHead  = 0;
uint16_t sheetsCount = 0;
unsigned long sheetsNextTryAt = 0;
unsigned long sheetsRetryDelayMs = SHEETS_RETRY_MIN_MS;
uint32_t sheetsSentTotal = 0, sheetsFailTotal = 0, sheetsDroppedTotal = 0;
bool sheetsNoUrlWarned = false;
bool sheetsConfigured() {
  static const char PREFIX[] = "https://script.google.com/";
  return strncmp(SHEETS_URL, PREFIX, sizeof(PREFIX) - 1) == 0 && strstr(SHEETS_URL, "DAN_ID_TRIEN_KHAI") == nullptr;
}
String sheetsStationId() {
  const char *slash = strrchr(STATION_PATH, '/');
  return String(slash ? slash + 1 : STATION_PATH);
}
void sheetsEnqueue(float distance, uint64_t measuredAtUptimeMs) {
  if (!sheetsConfigured()) {
    if (!sheetsNoUrlWarned) {
      sheetsNoUrlWarned = true;
      Serial.println("[SHEETS] CHUA dien SHEETS_URL (van la gia tri mau) -> KHONG gui len Google Sheets.");
    }
    return;
  }
  if (sheetsCount < SHEETS_QUEUE_SIZE) {
    uint16_t idx = (uint16_t)((sheetsHead + sheetsCount) % SHEETS_QUEUE_SIZE);
    sheetsQueue[idx].distance = distance;
    sheetsQueue[idx].measuredAtUptimeMs = measuredAtUptimeMs;
    sheetsCount++;
  } else {
    sheetsQueue[sheetsHead].distance = distance;
    sheetsQueue[sheetsHead].measuredAtUptimeMs = measuredAtUptimeMs;
    sheetsHead = (uint16_t)((sheetsHead + 1) % SHEETS_QUEUE_SIZE);
    sheetsDroppedTotal++;
    Serial.println("[SHEETS] Hang doi day (" + String(SHEETS_QUEUE_SIZE) + "), da bo diem cu nhat de luu diem moi.");
  }
}
String sheetsBuildPayload(uint16_t n) {
  String p;
  p.reserve(96 + (size_t)n * 56);
  p += "{\"station\":\"";
  p += sheetsStationId();
  p += "\"";
  if (SHEETS_TOKEN[0] != '\0') { p += ",\"token\":\""; p += SHEETS_TOKEN; p += "\""; }
  p += ",\"records\":[";
  for (uint16_t i = 0; i < n; i++) {
    const SheetsRecord &r = sheetsQueue[(sheetsHead + i) % SHEETS_QUEUE_SIZE];
    String ts;
    bool haveClock = timestampForUptime(r.measuredAtUptimeMs, ts);
    if (i > 0) p += ",";
    p += "{\"ts\":\"";
    if (haveClock) p += ts;
    p += "\",\"age\":";
    p += String((unsigned long)ageSecOf(r.measuredAtUptimeMs));
    p += ",\"d\":";
    p += String(r.distance, 2);
    p += "}";
  }
  p += "]}";
  return p;
}
bool sheetsPostBatch(const String &payload) {
  const String url = String(SHEETS_URL);
  if (currentTransport == TRANSPORT_WIFI) {
    WiFiClientSecure &wc = getWifiClient();
    wc.stop();
    HTTPClient http;
    http.setReuse(false);
    http.setConnectTimeout(SHEETS_HTTP_CONNECT_TIMEOUT_MS);
    http.setTimeout(SHEETS_HTTP_TIMEOUT_MS);
    if (!http.begin(wc, url)) {
      Serial.println("[SHEETS] Khong khoi tao duoc ket noi (WiFi).");
      return false;
    }
    static const char *headerKeys[] = { "Location" };
    http.collectHeaders(headerKeys, 1);
    http.addHeader("Content-Type", "application/json");
    int code = http.POST(payload);
    String location = http.header("Location");
    http.end();
    wc.stop();
    if (code <= 0) {
      Serial.println("[SHEETS] Loi gui (WiFi): " + http.errorToString(code));
      return false;
    }
    if (code >= 300 && code < 400 && location.indexOf("accounts.google.com") >= 0) {
      Serial.println("[SHEETS] Apps Script chuyen toi trang DANG NHAP Google (HTTP " + String(code) +
                     "): Web App chua deploy voi 'Who has access: Anyone' hoac URL sai.");
      return false;
    }
    bool ok = (code >= 200 && code < 400);
    Serial.println("[SHEETS] WiFi, ma HTTP: " + String(code) + (ok ? " (da nhan)" : " (LOI)"));
    return ok;
  }
  int code = httpsRequestAT("POST", url, "", payload);
  bool ok = (code >= 200 && code < 400);
  Serial.println("[SHEETS] 4G, ma HTTP: " + String(code) + (ok ? " (da nhan)" : " (LOI)"));
  return ok;
}
void sheetsStep() {
  static TransportMode lastTransport = TRANSPORT_NONE;
  if (!sheetsConfigured() || sheetsCount == 0) { lastTransport = currentTransport; return; }
  if (currentTransport == TRANSPORT_NONE) { lastTransport = TRANSPORT_NONE; return; }
  if (lastTransport == TRANSPORT_NONE) {
    sheetsNextTryAt = millis();
    sheetsRetryDelayMs = SHEETS_RETRY_MIN_MS;
  }
  lastTransport = currentTransport;
  if ((long)(millis() - sheetsNextTryAt) < 0) return;
  if (phoneAlertDue()) return;
  uint16_t n = sheetsCount < SHEETS_BATCH_MAX ? sheetsCount : SHEETS_BATCH_MAX;
  String payload = sheetsBuildPayload(n);
  unsigned long t0 = millis();
  bool ok = sheetsPostBatch(payload);
  unsigned long took = millis() - t0;
  if (ok) {
    sheetsHead = (uint16_t)((sheetsHead + n) % SHEETS_QUEUE_SIZE);
    sheetsCount = (uint16_t)(sheetsCount - n);
    sheetsSentTotal += n;
    sheetsRetryDelayMs = SHEETS_RETRY_MIN_MS;
    sheetsNextTryAt = millis();
    Serial.println("[SHEETS] Da gui " + String(n) + " diem (" + String(took) + " ms), con " + String(sheetsCount) +
                   " cho; tong da gui " + String(sheetsSentTotal));
  } else {
    sheetsFailTotal++;
    sheetsNextTryAt = millis() + sheetsRetryDelayMs;
    Serial.println("[SHEETS] Gui THAT BAI (" + String(took) + " ms), giu " + String(sheetsCount) + " diem, thu lai sau " +
                   String(sheetsRetryDelayMs / 1000UL) + " s (tong so lan that bai: " + String(sheetsFailTotal) + ").");
    sheetsRetryDelayMs = sheetsRetryDelayMs * 2 > SHEETS_RETRY_MAX_MS ? SHEETS_RETRY_MAX_MS : sheetsRetryDelayMs * 2;
  }
}
struct ConfigBlob {
  uint32_t magic;
  uint32_t intervalSec;
  float    d1, d2, d3;
  uint32_t crc;
};
const uint32_t CONFIG_BLOB_MAGIC = 0xF10D0005UL;
const char*    CONFIG_NVS_NAMESPACE = "floodcfg";
const char*    CONFIG_NVS_KEY       = "cfg";
uint32_t crc32Bytes(const uint8_t *data, size_t len) {
  uint32_t crc = 0xFFFFFFFFUL;
  for (size_t i = 0; i < len; i++) {
    crc ^= data[i];
    for (uint8_t b = 0; b < 8; b++) {
      crc = (crc & 1) ? ((crc >> 1) ^ 0xEDB88320UL) : (crc >> 1);
    }
  }
  return ~crc;
}
bool configIsValid(uint32_t intervalSec, float d1, float d2, float d3) {
  if (intervalSec < MIN_INTERVAL_SEC || intervalSec > MAX_INTERVAL_SEC) return false;
  if (!(d3 >= MIN_THRESHOLD_DIST_M)) return false;
  if (!(d2 > d3 && d1 > d2)) return false;
  if (d1 > 100.0f) return false;
  return true;
}
bool loadConfigFromFlash() {
  Preferences prefs;
  if (!prefs.begin(CONFIG_NVS_NAMESPACE, false)) {
    Serial.println("[FLASH] Khong mo duoc NVS - dung gia tri mac dinh.");
    return false;
  }
  ConfigBlob blob;
  size_t n = prefs.getBytes(CONFIG_NVS_KEY, &blob, sizeof(blob));
  prefs.end();
  if (n != sizeof(blob)) {
    Serial.println("[FLASH] Chua co cau hinh luu trong flash - dung gia tri mac dinh.");
    return false;
  }
  if (blob.magic != CONFIG_BLOB_MAGIC || blob.crc != crc32Bytes((const uint8_t *)&blob, sizeof(blob) - sizeof(blob.crc))) {
    Serial.println("[FLASH] Khoi cau hinh trong flash HONG (sai magic/CRC) - dung gia tri mac dinh.");
    return false;
  }
  if (!configIsValid(blob.intervalSec, blob.d1, blob.d2, blob.d3)) {
    Serial.println("[FLASH] Cau hinh trong flash KHONG HOP LE (vi pham gioi han) - dung gia tri mac dinh.");
    return false;
  }
  baseIntervalSec = blob.intervalSec;
  thresholdDist1 = blob.d1;
  thresholdDist2 = blob.d2;
  warningLevel = blob.d3;
  appliedIntervalSec = blob.intervalSec;
  Serial.println("[FLASH] Da nap cau hinh tu flash: chu ky " + String((unsigned long)blob.intervalSec) + " s, d1=" +
                 String(blob.d1, 2) + " d2=" + String(blob.d2, 2) + " d3=" + String(blob.d3, 2) + " m.");
  return true;
}
void saveConfigToFlash(uint32_t intervalSec, float d1, float d2, float d3) {
  ConfigBlob blob;
  blob.magic = CONFIG_BLOB_MAGIC;
  blob.intervalSec = intervalSec;
  blob.d1 = d1; blob.d2 = d2; blob.d3 = d3;
  blob.crc = crc32Bytes((const uint8_t *)&blob, sizeof(blob) - sizeof(blob.crc));
  Preferences prefs;
  if (!prefs.begin(CONFIG_NVS_NAMESPACE, false)) {
    Serial.println("[FLASH] Khong mo duoc NVS de ghi cau hinh.");
    return;
  }
  size_t n = prefs.putBytes(CONFIG_NVS_KEY, &blob, sizeof(blob));
  prefs.end();
  Serial.println(n == sizeof(blob) ? "[FLASH] Da luu cau hinh moi vao flash."
                                   : "[FLASH] GHI FLASH THAT BAI.");
}
void applyConfiguration(uint32_t intervalSec, float d1, float d2, float d3) {
  bool changed;
  xSemaphoreTake(dataMutex, portMAX_DELAY);
  changed = (intervalSec != baseIntervalSec) || fabsf(d1 - thresholdDist1) > 0.0005f ||
            fabsf(d2 - thresholdDist2) > 0.0005f || fabsf(d3 - warningLevel) > 0.0005f;
  if (changed) {
    baseIntervalSec = intervalSec;
    thresholdDist1 = d1;
    thresholdDist2 = d2;
    warningLevel = d3;
    configChanged = true;
  }
  xSemaphoreGive(dataMutex);
  if (changed) {
    saveConfigToFlash(intervalSec, d1, d2, d3);
    remeasureRequested = true;
    Serial.println("[CAU HINH] Da dong bo tu Web: chu ky " + String((unsigned long)intervalSec) + " s, d1=" + String(d1, 2) +
                   " d2=" + String(d2, 2) + " d3=" + String(d3, 2) + " m -> cap nhat LCD + do lai va gui muc nuoc ngay.");
  }
}
bool jsonGetNumber(const String &json, const char *key, float &out) {
  String pat = String("\"") + key + "\"";
  int i = json.indexOf(pat);
  if (i < 0) return false;
  i += (int)pat.length();
  while (i < (int)json.length() && (json[i] == ' ' || json[i] == ':')) i++;
  if (i >= (int)json.length()) return false;
  char c = json[i];
  if (!(c == '-' || c == '.' || (c >= '0' && c <= '9'))) return false;
  out = json.substring(i).toFloat();
  return true;
}
bool commandBaselineSet = false;
long lastCallRefreshSeq = 0;
long lastBuzzerRecheckSeq = 0;
void processConfigurationBody(String body) {
  body.trim();
  if (body.length() == 0 || body[0] != '{') {
    Serial.println("[CAU HINH] Firebase chua co node Configuration (hoac phan hoi trong) - GIU NGUYEN cau hinh hien tai.");
    return;
  }
  float v;
  bool haveCall = jsonGetNumber(body, "CallRefreshSeq", v);
  long callSeq = haveCall ? (long)v : 0;
  bool haveBuz = jsonGetNumber(body, "BuzzerRecheckSeq", v);
  long buzSeq = haveBuz ? (long)v : 0;
  if (!commandBaselineSet) {
    lastCallRefreshSeq = callSeq;
    lastBuzzerRecheckSeq = buzSeq;
    commandBaselineSet = true;
  } else {
    if (haveCall && callSeq != lastCallRefreshSeq) {
      lastCallRefreshSeq = callSeq;
      callRefreshRequested = true;
      Serial.println("[LENH] Web bam: Lam moi canh bao cuoc goi.");
    }
    if (haveBuz && buzSeq != lastBuzzerRecheckSeq) {
      lastBuzzerRecheckSeq = buzSeq;
      xSemaphoreTake(dataMutex, portMAX_DELAY);
      buzzerCmd = BUZ_STOP;
      buzzerRecheckPending = true;
      xSemaphoreGive(dataMutex);
      Serial.println("[LENH] Web bam: Kiem tra lai coi -> tat coi, kiem tra o lan do ke tiep.");
    }
  }
  float ivs, d1, d2, d3;
  if (!jsonGetNumber(body, "MeasureIntervalSec", ivs) || !jsonGetNumber(body, "ThresholdDist1", d1) ||
      !jsonGetNumber(body, "ThresholdDist2", d2) || !jsonGetNumber(body, "ThresholdDist3", d3)) {
    Serial.println("[CAU HINH] Node Configuration thieu chu ky/nguong - GIU NGUYEN cau hinh hien tai.");
    return;
  }
  if (!(ivs >= 0.0f) || ivs > 4000000.0f) {
    Serial.println("[CAU HINH] Chu ky khong hop le - BO QUA, giu cau hinh hien tai.");
    return;
  }
  uint32_t sec = (uint32_t)(ivs + 0.5f);
  if (!configIsValid(sec, d1, d2, d3)) {
    Serial.println("[CAU HINH] Cau hinh tu Web KHONG HOP LE (chu ky ngoai 60..86400 s, d3 < 0,40 m hoac d1>d2>d3 sai) - BO QUA, giu gia tri hop le cuoi.");
    return;
  }
  applyConfiguration(sec, d1, d2, d3);
}
bool fetchConfigurationFromFirebase() {
  String url = String(FIREBASE_HOST) + String(STATION_PATH) + "/Configuration.json";
  String response;
  int httpCode;
  if (currentTransport == TRANSPORT_WIFI) {
    HTTPClient http;
    if (!http.begin(getWifiClient(), url)) {
      Serial.println("Khong khoi tao duoc ket noi doc cau hinh (WiFi).");
      return false;
    }
    httpCode = http.GET();
    if (httpCode == 200) {
      response = http.getString();
    }
    http.end();
  } else {
    httpCode = httpsRequestAT("GET", url, "", "", &response);
  }
  if (httpCode != 200) {
    Serial.println("Loi doc cau hinh, ma HTTP: " + String(httpCode) + " - giu nguyen cau hinh hien tai.");
    return false;
  }
  processConfigurationBody(response);
  return true;
}
void backgroundTask(void *parameter) {
  modemInitDone = initModem(5);
  bool modemInitOk = modemInitDone;
  if (!modemInitOk) {
    Serial.println("Khoi tao modem that bai luc dau - se tiep tuc thu lai trong vong lap chinh.");
  }
  updateTransportState();
  if (currentTransport != TRANSPORT_NONE) {
    for (int attempt = 1; attempt <= 5; attempt++) {
      if (fetchConfigurationFromFirebase()) {
        Serial.println("Doc cau hinh khi khoi dong: THANH CONG (lan " + String(attempt) + ")");
        break;
      }
      Serial.println("Doc cau hinh khi khoi dong: that bai, thu lai... (lan " + String(attempt) + "/5)");
      delay(1000);
    }
  }
  unsigned long lastTransportCheck = 0;
  const unsigned long TRANSPORT_CHECK_INTERVAL = 5000UL;
  unsigned long lastConfigPoll = 0;
  unsigned long lastPendingFailAt = 0;
  const unsigned long PENDING_RETRY_MS = 10000UL;
  lastConfigPoll = millis();
  for (;;) {
    handlePhoneAlerts();
    if (millis() - lastTransportCheck >= TRANSPORT_CHECK_INTERVAL) {
      lastTransportCheck = millis();
      updateTransportState();
      maintainClock();
    }
    if (currentTransport != TRANSPORT_NONE && millis() - lastConfigPoll >= CONFIG_POLL_INTERVAL_MS) {
      lastConfigPoll = millis();
      fetchConfigurationFromFirebase();
    }
    OfficialMeasurement m;
    bool handledNewMeasurement = false;
    if (xQueueReceive(measurementQueue, &m, 0) == pdTRUE) {
      handledNewMeasurement = true;
      float distSnapshot = m.distance;
      sheetsEnqueue(distSnapshot, m.measuredAtUptimeMs);
      if (currentTransport == TRANSPORT_NONE) {
        Serial.println("[MANG] Khong co Internet (4G va WiFi du phong deu khong san sang) - luu tam du lieu do, bo qua dong bo lan nay.");
        queueMeasurement(distSnapshot, m.measuredAtUptimeMs);
      } else {
        String ts;
        timestampForUptime(m.measuredAtUptimeMs, ts);
        sendWaterLevelToFirebase(distSnapshot, ts, ageSecOf(m.measuredAtUptimeMs));
        bool pushed = pushMeasurementToFirebase(distSnapshot, ts, ageSecOf(m.measuredAtUptimeMs));
        if (!pushed) {
          queueMeasurement(distSnapshot, m.measuredAtUptimeMs);
        }
      }
    }
    if (!handledNewMeasurement && currentTransport != TRANSPORT_NONE && pendingCount > 0 &&
        (lastPendingFailAt == 0 || millis() - lastPendingFailAt >= PENDING_RETRY_MS)) {
      if (sendOldestPendingMeasurement()) {
        lastPendingFailAt = 0;
      } else {
        lastPendingFailAt = millis();
      }
    }
    handlePhoneAlerts();
    sheetsStep();
    vTaskDelay(pdMS_TO_TICKS(200));
  }
}
void setup() {
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, BUZZER_OFF);
  Serial.begin(115200);
  setenv("TZ", TZ_VIETNAM, 1);
  tzset();
  Wire.begin(21, 22);
  lcd.init();
  lcd.backlight();
  initSensor();
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  delay(5);
  lcdShowHistory = (digitalRead(BUTTON_PIN) == LOW);
  dataMutex = xSemaphoreCreateMutex();
  lcdMutex = xSemaphoreCreateMutex();
  measurementQueue = xQueueCreate(MEASUREMENT_QUEUE_LEN, sizeof(OfficialMeasurement));
  loadConfigFromFlash();
  currentDistance = readDistanceFiltered();
  uint64_t firstAt = uptimeMs();
  if (!isOutOfRange(currentDistance)) pushValidReading(currentDistance, firstAt);
  OfficialMeasurement first = { currentDistance, firstAt };
  xQueueSend(measurementQueue, &first, 0);
  updateCycleAfterMeasurement(currentDistance);
  checkAlarm();
  xTaskCreatePinnedToCore(
    backgroundTask,
    "BackgroundTask",
    16384,
    NULL,
    1,
    &bgTaskHandle,
    0
  );
  xTaskCreatePinnedToCore(
    buttonTask,
    "ButtonTask",
    4096,
    NULL,
    2,
    NULL,
    0
  );
  xTaskCreatePinnedToCore(
    buzzerTask,
    "BuzzerTask",
    2048,
    NULL,
    2,
    NULL,
    0
  );
  lastSensor = millis();
  renderLcd();
}
void takeOfficialMeasurement(const char *tag) {
  float newDistance = readDistanceConfirmed(currentDistance);
  uint64_t measuredAt = uptimeMs();
  float prev1, prev2;
  xSemaphoreTake(dataMutex, portMAX_DELAY);
  lastLevel2 = lastLevel1;
  lastLevel1 = currentDistance;
  currentDistance = newDistance;
  prev1 = lastLevel1;
  prev2 = lastLevel2;
  xSemaphoreGive(dataMutex);
  if (!isOutOfRange(newDistance)) pushValidReading(newDistance, measuredAt);
  updateCycleAfterMeasurement(newDistance);
  OfficialMeasurement m = { newDistance, measuredAt };
  if (xQueueSend(measurementQueue, &m, 0) != pdTRUE) {
    OfficialMeasurement dropped;
    xQueueReceive(measurementQueue, &dropped, 0);
    xQueueSend(measurementQueue, &m, 0);
    Serial.println("[DO MOI] Hang doi gui day - bo ket qua cu nhat chua gui.");
  }
  checkAlarm();
  renderLcd();
  Serial.print(tag);
  Serial.print(" Lan2(cu)=");
  Serial.print(prev1, 2);
  Serial.print("m Lan3(cu hon)=");
  Serial.print(prev2, 2);
  Serial.print("m -> Gia tri moi=");
  Serial.print(newDistance, 2);
  Serial.print("m | chu ky ke tiep=");
  Serial.print((unsigned long)appliedIntervalSec);
  Serial.println("s");
}
void loop() {
  handleCallRefreshCommand();
  if (configChanged) {
    configChanged = false;
    reapplyCycleAfterConfigChange();
    renderLcd();
  }
  if (remeasureRequested) {
    remeasureRequested = false;
    lastSensor = millis();
    takeOfficialMeasurement("[DO NGAY - CAU HINH MOI]");
  }
  if (millis() - lastSensor >= (unsigned long)appliedIntervalSec * 1000UL) {
    lastSensor = millis();
    takeOfficialMeasurement("[DO MOI]");
  }
  delay(50);
}