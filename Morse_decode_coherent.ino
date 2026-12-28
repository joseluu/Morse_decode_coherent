/*

  Inspiré de
  MorseCodeDecoder6.ino
  Code by by LINGIB
  https://www.instructables.com/member/lingib/instructables/


*/

// ----- TFT shield definitions
#include <Arduino.h>
#include <OpenAudio_ArduinoLibrary.h>
#include <Audio.h>
#include <SPI.h>
#include <EncoderTool.h>
#include <utility/imxrt_hw.h>
#include <Wire.h>
#include <SD.h>
#include <SerialFlash.h>
#include <output_i2s_f32.h>
#include <input_i2s_f32.h>
#include <AudioStream_F32.h>
#include "ILI9341_t3n.h"
#include "ili9341_t3n_font_Arial.h"
#include <Bounce2.h>
#include "AudioCoherentDemod4x_F32.h"
#include "AudioCoherentDemodSegmented4x_F32.h"
#include "AudioMixer11_F32.h"
#include "AudioSignalGenerator_F32.h"
#include "cw_otsu.h"
#include "soft_morse.h"       // Viterbi souple branche sur I/Q (sans seuil)
#include "ml_morse.h"         // decodeur Vraisemblance Maximum (variante ML), apres la decision Otsu


                       // signal/tuning indicator
#define Debug false                                 // v1.7 : texte de debug coupe (liaison serie pilotee par le banc)

unsigned long Start_reference = 190;            // choose value midway between dot and dash at target speed
unsigned long Reference = Start_reference;
unsigned long Leading_edge;                     // used to calculate tone duration
unsigned long Trailing_edge;                    // used to calculate tone duration
unsigned long Tone_duration[6];                 // store tone durations for entire letter here
short Tone_index = 0;
unsigned long Tone_max = 0L;
unsigned long Tone_min = 9999L;
unsigned long Duration;                         // used for calculating rolling dot/dash averages;
unsigned long Average;
unsigned long Letter_start;                     // used for calculating WPM (words per minute)
short Symbol_count = 0;
short WPM;
bool Started = false;                           // decoder logic
bool Measuring = false;
bool Tone = false;
MlMorse ml;                       // ML : Viterbi sur le flux marque/espace issu de Tone
bool mlOn = true;                 // set ml 1 : ML remplace le classique
bool mlDual = false;              // set ml 2 : classique (majuscules) + ML (minuscules) dans le log, comparaison appariee
#ifndef DMAMEM
#define DMAMEM
#endif
DMAMEM SoftMorse soft;            // ~210 Ko, en RAM2 ; actif avec set ml 3 (seul) ou set ml 4 (duel)
int  softMode = 0;                // 0 = arrete, 1 = remplace ML (ml 3), 2 = duel : ML en majuscules, I/Q en minuscules (ml 4)
float softWpm = 0;                // set softwpm : vitesse du decodeur I/Q (0 = celle du prereglage wpm)
unsigned long softUsMax = 0;      // duree max d'un appel de soft.run() (us), interruptions comprises
bool mlRec = false;               // set mlrec 1 : trace '~<ms> <0|1>' a chaque transition de Tone (rejeu hors ligne de ML)

//------------------------------- utilisé par l'affichage
#define SCREEN_WIDTH 320
#define SCREEN_HEIGHT 240
#define num_chars 300
char CodeBuffer[num_chars];
char DisplayLine[num_chars+1];

// Display layout zones
#define DECODE_AREA_Y      0
#define DECODE_AREA_HEIGHT 36       // 2 lines of Arial_14 (~18px each)
#define MENU_AREA_Y        38
#define MENU_LINE_HEIGHT   22
#define VERSION_LINE_Y     222      // bottom line for version

// Oscilloscope display constants
#define SCOPE_AREA_Y       (MENU_AREA_Y + 5 * MENU_LINE_HEIGHT)
#define SCOPE_AREA_HEIGHT  (VERSION_LINE_Y - SCOPE_AREA_Y)
#define SCOPE_MS_PER_PIXEL 10
#define SCOPE_WIPE_AHEAD   10
#define SCOPE_X_OFFSET     20
#define SCOPE_WIDTH        (SCREEN_WIDTH - SCOPE_X_OFFSET)
#define PIN_INPUT_1        14
#define PIN_INPUT_2        15
#define SCOPE_SYNC_HIGH    (SCOPE_AREA_Y + 5)
#define SCOPE_SYNC_LOW     (SCOPE_SYNC_HIGH + 10)
#define SCOPE_DETECT_HIGH  (SCOPE_SYNC_LOW + 10)
#define SCOPE_DETECT_LOW   (SCOPE_DETECT_HIGH + 10)
#define SCOPE_POWER_TOP    (SCOPE_DETECT_LOW + 5)
#define SCOPE_POWER_BOT    (VERSION_LINE_Y - 8)

// Decoded text cursor position (within decode area)
int posH = 10;
int posV = DECODE_AREA_Y + 2;

// Oscilloscope state
int scopeX = 0;
unsigned long scopeLastUpdate = 0;
bool scopePin14Prev = false;
bool scopePin14Level = false;
bool scopePin15Level = false;
bool scopeDetectLevel = false;
float scopePowerPrev = 0.0f;
float scopeThrPrev = 0.0f;
volatile bool scopeDecision = false;   // decision de ton effectivement prise par le decodeur (Otsu ou Marge)
float scopeRunMax = 1e-9f;        // maximum glissant d'affichage (la puissance brute ~1e-4 avec norm 0 : sans cela la trace du bas reste plate)
bool scopeActive = false;
bool scopeSerialRequested = false;
bool scopeSerialActive = false;
unsigned long scopeBarFlashTime = 0;

// Serial command buffer
#define CMD_BUF_SIZE 64
char cmdBuffer[CMD_BUF_SIZE];
int cmdIndex = 0;

//----------------------------- v1.7 : banc de mesure (log, Otsu, parametres)
bool logOn = false;                 // "log on" : caracteres decodes envoyes sur Serial
int  decAlgo = 1;                   // 0 = seuil Marge, 1 = seuil d'Otsu (repli sur Marge avant le premier seuil)
bool normOn = false;                // normalisation par maximum glissant du demodulateur (set norm 0|1)
int  decVar = 1;                    // variable decisionnelle d'Otsu : 0 = puissance normalisee, 1 = sa racine
CWOtsu otsu;
float oMargin = -0.148f;               // seuil effectif = seuil Otsu * (1 + oMargin)
float oSmooth = 0.810f;               // lissage du seuil d'une fenetre a l'autre : thr = oSmooth*thr_prec + (1-oSmooth)*thr_Otsu
float thrEff = 0.0f;
uint32_t otsuSeen = 0;
int  segLen = 5000, hopLen = 450;
float fcIq = 8.119f, fcPow = 7.033f, fcPre = 1484.9f, decayMax = 0.999549f;   // surcharges par applyWpmPreset() au demarrage

// Jeux de prereglage optimum (Otsu + ML) par vitesse ; selection : `set wpm 10|15|20`, variable wpmPreset. Detail : STATUS.md.
struct WpmPreset {
  int wpm; bool norm; int algo, dvar; int seg, hop; float fciq, fcpow, fcpre, decay;
  unsigned long startref, owin; float omargin, osmooth, mlSigma, mlGlitch;
};
const WpmPreset WPM_PRESETS[3] = {
  {10, false, 1, 1, 5000, 450, 8.119f,  7.033f, 1484.9f, 0.999549f, 190, 11000, -0.148f, 0.810f, 22.0f, 7.0f},   // essai 59 (ML, -13 dB)
  {15, false, 1, 1, 3400, 650, 8.955f,  9.567f, 2517.4f, 0.999349f, 180, 27000, -0.063f, 0.776f, 18.0f, 10.0f},   // A (-10 dB) + B (18/10) ; C = jeu A conserve (2026-10-10)
  {20, false, 1, 1, 3000, 300, 10.907f, 12.253f, 2654.5f, 0.999699f, 180, 26000, -0.028f, 0.277f, 26.0f, 6.0f},  // A #23 + B 26/6 (-10 dB)
};
int wpmPreset = 0;

