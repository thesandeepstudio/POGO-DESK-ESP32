// "Connect your phone": a QR code with Pogo's own address. The phone opens /qr, and the button there
// makes it your phone. Comes up by itself once an hour while Pogo knows no phone, or with the button
// on the page. Included by cards.h, after phone_scenes.h.
#pragma once

#include <qrcode.h>

const uint32_t QR_CARD_MS = 60000;
const uint32_t QR_EVERY_MS = 3600000;
const uint32_t QR_DONE_MS = 3000;              // "Connected!"
uint32_t sQrShownAt = 0, sQrDoneAt = 0;        // millis(), 0 = not yet
uint32_t sQrRows[33];                          // one bit for each square
int sQrSize = 0;                               // 0 = no code

bool qrLearned() { return sPhoneLearnedAt && millis() - sPhoneLearnedAt < 10000; }   // the button was pressed

bool qrDue() {
  return !sPhone.ip && WiFi.status() == WL_CONNECTED && claudeView().state == CL_IDLE &&
         (!sQrShownAt || millis() - sQrShownAt >= QR_EVERY_MS);
}

void qrKeep(esp_qrcode_handle_t code) {
  int n = esp_qrcode_get_size(code);
  if (n > 25) return;                          // more does not fit with 6 pixels for a square
  for (int y = 0; y < n; y++) {
    sQrRows[y] = 0;
    for (int x = 0; x < n; x++) if (esp_qrcode_get_module(code, x, y)) sQrRows[y] |= 1UL << x;
  }
  sQrSize = n;
}

void qrMake() {                                // the address can change, so made again each time
  sQrDoneAt = 0;
  sQrSize = 0;
  String url = "http://" + WiFi.localIP().toString() + "/qr";
  esp_qrcode_config_t config = { qrKeep, 2, ESP_QRCODE_ECC_LOW };
  if (WiFi.status() == WL_CONNECTED) esp_qrcode_generate(&config, url.c_str());
}

bool qrOver() { return sQrDoneAt ? millis() - sQrDoneAt >= QR_DONE_MS : !sQrSize || WiFi.status() != WL_CONNECTED; }

void qrPalette(uint16_t* palette) {
  auto paint = [&](uint8_t i, uint32_t rgb) { palette[i] = tft.color24to16(rgb); };
  paint(M_BG, 0xCFE3F7);
  paint(M_PALE, 0xD0E3BF);                     // the background of "Connected!"
  paint(M_DARK, 0x141413);
  paint(M_TEXT, 0x141413);
  paint(M_WHITE, 0xFFFFFF);
  paint(M_GREY, 0x2B2F3F);
  paint(M_YELLOW, 0xF8B42C);
  paint(M_GREEN, 0x5A9040);
  paint(M_BLUE, 0x5A91CD);
}

void drawQrDone(TFT_eSprite& c, float t) {
  c.fillSprite(M_PALE);
  static const uint8_t colors[] = {M_YELLOW, M_ORANGE, M_BLUE, M_WHITE};
  if (t < 1) for (int i = 0; i < 16; i++) {
    float a = i / 16.0f * 2 * PI + 0.3f, r = 8 + 110 * (1 - (1 - t) * (1 - t));
    int s = max(2, (int)(9 * (1 - t * 0.7f)));
    c.fillRect(140 + (int)(cosf(a) * r) - s / 2, 92 + (int)(sinf(a) * r) - s / 2, s, s, colors[i % 4]);
  }
  float p = min(t / 0.5f, 1.0f) - 1, k = max(0.12f, p * p * (2.7f * p + 1.7f) + 1);   // a little too big, then settles
  phoneBody(c, 140 - (int)(38 * k), 92 - (int)(62 * k), (int)(76 * k), (int)(124 * k), M_WHITE);
  if (k > 0.7f) {
    static const uint8_t tick[] = {0x03, 0x07, 0x0E, 0xDC, 0xF8, 0x70, 0x20};
    int s = (int)(6 * k);
    for (int y = 0; y < 7; y++) for (int x = 0; x < 8; x++)
      if (tick[y] >> (7 - x) & 1) c.fillRect(140 - 4 * s + x * s, 88 - 3 * s + y * s, s, s, M_GREEN);
  }
  cardText(c, "Connected!", 140, 180, &FreeSansBold18pt7b);
  cardText(c, "Pogo knows your phone now", 140, 212, nullptr);
}

void drawQrCard(TFT_eSprite& c, uint32_t e) {
  if (qrLearned() && !sQrDoneAt) sQrDoneAt = max<uint32_t>(millis(), 1);
  if (sQrDoneAt) {
    sPhoneLearnedAt = 0;
    drawQrDone(c, (millis() - sQrDoneAt) / 1000.0f);
    return;
  }
  float t = e / 1000.0f;
  cardText(c, "Connect your phone", 8, 16, &FreeSansBold9pt7b, ML_DATUM);
  c.fillRect(6, 34, 198, 198, M_WHITE);
  int left = 6 + (198 - sQrSize * 6) / 2, top = 34 + (198 - sQrSize * 6) / 2;   // white edge of 4 squares or more
  for (int y = 0; y < sQrSize; y++) for (int x = 0; x < sQrSize; x++)
    if (sQrRows[y] >> x & 1) c.fillRect(left + x * 6, top + y * 6, 6, 6, M_DARK);
  int y = 74 + (int)roundf(sinf(t * 2) * 5);
  phoneBody(c, 217, y, 48, 78, M_GREY);
  for (int i = 0; i < 4; i++) {                // the corners of a camera
    bool right = i & 1, low = i & 2;
    int cx = right ? 254 : 228, cy = low ? y + 53 : y + 23;
    c.fillRect(cx - (right ? 8 : 0), cy - (low ? 3 : 0), 8, 3, M_YELLOW);
    c.fillRect(cx - (right ? 3 : 0), cy - (low ? 8 : 0), 3, 8, M_YELLOW);
  }
  c.fillRect(228, y + 25 + (int)(t * 28) % 24, 26, 3, M_GREEN);
  cardText(c, "Scan", 241, 176, &FreeSansBold12pt7b);
  cardText(c, "me", 241, 200, &FreeSansBold12pt7b);
}
