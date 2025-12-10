# winnohup (windows-nohup) - лёгкий аналог GNU nohup для Windows

Утилита `winnohup` запускает команду так, чтобы она продолжала работать после закрытия консоли и сохраняла вывод в файл вывода по-умолчанию `nohup.out` (или в файл, указанный пользователем с помощью `>`). Поддерживает **cmd** и **PowerShell**. Поведение максимально совместимо с **GNU nohup** там, где это применимо в Windows.

## Коротко о работе утилиты

- Если `stdin` - терминал, он заменяется на `NUL` (без ожидания ввода).
- Если `stdout` - терминал, вывод команды перенаправляется в `nohup.out` (или в `%USERPROFILE%\\nohup.out`, если первый путь недоступен).
- Если `stderr` - терминал, он перенаправляется туда же, куда `stdout`.
- Если `stdout` уже перенаправлен (например `> file`), `winnohup` не создаёт `nohup.out` и не меняет файл назначения.
- Флаг `--force-nohup-out` - принудительно отправляет вывод в `nohup.out`, игнорируя перенаправления пользователя.
- PID запущенного процесса печатается только числом (без лишнего текста).

## Возможности

- Совместима с **cmd** и **PowerShell**.
- Лёгкая и портативная: небольшой исполняемый файл, один исходник в `src/winnohup.c`.

## Установка и сборка

- Локальная сборка (MSYS2 / MinGW):

```sh
make
```

- Сборка через Docker:

```sh
make docker-build
```

## Примеры использования

- Классический режим (stdout - консоль - `nohup.out`):

```powershell
winnohup ping google.com -t
```

  Результат: PID выводится в консоль, вывод `ping` - в `nohup.out`.

- Перенаправление вывода в файл (пользовательский файл):

```powershell
winnohup ping google.com -t > ping.log 2>&1
```

  Результат: PID и вывод команды - в `ping.log`. `nohup.out` не создаётся.

- Запуск через оболочку (чтобы использовать встроенные команды или последовательность команд):

```powershell
winnohup cmd /c "echo hello & ping google.com -n 3"
```

  Результат: PID процесса `cmd` выводится в консоль; вывод команд внутри - в `nohup.out` (если не перенаправлено).

- Принудительный режим вывода в `nohup.out`:

```powershell
winnohup --force-nohup-out ping google.com -n 5
```

  Даже если пользователь сделал `> my.log`, вывод команды будет направлен в `nohup.out`, а PID - в `my.log`.

## Типичные ошибки и как их избежать

- Не передавайте всю команду как одну строку в кавычках:

**Неправильно**:

```powershell
winnohup "ping google.com -t"
```

  PowerShell передаёт это как одно значение - Windows будет искать файл с таким именем.

  **Правильно**:

```powershell
winnohup ping google.com -t
winnohup cmd /c "ping google.com -t"
```

- Не помещайте оператор `>` внутрь кавычек, если хотите, чтобы оболочка обработала перенаправление:

**Неправильно**:

```powershell
winnohup "ping google.com -t > out.log"
```

**Правильно**:

```powershell
winnohup ping google.com -t > out.log
```

- Встроенные команды (builtin) оболочки, например `echo`, не являются отдельными исполняемыми файлами - используйте `cmd /c` для их выполнения через `winnohup`:

```powershell
winnohup cmd /c "echo hello"
```

## Структура проекта

```text
winnohup/
├─ src/
│  ├─ winnohup.c           # main() и логика запуска процесса
│  └─ winnohup_internal.c  # внутренние функции (wh_*)
│     winnohup_internal.h
├─ tests/
│  ├─ minunit.h            # минималистичный фреймворк для юнит-тестов C
│  ├─ test_unit.c          # юнит-тесты внутренних функций
│  └─ test_basic.ps1       # интеграционные тесты (PowerShell/pwsh)
├─ bin/
│  ├─ winnohup.exe         # собранный бинарник
│  └─ tests_unit.exe       # бинарь юнит-тестов
├─ Makefile                # локальная сборка, сборка в Docker, тесты
├─ Dockerfile              # образ winnohup-builder для сборки
├─ README.md               # описание проекта
├─ CHANGELOG.md            # история изменений
└─ LICENSE                 # MIT License
```

## Лицензия

MIT License.
