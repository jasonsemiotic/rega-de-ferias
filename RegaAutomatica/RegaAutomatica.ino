// =====================================================================
//  Rega Automática - 3 vasos independentes
//  Placa: WeMos D1 R1 (ESP8266)  |  Relés: HL-58S 8 canais
//  Sensores: 3x umidade do solo via ADS1115  |  Bombas: 3x 12 V
//
//  Bibliotecas necessárias (Gerenciador de Bibliotecas):
//    "Adafruit ADS1X15" e "ArduinoJson" (versão 7)
//  Placa na Arduino IDE: "LOLIN(WeMos) D1 R1" (pacote esp8266)
// =====================================================================
#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <ESP8266mDNS.h>
#include <ArduinoOTA.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecureBearSSL.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <EEPROM.h>
#include <Wire.h>
#include <Adafruit_ADS1X15.h>
#include <time.h>
#include <stdarg.h>

#include "config.h"
#if __has_include("secrets.h")
#include "secrets.h"
#endif
#ifndef WIFI_SSID
#define WIFI_SSID ""
#define WIFI_PASSWORD ""
#endif
#ifndef OTA_PASSWORD
#define OTA_PASSWORD ""
#endif
#ifndef TELEGRAM_BOT_TOKEN
#define TELEGRAM_BOT_TOKEN ""
#endif
#ifndef TELEGRAM_CHAT_ID
#define TELEGRAM_CHAT_ID ""
#endif
#ifndef HEALTHCHECK_URL
#define HEALTHCHECK_URL ""
#endif

#include "web_page.h"

// ---------------------------------------------------------------------
// Configurações persistentes (EEPROM)
// ---------------------------------------------------------------------
struct PotSettings {
  char name[24];
  uint8_t enabled;          // 1 = rega automática ligada para este vaso
  uint8_t dryPercent;       // começa a regar abaixo desta umidade
  uint8_t targetPercent;    // para de regar ao atingir esta umidade
  uint8_t maxPulsesPerDay;  // limite de pulsos automáticos por dia
  uint16_t pulseMl;         // volume de cada pulso
  uint16_t flowMlPerMin;    // vazão medida da bomba (com a mangueira)
  uint16_t soakMinutes;     // espera após cada pulso antes de medir de novo
  int16_t rawDry;           // leitura do sensor no ar / solo seco
  int16_t rawWet;           // leitura do sensor na água
  uint16_t estDailyMl;      // consumo estimado (usado se TODOS os sensores falharem)
  uint8_t forceBroken;      // 1 = tratar o sensor como danificado (manual)
};

struct Settings {
  uint32_t magic;
  uint16_t version;
  uint8_t autoMode;         // 0 = pausa toda a rega automática
  uint8_t useReservoir;     // 1 = usa boia no ADS A3
  uint8_t quietStart;       // não rega entre quietStart e quietEnd (hora)
  uint8_t quietEnd;         //   iguais = sem restrição
  uint16_t reservoirLiters; // capacidade do reservatório (0 = sem contador)
  uint8_t waterAlertPct;    // avisa no Telegram abaixo desta %
  uint8_t reportHour;       // hora do relatório diário (24 = desligado)
  uint8_t readMode;         // 1 = modo leitura: sem rega automática, leituras de hora em hora no Telegram
  PotSettings pots[NUM_POTS];
};

static const uint32_t SETTINGS_MAGIC = 0x52454741;  // "REGA"
static const uint16_t SETTINGS_VERSION = 4;

Settings cfg;

// Dados que precisam sobreviver a quedas de energia (gravados após cada rega)
#define HISTORY_DAYS 7
struct Persist {
  uint32_t magic;
  uint32_t usedMl;              // água gasta desde o último reabastecimento
  uint32_t todayMl;             // água gasta hoje (todos os vasos)
  uint32_t history[HISTORY_DAYS]; // consumo dos últimos dias, [0] = ontem
  uint8_t historyCount;
  uint8_t lowAlertSent;
  uint8_t emptyAlertSent;
  // Aprendizado por vaso: mL/dia de rega automática pelo sensor, só dias "limpos"
  uint32_t learnMl[NUM_POTS][LEARN_DAYS];  // [0] = dia mais recente
  uint8_t learnCount[NUM_POTS];
};
static const uint32_t PERSIST_MAGIC = 0x41475542;  // muda quando a estrutura muda
Persist persist;

void savePersist();

// Funções do módulo Telegram (telegram.h, incluído no fim do arquivo)
void tgAlert(const String &text);
void netSetup();
void netLoop();
String statusText();
String tgStatus();
void logRow(const char *type, const String &obs);
void logInit();
void hourlyTick();
void setReadMode(bool on);
String readingText(const char *title);
uint32_t logBytes();
void setupLogWeb();

// Funções do plano de férias e dos botões (ferias.h, incluído no fim do arquivo)
extern const char *nextPumpSource;
void ferSetup();
void ferLoop();
void ferOnReading();
void ferOnPumpStart(uint8_t i);
void ferOnPumpStop(uint8_t i, uint32_t ml);
void ferOnHandWater(uint8_t i, long ml);
float climateFactor();
uint8_t maxPulsesEff(uint8_t i);
String ferJson();
String ferStatusText();
bool ferQuietHourly();
bool waterIntervalOk(uint8_t i);
void ferMarkRega(uint8_t i, bool manual);
void setupFerWeb();

// ---------------------------------------------------------------------
// Estado em tempo de execução
// ---------------------------------------------------------------------
enum PotState : uint8_t { IDLE, WAIT_PUMP, WATERING, SOAKING, FAULT };

// Modo de rega de cada vaso (regra de segurança para sensor danificado)
enum PotMode : uint8_t {
  MODE_SENSOR,        // normal: rega pela umidade medida
  MODE_FOLLOW_BIG,    // jardineira sem sensor: mesma água da outra jardineira
  MODE_THIRD_OF_BIG,  // vaso pequeno sem sensor: 1/3 da água das jardineiras
  MODE_TRIPLE_SMALL,  // as 2 jardineiras sem sensor: cada uma 3x a água do vaso pequeno
  MODE_ESTIMATE,      // todos sem sensor e sem histórico: consumo diário estimado
  MODE_LEARNED        // sensor danificado: usa a média aprendida do próprio vaso
};
static const char *MODE_NAMES[] = {"SENSOR", "FOLLOW_BIG", "THIRD_OF_BIG", "TRIPLE_SMALL", "ESTIMATE", "LEARNED"};
static const char *STATE_NAMES[] = {"IDLE", "WAIT_PUMP", "WATERING", "SOAKING", "FAULT"};

