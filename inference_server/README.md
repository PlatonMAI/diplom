# Inference Server

gRPC-сервер для инференса ONNX-моделей с поддержкой батчинга, приоритетной очереди и сбора латентности.

## Содержание

- [Архитектура](#архитектура)
- [Быстрый старт](#быстрый-старт)
- [Конфигурация](#конфигурация)
- [gRPC API](#grpc-api)
- [HTTP API](#http-api)
  - [GET /ping](#get-ping)
  - [POST /abort](#post-abort)
  - [GET /stats](#get-stats)
  - [GET /config](#get-config)
- [Алгоритмы планирования очереди](#алгоритмы-планирования-очереди)
- [Батчинг](#батчинг)
- [Параллельный инференс и GIL](#параллельный-инференс-и-gil)
- [Статистика](#статистика)
- [Сборка исполняемого файла](#сборка-исполняемого-файла)
- [Структура проекта](#структура-проекта)

---

## Архитектура

```
                        ┌──────────────────────────────────────┐
 gRPC clients           │            Inference Server           │
                        │                                       │
 client_A ─────────────►│  gRPC :50051   ──►  Priority Queue   │
 client_B ─────────────►│  (InferenceServicer)    (bounded)    │
 client_C ─────────────►│                          │           │
                        │                          ▼           │
 HTTP tools             │  HTTP :8080    ──►  Scheduler        │
  /ping  ───────────────►│                    (FIFO /          │
  /abort ───────────────►│                     Weighted)       │
  /stats ───────────────►│                          │           │
                        │                          ▼           │
                        │               ┌──────────────────┐   │
                        │               │  Worker 0        │   │
                        │               │  (OrtSession 0)  │   │
                        │               ├──────────────────┤   │
                        │               │  Worker 1        │   │
                        │               │  (OrtSession 1)  │   │
                        │               └──────────────────┘   │
                        │                    GPU / CPU          │
                        └──────────────────────────────────────┘
```

Каждый входящий gRPC-запрос помещается в приоритетную очередь. Один или несколько воркеров (по одному на реплику модели) читают из очереди, формируют батч и запускают `onnxruntime.InferenceSession.run()` в отдельном потоке. Результаты возвращаются клиенту через `asyncio.Future`. Весь сетевой слой (gRPC + HTTP) работает в одном asyncio event loop.

---

## Быстрый старт

### Зависимости

```bash
pip install -r requirements.txt
# onnxruntime-gpu требует совместимые CUDA-драйверы
```

### Генерация gRPC-стабов

```bash
bash generate_proto.sh
# Создаёт inference_pb2.py и inference_pb2_grpc.py рядом с server.py
```

### Запуск

```bash
# Положить рядом static_config.yaml (см. раздел «Конфигурация»)
python3 server.py
```

При старте сервер:
1. Читает и валидирует `static_config.yaml`. При ошибке выводит диагностику и завершается.
2. Загружает `config.replicas` копий ONNX-модели через `onnxruntime-gpu` (с откатом на CPU, если GPU недоступен).
3. Запускает gRPC-сервер и HTTP-сервер.
4. Принимает `SIGINT` / `SIGTERM` для graceful-shutdown.

Пример вывода при успешном старте:

```
2026-04-28T01:52:00 INFO     config      Config loaded: model=model.onnx replicas=2 batch_size=8 scheduler=weighted_priority
2026-04-28T01:52:01 INFO     engine      Session 0 loaded on CUDAExecutionProvider
2026-04-28T01:52:01 INFO     engine      Session 1 loaded on CUDAExecutionProvider
2026-04-28T01:52:01 INFO     engine      Model batching: True | effective batch_size=8
2026-04-28T01:52:01 INFO     engine      Started 2 inference worker(s)
2026-04-28T01:52:01 INFO     __main__    gRPC server listening on port 50051
2026-04-28T01:52:01 INFO     http_service HTTP server listening on http://0.0.0.0:8080
2026-04-28T01:52:01 INFO     __main__    Server is ready.
```

---

## Конфигурация

Сервер читает файл `static_config.yaml` из текущей рабочей директории. Все неизвестные поля запрещены — при наличии опечатки сервер откажется запускаться.

### Полный пример

```yaml
# Обязательные поля
model_path: /models/resnet50.onnx   # абсолютный или относительный путь к .onnx файлу

# Инференс
replicas: 2                          # количество копий модели (≥ 1)
batch_size: 8                        # макс. размер батча (применяется только если модель поддерживает батчинг)
batch_time_window_ms: 50             # ждать не дольше этого времени для добора батча (мс, ≥ 0)

# Очередь
queue_size: 200                      # максимальное число запросов в очереди (≥ 1)
scheduler_mode: weighted_priority    # алгоритм планирования: fifo | weighted_priority

# Сетевые порты
grpc_port: 50051
http_port: 8080

# Приоритеты клиентов (необязательно)
clients:
  heavy_client:
    weight: 4       # получает в 4 раза больше слотов, чем клиент с weight=1
  normal_client:
    weight: 1
  # Клиенты, не перечисленные здесь, получают weight=1 по умолчанию
```

### Справка по полям

Все поля **обязательны**, кроме `clients` (по умолчанию пустой словарь).

| Поле | Тип | Описание |
|---|---|---|
| `model_path` | string | Путь к файлу модели в формате ONNX. Проверяется при старте. |
| `replicas` | int ≥ 1 | Число параллельных копий модели. Каждая копия — отдельная `InferenceSession` и отдельный воркер-поток. |
| `batch_size` | int ≥ 1 | Максимальный размер батча. Игнорируется, если первое измерение входного тензора модели фиксировано. |
| `batch_time_window_ms` | int ≥ 0 | Воркер ждёт не дольше этого времени, добирая батч до `batch_size`. После истечения — отправляет что есть. |
| `queue_size` | int ≥ 1 | Ёмкость очереди в запросах. При превышении — ответ `RESOURCE_EXHAUSTED` (429-эквивалент в gRPC). |
| `scheduler_mode` | string | Алгоритм выбора следующего запроса из очереди. Допустимые значения: `fifo`, `weighted_priority`. |
| `grpc_port` | int 1–65535 | Порт gRPC-сервера. |
| `http_port` | int 1–65535 | Порт HTTP-сервера. |
| `clients` | dict | Необязательное. Веса клиентов для `weighted_priority`. Клиенты без записи получают `weight=1`. |
| `clients.<name>.weight` | int > 0 | Вес клиента для алгоритма `weighted_priority`. |

---

## gRPC API

Proto-файл: [proto/inference.proto](proto/inference.proto)

### Сервис

```protobuf
service InferenceService {
  rpc Inference(InferenceRequest) returns (InferenceResponse);
}
```

### Типы данных тензоров

```protobuf
enum DType {
  FLOAT32 = 0;
  FLOAT64 = 1;
  INT32   = 2;
  INT64   = 3;
  INT16   = 4;
  INT8    = 5;
  UINT8   = 6;
  BOOL    = 7;
  FLOAT16 = 8;
}
```

### Структура тензора

```protobuf
message Tensor {
  string         name  = 1;  // имя тензора (должно совпадать с входом/выходом модели)
  DType          dtype = 2;  // тип элементов
  repeated int64 shape = 3;  // размерности, например [1, 3, 224, 224]
  bytes          data  = 4;  // сырые байты в little-endian порядке, row-major (C-order)
}
```

**Кодирование `data`:** содержимое тензора сериализуется как `numpy_array.tobytes()` — стандартный C-order, little-endian. Размер в байтах должен быть равен `∏(shape) × sizeof(dtype)`.

### Метод `Inference`

#### Запрос — `InferenceRequest`

```protobuf
message InferenceRequest {
  string          client_name = 1;  // идентификатор клиента (используется для приоритизации)
  repeated Tensor inputs      = 2;  // входные тензоры
}
```

| Поле | Обязательность | Описание |
|---|---|---|
| `client_name` | Нет | Произвольная строка. Если пустая — считается `"unknown"`. Используется для выбора веса в `weighted_priority` и группировки статистики. |
| `inputs` | Да | Список тензоров. Имена и формы должны соответствовать входам ONNX-модели. Батчевое измерение (если есть) всегда равно **1** — сервер сам формирует батчи из нескольких запросов. |

#### Ответ — `InferenceResponse`

```protobuf
message InferenceResponse {
  repeated Tensor outputs = 1;
}
```

Содержит все выходные тензоры модели. Имена соответствуют выходам ONNX-модели. Если модель запускалась в батчевом режиме, каждый клиент получает только свой срез батча (батчевое измерение = 1).

`outputs` является `repeated` (список), потому что ONNX-модель может возвращать несколько тензоров одновременно — это штатная возможность формата. Типичные примеры:

| Тип модели | Выходные тензоры |
|---|---|
| Классификатор | `logits [1, num_classes]` |
| Детектор объектов (YOLO и др.) | `boxes [N, 4]`, `scores [N]`, `labels [N]` |
| Энкодер с aux-выходами | основное представление + промежуточные слои |
| Sequence-to-sequence | предсказание + hidden state для следующего шага |

Число и имена выходных тензоров определяются самой моделью; сервер возвращает их все без фильтрации.

#### gRPC-коды ошибок

| Код | Значение |
|---|---|
| `OK` (0) | Инференс успешно выполнен. |
| `INVALID_ARGUMENT` (3) | Некорректный входной тензор (неверный dtype, несоответствие shape и длины `data`). |
| `RESOURCE_EXHAUSTED` (8) | Очередь заполнена (`queue_size` запросов уже ожидают). Клиент должен повторить запрос позже. |
| `INTERNAL` (13) | Внутренняя ошибка при выполнении инференса (ошибка в самой модели, OOM и т.п.). |
| `CANCELLED` (1) | Клиент отключился во время ожидания в очереди. |

### Пример клиента на Python

```python
import grpc
import numpy as np
import inference_pb2
import inference_pb2_grpc

channel = grpc.insecure_channel("localhost:50051")
stub = inference_pb2_grpc.InferenceServiceStub(channel)

image = np.random.rand(1, 3, 224, 224).astype(np.float32)

request = inference_pb2.InferenceRequest(
    client_name="my_service",
    inputs=[
        inference_pb2.Tensor(
            name="input",
            dtype=inference_pb2.FLOAT32,
            shape=list(image.shape),
            data=image.tobytes(),
        )
    ],
)

response = stub.Inference(request)

for tensor in response.outputs:
    dtype = {0: np.float32, 1: np.float64, 2: np.int32, 3: np.int64,
             8: np.float16}.get(tensor.dtype, np.float32)
    array = np.frombuffer(tensor.data, dtype=dtype).reshape(tensor.shape)
    print(f"{tensor.name}: shape={array.shape}, dtype={array.dtype}")
```

---

## HTTP API

HTTP-сервер слушает на порту `http_port` (по умолчанию `8080`).

---

### `GET /ping`

Проверка работоспособности сервера (health check).

**Запрос:** тело отсутствует.

**Ответ:**

| Код | Тело | Описание |
|---|---|---|
| `200 OK` | `pong` | Сервер работает. |

**Пример:**
```bash
curl http://localhost:8080/ping
# pong
```

---

### `POST /abort`

Немедленное завершение процесса сервера. Прерывает выполнение даже во время активного инференса (использует `os._exit(0)` с задержкой 50 мс — достаточно для отправки ответа).

**Запрос:** тело отсутствует.

**Ответ:**

| Код | Тело | Описание |
|---|---|---|
| `200 OK` | `Aborting` | Ответ отправлен, процесс завершится через ~50 мс. |

**Пример:**
```bash
curl -X POST http://localhost:8080/abort
# Aborting
```

> **Внимание:** запросы, находящиеся в очереди или на инференсе, будут прерваны без ответа клиентам.

---

### `GET /stats`

Статистика латентности за последние 10 000 обработанных запросов.

**Запрос:** тело отсутствует.

**Ответ:** `200 OK`, `Content-Type: application/json`

#### Схема ответа

```json
{
  "uptime_seconds": 3742.18,
  "queue_size_current": 3,
  "total_requests": 1500,
  "global": {
    "queue_wait_ms": {
      "p50": 1.23,
      "p75": 3.45,
      "p90": 8.12,
      "p95": 15.60,
      "p99": 42.30
    },
    "inference_ms": {
      "p50": 12.10,
      "p75": 13.50,
      "p90": 14.80,
      "p95": 16.20,
      "p99": 22.40
    }
  },
  "clients": {
    "heavy_client": {
      "requests": 1000,
      "queue_wait_ms": {
        "p50": 0.80,
        "p75": 1.20,
        "p90": 2.10,
        "p95": 3.50,
        "p99": 8.00
      },
      "inference_ms": {
        "p50": 12.00,
        "p75": 13.20,
        "p90": 14.50,
        "p95": 15.80,
        "p99": 20.10
      }
    },
    "normal_client": {
      "requests": 500,
      "queue_wait_ms": { "p50": 2.50, "p75": 6.30, "p90": 14.20, "p95": 25.00, "p99": 60.10 },
      "inference_ms": { "p50": 12.20, "p75": 13.80, "p90": 15.10, "p95": 16.50, "p99": 23.00 }
    }
  }
}
```

#### Описание полей

| Поле | Тип | Описание |
|---|---|---|
| `uptime_seconds` | float | Время работы сервера в секундах с момента запуска. |
| `queue_size_current` | int | Текущее число запросов, ожидающих в очереди на момент вызова ручки. |
| `total_requests` | int | Число запросов в скользящем окне (макс. 10 000). |
| `global` | object | Агрегированная статистика по всем клиентам. |
| `global.queue_wait_ms` | object | Время ожидания запроса в очереди (от поступления до начала инференса). |
| `global.inference_ms` | object | Время выполнения инференса (только GPU/CPU, без учёта очереди). При батчинге — время одного запроса, то есть `суммарное_время_батча / размер_батча`. |
| `clients.<name>` | object | Та же статистика для конкретного клиента. `null` в перцентилях означает отсутствие данных. |

Значение перцентиля `null` означает, что для данного клиента/метрики нет наблюдений в текущем окне.

**Пример:**
```bash
curl -s http://localhost:8080/stats | python3 -m json.tool
```

---

### `GET /config`

Возвращает текущую конфигурацию сервера в том виде, в каком она была загружена и провалидирована при старте.

**Запрос:** тело отсутствует.

**Ответ:** `200 OK`, `Content-Type: application/json`

#### Пример ответа

```json
{
  "model_path": "/models/resnet50.onnx",
  "replicas": 2,
  "batch_size": 8,
  "batch_time_window_ms": 50.0,
  "queue_size": 200,
  "scheduler_mode": "weighted_priority",
  "grpc_port": 50051,
  "http_port": 8080,
  "clients": {
    "heavy_client": {
      "weight": 4
    },
    "normal_client": {
      "weight": 1
    }
  }
}
```

Структура ответа повторяет схему `static_config.yaml` (см. раздел [Конфигурация](#конфигурация)).

**Пример:**
```bash
curl -s http://localhost:8080/config | python3 -m json.tool
```

---

## Алгоритмы планирования очереди

Алгоритм задаётся полем `scheduler_mode` в конфигурации.

### `fifo` (по умолчанию)

Запросы обрабатываются строго в порядке поступления. Поле `weight` у клиентов игнорируется. Подходит для однородной нагрузки, когда все клиенты равнозначны.

### `weighted_priority`

Реализует **Stride Scheduling** (планирование с виртуальным временем завершения). Каждому клиенту назначается *stride* = `1 / weight`. Запрос клиента получает ключ приоритета равный его *virtual finish time* (VFT):

```
VFT_new = VFT_client + stride
```

Для нового клиента (первый запрос) `VFT_client` инициализируется значением `VFT_global` — минимумом по VFT всех уже известных клиентов. Это позволяет новому клиенту войти в очередь на текущем уровне, не получая ни незаслуженного приоритета (старт с нуля), ни штрафа (старт в хвосте).

Воркер всегда берёт запрос с наименьшим VFT. Клиент с весом `W` получает ровно в `W` раз больше слотов обработки, чем клиент с весом 1.

**Пример:** если `heavy_client` имеет `weight=4`, а `light_client` имеет `weight=1`, то на каждые 5 обработанных запросов 4 будут принадлежать `heavy_client` и 1 — `light_client`.

Клиенты, не указанные в секции `clients`, получают `weight=1`.

---

## Батчинг

Сервер автоматически определяет, поддерживает ли модель батчинг, проверяя первое измерение первого входного тензора:

- **Динамическое** (значение `None`, `-1` или символьная строка, например `"batch_size"`) → батчинг включён.
- **Фиксированное** (конкретное число) → батчинг отключён, каждый запрос обрабатывается отдельно.

### Логика воркера при батчинге

1. Воркер блокируется на очереди и ждёт первого запроса.
2. Получив первый запрос, пытается добрать ещё запросы до `batch_size` штук в течение `batch_time_window_ms` мс.
3. Срабатывает то, что произойдёт раньше: набрался полный батч **или** истёк тайм-аут.
4. Входные тензоры склеиваются по нулевому (батчевому) измерению, выполняется один вызов `session.run()`.
5. Выходные тензоры нарезаются обратно по запросам, каждый клиент получает свой срез `[i:i+1]`.

При `replicas > 1` каждый воркер независимо читает из общей очереди, что обеспечивает параллельный инференс.

> При `batch_size=1` или при модели без динамического батчевого измерения каждый запрос всегда выполняется отдельно.

---

## Параллельный инференс и GIL

Python имеет GIL (Global Interpreter Lock), который не позволяет нескольким потокам одновременно исполнять Python-байткод. Тем не менее параллельный инференс нескольких реплик работает корректно — по следующим причинам.

### Почему GIL не мешает

`onnxruntime` — это C++-библиотека. Во время вызова `session.run()` она явно освобождает GIL через механизм CPython (`Py_BEGIN_ALLOW_THREADS`). Пока один поток выполняет инференс внутри C++-кода onnxruntime, GIL свободен, и другие потоки могут параллельно запускать свои `session.run()`. Ограничение GIL касается только исполнения Python-кода, но не нативных C/C++-расширений, которые явно его снимают.

### Как это реализовано в коде

```
asyncio event loop (1 поток)
  │
  ├─ worker-0 coroutine  ──►  run_in_executor ──►  thread-0: session[0].run()  ──►  GPU stream 0
  ├─ worker-1 coroutine  ──►  run_in_executor ──►  thread-1: session[1].run()  ──►  GPU stream 1
  └─ (принимает новые gRPC-запросы пока идёт инференс)
```

Каждый воркер отправляет вызов `_run_session` в `ThreadPoolExecutor` через `await loop.run_in_executor()`. Это даёт два эффекта одновременно:

1. **Разблокирует event loop** — asyncio продолжает принимать и ставить в очередь новые gRPC-запросы, пока предыдущие батчи считаются на GPU.
2. **Позволяет реальный параллелизм** — потоки в пуле исполняют `session.run()` одновременно, так как onnxruntime снимает GIL на время C++-вычислений.

### Ограничения при одном GPU

Несколько `InferenceSession` используют разные CUDA-стримы, но **один GPU** решает сам — исполнять их параллельно или последовательно. На практике:

- если GPU **не загружен полностью** одним батчем, несколько стримов могут выполняться одновременно;
- если GPU **загружен полностью**, операции из разных стримов встают в очередь на стороне CUDA.

Поэтому при одном GPU `replicas > 1` полезен в первую очередь для **моделей с маленькими батчами**, которые не утилизируют GPU целиком. Для тяжёлых моделей с большими батчами один воркер с `replicas=1` и большим `batch_size` обычно эффективнее.

---

## Статистика

Сервер хранит в памяти кольцевой буфер на **10 000** последних записей. Каждая запись содержит:

- `client_name` — идентификатор клиента из запроса;
- `queue_wait_ms` — время от постановки в очередь до момента, когда воркер взял запрос в работу;
- `inference_ms` — время выполнения `session.run()` (для батчей — делится на размер батча).

Перцентили вычисляются по numpy при каждом обращении к `/stats`.

---

## Сборка исполняемого файла

Скрипт `build.sh` поддерживает два режима и принимает обязательный аргумент:

```bash
bash build.sh cpu   # сборка с onnxruntime (CPU-only)
bash build.sh gpu   # сборка с onnxruntime-gpu (CUDA)
```

Результирующие бинарники называются `dist/inference_server_cpu` и `dist/inference_server_gpu` соответственно.

### Проверки перед сборкой

Скрипт завершается с ошибкой (ненулевой код возврата), если:

- любая из общих зависимостей (`grpcio`, `aiohttp`, `pydantic`, `PyYAML`, `numpy`, `appdirs`, `setuptools`, `pyinstaller`) не установлена — все недостающие пакеты перечислются сразу с готовой командой `pip install`;
- `onnxruntime` не установлен на сборочной машине;
- выбран режим `gpu`, но установлен CPU-only пакет `onnxruntime` вместо `onnxruntime-gpu` (проверяется наличием `CUDAExecutionProvider` в скомпилированных провайдерах — GPU на сборочной машине при этом не требуется);
- PyInstaller завершился, но файл бинарника не появился.

Примеры сообщений об ошибках:

```
ERROR: The following packages are not installed on the build machine:
         - grpcio
         - PyYAML

       Install all at once: pip install grpcio PyYAML
```

```
ERROR: onnxruntime is not installed on the build machine.
       Install: pip install onnxruntime-gpu
```

```
ERROR: GPU build requested but the installed onnxruntime does not
       include CUDAExecutionProvider.
       The CPU-only 'onnxruntime' package appears to be installed instead.
       Fix: pip uninstall onnxruntime && pip install onnxruntime-gpu
```

### Подготовка сборочной машины

```bash
# CPU-сборка:
pip install onnxruntime

# GPU-сборка (GPU на сборочной машине не обязателен — достаточно пакета):
pip install onnxruntime-gpu

# Общие зависимости сборки:
pip install grpcio grpcio-tools aiohttp pydantic PyYAML numpy pyinstaller appdirs
```

### Требования к целевой машине

**Python и onnxruntime устанавливать не нужно** — они упакованы внутрь бинарника PyInstaller.

Необходимо наличие:

| Компонент | Зачем |
|---|---|
| NVIDIA GPU драйвер | без него GPU недоступен |
| CUDA Runtime (`libcudart.so`) | onnxruntime-gpu грузит её динамически в рантайме |
| cuDNN (`libcudnn.so`) | используется onnxruntime для оптимизированных convolution-ядер |

Версии CUDA Runtime и cuDNN должны совпадать по мажорной версии с теми, что были установлены на **сборочной** машине. Узнать версию CUDA при сборке:

```bash
python3 -c "import onnxruntime; print(onnxruntime.__version__)"
nvcc --version   # или: cat /usr/local/cuda/version.txt
```

#### Установка CUDA Runtime на Ubuntu (без компилятора, только библиотеки)

```bash
# Определить нужную версию (например, 12.x):
# https://onnxruntime.ai/docs/execution-providers/CUDA-ExecutionProvider.html

# Добавить репозиторий NVIDIA (один раз):
wget https://developer.download.nvidia.com/compute/cuda/repos/ubuntu2204/x86_64/cuda-keyring_1.1-1_all.deb
sudo dpkg -i cuda-keyring_1.1-1_all.deb
sudo apt-get update

# Установить только runtime-библиотеки (без ~4 ГБ компилятора):
sudo apt-get install -y cuda-cudart-12-4 libcublas-12-4 libcufft-12-4 \
                        libcurand-12-4 libcusolver-12-4 libcusparse-12-4

# cuDNN (версию уточнить на developer.nvidia.com/cudnn):
sudo apt-get install -y libcudnn9-cuda-12
```

> Если на машине уже установлен полный CUDA Toolkit (`nvidia-cuda-toolkit`) или драйвер поставлялся с CUDA, то Runtime-библиотеки уже присутствуют — дополнительная установка не нужна. Проверить: `ldconfig -p | grep libcudart`.

### Запуск бинарника

Бинарник не содержит файл модели и конфигурацию — их нужно предоставить отдельно:

```bash
cp dist/inference_server /deploy/
cp static_config.yaml   /deploy/
# файл модели уже должен быть по пути, указанному в model_path
cd /deploy && ./inference_server
```

---

## Структура проекта

```
inference_server/
├── server.py               # точка входа: инициализация, запуск gRPC + HTTP
├── config.py               # Pydantic-схема конфигурации, загрузчик
├── engine.py               # ONNX InferenceSession pool, батчинг, воркеры
├── scheduler.py            # PriorityQueue, FIFOScheduler, WeightedPriorityScheduler
├── grpc_service.py         # gRPC-сервис: декодирование тензоров, постановка в очередь
├── http_service.py         # HTTP-ручки: /ping, /abort, /stats, /config
├── stats.py                # кольцевой буфер, вычисление перцентилей
├── proto/
│   └── inference.proto     # определение gRPC API
├── inference_pb2.py        # ← генерируется скриптом generate_proto.sh
├── inference_pb2_grpc.py   # ← генерируется скриптом generate_proto.sh
├── generate_proto.sh       # генерация Python gRPC-стабов из .proto
├── build.sh                # сборка исполняемого файла
├── requirements.txt        # Python-зависимости
└── dist/
    └── inference_server    # ← собранный бинарник (после build.sh)
```
