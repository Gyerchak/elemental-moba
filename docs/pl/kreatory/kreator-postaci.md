# Kreator postaci (Champion maker)

Część dokumentacji Elemental MOBA, wersja 0.37.776, 28.11.2026

[← Spis kreatorów](README.md) · [Dokumentacja główna](../DOKUMENTACJA.md)

> **Stan: w aktywnym rozwoju (stan testowy).** Kreator działa i zapisuje prawdziwe pliki `.champ`, ale jest wciąż
> rozwijany. Zapowiedziane ulepszenia (U-730…U-734, U-743: zwijane sekcje, płynny obrót modelu, więcej typów umiejętności,
> umiejętności z wielu części, folder własnych typów) **nie są jeszcze w kodzie**.
> Znaczniki [W] / [Z: …] / [AI] — patrz [legenda](README.md#7-legenda-pochodzenia-pomysłów).

---

## Spis treści

1. [Do czego służy](#1-do-czego-służy)
2. [Jak uruchomić](#2-jak-uruchomić)
3. [Układ ekranu](#3-układ-ekranu)
4. [Zakładka 1: Champion (bohater)](#4-zakładka-1-champion-bohater)
5. [Zakładka 2: Skills (umiejętności)](#5-zakładka-2-skills-umiejętności)
6. [Zakładka 3: Hitbox, model, sounds](#6-zakładka-3-hitbox-model-sounds)
7. [Zakładka 4: Combined abilities (połączone umiejętności)](#7-zakładka-4-combined-abilities-połączone-umiejętności)
8. [Zakładka 5: Aspects (aspekty)](#8-zakładka-5-aspects-aspekty)
9. [Krok po kroku: nowy bohater](#9-krok-po-kroku-nowy-bohater)
10. [Krok po kroku: zmiana istniejącego bohatera](#10-krok-po-kroku-zmiana-istniejącego-bohatera)
11. [Plik wynikowy `.champ` i ręczna edycja](#11-plik-wynikowy-champ-i-ręczna-edycja)
12. [Ograniczenia](#12-ograniczenia)
13. [Wskazówki](#13-wskazówki)

---

## 1. Do czego służy

Kreator postaci tworzy lub zmienia bohatera **bez ręcznego pisania pliku**. [W] (U-510, U-519)

| Co | Opis |
|---|---|
| Wynik | zwykły plik tekstowy `custom_champions/<Nazwa>.champ` |
| Dodatki | model 3D, dźwięki i obrazki kopiowane do `resourcepacks/default/` |
| Gdzie działa bohater | w treningu, na serwerach (serwer wysyła go graczom) i w Menu → *Own champions* |
| Kod | `src/apps/champion_maker.cpp` (2 927 linii) |

Najważniejsza zasada: **bohater to tylko wartości**. Każda mechanika (ogłuszenie, odrzut, ściana, tarcza…) jest już
w silniku. Kreator wybiera i ustawia istniejące mechaniki — nie tworzy nowych. [W] (U-462)

---

## 2. Jak uruchomić

| Sposób | Polecenie / miejsce |
|---|---|
| Z menu gry | Menu → *Champion maker* (otwiera się w oknie gry) |
| Jako program | `./build/em_champion_maker` |
| Z plikiem | `./build/em_champion_maker custom_champions/ash_monk.champ` — nazwa pliku z folderu `custom_champions/` |
| Z serwera | w oknie `em_server` jest przycisk *Champion maker* |

Dodatkowe opcje startu (otwierają od razu wskazane miejsce):

| Opcja | Znaczenie |
|---|---|
| `--tab N` | zakładka: 0 Champion, 1 Skills, 2 Hitbox/model/sounds, 3 Combined abilities, 4 Aspects |
| `--page N` | strona umiejętności (0 = *What it is*, 1 = *Numbers*, …) |
| `--slot c` | klawisz: `p w e r t y q f g`, albo `1`…`6` = połączenie (zakładka *Combined abilities*, `--tab 3`) |

Przykład: `./build/em_champion_maker --tab 1 --page 2 --slot w` otwiera kształt umiejętności W.

---

## 3. Układ ekranu

![Kreator postaci — zakładka Skills](../../img/26-champion-maker-skills.png)

*Zakładka Skills: klawisze P W E R T Y Q G, strony umiejętności (What it is, Numbers, Shape …), suwaki oraz podgląd na
żywo z bohaterem i manekinami testowymi na siatce.*

Ekran ma **cztery części**:

| Część | Miejsce | Zawartość |
|---|---|---|
| 1. Pasek narzędzi | góra | przyciski pliku i języka |
| 2. Panel edycji | lewa strona | 5 zakładek z polami |
| 3. Podgląd na żywo [AI] | prawa strona | model 3D, hitbox, dokładny hitbox umiejętności w czasie |
| 4. Pasek stanu | dół | podpowiedź, co się stało, i błędy |

### 3.1 Pasek narzędzi

| Przycisk | Po polsku | Co robi |
|---|---|---|
| *New* | Nowy | pusty szkic bohatera |
| *Open* | Otwórz | lista: własne pliki `.champ` i wbudowani bohaterowie |
| *Save as new* | Zapisz jako nowy | pyta o nazwę; zapisuje **obok**, nigdy nie nadpisuje (gwiazdka `*` = są niezapisane zmiany) |
| *Overwrite* | Zastąp | zapisuje w miejsce otwartego pliku; wymaga **drugiego kliknięcia** |
| *Test in practice* | Testuj w treningu | zapisuje i uruchamia trening z tym bohaterem |
| *Undo* | Cofnij | cofa ostatnią zmianę (pamięta do 80 kroków) |
| *EN / PL* | — | zmienia język |

W kreatorze postaci **nie ma** osobnego przycisku *Save* — są tylko *Save as new* i *Overwrite*.

### 3.2 Podgląd na żywo (prawa strona)

| Element | Opis |
|---|---|
| Model 3D | przeciągnięcie myszą w bok obraca model (8 kierunków) |
| Hitbox ciała | żółte koła |
| Hitbox umiejętności | dokładny kształt w czasie: celowanie, manekiny testowe, różowy *sweet spot*, obrazek umiejętności |
| Koło systemu hitboxów | niebieskie koło: jak bohater wygląda w systemie podobnym do LoL / Dota / Smite |
| Widok | *Game camera* (kamera z gry) / *From above* (z góry), suwak *Angle of the camera* (kąt kamery) [W] (U-531) |
| Czas | *Play* / *Pause* i suwak czasu |
| Liczby | np. „Damage 120 per hit … Hits 3 of 5 test dummies now” — obrażenia na sekundę i ile manekinów trafia |
| Sterowanie | kliknięcie = celowanie, kółko = przybliżenie |

### 3.3 Pasek stanu (dół)

1. **Bez błędu** — zielony napis *„Everything here is checked by the game's own rules after every change.”*
2. **Z błędem** — czerwony napis *„Cannot be used yet: <powód>”*.

Po **każdej** zmianie kreator przepuszcza cały tekst bohatera przez **ten sam parser `.champ`, którego używa gra**.
Dlatego to, co kreator pokazuje jako poprawne, na pewno wczyta się w grze.

---

## 4. Zakładka 1: Champion (bohater)

Tu ustawiasz tożsamość i statystyki.

### 4.1 Tożsamość

| Pole | Wartości | Uwagi |
|---|---|---|
| *Champion name* | dowolna, unikalna nazwa | nazwa pliku = nazwa bohatera |
| *Starts from* | wbudowany bohater | **wszystko jest kopiowane**, potem zmieniasz, co chcesz [W] (U-519) |
| *Element* | Water, Earth, Fire, Air, None | żywioł: woda, ziemia, ogień, powietrze, brak |
| *Autoattack element* | żywioł ataku, w tym kolory ognia „Fire - Red 600 … Blue 3333” | temperatura ognia zmienia siłę i kolor [W] (U-534) |
| *Autoattack look* | Auto albo jeden z wyglądów (Fireball, IceShard, Arrow, Bullet, Dagger …) | wygląd pocisku lub uderzenia |
| *Role* | Mage, Marksman, Fighter, Tank, Assassin, Support | rola (mag, strzelec, wojownik, tank, zabójca, wsparcie) |
| *Range* | Melee, Ranged | walka wręcz / z dystansu |
| *Resource* | Water, Fuel, None, Ammo, Energy, Rage, Mana | zasób na umiejętności |
| *Primary attribute (Dota)* | None, Strength, Agility, Intelligence, Universal | [Z: Dota 2] |
| *Mage* | ON / OFF | mag skaluje się z mocą żywiołu, reszta z atakiem lub mocą umiejętności |
| *Can crit* | ON / OFF | czy autoatak może trafić krytycznie |
| *Groups* | słowa, np. `Monk Warrior` | warunki umiejętności mogą o nie pytać (np. +obrażenia przeciw Duchom) |

### 4.2 Statystyki (*Stats*)

| Grupa | Pola |
|---|---|
| Podstawowe | zdrowie, atak, przyrost na poziom, moc żywiołu na poziom, obrona, obrona żywiołowa |
| Ruch i atak | prędkość ruchu, zasięg ataku (**od krawędzi do krawędzi**), prędkość ataku |
| Zasób | maksimum i regeneracja |
| Rozmiar | rozmiar modelu i hitboxu |
| Dota | atrybuty siła / zręczność / inteligencja + przyrost [Z: Dota 2] |
| Ekonomia | własna waluta za dobicie / udział w zabójstwie, procent doświadczenia |
| Własny pasek | przyrost za rzut / atak / trafienie / zabójstwo, zanikanie, efekt przy pełnym pasku |

### 4.3 Pozostałe grupy w tej zakładce

| Grupa | Co ustawia |
|---|---|
| *Own rule values* | własne wartości zasad; **puste = wartość mapy lub gry** (wersja gry może to zmienić ponownie) |
| *Autoattack* | atak w marszu, atak z głębokiej wody, trafianie ścian, ścinanie krzaków; tryby: Single, Splash, Line, Chain (pojedynczy, obszarowy, linia, łańcuch) |
| *Second form* | druga postać: wygląd, model, rozmiar, statystyki (np. `attack 20% defence 15`) |
| *Q options* | **wspólne umiejętności żywiołu do wyboru pod Q, najwyżej 6** [W] (U-535) |
| *Its own Q, F and G* | własne umiejętności Q, F, G — **tylko ten bohater** może je wybrać |
| *Talents* | poziomy 10 / 15 / 20 / 25, lewa i prawa premia (działa przy włączonej funkcji *Talents*) [Z: Dota 2] |

---

## 5. Zakładka 2: Skills (umiejętności)

### 5.1 Klawisze

Na górze są przyciski klawiszy. Każdy pokazuje nazwę swojej umiejętności.

| Klawisz | Znaczenie |
|---|---|
| **P** | pasywka (działa sama) |
| **W E R T** | zwykłe umiejętności |
| **Y** | superumiejętność (ultimate), odblokowana od poziomu 6 |
| **Q F G** | własne Q, F, G bohatera (opcjonalne) |
| Druga postać Q W E R | umiejętności w drugiej postaci |
| Ewolucja Q W E R | umiejętności po ewolucji (sekcja League) |

Przyciski nad stronami:

| Przycisk | Co robi |
|---|---|
| *Start from a skill* | zaczyna od dowolnej istniejącej umiejętności albo szablonu `@…` (potem można wszystko zmienić) |
| *Put it on another key* | przenosi na inny klawisz (*Swap with the skill on this key* — zamienia) |
| *Empty this key* | czyści klawisz |
| *ultimate: yes / no* | czy to superumiejętność |

### 5.2 Siedemnaście stron umiejętności

Każde pole ma podpowiedź. Pola sekcji League / Dota / Smite działają **tylko tam, gdzie ta sekcja jest dozwolona**.

| Nr | Strona | Co ustawia (przykłady) |
|---|---|---|
| 1 | *What it is* | nazwa, opis, **typ** (Bolt, Wave, Burst, Field, Cone, Dash, Wall, Pillar, Tornado, Shield, Heal, Haste, Blink, Transform … — 28 typów), żywioł, rodzaj obrażeń (Normal / True / Absolute), celowanie (kursor / kierunek patrzenia), ruch w trakcie rzutu |
| 2 | *Numbers* | obrażenia + na rangę, skalowanie (% mocy żywiołu, % ataku, % mocy umiejętności, % aktualnego / maks. / brakującego zdrowia), zasięg, szerokość, promień, prędkość, czas rzutu, czas odnowienia, koszt, czas trwania, opóźnienie, tik, liczba rzutów i okno ponownego rzutu, ładunki, blokady innych umiejętności, resety odnowienia |
| 3 | *Shape* | kształt hitboxu, rysowanie myszą, *sweet spot* (patrz 5.3) |
| 4 | *Change with time* | hitbox zmieniający się w czasie (patrz 5.4) [W] (U-510) |
| 5 | *Crowd control* | efekt kontroli (Stun, Root, Slow, Silence, Airborne, Frozen …), czas, siła + na rangę, tylko na *sweet spot*, zasada powtórzeń, sen, przybicie do ściany, chwytak, odepchnięcie, łańcuch |
| 6 | *Conditions* | do 4 wierszy „jeśli … to …” (`if1`…`if4`), skalowanie (księżyc, słońce, trafienia, czekanie …), znak na ziemi |
| 7 | *Projectile* | przebijanie, co zatrzymuje pocisk, przez ściany, doskok przez jednostki / pod ziemią, prawdziwy teleport, sterowanie myszą |
| 8 | *Terrain & resources* | potrzebny teren lub źródło, niszczenie drzew, palenie ziemi, odcinki ścian, wysokość |
| 9 | *Movement & objects* | doskoki, mignięcia, ściany ze śladu, ślady, strefy bez doskoków, przedmioty na ziemi |
| 10 | *Look & sound* | kolor, wypełnienie, poświata, smuga, błysk, cząsteczki, znak na ziemi, **obrazek umiejętności (PNG)**, **dźwięk rzutu (WAV)** |
| 11 | *Ranks & passive* | zasady rang, efekty pasywne (np. co N sekund, przy niskim zdrowiu), statystyki „póki nauczona” |
| 12 | *Attacks & states* | ataki, stany, zasoby |
| 13 | *Dota & Smite* | mechaniki sekcji Dota i Smite [Z: Dota 2 / Smite] |
| 14 | *League section* | mechaniki sekcji League [Z: LoL] |
| 15 | *Marks, summons, evolution* | znaki, przywołańce, ewolucja klawisza |
| 16 | *Bending* | władanie żywiołami [W] |
| 17 | *Vision & stealth* | wizja i ukrycie |

(Lista w kodzie liczy strony od *What it is* do *Vision & stealth*; *Shape*, *Change with time* i *Look & sound* mają
własny układ zamiast zwykłej listy pól.)

### 5.3 Strona *Shape* — kształt i *sweet spot*

**Kształty** (13 + Auto): Auto, Circle, Ring, Line, Rect, Cone, Arc, Square, Triangle, Ellipse, Diamond, Hexagon, Star,
Custom (koło, pierścień, linia, prostokąt, stożek, łuk, kwadrat, trójkąt, elipsa, romb, sześciokąt, gwiazda, własny).

| Funkcja | Jak działa |
|---|---|
| Wybór kształtu | kliknij ikonę; podgląd pokazuje dokładny hitbox |
| Rozmiar | suwaki zasięgu / długości, szerokości, promienia; dla Ring i Arc — *Hole in the middle* (dziura w środku) |
| **Draw the shape with the mouse** | przytrzymaj przycisk myszy w podglądzie i narysuj dowolny kształt; staje się on dokładnym hitboxem [W] (U-536) |
| Upraszczanie | narysowany kształt jest upraszczany do **najwyżej 24 narożników** [AI] (X-270) |
| Narożniki ręcznie | przy kształcie Custom: *Click in the preview to add corners* (klikaj, aby dodać narożniki), *Clear* (wyczyść) |

**Sweet spot** (*słaby punkt* — część hitboxu, która zadaje więcej obrażeń) [W] (U-461):

| Pole | Wartości |
|---|---|
| *Bonus damage %* | dodatkowe obrażenia; 0 = brak *sweet spotu* |
| Strefa | Auto, Centre (środek), Edge (krawędź), Tip (czubek), Band (pas) |
| *Its size %* | jaka część kształtu (0 = zwykła) |
| *Starts at %* | tylko dla Band: gdzie zaczyna się pas |

### 5.4 Strona *Change with time* — hitbox w czasie

Hitbox może rosnąć, maleć, pulsować albo się obracać w trakcie życia umiejętności. Między dwoma **kluczami**
zmienia się równomiernie. [W] (U-510)

| Ustawienie | Zakres |
|---|---|
| Liczba kluczy | najwyżej 6 (*Add a key*, *Remove the last key*) |
| *At % of its life* | moment klucza: 0–100 % czasu życia |
| *Size %* / *Length %* | 0–500 % |
| *Turned (degrees)* | obrót −360…360° |
| *Moved along the aim* | przesunięcie wzdłuż kierunku celowania |
| *Repeats every (ms)* | powyżej 0 = klucze się powtarzają (pulsowanie, wirowanie) |
| Szybkie przyciski | *Grows* (rośnie), *Shrinks* (maleje), *Sweeps* (zamiata), *Pulses* (pulsuje) |

Umiejętność z kilkoma rzutami (pole *Casts* na stronie *Numbers*) może mieć **osobny kształt dla każdego rzutu**
(*Cast stages*).

---

## 6. Zakładka 3: Hitbox, model, sounds

![Kreator postaci — zakładka Hitbox, model, sounds](../../img/27-champion-maker-hitbox.png)

*Koła hitboxu z suwakami, przyciski typu ciała, model 3D bohatera Ember Monk z kierunkami 0–7 i linią „Playing: idle”.*

### 6.1 Hitbox ciała

| Funkcja | Opis |
|---|---|
| Koła hitboxu | każde koło: *Forward* (do przodu), *Sideways* (w bok), *Radius* (promień), *Swing when walking* (kołysanie w marszu) |
| **Draw the hitbox with the mouse** | przytrzymaj przycisk i obrysuj ciało w podglądzie → powstają największe pasujące koła, **najwyżej 6** [W] (U-536) |
| *Hitbox size %* | zmienia **tylko hitbox**; model i animacje zostają bez zmian |
| *Hitbox system now* | pokazuje, jakim kołem bohater jest w systemie hitboxów podobnym do LoL / Dota / Smite |

### 6.2 Model 3D

| Przycisk | Co robi |
|---|---|
| *Load a model file* | wczytuje gotowy model `.glb` (ze szkieletem i animacjami) |
| *Use what it has already* | używa modelu, który bohater już ma (lub modelu bohatera bazowego) |
| *Build a model from a picture or a 3D file* | z obrazka (png / jpg / webp) lub pliku 3D (glb / gltf / fbx / obj) Blender buduje w tle model `.glb` ze szkieletem [AI] (X-252) |
| *Special: change the size of the model* | tylko gdy model ma wyglądać na większy / mniejszy niż hitbox [W] (U-536) |
| Lista animacji | *Animations in the file* — kliknięcie odtwarza animację |

Budowanie modelu: skrypt `tools/art/model_from_file.py`, wymaga zainstalowanego Blendera. Trwa kilka minut, w tym czasie
możesz dalej pracować (napis *„Blender is building the model...”*).

### 6.3 Obrazki i dźwięki (*Pictures and sounds*)

| Pole | Format | Dokąd trafia przy zapisie |
|---|---|---|
| *Icon (PNG)* | PNG | `resourcepacks/default/champions/<id>/base/icon.png` |
| *Big picture (PNG)* | PNG (duży obraz, *splash*) | `resourcepacks/default/champions/<id>/base/splash.png` |
| *Death sound (WAV)* | WAV | `resourcepacks/default/sounds/champions/<id>/death.wav` |
| Dźwięk rzutu każdej umiejętności | WAV | `resourcepacks/default/sounds/champions/<id>/cast_<klawisz>.wav` |

Plik wskazujesz, wklejając ścieżkę albo upuszczając plik na okno. Pliki robocze trafiają tymczasowo do
`resourcepacks/_maker/` (folder pomijany przez git).

---

## 7. Zakładka 4: Combined abilities (połączone umiejętności)

Sześć miejsc na połączenia (`combo1`…`combo6` w pliku). [W] (U-579, U-641)

| Rodzaj | Jak działa | Ustawienia |
|---|---|---|
| **Keys pressed together** (klawisze razem) | 2 lub 3 klawisze z Q W E R T Y F G wciśnięte razem rzucają inną umiejętność na ostatnim klawiszu | lista klawiszy, *Window (ms)* (okno czasu), *Any order* / *Only in this order* |
| **The skills meet in the world** (umiejętności spotykają się) | umiejętność przelatuje przez obszar innej albo dwa trafienia w jeden cel w ciągu 1 s | części, kto, poziom, co się rozprzestrzenia, nazwa, wynik |

Ustawienia „spotkania”:

| Pole | Wartości |
|---|---|
| *Part* (część) | klawisz / żywioł / pod-żywioł / typ umiejętności / jedna konkretna umiejętność |
| *Who* (kto) | sojusznik / własne (tylko Awatarzy) / oba |
| *Level* (poziom) | minimalny / słaby / średni / silny |
| *What spreads* | co się rozprzestrzenia przy spotkaniu |
| Wynik | *Only the level* / *Its own skill appears* (pojawia się własna umiejętność) / *Its own skill replaces them* (zastępuje je) |

Własna umiejętność wyniku ustawia się na tych samych stronach co zwykła umiejętność. Przycisk *Make it an Avatar*
zmienia bohatera w Awatara — tylko Awatarzy łączą **własne** umiejętności.

---

## 8. Zakładka 5: Aspects (aspekty)

Aspekt to mała zmiana jednej umiejętności, którą gracz wybiera w zestawie. Bohater ma **6 miejsc**, gracz wybiera **2**. [W] (U-680)

| Pole | Opis |
|---|---|
| Nazwa, opis | to, co widzi gracz |
| Zmieniane linie | np. `w.radius = +30%; w.cd_ms = -1000` (średnik między liniami) |
| *Group* | ta sama liczba 1–9 = gracz wybierze tylko jeden z nich; 0 = łączy się ze wszystkimi |
| *ultimate* | potrzebne tylko przy aspekcie superumiejętności |
| *As the base has it* / *Empty it* | jak u bohatera bazowego / wyczyść miejsce |

Aspekt zmienia **jedną** umiejętność z P W E R T Y — **nigdy Q, F ani G**.

---

## 9. Krok po kroku: nowy bohater

**Cel:** własny bohater gotowy do gry.

1. **Otwórz kreator** — Menu → *Champion maker* albo `./build/em_champion_maker`.
2. **Wybierz bazę** — w zakładce *Champion* kliknij *Starts from* i wybierz wbudowanego bohatera najbliższego pomysłowi.
   Wszystko zostaje skopiowane.
3. **Tożsamość** — wpisz nazwę, ustaw żywioł, rolę, zasób.
4. **Statystyki** — zdrowie, atak, obrona, prędkość, zasięg.
5. **Umiejętności** — w zakładce *Skills* dla każdego klawisza P W E R T Y:
   1. kliknij *Start from a skill* i wybierz szablon (np. `@bolt`) lub istniejącą umiejętność,
   2. zmień nazwę i opis na stronie *What it is*,
   3. ustaw liczby na stronie *Numbers*,
   4. ustaw kształt na stronie *Shape* i obserwuj podgląd,
   5. dodaj efekt na stronie *Crowd control*.
6. **Sprawdź dolny pasek** — popraw wszystko, co zgłasza *„Cannot be used yet”*.
7. **Hitbox i wygląd** — w zakładce *Hitbox, model, sounds*: narysuj lub dopasuj hitbox, wczytaj lub zbuduj model,
   dodaj ikonę, duży obraz i dźwięki.
8. **Opcjonalnie** — połączone umiejętności, aspekty, własne Q / F / G.
9. **Zapisz** — *Save as new*, wpisz nazwę, *Save*.
10. **Przetestuj** — *Test in practice*.
11. **Włącz w grze** — Menu → *Own champions* → włącz bohatera. Serwery wyślą go dołączającym graczom.

**Kontrola bez uruchamiania gry:**

```
./build/dump_content --check-champ custom_champions/<nazwa>.champ
```

---

## 10. Krok po kroku: zmiana istniejącego bohatera

### 10.1 Własny bohater (plik `.champ`)

1. *Open* → wybierz plik z listy.
2. Zmień, co trzeba.
3. Zapisz:
   - *Overwrite* (dwa kliknięcia) — zapis w tym samym pliku,
   - *Save as new* — kopia obok (stary plik zostaje).

### 10.2 Bohater wbudowany

1. *Open* → wybierz bohatera oznaczonego „built in”.
2. Zmień, co trzeba.
3. Wybierz sposób zapisu:

| Przycisk | Wynik |
|---|---|
| *Save as new* | **nowy** własny bohater obok wbudowanego (nazwa z numerem, np. „Ember Monk 2”) |
| *Overwrite* | plik z nazwą wbudowanego bohatera i linią `replaces = 1` — **zastępuje** wbudowanego bohatera wszędzie na tym komputerze; usunięcie pliku przywraca oryginał |

### 10.3 Zmiana z treningu

W treningu (*Practice tool*) `Ctrl+Shift+S` zapisuje zmiany rozmiarów do własnego bohatera (albo do kopii
„<nazwa> Tuned” bohatera wbudowanego). Klawisze `-` / `+` zmieniają rozmiar ostatniej umiejętności
(z `Ctrl` — hitbox).

---

## 11. Plik wynikowy `.champ` i ręczna edycja

### 11.1 Co zapisuje kreator

Plik `custom_champions/<Nazwa>.champ` to zwykły tekst w formacie `klucz = wartość`:

1. nagłówek `# made with the champion maker`,
2. `base = …` (bohater bazowy) i `name = …`,
3. klucze bohatera (`hp`, `element`, …),
4. kopie umiejętności (`w = @bolt` albo `w = Fire Whip`),
5. pola umiejętności (`w.dmg = …`),
6. połączenia (`combo1.…`), druga postać (`form.q.…`), ewolucje (`evolved.q.…`), model (`model.…`).

Linie, których kreator nie zmienia, zostają w pliku.

### 11.2 Składnia — najważniejsze zasady

| Zasada | Przykład |
|---|---|
| Jedna linia = jeden klucz | `hp = 560` |
| Komentarz | `# tekst` na początku linii albo ` # tekst` po wartości |
| Umiejętność z szablonu | `w = @circle_blast` |
| Umiejętność istniejąca | `w = Lava Pool` |
| Pole umiejętności | `<klawisz>.<pole> = wartość`, np. `w.dmg = 120` |
| Ustaw wartość | `570` albo `=570` |
| Dodaj / odejmij | `+40` / `-40` |
| Procent wartości poprzedniej | `+30%`, `-20%`, `150%` |
| Mnożenie | `*1.5` |
| **Ujemna wartość wprost** | `=-3300` (samo `-3300` znaczy „odejmij 3300”) |

### 11.3 Krótki przykład (poglądowy)

```
# Mój pierwszy bohater
base = Ember Monk              # baza: wszystko skopiowane z Ember Monk
name = Ash Monk                # nowa, unikalna nazwa
hp = 560
attack = 55
move_speed = 340
attack_range = 470             # od krawędzi do krawędzi

w = @circle_blast              # opóźniony wybuch w punkcie
w.name = Cinder Rain
w.dmg = 120
w.dmg_rank = 30                # +30 za każdą rangę powyżej 1
w.ep = 60                      # 60 % mocy żywiołu
w.radius = 180
w.cd_ms = 8000                 # odnowienie 8 s
w.sweet_pct = 40               # +40 % obrażeń w środku
w.sweet_zone = Centre
w.cc = Slow
w.cc_ms = 1500
w.cc_val = 30                  # spowolnienie 30 %
w.key1 = 0 40 40 0 0           # hitbox w czasie: na początku 40 % …
w.key2 = 100 150 150 0 0       # … na końcu 150 % (rośnie)

aspect1.name = Wide Rain
aspect1.desc = Cinder Rain is 30 % wider
aspect1.change = w.radius = +30%
aspect1.group = 1
```

Przed użyciem sprawdź plik poleceniem `./build/dump_content --check-champ custom_champions/ash_monk.champ`.
Przy **jakimkolwiek** błędzie (nieznany klucz, zła liczba) gra pomija plik i podaje powód.

Pełna lista kluczy (po angielsku): [../../champion-file.md](../../champion-file.md).
Przykłady gotowych bohaterów: [../../own-champions.md](../../own-champions.md) i pliki `custom_champions/kit_*.champ`.

---

## 12. Ograniczenia

| Ograniczenie | Szczegóły |
|---|---|
| Baza jest wymagana | bohater zawsze zaczyna od wbudowanego bohatera (`base =`) |
| Liczby limitów | najwyżej 6 aspektów (3 na umiejętność), 6 połączeń, 6 opcji Q, 6 kół hitboxu, 6 kluczy czasu, 24 narożniki kształtu |
| Zasady zestawu (`kit_ok`) | najwyżej **1** umiejętność „kliknij we wroga”; obrażenia nie-maga muszą skalować się z atakiem lub mocą umiejętności |
| Błąd = brak bohatera | każdy błąd parsera sprawia, że plik jest pomijany |
| Modele | budowanie modelu wymaga Blendera i trwa minuty |
| Nowe mechaniki | wymagają kodu C++ — kreator ustawia tylko wartości istniejących mechanik |
| Biblioteka własnych typów | folder własnych typów umiejętności (U-734) jeszcze nie istnieje |

---

## 13. Wskazówki

1. **Zacznij od podobnego bohatera.** *Starts from* oszczędza najwięcej pracy.
2. **Patrz na podgląd po każdej zmianie.** Manekiny pokazują, ile celów trafiasz; liczby pokazują obrażenia na sekundę.
3. **Czytaj dolny pasek.** Gdy jest czerwony, kreator nie zapisze bohatera.
4. **Zapisuj często jako nowy.** *Save as new* nigdy niczego nie psuje.
5. **Komentarze z ręcznej edycji znikają po zapisie w kreatorze.** Kreator odtwarza plik z kluczy — linie zaczynające
   się od `#` nie są zachowywane. Notatki trzymaj w osobnym pliku.
6. **Ujemne liczby w pliku pisz z `=`** (np. `w.cd_rank = =-500`), inaczej oznaczają odejmowanie od wartości bazowej.
7. **Sprawdzaj bez gry:** `./build/dump_content --check-champ <plik>`.
