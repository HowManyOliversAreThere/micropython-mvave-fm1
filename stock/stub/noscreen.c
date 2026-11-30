/* Size probe: stock app with the UI (screen.c) removed. */
#include <stdint.h>
void groove_screen_init(void) {}
void groove_screen_control(void) {}
void groove_screen_mmc(unsigned command) { (void)command; }
void groove_screen_tap(uint32_t now) { (void)now; }
