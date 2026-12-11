# DJS Arrangement Architect

## Product Requirements Document (PRD) e specifiche funzionali/tecniche

**Versione:** 1.0\
**Stato:** Specifica di prodotto per lo sviluppatore\
**Tipo di prodotto:** Applicazione desktop audio, local-first\
**Target iniziale:** macOS + Ableton Live\
**Vincoli fondamentali:** 100% locale, nessun cloud, nessun LLM,
distribuzione commerciale proprietaria compatibile con le licenze delle
dipendenze.

------------------------------------------------------------------------

# 1. Istruzioni per lo sviluppatore

Questo documento definisce il prodotto da progettare e implementare.
Deve essere trattato come fonte primaria dei requisiti.

Prima di scrivere codice:

1.  Ispeziona il repository esistente e identifica linguaggi, framework,
    struttura, convenzioni e componenti già disponibili.
2.  Individua e riutilizza il design system **DJS Shared UI** e i
    pattern già presenti negli altri prodotti DJS. Non creare una
    seconda identità grafica.
3.  Non riscrivere componenti o infrastruttura già esistenti senza una
    motivazione tecnica concreta.
4.  Produci un piano di implementazione per milestone, indicando
    dipendenze, rischi e test.
5.  Se il repository non contiene ancora un componente necessario,
    proponi un'implementazione coerente con l'architettura esistente.
6.  Non simulare funzionalità audio dichiarandole completate: ogni
    funzionalità deve essere collegata a un motore funzionante e
    testabile.
7.  Mantieni separati UI, dominio, DSP, analisi, acquisizione audio,
    rendering e persistenza.
8.  Non introdurre servizi cloud, telemetria obbligatoria, API remote o
    LLM.
9.  Non aggiungere dipendenze prima di averne verificato licenza,
    versione, manutenzione e compatibilità con la distribuzione
    commerciale proprietaria.
10. Non implementare tutto in un unico passaggio. Costruisci vertical
    slice funzionanti e verificabili.

Se una scelta tecnica non è determinabile dal repository o richiede una
decisione di prodotto, documenta il dubbio e proponi l'opzione
raccomandata. Non inventare capacità non esposte dalle API del DAW o del
formato plugin.

------------------------------------------------------------------------

# 2. Visione del prodotto

**DJS Arrangement Architect** trasforma un loop musicale o un insieme di
tracce già prodotte in un arrangiamento completo, ascoltabile e
modificabile.

Risolve un problema concreto del producer: avere un loop di 4, 8 o 16
battute che funziona musicalmente, ma non sapere come svilupparlo in una
traccia completa.

L'applicazione non deve limitarsi a ripetere il loop, suggerire una
struttura o generare una timeline vuota. Deve costruire un arrangiamento
audio reale, riutilizzando e trasformando il materiale originale
attraverso operazioni di editing, DSP, slicing, ricombinazione e
variazione.

Il risultato viene creato all'interno della Companion App, non
direttamente nel DAW. Il producer può ascoltarlo, modificarlo,
rigenerarne parti e ricevere istruzioni precise per ricostruirlo
manualmente nel DAW.

## 2.1 Proposta di valore

Da un loop o da uno stem set a un arrangiamento completo, senza dover
ripartire da zero e senza perdere l'identità sonora del materiale
originale.

## 2.2 Principi non negoziabili

-   **100% local:** elaborazione e salvataggio sul computer dell'utente.
-   **No cloud:** nessun upload, server o elaborazione remota.
-   **No LLM:** nessun Large Language Model nel prodotto.
-   **Audio reale:** il risultato deve essere ascoltabile, non una
    semplice rappresentazione grafica.
-   **Multitraccia:** clip audio indipendenti, sincronizzate e
    modificabili.
-   **Non distruttivo:** il materiale originale deve essere sempre
    conservato.
-   **Tracciabilità:** ogni clip generata deve mantenere la provenienza
    e la cronologia delle trasformazioni.
-   **DAW-independent nel core:** la logica di arrangiamento non deve
    dipendere da Ableton.
-   **Commercializzabile:** codice, librerie, modelli, pesi e dipendenze
    devono avere licenze compatibili con distribuzione commerciale
    proprietaria.
-   **Deterministico:** a parità di sorgenti, parametri e versione del
    motore, il rendering deve essere riproducibile, salvo componenti per
    cui sia documentata una non-deterministicità inevitabile.

------------------------------------------------------------------------

# 3. Utenti e casi d'uso

## 3.1 Utente primario

Producer di musica elettronica che lavora in un DAW, possiede loop,
pattern o tracce separate e desidera sviluppare il materiale in un
arrangiamento completo.

## 3.2 Casi d'uso principali

1.  Importare un loop stereo e generare una struttura completa.
2.  Importare più tracce separate e generare un arrangiamento
    preservando la separazione delle parti.
