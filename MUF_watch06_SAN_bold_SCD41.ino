#include <WiFi.h>
#include <SPI.h>
#include <Wire.h>
#include <time.h>
#include <esp_sleep.h>  // Wymagane do obsługi light-sleep
#include <WiFiUdp.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include "esp_wifi.h"
#include "esp_bt.h"
#include "driver/uart.h"
#include "esp_pm.h"
#include <OneWire.h>            //do DS1820 Dallas temp sensor
#include <DallasTemperature.h>  //do DS1820 Dallas temp sensor
#include <driver/adc.h>
#include "driver/temperature_sensor.h"
#include <ThingSpeak.h>
#include <math.h>
//#include "esp_pm.h"       // Biblioteka zarządzania energią z ESP-IDF (jest wbudowana w Arduino IDE)
#include "esp_sntp.h"     // Poprawny nagłówek SNTP dla Arduino ESP32
#include <Preferences.h>  //Do korzystania z pamięci trwałej Flash (=NVS)
Preferences prefs;        //tworzymy obiekt prefs
#include <SensirionI2cScd4x.h>
#include <LiquidCrystal_I2C.h>
// Definicja pinów I2C dla XIAO ESP32-C3
#define I2C_SDA 6  // Pin D4 to GPIO 6
#define I2C_SCL 7  // Pin D5 to GPIO 7

// ===== Piny LED i przycisk =====
const uint8_t PIN_BUTTON = D6;     // przycisk do GND
const uint8_t PIN_LED_GREEN = D7;  // zielona LED
const uint8_t PIN_LED_RED = D10;   // czerwona LED

// Ustawienie adresu LCD na 0x27 (często też 0x3F), ekran 20 znaków, 4 linie
LiquidCrystal_I2C lcd(0x27, 20, 4);

//Do obsługi stron (wyświetlaneie NCDXF)
uint8_t ncdxfPage = 0;
bool lastButtonState = HIGH;



//ZMIENNE DO LED Zielonej - Dobra propagacja
unsigned long lastPropBlink = 0;
float mufGood = 20.0;
float mufGoodNight = 9.5;
int sfiGood = 120;
const int kGood = 1;  // Stała niezmienna w cyklu
bool excellentPropagation = false;
int ssnEstimated;

// Globalne obiekty sieciowe
WiFiUDP udp;
WiFiClient client;  // Do ThingSpeak
const int ntpServerPort = 123;

// Klucze do ThingSpeak
const char *myWriteAPIKey = "3Z7ASSXZ1TOUBADA";
const char *myReadAPIKey = "94EMP60DWGDF2B8K";
const char *myWriteAPIKey2 = "60LAHJGERUHRK6DP";
const char *myReadAPIKey2 = "S9YS4D40X11RUYWV";

// Zmienne czasu (W light-sleep nie potrzebują już RTC_DATA_ATTR)
int hours, minutes, seconds, day, month, year;
int dayOfYear;
int utcHours;
int wday;  //day of the week
const char *monthName;
const char *monthNames[] = {
  "JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE",
  "JULY", "AUGUST", "SEPTEMBER", " OCTOBER", "NOVEMBER", "DECEMBER"
};

// Dane sieci WiFi
const char *ssid = "UPCHELAFIT";
const char *password = "Papuvege100";
const char *tzString = "CET-1CEST-2,M3.5.0/2,M10.5.0/3";
const char *ntpServer1 = "tempus2.gum.gov.pl";
const char *ntpServer2 = "pl.pool.ntp.org";

bool syncOK;  //zmienna potweirdzająca synchronizację czasu

const long gmtOffset_sec = 3600;
const int daylightOffset_sec = 3600;

// POPRAWIONE: Pełny, właściwy link do bazy danych stacji jonosond dla MUF
const char *muf_api_url = "https://kc2g.com";

unsigned long lastSecond = 0;
unsigned long last30min = 0;
unsigned long last2h = 0;

int lastMinuteMUF = -1;
int lastHourAKSFI = -1;
bool ntpDoneToday = false;
int lastMinuteUpdate;
int lastExecutedMinute = -1;

int calibrationMinutes;

const unsigned long INTERVAL_30MIN = 1800000UL;
const unsigned long INTERVAL_2H = 7200000UL;

// Zmienne systemowe i sensoryczne
temperature_sensor_handle_t temp_handle = NULL;
#define ADC_CHANNEL 0  //D0
#define BUZZER_PIN 1   //D1
#define minFreq 10
#define maxFreq 80

bool lcdFull = true;
bool buttonPressed = false;
bool longPressDone = false;
unsigned long buttonPressTime = 0;

unsigned long lastRadBlink = 0;
bool radLedState = false;
bool alarmRed = false;
bool alarmRed2 = false;

//bool firstRun = true;

bool mufOK = false;
bool aksfiOK = false;
float rc;  // Temperatura wewn. ESP32
float voltage;
float muf3000 = 0.0;  // Zmienna na pobraną wartość MUF
float fof2 = 0;       // parametr FoF2
int A_index = -1;
int K_index = -1;
int SFI = -1;
String Xray;
bool blinkActive = false;
bool blinkToggle = false;
unsigned long lastBlinkMillis = 0;
const unsigned long BLINK_INTERVAL = 950;  // ms

char lcdBuffer[24];  // Buffer do linii wyświetlacza Rozmiar 24 daje bezpieczny zapas pamięci

// Zmienna globalna na temperaturę
float tempDallas = 0.0f;
// Inicjalizacja OneWire oraz DallasTemperature
OneWire oneWire(4);  //Czujnik DS1820 na D2 (czyli GPIO4)
DallasTemperature sensors(&oneWire);
float tempCorrection = -1.0f;  //Korekta temperatury czujnika

float rad;
int tvoc;
int co2;
bool syncDone = false;
bool syncLongPressDone = false;

// ==================================================
// Sensirion SCD41 - Czujnik CO2, Temp i RH
// ==================================================
SensirionI2cScd4x scd41;  //Obiekt
#define SCD41_I2C_ADDR 0x62
uint16_t CO2 = 0;
uint32_t CO2Sum = 0;
uint16_t CO2Av = 0;
uint8_t CO2MeasurementNumber = 0;
bool SCD41MeasurementActive = false;
bool error;
bool SCD41CycleTriggered = false;
unsigned long nextCO2MeasurementStart = 0;
unsigned long SCD41NextReadTime = 0;
bool freshStart = 0;




const char *ncdxfBeacon[18] = {
  "4U1UN", "VE8AT", "W6WX", "KH6RS", "ZL6B", "VK6RBP", "JA2IGY", "RR9O", "VR2B",
  "4S7B", "ZS6DN", "5Z4B", "4X6TU", "OH2B", "CS3B", "LU4AA", "OA4B", "YV5B"
};

//Dni tygodnia do wyświetlania
const char *daysOfWeek[] = {
  "Sun",
  "Mon",
  "Tue",
  "Wed",
  "Thu",
  "Fri",
  "Sat"
};



//zmienne do synchr czasu
#include <sys/time.h>
#include <esp_timer.h>
#include <limits.h>
int64_t drift = 0;  // offset w milisekundach
float driftAv = 0;  // korekta driftu
int calculatedDrift;
//bool firstRun = true;
// Dane zapisane przez callback SNTP
volatile bool ntpSyncReceived = false;
volatile int64_t ntpServerTimeUs = 0;
volatile int64_t ntpCallbackMonoUs = 0;

bool SAN;     //Flaga wyświetlania w systemie SAN (inaczej w arabskim)
bool noWait;  //Flag - nie czekamy w pętli loop gdy już czekaliśmy z powodu migania LED
// ============================================================
// ZMIENNE DLA displayBoldTime()
// BEZ UTC - NIE ZMIENIAMY
// ============================================================
byte previousDigits[6] = {
  255, 255, 255, 255, 255, 255
};
byte currentDigits[6];
byte uniqueDigits[6];
byte uniqueCount;

//============================================================
//Zmienne do beaconów NCDXF
int slot20;
int slot17;
int slot15;
int slot12;
int slot10;

// ============================================================
// ZMIENNE DLA displayBoldUTCTime()
// HH:MM:SS UTC:HH:MM
// ============================================================
byte previousUTCDigits[8] = { 255, 255, 255, 255, 255, 255, 255, 255 };
byte currentUTCDigits[8];
byte uniqueUTCDigits[8];
byte uniqueUTCCount;

// Pogrubione cyfry
// ============================================================
// Pogrubione cyfry 0-9, LCD HD44780 5x8
// ============================================================
const byte boldDigits[10][8] = {
  // 0
  {
    B01110,
    B11111,
    B11011,
    B11011,
    B11011,
    B11011,
    B11111,
    B01110 },
  // 1
  {
    B00110,
    B01110,
    B11110,
    B00110,
    B00110,
    B00110,
    B00110,
    B11111 },
  // 2
  {
    B01110,
    B11111,
    B00011,
    B00110,
    B01100,
    B11000,
    B11111,
    B11111 },
  // 3
  {
    B01110,
    B11111,
    B00011,
    B00110,
    B00011,
    B00011,
    B11111,
    B01110 },
  // 4
  {
    B00011,
    B00111,
    B01111,
    B11011,
    B11111,
    B11111,
    B00011,
    B00011 },
  // 5
  {
    B11111,
    B11111,
    B11000,
    B11110,
    B00111,
    B00011,
    B11111,
    B01110 },
  // 6
  {
    B00111,
    B01110,
    B11000,
    B11110,
    B11111,
    B11011,
    B11111,
    B01110 },
  // 7
  {
    B11111,
    B11111,
    B00011,
    B00110,
    B01100,
    B01100,
    B01100,
    B01100 },
  // 8
  {
    B01110,
    B11111,
    B11011,
    B01110,
    B11011,
    B11011,
    B11111,
    B01110 },
  // 9
  {
    B01110,
    B11111,
    B11011,
    B11111,
    B00011,
    B00011,
    B11111,
    B01110 }
};

