#pragma once

// =============================================================================
//  FactoryPresets.h
//
//  Act presets added in 1.0 and the full "setups" (eight Acts plus a pattern).
//  Included once, by PluginProcessor.cpp.
//
//  Sessions store a preset by its position in the list, so only ever add to
//  the end. After adding or changing one, run
//      LoopSaboteurTests levels
//  and paste its output over kPresetTrimDb at the bottom.
// =============================================================================
namespace factory
{
    using ActPreset = LoopSaboteurProcessor::ActPreset;
    using Mod       = LoopSaboteurProcessor::LfoPresetEntry;

    // Names for the choice lists, so the table below reads like the knobs.
    enum Div  { d32, d16T, d16, d8T, d8, d4, d2, dBar };
    enum Look { l128, l64, l32, l16, l8, l4, l2, lBar, l2Bars };
    enum Rate { xEighth, xQuarter, xHalf, x1, x2, x4 };
    enum JDiv { j128, j64, j32T, j32, j16T, j16, j8T, j8, j4T, j4 };
    // MOD rates when synced to the host.
    enum MRate { mOff, m32, m16T, m16, m8T, m8, m4, m2, mBar, m2Bars, m4Bars, m8Bars };
    // MOD targets (positions in kLockable).
    enum Target { tPitch = 5, tDecay = 7, tMix = 11, tDrive = 12, tTone = 13, tRing = 16,
                  tStereo = 18, tStretch = 19, tRes = 21, tFold = 22, tStutter = 25 };

    static Mod mod (int shape, int rate, float depth, int target)
    {
        Mod m;
        m.shape = shape; m.rateIdx = rate; m.depth = depth; m.targetSlot = target;
        return m;
    }

    // A neutral, fully wet Act with the timing filled in.
    template <typename Fn>
    static ActPreset act (const char* category, const char* name,
                          int div, int look, int judder, int judderDiv, Fn&& tweak)
    {
        ActPreset p {};
        p.category = category; p.name = name;
        p.divisionIdx = div; p.lookbackIdx = look; p.rateIdx = x1;
        p.judderCount = judder; p.judderDivIdx = judderDiv;
        p.decay = 1.0f; p.mix = 1.0f; p.chance = 1.0f; p.tone = 0.5f;
        tweak (p);
        return p;
    }

