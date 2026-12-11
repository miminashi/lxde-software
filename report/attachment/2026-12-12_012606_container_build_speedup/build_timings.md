# 各ビルドの所要時間 (docker build --progress=plain より抜粋)

## exp1
#1 DONE 0.2s
#2 DONE 0.0s
#3 DONE 0.2s
#4 [ 1/10] FROM docker.io/library/debian:trixie-old
#4 CACHED
#5 DONE 0.2s
#6 [ 2/10] RUN apt-get update && apt-get install -y --no-install-recommends eatmydata     && eatmydata apt-get
#6 6.568 0 upgraded, 2 newly installed, 0 to remove and 34 not upgraded.
#6 18.85 23 upgraded, 576 newly installed, 0 to remove and 11 not upgraded.
#6 DONE 255.7s
#7 [ 3/10] RUN eatmydata apt-get install -y --no-install-recommends       lxde-icon-theme adwaita-icon-theme h
#7 4.059 0 upgraded, 2 newly installed, 0 to remove and 11 not upgraded.
#7 DONE 9.0s
#8 [ 4/10] RUN groupadd -g 1000 dev     && useradd -m -u 1000 -g 1000 -s /bin/bash dev     && echo 'dev ALL=(A
#8 DONE 3.7s
#9 [ 5/10] COPY polkit/ /etc/polkit-1/rules.d/
#9 DONE 1.4s
#10 [ 6/10] COPY start.sh /opt/e2e/start.sh
#10 DONE 1.4s
#11 [ 7/10] COPY tools/ /opt/e2e/tools/
#11 DONE 1.4s
#12 [ 8/10] COPY lib/ /opt/e2e/lib/
#12 DONE 1.2s
#13 [ 9/10] RUN chmod +x /opt/e2e/start.sh /opt/e2e/tools/*     && chmod 644 /etc/polkit-1/rules.d/*.rules    
#13 DONE 2.9s
#14 [10/10] WORKDIR /work
#14 DONE 1.6s
#15 DONE 21.1s

## exp2
#1 DONE 0.2s
#2 DONE 0.0s
#3 DONE 0.2s
#4 [ 1/10] FROM docker.io/library/debian:trixie
#4 DONE 0.4s
#5 DONE 0.6s
#6 [ 2/10] RUN apt-get update && apt-get install -y --no-install-recommends eatmydata     && eatmydata apt-get
#6 6.757 0 upgraded, 2 newly installed, 0 to remove and 7 not upgraded.
#6 18.28 5 upgraded, 576 newly installed, 0 to remove and 2 not upgraded.
#6 DONE 179.9s
#7 [ 3/10] RUN eatmydata apt-get install -y --no-install-recommends       lxde-icon-theme adwaita-icon-theme h
#7 3.874 0 upgraded, 2 newly installed, 0 to remove and 2 not upgraded.
#7 DONE 8.8s
#8 [ 4/10] RUN groupadd -g 1000 dev     && useradd -m -u 1000 -g 1000 -s /bin/bash dev     && echo 'dev ALL=(A
#8 DONE 3.9s
#9 [ 5/10] COPY polkit/ /etc/polkit-1/rules.d/
#9 DONE 1.3s
#10 [ 6/10] COPY start.sh /opt/e2e/start.sh
#10 DONE 1.3s
#11 [ 7/10] COPY tools/ /opt/e2e/tools/
#11 DONE 1.1s
#12 [ 8/10] COPY lib/ /opt/e2e/lib/
#12 DONE 1.1s
#13 [ 9/10] RUN chmod +x /opt/e2e/start.sh /opt/e2e/tools/*     && chmod 644 /etc/polkit-1/rules.d/*.rules    
#13 DONE 2.8s
#14 [10/10] WORKDIR /work
#14 DONE 1.5s
#15 DONE 20.0s

