// FCP CORISTA - email obbligatoria (plugin AU/VST3), dal codice di FCP PRECISION.
// Per usare CORISTA serve un'email: si salva in un file condiviso da app e plugin
// (~/Library/Application Support/FCP CORISTA/account.json) e si registra sul server FCP
// (lista dei contatti per gli aggiornamenti). Senza un'email valida il plugin lascia passare l'audio
// senza elaborarlo e l'interfaccia mostra solo la richiesta dell'email.
// Senza internet l'email viene accettata lo stesso (controllo locale) e la registrazione si ritenta
// al caricamento successivo. La rete non passa mai dal thread audio.
#pragma once
#include <functional>
#include <string>

namespace corista {
namespace account {

// Indirizzo del server (Google Apps Script dell'ecosistema FCP); FCP_REGISTER_URL lo sostituisce (prove).
extern const char* const kDefaultUrl;
std::string registerUrl();

// Email: spazi tolti ai lati e minuscole; valida se ha la forma nome@dominio.estensione (come la regex dell'app)
std::string normalize(const std::string& email);
bool validEmail(const std::string& email);

// Cartella dei file condivisi: FCP_CORISTA_DIR se impostata (prove), altrimenti
// macOS ~/Library/Application Support/FCP CORISTA, Windows %APPDATA%\FCP CORISTA, Linux ~/.config/FCP CORISTA
std::string dir();
std::string filePath();  // dir()/account.json

struct Data {
    std::string email;       // vuota: nessuna email inserita
    std::string device;      // id casuale dell'installazione, 8 caratteri [a-z0-9]
    bool registered = false; // ultima registrazione confermata dal server
};
Data load();
bool save(const Data& d);       // scrittura atomica (file temporaneo + rinomina)
std::string newDeviceId();      // 8 caratteri [a-z0-9]
bool ensureDevice(Data& d);     // crea l'id se manca (true se e' stato creato)

std::string osTag();            // mac_arm64 | mac_x64 | win | linux
std::string prefsLang();        // "it" o "en" da lang.json (lingua scelta nell'interfaccia)

// Corpo JSON della richiesta di registrazione
std::string registerBody(const std::string& email, const std::string& device, const std::string& version,
                         const std::string& os, const std::string& lang);

enum class Reply { Ok, InvalidEmail, Failed };  // Failed: niente rete, tempo scaduto o risposta illeggibile
Reply parseReply(const std::string& text);

// Trasporto HTTP (POST, Content-Type text/plain;charset=utf-8). Restituisce false se la richiesta non e' riuscita.
// Sul Mac lo imposta AccountNet.mm (NSURLSession); le prove ne mettono uno finto. Senza trasporto: Failed.
using Transport = std::function<bool(const std::string& url, const std::string& body, double timeoutSec, std::string& reply)>;
void setTransport(Transport t);

// Stato del processo: true se c'e' un'email valida. Letto dal thread audio (atomico, senza blocchi).
bool unlocked();
void refresh();  // rilegge il file (es. email inserita nell'app mentre la DAW e' aperta)

// A ogni nuova istanza del plugin: rilegge il file. La prima volta nel processo in cui c'e' un'email la registra
// in un thread a parte (attesa breve; il thread viene atteso allo scaricamento del plugin).
void startupOnce(const std::string& versionTag);  // versionTag: es. "1.1.0 (AU)"

// Email inserita dall'utente: controllo locale, invio al server, salvataggio.
// Ok: registrata; Failed: accettata senza conferma (offline), si ritenta; InvalidEmail: rifiutata, non salvata.
Reply submit(const std::string& email, const std::string& versionTag, const std::string& lang, double timeoutSec = 8);

// Registrazione sincrona dell'email salvata (usata da startupOnce; esposta per le prove).
// InvalidEmail: l'email viene tolta dal file e il software torna bloccato.
Reply registerSaved(const std::string& versionTag, double timeoutSec = 5);

}  // namespace account
}  // namespace corista
