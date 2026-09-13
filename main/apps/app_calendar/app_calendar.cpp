/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#include "apps.h"

#include <LGFX_Fonts.hpp>
#include <M5Unified.h>
#include <Preferences.h>
#include <WiFi.h>
#include <algorithm>
#include <array>
#include <assets.h>
#include <calendar_fonts.h>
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
static constexpr std::uint32_t ONLINE_RETRY_DELAY_MS = 2000;
static constexpr std::uint8_t MAX_ONLINE_ATTEMPTS = 3;
static constexpr std::uint32_t WEATHER_REFRESH_INTERVAL_MINUTES = 30;
static constexpr int CALENDAR_LANDSCAPE_ROTATION = 3;
static constexpr int CALENDAR_PORTRAIT_ROTATION = 0;
static constexpr std::uint32_t ORIENTATION_SAMPLE_INTERVAL_MS = 120;
static constexpr std::uint32_t ORIENTATION_SETTLE_MS = 650;
static constexpr float ORIENTATION_MIN_GRAVITY_G = 0.55f;
static constexpr float ORIENTATION_AXIS_MARGIN_G = 0.18f;
static constexpr int CLOCK_TIME_X = 261;
static constexpr int CLOCK_TIME_Y = 548;
static constexpr int CLOCK_TIME_W = 127;
static constexpr int CLOCK_TIME_H = 68;
// The header uses Montserrat at 72% scale. Keep the local refresh rectangle
// large enough for its full ascender/descender range, without touching the
// divider or the main calendar content.
static constexpr int CALENDAR_DIVIDER_X = 220;
static constexpr int CALENDAR_OUTER_X = 36;
static constexpr int CALENDAR_HEADER_DIVIDER_Y = 88;
static constexpr int CALENDAR_DIVIDER_DOT_SIZE = 2;
static constexpr int CALENDAR_DIVIDER_DOT_PITCH = 8;
static constexpr int CONTENT_RIGHT_X    = 258;
static constexpr int CLOCK_STRIP_X = CONTENT_RIGHT_X;
static constexpr int CLOCK_STRIP_Y = 20;
static constexpr int CLOCK_STRIP_W = 86;
static constexpr int CLOCK_STRIP_H = 52;
// Give the e-paper waveform a small white border around glyphs. It clears
// residual charge that otherwise shows up as a gray halo near changing digits.
static constexpr int CLOCK_REFRESH_X = CLOCK_STRIP_X - 5;
static constexpr int CLOCK_REFRESH_Y = CLOCK_STRIP_Y - 4;
static constexpr int CLOCK_REFRESH_W = CLOCK_STRIP_W + 10;
static constexpr int CLOCK_REFRESH_H = CLOCK_STRIP_H + 8;
static constexpr int WEATHER_STRIP_X = CLOCK_STRIP_X + CLOCK_STRIP_W + 14;
static constexpr int WEATHER_STRIP_Y = 20;
static constexpr int WEATHER_STRIP_H = 52;
static constexpr float HEADER_TEXT_SIZE = 0.72f;
static constexpr float CLOCK_TEXT_SIZE  = 1.0f;
// The daily-note label starts 20px below the header divider.
static constexpr int SECTION_HEADER_BOTTOM_Y = 132;
static constexpr int DATE_COLUMN_X = 36;
static constexpr int DATE_COLUMN_RIGHT_X = CALENDAR_DIVIDER_X - 16;
static constexpr int DATE_YEAR_Y = 134;
static constexpr int DATE_VALUE_Y = 173;
static constexpr int DATE_WEEKDAY_Y = 244;
// Align the ring's left edge with the date column and put DAY to its right.
static constexpr int YEAR_RING_OUTER_R  = 28;
static constexpr int YEAR_RING_INNER_R  = 23;
static constexpr int YEAR_RING_X        = DATE_COLUMN_X + YEAR_RING_OUTER_R;
static constexpr int YEAR_RING_Y        = 405;
static constexpr float YEAR_VALUE_SIZE  = 0.72f;
static constexpr int DATE_ORDINAL_X = YEAR_RING_X + YEAR_RING_OUTER_R + 12;

static constexpr int PORTRAIT_HEADER_DIVIDER_Y = 112;
static constexpr int PORTRAIT_YEAR_Y = 150;
static constexpr int PORTRAIT_DATE_Y = 190;
static constexpr float PORTRAIT_DATE_TEXT_SIZE = 1.60f;
// The weekday and the right-aligned progress group share one vertical center.
static constexpr int PORTRAIT_WEEKDAY_PROGRESS_Y = 346;
static constexpr int PORTRAIT_RING_OUTER_R = 24;
static constexpr int PORTRAIT_RING_INNER_R = 20;
static constexpr int PORTRAIT_RING_LABEL_GAP = 12;
static constexpr float PORTRAIT_RING_VALUE_SIZE = 0.62f;
static constexpr int PORTRAIT_NOTE_DIVIDER_Y = 402;
static constexpr int PORTRAIT_NOTE_AREA_Y = 416;
static constexpr int PORTRAIT_NOTE_AREA_H = 364;
static constexpr int PORTRAIT_NOTE_HEADER_Y = 448;
static constexpr int PORTRAIT_WEATHER_X = CALENDAR_OUTER_X;
static constexpr int PORTRAIT_WEATHER_Y = 20;
static constexpr int PORTRAIT_WEATHER_W = 262;
static constexpr int PORTRAIT_WEATHER_H = 40;
static constexpr int PORTRAIT_WEATHER_TEXT_Y = 25;
static constexpr int PORTRAIT_CLOCK_Y = 61;
static constexpr int PORTRAIT_CLOCK_H = 40;
static constexpr int PORTRAIT_CLOCK_TEXT_Y = 66;

// Right-column editorial layout for the daily quote.
static constexpr int NOTE_AREA_X       = CONTENT_RIGHT_X;
static constexpr int NOTE_AREA_Y       = 108;
static constexpr int NOTE_AREA_H       = 340;
// Align the daily note with the date column's content, using the font's native
// 24px size to avoid scaling artifacts on the e-paper panel.
static constexpr int NOTE_TEXT_Y       = 158;
static constexpr int NOTE_LINE_HEIGHT  = 34;
static constexpr int NOTE_MAX_LINES    = 3;
static constexpr float NOTE_BODY_TEXT_SIZE = 1.0f;

