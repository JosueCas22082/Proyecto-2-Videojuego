/* USER CODE BEGIN Header */
/**
 ******************************************************************************
 * @file  Juego todo podesor         : main.c
 ******************************************************************************
 */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "ili9341.h"
#include "bitmaps.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
typedef enum { DIR_RIGHT=0, DIR_DOWN=1, DIR_LEFT=2, DIR_UP=3 } Direction;

typedef struct {
  uint16_t x, y;     // esquina superior-izquierda del sprite
  Direction dir;
  uint8_t  id;       // 1 = moto1, 2 = moto2
  uint16_t trailColor;
} Sprite;

typedef enum { STATE_MENU=0, STATE_TUTORIAL=1, STATE_GAME=2 } GameState;
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define COLORKEY_RGB565        0x4FE0   // EXACTO del fondo de los bitmaps
#define TRAIL1_COLOR_RGB565    0x07FF   // celeste moto1
#define COLOR_ORANGE_RGB565    0xFC80   // Naranja moto2

#define LCD_W 320
#define LCD_H 240

/* Ajusta a tus bitmaps reales */
#define MOTO_W_HOR 30
#define MOTO_H_HOR 10
#define MOTO_W_VER 10
#define MOTO_H_VER 30
#define MOTO_MAX_W ((MOTO_W_HOR > MOTO_W_VER)? MOTO_W_HOR : MOTO_W_VER)

/* === Velocidad del juego (AJUSTA AQUÍ) ==================== */
static const uint32_t STEP_DELAY_MS = 2;  // ↓ menor = más FPS
static const int16_t  STEP_PIXELS   = 2;  // ↑ mayor = más velocidad
/* ========================================================== */
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
SPI_HandleTypeDef hspi1;

UART_HandleTypeDef huart2;
UART_HandleTypeDef huart3;

/* USER CODE BEGIN PV */
/* Fondos */
extern const uint16_t fondo1[]; // MENÚ
extern const uint16_t fondo2[]; // TUTORIAL
extern const uint16_t fondo3[]; // JUEGO

/* Bitmaps moto1 */
extern const uint16_t moto1derecha[];
extern const uint16_t moto1izquierda[];
extern const uint16_t moto1arriba[];
extern const uint16_t moto1abajo[];

/* Bitmaps moto2 */
extern const uint16_t moto2derecha[];
extern const uint16_t moto2izquierda[];
extern const uint16_t moto2arriba[];
extern const uint16_t moto2abajo[];

/* Estado del juego */
static volatile GameState gState = STATE_MENU;

/* Rastro persistente: 0 sin rastro, 1 rastro m1, 2 rastro m2 (≈76.8 KB) */
static uint8_t trailMask[LCD_H][LCD_W];

/* Jugadores */
static Sprite m1, m2;
static volatile Direction pending_dir1 = DIR_RIGHT;
static volatile Direction pending_dir2 = DIR_LEFT;

/* UART (USART3 con ESP32) */
static volatile uint8_t  rx3_byte = 0;
static volatile char     last_cmd1 = 'S', last_cmd2 = 'S';
static uint8_t           parse_state = 0; // 0: C1, 1: coma, 2: C2, 3: aplicar
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART2_UART_Init(void);
static void MX_SPI1_Init(void);
static void MX_USART3_UART_Init(void);
/* USER CODE BEGIN PFP */
/* === Señales a la Nucleo de audio === */
static inline void AudioLines_AllLow(void);
static inline void AudioLines_Menu(void);
static inline void AudioLines_Game(void);
static inline void AudioLines_Win(void);

/* utilidades base */
static void getSpriteSize(Direction d, uint16_t *w, uint16_t *h);
static const uint16_t* getSpriteBitmap(const Sprite *s);
static inline uint8_t AreOpposite(Direction a, Direction b);

/* fondos */
static inline void DrawFullBackground(const uint16_t *img);

/* MASK / rastro */
static inline void TrailMask_Set(uint16_t x, uint16_t y, uint8_t who);
static inline uint8_t TrailMask_Get(uint16_t x, uint16_t y);
static inline void DrawTrail1x2(uint16_t x, uint16_t y_center, uint16_t color, uint8_t who);
static void RedrawTrailInRegion(uint16_t x, uint16_t y, uint16_t w, uint16_t h);

/* repintado regional (fondo3) */
static void RestoreBackgroundRegion_Game(uint16_t x, uint16_t y, uint16_t w, uint16_t h);
static inline void RestoreAndReapplyTrailRegion(uint16_t x, uint16_t y, uint16_t w, uint16_t h);

/* pivote en la cola */
static inline void GetRearPivot(const Sprite *s, uint16_t *px, uint16_t *py_center);
static inline void PlaceSpriteByRearPivot(Sprite *s, Direction new_dir, uint16_t px, uint16_t py_center);

