# Kreator map (Map maker)

Część dokumentacji Elemental MOBA, wersja 0.37.776, 28.11.2026

[← Spis kreatorów](README.md) · [Dokumentacja główna](../DOKUMENTACJA.md)

> **Stan: w aktywnym rozwoju (stan testowy).** Kreator działa i zapisuje prawdziwe pliki `.emap`. Folder `custom_maps/`
> jest na razie pusty — żadna własna mapa nie została jeszcze zapisana w repozytorium.
> Znaczniki [W] / [Z: …] / [AI] — patrz [legenda](README.md#7-legenda-pochodzenia-pomysłów).

---

## Spis treści

1. [Do czego służy](#1-do-czego-służy)
2. [Jak uruchomić](#2-jak-uruchomić)
3. [Układ ekranu i widok mapy](#3-układ-ekranu-i-widok-mapy)
4. [Zakładka Terrain (teren)](#4-zakładka-terrain-teren)
5. [Zakładka Objects (obiekty)](#5-zakładka-objects-obiekty)
6. [Zakładka Lanes (aleje)](#6-zakładka-lanes-aleje)
7. [Zakładka Settings (ustawienia)](#7-zakładka-settings-ustawienia)
8. [Zakładka Check (sprawdzenie)](#8-zakładka-check-sprawdzenie)
9. [Krok po kroku: nowa mapa](#9-krok-po-kroku-nowa-mapa)
10. [Krok po kroku: zmiana istniejącej mapy](#10-krok-po-kroku-zmiana-istniejącej-mapy)
11. [Plik wynikowy `.emap`](#11-plik-wynikowy-emap)
12. [Ograniczenia](#12-ograniczenia)
13. [Wskazówki](#13-wskazówki)

---

## 1. Do czego służy

Kreator map tworzy lub zmienia mapę **bez ręcznego pisania pliku**. Lewa strona: to, co edytujesz (zakładki).
Prawa strona: mapa, zawsze na żywo. [W] (U-518)

| Co | Opis |
|---|---|
| Wynik | plik `custom_maps/<id>.emap` |
| Kto go czyta | gra, trening i serwery; serwer wysyła mapę graczom |
| Zastępowanie | plik z identyfikatorem mapy wbudowanej **zastępuje** tę mapę na tym komputerze i na serwerach, które hostujesz |
| Kod | `src/apps/map_maker.cpp` (1 928 linii), format pliku: `src/game/match/map_file.cpp` |

Mapa w grze to siatka komórek (domyślna mapa: 512 × 512). Każda komórka ma powierzchnię, wysokość, przejezdność,
ściany, drzewa, krzaki i „mgły” blokujące wzrok, dźwięk, umiejętności i zmysły.

---

## 2. Jak uruchomić

| Sposób | Polecenie / miejsce |
|---|---|
| Z menu gry | Menu → *Map maker* |
| Jako program | `./build/em_map_maker` |
| Z plikiem | `./build/em_map_maker <plik>` |
| Na wybranej zakładce | `--tab N` (0 Terrain, 1 Objects, 2 Lanes, 3 Settings, 4 Check) |

---

## 3. Układ ekranu i widok mapy

![Kreator map — zakładka Terrain](../../img/28-map-maker-terrain.png)

*Zakładka Terrain: narzędzia (pędzel, prostokąt, linia, wypełnienie), symetria, paleta (trawa, piasek, lodowiec, lawa,
drzewo, krzak, skała, ściany …) i cała mapa z aleją, wieżami (T1…T3) i obiektami bazy na pustej trawie.*

### 3.1 Pasek narzędzi

| Przycisk | Co robi |
|---|---|
| *New* | nowa mapa: wybierz *Three lanes*, *Two lanes* lub *One lane* (trzy / dwie / jedna aleja) — „pusta ziemia, gotowa do malowania” |
| *Open* | mapy wbudowane i własne pliki — można zmienić i zapisać jako nową |
| *Save as new* | zapis jako nowa mapa — nigdy nie nadpisuje (identyfikator dostaje numer, np. `moja_mapa_2`) |
| *Overwrite* | nadpisuje otwarty plik; przy mapie wbudowanej — zastępuje ją; **drugie kliknięcie** potwierdza |
| *Test in practice* | zapisuje i uruchamia trening na tej mapie (`elemental_moba --practice-map <id>`) |
| *Undo* | cofa zmianę (do 30 kroków) |
| *Language* | zmienia język |

Zakładka *Check* pokazuje w nawiasie liczbę problemów, np. „Check (2)”.

### 3.2 Sterowanie widokiem mapy

| Czynność | Jak |
|---|---|
| Przybliżenie | kółko myszy |
| Przesuwanie | środkowy przycisk myszy albo `Spacja` + przeciąganie |
| Obrót widoku | *Turn left* / *Turn right* (o ćwierć obrotu) |
| Ustaw jako domyślny | *Make this view the map's default* — obraca dane mapy; wszyscy zaczynają z tym widokiem [W] (U-532) |
| Siatka komórek | przełącznik *Cell grid* |
| Strona Ziemi | przyciemnione znaczniki pokazują lustrzane odbicie (stronę drużyny Ziemi) |

---

## 4. Zakładka Terrain (teren)

### 4.1 Co maluje pędzel (*What it paints*)

| Warstwa | Wartości |
|---|---|
| *Ready made* (gotowe) | gotowe zestawy — patrz tabela 4.2 |
| *Ground* (podłoże) | 14 powierzchni; zmienia tylko podłoże, przejezdność zostaje |
| *Height* (wysokość) | poziomy od −2 do 6; **różnica 2 lub więcej poziomów jest nie do przejścia — to klify** |
| *Walking* (chodzenie) | Blocked, Walkable, Only flying, Only benders (zablokowane, przejezdne, tylko latający, tylko władający żywiołem) |
| *Wall* (ściana) | None, Ice wall, Stone wall, Metal wall |
| *Tree* (drzewo) | None, Tree, Burned, Destroyed |
| *Bush* (krzak) | None, Bush, Burned |
| *Blocks sight / sound / skills / seismic sense / heat sense* | None, Partly, Fully, Like a bush — co blokuje wzrok, dźwięk, umiejętności, zmysł sejsmiczny, zmysł ciepła |

### 4.2 Gotowe zestawy (*Ready made*)

| Zestaw | Opis z kodu |
|---|---|
| Grass | zwykła ziemia: przejezdna, można władać ziemią |
| Dry land | sucha ziemia, można nią władać |
| Sand, Stone floor, Stone road, Forest path | piasek, kamienna posadzka, kamienna droga, leśna ścieżka |
| Shallow water | przejezdna; źródło wody, ziemi i błota |
| Mud | bagno: spowalnia, można władać ziemią, pół źródła wody |
| Deep water | nieprzejezdna; pływać można tylko tam, gdzie gra pozwala |
| Glacier | woda bez limitu dla władających wodą |
| Lava | pali; oświetla okolicę |
| Wood floor / bridge | drewno / most — brak ziemi do władania |
| Metal floor | metalowa podłoga |
| Tree | blokuje ruch, wzrok i umiejętności; ogień go pali |
| Bush | ukrywa stojących w środku |
| Rock | prawdziwa skała: blokuje, można ją rozbić, jest źródłem do władania |
| Ice wall, Metal wall | ściany (metalowa przyciąga pioruny) |
| Clear objects | usuwa drzewa, krzaki i ściany, zostawia podłoże |

### 4.3 Narzędzia

| Narzędzie | Działanie |
|---|---|
| *Brush* | malowanie przeciąganiem |
| *Rectangle* | prostokąt przeciąganiem |
| *Line* | linia (szerokość = rozmiar pędzla) |
| *Fill* | wypełnia połączony obszar tego samego rodzaju |
| *Scatter* | maluje tylko część komórek — na lasy i krzaki |
| *Pick from map* | kliknij komórkę: jej wartość staje się bieżącą |

Rozmiar pędzla: **1–80**; pędzel okrągły (*Round brush*) lub kwadratowy (*Square brush*).

### 4.4 Symetria (12 trybów) [W] (U-528)

Wszystko, co malujesz, pojawia się też w pozostałych miejscach wybranej symetrii.

| Tryb | Znaczenie |
|---|---|
| Off | tylko tam, gdzie malujesz |
| Mirror of the two teams | lustro punktowe: obie drużyny mają taką samą stronę |
| Left - right / Top - bottom | oś pionowa / pozioma |
| Diagonal, falling / Diagonal, rising | oś ukośna ↘ / ↗ |
| Four corners | lewo-prawo i góra-dół razem |
| Both diagonals | obie osie ukośne |
| Four turns | ta sama rzecz obrócona 4 razy o 90° |
| All eight | wszystkie osie razem |
| Free axis | oś pod dowolnym kątem (*Angle of the axis*) |
| Turning copies | dowolna liczba kopii wokół przesuwalnego środka (*How many copies*) |

Przycisk **Copy this half to the other** kopiuje stronę Ognia (lewa górna strona przekątnej) na stronę Ziemi.

**Obiekty zawsze używają lustra dwóch drużyn** — niezależnie od wybranej symetrii malowania.

---

## 5. Zakładka Objects (obiekty)

Wybierz obiekt i kliknij na mapie. **Przeciągnij**, aby przesunąć; **prawy przycisk** usuwa.
Ustawiasz **stronę Ognia** — strona Ziemi jest zawsze jej lustrem (przyciemnione znaczniki).
Obiektów wymaganych (baza, fontanna, Kapliczka, wieże 1. i 2. poziomu, inhibitor) nie da się usunąć — można je tylko
przeciągnąć (komunikat *„this one is required: drag it instead”*).

| Obiekt | Znacznik | Opis |
|---|---|---|
| Base centre | BASE | środek bazy Ognia (wymagany) |
| Fountain | FTN | start i odrodzenie bohaterów; wokół jest sklep (wymagany) |
| Nation Shrine | NEX | zniszczenie wygrywa mecz (wymagany) |
| Pole, Spirit island | POL, ISL | opcjonalne |
| Spirit portal | POR | opcjonalny: kanałowanie przenosi do drugiego portalu |
| Shrine turret | TUR | wieże przy Kapliczce — dowolnie wiele |
| Jungle camp | CMP | spokojne duchy i zwierzęta |
| Aggressive camp | AGR | atakuje każdego, kto podejdzie |
| Buff camp | BUF | zabójca dostaje wzmocnienie |
| Dark spirit | DRK | mroczny duch |
| Epic monster | EPC | **jeden na mapie, bez lustra** |
| Any monster | MON | dowolny potwór w dowolnym miejscu; domyślnie z lustrem (*Which monster*) |
| Storm | STM | burzowe miejsce: losowe uderzenia piorunów [W] (U-562) |
| Swamp | SWP | bagno: spowalnia, źródło błota i wody [W] (U-638) |
| Volcano | VOL | wulkan z lawą, który czasem wybucha |
| Secret shop | SEC | tajny sklep z własnymi przedmiotami [Z: Dota 2] |
| Power / Bounty / Wisdom rune spot | PWR, BNT, WIS | miejsca run mocy, nagrody i mądrości [Z: Dota 2] |

---

## 6. Zakładka Lanes (aleje)

![Kreator map — zakładka Lanes](../../img/29-map-maker-lanes.png)

*Zakładka Lanes: przyciski alei, Add a lane, Remove this lane, automatyczne wieże, lustro na przeciwną aleję,
współrzędne punktów i wież oraz zaznaczona na żółto aleja.*

Aleja prowadzi od bazy Ognia do bazy Ziemi — po niej idą stwory (*minions*).

| Przycisk | Co robi |
|---|---|
| *Lane 1, 2, 3 …* | wybór alei |
| *Add a lane* | nowa aleja |
| Kliknięcie na mapie | nowy punkt na końcu alei; punkty i wieże można przeciągać; prawy przycisk usuwa |
| **Place turrets automatically** | stawia wieże (poziom 1–3) i inhibitor równo na połowie Ognia |
| *Add the base turret* | dodaje wieżę bazy |
| **Mirror to the opposite lane** | przeciwna aleja staje się lustrem tej — obie drużyny mają tę samą drogę |
| *Remove this lane* | usuwa aleję |

---

## 7. Zakładka Settings (ustawienia)

### 7.1 Podstawowe

| Ustawienie | Zakres / wartości |
|---|---|
| *Map name*, *Description* | nazwa i opis (widoczne przy wyborze mapy) |
| Paczka mapy | domyślnie `map_<id>` — te pliki gra bierze najpierw, gdy gra się na tej mapie |
| *Each team sees its own base at the bottom* | ON: mapa obraca się dla strony Ziemi; gracz może to zmienić w opcjach [W] (U-174) |
| *Map size (cells)* | 128 / 192 / 256 / 384 / 512 albo dowolnie suwakiem (64…512); poza ramką jest zablokowana głęboka woda [W] (U-577) |
| *Players per team* | 1–10 |

### 7.2 Fale stworów (*Minion waves*)

| Ustawienie | Zakres |
|---|---|
| *Melee minions* / *Ranged minions* | 0–12 w fali |
| *A siege minion every N waves* | 0–20 (0 = nigdy) |
| *First wave (s)* | 1–600 s |
| *Between waves (s)* | 5–300 s |

### 7.3 Funkcje meczu (*Match features this map turns on*)

Włączniki funkcji, domyślnie wyłączonych: odkupienie (*Buyback*), kurier, przedmioty neutralne, berło, talenty,
niewidzialność, glif. [Z: Dota 2]

### 7.4 Zasady mapy (*Rules on this map*)

**Gdzie trafiają zmiany** — trzy poziomy (późniejszy wygrywa: gra → ta mapa → wersja gry dla każdej mapy → wersja gry dla tej mapy):

| Poziom | Zapis |
|---|---|
| *This map* | w pliku `.emap` |
| *A game version: every map* | linie w `versions/<wersja>/version.txt` |
| *A game version: this map* | linie `map.<id>.…` w `versions/<wersja>/version.txt` |

Ustawienia zasad:

| Ustawienie | Wartości |
|---|---|
| Wartości zasad i co jest dozwolone | puste = wartość gry; wartość bohatera i wersja gry wygrywają z mapą |
| *Classic recall* | ON: `B` kanałuje 8 s i przenosi do bazy [Z: LoL]; OFF: przybywa towarzysz podróży |
| *Day and night* | OFF: zawsze jest dzień |
| *Skills hit structures* | OFF: umiejętności nie ranią wież, inhibitorów i kapliczek (autoataki tak) |
| Wydarzenia nieba | Solar eclipse, Full moon, Comet, Planetary alignment — każde osobno ON / OFF |
| *Length of a day (s)* | 30–600 s |
| *Vision range %* | 30–300 % |
| *Vision shape* | Eyes (210°), Circle (dookoła), Narrow cone (120°) |
| *Elevation system* | Elemental albo podobne do League / Dota / Smite [Z: LoL / Dota 2 / Smite] |
| Runy | co ile sekund runy mocy / nagrody / mądrości (0 = nigdy) [Z: Dota 2] |
| Burza, bagna, wulkany | rozmiar burzy, co ile piorun; ile bagien i wulkanów jest używanych, ich promień, co ile wybuch |
| Tekstury | własna tekstura dla każdej powierzchni (trawa, piasek, lawa …) |

### 7.5 Wygląd i dokładność

| Ustawienie | Znaczenie |
|---|---|
| *Whole-map picture covers the ground (%)* | 0 = obraz całej mapy nieużywany; 100 = zastępuje tekstury podłoża; pomiędzy — leży na nich [W] (U-326) |
| *Terrain exactly as painted* | OFF: obozy dostają polanę, baza stawy, potwory epickie brody; ON: dokładnie to, co namalowałeś |

---

## 8. Zakładka Check (sprawdzenie)

Lista grywalności. **Kliknij linię, aby zobaczyć miejsce na mapie.**

| Kolor | Znaczenie |
|---|---|
| (brak linii) | *„Everything is fine: this map can be played.”* — mapa jest grywalna |
| czerwony | nie zadziała |
| żółty | zadziała, ale nie będzie uczciwie |

Przykładowe komunikaty z kodu:

| Komunikat | Co zrobić |
|---|---|
| *You cannot walk from one fountain to the other* | połącz bazy przejezdną drogą |
| *The fountain stands on a cell nobody can walk on* | przesuń fontannę |
| *The shrine stands on a blocked cell* | przesuń Kapliczkę Narodu |
| *The terrain is not mirrored: the two sides are not equal* | użyj *Copy this half to the other* |
| *Something stands outside the playable square of the map* | przesuń obiekt do ramki |
| *A map needs at least one lane* | dodaj aleję |
| *Lane N: a point cannot be reached on foot* | popraw punkt alei |
| *Lane N: it needs two turrets and an inhibitor* | *Place turrets automatically* |
| *Lane N: it does not mirror its opposite lane* | *Mirror to the opposite lane* |

---

## 9. Krok po kroku: nowa mapa

**Cel:** własna, grywalna mapa.

1. **Nowa mapa** — *New* → wybierz liczbę alei.
2. **Teren** — zakładka *Terrain*:
   1. włącz symetrię *Mirror of the two teams*,
   2. namaluj podłoże (*Ready made* → Grass, Sand, Shallow water …),
   3. dodaj wysokości (*Height*), drzewa i krzaki (*Scatter*).
3. **Obiekty** — zakładka *Objects*: baza, fontanna, Kapliczka, obozy, potwór epicki.
4. **Aleje** — zakładka *Lanes*:
   1. narysuj punkty alei,
   2. *Place turrets automatically*,
   3. *Mirror to the opposite lane*.
5. **Ustawienia** — zakładka *Settings*: nazwa, rozmiar, liczba graczy, fale, zasady.
6. **Sprawdzenie** — zakładka *Check*, aż pojawi się *„Everything is fine”*.
7. **Zapis** — *Save as new*, podaj nazwę.
8. **Test** — *Test in practice*.
9. **Gra** — wybierz mapę przy grze lub hostowaniu. Serwer wyśle ją graczom.

---

## 10. Krok po kroku: zmiana istniejącej mapy

1. *Open* → wybierz mapę („built in” = wbudowana, „own file” = własna).
2. Zmień, co trzeba.
3. Zapisz:

| Przycisk | Wynik |
|---|---|
| *Save as new* | nowa mapa obok (oryginał zostaje) |
| *Overwrite* | własny plik: nadpisuje go; **mapa wbudowana**: plik z jej identyfikatorem zastępuje ją na tym komputerze i na Twoich serwerach — usunięcie pliku przywraca oryginał |

Drobne zmiany mapy (np. wyłączenie nocy) można też zrobić **bez pliku mapy** — w wersji gry, np.
`map.foggy_swamp.day_night = 0` w `versions/<wersja>/version.txt`.

---

## 11. Plik wynikowy `.emap`

Plik `custom_maps/<id>.emap` jest **mieszany**:

| Część | Format | Zawartość |
|---|---|---|
| Nagłówek | tekst | `EMAP1`, potem ustawienia: jedna linia = klucz i wartości oddzielone spacją |
| Komórki | binarny | `cells N`, potem pary liczb (ile komórek, wartość komórki) — kodowanie długości serii (*run-length*) |

Przykładowe linie nagłówka (format z `map_file.cpp`):

```
EMAP1
id my_map
name My map
team_size 5
base 40 471
lane 40 450 28 400 ...
camp 110 300
epic 170 170 Lion Turtle
melee 3
cells 123456
```

Inne klucze nagłówka: `desc`, `pack`, `fountain`, `nexus`, `pole`, `portal`, `structs`, `aggro_camp`, `buff_camp`,
`storm`, `swamp`, `volcano`, `secret_shop`, `rune_power / rune_bounty / rune_wisdom`, `spot`, `exact_terrain`,
`turn_for_team`, `ranged`, `siege_every`, `first_ms`, `period_ms`, `features`, `ground_picture`, linie zasad, linie
jednostek (`unit.<Nazwa>.respawn / gold / xp / sight / leash / give_up / aggressive`).

**Nie edytuj `.emap` zwykłym edytorem tekstu** — część binarna łatwo się uszkodzi. Używaj kreatora map albo linii
`map.<id>.…` w wersji gry.

Układ domyślnej mapy (współrzędne, strefy): [../../map-layout.md](../../map-layout.md).

---

## 12. Ograniczenia

| Ograniczenie | Szczegóły |
|---|---|
| Rozmiar | najwyżej 512 × 512 komórek |
| Symetria drużyn | obiekty strony Ziemi są zawsze lustrem strony Ognia — brak niesymetrycznego ustawienia drużyn |
| Potwór epicki | jeden, bez lustra |
| Obraz całej mapy | serwer go **nie wysyła** — należy do paczki zasobów mapy |
| Komórki | część binarna — edycja tylko w kreatorze |

---

## 13. Wskazówki

1. **Włącz symetrię od początku.** Mapa bez symetrii nie przejdzie sprawdzenia (żółta linia „not mirrored”).
2. **Zacznij od mapy wbudowanej**, jeśli chcesz tylko coś zmienić: *Open* → zmiana → *Save as new*.
3. **Sprawdzaj często.** Zakładka *Check* pokazuje liczbę problemów w nazwie.
4. **Klify:** różnica wysokości 2 lub więcej poziomów blokuje przejście — tak buduje się ściany terenu.
5. **Własna grafika mapy:** zrób paczkę `resourcepacks/map_<id>/` (np. tekstury, obraz całej mapy) —
   patrz [narzedzia-dodatkowe.md](narzedzia-dodatkowe.md#6-paczki-zasobów-krok-po-kroku).
