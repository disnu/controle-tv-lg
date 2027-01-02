// ==WindhawkMod==
// @id              controle-tv-lg
// @name            Controle da TV LG no PC
// @description     O controle da TV LG (com root) vira mouse e microfone do PC ligado no HDMI
// @version         1.2
// @author          Feito em casa
// @include         explorer.exe
// @architecture    x86-64
// @compilerOptions -lgdi32 -lgdiplus -lshell32 -luser32 -ladvapi32 -lws2_32 -lole32 -lwinmm
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
# Controle da TV LG no PC

Com a TV na entrada HDMI do PC e a imagem só nela, o controle da TV faz o que está abaixo. Cada função tem uma chave nos ajustes: desligada, o botão volta a ser da TV.

- **Amarelo**, ou segurar OK por 1,5 segundo: liga e desliga o mouse.
- **Com o mouse ligado**: ponteiro, OK para clicar, azul para o botão direito, rodinha, setas, números, Voltar (Esc) e play/pause.
- **Botão de microfone**: segure para falar. O mouse desliga, e volta com o amarelo.
- **Volume e mudo**: mexem no volume do Windows, mesmo com o mouse desligado.
- **Verde e vermelho**: jogam a imagem para a TV e de volta aos monitores. Precisam do mod "TV no HDMI".

O mouse do controle desliga sozinho quando você mexe no mouse de verdade ou deixa o controle parado.

Precisa de uma TV LG com root, do programa da pasta `tv` instalado nela e da chave SSH em `~/.ssh/lgtv`. O microfone precisa do VB-Cable.
*/
// ==/WindhawkModReadme==

// ==WindhawkModSettings==
/*
- ipTv: ""
  $name: IP da TV
- nomeTv: LG TV
  $name: Começo do nome da TV
  $description: Como o Windows chama a TV (Configurações > Tela > Exibição avançada)
- minutos: 2
  $name: Minutos parado até o mouse desligar sozinho
  $description: 0 para nunca desligar
- usar:
  - mouse: true
    $name: Mouse (botão amarelo)
  - segurarOk: true
    $name: Segurar OK por 1,5 segundo também liga o mouse
  - direito: true
    $name: Azul é o botão direito do mouse
  - cores: true
    $name: Verde joga a imagem na TV e vermelho volta aos monitores
    $description: Precisa do mod "TV no HDMI"
  - volume: false
    $name: Volume e mudo mexem no volume do Windows
    $description: Desligado, mexem no volume da TV
  - microfone: false
    $name: Microfone do controle
    $description: Precisa do VB-Cable. O microfone padrão do Windows passa a ser o "CABLE Output"
  $name: O que o controle faz no PC
  $description: Desligado, o botão continua sendo da TV
*/
// ==/WindhawkModSettings==

#include <winsock2.h>
#include <windows.h>
#include <ws2tcpip.h>
#include <shellapi.h>
#include <gdiplus.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <audiopolicy.h>
#include <mmsystem.h>
#include <algorithm>
#include <string>
#include <vector>

constexpr UINT WM_SAIR = WM_APP + 2, WM_AVISO = WM_APP + 3, WM_REDE = WM_APP + 4, WM_FISICO = WM_APP + 5, WM_FIM = WM_APP + 6;
constexpr UINT T_ESTADO = 2, T_AVISO = 4, T_REDE = 5;

struct Config {
    std::vector<DISPLAYCONFIG_PATH_INFO> p;
    std::vector<DISPLAYCONFIG_MODE_INFO> m;
};

std::wstring g_nomeTv = L"LG TV";
HANDLE g_thread;
HWND g_wnd;
bool g_ligado;  // a imagem esta so na TV

bool Ler(UINT32 quais, Config& c) {
    for (int i = 0; i < 5; i++) {
        UINT32 np, nm;
        if (GetDisplayConfigBufferSizes(quais, &np, &nm) != ERROR_SUCCESS) return false;
        c.p.resize(np);
        c.m.resize(nm);
        LONG r = QueryDisplayConfig(quais, &np, c.p.data(), &nm, c.m.data(), nullptr);
        if (r == ERROR_SUCCESS) {
            c.p.resize(np);
            c.m.resize(nm);
            return true;
        }
        if (r != ERROR_INSUFFICIENT_BUFFER) return false;
    }
    return false;
}

bool EhTv(const DISPLAYCONFIG_PATH_INFO& p) {
    DISPLAYCONFIG_TARGET_DEVICE_NAME n{};
    n.header = {DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME, sizeof(n), p.targetInfo.adapterId, p.targetInfo.id};
    if (DisplayConfigGetDeviceInfo(&n.header) != ERROR_SUCCESS) return false;
    return !g_nomeTv.empty() && _wcsnicmp(n.monitorFriendlyDeviceName, g_nomeTv.c_str(), g_nomeTv.size()) == 0;
}

bool SoTvAtiva() {
    Config c;
    if (!Ler(QDC_ONLY_ACTIVE_PATHS, c) || c.p.empty()) return false;
    for (auto& p : c.p)
        if (!EhTv(p)) return false;
    return true;
}

// ---------------------------------------------------------------- controle da TV como mouse
// Quem escuta o controle e a TV (controle-pc). Segurar OK por 1,5 s ativa o mouse: so entao o PC abre um ssh para ler
// os movimentos e a voz, e ele termina quando o mouse e desativado. Nenhuma porta fica aberta no PC.
struct Evento {  // input_event do Linux de 32 bits
    UINT32 seg, usec;
    UINT16 tipo, cod;
    INT32 val;
};
static_assert(sizeof(Evento) == 16);

HANDLE g_threadCtl, g_pararCtl;
std::wstring g_ipTv;
int g_minutos;
std::string g_usar;  // uma letra para cada funcao ligada: a TV so entrega ao PC os botoes delas