## exp3a
#1 DONE 0.2s
#2 DONE 0.0s
#3 DONE 0.3s
#4 [ 1/11] FROM docker.io/library/debian:trixie
#4 CACHED
#5 DONE 0.3s
#6 [ 2/11] RUN apt-get update && apt-get install -y --no-install-recommends eatmydata     && eatmydata apt-get
#6 6.425 0 upgraded, 2 newly installed, 0 to remove and 7 not upgraded.
#6 16.73 4 upgraded, 356 newly installed, 0 to remove and 3 not upgraded.
#6 DONE 129.3s
#7 [ 3/11] RUN eatmydata apt-get install -y --no-install-recommends       build-essential pkg-config meson nin
#7 5.507 1 upgraded, 214 newly installed, 0 to remove and 2 not upgraded.
#7 DONE 62.0s
#8 [ 4/11] RUN eatmydata apt-get install -y --no-install-recommends       packagekit packagekit-tools polkitd 
#8 4.362 0 upgraded, 8 newly installed, 0 to remove and 2 not upgraded.
#8 DONE 18.7s
#9 [ 5/11] RUN groupadd -g 1000 dev     && useradd -m -u 1000 -g 1000 -s /bin/bash dev     && echo 'dev ALL=(A
#9 DONE 3.3s
#10 [ 6/11] COPY polkit/ /etc/polkit-1/rules.d/
#10 DONE 1.3s
#11 [ 7/11] COPY start.sh /opt/e2e/start.sh
#11 DONE 1.3s
#12 [ 8/11] COPY tools/ /opt/e2e/tools/
#12 DONE 1.0s
#13 [ 9/11] COPY lib/ /opt/e2e/lib/
#13 DONE 1.3s
#14 [10/11] RUN chmod +x /opt/e2e/start.sh /opt/e2e/tools/*     && chmod 644 /etc/polkit-1/rules.d/*.rules    
#14 DONE 2.7s
#15 [11/11] WORKDIR /work
#15 DONE 1.4s
#16 DONE 14.1s

## exp3b
#1 DONE 0.2s
#2 DONE 0.0s
#3 DONE 0.3s
#4 [ 1/12] FROM docker.io/library/debian:trixie
#4 DONE 0.0s
#5 [ 2/12] RUN apt-get update && apt-get install -y --no-install-recommends eatmydata     && eatmydata apt-get
#5 CACHED
#6 [ 3/12] RUN eatmydata apt-get install -y --no-install-recommends       build-essential pkg-config meson nin
#6 CACHED
#7 [ 4/12] RUN eatmydata apt-get install -y --no-install-recommends       packagekit packagekit-tools polkitd 
#7 CACHED
#8 DONE 0.3s
#9 [ 5/12] RUN eatmydata apt-get install -y --no-install-recommends tree
#9 3.534 0 upgraded, 1 newly installed, 0 to remove and 2 not upgraded.
#9 DONE 6.5s
#10 [ 6/12] RUN groupadd -g 1000 dev     && useradd -m -u 1000 -g 1000 -s /bin/bash dev     && echo 'dev ALL=(
#10 DONE 3.5s
#11 [ 7/12] COPY polkit/ /etc/polkit-1/rules.d/
#11 DONE 1.1s
#12 [ 8/12] COPY start.sh /opt/e2e/start.sh
#12 DONE 1.3s
#13 [ 9/12] COPY tools/ /opt/e2e/tools/
#13 DONE 1.1s
#14 [10/12] COPY lib/ /opt/e2e/lib/
#14 DONE 1.3s
#15 [11/12] RUN chmod +x /opt/e2e/start.sh /opt/e2e/tools/*     && chmod 644 /etc/polkit-1/rules.d/*.rules    
#15 DONE 2.9s
#16 [12/12] WORKDIR /work
#16 DONE 1.6s
#17 DONE 3.8s

