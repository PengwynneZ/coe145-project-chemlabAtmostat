/*********
  CHEMLAB ATMOSTAT - Supabase Cloud Architecture
  Tier 1: Edge Node (ESP32)
*********/

#include <Wire.h>
#include <SPI.h>
#include <Adafruit_Sensor.h>
#include "Adafruit_BME680.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>

// 1. Network Credentials
const char* ssid = "Redmi";
const char* password = "arlecchino123";

// 2. Supabase REST API Settings
const char* supabase_url = "https://qrtngyuyykjiaxaqylrt.supabase.co/rest/v1/sensor_logs";
const char* supabase_anon_key = "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJpc3MiOiJzdXBhYmFzZSIsInJlZiI6InFydG5neXV5eWtqaWF4YXF5bHJ0Iiwicm9sZSI6ImFub24iLCJpYXQiOjE3ODAyODU0NjksImV4cCI6MjA5NTg2MTQ2OX0.0nBPN1wmIxI3vtc_r10NwM2orcYVI-LPTKmNuNhxpCs";

// 3. System Parameters
const float GAS_SAFETY_THRESHOLD = 5.00; 
unsigned long lastTime = 0;  
unsigned long timerDelay = 5000;  

Adafruit_BME680 bme; // I2C

void setup() {
  Serial.begin(115200);

  // Connect to Wi-Fi
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  Serial.print("Connecting to Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(1000);
    Serial.print(".");
  }
  Serial.println("\nConnected to Wi-Fi!");
  Serial.print("Station IP Address: ");
  Serial.println(WiFi.localIP());

  // Initialize BME680 Sensor
  if (!bme.begin()) {
    Serial.println(F("Could not find a valid BME680 sensor, check your breadboard wiring!"));
    while (1);
  }
  
  // Set sensor oversampling and filter settings
  bme.setTemperatureOversampling(BME680_OS_8X);
  bme.setHumidityOversampling(BME680_OS_2X);
  bme.setPressureOversampling(BME680_OS_4X);
  bme.setIIRFilterSize(BME680_FILTER_SIZE_3);
  bme.setGasHeater(320, 150); // 320°C for 150ms
}

void loop() {
  if ((millis() - lastTime) > timerDelay) {
    
    // Perform Sensor Reading
    if (!bme.performReading()) {
      Serial.println(F("Failed to perform reading :("));
      return;
    }

    // Store readings in local variables
    float temperature = bme.temperature;
    float humidity = bme.humidity;
    float pressure = bme.pressure / 100.0;
    float gasResistance = bme.gas_resistance / 1000.0;

    Serial.printf("Temp: %.2f C | Hum: %.2f %% | Pres: %.2f hPa | Gas: %.2f KOhm\n", temperature, humidity, pressure, gasResistance);

    // Local Edge Safety Check
    if (gasResistance < GAS_SAFETY_THRESHOLD) {
      Serial.println(F("!! CRITICAL SECURITY ALERT: AIR CONCENTRATION THRESHOLD BREACHED !!"));
    }

    // Push to Cloud (Supabase) if WiFi is connected
    if(WiFi.status() == WL_CONNECTED){
      
      WiFiClientSecure *client = new WiFiClientSecure;
      client->setInsecure(); // Bypasses strict SSL cert validation for testing
      
      HTTPClient https;
      
      if (https.begin(*client, supabase_url)) {  
        
        // Add required Headers for Supabase Authentication
        https.addHeader("Content-Type", "application/json");
        https.addHeader("apikey", supabase_anon_key);
        https.addHeader("Authorization", "Bearer " + String(supabase_anon_key));
        https.addHeader("Prefer", "return=minimal"); 

        // Package data into JSON using ArduinoJson
        StaticJsonDocument<200> doc;
        doc["temperature"] = temperature;
        doc["humidity"] = humidity;
        doc["pressure"] = pressure;
        doc["gas_resistance"] = gasResistance;
        
        String requestBody;
        serializeJson(doc, requestBody);
        
        // Execute the POST request
        int httpResponseCode = https.POST(requestBody);
        
        if (httpResponseCode > 0) {
          Serial.print("Data successfully pushed to Supabase! HTTP Response code: ");
          Serial.println(httpResponseCode); // Expecting 201 (Created)
        } else {
          Serial.print("Error sending data. HTTP Error code: ");
          Serial.println(httpResponseCode);
        }
        
        https.end();
      } else {
        Serial.println("Unable to connect to Supabase URL.");
      }
      delete client;
    } else {
      Serial.println("WiFi Disconnected. Reconnecting...");
      WiFi.disconnect();
      WiFi.reconnect();
    }

    Serial.println("-----------------------------------------");
    lastTime = millis();
  }
}