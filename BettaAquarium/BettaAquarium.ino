#include <M5Unified.h>
#include <Preferences.h>
#include <math.h>

// ==========================================
// CONFIGURAZIONE E STATO PERSISTENTE
// ==========================================
static const int FULL_GROWTH_DAYS = 28;
static const float BABY_SPAWN_DAY = 27.0f; // Giorno 28 (0-based >= 27.0)
static const int MAX_FOOD = 18;
static const int MAX_BUBBLES = 28;
static const int MAX_SPORES = 24;
static const int SPRITE_W = 92;
static const int SPRITE_H = 68;

struct TankState {
  unsigned long createdEpochSec = 0;
  int simulatedDays = 0;
  uint8_t timeMode = 0;      // 0 = Giorno, 1 = Tramonto, 2 = Notte
  uint8_t cleanliness = 100; // 0..100
  uint8_t feedsToday = 0;    // max 2 al giorno
  uint16_t lastFeedDayNum = 0;
};

struct Betta {
  const char* name;
  bool isMale;
  bool isBaby;
  float x;
  float y;
  float vx;
  float vy;
  float targetX;
  float targetY;
  int facing;
  float scale;
  float phase;
  uint16_t bodyDark;
  uint16_t bodyLight;
  uint16_t finBase;
  uint16_t finTip;
  float greetTimer;
};

struct Particle {
  bool active;
  float x;
  float y;
  float vy;
  float r;
  float phase;
};

M5Canvas canvas(&M5.Display);
M5Canvas fishSprite(&M5.Display);
bool spriteReady = false;
bool fishSpriteReady = false;
bool bgDrawnOnce = false;
uint8_t lastDrawnTimeMode = 255;
uint8_t lastDrawnCleanliness = 255;
int lastDrawnSimDays = -9999;
uint16_t lastDrawnDayNum = 0;
uint8_t lastDrawnFeeds = 255;
String lastDrawnToast = "";
Preferences prefs;

// Dimensioni logiche fisse 320x240 per l'orientamento orizzontale
static const int TANK_W = 320;
static const int TANK_H = 240;
int dispW = TANK_W;
int dispH = TANK_H;

struct RectBox {
  int x;
  int y;
  int w;
  int h;
  bool valid;
};

RectBox prevFishBox[3];
RectBox prevFoodBox[MAX_FOOD];
RectBox prevBubbleBox[MAX_BUBBLES];
RectBox prevSporeBox[MAX_SPORES];

TankState tank;
unsigned long elapsedSecondsRun = 0;
unsigned long lastTickMs = 0;
unsigned long lastSaveMs = 0;

String toastMsg = "";
unsigned long toastUntilMs = 0;

float snailX = 155.0f;
int snailDir = 1;

Particle foods[MAX_FOOD];
Particle bubbles[MAX_BUBBLES];
Particle spores[MAX_SPORES];

Betta bettas[3] = {
  {
    "S", true, false,
    105.0f, 105.0f, 0.55f, 0.05f,
    210.0f, 95.0f, 1, 1.08f, 0.0f,
    0x1115, 0x3DFB, 0x1A59, 0xFBB2, 0.0f
  },
  {
    "G", false, false,
    215.0f, 132.0f, -0.50f, -0.04f,
    95.0f, 125.0f, -1, 0.90f, 2.2f,
    0x40F2, 0xEC1E, 0x6114, 0xFE5A, 0.0f
  },
  {
    "*", false, true,
    85.0f, 65.0f, 0.45f, 0.05f,
    150.0f, 82.0f, 1, 0.52f, 4.1f,
    0x0AE9, 0x9FF3, 0x0CB1, 0xFD36, 0.0f
  }
};

// ==========================================
// FUNZIONI DI TEMPO E CRESCITA
// ==========================================
float getElapsedDays() {
  float realDays = (float)elapsedSecondsRun / 86400.0f;
  return fmaxf(0.0f, realDays + (float)tank.simulatedDays);
}

uint16_t getActiveDayNumber() {
  return (uint16_t)(floorf(getElapsedDays()) + 1);
}

float getPlantGrowthFactor() {
  float progress = fminf(1.0f, getElapsedDays() / (float)FULL_GROWTH_DAYS);
  return 0.10f + progress * 0.90f;
}

bool isDay28Reached() {
  return getElapsedDays() >= BABY_SPAWN_DAY;
}

void showToast(const String& msg) {
  (void)msg;
  toastMsg = "";
  toastUntilMs = 0;
}

void markBgDirty() {
  bgDrawnOnce = false;
}

void loadTankState() {
  prefs.begin("betta_tank", true);
  tank.simulatedDays = prefs.getInt("sim_days", 0);
  tank.timeMode = prefs.getUChar("time_mode", 0);
  tank.cleanliness = prefs.getUChar("clean", 100);
  tank.feedsToday = prefs.getUChar("feeds", 0);
  tank.lastFeedDayNum = prefs.getUShort("feed_day", 0);
  elapsedSecondsRun = prefs.getULong("run_sec", 0);
  prefs.end();

  if (tank.timeMode > 2) tank.timeMode = 0;
  if (tank.cleanliness > 100) tank.cleanliness = 100;

  uint16_t today = getActiveDayNumber();
  if (tank.lastFeedDayNum != today) {
    tank.feedsToday = 0;
    tank.lastFeedDayNum = today;
  }
  markBgDirty();
}

