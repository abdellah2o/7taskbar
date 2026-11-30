# Masquer la barre native de Windows 11

## Options étudiées

| Méthode | Pour | Contre |
|---|---|---|
| Masquage automatique seul (`ABM_SETSTATE`) | API documentée, libère la zone de travail | La barre peut resurgir au bord bas, par-dessus la nôtre |
| Masquage de `Shell_TrayWnd` seul (`ShowWindow`) | Aucun réglage modifié | La zone réservée par la barre native risque de rester, et l'Explorateur peut la réafficher |
| **Les deux (retenu)** | Zone de travail libérée et barre invisible | Deux états à restaurer |

Les deux premières lignes reposent sur le comportement attendu : seule la méthode retenue a été essayée.

## Mise en œuvre
1. L'état d'origine (`ABM_GETSTATE`) est écrit dans `%LOCALAPPDATA%\7taskbar\native-taskbar.state` **avant** toute modification. Sans cette écriture, rien n'est modifié.
2. Un état déjà présent n'est jamais écrasé : il vient d'une session qui n'a pas restauré.
3. Masquage automatique activé, puis `Shell_TrayWnd` et `Shell_SecondaryTrayWnd` masquées.
4. L'Explorateur réaffiche parfois sa barre, surtout juste après le changement d'état. Un contrôle la remasque toutes les 50 ms pendant les 100 premiers tics, puis toutes les 500 ms. Un bref réaffichage au démarrage reste possible.

La restauration retire d'abord notre AppBar, réaffiche les fenêtres, rétablit l'état, puis supprime le fichier uniquement si `ABM_GETSTATE` confirme la valeur.

## Filets de restauration

| Situation | Qui restaure |
|---|---|
| Fermeture normale, menu, Ctrl+Alt+Maj+Q | la barre |
| Fin de session Windows | la barre (`WM_ENDSESSION`) |
| Crash ou arrêt forcé de la barre | le processus de surveillance (`7taskbar.exe --watchdog`) |
| Les deux processus arrêtés, coupure de courant | `7taskbar.exe --restore`, ou le prochain lancement suivi d'une fermeture |

Le processus de surveillance est préféré à un gestionnaire d'exceptions dans le processus : il couvre aussi les arrêts forcés et n'exécute rien dans un processus corrompu. La barre ne démarre pas si la surveillance ne démarre pas.

**Limite :** `taskkill /IM 7taskbar.exe /F` arrête les deux processus d'un coup. Il faut alors lancer `--restore`.

Si le processus de surveillance est arrêté seul, il n'est pas relancé.

## Réglage périmé après un plantage de l'Explorateur
Windows n'enregistre pas immédiatement le réglage de masquage automatique. Constaté en M7 :
- après une restauration réussie, le réglage courant était « toujours visible », alors que le registre contenait encore « masquage automatique » ;
- après des arrêts forcés de l'Explorateur pendant les essais, la barre s'est retrouvée en masquage automatique alors que 7taskbar avait été fermé ;
- un arrêt **propre** de l'Explorateur a remis le registre à jour.

Conséquence : après avoir utilisé 7taskbar, un plantage de l'Explorateur peut ramener la barre en masquage automatique. L'enregistrement normal à la fermeture de session devrait l'éviter au redémarrage de Windows (supposé).

**Correction :** 7taskbar conserve le dernier réglage d'origine (`native-taskbar.last`). `7taskbar.exe --restore` le réapplique par l'API officielle. Cela vaut seulement quand **vous** lancez cette commande. Si vous avez choisi le masquage automatique après votre dernière session 7taskbar, elle le désactivera. Le registre n'est jamais écrit par 7taskbar.

Vérifié : fermeture, masquage automatique réactivé à la main pour imiter ce cas, puis `--restore` : le réglage d'origine est revenu.

## Dernier recours, sans 7taskbar
Redémarrer « Explorateur Windows » dans le Gestionnaire des tâches réaffiche la barre. Si elle reste en masquage automatique : Paramètres > Personnalisation > Barre des tâches > Comportements.