3.  Importare una traccia di riferimento e applicarne il modello
    strutturale al materiale dell'utente.
4.  Modificare manualmente clip, sezioni e trasformazioni.
5.  Rigenerare una sezione senza alterare le sezioni bloccate.
6.  Ascoltare e confrontare versioni differenti.
7.  Esportare master, stems e guida per ricostruire l'arrangiamento nel
    DAW.

------------------------------------------------------------------------

# 4. Modalità operative

## 4.1 Loop to Arrangement

Modalità principale.

### Input

-   Un file audio stereo; oppure
-   più tracce audio separate; oppure
-   acquisizione multitraccia dal DAW tramite DJS VST Listener e DJS
    Local Bridge.

Durate tipiche: 4, 8 o 16 battute, senza limiti rigidi.

### Output

Un arrangiamento multitraccia completo composto da clip audio reali,
sezioni, transizioni e variazioni generate a partire dal materiale
importato.

## 4.2 Reference to Arrangement

L'utente importa localmente una traccia di riferimento. Il motore ne
analizza la struttura e ne ricava un modello astratto.

La reference può fornire:

-   durata totale;
-   sequenza e durata delle sezioni;
-   distribuzione dell'energia;
-   densità degli elementi;
-   attività ritmica;
-   evoluzione spettrale;
-   transizioni, break, build-up e drop;
-   andamento della complessità musicale.

La reference **non** deve fornire audio da copiare o riutilizzare
nell'arrangiamento. L'audio dell'output deve provenire dal materiale
dell'utente e dalle sue trasformazioni.

Il sistema non deve promettere una separazione o classificazione
perfetta degli strumenti della reference. Deve esporre confidenza e
incertezza quando necessario.

------------------------------------------------------------------------

# 5. Acquisizione dal DAW

## 5.1 DJS VST Listener

Piccolo plugin VST3 da installare sulle tracce che l'utente desidera
acquisire.

Ogni istanza deve identificare, ove disponibile:

-   Session ID;
-   Track ID;
-   nome della traccia;
-   numero di canali;
-   sample rate;
-   posizione temporale;
-   stato di acquisizione;
-   informazioni necessarie alla sincronizzazione.

Il Listener deve essere estremamente leggero. Non deve eseguire analisi
audio, trasformazioni o I/O disco bloccante nel thread audio.

## 5.2 Workflow di importazione

1.  L'utente inserisce un DJS VST Listener su ogni traccia da acquisire.
2.  Apre Companion App e preme **Import**.
3.  La Companion App arma tutti i Listener: stato
    `Armed – Waiting for audio`.
4.  In questa fase non deve ancora iniziare la registrazione.
5.  Quando l'utente preme Play nel DAW, il sistema rileva il trasporto
    quando disponibile e verifica l'arrivo effettivo del flusso audio.
6.  L'acquisizione di tutte le tracce inizia in modo sincronizzato,
    anche se alcune tracce producono audio solo più tardi.
7.  Quando l'utente preme Stop, l'acquisizione termina e i file vengono
    finalizzati.
8.  La Companion App mostra le tracce importate; il DAW può essere
    chiuso.

**Import arma l'acquisizione, non la avvia. È il Play del DAW,
accompagnato dal flusso audio, a innescare la registrazione.**

## 5.3 Macchina a stati

-   `Idle` → `Armed` (Import)
-   `Armed` → `Recording` (Play DAW + verifica stream)
-   `Recording` → `Paused` (Pause DAW, se rilevabile)
-   `Paused` → `Recording` (Resume DAW + stream)
-   `Recording` → `Finalizing` (Stop DAW)
-   `Finalizing` → `Imported` (file sincronizzati e validati)
-   `Imported` → `Idle` (nuova sessione)

Gestire disconnessioni, crash del DAW, stop inattesi, buffer overflow e
file incompleti con messaggi di errore comprensibili e possibilità di
recupero quando possibile.

## 5.4 Sincronizzazione

Non basare l'avvio della registrazione sul threshold di volume di ogni
singola traccia: alcune tracce possono iniziare con silenzio, attacchi
lenti o pause intenzionali.

Usare, ove supportato:

-   transport detection;
-   clock o posizione temporale comune;
-   rilevamento dello stream audio;
-   timestamp o sample position;
-   un riferimento temporale di sessione condiviso.

L'arrivo del flusso audio di una traccia non deve determinare
l'allineamento temporale delle altre. Tutte le tracce devono mantenere
la posizione relativa originale, inclusi i silenzi iniziali.

## 5.5 DJS Local Bridge

Servizio desktop locale che coordina i Listener.

Responsabilità:

