/*
   Řízení 8× DC motor
   LDC shield s tlačítky, moduly řízení motorů L298N

   stačí vložit do Arduino IDE a nahrát do Arduino MEGA 2560
*/

#include <EEPROM.h>
#include <LiquidCrystal.h>

#define DEBUG   //když je zapnuto, vypisuje testovací výstupy na sériový terminál
#define BAUD_SPEED 115200  //rychlost komunikace

#define VER "BTLM ver 0.1"
#define ADRESA 10   //kde začíná záznam v EEPROM
#define PRODLEVA_NASTAVENI 10000  //ms pro návrat z nastavení do výchozí obrazovky
#define PRODLEVA_ZHASNUTI 60000  //ms pro zhasnutí podsvícení při běhu
#define MIN_PWM 80

LiquidCrystal lcd(8, 9, 4, 5, 6, 7);
#define lcdSvitPin 10

//proměnné
byte motor[8][8];   //nastavení v paměti
byte beh[8][8];  //aktualní stav (odpočet aj)
byte stavreg[8];  //stavový registr pro každý motor, který odpočet právě běží 0-3
                  //0 před prvním během     1 první běh
                  //2 před druhým během     3 druhý běh

byte stav = 2; //začínáme obrazovkou průběhy a odpočty
byte aktualniMotor = 0;
byte stisk;
byte kurzor = 0; //pozice kurzoru
unsigned long mil1 = 0, mil2 = 0, mil3 = 0, mil4 = 0, mil5 = 0, mil6 = 0;
bool uvolni = false, uvolni1=false, dlSelect = false;

byte pwmPin [] = {2,3,11,12,13,44,45,46};  //piny pro řízení rychlosti
/*
  řízení motoru mot motPin1[mot], motPin2[mot]
                           0        0           stop
                           1        0           >>
                           0        1           <<
*/
byte motPin1 [] = {22,26,23,27,30,34,31,37};  //IN1 a IN3
byte motPin2 [] = {24,28,25,29,32,36,33,39};  //IN2 a IN4

//funkce
void lcdSvit (bool p) {  //lcdPodsviceni (0 | 1)
  digitalWrite(lcdSvitPin, p);
}

byte nactiTlacitka() {
  byte vrat;
  int analog;

  //        3
  //  5  1  0  2
  //        4
  analog = analogRead(0);
  if (analog < 50) vrat = 2;                        //RIGHT
  if ((analog > 700) && (analog < 1024)) vrat = 0;  //NONE
  if ((analog > 95) && (analog < 150)) vrat = 3;    //UP
  if ((analog > 250) && (analog < 350)) vrat = 4;   //DOWN
  if ((analog > 400) && (analog < 500)) vrat = 1;   //LEFT
  if ((analog > 600) && (analog < 750)) vrat = 5;   //SELECT
  return vrat;
}

String vratZnakSmeru(byte smer) {
  if (smer == 0) return "-";
  if (smer == 1) return ">";
  if (smer == 2) return "<";
  return "?";
}

void nastavParametryMotoru(byte cisloMotoru,
                           byte pauza1, byte rychlost1, byte smer1, byte cas1,
                           byte pauza2, byte rychlost2, byte smer2, byte cas2) {
  motor[cisloMotoru][0] = pauza1;
  motor[cisloMotoru][1] = rychlost1;
  motor[cisloMotoru][2] = smer1;
  motor[cisloMotoru][3] = cas1;

  motor[cisloMotoru][4] = pauza2;
  motor[cisloMotoru][5] = rychlost2;
  motor[cisloMotoru][6] = smer2;
  motor[cisloMotoru][7] = cas2;
}