//-----------------------------utilisé par le décodeur
float Diff = 0.2 ;
float Marge = 0.21 ;           // différence entre bin analysé et bin exterieur (~ noise )
float y = 0.2 ;               // niveau de bruit
float x = 0 ;                 // valeur du bin mesuré_désiré)

 //-------------------------------Utilisé par myFFT
 #define FFT_SIZE 1024                                    // Valeur FFT
 #define WATERFALL_ROW_COUNT 1                           // nombre de lignes

//------------------------------- Menu UI
#define NUM_OUTPUTS 2
#define NUM_MENU_ROWS 6
#define NUM_SOURCES 11
#define NUM_GAIN_VALUES 3
#define NUM_SIGGEN_MODES 7

const char* menuRowNames[5] = {
  "Out Left",
  "Out Right",
  "Gain",
  "Sig Gen",
  "WPM"
};

const char* sourceNames[NUM_SOURCES] = {
  "POWER",
  "I_SAMPLES",
  "Q_SAMPLES",
  "PHASE",
  "SUBSAMP",
  "DETECT",
  "RAW_POWER",
  "FCARRIER_BESSEL",
  "ANTI_ALIASING",
  "INPUT",
  "SIG INT"
};

#define INPUT_SRC      9
#define SIGNAL_INT_SRC 10

// Current source selection for each output (index into sourceNames)
int outputSourceSel[NUM_OUTPUTS] = { FCARRIER_BESSEL, POWER };  // FCARRIER_BESSEL, POWER (defined later)

// Gain state
int gainSelIdx = 1;                // default 1.0 (index 1)
float gainValues[NUM_GAIN_VALUES] = { 0.1f, 1.0f, 10.0f };
const char* gainNames[NUM_GAIN_VALUES] = { "0.1", "1.0", "10.0" };

// Signal generator state
int sigGenSelIdx = 0;              // default DC 1.0 (index 0)

// Menu state
int menuSelectedRow = 0;           // which row is highlighted (0..4)
bool menuEditMode = false;         // true = editing parameter value for selected row



// ----- binary morse tree
const char Symbol[] =
{
  ' ', '5', ' ', 'H', ' ', '4', ' ', 'S',       // 0
  ' ', ' ', ' ', 'V', ' ', '3', ' ', 'I',       // 8
  ' ', ' ', ' ', 'F', ' ', ' ', ' ', 'U',       // 16
  '?', ' ', '_', ' ', ' ', '2', ' ', 'E',       // 24
  ' ', '&', ' ', 'L', '"', ' ', ' ', 'R',       // 32
  ' ', '+', '.', ' ', ' ', ' ', ' ', 'A',       // 40
  ' ', ' ', ' ', 'P', '@', ' ', ' ', 'W',       // 48
  ' ', ' ', ' ', 'J', '\'', '1', ' ', ' ',      // 56
  ' ', '6', '-', 'B', ' ', '=', ' ', 'D',       // 64
  ' ', '/', ' ', 'X', ' ', ' ', ' ', 'N',       // 72
  ' ', ' ', ' ', 'C', ';', ' ', '!', 'K',       // 80
  ' ', '(', ')', 'Y', ' ', ' ', ' ', 'T',       // 88
  ' ', '7', ' ', 'Z', ' ', ' ', ',', 'G',       // 96
  ' ', ' ', ' ', 'Q', ' ', ' ', ' ', 'M',       // 104
  ':', '8', ' ', ' ', ' ', ' ', ' ', 'O',       // 112
  ' ', '9', ' ', ' ', ' ', '0', ' ', ' '        // 120
};
short Index = 63;                               // point to middle of symbol[] array
short Offset = 32;                              // amount to shift index for first dot/dash
short Count = 6;                                // Height we are up the tree


// attention a ne pas utiliser des lignes utilisées par la platine audio !!!!! ...
#define TFT_DC      2
#define TFT_CS      10
#define TFT_RST     1  
#define TFT_MOSI     11
#define TFT_SCLK    13
#define TFT_MISO    12

ILI9341_t3n tft = ILI9341_t3n(TFT_CS, TFT_DC, TFT_RST, TFT_MOSI, TFT_SCLK );

//-------------------------------gestion encodeur

volatile int8_t Pos_enc = 0;                                    // position encodeur
volatile int8_t old_Pos_enc = 0;

#define  TUNESW      4                              // poussoir de l'encodeur
Button tunesw = Button();

using namespace EncoderTool;                         // switch rotatif
Encoder encoder;

const short LED = 5;

#define VERSION "1.11.0-iq 2026-12-28 Viterbi I/Q + enveloppe"
#define AUTEUR " F1FGV et F1VL"


const int myInput = AUDIO_INPUT_LINEIN;                 // entrée connecteur 10 pins
//const int myInput = AUDIO_INPUT_MIC;                      // entrée connecteur MIC




AudioInputI2S_F32                  I2s1;
AudioOutputI2S_F32                 I2s2;

AudioCoherentDemodSegmented4x_F32  CW_In(2500, 0.8f);
AudioSignalGenerator_F32           sigGen;

// Input: I2s1 ch1 (Line In Right) -> CW_In demodulator (direct F32)
AudioConnection_F32          patchCord2(I2s1, 1, CW_In, 0);

// 2 output selectors: Out Left, Out Right (11-input mixers)
AudioMixer11_F32             outputSelector[NUM_OUTPUTS];


// Connect all 9 demodulator outputs to each of the 4 selectors
AudioConnection_F32          cDS00(CW_In, POWER, outputSelector[0], POWER);
AudioConnection_F32          cDS01(CW_In, I_SAMPLES, outputSelector[0], I_SAMPLES);
AudioConnection_F32          cDS02(CW_In, Q_SAMPLES, outputSelector[0], Q_SAMPLES);
AudioConnection_F32          cDS03(CW_In, PHASE_SAMPLES, outputSelector[0], PHASE_SAMPLES);
AudioConnection_F32          cDS04(CW_In, SUBSAMPLE_TICKS, outputSelector[0], SUBSAMPLE_TICKS);
AudioConnection_F32          cDS05(CW_In, DETECTION_SAMPLES, outputSelector[0], DETECTION_SAMPLES);
AudioConnection_F32          cDS06(CW_In, RAW_POWER, outputSelector[0], RAW_POWER);
AudioConnection_F32          cDS07(CW_In, FCARRIER_BESSEL, outputSelector[0], FCARRIER_BESSEL);
AudioConnection_F32          cDS08(CW_In, ANTI_ALIASING, outputSelector[0], ANTI_ALIASING);

AudioConnection_F32          cDS10(CW_In, POWER, outputSelector[1], POWER);
AudioConnection_F32          cDS11(CW_In, I_SAMPLES, outputSelector[1], I_SAMPLES);
AudioConnection_F32          cDS12(CW_In, Q_SAMPLES, outputSelector[1], Q_SAMPLES);
AudioConnection_F32          cDS13(CW_In, PHASE_SAMPLES, outputSelector[1], PHASE_SAMPLES);
AudioConnection_F32          cDS14(CW_In, SUBSAMPLE_TICKS, outputSelector[1], SUBSAMPLE_TICKS);
AudioConnection_F32          cDS15(CW_In, DETECTION_SAMPLES, outputSelector[1], DETECTION_SAMPLES);
AudioConnection_F32          cDS16(CW_In, RAW_POWER, outputSelector[1], RAW_POWER);
AudioConnection_F32          cDS17(CW_In, FCARRIER_BESSEL, outputSelector[1], FCARRIER_BESSEL);
AudioConnection_F32          cDS18(CW_In, ANTI_ALIASING, outputSelector[1], ANTI_ALIASING);

