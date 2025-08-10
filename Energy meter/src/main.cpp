#define BLYNK_TEMPLATE_ID "TMPL6r-sgG6Jr"
#define BLYNK_TEMPLATE_NAME "ENERGY METER"
#define BLYNK_AUTH_TOKEN "d4TkH2lr6kHvIgNEfmsxpFPIoqymWpw9"

#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <BlynkSimpleEsp32.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>          // Include ArduinoJson library
#include "certs.h"  // Your AWS IoT certificates

const char* ssid = "Galaxy M02sa5cf";
const char* password = "12345678";

const int voltagePin = 36;
const int currentPin = 39;
const int statusLEDPin = 2;  // GPIO2 (D2) for status LED

float voltage, current, power;
bool systemOn = true;  // System starts ON

LiquidCrystal_I2C lcd(0x27, 16, 2);
BlynkTimer timer;

// AWS IoT setup
WiFiClientSecure secureClient;
PubSubClient mqttClient(secureClient);
const char* aws_topic = "esp32/energy";
const char* command_topic = "esp32/commands";

// MQTT message callback — parses JSON command
void messageReceived(char* topic, byte* payload, unsigned int length) {
  String jsonString;
  for (unsigned int i = 0; i < length; i++) {
    jsonString += (char)payload[i];
  }
  jsonString.trim();

  Serial.print("Received JSON message: ");
  Serial.println(jsonString);

  StaticJsonDocument<200> doc;
  DeserializationError error = deserializeJson(doc, jsonString);
  if (error) {
    Serial.print("deserializeJson() failed: ");
    Serial.println(error.c_str());
    return;
  }

  const char* cmd = doc["command"];
  if (cmd == nullptr) {
    Serial.println("No 'command' field found in JSON");
    return;
  }

  String command = String(cmd);
  command.toUpperCase();

  if (command == "ON") {
    systemOn = true;
    digitalWrite(statusLEDPin, HIGH);
    Serial.println("System turned ON");
  } else if (command == "OFF") {
    systemOn = false;
    digitalWrite(statusLEDPin, LOW);
    Serial.println("System turned OFF");
  } else {
    Serial.print("Unknown command: ");
    Serial.println(command);
  }
}

// Send sensor data and system state to Blynk and AWS IoT
void sendData() {
  if (!systemOn) {
    Serial.println("System OFF: Not sending data.");
    return;
  }

  int rawVoltage = analogRead(voltagePin);
  int rawCurrent = analogRead(currentPin);

  voltage = rawVoltage * 3.3 / 4095.0;
  current = rawCurrent * 3.3 / 4095.0;
  power = voltage * current;

  Serial.printf("Voltage: %.2f V, Current: %.2f A, Power: %.2f W\n", voltage, current, power);

  // Send to Blynk
  Blynk.virtualWrite(V0, voltage);
  Blynk.virtualWrite(V1, current);
  Blynk.virtualWrite(V2, power);

  // Display on LCD
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.printf("Volt: %.2fV", voltage);
  lcd.setCursor(0, 1);
  lcd.printf("Curr: %.2fA", current);

  // Publish JSON data with state to AWS IoT
  if (mqttClient.connected()) {
    String payload = "{\"voltage\":" + String(voltage, 2) +
                     ",\"current\":" + String(current, 2) +
                     ",\"power\":" + String(power, 2) +
                     ",\"state\":\"ON\"}";
    mqttClient.publish(aws_topic, payload.c_str());
  }
}

void connectAWS() {
  secureClient.setCACert(AWS_ROOT_CA);
  secureClient.setCertificate(AWS_CERT_CRT);
  secureClient.setPrivateKey(AWS_CERT_PRIVATE);

  mqttClient.setServer(AWS_ENDPOINT, 8883);
  mqttClient.setCallback(messageReceived);

  while (!mqttClient.connected()) {
    Serial.print("Connecting to AWS IoT...");
    if (mqttClient.connect("ESP32Client")) {
      Serial.println("connected");
      mqttClient.subscribe(command_topic);
    } else {
      Serial.printf("failed (%s)\n", mqttClient.state());
      delay(2000);
    }
  }
}

void setup() {
  Serial.begin(9600);
  lcd.init();
  lcd.backlight();

  pinMode(voltagePin, INPUT);
  pinMode(currentPin, INPUT);
  pinMode(statusLEDPin, OUTPUT);
  digitalWrite(statusLEDPin, HIGH);  // LED ON - system active

  WiFi.begin(ssid, password);
  Serial.print("Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println(" connected");

  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, password);
  connectAWS();

  timer.setInterval(1000L, sendData);
}

void loop() {
  Blynk.run();
  timer.run();
  mqttClient.loop();
}
