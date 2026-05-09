#include <userver/clients/dns/component.hpp>
#include <userver/clients/http/component_list.hpp>
#include <userver/components/component.hpp>
#include <userver/components/component_list.hpp>
#include <userver/components/minimal_server_component_list.hpp>
#include <userver/congestion_control/component.hpp>
#include <userver/server/handlers/ping.hpp>
#include <userver/server/handlers/tests_control.hpp>
#include <userver/storages/postgres/component.hpp>
#include <userver/testsuite/testsuite_support.hpp>
#include <userver/utils/daemon_run.hpp>

#include <domain/app_config.hpp>
#include <domain/jobs_helper/jobs_helper.hpp>
#include <infrastructure/repositories/repository.hpp>

#include <handlers/clients/register/view.hpp>
#include <handlers/clients/update/view.hpp>
#include <handlers/clients/drop/view.hpp>
#include <handlers/jobs/config/id/view.hpp>
#include <handlers/jobs/stats/id/view.hpp>
#include <handlers/jobs/stats/view.hpp>

int main(int argc, char* argv[]) {
    auto component_list =
        userver::components::MinimalServerComponentList()
            .Append<userver::server::handlers::Ping>()
            .Append<userver::components::TestsuiteSupport>()
            .AppendComponentList(userver::clients::http::ComponentList())
            .Append<userver::clients::dns::Component>()
            .Append<userver::server::handlers::TestsControl>()
            .Append<userver::congestion_control::Component>()
            .Append<userver::components::Postgres>("postgres-db-1")
            .Append<schedulerHTTP::domain::AppConfigComponent>()
            .Append<schedulerHTTP::domain::JobsHelperComponent>()
            .Append<schedulerHTTP::infrastructure::repositories::Repository>()
            .Append<schedulerHTTP::handlers::ClientsRegister>()
            .Append<schedulerHTTP::handlers::ClientsUpdate>()
            .Append<schedulerHTTP::handlers::ClientsDrop>()
            .Append<schedulerHTTP::handlers::GetJobConfig>()
            .Append<schedulerHTTP::handlers::GetJobStats>()
            .Append<schedulerHTTP::handlers::GetJobsStats>()
        ;

    return userver::utils::DaemonMain(argc, argv, component_list);
}
