# ups-trifasica-esp32-ble
Monitoramento de UPS Trifásica com ESP32, ThingsBoard (MQTT) e BLE
Aqui estão os dois documentos estruturados com todos os dados técnicos reais do seu projeto (pinagem, protocolo Bluetooth, infraestrutura Docker, regras do ThingsBoard e banco SQLite). Basta copiar, preencher os campos marcados entre colchetes `[...]` (como nome dos integrantes e link do vídeo) e colar no seu repositório e no documento de entrega.

---

# PARTE 1: Arquivo `README.md` (Para o GitHub)

Copie o bloco Markdown abaixo e salve como `README.md` na raiz do seu repositório:

```markdown
# Sistema IoT de Monitoramento e Controle de UPS Trifásica

Projeto acadêmico de Internet das Coisas (IoT) para supervisão em tempo real, atuação local/remota e análise histórica de uma **UPS (Uninterruptible Power Supply / Nobreak) Trifásica** utilizando **ESP32**, **Bluetooth Bidirecional**, **ThingsBoard**, **Node-RED**, **SQLite**, **Grafana** e **Metabase**.

> **Vídeo de Demonstração:** [Inserir aqui o link do YouTube (não listado) ou Google Drive]

---

## 1. Arquitetura do Sistema e Fluxo de Dados

```text
[Sensores: Potenciômetros + DHT11]
               │
               ▼ (Leitura Analógica e Digital)
        ┌─────────────┐ ◄──(Bluetooth Classic SPP)──► [App Terminal BT]
        │    ESP32    │ ──► [LCD I2C, LEDs, Buzzer] (Atuação Local)
        └──────┬──────┘
               │ Wi-Fi + MQTT (JSON a cada 2s)
               ▼
      ┌─────────────────┐
      │   ThingsBoard   │ ──► Dashboards em Tempo Real + Regras de Alarme
      └────────┬────────┘
               │ Rule Chain (REST API / HTTP POST :1880)
               ▼
      ┌─────────────────┐
      │    Node-RED     │ ──► Tratamento JSON + SQL INSERT
      └────────┬────────┘
               │ Gravação Persistente (/dados/ups.db)
               ▼
      ┌─────────────────┐
      │     SQLite      │ ──► Banco de Dados Relacional
      └───┬─────────┬───┘
          │         │ (Consultas SQL SELECT)
          ▼         ▼
     [Grafana]  [Metabase] ──► Séries Temporais, BI e Relatórios

