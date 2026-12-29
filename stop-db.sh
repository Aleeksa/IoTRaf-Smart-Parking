#!/usr/bin/env bash
set -e
cd "$(dirname "$0")/backend/docker"
sudo docker compose stop
