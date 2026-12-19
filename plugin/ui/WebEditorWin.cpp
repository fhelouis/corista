// FCP CORISTA - finestra del plugin su Windows (dal codice di FCP PRECISION): l'interfaccia HTML (ui/) in un WebView2 (componente web
// di Windows 10/11; SDK con licenza BSD-3, third_party/webview2), collegata al nucleo (CoristaCore) come WebEditor.mm sul Mac.
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
// WebView2Loader.dll sta in Contents/Resources del bundle e si carica dal suo percorso completo.
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#include <shobjidl.h>

#include "WebView2.h"

#include <atomic>
#include <cstring>
#include <deque>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

#include "WebEditor.h"
#include "../core/Account.h"
#include "../core/Http.h"
#include "../core/CoristaCore.h"
#include "corista/Json.h"
#include "corista/Platform.h"

using corista::CoristaCore;
using corista::JsonValue;
using corista::JsonWriter;
namespace platform = corista::platform;

namespace {

const char* const kLicenseUrl =
    "https://script.google.com/macros/s/AKfycbzcNs9qtD67_cmCjNOPdhsZIZLbBZHByu_RTJFM9QLEScBsRMWdf1kpXIr1FefgTRA/exec";
const char* const kMessagesUrl = "https://felicianochiriaco.it/factory/messages.json";
bool gNagShown = false;  // finestra di sostegno: una volta per processo della DAW

const UINT kMsgTask = WM_APP + 41;
const wchar_t* const kClass = L"FCPCoristaEditorVST3";

std::wstring widen(const std::string& s) { return platform::fsPath(s).wstring(); }
std::string narrow(const wchar_t* w) {
    if (!w || !*w) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(size_t(n > 1 ? n - 1 : 0), '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    return s;
}

// Ponte JavaScript: stessa forma di window.corista in WebEditor.mm (Mac).
const char* const kBridgeJs = R"JS((() => {
  const wv = window.chrome.webview;
  const ls = [], pend = new Map();
  let seq = 0;
  window.__pe = ev => { for (const f of ls) { try { f(ev); } catch (e) { console.error(e); } } };
  wv.addEventListener('message', e => {
    const m = e.data;
    if (m && m.__r !== undefined) { const p = pend.get(m.__r); if (p) { pend.delete(m.__r); p(m.v === undefined ? null : m.v); } }
    else if (m && m.__ev !== undefined) window.__pe(m.__ev);
  });
  const call = (kind, data) => new Promise(res => { const id = ++seq; pend.set(id, res); wv.postMessage({ id, kind, data: data == null ? '' : String(data) }); });
  window.corista = {
    plugin: true,
    send: cmd => call('send', JSON.stringify(cmd)),
    info: () => call('version').then(v => ({ plugin: true, version: v })),
    messagesText: () => call('messages'),
    onEvent: fn => { ls.push(fn); call('ready'); },
    store: name => call('storeGet', name),
    storeSet: (name, text) => call('storeSet', JSON.stringify({ name, text })),
    licensePost: body => call('licensePost', JSON.stringify(body)),
    openUrl: u => call('openUrl', u),
    pickFolder: title => call('pickFolder', title || ''),
    nagState: () => call('nagState').then(v => v === '1'),
    nagDone: () => call('nagDone'),
    account: () => call('accountGet').then(t => { try { return JSON.parse(t); } catch (e) { return { email: '', valid: false }; } }),
    setAccount: (email, lang) => call('accountSet', JSON.stringify({ email, lang })).then(t => { try { return JSON.parse(t); } catch (e) { return { ok: false, error: 'failed' }; } })
  };
})();)JS";

// ---------- oggetti COM per le risposte asincrone di WebView2
template <class I, const IID* Iid, class... A>
class Cb : public I {
public:
    explicit Cb(std::function<HRESULT(A...)> f) : f_(std::move(f)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** o) override {
        if (!o) return E_POINTER;
        if (IsEqualIID(id, IID_IUnknown) || IsEqualIID(id, *Iid)) { *o = static_cast<I*>(this); AddRef(); return S_OK; }
        *o = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --ref_;
        if (!r) delete this;
        return r;
    }
    HRESULT STDMETHODCALLTYPE Invoke(A... a) override { return f_(a...); }

private:
    virtual ~Cb() = default;
    std::function<HRESULT(A...)> f_;
    std::atomic<ULONG> ref_{1};
};
using EnvDone = Cb<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler,
                   &IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler, HRESULT, ICoreWebView2Environment*>;
