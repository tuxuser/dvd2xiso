#ifndef FATX_NAME_H
#define FATX_NAME_H

#include "xbe.h"

/* FATX names hold 42 characters; leave room for ".N.iso". */
#define FATX_NAME_MAX 42
#define FATX_STEM_MAX (FATX_NAME_MAX - 6)

/* Builds a FATX-safe file stem from an XBE title. Falls back to the title ID
 * in hex when no usable characters remain. */
void fatx_stem_from_title(char out[FATX_STEM_MAX + 1], const char *title, struct xbe_title_id id);

#endif