void Mandar(INPUT i) { SendInput(1, &i, sizeof(i)); }

void Mouse(DWORD f, DWORD dado = 0, LONG x = 0, LONG y = 0) {
    INPUT i{INPUT_MOUSE};
    i.mi.dx = x;
    i.mi.dy = y;
    i.mi.mouseData = dado;
    i.mi.dwFlags = f;
    Mandar(i);
}

void Tecla(WORD vk, bool solta) {
    INPUT i{INPUT_KEYBOARD};
    i.ki.wVk = vk;
    i.ki.wScan = (WORD)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    bool ext = vk == VK_LEFT || vk == VK_RIGHT || vk == VK_UP || vk == VK_DOWN || vk == VK_MEDIA_PLAY_PAUSE || vk == VK_MEDIA_STOP || (vk >= VK_VOLUME_MUTE && vk <= VK_VOLUME_UP);
    i.ki.dwFlags = (solta ? KEYEVENTF_KEYUP : 0) | (ext ? KEYEVENTF_EXTENDEDKEY : 0);
    Mandar(i);
}

WORD Traduzir(UINT16 c) {
    if (c >= 2 && c <= 11) return c == 11 ? L'0' : (WORD)(L'1' + c - 2);  // numeros
    switch (c) {
        case 103: return VK_UP;
        case 108: return VK_DOWN;
        case 105: return VK_LEFT;
        case 106: return VK_RIGHT;
        case 1: case 158: case 412: return VK_ESCAPE;
        case 119: case 164: case 201: case 207: return VK_MEDIA_PLAY_PAUSE;
        case 128: case 166: return VK_MEDIA_STOP;
    }
    return 0;
}

struct Ponte {
    LONG x = 0, y = 0;
    bool moveu = false, ponteiro = true, clique = false, direito = false, firme = false;
    WORD ok = 0, presa = 0;
    LONG ax = 0, ay = 0;
    ULONGLONG at = 0;

    void Soltar() {
        if (clique) Mouse(MOUSEEVENTF_LEFTUP);
        if (direito) Mouse(MOUSEEVENTF_RIGHTUP);
        if (ok) Tecla(ok, true);
        if (presa) Tecla(presa, true);
        clique = direito = firme = false;
        ok = presa = 0;
    }
    void Receber(const Evento& e) {
        if (e.tipo == 0xF0) {
            PostMessageW(g_wnd, WM_AVISO, e.cod, 0);
            return;
        }
        if (!e.seg && !e.tipo && !e.cod) return Soltar();  // aviso da TV: saiu da entrada do PC
        if (e.tipo == 3 && e.cod < 2) {
            (e.cod ? y : x) = e.val;
            moveu = true;
        } else if (e.tipo == 0 && moveu) {
            moveu = false;
            LONG d = std::max(std::abs(x - ax), std::abs(y - ay));
            if (!ponteiro) {  // nas setas, so um gesto largo traz o ponteiro de volta: a mao sempre treme
                if (GetTickCount64() - at > 500) ax = x, ay = y, at = GetTickCount64();
                if (d < 80) return;
                ponteiro = true;
            }
            if (firme && d < 14) return;  // o tremor de apertar OK nao vira arrasto
            firme = false;
            auto n = [](LONG v, LONG m) { return MulDiv(std::max(0L, std::min(v, m)), 65535, m); };
            Mouse(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE, 0, n(x, 1919), n(y, 1079));
        } else if (e.tipo == 2 && e.cod == 8) {
            Mouse(MOUSEEVENTF_WHEEL, (DWORD)(e.val * WHEEL_DELTA));
        } else if (e.tipo == 1) {
            if (e.cod == 28 || e.cod == 96 || e.cod == 272 || e.cod == 352 || e.cod == 353) {
                if (e.val == 1 && !clique && !ok) {  // com o ponteiro na tela, OK clica. Nas setas, OK e Enter
                    if (ponteiro || e.cod == 272) clique = firme = true, ax = x, ay = y, Mouse(MOUSEEVENTF_LEFTDOWN);
                    else ok = VK_RETURN, Tecla(ok, false);
                } else if (!e.val) {
                    if (clique) clique = firme = false, Mouse(MOUSEEVENTF_LEFTUP);
                    if (ok) Tecla(ok, true), ok = 0;
                }
                return;
            }
            if (e.cod == 401) {  // azul: botao direito
                if (e.val == 1 && !direito) direito = firme = true, ax = x, ay = y, Mouse(MOUSEEVENTF_RIGHTDOWN);
                else if (!e.val && direito) direito = firme = false, Mouse(MOUSEEVENTF_RIGHTUP);
                return;
            }
            WORD vk = Traduzir(e.cod);
            if (!vk) return;
            if (vk >= VK_LEFT && vk <= VK_DOWN) ponteiro = false, ax = x, ay = y, at = GetTickCount64();
            if (!e.val) {
                Tecla(vk, true);
                if (presa == vk) presa = 0;
            } else {
                if (presa && presa != vk) Tecla(presa, true);
                presa = vk;
                Tecla(vk, false);
            }
        }
    }
};