using CtlDone = Cb<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,
                   &IID_ICoreWebView2CreateCoreWebView2ControllerCompletedHandler, HRESULT, ICoreWebView2Controller*>;
using MsgIn = Cb<ICoreWebView2WebMessageReceivedEventHandler, &IID_ICoreWebView2WebMessageReceivedEventHandler,
                 ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs*>;

using Link = std::shared_ptr<CoristaCore::UiLink>;

// Stato condiviso con i thread di lavoro e con il nucleo: resta valido finche' qualcuno lo usa,
// hwnd diventa nullptr quando la finestra si chiude.
struct Shared {
    std::mutex m;
    HWND hwnd = nullptr;
    std::deque<std::function<void()>> tasks;
};

struct Editor {
    Link link;
    std::shared_ptr<Shared> sh = std::make_shared<Shared>();
    std::string uiDir;
    HWND hwnd = nullptr;
    int w = 0, h = 0;
    ICoreWebView2Environment* env = nullptr;
    ICoreWebView2Controller* ctl = nullptr;
    ICoreWebView2* web = nullptr;
    EventRegistrationToken msgToken{};
    bool failed = false;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);
};

// Esegue f sul thread della finestra (da qualsiasi thread). Se la finestra e' chiusa f non viene eseguita.
void postTask(const std::shared_ptr<Shared>& sh, std::function<void()> f) {
    std::lock_guard<std::mutex> g(sh->m);
    if (!sh->hwnd) return;
    const bool wake = sh->tasks.empty();
    sh->tasks.push_back(std::move(f));
    if (wake) PostMessageW(sh->hwnd, kMsgTask, 0, 0);
}

void sendJson(Editor* e, const std::string& json) {
    if (!e->web) return;
    std::wstring w = widen(json);
    e->web->PostWebMessageAsJson(w.c_str());
}
void reply(Editor* e, double id, const std::string& valueJson) {
    char b[48];
    std::snprintf(b, sizeof b, "{\"__r\":%.0f,\"v\":", id);
    sendJson(e, std::string(b) + valueJson + "}");
}
std::string q(const std::string& s) { return JsonWriter::quote(s); }

