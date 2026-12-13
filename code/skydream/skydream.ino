/*
  SKYDREAMS pour console Arduino UNO
  Course sans fin dans le ciel, inspirée de "Skydreams" (Frank Force, JS1024 2026).
  Réécriture complète en C++ pour UNO + OLED SSD1306 128x64.

  Commandes : joystick gauche/droite = diriger
              bouton FEU (ou clic du joystick, ou joystick vers le haut) = sauter
  Servo     : monte avec la vitesse (jauge "cortisol"), au max quand tu tombes
  Buzzer    : rebonds, saut, chute
*/
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Servo.h>
#include <EEPROM.h>

// ---------- Brochage (schéma "Console Doom Arduino — circuit sur batterie") ----------
const uint8_t PIN_JOY_X   = A1;  // HORZ / VRx
const uint8_t PIN_JOY_Y   = A0;  // VERT / VRy
const uint8_t PIN_JOY_BTN = A2;  // SEL / SW (clic du joystick)
const uint8_t PIN_FEU     = 5;   // bouton FEU
const uint8_t PIN_BUZZER  = 3;
const uint8_t PIN_SERVO   = 10;

// Si la balle part du mauvais côté, ou si "haut" ne fait pas sauter, inverse ici
const bool INVERSER_X = true;
const bool INVERSER_Y = false;
const bool SON = true;

// Angles du servo (à adapter à ton étiquette LOW / NORMAL / HIGH)
const uint8_t SERVO_MIN = 10;
const uint8_t SERVO_MAX = 170;

// ---------- Monde ----------
// 1 dalle = 256 unités. Piste de 7 voies (-3..3).
#define T          256
#define NB_RANGS   32     // rangées gardées en mémoire (tampon circulaire, puissance de 2)
#define MASQUE     (NB_RANGS - 1)
#define VUE        15     // rangées dessinées devant la caméra
#define HORIZON    14     // ligne d'horizon (pixels)
#define FOCALE     64
#define CAM_RECUL  (3 * T)
#define CAM_HAUT   380
#define PROCHE     96     // plan de coupe avant
#define RAYON      70     // rayon de la balle
#define GRAVITE    5
#define SAUT       52
#define PILIER_H   200
#define V_DEPART   28
#define V_MAX      58
#define ADR_RECORD 100    // adresse EEPROM du record
#define AFFICHER_FPS 1    // 1 = images par seconde en haut à droite, 0 = caché

// Vitesse du bus I2C pendant l'envoi de l'image. 800 kHz double presque les FPS.
// Si l'écran de la vraie console affiche des parasites, remets 400000.
#define I2C_VITESSE 800000L
Adafruit_SSD1306 ecran(128, 64, &Wire, -1, I2C_VITESSE, I2C_VITESSE);
Servo servo;

uint8_t sol[NB_RANGS];     // bit (voie+3) = dalle présente
uint8_t pilier[NB_RANGS];  // bit (voie+3) = pilier sur la dalle
int32_t rangGenere;
uint8_t trouSuite;

int32_t bx, by, bz;        // balle : x latéral, hauteur du bas, z avance
int16_t vy, vitesse;
int32_t camX;
bool enJeu = false;
uint16_t record, dernierScore;
bool aJoue = false;
uint8_t angleServo = 255;

uint8_t etX[12], etY[12];  // étoiles
uint8_t fps = 0;

// ---------- Sons ----------
void bip(uint16_t f, uint16_t d) {
  if (SON) tone(PIN_BUZZER, f, d);
}

// ---------- Entrées ----------
int lireX() {
  int v = analogRead(PIN_JOY_X) - 512;
  return INVERSER_X ? -v : v;
}
int lireY() {
  int v = analogRead(PIN_JOY_Y) - 512;
  return INVERSER_Y ? -v : v;
}
bool lireSaut() {
  return !digitalRead(PIN_FEU) || !digitalRead(PIN_JOY_BTN) || lireY() > 300;
}

