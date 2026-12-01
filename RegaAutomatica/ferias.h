// =====================================================================
//  Plano de férias: aprende com as suas regas e depois rega sozinho
//
//  1. APRENDIZADO (padrão 7 dias): a rega automática fica desligada
//     (modo leitura). Você rega pelos BOTÕES (físicos ou no Telegram),
//     pelo painel ou à mão (/reguei). Cada rega vira uma amostra:
//       quantos mL, umidade ANTES e umidade 60 min DEPOIS, hora, clima.
//  2. Ao fim do aprendizado a placa calcula o PADRÃO de cada vaso:
//       - "Regar abaixo de" = umidade em que você costuma regar
//       - "Meta"            = umidade que o vaso atinge depois de uma rega sua
//       - volume do pulso   = 1/3 da sua rega típica (absorve melhor)
//       - limite diário     = folga sobre o maior consumo diário observado
//       - consumo médio/dia = usado se TODOS os sensores falharem
//     e liga a rega automática por FERIAS_AUTO_DAYS (padrão 20 dias).
//  3. AUTÔNOMO: rega pelo sensor com o padrão aprendido. Se o serviço
//     companheiro (pasta servidor/) enviar a evapotranspiração (ET0) da
//     sua região, o limite diário e a rega de reserva são ajustados pelo
//     clima: dia mais quente/seco que a semana de aprendizado = mais água.
//  4. Depois dos 20 dias a placa CONTINUA regando com o mesmo padrão
//     (você pode atrasar a volta) e avisa no Telegram.
//
//  Incluído no FIM de RegaAutomatica.ino (usa as variáveis de lá).
// =====================================================================
#pragma once

enum FerPhase : uint8_t { FER_OFF, FER_LEARNING, FER_AUTO, FER_DONE };
static const char *FER_PHASE_NAMES[] = {"desligado", "aprendendo", "autonomo", "concluido"};

struct FerPlanPot {
  uint8_t valid = 0;
  uint8_t dry = 0, target = 0, maxPulses = 0;
  uint16_t pulseMl = 0, dailyMl = 0, typicalMl = 0;
  uint8_t samples = 0;
};

struct FerState {
  uint8_t phase = FER_OFF;
  uint32_t learnStart = 0;   // epoch
  uint8_t learnDays = FERIAS_LEARN_DAYS;
  uint32_t autoStart = 0;
  uint8_t autoDays = FERIAS_AUTO_DAYS;
  uint8_t doneAlert = 0;
  // clima (enviado pelo serviço companheiro)
  float et0 = 0;             // mm/dia previsto para hoje
  float tmax = 0;
  float rain = 0;            // mm previstos
  uint32_t climaAt = 0;      // epoch da última atualização
  uint16_t minHours = MIN_HOURS_BETWEEN_WATERINGS;  // intervalo mínimo entre regas do mesmo vaso
  uint32_t lastRega[NUM_POTS] = {0, 0, 0};           // epoch do início da última rega de cada vaso
  uint8_t lastRegaManual[NUM_POTS] = {0, 0, 0};
  float et0BaseSum = 0;      // soma das ET0 recebidas durante o aprendizado
  uint16_t et0BaseCount = 0;
  FerPlanPot plan[NUM_POTS];
} fer;

// Sessão de rega manual em andamento (por vaso)
struct FerSession {
  bool open = false;
  uint32_t lastMs = 0;       // millis() do último evento
  uint32_t startEpoch = 0;
  float before = -1;
  uint32_t ml = 0;
  char source[10] = "";
};
FerSession ferSess[NUM_POTS];

// Umidade de 10-20 min atrás (para "antes" das regas feitas à mão)
float ferPctMid[NUM_POTS] = {-1, -1, -1};
float ferPctOld[NUM_POTS] = {-1, -1, -1};

// Botões
struct FerButton {
  bool enabled = false;
  bool stablePressed = false;
  bool lastRaw = false;
  uint32_t changedMs = 0;
};
FerButton ferBtn[NUM_POTS];

const char *nextPumpSource = "painel";   // quem pediu a próxima rega manual
char ferActiveSource[NUM_POTS][10];

uint32_t ferNow() { return timeValid() ? (uint32_t)time(nullptr) : 0; }

// ---------------------------------------------------------------------
// Persistência (LittleFS, JSON)
// ---------------------------------------------------------------------
void ferSave() {
  if (!fsOk) return;
  JsonDocument d;
  d["phase"] = fer.phase;
  d["learnStart"] = fer.learnStart;
  d["learnDays"] = fer.learnDays;
  d["autoStart"] = fer.autoStart;
  d["autoDays"] = fer.autoDays;
  d["doneAlert"] = fer.doneAlert;
  d["et0"] = fer.et0;
  d["tmax"] = fer.tmax;
  d["rain"] = fer.rain;
  d["climaAt"] = fer.climaAt;
  d["et0BaseSum"] = fer.et0BaseSum;
  d["et0BaseCount"] = fer.et0BaseCount;
  d["minHours"] = fer.minHours;
  for (uint8_t i = 0; i < NUM_POTS; i++) {
    d["lastRega"][i] = fer.lastRega[i];
    d["lastRegaManual"][i] = fer.lastRegaManual[i];
  }
  JsonArray pl = d["plan"].to<JsonArray>();
  for (uint8_t i = 0; i < NUM_POTS; i++) {
    JsonObject o = pl.add<JsonObject>();
    const FerPlanPot &p = fer.plan[i];
    o["valid"] = p.valid; o["dry"] = p.dry; o["target"] = p.target; o["maxPulses"] = p.maxPulses;
    o["pulseMl"] = p.pulseMl; o["dailyMl"] = p.dailyMl; o["typicalMl"] = p.typicalMl; o["samples"] = p.samples;
  }
  File f = LittleFS.open(FERIAS_FILE, "w");
  if (!f) return;
  serializeJson(d, f);
  f.close();
}

