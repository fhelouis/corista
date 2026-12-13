// FCP CORISTA (dal codice di FCP PRECISION) - HTTPS su Linux con libcurl (licenza curl, tipo MIT), caricata a runtime: il plugin si carica anche
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
// dove libcurl manca (allora la registrazione resta in sospeso e si ritenta, come senza rete).
#if !defined(_WIN32) && !defined(__APPLE__)
#include <dlfcn.h>

#include <mutex>
#include <string>

#include "Account.h"
#include "Http.h"

namespace corista {
namespace net {

namespace {
// Solo le parti di curl.h che servono (valori stabili dell'ABI di libcurl 7/8)
typedef void CURL;
struct curl_slist;
typedef int CURLcode;
typedef int CURLoption;
constexpr CURLoption CURLOPT_URL = 10002, CURLOPT_POSTFIELDS = 10015, CURLOPT_POSTFIELDSIZE = 60,
                     CURLOPT_HTTPHEADER = 10023, CURLOPT_FOLLOWLOCATION = 52, CURLOPT_TIMEOUT_MS = 155,
                     CURLOPT_WRITEFUNCTION = 20011, CURLOPT_WRITEDATA = 10001, CURLOPT_NOSIGNAL = 99,
                     CURLOPT_USERAGENT = 10018, CURLOPT_HTTPGET = 80;
constexpr int CURLINFO_RESPONSE_CODE = 0x200000 + 2;

struct Api {
    CURL* (*init)() = nullptr;
    CURLcode (*setopt)(CURL*, CURLoption, ...) = nullptr;
    CURLcode (*perform)(CURL*) = nullptr;
    void (*cleanup)(CURL*) = nullptr;
    CURLcode (*getinfo)(CURL*, int, ...) = nullptr;
    curl_slist* (*slistAppend)(curl_slist*, const char*) = nullptr;
    void (*slistFree)(curl_slist*) = nullptr;
    bool ok = false;
};

const Api& api() {
    static Api a;
    static std::once_flag once;
    std::call_once(once, [] {
        void* h = nullptr;
        for (const char* n : {"libcurl.so.4", "libcurl-gnutls.so.4", "libcurl.so"})
            if ((h = dlopen(n, RTLD_NOW | RTLD_LOCAL))) break;
        if (!h) return;
        a.init = (CURL * (*)()) dlsym(h, "curl_easy_init");
        a.setopt = (CURLcode(*)(CURL*, CURLoption, ...))dlsym(h, "curl_easy_setopt");
        a.perform = (CURLcode(*)(CURL*))dlsym(h, "curl_easy_perform");
        a.cleanup = (void (*)(CURL*))dlsym(h, "curl_easy_cleanup");
        a.getinfo = (CURLcode(*)(CURL*, int, ...))dlsym(h, "curl_easy_getinfo");
        a.slistAppend = (curl_slist * (*)(curl_slist*, const char*)) dlsym(h, "curl_slist_append");
        a.slistFree = (void (*)(curl_slist*))dlsym(h, "curl_slist_free_all");
        a.ok = a.init && a.setopt && a.perform && a.cleanup && a.getinfo && a.slistAppend && a.slistFree;
    });
    return a;
}

size_t onData(char* p, size_t sz, size_t n, void* user) {
    auto* s = static_cast<std::string*>(user);
    if (s->size() > (8u << 20)) return 0;  // risposte piccole: massimo 8 MB
    s->append(p, sz * n);
    return sz * n;
}
}  // namespace

bool request(const char* method, const std::string& url, const std::string& body, double timeoutSec, std::string& reply,
             int* status) {
    const Api& a = api();
    if (!a.ok) return false;
    if (url.compare(0, 8, "https://") != 0 && url.compare(0, 7, "http://") != 0) return false;
    CURL* c = a.init();
    if (!c) return false;
    reply.clear();
    curl_slist* h = nullptr;
    a.setopt(c, CURLOPT_URL, url.c_str());
    a.setopt(c, CURLOPT_NOSIGNAL, 1L);
    a.setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    a.setopt(c, CURLOPT_TIMEOUT_MS, long(timeoutSec * 1000));
    a.setopt(c, CURLOPT_USERAGENT, "FCP CORISTA");
    a.setopt(c, CURLOPT_WRITEFUNCTION, &onData);
    a.setopt(c, CURLOPT_WRITEDATA, &reply);
    if (std::string(method) == "POST") {
        h = a.slistAppend(nullptr, "Content-Type: text/plain;charset=utf-8");
        a.setopt(c, CURLOPT_HTTPHEADER, h);
        a.setopt(c, CURLOPT_POSTFIELDSIZE, long(body.size()));
        a.setopt(c, CURLOPT_POSTFIELDS, body.c_str());
    } else {
        a.setopt(c, CURLOPT_HTTPGET, 1L);
    }
    const bool ok = a.perform(c) == 0;
    long code = 0;
    a.getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    if (status) *status = int(code);
    a.cleanup(c);
    if (h) a.slistFree(h);
    return ok;
}

}  // namespace net
}  // namespace corista

namespace {
struct InstallTransport {
    InstallTransport() {
        corista::account::setTransport([](const std::string& url, const std::string& body, double t, std::string& reply) {
            int code = 0;
            return corista::net::request("POST", url, body, t, reply, &code) && code >= 200 && code < 400;
        });
    }
};
InstallTransport gInstallTransport;
}  // namespace
#endif
