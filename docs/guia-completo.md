# Rega automática de férias – 3 vasos independentes que aprendem com você

Rega automática para **2 floreiras 80×40×30 cm** (cada uma com 2 marantas-charuto de 100 cm e 3 ficus elastica de 60 cm)
e **1 vaso cilíndrico Ø35×35 cm** (3 ficus lyrata de 50 cm).
Cada vaso tem seu sensor de umidade, sua bomba 12 V e **seu botão**, e funciona de forma independente.

O sistema foi feito para as férias:

1. **Uma semana aprendendo** (`/ferias aprender`): você rega quando achar que precisa, pelos botões
   (físicos ou no Telegram). Cada rega grava quantos mL você deu, a umidade da terra antes e depois, a hora e o clima.
2. **Ao fim dos 7 dias** a placa calcula o padrão de cada vaso (em que umidade regar, até onde, quanto por vez,
   quanto por dia) e **rega sozinha por 20 dias**, ajustando a água pelo clima da sua região.
3. Um **serviço companheiro** opcional (PC ou Raspberry Pi) busca a previsão do tempo, **grava vídeo de cada rega**
   pela câmera Wi-Fi e tira uma **foto diária para avaliar a saúde das plantas** (alerta se as folhas amarelarem ou murcharem).

A placa tem também um **painel web** (celular/PC) e um **bot no Telegram** com alertas, relatório diário e
contador de água do reservatório. A rega não depende do Wi-Fi nem do computador: se eles caírem, a placa continua regando.

![painel](painel.png)

---

## 1. Ponto importante: o ESP8266 só tem 1 entrada analógica

A placa da foto é uma **WeMos D1 R1** (ESP8266, módulo ESP-12F). Apesar do formato de Arduino UNO,
ela tem **apenas uma entrada analógica (A0)**. Para ler 3 sensores, use um conversor
**ADS1115** (módulo I2C de 4 canais, ~R$ 15–25). Ele ainda deixa 1 canal livre para uma boia
no reservatório.

## 2. Lista de materiais

| Item | Qtd | Observação |
|---|---|---|
| WeMos D1 R1 | 1 | você já tem |
| Placa 8 relés HL-58S (5 V) | 1 | você já tem – usaremos 3 canais |
| Módulo **ADS1115** | 1 | conversor analógico I2C |
| Sensor de umidade **capacitivo v1.2** | 3 | prefira capacitivo; os de “garfo” resistivo corroem em semanas. Confira se o chip é **TLC555** (funciona em 3,3 V) |
| Bomba 12 V | 3 | diafragma (R385 ou similar, autoescorvante) ou submersível |
| Fonte **12 V, 3 A** | 1 | 1 bomba por vez (o código garante), mas sobra margem para partida |
| Diodo **1N4007** (ou 1N5819) | 3 | um em paralelo com cada bomba (proteção) |
| Mangueira 4/6 mm + gotejadores ou mangueira furada | — | ver item 8 |
| Boia (sensor de nível) para o reservatório | 1 | **opcional, mas recomendado** – evita a bomba rodar a seco |
| Resistor 10 kΩ | 1 | só se usar a boia |
| Jumpers, bornes, caixa | — | caixa longe de respingos |
| **Botão de pressão** (push-button NA) | 3 | um por bomba (item 3.5) |
| Resistor **10 kΩ** | +1 | pull-up do botão 1 (GPIO16) |
| Câmera Wi-Fi com **RTSP** | 1 | opcional – vídeos das regas e saúde das plantas (Tapo, Intelbras, Imou, Yoosee… confira se tem RTSP) |
| Raspberry Pi ou PC ligado 24 h | 1 | opcional – roda o serviço companheiro (clima + câmera) |

## 3. Ligações

**Diagrama completo:** [`docs/diagrama-ligacoes.svg`](diagrama-ligacoes.svg) (abra no navegador para dar zoom),
ou a versão em imagem [`docs/diagrama-ligacoes.png`](diagrama-ligacoes.png). Os números dos fios correspondem à lista no rodapé.

![Diagrama de ligações](diagrama-ligacoes.png)

### 3.1 Alimentação

```
Fonte 12 V (+) ──┬──> conector P4 (jack) da D1 R1   (a D1 R1 aceita 9–24 V no jack)
                 └──> COM do relé 1, COM do relé 2, COM do relé 3  (faça uma "ponte" entre os COM)
Fonte 12 V (−) ──┬──> GND da D1 R1 (já é o mesmo do jack)
                 └──> fio (−) das 3 bombas
```

### 3.2 Placa de relés HL-58S (IMPORTANTE: retirar o jumper amarelo)

O ESP8266 trabalha em **3,3 V** e a placa de relés em 5 V. Ligando tudo em 5 V, os relés podem
**não desligar**. A solução é separar as alimentações tirando o **jumper amarelo** (entre `VCC` e `JD-VCC`):

| Pino da placa de relés | Liga em (D1 R1) |
|---|---|
| `JD-VCC` (bloco do jumper) | **5V** |
| `GND` (bloco do jumper) | **GND** |
| `VCC` (barra de pinos, ao lado de IN8) | **3.3V** |
| `GND` (barra de pinos) | não precisa ligar (o GND do bloco do jumper já basta) |
| `IN1` – vaso 1 | **GPIO13** = pino serigrafado `D11/MOSI/D7` |
| `IN2` – vaso 2 | **GPIO12** = pino serigrafado `D12/MISO/D6` |
| `IN3` – vaso 3 | **GPIO14** = pino serigrafado `D13/SCK/D5` |

