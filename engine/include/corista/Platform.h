// FCP CORISTA - piccole funzioni che cambiano fra Mac, Windows e Linux: percorsi in UTF-8, cartella dei dati,
// posizione dell'eseguibile o del plugin. Tutti i percorsi restituiti usano "/" anche su Windows.
#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace corista {
namespace platform {

// Percorso UTF-8 -> percorso del sistema (su Windows serve per i nomi con accenti)
std::filesystem::path fsPath(const std::string& utf8);
bool isFile(const std::string& utf8);
bool makeDirs(const std::string& utf8);
// Cartella che contiene il percorso ("." se non c'e' una cartella)
std::string dirOf(const std::string& path);

// Eseguibile del processo (strumenti a riga di comando) e modulo che contiene addr (il plugin dentro la DAW)
std::string exePath();
std::string modulePath(const void* addr);

// Cartella dei dati condivisi da app e plugin:
//   macOS   ~/Library/Application Support/FCP CORISTA
//   Windows %APPDATA%\FCP CORISTA
//   Linux   $XDG_CONFIG_HOME/FCP CORISTA (oppure ~/.config/FCP CORISTA)
std::string dataDir();

}  // namespace platform
}  // namespace corista