/* colisiones + fin de ronda */
static inline uint8_t RectsOverlap(uint16_t x1,uint16_t y1,uint16_t w1,uint16_t h1,
                                   uint16_t x2,uint16_t y2,uint16_t w2,uint16_t h2);
static uint8_t CheckCollisionAhead(const Sprite *s, const Sprite *other, int16_t step);
static void EndRound(uint8_t loser_id);

/* dibujo y movimiento */
static void DrawSprite(const Sprite *s);
static void MoveSpriteStep(Sprite *s, const Sprite *other, int16_t step, volatile Direction *pending_dir);

/* estados */
static void ResetTrailMask(void);
static void ResetBikes(void);
static void EnterState(GameState st);

/* helpers UART */
static inline uint8_t is_cmd_char(char c);
static inline Direction dir_from_cmd(char c, Direction fallback);

/* UI mensaje de victoria */
static void FillRect_Slow(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);
static void DrawChar5x7(uint16_t x, uint16_t y, char c, uint16_t fg, uint16_t bg, uint8_t scale);
static uint16_t Text5x7_Width(const char* s, uint8_t scale);
static void DrawString5x7(uint16_t x, uint16_t y, const char* s, uint16_t fg, uint16_t bg, uint8_t scale);
static void DrawCenteredWinnerBox(const char* line1, const char* line2);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* ---- Señales a la Nucleo de audio: 3 líneas (MENU=PA9, GAME=PA8, WIN=PA10) ----
   NOTA: En tu .ioc los labels son AUDIO_MENU_Pin, AUDIO_GAME_Pin y AUDIO_MENUA10_Pin (PA10).
   Convención: la línea "activa" está en 0 lógico; las no activas quedan en 1 lógico.
*/
static inline void AudioLines_AllLow(void){
  HAL_GPIO_WritePin(GPIOA, AUDIO_MENU_Pin | AUDIO_GAME_Pin | AUDIO_MENUA10_Pin, GPIO_PIN_RESET);
}

/* MENÚ: MENU = 0, GAME = 1, WIN = 1 */
static inline void AudioLines_Menu(void){
  HAL_GPIO_WritePin(GPIOA, AUDIO_MENU_Pin, GPIO_PIN_RESET);   // 0 (activa MENÚ)
  HAL_GPIO_WritePin(GPIOA, AUDIO_GAME_Pin | AUDIO_MENUA10_Pin, GPIO_PIN_SET); // 1
}

/* JUEGO: GAME = 0, MENU = 1, WIN = 1 */
static inline void AudioLines_Game(void){
  HAL_GPIO_WritePin(GPIOA, AUDIO_GAME_Pin, GPIO_PIN_RESET);   // 0 (activa JUEGO)
  HAL_GPIO_WritePin(GPIOA, AUDIO_MENU_Pin | AUDIO_MENUA10_Pin, GPIO_PIN_SET); // 1
}

/* VICTORIA: WIN = 0, MENU = 1, GAME = 1 */
static inline void AudioLines_Win(void){
  HAL_GPIO_WritePin(GPIOA, AUDIO_MENUA10_Pin, GPIO_PIN_RESET);   // 0 (activa VICTORIA)
  HAL_GPIO_WritePin(GPIOA, AUDIO_MENU_Pin | AUDIO_GAME_Pin, GPIO_PIN_SET); // 1
}

/* ---------- utilidades base ---------- */
static void getSpriteSize(Direction d, uint16_t *w, uint16_t *h)
{
  if (d==DIR_RIGHT || d==DIR_LEFT) { *w = MOTO_W_HOR; *h = MOTO_H_HOR; }
  else                              { *w = MOTO_W_VER; *h = MOTO_H_VER; }
}
static const uint16_t* getSpriteBitmap(const Sprite *s)
{
  if (s->id == 1) {
    switch (s->dir) {
      case DIR_RIGHT: return moto1derecha;
      case DIR_LEFT:  return moto1izquierda;
      case DIR_UP:    return moto1arriba;
      case DIR_DOWN:  return moto1abajo;
      default:        return moto1derecha;
    }
  } else { // id == 2
    switch (s->dir) {
      case DIR_RIGHT: return moto2derecha;
      case DIR_LEFT:  return moto2izquierda;
      case DIR_UP:    return moto2arriba;
      case DIR_DOWN:  return moto2abajo;
      default:        return moto2derecha;
    }
  }
}
static inline uint8_t AreOpposite(Direction a, Direction b)
{
  return ((a==DIR_RIGHT && b==DIR_LEFT)  ||
          (a==DIR_LEFT  && b==DIR_RIGHT) ||
          (a==DIR_UP    && b==DIR_DOWN)  ||
          (a==DIR_DOWN  && b==DIR_UP));
}

