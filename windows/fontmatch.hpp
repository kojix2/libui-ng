#ifndef LIBUI_WINDOWS_FONTMATCH_HPP
#define LIBUI_WINDOWS_FONTMATCH_HPP

#include <dwrite.h>
#include "../ui.h"

DWRITE_FONT_WEIGHT uiprivWeightToDWriteWeight(uiTextWeight weight);
DWRITE_FONT_STYLE uiprivItalicToDWriteStyle(uiTextItalic italic);
DWRITE_FONT_STRETCH uiprivStretchToDWriteStretch(uiTextStretch stretch);
void uiprivFontDescriptorFromIDWriteFont(IDWriteFont *font, uiFontDescriptor *descriptor);

#endif
