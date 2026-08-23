/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#include "apps.h"

#include <M5Unified.h>
#include <Preferences.h>
#include <WiFi.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>
#include <esp_log.h>
#include <hal.h>

namespace {

static constexpr const char* CALENDAR_TAG = "Calendar";

static constexpr std::uint32_t WIFI_CONNECT_TIMEOUT_MS = 12000;
static constexpr int CALENDAR_ROTATION = 3;
static constexpr int CLOCK_TIME_X = 261;
static constexpr int CLOCK_TIME_Y = 548;
static constexpr int CLOCK_TIME_W = 127;
static constexpr int CLOCK_TIME_H = 68;

// Same public IP-geolocation endpoint used by Stopwatch's Typhoon app.
// It returns only the fields needed to turn an IP into an Open-Meteo query.
static constexpr const char* IP_LOCATION_URL = "http://ip-api.com/json/?fields=status,lat,lon,city";
static constexpr const char* QUOTE_URL = "https://v1.hitokoto.cn/?c=i&c=k";

struct DailyQuote {
    const char* text;
    const char* from;
};

static constexpr std::array<DailyQuote, 7> FALLBACK_QUOTES = {{
    {"天行健，君子以自强不息。", "《周易》"},
    {"路漫漫其修远兮，吾将上下而求索。", "屈原"},
    {"长风破浪会有时，直挂云帆济沧海。", "李白"},
    {"海内存知己，天涯若比邻。", "王勃"},
    {"不积跬步，无以至千里。", "荀子"},
    {"行到水穷处，坐看云起时。", "王维"},
    {"且将新火试新茶，诗酒趁年华。", "苏轼"},
}};

static int dateKey(const m5::rtc_date_t& date)
{
    return date.year * 10000 + date.month * 100 + date.date;
}

static int weekday(int year, int month, int day)
{
    static constexpr int OFFSETS[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    year -= month < 3;
    return (year + year / 4 - year / 100 + year / 400 + OFFSETS[month - 1] + day) % 7;
}

static int dayOfYear(int year, int month, int day)
{
    static constexpr int DAYS_BEFORE_MONTH[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
    const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    return DAYS_BEFORE_MONTH[month - 1] + day + (leap && month > 2 ? 1 : 0);
}

static const char* weatherDescription(int code)
{
    if (code == 0) return "CLEAR";
    if (code <= 2) return "PARTLY CLOUDY";
    if (code == 3) return "OVERCAST";
    if (code <= 48) return "FOG";
    if (code <= 57) return "DRIZZLE";
    if (code <= 67) return "RAIN";
    if (code <= 77) return "SNOW";
    if (code <= 82) return "SHOWERS";
    if (code <= 86) return "SNOW SHOWERS";
    return "THUNDERSTORM";
}

static bool jsonNumber(const String& json, const char* key, float& value, int from = 0)
{
    const String marker = String("\"") + key + "\":";
    const int start = json.indexOf(marker, from);
    if (start < 0) return false;
    value = json.substring(start + marker.length()).toFloat();
    return true;
}

static std::string jsonString(const String& json, const char* key)
{
    const String marker = String("\"") + key + "\":\"";
    const int start = json.indexOf(marker);
    if (start < 0) return {};
    const int from = start + marker.length();
    const int end = json.indexOf('"', from);
    if (end < 0) return {};
    String value = json.substring(from, end);
    value.replace("\\n", " ");
    value.replace("\\\"", "\"");
    return value.c_str();
}

struct HttpBuffer {
    char data[2048] = {};
    std::size_t size = 0;
};

static esp_err_t onHttpData(esp_http_client_event_t* event)
{
    auto* buffer = static_cast<HttpBuffer*>(event->user_data);
    if (!buffer || event->event_id != HTTP_EVENT_ON_DATA || event->data_len <= 0) return ESP_OK;
    const std::size_t available = sizeof(buffer->data) - buffer->size - 1;
    if (static_cast<std::size_t>(event->data_len) > available) return ESP_ERR_NO_MEM;
    std::memcpy(buffer->data + buffer->size, event->data, event->data_len);
    buffer->size += event->data_len;
    buffer->data[buffer->size] = 0;
    return ESP_OK;
}

static bool httpGet(const char* url, String& body)
{
    auto* buffer = static_cast<HttpBuffer*>(std::calloc(1, sizeof(HttpBuffer)));
    if (!buffer) return false;
    esp_http_client_config_t config = {};
    config.url = url;
    config.timeout_ms = 8000;
    config.event_handler = onHttpData;
    config.user_data = buffer;
    config.buffer_size = 1024;
    // Used for HTTPS endpoints; the certificate bundle is ignored for plain HTTP.
    config.crt_bundle_attach = esp_crt_bundle_attach;
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) {
        std::free(buffer);
        return false;
    }
    esp_http_client_set_header(client, "Accept", "application/json");
    esp_http_client_set_header(client, "User-Agent", "PaperMono-Calendar/1.0");
    const esp_err_t result = esp_http_client_perform(client);
    const int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    const bool ok = result == ESP_OK && status == 200 && buffer->size > 0;
    if (ok) body = buffer->data;
    std::free(buffer);
    return ok;
}

static void drawWrappedText(M5GFX& display, const std::string& text, int x, int y, int max_width, int line_height,
                            int max_lines)
{
    std::string line;
    int line_index = 0;
    for (std::size_t offset = 0; offset < text.size() && line_index < max_lines;) {
        const unsigned char first = static_cast<unsigned char>(text[offset]);
        const std::size_t char_len = first < 0x80 ? 1 : (first < 0xE0 ? 2 : (first < 0xF0 ? 3 : 4));
        const std::string next = text.substr(offset, char_len);
        if (!line.empty() && display.textWidth((line + next).c_str()) > max_width) {
            display.drawString(line.c_str(), x, y + line_index * line_height);
            line.clear();
            ++line_index;
        }
        line += next;
        offset += char_len;
    }
    if (!line.empty() && line_index < max_lines) {
        display.drawString(line.c_str(), x, y + line_index * line_height);
    }
}

} // namespace

void AppCalendar::onCreate()
{
    setAppInfo().name = "AppCalendar";
    loadCachedData();
    loadNetworkCredentials();
    open();
}

void AppCalendar::loadCachedData()
{
    Preferences prefs;
    if (!prefs.begin("calendar", true)) return;
    _date_key = prefs.getInt("date", 0);
    _quote = prefs.getString("quote", "").c_str();
    _quote_from = prefs.getString("from", "").c_str();
    _weather = prefs.getString("weather", "").c_str();
    _location_city = prefs.getString("city", "").c_str();
    _latitude = prefs.getFloat("lat", 0.0f);
    _longitude = prefs.getFloat("lon", 0.0f);
    prefs.end();
}

void AppCalendar::saveCachedData() const
{
    Preferences prefs;
    if (!prefs.begin("calendar", false)) return;
    prefs.putInt("date", _date_key);
    prefs.putString("quote", _quote.c_str());
    prefs.putString("from", _quote_from.c_str());
    prefs.putString("weather", _weather.c_str());
    prefs.putString("city", _location_city.c_str());
    prefs.putFloat("lat", _latitude);
    prefs.putFloat("lon", _longitude);
    prefs.end();
}

void AppCalendar::loadNetworkCredentials()
{
    Preferences prefs;
    if (!prefs.begin("clock_ntp", true)) return;
    _wifi_ssid = prefs.getString("ssid", "").c_str();
    _wifi_password = prefs.getString("pass", "").c_str();
    prefs.end();
}

void AppCalendar::onRunning()
{
    if (!_landscape) {
        if (!GetHAL().isUiModalActive() &&
            GetHAL().wasTouchClickedArea(CLOCK_TIME_X, CLOCK_TIME_Y, CLOCK_TIME_W, CLOCK_TIME_H)) {
            enterLandscape();
        }
        return;
    }

    // Do not treat the time-button tap that opened this page as an immediate
    // dismissal. Wait until that touch is physically released first.
    if (_wait_for_open_touch_release) {
        if (!GetHAL().isTouchPressed()) {
            _wait_for_open_touch_release = false;
            ESP_LOGI(CALENDAR_TAG, "open touch released; calendar dismissal is now armed");
        }
        return;
    }

    // The day page is intentionally a read-only glance view. Any later tap
    // returns to the portrait dashboard, so no pose detection is needed.
    if (GetHAL().wasTouchClickedArea(0, 0, GetHAL().display.width(), GetHAL().display.height())) {
        const auto point = M5.Touch.getTouchPointRaw();
        ESP_LOGI(CALENDAR_TAG, "dismiss tap: x=%d y=%d", point.x, point.y);
        leaveLandscape();
        return;
    }

    const auto date_time = GetHAL().rtc.getDateTime();
    const int today = dateKey(date_time.date);
    if (today != _date_key) {
        const auto& fallback = FALLBACK_QUOTES[dayOfYear(date_time.date.year, date_time.date.month, date_time.date.date) % FALLBACK_QUOTES.size()];
        _date_key = today;
        _quote = fallback.text;
        _quote_from = fallback.from;
        _weather = "WEATHER UPDATING...";
        _online_loaded = false;
        _has_drawn = false;
    }

    if (!_online_loaded && !_connecting) beginOnlineRefresh();
    if (_connecting) pollOnlineRefresh();

    if (!_has_drawn || GetHAL().isFullRedrawRequested()) drawCalendar(!_has_drawn);
}

void AppCalendar::enterLandscape()
{
    if (GetHAL().isUiModalActive()) return;
    GetHAL().display.waitDisplay();
    GetHAL().display.setRotation(CALENDAR_ROTATION);
    GetHAL().setUiModalActive(true);
    _landscape = true;
    _wait_for_open_touch_release = true;
    _has_drawn = false;
    ESP_LOGI(CALENDAR_TAG, "opened from time tap; waiting for release");
}

void AppCalendar::leaveLandscape()
{
    if (!_landscape) return;
    WiFi.disconnect(false, false);
    _connecting = false;
    _wait_for_open_touch_release = false;
    ESP_LOGI(CALENDAR_TAG, "returning to portrait dashboard");
    GetHAL().display.waitDisplay();
    GetHAL().display.setRotation(0);
    GetHAL().setUiModalActive(false);
    _landscape = false;
    _has_drawn = false;
    GetHAL().drawBackground(m5gfx::epd_mode_t::epd_quality, false);
    GetHAL().requestFullRedraw(m5gfx::epd_mode_t::epd_quality);
}

void AppCalendar::beginOnlineRefresh()
{
    _online_loaded = true;
    loadNetworkCredentials();
    if (_wifi_ssid.empty()) return;
    WiFi.mode(WIFI_STA);
    WiFi.begin(_wifi_ssid.c_str(), _wifi_password.empty() ? nullptr : _wifi_password.c_str());
    _connect_started_ms = GetHAL().millis();
    _connecting = true;
    _weather = "LOCATING...";
    _has_drawn = false;
}

void AppCalendar::pollOnlineRefresh()
{
    if (WiFi.status() != WL_CONNECTED) {
        if (GetHAL().millis() - _connect_started_ms > WIFI_CONNECT_TIMEOUT_MS) {
            _connecting = false;
            _weather = "WEATHER OFFLINE";
            _has_drawn = false;
        }
        return;
    }
    const bool location_ok = fetchIpLocation();
    const bool weather_ok = location_ok && fetchWeather();
    const bool quote_ok = fetchQuote();
    _connecting = false;
    if (!location_ok) _weather = "LOCATION UNAVAILABLE";
    else if (!weather_ok) _weather = "WEATHER UNAVAILABLE";
    if (location_ok || weather_ok || quote_ok) saveCachedData();
    _has_drawn = false;
}

bool AppCalendar::fetchWeather()
{
    const String url = String("http://api.open-meteo.com/v1/forecast?latitude=") + String(_latitude, 4) +
                       "&longitude=" + String(_longitude, 4) +
                       "&current=temperature_2m,weather_code&timezone=auto";
    String body;
    if (!httpGet(url.c_str(), body)) return false;
    float temperature = 0;
    float weather_code = 0;
    // Open-Meteo returns a similarly-named "current_units" object before
    // "current". Parse only after the current-weather object starts, so unit
    // strings such as "°C" cannot be interpreted as a value of zero.
    const int current_start = body.indexOf("\"current\":{");
    if (body.isEmpty() || current_start < 0 || !jsonNumber(body, "temperature_2m", temperature, current_start) ||
        !jsonNumber(body, "weather_code", weather_code, current_start)) {
        return false;
    }
    char text[72] = {};
    std::snprintf(text, sizeof(text), "%s  %.0f C  %s", _location_city.empty() ? "IP LOCATION" : _location_city.c_str(),
                  static_cast<double>(temperature), weatherDescription(static_cast<int>(weather_code)));
    _weather = text;
    return true;
}

bool AppCalendar::fetchIpLocation()
{
    String body;
    if (!httpGet(IP_LOCATION_URL, body)) return false;
    if (body.isEmpty() || jsonString(body, "status") != "success") return false;
    float latitude = 0;
    float longitude = 0;
    if (!jsonNumber(body, "lat", latitude) || !jsonNumber(body, "lon", longitude)) return false;
    if (latitude == 0.0f && longitude == 0.0f) return false;
    _latitude = latitude;
    _longitude = longitude;
    _location_city = jsonString(body, "city");
    // Preserve the last successful IP location even if a later weather or
    // quote request times out. It can be displayed offline and refreshed on
    // the next calendar opening.
    saveCachedData();
    return true;
}

bool AppCalendar::fetchQuote()
{
    String body;
    if (!httpGet(QUOTE_URL, body)) return false;
    const std::string quote = jsonString(body, "hitokoto");
    if (quote.empty()) return false;
    _quote = quote;
    _quote_from = jsonString(body, "from");
    if (_quote_from.empty()) _quote_from = "一言";
    return true;
}

void AppCalendar::drawCalendar(bool quality_refresh)
{
    const auto date_time = GetHAL().rtc.getDateTime();
    const auto& date = date_time.date;
    const int width = GetHAL().display.width();
    const int height = GetHAL().display.height();
    static constexpr const char* WEEKDAYS[] = {"SUNDAY", "MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY"};
    char date_text[32] = {};
    char ordinal_text[32] = {};
    std::snprintf(date_text, sizeof(date_text), "%04d.%02d", date.year, date.month);
    std::snprintf(ordinal_text, sizeof(ordinal_text), "DAY %03d", dayOfYear(date.year, date.month, date.date));

    auto& display = GetHAL().display;
    display.setEpdMode(quality_refresh ? m5gfx::epd_mode_t::epd_quality : m5gfx::epd_mode_t::epd_fast);
    display.fillScreen(TFT_WHITE);
    display.setTextColor(TFT_BLACK, TFT_WHITE);
    display.drawFastHLine(34, 88, width - 68, TFT_BLACK);
    display.drawFastVLine(286, 32, height - 64, TFT_BLACK);

    display.setTextDatum(top_left);
    display.setFont(&fonts::FreeSansBold12pt7b);
    display.drawString("PAPERMONO", 36, 34);
    display.setTextDatum(top_right);
    display.setFont(&fonts::FreeSansBold9pt7b);
    display.drawString(_weather.empty() ? "WEATHER OFFLINE" : _weather.c_str(), width - 36, 39);

    display.setTextDatum(top_left);
    display.setFont(&fonts::FreeSansBold18pt7b);
    display.drawString(date_text, 36, 120);
    display.setFont(&fonts::Font7);
    char day_text[8] = {};
    std::snprintf(day_text, sizeof(day_text), "%02d", date.date);
    display.drawString(day_text, 35, 170);
    display.setFont(&fonts::FreeSansBold12pt7b);
    display.drawString(WEEKDAYS[weekday(date.year, date.month, date.date)], 38, 326);
    display.setFont(&fonts::FreeSansBold9pt7b);
    display.drawString(ordinal_text, 38, 358);

    display.setTextDatum(top_left);
    display.setFont(&fonts::FreeSansBold12pt7b);
    display.drawString("DAILY NOTE", 324, 120);
    display.setFont(&fonts::efontCN_24_b);
    drawWrappedText(display, _quote.empty() ? FALLBACK_QUOTES[0].text : _quote, 324, 165, width - 370, 40, 4);
    display.setFont(&fonts::efontCN_24_b);
    display.setTextDatum(bottom_right);
    const std::string source = "— " + (_quote_from.empty() ? std::string("一言") : _quote_from);
    display.drawString(source.c_str(), width - 38, height - 46);
    display.setFont(&fonts::FreeSansBold9pt7b);
    display.setTextDatum(bottom_left);
    display.drawString("TAP ANYWHERE TO EXIT", 36, height - 42);

    GetHAL().flushDisplay();
    display.waitDisplay();
    _has_drawn = true;
}
