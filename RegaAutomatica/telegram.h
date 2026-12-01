// =====================================================================
//  Telegram: alertas, relatório diário e comandos remotos
//  + ping opcional para healthchecks.io (avisa se a placa sumir)
//
//  Incluído no FIM de RegaAutomatica.ino (usa as variáveis de lá).
//
//  Observações:
//  - Toda comunicação HTTPS trava o loop por 1-3 s. Por isso nada de
//    rede é feito enquanto uma bomba está ligada.
//  - O certificado do servidor não é verificado (setInsecure). Isso evita
//    que o bot pare de funcionar quando o Telegram trocar de certificado
//    (você estará viajando), ao custo de não proteger contra alguém
//    interceptando o tráfego dentro da sua própria rede.
// =====================================================================
#pragma once

// definidos em ferias.h (incluído depois deste arquivo)
bool ferCommand(const String &chat, const String &cmd, const String &args);
void ferHandleCallback(const String &chat, const String &id, const String &data);
void tgAnswerCallback(const String &id, const String &text);

#define TG_HOST "api.telegram.org"
#define TG_POLL_INTERVAL_MS 20000UL     // verifica comandos a cada 20 s
#define TG_RETRY_MS 60000UL             // após erro de rede, espera 1 min
#define TG_QUEUE_SIZE 8
#define HEALTHCHECK_INTERVAL_MS 3600000UL  // ping a cada 1 h

struct TgMsg {
  String chat;
  String text;
};
TgMsg tgQueue[TG_QUEUE_SIZE];
uint8_t tgQHead = 0, tgQLen = 0;

BearSSL::WiFiClientSecure tlsClient;
int64_t tgOffset = 0;
bool tgSynced = false;           // já descartou comandos antigos?
uint32_t tgNextAttempt = 0;      // millis() a partir do qual pode tentar rede
uint32_t tgLastPoll = 0;
uint32_t hcLastPing = 0;
time_t tgLastOk = 0;
uint32_t tgLastOkMs = 0;
bool tgHadOk = false;
int tgLastCode = 0;

bool tgEnabled() { return strlen(TELEGRAM_BOT_TOKEN) > 0; }

String i64ToStr(int64_t v) {
  char buf[24];
  char *p = buf + sizeof(buf) - 1;
  *p = 0;
  bool neg = v < 0;
  uint64_t u = neg ? (uint64_t)(-(v + 1)) + 1 : (uint64_t)v;
  do { *--p = '0' + (u % 10); u /= 10; } while (u);
  if (neg) *--p = '-';
  return String(p);
}

String uptimeStr() {
  uint32_t s = millis() / 1000;  // (dá a volta após 49 dias)
  uint32_t d = s / 86400, h = (s % 86400) / 3600, m = (s % 3600) / 60;
  String out;
  if (d) { out += d; out += F(" d "); }
  out += h; out += F(" h "); out += m; out += F(" min");
  return out;
}

String tgStatus() {
  if (!tgEnabled()) return F("Telegram nao configurado");
  if (strlen(TELEGRAM_CHAT_ID) == 0) return F("Telegram: falta TELEGRAM_CHAT_ID");
  if (!tgHadOk) return String(F("Telegram: aguardando conexao")) + (tgLastCode ? String(F(" (erro ")) + tgLastCode + ')' : String());
  String s = F("Telegram OK ha ");
  uint32_t ago = (millis() - tgLastOkMs) / 1000;
  s += ago < 120 ? String(ago) + " s" : String(ago / 60) + " min";
  return s;
}

void tgQueueTo(const String &chat, const String &text) {
  if (!tgEnabled() || chat.length() == 0) return;
  if (tgQLen == TG_QUEUE_SIZE) {  // fila cheia: descarta a mais antiga
    tgQHead = (tgQHead + 1) % TG_QUEUE_SIZE;
    tgQLen--;
  }
  TgMsg &m = tgQueue[(tgQHead + tgQLen) % TG_QUEUE_SIZE];
  m.chat = chat;
  m.text = text;
  tgQLen++;
}

void tgAlert(const String &text) { tgQueueTo(TELEGRAM_CHAT_ID, text); }

