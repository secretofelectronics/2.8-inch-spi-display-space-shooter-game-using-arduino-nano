/*
 * =============================================
 *   SPACE SHOOTER — Arduino Nano + ILI9341
 *   PORTRAIT MODE (240 x 320)
 *   + Buzzer sound effects
 * =============================================
 * Wiring:
 *   ILI9341  →  Arduino Nano
 *   VCC      →  3.3V / 5V
 *   GND      →  GND
 *   CS       →  D10
 *   RST      →  D8
 *   DC       →  D9
 *   MOSI     →  D11
 *   SCK      →  D13
 *
 *   Joystick →  Arduino Nano
 *   VCC      →  5V
 *   GND      →  GND
 *   VRx      →  A0
 *   VRy      →  A1
 *   SW       →  D2
 *
 *   Buzzer   →  Arduino Nano
 *   + (pos)  →  D3
 *   - (neg)  →  GND
 *
 * Libraries: Adafruit ILI9341, Adafruit GFX
 * =============================================
 */

#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>

// ── Forward declarations ────────────────────
int16_t joyX();
int16_t joyY();
bool    joyBtn();

// ── Pins ─────────────────────────────────────
#define TFT_CS   10
#define TFT_RST   8
#define TFT_DC    9
#define JOY_X    A0
#define JOY_Y    A1
#define JOY_SW    2
#define BUZZER    3

// ── Display: PORTRAIT 240 x 320 ──────────────
Adafruit_ILI9341 tft = Adafruit_ILI9341(TFT_CS, TFT_DC, TFT_RST);
#define SCREEN_W  240
#define SCREEN_H  320
#define HUD_H      18

// ── Colors ───────────────────────────────────
#define C_BLACK   ILI9341_BLACK
#define C_WHITE   ILI9341_WHITE
#define C_RED     ILI9341_RED
#define C_GREEN   ILI9341_GREEN
#define C_BLUE    ILI9341_BLUE
#define C_CYAN    ILI9341_CYAN
#define C_YELLOW  ILI9341_YELLOW
#define C_ORANGE  0xFD20
#define C_PURPLE  0x780F
#define C_GRAY    0x7BEF
#define C_DIMGRAY 0x2104

// ── Game constants ───────────────────────────
#define MAX_BULLETS     8
#define MAX_ENEMIES    10
#define MAX_STARS      50
#define MAX_EXPLO       6
#define SHIP_W         12
#define SHIP_H         14
#define BULLET_W        2
#define BULLET_H        7
#define ENEMY_W        13
#define ENEMY_H        11
#define SHOOT_COOLDOWN 200
#define ENEMY_SPAWN_MS 1200
#define BULLET_SPEED    9

// ── Structs ───────────────────────────────────
struct Star      { int16_t x, y; uint8_t brightness, speed; };
struct Bullet    { int16_t x, y; bool active; };
struct Enemy     { int16_t x, y; uint8_t type; int8_t dir; uint8_t speedX; bool active; };
struct Explosion { int16_t x, y; uint8_t frame; bool active; };

// ── State ─────────────────────────────────────
enum GameState { STATE_TITLE, STATE_PLAYING, STATE_GAMEOVER };
GameState gameState = STATE_TITLE;

Star      stars[MAX_STARS];
Bullet    bullets[MAX_BULLETS];
Enemy     enemies[MAX_ENEMIES];
Explosion explosions[MAX_EXPLO];

int16_t  shipX, shipY, prevShipX, prevShipY;
uint16_t score;
uint8_t  lives, level;
uint32_t lastShot, lastEnemySpawn, lastEnemyMove, frameCount;
bool     buttonWasPressed;

// ═══════════════════════════════════════════════
//   SOUND — non-blocking tone helpers
// ═══════════════════════════════════════════════
// Short blocking tones for brief effects (< 80ms total)
void beep(uint16_t freq, uint16_t ms) {
  tone(BUZZER, freq, ms);
  delay(ms);
  noTone(BUZZER);
}

void soundShoot() {
  // Sharp laser zap: quick descending chirp
  tone(BUZZER, 1800, 25); delay(25);
  tone(BUZZER, 1200, 20); delay(20);
  noTone(BUZZER);
}

void soundExplosion() {
  // Low rumble + mid crack
  tone(BUZZER, 120, 40); delay(40);
  tone(BUZZER, 200, 30); delay(30);
  tone(BUZZER, 80,  50); delay(50);
  noTone(BUZZER);
}