struct PotRuntime {
  PotState state = IDLE;
  int16_t raw = 0;
  float percent = 0;
  bool sensorOk = false;
  uint32_t stateSince = 0;
  uint32_t pumpMs = 0;
  bool manual = false;
  uint8_t pulsesToday = 0;
  uint8_t pulsesThisCycle = 0;
  float cycleStartPercent = 0;
  uint32_t mlToday = 0;
  char fault[80] = "";
  uint8_t badCount = 0;      // leituras inválidas seguidas
  PotMode mode = MODE_SENSOR;
  float creditMl = 0;        // água "devida" a este vaso no modo reserva
  uint32_t learnTodayMl = 0; // rega automática pelo sensor hoje (aprendizado)
  bool learnTodayValid = false;  // dia "limpo"? (falso no dia em que a placa liga)
};

PotRuntime pots[NUM_POTS];
int8_t activePump = -1;

Adafruit_ADS1115 ads;
bool adsOk = false;
bool reservoirOk = true;

ESP8266WebServer server(80);
bool apMode = false;

// Registro de eventos (circular)
#define EVENT_COUNT 25
struct Event {
  time_t when;      // 0 se o relógio ainda não sincronizou
  uint32_t upSec;
  char msg[72];
};
Event events[EVENT_COUNT];
uint8_t eventHead = 0, eventLen = 0;

// ---------------------------------------------------------------------
// Utilidades
// ---------------------------------------------------------------------
bool timeValid() { return time(nullptr) > 1600000000; }

void logEvent(const char *fmt, ...) {
  Event &e = events[eventHead];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(e.msg, sizeof(e.msg), fmt, ap);
  va_end(ap);
  e.when = timeValid() ? time(nullptr) : 0;
  e.upSec = millis() / 1000;
  eventHead = (eventHead + 1) % EVENT_COUNT;
  if (eventLen < EVENT_COUNT) eventLen++;
  Serial.printf("[%lus] %s\n", (unsigned long)e.upSec, e.msg);
}

String jsonEscape(const char *s) {
  String out;
  for (; *s; s++) {
    char c = *s;
    if (c == '"' || c == '\\') { out += '\\'; out += c; }
    else if ((uint8_t)c < 0x20) out += ' ';
    else out += c;
  }
  return out;
}

void relayWrite(uint8_t i, bool on) {
  digitalWrite(RELAY_PINS[i], (on != (bool)RELAY_ACTIVE_LOW) ? HIGH : LOW);
}

uint32_t pulseMs(const PotSettings &s) {
  if (s.flowMlPerMin == 0) return 0;
  return (uint32_t)s.pulseMl * 60000UL / s.flowMlPerMin;
}

// ---------------------------------------------------------------------
// Contador de água do reservatório (estimativa: tempo de bomba x vazão)
// ---------------------------------------------------------------------
bool waterTracking() { return cfg.reservoirLiters > 0; }

uint32_t waterLeftMl() {
  uint32_t cap = (uint32_t)cfg.reservoirLiters * 1000UL;
  return persist.usedMl >= cap ? 0 : cap - persist.usedMl;
}

uint8_t waterPercent() {
  if (!waterTracking()) return 0;
  return (uint8_t)((uint64_t)waterLeftMl() * 100 / ((uint32_t)cfg.reservoirLiters * 1000UL));
}

uint32_t avgDailyMl() {
  if (persist.historyCount == 0) return 0;
  uint32_t sum = 0;
  for (uint8_t d = 0; d < persist.historyCount; d++) sum += persist.history[d];
  return sum / persist.historyCount;
}

int daysLeft() {  // -1 = ainda sem histórico
  uint32_t avg = avgDailyMl();
  if (!waterTracking() || avg == 0) return -1;
  return waterLeftMl() / avg;
}

String litersStr(uint32_t ml) {
  return String(ml / 1000.0f, 1) + " L";
}

void checkWaterAlerts() {
  if (!waterTracking()) return;
  if (waterLeftMl() == 0 && !persist.emptyAlertSent) {
    persist.emptyAlertSent = persist.lowAlertSent = 1;
    savePersist();
    tgAlert(F("🚱 Pela estimativa o reservatório ACABOU. Reabasteça e envie /reabasteci"));
  } else if (waterPercent() <= cfg.waterAlertPct && !persist.lowAlertSent) {
    persist.lowAlertSent = 1;
    savePersist();
    int d = daysLeft();
    tgAlert(String(F("⚠️ Reservatório baixo: ~")) + litersStr(waterLeftMl()) + " (" + waterPercent() + "%)" +
            (d >= 0 ? String(F(", dura ~")) + d + F(" dia(s)") : String()));
  }
}

void refillWater(int liters) {  // liters < 0 = cheio
  if (liters < 0 || liters > cfg.reservoirLiters) liters = cfg.reservoirLiters;
  persist.usedMl = ((uint32_t)cfg.reservoirLiters - liters) * 1000UL;
  persist.lowAlertSent = persist.emptyAlertSent = 0;
  savePersist();
}

// ---------------------------------------------------------------------
// Configurações
// ---------------------------------------------------------------------
void loadDefaults() {
  memset(&cfg, 0, sizeof(cfg));
  cfg.magic = SETTINGS_MAGIC;
  cfg.version = SETTINGS_VERSION;
  cfg.autoMode = 1;
  cfg.useReservoir = 0;
  cfg.quietStart = 0;
  cfg.quietEnd = 0;
  cfg.reservoirLiters = 0;
  cfg.waterAlertPct = 20;
  cfg.reportHour = 8;
  cfg.readMode = 1;  // placa nova começa em MODO LEITURA: nada rega sozinho até você decidir

  const char *names[NUM_POTS] = {"Floreira 1", "Floreira 2", "Vaso lyrata"};
  for (uint8_t i = 0; i < NUM_POTS; i++) {
    PotSettings &s = cfg.pots[i];
    strncpy(s.name, names[i], sizeof(s.name) - 1);
    s.enabled = 1;
    s.dryPercent = 35;
    s.targetPercent = 60;
    s.flowMlPerMin = 1500;  // MEÇA a sua bomba e ajuste no painel!
    s.soakMinutes = 30;
    s.rawDry = 19200;       // ~2,4 V (sensor capacitivo no ar, 3,3 V)
    s.rawWet = 8000;        // ~1,0 V (sensor capacitivo na água)
    s.forceBroken = 0;
  }
  // Valores iniciais (o plano de férias substitui pelos valores aprendidos):
  // Jardineiras 80x40x30 cm (~96 L de terra) com 2 marantas-charuto (100 cm)
  // e 3 ficus elastica (60 cm): plantas que gostam de terra sempre levemente
  // úmida -> regar abaixo de 40 %, meta 65 %, ~800 mL/dia estimados.
  // Pulsos pequenos (melhor absorção) e limite diário ~2x o estimado, que
  // serve de trava caso um sensor falhe e "peça" água o tempo todo.
  for (uint8_t i = 0; i < 2; i++) {
    cfg.pots[i].dryPercent = 40; cfg.pots[i].targetPercent = 65;
    cfg.pots[i].pulseMl = 300; cfg.pots[i].maxPulsesPerDay = 5;  // até 1,5 L/dia
    cfg.pots[i].estDailyMl = 800;
  }
  // Vaso cilíndrico Ø35 x 35 cm (~34 L) com 3 ficus lyrata (50 cm): a lyrata
  // prefere secar um pouco entre regas -> 30 % / 55 %, ~300 mL/dia.
  cfg.pots[2].dryPercent = 30; cfg.pots[2].targetPercent = 55;
  cfg.pots[2].pulseMl = 150; cfg.pots[2].maxPulsesPerDay = 4;  // até 0,6 L/dia
  cfg.pots[2].estDailyMl = 300;
}

