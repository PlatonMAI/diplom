# remote_inference_client

Python-клиент для удалённого инференса ONNX-модели через gRPC.

## Архитектура

```
remote_inference_client/
├── client.py          # Основной класс клиента RemoteInferenceClient
├── main.py            # Пример использования
├── generate_proto.sh  # Скрипт регенерации proto-стабов
├── proto/
│   ├── inference.proto          # Исходный proto-файл (копия из inference_server)
│   ├── inference_pb2.py         # Сгенерированные protobuf-классы
│   ├── inference_pb2.pyi        # Автосгенерированные type stubs (mypy-protobuf)
│   └── inference_pb2_grpc.py    # Сгенерированный gRPC stub
├── requirements.txt
└── README.md
```

## Зависимости

```bash
pip install -r requirements.txt
```

| Пакет          | Версия   | Назначение                              |
|----------------|----------|-----------------------------------------|
| grpcio         | ≥ 1.50   | gRPC runtime                            |
| grpcio-tools   | ≥ 1.50   | Компиляция proto-файлов                 |
| mypy-protobuf  | ≥ 3.0    | Генерация `.pyi` стабов из proto-файлов |
| numpy          | ≥ 1.24   | Представление входных тензоров          |

## Быстрый старт

```python
import numpy as np
from client import RemoteInferenceClient

# Создание клиента (имя используется в gRPC-запросе как client_name)
client = RemoteInferenceClient(client_name="my-service")

# Запрос инференса — входные тензоры передаются как dict[str, np.ndarray]
inputs = {
    "input_ids": np.array([[1, 2, 3, 4]], dtype=np.int64),
    "attention_mask": np.array([[1, 1, 1, 1]], dtype=np.int64),
}
outputs = client.infer(inputs)

# outputs: dict[str, np.ndarray]
for name, tensor in outputs.items():
    print(name, tensor.shape, tensor.dtype)

client.close()
```

### Использование в качестве контекстного менеджера

```python
with RemoteInferenceClient(client_name="my-service") as client:
    outputs = client.infer(inputs)
```

## API

### `RemoteInferenceClient`

#### Атрибуты класса

| Атрибут         | Тип   | По умолчанию      | Описание                    |
|-----------------|-------|-------------------|-----------------------------|
| `GRPC_ENDPOINT` | `str` | `"localhost:50051"` | Адрес gRPC-сервера инференса |

#### `__init__(client_name: str)`

Создаёт клиент и устанавливает gRPC-канал.

- `client_name` — имя клиента, передаётся в поле `client_name` каждого `InferenceRequest`. Используется сервером для идентификации и логирования запросов.

#### `infer(inputs: dict[str, np.ndarray]) -> dict[str, np.ndarray]`

Выполняет синхронный вызов `InferenceService.Inference`.

- `inputs` — словарь `{имя_тензора: numpy_массив}`. Имя тензора должно совпадать с именем входного узла ONNX-модели.
- Возвращает словарь `{имя_тензора: numpy_массив}` выходных тензоров.

Поддерживаемые типы данных numpy → proto:

| numpy dtype   | proto DType |
|---------------|-------------|
| `float32`     | `FLOAT32`   |
| `float64`     | `FLOAT64`   |
| `int32`       | `INT32`     |
| `int64`       | `INT64`     |
| `int16`       | `INT16`     |
| `int8`        | `INT8`      |
| `uint8`       | `UINT8`     |
| `bool_`       | `BOOL`      |
| `float16`     | `FLOAT16`   |

#### `close()`

Закрывает gRPC-канал. Вызывается автоматически при использовании `with`.

## Генерация proto-стабов

Стабы уже сгенерированы и лежат в `proto/`. Если исходный `inference.proto` изменился, пересоздайте их скриптом:

```bash
./generate_proto.sh
```

Скрипт запускает `grpc_tools.protoc` с флагом `--mypy_out`, который через пакет `mypy-protobuf` автоматически генерирует `inference_pb2.pyi` с аннотациями типов. Это позволяет pyright/pylance корректно разрешать атрибуты protobuf-классов без ручного написания стабов.

## Конфигурация

Сейчас `GRPC_ENDPOINT` захардкожен как атрибут класса (`"localhost:50051"`). Чтобы изменить эндпоинт, переопределите его перед созданием клиента:

```python
RemoteInferenceClient.GRPC_ENDPOINT = "inference-host:50051"
client = RemoteInferenceClient("my-service")
```

## Планируемые расширения

- **HTTP-клиент** для взаимодействия со сторонним эндпоинтом (планировщик задач / реестр моделей). Будет добавлен как отдельный канал внутри `RemoteInferenceClient`, не затрагивая существующий gRPC-интерфейс.
- Асинхронный вариант клиента (`asyncio`-совместимый gRPC-stub).
- Настройка эндпоинта через переменные окружения или конфигурационный файл.
