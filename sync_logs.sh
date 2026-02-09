#!/bin/bash
# Переходим в директорию проекта
cd "$(dirname "$0")"
# Запускаем обновление логов
python3 update_logs.py