void ferLoad() {
  if (!fsOk || !LittleFS.exists(FERIAS_FILE)) return;
  File f = LittleFS.open(FERIAS_FILE, "r");
  if (!f) return;
  JsonDocument d;
  DeserializationError e = deserializeJson(d, f);
  f.close();
  if (e) return;
  fer.phase = d["phase"] | 0;
  fer.learnStart = d["learnStart"] | 0;
  fer.learnDays = d["learnDays"] | FERIAS_LEARN_DAYS;
  fer.autoStart = d["autoStart"] | 0;
  fer.autoDays = d["autoDays"] | FERIAS_AUTO_DAYS;
  fer.doneAlert = d["doneAlert"] | 0;
  fer.et0 = d["et0"] | 0.0f;
  fer.tmax = d["tmax"] | 0.0f;
  fer.rain = d["rain"] | 0.0f;
  fer.climaAt = d["climaAt"] | 0;
  fer.et0BaseSum = d["et0BaseSum"] | 0.0f;
  fer.et0BaseCount = d["et0BaseCount"] | 0;
  fer.minHours = d["minHours"] | MIN_HOURS_BETWEEN_WATERINGS;
  for (uint8_t i = 0; i < NUM_POTS; i++) {
    fer.lastRega[i] = d["lastRega"][i] | 0;
    fer.lastRegaManual[i] = d["lastRegaManual"][i] | 0;
  }
  for (uint8_t i = 0; i < NUM_POTS; i++) {
    JsonObject o = d["plan"][i];
    FerPlanPot &p = fer.plan[i];
    p.valid = o["valid"] | 0; p.dry = o["dry"] | 0; p.target = o["target"] | 0; p.maxPulses = o["maxPulses"] | 0;
    p.pulseMl = o["pulseMl"] | 0; p.dailyMl = o["dailyMl"] | 0; p.typicalMl = o["typicalMl"] | 0;
    p.samples = o["samples"] | 0;
  }
  if (fer.phase > FER_DONE) fer.phase = FER_OFF;
}

// ---------------------------------------------------------------------
// Clima
// ---------------------------------------------------------------------
bool climaFresh() {
  uint32_t now = ferNow();
  return fer.climaAt && now && now - fer.climaAt < (uint32_t)CLIMA_MAX_AGE_H * 3600UL;
}

float et0Baseline() { return fer.et0BaseCount ? fer.et0BaseSum / fer.et0BaseCount : 0; }

// Quanto mais (ou menos) água que na semana de aprendizado. 1.0 = igual.
float climateFactor() {
  if (fer.phase < FER_AUTO || !climaFresh()) return 1.0f;
  float base = et0Baseline();
  if (base <= 0.1f || fer.et0 <= 0) return 1.0f;
  float f = fer.et0 / base;
  if (f < CLIMA_FACTOR_MIN) f = CLIMA_FACTOR_MIN;
  if (f > CLIMA_FACTOR_MAX) f = CLIMA_FACTOR_MAX;
  return f;
}

// Limite diário de pulsos ajustado pelo clima (nunca abaixo de 1)
uint8_t maxPulsesEff(uint8_t i) {
  uint8_t base = cfg.pots[i].maxPulsesPerDay;
  if (base == 0) return 0;
  float v = base * climateFactor();
  int n = (int)(v + 0.5f);
  if (n < 1) n = 1;
  if (n > 50) n = 50;
  return (uint8_t)n;
}

void ferSetClima(float et0, float tmax, float rain) {
  fer.et0 = et0;
  fer.tmax = tmax;
  fer.rain = rain;
  fer.climaAt = ferNow();
  if (fer.phase == FER_LEARNING && et0 > 0) {
    fer.et0BaseSum += et0;
    fer.et0BaseCount++;
  }
  ferSave();
}

// ---------------------------------------------------------------------
// Intervalo mínimo entre regas (padrão 48 h, como as plantas estão acostumadas)
//
// Uma "rega" pode ter vários pulsos: os pulsos automáticos dentro de
// WATERING_WINDOW_MIN do início contam como a mesma rega. Regas manuais
// (botão, Telegram, /reguei) também reiniciam o relógio das 48 h, mas nunca
// são bloqueadas: você sempre pode regar à mão.
// ---------------------------------------------------------------------
uint32_t lastRegaMs[NUM_POTS] = {0, 0, 0};  // reserva se o relógio ainda não sincronizou

// Segundos desde o início da última rega (0xFFFFFFFF = nunca)
uint32_t secsSinceRega(uint8_t i) {
  uint32_t now = ferNow();
  if (now && fer.lastRega[i] && now >= fer.lastRega[i]) return now - fer.lastRega[i];
  if (lastRegaMs[i]) return (millis() - lastRegaMs[i]) / 1000;
  return 0xFFFFFFFFUL;
}

bool waterIntervalOk(uint8_t i) {
  if (fer.minHours == 0) return true;
  uint32_t s = secsSinceRega(i);
  if (s == 0xFFFFFFFFUL) return true;
  if (!fer.lastRegaManual[i] && s < (uint32_t)WATERING_WINDOW_MIN * 60UL) return true;  // mesma rega, próximo pulso
  return s >= (uint32_t)fer.minHours * 3600UL;
}