const byte SANdigits[10][8] = {
  // 0
  {
    B11111,
    B11111,
    B11011,
    B11011,
    B11011,
    B11011,
    B11111,
    B11111 },
  // 1
  {
    B00110,
    B00110,
    B00110,
    B00110,
    B00110,
    B00110,
    B00110,
    B00110 },
  // 2
  {
    B11111,
    B11111,
    B00000,
    B00000,
    B00000,
    B00000,
    B11111,
    B11111 },
  // 3
  {
    B11111,
    B11111,
    B00011,
    B00011,
    B00011,
    B00011,
    B11111,
    B11111 },
  // 4
  {
    B11011,
    B11011,
    B11011,
    B11011,
    B11011,
    B11011,
    B11111,
    B11111 },
  // 5
  {
    B11000,
    B11000,
    B11000,
    B11000,
    B11000,
    B11000,
    B11111,
    B11111 },
  // 6
  {
    B11111,
    B11111,
    B11000,
    B11000,
    B11000,
    B11000,
    B11000,
    B11000 },
  // 7
  {
    B11111,
    B11111,
    B00011,
    B00011,
    B00011,
    B00011,
    B00011,
    B00011 },
  // 8
  {
    B11111,
    B11111,
    B11011,
    B11011,
    B11011,
    B11011,
    B11011,
    B11011 },
  // 9
  {
    B00011,
    B00011,
    B00011,
    B00011,
    B00011,
    B00011,
    B11111,
    B11111 }
};

//Malutkie T
byte smallT[8] = {
  B00000,
  B00000,
  B11111,
  B00100,
  B00100,
  B00100,
  B00100,
  B00000
};
//Malutkie U
byte smallU[8] = {
  B00000,
  B00000,
  B10001,
  B10001,
  B10001,
  B10001,
  B01110,
  B00000
};

//Malutkie o do stopni temperatury
byte smallo[8] = {
  B01100,
  B10010,
  B10010,
  B01100,
  B00000,
  B00000,
  B00000,
  B00000
};

//Malutkie z do czasu UTC / Zulu
byte smallz[8] = {
  B00000,
  B00000,
  B11111,
  B00110,
  B01100,
  B11000,
  B11111,
  B00000
};

void displayBoldTime(int hours, int minutes, int seconds, int xposition) {
  // ----------------------------------------------------------
  // 1. Rozbicie czasu na cyfry
  // ----------------------------------------------------------
  currentDigits[0] = hours / 10;
  currentDigits[1] = hours % 10;
  currentDigits[2] = minutes / 10;
  currentDigits[3] = minutes % 10;
  currentDigits[4] = seconds / 10;
  currentDigits[5] = seconds % 10;
  // ----------------------------------------------------------
  // 2. Sprawdzenie, czy czas w ogóle się zmienił
  // ----------------------------------------------------------
  bool changed = false;
  for (byte i = 0; i < 6; i++) {
    if (currentDigits[i] != previousDigits[i]) {
      changed = true;
      break;
    }
  }
  if (!changed)
    return;
  // ----------------------------------------------------------
  // 3. Znajdź wszystkie unikalne cyfry NOWEGO czasu
  // ----------------------------------------------------------
  uniqueCount = 0;
  for (byte i = 0; i < 6; i++) {
    bool exists = false;
    for (byte j = 0; j < uniqueCount; j++) {
      if (uniqueDigits[j] == currentDigits[i]) {
        exists = true;
        break;
      }
    }
    if (!exists) {
      uniqueDigits[uniqueCount] = currentDigits[i];
      uniqueCount++;
    }
  }
  // ----------------------------------------------------------
  // 4. Załaduj CAŁY nowy zestaw CGRAM
  // ----------------------------------------------------------
  for (byte i = 0; i < uniqueCount; i++) {
    lcd.createChar(
      i,
      // ładujemy SANdigits albo BoldDigits !
      (byte *)(SAN ? SANdigits[uniqueDigits[i]] : boldDigits[uniqueDigits[i]]));
  }
  // ----------------------------------------------------------
  // 5. Zmapuj cyfry na sloty CGRAM
  // ----------------------------------------------------------
  byte mapped[6];
  for (byte i = 0; i < 6; i++) {
    for (byte j = 0; j < uniqueCount; j++) {
      if (currentDigits[i] == uniqueDigits[j]) {
        mapped[i] = j;
        break;
      }
    }
  }
  // ----------------------------------------------------------
  // 6. Wypisz CAŁY zegar
  // ----------------------------------------------------------
  lcd.setCursor(xposition, 1);
  lcd.write(mapped[0]);
  lcd.write(mapped[1]);
  lcd.print(':');
  lcd.write(mapped[2]);
  lcd.write(mapped[3]);
  lcd.print(':');
  lcd.write(mapped[4]);
  lcd.write(mapped[5]);
  lcd.print((syncOK) ? "*" : "F");
  // ----------------------------------------------------------
  // 7. Zapamiętaj aktualny czas
  // ----------------------------------------------------------
  for (byte i = 0; i < 6; i++) {
    previousDigits[i] = currentDigits[i];
  }
}


//FUNKCJA CALLBACK do mierzenia drift
// Callback musi być zarejestrowany przed configTzTime()
void ntpSyncCallback(struct timeval *tv) {
  if (tv == nullptr) {
    return;
  }
  const int64_t serverTimeUs =
    ((int64_t)tv->tv_sec * 1000000LL) + tv->tv_usec;

  const int64_t callbackMonoUs = esp_timer_get_time();
  // Najpierw zapisujemy dane, a flagę ustawiamy na końcu.
  ntpServerTimeUs = serverTimeUs;
  ntpCallbackMonoUs = callbackMonoUs;
  ntpSyncReceived = true;
}

//NOWA - n pomiarów i wyciąganie Average
bool syncTime() {
  if (WiFi.status() != WL_CONNECTED) {
    return false;
  }
  lcd.clear();
  lcd.setCursor(3, 2);
  lcd.print("NTP time sync");
  int64_t totalDriftMs = 0;
  int successfulMeasurements = 0;
  const int targetMeasurements = 4;
  const uint32_t timeoutMs = 5000;
  for (int i = 0; i < targetMeasurements; i++) {
    ntpSyncReceived = false;
    struct timeval tvBefore;
    if (gettimeofday(&tvBefore, nullptr) != 0) {
      continue;  // Pomija ten pomiar w przypadku błędu
    }
    const int64_t localBeforeUs = ((int64_t)tvBefore.tv_sec * 1000000LL) + tvBefore.tv_usec;
    const int64_t monoBeforeUs = esp_timer_get_time();
    // Wymuszenie ponownej synchronizacji z serwerem NTP
    configTzTime(tzString, ntpServer1, ntpServer2);
    uint32_t startMs = millis();
    while (!ntpSyncReceived && (uint32_t)(millis() - startMs) < timeoutMs) {
      delay(20);
    }
    // Jeśli nie odebrano pakietu w timeout, pomijamy tę iterację
    if (!ntpSyncReceived) {
      continue;
    }
    const int64_t serverTimeUs = ntpServerTimeUs;
    const int64_t callbackMonoUs = ntpCallbackMonoUs;
    const int64_t localPredictedUs = localBeforeUs + (callbackMonoUs - monoBeforeUs);
    const int64_t offsetUs = localPredictedUs - serverTimeUs;
    const int64_t offsetMs = offsetUs / 1000LL;
    // Odrzucamy ewidentnie błędny wynik pojedynczego pomiaru
    if (llabs(offsetMs) >= 100000LL) {
      continue;
    }
    //Mignięcie
    blinkRed(1);
    // Sumowanie driftu z bieżącego pomiaru
    totalDriftMs += offsetMs;
    successfulMeasurements++;
    Serial.println(offsetMs);
    // Krótka przerwa między zapytaniami NTP, aby nie przeciążyć serwera
    if (i < targetMeasurements - 1) {
      delay(50);  //tylko 50 bo dodaje się czas blinku LED
    }
  }
  // Sprawdzamy, czy udało się zebrać jakiekolwiek poprawne pomiary
  if (successfulMeasurements == 0) {
    return false;
  }
  // Obliczenie średniego driftu z udanych pomiarów
  drift = totalDriftMs / (int64_t)successfulMeasurements;
  Serial.print(" drift");
  Serial.println(drift);
  if (drift < -60000 || drift > 60000) {
    drift = 0;
    Serial.println("Błąd - drift za duży/mały (powyżej minuty) !");
    Serial.println("zatem drift = 0");
  }
  // Korekta RTC (skasowanie driftu) dopiero na samym końcu
  driftAv = driftAv + drift / 2;  //
  // Zapisanie driftAv do Flash (NVS)
  prefs.begin("nvs", false);
  prefs.putFloat("driftAv", driftAv);
  prefs.end();
  return true;
}

void blinkGreen(int blinkTimes) {
  for (int i = 0; i < blinkTimes; i++) {
    digitalWrite(PIN_LED_GREEN, HIGH);
    vTaskDelay(pdMS_TO_TICKS(150));
    digitalWrite(PIN_LED_GREEN, LOW);
    if (i < blinkTimes - 1) vTaskDelay(pdMS_TO_TICKS(150));
  }
  noWait = 1;
}

void blinkRed(int blinkTimes) {
  for (int i = 0; i < blinkTimes; i++) {
    digitalWrite(PIN_LED_RED, HIGH);
    vTaskDelay(pdMS_TO_TICKS(150));
    digitalWrite(PIN_LED_RED, LOW);
    if (i < blinkTimes - 1) vTaskDelay(pdMS_TO_TICKS(150));
  }
  noWait = 1;
}