// ---------- Servo ----------
void majServo(uint8_t a) {
  if (angleServo == 255 || abs((int)a - (int)angleServo) >= 3) {
    angleServo = a;
    servo.write(a);
  }
}

// ---------- Piste ----------
void genererRang() {
  int32_t k = rangGenere++;
  uint8_t i = k & MASQUE;
  uint8_t s = 0x7F, p = 0;
  if (k > 12) {
    uint8_t d = min(k / 40, (int32_t)20);     // difficulté 0..20
    bool apresTrou = trouSuite > 0;
    if (!apresTrou || trouSuite < 2) {
      if (random(100) < 6 + d && !(k < 20)) { s = 0; trouSuite++; }
    }
    if (s) {
      trouSuite = 0;
      for (uint8_t l = 0; l < 7; l++) {
        if (random(100) < 8 + d * 2) s &= ~(1 << l);
        else if (!apresTrou && random(100) < 3 + d) p |= (1 << l);
      }
      // toujours au moins 2 voies praticables
      if (__builtin_popcount(s & ~p) < 2) { s |= 0x1C; p &= ~0x1C; }
    }
  }
  sol[i] = s;
  pilier[i] = p & s;
}

int8_t voieDe(int32_t x) {
  return (int8_t)((x + T / 2 + 8 * T) / T - 8);
}

bool dansTampon(int32_t k) {
  return k >= 0 && k < rangGenere && k >= rangGenere - NB_RANGS;
}

bool dalleSolide(int32_t x, int32_t z) {
  int32_t k = z / T;
  int8_t v = voieDe(x);
  if (v < -3 || v > 3 || !dansTampon(k)) return false;
  return sol[k & MASQUE] & (1 << (v + 3));
}

bool pilierIci(int32_t x, int32_t z) {
  int32_t k = z / T;
  int8_t v = voieDe(x);
  if (v < -3 || v > 3 || !dansTampon(k)) return false;
  return pilier[k & MASQUE] & (1 << (v + 3));
}

// ---------- Projection 3D -> écran (pour les piliers et la balle) ----------
bool proj(int32_t x, int32_t y, int32_t z, int16_t &sx, int16_t &sy) {
  int32_t dz = z - (bz - CAM_RECUL);
  if (dz < PROCHE) return false;
  sx = 64 + (x - camX) * FOCALE / dz;
  sy = HORIZON + (CAM_HAUT - y) * FOCALE / dz;
  return true;
}

// ---------- Sol dessiné ligne par ligne ----------
// La caméra est toujours à la même hauteur : la distance de chaque ligne de
// l'écran est fixe. On la calcule une seule fois au démarrage (tables), ce qui
// supprime presque toutes les divisions pendant le jeu.
#define Y0 (HORIZON + 1)
#define VIDE (-128)
#define NB_LIGNES (64 - Y0)
#define ECH_K (65536L / CAM_HAUT)   // facteur d'échelle d'une ligne = (y - HORIZON) * ECH_K / 65536
uint16_t distLigne[NB_LIGNES];  // distance au sol vue par chaque ligne de l'écran
int8_t rangLigne[NB_LIGNES];    // rangée vue par chaque ligne (relative à la balle)
#define DIST(y) distLigne[(y) - Y0]
#define RANG(y) rangLigne[(y) - Y0]

void preparerTables() {
  for (uint8_t y = Y0; y < 64; y++) {
    DIST(y) = (int32_t)CAM_HAUT * FOCALE / (y - HORIZON);
  }
}

inline void ligneH(uint8_t *page, uint8_t m, int16_t a, int16_t b, bool blanc) {
  uint8_t *p = page + a, *f = page + b;
  if (blanc) { while (p <= f) *p++ |= m; }
  else { uint8_t nm = ~m; while (p <= f) *p++ &= nm; }
}

void calculerRangsSol() {
  int32_t camZ = bz - CAM_RECUL;
  int32_t kb = bz >> 8;
  for (uint8_t y = Y0; y < 64; y++) {
    int32_t zw = camZ + DIST(y);
    int32_t k = zw >> 8;
    if ((zw & 255) >= T - 24 || !dansTampon(k) || !sol[k & MASQUE] || k - kb > 120)
      RANG(y) = VIDE;                       // joint entre rangées, trou ou trop loin
    else
      RANG(y) = k - kb;
  }
}