// Reuse the PAPER MONO mark embedded in the dashboard background rather than
// approximating it with a different vector font. These are source-pixel
// bounds in the 480x800 dashboard asset, rendered into the calendar header.
static constexpr int HOME_LOGO_SRC_X = 202;
static constexpr int HOME_LOGO_SRC_Y = 672;
static constexpr int HOME_LOGO_X     = 36;
static constexpr int HOME_LOGO_Y     = 24;
static constexpr int HOME_LOGO_W     = 126;
static constexpr int HOME_LOGO_H     = 56;
static constexpr float HOME_LOGO_SCALE = 0.43f;
static constexpr std::uint32_t BUTTON1_EXIT_HOLD_MS = 1000;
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
static constexpr const char* WEEKDAYS[] = {
    "SUNDAY", "MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY",
};

static int dateKey(const m5::rtc_date_t& date)
{
    return date.year * 10000 + date.month * 100 + date.date;
}

static bool isLeapYear(int year)
{
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

static std::uint32_t calendarMinutes(int year, int month, int day, int hour, int minute)
{
    static constexpr int DAYS_BEFORE_MONTH[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
    std::uint32_t days = 0;
    for (int value = 2000; value < year; ++value) {
        days += isLeapYear(value) ? 366 : 365;
    }
    days += DAYS_BEFORE_MONTH[month - 1] + day - 1;
    if (month > 2 && isLeapYear(year)) ++days;
    return days * 24 * 60 + static_cast<std::uint32_t>(hour) * 60 + minute;
}

static std::uint32_t currentCalendarMinutes()
{
    const auto date_time = GetHAL().rtc.getDateTime();
    return calendarMinutes(date_time.date.year, date_time.date.month, date_time.date.date, date_time.time.hours,
                           date_time.time.minutes);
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

static int daysInYear(int year)
{
    return isLeapYear(year) ? 366 : 365;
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
    if (ok) {
        body = buffer->data;
    } else {
        ESP_LOGW(CALENDAR_TAG, "HTTP GET failed: result=%s status=%d bytes=%u url=%s", esp_err_to_name(result), status,
                 static_cast<unsigned>(buffer->size), url);
    }
    std::free(buffer);
    return ok;
}

static int drawWrappedText(M5GFX& display, const std::string& text, int x, int y, int max_width, int line_height,
                           int max_lines, bool draw = true)
{
    std::string line;
    int line_index = 0;
    for (std::size_t offset = 0; offset < text.size() && line_index < max_lines;) {
        const unsigned char first = static_cast<unsigned char>(text[offset]);
        const std::size_t char_len = first < 0x80 ? 1 : (first < 0xE0 ? 2 : (first < 0xF0 ? 3 : 4));
        const std::string next = text.substr(offset, char_len);
        if (!line.empty() && display.textWidth((line + next).c_str()) > max_width) {
            if (draw) display.drawString(line.c_str(), x, y + line_index * line_height);
            line.clear();
            ++line_index;
        }
        line += next;
        offset += char_len;
    }
    if (!line.empty() && line_index < max_lines) {
        if (draw) display.drawString(line.c_str(), x, y + line_index * line_height);
    }
    return line_index + (!line.empty() && line_index < max_lines ? 1 : 0);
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
    _weather_updated_minutes = prefs.getULong("weather_at", 0);
    prefs.end();

    // Only weather strings with Montserrat's supported bullet separator are
    // current. Earlier cache variants either had the old " C " unit or an
    // unsupported middle dot, yet retained a valid 30-minute timestamp.
    if (_weather.find("\xE2\x80\xA2") == std::string::npos) {
        _weather_updated_minutes = 0;
    }
    _quote_needs_refresh = _quote.empty();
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
    prefs.putULong("weather_at", _weather_updated_minutes);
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

void AppCalendar::queueTimeBusEvent(const TimeBusEvent& event)
{
    if (!event) return;
    if (event.due(TimeBusPolicy::Every30Minutes)) _pending_tasks |= TaskWeather;
    if (event.due(TimeBusPolicy::Daily)) _pending_tasks |= TaskDailyContent;
    ESP_LOGI(CALENDAR_TAG, "time bus dispatch: 30m=%d 60m=%d daily=%d pending=0x%02x",
             event.due(TimeBusPolicy::Every30Minutes), event.due(TimeBusPolicy::Every60Minutes),
             event.due(TimeBusPolicy::Daily), _pending_tasks);
}

void AppCalendar::refreshDailyContent(const m5::rtc_datetime_t& date_time)
{
    const int ordinal = dayOfYear(date_time.date.year, date_time.date.month, date_time.date.date);
    const auto& fallback = FALLBACK_QUOTES[(ordinal - 1) % FALLBACK_QUOTES.size()];
    _date_key = dateKey(date_time.date);
    _quote = fallback.text;
    _quote_from = fallback.from;
    _quote_needs_refresh = true;
    _quote_dirty = false;
    _weather_updated_minutes = 0;
    _last_weather_attempt_ms = 0;
    _has_drawn = false;
    ESP_LOGI(CALENDAR_TAG, "daily task: %d, day %d/%d", _date_key, ordinal, daysInYear(date_time.date.year));
}

void AppCalendar::runScheduler(const m5::rtc_datetime_t& date_time)
{
    // Advance through immediate states in one frame; AwaitWeather yields until
    // Wi-Fi completes so display/touch servicing remains responsive.
    for (int transition = 0; transition < 3; ++transition) {
        switch (_scheduler_state) {
            case SchedulerState::Idle:
                if (_pending_tasks & TaskDailyContent) {
                    _scheduler_state = SchedulerState::RefreshDailyContent;
                } else if (_pending_tasks & TaskWeather) {
                    _scheduler_state = SchedulerState::StartWeather;
                } else {
                    return;
                }
                continue;

            case SchedulerState::RefreshDailyContent:
                refreshDailyContent(date_time);
                _pending_tasks &= static_cast<std::uint8_t>(~TaskDailyContent);
                _scheduler_state = SchedulerState::Idle;
                return;

            case SchedulerState::StartWeather:
                _pending_tasks &= static_cast<std::uint8_t>(~TaskWeather);
                beginOnlineRefresh();
                _scheduler_state = _connecting ? SchedulerState::AwaitWeather : SchedulerState::CommitWeather;
                if (_connecting) return;
                continue;

            case SchedulerState::AwaitWeather:
                pollOnlineRefresh();
                if (_connecting) return;
                _scheduler_state = SchedulerState::CommitWeather;
                continue;

            case SchedulerState::CommitWeather:
                if (_has_drawn && _quote_dirty) drawDailyNoteArea(true);
                if (_has_drawn && _weather_dirty) drawWeatherStrip();
                _quote_dirty = false;
                _scheduler_state = SchedulerState::Idle;
                return;

        }
    }
}

void AppCalendar::onRunning()
{
    if (!_page_open) {
        if (!GetHAL().isUiModalActive() &&
            GetHAL().wasTouchClickedArea(CLOCK_TIME_X, CLOCK_TIME_Y, CLOCK_TIME_W, CLOCK_TIME_H)) {
            enterCalendar();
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

    if (_view_mode == ViewMode::PhotoTransfer) {
        if (!M5.BtnA.isPressed()) {
            _button1_exit_handled = false;
        } else if (!_button1_exit_handled && M5.BtnA.pressedFor(BUTTON1_EXIT_HOLD_MS)) {
            _button1_exit_handled = true;
            ESP_LOGI(CALENDAR_TAG, "photo transfer: button 1 long press; returning home");
            leaveCalendar();
        }
        return;
    }

    updateOrientation();
    if (_wait_for_open_touch_release) return;

    const int logo_x = _orientation == Orientation::Portrait
                           ? GetHAL().display.width() - CALENDAR_OUTER_X - HOME_LOGO_W
                           : HOME_LOGO_X;
    if (GetHAL().wasTouchClickedArea(logo_x, HOME_LOGO_Y, HOME_LOGO_W, HOME_LOGO_H)) {
        enterPhotoTransfer();
        return;
    }

    // Any tap outside the logo returns to the dashboard in its native portrait orientation.
    if (GetHAL().wasTouchClickedArea(0, 0, GetHAL().display.width(), GetHAL().display.height())) {
        const auto point = M5.Touch.getTouchPointRaw();
        ESP_LOGI(CALENDAR_TAG, "dismiss tap: x=%d y=%d", point.x, point.y);
        leaveCalendar();
        return;
    }

    const auto date_time = GetHAL().rtc.getDateTime();
    queueTimeBusEvent(_time_bus.poll(date_time));
    if (dateKey(date_time.date) != _date_key) _pending_tasks |= TaskDailyContent;
    runScheduler(date_time);

    if (!_has_drawn || GetHAL().isFullRedrawRequested()) {
        drawCalendar(!_has_drawn);
    }
    if (_displayed_clock_minutes != currentCalendarMinutes()) drawClockStrip(true);
}

void AppCalendar::enterCalendar()
{
    if (GetHAL().isUiModalActive()) return;
    GetHAL().display.waitDisplay();
    _orientation = senseOrientation();
    if (_orientation == Orientation::Unknown) _orientation = Orientation::Landscape;
    GetHAL().display.setRotation(_orientation == Orientation::Portrait ? CALENDAR_PORTRAIT_ROTATION
                                                                       : CALENDAR_LANDSCAPE_ROTATION);
    GetHAL().setUiModalActive(true);
    _page_open = true;
    _orientation_candidate = Orientation::Unknown;
    _last_orientation_sample_ms = GetHAL().millis();
    _view_mode = ViewMode::Calendar;
    _wait_for_open_touch_release = true;
    _button1_exit_handled = false;
    _has_drawn = false;
    _weather_dirty = false;
    _quote_dirty = false;
    _pending_tasks = 0;
    _scheduler_state = SchedulerState::Idle;
    const auto date_time = GetHAL().rtc.getDateTime();
    _time_bus.reset();
    _time_bus.prime(date_time);
    if (dateKey(date_time.date) != _date_key) _pending_tasks |= TaskDailyContent;
    if (isWeatherRefreshDue()) _pending_tasks |= TaskWeather;
    ESP_LOGI(CALENDAR_TAG, "opened from time tap in %s; waiting for release",
             _orientation == Orientation::Portrait ? "portrait" : "landscape");
}

AppCalendar::Orientation AppCalendar::senseOrientation()
{
    auto& imu = GetHAL().imu;
    if (!imu.isEnabled()) return Orientation::Unknown;

    imu.update();
    const auto data = imu.getImuData();
    const float x = std::fabs(data.accel.x);
    const float y = std::fabs(data.accel.y);
    if (!std::isfinite(x) || !std::isfinite(y) || std::max(x, y) < ORIENTATION_MIN_GRAVITY_G ||
        std::fabs(x - y) < ORIENTATION_AXIS_MARGIN_G) {
        return Orientation::Unknown;
    }
    // PaperMono's IMU axes are rotated relative to the display's native axes:
    // the stronger X component corresponds to an upright portrait hold.
    return x > y ? Orientation::Portrait : Orientation::Landscape;
}

void AppCalendar::updateOrientation()
{
    const std::uint32_t now = GetHAL().millis();
    if (now - _last_orientation_sample_ms < ORIENTATION_SAMPLE_INTERVAL_MS) return;
    _last_orientation_sample_ms = now;

    const Orientation sensed = senseOrientation();
    if (sensed == Orientation::Unknown || sensed == _orientation) {
        _orientation_candidate = Orientation::Unknown;
        return;
    }
    if (sensed != _orientation_candidate) {
        _orientation_candidate = sensed;
        _orientation_candidate_since_ms = now;
        return;
    }
    if (now - _orientation_candidate_since_ms < ORIENTATION_SETTLE_MS) return;

    GetHAL().display.waitDisplay();
    GetHAL().display.setRotation(sensed == Orientation::Portrait ? CALENDAR_PORTRAIT_ROTATION
                                                                 : CALENDAR_LANDSCAPE_ROTATION);
    _orientation = sensed;
    _orientation_candidate = Orientation::Unknown;
    _wait_for_open_touch_release = GetHAL().isTouchPressed();
    _has_drawn = false;
    ESP_LOGI(CALENDAR_TAG, "IMU orientation: %s", sensed == Orientation::Portrait ? "portrait" : "landscape");
}

void AppCalendar::enterPhotoTransfer()
{
    if (!_page_open || _view_mode == ViewMode::PhotoTransfer) return;

    if (_orientation == Orientation::Portrait) {
        GetHAL().display.waitDisplay();
        GetHAL().display.setRotation(CALENDAR_LANDSCAPE_ROTATION);
    }
    _view_mode = ViewMode::PhotoTransfer;
    _has_drawn = false;
    _button1_exit_handled = false;
    ESP_LOGI(CALENDAR_TAG, "opened photo transfer from logo tap");
    drawPhotoTransfer(true);
}

void AppCalendar::leaveCalendar()
{
    if (!_page_open) return;
    WiFi.disconnect(false, false);
    _connecting = false;
    _online_attempt = 0;
    _online_retry_at_ms = 0;
    _wait_for_open_touch_release = false;
    _button1_exit_handled = false;
    ESP_LOGI(CALENDAR_TAG, "returning to portrait dashboard");
    GetHAL().display.waitDisplay();
    GetHAL().display.setRotation(0);
    GetHAL().setUiModalActive(false);
    _page_open = false;
    _orientation_candidate = Orientation::Unknown;
    _view_mode = ViewMode::Calendar;
    _has_drawn = false;
    _weather_dirty = false;
    _quote_dirty = false;
    _pending_tasks = 0;
    _scheduler_state = SchedulerState::Idle;
    _time_bus.reset();
    GetHAL().drawBackground(m5gfx::epd_mode_t::epd_quality, false);
    GetHAL().requestFullRedraw(m5gfx::epd_mode_t::epd_quality);
}

void AppCalendar::beginOnlineRefresh()
{
    _last_weather_attempt_ms = GetHAL().millis();
    _online_attempt = 1;
    _online_retry_at_ms = 0;
    loadNetworkCredentials();
    if (_wifi_ssid.empty()) {
        ESP_LOGW(CALENDAR_TAG, "weather refresh skipped: no saved Wi-Fi credentials; keeping last value");
        return;
    }
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    if (WiFi.status() != WL_CONNECTED) {
        WiFi.begin(_wifi_ssid.c_str(), _wifi_password.empty() ? nullptr : _wifi_password.c_str());
    }
    _connect_started_ms = GetHAL().millis();
    _connecting = true;
    ESP_LOGI(CALENDAR_TAG, "weather refresh attempt %u/%u started; current value preserved",
             _online_attempt, MAX_ONLINE_ATTEMPTS);
}

void AppCalendar::pollOnlineRefresh()
{
    const std::uint32_t now = GetHAL().millis();
    auto schedule_retry = [&](const char* reason) {
        if (_online_attempt >= MAX_ONLINE_ATTEMPTS) return false;
        ++_online_attempt;
        _online_retry_at_ms = now + ONLINE_RETRY_DELAY_MS;
        ESP_LOGW(CALENDAR_TAG, "weather refresh %s; retry %u/%u in %u ms", reason, _online_attempt,
                 MAX_ONLINE_ATTEMPTS, static_cast<unsigned>(ONLINE_RETRY_DELAY_MS));
        return true;
    };

    if (_online_retry_at_ms != 0) {
        if (static_cast<std::int32_t>(now - _online_retry_at_ms) < 0) return;
        _online_retry_at_ms = 0;
        _connect_started_ms = now;
        if (WiFi.status() != WL_CONNECTED) {
            WiFi.begin(_wifi_ssid.c_str(), _wifi_password.empty() ? nullptr : _wifi_password.c_str());
        }
    }

    if (WiFi.status() != WL_CONNECTED) {
        if (now - _connect_started_ms > WIFI_CONNECT_TIMEOUT_MS) {
            if (schedule_retry("Wi-Fi connect timed out")) return;
            _connecting = false;
            ESP_LOGW(CALENDAR_TAG, "weather refresh abandoned after %u attempts; keeping last value",
                     MAX_ONLINE_ATTEMPTS);
        }
        return;
    }

    const bool location_ok = (_latitude != 0.0f || _longitude != 0.0f) || fetchIpLocation();
    const bool weather_ok = location_ok && fetchWeather();
    const bool quote_ok = _quote_needs_refresh && fetchQuote();

    if (quote_ok) {
        _quote_needs_refresh = false;
        _quote_dirty = true;
    }
    if (!weather_ok && schedule_retry(location_ok ? "request failed" : "location failed")) {
        if (quote_ok) saveCachedData();
        return;
    }

    _connecting = false;
    _online_retry_at_ms = 0;
    if (weather_ok) {
        markWeatherUpdated();
        _weather_dirty = true;
        ESP_LOGI(CALENDAR_TAG, "weather refresh succeeded on attempt %u", _online_attempt);
    } else {
        ESP_LOGW(CALENDAR_TAG, "weather refresh failed after %u attempts; keeping last value", _online_attempt);
    }
    // Never persist OFFLINE/UNAVAILABLE states. Only successful payloads may
    // replace the last-known-good weather or quote cache.
    if (weather_ok || quote_ok) saveCachedData();
}

bool AppCalendar::isWeatherRefreshDue() const
{
    if (_weather_updated_minutes == 0) return true;
    const std::uint32_t now_minutes = currentCalendarMinutes();
    return now_minutes < _weather_updated_minutes ||
           now_minutes - _weather_updated_minutes >= WEATHER_REFRESH_INTERVAL_MINUTES;
}

void AppCalendar::markWeatherUpdated()
{
    _weather_updated_minutes = currentCalendarMinutes();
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
        ESP_LOGW(CALENDAR_TAG, "weather response parse failed: bytes=%u current_offset=%d", static_cast<unsigned>(body.length()),
                 current_start);
        return false;
    }
    char text[72] = {};
    std::snprintf(text, sizeof(text), "%s \xE2\x80\xA2 %.0f\xC2\xB0" "C \xE2\x80\xA2 %s",
                  _location_city.empty() ? "IP LOCATION" : _location_city.c_str(),
                  static_cast<double>(temperature), weatherDescription(static_cast<int>(weather_code)));
    _weather = text;
    return true;
}

bool AppCalendar::fetchIpLocation()
{
    String body;
    if (!httpGet(IP_LOCATION_URL, body)) return false;
    if (body.isEmpty() || jsonString(body, "status") != "success") {
        ESP_LOGW(CALENDAR_TAG, "IP location response was not successful");
        return false;
    }
    float latitude = 0;
    float longitude = 0;
    if (!jsonNumber(body, "lat", latitude) || !jsonNumber(body, "lon", longitude)) {
        ESP_LOGW(CALENDAR_TAG, "IP location response parse failed");
        return false;
    }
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
    if (_orientation == Orientation::Portrait) {
        drawCalendarPortrait(quality_refresh);
        return;
    }

    const auto date_time = GetHAL().rtc.getDateTime();
    const auto& date = date_time.date;
    const int width = GetHAL().display.width();
    const int height = GetHAL().display.height();
    char year_text[8] = {};
    char date_text[16] = {};
    char ordinal_text[40] = {};
    char clock_text[12] = {};
    std::snprintf(year_text, sizeof(year_text), "%04d", date.year);
    std::snprintf(date_text, sizeof(date_text), "%02d / %02d", date.month, date.date);
    const int ordinal = dayOfYear(date.year, date.month, date.date);
    const int total_days = daysInYear(date.year);
    const float year_progress = static_cast<float>(ordinal) / total_days;
    std::snprintf(ordinal_text, sizeof(ordinal_text), "DAY %03d", ordinal);
    std::snprintf(clock_text, sizeof(clock_text), "%02d:%02d", date_time.time.hours, date_time.time.minutes);

    auto& display = GetHAL().display;
    display.setEpdMode(quality_refresh ? m5gfx::epd_mode_t::epd_quality : m5gfx::epd_mode_t::epd_fast);
    display.fillScreen(TFT_WHITE);
    display.setTextColor(TFT_BLACK, TFT_WHITE);
    // Match the dashboard's perforated instrument-panel dividers. Square dots
    // remain crisp on e-paper while the open rhythm keeps the reading column
    // visually connected to the calendar instead of boxing it off. Both axes
    // share the dot at (220, 88), avoiding a doubled or broken intersection.
    for (int x = CALENDAR_OUTER_X; x < width - CALENDAR_OUTER_X; x += CALENDAR_DIVIDER_DOT_PITCH) {
        display.fillRect(x, CALENDAR_HEADER_DIVIDER_Y, CALENDAR_DIVIDER_DOT_SIZE, CALENDAR_DIVIDER_DOT_SIZE,
                         TFT_BLACK);
    }
    for (int y = 32; y < height - 32; y += CALENDAR_DIVIDER_DOT_PITCH) {
        display.fillRect(CALENDAR_DIVIDER_X, y, CALENDAR_DIVIDER_DOT_SIZE, CALENDAR_DIVIDER_DOT_SIZE, TFT_BLACK);
    }

    const std::uint8_t* logo_start = GetHAL().isLiteModel() ? img_bg_lite_start : img_bg_start;
    const std::uint8_t* logo_end   = GetHAL().isLiteModel() ? img_bg_lite_end : img_bg_end;
    display.setClipRect(HOME_LOGO_X, HOME_LOGO_Y, HOME_LOGO_W, HOME_LOGO_H);
    display.drawPng(logo_start, logo_end - logo_start, HOME_LOGO_X - static_cast<int>(HOME_LOGO_SRC_X * HOME_LOGO_SCALE),
                    HOME_LOGO_Y - static_cast<int>(HOME_LOGO_SRC_Y * HOME_LOGO_SCALE), 0, 0, 0, 0, HOME_LOGO_SCALE,
                    HOME_LOGO_SCALE);
    display.clearClipRect();

    display.setTextDatum(top_left);
    display.setFont(&fonts::lvFontMontserrat24);
    display.setTextSize(CLOCK_TEXT_SIZE);
    display.drawString(clock_text, CLOCK_STRIP_X, 34);

    display.setTextDatum(top_right);
    display.setTextSize(HEADER_TEXT_SIZE);
    const int weather_strip_width = width - WEATHER_STRIP_X - 24;
    display.setClipRect(WEATHER_STRIP_X, WEATHER_STRIP_Y, weather_strip_width, WEATHER_STRIP_H);
    display.drawString(_weather.empty() ? "WEATHER OFFLINE" : _weather.c_str(), width - 36, 34);
    display.clearClipRect();
    display.setTextSize(1.0f);

    // Keep the date as the focal point and give the year and weekday their own
    // quieter rows. Native Montserrat sizes stay crisp on the e-paper panel.
    display.setTextDatum(top_left);
    display.setFont(&fonts::lvFontMontserrat22);
    display.drawString(year_text, DATE_COLUMN_X, DATE_YEAR_Y);

    display.setFont(&fonts::lvFontMontserrat48);
    const int date_value_width = display.textWidth(date_text);
    const int date_available_width = DATE_COLUMN_RIGHT_X - DATE_COLUMN_X;
    if (date_value_width > date_available_width) {
        display.setTextSize(static_cast<float>(date_available_width) / date_value_width);
    }
    display.drawString(date_text, DATE_COLUMN_X, DATE_VALUE_Y);
    display.setTextSize(1.0f);

    display.setFont(&fonts::lvFontMontserrat24);
    const char* weekday_text = WEEKDAYS[weekday(date.year, date.month, date.date)];
    const int weekday_width = display.textWidth(weekday_text);
    if (weekday_width > date_available_width) {
        display.setTextSize(static_cast<float>(date_available_width) / weekday_width);
    }
    display.drawString(weekday_text, DATE_COLUMN_X, DATE_WEEKDAY_Y);
    display.setTextSize(1.0f);

    // Center the day-of-year label on the progress ring's horizontal axis.
    // Keep a clear gap after the ring and fit the label before the divider.
    display.setFont(&fonts::lvFontMontserrat24);
    const int ordinal_width = display.textWidth(ordinal_text);
    const int ordinal_available_width = DATE_COLUMN_RIGHT_X - DATE_ORDINAL_X;
    if (ordinal_width > ordinal_available_width) {
        display.setTextSize(static_cast<float>(ordinal_available_width) / ordinal_width);
    }
    display.setTextDatum(middle_left);
    display.drawString(ordinal_text, DATE_ORDINAL_X, YEAR_RING_Y);
    display.setTextSize(1.0f);

    // Compact annual progress: a quiet full-year track, elapsed arc, and the
    // exact value in the center. It lives entirely inside the calendar column.
    display.fillArc(YEAR_RING_X, YEAR_RING_Y, YEAR_RING_OUTER_R, YEAR_RING_INNER_R, 0.0f, 359.9f,
                    TFT_DARKGREY);
    display.fillArc(YEAR_RING_X, YEAR_RING_Y, YEAR_RING_OUTER_R, YEAR_RING_INNER_R, 270.0f,
                    270.0f + year_progress * 360.0f, TFT_BLACK);
    char progress_text[12] = {};
    std::snprintf(progress_text, sizeof(progress_text), "%.1f%%", static_cast<double>(year_progress * 100.0f));
    display.setFont(&fonts::FreeSansBold9pt7b);
    display.setTextSize(YEAR_VALUE_SIZE);
    display.setTextDatum(middle_center);
    display.setTextColor(TFT_BLACK, TFT_WHITE);
    display.drawString(progress_text, YEAR_RING_X, YEAR_RING_Y);
    display.setTextSize(1.0f);

    drawDailyNoteArea(false);

    GetHAL().flushDisplay();
    display.waitDisplay();
    _has_drawn = true;
    _weather_dirty = false;
    _quote_dirty = false;
    _displayed_clock_minutes = currentCalendarMinutes();
}

void AppCalendar::drawCalendarPortrait(bool quality_refresh)
{
    const auto date_time = GetHAL().rtc.getDateTime();
    const auto& date = date_time.date;
    const int ordinal = dayOfYear(date.year, date.month, date.date);
    const float year_progress = static_cast<float>(ordinal) / daysInYear(date.year);
    char year_text[8] = {};
    char date_text[16] = {};
    char ordinal_text[40] = {};
    char clock_text[12] = {};
    char progress_text[12] = {};
    std::snprintf(year_text, sizeof(year_text), "%04d", date.year);
    std::snprintf(date_text, sizeof(date_text), "%02d / %02d", date.month, date.date);
    std::snprintf(ordinal_text, sizeof(ordinal_text), "DAY %03d", ordinal);
    std::snprintf(clock_text, sizeof(clock_text), "%02d:%02d", date_time.time.hours, date_time.time.minutes);
    std::snprintf(progress_text, sizeof(progress_text), "%.1f%%", static_cast<double>(year_progress * 100.0f));

    auto& display = GetHAL().display;
    const int width = display.width();
    display.setEpdMode(quality_refresh ? m5gfx::epd_mode_t::epd_quality : m5gfx::epd_mode_t::epd_fast);
    display.fillScreen(TFT_WHITE);
    display.setTextColor(TFT_BLACK, TFT_WHITE);
    // Match the landscape page's open edges and 36px content grid.
    for (int x = CALENDAR_OUTER_X; x < width - CALENDAR_OUTER_X; x += CALENDAR_DIVIDER_DOT_PITCH) {
        display.fillRect(x, PORTRAIT_HEADER_DIVIDER_Y, CALENDAR_DIVIDER_DOT_SIZE, CALENDAR_DIVIDER_DOT_SIZE,
                         TFT_BLACK);
        display.fillRect(x, PORTRAIT_NOTE_DIVIDER_Y, CALENDAR_DIVIDER_DOT_SIZE, CALENDAR_DIVIDER_DOT_SIZE,
                         TFT_BLACK);
    }

    const std::uint8_t* logo_start = GetHAL().isLiteModel() ? img_bg_lite_start : img_bg_start;
    const std::uint8_t* logo_end = GetHAL().isLiteModel() ? img_bg_lite_end : img_bg_end;
    const int logo_x = width - CALENDAR_OUTER_X - HOME_LOGO_W;
    display.setClipRect(logo_x, HOME_LOGO_Y, HOME_LOGO_W, HOME_LOGO_H);
    display.drawPng(logo_start, logo_end - logo_start, logo_x - static_cast<int>(HOME_LOGO_SRC_X * HOME_LOGO_SCALE),
                    HOME_LOGO_Y - static_cast<int>(HOME_LOGO_SRC_Y * HOME_LOGO_SCALE), 0, 0, 0, 0, HOME_LOGO_SCALE,
                    HOME_LOGO_SCALE);
    display.clearClipRect();

    display.setTextDatum(top_left);
    display.setFont(&fonts::lvFontMontserrat24);
    display.setTextSize(HEADER_TEXT_SIZE);
    const char* weather_text = _weather.empty() ? "WEATHER OFFLINE" : _weather.c_str();
    const int weather_width = display.textWidth(weather_text);
    if (weather_width > PORTRAIT_WEATHER_W) {
        display.setTextSize(HEADER_TEXT_SIZE * PORTRAIT_WEATHER_W / weather_width);
    }
    display.setClipRect(PORTRAIT_WEATHER_X, PORTRAIT_WEATHER_Y, PORTRAIT_WEATHER_W, PORTRAIT_WEATHER_H);
    display.drawString(weather_text, CALENDAR_OUTER_X, PORTRAIT_WEATHER_TEXT_Y);
    display.clearClipRect();
    display.setTextSize(1.0f);
    display.drawString(clock_text, CALENDAR_OUTER_X, PORTRAIT_CLOCK_TEXT_Y);

    display.setTextDatum(top_left);
    display.setFont(&fonts::lvFontMontserrat22);
    display.drawString(year_text, CALENDAR_OUTER_X, PORTRAIT_YEAR_Y);
    display.setFont(&fonts::lvFontMontserrat48);
    display.setTextSize(PORTRAIT_DATE_TEXT_SIZE);
    const int date_width = display.textWidth(date_text);
    const int available_width = width - 2 * CALENDAR_OUTER_X;
    if (date_width > available_width) {
        display.setTextSize(PORTRAIT_DATE_TEXT_SIZE * available_width / date_width);
    }
    display.drawString(date_text, CALENDAR_OUTER_X, PORTRAIT_DATE_Y);
    display.setTextSize(1.0f);
    display.setFont(&fonts::lvFontMontserrat28);
    display.setTextDatum(middle_left);
    display.drawString(WEEKDAYS[weekday(date.year, date.month, date.date)], CALENDAR_OUTER_X,
                       PORTRAIT_WEEKDAY_PROGRESS_Y);

    display.setFont(&fonts::lvFontMontserrat22);
    const int day_x = width - CALENDAR_OUTER_X - display.textWidth(ordinal_text);
    const int ring_x = day_x - PORTRAIT_RING_LABEL_GAP - PORTRAIT_RING_OUTER_R;
    display.fillArc(ring_x, PORTRAIT_WEEKDAY_PROGRESS_Y, PORTRAIT_RING_OUTER_R, PORTRAIT_RING_INNER_R, 0.0f, 359.9f,
                    TFT_DARKGREY);
    display.fillArc(ring_x, PORTRAIT_WEEKDAY_PROGRESS_Y, PORTRAIT_RING_OUTER_R, PORTRAIT_RING_INNER_R, 270.0f,
                    270.0f + year_progress * 360.0f, TFT_BLACK);
    display.setFont(&fonts::FreeSansBold9pt7b);
    display.setTextSize(PORTRAIT_RING_VALUE_SIZE);
    display.setTextDatum(middle_center);
    display.drawString(progress_text, ring_x, PORTRAIT_WEEKDAY_PROGRESS_Y);
    display.setTextSize(1.0f);
    display.setFont(&fonts::lvFontMontserrat22);
    display.setTextDatum(middle_left);
    display.drawString(ordinal_text, day_x, PORTRAIT_WEEKDAY_PROGRESS_Y);

    drawDailyNoteArea(false);
    GetHAL().flushDisplay();
    display.waitDisplay();
    _has_drawn = true;
    _weather_dirty = false;
    _quote_dirty = false;
    _displayed_clock_minutes = currentCalendarMinutes();
}

void AppCalendar::drawPhotoTransfer(bool quality_refresh)
{
    auto& display = GetHAL().display;
    const int width = display.width();
    const int height = display.height();

    display.setEpdMode(quality_refresh ? m5gfx::epd_mode_t::epd_quality : m5gfx::epd_mode_t::epd_fast);
    display.fillScreen(TFT_WHITE);
    display.setTextColor(TFT_BLACK, TFT_WHITE);

    for (int x = 36; x < width - 36; x += CALENDAR_DIVIDER_DOT_PITCH) {
        display.fillRect(x, 88, CALENDAR_DIVIDER_DOT_SIZE, CALENDAR_DIVIDER_DOT_SIZE, TFT_BLACK);
    }

    const std::uint8_t* logo_start = GetHAL().isLiteModel() ? img_bg_lite_start : img_bg_start;
    const std::uint8_t* logo_end   = GetHAL().isLiteModel() ? img_bg_lite_end : img_bg_end;
    display.setClipRect(HOME_LOGO_X, HOME_LOGO_Y, HOME_LOGO_W, HOME_LOGO_H);
    display.drawPng(logo_start, logo_end - logo_start, HOME_LOGO_X - static_cast<int>(HOME_LOGO_SRC_X * HOME_LOGO_SCALE),
                    HOME_LOGO_Y - static_cast<int>(HOME_LOGO_SRC_Y * HOME_LOGO_SCALE), 0, 0, 0, 0, HOME_LOGO_SCALE,
                    HOME_LOGO_SCALE);
    display.clearClipRect();

    display.setFont(&fonts::lvFontMontserrat24);
    display.setTextDatum(bottom_left);
    display.setTextSize(1.0f);
    display.drawString("PHOTO TRANSFER", 36, 66);

    display.setFont(&fonts::FreeSansBold12pt7b);
    display.setTextDatum(top_left);
    display.setTextSize(1.25f);
    display.drawString("PHOTO MODE", 36, 136);
    display.setTextSize(1.0f);
    display.drawString("Wi-Fi receiver will appear here.", 36, 196);
    display.drawString("Send a photo from your phone", 36, 230);
    display.drawString("to update this e-paper display.", 36, 258);

    display.setTextDatum(bottom_left);
    display.setFont(&fonts::lvFontMontserrat24);
    display.drawString("HOLD BUTTON 1 TO RETURN HOME", 36, height - 34);
    display.setTextSize(1.0f);

    GetHAL().flushDisplay();
    display.waitDisplay();
    _has_drawn = true;
}

void AppCalendar::drawDailyNoteArea(bool local_refresh)
{
    auto& display = GetHAL().display;
    const int width = display.width();
    const bool portrait = _orientation == Orientation::Portrait;
    const int note_x = portrait ? CALENDAR_OUTER_X : NOTE_AREA_X;
    const int note_y = portrait ? PORTRAIT_NOTE_AREA_Y : NOTE_AREA_Y;
    const int note_h = portrait ? PORTRAIT_NOTE_AREA_H : NOTE_AREA_H;
    const int note_header_y = portrait ? PORTRAIT_NOTE_HEADER_Y : SECTION_HEADER_BOTTOM_Y;
    const int refresh_x = note_x - 5;
    const int refresh_w = width - refresh_x - (portrait ? 31 : 28);

    if (local_refresh) {
        display.setEpdMode(m5gfx::epd_mode_t::epd_fastest);
        display.fillRect(refresh_x, note_y, refresh_w, note_h, TFT_WHITE);
    }

    // The year-grid experiment used transparent text so the cells could show
    // through. With that background removed, restore opaque black-on-white
    // rendering; it keeps the Chinese bitmap strokes solid on partial refresh.
    display.setTextColor(TFT_BLACK, TFT_WHITE);
    display.setTextDatum(bottom_left);
    display.setFont(&calendar_fonts::MontserratSemiBold24);
    display.setTextSize(1.0f);
    display.drawString("DAILY NOTE", note_x, note_header_y);

    display.setTextDatum(top_left);
    display.setFont(&fonts::efontCN_24_b);
    display.setTextSize(NOTE_BODY_TEXT_SIZE);
    const std::string& quote = _quote.empty() ? FALLBACK_QUOTES[0].text : _quote;
    const int quote_width = width - note_x - (portrait ? CALENDAR_OUTER_X : 38);
    const int quote_lines = portrait ? drawWrappedText(display, quote, note_x, 0, quote_width, 40, 4, false) : 0;
    const int quote_y = portrait ? 506 - (quote_lines - 1) * 12 : NOTE_TEXT_Y;
    drawWrappedText(display, quote, note_x, quote_y, quote_width, portrait ? 40 : NOTE_LINE_HEIGHT,
                    portrait ? 4 : NOTE_MAX_LINES);
    display.setTextSize(1.0f);

    display.setTextDatum(bottom_right);
    // Keep the ASCII separator used by the latest stable layout. The Chinese
    // quote font does not contain the em dash and renders it as a missing-glyph box.
    const std::string source = "- " + (_quote_from.empty() ? std::string("一言") : _quote_from);
    if (portrait) {
        display.setFont(&fonts::efontCN_24_b);
        display.setTextSize(22.0f / 24.0f);
        const int source_width = display.textWidth(source.c_str());
        const int source_available_width = width - 2 * CALENDAR_OUTER_X;
        if (source_width > source_available_width) {
            display.setTextSize((22.0f / 24.0f) * source_available_width / source_width);
        }
    }
    display.drawString(source.c_str(), width - (portrait ? CALENDAR_OUTER_X : 38),
                       portrait ? display.height() - CALENDAR_OUTER_X : display.height() - 46);
    display.setTextSize(1.0f);

    _quote_dirty = false;
    if (local_refresh) {
        GetHAL().flushDisplay(refresh_x, note_y, refresh_w, note_h);
        display.waitDisplay();
    }
}

void AppCalendar::drawClockStrip(bool local_refresh)
{
    const auto date_time = GetHAL().rtc.getDateTime();
    char clock_text[12] = {};
    std::snprintf(clock_text, sizeof(clock_text), "%02d:%02d", date_time.time.hours, date_time.time.minutes);

    auto& display = GetHAL().display;
    if (_orientation == Orientation::Portrait) {
        const int refresh_x = CALENDAR_OUTER_X;
        if (local_refresh) {
            display.setEpdMode(m5gfx::epd_mode_t::epd_fastest);
            display.fillRect(refresh_x, PORTRAIT_CLOCK_Y, 150, PORTRAIT_CLOCK_H, TFT_WHITE);
        }
        display.setTextColor(TFT_BLACK, TFT_WHITE);
        display.setTextDatum(top_left);
        display.setFont(&fonts::lvFontMontserrat24);
        display.setTextSize(1.0f);
        display.drawString(clock_text, CALENDAR_OUTER_X, PORTRAIT_CLOCK_TEXT_Y);
        _displayed_clock_minutes = currentCalendarMinutes();
        if (local_refresh) {
            GetHAL().flushDisplay(refresh_x, PORTRAIT_CLOCK_Y, 150, PORTRAIT_CLOCK_H);
            display.waitDisplay();
        }
        return;
    }

    if (local_refresh) {
        // Fastest is the only SSD1677 waveform that remains a true local
        // refresh. The padded white erase below clears the old glyph edge.
        display.setEpdMode(m5gfx::epd_mode_t::epd_fastest);
        display.fillRect(CLOCK_REFRESH_X, CLOCK_REFRESH_Y, CLOCK_REFRESH_W, CLOCK_REFRESH_H, TFT_WHITE);
    }
    display.setTextColor(TFT_BLACK, TFT_WHITE);
    display.setTextDatum(top_left);
    display.setFont(&fonts::lvFontMontserrat24);
    display.setTextSize(CLOCK_TEXT_SIZE);
    display.drawString(clock_text, CLOCK_STRIP_X, 34);
    display.setTextSize(1.0f);

    _displayed_clock_minutes = currentCalendarMinutes();
    if (local_refresh) {
        GetHAL().flushDisplay(CLOCK_REFRESH_X, CLOCK_REFRESH_Y, CLOCK_REFRESH_W, CLOCK_REFRESH_H);
        display.waitDisplay();
    }
}

void AppCalendar::drawWeatherStrip()
{
    auto& display = GetHAL().display;
    const int width = display.width();
    if (_orientation == Orientation::Portrait) {
        display.setEpdMode(m5gfx::epd_mode_t::epd_fastest);
        display.fillRect(PORTRAIT_WEATHER_X, PORTRAIT_WEATHER_Y, PORTRAIT_WEATHER_W, PORTRAIT_WEATHER_H,
                         TFT_WHITE);
        display.setTextColor(TFT_BLACK, TFT_WHITE);
        display.setTextDatum(top_left);
        display.setFont(&fonts::lvFontMontserrat24);
        display.setTextSize(HEADER_TEXT_SIZE);
        const char* weather_text = _weather.empty() ? "WEATHER OFFLINE" : _weather.c_str();
        const int weather_width = display.textWidth(weather_text);
        if (weather_width > PORTRAIT_WEATHER_W) {
            display.setTextSize(HEADER_TEXT_SIZE * PORTRAIT_WEATHER_W / weather_width);
        }
        display.setClipRect(PORTRAIT_WEATHER_X, PORTRAIT_WEATHER_Y, PORTRAIT_WEATHER_W, PORTRAIT_WEATHER_H);
        display.drawString(weather_text, CALENDAR_OUTER_X, PORTRAIT_WEATHER_TEXT_Y);
        display.clearClipRect();
        display.setTextSize(1.0f);
        GetHAL().flushDisplay(PORTRAIT_WEATHER_X, PORTRAIT_WEATHER_Y, PORTRAIT_WEATHER_W,
                              PORTRAIT_WEATHER_H);
        display.waitDisplay();
        _weather_dirty = false;
        return;
    }

    const int strip_width = width - WEATHER_STRIP_X - 24;
    if (strip_width <= 0) return;

    // Keep weather in the same true local-refresh mode as the clock.
    display.setEpdMode(m5gfx::epd_mode_t::epd_fastest);
    display.fillRect(WEATHER_STRIP_X, WEATHER_STRIP_Y, strip_width, WEATHER_STRIP_H, TFT_WHITE);
    display.setTextColor(TFT_BLACK, TFT_WHITE);
    display.setTextDatum(top_right);
    display.setFont(&fonts::lvFontMontserrat24);
    display.setTextSize(HEADER_TEXT_SIZE);
    display.setClipRect(WEATHER_STRIP_X, WEATHER_STRIP_Y, strip_width, WEATHER_STRIP_H);
    display.drawString(_weather.empty() ? "WEATHER OFFLINE" : _weather.c_str(), width - 36, 34);
    display.clearClipRect();
    display.setTextSize(1.0f);
    GetHAL().flushDisplay(WEATHER_STRIP_X, WEATHER_STRIP_Y, strip_width, WEATHER_STRIP_H);
    display.waitDisplay();
    _weather_dirty = false;
}