void saveSettings() {
  EEPROM.put(0, cfg);
  EEPROM.commit();
}

void savePersist() {
  EEPROM.put(sizeof(Settings), persist);
  EEPROM.commit();
}

void loadSettings() {
  EEPROM.begin(sizeof(Settings) + sizeof(Persist));
  EEPROM.get(sizeof(Settings), persist);
  if (persist.magic != PERSIST_MAGIC) {
    memset(&persist, 0, sizeof(persist));
    persist.magic = PERSIST_MAGIC;
  }
  EEPROM.get(0, cfg);
  if (cfg.magic != SETTINGS_MAGIC || cfg.version != SETTINGS_VERSION) {
    loadDefaults();
    saveSettings();
    logEvent("Configuracoes padrao carregadas");
  }
  for (uint8_t i = 0; i < NUM_POTS; i++) cfg.pots[i].name[sizeof(cfg.pots[i].name) - 1] = 0;
}

// ---------------------------------------------------------------------
// Sensores
// ---------------------------------------------------------------------
void sensorPower(bool on) {
#if SENSOR_POWER_PIN >= 0
  digitalWrite(SENSOR_POWER_PIN, on ? HIGH : LOW);
  if (on) delay(SENSOR_POWER_SETTLE_MS);
#else
  (void)on;
#endif
}

int16_t readChannel(uint8_t ch, uint8_t samples) {
  int32_t sum = 0;
  for (uint8_t n = 0; n < samples; n++) {
    sum += ads.readADC_SingleEnded(ch);
    yield();
  }
  return (int16_t)(sum / samples);
}

void computePercent(uint8_t i) {
  PotRuntime &p = pots[i];
  const PotSettings &s = cfg.pots[i];
  int32_t span = (int32_t)s.rawDry - s.rawWet;
  bool calOk = abs(span) >= MIN_CALIBRATION_SPAN;
  p.sensorOk = adsOk && calOk && p.raw >= SENSOR_RAW_MIN && p.raw <= SENSOR_RAW_MAX;
  if (!calOk) { p.percent = 0; return; }
  // Funciona nos dois sentidos (capacitivo: seco = valor alto).
  float pct = 100.0f * (float)((int32_t)s.rawDry - p.raw) / (float)span;
  p.percent = constrain(pct, 0.0f, 100.0f);
}

void readSensor(uint8_t i, bool powerCycle) {
  if (!adsOk) { pots[i].sensorOk = false; return; }
  if (powerCycle) sensorPower(true);
  pots[i].raw = readChannel(SENSOR_CHANNELS[i], SENSOR_SAMPLES);
  if (powerCycle) sensorPower(false);
  computePercent(i);
}

void readReservoir() {
  if (!cfg.useReservoir) { reservoirOk = true; return; }
  bool ok;
  if (adsOk) ok = readChannel(RESERVOIR_CHANNEL, 2) < RESERVOIR_OK_BELOW_RAW;
  else ok = waterTracking() && waterLeftMl() > 0;  // ADS morto: usa o contador de água
  if (ok != reservoirOk) {
    logEvent(ok ? "Reservatorio OK" : "Reservatorio VAZIO - rega bloqueada");
    tgAlert(ok ? F("✅ Boia: reservatório com água de novo, rega liberada.")
               : F("🚱 Boia: reservatório VAZIO! Rega bloqueada até reabastecer."));
  }
  reservoirOk = ok;
}

// ---------------------------------------------------------------------
// Aprendizado
//
//  Todo dia "limpo" (sensor funcionando o dia todo, rega automática ligada,
//  sem FALHA, sem reservatório vazio e sem reinício da placa) grava quantos
//  mL o vaso recebeu pelas regas automáticas do próprio sensor. Regas
//  manuais e testes de vazão não contam. Dias sem rega (0 mL) contam.
// ---------------------------------------------------------------------
bool hasLearned(uint8_t i) { return persist.learnCount[i] >= LEARN_MIN_DAYS; }

uint32_t learnedAvgMl(uint8_t i) {
  uint8_t n = persist.learnCount[i];
  if (!n) return 0;
  uint32_t sum = 0;
  for (uint8_t d = 0; d < n; d++) sum += persist.learnMl[i][d];
  return sum / n;
}

void forgetLearning(uint8_t i) {
  persist.learnCount[i] = 0;
  memset(persist.learnMl[i], 0, sizeof(persist.learnMl[i]));
  pots[i].learnTodayValid = false;
  savePersist();
}

void learnCheckDay() {  // chamado a cada leitura: invalida o dia se algo saiu do normal
  for (uint8_t i = 0; i < NUM_POTS; i++)
    if (pots[i].mode != MODE_SENSOR || !cfg.autoMode || cfg.readMode || !cfg.pots[i].enabled || pots[i].state == FAULT ||
        !reservoirOk)
      pots[i].learnTodayValid = false;
}

void learnCloseDay() {  // virada do dia
  for (uint8_t i = 0; i < NUM_POTS; i++) {
    if (pots[i].learnTodayValid) {
      memmove(&persist.learnMl[i][1], &persist.learnMl[i][0], sizeof(uint32_t) * (LEARN_DAYS - 1));
      persist.learnMl[i][0] = pots[i].learnTodayMl;
      if (persist.learnCount[i] < LEARN_DAYS) persist.learnCount[i]++;
      logEvent("%s: aprendido dia com %lu mL (media %lu mL/dia, %u dias)", cfg.pots[i].name,
               (unsigned long)pots[i].learnTodayMl, (unsigned long)learnedAvgMl(i), persist.learnCount[i]);
    }
    pots[i].learnTodayMl = 0;
    pots[i].learnTodayValid = true;  // o novo dia começa limpo
  }
}

