/* USER CODE BEGIN Header */
/**
 ******************************************************************************
 * @file           : main.c
 * @brief          : Main program body
 ******************************************************************************
 * @attention
 *
 * Copyright (c) 2026 STMicroelectronics.
 * All rights reserved.
 *
 * This software is licensed under terms that can be found in the LICENSE file
 * in the root directory of this software component.
 * If no LICENSE file comes with this software, it is provided AS-IS.
 *
 ******************************************************************************
 */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "buzzer.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

#include "stopwatch.h"

#include "Adafruit_ST7735_API.h"
#include "field_optimized.h"
#include "hole_optimized.h"
#include "greenmole_optimized.h"
#include "redmole_optimized.h"
#include "yellowmole_optimized.h"
#include "bluemole_optimized.h"
#include "goldmole_optimized.h"
#include "Adafruit_ST7735_Macros.h"
#include "Adafruit_ST77xx_Macros.h"
#include "Adafruit_TFTShield18_API.h"
#include "Adafruit_TFTShield18_Macros.h"
#include "dwt_module.h"
#include "stm32h5xx_hal.h"

#include "stm32h5xx_hal_tim.h"

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* ===== GUITAR HERO GAME STATES ===== */

typedef enum {
  GH_WELCOME,
  GH_COUNTDOWN,
  GH_PLAYING,
  GH_PLAYING_READY,
  GH_WIN,
  GH_LOSE
} GuitarHeroState;

// Structure for individual falling notes
typedef struct {
  int lane;
  int y;
  int active;
  int hit;
} GuitarHeroNote;

/* ===== WHACK-A-MOLE GAME STATES ===== */

typedef enum {
    WM_WELCOME,
    WM_COUNTDOWN,
    WM_WAITING,
    WM_HOLE,
    WM_MOLE,
    WM_RESULTS
} WhackAMoleState;

/* ===== MOLE COLORS ===== */

typedef enum {
    MOLE_RED = 0,
    MOLE_GREEN = 1,
    MOLE_YELLOW = 2,
    MOLE_BLUE = 3,
    MOLE_GOLD = 4
} MoleColor;

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

#define WM_GAME_DURATION_TICKS 6000  // 60 seconds
#define WM_SELECT_HOLD_TICKS 100    // 1 second hold

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

COM_InitTypeDef BspCOMInit;

I2C_HandleTypeDef hi2c1;
DMA_HandleTypeDef handle_GPDMA1_Channel6;
DMA_HandleTypeDef handle_GPDMA1_Channel5;

RNG_HandleTypeDef hrng;

SPI_HandleTypeDef hspi2;
DMA_HandleTypeDef handle_GPDMA1_Channel7;

TIM_HandleTypeDef htim1;
ADC_HandleTypeDef hadc1;

/* USER CODE BEGIN PV */

Buzzer gameBuzzer = {.buzzerTimerHandle = &htim1,
                     .buzzerChannel = TIM_CHANNEL_1,
                     .currBuzzerState = false};

/* ===== GUITAR HERO VARIABLES ===== */

GuitarHeroState ghState = GH_WELCOME;
uint32_t ghStateStartTime = 0;
int lastCountdownNumber = -1;
int previousSelect = 0;

int ghScore = 0;
int ghMisses = 0;

uint32_t lastMoveTime = 0;
int previousButton = -1;
uint32_t lastGameTick = 0;

#define MAX_ACTIVE_NOTES 12

GuitarHeroNote activeNotes[MAX_ACTIVE_NOTES] = {0};

uint32_t lastSpawnTime = 0;
int spawnIndex = 0;

// Automatic music variables
int musicIndex = 0;
uint32_t lastMusicTime = 0;
uint32_t musicStartTime = 0;
int musicPlaying = 0;

// Guitar Hero note sequence
// 0 = GREEN, 1 = RED, 2 = YELLOW, 3 = BLUE
const int ghNoteSequence[28] = {0, 0, 1, 2, 1, 0, 3, 2, 1, 1, 0, 2, 3, 2,
                                0, 1, 2, 2, 3, 1, 0, 3, 2, 1, 0, 1, 2, 3};

// Song tempo
#define SONG_BPM 123
#define BEAT_MS (60000 / SONG_BPM)
#define BEAT_TICKS (BEAT_MS / 10)
#define NOTE_TRAVEL_TICKS (BEAT_TICKS * 4)
#define NOTE_MOVE_TICKS (NOTE_TRAVEL_TICKS / 40)

// Original rhythm pattern in half-beat units
const int ghNoteDuration[28] = {2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 1, 1,
                                2, 1, 1, 2, 2, 1, 1, 1, 1, 2, 2, 2, 2, 4};
/* ===== WHACK-A-MOLE VARIABLES ===== */

WhackAMoleState wmState = WM_WELCOME;

// Game statistics
int wmScore = 0;
int wmHighScore = 0;
int wmHits = 0;
int wmMisses = 0;
int wmCombo = 0;

// Top 5 leaderboard (RAM only)
#define WM_LEADERBOARD_SIZE 5

int wmHighScores[WM_LEADERBOARD_SIZE] = {0, 0, 0, 0, 0};

// Difficulty selection
int wmDifficulty = 1;
int wmDisplayedDifficulty = -1;

// Current mole information
#define MAX_MOLES 5

typedef struct {
    int active;
    MoleColor color;
    int holePosition;
    int x;
    int y;
    int requiredButton;
    uint32_t spawnTime;
} ActiveMole;

ActiveMole activeMoles[MAX_MOLES] = {0};

int previousHoleByColor[5] = {-1, -1, -1, -1, -1};

int moleX = 0;
int moleY = 0;
int goldButton = -1;

// Game timing
uint32_t wmStateStartTime = 0;
uint32_t wmGameStartTime = 0;
uint32_t lastGoldSpawnTime = 0;
uint32_t lastRegularSpawnTime = 0;

// SELECT button hold tracking
uint32_t wmSelectPressStartTime = 0;
int wmSelectHoldHandled = 0;

// Countdown display tracking
int wmLastDisplayedSeconds = -1;

// Scoring constants
#define NORMAL_MOLE_POINTS 10
#define GOLD_MOLE_POINTS 50
#define COMBO_REQUIREMENT 5
#define COMBO_MULTIPLIER 3

// Golden mole spawn chance
#define GOLD_MOLE_CHANCE 5

/* ===== DIFFICULTY SETTINGS ===== */

const int wmColorCount[3] = {2, 3, 4};

const uint32_t wmWaitTicks[3] = {250, 150, 75};

const uint32_t wmHoleTicks[3] = {50, 35, 25};

