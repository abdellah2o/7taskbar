// Essais du volume quand la sortie audio change, avec de faux appareils : la machine de
// compilation n'a pas de carte son, et aucun réglage réel n'est touché.

#include <windows.h>

#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <propkey.h>
#include <propsys.h>
#include <propvarutil.h>
#include <wrl/client.h>
#include <wrl/implements.h>

#include <functiondiscoverykeys_devpkey.h>

#include <cstdio>
#include <cwchar>
#include <string>
#include <utility>

#include "shell/volume_control.h"

using Microsoft::WRL::ClassicCom;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Make;
using Microsoft::WRL::RuntimeClass;
using Microsoft::WRL::RuntimeClassFlags;
using namespace seventaskbar;

namespace {

int failures = 0;

void Check(bool condition, const char* name) {
    std::printf("%s  %s\n", condition ? "ok   " : "ECHEC", name);
    if (!condition) {
        ++failures;
    }
}

struct Settings {
    float level = 0.0f;
    BOOL muted = FALSE;
    bool present = true;  // débranché : plus aucun appel ne répond
    int writes = 0;
};

class FakeVolume final
    : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IAudioEndpointVolume> {
public:
    explicit FakeVolume(Settings& settings) : s_(settings) {}
    STDMETHODIMP GetMasterVolumeLevelScalar(float* level) override {
        *level = s_.level;
        return Answer();
    }
    STDMETHODIMP SetMasterVolumeLevelScalar(float level, LPCGUID) override {
        s_.level = level;
        ++s_.writes;
        return Answer();
    }
    STDMETHODIMP GetMute(BOOL* muted) override {
        *muted = s_.muted;
        return Answer();
    }
    STDMETHODIMP SetMute(BOOL muted, LPCGUID) override {
        s_.muted = muted;
        return Answer();
    }
    // Le reste ne sert pas à 7taskbar.
    STDMETHODIMP RegisterControlChangeNotify(IAudioEndpointVolumeCallback*) override { return E_NOTIMPL; }
    STDMETHODIMP UnregisterControlChangeNotify(IAudioEndpointVolumeCallback*) override { return E_NOTIMPL; }
    STDMETHODIMP GetChannelCount(UINT*) override { return E_NOTIMPL; }
    STDMETHODIMP SetMasterVolumeLevel(float, LPCGUID) override { return E_NOTIMPL; }
    STDMETHODIMP GetMasterVolumeLevel(float*) override { return E_NOTIMPL; }
    STDMETHODIMP SetChannelVolumeLevel(UINT, float, LPCGUID) override { return E_NOTIMPL; }
    STDMETHODIMP SetChannelVolumeLevelScalar(UINT, float, LPCGUID) override { return E_NOTIMPL; }
    STDMETHODIMP GetChannelVolumeLevel(UINT, float*) override { return E_NOTIMPL; }
    STDMETHODIMP GetChannelVolumeLevelScalar(UINT, float*) override { return E_NOTIMPL; }
    STDMETHODIMP GetVolumeStepInfo(UINT*, UINT*) override { return E_NOTIMPL; }
    STDMETHODIMP VolumeStepUp(LPCGUID) override { return E_NOTIMPL; }
    STDMETHODIMP VolumeStepDown(LPCGUID) override { return E_NOTIMPL; }
    STDMETHODIMP QueryHardwareSupport(DWORD*) override { return E_NOTIMPL; }
    STDMETHODIMP GetVolumeRange(float*, float*, float*) override { return E_NOTIMPL; }

private:
    HRESULT Answer() const { return s_.present ? S_OK : AUDCLNT_E_DEVICE_INVALIDATED; }
    static constexpr HRESULT AUDCLNT_E_DEVICE_INVALIDATED = static_cast<HRESULT>(0x88890004);
    Settings& s_;
};

class FakeDevice final : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IMMDevice> {
public:
    FakeDevice(std::wstring id, std::wstring name, Settings& settings)
        : id_(std::move(id)), name_(std::move(name)), s_(settings) {}
    STDMETHODIMP Activate(REFIID iid, DWORD, PROPVARIANT*, void** object) override {
        *object = nullptr;
        if (iid != __uuidof(IAudioEndpointVolume)) {
            return E_NOINTERFACE;  // pas de mesure du niveau : ce n'est pas un échec
        }
        ++activations;
        return Make<FakeVolume>(s_).CopyTo(reinterpret_cast<IAudioEndpointVolume**>(object));
    }
    STDMETHODIMP OpenPropertyStore(DWORD, IPropertyStore** store) override {
        ComPtr<IPropertyStore> memory;
        PROPVARIANT label;
        HRESULT result = PSCreateMemoryPropertyStore(IID_PPV_ARGS(&memory));
        if (SUCCEEDED(result)) {
            result = InitPropVariantFromString(name_.c_str(), &label);
        }
        if (SUCCEEDED(result)) {
            result = memory->SetValue(PKEY_Device_FriendlyName, label);
            PropVariantClear(&label);
        }
        return SUCCEEDED(result) ? memory.CopyTo(store) : result;
    }
    STDMETHODIMP GetId(LPWSTR* id) override {
        const std::size_t bytes = (id_.size() + 1) * sizeof(wchar_t);
        *id = static_cast<LPWSTR>(CoTaskMemAlloc(bytes));
        if (!*id) {
            return E_OUTOFMEMORY;
        }
        std::wmemcpy(*id, id_.c_str(), id_.size() + 1);
        return S_OK;
    }
    STDMETHODIMP GetState(DWORD*) override { return E_NOTIMPL; }

