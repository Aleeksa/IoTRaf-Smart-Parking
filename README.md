# IoTRaf – Pametni parking

IoTRaf je IoT sistem za automatizaciju jednog parking mesta. ESP32 kontroler očitava IR i ultrazvučni senzor, upravlja servo rampom i signalnim komponentama, obračunava trajanje parkiranja i cenu, a zatim šalje trenutno stanje na serversku aplikaciju preko Wi-Fi mreže.

Projekat sadrži firmware, Spring Boot backend, PostgreSQL bazu i web dashboard.

## Sadržaj

- [Funkcionalnosti](#funkcionalnosti)
- [Arhitektura sistema](#arhitektura-sistema)
- [Hardver i povezivanje](#hardver-i-povezivanje)
- [Kako radi sistem](#kako-radi-sistem)
- [Tehnologije](#tehnologije)
- [Struktura projekta](#struktura-projekta)
- [Pokretanje na Ubuntu-u](#pokretanje-na-ubuntu-u)
- [Podešavanje firmware-a](#podešavanje-firmware-a)
- [REST API](#rest-api)
- [Baza podataka i čuvanje podataka](#baza-podataka-i-čuvanje-podataka)
- [Resetovanje evidencije](#resetovanje-evidencije)
- [Zaustavljanje sistema](#zaustavljanje-sistema)
- [Poznata ograničenja i dalji razvoj](#poznata-ograničenja-i-dalji-razvoj)

## Funkcionalnosti

- Detekcija vozila pomoću IR senzora i ultrazvučnog senzora.
- Automatsko otvaranje i zatvaranje rampe pomoću servo motora.
- Praćenje stanja parking mesta: `SLOBODNO`, `ULAZI`, `ZAUZETO` i `IZLAZI`.
- Automatsko prepoznavanje početka i završetka parkiranja.
- Obračun cene parkiranja po vremenskim intervalima.
- Crvena i zelena LED indikacija, kao i zvučni signal.
- Povezivanje ESP32 kontrolera na Wi-Fi.
- Slanje telemetrije Spring Boot backendu preko HTTP POST zahteva.
- Čuvanje trenutnog stanja parking uređaja i zabeleženih događaja u PostgreSQL bazi.
- Web dashboard sa prikazom statusa, senzora, rampe, naplate i događaja.

## Arhitektura sistema

```text
IR senzor ───────────────┐
                         │
Ultrazvučni senzor ───────┤
                         v
                    ESP32 / Wemos
                   ┌─────────────┐
                   │ Parking logika│
                   │ Servo + LED  │
                   │ Buzzer       │
                   │ Wi-Fi + HTTP │
                   └──────┬──────┘
                          │ Wi-Fi / HTTP POST
                          v
                   Spring Boot API
                          │
                          v
                     PostgreSQL
                          │
                          v
                    Web dashboard
```

ESP32 šalje status backendu na približno svake 2 sekunde. Backend ažurira poslednje poznato stanje uređaja i beleži važne promene, kao što su promena statusa, otvaranje/zatvaranje rampe i završetak parking sesije.

## Hardver i povezivanje

Firmware je namenjen ploči **Wemos LOLIN32 Lite (ESP32)**. Projekat koristi ESP-IDF target `esp32`, a ne `esp32s3`.

| Komponenta | GPIO | Namena |
|---|---:|---|
| IR senzor | 27 | Detekcija vozila na ulazu/prolazu |
| Ultrazvučni TRIG | 23 | Slanje ultrazvučnog impulsa |
| Ultrazvučni ECHO | 18 | Prijem povratnog impulsa |
| Servo motor | 13 | Podizanje i spuštanje rampe |
| Crvena LED | 25 | Indikacija zauzetog parkinga |
| Zelena LED | 26 | Indikacija slobodnog parkinga |
| Buzzer | 14 | Zvučna signalizacija |

### Važne napomene za hardver

- ESP32 GPIO pinovi rade na 3,3 V. Ako ultrazvučni senzor na ECHO izlazu daje 5 V, koristi odgovarajući delitelj napona ili level shifter pre povezivanja na GPIO 18.
- Servo motor napajaj odgovarajućim spoljnim napajanjem prema specifikaciji serva. GND spoljnog napajanja i GND ESP32 kontrolera moraju biti povezani.
- Proveri raspored pinova na konkretnoj Wemos ploči pre povezivanja.

## Kako radi sistem

1. Kontroler periodično očitava IR i ultrazvučni senzor.
2. Ako je vozilo detektovano na ulazu, sistem otvara rampu i prelazi u stanje `ULAZI`.
3. Kada ultrazvučni senzor potvrdi prisustvo vozila, parking prelazi u stanje `ZAUZETO` i počinje merenje trajanja.
4. Cena se u firmware-u uvećava za 10 RSD po proteklom intervalu od 60 sekundi (`PRICE_PER_INTERVAL` i `BILLING_INTERVAL_MS`).
5. Kada senzor potvrdi da je vozilo napustilo parking, sistem pamti trajanje i cenu poslednje sesije, otvara rampu i prelazi u stanje `IZLAZI`.
6. Nakon prolaska vozila i ispunjenja uslova za zatvaranje, rampa se spušta, a sistem se vraća u stanje `SLOBODNO`.
7. Poseban FreeRTOS task šalje trenutno stanje backendu preko Wi-Fi mreže.

Osnovni parametri logike (udaljenosti, vremena potvrde, timeout rampe i cena) definisani su na početku `firmware/IoTRaf/main/main.c`.

## Tehnologije

| Deo sistema | Tehnologija |
|---|---|
| Mikrokontroler | Wemos LOLIN32 Lite / ESP32 |
| Firmware | C, ESP-IDF 6.1 |
| RTOS | FreeRTOS (task za HTTP slanje) |
| Komunikacija | Wi-Fi, HTTP/JSON |
| Backend | Java 21, Spring Boot 3.4.5 |
| API | Spring MVC REST |
| ORM | Spring Data JPA / Hibernate |
| Baza | PostgreSQL 16 |
| Lokalno pokretanje baze | Docker Compose |
| Web | HTML, CSS, JavaScript |

## Struktura projekta

```text
IoTRaf-Smart-Parking/
├── backend/
│   ├── docker/
│   │   └── docker-compose.yml
│   ├── src/main/java/com/example/iotrafparking/
│   │   ├── controller/
│   │   ├── dto/
│   │   ├── entity/
│   │   ├── repository/
│   │   ├── service/
│   │   └── ParkingApplication.java
│   ├── src/main/resources/
│   │   ├── static/          # Web dashboard
│   │   └── application.properties
│   ├── mvnw
│   └── pom.xml
├── firmware/
│   └── IoTRaf/
│       ├── main/
│       │   ├── main.c
│       │   ├── main_original.c
│       │   ├── parking_config.h
│       │   └── CMakeLists.txt
│       ├── CMakeLists.txt
│       └── sdkconfig.defaults
├── start-db.sh
├── start-backend.sh
├── stop-db.sh
├── reset-parking.sh
├── .gitignore
└── README.md
```

## Pokretanje na Ubuntu-u

### Preduslovi

Potrebni su:

- Ubuntu Linux.
- Java JDK 21.
- Docker Engine i Docker Compose plugin.
- ESP-IDF 6.1 za kompajliranje i flešovanje firmware-a.
- USB kabl za prvo flešovanje i serijski debug.

### 1. Preuzimanje projekta

```bash
git clone https://github.com/Aleeksa/IoTRaf-Smart-Parking.git
cd IoTRaf-Smart-Parking
```

Ako je repository kloniran pod drugim korisničkim imenom ili na drugoj lokaciji, prilagoditi putanju.

### 2. Pokretanje PostgreSQL baze

Iz glavnog foldera projekta:

```bash
chmod +x start-db.sh start-backend.sh stop-db.sh reset-parking.sh
./start-db.sh
```

Provera kontejnera:

```bash
cd backend/docker
docker compose ps
cd ../..
```

Baza koristi:

- Kontejner: `iotraf-parking-db`
- Baza: `iotraf_parking`
- PostgreSQL port u kontejneru: `5432`
- Port na računaru: `5433`
- Korisnik: `postgres`

Lokalna razvojna lozinka je definisana u `backend/docker/docker-compose.yml`. Promeniti je pre korišćenja van lokalnog razvojnog okruženja.

### 3. Pokretanje Spring Boot backenda

U drugom terminalu, iz glavnog foldera projekta:

```bash
./start-backend.sh
```

Skripta koristi JDK 21 putanju `/usr/lib/jvm/java-21-openjdk-amd64` ako `JAVA_HOME` nije već postavljen. Backend se pokreće na portu `9092`.

Provera rada:

```bash
curl http://localhost:9092/api/device/health
```

Očekivani odgovor:

```json
{"status":"OK","deviceApi":"IoTRaf Smart Parking"}
```

### 4. Otvaranje web dashboarda

U browseru otvori:

```text
http://localhost:9092/
```

Dashboard periodično osvežava podatke sa backend API-ja. Trenutni prikaz uključuje stanje parkinga, status uređaja, IR detekciju, udaljenost, rampu, trajanje i cenu parkiranja, kao i zabeležene događaje.

### 5. Provera API-ja

```bash
curl http://localhost:9092/api/parking/status
curl http://localhost:9092/api/parking/summary
curl http://localhost:9092/api/parking/events
```

## Podešavanje firmware-a

### 1. Wi-Fi i adresa backenda

Otvori fajl:

```text
firmware/IoTRaf/main/parking_config.h
```

Podesi naziv i lozinku 2,4 GHz Wi-Fi mreže, LAN IP adresu računara na kom radi backend i ID uređaja:

```c
#pragma once

#define PARKING_WIFI_SSID       "IME_WIFI_MREZE"
#define PARKING_WIFI_PASSWORD   "WIFI_LOZINKA"
#define PARKING_BACKEND_URL     "http://192.168.1.100:9092/api/device/parking/status"
#define PARKING_API_KEY         ""
#define PARKING_DEVICE_ID       "IoTRaf-ESP32-01"
#define PARKING_HTTP_TIMEOUT_MS 5000
#define PARKING_STATUS_INTERVAL_MS 2000
```

Zameni `192.168.1.100` stvarnom LAN IP adresom računara. Na Ubuntu-u je možeš proveriti komandom:

```bash
ip -4 route get 1.1.1.1
```

Uzima se IP adresa posle `src`. U URL-u se ne koristi `localhost`, jer ESP32 nije isti računar kao backend. Računar i ESP32 moraju biti na istoj mreži ili na mrežama koje dozvoljavaju međusobnu komunikaciju.

Ne postavljati stvarne Wi-Fi lozinke ili API ključeve u javni Git repository. Za javno hostovan backend koristiti HTTPS i postaviti isti API ključ u firmware-u i backend promenljivoj okruženja `PARKING_DEVICE_API_KEY`.

### 2. Kompajliranje

Aktiviraj ESP-IDF 6.1:

```bash
source ~/.espressif/v6.1.1/esp-idf/export.sh
```

Uđi u firmware folder:

```bash
cd firmware/IoTRaf
```

Podesi target za Wemos LOLIN32 Lite:

```bash
idf.py set-target esp32
```

Kompajliraj:

```bash
idf.py build
```

### 3. Flešovanje

Pronađi serijski port:

```bash
ls /dev/ttyUSB* /dev/ttyACM* 2>/dev/null
```

Zameni `/dev/ttyUSB0` stvarnim portom kontrolera:

```bash
idf.py -p /dev/ttyUSB0 flash monitor
```

Ako je port zauzet, zatvori drugi Serial Monitor ili ESP-IDF monitor koji ga koristi. Za izlazak iz monitora koristi `Ctrl + ]`.

U serijskom monitoru proveri poruke o Wi-Fi povezivanju i slanju statusa. Uspešan HTTP zahtev se prikazuje kao `Status poslat backendu (HTTP 200)`.

## REST API

| Metoda | Endpoint | Opis |
|---|---|---|
| `GET` | `/api/device/health` | Provera dostupnosti backend-a |
| `POST` | `/api/device/parking/status` | Prijem telemetrije sa ESP32 uređaja |
| `GET` | `/api/parking/status` | Lista poslednjih statusa uređaja |
| `GET` | `/api/parking/status/{deviceId}` | Status jednog uređaja |
| `GET` | `/api/parking/summary` | Zbirna statistika parking uređaja |
| `GET` | `/api/parking/events` | Poslednjih 100 događaja |
| `DELETE` | `/api/parking/reset` | Brisanje trenutne evidencije i događaja (lokalni test) |

Primer JSON poruke koju ESP32 šalje:

```json
{
  "deviceId": "IoTRaf-ESP32-01",
  "state": "SLOBODNO",
  "irDetected": false,
  "distanceCm": 78.2,
  "gateOpen": false,
  "currentCostRsd": 0,
  "currentSessionSeconds": 0,
  "lastSessionSeconds": 0,
  "lastSessionCostRsd": 0,
  "pricePerIntervalRsd": 10,
  "uptimeSeconds": 120
}
```

Ako je `PARKING_DEVICE_API_KEY` podešen u backendu, uređaj mora poslati odgovarajući HTTP header `X-API-Key`.

## Baza podataka i čuvanje podataka

Backend čuva:

- poslednje poznato stanje svakog parking uređaja u tabeli `parking_status`;
- zabeležene promene stanja, promene rampe i završene parking sesije u tabeli `parking_events`.

Uređaj šalje trenutni status približno svake 2 sekunde. Backend ne upisuje svaki takav paket kao poseban istorijski uzorak; događaji se dodaju kada se desi važna promena. Zato trenutni model nije potpuna baza vremenskih serija za svako merenje.

Dashboard može prikazati grafikon udaljenosti na osnovu uzoraka koje browser prikuplja lokalno. Ti uzorci su u `localStorage` browsera i nisu isto što i trajno čuvana telemetrija u PostgreSQL-u.

## Resetovanje evidencije

Za reset tokom lokalnog testiranja ili pre prezentacije pokreni iz glavnog foldera projekta:

```bash
./reset-parking.sh
```

Skripta poziva `DELETE /api/parking/reset`, pa backend mora biti pokrenut. Brišu se zapamćeni statusi uređaja i istorija događaja, ali se ne briše PostgreSQL baza niti Docker volumen. Uređaj će ponovo poslati status u narednom ciklusu slanja.

Isti reset možeš pozvati direktno:

```bash
curl -X DELETE http://localhost:9092/api/parking/reset
```

Ovaj endpoint je namenjen lokalnom testiranju. Ne izlagati ga javnom internetu bez autentifikacije i odgovarajuće kontrole pristupa.

## Zaustavljanje sistema

Zaustavi Spring Boot backend sa `Ctrl + C` u terminalu u kom je pokrenut.

Zaustavi PostgreSQL kontejner (podaci ostaju sačuvani):

```bash
./stop-db.sh
```

Za ponovno pokretanje baze koristi `./start-db.sh`. Ne koristiti `docker compose down -v` ako želiš da zadržiš podatke u Docker volumenu.

## Poznata ograničenja i dalji razvoj

Trenutna verzija je funkcionalna lokalna demonstracija sistema za jedno parking mesto po ESP32 kontroleru. Sledeće stavke nisu deo trenutne implementacije ili zahtevaju dodatni rad:

- MQTT komunikacija (trenutna telemetrija se šalje HTTP POST zahtevima).
- BLE provisioning Wi-Fi podešavanja.
- Čuvanje Wi-Fi kredencijala u NVS i konfiguracija bez ponovnog kompajliranja.
- Trajno čuvanje svakog merenja u PostgreSQL vremenskoj seriji.
- Autentifikacija korisnika i kontrola pristupa dashboardu.
- Produkcioni deployment na VPS-u sa domenom i HTTPS-om.

Za rad van lokalne mreže potrebno je postaviti backend i bazu na server, uključiti HTTPS i promeniti `PARKING_BACKEND_URL` na javnu HTTPS adresu. PostgreSQL port ne treba direktno izlagati javnom internetu.

---

Projekat je razvijan kao studentski IoT projekat. Kod, firmware, konfiguraciju hardvera i ponašanje sistema treba proveriti na stvarnoj opremi pre korišćenja.