void soundPlayerDie() {
  // Descending wail
  for (int f = 800; f > 100; f -= 60) {
    tone(BUZZER, f, 18);
    delay(18);
  }
  noTone(BUZZER);
}

void soundLevelUp() {
  // Ascending fanfare
  int notes[] = {523, 659, 784, 1047};
  for (uint8_t i = 0; i < 4; i++) {
    tone(BUZZER, notes[i], 80);
    delay(90);
  }
  noTone(BUZZER);
}

void soundGameOver() {
  // Sad descending melody
  int notes[] = {440, 392, 349, 294, 262};
  for (uint8_t i = 0; i < 5; i++) {
    tone(BUZZER, notes[i], 180);
    delay(200);
  }
  noTone(BUZZER);
}

void soundStart() {
  // Energetic startup sweep
  int notes[] = {262, 330, 392, 523, 659, 784, 1047};
  for (uint8_t i = 0; i < 7; i++) {
    tone(BUZZER, notes[i], 55);
    delay(60);
  }
  noTone(BUZZER);
}

// ═══════════════════════════════════════════════
//   JOYSTICK
// ═══════════════════════════════════════════════
int16_t joyX()  { return analogRead(JOY_X); }
int16_t joyY()  { return analogRead(JOY_Y); }
bool    joyBtn(){ return digitalRead(JOY_SW) == LOW; }

// ═══════════════════════════════════════════════
//   STARS
// ═══════════════════════════════════════════════
void initStars() {
  for (uint8_t i = 0; i < MAX_STARS; i++) {
    stars[i].x = random(0, SCREEN_W);
    stars[i].y = random(HUD_H, SCREEN_H);
    stars[i].brightness = random(1, 4);
    stars[i].speed = random(1, 4);
  }
}

void drawStarPx(int16_t x, int16_t y, uint8_t b, uint16_t col) {
  tft.drawPixel(x, y, col);
  if (b >= 2) tft.drawPixel(x + 1, y, col);
  if (b == 3) { tft.drawPixel(x, y + 1, col); tft.drawPixel(x + 1, y + 1, col); }
}

void scrollStars() {
  for (uint8_t i = 0; i < MAX_STARS; i++) {
    drawStarPx(stars[i].x, stars[i].y, stars[i].brightness, C_BLACK);
    stars[i].y += stars[i].speed;
    if (stars[i].y >= SCREEN_H) {
      stars[i].y = HUD_H + 1;
      stars[i].x = random(0, SCREEN_W - 2);
      stars[i].brightness = random(1, 4);
      stars[i].speed = random(1, 4);
    }
    uint16_t sc = (stars[i].brightness == 3) ? C_WHITE :
                  (stars[i].brightness == 2) ? C_GRAY  : C_DIMGRAY;
    drawStarPx(stars[i].x, stars[i].y, stars[i].brightness, sc);
  }
}

// ═══════════════════════════════════════════════
//   SPRITES
// ═══════════════════════════════════════════════
void drawShip(int16_t x, int16_t y) {
  tft.fillTriangle(x, y - SHIP_H/2,
                   x - SHIP_W, y + SHIP_H/2,
                   x + SHIP_W, y + SHIP_H/2, C_GREEN);
  tft.fillTriangle(x, y - SHIP_H/2 + 3, x - 3, y + 2, x + 3, y + 2, C_CYAN);
  tft.fillTriangle(x - SHIP_W,   y + SHIP_H/2,
                   x - SHIP_W-5, y + SHIP_H/2 - 2,
                   x - SHIP_W/2, y + 1, 0x03EF);
  tft.fillTriangle(x + SHIP_W,   y + SHIP_H/2,
                   x + SHIP_W+5, y + SHIP_H/2 - 2,
                   x + SHIP_W/2, y + 1, 0x03EF);
  tft.fillCircle(x, y + SHIP_H/2 + 1, 3, C_ORANGE);
  tft.fillCircle(x, y + SHIP_H/2 + 1, 2, C_YELLOW);
}

void eraseShip(int16_t x, int16_t y) {
  tft.fillRect(x - SHIP_W - 6, y - SHIP_H/2 - 1,
               (SHIP_W + 6) * 2, SHIP_H + 8, C_BLACK);
}

