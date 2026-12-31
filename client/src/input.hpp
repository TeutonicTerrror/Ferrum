// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#pragma once
#include "modules.hpp"
#include "native.hpp"
#include <windows.h>
namespace ferrum::input {
void attach(HWND window);
void detach();
bool keyDown(int key);
void mouseButton(int button, bool down);
void mouseWheel(float steps);
void feed();
void clear();
native::Flat cursor();
void refreshCursor();
bool latched(Id id);
int takePressed();
}
