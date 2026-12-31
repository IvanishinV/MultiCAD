#pragma once

#include "ProfileBase.h"
#include "AutoSave.h"
#include "LiveZoom.h"
#include "LoadingNames.h"
#include "LoadingPause.h"
#include "OutcomeHook.h"
#include "SaveMessage.h"
#include "SavedSeats.h"
#include "SaveNames.h"
#include "ViewPacing.h"
#include "ZoomLayouts.h"

#include <array>

// What the addresses are is said at each feature's Layout.

inline const std::array<FeatureSpec, 0> features_empty{};

// Sudden Strike 1.0, and HD v1.1, which is 1.0 patched.
template<GameVersion V>
const std::array features_game_ss
{
    Stats::OutcomeFeature({ 0x30F50, 0x678C0, 0x282CBC, 0x1E8C98, 0x3706F0, 0x370990, 0xAF038, 33 }),
    ViewPacing::Feature({ 0x7260F, 0x5E830, 0x5E968, 0x63430 }),
    AutoSave::Feature({
        0x4D3A1, 0x4DC40, 0x282D40, 0x282CC0, 0x6EF17, 0x4FD30, 0x370EB8, 0x370E8C, 0x370EB4, 0, 0x1E8C98
    }),
    AutoSave::DropFeature({ 0x4DC11, 0x4D100, 0x761D0, 0x4AF20, 0x2829E0 }),
    LoadingPause::Feature({ 0x80840, 0x7D180, 0x370EB8 }),
    SaveMessage::Feature(),
    SaveNames::Feature({
        0x5041B, 0x50443, 0x5068B, &SaveNames::SavedRegisters::esi, 0x154, 0x38, 0x48, false
    }),
    LiveZoom::Feature(withHookAddresses<V>(kZoomSsV10)),
};

inline const std::array features_game_ss_cd_en
{
    Stats::OutcomeFeature({ 0x3D3C0, 0x76510, 0x2955D4, 0x1FB430, 0x383260, 0x383D10, 0xC1520, 33 }),
    ViewPacing::Feature({ 0x81D6F, 0x6D220, 0x6D358, 0x71EC0 }),
    AutoSave::Feature({
        0x5B8A1, 0x5C140, 0x295658, 0x2955D8, 0x7DF57, 0x5E320, 0x3844D4, 0x3844A4, 0x3844D0, 0, 0x1FB430
    }),
    AutoSave::DropFeature({ 0x5C071, 0x5B600, 0x86370, 0x59220, 0x295178 }),
    LoadingPause::Feature({ 0x90F50, 0x8D740, 0x3844D4 }),
    SaveNames::Feature({ 0x5E9F7, 0x5EA1F, 0x5ED26, &SaveNames::SavedRegisters::esi, 0x154, 0x38, 0x48, true }),
    LiveZoom::Feature(kZoomSsV12),
};

// Gold EN, and Gold HD v1.2, which is Gold EN with its redraw grids moved.
template<GameVersion V>
const std::array features_game_ss_gold_en
{
    Stats::OutcomeFeature({ 0x3C3B0, 0x73A40, 0x29559C, 0x1FB400, 0x383200, 0x383CAC, 0xC14E8, 33 }),
    ViewPacing::Feature({ 0x7F18F, 0x6A990, 0x6AAC5, 0x6F740 }),
    AutoSave::Feature({
        0x59501, 0x59DA0, 0x295620, 0x2955A0, 0x7B4FD, 0x5BF20, 0x384450, 0x384420, 0x38444C, 0, 0x1FB400
    }),
    AutoSave::DropFeature({ 0x59CCA, 0x59290, 0x83640, 0x56F80, 0x295144 }),
    LoadingPause::Feature({ 0x8E350, 0x8ABE0, 0x384450 }),
    SaveNames::Feature({ 0x5C5CD, 0x5C5F5, 0x5C8FC, &SaveNames::SavedRegisters::esi, 0x154, 0x38, 0x48, true }),
    LiveZoom::Feature(withHookAddresses<V>(kZoomGoldEn)),
};

inline const std::array features_game_ss_gold_de_ru
{
    Stats::OutcomeFeature({ 0x3D6D0, 0x76640, 0x29556C, 0x1FB3C8, 0x3831D0, 0x383C80, 0xC14B0, 33 }),
    ViewPacing::Feature({ 0x81DCF, 0x6D3D0, 0x6D508, 0x72060 }),
    AutoSave::Feature({
        0x5BB3B, 0x5C3D0, 0x2955F0, 0x295570, 0x7DFA9, 0x5E550, 0x384444, 0x384414, 0x384440, 0, 0x1FB3C8
    }),
    AutoSave::DropFeature({ 0x5C303, 0x5B8A0, 0x86410, 0x594C0, 0x295110 }),
    LoadingPause::Feature({ 0x911D0, 0x8D9D0, 0x384444 }),
    SaveNames::Feature({ 0x5EC29, 0x5EC51, 0x5EF58, &SaveNames::SavedRegisters::esi, 0x154, 0x38, 0x48, true }),
    LiveZoom::Feature(kZoomGoldDe),
};

