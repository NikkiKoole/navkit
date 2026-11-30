// describe.h - What the game says about an entity, as lines of text with a tone.
//
// One describe function per entity type builds the lines; each place that shows
// them decides how: the hover tooltip maps tones to colors, the CLI inspector
// prints them plainly, a future inspector panel can lay them out its own way.
// So a label like "Peckish" or a projection like "starving in 3.2h" is written
// once, here, instead of in every screen.
//
// No drawing and no raylib colors here (tones are semantic), so tests can check
// what an entity says.
#ifndef DESCRIBE_H
#define DESCRIBE_H

#include <stdbool.h>
#include <stddef.h>
#include "../entities/items.h"

typedef enum {
    DESC_NORMAL,        // plain fact
    DESC_MUTED,         // nothing/none, inactive
    DESC_GOOD,          // need satisfied, job running
    DESC_GREAT,         // very good (top mood)
    DESC_MILD,          // first warning step
    DESC_WARN,          // needs attention soon
    DESC_BAD,           // critical
    DESC_INFO,          // neutral detail (traits, equipment, targets)
    DESC_COLD,          // dangerously cold
    DESC_WATER,         // drinking
    DESC_HEADER_FEMALE, // title line, female
    DESC_HEADER_MALE,   // title line, male
    DESC_TITLE,         // title line (animals, cells, buildings)
    DESC_SOFT_BAD,      // bad but not alarming: rotten food, a hunter on its way
    DESC_SOFT_WARN,     // stale food
    DESC_BLUE,          // blue things (test crates)
    DESC_ICE,           // frozen water
    DESC_STEAM,         // steam
    DESC_BURNT,         // burned cells
    DESC_BILL,          // a workshop bill line
} DescTone;

typedef enum {
    DESC_PLAYER,        // what a player cares about: needs, mood, job, gear
    DESC_DEBUG,         // plus position, path, repath, stuck, job targets, transport
} DescDetail;

#define DESC_MAX_LINES 40
#define DESC_LINE_LEN  96

typedef struct {
    char text[DESC_LINE_LEN];
    DescTone tone;
} DescLine;

typedef struct {
    DescLine lines[DESC_MAX_LINES];
    int count;
} DescLines;

// Append one line (ignored when full). printf-style, format-checked.
void DescAdd(DescLines* d, DescTone tone, const char* fmt, ...) __attribute__((format(printf, 3, 4)));

// "Oak Planks", "Granite Rock", "Berries": an item's display name with material.
void DescItemName(const Item* item, char* out, size_t outSize);

// Need labels shared by every screen: level 0..1 -> word + tone.
const char* HungerLabel(float hunger, DescTone* tone);
const char* ThirstLabel(float thirst, DescTone* tone);
const char* BladderLabel(float bladder, DescTone* tone);
const char* EnergyLabel(float energy, DescTone* tone);
const char* SocialLabel(float social, DescTone* tone);   // the social need (social.h)
const char* BodyTempLabel(float bodyTemp, DescTone* tone);
DescTone MoodTone(float mood);

// Mover `idx` from the live game state (movers[], jobs, items[], furniture[]).
void DescribeMover(int idx, DescDetail detail, DescLines* out);
void DescribeMoverPlan(int idx, DescLines* out);   // "Now: Going to a tap (Parched)", "Then: ..." (plan.h)

// A need as a bar for a panel: short label, its word ("Parched"), fill 0..1 (< 0: no bar, just
// the word, e.g. body temperature), tone, and the full line ("Thirst: 58% (Hydrated) —
// dehydrating in 9.3h") for a tooltip. The text lines of DescribeMover use the same `detail`.
typedef struct {
    const char* label;
    const char* word;
    float fill;
    DescTone tone;
    char detail[DESC_LINE_LEN];
} DescBar;
#define DESC_MAX_BARS 8

// A person as a panel shows them (the inspector's player view), in blocks:
// who (name, mood word, drafted + traits), the plan and what it is in the middle of with others,
// the needs as bars, and three tabs (each says something when empty). No "none" lines and
// nothing the bars or the plan already say.
typedef enum { DESC_CARD_MOOD, DESC_CARD_PEOPLE, DESC_CARD_GEAR, DESC_CARD_TAB_COUNT } DescCardTab;
typedef struct {
    DescLine title;       // name
    DescLine mood;        // "Neutral" in the mood's tone (empty when mood is off)
    DescLine subtitle;    // "Drafted, Swimmer" (may be empty)
    DescBar bars[DESC_MAX_BARS];
    int barCount;
    DescLines plan;       // DescribeMoverPlan
    DescLines now;        // talking with, gathered round, visiting, playing, by train (may be empty)
    DescLines tabs[DESC_CARD_TAB_COUNT];   // Mood: moodlets; People: home, work, company, who it
                                           // knows; Gear: hands, tool, clothing, back, load, money
} DescMoverCard;
void DescribeMoverCard(int idx, DescMoverCard* out);
DescTone PlanSourceTone(int source);              // a PlanSource's tone: need, you asked, work, own idea

