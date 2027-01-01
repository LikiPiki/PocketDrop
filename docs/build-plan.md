# PocketDrop: сборки для разных ридеров

Выбор ZIP по модели: [Русский](../README.md#скачать) · [English](../README.en.md#download).

## Решение

У нас одно приложение. Отдельный исполняемый файл нужен, когда отличается способ запуска бинарника (ABI, загрузчик, обязательные системные библиотеки или инструкции CPU). Диагональ, цветность, ориентация и язык сами по себе не требуют отдельного файла.

Оба архива содержат `PocketDrop.app` и `LICENSE`. Устанавливать нужно только один файл `PocketDrop.app` в `applications/`. Сервер, запись книг, браузерный интерфейс и макет экрана общие.

## Firmware

Ниже — ориентиры для **v0.2.1**, а не минимальные версии прошивок. **A** — сверены загрузчик и зависимости приложения с библиотеками прошивки. **B** — сборка подобрана по платформе и SDK. **C** — экспериментальная сборка по данным о загрузчике и платформе. Запуск PocketDrop на физических устройствах пока не подтверждён.

These are **v0.2.1** reference firmware versions, not minimum requirements. **A** = loader and application dependencies checked against firmware libraries. **B** = candidate based on platform and SDK. **C** = experimental build based on loader and platform information. PocketDrop has not been verified on physical readers yet.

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

## Сборки v0.2.1

| ZIP в CI | SDK InkView | Загрузчик | Размер `.app` |
|---|---|---|---|
| `PocketDrop.zip` | 6.10 B288 | `/lib/ld-linux.so.3` | 106 248 байт |
| `PocketDrop-armhf.zip` | 6.11 RK3566 | `/lib/ld-linux-armhf.so.3` | 90 348 байт |

В [сборке для двух платформ](https://github.com/LikiPiki/PocketDrop/actions/runs/53135107184) использованы те же `src/`, `web/` и `VERSION`, что и в [теге v0.2.1](https://github.com/LikiPiki/PocketDrop/tree/v0.2.1). Правила сборки второго ZIP добавлены [после тега](https://github.com/LikiPiki/PocketDrop/commit/f888b7419fb27fc70b2871c0299908501400fa6f). У основной версии набор импортов совпадает с v0.2.0, для которой сверялись библиотеки прошивок.

Проверены [SDK на закреплённой ревизии](https://github.com/ssttevee/libinkview/tree/5206688e8e4f70304629304bddeca32e306f0967/sdk). У B288 6.5/6.7/6.8/6.10, B300 6.8/6.10 и RK3566 6.11 есть все 28 обязательных импортов InkView. `GetWiFiPowerStatus` необязателен. У 5.19 отсутствует `currentLang`. Наличие символов не гарантирует запуск. Для текущего ELF нужны в том числе `GLIBC_2.17` и инструкции выбранного CPU (`cortex_a7`).

Версия прошивки `6.11` сама по себе **не определяет ABI**. Первую подсказку можно получить без установки нового ПО: если есть заведомо работающий на ридере нативный `.app`, выполнить на Mac `file путь/к/приложению.app` и сравнить поле `interpreter` с таблицей. Для скрипта-обёртки или статического ELF этот способ не подходит. Окончательная проверка — запуск именно PocketDrop.

[GitHub Actions](../.github/workflows/build.yml) использует тот же [Dockerfile](../Dockerfile), что и [локальная сборка](../README.md#сборка). Тесты общего сервера выполняются один раз. Zig собирает два ARM-файла с разными SDK, `readelf` проверяет загрузчик каждого перед упаковкой. Перед публикацией сверяем SHA-256 самого `.app`: ZIP может отличаться из-за временных меток.

## Дальше — по результатам проверки на устройствах

1. Начать с PB710 и второй модели с другим экраном, например PB1040. Для каждого записать `PB-код / прошивка / версия или SHA-256 / результат / ссылка на ZIP`. Проверить запуск, поворот и касания, QR и PIN, кириллицу, дубликат, появление книги в библиотеке, поведение Wi-Fi при выходе, сворачивании и после 180 секунд простоя.
2. На PB1030 или PB635 проверить экспериментальную сборку `armhf` по тому же сценарию. Отдельно проверить частичное обновление экрана, обнаружение Wi-Fi и выключение через `netagent`.
3. Перенести минимальный стенд InkView в `tests/` для проверки разметки, касаний и QR на нескольких разрешениях в RU/EN. Если обнаружатся различия прошивок, изолировать проверки Wi-Fi, `netagent`, сна и индексации в небольшом `pb_platform` без копирования приложения.
