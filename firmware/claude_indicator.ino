#define LED_PIN 15  // Xiao ESP32-C6 onboard user LED (active LOW)

enum State { IDLE, RUNNING, WAITING };
State state = IDLE;

unsigned long lastBlink = 0;
bool ledOn = false;

void setLed(bool on) {
  digitalWrite(LED_PIN, on ? LOW : HIGH);  // active LOW
  ledOn = on;
}

void setup() {
  pinMode(LED_PIN, OUTPUT);
  setLed(false);
  Serial.begin(115200);
}

void loop() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == 'R') { state = RUNNING; setLed(true); }
    else if (c == 'W') { state = WAITING; lastBlink = millis(); setLed(true); }
    else if (c == 'I') { state = IDLE; setLed(false); }
  }

  if (state == WAITING && millis() - lastBlink > 150) {
    lastBlink = millis();
    setLed(!ledOn);
  }
}
