// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#pragma once
#include "modules.hpp"
namespace ferrum::ui {
struct NearbyStructure {
    int id = 0;
    std::string name;
    double distance = 0;
};
std::vector<NearbyStructure> nearbyStructures();
void structures();
bool showingStructures();
void render();
void toggle();
void back();
bool open();
bool typing();
bool capturingKey();
}