void blinkReadAndGreen() {
  for (int i = 0; i < 3; i++) {
    digitalWrite(PIN_LED_RED, HIGH);
    digitalWrite(PIN_LED_GREEN, HIGH);
    vTaskDelay(pdMS_TO_TICKS(150));
    digitalWrite(PIN_LED_RED, LOW);
    digitalWrite(PIN_LED_GREEN, LOW);
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}


// Funkcja do łączenia się z WiFi
void connectToWiFi() {
  WiFi.begin(ssid, password);
  WiFi.setTxPower(WIFI_POWER_2dBm);
  digitalWrite(PIN_LED_GREEN, HIGH);
  Serial.print("Łączenie z WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(100);
    Serial.print(".");
  }
  Serial.println("\nPołączono z WiFi!");
  lcd.clear();
  lcd.setCursor(1, 2);
  lcd.print("Connected to WiFi");
  //CZEKANIE NA IP:
  unsigned long ipWaitStart = millis();
  while (WiFi.localIP() == IPAddress(0, 0, 0, 0) && millis() - ipWaitStart < 500) {
    delay(50);
  }

  //delay(200);  // Margines na rozgłoszenie DNS (zapobiega błędowi -1)
}

// Pobieranie czasu surowego NTP
unsigned long getNTPTime() {
  if (WiFi.status() != WL_CONNECTED) return 0;

  byte packetBuffer[48] = { 0 };
  packetBuffer[0] = 0b11100011;

  udp.beginPacket(ntpServer1, ntpServerPort);
  udp.write(packetBuffer, 48);
  udp.endPacket();

  unsigned long startAttemptTime = millis();
  const unsigned long responseTimeout = 5000;

  while (millis() - startAttemptTime < responseTimeout) {
    int packetSize = udp.parsePacket();
    if (packetSize) {
      udp.read(packetBuffer, 48);
      unsigned long highWord = word(packetBuffer[40], packetBuffer[41]);
      unsigned long lowWord = word(packetBuffer[42], packetBuffer[43]);
      unsigned long secondsSince1900 = (highWord << 16) | lowWord;
      return secondsSince1900 - 2208988800UL;
    }
    delay(20);
  }
  return 0;
}

// Delikatnie kompensuje wewnętrzny zegar RTC.
// Powinna być wywoływana co 30 minut.
// W tej metodzie  linijka adj.tv_usec = (driftMs % 1000) * 1000; zachowa się niepoprawnie, jeśli podasz ujemną wartość driftMs.
//W języku C/C++ wynik operacji % dla liczby ujemnej jest ujemny (np. -1500 % 1000 da -500).
//Pole tv_usec w strukturze timeval musi być wartością dodatnią.
/*void compensateRTC(long driftMs) {
  struct timeval adj;
  // Przeliczenie milisekund na sekundy i mikrosekundy
  adj.tv_sec = driftMs / 1000;
  adj.tv_usec = (driftMs % 1000) * 1000;
  // adjtime płynnie koryguje czas systemowy (zintegrowany z RTC w ESP32)
  // Drugi parametr (NULL) oznacza, że nie pobieramy informacji o poprzedniej, niedokończonej korekcie
  adjtime(&adj, NULL);
}*/

void RTCCorrection() {
  //======Korekta RTC o drift  co 10mn ====
  //Kompensacja temperaturowa
  //tempRead(); //odczytane wcześniej zanim CPU się zagrzał
  float compensationTemp = round((38 - rc) * 1.00f);
  Serial.print("compensationTemp=");
  Serial.println(compensationTemp);  // kompensacja xxx ms / 1 stopień (około 1ms/1st./60mn)
  //Obliczenie korektyw ms na 10mn
  calculatedDrift = -(compensationTemp / 6.0f) - (driftAv / 144.0f);  //Przeliczenie compensation Temp z 60m na 10mn.
  //Przeliczenie driftAv z 24h na 10mn (podzielnie przez 144).   Obliczamy sumaryczną korektę, driftAv przeliczamy z dobowego na półgodzinny (:48)
  compensateRTC(calculatedDrift);  // Application - wysyłamy ze zmieniony znakiem!
                                   //
}

//Nedobra:
/*
void compensateRTC(long driftMs) {
  struct timeval adj;
  // Bezpieczne przeliczenie dla wartości dodatnich i ujemnych
  adj.tv_sec = driftMs / 1000;
  adj.tv_usec = (driftMs % 1000) * 1000;
  // Wykonana korekta struktury: tv_usec nie może być ujemne
  if (adj.tv_usec < 0) {
    adj.tv_sec -= 1;
    adj.tv_usec += 1000000;
  }
  adjtime(&adj, NULL);
  printLine0();
}
*/

void compensateRTC(int driftMs) {  //MAKSYMALNA KOMPENSACJA +/-35mn bez ryzyka przepełnienia
  struct timeval adj;
  // Dla ±35 min (180 000 ms) long w  wystarczy
  adj.tv_sec = driftMs / 1000;
  adj.tv_usec = (driftMs % 1000) * 1000;
  // Normalizacja: tv_usec musi być >= 0
  if (adj.tv_usec < 0) {
    adj.tv_sec -= 1;
    adj.tv_usec += 1000000;
  }
  adjtime(&adj, NULL);
  printLine0();
}




void getTime() {
  setenv("TZ", tzString, 1);
  tzset();
  time_t now = time(nullptr);
  // 1. POBIERANIE CZASU LOKALNEGO
  struct tm *timeinfo = localtime(&now);
  hours = timeinfo->tm_hour;
  minutes = timeinfo->tm_min;
  seconds = timeinfo->tm_sec;
  day = timeinfo->tm_mday;
  month = timeinfo->tm_mon + 1;
  year = timeinfo->tm_year + 1900;
  monthName = monthNames[month];
  wday = timeinfo->tm_wday;  // Dzień tygodnia (0-6)
  // 2. POBIERANIE CZASU UTC
  struct tm *utcInfo = gmtime(&now);
  utcHours = utcInfo->tm_hour;  // Zapisujemy bezpośrednio jako int do zmiennej globalnej!
  // 3. OBLICZENIA DLA KOLEJNEGO DNIA
  // Ponieważ gmtime mogło nadpisać wewnętrzny bufor, dla pewności bazujemy na danych lokalnych
  // Przywracamy strukturę lokalną do modyfikacji
  timeinfo = localtime(&now);
  timeinfo->tm_mday += 1;
  mktime(timeinfo);
  dayOfYear = timeinfo->tm_yday + 1;
}





// stara bez UTC
/*
// Odczyt aktualnego czasu z RTC do zmiennych globalnych
void getTime() {
  setenv("TZ", tzString, 1);
  tzset();
    time_t now = time(nullptr);
  struct tm *timeinfo = localtime(&now);
    // Aktualny czas i data
  hours = timeinfo->tm_hour;
  minutes = timeinfo->tm_min;
  seconds = timeinfo->tm_sec;
  day = timeinfo->tm_mday;
  month = timeinfo->tm_mon + 1;
  year = timeinfo->tm_year + 1900;
  monthName = monthNames[month];
    // Pobranie dnia tygodnia dla aktualnej daty
  wday = timeinfo->tm_wday;  // Pobieramy dzień tygodnia (0-6, gdzie 0 to niedziela)
  // Obliczenia dla kolejnego dnia (dayOfYear)
  timeinfo->tm_mday += 1; // Zwiększamy dzień o 1, aby uzyskać kolejny dzień
  mktime(timeinfo);       // Normalizujemy strukturę za pomocą mktime
  dayOfYear = timeinfo->tm_yday + 1; // Zapisujemy dzień roku
}*/

// Pomiar napięcia ADC
float measureVoltage() {
  analogReadResolution(12);
  analogSetPinAttenuation(ADC_CHANNEL, ADC_11db);
  pinMode(ADC_CHANNEL, INPUT);
  delay(50);

  unsigned long sum = 0;
  for (int i = 0; i < 10; ++i) {
    sum += analogRead(ADC_CHANNEL);
    delay(10);
  }
  float avgRaw = (float)sum / 10;
  const float VREF = 3.830f;
  const float MAX_ADC = 4095.0f;
  return (avgRaw / MAX_ADC) * VREF;
}

// Generator dźwięków Buzzerem
void beep(int n) {
  for (int i = 0; i < n; i++) {
    tone(BUZZER_PIN, 1600 - hours * 50);
    delay(120);
    noTone(BUZZER_PIN);
    delay(120);
  }
}

// Pobieranie danych z Thingspeak
void thingspeakDownload() {
  ThingSpeak.begin(client);
  rad = ThingSpeak.readFloatField(2600492, 1, myReadAPIKey2);
  tvoc = ThingSpeak.readFloatField(2600492, 2, myReadAPIKey2);
  co2 = ThingSpeak.readFloatField(2600492, 3, myReadAPIKey2);
}

// Odczyt wewnętrznego sensora temperatury struktury ESP32C3
void tempRead() {
  temperature_sensor_config_t custom_config = {};
  custom_config.range_min = 0;
  custom_config.range_max = 80;
  custom_config.clk_src = TEMPERATURE_SENSOR_CLK_SRC_DEFAULT;

  temperature_sensor_install(&custom_config, &temp_handle);
  temperature_sensor_enable(temp_handle);
  temperature_sensor_get_celsius(temp_handle, &rc);
  temperature_sensor_disable(temp_handle);
  temperature_sensor_uninstall(temp_handle);
  temp_handle = NULL;

  if (rc < custom_config.range_min || rc > custom_config.range_max || rc == 0) {
    rc = 25;
    return;
  }
}

/*
// Zwracanie godziny UTC jako tekst
String UTCtime() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo)) return "ERR";
  int utc_hours = timeinfo.tm_hour - (gmtOffset_sec + daylightOffset_sec) / 3600;
  if (utc_hours < 0) utc_hours += 24;
  return String(utc_hours);
}*/

bool readMUF() {
  Serial.println("\n===========================================");
  Serial.println("[Debug-MUF] ROZPOCZĘCIE POBIERANIA JONOGRAMU");
  Serial.println("==============================================");

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[Debug-MUF][BŁĄD] Brak sieci WiFi. Przerywam.");
    return false;
  }

  WiFiClientSecure ssl_client;
  ssl_client.setInsecure();  // Pominięcie sprawdzania urzędów CA (całkowicie likwiduje błąd -1)
  ssl_client.setTimeout(90);
  HTTPClient http;

  const char *pancerny_link_muf = "https://prop.kc2g.com/api/stations.json";
  Serial.printf("[Debug-MUF] WYMUSZONY ADRES DOCELOWY: %s\n", pancerny_link_muf);

  if (!http.begin(ssl_client, pancerny_link_muf)) {
    Serial.println("[Debug-MUF][BŁĄD KRYTYCZNY] Inicjalizacja http.begin() nieudana.");
    return false;
  }

  http.addHeader("Host", "prop.kc2g.com");
  http.addHeader("User-Agent", "ESP32-PropMonitor-SP9SOY,F4VTS");
  http.addHeader("Accept", "application/json");
  http.addHeader("Connection", "close");

  Serial.println("[Debug-MUF] Transmitowanie żądania GET do bazy danych...");
  int httpCode = http.GET();
  Serial.printf("[Debug-MUF] Odpowiedź niskopoziomowa serwera httpCode: %d\n", httpCode);

  if (httpCode == HTTP_CODE_OK) {
    String payload = http.getString();
    Serial.printf("[Debug-MUF] Sukces! Odebrano plik o wadze %d znaków.\n", payload.length());
    http.end();  // Prawidłowe zamknięcie gniazda dla ścieżki sukcesu HTTP

    if (payload.length() > 0) {
      Serial.println("[Debug-MUF] Skaner analizuje dane pod kątem stacji Pruhonice...");

      int stationIndex = payload.indexOf("\"PQ052\":");
      if (stationIndex == -1) stationIndex = payload.indexOf("PQ052");

      if (stationIndex != -1) {
        Serial.printf("[Debug-MUF] Namierzono stację Czechy (PQ052) na pozycji: %d\n", stationIndex);

        int startCut = (stationIndex - 120 > 0) ? stationIndex - 120 : 0;
        String stationData = payload.substring(startCut, stationIndex + 500);
        Serial.printf("[Debug-MUF] Wycięty fragment stacji: %s\n", stationData.c_str());

        // --- SEKCJA EXTRAKCJI FOF2 ---
        int fofIndex = stationData.indexOf("\"fof2\":");
        if (fofIndex != -1) {
          String subFof = stationData.substring(fofIndex + 7, fofIndex + 14);
          subFof.replace(" ", "");
          subFof.replace(",", "");
          subFof.replace("}", "");
          subFof.replace("]", "");
          subFof.replace("\"", "");
          subFof.replace(":", "");
          float extractedFof = subFof.toFloat();
          if (extractedFof > 0.5f) {
            fof2 = extractedFof;
            Serial.printf("[Debug-MUF][Sukces] Wyciągnięto lokalną częstotliwość krytyczną FoF2: %.3f MHz\n", fof2);
          }
        } else {
          Serial.println("[Debug-MUF][Ostrzeżenie] Brak parametru fof2 w wyciętym bloku stacji.");
        }

        // --- SEKCJA EXTRAKCJI MUFD ---
        int mufIndex = stationData.indexOf("\"mufd\":");
        if (mufIndex != -1) {
          String sub = stationData.substring(mufIndex + 7, mufIndex + 14);
          sub.replace(" ", "");
          sub.replace(",", "");
          sub.replace("}", "");
          sub.replace("]", "");
          sub.replace("\"", "");
          sub.replace(":", "");
          float extractedMuf = sub.toFloat();
          if (extractedMuf > 0.5f) {
            muf3000 = extractedMuf;
            Serial.printf("[Debug-MUF][Sukces] Wyciągnięto lokalny MUF dla Europy Środkowej: %.2f MHz\n", muf3000);
            Serial.println("==================================================\n");
            return true;  // Prawidłowe wyjście z sukcesem
          }
        } else {
          Serial.println("[Debug-MUF][BŁĄD] Znaleziono PQ052, ale brak w wyciętym bloku parametru mufd.");
        }
      } else {
        // POPRAWIONO KOMUNIKAT: Zmieniono na wielkie litery PQ052, by log odpowiadał prawdzie
        Serial.println("[Debug-MUF][Ostrzeżenie] Kod stacji PQ052 nie figuruje w pobranej bazie JSON. Przełączam na zapas...");
      }

      // =======================================================================
      // SKANER AWARYJNY: Sopron, Węgry (SO148)
      // =======================================================================
      Serial.println("[Debug-MUF] Uruchamiam stację awaryjną Sopron...");
      int altIndex = payload.indexOf("\"SO148\":");
      if (altIndex == -1) altIndex = payload.indexOf("SO148");

      if (altIndex != -1) {
        Serial.printf("[Debug-MUF][Awaryjny Sukces] Namierzono stację Węgry (SO148) na pozycji: %d\n", altIndex);
        int startCutAlt = (altIndex - 120 > 0) ? altIndex - 120 : 0;
        String altStationData = payload.substring(startCutAlt, altIndex + 500);
        Serial.printf("[Debug-MUF][Zapas] Wycięty fragment stacji Sopron: %s\n", altStationData.c_str());

        // Awaryjna ekstrakcja fof2 dla Węgier
        int altFofIndex = altStationData.indexOf("\"fof2\":");
        if (altFofIndex != -1) {
          String subAltFof = altStationData.substring(altFofIndex + 7, altFofIndex + 14);
          subAltFof.replace(" ", "");
          subAltFof.replace(",", "");
          subAltFof.replace("}", "");
          subAltFof.replace("]", "");
          subAltFof.replace("\"", "");
          subAltFof.replace(":", "");
          float extractedAltFof = subAltFof.toFloat();
          if (extractedAltFof > 0.5f) {
            fof2 = extractedAltFof;
            Serial.printf("[Debug-MUF][Zapas][Sukces] Wyciągnięto awaryjne FoF2 (Sopron): %.3f MHz\n", fof2);
          }
        }

        // Awaryjna ekstrakcja mufd dla Węgier
        int altMufIndex = altStationData.indexOf("\"mufd\":");
        if (altMufIndex != -1) {
          String subAltMuf = altStationData.substring(altMufIndex + 7, altMufIndex + 14);
          subAltMuf.replace(" ", "");
          subAltMuf.replace(",", "");
          subAltMuf.replace("}", "");
          subAltMuf.replace("]", "");
          subAltMuf.replace("\"", "");
          subAltMuf.replace(":", "");
          float extractedAltMuf = subAltMuf.toFloat();
          if (extractedAltMuf > 0.5f) {
            muf3000 = extractedAltMuf;
            Serial.printf("[Debug-MUF][Zapas][Sukces] Wyciągnięto awaryjny MUF (Sopron): %.2f MHz\n", muf3000);
            Serial.println("==================================================\n");
            return true;  // Prawidłowe wyjście awaryjne z sukcesem
          }
        }
      } else {
        Serial.println("[Debug-MUF][BŁĄD KRYTYCZNY] Stacja awaryjna SO148 również nie figuruje w pliku JSON!");
      }
    }
  } else {
    Serial.printf("[Debug-MUF][BŁĄD KRYTYCZNY] Komunikacja przerwana. Status HTTP: %d\n", httpCode);
    http.end();  // Prawidłowe zamknięcie gniazda dla ścieżki błędu HTTP
    return false;
  }

  // POPRAWKA: Jeśli kod doszedł tutaj, to znaczy, że połączyliśmy się z siecią (httpCode == 200),
  // ale skanowanie struktury JSON z jakiegoś powodu się nie powiodło.
  // Na wszelki wypadek wywołujemy http.end(), by gniazdo sieciowe nie zostało zawieszone.
  http.end();
  Serial.println("==================================================\n");
  return false;
}