const uint32_t wmMoleTicks[3] = {450, 200, 125};

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MPU_Config(void);
static void MX_GPIO_Init(void);
static void MX_GPDMA1_Init(void);
static void MX_I2C1_Init(void);
static void MX_ICACHE_Init(void);
static void MX_SPI2_Init(void);
static void MX_RNG_Init(void);
static void MX_TIM1_Init(void);
static void MX_ADC1_Init(void);
uint32_t readPotentiometer(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code*/

/* USER CODE BEGIN 0 */

// Hardware-timer-based wait for display initialization
void waitTimerTicks(uint32_t ticks) {
  uint32_t startTime = timer;

  while ((uint32_t)(timer - startTime) < ticks) {
    __WFI();
  }
}

/* ===== BUTTON AND LED CONTROL FUNCTIONS =====*/

/* Check whether the TFT Select button is pressed */
int selectPressed(void) {
  return (TFTShield18_readButtons() & TFTSHIELD_BUTTON_IN) == 0;
}
/* Turn all four LEDs OFF */

void allLightsOff(void) {
  GPIOC->BSRR = GPIO_BSRR_BR2 | GPIO_BSRR_BR3 | GPIO_BSRR_BR5;

  GPIOB->BSRR = GPIO_BSRR_BR15;

  buzzerDisable(&gameBuzzer);
}

void gameLEDsOff(void) {
  GPIOC->BSRR = GPIO_BSRR_BR2 | GPIO_BSRR_BR3 | GPIO_BSRR_BR5;

  GPIOB->BSRR = GPIO_BSRR_BR15;
}

void gameLEDOn(int color) {
  gameLEDsOff();

  if (color == 0) {
    GPIOC->BSRR = GPIO_BSRR_BS2;
  } else if (color == 1) {
    GPIOC->BSRR = GPIO_BSRR_BS3;
  } else if (color == 2) {
    GPIOC->BSRR = GPIO_BSRR_BS5;
  } else if (color == 3) {
    GPIOB->BSRR = GPIO_BSRR_BS15;
  }
}

void updateMoleLEDs(void)
{
    gameLEDsOff();

    for (int i = 0; i < MAX_MOLES; i++)
    {
        if (!activeMoles[i].active)
        {
            continue;
        }

        int ledColor;

        if (activeMoles[i].color == MOLE_GOLD)
        {
            // Gold mole uses its randomly selected available color
            ledColor = activeMoles[i].requiredButton;
        }
        else
        {
            // Regular mole uses its own color
            ledColor = activeMoles[i].color;
        }

        gameLEDOn(ledColor);
    }
}

/* Check which button is pressed */
// Return the state of all four buttons
uint8_t readButtonStates(void) {
  uint8_t buttons = 0;

  // Red button
  if ((GPIOB->IDR & GPIO_IDR_ID8) == 0)
    buttons |= 0x01;

  // Green button
  if ((GPIOB->IDR & GPIO_IDR_ID12) == 0)
    buttons |= 0x02;

  // Yellow button
  if ((GPIOB->IDR & GPIO_IDR_ID13) == 0)
    buttons |= 0x04;

  // Blue button
  if ((GPIOC->IDR & GPIO_IDR_ID13) == 0)
    buttons |= 0x08;

  return buttons;
}

// Convert button states into game button numbers
int readGameButton(void) {
  uint8_t buttons = readButtonStates();

  if (buttons & 0x01)
    return 0;

  if (buttons & 0x02)
    return 1;

  if (buttons & 0x04)
    return 2;

  if (buttons & 0x08)
    return 3;

  return -1;
}

void drawWhackAMoleHole(int x, int y);
void drawWhackAMoleField(void);
void drawWhackAMoleScreen(void);
void drawWhackAMoleHoles(void);

void showGuitarHeroWelcome(void)
{
  
    drawWhackAMoleField();

    // Dark panels behind text for better readability
    Display_fillRect(5, 8, 150, 50, ST7735_BLACK);
    Display_drawRect(5, 8, 150, 50, ST7735_GREEN);

    Display_fillRect(5, 58, 150, 38, ST7735_BLACK);
    Display_drawRect(5, 58, 150, 38, ST7735_YELLOW);

    Display_fillRect(5, 98, 150, 22, ST7735_BLACK);
    Display_drawRect(5, 98, 150, 22, ST7735_GREEN);

    Display_setTextSize(2, 2);
    Display_setTextColor(ST7735_GREEN);
    Display_setCursor(38, 15);
    Display_print("WHACK-A");

    Display_setCursor(56, 35);
    Display_print("MOLE");

    Display_setTextSize(1, 1);
    Display_setTextColor(ST7735_WHITE);
    Display_setCursor(20, 65);
    Display_print("Match the mole color");

    Display_setTextColor(ST7735_YELLOW);
    Display_setCursor(17, 80);
    Display_print("Gold = Bonus Points");

    Display_setTextColor(ST7735_GREEN);
    Display_setCursor(17, 105);
    Display_print("Press SELECT to start");
}

void updateHighScores(void)
{
    for (int i = 0; i < WM_LEADERBOARD_SIZE; i++)
    {
        if (wmScore > wmHighScores[i])
        {
            for (int j = WM_LEADERBOARD_SIZE - 1; j > i; j--)
            {
                wmHighScores[j] = wmHighScores[j - 1];
            }

            wmHighScores[i] = wmScore;
            break;
        }
    }

    wmHighScore = wmHighScores[0];
}

void showWhackAMoleResults(void)
{
    char text[30];

    Display_fillScreen(ST7735_BLACK);

    Display_setTextSize(2, 2);
    Display_setTextColor(ST7735_GREEN);
    Display_setCursor(25, 3);
    Display_print("GAME OVER");

    Display_setTextSize(1, 1);
    Display_setTextColor(ST7735_WHITE);

    snprintf(text, sizeof(text), "Score:%d Hits:%d", wmScore, wmHits);
    Display_setCursor(8, 25);
    Display_print(text);

    snprintf(text, sizeof(text), "Misses:%d", wmMisses);
    Display_setCursor(8, 36);
    Display_print(text);

    Display_setTextColor(ST7735_YELLOW);
    Display_setCursor(8, 49);
    Display_print("TOP 5 HIGH SCORES");

    Display_setTextColor(ST7735_WHITE);

    for (int i = 0; i < WM_LEADERBOARD_SIZE; i++)
    {
        snprintf(text, sizeof(text), "%d. %d", i + 1, wmHighScores[i]);
        Display_setCursor(20, 61 + (i * 9));
        Display_print(text);
    }

    Display_setTextColor(ST7735_YELLOW);
    Display_setCursor(8, 115);
    Display_print("SELECT to play again");
}

/* ===== WHACK-A-MOLE GRAPHICS ===== */

void drawWhackAMoleField(void)
{
    Display_drawRGBBitmap(
        0,
        0,
        (uint16_t *)field_optimized,
        FIELD_OPT_WIDTH,
        FIELD_OPT_HEIGHT
    );
}

void drawWhackAMoleHole(int x, int y)
{
    Display_drawRGBBitmapMask(
        x,
        y,
        (uint16_t *)hole_sprite,
        40,
        40,
        (uint8_t *)hole_mask
    );
}


void restoreMoleBackground(int x, int y)
{
    static uint16_t restoreBuffer[40 * 40];

    for (int row = 0; row < 40; row++)
    {
        for (int col = 0; col < 40; col++)
        {
            restoreBuffer[row * 40 + col] =
                field_optimized[(y + row) * FIELD_OPT_WIDTH + (x + col)];
        }
    }

    Display_drawRGBBitmap(x, y, restoreBuffer, 40, 40);
}


void drawWhackAMoleGreenMole(void)
{
    Display_drawRGBBitmapMask(
        moleX,
        moleY - 12,
        (uint16_t *)greenmole_sprite,
        40,
        40,
        (uint8_t *)greenmole_mask
    );
}

void drawActiveMoles(void)
{
    for (int i = 0; i < MAX_MOLES; i++)
    {
        if (!activeMoles[i].active)
        {
            continue;
        }

        int x = activeMoles[i].x;
        int y = activeMoles[i].y - 12;

        switch (activeMoles[i].color)
        {
            case MOLE_GREEN:
                Display_drawRGBBitmapMask(x, y, (uint16_t *)greenmole_sprite,
                    40, 40, (uint8_t *)greenmole_mask);
                break;

            case MOLE_RED:
                Display_drawRGBBitmapMask(x, y, (uint16_t *)redmole_sprite,
                    40, 40, (uint8_t *)redmole_mask);
                break;

            case MOLE_YELLOW:
                Display_drawRGBBitmapMask(x, y, (uint16_t *)yellowmole_sprite,
                    40, 40, (uint8_t *)yellowmole_mask);
                break;

            case MOLE_BLUE:
                Display_drawRGBBitmapMask(x, y, (uint16_t *)bluemole_sprite,
                    40, 40, (uint8_t *)bluemole_mask);
                break;

            case MOLE_GOLD:
                Display_drawRGBBitmapMask(x, y, (uint16_t *)goldmole_sprite,
                    40, 40, (uint8_t *)goldmole_mask);
                break;
        }
    }
}


void updateMoleDisplay(void)
{
    static int previousActive[MAX_MOLES] = {0};
    static int previousHole[MAX_MOLES] = {-1, -1, -1, -1, -1};
    static int previousColor[MAX_MOLES] = {-1, -1, -1, -1, -1};

    int changed = 0;

    // Check whether any mole has appeared, disappeared, or changed
    for (int i = 0; i < MAX_MOLES; i++)
    {
        if (previousActive[i] != activeMoles[i].active ||
            previousHole[i] != activeMoles[i].holePosition ||
            previousColor[i] != activeMoles[i].color)
        {
            changed = 1;
        }
    }

    // Save the current mole states
    for (int i = 0; i < MAX_MOLES; i++)
    {
        previousActive[i] = activeMoles[i].active;
        previousHole[i] = activeMoles[i].holePosition;
        previousColor[i] = activeMoles[i].color;
    }

    // Redraw the screen only when something changes
    if (changed)
    {
        drawWhackAMoleScreen();
    }
}


void drawWhackAMoleHoles(void)
{
    char holeText[3];

    // Draw all 12 holes
    for (int hole = 0; hole < 12; hole++)
    {
        int x = (hole % 4) * 40;
        int y = 24 + ((hole / 4) * 30);

        drawWhackAMoleHole(x, y);

        snprintf(holeText, sizeof(holeText), "%d", hole);

        Display_setTextSize(1, 1);
        Display_setTextColor(ST7735_WHITE);
        Display_setCursor(x + 16, y + 30);
        Display_print(holeText);
    }
}

void drawWhackAMoleScreen(void)
{
    // Start with only the grass background
    drawWhackAMoleField();

    // Draw holes only where active moles are located
    for (int i = 0; i < MAX_MOLES; i++)
    {
        if (activeMoles[i].active)
        {
            drawWhackAMoleHole(
                activeMoles[i].x,
                activeMoles[i].y
            );
        }
    }

    // Draw moles on top of their holes
    drawActiveMoles();

    // Draw score at the bottom of the screen
char scoreText[30];

Display_fillRect(0, 108, 160, 20, ST7735_BLACK);

uint32_t elapsedTicks = timer - wmGameStartTime;

uint32_t remainingTicks = 0;

if (elapsedTicks < WM_GAME_DURATION_TICKS)
{
    remainingTicks = WM_GAME_DURATION_TICKS - elapsedTicks;
}

int remainingSeconds = (remainingTicks + 99) / 100;

snprintf(scoreText, sizeof(scoreText),
         "SCORE:%d TIME:%02d", wmScore, remainingSeconds);

Display_setTextSize(1, 1);
Display_setTextColor(ST7735_WHITE);
Display_setCursor(4, 113);
Display_print(scoreText);
}

int isHoleOccupied(int holePosition)
{
    for (int i = 0; i < MAX_MOLES; i++)
    {
        if (activeMoles[i].active &&
            activeMoles[i].holePosition == holePosition)
        {
            return 1;
        }
    }

    return 0;
}

int findAvailableMoleSlot(void)
{
    for (int i = 0; i < MAX_MOLES; i++)
    {
        if (!activeMoles[i].active)
        {
            return i;
        }
    }

    return -1;
}

int findAvailableHole(void)
{
    uint32_t randomValue = 0;

    if (HAL_RNG_GenerateRandomNumber(&hrng, &randomValue) != HAL_OK)
    {
        randomValue = timer;
    }

    int startPosition = (randomValue ^ timer) % 12;

    for (int i = 0; i < 12; i++)
    {
        int position = (startPosition + i) % 12;

        if (!isHoleOccupied(position))
        {
            return position;
        }
    }

    return -1;
}

int isMoleColorActive(MoleColor color)
{
    for (int i = 0; i < MAX_MOLES; i++)
    {
        if (activeMoles[i].active &&
            activeMoles[i].color == color)
        {
            return 1;
        }
    }

    return 0;
}

int findAvailableHoleForColor(MoleColor color)
{
    int startPosition;

    if (previousHoleByColor[color] == -1) {
        uint32_t randomValue = 0;

        if (HAL_RNG_GenerateRandomNumber(&hrng, &randomValue) != HAL_OK) {
            randomValue = timer;
        }

        startPosition = randomValue % 12;
    } else {
        startPosition = (previousHoleByColor[color] + 1) % 12;
    }

    int fallback = -1;

    for (int i = 0; i < 12; i++) {
        int position = (startPosition + i) % 12;

        if (!isHoleOccupied(position)) {
            if (position != previousHoleByColor[color]) {
                return position;
            }

            fallback = position;
        }
    }

    return fallback;
}

int addMole(MoleColor color)
{
    if (isMoleColorActive(color))
    {
        return 0;
    }

    int slot = findAvailableMoleSlot();

    if (slot == -1)
    {
        return 0;
    }

    int hole = findAvailableHoleForColor(color);

    if (hole == -1)
    {
        return 0;
    }

    printf("SPAWN color=%d previous=%d new=%d\r\n",
       color, previousHoleByColor[color], hole);

    activeMoles[slot].active = 1;
    activeMoles[slot].color = color;
    activeMoles[slot].holePosition = hole;
    previousHoleByColor[color] = hole;
    activeMoles[slot].x = (hole % 4) * 40;
    activeMoles[slot].y = 24 + ((hole / 4) * 30);
    printf("DRAW color=%d hole=%d X=%d Y=%d\r\n",
       color,
       hole,
       activeMoles[slot].x,
       activeMoles[slot].y);
    activeMoles[slot].requiredButton = color;
    activeMoles[slot].spawnTime = timer;

    return 1;
}

void updateMoleTimers(void)
{
    for (int i = 0; i < MAX_MOLES; i++)
    {
        if (!activeMoles[i].active)
        {
            continue;
        }

        uint32_t duration = wmMoleTicks[wmDifficulty - 1];

        if ((uint32_t)(timer - activeMoles[i].spawnTime) >= duration)
{
    activeMoles[i].active = 0;

    wmMisses++;
    wmCombo = 0;
}
    }
}

void updateMoleHits(void)
{
    static int previousButton = -1;

    int pressedButton = readGameButton();

    // Only register a new button press
    if (pressedButton == -1 || pressedButton == previousButton)
    {
        previousButton = pressedButton;
        return;
    }

    previousButton = pressedButton;

    // Check every active mole
    for (int i = 0; i < MAX_MOLES; i++)
    {
        if (!activeMoles[i].active)
        {
            continue;
        }

        // Check whether the correct button was pressed
        if (pressedButton == activeMoles[i].requiredButton)
        {
            activeMoles[i].active = 0;

            wmHits++;
            wmCombo++;

            int points = NORMAL_MOLE_POINTS;

            if (activeMoles[i].color == MOLE_GOLD)
            {
                points = GOLD_MOLE_POINTS;
            }

            if (wmCombo >= COMBO_REQUIREMENT)
            {
                points *= COMBO_MULTIPLIER;
                wmCombo = 0;
            }

            wmScore += points;

            printf("HIT! Score: %d\r\n", wmScore);

            break;
        }
    }
}

MoleColor getRandomAvailableColor(void)
{
    uint32_t randomValue = 0;

    if (HAL_RNG_GenerateRandomNumber(&hrng, &randomValue) != HAL_OK)
    {
        randomValue = timer;
    }

    int colorCount = wmColorCount[wmDifficulty - 1];

    for (int i = 0; i < colorCount; i++)
    {
        int color = randomValue % colorCount;

        if (!isMoleColorActive((MoleColor)color))
        {
            return (MoleColor)color;
        }

        randomValue++;
    }

    return (MoleColor)-1;
}

int getRandomGoldButton(void)
{
    uint32_t randomValue = 0;

    if (HAL_RNG_GenerateRandomNumber(&hrng, &randomValue) != HAL_OK)
    {
        randomValue = timer;
    }

    int availableButtons[4];
    int count = 0;

    for (int color = 0; color < 4; color++)
    {
        if (!isMoleColorActive((MoleColor)color))
        {
            availableButtons[count] = color;
            count++;
        }
    }

    if (count == 0)
    {
        return -1;
    }

    return availableButtons[randomValue % count];
}

int addGoldMole(void)
{
    if (isMoleColorActive(MOLE_GOLD))
    {
        return 0;
    }

    int slot = findAvailableMoleSlot();

    if (slot == -1)
    {
        return 0;
    }

    int hole = findAvailableHoleForColor(MOLE_GOLD);

    if (hole == -1)
    {
        return 0;
    }

    int button = getRandomGoldButton();

    if (button == -1)
    {
        return 0;
    }

    activeMoles[slot].active = 1;
    activeMoles[slot].color = MOLE_GOLD;
    activeMoles[slot].holePosition = hole;
    previousHoleByColor[MOLE_GOLD] = hole;
    activeMoles[slot].x = (hole % 4) * 40;
    activeMoles[slot].y = 24 + ((hole / 4) * 30);
    activeMoles[slot].requiredButton = button;
    activeMoles[slot].spawnTime = timer;

    goldButton = button;

    return 1;
}

void spawnRegularMoles(void)
{
    int colorCount = wmColorCount[wmDifficulty - 1];

    for (int color = 0; color < colorCount; color++)
    {
        if (!isMoleColorActive((MoleColor)color))
        {
            addMole((MoleColor)color);
        }
    }
}

void updateMoleSpawning(void)
{
    uint32_t spawnInterval = wmWaitTicks[wmDifficulty - 1];

    if ((uint32_t)(timer - lastRegularSpawnTime) < spawnInterval)
    {
        return;
    }

    lastRegularSpawnTime = timer;

    uint32_t randomValue = 0;

    if (HAL_RNG_GenerateRandomNumber(&hrng, &randomValue) != HAL_OK)
    {
        randomValue = timer;
    }

    // 10% chance to spawn a gold mole
    if ((randomValue % 100) < GOLD_MOLE_CHANCE)
    {
        addGoldMole();
    }
    else
    {
        MoleColor color = getRandomAvailableColor();

        if ((int)color >= 0)
        {
            addMole(color);
        }
    }
}

/* ===== RANDOM WHACK-A-MOLE HOLE ===== */

void spawnWhackAMoleHole(void)
{
    uint32_t randomValue = 0;

    if (HAL_RNG_GenerateRandomNumber(&hrng, &randomValue) != HAL_OK)
    {
        randomValue = timer;
    }

    int position = randomValue % 12;

    moleX = (position % 4) * 40;
    moleY = 24 + ((position / 4) * 30);

    drawWhackAMoleHole(moleX, moleY);
}

/* ===== GUITAR HERO PLAYING SCREEN ===== */

void showGuitarHeroLanes(void) {
  Display_fillScreen(ST7735_BLACK);

  // Four lane dividers
  Display_drawFastVLine(40, 0, 115, ST7735_WHITE);
  Display_drawFastVLine(80, 0, 115, ST7735_WHITE);
  Display_drawFastVLine(120, 0, 115, ST7735_WHITE);

  // Scoring window boundaries
  Display_drawFastHLine(0, 50, 160, ST7735_WHITE);
  Display_drawFastHLine(0, 92, 160, ST7735_WHITE);

  Display_fillRect(5, 95, 30, 20, ST7735_GREEN);
  Display_fillRect(45, 95, 30, 20, ST7735_RED);
  Display_fillRect(85, 95, 30, 20, ST7735_YELLOW);
  Display_fillRect(125, 95, 30, 20, ST7735_BLUE);

  // Display starting score
  Display_setTextSize(1, 1);
  Display_setTextColor(ST7735_WHITE);
  Display_setCursor(5, 118);
  Display_print("SCORE: 0");

  Display_setCursor(90, 118);
  Display_print("MISS: 0");
}

/* ===== DRAW GUITAR HERO NOTE ===== */
void drawGuitarHeroNote(int lane, int y) {
  uint16_t color;
  int x;

  switch (lane) {
  case 0: // GREEN
    color = ST7735_GREEN;
    break;

  case 1: // RED
    color = ST7735_RED;
    break;

  case 2: // YELLOW
    color = ST7735_YELLOW;
    break;

  case 3: // BLUE
    color = ST7735_BLUE;
    break;

  default:
    return;
  }

  x = 5 + (lane * 40);

  Display_fillRect(x, y, 30, 12, color);
}

void spawnGuitarHeroNote(int lane) {
  for (int i = 0; i < MAX_ACTIVE_NOTES; i++) {
    if (activeNotes[i].active == 0) {
      activeNotes[i].lane = lane;
      activeNotes[i].y = 0;
      activeNotes[i].active = 1;
      activeNotes[i].hit = 0;

      drawGuitarHeroNote(lane, 0);

      return;
    }
  }
}

void updateGuitarHeroSpawning(void) {
  if (spawnIndex >= 28) {
    return;
  }

  uint32_t interval = 0;

  if (spawnIndex > 0) {
    interval = (ghNoteDuration[spawnIndex - 1] * 60000 + SONG_BPM * 10) /
               (SONG_BPM * 20);
  }

  if ((uint32_t)(timer - lastSpawnTime) >= interval) {
    spawnGuitarHeroNote(ghNoteSequence[spawnIndex]);

    spawnIndex++;
    lastSpawnTime += interval;
  }
}

void updateGuitarHeroMisses(void);

void updateGuitarHeroMovement(void) {
  if ((uint32_t)(timer - lastMoveTime) < NOTE_MOVE_TICKS) {
    return;
  }

  // Erase all old note positions
  for (int i = 0; i < MAX_ACTIVE_NOTES; i++) {
    if (activeNotes[i].active) {
      int x = 5 + (activeNotes[i].lane * 40);

      Display_fillRect(x, activeNotes[i].y, 30, 12, ST7735_BLACK);
    }
  }

  // Move all active notes
  for (int i = 0; i < MAX_ACTIVE_NOTES; i++) {
    if (activeNotes[i].active) {
      activeNotes[i].y += 2;

      if (activeNotes[i].y > 80) {
        if (activeNotes[i].hit == 0) {
          ghMisses++;
          updateGuitarHeroMisses();
        }

        activeNotes[i].active = 0;
      } else {
        drawGuitarHeroNote(activeNotes[i].lane, activeNotes[i].y);
      }
    }
  }

  // Restore scoring window boundaries
  Display_drawFastHLine(0, 50, 160, ST7735_WHITE);
  Display_drawFastHLine(0, 92, 160, ST7735_WHITE);

  lastMoveTime = timer;
}

void updateGuitarHeroScore(void);

void updateGuitarHeroHits(void) {
  int pressedButton = readGameButton();

  if (pressedButton != -1 && previousButton == -1) {
    gameLEDOn(pressedButton);

    int pressedLane = pressedButton;

    // Convert button numbers to lane numbers
    if (pressedButton == 0) {
      pressedLane = 1;
    } else if (pressedButton == 1) {
      pressedLane = 0;
    }

    int bestNote = -1;

    // Find the closest matching note
    for (int i = 0; i < MAX_ACTIVE_NOTES; i++) {
      if (activeNotes[i].active && activeNotes[i].hit == 0 &&
          activeNotes[i].lane == pressedLane && activeNotes[i].y >= 50 &&
          activeNotes[i].y <= 80) {
        if (bestNote == -1 || activeNotes[i].y > activeNotes[bestNote].y) {
          bestNote = i;
        }
      }
    }

    // Award points for a successful hit
    if (bestNote != -1) {
      activeNotes[bestNote].hit = 1;

      int x = 5 + (activeNotes[bestNote].lane * 40);

      Display_fillRect(x, activeNotes[bestNote].y, 30, 12, ST7735_BLACK);

      activeNotes[bestNote].active = 0;

      ghScore += 10;
      updateGuitarHeroScore();
    }
  } else if (pressedButton == -1) {
    gameLEDsOff();
  }

  previousButton = pressedButton;
}

void resetGuitarHeroNotes(void) {
  for (int i = 0; i < MAX_ACTIVE_NOTES; i++) {
    activeNotes[i].lane = 0;
    activeNotes[i].y = 0;
    activeNotes[i].active = 0;
    activeNotes[i].hit = 0;
  }

  spawnIndex = 0;
  lastSpawnTime = timer;
  lastMoveTime = timer;
  previousButton = -1;
  musicIndex = 0;
  lastMusicTime = timer;
  musicStartTime = timer;
  musicPlaying = 0;
}

void updateGuitarHeroMusic(void) {
  if (musicIndex >= 28) {
    buzzerDisable(&gameBuzzer);
    return;
  }

  uint32_t duration =
      (ghNoteDuration[musicIndex] * 60000 + SONG_BPM * 10) / (SONG_BPM * 20);

  if (musicPlaying == 0) {
    switch (ghNoteSequence[musicIndex]) {
    case 0:
      buzzerSetNote(&gameBuzzer, NOTE_C, 1);
      break;

    case 1:
      buzzerSetNote(&gameBuzzer, NOTE_E, 1);
      break;

    case 2:
      buzzerSetNote(&gameBuzzer, NOTE_G, 1);
      break;

    case 3:
      buzzerSetNote(&gameBuzzer, NOTE_A, 1);
      break;
    }

    buzzerEnable(&gameBuzzer);
    lastMusicTime = timer;
    musicPlaying = 1;
  }

  uint32_t elapsed = timer - lastMusicTime;

  if (elapsed >= duration * 8 / 10) {
    buzzerDisable(&gameBuzzer);
  }

  if (elapsed >= duration) {
    musicIndex++;
    musicPlaying = 0;
  }
}

int guitarHeroSongFinished(void) {
  // Check whether all notes have spawned
  if (spawnIndex < 28) {
    return 0;
  }

  // Check whether the music has finished
  if (musicIndex < 28) {
    return 0;
  }

  // Check whether any falling notes remain
  for (int i = 0; i < MAX_ACTIVE_NOTES; i++) {
    if (activeNotes[i].active) {
      return 0;
    }
  }

  // Both gameplay and music are finished
  return 1;
}

void updateGuitarHeroScore(void) {
  char scoreText[20];

  // Clear the previous score
  Display_fillRect(0, 116, 85, 12, ST7735_BLACK);

  // Create the new score text
  snprintf(scoreText, sizeof(scoreText), "SCORE: %d", ghScore);

  // Display the score
  Display_setTextSize(1, 1);
  Display_setTextColor(ST7735_WHITE);
  Display_setCursor(5, 118);
  Display_print(scoreText);
}

void updateGuitarHeroMisses(void) {
  char missText[20];

  // Clear the previous miss counter
  Display_fillRect(90, 116, 70, 12, ST7735_BLACK);

  // Create the updated miss text
  snprintf(missText, sizeof(missText), "MISS: %d", ghMisses);

  // Display the updated miss counter
  Display_setTextSize(1, 1);
  Display_setTextColor(ST7735_WHITE);
  Display_setCursor(90, 118);
  Display_print(missText);
}

/* USER CODE END 0 */

/**
 * @brief  The application entry point.
 * @retval int
 */
int main(void) {

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* MPU Configuration--------------------------------------------------------*/
  MPU_Config();

  /* Reset of all peripherals, Initializes the Flash interface and the Systick.
   */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_GPDMA1_Init();
  MX_I2C1_Init();
  MX_ICACHE_Init();
  MX_SPI2_Init();
  MX_RNG_Init();
  MX_TIM1_Init();
  MX_ADC1_Init();
  /* USER CODE BEGIN 2 */

  /* USER CODE END 2 */

  /* Initialize leds */
  BSP_LED_Init(LED_GREEN);

  /* Reconfigure GREEN button PB1 after other initialization */
  __HAL_RCC_GPIOB_CLK_ENABLE();

  GPIOB->MODER &= ~GPIO_MODER_MODE1;

  GPIOB->PUPDR &= ~GPIO_PUPDR_PUPD1;
  GPIOB->PUPDR |= GPIO_PUPDR_PUPD1_0;

  /* Initialize USER push-button, will be used to trigger an interrupt each time
   * it's pressed.*/
  /*BSP_PB_Init(BUTTON_USER, BUTTON_MODE_EXTI);*/

  /* Initialize COM1 port (115200, 8 bits (7-bit data + 1 stop bit), no parity
   */
  BspCOMInit.BaudRate = 115200;
  BspCOMInit.WordLength = COM_WORDLENGTH_8B;
  BspCOMInit.StopBits = COM_STOPBITS_1;
  BspCOMInit.Parity = COM_PARITY_NONE;
  BspCOMInit.HwFlowCtl = COM_HWCONTROL_NONE;
  if (BSP_COM_Init(COM1, &BspCOMInit) != BSP_ERROR_NONE) {
    Error_Handler();
  }

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */

  runTimer2();
  // Enable the DWT delay timer module
  DWT_Init();
  if (!DWT_CheckInitialized())
    printf("DWT failed to initialize!\n\r");

  // Initialize the TFT shield object in code and on chip, with failure handling
  TFTShield18_create(&hi2c1);
  if (!TFTShield18_begin()) {
    printf("Failed to initialize TFT shield!\n\r");
    return 1;
  } else {
    printf("TFT shield initialized successfully!\n\r");
  }

  // Software reset the entire TFT shield to restore it to a known empty startup
  // state
  TFTShield18_tftReset(true);
  waitTimerTicks(10);

  // Initialize the display object and the display itself to support graphics
  // operations. No error handling is provided since there is no way to read the
  // status from the display. Proper operation of the display and response to
  // graphics commands provide enough confidence that the display is working
  // correctly.
  Display_create(&hspi2, DISP_CS_Pin, DISP_CS_GPIO_Port, DISP_DCX_SEL_Pin,
                 DISP_DCX_SEL_GPIO_Port);
  Display_init(INITR_BLACKTAB);
  waitTimerTicks(10);

  // Set the display to be in landscape mode and clear the screen
  Display_setRotation(1);
  Display_fillScreen(ST77XX_WHITE);

  // Turn on the TFT shield backlight to its maximum value
  TFTShield18_setBacklight(TFTSHIELD_BACKLIGHT_ON);

  showGuitarHeroWelcome();

/* ===== WHACK-A-MOLE MAIN GAME LOOP ===== */

volatile uint32_t potValue = 0;
while (1)
{
  potValue = readPotentiometer();
    // Update the game once per TIM2 timer tick
    uint32_t currentTick = timer;

    if (currentTick == lastGameTick)
    {
        continue;
    }

    lastGameTick = currentTick;

    // Check for a new SELECT button press
    int currentSelect = selectPressed();
    int newSelectPress = currentSelect && !previousSelect;

    previousSelect = currentSelect;


    if (wmState == WM_WELCOME)
{
    uint32_t potValue = readPotentiometer();

    if (potValue < 1365)
    {
        wmDifficulty = 1;  // Easy
    }
    else if (potValue < 2730)
    {
        wmDifficulty = 2;  // Medium
    }
    else
    {
        wmDifficulty = 3;  // Hard
    }

    if (wmDifficulty != wmDisplayedDifficulty)

if (wmDifficulty != wmDisplayedDifficulty)
{
    Display_fillRect(6, 88, 148, 8, ST7735_BLACK);

    Display_setTextSize(1, 1);
    Display_setTextColor(ST7735_WHITE);
    Display_setCursor(17, 89);

    if (wmDifficulty == 1)
    {
        Display_print("Difficulty: EASY");
    }
    else if (wmDifficulty == 2)
    {
        Display_print("Difficulty: MEDIUM");
    }
    else
    {
        Display_print("Difficulty: HARD");
    }

    wmDisplayedDifficulty = wmDifficulty;
}
}

    // Start the game when SELECT is pressed
    if (wmState == WM_WELCOME && newSelectPress)
    {
        allLightsOff();

        wmScore = 0;
        wmHits = 0;
        wmMisses = 0;
        wmCombo = 0;

        for (int i = 0; i < MAX_MOLES; i++)
          {
            activeMoles[i].active = 0;
          }

          addMole(MOLE_GREEN);

          lastRegularSpawnTime = timer;
          lastGoldSpawnTime = timer;

          drawWhackAMoleScreen();

        wmGameStartTime = timer;
wmStateStartTime = timer;

wmLastDisplayedSeconds = -1;
wmSelectPressStartTime = 0;
wmSelectHoldHandled = 0;

wmState = WM_HOLE;
    }


else if (wmState == WM_HOLE)
{
    // Track how long SELECT is held
    if (currentSelect)
    {
        if (wmSelectPressStartTime == 0)
        {
            wmSelectPressStartTime = timer;
        }

        if (!wmSelectHoldHandled &&
            (uint32_t)(timer - wmSelectPressStartTime) >= WM_SELECT_HOLD_TICKS)
        {
            wmSelectHoldHandled = 1;

            for (int i = 0; i < MAX_MOLES; i++)
            {
                activeMoles[i].active = 0;
            }

            allLightsOff();

            wmState = WM_WELCOME;
            wmSelectPressStartTime = 0;
            showGuitarHeroWelcome();
        }
    }
    else
    {
        wmSelectPressStartTime = 0;
        wmSelectHoldHandled = 0;
    }

    // Continue only if the game is still active
    if (wmState == WM_HOLE)
    {
        // Check whether the 60-second game has ended
        if ((uint32_t)(timer - wmGameStartTime) >= WM_GAME_DURATION_TICKS)
        {
            for (int i = 0; i < MAX_MOLES; i++)
            {
                activeMoles[i].active = 0;
            }

            allLightsOff();

            // Switch to results screen
wmState = WM_RESULTS;
updateHighScores();
showWhackAMoleResults();
        }
        else
        {
            // Calculate remaining game time
            uint32_t elapsedTicks = timer - wmGameStartTime;
            uint32_t remainingTicks = WM_GAME_DURATION_TICKS - elapsedTicks;
            int remainingSeconds = (remainingTicks + 99) / 100;

            // Update the footer only when the displayed second changes
            if (remainingSeconds != wmLastDisplayedSeconds)
            {
                char statusText[30];

                Display_fillRect(0, 108, 160, 20, ST7735_BLACK);

                snprintf(statusText, sizeof(statusText),
                         "SCORE:%d TIME:%02d", wmScore, remainingSeconds);

                Display_setTextSize(1, 1);
                Display_setTextColor(ST7735_WHITE);
                Display_setCursor(4, 113);
                Display_print(statusText);

                wmLastDisplayedSeconds = remainingSeconds;
            }

            updateMoleSpawning();
            updateMoleHits();
            updateMoleTimers();
            updateMoleDisplay();
            updateMoleLEDs();
        }
    }
}

else if (wmState == WM_RESULTS && newSelectPress)
{
    allLightsOff();

    for (int i = 0; i < MAX_MOLES; i++)
    {
        activeMoles[i].active = 0;
    }

    wmState = WM_WELCOME;

    // Force the difficulty text to redraw
    wmDisplayedDifficulty = -1;

    showGuitarHeroWelcome();
}

  
  /* USER CODE END WHILE */

  /* USER CODE BEGIN 3 */
}
/* USER CODE END 3 */
}
/**
 * @brief System Clock Configuration
 * @retval None
 */
void SystemClock_Config(void) {
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
   */
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE3);

  while (!__HAL_PWR_GET_FLAG(PWR_FLAG_VOSRDY)) {
  }

  /** Initializes the RCC Oscillators according to the specified parameters
   * in the RCC_OscInitTypeDef structure.
   */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI48 |
                                     RCC_OSCILLATORTYPE_HSI |
                                     RCC_OSCILLATORTYPE_CSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSIDiv = RCC_HSI_DIV2;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.HSI48State = RCC_HSI48_ON;
  RCC_OscInitStruct.CSIState = RCC_CSI_ON;
  RCC_OscInitStruct.CSICalibrationValue = RCC_CSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLL1_SOURCE_CSI;
  RCC_OscInitStruct.PLL.PLLM = 1;
  RCC_OscInitStruct.PLL.PLLN = 45;
  RCC_OscInitStruct.PLL.PLLP = 2;
  RCC_OscInitStruct.PLL.PLLQ = 6;
  RCC_OscInitStruct.PLL.PLLR = 2;
  RCC_OscInitStruct.PLL.PLLRGE = RCC_PLL1_VCIRANGE_2;
  RCC_OscInitStruct.PLL.PLLVCOSEL = RCC_PLL1_VCORANGE_WIDE;
  RCC_OscInitStruct.PLL.PLLFRACN = 0;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK) {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
   */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK |
                                RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2 |
                                RCC_CLOCKTYPE_PCLK3;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB3CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_1) != HAL_OK) {
    Error_Handler();
  }

  /** Configure the programming delay
   */
  __HAL_FLASH_SET_PROGRAM_DELAY(FLASH_PROGRAMMING_DELAY_0);
}

