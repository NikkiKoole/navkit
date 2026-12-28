// work_motion.c - one motion per kind of work (see work_motion.h). Drawing only.
#include "work_motion.h"
#include "jobs.h"
#include "workshops.h"
#include <math.h>

#define WM_PI 3.14159265f

bool workMotions = true;
bool workSquash = false;

static const char* wmNames[MOTION_COUNT] = {
    "none", "strike", "hammer", "saw", "stir", "shuttle", "stoop", "hoe", "pour", "sweep", "pump",
};

const char* WorkMotionName(WorkMotion m) {
    return (m >= 0 && m < MOTION_COUNT) ? wmNames[m] : "?";
}

static WorkMotion WMForWorkshop(int ws) {
    switch (ws) {
        case WORKSHOP_STONECUTTER:   return MOTION_HAMMER;    // chisel and mallet
        case WORKSHOP_SAWMILL:       return MOTION_SAW;
        case WORKSHOP_CARPENTER:     return MOTION_HAMMER;
        case WORKSHOP_BUTCHER:       return MOTION_STRIKE;    // the cleaver
        case WORKSHOP_TANNING_RACK:  return MOTION_SAW;       // scraping the hide
        case WORKSHOP_ROPE_MAKER:
        case WORKSHOP_LOOM:
        case WORKSHOP_TAILOR:        return MOTION_SHUTTLE;
        case WORKSHOP_COUNTER:       return MOTION_SHUTTLE;   // quick hands: buns, sandwiches
        case WORKSHOP_DRYING_RACK:   return MOTION_STOOP;     // hanging things up
        case WORKSHOP_COMPOST_PILE:  return MOTION_HOE;       // forking it over
        case WORKSHOP_KILN:
        case WORKSHOP_CHARCOAL_PIT:
        case WORKSHOP_HEARTH:
        case WORKSHOP_CAMPFIRE:
        case WORKSHOP_GROUND_FIRE:
        case WORKSHOP_STOVE:
        case WORKSHOP_SMOKEHOUSE:                             // poking the fire, stirring the pot
        case WORKSHOP_QUERN:                                  // the grinding stone goes round
        case WORKSHOP_MUD_MIXER:
        case WORKSHOP_BREWING_VAT:   return MOTION_STIR;
        case WORKSHOP_KEG_TAP:       return MOTION_PUMP;
        default:                     return MOTION_HAMMER;
    }
}

WorkMotion WorkMotionFor(int jobType, int workshopType) {
    switch (jobType) {
        case JOBTYPE_MINE:
        case JOBTYPE_CHANNEL:
        case JOBTYPE_DIG_RAMP:
        case JOBTYPE_REMOVE_RAMP:
        case JOBTYPE_REMOVE_FLOOR:
        case JOBTYPE_DIG_ROOTS:
        case JOBTYPE_CHOP:
        case JOBTYPE_CHOP_FELLED:
        case JOBTYPE_GATHER_TREE:
        case JOBTYPE_KNAP:
        case JOBTYPE_DECONSTRUCT_WORKSHOP:
        case JOBTYPE_REMOVE_BELT:
        case JOBTYPE_BLAST:                 return MOTION_STRIKE;
        case JOBTYPE_BUILD:
        case JOBTYPE_DOOR:
        case JOBTYPE_IGNITE_WORKSHOP:       return MOTION_HAMMER;   // flint on steel
        case JOBTYPE_HARVEST_CROP:
        case JOBTYPE_HARVEST_BERRY:
        case JOBTYPE_GATHER_REEDS:
        case JOBTYPE_GATHER_GRASS:
        case JOBTYPE_GATHER_SAPLING:
        case JOBTYPE_PLANT_CROP:
        case JOBTYPE_PLANT_SAPLING:
        case JOBTYPE_TEND_CROP:             return MOTION_STOOP;
        case JOBTYPE_TILL:                  return MOTION_HOE;
        case JOBTYPE_WATER_CROP:
        case JOBTYPE_FERTILIZE:
        case JOBTYPE_FILL_WATER_POT:        return MOTION_POUR;
        case JOBTYPE_CLEAN:                 return MOTION_SWEEP;
        case JOBTYPE_WORK_PUMP:
        case JOBTYPE_PULL_LEVER:
        case JOBTYPE_MILK:                  return MOTION_PUMP;
        case JOBTYPE_CRAFT:                 return WMForWorkshop(workshopType);
        default:                            return MOTION_NONE;
    }
}