void saveTankState() {
  prefs.begin("betta_tank", false);
  prefs.putInt("sim_days", tank.simulatedDays);
  prefs.putUChar("time_mode", tank.timeMode);
  prefs.putUChar("clean", tank.cleanliness);
  prefs.putUChar("feeds", tank.feedsToday);
  prefs.putUShort("feed_day", tank.lastFeedDayNum);
  prefs.putULong("run_sec", elapsedSecondsRun);
  prefs.end();
}

void spawnBubble(float x, float y, float r) {
  for (int i = 0; i < MAX_BUBBLES; i++) {
    if (!bubbles[i].active) {
      bubbles[i] = {
        true,
        x,
        y,
        0.55f + (random(0, 35) / 100.0f),
        r,
        (float)random(0, 628) * 0.01f
      };
      break;
    }
  }
}

void spawnSpore(float x, float y) {
  for (int i = 0; i < MAX_SPORES; i++) {
    if (!spores[i].active) {
      spores[i] = {
        true,
        x,
        y,
        0.25f + (random(0, 25) / 100.0f),
        2.0f,
        (float)random(0, 628) * 0.01f
      };
      break;
    }
  }
}

float getSandY(float x) {
  return (dispH * 0.86f) + sinf(x * 0.025f) * 3.5f + cosf(x * 0.06f) * 1.2f;
}

M5Canvas* getTargetCanvas() {
  return spriteReady ? &canvas : nullptr;
}

// Disegna il gradiente dell'acqua usando righe orizzontali dirette su un target specifico
void drawWaterGradientFast(M5Canvas* gfx, uint16_t topCol, uint16_t midCol, uint16_t botCol, int waterBottom) {
  int r1 = (topCol >> 11) & 0x1F, g1 = (topCol >> 5) & 0x3F, b1 = topCol & 0x1F;
  int r2 = (midCol >> 11) & 0x1F, g2 = (midCol >> 5) & 0x3F, b2 = midCol & 0x1F;
  int r3 = (botCol >> 11) & 0x1F, g3 = (botCol >> 5) & 0x3F, b3 = botCol & 0x1F;

  for (int y = 0; y < waterBottom; y += 4) {
    float t = (float)y / (float)waterBottom;
    int r, g, b;
    if (t < 0.45f) {
      float k = t / 0.45f;
      r = (int)(r1 * (1.0f - k) + r2 * k);
      g = (int)(g1 * (1.0f - k) + g2 * k);
      b = (int)(b1 * (1.0f - k) + b2 * k);
    } else {
      float k = (t - 0.45f) / 0.55f;
      r = (int)(r2 * (1.0f - k) + r3 * k);
      g = (int)(g2 * (1.0f - k) + g3 * k);
      b = (int)(b2 * (1.0f - k) + b3 * k);
    }
    uint16_t c = (uint16_t)(((r & 0x1F) << 11) | ((g & 0x3F) << 5) | (b & 0x1F));
    if (gfx) gfx->fillRect(0, y, dispW, 4, c);
    else M5.Display.fillRect(0, y, dispW, 4, c);
  }
}

// ==========================================
// DISEGNO SCENA ACQUARIO (320x240)
// ==========================================
void drawWaterAndSurface(float time, M5Canvas* target = nullptr) {
  M5Canvas* gfx = target ? target : getTargetCanvas();
  uint16_t topCol, midCol, botCol;
  if (tank.timeMode == 0) {
    topCol = 0x575F; midCol = 0x059B; botCol = 0x02D1;
  } else if (tank.timeMode == 1) {
    topCol = 0xFDCE; midCol = 0xD356; botCol = 0x0A4E;
  } else {
    topCol = 0x19D1; midCol = 0x0949; botCol = 0x00A5;
  }

  int waterBottom = dispH - 22;
  drawWaterGradientFast(gfx, topCol, midCol, botCol, waterBottom);

  int surfY = 26;
  for (int x = 0; x < dispW; x += 8) {
    int wy = surfY + (int)(sinf(x * 0.05f + time * 2.0f) * 2.0f);
    uint16_t col = tank.timeMode == 2 ? 0x64BF : 0xFFFF;
    if (gfx) gfx->drawFastHLine(x, wy, 8, col);
    else M5.Display.drawFastHLine(x, wy, 8, col);
  }

  float elapsed = getElapsedDays();
  if (elapsed >= 0.5f) {
    float prog = fminf(1.0f, elapsed / 14.0f);
    int count = 6 + (int)(prog * 18);
    for (int i = 0; i < count; i++) {
      float ang = i * 2.4f;
      float dist = sqrtf((float)i / count) * (8.0f + prog * 18.0f);
      int bx = (int)(dispW * 0.24f) + (int)(cosf(ang) * dist * 1.4f);
      int by = surfY + 2 + (int)(sinf(ang) * dist * 0.2f + sinf(time * 2.0f + i));
      if (gfx) gfx->drawCircle(bx, by, 2, 0xD7FF);
      else M5.Display.drawCircle(bx, by, 2, 0xD7FF);
    }
  }
}

