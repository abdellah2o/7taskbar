# Consignes pour 7taskbar

## Numéro de version

Tout changement de l'application s'accompagne d'une montée de version, **dans la même branche**, sans attendre que l'utilisateur la demande :

- **X.Y.Z+1** : corrections et petits changements ;
- **X.Y+1.0** : nouvelles fonctionnalités qui changent vraiment l'application ;
- **X+1.0.0** : refonte totale de l'application.

Une seule montée par version publiée : si la version en préparation n'a pas encore de tag, on la garde, ou on la relève au niveau supérieur si le nouveau changement le mérite. Une modification de la documentation ou des outils seuls ne change pas la version.

À mettre à jour ensemble : `project(... VERSION ...)` dans `CMakeLists.txt`, le nom de l'installateur dans `README.md`, et le script d'installation local s'il existe (`local/installateur/installateur.iss`, non versionné).
