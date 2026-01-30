#include <LittleFS.h>
#include <TFT_eSPI.h>
#include "Free_Fonts.h"
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>

// DNS and Web Server
const byte DNS_PORT = 53;
DNSServer dnsServer;
WebServer webServer(80);

// WiFi Access Point Configuration
const char* AP_SSID = "Home-Control";
const char* AP_PASS = ""; // Open network
IPAddress apIP(192, 168, 4, 1);

// Web authentication
const String PASSWORD = "21026";
bool isAuthenticated = false;

#define CALIBRATION_FILE "/TouchCalData1"
#define REPEAT_CAL false  // set true once to force recalibration

// UI state management
int screen = 0; // 0 = Home only now

// Inactivity timeout variables
unsigned long lastTouchTime = 0;
const unsigned long touchDebounceMs = 250;

// Time variables
static uint8_t conv2d(const char* p);
uint8_t hh = conv2d(__TIME__);
uint8_t mm = conv2d(__TIME__ + 3);
uint8_t ss = conv2d(__TIME__ + 6);
unsigned long lastTimeUpdate = 0;

// --- Control Pins ---
// IMPORTANT: Verify these GPIOs match your hardware connections!
const int BACKLIGHT_PIN = 27;

// Fans
const int FAN1_PIN = 17;
const int FAN2_PIN = 16; // Changed from Light2 to Fan2 for grouping, check wiring!

// Lights
const int LIGHT1_PIN = 22;
const int LIGHT2_PIN = 21; // New Pin
const int LIGHT3_PIN = 19; // New Pin
const int LIGHT4_PIN = 18; // New Pin
const int LIGHT5_PIN = 23; // New Pin
const int LIGHT6_PIN = 25; // New Pin

TFT_eSPI tft = TFT_eSPI();

// Button geometry struct
struct Button {
  uint16_t x, y, w, h;
  const char* label;
  bool state;
  uint16_t colorOn;
  uint16_t colorOff;
};

// Buttons (2 Fans, 6 Lights)
Button btnFan1, btnFan2;
Button btnL1, btnL2, btnL3, btnL4, btnL5, btnL6;

// --- Function Prototypes ---
void setupPins();
void applyOutputs();
void drawHeader(const char* title);
void drawButton(const Button &b);
bool pointInButton(const Button &b, uint16_t px, uint16_t py);
void redrawHome();
void handleHomeTouch(uint16_t tx, uint16_t ty);
void touch_calibrate();
void handleDashboard();
void handleControl();
void handleRoot();
void handleNotFound();
void handleLogin();
void handleVerify();
void handleLogout();
void updateTime();
void handleSetTime();

void setup() {
  Serial.begin(115200);
  Serial.println("Control System UI starting...");

  setupPins(); // Initialize pins early to avoid glitches

  // Start WiFi Access Point
  WiFi.softAP(AP_SSID, AP_PASS);
  WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0));
  Serial.print("AP IP address: ");
  Serial.println(WiFi.softAPIP());

  // Start DNS Server
  dnsServer.start(DNS_PORT, "*", apIP);

  // Setup Web Server
  webServer.on("/", handleRoot);
  webServer.on("/login", handleLogin);
  webServer.on("/verify", HTTP_POST, handleVerify);
  webServer.on("/dashboard", handleDashboard);
  webServer.on("/control", handleControl);
  webServer.on("/settime", handleSetTime);
  webServer.on("/logout", handleLogout);
  webServer.onNotFound(handleNotFound);
  webServer.begin();
  Serial.println("Web Server started");

  tft.begin();
  tft.setRotation(1);
  digitalWrite(BACKLIGHT_PIN, HIGH);
  
  touch_calibrate();
  redrawHome();

  lastTouchTime = millis();
  lastTimeUpdate = millis();
}

// Update time for web interface
void updateTime() {
  unsigned long currentMillis = millis();
  if (currentMillis - lastTimeUpdate >= 1000) {
    lastTimeUpdate = currentMillis;
    ss++;
    if (ss == 60) {
      ss = 0;
      mm++;
      if (mm == 60) {
        mm = 0;
        hh++;
        if (hh == 24) hh = 0;
      }
    }
  }
}