void drawSandAndDecor(float time, M5Canvas* target = nullptr) {
  (void)time;
  M5Canvas* gfx = target ? target : getTargetCanvas();
  uint16_t sandTop = (tank.timeMode == 2) ? 0x42AC : ((tank.timeMode == 1) ? 0xFEB5 : 0xFF31);
  uint16_t sandBot = (tank.timeMode == 2) ? 0x18E5 : ((tank.timeMode == 1) ? 0xC282 : 0xD4A1);

  for (int x = 0; x < dispW; x += 4) {
    int sy = (int)getSandY((float)x);
    if (gfx) {
      gfx->fillRect(x, sy, 4, dispH - sy, sandTop);
      if (sy + 6 < dispH) gfx->fillRect(x + 2, sy + 6, 2, dispH - (sy + 6), sandBot);
    } else {
      M5.Display.fillRect(x, sy, 4, dispH - sy, sandTop);
      if (sy + 6 < dispH) M5.Display.fillRect(x + 2, sy + 6, 2, dispH - (sy + 6), sandBot);
    }
  }

  const int pebX[] = { 34, 88, 138, 195, 255, 296 };
  uint16_t pebCol = tank.timeMode == 2 ? 0x52AA : 0xBDF7;
  for (int i = 0; i < 6; i++) {
    int py = (int)getSandY((float)pebX[i]) + 7;
    if (gfx) gfx->fillEllipse(pebX[i], py, 6, 3, pebCol);
    else M5.Display.fillEllipse(pebX[i], py, 6, 3, pebCol);
  }

  int h1x = 62, h1y = (int)getSandY(62) + 2;
  uint16_t clay = (tank.timeMode == 0) ? 0xD2A1 : 0x7981;
  if (gfx) {
    gfx->fillEllipse(h1x, h1y - 8, 16, 10, clay);
    gfx->fillRect(h1x + 10, h1y - 13, 8, 10, clay);
    gfx->fillEllipse(h1x + 18, h1y - 8, 3, 5, 0x0842);
    if (tank.timeMode > 0) gfx->fillCircle(h1x + 15, h1y - 8, 4, 0xFFE6);
  } else {
    M5.Display.fillEllipse(h1x, h1y - 8, 16, 10, clay);
    M5.Display.fillRect(h1x + 10, h1y - 13, 8, 10, clay);
    M5.Display.fillEllipse(h1x + 18, h1y - 8, 3, 5, 0x0842);
    if (tank.timeMode > 0) M5.Display.fillCircle(h1x + 15, h1y - 8, 4, 0xFFE6);
  }

  int h2x = 248, h2y = (int)getSandY(248) + 2;
  uint16_t wall = (tank.timeMode == 0) ? 0xEF7D : 0x7BEF;
  uint16_t roof = (tank.timeMode == 0) ? 0x8261 : 0x4941;
  uint16_t winCol = (tank.timeMode > 0) ? 0xFFE6 : 0x3E7F;
  if (gfx) {
    gfx->fillRoundRect(h2x - 16, h2y - 24, 32, 24, 3, wall);
    gfx->fillTriangle(h2x - 20, h2y - 22, h2x, h2y - 38, h2x + 20, h2y - 22, roof);
    gfx->fillRoundRect(h2x - 10, h2y - 12, 8, 12, 3, 0x0863);
    gfx->fillCircle(h2x + 7, h2y - 13, 4, winCol);
  } else {
    M5.Display.fillRoundRect(h2x - 16, h2y - 24, 32, 24, 3, wall);
    M5.Display.fillTriangle(h2x - 20, h2y - 22, h2x, h2y - 38, h2x + 20, h2y - 22, roof);
    M5.Display.fillRoundRect(h2x - 10, h2y - 12, 8, 12, 3, 0x0863);
    M5.Display.fillCircle(h2x + 7, h2y - 13, 4, winCol);
  }
}

