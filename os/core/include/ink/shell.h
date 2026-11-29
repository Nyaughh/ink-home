/* The Ink shell: Home, Library, Reader, Reading stats and Settings.
 * ink_shell_run() is all a port needs; the step functions exist so the
 * simulator and tests can drive the shell one event at a time. */
#ifndef INK_SHELL_H
#define INK_SHELL_H

#include "ink/hal.h"

#ifdef __cplusplus
extern "C" {
#endif

#define INK_OS_VERSION "0.1.0"

bool ink_shell_init(ink_platform *p);
/* Returns false when the event asks the shell to quit. */
bool ink_shell_handle(const ink_event *ev);
/* Draws and refreshes the panel if anything changed. */
void ink_shell_render(void);
/* How long the shell can wait for input before it has something to do;
 * negative means indefinitely. */
int ink_shell_timeout(void);
/* Saves state and frees everything the shell holds. */
void ink_shell_close(void);
/* Saves all state. Called before sleep and on quit. */
void ink_shell_save(void);
const ink_canvas *ink_shell_frame(void);
/* Opens a book as if chosen from Library. */
bool ink_shell_open(const char *path);

#ifdef __cplusplus
}
#endif
#endif
