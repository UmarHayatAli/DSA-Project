# ---------------------------------------------------------------
# Docker image of the search engine (used by Render, see render.yaml).
#
#   docker build -t caselaw .
#   docker run --rm -p 8080:8080 caselaw        then open http://localhost:8080
#
# Three stages; only the last one becomes the image:
#   index    downloads the finished index (README section 13)
#   compile  compiles the C++ code on Linux and runs all unit tests
#   (last)   only the programs, the index and the web page
# ---------------------------------------------------------------

# ---- Stage 1: the index package from the GitHub Release ----
# It does not depend on our code, so Docker keeps it and does not download
# it again after a code change.
FROM debian:bookworm-slim AS index
RUN apt-get update \
 && apt-get install -y --no-install-recommends ca-certificates curl \
 && rm -rf /var/lib/apt/lists/*

# For a new package: change the tag and the checksum (pack_index.py prints both).
ARG INDEX_URL=https://github.com/UmarHayatAli/DSA-Project/releases/download/index-v1/caselaw-index-full.tar.gz
ARG INDEX_LAST_PART=011
ARG INDEX_SHA256=c754e0629bb932ed70125346e3020956079f542ed3142fa4332f2f696e5cc4b4

# Download the parts, check the joined file, unpack it to /index and /data.
RUN mkdir /parts \
 && curl -fL --retry 5 --retry-all-errors -o "/parts/#1" "${INDEX_URL}.[000-${INDEX_LAST_PART}]" \
 && cat /parts/* > /package.tar.gz && rm -r /parts \
 && echo "${INDEX_SHA256}  /package.tar.gz" | sha256sum -c - \
 && tar -xzf /package.tar.gz --no-same-owner -C / && rm /package.tar.gz

# ---- Stage 2: compile and test ----
FROM debian:bookworm-slim AS compile
RUN apt-get update \
 && apt-get install -y --no-install-recommends g++ cmake ninja-build \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY CMakeLists.txt ./
COPY include ./include
COPY third_party ./third_party
COPY src ./src
COPY tests ./tests
# If one test fails, the build stops and the old version stays online.
RUN cmake -S . -B build -G Ninja \
 && cmake --build build --parallel 4 \
 && ctest --test-dir build --output-on-failure

# ---- Stage 3: the image that runs ----
FROM debian:bookworm-slim
# tini passes the stop signal on, so Ctrl+C and "docker stop" work at once.
RUN apt-get update \
 && apt-get install -y --no-install-recommends libstdc++6 tini \
 && rm -rf /var/lib/apt/lists/* \
 && useradd --no-create-home caselaw \
 && mkdir -p /app/build && chown caselaw /app
WORKDIR /app
# The user "caselaw" owns index/, because /api/add writes new cases there.
COPY --from=index --chown=caselaw /index ./index
COPY --from=index /data ./data
COPY --from=compile /src/build/server /src/build/search /src/build/add_cases ./build/
COPY web ./web
USER caselaw

# The server reads PORT itself (Render sets it); without it, 8080.
EXPOSE 8080
ENTRYPOINT ["tini", "--"]
CMD ["build/server", "index"]
