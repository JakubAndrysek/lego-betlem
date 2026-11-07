/*
   Export nastaveni z rizeni8xmotor.ino pro Arduino MEGA 2560.
   EEPROM pouze cte, motory zustavaji vypnute.
   Serial Monitor: 115200 baud; znak 'd' zopakuje CSV vypis.
*/

#include <EEPROM.h>

const int ADRESA = 10;
const byte POCET_MOTORU = 8;
const byte POCET_PARAMETRU = 8;
const byte pwmPin[] = {2, 3, 11, 12, 13, 44, 45, 46};
const byte motPin1[] = {22, 26, 23, 27, 30, 34, 31, 37};
const byte motPin2[] = {24, 28, 25, 29, 32, 36, 33, 39};

void vypisKonfiguraci() {
  Serial.println(F("motor,pauza1_s,rychlost1_0_99,smer1,cas1_s,pauza2_s,rychlost2_0_99,smer2,cas2_s"));
  for (byte m = 0; m < POCET_MOTORU; m++) {
    Serial.print(m);
    for (byte p = 0; p < POCET_PARAMETRU; p++) {
      Serial.print(',');
      Serial.print(EEPROM.read(ADRESA + m * POCET_PARAMETRU + p));
    }
    Serial.println();
  }
}

void setup() {
  for (byte m = 0; m < POCET_MOTORU; m++) {
    digitalWrite(pwmPin[m], LOW);
    pinMode(pwmPin[m], OUTPUT);
    digitalWrite(motPin1[m], LOW);
    pinMode(motPin1[m], OUTPUT);
    digitalWrite(motPin2[m], LOW);
    pinMode(motPin2[m], OUTPUT);
  }
  Serial.begin(115200);
  vypisKonfiguraci();
}

void loop() {
  if (Serial.available() > 0 && Serial.read() == 'd') {
    vypisKonfiguraci();
  }
}
