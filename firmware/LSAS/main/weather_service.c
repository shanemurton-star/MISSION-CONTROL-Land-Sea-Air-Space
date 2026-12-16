#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "snapshot_policy.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include "weather_service.h"
#include "network_gate.h"

#define RESPONSE_LIMIT (256U * 1024U)
#define CACHE_NAMESPACE "weather"
#define CACHE_KEY "snapshot_v1"
#define REFRESH_SECONDS (10U * 60U)

static const char *TAG = "weather_service";
static SemaphoreHandle_t lock;
static weather_result_t latest;
static double request_latitude;
static double request_longitude;
static bool running;
static TaskHandle_t weather_task_handle;
static uint32_t location_revision;
static bool same_location(double a, double b, double c, double d) {
    return isfinite(a) && isfinite(b) && isfinite(c) && isfinite(d) &&
           fabs(a-c) < 0.00001 && fabs(b-d) < 0.00001;
}

typedef struct { char *data; size_t length; bool overflow; } response_buffer_t;

static esp_err_t http_event(esp_http_client_event_t *event)
{
    response_buffer_t *buffer = event->user_data;
    if (event->event_id == HTTP_EVENT_ON_DATA && event->data_len > 0) {
        size_t available = RESPONSE_LIMIT - buffer->length;
        if ((size_t)event->data_len > available) {
            buffer->overflow = true;
            return ESP_FAIL;
        }
        memcpy(buffer->data + buffer->length, event->data, event->data_len);
        buffer->length += event->data_len;
    }
    return ESP_OK;
}

static esp_err_t get_json(const char *url, cJSON **document)
{
    *document = NULL;
    response_buffer_t buffer = {.data = heap_caps_malloc(RESPONSE_LIMIT + 1,
                                                         MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)};
    if (!buffer.data) return ESP_ERR_NO_MEM;
    esp_http_client_config_t config = {
        .url = url, .event_handler = http_event, .user_data = &buffer,
        .timeout_ms = 12000, .crt_bundle_attach = esp_crt_bundle_attach,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client) {
        esp_http_client_set_header(client, "Accept", "application/json, application/geo+json");
        esp_http_client_set_header(client, "User-Agent",
                                   "MissionControl-ESP32/2.0 (personal weather panel)");
    }
    esp_err_t result = client ? esp_http_client_perform(client) : ESP_ERR_NO_MEM;
    int status_code = client ? esp_http_client_get_status_code(client) : 0;
    if (result == ESP_OK && status_code != 200) {
        ESP_LOGW(TAG, "HTTP status %d from %s", status_code, url);
        result = ESP_ERR_HTTP_BASE;
    } else if (result != ESP_OK) {
        ESP_LOGW(TAG, "HTTP request failed for %s: %s", url, esp_err_to_name(result));
    }
    if (result == ESP_OK && buffer.overflow) {
        ESP_LOGW(TAG, "NWS response exceeded %u bytes: %s",
                 (unsigned)RESPONSE_LIMIT, url);
        result = ESP_ERR_INVALID_SIZE;
    }
    /* The response buffer is ours. Retire TLS/socket state before allocating
     * the document, avoiding overlap with a large hourly forecast tree. */
    if (client) esp_http_client_cleanup(client);
    if (result == ESP_OK) {
        buffer.data[buffer.length] = '\0';
        *document = cJSON_ParseWithLength(buffer.data, buffer.length);
        if (!*document) {
            ESP_LOGW(TAG, "Could not parse %u-byte NWS response: %s",
                     (unsigned)buffer.length, url);
            result = ESP_ERR_INVALID_RESPONSE;
        }
    }
    free(buffer.data);
    return result;
}

static const cJSON *path2(const cJSON *root, const char *first, const char *second)
{
    return cJSON_GetObjectItemCaseSensitive(
        cJSON_GetObjectItemCaseSensitive(root, first), second);
}

static float measurement(const cJSON *properties, const char *name)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(properties, name);
    const cJSON *value = cJSON_GetObjectItemCaseSensitive(item, "value");
    return cJSON_IsNumber(value) ? (float)value->valuedouble : NAN;
}

