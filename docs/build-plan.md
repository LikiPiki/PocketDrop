# PocketDrop: сборки для разных ридеров

Выбор ZIP по модели: [Русский](../README.md#скачать) · [English](../README.en.md#download).

## Решение

У нас одно приложение. Отдельный исполняемый файл нужен, когда отличается способ запуска бинарника (ABI, загрузчик, обязательные системные библиотеки или инструкции CPU). Диагональ, цветность, ориентация и язык сами по себе не требуют отдельного файла.

Оба архива содержат `PocketDrop.app` и `LICENSE`. Устанавливать нужно только один файл `PocketDrop.app` в `applications/`. Сервер, запись книг, браузерный интерфейс и макет экрана общие.

## Firmware

PocketDrop проверен на **Era Lite (PB710)**. Версии прошивок в таблице сверяли при подготовке v0.2.2. Это ориентиры, а не минимальные требования. Буквы показывают, как выбрана сборка: **A** — сверены загрузчик и зависимости приложения с библиотеками прошивки, **B** — сборка подобрана по платформе и SDK, **C** — экспериментальная сборка по данным о загрузчике и платформе.

PocketDrop has been tested on the **Era Lite (PB710)**. Firmware versions were recorded for v0.2.2 as reference points, not minimum requirements. The letters describe how we selected each build: **A** = loader and application dependencies checked against firmware libraries, **B** = candidate based on platform and SDK, **C** = experimental build based on loader and platform information.

| Model | Code | Reference firmware | Build | Evidence |
|---|---|---|---|---|
| Era Lite | PB710 | [6.11.2124](https://pocketbook.ch/front-api/api/en-ch/product?product_id=2578) | Standard | A |
| Era | PB700 | [6.10.3209](https://pocketbook.ch/front-api/api/en-ch/product?product_id=1720) | Standard | A |
| Era Color | PB700K3 | [6.10.2359](https://pocketbook.ch/front-api/api/en-ch/product?product_id=2349) | Standard | A |
| InkPad X | PB1040 | [6.8.4083](https://pocketbook.ch/front-api/api/en-ch/product?product_id=761) | Standard | A |
| Touch Lux 5 | PB628 | [6.9.988](https://pocketbook.ch/front-api/api/en-ch/product?product_id=1334) | Standard | A |
| InkPad Lite | PB970 | [6.8.4644](https://pocketbook.ch/front-api/api/en-ch/product?product_id=1554) | Standard | B |
| InkPad 3 | PB740 | [6.8.4473](https://pocketbook.ch/front-api/api/en-ch/product?product_id=2) | Standard | B |
| InkPad 4 | PB743G | [6.11.1683](https://pocketbook.ch/front-api/api/en-ch/product?product_id=1915) | Standard | B |
| InkPad Color | PB741 | [6.8.4079](https://pocketbook.ch/front-api/api/en-ch/product?product_id=1463) | Standard | B |
| InkPad Color 2 | PB743C | [6.8.3140](https://pocketbook.ch/front-api/api/en-ch/product?product_id=1941) | Standard | B |
| InkPad Color 3 | PB743K3 | [6.10.2854](https://pocketbook.ch/front-api/api/en-ch/product?product_id=2256) | Standard | B |
| Verse Lite | PB619 | [6.11.2022](https://pocketbook.ch/front-api/api/en-ch/product?product_id=2504) | Standard | B |
| Verse | PB629 | [6.11.2020](https://pocketbook.ch/front-api/api/en-ch/product?product_id=2019) | Standard | B |
| Verse Pro | PB634 | [6.10.3425](https://pocketbook.ch/front-api/api/en-ch/product?product_id=2026) | Standard | B |
| Verse Pro Color | PB634K3 | [6.10.2544](https://pocketbook.ch/front-api/api/en-ch/product?product_id=2415) | Standard | B |
| Touch HD 3 | PB632 | [6.11.2001](https://pocketbook.ch/front-api/api/en-ch/product?product_id=3) | Standard | B |
| Color | PB633 | [6.8.2817](https://pocketbook.ch/front-api/api/en-ch/product?product_id=1312) | Standard | B |
| InkPad One | PB1030 | [6.11](https://pocketbook.ch/front-api/api/en-ch/product?product_id=2546) | armhf | C |
| Verta | PB635 | [6.12.1004](https://pocketbook.ch/front-api/api/en-ch/product?product_id=2709) | armhf | C |
| Verta Color | PB635K3 | [6.12.1038](https://pocketbook.ch/front-api/api/en-ch/product?product_id=2710) | armhf | C |
| Q | PB5084 | [7.0.284](https://github.com/koreader/koreader/pull/16664) | armhf | C |

Данные о загрузчике и платформе: [InkPad One](https://github.com/koreader/koreader/issues/15018#issuecomment-5083922337), [Verta и Verta Color](https://github.com/koreader/koreader/blob/f2b9777d223179e4c208c2c845d1c6bf3d11d4f3/frontend/device/pocketbook/device.lua#L771-L790), [InkPad One и Q](https://github.com/koreader/koreader/blob/f2b9777d223179e4c208c2c845d1c6bf3d11d4f3/frontend/device/pocketbook/device.lua#L970-L993). Это данные о типе сборки для устройств, а не отчёты о запуске PocketDrop.

## Performance

Весь PocketDrop v1.0.0 помещается в один файл до **120 КиБ**. В него уже встроена [страница отправки](../web/index.html): **23 068 байт** вместе со стилями, скриптом, логотипом и лицензиями. Браузер загружает её одним запросом с ридера. Внешних запросов нет.

PocketDrop v1.0.0 fits in **one file under 120 KiB**. The reader serves the entire [upload page](../web/index.html) in a single request: **23,068 bytes** including styles, script, logo and licenses. No external requests.

| ZIP в CI | SDK InkView | Загрузчик | Размер `.app` |
|---|---|---|---|
| `PocketDrop.zip` | 6.10 B288 | `/lib/ld-linux.so.3` | 122 812 байт |
| `PocketDrop-armhf.zip` | 6.11 RK3566 | `/lib/ld-linux-armhf.so.3` | 106 784 байта |

Браузер отправляет книги по очереди. [Сервер](../src/server.c) читает до **32 КиБ** за раз и сразу [пишет данные в файл](../src/books.c). Файл размером 512 МиБ не требует 512 МиБ оперативной памяти. Ответ `201 Created` уходит после завершения записи.

The browser sends one book at a time. The [server](../src/server.c) reads up to **32 KiB** at a time and [writes each chunk to disk](../src/books.c). A 512 MiB book doesn’t require 512 MiB of RAM. The server returns `201 Created` after saving the file.

**Замер сервера на Mac, без Wi-Fi.** На Apple M4 Pro (macOS 27.3, `make -B host CFLAGS=-Os`) отправляли файлы на `127.0.0.1`. Медиана 11 запросов `POST /upload` после одного прогрева на каждый размер, от начала запроса до ответа `201`: **1 МиБ — 1,8 мс; 10 МиБ — 9,5 мс; 32 МиБ — 14,3 мс**. Содержимое сверяли после каждого замера. Отдельно передали 512 МиБ и сверили SHA-256. На читалке время зависит от Wi-Fi и скорости записи в её память.

**Mac server benchmark, no Wi-Fi.** On an Apple M4 Pro (macOS 27.3, `make -B host CFLAGS=-Os`) the median time from starting `POST /upload` on `127.0.0.1` to receiving `201` was **1.8 ms for 1 MiB, 9.5 ms for 10 MiB and 14.3 ms for 32 MiB**. We ran one warm-up and 11 timed uploads per size and verified each saved file afterwards. A separate 512 MiB upload passed a SHA-256 check. Actual reader speeds depend on Wi-Fi and storage.

## Сборки v1.0.0

Обе сборки используют общие `src/`, `web/` и `VERSION`. По сравнению с [v0.2.4](https://github.com/LikiPiki/PocketDrop/releases/tag/v0.2.4) загрузчики, библиотеки и импортируемые функции не изменились.

`tools/logo.py` берёт геометрию логотипа из SVG в `web/index.html`. На стартовом экране её рисует `FillArea`. При первом запуске `src/launcher.c` создаёт два 8-битных BMP 100 × 100 в `applications/icons`, сохраняет исходный `view.json` в `view.json.pocketdrop.bak` и меняет только запись PocketDrop в `applications` и ссылку в группе `@General`. Наличие резервной копии защищает от повторной установки, в том числе после ручного сброса в v0.2.3. Уже настроенные ярлыки и значки PB Community Market сохраняются.

На Era Lite (PB710) подтверждено отображение значка после перезагрузки с v0.2.3. Автоматическую установку в v0.2.4 и повторный запуск проверили в симуляторе InkView на копии меню этого ридера.

Проверены [SDK на закреплённой ревизии](https://github.com/ssttevee/libinkview/tree/5206688e8e4f70304629304bddeca32e306f0967/sdk). У B288 6.5/6.7/6.8/6.10, B300 6.8/6.10 и RK3566 6.11 есть все 28 обязательных импортов InkView. `GetWiFiPowerStatus` необязателен. У 5.19 отсутствует `currentLang`. Наличие символов не гарантирует запуск. Для текущего ELF нужны в том числе `GLIBC_2.17` и инструкции выбранного CPU (`cortex_a7`).

Версия прошивки `6.11` сама по себе **не определяет ABI**. Первую подсказку можно получить без установки нового ПО: если есть заведомо работающий на ридере нативный `.app`, выполнить на Mac `file путь/к/приложению.app` и сравнить поле `interpreter` с таблицей. Для скрипта-обёртки или статического ELF этот способ не подходит. Окончательная проверка — запуск именно PocketDrop.

[GitHub Actions](../.github/workflows/build.yml) использует тот же [Dockerfile](../Dockerfile), что и [локальная сборка](../README.md#сборка). Тесты общего сервера выполняются один раз. Zig собирает два ARM-файла с разными SDK, `readelf` проверяет загрузчик каждого перед упаковкой. Перед публикацией сверяем SHA-256 самого `.app`: ZIP может отличаться из-за временных меток.

## Дальше — по результатам проверки на устройствах

1. Проверять каждый релиз на PB710 и второй модели с другим экраном, например PB1040. Для каждой записать `PB-код / прошивка / версия или SHA-256 / результат / ссылка на ZIP`. Проверить запуск, поворот и касания, QR и PIN, кириллицу, дубликат, появление книги в библиотеке, поведение Wi-Fi при выходе, сворачивании и после 180 секунд простоя.
2. На PB1030 или PB635 проверить экспериментальную сборку `armhf` по тому же сценарию. Отдельно проверить частичное обновление экрана, обнаружение Wi-Fi и выключение через `netagent`.
3. Перенести минимальный стенд InkView в `tests/` для проверки разметки, касаний и QR на нескольких разрешениях в RU/EN. Если обнаружатся различия прошивок, изолировать проверки Wi-Fi, `netagent`, сна и индексации в небольшом `pb_platform` без копирования приложения.
