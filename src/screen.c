#include "screen.h"

#define VIDEO_RAM    ((byte *) 0x0400)
#define PANE_TOP     2
#define PANE_BOTTOM  14
#define NORMAL_VIDEO 0x40

byte border_color = 2;

static byte *screen_at(byte x, byte y)
{
  return VIDEO_RAM + (word) y * SCREEN_WIDTH + x;
}

static byte border_char(void)
{
  return 0x8F | (border_color << 4);
}

void screen_init(void)
{
  if (isCoCo3)
    width(32);
  screen_clear();
}

void screen_clear(void)
{
  memset(VIDEO_RAM, ' ' | NORMAL_VIDEO, SCREEN_WIDTH * 16);
}

/* Pads with spaces to the width */
void draw_text(byte x, byte y, const char *text, byte width, bool inverse)
{
  byte *p = screen_at(x, y);
  byte video = inverse ? 0 : NORMAL_VIDEO;
  byte c;

  while (width--)
  {
    c = *text ? *text++ : ' ';
    if (c >= 'a')
      c = c <= 'z' ? c - 32 : '?';
    *p++ = (c & 0x3F) | video;
  }
}

void draw_mark(byte x, byte y, char mark)
{
  *screen_at(x, y) = mark ? ((byte) mark & 0x3F) | NORMAL_VIDEO : border_char();
}

void draw_pane(const Pane *pane, bool focused)
{
  byte fill = border_char();
  byte len = (byte) strlen(pane->title);
  byte *p = screen_at(pane->x - 1, PANE_TOP);
  byte y;

  memset(p, fill, pane->width + 2);
  for (y = LIST_ROW; y < PANE_BOTTOM; y++)
  {
    p += SCREEN_WIDTH;
    p[0] = p[pane->width + 1] = fill;
  }
  memset(p + SCREEN_WIDTH, fill, pane->width + 2);
  draw_text(pane->x + (pane->width - len) / 2, PANE_TOP, pane->title, len, focused);
}

void clear_pane(const Pane *pane)
{
  byte y;

  for (y = 0; y < LIST_ROWS; y++)
    draw_text(pane->x, LIST_ROW + y, "", pane->width, false);
}

void pane_message(const Pane *pane, const char *line1, const char *line2)
{
  clear_pane(pane);
  draw_text(pane->x, LIST_ROW + 4, line1, pane->width, false);
  draw_text(pane->x, LIST_ROW + 5, line2, pane->width, false);
}

void status(const char *text)
{
  draw_text(0, STATUS_ROW, text, SCREEN_WIDTH, true);
}