// ---------------------------------------------------------------- microfone unico
// Os aplicativos usam sempre o "CABLE Output" (VB-Cable), que e o padrao do Windows. Nele entra o microfone de verdade (a
// fonte) e, com o botao de microfone apertado, a voz do controle no lugar. Assim nenhum aplicativo precisa trocar de microfone.
// A fonte so e aberta enquanto algum aplicativo esta ouvindo. Escolher outro microfone no Windows muda a fonte.
struct __declspec(novtable) IPoliticaSom : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE a() = 0;
    virtual HRESULT STDMETHODCALLTYPE b() = 0;
    virtual HRESULT STDMETHODCALLTYPE c() = 0;
    virtual HRESULT STDMETHODCALLTYPE d() = 0;
    virtual HRESULT STDMETHODCALLTYPE e() = 0;
    virtual HRESULT STDMETHODCALLTYPE f() = 0;
    virtual HRESULT STDMETHODCALLTYPE g() = 0;
    virtual HRESULT STDMETHODCALLTYPE h() = 0;
    virtual HRESULT STDMETHODCALLTYPE i() = 0;
    virtual HRESULT STDMETHODCALLTYPE j() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(PCWSTR id, ERole papel) = 0;
};
constexpr GUID IID_POLITICA{0xf8679f50, 0x850a, 0x41cf, {0x9c, 0x72, 0x43, 0x0f, 0x29, 0x02, 0x90, 0xc8}};
constexpr GUID CLSID_POLITICA{0x870af99c, 0x171d, 0x4f9e, {0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9}};
constexpr PROPERTYKEY NOME_SOM{{0xa45c254e, 0xdf1c, 0x4efd, {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}}, 14};

HANDLE g_threadMic, g_pararMic, g_mudouMic;
volatile bool g_azul;  // a voz do controle esta tocando

template <class T>
void Largar(T*& p) {
    if (p) p->Release();
    p = nullptr;
}

struct Ouvinte final : IMMNotificationClient, IAudioSessionNotification, IAudioSessionEvents {
    HRESULT Avisou() { return SetEvent(g_mudouMic), S_OK; }
    ULONG STDMETHODCALLTYPE AddRef() override { return 2; }  // vive o tempo todo
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID i, void** p) override {
        if (i == __uuidof(IUnknown) || i == __uuidof(IMMNotificationClient)) *p = static_cast<IMMNotificationClient*>(this);
        else if (i == __uuidof(IAudioSessionNotification)) *p = static_cast<IAudioSessionNotification*>(this);
        else if (i == __uuidof(IAudioSessionEvents)) *p = static_cast<IAudioSessionEvents*>(this);
        else return *p = nullptr, E_NOINTERFACE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { return Avisou(); }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return Avisou(); }
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow f, ERole, LPCWSTR) override { return f == eCapture ? Avisou() : S_OK; }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnSessionCreated(IAudioSessionControl*) override { return Avisou(); }
    HRESULT STDMETHODCALLTYPE OnDisplayNameChanged(LPCWSTR, LPCGUID) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnIconPathChanged(LPCWSTR, LPCGUID) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnSimpleVolumeChanged(float, BOOL, LPCGUID) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnChannelVolumeChanged(DWORD, float*, DWORD, LPCGUID) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnGroupingParamChanged(LPCGUID, LPCGUID) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnStateChanged(AudioSessionState) override { return Avisou(); }
    HRESULT STDMETHODCALLTYPE OnSessionDisconnected(AudioSessionDisconnectReason) override { return Avisou(); }
};
Ouvinte g_ouvinte;

struct Microfone {
    IMMDeviceEnumerator* lista = nullptr;
    IAudioSessionManager2* sessoes = nullptr;
    std::vector<IAudioSessionControl*> donos;
    std::wstring cabo, saida, fonte, aberta;  // CABLE Output, VB-Cable (saida), microfone escolhido, microfone aberto
    IAudioClient *ce = nullptr, *cs = nullptr;
    IAudioCaptureClient* e = nullptr;
    IAudioRenderClient* s = nullptr;
    HANDLE temSom = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    // O primeiro aparelho ativo cujo nome tem (ou nao tem) o texto.
    std::wstring Achar(EDataFlow fluxo, PCWSTR texto, bool tem) {
        std::wstring r;
        IMMDeviceCollection* c;
        if (FAILED(lista->EnumAudioEndpoints(fluxo, DEVICE_STATE_ACTIVE, &c))) return r;
        UINT n = 0;
        c->GetCount(&n);
        for (UINT i = 0; i < n && r.empty(); i++) {
            IMMDevice* d;
            if (FAILED(c->Item(i, &d))) continue;
            IPropertyStore* p;
            if (SUCCEEDED(d->OpenPropertyStore(STGM_READ, &p))) {
                PROPVARIANT v{};
                LPWSTR id;
                if (SUCCEEDED(p->GetValue(NOME_SOM, &v)) && v.vt == VT_LPWSTR && !wcsstr(v.pwszVal, L"In 16") &&
                    !!wcsstr(v.pwszVal, texto) == tem && SUCCEEDED(d->GetId(&id))) {
                    r = id;
                    CoTaskMemFree(id);
                }
                PropVariantClear(&v);
                p->Release();
            }
            d->Release();
        }
        c->Release();
        return r;
    }
    std::wstring Padrao(int papel) {
        std::wstring r;
        IMMDevice* d;
        LPWSTR id;
        if (FAILED(lista->GetDefaultAudioEndpoint(eCapture, (ERole)papel, &d))) return r;
        if (SUCCEEDED(d->GetId(&id))) r = id, CoTaskMemFree(id);
        d->Release();
        return r;
    }
    void PorPadrao(int papel, const std::wstring& id) {
        IPoliticaSom* p;
        if (id.empty() || FAILED(CoCreateInstance(CLSID_POLITICA, nullptr, CLSCTX_ALL, IID_POLITICA, (void**)&p))) return;
        p->SetDefaultEndpoint(id.c_str(), (ERole)papel);
        p->Release();
    }
    bool Ativo(const std::wstring& id) {
        IMMDevice* d;
        DWORD e = 0;
        if (id.empty() || FAILED(lista->GetDevice(id.c_str(), &d))) return false;
        d->GetState(&e);
        d->Release();
        return e == DEVICE_STATE_ACTIVE;
    }
    template <class T>
    T* Ativar(const std::wstring& id) {
        IMMDevice* d;
        T* r = nullptr;
        if (id.empty() || FAILED(lista->GetDevice(id.c_str(), &d))) return nullptr;
        if (FAILED(d->Activate(__uuidof(T), CLSCTX_ALL, nullptr, (void**)&r))) r = nullptr;
        d->Release();
        return r;
    }

