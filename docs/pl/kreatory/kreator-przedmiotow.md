# Kreator przedmiotów (Item maker)

Część dokumentacji Elemental MOBA, wersja 0.37.776, 28.11.2026

[← Spis kreatorów](README.md) · [Dokumentacja główna](../DOKUMENTACJA.md)

> **Stan: w aktywnym rozwoju (stan testowy).** Kreator działa i zapisuje linie wersji gry. Nie ma przycisku *Undo*.
> Znaczniki [W] / [Z: …] / [AI] — patrz [legenda](README.md#7-legenda-pochodzenia-pomysłów).

---

## Spis treści

1. [Do czego służy](#1-do-czego-służy)
2. [Jak uruchomić](#2-jak-uruchomić)
3. [Układ ekranu](#3-układ-ekranu)
4. [Pola przedmiotu](#4-pola-przedmiotu)
5. [Krok po kroku: nowy przedmiot](#5-krok-po-kroku-nowy-przedmiot)
6. [Krok po kroku: zmiana przedmiotu wbudowanego](#6-krok-po-kroku-zmiana-przedmiotu-wbudowanego)
7. [Plik wynikowy i ręczna edycja](#7-plik-wynikowy-i-ręczna-edycja)
8. [Ograniczenia i wskazówki](#8-ograniczenia-i-wskazówki)

---

## 1. Do czego służy

Kreator tworzy **nowe przedmioty** i **zmienia przedmioty wbudowane**. [W] (U-535)

> *„The official game never changes: items live in a game version. Players who join that version get them.”*
> (Oficjalna gra się nie zmienia: przedmioty żyją w wersji gry. Gracze, którzy dołączą do tej wersji, dostają je.)

| Co | Opis |
|---|---|
| Wynik | linie `item.<Nazwa>.<klucz> = wartość` w `versions/<wersja>/version.txt` |
| Ikona | `versions/<wersja>/pack/icons/items/<id>.png` |
| Inne linie pliku | kreator **zostawia bez zmian** — zmienia tylko linie zaczynające się od `item.` |
| Kod | `src/apps/item_maker.cpp` (430 linii), wspólne: `src/apps/maker_ui.hpp` |

---

## 2. Jak uruchomić

| Sposób | Polecenie / miejsce |
|---|---|
| Z menu gry | Menu → *Item maker* |
| Jako program | `./build/em_item_maker` |

---

## 3. Układ ekranu

![Kreator przedmiotów](../../img/30-item-maker.png)

*Lista przedmiotów z cenami po lewej; po prawej otwarty pierwszy przedmiot „Long Spear” z suwakiem ceny, miejscami na
części i suwakami statystyk.*

### 3.1 Pasek narzędzi

| Przycisk | Co robi |
|---|---|
| *Game version: …* | wybór wersji gry; *New version* = „kopia oficjalnej gry z Twoimi zmianami” |
| *New item* | nowy przedmiot (pyta o nazwę; startowa cena 500) |
| *Save* | zapis do `version.txt` (gwiazdka `*` = niezapisane zmiany) |
| *Use it in the game* | zapisuje i ustawia tę wersję w grze; trening i hostowanie działają potem na niej |
| *Language* | zmiana języka |

Pierwsza zmiana bez wybranej wersji **sama pyta o nazwę nowej wersji** (propozycja: `my-items`) — oficjalna gra zostaje.

### 3.2 Lewa i prawa strona

| Strona | Zawartość |
|---|---|
| Lewa | lista wszystkich przedmiotów z ceną, pole *Search*; gwiazdka `*` = przedmiot zmieniony w tej wersji |
| Prawa | pola wybranego przedmiotu; nagłówek pokazuje cenę, koszt przepisu i poziom (Basic, Epic, Legendary, Mythic) |

---

## 4. Pola przedmiotu

### 4.1 Podstawowe

| Pole | Wartości |
|---|---|
| *Price* | 0–6000 złota |
| *Made of (parts)* | do **3** części (ścieżka budowy) [Z: LoL] |
| *Group* | None, Boots, ElementWard, Special |
| *How many one champion may carry* | Many, One, OnePerGroup |
| *Mythic (one per champion)* | ON / OFF — jeden taki przedmiot na bohatera [Z: LoL] |
| *Taken off the shop* | ON = przedmiot wycofany ze sklepu |
| *Walks through units* | ON = noszący przechodzi przez jednostki |

### 4.2 Co daje (*What it gives*)

Suwaki stałych wartości, m.in.:

| Grupa | Statystyki |
|---|---|
| Przetrwanie | zdrowie, obrona, obrona żywiołowa, nieustępliwość (*tenacity*), odporność na wodę / ziemię / ogień / powietrze, odporność na spowolnienia |
| Atak | atak, prędkość ataku %, szansa i obrażenia krytyczne, obrażenia przy trafieniu, % maks. zdrowia przy trafieniu |
| Magia żywiołów | moc żywiołu, przyspieszenie żywiołowe i nieżywiołowe, szybkość rzucania, przebicie i śmiertelność żywiołowa, silniejsza kontrola tłumu |
| Umiejętności | prędkość, szerokość, długość, zasięg, promień umiejętności |
| Leczenie | kradzież życia, omniwampiryzm, wampiryzm zaklęć |
| Inne | prędkość ruchu (stała i %), obrażenia ścian, rozmiar modelu i hitboxu % |

**Any other stat** → *Add a stat*: dowolna inna statystyka gry, jako **wartość stała** albo **procent tej statystyki**
(*A percentage of that stat*). Przycisk `x` przy statystyce ustawia ją na 0.

### 4.3 Użycie i działanie

| Pole | Wartości |
|---|---|
| *Use (key)* | aktywna umiejętność: None, LotusTile, SpiritFlask, Falcon, Shadow, SpellImmunity, Ward, SentryWard, Cleanse, Sprint, Reveal, Stasis, Blink, Bulwark, Barrier, Use |
| *Use: cooldown (ms)* | czas odnowienia użycia |
| *Used up when used* | ON = znika po użyciu (np. totemy) |
| *Aura* | pozostałe statystyki dla sojuszników w tym zasięgu [Z: Dota 2] |
| *Sold only where this is allowed* | przedmiot sekcji: sprzedawany tylko tam, gdzie ta mechanika jest dozwolona |
| *Its stats count for* | Both, Melee, Ranged — dla kogo liczą się statystyki |

### 4.4 Ikona

*Icon (PNG), goes with the version* — wklej ścieżkę do pliku PNG lub upuść plik na okno, potem *Load*.
Ikona trafia do paczki wersji: `versions/<wersja>/pack/icons/items/<id>.png`
(`<id>` = nazwa małymi literami, `_` zamiast spacji i myślników, bez apostrofów).

---

## 5. Krok po kroku: nowy przedmiot

1. **Wersja gry** — kliknij *Game version* i wybierz wersję albo *New version* (podaj nazwę, np. `moje-przedmioty`).
2. **Nowy przedmiot** — *New item*, wpisz nazwę, *OK*.
3. **Cena i części** — ustaw *Price* i *Made of (parts)*.
4. **Statystyki** — ustaw suwaki w *What it gives*; dodaj inne przez *Add a stat*.
5. **Działanie** — opcjonalnie *Use (key)*, *Aura*, *Group*.
6. **Ikona** — wskaż plik PNG, *Load*.
7. **Zapis** — *Save*.
8. **Gra** — *Use it in the game* → trening lub hostowanie z tą wersją.

---

## 6. Krok po kroku: zmiana przedmiotu wbudowanego

1. Wybierz wersję gry (jak wyżej).
2. Kliknij przedmiot na liście po lewej (pole *Search* pomaga go znaleźć).
3. Zmień pola. Przedmiot dostaje gwiazdkę `*` na liście.
4. *Save* → *Use it in the game*.

Oficjalny przedmiot zostaje nietknięty — zmiana działa tylko w tej wersji gry.

---

## 7. Plik wynikowy i ręczna edycja

Plik `versions/<wersja>/version.txt` to zwykły tekst. Przykład (poglądowy):

```
description = Moje przedmioty
base = official-0.1
item.Long Spear.cost = 400
item.Cinder Edge.cost = 500
item.Cinder Edge.from = Long Spear
item.Cinder Edge.attack = 20
item.Cinder Edge.pct_attack_speed = 10
item.Cinder Edge.active = Sprint
item.Cinder Edge.active_cd_ms = 60000
```

| Element | Znaczenie |
|---|---|
| `description` | opis wersji (kreator dopisuje „Made with the makers”, gdy go brak) |
| `base = official-0.1` | wersja zaczyna od oficjalnej gry |
| `item.<Nazwa>.<klucz>` | jeden klucz przedmiotu; nazwa może mieć spacje |
| `pct_<statystyka>` | procent tej statystyki zamiast wartości stałej |
| `from` | części oddzielone przecinkiem |

Klucze zapisywane przez kreator: `cost`, `from`, `group`, `limit`, `active`, `active_cd_ms`, `consumed`, `aura`, `mech`,
`for_range`, `ghost`, `removed`, `mythic` oraz nazwy statystyk (`health`, `attack`, `elemental_power`, …).

**Każdy błąd w `version.txt` odrzuca całą wersję** (zostają liczby oficjalne). Sprawdzenie bez gry:

```
./build/dump_content --check-version <nazwa-wersji>
```

Więcej o wersjach gry: [narzedzia-dodatkowe.md](narzedzia-dodatkowe.md#8-własna-wersja-gry-versions-krok-po-kroku)
i [../../game-setup.md](../../game-setup.md).

---

## 8. Ograniczenia i wskazówki

| Ograniczenie | Szczegóły |
|---|---|
| Mechaniki | tylko istniejące aktywne umiejętności i efekty — nowe działanie wymaga kodu |
| Zasięg zmian | zmiany docierają do graczy **tylko** przez tę wersję gry |
| Brak *Undo* | błędną zmianę popraw ręcznie albo nie zapisuj i otwórz wersję ponownie |
| Aktywne umiejętności Dota | widoczne, ale nie do wybrania tutaj (potrzebują własnych liczb przedmiotu) |

Wskazówki:

1. **Jedna wersja na jeden eksperyment** — łatwiej porównać i wrócić.
2. **Gwiazdka na liście** pokazuje, co już zmieniłeś w tej wersji.
3. **Wersję możesz zmieniać też ręcznie** w edytorze tekstu — kreator zachowa Twoje linie spoza `item.`.
