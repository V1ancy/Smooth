# Smooth — Dietcoke audio

Lisseur de crêtes à placer avant le limiteur final, d'après le concept du Gyraf G21 : rotation de phase automatique,
puis écrêtage doux suréchantillonné ×4 au-dessus d'un seuil fixe (le bouton Smooth, en dB sous 0 dBFS). Comme sur le
G21, deux choix séparés : le caractère de la courbe (Net et Ferme à coude ; Doux et Rond modélisés sur de vraies diodes, germanium, Schottky et silicium) et la pente du seuil (Blanc, Rose −3 dB/oct,
Rouge −5 dB/oct). Aucune constante de temps. Le coupe-bas de détection (25 ou 35 Hz pour la sub, 60 Hz pour épargner aussi le kick et la 808, 100 Hz pour tout le grave ; 12 dB/oct) laisse propre ce qui est dessous ; sur Off, le grave est écrêté comme le reste. Gain match agit sur le signal en Bypass, jamais sur le son traité.

Latence : 32 échantillons (suréchantillonnage), compensée par le DAW. Manuel : docs/Smooth_Manuel.pdf.

VST3 (Windows, macOS) et AU (macOS), compilés par GitHub Actions : onglet Actions, dernier build, artefacts.

Build local : `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release`
Tests du moteur : `c++ -O2 -std=c++17 -ISource tests/engine_test.cpp -o engine_test && ./engine_test`