//readAKSFI i dodatkowo Xray (od A1..B..C...M...X99)
bool readAKSFI() {
  Serial.println("\n=================================");
  Serial.println("[Debug-AKSFI] Pobieranie HamQSL");

  WiFiClientSecure ssl_client;
  ssl_client.setInsecure();  // bez certyfikatu CA
  ssl_client.setTimeout(15);

  HTTPClient http;
  const char *url = "https://www.hamqsl.com/solarxml.php";
  Serial.printf("[Debug-AKSFI] URL: %s\n", url);

  if (!http.begin(ssl_client, url)) {
    Serial.println("[Debug-AKSFI][BLAD] http.begin()");
    return false;
  }

  http.addHeader("User-Agent", "ESP32-PropMonitor-SP9SOY,F4VTS");
  http.addHeader("Accept", "application/xml");
  http.addHeader("Connection", "close");

  int httpCode = http.GET();
  Serial.printf("[Debug-AKSFI] HTTP code: %d\n", httpCode);

  if (httpCode == HTTP_CODE_OK) {
    String xml = http.getString();
    Serial.printf("[Debug-AKSFI] Odebrano %d znakow\n", xml.length());

    // Zmienna pomocnicza do sprawdzania poprawności pobrania X-ray
    bool xray_ok = false;

    // ---------- SFI ----------
    int p1 = xml.indexOf("<solarflux>");
    int p2 = xml.indexOf("</solarflux>");
    if (p1 >= 0 && p2 > p1) {
      SFI = xml.substring(p1 + 11, p2).toInt();
      Serial.printf("[Debug-AKSFI] SFI = %d\n", SFI);
    }

    // ---------- A ----------
    p1 = xml.indexOf("<aindex>");
    p2 = xml.indexOf("</aindex>");
    if (p1 >= 0 && p2 > p1) {
      A_index = xml.substring(p1 + 8, p2).toInt();
      Serial.printf("[Debug-AKSFI] A = %d\n", A_index);
    }

    // ---------- K ----------
    p1 = xml.indexOf("<kindex>");
    p2 = xml.indexOf("</kindex>");
    if (p1 >= 0 && p2 > p1) {
      K_index = xml.substring(p1 + 8, p2).toInt();
      Serial.printf("[Debug-AKSFI] K = %d\n", K_index);
    }

    // ---------- X-ray ----------
    p1 = xml.indexOf("<xray>");
    p2 = xml.indexOf("</xray>");
    if (p1 >= 0 && p2 > p1) {
      Xray = xml.substring(p1 + 6, p2);
      Xray.trim();                                                              // usunięcie ewentualnych białych znaków/spacji
      if (Xray.indexOf('.') >= 0) Xray = Xray.substring(0, Xray.indexOf('.'));  // usuwa kropkę i część ułamkową
      Serial.printf("[Debug-AKSFI] X-ray = %s\n", Xray.c_str());
      xray_ok = true;
    }
    //
    // Weryfikacja kompletu danych
    if (SFI >= 0 && A_index >= 0 && K_index >= 0 && xray_ok) {
      Serial.println("[Debug-AKSFI] OK - wszystkie dane pobrane pomyślnie");
    } else {
      Serial.println("[Debug-AKSFI] Niekompletne dane");
    }

    http.end();
    return true;
  } else {
    http.end();
    Serial.println("[Debug-AKSFI] Brak odpowiedzi serwera");
    return false;
  }
}