// ---------------------------------------------------------------------
// Modo reserva (sensor danificado)
//
//  Enquanto algum vaso ainda tem sensor, os vasos sem sensor o seguem
//  (as jardineiras são idênticas, então a que funciona é a melhor referência):
//  - Jardineira sem sensor  -> recebe a mesma água que a outra jardineira
//  - Vaso pequeno sem sensor -> recebe 1/3 da água das jardineiras
//  - As 2 jardineiras sem sensor -> cada uma recebe 3x a água do vaso pequeno
//  Último recurso, os 3 sem sensor (ou ADS1115 queimado):
//  - cada vaso usa a própria média aprendida (LEARN_MIN_DAYS+ dias), ou,
//    sem histórico, o consumo diário estimado
//
//  Funciona por "crédito": cada pulso automático de um vaso COM sensor
//  credita água aos vasos sem sensor que o seguem; quando o crédito
//  chega a um pulso, a bomba daquele vaso liga.
// ---------------------------------------------------------------------
bool isBig(uint8_t i) { return i == BIG_POT_A || i == BIG_POT_B; }
uint8_t otherBig(uint8_t i) { return i == BIG_POT_A ? BIG_POT_B : BIG_POT_A; }

// Sensor danificado = 3 leituras inválidas seguidas (~1,5 min) ou marcado manualmente
bool sensorBroken(uint8_t i) { return cfg.pots[i].forceBroken || pots[i].badCount >= 3; }

PotMode computeMode(uint8_t i) {
  if (!sensorBroken(i)) return MODE_SENSOR;
  bool allBroken = true;
  for (uint8_t k = 0; k < NUM_POTS; k++) if (!sensorBroken(k)) allBroken = false;
  // Último recurso: nenhum sensor funcionando -> média aprendida (ou estimativa)
  if (allBroken) return hasLearned(i) ? MODE_LEARNED : MODE_ESTIMATE;
  // Ainda há sensor funcionando: segue os vasos com sensor (acompanha o clima do dia)
  if (isBig(i)) return sensorBroken(otherBig(i)) ? MODE_TRIPLE_SMALL : MODE_FOLLOW_BIG;
  return MODE_THIRD_OF_BIG;
}

String modeText(uint8_t i) {
  switch (pots[i].mode) {
    case MODE_SENSOR: return F("rega pelo sensor");
    case MODE_FOLLOW_BIG: return String(F("sensor danificado: recebe a mesma agua que ")) + cfg.pots[otherBig(i)].name;
    case MODE_THIRD_OF_BIG: return F("sensor danificado: recebe 1/3 da agua das jardineiras");
    case MODE_TRIPLE_SMALL:
      return String(F("sensor danificado: recebe ")) + SMALL_TO_BIG_RATIO + F("x a agua de ") + cfg.pots[SMALL_POT].name;
    case MODE_LEARNED:
      return String(F("sensor danificado: usa a media aprendida de ")) + learnedAvgMl(i) + F(" mL/dia (") +
             persist.learnCount[i] + F(" dias)");
    case MODE_ESTIMATE:
      return String(F("todos os sensores danificados: rega fixa de ")) + cfg.pots[i].estDailyMl + F(" mL/dia");
  }
  return String();
}

float creditCap(uint8_t i) { return (float)maxPulsesEff(i) * cfg.pots[i].pulseMl; }

void addCredit(uint8_t i, float ml) {
  if (pots[i].mode == MODE_SENSOR) return;
  float c = pots[i].creditMl + ml;
  pots[i].creditMl = c > creditCap(i) ? creditCap(i) : c;
}

// Chamado quando um vaso COM sensor termina um pulso automático de "ml"
void distributeCredit(uint8_t src, uint32_t ml) {
  if (isBig(src)) {
    if (pots[otherBig(src)].mode == MODE_FOLLOW_BIG) addCredit(otherBig(src), ml);
    if (pots[SMALL_POT].mode == MODE_THIRD_OF_BIG) {
      int healthyBigs = (pots[BIG_POT_A].mode == MODE_SENSOR) + (pots[BIG_POT_B].mode == MODE_SENSOR);
      if (healthyBigs < 1) healthyBigs = 1;
      // 1/3 da média das jardineiras com sensor
      addCredit(SMALL_POT, (float)ml / SMALL_TO_BIG_RATIO / healthyBigs);
    }
  } else if (src == SMALL_POT) {
    const uint8_t bigs[2] = {BIG_POT_A, BIG_POT_B};
    for (uint8_t b : bigs)
      if (pots[b].mode == MODE_TRIPLE_SMALL) addCredit(b, (float)ml * SMALL_TO_BIG_RATIO);
  }
}

// Modo estimativa: acumula o consumo diário estimado proporcionalmente ao tempo
void accrueEstimate() {
  static uint32_t last = 0;
  uint32_t now = millis();
  uint32_t dt = now - last;
  last = now;
  if (dt > 3600000UL) dt = 3600000UL;  // primeira chamada / salto
  for (uint8_t i = 0; i < NUM_POTS; i++)
    if (pots[i].mode == MODE_ESTIMATE || pots[i].mode == MODE_LEARNED) {
      uint32_t perDay = pots[i].mode == MODE_LEARNED ? learnedAvgMl(i) : cfg.pots[i].estDailyMl;
      addCredit(i, (float)perDay * climateFactor() * dt / 86400000.0f);  // ajustado pelo clima
    }
}

void updateModes() {
  for (uint8_t i = 0; i < NUM_POTS; i++) {
    PotMode m = computeMode(i);
    if (m == pots[i].mode) continue;
    PotMode old = pots[i].mode;
    pots[i].mode = m;
    if (m == MODE_SENSOR) {
      pots[i].creditMl = 0;
      logEvent("%s: sensor OK, voltou a regar pelo sensor", cfg.pots[i].name);
      tgAlert(String(F("✅ ")) + cfg.pots[i].name + F(": sensor voltou a funcionar. Rega pelo sensor."));
    } else {
      if (old == MODE_SENSOR && (pots[i].state == SOAKING || pots[i].state == WAIT_PUMP)) pots[i].state = IDLE;
      logEvent("%s: modo reserva %s", cfg.pots[i].name, MODE_NAMES[m]);
      tgAlert(String(F("⚠️ ")) + cfg.pots[i].name + F(": ") + modeText(i) +
              (cfg.pots[i].forceBroken ? String(F(" (marcado manualmente)"))
                                       : String(F(" (leitura ")) + pots[i].raw + ')'));
    }
  }
}

void readAllSensors() {
  if (!adsOk) {
    adsOk = ads.begin(ADS_ADDRESS);  // tenta reconectar
    if (adsOk) { ads.setGain(GAIN_ONE); logEvent("ADS1115 encontrado"); }
  }
  sensorPower(true);
  for (uint8_t i = 0; i < NUM_POTS; i++) readSensor(i, false);
  sensorPower(false);
  readReservoir();

  for (uint8_t i = 0; i < NUM_POTS; i++)
    pots[i].badCount = pots[i].sensorOk ? 0 : min(pots[i].badCount + 1, 10);
  updateModes();
  learnCheckDay();

  Serial.print("Umidade:");
  for (uint8_t i = 0; i < NUM_POTS; i++)
    Serial.printf(" [%s %d raw=%d %.0f%%%s]", cfg.pots[i].name, i + 1, pots[i].raw,
                  pots[i].percent, pots[i].sensorOk ? "" : " ERRO");
  Serial.println();
}

