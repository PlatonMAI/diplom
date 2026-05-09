`/home/pvlebedko/diplom/schedulerHTTP` -- директория сервиса планировщика, проект на C++ userver.
`/home/pvlebedko/diplom/schedulerHTTP/postgresql/schemas/postgres_db_1.sql` -- схема всей БД, используемой в планировщике.
`/home/pvlebedko/diplom/schedulerHTTP/src/handlers/service.proto` -- proto описание API сервера (сам сервер HTTP).
`/home/pvlebedko/diplom/schedulerHTTP/src/domain/app_config.cpp` -- yaml описание конфигурации сервера.
`/home/pvlebedko/diplom/schedulerHTTP/configs/static_config.yaml` -- конфигурация сервера
`cd /home/pvlebedko/diplom/schedulerHTTP && make build-debug` -- команда для сборки проекта userver

`/home/pvlebedko/diplom/docs/v2.15` -- документация фреймворка userver.
`/home/pvlebedko/diplom/armai` -- пример реализованного сервиса на userver, можно брать за образец.
`/home/pvlebedko/diplom/ytsaurus-cpp-sdk` -- исходники C++ SDK для работы с YTsaurus.