// POST JSON para a API do Telegram. Retorna o código HTTP (<0 = erro de rede).
int tgCall(const char *method, const String &body, String *response) {
  HTTPClient http;
  String url = String(F("https://" TG_HOST "/bot")) + TELEGRAM_BOT_TOKEN + '/' + method;
  if (!http.begin(tlsClient, url)) return -100;
  http.setTimeout(8000);
  http.addHeader(F("Content-Type"), F("application/json"));
  int code = http.POST(body);
  if (response && code > 0) *response = http.getString();
  http.end();
  tgLastCode = code;
  if (code == 200) {
    tgHadOk = true;
    tgLastOkMs = millis();
    if (timeValid()) tgLastOk = time(nullptr);
  }
  return code;
}

int tgSendNow(const String &chat, const String &text) {
  JsonDocument d;
  d["chat_id"] = chat;
  d["text"] = text;
  d["disable_web_page_preview"] = true;
  String body;
  serializeJson(d, body);
  return tgCall("sendMessage", body, nullptr);
}

// ---------------------------------------------------------------------
// Textos
// ---------------------------------------------------------------------
const char *stateText(PotState st) {
  switch (st) {
    case IDLE: return "aguardando";
    case WAIT_PUMP: return "na fila da bomba";
    case WATERING: return "REGANDO";
    case SOAKING: return "absorvendo agua";
    case FAULT: return "FALHA";
  }
  return "?";
}

String waterText() {
  if (!waterTracking())
    return F("💧 Contador de água desligado (informe a capacidade do reservatório no painel).");
  String t = F("💧 Reservatório: ~");
  t += litersStr(waterLeftMl());
  t += F(" de ");
  t += cfg.reservoirLiters;
  t += F(" L (");
  t += waterPercent();
  t += F("%)");
  int d = daysLeft();
  if (d >= 0) { t += F(" · dura ~"); t += d; t += F(" dia(s)"); }
  t += F("\nHoje: ");
  t += litersStr(persist.todayMl);
  if (persist.historyCount) {
    t += F(" · média: ");
    t += litersStr(avgDailyMl());
    t += F("/dia");
  }
  if (cfg.useReservoir) t += reservoirOk ? F("\nBoia: tem água") : F("\nBoia: VAZIO");
  return t;
}

String statusText() {
  String t = F("🌱 Rega automática");
  if (timeValid()) { t += F(" – "); t += timeString(time(nullptr)); }
  t += F("\nAutomático: ");
  t += cfg.autoMode ? F("ligado") : F("PAUSADO");
  if (cfg.readMode) t += F("\n📊 MODO LEITURA ligado: sem rega automática, leituras a cada hora");
  if (isQuietTime()) t += F(" (horário sem rega)");
  if (!adsOk) t += F("\n⚠️ ADS1115 não encontrado!");
  t += '\n';
  t += ferStatusText();
  for (uint8_t i = 0; i < NUM_POTS; i++) {
    const PotRuntime &p = pots[i];
    const PotSettings &s = cfg.pots[i];
    t += F("\n\n");
    t += i + 1; t += F(". "); t += s.name; t += F(": ");
    if (p.sensorOk) { t += String(p.percent, 0); t += '%'; }
    else t += F("SENSOR ?");
    t += F(" (rega <"); t += s.dryPercent; t += F("%, meta "); t += s.targetPercent; t += F("%)");
    t += F("\n   "); t += stateText(p.state);
    if (!s.enabled) t += F(" · auto desligado");
    t += F(" · hoje "); t += p.pulsesToday; t += '/'; t += maxPulsesEff(i);
    t += F(" pulsos, "); t += litersStr(p.mlToday);
    t += F("\n   aprendido: ");
    if (persist.learnCount[i]) {
      t += litersStr(learnedAvgMl(i)); t += F("/dia ("); t += persist.learnCount[i]; t += F(" dias)");
      if (!hasLearned(i)) { t += F(", precisa de "); t += LEARN_MIN_DAYS; }
    } else t += F("ainda sem dias completos");
    if (p.mode != MODE_SENSOR) {
      t += F("\n   ⚠️ "); t += modeText(i);
      t += F(" (crédito "); t += (uint32_t)p.creditMl; t += F(" mL)");
    }
    if (p.state == FAULT) { t += F("\n   🛑 "); t += p.fault; }
  }
  t += F("\n\n");
  t += waterText();
  t += F("\n\n📶 Wi-Fi ");
  t += WiFi.RSSI();
  t += F(" dBm · ligado há ");
  t += uptimeStr();
  return t;
}