/* ---------- fondos ---------- */
static inline void DrawFullBackground(const uint16_t *img)
{
  LCD_Bitmap(0, 0, LCD_W, LCD_H, img);
}

/* ---------- MASK / rastro ---------- */
static inline void TrailMask_Set(uint16_t x, uint16_t y, uint8_t who)
{
  if (x < LCD_W && y < LCD_H) trailMask[y][x] = who;  // 0,1,2
}
static inline uint8_t TrailMask_Get(uint16_t x, uint16_t y)
{
  return (x < LCD_W && y < LCD_H) ? trailMask[y][x] : 0;
}
static inline void DrawTrail1x2(uint16_t x, uint16_t y_center, uint16_t color, uint8_t who)
{
  if (x >= LCD_W) return;
  if (y_center == 0) y_center = 1;
  if (y_center > LCD_H-1) y_center = LCD_H-1;

  uint16_t col[2] = {color, color};
  LCD_Bitmap(x, (uint16_t)(y_center-1), 1, 2, col);
  TrailMask_Set(x, (uint16_t)(y_center-1), who);
  TrailMask_Set(x, (uint16_t)(y_center),   who);
}
static void RedrawTrailInRegion(uint16_t x, uint16_t y, uint16_t w, uint16_t h)
{
  if (x >= LCD_W || y >= LCD_H) return;
  if (x + w > LCD_W) w = LCD_W - x;
  if (y + h > LCD_H) h = LCD_H - y;

  for (uint16_t yy=y; yy<(uint16_t)(y+h); yy++) {
    for (uint16_t xx=x; xx<(uint16_t)(x+w); xx++) {
      uint8_t who = TrailMask_Get(xx, yy);
      if (who) {
        uint16_t p = (who==1) ? TRAIL1_COLOR_RGB565 : COLOR_ORANGE_RGB565;
        LCD_Bitmap(xx, yy, 1, 1, &p);
      }
    }
  }
}

/* ---------- repintado regional sobre fondo3 ---------- */
static void RestoreBackgroundRegion_Game(uint16_t x, uint16_t y, uint16_t w, uint16_t h)
{
  if (x >= LCD_W || y >= LCD_H) return;
  if (x + w > LCD_W) w = LCD_W - x;
  if (y + h > LCD_H) h = LCD_H - y;

  uint16_t rowbuf[MOTO_MAX_W];
  for (uint16_t r=0; r<h; r++) {
    uint32_t base = (uint32_t)(y + r) * LCD_W + x;
    for (uint16_t c=0; c<w; c++) rowbuf[c] = fondo3[base + c];
    LCD_Bitmap(x, (uint16_t)(y + r), w, 1, rowbuf);
  }
}
static inline void RestoreAndReapplyTrailRegion(uint16_t x, uint16_t y, uint16_t w, uint16_t h)
{
  RestoreBackgroundRegion_Game(x, y, w, h);
  RedrawTrailInRegion(x, y, w, h);
}

/* ---------- pivote en la cola ---------- */
static inline void GetRearPivot(const Sprite *s, uint16_t *px, uint16_t *py_center)
{
  uint16_t w,h; getSpriteSize(s->dir, &w, &h);
  switch (s->dir) {
    case DIR_RIGHT: *px = s->x;              *py_center = s->y + h/2; break;      // borde izq
    case DIR_LEFT:  *px = s->x + w - 1;      *py_center = s->y + h/2; break;      // borde der
    case DIR_DOWN:  *px = s->x + w/2;        *py_center = s->y;        break;     // borde sup
    case DIR_UP:    *px = s->x + w/2;        *py_center = s->y + h - 1; break;    // borde inf
  }
}
static inline void PlaceSpriteByRearPivot(Sprite *s, Direction new_dir, uint16_t px, uint16_t py_center)
{
  uint16_t w,h;
  switch (new_dir) {
    case DIR_RIGHT: w=MOTO_W_HOR; h=MOTO_H_HOR; s->x=px;                        s->y=(py_center>=h/2)?(py_center-h/2):0; break;
    case DIR_LEFT:  w=MOTO_W_HOR; h=MOTO_H_HOR; s->x=(px>=(w-1))?(px-(w-1)):0;  s->y=(py_center>=h/2)?(py_center-h/2):0; break;
    case DIR_DOWN:  w=MOTO_W_VER; h=MOTO_H_VER; s->x=(px>=w/2)?(px-w/2):0;      s->y=py_center;                          break;
    case DIR_UP:    w=MOTO_W_VER; h=MOTO_H_VER; s->x=(px>=w/2)?(px-w/2):0;      s->y=(py_center>=(h-1))?(py_center-(h-1)):0; break;
  }
  getSpriteSize(new_dir, &w, &h);
  if (s->x + w > LCD_W) s->x = LCD_W - w;
  if (s->y + h > LCD_H) s->y = LCD_H - h;
}

