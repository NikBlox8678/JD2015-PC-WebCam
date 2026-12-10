# Сборка на Windows x64

[Русский](BUILD.ru.md) · [English](BUILD.en.md)

Команды выполняются из корня репозитория. Установка инструментов требует времени; первый запуск не является сборкой в один клик.

## 1. Инструменты

Установите Git, Python 3.12 x64, CMake, Ninja и Visual Studio 2022 Build Tools с компонентами Desktop development with C++ / MSVC и Windows SDK. Установите Clang; локально проверен 23.1.7. В Python-окружении должны быть доступны `cmake` и `ninja` (например, `python -m pip install cmake ninja`). Для инструментов моделей создаётся отдельное окружение.

## 2. Исходники зависимостей

```powershell
git clone https://github.com/NikBlox8678/JD2015-PC-WebCam.git
cd JD2015-PC-WebCam
git clone https://github.com/dcwestra/xenia-edge.git deps/xenia
git -C deps/xenia checkout 7ae7fe3ebe9bd5021cd146875e7b547a8e0abf47
git clone https://github.com/rexglue/rexglue-sdk.git deps/rexglue-sdk
git -C deps/rexglue-sdk checkout 54dc932a01b044847f022810a6abbb9d4f8ca4d4
git -C deps/rexglue-sdk submodule update --init --recursive
Copy-Item config.example.json local.json
```

Если скачан ZIP из Releases, распакуйте его и откройте терминал внутри вместо клонирования этого репозитория. Команды клонирования зависимостей всё равно нужны. Для применения патчей требуется Git.

Скачайте [Windows AMD64 SDK 0.14.0](https://github.com/rexglue/rexglue-sdk/releases/download/v0.14.0/rexglue-sdk-0.14.0-win-amd64.zip) и распакуйте так, чтобы существовал файл `sdk/win-amd64/bin/rexglue.exe`. Либо задайте фактическую папку пакета в `sdk_package` файла `local.json`. Исходники SDK и готовый пакет нужны одновременно: исходники используются для изменённого Vulkan-модуля и заголовков, пакет — для генератора и остальных библиотек.

Измените `compiler_bin` в `local.json` на папку с `clang.exe` и `clang++.exe`. Остальные пути могут быть относительными к корню проекта либо абсолютными. Конфигурацию `local.json` не коммитьте.

```powershell
python tools/apply_patches.py
```

Скрипт проверяет закреплённые коммиты, применяет патчи и копирует дополнительные исходники. Повторное применение уже установленного патча допустимо; частично применённые изменения нужно разбирать вручную. Не применяйте патчи к другой версии зависимостей.

## 3. Игровые данные

Извлеките файлы **своей** Xbox 360 копии JD2015 в `private/assets/`: внутри должны лежать `default.xex`, `secure_fat.gf`, `.ipk` и остальные файлы с сохранённой структурой каталогов. Указать другую папку можно через `assets` в `local.json`. Просто переименовать ISO в XEX или EXE нельзя. LIVE/SVOD-контейнер и его папка `.data` также требуют извлечения; этот репозиторий не содержит универсального распаковщика.

Проверьте ревизию:

```powershell
Get-FileHash private/assets/default.xex -Algorithm SHA256
```

Ожидаемый хеш указан в README. В сборке есть дополнительные проверки, рассчитанные только на эту ревизию.

## 4. Модели и ONNX Runtime

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File deps/xenia/tools/kinect/get_webcam_files.ps1 -StorageRoot ./private -Python python
```

Скрипт скачивает MediaPipe pose model и ONNX Runtime 1.22.0 с их исходных серверов, преобразует модели и сравнивает результат с TFLite. В `private/kinect/` должны появиться `pose_detector.onnx`, `pose_landmarks_detector.onnx`, `onnxruntime.dll`, зависимости DLL и лицензии. Этот этап требует сети, места под временное Python-окружение и может занять несколько минут. Точная ссылка модели содержит `latest`, поэтому результат повторного скачивания со временем может измениться; готовые модели в Git не включаются.

## 5. Оригинальная иконка

Для Xbox LIVE/PIRS/CON контейнера, из которого извлекалась игра:

```powershell
python tools/extract_icon.py "E:/MyDiscDump/555308CD/00007000/your-container-file"
```

Передайте основной файл контейнера, а не его `.data`, не ISO и не `default.xex`. Иконка извлекается из встроенной PNG-миниатюры в `private/icon/jd2015.ico` и автоматически встраивается при следующей сборке. Если у вас только ISO/извлечённые файлы без поддерживаемого контейнера, этот шаг можно пропустить: на игру это не влияет, но оригинальной иконки в EXE не будет. Не публикуйте извлечённую графику как часть исходников.

## 6. Сборка и тесты

```powershell
python tools/build.py sdl
python tools/build.py gpu
python tools/build.py test
```

SDL собирается без изменения исходников, с включённой камерой. GPU-этап собирает только изменённый Vulkan-модуль и его зависимости. Затем генератор обрабатывает вашу копию XEX; скрипт применяет исправления `vrlb` и границы функции, проверяет инструкции, компилирует игру и запускает тесты позы/LZX.

Результат: `build/jd2015.exe` и соседние библиотеки. Следующие сборки без тестового запуска: `python tools/build.py game`. Генерация изменяет локальный `project/jd2015_manifest.toml`, подставляя ваш путь к игре. Перед публикацией своих изменений верните эти две строки к относительным путям из репозитория.

Запуск:

```powershell
python tools/launch.py
```

Либо `Start-JD2015.cmd`. Настройте `camera` и `height` в `local.json`; пустое имя камеры выбирает доступную вебкамеру. Параметр роста влияет на масштаб распознанного тела. Игра запускается с Vulkan, SDL3-вводом и необходимыми параметрами чтения данных GPU.

Дополнительные проверки: `project/tools/check_gamepads.py` показывает SDL-контроллеры из собранной библиотеки. `project/tools/verify_resolve1111.py` требует Python-пакет `vulkan` и доступную Vulkan-видеокарту; ищет шейдер в стандартном `deps/rexglue-sdk`. Камерный smoke-тест `build/jd2015_camera_smoke.exe` захватывает 10 секунд; для нестандартной папки моделей задайте `JD2015_MODELS` и при необходимости `JD2015_CAMERA` перед запуском. Камера может быть занята игрой — сначала закройте её.

## Отдельная Xenia

Патчи Xenia сохранены для воспроизведения прежнего варианта. Сборка выполняется по документации закреплённого Xenia checkout; здесь основной поддерживаемый путь — нативный ReXGlue. После сборки Xenia можно использовать `deps/xenia/tools/kinect/start_webcam.ps1` с `-Xenia`, `-Game`, `-StorageRoot`, `-Camera` и `-PlayerHeight`. У Xenia и нативного приложения отдельные конфигурации и способы обработки позы.
