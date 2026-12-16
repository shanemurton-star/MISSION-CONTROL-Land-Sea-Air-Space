/* Isolated MissionControl host feasibility port of ITU-R-HF commit
 * 82017594a1c6cacfaa7e86954c4ae7b3a5825a3d. See NOTICE.md.
 * Not compiled into active firmware. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Local includes
#include "Common.h"
#include "Noise.h"
// End Local includes 

void InitializeNoise(
    struct NoiseParams* noiseP
) {
    noiseP->FaA = TINYDB;
    noiseP->FaG = TINYDB;
    noiseP->FaM = TINYDB;
    noiseP->FamT = TINYDB;

    noiseP->DlA = TINYDB;
    noiseP->DlG = TINYDB;
    noiseP->DlM = TINYDB;
    noiseP->DuG = TINYDB;
    noiseP->DuM = TINYDB;
    noiseP->DlT = TINYDB;
    noiseP->DuA = TINYDB;
    noiseP->DuT = TINYDB;
}