// Horas até liberar a próxima rega automática (0 = liberada)
uint16_t hoursUntilRega(uint8_t i) {
  if (waterIntervalOk(i)) return 0;
  uint32_t left = (uint32_t)fer.minHours * 3600UL - secsSinceRega(i);
  return (left + 3599) / 3600;
}

void ferMarkRega(uint8_t i, bool manual) {
  // pulso automático seguinte da mesma rega: não reinicia o relógio
  if (!manual && !fer.lastRegaManual[i] && secsSinceRega(i) < (uint32_t)WATERING_WINDOW_MIN * 60UL) return;
  fer.lastRega[i] = ferNow();
  fer.lastRegaManual[i] = manual;
  lastRegaMs[i] = millis();
  if (!lastRegaMs[i]) lastRegaMs[i] = 1;
  ferSave();
}

// ---------------------------------------------------------------------
// Amostras de aprendizado (/aprendizado.csv)
// data_hora;epoch;vaso;ml;umid_antes;umid_depois;fonte;et0
// ---------------------------------------------------------------------
void ferWriteSample(uint8_t i, const FerSession &s, float after) {
  if (!fsOk) return;
  bool header = !LittleFS.exists(FERIAS_SAMPLES_FILE);
  File f = LittleFS.open(FERIAS_SAMPLES_FILE, "a");
  if (!f) return;
  if (header) f.print(F("data_hora;epoch;vaso;ml;umid_antes;umid_depois;fonte;et0\n"));
  String line;
  if (s.startEpoch) {
    char buf[20];
    time_t t = s.startEpoch;
    struct tm tmv;
    localtime_r(&t, &tmv);
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", &tmv);
    line += buf;
  }
  line += ';'; line += s.startEpoch;
  line += ';'; line += i + 1;
  line += ';'; line += s.ml;
  line += ';'; if (s.before >= 0) line += String(s.before, 1);
  line += ';'; if (after >= 0) line += String(after, 1);
  line += ';'; line += s.source;
  line += ';'; if (climaFresh()) line += String(fer.et0, 2);
  line += '\n';
  f.print(line);
  f.close();
  logEvent("%s: amostra de rega %lu mL, %.0f%% -> %.0f%%", cfg.pots[i].name, (unsigned long)s.ml, s.before, after);
}

void ferCloseSession(uint8_t i) {
  FerSession &s = ferSess[i];
  if (!s.open) return;
  float after = pots[i].sensorOk ? pots[i].percent : -1;
  ferWriteSample(i, s, after);
  s.open = false;
}

void ferTouchSession(uint8_t i, float before, const char *source) {
  FerSession &s = ferSess[i];
  uint32_t now = millis();
  if (s.open && now - s.lastMs > (uint32_t)FERIAS_SESSION_GAP_MIN * 60000UL) ferCloseSession(i);
  if (!s.open) {
    ferMarkRega(i, true);
    s.open = true;
    s.ml = 0;
    s.before = before;
    s.startEpoch = ferNow();
    strlcpy(s.source, source, sizeof(s.source));
  }
  s.lastMs = now;
}

// Chamado por startPump() em regas manuais
void ferOnPumpStart(uint8_t i) {
  strlcpy(ferActiveSource[i], nextPumpSource, sizeof(ferActiveSource[i]));
  nextPumpSource = "painel";
  if (strcmp(ferActiveSource[i], "teste") == 0) return;  // teste de vazão não é rega
  ferTouchSession(i, pots[i].sensorOk ? pots[i].percent : -1, ferActiveSource[i]);
}

// Chamado por stopPump() em regas manuais
void ferOnPumpStop(uint8_t i, uint32_t ml) {
  if (strcmp(ferActiveSource[i], "teste") == 0) return;
  ferSess[i].ml += ml;
  ferSess[i].lastMs = millis();
}

// Rega feita à mão (/reguei): o "antes" é a umidade de 10-20 min atrás
void ferOnHandWater(uint8_t i, long ml) {
  float before = ferPctOld[i] >= 0 ? ferPctOld[i] : (pots[i].sensorOk ? pots[i].percent : -1);
  ferTouchSession(i, before, "mao");
  ferSess[i].ml += ml;
}

// ---------------------------------------------------------------------
// Cálculo do padrão
// ---------------------------------------------------------------------
#define FER_MAX_SAMPLES 60

float ferMedian(float *v, uint8_t n) {
  if (!n) return -1;
  for (uint8_t a = 1; a < n; a++) {  // insertion sort (n pequeno)
    float x = v[a];
    int8_t b = a - 1;
    while (b >= 0 && v[b] > x) { v[b + 1] = v[b]; b--; }
    v[b + 1] = x;
  }
  return n % 2 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2;
}

uint16_t roundTo10(float x) { return (uint16_t)((uint32_t)(x + 5) / 10 * 10); }

