// Shared between the Android platform files (platform_android*.cpp).
#pragma once

#include <android/input.h>
#include <android/native_window.h>
#include <android_native_app_glue.h>

namespace nx::plat {

ANativeWindow* android_window();                   // platform_android.cpp: the current window, or null
int32_t on_input(android_app*, AInputEvent* e);    // platform_android_input.cpp: the glue's input callback
void open_edge_menu(bool top);                     // platform_android.cpp: calls the activity's onEdgeSwipe or onTopSwipe, on its thread
void tell_menu(char word);                         // the same for onPad(int), with a MenuPad::Word (menu_pad.h)

}  // namespace nx::plat
