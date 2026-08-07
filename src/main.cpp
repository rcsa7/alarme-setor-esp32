/*
 * Alarme de Setor e Pulso para ESP32 (v1.5-pio)
 *
 * Resumo:
 * - Relé de pulso/teste em GPIO4.
 * - Relé de alarme em GPIO25.
 * - Sensores de setor em GPIO32, GPIO33 e GPIO27.
 * - Botão físico ACK em GPIO5 e reset Wi-Fi em GPIO14.
 * - LED de armado em GPIO18.
 * - LED RGB local em GPIO19, GPIO23 e GPIO26.
 * - LCD I2C 20x4 em SDA=21 e SCL=22.
 *
 * Funcionalidades principais:
 * - Lógica de alarme com latch, intermitência e auto-reset.
 * - Interface web com atualização em tempo real.
 * - OTA web em /update.
 * - Agendamento semanal e mensal.
 * - Backlight do LCD acionado por evento.
 * 
 * Funcionalidades:
 * - Relés Separados, Lógica Latch/Intermitente/Auto-Reset.
 * - Interface Web: AJAX para atualização de hora/status em tempo real.
 * * Lógica: HIGH = Liga (Aciona); LOW = Desliga (Repouso).
 *   // GPIO4 - Relé do Pulso/Teste (Timer)
 *   // GPIO25 - Relé da Buzina de Alarme (Sensores)
 *   // GPIO2 - LED de status da placa
 *   // GPIO32 - Sensor Setor 1
 *   // GPIO33 - Sensor Setor 2
 *    // GPIO27 - Sensor Setor 3
 *   // GPIO13 - Sensor Setor 4
 *   // GPIO16 - Sensor Setor 5
 *  // GPIO17 - Sensor Setor 6
 *  // GPIO5 - Botão Físico de Reconhecimento (NA, INPUT_PULLUP)
 *  // GPIO14 - Botão físico de reset Wi-Fi (NA, INPUT_PULLUP)
 * // GPIO18 - LED: Sistema Armado (MODIFICADO)
 * 
 * // --- LED RGB ÂNODO COMUM (INDICAÇÃO LOCAL) ---
 *      // RGB_RED_PIN 19 // LED RED (FIO BRANCO)
 *     //RGB_GREEN_PIN 23 // LED GRENN ( FIO PRETO)
 *    // RGB_BLUE_PIN 26  // LED BLUE ( FIO VERDE)
 * 
 *  // --- CONFIGURAÇÃO DO LCD I2C ---
 *   //I2C_SDA_PIN = 21; // Padrão ESP32
 *   
 *   //WIFI_AP_NAME = "Alarme_Setor_ESP32";
 *   //WIFI_AP_PASSWORD = "password";
 * 
 *   // OTA ACESSO WEB - USUÁRIO: admin, SENHA: admin (FIXO)
 */

// --- MUDANÇAS CHAVE PARA ESP32 ---
#include <Arduino.h>
#include <WiFi.h>                     
#include <ESPmDNS.h>                  
#include <ArduinoOTA.h>
#include <WebServer.h>                
#include <DNSServer.h>
#include <WiFiManager.h>              
#include <Ticker.h>                   
#include <SPIFFS.h>                   
#include <ArduinoJson.h>              
#include <HTTPUpdateServer.h>         
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <esp_system.h>
#include <time.h>

// --- CONFIGURAÇÕES DE HARDWARE E PINAGEM ---
#define BUILTIN_LED 2                   // GPIO2 - LED de status da placa

// PINOS DE SAÍDA (RELÉS)
#define RELAY_PULSE_PIN 4               // GPIO4 - Relé do Pulso/Teste (Timer)
#define RELAY_ALARM_PIN 25              // GPIO25 - Relé da Buzina de Alarme (Sensores)

// PINOS DE ENTRADA (SENSORES E BOTÃO)
#define REED1_PIN 32                    // GPIO32 - Sensor Setor 1
#define REED2_PIN 33                    // GPIO33 - Sensor Setor 2
#define REED3_PIN 27                    // GPIO27 - Sensor Setor 3
#define REED4_PIN 13                    // GPIO13 - Sensor Setor 4
#define REED5_PIN 16                    // GPIO16 - Sensor Setor 5
#define REED6_PIN 17                    // GPIO17 - Sensor Setor 6
// MUDANÇA AQUI: NOVO PINO PARA O BOTÃO ACK
#define ACK_BUTTON_PIN 5                // GPIO5 - Botão Físico de Reconhecimento (NA, INPUT_PULLUP)
#define WIFI_RESET_BUTTON_PIN 14        // GPIO14 - Botão físico de reset Wi-Fi (NA, INPUT_PULLUP)

const uint8_t SECTOR_COUNT = 6;
const uint8_t SECTOR_PINS[SECTOR_COUNT] = {
    REED1_PIN,
    REED2_PIN,
    REED3_PIN,
    REED4_PIN,
    REED5_PIN,
    REED6_PIN
};

// Pinos Trocados
#define ALARM_ARMED_LED_PIN 18          // GPIO18 - LED: Sistema Armado (MODIFICADO)

// --- LED RGB ÂNODO COMUM (INDICAÇÃO LOCAL) ---
#define RGB_RED_PIN 19 // LED RED (FIO BRANCO)
#define RGB_GREEN_PIN 23 // LED GRENN ( FIO PRETO)
#define RGB_BLUE_PIN 26  // LED BLUE ( FIO VERDE)
const unsigned long RGB_BLINK_INTERVAL_MS = 400;
const uint8_t RGB_PWM_BITS = 8;
const uint16_t RGB_PWM_FREQ_HZ = 5000;
const uint8_t RGB_RED_CHANNEL = 0;
const uint8_t RGB_GREEN_CHANNEL = 1;
const uint8_t RGB_BLUE_CHANNEL = 2;
// Amarelo desarmado (fixo): ajuste o verde para mais forte/suave
const uint8_t DISARMED_YELLOW_RED_LEVEL = 255;
const uint8_t DISARMED_YELLOW_GREEN_LEVEL = 200; // ajuste o brilho do led para ficar mais forte o amarelo

// --- CONFIGURAÇÃO DO LCD I2C ---
LiquidCrystal_I2C lcd(0x27, 20, 4);
const int I2C_SDA_PIN = 21; // Padrão ESP32
const int I2C_SCL_PIN = 22; // Padrão ESP32

#define FW_VERSION "v1.6.5_070826"

const char* WIFI_AP_NAME = "Alarme_Setor_ESP32";
const char* WIFI_AP_PASSWORD = "password";
const char* OTA_HOSTNAME = "ota_alarme_esp32";

char controlUser[32] = "admin";
char controlPassword[64] = "admin";
char otaWebUser[32] = "admin";
char otaWebPassword[64] = "";
char otaLanPassword[64] = "";

// --- VARIÁVEIS DE CONFIGURAÇÃO PERSISTENTE (Salvas via SPIFFS) ---
#define CONFIG_FILE "/config.json"
#define CONFIG_TEMP_FILE "/config.tmp"
#define CONFIG_BACKUP_FILE "/config.bak"
#define AUTH_CONFIG_FILE "/auth.json"
bool shouldSaveConfig = false;
char armTime[9] = "22:00:00";
char disarmTime[9] = "06:00:00";
bool fallbackEnabled = true;
bool fallbackPriority = false;
long pulseDurationMs = 5000;
long alarmCycleDurationMs = 500;
long alarmCycleIntervalMs = 500;
long alarmTimeoutMs = 120000;

struct ScheduleSlot {
    bool enabled;
    char arm[9];
    char disarm[9];
};

#define SCHEDULE_SLOTS_PER_DAY 3
ScheduleSlot weeklySchedule[7][SCHEDULE_SLOTS_PER_DAY];
ScheduleSlot monthlySchedule[31][SCHEDULE_SLOTS_PER_DAY];
ScheduleSlot* activeScheduleSlots = nullptr;
int activeScheduleSlotCount = 0;
bool activeFallbackSchedule = false;
int activeScheduleDay = -1;
int activeScheduleSlotIndex = -1;
char activeArmTime[9] = "22:00:00";
char activeDisarmTime[9] = "06:00:00";
char activeScheduleSource[16] = "fallback";

// --- OBJETOS E ESTADOS ---
const long BRAZIL_UTC_OFFSET_SECONDS = -3 * 3600; // Brasil (BRT)
const time_t MIN_VALID_EPOCH = 1700000000;
WebServer server(80);                       
HTTPUpdateServer httpUpdater;              
WiFiManager wifiManager;
Ticker ticker;
String currentTimeFormatted = "--:--:--";
unsigned long lastCheck = 0;
const long checkInterval = 1000;
bool pulseActive = false;
unsigned long pulseStartTime = 0;
bool alarmTestActive = false;
unsigned long alarmTestStartTime = 0;
const long alarmTestDurationMs = 2000;
bool alarmSystemArmed = false;
bool scheduleExpectedArmed = false;
bool scheduleMatchStateKnown = false;
bool lastScheduleMatchState = true;
unsigned long lastScheduleCommandMs = 0;
bool alarmTriggered = false;
int violatedSector = 0;
int violatedGpio = -1;
bool sectorViolated[SECTOR_COUNT] = { false, false, false, false, false, false };
unsigned long sectorViolationTime[SECTOR_COUNT] = { 0, 0, 0, 0, 0, 0 };
unsigned long alarmActiveTime = 0;
unsigned long alarmCycleTime = 0;
int alarmBlinkState = LOW;
const long debounceDelay = 50;
int lastButtonReading = HIGH;
int stableButtonState = HIGH;
unsigned long lastDebounceTime = 0;
String lastArmTriggerMinute = "";
bool waitSensorsNormalizationAfterAck = false;
const unsigned long WIFI_RESET_HOLD_MS = 8000;
unsigned long wifiResetPressStartMs = 0;
bool wifiResetTriggered = false;
bool wifiConfigPortalActive = false;
unsigned long wifiConfigPortalStartMs = 0;
const unsigned long WIFI_CONFIG_PORTAL_TIMEOUT_MS = 120000;
bool mdnsStarted = false;
bool webServerStarted = false;
bool otaStarted = false;
const unsigned long WIFI_RECONNECT_ATTEMPT_INTERVAL_MS = 30000;
const unsigned long WIFI_RESTART_IF_OFFLINE_MS = 900000;
unsigned long wifiDisconnectedSinceMs = 0;
unsigned long lastWifiReconnectAttemptMs = 0;
const unsigned long LCD_TEMP_MESSAGE_MS = 3000;
const unsigned long LCD_BACKLIGHT_HOLD_MS = 8000;
char lcdTempLine3[21] = "";
unsigned long lcdTempLine3UntilMs = 0;
unsigned long lcdBacklightUntilMs = 0;
char lcdLineCache[4][21] = {};
bool lcdLineCacheValid[4] = { false, false, false, false };
bool lcdBacklightOn = false;

