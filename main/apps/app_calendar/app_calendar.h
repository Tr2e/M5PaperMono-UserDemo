/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <mooncake.h>
#include <cstdint>
#include <string>
#include <time_bus.h>

class AppCalendar : public mooncake::AppAbility {
public:
    void onCreate() override;
    void onRunning() override;

private:
    enum class Orientation : std::uint8_t {
        Unknown,
        Portrait,
        Landscape,
    };

    enum class ViewMode : std::uint8_t {
        Calendar,
        PhotoTransfer,
    };

    enum CalendarTask : std::uint8_t {
        TaskWeather      = 1U << 0,
        TaskDailyContent = 1U << 1,
    };

    enum class SchedulerState : std::uint8_t {
        Idle,
        RefreshDailyContent,
        StartWeather,
        AwaitWeather,
        CommitWeather,
    };

    std::string _wifi_ssid;
    std::string _wifi_password;
    std::string _quote;
    std::string _quote_from;
    std::string _weather;
    std::string _location_city;
    std::uint32_t _connect_started_ms     = 0;
    std::uint32_t _last_weather_attempt_ms = 0;
    std::uint32_t _weather_updated_minutes = 0;
    std::uint32_t _displayed_clock_minutes = 0;
    std::uint32_t _online_retry_at_ms       = 0;
    std::uint32_t _last_orientation_sample_ms = 0;
    std::uint32_t _orientation_candidate_since_ms = 0;
    int _date_key                         = 0;
    float _latitude                       = 0.0f;
    float _longitude                      = 0.0f;
    bool _page_open                       = false;
    bool _connecting                      = false;
    bool _has_drawn                       = false;
    bool _weather_dirty                   = false;
    bool _quote_dirty                     = false;
    bool _quote_needs_refresh             = false;
    bool _wait_for_open_touch_release     = false;
    bool _button1_exit_handled            = false;
    std::uint8_t _pending_tasks           = 0;
    std::uint8_t _online_attempt           = 0;
    Orientation _orientation               = Orientation::Landscape;
    Orientation _orientation_candidate     = Orientation::Unknown;
    ViewMode _view_mode                    = ViewMode::Calendar;
    SchedulerState _scheduler_state       = SchedulerState::Idle;
    TimeBus _time_bus;

    void loadCachedData();
    void saveCachedData() const;
    void loadNetworkCredentials();
    void enterCalendar();
    void leaveCalendar();
    void enterPhotoTransfer();
    Orientation senseOrientation();
    void updateOrientation();
    void drawCalendar(bool quality_refresh);
    void drawCalendarPortrait(bool quality_refresh);
    void drawPhotoTransfer(bool quality_refresh);
    void drawDailyNoteArea(bool local_refresh);
    void drawClockStrip(bool local_refresh);
    void drawWeatherStrip();
    void queueTimeBusEvent(const TimeBusEvent& event);
    void runScheduler(const m5::rtc_datetime_t& date_time);
    void refreshDailyContent(const m5::rtc_datetime_t& date_time);
    void beginOnlineRefresh();
    void pollOnlineRefresh();
    bool isWeatherRefreshDue() const;
    void markWeatherUpdated();
    bool fetchWeather();
    bool fetchQuote();
    bool fetchIpLocation();
};