void connectAndRead() {
  connectToWiFi();
  udp.begin(ntpServerPort);
  syncOK = 0;
  syncOK = syncTime();
  Serial.println("[NTP] Synchronizacja wykonana");
  //READ MUF
  mufOK = false;
  for (int i = 0; i < 3 && !mufOK; i++) {
    mufOK = readMUF();
    if (!mufOK && i < 2) delay(300);
  }
  lcd.clear();
  lcd.setCursor(1, 1);
  lcd.print("MUF/FOF2 download");
  lcd.setCursor(1, 2);
  lcd.print("result: ");
  lcd.print(mufOK);
  delay(600);
  //READ AKSFI
  aksfiOK = false;
  for (int i = 0; i < 3 && !aksfiOK; i++) {
    aksfiOK = readAKSFI();
    if (!mufOK && i < 2) delay(300);
  }
  lcd.clear();
  lcd.setCursor(2, 1);
  lcd.print("Index download");
  lcd.setCursor(2, 2);
  lcd.print("result: ");
  lcd.print(aksfiOK);
  //ThingspeakDownload
  thingspeakDownload();
  lcd.clear();
  lcd.setCursor(2, 1);
  lcd.print("Thingspeak OK");
  delay(50);
  //GOTOWE POBIERANIE
  udp.stop();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  digitalWrite(PIN_LED_GREEN, LOW);
}



// ============================================================
// START SCD41 PERIODIC MEASUREMENT
bool startSCD41Measurement() {
  CO2Sum = 0;
  CO2Av = 0;
  CO2MeasurementNumber = 0;
  SCD41MeasurementActive = false;
  Serial.println();
  Serial.println("SCD41 measurement started.");
  // Wake-up
  error = scd41.wakeUp();
  if (error != 0) {
    Serial.print("SCD41 wakeUp error: ");
    Serial.println(error);
    return false;
  }
  delay(100);
  // Upewniamy się, że periodic measurement jest zatrzymany
  error = scd41.stopPeriodicMeasurement();
  if (error != 0) {
    Serial.print("SCD41 stopPeriodicMeasurement error: ");
    Serial.println(error);
    // Nie traktujemy tego jako błąd krytyczny.
    // Sensor może już być zatrzymany.
  }
  delay(100);
  // Uruchomienie ciągłego pomiaru
  error = scd41.startPeriodicMeasurement();
  if (error != 0) {
    Serial.print("SCD41 startPeriodicMeasurement error: ");
    Serial.println(error);
    return false;
  }
  // Sensor pracuje
  SCD41MeasurementActive = true;
  // Pierwszy odczyt po około 6 sekundach
  SCD41NextReadTime = millis() + 6000UL;
  return true;
}

//Odczyt (uruchomionego wcześniej) czujnika SCD41
bool readSCD41CO2() {
  if (!SCD41MeasurementActive)
    return false;
  uint16_t co2 = 0;
  float temperature = 0;
  float humidity = 0;
  // --------------------------------------------------------
  // Czy pomiar jest gotowy?
  // --------------------------------------------------------
  bool dataReady = false;
  error = scd41.getDataReadyStatus(dataReady);
  if (error != 0) {
    Serial.print("SCD41 getDataReadyStatus error: ");
    Serial.println(error);
    return false;
  }
  if (!dataReady) {
    return false;
  }
  // Odczyt
  // T i RH odczytujemy do zmiennych technicznych,ale ich nie wykorzystujemy.
  // --------------------------------------------------------
  error = scd41.readMeasurement(
    co2,
    temperature,
    humidity);
  if (error != 0) {
    Serial.print("SCD41 readMeasurement error: ");
    Serial.println(error);
    return false;
  }
  // Kolejny pomiar
  CO2MeasurementNumber++;
  CO2 = co2;
  // #1 - #3 ROZGRZEWKA
  if (CO2MeasurementNumber <= 3) {
    //Serial.print("#");
    //Serial.print(CO2MeasurementNumber);
    //Serial.print(" CO2 = ");
    // Serial.print(CO2);
    //Serial.println(" ppm  [WARM-UP / IGNORED]");
    return true;
  }
  // #4 - #8 POMIARY DO ŚREDNIEJ
  if (CO2MeasurementNumber <= 8) {
    CO2Sum += CO2;
    //Serial.print("#");
    //Serial.print(CO2MeasurementNumber);
    //Serial.print(" CO2=");
    //Serial.print(CO2);
    // Serial.println("ppm");//   SUM = ");
    //Serial.println(CO2Sum);
    return true;
  }
  return true;
}


// ============================================================
// FINISH SCD41 MEASUREMENT
// Po #8:
// 1. oblicza średnią #4...#8
// 2. zatrzymuje periodic measurement
// 3. power-down SCD41
// ============================================================
bool finishSCD41Measurement() {
  if (!SCD41MeasurementActive)
    return false;
  // --------------------------------------------------------
  // Średnia z #4 - #8
  // --------------------------------------------------------
  if (CO2MeasurementNumber >= 8) {
    // 5 pomiarów:
    // #4 + #5 + #6 + #7 + #8
    CO2Av = CO2Sum / 5;
    Serial.println();
    Serial.println("--------------------------------");
    Serial.print("CO2 measurements: ");
    Serial.println(CO2MeasurementNumber);
    Serial.println("Warm-up: #1 - #3 [IGNORED]");
    //Serial.print("CO2 sum: ");
    //Serial.println(CO2Sum);
    Serial.print("CO2 average: ");
    Serial.print(CO2Av);
    Serial.println(" ppm");
  }

  // --------------------------------------------------------
  // STOP MEASUREMENT
  // --------------------------------------------------------
  error = scd41.stopPeriodicMeasurement();
  if (error != 0) {
    Serial.print("SCD41 stopPeriodicMeasurement error: ");
    Serial.println(error);
  }
  // SCD41 potrzebuje chwili na zakończenie poprzedniej komendy
  delay(200);
  // --------------------------------------------------------
  // POWER DOWN
  // --------------------------------------------------------
  error = scd41.powerDown();
  if (error != 0) {
    Serial.print("SCD41 powerDown error: ");
    Serial.println(error);
  }
  // --------------------------------------------------------
  // Koniec serii
  // --------------------------------------------------------
  SCD41MeasurementActive = false;
  return true;
}





void printLine0() {
  lcd.setCursor(0, 0);
  if (lcdFull) {
    //snprintf(lcdBuffer, sizeof(lcdBuffer),"%s %02d/%02d/%04d %.1f", daysOfWeek[wday], day, month, year, tempDallas);
    snprintf(lcdBuffer, sizeof(lcdBuffer), "%s %02d/%02d %dp %.1f", daysOfWeek[wday], day, month, CO2Av, tempDallas);
    lcd.print(lcdBuffer);
    //lcd.setCursor(19, 0);
    lcd.write((uint8_t)7);  // 'stopni'
  } else {
    //snprintf(lcdBuffer, sizeof(lcdBuffer), "dft=%lld Av=%.0f %dC", drift, driftAv, int(rc));
    // Sprawdzamy kompensację RTC ile mikrosekund korekty jeszcze zostało z komendy adjtime()
    //struct timeval remaining;
    //adjtime(NULL, &remaining);  // Pierwszy argument NULL oznacza: "tylko odczytaj stan"
    // Przeliczenie na jedną zmienną typu long (milisekundy)
    // Bezpieczne dla wartości dodatnich i ujemnych
    //long remainingMs = (remaining.tv_sec * 1000) + (remaining.tv_usec / 1000);
    snprintf(lcdBuffer,
             sizeof(lcdBuffer),
             "dft=%lld Av=%.0f %dC  ",
             drift,
             driftAv, int(rc));
    lcd.print(lcdBuffer);
  }
}

