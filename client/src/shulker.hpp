// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#pragma once
#include "native.hpp"
#include <vector>
namespace ferrum::shulker {
struct Count {
    float x = 0;
    float y = 0;
    float size = 0;
    int amount = 0;
};
void attach();
std::vector<Count> counts();
}
