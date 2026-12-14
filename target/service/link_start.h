#ifndef ID5100_LINK_START_H
#define ID5100_LINK_START_H
#include "../platform/plat.h"
#include "../link_msg.h"
#include "link_image.inc"

/* The loader owns the window once, after QUICK and before gate publication.
 * Never republish from tick: unload must stay effective through update-entry. */
typedef char link_before_shadow[sizeof(link_image) <= 0x1e000u - MOD_LO ? 1 : -1];
static void link_start(volatile uint8_t *window, volatile uint32_t *module)
{
    unsigned i;
    *module = 0;
    /* Discard stale mailbox, utility, display shadow and previous module. */
    for (i = sizeof(link_image); i < MOD_MAX; ++i) window[i] = 0;
    for (i = 0; i < sizeof(link_image); ++i) window[i] = link_image[i];
    for (i = 0; i < sizeof(link_image); ++i)
        if (window[i] != link_image[i]) return;
    /* One existing HELLO probe. No wait, grant, periodic poll or display. */
    window[LINK_PROBE_OFFSET] = 2;
    *module = MOD_LO;
}
#endif
