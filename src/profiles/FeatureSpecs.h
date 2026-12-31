#pragma once

#include "ProfileBase.h"
#include "LoadingPause.h"
#include "OutcomeHook.h"
#include "ViewPacing.h"

#include <array>

// What the addresses are is said at each feature's Layout.

inline const std::array<FeatureSpec, 0> features_empty{};

// Sudden Strike 1.0, and HD v1.1, which is 1.0 patched.
template<GameVersion V>
const std::array features_game_ss
{
    Stats::OutcomeFeature({ 0x30F50, 0x678C0, 0x282CBC, 0x1E8C98, 0x3706F0, 0x370990, 0xAF038, 33 }),
    ViewPacing::Feature({ 0x7260F, 0x5E830, 0x5E968, 0x63430 }),
    LoadingPause::Feature({ 0x80840, 0x7D180, 0x370EB8 }),
};

inline const std::array features_game_ss_cd_en
{
    Stats::OutcomeFeature({ 0x3D3C0, 0x76510, 0x2955D4, 0x1FB430, 0x383260, 0x383D10, 0xC1520, 33 }),
    ViewPacing::Feature({ 0x81D6F, 0x6D220, 0x6D358, 0x71EC0 }),
    LoadingPause::Feature({ 0x90F50, 0x8D740, 0x3844D4 }),
};

// Gold EN, and Gold HD v1.2, which is Gold EN with its redraw grids moved.
template<GameVersion V>
const std::array features_game_ss_gold_en
{
    Stats::OutcomeFeature({ 0x3C3B0, 0x73A40, 0x29559C, 0x1FB400, 0x383200, 0x383CAC, 0xC14E8, 33 }),
    ViewPacing::Feature({ 0x7F18F, 0x6A990, 0x6AAC5, 0x6F740 }),
    LoadingPause::Feature({ 0x8E350, 0x8ABE0, 0x384450 }),
};

inline const std::array features_game_ss_gold_de_ru
{
    Stats::OutcomeFeature({ 0x3D6D0, 0x76640, 0x29556C, 0x1FB3C8, 0x3831D0, 0x383C80, 0xC14B0, 33 }),
    ViewPacing::Feature({ 0x81DCF, 0x6D3D0, 0x6D508, 0x72060 }),
    LoadingPause::Feature({ 0x911D0, 0x8D9D0, 0x384444 }),
};

inline const std::array features_game_ss_gold_fr
{
    Stats::OutcomeFeature({ 0x3D6D0, 0x76650, 0x29958C, 0x1FF3E8, 0x3871F0, 0x387CA0, 0xC54D0, 33 }),
    ViewPacing::Feature({ 0x820FF, 0x6D450, 0x6D588, 0x72070 }),
    LoadingPause::Feature({ 0x91690, 0x8DDB0, 0x388464 }),
};

// v2.2, Hidden Stroke 2, FMRM and Gulf War.
inline const std::array features_game_ss_2_v2_2
{
    Stats::OutcomeFeature({ 0x46D10, 0xA2930, 0xDD54F0, 0x892FB0, 0x106E9D0, 0x106F05C, 0x142378, 46 }),
    ViewPacing::Feature({ 0xB23A1, 0x97D40, 0x97E8A, 0x9D3D0 }),
    LoadingPause::Feature({ 0xCA0F0, 0xC2320, 0x106F6B0 }),
};

inline const std::array features_game_ss_rw_v2_3
{
    Stats::OutcomeFeature({ 0x46830, 0x9F400, 0xE04864, 0x8C2248, 0x10ADDA8, 0x10AE434, 0x131390, 46 }),
    ViewPacing::Feature({ 0xAE741, 0x94FC0, 0x9510A, 0x9A4A0 }),
    LoadingPause::Feature({ 0xC4DC0, 0xBD260, 0x10AEA88 }),
};

// v2.4, RWG, Black Sea and Europe 2015.
inline const std::array features_game_ss_rw_v2_4
{
    Stats::OutcomeFeature({ 0x46830, 0x9F400, 0xE04864, 0x8C2248, 0x10ADDA8, 0x10AE434, 0x131390, 46 }),
    ViewPacing::Feature({ 0xAE741, 0x94FC0, 0x9510A, 0x9A4A0 }),
    LoadingPause::Feature({ 0xC4DD0, 0xBD270, 0x10AEA88 }),
};

// Read from an unpacked dump.
inline const std::array features_game_black_gold
{
    Stats::OutcomeFeature({ 0x46820, 0x9F3D0, 0xE04A14, 0x8C23F8, 0x109DF58, 0x109E5E4, 0x131540, 46 }),
    ViewPacing::Feature({ 0xAE721, 0x94F90, 0x950DA, 0x9A470 }),
    LoadingPause::Feature({ 0xC4CF0, 0xBD240, 0x109EC38 }),
};