    static std::vector<ActPreset> makeActs()
    {
        using P = ActPreset;
        using LSP = LoopSaboteurProcessor;
        using namespace loopsab;
        std::vector<P> v;
        auto add = [&v] (P p) { v.push_back (p); };

        // ---- Chops: the loop, rearranged ------------------------------------
        add (act ("Chops", "Clean Cuts",       d16, l4,   1, j32, [] (P& p) { p.lookbackBehaviour = kLookbackTransient; p.gate = 0.12f; }));
        add (act ("Chops", "Beat Swap",        d4,  l2,   1, j32, [] (P& p) { p.lookbackBehaviour = kLookbackQuantised; }));
        add (act ("Chops", "Last Bar Again",   d4,  lBar, 1, j32, [] (P&)   {}));
        add (act ("Chops", "Wrong Order",      d8,  lBar, 1, j32, [] (P& p) { p.lookbackBehaviour = kLookbackTransient; p.reverseChance = 0.2f; p.chaos = 0.15f; p.chance = 0.75f; }));
        add (act ("Chops", "Kick Keeper",      d16, l8,   2, j32, [] (P& p) { p.freqSplitMode = 2; p.freqSplitHz = 180.0f; p.lookbackBehaviour = kLookbackTransient; p.decay = 0.85f; }));
        add (act ("Chops", "Hat Trick",        d8,  l8,   4, j32, [] (P& p) { p.freqSplitMode = 2; p.freqSplitHz = 3000.0f; p.reverseChance = 0.25f; p.stereo = 0.5f; p.stereoMode = LSP::kStereoPingPong; }));
        add (act ("Chops", "Bassline Burglar", d8,  l4,   1, j32, [] (P& p) { p.freqSplitMode = 1; p.freqSplitHz = 220.0f; p.pitchSt = 7.0f; p.drive = 0.25f; p.driveType = kDriveTube; }));
        add (act ("Chops", "Half Time Hero",   d2,  l2,   1, j32, [] (P& p) { p.rateIdx = xHalf; p.interpMode = kInterpCubic; }));
        add (act ("Chops", "Double Booked",    d4,  l2,   1, j32, [] (P& p) { p.rateIdx = x2; p.interpMode = kInterpCubic; }));

        // ---- Rolls ----------------------------------------------------------
        add (act ("Rolls", "Sixteen Again",     d4, l4,   4, j16, [] (P& p) { p.decay = 0.94f; p.lookbackBehaviour = kLookbackTransient; }));
        add (act ("Rolls", "Thirty-Two Skidoo", d8, l8,   4, j32, [] (P& p) { p.decay = 0.92f; p.lookbackBehaviour = kLookbackTransient; }));
        add (act ("Rolls", "Triplet Trouble",   d4, l4,   3, j8T, [] (P& p) { p.decay = 0.92f; p.lookbackBehaviour = kLookbackTransient; }));
        add (act ("Rolls", "Ramp It",           d2, l8,  12, j16, [] (P& p) { p.judderShape = kJudderAccelerating; p.decay = 0.97f; p.lookbackBehaviour = kLookbackTransient; }));
        add (act ("Rolls", "Dropped Marble",    d2, l8,  10, j32, [] (P& p) { p.judderShape = kJudderDecelerating; p.decay = 0.86f; p.gate = 0.2f; p.lookbackBehaviour = kLookbackTransient; }));
        add (act ("Rolls", "Climbing Frame",    d2, l8,   8, j16, [] (P& p) { p.slideSt = 7.0f; p.decay = 0.97f; p.lookbackBehaviour = kLookbackTransient; }));
        add (act ("Rolls", "Down the Stairs",   d2, l8,   8, j16, [] (P& p) { p.slideSt = -9.0f; p.decay = 0.95f; p.tape = 0.1f; }));
        add (act ("Rolls", "Buzz Cut",          d8, l32, 16, j128,[] (P& p) { p.decay = 0.97f; p.tone = 0.42f; p.gate = -0.25f; }));

        // ---- Drops ----------------------------------------------------------
        add (act ("Drops", "Power Cut",        d2,   l128, 1, j32, [] (P& p) { p.varispeed = 1.0f; p.varispeedCurve = kVariExponential; p.interpMode = kInterpCubic; }));
        add (act ("Drops", "Deck Stop",        d4,   l128, 1, j32, [] (P& p) { p.varispeed = 0.9f; p.engineStage = kOutVinyl; p.engineMix = 0.6f; p.interpMode = kInterpCubic; }));
        add (act ("Drops", "Slam the Brakes",  d4,   l128, 1, j32, [] (P& p) { p.varispeed = 1.0f; p.varispeedCurve = kVariSudden; p.drive = 0.2f; }));
        add (act ("Drops", "Lift Shaft",       d2,   l4,   1, j32, [] (P& p) { p.slideSt = -12.0f; p.slideCurve = kSlideSCurve; p.smear = 0.2f; }));
        add (act ("Drops", "Lift Off",         d2,   l2,   8, j16, [] (P& p) { p.slideSt = 12.0f; p.slideCurve = kSlideExponential; p.filterMode = kFilterHP; p.tone = 0.25f; }));

        // ---- Reverse --------------------------------------------------------
        add (act ("Reverse", "Backwash",       d4, l4,  1, j32, [] (P& p) { p.reverseChance = 1.0f; p.smear = 0.3f; p.smearCharacter = kSmearDiffuse; }));
        add (act ("Reverse", "Every Other Way",d8, l8,  1, j32, [] (P& p) { p.reverseChance = 1.0f; p.reverseMode = kReverseAlternate; }));
        add (act ("Reverse", "Suck Punch",     d8, l8,  1, j32, [] (P& p) { p.reverseChance = 1.0f; p.lookbackBehaviour = kLookbackTransient; p.drive = 0.3f; }));
        add (act ("Reverse", "Wheel Up",       d2, l2,  1, j32, [] (P& p) { p.reverseChance = 1.0f; p.rateIdx = x2; p.slideSt = 5.0f; p.tape = 0.15f; p.engineStage = kOutVinyl; p.engineMix = 0.5f; }));

        // ---- Pitch ----------------------------------------------------------
        add (act ("Pitch", "Fifth Column",     d8,  l8,  1, j32, [] (P& p) { p.pitchSt = 7.0f; p.mix = 0.6f; }));
        add (act ("Pitch", "Basement Tape",    d4,  l4,  1, j32, [] (P& p) { p.pitchSt = -12.0f; p.drive = 0.3f; p.driveType = kDriveTube; p.filterMode = kFilterLP; p.tone = 0.78f; }));
        add (act ("Pitch", "Helium",           d16, l8,  1, j32, [] (P& p) { p.pitchSt = 12.0f; p.lookbackBehaviour = kLookbackTransient; }));
        add (act ("Pitch", "Chord Thief",      d8,  l8,  1, j32, [] (P& p) { p.mix = 0.8f; p.smear = 0.2f; p.lfos[0] = mod (LSP::kLfoSandH, m8, 0.45f, tPitch); }));
        add (act ("Pitch", "Arpeggi-hater",    d16, l16, 1, j32, [] (P& p) { p.gate = -0.3f; p.lfos[0] = mod (LSP::kLfoSaw, m2, 0.5f, tPitch); }));
        add (act ("Pitch", "Evil Twin",        d4,  l128,1, j32, [] (P& p) { p.pitchSt = 0.12f; p.mix = 0.5f; p.stereo = 0.7f; p.stereoMode = LSP::kStereoHaas; p.interpMode = kInterpCubic; }));

        // ---- Space ----------------------------------------------------------
        add (act ("Space", "Halo",             d4, l4,  1, j32, [] (P& p) { p.shimmer = 0.5f; p.smear = 0.45f; p.smearCharacter = kSmearDiffuse; p.stretch = 0.5f; p.mix = 0.5f; }));
        add (act ("Space", "Cathedral Job",    d2, l2,  1, j32, [] (P& p) { p.shimmer = 0.45f; p.shimmerOctave = kShimmerFifthOct; p.stretch = 0.8f; p.stretchMode = kStretchPaulstretch; p.smear = 0.6f; p.smearCharacter = kSmearDiffuse; p.stereo = 0.5f; p.stereoMode = LSP::kStereoAutoPan; p.mix = 0.55f; }));
        add (act ("Space", "Fog Machine",      d2, l4,  1, j32, [] (P& p) { p.stretch = 0.7f; p.stretchMode = kStretchPaulstretch; p.smear = 0.6f; p.filterMode = kFilterLP; p.tone = 0.62f; p.mix = 0.6f; }));
        add (act ("Space", "Wide Boy",         d8, l16, 1, j32, [] (P& p) { p.stereo = 0.85f; p.stereoMode = LSP::kStereoHaas; p.mix = 0.5f; p.filterMode = kFilterHP; p.tone = 0.12f; }));
        add (act ("Space", "Dub Dispatch",     d8, l8,  1, j32, [] (P& p) { p.feedback = 0.6f; p.feedbackCharacter = kFeedbackFiltered; p.tape = 0.15f; p.mix = 0.45f; p.stereo = 0.4f; p.stereoMode = LSP::kStereoPingPong; }));
        add (act ("Space", "Under Glass",      d4, l4,  1, j32, [] (P& p) { p.stretch = 0.75f; p.stretchMode = kStretchSpectral; p.shimmer = 0.3f; p.shimmerOctave = kShimmerUp2; p.filterMode = kFilterHP; p.tone = 0.2f; p.mix = 0.6f; }));

        // ---- Dirt -----------------------------------------------------------
        add (act ("Dirt", "Blown Cone",        d16, l16, 1, j32, [] (P& p) { p.drive = 0.55f; p.driveType = kDriveFuzz; p.engineStage = kOutBoombox; p.engineMix = 0.7f; }));
        add (act ("Dirt", "Fold Mountain",     d8,  l8,  1, j32, [] (P& p) { p.fold = 0.5f; p.foldTopology = kFoldTriangle; p.tone = 0.4f; p.lookbackBehaviour = kLookbackTransient; }));
        add (act ("Dirt", "Dial-Up",           d8,  l8,  2, j16, [] (P& p) { p.ringMod = 0.45f; p.ringModWave = kRingSquare; p.crunch = 0.35f; p.engineStage = kOutPhone; p.engineMix = 0.7f; }));
        add (act ("Dirt", "Angle Grinder",     d16, l16, 1, j32, [] (P& p) { p.drive = 0.6f; p.driveType = kDriveDiode; p.filterMode = kFilterBP; p.tone = 0.42f; p.res = 0.2f; p.lfos[0] = mod (LSP::kLfoTriangle, mBar, 0.2f, tTone); }));
        add (act ("Dirt", "8-Bit Burglary",    d8,  l8,  2, j16, [] (P& p) { p.crunch = 0.7f; p.crushRate = 0.45f; p.presetCrushAA = false; p.lookbackBehaviour = kLookbackTransient; }));
        add (act ("Dirt", "Robot Cough",       d8,  l8,  1, j32, [] (P& p) { p.stutter = 0.75f; p.ringMod = 0.25f; p.crunch = 0.25f; }));

        // ---- Lo-fi ----------------------------------------------------------
        add (act ("Lo-fi", "Charity Shop",     d4,  l4,  1, j32, [] (P& p) { p.engineStage = kOutVinyl; p.engineMix = 0.8f; p.tape = 0.2f; p.tapeMode = kTapeWowOnly; p.tone = 0.4f; }));
        add (act ("Lo-fi", "Answerphone",      d8,  l8,  1, j32, [] (P& p) { p.engineStage = kOutPhone; p.engineMix = 1.0f; p.crunch = 0.2f; }));
        add (act ("Lo-fi", "Chewed Cassette",  d4,  l4,  1, j32, [] (P& p) { p.engineStage = kOutCassette; p.engineMix = 0.9f; p.tape = 0.45f; p.tapeMode = kTapeExtreme; p.varispeed = 0.15f; p.chance = 0.8f; }));
        add (act ("Lo-fi", "Shortwave",        d8,  l4,  1, j32, [] (P& p) { p.engineStage = kOutAMRadio; p.engineMix = 0.9f; p.ringMod = 0.12f; p.stretch = 0.25f; }));
        add (act ("Lo-fi", "Tracking Error",   d8,  l8,  1, j32, [] (P& p) { p.engineStage = kOutVHS; p.engineMix = 0.9f; p.tape = 0.3f; p.tapeMode = kTapeFlutterOnly; p.stutter = 0.3f; }));

        // ---- Movement: these use the MODs -----------------------------------
        add (act ("Movement", "Slow Burn",     d8,  l8,  2, j16, [] (P& p) { p.filterMode = kFilterLP; p.tone = 0.6f; p.res = 0.35f; p.lfos[0] = mod (LSP::kLfoTriangle, m4Bars, 0.35f, tTone); }));
        add (act ("Movement", "Loose Cannon",  d8,  l4,  2, j16, [] (P& p) { p.chaos = 0.5f; p.reverseChance = 0.3f; p.chance = 0.7f; p.lookbackBehaviour = kLookbackTransient; }));
        add (act ("Movement", "Wah Are You Doing", d16, l16, 1, j32, [] (P& p) { p.filterMode = kFilterLP; p.tone = 0.38f; p.res = 0.55f; p.lfos[0] = mod (LSP::kLfoEnvFollow, 8, 0.5f, tTone); p.lfos[0].envFollowGain = 3.0f; }));
        add (act ("Movement", "Breathing Room",d8,  l8,  1, j32, [] (P& p) { p.mix = 0.5f; p.smear = 0.25f; p.lfos[0] = mod (LSP::kLfoSine, mBar, 0.45f, tMix); }));
        add (act ("Movement", "Dice Roll",     d8,  l8,  2, j16, [] (P& p) { p.fold = 0.1f; p.stutter = 0.2f; p.lfos[0] = mod (LSP::kLfoSandH, m8, 0.5f, tStutter); p.lfos[1] = mod (LSP::kLfoSandH, m4, 0.35f, tFold); }));
        return v;
    }

