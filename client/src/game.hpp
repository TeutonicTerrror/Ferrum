// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#pragma once
namespace ferrum::game {
void install();
void frame(float seconds, float framesPerSecond);
void setMenuOpen(bool open);
bool playing();
bool inWorld();
int clicks(int button);
bool held(int button);
}
