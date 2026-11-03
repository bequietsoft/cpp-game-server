FROM ubuntu:22.04 AS build

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && \
    apt-get install -y --no-install-recommends \
        build-essential \
        g++ \
        cmake \
        python3-pip \
        curl \
        ca-certificates \
    && rm -rf /var/lib/apt/lists/*

RUN pip3 install --no-cache-dir --timeout 60 conan==1.*

RUN cmake --version && conan --version

WORKDIR /app

COPY conanfile.txt .

RUN conan profile new default --detect && \
    conan profile update settings.compiler.libcxx=libstdc++11 default

RUN mkdir -p build && \
    cd build && \
    conan install .. -pr=default --build=missing

COPY ./src ./src
COPY ./tests ./tests
COPY CMakeLists.txt .

RUN cd build && \
    cmake -DCMAKE_BUILD_TYPE=Release .. && \
    cmake --build .

FROM ubuntu:22.04 AS run

RUN groupadd -r www && useradd -r -g www www
USER www

WORKDIR /app

COPY --from=build /app/build/bin/game_server .
COPY --from=build /app/build/bin/game_server_tests .
COPY ./data ./data
COPY ./static ./static

ENTRYPOINT ["./game_server", "--config-file", "./data/config.json", "--www-root", "static"]