void zobrazStav() {
  lcd.clear();
  //číslo motoru
  lcd.setCursor(0, 0);
  lcd.print("m");
  lcd.print(aktualniMotor);
  //pauza1
  lcd.setCursor(3, 0);
  lcd.print((String)motor[aktualniMotor][0] + " ");
  lcd.setCursor(5, 0);
  lcd.print("s");
  //rychlost1
  lcd.setCursor(7, 0);
  lcd.print((String)motor[aktualniMotor][1] + " ");
  lcd.setCursor(9, 0);
  lcd.print("%");
  //směr1
  lcd.setCursor(11, 0);
  lcd.print(vratZnakSmeru(motor[aktualniMotor][2]));
  //čas1
  lcd.setCursor(13, 0);
  lcd.print((String)motor[aktualniMotor][3] + " ");
  lcd.setCursor(15, 0);
  lcd.print("s");
  //pauza2
  lcd.setCursor(3, 1);
  lcd.print((String)motor[aktualniMotor][4] + " ");
  lcd.setCursor(5, 1);
  lcd.print("s");
  //rychlost2
  lcd.setCursor(7, 1);
  lcd.print((String)motor[aktualniMotor][5] + " ");
  lcd.setCursor(9, 1);
  lcd.print("%");
  //směr2
  lcd.setCursor(11, 1);
  lcd.print(vratZnakSmeru(motor[aktualniMotor][6]));
  //čas3
  lcd.setCursor(13, 1);
  lcd.print((String)motor[aktualniMotor][7] + " ");
  lcd.setCursor(15, 1);
  lcd.print("s");
}

void nastavKurzor() {
  byte misto[] = { 3, 7, 11, 13, 3, 7, 11, 13 };
  if (kurzor < 4) lcd.setCursor(misto[kurzor], 0);
  else lcd.setCursor(misto[kurzor], 1);
}

bool motVyp(byte mot) {   //pok jsou obě délky chodu 0 je motor odpojený
  if ((motor[mot][3]==0) && (motor[mot][7]==0)) {
    return (true);   //motor odpojený
  } else {
    return (false);  //motor běží
  }
}

void zobrazPrubehy() {
  bool vseVyp = true;
  lcd.setCursor(0,1);
  for (int m=0;m<=7;m++) {
    if (!motVyp(m)) {  //pouze pokud je motor zapnutý
      vseVyp=false;
      switch (stavreg[m]) {
        case 0: //odpočet do první sekvence
          if (beh[m][0]<10) lcd.print(" ");
          lcd.print(beh[m][0]);
          break;
        case 1: //odpočet prvního běhu
          if (beh[m][3]<10) lcd.print(" ");
          lcd.print(beh[m][3]);
          break;
        case 2: //odpočet do druhé sekvence
          if (beh[m][4]<10) lcd.print(" ");
          lcd.print(beh[m][4]);
          break;
        case 3: //odpočet do druhé sekvence
          if (beh[m][7]<10) lcd.print(" ");
          lcd.print(beh[m][7]);
          break;
      }
    } else {
      lcd.print("  ");
    }
  }
  lcd.setCursor(0,0);
  for (int m=0;m<=7;m++) {
    if (!motVyp(m)) {  //pouze pokud je motor zapnut
      switch (stavreg[m]) {
        case 0: //odpočet do první sekvence
          lcd.print("._");
          break;
        case 1: //odpočet prvního běhu
          lcd.print(".");
          lcd.print(vratZnakSmeru(beh[m][2]));
          break;
        case 2: //odpočet do druhé sekvence
          lcd.print(":_");
          break;
        case 3: //odpočet do druhé sekvence
          lcd.print(":");
          lcd.print(vratZnakSmeru(beh[m][6]));
          break;
      }
    } else {
      lcd.print("  ");
    }
  }
  if (vseVyp) {
    lcd.setCursor(0,0);
    lcd.print("motory vypnuty");
    lcd.setCursor(0,1);
    lcd.print("drz SELECT");
  }
}

void vynulujEPROM() {  //motor 8x8
  int pozice=ADRESA;
  Serial.println("zapis EPROM");
  for (byte m=0;m<=7;m++) {
    for (byte p=0;p<=7;p++) {
      EEPROM.write(pozice,0);
      pozice++;
      Serial.print(".");
    }
    Serial.println();
  }
}

void nactiEEPROM(byte mot) {  //načte parametry motoru č.mot
  int pozice=ADRESA+(mot*8);
  for (byte p=0;p<=7;p++) {
    EEPROM.get(pozice,motor[mot][p]);
    pozice++;
  }
}

