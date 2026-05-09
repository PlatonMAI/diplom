#pragma once

#include <userver/formats/json/value.hpp>

#include <domain/jobs_scheduler.hpp>

namespace schedulerHTTP::domain {

domain::DemandPerModel Parse(const userver::formats::json::Value& value,
                   userver::formats::parse::To<domain::DemandPerModel>);

domain::Client Parse(const userver::formats::json::Value& value,
             userver::formats::parse::To<domain::Client>);

userver::formats::json::Value Serialize(
    const domain::Job&,
    userver::formats::serialize::To<userver::formats::json::Value>);

userver::formats::json::Value Serialize(
    const domain::RegisteredClient&,
    userver::formats::serialize::To<userver::formats::json::Value>);

}  // namespace schedulerHTTP::domain
