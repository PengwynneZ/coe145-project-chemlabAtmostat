
#include <Wire.h>
#include <SPI.h>
#include <Adafruit_Sensor.h>
#include "Adafruit_BME680.h"
#include <WiFi.h>
#include "ESPAsyncWebServer.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

// Replace with your network credentials
const char* ssid = "Aya";
const char* password = "phainon1114";

// Local Webserver Credentials
const char* http_username = "lab_admin";
const char* http_password = "SecureChemPassword2026";

// Supabase Cloud REST API Configuration
const char* supabase_url = "https://qrtngyuyykjiaxaqylrt.supabase.co/rest/v1/";
const char* supabase_anon_key = "sb_publishable__uFy7lyYn9bI8__KIQIRnA_YCjd_L-X";

// Safety Threshold
const float GAS_SAFETY_THRESHOLD = 20.00; 

Adafruit_BME680 bme; // I2C

float temperature;
float humidity;
float pressure;
float gasResistance;
bool isAlertActive = false; 

AsyncWebServer server(80);
AsyncEventSource events("/events");

unsigned long lastTime = 0;  
unsigned long timerDelay = 10000;  // 10 seconds for responsive lab monitoring

// Worker function to push non-blocking cloud audit events into Supabase
void postLogToSupabase(String eventType, String details, float currentGas) {
  WiFiClientSecure client;
  client.setInsecure(); // Permits easy cloud connection over port 443 without pinning fingerprints
  
  HTTPClient http;
  http.begin(client, supabase_url);
  
  // Assemble headers required by Supabase API gateway
  http.addHeader("apikey", supabase_anon_key);
  http.addHeader("Authorization", "Bearer " + String(supabase_anon_key));
  http.addHeader("Content-Type", "application/json");
  http.addHeader("Prefer", "return=minimal");
  
  // Construct raw JSON payload string
  String jsonPayload = "{\"event_type\":\"" + eventType + 
                       "\",\"log_details\":\"" + details + 
                       "\",\"gas_reading\":" + String(currentGas) + "}";
                       
  int httpCode = http.POST(jsonPayload);
  
  if(httpCode > 0) {
    Serial.printf("[Supabase Sync] Log pushed. Status Code: %d\n", httpCode);
  } else {
    Serial.printf("[Supabase Sync] Error uploading log: %s\n", http.errorToString(httpCode).c_str());
  }
  http.end();
}

void getBME680Readings(){
  unsigned long endTime = bme.beginReading();
  if (endTime == 0) {
    Serial.println(F("Failed to begin reading :("));
    return;
  }
  if (!bme.endReading()) {
    Serial.println(F("Failed to complete reading :("));
    return;
  }
  temperature = bme.temperature;
  pressure = bme.pressure / 100.0;
  humidity = bme.humidity;
  gasResistance = bme.gas_resistance / 1000.0;
}

String processor(const String& var){
  getBME680Readings();
  if(var == "TEMPERATURE") return String(temperature);
  if(var == "HUMIDITY")    return String(humidity);
  if(var == "PRESSURE")    return String(pressure);
  if(var == "GAS")         return String(gasResistance);
  return "0";
}

