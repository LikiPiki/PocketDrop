FROM python:3.12-slim-bookworm AS build
WORKDIR /src
RUN apt-get update && apt-get install -y --no-install-recommends make gcc libc6-dev \
    && rm -rf /var/lib/apt/lists/* \
    && python -m pip install --no-cache-dir --only-binary=:all: ziglang==0.14.1

COPY Makefile LICENSE VERSION ./
COPY tools/ tools/
RUN make deps
COPY src/ src/
COPY tests/ tests/
COPY web/ web/
RUN make test test-fat device ZIG="python3 -m ziglang"
RUN python3 -m zipfile -c PocketDrop.zip build/PocketDrop.app LICENSE

FROM scratch
COPY --from=build /src/PocketDrop.zip /
