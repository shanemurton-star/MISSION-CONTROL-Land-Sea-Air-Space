#include "aprs_parser.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static void copy_field(char *destination, size_t size, const char *start, size_t length)
{
    if (!destination || !size) return;
    if (!start) { destination[0] = 0; return; }
    if (length >= size) length = size - 1;
    memcpy(destination, start, length);
    destination[length] = 0;
}

static bool base91_value(const char *text, size_t count, uint32_t *value)
{
    uint32_t result = 0;
    for (size_t i = 0; i < count; ++i) {
        unsigned char c = (unsigned char)text[i];
        if (c < 33 || c > 123) return false;
        result = result * 91U + (uint32_t)(c - 33U);
    }
    *value = result;
    return true;
}

static bool parse_latitude(const char *text, double *latitude)
{
    if (!text || !latitude || !isdigit((unsigned char)text[0]) ||
        !isdigit((unsigned char)text[1]) || !isdigit((unsigned char)text[2]) ||
        !isdigit((unsigned char)text[3]) || text[4] != '.' ||
        !isdigit((unsigned char)text[5]) || !isdigit((unsigned char)text[6]) ||
        (text[7] != 'N' && text[7] != 'S')) return false;
    double degrees = (text[0] - '0') * 10.0 + text[1] - '0';
    double minutes = (text[2] - '0') * 10.0 + text[3] - '0' +
                     (text[5] - '0') / 10.0 + (text[6] - '0') / 100.0;
    if (minutes >= 60.0 || degrees > 90.0) return false;
    *latitude = degrees + minutes / 60.0;
    if (text[7] == 'S') *latitude = -*latitude;
    return true;
}

static bool parse_longitude(const char *text, double *longitude)
{
    if (!text || !longitude || !isdigit((unsigned char)text[0]) ||
        !isdigit((unsigned char)text[1]) || !isdigit((unsigned char)text[2]) ||
        !isdigit((unsigned char)text[3]) || !isdigit((unsigned char)text[4]) ||
        text[5] != '.' || !isdigit((unsigned char)text[6]) ||
        !isdigit((unsigned char)text[7]) ||
        (text[8] != 'E' && text[8] != 'W')) return false;
    double degrees = (text[0] - '0') * 100.0 + (text[1] - '0') * 10.0 + text[2] - '0';
    double minutes = (text[3] - '0') * 10.0 + text[4] - '0' +
                     (text[6] - '0') / 10.0 + (text[7] - '0') / 100.0;
    if (minutes >= 60.0 || degrees > 180.0) return false;
    *longitude = degrees + minutes / 60.0;
    if (text[8] == 'W') *longitude = -*longitude;
    return true;
}

static const char *parse_position(const char *text, aprs_observation_t *observation)
{
    if (!text || !text[0]) return NULL;
    if (strlen(text) >= 19 && parse_latitude(text, &observation->latitude) &&
        parse_longitude(text + 9, &observation->longitude)) {
        observation->symbol_table = (uint8_t)text[8];
        observation->symbol_code = (uint8_t)text[18];
        observation->has_position = true;
        return text + 19;
    }
    if (strlen(text) >= 10) {
        uint32_t encoded_latitude, encoded_longitude;
        if (base91_value(text + 1, 4, &encoded_latitude) &&
            base91_value(text + 5, 4, &encoded_longitude)) {
            observation->symbol_table = (uint8_t)text[0];
            observation->symbol_code = (uint8_t)text[9];
            observation->latitude = 90.0 - (double)encoded_latitude / 380926.0;
            observation->longitude = -180.0 + (double)encoded_longitude / 190463.0;
            observation->has_position = observation->latitude >= -90.0 &&
                observation->latitude <= 90.0 && observation->longitude >= -180.0 &&
                observation->longitude <= 180.0;
            return observation->has_position ? text + 10 : NULL;
        }
    }
    return NULL;
}

static void parse_position_extensions(const char *text, aprs_observation_t *observation)
{
    if (!text) return;
    if (observation->symbol_code!='_' && strlen(text)>=7 && isdigit((unsigned char)text[0]) && isdigit((unsigned char)text[1]) &&
        isdigit((unsigned char)text[2]) && text[3] == '/' &&
        isdigit((unsigned char)text[4]) && isdigit((unsigned char)text[5]) &&
        isdigit((unsigned char)text[6])) {
        observation->course_degrees = (float)((text[0] - '0') * 100 +
            (text[1] - '0') * 10 + text[2] - '0');
        int speed_knots = (text[4] - '0') * 100 + (text[5] - '0') * 10 + text[6] - '0';
        observation->speed_mph = speed_knots * 1.150779f;
        observation->has_course = observation->course_degrees <= 360.0f;
        observation->has_speed = true;
    }
    const char *altitude = strstr(text, "/A=");
    if (altitude && strlen(altitude) >= 9) {
        char value[7]; copy_field(value, sizeof(value), altitude + 3, 6);
        bool valid = true;
        for (size_t i = 0; i < 6; ++i) if (!isdigit((unsigned char)value[i])) valid = false;
        if (valid) {
            observation->altitude_feet = strtof(value, NULL);
            observation->has_altitude = true;
        }
    }
    const char *temperature = strchr(text, 't');
    if (observation->symbol_code=='_' && temperature && strlen(temperature)>=4 && isdigit((unsigned char)temperature[1]) &&
        isdigit((unsigned char)temperature[2]) && isdigit((unsigned char)temperature[3])) {
        observation->temperature_f = (float)((temperature[1] - '0') * 100 +
            (temperature[2] - '0') * 10 + temperature[3] - '0');
        observation->has_weather = true;
    }
    if(observation->symbol_code=='_'&&temperature&&strlen(temperature)>=4&&temperature[1]=='-'&&isdigit((unsigned char)temperature[2])&&isdigit((unsigned char)temperature[3])) {
        observation->temperature_f=-(float)((temperature[2]-'0')*10+temperature[3]-'0');observation->has_weather=true;
    }
    const char *humidity = strchr(text, 'h');
    if (observation->symbol_code=='_' && humidity && strlen(humidity)>=3 && isdigit((unsigned char)humidity[1]) &&
        isdigit((unsigned char)humidity[2])) {
        unsigned value = (unsigned)((humidity[1] - '0') * 10 + humidity[2] - '0');
        observation->humidity_percent = value ? (uint8_t)value : 100;
        observation->has_weather = true;
    }
    copy_field(observation->comment, sizeof(observation->comment), text, strlen(text));
}