```

---

## 2. Hardware e Pinagem (ESP32)

| Componente | Tipo | Pino ESP32 | Função no Sistema |
| --- | --- | --- | --- |
| **Potenciômetro 1** | Entrada Analógica (ADC) | `GPIO 34` | Simula a tensão de fase da rede elétrica ($0\text{ V}$ a $500\text{ V}$) |
| **Potenciômetro 2** | Entrada Analógica (ADC) | `GPIO 35` | Simula a demanda de carga ativa conectada ($0\text{ kW}$ a $200\text{ kW}$) |
| **Sensor DHT11** | Entrada Digital | `GPIO 27` | Mede temperatura ($^\circ\text{C}$) e umidade relativa ($\%$) da sala técnica |
| **LED Verde** | Saída Digital | `GPIO 19` | Indica operação normal alimentada pela rede elétrica (`REDE`) |
| **LED Vermelho** | Saída Digital | `GPIO 18` | Indica operação em modo bateria (`BATERIA`) ou pisca em bateria baixa |
| **Buzzer** | Saída Digital (PWM) | `GPIO 23` | Alarme sonoro quando autonomia $\le 20\%$ (silenciável via Bluetooth) |
| **Display LCD 16x2** | Barramento I2C | `GPIO 21 (SDA)` / `GPIO 22 (SCL)` | Exibe localmente o modo, tensão, frequência ($60\text{ Hz}$), bateria e corrente |

---

## 3. Protocolo Bluetooth Bidirecional

O ESP32 cria uma interface Bluetooth Serial (`UPS_Trifasica_ESP32`) operando com mensagens ASCII terminadas em quebra de linha (`\n`).

| Sentido | Comando / Mensagem | Descrição | Resposta do ESP32 |
| --- | --- | --- | --- |
| **App $\rightarrow$ ESP32** | `STATUS` | Consulta instantânea de todas as grandezas medidas | `OK;MODO=REDE;V=220.5;KW=45.0;BAT=98.2%;TEMP=28.0C` |
| **App $\rightarrow$ ESP32** | `MODO:BATERIA` | Força manualmente a comutação para bateria | `OK;MODO_ALTERADO=BATERIA (Manual)` |
| **App $\rightarrow$ ESP32** | `MODO:REDE` | Força manualmente o retorno para a rede | `OK;MODO_ALTERADO=REDE (Manual)` |
| **App $\rightarrow$ ESP32** | `MODO:AUTO` | Devolve o controle automático aos sensores | `OK;MODO_ALTERADO=AUTOMATICO (Sensores)` |
| **App $\rightarrow$ ESP32** | `ALARME:SILENCIAR` | Desativa o alerta sonoro do buzzer físico | `OK;ALARME=SILENCIADO` |
| **App $\rightarrow$ ESP32** | `LIMITE_TEMP:<val>` | Define o limiar de alerta térmico ($20^\circ\text{C}$ a $80^\circ\text{C}$) | `OK;LIMITE_TEMP=50.0` |
| **ESP32 $\rightarrow$ App** | `ALERTA;TEMP_ALTA=...` | Notificação assíncrona automática se $T > \text{limite}$ | Envio espontâneo a cada 5s enquanto durar a condição |
| **ESP32 $\rightarrow$ App** | `ERR:<CODIGO>:<MSG>` | Tratamento de falhas de sintaxe ou faixa | `ERR:CMD_INVALIDO`, `ERR:PARAM_INVALIDO`, `ERR:FORA_FAIXA`, `ERR:BUFFER_OVERFLOW` |

---

## 4. Estrutura do Repositório

```text
├── firmware/
│   └── ups_trifasica_esp32.ino   # Código-fonte completo do ESP32
├── docker/
│   └── docker-compose.yml        # Orquestração ThingsBoard, Node-RED, Grafana e Metabase
├── nodered/
│   └── flows.json                # Fluxo exportado (HTTP IN -> SQLite)
└── docs/
    └── relatorio_repa.pdf        # Relatório técnico no padrão REPA

```

---

## 5. Como Executar o Ambiente

1. **Subir os contêineres Docker:**
```bash
cd docker
docker compose up -d

```


2. **Acessar os serviços locais:**
* **ThingsBoard CE:** `http://localhost:8080`
* **Node-RED:** `http://localhost:1880`
* **Grafana:** `http://localhost:3000`
* **Metabase:** `http://localhost:3001`


3. **Gravar o firmware no ESP32:**
* Abrir `firmware/ups_trifasica_esp32.ino` na Arduino IDE, instalar as bibliotecas `PubSubClient`, `ArduinoJson`, `LiquidCrystal_I2C` e `DHT sensor library`, ajustar o IP do broker MQTT e fazer o upload.