void drawPlantsAndSnail(float time, M5Canvas* target = nullptr) {
  M5Canvas* gfx = target ? target : getTargetCanvas();
  float growth = getPlantGrowthFactor();
  float elapsed = getElapsedDays();
  bool glowReady = isDay28Reached();

  const int valX[2] = { 26, 290 };
  uint16_t vCol1 = tank.timeMode == 2 ? 0x1B86 : 0x2E89;
  uint16_t vCol2 = tank.timeMode == 2 ? 0x2CE9 : 0x4F2D;
  for (int v = 0; v < 2; v++) {
    int baseX = valX[v];
    int baseY = (int)getSandY((float)baseX) + 2;
    float maxH = (v == 0 ? 105.0f : 112.0f) * growth;
    for (int b = -2; b <= 2; b++) {
      float bh = maxH * (0.75f + (abs(b) % 2) * 0.2f);
      float sway = sinf(time * 1.4f + b + v) * (6.0f * growth + 2.0f);
      int tipX = baseX + b * 6 + (int)sway;
      int tipY = baseY - (int)bh;
      if (gfx) {
        gfx->drawLine(baseX + b * 2, baseY, tipX, tipY, vCol1);
        gfx->drawLine(baseX + b * 2 + 1, baseY, tipX + 1, tipY, vCol2);
        if (glowReady && b == 0) gfx->fillCircle(tipX, tipY, 2, 0xFFE6);
      } else {
        M5.Display.drawLine(baseX + b * 2, baseY, tipX, tipY, vCol1);
        M5.Display.drawLine(baseX + b * 2 + 1, baseY, tipX + 1, tipY, vCol2);
        if (glowReady && b == 0) M5.Display.fillCircle(tipX, tipY, 2, 0xFFE6);
      }
      if (glowReady && b == 0 && random(0, 100) < 2) spawnSpore((float)tipX, (float)tipY);
    }
  }

  struct MarimoDef { float x; float r; float spawnDay; };
  MarimoDef marimos[4] = {
    { 82.0f,  12.0f, 0.0f },
    { 228.0f, 11.0f, 0.0f },
    { 102.0f,  8.5f, 7.0f },
    { 210.0f,  8.5f, 14.0f }
  };
  uint16_t mFill = tank.timeMode == 2 ? 0x1324 : 0x1C66;
  uint16_t mRing = tank.timeMode == 2 ? 0x2CE9 : 0x4F2D;
  for (int m = 0; m < 4; m++) {
    if (marimos[m].spawnDay > 0.0f && elapsed < marimos[m].spawnDay) continue;
    float age = fmaxf(0.0f, elapsed - marimos[m].spawnDay);
    float mGrowth = 0.35f + fminf(1.0f, age / (float)FULL_GROWTH_DAYS) * 0.65f;
    int mr = (int)(marimos[m].r * mGrowth);
    int mx = (int)marimos[m].x;
    int my = (int)getSandY(marimos[m].x) - mr / 2 + 2;
    if (gfx) {
      gfx->fillCircle(mx, my, mr, mFill);
      gfx->drawCircle(mx, my, mr, mRing);
      if (glowReady) gfx->fillCircle(mx, my - mr + 2, 2, 0xFFE6);
    } else {
      M5.Display.fillCircle(mx, my, mr, mFill);
      M5.Display.drawCircle(mx, my, mr, mRing);
      if (glowReady) M5.Display.fillCircle(mx, my - mr + 2, 2, 0xFFE6);
    }
  }

  const int anuX[2] = { 138, 192 };
  uint16_t aLeaf = tank.timeMode == 2 ? 0x1B86 : 0x26C9;
  for (int a = 0; a < 2; a++) {
    int ax = anuX[a];
    int ay = (int)getSandY((float)ax) + 2;
    float stemH = (a == 0 ? 68.0f : 60.0f) * growth;
    int leaves = max(2, (int)(7 * growth));
    for (int l = 1; l <= leaves; l++) {
      float ratio = (float)l / 7.0f;
      int side = (l % 2 == 0) ? 1 : -1;
      int lx = ax + side * (8 + (int)(ratio * 10)) + (int)(sinf(time * 1.2f + l) * 2.0f);
      int ly = ay - (int)(stemH * ratio);
      if (gfx) {
        gfx->drawLine(ax, ay, lx, ly, 0x13A5);
        gfx->fillEllipse(lx + side * 4, ly, 6, 3, aLeaf);
        if (glowReady && l == leaves) gfx->fillCircle(lx + side * 6, ly - 2, 2, 0xFFE6);
      } else {
        M5.Display.drawLine(ax, ay, lx, ly, 0x13A5);
        M5.Display.fillEllipse(lx + side * 4, ly, 6, 3, aLeaf);
        if (glowReady && l == leaves) M5.Display.fillCircle(lx + side * 6, ly - 2, 2, 0xFFE6);
      }
      if (glowReady && l == leaves && random(0, 100) < 2) spawnSpore((float)(lx + side * 6), (float)(ly - 2));
    }
  }

  snailX += snailDir * 0.08f;
  if (snailX > 282.0f) snailDir = -1;
  if (snailX < 38.0f)  snailDir = 1;
  int sx = (int)snailX;
  int sy = (int)getSandY(snailX) + 5;
  if (gfx) {
    gfx->fillEllipse(sx, sy, 6, 2, 0xFF77);
    gfx->fillCircle(sx - snailDir, sy - 2, 4, 0xDC81);
    gfx->drawCircle(sx - snailDir, sy - 2, 4, 0x7981);
  } else {
    M5.Display.fillEllipse(sx, sy, 6, 2, 0xFF77);
    M5.Display.fillCircle(sx - snailDir, sy - 2, 4, 0xDC81);
    M5.Display.drawCircle(sx - snailDir, sy - 2, 4, 0x7981);
  }
}

void renderStaticBackground(float time) {
  drawWaterAndSurface(time, nullptr);
  drawSandAndDecor(time, nullptr);
  drawPlantsAndSnail(time, nullptr);

  int dirt = 100 - tank.cleanliness;
  if (dirt > 5) {
    int spots = dirt / 3;
    for (int i = 0; i < spots; i++) {
      int ax = (i * 53 + 17) % (dispW - 10) + 5;
      int ay = (i * 37 + 35) % (dispH - 65) + 30;
      M5.Display.drawCircle(ax, ay, 3 + (i % 3), 0x4F2D);
    }
  }
}

void restorePatchFromStaticBg(const RectBox& box, float timeSec) {
  if (!box.valid || box.w <= 0 || box.h <= 0) return;

  int x0 = constrain(box.x, 0, dispW - 1);
  int y0 = constrain(box.y, 21, dispH - 17);
  int x1 = constrain(box.x + box.w, 1, dispW);
  int y1 = constrain(box.y + box.h, 22, dispH - 16);
  int w = x1 - x0;
  int h = y1 - y0;
  if (w <= 0 || h <= 0) return;

  M5.Display.setClipRect(x0, y0, w, h);
  drawWaterAndSurface(timeSec, nullptr);
  drawSandAndDecor(timeSec, nullptr);
  drawPlantsAndSnail(timeSec, nullptr);

  int dirt = 100 - tank.cleanliness;
  if (dirt > 5) {
    int spots = dirt / 3;
    for (int i = 0; i < spots; i++) {
      int ax = (i * 53 + 17) % (dispW - 10) + 5;
      int ay = (i * 37 + 35) % (dispH - 65) + 30;
      M5.Display.drawCircle(ax, ay, 3 + (i % 3), 0x4F2D);
    }
  }
  M5.Display.clearClipRect();
}

