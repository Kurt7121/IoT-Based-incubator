#include <WiFi.h>
#include <WebServer.h>
#include <WebSocketsServer.h>
#include <DHT.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>  // Built-in sa ESP32, dili na need mag-install

// ========== WIFI CREDENTIALS ==========
const char* ssid = "Fabria";
const char* password = "12345678";

// ========== SUPABASE CREDENTIALS ==========
const char* supabaseUrl = "https://wcjbteiuuptyikxluxjp.supabase.co";  // Ilisi
const char* supabaseKey = "sb_publishable_bx07OvxWtzRJFUK-bcTftQ_BnkFXzUT";  // Ilisi

// ========== PIN CONFIGURATION ==========
#define DHTPIN 4
#define DHTTYPE DHT11
#define RELAY_PIN 5

// ========== TEMPERATURE THRESHOLDS ==========
const float HIGH_TEMP_LIMIT = 38.0;
const float LOW_TEMP_LIMIT = 35.0;

// ========== GLOBAL VARIABLES ==========
DHT dht(DHTPIN, DHTTYPE);
WebServer server(80);
WebSocketsServer webSocket = WebSocketsServer(81);

float temperature = 0.0;
float humidity = 0.0;
bool heaterState = false;
unsigned long lastSensorRead = 0;
unsigned long lastSupabaseSync = 0;

// ========== FUNCTION DECLARATIONS ==========
void readSensorAndControl();
void broadcastData();
void webSocketEvent(uint8_t num, WStype_t type, uint8_t* payload, size_t length);
void sendToSupabase();
void updateSupabaseStatus();

