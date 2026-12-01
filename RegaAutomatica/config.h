// =====================================================================
//  Configuração de hardware - Rega Automática (WeMos D1 R1 / ESP8266)
// =====================================================================
#pragma once

#define NUM_POTS 3

// ---------------------------------------------------------------------
// Relés (placa HL-58S, 8 canais). Usamos IN1, IN2 e IN3.
// GPIOs escolhidos por serem "seguros" no boot do ESP8266
// (não interferem na inicialização e não ficam piscando no reset).
//
//   Vaso 1 -> GPIO13 -> pino serigrafado "D11/MOSI/D7"
//   Vaso 2 -> GPIO12 -> pino serigrafado "D12/MISO/D6"
//   Vaso 3 -> GPIO14 -> pino serigrafado "D13/SCK/D5"
// ---------------------------------------------------------------------
static const uint8_t RELAY_PINS[NUM_POTS] = {13, 12, 14};

// A placa HL-58S liga o relé quando a entrada vai para LOW.
#define RELAY_ACTIVE_LOW 1

// ---------------------------------------------------------------------
// Sensores de umidade -> conversor ADS1115 (I2C), porque o ESP8266
// tem apenas UMA entrada analógica (A0).
//
//   SDA -> GPIO4 -> pino "D14/SDA/D4"
//   SCL -> GPIO5 -> pino "D15/SCL/D3"
//
//   Vaso 1 -> ADS A0, Vaso 2 -> ADS A1, Vaso 3 -> ADS A2
//   ADS A3 -> boia do reservatório (opcional)
// ---------------------------------------------------------------------
#define I2C_SDA 4
#define I2C_SCL 5
#define ADS_ADDRESS 0x48   // pino ADDR do ADS1115 ligado ao GND
static const uint8_t SENSOR_CHANNELS[NUM_POTS] = {0, 1, 2};
#define RESERVOIR_CHANNEL 3

// Abaixo deste valor (em contagens do ADS, 1 contagem = 0,125 mV) a
// boia é considerada FECHADA = tem água. Boia aberta / fio solto = vazio.
#define RESERVOIR_OK_BELOW_RAW 8000   // ~1,0 V

// Pino que alimenta os sensores só durante a leitura (reduz corrosão de
// sensores resistivos). -1 = sensores alimentados direto no 3,3 V
// (recomendado para sensores CAPACITIVOS).
#define SENSOR_POWER_PIN -1
#define SENSOR_POWER_SETTLE_MS 300

// Papéis dos vasos para o modo reserva (sensor danificado)
#define BIG_POT_A 0          // Jardineira 1
#define BIG_POT_B 1          // Jardineira 2
#define SMALL_POT 2          // Vaso redondo
#define SMALL_TO_BIG_RATIO 3 // jardineira = 3x o vaso pequeno

// Aprendizado: média de água por dia de cada vaso, usada se o sensor falhar
#define LEARN_DAYS 14        // guarda os últimos N dias "limpos"
#define LEARN_MIN_DAYS 3     // precisa de pelo menos N dias para usar a média

// Registro de leituras (arquivo CSV na memória flash da placa)
#define LOG_FILE "/leituras.csv"
#define LOG_OLD_FILE "/leituras-antigas.csv"
#define LOG_MAX_BYTES 300000UL  // ao passar disso, o arquivo vira "antigas" (≈ 6 meses de leituras)

