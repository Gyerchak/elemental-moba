# Kreatory Elemental MOBA — spis i wprowadzenie

Część dokumentacji Elemental MOBA, wersja 0.37.776, 28.11.2026

[Dokumentacja główna](../DOKUMENTACJA.md) · ten plik jest spisem dokumentacji kreatorów

> **Stan: w aktywnym rozwoju (stan testowy).** Kreatory działają i zapisują prawdziwe pliki gry, ale wciąż się zmieniają.
> Część zapowiedzianych ulepszeń nie jest jeszcze w kodzie (patrz [sekcja 6](#6-stan-prac-co-jest-a-czego-jeszcze-nie-ma)).
> Ten opis zgadza się z kodem z dnia 28.11.2026 (commit `0ac5277`).

---

## Spis treści

1. [Czym są kreatory](#1-czym-są-kreatory)
2. [Dlaczego są ważne](#2-dlaczego-są-ważne)
3. [Wszystkie narzędzia w jednej tabeli](#3-wszystkie-narzędzia-w-jednej-tabeli)
4. [Wspólne zasady wszystkich kreatorów](#4-wspólne-zasady-wszystkich-kreatorów)
5. [Od pomysłu do gry — ogólny przebieg pracy](#5-od-pomysłu-do-gry--ogólny-przebieg-pracy)
6. [Stan prac: co jest, a czego jeszcze nie ma](#6-stan-prac-co-jest-a-czego-jeszcze-nie-ma)
7. [Legenda pochodzenia pomysłów](#7-legenda-pochodzenia-pomysłów)
8. [Powiązane dokumenty](#8-powiązane-dokumenty)

---

## 1. Czym są kreatory

**Kreator** (ang. *maker*) to osobny program z oknem graficznym, w którym tworzy się lub zmienia zawartość gry
**bez ręcznego pisania plików**. Kreator zapisuje dokładnie te same zwykłe pliki danych, które czyta gra.

| Pojęcie | Znaczenie |
|---|---|
| **Kreator** | program do tworzenia zawartości: bohatera, mapy, przedmiotu, jednostki lub elementów zestawu (runy, kamienie kluczowe…) |
| **Zawartość** | wszystko, co gracz widzi i czego używa w meczu: bohaterowie, mapy, przedmioty, stwory, runy |
| **Wersja gry** | folder `versions/<nazwa>/` z plikiem `version.txt`; zmienia liczby gry bez ruszania oficjalnej gry |
| **Paczka zasobów** (*resource pack*) | folder `resourcepacks/<nazwa>/` z obrazkami, modelami 3D i dźwiękami |

Najważniejsza zasada gry: **bohater, przedmiot czy jednostka to tylko wartości (liczby i nazwy)**. Każda mechanika
(np. ogłuszenie, odrzut, ściana z lodu) jest już w silniku gry. Kreator ustawia wartości istniejących mechanik —
nie dopisuje nowego kodu. [W]

Pięć kreatorów zawartości:

1. **Kreator postaci** — bohaterowie (statystyki, umiejętności, hitboxy, model, dźwięki).
2. **Kreator map** — mapy (teren, aleje, wieże, obozy potworów, zasady mapy).
3. **Kreator przedmiotów** — przedmioty ze sklepu.
4. **Kreator jednostek** — stwory (minions), budowle i potwory.
5. **Kreator zestawów** — to, co gracz wybiera przed meczem: kamienie kluczowe, drzewka, odłamki, runy, maestrie.

Do tego dochodzą **narzędzia dodatkowe**: własny serwer, czat głosowy, śledzenie twarzy i dłoni, przeglądarka 3D
i skrypty pomocnicze — opisane w [narzedzia-dodatkowe.md](narzedzia-dodatkowe.md).

---

## 2. Dlaczego są ważne

Autor gry opisał projekt tak: *„open source MOBA, z własnym silnikiem do własnego hostowania oraz z rozwiązaniami
pomagającymi poprzez serwer gamedevelopment i bardzo customizable; bardziej niż Minecraft, jeżeli o to chodzi”*. [W]

Co to oznacza w praktyce:

| Cecha | Jak działa | Dlaczego to ważne |
|---|---|---|
| **Tworzenie bez programowania** | kreator pokazuje pola, suwaki i podgląd; gra sama sprawdza poprawność po każdej zmianie | uczeń lub student może zaprojektować bohatera bez znajomości C++ |
| **Serwer rozsyła zawartość** | serwer wysyła własnych bohaterów, własne mapy i pliki wersji gry każdemu, kto dołącza [W] | nie trzeba instalować modów ręcznie: dołączasz do serwera i masz wszystko |
| **Oficjalna gra się nie zmienia** | zmiany przedmiotów, jednostek i zestawów trafiają do osobnej *wersji gry* | można eksperymentować bez ryzyka; powrót do oryginału to wybór oficjalnej wersji |
| **Szybki test** | przycisk *Test in practice* zapisuje i od razu uruchamia trening z wynikiem | krótka pętla: zmiana → test → poprawka |
| **Więcej niż mody w stylu Minecrafta** | w Minecrafcie serwer przesyła głównie skórki i paczki zasobów [Z: Minecraft]; tutaj serwer przesyła także całą rozgrywkę: bohaterów, mapy, liczby, zasady | to wsparcie tworzenia gry (*game development*) przez serwer |

**Zastosowanie w kole naukowym (propozycja):** każda osoba projektuje jednego bohatera lub mapę, prowadzący
uruchamia serwer w sieci lokalnej (LAN), a wszyscy dołączają i testują swoje projekty w jednym meczu.

---

## 3. Wszystkie narzędzia w jednej tabeli

### 3.1 Pięć kreatorów zawartości

| Kreator | Program | Co tworzy | Plik wynikowy | Opis |
|---|---|---|---|---|
| Kreator postaci (*Champion maker*) | `em_champion_maker` | bohatera: statystyki, 6 umiejętności, własne Q/F/G, hitbox, model 3D, dźwięki, aspekty, połączone umiejętności | `custom_champions/<Nazwa>.champ` (+ model, dźwięki, obrazki w `resourcepacks/default/`) | [kreator-postaci.md](kreator-postaci.md) |
| Kreator map (*Map maker*) | `em_map_maker` | mapę: teren, wysokości, aleje, wieże, obozy, potwory, fale stworów, zasady | `custom_maps/<id>.emap` | [kreator-map.md](kreator-map.md) |
| Kreator przedmiotów (*Item maker*) | `em_item_maker` | nowe przedmioty i zmiany w istniejących | linie `item.<Nazwa>.<klucz> = wartość` w `versions/<wersja>/version.txt` (+ ikony w `versions/<wersja>/pack/icons/items/`) | [kreator-przedmiotow.md](kreator-przedmiotow.md) |
| Kreator jednostek (*Unit maker*) | `em_unit_maker` | zmiany stworów, budowli i potworów: liczby, hitbox ciała, do 3 umiejętności | linie `unit.<Nazwa>.<klucz> = wartość` w `versions/<wersja>/version.txt` | [kreator-jednostek.md](kreator-jednostek.md) |
| Kreator zestawów (*Loadout maker*) | `em_loadout_maker` | kamienie kluczowe, drzewka, węzły drzewek, odłamki, klasyczne runy, kwintesencje, maestrie | linie `setup.<rodzaj>.<nazwa>.<klucz> = wartość` w `versions/<wersja>/version.txt` | [kreator-zestawow.md](kreator-zestawow.md) |

Dwie grupy kreatorów — to ważna różnica:

| Grupa | Kreatory | Gdzie zapisują | Jak trafia do innych graczy |
|---|---|---|---|
| **Własne pliki** | postaci, map | własny plik (`.champ`, `.emap`) | serwer wysyła te pliki każdemu, kto dołącza |
| **Wersja gry** | przedmiotów, jednostek, zestawów | linie w `versions/<wersja>/version.txt` | serwer uruchomiony z tą wersją przesyła ją dołączającym |

### 3.2 Narzędzia dodatkowe

| Narzędzie | Program | Do czego | Opis |
|---|---|---|---|
| Serwer | `em_server` | własny serwer gry, z oknem albo bez (`--nogui`) | [narzedzia-dodatkowe.md](narzedzia-dodatkowe.md#1-em_server--własny-serwer) |
| Czat głosowy | `em_voice` | osobny proces czatu głosowego (uruchamiany automatycznie) | [narzedzia-dodatkowe.md](narzedzia-dodatkowe.md#2-em_voice--czat-głosowy) |
| Śledzenie twarzy | `em_face` | sterowanie ruchem głowy (kamera) | [narzedzia-dodatkowe.md](narzedzia-dodatkowe.md#3-em_face--śledzenie-twarzy) |
| Śledzenie dłoni | `hands/em_hands.py` | sterowanie gestami dłoni (kamera) | [narzedzia-dodatkowe.md](narzedzia-dodatkowe.md#4-handsem_handspy--śledzenie-dłoni) |
| Przeglądarka 3D | `em_view3d` | sam silnik 3D: podgląd i sprawdzanie modeli `.glb` | [narzedzia-dodatkowe.md](narzedzia-dodatkowe.md#5-em_view3d--przeglądarka-i-kontrola-3d) |
| Paczki zasobów, emotki, wersje gry | (pliki i foldery) | własna grafika, dźwięki, emotki, własna wersja gry | [narzedzia-dodatkowe.md](narzedzia-dodatkowe.md) |

---

## 4. Wspólne zasady wszystkich kreatorów

### 4.1 Jak uruchomić

Każdy kreator można otworzyć na **trzy sposoby**:

1. **Z menu gry** — kolumna z przyciskami *Champion maker*, *Map maker*, *Item maker*, *Loadout maker*, *Unit maker*.
   Kreator otwiera się **wewnątrz okna gry**. Przycisk *Back to the game* (*Wróć do gry*) wraca do menu.
2. **Jako osobny program** z folderu gry:

   ```
   ./build/em_champion_maker
   ./build/em_map_maker
   ./build/em_item_maker
   ./build/em_loadout_maker
   ./build/em_unit_maker
   ```

3. **W zainstalowanej grze** — przez skrót w menu Start / aplikacji albo skrypt startowy, np.
   `elemental-moba --app=em_champion_maker` (plik `install/launcher.sh`).

Uwaga: jeśli w oknie gry **działa serwer**, przycisk w menu otwiera kreator jako **osobny program** (serwer używa tych
samych tabel danych, więc kreator nie może działać w tym samym oknie). [W]

### 4.2 Okno

| Cecha | Wartość w kodzie |
|---|---|
| Grafika | Vulkan (bez sterownika Vulkan program pokazuje komunikat *„This program needs Vulkan”*) |
| Rozmiar okna | postaci i map: 1600 × 900; przedmiotów, jednostek, zestawów: 1400 × 860 (okno można zmieniać) |
| Tytuł okna | np. „Elemental MOBA - Champion maker” |
| Język | przycisk w prawym górnym rogu (EN / PL); na start kreator bierze język ustawiony w grze |
| Wspólny kod | `src/client/tool_shell.cpp` (okno, mysz, klawiatura), `src/apps/maker_ui.hpp` (lista wyboru, zapis wersji gry) |

Tłumaczenie interfejsu kreatorów na polski jest jeszcze niepełne (pełne tłumaczenie jest w planach, U-756). Dlatego
w tej dokumentacji nazwy przycisków podaję **po angielsku, tak jak w kodzie**, a obok — co znaczą.

### 4.3 Obsługa — to samo w każdym kreatorze

| Czynność | Jak |
|---|---|
| Wpisanie liczby | kliknij suwak lub pole i **wpisz liczbę** z klawiatury (nie trzeba przeciągać) [W] |
| Kopiuj / wklej | `Ctrl+C` / `Ctrl+V` w polach tekstowych |
| Wczytanie pliku (obrazek, dźwięk, model) | **wklej ścieżkę** do pliku w pole albo **upuść plik** na okno (kreator postaci i przedmiotów) |
| Przewijanie list | kółko myszy |
| Podpowiedź | najedź myszą na pole — opis pojawia się w dolnym pasku |
| Wybór z listy | okno wyboru z polem *Search* (szukaj) i przyciskiem *Close* |
| Cofnij (*Undo*) | kreator postaci: do 80 kroków; kreator map: do 30 kroków; pozostałe kreatory nie mają *Undo* |

### 4.4 Zasady bezpieczeństwa zapisu [W]

1. **Save as new** (*Zapisz jako nowy*) **nigdy niczego nie nadpisuje** — gdy nazwa jest zajęta, dodaje numer
   (np. „Ash Monk 2”).
2. **Overwrite** (*Zastąp*) wymaga **drugiego kliknięcia**: przycisk zmienia się na *„Click again to overwrite”*.
3. **Oficjalna gra nigdy się nie zmienia.** Kreatory przedmiotów, jednostek i zestawów zawsze piszą do osobnej wersji gry.
4. Kreator postaci **nie zapisze** bohatera z błędem (komunikat *„fix the problem first: it would not load in the game”*).
5. Wyjście z kreatora w oknie gry z niezapisanymi zmianami wymaga drugiego kliknięcia (*„Click again: not saved”*).

### 4.5 Test w praktyce

Przycisk **Test in practice** (*Testuj w treningu*) w kreatorze postaci i map:

1. zapisuje bieżącą pracę,
2. uruchamia mecz treningowy z wynikiem:
   - w oknie gry — przechodzi od razu do treningu,
   - jako osobny program — uruchamia `elemental_moba --practice-with <plik.champ>` (bohater)
     albo `elemental_moba --practice-map <id>` (mapa).

W kreatorach przedmiotów, jednostek i zestawów odpowiednikiem jest **Use it in the game** (*Użyj w grze*):
gra ustawia wybraną wersję gry; trening i hostowanie działają potem na tej wersji.

### 4.6 Zrzuty ekranu bez człowieka (dla dokumentacji i testów)

Zmienna środowiskowa `EM_TOOL_SHOT=<plik.bmp>` każe kreatorowi zrobić zdjęcie swojego okna po chwili i się zamknąć,
np. `EM_TOOL_SHOT=map.bmp ./build/em_map_maker`. W ten sposób powstały zrzuty w tej dokumentacji.

---

## 5. Od pomysłu do gry — ogólny przebieg pracy

```
 pomysł ──► kreator ──► sprawdzenie ──► zapis pliku ──► test w treningu ──► serwer ──► gracze ──► mecz
```

| Krok | Co robisz | Szczegóły |
|---|---|---|
| 1. Pomysł | zapisz w 2–3 zdaniach, co ma robić bohater / mapa / przedmiot | zacznij od czegoś podobnego, co już istnieje |
| 2. Kreator | otwórz właściwy kreator (patrz tabela w sekcji 3) | bohatera zawsze zaczynasz od istniejącego bohatera (*Starts from*) |
| 3. Sprawdzenie | kreator sprawdza pracę na bieżąco | postaci: dolny pasek *„Cannot be used yet: …”*; map: zakładka *Check*; wersje gry: `./build/dump_content --check-version <nazwa>` |
| 4. Zapis | *Save as new* / *Overwrite* (postaci, map) albo *Save* (przedmiotów, jednostek, zestawów) | patrz tabela 5.1 |
| 5. Test | *Test in practice* lub *Use it in the game* | trening z botami |
| 6. Włączenie | bohatera: Menu → *Own champions* → włącz; mapę: wybierz ją przy grze lub hostowaniu; wersję: wybierz w menu | *Test in practice* w oknie gry sam włącza testowanego bohatera |
| 7. Serwer | uruchom serwer (`em_server` lub *Host a server*) | ustawienia w `server.cfg` |
| 8. Gracze | gracze dołączają; serwer wysyła im zawartość | patrz tabela 5.2 |
| 9. Mecz | wszyscy grają tą samą zawartością | serwer pilnuje zasad (jest „autorytatywny”) |

### 5.1 Gdzie trafiają pliki

| Co | Plik | Dodatkowe pliki |
|---|---|---|
| Bohater | `custom_champions/<Nazwa>.champ` | model `resourcepacks/default/models3d/<id>.glb`, dźwięki `resourcepacks/default/sounds/champions/<id>/`, obrazki umiejętności `resourcepacks/default/skills/<id>_<klawisz>.png`, ikona i duży obraz `resourcepacks/default/champions/<id>/base/` |
| Mapa | `custom_maps/<id>.emap` | (obraz całej mapy należy do paczki zasobów mapy) |
| Przedmioty | `versions/<wersja>/version.txt` (linie `item.`) | ikony `versions/<wersja>/pack/icons/items/<id>.png` |
| Jednostki | `versions/<wersja>/version.txt` (linie `unit.`) | — |
| Zestawy | `versions/<wersja>/version.txt` (linie `setup.`) | — |

`<id>` to nazwa małymi literami z `_` zamiast spacji (np. „Ash Monk” → `ash_monk`).

### 5.2 Jak serwer przekazuje zawartość graczom

| Zawartość | Co robi serwer | Co robi gra gracza |
|---|---|---|
| Własni bohaterowie | wysyła pliki `custom_champions/*.champ` (gdy w `server.cfg` jest `allow_custom_champions=1`, domyślnie włączone) | zapisuje je w `custom_champions/_server/` — **nigdy nie nadpisuje** własnych bohaterów gracza |
| Własne mapy | wysyła pliki `.emap` | używa map serwera |
| Wersja gry | wysyła pliki wersji (z identyfikatorem sumy kontrolnej) | zapisuje kopię jako „Server vN DATA” |
| Paczki zasobów | wysyła linie danych paczek lobby | pliki graficzne gracz musi mieć sam (brakujące są pomijane) |
| Własne emotki | przekazuje dalej (gdy `allow_own_emotes=1`) | pokazuje je, gdy gracz to włączył w opcjach |

Uwaga: serwer **nie wysyła** obrazu całej mapy (*whole-map picture*) — on należy do paczki zasobów mapy.

---

## 6. Stan prac: co jest, a czego jeszcze nie ma

| Data | Zgłoszenie autora | Stan |
|---|---|---|
| 21.11.2026 | U-707: „kreator postaci ma świetne pomysły, ale większość nie działa w praktyce — napraw” | naprawione w etapie M35 |
| — | U-718: „wszystko ma się dać ustawić, na każdy możliwy sposób” — we wszystkich pięciu kreatorach | cel stały |
| 27.11.2026 | U-730…U-734, U-743: osobne źródło ustawień dla każdego systemu gry, zwijane sekcje, płynny obrót modelu myszą, dużo więcej typów umiejętności, umiejętności z wielu części, ewolucje, folder własnych typów umiejętności | **w kolejce, jeszcze nie w kodzie** |
| 27.11.2026 | U-735: dzielenie się danymi kreatorów przez serwery | **zaplanowane, jeszcze nie w kodzie** |

---

## 7. Legenda pochodzenia pomysłów

Ta sama legenda co w [dokumentacji głównej](../DOKUMENTACJA.md):

| Znacznik | Znaczenie |
|---|---|
| **[W]** | własny pomysł autora (Hubert) |
| **[Z: LoL / Dota 2 / Smite / Minecraft / …]** | wzorowane na tej grze |
| **[AI]** | zaproponowane przez asystenta AI |

Kreatory jako całość — kreator postaci, map, przedmiotów, zestawów i jednostek, otwierane także w oknie gry — to
pomysł autora **[W]** (zgłoszenia U-510, U-518, U-529, U-535, U-546). Sposób budowy i część dodatków (np. podgląd na
żywo, budowanie modelu 3D z obrazka) zaproponował asystent AI — oznaczam to w opisach jako **[AI]**.

---

## 8. Powiązane dokumenty

| Dokument | Zawartość |
|---|---|
| [../DOKUMENTACJA.md](../DOKUMENTACJA.md) | dokumentacja główna gry (po polsku) |
| [../../champion-file.md](../../champion-file.md) | każdy klucz pliku `.champ` (po angielsku) |
| [../../own-champions.md](../../own-champions.md) | 12 własnych bohaterów jako przykłady |
| [../../making-a-pack.md](../../making-a-pack.md) | tworzenie paczek zasobów |
| [../../map-layout.md](../../map-layout.md) | układ domyślnej mapy (współrzędne) |
| [../../game-setup.md](../../game-setup.md) | kolejność: wersja → mapa → paczki → tryb → zasady |
