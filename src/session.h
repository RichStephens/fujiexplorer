#ifndef SESSION_H
#define SESSION_H

#include "fuji.h"

enum VideoMode { VIDEO_AS_FOUND, VIDEO_RGB, VIDEO_CMP };

typedef struct
{
  byte version;
  byte host;            /* EMPTY_SLOT when at the host list */
  byte host_check;
  byte sort_files;
  byte extended;
  byte video;
  byte border;
  char selected[NAME_WIDTH];
} Session;

extern Session session;

void session_load(void);
void session_save(void);
bool session_host_matches(void);

#endif /* SESSION_H */
