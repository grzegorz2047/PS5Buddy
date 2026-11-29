/* SPDX-License-Identifier: MIT
 * Link-only import stub for /system/common/lib/libSceAudioIn.sprx;
 * PS5 firmware supplies the real implementations resolved by elfldr via NIDs.
 */
#include <stdint.h>

#define UNUSED(x) ((void)(x))

int sceAudioInInit(void) { return -1; }
int sceAudioInOpen(int user_id, uint32_t type, uint32_t index,
                   uint32_t len, uint32_t freq, uint32_t param) {
    UNUSED(user_id); UNUSED(type); UNUSED(index);
    UNUSED(len); UNUSED(freq); UNUSED(param);
    return -1;
}
int sceAudioInInput(int handle, void *dest) {
    UNUSED(handle); UNUSED(dest);
    return -1;
}
int sceAudioInGetSilentState(int handle) {
    UNUSED(handle);
    return 0;
}
int sceAudioInClose(int handle) {
    UNUSED(handle);
    return -1;
}