/**
 * @brief GPDMA1 Initialization Function
 * @param None
 * @retval None
 */
static void MX_GPDMA1_Init(void) {

  /* USER CODE BEGIN GPDMA1_Init 0 */

  /* USER CODE END GPDMA1_Init 0 */

  /* Peripheral clock enable */
  __HAL_RCC_GPDMA1_CLK_ENABLE();

  /* GPDMA1 interrupt Init */
  HAL_NVIC_SetPriority(GPDMA1_Channel5_IRQn, 0, 0);
  HAL_NVIC_EnableIRQ(GPDMA1_Channel5_IRQn);
  HAL_NVIC_SetPriority(GPDMA1_Channel6_IRQn, 0, 0);
  HAL_NVIC_EnableIRQ(GPDMA1_Channel6_IRQn);
  HAL_NVIC_SetPriority(GPDMA1_Channel7_IRQn, 0, 0);
  HAL_NVIC_EnableIRQ(GPDMA1_Channel7_IRQn);

  /* USER CODE BEGIN GPDMA1_Init 1 */

  /* USER CODE END GPDMA1_Init 1 */
  /* USER CODE BEGIN GPDMA1_Init 2 */

  /* USER CODE END GPDMA1_Init 2 */
}

/**
 * @brief I2C1 Initialization Function
 * @param None
 * @retval None
 */
