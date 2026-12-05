# Utiliser ce dépôt avec Claude

## Claude Code (VS Code / terminal)
Lit `CLAUDE.md` automatiquement. Exemples de demandes :
- « Écris la fiche `docs/games/<nom>.md` à partir de mon idée, puis implémente le jeu et teste-le avec `--headless`. »

## Claude normal (claude.ai, projet)
Colle (ou ajoute au projet) : `CLAUDE.md`, `docs/architecture.md`, `docs/games/_MODELE.md` et le `.h` de `lib/PixelCore/IGame.h`.
Prompt type :
> Voici l'architecture de mon jeu LED 128×128 et le modèle de fiche. Aide-moi à concevoir un jeu où <idée>. Remplis le modèle `_MODELE.md`, puis donne-moi la classe `IGame` correspondante.

Colle ensuite le résultat dans `docs/games/` et `lib/Games/`, ou demande à Claude Code de le faire.
