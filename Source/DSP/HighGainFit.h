#pragma once
#include "HighGainModel.h"

// Gerado por tools/hgfit/bake.py a partir do ajuste nas 23 gravações (não editar à mão).
namespace gdsp::hg
{
inline const std::array<float, NumParams> fitted {
    9.25529f /* drive1 */,
    10.0972f /* drive2 */,
    17.5638f /* drive3 */,
    2.866f /* drive4 */,
    -0.472152f /* bias2 */,
    0.0955289f /* bias3 */,
    38.9613f /* couple2Hz */,
    26.2788f /* couple3Hz */,
    7496.48f /* miller2Hz */,
    6130.75f /* miller3Hz */,
    -57.1292f /* gainMinDb */,
    2.98558f /* gainCurve */,
    239.709f /* bassHz */,
    7.61031f /* bassCutDb */,
    0.622571f /* bassBoostDb */,
    719.847f /* midHz */,
    0.59532f /* midQ */,
    3.29909f /* midRangeDb */,
    808.635f /* trebleHz */,
    4.17748f /* trebleRangeDb */,
    2302.16f /* presenceHz */,
    6.29877f /* presenceRangeDb */,
    21.3171f /* masterRangeDb */,
    0.877585f /* powerDrive */,
    0.138968f /* sag */,
    75.34f /* tightHz */,
    -12.7965f /* makeupDb */
};
}
