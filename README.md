# Smooth — Dietcoke audio

Lisseur de crêtes à placer avant le limiteur final, inspiré du concept du Gyraf G21 : rotation de phase automatique,
puis écrêtage doux suréchantillonné avec un seuil incliné selon le mode (Clair : linéaire, Équilibré : rose −3 dB/oct,
Rond : rouge −5 dB/oct). Le grave n'est pas écrêté : il est contenu par un gain anticipé qui varie sur la durée d'un cycle
(sans intermodulation), avec Tight pour raccourcir les queues et des cloches dynamiques sur les notes qui résonnent.

VST3 (Windows, macOS) et AU (macOS), compilés par GitHub Actions : onglet Actions, dernier build, artefacts.

Build local : `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release`
Tests du moteur : `c++ -O2 -std=c++17 -ISource tests/engine_test.cpp -o engine_test && ./engine_test`
