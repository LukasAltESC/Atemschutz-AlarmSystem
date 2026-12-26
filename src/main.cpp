#include <Arduino.h>

const int RELAIS_1 = 16;
const int RELAIS_2 = 17;
const int LED = 23;

void setup() {
  Serial.begin(115200);
  pinMode(RELAIS_1, OUTPUT);
  pinMode(RELAIS_2, OUTPUT);
  pinMode(LED, OUTPUT);
}

void loop() {
  Serial.println("Relais 1");
  digitalWrite(LED, HIGH);
  digitalWrite(RELAIS_1, HIGH);
  delay(1000);
  digitalWrite(RELAIS_1, LOW);

  Serial.println("Relais 2");
  digitalWrite(LED, LOW);
  digitalWrite(RELAIS_2, HIGH);
  delay(1000);
  digitalWrite(RELAIS_2, LOW);
}