Esses três pinos foram escolhidos porque não atrapalham o boot do ESP8266 e não acionam os relés
durante o reset. Evite D8 (GPIO0), D9 (GPIO2) e D10 (GPIO15).

### 3.3 Bombas (lado de potência dos relés)

```
          relé N
 +12V ──> [COM]
          [NO ] ──────> (+) bomba N (−) ──> GND 12 V
          [NC ]  (não usar)

 Diodo 1N4007 em paralelo com cada bomba:
 faixa (catodo) no (+) da bomba, outro lado no (−).
```

Usando o contato **NO** (normalmente aberto), se a placa travar ou desligar, a bomba fica desligada.

### 3.4 ADS1115 e sensores

| ADS1115 | Liga em |
|---|---|
| VDD | **3.3V** da D1 R1 |
| GND | GND |
| SCL | **GPIO5** = pino `D15/SCL/D3` |
| SDA | **GPIO4** = pino `D14/SDA/D4` |
| ADDR | GND (endereço 0x48) |
| A0 | AOUT do sensor do **vaso 1** |
| A1 | AOUT do sensor do **vaso 2** |
| A2 | AOUT do sensor do **vaso 3** |
| A3 | boia do reservatório (opcional) |

Os 3 sensores: `VCC` → **3.3V**, `GND` → GND, `AOUT` → canal do ADS.
**Não alimente os sensores com 5 V**: a saída poderia passar dos 3,3 V que o ADS suporta.

Boia (opcional): um fio da boia em `A3`, o outro em GND, e um resistor de 10 kΩ entre `A3` e 3.3V.
Monte a boia para que ela **feche o contato quando há água**. Assim, fio solto = “vazio” = bomba bloqueada (falha segura).
Depois marque “Usar boia do reservatório” no painel.

Deixe o ADS1115 perto da D1 R1 (fios I2C curtos). Os fios dos sensores até os vasos podem ter 1–3 m.

### 3.5 Botões (um por bomba)

| Botão | Vaso | Pino da D1 R1 | Observação |
|---|---|---|---|
| 1 | Floreira 1 | **GPIO16** = pino `D2` | **resistor de 10 kΩ entre D2 e 3,3 V** (este pino não tem pull-up interno) |
| 2 | Floreira 2 | **GPIO0** = pino `D8` | pull-up já existe na placa |
| 3 | Vaso lyrata | **GPIO2** = pino `D9` | pull-up já existe na placa |

```
 3,3 V ──[10 kΩ]──┬── D2 (GPIO16)          D8 (GPIO0) ──[botão 2]── GND
                  └──[botão 1]── GND       D9 (GPIO2) ──[botão 3]── GND
```

- **Aperte uma vez** para ligar a bomba daquele vaso, **aperte de novo** para desligar. Se esquecer, ela desliga
  sozinha em 90 s (`BUTTON_MAX_SECONDS` em `config.h`). Só uma bomba por vez; no máximo 20 regas por botão por dia.
- Cada uso do botão vira um **dado de aprendizado**: mL (tempo × vazão medida), umidade antes e 60 min depois.
  Por isso meça a vazão de cada bomba (item 5) antes de começar o aprendizado.
- **Não segure os botões 2 e 3 enquanto liga a placa**: GPIO0/GPIO2 definem o modo de boot e ela entraria em modo de gravação.
- Se um botão estiver em LOW quando a placa liga (apertado, em curto ou sem o resistor), ele é **desativado por segurança**
  e aparece nos eventos. Use `-1` em `BUTTON_PINS` (`config.h`) para um vaso sem botão.
- Os mesmos botões existem no Telegram: envie `/botoes` (10, 20 ou 40 s por toque).

## 4. Instalando o programa

### Arduino IDE
1. Em *Preferências → URLs adicionais*, adicione
   `https://arduino.esp8266.com/stable/package_esp8266com_index.json`
2. *Gerenciador de Placas*: instale **esp8266**. Selecione a placa **LOLIN(WeMos) D1 R1**.
3. *Gerenciador de Bibliotecas*: instale **Adafruit ADS1X15** (aceite instalar as dependências)
   e **ArduinoJson** (versão 7.x).
4. Copie `RegaAutomatica/secrets.example.h` para `RegaAutomatica/secrets.h` e coloque o nome e a senha do seu Wi-Fi
   (e, se quiser, o token do Telegram – ver item 6).
5. Abra `RegaAutomatica/RegaAutomatica.ino`, conecte o cabo micro-USB e clique em **Carregar**.
6. Abra o Monitor Serial em 115200: aparece o IP da placa.

### PlatformIO (alternativa)
```
pio run -t upload && pio device monitor
```

Depois da primeira gravação dá para atualizar pelo Wi-Fi (OTA): a placa aparece como porta de rede `rega`.

## 5. Primeira configuração (painel web)

Abra `http://rega.local` (ou o IP mostrado no Monitor Serial).
Se o Wi-Fi não conectar, a placa cria a rede **RegaAutomatica** (senha `rega12345`): conecte nela e abra `http://192.168.4.1`.

1. A placa nova já começa em **modo leitura** (sem rega automática), então nada liga sozinho enquanto você configura.
2. **Calibre cada sensor**
   - sensor seco, no ar → **Calibrar seco**
   - sensor dentro de um copo d’água (só até a linha marcada, nunca molhe a parte eletrônica) → **Calibrar molhado**