float WorkMotionPeriod(WorkMotion m) {
    switch (m) {
        case MOTION_STRIKE:  return 0.75f;
        case MOTION_HAMMER:  return 0.80f;
        case MOTION_SAW:     return 0.90f;
        case MOTION_STIR:    return 0.80f;
        case MOTION_SHUTTLE: return 1.20f;
        case MOTION_STOOP:   return 1.60f;
        case MOTION_HOE:     return 1.10f;
        case MOTION_POUR:    return 1.80f;
        case MOTION_SWEEP:   return 1.10f;
        case MOTION_PUMP:    return 0.70f;
        default:             return 1.0f;
    }
}

static unsigned WMHash(unsigned a, unsigned b) {
    unsigned h = a * 2654435761u ^ (b + 0x9e3779b9u + (a << 6) + (a >> 2));
    h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12; h *= 0x297a2d39u; h ^= h >> 15;
    return h;
}

static float WMSmooth(float x) {          // 0..1 eased in and out
    if (x <= 0.0f) return 0.0f;
    if (x >= 1.0f) return 1.0f;
    return x * x * (3.0f - 2.0f * x);
}

static float WMLerp(float a, float b, float x) { return a + (b - a) * x; }

// Squash on impact: wider and lower; k 0..1
static void WMSquash(WorkPose* p, float k) {
    p->scaleX = 1.0f + 0.14f * k;
    p->scaleY = 1.0f - 0.14f * k;
}