    // O CABLE Output fica como padrao. Se o padrao mudou, o escolhido vira a fonte.
    void Arrumar() {
        std::wstring c = Achar(eCapture, L"CABLE Output", true);
        saida = Achar(eRender, L"(VB-Audio", true);
        if (c != cabo) SoltarSessoes(), cabo = c;
        if (cabo.empty() || saida.empty()) return;
        for (int i = 0; i < 3; i++) {
            std::wstring p = Padrao(i);
            if (p.empty() || p == cabo) continue;
            fonte = p;
            Wh_SetStringValue(L"mic", p.c_str());
            PorPadrao(i, cabo);
        }
    }
    void SoltarSessoes() {
        for (auto*& d : donos) d->UnregisterAudioSessionNotification(&g_ouvinte), Largar(d);
        donos.clear();
        if (sessoes) sessoes->UnregisterSessionNotification(&g_ouvinte);
        Largar(sessoes);
    }
    bool AlguemOuvindo() {
        if (cabo.empty() || saida.empty()) return false;
        if (!sessoes) {
            sessoes = Ativar<IAudioSessionManager2>(cabo);
            if (!sessoes) return false;
            sessoes->RegisterSessionNotification(&g_ouvinte);
        }
        std::vector<IAudioSessionControl*> novos;
        IAudioSessionEnumerator* l;
        bool sim = false;
        if (SUCCEEDED(sessoes->GetSessionEnumerator(&l))) {
            int n = 0;
            l->GetCount(&n);
            for (int i = 0; i < n; i++) {
                IAudioSessionControl* c;
                if (FAILED(l->GetSession(i, &c))) continue;
                c->RegisterAudioSessionNotification(&g_ouvinte);
                AudioSessionState e = AudioSessionStateInactive;
                c->GetState(&e);
                sim |= e == AudioSessionStateActive;
                novos.push_back(c);
            }
            l->Release();
        }
        for (auto*& d : donos) d->UnregisterAudioSessionNotification(&g_ouvinte), Largar(d);
        donos = std::move(novos);
        return sim;
    }

    void Fechar() {
        if (ce) ce->Stop();
        if (cs) cs->Stop();
        Largar(e);
        Largar(s);
        Largar(ce);
        Largar(cs);
        aberta.clear();
    }
    bool Abrir(const std::wstring& id) {
        WAVEFORMATEX f{WAVE_FORMAT_PCM, 1, 48000, 96000, 2, 16, 0};
        constexpr DWORD CONVERTE = 0x80000000 | 0x08000000;  // AUTOCONVERTPCM | SRC_DEFAULT_QUALITY
        ce = Ativar<IAudioClient>(id);
        cs = Ativar<IAudioClient>(saida);
        if (ce && cs && SUCCEEDED(ce->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_EVENTCALLBACK | CONVERTE, 1000000, 0, &f, nullptr)) &&
            SUCCEEDED(ce->SetEventHandle(temSom)) &&
            SUCCEEDED(cs->Initialize(AUDCLNT_SHAREMODE_SHARED, CONVERTE, 2000000, 0, &f, nullptr)) &&
            SUCCEEDED(ce->GetService(__uuidof(IAudioCaptureClient), (void**)&e)) &&
            SUCCEEDED(cs->GetService(__uuidof(IAudioRenderClient), (void**)&s)) && SUCCEEDED(cs->Start()) && SUCCEEDED(ce->Start())) {
            aberta = id;
            return true;
        }
        Fechar();
        return false;
    }
    bool Escrever(const BYTE* d, UINT32 n) {
        BYTE* p;
        HRESULT r = s->GetBuffer(n, &p);
        if (r == AUDCLNT_E_BUFFER_TOO_LARGE) return true;
        if (FAILED(r)) return false;
        if (d) memcpy(p, d, n * 2);
        return SUCCEEDED(s->ReleaseBuffer(n, d ? 0 : AUDCLNT_BUFFERFLAGS_SILENT));
    }
    // Passa adiante o que chegou da fonte. Os relogios dos dois aparelhos andam diferente: sobra e cortada, falta ganha 20 ms.
    bool Passar() {
        UINT32 n = 0;
        while (true) {
            if (FAILED(e->GetNextPacketSize(&n))) return false;
            if (!n) return true;
            BYTE* d;
            DWORD f = 0;
            UINT32 fila = 0;
            if (FAILED(e->GetBuffer(&d, &n, &f, nullptr, nullptr))) return false;
            bool ok = SUCCEEDED(cs->GetCurrentPadding(&fila));
            if (ok && !fila) ok = Escrever(nullptr, 960);
            if (ok && fila < 4800) ok = Escrever(g_azul || (f & AUDCLNT_BUFFERFLAGS_SILENT) ? nullptr : d, n);
            e->ReleaseBuffer(n);
            if (!ok) return false;
        }
    }

    void Rodar() {
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&lista))) return;
        WCHAR id[300]{};
        if (Wh_GetStringValue(L"mic", id, 300)) fonte = id;
        lista->RegisterEndpointNotificationCallback(&g_ouvinte);
        bool rever = true, ouvindo = false;
        while (true) {
            if (rever) {
                Arrumar();
                ouvindo = AlguemOuvindo();
            }
            std::wstring quer = !ouvindo ? L"" : Ativo(fonte) ? fonte : Achar(eCapture, L"CABLE Output", false);
            if (quer != aberta) {
                Fechar();
                if (!quer.empty()) Abrir(quer);
            }
            HANDLE h[] = {g_pararMic, g_mudouMic, temSom};
            DWORD r = WaitForMultipleObjects(aberta.empty() ? 2 : 3, h, FALSE, ouvindo ? 2000 : INFINITE);
            if (r == WAIT_OBJECT_0) break;
            rever = r == WAIT_OBJECT_0 + 1 || r == WAIT_TIMEOUT;
            if (r == WAIT_OBJECT_0 + 2 && !Passar()) Fechar();
        }
        Fechar();
        lista->UnregisterEndpointNotificationCallback(&g_ouvinte);
        SoltarSessoes();
        if (!cabo.empty() && !fonte.empty())  // sem o mod, o microfone de verdade volta a ser o padrao
            for (int i = 0; i < 3; i++)
                if (Padrao(i) == cabo) PorPadrao(i, fonte);
        Largar(lista);
    }
    ~Microfone() { CloseHandle(temSom); }
};

