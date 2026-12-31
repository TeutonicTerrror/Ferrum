// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#include <limits.h>
#include <finders.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
static int64_t distance_squared(Pos origin, Pos pos) {
    int64_t dx = (int64_t)origin.x - pos.x;
    int64_t dz = (int64_t)origin.z - pos.z;
    return dx * dx + dz * dz;
}
int ferrum_nearest(uint64_t seed, int id, int x, int z, int *result) {
    static const int types[] = {0, Village, Stronghold, Fortress, Bastion, Ruined_Portal_N, Desert_Pyramid, Jungle_Temple, Ancient_City, Monument, Mansion, Outpost, Trial_Chambers, End_City, Ruined_Portal, Swamp_Hut, Igloo, Shipwreck, Ocean_Ruin, Trail_Ruins};
    if (id < 1 || (size_t)id >= sizeof(types) / sizeof(types[0])) return 0;
    const int type = types[id];
    StructureConfig config;
    if (!getStructureConfig(type, MC_NEWEST, &config)) return 0;
    Generator generator;
    SurfaceNoise surface;
    setupGenerator(&generator, MC_NEWEST, 0);
    applySeed(&generator, config.dim, seed);
    if (type == End_City) initSurfaceNoise(&surface, DIM_END, seed);
    const Pos origin = {x, z};
    Pos nearest = {0, 0};
    int64_t best = INT64_MAX;
    if (type == Stronghold) {
        StrongholdIter iter = {0};
        const double originDistance = hypot((double)x, (double)z);
        for (int count = 0; count < 2048 && (iter.index == 0 || (iter.dist - 12) * 16.0 <= originDistance + sqrt(best == INT64_MAX ? 0.0 : (double)best)); ++count) {
            nextVillageStronghold(&iter, &generator);
            int64_t distance = distance_squared(origin, iter.pos);
            if (distance < best) {
                best = distance;
                nearest = iter.pos;
            }
        }
    } else {
        const Pos region = chunkToRegion(x >> 4, z >> 4, config.regionSize);
        for (int ring = 0; ring <= 32; ++ring) {
            for (int dx = -ring; dx <= ring; ++dx) {
                for (int dz = -ring; dz <= ring; ++dz) {
                    if (abs(dx) != ring && abs(dz) != ring) continue;
                    Pos pos;
                    int start = getStructurePos(type, MC_NEWEST, seed, region.x + dx, region.z + dz, &pos);
                    if (!start && type != Fortress) continue;
                    Pos marker = pos;
                    if (type == Fortress) {
                        marker.x += 3;
                        marker.z += 3;
                    }
                    int64_t distance = distance_squared(origin, marker);
                    if (distance >= best || !isViableStructurePos(type, &generator, pos.x, pos.z, 0)) continue;
                    if (type == End_City && !isViableEndCityTerrain(&generator, &surface, pos.x, pos.z)) continue;
                    if (!isViableStructureTerrain(type, &generator, pos.x, pos.z)) continue;
                    best = distance;
                    nearest = marker;
                }
            }
            int64_t covered = (int64_t)ring * config.regionSize * 16;
            if (best <= covered * covered) break;
        }
    }
    if (best == INT64_MAX) return 0;
    result[0] = nearest.x;
    result[1] = INT_MIN;
    result[2] = nearest.z;
    if (type == Stronghold) {
        StrongholdLayout layout = {0};
        if (getStrongholdLayout(&layout, MC_NEWEST, seed, nearest.x >> 4, nearest.z >> 4) > 0) result[1] = layout.pieces[0].bb.minY + 1;
    }
    return 1;
}