## exp6
#1 DONE 0.4s
#2 DONE 0.0s
#3 DONE 0.2s
#4 [ 1/11] FROM docker.io/library/debian:trixie
#4 DONE 0.0s
#5 [ 2/11] RUN apt-get update && apt-get install -y --no-install-recommends eatmydata     && eatmydata apt-get
#5 CACHED
#6 [ 3/11] RUN eatmydata apt-get install -y --no-install-recommends       build-essential pkg-config meson nin
#6 CACHED
#7 [ 4/11] RUN eatmydata apt-get install -y --no-install-recommends       packagekit packagekit-tools polkitd 
#7 CACHED
#8 DONE 0.2s
#9 [ 5/11] RUN groupadd -g 1001 dev     && useradd -m -u 1001 -g 1001 -s /bin/bash dev     && echo 'dev ALL=(A
#9 DONE 3.5s
#10 [ 6/11] COPY polkit/ /etc/polkit-1/rules.d/
#10 DONE 1.4s
#11 [ 7/11] COPY start.sh /opt/e2e/start.sh
#11 DONE 1.3s
#12 [ 8/11] COPY tools/ /opt/e2e/tools/
#12 DONE 1.1s
#13 [ 9/11] COPY lib/ /opt/e2e/lib/
#13 DONE 1.2s
#14 [10/11] RUN chmod +x /opt/e2e/start.sh /opt/e2e/tools/*     && chmod 644 /etc/polkit-1/rules.d/*.rules    
#14 DONE 2.9s
#15 [11/11] WORKDIR /work
#15 DONE 1.5s
#16 DONE 3.6s

## exp5
#1 DONE 0.6s
#2 DONE 3.1s
#3 DONE 0.2s
#4 DONE 0.0s
#5 [ 1/11] FROM docker.io/library/debian:trixie@sha256:3cda3ca472ce45507a5109c6a3907093e24d9ae67d55954c9a07a45
#5 DONE 0.5s
#4 DONE 0.3s
#6 [ 3/11] RUN eatmydata apt-get install -y --no-install-recommends       build-essential pkg-config meson nin
#6 CACHED
#7 [ 4/11] RUN eatmydata apt-get install -y --no-install-recommends       packagekit packagekit-tools polkitd 
#7 CACHED
#8 [ 6/11] COPY polkit/ /etc/polkit-1/rules.d/
#8 CACHED
#9 [10/11] RUN chmod +x /opt/e2e/start.sh /opt/e2e/tools/*     && chmod 644 /etc/polkit-1/rules.d/*.rules     
#9 CACHED
#10 [ 2/11] RUN apt-get update && apt-get install -y --no-install-recommends eatmydata     && eatmydata apt-ge
#10 CACHED
#11 [ 7/11] COPY start.sh /opt/e2e/start.sh
#11 CACHED
#12 [ 5/11] RUN groupadd -g 1000 dev     && useradd -m -u 1000 -g 1000 -s /bin/bash dev     && echo 'dev ALL=(
#12 CACHED
#13 [ 8/11] COPY tools/ /opt/e2e/tools/
#13 CACHED
#14 [ 9/11] COPY lib/ /opt/e2e/lib/
#14 CACHED
#15 [11/11] WORKDIR /work
#15 CACHED
#16 DONE 0.5s

## ベースライン (buildx history 5nj7l89oakt0dw8ze6axdo7ua, 旧 Dockerfile)
#1 DONE 0.2s
#2 DONE 0.0s
#3 DONE 0.2s
#5 DONE 0.3s
#6 11.61 23 upgraded, 559 newly installed, 0 to remove and 11 not upgraded.
#6 DONE 1038.0s
#7 4.106 0 upgraded, 2 newly installed, 0 to remove and 11 not upgraded.
#7 DONE 12.1s
#8 DONE 3.8s
#9 DONE 1.2s
#10 DONE 1.1s
#11 DONE 1.2s
#12 DONE 1.2s
#13 DONE 3.2s
#14 DONE 1.5s
#15 DONE 21.2s