void lcdPrintLine(uint8_t row, const String& text);
void requestLcdBacklight(unsigned long durationMs = LCD_BACKLIGHT_HOLD_MS);
void ensureWifiConnection(unsigned long currentMillis);

const uint8_t EVENT_LOG_CAPACITY = 40;
#define EVENT_LOG_FILE "/events.ndjson"
#define EVENT_LOG_ARCHIVE_FILE "/events.prev.ndjson"
const size_t EVENT_LOG_MAX_BYTES = 32768;
bool eventPersistenceReady = false;
bool spiffsReady = false;
struct EventLogEntry {
    unsigned long uptimeMs;
    char timeText[20];
    char message[192];
};
EventLogEntry eventLog[EVENT_LOG_CAPACITY];
uint8_t eventLogHead = 0;
uint8_t eventLogCount = 0;

String getResetReasonText() {
    esp_reset_reason_t reason = esp_reset_reason();
    switch (reason) {
        case ESP_RST_POWERON: return "POWERON";
        case ESP_RST_EXT: return "EXTERNAL";
        case ESP_RST_SW: return "SOFTWARE";
        case ESP_RST_PANIC: return "PANIC";
        case ESP_RST_INT_WDT: return "INT_WDT";
        case ESP_RST_TASK_WDT: return "TASK_WDT";
        case ESP_RST_WDT: return "WDT";
        case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
        case ESP_RST_BROWNOUT: return "BROWNOUT";
        case ESP_RST_SDIO: return "SDIO";
        default: return "UNKNOWN";
    }
}

void addEventLog(const String& message) {
    EventLogEntry& entry = eventLog[eventLogHead];
    entry.uptimeMs = millis();

    String timeText = currentTimeFormatted;
    time_t now = time(nullptr);
    if (now >= MIN_VALID_EPOCH) {
        struct tm localTm;
        localtime_r(&now, &localTm);
        char timestamp[20];
        strftime(timestamp, sizeof(timestamp), "%Y-%m-%d %H:%M:%S", &localTm);
        timeText = timestamp;
    } else if (timeText.length() < 8) {
        timeText = "--:--:--";
    }

    strlcpy(entry.timeText, timeText.c_str(), sizeof(entry.timeText));
    strlcpy(entry.message, message.c_str(), sizeof(entry.message));

    eventLogHead = (eventLogHead + 1) % EVENT_LOG_CAPACITY;
    if (eventLogCount < EVENT_LOG_CAPACITY) {
        eventLogCount++;
    }

    if (eventPersistenceReady) {
        File currentLog = SPIFFS.open(EVENT_LOG_FILE, "r");
        size_t currentSize = currentLog ? currentLog.size() : 0;
        if (currentLog) currentLog.close();

        if (currentSize >= EVENT_LOG_MAX_BYTES) {
            SPIFFS.remove(EVENT_LOG_ARCHIVE_FILE);
            SPIFFS.rename(EVENT_LOG_FILE, EVENT_LOG_ARCHIVE_FILE);
        }

        File persistentLog = SPIFFS.open(EVENT_LOG_FILE, "a");
        if (persistentLog) {
            StaticJsonDocument<384> eventDoc;
            eventDoc["uptime_ms"] = entry.uptimeMs;
            eventDoc["time"] = entry.timeText;
            eventDoc["message"] = entry.message;
            serializeJson(eventDoc, persistentLog);
            persistentLog.println();
            persistentLog.close();
        }
    }

    Serial.println("[EVENT] " + String(entry.timeText) + " " + message);
}

bool isScheduleStateMatching() {
    return alarmSystemArmed == scheduleExpectedArmed;
}

String activeScheduleContext() {
    String context = "fonte=" + String(activeScheduleSource);
    if (activeScheduleDay >= 0) context += " dia=" + String(activeScheduleDay);
    if (activeScheduleSlotIndex >= 0) context += " intervalo=" + String(activeScheduleSlotIndex + 1);
    context += " janela=" + String(activeArmTime) + "-" + String(activeDisarmTime);
    return context;
}

void writeRgbCommonAnodeLevels(uint8_t redLevel, uint8_t greenLevel, uint8_t blueLevel) {
    ledcWrite(RGB_RED_CHANNEL, 255 - redLevel);
    ledcWrite(RGB_GREEN_CHANNEL, 255 - greenLevel);
    ledcWrite(RGB_BLUE_CHANNEL, 255 - blueLevel);
}

void writeRgbCommonAnode(bool redOn, bool greenOn, bool blueOn) {
    writeRgbCommonAnodeLevels(redOn ? 255 : 0, greenOn ? 255 : 0, blueOn ? 255 : 0);
}

void updateRgbIndicator(unsigned long currentMillis) {
    bool blinkOn = ((currentMillis / RGB_BLINK_INTERVAL_MS) % 2) == 0;

    // Prioridade de indicação:
    // 1) Setor violado (vermelho piscando)
    // 2) Teste pulso GPIO4 (verde piscando)
    // 3) Teste relé alarme GPIO25 (violeta piscando)
    // 4) Armado (azul fixo)
    // 5) Desarmado (amarelo fixo)
    if (alarmTriggered) {
        writeRgbCommonAnode(blinkOn, false, false);
    } else if (pulseActive) {
        writeRgbCommonAnode(false, blinkOn, false);
    } else if (alarmTestActive) {
        writeRgbCommonAnode(blinkOn, false, blinkOn);
    } else if (alarmSystemArmed) {
        writeRgbCommonAnode(false, false, true);
    } else {
        writeRgbCommonAnodeLevels(DISARMED_YELLOW_RED_LEVEL, DISARMED_YELLOW_GREEN_LEVEL, 0);
    }
}


// --- FUNÇÕES DE UTILIDADE ---

void tick() {
    int state = digitalRead(BUILTIN_LED);
    digitalWrite(BUILTIN_LED, !state);
}

void configModeCallback (WiFiManager *myWiFiManager) {
    wifiConfigPortalActive = true;
    wifiConfigPortalStartMs = millis();
    ticker.attach(0.2, tick);

    requestLcdBacklight(20000);
    lcdPrintLine(3, "Cfg Wi-Fi ativa...");
    addEventLog("Portal de configuracao Wi-Fi ativo");
}

void saveConfigCallback () {
    shouldSaveConfig = true;
}

String generateRandomSecret(size_t length) {
    static const char kChars[] = "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789@#%+-_";
    const size_t charsLen = sizeof(kChars) - 1;

    String result;
    result.reserve(length);
    for (size_t index = 0; index < length; index++) {
        uint32_t value = esp_random();
        result += kChars[value % charsLen];
    }
    return result;
}

void ensureCredentialNotEmpty(char* destination, size_t destinationSize, size_t randomLength) {
    if (destination[0] != '\0') return;
    String secret = generateRandomSecret(randomLength);
    strlcpy(destination, secret.c_str(), destinationSize);
}

bool saveAuthConfig() {
    if (!spiffsReady) return false;

    DynamicJsonDocument doc(1024);
    doc["control_user"] = controlUser;
    doc["control_pass"] = controlPassword;
    doc["ota_web_user"] = otaWebUser;
    doc["ota_web_pass"] = otaWebPassword;
    doc["ota_lan_pass"] = otaLanPassword;

    File authFile = SPIFFS.open(AUTH_CONFIG_FILE, "w");
    if (!authFile) return false;

    serializeJson(doc, authFile);
    authFile.close();
    return true;
}

void loadAuthConfig() {
    bool mustSave = false;

    if (!spiffsReady) {
        mustSave = true;
    } else if (SPIFFS.exists(AUTH_CONFIG_FILE)) {
        File authFile = SPIFFS.open(AUTH_CONFIG_FILE, "r");
        if (authFile) {
            DynamicJsonDocument doc(1024);
            DeserializationError error = deserializeJson(doc, authFile);
            if (!error) {
                if (doc.containsKey("control_user")) strlcpy(controlUser, doc["control_user"], sizeof(controlUser));
                if (doc.containsKey("control_pass")) strlcpy(controlPassword, doc["control_pass"], sizeof(controlPassword));
                if (doc.containsKey("ota_web_user")) strlcpy(otaWebUser, doc["ota_web_user"], sizeof(otaWebUser));
                if (doc.containsKey("ota_web_pass")) strlcpy(otaWebPassword, doc["ota_web_pass"], sizeof(otaWebPassword));
                if (doc.containsKey("ota_lan_pass")) strlcpy(otaLanPassword, doc["ota_lan_pass"], sizeof(otaLanPassword));
            } else {
                mustSave = true;
            }
            authFile.close();
        } else {
            mustSave = true;
        }
    } else {
        mustSave = true;
    }

    // Credenciais fixas solicitadas: painel de controle e OTA web usam admin/admin.
    if (strcmp(controlUser, "admin") != 0) mustSave = true;
    if (strcmp(controlPassword, "admin") != 0) mustSave = true;
    if (strcmp(otaWebUser, "admin") != 0) mustSave = true;
    if (strcmp(otaWebPassword, "admin") != 0) mustSave = true;
    strlcpy(controlUser, "admin", sizeof(controlUser));
    strlcpy(controlPassword, "admin", sizeof(controlPassword));
    strlcpy(otaWebUser, "admin", sizeof(otaWebUser));
    strlcpy(otaWebPassword, "admin", sizeof(otaWebPassword));

    if (otaLanPassword[0] == '\0') {
        ensureCredentialNotEmpty(otaLanPassword, sizeof(otaLanPassword), 16);
        mustSave = true;
    }

    if (mustSave) {
        bool saved = saveAuthConfig();
        Serial.println(saved ? "Credenciais persistidas em /auth.json" : "Falha ao salvar /auth.json");
    }

    Serial.println("=== CREDENCIAIS ATIVAS ===");
    Serial.printf("Controle Web/REST (fixo): user=%s pass=%s\n", controlUser, controlPassword);
    Serial.printf("OTA Web (/update): user=%s pass=%s\n", otaWebUser, otaWebPassword);
    Serial.printf("OTA Arduino IDE: pass=%s\n", otaLanPassword);
    Serial.println("==========================");
}

void sanitizeConfigValues() {
    if (pulseDurationMs < 1000) pulseDurationMs = 1000;
    if (pulseDurationMs > 60000) pulseDurationMs = 60000;

    if (alarmCycleDurationMs < 100) alarmCycleDurationMs = 100;
    if (alarmCycleDurationMs > 5000) alarmCycleDurationMs = 5000;

    if (alarmCycleIntervalMs < 100) alarmCycleIntervalMs = 100;
    if (alarmCycleIntervalMs > 5000) alarmCycleIntervalMs = 5000;

    if (alarmTimeoutMs < 10000) alarmTimeoutMs = 10000;
    if (alarmTimeoutMs > 3600000) alarmTimeoutMs = 3600000;
}

