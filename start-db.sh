#!/usr/bin/env bash
set -e
cd "$(dirname "$0")/backend/docker"
sudo docker compose up -d
sudo docker compose ps
