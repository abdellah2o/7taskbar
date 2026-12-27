# Consignes pour 7taskbar

## Façon de procéder

1. L'utilisateur donne sa liste d'idées. La trier en corrections et fonctionnalités, et poser les questions avant de coder s'il y a un vrai choix à faire.
2. Une branche par sujet (`fix/…` ou `feature/…`) : code, tests, note dans `docs/`, commit, push, CI verte, puis fusion `--no-ff` dans `dev`. Le numéro de version ne bouge pas.
3. L'utilisateur essaie la build de `dev` ; ce qui ne va pas est corrigé avant la sortie.
4. Publier seulement quand l'utilisateur le demande (voir ci-dessous).

## Numéro de version

Le numéro change **au moment de publier**, pas à chaque correction. Les changements s'accumulent sur `dev` sans toucher au numéro. Quand l'utilisateur demande de publier, choisir le numéro d'après **le plus gros changement du lot** depuis le dernier tag, sans attendre qu'il le rappelle :

- **X.Y.Z+1** : corrections et petits changements ;
- **X.Y+1.0** : nouvelles fonctionnalités qui changent vraiment l'application ;
- **X+1.0.0** : refonte totale de l'application.

Dix corrections publiées ensemble donnent donc une seule montée.

À la publication :

1. commit « Version X.Y.Z » qui met à jour ensemble `project(... VERSION ...)` dans `CMakeLists.txt`, le nom de l'installateur dans `README.md`, et le script d'installation local s'il existe (`local/installateur/installateur.iss`, non versionné) ;
2. fusion dans `dev` puis `main`, CI verte sur les deux ;
3. tag `vX.Y.Z` sur `main`, puis release avec l'installateur ;
4. installation sur le PC de l'utilisateur.