int parseTimeToSeconds(const String& timeValue) {
    if (timeValue.length() < 5) return -1;
    if (timeValue.charAt(2) != ':') return -1;

    int hour = timeValue.substring(0, 2).toInt();
    int minute = timeValue.substring(3, 5).toInt();
    int second = 0;

    if (timeValue.length() >= 8) {
        if (timeValue.charAt(5) != ':') return -1;
        second = timeValue.substring(6, 8).toInt();
    }

    if (hour < 0 || hour > 23) return -1;
    if (minute < 0 || minute > 59) return -1;
    if (second < 0 || second > 59) return -1;

    return (hour * 3600) + (minute * 60) + second;
}

bool normalizeTimeString(String& value) {
    value.trim();
    if (value.length() == 5) {
        value += ":00";
    }
    return parseTimeToSeconds(value) >= 0;
}

void setScheduleSlotDefault(ScheduleSlot& slot, bool enabled, const char* arm, const char* disarm) {
    slot.enabled = enabled;
    strlcpy(slot.arm, arm, sizeof(slot.arm));
    strlcpy(slot.disarm, disarm, sizeof(slot.disarm));
}

void initDefaultSchedules() {
    for (int day = 0; day < 7; day++) {
        for (int slot = 0; slot < SCHEDULE_SLOTS_PER_DAY; slot++) {
            setScheduleSlotDefault(weeklySchedule[day][slot], slot == 0, armTime, disarmTime);
        }
    }

    for (int day = 0; day < 31; day++) {
        for (int slot = 0; slot < SCHEDULE_SLOTS_PER_DAY; slot++) {
            setScheduleSlotDefault(monthlySchedule[day][slot], false, armTime, disarmTime);
        }
    }
}

void sanitizeSchedules() {
    for (int day = 0; day < 31; day++) {
        int slotCount = day < 7 ? SCHEDULE_SLOTS_PER_DAY * 2 : SCHEDULE_SLOTS_PER_DAY;
        for (int combinedSlot = 0; combinedSlot < slotCount; combinedSlot++) {
            ScheduleSlot& scheduleSlot = combinedSlot < SCHEDULE_SLOTS_PER_DAY
                ? monthlySchedule[day][combinedSlot]
                : weeklySchedule[day][combinedSlot - SCHEDULE_SLOTS_PER_DAY];
            String arm = String(scheduleSlot.arm);
            String disarm = String(scheduleSlot.disarm);

            if (!normalizeTimeString(arm)) arm = String(armTime);
            if (!normalizeTimeString(disarm)) disarm = String(disarmTime);

            strlcpy(scheduleSlot.arm, arm.c_str(), sizeof(scheduleSlot.arm));
            strlcpy(scheduleSlot.disarm, disarm.c_str(), sizeof(scheduleSlot.disarm));
        }
    }
}

bool hasEnabledScheduleSlot(ScheduleSlot* slots) {
    for (int slot = 0; slot < SCHEDULE_SLOTS_PER_DAY; slot++) {
        if (slots[slot].enabled) return true;
    }
    return false;
}

bool getCurrentDateParts(int& weekDay, int& monthDay) {
    time_t now = time(nullptr);
    if (now < MIN_VALID_EPOCH) return false;

    struct tm localTm;
    localtime_r(&now, &localTm);

    weekDay = localTm.tm_wday;
    monthDay = localTm.tm_mday;

    if (weekDay < 0 || weekDay > 6 || monthDay < 1 || monthDay > 31) {
        return false;
    }
    return true;
}

void selectActiveSchedule() {
    int weekDay = -1;
    int monthDay = -1;

    activeScheduleSlots = nullptr;
    activeScheduleSlotCount = 0;
    activeFallbackSchedule = false;
    activeScheduleDay = -1;
    activeScheduleSlotIndex = -1;
    activeArmTime[0] = '\0';
    activeDisarmTime[0] = '\0';
    strlcpy(activeScheduleSource, "none", sizeof(activeScheduleSource));

    if (fallbackEnabled && fallbackPriority) {
        strlcpy(activeArmTime, armTime, sizeof(activeArmTime));
        strlcpy(activeDisarmTime, disarmTime, sizeof(activeDisarmTime));
        strlcpy(activeScheduleSource, "fallback", sizeof(activeScheduleSource));
        activeFallbackSchedule = true;
        activeScheduleSlotIndex = 0;
        return;
    }

    if (!getCurrentDateParts(weekDay, monthDay)) {
        if (fallbackEnabled) {
            strlcpy(activeArmTime, armTime, sizeof(activeArmTime));
            strlcpy(activeDisarmTime, disarmTime, sizeof(activeDisarmTime));
            strlcpy(activeScheduleSource, "fallback", sizeof(activeScheduleSource));
            activeFallbackSchedule = true;
            activeScheduleSlotIndex = 0;
        }
        return;
    }

    ScheduleSlot* monthSlots = monthlySchedule[monthDay - 1];
    if (hasEnabledScheduleSlot(monthSlots)) {
        activeScheduleSlots = monthSlots;
        activeScheduleSlotCount = SCHEDULE_SLOTS_PER_DAY;
        strlcpy(activeScheduleSource, "monthly", sizeof(activeScheduleSource));
        activeScheduleDay = monthDay;
    } else if (hasEnabledScheduleSlot(weeklySchedule[weekDay])) {
        activeScheduleSlots = weeklySchedule[weekDay];
        activeScheduleSlotCount = SCHEDULE_SLOTS_PER_DAY;
        strlcpy(activeScheduleSource, "weekly", sizeof(activeScheduleSource));
        activeScheduleDay = weekDay;
    } else if (fallbackEnabled) {
        strlcpy(activeArmTime, armTime, sizeof(activeArmTime));
        strlcpy(activeDisarmTime, disarmTime, sizeof(activeDisarmTime));
        strlcpy(activeScheduleSource, "fallback", sizeof(activeScheduleSource));
        activeFallbackSchedule = true;
        activeScheduleSlotIndex = 0;
        return;
    }

    for (int slot = 0; slot < activeScheduleSlotCount; slot++) {
        if (!activeScheduleSlots[slot].enabled) continue;
        strlcpy(activeArmTime, activeScheduleSlots[slot].arm, sizeof(activeArmTime));
        strlcpy(activeDisarmTime, activeScheduleSlots[slot].disarm, sizeof(activeDisarmTime));
        activeScheduleSlotIndex = slot;
        break;
    }
}

bool isInsideArmedWindow(const String& currentTime, const String& armTimeStr, const String& disarmTimeStr) {
    int nowSeconds = parseTimeToSeconds(currentTime);
    int armSeconds = parseTimeToSeconds(armTimeStr);
    int disarmSeconds = parseTimeToSeconds(disarmTimeStr);

    if (nowSeconds < 0 || armSeconds < 0 || disarmSeconds < 0) {
        return false;
    }

    if (armSeconds == disarmSeconds) {
        return false;
    }

    if (armSeconds < disarmSeconds) {
        return (nowSeconds >= armSeconds && nowSeconds < disarmSeconds);
    }

    return (nowSeconds >= armSeconds || nowSeconds < disarmSeconds);
}

bool isInsideActiveSchedule(const String& currentTime) {
    if (activeFallbackSchedule) {
        return isInsideArmedWindow(currentTime, String(armTime), String(disarmTime));
    }

    for (int slot = 0; slot < activeScheduleSlotCount; slot++) {
        ScheduleSlot& scheduleSlot = activeScheduleSlots[slot];
        if (!scheduleSlot.enabled) continue;
        if (isInsideArmedWindow(currentTime, String(scheduleSlot.arm), String(scheduleSlot.disarm))) {
            strlcpy(activeArmTime, scheduleSlot.arm, sizeof(activeArmTime));
            strlcpy(activeDisarmTime, scheduleSlot.disarm, sizeof(activeDisarmTime));
            activeScheduleSlotIndex = slot;
            return true;
        }
    }
    return false;
}

bool activeScheduleStartsAtMinute(const String& currentMinute) {
    if (activeFallbackSchedule) {
        return currentMinute.equals(String(armTime).substring(0, 5));
    }

    for (int slot = 0; slot < activeScheduleSlotCount; slot++) {
        ScheduleSlot& scheduleSlot = activeScheduleSlots[slot];
        if (scheduleSlot.enabled && currentMinute.equals(String(scheduleSlot.arm).substring(0, 5))) {
            strlcpy(activeArmTime, scheduleSlot.arm, sizeof(activeArmTime));
            strlcpy(activeDisarmTime, scheduleSlot.disarm, sizeof(activeDisarmTime));
            activeScheduleSlotIndex = slot;
            return true;
        }
    }
    return false;
}

int gpioBySector(int sector) {
    int index = sector - 1;
    if (index < 0 || index >= SECTOR_COUNT) return -1;
    return SECTOR_PINS[index];
}

bool isAnySectorSensorActive() {
    for (int index = 0; index < SECTOR_COUNT; index++) {
        if (digitalRead(SECTOR_PINS[index]) == LOW) return true;
    }
    return false;
}

void clearViolationState() {
    violatedSector = 0;
    violatedGpio = -1;

    for (int index = 0; index < SECTOR_COUNT; index++) {
        sectorViolated[index] = false;
        sectorViolationTime[index] = 0;
    }
}

void registerSectorViolation(int sector, unsigned long eventTime) {
    if (sector < 1 || sector > SECTOR_COUNT) return;

    int idx = sector - 1;
    if (!sectorViolated[idx]) {
        sectorViolated[idx] = true;
        sectorViolationTime[idx] = eventTime;

        if (violatedSector == 0) {
            violatedSector = sector;
            violatedGpio = gpioBySector(sector);
        }
    }
}

int getViolatedCount() {
    int count = 0;
    for (int index = 0; index < SECTOR_COUNT; index++) {
        if (sectorViolated[index]) count++;
    }
    return count;
}

bool allThreeSimultaneous() {
    if (!sectorViolated[0] || !sectorViolated[1] || !sectorViolated[2]) {
        return false;
    }

    return (sectorViolationTime[0] == sectorViolationTime[1] &&
            sectorViolationTime[1] == sectorViolationTime[2]);
}

String getViolationOrderText() {
    int sectors[SECTOR_COUNT] = {0};
    unsigned long times[SECTOR_COUNT] = {0};
    int count = 0;

    for (int sector = 1; sector <= SECTOR_COUNT; sector++) {
        int idx = sector - 1;
        if (sectorViolated[idx]) {
            sectors[count] = sector;
            times[count] = sectorViolationTime[idx];
            count++;
        }
    }

    for (int i = 0; i < count - 1; i++) {
        for (int j = i + 1; j < count; j++) {
            bool mustSwap = false;
            if (times[j] < times[i]) {
                mustSwap = true;
            } else if (times[j] == times[i] && sectors[j] < sectors[i]) {
                mustSwap = true;
            }

            if (mustSwap) {
                unsigned long timeTmp = times[i];
                times[i] = times[j];
                times[j] = timeTmp;

                int sectorTmp = sectors[i];
                sectors[i] = sectors[j];
                sectors[j] = sectorTmp;
            }
        }
    }

    String orderText = "";
    for (int index = 0; index < count; index++) {
        if (index > 0) orderText += " -> ";
        orderText += "S" + String(sectors[index]) + "(GPIO " + String(gpioBySector(sectors[index])) + ")";
    }

    return orderText;
}