static void MX_I2C1_Init(void) {

  /* USER CODE BEGIN I2C1_Init 0 */

  /* USER CODE END I2C1_Init 0 */

  /* USER CODE BEGIN I2C1_Init 1 */

  /* USER CODE END I2C1_Init 1 */
  hi2c1.Instance = I2C1;
  hi2c1.Init.Timing = 0x00707CBB;
  hi2c1.Init.OwnAddress1 = 0;
  hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c1.Init.OwnAddress2 = 0;
  hi2c1.Init.OwnAddress2Masks = I2C_OA2_NOMASK;
  hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c1) != HAL_OK) {
    Error_Handler();
  }

  /** Configure Analogue filter
   */
  if (HAL_I2CEx_ConfigAnalogFilter(&hi2c1, I2C_ANALOGFILTER_ENABLE) != HAL_OK) {
    Error_Handler();
  }

  /** Configure Digital filter
   */
  if (HAL_I2CEx_ConfigDigitalFilter(&hi2c1, 0) != HAL_OK) {
    Error_Handler();
  }
  /* USER CODE BEGIN I2C1_Init 2 */

  /* USER CODE END I2C1_Init 2 */
}

/**
 * @brief ICACHE Initialization Function
 * @param None
 * @retval None
 */
static void MX_ICACHE_Init(void) {

  /* USER CODE BEGIN ICACHE_Init 0 */

  /* USER CODE END ICACHE_Init 0 */

  /* USER CODE BEGIN ICACHE_Init 1 */

  /* USER CODE END ICACHE_Init 1 */

  /** Enable instruction cache (default 2-ways set associative cache)
   */
  if (HAL_ICACHE_Enable() != HAL_OK) {
    Error_Handler();
  }
  /* USER CODE BEGIN ICACHE_Init 2 */

  /* USER CODE END ICACHE_Init 2 */
}

