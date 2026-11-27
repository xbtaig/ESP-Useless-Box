#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <Servo.h>

const char *WIFI_SSID = "YOUR_WIFI_SSID";
const char *WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

#define HEAD_PIN   D5
#define HAND_PIN   D6
#define SWITCH_PIN D7
#define LED_PIN    LED_BUILTIN
#define OLED_SDA   D2
#define OLED_SCL   D1

// 1.3-inch 128x64 I2C SH1106 OLED
U8G2_SH1106_128X64_NONAME_F_HW_I2C display(
  U8G2_R0, U8X8_PIN_NONE
);

ESP8266WebServer server(80);
Servo head;
Servo hand;

// Confirm your MG995 versions support this pulse range.
// If a servo buzzes or strains at an endpoint, disconnect power and narrow it.
const int SERVO_MIN_US = 500;
const int SERVO_MAX_US = 2500;

const int HEAD_HOME = 30;
const int HEAD_OPEN = 100;

const int HAND_HOME = 50;
const int HAND_VISIBLE = 150;
const int HAND_PUSH = 180;

int headPosition = HEAD_HOME;
int handPosition = HAND_HOME;

int mood = 35;
int lastTrick = -1;

unsigned long lastActionMs = 0;
unsigned long lastDisplayMs = 0;
unsigned long bootSplashUntil = 0;
unsigned long nextRelaxMoodMs = 0;

bool switchArmed = true;
bool actionRunning = false;
bool wasWifiConnected = false;
bool relaxMode = true;
const int SERVO_SPEED_MIN_PERCENT = 70;
const int SERVO_SPEED_MAX_PERCENT = 300;
const int SERVO_SPEED_DEFAULT_PERCENT = 240;
int servoSpeedPercent = SERVO_SPEED_DEFAULT_PERCENT;

String pendingAction = "";

enum Face {
  FACE_IDLE,
  FACE_CURIOUS,
  FACE_SURPRISED,
  FACE_SUSPICIOUS,
  FACE_HAPPY,
  FACE_SLEEPY
};

Face currentFace = FACE_IDLE;

const int TRICK_COUNT = 6;
const char *TRICK_NAMES[TRICK_COUNT] = {
  "Ninja peek",
  "Fake retreat",
  "Triple feint",
  "Panic dance",
  "Slow reveal",
  "Boss countdown"
};

const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!doctype html>
<html>
<head>
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Useless Box</title>
<style>
  body {
    font-family: sans-serif;
    max-width: 520px;
    margin: 30px auto;
    padding: 0 16px;
    background: #10131a;
    color: #f2f4f8;
  }
  .card {
    background: #1d2330;
    padding: 18px;
    margin: 16px 0;
    border-radius: 12px;
  }
  input { width: 100%; }
  button {
    padding: 12px;
    margin: 5px 3px 5px 0;
    border: 0;
    border-radius: 8px;
    background: #635bff;
    color: white;
  }
  .value { font-size: 1.4em; font-weight: bold; }
</style>
</head>
<body>
<h1>Useless Box</h1>
<p>Choose its mood, then dare it to react.</p>

<div class="card">
  <h2>Mood: <span class="value" id="moodValue">@MOOD@</span></h2>
  <input id="mood" type="range" min="0" max="100" value="@MOOD@"
    oninput="document.getElementById('moodValue').textContent=this.value"
    onchange="fetch('/mood?v='+this.value)">
  <p>0 = calm · 100 = dramatic</p>
</div>

<div class="card">
  <h2>Servo speed: <span class="value" id="speedValue">240%</span></h2>
  <input id="speed" type="range" min="70" max="300" value="240"
    oninput="document.getElementById('speedValue').textContent=this.value+'%'"
    onchange="fetch('/speed?v='+this.value)">
  <p>Higher is faster. Aggressive expressions move faster; sleepy expressions move slower.</p>
</div>

<div class="card">
  <h2>Make it react</h2>
  <button onclick="act('random')">Surprise me</button>
  <button onclick="act('peek')">Ninja peek</button>
  <button onclick="act('feint')">Fake retreat</button>
  <button onclick="act('dance')">Panic dance</button>
  <button onclick="act('boss')">Boss countdown</button>
  <p id="status"></p>
