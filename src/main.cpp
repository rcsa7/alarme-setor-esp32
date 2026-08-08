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
#include <WiFiUdp.h>
#include <ArduinoOTA.h>
#include <WebServer.h>                
#include <DNSServer.h>
#include <WiFiManager.h>              
#include <Ticker.h>                   
#include <NTPClient.h>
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

#define FW_VERSION "v1.6.4_080826"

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
#define AUTH_CONFIG_FILE "/auth.json"
bool shouldSaveConfig = false;
char armTime[9] = "22:00:00";
char disarmTime[9] = "06:00:00";
long pulseDurationMs = 5000;
long alarmCycleDurationMs = 500;
long alarmCycleIntervalMs = 500;
long alarmTimeoutMs = 120000;

struct ScheduleSlot {
    bool enabled;
    char arm[9];
    char disarm[9];
};

const uint8_t MAX_WINDOWS_PER_DAY = 3;
ScheduleSlot weeklySchedule[7][MAX_WINDOWS_PER_DAY];
ScheduleSlot monthlySchedule[31][MAX_WINDOWS_PER_DAY];
ScheduleSlot activeScheduleWindows[MAX_WINDOWS_PER_DAY];
uint8_t activeScheduleWindowCount = 0;
char activeArmTime[9] = "22:00:00";
char activeDisarmTime[9] = "06:00:00";
char activeScheduleSource[16] = "fallback";

// --- OBJETOS E ESTADOS ---
WiFiUDP ntpUDP;
const long BRAZIL_UTC_OFFSET_SECONDS = -3 * 3600; // Brasil (BRT)
NTPClient ntp(ntpUDP, "br.pool.ntp.org", BRAZIL_UTC_OFFSET_SECONDS, 60000);
WebServer server(80);                       
HTTPUpdateServer httpUpdater;              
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
bool waitSensorsNormalizationAfterAck = false;
bool scheduleStateInitialized = false;
bool previousInsideArmedWindow = false;
const unsigned long WIFI_RESET_HOLD_MS = 8000;
unsigned long wifiResetPressStartMs = 0;
bool wifiResetTriggered = false;
bool wifiConfigPortalActive = false;
const unsigned long LCD_TEMP_MESSAGE_MS = 3000;
const unsigned long LCD_BACKLIGHT_HOLD_MS = 8000;
char lcdTempLine3[21] = "";
unsigned long lcdTempLine3UntilMs = 0;
unsigned long lcdBacklightUntilMs = 0;

void lcdPrintLine(uint8_t row, const String& text);
void requestLcdBacklight(unsigned long durationMs = LCD_BACKLIGHT_HOLD_MS);

const uint8_t EVENT_LOG_CAPACITY = 40;
struct EventLogEntry {
    unsigned long uptimeMs;
    char timeText[10];
    char message[96];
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
    if (timeText.length() < 8) {
        timeText = "--:--:--";
    }

    strlcpy(entry.timeText, timeText.c_str(), sizeof(entry.timeText));
    strlcpy(entry.message, message.c_str(), sizeof(entry.message));

    eventLogHead = (eventLogHead + 1) % EVENT_LOG_CAPACITY;
    if (eventLogCount < EVENT_LOG_CAPACITY) {
        eventLogCount++;
    }

    Serial.println("[EVENT] " + String(entry.timeText) + " " + message);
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