void loop() {
  updateTime();
  dnsServer.processNextRequest();
  webServer.handleClient();
  
  static uint16_t tx = 0, ty = 0;

  // Check for touch input
  if (tft.getTouch(&tx, &ty)) {
    unsigned long now = millis();
    if (now - lastTouchTime < touchDebounceMs) {
      while (tft.getTouch(&tx, &ty));
      return;
    }
    lastTouchTime = now;

    if (screen == 0) {
      handleHomeTouch(tx, ty);
    }
    while (tft.getTouch(&tx, &ty)) delay(20);
  }
}

// --- Web Server Handlers ---

void handleLogin() {
  String html = "<!DOCTYPE html><html><head><title>Login</title>";
  html += "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">";
  html += "<style>body{font-family:Arial,sans-serif;text-align:center;background:#f0f0f0;margin:0;padding:20px;}";
  html += ".container{max-width:400px;margin:0 auto;background:white;padding:20px;border-radius:10px;box-shadow:0 0 10px rgba(0,0,0,0.1);}";
  html += "h1{color:#2c3e50;}";
  html += "input[type=password]{width:100%;padding:10px;margin:10px 0;border:1px solid #ddd;border-radius:5px;}";
  html += "button{background:#4CAF50;color:white;border:none;padding:10px 20px;border-radius:5px;font-size:16px;cursor:pointer;}";
  html += ".error{color:red;margin-top:10px;}</style></head><body>";
  html += "<div class=\"container\"><h1>System Login</h1>";
  html += "<form action=\"/verify\" method=\"POST\">";
  html += "<input type=\"password\" name=\"password\" placeholder=\"Enter Password\" required><br>";
  html += "<button type=\"submit\">Login</button></form>";
  if (webServer.hasArg("error")) html += "<div class=\"error\">Incorrect password!</div>";
  html += "</div></body></html>";
  webServer.send(200, "text/html", html);
}

void handleVerify() {
  if (webServer.arg("password") == PASSWORD) {
    isAuthenticated = true;
    webServer.sendHeader("Location", "/dashboard", true);
    webServer.send(302, "text/plain", "");
  } else {
    webServer.sendHeader("Location", "/login?error=1", true);
    webServer.send(302, "text/plain", "");
  }
}

void handleLogout() {
  isAuthenticated = false;
  webServer.sendHeader("Location", "/login", true);
  webServer.send(302, "text/plain", "");
}

void handleRoot() {
  webServer.sendHeader("Location", "/login", true);
  webServer.send(302, "text/plain", "");
}

void handleNotFound() {
  webServer.sendHeader("Location", "http://" + apIP.toString() + "/login", true);
  webServer.send(302, "text/plain", "");
}

