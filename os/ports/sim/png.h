#ifndef INK_SIM_PNG_H
#define INK_SIM_PNG_H
#include "ink/gfx.h"
/* Writes the canvas as an 8-bit greyscale PNG (stored, not compressed). */
bool ink_png_write(const char *path, const ink_canvas *c);
#endif
