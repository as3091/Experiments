#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Fonts/FreeMonoBold9pt7b.h>

// Wokwi board-epaper-2in9 (Waveshare 2.9" V2, SSD1680).
// The simulator clocks one byte per CS pulse. GxEPD2 holds CS low for a
// whole buffer, so only the first byte was stored and the panel stayed white.
static const int EPD_CS = 5;
static const int EPD_DC = 17;
static const int EPD_RST = 16;
static const int EPD_BUSY = 4;
static const int EPD_SCK = 18;
static const int EPD_MOSI = 23;

static const int EPD_W = 128;
static const int EPD_H = 296;

// 32x32, MSB first. Foreground bits are drawn black.
static const uint8_t kIcon[] PROGMEM = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x7E, 0x00, 0x00, 0x01, 0xFF, 0x80, 0x00,
    0x03, 0xFF, 0xC0, 0x00, 0x07, 0x81, 0xE0, 0x00, 0x0F, 0x00, 0xF0, 0x00,
    0x0E, 0x00, 0x70, 0x00, 0x1C, 0x00, 0x38, 0x00, 0x1C, 0x00, 0x38, 0x00,
    0x38, 0x00, 0x1C, 0x00, 0x38, 0x7E, 0x1C, 0x00, 0x30, 0xFF, 0x0C, 0x00,
    0x31, 0xFF, 0x8C, 0x00, 0x31, 0xC3, 0x8C, 0x00, 0x31, 0x81, 0x8C, 0x00,
    0x31, 0x81, 0x8C, 0x00, 0x31, 0x81, 0x8C, 0x00, 0x31, 0x81, 0x8C, 0x00,
    0x31, 0xC3, 0x8C, 0x00, 0x31, 0xFF, 0x8C, 0x00, 0x30, 0xFF, 0x0C, 0x00,
    0x38, 0x7E, 0x1C, 0x00, 0x38, 0x00, 0x1C, 0x00, 0x1C, 0x00, 0x38, 0x00,
    0x1C, 0x00, 0x38, 0x00, 0x0E, 0x00, 0x70, 0x00, 0x0F, 0x00, 0xF0, 0x00,
    0x07, 0x81, 0xE0, 0x00, 0x03, 0xFF, 0xC0, 0x00, 0x01, 0xFF, 0x80, 0x00,
    0x00, 0x7E, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const char kMessage[] = "Hello Wokwi";

static void epdSend(bool isData, uint8_t value) {
  digitalWrite(EPD_DC, isData ? HIGH : LOW);
  digitalWrite(EPD_CS, LOW);
  SPI.transfer(value);
  digitalWrite(EPD_CS, HIGH);
}

static void epdCmd(uint8_t command) { epdSend(false, command); }
static void epdData(uint8_t data) { epdSend(true, data); }

static void epdWaitBusy() {
  const uint32_t start = millis();
  while (digitalRead(EPD_BUSY) == HIGH) {
    if (millis() - start > 8000) {
      Serial.println("epaper: busy timeout");
      return;
    }
    delay(1);
  }
}

static void epdSetFullWindow() {
  epdCmd(0x11);
  epdData(0x03);
  epdCmd(0x44);
  epdData(0x00);
  epdData((EPD_W / 8) - 1);
  epdCmd(0x45);
  epdData(0x00);
  epdData(0x00);
  epdData((EPD_H - 1) & 0xFF);
  epdData((EPD_H - 1) >> 8);
  epdCmd(0x4E);
  epdData(0x00);
  epdCmd(0x4F);
  epdData(0x00);
  epdData(0x00);
}

static void epdRefresh() {
  // 0x0F is the update code this Wokwi model copies from RAM to the panel.
  epdCmd(0x22);
  epdData(0x0F);
  epdCmd(0x20);
  epdWaitBusy();
}

void setup() {
  Serial.begin(115200);
  pinMode(EPD_CS, OUTPUT);
  pinMode(EPD_DC, OUTPUT);
  pinMode(EPD_RST, OUTPUT);
  pinMode(EPD_BUSY, INPUT);
  digitalWrite(EPD_CS, HIGH);
  digitalWrite(EPD_RST, HIGH);
  SPI.begin(EPD_SCK, -1, EPD_MOSI, -1);

  Serial.println("epaper: boot");

  digitalWrite(EPD_RST, LOW);
  delay(10);
  digitalWrite(EPD_RST, HIGH);
  delay(10);
  epdWaitBusy();

  epdCmd(0x12);
  delay(10);
  epdWaitBusy();

  epdCmd(0x01);
  epdData(0x27);
  epdData(0x01);
  epdData(0x00);

  // Native controller is 128x296. Rotation 1 draws in the landscape
  // orientation the Wokwi board shows (296 wide, 128 tall).
  // Bit 1 is white on this panel, bit 0 is black.
  GFXcanvas1 canvas(EPD_W, EPD_H);
  canvas.setRotation(1);
  canvas.fillScreen(1);
  canvas.drawRect(4, 4, canvas.width() - 8, canvas.height() - 8, 0);
  canvas.drawBitmap(18, (canvas.height() - 32) / 2, kIcon, 32, 32, 0);

  canvas.setFont(&FreeMonoBold9pt7b);
  canvas.setTextColor(0);
  int16_t tbx, tby;
  uint16_t tbw, tbh;
  canvas.getTextBounds(kMessage, 0, 0, &tbx, &tby, &tbw, &tbh);
  const int16_t textX = ((canvas.width() - tbw) / 2) - tbx;
  const int16_t textY = ((canvas.height() + tbh) / 2) - tby;
  canvas.setCursor(textX, textY);
  canvas.print(kMessage);

  epdSetFullWindow();
  epdCmd(0x24);
  const uint8_t *frame = canvas.getBuffer();
  const size_t frameBytes = (size_t)EPD_W * EPD_H / 8;
  for (size_t i = 0; i < frameBytes; i++) {
    epdData(frame[i]);
  }
  epdRefresh();

  Serial.println("epaper: frame ready");
}

void loop() {}
