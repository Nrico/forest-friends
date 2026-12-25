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

// The Mini Pro is sold with more than one kind of screen, and nothing on the board says which. The kind this was made on is
// recognized by its ID and starts by itself. For any other, the first start shows a test card for each setting in turn and
// saves the one you accept (NVS "screen": kind, shared with Molecule Sim and the Neon games). Each card first paints red where
// its own setting doesn't reach, so a shifted one gets a red edge. Hold the right button for 5 s to choose again. From the
// serial console:  panel 1 to panel 4 | panel choose
// The controller is never asked to rotate: its offsets would then depend on how much memory it has. rotateFrame does the turning.
#include "screen_id.h"
struct PlainPanel : public lgfx::Panel_ST7789 {              // the ST7789's own voltage and gamma settings leave some of these screens black
  const uint8_t* getInitCommands(uint8_t n) const override {
    static constexpr uint8_t list[] = { 0x11, 0 + CMD_INIT_DELAY, 130, 0x13, 0, 0x29, 0 + CMD_INIT_DELAY, 20, 0xFF, 0xFF };   // wake, normal mode, display on
    return n == 0 ? list : nullptr;
  }
};
class LGFX : public lgfx::LGFX_Device {
  PlainPanel _p89; lgfx::Panel_GC9107 _p9107; lgfx::Bus_SPI _bus; lgfx::Light_PWM _light;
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
  void place(int x, int y) { auto c = panel()->config(); c.offset_x = x; c.offset_y = y; ((lgfx::Panel_Device*)panel())->config(c); setRotation(0); }   // where the picture goes in the controller's memory
  void close() { _bus.release(); }
};
static LGFX* tftp = nullptr;
#define tft (*tftp)
static uint16_t fbs[2][128 * 128];         // double buffer: render into one while DMA sends the other
static int cur = 0;

// ---------------- first start: which screen is it? ----------------
static const struct { int type, x, y; const char* name; } PANELS[] = { { 0, 2, 1, "Standard" }, { 1, 2, 1, "GC9107 A" }, { 1, 0, 0, "GC9107 B" }, { 1, 0, 32, "GC9107 C" } };
static void openPanel(int i, uint16_t around) {               // `around` fills the memory that only another setting would show
  if (tftp) { tftp->close(); delete tftp; }
  tftp = new LGFX(PANELS[i].type, PANELS[i].y);
  tft.init(); tft.setBrightness(0);
  if (i == 2) tft.place(2, 1); else tft.place(0, 0);
  tft.fillScreen(around);
  tft.place(PANELS[i].x, PANELS[i].y);
}
static void savePanel(int i) { Preferences p; p.begin("screen", false); p.putInt("kind", i); p.end(); }
static bool anyButton() { for (int p : PIN_BTN) if (digitalRead(p) == LOW) return true; return false; }
static void drawCard(int i) {
  lgfx::LGFX_Sprite c; c.setColorDepth(16); c.setBuffer(fbs[0], 128, 128, 16);
  c.fillScreen(0xEF7D); c.setTextDatum(lgfx::middle_center); c.setTextColor(0x2145);
  c.setFont(&lgfx::fonts::FreeSansBold9pt7b); c.drawString("No red edge?", 64, 42); c.drawString("Press any", 64, 72); c.drawString("button", 64, 91);
  c.setFont(&lgfx::fonts::Font0); c.drawString(String("Screen ") + (i + 1) + " of 4", 64, 18); c.drawString(PANELS[i].name, 64, 113);
  tft.pushImage(0, 0, 128, 128, (const lgfx::swap565_t*)fbs[0]); tft.setBrightness(200);
}
static int choosePanel() {
  Serial.println("display: not chosen yet, showing test cards");
  while (anyButton()) delay(10);
  for (int i = 0, last = 0;; last = i, i = (i + 1) % 4) {
    openPanel(i, 0xF800); drawCard(i); Serial.printf("display card %d: %s\n", i + 1, PANELS[i].name);
    for (uint32_t t0 = millis(); millis() - t0 < 5000; delay(10)) {
      if (!anyButton()) continue;
      int pick = millis() - t0 < 350 ? last : i;              // a press just after the change was meant for the card before
      savePanel(pick); Serial.printf("display saved: %s\n", PANELS[pick].name);
      while (anyButton()) delay(10);
      return pick;
    }
  }
}
static void restartWith(int i) {                              // -1: choose again
  savePanel(i); Serial.println("display setting changed, restarting"); tft.waitDMA(); delay(200); ESP.restart();
}

struct Btn { bool down = false, holdFired = false; uint32_t t0 = 0, lastEdge = 0; };
static Btn btns[3];

void setup() {
  Serial.begin(115200);
  pinMode(PIN_RGB_PWR, OUTPUT); digitalWrite(PIN_RGB_PWR, HIGH);
  for (int i = 0; i < 3; i++) pinMode(PIN_BTN[i], INPUT_PULLUP);
  { Preferences p; p.begin("screen", false); int kind = p.getInt("kind", -1); p.end();
    if (screen::readId() == screen::KNOWN_ID) kind = 0;
    if (kind < 0 || kind > 3) kind = choosePanel();
    openPanel(kind, 0); tft.fillScreen(0); tft.setBrightness(200);
    Serial.printf("display: %s\n", PANELS[kind].name); }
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
  if (btns[2].down && now - btns[2].t0 > 5000) restartWith(-1);   // right button held 5 s: choose the screen again
  {                                                           // serial console (115200): see meadow.h for the commands
    static char line[40]; static int n = 0;
    while (Serial.available()) {
      char ch = (char)Serial.read();
      if (ch == '\n' || ch == '\r') {
        line[n] = 0;
        if (!strcmp(line, "panel choose")) restartWith(-1);
        else if (!strncmp(line, "panel ", 6) && line[6] >= '1' && line[6] <= '4' && !line[7]) restartWith(line[6] - '1');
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
  rotateFrame(fbs[cur], (2+orientation::rotation)%4);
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
