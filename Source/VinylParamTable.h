// Single source of truth for every parameter of Boom Bap Vinyl (JUCE-free).
#pragma once

#include <cmath>
#include <cstddef>
#include "VinylDSP.h"

namespace bwp
{
enum Kind { kFloat = 0, kBool = 1, kChoice = 2 };

struct Def
{
    const char* id;
    const char* name;
    const char* caption;
    const char* section;
    Kind        kind;
    float       lo, hi, step, skew, def;
    const char* unit;
    int         decimals;
    const char* choices;
    double bbw::Params::* d;
    bool   bbw::Params::* b;
    int    bbw::Params::* i;
    const char* tip;
};

#define BWP_F(id, name, cap, sec, member, lo, hi, step, def, unit, dec, tip) \
    { id, name, cap, sec, bwp::kFloat, lo, hi, step, 1.f, def, unit, dec, nullptr, &bbw::Params::member, nullptr, nullptr, tip }
#define BWP_B(id, name, cap, sec, member, def, tip) \
    { id, name, cap, sec, bwp::kBool, 0, 1, 1, 1, def ? 1.0f : 0.0f, "", 0, nullptr, nullptr, &bbw::Params::member, nullptr, tip }
#define BWP_C(id, name, cap, sec, member, choices, def, tip) \
    { id, name, cap, sec, bwp::kChoice, 0, 0, 1, 1, (float) (def), "", 0, choices, nullptr, nullptr, &bbw::Params::member, tip }

inline const Def* defs (size_t& count)
{
    static const Def table[] =
    {
        BWP_B ("monoOn",    "Mono Bass On",    "Mono bass",   "CUT (LATHE)", monoOn, true,
               "A cutting lathe cannot cut wide bass: it would throw the needle out of the groove. Below the set frequency the record is mono, like every real pressing."),
        BWP_F ("monoHz",    "Mono Below",      "Below",       "CUT (LATHE)", monoHz, 60.f, 300.f, 5.f, 150.f, "Hz", 0,
               "Bass below this frequency is made mono. Your kick and bass keep their punch; only stereo width in the lows goes."),
        BWP_B ("essOn",     "Highs Limiter On", "Highs limiter", "CUT (LATHE)", essOn, true,
               "The cutter head cannot follow very loud S sounds and harsh highs, so the cutting engineer holds them down. Only acts when they get loud."),
        BWP_F ("essAmt",    "Highs Limiter Amount", "Amount", "CUT (LATHE)", essAmt, 0.f, 1.f, 0.01f, 0.5f, "%", 0,
               "How early and how hard it holds loud highs down. 0 % = off. Quiet and normal-level highs are not touched."),

        BWP_B ("sepOn",     "Separation On",   "Separation",  "SEPARATION", sepOn, true,
               "A groove cannot keep left and right apart. The image gets narrower and slightly blurred, most of all in the highs."),
        BWP_F ("sepAmt",    "Separation Amount", "Amount",    "SEPARATION", sepAmt, 0.f, 1.f, 0.01f, 0.5f, "%", 0,
               "How much left and right leak into each other. 50 % is a normal good pressing."),

        BWP_B ("grooveOn",  "Groove On",       "Groove",      "GROOVE", grooveOn, true,
               "The needle cannot trace very fast wiggles: loud highs (S, hats, snares) get a soft fuzzy distortion that grows with level."),
        BWP_F ("grooveAmt", "Groove Distortion", "Distortion", "GROOVE", grooveAmt, 0.f, 1.f, 0.01f, 0.5f, "%", 0,
               "How much. It only appears on loud bright sounds, so quiet parts and the low end stay clean."),
        BWP_F ("groovePos", "Inside of Record", "Inside",     "GROOVE", groovePos, 0.f, 1.f, 0.01f, 0.35f, "%", 0,
               "0 % = outer groove (clean). 100 % = inner groove: the groove moves slower under the needle, so the highs distort more and dull."),

        BWP_B ("cartOn",    "Cartridge On",    "Cartridge",   "CARTRIDGE", cartOn, true,
               "A small presence bump in the upper mids and a rounded top end, like a real cartridge."),
        BWP_F ("cartTop",   "Cartridge Top End", "Top end",   "CARTRIDGE", cartTop, 9000.f, 18000.f, 100.f, 14000.f, "Hz", 0,
               "Where the highs start to round off."),
        BWP_F ("cartBump",  "Cartridge Presence", "Presence", "CARTRIDGE", cartBump, 0.f, 3.f, 0.1f, 1.2f, "dB", 1,
               "Upper-mid bump around 4 kHz."),

        BWP_B ("rumbleOn",  "Rumble On",       "Rumble",      "RUMBLE & WARP", rumbleOn, true,
               "Very low motor and bearing rumble that breathes once per turn. Felt on big speakers, not heard on a phone."),
        BWP_F ("rumbleAmt", "Rumble Amount",   "Rumble",      "RUMBLE & WARP", rumbleAmt, 0.f, 1.f, 0.01f, 0.4f, "%", 0, "Level of the rumble."),
        BWP_B ("warpOn",    "Warp On",         "Warp",        "RUMBLE & WARP", warpOn, true,
               "No record is perfectly flat or centred: a tiny pitch and level movement once per turn (every 1.8 seconds at 33 rpm)."),
        BWP_F ("warpAmt",   "Warp Amount",     "Warp",        "RUMBLE & WARP", warpAmt, 0.f, 1.f, 0.01f, 0.4f, "%", 0, "How far the record is off."),

        BWP_B ("crackOn",   "Crackle On",      "Crackle",     "CRACKLE", crackOn, true,
               "Dust ticks, pops with the low thump of the arm, scratches that repeat every turn, and the frying sound of the groove. Reacts a little to the music."),
        BWP_C ("crackCond", "Record Condition", "Condition",  "CRACKLE", crackCond, "Mint|Played|Worn|Beat up", 1,
               "How used the record is: how much dust, how many pops, how many scratches."),
        BWP_C ("crackSpeed", "Record Speed",   "Speed",       "CRACKLE", crackSpeed, "33 rpm|45 rpm", 0,
               "Sets how often the scratches repeat (every 1.8 s or every 1.33 s) and the warp and rumble rhythm."),
        BWP_F ("crackAmt",  "Crackle Amount",  "Dust",        "CRACKLE", crackAmt, 0.f, 1.f, 0.01f, 0.5f, "%", 0, "Dust and scratch level."),
        BWP_F ("crackPops", "Pops Amount",     "Pops",        "CRACKLE", crackPops, 0.f, 1.f, 0.01f, 0.5f, "%", 0, "How many bigger pops (with the low thump)."),
        BWP_F ("crackSurface", "Surface Noise", "Surface",    "CRACKLE", crackSurface, 0.f, 1.f, 0.01f, 0.5f, "%", 0, "The constant frying and rustle of the groove."),
        BWP_F ("crackReact", "React to Music", "React",       "CRACKLE", crackReact, 0.f, 1.f, 0.01f, 0.5f, "%", 0,
               "Louder, busier passages make the needle kick up a bit more noise. 0 % = steady."),
        BWP_F ("record",    "Record",          "Record",      "CRACKLE", record, 1.f, 99.f, 1.f, 1.f, "", 0,
               "Which record you have: where its scratches are and how its dust falls. A new copy picks a random one."),

        BWP_F ("outGain",   "Output",          "Output",      "OUTPUT", outGainDb, -12.f, 12.f, 0.1f, 0.f, "dB", 1, "Final trim, before the safety limiter."),
        BWP_F ("ceiling",   "Ceiling",         "Ceiling",     "OUTPUT", ceilingDb, -3.f, -0.1f, 0.1f, -1.f, "dBTP", 1,
               "Safety limiter. Vinyl noise and distortion are added after the master, so this keeps the final file under the ceiling."),
    };
    count = sizeof (table) / sizeof (table[0]);
    return table;
}

inline void applyValue (bbw::Params& p, const Def& d, float v)
{
    if (d.d) p.*(d.d) = (double) v;
    else if (d.b) p.*(d.b) = v > 0.5f;
    else if (d.i) p.*(d.i) = (int) std::lround (v);
}

inline int choiceCount (const char* choices)
{
    int n = 1;
    for (const char* c = choices; *c; ++c) if (*c == '|') ++n;
    return n;
}
} // namespace bwp
