#ifndef LAUNCH_H
#define LAUNCH_H

#include "fuji.h"

extern bool drive_off;      /* for run_file() and boot_disk() */

void launch_init(void);
void run_file(const File *file);
void boot_disk(void);
void boot_rom(void);
void exit_to_basic(void);

#endif /* LAUNCH_H */