static float c_to_f(float value) { return value * 1.8f + 32.0f; }
static float kmh_to_mph(float value) { return value * 0.621371f; }

static const char *compass(float degrees)
{
    static const char *names[] = {"N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE",
                                  "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW"};
    if (!isfinite(degrees)) return "--";
    return names[(int)lroundf(degrees / 22.5f) & 15];
}

static void publish(weather_status_t status, esp_err_t error,
                    const weather_snapshot_t *snapshot)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    if (snapshot && status == WEATHER_CACHED &&
        !snapshot_cache_should_restore(latest.snapshot.schema_version != 0,
            latest.snapshot.fetched_at_utc, snapshot->fetched_at_utc)) {
        snapshot = NULL;
        if (error == ESP_OK) { xSemaphoreGive(lock); return; }
    }
    latest.status = status;
    latest.last_error = error;
    if (snapshot) latest.snapshot = *snapshot;
    xSemaphoreGive(lock);
}

static void cache_save(const weather_snapshot_t *snapshot)
{
    nvs_handle_t handle;
    if (nvs_open(CACHE_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) return;
    if (nvs_set_blob(handle, CACHE_KEY, snapshot, sizeof(*snapshot)) == ESP_OK) nvs_commit(handle);
    nvs_close(handle);
}

static bool cache_load(weather_snapshot_t *snapshot)
{
    nvs_handle_t handle;
    if (nvs_open(CACHE_NAMESPACE, NVS_READONLY, &handle) != ESP_OK) return false;
    memset(snapshot,0,sizeof(*snapshot));
    size_t size=sizeof(*snapshot);
    esp_err_t result=nvs_get_blob(handle,CACHE_KEY,snapshot,&size);
    nvs_close(handle);
    if(result!=ESP_OK)return false;
    if(size==sizeof(*snapshot)&&snapshot->schema_version==4)return true;
    if(size==offsetof(weather_snapshot_t,condition_icon)&&snapshot->schema_version==3)return true;
    /* Layout-preserving v2 prefix. Never invent a known all-clear from it. */
    if(size==offsetof(weather_snapshot_t,alert_status_valid)&&snapshot->schema_version==2){snapshot->alert_status_valid=false;return true;}
    return false;
}

static void parse_observation(const cJSON *root, weather_snapshot_t *out)
{
    const cJSON *p = cJSON_GetObjectItemCaseSensitive(root, "properties");
    const cJSON *text = cJSON_GetObjectItemCaseSensitive(p, "textDescription");
    out->condition[0] = out->condition_icon[0] = 0;
    if (cJSON_IsString(text)) strlcpy(out->condition, text->valuestring, sizeof(out->condition));
    const cJSON *icon = cJSON_GetObjectItemCaseSensitive(p, "icon");
    if (cJSON_IsString(icon)) strlcpy(out->condition_icon, icon->valuestring, sizeof(out->condition_icon));
    ESP_LOGI(TAG, "Observation condition=%s icon=%s", out->condition[0] ? out->condition : "NOT REPORTED", out->condition_icon[0] ? out->condition_icon : "NOT REPORTED");
    float temperature_c = measurement(p, "temperature");
    float dew_c = measurement(p, "dewpoint");
    float humidity = measurement(p, "relativeHumidity");
    float wind_kmh = measurement(p, "windSpeed");
    float gust_kmh = measurement(p, "windGust");
    float direction = measurement(p, "windDirection");
    float pressure_pa = measurement(p, "barometricPressure");
    out->temperature_f = isfinite(temperature_c) ? c_to_f(temperature_c) : NAN;
    out->dew_point_f = isfinite(dew_c) ? c_to_f(dew_c) : NAN;
    if (!isfinite(humidity) && isfinite(temperature_c) && isfinite(dew_c)) {
        humidity = 100.0f * expf((17.625f * dew_c) / (243.04f + dew_c) -
                                (17.625f * temperature_c) / (243.04f + temperature_c));
    }
    out->humidity_percent = humidity;
    out->wind_speed_mph = isfinite(wind_kmh) ? kmh_to_mph(wind_kmh) : NAN;
    out->wind_gust_mph = isfinite(gust_kmh) ? kmh_to_mph(gust_kmh) : NAN;
    out->pressure_in_hg = isfinite(pressure_pa) ? pressure_pa * 0.000295300f : NAN;
    strlcpy(out->wind_direction, compass(direction), sizeof(out->wind_direction));
}

/* Accept both documented NWS forecast temperature representations. */
static bool forecast_temperature(const cJSON *period, int16_t *fahrenheit) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(period, "temperature");
  const cJSON *value = item;
  const cJSON *unit =
      cJSON_GetObjectItemCaseSensitive(period, "temperatureUnit");
  bool quantity = cJSON_IsObject(item);
  if (quantity) {
    value = cJSON_GetObjectItemCaseSensitive(item, "value");
    const cJSON *code = cJSON_GetObjectItemCaseSensitive(item, "unitCode");
    if (cJSON_IsString(code))
      unit = code;
  }
  if (!cJSON_IsNumber(value) || !isfinite(value->valuedouble))
    return false;
  double f = value->valuedouble;
  if (cJSON_IsString(unit)) {
    if (!strcmp(unit->valuestring, "C") || strstr(unit->valuestring, "degC"))
      f = f * 1.8 + 32;
    else if (strcmp(unit->valuestring, "F") &&
             !strstr(unit->valuestring, "degF"))
      return false;
  } else if (quantity)
    return false;
  if (f < INT16_MIN || f > INT16_MAX)
    return false;
  *fahrenheit = (int16_t)lround(f);
  return true;
}

