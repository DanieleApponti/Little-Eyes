/*
  OCCHIETTI - occhi animati su CYD Elecrow Wizee-ESP32 (WZ2432R028) con 3 PIR AM312

  Cosa fa:
   - Dorme con gli occhi chiusi (con le "z" che salgono)
   - Al primo movimento si sveglia: sbircia, ammicca, spalanca gli occhi
   - Con 3 PIR (sinistra / centro / destra) segue la persona con lo sguardo
   - Se nessuno si muove, si guarda intorno annoiato
   - Se il nipotino saltella e fa tanti movimenti: occhi felici che rimbalzano
   - Dopo un po' di calma si fa assonnato e si riaddormenta
   - Ad ogni risveglio cambia colore dell'iride

  Libreria: LovyanGFX (Gestione librerie di Arduino IDE)
  Scheda:   "ESP32 Dev Module"

  Collegamento AM312 (alimentati a 3,3 V, uscita gia' a 3,3 V):
     VCC -> 3V3,  GND -> GND,  OUT -> pin sotto
     SINISTRA = IO16 (connettore UART1)
     CENTRO   = IO25 (connettore GPIO_D)
     DESTRA   = IO17 (connettore UART1)
  "Sinistra/destra" sono viste da chi guarda lo schermo.
  Se lo schermo resta nero cambia TFT_BL_PIN (27 -> 21).
  Se i colori sono negativi metti TFT_INVERT a true.
  Se l'immagine e' capovolta cambia TFT_ROT (1 <-> 3).
*/

#define LGFX_USE_V1
#include <LovyanGFX.hpp>

// ---------- impostazioni ----------
#define PIN_PIR_L   16
#define PIN_PIR_C   25
#define PIN_PIR_R   17
#define TFT_BL_PIN  27
#define TFT_INVERT  false
#define TFT_ROT     1
#define PIR_WARMUP_MS 30000UL   // l'AM312 ha bisogno di ~30 s dopo l'accensione

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ILI9341 _panel;
  lgfx::Bus_SPI       _bus;
  lgfx::Light_PWM     _light;
public:
  LGFX() {
    {
      auto c = _bus.config();
      c.spi_host = SPI2_HOST;
      c.spi_mode = 0;
      c.freq_write = 40000000;
      c.freq_read = 16000000;
      c.spi_3wire = false;
      c.use_lock = true;
      c.dma_channel = SPI_DMA_CH_AUTO;
      c.pin_sclk = 14;
      c.pin_mosi = 13;
      c.pin_miso = 12;
      c.pin_dc = 2;
      _bus.config(c);
      _panel.setBus(&_bus);
    }
    {
      auto c = _panel.config();
      c.pin_cs = 15;
      c.pin_rst = -1;
      c.pin_busy = -1;
      c.memory_width = 240;
      c.memory_height = 320;
      c.panel_width = 240;
      c.panel_height = 320;
      c.offset_x = 0;
      c.offset_y = 0;
      c.offset_rotation = 0;
      c.dummy_read_pixel = 8;
      c.dummy_read_bits = 1;
      c.readable = false;
      c.invert = TFT_INVERT;
      c.rgb_order = false;
      c.dlen_16bit = false;
      c.bus_shared = false;
      _panel.config(c);
    }
    {
      auto c = _light.config();
      c.pin_bl = TFT_BL_PIN;
      c.invert = false;
      c.freq = 44100;
      c.pwm_channel = 7;
      _light.config(c);
      _panel.setLight(&_light);
    }
    setPanel(&_panel);
  }
};

LGFX tft;
LGFX_Sprite eye(&tft);

// ---------- geometria degli occhi ----------
const int EW = 150, EH = 170;          // sprite
const int ECX = 75, ECY = 85;          // centro occhio nello sprite
const int ERX = 68, ERY = 80;          // semiassi della sclera
const int EYE_Y = 35;
const int EYE_X_L = 5, EYE_X_R = 165;

// ---------- colori ----------
uint16_t C_SCLERA, C_LID, C_EDGE;
uint16_t irisCol[4], irisDark[4];
int palette = 0;

// ---------- stato ----------
enum State { ST_SLEEP, ST_WAKING, ST_AWAKE, ST_DROWSY };
State state = ST_SLEEP;
uint32_t stateT = 0;

float openCur = 0, openTgt = 0, lidSpeed = 5;
float lookX = 0, lookY = 0, lookTx = 0, lookTy = 0;
float pupilCur = 14, pupilTgt = 14;
float happyCur = 0;
uint32_t happyUntil = 0;

uint32_t lastMotion = 0, nextWander = 0, nextBlink = 0, blinkStart = 0;
bool blinking = false;
bool zShown = false;

bool prevL = false, prevC = false, prevR = false;
uint32_t edgeLog[8];
int edgeIdx = 0;