-   gestione sessioni;
-   identificazione delle istanze plugin;
-   sincronizzazione dei flussi;
-   buffering;
-   scrittura su disco fuori dal thread audio;
-   gestione pause e riprese;
-   controllo integrità file;
-   recupero e diagnostica.

**Rischio tecnico da validare:** VST3 non garantisce che ogni DAW
esponga le informazioni di trasporto nello stesso modo. Il primo target
è Ableton Live. Prima di progettare un'astrazione universale, realizzare
un prototipo che verifichi il comportamento effettivo di Ableton e della
specifica versione dell'SDK VST3.

------------------------------------------------------------------------

# 6. Local Audio Analysis Engine

## 6.1 Analisi globale

Rilevare, ove possibile:

-   BPM e stabilità del tempo;
-   time signature;
-   tonalità e centro tonale;
-   struttura ritmica;
-   progressioni armoniche;
-   note e pattern melodici;
-   energia e densità nel tempo;
-   distribuzione spettrale;
-   transienti e caratteristiche percussive;
-   similarità tra pattern e sezioni.

Le analisi devono riportare confidenza e consentire correzioni manuali.

## 6.2 Analisi per traccia

Classificare indicativamente le tracce in:

-   Kick;
-   Snare / Clap;
-   Hi-hats;
-   Percussion;
-   Bass;
-   Chords;
-   Pads;
-   Synth Lead;
-   Arpeggiator;
-   Vocal;
-   FX;
-   Unclassified.

La classificazione non deve essere trattata come verità assoluta.
L'utente deve poter modificare l'etichetta.

## 6.3 Segmentazione

Identificare:

-   pattern ricorrenti;
-   frasi musicali;
-   transizioni;
-   variazioni ritmiche;
-   elementi isolabili;
-   attacchi e code;
-   frammenti utilizzabili come fill o transizioni.

La segmentazione deve essere musicalmente consapevole, non limitata a
tagli a intervalli regolari.

## 6.4 Analisi energetica

Generare una Energy Curve che rappresenti l'evoluzione dell'intensità
musicale.

Considerare più fattori:

-   loudness;
-   densità degli eventi;
-   presenza di elementi ritmici;
-   contenuto spettrale;
-   attività armonica e melodica;
-   complessità dell'arrangiamento.

L'energia non deve coincidere semplicemente con il volume: un break può
avere volume basso ma tensione musicale elevata.

------------------------------------------------------------------------

# 7. Arrangement Generation Engine

È il core proprietario e il principale elemento differenziante del
prodotto.

Il motore deve costruire un arrangiamento nuovo, non limitarsi a
replicare il loop.

## 7.1 Operazioni DSP

Il motore deve poter combinare:

  Operazione          Funzione
  ------------------- -------------------------------------
  Slicing             Divisione in frammenti musicali
  Extraction          Estrazione di elementi e pattern
  Repetition          Ripetizione selettiva
  Rearrangement       Riordino dei frammenti
  Muting              Rimozione temporanea di elementi
  Filtering           Modifiche progressive dello spettro
  Time-stretch        Modifica della durata
  Pitch-shift         Modifica dell'altezza
  Reverse             Inversione dei frammenti
  Stutter             Ripetizioni ritmiche
  Layering            Sovrapposizione di elementi
  Gating              Apertura e chiusura ritmica
  Fading              Transizioni di volume
  Resampling          Creazione di nuove varianti audio
  Delay processing    Effetti ritmici
  Transient shaping   Modifica dell'impatto ritmico

Le operazioni devono essere contestuali e musicali. Per esempio, un
frammento di hi-hat può essere estratto, accelerato, ripetuto e filtrato
progressivamente per preparare un drop.

## 7.2 Sezioni

Supportare almeno:

-   Intro;
-   Main Intro;
-   Groove Development;
-   Main Theme;
-   Breakdown;
-   Build-up;
-   Drop;
-   Main Drop;
-   Variation;
-   Outro.

Le denominazioni e la sequenza devono essere adattabili al genere e al
modello strutturale.

## 7.3 Profili di generazione

### Conservative

-   preserva il più possibile il loop;
-   introduce variazioni contenute;
-   usa transizioni semplici;
-   privilegia la fedeltà al materiale originale.

### Progressive

-   sviluppa gradualmente il materiale;
-   introduce variazioni e cambi di densità;
-   costruisce break, build-up e drop;
-   privilegia un'evoluzione equilibrata.

### Creative

-   utilizza trasformazioni più articolate;
-   permette slicing più aggressivo, stutter, reverse e layering;
-   esplora combinazioni meno convenzionali;
-   privilegia varietà e sperimentazione.

## 7.4 Controlli utente

Modalità semplice:

-   durata target;
-   profilo;
-   densità;
-   intensità delle variazioni;
-   fedeltà al materiale originale.

Modalità avanzata:

