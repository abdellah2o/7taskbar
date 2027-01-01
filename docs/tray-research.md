# Zone de notification : étude de faisabilité

Windows 11 n'offre **aucune API publique** pour héberger la zone de notification d'un autre processus. Essais menés sur Windows 11 build 26300.9974. « Vérifié » désigne ce qui a été essayé sur cette machine ; le reste vient de ce qui est connu des barres alternatives ou relève du raisonnement.

## Ce que contient la zone
1. **Icônes des applications**, déposées avec `Shell_NotifyIcon` (messagerie, lanceurs, utilitaires).
2. **Indicateurs système** (réseau, son, batterie, langue, horloge). Sur Windows 11 ils sont dessinés par la barre native, pas déposés comme les précédents (supposé) : héberger la zone ne les fournirait pas.

## Essais

| Question | Résultat |
|---|---|
| `Win+N` (calendrier, notifications) avec la barre native masquée ? | **Vérifié : s'ouvre** (`ShellExperienceHost`), la barre reste masquée. |
| `Win+A` (réglages rapides : réseau, son, batterie) ? | **Vérifié : s'ouvre** (`ControlCenterWindow`), idem. |
| Lire les icônes par UI Automation (API publique) ? | **Vérifié : impossible barre masquée.** 19 éléments quand elle est visible, 0 quand elle est masquée. |
| Se présenter comme `Shell_TrayWnd` ? | **Vérifié : fonctionne** (détail ci-dessous). |
| Faire remonter la barre native à la demande ? | **Vérifié : `Win+B`** fait remonter une barre en masquage automatique. `Échap` ne la referme pas. |

### Détail de l'essai d'hébergement
Une fenêtre au premier plan, de classe `Shell_TrayWnd`, est trouvée avant la vraie par `FindWindow`. Elle a reçu :
- l'ajout et le retrait d'une icône de test, en `WM_COPYDATA` : `dwData = 1`, 1 484 octets, signature `0x34753423`, puis le code d'opération ;
- un appel `SHAppBarMessage`, en `WM_COPYDATA` avec `dwData = 0` : 64 octets, identiques en 32 et 64 bits ; en 0 la taille (40), en 4 la fenêtre, en 12 le bord, en 16 le rectangle, en 40 le message `ABM_*`, en 56 le processus appelant. La valeur que rend la fenêtre revient telle quelle à l'appelant (relevé sur un bureau Windows séparé, pour `ABM_GETSTATE`, `ABM_GETAUTOHIDEBAR` et `ABM_GETAUTOHIDEBAREX`).

Chaque message a été retransmis à la vraie barre, et les appels ont réussi chez l'appelant. La fenêtre détruite, `FindWindow` retrouve la vraie barre. **Non essayé :** diffusion de `TaskbarCreated`, notifications, clics sur une icône, applications élevées, durée.

## Option A : hôte « miroir »
La barre se présente comme `Shell_TrayWnd`, **copie** les messages d'icônes pour les dessiner, et **retransmet tout** à Windows.

- Pour : seule voie vers les icônes d'applications dans la barre elle-même, au style Windows 7.
- La retransmission garde la zone native à jour : à la fermeture, elle devrait retrouver toutes ses icônes (supposé).
- Pour obtenir les icônes déjà présentes, il faut diffuser `TaskbarCreated` à **toutes** les applications, qui les redéposent. Certaines réagissent mal ou pas du tout (connu des barres alternatives).
- Structures **non documentées** : une mise à jour de Windows peut tout casser.
- La barre intercepte aussi le trafic des AppBar de **toutes** les applications : une erreur de retransmission les affecte.
- D'autres programmes cherchent `Shell_TrayWnd`, dont Open-Shell et 7taskbar lui-même pour masquer la barre native : ils pourraient s'adresser à la nôtre. À éprouver.
- Reste à gérer : versions du protocole, messages de retour des clics, infobulles, `Shell_NotifyIconGetRect`, icônes orphelines, applications élevées.
- Ne fournit pas les indicateurs système.

## Option B : repli intégré
Rien de non documenté dans l'échange avec les applications.
- Indicateurs système dessinés par 7taskbar à partir d'API publiques (son, réseau, batterie) ; un clic ouvre les réglages rapides par `Win+A`.
- Une flèche fait remonter temporairement la barre native (`Win+B`) pour atteindre les icônes d'applications, puis la remasque. *Depuis le 01/01/2027, elle prend la place de la nôtre, sans `Win+B` : [native-taskbar.md](native-taskbar.md).*
- Pour : robuste, peu de code.
- Contre : les icônes d'applications ne sont pas dans la barre. La barre native recouvre la nôtre le temps de l'accès, et sa remise en retrait reste à mettre au point.

## Option C : B par défaut, A en option expérimentale
B est livré d'abord. A est ajouté derrière un drapeau de `config.json`, désactivé par défaut, et ne touche à rien tant qu'il n'est pas activé.

## Option D : zone native uniquement
Aucune zone de notification dans 7taskbar ; seulement la flèche qui fait remonter la barre native.

## Recommandation
**C.** B donne une barre utilisable sans risque pour les autres applications. A est faisable, l'essai le montre, mais son comportement dans la durée n'est pas établi : l'isoler derrière un drapeau permet de l'éprouver sans mettre en jeu l'usage courant.

## Communs à toutes les options
L'horloge s'ouvre sur `Win+N`. « Afficher le bureau » utilise `IShellDispatch4::ToggleDesktop`, documenté.

## Décision
**Option C.** Le repli est actif par défaut ; l'hôte miroir est derrière `experimentalTrayHost`, désactivé.

## Résultats après implémentation
- Format décodé : `u32` signature, `u32` opération, `NOTIFYICONDATAW` au format 32 bits (956 octets), puis un bloc de 520 octets non exploité (la taille d'un chemin, supposé). Total observé : 1 484 octets.
- **Nouveau constat :** les `SHAppBarMessage` d'un **autre** programme passent correctement à travers l'hôte. Ceux de **7taskbar lui-même** répondaient « succès » sans effet : sa barre ne changeait plus la zone de travail. Cause non établie. Correctif : l'hôte recule sous la vraie barre le temps de chacun de nos appels. Un message d'icône arrivant pendant ce bref instant irait directement à Windows et manquerait à l'hôte (raisonnement, non observé).
- `taskkill` ou arrêt forcé : la fenêtre disparaît avec le processus ; vérifié, seule la vraie barre reste.
- **Toutes les applications ne redéposent pas leur icône** à l'activation : deux essais en ont reçu 2 puis 1. Le nombre attendu sur cette machine n'est pas connu.