void drawEnemy(int16_t x, int16_t y, uint8_t type) {
  uint16_t c = (type == 0) ? C_CYAN : (type == 1) ? C_ORANGE : C_PURPLE;
  if (type == 0) {
    tft.fillTriangle(x, y-ENEMY_H/2, x-ENEMY_W/2, y, x+ENEMY_W/2, y, c);
    tft.fillTriangle(x-ENEMY_W/2, y, x+ENEMY_W/2, y, x, y+ENEMY_H/2, c);
    tft.fillCircle(x, y, 2, C_WHITE);
  } else if (type == 1) {
    tft.fillRect(x-ENEMY_W/2, y-ENEMY_H/2, ENEMY_W, ENEMY_H, c);
    tft.fillTriangle(x-ENEMY_W/2, y+ENEMY_H/2, x-ENEMY_W/2-4, y+ENEMY_H/2+4, x-ENEMY_W/2, y, c);
    tft.fillTriangle(x+ENEMY_W/2, y+ENEMY_H/2, x+ENEMY_W/2+4, y+ENEMY_H/2+4, x+ENEMY_W/2, y, c);
    tft.fillCircle(x, y, 2, C_RED);
  } else {
    tft.fillEllipse(x, y, ENEMY_W, ENEMY_H/2, c);
    tft.fillRect(x-3, y-ENEMY_H/2, 6, ENEMY_H/2+1, C_GRAY);
    tft.fillCircle(x, y, 2, C_YELLOW);
  }
}

void eraseEnemy(int16_t x, int16_t y) {
  tft.fillRect(x-ENEMY_W-5, y-ENEMY_H/2-1, (ENEMY_W+5)*2, ENEMY_H+6, C_BLACK);
}

void drawBullet(int16_t x, int16_t y) {
  tft.fillRect(x-1, y, BULLET_W+1, BULLET_H, C_YELLOW);
  tft.drawPixel(x, y-1, C_WHITE);
}

void eraseBullet(int16_t x, int16_t y) {
  tft.fillRect(x-1, y-1, BULLET_W+2, BULLET_H+2, C_BLACK);
}

void drawExplosion(Explosion &e) {
  static const uint16_t cols[]  = {C_WHITE, C_YELLOW, C_ORANGE, C_RED, C_PURPLE, C_BLACK};
  static const uint8_t  radii[] = {3, 6, 8, 9, 7, 5};
  if (e.frame >= 6) return;
  tft.fillCircle(e.x, e.y, radii[e.frame], cols[e.frame]);
  if (e.frame > 0) tft.fillCircle(e.x, e.y, radii[e.frame]-3, cols[e.frame-1]);
}

// ═══════════════════════════════════════════════
//   HUD
// ═══════════════════════════════════════════════
void drawHUD() {
  tft.fillRect(0, 0, SCREEN_W, HUD_H, C_BLACK);
  tft.drawFastHLine(0, HUD_H-1, SCREEN_W, C_CYAN);
  tft.setTextSize(1);
  tft.setTextColor(C_YELLOW); tft.setCursor(2, 5);
  tft.print("SC:"); tft.print(score);
  tft.setTextColor(C_GREEN); tft.setCursor(SCREEN_W/2-14, 5);
  tft.print("LV:"); tft.print(level);
  for (uint8_t i = 0; i < lives && i < 5; i++) {
    int16_t lx = SCREEN_W - 8 - i * 11;
    tft.fillTriangle(lx, 4, lx-4, HUD_H-4, lx+4, HUD_H-4, C_CYAN);
  }
}

uint8_t prevLevel = 1;
void updateScore(uint16_t pts) {
  score += pts;
  uint8_t newLevel = score / 500 + 1;
  if (newLevel != level) {
    level = newLevel;
    soundLevelUp();
  }
  drawHUD();
}

// ═══════════════════════════════════════════════
//   HELPERS
// ═══════════════════════════════════════════════
bool rectsOverlap(int16_t ax,int16_t ay,int16_t aw,int16_t ah,
                  int16_t bx,int16_t by,int16_t bw,int16_t bh) {
  return !(ax+aw<bx || bx+bw<ax || ay+ah<by || by+bh<ay);
}

void spawnExplosion(int16_t x, int16_t y) {
  for (uint8_t i = 0; i < MAX_EXPLO; i++)
    if (!explosions[i].active) { explosions[i]={x,y,0,true}; return; }
}

