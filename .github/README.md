# GitHub Actions для `windows-nohup`

В каталоге `.github/workflows` находятся CI/CD-пайплайны, которые:

* собирают `winnohup.exe` под Windows (mingw-w64 в Docker),
* запускают unit- и интеграционные тесты,
* упаковывают артефакт в ZIP,
* создают GitHub Release при появлении тега `vX.Y.Z`.

---

## Что делает каждый workflow

### `pipeline.yml` - основной workflow

Запускается при push, PR, теге и вручную.
Определяет версию и последовательно вызывает:

* **`build.yml`** - сборка + unit-тесты + ZIP,
* **`tests.yml`** - интеграционные тесты на Windows,
* **`release.yml`** - релиз (только если запущено по тегу `vX.Y.Z`).

При PR выполняются только сборка и тесты.

---

### `build.yml` - сборка и unit-тесты

Работает внутри Docker-контейнера `winnohup-builder`.

Выполняет:

```
make distclean
make test-unit VERSION=<version>
make package   VERSION=<version> ARCH=amd64
```

Результат:
`dist/winnohup-<version>-windows-amd64.zip`.

---

### `tests.yml` - интеграционные тесты

* Запускается на `windows-latest`.
* Скачивает ZIP-артефакт из сборки.
* Распаковывает в `bin/`.
* Выполняет PowerShell-тест:

```
tests/test_basic.ps1 -BinPath bin
```

---

### `release.yml` - GitHub Release

Работает только для тегов вида `vX.Y.Z`.

Делает:

1. Скачивает ZIP-артефакт.
2. Находит нужную секцию в `CHANGELOG.md`.
3. Создаёт Release:

   * `tag_name = vX.Y.Z`,
   * `body =` текст из changelog,
   * добавляет ZIP-файл.

---

## Прошивка версии

Версия попадает в бинарник через макрос:

```c
#ifndef WINNOHUP_VERSION
#define WINNOHUP_VERSION "dev"
#endif
```

Makefile подставляет версию при сборке:

```make
CFLAGS += -DWINNOHUP_VERSION=\"$(VERSION)\"
```
