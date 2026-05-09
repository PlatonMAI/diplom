#pragma once

#include <userver/formats/json/value.hpp>

#include <domain/job.hpp>

namespace schedulerHTTP::domain {

userver::formats::json::Value Serialize(
    const ClientConfig& config,
    userver::formats::serialize::To<userver::formats::json::Value>);

userver::formats::json::Value Serialize(
    const JobConfig& config,
    userver::formats::serialize::To<userver::formats::json::Value>);

userver::formats::json::Value Serialize(
    const LatencyPercentiles& percentiles,
    userver::formats::serialize::To<userver::formats::json::Value>);

userver::formats::json::Value Serialize(
    const LatencyStats& stats,
    userver::formats::serialize::To<userver::formats::json::Value>);

userver::formats::json::Value Serialize(
    const ClientStats& stats,
    userver::formats::serialize::To<userver::formats::json::Value>);

userver::formats::json::Value Serialize(
    const JobStats& stats,
    userver::formats::serialize::To<userver::formats::json::Value>);

userver::formats::json::Value Serialize(
    const JobMetaStats& stats,
    userver::formats::serialize::To<userver::formats::json::Value>);

userver::formats::json::Value Serialize(
    const JobAllStats& stats,
    userver::formats::serialize::To<userver::formats::json::Value>);

}  // namespace schedulerHTTP::domain
