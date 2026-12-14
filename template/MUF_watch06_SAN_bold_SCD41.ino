#include <WiFi.h>
#include <SPI.h>
#include <Wire.h>
#include <time.h>
#include <esp_sleep.h>  // Wymagane do obsługi light-sleep
#include <WiFiUdp.h>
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

bool lastButtonState = HIGH;

//ZMIENNE DO LED zielonej - przekroczenie CO2 wewn. (> 1000 ppm)
unsigned long lastCO2Blink = 0;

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

unsigned long lastSecond = 0;
unsigned long last30min = 0;
unsigned long last2h = 0;

int lastHourUpdate = -1;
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

bool buttonPressed = false;
bool longPressDone = false;
unsigned long buttonPressTime = 0;

unsigned long lastRadBlink = 0;
bool radLedState = false;
bool alarmRed = false;
bool alarmRed2 = false;
bool alarmGreen = false;

//bool firstRun = true;

float rc;  // Temperatura wewn. ESP32
float voltage;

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

void connectAndRead() {
  connectToWiFi();
  udp.begin(ntpServerPort);
  syncOK = 0;
  syncOK = syncTime();
  Serial.println("[NTP] Synchronizacja wykonana");
  //ThingspeakDownload
  thingspeakDownload();
  lcd.clear();
  lcd.setCursor(2, 1);
  lcd.print("Thingspeak OK");
  delay(600);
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
  // LINIA 0 - Data, CO2 wewn. (SCD41), temperatura (DS18B20)
  // Maks. 19 znaków + znak stopni = 20 kolumn (dłuższy tekst zawinąłby się do linii 2!)
  // Przy CO2 >= 1000 ppm pomijamy spację przed temperaturą, żeby zmieścić się w 20 kolumnach.
  int n = snprintf(lcdBuffer,
                   sizeof(lcdBuffer),
                   "%s %02d/%02d %dp%s%.1f",
                   daysOfWeek[wday], day, month, CO2Av,
                   (CO2Av < 1000) ? " " : "",
                   tempDallas);
  if (n < 0) n = 0;
  if (n > 19) n = 19;
  lcdBuffer[n++] = 7;  // znak stopni (CGRAM 7)
  while (n < 20) lcdBuffer[n++] = ' ';
  lcdBuffer[n] = '\0';
  lcd.setCursor(0, 0);
  lcd.print(lcdBuffer);
}

void printLine2() {
  // LINIA 2 - promieniowanie (ThingSpeak)
  lcd.setCursor(0, 2);
  snprintf(lcdBuffer,
           sizeof(lcdBuffer),
           "Radiation %4.2f",
           rad / 150.0);
  lcd.print(lcdBuffer);
  lcd.write((uint8_t)0xE4);  // liter grecka micro
  lcd.print("Sv/h");
}