// Connect selectors 0,1 directly to F32 I2S output
AudioConnection_F32          connectSel0(outputSelector[0], 0, I2s2, 1);   // Out Left
AudioConnection_F32          connectSel1(outputSelector[1], 0, I2s2, 0);   // Out Right

// Connect raw INPUT to mixer input 9
AudioConnection_F32          cINP0(I2s1, 1, outputSelector[0], INPUT_SRC);
AudioConnection_F32          cINP1(I2s1, 1, outputSelector[1], INPUT_SRC);

// Connect signal generator to mixer input 10
AudioConnection_F32          cSIG0(sigGen, 0, outputSelector[0], SIGNAL_INT_SRC);
AudioConnection_F32          cSIG1(sigGen, 0, outputSelector[1], SIGNAL_INT_SRC);

AudioControlSGTL5000              sgtl5000_1;    //xy=503,960
// GUItool: end automatically generated code




//------------------------------- channel selection helpers

void selectOutputChannel(int outputIdx, int newSourceIdx) {
  for (int i = 0; i < NUM_SOURCES; i++) {
    outputSelector[outputIdx].gain(i, 0.0f);
  }
  outputSelector[outputIdx].gain(newSourceIdx, 1.0f);
}

void applyAllOutputSelections() {
  for (int i = 0; i < NUM_OUTPUTS; i++) {
    selectOutputChannel(i, outputSourceSel[i]);
  }
}

//------------------------------------------------------------ setup()

void setup() {

  // -------------------------------------------------------------------- configure serial port
  Serial.begin(115200);
  //---------------------------------------------------------configure paramètres SGTL5000
  sgtl5000_1.enable();
  AudioMemory(100);                                       // pour le 16 bits
  AudioMemory_F32(200);                                   // pour le 32 bits
  sgtl5000_1.inputSelect(AUDIO_INPUT_LINEIN);             // or AUDIO_INPUT_MIC
  sgtl5000_1.volume(0.6);
  sgtl5000_1.lineInLevel (0);                             // 0 à 15   0: 3.12Vpp (max sensitivity)  15: 0.24Vpp
  sgtl5000_1.lineOutLevel (13);                           // 13 to 31     13 = maximum

  setI2SFreq((int)CW_In.get_f_sampling());

  applyAllOutputSelections();
  I2s2.setGain(gainValues[gainSelIdx]);
  sigGen.setSampleRate(CW_In.get_f_sampling());
  sigGen.setMode(sigGenSelIdx);

  encoder.begin(3,0);                                          // deux fils de l'encodeur partie rotative

  tunesw.attach(TUNESW,INPUT_PULLUP);                           // gestion poussoir switch rotatif
  tunesw.interval(5);
  tunesw.setPressedState(LOW);

  // ---------------------------------------------------------- configure TFT display
  tft.begin();
  tft.setRotation( 1);
  tft.fillScreen(ILI9341_BLACK);
  tft.setCursor(30, 7);
  tft.setTextColor(ILI9341_ORANGE);
  tft.setFont(Arial_14);
  tft.print("decodeur Morse ");
  tft.setCursor(30,50);
  tft.print(VERSION);
  tft.setCursor(30, 93);
  tft.print(AUTEUR);
  delay(3000);
  tft.fillScreen(ILI9341_BLACK);
  drawMenu();
  displayVersion();

  // ------------------------------------------------------------ configure LED
  pinMode(LED, OUTPUT);                               // signal/tuning indicator
  digitalWrite(LED, LOW);

  // ------------------------------------------------------------ configure scope inputs
  pinMode(PIN_INPUT_1, INPUT);
  pinMode(PIN_INPUT_2, INPUT);
 //-------------------------------------------------------------- pour le décodage
  Started = false;
  Measuring = false;
  applyWpmPreset(20, false);                              // jeu par defaut : 20 WPM (voir STATUS.md)
  otsu.reset();
}

// ----------------------------
// updateOscilloscope()
// ----------------------------
// niveau affiche : grandeur d'entree d'Otsu (sqrt de la puissance si dvar 1), normalise par un maximum glissant (~20 s)
float scopeLevel(float power) {
  float v = (decAlgo == 1 && decVar == 1) ? sqrtf(fmaxf(power, 0.0f)) : power;
  scopeRunMax = fmaxf(v, scopeRunMax * 0.9995f);
  return v / scopeRunMax;
}

void updateOscilloscope() {
  // Refresh scope bar (yellow flash timeout)
  drawScopeBar();

  // Balayage continu ; le declenchement sur front montant de la broche 14 ne sert qu'a synchroniser une capture serie demandee
  bool pin14Now = digitalRead(PIN_INPUT_1);
  bool freeRunRestart = scopeActive && scopeX >= SCOPE_WIDTH && !scopeSerialRequested;
  if ((pin14Now && !scopePin14Prev && scopeSerialRequested) || freeRunRestart || !scopeActive) {
    scopeSerialActive = false;
    scopeX = 0;
    scopeActive = true;
    scopeLastUpdate = millis();
    scopePin14Level = pin14Now;
    scopePin15Level = digitalRead(PIN_INPUT_2);
    scopeDetectLevel = scopeDecision;
    scopePowerPrev = scopeLevel(CW_In.get_last_power());
    scopeThrPrev = 0.0f;
    // Start serial output if requested
    if (scopeSerialRequested) {
      scopeSerialRequested = false;
      scopeSerialActive = true;
      Serial.println("Time\tSync\tTone\tDetect\tPower");
    }
  }
  scopePin14Prev = pin14Now;

  if (!scopeActive) return;
  if (scopeX >= SCOPE_WIDTH) {
    scopeSerialActive = false;
    return;  // wait for next trigger
  }

  unsigned long now = millis();
  if (now - scopeLastUpdate < SCOPE_MS_PER_PIXEL) return;
  scopeLastUpdate = now;

  // Read current levels
  bool newPin14 = digitalRead(PIN_INPUT_1);
  bool newPin15 = digitalRead(PIN_INPUT_2);
  bool newDetect = scopeDecision;
  float newPower = CW_In.get_last_power();                // brute (sortie serie)
  float newLevel = scopeLevel(newPower);                  // 0..1 : niveau avant Otsu (meme grandeur que celle que voit Otsu), echelle auto

  // Serial output if active
  if (scopeSerialActive) {
    Serial.print(now);
    Serial.print('\t');
    Serial.print(newPin14 ? 1 : 0);
    Serial.print('\t');
    Serial.print(newPin15 ? 1 : 0);
    Serial.print('\t');
    Serial.print(newDetect ? 1 : 0);
    Serial.print('\t');
    Serial.println(newPower, 3);
  }

  // Wipe ahead: clear columns in front of current position
  int screenX = scopeX + SCOPE_X_OFFSET;
  int wipeEnd = min(screenX + SCOPE_WIPE_AHEAD, SCREEN_WIDTH);
  if (screenX < wipeEnd) {
    tft.fillRect(screenX, SCOPE_AREA_Y, wipeEnd - screenX, SCOPE_AREA_HEIGHT, ILI9341_BLACK);
  }

  // Draw pin 14 sync trace (green) — superposed with pin 15
  int y14 = newPin14 ? SCOPE_SYNC_HIGH : SCOPE_SYNC_LOW;
  tft.drawPixel(screenX, y14, ILI9341_GREEN);
  if (newPin14 != scopePin14Level) {
    tft.drawFastVLine(screenX, SCOPE_SYNC_HIGH, SCOPE_SYNC_LOW - SCOPE_SYNC_HIGH + 1, ILI9341_GREEN);
  }

  // Draw pin 15 tone trace (cyan) — superposed with pin 14
  int y15 = newPin15 ? SCOPE_SYNC_HIGH : SCOPE_SYNC_LOW;
  tft.drawPixel(screenX, y15, ILI9341_CYAN);
  if (newPin15 != scopePin15Level) {
    tft.drawFastVLine(screenX, SCOPE_SYNC_HIGH, SCOPE_SYNC_LOW - SCOPE_SYNC_HIGH + 1, ILI9341_CYAN);
  }

  // Draw detection trace (magenta) — decision de ton du decodeur (scopeDecision)
  int yDet = newDetect ? SCOPE_DETECT_HIGH : SCOPE_DETECT_LOW;
  tft.drawPixel(screenX, yDet, ILI9341_MAGENTA);
  if (newDetect != scopeDetectLevel) {
    tft.drawFastVLine(screenX, SCOPE_DETECT_HIGH, SCOPE_DETECT_LOW - SCOPE_DETECT_HIGH + 1, ILI9341_MAGENTA);
  }

  int powerRange = SCOPE_POWER_BOT - SCOPE_POWER_TOP;
  // Seuil effectif de decision (rouge), meme echelle que la trace jaune ; 0 tant qu'aucun seuil n'existe
  float thrNow = (decAlgo == 1) ? (otsu.valid ? thrEff * (1.0f + oMargin) : 0.0f) : Marge;
  float thrLevel = thrNow / scopeRunMax;
  int yThr = constrain(SCOPE_POWER_BOT - (int)(thrLevel * powerRange), SCOPE_POWER_TOP, SCOPE_POWER_BOT);
  int yThrPrev = constrain(SCOPE_POWER_BOT - (int)(scopeThrPrev * powerRange), SCOPE_POWER_TOP, SCOPE_POWER_BOT);
  if (thrNow > 0.0f) {
    tft.drawPixel(screenX, yThr, ILI9341_RED);
    if (yThr != yThrPrev && scopeThrPrev > 0.0f) {
      tft.drawFastVLine(screenX, min(yThr, yThrPrev), abs(yThr - yThrPrev) + 1, ILI9341_RED);
    }
  }
  scopeThrPrev = thrLevel;

  // Draw power trace (yellow) — analog from get_last_power
  int yPow = SCOPE_POWER_BOT - (int)(newLevel * powerRange);
  yPow = constrain(yPow, SCOPE_POWER_TOP, SCOPE_POWER_BOT);
  int yPowPrev = SCOPE_POWER_BOT - (int)(scopePowerPrev * powerRange);
  yPowPrev = constrain(yPowPrev, SCOPE_POWER_TOP, SCOPE_POWER_BOT);
  tft.drawPixel(screenX, yPow, ILI9341_YELLOW);
  if (yPow != yPowPrev) {
    int yMin = min(yPow, yPowPrev);
    int yMax = max(yPow, yPowPrev);
    tft.drawFastVLine(screenX, yMin, yMax - yMin + 1, ILI9341_YELLOW);
  }

  // Update stored levels
  scopePin14Level = newPin14;
  scopePin15Level = newPin15;
  scopeDetectLevel = newDetect;
  scopePowerPrev = newLevel;

  scopeX++;
}

