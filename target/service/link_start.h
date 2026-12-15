#ifndef ID5100_LINK_START_H
#define ID5100_LINK_START_H
#include "../platform/plat.h"
#include "../link_msg.h"
#include "link_image.inc"

/* The loader owns the window once, after QUICK and before gate publication.
 * Never republish from tick: unload must stay effective through update-entry. */
/* link4's transmit buffer starts at 0x1E448 (link4.ld); the image ends below it. */
typedef char link_below_txbuf[sizeof(link_image) <= 0x1e448u - MOD_LO ? 1 : -1];
static void link_start(volatile uint8_t *window, volatile uint32_t *module)
{
    unsigned i;
    *module = 0;
    /* Discard stale mailbox, utility, transmit buffer and previous module. */
    for (i = sizeof(link_image); i < MOD_MAX; ++i) window[i] = 0;
    for (i = 0; i < sizeof(link_image); ++i) window[i] = link_image[i];
    for (i = 0; i < sizeof(link_image); ++i)
        if (window[i] != link_image[i]) return;
    /* One HELLO probe, then quiet. Remote input stays off until the debug
     * cable grants it; the display streams only for a grant or MIRROR. */
    window[LINK_PROBE_OFFSET] = 2;
    *module = MOD_LO;
}
#endif
