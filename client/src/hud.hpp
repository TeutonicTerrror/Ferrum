// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#pragma once
#include <vector>
struct ImDrawList;
struct ImVec2;
namespace ferrum::hud {
struct Icon {
    float x = 0;
    float y = 0;
    float size = 0;
    int armor = 0;
    int counted = -1;
};
void sample(float seconds);
float framesPerSecond();
void render(ImDrawList* list, ImVec2 screen, bool editing);
void renderCounts(ImDrawList* list);
void drop();
std::vector<Icon> icons();
}
