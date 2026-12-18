#include "fatx_name.h"

#include <stdio.h>
#include <string.h>

static bool is_safe(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
           (c != '\0' && strchr(" !#$%&'()-.@[]^_`{}~", c));
}

void fatx_stem_from_title(char out[FATX_STEM_MAX + 1], const char *title, struct xbe_title_id id)
{
    while (*title == ' ')
        title++;

    size_t n = 0;
    for (; title[n] && n < FATX_STEM_MAX; n++)
        out[n] = is_safe(title[n]) ? title[n] : '_';
    /* FATX and most loaders mishandle trailing spaces and dots. */
    while (n > 0 && (out[n - 1] == ' ' || out[n - 1] == '.'))
        n--;
    out[n] = '\0';

    if (n == 0)
        snprintf(out, FATX_STEM_MAX + 1, "%08X", (unsigned)id.value);
}