    // -------------------------------------------------------------------------
    //  Setups. One character per step: A to H plays that Act, '.' lets the loop
    //  through, '|' and spaces are ignored. Blank steps after an Act are filled
    //  so its slice is held for its whole Division.
    // -------------------------------------------------------------------------
    struct StepTweak { int step; int ratchet; int ratio; };   // step counts from 0; 0 = leave alone
    enum Ratio { always = 0, every2nd = 1 };                  // positions in kRatioTable

    struct Setup
    {
        const char* name;
        const char* description;
        const char* acts[8];
        const char* pattern;
        float swing;                                          // 0.5 = straight
        std::vector<StepTweak> tweaks;
    };

    static const std::vector<Setup>& setups()
    {
        static const std::vector<Setup> list = {
            { "Break Surgery", "Classic jungle edits with a fill every two bars",
              { "Clean Cuts", "Sixteen Again", "Thirty-Two Skidoo", "Backwash", "Dropped Marble", "Beat Swap", "Kick Keeper", "Power Cut" },
              "....|..A.|C...|A.G.| ....|F...|A.C.|B...", 0.5f, { { 10, 2, 0 } } },
            { "Subtle Sabotage", "Mostly your loop, with small edits now and then",
              { "Kick Keeper", "Hat Trick", "Every Other Way", "Triplet Trouble", "Wide Boy", "Last Bar Again", "Backwash", "Deck Stop" },
              "....|..A.|....|B...| ....|..E.|....|D...", 0.5f, { { 14, 0, 0 }, { 28, 0, every2nd } } },
            { "Every Fourth Beat", "Leaves three beats alone and wrecks the fourth",
              { "Sixteen Again", "Triplet Trouble", "Deck Stop", "Backwash", "Thirty-Two Skidoo", "Climbing Frame", "Ramp It", "Power Cut" },
              "....|....|....|A...| ....|....|....|B...| ....|....|....|D...| ....|....|....|C...", 0.5f, {} },
            { "Night Bus Dub", "Echoes, tape wobble and space between hits",
              { "Dub Dispatch", "Charity Shop", "Fog Machine", "Chewed Cassette", "Backwash", "Wide Boy", "Halo", "Lift Shaft" },
              "....|A...|....|..A.| ....|A...|E...|....", 0.54f, {} },
            { "Tape Machine Fault", "The deck is on its way out",
              { "Chewed Cassette", "Tracking Error", "Deck Stop", "Down the Stairs", "Charity Shop", "Slam the Brakes", "Wheel Up", "Power Cut" },
              "A...|E...|..B.|A...| E...|A...|B...|F...", 0.5f, {} },
            { "Choir of Slices", "Turns drums into washes, good on chords too",
              { "Halo", "Cathedral Job", "Under Glass", "Fog Machine", "Fifth Column", "Chord Thief", "Evil Twin", "Dub Dispatch" },
              "B...|....|A...|....| D...|....|C...|E.F.", 0.5f, {} },
            { "Arcade Fire Sale", "Bit-crushed, square-edged and proud of it",
              { "8-Bit Burglary", "Robot Cough", "Dial-Up", "Buzz Cut", "Arpeggi-hater", "Helium", "Fold Mountain", "Ramp It" },
              "A...|..E.|F.E.|B...| A...|C...|..D.|A.B.", 0.5f, {} },
            { "Footwork Out", "Fast repeats and triplets against a straight grid",
              { "Thirty-Two Skidoo", "Triplet Trouble", "Helium", "Clean Cuts", "Buzz Cut", "Bassline Burglar", "Kick Keeper", "Sixteen Again" },
              "A..D|..C.|B...|A.D.| A..D|..G.|B...|H...", 0.5f, { { 3, 2, 0 }, { 19, 3, 0 } } },
            { "Broken Speaker", "Loud, folded and falling apart",
              { "Blown Cone", "Fold Mountain", "Angle Grinder", "Robot Cough", "8-Bit Burglary", "Slam the Brakes", "Dial-Up", "Suck Punch" },
              "A.A.|B...|C.CA|D...| A.A.|H.B.|C.CC|F...", 0.5f, {} },
            { "In Reverse Order", "Everything leans backwards into the beat",
              { "Suck Punch", "Every Other Way", "Backwash", "Wheel Up", "Wrong Order", "Clean Cuts", "Halo", "Lift Off" },
              "..A.|..A.|..B.|A...| ..A.|..A.|C...|C...", 0.5f, {} },
            { "Build and Drop", "Four bars that climb, then pull the plug",
              { "Sixteen Again", "Thirty-Two Skidoo", "Climbing Frame", "Ramp It", "Lift Off", "Power Cut", "Slow Burn", "Buzz Cut" },
              "G.G.|G.G.|G.G.|G.G.| A...|A...|A...|A...| B.B.|B.B.|B.B.|B.B.| C...|....|F...|....", 0.5f, {} },
            { "Loaded Dice", "Never plays the same way twice",
              { "Loose Cannon", "Dice Roll", "Wrong Order", "Chord Thief", "Hat Trick", "Clean Cuts", "Breathing Room", "Dropped Marble" },
              "A...|..F.|B...|E.C.| ....|A.F.|H...|....", 0.5f, {} },
        };
        return list;
    }

