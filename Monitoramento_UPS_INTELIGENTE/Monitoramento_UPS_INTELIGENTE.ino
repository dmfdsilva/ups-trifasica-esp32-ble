#include <WiFi.h>              // Conecta o ESP32 à rede Wi-Fi local para comunicação TCP/IP
#include <PubSubClient.h>      // Implementa o protocolo MQTT para envio de telemetria ao ThingsBoard
#include <ArduinoJson.h>       // Estrutura e serializa os dados dos sensores no formato JSON
#include <Wire.h>              // Gerencia o barramento de comunicação serial I2C (pinos SDA e SCL)
#include <LiquidCrystal_I2C.h> // Controla o display LCD 16x2 via I2C para exibição local dos dados
#include <DHT.h>               // Realiza a leitura digital de temperatura e umidade do sensor DHT11
#include <BLEDevice.h>         // Inicializa o hardware Bluetooth Low Energy (BLE) e sua visibilidade
#include <BLEServer.h>         // Cria o servidor GATT e gerencia conexões/desconexões com o celular
#include <BLEUtils.h>          // Fornece utilitários auxiliares para UUIDs, serviços e características BLE
#include <BLE2902.h>           // Adiciona o descritor CCCD (0x2902) para habilitar notificações (TX) no app
// =====================================================
// 1. CONFIGURAÇÕES DE REDE E THINGSBOARD
// =====================================================
const char WIFI_SSID[] = "M34_DM26";//"Apt24";
const char WIFI_PASSWORD[] = "Engie@2024";//"Apt191821!600mega";
const char* TB_SERVER = "172.18.90.92";//"192.168.0.124";
const int TB_PORT = 1883;
const char* TB_TOKEN = "Ymugo9Ozbyx3DYaoHIyC";
const char* TOPICO_TELEMETRIA = "v1/devices/me/telemetry";
const char* TOPICO_ATRIBUTOS = "v1/devices/me/attributes";
const char* GRUPO = "Grupo N - UPS Trifasica";
const char* LOCAL_BANCADA = "Laboratorio";
const char* FIRMWARE = "1.2.0-BLE";
// =====================================================
// 2. CONFIGURAÇÕES BLE (NORDIC UART SERVICE - NUS)
// =====================================================
#define SERVICE_UUID "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_UUID_RX "6E400002-B5A3-F393-E0A9-E50E24DCCA9E" // Celular -> ESP32
#define CHARACTERISTIC_UUID_TX "6E400003-B5A3-F393-E0A9-E50E24DCCA9E" // ESP32 -> Celular
BLEServer *pServer = NULL;
BLECharacteristic *pTxCharacteristic = NULL;
bool bleConectado = false;
// =====================================================
// 3. PINOS E OBJETOS DE HARDWARE
// =====================================================
#define POT_TENSAO 34
#define POT_CARGA 35
#define DHTPIN 27
#define DHTTYPE DHT11
#define LED_VERDE 19
#define LED_VERMELHO 18
#define BUZZER 23
DHT dht(DHTPIN, DHTTYPE);
LiquidCrystal_I2C lcd(0x27, 16, 2);
WiFiClient rede;
PubSubClient mqtt(rede);
// =====================================================
// 4. CONSTANTES E VARIÁVEIS DA UPS TRIFÁSICA
// =====================================================
const float FP = 0.92;
const float FREQUENCIA = 60.0;
const float TENSAO_MIN = 340.0;
const float TENSAO_MAX = 420.0;
const float CAPACIDADE_BATERIA = 600.0; // kWh
float tensaoRede = 0.0;
float cargaKW = 0.0;
float correnteA = 0.0;
float potenciaAparenteKVA = 0.0;
float temperatura = 0.0;
float umidade = 0.0;
float energiaBateria = CAPACIDADE_BATERIA;
float autonomiaPercent = 100.0;
bool alimentandoPorBateria = false;
bool modoManualBLE = false;
bool potForaDaFaixaAnterior = false; // Detecta quando o potenciômetro muda de faixa
bool alarmeBateriaBaixa = false;
bool alarmeSilenciado = false;
float limiteTemp = 45.0;
unsigned long tempoFaixaNormal = 0;
unsigned long ultimoTempo = 0;
unsigned long ultimoEnvioTB = 0;
const unsigned long INTERVALO_TB = 2000;
// =====================================================
// 5. FUNÇÕES DO PROTOCOLO BLE BIDIRECIONAL
// =====================================================
void enviarRespostaBLE(String mensagem) {
  Serial.println("[BLE TX] " + mensagem);
  if (bleConectado && pTxCharacteristic != NULL) {
    mensagem += "\n";
    pTxCharacteristic->setValue(mensagem.c_str());
    pTxCharacteristic->notify();
  }
}
void processarComandoBLE(String cmd) {
  cmd.trim(); // Remove \r, \n e espaços extras
  if (cmd.length() == 0) return;
  Serial.println("[BLE RX] " + cmd);
  // 1. Consulta de status instantâneo: STATUS
  if (cmd.equalsIgnoreCase("STATUS")) {
    String modoAtual = alimentandoPorBateria ? "BATERIA" : "REDE";
    String resp = "OK;MODO=" + modoAtual +
                  ";V=" + String(tensaoRede, 1) +
                  ";KW=" + String(cargaKW, 1) +
                  ";BAT=" + String(autonomiaPercent, 1) + "%" +
                  ";TEMP=" + String(temperatura, 1) + "C";
    enviarRespostaBLE(resp);
    return;
  }
  // 2. Controle de modo de operação: MODO:REDE | MODO:BATERIA | MODO:AUTO
  if (cmd.startsWith("MODO:") || cmd.startsWith("modo:")) {
    String param = cmd.substring(5);
    param.trim();
    param.toUpperCase();
    if (param == "BATERIA") {
      modoManualBLE = true;
      alimentandoPorBateria = true;
      alarmeSilenciado = false;
      enviarRespostaBLE("OK;MODO_ALTERADO=BATERIA");
    } else if (param == "REDE") {
      modoManualBLE = true;
      alimentandoPorBateria = false;
      alarmeSilenciado = false;
      enviarRespostaBLE("OK;MODO_ALTERADO=REDE");
    } else if (param == "AUTO") {
      modoManualBLE = false;
      enviarRespostaBLE("OK;MODO_ALTERADO=AUTOMATICO");
    } else {
      enviarRespostaBLE("ERR:PARAM_INVALIDO:Use MODO:REDE, MODO:BATERIA ou MODO:AUTO");
    }
    return;
  }
  // 3. Silenciar alarme sonoro: ALARME:SILENCIAR
  if (cmd.equalsIgnoreCase("ALARME:SILENCIAR")) {
    alarmeSilenciado = true;
    noTone(BUZZER);
    enviarRespostaBLE("OK;ALARME=SILENCIADO");
    return;
  }
  // 4. Ajuste de limite térmico: LIMITE_TEMP:<valor>
  if (cmd.startsWith("LIMITE_TEMP:") || cmd.startsWith("limite_temp:")) {
    String valorStr = cmd.substring(12);
    valorStr.trim();
    if (valorStr.length() == 0) {
      enviarRespostaBLE("ERR:PARAM_AUSENTE:Informe um valor ex LIMITE_TEMP:50");
      return;
    }
    float novoLimite = valorStr.toFloat();
    if (novoLimite < 20.0 || novoLimite > 80.0) {
      enviarRespostaBLE("ERR:FORA_FAIXA:Temperatura deve estar entre 20 e 80 C");
      return;
    }
    limiteTemp = novoLimite;
    enviarRespostaBLE("OK;LIMITE_TEMP=" + String(limiteTemp, 1));
    return;
  }
  // 5. Tratamento de comando inválido/desconhecido
  enviarRespostaBLE("ERR:CMD_INVALIDO:" + cmd);
}
// Callbacks de conexão/desconexão BLE
class ServidorBLECallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* pServer) {
    bleConectado = true;
    Serial.println("Cliente BLE conectado!");
  }
  void onDisconnect(BLEServer* pServer) {
    bleConectado = false;
    Serial.println("Cliente BLE desconectado. Reiniciando advertising...");
    BLEDevice::startAdvertising();
  }
};
// Callback de recebimento de dados escritos pelo app (iPhone/Android)
class CaracteristicaRXCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *pCharacteristic) {
    String rxValue = String(pCharacteristic->getValue().c_str());
    if (rxValue.length() > 0) {
      if (rxValue.length() > 120) {
        enviarRespostaBLE("ERR:BUFFER_OVERFLOW:Comando excedeu 120 caracteres");
      } else {
        processarComandoBLE(rxValue);
      }
    }
  }
};
void iniciarBLE() {
  BLEDevice::init("UPS_Trifasica_BLE");
  pServer = BLEDevice::createServer();
  pServer->setCallbacks(new ServidorBLECallbacks());
  BLEService *pService = pServer->createService(SERVICE_UUID);
  // Característica TX (Notificações do ESP32 para o Celular)
  pTxCharacteristic = pService->createCharacteristic(
    CHARACTERISTIC_UUID_TX,
    BLECharacteristic::PROPERTY_NOTIFY
  );
  pTxCharacteristic->addDescriptor(new BLE2902());
  // Característica RX (Comandos do Celular para o ESP32)
  BLECharacteristic *pRxCharacteristic = pService->createCharacteristic(
    CHARACTERISTIC_UUID_RX,
    BLECharacteristic::PROPERTY_WRITE |
    BLECharacteristic::PROPERTY_WRITE_NR
  );
  pRxCharacteristic->setCallbacks(new CaracteristicaRXCallbacks());
  pService->start();
  BLEAdvertising *pAdvertising = BLEDevice::getAdvertising();
  pAdvertising->addServiceUUID(SERVICE_UUID);
  pAdvertising->setScanResponse(true);
  BLEDevice::startAdvertising();
  Serial.println("BLE iniciado! Nome: UPS_Trifasica_BLE");
}
// =====================================================
// 6. CONEXÕES WI-FI E THINGSBOARD (MQTT)
// =====================================================
void conectarWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;
  Serial.printf("Conectando ao Wi-Fi %s", WIFI_SSID);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(300);
    Serial.print(".");
  }
  Serial.print("\nWi-Fi conectado! IP: ");
  Serial.println(WiFi.localIP());
}
void conectarThingsBoard() {
  while (!mqtt.connected()) {
    String id = "esp32-ups-" + String(random(0xffff), HEX);
    if (mqtt.connect(id.c_str(), TB_TOKEN, "")) {
      Serial.println("Conectado ao ThingsBoard!");
      char attr[128];
      snprintf(attr, sizeof(attr),
               "{\"grupo\":\"%s\",\"local\":\"%s\",\"firmware\":\"%s\"}",
               GRUPO, LOCAL_BANCADA, FIRMWARE);
      mqtt.publish(TOPICO_ATRIBUTOS, attr);
    } else {
      Serial.printf("Falha MQTT, rc=%d. Tentando novamente em 2s...\n", mqtt.state());
      delay(2000);
    }
  }
}
// =====================================================
// 7. SETUP
// =====================================================
void setup() {
  Serial.begin(115200);
  pinMode(LED_VERDE, OUTPUT);
  pinMode(LED_VERMELHO, OUTPUT);
  pinMode(BUZZER, OUTPUT);
  digitalWrite(LED_VERDE, LOW);
  digitalWrite(LED_VERMELHO, LOW);
  dht.begin();
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("UPS TRIFASICA");
  lcd.setCursor(0, 1);
  lcd.print("Iniciando BLE...");
  iniciarBLE();
  lcd.setCursor(0, 1);
  lcd.print("Conectando TB...");
  conectarWiFi();
  mqtt.setServer(TB_SERVER, TB_PORT);
  lcd.clear();
  ultimoTempo = millis();
}
// =====================================================
// 8. LOOP PRINCIPAL
// =====================================================
void loop() {
  if (WiFi.status() != WL_CONNECTED) conectarWiFi();
  if (!mqtt.connected()) conectarThingsBoard();
  mqtt.loop();
  // Leituras dos sensores analógicos e digitais
  tensaoRede = ((float)analogRead(POT_TENSAO) / 4095.0) * 500.0;
  cargaKW = ((float)analogRead(POT_CARGA) / 4095.0) * 200.0;
  float t = dht.readTemperature();
  float h = dht.readHumidity();
  if (!isnan(t)) temperatura = t;
  if (!isnan(h)) umidade = h;
  // Cálculo Trifásico
  if (tensaoRede > 1.0) {
    correnteA = (cargaKW * 1000.0) / (1.732 * tensaoRede * FP);
    potenciaAparenteKVA = cargaKW / FP;
  } else {
    correnteA = 0.0;
    potenciaAparenteKVA = 0.0;
  }
  bool alimentandoPorBateria = false;
  bool modoManualBLE = false;
  bool potForaDaFaixaAnterior = false; // Detecta quando o potenciômetro muda de faixa
  // Atualização dos LEDs
  digitalWrite(LED_VERDE, alimentandoPorBateria ? LOW : HIGH);
  digitalWrite(LED_VERMELHO, alimentandoPorBateria ? HIGH : LOW);
  // Cálculo de descarga e autonomia da bateria
  unsigned long agora = millis();
  float deltaHoras = (agora - ultimoTempo) / 3600000.0;
  ultimoTempo = agora;
  if (alimentandoPorBateria) {
    energiaBateria -= cargaKW * deltaHoras;
    if (energiaBateria < 0) energiaBateria = 0;
  }
  autonomiaPercent = (energiaBateria / CAPACIDADE_BATERIA) * 100.0;
  if (autonomiaPercent < 0) autonomiaPercent = 0;
  // Alarme sonoro de bateria baixa (<= 20%)
  alarmeBateriaBaixa = (autonomiaPercent <= 20.0);
  if (alarmeBateriaBaixa) {
    if (!alarmeSilenciado) {
      tone(BUZZER, 2000);
    } else {
      noTone(BUZZER);
    }
    digitalWrite(LED_VERMELHO, ((millis() / 500) % 2));
  } else {
    noTone(BUZZER);
    alarmeSilenciado = false;
  }
  // Atualização do LCD e envio de telemetria ao ThingsBoard a cada 2 segundos
  if (agora - ultimoEnvioTB >= INTERVALO_TB) {
    ultimoEnvioTB = agora;
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print(alimentandoPorBateria ? "BAT " : "RDE ");
    lcd.print((int)tensaoRede);
    lcd.print("V 60Hz");
    lcd.setCursor(0, 1);
    lcd.print("BAT:");
    lcd.print((int)autonomiaPercent);
    lcd.print("% ");
    if (alarmeBateriaBaixa) {
      lcd.print("ALERTA");
    } else {
      lcd.print((int)correnteA);
      lcd.print("A");
    }
    StaticJsonDocument<512> doc;
    doc["modo"] = alimentandoPorBateria ? "BATERIA" : "REDE";
    doc["tensao_v"] = round(tensaoRede * 10) / 10.0;
    doc["carga_kw"] = round(cargaKW * 10) / 10.0;
    doc["potencia_kva"] = round(potenciaAparenteKVA * 10) / 10.0;
    doc["corrente_a"] = round(correnteA * 10) / 10.0;
    doc["temperatura_c"] = round(temperatura * 10) / 10.0;
    doc["umidade_pct"] = round(umidade * 10) / 10.0;
    doc["energia_kwh"] = round(energiaBateria * 10) / 10.0;
    doc["autonomia_pct"] = round(autonomiaPercent * 10) / 10.0;
    doc["alarme_bateria"] = alarmeBateriaBaixa ? 1 : 0;
    char jsonBuffer[512];
    serializeJson(doc, jsonBuffer);
    mqtt.publish(TOPICO_TELEMETRIA, jsonBuffer);
    Serial.println(jsonBuffer);
  }
  // Alerta assíncrono BLE (ESP32 -> iPhone/Android) em caso de temperatura alta
  static unsigned long ultimoAlertaBLE = 0;
  if (temperatura > limiteTemp && !alarmeSilenciado && (agora - ultimoAlertaBLE > 5000)) {
    enviarRespostaBLE("ALERTA;TEMP_ALTA=" + String(temperatura, 1) + ";LIMITE=" + String(limiteTemp, 1));
    ultimoAlertaBLE = agora;
  }
  // Encaminha qualquer texto digitado no Serial Monitor (PC) direto para o celular (BLE)
  if (Serial.available()) {
    String msgSerial = Serial.readStringUntil('\n');
    msgSerial.trim();
    if (msgSerial.length() > 0) {
      enviarRespostaBLE("MSG_ESP32:" + msgSerial);
    }
  }
}