DWORD WINAPI LinhaMic(void*) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    { Microfone().Rodar(); }
    CoUninitialize();
    return 0;
}

void LigarMic(bool ligar) {
    if (ligar) {
        g_pararMic = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        g_mudouMic = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        g_threadMic = CreateThread(nullptr, 0, LinhaMic, nullptr, 0, nullptr);
    } else if (g_threadMic) {
        SetEvent(g_pararMic);
        WaitForSingleObject(g_threadMic, INFINITE);
        CloseHandle(g_threadMic);
        CloseHandle(g_pararMic);
        CloseHandle(g_mudouMic);
        g_threadMic = nullptr;
    }
}

// A voz do controle toca no VB-Cable, no lugar da fonte.
struct Voz {
    static constexpr int N = 256, TAM = 480;  // pedacos de 15 ms
    HWAVEOUT som = nullptr;
    std::vector<WAVEHDR> cab;
    std::vector<char> dados;
    int prox = 0, tocados = 0;
    bool acabando = false;
    ULONGLONG silencio = 0;

    void Abrir() {
        acabando = false;
        if (som) return;
        UINT qual = WAVE_MAPPER;
        for (UINT i = 0; i < waveOutGetNumDevs(); i++) {
            WAVEOUTCAPSW c;
            if (!waveOutGetDevCapsW(i, &c, sizeof(c)) && wcsstr(c.szPname, L"VB-Audio") && !wcsstr(c.szPname, L"In 16")) qual = i;
        }
        if (qual == WAVE_MAPPER) return;  // sem o VB-Cable, nada a fazer
        WAVEFORMATEX f{WAVE_FORMAT_PCM, 1, 16000, 32000, 2, 16, 0};
        if (waveOutOpen(&som, qual, &f, 0, 0, CALLBACK_NULL)) {
            som = nullptr;
            return;
        }
        cab.assign(N, WAVEHDR{});
        dados.assign(N * TAM, 0);
        prox = tocados = 0;
        waveOutPause(som);
        g_azul = true;
    }
    void Tocar(const char* d) {
        if (!som) return;
        WAVEHDR& h = cab[prox];
        if (h.dwFlags & WHDR_PREPARED) {
            if (!(h.dwFlags & WHDR_DONE)) return;
            waveOutUnprepareHeader(som, &h, sizeof(h));
        }
        h = WAVEHDR{};
        h.lpData = &dados[prox * TAM];
        h.dwBufferLength = TAM;
        memcpy(h.lpData, d, TAM);
        waveOutPrepareHeader(som, &h, sizeof(h));
        waveOutWrite(som, &h, sizeof(h));
        prox = (prox + 1) % N;
        if (++tocados == 8) waveOutRestart(som);  // 120 ms de folga: a rede nao chega certinha
    }
    // Ao soltar o botao, o que falta ainda toca. So depois o microfone de verdade volta.
    void Acabar() {
        if (!som) return;
        waveOutRestart(som);
        acabando = true;
        silencio = 0;
    }
    void Passo() {
        if (!som || !acabando) return;
        for (auto& h : cab)
            if ((h.dwFlags & WHDR_PREPARED) && !(h.dwFlags & WHDR_DONE)) return;
        if (!silencio) silencio = GetTickCount64();
        if (GetTickCount64() - silencio > 250) Fechar();
    }
    void Fechar() {
        if (!som) return;
        waveOutReset(som);
        for (auto& h : cab)
            if (h.dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(som, &h, sizeof(h));
        waveOutClose(som);
        som = nullptr;
        cab = {};
        dados = {};
        g_azul = false;
    }
};

void Conectar() {
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE saiR, saiW, entR, entW;
    if (!CreatePipe(&saiR, &saiW, &sa, 0)) return;
    if (!CreatePipe(&entR, &entW, &sa, 32768)) {
        CloseHandle(saiR);
        CloseHandle(saiW);
        return;
    }
    SetHandleInformation(saiR, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(entW, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_WRITE | FILE_SHARE_READ, &sa, OPEN_EXISTING, 0, nullptr);

    WCHAR perfil[MAX_PATH]{}, sis[MAX_PATH]{};
    GetEnvironmentVariableW(L"USERPROFILE", perfil, MAX_PATH);
    GetSystemDirectoryW(sis, MAX_PATH);
    std::wstring exe = std::wstring(sis) + L"\\OpenSSH\\ssh.exe";
    std::string c = "exec cat /tmp/mouse-pc";
    std::wstring cmd = L"\"" + exe + L"\" -T -i \"" + perfil + L"\\.ssh\\lgtv\" -o IdentitiesOnly=yes -o BatchMode=yes -o ConnectTimeout=5"
                       L" -o ServerAliveInterval=10 -o ServerAliveCountMax=2 root@" + g_ipTv + L" \"";
    for (char k : c) {
        if (k == '"') {  // regra de aspas do Windows: dobra as barras antes e escapa
            size_t b = 0;
            while (b < cmd.size() && cmd[cmd.size() - 1 - b] == L'\\') b++;
            cmd.append(b + 1, L'\\');
        }
        cmd += (WCHAR)k;
    }
    cmd += L"\"";

    // So estes tres canais passam ao ssh, e nao tudo que o Explorer tem aberto.
    HANDLE herda[3] = {entR, saiW, nul};
    SIZE_T t = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &t);
    std::vector<BYTE> mem(t);
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof(si);
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput = entR;
    si.StartupInfo.hStdOutput = saiW;
    si.StartupInfo.hStdError = nul;
    si.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)mem.data();
    PROCESS_INFORMATION pi{};
    bool ok = InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &t);
    if (ok) {
        ok = UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, herda, sizeof(herda), nullptr, nullptr) &&
             CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr,
                            &si.StartupInfo, &pi);
        DeleteProcThreadAttributeList(si.lpAttributeList);
    }
    CloseHandle(entR);
    CloseHandle(saiW);
    CloseHandle(nul);
    if (ok) {
        Ponte ponte;
        Voz voz;
        char pcm[Voz::TAM];
        int falta = 0;
        BYTE b[16 * 64];
        size_t tem = 0;
        while (WaitForSingleObject(g_pararCtl, 0) == WAIT_TIMEOUT) {
            voz.Passo();
            DWORD disp = 0, lido = 0;
            if (!PeekNamedPipe(saiR, nullptr, 0, nullptr, &disp, nullptr)) break;
            if (!disp) {  // 8 ms: imperceptivel no ponteiro, e quase nada de CPU
                if (WaitForSingleObject(g_pararCtl, 8) != WAIT_TIMEOUT) break;
                continue;
            }
            if (!ReadFile(saiR, b + tem, (DWORD)(sizeof(b) - tem), &lido, nullptr) || !lido) break;
            tem += lido;
            size_t n = tem / 16;
            for (size_t i = 0; i < n; i++) {
                Evento e;
                memcpy(&e, b + i * 16, 16);
                if (falta) {
                    memcpy(pcm + Voz::TAM - falta, b + i * 16, 16);
                    if (!(falta -= 16)) voz.Tocar(pcm);
                } else if (e.tipo == 0xF1 && e.val == Voz::TAM) {
                    falta = Voz::TAM;
                } else if (e.tipo == 0xF2) {
                    e.val ? voz.Abrir() : voz.Acabar();
                    PostMessageW(g_wnd, WM_AVISO, e.val ? 2 : 3, 0);
                } else {
                    ponte.Receber(e);
                }
            }
            memmove(b, b + n * 16, tem - n * 16);
            tem -= n * 16;
        }
        ponte.Soltar();
        voz.Fechar();
        CloseHandle(entW);
        entW = nullptr;
        if (WaitForSingleObject(pi.hProcess, 700) == WAIT_TIMEOUT) TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    if (entW) CloseHandle(entW);
    CloseHandle(saiR);
}