String helpText() {
  return F(
      "Comandos:\n"
      "/botoes – botões para regar cada vaso (cada toque ensina o sistema)\n"
      "/ferias – plano de férias: aprender 7 dias, regar sozinho 20 dias\n"
      "/ferias aprender – começa o aprendizado · /ferias autonomo – liga já\n"
      "/plano – padrão aprendido (limites e volumes de cada vaso)\n"
      "/intervalo N – horas mínimas entre regas de cada vaso (padrão 48)\n"
      "/leitura on|off – modo leitura (sem rega automática, leituras de hora em hora)\n"
      "/reguei N mL – registra rega feita à mão no vaso N (ex: /reguei 1 500)\n"
      "/agora – leitura dos sensores neste momento\n"
      "/csv – como baixar a planilha de leituras\n"
      "/status – umidade, bombas e água\n"
      "/agua – reservatório e consumo\n"
      "/regar N S – rega o vaso N por S segundos (ex: /regar 1 30)\n"
      "/parar – desliga todas as bombas\n"
      "/pausar – pausa a rega automática\n"
      "/retomar – liga a rega automática\n"
      "/limpar N – limpa a FALHA do vaso N\n"
      "/reabasteci – reservatório cheio\n"
      "/reabasteci L – reservatório com L litros\n"
      "/eventos – últimos eventos\n"
      "/teste N – teste de vazão: liga a bomba N por 10 s\n"
      "/vazao N mL – informa os mL medidos no teste (ex: /vazao 1 250)\n"
      "/aprendizado – média aprendida e últimos dias de cada vaso\n"
      "/esquecer N – apaga o aprendizado do vaso N (troca de planta)\n"
      "/sensor N off – trata o sensor do vaso N como danificado (modo reserva)\n"
      "/sensor N on – volta a usar o sensor do vaso N");
}

String eventsText() {
  String t = F("📋 Últimos eventos:");
  for (uint8_t n = 0; n < eventLen && n < 12; n++) {
    const Event &e = events[(eventHead + EVENT_COUNT - 1 - n) % EVENT_COUNT];
    t += '\n';
    if (e.when) t += timeString(e.when);
    else { t += '+'; t += e.upSec; t += 's'; }
    t += ' ';
    t += e.msg;
  }
  return t;
}