void printLine2() {
  // LINIA 2 MUF/FOF/K/SFI/X-Ray
  ////Xray = "X5.0"; //Wartość sztuczna do testów
  if (lcdFull) {
    char line3Tmp[30];
    char fofStr[8];
    char mufStr[8];
    char kStr[8];
    char sfiStr[8];
    char xrayShort[3] = "  ";  // Tablica na 2 znaki + terminator null
    if (mufOK) {
      if (fof2 >= 10.0)
        snprintf(fofStr, sizeof(fofStr), "F%2.0f", fof2);
      else
        snprintf(fofStr, sizeof(fofStr), "F%3.1f", fof2);
      snprintf(mufStr, sizeof(mufStr), "M%2.0f", muf3000);
    } else {
      snprintf(fofStr, sizeof(fofStr), "F -");
      snprintf(mufStr, sizeof(mufStr), "M -");
    }
    if (aksfiOK) {
      snprintf(kStr, sizeof(kStr), "K%d", K_index);
      snprintf(sfiStr, sizeof(sfiStr), "SF%-3d", SFI);
      if (Xray.length() >= 2) {
        xrayShort[0] = Xray[0];
        float xrayVal = Xray.substring(1).toFloat();
        if (xrayVal >= 10.0) {
          xrayShort[1] = '*';
        } else {
          xrayShort[1] = '0' + (int)xrayVal;
        }
      }
      blinkActive = (xrayShort[0] == 'M' || xrayShort[0] == 'X');
    } else {
      snprintf(kStr, sizeof(kStr), "K-");
      snprintf(sfiStr, sizeof(sfiStr), "SF-");
      xrayShort[0] = '-';
      blinkActive = false;
    }
    snprintf(line3Tmp, sizeof(line3Tmp), "%s %s %s %s", fofStr, mufStr, kStr, sfiStr);
    // Lewa część linii (18 znaków) - bez zmian
    lcd.setCursor(0, 2);
    snprintf(lcdBuffer, sizeof(lcdBuffer), "%-18s", line3Tmp);
    lcd.print(lcdBuffer);
    // Kolumny 18 i 19 - obie migają jednocześnie (blok / prawdziwy znak)
    if (blinkActive) {
      if (millis() - lastBlinkMillis >= BLINK_INTERVAL) {
        blinkToggle = !blinkToggle;
        lastBlinkMillis = millis();
      }
      lcd.setCursor(18, 2);
      if (blinkToggle) {
        lcd.print("+!");  //lcd.write(0xFF);
        //lcd.write(0xFF);
      } else {
        lcd.print(xrayShort[0]);
        lcd.print(xrayShort[1]);
      }
    } else {
      lcd.setCursor(18, 2);
      lcd.print(xrayShort[0]);
      lcd.print(xrayShort[1]);
    }
  } else {
    lcd.setCursor(0, 2);
    snprintf(lcdBuffer,
             sizeof(lcdBuffer),
             "Radiation %4.2f",
             rad / 150.0);
    lcd.print(lcdBuffer);
    lcd.write((uint8_t)0xE4);  // liter grecka micro
    lcd.print("Sv/h");
  }
}

void printLine3() {
  // LINIA 3 - NCDXF
  lcd.setCursor(0, 3);
  if (lcdFull) {
    switch (ncdxfPage) {
      case 0:
        {
          int sizeOfString = strlen(ncdxfBeacon[slot20]) + strlen(ncdxfBeacon[slot17]);
          if (sizeOfString <= 9) lcd.print(" ");  //spacja na początku linijki bo tekst krótki
          if (sizeOfString > 11) {
            snprintf(lcdBuffer,  //wyświetlanie bez ":" - krótszy tekst
                     sizeof(lcdBuffer),
                     "20m:%-s 17:%-s",
                     ncdxfBeacon[slot20],
                     ncdxfBeacon[slot17]);
          } else {
            snprintf(lcdBuffer,  //wyświetlanie z ":" - normalnie
                     sizeof(lcdBuffer),
                     "20m:%-s 17m:%-s",
                     ncdxfBeacon[slot20],
                     ncdxfBeacon[slot17]);
          }
          lcd.print(lcdBuffer);  //WYŚWIETLANIE
          //Dopełnienie do końca linii żeby skasować pozostałości
          if (sizeOfString <= 8) lcd.print("  ");
          else if (sizeOfString <= 10) lcd.print(" ");
          break;
        }
      case 1:
        {
          int sizeOfString = strlen(ncdxfBeacon[slot15]) + strlen(ncdxfBeacon[slot12]);
          if (sizeOfString <= 9) lcd.print(" ");  //spacja na początku linijki bo tekst krótki
          if (sizeOfString > 11) {
            snprintf(lcdBuffer,  //wyświetlanie bez ":" - krótszy tekst
                     sizeof(lcdBuffer),
                     "15m:%-s 12:%-s",
                     ncdxfBeacon[slot15],
                     ncdxfBeacon[slot12]);
          } else {
            snprintf(lcdBuffer,  //wyświetlanie z ":" - normalnie
                     sizeof(lcdBuffer),
                     "15m:%-s 12m:%-s",
                     ncdxfBeacon[slot15],
                     ncdxfBeacon[slot12]);
          }
          lcd.print(lcdBuffer);  //WYŚWIETLANIE
          //Dopełnienie do końca linii żeby skasować pozostałości
          if (sizeOfString <= 8) lcd.print("  ");
          else if (sizeOfString <= 10) lcd.print(" ");
          break;
        }
      case 2:
        {
          // Wpisujemy "10m:" (9 znaków), a resztę linii (11 znaków) rezerwujemy na beacon i spacje.
          // Flaga %-11s wyrówna tekst do lewej i dopełni brakujące miejsca spacjami do 11 znaków.
          // Łącznie: 9 + 11 = 20 znaków. Idealnie cała linia.
          snprintf(lcdBuffer, sizeof(lcdBuffer), "     10m:%-11s", ncdxfBeacon[slot10]);
          lcd.print(lcdBuffer);
          break;
        }
    }
  } else {
    snprintf(lcdBuffer,
             sizeof(lcdBuffer),
             " CO2:%d TVOC:%d",
             co2,
             tvoc);
    lcd.print(lcdBuffer);
  }
}


void updateSolarCycleThresholds(int currentYear) {
  // Zabezpieczenie przed błędną datą systemową
  if (currentYear < 2024)
    currentYear = 2026;
  static int lastLoggedYear = -1;
  float t;
  // =========================================================
  // CYKL 25: maksimum → minimum
  // =========================================================
  if (currentYear <= 2026) {
    // Maksimum C25 / początek spadku
    t = (currentYear - 2024) / 2.0;
    mufGood = 22.0 - t * 1.5;              // 22.0 → 20.5
    mufGoodNight = 11.0 - t * 1.0;         // 11.0 → 10.0
    sfiGood = 140 - (int)(t * 20.0);       // 140 → 120
    ssnEstimated = 120 - (int)(t * 25.0);  // 120 → 95
  }
  // =========================================================
  // C25: schodzenie do minimum
  // =========================================================
  else if (currentYear <= 2029) {
    t = (currentYear - 2026) / 3.0;
    mufGood = 20.5 - t * 3.0;             // 20.5 → 17.5
    mufGoodNight = 10.0 - t * 2.0;        // 10.0 → 8.0
    sfiGood = 120 - (int)(t * 40.0);      // 120 → 80
    ssnEstimated = 95 - (int)(t * 70.0);  // 95 → 25
  }
  // =========================================================
  // MINIMUM C25 / początek C26
  // =========================================================
  else if (currentYear <= 2031) {
    t = (currentYear - 2029) / 2.0;
    mufGood = 17.5 + t * 0.5;            // 17.5 → 18.0
    mufGoodNight = 8.0 + t * 0.5;        // 8.0 → 8.5
    sfiGood = 80 + (int)(t * 5.0);       // 80 → 85
    ssnEstimated = 25 - (int)(t * 5.0);  // 25 → 20
  }
  // =========================================================
  // WZROST C26
  // =========================================================
  else if (currentYear <= 2034) {
    t = (currentYear - 2031) / 3.0;
    mufGood = 18.0 + t * 3.0;             // 18.0 → 21.0
    mufGoodNight = 8.5 + t * 1.5;         // 8.5 → 10.0
    sfiGood = 85 + (int)(t * 40.0);       // 85 → 125
    ssnEstimated = 20 + (int)(t * 70.0);  // 20 → 90
  }
  // =========================================================
  // MAKSIMUM C26
  // =========================================================
  else {
    mufGood = 22.0;
    mufGoodNight = 11.0;
    sfiGood = 135;
    ssnEstimated = 105;
  }
  // =========================================================
  // LOGOWANIE
  // =========================================================
  Serial.println(F("========================================"));
  Serial.print(F("[SOLAR CYCLE] Rok: "));
  Serial.println(currentYear);
  Serial.print(F(" -> Szacowany SSN: "));
  Serial.println(ssnEstimated);
  Serial.print(F(" -> MUF Dzień >= "));
  Serial.print(mufGood, 1);
  Serial.println(F(" MHz"));
  Serial.print(F(" -> MUF Noc >= "));
  Serial.print(mufGoodNight, 1);
  Serial.println(F(" MHz"));
  Serial.print(F(" -> SFI Dzień >= "));
  Serial.println(sfiGood);
  Serial.print(F(" -> K Dzień <= "));
  Serial.println(3);
  Serial.print(F(" -> K Noc <= "));
  Serial.println(kGood);
  Serial.println(F("========================================"));
  lcd.clear();
  lcd.setCursor(3, 1);
  lcd.print(" Year ");
  lcd.print(year);
  lcd.setCursor(3, 2);
  lcd.print("Av.SSN: ");
  lcd.print(ssnEstimated);
  lcd.setCursor(1, 3);
  lcd.print("Sun act.: ");
  // Klasyfikacja na podstawie szacowanej liczby plam (SSN) dla danego roku
  const char *phaseText = "";
  if (ssnEstimated >= 105) {
    phaseText = "Very High";  // Lata: 2024, 2025 oraz od 2035 wzwyż (Szczyty Maksimów)
  } else if (ssnEstimated >= 70) {
    phaseText = "High";  // Lata: 2026 (obecny rok, SSN=95) oraz 2027 (SSN=72), a także końcówka wzrostu C26 (2034)
  } else if (ssnEstimated >= 40) {
    phaseText = "Medium";  // Lata: 2028 (SSN=49) oraz faza wzrostu C26 (2032-2033)
  } else if (ssnEstimated >= 24) {
    phaseText = "Low";  // Rok 2029 (SSN=25) - tuż przed samym dołkiem
  } else {
    phaseText = "Very Low";  // Okolice właściwego minimum cyklu: lata 2030 (SSN=23) oraz 2031 (SSN=20)
  }
  lcd.print(phaseText);
  delay(1200);
  lcd.clear();
}

/*
//== SPANIE 50ms==
void sleepTime(int t) {
  t *= 1000;
  esp_sleep_enable_timer_wakeup(t);  //w mikrosekundach (us)
  //Ręcznie wprowadzamy Xiao w stan Light-sleep.
  // Układ natychmiast wyłączy rdzeń procesora i peryferia, oszczędzając prąd.
  esp_light_sleep_start();  //zamisast delay
}*/