float lerpf(float a, float b, float t) { return a + (b - a) * t; }
void easeTo(float &cur, float tgt, float speed, float dt) {
  cur += (tgt - cur) * (1.0f - expf(-speed * dt));
}

// mezza larghezza della sclera alla riga y
int chordHalf(int y) {
  float dy = (y - ECY) / (float)ERY;
  if (dy < -1 || dy > 1) return 0;
  return (int)(ERX * sqrtf(1.0f - dy * dy));
}
void chordLine(int y, uint16_t col) {
  int h = chordHalf(y);
  if (h > 0) eye.drawFastHLine(ECX - h, y, 2 * h + 1, col);
}

void drawEye(int screenX, float lx, float ly, float pupil, float open, float happy) {
  // limita lo sguardo dentro un cerchio, cosi' l'iride non esce dall'occhio
  float m = sqrtf(lx * lx + ly * ly);
  if (m > 1.0f) { lx /= m; ly /= m; }

  eye.fillSprite(TFT_BLACK);
  eye.fillEllipse(ECX, ECY, ERX, ERY, C_SCLERA);

  int ix = ECX + (int)(lx * 30);
  int iy = ECY + (int)(ly * 28);
  eye.fillCircle(ix, iy, 34, irisDark[palette]);
  eye.fillCircle(ix, iy, 29, irisCol[palette]);
  eye.fillCircle(ix, iy, (int)pupil, TFT_BLACK);
  eye.fillCircle(ix - 11, iy - 11, 7, TFT_WHITE);
  eye.fillCircle(ix + 9, iy + 10, 3, TFT_WHITE);

  // palpebre
  float closedY = ECY + 0.15f * ERY;
  float topY = lerpf(closedY, ECY - ERY, open);
  float botY = lerpf(closedY, ECY + ERY, open) - happy * 0.55f * ERY;

  for (int y = ECY - ERY; y < (int)topY; y++) chordLine(y, C_LID);
  for (int y = (int)botY + 1; y <= ECY + ERY; y++) chordLine(y, C_LID);

  if (open < 0.98f) for (int k = 0; k < 3; k++) chordLine((int)topY + k, C_EDGE);
  if (botY < ECY + ERY - 2) for (int k = 0; k < 3; k++) chordLine((int)botY - k, C_EDGE);

  // occhio chiuso: linea delle ciglia curva
  if (open < 0.12f) {
    for (int dx = -ERX + 8; dx <= ERX - 8; dx++) {
      float r = dx / (float)ERX;
      int y = (int)(closedY + 12 * (1 - r * r));
      eye.fillRect(ECX + dx, y, 1, 4, C_EDGE);
    }
  }
  eye.drawEllipse(ECX, ECY, ERX, ERY, C_EDGE);
  eye.pushSprite(screenX, EYE_Y);
}

void drawZ(uint32_t now) {
  tft.fillRect(250, 0, 70, 34, TFT_BLACK);
  int p = (now / 500) % 3;
  tft.setTextColor(tft.color565(120, 140, 255), TFT_BLACK);
  tft.setTextSize(1 + (p == 0));  tft.drawString("z", 258, 22);
  tft.setTextSize(1 + (p == 1));  tft.drawString("z", 276, 12);
  tft.setTextSize(1 + (p == 2));  tft.drawString("Z", 296, 2);
  zShown = true;
}
void clearZ() {
  if (zShown) { tft.fillRect(250, 0, 70, 34, TFT_BLACK); zShown = false; }
}

void setState(State s, uint32_t now) { state = s; stateT = now; }

void setup() {
  Serial.begin(115200);
  pinMode(PIN_PIR_L, INPUT);
  pinMode(PIN_PIR_C, INPUT);
  pinMode(PIN_PIR_R, INPUT);

  tft.init();
  tft.setRotation(TFT_ROT);
  tft.setBrightness(220);
  tft.fillScreen(TFT_BLACK);
  tft.setTextDatum(textdatum_t::top_left);

  eye.setColorDepth(16);
  if (!eye.createSprite(EW, EH)) {          // fallback se manca memoria
    eye.setColorDepth(8);
    eye.createSprite(EW, EH);
  }

  C_SCLERA = tft.color565(245, 245, 240);
  C_LID    = tft.color565(70, 45, 85);
  C_EDGE   = tft.color565(25, 12, 35);
  irisCol[0]  = tft.color565(50, 130, 255); irisDark[0] = tft.color565(15, 50, 140);
  irisCol[1]  = tft.color565(40, 200, 110); irisDark[1] = tft.color565(10, 90, 50);
  irisCol[2]  = tft.color565(255, 170, 30); irisDark[2] = tft.color565(150, 80, 0);
  irisCol[3]  = tft.color565(180, 90, 255); irisDark[3] = tft.color565(80, 30, 140);

  randomSeed(esp_random());
  for (int i = 0; i < 8; i++) edgeLog[i] = 0;
  lastMotion = millis();
  nextBlink = millis() + 3000;
}