</div>

<script>
function act(name) {
  fetch('/action?name=' + name)
    .then(r => {
      document.getElementById('status').textContent =
        r.ok ? 'Reaction queued!' : 'Box is busy; try again shortly.';
    });
}
</script>
</body>
</html>
)rawliteral";

void drawPillEye(int centerX, int centerY, int width, int height) {
  int radius = min(width, height) / 2;
  display.drawRBox(centerX - width / 2, centerY - height / 2,
                   width, height, radius);
}

void drawClosedEye(int centerX, int centerY, int width) {
  display.drawRBox(centerX - width / 2, centerY - 1, width, 3, 1);
}

void drawSmile(int width, int topY, int depth) {
  int left = (128 - width) / 2;
  int quarter = width / 4;

  display.drawLine(left, topY, left + quarter, topY + depth / 2);
  display.drawLine(left + quarter, topY + depth / 2,
                   64, topY + depth);
  display.drawLine(64, topY + depth, left + 3 * quarter,
                   topY + depth / 2);
  display.drawLine(left + 3 * quarter, topY + depth / 2,
                   left + width, topY);
}

void drawFace(bool force = false) {
  unsigned long now = millis();
  const unsigned long refreshInterval = 16;

  if (!force && now - lastDisplayMs < refreshInterval) {
    return;
  }
  lastDisplayMs = now;

  display.clearBuffer();

  if ((long)(bootSplashUntil - now) > 0) {
    display.setFont(u8g2_font_6x10_tf);
    if (WiFi.status() == WL_CONNECTED) {
      display.drawStr(14, 18, "WI-FI CONNECTED");
      String ip = WiFi.localIP().toString();
      display.drawStr(25, 34, ip.c_str());
    } else {
      display.drawStr(17, 25, "CONNECTING WI-FI");
      display.drawStr(31, 40, "PLEASE WAIT");
    }

    unsigned long elapsed = 5000UL - (bootSplashUntil - now);
    int progress = (int)(elapsed * 124UL / 5000UL);
    display.drawFrame(1, 53, 126, 8);
    if (progress > 0) {
      display.drawBox(3, 55, progress, 4);
    }

    display.sendBuffer();
    return;
  }

  bool blink = currentFace != FACE_SURPRISED &&
               currentFace != FACE_HAPPY &&
               now % 3500UL < 120UL;
  int gaze = (int)((now / 900UL) % 3) - 1;
  int leftEyeX = 29 + gaze;
  int rightEyeX = 99 + gaze;

  display.setDrawColor(1);

  switch (currentFace) {
    case FACE_CURIOUS:
      if (blink) {
        drawClosedEye(leftEyeX, 28, 22);
        drawClosedEye(rightEyeX, 29, 16);
      } else {
        drawPillEye(leftEyeX, 27, 21, 31);
        drawPillEye(rightEyeX, 29, 15, 23);
      }
      display.drawLine(19, 10, 36, 7);
      display.drawCircle(64, 52, 4);
      break;

    case FACE_SURPRISED:
      drawPillEye(leftEyeX, 27, 20, 34);
      drawPillEye(rightEyeX, 27, 20, 34);
      display.drawCircle(64, 52, 6);
      break;

    case FACE_SUSPICIOUS:
      if (blink) {
        drawClosedEye(leftEyeX, 30, 24);
        drawClosedEye(rightEyeX, 30, 24);
      } else {
        drawPillEye(leftEyeX, 30, 25, 9);
        drawPillEye(rightEyeX, 30, 25, 9);
      }
      display.drawLine(16, 19, 39, 24);
      display.drawLine(88, 24, 111, 19);
      display.drawLine(53, 53, 63, 50);
      display.drawLine(63, 50, 75, 53);
      break;

    case FACE_HAPPY:
      drawClosedEye(leftEyeX, 29, 19);
      drawClosedEye(rightEyeX, 29, 19);
      drawSmile(42, 47, 10);
      break;

    case FACE_SLEEPY:
      drawPillEye(leftEyeX, 31, 23, 8);
      drawPillEye(rightEyeX, 31, 23, 8);
      display.drawLine(17, 26, 40, 29);
      display.drawLine(88, 29, 111, 26);
      display.drawLine(57, 53, 71, 53);
      break;

    default:
      if (blink) {
        drawClosedEye(leftEyeX, 28, 19);
        drawClosedEye(rightEyeX, 28, 19);
      } else {
        drawPillEye(leftEyeX, 27, 17, 28);
        drawPillEye(rightEyeX, 27, 17, 28);
      }
      drawSmile(24, 50, 5);
      break;
  }

  display.sendBuffer();
}

