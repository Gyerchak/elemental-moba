# Narzędzia dodatkowe

Część dokumentacji Elemental MOBA, wersja 0.37.776, 28.11.2026

[← Spis kreatorów](README.md) · [Dokumentacja główna](../DOKUMENTACJA.md)

> **Stan: w aktywnym rozwoju (stan testowy).** Sterowanie twarzą i dłońmi, czat głosowy między dwoma komputerami
> i instalatory nie zostały jeszcze sprawdzone przez człowieka na prawdziwym sprzęcie („only a person can check”, PLAN M35).
> Znaczniki [W] / [Z: …] / [AI] — patrz [legenda](README.md#7-legenda-pochodzenia-pomysłów).

---

## Spis treści

1. [em_server — własny serwer](#1-em_server--własny-serwer)
2. [em_voice — czat głosowy](#2-em_voice--czat-głosowy)
3. [em_face — śledzenie twarzy](#3-em_face--śledzenie-twarzy)
4. [hands/em_hands.py — śledzenie dłoni](#4-handsem_handspy--śledzenie-dłoni)
5. [em_view3d — przeglądarka i kontrola 3D](#5-em_view3d--przeglądarka-i-kontrola-3d)
6. [Paczki zasobów krok po kroku](#6-paczki-zasobów-krok-po-kroku)
7. [Własne emotki krok po kroku](#7-własne-emotki-krok-po-kroku)
8. [Własna wersja gry (versions/) krok po kroku](#8-własna-wersja-gry-versions-krok-po-kroku)
9. [main_maker — czym jest (a czym nie jest)](#9-main_maker--czym-jest-a-czym-nie-jest)
10. [Skrypty i programy pomocnicze (tools/)](#10-skrypty-i-programy-pomocnicze-tools)
11. [Narzędzia wbudowane w grę](#11-narzędzia-wbudowane-w-grę)

---

## 1. em_server — własny serwer

Serwer bez gry i bez dołączania jako gracz. Ma własne ustawienie języka. [W] (U-511, U-537)
Hostowanie ma być „tak proste jak w Minecrafcie” — sieć lokalna (LAN) i adres publiczny. [Z: Minecraft]

Kod: `src/apps/server_app.cpp` (315 linii), ustawienia: `src/net/server_config.cpp`.

### 1.1 Jak uruchomić

| Sposób | Polecenie |
|---|---|
| Okno ze wszystkimi ustawieniami | `./build/em_server` |
| Bez okna (komputer bez ekranu) | `./build/em_server --nogui` |
| Skrypt | `bash install/run-server.sh` |
| Z programu gry | `./build/elemental_moba --server --port 7777` (te same ustawienia z `server.cfg`) |
| Z menu gry | Menu → *Host a server* |

Opcje `--nogui` (nadpisują `server.cfg`): `--port N`, `--bind IP`, `--public IP`, `--map NAZWA`, `--version NAZWA`,
`--tick N`, `--unranked`, `--language KOD`. Zatrzymanie: `Ctrl+C`.

### 1.2 Okno serwera (sekcje w kolejności z kodu)

| Sekcja | Ustawienia |
|---|---|
| Górny pasek | *Language*, przycisk *Champion maker* (otwiera kreator postaci) |
| Stan | *Start server* / *Stop server*; liczba graczy, lobby / mecz, czas meczu, obciążenie tiku |
| *Identity* | nazwa na liście serwerów, port UDP, adres nasłuchu (puste = wszystkie), adres publiczny, **Find my public IP** (zapytanie STUN), wiadomość dnia, hasło (puste = każdy może dołączyć), adres LAN i publiczny z przyciskiem *Copy* |
| *Game* | wersja gry, mapa, tryb, systemy, miękki limit poziomu po 30, zasady treningu (kody, boty wypełniają drużyny), narzędzia treningu dla każdego gracza |
| *Match features (off by default)* | odkupienie, kurier, przedmioty neutralne, berło, talenty, niewidzialność, glif [Z: Dota 2] |
| *Players* | faza banów, głos (radio drużyny / blisko / jeden wspólny kanał), ranking MMR + LP [Z: LoL], dobór wg umiejętności, kolejka, akceptacja znalezionego meczu (jak w League) [Z: LoL], koniec wyboru po czasie, duplikaty nicków, unikalne nicki z rejestracją i logowaniem, wymuszenie tekstur serwera, **wysyłanie własnych bohaterów**, przekazywanie własnych emotek, widzowie, zapis powtórek, dozwolone systemy |
| *Numbers* | tik (Hz), migawka co N tików, pierwsza fala (s), czas wyboru (s, 0 = wyłączony), liczba graczy w kolejce, start nieba (min), czas na akceptację (s), minimalny czas i limit ładowania (s) |

Ważne: *„Settings count from the next start. They are kept in server.cfg”* — ustawienia działają od następnego startu.

### 1.3 Plik `server.cfg` — najważniejsze klucze

W treningu i przy zakładaniu meczu ustaw czas w **Opcje → Gra → Nowe treningi i gry na własnym serwerze → Min. czas ładowania (s)**.
Suwak przy zakładaniu meczu zmienia tę samą wartość. Po dołączeniu do cudzego serwera obowiązuje jego ustawienie.

Format: jedna linia `klucz=wartość`; brak linii = wartość domyślna. Plik leży w folderze gry i jest pomijany przez git.

| Klucz | Domyślnie | Znaczenie |
|---|---|---|
| `name` | `elemental-moba server` | nazwa na liście serwerów |
| `motd` | `Welcome!` | wiadomość dnia |
| `password` | (puste) | hasło serwera; **nigdy nie publikuj pliku z wpisanym hasłem** |
| `port` | `7777` | port UDP gry |
| `voice_port` | `0` | port głosu; 0 = port gry + 1 (7778) |
| `bind_ip` / `public_ip` | (puste) | adres nasłuchu / adres pokazywany innym |
| `version` | `official-0.1` | wersja gry serwera (`versions/<nazwa>`) |
| `map`, `mode` | `0`, `0` | mapa (numer na liście); tryb: 0 Classic, 1 Blind Pick, 2 All Random |
| `ruleset` | `0` | systemy: 0 wszystkie, 1 tylko podobne do LoL, 2 tylko do Dota, 3 do Smite |
| `tick_hz` / `snap_div` | `128` / `2` | tik symulacji i migawka co N tików |
| `first_wave_ms` | `65000` | pierwsza fala stworów (ms) |
| `pick_seconds` | `0` | czas wyboru bohatera (0 = host startuje sam) |
| `ranked` / `matchmaking` | `1` / `1` | ranking MMR + LP / wyrównywanie drużyn |
| `queue_mode` / `queue_min` | `0` / `2` | kolejka i liczba graczy do startu |
| `match_accept` / `accept_seconds` | `1` / `12` | akceptacja znalezionego meczu |
| `load_min_s` | `10` | minimalny czas ładowania w sekundach, ograniczony przez `load_max_s`. Przy 0 mecz rusza po załadowaniu gry przez wszystkich graczy. |
| `load_max_s` | `180` | limit czasu w sekundach. Jeśli ktoś nie zdąży, gracze wracają do lobby. |
| `load_pauses` | `1` | zezwala na wstrzymanie startu. Ustaw 0, aby wyłączyć tę możliwość. Po upływie limitu gra ruszy, jeśli wszyscy zakończyli ładowanie. Przerwa nie zużywa czasu z polecenia `/pause`. |
| `allow_custom_champions` | `1` | własni bohaterowie wysyłani dołączającym |
| `allow_own_emotes` | `1` | własne emotki graczy przekazywane dalej |
| `allow_spectators` / `record_replays` | `1` / `1` | widzowie / zapis powtórek |
| `registration` | `0` | unikalne nicki z rejestracją i logowaniem |
| `practice` / `practice_tools` | `0` / `0` | zasady treningu / narzędzia treningu dla wszystkich |
| `features` | `0` | włączone funkcje meczu (bity) |
| `rules`, `packs` | (puste) | linie zasad serwera (średnik między nimi), paczki lobby |
| `voice_team` / `voice_near` / `voice_all` | `1` / `1` / `0` | dozwolone kanały głosu |
| `pauses`, `pause_cooldown_s`, `pause_team_s` | `1`, `300`, `600` | pauzy w meczu |

### 1.4 Krok po kroku: serwer w sieci lokalnej (np. w kole naukowym)

1. Uruchom `./build/em_server`.
2. Ustaw *Identity* → nazwę serwera.
3. Ustaw *Game* → wersję gry i mapę.
4. Kliknij *Start server*.
5. Skopiuj adres LAN (*Copy*) i podaj go uczestnikom.
6. Uczestnicy: Menu → *Multiplayer* → połączenie bezpośrednie → wklej adres.
7. Własni bohaterowie z `custom_champions/` trafią do każdego, kto dołączy.

Dla graczy spoza sieci domowej router musi przekierować **UDP 7777** (gra) i **UDP 7778** (głos) na komputer z serwerem.
Gracz musi mieć grę z tym samym protokołem sieci (ten sam build) — inaczej serwer odmówi połączenia.

---

## 2. em_voice — czat głosowy

Osobny proces, uruchamiany **automatycznie** — nie trzeba go startować ręcznie. [W] (U-553, U-554)

| Cecha | Wartość |
|---|---|
| Kto go uruchamia | serwer gry: `em_voice --server PORT` (port gry + 1); każdy gracz: `em_voice --client HOST PORT ID TOKEN` |
| Wydajność | działa na osobnym rdzeniu procesora, więc głos nie spowalnia gry |
| Kanały | 0 — blisko (głośniej, im bliżej; obie drużyny) [Z: mod Discorda do LoL]; 1 — radio drużyny (trzask i szum na początku i końcu); 2 — wspólny kanał |
| Prywatność | serwer tylko przekazuje głosy i nic nie przechowuje |
| Dźwięk | 16 kHz, kodek IMA ADPCM, paczki po 40 ms |
| Opcje gracza | mikrofon wyłączony / naciśnij, aby mówić (`K`) / zawsze / gdy kamera widzi, że mówię; wyciszenie i głośność każdego gracza (`Tab`) [Z: Valorant] |
| Polityka serwera | które kanały są dozwolone: `voice_team`, `voice_near`, `voice_all` w `server.cfg` |

---

## 3. em_face — śledzenie twarzy

Sterowanie ruchem głowy z kamery. [W] (U-551, U-635, U-704)

| Cecha | Wartość |
|---|---|
| Kiedy działa | gra uruchamia go **tylko**, gdy sterowanie twarzą jest włączone (domyślnie wyłączone) |
| Budowa | budowany tylko, gdy znaleziono bibliotekę ONNX Runtime |
| Modele | OpenSeeFace (licencja BSD-2), folder `face_models/` |
| Wydajność | działa na dwóch ostatnich rdzeniach procesora |
| Prywatność | **nie zapisuje i nie wysyła obrazu** — wypisuje tylko liczby |

Polecenia:

| Polecenie | Działanie |
|---|---|
| `em_face --camera N [--camera-name NAZWA]` | kamera po nazwie, a gdy jej brak — N-ta (od 0) |
| `em_face --list` | lista kamer (żadna nie jest otwierana) |
| `em_face --image plik.png` | jedno zdjęcie, jedna linia — test bez kamery |

Linie wyjścia: `F face yaw pitch roll tx ty eyeL eyeR mouth gazeX gazeY noseX` (kąty głowy, oczy, usta, wzrok),
`S fps kamera` (raz na sekundę), `E komunikat` (problem, potem koniec).

W grze: głowa w górę / w dół / w bok = strzałki, otwarte usta = stop, oczy zamknięte przez 3 s = reset, przesunięcie
głowy obraca kierunki; czułość w stopniach; wskaźnik twarzy w meczu.

---

## 4. hands/em_hands.py — śledzenie dłoni

Sterowanie gestami dłoni z kamery. Ten program „posiada” kamerę, więc wysyła też linię twarzy. [W] (U-567, U-568, U-704)

| Cecha | Wartość |
|---|---|
| Wymagania | Python z pakietami: `pip install mediapipe opencv-python` |
| Modele | MediaPipe (licencja Apache 2.0): `hand_models/hand_landmarker.task`, `face_landmarker.task` |
| Kiedy działa | gra uruchamia go tylko, gdy sterowanie dłońmi jest włączone |
| Prywatność | wypisuje tylko liczby, nigdy obrazu |

Polecenia:

| Polecenie | Działanie |
|---|---|
| `python3 hands/em_hands.py --camera 0 [--camera-name NAZWA] [--face 1] [--models FOLDER]` | praca z kamerą |
| `--image PLIK` / `--video PLIK` | zdjęcie / film zamiast kamery (testy) |
| `--replay PLIK` | nagrane punkty (JSON) zamiast kamery — **nie wymaga MediaPipe** |
| `--list` | lista kamer |

Linie wyjścia: `K …` (jedna dłoń: 21 punktów w obrazie i w metrach), `F …` (twarz jak w `em_face`), `S fps kamera`,
`E komunikat` (kody: 2 brak pakietu Pythona, 3 modele, 4 / 6 kamera).

Tryby w grze:

| Tryb | Działanie |
|---|---|
| Palce = klawisze | zgięcie palca = klawisz (lewa dłoń Q W E R T, prawa A D F G B; płaskie dłonie: awans poziomu / przedmioty 1–5) |
| Gesty | szczypnięcie, pięść, dłoń, wskazanie, kciuk w górę / w dół, przesunięcia, obie pięści, złączone dłonie → akcje do ustawienia |
| Tylko ruchy władania | eksperymentalny; poziomy rosną automatycznie |

---

## 5. em_view3d — przeglądarka i kontrola 3D

Sam silnik 3D gry: teren domyślnej mapy, budowle, drzewa i N animowanych bohaterów. Służy też jako **kontrola jakości
modeli** robionych przez Blendera. Narzędzie dodane przez asystenta AI [AI] przy przejściu na prawdziwe 3D, o które
poprosił autor [W] (U-667). Kod: `debug/manual/view3d.cpp`.

![em_view3d — tłum bohaterów](../../img/33-view3d-crowd.png)

*24 animowane modele bohaterów na trawie przy brzegu morza; linia tekstu podaje tryb, MSAA, godzinę i liczbę trójkątów.*

### 5.1 Opcje

| Opcja | Znaczenie |
|---|---|
| `--units N` / `--trees N` | liczba bohaterów / drzew |
| `--quality 0..3` | jakość (0 niska … 3 ultra) |
| `--cam 0..4` | kamera startowa |
| `--size SZxWY` | rozmiar okna, np. `1600x900` |
| `--hour H` | godzina na niebie |
| `--fog` | test mgły wojny |
| `--at X,Y` / `--zoom Z` | środek tłumu (komórki) / przybliżenie |
| `--frames N` | N klatek, średni czas klatki, koniec |
| `--shot plik.png` | zrzut po `--frames` (domyślnie 90) |
| `--pack FOLDER` | paczka z modelami (domyślnie `resourcepacks/default`) |
| `--check` | sprawdza każdy `models3d/*.glb` (bez okna); kod wyjścia 1 przy błędzie |
| `--lineup [--only a,b] [--turn ST] [--anim NAZWA] [--pose F]` | wszystkie modele w rzędach |
| `--fx`, `--fx-record F --minutes M`, `--fx-replay F` | pokaz efektów umiejętności / nagranie / odtworzenie |
| `--auto-looks` | wszystkie wyglądy autoataku |

### 5.2 Klawisze

| Klawisz | Działanie |
|---|---|
| `1` … `5` | kamera: klasyczna, obracana mapa, zza pleców, pierwsza osoba, wolna (WASD, prawy przycisk = rozglądanie, Spacja / C = góra / dół) |
| `Q` / `E` | obrót |
| kółko | przybliżenie |
| `T` | godzina później |
| `F` | test mgły wojny |
| `M` | MSAA (wygładzanie krawędzi) |
| kliknięcie | wybór jednostki |
| `Esc` | wyjście |

### 5.3 Co sprawdza `--check`

Trójkąty, kości, tekstura, wymiary, animacje. Błąd, gdy: tekstura nie jest PNG lub nie jest jedna, model nie jest w metrach,
leży pod początkiem układu, jest przesunięty od środka, poza spoczynkowa ≠ poza wiązania, brak animacji `idle`,
`idle` lub `walk` się nie zapętla, ciało „rozpada się”.

![em_view3d — pokaz efektów](../../img/34-view3d-fx-showcase.png)

*Pokaz efektów (`--fx`): siatka wszystkich żywiołów (lód, ogień, woda, ziemia, powietrze, piorun …) w różnych rodzajach.*

![em_view3d — nocne jezioro](../../img/35-view3d-night-lake.png)

*Kamera z perspektywy pierwszej osoby (tryb 3) o 20:00: ciemne jezioro, drzewa i wieża na drugim brzegu.*

---

## 6. Paczki zasobów krok po kroku

Paczka zasobów podmienia grafikę, modele i dźwięki. **Pierwsza paczka, która ma plik, wygrywa.** [Z: Minecraft]
Pełny opis (po angielsku): [../../making-a-pack.md](../../making-a-pack.md).

Kolejność szukania plików:

1. moje paczki, w mojej kolejności (Options → Graphics albo krok 3 zakładki *Game loadout* w lobby),
2. paczki lobby (wybiera właściciel lobby; brakujące u mnie są pomijane),
3. paczka wersji gry (`versions/<nazwa>/pack/`) i paczka, którą wersja wskazuje (`resource_pack = …`),
4. paczka mapy (`resourcepacks/map_<id mapy>/`),
5. `default`.

**Krok po kroku:**

1. **Utwórz folder** `resourcepacks/moja_paczka/`.
2. **Dodaj `pack.txt`:**

   ```
   name = Moja paczka
   description = Jesienne kolory trawy
   kind = textures
   author = Koło naukowe
   ```

   (`kind`: full, textures, models, sounds, music, skins, map, sample, champions.)
3. **Włóż pliki pod tymi samymi ścieżkami co w `resourcepacks/default/`:**

   | Folder | Co |
   |---|---|
   | `champions/<id>/base/` | `icon.png`, `splash.png` bohatera |
   | `champions/<id>/skins/<skórka>/` | ikona, obraz, dźwięki skórki |
   | `models3d/<id>.glb` | modele 3D (`<bohater>__<skórka>.glb` = skórka, `<id>_lod.glb` = wersja z daleka) |
   | `textures/` | podłoże: jeden obrazek na powierzchnię |
   | `icons/skills/`, `icons/items/`, `icons/stats/` | ikony |
   | `screens/` | menu, ładowanie, zwycięstwo, porażka |
   | `sounds/…`, `music/` | dźwięki i muzyka (`menu.wav`, `match.wav`) |
   | `emotes/<nazwa>/emote.png` | wygląd oficjalnych emotek |
   | `data/` | linie zasad i liczb (działają, gdy paczka jest paczką lobby) |
   | `champions_data/<id>.champ` | bohaterowie, których paczka **niesie** |

4. **Warianty (opcjonalnie):** pliki numerowane `<plik>_01`, `<plik>_02`; klucz `variant.<id> = 02, 01, base` wybiera wariant.
5. **Indeks (opcjonalnie):** `python3 tools/pack_index.py resourcepacks/moja_paczka` tworzy `manifest.json`.
   Uruchom go **po każdej zmianie** (stary indeks = paczka jest przeszukiwana na dysku).
6. **Sprawdź:** `python3 tools/pack_index.py resourcepacks/moja_paczka --check`.
7. **Włącz:** Options → Graphics albo w lobby: krok 3 zakładki *Game loadout*.
8. **Skąd jest plik:** przycisk *Where each file comes from* albo
   `python3 tools/pack_index.py --sources moja_paczka --map foggy_swamp`.

Uwaga do dźwięków: kod wczytuje pliki **WAV**. Dokument angielski wspomina też `.ogg`, ale w kodzie nie znaleziono
dekodera OGG — używaj WAV.

---

## 7. Własne emotki krok po kroku

[W] (U-414)

1. **Utwórz folder** `custom_emotes/<nazwa>/` (przykład: `custom_emotes/example_wave/`).
2. **Dodaj obrazek** `emote.png` — PNG, najwyżej **256 × 256 pikseli** i **96 KB**.
3. **Opcjonalnie dodaj dźwięk** `sound.wav` — najwyżej **256 KB** (odtwarzane około 4 s).
4. **Uruchom grę.** Pierwsze 4 foldery (alfabetycznie A–Z) pojawiają się w kole emotek (`Ctrl` + przeciągnięcie prawym
   przyciskiem myszy) po 6 emotkach oficjalnych.
5. **Inni gracze** zobaczą / usłyszą je tylko, gdy:
   1. serwer pozwala na własne emotki (`allow_own_emotes=1`),
   2. włączyli w opcjach: Options → Game → *Show other players' own emotes*.

Emotki są wysyłane, gdy zatwierdzisz bohatera. Oficjalne emotki zmienia się paczką zasobów:
`resourcepacks/<paczka>/emotes/<nazwa>/emote.png` + `sounds/emote_<nazwa>.wav`.

---

## 8. Własna wersja gry (versions/) krok po kroku

Wersja gry zmienia **liczby i zasady** bez ruszania oficjalnej gry. Z wersji korzystają kreatory przedmiotów, jednostek
i zestawów. [W] (U-95)

1. **Utwórz folder** `versions/moja-wersja/` (dozwolone litery, cyfry, `-`, `_`).
2. **Utwórz `version.txt`:**

   ```
   description = Moja wersja: szybsze stwory i tańsze przedmioty
   base = official-0.1
   ```

3. **Dopisz zmiany** — jedna linia na zmianę:

   | Prefiks | Przykład |
   |---|---|
   | `champion.` | `champion.Ember Monk.hp = 570` |
   | `skill.` | `skill.Fire Bolt.cooldown_ms = 6000` |
   | `item.` / `setup.` / `unit.` / `aspect.` | (patrz kreatory) |
   | `rule.` | `rule.crit_damage = 190` |
   | `allow.` | `allow.dota = 1` |
   | `map.<id>.` / `map.*.` | `map.foggy_swamp.day_night = 0` |
   | `resource_pack = …` | paczka zasobów tej wersji |

4. **Łatki (opcjonalnie)** — blok w `version.txt` albo plik `versions/<nazwa>/patches/<łatka>.txt`:

   ```
   [patch Swamp altars]
   when.map = foggy_swamp
   when.mode = twin_altars
   champion.Ember Monk.hp = -5%
   ```

5. **Grafika wersji (opcjonalnie)** — folder `versions/<nazwa>/pack/` (np. ikony przedmiotów).
6. **Sprawdź:** `./build/dump_content --check-version moja-wersja`. **Każdy błąd odrzuca całą wersję** (zostają liczby oficjalne).
7. **Użyj:** wybierz wersję w menu gry albo przyciskiem *Use it in the game* w kreatorze; na serwerze `version=moja-wersja`
   w `server.cfg` lub `--version moja-wersja`.
8. **Gracze** dołączający do serwera dostają pliki wersji; gra zapisuje je jako „Server vN DATA”.

Gotowe wzory w `versions/`: `balance-test`, `lol-mod`, `patch-test`, `dota-6.88`, `dota-7.07`, `dota-7.23`, `dota-7.33`,
`smite-season-4`, `smite-year-12`. Opis kolejności poziomów: [../../game-setup.md](../../game-setup.md).

---

## 9. main_maker — czym jest (a czym nie jest)

Program **`em_main_maker` nie istnieje** — nie ma go w `build/` ani w opisie budowania (`CMakeLists.txt`).

| Fakt | Szczegóły |
|---|---|
| Plik | `src/apps/main_maker.cpp` (18 linii) |
| Rola | **wspólny punkt startu** wszystkich pięciu kreatorów |
| Jak działa | ten sam plik jest kompilowany 5 razy z inną stałą `EM_MAKER`: 1 postaci, 2 map, 3 przedmiotów, 4 zestawów, 5 jednostek |
| Wynik budowania | pięć programów: `em_champion_maker`, `em_map_maker`, `em_item_maker`, `em_loadout_maker`, `em_unit_maker` |

Dlatego w `build/` jest pięć kreatorów (plus `em_face`, `em_voice`, `em_server`), a brak „głównego kreatora” jest
zamierzony, a nie błędem budowania.

---

## 10. Skrypty i programy pomocnicze (tools/)

### 10.1 Programy C++ (`tools/*.cpp`, budowane przez CMake)

| Program | Do czego |
|---|---|
| `sim_run [minuty] [ziarno] [--profile] [--hash N]` | mecz botów bez okna: wynik co minutę i zwycięzca; `--profile` = czasy części symulacji; `--hash` = sprawdzenie determinizmu |
| `fuzz_templates` | buduje losowych bohaterów z szablonów `@` i sprawdza, czy gra się nie psuje |
| `dump_content` | tabela całej zawartości; `--check-champ <plik>`, `--check-version <nazwa>`, `--check-aspects`, `--interactions`, `--stat-systems`, `--audit`, `--check-icons` |
| `make_default_pack` | tymczasowe ikony, obrazy i dźwięki w `resourcepacks/default` |
| `map_preview out.ppm` | obraz domyślnej mapy, 1 piksel = 1 komórka |
| `sky_timeline` | tabela dnia, nocy, księżyca i wydarzeń nieba |
| `em_view3d` | patrz [sekcja 5](#5-em_view3d--przeglądarka-i-kontrola-3d) |

### 10.2 Skrypty Python (`tools/`, `tools/art/`, `tools/items/`)

| Skrypt | Do czego |
|---|---|
| `tools/build_shaders.py` | shadery GLSL → SPIR-V → nagłówki C++ |
| `tools/pack_index.py` | indeks paczki (`manifest.json`), `--readme`, `--check`, `--sources` |
| `tools/lang_fill.py` / `tools/lang_proof.py` | szkice brakujących polskich linii / korekta `lang/pl.txt` lokalnym modelem językowym (Ollama) |
| `debug/automated/skill_audit.py` | szuka umiejętności, których liczby przeczą opisowi |
| `tools/make_icons.py` | ikony instalatorów |
| `tools/make_bundle.sh` | folder instalacyjny / pendrive z bieżącej wersji |
| `tools/items/dota_items.py` | generuje przedmioty w stylu Dota 2 jako własne przedmioty gry |
| `tools/art/gen_art.py`, `hq_art.py`, `views_art.py`, `mob_art.py`, `gen_custom.py` | grafiki z lokalnego ComfyUI (ikony, obrazy, tekstury, widoki postaci) |
| `tools/art/install_art.py` | kopiuje grafiki do `resourcepacks/default` w rozmiarach gry |
| `tools/art/art_models.py` + `art_model_blender.py` | **obrazek → model 3D ze szkieletem** (Blender bez okna) |
| `tools/art/model_from_file.py` | przycisk kreatora postaci: obrazek lub plik 3D → model `.glb` |
| `tools/art/make_models.py`, `world_models.py`, `mode_models.py`, `spirit_models.py`, `skin_models.py` | modele: proste jednostki, budowle i rośliny, obiekty trybów, duchy fontann, skórki |
| `tools/art/glb_export.py` | jedyny eksporter Blendera używany przez wszystkie skrypty modeli |
| `tools/art/make_sounds.py`, `pl_voices.py`, `fl_*.py` | dźwięki i głosy narratora (EN / PL), dźwięki z FL Studio |
| `tools/art/stat_icons.py`, `item_icons_lol.py`, `smite_item_icons.py`, `place_textures.py` | ikony i tekstury generowane kodem |
| `hands/em_hands.py` | patrz [sekcja 4](#4-handsem_handspy--śledzenie-dłoni) |

Narzędzia graficzne i dźwiękowe korzystają z lokalnych programów AI na komputerze autora (ComfyUI, Blender, Ollama,
Piper, Chatterbox, faster-whisper) — „nic nie opuszcza tego komputera”. Zasada: nigdy ComfyUI i lokalny model językowy
jednocześnie (12 GB pamięci karty graficznej).

---

## 11. Narzędzia wbudowane w grę

To nie są osobne programy — otwiera się je z gry.

| Narzędzie | Gdzie | Co robi |
|---|---|---|
| Edytor zestawów | Menu → *Loadout setups* | zapisane zestawy: kamień kluczowy, drzewko, odłamki, runy, maestrie, aspekty, Q / F / G, plan zakupów (≤ 12 kroków), kolejność poziomów |
| Kolekcja | Menu → kolumna *Collection* | przedmioty i własne buildy, zestawy, encyklopedia bohaterów („Champions (all numbers)”), własni bohaterowie |
| Interakcje | Menu → *Interactions* | każda zasada systemów gry |
| Narzędzie treningu | w treningu | `-` / `+` rozmiar ostatniej umiejętności (`Ctrl` = hitbox), `Ctrl+Shift+R` reset, `Ctrl+Shift+S` zapis do własnego bohatera, `Ctrl+Shift+D` widok dewelopera |
| Reżyser | `F9` w powtórkach, podglądzie i treningu | kamera, czas, sekwencje kamery; `F10` nagrywanie filmu przez ffmpeg |
| Zakładka *Game loadout* | w każdym lobby | gotowe połączenia: wersja, mapa, paczki, tryb, systemy; „skąd pochodzi każdy plik” |

![Encyklopedia bohaterów w grze](../../img/38-champion-list.png)

*„Champions - every number”: lista bohaterów i pełny tekst każdej umiejętności bohatera Ember Monk z rangami, wzorami
obrażeń i czasami odnowienia. Dobre miejsce, żeby sprawdzić bohatera zrobionego w kreatorze.*