inline const std::array features_game_ss_gold_fr
{
    Stats::OutcomeFeature({ 0x3D6D0, 0x76650, 0x29958C, 0x1FF3E8, 0x3871F0, 0x387CA0, 0xC54D0, 33 }),
    ViewPacing::Feature({ 0x820FF, 0x6D450, 0x6D588, 0x72070 }),
    AutoSave::Feature({
        0x5BAEB, 0x5C390, 0x299610, 0x299590, 0x7E289, 0x5E5B0, 0x388464, 0x388434, 0x388460, 0, 0x1FF3E8
    }),
    AutoSave::DropFeature({ 0x5C2C3, 0x5B850, 0x86810, 0x59470, 0x299130 }),
    LoadingPause::Feature({ 0x91690, 0x8DDB0, 0x388464 }),
    SaveNames::Feature({
        0x5ED1C, 0x5ED47, 0x5F051, &SaveNames::SavedRegisters::esi, 0x254, 0x38, 0x148, true
    }),
    LiveZoom::Feature(kZoomGoldFr),
};

// v2.2, Hidden Stroke 2, FMRM and Gulf War.
inline const std::array features_game_ss_2_v2_2
{
    Stats::OutcomeFeature({ 0x46D10, 0xA2930, 0xDD54F0, 0x892FB0, 0x106E9D0, 0x106F05C, 0x142378, 46 }),
    ViewPacing::Feature({ 0xB23A1, 0x97D40, 0x97E8A, 0x9D3D0 }),
    AutoSave::Feature({
        0x7FAA6, 0x80540, 0xDD5580, 0xDD54F8, 0xABC37, 0x83360, 0x106F6B0, 0x106F67C, 0x106F6AC, 0xDD5BBA,
        0x892FB0
    }),
    AutoSave::DropFeature({ 0x80471, 0x7F6A0, 0xB7150, 0x7AC70, 0xDD4FF0 }),
    LoadingNames::Feature({ 0xC2588, 0xC2768, 0x7C8D0, 0x106F644, 0xFB5C4 }),
    LoadingPause::Feature({ 0xCA0F0, 0xC2320, 0x106F6B0 }),
    SaveNames::Feature({
        0x84324, 0x84361, 0x843A3, &SaveNames::SavedRegisters::ebp, 0x1C8, 0x2C, 0xBC, false
    }),
    LiveZoom::Feature(kZoomSs2),
};

inline const std::array features_game_ss_rw_v2_3
{
    Stats::OutcomeFeature({ 0x46830, 0x9F400, 0xE04864, 0x8C2248, 0x10ADDA8, 0x10AE434, 0x131390, 46 }),
    ViewPacing::Feature({ 0xAE741, 0x94FC0, 0x9510A, 0x9A4A0 }),
    AutoSave::Feature({
        0x7D9E6, 0x7E300, 0xE048F8, 0xE04870, 0xA7FC7, 0x80950, 0x10AEA88, 0x10AEA54, 0x10AEA84, 0xE04F32,
        0x8C2248
    }),
    AutoSave::DropFeature({ 0x7E2D1, 0x7D650, 0xB3350, 0x79F00, 0xE04288 }),
    LoadingNames::Feature({ 0xBD4C8, 0xBD6A8, 0x7B980, 0x10AEA1C, 0xEB6F8 }),
    LoadingPause::Feature({ 0xC4DC0, 0xBD260, 0x10AEA88 }),
    SaveNames::Feature({
        0x817A4, 0x817E1, 0x81823, &SaveNames::SavedRegisters::ebp, 0x1C8, 0x2C, 0xBC, false
    }),
    LiveZoom::Feature(kZoomRwV23),
};

// v2.4, RWG, Black Sea and Europe 2015.
inline const std::array features_game_ss_rw_v2_4
{
    Stats::OutcomeFeature({ 0x46830, 0x9F400, 0xE04864, 0x8C2248, 0x10ADDA8, 0x10AE434, 0x131390, 46 }),
    ViewPacing::Feature({ 0xAE741, 0x94FC0, 0x9510A, 0x9A4A0 }),
    AutoSave::Feature({
        0x7D9E6, 0x7E300, 0xE048F8, 0xE04870, 0xA7FC7, 0x80950, 0x10AEA88, 0x10AEA54, 0x10AEA84, 0xE04F32,
        0x8C2248
    }),
    AutoSave::DropFeature({ 0x7E2D1, 0x7D650, 0xB3360, 0x79F00, 0xE04288 }),
    LoadingNames::Feature({ 0xBD4D8, 0xBD6B8, 0x7B980, 0x10AEA1C, 0xEB6F8 }),
    LoadingPause::Feature({ 0xC4DD0, 0xBD270, 0x10AEA88 }),
    SaveNames::Feature({
        0x817A4, 0x817E1, 0x81823, &SaveNames::SavedRegisters::ebp, 0x1C8, 0x2C, 0xBC, false
    }),
    LiveZoom::Feature(kZoomRwV24),
};