void zapisEEPROM(byte mot) {  //zapíše parametry motoru č.mot
  int pozice=ADRESA+(mot*8);
  for (byte p=0;p<=7;p++) {
    EEPROM.write(pozice,motor[mot][p]);
    pozice++;
  }
}

void aktualizujBeh(byte mot) {   //zkopíruje parametry motor do beh
   for (byte i=0; i<=7; i++) {
      beh[mot][i]=motor[mot][i];
  }
}

void nastaveniParametru() {
  stisk = nactiTlacitka();  //čte vždy
  if (stisk == 0) {
    uvolni = false;
    if (millis()-mil4>PRODLEVA_NASTAVENI) {  //po 10s se vrátí zpět do průběhů
      zapisEEPROM(aktualniMotor);  //hodnota se zapíše hned natrvalo
      lcd.clear();
      mil4 = millis(); //nechá zapnuté podsvícení
      stav = 2; //prubehy
    }
  }
  if ((!uvolni) && (stisk != 0) && (millis() - mil1 > 500)) {
    mil4 = millis();
    uvolni = true;
    mil1 = millis();
    //        3
    //  5  1  0  2
    //        4
    if (stisk == 2) {  //doprava
      kurzor++;
      if (kurzor > 7) kurzor = 0;
    }
    if (stisk == 1) {  //doleva
      kurzor--;
      if (kurzor == 255) kurzor = 7;
    }
    if (stisk == 5) {  //select
      zapisEEPROM(aktualniMotor);  //hodnota se zapíše hned natrvalo
      aktualniMotor++;
      if (aktualniMotor > 7) aktualniMotor = 0;
    }
    if (stisk == 4) {                        //dolu
      if ((kurzor != 2) && (kurzor != 6)) {  //nenastavujeme směr, ale 0-99
        motor[aktualniMotor][kurzor]--;
        if (motor[aktualniMotor][kurzor] == 255) motor[aktualniMotor][kurzor] = 99;
        aktualizujBeh(aktualniMotor);
        nastavPWM(aktualniMotor);  //nastaví PWMka
      } else {  //nastavujeme směr
        motor[aktualniMotor][kurzor]--;
        if (motor[aktualniMotor][kurzor] == 255) motor[aktualniMotor][kurzor] = 2;
        aktualizujBeh(aktualniMotor);
      }
    }
    if (stisk == 3) {                        //nahoru
      if ((kurzor != 2) && (kurzor != 6)) {  //nenastavujeme směr, ale 0-99
        motor[aktualniMotor][kurzor]++;
        if (motor[aktualniMotor][kurzor] > 99) motor[aktualniMotor][kurzor] = 0;
        aktualizujBeh(aktualniMotor);
        nastavPWM(aktualniMotor);  //nastaví PWMka
      } else {  //nastavujeme směr
        motor[aktualniMotor][kurzor]++;
        if (motor[aktualniMotor][kurzor] > 2) motor[aktualniMotor][kurzor] = 0;
        aktualizujBeh(aktualniMotor);
      }
    }
#ifdef DEBUG
    debugVypisMotor(aktualniMotor);
#endif
    stav = 1;  //zobraz změny
  }
}

void nastavPWM(byte mot) {  //nastaví všechny PWM motoru podle sekvence
  if (!motVyp(mot)) {  //pokud není motor odpojen
    if ((stavreg[mot]==0) || (stavreg[mot]==1)) analogWrite(pwmPin[mot],map(motor[mot][1],0,99,MIN_PWM,255)); //sekvence první
    if ((stavreg[mot]==2) || (stavreg[mot]==3)) analogWrite(pwmPin[mot],map(motor[mot][5],0,99,MIN_PWM,255)); //sekvence druhá
#ifdef DEBUG
    Serial.print("m");
    Serial.print(mot);
    Serial.print("_pin ");
    Serial.print(pwmPin[mot]);
    Serial.print("~");
    if ((stavreg[mot]==0) || (stavreg[mot]==1)) Serial.println(motor[mot][1]);   //sekvence první
    if ((stavreg[mot]==2) || (stavreg[mot]==3)) Serial.println(motor[mot][5]); //sekvence druhá
#endif
  }
}