// ---------------------------------------------------------------------
// Comandos recebidos
// ---------------------------------------------------------------------
void tgHandleCommand(const String &chat, String text) {
  text.trim();
  // separa comando e argumentos
  int sp = text.indexOf(' ');
  String cmd = sp < 0 ? text : text.substring(0, sp);
  String args = sp < 0 ? String() : text.substring(sp + 1);
  args.trim();
  int at = cmd.indexOf('@');  // "/status@MeuBot" em grupos
  if (at > 0) cmd = cmd.substring(0, at);
  cmd.toLowerCase();

  int sp2 = args.indexOf(' ');
  long a1 = args.length() ? args.toInt() : -1;
  long a2 = sp2 > 0 ? args.substring(sp2 + 1).toInt() : -1;

  logEvent("Telegram: %s", text.substring(0, 50).c_str());

  if (cmd == "/leitura") {
    String what = args;
    what.toLowerCase();
    if (what != "on" && what != "off") {
      tgQueueTo(chat, String(F("Modo leitura está ")) + (cfg.readMode ? F("LIGADO") : F("desligado")) +
                          F(". Use /leitura on ou /leitura off"));
      return;
    }
    setReadMode(what == "on");  // a confirmação sai como alerta
  } else if (cmd == "/reguei") {
    String err = logHandWater(a1 - 1, a2);
    if (err.length()) { tgQueueTo(chat, String(F("Uso: /reguei N mL (ex: /reguei 1 500). ")) + err); return; }
    const PotRuntime &p = pots[a1 - 1];
    tgQueueTo(chat, String(F("📝 Registrado: ")) + cfg.pots[a1 - 1].name + F(", ") + a2 + F(" mL à mão. Umidade agora: ") +
                        (p.sensorOk ? String(p.percent, 0) + '%' : String(F("sensor ?"))) +
                        F(". As próximas leituras vão mostrar quanto subiu."));
  } else if (cmd == "/agora") {
    readAllSensors();
    tgQueueTo(chat, readingText("Leitura agora"));
  } else if (cmd == "/csv") {
    tgQueueTo(chat, String(F("📄 Planilha com todas as leituras (")) + (logBytes() / 1024) +
                        F(" KB). Baixe no Wi-Fi de casa: http://")
                        + HOSTNAME + F(".local/leituras.csv ou http://") + WiFi.localIP().toString() +
                        F("/leituras.csv"));
  } else if (cmd == "/start" || cmd == "/ajuda" || cmd == "/help") {
    tgQueueTo(chat, helpText());
  } else if (cmd == "/status") {
    tgQueueTo(chat, statusText());
  } else if (cmd == "/agua") {
    String t = waterText();
    if (persist.historyCount) {
      t += F("\n\nÚltimos dias:");
      for (uint8_t d = 0; d < persist.historyCount; d++) {
        t += F("\n-"); t += d + 1; t += F(" d: "); t += litersStr(persist.history[d]);
      }
    }
    tgQueueTo(chat, t);
  } else if (cmd == "/regar") {
    if (a1 < 1 || a1 > NUM_POTS || a2 < 1) {
      tgQueueTo(chat, String(F("Uso: /regar N S  (N = vaso 1 a ")) + NUM_POTS + F(", S = segundos)"));
      return;
    }
    nextPumpSource = "telegram";
    String err = manualWater(a1 - 1, a2);
    if (err.length()) { nextPumpSource = "painel"; tgQueueTo(chat, String(F("❌ ")) + err); }
    else {
      // responde antes: com a bomba ligada nada é enviado
      tgSendNow(chat, String(F("💧 Regando ")) + cfg.pots[a1 - 1].name + F(" por ") + a2 +
                          F(" s. Envie /status depois para ver a umidade."));
    }
  } else if (cmd == "/parar") {
    stopEverything("parada pelo Telegram");
    tgQueueTo(chat, F("⏹ Todas as bombas desligadas."));
  } else if (cmd == "/pausar" || cmd == "/retomar") {
    cfg.autoMode = cmd == "/retomar";
    if (!cfg.autoMode) {
      if (activePump >= 0 && !pots[activePump].manual) stopPump("pausado pelo Telegram");
      for (uint8_t i = 0; i < NUM_POTS; i++)
        if (pots[i].state == WAIT_PUMP || pots[i].state == SOAKING) pots[i].state = IDLE;
    }
    saveSettings();
    tgQueueTo(chat, cfg.autoMode ? F("▶️ Rega automática LIGADA.") : F("⏸ Rega automática PAUSADA."));
  } else if (cmd == "/limpar") {
    if (a1 < 1 || a1 > NUM_POTS) { tgQueueTo(chat, F("Uso: /limpar N")); return; }
    PotRuntime &p = pots[a1 - 1];
    if (p.state == FAULT) { p.state = IDLE; p.fault[0] = 0; }
    tgQueueTo(chat, String(F("✅ Falha limpa: ")) + cfg.pots[a1 - 1].name);
  } else if (cmd == "/reabasteci") {
    if (!waterTracking()) { tgQueueTo(chat, F("Informe antes a capacidade do reservatório no painel.")); return; }
    refillWater(a1 >= 0 ? a1 : -1);
    logEvent("Reservatorio reabastecido (Telegram)");
    tgQueueTo(chat, waterText());
  } else if (cmd == "/teste") {
    if (a1 < 1 || a1 > NUM_POTS) { tgQueueTo(chat, F("Uso: /teste N")); return; }
    nextPumpSource = "teste";
    String err = manualWater(a1 - 1, FLOW_TEST_SECONDS);
    if (err.length()) { nextPumpSource = "painel"; tgQueueTo(chat, String(F("❌ ")) + err); }
    else
      tgSendNow(chat, String(F("🧪 Teste de vazão: ")) + cfg.pots[a1 - 1].name + F(" ligada por ") +
                          FLOW_TEST_SECONDS + F(" s. Meça o volume e envie /vazao ") + a1 + F(" <mL>"));
  } else if (cmd == "/vazao") {
    String err = setFlowFromTest(a1 - 1, a2);
    if (err.length()) { tgQueueTo(chat, String(F("Uso: /vazao N mL (ex: /vazao 1 250). ")) + err); return; }
    const PotSettings &s = cfg.pots[a1 - 1];
    tgQueueTo(chat, String(F("✅ ")) + s.name + F(": vazão ") + s.flowMlPerMin + F(" mL/min. Pulso de ") +
                        s.pulseMl + F(" mL = ") + String(pulseMs(s) / 1000.0f, 1) + F(" s de bomba."));
  } else if (cmd == "/aprendizado") {
    String t = F("🧠 Aprendizado (rega automática pelo sensor, só dias completos):");
    for (uint8_t i = 0; i < NUM_POTS; i++) {
      t += F("\n\n"); t += cfg.pots[i].name; t += F(": ");
      if (!persist.learnCount[i]) { t += F("ainda sem dias completos"); continue; }
      t += F("média "); t += learnedAvgMl(i); t += F(" mL/dia em "); t += persist.learnCount[i]; t += F(" dias");
      if (!hasLearned(i)) { t += F(" (usa a partir de "); t += LEARN_MIN_DAYS; t += F(" dias)"); }
      t += F("\n   ");
      for (uint8_t d = 0; d < persist.learnCount[i]; d++) {
        if (d) t += F(", ");
        t += persist.learnMl[i][d];
      }
      t += F(" mL (mais recente primeiro)");
      t += F("\n   hoje: "); t += pots[i].learnTodayMl; t += F(" mL");
      t += pots[i].learnTodayValid ? F(" (dia válido)") : F(" (não conta: reinício/falha/pausa)");
    }
    tgQueueTo(chat, t);
  } else if (cmd == "/esquecer") {
    if (a1 < 1 || a1 > NUM_POTS) { tgQueueTo(chat, F("Uso: /esquecer N")); return; }
    forgetLearning(a1 - 1);
    updateModes();
    tgQueueTo(chat, String(F("🧠 Aprendizado apagado: ")) + cfg.pots[a1 - 1].name);
  } else if (cmd == "/sensor") {
    String what = sp2 > 0 ? args.substring(sp2 + 1) : String();
    what.trim();
    what.toLowerCase();
    if (a1 < 1 || a1 > NUM_POTS || (what != "on" && what != "off")) {
      tgQueueTo(chat, F("Uso: /sensor N off  ou  /sensor N on"));
      return;
    }
    cfg.pots[a1 - 1].forceBroken = what == "off";
    saveSettings();
    updateModes();
    tgQueueTo(chat, String(cfg.pots[a1 - 1].name) + F(": ") + modeText(a1 - 1));
  } else if (cmd == "/eventos") {
    tgQueueTo(chat, eventsText());
  } else if (ferCommand(chat, cmd, args)) {
    // plano de férias / botões (ferias.h)
  } else {
    tgQueueTo(chat, String(F("Não entendi.\n\n")) + helpText());
  }
}

