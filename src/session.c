#include "session.h"
#include "screen.h"

/* Registered at https://github.com/FujiNetWIFI/fujinet-firmware/wiki/AppKey-Registry-Page */
#define CREATOR_ID      0x0901
#define APP_ID          0x05
#define SESSION_VERSION 1
#define KEY_SIZE        64

enum KeyId { KEY_SESSION, KEY_PATH };   /* the path takes KEY_PATH and the three after it */

Session session;

static byte key_data[KEY_SIZE];

/* The host list may have changed since the session was saved */
static byte host_check(byte slot)
{
  const byte *p = (const byte *) hosts[slot];
  byte sum = 0;

  while (*p)
    sum = sum * 2 + *p++ + (sum >> 7);
  return sum;
}

bool session_host_matches(void)
{
  return session.host < HOST_COUNT && hosts[session.host][0]
    && session.host_check == host_check(session.host);
}

void session_load(void)
{
  word len;
  byte i;

  fuji_set_appkey_details(CREATOR_ID, APP_ID, DEFAULT);
  if (fuji_read_appkey(KEY_SESSION, &len, key_data) && len == sizeof(Session)
      && key_data[0] == SESSION_VERSION)
    memcpy(&session, key_data, sizeof(Session));
  else
  {
    memset(&session, 0, sizeof(Session));
    session.version = SESSION_VERSION;
    session.host = EMPTY_SLOT;
    session.border = 2;
  }
  if (!session_host_matches())
    return;

  path[0] = '\0';
  for (i = 0; i < PATH_SIZE / KEY_SIZE; i++)
  {
    if (!fuji_read_appkey(KEY_PATH + i, &len, (byte *) path + (word) i * KEY_SIZE)
        || len != KEY_SIZE)
      break;
    if (!path[(word) i * KEY_SIZE + KEY_SIZE - 1])
      return;
  }
  session.host = EMPTY_SLOT;
}

void session_save(void)
{
  byte i;

  status("SAVING...");
  if (session.host != EMPTY_SLOT)
  {
    session.host_check = host_check(session.host);
    for (i = 0; i < PATH_SIZE / KEY_SIZE; i++)
    {
      strncpy((char *) key_data, path + (word) i * KEY_SIZE, KEY_SIZE);
      fuji_write_appkey(KEY_PATH + i, KEY_SIZE, key_data);
      if (!key_data[KEY_SIZE - 1])
        break;
    }
  }
  memcpy(key_data, &session, sizeof(Session));
  fuji_write_appkey(KEY_SESSION, sizeof(Session), key_data);
}
