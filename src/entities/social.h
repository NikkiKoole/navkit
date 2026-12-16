// social.h - the social need: company (docs/todo/social/joint-activities.md "Starting")
//
// moverSocial[i]: 1 = had plenty of company, 0 = very lonely. Awake and with nobody, it goes
// down (socialDrainGH game hours from full to empty); in company it goes up (socialGainGH from
// empty to full), faster with friends, slower with strangers, not at all with someone it
// dislikes. Company = a talk, a gathering, a walk together, table talk, a game.
// Only where people have a social life: the game rule talkEnabled (and the setting socialNeed),
// and someone else in the world (a lone survivor isn't lonely for what it can't change).
// Low: the moodlets Lonely / Very lonely; after time together: Good company (mood.c).
// Saved (v120): one float per mover after the purses; older saves: everyone 1.
#ifndef SOCIAL_H
#define SOCIAL_H
#include <stdbool.h>
#include "mover.h"

extern float moverSocial[MAX_MOVERS];
extern bool socialNeedEnabled;   // setting socialNeed (also needs talkEnabled)
extern float socialDrainGH;      // game hours from full to empty, awake and alone
extern float socialGainGH;       // game hours from empty to full, in a friend's company

#define SOCIAL_LONELY        0.3f   // below: Lonely
#define SOCIAL_VERY_LONELY   0.1f   // below: Very lonely
#define SOCIAL_GOOD_COMPANY  0.8f   // above, in company: Good company

void SocialResetAll(void);       // everyone 1 (new world, older save)
void SocialResetMover(int moverIdx);
bool SocialActive(void);         // the need runs (socialNeed + talkEnabled + 2 or more movers)
void SocialTick(void);           // after the talks and games (uses gameDeltaTime)
// Who it is with right now (talk, gathering, walk, table, game): fills out[] (up to max),
// returns how many; 0 = nobody
int SocialCompany(int moverIdx, int* out, int max);
// Light company (counts SOCIAL_LIGHT): working within a few cells of someone else working, in
// your town workplace with anyone else there (the cook and the diner's customers, both ways), or
// housemates both at home and awake. Fills out[], returns how many
#define SOCIAL_LIGHT 0.5f
extern bool socialLightOn;              // setting socialLight
extern double socialLightSeconds;       // game seconds in light company only (not saved)
int SocialLightCompany(int moverIdx, int* out, int max);
// The herd as company: at work with a tame animal within a few cells (counts half of light
// company, like a stranger's). Returns the animal, -1 = none
extern double socialHerdSeconds;        // game seconds with the herd only (not saved)
int SocialHerdCompany(int moverIdx);
// Both seated at tables (eating, lingering, out for company), the same one or near by
bool SocialSeatedNear(int i, int j);
// Company gain multiplier for i with these others: from how much it likes them (0 = disliked)
float SocialCompanyScale(int moverIdx, const int* others, int n);

// Going out for company: a lonely, free mover walks to a seat at a table where people it likes
// sit, or at a meeting place (a town's diner), sits down and stays while it has company
// (ACT_SOCIALISE, action_queue.h). Only while the social need runs.
extern bool socialGoOut;         // setting goOut
extern float socialGoOutBelow;   // setting goOutBelow: social under this, it goes out
extern float socialDropInGH;     // setting dropIn: chances per free game hour of dropping in where people sit
extern long socialDropIns;       // outings that were drop-ins (not saved)
extern long socialOutings;       // outings started (not saved)
extern long socialOutingsMet;    // of them, found company (not saved)
extern long socialInvites;       // of them, asked along by another (not saved)
extern double socialCompanySeconds, socialOutCompanySeconds;   // game seconds in company: all, out (not saved)
void SocialGoOutTick(float dt);
void SocialGoOutClear(void);
bool SocialGoOutBusy(int moverIdx);
bool SocialGoOutDescribe(int moverIdx, char* buf, int len);

#endif // SOCIAL_H