DWORD WINAPI LinhaControle(void*) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    Conectar();
    CoUninitialize();
    PostMessageW(g_wnd, WM_FIM, 0, 0);
    return 0;
}

void Controle(bool ligar) {
    if (g_threadCtl && ligar && WaitForSingleObject(g_threadCtl, 0) == WAIT_TIMEOUT) return;
    if (g_threadCtl) {
        SetEvent(g_pararCtl);
        WaitForSingleObject(g_threadCtl, INFINITE);
        CloseHandle(g_threadCtl);
        CloseHandle(g_pararCtl);
        g_threadCtl = g_pararCtl = nullptr;
    }
    if (!ligar) return;
    g_pararCtl = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_threadCtl = CreateThread(nullptr, 0, LinhaControle, nullptr, 0, nullptr);
}

// Enquanto o mouse do controle esta ativo, percebe o mouse de verdade. O que vem do controle chega marcado como injetado.
HHOOK g_gancho;

LRESULT CALLBACK MouseDeVerdade(int n, WPARAM w, LPARAM l) {
    static LONG soma;
    static DWORD desde;
    auto& m = *(MSLLHOOKSTRUCT*)l;
    if (n == HC_ACTION && !(m.flags & LLMHF_INJECTED)) {
        POINT p;
        if (w != WM_MOUSEMOVE) {
            soma = 1000;
        } else if (GetCursorPos(&p)) {
            if (m.time - desde > 500) soma = 0, desde = m.time;  // um esbarrao leve nao conta
            soma += std::abs(m.pt.x - p.x) + std::abs(m.pt.y - p.y);
        }
        if (soma >= 25) {
            soma = 0;
            PostMessageW(g_wnd, WM_FISICO, 0, 0);
        }
    }
    return CallNextHookEx(nullptr, n, w, l);
}

void Vigiar(bool ligar) {
    if (ligar && !g_gancho) {
        HINSTANCE inst;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (PCWSTR)MouseDeVerdade, &inst);
        g_gancho = SetWindowsHookExW(WH_MOUSE_LL, MouseDeVerdade, inst, 0);
    } else if (!ligar && g_gancho) {
        UnhookWindowsHookEx(g_gancho);
        g_gancho = nullptr;
    }
}

// Etiqueta pequena no canto de cima, por cima de tudo. O clique passa direto por ela e o foco nao muda.
HWND g_aviso;
bool g_avisoFica;  // o do microfone fica ate soltar o botao

