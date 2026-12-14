#ifndef SCREEN_H
#define SCREEN_H

#include <cmoc.h>
#include <coco.h>
#include <fujinet-int.h>

#define SCREEN_WIDTH   32
#define STATUS_ROW     15
#define LIST_ROW       3
#define LIST_ROWS      11

typedef struct
{
  byte x, width;
  const char *title;
} Pane;

extern byte border_color;

void screen_init(void);
void screen_clear(void);
void draw_text(byte x, byte y, const char *text, byte width, bool inverse);
/* A character over the pane border at x, y, or the border again if 0 */
void draw_mark(byte x, byte y, char mark);
void draw_pane(const Pane *pane, bool focused);
void clear_pane(const Pane *pane);
void pane_message(const Pane *pane, const char *line1, const char *line2);
void status(const char *text);

#endif /* SCREEN_H */