/* The period's explicit offset defines the forecast's local civil date; do
 * not use the panel/Mac timezone or equate an early-morning Overnight to Today.
 */
static bool forecast_dates(const cJSON *periods, char today[11],
                           char tomorrow[11], int *offset) {
  time_t now = time(NULL);
  if (now < 1704067200)
    return false;
  const cJSON *period;
  cJSON_ArrayForEach(period, periods) {
    const cJSON *start = cJSON_GetObjectItemCaseSensitive(period, "startTime");
    if (!cJSON_IsString(start))
      continue;
    size_t n = strlen(start->valuestring);
    if (n < 20 || start->valuestring[10] != 'T')
      continue;
    int seconds = 0;
    if (start->valuestring[n - 1] != 'Z') {
      const char *zone = start->valuestring + n - 6;
      int hour, minute;
      if ((*zone != '+' && *zone != '-') ||
          sscanf(zone + 1, "%2d:%2d", &hour, &minute) != 2 || hour > 23 ||
          minute > 59 || hour < 0 || minute < 0)
        continue;
      seconds = (hour * 3600 + minute * 60) * (*zone == '-' ? -1 : 1);
    }
    struct tm civil;
    time_t local = now + seconds;
    if (!gmtime_r(&local, &civil) || !strftime(today, 11, "%Y-%m-%d", &civil))
      return false;
    local += 86400;
    if (!gmtime_r(&local, &civil) ||
        !strftime(tomorrow, 11, "%Y-%m-%d", &civil))
      return false;
    *offset = seconds;
    return true;
  }
  return false;
}

