#!/usr/bin/env bash
set -e
curl -fsS -X DELETE http://localhost:9092/api/parking/reset
printf "\nParking evidencija je resetovana. Uredjaj ce ponovo poslati status za oko 2 sekunde.\n"
