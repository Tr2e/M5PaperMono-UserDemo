/*
 * SPDX-License-Identifier: MIT
 *
 * Small RTC-driven scheduling bus. It emits one event when a time bucket
 * changes, so callers can attach explicit 30-minute, hourly, and daily tasks
 * without scattering modulo-time checks through their render loop.
 */
#pragma once

#include <M5Unified.h>
#include <cstdint>

enum class TimeBusPolicy : std::uint8_t {
    Every30Minutes = 1U << 0,
    Every60Minutes = 1U << 1,
    Daily          = 1U << 2,
};

struct TimeBusEvent {
    std::uint8_t due_mask = 0;

    bool due(TimeBusPolicy policy) const
    {
        return (due_mask & static_cast<std::uint8_t>(policy)) != 0;
    }

    explicit operator bool() const { return due_mask != 0; }
};

class TimeBus {
public:
    enum class State : std::uint8_t {
        Uninitialized,
        Armed,
    };

    void reset();
    void prime(const m5::rtc_datetime_t& date_time);
    TimeBusEvent poll(const m5::rtc_datetime_t& date_time);
    State state() const { return _state; }

private:
    static std::uint64_t halfHourKey(const m5::rtc_datetime_t& date_time);
    static std::uint64_t hourKey(const m5::rtc_datetime_t& date_time);
    static std::uint32_t dayKey(const m5::rtc_datetime_t& date_time);

    State _state = State::Uninitialized;
    std::uint64_t _half_hour_key = 0;
    std::uint64_t _hour_key = 0;
    std::uint32_t _day_key = 0;
};
