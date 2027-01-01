#include "core/meter_profiles.h"

#include <string.h>

namespace lumiwatt {

static const MeterProfile kProfiles[] = {
    {
        "auto_sml",
        "meter.profile.auto_sml",
        MeterProtocol::Sml,
        9600, 8, 'N', 1, nullptr,
        {1, 0, 1, 8, 0, 255},
        {1, 0, 2, 8, 0, 255},
        {1, 0, 16, 7, 0, 255},
        {500, 2200, 500, 5800, 900, 3600, 5800, 2, 8, 12, 1},
        "pin.hint.generic"
    },
    {
        "iskra_mt631",
        "meter.profile.iskra_mt631",
        MeterProtocol::Sml,
        9600, 8, 'N', 1, nullptr,
        {1, 0, 1, 8, 0, 255},
        {1, 0, 2, 8, 0, 255},
        {1, 0, 16, 7, 0, 255},
        {500, 2200, 500, 5800, 900, 3600, 5800, 2, 8, 12, 1},
        "pin.hint.iskra_mt631"
    },
    {
        "ebz_dd3",
        "meter.profile.ebz_dd3",
        MeterProtocol::Sml,
        9600, 8, 'N', 1, nullptr,
        {1, 0, 1, 8, 0, 255},
        {1, 0, 2, 8, 0, 255},
        {1, 0, 16, 7, 0, 255},
        {500, 2000, 500, 5500, 900, 3500, 5500, 1, 6, 6, 1},
        "pin.hint.generic"
    },
    {
        "easymeter_q3a",
        "meter.profile.easymeter_q3a",
        MeterProtocol::Sml,
        9600, 8, 'N', 1, nullptr,
        {1, 0, 1, 8, 0, 255},
        {1, 0, 2, 8, 0, 255},
        {1, 0, 16, 7, 0, 255},
        {500, 2000, 500, 5500, 900, 3500, 5500, 1, 6, 6, 1},
        "pin.hint.generic"
    },
    {
        "landis_e320",
        "meter.profile.landis_e320",
        MeterProtocol::Sml,
        9600, 8, 'N', 1, nullptr,
        {1, 0, 1, 8, 0, 255},
        {1, 0, 2, 8, 0, 255},
        {1, 0, 16, 7, 0, 255},
        {500, 2200, 500, 5800, 900, 3600, 5800, 2, 8, 12, 1},
        "pin.hint.generic"
    },
    {
        "logarex_lk13",
        "meter.profile.logarex_lk13",
        MeterProtocol::Sml,
        9600, 8, 'N', 1, nullptr,
        {1, 0, 1, 8, 0, 255},
        {1, 0, 2, 8, 0, 255},
        {1, 0, 16, 7, 0, 255},
        {500, 2000, 500, 5500, 900, 3500, 5500, 1, 6, 6, 1},
        "pin.hint.generic"
    },
    {
        "holley_dtz541",
        "meter.profile.holley_dtz541",
        MeterProtocol::Sml,
        9600, 8, 'N', 1, nullptr,
        {1, 0, 1, 8, 0, 255},
        {1, 0, 2, 8, 0, 255},
        {1, 0, 16, 7, 0, 255},
        {500, 2200, 500, 5800, 900, 3600, 5800, 2, 8, 12, 1},
        "pin.hint.generic"
    },
    {
        "d0_generic",
        "meter.profile.d0_generic",
        MeterProtocol::D0,
        300, 7, 'E', 1, "/?!\r\n",
        {1, 0, 1, 8, 0, 255},
        {1, 0, 2, 8, 0, 255},
        {1, 0, 16, 7, 0, 255},
        {500, 2000, 500, 5500, 900, 3500, 5500, 2, 8, 12, 1},
        "pin.hint.generic"
    },
    {
        "custom",
        "meter.profile.custom",
        MeterProtocol::Sml,
        9600, 8, 'N', 1, nullptr,
        {1, 0, 1, 8, 0, 255},
        {1, 0, 2, 8, 0, 255},
        {1, 0, 16, 7, 0, 255},
        {500, 2200, 500, 5800, 900, 3600, 5800, 2, 8, 12, 1},
        "pin.hint.generic"
    }
};

const MeterProfile* meterProfiles() {
    return kProfiles;
}

size_t meterProfileCount() {
    return sizeof(kProfiles) / sizeof(kProfiles[0]);
}

const MeterProfile* findMeterProfile(const char* id) {
    if (!id) {
        return &kProfiles[0];
    }
    for (size_t i = 0; i < meterProfileCount(); ++i) {
        if (strcmp(kProfiles[i].id, id) == 0) {
            return &kProfiles[i];
        }
    }
    return &kProfiles[0];
}

} // namespace lumiwatt