void handleDashboard() {
  if (!isAuthenticated) {
    webServer.sendHeader("Location", "/login", true);
    webServer.send(302, "text/plain", "");
    return;
  }
  
  char currentTime[9];
  sprintf(currentTime, "%02d:%02d:%02d", hh, mm, ss);

  String html = R"=====(
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>Control Panel</title>
  <link rel="stylesheet" href="https://cdnjs.cloudflare.com/ajax/libs/font-awesome/6.4.0/css/all.min.css">
  <style>
    * { box-sizing: border-box; margin: 0; padding: 0; font-family: 'Segoe UI', sans-serif; }
    body { background: #1a1a2e; color: #fff; padding: 20px; display: flex; justify-content: center; }
    .container { width: 100%; max-width: 600px; }
    header { text-align: center; margin-bottom: 20px; border-bottom: 1px solid #333; padding-bottom: 10px; }
    .time-display { color: #4ecca3; font-size: 1.2rem; margin-top: 5px; }
    .card { background: #16213e; border-radius: 15px; padding: 20px; margin-bottom: 20px; box-shadow: 0 4px 15px rgba(0,0,0,0.3); }
    .card-title { color: #4ecca3; font-size: 1.2rem; margin-bottom: 15px; border-bottom: 1px solid #333; padding-bottom: 5px; }
    .grid-2 { display: grid; grid-template-columns: 1fr 1fr; gap: 15px; }
    .grid-3 { display: grid; grid-template-columns: 1fr 1fr 1fr; gap: 15px; }
    .btn { padding: 15px; border: none; border-radius: 10px; color: white; cursor: pointer; display: flex; flex-direction: column; align-items: center; gap: 10px; transition: 0.2s; }
    .btn i { font-size: 1.5rem; }
    .btn.on { background: #4CAF50; box-shadow: 0 0 10px rgba(76, 175, 80, 0.4); }
    .btn.off { background: #e94560; opacity: 0.8; }
    .btn:active { transform: scale(0.98); }
    .logout-btn { width: 100%; padding: 15px; background: #333; color: #fff; border: none; border-radius: 10px; margin-top: 20px; cursor: pointer; }
  </style>
  <script>
    function toggle(device) {
      fetch('/control?device=' + device).then(() => setTimeout(() => location.reload(), 200));
    }
  </script>
</head>
<body>
  <div class="container">
    <header>
      <h2><i class="fas fa-sliders-h"></i> Control Panel</h2>
      <div class="time-display">)=====";
  html += currentTime;
  html += R"=====(</div>
    </header>

    <div class="card">
      <div class="card-title"><i class="fas fa-fan"></i> Ventilation</div>
      <div class="grid-2">
        <button class="btn )====="; html += btnFan1.state ? "on" : "off"; html += R"=====(" onclick="toggle('fan1')">
          <i class="fas fa-fan"></i> Fan 1
        </button>
        <button class="btn )====="; html += btnFan2.state ? "on" : "off"; html += R"=====(" onclick="toggle('fan2')">
          <i class="fas fa-fan"></i> Fan 2
        </button>
      </div>
    </div>

    <div class="card">
      <div class="card-title"><i class="fas fa-lightbulb"></i> Lighting</div>
      <div class="grid-3">
        <button class="btn )====="; html += btnL1.state ? "on" : "off"; html += R"=====(" onclick="toggle('light1')"><i class="fas fa-lightbulb"></i> Light 1</button>
        <button class="btn )====="; html += btnL2.state ? "on" : "off"; html += R"=====(" onclick="toggle('light2')"><i class="fas fa-lightbulb"></i> Light 2</button>
        <button class="btn )====="; html += btnL3.state ? "on" : "off"; html += R"=====(" onclick="toggle('light3')"><i class="fas fa-lightbulb"></i> Light 3</button>
        <button class="btn )====="; html += btnL4.state ? "on" : "off"; html += R"=====(" onclick="toggle('light4')"><i class="fas fa-lightbulb"></i> Light 4</button>
        <button class="btn )====="; html += btnL5.state ? "on" : "off"; html += R"=====(" onclick="toggle('light5')"><i class="fas fa-lightbulb"></i> Light 5</button>
        <button class="btn )====="; html += btnL6.state ? "on" : "off"; html += R"=====(" onclick="toggle('light6')"><i class="fas fa-lightbulb"></i> Light 6</button>
      </div>
    </div>

    <button class="logout-btn" onclick="location.href='/logout'">Logout</button>
  </div>
</body>
</html>
)=====";
  webServer.send(200, "text/html", html);
}

void handleControl() {
  if (!isAuthenticated) {
    webServer.send(403, "text/plain", "Forbidden");
    return;
  }
  
  String device = webServer.arg("device");
  bool changed = false;

  if (device == "fan1") { btnFan1.state = !btnFan1.state; changed = true; }
  else if (device == "fan2") { btnFan2.state = !btnFan2.state; changed = true; }
  else if (device == "light1") { btnL1.state = !btnL1.state; changed = true; }
  else if (device == "light2") { btnL2.state = !btnL2.state; changed = true; }
  else if (device == "light3") { btnL3.state = !btnL3.state; changed = true; }
  else if (device == "light4") { btnL4.state = !btnL4.state; changed = true; }
  else if (device == "light5") { btnL5.state = !btnL5.state; changed = true; }
  else if (device == "light6") { btnL6.state = !btnL6.state; changed = true; }

  if (changed) {
    applyOutputs();
    // In a real RTOS setup we'd signal the UI task, but for simple loop:
    // We can't redraw TFT easily here as it might conflict with touch loop.
    // Instead we just set states; the TFT will update on next touch or refresh logic.
    // For this simple example, we accept the TFT might lag until touched or we can force it in loop.
    redrawHome(); // Direct redraw (might block briefly)
  }

  webServer.send(200, "text/plain", "OK");
}

void handleSetTime() {
  if (webServer.hasArg("hours")) {
    hh = webServer.arg("hours").toInt();
    mm = webServer.arg("minutes").toInt();
    ss = webServer.arg("seconds").toInt();
  }
  webServer.sendHeader("Location", "/dashboard", true);
  webServer.send(302, "text/plain", "");
}

// --- TFT UI Functions ---

void setupPins() {
  pinMode(BACKLIGHT_PIN, OUTPUT); digitalWrite(BACKLIGHT_PIN, HIGH);
  
  pinMode(FAN1_PIN, OUTPUT); digitalWrite(FAN1_PIN, HIGH);
  pinMode(FAN2_PIN, OUTPUT); digitalWrite(FAN2_PIN, HIGH);
  
  pinMode(LIGHT1_PIN, OUTPUT); digitalWrite(LIGHT1_PIN, HIGH);
  pinMode(LIGHT2_PIN, OUTPUT); digitalWrite(LIGHT2_PIN, HIGH);
  pinMode(LIGHT3_PIN, OUTPUT); digitalWrite(LIGHT3_PIN, HIGH);
  pinMode(LIGHT4_PIN, OUTPUT); digitalWrite(LIGHT4_PIN, HIGH);
  pinMode(LIGHT5_PIN, OUTPUT); digitalWrite(LIGHT5_PIN, HIGH);
  pinMode(LIGHT6_PIN, OUTPUT); digitalWrite(LIGHT6_PIN, HIGH);
}

void applyOutputs() {
  // Logic: state=true -> LOW (Active Low relays), state=false -> HIGH
  digitalWrite(FAN1_PIN, btnFan1.state ? LOW : HIGH);
  digitalWrite(FAN2_PIN, btnFan2.state ? LOW : HIGH);
  digitalWrite(LIGHT1_PIN, btnL1.state ? LOW : HIGH);
  digitalWrite(LIGHT2_PIN, btnL2.state ? LOW : HIGH);
  digitalWrite(LIGHT3_PIN, btnL3.state ? LOW : HIGH);
  digitalWrite(LIGHT4_PIN, btnL4.state ? LOW : HIGH);
  digitalWrite(LIGHT5_PIN, btnL5.state ? LOW : HIGH);
  digitalWrite(LIGHT6_PIN, btnL6.state ? LOW : HIGH);
}

void redrawHome() {
  tft.fillScreen(TFT_RED);
  tft.drawRoundRect(1, 1, 478,318, 5, TFT_BLUE);
  

  // Grid Configuration
  // Screen 320x240. Header 40. Available Y=200.
  // Row 1: Fans (2 Big Buttons)
  // Row 2: Lights 1-3
  // Row 3: Lights 4-6
  
  int startY = 15;
  int gap = 10;
  int screenW = tft.width();
  int margin = 10;
  
  // Row 1: Fans
  int row1H = 90;
  int btnFanW = (screenW - (2 * margin) - gap) / 2;
  
  btnFan1 = { (uint16_t)margin, (uint16_t)startY, (uint16_t)btnFanW, (uint16_t)row1H, "Fan 1", btnFan1.state, TFT_GREEN, TFT_DARKGREY };
  btnFan2 = { (uint16_t)(margin + btnFanW + gap), (uint16_t)startY, (uint16_t)btnFanW, (uint16_t)row1H, "Fan 2", btnFan2.state, TFT_GREEN, TFT_DARKGREY };
  
  // Row 2: Lights 1-3
  int row2Y = startY + row1H + gap;
  int rowH = 90;
  int btnLightW = (screenW - (2 * margin) - (2 * gap)) / 3;
  
  btnL1 = { (uint16_t)margin, (uint16_t)row2Y, (uint16_t)btnLightW, (uint16_t)rowH, "L1", btnL1.state, TFT_ORANGE, TFT_DARKGREY };
  btnL2 = { (uint16_t)(margin + btnLightW + gap), (uint16_t)row2Y, (uint16_t)btnLightW, (uint16_t)rowH, "L2", btnL2.state, TFT_ORANGE, TFT_DARKGREY };
  btnL3 = { (uint16_t)(margin + 2*(btnLightW + gap)), (uint16_t)row2Y, (uint16_t)btnLightW, (uint16_t)rowH, "L3", btnL3.state, TFT_ORANGE, TFT_DARKGREY };
  
  // Row 3: Lights 4-6
  int row3Y = row2Y + rowH + gap;
  
  btnL4 = { (uint16_t)margin, (uint16_t)row3Y, (uint16_t)btnLightW, (uint16_t)rowH, "L4", btnL4.state, TFT_ORANGE, TFT_DARKGREY };
  btnL5 = { (uint16_t)(margin + btnLightW + gap), (uint16_t)row3Y, (uint16_t)btnLightW, (uint16_t)rowH, "L5", btnL5.state, TFT_ORANGE, TFT_DARKGREY };
  btnL6 = { (uint16_t)(margin + 2*(btnLightW + gap)), (uint16_t)row3Y, (uint16_t)btnLightW, (uint16_t)rowH, "L6", btnL6.state, TFT_ORANGE, TFT_DARKGREY };

  drawButton(btnFan1);
  drawButton(btnFan2);
  drawButton(btnL1);
  drawButton(btnL2);
  drawButton(btnL3);
  drawButton(btnL4);
  drawButton(btnL5);
  drawButton(btnL6);

  applyOutputs();
}

void handleHomeTouch(uint16_t tx, uint16_t ty) {
  bool updated = false;
  
  if (pointInButton(btnFan1, tx, ty)) { btnFan1.state = !btnFan1.state; updated = true; }
  else if (pointInButton(btnFan2, tx, ty)) { btnFan2.state = !btnFan2.state; updated = true; }
  else if (pointInButton(btnL1, tx, ty)) { btnL1.state = !btnL1.state; updated = true; }
  else if (pointInButton(btnL2, tx, ty)) { btnL2.state = !btnL2.state; updated = true; }
  else if (pointInButton(btnL3, tx, ty)) { btnL3.state = !btnL3.state; updated = true; }
  else if (pointInButton(btnL4, tx, ty)) { btnL4.state = !btnL4.state; updated = true; }
  else if (pointInButton(btnL5, tx, ty)) { btnL5.state = !btnL5.state; updated = true; }
  else if (pointInButton(btnL6, tx, ty)) { btnL6.state = !btnL6.state; updated = true; }
  
  if (updated) {
    applyOutputs();
    redrawHome(); // Inefficient to redraw all, but safe for button state updates
  }
}

void drawHeader(const char* title) {
  tft.fillRect(0, 0, tft.width(), 40, TFT_NAVY);
  // Title removed as requested
  // tft.setFreeFont(FF18);
  // tft.setTextColor(TFT_WHITE, TFT_NAVY);
  // tft.setTextDatum(MC_DATUM);
  // tft.drawString(title, tft.width()/2, 20);
}

void drawButton(const Button &b) {
  uint16_t fill = b.state ? b.colorOn : b.colorOff;
  tft.fillRoundRect(b.x, b.y, b.w, b.h, 10, fill);
  tft.drawRoundRect(b.x, b.y, b.w, b.h, 10, TFT_BLACK);

  tft.setFreeFont(FF18); // Check if this font size fits your screen for small buttons
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, fill);
  tft.drawString(b.label, b.x + b.w/2, b.y + b.h/2 - 10);

  tft.setFreeFont(FMB12);
  tft.setTextColor(TFT_BLACK, fill);
  tft.drawString(b.state ? "ON" : "OFF", b.x + b.w/2, b.y + b.h/2 + 15);
}

bool pointInButton(const Button &b, uint16_t px, uint16_t py) {
  return (px >= b.x && px <= b.x + b.w && py >= b.y && py <= b.y + b.h);
}

void touch_calibrate() {
  uint16_t calData[5];
  uint8_t calDataOK = 0;

  if (!LittleFS.begin()) {
    LittleFS.format();
    LittleFS.begin();
  }

  if (LittleFS.exists(CALIBRATION_FILE) && !REPEAT_CAL) {
    File f = LittleFS.open(CALIBRATION_FILE, "r");
    if (f) {
      if (f.readBytes((char *)calData, 14) == 14) calDataOK = 1;
      f.close();
    }
  }

  if (calDataOK) {
    tft.setTouch(calData);
  } else {
    tft.fillScreen(TFT_BLACK);
    tft.setFreeFont(FF12);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.drawString("Touch corners", 10, 10);
    tft.calibrateTouch(calData, TFT_MAGENTA, TFT_BLACK, 15);
    File f = LittleFS.open(CALIBRATION_FILE, "w");
    if (f) {
      f.write((const unsigned char *)calData, 14);
      f.close();
    }
  }
}

static uint8_t conv2d(const char* p) {
  uint8_t v = 0;
  if ('0' <= *p && *p <= '9') v = *p - '0';
  return 10 * v + *++p - '0';
}