    int activations = 0;

private:
    std::wstring id_;
    std::wstring name_;
    Settings& s_;
};

class FakeDevices final
    : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IMMDeviceEnumerator> {
public:
    STDMETHODIMP GetDefaultAudioEndpoint(EDataFlow, ERole, IMMDevice** device) override {
        *device = nullptr;
        return current ? current.CopyTo(device) : E_FAIL;
    }
    STDMETHODIMP EnumAudioEndpoints(EDataFlow, DWORD, IMMDeviceCollection**) override { return E_NOTIMPL; }
    STDMETHODIMP GetDevice(LPCWSTR, IMMDevice**) override { return E_NOTIMPL; }
    STDMETHODIMP RegisterEndpointNotificationCallback(IMMNotificationClient*) override { return E_NOTIMPL; }
    STDMETHODIMP UnregisterEndpointNotificationCallback(IMMNotificationClient*) override { return E_NOTIMPL; }

    ComPtr<IMMDevice> current;  // sortie par défaut, ou aucune
};

using Output = VolumeControl::Output;

void HeadphoneTests() {
    Settings speakers{0.14f, FALSE};
    Settings headphones{0.54f, TRUE};
    const auto speaker = Make<FakeDevice>(L"{a}", L"Speaker (Realtek(R) Audio)", speakers);
    const auto headphone = Make<FakeDevice>(L"{b}", L"Headphone (Realtek(R) Audio)", headphones);
    const auto devices = Make<FakeDevices>();
    devices->current = speaker;

    VolumeControl control(devices);
    VolumeControl::State state;
    Check(control.Open() && control.Read(state) && state.volume == 14 && !state.muted &&
              control.name() == L"Speaker (Realtek(R) Audio)",
          "ouverte sur les haut-parleurs");
    Check(control.Follow() == Output::Same && speaker->activations == 1,
          "meme sortie : rien n'est repris");

    // Casque branché : les haut-parleurs restent là et répondent toujours.
    devices->current = headphone;
    Check(control.Read(state) && state.volume == 14, "l'ancienne sortie repond encore");
    Check(control.Follow() == Output::Switched && control.Read(state) && state.volume == 54 &&
              state.muted && control.name() == L"Headphone (Realtek(R) Audio)",
          "casque branche : son volume et son nom");
    Check(control.SetVolume(30) && headphones.level == 0.30f && speakers.writes == 0,
          "le reglage va au casque, pas aux haut-parleurs");

    // Casque débranché : l'appareil ne répond plus.
    headphones.present = false;
    devices->current = speaker;
    Check(!control.Read(state), "casque debranche : il ne repond plus");
    Check(control.Follow() == Output::Switched && control.Read(state) && state.volume == 14 &&
              !state.muted,
          "retour aux haut-parleurs");
}

void NoOutputTests() {
    Settings speakers{0.14f, FALSE};
    const auto speaker = Make<FakeDevice>(L"{a}", L"Speaker", speakers);
    const auto devices = Make<FakeDevices>();
    VolumeControl control(devices);
    VolumeControl::State state;
    Check(!control.Open() && !control.Read(state) && !control.SetVolume(50), "aucune sortie");
    Check(control.Follow() == Output::None, "toujours aucune");
    devices->current = speaker;
    Check(control.Follow() == Output::Switched && control.Read(state) && state.volume == 14,
          "une sortie apparait");
    // Aucune sortie par défaut un court instant, l'appareil répond encore.
    devices->current = nullptr;
    Check(control.Follow() == Output::None && control.Read(state), "absence passagere");
    devices->current = speaker;
    Check(control.Follow() == Output::Same, "la meme revient");
    // Même appareil, connexion perdue (pilote relancé) : il est repris.
    speakers.present = false;
    Check(!control.Read(state), "connexion perdue");
    speakers.present = true;
    Check(control.Follow() == Output::Switched && control.Read(state), "meme sortie reprise");
}

}  // namespace

int main() {
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {
        return 2;
    }
    HeadphoneTests();
    NoOutputTests();
    std::printf("%d échec(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
