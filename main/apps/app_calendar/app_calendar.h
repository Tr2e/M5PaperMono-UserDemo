/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <mooncake.h>
#include <cstdint>
#include <string>

class AppCalendar : public mooncake::AppAbility {
public:
    void onCreate() override;
    void onRunning() override;

private:
    std::string _wifi_ssid;
    std::string _wifi_password;
    std::string _quote;
    std::string _quote_from;
    std::string _weather;
    std::string _location_city;
    std::uint32_t _connect_started_ms     = 0;
    int _date_key                         = 0;
    float _latitude                       = 0.0f;
    float _longitude                      = 0.0f;
    bool _landscape                       = false;
    bool _connecting                      = false;
    bool _online_loaded                   = false;
    bool _has_drawn                       = false;
    bool _wait_for_open_touch_release     = false;

    void loadCachedData();
    void saveCachedData() const;
    void loadNetworkCredentials();
    void enterLandscape();
    void leaveLandscape();
    void drawCalendar(bool quality_refresh);
    void beginOnlineRefresh();
    void pollOnlineRefresh();
    bool fetchWeather();
    bool fetchQuote();
    bool fetchIpLocation();
};