void setup() {

  Serial.begin(115200);
  delay(500);

  Serial.println();
  Serial.println("=================================");
  Serial.println(" ESP32-C3 ZEGAR RTC + PROPAGACJA ");
  Serial.println("=================================");

  //Inicjalizacja I2C
  Wire.begin(I2C_SDA, I2C_SCL);
  // Inicjalizacja ekranu LCD
  lcd.init();
  lcd.backlight();  // Włączenie podświetlenia
  lcd.setCursor(2, 2);
  lcd.print("Inicjalizacja...");

  tempRead();  // sczytanie temperwatury CPU na początku zanim się zbytnio CPU nie rozgrzeje!

  // piny - PRzycisk i LEDy
  pinMode(PIN_BUTTON, INPUT_PULLUP);
  pinMode(PIN_LED_GREEN, OUTPUT);
  pinMode(PIN_LED_RED, OUTPUT);
  digitalWrite(PIN_LED_GREEN, LOW);
  digitalWrite(PIN_LED_RED, LOW);

  //LED test
  blinkGreen(3);
  blinkRed(3);

  //
  //====OPCJA ! KASOWANIE pamięci NVS !!!=====
  //prefs.begin("nvs", false);  //false - bo do odczytu i zapisu!
  //prefs.putFloat("driftAv", 0.0f); //KASOWANIE
  //prefs.putFloat("driftAv", 36000.0f); //Testowo wprowadzamy wartość kompensacji
  //prefs.end();
  //==========================================
  //

  //nowy symbol "T" małe
  lcd.createChar(6, smallT);
  //nowy symbol "U" małe
  //lcd.createChar(7, smallU);
  //nowy symbol o (stopni)
  lcd.createChar(7, smallo);
  //nowy symbol z (Zulu time)
  lcd.createChar(6, smallz);


  //Odcztanie danej(-ych) z pamięci NVS (Flash)
  prefs.begin("nvs", true);                  //true - bo tylko do odczytu
  driftAv = prefs.getFloat("driftAv", 0.0);  // 0.0 = wartość domyślna
  prefs.end();
  Serial.print("Wczytano z pamięci NVS wartość driftAv = ");
  Serial.println(driftAv, 2);

  //Rejestracja callbacku:
  sntp_set_time_sync_notification_cb(ntpSyncCallback);

  //DALLAS sensor temperatury DS18B20
  sensors.begin();                      // Uruchomienie magistrali 1-Wire do Dallas
  sensors.setResolution(12);            // Rozdzielczość: 9 / 10 / 11 / 12 bit
  sensors.setWaitForConversion(false);  // Sposób oczekiwania na zakończenie konwersji
  sensors.setCheckForConversion(true);  // Sprawdzaj, czy DS18B20 zakończył konwersję
  Serial.println("DS1820/DS18B20");
  Serial.print("Devices: ");
  Serial.println(sensors.getDeviceCount());
  Serial.print("Resolution: ");
  Serial.print(sensors.getResolution());
  Serial.println(" bit");
  sensors.requestTemperatures();  // pierwsze zlecenie żeby Dallas mierzył temp

  // Startowa synchronizacja czasu i  ściaganie wszelkich danych
  connectAndRead();

  //delay(100);
  tempDallas = sensors.getTempCByIndex(0) + tempCorrection;  //Odczyt wyniku z Dallas
  //
  // wymuszenie pierwszego pomiaru o najbliższej HH:15/HH:45
  lastMinuteMUF = -1;
  lastHourAKSFI = -1;

  // ==================================================
  // SCD41 INITIALIZATION
  // ==================================================
  scd41.begin(Wire, SCD41_I2C_ADDR);
  delay(30);
  // UPEWNIAMY SIĘ, ŻE PERIODIC MEASUREMENT JEST OFF
  error = scd41.stopPeriodicMeasurement();
  if (error != 0) {
    Serial.print("stopPeriodicMeasurement() error: ");
    Serial.println(error);
  } else {
    Serial.println("Periodic measurement stopped.");
  }
  // WYŁĄCZENIE AUTOMATYCZNEJ KALIBRACJI CO2 (ASC)
  error = scd41.setAutomaticSelfCalibrationEnabled(false);
  if (error != 0) {
    Serial.print("Automatic self-calibration OFF error: ");
    Serial.println(error);
  } else {
    Serial.println("Automatic self-calibration: OFF");
  }
  // START W STANIE NIEAKTYWNYM
  // Pierwszy pomiar zostanie uruchomiony przez loop()
  SCD41MeasurementActive = false;
  CO2Sum = 0;
  CO2Av = 0;
  CO2MeasurementNumber = 0;
  // Pierwsza seria od razu po uruchomieniu
  nextCO2MeasurementStart = millis();
  Serial.println();
  Serial.println("SCD41 ready.");
  Serial.println();
  //============ Koniec inicjalizacji SCD41 ====================


  Serial.println("[SYSTEM] Start zakonczony");
  lcd.clear();

  getTime();  //czas do wyświetlenia!

  updateSolarCycleThresholds(year);  //Obliczenie nowych wartości progów dobrej propagacji zgodnie z cyklem słonecznym

  printLine0();
  printLine2();
  printLine3();

  //Teest
  /*
  compensateRTC(-1500);
  Serial.println("Wprowadzomo kompensację -1500ms");
  delay(100);
  struct timeval remaining;
  adjtime(NULL, &remaining);  // Pierwszy argument NULL oznacza: "tylko odczytaj stan"
  // Przeliczenie na jedną zmienną typu long (milisekundy)
  // Bezpieczne dla wartości dodatnich i ujemnych
  long remainingMs = (remaining.tv_sec * 1000) + (remaining.tv_usec / 1000);
  Serial.print("Odczytano kompenmsację RTC : ");
  Serial.println(remainingMs);
*/
}



