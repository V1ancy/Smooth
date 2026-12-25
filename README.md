# Smooth — Dietcoke audio

Lisseur de crêtes à placer avant le limiteur final, calé sur des enregistrements d'un vrai Gyraf G21 : écrêtage doux suréchantillonné ×4 au-dessus d'un seuil fixe (le bouton Smooth, en dB sous 0 dBFS). Comme sur le
G21, deux choix séparés : le caractère de la courbe (Net et Ferme à coude ; Doux et Rond modélisés sur de vraies diodes, germanium, Schottky et silicium) et la pente du seuil (Blanc, Rose −1 dB/oct,
Rouge −2 dB/oct). Seule la partie retirée des crêtes est décalée en phase, légèrement ; aucun filtre sur le signal direct. Aucune constante de temps. Le bouton Grave (−12 à +6 dB) dose la part du grave dans l'écrêtage : protégé à gauche, écrêté comme le reste à 0, poussé à droite. Gain match agit sur le signal en Bypass, jamais sur le son traité.

Latence : 32 échantillons (suréchantillonnage), compensée par le DAW. Manuel : docs/Smooth_Manuel.pdf.

## Télécharger

Dernière version vérifiée (liens fixes) : [Smooth Windows](https://github.com/V1ancy/Smooth/releases/latest/download/Smooth-Windows.zip), [Smooth Mac](https://github.com/V1ancy/Smooth/releases/latest/download/Smooth-Mac.zip), [manuel](https://github.com/V1ancy/Smooth/releases/latest/download/Smooth_Manuel.pdf).

## Build

Build local : `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release`
Tests du moteur : `c++ -O2 -std=c++17 -ISource tests/engine_test.cpp -o engine_test && ./engine_test`