// ---------------------------------------------------------------------
// Bombas
// ---------------------------------------------------------------------
bool startPump(uint8_t i, uint32_t ms, bool manual) {
  if (activePump >= 0) return false;
  if (ms == 0) return false;
  if (ms > MAX_PUMP_SECONDS * 1000UL) ms = MAX_PUMP_SECONDS * 1000UL;
  PotRuntime &p = pots[i];
  relayWrite(i, true);
  activePump = i;
  p.state = WATERING;
  p.stateSince = millis();
  p.pumpMs = ms;
  p.manual = manual;
  logEvent("%s: bomba LIGADA por %lus (%s)", cfg.pots[i].name, (unsigned long)(ms / 1000),
           manual ? "manual" : "auto");
  if (manual) ferOnPumpStart(i);
  return true;
}

void stopPump(const char *reason) {
  if (activePump < 0) return;
  uint8_t i = activePump;
  PotRuntime &p = pots[i];
  relayWrite(i, false);
  uint32_t elapsed = millis() - p.stateSince;
  uint32_t ml = (uint64_t)elapsed * cfg.pots[i].flowMlPerMin / 60000UL;
  p.mlToday += ml;
  persist.usedMl += ml;
  persist.todayMl += ml;
  savePersist();
  activePump = -1;
  if (p.manual) ferOnPumpStop(i, ml);
  if (!p.manual) {
    if (p.mode == MODE_SENSOR) {
      distributeCredit(i, ml);
      p.learnTodayMl += ml;
    }
    else p.creditMl = p.creditMl > ml ? p.creditMl - ml : 0;
  }
  // no modo reserva não há o que medir depois: volta direto para IDLE
  p.state = (p.manual || p.mode != MODE_SENSOR) ? IDLE : SOAKING;
  p.stateSince = millis();
  logEvent("%s: bomba desligada apos %lus, ~%lu mL (%s)", cfg.pots[i].name,
           (unsigned long)(elapsed / 1000), (unsigned long)ml, reason);
  logRow(p.manual ? "bomba_manual" : "bomba_auto", String(F("vaso ")) + (i + 1) + F(": ") + ml + F(" mL"));
  checkWaterAlerts();
}

void stopEverything(const char *reason) {
  stopPump(reason);
  for (uint8_t i = 0; i < NUM_POTS; i++) {
    relayWrite(i, false);
    if (pots[i].state == WAIT_PUMP || pots[i].state == SOAKING) pots[i].state = IDLE;
  }
}

// ---------------------------------------------------------------------
// Regras de rega
// ---------------------------------------------------------------------
bool isQuietTime() {
  if (cfg.quietStart == cfg.quietEnd || !timeValid()) return false;
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  uint8_t h = t.tm_hour;
  if (cfg.quietStart < cfg.quietEnd) return h >= cfg.quietStart && h < cfg.quietEnd;
  return h >= cfg.quietStart || h < cfg.quietEnd;  // atravessa a meia-noite
}

bool autoAllowed(uint8_t i) {
  return cfg.autoMode && !cfg.readMode && cfg.pots[i].enabled && reservoirOk && !isQuietTime();
}

void setFault(uint8_t i, const char *msg) {
  pots[i].state = FAULT;
  strncpy(pots[i].fault, msg, sizeof(pots[i].fault) - 1);
  pots[i].fault[sizeof(pots[i].fault) - 1] = 0;
  logEvent("%s: FALHA - %s", cfg.pots[i].name, msg);
  tgAlert(String(F("🛑 ")) + cfg.pots[i].name + F(" em FALHA: ") + msg +
          F("\nResolva e envie /limpar ") + (i + 1));
}

void updatePot(uint8_t i) {
  PotRuntime &p = pots[i];
  const PotSettings &s = cfg.pots[i];
  uint32_t now = millis();

  switch (p.state) {
    case WATERING:
      if (now - p.stateSince >= p.pumpMs) stopPump("tempo concluido");
      break;

    case WAIT_PUMP:
      if (!autoAllowed(i)) { p.state = IDLE; break; }
      if (activePump < 0 && startPump(i, pulseMs(s), false)) {
        p.pulsesThisCycle++;
        p.pulsesToday++;
      }
      break;

    case SOAKING:
      if (now - p.stateSince < (uint32_t)s.soakMinutes * 60000UL) break;
      readSensor(i, true);
      if (!p.sensorOk) { p.state = IDLE; logEvent("%s: leitura invalida apos rega", s.name); break; }
      if (p.percent >= s.targetPercent) {
        p.state = IDLE;
        logEvent("%s: umidade %.0f%% - meta atingida", s.name, p.percent);
        break;
      }
      if (p.pulsesThisCycle >= MAX_PULSES_WITHOUT_RESPONSE &&
          p.percent - p.cycleStartPercent < MIN_RISE_PERCENT) {
        setFault(i, "Umidade nao subiu: reservatorio vazio, mangueira solta ou sensor fora da terra?");
        break;
      }
      if (p.pulsesToday >= maxPulsesEff(i)) {
        p.state = IDLE;
        logEvent("%s: limite diario de pulsos atingido (%.0f%%)", s.name, p.percent);
        if (p.percent < s.dryPercent)
          tgAlert(String(F("⚠️ ")) + s.name + F(": atingiu o limite de ") + maxPulsesEff(i) +
                  F(" pulsos hoje e continua seco (") + String(p.percent, 0) +
                  F("%). Verifique mangueira/gotejadores ou aumente o limite."));
        break;
      }
      if (!autoAllowed(i)) { p.state = IDLE; break; }
      p.state = WAIT_PUMP;
      break;

    case IDLE:
      if (p.mode != MODE_SENSOR) {
        if (autoAllowed(i) && p.creditMl >= s.pulseMl && p.pulsesToday < maxPulsesEff(i) && waterIntervalOk(i)) {
          ferMarkRega(i, false);
          p.pulsesThisCycle = 0;
          p.state = WAIT_PUMP;
          logEvent("%s: modo reserva, credito %.0f mL, regando", s.name, p.creditMl);
        }
        break;
      }
      if (autoAllowed(i) && p.mode == MODE_SENSOR && p.sensorOk && p.percent < s.dryPercent &&
          p.pulsesToday < maxPulsesEff(i) && waterIntervalOk(i)) {
        ferMarkRega(i, false);
        p.cycleStartPercent = p.percent;
        p.pulsesThisCycle = 0;
        p.state = WAIT_PUMP;
        logEvent("%s: seco (%.0f%% < %u%%), iniciando rega", s.name, p.percent, s.dryPercent);
      }
      break;

    case FAULT:
      break;  // só sai com "Limpar falha" no painel
  }
}

