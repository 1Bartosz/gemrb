# CLAUDE.md: engine/ (fork GemRB dla Icewind Dale 5e)

To jest submoduł głównego repo IWD 5e: publiczny fork
[1Bartosz/gemrb](https://github.com/1Bartosz/gemrb), gałąź **`iwd5e`**, utworzona od upstream `v0.9.5`.
Zasady z głównego `CLAUDE.md` (katalog wyżej) obowiązują także tutaj. Ten plik dodaje zasady lokalne.

## Zanim zaczniesz
- Przeczytaj `../docs/ENGINE-NOTES.md`: build na Windows, pułapki, rozpoznanie zasad 3e i miejsca,
  w które wpina się flaga 5e.
- Mechanikę implementuj tylko według `../docs/RULES-5E.md` (zasada 5). Jeśli spec czegoś nie
  rozstrzyga, pytaj.

## Zasady zmian w kodzie
1. **Wszystko, co 5e, jest za flagą gry.** Z wyłączoną flagą silnik działa jak upstream (zasada 3).
   Nazwę i mechanizm flagi ustala Faza 3 (propozycja w `ENGINE-NOTES.md`: `5eRules` w `gemrb.ini`).
2. **Nowa logika idzie do nowych plików** (np. `gemrb/core/Rules5e.{h,cpp}`), a z kodu upstream tylko
   ją wywołujesz.
3. **Każda zmiana w istniejącym kodzie upstream** dostaje komentarz `// IWD5E: <dlaczego>` przy zmienionym
   miejscu oraz wpis w sekcji „Zmiany w kodzie upstream” w `../docs/ENGINE-NOTES.md`. Zmian jest jak
   najmniej, żeby merge z upstreamu był prosty.
4. **Nie ruszaj gałęzi IWD2 (`third`, `GFFlags::RULES_3ED`) poza mechaniką.** Dialogi, drzwi, skrypty
   i mapy zostają bez zmian (zob. `ENGINE-NOTES.md`).
5. **Nowa mechanika = test** (gtest w `gemrb/tests/`, uruchamiany przez `ctest`).
6. **Styl upstream:** „w razie wątpliwości naśladuj istniejącą funkcję lub plik” (`CONTRIBUTING.md`),
   formatowanie według `.clang-format` (taby, szerokość wcięcia 8, bez limitu długości wiersza).
   Upstream wymusza clang-format ≥ 17 hookiem `admin/pre-commit`. Ani clang-format, ani hook nie są
   tu jeszcze zainstalowane. Ich instalacja wymaga zgody (zasada 8).
7. **Identyfikatory i komentarze po angielsku.**

## Budowanie i testy
Z katalogu głównego repo (`..`), szczegóły w `../docs/TESTING.md`:
```powershell
uv run python tools/check.py --engine   # konfiguracja, build RelWithDebInfo do build/engine-rel, ctest
```
- Do uruchomienia gry z drzewa builda potrzebne jest `PYTHONHOME`. Bez niego Python pada przy starcie,
  a proces wisi bez okna (zob. `ENGINE-NOTES.md`).
- Znane niepowodzenia testów na Windows (`VFSTest.MakeDirectories`, `VFSTest.RemoveDirectoryW`) skrypt
  akceptuje tylko po nazwie. Nowy nieudany test oznacza błąd.

## Git: dwa repozytoria
- Pracuj na gałęzi **`iwd5e`**, nigdy na `master`. `master` forka zostaje czystą kopią upstreamu.
- Prefiks commitów tutaj: `engine:` (jak w głównym repo).
- Zmiana w silniku to **dwa commity**: najpierw tutaj (na `iwd5e`, z pushem do forka), potem w głównym
  repo przesunięcie wskaźnika submodułu (`git add engine`). Bez pusha forka wskaźnik w głównym repo
  wskazywałby commit, którego nikt inny nie pobierze.
- Aktualizacja z upstreamu: `git fetch upstream` i merge wybranego wydania lub `upstream/master`
  do `iwd5e`. Przed merge'em przejrzyj zmiany w miejscach oznaczonych `// IWD5E:`.
- Commit, push i merge z upstreamu tylko na wyraźne polecenie (zasada 8).