-   complessità delle variazioni;
-   quantità di trasformazioni;
-   intensità dei cambiamenti per categoria di traccia;
-   preferenze su break e build-up;
-   vincoli sulle sezioni;
-   esclusione o priorità di determinate tracce.

Non esporre tutti i parametri nella modalità semplice.

## 7.5 Qualità musicale

Il motore deve valutare almeno:

-   coerenza ritmica;
-   coerenza armonica, quando applicabile;
-   continuità tra sezioni;
-   contrasto e sviluppo energetico;
-   assenza di click e artefatti;
-   transizioni;
-   ridondanza e ripetitività;
-   preservazione dell'identità del loop.

La generazione deve poter produrre più alternative confrontabili, senza
modificare le sorgenti originali.

------------------------------------------------------------------------

# 8. Raw Arrangement

Il Raw Arrangement è il risultato centrale dell'applicazione. Non è un
piano di arrangiamento: è una composizione audio completa costruita con
clip effettive.

## 8.1 Caratteristiche

-   timeline multitraccia;
-   clip audio indipendenti;
-   sincronizzazione temporale;
-   sezioni musicali identificate;
-   waveform di ogni clip;
-   provenienza del materiale;
-   operazioni DSP applicate;
-   parametri modificabili;
-   editing non distruttivo.

## 8.2 Provenienza delle clip

Ogni clip deve conservare almeno:

-   ID univoco;
-   traccia di destinazione;
-   posizione e durata nell'arrangiamento;
-   sorgente originale;
-   posizione di origine nella sorgente;
-   catena ordinata delle trasformazioni;
-   parametri di ogni trasformazione;
-   versione del motore;
-   eventuali dipendenze da altre clip;
-   stato di modifica manuale.

Esempio:

**Clip: Hi-Hat Build 04**

-   Source track: Hi-Hat
-   Source position: Bar 3.1 -- 3.3
-   Transformations:
    1.  Slice
    2.  Time-stretch 125%
    3.  Repetition × 4
    4.  Progressive filter
    5.  Fade-in
-   Arrangement position: Bar 29.1 -- 32.4

Questa provenienza è indispensabile per generare la guida DAW e
rigenerare il rendering.

## 8.3 Editing

L'utente deve poter:

-   spostare clip;
-   duplicare clip;
-   tagliare e dividere;
-   cambiare lunghezza;
-   modificare gain e fade;
-   modificare i parametri delle trasformazioni;
-   sostituire una clip con una variante;
-   eliminare elementi;
-   aggiungere o rimuovere tracce;
-   rigenerare una sezione;
-   bloccare sezioni approvate.

## 8.4 Playback e rendering

-   playback completo;
-   playback di singole sezioni;
-   Solo / Mute;
-   volume per traccia;
-   loop di una selezione;
-   playhead sincronizzato;
-   rendering offline;
-   export WAV master;
-   export WAV per traccia.

Il rendering deve essere riproducibile con gli stessi file sorgente,
parametri e versione del motore.

------------------------------------------------------------------------

# 9. Reference Analysis

Il sistema deve analizzare una traccia esterna importata localmente e
costruire un modello strutturale astratto.

  Dimensione    Risultato
  ------------- ------------------------------------
  Struttura     Sequenza delle sezioni
  Energia       Curva energetica
  Densità       Evoluzione degli elementi
  Ritmica       Attività e variazioni ritmiche
  Armonia       Evoluzione armonica, se rilevabile
  Frequenze     Distribuzione spettrale
  Transizioni   Break, build-up, drop
  Strumenti     Classificazione indicativa

La UI deve permettere di confrontare:

-   Reference Structure;
-   User Material;
-   Generated Arrangement.

L'utente deve capire come il motore ha tradotto la struttura della
reference nel materiale originale.

------------------------------------------------------------------------

# 10. DAW Reconstruction Guide

Ogni Raw Arrangement deve avere una guida che spieghi come ricostruire
il risultato nel DAW.

Non deve essere testo generico generato da un LLM. Deve derivare dal
registro delle operazioni effettivamente eseguite dal motore.

## 10.1 Esempio

### Track: KICK --- Bars 17--24

1.  Utilizzare la clip originale Kick, posizione 1.1--3.1.
2.  Duplicare la clip per coprire le battute 17--20.
3.  Non inserire il Kick nelle battute 21--24.
4.  Ripristinare il pattern completo dalla battuta 25.

### Track: HI-HAT --- Bars 21--24

1.  Duplicare il frammento originale Hi-Hat Build 04.
2.  Applicare time-stretch al 125%.
3.  Ripetere il frammento quattro volte.
4.  Applicare il filtro progressivo e il fade-in.

## 10.2 Funzioni

-   visualizzazione per traccia;
-   visualizzazione per sezione;
-   istruzioni ordinate per battuta;
-   riferimenti alle clip originali;
-   parametri DSP;
-   indicazioni sulle automazioni;
-   evidenziazione delle modifiche rispetto al materiale originale;
-   export PDF e report.

