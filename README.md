# Smooth — Dietcoke audio

Lisseur de crêtes à placer avant le limiteur final, inspiré du concept du Gyraf G21 : rotation de phase automatique,
puis écrêtage doux suréchantillonné ×4 au-dessus d'un seuil fixe (le bouton Smooth, en dB sous 0 dBFS), incliné selon
le mode (Clair : linéaire, Équilibré : rose −3 dB/oct, Rond : rouge −5 dB/oct). Sous le seuil, le signal sort intact au
bit près. Le grave n'est pas écrêté : séparé en phase linéaire, il est contenu par un gain anticipé qui varie sur la durée
d'un cycle (sans intermodulation), avec Tight pour raccourcir les queues et des cloches dynamiques sur les notes qui résonnent.

Latence : 10 ms + 64 échantillons (544 à 48 kHz), compensée par le DAW.

VST3 (Windows, macOS) et AU (macOS), compilés par GitHub Actions : onglet Actions, dernier build, artefacts.

Build local : `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release`
Tests du moteur : `c++ -O2 -std=c++17 -ISource tests/engine_test.cpp -o engine_test && ./engine_test`