// Read from an unpacked dump.
inline const std::array features_game_black_gold
{
    Stats::OutcomeFeature({ 0x46820, 0x9F3D0, 0xE04A14, 0x8C23F8, 0x109DF58, 0x109E5E4, 0x131540, 46 }),
    ViewPacing::Feature({ 0xAE721, 0x94F90, 0x950DA, 0x9A470 }),
    AutoSave::Feature({
        0x7D9B6, 0x7E2D0, 0xE04AA8, 0xE04A20, 0xA7F97, 0x80920, 0x109EC38, 0x109EC04, 0x109EC34, 0xE050E2,
        0x8C23F8
    }),
    AutoSave::DropFeature({ 0x7E2A1, 0x7D620, 0xB3330, 0x79ED0, 0xE04438 }),
    LoadingNames::Feature({ 0xBD4A8, 0xBD688, 0x7B950, 0x109EBCC, 0xEB8FC }),
    LoadingPause::Feature({ 0xC4CF0, 0xBD240, 0x109EC38 }),
    SaveNames::Feature({
        0x81774, 0x817B1, 0x817F3, &SaveNames::SavedRegisters::ebp, 0x1C8, 0x2C, 0xBC, false
    }),
    LiveZoom::Feature(kZoomBlackGold),
};

// Sudden Strike 1.0 and HD v1.1.
inline const std::array features_menu_ss
{
    SavedSeats::Feature({
        0x000150D8, 0x000147B0,
        { 0x000147E4, 0x0003AA4D }, { 0x00014881, 0x000396E8 },
        { 0x0000B224, 0x0003A8B9 }, { 0x0000B290, 0x0003A8CD },
        { 0x0000DAFC, 0x00034390 }, { 0x00011C5D, 0x000349B8 },
        4, false
    }),
};

inline const std::array features_menu_ss_cd_en
{
    SavedSeats::Feature({
        0x0001638E, 0x00015A20,
        { 0x00015A5D, 0x0003E175 }, { 0x00015AFF, 0x0003CE10 },
        { 0x0000BCD4, 0x0003DFE1 }, { 0x0000BD40, 0x0003DFF5 },
        { 0x0000E932, 0x000373A0 }, { 0x00012E2D, 0x00037AAC },
        4, true
    }),
};

// Gold EN and DE, and Gold HD v1.2.
inline const std::array features_menu_ss_gold_en
{
    SavedSeats::Feature({
        0x0001BC48, 0x0001B270,
        { 0x0001B2B7, 0x000487C5 }, { 0x0001B35F, 0x00047428 },
        { 0x0001136C, 0x0004861D }, { 0x000113D8, 0x00048645 },
        { 0x000141A4, 0x0003F3E4 }, { 0x0001868D, 0x0003FFB0 },
        4, true
    }),
};

inline const std::array features_menu_ss_gold_fr
{
    SavedSeats::Feature({
        0x0001BD98, 0x0001B3C0,
        { 0x0001B407, 0x000487D5 }, { 0x0001B4AF, 0x00047438 },
        { 0x000113EA, 0x0004862D }, { 0x00011456, 0x00048655 },
        { 0x00014286, 0x0003F3E4 }, { 0x000187DD, 0x0003FFB0 },
        4, true
    }),
};

inline const std::array features_menu_ss_gold_ru
{
    SavedSeats::Feature({
        0x0001CA9E, 0x0001C060,
        { 0x0001C0A7, 0x000467CD }, { 0x0001C13A, 0x00045430 },
        { 0x00011B7A, 0x00046625 }, { 0x00011BE6, 0x0004664D },
        { 0x00014AA5, 0x0003F410 }, { 0x0001940D, 0x0003FFD8 },
        4, true
    }),
};

// v2.2, Hidden Stroke 2, FMRM, Europe 2015 and Black Sea.
inline const std::array features_menu_ss_2_v2_2
{
    SavedSeats::Feature({
        0x00021C4E, 0x00021120,
        { 0x0002116D, 0x000AA7D3 }, { 0x000211FD, 0x000B34E0 },
        { 0x0001383A, 0x000AA623 }, { 0x000138A6, 0x000AA64F },
        { 0x00019675, 0x00097358 }, { 0x000269F9, 0x000996E0 },
        5, true
    }),
};

// v2.3 and Black Gold.
inline const std::array features_menu_ss_rw_v2_3
{
    SavedSeats::Feature({
        0x000224DE, 0x000219B0,
        { 0x000219FD, 0x000A8873 }, { 0x00021A8D, 0x000B1580 },
        { 0x0001400A, 0x000A86C3 }, { 0x00014076, 0x000A86EF },
        { 0x00019E7A, 0x00097358 }, { 0x000273A9, 0x00099730 },
        5, true
    }),
};

// v2.4 and RWG.
inline const std::array features_menu_ss_rw_v2_4
{
    SavedSeats::Feature({
        0x0002240E, 0x000218E0,
        { 0x0002192D, 0x000A88F3 }, { 0x000219BD, 0x000B1600 },
        { 0x00013F2A, 0x000A8743 }, { 0x00013F96, 0x000A876F },
        { 0x00019DAA, 0x00097358 }, { 0x000272D9, 0x00099730 },
        5, true
    }),
};
