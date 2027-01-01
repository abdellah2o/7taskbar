#pragma once

namespace seventaskbar {

// Le « ding » de Windows 7 au volume en cours, sans attendre la fin. Lu dans le dossier
// de Windows, qui le contient encore : aucun son n'est fourni avec 7taskbar. À défaut, ou
// si l'utilisateur a choisi un autre son, le son par défaut de Windows.
void PlayVolumeSample() noexcept;

}  // namespace seventaskbar