void checkDayRollover() {
  static int lastYday = -1;
  static uint32_t lastResetMs = 0;
  bool reset = false;
  if (timeValid()) {
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    if (lastYday != -1 && t.tm_yday != lastYday) reset = true;
    lastYday = t.tm_yday;
  } else if (millis() - lastResetMs > 86400000UL) {
    reset = true;  // sem relógio: zera a cada 24 h de funcionamento
  }
  if (reset) {
    lastResetMs = millis();
    for (uint8_t i = 0; i < NUM_POTS; i++) { pots[i].pulsesToday = 0; pots[i].mlToday = 0; }
    memmove(&persist.history[1], &persist.history[0], sizeof(uint32_t) * (HISTORY_DAYS - 1));
    persist.history[0] = persist.todayMl;
    if (persist.historyCount < HISTORY_DAYS) persist.historyCount++;
    persist.todayMl = 0;
    learnCloseDay();
    savePersist();
    logEvent("Novo dia: contadores zerados");
  }
}

// ---------------------------------------------------------------------
// Servidor web
// ---------------------------------------------------------------------
String timeString(time_t t) {
  char buf[24];
  struct tm tmv;
  localtime_r(&t, &tmv);
  strftime(buf, sizeof(buf), "%d/%m %H:%M:%S", &tmv);
  return String(buf);
}

void handleStatus() {
  String j;
  j.reserve(4096);
  j += F("{\"auto\":");
  j += cfg.autoMode ? F("true") : F("false");
  j += F(",\"readMode\":");
  j += cfg.readMode;
  j += F(",\"logBytes\":");
  j += logBytes();
  j += F(",\"time\":\"");
  j += timeValid() ? timeString(time(nullptr)) : String(F("sem hora"));
  j += F("\",\"uptime\":");
  j += millis() / 1000;
  j += F(",\"net\":\"");
  if (WiFi.status() == WL_CONNECTED) { j += WiFi.SSID(); j += ' '; j += WiFi.localIP().toString(); }
  if (apMode) { j += F(" AP "); j += AP_SSID; j += F(" 192.168.4.1"); }
  j += F("\",\"ads\":");
  j += adsOk ? F("true") : F("false");
  j += F(",\"useReservoir\":");
  j += cfg.useReservoir;
  j += F(",\"reservoirOk\":");
  j += reservoirOk ? F("true") : F("false");
  j += F(",\"quiet\":");
  j += isQuietTime() ? F("true") : F("false");
  j += F(",\"quietStart\":");
  j += cfg.quietStart;
  j += F(",\"quietEnd\":");
  j += cfg.quietEnd;
  j += F(",\"water\":{\"capacity\":");
  j += cfg.reservoirLiters;
  j += F(",\"leftMl\":");    j += waterLeftMl();
  j += F(",\"percent\":");   j += waterPercent();
  j += F(",\"todayMl\":");   j += persist.todayMl;
  j += F(",\"avgMl\":");     j += avgDailyMl();
  j += F(",\"daysLeft\":");  j += daysLeft();
  j += F(",\"alertPct\":");  j += cfg.waterAlertPct;
  j += F("},\"reportHour\":"); j += cfg.reportHour;
  j += F(",\"telegram\":\"");
  j += tgStatus();
  j += F("\",\"flowTestSec\":");
  j += FLOW_TEST_SECONDS;
  j += F(",\"activePump\":");
  j += activePump;
  j += F(",\"climateFactor\":");
  j += String(climateFactor(), 2);
  j += F(",\"ferias\":");
  j += ferJson();
  j += F(",\"pots\":[");
  for (uint8_t i = 0; i < NUM_POTS; i++) {
    const PotRuntime &p = pots[i];
    const PotSettings &s = cfg.pots[i];
    uint32_t elapsed = millis() - p.stateSince;
    uint32_t remaining = 0;
    if (p.state == WATERING && p.pumpMs > elapsed) remaining = (p.pumpMs - elapsed) / 1000;
    if (p.state == SOAKING) {
      uint32_t soak = (uint32_t)s.soakMinutes * 60000UL;
      if (soak > elapsed) remaining = (soak - elapsed) / 1000;
    }
    if (i) j += ',';
    j += F("{\"name\":\"");      j += jsonEscape(s.name);
    j += F("\",\"enabled\":");   j += s.enabled;
    j += F(",\"raw\":");         j += p.raw;
    j += F(",\"percent\":");     j += String(p.percent, 1);
    j += F(",\"sensorOk\":");    j += p.sensorOk ? F("true") : F("false");
    j += F(",\"mode\":\"");      j += MODE_NAMES[p.mode];
    j += F("\",\"modeText\":\""); j += jsonEscape(modeText(i).c_str());
    j += F("\",\"credit\":");     j += (uint32_t)p.creditMl;
    j += F(",\"estDaily\":");    j += s.estDailyMl;
    j += F(",\"forceBroken\":"); j += s.forceBroken;
    j += F(",\"learnAvg\":");    j += learnedAvgMl(i);
    j += F(",\"learnDays\":");   j += persist.learnCount[i];
    j += F(",\"learnToday\":");  j += p.learnTodayMl;
    j += F(",\"learnValid\":");  j += p.learnTodayValid ? F("true") : F("false");
    j += F(",\"state\":\"");     j += STATE_NAMES[p.state];
    j += F("\",\"remaining\":"); j += remaining;
    j += F(",\"pulsesToday\":"); j += p.pulsesToday;
    j += F(",\"mlToday\":");     j += p.mlToday;
    j += F(",\"fault\":\"");     j += jsonEscape(p.fault);
    j += F("\",\"dry\":");       j += s.dryPercent;
    j += F(",\"target\":");      j += s.targetPercent;
    j += F(",\"pulseMl\":");     j += s.pulseMl;
    j += F(",\"pulseSec\":");    j += pulseMs(s) / 1000;
    j += F(",\"flow\":");        j += s.flowMlPerMin;
    j += F(",\"soak\":");        j += s.soakMinutes;
    j += F(",\"maxPulses\":");   j += s.maxPulsesPerDay;
    j += F(",\"maxPulsesToday\":"); j += maxPulsesEff(i);
    j += F(",\"rawDry\":");      j += s.rawDry;
    j += F(",\"rawWet\":");      j += s.rawWet;
    j += '}';
  }
  j += F("],\"events\":[");
  for (uint8_t n = 0; n < eventLen; n++) {
    const Event &e = events[(eventHead + EVENT_COUNT - 1 - n) % EVENT_COUNT];  // mais recente primeiro
    if (n) j += ',';
    j += F("{\"t\":\"");
    if (e.when) j += timeString(e.when);
    else { j += F("+"); j += e.upSec; j += 's'; }
    j += F("\",\"m\":\"");
    j += jsonEscape(e.msg);
    j += F("\"}");
  }
  j += F("]}");
  server.send(200, F("application/json"), j);
}

