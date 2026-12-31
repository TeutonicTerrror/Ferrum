// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#pragma once
#include <cstddef>
#include <vector>
#include <string>
namespace ferrum::effects {
struct Stack {
    std::byte* stack = nullptr;
    float x = 0;
    float y = 0;
    float scale = 1;
};
struct Fight {
    int combo = 0;
    float reach = 0;
};
void attach();
void update();
void drawStacks(std::byte* context, const std::vector<Stack>& stacks);
void drawWorld(void* renderer, void* context);
void trigger();
void giveXP();
Fight fight();
}