void dessinerSol(uint8_t yDeb, uint8_t yFin) {
  uint8_t *buf = ecran.getBuffer();
  int32_t kb = bz >> 8;
  for (uint8_t y = yDeb; y <= yFin; y++) {
    int8_t r = RANG(y);
    if (r == VIDE) continue;
    uint8_t s = sol[(kb + r) & MASQUE];
    uint8_t *page = buf + (y >> 3) * 128;
    uint8_t m = 1 << (y & 7);
    uint16_t ech = (y - HORIZON) * ECH_K;
    // position écran (x 65536) du bord gauche de la voie -3, puis on avance d'une dalle à la fois
    int32_t pos = (int32_t)(int16_t)(-3 * T - T / 2 + 12 - camX) * ech + (64L << 16);
    int32_t pas = (int32_t)T * ech;
    int32_t larg = (int32_t)(T - 24) * ech;
    for (int8_t v = -3; v <= 3; v++, pos += pas) {
      if (!(s & (1 << (v + 3)))) continue;
      int16_t a = pos >> 16;
      int16_t b = (pos + larg) >> 16;
      if (b < 0 || a > 127) continue;
      if (a < 0) a = 0;
      if (b > 127) b = 127;
      ligneH(page, m, a, b, true);                // toutes les dalles en blanc plein
    }
  }
}

void dessinerPiliers(bool loin) {
  int32_t kc = (bz - CAM_RECUL) >> 8;
  for (int32_t k = rangGenere - 1; k >= kc; k--) {
    if (!dansTampon(k)) continue;
    uint8_t i = k & MASQUE;
    if (!pilier[i]) continue;
    int32_t zm = k * T + T / 2;
    if ((zm >= bz) != loin) continue;
    for (int8_t v = -3; v <= 3; v++) {
      if (!(pilier[i] & (1 << (v + 3)))) continue;
      int16_t px0, py0, px1, py1;
      if (!proj((int32_t)v * T - T / 2 + 40, 0, zm, px0, py0)) continue;
      proj((int32_t)v * T + T / 2 - 40, PILIER_H, zm, px1, py1);
      int16_t w = px1 - px0 + 1, h = py0 - py1 + 1;
      ecran.fillRect(px0, py1, w, h, SSD1306_BLACK);
      ecran.drawRect(px0, py1, w, h, SSD1306_WHITE);
      if (w > 6) ecran.drawFastHLine(px0 + 2, py1 + 2, w - 4, SSD1306_WHITE);
    }
  }
}

void dessinerBalle() {
  int32_t dz = CAM_RECUL;  // la balle est toujours à la même distance de la caméra
  int16_t r = RAYON * FOCALE / dz;
  int16_t sx, sy;

  // ombre sur la dalle
  if (by >= 0 && dalleSolide(bx, bz)) {
    proj(bx, 0, bz, sx, sy);
    ecran.fillRect(sx - r, sy - 1, 2 * r + 1, 3, SSD1306_BLACK);
    ecran.drawFastHLine(sx - r + 1, sy + 1, 2 * r - 1, SSD1306_WHITE);
  }

  proj(bx, by + RAYON, bz, sx, sy);
  ecran.fillCircle(sx, sy, r, SSD1306_BLACK);
  ecran.drawCircle(sx, sy, r, SSD1306_WHITE);
  ecran.fillCircle(sx - r / 3, sy - r / 3, max(1, r / 3), SSD1306_WHITE);  // reflet
}