void drawBettaOnCanvas(Betta& f, float time, M5Canvas* gfx, int cx, int cy) {
  if (f.isBaby && !isDay28Reached()) return;

  int dir = f.facing;
  float s = f.scale;
  float wave = sinf(time * 6.0f + f.phase) * 4.0f * s;

  int tailLen = (int)((f.isMale ? 26 : 16) * s);
  int tailH   = (int)((f.isMale ? 18 : 11) * s);
  int finH = (int)((f.isMale ? 14 : 8) * s);
  int rx = (int)(10 * s);
  int ry = (int)(5 * s);

  gfx->fillTriangle(cx - dir * (int)(6 * s), cy, cx - dir * tailLen, cy - tailH + (int)wave, cx - dir * tailLen, cy + tailH + (int)wave, f.finBase);
  gfx->drawLine(cx - dir * tailLen, cy - tailH + (int)wave, cx - dir * tailLen, cy + tailH + (int)wave, f.finTip);
  gfx->fillTriangle(cx + dir * (int)(2 * s), cy - (int)(3 * s), cx - dir * (int)(12 * s), cy - finH + (int)(wave * 0.5f), cx - dir * (int)(8 * s), cy - (int)(2 * s), f.finTip);
  gfx->fillTriangle(cx + dir * (int)(3 * s), cy + (int)(3 * s), cx - dir * (int)(13 * s), cy + finH + (int)(wave * 0.5f), cx - dir * (int)(8 * s), cy + (int)(2 * s), f.finTip);
  gfx->fillEllipse(cx, cy, rx, ry, f.bodyDark);
  gfx->fillEllipse(cx + dir * 2, cy, (int)(rx * 0.7f), (int)(ry * 0.75f), f.bodyLight);
  gfx->fillCircle(cx + dir * (int)(6 * s), cy - (int)(1 * s), max(1, (int)(1.5f * s)), 0x0000);
  gfx->drawPixel(cx + dir * (int)(6 * s), cy - (int)(2 * s), 0xFFFF);

  if (f.greetTimer > 0.0f) {
    f.greetTimer -= 0.03f;
    gfx->fillRoundRect(cx - 14, cy - (int)(22 * s) - 10, 28, 13, 5, 0x0863);
    gfx->drawRoundRect(cx - 14, cy - (int)(22 * s) - 10, 28, 13, 5, 0xFFFF);
    gfx->setTextColor(0xFFFF);
    gfx->setTextDatum(MC_DATUM);
    gfx->drawString(String(f.name) + " <3", cx, cy - (int)(22 * s) - 3);
  }
}

void drawBetta(Betta& f, float time) {
  if (f.isBaby && !isDay28Reached()) return;
  M5Canvas* gfx = getTargetCanvas();

  int x = (int)f.x;
  int y = (int)f.y;

  if (fishSpriteReady) {
    fishSprite.fillScreen(0x0000);
    drawBettaOnCanvas(f, time, &fishSprite, SPRITE_W / 2, SPRITE_H / 2 + 4);
    fishSprite.pushSprite(x - SPRITE_W / 2, y - SPRITE_H / 2 - 4, 0x0000);
    return;
  }

  int dir = f.facing;
  float s = f.scale;
  float wave = sinf(time * 6.0f + f.phase) * 4.0f * s;

  int tailLen = (int)((f.isMale ? 26 : 16) * s);
  int tailH   = (int)((f.isMale ? 18 : 11) * s);
  int finH = (int)((f.isMale ? 14 : 8) * s);
  int rx = (int)(10 * s);
  int ry = (int)(5 * s);

  if (gfx) {
    gfx->fillTriangle(x - dir * (int)(6 * s), y, x - dir * tailLen, y - tailH + (int)wave, x - dir * tailLen, y + tailH + (int)wave, f.finBase);
    gfx->drawLine(x - dir * tailLen, y - tailH + (int)wave, x - dir * tailLen, y + tailH + (int)wave, f.finTip);
    gfx->fillTriangle(x + dir * (int)(2 * s), y - (int)(3 * s), x - dir * (int)(12 * s), y - finH + (int)(wave * 0.5f), x - dir * (int)(8 * s), y - (int)(2 * s), f.finTip);
    gfx->fillTriangle(x + dir * (int)(3 * s), y + (int)(3 * s), x - dir * (int)(13 * s), y + finH + (int)(wave * 0.5f), x - dir * (int)(8 * s), y + (int)(2 * s), f.finTip);
    gfx->fillEllipse(x, y, rx, ry, f.bodyDark);
    gfx->fillEllipse(x + dir * 2, y, (int)(rx * 0.7f), (int)(ry * 0.75f), f.bodyLight);
    gfx->fillCircle(x + dir * (int)(6 * s), y - (int)(1 * s), max(1, (int)(1.5f * s)), 0x0000);
    gfx->drawPixel(x + dir * (int)(6 * s), y - (int)(2 * s), 0xFFFF);

    if (f.greetTimer > 0.0f) {
      f.greetTimer -= 0.03f;
      gfx->fillRoundRect(x - 14, y - (int)(22 * s) - 10, 28, 13, 5, 0x0863);
      gfx->drawRoundRect(x - 14, y - (int)(22 * s) - 10, 28, 13, 5, 0xFFFF);
      gfx->setTextColor(0xFFFF);
      gfx->setTextDatum(MC_DATUM);
      gfx->drawString(String(f.name) + " <3", x, y - (int)(22 * s) - 3);
    }
  } else {
    M5.Display.fillTriangle(x - dir * (int)(6 * s), y, x - dir * tailLen, y - tailH + (int)wave, x - dir * tailLen, y + tailH + (int)wave, f.finBase);
    M5.Display.drawLine(x - dir * tailLen, y - tailH + (int)wave, x - dir * tailLen, y + tailH + (int)wave, f.finTip);
    M5.Display.fillTriangle(x + dir * (int)(2 * s), y - (int)(3 * s), x - dir * (int)(12 * s), y - finH + (int)(wave * 0.5f), x - dir * (int)(8 * s), y - (int)(2 * s), f.finTip);
    M5.Display.fillTriangle(x + dir * (int)(3 * s), y + (int)(3 * s), x - dir * (int)(13 * s), y + finH + (int)(wave * 0.5f), x - dir * (int)(8 * s), y + (int)(2 * s), f.finTip);
    M5.Display.fillEllipse(x, y, rx, ry, f.bodyDark);
    M5.Display.fillEllipse(x + dir * 2, y, (int)(rx * 0.7f), (int)(ry * 0.75f), f.bodyLight);
    M5.Display.fillCircle(x + dir * (int)(6 * s), y - (int)(1 * s), max(1, (int)(1.5f * s)), 0x0000);
    M5.Display.drawPixel(x + dir * (int)(6 * s), y - (int)(2 * s), 0xFFFF);

    if (f.greetTimer > 0.0f) {
      f.greetTimer -= 0.03f;
      M5.Display.fillRoundRect(x - 14, y - (int)(22 * s) - 10, 28, 13, 5, 0x0863);
      M5.Display.drawRoundRect(x - 14, y - (int)(22 * s) - 10, 28, 13, 5, 0xFFFF);
      M5.Display.setTextColor(0xFFFF);
      M5.Display.setTextDatum(MC_DATUM);
      M5.Display.drawString(String(f.name) + " <3", x, y - (int)(22 * s) - 3);
    }
  }
}