3. **Meça a vazão de cada bomba (teste de 10 s)**, com a mangueira e os gotejadores já montados e na altura final
   (a vazão muda com o comprimento e a altura da mangueira):
   - coloque a saída da mangueira num copo medidor;
   - clique **🧪 Teste de vazão** no painel (ou envie `/teste 1` no Telegram): a bomba liga por exatamente 10 s;
   - clique **Informar mL medidos** e digite o volume (ou `/vazao 1 250`). A placa calcula
     `mL/min = mL × 6` e grava;
   - repita 2–3 vezes; se as medidas variarem muito, use a do meio (a última informada é a que vale).

   Com mangueira furada ou gotejadores, faça o teste com a mangueira inteira dentro de um balde ou bacia
   e meça o total. Medir só a ponta da mangueira sem os gotejadores dá vazão maior que a real, e o vaso receberia menos água.
   Os 10 s incluem a partida da bomba. Se o seu volume medido for pequeno (< 100 mL), aumente
   `FLOW_TEST_SECONDS` em `config.h` para ter mais precisão.
4. Enterre os sensores (ver item 8) e confira se a % faz sentido.
5. A placa começa em **modo leitura** (sem rega automática). Veja o item 5.1 antes de deixar o automático ligado.

### Como a rega decide

**Intervalo mínimo de 48 h:** depois de uma rega, o vaso só recebe nova rega automática **48 h depois**, mesmo que o
sensor peça antes (é o ritmo a que as plantas estão acostumadas). Uma rega pode ter vários pulsos: os pulsos dentro de
3 h do início contam como a mesma rega. Regas manuais (botão, Telegram, `/reguei`) nunca são bloqueadas, mas também
reiniciam o relógio das 48 h. Mude com `/intervalo 72` (ou `/intervalo 0` para desligar); `/ferias` mostra quando
cada vaso volta a poder ser regado.

Para cada vaso, a cada 30 s (respeitando o intervalo acima):

1. Se a umidade estiver **abaixo de “Regar abaixo de”**, liga a bomba por **um pulso** (volume por pulso ÷ vazão).
2. Espera o tempo de **“Espera após pulso”** para a água se espalhar na terra e mede de novo.
3. Se ainda não chegou na **Meta**, dá outro pulso. Repete até atingir a meta ou o **máximo de pulsos/dia**.

Proteções:
- só **uma bomba ligada por vez** (menos corrente na fonte; os vasos esperam na fila);
- nenhuma bomba liga por mais de **120 s**;
- se após **3 pulsos a umidade não subir** pelo menos 2 %, o vaso entra em **FALHA** e para de regar
  (reservatório vazio, mangueira solta ou sensor fora da terra). Resolva e clique em “Limpar falha”;
- sensor desconectado / leitura absurda → o vaso entra no **modo reserva** (abaixo);
- com a boia ativada, reservatório vazio desliga a bomba em até 1 s;
- nos primeiros ~100 s após ligar não há rega automática (tempo para identificar sensores danificados);
- a rega automática **não depende do Wi-Fi**. O Wi-Fi só é usado para o painel e para saber a hora
  (opção “Não regar entre X h e Y h”, útil para evitar regar no sol forte).

### Modo reserva: sensor danificado

Se um sensor ficar 3 leituras seguidas (~1,5 min) com leitura inválida (fio solto, sensor queimado,
ADS1115 com defeito), o vaso **continua sendo regado**, nesta ordem de preferência:

**1º: seguir um vaso que ainda tem sensor.** As jardineiras são idênticas (formato, ambiente e plantas),
então a que funciona é a melhor referência: ela mostra quanto as plantas estão bebendo **hoje**, já com o calor do dia.

| Situação | O vaso sem sensor recebe |
|---|---|
| 1 jardineira sem sensor | a **mesma água** que a outra jardineira |
| Vaso redondo sem sensor | **1/3** da água das jardineiras (1/3 da média, se as duas tiverem sensor) |
| As 2 jardineiras sem sensor | **cada uma 3×** a água do vaso redondo |

Como funciona: cada rega automática de um vaso **com** sensor gera um “crédito” de água para os vasos que o seguem.
Quando o crédito chega a um pulso, a bomba daquele vaso liga. Regas manuais não geram crédito.

**2º: último recurso, os 3 sensores danificados (ou o ADS1115 queimado): média aprendida.**
Enquanto o sensor funciona, a placa registra quantos mL cada vaso recebeu por dia nas regas automáticas do
próprio sensor. Se todos os sensores falharem, cada vaso passa a receber a **própria média** em pulsos
espalhados ao longo do dia. Sem histórico suficiente, usa o **consumo estimado** (600 / 600 / 250 mL por dia).

- Guarda os últimos **14 dias**. Só usa a média a partir de **3 dias** completos.
- Só contam dias “limpos”: sensor funcionando o dia todo, rega automática ligada, sem FALHA, sem reservatório
  vazio e sem a placa reiniciar. O dia em que a placa liga também não conta, porque está incompleto.
  Dias sem rega (0 mL) contam, porque também mostram o que a planta precisou.
