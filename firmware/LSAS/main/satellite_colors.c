#include "satellite_colors.h"
static const uint32_t colors[] = {0x7BCBB1, 0x98D4E6, 0xDFC080, 0xCCA3CE,
                                  0xB0A0D5, 0xDFA68A, 0xB7DCE2, 0xC5CB99};
void satellite_colors_sync(satellite_colors_t *s, const uint32_t *ids, size_t n) {
    if (!s)
        return;
    if (n > 8)
        n = 8;
    for (unsigned i = 0; i < 8; i++) {
        int found = 0;
        for (size_t j = 0; j < n; j++)
            found |= ids[j] && ids[j] == s->catalog[i];
        if (!found)
            s->catalog[i] = 0;
    }
    for (size_t j = 0; j < n; j++) {
        if (!ids[j])
            continue;
        int found = 0;
        for (unsigned i = 0; i < 8; i++)
            found |= s->catalog[i] == ids[j];
        if (!found)
            for (unsigned i = 0; i < 8; i++)
                if (!s->catalog[i]) {
                    s->catalog[i] = ids[j];
                    break;
                }
    }
}
uint32_t satellite_colors_get(const satellite_colors_t *s, uint32_t id) {
    if (s && id)
        for (unsigned i = 0; i < 8; i++)
            if (s->catalog[i] == id)
                return colors[i];
    return 0xA3B9CD;
}