// Lê as amostras desde o início do aprendizado e calcula o plano de cada vaso.
// Retorna o texto do resumo para o Telegram.
String ferComputePlan() {
  // static: grande demais para a pilha do ESP8266 (4 KB)
  static float before[NUM_POTS][FER_MAX_SAMPLES], after[NUM_POTS][FER_MAX_SAMPLES], ml[NUM_POTS][FER_MAX_SAMPLES];
  static uint32_t dayMl[NUM_POTS][31];
  uint8_t nB[NUM_POTS] = {0}, nA[NUM_POTS] = {0}, nM[NUM_POTS] = {0};
  uint8_t days = fer.learnDays ? fer.learnDays : 1;
  if (days > 31) days = 31;
  memset(dayMl, 0, sizeof(dayMl));
  uint32_t totalMl[NUM_POTS] = {0};

  if (fsOk && LittleFS.exists(FERIAS_SAMPLES_FILE)) {
    File f = LittleFS.open(FERIAS_SAMPLES_FILE, "r");
    f.readStringUntil('\n');  // cabeçalho
    while (f.available()) {
      String line = f.readStringUntil('\n');
      String col[8];
      uint8_t c = 0;
      int start = 0;
      for (int k = 0; k <= (int)line.length() && c < 8; k++) {
        if (k == (int)line.length() || line[k] == ';') { col[c++] = line.substring(start, k); start = k + 1; }
      }
      if (c < 7) continue;
      uint32_t ep = strtoul(col[1].c_str(), nullptr, 10);
      int pot = col[2].toInt() - 1;
      if (pot < 0 || pot >= NUM_POTS) continue;
      if (fer.learnStart && ep && ep < fer.learnStart) continue;  // amostra de antes do aprendizado
      uint32_t m = strtoul(col[3].c_str(), nullptr, 10);
      if (m == 0) continue;
      if (nM[pot] < FER_MAX_SAMPLES) ml[pot][nM[pot]++] = m;
      if (col[4].length() && nB[pot] < FER_MAX_SAMPLES) before[pot][nB[pot]++] = col[4].toFloat();
      if (col[5].length() && nA[pot] < FER_MAX_SAMPLES) after[pot][nA[pot]++] = col[5].toFloat();
      totalMl[pot] += m;
      if (ep && fer.learnStart && ep >= fer.learnStart) {
        uint32_t d = (ep - fer.learnStart) / 86400UL;
        if (d < days) dayMl[pot][d] += m;
      }
    }
    f.close();
  }

  String t = F("🧠 Padrão aprendido");
  for (uint8_t i = 0; i < NUM_POTS; i++) {
    FerPlanPot &p = fer.plan[i];
    p = FerPlanPot();
    p.samples = nM[i];
    t += F("\n\n"); t += cfg.pots[i].name; t += F(": ");
    if (nM[i] < FERIAS_MIN_SAMPLES || nB[i] < 1 || nA[i] < 1) {
      t += nM[i];
      t += F(" rega(s) registrada(s) – pouco para aprender. Mantidos os valores atuais (rega <");
      t += cfg.pots[i].dryPercent; t += F("%, meta "); t += cfg.pots[i].targetPercent; t += F("%).");
      continue;
    }
    float dry = ferMedian(before[i], nB[i]);
    float target = ferMedian(after[i], nA[i]);
    float typical = ferMedian(ml[i], nM[i]);
    if (dry < 10) dry = 10;
    if (dry > 85) dry = 85;
    if (target < dry + 8) target = dry + 8;
    if (target > 95) target = 95;
    uint32_t maxDay = 0;
    for (uint8_t d = 0; d < days; d++) if (dayMl[i][d] > maxDay) maxDay = dayMl[i][d];
    uint32_t avgDay = totalMl[i] / days;
    uint16_t pulse = roundTo10(typical / 3);
    if (pulse < 50) pulse = 50;
    if (pulse > 1000) pulse = 1000;
    float allowance = max((float)maxDay * 1.5f, (float)avgDay * 2.0f);
    int maxP = (int)ceilf(allowance / pulse);
    if (maxP < 2) maxP = 2;
    if (maxP > 20) maxP = 20;

    p.valid = 1;
    p.dry = (uint8_t)(dry + 0.5f);
    p.target = (uint8_t)(target + 0.5f);
    p.pulseMl = pulse;
    p.maxPulses = (uint8_t)maxP;
    p.dailyMl = (uint16_t)min<uint32_t>(avgDay, 20000);
    p.typicalMl = (uint16_t)min<float>(typical, 20000);

    t += nM[i]; t += F(" regas, típica "); t += p.typicalMl; t += F(" mL");
    t += F("\n   regar abaixo de "); t += p.dry; t += F("% · meta "); t += p.target; t += '%';
    t += F("\n   pulso "); t += p.pulseMl; t += F(" mL · até "); t += p.maxPulses;
    t += F(" pulsos/dia · média "); t += p.dailyMl; t += F(" mL/dia");
  }
  if (fer.et0BaseCount) {
    t += F("\n\n🌤 Clima base (ET0 média): "); t += String(et0Baseline(), 1); t += F(" mm/dia");
  } else {
    t += F("\n\n🌤 Sem dados de clima (serviço companheiro desligado): sem ajuste pelo clima.");
  }
  return t;
}

// Aplica o plano às configurações e semeia a "média aprendida" do modo reserva
void ferApplyPlan() {
  for (uint8_t i = 0; i < NUM_POTS; i++) {
    const FerPlanPot &p = fer.plan[i];
    if (!p.valid) continue;
    PotSettings &s = cfg.pots[i];
    s.dryPercent = p.dry;
    s.targetPercent = p.target;
    s.pulseMl = p.pulseMl;
    s.maxPulsesPerDay = p.maxPulses;
    if (p.dailyMl) s.estDailyMl = p.dailyMl;
    s.enabled = 1;
    if (persist.learnCount[i] < LEARN_MIN_DAYS && p.dailyMl) {
      uint8_t n = min<uint8_t>(fer.learnDays, LEARN_DAYS);
      for (uint8_t d = 0; d < n; d++) persist.learnMl[i][d] = p.dailyMl;
      persist.learnCount[i] = n;
    }
  }
  savePersist();
  cfg.autoMode = 1;
  saveSettings();
  if (cfg.readMode) setReadMode(false);
  updateModes();
}