// ---------- Chiffres et envoi à l'écran, en direct (rapide) ----------
// Police 5x7 : un octet par colonne, exactement le format de la mémoire de l'écran.
const uint8_t CHIFFRES[10][5] PROGMEM = {
  {0x3E, 0x51, 0x49, 0x45, 0x3E}, {0x00, 0x42, 0x7F, 0x40, 0x00},
  {0x72, 0x49, 0x49, 0x49, 0x46}, {0x21, 0x41, 0x49, 0x4D, 0x33},
  {0x18, 0x14, 0x12, 0x7F, 0x10}, {0x27, 0x45, 0x45, 0x45, 0x39},
  {0x3C, 0x4A, 0x49, 0x49, 0x31}, {0x41, 0x21, 0x11, 0x09, 0x07},
  {0x36, 0x49, 0x49, 0x49, 0x36}, {0x46, 0x49, 0x49, 0x29, 0x1E}
};

// Écrit un nombre en haut de l'écran (ligne 0 à 7). x = colonne du premier chiffre.
void afficherNombre(uint8_t x, uint16_t n) {
  char t[6];
  uint8_t nb = 0;
  do { t[nb++] = n % 10; n /= 10; } while (n);
  uint8_t *p = ecran.getBuffer() + x;
  while (nb--) {
    if (p > ecran.getBuffer() + 122) break;
    for (uint8_t c = 0; c < 5; c++) *p++ = pgm_read_byte(&CHIFFRES[(uint8_t)t[nb]][c]);
    *p++ = 0;
  }
}

// Envoi de l'image par le bus I2C, sans passer par la bibliothèque Wire :
// une seule transmission de 1024 octets au lieu de 33 petites.
inline void twiAttendre() { while (!(TWCR & _BV(TWINT))) {} }
inline void twiOctet(uint8_t o) { TWDR = o; TWCR = _BV(TWINT) | _BV(TWEN); twiAttendre(); }
inline void twiDebut() {
  TWCR = _BV(TWINT) | _BV(TWSTA) | _BV(TWEN); twiAttendre();
  twiOctet(0x3C << 1);
}
inline void twiFin() {
  TWCR = _BV(TWINT) | _BV(TWSTO) | _BV(TWEN);
  while (TWCR & _BV(TWSTO)) {}
}

void envoyerEcran() {
  uint8_t ancien = TWCR;
  twiDebut();                       // commandes : toute la mémoire, pages 0-7, colonnes 0-127
  twiOctet(0x00);
  twiOctet(0x22); twiOctet(0); twiOctet(7);
  twiOctet(0x21); twiOctet(0); twiOctet(127);
  twiFin();
  twiDebut();                       // données
  twiOctet(0x40);
  uint8_t *p = ecran.getBuffer(), *f = p + 1024;
  while (p < f) twiOctet(*p++);
  twiFin();
  TWCR = ancien;                    // rend le bus à la bibliothèque Wire
}

void dessinerEtoiles() {
  for (uint8_t i = 0; i < 12; i++)
    ecran.drawPixel((etX[i] - (camX >> 5)) & 127, etY[i], SSD1306_WHITE);
}

// ---------- Partie ----------
void nouvellePartie() {
  bx = 0; by = 0; vy = 0; bz = 4 * T;
  camX = 0;
  vitesse = V_DEPART;
  rangGenere = 0;
  trouSuite = 0;
  while (rangGenere <= bz / T + VUE + 2) genererRang();
  enJeu = true;
  bip(1200, 60);
}

void finPartie() {
  majServo(SERVO_MAX);
  for (int f = 900; f > 120; f -= 30) {
    if (SON) tone(PIN_BUZZER, f);
    delay(12);
  }
  noTone(PIN_BUZZER);
  dernierScore = bz / T - 4;
  aJoue = true;
  if (dernierScore > record) {
    record = dernierScore;
    EEPROM.put(ADR_RECORD, record);
  }
  enJeu = false;
  delay(400);
}