/* ---------- colisiones ---------- */
static inline uint8_t RectsOverlap(uint16_t x1,uint16_t y1,uint16_t w1,uint16_t h1,
                                   uint16_t x2,uint16_t y2,uint16_t w2,uint16_t h2)
{
  return !( (x1 + w1 <= x2) || (x2 + w2 <= x1) ||
            (y1 + h1 <= y2) || (y2 + h1 <= y1) ); // (pequeño fix en condición)
}

/* Regresa: 0 = sin choque, 1 o 2 = perdedor (s toca algo), 3 = empate frontal */
static uint8_t CheckCollisionAhead(const Sprite *s, const Sprite *other, int16_t step)
{
  if (step <= 0) step = 1;

  uint16_t w,h;
  getSpriteSize(s->dir, &w, &h);

  /* Grosor de la franja frontal: aumentar si usas STEP_PIXELS grande */
  const int32_t TH = 2;  // grosor extra ±TH alrededor de la arista

  for (int16_t i = 1; i <= step; i++) {
    int32_t sx = (int32_t)s->x;
    int32_t sy = (int32_t)s->y;

    if (s->dir == DIR_RIGHT) {
      int32_t cx = sx + (int32_t)w - 1 + i;
      int32_t y0 = sy - TH;
      int32_t y1 = sy + (int32_t)h - 1 + TH;
      for (int32_t yy = y0; yy <= y1; yy++) {
        if (cx < 0 || cx >= (int32_t)LCD_W || yy < 0 || yy >= (int32_t)LCD_H) return s->id;
        if (TrailMask_Get((uint16_t)cx, (uint16_t)yy)) return s->id;
      }
    }
    else if (s->dir == DIR_LEFT) {
      int32_t cx = sx - i;
      int32_t y0 = sy - TH;
      int32_t y1 = sy + (int32_t)h - 1 + TH;
      for (int32_t yy = y0; yy <= y1; yy++) {
        if (cx < 0 || cx >= (int32_t)LCD_W || yy < 0 || yy >= (int32_t)LCD_H) return s->id;
        if (TrailMask_Get((uint16_t)cx, (uint16_t)yy)) return s->id;
      }
    }
    else if (s->dir == DIR_DOWN) {
      int32_t cy = sy + (int32_t)h - 1 + i;
      int32_t x0 = sx - TH;
      int32_t x1 = sx + (int32_t)w - 1 + TH;
      for (int32_t xx = x0; xx <= x1; xx++) {
        if (xx < 0 || xx >= (int32_t)LCD_W || cy < 0 || cy >= (int32_t)LCD_H) return s->id;
        if (TrailMask_Get((uint16_t)xx, (uint16_t)cy)) return s->id;
      }
    }
    else { /* DIR_UP */
      int32_t cy = sy - i;
      int32_t x0 = sx - TH;
      int32_t x1 = sx + (int32_t)w - 1 + TH;
      for (int32_t xx = x0; xx <= x1; xx++) {
        if (xx < 0 || xx >= (int32_t)LCD_W || cy < 0 || cy >= (int32_t)LCD_H) return s->id;
        if (TrailMask_Get((uint16_t)xx, (uint16_t)cy)) return s->id;
      }
    }
  }

  /* Posición final (rect-rect + límites) */
  int32_t nx = (int32_t)s->x;
  int32_t ny = (int32_t)s->y;
  switch (s->dir) {
    case DIR_RIGHT: nx += step; break;
    case DIR_LEFT:  nx -= step; break;
    case DIR_DOWN:  ny += step; break;
    default:        ny -= step; break;
  }

  uint16_t w1,h1,w2,h2;
  getSpriteSize(s->dir,  &w1, &h1);
  getSpriteSize(other->dir,&w2, &h2);

  if (nx < 0 || ny < 0 || nx + (int32_t)w1 > (int32_t)LCD_W || ny + (int32_t)h1 > (int32_t)LCD_H) {
    return s->id;  // pared
  }

  if (RectsOverlap((uint16_t)nx, (uint16_t)ny, w1, h1, other->x, other->y, w2, h2)) {
    return 3; // empate frontal
  }

  return 0;
}


/* ====== UI: cartel de ganador (fuente 5x7 mínima) ====== */
static void FillRect_Slow(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color) {
  if (x >= LCD_W || y >= LCD_H) return;
  if (x + w > LCD_W) w = LCD_W - x;
  if (y + h > LCD_H) h = LCD_H - y;
  for (uint16_t yy=y; yy<(uint16_t)(y+h); yy++) {
    for (uint16_t xx=x; xx<(uint16_t)(x+w); xx++) {
      LCD_Bitmap(xx, yy, 1, 1, &color); // poco eficiente, se usa solo al final de ronda
    }
  }
}