// ----------------------------
// Serial command language
// ----------------------------

int findSourceIndex(const char* name) {
  for (int i = 0; i < NUM_SOURCES; i++) {
    if (strcmp(name, sourceNames[i]) == 0) return i;
  }
  return -1;
}

void cmdHelp() {
  Serial.println("Commands:");
  Serial.println("  help                  - show this help");
  Serial.println("  status                - show current settings");
  Serial.println("  set out<N> <source>   - set output (0-1) to source");
  Serial.println("  set gain <value>      - set gain (0.1, 1.0, 10.0)");
  Serial.println("  set siggen <mode>     - set signal gen (0-6)");
  Serial.println("  set marge <value>     - set detection threshold");
  Serial.println("  scope                 - output next sweep as CSV");
  Serial.println("  reset | log on|off | peak [reset]   (bench v1.7)");
  Serial.println("  set wpm 10|15|20      - optimum Otsu+ML preset for that speed (default 20)");
  Serial.println("  set algo|norm|track|trackk|dvar|omargin|osmooth|owin|ofirst|startref|seg|hop|fciq|fcpow|fcpre|decay|ml|mlsigma|mlglitch <v>   (ml 0|1|2 = decodeur vraisemblance maximale ; 2 = duel : classique MAJ + ML min dans le log)");
  Serial.println("  set ml 3|4            - 3 = Viterbi I/Q seul ; 4 = duel : ML MAJ + Viterbi I/Q min dans le log");
  Serial.println("  set softwpm|softlag|softtau|softlm|softrho|softclip <v>   (reglages du Viterbi I/Q)");
  Serial.println("  set softenv 0|1   (Viterbi I/Q : 0 = phase constante par trait, 1 = enveloppe, pour une note instable comme SAQ)");
  Serial.print("Sources:");
  for (int i = 0; i < NUM_SOURCES; i++) {
    Serial.print(' ');
    Serial.print(sourceNames[i]);
  }
  Serial.println();
  Serial.print("SigGen modes:");
  for (int i = 0; i < NUM_SIGGEN_MODES; i++) {
    Serial.print(' ');
    Serial.print(i);
    Serial.print('=');
    Serial.print(AudioSignalGenerator_F32::getModeName(i));
  }
  Serial.println();
}

void cmdStatus() {
  for (int i = 0; i < NUM_OUTPUTS; i++) {
    Serial.print(menuRowNames[i]);
    Serial.print(": ");
    Serial.println(sourceNames[outputSourceSel[i]]);
  }
  Serial.print("Gain: ");
  Serial.println(gainNames[gainSelIdx]);
  Serial.print("Sig Gen: ");
  Serial.println(AudioSignalGenerator_F32::getModeName(sigGenSelIdx));
  Serial.print("Marge: ");
  Serial.println(Marge, 3);
  Serial.print("Decoder: Morse_decode_coherent ");
  Serial.println(VERSION);
  Serial.printf("ml=%d T=%.1f delta=%+.1f locked=%d chars=%lu glitches=%lu sigma=%.0f pen=%.1f\n", softMode ? softMode + 2 : mlDual ? 2 : (mlOn ? 1 : 0), ml.unitMs, ml.delta, ml.locked ? 1 : 0, (unsigned long)ml.nChars, (unsigned long)ml.nGlitch, ml.sigma0, ml.penGlitch);
  Serial.printf("soft=%d env=%d wpm=%.1f f=%+.2fHz snr=%.2f noise=%.3g chars=%lu lost=%lu/%lu tau=%.1f lm=%.2f lag=%.1f us_max=%lu\n", softMode, soft.env, soft.wpm(), soft.fcorr, soft.snrSlot, soft.noise, (unsigned long)soft.nChars, (unsigned long)CW_In.iq_lost(), (unsigned long)soft.overrun, soft.tau, soft.lmW, soft.lagS, softUsMax);
  Serial.printf("wpm=%d\n", wpmPreset);
  Serial.printf("algo=%d (0=marge 1=otsu) dvar=%d norm=%d log=%d track=%d fcorr=%+.3f\n", decAlgo, decVar, normOn ? 1 : 0, logOn ? 1 : 0, CW_In.get_track() ? 1 : 0, CW_In.f_corr());
  Serial.printf("foff: %+.3f %.6f %lu\n", CW_In.foff_hz(), CW_In.foff_conf(), (unsigned long)CW_In.foff_updates());
  Serial.printf("seg=%d hop=%d fciq=%.3f fcpow=%.3f fcpre=%.1f decay=%.5f startref=%lu\n",
                segLen, hopLen, fcIq, fcPow, fcPre, decayMax, Start_reference);
  Serial.printf("omargin=%.3f osmooth=%.3f thr_eff=%.5f\n", oMargin, oSmooth, thrEff * (1.0f + oMargin));
  Serial.printf("otsu: valid=%d thr=%.5f m0=%.5f m1=%.5f n0=%lu n1=%lu windows=%lu win=%lu first=%lu\n",
                otsu.valid ? 1 : 0, otsu.threshold, otsu.mean0, otsu.mean1, (unsigned long)otsu.count0,
                (unsigned long)otsu.count1, (unsigned long)otsu.windows, (unsigned long)otsu.windowMs,
                (unsigned long)otsu.firstWindowMs);
}