void lcdPrintLine(uint8_t row, const String& text) {
    if (row >= 4) return;

    String line = text;
    if (line.length() > 20) {
        line = line.substring(0, 20);
    }

    char paddedLine[21];
    memset(paddedLine, ' ', 20);
    memcpy(paddedLine, line.c_str(), line.length());
    paddedLine[20] = '\0';

    if (lcdLineCacheValid[row] && strcmp(lcdLineCache[row], paddedLine) == 0) {
        return;
    }

    lcd.setCursor(0, row);
    lcd.print(paddedLine);
    strlcpy(lcdLineCache[row], paddedLine, sizeof(lcdLineCache[row]));
    lcdLineCacheValid[row] = true;
}

void setLcdBacklight(bool enabled) {
    if (lcdBacklightOn == enabled) return;

    if (enabled) {
        lcd.backlight();
    } else {
        lcd.noBacklight();
    }
    lcdBacklightOn = enabled;
}

void showTemporaryLcdLine3(const String& text, unsigned long durationMs = LCD_TEMP_MESSAGE_MS) {
    String line = text;
    if (line.length() > 20) {
        line = line.substring(0, 20);
    }

    strlcpy(lcdTempLine3, line.c_str(), sizeof(lcdTempLine3));
    lcdTempLine3UntilMs = millis() + durationMs;
    requestLcdBacklight(durationMs + 1000);
    lcdPrintLine(3, line);
}

void requestLcdBacklight(unsigned long durationMs) {
    unsigned long requestedUntil = millis() + durationMs;
    if ((long)(requestedUntil - lcdBacklightUntilMs) > 0) {
        lcdBacklightUntilMs = requestedUntil;
    }
    setLcdBacklight(true);
}

void applyLcdBacklightPolicy() {
    bool criticalState = pulseActive || alarmTestActive || alarmTriggered || wifiConfigPortalActive;
    bool holdActive = (long)(millis() - lcdBacklightUntilMs) < 0;

    // Liga durante eventos ou janela temporaria; fora disso, desliga.
    setLcdBacklight(criticalState || holdActive);
}

void updateLcdStatus() {
    applyLcdBacklightPolicy();

    String ipInfo = "Sem WiFi";
    if (WiFi.status() == WL_CONNECTED) {
        ipInfo = WiFi.localIP().toString();
    }

    lcdPrintLine(0, "Ver: " + String(FW_VERSION));
    lcdPrintLine(1, "IP: " + ipInfo);
    lcdPrintLine(2, "Hora: " + currentTimeFormatted);

    if (lcdTempLine3[0] != '\0') {
        if (millis() < lcdTempLine3UntilMs) {
            lcdPrintLine(3, String(lcdTempLine3));
            return;
        }

        lcdTempLine3[0] = '\0';
        lcdTempLine3UntilMs = 0;
    }

    if (alarmTriggered && violatedSector > 0 && violatedGpio >= 0) {
        lcdPrintLine(3, "Viol S" + String(violatedSector) + " G" + String(violatedGpio));
    } else if (alarmTriggered) {
        lcdPrintLine(3, "Status: ALARME");
    } else if (alarmSystemArmed) {
        lcdPrintLine(3, "Status: ARMADO");
    } else {
        lcdPrintLine(3, "Status: DESARMADO");
    }
}

void ensureWifiConnection(unsigned long currentMillis) {
    if (WiFi.status() == WL_CONNECTED) {
        if (wifiConfigPortalActive) {
            wifiManager.stopConfigPortal();
            wifiConfigPortalActive = false;
            ticker.detach();
            digitalWrite(BUILTIN_LED, LOW);
        }
        if (!webServerStarted) {
            server.begin();
            webServerStarted = true;
            addEventLog("Servidor web iniciado");
        }
        if (!otaStarted) {
            ArduinoOTA.begin();
            otaStarted = true;
            addEventLog("OTA LAN pronto host=" + String(OTA_HOSTNAME));
        }
        if (!mdnsStarted && MDNS.begin("alarmeesp")) {
            MDNS.addService("http", "tcp", 80);
            mdnsStarted = true;
            addEventLog("mDNS ativo em alarmeesp.local");
        }
        if (wifiDisconnectedSinceMs != 0) {
            addEventLog("Wi-Fi reconectado IP=" + WiFi.localIP().toString());
        }
        wifiDisconnectedSinceMs = 0;
        return;
    }

    if (wifiDisconnectedSinceMs == 0) {
        wifiDisconnectedSinceMs = currentMillis;
        if (webServerStarted) {
            server.stop();
            webServerStarted = false;
        }
        if (mdnsStarted) {
            MDNS.end();
            mdnsStarted = false;
        }
        // Permite uma tentativa imediata quando a desconexao e detectada.
        lastWifiReconnectAttemptMs = currentMillis - WIFI_RECONNECT_ATTEMPT_INTERVAL_MS;
        addEventLog("Wi-Fi desconectado, iniciando reconexao automatica");
    }

    if (wifiConfigPortalActive) {
        if (currentMillis - wifiConfigPortalStartMs >= WIFI_CONFIG_PORTAL_TIMEOUT_MS) {
            wifiConfigPortalActive = false;
            ticker.detach();
            digitalWrite(BUILTIN_LED, LOW);
            addEventLog("Portal de configuracao Wi-Fi encerrado por timeout");
        } else {
            return;
        }
    }

    if (currentMillis - lastWifiReconnectAttemptMs >= WIFI_RECONNECT_ATTEMPT_INTERVAL_MS) {
        lastWifiReconnectAttemptMs = currentMillis;
        WiFi.reconnect();
        addEventLog("Tentativa de reconexao Wi-Fi");
    }

    if (currentMillis - wifiDisconnectedSinceMs >= WIFI_RESTART_IF_OFFLINE_MS) {
        addEventLog("Wi-Fi offline por muito tempo, reiniciando ESP32");
        delay(150);
        ESP.restart();
    }
}

bool isValidConfigFile(const char* path) {
    if (!SPIFFS.exists(path)) return false;

    File configFile = SPIFFS.open(path, "r");
    if (!configFile || configFile.size() == 0) {
        if (configFile) configFile.close();
        return false;
    }

    DynamicJsonDocument doc(32768);
    DeserializationError error = deserializeJson(doc, configFile);
    configFile.close();
    if (error || !doc.is<JsonObject>()) return false;

    String storedArmTime = doc["arm_time"] | "";
    String storedDisarmTime = doc["disarm_time"] | "";
    return normalizeTimeString(storedArmTime) && normalizeTimeString(storedDisarmTime);
}

void recoverConfigFiles() {
    if (isValidConfigFile(CONFIG_FILE)) {
        if (SPIFFS.exists(CONFIG_TEMP_FILE)) SPIFFS.remove(CONFIG_TEMP_FILE);
        return;
    }

    if (SPIFFS.exists(CONFIG_FILE)) SPIFFS.remove(CONFIG_FILE);

    if (isValidConfigFile(CONFIG_TEMP_FILE) && SPIFFS.rename(CONFIG_TEMP_FILE, CONFIG_FILE)) {
        addEventLog("Configuracao recuperada do arquivo temporario");
        return;
    }

    if (SPIFFS.exists(CONFIG_TEMP_FILE)) SPIFFS.remove(CONFIG_TEMP_FILE);
    if (isValidConfigFile(CONFIG_BACKUP_FILE) && SPIFFS.rename(CONFIG_BACKUP_FILE, CONFIG_FILE)) {
        addEventLog("Configuracao recuperada do backup");
        return;
    }

    addEventLog("Configuracao persistente invalida; usando valores padrao");
}

void loadConfig() {
    if (!spiffsReady) return;

    if (SPIFFS.exists(CONFIG_FILE)) {
        File configFile = SPIFFS.open(CONFIG_FILE, "r");
        if (configFile) {
            DynamicJsonDocument doc(32768);
            DeserializationError error = deserializeJson(doc, configFile);
            if (!error) {
                if (doc.containsKey("arm_time")) { strlcpy(armTime, doc["arm_time"], sizeof(armTime)); }
                if (doc.containsKey("disarm_time")) { strlcpy(disarmTime, doc["disarm_time"], sizeof(disarmTime)); }
                if (doc.containsKey("fallback_enabled")) { fallbackEnabled = doc["fallback_enabled"].as<bool>(); }
                if (doc.containsKey("fallback_priority")) { fallbackPriority = doc["fallback_priority"].as<bool>(); }
                if (doc.containsKey("pulse_duration")) { pulseDurationMs = doc["pulse_duration"].as<long>(); }
                
                if (doc.containsKey("cycle_on")) { alarmCycleDurationMs = doc["cycle_on"].as<long>(); }
                if (doc.containsKey("cycle_off")) { alarmCycleIntervalMs = doc["cycle_off"].as<long>(); }
                if (doc.containsKey("timeout_s")) { alarmTimeoutMs = doc["timeout_s"].as<long>() * 1000; } 

                JsonArray weekly = doc["weekly_schedule"].as<JsonArray>();
                if (!weekly.isNull()) {
                    int idx = 0;
                    for (JsonObject item : weekly) {
                        if (idx >= 7) break;
                        JsonArray slots = item["slots"].as<JsonArray>();
                        if (slots.isNull()) {
                            weeklySchedule[idx][0].enabled = item["enabled"] | false;
                            strlcpy(weeklySchedule[idx][0].arm, item["arm_time"] | armTime, sizeof(weeklySchedule[idx][0].arm));
                            strlcpy(weeklySchedule[idx][0].disarm, item["disarm_time"] | disarmTime, sizeof(weeklySchedule[idx][0].disarm));
                        } else {
                            int slotIndex = 0;
                            for (JsonObject slot : slots) {
                                if (slotIndex >= SCHEDULE_SLOTS_PER_DAY) break;
                                weeklySchedule[idx][slotIndex].enabled = slot["enabled"] | false;
                                strlcpy(weeklySchedule[idx][slotIndex].arm, slot["arm_time"] | armTime, sizeof(weeklySchedule[idx][slotIndex].arm));
                                strlcpy(weeklySchedule[idx][slotIndex].disarm, slot["disarm_time"] | disarmTime, sizeof(weeklySchedule[idx][slotIndex].disarm));
                                slotIndex++;
                            }
                        }
                        idx++;
                    }
                }

                JsonArray monthly = doc["monthly_schedule"].as<JsonArray>();
                if (!monthly.isNull()) {
                    int idx = 0;
                    for (JsonObject item : monthly) {
                        if (idx >= 31) break;
                        JsonArray slots = item["slots"].as<JsonArray>();
                        if (slots.isNull()) {
                            monthlySchedule[idx][0].enabled = item["enabled"] | false;
                            strlcpy(monthlySchedule[idx][0].arm, item["arm_time"] | armTime, sizeof(monthlySchedule[idx][0].arm));
                            strlcpy(monthlySchedule[idx][0].disarm, item["disarm_time"] | disarmTime, sizeof(monthlySchedule[idx][0].disarm));
                        } else {
                            int slotIndex = 0;
                            for (JsonObject slot : slots) {
                                if (slotIndex >= SCHEDULE_SLOTS_PER_DAY) break;
                                monthlySchedule[idx][slotIndex].enabled = slot["enabled"] | false;
                                strlcpy(monthlySchedule[idx][slotIndex].arm, slot["arm_time"] | armTime, sizeof(monthlySchedule[idx][slotIndex].arm));
                                strlcpy(monthlySchedule[idx][slotIndex].disarm, slot["disarm_time"] | disarmTime, sizeof(monthlySchedule[idx][slotIndex].disarm));
                                slotIndex++;
                            }
                        }
                        idx++;
                    }
                }

                sanitizeConfigValues();
                sanitizeSchedules();
            } else {
                Serial.println("Falha ao ler config.json, mantendo valores padrao.");
            }
            configFile.close();
        }
    }
}