/* Fuente 5x7: caracteres usados */
static const uint8_t FONT5x7[][5] = {
/* ' ' */ {0x00,0x00,0x00,0x00,0x00},
/* '1' */ {0x00,0x02,0x1F,0x00,0x00},
/* '2' */ {0x12,0x19,0x15,0x13,0x00},
/* 'A' */ {0x1E,0x05,0x05,0x1E,0x00},
/* 'D' */ {0x1F,0x11,0x11,0x0E,0x00},
/* 'E' */ {0x1F,0x15,0x15,0x11,0x00},
/* 'G' */ {0x3E,0x41,0x49,0x49,0x7A},
/* 'H' */ {0x1F,0x04,0x04,0x1F,0x00},
/* 'J' */ {0x08,0x10,0x10,0x0F,0x00},
/* 'L' */ {0x1F,0x01,0x01,0x01,0x00},
/* 'M' */ {0xFE,0x0E,0x10,0x0E,0xFE},
/* 'N' */ {0x7F,0x07,0x1C,0x70,0x7F},
/* 'O' */ {0x0E,0x11,0x11,0x0E,0x00},
/* 'P' */ {0x1F,0x05,0x05,0x02,0x00},
/* 'R' */ {0x1F,0x05,0x0D,0x12,0x00},
/* 'T' */ {0x01,0x01,0x1F,0x01,0x01},
/* 'U' */ {0x0F,0x10,0x10,0x0F,0x00},
/* 'Y' */ {0x03,0x04,0x18,0x04,0x03},
};

static int FontIndex(char c) {
  if (c==' ') return 0;
  if (c=='1') return 1;
  if (c=='2') return 2;
  if (c=='A') return 3;
  if (c=='D') return 4;
  if (c=='E') return 5;
  if (c=='G') return 6;
  if (c=='H') return 7;
  if (c=='J') return 8;
  if (c=='L') return 9;
  if (c=='M') return 10;
  if (c=='N') return 11;
  if (c=='O') return 12;
  if (c=='P') return 13;
  if (c=='R') return 14;
  if (c=='T') return 15;
  if (c=='U') return 16;
  if (c=='Y') return 17;
  return -1;
}

static void DrawChar5x7(uint16_t x, uint16_t y, char c, uint16_t fg, uint16_t bg, uint8_t scale) {
  if (c>='a' && c<='z') c = (char)(c - 32);
  int idx = FontIndex(c);
  uint8_t colbits;
  for (int cx=0; cx<5; cx++) {
    colbits = (idx>=0)? FONT5x7[idx][cx] : 0x00;
    for (int cy=0; cy<7; cy++) {
      uint16_t color = (colbits & (1<<cy)) ? fg : bg;
      if (scale<=1) {
        LCD_Bitmap((uint16_t)(x+cx), (uint16_t)(y+cy), 1, 1, &color);
      } else {
        FillRect_Slow((uint16_t)(x+cx*scale), (uint16_t)(y+cy*scale), scale, scale, color);
      }
    }
  }
}

static uint16_t Text5x7_Width(const char* s, uint8_t scale) {
  uint16_t n=0; while (*s) { n++; s++; }
  if (n==0) return 0;
  return (uint16_t)(n*(5+1)*scale - 1*scale);
}

static void DrawString5x7(uint16_t x, uint16_t y, const char* s, uint16_t fg, uint16_t bg, uint8_t scale) {
  uint16_t cx = x;
  while (*s) {
    DrawChar5x7(cx, y, *s, fg, bg, scale);
    cx += (uint16_t)((5+1)*scale);
    s++;
  }
}

static void DrawCenteredWinnerBox(const char* line1, const char* line2) {
  const uint8_t scale = 2; // 5x7 -> 10x14
  uint16_t w1 = Text5x7_Width(line1, scale);
  uint16_t w2 = Text5x7_Width(line2, scale);
  uint16_t wmax = (w1 > w2) ? w1 : w2;
  uint16_t box_w = (uint16_t)(wmax + 20);
  uint16_t box_h = (uint16_t)(14*2 + 20); // dos lineas

  uint16_t bx = (LCD_W > box_w) ? (LCD_W - box_w)/2 : 0;
  uint16_t by = (LCD_H > box_h) ? (LCD_H - box_h)/2 : 0;

  const uint16_t BOX_BG = 0x0000;   // negro
  const uint16_t FG     = 0xFFFF;   // blanco
  FillRect_Slow(bx, by, box_w, box_h, BOX_BG);

  uint16_t l1x = (uint16_t)(bx + (box_w - w1)/2);
  uint16_t l2x = (uint16_t)(bx + (box_w - w2)/2);
  uint16_t l1y = (uint16_t)(by + 6);
  uint16_t l2y = (uint16_t)(by + 6 + 14 + 6);

  DrawString5x7(l1x, l1y, line1, FG, BOX_BG, scale);
  DrawString5x7(l2x, l2y, line2, FG, BOX_BG, scale);
}

