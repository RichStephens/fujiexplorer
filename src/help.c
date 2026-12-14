#include "help.h"
#include "screen.h"
#include "input.h"
#include "fuji.h"

#define ONLY_CART    '+'
#define ONLY_OTHERS  '-'
#define ONLY_COCO3   '*'

/* A page is lines that each end with a NUL, after one for the title. The characters above
 * start a line that isn't for everyone. CMOC would fill a table of lines with code, and store
 * an array's text twice. */
#define MOVING_PAGE \
  "HELP 1: MOVING AROUND\0" \
  "ARROWS       MOVE, CHANGE PANE\0" \
  "SHIFT-UP/DN  ONE SCREEN\0" \
  "SHIFT-LT/RT  FIRST, LAST\0" \
  "UP/DN AT END PREV/NEXT 400 FILES\0" \
  "JOYSTICK     BUTTON TURNS IT ON\0" \
  "BUTTON 2     UP ONE LEVEL\0" \
  "A-Z 0-9      JUMP TO A NAME\0" \
  "CLEAR        REREAD THE FOLDER\0" \
  "SHIFT-CLEAR  ROOT, THEN HOSTS\0" \
  "SHIFT-E      SIZES AND DATES\0" \
  "SHIFT-S      SORT PROGRAMS\0" \
  "SHIFT-C      BORDER COLOR\0" \
  "*SHIFT-V      RGB OR COMPOSITE\0" \
  "BREAK        EXIT TO BASIC\0"

#define RUNNING_PAGE \
  "HELP 2: RUNNING THINGS\0" \
  "ENTER        RUN READ ONLY\0" \
  "SHIFT-ENTER  RUN READ/WRITE\0" \
  "+SHIFT-F      RUN R/O, DRIVE OFF\0" \
  "+SHIFT-W      RUN R/W, DRIVE OFF\0" \
  " \0" \
  "ON A DISK, THESE BOOT OS-9 OR\0" \
  "AUTOEXEC.BAS. PRESS RIGHT TO\0" \
  "PICK A PROGRAM INSTEAD.\0" \
  " \0" \
  "+F AND W ARE FOR GAMES THAT NEED\0" \
  "+DRIVE OFF. FOR OS-9 DISKS USE\0" \
  "+ENTER OR SHIFT-ENTER.\0" \
  "-ONLY OS-9 DISKS MADE FOR\0" \
  "-DRIVEWIRE CAN BOOT ON THIS CART.\0"

#define SLOTS_PAGE \
  "HELP 3: DRIVE SLOTS\0" \
  "SHIFT-0 TO 3 MOUNT IN THAT SLOT\0" \
  "SHIFT-D      SHOW THE SLOTS\0" \
  " E           EJECT ONE\0" \
  " CLEAR       EJECT ALL FOUR\0" \
  " \0" \
  "A NUMBER BESIDE A FILE IS THE\0" \
  "SLOT IT IS IN.\0" \
  " \0" \
  "PROGRAMS RUN FROM SLOT 0. THE\0" \
  "OTHER SLOTS ARE MOUNTED WHEN YOU\0" \
  "RUN SOMETHING OR EXIT.\0"

#define ABOUT_PAGE \
  "ABOUT FUJIEXP " VERSION "\0" \
  "BY RICH STEPHENS\0" \
  " \0" \
  "BASED ON COCO SDC EXPLORER\0" \
  "BY GUILLAUME MAJOR\0" \
  " \0" \
  "WHICH WAS BASED ON SIDEKICK\0" \
  "BY LUIS ANTONIOSI\0"

/* Returns false for BREAK */
static bool show_page(const char *line)
{
  byte row = 0;
  bool shown;
  char first;

  screen_clear();
  for (; *line; line += strlen(line) + 1)
  {
    first = *line;
    shown = first == ONLY_CART ? is_fujiversal
          : first == ONLY_OTHERS ? !is_fujiversal
          : first != ONLY_COCO3 || isCoCo3;
    if (first == ONLY_CART || first == ONLY_OTHERS || first == ONLY_COCO3)
      line++;
    if (shown)
    {
      draw_text(0, row, line, SCREEN_WIDTH, !row);
      row++;
    }
  }
  status("ANY KEY=NEXT PAGE   BREAK=RETURN");
  return wait_key() != KEY_BREAK;
}

void show_help(void)
{
  if (show_page(MOVING_PAGE) && show_page(RUNNING_PAGE) && show_page(SLOTS_PAGE))
    show_page(ABOUT_PAGE);
}
