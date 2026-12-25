// Forest Friends - LOLIN S3 Mini Pro firmware: display, buttons and LED around the portable meadow core.
#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <Preferences.h>
#include "meadow.h"
#include "orientation.h"
#include "frame_rotation.h"
#include "forest_bluetooth.h"
#include "forest_portal.h"

// ---------------- board pins ----------------
static const int PIN_BL = 33, PIN_DC = 36, PIN_CS = 35, PIN_RST = 34, PIN_MOSI = 38, PIN_SCLK = 40;
static const int PIN_RGB_PWR = 7, PIN_RGB = 8;
static const int PIN_BTN[3] = { 0, 47, 48 };

// The Mini Pro ships with one of two screens, ST7789 or GC9107, and nothing on the board says which. The first start shows a
// test card for each in turn and saves the one you accept (the wrong one is black, or has a strip of noise along one side) (NVS "disp": ptype, poffy). Hold the right button for 5 s to choose
// again. From the serial console:  panel gc9107 0 | panel gc9107 32 | panel st7789
class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789 _p89; lgfx::Panel_GC9107 _p9107; lgfx::Bus_SPI _bus; lgfx::Light_PWM _light;
public:
  LGFX(int type, int offy) {
    { auto c = _bus.config(); c.spi_host = SPI2_HOST; c.spi_mode = 0; c.freq_write = 40000000; c.freq_read = 16000000; c.spi_3wire = false; c.use_lock = true;   // 40 MHz: some Mini Pro panels stay black at 80 MHz
      c.dma_channel = SPI_DMA_CH_AUTO; c.pin_sclk = PIN_SCLK; c.pin_mosi = PIN_MOSI; c.pin_miso = -1; c.pin_dc = PIN_DC; _bus.config(c); }
    lgfx::Panel_Device* p = type == 1 ? (lgfx::Panel_Device*)&_p9107 : (lgfx::Panel_Device*)&_p89;
    p->setBus(&_bus);
    { auto c = p->config(); c.pin_cs = PIN_CS; c.pin_rst = PIN_RST; c.pin_busy = -1; c.memory_width = 128; c.memory_height = type == 1 ? 160 : 128; c.panel_width = 128; c.panel_height = 128;
      c.offset_x = type == 1 ? 0 : 2; c.offset_y = type == 1 ? offy : 1; c.offset_rotation = 0; c.dummy_read_pixel = 8; c.dummy_read_bits = 1; c.readable = false; c.invert = true; c.rgb_order = false; c.dlen_16bit = false; c.bus_shared = false; p->config(c); }
    { auto c = _light.config(); c.pin_bl = PIN_BL; c.invert = false; c.freq = 12000; c.pwm_channel = 7; _light.config(c); p->setLight(&_light); }
    setPanel(p);
  }
  void close() { _bus.release(); }
};
static LGFX* tftp = nullptr;
#define tft (*tftp)
static int panelType = 1, panelOffY = 0;
static void savePanel(int type, int offy) {
  Preferences dp; dp.begin("disp", false); dp.putInt("ptype", type); dp.putInt("poffy", offy); dp.end();
  Serial.printf("panel saved: %s offset_y %d, restarting\n", type == 1 ? "GC9107" : "ST7789", offy); delay(200); ESP.restart();
}
static uint16_t fbs[2][128 * 128];         // double buffer: render into one while DMA sends the other
static int cur = 0;

// ---------------- first start: which screen is it? ----------------
static const struct { int type, offy; const char* name; } PANELS[] = { { 0, 0, "ST7789" }, { 1, 0, "GC9107" }, { 1, 32, "GC9107 B" } };
static void openPanel(int type, int offy) {
  if (tftp) { tftp->close(); delete tftp; }
  panelType = type; panelOffY = offy; tftp = new LGFX(type, offy);
  tft.init(); tft.setRotation(1); tft.setBrightness(200);
}
static bool anyButton() { for (int p : PIN_BTN) if (digitalRead(p) == LOW) return true; return false; }
static void drawCard(int i) {                                 // the wrong setting is black, or leaves a strip of noise along one side
  lgfx::LGFX_Sprite c; c.setColorDepth(16); c.setBuffer(fbs[0], 128, 128, 16);
  c.fillScreen(0xEF7D); c.drawRect(0, 0, 128, 128, 0x3C8B); c.drawRect(1, 1, 126, 126, 0x3C8B); c.drawRect(2, 2, 124, 124, 0x3C8B);
  c.setTextDatum(lgfx::middle_center); c.setTextColor(0x2145);
  c.setFont(&lgfx::fonts::FreeSansBold9pt7b); c.drawString("Clean edges?", 64, 40); c.drawString("Press any", 64, 76); c.drawString("button", 64, 93);
  c.setFont(&lgfx::fonts::Font0); c.drawString("no speckled strip", 64, 56); c.drawString(String("Screen ") + (i + 1) + " of 3", 64, 18); c.drawString(PANELS[i].name, 64, 111);
  uint16_t* p = fbs[0]; for (int k = 0; k < 128 * 128; k++) p[k] = __builtin_bswap16(p[k]);
  rotateFrame(fbs[0], 1); for (int k = 0; k < 128 * 128; k++) p[k] = __builtin_bswap16(p[k]);
  tft.pushImage(0, 0, 128, 128, (const lgfx::swap565_t*)fbs[0]);
}
static void choosePanel() {
  Serial.println("display: not chosen yet, showing test cards");
  while (anyButton()) delay(10);
  for (int i = 0, last = 0;; last = i, i = (i + 1) % 3) {
    openPanel(PANELS[i].type, PANELS[i].offy); drawCard(i); Serial.printf("display card %d: %s\n", i + 1, PANELS[i].name);
    for (uint32_t t0 = millis(); millis() - t0 < 5000; delay(10)) {
      if (!anyButton()) continue;
      int pick = millis() - t0 < 350 ? last : i;              // a press just after the change was meant for the card before
      Preferences dp; dp.begin("disp", false); dp.putInt("ptype", PANELS[pick].type); dp.putInt("poffy", PANELS[pick].offy); dp.end();
      if (pick != i) openPanel(PANELS[pick].type, PANELS[pick].offy);
      Serial.printf("display saved: %s\n", PANELS[pick].name);
      while (anyButton()) delay(10);
      return;
    }
  }
}
static void forgetPanel() {
  Preferences dp; dp.begin("disp", false); dp.remove("ptype"); dp.remove("poffy"); dp.end();
  Serial.println("display choice cleared, restarting"); tft.waitDMA(); delay(200); ESP.restart();
}