// Raw HTML text block with dynamic CSS styling logic intact
const char index_html[] PROGMEM = R"===HTML(
<!DOCTYPE HTML><html>
<head>
  <title>CHEMLab Atmostat</title>
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <link rel="stylesheet" href="https://use.fontawesome.com/releases/v5.7.2/css/all.css">
  <style>
    html {font-family: Arial; display: inline-block; text-align: center;}
    p { font-size: 1.2rem;}
    body { margin: 0; background-color: #f4f6f9; transition: background-color 0.5s; }
    .topnav { overflow: hidden; background-color: #4B1D3F; color: white; font-size: 1.7rem; padding: 5px 0; transition: background-color 0.5s; }
    .content { padding: 20px; }
    .card { background-color: white; box-shadow: 2px 2px 12px 1px rgba(140,140,140,.5); padding: 15px; border-radius: 8px; transition: all 0.5s;}
    .cards { max-width: 700px; margin: 0 auto; display: grid; grid-gap: 2rem; grid-template-columns: repeat(auto-fit, minmax(300px, 1fr)); }
    .reading { font-size: 2.8rem; font-weight: bold; }
    .card.temperature { color: #0e7c7b; }
    .card.humidity { color: #17bebb; }
    .card.pressure { color: #3fca6b; }
    .card.gas { color: #d62246; }
    .alert-banner { background-color: #d62246; color: white; padding: 15px; font-size: 1.4rem; font-weight: bold; display: none; animation: blinker 1.2s linear infinite; }
    .topnav.hazard-bg { background-color: #721c24 !important; }
    .card.gas.hazard-card { background-color: #f8d7da !important; color: #721c24 !important; border: 2px solid #721c24; animation: flash-card 1.5s infinite; }
    @keyframes blinker { 50% { opacity: 0.4; } }
    @keyframes flash-card { 50% { border-color: transparent; box-shadow: 0 0 20px #d62246; } }
  </style>
</head>
<body>
  <div id="safety-alert" class="alert-banner">
    <i class="fas fa-exclamation-triangle"></i> ALERT: UNHEALTHY/EVAPORATED CHEMICAL VAPOR LEVELS DETECTED
  </div>
  <div id="main-nav" class="topnav">
    <h3>CHEMLab Atmostat</h3>
  </div>
  <div class="content">
    <div class="cards">
      <div class="card temperature">
        <h4><i class="fas fa-thermometer-half"></i> TEMPERATURE</h4><p><span class="reading"><span id="temp">%TEMPERATURE%</span> &deg;C</span></p>
      </div>
      <div class="card humidity">
        <h4><i class="fas fa-tint"></i> HUMIDITY</h4><p><span class="reading"><span id="hum">%HUMIDITY%</span> &percnt;</span></p>
      </div>
      <div class="card pressure">
        <h4><i class="fas fa-angle-double-down"></i> PRESSURE</h4><p><span class="reading"><span id="pres">%PRESSURE%</span> hPa</span></p>
      </div>
      <div id="gas-card" class="card gas">
        <h4><i class="fas fa-wind"></i> GAS RESISTANCE</h4><p><span class="reading"><span id="gas">%GAS%</span> K&ohm;</span></p>
      </div>
    </div>
  </div>
<script>
const checkLabAirQuality = (gasValue) => {
  const banner = document.getElementById("safety-alert");
  const nav = document.getElementById("main-nav");
  const gasCard = document.getElementById("gas-card");
  
  if (parseFloat(gasValue) < 20.00) {
    banner.style.display = "block";
    nav.classList.add("hazard-bg");
    gasCard.classList.add("hazard-card");
  } else {
    banner.style.display = "none";
    nav.classList.remove("hazard-bg");
    gasCard.classList.remove("hazard-card");
  }
};

window.onload = () => {
  checkLabAirQuality(document.getElementById("gas").innerText);
};

if (!!window.EventSource) {
 var source = new EventSource('/events');
 source.addEventListener('open', (e) => { console.log("Events Connected"); }, false);
 source.addEventListener('error', (e) => { if (e.target.readyState != EventSource.OPEN) console.log("Events Disconnected"); }, false);
 source.addEventListener('temperature', (e) => { document.getElementById("temp").innerHTML = e.data; }, false);
 source.addEventListener('humidity', (e) => { document.getElementById("hum").innerHTML = e.data; }, false);
 source.addEventListener('pressure', (e) => { document.getElementById("pres").innerHTML = e.data; }, false);
 source.addEventListener('gas', (e) => { 
    document.getElementById("gas").innerHTML = e.data; 
    checkLabAirQuality(e.data);
 }, false);
}
</script>
</body>
</html>)===HTML";

void setup() {
  Serial.begin(115200);

  WiFi.mode(WIFI_AP_STA);
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(1000);
    Serial.println("Setting as a Wi-Fi Station..");
  }
  Serial.print("Station IP Address: ");
  Serial.println(WiFi.localIP());

  if (!bme.begin()) {
    Serial.println(F("Could not find a valid BME680 sensor, check wiring!"));
    while (1);
  }
  
  bme.setTemperatureOversampling(BME680_OS_8X);
  bme.setHumidityOversampling(BME680_OS_2X);
  bme.setPressureOversampling(BME680_OS_4X);
  bme.setIIRFilterSize(BME680_FILTER_SIZE_3);
  bme.setGasHeater(320, 150);

  // SECURED ROOT HANDLER: Challenges the browser with basic HTTP Authentication
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
    if(!request->authenticate(http_username, http_password)) {
        return request->requestAuthentication(); 
    }
    request->send(200, "text/html", index_html, processor);
  });

  // Standard non-blocking Event Stream listener initialization
  events.onConnect([](AsyncEventSourceClient *client){
    if(client->lastId()){
      Serial.printf("Client reconnected! Last message ID that it got is: %u\n", client->lastId());
    }
    client->send("hello!", NULL, millis(), 10000);
  });

  server.addHandler(&events);
  server.begin();

  // Audit Log: Push system online status to Supabase table
  postLogToSupabase("SYSTEM_BOOT", "Chemlab Atmostat online and protecting workspace.", 0.00);
}

void loop() {
  if ((millis() - lastTime) > timerDelay) {
    getBME680Readings();
    
    Serial.printf("Temperature = %.2f ºC \n", temperature);
    Serial.printf("Humidity = %.2f %% \n", humidity);
    Serial.printf("Pressure = %.2f hPa \n", pressure);
    Serial.printf("Gas Resistance = %.2f KOhm \n", gasResistance);

    if (gasResistance < GAS_SAFETY_THRESHOLD) {
      if (!isAlertActive) {
        Serial.println(F("!! CRITICAL SECURITY ALERT: AIR CONCENTRATION THRESHOLD BREACHED !!"));
        postLogToSupabase("HAZARD_ALERT", "Air quality compromised. Volatile elements or fumes detected.", gasResistance);
        isAlertActive = true;
      }
    } else {
      if (isAlertActive) {
        Serial.println(F("System safe. Air environment returned to baseline parameters."));
        postLogToSupabase("HAZARD_CLEAR", "Lab room air concentration values cleared back to safety baseline.", gasResistance);
        isAlertActive = false;
      }
    }
    Serial.println();

    events.send("ping", NULL, millis());
    events.send(String(temperature).c_str(), "temperature", millis());
    events.send(String(humidity).c_str(), "humidity", millis());
    events.send(String(pressure).c_str(), "pressure", millis());
    events.send(String(gasResistance).c_str(), "gas", millis());
    
    lastTime = millis();
  }
}