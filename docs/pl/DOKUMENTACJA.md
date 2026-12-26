# Elemental MOBA — Dokumentacja projektu

| | |
|---|---|
| **Autor** | Hubert Gierczak („Gyerchak”) |
| **Wersja** | 0.37.776 (protokół sieciowy 37, commit `0ac5277`) |
| **Data dokumentacji** | 28.11.2026 |
| **Okres prac** | 23.10.2026 – 28.11.2026 (776 commitów; 23.10 — pierwszy plan, 25.10 — pierwszy commit) |
| **Prompty autora** | **431** promptów · **176 113** znaków · średnio **409** znaków na prompt (główna sesja budowy 23.10–28.11.2026; liczone tylko teksty wpisane przez autora, bez komunikatów systemowych i wyników narzędzi) |
| **Plan rozbudowy** | [PlanROZBUDOWY.txt](../PlanROZBUDOWY.txt) — jak wznowić i dalej rozbudowywać projekt |
| **Licencja** | MIT (open source) |
| **Status** | wczesna wersja rozwojowa (projekt długoterminowy) |
| **Narzędzia pomocnicze** | Claude Code przez Agent Code (modele Claude Opus 5.5, Fable 5.2, Sonnet 5.5, Haiku 5.5); git + GitHub (+ GitHub Actions); CMake + Ninja; GCC / Clang (C++23); Python 3; Blender; ComfyUI; FL Studio; Ollama — szczegóły w rozdziałach 1 i 3 |

Dokumentacja w języku angielskim: [../en/DOCUMENTATION.md](../en/DOCUMENTATION.md)
Dokumentacja kreatorów (postaci, map, przedmiotów, zestawów, jednostek): [kreatory/README.md](kreatory/README.md)

> **Ważne:** wszystkie grafiki, modele 3D, animacje, dźwięki, muzyka i inne media w grze są obecnie
> **tymczasowe (placeholdery)**. Służą tylko do tego, żeby gra „miała jakiś wygląd” podczas budowy
> mechanik. Każdy z tych elementów może zostać poprawiony lub całkowicie wymieniony.

---

## Spis treści

**Część 1 — projekt i technika**

0. Legenda oznaczeń
1. Narzędzia pomocnicze użyte do tworzenia grafik, modeli i dźwięków
2. Opis projektu
3. Rozwiązania systemowe i technologie
4. Budowa silnika — spis elementów
5. Pliki gry — rodzaje, położenie i ręczna edycja

**Część 2 — gra**

6. Mechaniki gry
7. Mechaniki postaci — co można zakodować
8. Mapy
9. Przykładowe postacie (stan testowy)
10. Funkcje przełączalne, nieużywane i możliwe
11. Grafika i media — stan obecny
12. Jak gra wygląda teraz — zrzuty ekranu
13. Plany rozwoju

**Część 3 — kreatory** (w PDF na końcu tego dokumentu; w repozytorium osobne pliki w `kreatory/`)

14. [Kreatory — spis i wprowadzenie](kreatory/README.md)
15. [Kreator postaci](kreatory/kreator-postaci.md)
16. [Kreator map](kreatory/kreator-map.md)
17. [Kreator przedmiotów](kreatory/kreator-przedmiotow.md)
18. [Kreator jednostek](kreatory/kreator-jednostek.md)
19. [Kreator zestawów](kreatory/kreator-zestawow.md)
20. [Narzędzia dodatkowe](kreatory/narzedzia-dodatkowe.md)

---

## 0. Legenda oznaczeń

Dokumentacja odróżnia trzy źródła pomysłów. Ten sam znacznik jest używany w obu częściach.

### 0.1 Znaczniki pochodzenia pomysłu

| Znacznik | Znaczenie | Przykład |
|---|---|---|
| **[W]** | **własny pomysł autora** (Huberta) — według naszej wiedzy nie występuje w podstawowych wersjach innych gier MOBA (League of Legends, Dota 2, Smite) | teren zapisany jako 32-bitowa komórka, którą umiejętności podnoszą i obniżają |
| **[Z: LoL]** | **wzorowane** na League of Legends | system draftu (wybór i bany) |
| **[Z: Dota 2]** | wzorowane na Dota 2 | kurier, „deny” własnych jednostek |
| **[Z: Smite]** | wzorowane na Smite | kamera zza pleców postaci |
| **[Z: Minecraft]** | wzorowane na Minecrafcie | kolejność paczek zasobów, łatwe hostowanie serwera |
| **[Z: …]** | wzorowane na innej grze — jej nazwa jest podana | [Z: Margonem], [Z: Europa Universalis 4] |
| **[AI]** | **zaproponowane przez asystenta AI** (Claude) i zaakceptowane przez autora | serwer autorytatywny, częstotliwość symulacji 128 Hz |

Zasady łączenia znaczników:

1. **[W] + [Z: …]** — pomysł autora, który łączy lub rozwija coś, co istnieje w innej grze.
   Przykład: zmysł sejsmiczny (w LoL podobne „widzenie spod ziemi” ma jedna postać, Rek'Sai — u nas to cały system zmysłów).
2. **[Z: …] + [AI]** — autor poprosił o rozwiązanie „jak w grze X”, a asystent dobrał szczegóły i liczby.
3. Motywy z serialu *Avatar: Legenda Aanga* / *Legenda Korry* (to serial, nie gra MOBA) są oznaczane **[W]**,
   jeśli mechanika wynikająca z motywu jest pomysłem autora. Uniwersum Avatar jest **tylko źródłem tematu** (zob. 2.1).
4. Ocena „nie występuje w innych MOBA” jest oceną z ogólnej znajomości tych gier, nie pełnym przeglądem rynku.

### 0.2 Znaczniki w kodzie i w plikach projektu

Każdy element planu i każdy fragment kodu ma w komentarzu dokładnie jeden znacznik. Dzięki temu w każdej chwili
wiadomo, skąd dana funkcja pochodzi (np. `// [U-133]` w kodzie C++).

| Znacznik w kodzie | Plik z opisem | Znaczenie | Liczba |
|---|---|---|---|
| `[U-xx]` | `SPEC.md` | **plan użytkownika** — pomysły Huberta (spisane z jego plików w `zrodla/`) | 756 punktów (U-01 … U-756) |
| `[X-xx]` | `ENGINE-EXTRAS.md` | **dodatki asystenta AI** — rzeczy potrzebne silnikowi MOBA lub propozycje twórcze; zaakceptowane przez autora 23.10.2026, nadal można je zmienić lub usunąć | 300 pozycji (X-01 … X-303) |
| `[?-xx]` | `OPEN-QUESTIONS.md` | **pytanie otwarte** — plan był niejasny; zapisano przyjęte założenie i odpowiedź autora | 53 pytania |

Jak to się przekłada na legendę z punktu 0.1:

| W kodzie | W tej dokumentacji |
|---|---|
| `[U-xx]` — autor opisał pomysł własnymi słowami | **[W]** |
| `[U-xx]` — autor napisał „jak w League / Docie / Smite / Minecrafcie” | **[Z: …]** (pomysł zgłosił autor, ale wzorem jest inna gra) |
| `[X-xx]` | **[AI]** |

W rozdziałach technicznych (3–5) przy decyzjach technicznych podawany jest też numer z kodu,
np. „Vulkan [U-496]” albo „ENet [X-01]”, żeby można było sprawdzić źródło w `SPEC.md` lub `ENGINE-EXTRAS.md`.

---

## 1. Narzędzia pomocnicze użyte do tworzenia grafik, modeli i dźwięków

> **Wszystkie grafiki, modele, animacje, dźwięki i inne media są obecnie TYMCZASOWE (placeholdery).**
> Powstały automatycznie, lokalnie, na komputerze autora („nic nie opuszcza tego komputera” — komentarz w `tools/art/hq_art.py`).
> Mogą być poprawione w każdym aspekcie: wystarczy podmienić plik w paczce zasobów (rozdział 5.3).

### 1.1 Narzędzia, które zostały użyte

| Narzędzie | Do czego użyte w projekcie | Uwagi |
|---|---|---|
| **ComfyUI** + model **FLUX.2 klein 4B** (GGUF) | pierwsze tymczasowe obrazy: ikony umiejętności, przedmiotów, run, ekrany (menu, wczytywanie, zwycięstwo, porażka), tekstury terenu | skrypt `tools/art/gen_art.py`; lokalny serwer ComfyUI; jeden opis (prompt) na każdy element |
| **ComfyUI** + model **FLUX.2 klein 9B** | lepsze obrazy: tekstury mapy (także paczka alternatywna), ikony i duże obrazy postaci (splash), „karty” liści i kory dla drzew 3D, widoki postaci z przodu / z tyłu / z boku | skrypty `hq_art.py`, `views_art.py`, `mob_art.py`; widok z tyłu i z boku to edycja widoku z przodu |
| **Blender 5.2.3 LTS / 5.3.0** (tryb bez okna, *headless*) | wszystkie modele 3D `.glb`: postacie, potwory, stwory (minions), towarzysze, budynki, drzewa, skały, obiekty mapy, duchy fontann | skrypty `art_models.py`, `make_models.py`, `world_models.py`, `mode_models.py`, `spirit_models.py`, `skin_models.py` |
| **Blender** — animacja szkieletowa | szkielet (kości) i klipy animacji: `idle`, `walk`, `run`, `attack`, `cast`, `death`, emotki i inne | animacje są **generowane proceduralnie** (wzory w Pythonie), nie animowane ręcznie |
| własny eksporter `glb_export.py` | jeden wspólny eksport: łączenie tekstur w jeden atlas, szkielet, zapis `.glb` | używany przez wszystkie skrypty modeli |
| **Python + numpy / scipy** | tymczasowe efekty dźwiękowe: jeden dźwięk na każdy kształt umiejętności × żywioł, dźwięki interfejsu i świata | `tools/art/make_sounds.py` (szum, tony, obwiednie) |
| **Python + Pillow (PIL)** | proceduralne ikony: statystyki, ikony przedmiotów w stylu LoL i Smite, tekstury bagien i wulkanów; ikony instalatorów | `stat_icons.py`, `item_icons_lol.py`, `smite_item_icons.py`, `place_textures.py`, `tools/make_icons.py` |
| **Piper TTS** (głos „ryan”) | angielski spiker (komunikaty meczu, np. zabójstwa, serie) | `make_sounds.py` |
| **Chatterbox Multilingual** | polski spiker | `tools/art/pl_voices.py`; zapasowo **espeak-ng** |
| **faster-whisper** | automatyczne sprawdzenie, czy polski spiker mówi poprawny tekst (zamiana mowy na tekst i porównanie) | `pl_voices.py` |
| **FL Studio** (przez Wine) | lepsze efekty dźwiękowe: emotki, towarzysze, interfejs, pingi, trafienia, umiejętności | własny czytnik i zapis plików projektu `.flp` (`flp.py`); renderowanie z wiersza poleceń (`FL64.exe /R /Ewav`) |
| **Ollama** + model **qwen3:14b** | szkic polskiego tłumaczenia wszystkich tekstów gry i korekta gramatyki | `tools/lang_fill.py`, `tools/lang_proof.py`; linie napisane ręcznie nie są zmieniane |
| **MediaPipe** (modele `hand_landmarker`, `face_landmarker`, licencja Apache 2.0) | sterowanie dłońmi (21 punktów na dłoń) i twarzą | pomocnik `hands/em_hands.py` (Python + OpenCV) |
| **OpenSeeFace** (modele ONNX, licencja BSD-2) | śledzenie głowy, oczu, ust i kierunku patrzenia | program `em_face` (C++ + ONNX Runtime) |
| **ImageMagick** (`magick`) | zmiana rozmiaru i formatu obrazów, podgląd mapy (`map.ppm` → `.png`), kontrola zrzutów ekranu | narzędzie pomocnicze |
| **ffmpeg** | wycinanie klatek z filmów referencyjnych (animacje bendingu), filmy testowe dla śledzenia twarzy; w grze — nagrywanie wideo z powtórek (F10) | narzędzie pomocnicze |
| **yt-dlp** | pobranie tytułów i długości filmów referencyjnych z YouTube, które wskazał autor | tylko jako źródło odniesień |

Muzyka (`music/menu.wav`, `music/match.wav`) to również tymczasowe pliki domyślnej paczki zasobów.

### 1.2 Narzędzia sprawdzone, ale NIE użyte

| Narzędzie | Co miało robić | Dlaczego nie użyte |
|---|---|---|
| **TRELLIS / TRELLIS.2** | model 3D prosto z obrazu (*image-to-3D*) | brak wag modelu na dysku; zadanie w `PLAN.md` nadal otwarte |
| **TripoSR** | model 3D z obrazu | wagi nie zostały pobrane |
| **Hunyuan3D** | model 3D z obrazu | tylko wyszukany, nie uruchomiony |

Zamiast tego modele powstają w Blenderze z obrazów FLUX.2 (zob. 1.4.2 i 3.4).

### 1.3 Zasada pracy z GPU

Na komputerze autora (karta 12 GB) **nigdy nie uruchamia się ComfyUI i lokalnego modelu językowego (Ollama) jednocześnie** —
raz spowodowało to błąd braku pamięci karty graficznej.

### 1.4 Modele AI i ich dokładne ustawienia

Wszystko poniżej działało **lokalnie** na komputerze autora (karta RTX 3060 12 GB). Nic nie było wysyłane do usług w chmurze.
Źródło każdej liczby: skrypty w `tools/art/`, `tools/`, `hands/`, `src/apps/face_tracker.cpp` oraz zmierzone pliki w paczce
`resourcepacks/default/`. Gdzie wartości nie da się potwierdzić, jest to wyraźnie zaznaczone.

#### 1.4.1 Obrazy — ComfyUI 0.33.3 + FLUX.2 klein

ComfyUI działa jako lokalny serwer (`127.0.0.1:8188`). Skrypty Pythona budują graf (workflow) w kodzie i wysyłają go do ComfyUI —
w projekcie nie ma zapisanych plików workflow `.json`. Węzły ładujące: rozszerzenie **ComfyUI-GGUF** (`UnetLoaderGGUF`, `CLIPLoaderGGUF`).

**Użyte pliki modeli:**

| Rola | Plik | Rozmiar | Do czego |
|---|---|---|---|
| Model obrazu **FLUX.2 klein 4B** (GGUF Q8_0) | `diffusion_models/flux-2-klein-4b-Q8_0.gguf` | 4,3 GB | pierwszy zestaw tymczasowy: ikony umiejętności, run, masterii, emotek, pingów, 50 ikon przedmiotów, 8 ekranów menu/ładowania, potwory i stwory, widoki z przodu 71 bazowych postaci |
| Model obrazu **FLUX.2 klein 9B** (GGUF Q8_0) | `diffusion_models/flux-2-klein-9b-Q8_0.gguf` | 10,0 GB | lepszy zestaw: ikony i splash arty postaci (85), tekstury terenu, „karty” liści i kory, wszystkie widoki z tyłu i z boku, obrazy postaci własnych |
| Koder tekstu dla 4B | `text_encoders/Qwen3-4B-Q8_0.gguf` (typ `flux2`) | 4,3 GB | rozumienie opisu (promptu) |
| Koder tekstu dla 9B | `text_encoders/Qwen3-8B-Q8_0.gguf` (typ `flux2`) | 8,7 GB | rozumienie opisu (promptu) |
| VAE (oba modele) | `vae/flux2-vae.safetensors` | 0,3 GB | zamiana obrazu ukrytego (latent) na piksele |

**Ustawienia próbnika (KSampler)** — takie same we wszystkich skryptach, poza liczbą kroków:

| Ustawienie | 4B (`gen_art.py`, `mob_art.py`, `gen_custom.py`) | 9B — obraz z opisu (`hq_art.py`) | 9B — edycja obrazu (`views_art.py`) |
|---|---|---|---|
| Sampler / scheduler | `euler` / `simple` | `euler` / `simple` | `euler` / `simple` |
| Kroki (steps) | **9** | **12** | **8** (dla postaci własnych 12) |
| CFG | **1.0** | **1.0** | **1.0** |
| Denoise | 1.0 | 1.0 | 1.0 (obraz z przodu podany jako `ReferenceLatent`, nie img2img) |
| Pusty obraz startowy | `EmptyLatentImage` | `EmptyLatentImage` | `EmptyFlux2LatentImage` |
| Ziarno (seed) | stałe: `crc32("<kategoria>/<id>")` lub `1000 + n` | stałe liczniki, np. ikony `8000+i`, splash `9000+i`, tekstury `7000+i` | stałe liczniki, np. widoki postaci `4100+i` |
| Partia (batch) | 1 | 1 (do 4 ponownych prób przy błędzie GPU) | 1 na próbnik; kilka widoków w jednym zadaniu |

Stałe ziarna oznaczają, że **ten sam skrypt daje zawsze ten sam obraz** — grafiki da się odtworzyć.
Uwaga: ręczne workflow autora w ComfyUI mają w nazwie CFG 0.6 (test autora); obrazy w grze powstały z CFG 1.0.

**Rozdzielczości według rodzaju grafiki:**

| Grafika | Model | Generowane → w grze | Obróbka po wygenerowaniu |
|---|---|---|---|
| Postać — widok z przodu | 4B (71 bazowych), 9B (postacie własne i dodatkowe) | 768×1024 → źródło dla modelu 3D | brak (tło wycinane później w Blenderze) |
| Postać — widok z tyłu / z boku (87 + 87) | 9B, **edycja widoku z przodu** | 768×1024 → źródło dla modelu 3D | brak |
| Ikona postaci (85) | 9B | 768×768 → **256×256** | ImageMagick `-resize`, `-strip` |
| Splash art (85) | 9B | 832×1216 → **640×935** | `-resize`, paleta 4096 kolorów |
| Ikony umiejętności (ok. 510) | 4B (postacie własne: 9B) | 512×512 → **96×96** | `-resize 96x96` |
| Ikony przedmiotów (50 malowanych) | 4B | 512×512 → 96×96 | `-resize` |
| Runy (21), masterie (42), źródła obrażeń (12) | 4B | 512 → 96×96 | `-resize` |
| Emotki (6) / pingi (5) | 4B | 512 → 96 / 48 | `-resize` |
| Towarzysze — zwierzęta (9) | 9B: bok z opisu (1024×768), przód i tył jako edycje | źródło dla 3D | brak |
| Potwory (13) i stwory (4) | 4B; widoki tył/bok i przebarwienie na narody: 9B (edycja) | 768×1024 | brak |
| Budynki (9 obrazów) | 9B | 768×1024 | tylko **wzór kolorów** dla modeli z Blendera |
| Tekstury terenu (20 + 20 w paczce alternatywnej) | 9B | 768×768 → **512×512** | „bezszwowe” łączenie krawędzi w numpy |
| Liście, igły, krzewy, trawa, kora (5) | 9B | 768×768 → atlas 1024 | białe tło → przezroczystość w Blenderze |
| Ekrany menu / ładowania (8) | 4B | 1216×832 | `-strip` |

**Przykładowe opisy (prompty)** — skrócone, z plików `tools/art/hq_art.py` i `views_art.py`:

```text
Ikona postaci (9B):
close portrait bust of {opis postaci}, strong rim light, dark painted background,
hand painted fantasy game art, rich detail, confident brush work, cinematic light,
Eastern fantasy world of the four elements, one original character, no text, no letters, no logo, no frame
negative: text, letters, watermark, signature, logo, frame

Widok z tyłu (9B, edycja obrazu z przodu):
Show the same character from directly behind: back view, the whole body from head to feet,
the same clothes, colours, hair, armour and proportions ... plain flat white background
negative: text, watermark, several views, cropped, extra limbs
```

**Czego NIE użyto:** LoRA (folder pusty), ControlNet, IP-Adapter, PuLID, modele powiększania (RealESRGAN, UltraSharp),
usuwanie tła RMBG-1.4 / SAM, GFPGAN, FLUX.1 dev / Kontext. Tło usuwa skrypt Blendera (wypełnianie białego tła od krawędzi).

**Grafiki, które NIE są z AI:** około 700 z 755 ikon przedmiotów i 121 ikon statystyk (rysowane w Pythonie, biblioteka PIL),
tekstury bagna i bazaltu (szum numpy), ikona gry (wycinek ekranu menu, PIL), muzyka (generowana w C++).

#### 1.4.2 Modele 3D — Blender (bez okna)

| Element | Wartość |
|---|---|
| Wersja | **Blender 5.2.3 LTS** (postacie, jednostki, duże budynki) i **5.3.0** (nowsze modele) — odczytane z nagłówków plików `.glb` |
| Uruchomienie | `blender -b --factory-startup -P tools/art/art_model_blender.py -- <zadanie.json>` |
| Metoda | **z obrazów, nie generatywne 3D:** sylwetka z widoku z przodu → bryła; głębokość z widoku z boku; kolor rzutowany z widoków przód / tył / bok; wypalone do jednego atlasu tekstur |
| Wypalanie | silnik Cycles, domyślnie CPU (GPU OptiX/CUDA tylko z `EM_GPU=1`), 4–16 próbek |
| Szkielet | postać: 20 kości (biodra, kręgosłup, głowa, ręce, nogi); zwierzęta: 16; duchy fontann: 31 — wagi liczone przez skrypt |
| Animacje postaci | 18 klipów generowanych kodem (bez motion capture): `idle`, `walk`, `run`, `attack`, `attack2`, `crit`, `cast`, `dash`, `death`, `recall`, `ride`, `swim` i 6 emotek; **30 kl./s**; poza rzucania zależy od żywiołu |
| Liczba trójkątów | model bliski **16 000**, daleki (`_lod`) **4 000**; towarzysze 9 000 / 3 000 |
| Tekstury | jeden atlas PNG: postacie **2048×2048**, modele dalekie 1024, małe obiekty 512 |
| Budynki, skały, drzewa | **proceduralne bryły Blendera** (bez AI); obrazy FLUX tylko jako wzór kolorów |
| Skórki „cień” (71) | bez Blendera: tekstura w `.glb` przyciemniona przez ImageMagick (`-modulate 55,70,90`) |
| Eksport | glTF binarny (`.glb`), metry, oś Y w górę, jeden materiał, jedna mapa UV, dodatkowe atrybuty `_TEAM` (kolor drużyny) i `_GLOW` (świecenie) |
| Razem w paczce | 409 plików: 214 modeli, 124 modele dalekie, 71 skórek; ok. 1,2 GB |

**Nie użyto** modeli „obraz → 3D” (TRELLIS.2, TripoSR, Hunyuan3D): wagi nie były pobrane albo modele nie zostały uruchomione.

#### 1.4.3 Głos i dźwięk

| Narzędzie / model | Plik / wersja | Do czego | Ustawienia |
|---|---|---|---|
| **Piper TTS** + głos `en_US-ryan-high` | `en_US-ryan-high.onnx` | angielski spiker (34 komunikaty) | ustawienia domyślne Piper; 22 050 Hz mono; potem normalizacja i „echo areny” (3 opóźnione kopie: 70, 160, 270 ms) |
| **Chatterbox Multilingual** (Resemble AI) | model `ResembleAI/chatterbox` (3,0 GB), klasa `ChatterboxMultilingualTTS`, karta graficzna | polski spiker (te same 34 komunikaty) | język `pl`; głos wzorcowy: oficjalna próbka `pl_m.flac` (głos męski); **exaggeration 0,75** dla okrzyków (pierwsza krew, zabójstwa, zwycięstwo), **0,5** dla reszty; **cfg_weight 0,4**; **temperature 0,7**; stałe ziarno; 44 100 Hz |
| **faster-whisper large-v3** | `Systran/faster-whisper-large-v3`, CPU, int8 | automatyczna kontrola polskiego spikera (mowa → tekst → porównanie) | `language="pl"`, `beam_size=5`; próg zgodności 0,97 — 34 z 34 komunikatów zgodnych |
| espeak-ng | `-v pl+m3 -s 138 -p 38` | pierwszy polski spiker; dziś tylko zapasowo | — |
| **FL Studio 2026** (przez Wine / Proton-CachyOS) | dokładny numer kompilacji nieznany | **72 efekty**: emotki, towarzysze, interfejs, pingi, trafienia, śmierć, 8 kształtów umiejętności × 5 żywiołów | projekt `.flp` zapisywany kodem (`flp.py`); instrumenty z szablonów FL: **808 Kick, 808 Clap, 808 HiHat, 808 Snare** + 5 syntezatorów **3x Osc**; tempo 120 BPM; żywioł = przesunięcie wysokości (woda −5, ziemia −12, ogień 0, powietrze +7 półtonów); render z wiersza poleceń `FL64.exe /R /Ewav`; potem mono, przycięcie ciszy, 44 100 Hz |
| **Python numpy / scipy** | `make_sounds.py` | pozostałe dźwięki: postacie własne, potwory, statusy, świat | 44 100 Hz, mono, 16 bit; filtrowany szum, przesuwanie tonu, echo |
| Muzyka | `tools/make_default_pack.cpp` (C++) | `menu.wav` (24 s, 84 BPM), `match.wav` (32 s, 112 BPM) | 22 050 Hz, mono — tymczasowa, bez AI |

Wszystkie dźwięki w grze to pliki **WAV, mono, 16 bit** (325 plików). Czat głosowy i sterowanie głosem **nie używają AI**
(kodek IMA ADPCM 16 kHz; rozpoznawanie samogłosek własnym algorytmem formantów LPC).

#### 1.4.4 Tłumaczenie — Ollama

| Model | Do czego | Ustawienia |
|---|---|---|
| **qwen3:14b** (9,3 GB) przez Ollama (`127.0.0.1:11434`) | szkic polskiego tłumaczenia całej gry → `lang/pl.txt` (`tools/lang_fill.py`) | `temperature 0.2`, `think: false`, `num_ctx 8192`; paczki po 6 tekstów; słownik 27 terminów (np. *cooldown = czas odnowienia*); odpowiedź odrzucana, gdy zmieni liczby lub znaczniki `{}` |
| ten sam model | korekta gramatyki (`tools/lang_proof.py`) | `temperature 0.1`, paczki po 12 tekstów |

Wynik: 4 przebiegi (5.11.2026) przyjęły 1 062 + 432 + 222 + 409 tekstów. Fragmenty, z którymi model sobie nie radził,
napisał asystent AI piszący kod (oznaczone w pliku jako „written by hand”).

#### 1.4.5 Śledzenie twarzy i dłoni

| Model | Plik | Wejście | Jak działa |
|---|---|---|---|
| OpenSeeFace — wykrywanie twarzy | `face_models/mnv3_detection_opt.onnx` | 224×224 | program `em_face` (C++), **ONNX Runtime 1.29.0, tylko CPU**, 2 wątki |
| OpenSeeFace — 68 punktów twarzy | `face_models/lm_model1_opt.onnx` | 224×224 | jw.; pewność < 0,5 = twarz zgubiona |
| OpenSeeFace — kierunek patrzenia | `face_models/mnv3_gaze32_split_opt.onnx` | 32×32 (oko) | jw. |
| MediaPipe Hand Landmarker | `hand_models/hand_landmarker.task` | kamera 640×480 | `hands/em_hands.py`, MediaPipe 1.0.1 + OpenCV, CPU; 2 dłonie × 21 punktów; progi pewności 0,5 |
| MediaPipe Face Landmarker | `hand_models/face_landmarker.task` | jw. | 1 twarz, z wyrazami twarzy (*blendshapes*) |

Licencje: OpenSeeFace — BSD-2, MediaPipe — Apache 2.0 (pliki licencji leżą obok modeli).

#### 1.4.6 AI piszące kod

| Model | Rola | Liczba odpowiedzi | Okres |
|---|---|---|---|
| **Claude Opus 5.5** (`claude-opus-5-5`) | główna sesja: kod, narzędzia, dokumentacja | 7 995 | 23.10 – 28.11.2026 |
| **Claude Fable 5.2** | główna sesja, gdy limit Opusa był wyczerpany | 192 | 10.11 – 13.11.2026 |
| Claude Opus 5.5 — podagenci | prace równoległe w osobnych gałęziach git | 31 086 | 9.11 – 28.11.2026 |
| **Claude Sonnet 5.5** — podagenci | prace równoległe, tłumaczenia, sprawdzanie | 4 792 | 29.10 – 27.11.2026 |
| **Claude Haiku 5.5** — podagenci | drobne zadania | 36 | 5.11 – 25.11.2026 |

Środowisko: **Claude Code** uruchamiany przez **Agent Code** (interfejs terminalowy zbudowany na Claude Agent SDK).
Pomysły i decyzje projektowe pochodzą od autora (oznaczenia [W] / [Z: …]); propozycje asystenta są oznaczone [AI].

#### 1.4.7 Zainstalowane, ale nieużywane w grze

FLUX.1 dev i Kontext, ControlNet (canny, depth), IP-Adapter, PuLID, RMBG-1.4, SAM, GFPGAN, RealESRGAN, 4x-UltraSharp, RIFE,
AnimateDiff, SD 1.5, TRELLIS.2, TripoSR, Hunyuan3D, inne syntezatory mowy (Kokoro, Qwen3-TTS, CosyVoice, IndexTTS, GPT-SoVITS),
polski głos Piper `pl_PL-darkman-medium` (nie działa z zainstalowaną wersją Piper), pozostałe modele Ollama.
Mogą zostać użyte w przyszłości do poprawy grafik i dźwięków.

**Nie udało się ustalić:** dokładnego numeru kompilacji FL Studio, wersji pakietu Chatterbox i zmierzonej liczby klatek na sekundę śledzenia twarzy i dłoni.

---

## 2. Opis projektu

### 2.1 Na czym polega gra

**Elemental MOBA** to gra typu **MOBA** (*multiplayer online battle arena*): dwie drużyny walczą na mapie z alejami (*lanes*),
wieżami, stworami (*minions*) i dżunglą; wygrywa drużyna, która zniszczy bazę przeciwnika.

Wyróżnikiem gry jest **„bending”** — magiczne sterowanie żywiołami.

| Element | Opis |
|---|---|
| Żywioły | **ogień, woda, ziemia, powietrze** + postacie **nie-bendujące** (walka bronią, bez magii) |
| Pod-żywioły | woda: lód, rośliny, krew, błoto, para · ziemia: lawa, metal, pancerz · ogień: niebieski ogień, błyskawica, „combustion” (wybuch) |
| Tryb podstawowy | **5 na 5**; są też tryby 3v3, 1v1, 2v2, tryby wielodrużynowe |
| Drużyny domyślne | drużyna A — **Naród Ognia**, drużyna B — **Królestwo Ziemi** |
| Draft | wybór postaci jak w League of Legends (faza banów jest, domyślnie wyłączona) [Z: LoL] |
| Postacie | 73 wbudowane postacie (stan testowy) + postacie własne z plików tekstowych |
| Mapy | 6 własnych map (główna: *Elemental World*) + 13 ustawień map w stylu Smite |
| Sklep | brak sklepu za prawdziwe pieniądze; w meczu jest zwykły sklep za złoto [W] |

**Inspiracja:** uniwersum *Avatar: Legenda Aanga*, *Legenda Korry* i *Avatar: Seven Havens*.
Uniwersum daje **tylko temat** (żywioły, narody, duchy, zwierzęta-towarzysze). Domyślna zawartość gry **nie używa imion
postaci z serialu** — postacie mają własne nazwy (np. *Ember Monk*, *Frost Hunter*). Postacie fanowskie z prawdziwymi
imionami są tylko w osobnej, dobrowolnej paczce zasobów (domyślnie wyłączonej).

### 2.2 Charakter projektu

Autor opisał charakter projektu tak (28.11.2026):

> „open source moba, z własnym silnikiem do własnego hostowania oraz z rozwiązaniami pomagającymi poprzez serwer
> gamedevelopment i bardzo customizable; bardziej niż minecraft, jeżeli o to chodzi”

A w pierwszym pliku z planem (23.10.2026, oryginał po angielsku):

> „no shop, everyone can privately host own game, full opensource philosophy and stance”
> *(bez sklepu, każdy może prywatnie hostować własną grę, pełna filozofia i postawa open source)*

Co to oznacza w praktyce:

| Cecha | Co to znaczy konkretnie | Pochodzenie |
|---|---|---|
| **Open source** | cały kod jest publiczny (GitHub: `Gyerchak/elemental-moba`), licencja **MIT** — każdy może go czytać, zmieniać i używać | [W] (licencję MIT wybrał asystent, autor zaakceptował) |
| **Własny silnik** | gra nie korzysta z gotowego silnika (Unity, Unreal, Godot). Symulacja, sieć, renderer 3D, dźwięk, interfejs — wszystko napisane w **C++23** na bibliotekach niskiego poziomu (SDL3, ENet) | [W] |
| **Własny hosting** (*self-hosting*) | każdy gracz może postawić serwer: w sieci lokalnej (LAN) lub w internecie; serwer może działać bez okna, na maszynie bez ekranu | [Z: Minecraft] — „hostowanie meczu lub serwera ma być tak proste jak w Minecrafcie” |
| **Serwer wspierający tworzenie gier** | serwer sam wysyła graczom swoją zawartość: własne postacie, własne mapy, wersję gry (liczby i zasady), dane paczek zasobów, skórki, własne emotki | [W] (wysyłanie skórek jak w Minecrafcie: [Z: Minecraft]) |
| **Kreatory w grze** | pięć kreatorów: postaci, map, przedmiotów, zestawów (*loadouts*), jednostek; otwierają się w oknie gry i jako osobne programy | [W] |
| **Bardzo konfigurowalna** | prawie wszystko jest zwykłym plikiem tekstowym (szczegóły niżej) | [W] |

#### Dlaczego „bardziej konfigurowalna niż Minecraft”

To jest cel sformułowany przez autora. Porównanie dotyczy **zmian bez programowania** — samymi plikami tekstowymi
i kreatorami (Minecraft z modami w języku Java pozwala oczywiście na więcej, ale wymaga programowania).

| Co można zmienić | Minecraft (bez modów w Javie) | Elemental MOBA |
|---|---|---|
| Grafika, dźwięki, modele | paczki zasobów | paczki zasobów — **każdy** obraz, model, animacja, dźwięk, muzyka, ekran menu, czcionka [Z: Minecraft] |
| Postacie | — | pliki `.champ` (statystyki, 6 umiejętności, kształty trafień, aspekty, kombinacje) + kreator postaci [W] |
| Liczby gry | częściowo (np. reguły gry, paczki danych) | **każda liczba** każdej postaci, umiejętności, przedmiotu, jednostki — w pliku wersji `version.txt` [W] |
| Zapis liczb | wartości | wzory: `570`, `+40`, `+30%`, `-20%`, `*1.5` — zmiana względem wartości poprzedniej [W] |
| Mapy | świat generowany / zapisany | pliki `.emap` z kreatora map (teren, aleje, obozy, wieże, zasady mapy) [W] |
| Całe systemy zasad | — | przełączanie „systemów”: własny, w stylu LoL, w stylu Dota 2, w stylu Smite — inne hitboxy, statystyki, wysokości terenu, przedmioty, mechaniki [W] + [Z: LoL / Dota 2 / Smite] |
| Warunkowe zmiany | — | „łatki” (*patches*) działające tylko na danej mapie, w danym trybie, w danym systemie lub dla jednej postaci [W] |
| Przenoszenie na inne komputery | gracz pobiera paczkę ręcznie lub serwer wymusza paczkę zasobów | serwer wysyła postacie, mapy, wersję, dane paczek, skórki, emotki; klient zapisuje wersję serwera jako własną kopię [W] |
| Kontrola, co skąd pochodzi | — | lista „Active values” w lobby pokazuje każdą wartość, jej poziom (gra, mapa, wersja, tryb, zasady, łatka) i co nadpisała [W] |

Autor (25.10.2026, oryginał po angielsku): *„literally everything should be adjustable and well easy for user modyfing files”*
— „dosłownie wszystko ma być regulowane i łatwe do zmiany w plikach przez użytkownika”.

#### Podział pracy

| Kto | Co robi |
|---|---|
| **Hubert (autor)** | pomysły i zasady gry, plan w kolejnych rundach (`SPEC.md`, 47 sekcji, 756 punktów), decyzje (co zostaje, co zmienić), testy gry |
| **Asystent AI (Claude Code)** | pisanie kodu według planu, propozycje uzupełnień potrzebnych silnikowi (`ENGINE-EXTRAS.md`), skrypty do tymczasowych grafik i dźwięków |
| **Zasada** | każda linia kodu ma znacznik `[U-xx]` albo `[X-xx]` — widać, czy wynika z planu autora, czy z propozycji AI |

### 2.3 Dla kogo i po co

| Odbiorca | Co projekt daje |
|---|---|
| **Koło naukowe** | gotowy, duży projekt do nauki: silnik gry, programowanie sieciowe, grafika 3D (Vulkan), dźwięk, sztuczna inteligencja botów, narzędzia twórców |
| **Studenci / programiści** | przykład nowoczesnego C++23 w praktyce (moduły, deterministyczna symulacja, własne formaty plików, CI na trzy systemy) |
| **Twórcy zawartości** | tworzenie postaci, map, paczek grafik bez programowania — kreatorami i plikami tekstowymi |
| **Gracze** | darmowa gra MOBA bez sklepu za pieniądze, z własnymi serwerami |

Tematy, których można się nauczyć na tym projekcie:

1. **Silnik gry** — stały krok symulacji, oddzielony od klatek obrazu; system jednostek; wyszukiwanie ścieżek A*.
2. **Sieci** — serwer autorytatywny, UDP, przewidywanie ruchu po stronie klienta, kompensacja opóźnień, różnicowe migawki stanu.
3. **Grafika** — Vulkan przez SDL3 GPU, shadery GLSL → SPIR-V, animacja szkieletowa, przetwarzanie końcowe obrazu.
4. **Determinizm** — matematyka całkowitoliczbowa, powtórki zapisujące tylko polecenia graczy.
5. **Narzędzia i automatyzacja** — generowanie zawartości skryptami, budowanie instalatorów w GitHub Actions.

**Projekt jest długoterminowy.** Plan jest rozwijany w rundach (ostatnia runda: 27.11.2026, punkty U-727 … U-756 —
w większości jeszcze nie zaimplementowane). Kolejność dalszych prac ustalona przez autora: najpierw postacie,
potem boty, samouczek, przegląd błędów i wydajności, tłumaczenie, na końcu porządkowanie kodu (rozdział 13).

### 2.4 Najważniejsze unikalne cechy w skrócie

1. **Teren, który można „zginać”** [W] — mapa to siatka 512 × 512 komórek; każda komórka ma 32 bity (rodzaj podłoża,
   wysokość od −2 do 6, mgła widzenia, dźwięku, umiejętności, zmysłu sejsmicznego i ciepła, ściany, drzewa). Umiejętności
   podnoszą i obniżają teren, stawiają ściany z punktami życia i trzema stanami zniszczenia.
2. **Niebo i czas wpływają na moc postaci** [W] — 1 minuta gry = 12 godzin doby; fazy księżyca wzmacniają magię wody,
   kometa wzmacnia ogień, zaćmienie słońca chwilowo wyłącza moc, koniunkcja planet w 60. minucie zamienia
   postacie nie-bendujące w bendujące.
3. **Zmysły zamiast samej „mgły wojny”** [W] + [Z: LoL] — zmysł sejsmiczny (fale w ziemi), zmysł ciepła, fale dźwięku
   poza polem widzenia, „mgła umiejętności”; widzenie zależne od oczu postaci i sokoły zwiadowcze (rozwinięcie pomysłu
   „widzenia spod ziemi” jednej postaci z LoL na cały system).
4. **Trafienia według kształtu ciała** [W] — hitbox postaci ma kształt ciała (barki, tułów, ogon), porusza się z animacją;
   „1 piksel umiejętności na 1 pikselu ciała = trafienie”; zasięg ataku liczony od krawędzi do krawędzi.
5. **Zasoby zależne od żywiołu i otoczenia** [W] — woda zbierana z otoczenia (na lodzie bez limitu), ogień ma paliwo
   i gniew, ziemia nie ma kosztu, ale wolno rzuca, powietrze — bez kosztu i szybko; nie-bendujący — amunicja / energia.
6. **Bez kradzieży życia i leczenia w trybie podstawowym** [W] — leczyć może tylko magia wody; daje to inną rozgrywkę niż
   w większości gier MOBA (mechaniki LoL-owe są dostępne jako osobna, przełączalna sekcja).
7. **Jeden silnik, wiele systemów zasad** [W] + [Z: LoL / Dota 2 / Smite] — ta sama gra może działać według zasad własnych,
   w stylu LoL, Dota 2 lub Smite (hitboxy, obracanie się postaci, statystyki, wysokości, przedmioty) — postać można
   „przenieść” do innych zasad bez zmiany jej pliku.
8. **Sterowanie ciałem** [W] — opcjonalne (domyślnie wyłączone): mimika twarzy, gesty dłoni (palce = klawisze umiejętności),
   głos (samogłoski „a e o u i y” = umiejętności); podgląd tego, co widzi kamera, zaproponował asystent [AI].

---

## 3. Rozwiązania systemowe i technologie

Każda tabela ma kolumnę **„Co to znaczy”** — proste wyjaśnienie dla osoby spoza branży gier.

### 3.1 Język i budowanie

| Element | Rozwiązanie | Co to znaczy |
|---|---|---|
| Język | **C++23**, bez rozszerzeń kompilatora, ostrzeżenia `-Wall -Wextra -Wpedantic` [U-01][U-02] | najnowszy standard C++; kod ma działać na każdym zgodnym kompilatorze |
| Elementy języka | `std::print`, `std::format`, `std::ranges`, `std::filesystem`, tablice `constexpr` | nowoczesna biblioteka standardowa zamiast starych funkcji C |
| System budowania | **CMake ≥ 3.28** + **Ninja** | jeden opis projektu, który buduje wszystkie programy na każdym systemie |
| Kompilatory | **g++** lub **clang++**; w CI: GCC (MSYS2 UCRT64) na Windows, LLVM clang++ na macOS, g++-15/14 na Ubuntu 24.04 | ten sam kod kompiluje się trzema różnymi kompilatorami |
| Biblioteki statyczne w projekcie | `em_core`, `em_game`, `em_net`, `em_ui`, `em_makers`, `em_render3d` | silnik jest podzielony na części używane przez wiele programów |
| Rozmiar kodu | 252 pliki C++ w `src/` (ok. 90 000 linii z narzędziami) + ok. 10 200 linii Pythona | — |

Budowanie:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

### 3.2 Biblioteki

| Biblioteka | Do czego | Co to znaczy |
|---|---|---|
| **SDL3** (≥ 3.4) | okno, klawiatura i mysz, strumień dźwięku, okna wyboru plików, wczytywanie PNG i WAV, **SDL3 GPU API** [X-01][X-17] | warstwa, która ukrywa różnice między Windows, Linuxem i macOS |
| **SDL3 GPU** na **Vulkanie** | jedyny sposób rysowania 3D (gra nie uruchomi się bez sterownika Vulkan) [U-214][U-496] | nowoczesny, szybki dostęp do karty graficznej; autor wymagał Vulkana zamiast OpenGL |
| **Metal** (przez SDL3 GPU) | macOS — shadery tłumaczone SPIR-V → MSL w CI | **niesprawdzone** — README ostrzega, że na macOS gra prawdopodobnie nie działa |
| **SDL3_ttf** | prawdziwe czcionki (DejaVu Sans Mono, dołączona) [U-250] | czytelny tekst w menu i HUD |
| **ENet** | sieć UDP z kanałami pewnymi i niepewnymi, kompresja [X-01][X-141] | szybka komunikacja klient–serwer |
| **ONNX Runtime** (opcjonalnie) | tylko program `em_face` (śledzenie twarzy) [U-551] | gra buduje się i działa bez tej biblioteki |
| **MediaPipe + OpenCV** (Python) | tylko pomocnik śledzenia dłoni `hands/em_hands.py` [U-567] | instalowane osobno przez `pip`, nie są częścią gry |
| API systemu | Winsock na Windows; gniazda POSIX, `getifaddrs`, `sched_setaffinity` na Linuxie | np. przypięcie procesu głosu do ostatnich rdzeni procesora |

**Własny kod zamiast bibliotek** (świadoma decyzja, mniej zależności):

| Co | Gdzie |
|---|---|
| czytnik JSON | `core/json.hpp` |
| czytnik modeli glTF / `.glb` | `render3d/glb.cpp` |
| SHA-256, HMAC, PBKDF2 (logowanie) | `net/accounts.cpp` |
| kodek głosu IMA ADPCM | `client/voice.cpp` |
| mikser dźwięku | `client/` |
| system jednostek (w stylu ECS) | `game/world.*` |
| wyszukiwanie ścieżek A* | `game/mechanics/pathfind.*` |
| rozpoznawanie samogłosek z mikrofonu (formanty LPC) | `client/sound_keys.*` |

Rozważane, ale **nieużywane**: EnTT (zastąpiony własnym systemem jednostek), kodek Opus (zastąpiony IMA ADPCM), OpenGL (usunięty — tylko Vulkan).

### 3.3 Grafika

| Element | Rozwiązanie | Co to znaczy |
|---|---|---|
| Interfejs graficzny | **Vulkan** przez SDL3 GPU (macOS: Metal) | jedno urządzenie, jedno okno |
| Shadery | **GLSL** → **SPIR-V** (`glslc`, skrypt `tools/build_shaders.py`); gotowy SPIR-V zapisany w nagłówkach C++ [U-501] | do zbudowania gry nie potrzeba kompilatora shaderów |
| Shadery 3D | `mesh`, `skin` (animacja na karcie graficznej, 4 kości na wierzchołek), `terrain` (mieszanie podłoża, animowana woda i lawa), `sky`, `fx_sprite`, `fx_geom`, `fx_decal`, `fx_solid` | osobny program dla każdego rodzaju obiektu |
| Przetwarzanie końcowe | `bright` → `blur` (poświata *bloom* w 1/4 rozdzielczości) → `grade` (odcień dnia i nocy, kontrast, nasycenie, winieta, wyostrzenie) [U-501][X-226] | „filmowy” wygląd obrazu |
| Głębia | odwrócona głębia D32 float; MSAA 1× / 2× / 4× / 8× zależnie od jakości | mniej błędów rysowania z daleka; gładsze krawędzie |
| Mgła wojny i noc | mapa światła 512 × 512 mnoży jasność ziemi i modeli | to, czego drużyna nie widzi, jest ciemne |
| Niebo | słońce, faza księżyca, gwiazdy, zaćmienie, pięć planet w rzędzie, kometa [U-645] | zdarzenia na niebie są widoczne, bo mają wpływ na grę |
| Kamery | klasyczna (ortograficzna, nachylenie 51,7°) [Z: LoL], obracana, zza pleców [Z: Smite], pierwszoosobowa, wolna (reżyser / widz) [U-174][U-552][U-637] | ten sam świat 3D w każdej kamerze |
| Poziomy jakości | 0 Niska … 3 Ultra (MSAA, filtrowanie anizotropowe, LOD) + osobny panel **Efekty** [U-502][X-228] | gra działa także na słabszym sprzęcie |
| Wczytywanie | modele wczytywane w 3 wątkach, przesyłanie na GPU porcjami (12 ms na klatkę) [U-669]; każde przydzielenie pamięci GPU jest sprawdzane [U-670] | brak awarii, gdy zabraknie pamięci karty |
| Wydajność (pomiar, RTX 3060, 1080p) | 150 animowanych postaci + 5 000 drzew + 1 872 skał ≈ 1,1–3,0 ms na klatkę przy MSAA 4× | cel: 240 klatek na sekundę (4,17 ms) |
| Cienie | mapa cieni opisana w `docs/RENDER3D.md` jako „następny krok” | **jeszcze nie zaimplementowane** |

Kolejność rysowania jednej klatki:

1. **Kopiowanie danych** na kartę: pozycje obiektów, macierze kości, zmienione fragmenty terenu, mapa światła.
2. **Przebieg 3D:** niebo → teren → modele nieruchome (rysowane grupowo, *instancing*) → modele animowane →
   bryły efektów → efekty przezroczyste (znaki na ziemi, efekty od najdalszych, cząsteczki na końcu).
3. **Przetwarzanie końcowe** obrazu 3D (bloom, korekcja kolorów).
4. **HUD i menu** rysowane na wierzchu, w 2D — zawsze ostre, bez efektów.

### 3.4 Modele i animacje

| Element | Rozwiązanie | Co to znaczy |
|---|---|---|
| Format | **`.glb`** (binarny glTF 2.0) [U-667] | otwarty standard; plik da się otworzyć w Blenderze |
| Co jest w 3D | **wszystko, co stoi na mapie**: postacie, stwory, potwory, towarzysze, budynki, sklepy, drzewa, krzaki, skały, ściany z umiejętności, wulkan, portal, runy, totemy (*wards*), kurier, sokół | 2D jest tylko w HUD i menu |
| Liczba modeli | **409** plików `.glb` w domyślnej paczce (z czego 124 to wersje uproszczone `_lod`) | — |
| Zasady modelu | oś Y w górę, metry, środek podstawy w początku układu, przód = +Z, **jedna siatka, jedna tekstura (atlas)**; opcjonalne atrybuty `_TEAM` (kolor drużyny) i `_GLOW` (świecenie) | prosty, przewidywalny format dla twórców |
| Animacja | **szkieletowa**: jeden szkielet (≤ 256 kości), nazwane klipy (`idle`, `walk`, `run`, `attack`, `crit`, `cast`, `dash`, `death`, `recall`, `swim`, emotki, umiejętności, `form_*`) [U-597][U-665] | ruch ciała liczony z kości, nie z gotowych obrazków |
| Odtwarzanie | próbkowanie w czasie rysowania (interpolacja *slerp*), płynne przejście 0,15 s przy zmianie klipu; cios ataku trafia w 42 % klipu [X-297] | animacja płynna przy każdej liczbie klatek |
| Chód | szybkość kroków dopasowana do faktycznie przebytej drogi [U-675] | stopy nie „ślizgają się” |
| LOD | `<id>_lod.glb` (ok. 4 tys. trójkątów, połowa tekstury) dla małych obiektów na ekranie; nigdy w Ultra | mniej pracy dla karty graficznej |
| Skórki | `<postać>__<skórka>.glb` (przekolorowany atlas) + obrazy w `champions/<id>/skins/<skórka>/`; serwer przekazuje skórkę innym graczom [U-200][X-144] [Z: Minecraft] | gracz może mieć własny wygląd postaci |
| Efekty | cząsteczki (płomienie, iskry, dym), wstęgi i smugi, znaki na ziemi dokładnie w kształcie trafienia, bryły (kolce lodu, głazy) | efekty pokazują prawdziwy hitbox umiejętności |

**Jak powstaje model postaci** (wszystko tymczasowe):

1. **Obrazy 2D** z ComfyUI (FLUX.2 klein): postać z przodu, z tyłu i z boku (po 87), ikona i splash (po 71).
2. Widok z tyłu i z boku to **edycja widoku z przodu** — żeby tył nie był lustrzanym odbiciem przodu.
3. **Blender** (`art_models.py`): wycina sylwetkę z obrazu, „nadmuchuje” ją w zamkniętą bryłę (głębia z widoku z boku),
   maluje z trzech widoków, dodaje szkielet i styl rzucania czarów zależny od żywiołu → `<id>.glb` + `<id>_lod.glb`.
4. `install_art.py` kopiuje ikonę (128 × 128) i splash (400 × 585) do paczki zasobów.

Wcześniej (do połowy listopada 2026) gra używała pseudo-3D: arkuszy obrazków w 8 kierunkach. Zostały one **usunięte**
i zastąpione prawdziwym 3D na życzenie autora: *„models shouldnt be like changable pictures but 3d model + programmed movments”*.

### 3.5 Dźwięk

| Element | Rozwiązanie | Co to znaczy |
|---|---|---|
| Format | **WAV** (wczytywany przez SDL) | starsza dokumentacja wspomina `.ogg`, ale kod czyta tylko WAV |
| Mikser | własny mikser programowy na strumieniu SDL3; kategorie z osobną głośnością, łagodny limiter, ściszanie muzyki, płynne zapętlenie [U-201][X-18][X-201] | dźwięki nie przesterowują się, gdy gra ich wiele naraz |
| Spiker | angielski (Piper), polski (Chatterbox); język głosu może iść za językiem tekstu albo być ustawiony osobno [U-239][U-512] | — |
| Liczba plików | 323 dźwięki WAV + 2 utwory muzyczne w domyślnej paczce | wszystkie tymczasowe |
| Dźwięk jako mechanika | to, co jest poza polem widzenia, ale w zasięgu słuchu, jest pokazane jako fale dźwięku [W] | dźwięk niesie informację w rozgrywce |
| **Czat głosowy** | 16 kHz mono, kodek **IMA ADPCM** (4:1, ok. 64 kbit/s), pakiety 40 ms, UDP; osobny proces `em_voice`; serwer tylko przekazuje głos, niczego nie zapisuje [X-23][X-284][U-553][U-554] | czat głosowy drużynowy i „w pobliżu” (*proximity*) |

### 3.6 Sieć

| Element | Rozwiązanie | Co to znaczy |
|---|---|---|
| Model | **serwer autorytatywny**: klienci wysyłają tylko polecenia, serwer liczy wynik i sprawdza każde polecenie (zasięg, czas odnowienia, zasób) [X-01][X-24][U-211] | utrudnia oszukiwanie — klient nie decyduje o wyniku |
| Krok symulacji | **128 Hz** (128 kroków na sekundę), niezależny od klatek obrazu [U-102][X-05] | ta sama dokładność gry przy każdej płynności obrazu |
| Matematyka | **liczby całkowite**: pozycje w podjednostkach (1 jednostka = 256 podjednostek, format „Q24.8”), HP w setnych, procenty jako liczby całkowite; liczby zmiennoprzecinkowe tylko w rysowaniu [X-04] | wynik jest identyczny na każdym komputerze |
| Determinizm | to samo ziarno losowości + te same polecenia = ten sam skrót stanu (`state_hash()`) [U-592] | podstawa powtórek i testów |
| Transport | **ENet na UDP**, port **7777**; głos na porcie 7778 | — |
| Migawki stanu | co 2 kroki = **64 Hz** (`snap_div=2`; `--snap-div 1` = 128 Hz) [X-93]; od protokołu 35 wysyłane są **tylko zmiany** względem ostatniej migawki potwierdzonej przez klienta [U-572] | mniej danych w sieci |
| Treść migawek | tylko liczby i wyniki; cała grafika liczona u klienta [U-211]; serwer decyduje, kto co widzi (mgła wojny) | nie da się „podejrzeć” przeciwnika z danych |
| Klient | osobny wątek sieci co 1 ms [X-125]; przewidywanie ruchu własnej postaci [X-02]; kompensacja opóźnień — umiejętności startują o pół pingu wcześniej (max 100 ms) [X-03][X-283] | gra reaguje szybko mimo opóźnienia sieci |
| Lobby | właściciel lobby wybiera mapę, systemy, tryb; link zaproszenia `em-join://host:port` [U-422][X-194] | — |
| Matchmaking | kolejka na serwerach dedykowanych (`queue_min` graczy → losowe drużyny) [U-423]; akceptacja znalezionego meczu [U-623] [Z: LoL] | — |
| Ranking | ukryty Elo (MMR, start 1200), widoczne punkty LP, rangi Iron … Master; balans drużyn według umiejętności [U-276][X-139] [Z: LoL] | ranking osobny dla każdego serwera; można wyłączyć (`ranked=0`) |
| Konta | opcjonalne (`registration=1`); logowanie w stylu SCRAM-SHA-256: hasło **nigdy nie jest wysyłane**, serwer przechowuje tylko sól, liczbę iteracji i klucz [U-103][U-182][U-374] | bezpieczne logowanie bez przesyłania hasła |
| Zawartość przez sieć | serwer wysyła własne postacie, mapy `.emap`, pliki wersji (z identyfikatorem z sumy kontrolnej) [Z: Europa Universalis 4], dane paczek, skórki, emotki [U-277][U-374][U-375][U-525] | gracz nie musi niczego instalować ręcznie |
| Powtórki | pliki `.emr`: ustawienia meczu, gracze, ziarno losowości, **wszystkie polecenia**, sumy kontrolne; odtwarzane przez ponowne uruchomienie silnika (ok. 1,5 KB na minutę) [X-19] | powtórka jest bardzo mała, bo nie zapisuje obrazu |
| Widzowie | `--spectate`, widok wybranej drużyny, reżyser (F9), nagrywanie wideo przez ffmpeg (F10) [X-20][U-549][U-587] | — |
| Adres publiczny | serwer sam sprawdza swój publiczny adres (zapytanie STUN) [X-276] | łatwiejsze hostowanie w internecie |

### 3.7 Platformy i instalatory

| System | Pakiet | Jak powstaje |
|---|---|---|
| Windows 10 / 11 | `elemental-moba-setup-<wersja>.exe` (menu Start, ikona na pulpicie, serwer i kreatory, deinstalator; bez podpisu) | Inno Setup (`install/windows/elemental-moba.iss`), CI na `windows-latest` z MSYS2 |
| macOS (Apple Silicon) | `elemental-moba-<wersja>-macos.dmg` | `install/macos/make_app.sh`, CI na `macos-latest` |
| Linux x86-64 | `…-x86_64.AppImage` (jeden plik) oraz `…-linux-x86_64.tar.gz` z `install.sh` / `uninstall.sh` | `install/linux/make_packages.sh`, CI na Ubuntu 24.04 |
| Ze źródeł | `install/linux.sh` (Arch/CachyOS, Debian/Ubuntu, Fedora, openSUSE), `install/macos.sh` (Homebrew), `install/windows.ps1` (MSYS2) [U-499] | jeden skrypt na system |
| Pendrive | `tools/make_bundle.sh <folder>` — gra, programy, instalatory, sumy kontrolne | [U-526] |

| Element | Opis |
|---|---|
| **CI (GitHub Actions)** | `.github/workflows/build.yml`: przy każdym wysłaniu kodu na `main` buduje Windows, macOS i Linux; przy znaczniku `v*` dołącza trzy instalatory do wydania (*Release*) [X-258][U-593] |
| Numer wersji | `0.<protokół sieciowy>.<liczba commitów>` (skrypt `install/version.sh`) — dlatego CI pobiera całą historię git |
| Instalacja tylko do odczytu | gra zainstalowana w `/opt`, jako AppImage lub `.app` kopiuje swoje pliki raz na wersję do folderu użytkownika, żeby można było zapisać ustawienia, powtórki i własne postacie |
| **Stan** | instalatory są budowane automatycznie przez CI, ale **nie zostały jeszcze sprawdzone ręcznie** przez człowieka (PLAN M33/M35); wersja macOS jest niesprawdzona |

### 3.8 Narzędzia pomocnicze w C++ i Pythonie

**Narzędzia C++** (budowane razem z grą):

| Narzędzie | Do czego | Co to znaczy |
|---|---|---|
| `sim_run` | mecz botów bez okna; wynik co minutę; `--profile` (czas każdej części symulacji), `--hash` (sprawdzenie determinizmu) [X-21][X-147] | szybki test balansu i wydajności |
| `fuzz_templates` | buduje losowe postacie z szablonów umiejętności i sprawdza, czy nic się nie psuje (wolne kroki, złe pozycje, HP, zawieszone stany) [U-592] | automatyczne szukanie błędów |
| `dump_content` | wypisuje i sprawdza zawartość: `--check-champ <plik>`, `--check-version <nazwa>`, `--interactions`, `--stat-systems`, `--audit`, `--check-icons` [X-187] | sprawdzenie pliku bez uruchamiania gry |
| `make_default_pack` | tworzy tymczasową domyślną paczkę zasobów [U-197] | — |
| `map_preview` | mapa jako obrazek (1 piksel = 1 komórka) | — |
| `sky_timeline` | tabela dnia, nocy, księżyca i zdarzeń od 0:00 do 66:00 | — |
| `em_view3d` | sam renderer 3D: teren, budynki, postacie; `--check` sprawdza każdy model `.glb` (metry, położenie, zapętlenie animacji…) [U-667] | kontrola jakości modeli |

**Narzędzia Python:**

| Skrypt | Do czego |
|---|---|
| `tools/build_shaders.py` | GLSL → SPIR-V → nagłówki C++ (`--msl` dla macOS) |
| `tools/pack_index.py` | indeks paczki zasobów `manifest.json`, `README.txt`, sprawdzenie paczki, „skąd pochodzi każdy plik” [U-698][X-303] |
| `tools/lang_fill.py`, `tools/lang_proof.py` | szkic tłumaczenia i korekta polskiego pliku językowego lokalnym modelem (Ollama) [U-508][U-512] |
| `debug/automated/skill_audit.py` | szuka umiejętności, których liczby nie zgadzają się z opisem [U-508] |
| `tools/make_icons.py` | ikony instalatorów |
| `tools/items/dota_items.py` | generuje zestaw przedmiotów w stylu Dota 2 jako **własne** przedmioty gry (własne nazwy, przeskalowane liczby) [U-656] |
| `tools/art/*.py` | grafiki, modele i dźwięki — rozdział 1 |
| `hands/em_hands.py` | śledzenie dłoni i twarzy (MediaPipe); wypisuje tylko liczby, nigdy obrazy [U-567][U-704] |

---

## 4. Budowa silnika — spis elementów

### 4.1 Schemat architektury

```
  KOMPUTER GRACZA (klient: elemental_moba)                SERWER (em_server albo elemental_moba --server)
 +--------------------------------------------+         +---------------------------------------------+
 |  wejście: klawiatura, mysz                 |         |  net/  server.cpp  — stały krok 128 Hz      |
 |  (opcjonalnie: em_face, em_hands.py,       |         |        server_lobby — lobby, draft, kolejka |
 |   rozpoznawanie samogłosek)                |         |        server_match — migawki, pauza        |
 |            |                               |         |        server_replay — powtórki, widzowie   |
 |            v                               | polece- |        ranking, accounts, server_config     |
 |  client/  ekrany, HUD, sklep, ustawienia ---+-------->|                 |                           |
 |           net_client (wątek co 1 ms)       |  nia    |                 v                           |
 |            ^                               |  (UDP)  |  game/  World — symulacja (liczby całkowite)|
 |            |                               |         |         postacie, umiejętności, mechaniki,  |
 |            |       migawki stanu 64 Hz     |<--------+         jednostki, boty, wersje, paczki     |
 |            |       (tylko zmiany)          |         |                 |                           |
 |            v                               |         |                 v                           |
 |  render3d/ renderer 3D (SDL3 GPU, Vulkan)  |         |  core/  siatka 512x512, komórka 32-bit,     |
 |  postfx    bloom, korekcja kolorów         |         |         żywioły, statystyki, zegar nieba    |
 |  audio     mikser, spiker                  |         |  map/   generatory terenu                   |
 +--------------------------------------------+         +---------------------------------------------+
        ^                                                         |
        |      zawartość serwera: własne postacie, mapy,          |
        +------ wersja gry, dane paczek, skórki, emotki <---------+

  em_voice (klient)  <====== głos, UDP port 7778 ======>  em_voice (serwer — tylko przekazuje)
```

Najważniejsze zasady:

1. **Serwer liczy, klient rysuje.** Symulacja (`game/`, `core/`, `map/`) jest wspólna dla serwera i trybu treningowego.
2. **Klient wysyła tylko polecenia** (ruch, atak, umiejętność), serwer odsyła tylko liczby.
3. **Wszystkie efekty wizualne** (modele, cząsteczki, dźwięki) powstają u klienta na podstawie tych liczb.
4. **Głos i śledzenie twarzy / dłoni działają w osobnych procesach**, żeby nie spowalniać gry.

### 4.2 Moduły katalogu `src/`

| Moduł | Linie kodu | Co zawiera | Kluczowe pliki |
|---|---|---|---|
| `src/core/` | 5 210 | deterministyczne „cegiełki”: głównie dane `constexpr` i matematyka całkowitoliczbowa | `cell.hpp` (32-bitowa komórka mapy), `grid.hpp` (siatka 512 × 512), `world_clock.hpp` (doba, księżyc, zdarzenia), `sky_effects.hpp`, `elements.hpp` (żywioły i co blokuje co), `stats.hpp`, `status.hpp` (efekty kontroli tłumu), `hitbox.hpp`, `numbers.hpp` (wzory liczb `+30%`, `*1.5`), `json.hpp` |
| `src/map/` | 805 | generatory terenu (deterministyczny szum) | `default_map.cpp` (Elemental World), `twisted_grove.cpp` (Foggy Swamp), `mode_maps.cpp` (Seal Ring, Howling Gorge, Ember Pit, Crescent Hollow), `places.cpp` (bagna, wulkany) |
| `src/game/` | 38 363 | symulacja i cała zawartość gry | `world.hpp/.cpp` (świat, jednostki, polecenia, stały krok, `state_hash()`), `content.hpp` (definicje umiejętności i postaci), `champions/` (73 wbudowane postacie, `custom.cpp` — czytnik plików `.champ`), `skills/`, `mechanics/` (walka, rzucanie, efekty, ruch, ścieżki, widzenie, zmysły, zasoby, ekonomia; **sekcje według pochodzenia**: `lol*.cpp`, `dota*.cpp`, `smite*.cpp`, własne `bending_cc.cpp`), `mobs/` (stwory, dżungla, wieże, cele), `match/` (mapy, tryby, zasady, kolejność ustawień), `loadout/` (runy, maestrie, aspekty), `ai/` (boty), `versions.cpp`, `packs.cpp` |
| `src/net/` | 4 651 | sieć z serwerem autorytatywnym | `protocol.hpp` (wiadomości, migawki), `server.cpp`, `server_lobby.cpp`, `server_match.cpp`, `server_replay.cpp`, `ranking.*`, `accounts.*`, `server_config.*` |
| `src/client/` | 23 676 | program gracza: ekrany, HUD, wejście, dźwięk, ustawienia, paczki | `app.cpp` (okno, pętla główna), `game_view.cpp`, `world3d.cpp`, `hud.cpp`, `item_browser.cpp` (sklep), `camera3d.cpp`, `net_client.cpp`, `postfx.cpp`, `resources.cpp` (szukanie plików w paczkach), `locale.cpp` (tłumaczenia), `settings.cpp`, `face_track.cpp`, `hand_gestures.cpp`, `sound_keys.cpp`, `voice_link.cpp`; `screens/` (menu, multiplayer, wybór postaci, ustawienia gry, opcje, ekran po meczu, znajomi) |
| `src/render3d/` | 7 825 | jedyny renderer 3D (SDL3 GPU) | `renderer.*` (potoki, przesyłanie danych, asynchroniczne wczytywanie modeli, ochrona przed brakiem pamięci GPU), `glb.cpp` (własny czytnik glTF), `anim.*` (animacja szkieletowa), `terrain.*` (teren w kawałkach 16 × 16), `camera.*` (5 kamer), `effects.*` (efekty umiejętności), `shaders/` |
| `src/apps/` | 7 173 | osobne programy | pięć kreatorów, `server_app.cpp`, `face_tracker.cpp`, `voice_app.cpp`, `main_maker.cpp` |
| `src/main.cpp` | 140 | punkt wejścia gry `elemental_moba` (klient + `--server`) | — |

Pozostałe cechy silnika:

| Cecha | Opis |
|---|---|
| System jednostek | własny, prosty (wektory jednostek i efektów + mapa id → indeks); jeden krok meczu 5v5 ≈ 0,8 ms [X-83] |
| Rodzaje jednostek | postacie, stwory, wieże, inhibitory, nexus („Nation Shrine”), potwory, bossowie, towarzysze, kurierzy, totemy, przywołańce |
| Wyszukiwanie ścieżek | A* na siatce 512 × 512 (8 kierunków, wygładzanie ścieżki), mapa odstępów dla rozmiaru ciała, limit 15 000 komórek na krok [X-09][X-148][X-162] |
| Strażnicy wydajności | `logs/slow_ticks.txt` (krok > 50 ms), `logs/slow_frames.txt` (klatka > 200 ms) [X-211] |

### 4.3 Programy budowane z projektu

| Program | Do czego |
|---|---|
| `elemental_moba` | **gra**: menu, trening z botami, dołączanie do gry, hostowanie meczu; z `--server` — serwer bez okna |
| `em_server` | **tylko serwer**, z oknem wszystkich ustawień (zapisywanych w `server.cfg`) albo bez okna (`--nogui`) [U-511] |
| `em_champion_maker` | kreator postaci (także w oknie gry) |
| `em_map_maker` | kreator map |
| `em_item_maker` | kreator przedmiotów |
| `em_loadout_maker` | kreator zestawów (kamienie kluczowe, drzewka, odłamki, klasyczne runy, maestrie) — zapisuje linie w wersji gry |
| `em_unit_maker` | kreator jednostek (stwory, budowle, potwory) — zapisuje linie w wersji gry |
| `em_view3d` | przeglądarka renderera 3D i kontrola modeli |
| `em_face` | śledzenie twarzy (tylko gdy znaleziono ONNX Runtime) [U-551] |
| `em_voice` | czat głosowy (po stronie klienta i serwera) [U-553][U-554] |
| `sim_run`, `fuzz_templates`, `dump_content`, `make_default_pack`, `map_preview`, `sky_timeline` | narzędzia (punkt 3.8) |

Kreatory opisuje osobna dokumentacja: [kreatory/README.md](kreatory/README.md).

### 4.4 Opcje uruchamiania (wiersz poleceń)

| Opcja | Działanie |
|---|---|
| `--windowed`, `--size` | okno zamiast pełnego ekranu, rozmiar okna |
| `--server` | serwer dedykowany bez okna |
| `--port N` | port serwera (domyślnie 7777) |
| `--tick N` | kroki symulacji na sekundę (domyślnie 128) |
| `--snap-div N` | migawka co N kroków (domyślnie 2 = 64 Hz) |
| `--pick-seconds N` | czas wyboru postaci (0 = bez limitu) |
| `--unranked`, `--no-matchmaking` | bez rankingu, bez kolejki |
| `--version <nazwa>` | wersja gry (folder w `versions/`) |
| `--map`, `--queue`, `--queue-min`, `--start-min`, `--first-wave` | mapa, kolejka, minimalna liczba graczy, czas startu, pierwsza fala stworów |
| `--join`, `--name` | dołącz do serwera, nazwa gracza |
| `--practice`, `--practice-map` | trening, mapa treningu |
| `--practice-with <plik.champ>` | trening z daną postacią (używane przez przycisk kreatora „Test in practice”) |
| `--spectate`, `--replay` | tryb widza, odtworzenie powtórki |
| `--lang`, `--quality`, `--effects` | język, jakość grafiki, poziom efektów |
| `--autotest N`, `--champ N`, `--shot`, `--shots`, `--manual`, `--no-start`, `--wait` | testy automatyczne i zrzuty ekranu |

Przykłady:

```sh
./build/elemental_moba                        # menu gry
./build/em_server --nogui --port 7777         # serwer bez okna
./build/elemental_moba --server --port 7777   # to samo z programu gry (czyta też server.cfg)
SDL_VIDEO_DRIVER=offscreen ./build/elemental_moba --autotest 40 --shot shot.bmp --champ 0   # test bez ekranu
```

Gra sama znajduje foldery `resourcepacks/` i `lang/` (w bieżącym folderze, obok programu albo 1–2 foldery wyżej) [X-129].

---

## 5. Pliki gry — rodzaje, położenie i ręczna edycja

Zasada ogólna: **zawartość gry to dane, a nie kod.** Mechaniki są w silniku; postacie, wersje, mapy, paczki i ustawienia
to pliki, które można otworzyć zwykłym edytorem tekstu (poza grafiką, modelami i dźwiękami).

### 5.1 Tabela plików

| Plik / rozszerzenie | Gdzie | Co zawiera | Tekstowy? | Edycja ręczna |
|---|---|---|---|---|
| `.champ` | `custom_champions/`; od serwera: `custom_champions/_server/`; w paczce: `resourcepacks/<paczka>/champions_data/` | jedna własna postać: same wartości (statystyki, umiejętności P W E R T Y, własne Q/F/G, aspekty, kombinacje, klucze modelu) | tak (`klucz = wartość`, `#` komentarz) | **tak** — edytor tekstu lub kreator postaci; sprawdzenie: `dump_content --check-champ` |
| `version.txt` | `versions/<nazwa>/` | wersja gry: opis, `base = official-0.1`, zmiany liczb (`champion.`, `skill.`, `item.`, `setup.`, `aspect.`, `unit.`), zasady `rule.`, listy `allow.`, ustawienia map `map.<id>.`, `mods`, `resource_pack`, bloki `[patch …]` | tak | **tak** — jeden błąd odrzuca całą wersję (zostają liczby oficjalne) |
| `patches/*.txt` | `versions/<nazwa>/patches/` | łatka jako osobny plik (warunki `when.map`, `when.mode`, `when.systems`, `when.champion`) | tak | **tak** |
| `pack/` | `versions/<nazwa>/pack/` | grafiki i dźwięki używane tylko w tej wersji (np. ikony przedmiotów wersji `lol-mod`) | foldery plików | tak — podmiana plików |
| `pack.txt` | `resourcepacks/<paczka>/` | nazwa, opis, rodzaj (`full`, `textures`, `models`, `sounds`, `music`, `skins`, `map`, `sample`, `champions`), autor, linie `loadout = …` | tak | **tak** |
| `manifest.json` | `resourcepacks/<paczka>/` | spis każdego pliku paczki: id, rodzaj, ścieżka, rozmiar, skrót BLAKE2b, warianty, dane, zestawy | JSON | **nie** — generuje go `tools/pack_index.py` (uruchomić po każdej zmianie paczki) |
| `README.txt` | każda paczka | co gdzie leży + notatki autora paczki | tak | tak (notatki poniżej oznaczonej linii są zachowywane przy generowaniu) |
| `data/*.txt`, `data/*.json` | `resourcepacks/<paczka>/data/` | linie wersji i łatki niesione przez paczkę (działają tylko, gdy paczka jest paczką lobby) | tak | **tak** |
| foldery paczki | `resourcepacks/<paczka>/` | `champions/`, `models3d/`, `textures/`, `icons/`, `screens/`, `sounds/`, `music/`, `fonts/`, `emotes/`, `fx/`; warianty `<plik>_01`, `_02` | pliki binarne | tak — podmiana dowolnego pliku |
| `.glb` | `resourcepacks/<paczka>/models3d/` | model 3D (glTF binarny): siatka, atlas, szkielet, klipy animacji; `_lod` = wersja daleka; `<postać>__<skórka>` = skórka | binarny | w Blenderze / kreatorze postaci; sprawdzenie: `em_view3d --check` |
| `.png` | paczki | ikony, splashe, tekstury, ekrany, emotki | binarny | edytor grafiki |
| `.wav` | paczki (`sounds/`, `music/`), `custom_emotes/` | dźwięki, muzyka, spiker (foldery `en/`, `pl/`) | binarny | edytor dźwięku |
| `.emap` | `custom_maps/<id>.emap` | własna mapa: nagłówek `EMAP1`, ustawienia jako linie tekstu, potem komórki terenu (binarnie, kodowanie długości serii) | **mieszany** | nagłówek — tak; teren — tylko w kreatorze map |
| `.emr` | `replays/` | powtórka: `EMR1`, wersja, mapa, ziarno, polecenia, sumy kontrolne | binarny | nie |
| `.emh` | `replays/` | wpis historii meczów (`EMH1`): gracze, statystyki | binarny | nie |
| `settings.cfg` | folder gry (prywatny, poza gitem) | wszystkie ustawienia gracza: nazwa, język, klawisze, kamera, grafika, dźwięk, twarz/dłonie/głos, zestawy gry | tak (`klucz=wartość`) | **tak** — usunięcie pliku przywraca ustawienia domyślne; zawiera prywatny klucz gracza — **nie udostępniać** |
| `server.cfg` | folder gry (poza gitem) | wszystkie ustawienia serwera (dla `em_server` i `elemental_moba --server`) | tak (`klucz=wartość`) | **tak** — lub okno `em_server` |
| `lang/<kod>.txt` | `lang/pl.txt` (9 115 linii) | tłumaczenie: każda linia `tekst angielski=tłumaczenie` | tak | **tak** — prawa strona; brak linii = tekst angielski |
| `custom_emotes/<nazwa>/` | `custom_emotes/` | własna emotka: `emote.png` (≤ 256 × 256 px, ≤ 96 KB) + opcjonalnie `sound.wav` (≤ 256 KB, ok. 4 s) | pliki | **tak** |
| `SERVER.txt` | główny folder | adres publicznego serwera testowego | tak | tak |
| `server_data/` | folder gry (poza gitem) | `ratings*.txt` (MMR / LP), `accounts_<port>.txt` (sól, iteracje, klucz — nie hasło) | tak | nie zalecane |
| `logs/` | folder gry | `server.log`, `slow_ticks.txt`, `slow_frames.txt`, logi narzędzi | tak | nie (tylko odczyt) |
| `.onnx`, `.task` | `face_models/`, `hand_models/` | modele śledzenia twarzy i dłoni (zewnętrzne, z licencjami) | binarny | nie |
| `.flp` | tworzone tymczasowo przez `tools/art/fl_make_sounds.py` (nie są przechowywane w repozytorium) | projekty FL Studio dla dźwięków | binarny | w FL Studio |
| `CMakeLists.txt` | główny folder | opis budowania | tak | dla programistów |
| `.github/workflows/build.yml` | repozytorium | CI (YAML) | tak | dla programistów |
| `install/game-files.txt` | `install/` | lista plików potrzebnych zainstalowanej grze | tak | dla programistów |
| `SPEC.md`, `ENGINE-EXTRAS.md`, `OPEN-QUESTIONS.md`, `PLAN.md` | główny folder | plan autora, dodatki AI, pytania otwarte, kamienie milowe | tak (Markdown) | dokumenty projektu |
| `zrodla/` | repozytorium (prywatne, poza gitem) | oryginalne pliki z pomysłami autora — kopiowane, nigdy nie edytowane | tak | nie |

Starsze dokumenty techniczne (po angielsku) opisują wybrane pliki dokładniej:
[../champion-file.md](../champion-file.md) (plik `.champ`), [../making-a-pack.md](../making-a-pack.md) (paczki zasobów),
[../game-setup.md](../game-setup.md) (wersje, łatki, kolejność ustawień), [../own-champions.md](../own-champions.md),
[../RENDER3D.md](../RENDER3D.md) (format modeli).

### 5.2 Przykłady plików do ręcznej edycji

#### Własna postać — `custom_champions/example.champ` (cały plik)

```ini
# Własna postać. Skopiuj ten plik, zmień go, potem włącz w Menu → Own champions.
# Każdy błąd = plik jest pomijany (powód jest pokazany w menu).
base = Ember Monk          # skopiuj wszystko z tej postaci
name = Ash Monk            # nowa, unikalna nazwa
hp = 560                   # zdrowie
attack = 55
move_speed = 340
attack_range = 470         # od krawędzi do krawędzi
colour = cc7733
w = Lava Pool              # dowolna istniejąca umiejętność, po nazwie
y = Volcano                # Y = umiejętność ostateczna (od 6. poziomu)
```

(Komentarze przetłumaczone na polski; w pliku są po angielsku.)

Fragment bardziej rozbudowanej postaci (`custom_champions/cinder_ronin.champ`) — umiejętność z szablonu `@cone`:

```ini
w = @cone                  # wachlarz ognia z miecza; czubek pali najmocniej
w.name = Ember Fan
w.sub = Fire
w.dmg = 70                 # obrażenia
w.dmg_rank = 35            # + obrażenia na każdą rangę
w.ad = 70                  # + 70 % ataku
w.range = 330
w.width = 280
w.cd_ms = 7000             # czas odnowienia 7 s
w.cc = Burn                # efekt: podpalenie
w.cc_ms = 2000
w.sweet_pct = 30           # „słodki punkt” (czubek) trafia o 30 % mocniej
```

Zapis liczb działa wszędzie tak samo (postacie, wersje):

| Zapis | Znaczenie |
|---|---|
| `570` | ustaw wartość |
| `+40` / `-40` | dodaj / odejmij |
| `+30%` / `-20%` | o 30 % więcej / o 20 % mniej niż wartość poprzednia |
| `150%` | 150 % wartości poprzedniej |
| `*1.5` | pomnóż |

#### Paczka zasobów — układ folderów

```
resourcepacks/moja_paczka/
  pack.txt                       nazwa, opis, rodzaj, autor
  README.txt                     co gdzie leży (generuje tools/pack_index.py --readme)
  manifest.json                  spis plików (generuje tools/pack_index.py)
  champions/
    ember_monk/
      base/icon.png              ikona postaci (128 x 128)
      base/splash.png            duży obraz (400 x 585)
      skins/comet/icon.png       skórka "comet"
      skins/comet/splash.png
  models3d/
    ember_monk.glb               model postaci
    ember_monk_lod.glb           wersja daleka
    ember_monk__comet.glb        model skórki (dwa podkreślniki)
  textures/grass.png             podłoże
  textures/grass_01.png          wariant numerowany
  icons/skills/  icons/items/  icons/stats/
  screens/                       menu, wczytywanie, zwycięstwo, porażka
  sounds/fx/  sounds/ui/  sounds/world/  sounds/champions/<id>/  sounds/pl/  sounds/en/
  music/menu.wav  music/match.wav
  fonts/
  emotes/<nazwa>/emote.png
  data/*.txt  data/*.json        (opcjonalnie) liczby i zasady paczki
  champions_data/<id>.champ      (opcjonalnie) postacie niesione przez paczkę
```

Paczka **nie musi być kompletna** — czego nie ma, gra bierze z następnej paczki (punkt 5.3).

Przykład `pack.txt` (`resourcepacks/autumn_realm/pack.txt`):

```ini
name = Autumn Realm
description = The whole map in autumn colours. Any file of the default pack can be replaced here.
kind = textures
```

#### Wersja gry — `versions/<nazwa>/version.txt`

Cały plik `versions/dota-6.88/version.txt` — gra z zasadami w stylu Dota 2 z epoki 6.88:

```ini
description = Dota-like 6.88: one river pit, side shops, team courier, Attribute Bonus, old runes and gold
base = official-0.1

allow.dota = 1
rule.dota.era = 688
```

Fragment `versions/balance-test/version.txt` — zmiany liczb:

```ini
description = Small balance test: Ember Monk tougher and faster, Fire Bolt weaker, ...
base = official-0.1

champion.Ember Monk.hp = 570            # oficjalnie 540
champion.Ember Monk.move_speed = 345    # oficjalnie 335
skill.Fire Bolt.damage = 70             # oficjalnie 80
skill.Fire Bolt.cooldown_ms = 6000      # oficjalnie 5000
setup.mastery.Sparks.value = +20%       # zmiana w systemie maestrii
```

Łatka (fragment `versions/patch-test/version.txt`) — działa tylko na jednej mapie w jednym trybie:

```ini
[patch Swamp altars]
when.map = foggy_swamp
when.mode = twin_altars
champion.Ember Monk.hp = -5%
rule.crit_damage = 160
```

Gotowe wersje w folderze `versions/`: `balance-test`, `lol-mod`, `patch-test`, `dota-6.88`, `dota-7.07`, `dota-7.23`,
`dota-7.33`, `smite-season-4`, `smite-year-12` (opis w rozdziale 6.2).

#### Ustawienia serwera — `server.cfg` (fragment)

```ini
# Elemental MOBA server settings. Used by em_server and by elemental_moba --server.
name=elemental-moba server
motd=Welcome!
version=official-0.1
port=7777
tick_hz=128                  # kroki symulacji na sekundę
snap_div=2                   # migawka co 2 kroki = 64 Hz
pick_seconds=90              # czas wyboru postaci
registration=0               # konta graczy wyłączone
ranked=1                     # ranking włączony
matchmaking=1
allow_custom_champions=1     # serwer przyjmuje i rozsyła własne postacie
allow_own_emotes=1           # własne emotki graczy
queue_min=2                  # minimalna liczba graczy w kolejce
```

Dodatkowe linie zasad i paczek (przykład z `docs/game-setup.md`):

```ini
rules = rule.crit_damage 200; allow.denies 0
packs = autumn_realm         # paczki lobby
lobby_versions = 1           # właściciel lobby może zmienić wersję gry
```

(Adresy IP i hasła serwera nie są podawane w dokumentacji.)

#### Tłumaczenie — `lang/pl.txt` (fragment)

```ini
# Polski. Każda linia: tekst angielski=tekst polski. Skopiuj ten plik jako lang/<kod>.txt, aby dodać język.
# Brakująca linia = zostaje tekst angielski.
Add server=Dodaj serwer
ALIGNMENT=KONIUNKCJA
Attack range=Zasięg ataku
Attack speed=Szybkość ataku
BAN PHASE — choose a champion to ban=FAZA BANÓW — wybierz bohatera do zbanowania
```

Lewa strona (tekst angielski) jest **kluczem** — nie wolno jej zmieniać. Tłumaczy się tylko prawą stronę.

#### Własna emotka — `custom_emotes/`

```
custom_emotes/
  example_wave/
    emote.png        PNG, maks. 256 x 256 pikseli i 96 KB
    sound.wav        opcjonalnie, maks. 256 KB (odtwarzane ok. 4 s)
```

1. Pierwsze 4 foldery (alfabetycznie) trafiają do koła emotek, po 6 emotkach oficjalnych.
2. Emotki są wysyłane po zatwierdzeniu postaci.
3. Inni gracze widzą je tylko, gdy serwer na to pozwala (`allow_own_emotes=1`) **i** gdy sami włączyli
   „Show other players' own emotes” w opcjach.
4. Emotki oficjalne zmienia się paczką zasobów: `resourcepacks/<paczka>/emotes/<nazwa>/emote.png`.

### 5.3 Kolejność ładowania paczek i nadpisywanie

Działa **jak w Minecrafcie** [Z: Minecraft]: dla tego samego pliku **wygrywa pierwsza paczka**, która go ma.

| Kolejność | Skąd | Kto wybiera |
|---|---|---|
| 1 | **moje paczki**, w mojej kolejności | gracz (Options → Graphics albo krok 3 w zakładce lobby „Game loadout”) |
| 2 | **paczki lobby** (tych, których gracz nie ma, gra pomija) | właściciel lobby / serwer (`packs = …`) |
| 3 | **paczka wersji gry** (`versions/<nazwa>/pack/`) i paczka wskazana przez wersję (`resource_pack = …`) | wersja gry |
| 4 | **paczka mapy** (`resourcepacks/map_<id mapy>/`) | mapa |
| 5 | **default** (`resourcepacks/default/`) | zawsze na końcu |

Sprawdzenie, skąd pochodzi każdy plik:

- w grze: przycisk „Where each file comes from” w kroku 3 lobby;
- w terminalu: `python3 tools/pack_index.py --sources moja_paczka,autumn_realm --map foggy_swamp`.

Paczki w repozytorium:

| Paczka | Co zawiera |
|---|---|
| `default/` | cała tymczasowa grafika, modele, dźwięki i muzyka gry (ok. 1,4 GB) |
| `autumn_realm/` | mapa w jesiennych kolorach (tekstury) |
| `hubert-test/` | test autora: obrazy własnej postaci i skórki |
| `map_elemental_world/`, `map_foggy_swamp/` | paczki map |
| `sample_variants/` | przykład: warianty numerowane, dane, łatki, własny zestaw gry |
| `avatar_legends/` | dobrowolna paczka fanowska z postaciami (domyślnie wyłączona) |

Liczby i zasady mają **osobną, podobną kolejność** (od najniższego priorytetu): gra → mapa → wersja (+ dane paczek lobby)
→ tryb gry → zasady serwera → łatki. Wyższy poziom wygrywa. Szczegóły: [../game-setup.md](../game-setup.md) i rozdział 6.2.

### 5.4 Bezpieczne zasady ręcznej edycji

1. **Zrób kopię** pliku przed zmianą (np. `moja_postac.champ.bak`). Pliki są małe i tekstowe.
2. **Edytuj zwykłym edytorem tekstu** (kodowanie UTF-8). Jedna linia = jeden klucz `klucz = wartość`; komentarz zaczyna się od `#`.
3. **Nie zmieniaj gry oficjalnej.** Zmiany liczb rób we własnej wersji (`versions/<nazwa>/version.txt`), wygląd — we własnej
   paczce. Paczka domyślna i wersja `official-0.1` pozostają nietknięte.
4. **Sprawdź plik przed uruchomieniem gry:**
   - postać: `./build/dump_content --check-champ custom_champions/<nazwa>.champ`
   - wersja: `./build/dump_content --check-version <nazwa>`
   - paczka: `python3 tools/pack_index.py resourcepacks/<paczka> --check`
   - modele: `./build/em_view3d --check`
5. **Błąd nie psuje gry:** plik postaci z błędem jest pomijany (menu podaje powód); wersja z błędem jest odrzucana w całości
   (zostają liczby oficjalne); błędna linia danych paczki wyłącza dane paczek (lobby podaje powód).
6. **Po zmianie paczki uruchom ponownie `tools/pack_index.py`** — stary `manifest.json` powoduje, że gra przeszukuje
   paczkę na dysku (i zapisuje to w logu).
7. **Po zmianie uruchom ponownie grę lub serwer**, żeby pliki zostały wczytane od nowa.
8. **Postacie z serwera** (`custom_champions/_server/`) to kopie przysłane przez serwer. Zmiany wprowadza się w oryginale
   na serwerze (`custom_champions/` serwera) — serwer wysyła je każdemu graczowi przy dołączeniu.
9. **Kreatory nie nadpisują bez pytania:** „Save as new” nigdy nie nadpisuje, „Overwrite” wymaga drugiego kliknięcia.
   Postać z kluczem `replaces = 1` zastępuje postać wbudowaną; usunięcie pliku przywraca oryginał.
10. **`settings.cfg` jest prywatny** — zawiera osobisty klucz gracza. Nie wysyłaj go nikomu. Usunięcie pliku przywraca
    ustawienia domyślne.
11. **Tylko własna praca w paczkach** — żadnych plików skopiowanych z innych gier (zasada z `docs/making-a-pack.md`).
12. **Nie usuwaj plików na stałe** — przenieś je do kosza; łatwo wtedy cofnąć zmianę.

---

## 6. Mechaniki gry

Ta sekcja opisuje **wszystkie mechaniki gry**, pogrupowane tematycznie. Każda tabela ma ten sam układ:

| Kolumna | Znaczenie |
|---|---|
| **Mechanika** | nazwa mechaniki |
| **Opis** | 1–3 zdania: co robi |
| **Pochodzenie** | **[W]** własny pomysł autora · **[Z: gra]** wzorowane na innej grze · **[AI]** zaproponowane przez asystenta AI (Claude) i zaakceptowane przez autora |
| **Podobne do** | gra, w której istnieje coś podobnego (także przy [W], gdy jest podobieństwo); „—” = nie znaleziono odpowiednika |

> **Uwaga o liczbach.** Wszystkie liczby w tej sekcji pochodzą z obecnego kodu (stan na 28.11.2026). To **wartości testowe** — mogą się zmienić przy każdej rundzie balansu.
>
> **Uwaga o „[W]”.** Oznaczenie [W] znaczy: „nie znaleziono tej mechaniki w podstawowych zasadach League of Legends, Dota 2 ani Smite, według naszej najlepszej wiedzy”. Wiele pomysłów [W] czerpie **motyw** z serialu *Avatar* (*Awatar: Legenda Aanga*, *Legenda Korry*) — serial to źródło tematu, a nie gra, więc takie elementy mają dopisek „(motyw: Avatar)”.

---

### 6.1 Żywioły, pod-żywioły i style bendingu

Podstawą gry jest **bending** — magiczne sterowanie żywiołem (pojęcie z serialu *Avatar*). Każda postać należy do jednego stylu.

| Styl | Pod-żywioły w kodzie | Zasób | Charakter stylu |
|---|---|---|---|
| **Woda** | woda, lód, drewno (rośliny), krew, błoto, para | **Woda** — jak mana, ale odnawia się zależnie od wody w pobliżu | elastyczny, zależny od otoczenia |
| **Ziemia** | ziemia, lawa, metal, zbroja ziemna, zbroja metalowa (+ błoto wspólne z wodą) | **brak** | wolne rzucanie, długie czasy odnowienia, bardzo silne efekty |
| **Ogień** | ogień, niebieski ogień, piorun, kombustia (wybuch) | **Paliwo** + **Gniew ognia** | ofensywny, zależny od słońca i komety |
| **Powietrze** | powietrze (+ para wspólna z wodą) | **brak** | bez kosztu, krótkie czasy odnowienia, szybki |
| **Nie-magowie** | fizyczne | **Amunicja / Energia** | broń, technika, maszyny |
| (tylko sekcja Dota-like) | — | **Mana** | jak w Dota 2 |

| Mechanika | Opis | Pochodzenie | Podobne do |
|---|---|---|---|
| Cztery style magii + nie-magowie | Cała gra (zasoby, interakcje, teren, niebo) jest zbudowana wokół podziału na żywioły. | [W] (motyw: Avatar) | — |
| Pod-żywioły | Każdy styl ma odmiany (np. woda → lód, krew, rośliny), które mają własne reguły i interakcje. | [W] (motyw: Avatar) | — |
| Typ „Avatar” | Mag wszystkich czterech żywiołów: unikalny, potężny, trudny. Maksymalnie **jeden Avatar i jeden Mroczny Avatar na drużynę**; unikalna postać jest w meczu tylko raz (w wersji zwykłej albo mrocznej). | [W] (motyw: Avatar) | — |
| Przebudzenie nie-magów | W 60. minucie (koniunkcja planet) nie-magowie dostają postawę magiczną z pełnym zestawem umiejętności wybranego lub losowego żywiołu. | [W] | — |
| 9 poziomów żaru ognia | Od czerwonego (600 °C) do niebieskiego (3333 °C): gorętszy ogień = więcej obrażeń, szybkości, podpalenia i światła, szybsze topienie lodu; ogień biały i gorętszy zamienia wodę gruntową w parę. | [W] + [AI] (liczby) | — |
| Drużyny jako narody | Domyślnie drużyna A = **Naród Ognia**, drużyna B = **Naród Ziemi**. | [W] (motyw: Avatar) | — |
| Magowie i nie-magowie skalują się inaczej | Magowie skalują się z **mocą żywiołu**, nie-magowie zawsze z **atakiem**. | [W] | LoL (AP / AD) |

---

### 6.2 Tryby meczu, „setupy” i wersje gry

#### 6.2.1 Podstawowe parametry meczu

| Mechanika | Opis | Pochodzenie | Podobne do |
|---|---|---|---|
| 5 v 5 | Tryb podstawowy: dwie drużyny po pięć osób, trzy aleje, cel: zniszczyć bazę przeciwnika. | [Z: LoL] | LoL, Dota 2, Smite |
| Do 32 graczy | Bezwzględny limit 16 v 16 na jednej mapie; presety trybów obsługują od 2 do 8 drużyn. | [W] | — |
| Draft (wybór i bany) | Wybór postaci jak w LoL; faza banów istnieje, ale domyślnie jest wyłączona. | [Z: LoL] | LoL |
| Blind Pick, All Random, klasyczny draft | Tryby wybierania postaci. | [Z: LoL] + [AI] | LoL |
| Własny hosting | Każdy może postawić mecz lub serwer (LAN albo Internet); okno gry wieloosobowej jak w Minecrafcie. | [W] + [Z: Minecraft] (sposób hostowania) | Minecraft |
| Brak sklepu za prawdziwe pieniądze | Zostaje tylko zwykły sklep za złoto zdobyte w meczu. | [W] | — |
| Fazy gry | Wczesna 0:00–18:00, środkowa 18:00–40:00, późna od 40:00; 60:00 = bardzo późna gra (koniunkcja planet). | [AI] (podział) + [W] (60:00) | LoL (fazy umowne) |
| Dłuższe mecze | Mecze mają trwać dłużej niż w LoL: poziom 18 spodziewany między 25. a 66. minutą. | [W] | — |

#### 6.2.2 Wejście do gry — 5 kroków i łatki

Każdy mecz powstaje w tej samej kolejności:

1. **Wersja** gry (np. oficjalna, testowa, „Dota 7.07”),
2. **Mapa**,
3. **Paczki zasobów** (grafika, dźwięki, dodatkowe postacie),
4. **Tryb gry**,
5. **Zasady** (rule set / system),
6. na końcu **łatki** (patches), które nadpisują wszystko.

Priorytet ustawień (od najniższego): **domyślne wartości gry < mapa < wersja < tryb gry < zasady < łatki**. Lobby otwiera się na zakładce **„Game loadout”**: gotowe kombinacje tych kroków wybiera się jednym kliknięciem.

Pochodzenie: **[W]** (kolejność kroków i pomysł „wszystko nadpisywalne”) + **[AI]** (realizacja w kodzie).

#### 6.2.3 Gotowe zestawy gry (game loadouts)

| Zestaw | Co przełącza | Pochodzenie | Podobne do |
|---|---|---|---|
| **Elemental-Moba** (pierwszy, domyślny) | oficjalna wersja na mapie Elemental World, wszystkie systemy według własnego projektu gry | [W] | — |
| **3v3: two lanes** | systemy dawnego trybu 3v3: Ołtarze Duchów, herb bossa, stare runy i mastery — na **własnej** mapie, bez treści innej firmy | [W] + [AI] (własny układ) | dawny, usunięty tryb 3v3 z LoL |
| wpisy z paczek | każda paczka zasobów może dodać własne zestawy (linie `loadout =`) | [W] | — |
| **League-like** | wersja `lol-mod`, sekcja League-like: przedmioty, statystyki i mechaniki w stylu LoL | [Z: LoL] | LoL |
| **Dota-like** | sekcja Dota-like + wszystkie 7 funkcji przełączalnych (sekcja 10.1) | [Z: Dota 2] | Dota 2 |
| **Smite-like** | sekcja Smite-like: jej cele, obozy, przedmioty, statystyki | [Z: Smite] | Smite |
| każdy preset trybu | 32 presety trybów na własnych mapach (6.2.5) | [Z: LoL] (zasady) + [W] (realizacja jako zestawy systemów) | LoL |

#### 6.2.4 Co przełącza „system” (zestaw zasad)

Najważniejszy pomysł tej części: **jedna gra i jeden silnik**, w którym całe sekcje zasad włącza się i wyłącza — **[W]** („jedna zunifikowana gra”). Kolumna „Elemental-Moba” to własny projekt **[W]**; pozostałe kolumny są wzorowane na grach z nagłówka.

| Część | Elemental-Moba (domyślny) [W] | League-like [Z: LoL] | Dota-like [Z: Dota 2] | Smite-like [Z: Smite] |
|---|---|---|---|---|
| **Hitboxy** | hitboxy w kształcie ciała (3–6 kół, kołyszą się przy chodzeniu) | idealne koła o promieniach jak w LoL | koła, rozmiary jak w Dota | koła, sposób Smite |
| **Obrót postaci** | własna szybkość obrotu każdej postaci: „nie natychmiast jak w LoL, nie wolno jak w Dota” | natychmiastowy | szybkości jak w Dota | natychmiastowy |
| **Statystyki** | własne (moc żywiołu, dwa rodzaje przyspieszenia, …) | moc umiejętności (AP), statystyki LoL | atrybuty Siła / Zręczność / Inteligencja | procentowe przeliczniki Smite |
| **Wysokość terenu** | widzenie kończy się na wyższym terenie; walka wręcz sięga 1 poziom w górę | wysokość tylko wizualna | wyższy teren blokuje widzenie, 25 % chybień pod górę (zależnie od ery) | linia wzroku 3D, klify zatrzymują pociski |
| **Przedmioty** | podstawowy zestaw | zestaw w stylu LoL + efekty tylko z LoL | zestaw w stylu Dota, sekretny sklep, przedmioty neutralne, kurier | zestaw w stylu Smite, relikwie, przedmioty jednorazowe |
| **Mechaniki** | własna kontrola tłumu bendingu (Chi Block, Disarm, Subdue) | kradzież życia, omnivamp, „ciężkie rany”, trafienia krytyczne, efekty on-hit, uciszenie, przebicie magii, czary przywoływacza, totemy (wardy), role | dobijanie własnych stworów (deny), wykup (buyback), glif, mana, bash, hex, break, dispel, talenty | krytyczne obrażenia umiejętności, obiekty stawiane (deployables), wzmocnienia z celów, celowanie myszą jak w Smite |

Dodatkowe zasady systemów:

| Mechanika | Opis | Pochodzenie | Podobne do |
|---|---|---|---|
| Listy dozwolonych (allow lists) | Dla mapy lub wersji całe sekcje albo pojedyncze statystyki / mechaniki mogą być „niewidoczne, niedostępne, w ogóle niedziałające”. | [W] | — |
| Sekcje w kodzie | Core, League-like, Dota-like, Smite-like, **Margonem-like**. | [W] | — |
| Sekcja Margonem-like | Szanse na dowolny efekt, wiele rodzajów uników, efekt „bardzo” (×2), krytyczne wszystkiego. | [Z: Margonem] + [W] (przeniesienie do MOBA) | Margonem (polskie MMORPG) |
| Wartości zasad z jednym priorytetem | Np. obrażenia krytyczne 175 %, krytyk umiejętności 150 %, limit uniku 90 %. | [W] + [AI] (liczby) | — |

#### 6.2.5 Presety trybów (32)

Nazwy są własne; zasady to odpowiedniki trybów z innych gier, odtworzone jako zestawy systemów. Pochodzenie całej grupy: **[Z: LoL]** (zasady) + **[W]** (nazwy, mapy, realizacja).

| Preset | Podobne do |
|---|---|
| Normal | mapa taka, jaka jest |
| Spirit Crossing, Seal Trio, Ascent, Dying Star (mapa Seal Ring) | LoL: Dominion, Ascension, Dark Star |
| Twin Altars (+ wersja stara), Hollow Altars (+ 2015, klasyczna), Six Winds of the Hollow | dawny tryb 3v3 z LoL (ołtarze, boss), Hexakill 3v3 |
| Frostbridge Brawl (+ wersja stara), Legend of the Pup King, Mirror Pond, Tidewreck Bridge (mapa Howling Gorge) | LoL: ARAM, Legend of the Poro King, Mirror Mode, Butcher's Bridge |
| Ember Pit, Ember Pit: eight teams / six trios | LoL: Arena (2v2v2v2, rundy, ulepszenia) |
| Rapid Spirit (+ all random, pierwsza wersja), Sloth Spirit | LoL: URF / ARURF; Sloth Spirit = odwrotność (wolniej) |
| One Soul | LoL: One for All |
| Avatar Scroll | LoL: Ultimate Spellbook |
| Six Winds | LoL: Hexakill |
| Spirit Rush | LoL: Nexus Blitz (losowe zdarzenia) |
| Voyage: Rescue | LoL: Odyssey (PvE) |
| Doom Constructs | LoL: Doom Bots |
| Smugglers' Brawlers | LoL: Black Market Brawlers |
| Duel Pit (+ 2v2) | LoL: Showdown |

**Presety map w stylu Smite (13)** — **[Z: Smite]**: Conquest (5 er: obecna, lata 9–12, sezony 5–6, sezon 4, sezony 1–2), Joust, Duel, Assault, Arena, Slash, dawny Siege, Clash, Domination.

#### 6.2.6 Wersje gry (folder `versions/`)

**Wersja** to migawka całej gry, którą wybiera gospodarz. Każda wersja ma identyfikator liczony z zawartości plików (hash); dołączając do serwera, gra sama przełącza się na wersję serwera albo ją pobiera.
Pochodzenie: **[W]** + **[Z: Europa Universalis 4]** (pomysł identyfikatora z plików).

| Wersja | Co to jest | Pochodzenie |
|---|---|---|
| `official-0.1` | wbudowana gra (nie jest folderem) | [W] |
| `balance-test` | małe zmiany balansu (np. Ember Monk mocniejszy, Fire Bolt słabszy) + zmiany tabel — test systemu wersji | [AI] |
| `lol-mod` | `mods = lol` + `allow.league = 1`: trzy przedmioty z moda z własną paczką ikon | [Z: LoL] |
| `patch-test` | test kluczy wersji, ustawień mapy i trzech łatek (mapa+tryb, systemy, jedna postać) | [AI] |
| `dota-6.88`, `dota-7.07`, `dota-7.23`, `dota-7.33` | sekcja Dota-like w stylu danej ery łatek (np. 6.88: „jedna jama na rzece, sklepy boczne, kurier drużynowy, stare runy”) | [Z: Dota 2] |
| `smite-season-4`, `smite-year-12` | sekcja Smite-like w stylu danej ery (np. sezon 4: stary złoty boss i ognisty gigant od 10:00) | [Z: Smite] |

---

### 6.3 Walka — podstawy

| Mechanika | Opis | Pochodzenie | Podobne do |
|---|---|---|---|
| Atak podstawowy (AA) prawym przyciskiem | Zasięg mierzony **od krawędzi do krawędzi**: od brzegu hitboxu atakującego do najbliższego brzegu celu. | [Z: LoL] + [W] (pomiar krawędź–krawędź) | LoL |
| Rodzaje umiejętności | Pociski, umiejętności bez pocisku, skillshoty, wskaż-i-kliknij, wielokrotne trafienia. | [Z: LoL] | LoL |
| Prawie zero umiejętności celowanych | Maksymalnie **1 umiejętność celowana na postać**; resztę trzeba wycelować. Sprawdza to parser plików postaci. | [W] | — |
| Blokowanie pocisków | Ściany, tarcze i ściany wiatru mogą zatrzymywać pociski. | [Z: LoL] | LoL |
| Czas rzucania, ruch podczas rzucania | Czas rzucania zależy od statystyk; część umiejętności unieruchamia rzucającego, część pozwala iść. Osobna statystyka **szybkości rzucania**. | [Z: LoL] + [W] (statystyka) | LoL |
| Rozmiary umiejętności jako statystyki | Szybkość, zasięg, szerokość, długość i promień umiejętności to statystyki: rosną z przedmiotami, buffami, rangami i poziomami. | [W] | — |
| Skalowanie | Każda umiejętność może skalować się z mocą żywiołu, rangą, atakiem, dodatkowym atakiem, poziomem, ładunkami, % obecnego / maks. / brakującego HP. | [Z: LoL] | LoL |
| Brak limitu poziomu i rangi | Krzywa XP: 280 + 100 × (n − 1) (do 18 jak w LoL); przychód 331 → 995 XP/min; opcjonalny miękki limit po 30 (domyślnie wyłączony). | [W] (brak limitu) + [AI] (krzywa) | LoL (krzywa do 18) |
| Wzór obrażeń | `obrażenia × 100 / (100 + obrona efektywna)`; *elemental lethality* = płaskie przebicie, *elemental penetration* = % przebicia; kolejność przebić dokładnie jak w LoL. | [Z: LoL] + [W] (nazwy żywiołowe) | LoL |
| Typy obrażeń | Fizyczne / żywiołowe (każdy żywioł ma swój kolor); liczone przed i po redukcji; **prawdziwe** (true) i **absolutne** (ignorują także redukcje obrażeń). | [Z: LoL] + [W] (obrażenia absolutne) | LoL |
| Brak trafień krytycznych | W grze podstawowej nie ma krytyków; duże trafienia mają tylko efektowniejsze liczby. Krytyki mają tylko postacie z `crits = 1` i sekcje innych gier. | [W] | (przeciwieństwo LoL i Dota 2) |
| **Sweet spoty** | Lepsza część umiejętności (środek / krawędź / czubek / pas), pokazana na podglądzie kolorem magenta; może mieć własne CC lub własny żar ognia. | [W] (jako system dla każdej umiejętności) | pojedyncze umiejętności w LoL |
| Premia obrony walczących wręcz | Postacie walczące wręcz mają +15 % obron efektywnych. | [W] | — |
| Żywiołowe ataki podstawowe | Szybkość = szybkość ataku + 10 % przyspieszenia żywiołowego; obrażenia = atak + 15 % mocy żywiołu. | [W] + [AI] (liczby) | — |
| Dwa rodzaje przyspieszenia | Przyspieszenie żywiołowe i nieżywiołowe (+ przyspieszenie zwykłych umiejętności i superumiejętności). | [W] | LoL (ability haste) |
| Tarcze | Dodatkowa część paska zdrowia, widoczna dla wszystkich, pokazuje rodzaj tarczy; obrażenia pochłonięte przez tarczę nie przerywają kanałów. | [Z: LoL] | LoL |
| Zaliczenie zabójstwa | Postać, która trafiła ofiarę w ostatnich 10 s, dostaje zabójstwo, nawet gdy dobije ją wieża lub stwór. | [Z: LoL] (świadomie nie jak w Dota 2) | LoL |
| Nagrody za zabójstwa | 300 złota, +100 za serię zabójstw (maks. 1000), −50 za serię śmierci (min. 100); asysty 50 %; XP za zabójstwo 140 + 30 × poziom (dzielone); nagrody za przerwanie serii. | [Z: LoL] + [AI] (liczby) | LoL |
| Kolizje dla wszystkich | Sojusznicy, wrogowie, stwory i potwory blokują się nawzajem; duchy, przedmioty „ghost” i Mist Form przechodzą. | [W] | Dota 2 (blokowanie ciałem) |
| Odrzut kombustii | Kombustia przerwana ogłuszeniem, podrzutem, uciszeniem lub przemieszczeniem wybucha na rzucającym i jego sojusznikach obok. | [W] (motyw: Avatar) | — |
| Lawa rani swoich | Lawa w każdej postaci rani także rzucającego i sojuszników. | [W] | — |
| Podsumowanie śmierci | Kto, czym (umiejętność / AA / przedmiot / pasywka / efekt), jaki typ obrażeń, czasy CC, wykresy, zadane obrażenia. | [Z: LoL] + [W] (wykresy, CC) | LoL |
| Ogłoszenia | Pierwsza krew, multikille do pentakilla, serie, przerwanie serii, ace, budowle, cele; baner + głos + kanał zdarzeń. | [Z: LoL] | LoL |
| Liczby i paski | Liczby obrażeń, czasy CC nad jednostkami, paski zdrowia ze znacznikami co 100 / 1000 HP. | [Z: LoL] | LoL |

---

### 6.4 Kontrola tłumu (CC) i statusy

**Jeden system statusów** obsługuje każde CC i każdy buff: ładunki, czas trwania, **nieustępliwość** (tenacity, limit 80 %). Podrzuty i bloodbending ignorują nieustępliwość. Pochodzenie: **[AI]** (system i limit) na prośbę autora.

| Mechanika | Opis | Pochodzenie | Podobne do |
|---|---|---|---|
| Klasyczne CC | Ogłuszenie, unieruchomienie, spowolnienie, podpalenie, podrzut; uciszenie należy do sekcji League-like. | [Z: LoL] | LoL |
| Nowe CC żywiołów | Chłodzenie, zamrażanie, obrażenia od mrozu, palenie; korzenie: **roślinne, lodowe, ziemne, metalowe**; odporność na spowolnienie liczona osobno dla lodu i dla innych spowolnień. | [W] | — |
| **Chi Block** | Blokuje bending wybranych żywiołów: umiejętności **i** ataki podstawowe tego żywiołu. Umiejętności niemagiczne działają dalej. | [W] (motyw: Avatar) | uciszenie z LoL (ale wybiórcze) |
| **Disarm** | Brak ataków bronią i umiejętności z bronią. | [W] | Dota 2 (rozbrojenie) |
| **Subdue** | Chi Block wszystkich żywiołów + Disarm jednocześnie. | [W] | — |
| Oślepienie (własna definicja) | Brak widzenia (zostają tylko inne zmysły) i brak umiejętności oraz ataków celowanych. | [W] | LoL (tam oślepienie tylko psuje AA) |
| Przemieszczenie jako CC | Odepchnięcie / przyciągnięcie liczy się jako CC: trwa „dystans / 1200 jednostek na sekundę”. | [W] + [AI] (liczba) | — |
| Strach, panika, prowokacja, urok, sen | Strach (ucieczka prawie prosto), panika (ucieczka zygzakiem), prowokacja, urok (sekcja League), sen poprzedzony sennością. | [Z: LoL] | LoL |
| **Przyszpilenie do ściany** | Woda, ziemia lub metal przybija cel do ściany; do tego chwyty wodną ręką. | [W] (motyw: Avatar) | — |
| Ponowne nałożenie | Ten sam efekt drugi raz: zostaje dłuższy, sumuje się albo zaczyna od nowa — ustawiane per umiejętność. | [AI] | — |
| Zasady przerywania kanałów | Każdy kanał ma własne reguły: które CC, obrażenia, przemieszczenie, czy przerywa go sojusznik czy wróg. | [W] | — |
| Bloodbending | Sterowanie wrogiem jak marionetką; działa **tylko przy pełni księżyca**, ignoruje nieustępliwość. | [W] (motyw: Avatar) | LoL (superumiejętność Malzahara — tylko kontrola) |

**Statusy w kodzie (`StatusKind`, 56 rodzajów)**, pogrupowane:

| Grupa | Statusy |
|---|---|
| Unieruchamiające | ogłuszenie, unieruchomienie, podrzut, zamrożenie, sen, senność, strach, panika, urok, prowokacja, hex, polimorfia, stasis, przywiązanie (leash), krwawa kontrola (bloodbound) |
| Blokady akcji | uciszenie, Chi Block (mute), Disarm, Subdue, break (wyłączone pasywki), oślepienie, krótkowzroczność (nearsight) |
| Żywiołowe | podpalenie, mokry (wet), chłodzenie, zamrażanie, obrażenia od mrozu, korzenie roślinne / lodowe / ziemne / metalowe, krwawienie |
| Ruch i położenie | spowolnienie, przyspieszenie, lot, pływanie, jazda na słupie wody, eteryczność |
| Obronne | tarcza, tarcza na czary, redukcja obrażeń, nietykalność, nieśmiertelność (undying), osłona (guard), odbicie (reflect), odporność na osłabienia |
| Osłabienia | ciężkie rany (grievous), brak regeneracji, łamanie tarcz, znacznik (mark), szał (frenzy) |
| Widzenie i zmysły | niewidzialność, ujawnienie, „niewyczuwalny” (unsensed) |
| Techniczne | kanał, okno przekierowania pioruna |

---

### 6.5 Interakcje żywiołów

To **rdzeń pomysłu autora** — żywioły reagują ze sobą i z otoczeniem. Pełna lista reguł jest w grze (**Menu → Interactions**) i w pliku [`../INTERACTIONS.md`](../INTERACTIONS.md), generowanym z tych samych tabel co kod.

| Interakcja | Co się dzieje | Pochodzenie |
|---|---|---|
| Stwory narodów | Stwory strony Ziemi usuwają przeszkody, stwory Ognia niosą ładunki wybuchowe; stwór nigdy nie jest zablokowany dłużej niż 3 s. | [W] |
| Ogień vs drzewa i krzaki | Ogień pali drzewa i krzaki etapami (najpierw liście, potem spalony pień, przez który da się przejść); woda może ugasić pożar; rośliny odrastają. | [W] |
| Ogień i woda vs lód | Ogień topi lód; magia wody też topi lód; ściana lodu = słabsza, szybciej topniejąca ściana. | [W] |
| Woda kontruje ogień | Jedna umiejętność wody blokuje jedną umiejętność ognia. | [W] |
| Co zatrzymuje co | Woda nie zatrzyma powietrza ani kamienia; ziemia zatrzymuje powietrze i ogień, a wodę częściowo (50 % przechodzi dalej jako błoto). | [W] + [AI] (50 %) |
| Atak z góry | Woda atakuje z góry; powietrze i ogień przechodzą nad ścianami ziemi, gdy rzucający stoi wyżej. | [W] |
| Bending drzew | Niektórzy magowie wody sterują drzewami (drewno). | [W] (motyw: Avatar) |
| Zmiana stanu wody | Zamiana wody w lód lub parę osłabia umiejętność o 20 % (zasięg, promień, obrażenia). | [W] |
| **Źródło wody** | Na lodzie zasób wody jest nieograniczony, na wodzie zbiera się szybko. Umiejętność ze **źródła** (rzeka, morze, lodowiec, kałuża, ściana lodu) nic nie kosztuje i ma +25 % zasięgu, +15 % obrażeń. Najpierw wybiera się źródło, potem cel. | [W] + [AI] (liczby) |
| Status **Mokry** | Od wody i pływania: piorun +25 % na mokrego i na żelazną zbroję; mokry nie może się zapalić; pierwsze trafienie ogniem −25 % i osusza cel. | [W] + [AI] (liczby) |
| **Para** | Woda na lawie lub ogniu tworzy chmurę pary: blokuje widzenie **obu drużyn** jak ściana, ale da się przez nią przejść. Heat Draw zamienia parę w kałuże; lód przez parę ją skrapla. | [W] |
| Dym, powietrze i ogień | Płonące drzewa dają dym; powietrze na ogniu = +25 % dla ognia; dwa ognie zderzone ze sobą: silniejszy wypycha słabszy. | [W] |
| **Błoto** | Wyschnięta woda na ziemi; źródło dla magów wody **i** ziemi; ogień zamienia je w zwykły grunt. | [W] |
| Piorun i woda | Piorun przechodzi łańcuchem przez połączoną płytką wodę. | [AI] |
| Metal przyciąga piorun | Metalowe ściany przyciągają pioruny. | [W] |
| **Przekierowanie pioruna** | Dobrze wymierzone okno odsyła nadlatujący piorun **w stronę kursora** (także piorun sojusznika). | [W] (motyw: Avatar) |
| **Umiejętności łączone** | Umiejętności sojuszników (albo własne umiejętności Avatara), które się spotkają, łączą się na 4 poziomach: minimalny (tylko efekt), słaby +5 %, średni +10 %, silny +20 % obrażeń na umiejętność. Postać może mieć własny, unikalny wynik połączenia. | [W] (pomysł i poziomy) + [AI] (tabela par) |
| **Bending grupowy** | Kilku magów zasila jedną rzecz: np. tornado rośnie o +25 % rozmiaru i +20 % obrażeń za każde zasilenie. | [W] + [AI] (liczby) |
| Zderzenie z wrogiem | Siła = obrażenia × przewaga żywiołu (woda 150 % vs ogień, ziemia 200 % vs ogień i powietrze); silniejsza umiejętność leci dalej z siłą (1 − słabsza / silniejsza). | [W] + [AI] (wzór) |
| Umiejętności vs ściany | Tabela: który żywioł topi lód / jest zatrzymywany przez kamień / metal; % obrażeń zadawanych ścianom przez każdy żywioł. | [W] |
| Piaskowy i śnieżny bending | Mag powietrza może sterować piaskiem (słabiej niż mag ziemi, krótsze CD); śnieg daje słabsze oślepienie. | [W] (motyw: Avatar) |
| Przedmioty przeciw żywiołom | Przedmiot obronny: −25 % obrażeń od jednego żywiołu (limit 60 %). | [W] + [AI] (liczby) |

**Pary żywiołów w umiejętnościach łączonych** — **[AI]** (tabela), na pomysł **[W]**:

| Połączenie | Wynik |
|---|---|
| Piorun + Woda | Burza z piorunami (Thunderstorm) |
| Lód + Powietrze | Zamieć (Blizzard) |
| Ogień + Powietrze | Burza ognia (Firestorm) |
| Ogień + Ziemia | Lawa |
| Woda + Ziemia | Błoto |
| Woda + Powietrze | Lodowe odłamki |
| Powietrze + Ziemia | Burza piaskowa |
| Ogień + Woda | Para |
| Ten sam żywioł | Bending grupowy |

---

### 6.6 Teren: wysokość, powierzchnie, ściany, woda

Teren jest **warstwą walki**, a nie tylko tłem — to najmocniejszy blok własnych pomysłów autora.

| Mechanika | Opis | Pochodzenie | Podobne do |
|---|---|---|---|
| Siatka mapy | Mapa 16 384 jednostek = 512 × 512 pól po 32 jednostki; **każde pole ma 32 bity** (powierzchnia, wysokość, mgły, przechodniość, ściany, drzewa, mgła sejsmiczna i cieplna). | [W] (układ bitów) + [AI] (kompresja) | — |
| Powierzchnie | Ląd, suchy ląd, lodowiec, płytka woda, piasek, kamień, drewno (mosty), głęboka woda, magma, metal, platyna, kamienna droga, leśna ścieżka, błoto. Każda wpływa na bending (np. ziemia tylko na podłożu ziemnym, nie na lodowcu ani drewnie). | [W] | — |
| **Wysokość** | Poziomy od −2 do 6; różnica 1 poziomu = da się wejść, 2 poziomy = klif. Umiejętności podnoszą teren tymczasowo, poziomy sumują się, każdy ma własny licznik czasu; istnieją też wgłębienia (−1 / −2). | [W] | — |
| Wytrzymałość ścian | Ściany mapy = 6 × siła typowej umiejętności; naturalne skały silniejsze od wyczarowanych, ale da się je zniszczyć; gruz odrasta po 3 minutach. | [W] + [AI] (3 min) | — |
| **Ściany graczy** | Segmenty po **100 jednostek długości**, grubość 33 / 66 / 99, wysokość 1 lub 2 poziomy; HP 300 (lód 100, metal 600); 3 stany pęknięć; obracalne; neutralne (własna drużyna też je niszczy); inni magowie mogą je dzielić, przesuwać, niszczyć lub użyć jako źródła. Jednostka stojąca na rosnącym segmencie zostaje podniesiona (poziom 2 = uwięziona). | [W] | — |
| Kamienie | Ciężkie kamienie: najpierw podnieść, potem rzucić; dwóch magów ziemi może pchać jeden kamień; kamień zawsze widocznie unosi się przed rzutem; rzucone kamienie zderzają się i zostawiają mały kamień. | [W] | LoL (umiejętności z podnoszeniem skał) |
| Pod ziemią | Mag ziemi chowa się na chwilę pod ziemię (z ruchem); zapadlisko (wgłębienie); skręcanie gruntu (przemieszczenie). | [W] | — |
| Wysokość wody i lodu | Wysokość z wody tylko na głębokiej wodzie, z lodu na lodowcu i głębokiej wodzie; jazda na słupie wody pozwala swobodnie rzucać; Ice Path zamraża wodę, by po niej iść. | [W] (motyw: Avatar) | — |
| **Głęboka woda** | Bez umiejętności wody postać **pływa**: wolno, bez czarów, bez ataków podstawowych; pływający mocniej odczuwa zamrażanie; zamrożona woda staje się przechodnia. | [W] | — |
| Latanie | Lot ogniowy (Jet Propulsion), uniesienie powietrzem, rzadki swobodny lot; jednostek w powietrzu nie trafią umiejętności wręcz ani naziemne. | [W] (motyw: Avatar) | — |
| Wysokość hitboxu | Umiejętności sięgają 40 jednostek w górę (wręcz / naziemne) albo 160; niektóre trafiają latające lub są celowane wyżej. | [W] + [AI] (liczby) | — |
| Lód | Śliska powierzchnia, ślizganie się po lodzie. | [W] + [AI] | — |
| Zmiany terenu | Drzewa odrastają (1 dzień gry), ściany padają, lawa stygnie — zmiana widoczna u wszystkich naraz; nowy teren wypycha uwięzione jednostki. | [W] | — |
| Lawa | Lawa na ziemi topi ściany (lód najszybciej), 12 % stygnie w skały; magma świeci. | [W] + [AI] (liczby) | — |
| Miejsca specjalne | Bagna (błoto + mętna woda), wulkany (erupcje, strumienie lawy), **miejsca burzowe** (naturalne pioruny w losowych punktach); deszcz w burzy jest źródłem wody. | [W] | — |
| Systemy wysokości map | Elemental (domyślny) / League-like / Dota-like / Smite-like, wybierane per mapa. | [W] (domyślny) + [Z: LoL / Dota 2 / Smite] | LoL, Dota 2, Smite |

Szczegóły techniczne: [`../elevation-systems.md`](../elevation-systems.md), [`../map-layout.md`](../map-layout.md).

---

### 6.7 Czas i niebo

Mecz ma **własny zegar nieba**: dzień, noc, fazy księżyca i zdarzenia kosmiczne zmieniają siłę magów w trakcie meczu. Według naszej wiedzy żadna z gier LoL, Dota 2 ani Smite nie ma takiego systemu. Pochodzenie całej grupy: **[W] (motyw: Avatar)**; część liczb dopisało **[AI]** (zaznaczone niżej).

> Liczby poniżej to **wartości z kodu** (`src/core/world_clock.hpp`, `src/core/sky_effects.hpp`). Starszy opis w [`../time-and-sky.md`](../time-and-sky.md) ma częściowo nieaktualne wartości — obowiązuje kod.

**Zasada zegara:** 1 minuta prawdziwa = 12 godzin gry, czyli **pełna doba = 2 minuty**. Mecz zaczyna się o **18:00 czasu gry** (początek nocy). Dzień trwa od 06:00 do 18:00; pełne światło 08:30–15:30.

#### Oś czasu meczu

| Czas meczu | Zdarzenie | Efekt |
|---|---|---|
| 0:00 | start, 18:00 czasu gry | zaczyna się noc |
| 0:30 / 1:30 | północ / południe | rytm doby powtarza się co 2 minuty |
| **25:00** | **nów księżyca** (dokładnie) | najsłabsze widzenie nocą |
| **25:00–26:00** | **zaćmienie Słońca** (najciemniej 25:30, w południe) | moc ognia spada liniowo 100 % → 0 % → 100 %; **cały firebending wyciszony na 6 s** w środku (25:27–25:33) |
| **29:00–33:00** | **kometa** (4 minuty) | ogień = **2 × premia pełni**: +100 % mocy, +50 % rozmiarów, szybkości i zasięgu AA ognia, czasy odnowienia × 0,80, XP +50 %, **nieograniczone paliwo**; światło czerwienieje |
| **55:00–57:00** | **pełnia księżyca** | woda: +25 % rozmiarów, zasięgów i szybkości, czasy odnowienia × 0,90, XP +25 %; **bloodbending tylko teraz** |
| **60:00–66:00** | **koniunkcja planet** | każda magiczna umiejętność każdego maga: +25 % mocy, szerokości, promienia, szybkości, czasu trwania i czasu obrażeń rozłożonych w czasie; nie-magowie budzą postawę magiczną |
| 85:00 | kolejny nów | zaćmienie powtarza się przy każdym nowiu |

#### Stałe modyfikatory nieba

| Mechanika | Opis | Pochodzenie |
|---|---|---|
| Doba | Płynna krzywa światła: świt od 02:30, pełne światło 08:30–15:30, zmierzch do 21:30. | [W] + [AI] (krzywa) |
| Księżyc | Cykl 30 dni gry = 60 minut prawdziwych; faza księżyca ustala widzenie nocą (5 % przy nowiu … 85 % przy pełni). | [W] |
| Woda i księżyc | Moc wody **+0,5 % za każdy 1 % fazy księżyca** (od 0 do +50 %). | [W] |
| Wysokość słońca | Regeneracja paliwa ognia: +0 % o wschodzie → +30 % w południe → 0 o zachodzie. | [AI] (liczby) na pomysł [W] |
| Ogień za dnia | Ogień ma +5 % mocy w dzień. | [AI] |
| Niebo działa na żywioł umiejętności | Wodne umiejętności Avatara czują księżyc, ogniste — kometę. Modyfikator jest pokazany przy postaci (Alt rozwija szczegóły). | [W] |
| Niebo w 3D | Słońce, faza księżyca, gwiazdy, zaćmienie, pięć planet, kometa. | [W] + [AI] (realizacja) |

Narzędzie `./build/sky_timeline` drukuje pełną tabelę zdarzeń.

---

### 6.8 Światło, widzenie, zmysły, niewidzialność

| Mechanika | Opis | Pochodzenie | Podobne do |
|---|---|---|---|
| Widzenie zależne od terenu | Mgła wojny każdej drużyny liczona na siatce; drzewa, ściany i wyższy teren zasłaniają. | [Z: Dota 2] | Dota 2 |
| **Widzenie z oczu** | Pełny zasięg tylko w stożku 210° przed postacią; z tyłu tylko 160 jednostek („czucie ciała”); punkt widzenia = głowa. | [W] | — |
| **Widzenie światła** | Druga warstwa widzenia: oświetlone miejsca widać z daleka nawet nocą. Światło dają umiejętności ognia, żar, ogień w dłoni, latarnie, kosze ogniowe na wieżach, płonące drzewa, magma — i pomaga **obu drużynom**. | [W] | — |
| Krzaki | Postać jest ukryta tylko, gdy **cały hitbox** jest w krzaku; aby widzieć do środka, oczy muszą być w środku; jednostki w krzakach rysowane z 75 % widoczności. | [W] (surowsza zasada) | LoL (krzaki) |
| **Słuch** | Poruszające się jednostki poza widzeniem, ale w zasięgu słuchu, widać jako fale dźwięku (kroki szare, walka jasna); stojącej jednostki nie słychać; zasięg = 50 % widzenia dziennego; niektórzy zabójcy są cichsi. | [W] | — |
| **Seismic Sense** (ziemia) | Fale przy poruszających się wrogach na ziemi, dzielone z drużyną; nie wyczuwa latających; cudzy earthbending widać jako fale „teren się zmienił”; nie działa w powietrzu. | [W] | LoL (zmysł drgań jednej postaci) |
| **Heat Sense** (ogień) | Źródła ciepła jako fale; zamrożone jednostki nie mają ciepła, więc są niewidoczne dla tego zmysłu. | [W] | — |
| **Wind Sense** (powietrze) | Umiejętności poza widzeniem widać tylko jako poruszające się fale, bez informacji, czym są. | [W] | — |
| Cele wyczute | Niektóre umiejętności mogą celować we wroga wyczutego zmysłem (nie widzianego). | [W] | — |
| **Sokoły** | Sokół-posłaniec leci w miejsce, wraca, a drużyna odtwarza, co tam się działo, jako szare „duchy”. | [W] (motyw: Avatar) | — |
| Chmury | Para, dym, piasek i śnieg zasłaniają widok obu drużynom. | [W] | — |
| Zasięgi widzenia | Ustawiane per jednostka; wieże widzą znacznie dalej. | [W] | LoL, Dota 2 |
| Widzenie w sekcji League | Totemy (żółty, niebieski, czerwony), totemy kontrolne, stare totemy wg ery, niewidzialność, kamuflaż, ukryte pułapki, prawdziwe widzenie, krótki błysk (0,6 s) ukrytej jednostki po trafieniu, wynik widzenia. | [Z: LoL] | LoL |
| Widzenie w sekcji Dota | Niewidzialność + prawdziwe widzenie (wieże 700, Sentry Lantern 900) — funkcja przełączalna. | [Z: Dota 2] | Dota 2 |

---

### 6.9 Zasoby

| Zasób | Kto | Jak działa | Pochodzenie | Podobne do |
|---|---|---|---|---|
| **Woda** | magowie wody | Odnawia się zależnie od otoczenia: × (1 + 0,25 za każde pole wody w pobliżu), pełna na lodowcu; niesiona woda jest mała (ściany lodu potrzebują źródła); Avatar niesie 150 wody. | [W] + [AI] (liczby) | mana (ale zależna od otoczenia) |
| **Paliwo** | magowie ognia | Spokojny płomień; brakujące paliwo płaci się zdrowiem × 2; regeneracja zależy od słońca; w czasie komety nieograniczone. | [W] | — |
| **Gniew ognia** | magowie ognia | Osobny pasek: +10 % zadanych i +5 % otrzymanych obrażeń, spada poza walką; umiejętność opłacona gniewem jest o 20 % silniejsza. | [W] + [AI] (liczby) | LoL (paski gniewu) |
| brak | magowie ziemi | Brak kosztu; w zamian wolne rzucanie i długie czasy odnowienia. | [W] | — |
| brak | magowie powietrza | Brak kosztu, krótkie czasy odnowienia, szybkie umiejętności. | [W] | — |
| **Amunicja / Energia** | nie-magowie | Zasób broni i techniki. | [W] | LoL (energia) |
| **Mana** | tylko sekcja Dota-like | Klasyczna mana. | [Z: Dota 2] | Dota 2 |
| Własny pasek postaci | dowolna postać | Definiowany w kreatorze postaci (np. żar, furia): przyrost za rzut / AA / trafienie / zabójstwo, zanik, efekt przy pełnym pasku. | [W] + [AI] | LoL (paski unikalne dla postaci) |
| Ładunki umiejętności | dowolna umiejętność | Umiejętność z kilkoma ładunkami; adaptacyjna statystyka zasobu. | [Z: LoL] | LoL (ładunki) |

---

### 6.10 Przedmioty i sklep

| Mechanika | Opis | Pochodzenie | Podobne do |
|---|---|---|---|
| Przedmioty dla magów i nie-magów | Ok. **1000 wpisów przedmiotów** w kodzie: zestaw podstawowy + zestawy League-like, Dota-like i Smite-like (własne wersje z własnymi nazwami). Magowie mogą budować oba rodzaje. | [W] | — |
| **Spiritual Water Flask** | 60 s silnego leczenia + „nieśmiertelność”: zamiast śmierci 3 s powalenia, potem 5 × 5 % maks. HP; CD 6 min. | [W] (motyw: Avatar) | — |
| Ścieżki budowy | Większe przedmioty z mniejszych + koszt receptury; poziomy łącznie z mitycznymi (jeden na postać); przedmioty startowe, wczesne, środkowe, późne, mikstury. | [Z: LoL] | LoL |
| Przedmioty zmieniające rozmiar umiejętności | Np. Tidecaller's Reach, Ember Lens, Monk's Beads, Wide Stance Bracers, Lotus Tile — zwiększają zasięg, szerokość, szybkość rzucania. | [W] | — |
| Ekwipunek | 11 miejsc: skrzynka 3 × 3 + miejsce na buty + miejsce specjalne (totemy / przedmiot roli). | [W] | — |
| **Sklep** | Klikalny budynek w bazie z zasięgiem 1100 jednostek; kupowanie w zasięgu albo po śmierci; kategorie jak w LoL, sortowanie po statystykach i **opłacalności złota**, opisy liczące efekty, cofnięcie sprzedaży, polecane, ruchome okno; przeglądarka przedmiotów i własne buildy w menu; **automatyczne kupowanie** z zapisanego buildu (domyślnie wyłączone). | [Z: LoL] + [W] (opłacalność, automat) | LoL |
| Limity przedmiotów | Kup wiele razy / raz / jeden z kategorii; zestawy (N różnych przedmiotów z grupy daje premię). | [Z: LoL] | LoL, Smite |
| Przedmioty przeciw żywiołom | Wet Wraps (vs ogień), Clay Plate (vs woda), Windbreaker (vs powietrze), Rootweave (vs ziemia). | [W] + [AI] (nazwy) | — |
| Przedmioty Dota-like | Sekretny sklep, sklepy boczne, kurier (z ciałem), przedmioty neutralne, upuszczanie przedmiotów, ulepszenia berłem, plecak. | [Z: Dota 2] | Dota 2 |
| Przedmioty Smite-like | Relikwie, przedmioty jednorazowe, stawiane totemy, ładunki i ewolucja przedmiotów. | [Z: Smite] | Smite |
| Brak kradzieży życia | W grze podstawowej nie ma kradzieży życia, omnivampu ani redukcji leczenia (istnieją tylko w sekcjach League i Dota) — leczy tylko magia wody. To ma dać „zupełnie inny rodzaj rozgrywki niż w większości gier MOBA”. | [W] | — |

---

### 6.11 Dżungla, cele, stwory, wieże, fontanny

| Mechanika | Opis | Pochodzenie | Podobne do |
|---|---|---|---|
| Potwory = duchy i magiczne zwierzęta | Obozy pasywne (Wandering Spirit, Spirit Wolf …), **obozy agresywne**, które atakują przechodniów (Cursed Spirit, Angry Beast, Bandits), mroczne duchy przy portalach. | [W] (obozy agresywne) | LoL, Dota 2 (obozy) |
| Smycz i cierpliwość | Smycz 1100 (boss 1400); potwór rezygnuje tylko, gdy nikt go nie trafi przez 2,5 s; regeneracja po walce. | [Z: LoL] | LoL |
| Balans potworów | Jedna tabela: wzrost statystyk z każdym odrodzeniem, XP, złoto, czas odrodzenia; XP z dżungli dzielone między atakujących z ostatnich 3 s (zabójca liczy się jako N). | [W] (wzór podziału) | — |
| Obozy wzmocnień | Platypus Bear → wzmocnienie **Ember** (AA podpalają i spowalniają); Knowledge Seeker → wzmocnienie **Wisdom** (regeneracja, CD). | [Z: LoL] + [W] (motyw: Avatar) | LoL (czerwony / niebieski buff) |
| Potwory epickie | **Lion Turtle** (drużyna +4 % mocy za każdy ładunek, na stałe), **Sun Dragons** (250 złota dla każdej postaci drużyny), **Face Stealer** (duch-boss, kradnie umiejętność zabójcy); epickie wyspy na morzu. | [W] (motyw: Avatar) + [AI] (Face Stealer) | LoL (smoki, kumulowanie premii) |
| Cele sekcji League-like | Smoki żywiołów, Great Gloom (jak Baron), Gloom Grubs, Spirit Herald, Hungering Spirit, krab rzeczny; informacje w Tab, liczniki. | [Z: LoL] | LoL |
| Cele sekcji Smite-like | Odpowiedniki złotego bossa i ognistego giganta, Ox-Spirit King, feniksy, tytan, garnki ze złotem. | [Z: Smite] | Smite |
| Cele sekcji Dota-like | Ancient Colossus (jak Roshan, jamy dzień / noc), tormentory, obserwatorzy, posterunki, sadzawki lotosu, runy, kapliczki. | [Z: Dota 2] | Dota 2 |
| Stwory (miniony) | Fale co 30 s od 1:05: 3 wręcz, 3 dystansowe, oblężnicze co 3. fala (Ogień: wybuchowe, Ziemia: kopiące); priorytety celów jak w LoL z 2016 r., mniej agresywne wobec postaci (60 % obrażeń); nie wchodzą do wody, omijają budowle. | [Z: LoL] + [W] (stwory narodów) | LoL |
| Budowle | 3 aleje; na każdej wieże 1–3 + inhibitor; 2 wieże bazowe; **Nation Shrine** = nexus (zniszcz, by wygrać); budowli nie da się „zbendować”; zniszczona budowla zapada się w gruz. | [Z: LoL] + [AI] (nazwa) | LoL |
| Wieże | Skupiają się na postaciach atakujących postacie; obrażenia zależne od kategorii celu; kosze ogniowe dają światło nocą. | [Z: LoL] + [W] (światło) | LoL |
| Bieguny i portale duchów | Bieguny (lodowce) na górnej i dolnej alei; portale duchów w skrajnych rogach mapy jako słupy światła, kanał 6 s, widoczne miejsce przybycia. | [W] (motyw: Avatar) | — |
| **Duch-strażnik fontanny** | Wróg wchodzący na fontannę budzi ducha drużyny w 1 s (rośnie z 15 % rozmiaru); goni wroga, 1,33 ataku/s: 10 % maks. HP obrażeń prawdziwych + 50 % maks. HP żywiołowych, żywioły po kolei Ogień → Powietrze → Woda → Ziemia. Sojusznicy widzą go jako Raavę, wrogowie jako Vaatu. | [W] (motyw: Avatar) | LoL, Dota 2 (laser / ochrona fontanny — ten sam cel) |
| Fontanny wody w bazach | Magowie wody nie są osłabieni w bazie. | [W] | — |

---

### 6.12 Rozwój postaci i zestawy (talenty, runy, mastery, shardy, keystone)

| Mechanika | Opis | Pochodzenie | Podobne do |
|---|---|---|---|
| Klawisze umiejętności | **P** pasywka + **Q W E R T Y** + dwie umiejętności specjalne (sloty F/G, klawisze **G H**); każda umiejętność może mieć własną pasywkę. | [W] | — |
| **Q wybierane w wyborze postaci** | 3 opcje Q na żywioł (27 opcji w kodzie), z puli żywiołu, a nie postaci. | [W] | — |
| Superumiejętność | Domyślnie Y: nauka na 6, ranga na 12, 18 i co 6 poziomów; inne umiejętności maks. ranga 2 przed 6, 3 przed 12 …; 0, 1 lub 2 superumiejętności na postać. | [Z: LoL] (rytm) + [W] (zasady) | LoL |
| **Umiejętności specjalne (G / H)** | Wybierane per żywioł w wyborze postaci (65 umiejętności), np. ziemia: Seismic Sense, zbroja kamienna / żelazna, piasek, magma / metal, zakopanie się; powietrze: Updraft, Wind Sense, Chi Blocking, Gale Wall; woda: leczenie, **Bloodbending**, samozamrożenie, Water Spout, Ice Path; ogień: Fire in Hand, Heat Draw, Sky Lantern, Heat Sense, bending piorunów, przekierowanie piorunów; nie-magowie: hak, latarnia, bomba dymna, postawy. | [W] (motyw: Avatar) | — |
| Czary przywoływacza (sekcja League) | Wind Step (Flash), Kindle (Ignite), Spring Water (Heal), Chi Drain (Exhaust), Stone Skin (Barrier), Purifying Mist (Cleanse), Phantom Stride (Ghost), Spirit Gate (Teleport), Spirit Strike (Smite). | [Z: LoL] | LoL |
| **Keystone** | 5 kamieni węgielnych: Elemental Surge, Stoneheart, Tailwind, Fuel the Fire, Chi Rush. | [Z: LoL] (współczesne runy) | LoL |
| Drzewa specjalizacji | Ferocity, Resolve, Insight, Harmony. | [Z: LoL] | LoL |
| Shardy | Rzędy: ofensywa / obrona / użyteczność. | [Z: LoL] | LoL |
| Klasyczne runy | Znaki, pieczęcie, glify + kwintesencje. | [Z: LoL] (stare runy) | LoL (dawny system) |
| Mastery 30 / 30 / 30 | Offence, Defence, Utility; 42 mastery. | [Z: LoL] (stare mastery) | LoL (dawny system) |
| **Aspekty** | Każda postać ma 6 aspektów, gracz wybiera 2; każdy zmienia jedną z umiejętności P W E R T Y (do 3 wariantów na umiejętność; grupy się wykluczają; superumiejętności rzadko). | [W] | Smite 2 (ta sama nazwa „aspects”, inne zasady) |
| Pełne setupy | Zapisany zestaw: runy + drzewa + keystone + Q/G/H + build + kolejność poziomów; ładowany jednym kliknięciem per postać; **automatyczne levelowanie** (domyślnie wyłączone). | [Z: LoL] + [W] (pełny zakres) | LoL (strony run) |
| Talenty (sekcja Dota) | Poziomy 10 / 15 / 20 / 25: wybór jednej z dwóch premii (funkcja przełączalna). | [Z: Dota 2] | Dota 2 |
| Zadania ról, pozycje (sekcja League) | | [Z: LoL] | LoL |

---

### 6.13 Wybór postaci, lobby, ładowanie, pauza, po meczu, powtórki

| Mechanika | Opis | Pochodzenie | Podobne do |
|---|---|---|---|
| Wybór postaci | Ikony, sortowanie i filtry (klasa, żywioł, nie-magowie, Avatary, wbudowane / własne), wyszukiwanie, ulubione (prawy klik); animowane modele 3D na scenie (moja postać w środku, sojusznicy po bokach); wybór Q, G/H, skórki, towarzysza, zestawu; czat. | [Z: LoL] | LoL |
| Lobby | Właściciel wybiera mapę, systemy, tryb, wersję, paczki; przekazanie właściciela, zaproszenia; czat lobby; kolejka (mapa + tryb, losowe drużyny), **akceptacja meczu**. | [Z: LoL] | LoL |
| Ekran ładowania | Jeden ekran z dużymi grafikami i zestawami graczy (aspekty z opisem po najechaniu); modele ładują się w tle; min. 6 s, maks. 3 min — inaczej mecz jest rozwiązywany. | [Z: LoL] + [W] (limity, zestawy) | LoL |
| Pauza | Głosowanie jak w Dota: `/pause`, `/unpause` na czacie, limit per gracz, czas pauzy drużyny. | [Z: Dota 2] | Dota 2 |
| Po meczu | Statystyki, wpływ keystone, wykresy (złoto, XP, przewaga, obrażenia zadane / otrzymane, leczenie, najwyższe trafienie, CS …), wykresy drużyn, czat. | [Z: LoL] + [W] (wpływ keystone) | LoL |
| Historia meczów | Zamiast listy powtórek: uruchomienie powtórki i szczegóły jak na ekranie po meczu; także mecze z serwerów. | [W] | LoL |
| Powtórki i obserwowanie | Wszędzie, z **reżyserem** (kamera, oś czasu, sekwencje, wideo). | [Z: LoL] (League Director) | LoL |
| Rankingi | Elo MMR + LP + rangi per serwer; można wyłączyć. | [Z: LoL] | LoL |

---

### 6.14 Sterowanie, kamera, HUD, czaty, emotki, głos, śledzenie twarzy i dłoni

| Mechanika | Opis | Pochodzenie | Podobne do |
|---|---|---|---|
| Klawisze | Prawy klik ruch / atak; Q W E R T Y umiejętności, G H specjalne; Ctrl+klawisz = awans umiejętności; Alt+klawisz = rzut na siebie; A / D atak w ruchu; S stop; **Z anuluje rzut lub kanał**; Spacja kamera na mnie; Ctrl+Spacja zmiana postawy; B powrót; V portal duchów; I sklep; 1–8 przedmioty; Tab tabela wyników; Ctrl+1…6 emotki; **Ctrl+prawy klik = punkty trasy**; **strzałki poruszają postacią**; wszystko zmienialne. | [Z: LoL] + [W] (Z, punkty trasy, strzałki) | LoL |
| Szybkie rzucanie, kolejka, rzut poza zasięgiem | Per umiejętność + „szybkie rzucanie wszystkiego” (N); kolejkowanie następnej umiejętności; rzut na maks. zasięgu albo podejście. | [Z: LoL] | LoL |
| **Rysowanie i sterowanie umiejętnościami** | Przytrzymaj klawisz i narysuj ścianę albo steruj pociskiem myszą. | [W] | — |
| **Kombinacje klawiszy** | Dwie lub więcej umiejętności wciśniętych razem (kolejność może mieć znaczenie) dają rzut połączony. | [W] | — |
| Kamery | Klasyczna pochylona, z góry (debug), mapa obracająca się, za postacią, pierwsza osoba; każda drużyna widzi swoją bazę w lewym dolnym rogu. | [Z: LoL] + [Z: Smite] (za postacią) | LoL, Smite |
| **Rzucanie tam, gdzie patrzą oczy** | Domyślnie w pierwszej osobie (ze śledzeniem twarzy). | [W] | — |
| HUD | Paski ze znacznikami, ikony buffów z czasem, modyfikatory pod paskami (niebo pierwsze), opisy z wzorami po Alt, portrety z HP i stanem superumiejętności, minimapa, zegar, CS, ping / FPS, widok dewelopera (tylko trening). | [Z: LoL] + [W] (modyfikatory nieba, Alt) | LoL |
| Czaty | Wybór postaci, lobby, serwer, drużyna, wszyscy (`/all`), szepty (`/w`), znajomi (`/friend`). | [Z: LoL] + [Z: Minecraft] (czat serwera) | LoL, Minecraft |
| Pingi | Pingi jak w LoL + **ping „przynęta”** (usunięty z LoL), koło pingów, dźwięki. | [Z: LoL] | LoL |
| Emotki | Ctrl+1…6: śmiech, prowokacja, taniec, żart, machanie, doping; koło emotek; **własne emotki** (obrazek + dźwięk). | [Z: LoL] + [W] (własne emotki) | LoL; Minecraft (własne pliki) |
| Czat głosowy | Tryby: radio drużynowe (krótkofalówka), **zbliżeniowy** (głośniej z bliska, obie drużyny), wspólny kanał; mikrofon wył. / push-to-talk (K) / zawsze / „gdy kamera widzi, że mówię”; wyciszanie i głośność per gracz. | [W] + [Z: Valorant] (głośność per gracz) | mod Discorda do LoL (czat zbliżeniowy), Valorant |
| **Sterowanie twarzą** | Głowa w górę / dół / bok = strzałki, otwarte usta = stop, oczy zamknięte 3 s = reset; podgląd wykrytej twarzy; domyślnie wyłączone. | [W] | — |
| **Sterowanie dłońmi** | Palce lewej dłoni = Q W E R T, prawej = A D F G B; płaskie dłonie = awans / przedmioty; gesty (szczypnięcie, pięść, dłoń, wskazanie, kciuki, przesunięcia); **eksperymentalny tryb ruchów bendingu**. | [W] | — |
| **Sterowanie dźwiękami głosu** | Głoski a e o u i y = Q…Y, z = A, s = D, ż/j = F, m = G; własna kalibracja; domyślnie wyłączone. | [W] | — |
| Sterowanie myszą Smite | Lewy klik = atak w miejsce celowania (opcja sekcji Smite). | [Z: Smite] | Smite |
| Zachowanie okna | Mysz zamknięta w oknie, prawdziwy pełny ekran. | [W] | — |

> Podgląd twarzy (pokazanie, co kamera wykrywa) zaproponował asystent AI — **[AI]**; autor ocenił go bardzo wysoko.

---

### 6.15 Boty, trening, samouczek

| Mechanika | Opis | Pochodzenie | Podobne do |
|---|---|---|---|
| Boty | Wypełniają 5 v 5 w treningu; mają te same komendy co gracze; losowe postacie; kupują, awansują, używają czarów, grają bloki trybów. Stwory, potwory i budowle też mogą rzucać umiejętności jak boty. | [AI] (boty treningowe) + [W] | LoL, Dota 2 |
| Narzędzie treningowe | Ctrl+Shift+N bez czasów odnowienia, G +1000 złota, L awans; `-` / `+` zmienia rozmiar ostatniej umiejętności, z Ctrl — hitbox, na żywo, z zapisem do pliku postaci; każdy serwer może być treningowy. | [W] | LoL (practice tool) |
| Oglądanie botów | W menu: obserwowanie meczu botów. | [W] | — |
| Boty z poziomami trudności | **Planowane, jeszcze nie w kodzie** (po wszystkim innym). | [W] | LoL |
| Samouczek | Własna mapa i misje — **planowany, jeszcze nie w kodzie** (po botach). | [W] | LoL, Dota 2 |

---

### 6.16 Powrót do bazy i towarzysze

| Mechanika | Opis | Pochodzenie | Podobne do |
|---|---|---|---|
| **Towarzysz podróży** (domyślny powrót) | Wybierasz zwierzę (Sky Bison, Polar Bear-Dog, Monkey-Cat, Shirshu, Badgermole, Dragon, Rhino-Lizard, Running Lizard, Deer-Cat); biegnie z bazy z prędkością 1500 j/s i zabiera cię do domu; po drodze można cię trafić; CD 3 min; po śmierci zabiera twoje ciało (krótszy czas odrodzenia). | [W] (motyw: Avatar) | — |
| Klasyczny powrót (kanał) | Zostaje jako ustawienie mapy. | [Z: LoL] | LoL |

---

### 6.17 Paczki zasobów, skórki, języki

| Mechanika | Opis | Pochodzenie | Podobne do |
|---|---|---|---|
| **Paczki zasobów** | Uporządkowana lista: pierwszy plik, który ma dana paczka, wygrywa (moje paczki → paczki lobby → paczka wersji → paczka mapy → domyślna). Wymienić można **każdą** grafikę, animację, dźwięk, model, ekran, a nawet menu; paczka może nieść zasady (`data/`), a nawet **całe postacie**; manifesty z hashami. | [W] (zakres „wszystko”) + [Z: Minecraft] (kolejność paczek) | Minecraft |
| Skórki jak w Minecrafcie | Klient wysyła swoją skórkę, inni ją widzą, jeśli serwer pozwala; opcje „wymuś własne skórki” / „tylko tekstury serwera”. | [Z: Minecraft] | Minecraft |
| Języki | Domyślnie angielski; **polski** w zestawie (`lang/pl.txt`, ok. 9100 linii); tylko tekst albo tekst + głos. | [W] | — |
| Treści z serwera | Własne wersje, postacie, mapy i emotki serwer wysyła dołączającym graczom. | [W] | Minecraft (serwery z modami) |

---

### 6.18 Podsumowanie: elementy unikalne vs wzorowane

**Najważniejsze elementy własne [W]** (często w połączeniu z motywem z serialu *Avatar*) oraz **najważniejsze elementy wzorowane [Z]**:

| Własne pomysły autora [W] | Wzorowane na innych grach [Z] |
|---|---|
| Gra MOBA o bendingu: 4 style + nie-magowie, pod-żywioły, Avatar / Mroczny Avatar | Podstawa gatunku: 5 v 5, 3 aleje, wieże, nexus, stwory, dżungla [Z: LoL] |
| Zasoby zależne od żywiołu (woda z otoczenia, paliwo + gniew, brak kosztu dla ziemi i powietrza) | Draft, bany, akceptacja meczu, rankingi [Z: LoL] |
| Interakcje żywiołów (para, błoto, mokry, topienie, zderzenia, umiejętności łączone, bending grupowy) | Wzór obrażeń, przebicia, tarcze, zaliczanie zabójstw, nagrody [Z: LoL] |
| Teren jako warstwa walki: wysokość −2…6, ściany z segmentów, głęboka woda, lawa, zmiany terenu | Sklep, ścieżki budowy, czary przywoływacza, totemy [Z: LoL] |
| Zegar nieba: doba co 2 min, fazy księżyca, zaćmienie, kometa, koniunkcja planet | Keystone, shardy, stare runy i mastery [Z: LoL] |
| Zmysły: widzenie z oczu, warstwa światła, słuch, Seismic / Heat / Wind Sense, sokoły | Kurier, wykup, talenty, glif, przedmioty neutralne, pauza [Z: Dota 2] |
| Hitboxy w kształcie ciała, płynne kształty umiejętności, sweet spoty, rozmiary umiejętności jako statystyki | Kamera za postacią, krytyczne obrażenia umiejętności, relikwie [Z: Smite] |
| Nowe CC: Chi Block, Disarm/Subdue, korzenie 4 rodzajów, przyszpilenie do ściany, przemieszczenie jako CC | Hosting jak w Minecrafcie, paczki zasobów i skórki [Z: Minecraft] |
| Q i umiejętności specjalne wybierane w wyborze postaci; aspekty | Identyfikator wersji z plików [Z: Europa Universalis 4] |
| Towarzysz zamiast powrotu; duch-strażnik fontanny | Szanse, uniki, efekt „bardzo” [Z: Margonem] |
| Brak kradzieży życia i krytyków w grze podstawowej | 32 presety trybów jako odpowiedniki trybów LoL; 13 presetów map Smite |
| Sterowanie twarzą, dłońmi i głosem; rysowanie umiejętności; kombinacje klawiszy | |
| Jedna gra z przełączanymi sekcjami (Elemental / League-like / Dota-like / Smite-like), 5 kroków wejścia do gry i łatki | |

Wkład asystenta AI **[AI]** to głównie: silnik i sieć (serwer, tick 128 Hz, powtórki, boty treningowe), **liczby** do pomysłów autora (np. czasy, procenty), tabela par umiejętności łączonych, nazwy pierwszych postaci testowych i część potworów (np. Face Stealer).

---

## 7. Mechaniki postaci — co można zakodować

**Zasada podstawowa:** postać trzyma **tylko wartości** — każda mechanika żyje w silniku gry. Dzięki temu nową postać można zbudować bez programowania. **[W]** (pomysł) + **[AI]** (realizacja).

Postać da się ustawić na dwa sposoby:

1. **Plik tekstowy `.champ`** w folderze `custom_champions/` — linie `klucz = wartość`, można je edytować w zwykłym edytorze tekstu (pełny opis kluczy: [`../champion-file.md`](../champion-file.md)).
2. **Kreator postaci** (Champion Maker) — okno z suwakami, podglądem hitboxów na żywo i przyciskiem „Test in practice”; zapisuje ten sam plik `.champ`. Opis: [kreatory/kreator-postaci.md](kreatory/kreator-postaci.md).

Wbudowane postacie są zapisane w tabelach C++ (`src/game/champions/`), ale mają te same pola. Plik `.champ` może zacząć od dowolnej wbudowanej postaci (`base = …`) i zmienić tylko to, co potrzebne. Sprawdzenie pliku: `./build/dump_content --check-champ custom_champions/<plik>.champ`.

Krótki przykład (fragment prawdziwego pliku `custom_champions/elder_bamboo.champ`):

```ini
base = Glacier Warden
name = Elder Bamboo
element = Water
sub = Wood
role = Tank
model_size = 15            # +15 % modelu i hitboxu
w = @vine_snare            # umiejętność W startuje od szablonu
w.name = Root Lash
w.cc_ms = 1200
w.cd_ms = 11000
```

### 7.1 Tożsamość postaci

| Klucz | Znaczenie | Wartości / przykład |
|---|---|---|
| `base` | postać, od której plik startuje (wszystko kopiowane) | dowolna wbudowana postać |
| `name` | nazwa | `Elder Bamboo` |
| `element`, `sub` | żywioł i pod-żywioł | Water / Earth / Fire / Air / None; np. `Wood`, `Lava`, `Lightning` |
| `role` | rola | Mage, Marksman, Fighter, Tank, Assassin, Support |
| `range` | wręcz / dystans | melee / ranged |
| `resource` | zasób | Water, Fuel, None, Ammo, Energy, Rage, Mana |
| `mage` | czy skaluje się z mocą żywiołu | 0 / 1 |
| `avatar`, `dark` | Avatar / Mroczny Avatar (jeden na drużynę) | 0 / 1 |
| `groups` | grupy używane przez warunki | np. `Monk`, `Warrior`, `Spirit` |
| `colour` | kolor postaci | `6aa84f` |
| `crits` | czy może zadawać krytyki | 0 / 1 |
| `replaces` | zastępuje wbudowaną postać | nazwa postaci |

### 7.2 Statystyki

| Grupa | Co można ustawić |
|---|---|
| Podstawowe | zdrowie (+ na poziom), atak (+ na poziom), moc żywiołu na poziom, obrona, obrona żywiołowa, szybkość ruchu, zasięg ataku (krawędź–krawędź), szybkość ataku, maks. zasób i jego regeneracja |
| Rozmiar | rozmiar hitboxu, skala modelu, rozmiar modelu |
| Atrybuty Dota | siła / zręczność / inteligencja (+ na poziom), atrybut główny |
| Ekonomia | % XP, **własna waluta** (monety za dobicie / zabójstwo, za które ulepsza się umiejętności w sklepie) |
| **Własny pasek** | przyrost za rzut / AA / trafienie / zabójstwo, zanik, efekt przy pełnym pasku (wzmocniona umiejętność, przegrzanie z uciszeniem, premia w strefie zagrożenia) |
| Statystyki per system | osobne wartości dla każdego systemu zasad, np. `league.hp`, `dota.agility`, `smite.attack_speed` |
| Premie (do umiejętności, przedmiotów) | ponad 40 nazw statystyk: m.in. moc żywiołu, dwa przyspieszenia, szybkość rzucania, nieustępliwość, kradzież życia, szansa i obrażenia krytyczne, zasięg i promień umiejętności, obrażenia on-hit, przebicia, regeneracja, unik, blok, wzmocnienie leczenia; tylko w przedmiotach: szybkość / szerokość / długość umiejętności, odporność na żywioł, odporność na spowolnienie, obrażenia ścianom |

### 7.3 Ciało, atak podstawowy, model, animacje

| Element | Możliwości |
|---|---|
| **Hitbox ciała** | gotowe zestawy kół (humanoid, smukły, szeroki, stwór, bestia) albo **narysowany myszą** w kreatorze (do 6 kół); kołysze się przy chodzeniu |
| Atak podstawowy | żywioł / pod-żywioł i kolor żaru ognia; **wygląd** (Fireball, BlueFlame, Spark, Powder, WaterOrb, IceShard, Steam, Thorn, Blood, RockShard, Lava, MetalShard, MudBall, Gust, WindBlade, Arrow, Bullet, ChiDart, Dagger); pocisk lub nie; obszarowy / dzielony / łączony; drugi tryb ataku; atak w ruchu, z głębokiej wody, trafia ściany, ścina krzaki |
| Model | klucze `model.body / height / weapon / extras / accent`; własny plik `.glb` |
| Animacje | po nazwach: idle, walk, run, dash, attack / attack2 / attack3 / crit, `cast_<slot><etap>`, death, recall, channel, emotki, stany (stunned, frozen, airborne, flying, swim, silenced, blinded, bloodbent, burning, slowed), formy `form_*` |

### 7.4 Sloty umiejętności

| Slot | Rola |
|---|---|
| **P** | pasywka postaci |
| **Q** | wybierane w wyborze postaci z puli żywiołu (postać podaje 3+ opcje: `q1`, `q2`, `q3`) |
| **W E R T** | umiejętności podstawowe |
| **Y** | domyślnie superumiejętność |
| **F / G** (klawisze G / H) | umiejętności specjalne wybierane per żywioł; postać może mieć własne |
| druga forma, ewolucje | osobne Q W E R po transformacji i po ewolucji |

### 7.5 Rodzaje działania umiejętności (28)

| Grupa | Rodzaje (`SkillKind`) |
|---|---|
| Pociski i fale | Bolt (pocisk), Wave (szeroka fala), Boulder (głaz) |
| Obszary | Burst (wybuch w punkcie po opóźnieniu), Field (strefa trwała), Cone (stożek), Tornado (ruchoma strefa) |
| Teren | Wall (ściana), Pillar (podniesienie gruntu), StonePush, IcePath, MoveWater, WaterSpout |
| Ruch | Dash (doskok), Blink (mignięcie), Flight (lot) |
| Wsparcie i obrona | Shield, Heal, Haste, SelfFreeze |
| Zmysły i światło | Lantern, WindSense |
| Specjalne | Bloodbend, Redirect (przekierowanie pioruna), AvatarState, MagicStance, Transform, Passive |

### 7.6 Kształty, hitboxy umiejętności, sweet spoty

| Element | Możliwości | Pochodzenie |
|---|---|---|
| Kształty (`Geo`) | koło, pierścień, linia, prostokąt, stożek, łuk, kwadrat, trójkąt, elipsa, romb, sześciokąt, gwiazda, **własny wielokąt narysowany myszą** (do 24 rogów); dziura w środku dla pierścieni i łuków | [W] + [AI] |
| **Płynne kształty** | dla wody / ognia / powietrza / ziemi: suma do 12 „falujących” kół (woda ±14 %, ogień ±20 %) | [W] (pomysł) + [AI] (liczby) |
| **Hitbox zmienny w czasie** | klatki kluczowe, pętle | [W] |
| Zasada 1 jednostki | nawet 1 jednostka hitboxu umiejętności na hitboxie postaci = trafienie | [W] |
| **Sweet spot** | `sweet_pct`, strefa: środek / krawędź / czubek / pas, rozmiar, własny żar, CC tylko na sweet spocie | [W] |

### 7.7 Liczby i skalowanie

| Pole | Co oznacza |
|---|---|
| Obrażenia | `dmg` + na rangę; typ: zwykłe / prawdziwe / absolutne (+ % prawdziwych) |
| Skalowanie | % mocy żywiołu, % ataku, % dodatkowego ataku, % AP, % obecnego / maks. / brakującego HP |
| Rozmiary | zasięg, szerokość, promień, szybkość |
| Czasy | czas rzucania, czas odnowienia, czas trwania, opóźnienie, tik |
| Koszt | koszt (+ na rangę) |
| Cele | które jednostki trafia |
| Wzory | każda liczba może rosnąć z rangą; zapis jak `+30%` lub `*1.5` |

### 7.8 Wielokrotne rzuty, ładunki, kanały, blokady

| Mechanika | Opis | Pochodzenie |
|---|---|---|
| **Multicast / ponowny rzut** | liczba rzutów + okno ponownego rzutu; każdy **etap** ma własny rodzaj, kształt, rozmiar, obrażenia, sweet spot i CC | [Z: LoL] + [W] (etapy w pełni ustawialne) |
| Ładunki | kilka użyć z odnawianiem | [Z: LoL] |
| **Skalowanie z czekania** | im dłużej czekasz, tym więcej obrażeń; ponowny rzut odpala czekające wybuchy lub dzieli pociski | [W] |
| Kanały | z regułami przerywania | [W] |
| Blokady rzucania | blokowanie innych umiejętności w czasie rzutu; „wolny rzut” (w trakcie innego rzutu); samo-unieruchomienie po kształtowaniu gruntu | [W] |

### 7.9 Kontrola tłumu w umiejętności

| Pole | Możliwości |
|---|---|
| CC | `cc`, czas, siła (+ na rangę), **drugie CC**, reguła powtórzeń |
| Rodzaje | każdy status z sekcji 6.4 (sen, przyszpilenie, strach, panika, urok, prowokacja, polimorfia, hex, break, dispel …) |
| Chwyty | przyciągnij mnie / przyciągnij cel / spotkajcie się w połowie |
| Odrzut | dystans odrzutu |
| Uwięzi | łańcuchy, które przyciągają cel z powrotem, gdy się oddali |

### 7.10 Warunki, znaczniki, resety, egzekucje

| Mechanika | Opis | Pochodzenie | Podobne do |
|---|---|---|---|
| **Warunki** (do 4 wierszy `if1…if4`) | status, znacznik, trafiony przez, liczba trafień, **kierunek patrzenia**, żywioł, rola, grupa, połączenia z sojusznikiem, **niebo / pora dnia**, progi poziomu, HP powyżej / poniżej, sam / w grupie, na ziemi, moje przywołanie … → efekt (obrażenia, reset CD, doskok, rzut …) | [W] + [AI] | — |
| Znaczniki | odpalane przez sojuszników albo przeze mnie; „punkty witalne” po stronach celu; oznaczony grunt | [Z: LoL] | LoL |
| Resety czasu odnowienia | po spełnieniu warunku | [Z: LoL] | LoL |
| Egzekucje | progi HP, poniżej których cel ginie | [Z: LoL] | LoL |

### 7.11 Pociski, ruch, obiekty, przywołania, transformacje

| Grupa | Możliwości | Pochodzenie |
|---|---|---|
| Pociski | dzielenie, odbijanie, powrót, przyciąganie upuszczonych rzeczy, przebijanie, przez ściany / jednostki, znikanie po zabójstwie, **leżenie na ziemi do podniesienia** | [Z: LoL] |
| Ruch i obiekty | doskoki przez jednostki / nad ścianami, mignięcia, teleporty (rzadkie), przyciąganie, ściany z przebytej drogi, **cofanie się w czasie**, ślady na ziemi, przerzut, strefy bez doskoków, rzeczy do złapania, tarcze-ściany, ściany blokujące pociski | [Z: LoL] |
| Teren i zasoby | wymaga terenu / źródła / nocy / dnia, najpierw źródło, niszczy drzewa, pali grunt, segmenty ścian (grubość, poziom, HP na rangę), wysokość, błoto, przesuwanie wody | [W] |
| **Przywołania** | strażnicy, ukryte pułapki, „uderzacze” liniowe (np. piaskowy żołnierz, wodna macka, sadzonka) | [Z: LoL] + [W] (wygląd żywiołów) |
| **Transformacje** | % ataku, % leczenia, szybkość, rozmiar, własne umiejętności formy (`form.q …`) | [Z: LoL] |
| **Ewolucje** | klawisz staje się inną umiejętnością po progu statystyki / poziomu (sekcja League) | [Z: LoL] |

### 7.12 Pasywki i procy

| Element | Możliwości |
|---|---|
| Pasywki | dla każdej umiejętności i dla P; statystyki „gdy nauczona” |
| **Procy** | następny atak, trafienie umiejętnością, co N sekund, HP poniżej % — z własnym czasem odnowienia pokazanym na ikonie P |
| Znajdźki na mapie | (sekcja League) |

### 7.13 Umiejętności łączone i aspekty

| Element | Możliwości | Pochodzenie |
|---|---|---|
| **Umiejętności łączone** | 6 miejsc na postać: **klawisze wciśnięte razem** (okno czasu, dowolna lub stała kolejność) albo **umiejętności, które spotkały się w świecie** (części: klawisz / żywioł / pod-żywioł / rodzaj / nazwa; kto: sojusznik / własne / oba; poziom minimalny–silny; wynik: nowa umiejętność, która *pojawia się* albo *zastępuje* części) | [W] |
| **Aspekty** | 6 miejsc; każdy: nazwa, opis, linie zmian (np. `w.radius = +30%; w.cd_ms = -1000`), grupa wykluczania, flaga superumiejętności; nigdy Q, F, G | [W] |

### 7.14 Wygląd i dźwięk umiejętności

Kolor, wypełnienie, poświata, smuga, błysk startu i uderzenia, cząsteczki, znak na ziemi, obrazek umiejętności na hitboxie, rozmiar wyglądu (`vis.size`), typ liczby obrażeń, dźwięki rzutu. **[W]** + **[AI]**.

### 7.15 Klucze sekcji innych gier

Działają tylko tam, gdzie dana sekcja jest dozwolona.

| Sekcja | Przykładowe klucze | Pochodzenie |
|---|---|---|
| League-like | egzekucja, pożarcie, pożyczone umiejętności, przebranie, stasis, kruchość, efekty przy zabójstwie, teleporty drużynowe, karty, drenaż, naprowadzanie | [Z: LoL] |
| Dota-like / Smite-like | kradzież umiejętności, losowe rzuty, multicast, odporność na czary, przyczepianie się do sojusznika, aury, palenie many, krytyczne obrażenia umiejętności | [Z: Dota 2] / [Z: Smite] |

### 7.16 Szablony umiejętności (`@…`)

Umiejętność może zacząć od szablonu i zmienić tylko kilka pól.

| Grupa | Szablony |
|---|---|
| Podstawowe | `@bolt`, `@line`, `@cone`, `@arc`, `@circle_blast`, `@ring_blast`, `@rect_slam`, `@field`, `@dash`, `@ghost_dash`, `@blink`, `@shield`, `@heal`, `@haste`, `@chain`, `@transform`, `@three_strikes` |
| Zestawy (ok. 40) | m.in. `@rebirth`, `@bleeding_cut`, `@guard`, `@waited_strike`, `@ripening_blast`, `@sand_soldier`, `@tentacles`, `@saplings`, `@turret_summon`, `@missile_swarm`, `@stance`, `@returning_bolt`, `@feather_throw`, `@charged_lance`, `@barrage`, `@bouncing_bomb`, `@null_orb`, `@aura_taunt`, `@mud_shot`, `@vine_snare`, `@grove`, `@resonance` |

### 7.17 Reguły sprawdzane przez parser

Parser plików postaci (`kit_ok`) pilnuje zasad projektu:

1. maksymalnie **1 umiejętność celowana** na postać,
2. obrażenia nie-maga skalują się z atakiem lub AP,
3. klawisze i rangi zgodne z zasadami superumiejętności (6.12).

### 7.18 Co jeszcze da się zrobić obecnym kodem

Poniższe zestawy **nie istnieją w grze** — to przykłady pokazujące, jakie nowe postacie da się zbudować **bez zmiany kodu**, tylko plikiem `.champ` lub w kreatorze postaci.

| Pomysł na postać | Jak ją złożyć z istniejących mechanik |
|---|---|
| **Strażnik przypływu** (woda, wsparcie) | umiejętności tylko ze źródła (źródło najpierw), pole (`Field`) zostawiające błoto; umiejętność łączona z sojusznikiem-magiem ziemi (Woda + Ziemia = Błoto) na poziomie „silnym” |
| **Kowal burzy** (ziemia / metal + piorun) | metalowe segmenty ścian (przyciągają pioruny), drugie CC „mokry” z wodnej umiejętności sojusznika; warunek „cel mokry” → dodatkowe obrażenia |
| **Nocny łowca** (nie-mag, zabójca) | warunki `if1` = pora dnia „noc”, ciche kroki (mniejszy słuch wrogów), celowanie we **wyczutego** wroga, egzekucja poniżej progu HP |
| **Wędrowiec czasu** (powietrze) | ściana z przebytej drogi, cofanie się w czasie, mignięcie; aspekt zmieniający promień i CD |
| **Przywoływacz wydm** (ziemia / piasek) | szablony `@sand_soldier` i `@turret_summon`, burza piaskowa jako wynik połączenia z sojusznikiem powietrza |
| **Zmiennokształtny duch** (woda / rośliny) | `Transform` z własnymi umiejętnościami formy (`form.q …`), własny pasek „żywicy” z efektem przy pełnym pasku |
| **Mistrz pojedynków** (nie-mag) | punkty witalne, uderzenia z czekania (`@waited_strike`), resety CD po trafieniu punktu |
| **Kapłan zaćmienia** (ogień) | warunek „niebo: zaćmienie / kometa”; sweet spot na czubku; 9 poziomów żaru ataku podstawowego |

Wszystkie te elementy już działają w silniku — nowa postać to tylko nowy zestaw wartości.

---

## 8. Mapy

Ta sekcja opisuje **mapę główną** i kilka **map przykładowych**. Pełna lista map nie jest tu potrzebna — wszystkie mapy powstają z tych samych elementów.

Mapy tworzy się w **kreatorze map** (Map Maker): malowanie terenu, symetria, aleje, wieże, obiekty. Wynik to plik `custom_maps/<id>.emap`, który serwer wysyła graczom. Opis: [kreatory/kreator-map.md](kreatory/kreator-map.md). Szczegóły techniczne układu: [`../map-layout.md`](../map-layout.md), [`../match-layout.md`](../match-layout.md).

### 8.1 Elemental World — mapa główna

![Podgląd mapy Elemental World z góry](../img/24-map-preview-default.png)

*Widok z góry całej mapy (1 piksel = 1 pole siatki 512 × 512): ukośne morze, plaże, lodowce w rogach, trzy aleje (brązowe), dżungla z gajami, rzeki i stawy, bazy w lewym dolnym (Ogień) i prawym górnym rogu (Ziemia).*

#### Podstawowe dane

| Cecha | Wartość | Pochodzenie |
|---|---|---|
| Liczba graczy | 5 v 5 | [Z: LoL] |
| Rozmiar | 512 × 512 pól = 16 384 jednostek | [W] |
| Symetria | **punktowa**: pole (x, y) = (511 − x, 511 − y); budowana jest tylko połowa Ognia, druga połowa to jej odbicie | [W] + [AI] |
| Wysokość | mapa domyślnie bez naturalnej wysokości; później dodane skały i wzgórza | [W] |
| Widok drużyny | każda drużyna widzi swoją bazę w lewym dolnym rogu (widok obrócony o 180°) | [Z: LoL] (stały widok) + [W] (obrót dla obu stron) |

#### Układ: bazy, aleje, strefy terenu

| Strefa | Opis | Pochodzenie |
|---|---|---|
| **Baza Narodu Ognia** | lewy dolny róg: kamień, suchy ląd, piasek pustyni; fontanna, pawilon sklepu, dekoracja świątyni Powietrznych Nomadów | [W] (motyw: Avatar) |
| **Baza Narodu Ziemi** | prawy górny róg (lustrzane odbicie) | [W] |
| **Morze** | wzdłuż przekątnej między narodami | [W] |
| **Aleja środkowa** | most lądowy (tropikalny) między dwoma narodami | [W] |
| **Aleja górna i dolna** | przecinają zamarznięte morze na **biegunie północnym i południowym** (lodowce) | [W] |
| Plaże | piaszczyste brzegi morza | [W] |
| **Dżungla** | krzaki, drzewa, skały, **płytkie** źródła wody (3 stawy na stronę), rzeki od stawów do baz i do morza, brzegi z błotem, leśne ścieżki | [W] |
| Drogi | kamienne drogi na alejach | [W] |
| Miejsca specjalne | burzowy las (naturalne pioruny), bagno, wulkan — każde w lustrzanej parze | [W] |
| **Portale duchów** | w skrajnych rogach mapy (pole (10, 10) i jego odbicie), kanał 6 s | [W] (motyw: Avatar) |

#### Budowle i cele

| Element | Opis | Pochodzenie |
|---|---|---|
| Wieże | na każdej z 3 alei: wieża 1, 2, 3 + inhibitor; 2 wieże przy nexusie | [Z: LoL] |
| **Nation Shrine** | odpowiednik nexusa: zniszczenie = wygrana | [Z: LoL] + [AI] (nazwa) |
| Dżungla (na stronę) | 5 obozów, 3 obozy agresywne, 2 obozy wzmocnień, mroczne duchy przy portalach | [W] (agresywne) + [Z: LoL] (wzmocnienia) |
| **Potwory epickie na wyspach** | Lion Turtle, Sun Dragons, Face Stealer — na wyspach w morzu | [W] (motyw: Avatar) + [AI] (Face Stealer) |
| Fale stworów | 3 wręcz + 3 dystansowe, oblężnicze co 3. fala, pierwsza o 1:05, potem co 30 s | [Z: LoL] |
| Miejsca sekcji | na tej samej mapie są miejsca dla sekcji Dota-like (sekretny sklep, runy, kapliczki, jamy Colossusa, posterunki, sadzawki lotosu, sklepy boczne), League-like (smoki, Great Gloom, kraby, Hungering Spirit) i Smite-like (obozy) | [Z: Dota 2 / LoL / Smite] |

### 8.2 Mapy przykładowe

Wszystkie mapy na jednym obrazie (podgląd z góry):

![Sześć wbudowanych map z góry](../img/25-map-previews-all.png)

*Od lewej, górny rząd: Elemental World, Foggy Swamp, Seal Ring; dolny rząd: Howling Gorge, Ember Pit, Crescent Hollow.*

#### Ember Pit

![Mapa Ember Pit](../img/19-map-ember-pit.png)

Mapa trybu turniejowego: **cztery jamy lawy** i osiem platform drużyn połączonych kamiennymi ścieżkami (siatka 3 × 3 węzłów). Drużyny walczą rundami 2v2v2v2.
Pochodzenie: **[Z: LoL]** (zasady jak w trybie Arena) + **[W]** (lawa jako teren, który rani i świeci).

#### Howling Gorge

![Mapa Howling Gorge](../img/20-map-howling-gorge.png)

5 v 5 na **jednej zamarzniętej alei** między lodowymi klifami; cała mapa leży na lodzie. Tryby: Frostbridge Brawl i warianty.
Pochodzenie: **[Z: LoL]** (zasady jak w ARAM) + **[W]** (lód jako powierzchnia dla bendingu).

#### Foggy Swamp

![Mapa Foggy Swamp](../img/21-map-foggy-swamp.png)

3 v 3, **dwie aleje wokół bagna**; korzenie wielkiego drzewa banianowego otaczają jamę bossa **Swamp Monster**. Ma własną paczkę zasobów `map_foggy_swamp` (mętne tekstury).
Pochodzenie: **[W]** (miejsce z serialu *Avatar*, błoto i mętna woda jako źródło) + **[Z: LoL]** (układ dwóch alei jak w dawnym trybie 3v3).

#### Pozostałe mapy (krótko)

| Mapa | Opis | Pochodzenie |
|---|---|---|
| Crescent Hollow | 3 v 3, dwie aleje wokół oświetlonej księżycem kotliny, Ołtarze Duchów, jama bossa (preset Hollow Altars) | [W] + [Z: LoL] (zasady ołtarzy) |
| Seal Ring | 5 v 5 wokół okrągłego toru z pięcioma Pieczęciami Duchów | [Z: LoL] (jak Dominion) |
| 13 presetów w stylu Smite | Conquest (5 er), Joust, Duel, Assault, Arena, Slash, Siege, Clash, Domination | [Z: Smite] |

### 8.3 Paczki map i mapy własne

| Element | Stan |
|---|---|
| `map_elemental_world` | paczka tylko dla mapy głównej: tekstury, dźwięki, muzyka (placeholder) |
| `map_foggy_swamp` | mętne tekstury bagna |
| `autumn_realm` | mapa główna w jesiennych kolorach |
| Mapy własne (`custom_maps/*.emap`) | tworzone w kreatorze map; obecnie żadna nie jest zapisana |

---

## 9. Przykładowe postacie (stan testowy)

> **Ważne: wszystkie postacie są w STANIE TESTOWYM.**
> Liczby, zestawy umiejętności i nazwy będą się zmieniać. Grafiki, modele i dźwięki to **tymczasowe placeholdery**. Postacie służą do sprawdzania mechanik silnika — to jeszcze nie jest finalny skład gry.

### 9.1 Ile jest postaci

| Grupa | Liczba | Gdzie |
|---|---|---|
| Wbudowane | **73** (Woda 14, Ziemia 15, Ogień 14, Powietrze 15 — w tym Avatar i Mroczny Avatar, Nie-magowie 15) | `src/game/champions/` |
| Pliki `.champ` | **22**: 12 własnych postaci, 8 przykładów szablonów (`kit_*`), 1 postać testowa, 1 przykład, 1 pusty szkic z kreatora | `custom_champions/` |
| Razem plików postaci | **95** | |
| Paczki zasobów | paczka może nieść własne postacie (np. dobrowolna paczka fanowska, domyślnie wyłączona) | `resourcepacks/` |
| Umiejętności w zestawieniu | **530** (73 × 6 umiejętności + 27 opcji Q + 65 umiejętności specjalnych) | `dump_content` |

Nazwy postaci są ogólne i własne (bez nazw chronionych prawem autorskim). Pierwsze 10 postaci i ich nazwy zaproponował asystent AI **[AI]**; kolejne paczki powstały na prośbę autora o „około 60 kolejnych” postaci **[W] + [AI]**.

Poniżej **6 najbardziej unikalnych postaci**. Każda pokazuje inną mechanikę silnika.

### 9.2 Avatar Kyren (i jego bliźniak: Dark Avatar Vael)

| Cecha | Wartość |
|---|---|
| Żywioł | Powietrze + **wszystkie cztery żywioły** |
| Rola | Mag (dystans) |
| Pomysł | Typ „Avatar”: jedna umiejętność z każdego żywiołu, długie czasy odnowienia, mało zdrowia — potężny, ale trudny. Maksymalnie jeden Avatar na drużynę. |

| Klawisz | Umiejętność | Co robi |
|---|---|---|
| P | Elemental Cycle | użyj umiejętności wody, ziemi, ognia i powietrza w dowolnej kolejności → następna umiejętność +40 % |
| Q | wybór: Air Blade / Rock Throw / Fire Bolt | Q z trzech różnych żywiołów |
| W | Tidal Coil | fala wody: odpycha i spowalnia |
| E | Stone Bastion | filar ziemi pod wrogiem (podrzut); wymaga ziemi pod stopami Avatara |
| R | Dragon Spiral | stożek ognia, podpala na 2 s, sweet spot |
| T | Wind Spiral | małe tornado (podrzut) |
| Y | Avatar State | świecące oczy: lot, +50 % mocy, +25 % rozmiaru umiejętności i szybkości ruchu na 6 s |
| W + T | **Tidal Typhoon** | własna umiejętność łączona: fala przez własne tornado staje się tajfunem wody |

**Dark Avatar Vael** — ten sam zestaw „w innych rękach”: Dark Cycle, Dark Spiral, Dark State; jego połączenie W + T daje **Black Maelstrom** (czarny wir, który wciąga wrogów). Avatar i Mroczny Avatar dzielą grupę unikalności — w meczu może być tylko jeden z tej pary.

**Co jest unikalne:** postać łączy umiejętności czterech żywiołów, ma pasywkę za cykl żywiołów i **własne umiejętności łączone**.
**Pochodzenie:** typ Avatar i zasada „jeden na drużynę” — **[W] (motyw: Avatar)**; zestaw umiejętności, liczby i połączenie W + T — **[AI]**.

### 9.3 Moon Weaver

| Cecha | Wartość |
|---|---|
| Żywioł | Woda / krew |
| Rola | Zabójca (dystans) |
| Pomysł | Bloodbenderka, która jest naprawdę groźna **tylko przy pełni księżyca** — wtedy może sterować jednym wrogiem jak marionetką. |

| Klawisz | Umiejętność | Co robi |
|---|---|---|
| P | Night Veins | szybsza na nogach |
| Q | wybór: Water Whip / Ice Shards / Ice Spear | |
| W | Blood Thread | cienka nić: spowalnia i zadaje +3 % obecnego zdrowia |
| E | Crimson Tide | krótki wachlarz krwi; czubek trafia mocniej (sweet spot) |
| R | Pulse Lock | **tylko przy pełni**: przejmuje kontrolę nad jednym wrogiem (2 s); jej jedyna umiejętność celowana |
| T | Night Veil | +35 % szybkości ruchu |
| Y | Blood Moon | opóźniony czerwony wybuch: ucisza, +8 % brakującego zdrowia |

**Co jest unikalne:** siła postaci zmienia się w trakcie meczu razem z **zegarem nieba** — najmocniejsza jest w 55:00–57:00.
**Pochodzenie:** bloodbending tylko przy pełni — **[W] (motyw: Avatar)**; zestaw i liczby — **[AI]**.

### 9.4 Basalt Hermit

| Cecha | Wartość |
|---|---|
| Żywioł | Ziemia |
| Rola | Mag kontrolujący teren |
| Pomysł | Pustelnik, który „rzeźbi arenę w wąskie korytarze” — walczy ścianami, a nie obrażeniami. |

| Klawisz | Umiejętność | Co robi |
|---|---|---|
| P | Seismic Sense | czuje kroki przez ziemię |
| Q | wybór: Lift and Throw / Raise Stone / Stone Push / Stone Wall / Earth Pillar | |
| W | Lane Line | bardzo długa, cienka ściana: 5 segmentów, 2 poziomy wysokości |
| E | Trap Pit | pierścień kamienia zamyka się wokół punktu (korzeń ziemny) |
| R | Splitting Column | wąski filar; celowany **tam, gdzie postać patrzy** |
| T | Pebble Spray | krótki stożek kamieni |
| Y | Stone Maze | dwa pierścienie wysokich ścian: labirynt wokół punktu |

**Co jest unikalne:** używa systemu **segmentów ścian**, pułapek z wysokości terenu i celowania według kierunku patrzenia.
**Pochodzenie:** ściany z segmentów i wysokość — **[W]**; zestaw i liczby — **[AI]**.

### 9.5 Iron Warden

| Cecha | Wartość |
|---|---|
| Żywioł | brak (nie-mag) |
| Rola | Tank (wręcz), zasób: Energia |
| Pomysł | Inżynier w **chodzącej maszynie parowej** z nitowanych płyt — mechaniczny czołg w świecie magii. |

| Klawisz | Umiejętność | Co robi |
|---|---|---|
| P | Riveted Hull | dodatkowa nieustępliwość |
| Q | wybór: Chi Strike / Knife Throw / Bolas Throw | |
| W | Piston Punch | tłok ramienia pcha do przodu w cios, który odrzuca |
| E | Shock Grip | elektryczny chwytak na linie: ogłusza pierwszego trafionego |
| R | Steam Vents | gorąca para wychodzi z maszyny i idzie z nią: spowalnia |
| T | Plate Armour | dodatkowe płyty: duża tarcza |
| Y | Jet Leap | odrzutowy skok maszyny, podrzuca wrogów na drodze |

**Co jest unikalne:** pokazuje, że nie-mag może mieć pełny, „techniczny” zestaw w grze o magii.
**Pochodzenie:** pomysł „robota-czołgu” — **[W]**; projekt postaci i liczby — **[AI]**.

### 9.6 Voltaic Seer

| Cecha | Wartość |
|---|---|
| Żywioł | Ogień / piorun |
| Rola | Mag (dystans), zasób: Paliwo |
| Pomysł | Cierpliwy przywoływacz burzy, który **odsyła nadlatujące pioruny** w stronę przeciwnika. |

| Klawisz | Umiejętność | Co robi |
|---|---|---|
| P | Static | ataki podstawowe przeskakują łańcuchem po wodzie |
| Q | wybór: Lightning Bolt / Spark Volley / Fire Bolt | |
| W | Return Current | okno 0,8 s: piorun, który cię trafi, leci dalej w stronę kursora |
| E | Skyfork | długi, przebijający piorun; ostatnie 20 % lotu trafia +25 % (sweet spot) |
| R | Charged Air | buczące pole: spowalnia i razi |
| T | Thunderclap | uderzenie z góry po 0,6 s, ogłusza; środek +30 % |
| Y | Tempest Verdict | wielka burza, która uderza raz za razem (także przez ściany) |

**Co jest unikalne:** pokazuje cały łańcuch interakcji **woda → mokry → piorun** oraz przekierowanie pioruna.
**Pochodzenie:** przekierowanie pioruna — **[W] (motyw: Avatar)**; piorun po wodzie — **[AI]**; zestaw — **[AI]**.

### 9.7 Elder Bamboo (postać własna, plik `.champ`)

| Cecha | Wartość |
|---|---|
| Żywioł | Woda / drewno (rośliny) |
| Rola | Tank, grupa: Spirit |
| Pomysł | Wielki duch lasu z żywego bambusa (+15 % rozmiaru) — **tworzy teren**: korzenie, zarośla, ukryte sadzonki. |

| Klawisz | Umiejętność | Co robi |
|---|---|---|
| P | Sap Mending | co 12 s następny atak pije sok z korzeni: +40 obrażeń i leczy 6 % maks. zdrowia |
| Q | wybór: Water Whip / Water Wave / Ice Spear | |
| W | Root Lash | korzeń trzyma pierwszego trafionego za nogi 1,2 s (**ogień przepala korzeń**) |
| E | Sapling Toss | ukryta sadzonka (30 s); pierwszy wróg w zasięgu 400 sprawia, że rusza na niego i wybucha (spowolnienie 35 %) |
| R | Bamboo Thicket | gęstwina bambusa na 12 s: miejsce do ukrycia się |
| T | Trunk Sweep | zamach pniem: odrzut 200, spowolnienie 30 % |
| Y | Grove Awakening | gaj się budzi: szeroka fala korzeni trzyma każdego wroga za nogi 1,3 s |

**Co jest unikalne:** zbudowana **w całości z pliku tekstowego** (bez kodu C++) — dowód, że system `.champ` wystarcza do pełnej postaci.
**Pochodzenie:** bending roślin i ogień vs korzenie — **[W]**; projekt postaci — **[AI]** (na prośbę autora o własne, oryginalne postacie).

### 9.8 Wyróżnienia

| Postać | Dlaczego warto ją znać |
|---|---|
| Cinder Ronin (`.champ`) | co 4 minuty odradza się w miejscu, w którym zginął |
| Kit Patient Duelist (`.champ`) | uderzenia z czekania + punkty witalne |
| Pliki `kit_*` (8) | każdy pokazuje inne szablony zestawów — gotowe przykłady do nauki tworzenia postaci |

---

## 10. Funkcje przełączalne, nieużywane i możliwe

### 10.1 Funkcje przełączalne (domyślnie WYŁĄCZONE)

Włącza je mapa (klucz `features`) albo właściciel lobby (**Lobby → Features**). Zestaw gry **Dota-like** włącza wszystkie siedem naraz (`features = 127`). Pochodzenie całej grupy: **[Z: Dota 2]**.

| Funkcja | Zasada | Pochodzenie |
|---|---|---|
| Wykup (buyback) | po śmierci zapłać 200 + 40 × poziom złota, by wrócić od razu; CD 5 min | [Z: Dota 2] |
| Kurier | kupuj wszędzie; przedmiot przychodzi po podróży kuriera (600 j/s) | [Z: Dota 2] |
| Przedmioty neutralne | potwory mogą je upuścić (25 %); poziom = 1 + minuty/10 (maks. 4); jedno miejsce neutralne | [Z: Dota 2] |
| Ulepszenia berłem | Sage Scepter ulepsza superumiejętność (+30 % obrażeń, −20 % CD, +15 % rozmiaru) albo zamienia / dodaje umiejętność | [Z: Dota 2] |
| Talenty | poziomy 10 / 15 / 20 / 25: jedna z dwóch premii | [Z: Dota 2] |
| Niewidzialność | Shade Blade: niewidzialność na 10 s; prawdziwe widzenie z wież (700) i Sentry Lantern (900) | [Z: Dota 2] |
| Glif | budowle drużyny nietykalne na 5 s; CD 5 min | [Z: Dota 2] |

### 10.2 Inne przełączniki i części kodu nieużywane domyślnie

| Element | Stan | Pochodzenie |
|---|---|---|
| Faza banów | istnieje, wyłączona w trybach draftu | [Z: LoL] |
| Klasyczny powrót (kanał) | ustawienie mapy; domyślnie towarzysz | [Z: LoL] |
| Miękki limit poziomu po 30 | wyłączony (`soft_cap = 0`) | [AI] |
| Sekcje League / Dota / Smite / Margonem | wyłączone w Elemental-Moba; włączane przez zestaw gry, wersję lub linie `allow` | [W] + [Z: …] |
| Mechaniki innych gier „zostawione w kodzie” | autor poprosił, by zostały oznaczone i dostępne do mieszania gier | [W] |
| Systemy wysokości / hitboxów / obrotu / statystyk League, Dota, Smite | per mapa lub setup; domyślnie Elemental | [W] + [Z: …] |
| `allow.aspects = 0` | aspekty można wyłączyć | [W] |
| Celowanie według kierunku patrzenia | opcja; obecnie używa jej tylko kilka umiejętności | [W] |
| Teleportacja | możliwa w kodzie; na razie tylko kilka mignięć / teleportów | [W] |
| Atak w ruchu, obszarowe AA, hitbox celowany wyżej | najpierw „sama mechanika”, teraz ustawiane w kreatorze postaci | [W] |
| Sterowanie twarzą, dłońmi, głosem; tryb gestów bendingu; rzucanie oczami w trzeciej osobie | wyłączone | [W] |
| Kamera z góry | opcja debugowania / projektowania | [W] |
| Widok dewelopera (same hitboxy) | tylko w treningu (Ctrl+Shift+D) | [W] |
| Narzędzia treningowe na serwerze | opcja serwera | [W] |
| Opcje serwera | rejestracja / logowanie, hasło serwera, ograniczenie platform, tryb kolejki, własne emotki, własne postacie, wymuszenie tekstur serwera, powtórzone nicki | [W] + [Z: Minecraft] |
| Przedmioty moda `lol` | istnieją tylko w wersji `lol-mod` | [Z: LoL] |
| Szanse w stylu Margonem (uniki, „bardzo”, krytyczne CC, nieuniknione) | w kodzie, sekcja domyślnie wyłączona | [Z: Margonem] + [W] |
| Cienie (shadow maps) | **jeszcze niezaimplementowane** — opisane jako następny krok renderera | [AI] |

### 10.3 Co można zrobić obecnym kodem i kreatorami — bez programowania

| Cel | Jak | Narzędzie |
|---|---|---|
| Nowa postać | plik `.champ` albo kreator postaci; „Test in practice” od razu uruchamia mecz treningowy | [kreatory/kreator-postaci.md](kreatory/kreator-postaci.md) |
| Nowa mapa | kreator map: teren, symetria, aleje, wieże, obiekty → plik `.emap` | [kreatory/kreator-map.md](kreatory/kreator-map.md) |
| Nowe przedmioty, jednostki, zestawy (runy, mastery, keystone) | kreatory przedmiotów, jednostek i zestawów → linie w pliku wersji | kreatory (Item / Unit / Loadout Maker) |
| Własna wersja gry | folder `versions/<nazwa>/` z plikiem wersji; serwer wysyła ją graczom | edytor tekstu |
| Własny tryb | połączenie mapy, systemów, zasad i łatek w zestaw gry | lobby, pliki wersji |
| Nowa grafika, dźwięki, języki | paczka zasobów (pierwsza w kolejności wygrywa) | [`../making-a-pack.md`](../making-a-pack.md) |
| Zmiana balansu | łatka nadpisująca wartości (najwyższy priorytet) | pliki wersji |
| Gra „mieszana” | np. postacie Elemental na zasadach Dota-like — każda postać ma statystyki dla każdego systemu | lobby |

Pochodzenie: makery w grze i „wszystko da się zmienić” — **[W]**; realizacja — **[AI]**.

---

## 11. Grafika i media — stan obecny

> **Wszystkie grafiki, modele 3D, animacje, efekty, dźwięki, głosy, muzyka i ikony są obecnie TYMCZASOWYMI PLACEHOLDERAMI.**
> Powstały głównie automatycznie: przez lokalne narzędzia AI do generowania obrazów oraz proceduralnie (skrypty). Ich jakość można poprawić **w każdym aspekcie**, a każdy plik da się **w całości wymienić** paczką zasobów — bez zmiany kodu gry.

### 11.1 Jak powstały obecne media

| Rodzaj | Stan obecny | Jak powstał |
|---|---|---|
| Ikony, tekstury, grafiki postaci | placeholder | lokalny ComfyUI + model FLUX.2 klein (4B / 9B), generowane na komputerze autora |
| Ikony statystyk i części przedmiotów | placeholder | proceduralnie (Python, PIL) |
| Modele 3D (`.glb`) | placeholder | Blender w trybie bez okna: modele z widoków przód / tył / bok, szkielet, animacje; budynki, drzewa, skały z prostych brył |
| Animacje | proste | wygenerowane skryptami w Blenderze |
| Efekty umiejętności | proste kształty i cząsteczki | renderer gry |
| Dźwięki | placeholder | proceduralnie (Python, numpy) oraz FL Studio (renderowane z linii poleceń) |
| Głos spikera | placeholder | angielski: Piper TTS; polski: Chatterbox (sprawdzany automatycznie przez faster-whisper) |
| Muzyka | placeholder | pliki `menu.wav`, `match.wav` z domyślnej paczki |
| Mapy | poprawne układy, proste tekstury | generator map + tekstury z AI i ImageMagick |

Domyślna paczka zawiera obecnie m.in. ok. **1430 ikon**, **383 pliki modeli** i **239 dźwięków**. Cel autora na przyszłość: jakość modeli „jak w League of Legends albo lepsza”, a niższe ustawienia jako uproszczone wersje najwyższych.

### 11.2 Jak wymienić media

1. **Utwórz paczkę zasobów** — folder w `resourcepacks/` z tymi samymi ścieżkami plików co paczka domyślna.
2. **Podmień tylko to, co chcesz** — paczka nie musi mieć wszystkich plików; brakujące pliki biorą się z następnych paczek.
3. **Ustaw kolejność** — wygrywa pierwsza paczka, która ma dany plik: moje paczki → paczki lobby → paczka wersji → paczka mapy → domyślna.
4. **Formaty**: modele `.glb`, obrazy PNG, dźwięki **WAV** (inne formaty dźwięku nie są obsługiwane).
5. **Udostępnij** — serwer wysyła paczki graczom; manifesty z hashami pilnują zgodności.

Wymienić można dosłownie wszystko: modele, animacje, ikony, ekrany ładowania, menu, pingi, dźwięki, muzykę, głosy. Do tego **widok dewelopera** pokazuje same hitboxy, więc rozgrywkę da się sprawdzać niezależnie od grafiki.
Pochodzenie: „paczki dla wszystkiego” — **[W] + [Z: Minecraft]**.

---

## 12. Jak gra wygląda teraz — zrzuty ekranu

Zrzuty zrobiono 28.11.2026 z prawdziwego okna gry (build `0ac5277`). Wszystkie grafiki na zrzutach to **placeholdery** (sekcja 11). Gracze poza lokalnym to boty.

### 12.1 Menu i lobby

![Menu główne](../img/01-menu.png)

**Menu główne.** Trzy kolumny: **Play** (trening, oglądanie botów, gra wieloosobowa, hostowanie meczu i serwera, historia meczów, opcje), **Collection** (postacie, przedmioty i buildy, setupy, własne postacie, interakcje, wersja) i **Create** (pięć kreatorów). Wersja „official-0.1” jest podpisana jako build z placeholderami. Kreatory dostępne prosto z menu to element **[W]**.

![Wybór postaci](../img/02-champion-select.png)

**Wybór postaci / pokój lobby.** Siatka postaci z filtrami roli i żywiołu, wiersze wyboru **Q / G / H** dla zaznaczonej postaci **[W]**, scena 3D z modelem w środku, panele drużyn (Fire Nation / Earth Nation **[W]**), czaty i ustawienia lobby (mapa Elemental World, tryb Classic). Na scenie stoi Magma Herald. Układ ekranu jest wzorowany na LoL **[Z: LoL]**.

![Wybór postaci — zestaw run](../img/03-champion-select-loadout.png)

**Wybór postaci z otwartym zestawem (zakładka Runes).** Znaki, pieczęcie, glify, kwintesencje i suma „Gives in total” — stare runy **[Z: LoL]**. Zakładki u góry: Runes, Masteries, Specialisation and Keystone, Build, Levelling oraz **Aspects** **[W]**.

![Ekran ładowania](../img/04-loading-screen.png)

**Ekran ładowania.** Dziesięć dużych kart (po 5 na drużynę) z nazwą postaci, graczem, stanem gotowości, klawiszami umiejętności, ikonami zestawu i aspektami; nagłówek odlicza start i pokazuje limit 3:00 **[W]**. Dwie karty mają kolorowy krążek zamiast grafiki — brakuje jeszcze ich placeholderów.

![Przeglądarka przedmiotów](../img/14-item-browser.png)

**Przedmioty i buildy (menu).** Wyszukiwanie, filtry statystyk, zakładki klas, sortowanie, siatka ok. 100 ikon przedmiotów pokolorowanych według poziomu i panel „My builds” po prawej. Sklep i buildy są wzorowane na LoL **[Z: LoL]**.

![Edytor setupów](../img/37-loadout-setups.png)

**Setupy (runy, mastery, keystone, build, kolejność poziomów).** Po lewej gotowe setupy (Mage, Fighter, Tank), w środku wybór znaków / pieczęci / glifów i kwintesencji, po prawej podsumowanie. Pełny setup ładowany jednym kliknięciem to **[Z: LoL] + [W]**.

![Lista postaci z liczbami](../img/38-champion-list.png)

**Postacie — „każda liczba”.** Lista postaci i pełny opis każdej umiejętności Ember Monka (Mag, Ogień): rangi, wzory obrażeń, czasy odnowienia. Strona jest gęsta od danych — pokazuje, że gra niczego nie ukrywa przed graczem **[W]**.

### 12.2 Mecz

![Potyczka na alei](../img/05-lane-skirmish.png)

**Potyczka w środku mapy (dzień).** Ember Monk (ogień) strzela płomieniem w grupę stworów obok dużego bossa Moss Titan. Widać pełny HUD: portrety, listę wrogów, minimapę, pasek umiejętności, a w prawym górnym rogu zegar z zapowiedzią **„next: Solar eclipse”** — zegar nieba **[W]**.

![Umiejętności ognia](../img/06-skills-fire.png)

**Umiejętności ognia.** Ember Monk po pięciu umiejętnościach z rzędu (tryb treningowy: poziom 18, bez czasów odnowienia): pierścień ognistych kolców z pomarańczową poświatą i iskrami trafia bota. Noc, w tle czerwony sklep Narodu Ognia. Efekty to proste placeholdery.

![Umiejętności lodu](../img/07-skills-ice.png)

**Umiejętności lodu (noc).** Frost Hunter tworzy skupisko lodowych kolców na znaku na ziemi. Żółty komunikat „Ice Wall: costs more water than you carry…” pokazuje zasadę **zasobu wody** — ściana lodu wymaga źródła **[W]**.

![Umiejętności wody](../img/08-skills-water.png)

**Umiejętności wody (dzień).** Tide Healer i duża świecąca bańka wody (tarcza) obok postaci. Ten sam komunikat o braku wody. To nie walka drużynowa — tylko gracz i jeden efekt.

![HUD z bliska](../img/12-hud-closeup.png)

**HUD z bliska.** Portret z poziomem 18, rozwinięty panel statystyk, pasek **P Q W E R T Y + G / H** z licznikami **[W]**, paski zdrowia i zasobu, 9 miejsc na przedmioty, przyciski (SHOP, SCORE, HOME, AA, DEV, QC, PORT, CAM, FAR) i opis umiejętności „Jet Propulsion” ze wzorami obrażeń, czasu odnowienia, zasięgu i kosztu. Układ HUD jest wzorowany na LoL **[Z: LoL]**.

![Sklep w meczu](../img/13-shop-in-match.png)

**Sklep w meczu.** Przesuwane okno: wyszukiwanie, filtry statystyk, zakładki klas, sortowanie, polecane przedmioty dla klasy Tank, pusty ekwipunek, Sprzedaj / Cofnij. Złoto: 500. Wzorowane na sklepie LoL **[Z: LoL]**.

![Kamera za postacią](../img/36-camera-behind-3d.png)

**Kamera za postacią (mapa Foggy Swamp).** Kamera trybu 2 za postacią w bazie: kamienna platforma, budynek sklepu, bot i niebieskie morze w tle. Pokazuje prawdziwą perspektywę 3D świata. Kamera za postacią **[Z: Smite]**.

### 12.3 Niebo i czas

![Nocne niebo](../img/09-night-sky.png)

**Północ (0:33 czasu meczu).** Kamera za postacią, pochylona w górę: ciemne, gwiaździste niebo nad bazą Narodu Ognia z czerwonymi pagodami. Odznaki HUD: „Night”, „Moon” i zapowiedź „next: Solar eclipse”. Doba trwa 2 minuty **[W]**.

![Zaćmienie Słońca](../img/10-solar-eclipse.png)

**Najciemniejszy moment zaćmienia (25:30, południe).** Niebo jest ciemne z gwiazdami w środku dnia, widzenie spada do 5 %, odznaki: „Moon / New moon / Solar eclipse”, zapowiedź „next: Comet”. W tej chwili cały firebending jest wyciszony — zaćmienie jako mechanika to **[W] (motyw: Avatar)**.

![Kometa](../img/11-comet-sky.png)

**Noc w czasie komety (30:48).** Całe niebo ma czerwony odcień, HUD pokazuje odznakę „Comet” (premia dla ognia) **[W]**. Uczciwie: na tym ujęciu nie widać samego obiektu komety — tylko czerwone niebo i odznakę.

### 12.4 Teren

![Aleja i dżungla](../img/15-terrain-lane-jungle.png)

**Aleja i dżungla (lewa krawędź mapy głównej).** Brukowana kamienna aleja z trawą w jesiennych liściach po obu stronach i gęstymi drzewami dżungli na brzegach. Dzień, brak jednostek w pobliżu.

![Dżungla i skały](../img/16-terrain-jungle-rocks.png)

**Dżungla po stronie Ognia.** Gęste drzewa, krzaki i grzbiet szarych głazów na pomarańczowo-brązowej ziemi. Kamera miała pokazać źródło wody, ale w kadrze są pobliskie skały, a nie staw. Skały i drzewa to elementy terenu, które da się niszczyć i palić **[W]**.

![Lodowiec i morze](../img/17-terrain-glacier-sea.png)

**Biegun północny.** Biało-szara, popękana powierzchnia lodowca, góra lodowa (niskopoligonowe bryły), głęboka morska woda i górna aleja wychodząca w prawo w górę. Lodowiec to nieograniczone źródło dla magów wody **[W]**.

![Piasek i wieża](../img/18-terrain-sand-turret.png)

**Plaża / krawędź bazy Narodu Ognia.** Pofalowany jasny piasek, ciemny suchy ląd, czerwono-złota budowla z płomieniem w pierścieniu (lewy dół) i czarno-czerwona wieża (góra). Kosze ogniowe na wieżach dają światło nocą **[W]**.

### 12.5 Inne mapy

![Ember Pit](../img/19-map-ember-pit.png)

**Ember Pit.** Omszałe kamienne skrzyżowanie między czterema polami świecącej, czerwono-żółtej lawy. Minimapa pokazuje siatkę 3 × 3 węzłów. Tryb jak Arena **[Z: LoL]**, lawa jako teren **[W]**.

![Howling Gorge](../img/20-map-howling-gorge.png)

**Howling Gorge.** Jedna ukośna kamienna aleja z pasami trawy po bokach, na polu białego, popękanego lodu. Minimapa pokazuje jedną długą przekątną. Tryb jak ARAM **[Z: LoL]**.

![Foggy Swamp](../img/21-map-foggy-swamp.png)

**Foggy Swamp (owalna arena).** Ścieżki z pomarańczowych liści przecinają płytkie kanały szaroniebieskiej wody, duże ciemne drzewa bagienne, brązowy potwór po lewej. Mapa ma własną paczkę zasobów **[W]**.

### 12.6 Po meczu

![Statystyki po meczu](../img/22-postgame-statistics.png)

**Ekran „VICTORY”, zakładka statystyk.** Dla każdego gracza: poziom, K/D/A, CS, złoto, obrażenia, otrzymane obrażenia, leczenie, tarcze, widzenie i **wpływ keystone** **[W]**; moja drużyna u góry, lokalny gracz podświetlony na żółto. **Uwaga: liczby są sztuczne** — wygenerował je test, mecz nie był rozegrany.

![Zapis obrażeń po meczu](../img/23-postgame-damage.png)

**Ten sam ekran, zakładka „Damage record”.** Obrażenia zadane / przed obroną / zatrzymane, otrzymane, najlepsze trafienie, najlepszy atak, stwory, potwory. **Też sztuczne liczby testowe.** Istnieje też trzecia strona: zestawy i keystone.

### 12.7 Podgląd map

![Podgląd mapy głównej](../img/24-map-preview-default.png)

**Mapa Elemental World z góry.** Ukośne głębokie morze, plaże, lodowce w rogach, trzy aleje, dżungla z gajami, rzeki i stawy, dwie bazy (Ogień w lewym dolnym, Ziemia w prawym górnym rogu); 1 piksel = 1 pole. Układ z narodami po dwóch stronach morza to **[W]**.

![Podgląd wszystkich map](../img/25-map-previews-all.png)

**Sześć wbudowanych map z góry.** Elemental World, Foggy Swamp, Seal Ring, Howling Gorge, Ember Pit, Crescent Hollow — narzędzie `map_preview` rysuje każdą mapę z jej danych. Dobrze widać różne układy: przekątna, owal, pierścień, jedna aleja, siatka jam.

### 12.8 Kreatory

![Kreator postaci — umiejętności](../img/26-champion-maker-skills.png)

**Kreator postaci, zakładka Skills.** Sloty P W E R T Y Q G, podzakładki (What it is, Numbers, Shape …), suwaki obrażeń, zasięgu, szerokości i szybkości oraz **podgląd na żywo** z postacią, manekinami testowymi i suwakiem czasu (hitbox zmienny w czasie) **[W]**.

![Kreator postaci — hitbox](../img/27-champion-maker-hitbox.png)

**Kreator postaci, zakładka „Hitbox, model, sounds”.** Koła hitboxu z suwakami przesunięcia i promienia, przyciski typu ciała, podgląd modelu 3D Ember Monka z kierunkami 0–7 i animacją „idle”. Hitbox w kształcie ciała **[W]**.

![Kreator map — teren](../img/28-map-maker-terrain.png)

**Kreator map, zakładka Terrain.** Narzędzia pędzla / prostokąta / linii / wypełnienia, symetria, paleta (trawa, piasek, lodowiec, lawa, drzewo, krzak, skała, ściany …) i cała mapa z aleją, znacznikami wież (T1..T3) i obiektami bazy na pustej trawiastej mapie **[W]**.

![Kreator map — aleje](../img/29-map-maker-lanes.png)

**Kreator map, zakładka Lanes.** Przyciski trzech alei, dodawanie i usuwanie alei, automatyczne rozstawienie wież, odbicie na przeciwną aleję, współrzędne punktów i wież; zaznaczona aleja świeci na żółto **[W]**.

![Kreator przedmiotów](../img/30-item-maker.png)

**Kreator przedmiotów.** Lista wszystkich przedmiotów z cenami po lewej, po prawej otwarty „Long Spear”: suwak ceny, miejsca receptury i suwaki statystyk (zdrowie, atak, moc żywiołu, obrona, szybkość, przyspieszenie …) **[W]**.

![Kreator jednostek](../img/31-unit-maker.png)

**Kreator jednostek.** Lista stworów, wież, Nation Shrine, duchów, bandytów, smoków; otwarty „Ranged Minion” z suwakami procentowymi (zdrowie, atak, obrona, szybkość, zasięg, rozmiar), hitboxem i miejscami na **umiejętności, które jednostka rzuca sama** **[W]**.

![Kreator zestawów](../img/32-loadout-maker.png)

**Kreator zestawów, strona Keystones.** Zakładki (Keystones, Trees, Tree nodes, Shards, Classic runes, Quintessences, Masteries), lista keystone (Elemental Surge, Stoneheart, Tailwind, Fuel the Fire, Chi Rush) i edytor wybranego. Większość pól formularza jest jeszcze pusta. Keystone i runy **[Z: LoL]**, kreator w grze **[W]**.

### 12.9 Podgląd 3D

![Podgląd 3D — tłum](../img/33-view3d-crowd.png)

**Scena testowa renderera.** 24 animowane modele postaci w czerwonych szatach w różnych pozach (jeden leży) na trawie z koniczyną, obok pofalowanej wody. Linia tekstu u góry pokazuje tryb, MSAA, godzinę i liczbę trójkątów (0,40 mln) — test wydajności silnika.

![Podgląd 3D — efekty](../img/34-view3d-fx-showcase.png)

**Pokaz efektów umiejętności.** Siatka wszystkich żywiołów (lód, ogień, woda, ziemia, powietrze, piorun …) w kilku rodzajach: znaki na ziemi, kolce, pociski, tarcze, pierścienie, promienie; na dole postacie rzucające czary. Najlepszy obraz „wyglądu żywiołów” — wciąż placeholder.

![Podgląd 3D — jezioro nocą](../img/35-view3d-night-lake.png)

**Kamera z pierwszej osoby o 20:00.** Ciemne jezioro z pofalowaną wodą, drzewa i wieża na drugim brzegu, trawa z bliska, niebo o zmierzchu. Pokazuje oświetlenie zależne od pory dnia **[W]**.

> **Czego nie ma na zrzutach:** ekranu ustawień „Host a match” (brak automatycznego wejścia — wymaga kliknięcia myszą), prawdziwej walki drużynowej (boty nie spotkały gracza w krótkim teście) i widocznego obiektu komety.

---

## 13. Plany rozwoju

**Elemental MOBA to projekt długoterminowy.** Autor stale dopisuje nowe pomysły (w `SPEC.md` jest już 756 zapisanych wymagań) i testuje grę samodzielnie. Poniżej rzeczy **zaplanowane, ale jeszcze nieobecne w kodzie** (stan 28.11.2026, rundy 46–47 w `SPEC.md`).

### 13.1 Zaplanowane funkcje

| Obszar | Plan | Nr w SPEC |
|---|---|---|
| **Boty** | znacznie inteligentniejsze boty, korzystające ze wszystkich nowych systemów; **poziomy trudności** wybierane per bot jak w lobby LoL | U-752 |
| **Samouczek** | własna mapa samouczka (poza zwykłą listą map), misje i objaśnienia podstaw; samouczek wyboru postaci i zestawu w lobby | U-753 |
| **Kreator postaci** | wybór, z którego systemu gry pochodzą wartości domyślne; zwijane sekcje; płynne obracanie modelu myszą; znacznie więcej rodzajów umiejętności, umiejętności wieloczęściowe, ewolucje, folder własnych typów | U-730…U-734, U-743 |
| Dzielenie się danymi | wysyłanie danych z kreatorów na serwer; pobieranie / synchronizacja bez kasowania własnych plików | U-735 |
| Lobby | przełącznik „pokaż / wycisz wiadomości systemowe” w czacie | U-737 |
| **Jeden system kumulowania** | jedna prosta reguła, co się kumuluje i jak (CC, obrażenia, obszary, buffy): odśwież / przedłuż / dodaj / najsilniejszy wygrywa / nigdy | U-739 |
| Nowe warunki | stany „nie … przez x czasu”: poza walką, bez obrażeń, bez ataku, bez CC | U-740 |
| Więcej części setupu | zachowanie wież, mechanika fontanny, zasady nexusa (Smite działa inaczej niż LoL i Dota), homeguardy, czasy odradzania, historia zachowań stworów | U-742 |
| Ładunki i koszt | koszt przy każdym ładunku albo tylko przy pierwszym | U-746 |
| Przekierowanie pioruna | CD 1 s przy chybieniu, 30 s przy udanym odbiciu | U-751 |
| Po meczu | sprawdzenie wykresów (obecnie mogą nie działać poprawnie) | U-755 |
| Sklep | bardziej intuicyjny, wzorowany na działaniu sklepu LoL | U-745 |
| Kursor myszy | wzorowany na elektrycznej rękawicy z *Legendy Korry* | U-727 |
| Paczka fanowska | dalsze postacie w dobrowolnej paczce fanowskiej (domyślnie wyłączonej) | U-719 |
| **Pełne tłumaczenie na polski** | przedostatnie zadanie | U-756 |
| Przegląd kodu | szukanie błędów, powtórzeń i rzeczy, które tylko kosztują wydajność | U-744 |
| **Reorganizacja kodu** | „absolutnie na końcu”: każda umiejętność i każda postać w czytelnej strukturze plików do ręcznej edycji | U-754 |
| Renderer | cienie (shadow maps) jako następny krok grafiki | — |

### 13.2 Kierunek długoterminowy

1. **Najpierw mechaniki, potem wygląd.** Silnik, zasady i narzędzia mają być kompletne; grafika i dźwięk zostaną wymienione później (paczki zasobów).
2. **Gra jako platforma.** Własne wersje, postacie, mapy, przedmioty i tryby — tworzone w kreatorach i wysyłane przez serwery; w założeniu autora gra ma być „bardziej konfigurowalna niż Minecraft”.
3. **Otwartość.** Otwarty kod (licencja MIT), własny hosting, brak płatnego sklepu.
4. **Jedna gra, wiele zasad.** Rozwijanie sekcji Elemental / League-like / Dota-like / Smite-like tak, aby każdą postać można było przenieść między zasadami.
5. **Kolejność prac** ustalona przez autora: poprawki i nowe systemy → boty z poziomami trudności → samouczek → pełne tłumaczenie → reorganizacja kodu.