void updateAndDrawParticles(float time) {
  M5Canvas* gfx = getTargetCanvas();
  for (int i = 0; i < MAX_FOOD; i++) {
    if (!foods[i].active) continue;
    foods[i].y += foods[i].vy;
    foods[i].x += sinf(foods[i].y * 0.1f + foods[i].phase) * 0.25f;
    if (gfx) gfx->fillCircle((int)foods[i].x, (int)foods[i].y, 2, 0xFD20);
    else M5.Display.fillCircle((int)foods[i].x, (int)foods[i].y, 2, 0xFD20);
    if (foods[i].y >= getSandY(foods[i].x)) foods[i].active = false;
  }

  for (int i = 0; i < MAX_BUBBLES; i++) {
    if (!bubbles[i].active) continue;
    bubbles[i].y -= bubbles[i].vy;
    bubbles[i].x += sinf(bubbles[i].y * 0.08f + bubbles[i].phase) * 0.3f;
    if (gfx) gfx->drawCircle((int)bubbles[i].x, (int)bubbles[i].y, (int)bubbles[i].r, 0xFFFF);
    else M5.Display.drawCircle((int)bubbles[i].x, (int)bubbles[i].y, (int)bubbles[i].r, 0xFFFF);
    if (bubbles[i].y < 27) bubbles[i].active = false;
  }

  for (int i = 0; i < MAX_SPORES; i++) {
    if (!spores[i].active) continue;
    spores[i].y -= spores[i].vy;
    spores[i].x += sinf(time * 2.0f + spores[i].phase) * 0.45f;
    if (gfx) gfx->fillCircle((int)spores[i].x, (int)spores[i].y, 2, 0xFFE6);
    else M5.Display.fillCircle((int)spores[i].x, (int)spores[i].y, 2, 0xFFE6);
    if (spores[i].y < 28) spores[i].active = false;
  }

  if (gfx) {
    int dirt = 100 - tank.cleanliness;
    if (dirt > 5) {
      int spots = dirt / 3;
      for (int i = 0; i < spots; i++) {
        int ax = (i * 53 + 17) % (dispW - 10) + 5;
        int ay = (i * 37 + 35) % (dispH - 65) + 30;
        gfx->drawCircle(ax, ay, 3 + (i % 3), 0x4F2D);
      }
    }
  }
}

void updateAndDrawDirtyDynamic(float timeSec) {
  for (int i = 0; i < 3; i++) {
    if (prevFishBox[i].valid) {
      restorePatchFromStaticBg(prevFishBox[i], timeSec);
      prevFishBox[i].valid = false;
    }
  }
  for (int i = 0; i < MAX_FOOD; i++) {
    if (prevFoodBox[i].valid) {
      restorePatchFromStaticBg(prevFoodBox[i], timeSec);
      prevFoodBox[i].valid = false;
    }
  }
  for (int i = 0; i < MAX_BUBBLES; i++) {
    if (prevBubbleBox[i].valid) {
      restorePatchFromStaticBg(prevBubbleBox[i], timeSec);
      prevBubbleBox[i].valid = false;
    }
  }
  for (int i = 0; i < MAX_SPORES; i++) {
    if (prevSporeBox[i].valid) {
      restorePatchFromStaticBg(prevSporeBox[i], timeSec);
      prevSporeBox[i].valid = false;
    }
  }

  updateBettas(timeSec);

  for (int i = 0; i < 3; i++) {
    Betta& f = bettas[i];
    if (f.isBaby && !isDay28Reached()) continue;
    drawBetta(f, timeSec);
    prevFishBox[i] = { (int)f.x - SPRITE_W / 2 - 2, (int)f.y - SPRITE_H / 2 - 6, SPRITE_W + 4, SPRITE_H + 8, true };
  }

  for (int i = 0; i < MAX_FOOD; i++) {
    if (!foods[i].active) continue;
    foods[i].y += foods[i].vy;
    foods[i].x += sinf(foods[i].y * 0.1f + foods[i].phase) * 0.25f;
    int fx = (int)foods[i].x;
    int fy = (int)foods[i].y;
    M5.Display.fillCircle(fx, fy, 2, 0xFD20);
    prevFoodBox[i] = { fx - 4, fy - 4, 8, 8, true };
    if (foods[i].y >= getSandY(foods[i].x)) foods[i].active = false;
  }

  for (int i = 0; i < MAX_BUBBLES; i++) {
    if (!bubbles[i].active) continue;
    bubbles[i].y -= bubbles[i].vy;
    bubbles[i].x += sinf(bubbles[i].y * 0.08f + bubbles[i].phase) * 0.3f;
    int bx = (int)bubbles[i].x;
    int by = (int)bubbles[i].y;
    int br = max(2, (int)bubbles[i].r);
    M5.Display.drawCircle(bx, by, br, 0xFFFF);
    prevBubbleBox[i] = { bx - br - 2, by - br - 2, br * 2 + 4, br * 2 + 4, true };
    if (bubbles[i].y < 27) bubbles[i].active = false;
  }

  for (int i = 0; i < MAX_SPORES; i++) {
    if (!spores[i].active) continue;
    spores[i].y -= spores[i].vy;
    spores[i].x += sinf(timeSec * 2.0f + spores[i].phase) * 0.45f;
    int sx = (int)spores[i].x;
    int sy = (int)spores[i].y;
    M5.Display.fillCircle(sx, sy, 2, 0xFFE6);
    prevSporeBox[i] = { sx - 4, sy - 4, 8, 8, true };
    if (spores[i].y < 28) spores[i].active = false;
  }
}