void miseAJour() {
  int jx = lireX();
  if (abs(jx) < 60) jx = 0;
  bool tombe = by < 0;

  if (!tombe) bx += (int32_t)jx * 22 / 512;
  bx = constrain(bx, -6L * T, 6L * T);

  bz += vitesse;
  vitesse = min(V_DEPART + (int16_t)((bz / T) / 25), V_MAX);
  camX += (bx * 3 / 4 - camX) / 4;

  while (rangGenere <= bz / T + VUE + 2) genererRang();

  // physique verticale
  bool solide = dalleSolide(bx, bz);
  int32_t ancien = by;
  vy -= GRAVITE;
  by += vy;
  if (by <= 0 && ancien >= 0 && solide) {
    by = 0;
    if (vy < -18) { vy = -vy / 2; bip(880, 15); }   // rebond
    else vy = 0;
  }

  // saut (autorisé au sol ou à la fin d'un petit rebond)
  if (lireSaut() && solide && by >= 0 && by < 60 && vy <= 0) {
    vy = SAUT;
    bip(600, 30);
  }

  // collision avec un pilier
  int32_t posDansDalle = bz % T;
  if (by < PILIER_H && posDansDalle > 64 && posDansDalle < 192 && pilierIci(bx, bz)) {
    bip(150, 200);
    finPartie();
    return;
  }

  // chute
  if (by < -900) { finPartie(); return; }

  majServo(by < 0 ? SERVO_MAX : map(vitesse, V_DEPART, V_MAX, SERVO_MIN, SERVO_MAX));
}

void dessinerJeu() {
  ecran.clearDisplay();
  dessinerEtoiles();

  // ligne de l'écran où se trouve la balle : au-dessus = plus loin, en dessous = plus près
  uint8_t ySep = Y0;
  while (ySep < 63 && DIST(ySep + 1) >= CAM_RECUL) ySep++;

  calculerRangsSol();
  dessinerSol(Y0, ySep);         // sol plus loin que la balle
  dessinerPiliers(true);
  dessinerBalle();
  dessinerSol(ySep + 1, 63);     // sol plus proche (cache la balle quand elle tombe)
  dessinerPiliers(false);

  afficherNombre(0, bz / T - 4);
#if AFFICHER_FPS
  afficherNombre(116, fps);
#endif
  envoyerEcran();
}

void ecranTitre() {
  static bool relache = false;
  ecran.clearDisplay();
  dessinerEtoiles();
  ecran.setTextColor(SSD1306_WHITE);
  ecran.setTextSize(2);
  ecran.setCursor(10, 8);
  ecran.print(F("SKYDREAMS"));
  ecran.setTextSize(1);
  if (aJoue) {
    ecran.setCursor(16, 30);
    ecran.print(F("Score : "));
    ecran.print(dernierScore);
  }
  ecran.setCursor(16, 42);
  ecran.print(F("Record : "));
  ecran.print(record);
  ecran.setCursor(16, 54);
  ecran.print(F("FEU pour jouer"));
  ecran.display();

  majServo(SERVO_MIN);
  camX += 8;  // les étoiles défilent doucement

  bool s = lireSaut();
  if (!s) relache = true;
  if (s && relache) { relache = false; nouvellePartie(); }
}

// ---------- Arduino ----------
void setup() {
  pinMode(PIN_FEU, INPUT_PULLUP);
  pinMode(PIN_JOY_BTN, INPUT_PULLUP);
  servo.attach(PIN_SERVO);
  majServo(SERVO_MIN);

  if (!ecran.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    for (;;) bip(200, 100), delay(500);   // écran introuvable
  }

  preparerTables();
  randomSeed(analogRead(A3));
  for (uint8_t i = 0; i < 12; i++) {
    etX[i] = random(128);
    etY[i] = random(HORIZON + 2);
  }

  EEPROM.get(ADR_RECORD, record);
  if (record == 0xFFFF) record = 0;
}

void loop() {
  static uint32_t t0 = 0;
  while (millis() - t0 < 33) {}   // environ 30 images par seconde au maximum
  t0 = millis();

  static uint8_t images = 0;
  static uint32_t tFps = 0;
  images++;
  if (millis() - tFps >= 1000) { fps = images; images = 0; tFps = millis(); }

  if (enJeu) {
    miseAJour();
    if (enJeu) dessinerJeu();
  } else {
    ecranTitre();
  }
}
