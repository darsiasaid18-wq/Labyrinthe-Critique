# Labyrith Critique — Vrai ou IA ?

Prototype interactif de labyrinthe couplé à une mécanique **« Flag the AI »** pour évaluer l'esprit critique face aux images générées par IA (SAÉ — L2 Informatique, Université de La Réunion).

## Fonctionnalités
- **Génération & portes en C (`labyrinthe.c`)** : génération de labyrinthe parfait (DFS), calcul du chemin vers la sortie (BFS) et placement des portes le long du parcours via l'endpoint `/maze`[cite: 1, 4].
- **Interface & mécaniques (`index.html`)** : déplacements clavier (`Flèches` / `ZQSD` / `WASD`) et pavé directionnel, épreuves en deux étapes (choix de l'image IA puis clic sur la zone suspecte), brouillard de guerre à visibilité limitée et gain de visibilité lors des bonnes réponses[cite: 1, 3, 5].
- **Atelier de test intégré** : personnalisation visuelle en direct, révélation debug des portes / du chemin BFS et test rapide d'épreuve[cite: 3].

## Compilation et lancement
1. Compiler et lancer le serveur C :
   ```bash
   gcc labyrinthe.c -Wall -Wextra -o labyrinthe && ./labyrinthe