/**
 * @brief RNG Initialization Function
 * @param None
 * @retval None
 */
static void MX_RNG_Init(void) {

  /* USER CODE BEGIN RNG_Init 0 */

  /* USER CODE END RNG_Init 0 */

  /* USER CODE BEGIN RNG_Init 1 */

  /* USER CODE END RNG_Init 1 */
  hrng.Instance = RNG;
  hrng.Init.ClockErrorDetection = RNG_CED_ENABLE;
  if (HAL_RNG_Init(&hrng) != HAL_OK) {
    Error_Handler();
  }
  /* USER CODE BEGIN RNG_Init 2 */

  /* USER CODE END RNG_Init 2 */
}

/**
 * @brief SPI2 Initialization Function
 * @param None
 * @retval None
 */
static void MX_SPI2_Init(void) {

  /* USER CODE BEGIN SPI2_Init 0 */

  /* USER CODE END SPI2_Init 0 */

  /* USER CODE BEGIN SPI2_Init 1 */

  /* USER CODE END SPI2_Init 1 */
  /* SPI2 parameter configuration*/
  hspi2.Instance = SPI2;
  hspi2.Init.Mode = SPI_MODE_MASTER;
  hspi2.Init.Direction = SPI_DIRECTION_1LINE;
  hspi2.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi2.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi2.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi2.Init.NSS = SPI_NSS_SOFT;
  hspi2.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_2;
  hspi2.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi2.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi2.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi2.Init.CRCPolynomial = 0x7;
  hspi2.Init.NSSPMode = SPI_NSS_PULSE_ENABLE;
  hspi2.Init.NSSPolarity = SPI_NSS_POLARITY_LOW;
  hspi2.Init.FifoThreshold = SPI_FIFO_THRESHOLD_01DATA;
  hspi2.Init.MasterSSIdleness = SPI_MASTER_SS_IDLENESS_00CYCLE;
  hspi2.Init.MasterInterDataIdleness = SPI_MASTER_INTERDATA_IDLENESS_00CYCLE;
  hspi2.Init.MasterReceiverAutoSusp = SPI_MASTER_RX_AUTOSUSP_DISABLE;
  hspi2.Init.MasterKeepIOState = SPI_MASTER_KEEP_IO_STATE_DISABLE;
  hspi2.Init.IOSwap = SPI_IO_SWAP_DISABLE;
  hspi2.Init.ReadyMasterManagement = SPI_RDY_MASTER_MANAGEMENT_INTERNALLY;
  hspi2.Init.ReadyPolarity = SPI_RDY_POLARITY_HIGH;
  if (HAL_SPI_Init(&hspi2) != HAL_OK) {
    Error_Handler();
  }
  /* USER CODE BEGIN SPI2_Init 2 */

  /* USER CODE END SPI2_Init 2 */
}