static aprs_station_type_t classify(const aprs_observation_t *observation)
{
    if (observation->is_object) return APRS_STATION_OBJECT;
    if (observation->has_weather || observation->symbol_code == '_') return APRS_STATION_WEATHER;
    if (observation->symbol_code == '#') return APRS_STATION_DIGIPEATER;
    /* qAR/qAO names the receiving gateway, not the originating station. */
    if (observation->symbol_code == '&') return APRS_STATION_IGATE;
    if (observation->has_speed || observation->has_course ||
        strchr(">'vukbsjOPY", observation->symbol_code)) return APRS_STATION_MOBILE;
    if (observation->has_position) return APRS_STATION_FIXED;
    return APRS_STATION_UNKNOWN;
}

bool aprs_parser_parse_line(const char *line, int64_t received_at_utc,
                            aprs_source_t source, aprs_observation_t *observation)
{
    if (!line || !observation || line[0] == '#' || strlen(line) >= 512) return false;
    memset(observation, 0, sizeof(*observation));
    observation->latitude = NAN; observation->longitude = NAN;
    observation->speed_mph = NAN; observation->course_degrees = NAN;
    observation->altitude_feet = NAN; observation->temperature_f = NAN;
    observation->heard_at_utc = received_at_utc;
    observation->source_mask = (uint8_t)source;
    copy_field(observation->raw, sizeof(observation->raw), line, strlen(line));

    const char *greater = strchr(line, '>');
    const char *colon = strchr(line, ':');
    if (!greater || !colon || greater == line || colon <= greater + 1) return false;
    copy_field(observation->callsign, sizeof(observation->callsign), line,
               (size_t)(greater - line));
    const char *comma = memchr(greater + 1, ',', (size_t)(colon - greater - 1));
    const char *destination_end = comma ? comma : colon;
    copy_field(observation->destination, sizeof(observation->destination), greater + 1,
               (size_t)(destination_end - greater - 1));
    if (comma) copy_field(observation->path, sizeof(observation->path), comma + 1,
                          (size_t)(colon - comma - 1));
    strlcpy(observation->identity, observation->callsign, sizeof(observation->identity));

    const char *information = colon + 1;
    const char *position = NULL;
    switch (information[0]) {
    case '!': case '=':
        position = parse_position(information + 1, observation);
        break;
    case '/': case '@':
        if (strlen(information) > 8) position = parse_position(information + 8, observation);
        break;
    case ';': {
        if (strlen(information) > 18) {
            char name[APRS_CALLSIGN_LENGTH] = {0};
            copy_field(name, sizeof(name), information + 1, 9);
            for (int i = 8; i >= 0 && name[i] == ' '; --i) name[i] = 0;
            if (name[0]) strlcpy(observation->identity, name, sizeof(observation->identity));
            observation->is_object = true;
            position = parse_position(information + 18, observation);
        }
        break;
    }
    case ')': {
        const char *delimiter = strpbrk(information + 1, "!_");
        if (delimiter) {
            copy_field(observation->identity, sizeof(observation->identity), information + 1,
                       (size_t)(delimiter - information - 1));
            observation->is_object = true;
            position = parse_position(delimiter + 1, observation);
        }
        break;
    }
    case '>':
        copy_field(observation->comment, sizeof(observation->comment), information + 1,
                   strlen(information + 1));
        break;
    default:
        break;
    }
    if (position) parse_position_extensions(position, observation);
    if (!observation->comment[0] && information[0] != '>')
        copy_field(observation->comment, sizeof(observation->comment), information,
                   strlen(information));
    if(observation->has_position)observation->position_at_utc=received_at_utc;
    observation->type = classify(observation);
    return observation->identity[0] != 0;
}

const char *aprs_station_type_name(aprs_station_type_t type)
{
    switch (type) {
    case APRS_STATION_MOBILE: return "MOBILE";
    case APRS_STATION_FIXED: return "FIXED";
    case APRS_STATION_WEATHER: return "WEATHER";
    case APRS_STATION_DIGIPEATER: return "DIGI";
    case APRS_STATION_IGATE: return "IGATE";
    case APRS_STATION_OBJECT: return "OBJECT";
    default: return "OTHER";
    }
}
