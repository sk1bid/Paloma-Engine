#!/bin/bash
APP_PATH="/Users/sk1bid/Library/Developer/Xcode/DerivedData/Paloma_Engine-gucosysomkkxioblcgdkmzzmmkvx/Build/Products/Debug/Paloma Engine.app/Contents/MacOS/Paloma Engine.debug.dylib"
# Обратите внимание: судя по логу сборки, основной бинарник может быть dylib, который загружается экзекутором.
# Попробуем запустить само приложение:
REAL_APP_PATH="/Users/sk1bid/Library/Developer/Xcode/DerivedData/Paloma_Engine-gucosysomkkxioblcgdkmzzmmkvx/Build/Products/Debug/Paloma Engine.app/Contents/MacOS/Paloma Engine"

export MTL_LOG_TO_STDERR=1
export MTL_LOG_LEVEL=MTLLogLevelDebug

echo "Starting Paloma Engine..."
"$REAL_APP_PATH" > app_run.log 2>&1 &
echo "App started in background. Logs are being written to app_run.log"