int potArg() {
  if (!server.hasArg("pot")) return -1;
  int i = server.arg("pot").toInt();
  return (i >= 0 && i < NUM_POTS) ? i : -1;
}

// Rega manual (painel e Telegram). Retorna "" se ok, ou a mensagem de erro.
String manualWater(int i, long sec) {
  if (i < 0 || i >= NUM_POTS) return F("Vaso invalido");
  if (sec < 1 || sec > MAX_PUMP_SECONDS) return String(F("Tempo deve ser entre 1 e ")) + MAX_PUMP_SECONDS + F(" s");
  if (activePump >= 0) return F("Outra bomba esta ligada");
  if (cfg.useReservoir && !reservoirOk) return F("Reservatorio vazio");
  if (pots[i].state == FAULT) pots[i].fault[0] = 0;
  startPump(i, sec * 1000UL, true);
  return String();
}

void handleWater() {
  String err = manualWater(potArg(), server.arg("sec").toInt());
  if (err.length()) server.send(409, F("text/plain"), err);
  else server.send(200, F("text/plain"), F("OK"));
}

// Teste de vazão: a bomba roda FLOW_TEST_SECONDS; o usuário mede o volume
// num copo medidor e informa os mL. Vazão (mL/min) = mL x 60 / segundos.
String setFlowFromTest(int i, long ml) {
  if (i < 0 || i >= NUM_POTS) return F("Vaso invalido");
  if (ml < 5 || ml > 5000) return F("Volume deve ser entre 5 e 5000 mL");
  uint32_t flow = (uint32_t)ml * 60UL / FLOW_TEST_SECONDS;
  if (flow < 50) flow = 50;
  if (flow > 20000) flow = 20000;
  cfg.pots[i].flowMlPerMin = flow;
  saveSettings();
  logEvent("%s: vazao calibrada %ld mL em %ds = %lu mL/min", cfg.pots[i].name, ml, FLOW_TEST_SECONDS,
           (unsigned long)flow);
  return String();
}

void handleFlowTest() {
  nextPumpSource = "teste";
  String err = manualWater(potArg(), FLOW_TEST_SECONDS);
  if (err.length()) nextPumpSource = "painel";
  if (err.length()) server.send(409, F("text/plain"), err);
  else server.send(200, F("text/plain"), F("OK"));
}

void handleFlow() {
  int i = potArg();
  String err = setFlowFromTest(i, server.arg("ml").toInt());
  if (err.length()) server.send(400, F("text/plain"), err);
  else server.send(200, F("text/plain"), String(cfg.pots[i].flowMlPerMin));
}

void handleForget() {
  int i = potArg();
  if (i < 0) { server.send(400, F("text/plain"), F("Vaso invalido")); return; }
  forgetLearning(i);
  updateModes();
  logEvent("%s: aprendizado apagado", cfg.pots[i].name);
  server.send(200, F("text/plain"), F("OK"));
}

void handleRefill() {
  if (!waterTracking()) { server.send(400, F("text/plain"), F("Informe a capacidade do reservatorio nas configuracoes")); return; }
  int liters = server.hasArg("liters") && server.arg("liters").length() ? server.arg("liters").toInt() : -1;
  refillWater(liters);
  logEvent("Reservatorio reabastecido: %lu mL", (unsigned long)waterLeftMl());
  server.send(200, F("text/plain"), F("OK"));
}

void handleStop() {
  stopEverything("parada pelo painel");
  server.send(200, F("text/plain"), F("OK"));
}

void handleCalibrate() {
  int i = potArg();
  String point = server.arg("point");
  if (i < 0 || (point != "dry" && point != "wet")) { server.send(400, F("text/plain"), F("Parametros invalidos")); return; }
  if (!adsOk) { server.send(500, F("text/plain"), F("ADS1115 nao encontrado")); return; }
  readSensor(i, true);
  if (point == "dry") cfg.pots[i].rawDry = pots[i].raw;
  else cfg.pots[i].rawWet = pots[i].raw;
  saveSettings();
  computePercent(i);
  logEvent("%s: calibrado ponto %s = %d", cfg.pots[i].name, point == "dry" ? "SECO" : "MOLHADO", pots[i].raw);
  server.send(200, F("text/plain"), String(pots[i].raw));
}

void handleClearFault() {
  int i = potArg();
  if (i < 0) { server.send(400, F("text/plain"), F("Vaso invalido")); return; }
  if (pots[i].state == FAULT) {
    pots[i].state = IDLE;
    pots[i].fault[0] = 0;
    logEvent("%s: falha limpa pelo usuario", cfg.pots[i].name);
  }
  server.send(200, F("text/plain"), F("OK"));
}

void handleAuto() {
  cfg.autoMode = server.arg("on") == "1";
  if (!cfg.autoMode) {
    // pausa: cancela ciclos automáticos em andamento
    if (activePump >= 0 && !pots[activePump].manual) stopPump("modo automatico pausado");
    for (uint8_t i = 0; i < NUM_POTS; i++)
      if (pots[i].state == WAIT_PUMP || pots[i].state == SOAKING) pots[i].state = IDLE;
  }
  saveSettings();
  logEvent("Modo automatico %s", cfg.autoMode ? "LIGADO" : "PAUSADO");
  server.send(200, F("text/plain"), F("OK"));
}

long argLong(const String &name, long def, long lo, long hi) {
  if (!server.hasArg(name)) return def;
  return constrain(server.arg(name).toInt(), lo, hi);
}

