// work_motion.h - how a working mover moves: one motion per kind of work (drawing only)
//
// A motion is a short loop (one swing, one pick, one stroke) that starts and ends at rest,
// so a mover can skip a loop now and then (a breather) without a jump. Poses are in cell
// fractions: forward = toward the work, side = across it; scale is a squash/stretch of the
// sprite (1 = as is). Nothing here touches the sim: no state, no saves.
#ifndef WORK_MOTION_H
#define WORK_MOTION_H

#include <stdbool.h>

typedef enum {
    MOTION_NONE,
    MOTION_STRIKE,    // pick, axe, cleaver: slow pull back, fast hit, a squash on the hit
    MOTION_HAMMER,    // building, carpentry: two short knocks, then a beat
    MOTION_SAW,       // long even strokes across the bench
    MOTION_STIR,      // a small circle: pot, vat, quern, poking a fire
    MOTION_SHUTTLE,   // loom, needle, rope: quick little side to side, a still moment per row
    MOTION_STOOP,     // picking and planting: bend down, up, a step aside, again
    MOTION_HOE,       // tilling: reach, chop down, pull back
    MOTION_POUR,      // watering, spreading: a slow sweep
    MOTION_SWEEP,     // cleaning: wide arcs
    MOTION_PUMP,      // pump handle, lever, milking: a steady squeeze
    MOTION_COUNT
} WorkMotion;

typedef struct {
    float forward, side;   // cell fractions along / across the work direction
    float scaleX, scaleY;  // sprite squash / stretch (drawn only with the setting workSquash)
    float lift;            // a hop: cell fractions up the screen (drawn when workSquash is off)
} WorkPose;

// The motion for a job type; crafts (and lighting a workshop) by the workshop's type
// (pass -1 when there is none).
WorkMotion WorkMotionFor(int jobType, int workshopType);

// The loop length in seconds at tempo 1.
float WorkMotionPeriod(WorkMotion m);

// The pose at time t (seconds since the work started) for mover `seed` (any stable number,
// the mover's index). tempo scales the speed, strength the size of the moves (both ~1).
// Some loops, picked from the seed, are a breather: the pose at rest.
WorkPose WorkMotionPose(WorkMotion m, float t, unsigned seed, float tempo, float strength);

const char* WorkMotionName(WorkMotion m);

extern bool workMotions;   // setting: working movers move (off: they stand still)
extern bool workSquash;    // setting: squash and stretch instead of little hops

#endif