void loop() {
  static uint32_t lastFrame = 0;
  uint32_t now = millis();
  if (now - lastFrame < 30) return;
  float dt = (now - lastFrame) / 1000.0f;
  if (dt > 0.2f) dt = 0.2f;
  lastFrame = now;

  // ---------- sensori ----------
  bool pirReady = now > PIR_WARMUP_MS;
  bool L = pirReady && digitalRead(PIN_PIR_L);
  bool C = pirReady && digitalRead(PIN_PIR_C);
  bool R = pirReady && digitalRead(PIN_PIR_R);
  bool any = L || C || R;

  if ((L && !prevL) || (C && !prevC) || (R && !prevR)) {
    edgeLog[edgeIdx] = now;
    edgeIdx = (edgeIdx + 1) % 8;
    Serial.printf("movimento L=%d C=%d R=%d\n", L, C, R);
  }
  prevL = L; prevC = C; prevR = R;

  float dir = 0; int n = 0; float sum = 0;
  if (L) { sum -= 1; n++; }
  if (C) { n++; }
  if (R) { sum += 1; n++; }
  if (n) dir = sum / n;
  if (any) lastMotion = now;

  // eccitazione: tanti movimenti ravvicinati
  int recent = 0;
  for (int i = 0; i < 8; i++) if (edgeLog[i] && now - edgeLog[i] < 4000) recent++;
  if (recent >= 5 && state == ST_AWAKE) happyUntil = now + 3000;
  float happyTgt = (now < happyUntil) ? 1.0f : 0.0f;

  // ---------- macchina a stati ----------
  switch (state) {
    case ST_SLEEP:
      openTgt = 0; lidSpeed = 5;
      lookTx = 0; lookTy = 0.3f; pupilTgt = 14;
      drawZ(now);
      if (any) {
        clearZ();
        palette = random(4);
        setState(ST_WAKING, now);
      }
      break;

    case ST_WAKING: {
      uint32_t t = now - stateT;
      if (t < 700)       { openTgt = 0.25f; lidSpeed = 2.5f; lookTx = 0; lookTy = 0.2f; pupilTgt = 13; }
      else if (t < 950)  { openTgt = 0.0f;  lidSpeed = 20; }              // ammicca
      else               { openTgt = 1.0f;  lidSpeed = 9;
                           pupilTgt = 25; lookTx = any ? dir : 0; lookTy = -0.1f; }
      if (t > 1700) { setState(ST_AWAKE, now); nextWander = now + 2000; nextBlink = now + 2500; }
      break;
    }

    case ST_AWAKE:
      openTgt = 1.0f; lidSpeed = 14;
      if (happyTgt > 0.5f) {
        pupilTgt = 21;
        lookTx = any ? dir : 0.0f;
        lookTy = -0.3f + 0.3f * sinf(now * 0.012f);       // rimbalza
      } else if (any) {
        pupilTgt = 19;
        lookTx = dir; lookTy = 0.0f;                       // segue!
      } else {
        pupilTgt = 16;
        if (now - lastMotion > 6000 && now > nextWander) { // si guarda intorno
          lookTx = random(-80, 81) / 100.0f;
          lookTy = random(-50, 51) / 100.0f;
          nextWander = now + random(1200, 3500);
        }
      }
      if (now - lastMotion > 20000) setState(ST_DROWSY, now);
      break;

    case ST_DROWSY: {
      uint32_t t = now - stateT;
      lidSpeed = 1.2f; pupilTgt = 12;
      lookTx = 0; lookTy = 0.6f;
      openTgt = (t < 5000) ? 0.45f : 0.0f;
      if (any) { pupilCur = 26; setState(ST_AWAKE, now); }
      else if (t > 5000 && openCur < 0.03f) setState(ST_SLEEP, now);
      break;
    }
  }

  // ---------- animazione fluida ----------
  easeTo(openCur, openTgt, lidSpeed, dt);
  easeTo(lookX, lookTx, 7.0f, dt);
  easeTo(lookY, lookTy, 7.0f, dt);
  easeTo(pupilCur, pupilTgt, 5.0f, dt);
  easeTo(happyCur, happyTgt, 8.0f, dt);

  // ---------- ammiccamento ----------
  float blinkFactor = 1.0f;
  if (!blinking && (state == ST_AWAKE || state == ST_DROWSY) && openCur > 0.4f && now > nextBlink) {
    blinking = true; blinkStart = now;
  }
  if (blinking) {
    float f = (now - blinkStart) / 160.0f;
    if (f >= 1.0f) { blinking = false; nextBlink = now + random(2500, 6500); }
    else blinkFactor = fabsf(2.0f * f - 1.0f);
  }

  // ---------- disegno ----------
  float openEff = openCur * blinkFactor;
  drawEye(EYE_X_L, lookX, lookY, pupilCur, openEff, happyCur);
  drawEye(EYE_X_R, lookX, lookY, pupilCur, openEff, happyCur);
}
