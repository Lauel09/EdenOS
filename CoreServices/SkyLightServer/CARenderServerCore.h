/* SPDX-License-Identifier: MPL-2.0
 * CARenderServerCore.h -- Minimal CARenderServer compositor & display
 * presentation engine hosted inside SkyLightServer (com.apple.CARenderServer).
 * CANON Phase 4D.
 */
#ifndef _CA_RENDER_SERVER_CORE_H_
#define _CA_RENDER_SERVER_CORE_H_

#include <mach/mach.h>

/* Returns 1 if msg->msgh_id was handled by CARenderServerCore, 0 otherwise. */
int ca_render_server_dispatch(mach_msg_header_t *h);

/* Initialize display probe (runtime /dev/fb discovery; no hardcoded geometry). */
void ca_render_server_init(void);

#endif /* _CA_RENDER_SERVER_CORE_H_ */