void applyOtsuRange() {
  if (normOn) { if (decVar == 1) otsu.setRange(1e-3f, 1.5f); else otsu.setRange(1e-5f, 2.0f); }
  else        { if (decVar == 1) otsu.setRange(1e-6f, 2.0f); else otsu.setRange(1e-12f, 4.0f); }
}

void applyDemod() {
  CW_In.configure(segLen, hopLen, fcIq, fcPow, fcPre, decayMax);
}

void softRestart() {               // tranche = T/8 a la vitesse du prereglage
  soft.setSpeed(softWpm > 0 ? softWpm : wpmPreset > 0 ? wpmPreset : 20);
  CW_In.set_iq_slot(softMode ? (int)(soft.slotSeconds() * CW_In.get_f_sampling() + 0.5f) : 0);
  softUsMax = 0;
}

void resetDecoder() {
  CW_In.reset_state();
  applyOtsuRange();
  otsu.reset();
  otsuSeen = 0;
  Reference = Start_reference;
  Tone_min = 9999L; Tone_max = 0L; Tone_index = 0; Symbol_count = 0;
  Index = 63; Offset = 32; Count = 6;
  Started = false; Measuring = false; Tone = false;
  Trailing_edge = millis();
  ml.reset();
  softRestart();
}

bool applyWpmPreset(int w, bool doReset) {
  for (int i = 0; i < 3; i++) {
    const WpmPreset& p = WPM_PRESETS[i];
    if (p.wpm != w) continue;
    normOn = p.norm; decAlgo = p.algo; decVar = p.dvar;
    segLen = p.seg; hopLen = p.hop; fcIq = p.fciq; fcPow = p.fcpow; fcPre = p.fcpre; decayMax = p.decay;
    Start_reference = p.startref; otsu.windowMs = p.owin; oMargin = p.omargin; oSmooth = p.osmooth;
    ml.sigma0 = p.mlSigma; ml.penGlitch = p.mlGlitch;
    CW_In.set_norm(normOn);
    applyDemod();
    applyOtsuRange();
    Reference = Start_reference;
    wpmPreset = w; softWpm = 0;
    if (doReset) resetDecoder();
    return true;
  }
  return false;
}

void executeCommand(char* cmd) {
  // Skip leading spaces
  while (*cmd == ' ') cmd++;
  // Remove trailing spaces/newlines
  int len = strlen(cmd);
  while (len > 0 && (cmd[len-1] == ' ' || cmd[len-1] == '\r' || cmd[len-1] == '\n')) {
    cmd[--len] = '\0';
  }
  if (len == 0) return;

  if (strcmp(cmd, "help") == 0) {
    cmdHelp();
  } else if (strcmp(cmd, "status") == 0) {
    cmdStatus();
  } else if (strcmp(cmd, "reset") == 0) {
    resetDecoder();
    Serial.println("reset ok");
  } else if (strncmp(cmd, "log ", 4) == 0) {
    logOn = (strcmp(cmd + 4, "on") == 0);
    Serial.println(logOn ? "log on" : "log off");
  } else if (strcmp(cmd, "peak reset") == 0) {
    CW_In.reset_peak();
    Serial.println("peak reset");
  } else if (strcmp(cmd, "peak") == 0) {
    Serial.printf("ADC peak max=%.5f min=%.5f\n", CW_In.peak_max(), -CW_In.peak_min());
  } else if (strcmp(cmd, "scope") == 0) {
    scopeSerialRequested = true;
    Serial.println("Scope serial requested");
  } else if (strcmp(cmd, "foff") == 0) {
    Serial.printf("foff: %+.3f %.6f %lu\n", CW_In.foff_hz(), CW_In.foff_conf(), (unsigned long)CW_In.foff_updates());
  } else if (strncmp(cmd, "set ", 4) == 0) {
    char* arg = cmd + 4;
    while (*arg == ' ') arg++;

    if (strncmp(arg, "out", 3) == 0) {
      // Parse: out<N> <source>
      int outIdx = arg[3] - '0';
      if (outIdx < 0 || outIdx >= NUM_OUTPUTS) {
        Serial.println("Error: output index 0-1");
        return;
      }
      char* srcName = arg + 4;
      while (*srcName == ' ') srcName++;
      int srcIdx = findSourceIndex(srcName);
      if (srcIdx < 0) {
        Serial.print("Error: unknown source '");
        Serial.print(srcName);
        Serial.println("'");
        return;
      }
      outputSourceSel[outIdx] = srcIdx;
      selectOutputChannel(outIdx, srcIdx);
      drawMenu();
      Serial.print(menuRowNames[outIdx]);
      Serial.print(" -> ");
      Serial.println(sourceNames[srcIdx]);
    } else if (strncmp(arg, "gain ", 5) == 0) {
      float val = atof(arg + 5);
      // Find matching gain value
      bool found = false;
      for (int i = 0; i < NUM_GAIN_VALUES; i++) {
        if (fabs(val - gainValues[i]) < 0.01f) {
          gainSelIdx = i;
          I2s2.setGain(gainValues[gainSelIdx]);
          drawMenu();
          Serial.print("Gain = ");
          Serial.println(gainNames[gainSelIdx]);
          found = true;
          break;
        }
      }
      if (!found) {
        Serial.println("Error: gain must be 0.1, 1.0, or 10.0");
      }
    } else if (strncmp(arg, "siggen ", 7) == 0) {
      int mode = atoi(arg + 7);
      if (mode >= 0 && mode < NUM_SIGGEN_MODES) {
        sigGenSelIdx = mode;
        sigGen.setMode(sigGenSelIdx);
        drawMenu();
        Serial.print("Sig Gen = ");
        Serial.println(AudioSignalGenerator_F32::getModeName(sigGenSelIdx));
      } else {
        Serial.println("Error: siggen mode 0-6");
      }
    } else if (strncmp(arg, "marge ", 6) == 0) {
      float val = atof(arg + 6);
      if (val > 0.0f) {
        Marge = val;
        CW_In.set_threshold(val);
        Serial.print("Marge = ");
        Serial.println(Marge, 3);
      } else {
        Serial.println("Error: invalid value");
      }
    } else if (strncmp(arg, "wpm ", 4) == 0) {
      int w = atoi(arg + 4);
      if (applyWpmPreset(w, true)) { Serial.printf("wpm = %d (preset applied, decoder reset)\n", wpmPreset); drawMenuRow(4); }
      else Serial.println("Error: wpm must be 10, 15 or 20");
    } else if (strncmp(arg, "algo ", 5) == 0) {
      decAlgo = atoi(arg + 5) ? 1 : 0; otsu.reset(); otsuSeen = 0; Serial.printf("algo = %d\n", decAlgo);
    } else if (strncmp(arg, "norm ", 5) == 0) {
      normOn = atoi(arg + 5) ? true : false; CW_In.set_norm(normOn); applyOtsuRange(); otsu.reset(); otsuSeen = 0; Serial.printf("norm = %d\n", normOn ? 1 : 0);
    } else if (strncmp(arg, "track ", 6) == 0) {
      CW_In.set_track(atoi(arg + 6) ? true : false); Serial.printf("track = %d\n", CW_In.get_track() ? 1 : 0);
    } else if (strncmp(arg, "trackk ", 7) == 0) {
      CW_In.set_track_gain(atof(arg + 7)); Serial.printf("trackk = %.3f\n", atof(arg + 7));
    } else if (strncmp(arg, "dvar ", 5) == 0) {
      decVar = atoi(arg + 5) ? 1 : 0; applyOtsuRange(); otsu.reset(); otsuSeen = 0; Serial.printf("dvar = %d\n", decVar);
    } else if (strncmp(arg, "omargin ", 8) == 0) {
      oMargin = atof(arg + 8); Serial.printf("omargin = %.3f\n", oMargin);
    } else if (strncmp(arg, "osmooth ", 8) == 0) {
      oSmooth = atof(arg + 8); Serial.printf("osmooth = %.3f\n", oSmooth);
    } else if (strncmp(arg, "owin ", 5) == 0) {
      otsu.windowMs = (uint32_t)atol(arg + 5); Serial.printf("owin = %lu\n", (unsigned long)otsu.windowMs);
    } else if (strncmp(arg, "ofirst ", 7) == 0) {
      otsu.firstWindowMs = (uint32_t)atol(arg + 7); Serial.printf("ofirst = %lu\n", (unsigned long)otsu.firstWindowMs);
    } else if (strncmp(arg, "ml ", 3) == 0) {
      { int mv = atoi(arg + 3); mlOn = (mv == 1 || mv == 3 || mv == 4); mlDual = (mv == 2); softMode = (mv == 3) ? 1 : (mv == 4) ? 2 : 0; } ml.reset(); softRestart(); Serial.printf("ml = %d\n", softMode ? softMode + 2 : mlDual ? 2 : (mlOn ? 1 : 0));
    } else if (strncmp(arg, "softwpm ", 8) == 0) {
      float w = atof(arg + 8);
      if (w >= 8.0f && w <= 30.0f) { softWpm = w; softRestart(); Serial.printf("softwpm = %.1f\n", softWpm); }
      else Serial.println("Error: softwpm must be 8..30");
    } else if (strncmp(arg, "softenv ", 8) == 0) {
      soft.env = atoi(arg + 8) ? 1 : 0; softRestart(); Serial.printf("softenv = %d\n", soft.env);
    } else if (strncmp(arg, "softclip ", 9) == 0) {
      soft.clip = constrain(atof(arg + 9), 0.0f, 20.0f); Serial.printf("softclip = %.1f\n", soft.clip);
    } else if (strncmp(arg, "softrho ", 8) == 0) {
      soft.rho = constrain(atof(arg + 8), 0.01f, 0.25f); Serial.printf("softrho = %.2f\n", soft.rho);
    } else if (strncmp(arg, "softtau ", 8) == 0) {
      soft.tau = constrain(atof(arg + 8), 0.3f, 1000.0f); Serial.printf("softtau = %.1f\n", soft.tau);
    } else if (strncmp(arg, "softlm ", 7) == 0) {
      soft.lmW = constrain(atof(arg + 7), 0.0f, 2.0f); Serial.printf("softlm = %.2f\n", soft.lmW);
    } else if (strncmp(arg, "softlag ", 8) == 0) {
      soft.lagS = constrain(atof(arg + 8), 1.0f, 8.0f); Serial.printf("softlag = %.1f\n", soft.lagS);
    } else if (strncmp(arg, "mlrec ", 6) == 0) {
      mlRec = (atoi(arg + 6) != 0); Serial.printf("mlrec = %d\n", mlRec ? 1 : 0);
    } else if (strncmp(arg, "mlsigma ", 8) == 0) {
      ml.sigma0 = atof(arg + 8); Serial.printf("mlsigma = %.1f\n", ml.sigma0);
    } else if (strncmp(arg, "mlglitch ", 9) == 0) {
      ml.penGlitch = atof(arg + 9); Serial.printf("mlglitch = %.1f\n", ml.penGlitch);
    } else if (strncmp(arg, "startref ", 9) == 0) {
      Start_reference = (unsigned long)atol(arg + 9); Serial.printf("startref = %lu\n", Start_reference);
    } else if (strncmp(arg, "seg ", 4) == 0) {
      segLen = constrain(atoi(arg + 4), 200, 12000); applyDemod(); Serial.printf("seg = %d\n", segLen);
    } else if (strncmp(arg, "hop ", 4) == 0) {
      hopLen = constrain(atoi(arg + 4), 50, 6000); applyDemod(); Serial.printf("hop = %d\n", hopLen);
    } else if (strncmp(arg, "fciq ", 5) == 0) {
      fcIq = atof(arg + 5); applyDemod(); Serial.printf("fciq = %.3f\n", fcIq);
    } else if (strncmp(arg, "fcpow ", 6) == 0) {
      fcPow = atof(arg + 6); applyDemod(); Serial.printf("fcpow = %.3f\n", fcPow);
    } else if (strncmp(arg, "fcpre ", 6) == 0) {
      fcPre = atof(arg + 6); applyDemod(); Serial.printf("fcpre = %.1f\n", fcPre);
    } else if (strncmp(arg, "decay ", 6) == 0) {
      decayMax = atof(arg + 6); applyDemod(); Serial.printf("decay = %.5f\n", decayMax);
    } else {
      Serial.println("Error: unknown set parameter");
    }
  } else {
    Serial.print("Unknown command: ");
    Serial.println(cmd);
    Serial.println("Type 'help' for commands");
  }
}

