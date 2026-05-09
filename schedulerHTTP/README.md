# schedulerHTTP

HTTP-сервис на C++ (userver) для управления распределёнными вычислительными заданиями (джобами) и клиентами, которые запрашивают ресурсы для инференса ML-моделей.

## Содержание

- [Бизнес-модель](#бизнес-модель)
- [Архитектура](#архитектура)
- [API](#api)
- [Конфигурация](#конфигурация)
- [База данных](#база-данных)
- [Алгоритм планирования](#алгоритм-планирования)
- [Сборка и запуск](#сборка-и-запуск)
- [userver](#userver)

---

## Бизнес-модель

Сервис выступает центральным оркестратором для инференс-серверов, запускаемых на GPU-узлах. Основные понятия:

**Джоб (Job)** — один запущенный инференс-сервер на одном GPU-узле. Каждый джоб обслуживает ровно одну модель и имеет фиксированную максимальную нагрузку `workload_max`. Инференс одной реплики модели занимает `workload_base` единиц нагрузки; параллельный запуск нескольких реплик на одном джобе называется `parallel_factor`.

**Клиент (Client)** — внешний сервис, который регистрируется в планировщике и декларирует потребность в ресурсах: для каждой модели указывает `workload_base` (нагрузка на одну реплику) и `parallel_factor` (желаемое число параллельных реплик). Планировщик назначает клиенту набор джобов, удовлетворяющих этим требованиям.

**Деманд (DemandPerModel)** — заявка клиента на конкретную модель. Если один джоб не вмещает весь `parallel_factor`, планировщик может распределить реплики по нескольким джобам.

**Жизненный цикл:**
1. Клиент регистрируется — планировщик находит или запускает новые джобы, создаёт связи `clients_jobs`.
2. Клиент обновляет деманд — планировщик добавляет или освобождает реплики, при необходимости запускает или останавливает джобы.
3. Клиент удаляется — его связи с джобами стираются.
4. Фоновый процесс периодически перераспределяет нагрузку между джобами, останавливая те, которые стали ненужными.

**Режимы запуска джобов:**
- **Local mode** — планировщик сам запускает инференс-серверы как дочерние процессы на том же хосте (см. [TLocalJobsHelper](#локальный-запуск-tlocalJobsHelper)).
- **YT mode** — джобы запускаются в Yandex YTsaurus (облачная распределённая среда). Поддерживаются именованные пулы с разными GPU-конфигурациями (например, `gpu_l40_80g`).

---

## Архитектура

```
src/
├── main.cpp                        — регистрация компонентов, точка входа
├── domain/
│   ├── app_config.hpp/.cpp         — AppConfigComponent: парсинг статической конфигурации
│   ├── client.hpp/.cpp             — Client: доменная модель клиента, валидация
│   ├── demand.hpp                  — DemandPerModel: заявка клиента на модель
│   ├── job.hpp                     — Job, JobConfig, JobStats, JobMetaStats
│   ├── db_models.hpp               — DTO для работы с PostgreSQL
│   ├── logging.hpp                 — макросы структурированного логирования
│   ├── exceptions/                 — ValidationFailed, NotFound, Conflict
│   └── jobs_helper/
│       ├── jobs_helper.hpp/.cpp    — IJobsHelper: HTTP-методы к инференс-серверу
│       ├── local_jobs_helper.hpp/.cpp — TLocalJobsHelper: локальный запуск
│       ├── yt_jobs_helper.hpp/.cpp — TYtJobsHelper: запуск в YTsaurus
│       └── mappers.hpp/.cpp        — JSON → domain структуры (Parse-функции)
├── infrastructure/
│   ├── queries/queries.hpp         — SQL-запросы
│   └── repositories/
│       └── repository.hpp/.cpp     — Repository: компонент доступа к данным
└── handlers/
    ├── clients/
    │   ├── register/view.hpp/.cpp  — POST /clients/register
    │   ├── update/view.hpp/.cpp    — POST /clients/update
    │   └── drop/view.hpp/.cpp      — POST /clients/drop
    └── jobs/
        ├── config/view.hpp/.cpp    — GET /jobs/config/{job_id}
        ├── stats/view.hpp/.cpp     — GET /jobs/stats
        └── stats_id/view.hpp/.cpp  — GET /jobs/stats/{job_id}
```

### Компоненты userver

| Компонент | Класс | Назначение |
|-----------|-------|------------|
| `app-config` | `AppConfigComponent` | Парсинг и хранение статической конфигурации |
| `scheduler-repository` | `Repository` | Бизнес-логика + доступ к PostgreSQL |
| `postgres-db-1` | `userver::components::Postgres` | Пул соединений к БД |
| `http-client` | `userver::components::HttpClient` | HTTP-клиент для запросов к инференс-серверам |

---

## API

### Управление клиентами

#### `POST /clients/register`

Регистрирует нового клиента и выделяет ему джобы.

**Тело запроса:**
```json
{
  "name": "my-service",
  "demands": [
    {
      "model": "model1",
      "workload_base": 10,
      "parallel_factor": 3
    }
  ]
}
```

**Ответ `200`:**
```json
{
  "client_id": 42,
  "jobs": {
    "model1": [
      {
        "host": "gpu-node-01:8080",
        "parallel_factor": 3
      }
    ]
  }
}
```

**Ошибки:** `409 Conflict` — клиент с таким именем уже существует; `422 Unprocessable Entity` — ошибка валидации.

---

#### `POST /clients/update`

Обновляет деманды существующего клиента.

**Тело запроса:**
```json
{
  "client_id": 42,
  "demands": [
    {
      "model": "model1",
      "workload_base": 10,
      "parallel_factor": 5
    }
  ]
}
```

**Ответ `200`:** аналогичен `/clients/register`.

Логика обновления:
- `workload_base` тот же, `parallel_factor` вырос — добавляет реплики (запускает новые джобы при необходимости).
- `workload_base` тот же, `parallel_factor` упал — освобождает реплики.
- `workload_base` изменился — освобождает старые реплики, выделяет новые.

---

#### `POST /clients/drop`

Удаляет клиента и освобождает все его джобы.

**Тело запроса:**
```json
{
  "client_id": 42
}
```

**Ответ `200`:** пустой объект.

---

### Мониторинг джобов

#### `GET /jobs/config/{job_id}`

Возвращает конфигурацию инференс-сервера (проксирует запрос `/config` на сам джоб).

**Ответ `200`:**
```json
{
  "model_path": "/var/models/model1",
  "replicas": 2,
  "batch_size": 16,
  "batch_time_window_ms": 5000.0,
  "queue_size": 128,
  "scheduler_mode": "fifo",
  "grpc_port": 9090,
  "http_port": 8080,
  "clients": {
    "client1": { "weight": 1.0 },
    "client2": { "weight": 2.0 }
  }
}
```

---

#### `GET /jobs/stats/{job_id}`

Возвращает статистику конкретного джоба (запросы, латентности, GPU).

**Ответ `200`:**
```json
{
  "stats": {
    "uptime_seconds": 3600.0,
    "total_requests": 12000,
    "global": {
      "queue_wait_ms": { "p50": 1.2, "p95": 8.5, "p99": 15.0 },
      "inference_ms":  { "p50": 5.0, "p95": 12.0, "p99": 20.0 }
    },
    "clients": {
      "client1": { "requests": 8000, "queue_wait_ms": {...}, "inference_ms": {...} }
    }
  },
  "meta_stats": {
    "gpu_utilization": 0.87,
    "sm_gpu_utilization": 0.91
  }
}
```

---

#### `GET /jobs/stats`

Возвращает статистику всех активных джобов.

**Ответ `200`:**
```json
{
  "7":  { "stats": {...}, "meta_stats": {...} },
  "12": { "stats": {...}, "meta_stats": {...} }
}
```

---

## Конфигурация

Конфигурация хранится в `configs/static_config.yaml`. Раздел `app-config`:

```yaml
app-config:
    clients_ping_timeout_ms: 5000   # таймаут пинга живости клиента

    clients:                         # известные клиенты и их приоритеты
        client1:
            weight: 1
        client2:
            weight: 2

    models:
        model1:
            local_pool:              # пул для local_mode
                replicas_per_job: 2
                batch_size: 16
                batch_time_window_ms: 5000
                workload_max: 100
            default_yt_pool:         # дефолтный YT-пул
                replicas_per_job: 3
                batch_size: 32
                batch_time_window_ms: 10000
                workload_max: 200
            yt_pools:                # именованные YT-пулы (по типу GPU)
                gpu_l40_80g:
                    replicas_per_job: 4
                    batch_size: 48
                    batch_time_window_ms: 15000
                    workload_max: 300
            local_path: /var/models/model1
            yt_path: //home/user/model1

    scheduler:
        local_mode: true             # false → использует YTsaurus
        jobs_ping_interval_ms: 1000  # интервал проверки живости джобов

    inference_server:
        local_path: /var/inference_server/bin
        yt_path: //home/user/inference_server
```

**Параметры пула (`PoolConfig`):**

| Параметр | Описание |
|----------|----------|
| `replicas_per_job` | Число реплик модели на одном джобе |
| `batch_size` | Размер батча инференса |
| `batch_time_window_ms` | Временное окно накопления батча (мс) |
| `workload_max` | Максимальная нагрузка (единиц) на джоб |

---

## База данных

PostgreSQL. Схема в `postgresql/schemas/postgres_db_1.sql`.

```
clients
  id          SERIAL PRIMARY KEY
  name        TEXT UNIQUE NOT NULL
  pinged_at   TIMESTAMP            ← обновляется при проверке живости

jobs
  id          SERIAL PRIMARY KEY
  pool        TEXT NOT NULL        ← имя пула (gpu_l40_80g, local, …)
  host        TEXT UNIQUE NOT NULL ← адрес инференс-сервера (host:port)
  model       TEXT NOT NULL
  workload_max INTEGER NOT NULL
  meta        JSONB
  launched_at TIMESTAMP DEFAULT NOW()
  aborted_at  TIMESTAMP            ← NULL пока джоб жив

clients_jobs
  job_id       → jobs(id)
  client_id    → clients(id)
  workload_full   INTEGER          ← фактически занятая нагрузка
  parallel_factor INTEGER          ← число реплик данного клиента на этом джобе
  UNIQUE (client_id, job_id)
```

Связь `clients_jobs` — many-to-many: один джоб может обслуживать несколько клиентов, один клиент может быть распределён по нескольким джобам.

---

## Локальный запуск (TLocalJobsHelper)

`TLocalJobsHelper::Launch` запускает инференс-сервер как дочерний процесс на том же хосте. Шаги:

1. **Выбор свободных портов.** Для `grpc_port` и `http_port` вызывается `GetFreePort()`: создаётся TCP-сокет, биндится на `localhost:0` — ядро назначает любой свободный порт, — затем порт считывается через `getsockname` и сокет закрывается. Подробнее см. [ниже](#getfreeport).

2. **Создание директории сервера.** По пути `servers/{http_port}/` создаётся директория через `fs::blocking::CreateDirectories`. Абсолютный путь строится через `std::filesystem::absolute`, чтобы быть независимым от рабочей директории вызывающего кода.

3. **Сериализация конфигурации.** Структура `InferenceJobConfig` преобразуется в YAML через `formats::yaml::ValueBuilder` и записывается в `servers/{http_port}/static_config.yaml` через `fs::blocking::RewriteFileContents`. Формат соответствует схеме, ожидаемой инференс-сервером.

4. **Запуск процесса.** Используется `engine::subprocess::ProcessStarter` (userver). Поскольку инференс-сервер читает `static_config.yaml` из своей текущей рабочей директории хардкодом, процесс запускается через `/bin/sh -c "cd {abs_server_dir} && exec {executable_path}"`. Возвращаемый `JobHost` — строка `"localhost:{http_port}"`.

### GetFreePort

`GetFreePort()` использует стандартный POSIX-трюк с «привязкой к нулевому порту»:

```
socket(AF_INET, SOCK_STREAM, 0)   # 1. создаём TCP-сокет
bind(sock, localhost:0)            # 2. биндим на порт 0
getsockname(sock, &addr)           # 3. ядро вернуло реально назначенный порт
close(sock)                        # 4. освобождаем дескриптор
```

Когда порт в `bind` равен 0, ядро само выбирает свободный порт из ephemeral-диапазона (обычно 32768–60999 на Linux). После `getsockname` этот порт известен. Сокет сразу закрывается — порт формально освобождается, и его занимает уже инференс-сервер при запуске.

**Важный нюанс (TOCTOU).** Между закрытием сокета и стартом инференс-сервера теоретически другой процесс может занять тот же порт. На практике для локального режима разработки это несущественно.

---

## Алгоритм планирования

### Выделение джобов клиенту (`DistributeJobsForClient`)

При регистрации или обновлении деманда сначала ищутся существующие джобы с достаточным свободным ресурсом (`workload_free >= workload_base`). Для каждого подходящего джоба берётся максимально возможное число слотов (`workload_free / workload_base`), не превышающее оставшийся `parallel_factor`. Если существующих джобов не хватает — запускаются новые через `IJobsHelper::Launch`.

### Перераспределение (`RedistributeJobs`)

Фоновый процесс периодически перераспределяет нагрузку по алгоритму **First Fit Decreasing (FFD)**:

1. Клиенты сортируются по убыванию суммарного деманда (`total_demand` = `workload_base × parallel_factor`).
2. Для каждого клиента в порядке убывания деманда:
   - Сначала пробуем разместить реплики в **текущих** джобах клиента (отсортированных по наименьшему свободному месту — чтобы концентрировать нагрузку).
   - Затем, если не хватило, берём **чужие** джобы (по тому же принципу).
3. Джобы, от которых после перераспределения не осталось ни одного клиента, попадают в `freed_jobs` — они останавливаются (`Abort`), и записи удаляются из БД.

Цель алгоритма: минимизировать число активных джобов при сохранении всех деклараций клиентов.

---

## Сборка и запуск

**Зависимости:** CMake ≥ 3.12, Conan или готовый userver.

---

**Переменные окружения:**

| Переменная | Описание | По умолчанию |
|------------|----------|--------------|
| `DB_CONNECTION` | PostgreSQL connection string | `postgresql://pvlebedko:1234@localhost:5432/schedulerhttp_db` |

**Команды:**

```bash
# Настройка и сборка (debug)
cd /path/to/schedulerHTTP
make build-debug

# Запуск
./build-debug/schedulerHTTP --config configs/static_config.yaml

# Тесты
make test-debug
```

**Создание схемы БД:**
```bash
psql $DB_CONNECTION -f postgresql/schemas/postgres_db_1.sql
```

---

## userver

Сервис основан на шаблоне [userver framework](https://github.com/userver-framework/userver).

`PRESET` — одно из значений: `debug`, `release`, или кастомные пресеты из `CMakeUserPresets.json` (`debug-custom`, `release-custom`).

| Команда | Действие |
|---------|----------|
| `make cmake-PRESET` | Запустить cmake-конфигурацию |
| `make build-PRESET` | Собрать сервис |
| `make test-PRESET` | Собрать и прогнать все тесты |
| `make start-PRESET` | Собрать, запустить в окружении testsuite и оставить работающим |
| `make install-PRESET` | Собрать и установить в директорию из переменной `PREFIX` |
| `make` / `make all` | Собрать и прогнать тесты в режимах `debug` и `release` |
| `make format` | Переформатировать C++ и Python-исходники |
| `make dist-clean` | Удалить артефакты сборки и cmake-кэш |
| `make docker-COMMAND` | Выполнить `make COMMAND` в docker-окружении |
| `make docker-clean-data` | Остановить docker-контейнеры |

**Лицензия:** оригинальный шаблон распространяется под [Apache-2.0 License](https://github.com/userver-framework/userver/blob/develop/LICENSE) и [CLA](https://github.com/userver-framework/userver/blob/develop/CONTRIBUTING.md). Сервисы на основе шаблона могут использовать другие лицензии.
