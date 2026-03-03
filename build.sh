#!/bin/sh
set -eu
cd "$(dirname "$0")"
g++ -std=c++17 -O2 -Wall -Wextra -pthread -static -s \
    main.cpp sender.cpp receiver.cpp network.cpp protocol.cpp checksum.cpp filename.cpp storage.cpp progress.cpp \
    -o lanfile
