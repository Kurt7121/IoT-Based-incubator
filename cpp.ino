#include <WiFi.h>
#include <WebServer.h>
#include <WebSocketsServer.h>
#include <DHT.h>

// ========== WIFI CREDENTIALS ==========
const char* ssid = "Fabria";
const char* password = "12345678";

// ========== PIN CONFIGURATION ==========
#define DHTPIN 4
#define DHTTYPE DHT11
#define RELAY_PIN 5

// ========== TEMPERATURE THRESHOLDS ==========
const float HIGH_TEMP_LIMIT = 38.0;    // Turn OFF heater if >= 38°C
const float LOW_TEMP_LIMIT = 35.0;     // Turn ON heater if <= 35°C

// ========== GLOBAL VARIABLES ==========
DHT dht(DHTPIN, DHTTYPE);
WebServer server(80);
WebSocketsServer webSocket = WebSocketsServer(81);

float temperature = 0.0;
float humidity = 0.0;
bool heaterState = false;
unsigned long lastSensorRead = 0;

// ========== FUNCTION DECLARATIONS ==========
void readSensorAndControl();
void broadcastData();
void webSocketEvent(uint8_t num, WStype_t type, uint8_t* payload, size_t length);

// ========== HTML DASHBOARD ==========
const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0, user-scalable=no">
    <title>Incubator IoT Dashboard</title>
    <script src="https://cdn.jsdelivr.net/npm/chart.js"></script>
    <script src="https://cdn.socket.io/4.5.0/socket.io.min.js"></script>
    <style>
        * { margin: 0; padding: 0; box-sizing: border-box; font-family: 'Segoe UI', sans-serif; }
        body { background: linear-gradient(135deg, #0a0f1e 0%, #0c1222 100%); min-height: 100vh; padding: 20px; }
        .container { max-width: 1400px; margin: 0 auto; }
        .header { text-align: center; margin-bottom: 40px; }
        .header h1 { font-size: 2.2rem; background: linear-gradient(135deg, #ffffff, #00c6fb); -webkit-background-clip: text; background-clip: text; color: transparent; }
        .header p { color: #6c86a3; margin-top: 8px; }
        .dashboard-grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(280px, 1fr)); gap: 24px; margin-bottom: 30px; }
        .card { background: rgba(18, 25, 45, 0.7); backdrop-filter: blur(10px); border-radius: 28px; padding: 24px; border: 1px solid rgba(0, 198, 251, 0.2); transition: transform 0.2s ease; }
        .card:hover { transform: translateY(-5px); border-color: rgba(0, 198, 251, 0.5); }
        .card-title { font-size: 0.9rem; text-transform: uppercase; letter-spacing: 2px; color: #8eaccf; margin-bottom: 16px; }
        .gauge { text-align: center; }
        .gauge-value { font-size: 3.5rem; font-weight: 700; }
        .gauge-unit { font-size: 1rem; color: #8eaccf; }
        .temp-normal { color: #2ecc71; text-shadow: 0 0 10px #2ecc7180; }
        .temp-warning { color: #f39c12; text-shadow: 0 0 10px #f39c1280; }
        .temp-danger { color: #e74c3c; text-shadow: 0 0 10px #e74c3c80; }
        .humidity-color { color: #3498db; text-shadow: 0 0 10px #3498db80; }
        .heater-indicator { display: flex; align-items: center; gap: 12px; margin-top: 10px; }
        .heater-icon { width: 48px; height: 48px; border-radius: 50%; background: #2c3e50; transition: all 0.2s; display: flex; align-items: center; justify-content: center; font-size: 24px; }
        .heater-icon.on { background: #e74c3c; box-shadow: 0 0 20px #e74c3c; }
        .heater-icon.off { background: #2c3e50; box-shadow: none; }
        .heater-text { font-weight: 600; font-size: 1.2rem; }
        .status-badge { display: inline-block; padding: 6px 14px; border-radius: 40px; font-size: 0.8rem; font-weight: 600; margin-top: 12px; }
        .status-normal { background: #2ecc7122; color: #2ecc71; border: 1px solid #2ecc71; }
        .status-warning { background: #f39c1222; color: #f39c12; border: 1px solid #f39c12; }
        .status-danger { background: #e74c3c22; color: #e74c3c; border: 1px solid #e74c3c; }
        .chart-card { grid-column: span 2; }
        canvas { max-height: 300px; width: 100%; }
        .alert-bar { background: #e74c3c22; border-left: 4px solid #e74c3c; padding: 12px 20px; border-radius: 12px; margin-top: 20px; color: #ff8a7a; display: none; }
        @media (max-width: 768px) { .gauge-value { font-size: 2.2rem; } .card { padding: 18px; } .chart-card { grid-column: span 1; } }
        footer { text-align: center; color: #3a506c; margin-top: 40px; font-size: 0.8rem; }
        .conn-status { position: fixed; bottom: 20px; right: 20px; background: #1e2a44; padding: 8px 16px; border-radius: 20px; font-size: 12px; z-index: 1000; }
    </style>
</head>
<body>
<div class="container">
    <div class="header">
        <h1>🥚 Smart Incubator Pro</h1>
        <p>Real-time monitoring | Automatic temperature control | WebSocket live data</p>
    </div>
    <div class="dashboard-grid">
        <div class="card">
            <div class="card-title">🌡️ CURRENT TEMPERATURE</div>
            <div class="gauge">
                <span class="gauge-value" id="tempValue">--</span>
                <span class="gauge-unit">°C</span>
            </div>
            <div id="tempStatusBadge" class="status-badge status-normal">Normal</div>
        </div>
        <div class="card">
            <div class="card-title">💧 HUMIDITY</div>
            <div class="gauge">
                <span class="gauge-value humidity-color" id="humValue">--</span>
                <span class="gauge-unit">%</span>
            </div>
            <div style="margin-top: 12px; font-size:0.8rem; color:#8eaccf;">Optimal: 45-60%</div>
        </div>
        <div class="card">
            <div class="card-title">🔥 HEATER STATUS</div>
            <div class="heater-indicator">
                <div class="heater-icon off" id="heaterIcon">🔥</div>
                <span class="heater-text" id="heaterStatusText">OFF</span>
            </div>
            <div style="font-size:0.75rem; color:#6c86a3; margin-top:10px;">
                Auto: >38°C → OFF &nbsp;|&nbsp; ≤35°C → ON
            </div>
        </div>
        <div class="card">
            <div class="card-title">🎛️ SYSTEM MODE</div>
            <div class="gauge-value" id="systemStatus" style="font-size:1.8rem;">--</div>
            <div id="systemDesc" style="font-size:0.8rem; color:#aaa;">Monitoring...</div>
        </div>
    </div>
    <div class="card chart-card">
        <div class="card-title">📈 LIVE TEMPERATURE HISTORY</div>
        <canvas id="tempChart"></canvas>
    </div>
    <div id="alertBox" class="alert-bar">⚠️ HIGH TEMPERATURE WARNING! Exceeds 38°C. Heater turned OFF.</div>
    <footer>ESP32 | DHT11 | Automatic Incubator Controller | Relay Controlled Heater</footer>
</div>
<div class="conn-status" id="connStatus">Connecting...</div>
<script>
    const socket = io();
    let ctx = document.getElementById('tempChart').getContext('2d');
    let chart;
    function initChart() {
        chart = new Chart(ctx, {
            type: 'line',
            data: { labels: [], datasets: [{ label: 'Temperature (°C)', data: [], borderColor: '#00c6fb', backgroundColor: 'rgba(0,198,251,0.1)', borderWidth: 3, pointRadius: 4, pointBackgroundColor: '#00c6fb', tension: 0.3, fill: true }] },
            options: { responsive: true, maintainAspectRatio: true, plugins: { legend: { labels: { color: '#fff' } } }, scales: { y: { grid: { color: '#1e2a44' }, title: { display: true, text: '°C', color: '#aaa' } }, x: { grid: { color: '#1e2a44' }, ticks: { color: '#ccc' } } } }
        });
    }
    function updateDashboard(data) {
        let temp = data.temp;
        let tempElem = document.getElementById('tempValue');
        tempElem.innerText = temp.toFixed(1);
        tempElem.className = 'gauge-value';
        if (temp >= 38) tempElem.classList.add('temp-danger');
        else if (temp > 35) tempElem.classList.add('temp-warning');
        else tempElem.classList.add('temp-normal');
        let badge = document.getElementById('tempStatusBadge');
        if (temp >= 38) { badge.innerText = '🔥 High Temperature'; badge.className = 'status-badge status-danger'; document.getElementById('alertBox').style.display = 'block'; }
        else if (temp > 35) { badge.innerText = '⚠️ Warning Zone'; badge.className = 'status-badge status-warning'; document.getElementById('alertBox').style.display = 'none'; }
        else { badge.innerText = '✅ Normal'; badge.className = 'status-badge status-normal'; document.getElementById('alertBox').style.display = 'none'; }
        document.getElementById('humValue').innerText = data.hum.toFixed(1);
        let heaterOn = data.heater;
        let icon = document.getElementById('heaterIcon');
        let heaterText = document.getElementById('heaterStatusText');
        if (heaterOn) { icon.className = 'heater-icon on'; heaterText.innerText = 'ON (Heating)'; heaterText.style.color = '#e74c3c'; }
        else { icon.className = 'heater-icon off'; heaterText.innerText = 'OFF (Idle)'; heaterText.style.color = '#8eaccf'; }
        let sysDiv = document.getElementById('systemStatus');
        let sysDesc = document.getElementById('systemDesc');
        if (temp >= 38) { sysDiv.innerText = '🛑 COOLING'; sysDiv.style.color = '#3498db'; sysDesc.innerText = 'Heater OFF - Too hot'; }
        else if (temp > 35) { sysDiv.innerText = '⚡ STANDBY'; sysDiv.style.color = '#f39c12'; sysDesc.innerText = 'Maintaining temperature'; }
        else { sysDiv.innerText = '🔥 HEATING'; sysDiv.style.color = '#e74c3c'; sysDesc.innerText = 'Heater ON - Warming up'; }
        let now = new Date().toLocaleTimeString();
        if (chart.data.labels.length > 20) { chart.data.labels.shift(); chart.data.datasets[0].data.shift(); }
        chart.data.labels.push(now); chart.data.datasets[0].data.push(temp); chart.update();
        document.getElementById('connStatus').innerHTML = '✅ Connected'; document.getElementById('connStatus').style.color = '#2ecc71';
    }
    socket.on('sensorData', (data) => { updateDashboard(data); });
    socket.on('connect', () => { document.getElementById('connStatus').innerHTML = '✅ Connected'; document.getElementById('connStatus').style.color = '#2ecc71'; });
    socket.on('disconnect', () => { document.getElementById('connStatus').innerHTML = '❌ Disconnected'; document.getElementById('connStatus').style.color = '#e74c3c'; });
    socket.on('connect_error', () => { document.getElementById('connStatus').innerHTML = '❌ Connection Error'; document.getElementById('connStatus').style.color = '#e74c3c'; });
    window.onload = () => { initChart(); };
</script>
</body>
</html>
)rawliteral";

// ========== SETUP ==========
void setup() {
    Serial.begin(115200);
    delay(1000);
    
    pinMode(RELAY_PIN, OUTPUT);
    digitalWrite(RELAY_PIN, LOW);  // Start OFF
    dht.begin();

    Serial.println("=========================================");
    Serial.println("🥚 SMART INCUBATOR PRO (NC Connection Fix)");
    Serial.println("=========================================");
    Serial.println("REVERSED LOGIC for NC terminal");
    Serial.println("");
    Serial.print("HIGH TEMP LIMIT: ");
    Serial.print(HIGH_TEMP_LIMIT);
    Serial.println("°C -> Heater OFF");
    Serial.print("LOW TEMP LIMIT: ");
    Serial.print(LOW_TEMP_LIMIT);
    Serial.println("°C -> Heater ON");
    Serial.println("=========================================");
    
    Serial.print("Connecting to WiFi");
    WiFi.begin(ssid, password);
    
    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 30) {
        delay(500);
        Serial.print(".");
        attempts++;
    }
    
    if (WiFi.status() == WL_CONNECTED) {
        Serial.println("\n✅ WiFi connected!");
        Serial.print("📡 IP: ");
        Serial.println(WiFi.localIP());
    } else {
        Serial.println("\n❌ WiFi failed!");
        return;
    }

    server.on("/", []() {
        server.send(200, "text/html", index_html);
    });
    server.begin();
    webSocket.begin();
    webSocket.onEvent(webSocketEvent);

    Serial.print("👉 http://");
    Serial.println(WiFi.localIP());
    Serial.println("=========================================");
}

// ========== LOOP ==========
void loop() {
    server.handleClient();
    webSocket.loop();

    if (millis() - lastSensorRead > 2000) {
        lastSensorRead = millis();
        readSensorAndControl();
        broadcastData();
    }
}

// ========== READ SENSOR AND CONTROL (REVERSED FOR NC) ==========
void readSensorAndControl() {
    float newTemp = dht.readTemperature();
    float newHum = dht.readHumidity();

    if (isnan(newTemp) || isnan(newHum)) {
        Serial.println("⚠️ DHT11 error!");
        return;
    }

    temperature = newTemp;
    humidity = newHum;

    // REVERSED LOGIC: Kay ang bulb naa sa NC terminal
    // LOW = OFF, HIGH = ON (bali sa normal)
    
    if (temperature >= HIGH_TEMP_LIMIT) {
        digitalWrite(RELAY_PIN, LOW);   // LOW = OFF ang bulb
        heaterState = false;
        Serial.printf("🔥 %.1f°C -> HEATER OFF (Bulb PALONG)\n", temperature);
    } 
    else if (temperature <= LOW_TEMP_LIMIT) {
        digitalWrite(RELAY_PIN, HIGH);  // HIGH = ON ang bulb
        heaterState = true;
        Serial.printf("❄️ %.1f°C -> HEATER ON (Bulb SIGA)\n", temperature);
    }
    else {
        Serial.printf("✅ %.1f°C -> No change (Heater %s)\n", temperature, heaterState ? "ON" : "OFF");
    }
}

// ========== BROADCAST DATA ==========
void broadcastData() {
    String json = "{\"temp\":" + String(temperature, 1) + ",\"hum\":" + String(humidity, 1) + ",\"heater\":" + (heaterState ? "true" : "false") + "}";
    webSocket.broadcastTXT(json);
}

// ========== WEBSOCKET EVENT ==========        
void webSocketEvent(uint8_t num, WStype_t type, uint8_t* payload, size_t length) {
    if (type == WStype_CONNECTED) {
        Serial.printf("Client %d connected\n", num);
        String json = "{\"temp\":" + String(temperature, 1) + ",\"hum\":" + String(humidity, 1) + ",\"heater\":" + (heaterState ? "true" : "false") + "}";
        webSocket.sendTXT(num, json);
    }
}