void printLine3() {
  // LINIA 3 - CO2 zewn. i TVOC (ThingSpeak)
  // Stała szerokość pól (%-4d), żeby przy zmianie liczby cyfr nie zostawały stare znaki.
  lcd.setCursor(0, 3);
  snprintf(lcdBuffer,
           sizeof(lcdBuffer),
           " CO2:%-4d TVOC:%-4d",
           co2,
           tvoc);
  lcd.print(lcdBuffer);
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
  Serial.println(" ESP32-C3 ZEGAR RTC + CO2 / RAD   ");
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

  //nowy symbol o (stopni)
  lcd.createChar(7, smallo);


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
  // wymuszenie pierwszego pobrania z ThingSpeak o najbliższej HH:45
  lastHourUpdate = -1;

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

  // przytrzymanie >5s - synchronizacja NTP i pobranie danych z ThingSpeak
  if (buttonPressed && !syncLongPressDone && buttonState == LOW) {
    if (millis() - buttonPressTime >= 5000) {
      blinkReadAndGreen();
      lcd.clear();
      lcd.setCursor(2, 1);
      lcd.print("Updating time");
      lcd.setCursor(4, 2);
      lcd.print("and data");
      connectAndRead();  //Rutyna NTP i sciagania
      syncLongPressDone = true;
      longPressDone = true;
      RTCCorrection();
      lcd.clear();
      previousDigits[0] = 255;  // wymuszenie przerysowania czasu po lcd.clear()
      printLine0();
      printLine2();
      printLine3();
    }
  }

  // puszczenie - krótkie naciśnięcie przełącza cyfry zwykłe / SAN
  if (buttonPressed && buttonState == HIGH) {
    if (!longPressDone) {
      SAN = !SAN;
      previousDigits[0] = 255;  // wymuszenie przerysowania czasu w nowym kroju cyfr
      blinkGreen(1);
    }
    buttonPressed = false;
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
  }


  //  Resetowanie flagu do NTP rannego
  if (hours == 0 && minutes == 0 && ntpDoneToday) {
    ntpDoneToday = false;
  }


  //=== LCD DISPLAY ====
  // LINIA 1 - CZAS (cyfry zwykłe lub SAN)
  displayBoldTime(hours, minutes, seconds, 6);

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
    bool update1h = (minutes == 45) && (hours != lastHourUpdate);
    if (update1h) lastHourUpdate = hours;
    //FLaga synchronizacji NTP o 08:15
    bool needNTP = (hours == 8 && minutes == 15 && !ntpDoneToday);

    //TYLKO OD 8 do 24 h i tylko gdy jest coś do zrobienia (NTP lub ThingSpeak)
    if (after7 && (needNTP || update1h)) {
      Serial.println();
      Serial.println("========== START SESJI WIFI ==========");
      connectToWiFi();
      // ======Synchronizacja NTP o 08:15=======
      if (needNTP) {
        Serial.println("[NTP] Synchronizacja");
        udp.begin(ntpServerPort);
        syncTime();
        Serial.println("[NTP] Synchronizacja wykonana");
        udp.stop();
        ntpDoneToday = true;
      }
      voltage = measureVoltage();
      // ============================
      // ThingSpeak: promieniowanie, TVOC, CO2 zewn. (co 1h)
      // ============================
      if (update1h) {
        Serial.println("[ThingSpeak]");
        thingspeakDownload();
        client.stop();
        delay(200);
      }
      // WYŁĄCZENIE WIFI
      WiFi.disconnect(true);
      WiFi.mode(WIFI_OFF);
      digitalWrite(PIN_LED_GREEN, LOW);
      Serial.println("========== KONIEC SESJI WIFI ==========");
      Serial.println();
      printLine0();  //odświeżenie linii po aktualizacji
      printLine2();
      printLine3();
    }  //Koniec sesji WiFi
  }    //Koniec pętli co 30mn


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
  //ANALIZA PRZEKROCZEŃ CO2 (wewn.), TVOC i RADIATION! !
  alarmGreen = (CO2Av > 1000);  // CO2 wewn. (SCD41, to z linii 0)
  alarmRed = (tvoc > 500);      // TVOC
  alarmRed2 = (rad > 55);       // promieniowanie
  //===============================================


  // ==================================================
  // MIGANIE ZIELONEJ LED PRZY CO2 WEWN. > 1000 ppm
  // ==================================================
  if (alarmGreen) {
    if (millis() - lastCO2Blink >= 5000) {
      lastCO2Blink = millis();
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
  // MIGANIE RED LED: TVOC > 500 (1 błysk), promieniowanie (2 błyski, ma pierwszeństwo)
  // =====================================
  if (alarmRed || alarmRed2) {
    if (millis() - lastRadBlink >= 6000) {
      lastRadBlink = millis();
      digitalWrite(PIN_LED_RED, HIGH);  // Pierwszy błysk
      vTaskDelay(pdMS_TO_TICKS(100));
      digitalWrite(PIN_LED_RED, LOW);
      if (alarmRed2) {
        vTaskDelay(pdMS_TO_TICKS(100));  // Przerwa
        digitalWrite(PIN_LED_RED, HIGH);  // Drugi błysk
        vTaskDelay(pdMS_TO_TICKS(100));
        digitalWrite(PIN_LED_RED, LOW);  // Koniec sekwencji
      }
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