/**
 * @brief TIM1 Initialization Function
 * @param None
 * @retval None
 */
static void MX_TIM1_Init(void) {

  /* USER CODE BEGIN TIM1_Init 0 */

  /* USER CODE END TIM1_Init 0 */

  TIM_MasterConfigTypeDef sMasterConfig = {0};
  TIM_OC_InitTypeDef sConfigOC = {0};
  TIM_BreakDeadTimeConfigTypeDef sBreakDeadTimeConfig = {0};

  /* USER CODE BEGIN TIM1_Init 1 */

  /* USER CODE END TIM1_Init 1 */
  htim1.Instance = TIM1;
  htim1.Init.Prescaler = 0;
  htim1.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim1.Init.Period = 1400;
  htim1.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim1.Init.RepetitionCounter = 0;
  htim1.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_PWM_Init(&htim1) != HAL_OK) {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterOutputTrigger2 = TIM_TRGO2_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim1, &sMasterConfig) != HAL_OK) {
    Error_Handler();
  }
  sConfigOC.OCMode = TIM_OCMODE_PWM1;
  sConfigOC.Pulse = 600;
  sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
  sConfigOC.OCNPolarity = TIM_OCNPOLARITY_HIGH;
  sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
  sConfigOC.OCIdleState = TIM_OCIDLESTATE_RESET;
  sConfigOC.OCNIdleState = TIM_OCNIDLESTATE_RESET;
  if (HAL_TIM_PWM_ConfigChannel(&htim1, &sConfigOC, TIM_CHANNEL_1) != HAL_OK) {
    Error_Handler();
  }
  sBreakDeadTimeConfig.OffStateRunMode = TIM_OSSR_DISABLE;
  sBreakDeadTimeConfig.OffStateIDLEMode = TIM_OSSI_DISABLE;
  sBreakDeadTimeConfig.LockLevel = TIM_LOCKLEVEL_OFF;
  sBreakDeadTimeConfig.DeadTime = 0;
  sBreakDeadTimeConfig.BreakState = TIM_BREAK_DISABLE;
  sBreakDeadTimeConfig.BreakPolarity = TIM_BREAKPOLARITY_HIGH;
  sBreakDeadTimeConfig.BreakFilter = 0;
  sBreakDeadTimeConfig.BreakAFMode = TIM_BREAK_AFMODE_INPUT;
  sBreakDeadTimeConfig.Break2State = TIM_BREAK2_DISABLE;
  sBreakDeadTimeConfig.Break2Polarity = TIM_BREAK2POLARITY_HIGH;
  sBreakDeadTimeConfig.Break2Filter = 0;
  sBreakDeadTimeConfig.Break2AFMode = TIM_BREAK_AFMODE_INPUT;
  sBreakDeadTimeConfig.AutomaticOutput = TIM_AUTOMATICOUTPUT_DISABLE;
  if (HAL_TIMEx_ConfigBreakDeadTime(&htim1, &sBreakDeadTimeConfig) != HAL_OK) {
    Error_Handler();
  }
  /* USER CODE BEGIN TIM1_Init 2 */

  /* USER CODE END TIM1_Init 2 */
  HAL_TIM_MspPostInit(&htim1);
}

