#pragma once
// Partial list. IDs come from community knowledge, NOT from bindings: verify in game.
#include <unordered_map>
namespace bs {
inline std::unordered_map<int, char const*> const& triggers() {
    static std::unordered_map<int, char const*> const t{
        {901,"Move"},{1346,"Rotate"},{2067,"Scale"},{1347,"Follow"},{1007,"Alpha"},{899,"Color"},
        {1006,"Pulse"},{1049,"Toggle"},{1268,"Spawn"},{1616,"Stop"},{1595,"Touch"},{1815,"Collision"},
        {3609,"Instant Collision"},{1611,"Count"},{1811,"Instant Count"},{3619,"Item Edit"},
        {3620,"Item Compare"},{1817,"Pickup"},{1912,"Random"},{2068,"Advanced Random"},
        {3607,"Sequence"},{3614,"Time"},{1520,"Shake"},{1934,"Song"},{3602,"SFX"},
        {3605,"Edit Song"},{3603,"Edit SFX"},{1913,"Zoom"},{1914,"Static Camera"},
        {1916,"Camera Offset"},{2015,"Camera Rotate"},{2066,"Gravity"}};
    return t;
}
}