/* ---------- fin de ronda: muestra ganador, espera 5s y vuelve a menú ---------- */
static void EndRound(uint8_t loser_id)
{
  /* Señaliza VICTORIA a la Nucleo de audio (WIN = 0, las otras = 1) */
  AudioLines_Win();

  const char* l2 = "HA GANADO";
  char l1[20] = {0};

  if (loser_id == 1) {               // perdió J1 -> gana J2
    const char *s = "JUGADOR 2";
    for (int i=0; s[i]!=0 && i<19; ++i) l1[i] = s[i];
  } else if (loser_id == 2) {        // perdió J2 -> gana J1
    const char *s = "JUGADOR 1";
    for (int i=0; s[i]!=0 && i<19; ++i) l1[i] = s[i];
  } else {                           // empate frontal
    const char *s = "EMPATE";
    for (int i=0; s[i]!=0 && i<19; ++i) l1[i] = s[i];
    l2 = " ";
  }

  DrawCenteredWinnerBox(l1, l2);
  HAL_Delay(5000);
  EnterState(STATE_MENU);   // vuelve a MENÚ (MENU = 0)
}

/* ---------- dibujo y movimiento ---------- */
static void DrawSprite(const Sprite *s)
{
  uint16_t w,h; getSpriteSize(s->dir, &w, &h);
  const uint16_t *bmp = getSpriteBitmap(s);
  LCD_BitmapTransparent(s->x, s->y, w, h, bmp, COLORKEY_RGB565);
}

static void MoveSpriteStep(Sprite *s, const Sprite *other, int16_t step, volatile Direction *pending_dir)
{
  if (step <= 0) step = 1;

  uint16_t w,h; getSpriteSize(s->dir, &w, &h);
  uint16_t px = s->x, py = s->y;
  Direction prev_dir = s->dir;

  /* Giro */
  if (s->dir != *pending_dir) {
    uint16_t piv_x, piv_yc; GetRearPivot(s, &piv_x, &piv_yc);

    uint16_t rw = (prev_dir==DIR_LEFT||prev_dir==DIR_RIGHT)? MOTO_W_HOR : MOTO_W_VER;
    uint16_t rh = (prev_dir==DIR_LEFT||prev_dir==DIR_RIGHT)? MOTO_H_HOR : MOTO_H_VER;
    RestoreAndReapplyTrailRegion(px, py, rw, rh);

    DrawTrail1x2(piv_x, piv_yc, s->trailColor, s->id);
    s->dir = *pending_dir;
    PlaceSpriteByRearPivot(s, s->dir, piv_x, piv_yc);

    /* chequeo inmediato tras el giro */
    if (CheckCollisionAhead(s, other, 1)) {
      EndRound(s->id);
      return;
    }

    DrawSprite(s);
    return;
  }

  /* Chequeo previo de choque en este paso */
  uint8_t col = CheckCollisionAhead(s, other, step);
  if (col != 0) {
    EndRound(col == 3 ? 0 : col); // 0 = empate
    return;
  }

  /* Avance */
  switch (s->dir) {
    case DIR_RIGHT: s->x = ((int32_t)s->x + step + w <= LCD_W)? s->x + step : (LCD_W - w); break;
    case DIR_LEFT:  s->x = ((int32_t)s->x >= step)? s->x - step : 0;                       break;
    case DIR_DOWN:  s->y = ((int32_t)s->y + step + h <= LCD_H)? s->y + step : (LCD_H - h); break;
    case DIR_UP:    s->y = ((int32_t)s->y >= step)? s->y - step : 0;                       break;
  }

  /* Limpiar franja expuesta y reponer rastro */
  switch (s->dir) {
    case DIR_RIGHT: RestoreAndReapplyTrailRegion(px,                     py,                    (uint16_t)step, h); break;
    case DIR_LEFT:  RestoreAndReapplyTrailRegion((uint16_t)(px + w - step), py,                 (uint16_t)step, h); break;
    case DIR_DOWN:  RestoreAndReapplyTrailRegion(px,                     py,                    w,            (uint16_t)step); break;
    case DIR_UP:    RestoreAndReapplyTrailRegion(px,        (uint16_t)(py + h - step),         w,            (uint16_t)step); break;
  }

  /* Dibujo */
  DrawSprite(s);

  /* Trazo rastro 1×2 */
  uint16_t cy = s->y + h/2;
  if (s->dir==DIR_RIGHT)      for (uint16_t i=0; i<(uint16_t)step; i++) DrawTrail1x2((uint16_t)(px + i),           cy, s->trailColor, s->id);
  else if (s->dir==DIR_LEFT)  for (uint16_t i=0; i<(uint16_t)step; i++) DrawTrail1x2((uint16_t)(px + w - 1 - i),   cy, s->trailColor, s->id);
  else if (s->dir==DIR_DOWN){ uint16_t cx = s->x + w/2; for (uint16_t i=0; i<(uint16_t)step; i++) DrawTrail1x2(cx, (uint16_t)(py + i), s->trailColor, s->id); }
  else /* DIR_UP */          { uint16_t cx = s->x + w/2; for (uint16_t i=0; i<(uint16_t)step; i++) DrawTrail1x2(cx, (uint16_t)(py + h - 1 - i), s->trailColor, s->id); }
}