void spawnEnemy() {
  for (uint8_t i = 0; i < MAX_ENEMIES; i++) {
    if (!enemies[i].active) {
      enemies[i].x = random(ENEMY_W+5, SCREEN_W-ENEMY_W-5);
      enemies[i].y = HUD_H + ENEMY_H;
      enemies[i].type = random(0, 3);
      enemies[i].dir = (random(0,2)==0) ? 1 : -1;
      enemies[i].speedX = (enemies[i].type==1) ? random(1,3) : 0;
      enemies[i].active = true;
      drawEnemy(enemies[i].x, enemies[i].y, enemies[i].type);
      return;
    }
  }
}

void fireBullet() {
  uint32_t now = millis();
  if (now - lastShot < SHOOT_COOLDOWN) return;
  for (uint8_t i = 0; i < MAX_BULLETS; i++) {
    if (!bullets[i].active) {
      bullets[i] = {shipX, (int16_t)(shipY - SHIP_H/2 - 2), true};
      lastShot = now;
      drawBullet(bullets[i].x, bullets[i].y);
      soundShoot();
      return;
    }
  }
}

void playerDied() {
  soundPlayerDie();
  spawnExplosion(shipX, shipY);
  lives--;
  drawHUD();
  delay(700);
  if (lives == 0) { gameState = STATE_GAMEOVER; return; }
  shipX = SCREEN_W/2; shipY = SCREEN_H-40;
  prevShipX = shipX; prevShipY = shipY;
  drawShip(shipX, shipY);
}

void initGame() {
  score=0; lives=3; level=1; prevLevel=1;
  shipX=SCREEN_W/2; shipY=SCREEN_H-40;
  prevShipX=shipX; prevShipY=shipY;
  lastShot=0; lastEnemySpawn=0; lastEnemyMove=0;
  frameCount=0; buttonWasPressed=false;
  for (uint8_t i=0;i<MAX_BULLETS; i++) bullets[i].active=false;
  for (uint8_t i=0;i<MAX_ENEMIES; i++) enemies[i].active=false;
  for (uint8_t i=0;i<MAX_EXPLO;   i++) explosions[i].active=false;
  tft.fillScreen(C_BLACK);
  initStars();
  drawHUD();
  drawShip(shipX, shipY);
  soundStart();
}

// ═══════════════════════════════════════════════
//   TITLE SCREEN  — centered ship + title only
// ═══════════════════════════════════════════════
void drawTitleScreen() {
  tft.fillScreen(C_BLACK);
  initStars();
  // Animate stars a little
  for (uint8_t f = 0; f < 20; f++) scrollStars();

  // ── "SPACE" centered at y=110 ──
  // textSize(3) = 6px*3=18px high, 5px*3+1=16px per char wide (Adafruit default 6px wide per char)
  // "SPACE" = 5 chars * 18px = 90px wide
  // Center: x = (240 - 90) / 2 = 75
  tft.setTextSize(3);
  tft.setTextColor(C_CYAN);
  tft.setCursor(75, 105);
  tft.print("SPACE");

  // ── "SHOOTER" = 7 chars * 18 = 126px wide, x = (240-126)/2 = 57 ──
  tft.setCursor(57, 135);
  tft.print("SHOOTER");

  // ── Ship centered horizontally, centered vertically in remaining space ──
  // Remaining space below text (135+24=159) to bottom (320): center = (159+320)/2 = 239
  drawShip(SCREEN_W / 2, 235);

  // ── Blink hint at bottom ──
  tft.setTextSize(1);
  tft.setTextColor(C_YELLOW);
  // "PRESS BUTTON" = 12 chars * 6px = 72px, center x = (240-72)/2 = 84
  tft.setCursor(84, 295);
  tft.print("PRESS BUTTON");
}

