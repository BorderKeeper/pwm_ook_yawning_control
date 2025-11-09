// ESP8266 + CC1101 OOK transmitter with RadioLib
// Uses direct mode and precise GPIO toggling with interrupts off
// to avoid WiFi/scheduler jitter.

#include <Arduino.h>
#include <SPI.h>
#include <RadioLib.h>
#include <ESP8266WiFi.h>

// ---------- Pin mapping (NodeMCU style) ----------
static const uint8_t PIN_GDO0 = 4;   // D2 -> GDO0 (OOK data)
static const uint8_t PIN_SCK  = 14;  // D5 -> SCK
static const uint8_t PIN_MISO = 12;  // D6 -> MISO
static const uint8_t PIN_MOSI = 13;  // D7 -> MOSI
static const uint8_t PIN_CSN  = 15;  // D8 -> CSN

CC1101 radio = new Module(PIN_CSN, PIN_GDO0, RADIOLIB_NC, RADIOLIB_NC);

// ---------- Timing constants (microseconds) ----------
const uint32_t START_HIGH_US = 4000;
const uint32_t START_LOW_US  = 4000;
const uint32_t BIT0_HIGH_US  = 642;
const uint32_t BIT1_HIGH_US  = 1300;
const uint32_t GAP_LOW_US    = 750;

// ---------- Frame parts ----------
const char* CONST_17 = "00001001110011111";
const char* ACTION_DOWN = "00000001101111010";
const char* ACTION_STOP = "00000011101111110";
const char* ACTION_UP   = "10000010001111100";
const char* ID4         = "0101";  // your ID

// ---------- Low-level GPIO toggle helpers ----------
inline void gpioHigh(uint8_t pin) {
  // Direct register write for speed
  gpio_output_set((1 << pin), 0, (1 << pin), 0);
}
inline void gpioLow(uint8_t pin) {
  gpio_output_set(0, (1 << pin), (1 << pin), 0);
}

// ---------- Waveform building ----------
void txHigh(uint32_t us) {
  gpioHigh(PIN_GDO0);
  delayMicroseconds(us);
}

void txLow(uint32_t us) {
  gpioLow(PIN_GDO0);
  delayMicroseconds(us);
}

void sendPreambleAndTrailer() {
  txLow(START_LOW_US);
  txHigh(START_HIGH_US);
  txLow(START_LOW_US);
  txHigh(START_HIGH_US);
  txLow(START_LOW_US);
}

void sendBitString(const String& bits) {
  for (size_t i = 0; i < bits.length(); ++i) {
    bool one = (bits[i] == '1');
    txHigh(one ? BIT1_HIGH_US : BIT0_HIGH_US);
    txLow(GAP_LOW_US);
  }
}

bool sendMessage(const String& id4, const String& const17, const String& action17, int repeats = 3) {
  String payload = "000" + id4 + const17 + action17;
  if (payload.length() != 41) {
    Serial.printf("Bad length: %d bits\n", payload.length());
    return false;
  }

  // Disable Wi-Fi for stable timing
  WiFi.mode(WIFI_OFF);
  WiFi.forceSleepBegin();
  delay(1);

  int16_t st = radio.transmitDirectAsync();
  if (st != RADIOLIB_ERR_NONE) {
    Serial.printf("transmitDirectAsync failed: %d\n", st);
    return false;
  }

  noInterrupts(); // hard timing block
  for (int r = 0; r < repeats; ++r) {
    sendPreambleAndTrailer();
    sendBitString(payload);
  }
  sendPreambleAndTrailer()
  interrupts();

  radio.packetMode();
  WiFi.forceSleepWake();
  delay(1);
  return true;
}

void setup() {
  Serial.begin(115200);
  delay(50);
  Serial.println(F("ESP8266 CC1101 OOK direct TX"));

  SPI.begin();
  pinMode(PIN_GDO0, OUTPUT);
  gpioLow(PIN_GDO0);

  int16_t state = radio.begin(433.92);
  if (state != RADIOLIB_ERR_NONE) {
    Serial.printf("radio.begin failed: %d\n", state);
    while (true) delay(1000);
  }

  radio.setOOK(true);
  radio.setOutputPower(10);
  Serial.println(F("Radio ready."));
}

void loop() {
  Serial.println(F("Sending DOWN..."));
  sendMessage(ID4, CONST_17, ACTION_DOWN);
  delay(2000);

  Serial.println(F("Sending STOP..."));
  sendMessage(ID4, CONST_17, ACTION_STOP);
  delay(2000);

  Serial.println(F("Sending UP..."));
  sendMessage(ID4, CONST_17, ACTION_UP);
  delay(4000);
}