// Busca mensagens novas. Retorna false em erro de rede.
bool tgPoll() {
  JsonDocument req;
  req["offset"] = tgSynced ? tgOffset : (int64_t)-1;  // -1: só a última (descartar antigas)
  req["timeout"] = 0;
  req["limit"] = 3;
  req["allowed_updates"][0] = "message";
  req["allowed_updates"][1] = "callback_query";  // botões da conversa (/botoes)
  String body, resp;
  serializeJson(req, body);
  int code = tgCall("getUpdates", body, &resp);
  if (code != 200) {
    if (code == 401 || code == 404) logEvent("Telegram: token invalido (HTTP %d)", code);
    return false;
  }

  JsonDocument filter;
  filter["ok"] = true;
  filter["result"][0]["update_id"] = true;
  filter["result"][0]["message"]["text"] = true;
  filter["result"][0]["message"]["chat"]["id"] = true;
  filter["result"][0]["callback_query"]["id"] = true;
  filter["result"][0]["callback_query"]["data"] = true;
  filter["result"][0]["callback_query"]["message"]["chat"]["id"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, resp, DeserializationOption::Filter(filter))) return true;
  resp = String();  // libera memória

  for (JsonObject u : doc["result"].as<JsonArray>()) {
    int64_t id = u["update_id"].as<int64_t>();
    if (id >= tgOffset) tgOffset = id + 1;
    if (!tgSynced) continue;  // comandos enviados antes do boot são ignorados
    if (!u["callback_query"].isNull()) {
      JsonObject cq = u["callback_query"];
      String cchat = i64ToStr(cq["message"]["chat"]["id"].as<int64_t>());
      String cid = cq["id"] | "";
      if (cchat != TELEGRAM_CHAT_ID) { tgAnswerCallback(cid, F("Não autorizado")); continue; }
      ferHandleCallback(cchat, cid, String(cq["data"] | ""));
      continue;
    }
    const char *text = u["message"]["text"] | "";
    String chat = i64ToStr(u["message"]["chat"]["id"].as<int64_t>());
    if (!*text) continue;
    if (chat != TELEGRAM_CHAT_ID) {
      logEvent("Telegram: mensagem de chat nao autorizado %s", chat.c_str());
      tgQueueTo(chat, String(F("Não autorizado. Seu chat_id é ")) + chat +
                          F("\nColoque-o em TELEGRAM_CHAT_ID no secrets.h e grave de novo."));
      continue;
    }
    tgHandleCommand(chat, String(text));
  }
  tgSynced = true;
  return true;
}