// ═══════════════════════════════════════════════
//   GAME OVER  — fully centered
// ═══════════════════════════════════════════════
void drawGameOverScreen() {
  tft.fillScreen(C_BLACK);

  // ── "GAME OVER" at size 3 ──
  // "GAME" = 4*18=72px, x=(240-72)/2=84, y center block ~ 90
  tft.setTextSize(3);
  tft.setTextColor(C_RED);
  tft.setCursor(84, 88);
  tft.print("GAME");
  tft.setCursor(60, 118);   // "OVER" 4*18=72, x=84
  tft.setTextColor(C_ORANGE);
  tft.print("OVER");

  // ── Score at size 2 (12px per char) ──
  // Compute score string width to center it
  char scoreBuf[16];
  sprintf(scoreBuf, "SCORE:%u", score);
  uint8_t scoreLen = strlen(scoreBuf);
  // size 2: char width = 12px
  int16_t scoreX = (SCREEN_W - scoreLen * 12) / 2;
  tft.setTextSize(2);
  tft.setTextColor(C_YELLOW);
  tft.setCursor(scoreX, 165);
  tft.print(scoreBuf);

  // ── Rank ──
  const char* rank;
  uint16_t rankCol;
  if      (score > 2000) { rank="ACE PILOT";  rankCol=C_CYAN;   }
  else if (score > 1000) { rank="COMMANDER";  rankCol=C_GREEN;  }
  else if (score > 500)  { rank="PILOT";      rankCol=C_YELLOW; }
  else                   { rank="CADET";      rankCol=C_GRAY;   }
  uint8_t rankLen = strlen(rank);
  // size 2 = 12px per char
  int16_t rankX = (SCREEN_W - rankLen * 12) / 2;
  tft.setTextSize(2);
  tft.setTextColor(rankCol);
  tft.setCursor(rankX, 200);
  tft.print(rank);

  // ── "PRESS BUTTON TO RETRY" size 1 (6px/char) ──
  // 21 chars * 6 = 126px, x=(240-126)/2=57
  tft.setTextSize(1);
  tft.setTextColor(C_WHITE);
  tft.setCursor(57, 260);
  tft.print("PRESS BUTTON TO RETRY");
}

// ═══════════════════════════════════════════════
//   MAIN UPDATE
// ═══════════════════════════════════════════════
void updateGame() {
  frameCount++;
  uint32_t now = millis();

  // Joystick
  int16_t jx = joyX() - 512;
  int16_t jy = joyY() - 512;
  const int16_t DEAD = 80;
  int8_t dx=0, dy=0;
  if (jx >  DEAD) dx =  map(jx,  DEAD, 511, 1, 8);
  if (jx < -DEAD) dx = -map(-jx, DEAD, 511, 1, 8);
  if (jy >  DEAD) dy =  map(jy,  DEAD, 511, 1, 4);
  if (jy < -DEAD) dy = -map(-jy, DEAD, 511, 1, 4);

  prevShipX=shipX; prevShipY=shipY;
  shipX = constrain(shipX+dx, SHIP_W+6, SCREEN_W-SHIP_W-6);
  shipY = constrain(shipY+dy, HUD_H+SHIP_H, SCREEN_H-SHIP_H/2-2);

  bool btn = joyBtn();
  if (btn && !buttonWasPressed) fireBullet();
  buttonWasPressed = btn;

  // Spawn enemies
  uint32_t interval = max(400UL, (uint32_t)(ENEMY_SPAWN_MS - level*80UL));
  if (now - lastEnemySpawn > interval) { spawnEnemy(); lastEnemySpawn = now; }

  // Bullets
  for (uint8_t i = 0; i < MAX_BULLETS; i++) {
    if (!bullets[i].active) continue;
    eraseBullet(bullets[i].x, bullets[i].y);
    bullets[i].y -= BULLET_SPEED;
    if (bullets[i].y < HUD_H+2) { bullets[i].active=false; continue; }
    bool hit=false;
    for (uint8_t j = 0; j < MAX_ENEMIES; j++) {
      if (!enemies[j].active) continue;
      if (rectsOverlap(bullets[i].x-1, bullets[i].y, BULLET_W+2, BULLET_H,
                       enemies[j].x-ENEMY_W/2, enemies[j].y-ENEMY_H/2, ENEMY_W, ENEMY_H)) {
        eraseEnemy(enemies[j].x, enemies[j].y);
        spawnExplosion(enemies[j].x, enemies[j].y);
        soundExplosion();
        updateScore(enemies[j].type==0?10:enemies[j].type==1?20:30);
        enemies[j].active=false; bullets[i].active=false; hit=true; break;
      }
    }
    if (!hit && bullets[i].active) drawBullet(bullets[i].x, bullets[i].y);
  }

  // Enemies
  if (now - lastEnemyMove > 55) {
    lastEnemyMove = now;
    uint8_t spd = 1 + level/3;
    for (uint8_t i = 0; i < MAX_ENEMIES; i++) {
      if (!enemies[i].active) continue;
      eraseEnemy(enemies[i].x, enemies[i].y);
      enemies[i].y += spd;
      if (enemies[i].type==1) {
        enemies[i].x += enemies[i].dir * enemies[i].speedX;
        if (enemies[i].x<=ENEMY_W+5 || enemies[i].x>=SCREEN_W-ENEMY_W-5)
          enemies[i].dir *= -1;
      }
      if (enemies[i].y > SCREEN_H+ENEMY_H) {
        enemies[i].active=false;
        if (lives>1) { lives--; drawHUD(); }
        else { lives=0; gameState=STATE_GAMEOVER; drawHUD(); return; }
        continue;
      }
      if (rectsOverlap(enemies[i].x-ENEMY_W/2, enemies[i].y-ENEMY_H/2, ENEMY_W, ENEMY_H,
                       shipX-SHIP_W, shipY-SHIP_H/2, SHIP_W*2, SHIP_H)) {
        eraseEnemy(enemies[i].x, enemies[i].y);
        enemies[i].active=false;
        playerDied();
        if (gameState==STATE_GAMEOVER) return;
        continue;
      }
      drawEnemy(enemies[i].x, enemies[i].y, enemies[i].type);
    }
  }

  // Explosions
  for (uint8_t i = 0; i < MAX_EXPLO; i++) {
    if (!explosions[i].active) continue;
    drawExplosion(explosions[i]);
    explosions[i].frame++;
    if (explosions[i].frame>=6) {
      tft.fillCircle(explosions[i].x, explosions[i].y, 10, C_BLACK);
      explosions[i].active=false;
    }
  }

  if (frameCount%2==0) scrollStars();
  if (shipX!=prevShipX || shipY!=prevShipY) eraseShip(prevShipX, prevShipY);
  drawShip(shipX, shipY);
}