void startMot(byte mot) {  //spustí motor č.mot správným směrem
  //rozhoduje sekvence
  byte in1,in2,aktualniSmer,dobaBehu;

  if (!motVyp(mot)) {  //pokud není motor odpojen
    switch (stavreg[mot]) {    //načti správně směr pohybu
      case 1: //běží sekvence 1
        aktualniSmer=motor[mot][2];
        dobaBehu=motor[mot][3];
        break;
      case 3: //běží sekvence 2
        aktualniSmer=motor[mot][6];
        dobaBehu=motor[mot][7];
        break;
    }
    if (dobaBehu!=0) {  //pouze pokud by motor běžel nenulový čas nastavuj
      switch (aktualniSmer) {
        case 0:  //stojí
          in1 = LOW;
          in2 = LOW;
          break;
        case 1:  //směr >>
          in1 = HIGH;
          in2 = LOW;
          break;
        case 2:  //směr <<
          in1 = LOW;
          in2 = HIGH;
          break;
      }
      digitalWrite(motPin1[mot],in1);
      digitalWrite(motPin2[mot],in2);
#ifdef DEBUG
      Serial.print(mot);
      Serial.print("# ");
      Serial.print("START pin ");
      Serial.print(motPin1[mot]);
      Serial.print(",");
      Serial.print(motPin2[mot]);
      Serial.print(" = ");
      Serial.print(in1);
      Serial.print(", ");
      Serial.println(in2);
#endif
    }
  }
}


void stopMot(byte mot) {  //zastaví motor č.mot
  if (!motVyp(mot)) {  //pokud není motor odpojen
    digitalWrite(motPin1[mot],LOW);
    digitalWrite(motPin2[mot],LOW);
#ifdef DEBUG
    Serial.print(mot);
    Serial.print("# ");
    Serial.print("STOP pin ");
    Serial.print(motPin1[mot]);
    Serial.print(",");
    Serial.print(motPin2[mot]);
    Serial.println(" = 0, 0");
#endif
  }
}

