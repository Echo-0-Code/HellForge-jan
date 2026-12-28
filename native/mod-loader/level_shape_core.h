/* The ground of one generation, rewritten by a mod's height function (level_shape.c). Plain C over the generator's
 * height data, so its test needs no game.
 *
 * GenerateSubregionHeights (op 4) leaves the ground in two layers that the renderer adds up (game.dll 0xF499B0, read
 * from the RenderHeightmapVoronoi record's arguments, build 25480438):
 *   - areas, 0x90 bytes each: position (x, y) in metres at +0x80, height in metres at +0x88;
 *   - corners: one float each, indexed like the 0x48-byte vertices (x, y at +0), times the level's height scale. Cells
 *     (0x88 bytes) name their corners by up to 16 edge pointers at +8, an edge being two vertex pointers.
 * A height function answers a weight 0..1 and a target: an area becomes own + (target - own) x weight, a corner keeps
 * 1 - weight of its own, so the sum of the two goes to the target smoothly. */
#ifndef HELLFORGE_LEVEL_SHAPE_CORE_H
#define HELLFORGE_LEVEL_SHAPE_CORE_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define LS_AREA 0x90u
#define LS_CELL 0x88u
#define LS_VERTEX 0x48u
#define LS_EDGES 16
#define LS_MAX_AREAS 0x40000u
#define LS_MAX_CELLS 0x40000u
#define LS_MAX_CORNERS 0x100000u
#define LS_MAX_HEIGHT 1000.0f

typedef int (*LsRead)(uintptr_t address, void* buffer, size_t size); /* 0 read, as SafeRead */
typedef float (*LsHeight)(float x, float y, float* height, void* user);

typedef struct LsData
{
    uintptr_t vertices, corners, cells, areas; /* corners: the float per vertex */
    uint32_t cellCount, areaCount;
} LsData;

typedef struct LsDone
{
    uint32_t areas, corners, bad; /* changed, and pointers or values left alone */
    float low, high;              /* the areas' own heights before */
    float middleX, middleY;
} LsDone;

/* The arrays of a RenderHeightmapVoronoi record. 1 when they read and are in bounds. */
static int LsDataOf(LsRead read, uintptr_t record, LsData* d)
{
    uint64_t vertices, corners, cells, areas, cellCount, areaCount;
    if (read(record + 0x18, &vertices, 8) || read(record + 0x20, &corners, 8) || read(record + 0x28, &cells, 8) ||
        read(record + 0x48, &areas, 8) || read(record + 0xA0, &cellCount, 8) || read(record + 0xE0, &areaCount, 8))
        return 0;
    if (read((uintptr_t)cellCount, &d->cellCount, 4) || read((uintptr_t)areaCount, &d->areaCount, 4)) return 0;
    d->vertices = (uintptr_t)vertices, d->corners = (uintptr_t)corners, d->cells = (uintptr_t)cells, d->areas = (uintptr_t)areas;
    return d->vertices && d->corners && d->cells && d->areas && d->areaCount && d->areaCount <= LS_MAX_AREAS && d->cellCount &&
           d->cellCount <= LS_MAX_CELLS;
}

/* The map's middle in the generator's coordinates: it works in [0, extent), unless its areas reach below 0. */
static void LsMiddle(LsRead read, const LsData* d, float extent, float* x, float* y)
{
    float at[2], low = 0.0f;
    for (uint32_t i = 0; i < d->areaCount; i++)
    {
        if (read(d->areas + (uintptr_t)i * LS_AREA + 0x80, at, 8)) continue;
        if (at[0] < low) low = at[0];
    }
    *x = *y = low < -1.0f ? 0.0f : extent * 0.5f;
}

static float LsWeigh(LsHeight height, float x, float y, float own, float* target, void* user)
{
    *target = own;
    float w = height(x, y, target, user);
    if (!(w > 0.0f) || !(*target > -LS_MAX_HEIGHT && *target < LS_MAX_HEIGHT)) return 0.0f;
    return w < 1.0f ? w : 1.0f;
}

static void LsAreas(LsRead read, const LsData* d, LsHeight height, void* user, LsDone* done)
{
    int first = 1;
    for (uint32_t i = 0; i < d->areaCount; i++)
    {
        uintptr_t area = d->areas + (uintptr_t)i * LS_AREA;
        float v[3], target; /* x, y, height */
        if (read(area + 0x80, v, 12) || !(v[2] > -LS_MAX_HEIGHT && v[2] < LS_MAX_HEIGHT)) { done->bad++; continue; }
        if (first || v[2] < done->low) done->low = v[2];
        if (first || v[2] > done->high) done->high = v[2];
        first = 0;
        float w = LsWeigh(height, v[0] - done->middleX, v[1] - done->middleY, v[2], &target, user);
        if (w <= 0.0f) continue;
        float h = v[2] + (target - v[2]) * w;
        memcpy((void*)(area + 0x88), &h, 4);
        done->areas++;
    }
}

/* One end of an edge: its corner's height, once (a corner is named by several edges). */
static void LsCorner(LsRead read, const LsData* d, uint64_t vertex, uint8_t* seen, LsHeight height, void* user, LsDone* done)
{
    uint64_t offset = vertex - (uint64_t)d->vertices;
    if (vertex < d->vertices || offset % LS_VERTEX || offset / LS_VERTEX >= LS_MAX_CORNERS) { done->bad++; return; }
    uint32_t index = (uint32_t)(offset / LS_VERTEX);
    if (seen[index]) return;
    seen[index] = 1;
    float at[2], own, target;
    uintptr_t corner = d->corners + (uintptr_t)index * 4;
    if (read((uintptr_t)vertex, at, 8) || read(corner, &own, 4)) { done->bad++; return; }
    float w = LsWeigh(height, at[0] - done->middleX, at[1] - done->middleY, own, &target, user);
    if (w <= 0.0f) return;
    float h = own * (1.0f - w);
    memcpy((void*)corner, &h, 4);
    done->corners++;
}

static void LsCellCorners(LsRead read, const LsData* d, uint32_t cell, uint8_t* seen, LsHeight height, void* user, LsDone* done)
{
    for (int k = 0; k < LS_EDGES; k++)
    {
        uint64_t edge, ends[2];
        if (read(d->cells + (uintptr_t)cell * LS_CELL + 8 + 8u * k, &edge, 8) || edge == 0) return;
        if (read((uintptr_t)edge, ends, 16)) { done->bad++; continue; }
        LsCorner(read, d, ends[0], seen, height, user, done);
        LsCorner(read, d, ends[1], seen, height, user, done);
    }
}

/* Writes the shape. The arrays are the game's heap: read first, then written. 0 when there was no memory for it. */
static int LsApply(LsRead read, const LsData* d, float extent, LsHeight height, void* user, LsDone* done)
{
    memset(done, 0, sizeof *done);
    uint8_t* seen = (uint8_t*)calloc(LS_MAX_CORNERS, 1);
    if (seen == NULL) return 0;
    LsMiddle(read, d, extent, &done->middleX, &done->middleY);
    LsAreas(read, d, height, user, done);
    for (uint32_t c = 0; c < d->cellCount; c++) LsCellCorners(read, d, c, seen, height, user, done);
    free(seen);
    return 1;
}

#endif
