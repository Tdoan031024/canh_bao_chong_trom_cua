#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>

const char* WIFI_SSID = "HUIT_GV";
const char* WIFI_PASS = "mku53t27";
const char* MQTT_HOST = "broker.hivemq.com";
const int   MQTT_PORT = 1883;

#define TOPIC_CONTROL "iot/power/control"
#define TOPIC_DATA    "iot/power/data"
#define TOPIC_ALERT   "iot/power/alert"

WiFiClient espClient;
PubSubClient mqtt(espClient);

#define RELAY_PIN 27
#define ACS_PIN   34
#define VREF            3.3
#define VOLTAGE_SUPPLY  220.0
#define POWER_FACTOR    0.9
#define MAX_POWER       1000.0
#define MIN_VALID_POWER 2.0

float sensitivity = 0.725;  
float zeroOffset = 2.50;
float energyKWh = 0.0;
bool relayState = false;
unsigned long lastRelayChangeTime = 0;
const unsigned long STABLE_DELAY_MS = 1000;

float filteredCurrent = 0.0;

void connectWiFi() {
  Serial.printf("🔌 Connecting WiFi %s ...\n", WIFI_SSID);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
  Serial.println("\n WiFi connected!");
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String msg;
  for (unsigned int i = 0; i < length; i++) msg += (char)payload[i];
  msg.trim();

  if (String(topic) == TOPIC_CONTROL) {
    if (msg.equalsIgnoreCase("ON")) {
      digitalWrite(RELAY_PIN, LOW);
      relayState = true;
      lastRelayChangeTime = millis();
      filteredCurrent = 0.0;
      mqtt.publish(TOPIC_ALERT, "Relay ON");
    } else if (msg.equalsIgnoreCase("OFF")) {
      digitalWrite(RELAY_PIN, HIGH);
      relayState = false;
      lastRelayChangeTime = millis();
      filteredCurrent = 0.0;
      delay(1500);
      calibrateZeroOffset();
      mqtt.publish(TOPIC_ALERT, "Relay OFF - Recalibrated");
    } else if (msg.startsWith("SENSITIVITY:")) {
      String senStr = msg.substring(12);
      sensitivity = senStr.toFloat();
      Serial.printf("🎯 Sensitivity updated to: %.3f V/A\n", sensitivity);
      filteredCurrent = 0.0;
      mqtt.publish(TOPIC_ALERT, ("Sensitivity: " + String(sensitivity)).c_str());
    } else if (msg.startsWith("ZEROOFF:")) {
      String offStr = msg.substring(8);
      zeroOffset = offStr.toFloat();
      Serial.printf("🎯 ZeroOffset updated to: %.3f V\n", zeroOffset);
      mqtt.publish(TOPIC_ALERT, ("ZeroOffset: " + String(zeroOffset)).c_str());
    }
  }
}

void connectMQTT() {
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(mqttCallback);
  while (!mqtt.connected()) {
    Serial.printf("Connecting MQTT...\n");
    if (mqtt.connect("ESP32_PowerMonitor")) {
      Serial.println("MQTT connected!");
      mqtt.subscribe(TOPIC_CONTROL);
    } else {
      Serial.printf("MQTT failed, rc=%d\n", mqtt.state());
      delay(2000);
    }
  }
}

void calibrateZeroOffset() {
  Serial.println("\n🔧 Calibrating zeroOffset (NO LOAD)...");
  const int samples = 3000;
  long rawSum = 0;
  for (int i = 0; i < samples; i++) {
    rawSum += analogRead(ACS_PIN);
    delayMicroseconds(300);
  }
  zeroOffset = (rawSum / (float)samples) * (VREF / 4095.0);
  Serial.printf("ZeroOffset = %.3f V\n", zeroOffset);
}

float readRMS() {
  if (millis() - lastRelayChangeTime < STABLE_DELAY_MS) {
    return 0.0;
  }

  float sumSq = 0.0;
  for (int i = 0; i < 1000; i++) {
    int raw = analogRead(ACS_PIN);
    float voltage = raw * (VREF / 4095.0);
    float current = (voltage - zeroOffset) / sensitivity;
    
    if (current < 0) current = 0;
    sumSq += current * current;
    delayMicroseconds(400);
  }
  float Irms = sqrt(sumSq / 1000.0);
  
  //Filter nhẹ hơn để phản hồi nhanh
  const float alpha = 0.5;
  filteredCurrent = alpha * Irms + (1 - alpha) * filteredCurrent;
  
  return filteredCurrent;
}

void setup() {
  Serial.begin(115200);
  pinMode(RELAY_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, HIGH);

  Serial.println("\n==========================================");
  Serial.println("ESP32 Power Monitor - Fine Tuned");
  Serial.println("Sensitivity: 0.725 V/A");
  Serial.println("==========================================\n");
  
  connectWiFi();
  connectMQTT();
  delay(2000);
  calibrateZeroOffset();
}

void loop() {
  if (!mqtt.connected()) connectMQTT();
  mqtt.loop();

  float Irms = readRMS();
  float power = VOLTAGE_SUPPLY * Irms * POWER_FACTOR;
  
  if (power < MIN_VALID_POWER) {
    power = 0;
    Irms = 0;
  }
  
  if (millis() - lastRelayChangeTime > STABLE_DELAY_MS) {
    energyKWh += power / 3600000.0;
  }

  if (power > MAX_POWER && relayState) {
    digitalWrite(RELAY_PIN, HIGH);
    relayState = false;
    lastRelayChangeTime = millis();
    mqtt.publish(TOPIC_ALERT, "⚠️ Overload! Relay OFF");
  }

  long rawSum = 0;
  for (int i = 0; i < 500; i++) {
    rawSum += analogRead(ACS_PIN);
    delayMicroseconds(100);
  }
  float avgVoltage = (rawSum / 500.0) * (VREF / 4095.0);
  float voltageDiff = avgVoltage - zeroOffset;

  char payload[300];
  snprintf(payload, sizeof(payload),
           "{\"I\":%.3f,\"P\":%.1f,\"kWh\":%.4f,\"Relay\":\"%s\",\"Sen\":%.3f,\"RawDiff\":%.3f}",
           Irms, power, energyKWh, relayState ? "ON" : "OFF", 
           sensitivity, voltageDiff);
  mqtt.publish(TOPIC_DATA, payload);
  
  Serial.printf("📤 I=%.3fA, P=%.1fW, Sen=%.3f, RawDiff=%.3fV\n", 
                Irms, power, sensitivity, voltageDiff);

  delay(1000);
}