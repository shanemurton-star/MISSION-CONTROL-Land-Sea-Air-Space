#include "satellite_radio.h"
#include <stddef.h>
/* References reviewed 2026-10-12. See SATELLITE_DOSSIER.md for URLs. */
static const satellite_radio_profile_t profiles[] = {
    {25544,"Crewed station / ARISS",
     "FM REPEATER\nUP 145.990 MHz / 67 Hz tone\nDOWN 437.800 MHz\n\nPACKET / APRS\n145.825 MHz\n\nCREW VOICE RECEIVE\n145.800 MHz FM",
     "Modes are scheduled and may be unavailable. Check ARISS current status; a visible pass does not mean a crew contact or repeater is available.","ARISS / AMSAT"},
    {27607,"SaudiSat-1C / FM repeater",
     "FM REPEATER\nUP 145.850 MHz / 67 Hz tone\nDOWN 436.795 MHz\n\nACCESS TIMER\n74.4 Hz tone for 2 seconds arms the 10-minute timer.",
     "Listen before transmitting. Use only enough power to access the repeater.","AMSAT FM reference"},
    {43017,"Fox-1B / FM repeater",
     "FM REPEATER\nUP 435.250 MHz\nDOWN 145.960 MHz\nNo access tone per AMSAT's April 2025 update.",
     "Battery-limited: sunlight operation only. Do not attempt access in eclipse. Sunlight is not calculated here; operational availability is unknown.","AMSAT AO-91 / FM reference"},
    {44909,"DOSAAF-85 / linear transponder",
     "INVERTING LINEAR / SSB-CW\nUP LSB 145.935-145.995 MHz\nDOWN USB 435.610-435.670 MHz\n\nCW BEACON\n435.605 MHz",
     "An inverting transponder reverses frequency direction across the passband. Keep signals modest; check current operating reports before use.","AMSAT linear reference"},
    {24278,"JAS-2 / linear transponder",
     "INVERTING LINEAR / SSB-CW\nUP LSB 145.900-146.000 MHz\nDOWN USB 435.800-435.900 MHz\n\nCW BEACON\n435.795 MHz",
     "Activation is scheduled and battery-dependent. A predicted pass is not confirmation that the transponder is active.","AMSAT linear reference"},
    {7530,"AMSAT-OSCAR 7 / linear transponder",
     "MODE B / INVERTING\nUP LSB 432.125-432.175 MHz\nDOWN USB 145.925-145.975 MHz\n\nMODE A / NON-INVERTING\nUP USB 145.850-145.950 MHz\nDOWN USB 29.400-29.500 MHz\n\nBEACON 29.502 MHz",
     "Sunlight operation only; Mode A/B availability varies. Sunlight and active mode are not calculated here. Check AMSAT status reports.","AMSAT linear reference"},
    {28654,"Retired NOAA weather satellite","NO ACTIVE RADIO SERVICE LISTED",
     "NOAA-18 was decommissioned June 6, 2025. An orbital prediction is not an active weather-image service.","NOAA / NESDIS"},
    {33591,"Retired NOAA weather satellite","NO ACTIVE RADIO SERVICE LISTED",
     "NOAA-19 was decommissioned August 13, 2025. An orbital prediction is not an active weather-image service.","NOAA / NESDIS"}
};
const satellite_radio_profile_t *satellite_radio_profile(uint32_t catalog)
{
    for(unsigned i=0;i<sizeof(profiles)/sizeof(profiles[0]);i++)
        if(profiles[i].catalog==catalog) return &profiles[i];
    return NULL;
}
