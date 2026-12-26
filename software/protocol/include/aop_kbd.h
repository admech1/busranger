/* PC keyboard emulation (R59): key state -> scan code bytes on the keyboard socket. Shared by the radio's test mode, the
 * keyboard adapter and the app's simulator. Keys are USB HID usages (page 7), so this does not depend on the layout. */
#ifndef AOP_KBD_H
#define AOP_KBD_H
#include "atxovp_proto.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct { uint8_t down[32]; } aop_kbd_state_t;   /* one bit per HID usage; all zero = no key down */

/* Make (down = 1) or break code of one key. set 1 = XT, 2 = AT / PS/2. Returns bytes (0 = key not known), max 8. */
size_t aop_kbd_code(uint8_t set, uint8_t usage, int down, uint8_t out[8]);
/* Bring *st to the reported state. Releases first, then modifiers, then keys. Returns the bytes to send. Keys that do
 * not fit in out are left for the next call with the same report. */
size_t aop_kbd_update(aop_kbd_state_t *st, uint8_t set, uint8_t mods, const uint8_t *keys, size_t nkeys,
                      uint8_t *out, size_t max);

#ifdef __cplusplus
}
#endif
#endif