/**
 * @brief GPIO Initialization Function
 * @param None
 * @retval None
 */
static void MX_GPIO_Init(void) {
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN_1 */

  /* USER CODE END MX_GPIO_Init_1 green LED*/

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(DISP_DCX_SEL_GPIO_Port, DISP_DCX_SEL_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(DISP_CS_GPIO_Port, DISP_CS_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin : DISP_DCX_SEL_Pin */
  GPIO_InitStruct.Pin = DISP_DCX_SEL_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  HAL_GPIO_Init(DISP_DCX_SEL_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : DISP_CS_Pin */
  GPIO_InitStruct.Pin = DISP_CS_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  HAL_GPIO_Init(DISP_CS_GPIO_Port, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2  red LED*/

  /* ===== RED AND GREEN GPIO SETUP ===== */

  /* Enable GPIO clocks */
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /* PC2 and PC3 = LED outputs */
  GPIOC->MODER &= ~(GPIO_MODER_MODE2 | GPIO_MODER_MODE3);

  GPIOC->MODER |= (GPIO_MODER_MODE2_0 | GPIO_MODER_MODE3_0);

  /* Push-pull outputs */
  GPIOC->OTYPER &= ~(GPIO_OTYPER_OT2 | GPIO_OTYPER_OT3);

  /* No pull-up or pull-down on LED pins */
  GPIOC->PUPDR &= ~(GPIO_PUPDR_PUPD2 | GPIO_PUPDR_PUPD3);

  /* Start with both LEDs OFF */
  GPIOC->BSRR = GPIO_BSRR_BR2 | GPIO_BSRR_BR3;

  /* PB8 = Red button input */
  /* PB1 = Green button input */

  /* Configure both pins as inputs */
  GPIOB->MODER &= ~(GPIO_MODER_MODE8 | GPIO_MODER_MODE1);

  /* Clear existing pull-up/pull-down settings */
  GPIOB->PUPDR &= ~(GPIO_PUPDR_PUPD8 | GPIO_PUPDR_PUPD1);

  /* Enable internal pull-ups */
  GPIOB->PUPDR |= (GPIO_PUPDR_PUPD8_0 | GPIO_PUPDR_PUPD1_0);

  /* GREEN BUTTON - PB12 */
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /* Configure PB12 as input */
  GPIOB->MODER &= ~GPIO_MODER_MODE12;

  /* Enable internal pull-up */
  GPIOB->PUPDR &= ~GPIO_PUPDR_PUPD12;
  GPIOB->PUPDR |= GPIO_PUPDR_PUPD12_0;

  /* ===== YELLOW LED AND BUTTON SETUP ===== */

  /* YELLOW LED - PC5 */
  __HAL_RCC_GPIOC_CLK_ENABLE();

  /* Configure PC5 as output */
  GPIOC->MODER &= ~GPIO_MODER_MODE5;
  GPIOC->MODER |= GPIO_MODER_MODE5_0;

  /* Push-pull output */
  GPIOC->OTYPER &= ~GPIO_OTYPER_OT5;

  /* No pull-up or pull-down */
  GPIOC->PUPDR &= ~GPIO_PUPDR_PUPD5;

  /* Start yellow LED OFF */
  GPIOC->BSRR = GPIO_BSRR_BR5;

  /* PB13 = Yellow button input */
  __HAL_RCC_GPIOB_CLK_ENABLE();

  GPIOB->MODER &= ~GPIO_MODER_MODE13;

  GPIOB->PUPDR &= ~GPIO_PUPDR_PUPD13;
  GPIOB->PUPDR |= GPIO_PUPDR_PUPD13_0;

  /* ===== BLUE LED AND BUTTON SETUP ===== */

  /* BLUE LED - PB15 */
  __HAL_RCC_GPIOB_CLK_ENABLE();

  GPIOB->MODER &= ~GPIO_MODER_MODE15;
  GPIOB->MODER |= GPIO_MODER_MODE15_0;

  GPIOB->OTYPER &= ~GPIO_OTYPER_OT15;
  GPIOB->PUPDR &= ~GPIO_PUPDR_PUPD15;

  /* BLUE BUTTON - PC13 */
  __HAL_RCC_GPIOC_CLK_ENABLE();

  /* Configure PC13 as input */
  GPIOC->MODER &= ~GPIO_MODER_MODE13;

  /* Enable internal pull-up */
  GPIOC->PUPDR &= ~GPIO_PUPDR_PUPD13;
  GPIOC->PUPDR |= GPIO_PUPDR_PUPD13_0;

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */

static void MX_ADC1_Init(void)
{
    ADC_ChannelConfTypeDef sConfig = {0};

    hadc1.Instance = ADC1;

    hadc1.Init.ClockPrescaler = ADC_CLOCK_ASYNC_DIV1;
    hadc1.Init.Resolution = ADC_RESOLUTION_12B;
    hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;
    hadc1.Init.ScanConvMode = ADC_SCAN_DISABLE;
    hadc1.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
    hadc1.Init.LowPowerAutoWait = DISABLE;
    hadc1.Init.ContinuousConvMode = DISABLE;
    hadc1.Init.NbrOfConversion = 1;
    hadc1.Init.DiscontinuousConvMode = DISABLE;
    hadc1.Init.ExternalTrigConv = ADC_SOFTWARE_START;
    hadc1.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
    hadc1.Init.SamplingMode = ADC_SAMPLING_MODE_NORMAL;
    hadc1.Init.Overrun = ADC_OVR_DATA_PRESERVED;
    hadc1.Init.OversamplingMode = DISABLE;

    if (HAL_ADC_Init(&hadc1) != HAL_OK)
    {
        Error_Handler();
    }

    sConfig.Channel = ADC_CHANNEL_1;
    sConfig.Rank = ADC_REGULAR_RANK_1;
sConfig.SamplingTime = ADC_SAMPLETIME_6CYCLES_5;
sConfig.SingleDiff = ADC_SINGLE_ENDED;
sConfig.OffsetNumber = ADC_OFFSET_NONE;
sConfig.Offset = 0;

    if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
    {
        Error_Handler();
    }
}


uint32_t readPotentiometer(void)
{
    uint32_t adcValue = 0;

    if (HAL_ADC_Start(&hadc1) != HAL_OK)
    {
        return 0;
    }

    if (HAL_ADC_PollForConversion(&hadc1, 10) == HAL_OK)
    {
        adcValue = HAL_ADC_GetValue(&hadc1);
    }

    HAL_ADC_Stop(&hadc1);

    return adcValue;
}


/* USER CODE END 4 */

/* MPU Configuration */
void MPU_Config(void) {
  MPU_Region_InitTypeDef MPU_InitStruct = {0};
  MPU_Attributes_InitTypeDef MPU_AttributesInit = {0};

  HAL_MPU_Disable();

  MPU_InitStruct.Enable = MPU_REGION_ENABLE;
  MPU_InitStruct.Number = MPU_REGION_NUMBER0;
  MPU_InitStruct.BaseAddress = 0x08FFF000;
  MPU_InitStruct.LimitAddress = 0x08FFFFFF;
  MPU_InitStruct.AttributesIndex = MPU_ATTRIBUTES_NUMBER0;
  MPU_InitStruct.AccessPermission = MPU_REGION_ALL_RO;
  MPU_InitStruct.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
  MPU_InitStruct.IsShareable = MPU_ACCESS_NOT_SHAREABLE;

  HAL_MPU_ConfigRegion(&MPU_InitStruct);

  MPU_AttributesInit.Number = MPU_ATTRIBUTES_NUMBER0;
  MPU_AttributesInit.Attributes = INNER_OUTER(MPU_NOT_CACHEABLE);

  HAL_MPU_ConfigMemoryAttributes(&MPU_AttributesInit);

  HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);
}

/**
 * @brief  This function is executed in case of error occurrence.
 * @retval None
 */
void Error_Handler(void) {
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1) {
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
void assert_failed(uint8_t *file, uint32_t line) {
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line
     number, ex: printf("Wrong parameters value: file %s on line %d\r\n", file,
     line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
