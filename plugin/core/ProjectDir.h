// FCP CORISTA - la cartella del progetto della DAW, dove vanno le riprese e i MIDI di CORISTA: chi riceve il progetto
// (la cartella intera, come la DAW la prepara) trova anche il lavoro fatto con CORISTA.
// Le DAW non dicono al plugin dove sta il progetto, tranne REAPER col VST3 (API di REAPER, esatta: CoristaVST3.cpp).
// Per le altre si deduce, in quest'ordine:
//   1. i file che la DAW tiene aperti (l'audio delle tracce sta quasi sempre nella cartella del progetto);
//   2. il titolo della finestra della DAW (nome del progetto) e gli elenchi dei progetti recenti (reaper.ini, file di Live);
//   3. se non si trova o e' sbagliata, la cartella si sceglie a mano dall'interfaccia (resta nel progetto).
// Dentro il progetto, la cartella di CORISTA segue le regole di ogni DAW:
//   REAPER  <cartella di registrazione del progetto, di solito Media>/CORISTA
//   Live    <Progetto>/Samples/Processed/CORISTA (come i file creati da Live: consolida, congela)
//   Logic   <Canzone>.logicx/Media/CORISTA (pacchetto), oppure <cartella del progetto>/CORISTA
//   altre   <cartella del file del progetto>/CORISTA
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#pragma once
#include <string>
#include <vector>

namespace corista {
namespace project {

struct Found {
    std::string file;   // file del progetto (.rpp, .als, pacchetto .logicx, ...); vuoto: non trovato o non salvato
    std::string dir;    // cartella di CORISTA dentro il progetto (non ancora creata)
    std::string daw;    // reaper | live | logic | altro
    std::string how;    // api | open | recent | touched | last | manual
    std::string why;    // come e' andata la ricerca, in breve (resta nello stato: serve a capire i casi che non riescono)
};

// Cerca il progetto della DAW che ospita il plugin (non dal thread audio: legge file e cartelle).
Found detect(const std::string& hint = std::string());  // hint: ultima cartella di CORISTA usata da questo plugin
std::string titleName(const std::string& daw, const std::string& title);  // nome del progetto letto dal titolo (per le prove)

// Cartella di CORISTA per un file di progetto noto (regole della DAW); recPath: cartella di registrazione di REAPER se nota
std::string coristaDirFor(const std::string& projectFile, const std::string& recPath = std::string());
// Cartella scelta a mano: se contiene un progetto lo si usa, altrimenti <cartella>/CORISTA
Found fromFolder(const std::string& folder);

// ---- parti del sistema (ProjectDirMac.mm sul Mac; vuote su Windows e Linux)
std::string hostBundleId();                     // es. com.cockos.reaper, com.ableton.live, com.apple.logic10
std::string hostVersion();                      // versione dell'app che ospita il plugin (per le cartelle di Live)
std::string hostWindowTitle();                  // ultimo titolo letto della finestra principale (si aggiorna da solo)
std::vector<std::string> openFiles(int pid);    // file aperti dal processo (0: questo)
int logicPid();                                 // Logic Pro, quando i plugin girano fuori dal suo processo (AUHostingService)
double logicLaunchTime();                       // quando e' partito Logic (secondi dal 1970; 0 se non c'e')
std::vector<std::string> logicDirs();           // cartelle usate da Logic nelle sue finestre di apertura e salvataggio
// Logic: il progetto toccato (salvato o salvato in automatico) dopo l'avvio di Logic, il piu' recente; vuoto se nessuno
std::string touchedLogicProject(const std::vector<std::string>& roots, double since);
std::string logicProjectOf(const std::string& coristaDir);  // progetto Logic di una cartella di CORISTA, se c'e' ancora
bool revealInFinder(const std::string& path);   // mostra la cartella nel Finder / in Esplora file

}  // namespace project
}  // namespace corista