- Regas manuais, testes de vazão e regas do modo reserva não entram na média.
- Veja tudo com `/aprendizado` no Telegram ou no card de cada vaso no painel.
- **Trocou a planta ou o vaso?** Apague o aprendizado (`/esquecer 1` ou botão no painel).
- A média não sabe se hoje está mais quente que nos dias anteriores. Por isso é o último recurso.

**Simulações (no computador):**

| Situação | Resultado |
|---|---|
| Jardineira 1 sem sensor desde o início | Jardineira 2 regou 1200 mL → Jardineira 1 recebeu 1200 mL |
| Jardineira 1 quebra no dia 11, após 10 dias normais | copiou a Jardineira 2 dia a dia (900 / 900 / 0 / 900 mL), umidade igual nas duas |
| Vaso redondo sem sensor | jardineiras 1200 mL cada → redondo 375 mL + 25 mL de crédito (= 400) |
| 2 jardineiras sem sensor | redondo 500 mL → jardineiras 1200 mL cada (limite diário) + 300 mL de crédito |
| Os 3 quebram no dia 11 (média aprendida 700 / 700 / 250) | receberam 600–900 mL/dia (jardineiras) e 125–250 mL/dia (redondo) |
| Os 3 sem sensor e sem histórico | 300 mL a cada 12 h (jardineiras), 125 mL a cada 12 h (redondo) |

Observações:
- o **limite de pulsos por dia** continua valendo como trava. Se o vaso redondo regar o máximo (500 mL),
  o triplo seria 1,5 L, mas as jardineiras param em 1,2 L (4 × 300 mL). O que sobra fica como crédito para o dia seguinte;
- você recebe um alerta no Telegram quando um vaso entra ou sai do modo reserva;
- se um sensor estiver dando leituras **erradas mas plausíveis** (ex.: fora da terra), marque-o como danificado:
  `/sensor 1 off` no Telegram, ou “Sensor danificado” no painel. Para voltar: `/sensor 1 on`;
- se o ADS1115 queimar com a boia ativada, a boia não pode ser lida: aí a rega passa a depender do contador de água
  (para quando a estimativa chegar a zero).

### Valores iniciais sugeridos

São os valores de fábrica; o **plano de férias** (item 5.2) troca pelos valores aprendidos com as suas regas.

| | Floreiras 80×40×30 (2 marantas + 3 ficus elastica) | Vaso Ø35×35 (3 ficus lyrata) |
|---|---|---|
| Volume de terra | ~96 L | ~34 L |
| Regar abaixo de / Meta | 40 % / 65 % (marantas gostam de terra sempre úmida) | 30 % / 55 % (lyrata prefere secar um pouco) |
| Consumo estimado | ~800 mL/dia | ~300 mL/dia |
| Volume por pulso | 300 mL | 150 mL |
| Espera após pulso | 30 min | 30 min |
| Máx. pulsos/dia | 5 (= 1,5 L, ~2× o estimado) | 4 (= 0,6 L, 2× o estimado) |

Ajuste conforme a planta: suculentas e cactos → limites bem mais baixos (ex.: 15 % / 30 %);
hortaliças e folhagens → mais altos. Observe a % por alguns dias antes de mexer.
Os limites de % dependem da calibração e do tipo de terra, então trate-os como referência relativa.

## 5.1 Modo leitura: os primeiros dias, regando à mão

> Para as férias use o **plano de férias (item 5.2)**: ele liga o modo leitura, registra as suas regas pelos botões
> e calcula os valores abaixo sozinho. Esta seção explica o modo leitura "manual", para quem quer ajustar à mão.

Como os vasos são novos, ainda não se sabe quanto as plantas consomem. O **modo leitura** serve para
coletar dados reais antes de deixar o sistema autônomo:

- **nenhuma rega automática** (as bombas só ligam se você mandar);
- **a cada hora cheia** chega no Telegram a umidade de cada vaso e quanto mudou desde a hora anterior:
  ```
  📊 Leitura – 23/11 14:00
  Jardineira 1: 47% (bruto 14520)  ▼2
  Jardineira 2: 51% (bruto 13980)  ▼1
  Vaso redondo: 38% (bruto 15210)  ▼3
  ```
- **toda leitura fica gravada** numa planilha na própria placa (`leituras.csv`), junto com cada rega.

**A placa sai de fábrica em modo leitura.** Para ligar ou desligar: `/leitura on` / `/leitura off` no Telegram,
ou a caixa “Modo leitura” nas configurações do painel.

### Como fazer os 10 dias
1. Calibre os sensores e enterre-os (item 5).
2. Regue à mão quando achar que precisa (terra seca ao toque a 2–3 cm, folhas começando a murchar…).
3. **Sempre que regar, registre quanto:** `/reguei 1 500` = 500 mL no vaso 1 (ou botão “✋ Reguei à mão” no painel).
   Use um copo medidor. Esse é o dado mais importante: mostra quanto a umidade sobe por mL e
   em que % você sentiu que a planta precisava de água.
4. `/agora` mostra a leitura do momento, a qualquer hora.
5. No fim, baixe a planilha no Wi-Fi de casa: painel → “⬇ Baixar leituras (CSV)”, ou `http://rega.local/leituras.csv`
   (`/csv` no Telegram mostra o link). Abre direto no Excel/Google Planilhas.

### Como usar os dados para configurar o automático
- **Regar abaixo de (%)**: a umidade em que você costumava regar (a leitura logo antes de cada `rega_a_mao`).
- **Meta (%)**: a umidade que o vaso atingia 1–2 h depois de uma rega boa (sem escorrer muito pelo fundo).
- **Volume por pulso**: se 500 mL sobem 20 pontos, 1 % ≈ 25 mL. Pulsos de ¼ a ⅓ da rega completa
  funcionam bem (a terra absorve melhor).