Ogni istruzione deve essere collegata alla clip corrispondente nella
timeline. Se l'utente modifica una clip, la guida deve aggiornarsi.

Non inventare istruzioni su parametri o catene del DAW che il sistema
non conosce. Distinguere chiaramente tra operazioni note, operazioni
ricostruibili e operazioni che richiedono un intervento manuale.

------------------------------------------------------------------------

# 11. Versioning e rigenerazione

Funzionalità:

-   salvataggio versioni;
-   duplicazione arrangiamento;
-   confronto A/B;
-   rigenerazione completa;
-   rigenerazione singola sezione;
-   rigenerazione singola traccia;
-   lock delle sezioni approvate;
-   conservazione delle modifiche manuali.

Caso d'uso: l'utente apprezza Intro e Drop, ma non il Breakdown. Può
bloccare Intro e Drop e chiedere al motore di rigenerare esclusivamente
il Breakdown, mantenendo coerenza con le sezioni circostanti.

Il sistema deve rispettare i lock e non alterare le parti approvate.

------------------------------------------------------------------------

# 12. UI e design system DJS

## 12.1 Requisito di qualità

La UI deve essere coerente con lo standard grafico di **DJS Shared UI**,
già utilizzato negli altri prodotti DJS.

Non creare una nuova identità visiva indipendente. Riutilizzare:

-   design tokens;
-   palette;
-   tipografia;
-   spacing system;
-   button system;
-   slider e knob;
-   pannelli e card;
-   dropdown e menu;
-   stati attivi, disabilitati e selezionati;
-   pattern di navigazione;
-   feedback e indicatori di stato.

Se Shared UI deve essere estesa, i nuovi componenti devono essere
progettati per essere riutilizzabili anche negli altri prodotti DJS.

## 12.2 Direzione estetica

Qualità visiva e di interazione di livello premium, con cura comparabile
a prodotti professionali come FabFilter, iZotope e sonible, senza
copiarne l'interfaccia.

Principi:

-   dark DAW-inspired interface;
-   minimal clutter;
-   alta densità informativa controllata;
-   gerarchia visiva netta;
-   controlli coerenti e riconoscibili;
-   waveform e visualizzazioni audio di alta qualità;
-   animazioni contenute e funzionali;
-   feedback visivo immediato;
-   nessun elemento decorativo privo di funzione.

Non usare pannelli generici e controlli standard assemblati senza una
gerarchia di prodotto. La timeline deve essere progettata come strumento
professionale.

## 12.3 Main Workspace

La schermata principale deve comprendere:

### Top Bar

-   nome progetto;
-   stato salvataggio;
-   Undo / Redo;
-   Project Settings;
-   Export.

### Generation Panel

-   modalità Loop to Arrangement / Reference to Arrangement;
-   profilo di generazione;
-   durata;
-   BPM;
-   parametri principali;
-   Generate / Regenerate.

### Timeline centrale

-   section lane;
-   Energy Curve;
-   tracce strumentali;
-   clip audio e waveform;
-   playhead;
-   zoom e scroll;
-   selezione e modifica delle sezioni.

### Inspector laterale

-   informazioni sulla clip selezionata;
-   provenienza;
-   trasformazioni applicate;
-   parametri modificabili;
-   azioni contestuali.

### Transport Bar

-   Play / Stop;
-   Loop;
-   posizione;
-   BPM;
-   volume master.

La timeline deve essere l'elemento dominante. L'Inspector deve essere
contestuale e non occupare spazio inutilmente quando non serve.

## 12.4 Qualità delle visualizzazioni

-   waveform dettagliate e anti-aliased;
-   Energy Curve;
-   sezioni color-coded;
-   clip con waveform effettiva;
-   playhead fluido;
-   selezione precisa;
-   zoom senza perdita di leggibilità;
-   interazione fluida con progetti articolati.

Obiettivo: 60 FPS durante l'interazione con la timeline su hardware
supportato. Definire e misurare il target con un progetto di test
realistico.

## 12.5 Schermate richieste

1.  Project Home / New Project
2.  Import Manager
3.  DAW Capture Status
4.  Generation Settings
5.  Reference Analysis
6.  Main Arrangement Workspace
7.  Clip Inspector
8.  DAW Reconstruction Guide
9.  Version Comparison
10. Export Manager
11. Preferences / Audio Settings

## 12.6 Prototipo high-fidelity

Prima di implementare l'intero motore, realizzare un prototipo UI
navigabile e visivamente rifinito che includa almeno:

-   Main Workspace;
-   Import Manager;
-   Generation Settings;
-   Arrangement Editor;
-   Clip Inspector;
-   Reference Analysis;
-   DAW Reconstruction Guide;
-   Export Manager.