/* ---------- estados ---------- */
static void ResetTrailMask(void)
{
  for (uint16_t y=0; y<LCD_H; y++) for (uint16_t x=0; x<LCD_W; x++) trailMask[y][x]=0;
}
static void ResetBikes(void)
{
  /* moto1 a la izquierda, rumbo derecha */
  m1.x = 20; m1.y = 20; m1.dir = DIR_RIGHT; m1.id = 1; m1.trailColor = TRAIL1_COLOR_RGB565;
  pending_dir1 = m1.dir;

  /* moto2 a la derecha, rumbo izquierda */
  uint16_t w2,h2; getSpriteSize(DIR_LEFT, &w2, &h2);
  m2.x = (LCD_W - w2 - 20); m2.y = LCD_H - h2 - 20; m2.dir = DIR_LEFT; m2.id = 2; m2.trailColor = COLOR_ORANGE_RGB565;
  pending_dir2 = m2.dir;
}
static void EnterState(GameState st)
{
  gState = st;
  switch (st) {
    case STATE_MENU:
      LCD_Clear(0x0000);
      DrawFullBackground(fondo1);
      AudioLines_Menu();      // MENU = 0, GAME = 1, WIN = 1
      break;

    case STATE_TUTORIAL:
      LCD_Clear(0x0000);
      DrawFullBackground(fondo2);
      AudioLines_Menu();      // Tutorial se comporta como Menú
      break;

    case STATE_GAME:
      LCD_Clear(0x0000);
      DrawFullBackground(fondo3);
      ResetTrailMask();
      ResetBikes();
      DrawSprite(&m1);
      DrawSprite(&m2);
      AudioLines_Game();      // GAME = 0, MENU = 1, WIN = 1
      break;
  }
}

/* ---------- helpers UART ---------- */
static inline uint8_t is_cmd_char(char c)
{
  return (c=='U'||c=='u'||c=='D'||c=='d'||c=='L'||c=='l'||c=='R'||c=='r'||c=='S'||c=='s');
}
static inline Direction dir_from_cmd(char c, Direction fallback)
{
  if (c=='U'||c=='u') return DIR_UP;
  if (c=='D'||c=='d') return DIR_DOWN;
  if (c=='L'||c=='l') return DIR_LEFT;
  if (c=='R'||c=='r') return DIR_RIGHT;
  return fallback; // 'S' u otro
}