void processSerialInput() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (cmdIndex > 0) {
        cmdBuffer[cmdIndex] = '\0';
        executeCommand(cmdBuffer);
        cmdIndex = 0;
      }
    } else {
      if (cmdIndex < CMD_BUF_SIZE - 1) {
        cmdBuffer[cmdIndex++] = c;
      } else {
        cmdIndex = 0;  // overflow: discard
      }
    }
  }
}

// ----------------------------
// loop()
// ----------------------------
void mlStep() {                                           // alimente ML avec Tone ; si mlOn, ses caracteres remplacent ceux du decodeur classique
  static bool lastTone = false;
  if (mlRec && Tone != lastTone) Serial.printf("~%lu %d\n", (unsigned long)millis(), Tone ? 1 : 0);
  lastTone = Tone;
  ml.update(Tone, millis());
  int c;
  while ((c = ml.read()) >= 0) {
    if (mlDual) { if (logOn) Serial.print((char)tolower(c)); continue; }
    if (!mlOn || softMode == 1) continue;
    if (logOn) Serial.print((char)c);
    sendToTFT1((char)c);
  }
}

void softStep() {                                         // Viterbi souple : tranches I/Q -> caracteres
  if (!softMode) return;
  float re, im;
  while (CW_In.read_iq(re, im)) soft.push(re, im);
  unsigned long u0 = micros();
  soft.run(4);
  unsigned long du = micros() - u0;
  if (du > softUsMax) softUsMax = du;
  int c;
  while ((c = soft.read()) >= 0) {
    if (softMode == 2) { if (logOn) Serial.print((char)tolower(c)); continue; }
    if (logOn) Serial.print((char)c);
    sendToTFT1((char)c);
  }
}

void loop() {
  sample();                                                  // ----- check for tone
  mlStep();
  softStep();

  if (encoder.valueChanged()) {
    Pos_enc = encoder.getValue();
    int direction = (Pos_enc > old_Pos_enc) ? 1 : -1;
    old_Pos_enc = Pos_enc;
    handleEncoder(direction);
  }

  tunesw.update();
  if (tunesw.pressed()) {
    handleButton();
  }
  updateOscilloscope();
  processSerialInput();

  decode();
}


/***********************************gestion de l'encodeur et menu*****************************************************/