- **Consumo estimado (mL/dia)**: total regado à mão no período ÷ número de dias.
- **Máx. pulsos/dia**: ≈ 2× o consumo diário ÷ volume do pulso.

Se quiser, me mande a planilha que eu calculo esses valores.

Depois de configurar: `/leitura off`. A planilha continua gravando uma linha por hora (e cada rega automática), então
dá para conferir depois se o automático está se comportando como a rega à mão.

> Arduino IDE: em *Ferramentas → Flash Size*, use uma opção **com FS** (ex.: “4MB (FS:2MB OTA:~1019KB)”),
> senão a planilha não é gravada. Os dias em modo leitura não entram na média aprendida.

## 5.2 Plano de férias: 7 dias aprendendo, 20 dias regando sozinho

**Antes de começar:** sensores calibrados e enterrados, vazão de cada bomba medida (item 5), Telegram funcionando,
e de preferência o serviço companheiro rodando (item 11) para registrar o clima da semana.

1. Envie **`/ferias aprender`** (ou `/ferias aprender 10` para 10 dias). A rega automática desliga e
   chega uma mensagem com os botões de cada vaso. Durante o aprendizado a leitura dos sensores vai para o Telegram
   **3 vezes ao dia** (8 h, 14 h e 20 h; `READING_REPORT_HOURS` em `config.h`); a planilha continua gravando de hora em hora.
2. Durante a semana, **regue quando achar que precisa**: terra seca a 2–3 cm, folhas da maranta começando a enrolar,
   lyrata com folhas menos firmes. Use:
   - o **botão físico** do vaso (aperta para ligar, aperta para desligar), ou
   - os **botões do Telegram** (`/botoes`: 10, 20 ou 40 s por toque), ou
   - `/reguei 1 500` se regar com regador (500 mL no vaso 1).

   Vários toques no mesmo vaso com menos de 10 min de intervalo contam como **uma rega só**.
   60 min depois da última, a placa mede a umidade "depois" e grava a amostra em `aprendizado.csv`.
3. A qualquer momento: `/ferias` mostra o dia e quantas regas já foram registradas; **`/plano prever`** mostra o padrão
   que seria calculado se o aprendizado acabasse agora.
4. No fim do 7º dia a placa **calcula e aplica o padrão sozinha** e manda o resumo no Telegram:

   | Ajuste | Como é calculado |
   |---|---|
   | Regar abaixo de (%) | mediana da umidade **antes** das suas regas |
   | Meta (%) | mediana da umidade **60 min depois** (pelo menos 8 pontos acima do limite) |
   | Volume do pulso | ⅓ da sua rega típica (mediana): pulsos menores absorvem melhor |
   | Máx. pulsos/dia | 1,5× o dia em que você mais regou (ou 2× a média, o que for maior) |
   | Consumo médio/dia | total regado ÷ dias. Vira a "média aprendida" do modo reserva, caso todos os sensores falhem |

   Um vaso com menos de 2 regas registradas mantém os valores atuais (e o resumo avisa).
5. **Rega autônoma por 20 dias** (`/ferias dias 25` muda a duração). Com o serviço companheiro ligado, a placa recebe a
   **ET0** (evapotranspiração) prevista para o dia e compara com a média da semana de aprendizado:
   dia 30 % mais "seco/quente" → limite diário 30 % maior (entre 0,6× e 1,6×). A rega continua sendo pelo sensor:
   o clima só abre ou fecha a folga e corrige a rega de reserva.
6. Depois dos 20 dias chega um aviso, e a rega **continua** com o mesmo padrão até você mudar (se a volta atrasar, as plantas não ficam sem água).

Atalhos: `/ferias autonomo` calcula e liga já (sem esperar os 7 dias); `/ferias parar` desliga o plano.
A planilha das amostras fica em `http://rega.local/aprendizado.csv`.

> As plantas estão dentro de casa? A ET0 é medida ao ar livre, mas acompanha bem os dias quentes e secos que também
> aumentam o consumo dentro de casa. Se as plantas pegam chuva, prefira deixá-las em local coberto durante a viagem:
> a chuva não é descontada da rega (o sensor já percebe a terra molhada).

## 6. Acesso remoto pelo Telegram

A placa conversa com você por um bot. Funciona de qualquer lugar, sem abrir portas no roteador.

### Configurar (5 minutos)
1. No Telegram, abra **@BotFather**, envie `/newbot`, escolha um nome e copie o **token**.
2. No `secrets.h`, coloque o token em `TELEGRAM_BOT_TOKEN`, deixe `TELEGRAM_CHAT_ID` vazio e grave.
3. Mande qualquer mensagem para o seu bot: ele responde **“Não autorizado. Seu chat_id é 123…”**.
4. Coloque esse número em `TELEGRAM_CHAT_ID` e grave de novo. Só esse chat consegue dar comandos.