bool saveConfig() {
    if (!shouldSaveConfig) return true;
    if (!spiffsReady) return false;

    DynamicJsonDocument doc(32768);
    doc["arm_time"] = armTime;
    doc["disarm_time"] = disarmTime;
    doc["fallback_enabled"] = fallbackEnabled;
    doc["fallback_priority"] = fallbackPriority;
    doc["pulse_duration"] = pulseDurationMs;
    
    doc["cycle_on"] = alarmCycleDurationMs;
    doc["cycle_off"] = alarmCycleIntervalMs;
    doc["timeout_s"] = alarmTimeoutMs / 1000; 

    JsonArray weekly = doc.createNestedArray("weekly_schedule");
    for (int day = 0; day < 7; day++) {
        JsonObject item = weekly.createNestedObject();
        JsonArray slots = item.createNestedArray("slots");
        for (int slot = 0; slot < SCHEDULE_SLOTS_PER_DAY; slot++) {
            JsonObject slotItem = slots.createNestedObject();
            slotItem["enabled"] = weeklySchedule[day][slot].enabled;
            slotItem["arm_time"] = weeklySchedule[day][slot].arm;
            slotItem["disarm_time"] = weeklySchedule[day][slot].disarm;
        }
    }

    JsonArray monthly = doc.createNestedArray("monthly_schedule");
    for (int day = 0; day < 31; day++) {
        JsonObject item = monthly.createNestedObject();
        JsonArray slots = item.createNestedArray("slots");
        for (int slot = 0; slot < SCHEDULE_SLOTS_PER_DAY; slot++) {
            JsonObject slotItem = slots.createNestedObject();
            slotItem["enabled"] = monthlySchedule[day][slot].enabled;
            slotItem["arm_time"] = monthlySchedule[day][slot].arm;
            slotItem["disarm_time"] = monthlySchedule[day][slot].disarm;
        }
    }
    
    if (SPIFFS.exists(CONFIG_TEMP_FILE)) SPIFFS.remove(CONFIG_TEMP_FILE);
    File configFile = SPIFFS.open(CONFIG_TEMP_FILE, "w");
    if (!configFile) return false;

    size_t bytesWritten = serializeJson(doc, configFile);
    configFile.flush();
    configFile.close();
    if (bytesWritten == 0 || !isValidConfigFile(CONFIG_TEMP_FILE)) {
        SPIFFS.remove(CONFIG_TEMP_FILE);
        return false;
    }

    if (SPIFFS.exists(CONFIG_BACKUP_FILE)) SPIFFS.remove(CONFIG_BACKUP_FILE);
    if (SPIFFS.exists(CONFIG_FILE) && !SPIFFS.rename(CONFIG_FILE, CONFIG_BACKUP_FILE)) {
        SPIFFS.remove(CONFIG_TEMP_FILE);
        return false;
    }

    if (!SPIFFS.rename(CONFIG_TEMP_FILE, CONFIG_FILE) || !isValidConfigFile(CONFIG_FILE)) {
        if (SPIFFS.exists(CONFIG_FILE)) SPIFFS.remove(CONFIG_FILE);
        if (SPIFFS.exists(CONFIG_BACKUP_FILE)) SPIFFS.rename(CONFIG_BACKUP_FILE, CONFIG_FILE);
        return false;
    }

    shouldSaveConfig = false;
    return true;
}

// --- AÇÃO CRÍTICA: Lógica de Reconhecimento e Rearme ---
void performAlarmAcknowledge() {
    if (alarmTriggered) {
        // Silencia a buzina e reseta o latch do alarme
        alarmTriggered = false;
        digitalWrite(RELAY_ALARM_PIN, LOW);
        alarmBlinkState = LOW;

        // Limpa a indicação de setores para o próximo ciclo de disparo
        clearViolationState();

        // Evita re-disparo imediato enquanto algum setor ainda estiver violado
        waitSensorsNormalizationAfterAck = false;
        for (int index = 0; index < SECTOR_COUNT; index++) {
            if (digitalRead(SECTOR_PINS[index]) == LOW) {
                waitSensorsNormalizationAfterAck = true;
                break;
            }
        }

        if (waitSensorsNormalizationAfterAck) {
            addEventLog("ACK: alarme silenciado, aguardando normalizacao sensores");
        } else {
            addEventLog("ACK: alarme silenciado");
        }
    }
}

bool requireControlAuth() {
    if (server.authenticate(controlUser, controlPassword)) {
        return true;
    }
    server.requestAuthentication();
    return false;
}

void setNoCacheHeaders() {
    server.sendHeader("Cache-Control", "no-store, no-cache, must-revalidate, max-age=0");
    server.sendHeader("Pragma", "no-cache");
    server.sendHeader("Expires", "0");
}

bool sendSpiffsFile(const char* path, const char* contentType) {
    if (!spiffsReady) return false;

    File file = SPIFFS.open(path, "r");
    if (!file) {
        return false;
    }

    setNoCacheHeaders();
    server.streamFile(file, contentType);
    file.close();
    return true;
}