void handleSettings() {
  for (uint8_t i = 0; i < NUM_POTS; i++) {
    PotSettings &s = cfg.pots[i];
    String p = String('p') + i + '_';
    if (server.hasArg(p + "name")) {
      String n = server.arg(p + "name");
      n.replace("\"", ""); n.replace("\\", ""); n.replace("<", ""); n.replace(">", "");
      n.trim();
      if (n.length()) strlcpy(s.name, n.c_str(), sizeof(s.name));
    }
    s.enabled = server.arg(p + "enabled") == "1";
    s.dryPercent = argLong(p + "dry", s.dryPercent, 1, 95);
    s.targetPercent = argLong(p + "target", s.targetPercent, 5, 100);
    if (s.targetPercent <= s.dryPercent) s.targetPercent = min(100, s.dryPercent + 5);
    s.pulseMl = argLong(p + "pulseMl", s.pulseMl, 10, 5000);
    s.flowMlPerMin = argLong(p + "flow", s.flowMlPerMin, 50, 20000);
    s.soakMinutes = argLong(p + "soak", s.soakMinutes, 1, 240);
    s.maxPulsesPerDay = argLong(p + "maxPulses", s.maxPulsesPerDay, 0, 50);
    s.rawDry = argLong(p + "rawDry", s.rawDry, 0, 32767);
    s.rawWet = argLong(p + "rawWet", s.rawWet, 0, 32767);
    s.estDailyMl = argLong(p + "estDaily", s.estDailyMl, 0, 20000);
    s.forceBroken = server.arg(p + "forceBroken") == "1";
    computePercent(i);
  }
  cfg.useReservoir = server.arg("useReservoir") == "1";
  bool rm = server.arg("readMode") == "1";
  if (rm != (bool)cfg.readMode) setReadMode(rm);
  cfg.quietStart = argLong("quietStart", cfg.quietStart, 0, 23);
  cfg.quietEnd = argLong("quietEnd", cfg.quietEnd, 0, 23);
  uint16_t oldCap = cfg.reservoirLiters;
  cfg.reservoirLiters = argLong("reservoirLiters", cfg.reservoirLiters, 0, 5000);
  if (cfg.reservoirLiters != oldCap) refillWater(-1);  // nova capacidade: considera cheio
  cfg.waterAlertPct = argLong("waterAlertPct", cfg.waterAlertPct, 0, 90);
  cfg.reportHour = argLong("reportHour", cfg.reportHour, 0, 24);
  updateModes();
  saveSettings();
  readReservoir();
  logEvent("Configuracoes salvas");
  server.send(200, F("text/plain"), F("OK"));
}

void setupWeb() {
  server.on("/", HTTP_GET, []() { server.send_P(200, "text/html; charset=utf-8", INDEX_HTML); });
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/water", HTTP_POST, handleWater);
  server.on("/api/stop", HTTP_POST, handleStop);
  server.on("/api/calibrate", HTTP_POST, handleCalibrate);
  server.on("/api/clearfault", HTTP_POST, handleClearFault);
  server.on("/api/auto", HTTP_POST, handleAuto);
  server.on("/api/settings", HTTP_POST, handleSettings);
  server.on("/api/refill", HTTP_POST, handleRefill);
  server.on("/api/flowtest", HTTP_POST, handleFlowTest);
  server.on("/api/flow", HTTP_POST, handleFlow);
  server.on("/api/forget", HTTP_POST, handleForget);
  setupLogWeb();
  setupFerWeb();
  server.onNotFound([]() { server.send(404, F("text/plain"), F("Nao encontrado")); });
  server.begin();
}

// ---------------------------------------------------------------------
// Wi-Fi
// ---------------------------------------------------------------------
void startAP() {
  if (apMode) return;
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(AP_SSID, AP_PASSWORD);
  apMode = true;
  logEvent("Rede propria '%s' ativa: http://192.168.4.1", AP_SSID);
}

void setupWiFi() {
  WiFi.persistent(false);
  WiFi.hostname(HOSTNAME);
  WiFi.setAutoReconnect(true);
  if (strlen(WIFI_SSID) == 0) { startAP(); return; }

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.printf("Conectando a %s", WIFI_SSID);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < WIFI_CONNECT_TIMEOUT_MS) {
    delay(250);
    Serial.print('.');
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    logEvent("Wi-Fi conectado: http://%s ou http://%s.local", WiFi.localIP().toString().c_str(), HOSTNAME);
  } else {
    logEvent("Wi-Fi nao conectou; continuarei tentando");
    startAP();  // modo AP+STA: o ESP continua tentando a rede de casa
  }
}

// ---------------------------------------------------------------------
// setup / loop
// ---------------------------------------------------------------------
void setup() {
  // Relés DESLIGADOS antes de qualquer outra coisa
  for (uint8_t i = 0; i < NUM_POTS; i++) {
    relayWrite(i, false);
    pinMode(RELAY_PINS[i], OUTPUT);
    relayWrite(i, false);
  }
#if SENSOR_POWER_PIN >= 0
  pinMode(SENSOR_POWER_PIN, OUTPUT);
  digitalWrite(SENSOR_POWER_PIN, LOW);
#endif

  Serial.begin(115200);
  delay(100);
  Serial.println(F("\n\n=== Rega Automatica ==="));

  loadSettings();

  Wire.begin(I2C_SDA, I2C_SCL);
  adsOk = ads.begin(ADS_ADDRESS);
  if (adsOk) ads.setGain(GAIN_ONE);  // faixa 0..4,096 V
  logEvent(adsOk ? "ADS1115 OK" : "ADS1115 NAO encontrado - verifique SDA/SCL/3,3V");

  setupWiFi();
  configTime(TZ_INFO, NTP_SERVER1, NTP_SERVER2);
  MDNS.begin(HOSTNAME);
  MDNS.addService("http", "tcp", 80);

  ArduinoOTA.setHostname(HOSTNAME);
  if (strlen(OTA_PASSWORD)) ArduinoOTA.setPassword(OTA_PASSWORD);
  ArduinoOTA.onStart([]() { stopEverything("atualizacao OTA"); });
  ArduinoOTA.begin();

  setupWeb();
  readAllSensors();
  netSetup();
  logInit();
  ferSetup();

  // Não rega imediatamente após ligar: espera 1 leitura extra para
  // evitar regar por causa de uma leitura ruim no boot.
  for (uint8_t i = 0; i < NUM_POTS; i++) pots[i].stateSince = millis();
}

void loop() {
  static uint32_t lastRead = 0;
  static uint32_t lastReservoir = 0;
  static uint32_t bootMs = millis();
  uint32_t now = millis();

  server.handleClient();
  MDNS.update();
  ArduinoOTA.handle();
  netLoop();
  ferLoop();   // botões físicos

  // Proteção contra bomba a seco: com bomba ligada, confere a boia a cada 1 s
  if (activePump >= 0 && cfg.useReservoir && now - lastReservoir >= 1000) {
    lastReservoir = now;
    readReservoir();
    if (!reservoirOk) stopPump("reservatorio vazio");
  }

  if (now - lastRead >= SENSOR_READ_INTERVAL_MS) {
    lastRead = now;
    readAllSensors();
    accrueEstimate();
    checkDayRollover();
    hourlyTick();
    ferOnReading();
  }

  // Só começa a rega automática depois de 3 leituras (~100 s): é o tempo para
  // identificar sensores danificados e já ligar o modo reserva certo.
  if (now - bootMs > 3 * SENSOR_READ_INTERVAL_MS + 10000UL) {
    for (uint8_t i = 0; i < NUM_POTS; i++) updatePot(i);
  } else if (activePump >= 0) {
    updatePot(activePump);  // no início só aceita rega manual
  }

  // Trava de segurança absoluta
  if (activePump >= 0 && now - pots[activePump].stateSince > (MAX_PUMP_SECONDS + 5) * 1000UL)
    stopPump("trava de seguranca");
}

#include "leituras.h"
#include "telegram.h"
#include "ferias.h"