void healthcheckPing() {
  HTTPClient http;
  String url = HEALTHCHECK_URL;
  WiFiClient plain;
  bool ok = url.startsWith("https") ? http.begin(tlsClient, url) : http.begin(plain, url);
  if (!ok) return;
  http.setTimeout(8000);
  int code = http.GET();
  http.end();
  if (code != 200) logEvent("Healthcheck: HTTP %d", code);
}

void checkDailyReport() {
  static int lastReportYday = -1;
  if (cfg.reportHour >= 24 || !timeValid()) return;
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  if (t.tm_hour != cfg.reportHour || t.tm_yday == lastReportYday) return;
  lastReportYday = t.tm_yday;
  String r = F("☀️ Relatório diário\n\n");
  r += statusText();
  if (persist.historyCount) { r += F("\nOntem: "); r += litersStr(persist.history[0]); }
  tgAlert(r);
}

// ---------------------------------------------------------------------
// setup / loop
// ---------------------------------------------------------------------
void netSetup() {
  tlsClient.setInsecure();
  tlsClient.setTimeout(8000);
  if (tgEnabled() && WiFi.status() == WL_CONNECTED) {
    // Economiza ~14 KB de RAM se o servidor aceitar fragmentos menores
    if (BearSSL::WiFiClientSecure::probeMaxFragmentLength(TG_HOST, 443, 1024))
      tlsClient.setBufferSizes(1024, 1024);
  }
  String reason = ESP.getResetReason();
  tgAlert(String(F("🔄 Rega automática iniciada (motivo: ")) + reason +
          F(").\nSe não foi você, provavelmente faltou energia.\nEnvie /ajuda para ver os comandos."));
}

void netLoop() {
  checkDailyReport();
  if (WiFi.status() != WL_CONNECTED) return;
  if (activePump >= 0) return;                 // nunca trava o loop com bomba ligada
  if ((int32_t)(millis() - tgNextAttempt) < 0) return;

  if (tgEnabled()) {
    if (tgQLen > 0) {  // uma mensagem por volta do loop
      TgMsg &m = tgQueue[tgQHead];
      int code = tgSendNow(m.chat, m.text);
      if (code == 200 || (code >= 400 && code < 500 && code != 429)) {
        // enviada, ou erro permanente (ex: chat inválido): sai da fila
        m.chat = String(); m.text = String();
        tgQHead = (tgQHead + 1) % TG_QUEUE_SIZE;
        tgQLen--;
      } else {
        tgNextAttempt = millis() + TG_RETRY_MS;
      }
      return;
    }
    if (millis() - tgLastPoll >= TG_POLL_INTERVAL_MS) {
      tgLastPoll = millis();
      if (!tgPoll()) tgNextAttempt = millis() + TG_RETRY_MS;
      return;
    }
  }

  if (strlen(HEALTHCHECK_URL) && (hcLastPing == 0 || millis() - hcLastPing >= HEALTHCHECK_INTERVAL_MS)) {
    hcLastPing = millis();
    if (hcLastPing == 0) hcLastPing = 1;
    healthcheckPing();
  }
}
