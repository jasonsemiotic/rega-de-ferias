# 🌱 Rega de férias: irrigação inteligente que aprende com você

**ESP8266 · sensores capacitivos · Telegram · Raspberry Pi · visão computacional**

<p align="center">
  <img src="docs/plantas.jpg" alt="Duas floreiras com marantas e ficus elastica e um vaso de barro com ficus lyrata, num canto do apartamento" width="420">
</p>

## O problema

Vinte dias de férias, um apartamento no Bom Retiro, em São Paulo, e oito plantas grandes num canto que pega sol de fim de tarde:
duas floreiras de 80 cm com marantas-charuto e ficus elastica, e um vaso de barro com ficus lyrata.
Nenhum vizinho para regar, e plantas que já estão acostumadas a um ritmo próprio: **regar demais mata tanto quanto regar de menos**.

Timers comuns regam por relógio, sem olhar a terra. Eu queria algo que **regasse do jeito que eu rego**,
reagisse ao clima de verdade e me avisasse no celular se alguma coisa desse errado.

## A solução

1. **Uma semana aprendendo.** Eu rego quando acho que precisa, apertando o botão físico de cada vaso (ou o botão no Telegram).
   A placa grava, a cada rega, quanta água foi, a umidade da terra antes e depois, a hora e o clima do dia.
2. **Vinte dias sozinho.** Ao fim dos 7 dias, a placa calcula o padrão de cada vaso
   (em que umidade regar, até onde, quanto por vez, quanto por dia) e passa a regar sozinha,
   ajustando a quantidade pela evapotranspiração (ET0) prevista para a região.
3. **Olhos à distância.** Uma Raspberry Pi grava vídeo de cada rega pela câmera Wi‑Fi e tira fotos 3 vezes ao dia
   (9 h, 13 h e 17 h) para medir a saúde das folhas. Se o verde cair ou o amarelo/marrom subir, chega um alerta com a foto no Telegram.
   As fotos e um registro com a umidade de cada vaso vão para o Google Drive, para eu acompanhar (e pedir uma análise ao Claude) de longe.

Uma regra de segurança acima de tudo: **no mínimo 48 h entre regas de cada vaso**, porque as plantas estão acostumadas assim.
E a rega não depende de Wi‑Fi, nuvem nem do computador: se tudo cair, a placa continua cuidando dos vasos.

## Arquitetura

```mermaid
flowchart LR
    subgraph Vasos
        S1[Sensor capacitivo 1] --> ADS
        S2[Sensor capacitivo 2] --> ADS
        S3[Sensor capacitivo 3] --> ADS
        B[Botões físicos<br/>1 por bomba]
    end
    ADS[ADS1115<br/>ADC 16 bits I2C] --> ESP
    B --> ESP
    ESP[WeMos D1 R1<br/>ESP8266] --> R[Relés] --> P[3 bombas 12 V]
    ESP <-->|comandos, alertas,<br/>relatório diário| TG[Bot Telegram]
    ESP <-->|painel web + API HTTP<br/>rede local| PI
    subgraph Raspberry Pi
        PI[Serviço Python]
        PI --> CL[Clima Open-Meteo<br/>ET0, VPD, chuva, radiação]
        PI --> CAM[Câmera RTSP<br/>vídeo das regas, fotos 3x ao dia]
        PI --> SA[Análise de cor das folhas<br/>+ avaliação opcional por IA]
    end
    PI -->|fotos e alertas| TG
    PI -->|fotos + registro.csv<br/>via rclone| GD[Google Drive]
```

| Camada | O que faz |
|---|---|
| **Firmware (C++/Arduino, ESP8266)** | lê 3 sensores pelo ADS1115, controla 3 bombas (uma de cada vez), aprende com as regas manuais, rega sozinho com intervalo mínimo, guarda tudo em CSV na flash, serve um painel web e responde a um bot no Telegram |
| **Serviço companheiro (Python, Raspberry Pi)** | busca a previsão do tempo e envia a ET0 para a placa, grava vídeo de cada rega, tira fotos 3x ao dia e mede a área verde e amarela/marrom de cada vaso, manda alertas com foto e copia fotos e registro para o Google Drive |
| **Telegram** | comandos (`/status`, `/botoes`, `/reguei`, `/ferias`, `/intervalo`…), botões para regar cada vaso, relatório diário e alertas |

## Destaques de engenharia

