#include "calendar_fonts.h"

#include <utility/lvgl/lvgl_font_support.h>

extern "C" {
extern const lgfx_lv_font_t calendar_lv_font_montserrat_semibold_24;
}

namespace calendar_fonts {

const lgfx::LVGLfont MontserratSemiBold24{&calendar_lv_font_montserrat_semibold_24};

}  // namespace calendar_fonts