static void parse_forecast(const cJSON *root, weather_snapshot_t *out) {
  const cJSON *periods = path2(root, "properties", "periods");
  if (!cJSON_IsArray(periods) || !cJSON_GetArraySize(periods))
    return;
  char today[11], tomorrow[11];
  int offset = 0;
  bool calendar = forecast_dates(periods, today, tomorrow, &offset);
  if (calendar && out->fetched_at_utc > 0) {
    time_t saved = out->fetched_at_utc + offset;
    struct tm civil;
    char date[11];
    if (gmtime_r(&saved, &civil) &&
        strftime(date, sizeof(date), "%Y-%m-%d", &civil) &&
        strcmp(date, today)) {
      out->has_today_high = out->has_today_low = false;
      out->has_tomorrow_high = out->has_tomorrow_low = false;
      out->today_condition[0] = out->tomorrow_condition[0] = 0;
    }
  }
  bool day_started = false, daytime_summary[2] = {false, false};
  bool high_seen[2] = {false, false};
  int day = 0;
  unsigned logged = 0;
  const cJSON *period;
  cJSON_ArrayForEach(period, periods) {
    const cJSON *is_day = cJSON_GetObjectItemCaseSensitive(period, "isDaytime");
    if (!cJSON_IsBool(is_day))
      continue;
    bool daytime = cJSON_IsTrue(is_day);
    if (calendar) {
      const cJSON *start =
          cJSON_GetObjectItemCaseSensitive(period, "startTime");
      if (!cJSON_IsString(start) || strlen(start->valuestring) < 10)
        continue;
      if (!strncmp(start->valuestring, today, 10))
        day = 0;
      else if (!strncmp(start->valuestring, tomorrow, 10))
        day = 1;
      else
        continue;
    } else {
      if (daytime && day_started)
        day++;
      day_started = true;
      if (day > 1)
        break;
    }
    int16_t f = 0;
    bool valid = forecast_temperature(period, &f);
    if (valid) {
      if (day == 0 && daytime) {
        if (!high_seen[0] || f > out->today_high_f)
          out->today_high_f = f;
        out->has_today_high = high_seen[0] = true;
      }
      if (day == 0 && !daytime) {
        out->today_low_f = f;
        out->has_today_low = true;
      }
      if (day == 1 && daytime) {
        if (!high_seen[1] || f > out->tomorrow_high_f)
          out->tomorrow_high_f = f;
        out->has_tomorrow_high = high_seen[1] = true;
      }
      if (day == 1 && !daytime) {
        out->tomorrow_low_f = f;
        out->has_tomorrow_low = true;
      }
    }
    const cJSON *condition =
        cJSON_GetObjectItemCaseSensitive(period, "shortForecast");
    if (cJSON_IsString(condition) && condition->valuestring[0] &&
        (daytime || !daytime_summary[day])) {
      char *target = day ? out->tomorrow_condition : out->today_condition;
      strlcpy(target, condition->valuestring, sizeof(out->today_condition));
      if (daytime)
        daytime_summary[day] = true;
    }
    if (logged++ < 4) {
      const cJSON *name = cJSON_GetObjectItemCaseSensitive(period, "name");
      const cJSON *raw =
          cJSON_GetObjectItemCaseSensitive(period, "temperature");
      const char *type = cJSON_IsNumber(raw)   ? "number"
                         : cJSON_IsObject(raw) ? "quantity"
                                               : "missing";
      ESP_LOGI(TAG,
               "Forecast period=%.32s target=%d daytime=%d type=%s "
               "temperature_valid=%d F=%d",
               cJSON_IsString(name) ? name->valuestring : "unnamed", day,
               daytime, type, valid, f);
    }
  }
  ESP_LOGI(TAG,
           "Forecast selected calendar=%d today_hi=%d/%d today_lo=%d/%d "
           "tomorrow_hi=%d/%d tomorrow_lo=%d/%d",
           calendar, out->has_today_high, out->today_high_f, out->has_today_low,
           out->today_low_f, out->has_tomorrow_high, out->tomorrow_high_f,
           out->has_tomorrow_low, out->tomorrow_low_f);
}

