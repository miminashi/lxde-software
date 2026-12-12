# deb パッケージのビルド環境 (ビルド依存を入れたイメージ。debian/control が変わらない限りキャッシュされる)
ARG SUITE=trixie
FROM debian:${SUITE}
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update -qq \
    && apt-get install -y -qq --no-install-recommends eatmydata \
    && eatmydata apt-get install -y -qq --no-install-recommends \
         build-essential devscripts equivs lintian
COPY debian/control /tmp/deps/debian/control
RUN cd /tmp/deps \
    && eatmydata mk-build-deps -i -r -t "apt-get -y -qq --no-install-recommends" debian/control \
    && rm -rf /tmp/deps /var/lib/apt/lists/*
