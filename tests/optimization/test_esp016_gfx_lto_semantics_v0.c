/* ESP01-016 — pure framebuffer/font rendering regressions under host LTO.
 * Executes the production graphical self-tests, without OLED/I2C hardware.
 * No USB, MCU, GPIO, Flash, RAM stub or signing.
 */
#include <stdio.h>
#include "gfx/mono_fb.h"
#include "gfx/text_renderer.h"
int main(void) {
    if(mono_fb_dirty_region_self_test()!=1) {
        fputs("MONO_FB_DIRTY_REGRESSION_FAIL\n",stderr);
        return 2;
    }
    if(text_renderer_fast_path_self_test()!=1) {
        fputs("TEXT_RENDERER_FAST_PATH_REGRESSION_FAIL\n",stderr);
        return 3;
    }
    puts("ESP016_GFX_LTO_DIRTY_AND_RENDERER_SELFTEST=PASS");
    return 0;
}