// ---------------------------------------------------------------------
// Fases
// ---------------------------------------------------------------------
String ferStartLearning(uint8_t days) {
  if (!timeValid()) return F("Relógio ainda não sincronizou (precisa de internet). Tente em 1 minuto.");
  if (!fsOk) return F("Memória de arquivos indisponível: veja a opção Flash Size com FS.");
  fer.phase = FER_LEARNING;
  fer.learnStart = ferNow();
  fer.learnDays = days ? days : FERIAS_LEARN_DAYS;
  fer.et0BaseSum = 0;
  fer.et0BaseCount = 0;
  fer.doneAlert = 0;
  for (uint8_t i = 0; i < NUM_POTS; i++) fer.plan[i] = FerPlanPot();
  ferSave();
  if (!cfg.readMode) setReadMode(true);
  logEvent("Ferias: aprendizado iniciado (%u dias)", fer.learnDays);
  logRow("ferias_aprendizado", String(fer.learnDays) + F(" dias"));
  return String();
}

String ferStartAuto(uint8_t days) {
  String summary = ferComputePlan();
  ferApplyPlan();
  fer.phase = FER_AUTO;
  fer.autoStart = ferNow();
  if (days) fer.autoDays = days;
  fer.doneAlert = 0;
  ferSave();
  logEvent("Ferias: modo autonomo por %u dias", fer.autoDays);
  logRow("ferias_autonomo", String(fer.autoDays) + F(" dias"));
  summary += F("\n\n▶️ Rega AUTÔNOMA ligada por ");
  summary += fer.autoDays;
  summary += F(" dias. Bom passeio! 🌴");
  return summary;
}

void ferStop() {
  fer.phase = FER_OFF;
  ferSave();
  logEvent("Ferias: plano desligado");
}

uint8_t ferDayNumber() {  // dia atual da fase (1..)
  uint32_t now = ferNow();
  uint32_t start = fer.phase == FER_LEARNING ? fer.learnStart : fer.autoStart;
  if (!now || !start || now < start) return 0;
  return (now - start) / 86400UL + 1;
}

// Quantas regas já foram registradas no aprendizado atual
void ferCountSamples(uint8_t *cnt) {
  memset(cnt, 0, NUM_POTS);
  if (!fsOk || !LittleFS.exists(FERIAS_SAMPLES_FILE)) return;
  File f = LittleFS.open(FERIAS_SAMPLES_FILE, "r");
  f.readStringUntil('\n');
  while (f.available()) {
    String line = f.readStringUntil('\n');
    int a = line.indexOf(';'), b = line.indexOf(';', a + 1), c = line.indexOf(';', b + 1);
    if (a < 0 || b < 0 || c < 0) continue;
    uint32_t ep = strtoul(line.substring(a + 1, b).c_str(), nullptr, 10);
    int pot = line.substring(b + 1, c).toInt() - 1;
    if (pot >= 0 && pot < NUM_POTS && (!ep || ep >= fer.learnStart) && cnt[pot] < 255) cnt[pot]++;
  }
  f.close();
}

String ferStatusText() {
  String t = F("🏝 Plano de férias: ");
  t += FER_PHASE_NAMES[fer.phase];
  if (fer.phase == FER_LEARNING) {
    t += F(" – dia "); t += ferDayNumber(); t += F(" de "); t += fer.learnDays;
    uint8_t cnt[NUM_POTS];
    ferCountSamples(cnt);
    t += F("\nRegas registradas:");
    for (uint8_t i = 0; i < NUM_POTS; i++) {
      t += F("\n  "); t += cfg.pots[i].name; t += F(": "); t += cnt[i];
      if (ferSess[i].open) { t += F(" + 1 em andamento ("); t += ferSess[i].ml; t += F(" mL)"); }
    }
  } else if (fer.phase == FER_AUTO) {
    t += F(" – dia "); t += ferDayNumber(); t += F(" de "); t += fer.autoDays;
  }
  if (fer.minHours) {
    t += F("\n⏱ Intervalo mínimo entre regas: "); t += fer.minHours; t += F(" h");
    for (uint8_t i = 0; i < NUM_POTS; i++) {
      uint16_t h = hoursUntilRega(i);
      if (h) { t += F("\n   "); t += cfg.pots[i].name; t += F(": próxima rega liberada em ~"); t += h; t += F(" h"); }
    }
  }
  if (climaFresh()) {
    t += F("\n🌤 Clima: ET0 "); t += String(fer.et0, 1); t += F(" mm/dia, máx ");
    t += String(fer.tmax, 0); t += F("°C, chuva "); t += String(fer.rain, 1); t += F(" mm");
    if (fer.phase >= FER_AUTO) { t += F(" → água x"); t += String(climateFactor(), 2); }
  }
  return t;
}