struct Btn { bool down = false, holdFired = false; uint32_t t0 = 0, lastEdge = 0; };
static Btn btns[3];

void setup() {
  Serial.begin(115200);
  pinMode(PIN_RGB_PWR, OUTPUT); digitalWrite(PIN_RGB_PWR, HIGH);
  for (int i = 0; i < 3; i++) pinMode(PIN_BTN[i], INPUT_PULLUP);
  { Preferences dp; dp.begin("disp", false); int type = dp.getInt("ptype", -1), offy = dp.getInt("poffy", 0); dp.end();
    if (type < 0) choosePanel(); else openPanel(type, offy);
    Serial.printf("display: %s, offset_y %d\n", panelType == 1 ? "GC9107" : "ST7789", panelOffY); }
  meadowInit(fbs[0], esp_random());
  orientation::begin();
  forestPortal::begin();
  forestBluetooth::begin();
  tft.startWrite();                                          // keep the SPI bus claimed for DMA frame pushes
  Serial.println("Forest Friends: buttons  0 click=next story hold=world | 47 click=poke hold=find food | 48 click=zoom hold=gathering");
}

void loop() {
  static uint32_t lastMs = millis(), nextFrame = 0;
  uint32_t now = millis();
  float dt = (now - lastMs) / 1000.0f; lastMs = now;

  orientation::poll();
  forestBluetooth::poll();
  forestPortal::poll();
  MeadowInput in;
  for (int i = 0; i < 3; i++) {
    bool pressed = digitalRead(PIN_BTN[i]) == LOW; Btn& b = btns[i];
    if (pressed != b.down && now - b.lastEdge > 25) {
      b.lastEdge = now;
      if (pressed) { b.down = true; b.holdFired = false; b.t0 = now; }
      else { b.down = false; if (!b.holdFired) in.btnClick[i] = true; }
    }
    if (b.down && !b.holdFired && now - b.t0 > 800) { b.holdFired = true; in.btnHold[i] = true; }
  }
  if (btns[2].down && now - btns[2].t0 > 5000) forgetPanel();   // right button held 5 s: choose the screen again
  {                                                           // serial console (115200): see meadow.h for the commands
    static char line[40]; static int n = 0;
    while (Serial.available()) {
      char ch = (char)Serial.read();
      if (ch == '\n' || ch == '\r') {
        line[n] = 0;
        if (!strncmp(line, "panel ", 6)) { char nm[12] = ""; int oy = 0; sscanf(line + 6, "%11s %d", nm, &oy); savePanel(!strcmp(nm, "st7789") ? 0 : 1, oy); }
        else if (!strcmp(line,"panel choose")) forgetPanel();
        else if (!strcmp(line,"portal status")) forestPortal::status();
        else if (!strcmp(line,"rotate status")) orientation::status();
        else if (!strcmp(line,"rotate upright")) orientation::calibrate(false);
        else if (!strcmp(line,"rotate right")) orientation::calibrate(true);
        else if (!strcmp(line,"rotate flip")) {orientation::rx=-orientation::rx;orientation::ry=-orientation::ry;orientation::save();}
        else if (n) meadowCommand(line);
        n = 0;
      }
      else if (n < (int)sizeof(line) - 1) line[n++] = ch;
    }
  }
  meadowSetFramebuffer(fbs[cur]);
  meadowFrame(dt, in);
  rotateFrame(fbs[cur], (1+orientation::rotation)%4);
  { uint32_t* p = (uint32_t*)fbs[cur]; for (int i = 0; i < 128 * 128 / 2; i++) { uint32_t v = p[i]; p[i] = ((v & 0x00FF00FFu) << 8) | ((v >> 8) & 0x00FF00FFu); } }   // byte-swap for the panel
  tft.waitDMA();                                             // previous frame has finished sending
  tft.pushImageDMA(0, 0, 128, 128, (const lgfx::swap565_t*)fbs[cur]);
  cur ^= 1;
  static uint32_t ledMs = 0;
  if (now - ledMs > 200) { ledMs = now; uint8_t c[3]; meadowLedColor(c); neopixelWrite(PIN_RGB, c[0] / 24, c[1] / 24, c[2] / 24); }

  static uint32_t dbgMs = 0, frames = 0, busy = 0; frames++; busy += millis() - now;
  if (now - dbgMs > 2000) {
    Serial.printf("fps=%.1f busy=%ums heap=%u | %s\n", frames * 1000.0f / (now - dbgMs), (unsigned)(busy / (frames ? frames : 1)), (unsigned)ESP.getFreeHeap(), meadowDebugState());
    dbgMs = now; frames = 0; busy = 0;
  }
  nextFrame += 33; if ((int32_t)(nextFrame - now) < -100) nextFrame = now;
  int32_t wait = (int32_t)(nextFrame - millis()); if (wait > 0) delay(wait);
}
