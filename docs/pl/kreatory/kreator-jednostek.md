# Kreator jednostek (Unit maker)

Część dokumentacji Elemental MOBA, wersja 0.37.776, 28.11.2026

[← Spis kreatorów](README.md) · [Dokumentacja główna](../DOKUMENTACJA.md)

> **Stan: w aktywnym rozwoju (stan testowy).** Kreator działa i zapisuje linie wersji gry. Nie ma przycisku *Undo*.
> Znaczniki [W] / [Z: …] / [AI] — patrz [legenda](README.md#7-legenda-pochodzenia-pomysłów).

---

## Spis treści

1. [Do czego służy](#1-do-czego-służy)
2. [Jak uruchomić](#2-jak-uruchomić)
3. [Układ ekranu](#3-układ-ekranu)
4. [Pola jednostki](#4-pola-jednostki)
5. [Krok po kroku: zmiana jednostki](#5-krok-po-kroku-zmiana-jednostki)
6. [Plik wynikowy i ręczna edycja](#6-plik-wynikowy-i-ręczna-edycja)
7. [Ograniczenia i wskazówki](#7-ograniczenia-i-wskazówki)

---

## 1. Do czego służy

> *„Minions, structures and monsters set like champions: their numbers, their body and skills they cast by themselves.
> They are bots that use the game's mechanics.”*
> (Stwory, budowle i potwory ustawiane jak bohaterowie: ich liczby, ciało i umiejętności rzucane samodzielnie.
> To boty, które korzystają z mechanik gry.) [W] (U-546)

| Co | Opis |
|---|---|
| Jednostki | stwory (*minions*), budowle (wieże, inhibitory, Kapliczka Narodu), potwory (obozy, potwory epickie) |
| Wynik | linie `unit.<Nazwa>.<klucz> = wartość` w `versions/<wersja>/version.txt` |
| Kod | `src/apps/unit_maker.cpp` (291 linii) |

---

## 2. Jak uruchomić

| Sposób | Polecenie / miejsce |
|---|---|
| Z menu gry | Menu → *Unit maker* |
| Jako program | `./build/em_unit_maker` |

---

## 3. Układ ekranu

![Kreator jednostek](../../img/31-unit-maker.png)

*Lista stworów, wież, Kapliczki Narodu, duchów, bandytów, smoków itd.; otwarty „Ranged Minion” z suwakami procentów,
hitboxem i miejscami na umiejętności.*

| Część | Zawartość |
|---|---|
| Pasek narzędzi | *Game version* (wybór lub *New version*), *Save*, *Use it in the game*, *Language* — jak w kreatorze przedmiotów |
| Lewa strona | lista jednostek; gwiazdka `*` = zmieniona w tej wersji |
| Prawa strona | pola wybranej jednostki |

---

## 4. Pola jednostki

### 4.1 Liczby (procent zwykłej wartości)

Wszystkie liczby są **procentem zwykłych liczb jednostki** (100 % = bez zmian). Zakres suwaków: **10–500 %**.

| Pole | Klucz w pliku |
|---|---|
| *Health %* | `hp` |
| *Attack %* | `attack` |
| *Defence %* | `defence` |
| *Elemental defence %* | `elemental_defence` |
| *Move speed %* | `move_speed` |
| *Attack speed %* | `attack_speed` |
| *Attack range %* | `attack_range` |
| *Model and hitbox size %* | `size` |

### 4.2 Hitbox ciała

*Hitbox of the body*: Usual, Humanoid, Slim, Broad, Beast (zwykły, człekokształtny, smukły, szeroki, zwierzę) — klucz `body`.

Linia *Hitbox system now* pokazuje, jakim kołem jest ta jednostka w systemie hitboxów podobnym do League / Dota / Smite.
Ciało i rozmiar ustawione wyżej liczą się tylko w systemie Elemental-Moba. [Z: LoL / Dota 2 / Smite]

### 4.3 Umiejętności rzucane samodzielnie

*Skills it casts by itself* — **do 3** umiejętności (klucze `skill1`, `skill2`, `skill3`). Do wyboru są umiejętności
bohaterów (W E R T Y), opcje Q i umiejętności F / G — bez pasywek.

> *„It casts what is ready at the nearest enemy it can reach, without paying for it. A monster casts only at who it fights.”*
> (Rzuca to, co jest gotowe, w najbliższego wroga w zasięgu, bez kosztu. Potwór rzuca tylko w tego, z kim walczy.)

### 4.4 Powrót do oryginału

*Back to the usual* — usuwa wszystkie zmiany tej jednostki z wersji.

---

## 5. Krok po kroku: zmiana jednostki

1. **Wersja gry** — *Game version* → wybierz wersję albo *New version*.
2. **Jednostka** — kliknij ją na liście po lewej.
3. **Liczby** — ustaw procenty (np. *Health %* = 150).
4. **Ciało** — opcjonalnie *Hitbox of the body*.
5. **Umiejętności** — opcjonalnie wybierz do 3 umiejętności.
6. **Zapis** — *Save*.
7. **Gra** — *Use it in the game*.

---

## 6. Plik wynikowy i ręczna edycja

Przykład (poglądowy) w `versions/<wersja>/version.txt`:

```
description = Silniejsze stwory
base = official-0.1
unit.Ranged Minion.hp = 150
unit.Ranged Minion.attack_range = 120
unit.Ranged Minion.body = Slim
unit.Ranged Minion.skill1 = Fire Bolt
```

**Zachowanie jednostek** (nie w kreatorze, tylko ręcznie): wersja gry i plik mapy mogą mieć linie
`unit.<Nazwa>.respawn / gold / xp / sight / leash / give_up / aggressive`. Wersja wygrywa z mapą, klucz po kluczu. [W] (U-698)
Przykład z `versions/patch-test/version.txt`:

```
unit.Platypus Bear.gold = 150
map.foggy_swamp.unit.Swamp Monster.respawn = 80
```

Sprawdzenie bez gry: `./build/dump_content --check-version <nazwa-wersji>`.

---

## 7. Ograniczenia i wskazówki

| Ograniczenie | Szczegóły |
|---|---|
| Tylko procenty | liczby są procentem istniejącej jednostki — nie tworzysz nowej jednostki od zera |
| Umiejętności | najwyżej 3 |
| Zachowanie | prosta logika rzucania; brak własnej sztucznej inteligencji |
| Brak *Undo* | użyj *Back to the usual* |

Wskazówki:

1. **Zmieniaj małymi krokami** (np. 110–130 %) i testuj w treningu.
2. **Rozmiar zmienia też hitbox** — większa jednostka łatwiej obrywa umiejętnościami.
3. **Umiejętności z bohaterów** działają też na jednostkach — to dobry sposób na trudniejsze obozy w kole naukowym.