String ferPlanText() {
  String t = F("🧠 Plano atual:");
  bool any = false;
  for (uint8_t i = 0; i < NUM_POTS; i++) {
    const FerPlanPot &p = fer.plan[i];
    if (!p.valid) continue;
    any = true;
    t += F("\n\n"); t += cfg.pots[i].name; t += F(" ("); t += p.samples; t += F(" regas)");
    t += F("\n   regar abaixo de "); t += p.dry; t += F("% · meta "); t += p.target; t += '%';
    t += F("\n   pulso "); t += p.pulseMl; t += F(" mL · até "); t += maxPulsesEff(i);
    t += F(" pulsos/dia hoje (base "); t += p.maxPulses; t += F(") · média "); t += p.dailyMl; t += F(" mL/dia");
  }
  if (!any) t += F("\nainda não calculado. Durante o aprendizado, /plano prever mostra uma prévia.");
  return t;
}

// Prévia: calcula sem aplicar (não muda o plano salvo)
String ferPreviewText() {
  FerPlanPot saved[NUM_POTS];
  memcpy(saved, fer.plan, sizeof(saved));
  String t = ferComputePlan();
  memcpy(fer.plan, saved, sizeof(saved));
  t.replace(F("Padrão aprendido"), F("Prévia do padrão (ainda não aplicado)"));
  return t;
}

// Chamado a cada leitura dos sensores (30 s)
void ferOnReading() {
  static uint32_t lastShift = 0;
  uint32_t nowMs = millis();
  if (lastShift == 0 || nowMs - lastShift >= 600000UL) {  // a cada 10 min
    lastShift = nowMs;
    for (uint8_t i = 0; i < NUM_POTS; i++) {
      ferPctOld[i] = ferPctMid[i];
      ferPctMid[i] = pots[i].sensorOk ? pots[i].percent : -1;
    }
  }
  // fecha sessões: mede a umidade "depois"
  for (uint8_t i = 0; i < NUM_POTS; i++)
    if (ferSess[i].open && activePump != i && nowMs - ferSess[i].lastMs >= (uint32_t)FERIAS_AFTER_MIN * 60000UL)
      ferCloseSession(i);

  uint32_t now = ferNow();
  if (!now) return;
  if (fer.phase == FER_LEARNING && now >= fer.learnStart + (uint32_t)fer.learnDays * 86400UL) {
    bool pending = false;
    for (uint8_t i = 0; i < NUM_POTS; i++) if (ferSess[i].open) pending = true;
    if (pending) return;  // espera a última amostra fechar
    tgAlert(ferStartAuto(0));
  } else if (fer.phase == FER_AUTO && now >= fer.autoStart + (uint32_t)fer.autoDays * 86400UL) {
    fer.phase = FER_DONE;
    ferSave();
    logEvent("Ferias: %u dias concluidos, continua regando", fer.autoDays);
    tgAlert(String(F("🏁 ")) + fer.autoDays +
            F(" dias de rega autônoma concluídos. A rega CONTINUA com o mesmo padrão até você mudar."));
  }
}

// No aprendizado a leitura vai para o Telegram só 3 vezes ao dia (READING_REPORT_HOURS);
// a planilha continua gravando de hora em hora.
bool ferQuietHourly() {
  if (fer.phase != FER_LEARNING || !timeValid()) return fer.phase == FER_LEARNING;
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  static const uint8_t hours[] = {READING_REPORT_HOURS};
  for (uint8_t h : hours) if (t.tm_hour == h) return false;
  return true;
}

// ---------------------------------------------------------------------
// Botões físicos
// ---------------------------------------------------------------------
void ferButtonPressed(uint8_t i) {
  static uint8_t pressesToday[NUM_POTS] = {0};
  static int lastYday = -1;
  if (timeValid()) {
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    if (t.tm_yday != lastYday) { lastYday = t.tm_yday; memset(pressesToday, 0, sizeof(pressesToday)); }
  }
  if (activePump == (int8_t)i) {
    stopPump("botao");
    return;
  }
  if (activePump >= 0) {
    logEvent("Botao %u: outra bomba ligada, ignorado", i + 1);
    return;
  }
  if (pressesToday[i] >= 20) {
    logEvent("Botao %u: limite de 20 regas por dia, ignorado", i + 1);
    return;
  }
  nextPumpSource = "botao";
  String err = manualWater(i, BUTTON_MAX_SECONDS);
  if (err.length()) {
    nextPumpSource = "painel";
    logEvent("Botao %u: %s", i + 1, err.c_str());
  } else {
    pressesToday[i]++;
  }
}

bool ferRawPressed(uint8_t i) { return digitalRead(BUTTON_PINS[i]) == LOW; }

void ferButtonsSetup() {
  for (uint8_t i = 0; i < NUM_POTS; i++) {
    if (BUTTON_PINS[i] < 0) continue;
    if (BUTTON_PINS[i] == 16) pinMode(16, INPUT);  // GPIO16 não tem pull-up interno: resistor externo
    else pinMode(BUTTON_PINS[i], INPUT_PULLUP);
    delay(5);
    if (ferRawPressed(i)) {
      // pino em LOW no boot: botão apertado, em curto ou sem o resistor -> desativa por segurança
      logEvent("Botao %u DESATIVADO: pino em LOW ao ligar (falta resistor?)", i + 1);
      continue;
    }
    ferBtn[i].enabled = true;
  }
}

void ferButtonsLoop() {
  uint32_t now = millis();
  for (uint8_t i = 0; i < NUM_POTS; i++) {
    FerButton &b = ferBtn[i];
    if (!b.enabled) continue;
    bool raw = ferRawPressed(i);
    if (raw != b.lastRaw) { b.lastRaw = raw; b.changedMs = now; continue; }
    if (raw != b.stablePressed && now - b.changedMs >= BUTTON_DEBOUNCE_MS) {
      b.stablePressed = raw;
      if (raw) ferButtonPressed(i);
    }
  }
}