void Avisar(int on) {  // 0 mouse desligado, 1 mouse ligado, 2 microfone ligado, 3 microfone desligado
    using namespace Gdiplus;
    int tela = GetSystemMetrics(SM_CYSCREEN);
    float k = tela / 1080.f;
    int larg = (int)((on == 3 ? 170 : on == 2 ? 152 : on ? 132 : 150) * k), alt = (int)(28 * k), margem = (int)(14 * k);
    Bitmap b(larg, alt, PixelFormat32bppPARGB);
    {
        Graphics g(&b);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAlias);
        g.ScaleTransform(k, k);
        float w = larg / k, h = alt / k;
        GraphicsPath p;
        p.AddArc(0.5f, 0.5f, h - 1, h - 1, 90, 180);
        p.AddArc(w - h + 0.5f, 0.5f, h - 1, h - 1, 270, 180);
        p.CloseFigure();
        SolidBrush fundo(Color(200, 24, 26, 32)), ponto(on == 3 ? Color(255, 255, 69, 58) : on ? Color(255, 52, 199, 89) : Color(255, 150, 154, 166)), texto(Color(235, 255, 255, 255));
        g.FillPath(&fundo, &p);
        if (on < 2) {
            g.FillEllipse(&ponto, 11.f, h / 2 - 4, 8.f, 8.f);
        } else {  // microfone: capsula, arco, haste e base
            float x = 16, y = h / 2 - 7;
            GraphicsPath c;
            c.AddArc(x - 2.6f, y, 5.2f, 5.2f, 180, 180);
            c.AddArc(x - 2.6f, y + 3.6f, 5.2f, 5.2f, 0, 180);
            c.CloseFigure();
            g.FillPath(&ponto, &c);
            Pen traco(&ponto, 1.4f);
            traco.SetStartCap(LineCapRound);
            traco.SetEndCap(LineCapRound);
            g.DrawArc(&traco, x - 4.8f, y + 1.6f, 9.6f, 9.6f, 0, 180);
            g.DrawLine(&traco, x, y + 11.2f, x, y + 13.4f);
            g.DrawLine(&traco, x - 2.6f, y + 13.6f, x + 2.6f, y + 13.6f);
        }
        float tx = on < 2 ? 23.f : 26.f;
        Font f(L"Segoe UI", 14, FontStyleRegular, UnitPixel);
        StringFormat s;
        s.SetLineAlignment(StringAlignmentCenter);
        s.SetFormatFlags(StringFormatFlagsNoWrap);
        g.DrawString(on == 2 ? L"Microfone ligado" : on == 3 ? L"Microfone desligado" : on ? L"Mouse ativado" : L"Mouse desativado", -1, &f, RectF(tx, 0, w - tx, h), &s, &texto);
    }
    HBITMAP hb = nullptr;
    b.GetHBITMAP(Color(0, 0, 0, 0), &hb);
    if (!hb) return;
    if (!g_aviso)
        g_aviso = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"Static", L"", WS_POPUP,
                                  0, 0, 1, 1, nullptr, nullptr, nullptr, nullptr);
    HDC dc = CreateCompatibleDC(nullptr);
    HGDIOBJ antes = SelectObject(dc, hb);
    POINT onde{GetSystemMetrics(SM_CXSCREEN) - larg - margem, margem}, zero{};
    SIZE tam{larg, alt};
    BLENDFUNCTION m{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(g_aviso, nullptr, &onde, &tam, dc, &zero, 0, &m, ULW_ALPHA);
    SelectObject(dc, antes);
    DeleteDC(dc);
    DeleteObject(hb);
    SetWindowPos(g_aviso, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    g_avisoFica = on == 2;
    if (g_avisoFica) KillTimer(g_wnd, T_AVISO);
    else SetTimer(g_wnd, T_AVISO, 1500, nullptr);
}

// ---------------------------------------------------------------- conversa com a TV
// Um socket dentro do Explorer, sem processo. A TV so atende na entrada HDMI do PC. Ela manda uma letra por pedido:
// V = verde (imagem na TV), R = vermelho (volta aos monitores), M = abrir a ligacao do mouse.
SOCKET g_rede = INVALID_SOCKET;
ULONGLONG g_redeDesde;
bool g_redeOk;

void Fechar() {
    if (g_rede != INVALID_SOCKET) closesocket(g_rede);
    g_rede = INVALID_SOCKET;
    g_redeOk = false;
}

// Conta para a TV se a imagem esta so nela. Repetido a cada 3 s: se parar, ela devolve o controle.
void Estado() {
    if (!g_redeOk) return;
    std::string s = "OP " + g_usar + "\n";
    s += g_ligado ? "ON " + std::to_string(g_minutos) + "\n" : "OFF\n";
    send(g_rede, s.data(), (int)s.size(), 0);
}

void Falar() {
    if (g_rede != INVALID_SOCKET) {
        if (g_redeOk) return Estado();
        if (GetTickCount64() - g_redeDesde < 8000) return;
        Fechar();
    }
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(47399);
    if (InetPtonW(AF_INET, g_ipTv.c_str(), &a.sin_addr) != 1) return;
    g_rede = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (g_rede == INVALID_SOCKET) return;
    g_redeDesde = GetTickCount64();
    WSAAsyncSelect(g_rede, g_wnd, WM_REDE, FD_CONNECT | FD_READ | FD_CLOSE);
    if (connect(g_rede, (sockaddr*)&a, sizeof(a)) && WSAGetLastError() != WSAEWOULDBLOCK) Fechar();
}

// Chamado quando as telas mudam.
void Atualizar() {
    if (!g_ligado) Controle(false);
    if (g_ipTv.empty()) return;
    SetTimer(g_wnd, T_REDE, 3000, nullptr);
    Falar();
}

// Quem troca a imagem e o mod "TV no HDMI", se estiver instalado. Sem ele, verde e vermelho nao fazem nada.
void Pedir(bool tv) {
    HWND b = FindWindowW(nullptr, L"TvNoHdmi");
    if (b) PostMessageW(b, RegisterWindowMessageW(L"TvNoHdmi.Trocar"), tv, 0);
}

void Ouvir(SOCKET s, LPARAM l) {
    if (s != g_rede) return;
    if (WSAGETSELECTERROR(l) || WSAGETSELECTEVENT(l) == FD_CLOSE) return Fechar();
    if (WSAGETSELECTEVENT(l) == FD_CONNECT) {
        g_redeOk = true;
        return Estado();
    }
    char b[16];
    int n = recv(s, b, sizeof(b), 0);
    if (n <= 0) return;
    char c = 0;
    for (int i = 0; i < n; i++) {
        WORD vk = b[i] == '+' ? VK_VOLUME_UP : b[i] == '-' ? VK_VOLUME_DOWN : b[i] == '0' ? VK_VOLUME_MUTE : 0;
        if (vk) Tecla(vk, false), Tecla(vk, true);
        else c = b[i];
    }
    if (c == 'M' && SoTvAtiva()) Controle(true);
    if (c == 'V' || c == 'R') Pedir(c == 'V');
}

LRESULT CALLBACK Proc(HWND w, UINT m, WPARAM a, LPARAM l) {
    switch (m) {
        case WM_AVISO:
            Vigiar(a == 1);
            Avisar((int)a);
            return 0;
        case WM_FISICO:
            if (!g_gancho) return 0;
            Vigiar(false);
            if (g_redeOk) send(g_rede, "SAI\n", 4, 0);
            return 0;
        case WM_FIM:
            if (g_avisoFica) g_avisoFica = false, SetTimer(w, T_AVISO, 10, nullptr);  // a ligacao caiu no meio da fala
            if (!g_threadCtl || WaitForSingleObject(g_threadCtl, 50) == WAIT_OBJECT_0) Vigiar(false);
            return 0;
        case WM_REDE:
            Ouvir(a, l);
            return 0;
        case WM_DISPLAYCHANGE:
            SetTimer(w, T_ESTADO, 700, nullptr);
            return 0;
        case WM_TIMER:
            if (a == T_REDE) Falar();
            if (a == T_AVISO) {
                KillTimer(w, T_AVISO);
                ShowWindow(g_aviso, SW_HIDE);
            }
            if (a == T_ESTADO) {
                KillTimer(w, T_ESTADO);
                g_ligado = SoTvAtiva();
                if (!g_ligado) Vigiar(false);
                Atualizar();
            }
            return 0;
        case WM_SAIR:
            Vigiar(false);
            Controle(false);
            Fechar();
            if (g_aviso) DestroyWindow(g_aviso);
            DestroyWindow(w);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(w, m, a, l);
}

DWORD WINAPI Linha(void* pronto) {
    Gdiplus::GdiplusStartupInput gi;
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    ULONG_PTR gt;
    Gdiplus::GdiplusStartup(&gt, &gi, nullptr);
    HINSTANCE inst;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (PCWSTR)Proc, &inst);
    WNDCLASSW c{};
    c.lpfnWndProc = Proc;
    c.hInstance = inst;
    c.lpszClassName = L"ControleTvLg_" WH_MOD_ID;
    RegisterClassW(&c);
    g_wnd = CreateWindowExW(WS_EX_TOOLWINDOW, c.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
    SetEvent((HANDLE)pronto);
    if (g_wnd) {
        if (g_usar.contains('f')) LigarMic(true);
        SetTimer(g_wnd, T_ESTADO, 1000, nullptr);
        MSG m;
        while (GetMessageW(&m, nullptr, 0, 0) > 0) DispatchMessageW(&m);
    }
    LigarMic(false);
    UnregisterClassW(c.lpszClassName, inst);
    Gdiplus::GdiplusShutdown(gt);
    WSACleanup();
    CoUninitialize();
    return 0;
}

// O Explorer pode abrir mais de um processo (janelas de pastas separadas). So o da barra de tarefas trabalha.
bool DaBarra() {
    HWND b = FindWindowW(L"Shell_TrayWnd", nullptr);
    DWORD pid = 0;
    if (b) GetWindowThreadProcessId(b, &pid);
    return !b || pid == GetCurrentProcessId();
}

void LerAjustes() {
    PCWSTR n = Wh_GetStringSetting(L"nomeTv");
    g_nomeTv = n;
    Wh_FreeStringSetting(n);
    g_minutos = std::clamp(Wh_GetIntSetting(L"minutos"), 0, 600);
    bool mouse = Wh_GetIntSetting(L"usar.mouse");
    if (Wh_GetIntSetting(L"usar.cores")) g_usar += 'c';
    if (mouse) g_usar += 'm';
    if (mouse && Wh_GetIntSetting(L"usar.segurarOk")) g_usar += 'o';
    if (mouse && Wh_GetIntSetting(L"usar.direito")) g_usar += 'a';
    if (Wh_GetIntSetting(L"usar.volume")) g_usar += 'v';
    if (Wh_GetIntSetting(L"usar.microfone")) g_usar += 'f';
    n = Wh_GetStringSetting(L"ipTv");
    for (PCWSTR c = n; *c; c++)  // vai numa linha de comando: so numeros e pontos
        if ((*c >= L'0' && *c <= L'9') || *c == L'.') g_ipTv += *c;
    Wh_FreeStringSetting(n);
}

BOOL Wh_ModInit() {
    LerAjustes();
    return TRUE;
}

void Wh_ModAfterInit() {
    if (g_ipTv.empty() || !DaBarra()) return;
    HANDLE pronto = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_thread = CreateThread(nullptr, 0, Linha, pronto, 0, nullptr);
    if (g_thread) WaitForSingleObject(pronto, 5000);
    CloseHandle(pronto);
}

BOOL Wh_ModSettingsChanged(BOOL* recarregar) {
    *recarregar = TRUE;
    return TRUE;
}

void Wh_ModUninit() {
    if (g_wnd) PostMessageW(g_wnd, WM_SAIR, 0, 0);
    if (g_thread) {
        WaitForSingleObject(g_thread, INFINITE);
        CloseHandle(g_thread);
    }
}
