# LEGO Betlém

**Pohyblivý LEGO betlém s časovanými ukázkami, dary přes QR platbu a osvětlením.**

[English](README.md) · [Příručka správce](docs/08-prvni-spusteni-wifi-a-test-plateb.md)

![Panoramatický pohled na celý LEGO betlém](docs/images/betlem.jpg)

## Jak Betlém funguje

LEGO Betlém rozhýbává vesnici postavenou z kostek. Původní Arduino Mega, jeho
firmware, LCD i motory zůstávají v provozu. ESP32-S3 spíná napájení této jednotky
přes relé a přidává místní webové ovládání. Po zapnutí Arduino Mega vykonává
původní sekvence pohybu motorů.

- **Ukázky.** Betlém lze spustit ručně z webu nebo automaticky v nastavené minutě
  každé hodiny během provozní doby.
- **Dary přes QR platbu.** Návštěvníci mohou přispět pomocí QR platby. ESP32-S3
  sleduje příchozí platby přes Fio API a po přijetí daru v provozní době může
  Betlém spustit.
- **Osvětlení.** Až 18 kanálů má samostatný denní rozvrh. Jednotlivá světla mají
  nastavitelné efekty a dají se samostatně vyzkoušet.

## Kdo za Betlémem stojí

LEGO betlém vytvořil **Petr Sedlář**. **Jakub Andrysek** rozšiřuje jeho technické
zajištění a navazuje na původní řízení osmi motorů od **Tyfozy**.
[Původní projekt na blogu Tyfoza](https://tyfoza.github.io/posts/2022/12/ovladani-osmi-dc-motoru-zaroven/)

## Detaily betlému

| Stáj s jesličkami a postavami | Domy a postavy ve vesnici |
| :---: | :---: |
| <img src="docs/images/hlavni.jpg" width="320" alt="Stáj s jesličkami a postavami z kostek LEGO"> | <img src="docs/images/blok.jpg" width="320" alt="Domy a postavy ve vesnici z kostek LEGO"> |
