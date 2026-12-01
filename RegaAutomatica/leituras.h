// =====================================================================
//  Modo leitura + registro de leituras (CSV)
//
//  - A cada hora cheia grava uma linha em /leituras.csv (sempre, em
//    qualquer modo) com a umidade e a leitura bruta de cada vaso.
//  - Regas (automáticas, manuais pela bomba e "a mão" informadas com
//    /reguei) também viram linhas no CSV.
//  - No MODO LEITURA: nenhuma rega automática e a leitura de cada hora
//    vai para o Telegram. Serve para conhecer o consumo real das plantas
//    regando à mão antes de deixar o sistema autônomo.
//
//  Incluído no FIM de RegaAutomatica.ino (usa as variáveis de lá).
// =====================================================================
#pragma once

bool fsOk = false;

int roundInt(float x) { return (int)(x >= 0 ? x + 0.5f : x - 0.5f); }
float lastHourPct[NUM_POTS] = {-1, -1, -1};

String stampNow() {
  if (timeValid()) {
    char buf[20];
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", &t);
    return String(buf);
  }
  return String(F("+")) + (millis() / 1000) + F("s");
}

uint32_t logBytes() {
  if (!fsOk) return 0;
  File f = LittleFS.open(LOG_FILE, "r");
  if (!f) return 0;
  uint32_t n = f.size();
  f.close();
  return n;
}

void logWriteHeader() {
  File f = LittleFS.open(LOG_FILE, "w");
  if (!f) return;
  // separador ";" abre direto no Excel / Google Planilhas em português
  f.print(F("data_hora;tipo"));
  for (uint8_t i = 0; i < NUM_POTS; i++) {
    f.print(F(";vaso")); f.print(i + 1); f.print(F("_umidade_%"));
    f.print(F(";vaso")); f.print(i + 1); f.print(F("_bruto"));
  }
  f.print(F(";observacao\n"));
  f.close();
}

void logInit() {
  fsOk = LittleFS.begin();
  if (!fsOk) {
    logEvent("Memoria de arquivos (LittleFS) indisponivel - leituras nao serao gravadas");
    return;
  }
  if (!LittleFS.exists(LOG_FILE)) logWriteHeader();
}

// Grava uma linha: data/hora, tipo, umidade e bruto de cada vaso, observação
void logRow(const char *type, const String &obs) {
  if (!fsOk) return;
  if (logBytes() > LOG_MAX_BYTES) {  // arquivo grande: guarda como "antigas" e começa outro
    LittleFS.remove(LOG_OLD_FILE);
    LittleFS.rename(LOG_FILE, LOG_OLD_FILE);
    logWriteHeader();
  }
  File f = LittleFS.open(LOG_FILE, "a");
  if (!f) return;
  String line = stampNow();
  line += ';';
  line += type;
  for (uint8_t i = 0; i < NUM_POTS; i++) {
    line += ';';
    if (pots[i].sensorOk) line += roundInt(pots[i].percent);
    line += ';';
    line += pots[i].raw;
  }
  line += ';';
  String o = obs;
  o.replace(";", ",");
  line += o;
  line += '\n';
  f.print(line);
  f.close();
}

// Texto da leitura para o Telegram, com a variação desde a última leitura
String readingText(const char *title) {
  String t = F("📊 ");
  t += title;
  if (timeValid()) { t += F(" – "); t += timeString(time(nullptr)).substring(0, 11); }
  for (uint8_t i = 0; i < NUM_POTS; i++) {
    const PotRuntime &p = pots[i];
    t += '\n';
    t += cfg.pots[i].name;
    t += F(": ");
    if (!p.sensorOk) { t += F("SENSOR ? (bruto "); t += p.raw; t += ')'; continue; }
    t += String(p.percent, 0);
    t += F("% (bruto ");
    t += p.raw;
    t += ')';
    if (lastHourPct[i] >= 0) {
      int d = roundInt(p.percent - lastHourPct[i]);
      if (d > 0) { t += F("  ▲"); t += d; }
      else if (d < 0) { t += F("  ▼"); t += -d; }
      else t += F("  =");
    }
  }
  return t;
}

