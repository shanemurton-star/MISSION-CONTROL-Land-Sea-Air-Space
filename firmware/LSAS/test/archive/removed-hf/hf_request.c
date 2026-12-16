#include "hf_request.h"
#include <math.h>

static bool grid_position(const char *grid, double *lat, double *lon)
{
    if (!grid) return false;
    size_t length = strnlen(grid, 7);
    if (length != 4 && length != 6) return false;
    unsigned a = toupper((unsigned char)grid[0]), b = toupper((unsigned char)grid[1]);
    if (a < 'A' || a > 'R' || b < 'A' || b > 'R' ||
        !isdigit((unsigned char)grid[2]) || !isdigit((unsigned char)grid[3])) return false;
    double x = -180.0 + (a - 'A') * 20.0 + (grid[2] - '0') * 2.0;
    double y = -90.0 + (b - 'A') * 10.0 + (grid[3] - '0');
    if (length == 6) {
        unsigned c = toupper((unsigned char)grid[4]), d = toupper((unsigned char)grid[5]);
        if (c < 'A' || c > 'X' || d < 'A' || d > 'X') return false;
        x += (c - 'A' + 0.5) * (2.0 / 24.0);
        y += (d - 'A' + 0.5) / 24.0;
    } else { x += 1; y += 0.5; }
    *lat = y; *lon = x; return true;
}

bool hf_request_frequency(unsigned band,double *frequency_mhz)
{
    static const double frequencies[]={3.6,7.1,10.12,14.1,18.1,21.1,24.93,28.1};
    if(!frequency_mhz || band>=sizeof(frequencies)/sizeof(frequencies[0])) return false;
    *frequency_mhz=frequencies[band]; return true;
}

hf_request_status_t hf_request_prepare(const voacap_settings_t *settings,
    const char *station_grid, double fallback_latitude, double fallback_longitude,
    time_t utc_date, unsigned band, unsigned hour, hf_request_t *request)
{
    if (!request || !voacap_settings_valid(settings, true)) return HF_REQUEST_SETTINGS;
    double frequency;
    if (!hf_request_frequency(band,&frequency) || hour >= 24) return HF_REQUEST_CELL;
    struct tm utc;
    if (!gmtime_r(&utc_date, &utc) || utc.tm_year < 120 || utc.tm_year > 199)
        return HF_REQUEST_CLOCK;
    hf_request_t prepared = {0};
    prepared.settings = *settings;
    if (!grid_position(settings->grid, &prepared.rx_latitude, &prepared.rx_longitude))
        return HF_REQUEST_SETTINGS;
    if (station_grid && station_grid[0]) {
        if (!grid_position(station_grid, &prepared.tx_latitude, &prepared.tx_longitude))
            return HF_REQUEST_STATION;
        prepared.station_grid_used = true;
    } else {
        if (!isfinite(fallback_latitude) || !isfinite(fallback_longitude) ||
            fabs(fallback_latitude) > 90 || fabs(fallback_longitude) > 180)
            return HF_REQUEST_STATION;
        prepared.tx_latitude = fallback_latitude; prepared.tx_longitude = fallback_longitude;
    }
    if (prepared.tx_latitude == prepared.rx_latitude && prepared.tx_longitude == prepared.rx_longitude)
        return HF_REQUEST_SAME_LOCATION;
    prepared.frequency_mhz = frequency;
    /* P533 txpower is dB relative to one kilowatt, NOT dBm or dBW. */
    prepared.tx_power_dbkw = 10.0 * log10(settings->watts / 1000.0);
    prepared.year = utc.tm_year + 1900; prepared.month = utc.tm_mon + 1;
    prepared.hour = hour; prepared.band = band;
    *request = prepared; return HF_REQUEST_OK;
}

const char *hf_request_status_text(hf_request_status_t status)
{
    switch (status) {
    case HF_REQUEST_OK: return "INPUTS PREPARED / MODEL DATA PENDING";
    case HF_REQUEST_SETTINGS: return "SET DESTINATION / CHECK HF SETTINGS";
    case HF_REQUEST_STATION: return "CHECK HAM STATION LOCATION";
    case HF_REQUEST_CLOCK: return "WAITING FOR UTC CLOCK";
    case HF_REQUEST_CELL: return "INVALID BAND / UTC HOUR";
    case HF_REQUEST_SAME_LOCATION: return "DESTINATION MATCHES STATION";
    default: return "HF INPUT ERROR";
    }
}

bool hf_request_set_environment(hf_request_t *request,const hf_model_settings_t *settings)
{
    if(!request || !hf_model_settings_valid(settings) || !settings->configured) return false;
    request->environment=*settings; return true;
}

bool hf_request_set_antenna_inputs(hf_request_t *request,const hf_antenna_settings_t *settings)
{
    if(!request || !hf_antenna_settings_valid(settings) || !settings->configured) return false;
    request->antenna_inputs=*settings;return true;
}