void updateBettas(float time) {
  for (int idx = 0; idx < 3; idx++) {
    Betta& f = bettas[idx];
    if (f.isBaby && !isDay28Reached()) continue;

    int nearestFood = -1;
    float minDist = 9999.0f;
    for (int i = 0; i < MAX_FOOD; i++) {
      if (!foods[i].active) continue;
      float d = hypotf(foods[i].x - f.x, foods[i].y - f.y);
      if (d < minDist) {
        minDist = d;
        nearestFood = i;
      }
    }

    if (nearestFood != -1) {
      f.targetX = foods[nearestFood].x;
      f.targetY = foods[nearestFood].y;
      if (minDist < 10.0f) {
        foods[nearestFood].active = false;
        spawnBubble(f.x + f.facing * 8, f.y - 3, 2.0f);
      }
    } else {
      float dTarget = hypotf(f.targetX - f.x, f.targetY - f.y);
      if (dTarget < 16.0f || random(0, 220) == 0) {
        if (f.isBaby && random(0, 100) < 50) {
          Betta& parent = bettas[random(0, 2)];
          f.targetX = constrain(parent.x + random(-35, 35), 25.0f, (float)(dispW - 25));
          f.targetY = constrain(parent.y + random(-25, 25), 42.0f, (float)(dispH - 55));
        } else {
          f.targetX = random(30, dispW - 30);
          f.targetY = random(42, dispH - 55);
        }
      }
    }

    float dx = f.targetX - f.x;
    float dy = f.targetY - f.y;
    float dist = fmaxf(1.0f, hypotf(dx, dy));
    float speed = (nearestFood != -1) ? 1.25f : 0.55f;

    f.vx += ((dx / dist) * speed - f.vx) * 0.05f;
    f.vy += ((dy / dist) * speed - f.vy) * 0.05f;
    f.x += f.vx;
    f.y += f.vy + sinf(time * 2.2f + f.phase) * 0.12f;

    if (fabsf(f.vx) > 0.05f) {
      f.facing = (f.vx >= 0.0f) ? 1 : -1;
    }
    if (random(0, 320) == 0) {
      spawnBubble(f.x + f.facing * 8, f.y - 2, 1.5f);
    }
  }
}