// ---------------------------------------------------------------------
// Telegram: botões na conversa
// ---------------------------------------------------------------------
int tgSendKeyboard(const String &chat, const String &text) {
  JsonDocument d;
  d["chat_id"] = chat;
  d["text"] = text;
  JsonArray rows = d["reply_markup"]["inline_keyboard"].to<JsonArray>();
  static const uint8_t secs[3] = {10, 20, 40};
  for (uint8_t i = 0; i < NUM_POTS; i++) {
    JsonArray row = rows.add<JsonArray>();
    for (uint8_t k = 0; k < 3; k++) {
      JsonObject b = row.add<JsonObject>();
      b["text"] = String(F("💧 ")) + (i + 1) + F(" · ") + secs[k] + F(" s");
      b["callback_data"] = String(F("w:")) + (i + 1) + ':' + secs[k];
    }
  }
  JsonArray last = rows.add<JsonArray>();
  JsonObject st = last.add<JsonObject>(); st["text"] = F("⏹ Parar tudo"); st["callback_data"] = F("stop");
  JsonObject s2 = last.add<JsonObject>(); s2["text"] = F("📊 Umidade agora"); s2["callback_data"] = F("now");
  String body;
  serializeJson(d, body);
  return tgCall("sendMessage", body, nullptr);
}

String buttonsLegend() {
  String t = F("🔘 Regar agora (1 = ");
  t += cfg.pots[0].name; t += F(", 2 = "); t += cfg.pots[1].name; t += F(", 3 = "); t += cfg.pots[2].name;
  t += F(").\nCada toque liga a bomba pelo tempo escolhido e vira um dado de aprendizado.");
  return t;
}

void tgAnswerCallback(const String &id, const String &text) {
  JsonDocument d;
  d["callback_query_id"] = id;
  d["text"] = text;
  String body;
  serializeJson(d, body);
  tgCall("answerCallbackQuery", body, nullptr);
}

void ferHandleCallback(const String &chat, const String &id, const String &data) {
  logEvent("Telegram botao: %s", data.c_str());
  if (data == "stop") {
    stopEverything("botao do Telegram");
    tgAnswerCallback(id, F("Bombas desligadas"));
    return;
  }
  if (data == "now") {
    tgAnswerCallback(id, F("Lendo sensores..."));
    readAllSensors();
    tgQueueTo(chat, readingText("Leitura agora"));
    return;
  }
  if (data.startsWith("w:")) {
    int pot = data.substring(2, 3).toInt();
    long sec = data.substring(4).toInt();
    if (pot < 1 || pot > NUM_POTS) { tgAnswerCallback(id, F("Vaso inválido")); return; }
    if (activePump >= 0) { tgAnswerCallback(id, F("❌ Outra bomba está ligada")); return; }
    // responde ANTES de ligar: com a bomba ligada não há comunicação de rede
    tgAnswerCallback(id, String(F("💧 Regando ")) + cfg.pots[pot - 1].name);
    nextPumpSource = "telegram";
    String err = manualWater(pot - 1, sec);
    if (err.length()) {
      nextPumpSource = "painel";
      tgQueueTo(chat, String(F("❌ ")) + err);
      return;
    }
    tgQueueTo(chat, String(F("💧 ")) + cfg.pots[pot - 1].name + F(": ") + sec +
                        F(" s (~") + (uint32_t)((uint64_t)sec * cfg.pots[pot - 1].flowMlPerMin / 60) +
                        F(" mL). Registrado para o aprendizado."));
    return;
  }
  tgAnswerCallback(id, F("?"));
}

// Comandos de texto do plano de férias. Retorna false se não for daqui.
bool ferCommand(const String &chat, const String &cmd, const String &args) {
  if (cmd == "/botoes") {
    tgSendKeyboard(chat, buttonsLegend());
    return true;
  }
  if (cmd == "/plano") {
    String a = args;
    a.toLowerCase();
    tgQueueTo(chat, a.startsWith("prev") ? ferPreviewText() : ferPlanText());
    return true;
  }
  if (cmd == "/intervalo") {
    long h = args.length() ? args.toInt() : -1;
    if (h < 0 || h > 240) {
      tgQueueTo(chat, String(F("⏱ Intervalo mínimo entre regas automáticas: ")) + fer.minHours +
                          F(" h. Para mudar: /intervalo 48 (0 = sem intervalo)."));
      return true;
    }
    fer.minHours = h;
    ferSave();
    tgQueueTo(chat, String(F("✅ Cada vaso só recebe nova rega automática ")) + h +
                        F(" h depois da anterior (manual ou automática)."));
    return true;
  }
  if (cmd != "/ferias") return false;
  String a = args;
  a.toLowerCase();
  int sp = a.indexOf(' ');
  String what = sp < 0 ? a : a.substring(0, sp);
  long n = sp < 0 ? 0 : a.substring(sp + 1).toInt();
  if (n < 0 || n > 60) n = 0;
  if (what == "aprender") {
    String err = ferStartLearning((uint8_t)n);
    if (err.length()) { tgQueueTo(chat, String(F("❌ ")) + err); return true; }
    tgSendKeyboard(chat, String(F("🧠 Aprendizado iniciado por ")) + fer.learnDays +
                             F(" dias. A rega automática fica desligada: regue quando achar que precisa, "
                               "pelos botões físicos, por estes botões ou com /reguei N mL (regador).\n"
                               "Ao final eu calculo o padrão e passo a regar sozinho por ") +
                             fer.autoDays + F(" dias.\n\n") + buttonsLegend());
    return true;
  }
  if (what == "autonomo" || what == "autônomo" || what == "agora") {
    tgQueueTo(chat, ferStartAuto((uint8_t)n));
    return true;
  }
  if (what == "dias") {
    if (n < 1) { tgQueueTo(chat, F("Uso: /ferias dias 20")); return true; }
    fer.autoDays = n;
    ferSave();
    tgQueueTo(chat, String(F("✅ Rega autônoma configurada para ")) + n + F(" dias."));
    return true;
  }
  if (what == "parar") {
    ferStop();
    tgQueueTo(chat, F("⏹ Plano de férias desligado (as configurações de rega atuais continuam valendo)."));
    return true;
  }
  tgQueueTo(chat, ferStatusText() +
                      F("\n\n/ferias aprender [dias] – começa a aprender (padrão 7)\n"
                        "/ferias autonomo [dias] – calcula o padrão agora e liga a rega sozinha (padrão 20)\n"
                        "/ferias dias N – muda a duração da rega autônoma\n"
                        "/ferias parar – desliga o plano\n"
                        "/plano – padrão aplicado · /plano prever – prévia durante o aprendizado\n"
                        "/intervalo N – horas mínimas entre regas de cada vaso (padrão 48)\n"
                        "/botoes – botões para regar cada vaso"));
  return true;
}

