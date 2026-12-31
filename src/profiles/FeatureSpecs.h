#pragma once

#include "ProfileBase.h"
#include "LoadingPause.h"

#include <array>

// What the addresses are is said at each feature's Layout.

inline const std::array<FeatureSpec, 0> features_empty{};

// Sudden Strike 1.0, and HD v1.1, which is 1.0 patched.
template<GameVersion V>
const std::array features_game_ss
{
    LoadingPause::Feature({ 0x80840, 0x7D180, 0x370EB8 }),
};

inline const std::array features_game_ss_cd_en
{
    LoadingPause::Feature({ 0x90F50, 0x8D740, 0x3844D4 }),
};

// Gold EN, and Gold HD v1.2, which is Gold EN with its redraw grids moved.
template<GameVersion V>
const std::array features_game_ss_gold_en
{
    LoadingPause::Feature({ 0x8E350, 0x8ABE0, 0x384450 }),
};

inline const std::array features_game_ss_gold_de_ru
{
    LoadingPause::Feature({ 0x911D0, 0x8D9D0, 0x384444 }),
};

inline const std::array features_game_ss_gold_fr
{
    LoadingPause::Feature({ 0x91690, 0x8DDB0, 0x388464 }),
};

// v2.2, Hidden Stroke 2, FMRM and Gulf War.
inline const std::array features_game_ss_2_v2_2
{
    LoadingPause::Feature({ 0xCA0F0, 0xC2320, 0x106F6B0 }),
};

inline const std::array features_game_ss_rw_v2_3
{
    LoadingPause::Feature({ 0xC4DC0, 0xBD260, 0x10AEA88 }),
};

// v2.4, RWG, Black Sea and Europe 2015.
inline const std::array features_game_ss_rw_v2_4
{
    LoadingPause::Feature({ 0xC4DD0, 0xBD270, 0x10AEA88 }),
};

// Read from an unpacked dump.
inline const std::array features_game_black_gold
{
    LoadingPause::Feature({ 0xC4CF0, 0xBD240, 0x109EC38 }),
};