void setFace(Face face, const char *) {
  currentFace = face;
  drawFace(true);
}

void serviceDuringMotion() {
  server.handleClient();
  drawFace();
}

void waitResponsive(unsigned long durationMs) {
  unsigned long start = millis();

  while (millis() - start < durationMs) {
    serviceDuringMotion();
    delay(2);
  }
}

int faceSpeedFactorPercent() {
  switch (currentFace) {
    case FACE_SLEEPY:     return 65;
    case FACE_CURIOUS:    return 110;
    case FACE_HAPPY:      return 120;
    case FACE_SUSPICIOUS: return 135;
    case FACE_SURPRISED:  return 160;
    default:              return 100;
  }
}

int effectiveServoSpeedPercent() {
  int moodFactor = map(constrain(mood, 0, 100), 0, 100, 80, 150);
  int speed = servoSpeedPercent * moodFactor *
              faceSpeedFactorPercent() / 10000;
  return constrain(speed, 50, 700);
}

void moveTo(Servo &servo, int &position, int target, int stepDelayMs = 12) {
  target = constrain(target, 0, 180);

  while (position != target) {
    position += (position < target) ? 1 : -1;
    servo.write(position);
    int speedPercent = effectiveServoSpeedPercent();
    int adjustedDelay =
        max(1, (stepDelayMs * 100 + speedPercent - 1) / speedPercent);
    waitResponsive(adjustedDelay);
  }
}

void flashLed(int count, int onMs, int offMs) {
  for (int i = 0; i < count; i++) {
    digitalWrite(LED_PIN, LOW);
    waitResponsive(onMs);
    digitalWrite(LED_PIN, HIGH);
    waitResponsive(offMs);
  }
}

// Hand tricks use the visible 150–180 degree range.
// Each routine ends by pushing the switch.
void finishWithSwitchFlip(int speedMs = 8) {
  setFace(FACE_SURPRISED, "SWITCH!");

  moveTo(head, headPosition, HEAD_OPEN, speedMs);
  moveTo(hand, handPosition, HAND_VISIBLE, speedMs);
  waitResponsive(100);
  moveTo(hand, handPosition, HAND_PUSH, speedMs);
  waitResponsive(180);

  moveTo(hand, handPosition, HAND_HOME, 8);
  moveTo(head, headPosition, HEAD_HOME, 10);
  setFace(FACE_HAPPY, "TOO SLOW");
}

void ninjaPeek() {
  setFace(FACE_CURIOUS, "SNEAKING");
  moveTo(head, headPosition, HEAD_HOME + 12, 24);
  waitResponsive(350);
  moveTo(head, headPosition, HEAD_HOME + 32, 18);
  flashLed(2, 60, 90);
  moveTo(head, headPosition, HEAD_HOME, 8);

  moveTo(hand, handPosition, HAND_VISIBLE, 18);
  moveTo(hand, handPosition, HAND_VISIBLE + 9, 10);
  waitResponsive(250);
  moveTo(hand, handPosition, HAND_VISIBLE, 7);

  finishWithSwitchFlip(7);
}

void fakeRetreat() {
  setFace(FACE_SUSPICIOUS, "NOT HERE");
  moveTo(head, headPosition, HEAD_OPEN, 10);
  waitResponsive(250);

  moveTo(hand, handPosition, HAND_VISIBLE + 10, 14);
  waitResponsive(250);
  moveTo(hand, handPosition, HAND_VISIBLE, 7);
  moveTo(hand, handPosition, HAND_HOME, 8);

  moveTo(head, headPosition, HEAD_HOME, 7);
  waitResponsive(650);
  moveTo(head, headPosition, HEAD_OPEN - 8, 6);

  finishWithSwitchFlip(6);
}