### Comandos
| Comando | O que faz |
|---|---|
| `/botoes` | botões para regar cada vaso por 10/20/40 s, parar tudo e ver a umidade |
| `/ferias` | situação do plano de férias e ajuda |
| `/ferias aprender [dias]` | começa o aprendizado (padrão 7 dias) |
| `/ferias autonomo [dias]` | calcula o padrão agora e liga a rega sozinha (padrão 20 dias) |
| `/ferias dias N` / `/ferias parar` | muda a duração da rega autônoma / desliga o plano |
| `/plano` / `/plano prever` | padrão aplicado / prévia durante o aprendizado |
| `/intervalo 48` | horas mínimas entre regas automáticas de cada vaso (padrão 48; 0 = sem intervalo) |
| `/status` | umidade de cada vaso, estado, pulsos e litros de hoje, água, sinal do Wi-Fi |
| `/agua` | nível estimado do reservatório, quantos dias dura, consumo dos últimos 7 dias |
| `/regar 1 30` | rega o vaso 1 por 30 s |
| `/parar` | desliga todas as bombas |
| `/pausar` / `/retomar` | pausa / liga a rega automática |
| `/limpar 3` | limpa a FALHA do vaso 3 |
| `/reabasteci` ou `/reabasteci 40` | reservatório cheio / com 40 L |
| `/eventos` | últimos eventos (o mesmo do painel) |
| `/teste 1` / `/vazao 1 250` | teste de vazão de 10 s da bomba 1 / informa os 250 mL medidos |
| `/leitura on` / `/leitura off` | modo leitura: sem rega automática, leituras de hora em hora |
| `/reguei 1 500` | registra 500 mL regados à mão no vaso 1 |
| `/agora` | leitura dos sensores neste momento |
| `/csv` | link para baixar a planilha de leituras (no Wi-Fi de casa) |
| `/aprendizado` | média aprendida de cada vaso e os mL de cada dia |
| `/esquecer 1` | apaga o aprendizado do vaso 1 (ao trocar a planta) |
| `/sensor 1 off` / `/sensor 1 on` | trata o sensor do vaso 1 como danificado (modo reserva) / volta ao normal |

### Alertas automáticos
- 🔄 placa reiniciou (com o motivo: queda de energia, travamento…);
- 🛑 vaso em FALHA (a umidade não sobe depois de regar);
- ⚠️ sensor danificado → vaso entrou no modo reserva (e ✅ quando o sensor volta);
- ⚠️ limite de pulsos do dia atingido e o vaso continua seco;
- 🚱 boia indicando reservatório vazio (e ✅ quando volta a ter água);
- ⚠️ reservatório abaixo de X % pelo contador, e 🚱 quando a estimativa chega a zero;
- ☀️ **relatório diário** no horário escolhido (padrão 8 h). Se ele não chegar, a placa
  provavelmente está sem energia ou sem internet.