void nastavRychlostPWM() {
  //---------------------------------------------- Set PWM frequency for D4 & D13 ------------------------------
  //TCCR0B = TCCR0B & B11111000 | B00000001;    // set timer 0 divisor to     1 for PWM frequency of 62500.00 Hz
  //TCCR0B = TCCR0B & B11111000 | B00000010;    // set timer 0 divisor to     8 for PWM frequency of  7812.50 Hz
  //TCCR0B = TCCR0B & B11111000 | B00000011;    // set timer 0 divisor to    64 for PWM frequency of   976.56 Hz (Default)
  //TCCR0B = TCCR0B & B11111000 | B00000100;    // set timer 0 divisor to   256 for PWM frequency of   244.14 Hz
  TCCR0B = TCCR0B & B11111000 | B00000101;    // set timer 0 divisor to  1024 for PWM frequency of    61.04 Hz

  //---------------------------------------------- Set PWM frequency for D11 & D12 -----------------------------
  //TCCR1B = TCCR1B & B11111000 | B00000001;    // set timer 1 divisor to     1 for PWM frequency of 31372.55 Hz
  //TCCR1B = TCCR1B & B11111000 | B00000010;    // set timer 1 divisor to     8 for PWM frequency of  3921.16 Hz
  //TCCR1B = TCCR1B & B11111000 | B00000011;    // set timer 1 divisor to    64 for PWM frequency of   490.20 Hz
  //TCCR1B = TCCR1B & B11111000 | B00000100;    // set timer 1 divisor to   256 for PWM frequency of   122.55 Hz
  TCCR1B = TCCR1B & B11111000 | B00000101;    // set timer 1 divisor to  1024 for PWM frequency of    30.64 Hz

  //---------------------------------------------- Set PWM frequency for D9 & D10 ------------------------------
  //TCCR2B = TCCR2B & B11111000 | B00000001;    // set timer 2 divisor to     1 for PWM frequency of 31372.55 Hz
  //TCCR2B = TCCR2B & B11111000 | B00000010;    // set timer 2 divisor to     8 for PWM frequency of  3921.16 Hz
  //TCCR2B = TCCR2B & B11111000 | B00000011;    // set timer 2 divisor to    32 for PWM frequency of   980.39 Hz
  //TCCR2B = TCCR2B & B11111000 | B00000100;    // set timer 2 divisor to    64 for PWM frequency of   490.20 Hz
  //TCCR2B = TCCR2B & B11111000 | B00000101;    // set timer 2 divisor to   128 for PWM frequency of   245.10 Hz
  //TCCR2B = TCCR2B & B11111000 | B00000110;    // set timer 2 divisor to   256 for PWM frequency of   122.55 Hz
  TCCR2B = TCCR2B & B11111000 | B00000111;    // set timer 2 divisor to  1024 for PWM frequency of    30.64 Hz

  //---------------------------------------------- Set PWM frequency for D2, D3 & D5 ---------------------------
  //TCCR3B = TCCR3B & B11111000 | B00000001;    // set timer 3 divisor to     1 for PWM frequency of 31372.55 Hz
  //TCCR3B = TCCR3B & B11111000 | B00000010;    // set timer 3 divisor to     8 for PWM frequency of  3921.16 Hz
  //TCCR3B = TCCR3B & B11111000 | B00000011;    // set timer 3 divisor to    64 for PWM frequency of   490.20 Hz
  //TCCR3B = TCCR3B & B11111000 | B00000100;    // set timer 3 divisor to   256 for PWM frequency of   122.55 Hz
  TCCR3B = TCCR3B & B11111000 | B00000101;    // set timer 3 divisor to  1024 for PWM frequency of    30.64 Hz

  //---------------------------------------------- Set PWM frequency for D6, D7 & D8 ---------------------------
  //TCCR4B = TCCR4B & B11111000 | B00000001;    // set timer 4 divisor to     1 for PWM frequency of 31372.55 Hz
  //TCCR4B = TCCR4B & B11111000 | B00000010;    // set timer 4 divisor to     8 for PWM frequency of  3921.16 Hz
  //TCCR4B = TCCR4B & B11111000 | B00000011;    // set timer 4 divisor to    64 for PWM frequency of   490.20 Hz
  //TCCR4B = TCCR4B & B11111000 | B00000100;    // set timer 4 divisor to   256 for PWM frequency of   122.55 Hz
  TCCR4B = TCCR4B & B11111000 | B00000101;    // set timer 4 divisor to  1024 for PWM frequency of    30.64 Hz

  //---------------------------------------------- Set PWM frequency for D44, D45 & D46 ------------------------
  //TCCR5B = TCCR5B & B11111000 | B00000001;    // set timer 5 divisor to     1 for PWM frequency of 31372.55 Hz
  //TCCR5B = TCCR5B & B11111000 | B00000010;    // set timer 5 divisor to     8 for PWM frequency of  3921.16 Hz
  //TCCR5B = TCCR5B & B11111000 | B00000011;    // set timer 5 divisor to    64 for PWM frequency of   490.20 Hz
  //TCCR5B = TCCR5B & B11111000 | B00000100;    // set timer 5 divisor to   256 for PWM frequency of   122.55 Hz
  TCCR5B = TCCR5B & B11111000 | B00000101;    // set timer 5 divisor to  1024 for PWM frequency of    30.64 Hz
}

//=== funkce debug
#ifdef DEBUG
void debugVypisMotor(byte mot) {
  if (!motVyp(mot)) {  //pokud není motor odpojen
    Serial.print("m#");
    Serial.print(mot);
    Serial.print("\t");
    for (byte p = 0; p <= 7; p++) {
      Serial.print(motor[mot][p]);
      Serial.print("\t");
    }
    Serial.println();
  }
}
#endif