void handleEncoder(int direction) {
  if (!menuEditMode) {
    // Navigation mode: rotate selects which row is highlighted
    menuSelectedRow += direction;
    if (menuSelectedRow < 0) menuSelectedRow = NUM_MENU_ROWS - 1;
    if (menuSelectedRow >= NUM_MENU_ROWS) menuSelectedRow = 0;
  } else {
    if (menuSelectedRow < NUM_OUTPUTS) {
      // Rows 0-1: output source selector (circular through NUM_SOURCES)
      int src = outputSourceSel[menuSelectedRow] + direction;
      if (src < 0) src = NUM_SOURCES - 1;
      if (src >= NUM_SOURCES) src = 0;
      outputSourceSel[menuSelectedRow] = src;
      selectOutputChannel(menuSelectedRow, src);
    } else if (menuSelectedRow == 2) {
      // Row 2: Gain selector
      gainSelIdx += direction;
      if (gainSelIdx < 0) gainSelIdx = NUM_GAIN_VALUES - 1;
      if (gainSelIdx >= NUM_GAIN_VALUES) gainSelIdx = 0;
      I2s2.setGain(gainValues[gainSelIdx]);
    } else if (menuSelectedRow == 3) {
      // Row 3: Signal generator mode selector
      sigGenSelIdx += direction;
      if (sigGenSelIdx < 0) sigGenSelIdx = NUM_SIGGEN_MODES - 1;
      if (sigGenSelIdx >= NUM_SIGGEN_MODES) sigGenSelIdx = 0;
      sigGen.setMode(sigGenSelIdx);
    } else if (menuSelectedRow == 4) {
      // Row 4: WPM preset 10 / 15 / 20 (same as `set wpm`, decoder reset); Marge stays settable over serial
      int w = wpmPreset + direction * 5;
      if (w < 10) w = 10;
      if (w > 20) w = 20;
      if (w != wpmPreset && applyWpmPreset(w, true))
        Serial.printf("wpm = %d (preset applied from encoder, decoder reset)\n", wpmPreset);
    }
  }
  drawMenu();
  delay(80);
}

void handleButton() {
  if (menuSelectedRow == 5) {
    // Scope serial output: request one sweep of serial data
    scopeSerialRequested = true;
    scopeBarFlashTime = millis();
    drawScopeBar();
    if (Debug) {
      Serial.println("Scope serial requested");
    }
    return;
  }
  menuEditMode = !menuEditMode;
  drawMenu();
  if (Debug) {
    Serial.print("Menu edit mode: ");
    Serial.println(menuEditMode ? "ON" : "OFF");
  }
}

//------------------------------------- gestion de l'affichage

void drawMenuRow(int row) {
  int y = MENU_AREA_Y + row * MENU_LINE_HEIGHT;
  bool isSelected = (row == menuSelectedRow);

  tft.setFont(Arial_14);

  // Clear the row
  tft.fillRect(0, y, SCREEN_WIDTH, MENU_LINE_HEIGHT, ILI9341_BLACK);

  // Draw function name on the left
  if (isSelected) {
    tft.fillRect(0, y, 100, MENU_LINE_HEIGHT,
                 menuEditMode ? ILI9341_YELLOW : ILI9341_WHITE);
    tft.setTextColor(ILI9341_BLACK);
  } else {
    tft.setTextColor(ILI9341_ORANGE, ILI9341_BLACK);
  }
  tft.setCursor(4, y + 3);
  tft.print(menuRowNames[row]);

  // Draw current value on the right side
  if (isSelected && menuEditMode) {
    tft.setTextColor(ILI9341_YELLOW, ILI9341_BLACK);
  } else {
    tft.setTextColor(ILI9341_GREEN, ILI9341_BLACK);
  }
  tft.setCursor(110, y + 3);
  if (row < NUM_OUTPUTS) {
    tft.print(sourceNames[outputSourceSel[row]]);
  } else if (row == 2) {
    tft.print(gainNames[gainSelIdx]);
  } else if (row == 3) {
    tft.print(AudioSignalGenerator_F32::getModeName(sigGenSelIdx));
  } else if (row == 4) {
    tft.print(wpmPreset);
    tft.print(" WPM");
  }
}

void drawMenu() {
  for (int i = 0; i < 5; i++) {
    drawMenuRow(i);
  }
  drawScopeBar();
}

void drawScopeBar() {
  if (menuSelectedRow == 5) {
    uint16_t color = (millis() - scopeBarFlashTime < 200) ? ILI9341_YELLOW : ILI9341_WHITE;
    tft.fillRect(0, SCOPE_AREA_Y, SCOPE_X_OFFSET, SCOPE_AREA_HEIGHT, color);
  } else {
    tft.fillRect(0, SCOPE_AREA_Y, SCOPE_X_OFFSET, SCOPE_AREA_HEIGHT, ILI9341_BLACK);
  }
}

void displayVersion() {
  tft.setFont(Arial_14);
  tft.fillRect(0, VERSION_LINE_Y, SCREEN_WIDTH, 18, ILI9341_BLACK);
  tft.setTextColor(ILI9341_YELLOW, ILI9341_BLACK);
  tft.setCursor(4, VERSION_LINE_Y);
  tft.print("CW decod. ");
  tft.print(VERSION);
}

void sendToTFT1(char character)
{
  #define MAX_DECODE_H (SCREEN_WIDTH - 20)
  #define MAX_DECODE_V (DECODE_AREA_Y + DECODE_AREA_HEIGHT - 20)
  posH = posH + 15;
  if (posH > MAX_DECODE_H) {
    posH = 10;
    posV = posV + 20;
  }
  if (posV > MAX_DECODE_V) {
    // Wrap around: clear decode area
    posH = 10;
    posV = DECODE_AREA_Y + 2;
    tft.fillRect(0, DECODE_AREA_Y, SCREEN_WIDTH, DECODE_AREA_HEIGHT, ILI9341_BLACK);
  }
  tft.setFont(Arial_14);
  tft.setTextColor(ILI9341_WHITE, ILI9341_BLACK);
  tft.setCursor(posH, posV);
  tft.print(character);
}

// -------------------------------------------------- sample()  Décodage d'un élément de caractère


boolean sample() {
  // ----- Locals
  int no_tone_ = 0;                                     // Integrator
  int tone_ = 0;                                        // Integrator

  // -------------------------------------------------- check for tone/no_tone

  while (1) {
    if (!CW_In.has_power_value_available()){
      delay(1);
      continue;
    }
    float toneValue = CW_In.get_power_value();
    if (false && Debug) {
      Serial.print(toneValue);                          // décodage de la note par CW_in
      Serial.print("\t");
      Serial.print(Marge);
      Serial.print("\t");
      Serial.println(toneValue > Marge);
    }

    bool isTone;
    if (decAlgo == 1) {
      float v = (decVar == 1) ? sqrtf(toneValue) : toneValue;
      otsu.add(v);
      if (otsu.valid) {
        if (otsu.windows != otsuSeen) {
          otsuSeen = otsu.windows;
          thrEff = (otsuSeen == 1 || oSmooth <= 0.0f) ? otsu.threshold : oSmooth * thrEff + (1.0f - oSmooth) * otsu.threshold;
        }
        isTone = v > thrEff * (1.0f + oMargin);
      } else {
        isTone = normOn ? (toneValue > Marge) : false;
      }
    } else {
      isTone = toneValue > Marge;
    }
    scopeDecision = isTone;

    if (isTone) {
      tone_++;
      Tone = true;
      digitalWrite(LED, HIGH);                                  // LED glows when signal present
      return true;

    } else {                                                       // ----- no_tone
      tone_ = 0;                                                // empty opposite integrator
      no_tone_++;
      Tone = false;                                             // integrate
      digitalWrite(LED, LOW);
      return false;
    }
  }
}