void tripleFeint() {
  setFace(FACE_CURIOUS, "FEINT!");
  moveTo(head, headPosition, HEAD_OPEN - 12, 10);

  moveTo(hand, handPosition, HAND_VISIBLE, 14);
  moveTo(hand, handPosition, HAND_VISIBLE + 12, 8);
  moveTo(hand, handPosition, HAND_VISIBLE + 3, 5);
  waitResponsive(160);
  moveTo(hand, handPosition, HAND_HOME, 7);

  waitResponsive(450);
  flashLed(3, 45, 50);
  finishWithSwitchFlip(5);
}

void panicDance() {
  setFace(FACE_SURPRISED, "PANIC!");

  for (int i = 0; i < 4; i++) {
    int headTarget = random(HEAD_HOME + 10, HEAD_OPEN - 4);
    int handTarget = random(HAND_VISIBLE, HAND_PUSH);

    moveTo(head, headPosition, headTarget, random(5, 16));
    moveTo(hand, handPosition, HAND_VISIBLE, 12);
    moveTo(hand, handPosition, handTarget, random(5, 12));
    waitResponsive(random(80, 220));
  }

  flashLed(4, 45, 45);
  finishWithSwitchFlip(5);
}

void slowReveal() {
  setFace(FACE_SLEEPY, "WAIT...");
  moveTo(head, headPosition, HEAD_HOME + 10, 28);
  waitResponsive(500);
  moveTo(head, headPosition, HEAD_OPEN, 25);

  setFace(FACE_SUSPICIOUS, "WATCHING");
  flashLed(3, 180, 160);
  waitResponsive(500);

  moveTo(hand, handPosition, HAND_VISIBLE, 24);
  waitResponsive(450);
  moveTo(hand, handPosition, HAND_VISIBLE + 14, 22);
  waitResponsive(800);
  moveTo(hand, handPosition, HAND_VISIBLE, 9);
  waitResponsive(350);

  finishWithSwitchFlip(6);
}

void bossCountdown() {
  setFace(FACE_SUSPICIOUS, "FINAL BOSS");

  for (int i = 0; i < 5; i++) {
    digitalWrite(LED_PIN, LOW);
    waitResponsive(90 + i * 55);
    digitalWrite(LED_PIN, HIGH);
    waitResponsive(100);
  }

  moveTo(head, headPosition, HEAD_OPEN, 20);
  waitResponsive(900);

  moveTo(hand, handPosition, HAND_VISIBLE, 18);
  moveTo(hand, handPosition, HAND_VISIBLE + 18, 12);
  waitResponsive(700);
  moveTo(hand, handPosition, HAND_VISIBLE + 4, 7);
  waitResponsive(350);

  finishWithSwitchFlip(5);
}

void updateRelaxMood() {
  unsigned long now = millis();
  if (!relaxMode || (long)(bootSplashUntil - now) > 0) {
    return;
  }

  if ((long)(now - nextRelaxMoodMs) < 0) {
    return;
  }

  Face relaxedFaces[] = {
    FACE_IDLE, FACE_SLEEPY, FACE_CURIOUS, FACE_HAPPY
  };
  Face nextFace;
  do {
    nextFace = relaxedFaces[random(4)];
  } while (nextFace == currentFace);
  setFace(nextFace, "");

  nextRelaxMoodMs = now + random(5000, 11000);
}

int chooseTrick() {
  int first;
  int end;

  if (mood < 30) {
    first = 0;
    end = 5;
  } else if (mood < 70) {
    first = 0;
    end = TRICK_COUNT;
  } else {
    first = 2;
    end = TRICK_COUNT;
  }

  int trick;
  do {
    trick = random(first, end);
  } while (trick == lastTrick);

  lastTrick = trick;
  return trick;
}

void updateMood() {
  if (lastActionMs == 0) {
    if (mood < 8) mood = 8;
    return;
  }

  unsigned long pause = millis() - lastActionMs;

  if (pause < 7000) {
    mood = min(100, mood + 18);
  } else if (pause > 20000) {
    mood = max(0, mood - 12);
  }

  mood = constrain(mood, 0, 100);
}