```

---

# PARTE 2: Relatório Técnico no Padrão REPA

O padrão **REPA** organiza o relatório em quatro eixos claros: **R**esumo / Contextualização, **E**specificação / Metodologia, **P**rotótipo / Resultados e **A**nálise / Conclusão. Copie o texto abaixo para o seu editor (Word / Google Docs / LaTeX) e insira as capturas de tela nos locais indicados.

---

### TÍTULO: Sistema IoT para Monitoramento, Supervisão e Controle de UPS Trifásica

**Integrantes:** [Nome Completo 1], [Nome Completo 2], [Nome Completo 3]  
**Disciplina / Curso:** [Nome da Disciplina] — Escola Politécnica de Pernambuco (POLI/UPE)  
**Repositório GitHub:** [Link do GitHub]  
**Vídeo de Demonstração:** [Link do YouTube Não Listado / Google Drive]  

---

### 1. R — Resumo e Contextualização do Problema
Sistemas de alimentação ininterrupta (*Uninterruptible Power Supply* — UPS) trifásicos são equipamentos críticos responsáveis por manter cargas sensíveis em operação contínua diante de falhas, subtensões ou sobretensões na rede elétrica. A ausência de supervisão em tempo real e de registros históricos impede a detecção preventiva de degradação das baterias, sobrecargas de corrente e superaquecimento da sala técnica.

Este projeto desenvolveu uma solução completa de Internet das Coisas (IoT) capaz de: (i) adquirir grandezas elétricas e ambientais via microcontrolador ESP32; (ii) realizar cálculos trifásicos e atuação automática de proteção local; (iii) prover interface de diagnóstico e controle local via Bluetooth bidirecional com tratamento de erros; e (iv) transmitir telemetria via protocolo MQTT para uma arquitetura em contêineres Docker composta por ThingsBoard, Node-RED, SQLite, Grafana e Metabase.

---

### 2. E — Especificação Técnica e Metodologia

#### 2.1. Modelagem Matemática e Lógica de Controle
O firmware embarcado no ESP32 amostra as entradas a cada ciclo de execução e calcula as grandezas trifásicas considerando fator de potência $\text{FP} = 0{,}92$ e frequência nominal de $60\text{ Hz}$:
* **Potência Aparente ($S$):** $S\text{ (kVA)} = \frac{P\text{ (kW)}}{\text{FP}}$
* **Corrente de Linha ($I_L$):** $I_L\text{ (A)} = \frac{P\text{ (kW)} \times 1000}{\sqrt{3} \cdot V_L\text{ (V)} \cdot \text{FP}}$
* **Comutação Rede/Bateria:** Caso a tensão saia da faixa operacional ($200\text{ V} \le V_L \le 240\text{ V}$), o sistema transfere imediatamente a carga para o modo `BATERIA`. O retorno ao modo `REDE` ocorre somente após $10\text{ segundos}$ contínuos de estabilidade na faixa nominal, evitando chaveamentos intermitentes (*chattering*).
* **Autonomia da Bateria:** A energia armazenada (capacidade nominal de $600\text{ kWh}$) é decrementada proporcionalmente à carga ativa durante a operação em bateria ($\Delta E = P\text{ (kW)} \cdot \Delta t\text{ (h)}$). Quando a autonomia atinge $\le 20\%$, ativa-se o alarme sonoro e visual.

#### 2.2. Hardware e Interfaces I/O
* **Entradas Analógicas:** Dois potenciômetros lineares ligados aos canais ADC1 (`GPIO 34` e `GPIO 35`) simulam variações contínuas de tensão da rede ($0\text{–}500\text{ V}$) e potência ativa da carga ($0\text{–}200\text{ kW}$).
* **Entrada Digital:** Sensor `DHT11` (`GPIO 27`) realiza a aquisição digital de temperatura e umidade relativa.
* **Saídas Digitais e I2C:** LEDs indicadores (`GPIO 19` verde para rede, `GPIO 18` vermelho para bateria/alerta), transdutor piezoelétrico (`GPIO 23` para alarme sonoro) e display LCD $16\times 2$ com interface I2C (`0x27`) para visualização local.

#### 2.3. Protocolo Bluetooth Bidirecional
Foi implementado um protocolo textual sobre Bluetooth Classic SPP (`UPS_Trifasica_ESP32`) delimitado por `\n`, suportando comandos de leitura (`STATUS`), atuação (`MODO:REDE`, `MODO:BATERIA`, `MODO:AUTO`, `ALARME:SILENCIAR`), parametrização (`LIMITE_TEMP:<valor>`), alertas assíncronos espontâneos (`ALERTA;TEMP_ALTA=...`) e validação robusta contra comandos inexistentes (`ERR:CMD_INVALIDO`), parâmetros fora de faixa (`ERR:FORA_FAIXA`) e estouro de buffer (`ERR:BUFFER_OVERFLOW`).

#### 2.4. Pipeline de Dados e Infraestrutura Docker
O ESP32 publica um payload JSON a cada $2\text{ segundos}$ no tópico `v1/devices/me/telemetry` do broker MQTT do **ThingsBoard CE**. Na plataforma, uma *Rule Chain* encaminha cada telemetria via requisição HTTP POST (porta `1880`) para o **Node-RED**, que executa a inserção SQL na tabela `leituras_ups` de um banco **SQLite** (`/dados/ups.db`) compartilhado em volume Docker. A partir desse repositório persistente, o **Grafana** realiza consultas de séries temporais e o **Metabase** gera relatórios analíticos e agregações estatísticas.

---

### 3. P — Protótipo e Resultados Obtidos

*(Nota: Insira suas capturas de tela logo abaixo de cada subitem)*

1. **Montagem Física e Interface Local:** O protótipo em bancada demonstrou resposta imediata na transição entre modo `REDE` (LED verde aceso) e modo `BATERIA` (LED vermelho aceso e contagem regressiva de autonomia no LCD) ao variar o potenciômetro de tensão abaixo de $200\text{ V}$ ou acima de $240\text{ V}$.
   * *[Inserir Figura 1: Foto da bancada física com ESP32, potenciômetros, DHT11, LEDs, buzzer e LCD]*
2. **Comunicação Bluetooth Bidirecional:** Nos testes com terminal serial móvel, o comando `STATUS` retornou os valores instantâneos dos sensores, `MODO:BATERIA` e `ALARME:SILENCIAR` atuaram diretamente sobre o estado lógico e o buzzer físico, e entradas malformadas retornaram mensagens estruturadas de erro sem interromper o loop MQTT.
   * *[Inserir Figura 2: Print da tela do celular mostrando comandos enviados, respostas OK, alertas e tratamento ERR]*
3. **Supervisão em Tempo Real e Alarmes (ThingsBoard):** O dashboard apresentou medidores radiais (*gauges*), gráfico de séries temporais com três eixos Y independentes (`V`, `kW` e `A`) e tabela de alarmes disparando automaticamente via *Device Profile* sempre que `modo == BATERIA` ou `temperatura_c > 45`.
   * *[Inserir Figura 3: Print do Dashboard do ThingsBoard com gauges, gráfico multi-eixo e tabela de alarmes]*
4. **Persistência e Análise Histórica (Node-RED, SQLite, Grafana e Metabase):** O fluxo do Node-RED operou sem perda de pacotes, acumulando mais de $1.290$ registros estruturados no banco `ups.db`. Tanto o Grafana (séries temporais SQL) quanto o Metabase (exploração tabular e gráficos agregados) exibiram fielmente o histórico das operações.
   * *[Inserir Figura 4: Print do fluxo no Node-RED + painéis do Grafana e Metabase]*

---

### 4. A — Análise Crítica e Conclusão
A arquitetura desenvolvida atendeu integralmente aos requisitos funcionais e não funcionais propostos. A separação de responsabilidades entre **supervisão operacional imediata** (ThingsBoard), **integração desacoplada** (Node-RED + SQLite) e **análise histórica/BI** (Grafana e Metabase) mostrou-se altamente resiliente, garantindo que os dados históricos permanecessem íntegros mesmo diante de reinicializações da camada de visualização.

Como oportunidades de evolução futura para aplicação em campo industrial, destaca-se a substituição dos potenciômetros por sensores reais de tensão alternada (ZMPT101B) e corrente não invasivos (SCT-013) nas três fases, a implementação de criptografia TLS no transporte MQTT e a migração do armazenamento de SQLite para TimescaleDB ou InfluxDB em cenários de alta frequência de amostragem.

```