void drawHUD() {
  M5Canvas* gfx = getTargetCanvas();
  int footH = 16;
  int footY = dispH - footH;
  uint16_t dayNum = getActiveDayNumber();
  String title = isDay28Reached() ? "S, G & *  |  Giorno " : "S & G  |  Giorno ";
  String fullTitle = title + String(dayNum);
  String foodStr = "Cibo " + String(tank.feedsToday) + "/2";
  String cleanStr = "Vetro " + String(tank.cleanliness) + "%";

  if (!gfx && bgDrawnOnce &&
      lastDrawnTimeMode == tank.timeMode &&
      lastDrawnCleanliness == tank.cleanliness &&
      lastDrawnSimDays == tank.simulatedDays &&
      lastDrawnDayNum == dayNum &&
      lastDrawnFeeds == tank.feedsToday &&
      lastDrawnToast == "") {
    return;
  }

  lastDrawnTimeMode = tank.timeMode;
  lastDrawnCleanliness = tank.cleanliness;
  lastDrawnSimDays = tank.simulatedDays;
  lastDrawnDayNum = dayNum;
  lastDrawnFeeds = tank.feedsToday;
  lastDrawnToast = "";

  if (gfx) {
    gfx->fillRect(0, 0, dispW, 20, 0x0842);
    gfx->drawFastHLine(0, 20, dispW, 0x2969);
    gfx->setTextSize(1);
    gfx->setTextColor(0x7EBF);
    gfx->setTextDatum(ML_DATUM);
    gfx->drawString(fullTitle, 6, 10);
    gfx->setTextColor(0xFDE6);
    gfx->setTextDatum(MC_DATUM);
    gfx->drawString(foodStr, dispW / 2 + 25, 10);
    gfx->setTextColor(0x6F73);
    gfx->setTextDatum(MR_DATUM);
    gfx->drawString(cleanStr, dispW - 6, 10);

    gfx->fillRect(0, footY, dispW, footH, 0x0842);
    gfx->setTextColor(0xBDF7);
    gfx->setTextDatum(MC_DATUM);
    gfx->drawString("[A] Cibo", dispW / 6, footY + 8);
    gfx->drawString("[B] Pulisci & Saluta", dispW / 2, footY + 8);
    gfx->drawString("[C] Luce", (dispW * 5) / 6, footY + 8);
  } else {
    M5.Display.fillRect(0, 0, dispW, 20, 0x0842);
    M5.Display.drawFastHLine(0, 20, dispW, 0x2969);
    M5.Display.setTextSize(1);
    M5.Display.setTextColor(0x7EBF);
    M5.Display.setTextDatum(ML_DATUM);
    M5.Display.drawString(fullTitle, 6, 10);
    M5.Display.setTextColor(0xFDE6);
    M5.Display.setTextDatum(MC_DATUM);
    M5.Display.drawString(foodStr, dispW / 2 + 25, 10);
    M5.Display.setTextColor(0x6F73);
    M5.Display.setTextDatum(MR_DATUM);
    M5.Display.drawString(cleanStr, dispW - 6, 10);

    M5.Display.fillRect(0, footY, dispW, footH, 0x0842);
    M5.Display.setTextColor(0xBDF7);
    M5.Display.setTextDatum(MC_DATUM);
    M5.Display.drawString("[A] Cibo", dispW / 6, footY + 8);
    M5.Display.drawString("[B] Pulisci & Saluta", dispW / 2, footY + 8);
    M5.Display.drawString("[C] Luce", (dispW * 5) / 6, footY + 8);
  }
}

// ==========================================
// SETUP E LOOP PRINCIPALE
// ==========================================
void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  M5.Display.wakeup();
  // Direzione confermata dall'utente: non modificare
  M5.Display.setRotation(0);
  M5.Display.setBrightness(210);
  dispW = M5.Display.width();
  dispH = M5.Display.height();
  if (dispW <= 0 || dispH <= 0) {
    dispW = TANK_W;
    dispH = TANK_H;
  }
  M5.Display.fillScreen(0x0000);
  M5.Speaker.setVolume(100);

  // Sprite locale compatto per i pesci: riduce il traffico SPI rispetto al ridisegno totale
  fishSprite.setColorDepth(16);
  fishSprite.setPsram(false);
  fishSpriteReady = fishSprite.createSprite(SPRITE_W, SPRITE_H);
  spriteReady = false;
  randomSeed(analogRead(0) + millis());

  loadTankState();
  lastTickMs = millis();
  lastSaveMs = millis();
}

void loop() {
  M5.update();
  unsigned long now = millis();

  if (now - lastTickMs >= 1000) {
    lastTickMs += 1000;
    elapsedSecondsRun++;

    uint16_t today = getActiveDayNumber();
    if (tank.lastFeedDayNum != today) {
      tank.feedsToday = 0;
      tank.lastFeedDayNum = today;
    }

    if (elapsedSecondsRun % 1800 == 0 && tank.cleanliness > 10) {
      tank.cleanliness--;
      markBgDirty();
    }
  }

  if (now - lastSaveMs >= 30000) {
    lastSaveMs = now;
    saveTankState();
  }

  if (M5.BtnA.wasPressed()) {
    uint16_t today = getActiveDayNumber();
    if (tank.lastFeedDayNum != today) {
      tank.feedsToday = 0;
      tank.lastFeedDayNum = today;
    }
    if (tank.feedsToday < 2) {
      tank.feedsToday++;
      for (int i = 0; i < 5; i++) {
        for (int k = 0; k < MAX_FOOD; k++) {
          if (!foods[k].active) {
            foods[k] = { true, (float)random(80, dispW - 80), 30.0f, 0.35f + (random(0, 20) / 100.0f), 2.0f, (float)i };
            break;
          }
        }
      }
      saveTankState();
      M5.Speaker.tone(740, 45);
      delay(50);
      M5.Speaker.tone(980, 60);
    }
  }

  if (M5.BtnB.wasPressed()) {
    tank.cleanliness = 100;
    markBgDirty();
    bettas[0].greetTimer = 2.5f;
    bettas[1].greetTimer = 2.5f;
    if (isDay28Reached()) bettas[2].greetTimer = 2.5f;
    for (int i = 0; i < 4; i++) spawnBubble(bettas[0].x, bettas[0].y - 5, 2.0f);
    saveTankState();
    M5.Speaker.tone(880, 55);
    delay(65);
    M5.Speaker.tone(1175, 80);
  }

  if (M5.BtnC.wasPressed()) {
    tank.timeMode = (tank.timeMode + 1) % 3;
    markBgDirty();
    saveTankState();
    M5.Speaker.tone(660, 40);
  }

  float timeSec = now * 0.001f;

  if (!bgDrawnOnce) {
    renderStaticBackground(timeSec);
    bgDrawnOnce = true;
    for (int i = 0; i < 3; i++) prevFishBox[i].valid = false;
    for (int i = 0; i < MAX_FOOD; i++) prevFoodBox[i].valid = false;
    for (int i = 0; i < MAX_BUBBLES; i++) prevBubbleBox[i].valid = false;
    for (int i = 0; i < MAX_SPORES; i++) prevSporeBox[i].valid = false;
  }

  updateAndDrawDirtyDynamic(timeSec);
  drawHUD();

  delay(20);
}