std::string storePath(const std::string& name) {
    if (name != "lang" && name != "license" && name != "presets" && name != "msgseen" && name != "guide") return std::string();
    const std::string d = corista::account::dir();
    if (d.empty()) return std::string();
    platform::makeDirs(d);
    return d + "/" + name + ".json";
}
std::string readText(const std::string& p) {
    std::ifstream f(platform::fsPath(p), std::ios::binary);
    if (!f) return std::string();
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

// ---------- messaggi dalla pagina (thread della finestra)
void onMessage(Editor* e, const std::string& json) {
    JsonValue v;
    std::string err;
    if (!JsonValue::parse(json, v, err) || v.type != JsonValue::Object) return;
    const std::string kind = v.string("kind"), data = v.string("data");
    const JsonValue* idv = v.get("id");
    const double id = idv ? idv->num : 0;
    auto sh = e->sh;
    Link link = e->link;

    if (kind == "storeGet") {
        std::string f = storePath(data), t = f.empty() ? std::string() : readText(f);
        reply(e, id, t.empty() ? "null" : q(t));
        return;
    }
    if (kind == "storeSet") {
        JsonValue o;
        if (JsonValue::parse(data, o, err) && o.type == JsonValue::Object) {
            std::string f = storePath(o.string("name"));
            if (!f.empty()) {
                std::ofstream out(platform::fsPath(f), std::ios::binary | std::ios::trunc);
                out << o.string("text");
            }
        }
        reply(e, id, "null");
        return;
    }
    if (kind == "licensePost" || kind == "messages") {  // solo questi due indirizzi, risposta come testo
        if (kind == "messages" && std::getenv("FCP_NOMSG")) { reply(e, id, "null"); return; }
        const bool post = kind == "licensePost";
        std::thread([sh, e, id, post, data] {
            std::string body;
            int code = 0;
            bool ok = corista::net::request(post ? "POST" : "GET", post ? kLicenseUrl : kMessagesUrl, data, post ? 10 : 6,
                                              body, &code);
            if (!post) ok = ok && code == 200;
            std::string v = ok ? q(body) : std::string("null");
            postTask(sh, [e, id, v] { reply(e, id, v); });
        }).detach();
        return;
    }
    if (kind == "pickFolder") {  // cartella del progetto, o dove cercare le riprese
        std::string path;
        IFileOpenDialog* dlg = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) {
            DWORD o = 0;
            dlg->GetOptions(&o);
            dlg->SetOptions(o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
            if (!data.empty()) dlg->SetTitle(widen(data).c_str());
            if (SUCCEEDED(dlg->Show(e->hwnd))) {
                IShellItem* it = nullptr;
                if (SUCCEEDED(dlg->GetResult(&it))) {
                    PWSTR w = nullptr;
                    if (SUCCEEDED(it->GetDisplayName(SIGDN_FILESYSPATH, &w))) {
                        const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
                        if (n > 1) { path.resize(size_t(n - 1)); WideCharToMultiByte(CP_UTF8, 0, w, -1, &path[0], n, nullptr, nullptr); }
                        CoTaskMemFree(w);
                    }
                    it->Release();
                }
            }
            dlg->Release();
        }
        for (char& c : path) if (c == '\\') c = '/';
        reply(e, id, path.empty() ? "null" : q(path));
        return;
    }
    if (kind == "openUrl") {  // solo indirizzi web (sito, PayPal per la donazione)
        if (data.compare(0, 8, "https://") == 0) ShellExecuteW(nullptr, L"open", widen(data).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        reply(e, id, "null");
        return;
    }
    if (kind == "accountGet") {  // email obbligatoria: rilegge account.json (anche se inserita nell'app)
        corista::account::refresh();
        corista::account::Data a = corista::account::load();
        bool ok = corista::account::validEmail(a.email);
        std::string j = std::string("{\"email\":") + q(ok ? a.email : std::string()) + ",\"valid\":" + (ok ? "true" : "false") + "}";
        reply(e, id, q(j));
        return;
    }
    if (kind == "accountSet") {  // controllo, invio al server (fuori dal thread della finestra), salvataggio
        JsonValue o;
        std::string email, lang = "en";
        if (JsonValue::parse(data, o, err) && o.type == JsonValue::Object) {
            email = o.string("email");
            if (o.string("lang") == "it") lang = "it";
        }
        std::string tag;
        {
            std::lock_guard<std::mutex> g(link->m);
            tag = link->core ? link->core->versionTag() : std::string("plugin");
        }
        std::thread([sh, e, id, email, tag, lang] {
            corista::account::Reply r = corista::account::submit(email, tag, lang);
            std::string t = r == corista::account::Reply::Ok ? "{\"ok\":true}"
                          : r == corista::account::Reply::InvalidEmail ? "{\"ok\":false,\"error\":\"invalid_email\"}"
                          : "{\"ok\":true,\"offline\":true}";
            postTask(sh, [e, id, t] { reply(e, id, q(t)); });
        }).detach();
        return;
    }
    if (kind == "version") {
        std::string ver;
        {
            std::lock_guard<std::mutex> g(link->m);
            ver = link->core ? link->core->versionTag() : std::string();
        }
        reply(e, id, q(ver));
        return;
    }
    if (kind == "nagState") { reply(e, id, q(gNagShown ? "1" : "0")); return; }
    if (kind == "nagDone") { gNagShown = true; reply(e, id, "null"); return; }

    std::lock_guard<std::mutex> g(link->m);
    CoristaCore* core = link->core;
    if (!core) { reply(e, id, "null"); return; }
    if (kind == "ready") {
        std::weak_ptr<Shared> ws = sh;
        core->attachUi([ws, e](const std::string& ev) {  // da qualsiasi thread
            auto s = ws.lock();
            if (!s) return;
            std::string m = "{\"__ev\":" + ev + "}";
            postTask(s, [e, m] { sendJson(e, m); });
        });
        reply(e, id, "null");
    } else if (kind == "send") {
        core->handle(data);
        reply(e, id, "null");
    } else {
        reply(e, id, "null");
    }
}

void layout(Editor* e) {
    if (!e->ctl || !e->hwnd) return;
    RECT r;
    GetClientRect(e->hwnd, &r);
    e->ctl->put_Bounds(r);
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* e = reinterpret_cast<Editor*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
    case kMsgTask:
        if (e) {
            std::deque<std::function<void()>> todo;
            {
                std::lock_guard<std::mutex> g(e->sh->m);
                todo.swap(e->sh->tasks);
            }
            for (auto& f : todo) f();
        }
        return 0;
    case WM_SIZE:
        if (e) layout(e);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT r;
        GetClientRect(hwnd, &r);
        HBRUSH bg = CreateSolidBrush(RGB(20, 20, 20));
        FillRect(dc, &r, bg);
        DeleteObject(bg);
        if (e && e->failed) {  // nessun componente web: l'audio e i controlli della DAW funzionano lo stesso
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, RGB(230, 225, 220));
            InflateRect(&r, -40, -40);
            DrawTextW(dc,
                      L"FCP CORISTA\n\nThis window needs the web component of Windows, which is missing or too old.\n"
                      L"Update Windows, then close and reopen the plug-in window.\n\n"
                      L"The audio and the controls of your DAW keep working.",
                      -1, &r, DT_CENTER | DT_WORDBREAK);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

HMODULE thisModule() {
    HMODULE m = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCWSTR)&wndProc, &m);
    return m;
}

void registerClass() {
    static bool done = false;
    if (done) return;
    WNDCLASSEXW c = {};
    c.cbSize = sizeof c;
    c.lpfnWndProc = wndProc;
    c.hInstance = thisModule();
    c.hCursor = LoadCursor(nullptr, IDC_ARROW);
    c.lpszClassName = kClass;
    RegisterClassExW(&c);
    done = true;
}

using CreateEnvFn = HRESULT(STDAPICALLTYPE*)(PCWSTR, PCWSTR, ICoreWebView2EnvironmentOptions*,
                                              ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*);
CreateEnvFn loaderEntry() {
    static CreateEnvFn fn = [] {
        std::string dll = platform::dirOf(platform::modulePath((const void*)&wndProc)) + "/../Resources/WebView2Loader.dll";
        HMODULE h = LoadLibraryExW(widen(dll).c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        return h ? (CreateEnvFn)GetProcAddress(h, "CreateCoreWebView2EnvironmentWithOptions") : (CreateEnvFn) nullptr;
    }();
    return fn;
}

void fail(Editor* e) {
    e->failed = true;
    if (e->hwnd) InvalidateRect(e->hwnd, nullptr, TRUE);
}

void startWebView(Editor* e) {
    CreateEnvFn create = loaderEntry();
    if (!create) { fail(e); return; }
    // cartella dei dati del componente web: la cartella della DAW (Program Files) non e' scrivibile
    std::string data = corista::account::dir() + "/WebView2";
    platform::makeDirs(data);
    auto alive = e->alive;
    HRESULT hr = create(nullptr, widen(data).c_str(), nullptr, new EnvDone([e, alive](HRESULT r, ICoreWebView2Environment* env) -> HRESULT {
        if (!alive->load()) return S_OK;
        if (FAILED(r) || !env) { fail(e); return S_OK; }
        env->AddRef();
        e->env = env;
        return env->CreateCoreWebView2Controller(e->hwnd, new CtlDone([e, alive](HRESULT r2, ICoreWebView2Controller* ctl) -> HRESULT {
            if (!ctl) { if (alive->load()) fail(e); return S_OK; }
            if (!alive->load()) { ctl->Close(); return S_OK; }
            if (FAILED(r2)) { fail(e); return S_OK; }
            ctl->AddRef();
            e->ctl = ctl;
            ctl->get_CoreWebView2(&e->web);
            if (!e->web) { fail(e); return S_OK; }
            ICoreWebView2Controller2* c2 = nullptr;
            if (SUCCEEDED(ctl->QueryInterface(IID_ICoreWebView2Controller2, (void**)&c2)) && c2) {
                COREWEBVIEW2_COLOR bg = {255, 20, 20, 20};
                c2->put_DefaultBackgroundColor(bg);
                c2->Release();
            }
                        ICoreWebView2Settings* s = nullptr;
            if (SUCCEEDED(e->web->get_Settings(&s)) && s) {
                s->put_AreDevToolsEnabled(FALSE);
                s->put_AreDefaultContextMenusEnabled(FALSE);
                s->put_IsStatusBarEnabled(FALSE);
                s->put_IsZoomControlEnabled(FALSE);
                s->Release();
            }
            layout(e);
            e->web->add_WebMessageReceived(new MsgIn([e, alive](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* a) -> HRESULT {
                if (!alive->load() || !a) return S_OK;
                LPWSTR j = nullptr;
                if (SUCCEEDED(a->get_WebMessageAsJson(&j)) && j) {
                    std::string json = narrow(j);
                    CoTaskMemFree(j);
                    onMessage(e, json);
                }
                return S_OK;
            }), &e->msgToken);
            e->web->AddScriptToExecuteOnDocumentCreated(widen(kBridgeJs).c_str(), nullptr);
            ICoreWebView2_3* w3 = nullptr;
            if (FAILED(e->web->QueryInterface(IID_ICoreWebView2_3, (void**)&w3)) || !w3) { fail(e); return S_OK; }
            w3->SetVirtualHostNameToFolderMapping(L"corista.ui", widen(e->uiDir).c_str(),
                                                  COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY_CORS);
            w3->Release();
            e->web->Navigate(L"https://corista.ui/index.html");
            return S_OK;
        }));
    }));
    if (FAILED(hr)) fail(e);
}

}  // namespace

void* coristaCreateEditor(CoristaCore* core, const char* uiDir, double width, double height) {
    auto* e = new Editor;
    e->link = core->uiLink();
    e->uiDir = uiDir ? uiDir : "";
    e->w = int(width);
    e->h = int(height);
    return e;
}

void coristaAttachEditor(void* v, void* parent) {
    auto* e = static_cast<Editor*>(v);
    if (!e || !parent || e->hwnd) return;
    registerClass();
    e->hwnd = CreateWindowExW(0, kClass, L"FCP CORISTA", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, e->w, e->h,
                              (HWND)parent, nullptr, thisModule(), nullptr);
    if (!e->hwnd) return;
    SetWindowLongPtrW(e->hwnd, GWLP_USERDATA, (LONG_PTR)e);
    {
        std::lock_guard<std::mutex> g(e->sh->m);
        e->sh->hwnd = e->hwnd;
    }
    startWebView(e);
}

void coristaResizeEditor(void* v, double width, double height) {
    auto* e = static_cast<Editor*>(v);
    if (!e) return;
    e->w = int(width);
    e->h = int(height);
    if (e->hwnd) SetWindowPos(e->hwnd, nullptr, 0, 0, e->w, e->h, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOMOVE);
}

void coristaReleaseEditor(void* v) {
    auto* e = static_cast<Editor*>(v);
    if (!e) return;
    e->alive->store(false);
    {
        std::lock_guard<std::mutex> g(e->link->m);
        if (e->link->core) e->link->core->detachUi();
    }
    {
        std::lock_guard<std::mutex> g(e->sh->m);
        e->sh->hwnd = nullptr;
        e->sh->tasks.clear();
    }
    if (e->web) {
        e->web->remove_WebMessageReceived(e->msgToken);
        e->web->Release();
    }
    if (e->ctl) { e->ctl->Close(); e->ctl->Release(); }
    if (e->env) e->env->Release();
    if (e->hwnd) {
        SetWindowLongPtrW(e->hwnd, GWLP_USERDATA, 0);
        DestroyWindow(e->hwnd);
    }
    delete e;
}

const char* coristaUiDir() {
    static std::string dir = [] {
        std::string m = platform::modulePath((const void*)&wndProc);  // .../Contents/x86_64-win/FCP CORISTA.vst3
        return m.empty() ? std::string() : platform::dirOf(m) + "/../Resources/ui";
    }();
    return dir.c_str();
}
#endif