// ═══════════════════════════════════════════════
//   TITLE BLINK
// ═══════════════════════════════════════════════
bool blinkState = true;
uint32_t lastBlink = 0;

void updateTitleBlink() {
  uint32_t now = millis();
  if (now - lastBlink > 500) {
    lastBlink = now;
    blinkState = !blinkState;
    tft.setTextSize(1);
    tft.setCursor(84, 295);
    tft.setTextColor(blinkState ? C_YELLOW : C_BLACK);
    tft.print("PRESS BUTTON");
    // Also gently animate engine glow on title ship
    tft.fillCircle(SCREEN_W/2, 235 + SHIP_H/2 + 1, 3,
                   blinkState ? C_ORANGE : 0x3200);
    tft.fillCircle(SCREEN_W/2, 235 + SHIP_H/2 + 1, 2,
                   blinkState ? C_YELLOW : C_ORANGE);
  }
}

// ═══════════════════════════════════════════════
//   SETUP & LOOP
// ═══════════════════════════════════════════════
void setup() {
  pinMode(JOY_SW, INPUT_PULLUP);
  pinMode(BUZZER, OUTPUT);
  randomSeed(analogRead(A2) + analogRead(A3) + millis());
  tft.begin();
  tft.setRotation(0);   // Portrait: 240 wide x 320 tall
  tft.fillScreen(C_BLACK);
  drawTitleScreen();
  // Title startup jingle
  int titleNotes[] = {523, 784, 1047, 784, 1047};
  for (uint8_t i=0; i<5; i++) { tone(BUZZER, titleNotes[i], 100); delay(120); }
  noTone(BUZZER);
  gameState = STATE_TITLE;
}

void loop() {
  switch (gameState) {

    case STATE_TITLE:
      if (frameCount%3==0) scrollStars();
      frameCount++;
      updateTitleBlink();
      if (joyBtn()) {
        delay(200);
        initGame();
        gameState = STATE_PLAYING;
      }
      delay(16);
      break;

    case STATE_PLAYING:
      updateGame();
      delay(14);
      break;

    case STATE_GAMEOVER:
      soundGameOver();
      drawGameOverScreen();
      delay(600);
      while (!joyBtn()) delay(50);
      delay(200);
      initGame();
      gameState = STATE_PLAYING;
      break;
  }
}
