# Stage 1: Build
FROM ubuntu:22.04 AS builder

# Установка зависимостей для сборки
RUN apt-get update && apt-get install -y \
    g++ \
    make \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /build
COPY . .

# Компиляция сервера
RUN g++ -std=c++17 main.cpp ServerCore.cpp -I . -o paloma_server

# Stage 2: Runtime
FROM ubuntu:22.04

WORKDIR /app
COPY --from=builder /build/paloma_server .

# Открываем порты
EXPOSE 7777/tcp
EXPOSE 7778/udp

# Запуск
CMD ["./paloma_server"]