static void parse_hourly(const cJSON *root, weather_snapshot_t *out) {
  const cJSON *periods = path2(root, "properties", "periods");
  const cJSON *period;
  cJSON_ArrayForEach(period, periods) {
    if (out->hourly_count >= WEATHER_MAX_HOURLY)
      break;
    weather_hour_t *hour = &out->hourly[out->hourly_count];
    const cJSON *temperature =
        cJSON_GetObjectItemCaseSensitive(period, "temperature");
    const cJSON *start = cJSON_GetObjectItemCaseSensitive(period, "startTime");
    const cJSON *condition =
        cJSON_GetObjectItemCaseSensitive(period, "shortForecast");
    const cJSON *wind_speed =
        cJSON_GetObjectItemCaseSensitive(period, "windSpeed");
    const cJSON *wind_direction =
        cJSON_GetObjectItemCaseSensitive(period, "windDirection");
    const cJSON *pop = path2(period, "probabilityOfPrecipitation", "value");
    if (!cJSON_IsNumber(temperature) || !cJSON_IsString(start))
      continue;
    hour->temperature_f = temperature->valueint;
    hour->precipitation_percent = cJSON_IsNumber(pop) ? pop->valueint : 0;
    strlcpy(hour->time, start->valuestring, sizeof(hour->time));
    if (cJSON_IsString(condition))
      strlcpy(hour->condition, condition->valuestring, sizeof(hour->condition));
    snprintf(hour->wind, sizeof(hour->wind), "%s %s",
             cJSON_IsString(wind_direction) ? wind_direction->valuestring
                                            : "--",
             cJSON_IsString(wind_speed) ? wind_speed->valuestring : "--");
    out->hourly_count++;
  }
  /* Some NWS observation stations omit wind while the gridded hourly
   * forecast still explicitly reports calm or a current speed. */
  if (!isfinite(out->wind_speed_mph) && out->hourly_count > 0) {
    const char *wind = out->hourly[0].wind;
    const char *space = strchr(wind, ' ');
    if (space && (strstr(space, "Calm") || strstr(space, "calm"))) {
      out->wind_speed_mph = 0.0f;
      strlcpy(out->wind_direction, "CALM", sizeof(out->wind_direction));
    } else if (space) {
      char *end = NULL;
      float speed = strtof(space + 1, &end);
      if (end != space + 1 && isfinite(speed)) {
        out->wind_speed_mph = speed;
        size_t direction_length = (size_t)(space - wind);
        if (direction_length >= sizeof(out->wind_direction))
          direction_length = sizeof(out->wind_direction) - 1;
        memcpy(out->wind_direction, wind, direction_length);
        out->wind_direction[direction_length] = '\0';
      }
    }
  }
}

static void parse_alerts(const cJSON *root, weather_snapshot_t *out)
{
    const cJSON *features = cJSON_GetObjectItemCaseSensitive(root, "features");
    out->alert_status_valid=cJSON_IsArray(features);
    int count = cJSON_IsArray(features) ? cJSON_GetArraySize(features) : 0;
    out->alert_count = count > UINT8_MAX ? UINT8_MAX : (uint8_t)count;
    const cJSON *first = cJSON_GetArrayItem(features, 0);
    const cJSON *event = path2(first, "properties", "event");
    if (cJSON_IsString(event)) strlcpy(out->alert, event->valuestring, sizeof(out->alert));
    const cJSON *description = path2(first, "properties", "description");
    const cJSON *instruction = path2(first, "properties", "instruction");
    const cJSON *severity = path2(first, "properties", "severity");
    const cJSON *urgency = path2(first, "properties", "urgency");
    const cJSON *expires = path2(first, "properties", "expires");
    if (cJSON_IsString(description))
        strlcpy(out->alert_description, description->valuestring, sizeof(out->alert_description));
    if (cJSON_IsString(instruction))
        strlcpy(out->alert_instruction, instruction->valuestring, sizeof(out->alert_instruction));
    if (cJSON_IsString(severity))
        strlcpy(out->alert_severity, severity->valuestring, sizeof(out->alert_severity));
    if (cJSON_IsString(urgency))
        strlcpy(out->alert_urgency, urgency->valuestring, sizeof(out->alert_urgency));
    if (cJSON_IsString(expires))
        strlcpy(out->alert_expires, expires->valuestring, sizeof(out->alert_expires));
}

static void parse_air_quality(const cJSON *root, weather_snapshot_t *out)
{
    const cJSON *current = cJSON_GetObjectItemCaseSensitive(root, "current");
    const cJSON *aqi = cJSON_GetObjectItemCaseSensitive(current, "us_aqi");
    const cJSON *pm25 = cJSON_GetObjectItemCaseSensitive(current, "pm2_5");
    const cJSON *pm10 = cJSON_GetObjectItemCaseSensitive(current, "pm10");
    const cJSON *uv = cJSON_GetObjectItemCaseSensitive(current, "uv_index");
    if (cJSON_IsNumber(aqi)) {
        out->us_aqi = (int16_t)lround(aqi->valuedouble);
        out->air_quality_valid = true;
    }
    out->pm2_5 = cJSON_IsNumber(pm25) ? (float)pm25->valuedouble : NAN;
    out->pm10 = cJSON_IsNumber(pm10) ? (float)pm10->valuedouble : NAN;
    out->uv_index = cJSON_IsNumber(uv) ? (float)uv->valuedouble : NAN;
}