WorkPose WorkMotionPose(WorkMotion m, float t, unsigned seed, float tempo, float strength) {
    WorkPose p = {0.0f, 0.0f, 1.0f, 1.0f, 0.0f};
    if (m <= MOTION_NONE || m >= MOTION_COUNT || t < 0.0f) return p;
    if (tempo < 0.1f) tempo = 0.1f;
    float loops = t * tempo / WorkMotionPeriod(m);
    unsigned loop = (unsigned)loops;
    float u = loops - (float)loop;             // 0..1 through this loop
    // A breather: about one loop in nine stands still (never the first: work starts at once)
    if (loop > 0 && WMHash(seed, loop * 31u + (unsigned)m) % 9u == 0u) return p;
    float a = strength;

    switch (m) {
    case MOTION_STRIKE: {
        // 0-.55 pull back slowly, .55-.65 swing through, .65-.8 hold the hit, .8-1 recover
        const float back = -0.09f, hit = 0.07f;
        if (u < 0.55f)      p.forward = back * WMSmooth(u / 0.55f);
        else if (u < 0.65f) { float k = (u - 0.55f) / 0.10f; p.forward = WMLerp(back, hit, k * k); }
        else if (u < 0.80f) { p.forward = hit; WMSquash(&p, 1.0f - (u - 0.65f) / 0.15f); }
        else                p.forward = hit * (1.0f - WMSmooth((u - 0.80f) / 0.20f));
        if (u < 0.55f) p.scaleY = 1.0f + 0.05f * WMSmooth(u / 0.55f);   // drawn up for the swing
        if (u < 0.55f)      p.lift = 0.06f * WMSmooth(u / 0.55f);          // up on the toes...
        else if (u < 0.65f) p.lift = 0.06f * (1.0f - (u - 0.55f) / 0.10f); // ...down with the hit
        break;
    }
    case MOTION_HAMMER: {
        // two knocks (0-.15, .22-.37), the rest a beat
        float v = -1.0f;
        if (u < 0.15f) v = u / 0.15f;
        else if (u >= 0.22f && u < 0.37f) v = (u - 0.22f) / 0.15f;
        if (v >= 0.0f) {
            float s = sinf(v * WM_PI);
            p.forward = 0.045f * s;
            p.lift = 0.045f * s;                    // a little hop per knock
            if (v > 0.5f) WMSquash(&p, 0.6f * s);
        }
        break;
    }
    case MOTION_SAW: {
        float s = sinf(u * 2.0f * WM_PI);
        p.side = 0.12f * s;
        p.forward = s > 0.0f ? 0.025f * s : 0.0f;   // leaning in on the push
        break;
    }
    case MOTION_STIR: {
        float ang = u * 2.0f * WM_PI;               // a circle through the rest pose
        p.side = 0.055f * sinf(ang);
        p.forward = 0.055f * (1.0f - cosf(ang)) * 0.8f;
        break;
    }
    case MOTION_SHUTTLE: {
        // four quick passes in the first three quarters, then still (the next row)
        if (u < 0.75f) p.side = 0.045f * sinf(u / 0.75f * 4.0f * 2.0f * WM_PI);
        else {                                      // a little nod, or a hop
            float s = sinf((u - 0.75f) / 0.25f * WM_PI);
            p.scaleY = 1.0f - 0.04f * s;
            p.lift = 0.05f * s;
        }
        break;
    }
    case MOTION_STOOP: {
        // down (0-.3), stay (-.5), up (-.7), still; each pick a step to one side
        float k;
        if (u < 0.30f)      k = WMSmooth(u / 0.30f);
        else if (u < 0.50f) k = 1.0f;
        else if (u < 0.70f) k = 1.0f - WMSmooth((u - 0.50f) / 0.20f);
        else                k = 0.0f;
        p.forward = -0.07f * k;                     // toward the ground: down the screen
        p.scaleY = 1.0f - 0.16f * k;
        p.scaleX = 1.0f + 0.08f * k;
        float spot = (float)((int)(WMHash(seed ^ 0x5bd1u, loop) % 3u) - 1);   // -1, 0, 1
        p.side = 0.05f * spot * k;                  // reaches for this pick's plant
        if (u >= 0.50f && u < 0.56f) { float w = (u - 0.50f) / 0.06f; p.scaleY -= 0.05f * sinf(w * WM_PI); }   // the tug
        if (u >= 0.50f && u < 0.72f) p.lift = 0.07f * sinf((u - 0.50f) / 0.22f * WM_PI);   // up it comes: a hop
        break;
    }
    case MOTION_HOE: {
        // reach (0-.25), chop down (.25-.35), pull back (.35-.8), return
        const float reach = 0.08f, pull = -0.05f;
        if (u < 0.25f)      { float k = WMSmooth(u / 0.25f); p.forward = reach * k; p.scaleY = 1.0f + 0.07f * k; p.lift = 0.06f * k; }
        else if (u < 0.35f) { p.forward = reach; WMSquash(&p, 1.0f - (u - 0.25f) / 0.10f); p.lift = 0.06f * (1.0f - (u - 0.25f) / 0.10f); }
        else if (u < 0.80f) p.forward = WMLerp(reach, pull, WMSmooth((u - 0.35f) / 0.45f));
        else                p.forward = pull * (1.0f - WMSmooth((u - 0.80f) / 0.20f));
        break;
    }
    case MOTION_POUR: {
        float s = sinf(u * 2.0f * WM_PI);
        p.side = 0.09f * s;
        p.forward = 0.03f * sinf(u * WM_PI);        // bent over the row
        p.scaleY = 1.0f - 0.05f * sinf(u * WM_PI);
        break;
    }
    case MOTION_SWEEP: {
        float s = sinf(u * 2.0f * WM_PI);
        p.side = 0.13f * s;
        p.forward = 0.04f * s * s;                  // an arc: forward at both ends
        break;
    }
    case MOTION_PUMP: {
        float s = sinf(u * WM_PI);
        s = s * s;
        p.forward = -0.03f * s;                     // pressing down
        p.scaleY = 1.0f - 0.13f * s;
        p.scaleX = 1.0f + 0.07f * s;
        p.lift = 0.08f * s;                         // hops: up and down with the handle
        break;
    }
    default: break;
    }
    p.forward *= a;
    p.side *= a;
    p.scaleX = 1.0f + (p.scaleX - 1.0f) * a;
    p.scaleY = 1.0f + (p.scaleY - 1.0f) * a;
    p.lift *= a;
    return p;
}
