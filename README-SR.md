# IoTRaf – Pametni parking (ESP-IDF + Wi-Fi + backend + web)

Ovaj projekat je napravljen na osnovu dostavljenog `IoTRaf.zip` izvornog koda. Zadržana je postojeća logika parkinga, pinovi, rampa, IR/ultrazvučni senzor i naplata. Dodati su Wi-Fi i HTTP slanje statusa, Spring Boot backend, PostgreSQL i jednostavan web dashboard.

## Važno: ciljna ploča

U originalnom projektu je navedena ploča **WEMOS LOLIN32 LITE**, a dostavljeni `sdkconfig` potvrđuje `CONFIG_IDF_TARGET="esp32"`. Zato ovaj firmware koristi `idf.py set-target esp32`, a ne `esp32s3`.

## Hardver i pinovi (preuzeto iz originalnog koda)

| Komponenta | GPIO |
|---|---:|
| IR senzor | 27 |
| Ultrazvučni TRIG | 23 |
| Ultrazvučni ECHO | 18 |
| Servo rampa | 13 |
| Crvena LED | 25 |
| Zelena LED | 26 |
| Buzzer | 14 |

Parametri iz originalnog programa ostaju: ulazna detekcija 15 cm, potvrda zauzeća 2 s, potvrda izlaska 1,5 s, rampa se zatvara nakon prolaska i 2 s bez prepreke, naplata 10 RSD po minutu.

## Brze komande

Iz glavnog foldera projekta:

```bash
./start-db.sh         # pokreni PostgreSQL
./start-backend.sh    # pokreni backend (ostavi terminal otvoren)
./reset-parking.sh    # resetuj parking evidenciju dok backend radi
./stop-db.sh          # zaustavi PostgreSQL
```

## 1. Podešavanje Wi-Fi i URL adrese

Otvori:

`firmware/IoTRaf/main/parking_config.h`

Unesi naziv i lozinku Wi-Fi mreže od 2.4 GHz i LAN IP adresu računara koji pokreće backend:

```c
#define PARKING_WIFI_SSID       "IME_WIFI_MREZE"
#define PARKING_WIFI_PASSWORD   "WIFI_LOZINKA"
#define PARKING_BACKEND_URL     "http://192.168.1.100:9092/api/device/parking/status"
#define PARKING_API_KEY         ""
#define PARKING_DEVICE_ID       "IoTRaf-ESP32-01"
```

Promeni `192.168.1.100` u stvarnu IP adresu računara. Na Ubuntu-u je proveri komandom:

```bash
ip -4 route get 1.1.1.1
```

Uzmi adresu posle `src`. ESP32 i računar moraju biti na istoj mreži i ta mreža mora dozvoljavati komunikaciju između klijenata.

## 2. Pokretanje PostgreSQL baze

Otvori terminal:

```bash
cd backend/docker
sudo docker compose up -d
sudo docker compose ps
```

Baza koristi zasebno ime kontejnera `iotraf-parking-db`, bazu `iotraf_parking` i port `5433`. Ne koristi BagTrack-ovu bazu niti postojeći port 5432.

## 3. Pokretanje Spring Boot backenda

Otvori drugi terminal:

```bash
cd backend
export JAVA_HOME=/usr/lib/jvm/java-21-openjdk-amd64
export PATH="$JAVA_HOME/bin:$PATH"
./mvnw spring-boot:run
```

Backend radi na portu `9092`. Sačekaj poruku `Tomcat started on port 9092`.

Proveri lokalno:

```bash
curl http://localhost:9092/api/device/health
```

Proveri preko LAN adrese (zameni IP):

```bash
curl http://192.168.1.100:9092/api/device/health
```

Ako lokalno radi, a LAN provera ne radi, proveri UFW firewall (`sudo ufw status`) i pravila Wi-Fi rutera za client/AP isolation.

## 4. Kompajliranje i flešovanje firmware-a

U trećem terminalu, sa ESP-IDF 6.1 aktivnim:

```bash
source ~/.espressif/v6.1.1/esp-idf/export.sh
cd firmware/IoTRaf
idf.py set-target esp32
idf.py build
```

Pronađi serijski port:

```bash
ls /dev/ttyUSB* /dev/ttyACM* 2>/dev/null
```

Flešuj (zameni port prema rezultatu):

```bash
idf.py -p /dev/ttyUSB0 flash monitor
```

Originalni kod cilja ESP32/Wemos Lolin32 Lite, zato ne koristi `--chip esp32s3`.

U monitoru potraži logove `Wi-Fi povezan`, IP adresu i `Status poslat backendu (HTTP 200)`.

## 5. Web dashboard

Otvori:

`http://localhost:9092/`

Dashboard prikazuje stanje parkinga, IR senzor, ultrazvučnu udaljenost, rampu, trenutnu naplatu, poslednju sesiju i istoriju promena. Osvežava se na 3 sekunde.

## API

- `GET /api/device/health`
- `POST /api/device/parking/status` – ESP32 šalje telemetriju
- `GET /api/parking/status`
- `GET /api/parking/status/{deviceId}`
- `GET /api/parking/events`
- `GET /api/parking/summary`
- `DELETE /api/parking/reset` – briše evidenciju (samo za lokalno testiranje)

ESP32 šalje status na 2 sekunde. Backend pravi istorijski događaj samo kada se promeni stanje, rampa ili završi sesija, da se tabela događaja ne puni svakim telemetrijskim paketom.

## Reset parking evidencije za prezentaciju

```bash
sudo docker exec iotraf-parking-db psql -U postgres -d iotraf_parking -c "TRUNCATE TABLE parking_events, parking_status RESTART IDENTITY;"
```

Ili, dok je backend pokrenut, lokalno:

```bash
curl -X DELETE http://localhost:9092/api/parking/reset
```

Uređaj će ponovo napraviti svoj status u narednom HTTP slanju (najkasnije za oko 2 sekunde).

## Zaustavljanje

Backend zaustavi sa `Ctrl+C`. Bazu zaustavi komandom:

```bash
cd backend/docker
sudo docker compose stop
```

Podaci ostaju sačuvani u Docker volumenu. Nemoj koristiti `docker compose down -v` ako želiš da zadržiš bazu.

## Internet pristup van kućne mreže

Ova konfiguracija je za prvi lokalni Wi-Fi/LAN test. Da bi sistem radio sa bilo koje lokacije i kada laptop nije uključen, backend i bazu treba postaviti na javni VPS, uključiti HTTPS i promeniti `PARKING_BACKEND_URL` na javni HTTPS endpoint. Nemoj izlagati PostgreSQL port 5433 javnom internetu.
