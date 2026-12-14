#ifndef INPUT_H
#define INPUT_H

#include <coco.h>
#include <fujinet-int.h>

enum Key
{
  KEY_BREAK       = 3,
  KEY_LEFT        = 8,
  KEY_RIGHT       = 9,
  KEY_DOWN        = 10,
  KEY_CLEAR       = 12,
  KEY_ENTER       = 13,
  KEY_SHIFT_LEFT  = 21,
  KEY_SHIFT_DOWN  = 91,
  KEY_SHIFT_CLEAR = 92,
  KEY_SHIFT_RIGHT = 93,
  KEY_UP          = 94,
  KEY_SHIFT_UP    = 95,
  KEY_SHIFT_ZERO  = 0x80,  /* BASIC takes SHIFT-0 as the case toggle, so read_key() finds it */
  KEY_JOYSTICK,            /* a button was pressed for the first time */
  KEY_BUTTON_2
};

extern bool shifted;

byte read_key(void);
byte wait_key(void);

#endif /* INPUT_H */