- **Aprendizado por demonstração.** Em vez de configurar limites à mão, o sistema observa as regas manuais de uma semana
  e deriva o padrão de cada vaso. O mesmo cálculo existe no firmware e em Python, coberto por testes.
- **Clima de verdade.** A quantidade diária é corrigida pela ET0 da Open-Meteo: dia quente e seco pede mais água, dia de chuva pede menos.
  O histórico e o registro de cada foto guardam o clima completo do bairro: temperatura, umidade do ar, ponto de orvalho, chuva,
  nuvens, vento, radiação solar, UV e déficit de pressão de vapor (VPD), além dos totais do dia, para cruzar com a aparência das folhas.
- **Falhas previstas.** Modo reserva se um sensor quebrar (segue o vaso vizinho ou a média aprendida), alerta se a umidade não subir
  depois de uma rega (reservatório vazio ou mangueira solta), contador de litros do reservatório, limite de tempo por bomba,
  watchdog externo pelo healthchecks.io e rede Wi‑Fi própria se o roteador cair.
- **Saúde das plantas pela câmera.** Balanço de branco automático (o sol de fim de tarde deixa tudo laranja), região de cada vaso na imagem,
  referência construída na semana de aprendizado e confirmação em dois dias seguidos para não gerar alarme falso por mudança de luz.
- **Dados prontos para análise.** Cada foto já leva no nome a data, a hora, a umidade de cada vaso, a fase e o clima,
  e vira uma linha no `registro.csv` (umidade, água do dia, próxima rega, área verde/amarela). Tudo sobe para o Google Drive
  pelo rclone, cuja credencial fica fora do repositório; sem internet, as fotos esperam na Raspberry e sobem depois.
- **Respeito ao ritmo das plantas.** Intervalo mínimo configurável entre regas de cada vaso (`/intervalo`, padrão 48 h).
- **Hardware barato e acessível.** Placa de R$ 30, ADC de R$ 20, sensores capacitivos (os resistivos corroem em semanas) e bombas 12 V comuns.

## Ligações

O ESP8266 tem só uma entrada analógica, por isso os três sensores passam por um ADS1115.

![Diagrama de ligações](docs/diagrama-ligacoes.png)

([versão em SVG](docs/diagrama-ligacoes.svg) · gerado por [`docs/tools/gerar_diagrama.py`](docs/tools/gerar_diagrama.py))

## Painel web

![Painel web da placa](docs/painel.png)

## Como rodar

**Firmware**

```bash
cp RegaAutomatica/secrets.example.h RegaAutomatica/secrets.h   # Wi-Fi e Telegram (fica fora do git)
pio run -t upload                                              # ou abra RegaAutomatica.ino na Arduino IDE
```

**Serviço companheiro**

```bash
cd servidor
python3 -m venv .venv && . .venv/bin/activate
pip install -r requirements.txt
cp config.example.yaml config.yaml        # IP da placa, latitude/longitude, câmera (fica fora do git)
rclone config                             # opcional: remoto "gdrive" para enviar as fotos ao Google Drive
python -m pytest                          # testes
python -m rega.principal
```

O passo a passo completo, com lista de materiais, montagem, calibração, comandos do Telegram e checklist antes de viajar,
está no **[guia completo](docs/guia-completo.md)**.

## Estrutura

```
RegaAutomatica/   firmware do ESP8266 (rega, aprendizado, Telegram, painel web)
servidor/         serviço Python para Raspberry Pi (clima, câmera, saúde das plantas, Google Drive) + testes
docs/             guia completo, diagrama de ligações, imagens
```

---

## English summary

**Vacation plant watering that learns from you.** I needed to keep eight large indoor plants alive during a 20‑day trip,
without overwatering plants used to a specific rhythm. An ESP8266 reads three capacitive soil sensors through an ADS1115
and drives three 12 V pumps. For one week it **learns from my manual watering** (physical buttons or Telegram),
then waters on its own for 20 days, adjusting to forecast evapotranspiration and never watering a pot more often than every 48 h.
A Raspberry Pi companion service records a video of every watering from an RTSP camera, takes a daily photo and
takes photos three times a day and **tracks leaf health by color** per pot, sending alerts with photos through a Telegram bot
and syncing photos plus a CSV log (soil moisture, water used, detailed local weather including ET0 and VPD) to Google Drive via rclone.
Firmware in C++ (Arduino/PlatformIO), companion service in Python with pytest. Full guide in Portuguese in [`docs/guia-completo.md`](docs/guia-completo.md).

## Licença

[MIT](LICENSE)