void setReadMode(bool on) {
  cfg.readMode = on;
  if (on) {
    if (activePump >= 0 && !pots[activePump].manual) stopPump("modo leitura ligado");
    for (uint8_t i = 0; i < NUM_POTS; i++)
      if (pots[i].state == WAIT_PUMP || pots[i].state == SOAKING) pots[i].state = IDLE;
  }
  saveSettings();
  logEvent("Modo leitura %s", on ? "LIGADO" : "DESLIGADO");
  logRow(on ? "modo_leitura_ligado" : "modo_leitura_desligado", String());
  if (on) {
    tgAlert(readingText("Modo leitura LIGADO: sem rega automática. Leituras a cada hora"));
    tgAlert(F("Quando regar à mão, envie /reguei N mL (ex: /reguei 1 500). "
              "Isso registra quanto a umidade sobe por mL."));
  } else {
    tgAlert(F("▶️ Modo leitura DESLIGADO: rega automática de volta (se o automático estiver ligado)."));
  }
}

// Registro de rega feita à mão (não passa pela bomba nem pelo contador de água)
String logHandWater(int i, long ml) {
  if (i < 0 || i >= NUM_POTS) return F("Vaso invalido");
  if (ml < 1 || ml > 20000) return F("Volume deve ser entre 1 e 20000 mL");
  readSensor(i, true);
  String obs = String(F("vaso ")) + (i + 1) + F(": ") + ml + F(" mL a mao");
  logRow("rega_a_mao", obs);
  logEvent("%s: rega a mao registrada, %ld mL", cfg.pots[i].name, ml);
  ferOnHandWater(i, ml);
  return String();
}

// Chamado a cada leitura dos sensores (30 s): age na virada de cada hora
void hourlyTick() {
  static int lastKey = -1;
  static uint32_t lastMs = 0;
  bool due = false;
  if (timeValid()) {
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    int key = t.tm_yday * 24 + t.tm_hour;
    if (lastKey < 0) lastKey = key;          // primeira vez: espera a próxima hora cheia
    else if (key != lastKey) { lastKey = key; due = true; }
  } else if (millis() - lastMs >= 3600000UL) {
    due = true;                              // sem relógio: a cada 60 min de funcionamento
  }
  if (!due) return;
  lastMs = millis();
  logRow("leitura", String());
  if (cfg.readMode && !ferQuietHourly()) tgAlert(readingText("Leitura"));
  for (uint8_t i = 0; i < NUM_POTS; i++) lastHourPct[i] = pots[i].sensorOk ? pots[i].percent : -1;
}

// ---------------------------------------------------------------------
// Web: download do CSV, apagar, registrar rega à mão
// ---------------------------------------------------------------------
void setupLogWeb() {
  server.on("/leituras.csv", HTTP_GET, []() {
    if (!fsOk || !LittleFS.exists(LOG_FILE)) { server.send(404, F("text/plain"), F("Sem leituras")); return; }
    File f = LittleFS.open(LOG_FILE, "r");
    server.sendHeader(F("Content-Disposition"), F("attachment; filename=leituras.csv"));
    server.streamFile(f, F("text/csv"));
    f.close();
  });
  server.on("/leituras-antigas.csv", HTTP_GET, []() {
    if (!fsOk || !LittleFS.exists(LOG_OLD_FILE)) { server.send(404, F("text/plain"), F("Sem leituras antigas")); return; }
    File f = LittleFS.open(LOG_OLD_FILE, "r");
    server.sendHeader(F("Content-Disposition"), F("attachment; filename=leituras-antigas.csv"));
    server.streamFile(f, F("text/csv"));
    f.close();
  });
  server.on("/api/clearlog", HTTP_POST, []() {
    if (fsOk) { LittleFS.remove(LOG_OLD_FILE); logWriteHeader(); }
    logEvent("Leituras apagadas");
    server.send(200, F("text/plain"), F("OK"));
  });
  server.on("/api/handwater", HTTP_POST, []() {
    String err = logHandWater(server.arg("pot").toInt(), server.arg("ml").toInt());
    if (err.length()) server.send(400, F("text/plain"), err);
    else server.send(200, F("text/plain"), F("OK"));
  });
  server.on("/api/readmode", HTTP_POST, []() {
    setReadMode(server.arg("on") == "1");
    server.send(200, F("text/plain"), F("OK"));
  });
}