    // Level match for every factory preset, in list order. Generated.
    static constexpr float kPresetTrimDb[] = {
         -4.0f,   // Originals / Jungle Stretch
         -3.0f,   // Originals / 2am Trippy
         -2.5f,   // Originals / Rubber Ducky
          5.0f,   // Originals / Whip It
         -2.5f,   // Originals / Night Owl
         -3.0f,   // Originals / Digital After All
         -2.0f,   // Originals / Trash Can Sinatra
         -1.5f,   // Originals / Snare Roll
          6.0f,   // Originals / Pad Stabber
         -5.0f,   // Originals / Satan's Organ
         -0.5f,   // Originals / aye, but gently
         -4.0f,   // Originals / Roll Down
          0.0f,   // Originals / Cage 4'33"
         -2.0f,   // Originals / A Little Crispy
          6.0f,   // Originals / Pretty Machine
          1.0f,   // Originals / Seek Out Space
          1.0f,   // Originals / Cup Fungus
         -5.0f,   // Originals / Pattern Gap Handler
          2.0f,   // Originals / Loopbreaker
         -2.5f,   // Chops / Clean Cuts
          0.0f,   // Chops / Beat Swap
          0.0f,   // Chops / Last Bar Again
         -0.5f,   // Chops / Wrong Order
         -3.5f,   // Chops / Kick Keeper
         -0.5f,   // Chops / Hat Trick
          0.0f,   // Chops / Bassline Burglar
         -1.0f,   // Chops / Half Time Hero
          0.0f,   // Chops / Double Booked
         -2.0f,   // Rolls / Sixteen Again
         -2.0f,   // Rolls / Thirty-Two Skidoo
         -2.0f,   // Rolls / Triplet Trouble
          3.5f,   // Rolls / Ramp It
          4.0f,   // Rolls / Dropped Marble
          4.0f,   // Rolls / Climbing Frame
          3.5f,   // Rolls / Down the Stairs
          5.5f,   // Rolls / Buzz Cut
         -1.0f,   // Drops / Power Cut
          1.0f,   // Drops / Deck Stop
         -1.0f,   // Drops / Slam the Brakes
          0.5f,   // Drops / Lift Shaft
          1.0f,   // Drops / Lift Off
          0.0f,   // Reverse / Backwash
          0.0f,   // Reverse / Every Other Way
         -2.0f,   // Reverse / Suck Punch
          0.5f,   // Reverse / Wheel Up
          1.5f,   // Pitch / Fifth Column
         -2.5f,   // Pitch / Basement Tape
         -0.5f,   // Pitch / Helium
          0.5f,   // Pitch / Chord Thief
          0.0f,   // Pitch / Arpeggi-hater
          2.5f,   // Pitch / Evil Twin
          4.5f,   // Space / Halo
          3.5f,   // Space / Cathedral Job
          5.5f,   // Space / Fog Machine
          3.0f,   // Space / Wide Boy
          2.5f,   // Space / Dub Dispatch
          5.5f,   // Space / Under Glass
         -4.0f,   // Dirt / Blown Cone
         -3.5f,   // Dirt / Fold Mountain
          6.0f,   // Dirt / Dial-Up
          2.0f,   // Dirt / Angle Grinder
         -2.0f,   // Dirt / 8-Bit Burglary
          0.5f,   // Dirt / Robot Cough
          1.0f,   // Lo-fi / Charity Shop
          6.0f,   // Lo-fi / Answerphone
          0.5f,   // Lo-fi / Chewed Cassette
          6.0f,   // Lo-fi / Shortwave
          2.5f,   // Lo-fi / Tracking Error
         -0.5f,   // Movement / Slow Burn
         -2.5f,   // Movement / Loose Cannon
          0.0f,   // Movement / Wah Are You Doing
          0.5f,   // Movement / Breathing Room
         -2.0f,   // Movement / Dice Roll
    };
}
