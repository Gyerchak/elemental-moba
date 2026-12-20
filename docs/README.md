# Elemental MOBA — dokumentacja / documentation

> **Archiwum / Archive** · Poniższe podręczniki i pliki PDF opisują wersję 0.37.776.
> The manuals and PDFs below describe version 0.37.776. For current instructions, see
> the [project README](../README.md), [creator guide](creator-workflow.md) and [model workshop](model-workshop.md).

| | |
|---|---|
| **Autor / Author** | Hubert Gierczak („Gyerchak”) |
| **Wersja / Version** | 0.37.776 (protokół / protocol 37, commit `0ac5277`) |
| **Data / Date** | 28.11.2026 |
| **Licencja / License** | MIT (open source) |

> Wszystkie grafiki, modele, dźwięki i inne media są obecnie **tymczasowe (placeholdery)**, a postacie są w **stanie testowym**.
> All graphics, models, sounds and other media are currently **temporary placeholders**, and all champions are in a **test state**.

## Plan rozbudowy / expansion plan

[PlanROZBUDOWY.txt](PlanROZBUDOWY.txt) — jak wznowić i dalej rozbudowywać projekt (PL) / how to resume and keep expanding the project (in Polish).

## PDF

Jeden PDF na język — dokumentacja główna + kreatory (rozdziały 14–20) / one PDF per language — main documentation + makers (chapters 14–20):
[pdf/pl/DOKUMENTACJA.pdf](pdf/pl/DOKUMENTACJA.pdf), [pdf/en/DOCUMENTATION.pdf](pdf/en/DOCUMENTATION.pdf).
Ponowne zbudowanie po zmianach / rebuild after changes: `python3 tools/make_docs_pdf.py` (markdown-it-py + WeasyPrint).

## Polski

| Dokument | Zawartość |
|---|---|
| [pl/DOKUMENTACJA.md](pl/DOKUMENTACJA.md) | Główna dokumentacja projektu: opis, technologie, silnik, pliki, mechaniki, postacie, mapy, zrzuty ekranu, plany |
| [pl/kreatory/README.md](pl/kreatory/README.md) | Dokumentacja kreatorów (postaci, map, przedmiotów, jednostek, zestawów) i narzędzi dodatkowych |

## English

| Document | Contents |
|---|---|
| [en/DOCUMENTATION.md](en/DOCUMENTATION.md) | Main project documentation: description, technology, engine, files, mechanics, champions, maps, screenshots, plans |
| [en/creators/README.md](en/creators/README.md) | Creator tools documentation (champion, map, item, unit, loadout makers) and extra tools |

## Szczegółowe opisy techniczne / Detailed technical references (EN)

| Plik / File | Temat / Topic |
|---|---|
| [champion-file.md](champion-file.md) | Format pliku postaci `.champ` / the `.champ` champion file format |
| [own-champions.md](own-champions.md) | Własne postacie / own champions |
| [making-a-pack.md](making-a-pack.md) | Tworzenie paczek zasobów / making a resource pack |
| [game-setup.md](game-setup.md) | Setupy gry i warstwy ustawień / game setups and setting layers |
| [map-layout.md](map-layout.md), [match-layout.md](match-layout.md) | Układ mapy i meczu / map and match layout |
| [INTERACTIONS.md](INTERACTIONS.md) | Wszystkie interakcje żywiołów i terenu / every element–terrain interaction |
| [elevation-systems.md](elevation-systems.md), [stat-systems.md](stat-systems.md) | Systemy wysokości i statystyk / elevation and stat systems |
| [time-and-sky.md](time-and-sky.md) | Czas i niebo (częściowo nieaktualne — aktualne wartości w głównej dokumentacji) / time and sky (partly outdated — current values are in the main documentation) |
| [RENDER3D.md](RENDER3D.md) | Renderer 3D |

Zrzuty ekranu / screenshots: [img/](img/) (opisy / captions: [img/CAPTIONS.md](img/CAPTIONS.md)).