void runAction(String action) {
  actionRunning = true;
  relaxMode = false;

  if (action == "peek") {
    ninjaPeek();
  } else if (action == "feint") {
    fakeRetreat();
  } else if (action == "dance") {
    panicDance();
  } else if (action == "boss") {
    bossCountdown();
  } else {
    int trick = chooseTrick();

    Serial.print("Mood ");
    Serial.print(mood);
    Serial.print(" - ");
    Serial.println(TRICK_NAMES[trick]);

    switch (trick) {
      case 0: ninjaPeek();     break;
      case 1: fakeRetreat();   break;
      case 2: tripleFeint();   break;
      case 3: panicDance();    break;
      case 4: slowReveal();    break;
      case 5: bossCountdown(); break;
    }
  }

  actionRunning = false;
  lastActionMs = millis();
}

void handleRoot() {
  String page = FPSTR(INDEX_HTML);
  page.replace("@MOOD@", String(mood));
  server.send(200, "text/html", page);
}

void setupWebServer() {
  server.on("/", HTTP_GET, handleRoot);

  server.on("/mood", HTTP_GET, []() {
    if (!server.hasArg("v")) {
      server.send(400, "text/plain", "Missing mood value");
      return;
    }

    mood = constrain(server.arg("v").toInt(), 0, 100);
    drawFace(true);
    server.send(200, "text/plain", "Mood updated");
  });

  server.on("/speed", HTTP_GET, []() {
    if (!server.hasArg("v")) {
      server.send(400, "text/plain", "Missing speed value");
      return;
    }

    servoSpeedPercent = constrain(server.arg("v").toInt(),
                                   SERVO_SPEED_MIN_PERCENT,
                                   SERVO_SPEED_MAX_PERCENT);
    server.send(200, "text/plain", String(servoSpeedPercent));
  });

  server.on("/action", HTTP_GET, []() {
    if (actionRunning || pendingAction.length() > 0) {
      server.send(409, "text/plain", "Box is busy");
      return;
    }

    String name = server.arg("name");
    if (name != "random" && name != "peek" &&
        name != "feint" && name != "dance" && name != "boss") {
      server.send(400, "text/plain", "Unknown action");
      return;
    }

    pendingAction = name;
    server.send(202, "text/plain", "Action queued");
  });

  server.begin();
}

void setup() {
  Serial.begin(115200);

  pinMode(SWITCH_PIN, INPUT_PULLUP);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH);

  Wire.begin(OLED_SDA, OLED_SCL);
  display.begin();
  display.setBusClock(400000);

  head.attach(HEAD_PIN, SERVO_MIN_US, SERVO_MAX_US);
  hand.attach(HAND_PIN, SERVO_MIN_US, SERVO_MAX_US);
  head.write(HEAD_HOME);
  hand.write(HAND_HOME);

  randomSeed(micros());

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  setupWebServer();

  bootSplashUntil = millis() + 5000UL;
  nextRelaxMoodMs = bootSplashUntil + 1000UL;
  setFace(FACE_IDLE, "CONNECTING");
  Serial.println("Connecting to Wi-Fi...");
}

void loop() {
  server.handleClient();
  drawFace();

  bool wifiConnected = (WiFi.status() == WL_CONNECTED);
  if (wifiConnected && !wasWifiConnected) {
    Serial.print("Open this address: http://");
    Serial.println(WiFi.localIP());
  } else if (!wifiConnected && wasWifiConnected) {
    Serial.println("Wi-Fi disconnected");
  }
  wasWifiConnected = wifiConnected;

  if (pendingAction.length() > 0 && !actionRunning) {
    String action = pendingAction;
    pendingAction = "";

    if (action == "random") {
      updateMood();
    }
    runAction(action);
  }

  if (digitalRead(SWITCH_PIN) == HIGH) {
    switchArmed = true;
    if (!relaxMode) {
      relaxMode = true;
      nextRelaxMoodMs = millis() + random(1200, 2500);
    }
    updateRelaxMood();
  }

  if (switchArmed &&
      digitalRead(SWITCH_PIN) == LOW &&
      !actionRunning) {
    switchArmed = false;
    relaxMode = false;
    updateMood();
    runAction("random");
  }

  delay(2);
}