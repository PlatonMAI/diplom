#pragma once

#include <userver/formats/json/value.hpp>
#include <userver/formats/parse/to.hpp>
#include <userver/formats/yaml.hpp>

#include <domain/job.hpp>

namespace schedulerHTTP::domain {

ClientConfig Parse(const userver::formats::json::Value& value,
                      userver::formats::parse::To<ClientConfig>);

LatencyPercentiles Parse(const userver::formats::json::Value& value,
                         userver::formats::parse::To<LatencyPercentiles>);

LatencyStats Parse(const userver::formats::json::Value& value,
                   userver::formats::parse::To<LatencyStats>);

ClientStats Parse(const userver::formats::json::Value& value,
                  userver::formats::parse::To<ClientStats>);

JobConfig Parse(const userver::formats::json::Value& value,
                userver::formats::parse::To<JobConfig>);

JobStats Parse(const userver::formats::json::Value& value,
               userver::formats::parse::To<JobStats>);

userver::formats::yaml::Value Serialize(
    const JobConfig&,
    userver::formats::serialize::To<userver::formats::yaml::Value>);

}  // namespace schedulerHTTP::domain