    if (SPIFFS.exists(AUTH_CONFIG_FILE)) {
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

void setDayScheduleDefault(ScheduleSlot daySlots[], bool firstSlotEnabled, const char* arm, const char* disarm) {
    for (int slotIndex = 0; slotIndex < MAX_WINDOWS_PER_DAY; slotIndex++) {
        bool enabled = (slotIndex == 0) ? firstSlotEnabled : false;
        setScheduleSlotDefault(daySlots[slotIndex], enabled, arm, disarm);
    }
}

void initDefaultSchedules() {
    for (int index = 0; index < 7; index++) {
        setDayScheduleDefault(weeklySchedule[index], true, armTime, disarmTime);
    }

    for (int index = 0; index < 31; index++) {
        setDayScheduleDefault(monthlySchedule[index], false, armTime, disarmTime);
    }
}

void sanitizeDaySchedule(ScheduleSlot daySlots[]) {
    for (int slotIndex = 0; slotIndex < MAX_WINDOWS_PER_DAY; slotIndex++) {
        String arm = String(daySlots[slotIndex].arm);
        String disarm = String(daySlots[slotIndex].disarm);

        if (!normalizeTimeString(arm)) arm = String(armTime);
        if (!normalizeTimeString(disarm)) disarm = String(disarmTime);

        strlcpy(daySlots[slotIndex].arm, arm.c_str(), sizeof(daySlots[slotIndex].arm));
        strlcpy(daySlots[slotIndex].disarm, disarm.c_str(), sizeof(daySlots[slotIndex].disarm));
    }
}

void sanitizeSchedules() {
    for (int index = 0; index < 7; index++) {
        sanitizeDaySchedule(weeklySchedule[index]);
    }

    for (int index = 0; index < 31; index++) {
        sanitizeDaySchedule(monthlySchedule[index]);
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

bool dayHasEnabledSlots(const ScheduleSlot daySlots[]) {
    for (int slotIndex = 0; slotIndex < MAX_WINDOWS_PER_DAY; slotIndex++) {
        if (daySlots[slotIndex].enabled) return true;
    }
    return false;
}

void copyDayToActiveSchedule(const ScheduleSlot daySlots[]) {
    activeScheduleWindowCount = 0;
    for (int slotIndex = 0; slotIndex < MAX_WINDOWS_PER_DAY; slotIndex++) {
        if (!daySlots[slotIndex].enabled) continue;

        activeScheduleWindows[activeScheduleWindowCount] = daySlots[slotIndex];
        activeScheduleWindowCount++;
        if (activeScheduleWindowCount >= MAX_WINDOWS_PER_DAY) break;
    }
}

void setActiveWindowSummary(const String& currentTime) {
    if (activeScheduleWindowCount == 0) {
        strlcpy(activeArmTime, armTime, sizeof(activeArmTime));
        strlcpy(activeDisarmTime, disarmTime, sizeof(activeDisarmTime));
        return;
    }

    strlcpy(activeArmTime, activeScheduleWindows[0].arm, sizeof(activeArmTime));
    strlcpy(activeDisarmTime, activeScheduleWindows[0].disarm, sizeof(activeDisarmTime));

    for (int index = 0; index < activeScheduleWindowCount; index++) {
        if (isInsideArmedWindow(currentTime, String(activeScheduleWindows[index].arm), String(activeScheduleWindows[index].disarm))) {
            strlcpy(activeArmTime, activeScheduleWindows[index].arm, sizeof(activeArmTime));
            strlcpy(activeDisarmTime, activeScheduleWindows[index].disarm, sizeof(activeDisarmTime));
            return;
        }
    }
}

bool getCurrentDateParts(int& weekDay, int& monthDay) {
    unsigned long epoch = ntp.getEpochTime();
    if (epoch < 100000) return false;

    time_t localEpoch = (time_t)epoch;
    struct tm localTm;
    gmtime_r(&localEpoch, &localTm);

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

    setDayScheduleDefault(activeScheduleWindows, true, armTime, disarmTime);
    activeScheduleWindowCount = 1;
    strlcpy(activeArmTime, armTime, sizeof(activeArmTime));
    strlcpy(activeDisarmTime, disarmTime, sizeof(activeDisarmTime));
    strlcpy(activeScheduleSource, "fallback", sizeof(activeScheduleSource));

    if (!getCurrentDateParts(weekDay, monthDay)) {
        setActiveWindowSummary(currentTimeFormatted);
        return;
    }

    if (dayHasEnabledSlots(monthlySchedule[monthDay - 1])) {
        copyDayToActiveSchedule(monthlySchedule[monthDay - 1]);
        strlcpy(activeScheduleSource, "monthly", sizeof(activeScheduleSource));
        setActiveWindowSummary(currentTimeFormatted);
        return;
    }

    if (dayHasEnabledSlots(weeklySchedule[weekDay])) {
        copyDayToActiveSchedule(weeklySchedule[weekDay]);
        strlcpy(activeScheduleSource, "weekly", sizeof(activeScheduleSource));
        setActiveWindowSummary(currentTimeFormatted);
        return;
    }

    setActiveWindowSummary(currentTimeFormatted);
}

bool isInsideAnyArmedWindow(const String& currentTime, const ScheduleSlot scheduleSlots[], int slotCount) {
    for (int slotIndex = 0; slotIndex < slotCount; slotIndex++) {
        if (!scheduleSlots[slotIndex].enabled) continue;
        if (isInsideArmedWindow(currentTime, String(scheduleSlots[slotIndex].arm), String(scheduleSlots[slotIndex].disarm))) {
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
    String line = text;
    if (line.length() > 20) {
        line = line.substring(0, 20);
    }

    lcd.setCursor(0, row);
    lcd.print(line);

    int spacesToFill = 20 - line.length();
    for (int index = 0; index < spacesToFill; index++) {
        lcd.print(' ');
    }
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
    lcd.backlight();
}

void applyLcdBacklightPolicy() {
    bool criticalState = pulseActive || alarmTestActive || alarmTriggered || wifiConfigPortalActive;
    bool holdActive = (long)(millis() - lcdBacklightUntilMs) < 0;

    // Liga durante eventos ou janela temporaria; fora disso, desliga.
    if (criticalState || holdActive) {
        lcd.backlight();
    } else {
        lcd.noBacklight();
    }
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

void loadConfig() {
    if (SPIFFS.exists(CONFIG_FILE)) {
        File configFile = SPIFFS.open(CONFIG_FILE, "r");
        if (configFile) {
            DynamicJsonDocument doc(32768);
            DeserializationError error = deserializeJson(doc, configFile);
            if (!error) {
                if (doc.containsKey("arm_time")) { strlcpy(armTime, doc["arm_time"], sizeof(armTime)); }
                if (doc.containsKey("disarm_time")) { strlcpy(disarmTime, doc["disarm_time"], sizeof(disarmTime)); }
                if (doc.containsKey("pulse_duration")) { pulseDurationMs = doc["pulse_duration"].as<long>(); }
                
                if (doc.containsKey("cycle_on")) { alarmCycleDurationMs = doc["cycle_on"].as<long>(); }
                if (doc.containsKey("cycle_off")) { alarmCycleIntervalMs = doc["cycle_off"].as<long>(); }
                if (doc.containsKey("timeout_s")) { alarmTimeoutMs = doc["timeout_s"].as<long>() * 1000; } 

                JsonArray weekly = doc["weekly_schedule"].as<JsonArray>();
                if (!weekly.isNull()) {
                    int idx = 0;
                    for (JsonVariant itemVariant : weekly) {
                        if (idx >= 7) break;
                        JsonObject dayObj = itemVariant.as<JsonObject>();
                        JsonArray windows = dayObj["windows"].as<JsonArray>();

                        if (!windows.isNull()) {
                            setDayScheduleDefault(weeklySchedule[idx], false, armTime, disarmTime);
                            for (int slotIndex = 0; slotIndex < MAX_WINDOWS_PER_DAY && slotIndex < (int)windows.size(); slotIndex++) {
                                JsonObject slotObj = windows[slotIndex].as<JsonObject>();
                                bool enabled = slotObj["enabled"] | false;

                                String arm = String((const char*)(slotObj["arm_time"] | armTime));
                                String disarm = String((const char*)(slotObj["disarm_time"] | disarmTime));
                                if (!normalizeTimeString(arm)) arm = String(armTime);
                                if (!normalizeTimeString(disarm)) disarm = String(disarmTime);

                                weeklySchedule[idx][slotIndex].enabled = enabled;
                                strlcpy(weeklySchedule[idx][slotIndex].arm, arm.c_str(), sizeof(weeklySchedule[idx][slotIndex].arm));
                                strlcpy(weeklySchedule[idx][slotIndex].disarm, disarm.c_str(), sizeof(weeklySchedule[idx][slotIndex].disarm));
                            }
                        } else {
                            bool enabled = dayObj["enabled"] | false;
                            String arm = String((const char*)(dayObj["arm_time"] | armTime));
                            String disarm = String((const char*)(dayObj["disarm_time"] | disarmTime));
                            if (!normalizeTimeString(arm)) arm = String(armTime);
                            if (!normalizeTimeString(disarm)) disarm = String(disarmTime);

                            setDayScheduleDefault(weeklySchedule[idx], false, armTime, disarmTime);
                            weeklySchedule[idx][0].enabled = enabled;
                            strlcpy(weeklySchedule[idx][0].arm, arm.c_str(), sizeof(weeklySchedule[idx][0].arm));
                            strlcpy(weeklySchedule[idx][0].disarm, disarm.c_str(), sizeof(weeklySchedule[idx][0].disarm));
                        }
                        idx++;
                    }
                }

                JsonArray monthly = doc["monthly_schedule"].as<JsonArray>();
                if (!monthly.isNull()) {
                    int idx = 0;
                    for (JsonVariant itemVariant : monthly) {
                        if (idx >= 31) break;
                        JsonObject dayObj = itemVariant.as<JsonObject>();
                        JsonArray windows = dayObj["windows"].as<JsonArray>();

                        if (!windows.isNull()) {
                            setDayScheduleDefault(monthlySchedule[idx], false, armTime, disarmTime);
                            for (int slotIndex = 0; slotIndex < MAX_WINDOWS_PER_DAY && slotIndex < (int)windows.size(); slotIndex++) {
                                JsonObject slotObj = windows[slotIndex].as<JsonObject>();
                                bool enabled = slotObj["enabled"] | false;

                                String arm = String((const char*)(slotObj["arm_time"] | armTime));
                                String disarm = String((const char*)(slotObj["disarm_time"] | disarmTime));
                                if (!normalizeTimeString(arm)) arm = String(armTime);
                                if (!normalizeTimeString(disarm)) disarm = String(disarmTime);

                                monthlySchedule[idx][slotIndex].enabled = enabled;
                                strlcpy(monthlySchedule[idx][slotIndex].arm, arm.c_str(), sizeof(monthlySchedule[idx][slotIndex].arm));
                                strlcpy(monthlySchedule[idx][slotIndex].disarm, disarm.c_str(), sizeof(monthlySchedule[idx][slotIndex].disarm));
                            }
                        } else {
                            bool enabled = dayObj["enabled"] | false;
                            String arm = String((const char*)(dayObj["arm_time"] | armTime));
                            String disarm = String((const char*)(dayObj["disarm_time"] | disarmTime));
                            if (!normalizeTimeString(arm)) arm = String(armTime);
                            if (!normalizeTimeString(disarm)) disarm = String(disarmTime);

                            setDayScheduleDefault(monthlySchedule[idx], false, armTime, disarmTime);
                            monthlySchedule[idx][0].enabled = enabled;
                            strlcpy(monthlySchedule[idx][0].arm, arm.c_str(), sizeof(monthlySchedule[idx][0].arm));
                            strlcpy(monthlySchedule[idx][0].disarm, disarm.c_str(), sizeof(monthlySchedule[idx][0].disarm));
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

void saveConfig() {
    if (!shouldSaveConfig) return;
    DynamicJsonDocument doc(32768);
    doc["arm_time"] = armTime;
    doc["disarm_time"] = disarmTime;
    doc["pulse_duration"] = pulseDurationMs;
    
    doc["cycle_on"] = alarmCycleDurationMs;
    doc["cycle_off"] = alarmCycleIntervalMs;
    doc["timeout_s"] = alarmTimeoutMs / 1000; 

    JsonArray weekly = doc.createNestedArray("weekly_schedule");
    for (int index = 0; index < 7; index++) {
        JsonObject dayItem = weekly.createNestedObject();
        dayItem["day_index"] = index;

        bool firstEnabledFound = false;
        JsonArray windows = dayItem.createNestedArray("windows");
        for (int slotIndex = 0; slotIndex < MAX_WINDOWS_PER_DAY; slotIndex++) {
            JsonObject slot = windows.createNestedObject();
            slot["enabled"] = weeklySchedule[index][slotIndex].enabled;
            slot["arm_time"] = weeklySchedule[index][slotIndex].arm;
            slot["disarm_time"] = weeklySchedule[index][slotIndex].disarm;

            if (!firstEnabledFound && weeklySchedule[index][slotIndex].enabled) {
                dayItem["enabled"] = true;
                dayItem["arm_time"] = weeklySchedule[index][slotIndex].arm;
                dayItem["disarm_time"] = weeklySchedule[index][slotIndex].disarm;
                firstEnabledFound = true;
            }
        }

        if (!firstEnabledFound) {
            dayItem["enabled"] = false;
            dayItem["arm_time"] = weeklySchedule[index][0].arm;
            dayItem["disarm_time"] = weeklySchedule[index][0].disarm;
        }
    }

    JsonArray monthly = doc.createNestedArray("monthly_schedule");
    for (int index = 0; index < 31; index++) {
        JsonObject dayItem = monthly.createNestedObject();
        dayItem["day"] = index + 1;

        bool firstEnabledFound = false;
        JsonArray windows = dayItem.createNestedArray("windows");
        for (int slotIndex = 0; slotIndex < MAX_WINDOWS_PER_DAY; slotIndex++) {
            JsonObject slot = windows.createNestedObject();
            slot["enabled"] = monthlySchedule[index][slotIndex].enabled;
            slot["arm_time"] = monthlySchedule[index][slotIndex].arm;
            slot["disarm_time"] = monthlySchedule[index][slotIndex].disarm;

            if (!firstEnabledFound && monthlySchedule[index][slotIndex].enabled) {
                dayItem["enabled"] = true;
                dayItem["arm_time"] = monthlySchedule[index][slotIndex].arm;
                dayItem["disarm_time"] = monthlySchedule[index][slotIndex].disarm;
                firstEnabledFound = true;
            }
        }

        if (!firstEnabledFound) {
            dayItem["enabled"] = false;
            dayItem["arm_time"] = monthlySchedule[index][0].arm;
            dayItem["disarm_time"] = monthlySchedule[index][0].disarm;
        }
    }
    
    File configFile = SPIFFS.open(CONFIG_FILE, "w");
    if (!configFile) { return; }
    serializeJson(doc, configFile);
    configFile.close();
    shouldSaveConfig = false;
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
    DynamicJsonDocument doc(2048);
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
    doc["active_window_count"] = activeScheduleWindowCount;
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
    doc["pulse_duration"] = pulseDurationMs / 1000;
    doc["cycle_on"] = alarmCycleDurationMs;
    doc["cycle_off"] = alarmCycleIntervalMs;
    doc["timeout_s"] = alarmTimeoutMs / 1000;

    JsonArray weekly = doc.createNestedArray("weekly_schedule");
    for (int index = 0; index < 7; index++) {
        JsonObject dayItem = weekly.createNestedObject();
        dayItem["day_index"] = index;

        bool firstEnabledFound = false;
        JsonArray windows = dayItem.createNestedArray("windows");
        for (int slotIndex = 0; slotIndex < MAX_WINDOWS_PER_DAY; slotIndex++) {
            JsonObject slot = windows.createNestedObject();
            slot["enabled"] = weeklySchedule[index][slotIndex].enabled;
            slot["arm_time"] = weeklySchedule[index][slotIndex].arm;
            slot["disarm_time"] = weeklySchedule[index][slotIndex].disarm;

            if (!firstEnabledFound && weeklySchedule[index][slotIndex].enabled) {
                dayItem["enabled"] = true;
                dayItem["arm_time"] = weeklySchedule[index][slotIndex].arm;
                dayItem["disarm_time"] = weeklySchedule[index][slotIndex].disarm;
                firstEnabledFound = true;
            }
        }

        if (!firstEnabledFound) {
            dayItem["enabled"] = false;
            dayItem["arm_time"] = weeklySchedule[index][0].arm;
            dayItem["disarm_time"] = weeklySchedule[index][0].disarm;
        }
    }

    JsonArray monthly = doc.createNestedArray("monthly_schedule");
    for (int index = 0; index < 31; index++) {
        JsonObject dayItem = monthly.createNestedObject();
        dayItem["day"] = index + 1;

        bool firstEnabledFound = false;
        JsonArray windows = dayItem.createNestedArray("windows");
        for (int slotIndex = 0; slotIndex < MAX_WINDOWS_PER_DAY; slotIndex++) {
            JsonObject slot = windows.createNestedObject();
            slot["enabled"] = monthlySchedule[index][slotIndex].enabled;
            slot["arm_time"] = monthlySchedule[index][slotIndex].arm;
            slot["disarm_time"] = monthlySchedule[index][slotIndex].disarm;

            if (!firstEnabledFound && monthlySchedule[index][slotIndex].enabled) {
                dayItem["enabled"] = true;
                dayItem["arm_time"] = monthlySchedule[index][slotIndex].arm;
                dayItem["disarm_time"] = monthlySchedule[index][slotIndex].disarm;
                firstEnabledFound = true;
            }
        }

        if (!firstEnabledFound) {
            dayItem["enabled"] = false;
            dayItem["arm_time"] = monthlySchedule[index][0].arm;
            dayItem["disarm_time"] = monthlySchedule[index][0].disarm;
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
        JsonObject dayItem = weekly[index].as<JsonObject>();
        JsonArray windows = dayItem["windows"].as<JsonArray>();
        setDayScheduleDefault(weeklySchedule[index], false, armTime, disarmTime);

        if (!windows.isNull()) {
            for (int slotIndex = 0; slotIndex < MAX_WINDOWS_PER_DAY && slotIndex < (int)windows.size(); slotIndex++) {
                JsonObject slotObj = windows[slotIndex].as<JsonObject>();
                bool enabled = slotObj["enabled"] | false;
                String arm = String((const char*)(slotObj["arm_time"] | armTime));
                String disarm = String((const char*)(slotObj["disarm_time"] | disarmTime));
                if (!normalizeTimeString(arm) || !normalizeTimeString(disarm)) {
                    server.send(400, "text/plain", "Horario semanal invalido");
                    return;
                }

                weeklySchedule[index][slotIndex].enabled = enabled;
                strlcpy(weeklySchedule[index][slotIndex].arm, arm.c_str(), sizeof(weeklySchedule[index][slotIndex].arm));
                strlcpy(weeklySchedule[index][slotIndex].disarm, disarm.c_str(), sizeof(weeklySchedule[index][slotIndex].disarm));
            }
        } else {
            bool enabled = dayItem["enabled"] | false;
            String arm = String((const char*)(dayItem["arm_time"] | armTime));
            String disarm = String((const char*)(dayItem["disarm_time"] | disarmTime));
            if (!normalizeTimeString(arm) || !normalizeTimeString(disarm)) {
                server.send(400, "text/plain", "Horario semanal invalido");
                return;
            }

            weeklySchedule[index][0].enabled = enabled;
            strlcpy(weeklySchedule[index][0].arm, arm.c_str(), sizeof(weeklySchedule[index][0].arm));
            strlcpy(weeklySchedule[index][0].disarm, disarm.c_str(), sizeof(weeklySchedule[index][0].disarm));
        }
    }

    for (int index = 0; index < 31 && index < (int)monthly.size(); index++) {
        JsonObject dayItem = monthly[index].as<JsonObject>();
        JsonArray windows = dayItem["windows"].as<JsonArray>();
        setDayScheduleDefault(monthlySchedule[index], false, armTime, disarmTime);

        if (!windows.isNull()) {
            for (int slotIndex = 0; slotIndex < MAX_WINDOWS_PER_DAY && slotIndex < (int)windows.size(); slotIndex++) {
                JsonObject slotObj = windows[slotIndex].as<JsonObject>();
                bool enabled = slotObj["enabled"] | false;
                String arm = String((const char*)(slotObj["arm_time"] | armTime));
                String disarm = String((const char*)(slotObj["disarm_time"] | disarmTime));
                if (!normalizeTimeString(arm) || !normalizeTimeString(disarm)) {
                    server.send(400, "text/plain", "Horario mensal invalido");
                    return;
                }

                monthlySchedule[index][slotIndex].enabled = enabled;
                strlcpy(monthlySchedule[index][slotIndex].arm, arm.c_str(), sizeof(monthlySchedule[index][slotIndex].arm));
                strlcpy(monthlySchedule[index][slotIndex].disarm, disarm.c_str(), sizeof(monthlySchedule[index][slotIndex].disarm));
            }
        } else {
            bool enabled = dayItem["enabled"] | false;
            String arm = String((const char*)(dayItem["arm_time"] | armTime));
            String disarm = String((const char*)(dayItem["disarm_time"] | disarmTime));
            if (!normalizeTimeString(arm) || !normalizeTimeString(disarm)) {
                server.send(400, "text/plain", "Horario mensal invalido");
                return;
            }

            monthlySchedule[index][0].enabled = enabled;
            strlcpy(monthlySchedule[index][0].arm, arm.c_str(), sizeof(monthlySchedule[index][0].arm));
            strlcpy(monthlySchedule[index][0].disarm, disarm.c_str(), sizeof(monthlySchedule[index][0].disarm));
        }
    }

    sanitizeSchedules();
    shouldSaveConfig = true;
    saveConfig();
    addEventLog("Agendamento semanal/mensal atualizado via web");
    server.send(200, "text/plain", "SCHEDULE UPDATED");
}

void handleDiagAPI() {
        DynamicJsonDocument doc(1024);
        doc["fw_version"] = FW_VERSION;
        doc["uptime_ms"] = millis();
        doc["free_heap"] = ESP.getFreeHeap();
        doc["min_free_heap"] = ESP.getMinFreeHeap();
        doc["wifi_connected"] = (WiFi.status() == WL_CONNECTED);
        doc["wifi_rssi"] = WiFi.RSSI();
        doc["ip"] = (WiFi.status() == WL_CONNECTED) ? WiFi.localIP().toString() : "0.0.0.0";
        doc["reset_reason"] = getResetReasonText();
        doc["alarm_armed"] = alarmSystemArmed;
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
        DynamicJsonDocument doc(4096);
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
        
        String newArmTime = server.arg("arm_time");
        if (newArmTime.length() == 5) { newArmTime += ":00"; strlcpy(armTime, newArmTime.c_str(), sizeof(armTime)); }
        String newDisarmTime = server.arg("disarm_time");
        if (newDisarmTime.length() == 5) { newDisarmTime += ":00"; strlcpy(disarmTime, newDisarmTime.c_str(), sizeof(disarmTime)); }
        long newDurationSeconds = server.arg("pulse_duration").toInt();
        if (newDurationSeconds > 0) { pulseDurationMs = newDurationSeconds * 1000; }
        alarmCycleDurationMs = server.arg("cycle_on").toInt();
        alarmCycleIntervalMs = server.arg("cycle_off").toInt();
        alarmTimeoutMs = server.arg("timeout_s").toInt() * 1000;
        sanitizeConfigValues();

        shouldSaveConfig = true;
        saveConfig();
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
    if (!SPIFFS.begin(true)) {
        Serial.println("SPIFFS Mount Failed! Attempting Format...");
        if(SPIFFS.format()){
            Serial.println("SPIFFS Formatted! Rebooting...");
            ESP.restart();  
        } else {
            Serial.println("SPIFFS Format Failed! Continuing without config file.");
        }
    } else {
        Serial.println("SPIFFS Mounted Successfully.");
    }
    initDefaultSchedules();
    loadConfig();
    loadAuthConfig();
    Serial.printf("Horario configurado - Armar: %s | Desarmar: %s\n", armTime, disarmTime);
    ticker.attach(0.6, tick);

    // --- WiFiManager e Conexão ---
    WiFiManager wifiManager;
    wifiManager.setConfigPortalTimeout(120);
    wifiManager.setAPCallback(configModeCallback); 
    wifiManager.setSaveConfigCallback(saveConfigCallback);
    wifiManager.setConfigPortalBlocking(false);
    WiFi.mode(WIFI_STA);    
    wifiManager.autoConnect(WIFI_AP_NAME, WIFI_AP_PASSWORD);

    unsigned long wifiConnectStartMs = millis();
    bool wifiAlarmLoggedDuringConfig = false;
    while (WiFi.status() != WL_CONNECTED) {
        wifiManager.process();

        if (wifiConfigPortalActive && isAnySectorSensorActive()) {
            requestLcdBacklight(20000);
            lcdPrintLine(3, "ALERTA SENSOR WIFI");

            if (!wifiAlarmLoggedDuringConfig) {
                addEventLog("Sensor acionado durante configuracao Wi-Fi");
                wifiAlarmLoggedDuringConfig = true;
            }
        }

        if (millis() - wifiConnectStartMs >= 120000) {
            Serial.println("Falha na conexão Wi-Fi. Reiniciando...");
            addEventLog("Falha Wi-Fi no boot, reiniciando");
            ESP.restart();
        }

        delay(10);
    }

    wifiConfigPortalActive = false;

    addEventLog("Wi-Fi conectado IP=" + WiFi.localIP().toString());

    ticker.detach();
    digitalWrite(BUILTIN_LED, LOW); 
    
    // --- mDNS, OTA, NTP (Setup de Comunicação) ---
    if (MDNS.begin("alarmeesp")) { MDNS.addService("http", "tcp", 80); }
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
    ArduinoOTA.begin();
    Serial.println("OTA LAN habilitado");
    Serial.printf("OTA LAN Hostname: %s\n", OTA_HOSTNAME);
    Serial.printf("OTA LAN Senha: %s\n", otaLanPassword);
    addEventLog("OTA LAN pronto host=" + String(OTA_HOSTNAME));
    
    ntp.begin();

    // --- Web Server Setup ---
    // OTA web em /update (padrao esperado por ferramentas).
    httpUpdater.setup(&server, "/update", otaWebUser, otaWebPassword);
    server.on("/", HTTP_GET, handleRoot);
    server.on("/api/config/update", HTTP_POST, handleConfigUpdate);
    server.on("/api/status", HTTP_GET, handleStatusAPI);
    server.on("/api/config", HTTP_GET, handleConfigAPI);
    server.on("/api/diag", HTTP_GET, handleDiagAPI);
    server.on("/api/events", HTTP_GET, handleEventsAPI);
    server.on("/api/pulse", HTTP_GET, handleManualPulse);
    server.on("/api/test-sector", HTTP_GET, handleSectorTest);
    server.on("/api/alarm-test", HTTP_GET, handleManualAlarmTest);
    server.on("/api/ack", HTTP_GET, handleAlarmAcknowledge);      
    server.on("/api/schedule", HTTP_POST, handleScheduleUpdateAPI);
    server.on("/diag", HTTP_GET, handleDiagPage);

    server.begin();
    Serial.println("Web Server Iniciado.");
    addEventLog("Servidor web iniciado");
    updateLcdStatus();
    updateRgbIndicator(millis());
}


// --- LOOP PRINCIPAL ---

void loop() {
    // Funções de serviço
    ArduinoOTA.handle();
    server.handleClient();
    // CORREÇÃO FINAL: Revertido para MDNS.update() devido à sua versão do ESP32 core.
   // MDNS.update(); 

    unsigned long currentMillis = millis(); 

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

        ntp.update();
        currentTimeFormatted = ntp.getFormattedTime();
        selectActiveSchedule();
        updateLcdStatus();

        bool insideArmedWindow = isInsideAnyArmedWindow(currentTimeFormatted, activeScheduleWindows, activeScheduleWindowCount);

        if (!scheduleStateInitialized) {
            scheduleStateInitialized = true;
            previousInsideArmedWindow = insideArmedWindow;
            alarmSystemArmed = insideArmedWindow;
            clearViolationState();
            alarmTriggered = false;
            waitSensorsNormalizationAfterAck = false;
            digitalWrite(RELAY_ALARM_PIN, LOW);
            alarmBlinkState = LOW;
            addEventLog("Agenda sincronizada no boot sem pulso GPIO4: " + String(insideArmedWindow ? "ARMADO" : "DESARMADO"));
        }

        // 3a. PULSO DE ARMAR AO ENTRAR EM UMA JANELA SEMANAL/MENSAL
        if (insideArmedWindow != previousInsideArmedWindow && insideArmedWindow && !pulseActive) {
            previousInsideArmedWindow = true;
            pulseActive = true;
            pulseStartTime = currentMillis;
            digitalWrite(RELAY_PULSE_PIN, HIGH);

            alarmSystemArmed = true;

            clearViolationState();
            alarmTriggered = false;
            waitSensorsNormalizationAfterAck = false;
            digitalWrite(RELAY_ALARM_PIN, LOW);
            alarmBlinkState = LOW;
            addEventLog("ARMAR agendado (" + String(activeScheduleSource) + "): pulso GPIO4 iniciado");
        }
        
        // 3b. FIM DO PULSO GPIO4
        if (pulseActive) {
            if (currentMillis - pulseStartTime >= pulseDurationMs) {     
                
                pulseActive = false;
                digitalWrite(RELAY_PULSE_PIN, LOW); // DESLIGA Relé do Pulso
                addEventLog("Pulso finalizado");
            }
        }

        // 3c. PULSO DE DESARMAR AO SAIR DE UMA JANELA SEMANAL/MENSAL
        if (insideArmedWindow != previousInsideArmedWindow && !insideArmedWindow && !pulseActive) {
            previousInsideArmedWindow = false;
            alarmSystemArmed = false;
            clearViolationState();
            alarmTriggered = false;
            waitSensorsNormalizationAfterAck = false;
            digitalWrite(RELAY_ALARM_PIN, LOW);
            alarmBlinkState = LOW;

            pulseActive = true;
            pulseStartTime = currentMillis;
            digitalWrite(RELAY_PULSE_PIN, HIGH);
            addEventLog("DESARMAR agendado (" + String(activeScheduleSource) + "): pulso GPIO4 iniciado");
        }
    }

    updateRgbIndicator(currentMillis);
}
