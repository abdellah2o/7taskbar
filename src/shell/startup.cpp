#include "shell/startup.h"

#include <windows.h>

#include <oleauto.h>
#include <taskschd.h>
#define SECURITY_WIN32
#include <security.h>
#include <wrl/client.h>

#include <cstdint>
#include <string>

#include "core/startup_approved.h"
#include "core/startup_task.h"

namespace seventaskbar::startup {
namespace {

using Microsoft::WRL::ComPtr;

constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
// Choix fait dans le Gestionnaire des tâches (voir core/startup_approved.h).
constexpr wchar_t kApprovedKey[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
constexpr wchar_t kValueName[] = L"7taskbar";
// Priorité normale pour le processus : celle d'une tâche, par défaut, est basse.
constexpr int kTaskPriority = 4;

bool Deleted(LSTATUS status) noexcept {
    return status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND;
}

// COM pour la durée d'un appel : les options en ligne de commande l'appellent
// sans COM ; dans la barre, COM est déjà prêt et ceci ne change rien.
class ComScope {
public:
    ComScope() noexcept
        : result_(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE)) {}
    ~ComScope() {
        if (SUCCEEDED(result_)) {
            CoUninitialize();
        }
    }
    ComScope(const ComScope&) = delete;
    ComScope& operator=(const ComScope&) = delete;
    // RPC_E_CHANGED_MODE : COM est déjà prêt dans un autre mode, utilisable.
    bool ok() const noexcept { return SUCCEEDED(result_) || result_ == RPC_E_CHANGED_MODE; }

private:
    HRESULT result_;
};

class Bstr {
public:
    explicit Bstr(const std::wstring& text) noexcept : value_(SysAllocString(text.c_str())) {}
    ~Bstr() { SysFreeString(value_); }
    Bstr(const Bstr&) = delete;
    Bstr& operator=(const Bstr&) = delete;
    operator BSTR() const noexcept { return value_; }
    explicit operator bool() const noexcept { return value_ != nullptr; }

private:
    BSTR value_;
};

// DOMAINE\nom du compte courant.
std::wstring AccountName() {
    std::wstring name(256, L'\0');
    ULONG size = static_cast<ULONG>(name.size());
    if (!GetUserNameExW(NameSamCompatible, name.data(), &size)) {
        return {};
    }
    name.resize(size);
    return name;
}

std::wstring ExecutablePath() {
    std::wstring path(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (length == 0 || length >= path.size()) {
        return {};
    }
    path.resize(length);
    return path;
}

ComPtr<ITaskFolder> RootFolder() noexcept {
    ComPtr<ITaskService> service;
    if (FAILED(CoCreateInstance(CLSID_TaskScheduler, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&service)))) {
        return nullptr;
    }
    VARIANT empty;
    VariantInit(&empty);
    if (FAILED(service->Connect(empty, empty, empty, empty))) {
        return nullptr;
    }
    ComPtr<ITaskFolder> folder;
    const Bstr root(L"\\");
    if (!root || FAILED(service->GetFolder(root, &folder))) {
        return nullptr;
    }
    return folder;
}

enum class TaskState { Missing, Disabled, Enabled, Unknown };

TaskState QueryTask() noexcept {
    try {
        const ComScope com;
        const std::wstring account = AccountName();
        if (!com.ok() || account.empty()) {
            return TaskState::Unknown;
        }
        const ComPtr<ITaskFolder> folder = RootFolder();
        const Bstr name(StartupTaskName(account));
        if (!folder || !name) {
            return TaskState::Unknown;
        }
        ComPtr<IRegisteredTask> task;
        const HRESULT hr = folder->GetTask(name, &task);
        if (hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)) {
            return TaskState::Missing;
        }
        VARIANT_BOOL enabled = VARIANT_FALSE;
        if (FAILED(hr) || FAILED(task->get_Enabled(&enabled))) {
            return TaskState::Unknown;
        }
        return enabled ? TaskState::Enabled : TaskState::Disabled;
    } catch (...) {
        return TaskState::Unknown;
    }
}

// Crée ou remplace la tâche : déclencheur et compte limités à l'utilisateur
// courant (condition pour ne pas demander de droits administrateur), sans
// limite de durée, priorité normale, une seule instance.
bool RegisterTask() noexcept {
    try {
        const ComScope com;
        const std::wstring account = AccountName();
        const std::wstring path = ExecutablePath();
        if (!com.ok() || account.empty() || path.empty()) {
            return false;
        }
        ComPtr<ITaskService> service;
        if (FAILED(CoCreateInstance(CLSID_TaskScheduler, nullptr, CLSCTX_INPROC_SERVER,
                                    IID_PPV_ARGS(&service)))) {
            return false;
        }
        VARIANT empty;
        VariantInit(&empty);
        if (FAILED(service->Connect(empty, empty, empty, empty))) {
            return false;
        }
        ComPtr<ITaskFolder> folder;
        ComPtr<ITaskDefinition> definition;
        const Bstr root(L"\\");
        if (!root || FAILED(service->GetFolder(root, &folder)) ||
            FAILED(service->NewTask(0, &definition))) {
            return false;
        }

        const Bstr user(account);
        const Bstr author(L"7taskbar");
        const Bstr description(
            L"Lance 7taskbar à l'ouverture de session. Réglage : Paramètres de 7taskbar, "
            L"groupe Démarrage.");
        const Bstr noLimit(L"PT0S");
        const Bstr program(path);
        const std::wstring directory = path.substr(0, path.find_last_of(L'\\'));
        const Bstr folderPath(directory);
        const Bstr name(StartupTaskName(account));
        if (!user || !author || !description || !noLimit || !program || !folderPath || !name) {
            return false;
        }

        ComPtr<IRegistrationInfo> info;
        if (SUCCEEDED(definition->get_RegistrationInfo(&info))) {
            info->put_Author(author);
            info->put_Description(description);
        }

        ComPtr<IPrincipal> principal;
        if (FAILED(definition->get_Principal(&principal)) || FAILED(principal->put_UserId(user)) ||
            FAILED(principal->put_LogonType(TASK_LOGON_INTERACTIVE_TOKEN)) ||
            FAILED(principal->put_RunLevel(TASK_RUNLEVEL_LUA))) {
            return false;
        }

        ComPtr<ITaskSettings> settings;
        if (FAILED(definition->get_Settings(&settings)) ||
            FAILED(settings->put_DisallowStartIfOnBatteries(VARIANT_FALSE)) ||
            FAILED(settings->put_StopIfGoingOnBatteries(VARIANT_FALSE)) ||
            FAILED(settings->put_ExecutionTimeLimit(noLimit)) ||
            FAILED(settings->put_Priority(kTaskPriority)) ||
            FAILED(settings->put_MultipleInstances(TASK_INSTANCES_IGNORE_NEW)) ||
            FAILED(settings->put_Enabled(VARIANT_TRUE))) {
            return false;
        }

        ComPtr<ITriggerCollection> triggers;
        ComPtr<ITrigger> trigger;
        ComPtr<ILogonTrigger> logon;
        if (FAILED(definition->get_Triggers(&triggers)) ||
            FAILED(triggers->Create(TASK_TRIGGER_LOGON, &trigger)) ||
            FAILED(trigger.As(&logon)) || FAILED(logon->put_UserId(user))) {
            return false;
        }

        ComPtr<IActionCollection> actions;
        ComPtr<IAction> action;
        ComPtr<IExecAction> exec;
        if (FAILED(definition->get_Actions(&actions)) ||
            FAILED(actions->Create(TASK_ACTION_EXEC, &action)) || FAILED(action.As(&exec)) ||
            FAILED(exec->put_Path(program)) || FAILED(exec->put_WorkingDirectory(folderPath))) {
            return false;
        }

        ComPtr<IRegisteredTask> registered;
        return SUCCEEDED(folder->RegisterTaskDefinition(name, definition.Get(),
                                                        TASK_CREATE_OR_UPDATE, empty, empty,
                                                        TASK_LOGON_INTERACTIVE_TOKEN, empty,
                                                        &registered));
    } catch (...) {
        return false;
    }
}

bool DeleteTask() noexcept {
    try {
        const ComScope com;
        const std::wstring account = AccountName();
        if (!com.ok() || account.empty()) {
            return false;
        }
        const ComPtr<ITaskFolder> folder = RootFolder();
        const Bstr name(StartupTaskName(account));
        if (!folder || !name) {
            return false;
        }
        const HRESULT hr = folder->DeleteTask(name, 0);
        return SUCCEEDED(hr) || hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
    } catch (...) {
        return false;
    }
}

bool RunEntryPresent() noexcept {
    return RegGetValueW(HKEY_CURRENT_USER, kRunKey, kValueName, RRF_RT_REG_SZ, nullptr, nullptr,
                        nullptr) == ERROR_SUCCESS;
}

bool RunEntryApproved() noexcept {
    std::uint8_t approved[64] = {};
    DWORD size = sizeof(approved);
    const LSTATUS status = RegGetValueW(HKEY_CURRENT_USER, kApprovedKey, kValueName,
                                        RRF_RT_REG_BINARY, nullptr, approved, &size);
    if (status != ERROR_SUCCESS) {
        return true;  // pas de choix enregistré (ou illisible) : active
    }
    return StartupApprovedAllows(approved, size);
}

// Retire l'entrée Run et le choix du Gestionnaire des tâches qui s'y rapporte.
bool DeleteRunEntry() noexcept {
    const bool approvedCleared =
        Deleted(RegDeleteKeyValueW(HKEY_CURRENT_USER, kApprovedKey, kValueName));
    return Deleted(RegDeleteKeyValueW(HKEY_CURRENT_USER, kRunKey, kValueName)) &&
           approvedCleared;
}

// Repli : l'ancienne inscription par la clé Run.
bool WriteRunEntry() noexcept {
    if (!Deleted(RegDeleteKeyValueW(HKEY_CURRENT_USER, kApprovedKey, kValueName))) {
        return false;
    }
    try {
        const std::wstring path = ExecutablePath();
        if (path.empty()) {
            return false;
        }
        const std::wstring command = L"\"" + path + L"\"";
        return RegSetKeyValueW(
                   HKEY_CURRENT_USER, kRunKey, kValueName, REG_SZ, command.c_str(),
                   static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t))) ==
               ERROR_SUCCESS;
    } catch (...) {
        return false;
    }
}

}  // namespace

bool IsEnabled() noexcept {
    return QueryTask() == TaskState::Enabled || (RunEntryPresent() && RunEntryApproved());
}

bool SetEnabled(bool enabled) noexcept {
    if (!enabled) {
        const bool task = DeleteTask();
        return DeleteRunEntry() && task;
    }
    if (RegisterTask()) {
        // Une seule inscription : sinon 7taskbar serait lancé deux fois (la
        // seconde instance quitterait aussitôt, mais inutilement).
        return DeleteRunEntry();
    }
    return WriteRunEntry();
}

bool MigrateFromRunKey() noexcept {
    const TaskState task = QueryTask();
    if (task == TaskState::Unknown ||
        !ShouldMigrateRunEntry(task != TaskState::Missing, RunEntryPresent(),
                               RunEntryApproved())) {
        return false;
    }
    return RegisterTask() && DeleteRunEntry();
}

}  // namespace seventaskbar::startup
