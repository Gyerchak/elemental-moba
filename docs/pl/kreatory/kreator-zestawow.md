# Kreator zestawów (Loadout maker)

Część dokumentacji Elemental MOBA, wersja 0.37.776, 28.11.2026

[← Spis kreatorów](README.md) · [Dokumentacja główna](../DOKUMENTACJA.md)

> **Stan: w aktywnym rozwoju (stan testowy).** Kreator działa i zapisuje linie wersji gry. Nie ma przycisku *Undo*.
> Znaczniki [W] / [Z: …] / [AI] — patrz [legenda](README.md#7-legenda-pochodzenia-pomysłów).

---

## Spis treści

1. [Do czego służy](#1-do-czego-służy)
2. [Jak uruchomić](#2-jak-uruchomić)
3. [Układ ekranu](#3-układ-ekranu)
4. [Pola elementu zestawu](#4-pola-elementu-zestawu)
5. [Krok po kroku: nowy element](#5-krok-po-kroku-nowy-element)
6. [Plik wynikowy i ręczna edycja](#6-plik-wynikowy-i-ręczna-edycja)
7. [Gdzie gracz to wybiera](#7-gdzie-gracz-to-wybiera)
8. [Ograniczenia i wskazówki](#8-ograniczenia-i-wskazówki)

---

## 1. Do czego służy

Kreator ustawia to, **co gracze mogą wybrać w swoich zestawach** przed meczem. [W] (U-535, U-483)

| Rodzaj (zakładka) | Klucz w pliku | Pochodzenie |
|---|---|---|
| *Keystones* (kamienie kluczowe) | `keystone` | [Z: LoL] |
| *Trees* (drzewka) | `tree` | [Z: LoL] |
| *Tree nodes* (węzły drzewek) | `node` | [Z: LoL] |
| *Shards* (odłamki) | `shard` | [Z: LoL] |
| *Classic runes* (klasyczne runy: znaki, pieczęcie, glify) | `rune` | [Z: LoL, dawne runy] |
| *Quintessences* (kwintesencje) | `quint` | [Z: LoL, dawne runy] |
| *Masteries* (maestrie) | `mastery` | [Z: LoL, dawne maestrie] |

| Co | Opis |
|---|---|
| Wynik | linie `setup.<rodzaj>.<nazwa>.<klucz> = wartość` w `versions/<wersja>/version.txt` |
| Kod | `src/apps/loadout_maker.cpp` (379 linii) |

---

## 2. Jak uruchomić

| Sposób | Polecenie / miejsce |
|---|---|
| Z menu gry | Menu → *Loadout maker* |
| Jako program | `./build/em_loadout_maker` |

---

## 3. Układ ekranu

![Kreator zestawów — kamienie kluczowe](../../img/32-loadout-maker.png)

*Strona Keystones: zakładki rodzajów, lista kamieni (Elemental Surge, Stoneheart, Tailwind, Fuel the Fire, Chi Rush)
i edycja wybranego kamienia.*

| Część | Zawartość |
|---|---|
| Pasek narzędzi | *Game version* (wybór lub *New version*), *Save*, *Use it in the game*, *Language* |
| Zakładki | 7 rodzajów (tabela w sekcji 1) |
| Lewa strona | lista elementów + **Add a new one** (dodaj nowy) |
| Prawa strona | pola wybranego elementu |

---

## 4. Pola elementu zestawu

| Pole | Klucz | Znaczenie |
|---|---|---|
| *Name* + *Rename* | `name` | nazwa (zmiana nazwy) |
| *What it does (text)* + *Set* | `desc` | opis widoczny dla gracza |
| *Theme* (tylko drzewka) | `theme` | motyw drzewka (to samo pole tekstowe, przy drzewkach zapisuje motyw) |
| *Stat it gives* | `stat` | jaką statystykę daje (nowy element startuje od `elemental_power`) |
| *How much* | `value` | ile (0–500) |
| *A percentage of that stat* | `pct` | ON = procent statystyki zamiast wartości stałej |
| *Ranks* | `max_rank` | liczba rang 1–9 (maestrie) |
| *Where does it go* | `place` | miejsce w tabeli (np. miejsce runy: Marks, Seals, Glyphs) |
| *Remove it* | `removed` | wycofuje element |

---

## 5. Krok po kroku: nowy element

1. **Wersja gry** — *Game version* → wybierz wersję albo *New version*.
2. **Rodzaj** — kliknij zakładkę, np. *Keystones*.
3. **Nowy** — *Add a new one*, wybierz miejsce (*Where does it go*), wpisz nazwę.
4. **Działanie** — *Stat it gives* i *How much* (lub procent).
5. **Opis** — *What it does (text)*, żeby gracz wiedział, co wybiera.
6. **Zapis** — *Save*.
7. **Gra** — *Use it in the game*.

Zmiana istniejącego elementu: wybierz go na liście, zmień pola, *Save*.

---

## 6. Plik wynikowy i ręczna edycja

Prawdziwe linie z `versions/balance-test/version.txt`:

```
setup.mastery.Sparks.value = +20%
setup.shard.+6 attack.value = 8
setup.shard.+6 attack.name = +8 attack
```

| Element | Znaczenie |
|---|---|
| `setup.mastery.Sparks.value = +20%` | maestria „Sparks” daje o 20 % więcej niż oficjalnie |
| `setup.shard.+6 attack.value = 8` | odłamek „+6 attack” daje teraz 8 ataku… |
| `setup.shard.+6 attack.name = +8 attack` | …i tak się nazywa |

Liczby można pisać tak samo jak w plikach bohaterów: `8`, `+20%`, `*1.5`.
Sprawdzenie bez gry: `./build/dump_content --check-version <nazwa-wersji>`.

---

## 7. Gdzie gracz to wybiera

W grze: Menu → *Loadout setups* (edytor zestawów) oraz nakładka zestawu w wyborze bohatera.

![Edytor zestawów w grze](../../img/37-loadout-setups.png)

*Edytor „Setups” w grze, zakładka Runes: lista gotowych zestawów, wybór znaków / pieczęci / glifów, kwintesencje
i podsumowanie „Gives in total”.*

---

## 8. Ograniczenia i wskazówki

| Ograniczenie | Szczegóły |
|---|---|
| Tylko statystyki | *„A new keystone gives a stat (its own rule needs code)”* — nowy element daje tylko statystykę; specjalne działanie kamienia kluczowego wymaga kodu C++ |
| Zasięg zmian | tylko w tej wersji gry |
| Brak *Undo* | popraw ręcznie albo użyj *Remove it* |

Wskazówki:

1. **Opisz element słowami** (*What it does*) — gracz nie widzi kluczy, tylko opis.
2. **Najpierw zmień istniejący element**, potem dodawaj nowe — łatwiej ocenić balans.
3. **Wersja `balance-test`** to dobry wzór do nauki składni.