static esp_err_t fetch_weather(weather_snapshot_t *out, double latitude, double longitude)
{
    /* Partial updates inherit the best RAM result, not an older NVS copy.
     * The initial cache has already been restored by service initialization. */
    xSemaphoreTake(lock, portMAX_DELAY);
    bool have_cached = latest.snapshot.schema_version != 0 &&
        same_location(latitude, longitude, latest.snapshot.latitude, latest.snapshot.longitude);
    if (have_cached) *out = latest.snapshot;
    else memset(out, 0, sizeof(*out));
    xSemaphoreGive(lock);
    out->schema_version = 4;
    out->alert_status_valid=false;
    out->latitude = latitude; out->longitude = longitude;
    if (!have_cached) {
        out->temperature_f = out->humidity_percent = out->dew_point_f = NAN;
        out->wind_speed_mph = out->wind_gust_mph = out->pressure_in_hg = NAN;
        out->pm2_5 = out->pm10 = out->uv_index = NAN;
    }
    char url[256], stations[256] = {0}, forecast[256] = {0}, hourly[256] = {0};
    cJSON *json = NULL;
    snprintf(url, sizeof(url), "https://api.weather.gov/points/%.4f,%.4f",
             latitude, longitude);
    esp_err_t result = get_json(url, &json);
    if (result != ESP_OK) return result;
    const cJSON *value = path2(json, "properties", "observationStations");
    if (cJSON_IsString(value)) strlcpy(stations, value->valuestring, sizeof(stations));
    value = path2(json, "properties", "forecast");
    if (cJSON_IsString(value)) strlcpy(forecast, value->valuestring, sizeof(forecast));
    value = path2(json, "properties", "forecastHourly");
    if (cJSON_IsString(value)) strlcpy(hourly, value->valuestring, sizeof(hourly));
    cJSON_Delete(json); json = NULL;
    if (!stations[0] || !forecast[0] || !hourly[0]) return ESP_ERR_INVALID_RESPONSE;

    result = get_json(stations, &json);
    if (result != ESP_OK) return result;
    const cJSON *features = cJSON_GetObjectItemCaseSensitive(json, "features");
    const cJSON *station_url = cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(features, 0), "id");
    if (!cJSON_IsString(station_url)) { cJSON_Delete(json); return ESP_ERR_INVALID_RESPONSE; }
    strlcpy(url, station_url->valuestring, sizeof(url));
    const char *slash = strrchr(url, '/');
    if (slash) strlcpy(out->station_id, slash + 1, sizeof(out->station_id));
    strlcat(url, "/observations/latest", sizeof(url));
    cJSON_Delete(json); json = NULL;

    result = get_json(url, &json);
    if (result != ESP_OK) return result;
    parse_observation(json, out); cJSON_Delete(json); json = NULL;
    result = get_json(forecast, &json);
    if (result == ESP_OK) { parse_forecast(json, out); cJSON_Delete(json); json = NULL; }
    else ESP_LOGW(TAG, "Keeping prior forecast after NWS forecast request failed: %s",
                  esp_err_to_name(result));
    result = get_json(hourly, &json);
    if (result == ESP_OK) { out->hourly_count = 0; parse_hourly(json, out); cJSON_Delete(json); json = NULL; }
    else ESP_LOGW(TAG, "Keeping prior hourly data after NWS hourly request failed: %s",
                  esp_err_to_name(result));
    snprintf(url, sizeof(url), "https://api.weather.gov/alerts/active?point=%.4f,%.4f",
             latitude, longitude);
    result = get_json(url, &json);
    if (result == ESP_OK) { parse_alerts(json, out); cJSON_Delete(json); }
    else { out->alert_status_valid=false; out->alert_count = 0; out->alert[0] = '\0'; }
    snprintf(url, sizeof(url),
             "https://air-quality-api.open-meteo.com/v1/air-quality?latitude=%.4f&longitude=%.4f&current=us_aqi,pm2_5,pm10,uv_index",
             latitude, longitude);
    json = NULL;
    result = get_json(url, &json);
    if (result == ESP_OK) { parse_air_quality(json, out); cJSON_Delete(json); }
    else ESP_LOGW(TAG, "Air quality update failed: %s", esp_err_to_name(result));
    out->fetched_at_utc = time(NULL);
    return ESP_OK;
}

