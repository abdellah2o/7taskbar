#pragma once

#include <vector>

#include "core/notify_settings.h"

namespace seventaskbar {

// Lit HKCU\Control Panel\NotifyIconSettings (Windows 11, non documenté) : un
// réglage par icône déjà vue par Windows. Les chemins qui commencent par un
// dossier connu ({GUID}\...) sont développés. Liste vide si la clé manque.
std::vector<NotifySetting> ReadNotifySettings();

}  // namespace seventaskbar