void loop() {

  static int lastSecond = -1;
  getTime();
  // OBSŁUGA PRZYCISKU
  bool buttonState = digitalRead(PIN_BUTTON);

  // naciśnięcie
  if (!buttonPressed && buttonState == LOW) {
    buttonPressed = true;
    longPressDone = false;
    syncLongPressDone = false;
    buttonPressTime = millis();
  }

  // przytrzymanie >1s
  if (buttonPressed && !longPressDone && buttonState == LOW) {
    if (millis() - buttonPressTime >= 1000) {
      lcdFull = !lcdFull;
      longPressDone = true;
      blinkGreen(1);
      lcd.clear();
      lastSecond = -1;
      printLine0();
      printLine2();
      printLine3();
    }
  }

  // przytrzymanie >5s
  if (buttonPressed && !syncLongPressDone && buttonState == LOW) {
    if (millis() - buttonPressTime >= 5000) {
      blinkReadAndGreen();
      lcd.clear();
      lcd.setCursor(2, 1);
      lcd.print("Updating time");
      lcd.setCursor(3, 2);
      lcd.print("and indexes");
      connectAndRead();  //Rutyna NTP i sciagania
      syncLongPressDone = true;
      longPressDone = true;
      lcdFull = false;  // pozostaw ekran niepełny
      RTCCorrection();
      lcd.clear();
      printLine0();
      printLine2();
      printLine3();
      lastSecond = -1;
    }
  }

  // puszczenie
  if (buttonPressed && buttonState == HIGH) {
    if (!longPressDone) {
      // Jeśli nie jesteśmy na lcdFull, przełącz SANdigits (zmienna bool SAN)
      if (!lcdFull) {
        SAN = !SAN;
      }
      ncdxfPage++;
      if (ncdxfPage > 2)
        ncdxfPage = 0;
      printLine3();
      blinkGreen(1);
    }
    buttonPressed = false;
    lastSecond = -1;
  }

  // =====================================
  // TEMPERATURA DALLAS i CPU
  // =====================================
  static int8_t lastTempStart = -1;
  static int8_t lastTempRead = -1;
  // START pomiaru Dallas
  if ((seconds == 25 || seconds == 55) && seconds != lastTempStart) {
    tempRead();                     //odczyt Temp CPU
    sensors.requestTemperatures();  //Zażądanie temperatury z Dallas
    lastTempStart = seconds;
    lastTempRead = -1;
    noWait = 1;
  }
  // ODCZYT wyniku Dallas
  if ((seconds == 29 || seconds == 59) && seconds != lastTempRead) {
    tempDallas = sensors.getTempCByIndex(0) + tempCorrection;  //Odczytanie temperatury z Dallas
    lastTempRead = seconds;
    lastTempStart = -1;
    printLine0();
    noWait = 1;
    //if (lcdFull) printLine0();
  }


  //  Resetowanie flagu do NTP rannego
  if (hours == 0 && minutes == 0 && ntpDoneToday) {
    ntpDoneToday = false;
  }


  ///==================BEACONY NCDXF ===========
  if (seconds != lastSecond) {
    lastSecond = seconds;
    // OBLICZENIA SLOTÓW NCDXF
    slot20 = ((minutes * 60) + seconds) / 10;
    slot20 %= 18;
    slot17 = (slot20 + 17) % 18;
    slot15 = (slot20 + 16) % 18;
    slot12 = (slot20 + 15) % 18;
    slot10 = (slot20 + 14) % 18;
  }


  //
  //=== LCD DISPLAY ====
  if (lcdFull) {  // WYŚWIETLANIE CO 1 S
                  // LINIA 1 -  CZAS
    displayBoldTime(hours, minutes, seconds, 3);
    snprintf(lcdBuffer,
             sizeof(lcdBuffer),
             "%2d:%02d ",
             utcHours,
             minutes);
    lcd.setCursor(13, 1);
    lcd.write((uint8_t)6);  // małe z (Zulu)
    lcd.print(lcdBuffer);
    if (seconds % 10 == 0) {  // WYŚWIETLANIE CO 10 S
      printLine3();
    }
  } else {
    displayBoldTime(hours, minutes, seconds, 6);
  }

  //Flaga PRACY od 8 do 24 (after7)
  //TYLKO OD 8 do 24 h!
  bool after7 = (hours > 7) ? true : false;

  // ============================
  // AKTUALIZACJA WIFI i INNE
  // ============================

  // Sprawdzamy, czy nadeszła właściwa minuta ORAZ czy już w tej minucie nie wykonaliśmy kodu
  if ((minutes == 15 || minutes == 45) && minutes != lastExecutedMinute) {
    lastExecutedMinute = minutes;  // Zapamiętaj, że ta minuta została już obsłużona
    //
    //FLaga wywołania co 1h   (w 45 minucie)
    bool update1h = (minutes == 45) && (hours != lastHourAKSFI);
    if (update1h) lastHourAKSFI = hours;

    //TYLKO OD 8 do 24 h!
    if (after7) {
      Serial.println();
      Serial.println("========== START SESJI WIFI ==========");
      connectToWiFi();
      //delay(200);
      // ======Synchronizacja NTP o 08:15=======
      if (hours == 8 && minutes == 15 && !ntpDoneToday) {
        Serial.println("[NTP] Synchronizacja");
        udp.begin(ntpServerPort);
        syncTime();
        Serial.println("[NTP] Synchronizacja wykonana");
        udp.stop();
        ntpDoneToday = true;
      }
      // MUF / FOF2
      Serial.println("[MUF] Pobieranie");
      voltage = measureVoltage();
      mufOK = false;
      for (int i = 0; i < 3 && !mufOK; i++) {
        mufOK = readMUF();
        if (!mufOK && i < 2)
          delay(1000);
      }
      Serial.print("[MUF] ");
      Serial.println(mufOK);
      //
      // ============================
      // A K SFI
      // ============================
      if (update1h) {
        Serial.println("[AKSFI] Pobieranie");
        aksfiOK = false;
        for (int i = 0; i < 3 && !aksfiOK; i++) {
          aksfiOK = readAKSFI();
          if (!aksfiOK && i < 2)
            delay(1000);
        }
        Serial.print("[AKSFI] ");
        Serial.println(aksfiOK);
        Serial.println("[ThingSpeak]");
        thingspeakDownload();
        if (!lcdFull) printLine3();  //wyświetlenie CO2, TVOC
        client.stop();
        delay(200);
      }
      // WYŁĄCZENIE WIFI
      WiFi.disconnect(true);
      WiFi.mode(WIFI_OFF);
      digitalWrite(PIN_LED_GREEN, LOW);
      Serial.println("========== KONIEC SESJI WIFI ==========");
      Serial.println();
      printLine0();  //wyświetlenie linii 0
      printLine2();  //wyświetlenie parametrów propagacyjnych po aktualizacji
      printLine3();  //wyświetlenie parametrów propagacyjnych po aktualizacji
      //
    }  //Koniec petli > 7h



    //======================
    // USTAWIANIE FLAG DLA ALARMÓW !!!!!!
    //================================
    // EXCELLENT PROPAGATION
    excellentPropagation = false;
    // Upewnienie się, że utcHours mieści się w przedziale 0..23 (na wypadek ujemnych wyników przy odejmowaniu offsetu)
    if (utcHours < 0) utcHours += 24;
    if (utcHours >= 24) utcHours -= 24;
    //Serial.print("utc="); Serial.println(utcHours);
    // 1. Kąt fazowy roku na podstawie dnia roku (timeinfo.tm_yday: 0..365)
    // Zero przypada na równonoc wiosenną (ok. 80. dzień roku)
    double dayAngle = 2.0 * M_PI * (dayOfYear - 80) / 365.25;
    //Serial.print("dayOfYear="); Serial.println(dayOfYear);
    //Serial.print("dayAngle="); Serial.println(dayAngle);
    // 2. Wschód i zachód w UTC dla Europy Środkowej (~50°N)
    double sunrise_utc = 4.75 - 2.0 * sin(dayAngle);  // ~02:45 UTC w lecie, ~06:45 UTC w zimie
    double sunset_utc = 16.75 + 2.0 * sin(dayAngle);  // ~18:45 UTC w lecie, ~14:45 UTC w zimie
    //Serial.print("sunrise_utc="); Serial.println(sunrise_utc);
    //Serial.print("sunset_utc="); Serial.println(sunset_utc);
    // 3. Flaga nocy
    bool isNight = (utcHours < sunrise_utc || utcHours > sunset_utc);
    //
    // Definicja flagi na początku każdego cyklu obliczeń
    excellentPropagation = false;
    //
    // SPRAWDZANIE WARUNKÓW DOBREJ PROPAGACJI !!!
    if (isNight) {
      // W nocy progi automatycznie spadną do np. 8.5 w roku 2028,
      // dzięki czemu zimą w minimum cyklu monitor prawidłowo oceni eter.
      if (muf3000 >= mufGoodNight && K_index <= kGood) {
        excellentPropagation = true;
      }
    } else {
      // W dzień w 2026 roku szukamy SFI >= 120 i MUF >= 21.0.
      // W roku 2030 (minimum) wystarczy już SFI >= 75 i MUF >= 17.0,
      // bo przy braku plam to będą "doskonałe warunki jak na ten rok".
      if (muf3000 >= mufGood && SFI >= sfiGood && K_index <= 3) {
        excellentPropagation = true;
      }
    }
    //
    //
    //
    //==========================================================
    //=======Inne CZYNNOŚCI NA ZAKOŃCZENIE WYWOŁANIA CO 30mn =======
    //======Korekta RTC o drift  co 30mn====
    //Kompensacja temperaturowa
    //tempRead(); //odczytane wcześniej zanim CPU się zagrzał
    //float compensationTemp = round((38 - rc) * 1.00f);
    //Serial.print("compensationTemp=");
    //Serial.println(compensationTemp);                              // kompensacja xxx ms / 1 stopień (około 1ms/1st./60mn)
    //compensationTemp = compensationTemp / 2;                       //Przeliczenie na 30mn
    //calculatedDrift = -compensationTemp - (driftAv / 48.0f);  //Obliczamy sumaryczną korektę, driftAv przeliczamy z dobowego na półgodzinny (:48)
    //compensateRTC(calculatedDrift);                                // Application - wysyłamy ze zmieniony znakiem!
    //
    //RTCCorrection();
  }  //Koniec pętli co 30mn


  ///====== CO 10mn wynkonujemy korektę RTCo drift
  if (minutes % 10 == 0 && minutes != calibrationMinutes) {
    calibrationMinutes = minutes;
    RTCCorrection();
  }

  //====================Obsługa SCD41 ========================
  unsigned long nowSCD = millis();
  if (after7 && (minutes == 10 || minutes == 30 || minutes == 50 || !freshStart)) {
    freshStart = 1;
    if (!SCD41CycleTriggered && !SCD41MeasurementActive) {
      SCD41CycleTriggered = true;
      startSCD41Measurement();
    }
  } else {
    // Pozwalamy na ponowne uruchomienie przy następnym HH:xx
    SCD41CycleTriggered = false;
  }
  // ODCZYT CO2 CO 6 SEKUND
  if (SCD41MeasurementActive && (long)(nowSCD - SCD41NextReadTime) >= 0) {
    if (readSCD41CO2()) {
      // Następny odczyt za 6 sekund
      SCD41NextReadTime =
        nowSCD + 6000UL;
    }
    // #8 = koniec serii
    if (CO2MeasurementNumber >= 8) {
      finishSCD41Measurement();
    }
  }
  //===============Koniec obsługi SCD41 ========================

  //===============================================
  //ANALIZA PRZEKROCZEŃ CO2, TVO i RADIATION! !
  alarmRed = false;
  alarmRed2 = false;
  if (tvoc > 500 || CO2Av > 600) alarmRed = true;
  if (rad > 55 || Xray.startsWith("X")) alarmRed2 = true;
  //===============================================


  // ==================================================
  // MIGANIE ZIELONEJ LED PRZY BARDZO DOBREJ PROPAGACJI
  // ==================================================
  if (excellentPropagation) {
    if (millis() - lastPropBlink >= 5000) {
      lastPropBlink = millis();
      digitalWrite(PIN_LED_GREEN, HIGH);
      vTaskDelay(pdMS_TO_TICKS(150));
      digitalWrite(PIN_LED_GREEN, LOW);
      noWait = 1;
    }
  } else {
    digitalWrite(PIN_LED_GREEN, LOW);
  }
  //
  // =====================================
  // MIGANIE RED LED PRZY PRZEKROCZENIACH
  // =====================================
  if (alarmRed) {
    if (millis() - lastRadBlink >= 6000) {
      lastRadBlink = millis();
      digitalWrite(PIN_LED_RED, HIGH);
      vTaskDelay(pdMS_TO_TICKS(100));
      digitalWrite(PIN_LED_RED, LOW);
      noWait = 1;
    }
  } else {
    digitalWrite(PIN_LED_RED, LOW);
  }
  //
  // =====================================
  // MIGANIE x2 RED LED PRZY PRZEKROCZENIACH
  // =====================================
  if (alarmRed2) {
    if (millis() - lastRadBlink >= 6000) {
      lastRadBlink = millis();
      digitalWrite(PIN_LED_RED, HIGH);  // Pierwszy błysk
      vTaskDelay(pdMS_TO_TICKS(100));
      digitalWrite(PIN_LED_RED, LOW);  // Przerwa
      vTaskDelay(pdMS_TO_TICKS(100));
      digitalWrite(PIN_LED_RED, HIGH);  // Drugi błysk
      vTaskDelay(pdMS_TO_TICKS(100));
      digitalWrite(PIN_LED_RED, LOW);  // Koniec sekwencji
      noWait = 1;
    }
  } else {
    digitalWrite(PIN_LED_RED, LOW);
  }
  //================

  if (!noWait) vTaskDelay(pdMS_TO_TICKS(50));  //lepsze zamiast delay()

  // if (!noWait) sleepTime(50);
  noWait = 0;  //kasujemy flag opuszczania
}

//