// ---------------------------------------------------------------------
// JSON para o painel / serviço companheiro
// ---------------------------------------------------------------------
String ferJson() {
  String j = F("{\"phase\":\"");
  j += FER_PHASE_NAMES[fer.phase];
  j += F("\",\"day\":"); j += ferDayNumber();
  j += F(",\"learnDays\":"); j += fer.learnDays;
  j += F(",\"autoDays\":"); j += fer.autoDays;
  j += F(",\"learnStart\":"); j += fer.learnStart;
  j += F(",\"autoStart\":"); j += fer.autoStart;
  j += F(",\"climaFresh\":"); j += climaFresh() ? F("true") : F("false");
  j += F(",\"et0\":"); j += String(fer.et0, 2);
  j += F(",\"et0Base\":"); j += String(et0Baseline(), 2);
  j += F(",\"factor\":"); j += String(climateFactor(), 2);
  j += F(",\"minHours\":"); j += fer.minHours;
  j += F(",\"nextRegaH\":[");
  for (uint8_t i = 0; i < NUM_POTS; i++) { if (i) j += ','; j += hoursUntilRega(i); }
  j += F("],\"buttons\":[");
  for (uint8_t i = 0; i < NUM_POTS; i++) { if (i) j += ','; j += ferBtn[i].enabled ? F("true") : F("false"); }
  j += F("],\"sessions\":[");
  for (uint8_t i = 0; i < NUM_POTS; i++) { if (i) j += ','; j += ferSess[i].open ? ferSess[i].ml : 0; }
  j += F("]}");
  return j;
}

void setupFerWeb() {
  server.on("/aprendizado.csv", HTTP_GET, []() {
    if (!fsOk || !LittleFS.exists(FERIAS_SAMPLES_FILE)) { server.send(404, F("text/plain"), F("Sem amostras")); return; }
    File f = LittleFS.open(FERIAS_SAMPLES_FILE, "r");
    server.sendHeader(F("Content-Disposition"), F("attachment; filename=aprendizado.csv"));
    server.streamFile(f, F("text/csv"));
    f.close();
  });
  // Serviço companheiro: POST /api/clima?et0=3.8&tmax=31&chuva=0
  server.on("/api/clima", HTTP_POST, []() {
    float et0 = server.arg("et0").toFloat();
    if (et0 < 0 || et0 > 15) { server.send(400, F("text/plain"), F("et0 invalido")); return; }
    ferSetClima(et0, server.arg("tmax").toFloat(), server.arg("chuva").toFloat());
    server.send(200, F("application/json"), ferJson());
  });
  // POST /api/ferias?acao=aprender|autonomo|parar&dias=N
  server.on("/api/ferias", HTTP_POST, []() {
    String acao = server.arg("acao");
    long n = server.arg("dias").toInt();
    if (n < 0 || n > 60) n = 0;
    String out;
    if (acao == "aprender") {
      String err = ferStartLearning((uint8_t)n);
      if (err.length()) { server.send(409, F("text/plain"), err); return; }
      tgAlert(String(F("🧠 Aprendizado iniciado pelo painel (")) + fer.learnDays + F(" dias). Envie /botoes para regar."));
    } else if (acao == "autonomo") {
      tgAlert(ferStartAuto((uint8_t)n));
    } else if (acao == "parar") {
      ferStop();
    } else if (acao == "prever") {
      server.send(200, F("text/plain; charset=utf-8"), ferPreviewText());
      return;
    } else { server.send(400, F("text/plain"), F("acao invalida")); return; }
    server.send(200, F("application/json"), ferJson());
  });
}

void ferSetup() {
  for (uint8_t i = 0; i < NUM_POTS; i++) strlcpy(ferActiveSource[i], "painel", sizeof(ferActiveSource[i]));
  ferLoad();
  ferButtonsSetup();
  if (fer.phase != FER_OFF) logEvent("Ferias: fase %s, dia %u", FER_PHASE_NAMES[fer.phase], ferDayNumber());
}

void ferLoop() { ferButtonsLoop(); }