static void weather_task(void *argument)
{
    (void)argument;
    unsigned failures = 0;
    while (true) {
        publish(WEATHER_LOADING, ESP_OK, NULL);
        weather_snapshot_t snapshot;
        if (!network_gate_acquire_named("WEATHER", portMAX_DELAY)) continue;
        xSemaphoreTake(lock, portMAX_DELAY);
        double latitude = request_latitude, longitude = request_longitude;
        uint32_t revision = location_revision;
        xSemaphoreGive(lock);
        esp_err_t result = fetch_weather(&snapshot, latitude, longitude);
        network_gate_release();
        xSemaphoreTake(lock, portMAX_DELAY);
        if (revision != location_revision) {
            xSemaphoreGive(lock);
            ESP_LOGI(TAG, "Discarded weather response for an earlier location");
            continue;
        }
        latest.last_error = result;
        if (result == ESP_OK) {
            failures = 0;
            // Serialize cache commit with coordinate changes, keeping the
            // location identity and snapshot together through NVS writes.
            cache_save(&snapshot);
            latest.snapshot = snapshot;
            latest.status = WEATHER_CURRENT;
        } else {
            failures++;
            latest.status = latest.snapshot.schema_version ? WEATHER_CACHED : WEATHER_ERROR;
        }
        xSemaphoreGive(lock);
        if (result == ESP_OK)
            ESP_LOGI(TAG, "Weather updated from NWS station %s", snapshot.station_id);
        else
            ESP_LOGW(TAG, "NWS update failed: %s", esp_err_to_name(result));
        unsigned seconds = result == ESP_OK ? REFRESH_SECONDS : failures < 6 ? (1U << failures) : 60U;
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(seconds * 1000U));
    }
}

esp_err_t weather_service_init(void)
{
    if (lock) return ESP_OK;
    lock = xSemaphoreCreateMutex();
    if (!lock) return ESP_ERR_NO_MEM;
    memset(&latest, 0, sizeof(latest));
    latest.status = WEATHER_DISABLED;
    weather_snapshot_t cached;
    if (cache_load(&cached)) publish(WEATHER_CACHED, ESP_OK, &cached);
    return ESP_OK;
}

esp_err_t weather_service_start(double latitude, double longitude)
{
    if (!lock || running || !isfinite(latitude) || !isfinite(longitude) || latitude < 10.0 || latitude > 75.0 ||
        longitude < -180.0 || longitude > 180.0) return ESP_ERR_INVALID_ARG;
    weather_service_set_location(latitude, longitude);
    /* This task reads and commits its NVS cache. Its stack must remain in
     * internal RAM because NVS temporarily disables the flash cache. */
    if (xTaskCreate(weather_task, "weather", 16384, NULL, 4,
            &weather_task_handle) != pdPASS)
        return ESP_ERR_NO_MEM;
    running = true;
    return ESP_OK;
}

esp_err_t weather_service_set_location(double latitude, double longitude)
{
    if (!lock || !isfinite(latitude) || !isfinite(longitude) || latitude < 10.0 || latitude > 75.0 ||
        longitude < -180.0 || longitude > 180.0) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (!same_location(request_latitude, request_longitude, latitude, longitude))
        location_revision++;
    request_latitude = latitude;
    request_longitude = longitude;
    if (latest.snapshot.schema_version &&
        !same_location(latest.snapshot.latitude, latest.snapshot.longitude, latitude, longitude)) {
        memset(&latest, 0, sizeof(latest));
        latest.status = WEATHER_LOADING;
    }
    xSemaphoreGive(lock);
    if (weather_task_handle) xTaskNotifyGive(weather_task_handle);
    return ESP_OK;
}

