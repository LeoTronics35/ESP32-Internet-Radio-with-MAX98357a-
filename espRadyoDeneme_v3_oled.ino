#include <WiFi.h>
#include "AudioFileSourceICYStream.h"
#include "AudioGeneratorMP3.h"
#include "AudioOutputI2S.h"

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// I2S pinleri
#define I2S_BCLK   26
#define I2S_LRC    25
#define I2S_DOUT   22  // Bu pin, I2C SCL ile ÇAKIŞMAMALI

// Buton pinleri
#define BTN_NEXT   32
#define BTN_PREV   33

// I2C OLED pinleri (SDA/SCL) — 22 zaten I2S DOUT, bu yüzden farklı bir SCL seçiyoruz
#define I2C_SDA    21
#define I2C_SCL    19   // Donanımına göre 19/27/5 gibi güvenli bir GPIO seçebilirsin

#define SCREEN_WIDTH  128
#define SCREEN_HEIGHT 64
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1); // RST yoksa -1

// WiFi bilgileri
const char* ssid     = "FiberHGW_ZYB4E1";
const char* password = "f3ytEA9PXLcC";

// Radyo kanalları listesi
struct Station {
  const char* name;
  const char* url;
};

Station stations[] = {
  { "Rd. Viva",     "http://46.20.3.231/radyovivampeg"},
  { "Super FM",       "http://playerservices.streamtheworld.com/api/livestream-redirect/SUPER_FM_SC"},
  { "Best FM",        "http://46.20.7.126/;stream.mp3"},
  { "PowerTurk",     "http://46.20.7.102:80/"},
  { "90'lar",         "http://37.247.98.8/stream/166/"},
  //{ "Trio",           "http://radyotrio.radyotvonline.net/radyotrio"},
  { "JoyTurk",        "http://playerservices.streamtheworld.com/api/livestream-redirect/JOY_TURK_SC?/"},
  { "Kral Pop",       "http://kralpopwmp.radyotvonline.com/kralpopmp3"},
  { "Rd. Spor",     "http://46.20.7.103:8040/"},
  //{ "Kiss Turk",      "http://kiss.radyotvonline.net/kissturk"},
  { "Rd.Trafik",   "http://37.247.100.118/stream/179/;"},
  { "Rd.Izmir",    "http://usa5.fastcast4u.com:6442/stream5"},
  { "GokceAda",       "https://radyo.yayin.com.tr:6179/;"},
  { "Rd. Rap",      "http://95.173.188.166:9984/stream"},
  { "Rd. Y",        "http://radyo.yayin.com.tr:4090/mp3"},
  { "Arabesk",        "http://radyodejavu.80.yayin.com.tr:8000/stream"},
  { "Rd. 7",        "http://46.20.3.250/;stream"},
  { "Aktif FM","http://herkesmobil.com:9170/aktiffm/;"},
  { "Eregli FM",      "http://radyo.yayindakiler.com:3000/stream"},
  { "Alaturka",       "http://yayin.jumboserver.net:9100/stream"},
  { "Bayrak FM",      "http://sc.brtk.net:8000/"},
  { "Gokturk",        "https://ip231.ozelip.com:8004/;stream.mp3"},
  { "Rd. 20",       "http://radyo20.com.tr:9180/;"},
  { "Yabanci",        "http://yayin.canliyayin.org:8030/stream"},
  { "Yabanci-2",      "http://yayin.canliyayin.org:8040/stream"},
  { "Paradise",       "http://stream.radioparadise.com/mp3-128"},
  { "Voyage",         "http://voyagewmp.radyotvonline.com/;stream.mp3"},
  { "Arabesk-2",      "http://live.radyositesihazir.com/1025/stream/"},
  { "Oyun Hava",  "http://37.247.98.8/stream/30/"}
};

const int stationCount = sizeof(stations) / sizeof(stations[0]);
int currentStation = 0;

// Ses bileşenleri
AudioGeneratorMP3        *mp3  = nullptr;
AudioFileSourceICYStream *file = nullptr;
AudioOutputI2S           *out  = nullptr;

// Debounce
unsigned long lastDebounceTimeNext = 0;
unsigned long lastDebounceTimePrev = 0;
const unsigned long debounceDelay = 50;
bool lastStateNext = HIGH, lastStatePrev = HIGH;

// Uzun isimleri “…” ile kısalt
String ellipsize(const char* s, int maxChars) {
  String str = s ? String(s) : String("");
  if ((int)str.length() <= maxChars) return str;
  if (maxChars <= 1) return String("…");
  return str.substring(0, maxChars - 1) + "…";
}