/* ---------- UART RX: parser "C1,C2" ---------- */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART3) {
    char c = (char)rx3_byte;

    if (gState != STATE_GAME) {
      if (c=='L'||c=='l'||c=='R'||c=='r') {
        if (gState==STATE_MENU)          EnterState(STATE_TUTORIAL);
        else if (gState==STATE_TUTORIAL) EnterState(STATE_MENU);
      } else if (c=='U'||c=='u'||c=='D'||c=='d') {
        EnterState(STATE_GAME);
      }
    } else {
      switch (parse_state) {
        case 0: if (is_cmd_char(c)) { last_cmd1 = (char)((c>='a'&&c<='z')? c-32 : c); parse_state = 1; } break;
        case 1: if (c == ',') { parse_state = 2; }
                else if (is_cmd_char(c)) { last_cmd1 = (char)((c>='a'&&c<='z')? c-32 : c); }
                else { parse_state = 0; } break;
        case 2: if (is_cmd_char(c)) { last_cmd2 = (char)((c>='a'&&c<='z')? c-32 : c); parse_state = 3; }
                else { parse_state = 0; } break;
        case 3:
        default:
          if (last_cmd1!='S') {
            Direction d1 = dir_from_cmd(last_cmd1, m1.dir);
            if (!AreOpposite(m1.dir, d1)) pending_dir1 = d1;
          }
          if (last_cmd2!='S') {
            Direction d2 = dir_from_cmd(last_cmd2, m2.dir);
            if (!AreOpposite(m2.dir, d2)) pending_dir2 = d2;
          }
          parse_state = 0;
          break;
      }
    }

    HAL_UART_Receive_IT(&huart3, (uint8_t*)&rx3_byte, 1);
  }
}
/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_USART2_UART_Init();
  MX_SPI1_Init();
  MX_USART3_UART_Init();
  /* USER CODE BEGIN 2 */
  LCD_Init();

  /* Arranque: puedes dejar todo LOW y luego el estado pondrá su patrón */
  AudioLines_AllLow();
  EnterState(STATE_MENU);

  HAL_UART_Receive_IT(&huart3, (uint8_t*)&rx3_byte, 1);

  /* (Opcional) Silenciar warnings si no usas aún estas constantes/funciones */
  (void)STEP_DELAY_MS;
  (void)STEP_PIXELS;
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    uint32_t last_step_ms = HAL_GetTick();

    while (1)
    {
      /* USER CODE END WHILE */

      /* USER CODE BEGIN 3 */
      if (gState == STATE_GAME) {
        uint32_t now = HAL_GetTick();
        if ((now - last_step_ms) >= STEP_DELAY_MS) {
          last_step_ms = now;

          // Mueve moto1 y revisa si la ronda terminó
          MoveSpriteStep(&m1, &m2, STEP_PIXELS, &pending_dir1);

          // Si todavía estamos en juego, mueve moto2
          if (gState == STATE_GAME) {
            MoveSpriteStep(&m2, &m1, STEP_PIXELS, &pending_dir2);
          }
        }
      }
    }
    /* USER CODE END 3 */
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE3);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = 16;
  RCC_OscInitStruct.PLL.PLLN = 336;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV4;
  RCC_OscInitStruct.PLL.PLLQ = 2;
  RCC_OscInitStruct.PLL.PLLR = 2;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief SPI1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_SPI1_Init(void)
{

  /* USER CODE BEGIN SPI1_Init 0 */

  /* USER CODE END SPI1_Init 0 */

  /* USER CODE BEGIN SPI1_Init 1 */

  /* USER CODE END SPI1_Init 1 */
  /* SPI1 parameter configuration*/
  hspi1.Instance = SPI1;
  hspi1.Init.Mode = SPI_MODE_MASTER;
  hspi1.Init.Direction = SPI_DIRECTION_2LINES;
  hspi1.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi1.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi1.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi1.Init.NSS = SPI_NSS_SOFT;
  hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_2;
  hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi1.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi1.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi1.Init.CRCPolynomial = 10;
  if (HAL_SPI_Init(&hspi1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN SPI1_Init 2 */

  /* USER CODE END SPI1_Init 2 */

}

/**
  * @brief USART2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART2_UART_Init(void)
{

  /* USER CODE BEGIN USART2_Init 0 */

  /* USER CODE END USART2_Init 0 */

  /* USER CODE BEGIN USART2_Init 1 */

  /* USER CODE END USART2_Init 1 */
  huart2.Instance = USART2;
  huart2.Init.BaudRate = 115200;
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART2_Init 2 */

  /* USER CODE END USART2_Init 2 */

}

/**
  * @brief USART3 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART3_UART_Init(void)
{

  /* USER CODE BEGIN USART3_Init 0 */

  /* USER CODE END USART3_Init 0 */

  /* USER CODE BEGIN USART3_Init 1 */

  /* USER CODE END USART3_Init 1 */
  huart3.Instance = USART3;
  huart3.Init.BaudRate = 115200;
  huart3.Init.WordLength = UART_WORDLENGTH_8B;
  huart3.Init.StopBits = UART_STOPBITS_1;
  huart3.Init.Parity = UART_PARITY_NONE;
  huart3.Init.Mode = UART_MODE_TX_RX;
  huart3.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart3.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart3) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART3_Init 2 */

  /* USER CODE END USART3_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(LCD_RESET_GPIO_Port, LCD_RESET_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOA, LCD_DC_Pin|AUDIO_GAME_Pin|AUDIO_MENU_Pin|AUDIO_MENUA10_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOB, LCD_CS_Pin|SD_CS_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin : B1_Pin */
  GPIO_InitStruct.Pin = B1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(B1_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : LCD_RESET_Pin */
  GPIO_InitStruct.Pin = LCD_RESET_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_MEDIUM;
  HAL_GPIO_Init(LCD_RESET_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : LCD_DC_Pin AUDIO_MENUA10_Pin */
  GPIO_InitStruct.Pin = LCD_DC_Pin|AUDIO_MENUA10_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_MEDIUM;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pins : LCD_CS_Pin SD_CS_Pin */
  GPIO_InitStruct.Pin = LCD_CS_Pin|SD_CS_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_MEDIUM;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /*Configure GPIO pins : AUDIO_GAME_Pin AUDIO_MENU_Pin */
  GPIO_InitStruct.Pin = AUDIO_GAME_Pin|AUDIO_MENU_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}

#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