const char* FALLBACK_INDEX_HTML = R"HTML(
<!doctype html>
<html lang="pt-BR">
<head>
    <meta charset="utf-8" />
    <meta name="viewport" content="width=device-width, initial-scale=1" />
    <title>Alarme ESP32 - SPIFFS ausente</title>
    <style>
        body { font-family: Arial, sans-serif; margin: 24px; background: #f5f9ff; color: #10233e; }
        .card { max-width: 760px; margin: 0 auto; background: #fff; border: 1px solid #cfe0ff; border-radius: 12px; padding: 16px; }
        h1 { margin-top: 0; }
        code { background: #eef4ff; padding: 2px 6px; border-radius: 4px; }
    </style>
</head>
<body>
    <div class="card">
        <h1>Pagina web nao encontrada no SPIFFS</h1>
        <p>O firmware iniciou, mas o arquivo <code>/index.html</code> nao esta no sistema de arquivos.</p>
        <p>No PlatformIO, execute: <code>pio run -t uploadfs</code></p>
        <p>Depois atualize esta pagina no navegador.</p>
        <p><a href="/diag">Abrir diagnostico</a></p>
    </div>
</body>
</html>
)HTML";

const char* FALLBACK_DIAG_HTML = R"HTML(
<!doctype html>
<html lang="pt-BR">
<head>
    <meta charset="utf-8" />
    <meta name="viewport" content="width=device-width, initial-scale=1" />
    <title>Diagnostico ESP32</title>
    <style>
        body { font-family: Arial, sans-serif; margin: 24px; background: #f5f9ff; color: #10233e; }
        .card { max-width: 760px; margin: 0 auto; background: #fff; border: 1px solid #cfe0ff; border-radius: 12px; padding: 16px; }
        pre { background: #081322; color: #d8e5ff; padding: 10px; border-radius: 8px; overflow: auto; }
    </style>
</head>
<body>
    <div class="card">
        <h1>Diagnostico (fallback)</h1>
        <p>Esta pagina de emergencia apareceu porque <code>/diag.html</code> nao esta no SPIFFS.</p>
        <p>Execute <code>pio run -t uploadfs</code> para enviar os arquivos da pasta <code>data/</code>.</p>
        <pre id="out">Carregando...</pre>
        <p><a href="/">Voltar</a></p>
    </div>
    <script>
        fetch('/api/diag')
            .then(function(r) { return r.json(); })
            .then(function(d) { document.getElementById('out').textContent = JSON.stringify(d, null, 2); })
            .catch(function(e) { document.getElementById('out').textContent = 'Erro ao consultar /api/diag: ' + e; });
    </script>
</body>
</html>
)HTML";

// --- WEB HANDLERS ---
void handleStatusAPI() {
    DynamicJsonDocument doc(1536);
    bool reed1Active = digitalRead(REED1_PIN) == LOW;
    bool reed2Active = digitalRead(REED2_PIN) == LOW;
    bool reed3Active = digitalRead(REED3_PIN) == LOW;
    bool reed4Active = digitalRead(REED4_PIN) == LOW;
    bool reed5Active = digitalRead(REED5_PIN) == LOW;
    bool reed6Active = digitalRead(REED6_PIN) == LOW;

    doc["current_time"] = currentTimeFormatted;
    doc["alarm_triggered"] = alarmTriggered; 
    doc["pulse_relay"] = digitalRead(RELAY_PULSE_PIN) == HIGH;
    doc["alarm_armed"] = alarmSystemArmed;
    doc["schedule_expected_armed"] = scheduleExpectedArmed;
    doc["schedule_state_matching"] = isScheduleStateMatching();
    doc["active_schedule_day"] = activeScheduleDay;
    doc["active_schedule_slot"] = activeScheduleSlotIndex >= 0 ? activeScheduleSlotIndex + 1 : 0;
    doc["reed1_active"] = reed1Active;
    doc["reed2_active"] = reed2Active;
    doc["reed3_active"] = reed3Active;
    doc["reed4_active"] = reed4Active;
    doc["reed5_active"] = reed5Active;
    doc["reed6_active"] = reed6Active;
    doc["sector1_violated"] = sectorViolated[0];
    doc["sector2_violated"] = sectorViolated[1];
    doc["sector3_violated"] = sectorViolated[2];
    doc["sector4_violated"] = sectorViolated[3];
    doc["sector5_violated"] = sectorViolated[4];
    doc["sector6_violated"] = sectorViolated[5];
    doc["violated_sector"] = violatedSector;
    doc["violated_gpio"] = violatedGpio;
    doc["violated_count"] = getViolatedCount();
    doc["active_arm_time"] = activeArmTime;
    doc["active_disarm_time"] = activeDisarmTime;
    doc["schedule_source"] = activeScheduleSource;
    
    String jsonResponse;
    serializeJson(doc, jsonResponse);
    setNoCacheHeaders();
    server.send(200, "application/json", jsonResponse);
}

void handleConfigAPI() {
    DynamicJsonDocument doc(32768);
    doc["fw_version"] = FW_VERSION;
    doc["arm_time"] = String(armTime);
    doc["disarm_time"] = String(disarmTime);
    doc["fallback_enabled"] = fallbackEnabled;
    doc["fallback_priority"] = fallbackPriority;
    doc["schedule_slots_per_day"] = SCHEDULE_SLOTS_PER_DAY;
    doc["pulse_duration"] = pulseDurationMs / 1000;
    doc["cycle_on"] = alarmCycleDurationMs;
    doc["cycle_off"] = alarmCycleIntervalMs;
    doc["timeout_s"] = alarmTimeoutMs / 1000;

    JsonArray weekly = doc.createNestedArray("weekly_schedule");
    for (int day = 0; day < 7; day++) {
        JsonObject item = weekly.createNestedObject();
        item["day_index"] = day;
        JsonArray slots = item.createNestedArray("slots");
        for (int slot = 0; slot < SCHEDULE_SLOTS_PER_DAY; slot++) {
            JsonObject slotItem = slots.createNestedObject();
            slotItem["enabled"] = weeklySchedule[day][slot].enabled;
            slotItem["arm_time"] = weeklySchedule[day][slot].arm;
            slotItem["disarm_time"] = weeklySchedule[day][slot].disarm;
        }
    }

    JsonArray monthly = doc.createNestedArray("monthly_schedule");
    for (int day = 0; day < 31; day++) {
        JsonObject item = monthly.createNestedObject();
        item["day"] = day + 1;
        JsonArray slots = item.createNestedArray("slots");
        for (int slot = 0; slot < SCHEDULE_SLOTS_PER_DAY; slot++) {
            JsonObject slotItem = slots.createNestedObject();
            slotItem["enabled"] = monthlySchedule[day][slot].enabled;
            slotItem["arm_time"] = monthlySchedule[day][slot].arm;
            slotItem["disarm_time"] = monthlySchedule[day][slot].disarm;
        }
    }

    String jsonResponse;
    serializeJson(doc, jsonResponse);
    setNoCacheHeaders();
    server.send(200, "application/json", jsonResponse);
}

void handleScheduleUpdateAPI() {
    if (!requireControlAuth()) return;
    if (server.method() != HTTP_POST) {
        server.send(405, "text/plain", "Method Not Allowed");
        return;
    }
    if (!spiffsReady) {
        server.send(503, "text/plain", "SPIFFS indisponivel; agendamento nao pode ser salvo");
        return;
    }

    String body = server.arg("plain");
    if (body.length() == 0) {
        server.send(400, "text/plain", "Body JSON ausente");
        return;
    }

    DynamicJsonDocument doc(32768);
    DeserializationError error = deserializeJson(doc, body);
    if (error) {
        server.send(400, "text/plain", "JSON invalido");
        return;
    }

    JsonArray weekly = doc["weekly"].as<JsonArray>();
    JsonArray monthly = doc["monthly"].as<JsonArray>();
    if (weekly.isNull() || monthly.isNull()) {
        server.send(400, "text/plain", "JSON deve conter weekly e monthly");
        return;
    }

    for (int index = 0; index < 7 && index < (int)weekly.size(); index++) {
        JsonObject item = weekly[index];
        JsonArray slots = item["slots"].as<JsonArray>();
        if (slots.isNull()) continue;
        for (int slot = 0; slot < SCHEDULE_SLOTS_PER_DAY && slot < (int)slots.size(); slot++) {
            JsonObject slotItem = slots[slot];
            String arm = String((const char*)(slotItem["arm_time"] | armTime));
            String disarm = String((const char*)(slotItem["disarm_time"] | disarmTime));
            if (!normalizeTimeString(arm) || !normalizeTimeString(disarm)) {
                server.send(400, "text/plain", "Horario semanal invalido");
                return;
            }
            weeklySchedule[index][slot].enabled = slotItem["enabled"] | false;
            strlcpy(weeklySchedule[index][slot].arm, arm.c_str(), sizeof(weeklySchedule[index][slot].arm));
            strlcpy(weeklySchedule[index][slot].disarm, disarm.c_str(), sizeof(weeklySchedule[index][slot].disarm));
        }
    }

    for (int index = 0; index < 31 && index < (int)monthly.size(); index++) {
        JsonObject item = monthly[index];
        JsonArray slots = item["slots"].as<JsonArray>();
        if (slots.isNull()) continue;
        for (int slot = 0; slot < SCHEDULE_SLOTS_PER_DAY && slot < (int)slots.size(); slot++) {
            JsonObject slotItem = slots[slot];
            String arm = String((const char*)(slotItem["arm_time"] | armTime));
            String disarm = String((const char*)(slotItem["disarm_time"] | disarmTime));
            if (!normalizeTimeString(arm) || !normalizeTimeString(disarm)) {
                server.send(400, "text/plain", "Horario mensal invalido");
                return;
            }
            monthlySchedule[index][slot].enabled = slotItem["enabled"] | false;
            strlcpy(monthlySchedule[index][slot].arm, arm.c_str(), sizeof(monthlySchedule[index][slot].arm));
            strlcpy(monthlySchedule[index][slot].disarm, disarm.c_str(), sizeof(monthlySchedule[index][slot].disarm));
        }
    }

    sanitizeSchedules();
    shouldSaveConfig = true;
    if (!saveConfig()) {
        addEventLog("Falha ao persistir agendamento via web");
        server.send(500, "text/plain", "Falha ao salvar agendamento no SPIFFS");
        return;
    }
    addEventLog("Agendamento semanal/mensal atualizado via web");
    server.send(200, "text/plain", "SCHEDULE UPDATED");
}

void handleDiagAPI() {
    DynamicJsonDocument doc(2048);
        doc["fw_version"] = FW_VERSION;
        doc["uptime_ms"] = millis();
        doc["free_heap"] = ESP.getFreeHeap();
        doc["min_free_heap"] = ESP.getMinFreeHeap();
        doc["wifi_connected"] = (WiFi.status() == WL_CONNECTED);
        doc["wifi_rssi"] = WiFi.RSSI();
        doc["ip"] = (WiFi.status() == WL_CONNECTED) ? WiFi.localIP().toString() : "0.0.0.0";
        doc["reset_reason"] = getResetReasonText();
        doc["alarm_armed"] = alarmSystemArmed;
        doc["schedule_expected_armed"] = scheduleExpectedArmed;
        doc["schedule_state_matching"] = isScheduleStateMatching();
        doc["active_schedule_day"] = activeScheduleDay;
        doc["active_schedule_slot"] = activeScheduleSlotIndex >= 0 ? activeScheduleSlotIndex + 1 : 0;
        doc["alarm_triggered"] = alarmTriggered;
        doc["pulse_active"] = pulseActive;
        doc["alarm_test_active"] = alarmTestActive;
        doc["wait_normalization"] = waitSensorsNormalizationAfterAck;
        doc["active_arm_time"] = activeArmTime;
        doc["active_disarm_time"] = activeDisarmTime;
        doc["schedule_source"] = activeScheduleSource;
        doc["ota_hostname"] = OTA_HOSTNAME;
        doc["ota_lan_enabled"] = true;
        doc["reed1_low"] = (digitalRead(REED1_PIN) == LOW);
        doc["reed2_low"] = (digitalRead(REED2_PIN) == LOW);
        doc["reed3_low"] = (digitalRead(REED3_PIN) == LOW);
        doc["reed4_low"] = (digitalRead(REED4_PIN) == LOW);
        doc["reed5_low"] = (digitalRead(REED5_PIN) == LOW);
        doc["reed6_low"] = (digitalRead(REED6_PIN) == LOW);

        String jsonResponse;
        serializeJson(doc, jsonResponse);
    setNoCacheHeaders();
        server.send(200, "application/json", jsonResponse);
}

void handleEventsAPI() {
    DynamicJsonDocument doc(12288);
        JsonArray events = doc.createNestedArray("events");

        for (int i = eventLogCount - 1; i >= 0; i--) {
                int idx = (eventLogHead - 1 - i + EVENT_LOG_CAPACITY) % EVENT_LOG_CAPACITY;
                JsonObject item = events.createNestedObject();
                item["uptime_ms"] = eventLog[idx].uptimeMs;
                item["time"] = eventLog[idx].timeText;
                item["message"] = eventLog[idx].message;
        }

        String jsonResponse;
        serializeJson(doc, jsonResponse);
    setNoCacheHeaders();
        server.send(200, "application/json", jsonResponse);
}

void handleHealthAPI() {
    StaticJsonDocument<768> doc;
    int weekDay = -1;
    int monthDay = -1;
    doc["ok"] = getCurrentDateParts(weekDay, monthDay) && isScheduleStateMatching();
    doc["uptime_ms"] = millis();
    doc["current_time"] = currentTimeFormatted;
    doc["ntp_valid"] = getCurrentDateParts(weekDay, monthDay);
    doc["wifi_connected"] = WiFi.status() == WL_CONNECTED;
    doc["schedule_source"] = activeScheduleSource;
    doc["schedule_expected_armed"] = scheduleExpectedArmed;
    doc["internal_armed"] = alarmSystemArmed;
    doc["state_matching"] = isScheduleStateMatching();
    doc["active_schedule_day"] = activeScheduleDay;
    doc["active_schedule_slot"] = activeScheduleSlotIndex >= 0 ? activeScheduleSlotIndex + 1 : 0;
    doc["active_arm_time"] = activeArmTime;
    doc["active_disarm_time"] = activeDisarmTime;

    String jsonResponse;
    serializeJson(doc, jsonResponse);
    setNoCacheHeaders();
    server.send(doc["ok"].as<bool>() ? 200 : 503, "application/json", jsonResponse);
}

void handlePersistentEventsAPI() {
    if (!sendSpiffsFile(EVENT_LOG_FILE, "application/x-ndjson")) {
        server.send(404, "text/plain", "Historico persistente ainda nao criado");
    }
}

void handleArchivedEventsAPI() {
    if (!sendSpiffsFile(EVENT_LOG_ARCHIVE_FILE, "application/x-ndjson")) {
        server.send(404, "text/plain", "Arquivo historico ainda nao criado");
    }
}

void handleDiagPage() {
    if (!sendSpiffsFile("/diag.html", "text/html")) {
        addEventLog("diag.html ausente no SPIFFS (fallback)");
        setNoCacheHeaders();
        server.send(200, "text/html", FALLBACK_DIAG_HTML);
    }
}

void handleManualPulse() {
    if (!requireControlAuth()) return;

    if (!pulseActive) {
        pulseActive = true;
        pulseStartTime = millis();

        requestLcdBacklight(20000);
        showTemporaryLcdLine3("Pulso manual ativo");
        
        digitalWrite(RELAY_PULSE_PIN, HIGH);
        alarmSystemArmed = true;    
        clearViolationState();
        
        alarmTriggered = false; 
        digitalWrite(RELAY_ALARM_PIN, LOW); 
        alarmBlinkState = LOW;  
        addEventLog("Pulso manual acionado (GPIO4) e sistema armado");
        
        server.send(200, "text/plain", "PULSE/TEST TRIGGERED (ALARM ARMED)");
    } else {
        server.send(409, "text/plain", "PULSE ALREADY ACTIVE");     
    }
}

void handleSectorTest() {
    if (!requireControlAuth()) return;

    int sector = server.arg("sector").toInt();
    if (sector < 1 || sector > SECTOR_COUNT) {
        server.send(400, "text/plain", "Parametro 'sector' invalido (1..6)");
        return;
    }

    int gpio = gpioBySector(sector);
    if (gpio < 0) {
        server.send(500, "text/plain", "GPIO do setor nao encontrado");
        return;
    }

    bool active = (digitalRead(gpio) == LOW);
    String stateText = active ? "ABERTO/ACIONADO" : "FECHADO/NORMAL";

    requestLcdBacklight(5000);
    showTemporaryLcdLine3("Teste S" + String(sector) + " G" + String(gpio) + " " + (active ? "ABERTO" : "OK"), 5000);
    addEventLog("Teste setor S" + String(sector) + " GPIO " + String(gpio) + " -> " + (active ? "ABERTO" : "FECHADO"));

    DynamicJsonDocument doc(256);
    doc["sector"] = sector;
    doc["gpio"] = gpio;
    doc["active"] = active;
    doc["state"] = stateText;

    String jsonResponse;
    serializeJson(doc, jsonResponse);
    setNoCacheHeaders();
    server.send(200, "application/json", jsonResponse);
}

void handleManualAlarmTest() {
    if (!requireControlAuth()) return;

    if (alarmTriggered) {
        server.send(409, "text/plain", "ALARM ACTIVE - TEST BLOCKED");
        return;
    }

    if (!alarmTestActive) {
        alarmTestActive = true;
        alarmTestStartTime = millis();

        requestLcdBacklight(20000);
        showTemporaryLcdLine3("Teste rele ativo");

        digitalWrite(RELAY_ALARM_PIN, HIGH);
        addEventLog("Teste manual rele alarme iniciado (GPIO25)");
        server.send(200, "text/plain", "ALARM RELAY TEST STARTED (2s)");
    } else {
        server.send(409, "text/plain", "ALARM RELAY TEST ALREADY ACTIVE");
    }
}

void handleAlarmAcknowledge() {
    if (!requireControlAuth()) return;

    bool wasTriggered = alarmTriggered;
    performAlarmAcknowledge();
    
    if (wasTriggered) {
        server.send(200, "text/plain", "ALARM ACKNOWLEDGED VIA WEB. System remains armed.");
    } else {
        server.send(200, "text/plain", "ALARM ALREADY DISARMED OR SILENCED.");
    }
}

void handleConfigUpdate() {
    if (!requireControlAuth()) return;

    if (server.method() == HTTP_POST) {
        if (!spiffsReady) {
            server.send(503, "text/plain", "SPIFFS indisponivel; configuracoes nao podem ser salvas");
            return;
        }
        
        String newArmTime = server.arg("arm_time");
        if (newArmTime.length() == 5) { newArmTime += ":00"; strlcpy(armTime, newArmTime.c_str(), sizeof(armTime)); }
        String newDisarmTime = server.arg("disarm_time");
        if (newDisarmTime.length() == 5) { newDisarmTime += ":00"; strlcpy(disarmTime, newDisarmTime.c_str(), sizeof(disarmTime)); }
        fallbackEnabled = server.hasArg("fallback_enabled");
        fallbackPriority = server.hasArg("fallback_priority");
        if (!fallbackEnabled) fallbackPriority = false;
        long newDurationSeconds = server.arg("pulse_duration").toInt();
        if (newDurationSeconds > 0) { pulseDurationMs = newDurationSeconds * 1000; }
        alarmCycleDurationMs = server.arg("cycle_on").toInt();
        alarmCycleIntervalMs = server.arg("cycle_off").toInt();
        alarmTimeoutMs = server.arg("timeout_s").toInt() * 1000;
        sanitizeConfigValues();

        shouldSaveConfig = true;
        if (!saveConfig()) {
            addEventLog("Falha ao persistir configuracoes via web");
            server.send(500, "text/plain", "Falha ao salvar configuracoes no SPIFFS");
            return;
        }
        server.sendHeader("Location", "/");
        server.send(303, "text/plain", "Settings Updated!");
    } else {
        server.send(405, "text/plain", "Method Not Allowed");
    }
}

void handleRoot() {
    if (!sendSpiffsFile("/index.html", "text/html")) {
        addEventLog("index.html ausente no SPIFFS (fallback)");
        setNoCacheHeaders();
        server.send(200, "text/html", FALLBACK_INDEX_HTML);
    }
}

// --- SETUP ---

void setup() {
    Serial.begin(115200);   
    addEventLog("Boot: iniciando firmware " + String(FW_VERSION) + " | Reset=" + getResetReasonText());

    Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
    //lcd.begin();
    lcd.init();
    requestLcdBacklight(15000);
    lcd.clear();
    lcdPrintLine(0, "Versao: " + String(FW_VERSION));
    lcdPrintLine(1, "Alarme Setor");
    lcdPrintLine(2, "I2C SDA:21 SCL:22");
    lcdPrintLine(3, "Aguarde Wi-Fi...");

    // Configuração de Pinos de ENTRADA 
    pinMode(REED1_PIN, INPUT_PULLUP);
    pinMode(REED2_PIN, INPUT_PULLUP);
    pinMode(REED3_PIN, INPUT_PULLUP); 
    pinMode(REED4_PIN, INPUT_PULLUP);
    pinMode(REED5_PIN, INPUT_PULLUP);
    pinMode(REED6_PIN, INPUT_PULLUP);
    pinMode(ACK_BUTTON_PIN, INPUT_PULLUP); 
    pinMode(WIFI_RESET_BUTTON_PIN, INPUT_PULLUP);
    
    // Configuração de Pinos de SAÍDA (Relés e LED)
    pinMode(RELAY_PULSE_PIN, OUTPUT);
    digitalWrite(RELAY_PULSE_PIN, LOW);
    pinMode(RELAY_ALARM_PIN, OUTPUT);
    digitalWrite(RELAY_ALARM_PIN, LOW); 
    
    pinMode(BUILTIN_LED, OUTPUT);
    digitalWrite(BUILTIN_LED, HIGH); 
    
    // Configuração do LED de Alarme Armado (GPIO18)
    pinMode(ALARM_ARMED_LED_PIN, OUTPUT);
    digitalWrite(ALARM_ARMED_LED_PIN, LOW); 

    // Configuração do LED RGB Ânodo Comum (PWM) para API do core Arduino-ESP32 2.x
    ledcSetup(RGB_RED_CHANNEL, RGB_PWM_FREQ_HZ, RGB_PWM_BITS);
    ledcSetup(RGB_GREEN_CHANNEL, RGB_PWM_FREQ_HZ, RGB_PWM_BITS);
    ledcSetup(RGB_BLUE_CHANNEL, RGB_PWM_FREQ_HZ, RGB_PWM_BITS);
    ledcAttachPin(RGB_RED_PIN, RGB_RED_CHANNEL);
    ledcAttachPin(RGB_GREEN_PIN, RGB_GREEN_CHANNEL);
    ledcAttachPin(RGB_BLUE_PIN, RGB_BLUE_CHANNEL);
    writeRgbCommonAnode(false, false, false);

    // Inicializa SPIFFS e carrega configs
    if (!SPIFFS.begin(false)) {
        Serial.println("SPIFFS Mount Failed! Continuing without persistent storage.");
        addEventLog("SPIFFS indisponivel; dados preservados e persistencia desativada");
    } else {
        spiffsReady = true;
        Serial.println("SPIFFS Mounted Successfully.");
        eventPersistenceReady = true;
        addEventLog("Historico persistente iniciado");
    }
    initDefaultSchedules();
    if (spiffsReady) recoverConfigFiles();
    loadConfig();
    loadAuthConfig();
    Serial.printf("Horario configurado - Armar: %s | Desarmar: %s\n", armTime, disarmTime);
    ticker.attach(0.6, tick);

    // --- WiFiManager e Conexão não bloqueante ---
    wifiManager.setConfigPortalTimeout(120);
    wifiManager.setAPCallback(configModeCallback); 
    wifiManager.setSaveConfigCallback(saveConfigCallback);
    wifiManager.setConfigPortalBlocking(false);
    WiFi.mode(WIFI_STA);
    WiFi.persistent(true);
    WiFi.setAutoReconnect(true);
    wifiManager.autoConnect(WIFI_AP_NAME, WIFI_AP_PASSWORD);
    wifiDisconnectedSinceMs = 0;
    lastWifiReconnectAttemptMs = millis();

    if (WiFi.status() == WL_CONNECTED) {
        addEventLog("Wi-Fi conectado IP=" + WiFi.localIP().toString());
    } else {
        addEventLog("Boot finalizado sem Wi-Fi; conexao segue em segundo plano");
    }

    if (!wifiConfigPortalActive) {
        ticker.detach();
        digitalWrite(BUILTIN_LED, LOW);
    }
    
    // --- mDNS, OTA, NTP (Setup de Comunicação) ---
    if (WiFi.status() == WL_CONNECTED && MDNS.begin("alarmeesp")) {
        MDNS.addService("http", "tcp", 80);
        mdnsStarted = true;
    }
    ArduinoOTA.setHostname(OTA_HOSTNAME); 
    ArduinoOTA.setPassword((const char *)otaLanPassword);
    
    ArduinoOTA
        .onStart([]() {
        String type;
        if (ArduinoOTA.getCommand() == U_FLASH)
            type = "sketch";
        else // U_SPIFFS
            type = "filesystem";
        Serial.println("Start updating " + type);
        })
        .onEnd([]() {
        Serial.println("\nEnd");
        })
        .onProgress([](unsigned int progress, unsigned int total) {
        Serial.printf("Progress: %u%%\r", (progress / (total / 100)));
        })
        .onError([](ota_error_t error) {
        Serial.printf("Error[%u]: ", error);
        if (error == OTA_AUTH_ERROR) Serial.println("Auth Failed");
        else if (error == OTA_BEGIN_ERROR) Serial.println("Begin Failed");
        else if (error == OTA_CONNECT_ERROR) Serial.println("Connect Failed");
        else if (error == OTA_RECEIVE_ERROR) Serial.println("Receive Failed");
        else if (error == OTA_END_ERROR) Serial.println("End Failed");
        });
    Serial.println("OTA LAN configurado; inicio apos conexao Wi-Fi");
    Serial.printf("OTA LAN Hostname: %s\n", OTA_HOSTNAME);
    Serial.printf("OTA LAN Senha: %s\n", otaLanPassword);
    
    configTime(
        BRAZIL_UTC_OFFSET_SECONDS,
        0,
        "br.pool.ntp.org",
        "pool.ntp.org",
        "time.google.com"
    );

    // --- Web Server Setup ---
    // OTA web em /update (padrao esperado por ferramentas).
    httpUpdater.setup(&server, "/update", otaWebUser, otaWebPassword);
    server.on("/", HTTP_GET, handleRoot);
    server.on("/api/config/update", HTTP_POST, handleConfigUpdate);
    server.on("/api/status", HTTP_GET, handleStatusAPI);
    server.on("/api/config", HTTP_GET, handleConfigAPI);
    server.on("/api/diag", HTTP_GET, handleDiagAPI);
    server.on("/api/events", HTTP_GET, handleEventsAPI);
    server.on("/api/events/history", HTTP_GET, handlePersistentEventsAPI);
    server.on("/api/events/archive", HTTP_GET, handleArchivedEventsAPI);
    server.on("/api/health", HTTP_GET, handleHealthAPI);
    server.on("/api/pulse", HTTP_GET, handleManualPulse);
    server.on("/api/test-sector", HTTP_GET, handleSectorTest);
    server.on("/api/alarm-test", HTTP_GET, handleManualAlarmTest);
    server.on("/api/ack", HTTP_GET, handleAlarmAcknowledge);      
    server.on("/api/schedule", HTTP_POST, handleScheduleUpdateAPI);
    server.on("/diag", HTTP_GET, handleDiagPage);

    Serial.println("Servidor web configurado; inicio apos conexao Wi-Fi");
    updateLcdStatus();
    updateRgbIndicator(millis());
}


// --- LOOP PRINCIPAL ---

void loop() {
    // Funções de serviço
    wifiManager.process();
    if (otaStarted) ArduinoOTA.handle();
    if (webServerStarted) server.handleClient();
    // CORREÇÃO FINAL: Revertido para MDNS.update() devido à sua versão do ESP32 core.
   // MDNS.update(); 

    unsigned long currentMillis = millis(); 
    ensureWifiConnection(currentMillis);

    // --- 0. BOTÃO FÍSICO RESET WI-FI (GPIO14, pressão longa) ---
    bool wifiResetPressed = (digitalRead(WIFI_RESET_BUTTON_PIN) == LOW);
    if (wifiResetPressed) {
        if (wifiResetPressStartMs == 0) {
            wifiResetPressStartMs = currentMillis;
        }

        if (!wifiResetTriggered && (currentMillis - wifiResetPressStartMs >= WIFI_RESET_HOLD_MS)) {
            wifiResetTriggered = true;
            addEventLog("Reset Wi-Fi solicitado por botao fisico (GPIO14)");
            lcdPrintLine(3, "Reset Wi-Fi...");

            WiFiManager wifiManager;
            wifiManager.resetSettings();
            WiFi.disconnect(true, true);

            delay(300);
            ESP.restart();
        }
    } else {
        wifiResetPressStartMs = 0;
        wifiResetTriggered = false;
    }

    // --- 0. LÓGICA DE BOTÃO FÍSICO (ACK) ---
    // Usando o GPIO5 com INPUT_PULLUP (Ativo em LOW)
    int reading = digitalRead(ACK_BUTTON_PIN);

    if (reading != lastButtonReading) {
        lastDebounceTime = currentMillis;
    }
    
    if ((currentMillis - lastDebounceTime) > debounceDelay) {
        if (reading != stableButtonState) {
            stableButtonState = reading;
            // Detecta a borda de descida (pressão do botão: HIGH -> LOW)
            if (stableButtonState == LOW) {
                requestLcdBacklight(8000);
                showTemporaryLcdLine3("LCD despertado", 1500);
                performAlarmAcknowledge();
            }
        }
    }
    lastButtonReading = reading;  

    // LED de Alarme Armado/Desarmado (GPIO18)
    digitalWrite(ALARM_ARMED_LED_PIN, alarmSystemArmed ? HIGH : LOW);

    // --- 0.5 TESTE MANUAL TEMPORIZADO DO RELÉ DE ALARME ---
    if (alarmTestActive && !alarmTriggered) {
        if (currentMillis - alarmTestStartTime >= alarmTestDurationMs) {
            alarmTestActive = false;
            digitalWrite(RELAY_ALARM_PIN, LOW);
        }
    }

    // --- 1. LÓGICA DE DETECÇÃO DE DISPARO (Latch Inicial) ---
    // Após ACK, aguarda todos os sensores voltarem ao normal (HIGH) antes de permitir novo disparo
    if (waitSensorsNormalizationAfterAck) {
        bool sensorsBackToNormal = true;
        for (int index = 0; index < SECTOR_COUNT; index++) {
            if (digitalRead(SECTOR_PINS[index]) == LOW) {
                sensorsBackToNormal = false;
                break;
            }
        }
        if (sensorsBackToNormal) {
            waitSensorsNormalizationAfterAck = false;
        }
    }

    if (alarmSystemArmed && !alarmTriggered) { 
        if (waitSensorsNormalizationAfterAck) {
            // ACK ativo: bloqueia novos disparos até normalização dos sensores
        } else {
        // Lógica ATIVA em LOW para os sensores Reed Switch
        int triggeredSector = 0;

        for (int index = 0; index < SECTOR_COUNT; index++) {
            if (digitalRead(SECTOR_PINS[index]) == LOW) {
                int sector = index + 1;
                registerSectorViolation(sector, currentMillis);
                if (triggeredSector == 0) triggeredSector = sector;
            }
        }

        if (triggeredSector > 0) {
            alarmTestActive = false;
            
            violatedSector = triggeredSector;
            violatedGpio = gpioBySector(triggeredSector);
            alarmTriggered = true;      
            alarmActiveTime = currentMillis;    
            alarmCycleTime = currentMillis;     
            alarmBlinkState = HIGH;         
            digitalWrite(RELAY_ALARM_PIN, HIGH);    
            addEventLog("DISPARO: setor " + String(triggeredSector) + " GPIO " + String(violatedGpio));
        }
        }
    }

    // Continua registrando a ordem de setores violados enquanto o alarme estiver ativo
    if (alarmSystemArmed && alarmTriggered) {
        for (int index = 0; index < SECTOR_COUNT; index++) {
            if (digitalRead(SECTOR_PINS[index]) == LOW) {
                registerSectorViolation(index + 1, currentMillis);
            }
        }
    }

    // --- 2. LÓGICA DE ALARME INTERMITENTE E AUTO-RESET ---
    if (alarmTriggered) {
        // 2a. Lógica de AUTO-RESET (Timeout)
        if (currentMillis - alarmActiveTime >= alarmTimeoutMs) {
            // Auto-reset
            alarmTriggered = false;
            digitalWrite(RELAY_ALARM_PIN, LOW);
            alarmBlinkState = LOW;
            addEventLog("Auto-reset por timeout do alarme");
            
        }   
        // 2b. Lógica de INTERMITÊNCIA (Blink)
        else {
            if (alarmBlinkState == HIGH) {
                if (currentMillis - alarmCycleTime >= alarmCycleDurationMs) {
                    digitalWrite(RELAY_ALARM_PIN, LOW);
                    alarmBlinkState = LOW;
                    alarmCycleTime = currentMillis; 
                }
            } else {
                if (currentMillis - alarmCycleTime >= alarmCycleIntervalMs) {
                    digitalWrite(RELAY_ALARM_PIN, HIGH);
                    alarmBlinkState = HIGH;
                    alarmCycleTime = currentMillis; 
                }
            }
        }
    }

    // --- 3. Lógica de Pulso Temporizado e Agendamento (1 vez por segundo) ---
    if (currentMillis - lastCheck >= checkInterval) {
        lastCheck = currentMillis;
        saveConfig();     

        time_t now = time(nullptr);
        if (now >= MIN_VALID_EPOCH) {
            struct tm localTm;
            localtime_r(&now, &localTm);
            char timeBuffer[9];
            strftime(timeBuffer, sizeof(timeBuffer), "%H:%M:%S", &localTm);
            currentTimeFormatted = timeBuffer;
        } else {
            currentTimeFormatted = "--:--:--";
        }
        selectActiveSchedule();
        updateLcdStatus();

        String currentMinute = currentTimeFormatted.substring(0, 5);
        bool scheduleStartsNow = activeScheduleStartsAtMinute(currentMinute);
        bool insideArmedWindow = isInsideActiveSchedule(currentTimeFormatted);
        scheduleExpectedArmed = insideArmedWindow;
        
        // 3a. LÓGICA DE INÍCIO DE PULSO/ARMA (Manual ou Agendado)
        if (!pulseActive) {
            if (scheduleStartsNow && !alarmSystemArmed && !currentMinute.equals(lastArmTriggerMinute)) {
                lastArmTriggerMinute = currentMinute;
                
                pulseActive = true;
                pulseStartTime = currentMillis;
                lastScheduleCommandMs = currentMillis;
                digitalWrite(RELAY_PULSE_PIN, HIGH);    
                
                alarmSystemArmed = true;    
                
                // Reset/Desarme de segurança
                clearViolationState();
                alarmTriggered = false;
                waitSensorsNormalizationAfterAck = false;
                digitalWrite(RELAY_ALARM_PIN, LOW);  
                alarmBlinkState = LOW;
                addEventLog("ARMAR agendado: " + activeScheduleContext());
            }
        }
        if (!scheduleStartsNow) {
            lastArmTriggerMinute = "";
        }
        
        // 3b. LÓGICA DE FIM DE PULSO/DESARME (Manual ou Agendado)
        if (pulseActive) {
            if (currentMillis - pulseStartTime >= pulseDurationMs) {     
                
                pulseActive = false;
                digitalWrite(RELAY_PULSE_PIN, LOW); // DESLIGA Relé do Pulso
                addEventLog("Pulso finalizado");
            }
        }

        // 3c. LÓGICA ROBUSTA DE DESARME POR JANELA HORÁRIA
        if (!insideArmedWindow) {
            bool hadAnyActiveState = alarmSystemArmed || alarmTriggered || pulseActive;
            
            // DESARMA TUDO
            alarmSystemArmed = false;     
            clearViolationState();
            alarmTriggered = false;
            waitSensorsNormalizationAfterAck = false;
            
            // Garante que ambos os relés estejam DESLIGADOS
            digitalWrite(RELAY_PULSE_PIN, LOW);  
            digitalWrite(RELAY_ALARM_PIN, LOW);  
            
            pulseActive = false;    
            alarmBlinkState = LOW;

            if (hadAnyActiveState) {
                lastScheduleCommandMs = currentMillis;
                addEventLog("DESARME por janela horaria: " + activeScheduleContext());
            }
        }

        bool commandGraceElapsed = currentMillis - lastScheduleCommandMs >= (unsigned long)(pulseDurationMs + 2000);
        if (commandGraceElapsed) {
            bool stateMatches = isScheduleStateMatching();
            if (!scheduleMatchStateKnown || stateMatches != lastScheduleMatchState) {
                scheduleMatchStateKnown = true;
                lastScheduleMatchState = stateMatches;
                String detail = activeScheduleContext()
                    + " esperado=" + String(scheduleExpectedArmed ? "armado" : "desarmado")
                    + " interno=" + String(alarmSystemArmed ? "armado" : "desarmado");
                addEventLog(String(stateMatches ? "AGENDA OK: " : "DIVERGENCIA AGENDA: ") + detail);
            }
        }
    }

    updateRgbIndicator(currentMillis);
}