// OLED: prev/current/next görünümü çiz
void updateDisplay(int index) {
  int prevIndex = (index - 1 + stationCount) % stationCount;
  int nextIndex = (index + 1) % stationCount;

  display.clearDisplay();

  // Default font ölçüsü: ~6 px/karakter @ size=1, ~12 px @ size=2
  const int maxCharsSmall = SCREEN_WIDTH / 6;   // ~21
  const int maxCharsLarge = SCREEN_WIDTH / 12;  // ~10

  // Üst satır (ÖNCEKİ)
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.fillTriangle(2, 8, 6, 2, 10, 8, SSD1306_WHITE);  // küçük yukarı ok
  display.setCursor(16, 0);
  display.print(ellipsize(stations[prevIndex].name, maxCharsSmall));

  // Orta satır (MEVCUT) — ters renk kutu + sağa ok
  const int curY = 22;
  const int curH = 18;
  display.fillRect(0, curY - 3, SCREEN_WIDTH, curH + 6, SSD1306_WHITE);
  display.fillTriangle(4, curY + 3, 4, curY + curH - 3, 12, curY + curH / 2, SSD1306_BLACK);
  display.setTextSize(2);
  display.setTextColor(SSD1306_BLACK, SSD1306_WHITE);
  display.setCursor(18, curY);
  display.print(ellipsize(stations[index].name, maxCharsLarge));

  // Alt satır (SONRAKİ)
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.fillTriangle(2, 56, 6, 62, 10, 56, SSD1306_WHITE); // küçük aşağı ok
  display.setCursor(16, 48);
  display.print(ellipsize(stations[nextIndex].name, maxCharsSmall));

  display.display();
}

void changeStation(int index) {
  Serial.printf("\n>> Kanal değişiyor: %s\n", stations[index].name);

  // Mevcut stream’i temizle
  if (mp3) {
    mp3->stop();
    delete mp3;
    mp3 = nullptr;
  }
  if (file) {
    delete file;
    file = nullptr;
  }

  // Yeni stream
  file = new AudioFileSourceICYStream(stations[index].url);
  mp3  = new AudioGeneratorMP3();
  mp3->begin(file, out);

  // OLED güncelle
  updateDisplay(index);
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\nBaşlatılıyor...");

  // WiFi
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  Serial.print("WiFi bağlanıyor");
  while (WiFi.status() != WL_CONNECTED) {
    delay(400);
    Serial.print(".");
  }
  Serial.println(" Bağlandı!");

  // I2S çıkışı
  out = new AudioOutputI2S();
  out->SetPinout(I2S_BCLK, I2S_LRC, I2S_DOUT);
  out->SetGain(0.10f);

  // Buton pinleri (pull-up)
  pinMode(BTN_NEXT, INPUT_PULLUP);
  pinMode(BTN_PREV, INPUT_PULLUP);

  // I2C OLED
  Wire.begin(I2C_SDA, I2C_SCL);
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) { // Çoğu modül 0x3C
    Serial.println("OLED başlatılamadı!");
  } else {
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);
    display.setCursor(0, 0);
    display.println("WiFi baglandi");
    display.println("Radyo hazirlaniyor...");
    display.display();
  }

  // İlk kanal
  changeStation(currentStation);
}

void loop() {
  // Next butonu
  bool readingNext = digitalRead(BTN_NEXT);
  if (readingNext != lastStateNext && (millis() - lastDebounceTimeNext) > debounceDelay) {
    lastDebounceTimeNext = millis();
    if (readingNext == LOW) {
      currentStation = (currentStation + 1) % stationCount;
      changeStation(currentStation);
    }
  }
  lastStateNext = readingNext;

  // Prev butonu
  bool readingPrev = digitalRead(BTN_PREV);
  if (readingPrev != lastStatePrev && (millis() - lastDebounceTimePrev) > debounceDelay) {
    lastDebounceTimePrev = millis();
    if (readingPrev == LOW) {
      currentStation = (currentStation - 1 + stationCount) % stationCount;
      changeStation(currentStation);
    }
  }
  lastStatePrev = readingPrev;

  // MP3 akışı
  if (mp3 && mp3->isRunning()) {
    mp3->loop();
  } else {
    Serial.println("Stream durdu, yeniden başlatılıyor...");
    currentStation = (currentStation + 1) % stationCount;
    changeStation(currentStation);
  }

  delay(10);
}
