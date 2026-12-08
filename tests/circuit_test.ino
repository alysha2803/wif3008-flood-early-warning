// Circuit test: knob -> level reading, rapid rise -> siren
const int POT_PIN    = 4;
const int RED_LED    = 5;
const int GREEN_LED  = 6;
const int BUZZER_PIN = 7;

int lastLevel = 0;

void setup() {
  Serial.begin(115200);
  pinMode(RED_LED, OUTPUT);
  pinMode(GREEN_LED, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(GREEN_LED, HIGH);          // system OK
  Serial.println("Circuit test started");
}

void loop() {
  int level = analogRead(POT_PIN);        // 0 to 4095
  int rise  = level - lastLevel;
  lastLevel = level;

  Serial.printf("t=%lu ms  level=%d  rise=%d\n", millis(), level, rise);

  if (rise > 200) {                       // ~5% of full scale per sample
    digitalWrite(RED_LED, HIGH);
    tone(BUZZER_PIN, 1000);               // siren ON
    Serial.println("RAPID RISE -> SIREN ON");
    delay(1000);
    noTone(BUZZER_PIN);
    digitalWrite(RED_LED, LOW);
  }
  delay(50);                              // 50 ms sample period
}