static esp_err_t lookup_zip_unlocked(const char *postal_code, char *location_name,
                                     size_t location_name_size, double *latitude,
                                     double *longitude)
{
    if (!postal_code || strlen(postal_code) != 5 || !location_name ||
        !location_name_size || !latitude || !longitude) return ESP_ERR_INVALID_ARG;
    for (size_t i = 0; i < 5; ++i)
        if (postal_code[i] < '0' || postal_code[i] > '9') return ESP_ERR_INVALID_ARG;
    if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) < 48U * 1024U ||
        heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) < 8U * 1024U)
        return ESP_ERR_NO_MEM;
    char url[96];
    snprintf(url, sizeof(url), "https://api.zippopotam.us/us/%s", postal_code);
    cJSON *json = NULL;
    esp_err_t result = get_json(url, &json);
    /* Some ESP certificate bundles cannot validate the service's frequently
     * rotated Cloudflare chain. This API documents HTTP as well as HTTPS and
     * the request contains only a public ZIP code, so retry transport-only. */
    if (result != ESP_OK) {
        ESP_LOGW(TAG, "HTTPS ZIP lookup failed; retrying documented HTTP endpoint");
        snprintf(url, sizeof(url), "http://api.zippopotam.us/us/%s", postal_code);
        result = get_json(url, &json);
    }
    if (result != ESP_OK) {
        ESP_LOGW(TAG, "ZIP lookup failed for %s: %s", postal_code, esp_err_to_name(result));
        return result;
    }
    const cJSON *places = cJSON_GetObjectItemCaseSensitive(json, "places");
    const cJSON *place = cJSON_GetArrayItem(places, 0);
    const cJSON *city = cJSON_GetObjectItemCaseSensitive(place, "place name");
    const cJSON *state = cJSON_GetObjectItemCaseSensitive(place, "state abbreviation");
    const cJSON *lat = cJSON_GetObjectItemCaseSensitive(place, "latitude");
    const cJSON *lon = cJSON_GetObjectItemCaseSensitive(place, "longitude");
    if (!cJSON_IsString(city) || !cJSON_IsString(state) ||
        !cJSON_IsString(lat) || !cJSON_IsString(lon)) {
        ESP_LOGW(TAG, "ZIP response for %s did not contain expected place fields", postal_code);
        cJSON_Delete(json);
        return ESP_ERR_INVALID_RESPONSE;
    }
    snprintf(location_name, location_name_size, "%s, %s", city->valuestring, state->valuestring);
    char *lat_end, *lon_end;
    *latitude = strtod(lat->valuestring, &lat_end);
    *longitude = strtod(lon->valuestring, &lon_end);
    if (lat_end == lat->valuestring || *lat_end || lon_end == lon->valuestring || *lon_end ||
        !isfinite(*latitude) || !isfinite(*longitude) || *latitude < 10 || *latitude > 75 ||
        *longitude < -180 || *longitude > 180) { cJSON_Delete(json); return ESP_ERR_INVALID_RESPONSE; }
    ESP_LOGI(TAG, "ZIP %s resolved to %s (%.4f, %.4f)", postal_code,
             location_name, *latitude, *longitude);
    cJSON_Delete(json);
    return ESP_OK;
}

bool weather_service_copy_latest(weather_result_t *result)
{
    if (!lock || !result) return false;
    if (xSemaphoreTake(lock, 0) != pdTRUE) return false;
    *result = latest; xSemaphoreGive(lock);
    return true;
}

esp_err_t weather_service_lookup_zip(const char *zip, char *name, size_t size,
                                     double *latitude, double *longitude) {
    if (!zip || strlen(zip) != 5 || strspn(zip,"0123456789") != 5 ||
        !name || !size || !latitude || !longitude) return ESP_ERR_INVALID_ARG;
    if (!network_gate_acquire_named("ZIP LOOKUP", pdMS_TO_TICKS(30000))) return ESP_ERR_TIMEOUT;
    esp_err_t result = lookup_zip_unlocked(zip, name, size, latitude, longitude);
    network_gate_release();
    return result;
}