### Aviso se a placa sumir (opcional)
Se faltar energia ou internet, a placa não consegue avisar. Para isso, crie um check grátis em
[healthchecks.io](https://healthchecks.io) (período 1 h, tolerância 2 h), coloque a URL em `HEALTHCHECK_URL`
no `secrets.h` e ligue a notificação do site (e-mail ou Telegram). A placa “dá sinal de vida” a cada hora;
se parar, o site avisa você.

### Contador de água do reservatório
No painel, informe a **capacidade do reservatório** (litros). A placa soma a água bombeada
(tempo de bomba × vazão configurada), guarda na memória (não perde se faltar energia) e calcula
quantos dias ainda dura, com base na média dos últimos 7 dias. Ao reabastecer, aperte
**Reabasteci** no painel ou envie `/reabasteci` no Telegram.

É uma **estimativa**: só fica boa se a vazão de cada bomba estiver bem medida (item 5).
Ela só avisa e não bloqueia a rega. Quem protege a bomba de rodar a seco é a **boia**.

Notas técnicas: a conexão com o Telegram usa HTTPS, mas sem verificar o certificado. Assim o bot não para
de funcionar se o Telegram trocar de certificado durante a sua viagem. Para não atrasar o desligamento das bombas,
nenhuma comunicação de rede acontece com bomba ligada: as mensagens esperam na fila.

## 7. Checklist antes de viajar

- [ ] **Plano de férias**: `/ferias aprender` pelo menos 7 dias antes de viajar, regando pelos botões;
      no fim confira o resumo (`/plano`). Saindo antes? `/ferias autonomo`.
- [ ] Serviço companheiro rodando (clima chegando: `/ferias` mostra a ET0) e foto diária chegando.
- [ ] Sistema funcionando **1–2 semanas** antes, para conhecer o consumo real (veja `/agua`)
      e para cada vaso ter a **média aprendida** pronta, para o caso de todos os sensores falharem
      (veja `/aprendizado`: pelo menos 3 dias, ideal 10+).
      Durante esse período evite pausar a rega ou mexer na placa, senão os dias não contam.
- [ ] Reservatório com folga: **consumo médio × dias de viagem + 30 %**.
      Para estes vasos: (0,8 + 0,8 + 0,3) = 1,9 L/dia × 20 dias ≈ 38 L + 30 % ≈ 50 L → reservatório de **60–80 L**.
      Pior caso (todos no limite diário, 3,6 L/dia): 60 L duram ~16 dias. Depois do aprendizado, use a média real
      (`/agua`, `/plano`) para refazer a conta.
      Se não couber, ligue na torneira com uma **válvula solenoide 12 V** no lugar da bomba.
- [ ] Reservatório **tampado** (evita evaporação, mosquito e sujeira na bomba).
- [ ] **Boia instalada** e ativada no painel.
- [ ] Vazão de cada bomba medida e capacidade do reservatório informada; **Reabasteci** apertado.
- [ ] Telegram respondendo `/status`; relatório diário chegando.
- [ ] Teste de queda de energia: tire a fonte da tomada e volte. Deve chegar a mensagem 🔄.
- [ ] Healthchecks.io configurado (opcional).
- [ ] Mangueiras presas (abraçadeira) e gotejadores desentupidos.
- [ ] Peça para alguém de confiança ter acesso à casa, caso um alerta exija ação.

## 8. Dicas de montagem

- **Distribuição da água nas jardineiras:** 80 cm é comprido. Use uma mangueira com 4–6 furos
  (ou 4 gotejadores) ao longo da jardineira, em vez de um único ponto.
  No vaso redondo, 2 gotejadores ou um anel de mangueira furada.
- **Posição do sensor:** na zona das raízes, a uns 10–15 cm de profundidade, a meio caminho
  entre dois pontos de gotejamento (nunca bem embaixo de um gotejador, senão ele “acha” que o vaso todo está molhado).
  Sensores capacitivos v1.2: enterre só até a linha; proteja o topo com fita/termo-retrátil ou esmalte.
- **Efeito sifão:** se o reservatório ficar **mais alto** que a saída da mangueira, a água continua escorrendo
  depois que a bomba desliga. Deixe o reservatório mais baixo que os vasos, ou faça um furinho na mangueira
  logo acima do nível do reservatório (quebra-vácuo).
- **Bomba de diafragma** deve ficar fora da água; **submersível** dentro do reservatório e nunca rodar a seco
  (mais um motivo para a boia).
- Todas as tensões aqui são baixas (12 V/5 V), mas mantenha a eletrônica numa caixa, longe de respingos,
  e não ligue 127/220 V na placa de relés neste projeto.

## 9. Problemas comuns

| Sintoma | Causa provável |
|---|---|
| “ADS1115 não encontrado” | SDA/SCL trocados, ADS sem 3,3 V/GND |
| Relés não desligam / ficam “meio ligados” | jumper amarelo ainda no lugar, ou VCC da barra ligado em 5 V |
| Relé não liga | falta 5 V no `JD-VCC` ou GND no bloco do jumper |
| ESP reinicia ao ligar a bomba | falta o diodo na bomba, fonte fraca, ou fios de potência passando junto dos de sinal |
| % sobe e desce muito | sensor mal assentado na terra (aperte a terra em volta) ou cabo longo sem trança |
| % sempre 0 ou 100 | refaça a calibração seco/molhado |
| Bot não responde | token errado (aparece “token invalido” nos eventos), chat_id errado, ou sem internet. Veja o status do Telegram no topo do painel |
| Contador de água muito diferente do real | vazão mal medida. Meça de novo com a mangueira montada |

## 10. Arquivos

```
RegaAutomatica/
  RegaAutomatica.ino   lógica de rega, sensores, bombas, Wi-Fi e API do painel
  config.h             pinos (relés, ADS, botões), limites de segurança, fuso horário
  ferias.h             botões, plano de férias (aprendizado -> padrão -> rega autônoma), clima
  telegram.h           bot do Telegram, botões na conversa, relatório diário, healthcheck
  leituras.h           modo leitura, leituras de hora em hora, planilha CSV
  web_page.h           painel web (HTML/JS)
  secrets.example.h    modelo para o secrets.h (Wi-Fi, Telegram)
servidor/              serviço companheiro em Python (item 11)
  rega/principal.py    laço principal: clima, histórico, vídeo das regas, foto diária
  rega/clima.py        previsão Open-Meteo (ET0, temperatura, chuva)
  rega/camera.py       foto e vídeo da câmera RTSP (ffmpeg)
  rega/saude.py        análise de cor das folhas por vaso e alertas
  rega/visao_claude.py avaliação opcional da foto pelo Claude
  rega/aprendizado.py  mesmo cálculo do padrão da placa (para relatório e testes)
  tests/               testes automáticos (pytest)
platformio.ini         para quem usa PlatformIO
```

API da placa usada pelo serviço: `GET /api/status` (inclui `ferias` e `climateFactor`),
`POST /api/clima?et0=&tmax=&chuva=`, `POST /api/ferias?acao=aprender|autonomo|parar|prever&dias=`,
`GET /aprendizado.csv`, `GET /leituras.csv`.

## 11. Serviço companheiro: clima, câmera e saúde das plantas (opcional)

Roda num Raspberry Pi (ou PC que fique ligado) **na mesma rede Wi-Fi** da placa. A rega não depende dele.

| Função | Como |
|---|---|
| Clima da região | a cada hora (e no momento de cada foto) busca na [Open-Meteo](https://open-meteo.com) (grátis, sem cadastro) as condições do bairro e envia a ET0 para a placa. Vão para o histórico e para o `registro.csv` das fotos: **agora** – temperatura, sensação térmica, umidade relativa do ar, ponto de orvalho, chuva, nuvens, vento, radiação solar, UV e déficit de pressão de vapor (VPD, o quanto o ar "puxa" água das folhas); **no dia** – ET0, máxima e mínima, chuva e probabilidade, umidade do ar média e mínima, radiação total, UV máximo, horas de sol, vento máximo e VPD máximo |
| Histórico | a cada hora (`historico_min`) grava umidade de cada vaso, água do dia e clima em `dados/historico.csv` |
| Vídeo das regas | quando uma bomba liga, grava a rega + 20 s em `dados/videos/AAAA-MM-DD/` e manda uma foto no Telegram |
| Fotos 3x ao dia | 9 h, 13 h e 17 h (`fotos_horas`): o nome do arquivo já traz data, hora, umidade de cada vaso, fase, temperatura e umidade do ar e ET0, e cada foto vira linhas em `fotos/registro.csv` (umidade da terra, água do dia, próxima rega, área verde/amarela e todos os dados de clima acima) |
| Google Drive | as fotos e o `registro.csv` vão para uma pasta do seu Drive (via rclone), organizadas por mês, para um projeto do Claude analisar |
| Saúde das plantas | foto das 13 h (`foto_saude_hora`) → mede, em cada vaso, a área de folha **verde** e a área **amarela/marrom**. A semana de aprendizado vira a referência; se o verde cair 20 % ou o amarelo subir 5 pontos por 2 dias seguidos, chega um alerta com a foto |
| Avaliação por IA (opcional) | com `visao.claude_ativo: true`, a foto diária vai para o Claude, que comenta cada vaso (folhas murchas, queimadas, pragas…) |

### Instalação (Raspberry Pi OS / Linux / macOS)
```
sudo apt install ffmpeg python3-venv        # no macOS: brew install ffmpeg
cd servidor
python3 -m venv .venv && . .venv/bin/activate
pip install -r requirements.txt
cp config.example.yaml config.yaml          # e preencha: IP da placa, latitude/longitude, token, câmera
python -m rega.principal regioes            # tira uma foto e desenha a região de cada vaso: ajuste em config.yaml
python -m rega.principal                    # roda o serviço (Ctrl+C para parar)
```
Para subir sozinho no Raspberry: `rega-servidor.service` (instruções dentro do arquivo).
No Windows: instale Python e ffmpeg, e use os mesmos comandos (`.venv\Scripts\activate`).

Outros comandos:
- `python -m rega.principal relatorio` – baixa `aprendizado.csv` e `leituras.csv` da placa e mostra o padrão calculado;
- `python -m rega.principal saude` – tira a foto diária agora e avalia.

**Câmera:** procure no app da câmera a opção RTSP/ONVIF e crie usuário/senha da câmera. Exemplos de endereço:
Tapo `rtsp://usuario:senha@IP:554/stream1`, Intelbras/Dahua `rtsp://usuario:senha@IP:554/cam/realmonitor?channel=1&subtype=0`.
Posicione a câmera fixa, de frente para o canto, mostrando os 3 vasos inteiros (as marantas de 100 cm também por cima).
Escolha para `fotos_horas` horários **sem sol direto** nas folhas: o sol do fim de tarde deixa a cena laranja.
O serviço corrige a cor (balanço de branco) antes de medir, mas sombras de janela mudando de lugar ainda atrapalham.

### Fotos no Google Drive (para o Claude analisar)

O envio usa o [rclone](https://rclone.org), que guarda o acesso ao Drive na configuração dele, fora deste repositório.

1. Na Raspberry: `sudo apt install rclone` e depois `rclone config`.
   - `n` (novo remoto), nome **`gdrive`**, tipo **drive**, deixe *client_id* e *secret* em branco, escopo **1** (acesso completo)
     ou **3** (só arquivos criados pelo rclone, mais restrito).
   - Em "Use web browser to automatically authenticate?" responda **n** (a Raspberry não tem navegador): o rclone
     mostra um comando `rclone authorize "drive" ...`. Rode esse comando num computador com navegador (instale o rclone nele),
     faça login na sua conta Google e cole de volta na Raspberry o código que aparecer.
2. Teste: `rclone mkdir "gdrive:Rega de ferias/fotos"` e confira a pasta no Drive.
3. No `config.yaml`: `drive: { ativo: true, destino: "gdrive:Rega de ferias/fotos" }`.

Se a internet cair, as fotos ficam na Raspberry (`dados/fotos/`) e vão para o Drive no próximo envio que der certo.

**Para a análise:** num projeto do Claude com o Google Drive conectado, peça por exemplo
*"analise as fotos da pasta Rega de ferias/fotos desta semana junto com o registro.csv: alguma planta piorou?
a umidade antes das regas está adequada para marantas, ficus elastica e lyrata?"*. O `registro.csv` traz, para cada foto,
a umidade de cada vaso, a água do dia, quando é a próxima rega e o clima, então dá para cruzar a aparência das folhas com a rega.

**Saúde pela imagem – limites:** a análise de cor percebe folhas amarelando, secando ou caindo, mas não diagnostica a causa
(pode ser falta ou excesso de água, sol, frio, praga). Mudanças de luz também alteram a cor; por isso a foto é sempre no
mesmo horário e o alerta precisa se repetir. Use o alerta como "vale pedir para alguém dar uma olhada".

**Avaliação pelo Claude:** crie uma chave em console.anthropic.com, exporte `ANTHROPIC_API_KEY` e ligue
`visao.claude_ativo: true`. Uma foto por dia custa poucos centavos de dólar.

**Telegram:** o serviço só **envia** (fotos e alertas). Quem lê os comandos é a placa; dois programas lendo o mesmo bot
"roubariam" as mensagens um do outro.

Testes: `cd servidor && python -m pytest`.

Quer mudar pinos, tempo máximo da bomba ou o fuso horário? Tudo está em `config.h`.
