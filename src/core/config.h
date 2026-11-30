#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/pin.h"

namespace seventaskbar {

// Contenu de config.json. Les longueurs sont en unités indépendantes du DPI.
struct Config {
    int barHeight = 40;       // 30 à 80
    int iconSize = 28;        // 16 à 48
    int startZoneWidth = 56;  // 0 à 200 ; 0 masque le bouton Démarrer
    // "startButton": "auto" reprend l'image du bouton personnalisé d'Open-Shell
    // s'il y en a une ; "orb" garde toujours l'orbe interne.
    bool openShellButton = true;
    std::optional<std::uint32_t> color;  // 0xRRGGBB ; absent : couleur de Windows
    // "color": "openshell" : couleur du menu Démarrer choisie dans Open-Shell.
    bool openShellColor = false;
    // Fond de la barre : flou derrière elle, ou transparence nette.
    bool blur = true;      // "backdrop": "blur" ou "clear"
    int barOpacity = 60;   // 0 à 100 : teinte, ombre et reflet ; 100 = verre Aero
    // Flou calculé sur l'image du fond d'écran : écart type en unités, 0 = net.
    int blurRadius = 4;    // 0 à 64
    // Petites icônes (24 au plus) suivies du titre de la fenêtre.
    bool labels = false;
    bool thumbnails = true;  // miniatures au survol
    bool aeroPeek = true;    // aperçu au survol d'une miniature ou du bureau
    bool systemIcons = true;  // son, réseau, batterie
    // Héberge les icônes des applications. Non documenté : désactivé par défaut.
    bool experimentalTrayHost = false;
    int trayVisibleIcons = 4;  // 0 à 20 ; les autres derrière la flèche
    std::vector<Pin> pins;

    friend bool operator==(const Config&, const Config&) = default;
};

// Renvoie nullopt si le texte n'est pas un objet JSON (les commentaires sont
// admis). Une valeur d'un mauvais type est ignorée, un nombre hors bornes est
// ramené dans les bornes, une épingle impossible à lancer est écartée.
std::optional<Config> ParseConfig(std::string_view utf8) noexcept;

// Remplace les épingles de `existing` en gardant les autres clés. Un texte vide
// part de la configuration par défaut. Renvoie nullopt si `existing` n'est pas
// un objet JSON, pour ne jamais écraser un fichier que l'on ne comprend pas.
// Les commentaires ne sont pas conservés.
std::optional<std::string> ReplacePins(std::string_view existing,
                                       const std::vector<Pin>& pins) noexcept;

// Remplace toutes les clés de réglage par celles de `settings`, en gardant les
// épingles, les clés inconnues et l'ordre des clés existantes. Un texte vide
// part de la configuration par défaut. Renvoie nullopt si `existing` n'est pas
// un objet JSON. Les commentaires ne sont pas conservés.
std::optional<std::string> ReplaceSettings(std::string_view existing,
                                           const Config& settings) noexcept;

// "auto", "openshell" ou "#RRGGBB".
std::string ColorSetting(const Config& config);

std::string DefaultConfigText();

}  // namespace seventaskbar