// Animal `idx`: type, behavior, state, grazing/walking/hunting detail, hunt marks.
void DescribeAnimal(int idx, DescLines* out);

// A map cell: type (tree kind, harvest), wall/floor material, dirt, room, farm plot,
// wetness, temperature and sources, insulation, water, fire, steam, smoke.
// An unexplored cell (fog of war) is just "Unexplored".
void DescribeCell(int x, int y, int z, DescLines* out);

// Water on a cell: level, mover speed, source/drain, pressure, stable. No lines when
// the cell has no water or is unexplored.
void DescribeWater(int x, int y, int z, DescLines* out);

// A construction blueprint: recipe, status, delivered materials, stage, who builds.
void DescribeBlueprint(int idx, DescLines* out);

// A designation on a cell: what, target cell, worker/progress or why it waits
// (unreachable, missing tool). No lines when the cell has none.
void DescribeDesignation(int x, int y, int z, DescLines* out);
const char* DesignationDisplayName(int designationType);   // "Mining", "Chop Tree", ...

// Workshop, in pieces so a panel can put buttons between them:
// status (title, position, deconstruction, crafter, blocked/waiting and what is
// missing, burning), one bill (line + "Needs:" when inputs are missing), the
// linked input stockpiles, and a recipe as "Name (Rock -> Blocks)".
void DescribeWorkshopStatus(int wsIdx, DescLines* out);
void DescribeWorkshopBill(int wsIdx, int billIdx, bool marked, DescLines* out);   // appends
void DescribeWorkshopLinks(int wsIdx, DescLines* out);                            // appends
void WorkshopRecipeSummary(int wsIdx, int recipeIdx, char* buf, size_t size);

// A workshop as a panel shows it (inspector): its name, one status line (who works it and on
// what, or why nothing happens) with the craft's progress, per bill its name, count and what
// it is missing, and where it takes its inputs from.
#define DESC_CARD_BILLS 10
typedef struct {
    DescLine name;        // recipe name; tone: paused / no storage / normal
    DescLine count;       // "2/5", "have 12/20", "" for forever
    DescLine needs;       // "needs Clay + fuel" (empty when it can run)
    DescLine paused;      // "Paused" / "No storage" (empty when running)
} DescBillCard;
typedef struct {
    DescLine title;       // "Stonecutter"
    DescLine status;      // "Kira: Cut Stone Blocks", "Waiting for Clay x1", "Nobody to work it", ...
    float progress;       // the craft (or burn) underway, 0..1; < 0: no bar
    DescBillCard bills[DESC_CARD_BILLS];
    int billCount;
    DescLine links;       // "Takes from any stockpile" / "Takes from stockpile #2, #5"
} DescWorkshopCard;
void DescribeWorkshopCard(int wsIdx, DescWorkshopCard* out);

// Stockpile: title, priority, stack size, containers, storage (bad when overfull),
// fill meter. Filters are shown by the screens that edit them.
void DescribeStockpile(int spIdx, DescLines* out);
// A stockpile as a panel shows it (inspector): title, a shop line, how full (numbers for a
// bar), and what it holds ("Holds: Log 6, Rock 4, Berries 2, 3 more kinds"; "Empty").
typedef struct {
    DescLine title;
    DescLine shop;        // "For sale, till: 3 coins" (empty when not a shop)
    int used, capacity, cells;
    float fill;           // 0..1
    DescTone fillTone;    // bad when overfull
    DescLine holds;
} DescStockpileCard;
void DescribeStockpileCard(int spIdx, DescStockpileCard* out);
// A town lot (town.c): a home's people and pantry, a workplace's hours, staff and stores, a
// farm's field, a granary's stock. Used by the inspector and --describe-lot.
void DescribeLot(int lot, DescLines* out);
// A lever or pressure plate (mechanisms.h): on / off, what it does, its links and their targets' state
void DescribeMechanism(int idx, DescLines* out);
// The town in one line (people, homeless, jobless, food) for the play HUD's overview bar
void DescribeTownOverview(char* buf, int len);
// "[|||||     ] 50%": ratio 0..1 as a text meter `width` bars wide
void DescFillMeter(char* out, size_t outSize, float ratio, int width);

// A train station: track cell, platform size, people waiting.
void DescribeStation(int idx, DescLines* out);

// One item as a line: "#12: Oak Planks x3 (Stockpile Fresh +10% hydration warm)".
void DescribeItemLine(int idx, DescLines* out);
// The items on one cell: a "Cell (x,y): N units" title, then one line per item.
void DescribeItemsAt(const int* itemIndices, int itemCount, int cellX, int cellY, DescLines* out);

#endif
