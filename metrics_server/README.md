# Metrics Server

Сервис сбора и отображения метрик для планировщика удалённого инференса ML-моделей ([schedulerHTTP](../schedulerHTTP)).

## Назначение

Сервис работает как сайдкар рядом с планировщиком: читает статическую информацию из его PostgreSQL-базы и периодически опрашивает HTTP-ручку `/jobs/stats`, сохраняя метрики в отдельную базу данных. Предоставляет веб-интерфейс для просмотра метрик.

## Типы метрик

| Тип | Метрики | Хранение |
|-----|---------|----------|
| **Мгновенные** (Instant) | `gpu_utilization`, `sm_gpu_utilization`, `gpu_memory_usage`, `queue_size_current` | Временной ряд, каждый сбор → новая строка |
| **Квантильные** (Quantile) | `queue_wait_ms` (p50/p75/p90/p95/p99), `inference_ms` (p50/p75/p90/p95/p99) | Перезаписываются при каждом сборе; глобально и по клиентам |
| **Скалярные** (Scalar) | `total_requests` | Перезаписываются при каждом сборе |

## Страницы веб-интерфейса

- **`/`** — Главная: агрегированные метрики по пулам + список клиентов.
- **`/clients/{id}`** — Страница клиента: имя, список его джобов с `workload_full`/`parallel_factor`.
- **`/jobs/{id}`** — Страница джоба: поля из БД, конфиг, все метрики с интерактивными графиками.
- **`/pools/{pool}`** — Страница пула: все джобы пула, усреднённые и индивидуальные метрики.

### Управление графиками

На страницах с графиками (джоб, пул, главная) доступны единые элементы управления:

- **Временной диапазон** (От / До)
- **Интервал агрегации**: секунда / минута / час / день
- **Функция агрегации**: среднее / медиана / минимум / максимум

## Структура проекта

```
metrics_server/
├── main.py                  # Точка входа
├── mock_data.py             # Скрипт заполнения моковыми данными
├── config.yaml              # Конфигурация (production)
├── config.debug.yaml        # Конфигурация (debug-режим)
├── requirements.txt
└── app/
    ├── config.py            # Загрузка конфига
    ├── database.py          # Подключение к БД (scheduler + metrics)
    ├── models.py            # SQLAlchemy-модели для metrics_db
    ├── scheduler_client.py  # HTTP-клиент для планировщика
    ├── collector.py         # Периодический сбор метрик
    ├── routes/
    │   ├── api.py           # JSON API для данных графиков
    │   ├── index.py         # Главная страница
    │   ├── clients.py       # Страница клиента
    │   ├── jobs.py          # Страница джоба
    │   └── pools.py         # Страница пула
    └── templates/
        ├── base.html
        ├── index.html
        ├── client.html
        ├── job.html
        └── pool.html
```

## Установка и запуск

```bash
pip install -r requirements.txt
```

### Production-режим

```bash
python main.py --config config.yaml
```

Каждые `collection.interval_seconds` секунд сервис обращается к `/jobs/stats` планировщика и сохраняет метрики.

### Debug-режим

```bash
python main.py --config config.debug.yaml
```

В debug-режиме:
- Периодический сбор метрик **отключён**.
- Запросы к `/jobs/config/{job_id}` **замоканы** (возвращают фиктивный конфиг).

### Заполнение тестовыми данными

```bash
python mock_data.py --config config.yaml
```

Скрипт создаёт моковых клиентов, джобы и метрики за последние 7 дней в обеих базах данных (scheduler_db и metrics_db).

## Конфигурация

Конфиг в формате YAML. Пример `config.yaml`:

```yaml
scheduler:
  url: "http://localhost:8080"

scheduler_db:
  url: "postgresql://postgres:postgres@localhost:5432/scheduler_db"

metrics_db:
  url: "postgresql://postgres:postgres@localhost:5432/metrics_db"

collection:
  interval_seconds: 30

server:
  host: "0.0.0.0"
  port: 8000

debug: false
```

### Параметры

| Параметр | Описание | По умолчанию |
|----------|----------|--------------|
| `scheduler.url` | URL планировщика | — |
| `scheduler_db.url` | DSN PostgreSQL планировщика (read-only) | — |
| `metrics_db.url` | DSN PostgreSQL метрик (read-write) | — |
| `collection.interval_seconds` | Интервал сбора метрик (секунды) | `30` |
| `server.host` | Адрес сервера | `0.0.0.0` |
| `server.port` | Порт сервера | `8000` |
| `debug` | Debug-режим | `false` |

## Зависимости от планировщика

Сервис читает из PostgreSQL планировщика (таблицы `jobs`, `clients`, `clients_jobs`) и обращается к двум HTTP-ручкам:

| Ручка | Назначение |
|-------|------------|
| `GET /jobs/stats` | Метрики всех живых джобов (`map<job_id, JobAllStats>`) |
| `GET /jobs/config/{job_id}` | Конфиг джоба (`JobConfig`) — в debug замокан |