Il prototipo deve usare dati realistici e dimostrare la qualità visiva e
la gerarchia di interazione del prodotto. Non deve fingere che le
funzioni audio siano già implementate.

------------------------------------------------------------------------

# 13. Architettura software

Separare chiaramente i seguenti moduli:

  Modulo                      Responsabilità
  --------------------------- ----------------------------------
  VST Listener                Acquisizione audio per traccia
  Local Bridge                Coordinamento e sincronizzazione
  Audio Analysis Engine       Analisi del materiale
  Reference Analysis Engine   Analisi della reference
  Arrangement Engine          Generazione dell'arrangiamento
  DSP Engine                  Trasformazioni audio
  Rendering Engine            Playback e rendering
  Project Manager             Versioni, asset e metadati
  DAW Guide Engine            Istruzioni di ricostruzione
  Companion App               Interfaccia e workflow

## 13.1 Architettura logica

``` text
DAW (Ableton Live)
  └── DJS VST Listener per traccia
        └── DJS Local Bridge
              ├── Session management
              ├── Audio capture
              ├── Synchronization
              └── Local file I/O

DJS Arrangement Architect
  ├── Project Manager
  ├── Audio Analysis Engine
  ├── Reference Analysis Engine
  ├── Arrangement Generation Engine
  ├── DSP Engine
  ├── Rendering Engine
  ├── DAW Guide Engine
  └── Companion App (DJS Shared UI)
```

## 13.2 Stack tecnologico

Lo stack definitivo deve essere deciso dopo l'ispezione del repository
DJS e una verifica di compatibilità.

Direzione preliminare:

-   VST Listener: C++ nativo;
-   Local Bridge: processo desktop locale, con IPC locale;
-   DSP: C++ e algoritmi proprietari;
-   ML inference: eventualmente ONNX Runtime, previa verifica della
    licenza della versione selezionata;
-   analisi prototipale: librerie come librosa, previa verifica delle
    dipendenze;
-   Companion App: riutilizzare il framework e l'architettura già
    adottati negli altri prodotti DJS;
-   persistenza: formato progetto locale versionato, con riferimenti
    agli asset e metadati delle trasformazioni.

Non assumere che JUCE sia automaticamente la scelta migliore: verificare
costi e condizioni della licenza commerciale. Valutare l'uso diretto
dello SDK VST3 e verificarne la licenza della versione selezionata.

------------------------------------------------------------------------

# 14. Licensing e commercializzazione

Il prodotto è destinato alla distribuzione commerciale proprietaria.

Ogni dipendenza deve essere valutata separatamente per:

1.  codice sorgente;
2.  modelli;
3.  pesi pre-addestrati;
4.  dataset;
5.  dipendenze transitive;
6.  asset e sample inclusi.

Preferire licenze permissive come MIT, BSD-2/3-Clause, ISC e Apache-2.0,
verificando comunque gli obblighi di attribuzione, NOTICE e
redistribuzione.

Evitare di includere dipendenze GPL/AGPL o modelli/dataset
non-commerciali o con termini ambigui, salvo approvazione legale e
licenza commerciale esplicita.

Non confondere la licenza del codice con quella dei pesi del modello.

## 14.1 DJS License Compliance Register

Per ogni componente registrare:

-   nome;
-   versione esatta;
-   URL repository;
-   licenza del codice;
-   licenza di modelli e pesi;
-   licenze delle dipendenze;
-   uso commerciale consentito;
-   obblighi di attribuzione e NOTICE;
-   restrizioni di redistribuzione;
-   stato di approvazione;
-   data e responsabile della verifica.

Non approvare una dipendenza se la licenza o la provenienza dei pesi non
è documentata.

La verifica tecnica non sostituisce una revisione legale prima della
commercializzazione.

------------------------------------------------------------------------

# 15. Gestione progetto e dati

Ogni progetto deve conservare:

-   impostazioni globali;
-   tracce originali;
-   file acquisiti;
-   reference importate;
-   analisi;
-   arrangiamenti e versioni;
-   clip generate;
-   provenienza e trasformazioni;
-   parametri DSP;
-   guida DAW;
-   rendering e metadati.

Il formato progetto deve essere versionato e prevedere migrazioni
future.

L'app deve evitare copie audio inutili, gestire file di grandi
dimensioni e offrire una funzione di verifica/riparazione del progetto.

Nessun file audio deve essere inviato fuori dal computer.

------------------------------------------------------------------------

# 16. Requisiti non funzionali

## Performance

-   UI fluida durante playback e editing.
-   Nessun I/O disco bloccante nel thread audio del plugin.
-   Elaborazioni lunghe eseguite in background.
-   Possibilità di cancellare un'analisi o una generazione in corso.
-   Progress feedback e stato operativo chiaro.
-   Gestione efficiente di progetti multitraccia.