// ========== HTML DASHBOARD (with Supabase Realtime) ==========
const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0, user-scalable=no">
    <title>Incubator IoT - Supabase Realtime</title>
    <script src="https://cdn.jsdelivr.net/npm/chart.js"></script>
    <script src="https://cdn.jsdelivr.net/npm/@supabase/supabase-js@2"></script>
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
        .gauge-value { font-size: 3.5rem; font-weight: 700; }
        .gauge-unit { font-size: 1rem; color: #8eaccf; }
        .temp-normal { color: #2ecc71; text-shadow: 0 0 10px #2ecc7180; }
        .temp-warning { color: #f39c12; text-shadow: 0 0 10px #f39c1280; }
        .temp-danger { color: #e74c3c; text-shadow: 0 0 10px #e74c3c80; }
        .humidity-color { color: #3498db; text-shadow: 0 0 10px #3498db80; }
        .led-indicator { display: flex; align-items: center; gap: 12px; margin-top: 10px; background: rgba(0,0,0,0.3); padding: 8px 12px; border-radius: 60px; justify-content: center; }
        .led-bulb { width: 48px; height: 48px; border-radius: 50%; background: #2c3e50; transition: all 0.2s; }
        .led-bulb.on { background: #f1c40f; box-shadow: 0 0 20px #f1c40f; }
        .led-bulb.off { background: #2c3e50; box-shadow: none; }
        .led-text { font-weight: 600; font-size: 1.2rem; }
        .status-badge { display: inline-block; padding: 6px 14px; border-radius: 40px; font-size: 0.8rem; font-weight: 600; margin-top: 12px; }
        .status-normal { background: #2ecc7122; color: #2ecc71; border: 1px solid #2ecc71; }
        .status-warning { background: #f39c1222; color: #f39c12; border: 1px solid #f39c12; }
        .status-danger { background: #e74c3c22; color: #e74c3c; border: 1px solid #e74c3c; }
        .chart-card { grid-column: span 2; }
        canvas { max-height: 300px; width: 100%; }
        .alert-bar { background: #e74c3c22; border-left: 4px solid #e74c3c; padding: 12px 20px; border-radius: 12px; margin-top: 20px; color: #ff8a7a; display: none; }
        .history-controls { display: flex; gap: 10px; margin-bottom: 20px; flex-wrap: wrap; justify-content: center; }
        .history-btn { background: #1e2a44; border: 1px solid #00c6fb; padding: 8px 20px; border-radius: 40px; color: white; cursor: pointer; transition: 0.2s; }
        .history-btn:hover { background: #00c6fb; color: #0a0f1e; }
        .history-btn.active { background: #00c6fb; color: #0a0f1e; }
        footer { text-align: center; color: #3a506c; margin-top: 40px; font-size: 0.8rem; }
        .conn-status { position: fixed; bottom: 20px; right: 20px; background: #1e2a44; padding: 8px 16px; border-radius: 20px; font-size: 12px; z-index: 1000; }
        @media (max-width: 768px) { .gauge-value { font-size: 2.2rem; } .card { padding: 18px; } .chart-card { grid-column: span 1; } }
    </style>
</head>
<body>
<div class="container">
    <div class="header">
        <h1>🥚 Smart Incubator Pro</h1>
        <p>Supabase Realtime | Auto: ≥38°C = OFF | ≤35°C = ON</p>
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
            <div class="card-title">💡 LED / HEATER STATUS</div>
            <div class="led-indicator">
                <div class="led-bulb off" id="ledBulb"></div>
                <span class="led-text" id="ledStatusText">OFF</span>
            </div>
            <div style="font-size:0.75rem; color:#6c86a3; margin-top:10px; text-align:center;">
                🔥 ≥38°C → LED OFF &nbsp;|&nbsp; ❄️ ≤35°C → LED ON
            </div>
        </div>
        <div class="card">
            <div class="card-title">🎛️ SYSTEM MODE</div>
            <div class="gauge-value" id="systemStatus" style="font-size:1.8rem;">--</div>
            <div id="systemDesc" style="font-size:0.8rem; color:#aaa;">Monitoring...</div>
        </div>
    </div>

    <div class="history-controls">
        <button class="history-btn active" onclick="loadHistory('hour')">Last Hour</button>
        <button class="history-btn" onclick="loadHistory('day')">Last 24 Hours</button>
        <button class="history-btn" onclick="loadHistory('week')">Last 7 Days</button>
        <button class="history-btn" onclick="loadHistory('all')">All Time</button>
    </div>

    <div class="card chart-card">
        <div class="card-title">📈 TEMPERATURE HISTORY</div>
        <canvas id="tempChart"></canvas>
    </div>

    <div id="alertBox" class="alert-bar">⚠️ HIGH TEMPERATURE WARNING! Exceeds 38°C. LED forced OFF.</div>
    <footer>ESP32 | DHT11 | Supabase Realtime Database | Data stored permanently</footer>
</div>
<div class="conn-status" id="connStatus">Connecting to Supabase...</div>

<script>
    // ========== SUPABASE CONFIGURATION ==========
    const SUPABASE_URL = "YOUR_SUPABASE_URL";  // Ilisi sa imong Supabase URL
    const SUPABASE_ANON_KEY = "YOUR_SUPABASE_ANON_KEY";  // Ilisi sa imong anon key
    
    const supabase = supabaseCreateClient(SUPABASE_URL, SUPABASE_ANON_KEY);
    let chart = null;

    function initChart() {
        const ctx = document.getElementById('tempChart').getContext('2d');
        chart = new Chart(ctx, {
            type: 'line',
            data: { labels: [], datasets: [{ label: 'Temperature (°C)', data: [], borderColor: '#00c6fb', backgroundColor: 'rgba(0,198,251,0.1)', borderWidth: 3, pointRadius: 4, pointBackgroundColor: '#00c6fb', tension: 0.3, fill: true }] },
            options: { responsive: true, maintainAspectRatio: true, plugins: { legend: { labels: { color: '#fff' } } }, scales: { y: { grid: { color: '#1e2a44' }, title: { display: true, text: '°C', color: '#aaa' }, min: 30, max: 45 }, x: { grid: { color: '#1e2a44' }, ticks: { color: '#ccc' } } } }
        });
    }

    function updateDashboard(temp, hum, ledState) {
        let tempElem = document.getElementById('tempValue');
        tempElem.innerText = temp.toFixed(1);
        tempElem.className = 'gauge-value';
        if (temp >= 38) tempElem.classList.add('temp-danger');
        else if (temp > 35) tempElem.classList.add('temp-warning');
        else tempElem.classList.add('temp-normal');
        
        let badge = document.getElementById('tempStatusBadge');
        let alertBox = document.getElementById('alertBox');
        if (temp >= 38) {
            badge.innerText = '🔥 High Temperature - LED OFF';
            badge.className = 'status-badge status-danger';
            alertBox.style.display = 'block';
        } else if (temp > 35) {
            badge.innerText = '⚠️ Warning Zone (35-38°C)';
            badge.className = 'status-badge status-warning';
            alertBox.style.display = 'none';
        } else {
            badge.innerText = '✅ Normal - LED ON';
            badge.className = 'status-badge status-normal';
            alertBox.style.display = 'none';
        }
        
        document.getElementById('humValue').innerText = hum.toFixed(1);
        
        let ledBulb = document.getElementById('ledBulb');
        let ledText = document.getElementById('ledStatusText');
        if (ledState) {
            ledBulb.classList.add('on');
            ledBulb.classList.remove('off');
            ledText.innerText = 'ON (Heating)';
            ledText.style.color = '#f39c12';
        } else {
            ledBulb.classList.add('off');
            ledBulb.classList.remove('on');
            ledText.innerText = 'OFF (Idle)';
            ledText.style.color = '#8eaccf';
        }
        
        let sysDiv = document.getElementById('systemStatus');
        let sysDesc = document.getElementById('systemDesc');
        if (temp >= 38) {
            sysDiv.innerText = '🛑 COOLING';
            sysDiv.style.color = '#3498db';
            sysDesc.innerText = 'LED OFF - Too hot (≥38°C)';
        } else if (temp <= 35) {
            sysDiv.innerText = '🔥 HEATING';
            sysDiv.style.color = '#e74c3c';
            sysDesc.innerText = 'LED ON - Warming up (≤35°C)';
        } else {
            sysDiv.innerText = '⚡ STANDBY';
            sysDiv.style.color = '#f39c12';
            sysDesc.innerText = 'Maintaining temperature (35-38°C)';
        }
        
        document.getElementById('connStatus').innerHTML = '✅ Live from ESP32';
        document.getElementById('connStatus').style.color = '#2ecc71';
    }

    async function loadHistory(period) {
        document.getElementById('connStatus').innerHTML = '📊 Loading history...';
        
        let query = supabase.from('incubator_readings').select('*').order('created_at', { ascending: true });
        let now = new Date();
        
        if (period === 'hour') {
            let hourAgo = new Date(now.getTime() - 60 * 60 * 1000);
            query = query.gte('created_at', hourAgo.toISOString());
        } else if (period === 'day') {
            let dayAgo = new Date(now.getTime() - 24 * 60 * 60 * 1000);
            query = query.gte('created_at', dayAgo.toISOString());
        } else if (period === 'week') {
            let weekAgo = new Date(now.getTime() - 7 * 24 * 60 * 60 * 1000);
            query = query.gte('created_at', weekAgo.toISOString());
        }
        
        let { data, error } = await query.limit(500);
        
        if (error) {
            console.error('Error loading history:', error);
            document.getElementById('connStatus').innerHTML = '❌ Error loading';
            return;
        }
        
        if (data && data.length > 0) {
            let labels = data.map(d => new Date(d.created_at).toLocaleTimeString());
            let temps = data.map(d => d.temperature);
            
            chart.data.labels = labels;
            chart.data.datasets[0].data = temps;
            chart.update();
            
            document.querySelectorAll('.history-btn').forEach(btn => btn.classList.remove('active'));
            event.target.classList.add('active');
            
            document.getElementById('connStatus').innerHTML = `📊 Showing ${data.length} records`;
        } else {
            document.getElementById('connStatus').innerHTML = '⚠️ No data for this period';
        }
    }

    async function subscribeToRealtime() {
        let { data: statusData } = await supabase.from('incubator_status').select('*').eq('id', 1).single();
        if (statusData) {
            updateDashboard(statusData.temperature, statusData.humidity, statusData.led_state);
        }
        
        supabase.channel('incubator_channel')
            .on('postgres_changes', { event: 'UPDATE', schema: 'public', table: 'incubator_status' }, (payload) => {
                let newStatus = payload.new;
                updateDashboard(newStatus.temperature, newStatus.humidity, newStatus.led_state);
                if (document.querySelector('.history-btn.active')?.innerText === 'Last Hour') {
                    loadHistory('hour');
                }
            })
            .subscribe();
            
        console.log('✅ Subscribed to Supabase Realtime');
        document.getElementById('connStatus').innerHTML = '✅ Connected to Supabase';
    }

    window.onload = () => {
        initChart();
        subscribeToRealtime();
        loadHistory('hour');
    };
</script>
</body>
</html>
)rawliteral";

// ========== SETUP ==========
void setup() {
    Serial.begin(115200);
    delay(1000);
    
    pinMode(RELAY_PIN, OUTPUT);
    digitalWrite(RELAY_PIN, LOW);
    dht.begin();

    Serial.println("=========================================");
    Serial.println("🥚 SMART INCUBATOR PRO with SUPABASE");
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
        
        if (millis() - lastSupabaseSync > 5000) {
            lastSupabaseSync = millis();
            sendToSupabase();
            updateSupabaseStatus();
        }
    }
}

// ========== READ SENSOR AND CONTROL ==========
void readSensorAndControl() {
    float newTemp = dht.readTemperature();
    float newHum = dht.readHumidity();

    if (isnan(newTemp) || isnan(newHum)) {
        Serial.println("⚠️ DHT11 error!");
        return;
    }

    temperature = newTemp;
    humidity = newHum;

    if (temperature >= HIGH_TEMP_LIMIT) {
        digitalWrite(RELAY_PIN, LOW);
        heaterState = false;
        Serial.printf("🔥 %.1f°C -> LED OFF\n", temperature);
    } 
    else if (temperature <= LOW_TEMP_LIMIT) {
        digitalWrite(RELAY_PIN, HIGH);
        heaterState = true;
        Serial.printf("❄️ %.1f°C -> LED ON\n", temperature);
    }   
    else {
        Serial.printf("✅ %.1f°C -> No change (LED %s)\n", temperature, heaterState ? "ON" : "OFF");
    }
}

// ========== SEND TO SUPABASE USING HTTPClient (Built-in) ==========
void sendToSupabase() {
    if (WiFi.status() != WL_CONNECTED) return;
    
    HTTPClient http;
    String url = String(supabaseUrl) + "/rest/v1/incubator_readings";
    
    http.begin(url);
    http.addHeader("apikey", supabaseKey);
    http.addHeader("Authorization", String("Bearer ") + supabaseKey);
    http.addHeader("Content-Type", "application/json");
    http.addHeader("Prefer", "return=minimal");
    
    String jsonData = "{\"temperature\":" + String(temperature, 1) + 
                      ",\"humidity\":" + String(humidity, 1) + 
                      ",\"led_state\":" + (heaterState ? "true" : "false") + "}";
    
    int httpCode = http.POST(jsonData);
    
    if (httpCode > 0) {
        if (httpCode == 201) {
            Serial.println("📤 Data saved to Supabase");
        } else {
            Serial.printf("⚠️ Supabase POST error: %d\n", httpCode);
        }
    } else {
        Serial.printf("❌ HTTP request failed: %s\n", http.errorToString(httpCode).c_str());
    }
    
    http.end();
}

// ========== UPDATE SUPABASE STATUS (Gamit ang PATCH) ==========
void updateSupabaseStatus() {
    if (WiFi.status() != WL_CONNECTED) return;
    
    HTTPClient http;
    
    String baseUrl = String(supabaseUrl);
    if (baseUrl.endsWith("/")) {
        baseUrl = baseUrl.substring(0, baseUrl.length() - 1);
    }
    
    // Use PATCH instead of PUT
    String url = baseUrl + "/rest/v1/incubator_status?id=eq.1";
    
    Serial.println("📤 Updating status to: " + url);
    
    http.begin(url);
    http.addHeader("apikey", supabaseKey);
    http.addHeader("Authorization", "Bearer " + String(supabaseKey));
    http.addHeader("Content-Type", "application/json");
    http.addHeader("Prefer", "return=minimal");
    
    String jsonData = "{\"temperature\":" + String(temperature, 1) + 
                      ",\"humidity\":" + String(humidity, 1) + 
                      ",\"led_state\":" + (heaterState ? "true" : "false") + "}";
    
    Serial.println("📦 JSON: " + jsonData);
    
    // Use PATCH method
    int httpCode = http.sendRequest("PATCH", jsonData);
    
    if (httpCode == 200 || httpCode == 204) {
        Serial.println("✅ Status updated in Supabase!");
    } else {
        Serial.printf("⚠️ Supabase PATCH error: %d\n", httpCode);
        String response = http.getString();
        Serial.println("Response: " + response);
    }
    
    http.end();
}

// ========== BROADCAST DATA VIA WEBSOCKET ==========
void broadcastData() {
    String json = "{\"temp\":" + String(temperature, 1) + 
                  ",\"hum\":" + String(humidity, 1) + 
                  ",\"heater\":" + (heaterState ? "true" : "false") + "}";
    webSocket.broadcastTXT(json);
}

// ========== WEBSOCKET EVENT ==========
void webSocketEvent(uint8_t num, WStype_t type, uint8_t* payload, size_t length) {
    if (type == WStype_CONNECTED) {
        Serial.printf("Client %d connected\n", num);
        String json = "{\"temp\":" + String(temperature, 1) + 
                      ",\"hum\":" + String(humidity, 1) + 
                      ",\"heater\":" + (heaterState ? "true" : "false") + "}";
        webSocket.sendTXT(num, json);
    }
}