//==================================================================
void setup() {

  for (byte i=0;i<=7;i++) {   //nastav 8 pwmpinů
    pinMode(pwmPin[i],OUTPUT);
    pinMode(motPin1[i],OUTPUT);
    pinMode(motPin2[i],OUTPUT);
  }
  //vynulujEPROM(); //stačí spustit 1x při nové instalaci
#ifdef DEBUG
  Serial.begin(BAUD_SPEED);
#endif
  lcd.begin(16, 2);
  lcd.clear();
  pinMode(lcdSvitPin, OUTPUT);
  lcdSvit(true);
  lcd.setCursor(0, 0);
  lcd.print(VER);
#ifdef DEBUG
  lcd.print("bug");
#endif
  lcd.setCursor(0, 1);
  lcd.print("pamet");

  //načti všechny motory z EEPROMky
  for (byte m=0; m<=7;m++) {
    nactiEEPROM(m);
    aktualizujBeh(m);
    stopMot(m);   //všechno zastav
    stavreg[m]=0;  //na začátku všechny motory začínají od stavu 0 odpočet
    lcd.print(".");
    delay(100);
  }

#ifdef DEBUG
  Serial.println("vypis");
  for (byte m = 0; m <= 7; m++) {
    debugVypisMotor(m);
  }
#endif
  lcd.blink();  //zapne blikající kurzor
}

void loop() {
  switch (stav) {
    case 0:                     //nastavení
      nastaveniParametru();
      break;
    case 1:  //zobrazení změn při nastavování motorů
      if (nactiTlacitka()==0) { //nic není stisknuto
        zobrazStav();
        nastavKurzor();
        mil4 = millis();
        stav = 0;
      }
      break;
    case 2:  //reálný čas zobrazuje průběhy
      if (millis()-mil2 > 1000) {  //pouze 1x za sekundu
        mil2=millis();
        zobrazPrubehy();
      }
      stisk = nactiTlacitka();  //čte vždy
      if (stisk == 0) {
        mil3 = millis();
        if (millis()-mil4>PRODLEVA_ZHASNUTI) {  //po XXms zhasne
          lcdSvit(false);
        }
      }
      if (stisk != 0) {   //stisk čehokoli zapne podsvícení
        mil4 = millis();
        lcdSvit(true);
      }
      if (((millis()-mil3 > 2000)) && (stisk == 5)) { //drženo déle jak 2s přepne nastavení
        lcd.clear();
        lcd.setCursor(2,0);
        lcd.print("nastaveni");
        lcd.setCursor(2,1);
        lcd.print("parametru...");
        stav = 1;  //nastavování motorů
      }
      break;
  }
  if (millis() - mil6>1000) {  //stane se vždy po uplynutí CLK ms
    for (int m=0;m<=7;m++) { //pro každý motory
      switch (stavreg[m]) {  //podle toho v jaké fázi je
        case 0: //odpočet do spuštění první sekvence
          if (beh[m][0]==0) {  //čas uplynul
            //zapni to
            stavreg[m] = 1;    //posunuji se na běh motoru
            nastavPWM(m);   //nastav PWM pro motor podle stavu
            startMot(m);    //zapne motor
            beh[m][0]=motor[m][0];  //načti znovu odpočet z nastavení
          } else {
              beh[m][0]--;       //odečti čas
          }
          break;
        case 1: //odpočet běhu sekv 1
          if (beh[m][3]==0) {  //čas uplynul
            //motor již běží
            stavreg[m] = 2;    //posunuji se na odpočet k druhé sekvenci
            if (motor[m][4]!=0) stopMot(m); //zastav motor pokud není nulová prodleva
            beh[m][3]=motor[m][3];  //načti znovu odpočet z nastavení
          } else {
              beh[m][3]--;       //odečti čas
          }
          break;
        case 2: //odpočet do druhého běhu
          if (beh[m][4]==0) {  //čas uplynul
            //zapni to
            stavreg[m] = 3;    //posunuji se běh motoru druhá sekv
            nastavPWM(m);   //nastav PWM pro motor podle stavu
            startMot(m);   //zapne motor
            beh[m][4]=motor[m][4];  //načti znovu odpočet z nastavení
          } else {
              beh[m][4]--;       //odečti čas
          }
          break;
        case 3: //odpočet druhého běhu sekv 2
          if (beh[m][7]==0) {  //čas uplynul
            //motor již běží
            stavreg[m] = 0;    //posunuji se odpočet první sekvence
            if (motor[m][0]!=0) stopMot(m); //zastav motor pokud není nulová prodleva
            beh[m][7]=motor[m][7];  //načti znovu odpočet z nastavení
          } else {
              beh[m][7]--;       //odečti čas
          }
          break;
      }
    }
    mil6=millis();
  }
}