## Affidabilità

-   Autosave.
-   Recupero dopo crash quando possibile.
-   Nessuna modifica distruttiva alle sorgenti.
-   Validazione dei file importati.
-   Gestione di sample rate differenti.
-   Gestione di canali mono e stereo.
-   Gestione di silenzi e tracce inattive.

## Privacy

-   Nessun cloud.
-   Nessuna telemetria obbligatoria.
-   Nessun account necessario per le funzioni locali.
-   Nessuna connessione di rete necessaria per analisi, generazione o
    rendering.

------------------------------------------------------------------------

# 17. Piano di sviluppo proposto

Non implementare tutto insieme. Procedere per milestone con criteri di
accettazione.

## Milestone 0 --- Repository audit e technical spike

-   Ispezionare repository DJS.
-   Identificare Shared UI e stack.
-   Verificare toolchain e target OS.
-   Prototipare VST Listener su Ableton.
-   Verificare transport detection e sincronizzazione.
-   Verificare IPC locale e acquisizione multitraccia.
-   Produrre License Compliance Register iniziale.

**Exit criteria:** prova tecnica che dimostri l'acquisizione
sincronizzata di almeno più tracce Ableton, con Import armato e avvio
effettivo al Play.

## Milestone 1 --- UI foundation e progetto

-   Creare struttura Companion App.
-   Integrare DJS Shared UI.
-   Project Manager.
-   Import di file audio locali.
-   Main Workspace high-fidelity con dati di test.
-   Timeline navigabile e componenti di base.

**Exit criteria:** UI rifinita e coerente con DJS, navigabile e testata
su dati realistici.

## Milestone 2 --- Audio import e playback

-   Import multitraccia da file.
-   Gestione sample rate e canali.
-   Waveform generation.
-   Playback multitraccia.
-   Solo / Mute.
-   Timeline e transport.

**Exit criteria:** progetto multitraccia importato e riprodotto
correttamente.

## Milestone 3 --- DAW capture

-   VST Listener.
-   Local Bridge.
-   Arm / Record / Pause / Stop.
-   Sincronizzazione.
-   Finalizzazione e validazione file.

**Exit criteria:** acquisizione reale da Ableton con tracce allineate e
gestione degli stati verificata.

## Milestone 4 --- Audio Analysis

-   BPM e beat grid.
-   Analisi energia.
-   Segmentazione.
-   Pattern detection.
-   Classificazione tracce con confidenza.
-   Correzione manuale delle etichette.

**Exit criteria:** analisi ripetibile e risultati
consultabili/modificabili.

## Milestone 5 --- Arrangement Engine v1

-   Profili Conservative, Progressive, Creative.
-   Generazione di sezioni.
-   Slicing e ricombinazione.
-   Muting e repetition.
-   Filtering, fades e trasformazioni iniziali.
-   Raw Arrangement multitraccia.
-   Provenance tracking.

**Exit criteria:** da un loop importato viene generato un arrangiamento
audio completo e ascoltabile, con clip modificabili e provenienza
consultabile.

## Milestone 6 --- Editing e versioning

-   Clip editing.
-   Lock delle sezioni.
-   Rigenerazione selettiva.
-   Versioni e confronto A/B.
-   Autosave.

**Exit criteria:** l'utente può modificare una sezione e rigenerarla
senza perdere le parti bloccate.

## Milestone 7 --- Reference to Arrangement

-   Analisi strutturale reference.
-   Energy e density profile.
-   Mappatura struttura reference sul materiale utente.
-   Confronto visuale.

**Exit criteria:** l'arrangiamento usa la struttura astratta della
reference senza riutilizzarne l'audio.

## Milestone 8 --- DAW Guide ed export

-   Generazione istruzioni da provenance log.
-   Guida per traccia e battuta.
-   Export master e stems.
-   Export PDF della guida.
-   Report operazioni.

**Exit criteria:** ogni istruzione è riconducibile a operazioni
effettivamente eseguite e il risultato è esportabile.

## Milestone 9 --- Stabilizzazione e release readiness

-   Performance.
-   Stress test.
-   Recupero errori.
-   QA su progetti realistici.
-   Audit licenze.
-   Packaging e installer.
-   Documentazione utente.

------------------------------------------------------------------------

# 18. Criteri di accettazione complessivi

Il prodotto non può essere considerato MVP funzionale se manca uno dei
seguenti elementi:

1.  Import locale di audio.
2.  Acquisizione multitraccia sincronizzata dal DAW.
3.  Avvio della registrazione solo dopo Play effettivo, non al click su
    Import.
