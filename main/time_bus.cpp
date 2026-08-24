/* SPDX-License-Identifier: MIT */
#include "time_bus.h"

namespace {

std::uint64_t packedHourKey(const m5::rtc_datetime_t& value)
{
    // The packed calendar fields only need stable ordering/equality. Avoiding
    // epoch conversion keeps the bus independent of timezone and libc state.
    return (((static_cast<std::uint64_t>(value.date.year) * 13U + value.date.month) * 32U + value.date.date) * 24U) +
           value.time.hours;
}

} // namespace

void TimeBus::reset()
{
    _state = State::Uninitialized;
    _half_hour_key = 0;
    _hour_key = 0;
    _day_key = 0;
}

void TimeBus::prime(const m5::rtc_datetime_t& date_time)
{
    _half_hour_key = halfHourKey(date_time);
    _hour_key = hourKey(date_time);
    _day_key = dayKey(date_time);
    _state = State::Armed;
}

TimeBusEvent TimeBus::poll(const m5::rtc_datetime_t& date_time)
{
    if (_state == State::Uninitialized) {
        prime(date_time);
        return {};
    }

    TimeBusEvent event;
    const auto next_half_hour = halfHourKey(date_time);
    const auto next_hour = hourKey(date_time);
    const auto next_day = dayKey(date_time);

    if (next_half_hour != _half_hour_key) {
        event.due_mask |= static_cast<std::uint8_t>(TimeBusPolicy::Every30Minutes);
        _half_hour_key = next_half_hour;
    }
    if (next_hour != _hour_key) {
        event.due_mask |= static_cast<std::uint8_t>(TimeBusPolicy::Every60Minutes);
        _hour_key = next_hour;
    }
    if (next_day != _day_key) {
        event.due_mask |= static_cast<std::uint8_t>(TimeBusPolicy::Daily);
        _day_key = next_day;
    }
    return event;
}

std::uint64_t TimeBus::halfHourKey(const m5::rtc_datetime_t& date_time)
{
    return hourKey(date_time) * 2U + (date_time.time.minutes >= 30 ? 1U : 0U);
}

std::uint64_t TimeBus::hourKey(const m5::rtc_datetime_t& date_time)
{
    return packedHourKey(date_time);
}

std::uint32_t TimeBus::dayKey(const m5::rtc_datetime_t& date_time)
{
    return static_cast<std::uint32_t>(date_time.date.year) * 10000U +
           static_cast<std::uint32_t>(date_time.date.month) * 100U + date_time.date.date;
}