void decode() {
  /////////////////////////////////////////////////
  //  Wait for initial leading_edge
  /////////////////////////////////////////////////

  // ----- Wait for initial leading_edge
  if (!Started && !Measuring && Tone) {                         // initial leading edge detected
    Leading_edge = millis();
    Letter_start = Leading_edge;                                // record first edge... used to detect timeout

    // ----- insert word space
   

    if ((millis() - Trailing_edge) > Reference * 3) {           // detect word end
      if (logOn && !mlOn) {
      Serial.print(' ');
      }                                      // if so insert a space
      //sendToTFT1(' ');
    }

    // ----- now look for a trailing edge
    Started = true;
    Measuring = true;
  }

  /////////////////////////////////////////////////
  //  Wait for trailing_edge
  /////////////////////////////////////////////////

  // ----- Wait for trailing leading_edge
  if (Started && Measuring && !Tone) {                          // trailing edge detected

    // ----- record time of last trailing edge
    Trailing_edge = millis();                                   // needed for detecting word gap

    // ----- calculate tone duration
    Duration = Trailing_edge - Leading_edge;

    // ----- use default reference until we have received both a dot and a dash
    if ((Tone_min < 9999) && (Tone_max > 0) && (Tone_min != Tone_max)) {

      // ---- perform rolling dot/dash averages
      if (Duration < Reference) {

        // ----- we have a dot
        Tone_min = (Tone_min + Duration) / 2;
        Tone_duration[Tone_index] = Tone_min;                    // record average Tone_min tone duration
        Tone_index++;
        Reference = (Tone_min + Tone_max) / 2;

      } else {

        // ----- we have a dash
        Tone_max = (Tone_max + Duration) / 2;
        Tone_duration[Tone_index] = Tone_max;                    // record average Tone_min tone duration
        Tone_index++;
        Reference = (Tone_min + Tone_max) / 2;
      }

    } else {

      // ----- save initial (raw) tones to array

      Tone_duration[Tone_index] = Duration;                       // record tone duration
      Tone_min = min(Tone_min, Tone_duration[Tone_index]);        // needed to calculate reference when decoding
      Tone_max = max(Tone_max, Tone_duration[Tone_index]);
      Tone_index++;
    }

    // ----- now look for a leading edge
    Started = true;
    Measuring = false;
  }

  /////////////////////////////////////////////////
  //  Wait for second and subsequent leading edges
  /////////////////////////////////////////////////


  // ----- measure space duration
  if (Started && !Measuring & Tone) {

    // ----- a leading edge has arrived
    if ((millis() - Trailing_edge) <  Reference) {          // detects gaps between letter elements
      Leading_edge = millis();

      // ----- now look for a trailing edge
      Started = true;
      Measuring = true;
    }
  }

  /////////////////////////////////////////////////
  //  Timeout
  /////////////////////////////////////////////////


  // ----- a leading edge hasn't arrived
  if (Started && !Measuring & !Tone) {

    // ----- timeout
    if ((millis() - Trailing_edge) >  Reference) {

      // ----- calculate new reference
      if (Tone_max != Tone_min) {                          // use old reference if letter is all dots / dashes
        Reference = (Tone_max + Tone_min) / 2;
      }

      // ----- move the pointers
      for (short i = 0; i < Tone_index; i++) {
        (Tone_duration[i] < Reference) ? dot() : dash();
      }

      // ----- print letter
      if (logOn && !mlOn) {
        Serial.print(Symbol[Index]);
      }
      if(Symbol[Index] > 0x20 && !mlOn)                       // print letter to Serial Monitor
      {
        sendToTFT1(Symbol[Index]); 
      }
                                 // print character to TFT display

      // ----- calculate WPM
      WPM = ((Symbol_count - 1) * 1200) / (Trailing_edge - Letter_start);

      // ----- reset pointers
      Index = 63;                                          // reset binary pointers
      Offset = 32;
      Count = 6;

      Tone_index = 0;                                     // reset decoder
      Symbol_count = 0;

      // ----- point to start
      Started = false;
      Measuring = false;
    }
  }
}

// ------------------------------
//   dot()
// ------------------------------
void dot() {

  // ----- we have a dot
  Index -=  Offset;                                       // move the pointer left
  Offset /= 2;                                            // prepare for next move
  Count--;
  Symbol_count += 2;                                      // 1*dot + 1*space

  // ----- error check
  if (Count < 0) {

    Index = 63;                                          // reset  binary pointers
    Offset = 32;
    Count = 6;

    Reference = Start_reference;                         // reset decoder
    Tone_min = 9999L;
    Tone_max = 0L;
    Tone_index = 0;
    Symbol_count = 0;
    if (Debug) {
      Serial.println("error in dot");
    }
    // ----- point to start
    Started = false;
    Measuring = false;
  }
}

// ------------------------------
//   dash()
// ------------------------------
void dash() {

  // ----- we have a dash
  Index +=  Offset;                                       // move pointer right
  Offset /= 2;                                            // prepare for next move
  Count--;
  Symbol_count += 4;                                      // 3*dots + 1*space

  // ----- error check
  if (Count < 0) {

    Index = 63;                                          // reset  binary pointers
    Offset = 32;
    Count = 6;

    Reference = Start_reference;                         // reset decoder
    Tone_min = 9999L;
    Tone_max = 0L;
    Tone_index = 0;
    Symbol_count = 0;
    if (Debug) {
      Serial.println("error in dash");
    }
    // ----- point to start
    Started = false;
    Measuring = false;
  }
}

// Teensy 4.0, 4.1
/*****
  Purpose: To set the I2S frequency

  Parameter list:
    int freq        the frequency to set

  Return value:
    int             the frequency or 0 if too large

*****/
#if 1
int setI2SFreq(int freq) {
  int n1;
  int n2;
  int c0;
  int c2;
  int c1;
  double C;

  if (Debug) {
    Serial.printf("Setting sampling freq to %d\n", freq);
  }
  // PLL between 27*24 = 648MHz und 54*24=1296MHz
  // Fudge to handle 8kHz - El Supremo
  if (freq > 8000) {
    n1 = 4;  //SAI prescaler 4 => (n1*n2) = multiple of 4
  } else {
    n1 = 8;
  }
  n2 = 1 + (24000000 * 27) / (freq * 256 * n1);
  if (n2 > 63) {
    // n2 must fit into a 6-bit field
#ifdef DEBUG
    Serial.printf("ERROR: n2 exceeds 63 - %d\n", n2);
#endif
    return 0;
  }
  C = ((double)freq * 256 * n1 * n2) / 24000000;
  c0 = C;
  c2 = 10000;
  c1 = C * c2 - (c0 * c2);
  set_audioClock(c0, c1, c2, true);
  CCM_CS1CDR = (CCM_CS1CDR & ~(CCM_CS1CDR_SAI1_CLK_PRED_MASK | CCM_CS1CDR_SAI1_CLK_PODF_MASK))
               | CCM_CS1CDR_SAI1_CLK_PRED(n1 - 1)   // &0x07
               | CCM_CS1CDR_SAI1_CLK_PODF(n2 - 1);  // &0x3f

  CCM_CS2CDR = (CCM_CS2CDR & ~(CCM_CS2CDR_SAI2_CLK_PRED_MASK | CCM_CS2CDR_SAI2_CLK_PODF_MASK))
               | CCM_CS2CDR_SAI2_CLK_PRED(n1 - 1)   // &0x07
               | CCM_CS2CDR_SAI2_CLK_PODF(n2 - 1);  // &0x3f)
  return freq;
}
#else
void setI2SFreq(int freq1)                                // merci Franck B.
{
  // PLL between 27*24 = 648MHz und 54*24=1296MHz
  int n1 = 4; //SAI prescaler 4 => (n1*n2) = multiple of 4
  int n2 = 1 + (24000000 * 27) / (freq1 * 256 * n1);
  double C = ((double)freq1 * 256 * n1 * n2) / 24000000;
  int c0 = C;
  int c2 = 10000;
  int c1 = C * c2 - (c0 * c2);
  set_audioClock(c0, c1, c2, true);
  CCM_CS1CDR = (CCM_CS1CDR & ~(CCM_CS1CDR_SAI1_CLK_PRED_MASK | CCM_CS1CDR_SAI1_CLK_PODF_MASK))
       | CCM_CS1CDR_SAI1_CLK_PRED(n1-1)                                // &0x07
       | CCM_CS1CDR_SAI1_CLK_PODF(n2-1);                               // &0x3f
  Serial.printf("SetI2SFreq(%d)\n",freq1);
}
#endif