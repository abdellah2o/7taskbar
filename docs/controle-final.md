# Contrôle final

À faire à la main : ce sont les points que les essais automatiques n'ont pas couverts. Fermer toute application qui modifie la barre des tâches avant de commencer.

En cas de problème : `Ctrl+Alt+Maj+Q` pour quitter, puis au besoin, depuis le dossier du projet :

```powershell
& ".\build\Release\7taskbar.exe" --restore
```

## 1. Ressemblance avec Windows 7 (à l'œil)
- [ ] Barre, orbe, boutons, bouton actif, effet de pile.
- [ ] Halo : couleur et déplacement avec la souris.
- [ ] Survol d'une appli épinglée non lancée : filets sur les bords, infobulle avec son nom.
- [ ] Animations : ouverture et fermeture d'un bouton, glisser-déposer, miniatures.
- [ ] Délais des miniatures et de l'aperçu (valeurs estimées).

## 2. Usage réel
- [ ] Une journée d'utilisation avec vos applications habituelles.
- [ ] Redémarrage avec « Lancer 7taskbar à l'ouverture de session » coché : la barre arrive vite, les icônes du bureau ne se déplacent pas ; lire la ligne « Lancement » du journal ([demarrage.md](demarrage.md)).
- [ ] Une application lancée en administrateur : bouton, clic, réduction, miniature.
- [ ] Une application du Store : miniature et aperçu.
- [ ] Un dialogue modal (« Enregistrer sous ») : clic sur le bouton de l'application.
- [ ] Une application qui ne répond plus : la barre doit rester réactive.
- [ ] Une application qui clignote (message reçu).
- [ ] Un second bureau virtuel : seules ses fenêtres ont un bouton.
- [ ] Une application web installée (Chrome ou Edge) : bouton distinct, épinglage.
- [ ] Vidéo et jeu en plein écran : la barre passe derrière, revient avec la touche Windows et reste visible pour l'application ouverte depuis le menu, puis redescend au retour au jeu ; elle reste cachée entre deux parties ; elle revient après un Alt+Tab vers une autre application, et à la fermeture du jeu (fermeture non essayée).
- [ ] Fond `"blur"` : une vidéo ou une application protégée (lecteur avec protection) glissée sous la barre ; aspect et fluidité, coût sur la durée.
- [ ] Panneau des miniatures en `"clear"` et en `"openshell"`, et passage d'un bouton à l'autre panneau ouvert.
- [ ] Couleur `"openshell"` : changer la couleur du menu dans Open-Shell pendant que la barre tourne.
- [ ] Bouton Démarrer d'Open-Shell : état « appui ».

## 3. Affichage
- [ ] Changer l'échelle (125 % → 150 % → 125 %) : taille de la barre, netteté des icônes et du texte, miniatures.
- [ ] Changer la résolution.
- [ ] Brancher un second écran si possible : barre sur le principal, rien sur l'autre ; changer d'écran principal.
- [ ] Changer la couleur d'accentuation pendant que la barre tourne.

## 4. Système
- [ ] Gestionnaire des tâches > « Fin de tâche » sur 7taskbar : la barre de Windows doit revenir normale en quelques secondes.
- [ ] Activer « Démarrer avec Windows », fermer la session, la rouvrir : la barre doit apparaître.
- [ ] Éteindre Windows avec la barre active, rallumer, **sans** lancer 7taskbar : la barre de Windows doit être normale. Sinon lancer `--restore` et le signaler.
- [ ] Mise en veille puis reprise.
- [ ] Couper le son, débrancher le réseau, passer sur batterie : indicateurs et infobulles.
- [ ] Brancher un casque : le volume affiché doit suivre en quelques secondes, et aussitôt si la fenêtre du volume est ouverte.
- [ ] Wi-Fi faible, plusieurs cartes Wi-Fi, VPN : barres du signal et infobulle.

## 5. Menus et réglages
- [ ] « Ouvrir config.json » et « Quitter 7taskbar » dans le menu.
- [ ] Maj+clic sur un bouton (nouvelle instance) ; « Réduire » et « Restaurer ».
- [ ] Menu du clic droit sur un bouton (façon Windows 7) : aspect, « Épingler », nom de l'application, à 125 % et sur un second écran.
- [ ] Assez de fenêtres d'une même application pour obtenir la liste au lieu des miniatures.

## 6. Icônes hébergées (expérimental, `"experimentalTrayHost": true`)
- [ ] Vos applications habituelles : icônes présentes, clic gauche, menu au clic droit.
- [ ] Une icône réglée « affichée » dans Paramètres > Personnalisation > Barre des tâches : elle passe dans la barre (et inversement), sans relancer 7taskbar.
- [ ] Panneau de la flèche : aspect, icônes blanches lisibles, icône « barre de Windows ».
- [ ] Des notifications arrivent toujours.
- [ ] Après désactivation, la zone de notification de Windows est complète.

## 7. Volume, calendrier et barre de Windows
Relevés et essais déjà faits : [volets.md](volets.md) et [native-taskbar.md](native-taskbar.md).
- [ ] Volume : curseur, clic maintenu sur la glissière, molette, flèches, « ding » ; M ouvre le mélangeur, Échap et Entrée ferment la fenêtre.
- [ ] Calendrier : mois, année, décennie, retour à aujourd'hui par la date du haut.
- [ ] Clic droit sur le son et sur l'horloge : les panneaux de Windows, sans superposition avec les nôtres.
- [ ] Barre de Windows (icône en bas du panneau de la flèche, ou clic droit sur la flèche) : elle reste jusqu'à « Masquer », quoi qu'on fasse entre-temps.
- [ ] Jeu en plein écran exclusif pendant que la barre de Windows est affichée.
- [ ] Redémarrage de l'Explorateur pendant que la barre de Windows est affichée.
- [ ] Ces fenêtres et le bouton « Masquer » à une échelle autre que 100 %, sur plusieurs écrans, avec un écran tactile.
- [ ] Fortnite entre deux parties : la barre ne doit pas réapparaître. Sinon, allonger `kLeaveMs` (`src/core/geometry.h`).

## 8. À surveiller (anomalies non expliquées)
- [ ] Mémoire après une longue journée (59 Mo au démarrage et 78 après usage, mesurés le 01/01/2027 ; voir [flou.md](flou.md#mémoire)).
- [ ] Infobulles de la zone de droite (réseau, horloge...) : aucune ne s'est affichée lors de 5 essais de suite, puis toutes les suivantes, sans changement (voir `docs/m6.md`). Noter quand cela se produit.
- [ ] Fenêtre des icônes masquées : ne s'est pas ouverte une fois (puis 5 réussites).