// ---------------------------------------------------------------------
// Botões físicos: 1 botão por bomba (liga/desliga a bomba daquele vaso)
// Aperte uma vez para ligar, aperte de novo para desligar. Se esquecer,
// a bomba desliga sozinha em MAX_PUMP_SECONDS. Cada uso do botão vira um
// dado de aprendizado (quantos mL você deu e a umidade antes/depois).
//
//   Botão 1 (Jardineira 1) -> GPIO16 -> pino "D2"  (+ resistor 10 kΩ para 3,3 V)
//   Botão 2 (Jardineira 2) -> GPIO0  -> pino "D8"  (já tem pull-up na placa)
//   Botão 3 (Vaso redondo) -> GPIO2  -> pino "D9"  (já tem pull-up na placa)
//   O outro terminal de cada botão vai no GND.
//
// ATENÇÃO: GPIO0 e GPIO2 decidem o modo de boot. Não segure os botões 2 e 3
// enquanto liga a placa (ela entraria em modo de gravação).
// Use -1 para um vaso sem botão.
// ---------------------------------------------------------------------
static const int8_t BUTTON_PINS[NUM_POTS] = {16, 0, 2};
#define BUTTON_DEBOUNCE_MS 50
#define BUTTON_MAX_SECONDS 90             // limite de uma rega pelo botão

// ---------------------------------------------------------------------
// Plano de férias: aprende com as regas manuais e depois rega sozinho
// ---------------------------------------------------------------------
#define FERIAS_LEARN_DAYS 7               // dias de aprendizado (padrão)
#define FERIAS_AUTO_DAYS 20               // dias de rega autônoma (padrão)
#define FERIAS_SESSION_GAP_MIN 10         // regas no mesmo vaso com menos de 10 min = uma rega só
#define FERIAS_AFTER_MIN 60               // mede a umidade "depois" 60 min após a última rega
#define FERIAS_MIN_SAMPLES 2              // regas mínimas por vaso para calcular o plano
#define FERIAS_FILE "/ferias.json"
#define FERIAS_SAMPLES_FILE "/aprendizado.csv"
#define MIN_HOURS_BETWEEN_WATERINGS 48  // depois de uma rega, o vaso só é regado de novo após 48 h
                                          // (mude pelo Telegram: /intervalo 48). 0 = sem intervalo
#define READING_REPORT_HOURS 8, 14, 20     // no aprendizado: leitura no Telegram 3x ao dia
#define WATERING_WINDOW_MIN 180           // pulsos dentro de 3 h do início contam como a MESMA rega
#define CLIMA_MAX_AGE_H 36                // dado de clima mais velho que isso é ignorado
#define CLIMA_FACTOR_MIN 0.6f             // limites do ajuste pelo clima
#define CLIMA_FACTOR_MAX 1.6f

// ---------------------------------------------------------------------
// Leitura
// ---------------------------------------------------------------------
#define SENSOR_READ_INTERVAL_MS 30000UL   // lê os sensores a cada 30 s
#define SENSOR_SAMPLES 8                  // média de N amostras
#define SENSOR_RAW_MIN 100                // abaixo disso: sensor em curto/solto
#define SENSOR_RAW_MAX 26000              // acima disso (~3,25 V): sensor solto
#define MIN_CALIBRATION_SPAN 500          // seco e molhado precisam diferir

// ---------------------------------------------------------------------
// Segurança
// ---------------------------------------------------------------------
#define MAX_PUMP_SECONDS 120              // nenhuma bomba liga mais que isso
#define FLOW_TEST_SECONDS 10              // duração do teste de vazão
#define MAX_PULSES_WITHOUT_RESPONSE 3     // após N pulsos sem a umidade subir...
#define MIN_RISE_PERCENT 2                // ...pelo menos isso, entra em FALHA

// ---------------------------------------------------------------------
// Rede / relógio
// ---------------------------------------------------------------------
#define HOSTNAME "rega"                   // http://rega.local
#define AP_SSID "RegaAutomatica"          // rede própria se o Wi-Fi falhar
#define AP_PASSWORD "rega12345"           // mínimo 8 caracteres
#define WIFI_CONNECT_TIMEOUT_MS 20000UL
#define TZ_INFO "<-03>3"                  // horário de Brasília (sem horário de verão)
#define NTP_SERVER1 "a.st1.ntp.br"
#define NTP_SERVER2 "pool.ntp.org"
