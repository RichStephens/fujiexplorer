#include "input.h"

#define ROLLOVER      ((byte *) 0x0152)
#define ROLLOVER_SIZE 8
#define REPEAT_FIRST  24
#define REPEAT_NEXT   4

#define PIA_ROWS      (*(byte *) 0xFF00)
#define PIA_COLUMNS   (*(byte *) 0xFF02)
#define BUTTONS       0x0F
#define RIGHT_BUTTON  0x01
#define LEFT_BUTTON   0x02
#define SECOND_BUTTON 2       /* shift from a joystick's first button to its second */
#define POTS          ((byte *) 0x015A)   /* right X and Y, then left */
#define STICK_LOW     8
#define STICK_HIGH    56

bool shifted;

static byte stick;      /* the button of the joystick in use, or 0 */
static byte joy_held;   /* the key that it stands for, or 0 */

/* Leaves out the row with ENTER, CLEAR, BREAK and SHIFT, which don't repeat */
static bool key_held(void)
{
  byte i;

  for (i = 0; i < ROLLOVER_SIZE; i++)
    if ((ROLLOVER[i] & 0x3F) != 0x3F)
      return true;
  return false;
}

/* The arrow key that the stick stands for, or 0 */
static byte read_stick(void)
{
  const byte *pot = stick == RIGHT_BUTTON ? POTS : POTS + 2;

  asm
  {
    pshs u,y
    jsr  [$A00A]    ; JOYIN
    puls y,u
  }
  if (pot[1] <= STICK_LOW)
    return KEY_UP;
  if (pot[1] >= STICK_HIGH)
    return KEY_DOWN;
  if (pot[0] <= STICK_LOW)
    return KEY_LEFT;
  return pot[0] >= STICK_HIGH ? KEY_RIGHT : 0;
}

/* Returns 0 if there is no key. A key held down repeats. */
byte read_key(void)
{
  static word pressed_at;
  static byte delay;
  static bool zero_held;
  bool zero;
  byte key, buttons;

  PIA_COLUMNS = 0xFF;
  buttons = ~PIA_ROWS & BUTTONS;
  if (!stick && buttons)
  {
    stick = buttons & (RIGHT_BUTTON | RIGHT_BUTTON << SECOND_BUTTON) ? RIGHT_BUTTON : LEFT_BUTTON;
    joy_held = buttons & stick ? KEY_ENTER : KEY_BUTTON_2;
    return KEY_JOYSTICK;
  }
  if (!buttons)
    key = stick ? read_stick() : 0;
  else if (buttons & stick)
    key = KEY_ENTER;
  else
    key = buttons & (stick << SECOND_BUTTON) ? KEY_BUTTON_2 : 0;
  if (key)
  {
    if (key == joy_held && (buttons || getTimer() - pressed_at < delay))
      return 0;
    delay = key == joy_held ? REPEAT_NEXT : REPEAT_FIRST;
    joy_held = key;
    pressed_at = getTimer();
    shifted = false;
    return key;
  }
  joy_held = 0;
  if (buttons)
    return 0;       /* BASIC would see a button as keys */

  setCaseFlag(1);
  key = inkey();
  if (key)
  {
    delay = REPEAT_FIRST;
    pressed_at = getTimer();
  }
  else if (key_held() && getTimer() - pressed_at >= delay)
  {
    memset(ROLLOVER, 0xFF, ROLLOVER_SIZE);
    key = inkey();
    delay = REPEAT_NEXT;
    pressed_at = getTimer();
  }
  if (!key)
  {
    zero = isKeyPressed(KEY_PROBE_0, KEY_BIT_0) && isKeyPressed(KEY_PROBE_SHIFT, KEY_BIT_SHIFT);
    if (zero && !zero_held)
      key = KEY_SHIFT_ZERO;
    zero_held = zero;
  }
  if (key)
    shifted = isKeyPressed(KEY_PROBE_SHIFT, KEY_BIT_SHIFT) != 0;
  return key;
}

static void wait_release(void)
{
  while (key_held())
    inkey();
}

/* Keys held before or after don't repeat into it or the caller. Button 2 is BREAK here. */
byte wait_key(void)
{
  byte key;

  wait_release();
  do
    key = read_key();
  while (!key);
  wait_release();
  if (key == KEY_JOYSTICK)
    key = joy_held;
  return key == KEY_BUTTON_2 ? KEY_BREAK : key;
}