4.  Analisi del materiale.
5.  Generazione di un Raw Arrangement con audio reale.
6.  Timeline multitraccia modificabile.
7.  Provenienza delle clip e registro delle trasformazioni.
8.  Playback e rendering.
9.  Rigenerazione selettiva.
10. Guida DAW basata sulle operazioni effettive.
11. Coerenza con DJS Shared UI.
12. Funzionamento offline.

Il rilascio commerciale richiede inoltre audit delle licenze e verifica
di tutte le dipendenze e dei modelli distribuiti.

------------------------------------------------------------------------

# 19. Rischi e decisioni da validare

Questi punti non devono essere nascosti o considerati risolti per il
solo fatto che compaiono nella specifica.

  -----------------------------------------------------------------------------
  Rischio / decisione           Perché è importante     Azione
  ----------------------------- ----------------------- -----------------------
  Transport detection VST3      Il comportamento        Prototipo Ableton
                                dipende dal DAW e dal   prioritario
                                supporto host           

  Sincronizzazione listener     Tracce con silenzi      Test multitraccia e
                                iniziali devono restare timestamp comuni
                                allineate               

  Cattura pre/post-fader        Cambia il materiale     Definire modalità dopo
                                disponibile e la        test tecnico
                                possibilità di          
                                ricostruzione           

  Accesso ai metadati DAW       Il plugin potrebbe non  Non promettere
                                poter leggere catene e  ricostruzione di dati
                                parametri del progetto  non acquisiti

  Qualità dell'arrangiamento    Non basta una timeline  Test di ascolto con
                                formalmente corretta    producer

  Separazione/classificazione   I risultati ML possono  Confidenza e correzione
                                essere incerti          manuale

  Time-stretch e pitch-shift    Artefatti possono       Benchmark e ascolto
                                compromettere l'output  comparativo

  Performance timeline          Progetti lunghi e molte Profiling con sessioni
                                clip possono essere     realistiche
                                onerosi                 

  Licenze modelli/pesi          La licenza del codice   Compliance register e
                                non copre               clearance
                                necessariamente i pesi  
  -----------------------------------------------------------------------------

## 19.1 Cattura pre-fader / post-fader

La decisione è ancora aperta.

-   **Post-fader/post-effetti:** cattura più vicina a ciò che il
    producer ascolta, ma non conserva necessariamente le impostazioni
    originali della catena.
-   **Pre-fader/pre-effetti:** offre più flessibilità di arrangiamento,
    ma può non rappresentare il suono finale desiderato.

Non assumere che il VST Listener possa leggere tutte le impostazioni del
DAW. Valutare un'opzione di cattura selezionabile solo dopo aver
verificato cosa è effettivamente possibile in Ableton.

------------------------------------------------------------------------

# 20. Priorità di prodotto

## Must have

-   Funzionamento locale.
-   Import audio.
-   DJS VST Listener + Local Bridge.
-   Sincronizzazione multitraccia.
-   Analisi di base.
-   Loop to Arrangement.
-   Raw Arrangement audio reale.
-   Timeline multitraccia.
-   Editing.
-   Provenance tracking.
-   Playback.
-   DAW Reconstruction Guide.
-   Export WAV.
-   UI DJS di qualità premium.

## Should have

-   Reference to Arrangement.
-   Profili di generazione avanzati.
-   Rigenerazione selettiva.
-   Version comparison.
-   Export stems.
-   Guida PDF.
-   Analisi più approfondita di armonia e strumenti.

## Could have

-   Template strutturali per generi.
-   Ulteriori profili di arrangiamento.
-   Formato di esportazione trasferibile nel DAW.
-   Supporto ad altri DAW dopo la validazione Ableton.

------------------------------------------------------------------------

# 21. Direttiva finale di implementazione

DJS Arrangement Architect deve essere sviluppato come un prodotto audio
professionale, non come una demo AI.

Le priorità sono:

1.  **Qualità dell'arrangiamento:** il risultato deve suonare credibile
    e musicalmente utile.
2.  **Qualità della UI:** la Companion App deve essere all'altezza dello
    standard premium DJS e riutilizzare Shared UI.
3.  **Affidabilità tecnica:** acquisizione, sincronizzazione, playback e
    rendering devono funzionare realmente.
4.  **Trasparenza:** l'utente deve capire da dove proviene ogni clip e
    come è stata trasformata.
5.  **Controllo creativo:** il producer deve poter modificare, bloccare
    e rigenerare selettivamente.
6.  **Ricostruibilità:** la guida DAW deve riflettere fedelmente il Raw
    Arrangement.
7.  **Distribuibilità commerciale:** nessuna dipendenza o modello con
    licenza incompatibile o non verificata.

**Non sacrificare la qualità del motore audio o della UI per mostrare
rapidamente molte funzionalità.** È preferibile una prima versione più
limitata ma realmente funzionante, musicalmente convincente e
visivamente rifinita.
